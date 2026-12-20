/**
 * @file z21_encode.c
 * @brief Encoder dei comandi client -> Z21.
 *
 * Ogni funzione corrisponde a un paragrafo della specifica (indicato nel
 * commento) e si limita a disporre i byte nell'ordine giusto, delegando il
 * framing a z21_encode_lan() o z21_encode_xbus() (vedi z21_frame.c).
 *
 * Nei commenti "->" indica i byte attesi sul filo, presi dagli esempi della
 * specifica: sono gli stessi verificati in tests/test_codec.c.
 */
#include "z21/z21_codec.h"
#include "z21/z21_protocol.h"

/* Piccolo aiuto: dataset LAN senza payload (molte richieste sono così). */
static int encode_lan_empty(uint8_t *buf, size_t cap, uint16_t header)
{
    return z21_encode_lan(buf, cap, header, NULL, 0);
}

/* Piccolo aiuto: indirizzo a 16 bit big endian (capitolo 3 e 5). */
static void put_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFF);
}

/* ======================================================================== */
/* Capitolo 2: sistema, stato, versioni                                      */
/* ======================================================================== */

/* 2.1 LAN_GET_SERIAL_NUMBER  -> 04 00 10 00 */
int z21_encode_get_serial_number(uint8_t *buf, size_t cap)
{
    return encode_lan_empty(buf, cap, Z21_LAN_GET_SERIAL_NUMBER);
}

/* 2.2 LAN_LOGOFF  -> 04 00 30 00  (nessuna risposta) */
int z21_encode_logoff(uint8_t *buf, size_t cap)
{
    return encode_lan_empty(buf, cap, Z21_LAN_LOGOFF);
}

/* 2.3 LAN_X_GET_VERSION  -> 07 00 40 00 21 21 00 */
int z21_encode_get_version(uint8_t *buf, size_t cap)
{
    const uint8_t x[] = { Z21_X_GET_VERSION_HDR, Z21_X_GET_VERSION_DB0 };
    return z21_encode_xbus(buf, cap, x, sizeof x);
}

/* 2.4 LAN_X_GET_STATUS  -> 07 00 40 00 21 24 05 */
int z21_encode_get_status(uint8_t *buf, size_t cap)
{
    const uint8_t x[] = { Z21_X_GET_VERSION_HDR, Z21_X_GET_STATUS_DB0 };
    return z21_encode_xbus(buf, cap, x, sizeof x);
}

/*
 * 2.5 LAN_X_SET_TRACK_POWER_OFF -> 07 00 40 00 21 80 A1
 * 2.6 LAN_X_SET_TRACK_POWER_ON  -> 07 00 40 00 21 81 A0
 * La Z21 risponde con il broadcast LAN_X_BC_TRACK_POWER_OFF/ON (2.7/2.8).
 * POWER_ON termina anche l'arresto di emergenza e la modalità programmazione.
 */
int z21_encode_set_track_power(uint8_t *buf, size_t cap, bool on)
{
    const uint8_t x[] = {
        Z21_X_GET_VERSION_HDR,
        on ? Z21_X_TRACK_POWER_ON_DB0 : Z21_X_TRACK_POWER_OFF_DB0
    };
    return z21_encode_xbus(buf, cap, x, sizeof x);
}

/* 2.13 LAN_X_SET_STOP  -> 06 00 40 00 80 80  (loco ferme, tensione presente) */
int z21_encode_set_stop(uint8_t *buf, size_t cap)
{
    const uint8_t x[] = { Z21_X_SET_STOP };
    return z21_encode_xbus(buf, cap, x, sizeof x);
}

/* 2.15 LAN_X_GET_FIRMWARE_VERSION  -> 07 00 40 00 F1 0A FB */
int z21_encode_get_firmware_version(uint8_t *buf, size_t cap)
{
    const uint8_t x[] = { Z21_X_GET_FIRMWARE_HDR, Z21_X_GET_FIRMWARE_DB0 };
    return z21_encode_xbus(buf, cap, x, sizeof x);
}

/*
 * 2.16 LAN_SET_BROADCASTFLAGS  -> 08 00 50 00 <flags LE32>
 * I flag valgono per la coppia IP+porta e vanno reimpostati a ogni login.
 */
int z21_encode_set_broadcast_flags(uint8_t *buf, size_t cap, uint32_t flags)
{
    uint8_t d[4];
    z21_write_le32(d, flags);
    return z21_encode_lan(buf, cap, Z21_LAN_SET_BROADCASTFLAGS, d, sizeof d);
}

/* 2.17 LAN_GET_BROADCASTFLAGS  -> 04 00 51 00 */
int z21_encode_get_broadcast_flags(uint8_t *buf, size_t cap)
{
    return encode_lan_empty(buf, cap, Z21_LAN_GET_BROADCASTFLAGS);
}

/* 2.19 LAN_SYSTEMSTATE_GETDATA  -> 04 00 85 00 */
int z21_encode_systemstate_getdata(uint8_t *buf, size_t cap)
{
    return encode_lan_empty(buf, cap, Z21_LAN_SYSTEMSTATE_GETDATA);
}

/* 2.20 LAN_GET_HWINFO  -> 04 00 1A 00 */
int z21_encode_get_hwinfo(uint8_t *buf, size_t cap)
{
    return encode_lan_empty(buf, cap, Z21_LAN_GET_HWINFO);
}

/* 2.21 LAN_GET_CODE  -> 04 00 18 00 */
int z21_encode_get_code(uint8_t *buf, size_t cap)
{
    return encode_lan_empty(buf, cap, Z21_LAN_GET_CODE);
}

/* ======================================================================== */
/* Capitolo 3: impostazioni persistenti                                      */
/* Gli indirizzi qui sono a 16 bit BIG endian, senza i bit 0xC0.             */
/* ======================================================================== */

static int encode_mode_get(uint8_t *buf, size_t cap, uint16_t header, uint16_t address)
{
    uint8_t d[2];
    put_be16(d, address);
    return z21_encode_lan(buf, cap, header, d, sizeof d);
}

static int encode_mode_set(uint8_t *buf, size_t cap, uint16_t header, uint16_t address,
                           z21_output_format_t format)
{
    if (format != Z21_FORMAT_DCC && format != Z21_FORMAT_MM)
        return Z21_ERR_INVALID_ARG;
    uint8_t d[3];
    put_be16(d, address);
    d[2] = (uint8_t)format;
    return z21_encode_lan(buf, cap, header, d, sizeof d);
}

/* 3.1 LAN_GET_LOCOMODE  -> 06 00 60 00 <addr BE16> */
int z21_encode_get_loco_mode(uint8_t *buf, size_t cap, uint16_t address)
{
    return encode_mode_get(buf, cap, Z21_LAN_GET_LOCOMODE, address);
}

/* 3.2 LAN_SET_LOCOMODE  -> 07 00 61 00 <addr BE16> <mode> */
int z21_encode_set_loco_mode(uint8_t *buf, size_t cap, uint16_t address,
                             z21_output_format_t format)
{
    return encode_mode_set(buf, cap, Z21_LAN_SET_LOCOMODE, address, format);
}

/* 3.3 LAN_GET_TURNOUTMODE  -> 06 00 70 00 <addr BE16> */
int z21_encode_get_turnout_mode(uint8_t *buf, size_t cap, uint16_t address)
{
    return encode_mode_get(buf, cap, Z21_LAN_GET_TURNOUTMODE, address);
}

/* 3.4 LAN_SET_TURNOUTMODE  -> 07 00 71 00 <addr BE16> <mode> */
int z21_encode_set_turnout_mode(uint8_t *buf, size_t cap, uint16_t address,
                                z21_output_format_t format)
{
    return encode_mode_set(buf, cap, Z21_LAN_SET_TURNOUTMODE, address, format);
}

/* ======================================================================== */
/* Capitolo 4: guida                                                         */
/* ======================================================================== */

/*
 * Molti comandi di guida hanno la forma  X-Header | DB0 | Adr_MSB | Adr_LSB [| DB3]
 * Questo aiuto li costruisce tutti.
 */
static int encode_loco_cmd(uint8_t *buf, size_t cap, uint8_t xhdr, uint8_t db0,
                           uint16_t address, const uint8_t *tail, size_t tail_len)
{
    uint8_t x[6];
    if (tail_len > 2)
        return Z21_ERR_INVALID_ARG;

    x[0] = xhdr;
    x[1] = db0;
    int rc = z21_loco_address_encode(address, &x[2], &x[3]);
    if (rc < 0)
        return rc;
    for (size_t i = 0; i < tail_len; ++i)
        x[4 + i] = tail[i];
    return z21_encode_xbus(buf, cap, x, 4 + tail_len);
}

/*
 * 4.1 LAN_X_GET_LOCO_INFO  -> 09 00 40 00 E3 F0 MSB LSB XOR
 * Oltre a leggere lo stato, "sottoscrive" la loco: con il flag
 * Z21_BC_DRIVING_SWITCHING riceveremo ogni suo cambiamento (max 16 loco).
 */
int z21_encode_get_loco_info(uint8_t *buf, size_t cap, uint16_t address)
{
    return encode_loco_cmd(buf, cap, Z21_X_GET_LOCO_INFO_HDR, Z21_X_GET_LOCO_INFO_DB0,
                           address, NULL, 0);
}

/*
 * 4.2 LAN_X_SET_LOCO_DRIVE  -> 0A 00 40 00 E4 1S MSB LSB RVVVVVVV XOR
 * S: 0 = 14 passi, 2 = 28 passi, 3 = 128 passi.
 * La Z21 non risponde direttamente: manda LAN_X_LOCO_INFO ai sottoscrittori.
 */
int z21_encode_set_loco_drive(uint8_t *buf, size_t cap, uint16_t address,
                              z21_speed_steps_t steps, bool forward, uint8_t speed)
{
    uint8_t s;
    switch (steps) {
    case Z21_SPEED_STEPS_14:  s = 0; break;
    case Z21_SPEED_STEPS_28:  s = 2; break;
    case Z21_SPEED_STEPS_128: s = 3; break;
    default: return Z21_ERR_INVALID_ARG;
    }

    uint8_t rv;
    int rc = z21_speed_encode(steps, forward, speed, &rv);
    if (rc < 0)
        return rc;

    return encode_loco_cmd(buf, cap, Z21_X_SET_LOCO_HDR,
                           (uint8_t)(Z21_X_SET_LOCO_DRIVE_DB0 | s), address, &rv, 1);
}

/*
 * 4.3.1 LAN_X_SET_LOCO_FUNCTION  -> 0A 00 40 00 E4 F8 MSB LSB TTNNNNNN XOR
 * TT: 00 off, 01 on, 10 toggle.  NNNNNN: indice funzione (0 = F0 luci).
 * F29-F31 richiedono FW >= 1.42.
 */
int z21_encode_set_loco_function(uint8_t *buf, size_t cap, uint16_t address,
                                 uint8_t function, z21_fn_action_t action)
{
    if (function > 31 || (unsigned)action > Z21_FN_TOGGLE)
        return Z21_ERR_INVALID_ARG;

    const uint8_t db3 = (uint8_t)(((unsigned)action << 6) | (function & 0x3F));
    return encode_loco_cmd(buf, cap, Z21_X_SET_LOCO_HDR, Z21_X_SET_LOCO_FUNCTION_DB0,
                           address, &db3, 1);
}

/*
 * 4.5 LAN_X_SET_LOCO_E_STOP  -> 08 00 40 00 92 MSB LSB XOR   (FW >= 1.43)
 * Nota: qui non c'è DB0 fisso, l'indirizzo segue subito l'X-Header.
 */
int z21_encode_set_loco_e_stop(uint8_t *buf, size_t cap, uint16_t address)
{
    uint8_t x[3];
    x[0] = Z21_X_SET_LOCO_E_STOP;
    int rc = z21_loco_address_encode(address, &x[1], &x[2]);
    if (rc < 0)
        return rc;
    return z21_encode_xbus(buf, cap, x, sizeof x);
}

/* 4.6 LAN_X_PURGE_LOCO  -> 09 00 40 00 E3 44 MSB LSB XOR   (FW >= 1.43) */
int z21_encode_purge_loco(uint8_t *buf, size_t cap, uint16_t address)
{
    return encode_loco_cmd(buf, cap, Z21_X_GET_LOCO_INFO_HDR, Z21_X_PURGE_LOCO_DB0,
                           address, NULL, 0);
}

/* ======================================================================== */
/* Capitolo 5: accessori                                                     */
/* L'indirizzo FAdr parte da 0 (lo scambio "#1" della multiMaus è FAdr 0).   */
/* ======================================================================== */

/* 5.1 LAN_X_GET_TURNOUT_INFO  -> 08 00 40 00 43 FAdr_MSB FAdr_LSB XOR */
int z21_encode_get_turnout_info(uint8_t *buf, size_t cap, uint16_t address)
{
    uint8_t x[3] = { Z21_X_GET_TURNOUT_INFO, 0, 0 };
    put_be16(&x[1], address);
    return z21_encode_xbus(buf, cap, x, sizeof x);
}

/*
 * 5.2 LAN_X_SET_TURNOUT  -> 09 00 40 00 53 FAdr_MSB FAdr_LSB 10Q0A00P XOR
 * Esempio spec.: attiva scambio #5 uscita 2 = FAdr 4, DB2 0x89.
 */
int z21_encode_set_turnout(uint8_t *buf, size_t cap, uint16_t address,
                           bool output2, bool activate, bool queue)
{
    uint8_t x[4] = { Z21_X_SET_TURNOUT, 0, 0, 0 };
    put_be16(&x[1], address);
    x[3] = (uint8_t)(0x80 | (queue ? 0x20 : 0) | (activate ? 0x08 : 0) | (output2 ? 0x01 : 0));
    return z21_encode_xbus(buf, cap, x, sizeof x);
}
