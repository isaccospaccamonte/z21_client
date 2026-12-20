/**
 * @file bridge.h
 * @brief Il "ponte": traduce messaggi JSON del browser in comandi Z21 e viceversa.
 *
 *   Browser (TypeScript)  ──WebSocket/JSON──►  bridge  ──UDP 21105──►  Z21
 *                         ◄──────────────────         ◄────────────
 *
 * Il ponte possiede due oggetti:
 *   - un ws_server_t (server WebSocket verso i browser),
 *   - uno z21_client_t (libreria client Z21, vedi include/z21/z21.h).
 * Entrambi espongono i propri socket, così il ponte li sorveglia con un unico
 * select() in bridge_run(): nessun thread, nessun lock.
 */
#ifndef Z21_BRIDGE_BRIDGE_H
#define Z21_BRIDGE_BRIDGE_H

#include <signal.h>
#include <stdint.h>

/** Parametri di avvio (riempiti da main.c a partire dalla riga di comando). */
typedef struct {
    const char *z21_host;     /**< IP della centralina, default 192.168.0.111 */
    uint16_t    z21_port;     /**< porta UDP della centralina, default 21105 */
    const char *listen_addr;  /**< indirizzo su cui ascoltare, default 0.0.0.0 */
    uint16_t    listen_port;  /**< porta HTTP/WebSocket, default 8080 */
    const char *web_root;     /**< cartella del frontend da servire, default ../web */
} bridge_config_t;

typedef struct bridge bridge_t;

/** Crea il ponte: apre la porta WebSocket e il socket UDP verso la Z21. */
bridge_t *bridge_create(const bridge_config_t *cfg);

/**
 * Esegue l'event loop finché *stop_flag resta 0 (impostato dal gestore di
 * SIGINT in main.c). Ritorna 0 a uscita normale.
 */
int bridge_run(bridge_t *b, volatile sig_atomic_t *stop_flag);

/** Invia LAN_LOGOFF alla Z21, chiude i socket e libera la memoria. */
void bridge_destroy(bridge_t *b);

#endif /* Z21_BRIDGE_BRIDGE_H */
