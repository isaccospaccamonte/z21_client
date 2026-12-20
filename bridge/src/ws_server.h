/**
 * @file ws_server.h
 * @brief Server HTTP + WebSocket (RFC 6455) minimale, single-thread, senza dipendenze.
 *
 * Sulla stessa porta TCP il server:
 *   - risponde alle richieste HTTP GET servendo i file statici del frontend
 *     (cartella web/), così basta aprire http://localhost:8080 nel browser;
 *   - accetta l'upgrade a WebSocket ("GET /ws" con Upgrade: websocket) e
 *     scambia messaggi di testo (JSON) con il browser.
 *
 * Il server non crea thread: espone i suoi socket all'event loop del chiamante
 * tramite ws_server_fill_fdset() / ws_server_process(), lo stesso schema usato
 * per il socket UDP della Z21. In questo modo tutto il ponte gira in un solo
 * select() e non servono mutex.
 *
 * Limiti voluti per la prima versione:
 *   - solo frame non frammentati (FIN=1) fino a WS_MAX_PAYLOAD byte;
 *   - al massimo WS_MAX_CLIENTS connessioni contemporanee;
 *   - nessun TLS (wss://): il ponte è pensato per la rete locale.
 */
#ifndef Z21_BRIDGE_WS_SERVER_H
#define Z21_BRIDGE_WS_SERVER_H

#include <stddef.h>
#include <stdint.h>

#include "net.h"

#define WS_MAX_CLIENTS 16
#define WS_MAX_PAYLOAD 4096

typedef struct ws_server ws_server_t;

/**
 * Callback invocati dall'event loop. client_id identifica la connessione
 * (0..WS_MAX_CLIENTS-1) ed è valido fino a on_close.
 */
typedef struct {
    void (*on_open)(ws_server_t *srv, int client_id, void *user);
    void (*on_message)(ws_server_t *srv, int client_id, const char *text, size_t len, void *user);
    void (*on_close)(ws_server_t *srv, int client_id, void *user);
} ws_callbacks_t;

/**
 * Crea il server in ascolto su bind_addr:port.
 * @param web_root cartella da cui servire i file statici (NULL = niente HTTP statico).
 * @return il server, oppure NULL se la porta non è disponibile.
 */
ws_server_t *ws_server_create(const char *bind_addr, uint16_t port, const char *web_root,
                              const ws_callbacks_t *cb, void *user);

/** Chiude tutte le connessioni e libera il server. */
void ws_server_destroy(ws_server_t *srv);

/** Aggiunge al set di lettura tutti i socket del server e aggiorna *max_fd. */
void ws_server_fill_fdset(ws_server_t *srv, fd_set *rd, net_socket_t *max_fd);

/** Gestisce i socket pronti in rd (accept, HTTP, frame WebSocket). */
void ws_server_process(ws_server_t *srv, const fd_set *rd);

/** Invia un messaggio di testo a un client. 0 se ok. */
int ws_server_send_text(ws_server_t *srv, int client_id, const char *text, size_t len);

/** Invia un messaggio di testo a tutti i client WebSocket connessi. */
void ws_server_broadcast_text(ws_server_t *srv, const char *text, size_t len);

#endif /* Z21_BRIDGE_WS_SERVER_H */
