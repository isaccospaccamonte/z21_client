/**
 * @file z21_transport.h
 * @brief (privato) Astrazione minima del socket UDP: POSIX e Winsock.
 *
 * È l'unico punto della libreria che conosce le API di rete del sistema
 * operativo. Tutto il resto lavora su buffer di byte.
 *
 * Il socket è UDP, non bloccante e "connesso" con connect(): così
 * send()/recv() non richiedono l'indirizzo ogni volta e il kernel scarta
 * da solo i datagrammi che non provengono dalla Z21.
 */
#ifndef Z21_TRANSPORT_H
#define Z21_TRANSPORT_H

#include "z21/z21_client.h"

typedef struct z21_transport {
    z21_socket_t sock;
    bool         open;
} z21_transport_t;

/** Risolve @p host, crea il socket, lo rende non bloccante e lo connette. */
int z21_transport_open(z21_transport_t *t, const char *host, uint16_t port);

/** Chiude il socket (idempotente). */
void z21_transport_close(z21_transport_t *t);

/** Invia un datagramma. @return byte inviati o errore negativo. */
int z21_transport_send(z21_transport_t *t, const uint8_t *data, size_t len);

/**
 * Riceve un datagramma senza bloccare.
 * @return byte ricevuti, Z21_ERR_WOULD_BLOCK se non c'è nulla, errore negativo.
 */
int z21_transport_recv(z21_transport_t *t, uint8_t *buf, size_t cap);

/**
 * Attende che il socket diventi leggibile.
 * @return 1 leggibile, 0 timeout, errore negativo.
 */
int z21_transport_wait(z21_transport_t *t, int timeout_ms);

#endif /* Z21_TRANSPORT_H */
