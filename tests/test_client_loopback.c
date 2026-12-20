/**
 * @file test_client_loopback.c
 * @brief Test end-to-end del client contro una "finta Z21" su 127.0.0.1.
 *
 * Verifica il percorso completo: socket, login con LAN_SET_BROADCASTFLAGS,
 * invio di un comando, ricezione di un datagramma con più dataset e
 * consegna degli eventi al callback, logoff alla chiusura.
 */
#define _POSIX_C_SOURCE 200809L
#include "z21/z21.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

typedef struct {
    int power_on, loco_info, malformed;
    uint16_t loco_addr;
    uint8_t loco_speed;
} seen_t;

static void on_event(const z21_event_t *ev, void *user)
{
    seen_t *s = (seen_t *)user;
    switch (ev->type) {
    case Z21_EVT_TRACK_POWER_ON: s->power_on++; break;
    case Z21_EVT_LOCO_INFO:
        s->loco_info++;
        s->loco_addr = ev->data.loco_info.address;
        s->loco_speed = ev->data.loco_info.speed;
        break;
    case Z21_EVT_MALFORMED: s->malformed++; break;
    default: break;
    }
}

/* La finta Z21 riceve un datagramma (timeout 1 s). */
static ssize_t fake_recv(int fd, uint8_t *buf, size_t cap, struct sockaddr_in *from)
{
    socklen_t fl = sizeof *from;
    return recvfrom(fd, buf, cap, 0, (struct sockaddr *)from, &fl);
}

int main(void)
{
    /* 1. Finta Z21 su una porta effimera di localhost. */
    int fake = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);  /* INADDR_LOOPBACK non è POSIX su macOS */
    CHECK(bind(fake, (struct sockaddr *)&addr, sizeof addr) == 0);
    socklen_t al = sizeof addr;
    getsockname(fake, (struct sockaddr *)&addr, &al);
    struct timeval tv = { 1, 0 };
    setsockopt(fake, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

    /* 2. Client. */
    z21_client_config_t cfg;
    z21_client_config_default(&cfg);
    cfg.host = "127.0.0.1";
    cfg.port = ntohs(addr.sin_port);
    cfg.broadcast_flags = Z21_BC_DRIVING_SWITCHING | Z21_BC_SYSTEM_STATE;

    int err = 0;
    z21_client_t *c = z21_client_create(&cfg, &err);
    CHECK(c != NULL);
    if (!c) return 1;

    seen_t seen;
    memset(&seen, 0, sizeof seen);
    z21_client_set_event_handler(c, on_event, &seen);

    /* 3. Il primo datagramma deve essere LAN_SET_BROADCASTFLAGS. */
    uint8_t buf[256];
    struct sockaddr_in from;
    ssize_t n = fake_recv(fake, buf, sizeof buf, &from);
    const uint8_t exp_login[] = { 0x08, 0x00, 0x50, 0x00, 0x01, 0x01, 0x00, 0x00 };
    CHECK(n == (ssize_t)sizeof exp_login && memcmp(buf, exp_login, sizeof exp_login) == 0);

    /* 4. Comando di guida. */
    CHECK(z21_set_loco_drive(c, 3, Z21_SPEED_STEPS_128, true, 10) == Z21_OK);
    n = fake_recv(fake, buf, sizeof buf, &from);
    CHECK(n == 10 && buf[4] == 0xE4 && buf[8] == 0x8B);

    /* 5. La finta Z21 risponde con UN datagramma che contiene due dataset. */
    uint8_t reply[64];
    size_t off = 0;
    const uint8_t bc_on[] = { 0x07, 0x00, 0x40, 0x00, 0x61, 0x01, 0x60 };
    memcpy(reply + off, bc_on, sizeof bc_on); off += sizeof bc_on;
    const uint8_t li[] = { 0xEF, 0x00, 0x03, 0x04, 0x8B, 0x10, 0x00, 0x00, 0x00 };
    int m = z21_encode_xbus(reply + off, sizeof reply - off, li, sizeof li);
    CHECK(m > 0); off += (size_t)m;
    sendto(fake, reply, off, 0, (struct sockaddr *)&from, sizeof from);

    int processed = z21_client_poll(c, 1000);
    CHECK(processed == 2);
    CHECK(seen.power_on == 1);
    CHECK(seen.loco_info == 1 && seen.loco_addr == 3 && seen.loco_speed == 10);
    CHECK(seen.malformed == 0);

    /* 6. Keepalive: forzando "now" molto avanti deve partire LAN_GET_SERIAL_NUMBER. */
    CHECK(z21_client_tick(c, z21_monotonic_ms() + 60000) == Z21_OK);
    n = fake_recv(fake, buf, sizeof buf, &from);
    CHECK(n == 4 && buf[2] == 0x10);

    /* 7. Chiusura: LAN_LOGOFF. */
    z21_client_destroy(c);
    n = fake_recv(fake, buf, sizeof buf, &from);
    CHECK(n == 4 && buf[2] == 0x30);

    close(fake);
    printf("loopback: %s\n", failures ? "FALLITO" : "ok");
    return failures ? 1 : 0;
}
