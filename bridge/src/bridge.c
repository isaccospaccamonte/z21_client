/**
 * @file bridge.c
 * @brief Implementazione del ponte WebSocket ⇄ Z21 (vedi bridge.h).
 *
 * ---------------------------------------------------------------------------
 *  Protocollo JSON browser → ponte  (campo "type" obbligatorio)
 * ---------------------------------------------------------------------------
 *  {"type":"power","on":true|false}      → LAN_X_SET_TRACK_POWER_ON / _OFF
 *  {"type":"stop"}                       → LAN_X_SET_STOP (stop d'emergenza globale)
 *  {"type":"status"}                     → LAN_X_GET_STATUS + LAN_SYSTEMSTATE_GETDATA
 *  {"type":"loco.subscribe","address":3} → LAN_X_GET_LOCO_INFO (risposta + iscrizione)
 *  {"type":"loco.drive","address":3,"speed":0..126,"forward":true}
 *                                        → LAN_X_SET_LOCO_DRIVE a 128 step
 *  {"type":"loco.estop","address":3}     → LAN_X_SET_LOCO_E_STOP
 *  {"type":"loco.function","address":3,"fn":0..31,"mode":"on"|"off"|"toggle"}
 *                                        → LAN_X_SET_LOCO_FUNCTION
 *
 * ---------------------------------------------------------------------------
 *  Protocollo JSON ponte → browser
 * ---------------------------------------------------------------------------
 *  {"type":"hello","version":1,"z21Host":"…","z21Online":bool}   all'apertura
 *  {"type":"z21","online":bool}            la Z21 risponde / ha smesso di rispondere
 *  {"type":"trackPower","on":bool}         LAN_X_BC_TRACK_POWER_ON / _OFF
 *  {"type":"shortCircuit"}                 LAN_X_BC_TRACK_SHORT_CIRCUIT
 *  {"type":"emergencyStop"}                LAN_X_BC_STOPPED
 *  {"type":"status", flag della centrale}  LAN_X_STATUS_CHANGED
 *  {"type":"systemState", misure + flag}   LAN_SYSTEMSTATE_DATACHANGED
 *  {"type":"locoInfo","address","speedSteps","speed","forward","busy","functions":[F0..F31]}
 *                                          LAN_X_LOCO_INFO
 *  {"type":"error","message":"…"}          comando non valido
 *
 * Gli eventi della Z21 sono inoltrati a TUTTI i browser connessi: così più
 * schede/telefoni vedono lo stesso stato del plastico, come più multiMaus.
 */
#include "bridge.h"
#include "json.h"
#include "net.h"
#include "ws_server.h"

#include "z21/z21.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BRIDGE_PROTOCOL_VERSION 1
#define POLL_INTERVAL_MS   5000   /* ogni quanto chiediamo lo stato alla Z21 */
#define OFFLINE_AFTER_MS  12000   /* senza risposte per questo tempo → "offline" */
#define SELECT_TIMEOUT_MS   250   /* granularità del timer dell'event loop */
#define LOCO_ADDR_MIN         1
#define LOCO_ADDR_MAX      9999   /* limite dell'app Z21; il protocollo arriva a 10239 */

struct bridge {
    bridge_config_t cfg;
    ws_server_t    *ws;
    z21_client_t   *z21;
    uint64_t        last_rx_ms;    /* ultimo pacchetto ricevuto dalla Z21 */
    uint64_t        last_poll_ms;  /* ultima richiesta di stato inviata */
    int             z21_online;
};

/* ========================================================================== */
/*  Utilità                                                                   */
/* ========================================================================== */

/** Millisecondi monotoni: usiamo lo stesso orologio della libreria z21. */
static uint64_t now_ms(void)
{
    return z21_monotonic_ms();
}

static void send_json(bridge_t *b, int client_id, const json_writer_t *w)
{
    if (w->overflow)
        return;
    if (client_id < 0)
        ws_server_broadcast_text(b->ws, w->data, w->len);
    else
        ws_server_send_text(b->ws, client_id, w->data, w->len);
}

static void send_error(bridge_t *b, int client_id, const char *message)
{
    json_writer_t w;
    json_begin(&w);
    json_add_string(&w, "type", "error");
    json_add_string(&w, "message", message);
    json_end(&w);
    send_json(b, client_id, &w);
}

static void set_online(bridge_t *b, int online)
{
    if (b->z21_online == online)
        return;
    b->z21_online = online;
    fprintf(stderr, "[bridge] Z21 %s\n", online ? "online" : "non risponde");

    json_writer_t w;
    json_begin(&w);
    json_add_string(&w, "type", "z21");
    json_add_bool(&w, "online", online != 0);
    json_end(&w);
    send_json(b, -1, &w);
}

/** Legge "address" e verifica che sia un indirizzo loco valido. */
static int read_address(const char *msg, size_t len, uint16_t *addr)
{
    double v;
    if (json_get_number(msg, len, "address", &v) != 0 ||
        v < LOCO_ADDR_MIN || v > LOCO_ADDR_MAX || v != (double)(long)v)
        return -1;
    *addr = (uint16_t)v;
    return 0;
}

/* ========================================================================== */
/*  Z21 → browser                                                             */
/* ========================================================================== */

/** Aggiunge i quattro flag di CentralState (comuni a status e systemState). */
static void add_central_state(json_writer_t *w, uint8_t cs)
{
    json_add_bool(w, "emergencyStop",   (cs & 0x01) != 0);  /* csEmergencyStop */
    json_add_bool(w, "trackVoltageOff", (cs & 0x02) != 0);  /* csTrackVoltageOff */
    json_add_bool(w, "shortCircuit",    (cs & 0x04) != 0);  /* csShortCircuit */
    json_add_bool(w, "programmingMode", (cs & 0x20) != 0);  /* csProgrammingModeActive */
}

/**
 * Callback della libreria z21: viene chiamato da z21_client_process() per ogni
 * pacchetto decodificato. Qui traduciamo l'evento in JSON e lo inoltriamo a
 * tutti i browser.
 */
static void on_z21_event(const z21_event_t *ev, void *user)
{
    bridge_t *b = (bridge_t *)user;
    json_writer_t w;

    b->last_rx_ms = now_ms();
    set_online(b, 1);

    json_begin(&w);
    switch (ev->type) {
    case Z21_EVT_TRACK_POWER_ON:
    case Z21_EVT_TRACK_POWER_OFF:
        json_add_string(&w, "type", "trackPower");
        json_add_bool(&w, "on", ev->type == Z21_EVT_TRACK_POWER_ON);
        break;

    case Z21_EVT_SHORT_CIRCUIT:
        json_add_string(&w, "type", "shortCircuit");
        break;

    case Z21_EVT_STOPPED:
        json_add_string(&w, "type", "emergencyStop");
        break;

    case Z21_EVT_STATUS:
        json_add_string(&w, "type", "status");
        add_central_state(&w, ev->data.central_state);
        break;

    case Z21_EVT_SYSTEM_STATE: {
        const z21_system_state_t *s = &ev->data.system_state;
        json_add_string(&w, "type", "systemState");
        json_add_int(&w, "mainCurrent",   s->main_current_ma);
        json_add_int(&w, "progCurrent",   s->prog_current_ma);
        json_add_int(&w, "temperature",   s->temperature_c);
        json_add_int(&w, "supplyVoltage", s->supply_voltage_mv);
        json_add_int(&w, "trackVoltage",  s->vcc_voltage_mv);
        add_central_state(&w, s->central_state);
        break;
    }

    case Z21_EVT_LOCO_INFO: {
        const z21_loco_info_t *li = &ev->data.loco_info;
        bool fns[32];
        for (int i = 0; i < 32; i++)
            fns[i] = ((li->functions >> i) & 1u) != 0;
        json_add_string(&w, "type", "locoInfo");
        json_add_int(&w, "address", li->address);
        json_add_int(&w, "speedSteps", (long)li->speed_steps);   /* l'enum vale 14/28/128 */
        json_add_int(&w, "speed", li->speed);
        json_add_bool(&w, "forward", li->forward);
        json_add_bool(&w, "busy", li->busy);
        json_add_bool(&w, "emergencyStop", li->emergency_stop);
        json_add_bool_array(&w, "functions", fns, 32);
        break;
    }

    default:
        return;   /* eventi non ancora esposti al frontend (scambi, seriale, ...) */
    }
    json_end(&w);
    send_json(b, -1, &w);
}

/* ========================================================================== */
/*  Browser → Z21                                                             */
/* ========================================================================== */

/** Callback del server WebSocket: un browser ha inviato un messaggio di testo. */
static void on_ws_message(ws_server_t *srv, int client_id, const char *msg, size_t len, void *user)
{
    bridge_t *b = (bridge_t *)user;
    char type[32];
    uint16_t addr;
    int rc = 0;
    (void)srv;

    if (json_get_string(msg, len, "type", type, sizeof type) != 0) {
        send_error(b, client_id, "missing \"type\"");
        return;
    }

    if (strcmp(type, "power") == 0) {
        bool on;
        if (json_get_bool(msg, len, "on", &on) != 0) {
            send_error(b, client_id, "power: missing boolean \"on\"");
            return;
        }
        rc = z21_set_track_power(b->z21, on);

    } else if (strcmp(type, "stop") == 0) {
        rc = z21_set_stop(b->z21);

    } else if (strcmp(type, "status") == 0) {
        rc = z21_get_status(b->z21);
        if (rc == 0)
            rc = z21_systemstate_getdata(b->z21);

    } else if (strcmp(type, "loco.subscribe") == 0) {
        if (read_address(msg, len, &addr) != 0) {
            send_error(b, client_id, "loco.subscribe: invalid \"address\"");
            return;
        }
        rc = z21_get_loco_info(b->z21, addr);

    } else if (strcmp(type, "loco.drive") == 0) {
        double speed;
        bool forward;
        if (read_address(msg, len, &addr) != 0 ||
            json_get_number(msg, len, "speed", &speed) != 0 || speed < 0 || speed > 126 ||
            json_get_bool(msg, len, "forward", &forward) != 0) {
            send_error(b, client_id, "loco.drive: need address, speed 0..126, forward");
            return;
        }
        /* Prima versione: sempre 128 step (il valore più comune per i decoder DCC). */
        rc = z21_set_loco_drive(b->z21, addr, Z21_SPEED_STEPS_128, forward, (uint8_t)speed);

    } else if (strcmp(type, "loco.estop") == 0) {
        if (read_address(msg, len, &addr) != 0) {
            send_error(b, client_id, "loco.estop: invalid \"address\"");
            return;
        }
        rc = z21_set_loco_e_stop(b->z21, addr);

    } else if (strcmp(type, "loco.function") == 0) {
        double fn;
        char mode[8] = "toggle";
        z21_fn_action_t action;
        if (read_address(msg, len, &addr) != 0 ||
            json_get_number(msg, len, "fn", &fn) != 0 || fn < 0 || fn > 31) {
            send_error(b, client_id, "loco.function: need address and fn 0..31");
            return;
        }
        json_get_string(msg, len, "mode", mode, sizeof mode);   /* opzionale */
        if (strcmp(mode, "on") == 0)          action = Z21_FN_ON;
        else if (strcmp(mode, "off") == 0)    action = Z21_FN_OFF;
        else if (strcmp(mode, "toggle") == 0) action = Z21_FN_TOGGLE;
        else {
            send_error(b, client_id, "loco.function: mode must be on, off or toggle");
            return;
        }
        rc = z21_set_loco_function(b->z21, addr, (uint8_t)fn, action);

    } else {
        send_error(b, client_id, "unknown \"type\"");
        return;
    }

    if (rc != Z21_OK) {
        char err[128];
        snprintf(err, sizeof err, "Z21 command failed: %s", z21_strerror(rc));
        send_error(b, client_id, err);
    }
}

/** Un nuovo browser si è connesso: gli diciamo chi siamo e chiediamo lo stato attuale. */
static void on_ws_open(ws_server_t *srv, int client_id, void *user)
{
    bridge_t *b = (bridge_t *)user;
    json_writer_t w;
    (void)srv;

    fprintf(stderr, "[bridge] browser #%d connesso\n", client_id);
    json_begin(&w);
    json_add_string(&w, "type", "hello");
    json_add_int(&w, "version", BRIDGE_PROTOCOL_VERSION);
    json_add_string(&w, "z21Host", b->cfg.z21_host);
    json_add_bool(&w, "z21Online", b->z21_online != 0);
    json_end(&w);
    send_json(b, client_id, &w);

    /* Le risposte arrivano come broadcast e aggiornano tutti i browser. */
    z21_get_status(b->z21);
    z21_systemstate_getdata(b->z21);
}

static void on_ws_close(ws_server_t *srv, int client_id, void *user)
{
    (void)srv;
    (void)user;
    fprintf(stderr, "[bridge] browser #%d disconnesso\n", client_id);
}

/* ========================================================================== */
/*  Ciclo di vita ed event loop                                               */
/* ========================================================================== */

bridge_t *bridge_create(const bridge_config_t *cfg)
{
    bridge_t *b = (bridge_t *)calloc(1, sizeof *b);
    if (b == NULL)
        return NULL;
    b->cfg = *cfg;

    /* 1) client Z21: broadcast "guida e scambi" (0x00000001) + stato di sistema (0x00000100) */
    z21_client_config_t zcfg;
    z21_client_config_default(&zcfg);
    zcfg.host = cfg->z21_host;
    zcfg.port = cfg->z21_port;
    zcfg.broadcast_flags = Z21_BC_DRIVING_SWITCHING | Z21_BC_SYSTEM_STATE;
    int err = Z21_OK;
    b->z21 = z21_client_create(&zcfg, &err);
    if (b->z21 == NULL) {
        fprintf(stderr, "[bridge] impossibile creare il client Z21 verso %s:%u: %s\n",
                cfg->z21_host, (unsigned)cfg->z21_port, z21_strerror(err));
        free(b);
        return NULL;
    }
    z21_client_set_event_handler(b->z21, on_z21_event, b);

    /* 2) server WebSocket per i browser */
    ws_callbacks_t cb = { on_ws_open, on_ws_message, on_ws_close };
    b->ws = ws_server_create(cfg->listen_addr, cfg->listen_port, cfg->web_root, &cb, b);
    if (b->ws == NULL) {
        fprintf(stderr, "[bridge] impossibile ascoltare su %s:%u\n",
                cfg->listen_addr, (unsigned)cfg->listen_port);
        z21_client_destroy(b->z21);
        free(b);
        return NULL;
    }

    /* Prima richiesta: fa anche il "login" implicito sulla Z21. */
    b->last_poll_ms = now_ms();
    z21_get_status(b->z21);
    return b;
}

int bridge_run(bridge_t *b, volatile sig_atomic_t *stop_flag)
{
    net_socket_t z21_fd = (net_socket_t)z21_client_fd(b->z21);

    while (!*stop_flag) {
        fd_set rd;
        net_socket_t max_fd = z21_fd;
        /* attesa massima: il prossimo keepalive della libreria, ma non oltre SELECT_TIMEOUT_MS */
        int wait_ms = z21_client_next_timeout_ms(b->z21, now_ms());
        if (wait_ms < 0 || wait_ms > SELECT_TIMEOUT_MS)
            wait_ms = SELECT_TIMEOUT_MS;
        struct timeval tv = { wait_ms / 1000, (wait_ms % 1000) * 1000 };

        FD_ZERO(&rd);
        FD_SET(z21_fd, &rd);
        ws_server_fill_fdset(b->ws, &rd, &max_fd);

        int n = select((int)max_fd + 1, &rd, NULL, NULL, &tv);
        if (n < 0) {
            if (*stop_flag)
                break;                     /* select interrotta da Ctrl+C */
            continue;                      /* EINTR o errore transitorio */
        }

        if (n > 0) {
            if (FD_ISSET(z21_fd, &rd))
                z21_client_process(b->z21); /* → on_z21_event() */
            ws_server_process(b->ws, &rd);  /* → on_ws_open/message/close() */
        }

        /* Timer: keepalive della libreria, polling di stato e rilevamento offline. */
        uint64_t now = now_ms();
        z21_client_tick(b->z21, now);
        if (now - b->last_poll_ms >= POLL_INTERVAL_MS) {
            b->last_poll_ms = now;
            z21_get_status(b->z21);
        }
        if (b->z21_online && now - b->last_rx_ms >= OFFLINE_AFTER_MS)
            set_online(b, 0);
    }
    return 0;
}

void bridge_destroy(bridge_t *b)
{
    if (b == NULL)
        return;
    ws_server_destroy(b->ws);
    z21_client_destroy(b->z21);   /* invia LAN_LOGOFF */
    free(b);
}
