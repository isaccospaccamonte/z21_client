/**
 * @file z21.h
 * @brief Header unico della libreria z21_client.
 *
 * Struttura dei moduli (dal basso verso l'alto):
 *
 *   z21_protocol.h  costanti della specifica (header, flag, bitmask)
 *   z21_types.h     errori, enum e strutture degli eventi
 *   z21_codec.h     encode/decode puri: byte <-> strutture, nessun I/O
 *   z21_client.h    socket UDP, keepalive, dispatch degli eventi
 *
 * Un'applicazione normalmente include solo questo file.
 */
#ifndef Z21_H
#define Z21_H

#include "z21_protocol.h"
#include "z21_types.h"
#include "z21_codec.h"
#include "z21_client.h"

#define Z21_CLIENT_VERSION_MAJOR 0
#define Z21_CLIENT_VERSION_MINOR 1
#define Z21_CLIENT_VERSION_PATCH 0

#endif /* Z21_H */
