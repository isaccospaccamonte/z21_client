/**
 * @file z21_cli.c
 * @brief Piccolo strumento a riga di comando per provare il client.
 *
 * Uso:
 *   z21_cli <host> info                       serial, HW, firmware, stato
 *   z21_cli <host> power on|off               tensione binario
 *   z21_cli <host> stop                       arresto di emergenza generale
 *   z21_cli <host> drive <addr> <0-126> [f|r] guida (128 passi)
 *   z21_cli <host> fn <addr> <n> on|off|toggle funzione Fn
 *   z21_cli <host> turnout <addr> 1|2         scambio (indirizzo da 0, uscita 1/2)
 *   z21_cli <host> monitor                    stampa i broadcast finché Ctrl+C
 *
 * Dopo il comando il programma resta in ascolto per qualche secondo e
 * stampa gli eventi ricevuti (il protocollo è asincrono).
 */
#include "z21/z21.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Stampa leggibile di ogni evento ricevuto. */
static void print_event(const z21_event_t *ev, void *user)
{
    (void)user;
    printf("[%s] ", z21_event_type_name(ev->type));
    switch (ev->type) {
    case Z21_EVT_SERIAL_NUMBER:
        printf("serial=%lu", (unsigned long)ev->data.serial_number);
        break;
    case Z21_EVT_HW_INFO:
        printf("hw=0x%03lX fw=%u.%02u", (unsigned long)ev->data.hw_info.hw_type,
               ev->data.hw_info.firmware.major, ev->data.hw_info.firmware.minor);
        break;
    case Z21_EVT_FIRMWARE_VERSION:
        printf("fw=%u.%02u", ev->data.firmware.major, ev->data.firmware.minor);
        break;
    case Z21_EVT_STATUS:
        printf("central_state=0x%02X", ev->data.central_state);
        break;
    case Z21_EVT_SYSTEM_STATE: {
        const z21_system_state_t *s = &ev->data.system_state;
        printf("main=%dmA prog=%dmA temp=%dC supply=%umV track=%umV state=0x%02X",
               s->main_current_ma, s->prog_current_ma, s->temperature_c,
               s->supply_voltage_mv, s->vcc_voltage_mv, s->central_state);
        break;
    }
    case Z21_EVT_LOCO_INFO: {
        const z21_loco_info_t *l = &ev->data.loco_info;
        printf("loco=%u steps=%d %s speed=%u%s fn=0x%08lX%s", l->address, (int)l->speed_steps,
               l->forward ? "fwd" : "rev", l->speed, l->emergency_stop ? " (E-STOP)" : "",
               (unsigned long)l->functions, l->busy ? " busy" : "");
        break;
    }
    case Z21_EVT_TURNOUT_INFO:
        printf("turnout=%u state=%d", ev->data.turnout_info.address, (int)ev->data.turnout_info.state);
        break;
    case Z21_EVT_UNHANDLED:
    case Z21_EVT_MALFORMED:
        printf("header=0x%04X len=%zu", ev->header, ev->raw_len);
        if (ev->type == Z21_EVT_MALFORMED)
            printf(" err=%s", z21_strerror(ev->error));
        break;
    default:
        break;
    }
    printf("\n");
    fflush(stdout);
}

/* Ascolta per @p ms millisecondi (o per sempre se ms < 0), gestendo il keepalive. */
static void listen_for(z21_client_t *c, long ms)
{
    const uint64_t end = z21_monotonic_ms() + (uint64_t)(ms < 0 ? 0 : ms);
    for (;;) {
        uint64_t now = z21_monotonic_ms();
        if (ms >= 0 && now >= end)
            break;
        int timeout = z21_client_next_timeout_ms(c, now);
        if (ms >= 0) {
            long left = (long)(end - now);
            if (timeout < 0 || timeout > left)
                timeout = (int)left;
        }
        int rc = z21_client_poll(c, timeout);
        if (rc < 0) {
            fprintf(stderr, "errore: %s\n", z21_strerror(rc));
            break;
        }
        z21_client_tick(c, z21_monotonic_ms());
    }
}

static int usage(void)
{
    fprintf(stderr,
            "uso: z21_cli <host> info|power on|off|stop|drive <addr> <0-126> [f|r]|\n"
            "               fn <addr> <n> on|off|toggle|turnout <addr> 1|2|monitor\n");
    return 2;
}

int main(int argc, char **argv)
{
    if (argc < 3)
        return usage();

    const char *cmd = argv[2];
    z21_client_config_t cfg;
    z21_client_config_default(&cfg);
    cfg.host = argv[1];
    if (strcmp(cmd, "monitor") == 0)
        cfg.broadcast_flags = Z21_BC_DRIVING_SWITCHING | Z21_BC_SYSTEM_STATE | Z21_BC_ALL_LOCO_INFO;

    int err;
    z21_client_t *c = z21_client_create(&cfg, &err);
    if (!c) {
        fprintf(stderr, "connessione fallita: %s\n", z21_strerror(err));
        return 1;
    }
    z21_client_set_event_handler(c, print_event, NULL);

    int rc = Z21_OK;
    long wait_ms = 1500;

    if (strcmp(cmd, "info") == 0) {
        z21_get_serial_number(c);
        z21_get_hwinfo(c);
        z21_get_firmware_version(c);
        z21_get_status(c);
        rc = z21_systemstate_getdata(c);
    } else if (strcmp(cmd, "power") == 0 && argc >= 4) {
        rc = z21_set_track_power(c, strcmp(argv[3], "on") == 0);
    } else if (strcmp(cmd, "stop") == 0) {
        rc = z21_set_stop(c);
    } else if (strcmp(cmd, "drive") == 0 && argc >= 5) {
        uint16_t addr = (uint16_t)atoi(argv[3]);
        uint8_t speed = (uint8_t)atoi(argv[4]);
        bool fwd = argc < 6 || argv[5][0] != 'r';
        z21_get_loco_info(c, addr);  /* sottoscrive la loco per vedere la risposta */
        rc = z21_set_loco_drive(c, addr, Z21_SPEED_STEPS_128, fwd, speed);
    } else if (strcmp(cmd, "fn") == 0 && argc >= 6) {
        uint16_t addr = (uint16_t)atoi(argv[3]);
        z21_fn_action_t act = strcmp(argv[5], "on") == 0 ? Z21_FN_ON
                            : strcmp(argv[5], "off") == 0 ? Z21_FN_OFF : Z21_FN_TOGGLE;
        z21_get_loco_info(c, addr);
        rc = z21_set_loco_function(c, addr, (uint8_t)atoi(argv[4]), act);
    } else if (strcmp(cmd, "turnout") == 0 && argc >= 5) {
        uint16_t addr = (uint16_t)atoi(argv[3]);
        bool out2 = argv[4][0] == '2';
        /* Sequenza consigliata dalla spec. 5.2.1: attiva, ~100 ms, disattiva. */
        rc = z21_set_turnout(c, addr, out2, true, false);
        listen_for(c, 100);
        if (rc == Z21_OK)
            rc = z21_set_turnout(c, addr, out2, false, false);
    } else if (strcmp(cmd, "monitor") == 0) {
        wait_ms = -1;
    } else {
        z21_client_destroy(c);
        return usage();
    }

    if (rc < 0)
        fprintf(stderr, "comando fallito: %s\n", z21_strerror(rc));
    else
        listen_for(c, wait_ms);

    z21_client_destroy(c);
    return rc < 0 ? 1 : 0;
}
