/**
 * @file z21_transport.c
 * @brief Implementazione del socket UDP per POSIX (Linux/macOS) e Windows.
 */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   /* getaddrinfo, clock_gettime */
#endif

#include "z21_transport.h"
#include "z21/z21_protocol.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  define Z21_INVALID_SOCKET ((z21_socket_t)INVALID_SOCKET)
#  define z21_closesocket(s) closesocket((SOCKET)(s))
#  define NATIVE(s) ((SOCKET)(s))
#else
#  include <errno.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <sys/types.h>
#  include <time.h>
#  include <unistd.h>
#  define Z21_INVALID_SOCKET (-1)
#  define z21_closesocket(s) close(s)
#  define NATIVE(s) (s)
#endif

/* ------------------------------------------------------------------------ */
/* Inizializzazione Winsock (solo Windows, con contatore di riferimenti)    */
/* ------------------------------------------------------------------------ */

#ifdef _WIN32
static int g_wsa_refs = 0;

static int net_init(void)
{
    if (g_wsa_refs++ == 0) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            g_wsa_refs = 0;
            return Z21_ERR_SOCKET;
        }
    }
    return Z21_OK;
}

static void net_cleanup(void)
{
    if (g_wsa_refs > 0 && --g_wsa_refs == 0)
        WSACleanup();
}
#else
static int net_init(void) { return Z21_OK; }
static void net_cleanup(void) {}
#endif

/* Mette il socket in modalità non bloccante. */
static int set_nonblocking(z21_socket_t s)
{
#ifdef _WIN32
    u_long on = 1;
    return ioctlsocket((SOCKET)s, FIONBIO, &on) == 0 ? Z21_OK : Z21_ERR_SOCKET;
#else
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0 || fcntl(s, F_SETFL, flags | O_NONBLOCK) < 0)
        return Z21_ERR_SOCKET;
    return Z21_OK;
#endif
}

/* true se l'ultimo errore significa "riprova più tardi". */
static bool last_error_would_block(void)
{
#ifdef _WIN32
    return WSAGetLastError() == WSAEWOULDBLOCK;
#else
    return errno == EAGAIN || errno == EWOULDBLOCK;
#endif
}

/*
 * Su Windows un datagramma ICMP "port unreachable" (Z21 spenta) fa fallire
 * la recv successiva con WSAECONNRESET; su Linux con ECONNREFUSED. Per un
 * protocollo UDP senza connessione non è un errore fatale: lo trattiamo
 * come "nessun dato" e lasciamo al keepalive il compito di riprovare.
 */
static bool last_error_is_transient(void)
{
#ifdef _WIN32
    int e = WSAGetLastError();
    return e == WSAECONNRESET || e == WSAEWOULDBLOCK;
#else
    return errno == ECONNREFUSED || errno == EINTR;
#endif
}

/* ------------------------------------------------------------------------ */
/* API                                                                       */
/* ------------------------------------------------------------------------ */

int z21_transport_open(z21_transport_t *t, const char *host, uint16_t port)
{
    if (!t || !host)
        return Z21_ERR_INVALID_ARG;

    memset(t, 0, sizeof *t);
    t->sock = Z21_INVALID_SOCKET;

    int rc = net_init();
    if (rc < 0)
        return rc;

    /* Risoluzione: solo IPv4, la Z21 non supporta IPv6. */
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;

    char port_str[8];
    snprintf(port_str, sizeof port_str, "%u", (unsigned)port);

    if (getaddrinfo(host, port_str, &hints, &res) != 0 || !res) {
        net_cleanup();
        return Z21_ERR_RESOLVE;
    }

    z21_socket_t s = (z21_socket_t)socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (s == Z21_INVALID_SOCKET) {
        freeaddrinfo(res);
        net_cleanup();
        return Z21_ERR_SOCKET;
    }

    /* connect() su UDP non invia nulla: fissa solo il peer predefinito. */
    if (connect(NATIVE(s), res->ai_addr, (int)res->ai_addrlen) != 0 ||
        set_nonblocking(s) != Z21_OK) {
        z21_closesocket(s);
        freeaddrinfo(res);
        net_cleanup();
        return Z21_ERR_SOCKET;
    }
    freeaddrinfo(res);

    t->sock = s;
    t->open = true;
    return Z21_OK;
}

void z21_transport_close(z21_transport_t *t)
{
    if (!t || !t->open)
        return;
    z21_closesocket(t->sock);
    t->sock = Z21_INVALID_SOCKET;
    t->open = false;
    net_cleanup();
}

int z21_transport_send(z21_transport_t *t, const uint8_t *data, size_t len)
{
    if (!t || !t->open || !data || len == 0 || len > Z21_MAX_UDP_PAYLOAD)
        return Z21_ERR_INVALID_ARG;

    /*
     * Al massimo due tentativi: se la Z21 era irraggiungibile, il kernel
     * conserva l'errore ICMP "port unreachable" e lo restituisce alla
     * send successiva (ECONNREFUSED / WSAECONNRESET), anche se questa
     * potrebbe ora andare a buon fine. Il primo fallimento azzera l'errore.
     */
    for (int attempt = 0; attempt < 2; ++attempt) {
#ifdef _WIN32
        int n = send((SOCKET)t->sock, (const char *)data, (int)len, 0);
#else
        ssize_t n = send(t->sock, data, len, 0);
#endif
        if (n >= 0)
            return (int)n;
        if (last_error_would_block())
            return Z21_ERR_WOULD_BLOCK;
        if (!last_error_is_transient())
            break;
    }
    return Z21_ERR_SOCKET;
}

int z21_transport_recv(z21_transport_t *t, uint8_t *buf, size_t cap)
{
    if (!t || !t->open || !buf || cap == 0)
        return Z21_ERR_INVALID_ARG;

#ifdef _WIN32
    int n = recv((SOCKET)t->sock, (char *)buf, (int)cap, 0);
#else
    ssize_t n = recv(t->sock, buf, cap, 0);
#endif
    if (n < 0) {
        if (last_error_would_block() || last_error_is_transient())
            return Z21_ERR_WOULD_BLOCK;
        return Z21_ERR_SOCKET;
    }
    return (int)n;
}

int z21_transport_wait(z21_transport_t *t, int timeout_ms)
{
    if (!t || !t->open)
        return Z21_ERR_INVALID_ARG;

    fd_set rd;
    FD_ZERO(&rd);
#ifdef _WIN32
    FD_SET((SOCKET)t->sock, &rd);
#else
    FD_SET(t->sock, &rd);
#endif

    struct timeval tv, *ptv = NULL;
    if (timeout_ms >= 0) {
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        ptv = &tv;
    }

    /* Il primo argomento è ignorato su Windows. */
    int rc = select((int)t->sock + 1, &rd, NULL, NULL, ptv);
    if (rc < 0) {
#ifndef _WIN32
        if (errno == EINTR)
            return 0;
#endif
        return Z21_ERR_SOCKET;
    }
    return rc > 0 ? 1 : 0;
}

/* ------------------------------------------------------------------------ */
/* Orologio monotono (dichiarato in z21_client.h)                            */
/* ------------------------------------------------------------------------ */

uint64_t z21_monotonic_ms(void)
{
#ifdef _WIN32
    return (uint64_t)GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000);
#endif
}
