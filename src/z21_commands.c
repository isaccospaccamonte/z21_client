/**
 * @file z21_commands.c
 * @brief Comandi del client: ognuno codifica un dataset e lo spedisce.
 *
 * Lo schema è sempre lo stesso, quindi lo racchiudiamo nella macro SEND():
 *
 *     uint8_t buf[Z21_ENCODE_MAX_LEN];
 *     int n = z21_encode_xxx(buf, sizeof buf, ...);   // byte o errore
 *     if (n < 0) return n;
 *     return z21_client_send_raw(c, buf, n);          // UDP verso la Z21
 *
 * Le risposte (quando previste) arrivano in modo asincrono nel callback.
 */
#include "z21/z21_client.h"
#include "z21/z21_codec.h"
#include "z21_client_internal.h"

#define SEND(encode_call)                                         \
    do {                                                          \
        if (!c) return Z21_ERR_INVALID_ARG;                       \
        uint8_t buf_[Z21_ENCODE_MAX_LEN];                         \
        uint8_t *buf = buf_;                                      \
        const size_t cap = sizeof buf_;                           \
        int n_ = (encode_call);                                   \
        if (n_ < 0) return n_;                                    \
        return z21_client_send_raw(c, buf_, (size_t)n_);          \
    } while (0)

/* --- Sistema ------------------------------------------------------------- */

int z21_get_serial_number(z21_client_t *c)    { SEND(z21_encode_get_serial_number(buf, cap)); }
int z21_get_hwinfo(z21_client_t *c)           { SEND(z21_encode_get_hwinfo(buf, cap)); }
int z21_get_code(z21_client_t *c)             { SEND(z21_encode_get_code(buf, cap)); }
int z21_get_xbus_version(z21_client_t *c)     { SEND(z21_encode_get_version(buf, cap)); }
int z21_get_firmware_version(z21_client_t *c) { SEND(z21_encode_get_firmware_version(buf, cap)); }
int z21_get_status(z21_client_t *c)           { SEND(z21_encode_get_status(buf, cap)); }
int z21_systemstate_getdata(z21_client_t *c)  { SEND(z21_encode_systemstate_getdata(buf, cap)); }
int z21_set_track_power(z21_client_t *c, bool on) { SEND(z21_encode_set_track_power(buf, cap, on)); }
int z21_set_stop(z21_client_t *c)             { SEND(z21_encode_set_stop(buf, cap)); }
int z21_get_broadcast_flags(z21_client_t *c)  { SEND(z21_encode_get_broadcast_flags(buf, cap)); }

int z21_set_broadcast_flags(z21_client_t *c, uint32_t flags)
{
    if (c)
        c->broadcast_flags = flags;
    SEND(z21_encode_set_broadcast_flags(buf, cap, flags));
}

/* --- Impostazioni -------------------------------------------------------- */

int z21_get_loco_mode(z21_client_t *c, uint16_t a)    { SEND(z21_encode_get_loco_mode(buf, cap, a)); }
int z21_get_turnout_mode(z21_client_t *c, uint16_t a) { SEND(z21_encode_get_turnout_mode(buf, cap, a)); }

int z21_set_loco_mode(z21_client_t *c, uint16_t a, z21_output_format_t f)
{
    SEND(z21_encode_set_loco_mode(buf, cap, a, f));
}

int z21_set_turnout_mode(z21_client_t *c, uint16_t a, z21_output_format_t f)
{
    SEND(z21_encode_set_turnout_mode(buf, cap, a, f));
}

/* --- Guida --------------------------------------------------------------- */

int z21_get_loco_info(z21_client_t *c, uint16_t a)   { SEND(z21_encode_get_loco_info(buf, cap, a)); }
int z21_set_loco_e_stop(z21_client_t *c, uint16_t a) { SEND(z21_encode_set_loco_e_stop(buf, cap, a)); }
int z21_purge_loco(z21_client_t *c, uint16_t a)      { SEND(z21_encode_purge_loco(buf, cap, a)); }

int z21_set_loco_drive(z21_client_t *c, uint16_t a, z21_speed_steps_t steps,
                       bool forward, uint8_t speed)
{
    SEND(z21_encode_set_loco_drive(buf, cap, a, steps, forward, speed));
}

int z21_set_loco_function(z21_client_t *c, uint16_t a, uint8_t fn, z21_fn_action_t action)
{
    SEND(z21_encode_set_loco_function(buf, cap, a, fn, action));
}

/* --- Accessori ----------------------------------------------------------- */

int z21_get_turnout_info(z21_client_t *c, uint16_t a) { SEND(z21_encode_get_turnout_info(buf, cap, a)); }

int z21_set_turnout(z21_client_t *c, uint16_t a, bool output2, bool activate, bool queue)
{
    SEND(z21_encode_set_turnout(buf, cap, a, output2, activate, queue));
}
