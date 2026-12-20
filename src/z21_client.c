/**
 * @file z21_client.c
 * @brief Ciclo di vita del client, ricezione/dispatch degli eventi e keepalive.
 *
 * Il client collega i due mondi:
 *
 *    applicazione ──z21_set_xxx()──► codec (encode) ──► transport ──UDP──► Z21
 *    applicazione ◄──callback────── codec (decode) ◄── transport ◄──UDP── Z21
 *
 * I comandi veri e propri (z21_set_track_power, z21_set_loco_drive, ...)
 * sono in z21_commands.c; qui c'è solo l'infrastruttura.
 */
#include "z21/z21_client.h"
#include "z21/z21_codec.h"
#include "z21/z21_protocol.h"
#include "z21_client_internal.h"

#include <stdlib.h>
#include <string.h>

void z21_client_config_default(z21_client_config_t *cfg)
{
    if (!cfg)
        return;
    memset(cfg, 0, sizeof *cfg);
    cfg->host = Z21_DEFAULT_HOST;
    cfg->port = Z21_DEFAULT_PORT;
    /* Solo i broadcast di guida/scambi: la spec. (2.16) raccomanda di non
     * attivare flag "pesanti" se non servono. */
    cfg->broadcast_flags = Z21_BC_DRIVING_SWITCHING;
    cfg->keepalive_ms = Z21_KEEPALIVE_DEFAULT_MS;
}

z21_client_t *z21_client_create(const z21_client_config_t *cfg, int *err)
{
    int dummy;
    if (!err)
        err = &dummy;

    z21_client_config_t def;
    if (!cfg) {
        z21_client_config_default(&def);
        cfg = &def;
    }

    z21_client_t *c = (z21_client_t *)calloc(1, sizeof *c);
    if (!c) {
        *err = Z21_ERR_NO_MEMORY;
        return NULL;
    }

    c->broadcast_flags = cfg->broadcast_flags;
    c->keepalive_ms = cfg->keepalive_ms;

    int rc = z21_transport_open(&c->transport, cfg->host ? cfg->host : Z21_DEFAULT_HOST,
                                cfg->port ? cfg->port : Z21_DEFAULT_PORT);
    if (rc < 0) {
        free(c);
        *err = rc;
        return NULL;
    }

    /*
     * "Login": la Z21 registra il client al primo comando ricevuto (spec. 2.2).
     * Usiamo LAN_SET_BROADCASTFLAGS perché va comunque inviato a ogni login
     * (i flag non sopravvivono al logoff) ed è un comando senza risposta.
     */
    rc = z21_set_broadcast_flags(c, c->broadcast_flags);
    if (rc < 0) {
        z21_transport_close(&c->transport);
        free(c);
        *err = rc;
        return NULL;
    }

    *err = Z21_OK;
    return c;
}

void z21_client_destroy(z21_client_t *c)
{
    if (!c)
        return;

    /* LAN_LOGOFF dalla stessa porta usata per il login (spec. 2.2). Nessuna risposta. */
    uint8_t buf[Z21_ENCODE_MAX_LEN];
    int n = z21_encode_logoff(buf, sizeof buf);
    if (n > 0)
        (void)z21_transport_send(&c->transport, buf, (size_t)n);

    z21_transport_close(&c->transport);
    free(c);
}

void z21_client_set_event_handler(z21_client_t *c, z21_event_cb cb, void *user)
{
    if (!c)
        return;
    c->cb = cb;
    c->user = user;
}

z21_socket_t z21_client_fd(const z21_client_t *c)
{
    return c ? c->transport.sock : (z21_socket_t)-1;
}

int z21_client_send_raw(z21_client_t *c, const uint8_t *data, size_t len)
{
    if (!c)
        return Z21_ERR_INVALID_ARG;

    int n = z21_transport_send(&c->transport, data, len);
    if (n < 0)
        return n;

    /* Qualunque trasmissione conta come segno di vita per la Z21. */
    c->last_tx_ms = z21_monotonic_ms();
    return Z21_OK;
}

/* Divide un datagramma in dataset, li decodifica e invoca il callback. */
static int dispatch_datagram(z21_client_t *c, const uint8_t *buf, size_t len)
{
    z21_dataset_iter_t it;
    const uint8_t *ds;
    size_t ds_len;
    int count = 0, rc;

    z21_dataset_iter_init(&it, buf, len);
    while ((rc = z21_dataset_next(&it, &ds, &ds_len)) != 0) {
        z21_event_t ev;
        if (rc < 0) {
            /* DataLen incoerente: segnaliamo il resto del datagramma come rovinato. */
            memset(&ev, 0, sizeof ev);
            ev.type = Z21_EVT_MALFORMED;
            ev.error = rc;
            ev.raw = it.cursor;
            ev.raw_len = len - (size_t)(it.cursor - buf);
        } else {
            (void)z21_decode_dataset(ds, ds_len, &ev);
        }

        if (c->cb)
            c->cb(&ev, c->user);
        ++count;
        if (rc < 0)
            break;
    }
    return count;
}

int z21_client_process(z21_client_t *c)
{
    if (!c)
        return Z21_ERR_INVALID_ARG;

    uint8_t buf[Z21_MAX_UDP_PAYLOAD];
    int total = 0;

    /* Svuotiamo la coda del socket: possono essere arrivati più datagrammi. */
    for (;;) {
        int n = z21_transport_recv(&c->transport, buf, sizeof buf);
        if (n == Z21_ERR_WOULD_BLOCK)
            break;
        if (n < 0)
            return total > 0 ? total : n;
        total += dispatch_datagram(c, buf, (size_t)n);
    }
    return total;
}

int z21_client_poll(z21_client_t *c, int timeout_ms)
{
    if (!c)
        return Z21_ERR_INVALID_ARG;

    int rc = z21_transport_wait(&c->transport, timeout_ms);
    if (rc <= 0)
        return rc;
    return z21_client_process(c);
}

/*
 * Keepalive: la Z21 dimentica i client che tacciono per 60 s (spec. 1.1).
 * Usiamo LAN_GET_SERIAL_NUMBER perché è la richiesta più leggera (risposta
 * di 8 byte) e non altera alcuno stato. Scelta nostra: la spec. chiede solo
 * "un messaggio al minuto", senza indicare quale.
 */
int z21_client_tick(z21_client_t *c, uint64_t now_ms)
{
    if (!c)
        return Z21_ERR_INVALID_ARG;
    if (c->keepalive_ms == 0)
        return Z21_OK;
    if (now_ms - c->last_tx_ms < c->keepalive_ms)
        return Z21_OK;
    return z21_get_serial_number(c);
}

int z21_client_next_timeout_ms(const z21_client_t *c, uint64_t now_ms)
{
    if (!c || c->keepalive_ms == 0)
        return -1;
    const uint64_t due = c->last_tx_ms + c->keepalive_ms;
    if (now_ms >= due)
        return 0;
    const uint64_t left = due - now_ms;
    return left > 0x7FFFFFFF ? 0x7FFFFFFF : (int)left;
}
