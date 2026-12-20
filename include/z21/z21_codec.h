/**
 * @file z21_codec.h
 * @brief Codifica e decodifica dei dataset Z21, senza alcun I/O.
 *
 * Il codec è il cuore "puro" della libreria: trasforma parametri C in byte
 * pronti da spedire e byte ricevuti in strutture z21_event_t. Non apre
 * socket, non alloca memoria e non conserva stato, quindi:
 *
 * - si testa senza centralina (vedi tests/test_codec.c);
 * - si può riusare con un trasporto diverso (es. un simulatore);
 * - ogni funzione è rientrante e thread-safe.
 *
 * Convenzione delle funzioni z21_encode_*:
 *
 *     int z21_encode_xxx(uint8_t *buf, size_t cap, ...parametri...);
 *
 * scrivono un dataset completo in @p buf e ritornano il numero di byte
 * scritti (> 0) oppure un z21_err_t negativo. Un buffer da
 * Z21_ENCODE_MAX_LEN byte basta sempre per i comandi qui definiti.
 */
#ifndef Z21_CODEC_H
#define Z21_CODEC_H

#include "z21_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Dimensione sufficiente per qualunque comando codificato da questo modulo. */
#define Z21_ENCODE_MAX_LEN 32

/* ======================================================================== */
/* Mattoni di base (spec. 1.2)                                               */
/* ======================================================================== */

/** Legge un uint16 little endian. */
static inline uint16_t z21_read_le16(const uint8_t *p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

/** Legge un uint32 little endian. */
static inline uint32_t z21_read_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/** Scrive un uint16 little endian. */
static inline void z21_write_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

/** Scrive un uint32 little endian. */
static inline void z21_write_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v);
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/** XOR di @p len byte: è il checksum dei messaggi X-BUS (spec. 1.2.2). */
uint8_t z21_xor(const uint8_t *data, size_t len);

/**
 * Costruisce un dataset LAN generico: DataLen | Header | data.
 * È la funzione su cui poggiano tutti gli altri encoder.
 */
int z21_encode_lan(uint8_t *buf, size_t cap, uint16_t header,
                   const uint8_t *data, size_t len);

/**
 * Costruisce un dataset X-BUS (Header 0x40): accoda automaticamente il
 * byte XOR calcolato su @p xbus (X-Header + DBn).
 */
int z21_encode_xbus(uint8_t *buf, size_t cap, const uint8_t *xbus, size_t len);

/* ======================================================================== */
/* Indirizzi e velocità                                                      */
/* ======================================================================== */

/**
 * Codifica un indirizzo loco nei due byte Adr_MSB/Adr_LSB (spec. 4.1):
 * per indirizzi >= 128 i due bit alti di MSB vanno a 1 (0xC0).
 */
int z21_loco_address_encode(uint16_t address, uint8_t *msb, uint8_t *lsb);

/** Operazione inversa: (MSB & 0x3F) << 8 | LSB. */
uint16_t z21_loco_address_decode(uint8_t msb, uint8_t lsb);

/**
 * Converte un passo logico nel byte RVVVVVVV del comando di guida (spec. 4.2).
 *
 * @param steps    14, 28 o 128
 * @param forward  direzione
 * @param speed    0 = stop, 1..max passo; Z21_SPEED_EMERGENCY_STOP = e-stop.
 *                 max = 14, 28 o 126.
 * @param out      byte codificato
 */
int z21_speed_encode(z21_speed_steps_t steps, bool forward, uint8_t speed, uint8_t *out);

/**
 * Operazione inversa di z21_speed_encode(): dal byte RVVVVVVV al passo logico.
 * @p estop è messo a true se il byte codifica "E-Stop" (speed vale allora 0).
 */
int z21_speed_decode(z21_speed_steps_t steps, uint8_t raw,
                     bool *forward, uint8_t *speed, bool *estop);

/** Passo massimo per un dato numero di speed steps (14, 28, 126). */
uint8_t z21_speed_max(z21_speed_steps_t steps);

/* ======================================================================== */
/* Encoder: sistema (spec. cap. 2)                                           */
/* ======================================================================== */

int z21_encode_get_serial_number(uint8_t *buf, size_t cap);          /* 2.1  */
int z21_encode_logoff(uint8_t *buf, size_t cap);                     /* 2.2  */
int z21_encode_get_version(uint8_t *buf, size_t cap);                /* 2.3  */
int z21_encode_get_status(uint8_t *buf, size_t cap);                 /* 2.4  */
int z21_encode_set_track_power(uint8_t *buf, size_t cap, bool on);   /* 2.5/2.6 */
int z21_encode_set_stop(uint8_t *buf, size_t cap);                   /* 2.13 */
int z21_encode_get_firmware_version(uint8_t *buf, size_t cap);       /* 2.15 */
int z21_encode_set_broadcast_flags(uint8_t *buf, size_t cap, uint32_t flags); /* 2.16 */
int z21_encode_get_broadcast_flags(uint8_t *buf, size_t cap);        /* 2.17 */
int z21_encode_systemstate_getdata(uint8_t *buf, size_t cap);        /* 2.19 */
int z21_encode_get_hwinfo(uint8_t *buf, size_t cap);                 /* 2.20 */
int z21_encode_get_code(uint8_t *buf, size_t cap);                   /* 2.21 */

/* ======================================================================== */
/* Encoder: impostazioni (spec. cap. 3)                                      */
/* ======================================================================== */

int z21_encode_get_loco_mode(uint8_t *buf, size_t cap, uint16_t address);
int z21_encode_set_loco_mode(uint8_t *buf, size_t cap, uint16_t address,
                             z21_output_format_t format);
int z21_encode_get_turnout_mode(uint8_t *buf, size_t cap, uint16_t address);
int z21_encode_set_turnout_mode(uint8_t *buf, size_t cap, uint16_t address,
                                z21_output_format_t format);

/* ======================================================================== */
/* Encoder: guida (spec. cap. 4)                                             */
/* ======================================================================== */

int z21_encode_get_loco_info(uint8_t *buf, size_t cap, uint16_t address);     /* 4.1 */
int z21_encode_set_loco_drive(uint8_t *buf, size_t cap, uint16_t address,      /* 4.2 */
                              z21_speed_steps_t steps, bool forward, uint8_t speed);
int z21_encode_set_loco_function(uint8_t *buf, size_t cap, uint16_t address,   /* 4.3.1 */
                                 uint8_t function, z21_fn_action_t action);
int z21_encode_set_loco_e_stop(uint8_t *buf, size_t cap, uint16_t address);    /* 4.5 */
int z21_encode_purge_loco(uint8_t *buf, size_t cap, uint16_t address);         /* 4.6 */

/* ======================================================================== */
/* Encoder: accessori (spec. cap. 5)                                         */
/* ======================================================================== */

int z21_encode_get_turnout_info(uint8_t *buf, size_t cap, uint16_t address);   /* 5.1 */
/**
 * LAN_X_SET_TURNOUT (spec. 5.2).
 * @param output2  false = uscita 1 (P=0), true = uscita 2 (P=1)
 * @param activate true = attiva l'uscita, false = disattiva
 * @param queue    true = mette in coda nella Z21 (Q=1, FW >= 1.24)
 */
int z21_encode_set_turnout(uint8_t *buf, size_t cap, uint16_t address,
                           bool output2, bool activate, bool queue);

/* ======================================================================== */
/* Decodifica                                                                */
/* ======================================================================== */

/**
 * Iteratore sui dataset contenuti in un datagramma UDP (spec. 1.3).
 * Uso tipico:
 *
 *     z21_dataset_iter_t it;
 *     const uint8_t *ds; size_t len;
 *     z21_dataset_iter_init(&it, buf, n);
 *     while (z21_dataset_next(&it, &ds, &len) > 0) { ... }
 */
typedef struct z21_dataset_iter {
    const uint8_t *cursor;
    size_t         remaining;
} z21_dataset_iter_t;

void z21_dataset_iter_init(z21_dataset_iter_t *it, const uint8_t *buf, size_t len);

/**
 * Estrae il prossimo dataset.
 * @return 1 se trovato, 0 a fine buffer, Z21_ERR_MALFORMED se DataLen è
 *         incoerente (l'iteratore si ferma: il resto del datagramma non è
 *         più affidabile).
 */
int z21_dataset_next(z21_dataset_iter_t *it, const uint8_t **dataset, size_t *len);

/**
 * Decodifica UN dataset in un evento.
 *
 * Ritorna sempre un evento utilizzabile: se il dataset è valido ma non
 * riconosciuto il tipo è Z21_EVT_UNHANDLED; se è rovinato il tipo è
 * Z21_EVT_MALFORMED e il valore di ritorno è il codice di errore.
 *
 * @return Z21_OK oppure un errore negativo (evento MALFORMED).
 */
int z21_decode_dataset(const uint8_t *dataset, size_t len, z21_event_t *ev);

#ifdef __cplusplus
}
#endif

#endif /* Z21_CODEC_H */
