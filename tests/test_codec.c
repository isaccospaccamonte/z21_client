/**
 * @file test_codec.c
 * @brief Test del codec: i byte attesi sono quelli degli esempi della
 *        "Z21 LAN Protocol Specification" v1.13.
 *
 * Nessuna dipendenza esterna: un mini framework con due macro.
 */
#include "z21/z21.h"

#include <stdio.h>
#include <string.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                         \
    do {                                                                    \
        ++g_checks;                                                         \
        if (!(cond)) {                                                      \
            ++g_failures;                                                   \
            fprintf(stderr, "%s:%d: CHECK fallito: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                   \
    } while (0)

/* Confronta l'output di un encoder con i byte attesi. */
#define CHECK_BYTES(call, ...)                                              \
    do {                                                                    \
        const uint8_t exp_[] = { __VA_ARGS__ };                             \
        uint8_t got_[Z21_ENCODE_MAX_LEN];                                   \
        uint8_t *buf = got_; size_t cap = sizeof got_;                      \
        int n_ = (call);                                                    \
        ++g_checks;                                                         \
        if (n_ != (int)sizeof exp_ || memcmp(got_, exp_, sizeof exp_) != 0) { \
            ++g_failures;                                                   \
            fprintf(stderr, "%s:%d: %s -> n=%d, byte:", __FILE__, __LINE__, #call, n_); \
            for (int i_ = 0; i_ < n_; ++i_) fprintf(stderr, " %02X", got_[i_]); \
            fprintf(stderr, "\n");                                          \
        }                                                                   \
    } while (0)

/* ------------------------------------------------------------------------ */

static void test_system_encoders(void)
{
    CHECK_BYTES(z21_encode_get_serial_number(buf, cap), 0x04, 0x00, 0x10, 0x00);
    CHECK_BYTES(z21_encode_logoff(buf, cap),            0x04, 0x00, 0x30, 0x00);
    CHECK_BYTES(z21_encode_get_version(buf, cap),       0x07, 0x00, 0x40, 0x00, 0x21, 0x21, 0x00);
    CHECK_BYTES(z21_encode_get_status(buf, cap),        0x07, 0x00, 0x40, 0x00, 0x21, 0x24, 0x05);
    CHECK_BYTES(z21_encode_set_track_power(buf, cap, false), 0x07, 0x00, 0x40, 0x00, 0x21, 0x80, 0xA1);
    CHECK_BYTES(z21_encode_set_track_power(buf, cap, true),  0x07, 0x00, 0x40, 0x00, 0x21, 0x81, 0xA0);
    CHECK_BYTES(z21_encode_set_stop(buf, cap),          0x06, 0x00, 0x40, 0x00, 0x80, 0x80);
    CHECK_BYTES(z21_encode_get_firmware_version(buf, cap), 0x07, 0x00, 0x40, 0x00, 0xF1, 0x0A, 0xFB);
    CHECK_BYTES(z21_encode_set_broadcast_flags(buf, cap, Z21_BC_DRIVING_SWITCHING | Z21_BC_SYSTEM_STATE | Z21_BC_ALL_LOCO_INFO),
                0x08, 0x00, 0x50, 0x00, 0x01, 0x01, 0x01, 0x00);
    CHECK_BYTES(z21_encode_get_broadcast_flags(buf, cap), 0x04, 0x00, 0x51, 0x00);
    CHECK_BYTES(z21_encode_systemstate_getdata(buf, cap), 0x04, 0x00, 0x85, 0x00);
    CHECK_BYTES(z21_encode_get_hwinfo(buf, cap),        0x04, 0x00, 0x1A, 0x00);
    CHECK_BYTES(z21_encode_get_code(buf, cap),          0x04, 0x00, 0x18, 0x00);
    CHECK_BYTES(z21_encode_set_loco_mode(buf, cap, 0x1234, Z21_FORMAT_MM),
                0x07, 0x00, 0x61, 0x00, 0x12, 0x34, 0x01);
}

static void test_loco_encoders(void)
{
    /* Indirizzo corto 3, 128 passi, avanti, passo 10 -> RVVVVVVV = 0x8B. */
    CHECK_BYTES(z21_encode_set_loco_drive(buf, cap, 3, Z21_SPEED_STEPS_128, true, 10),
                0x0A, 0x00, 0x40, 0x00, 0xE4, 0x13, 0x00, 0x03, 0x8B, 0x7F);

    /* Indirizzo lungo 1000 = 0x03E8: MSB con i due bit alti a 1 -> 0xC3. */
    CHECK_BYTES(z21_encode_get_loco_info(buf, cap, 1000),
                0x09, 0x00, 0x40, 0x00, 0xE3, 0xF0, 0xC3, 0xE8, (uint8_t)(0xE3 ^ 0xF0 ^ 0xC3 ^ 0xE8));

    /* F0 toggle sulla loco 3: TT = 10 -> 0x80. */
    CHECK_BYTES(z21_encode_set_loco_function(buf, cap, 3, 0, Z21_FN_TOGGLE),
                0x0A, 0x00, 0x40, 0x00, 0xE4, 0xF8, 0x00, 0x03, 0x80, (uint8_t)(0xE4 ^ 0xF8 ^ 0x03 ^ 0x80));

    CHECK_BYTES(z21_encode_set_loco_e_stop(buf, cap, 3),
                0x08, 0x00, 0x40, 0x00, 0x92, 0x00, 0x03, (uint8_t)(0x92 ^ 0x03));

    /* E-stop via comando di guida: V = 1. */
    CHECK_BYTES(z21_encode_set_loco_drive(buf, cap, 3, Z21_SPEED_STEPS_128, false, Z21_SPEED_EMERGENCY_STOP),
                0x0A, 0x00, 0x40, 0x00, 0xE4, 0x13, 0x00, 0x03, 0x01, (uint8_t)(0xE4 ^ 0x13 ^ 0x03 ^ 0x01));

    /* Argomenti non validi. */
    uint8_t b[Z21_ENCODE_MAX_LEN];
    CHECK(z21_encode_set_loco_drive(b, sizeof b, 0, Z21_SPEED_STEPS_128, true, 1) == Z21_ERR_INVALID_ARG);
    CHECK(z21_encode_set_loco_drive(b, sizeof b, 3, Z21_SPEED_STEPS_128, true, 127) == Z21_ERR_INVALID_ARG);
    CHECK(z21_encode_set_loco_drive(b, sizeof b, 3, Z21_SPEED_STEPS_14, true, 15) == Z21_ERR_INVALID_ARG);
    CHECK(z21_encode_set_loco_function(b, sizeof b, 3, 32, Z21_FN_ON) == Z21_ERR_INVALID_ARG);
    CHECK(z21_encode_get_serial_number(b, 3) == Z21_ERR_BUFFER_TOO_SMALL);
}

static void test_turnout_encoders(void)
{
    /* Esempio spec. 5.2: attiva scambio #5 uscita 2 -> FAdr 4, 0x89. */
    CHECK_BYTES(z21_encode_set_turnout(buf, cap, 4, true, true, false),
                0x09, 0x00, 0x40, 0x00, 0x53, 0x00, 0x04, 0x89, (uint8_t)(0x53 ^ 0x04 ^ 0x89));
    /* Con coda (Q=1): 0xA9. */
    CHECK_BYTES(z21_encode_set_turnout(buf, cap, 24, true, true, true),
                0x09, 0x00, 0x40, 0x00, 0x53, 0x00, 0x18, 0xA9, (uint8_t)(0x53 ^ 0x18 ^ 0xA9));
    CHECK_BYTES(z21_encode_get_turnout_info(buf, cap, 4),
                0x08, 0x00, 0x40, 0x00, 0x43, 0x00, 0x04, (uint8_t)(0x43 ^ 0x04));
}

static void test_speed_roundtrip(void)
{
    const z21_speed_steps_t all[] = { Z21_SPEED_STEPS_14, Z21_SPEED_STEPS_28, Z21_SPEED_STEPS_128 };
    for (size_t k = 0; k < 3; ++k) {
        const uint8_t max = z21_speed_max(all[k]);
        for (int dir = 0; dir < 2; ++dir) {
            for (uint8_t s = 0; s <= max; ++s) {
                uint8_t raw, back; bool fwd, estop;
                CHECK(z21_speed_encode(all[k], dir != 0, s, &raw) == Z21_OK);
                CHECK(z21_speed_decode(all[k], raw, &fwd, &back, &estop) == Z21_OK);
                CHECK(back == s && fwd == (dir != 0) && !estop);
            }
        }
    }

    /* Valori della tabella "DCC 28" della spec. 4.2. */
    uint8_t raw;
    z21_speed_encode(Z21_SPEED_STEPS_28, false, 1, &raw);  CHECK(raw == 0x02);
    z21_speed_encode(Z21_SPEED_STEPS_28, false, 2, &raw);  CHECK(raw == 0x12);
    z21_speed_encode(Z21_SPEED_STEPS_28, false, 13, &raw); CHECK(raw == 0x08);
    z21_speed_encode(Z21_SPEED_STEPS_28, true, 28, &raw);  CHECK(raw == 0x9F);
    /* 128 passi: passo 126 = 0x7F. */
    z21_speed_encode(Z21_SPEED_STEPS_128, false, 126, &raw); CHECK(raw == 0x7F);

    bool fwd, estop; uint8_t sp;
    z21_speed_decode(Z21_SPEED_STEPS_28, 0x11, &fwd, &sp, &estop); /* "E-Stop1" */
    CHECK(estop && sp == 0);
}

static void test_decode_system(void)
{
    z21_event_t ev;

    /* Esempio spec. 2.15: firmware 1.23 */
    const uint8_t fw[] = { 0x09, 0x00, 0x40, 0x00, 0xF3, 0x0A, 0x01, 0x23, 0xDB };
    CHECK(z21_decode_dataset(fw, sizeof fw, &ev) == Z21_OK);
    CHECK(ev.type == Z21_EVT_FIRMWARE_VERSION && ev.data.firmware.major == 1 && ev.data.firmware.minor == 23);

    /* Esempio spec. 2.20: HW 0x200, FW 1.20 */
    const uint8_t hw[] = { 0x0C, 0x00, 0x1A, 0x00, 0x00, 0x02, 0x00, 0x00, 0x20, 0x01, 0x00, 0x00 };
    CHECK(z21_decode_dataset(hw, sizeof hw, &ev) == Z21_OK);
    CHECK(ev.type == Z21_EVT_HW_INFO && ev.data.hw_info.hw_type == Z21_HWT_Z21_OLD);
    CHECK(ev.data.hw_info.firmware.major == 1 && ev.data.hw_info.firmware.minor == 20);

    const uint8_t sn[] = { 0x08, 0x00, 0x10, 0x00, 0x78, 0x56, 0x34, 0x12 };
    CHECK(z21_decode_dataset(sn, sizeof sn, &ev) == Z21_OK);
    CHECK(ev.type == Z21_EVT_SERIAL_NUMBER && ev.data.serial_number == 0x12345678u);

    const uint8_t on[]  = { 0x07, 0x00, 0x40, 0x00, 0x61, 0x01, 0x60 };
    const uint8_t off[] = { 0x07, 0x00, 0x40, 0x00, 0x61, 0x00, 0x61 };
    const uint8_t sc[]  = { 0x07, 0x00, 0x40, 0x00, 0x61, 0x08, 0x69 };
    const uint8_t stp[] = { 0x07, 0x00, 0x40, 0x00, 0x81, 0x00, 0x81 };
    const uint8_t unk[] = { 0x07, 0x00, 0x40, 0x00, 0x61, 0x82, 0xE3 };
    z21_decode_dataset(on, sizeof on, &ev);   CHECK(ev.type == Z21_EVT_TRACK_POWER_ON);
    z21_decode_dataset(off, sizeof off, &ev); CHECK(ev.type == Z21_EVT_TRACK_POWER_OFF);
    z21_decode_dataset(sc, sizeof sc, &ev);   CHECK(ev.type == Z21_EVT_SHORT_CIRCUIT);
    z21_decode_dataset(stp, sizeof stp, &ev); CHECK(ev.type == Z21_EVT_STOPPED);
    z21_decode_dataset(unk, sizeof unk, &ev); CHECK(ev.type == Z21_EVT_UNKNOWN_COMMAND);

    const uint8_t st[] = { 0x08, 0x00, 0x40, 0x00, 0x62, 0x22, 0x02, 0x62 ^ 0x22 ^ 0x02 };
    z21_decode_dataset(st, sizeof st, &ev);
    CHECK(ev.type == Z21_EVT_STATUS && ev.data.central_state == Z21_CS_TRACK_VOLTAGE_OFF);

    /* SystemState: main 1200 mA, temp 35 °C, supply 18000 mV, vcc 16000 mV. */
    const uint8_t ss[] = { 0x14, 0x00, 0x84, 0x00,
                           0xB0, 0x04,  0x00, 0x00,  0xA0, 0x04,  0x23, 0x00,
                           0x50, 0x46,  0x80, 0x3E,  0x00, 0x00,  0x00, 0x39 };
    CHECK(z21_decode_dataset(ss, sizeof ss, &ev) == Z21_OK);
    CHECK(ev.type == Z21_EVT_SYSTEM_STATE);
    CHECK(ev.data.system_state.main_current_ma == 1200);
    CHECK(ev.data.system_state.temperature_c == 35);
    CHECK(ev.data.system_state.supply_voltage_mv == 18000);
    CHECK(ev.data.system_state.vcc_voltage_mv == 16000);
    CHECK(ev.data.system_state.capabilities == 0x39);
}

static void test_decode_loco_info(void)
{
    /* Loco 3, 128 passi, avanti passo 10, F0+F1+F3, F5. */
    const uint8_t x[] = { 0xEF, 0x00, 0x03, 0x04, 0x8B, 0x15, 0x01, 0x00, 0x00 };
    uint8_t buf[Z21_ENCODE_MAX_LEN];
    int n = z21_encode_xbus(buf, sizeof buf, x, sizeof x);
    CHECK(n == 14);

    z21_event_t ev;
    CHECK(z21_decode_dataset(buf, (size_t)n, &ev) == Z21_OK);
    CHECK(ev.type == Z21_EVT_LOCO_INFO);
    CHECK(ev.data.loco_info.address == 3);
    CHECK(ev.data.loco_info.speed_steps == Z21_SPEED_STEPS_128);
    CHECK(ev.data.loco_info.forward && ev.data.loco_info.speed == 10);
    CHECK(ev.data.loco_info.functions == 0x2Bu);
    CHECK(ev.data.loco_info.function_count == 29);
    CHECK(!ev.data.loco_info.busy);

    /* Indirizzo lungo con bit 0xC0 da ignorare. */
    const uint8_t x2[] = { 0xEF, 0xC3, 0xE8, 0x0A, 0x00, 0x00 };
    n = z21_encode_xbus(buf, sizeof buf, x2, sizeof x2);
    z21_decode_dataset(buf, (size_t)n, &ev);
    CHECK(ev.data.loco_info.address == 1000 && ev.data.loco_info.busy);
    CHECK(ev.data.loco_info.speed_steps == Z21_SPEED_STEPS_28);
}

static void test_decode_errors_and_iteration(void)
{
    z21_event_t ev;

    /* Checksum sbagliato. */
    const uint8_t bad[] = { 0x07, 0x00, 0x40, 0x00, 0x61, 0x01, 0x61 };
    CHECK(z21_decode_dataset(bad, sizeof bad, &ev) == Z21_ERR_CHECKSUM);
    CHECK(ev.type == Z21_EVT_MALFORMED);

    /* Troncato. */
    const uint8_t sn[] = { 0x06, 0x00, 0x10, 0x00, 0x01, 0x02 };
    CHECK(z21_decode_dataset(sn, sizeof sn, &ev) == Z21_ERR_MALFORMED);

    /* Header sconosciuto -> UNHANDLED con raw disponibile. */
    const uint8_t rm[] = { 0x05, 0x00, 0x81, 0x00, 0x00 };
    CHECK(z21_decode_dataset(rm, sizeof rm, &ev) == Z21_OK);
    CHECK(ev.type == Z21_EVT_UNHANDLED && ev.header == Z21_LAN_RMBUS_GETDATA && ev.raw_len == 5);

    /* Più dataset in un datagramma (spec. 1.3). */
    const uint8_t multi[] = { 0x07, 0x00, 0x40, 0x00, 0x61, 0x01, 0x60,
                              0x08, 0x00, 0x10, 0x00, 0x01, 0x00, 0x00, 0x00,
                              0x04, 0x00, 0x30, 0x00 };
    z21_dataset_iter_t it;
    const uint8_t *ds; size_t len; int count = 0;
    z21_dataset_iter_init(&it, multi, sizeof multi);
    while (z21_dataset_next(&it, &ds, &len) > 0)
        ++count;
    CHECK(count == 3);

    /* DataLen che esce dal buffer. */
    const uint8_t trunc[] = { 0x04, 0x00, 0x30, 0x00, 0x20, 0x00, 0x10 };
    z21_dataset_iter_init(&it, trunc, sizeof trunc);
    CHECK(z21_dataset_next(&it, &ds, &len) == 1);
    CHECK(z21_dataset_next(&it, &ds, &len) == Z21_ERR_MALFORMED);
    CHECK(z21_dataset_next(&it, &ds, &len) == 0);
}

int main(void)
{
    test_system_encoders();
    test_loco_encoders();
    test_turnout_encoders();
    test_speed_roundtrip();
    test_decode_system();
    test_decode_loco_info();
    test_decode_errors_and_iteration();

    printf("%d controlli, %d falliti\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
