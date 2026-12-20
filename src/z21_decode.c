/**
 * @file z21_decode.c
 * @brief Decodifica dei dataset Z21 -> client in strutture z21_event_t.
 *
 * Flusso:
 *
 *   z21_decode_dataset()
 *     ├─ Header 0x40  -> decode_xbus()  verifica XOR e smista per X-Header
 *     └─ altri Header -> decode_lan()   smista per Header LAN
 *
 * Regola generale: un dataset più CORTO del previsto è MALFORMED, uno più
 * LUNGO è accettato (la spec. si riserva di aggiungere byte in coda, ad es.
 * LAN_X_LOCO_INFO o SystemState.Capabilities con i nuovi firmware).
 */
#include "z21/z21_codec.h"
#include "z21/z21_protocol.h"

#include <string.h>

/* Converte un byte BCD (0x43 -> 43). */
static uint8_t bcd(uint8_t v)
{
    return (uint8_t)(((v >> 4) * 10) + (v & 0x0F));
}

static int malformed(z21_event_t *ev, int err)
{
    ev->type = Z21_EVT_MALFORMED;
    ev->error = err;
    return err;
}

/* ------------------------------------------------------------------------ */
/* LAN_X_LOCO_INFO (spec. 4.4)                                               */
/*                                                                          */
/*   DB0 Adr_MSB  DB1 Adr_LSB                                               */
/*   DB2 0000MBKKK  KKK: 0 = 14, 2 = 28, 4 = 128 passi; B = busy; M = MM     */
/*   DB3 RVVVVVVV   direzione + velocità (stessa codifica del comando 4.2)  */
/*   DB4 0DSLFGHJ   D doppia trazione, S smartsearch, L=F0, F..J = F4..F1   */
/*   DB5 F5-F12  DB6 F13-F20  DB7 F21-F28  DB8 F29-F31 (FW >= 1.42)          */
/* ------------------------------------------------------------------------ */
static int decode_loco_info(const uint8_t *db, size_t n, z21_event_t *ev)
{
    if (n < 5)
        return malformed(ev, Z21_ERR_MALFORMED);

    z21_loco_info_t *li = &ev->data.loco_info;
    memset(li, 0, sizeof *li);

    li->address = z21_loco_address_decode(db[0], db[1]);

    li->busy  = (db[2] & 0x08) != 0;
    li->is_mm = (db[2] & 0x10) != 0;   /* ipotesi: il bit M è il bit 4, la tabella della spec. è ambigua */
    switch (db[2] & 0x07) {
    case 0:  li->speed_steps = Z21_SPEED_STEPS_14;  break;
    case 2:  li->speed_steps = Z21_SPEED_STEPS_28;  break;
    default: li->speed_steps = Z21_SPEED_STEPS_128; break;  /* 4 = 128 */
    }

    z21_speed_decode(li->speed_steps, db[3], &li->forward, &li->speed, &li->emergency_stop);

    li->double_traction = (db[4] & 0x40) != 0;
    li->smartsearch     = (db[4] & 0x20) != 0;

    /* Ricostruiamo una bitmask lineare: bit n = Fn. */
    uint32_t fn = 0;
    if (db[4] & 0x10) fn |= 1u << 0;            /* F0 (luci) */
    fn |= (uint32_t)(db[4] & 0x0F) << 1;         /* F1..F4 */
    li->function_count = 5;
    if (n > 5) { fn |= (uint32_t)db[5] << 5;  li->function_count = 13; }  /* F5..F12  */
    if (n > 6) { fn |= (uint32_t)db[6] << 13; li->function_count = 21; }  /* F13..F20 */
    if (n > 7) { fn |= (uint32_t)db[7] << 21; li->function_count = 29; }  /* F21..F28 */
    if (n > 8) { fn |= (uint32_t)(db[8] & 0x07) << 29; li->function_count = 32; } /* F29..F31 */
    li->functions = fn;

    ev->type = Z21_EVT_LOCO_INFO;
    return Z21_OK;
}

/* ------------------------------------------------------------------------ */
/* Messaggi X-BUS (Header 0x40)                                              */
/* ------------------------------------------------------------------------ */
static int decode_xbus(const uint8_t *data, size_t len, z21_event_t *ev)
{
    /* Servono almeno X-Header + XOR. */
    if (len < 2)
        return malformed(ev, Z21_ERR_MALFORMED);

    /* Lo XOR di tutti i byte, checksum compreso, deve fare 0. */
    if (z21_xor(data, len) != 0)
        return malformed(ev, Z21_ERR_CHECKSUM);

    const uint8_t xh = data[0];
    const uint8_t *db = data + 1;     /* DB0... */
    const size_t n = len - 2;          /* numero di DB, escluso lo XOR */

    switch (xh) {
    case Z21_X_BC_HDR:                 /* 0x61: broadcast di binario e NACK */
        if (n < 1) break;
        switch (db[0]) {
        case Z21_X_BC_TRACK_POWER_OFF:  ev->type = Z21_EVT_TRACK_POWER_OFF;  return Z21_OK;
        case Z21_X_BC_TRACK_POWER_ON:   ev->type = Z21_EVT_TRACK_POWER_ON;   return Z21_OK;
        case Z21_X_BC_PROGRAMMING_MODE: ev->type = Z21_EVT_PROGRAMMING_MODE; return Z21_OK;
        case Z21_X_BC_TRACK_SHORT:      ev->type = Z21_EVT_SHORT_CIRCUIT;    return Z21_OK;
        case Z21_X_UNKNOWN_COMMAND:     ev->type = Z21_EVT_UNKNOWN_COMMAND;  return Z21_OK;
        default: break;                 /* CV NACK ecc.: non ancora gestiti */
        }
        break;

    case Z21_X_STATUS_CHANGED_HDR:     /* 0x62 0x22 <status> (spec. 2.12) */
        if (n >= 2 && db[0] == Z21_X_STATUS_CHANGED_DB0) {
            ev->type = Z21_EVT_STATUS;
            ev->data.central_state = db[1];
            return Z21_OK;
        }
        break;

    case Z21_X_VERSION_HDR:            /* 0x63 0x21 <xbus> <id> (spec. 2.3) */
        if (n >= 3 && db[0] == Z21_X_VERSION_DB0) {
            ev->type = Z21_EVT_XBUS_VERSION;
            ev->data.xbus_version.xbus_version = db[1];
            ev->data.xbus_version.command_station = db[2];
            return Z21_OK;
        }
        break;

    case Z21_X_BC_STOPPED_HDR:         /* 0x81 0x00 (spec. 2.14) */
        if (n >= 1 && db[0] == Z21_X_BC_STOPPED_DB0) {
            ev->type = Z21_EVT_STOPPED;
            return Z21_OK;
        }
        break;

    case Z21_X_FIRMWARE_VERSION_HDR:   /* 0xF3 0x0A <MSB BCD> <LSB BCD> (spec. 2.15) */
        if (n >= 3 && db[0] == Z21_X_FIRMWARE_VERSION_DB0) {
            ev->type = Z21_EVT_FIRMWARE_VERSION;
            ev->data.firmware.major = bcd(db[1]);
            ev->data.firmware.minor = bcd(db[2]);
            return Z21_OK;
        }
        break;

    case Z21_X_TURNOUT_INFO:           /* 0x43 MSB LSB 000000ZZ (spec. 5.3) */
        if (n >= 3) {
            ev->type = Z21_EVT_TURNOUT_INFO;
            ev->data.turnout_info.address = (uint16_t)((db[0] << 8) | db[1]);
            ev->data.turnout_info.state = (z21_turnout_state_t)(db[2] & 0x03);
            return Z21_OK;
        }
        return malformed(ev, Z21_ERR_MALFORMED);

    case Z21_X_LOCO_INFO:              /* 0xEF ... (spec. 4.4) */
        return decode_loco_info(db, n, ev);

    default:
        break;
    }

    ev->type = Z21_EVT_UNHANDLED;
    return Z21_OK;
}

/* ------------------------------------------------------------------------ */
/* Messaggi LAN "nativi"                                                     */
/* ------------------------------------------------------------------------ */

/* Verifica che il payload abbia almeno @p need byte. */
#define REQUIRE(need) do { if (len < (need)) return malformed(ev, Z21_ERR_MALFORMED); } while (0)

static int decode_lan(uint16_t header, const uint8_t *data, size_t len, z21_event_t *ev)
{
    switch (header) {
    case Z21_LAN_GET_SERIAL_NUMBER:        /* 2.1: uint32 LE */
        REQUIRE(4);
        ev->type = Z21_EVT_SERIAL_NUMBER;
        ev->data.serial_number = z21_read_le32(data);
        return Z21_OK;

    case Z21_LAN_GET_HWINFO: {             /* 2.20: HwType LE32, FW LE32 in BCD */
        REQUIRE(8);
        const uint32_t fw = z21_read_le32(data + 4);
        ev->type = Z21_EVT_HW_INFO;
        ev->data.hw_info.hw_type = z21_read_le32(data);
        ev->data.hw_info.firmware.major = bcd((uint8_t)(fw >> 8));
        ev->data.hw_info.firmware.minor = bcd((uint8_t)fw);
        return Z21_OK;
    }

    case Z21_LAN_GET_CODE:                 /* 2.21: uint8 */
        REQUIRE(1);
        ev->type = Z21_EVT_CODE;
        ev->data.code = data[0];
        return Z21_OK;

    case Z21_LAN_GET_BROADCASTFLAGS:       /* 2.17: uint32 LE */
        REQUIRE(4);
        ev->type = Z21_EVT_BROADCAST_FLAGS;
        ev->data.broadcast_flags = z21_read_le32(data);
        return Z21_OK;

    case Z21_LAN_GET_LOCOMODE:             /* 3.1: addr BE16, mode */
    case Z21_LAN_GET_TURNOUTMODE:          /* 3.3 */
        REQUIRE(3);
        ev->type = header == Z21_LAN_GET_LOCOMODE ? Z21_EVT_LOCO_MODE : Z21_EVT_TURNOUT_MODE;
        ev->data.mode_info.address = (uint16_t)((data[0] << 8) | data[1]);
        ev->data.mode_info.format = data[2] ? Z21_FORMAT_MM : Z21_FORMAT_DCC;
        return Z21_OK;

    case Z21_LAN_SYSTEMSTATE_DATACHANGED: { /* 2.18: 16 byte (Capabilities da FW 1.42) */
        REQUIRE(14);
        z21_system_state_t *s = &ev->data.system_state;
        s->main_current_ma          = (int16_t)z21_read_le16(data + 0);
        s->prog_current_ma          = (int16_t)z21_read_le16(data + 2);
        s->filtered_main_current_ma = (int16_t)z21_read_le16(data + 4);
        s->temperature_c            = (int16_t)z21_read_le16(data + 6);
        s->supply_voltage_mv        = z21_read_le16(data + 8);
        s->vcc_voltage_mv           = z21_read_le16(data + 10);
        s->central_state            = data[12];
        s->central_state_ex         = data[13];
        s->capabilities             = len >= 16 ? data[15] : 0;
        ev->type = Z21_EVT_SYSTEM_STATE;
        return Z21_OK;
    }

    default:
        ev->type = Z21_EVT_UNHANDLED;
        return Z21_OK;
    }
}

#undef REQUIRE

/* ------------------------------------------------------------------------ */
/* Punto d'ingresso                                                          */
/* ------------------------------------------------------------------------ */

int z21_decode_dataset(const uint8_t *dataset, size_t len, z21_event_t *ev)
{
    if (!ev)
        return Z21_ERR_INVALID_ARG;

    memset(ev, 0, sizeof *ev);
    ev->raw = dataset;
    ev->raw_len = len;

    if (!dataset || len < Z21_DATASET_MIN_LEN)
        return malformed(ev, Z21_ERR_MALFORMED);
    if (z21_read_le16(dataset) != len)
        return malformed(ev, Z21_ERR_MALFORMED);

    ev->header = z21_read_le16(dataset + 2);
    const uint8_t *data = dataset + Z21_DATASET_MIN_LEN;
    const size_t data_len = len - Z21_DATASET_MIN_LEN;

    if (ev->header == Z21_LAN_X)
        return decode_xbus(data, data_len, ev);
    return decode_lan(ev->header, data, data_len, ev);
}
