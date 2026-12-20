/**
 * @file sha1.h
 * @brief SHA-1 minimale, usato SOLO per l'handshake WebSocket (RFC 6455 §4.2.2).
 *
 * Il server deve rispondere con Sec-WebSocket-Accept = base64(SHA1(key + GUID)).
 * Non va usato per scopi crittografici: SHA-1 non è più considerato sicuro.
 */
#ifndef Z21_BRIDGE_SHA1_H
#define Z21_BRIDGE_SHA1_H

#include <stddef.h>
#include <stdint.h>

/** Calcola il digest SHA-1 (20 byte) di data[0..len). */
void sha1(const void *data, size_t len, uint8_t out[20]);

#endif
