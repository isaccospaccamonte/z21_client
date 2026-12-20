/**
 * @file z21_client.h
 * @brief Client UDP ad alto livello per la centralina Z21.
 *
 * ## Modello di esecuzione
 *
 * Il client è pensato per un unico event loop, senza thread:
 *
 *     z21_client_config_t cfg;
 *     z21_client_config_default(&cfg);
 *     cfg.host = "192.168.0.111";
 *     cfg.broadcast_flags = Z21_BC_DRIVING_SWITCHING | Z21_BC_SYSTEM_STATE;
 *
 *     z21_client_t *z21 = z21_client_create(&cfg);
 *     z21_client_set_event_handler(z21, on_event, NULL);
 *     z21_set_track_power(z21, true);
 *
 *     for (;;) {
 *         // aspetta dati sul socket, al massimo fino al prossimo keepalive
 *         z21_client_poll(z21, z21_client_next_timeout_ms(z21, z21_monotonic_ms()));
 *         z21_client_tick(z21, z21_monotonic_ms());
 *     }
 *
 * Chi ha già un proprio loop (es. il ponte WebSocket) usa z21_client_fd()
 * dentro poll()/select()/epoll e chiama z21_client_process() quando il
 * socket è leggibile.
 *
 * ## Comunicazione con la centralina
 *
 * - Il protocollo è asincrono (spec. 1.1): le risposte non arrivano come
 *   valore di ritorno delle funzioni z21_get_*(), ma come eventi nel
 *   callback, mescolate ai broadcast.
 * - Il "login" è implicito con il primo comando; z21_client_create() invia
 *   subito LAN_SET_BROADCASTFLAGS, che fa da login e attiva i broadcast.
 * - La Z21 dimentica un client muto da 60 s: z21_client_tick() invia un
 *   keepalive quando serve.
 * - z21_client_destroy() invia LAN_LOGOFF dalla stessa porta (spec. 2.2).
 *
 * Il client NON è thread-safe: usarlo da un solo thread.
 */
#ifndef Z21_CLIENT_H
#define Z21_CLIENT_H

#include "z21_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Handle del socket nativo: SOCKET su Windows, file descriptor altrove. */
#ifdef _WIN32
typedef uintptr_t z21_socket_t;
#else
typedef int z21_socket_t;
#endif

/** Handle opaco del client. */
typedef struct z21_client z21_client_t;

/**
 * Callback invocato per ogni dataset ricevuto.
 * @param ev   evento decodificato (valido solo durante la chiamata)
 * @param user puntatore passato a z21_client_set_event_handler()
 */
typedef void (*z21_event_cb)(const z21_event_t *ev, void *user);

/** Parametri di creazione. Inizializzare sempre con z21_client_config_default(). */
typedef struct z21_client_config {
    const char *host;            /**< IP o hostname della Z21 (default "192.168.0.111") */
    uint16_t    port;            /**< porta UDP (default 21105) */
    uint32_t    broadcast_flags; /**< flag inviati alla connessione (default DRIVING_SWITCHING) */
    uint32_t    keepalive_ms;    /**< intervallo keepalive, 0 = disattivato (default 30000) */
} z21_client_config_t;

/** Riempie @p cfg con i valori di default. */
void z21_client_config_default(z21_client_config_t *cfg);

/**
 * Crea il client: risolve l'host, apre un socket UDP non bloccante
 * "connesso" alla Z21 e invia LAN_SET_BROADCASTFLAGS.
 *
 * @param err  opzionale: riceve il codice di errore se ritorna NULL
 * @return il client oppure NULL
 */
z21_client_t *z21_client_create(const z21_client_config_t *cfg, int *err);

/** Invia LAN_LOGOFF, chiude il socket e libera la memoria. NULL ammesso. */
void z21_client_destroy(z21_client_t *c);

/** Imposta (o rimuove con NULL) il callback degli eventi. */
void z21_client_set_event_handler(z21_client_t *c, z21_event_cb cb, void *user);

/** Socket da inserire in poll()/select() per sapere quando chiamare z21_client_process(). */
z21_socket_t z21_client_fd(const z21_client_t *c);

/**
 * Legge TUTTI i datagrammi in attesa, li divide in dataset, li decodifica e
 * invoca il callback per ciascuno. Non blocca mai.
 * @return numero di dataset elaborati (>= 0) o errore negativo.
 */
int z21_client_process(z21_client_t *c);

/**
 * Comodità per chi non ha un event loop: attende fino a @p timeout_ms
 * millisecondi (-1 = infinito) che arrivino dati, poi chiama
 * z21_client_process().
 * @return dataset elaborati, 0 se scade il timeout, errore negativo.
 */
int z21_client_poll(z21_client_t *c, int timeout_ms);

/**
 * Da chiamare periodicamente: invia il keepalive se il client non ha
 * trasmesso nulla da keepalive_ms. @p now_ms deve venire da z21_monotonic_ms().
 */
int z21_client_tick(z21_client_t *c, uint64_t now_ms);

/** Millisecondi mancanti al prossimo keepalive (da usare come timeout di poll()). */
int z21_client_next_timeout_ms(const z21_client_t *c, uint64_t now_ms);

/** Orologio monotono in millisecondi, usato da tick() e next_timeout_ms(). */
uint64_t z21_monotonic_ms(void);

/** Invia un dataset già codificato (per comandi non ancora coperti dalla libreria). */
int z21_client_send_raw(z21_client_t *c, const uint8_t *data, size_t len);

/* ======================================================================== */
/* Comandi: sistema                                                          */
/*                                                                          */
/* Ogni funzione codifica il comando con z21_codec.h e lo spedisce.         */
/* Ritorna Z21_OK se il datagramma è partito: la risposta, se prevista,     */
/* arriva come evento.                                                      */
/* ======================================================================== */

/** LAN_GET_SERIAL_NUMBER -> Z21_EVT_SERIAL_NUMBER. */
int z21_get_serial_number(z21_client_t *c);
/** LAN_GET_HWINFO -> Z21_EVT_HW_INFO. */
int z21_get_hwinfo(z21_client_t *c);
/** LAN_GET_CODE -> Z21_EVT_CODE. */
int z21_get_code(z21_client_t *c);
/** LAN_X_GET_VERSION -> Z21_EVT_XBUS_VERSION. */
int z21_get_xbus_version(z21_client_t *c);
/** LAN_X_GET_FIRMWARE_VERSION -> Z21_EVT_FIRMWARE_VERSION. */
int z21_get_firmware_version(z21_client_t *c);
/** LAN_X_GET_STATUS -> Z21_EVT_STATUS. */
int z21_get_status(z21_client_t *c);
/** LAN_SYSTEMSTATE_GETDATA -> Z21_EVT_SYSTEM_STATE. */
int z21_systemstate_getdata(z21_client_t *c);
/** LAN_X_SET_TRACK_POWER_ON/OFF -> broadcast Z21_EVT_TRACK_POWER_ON/OFF. */
int z21_set_track_power(z21_client_t *c, bool on);
/** LAN_X_SET_STOP: arresto di emergenza di tutte le loco -> Z21_EVT_STOPPED. */
int z21_set_stop(z21_client_t *c);
/** LAN_SET_BROADCASTFLAGS (il valore viene ricordato per il riavvio). */
int z21_set_broadcast_flags(z21_client_t *c, uint32_t flags);
/** LAN_GET_BROADCASTFLAGS -> Z21_EVT_BROADCAST_FLAGS. */
int z21_get_broadcast_flags(z21_client_t *c);

/* ======================================================================== */
/* Comandi: impostazioni persistenti                                         */
/* ======================================================================== */

int z21_get_loco_mode(z21_client_t *c, uint16_t address);
int z21_set_loco_mode(z21_client_t *c, uint16_t address, z21_output_format_t format);
int z21_get_turnout_mode(z21_client_t *c, uint16_t address);
int z21_set_turnout_mode(z21_client_t *c, uint16_t address, z21_output_format_t format);

/* ======================================================================== */
/* Comandi: guida                                                            */
/* ======================================================================== */

/** LAN_X_GET_LOCO_INFO: legge lo stato e sottoscrive la loco (max 16, FIFO). */
int z21_get_loco_info(z21_client_t *c, uint16_t address);
/**
 * LAN_X_SET_LOCO_DRIVE.
 * @param speed passo logico 0..max, oppure Z21_SPEED_EMERGENCY_STOP.
 */
int z21_set_loco_drive(z21_client_t *c, uint16_t address, z21_speed_steps_t steps,
                       bool forward, uint8_t speed);
/** LAN_X_SET_LOCO_FUNCTION: @p function 0..31 (F0 = luci). */
int z21_set_loco_function(z21_client_t *c, uint16_t address, uint8_t function,
                          z21_fn_action_t action);
/** LAN_X_SET_LOCO_E_STOP (FW >= 1.43). Per firmware vecchi usare Z21_SPEED_EMERGENCY_STOP. */
int z21_set_loco_e_stop(z21_client_t *c, uint16_t address);
/** LAN_X_PURGE_LOCO (FW >= 1.43). */
int z21_purge_loco(z21_client_t *c, uint16_t address);

/* ======================================================================== */
/* Comandi: accessori                                                        */
/* ======================================================================== */

/** LAN_X_GET_TURNOUT_INFO -> Z21_EVT_TURNOUT_INFO. Indirizzo da 0. */
int z21_get_turnout_info(z21_client_t *c, uint16_t address);
/**
 * LAN_X_SET_TURNOUT. Con queue=false è responsabilità del chiamante inviare
 * attivazione, attendere ~100 ms e poi disattivare (spec. 5.2.1).
 */
int z21_set_turnout(z21_client_t *c, uint16_t address, bool output2,
                    bool activate, bool queue);

#ifdef __cplusplus
}
#endif

#endif /* Z21_CLIENT_H */
