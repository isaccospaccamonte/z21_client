/**
 * @file z21_frame.c
 * @brief Mattoni di base del codec: framing dei dataset, checksum X-BUS,
 *        indirizzi loco e codifica dei passi di velocità.
 *
 * Tutto ciò che sta qui è descritto nei capitoli 1 e 4.2 della specifica.
 */
#include "z21/z21_codec.h"
#include "z21/z21_protocol.h"

#include <string.h>

/* ------------------------------------------------------------------------ */
/* Framing                                                                   */
/* ------------------------------------------------------------------------ */

uint8_t z21_xor(const uint8_t *data, size_t len)
{
    uint8_t x = 0;
    for (size_t i = 0; i < len; ++i)
        x ^= data[i];
    return x;
}

/*
 * Dataset LAN (spec. 1.2.1):
 *
 *   byte 0-1  DataLen = 4 + len   (little endian)
 *   byte 2-3  Header              (little endian)
 *   byte 4..  data
 */
int z21_encode_lan(uint8_t *buf, size_t cap, uint16_t header,
                   const uint8_t *data, size_t len)
{
    if (!buf || (len && !data))
        return Z21_ERR_INVALID_ARG;

    const size_t total = Z21_DATASET_MIN_LEN + len;
    if (total > 0xFFFF)
        return Z21_ERR_INVALID_ARG;
    if (cap < total)
        return Z21_ERR_BUFFER_TOO_SMALL;

    z21_write_le16(buf, (uint16_t)total);
    z21_write_le16(buf + 2, header);
    if (len)
        memcpy(buf + Z21_DATASET_MIN_LEN, data, len);
    return (int)total;
}

/*
 * Dataset X-BUS (spec. 1.2.2): è un dataset LAN con Header 0x40 il cui
 * campo Data è  X-Header | DB0..DBn | XOR.  Qui accodiamo lo XOR.
 *
 * Esempio, LAN_X_SET_TRACK_POWER_ON:
 *   xbus = { 0x21, 0x81 }  ->  07 00 40 00 21 81 A0
 */
int z21_encode_xbus(uint8_t *buf, size_t cap, const uint8_t *xbus, size_t len)
{
    if (!buf || !xbus || len == 0)
        return Z21_ERR_INVALID_ARG;

    const size_t total = Z21_DATASET_MIN_LEN + len + 1;
    if (cap < total)
        return Z21_ERR_BUFFER_TOO_SMALL;

    int n = z21_encode_lan(buf, cap, Z21_LAN_X, xbus, len);
    if (n < 0)
        return n;

    /* Correggiamo DataLen per includere il byte di checksum. */
    z21_write_le16(buf, (uint16_t)total);
    buf[total - 1] = z21_xor(xbus, len);
    return (int)total;
}

/* ------------------------------------------------------------------------ */
/* Iterazione dei dataset in un datagramma (spec. 1.3)                       */
/* ------------------------------------------------------------------------ */

void z21_dataset_iter_init(z21_dataset_iter_t *it, const uint8_t *buf, size_t len)
{
    it->cursor = buf;
    it->remaining = buf ? len : 0;
}

int z21_dataset_next(z21_dataset_iter_t *it, const uint8_t **dataset, size_t *len)
{
    if (it->remaining == 0)
        return 0;

    if (it->remaining < Z21_DATASET_MIN_LEN) {
        it->remaining = 0;
        return Z21_ERR_MALFORMED;
    }

    const uint16_t data_len = z21_read_le16(it->cursor);
    if (data_len < Z21_DATASET_MIN_LEN || data_len > it->remaining) {
        /* DataLen incoerente: non possiamo più sapere dove inizia il dataset
         * successivo, quindi scartiamo il resto del datagramma. */
        it->remaining = 0;
        return Z21_ERR_MALFORMED;
    }

    *dataset = it->cursor;
    *len = data_len;
    it->cursor += data_len;
    it->remaining -= data_len;
    return 1;
}

/* ------------------------------------------------------------------------ */
/* Indirizzi loco (spec. 4.1)                                                */
/* ------------------------------------------------------------------------ */

int z21_loco_address_encode(uint16_t address, uint8_t *msb, uint8_t *lsb)
{
    if (!msb || !lsb || address == 0 || address > Z21_LOCO_ADDR_MAX)
        return Z21_ERR_INVALID_ARG;

    uint8_t hi = (uint8_t)((address >> 8) & 0x3F);
    /* "Per indirizzi >= 128 i due bit più alti di DB1 devono essere a 1." */
    if (address >= Z21_LOCO_ADDR_LONG_MIN)
        hi |= 0xC0;

    *msb = hi;
    *lsb = (uint8_t)(address & 0xFF);
    return Z21_OK;
}

uint16_t z21_loco_address_decode(uint8_t msb, uint8_t lsb)
{
    return (uint16_t)(((msb & 0x3F) << 8) | lsb);
}

/* ------------------------------------------------------------------------ */
/* Passi di velocità (spec. 4.2)                                             */
/*                                                                          */
/* Il byte RVVVVVVV ha R = direzione (1 = avanti) e V = velocità, ma la     */
/* codifica di V non è lineare:                                             */
/*                                                                          */
/*  - 128 passi: 0 = stop, 1 = e-stop, 2..127 = passi 1..126                */
/*  - 14 passi:  stessi valori su 4 bit: 0 stop, 1 e-stop, 2..15 = 1..14    */
/*  - 28 passi:  i 4 bit bassi come per 14 passi, più un bit "intermedio"   */
/*               V5 in posizione 4. Ricostruendo v = (VVVV << 1) | V5 si    */
/*               ottiene: 0-1 stop, 2-3 e-stop, 4..31 = passi 1..28.        */
/* ------------------------------------------------------------------------ */

uint8_t z21_speed_max(z21_speed_steps_t steps)
{
    switch (steps) {
    case Z21_SPEED_STEPS_14:  return 14;
    case Z21_SPEED_STEPS_28:  return 28;
    case Z21_SPEED_STEPS_128: return 126;
    }
    return 0;
}

int z21_speed_encode(z21_speed_steps_t steps, bool forward, uint8_t speed, uint8_t *out)
{
    if (!out)
        return Z21_ERR_INVALID_ARG;

    const uint8_t max = z21_speed_max(steps);
    if (max == 0)
        return Z21_ERR_INVALID_ARG;

    const bool estop = (speed == Z21_SPEED_EMERGENCY_STOP);
    if (!estop && speed > max)
        return Z21_ERR_INVALID_ARG;

    uint8_t v;
    switch (steps) {
    case Z21_SPEED_STEPS_14:
    case Z21_SPEED_STEPS_128:
        v = estop ? 1 : (speed == 0 ? 0 : (uint8_t)(speed + 1));
        break;
    case Z21_SPEED_STEPS_28:
    default: {
        if (estop) {
            v = 0x01;
        } else if (speed == 0) {
            v = 0x00;
        } else {
            const uint8_t lin = (uint8_t)(speed + 3);           /* 4..31 */
            v = (uint8_t)(((lin & 0x01) << 4) | (lin >> 1));    /* V5 + VVVV */
        }
        break;
    }
    }

    *out = (uint8_t)((forward ? 0x80 : 0x00) | v);
    return Z21_OK;
}

int z21_speed_decode(z21_speed_steps_t steps, uint8_t raw,
                     bool *forward, uint8_t *speed, bool *estop)
{
    if (!forward || !speed || !estop)
        return Z21_ERR_INVALID_ARG;

    *forward = (raw & 0x80) != 0;
    *estop = false;
    *speed = 0;

    switch (steps) {
    case Z21_SPEED_STEPS_14: {
        const uint8_t v = raw & 0x0F;
        if (v == 1) *estop = true;
        else if (v >= 2) *speed = (uint8_t)(v - 1);
        return Z21_OK;
    }
    case Z21_SPEED_STEPS_28: {
        const uint8_t lin = (uint8_t)(((raw & 0x0F) << 1) | ((raw >> 4) & 0x01));
        if (lin == 2 || lin == 3) *estop = true;
        else if (lin >= 4) *speed = (uint8_t)(lin - 3);
        return Z21_OK;
    }
    case Z21_SPEED_STEPS_128: {
        const uint8_t v = raw & 0x7F;
        if (v == 1) *estop = true;
        else if (v >= 2) *speed = (uint8_t)(v - 1);
        return Z21_OK;
    }
    }
    return Z21_ERR_INVALID_ARG;
}
