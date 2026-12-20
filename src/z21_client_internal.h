/**
 * @file z21_client_internal.h
 * @brief (privato) Struttura interna del client, condivisa fra i moduli di src/.
 */
#ifndef Z21_CLIENT_INTERNAL_H
#define Z21_CLIENT_INTERNAL_H

#include "z21/z21_client.h"
#include "z21_transport.h"

struct z21_client {
    z21_transport_t transport;
    z21_event_cb    cb;
    void           *user;
    uint32_t        broadcast_flags;  /**< ultimo valore inviato (per un futuro re-login) */
    uint32_t        keepalive_ms;
    uint64_t        last_tx_ms;       /**< istante dell'ultima trasmissione */
};

#endif /* Z21_CLIENT_INTERNAL_H */
