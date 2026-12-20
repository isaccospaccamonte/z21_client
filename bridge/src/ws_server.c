/**
 * @file ws_server.c
 * @brief Implementazione del server HTTP + WebSocket (vedi ws_server.h).
 *
 * Ciclo di vita di una connessione:
 *
 *   accept() ──► CONN_HTTP ──(GET con Upgrade: websocket)──► CONN_WEBSOCKET
 *                    │                                            │
 *                    └──(GET normale: file statico, poi close)    └──(close/errore)──► libera lo slot
 *
 * Formato di un frame WebSocket (RFC 6455 §5.2):
 *
 *   byte 0 : FIN(1) RSV(3) OPCODE(4)
 *   byte 1 : MASK(1) LEN(7)       LEN=126 → 2 byte di lunghezza, 127 → 8 byte
 *   [lunghezza estesa] [chiave di mascheratura 4 byte, solo client→server] payload
 *
 * I frame dal browser sono sempre mascherati (payload XOR chiave), quelli
 * del server mai.
 */
#include "ws_server.h"
#include "sha1.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WS_GUID       "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"   /* costante RFC 6455 */
#define IN_BUF_SIZE   (WS_MAX_PAYLOAD + 16)
#define HTTP_MAX_REQ  4096
#define SEND_TIMEOUT_MS 2000

enum { OP_CONT = 0x0, OP_TEXT = 0x1, OP_BINARY = 0x2, OP_CLOSE = 0x8, OP_PING = 0x9, OP_PONG = 0xA };

typedef enum { CONN_FREE = 0, CONN_HTTP, CONN_WEBSOCKET } conn_state_t;

/** Una connessione TCP: socket, stato e buffer dei byte ricevuti ma non ancora elaborati. */
typedef struct {
    net_socket_t sock;
    conn_state_t state;
    size_t       in_len;
    uint8_t      in[IN_BUF_SIZE];
} conn_t;

struct ws_server {
    net_socket_t   listen_sock;
    char           web_root[512];
    ws_callbacks_t cb;
    void          *user;
    conn_t         conns[WS_MAX_CLIENTS];
};

/* ========================================================================== */
/*  Utilità                                                                   */
/* ========================================================================== */

/**
 * Invia tutti i byte anche se il socket è non bloccante: se il kernel non ha
 * spazio aspetta con select() che torni scrivibile, fino a SEND_TIMEOUT_MS.
 * I messaggi del ponte sono piccoli, quindi in pratica il primo send() basta.
 */
static int send_all(net_socket_t s, const void *data, size_t len)
{
    const char *p = (const char *)data;
    while (len > 0) {
        int n = (int)send(s, p, (int)len, 0);
        if (n > 0) {
            p += n;
            len -= (size_t)n;
            continue;
        }
        if (n < 0 && net_would_block()) {
            fd_set wr;
            struct timeval tv = { SEND_TIMEOUT_MS / 1000, (SEND_TIMEOUT_MS % 1000) * 1000 };
            FD_ZERO(&wr);
            FD_SET(s, &wr);
            if (select((int)s + 1, NULL, &wr, NULL, &tv) > 0)
                continue;
        }
        return -1;   /* errore o client troppo lento */
    }
    return 0;
}

static void base64_encode(const uint8_t *in, size_t len, char *out)
{
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16;
        if (i + 1 < len) v |= (uint32_t)in[i + 1] << 8;
        if (i + 2 < len) v |= in[i + 2];
        out[o++] = tbl[(v >> 18) & 63];
        out[o++] = tbl[(v >> 12) & 63];
        out[o++] = (i + 1 < len) ? tbl[(v >> 6) & 63] : '=';
        out[o++] = (i + 2 < len) ? tbl[v & 63] : '=';
    }
    out[o] = '\0';
}

/**
 * Cerca un header HTTP (nome case-insensitive) nella richiesta e ne copia il
 * valore, senza spazi iniziali/finali. 0 se trovato.
 */
static int http_header(const char *req, const char *name, char *out, size_t out_size)
{
    size_t name_len = strlen(name);
    const char *line = strstr(req, "\r\n");
    while (line != NULL) {
        line += 2;
        if (strncmp(line, "\r\n", 2) == 0)
            break;                                     /* fine degli header */
        const char *colon = strchr(line, ':');
        const char *eol = strstr(line, "\r\n");
        if (colon == NULL || eol == NULL || colon > eol)
            return -1;
        if ((size_t)(colon - line) == name_len) {
            size_t i = 0;
            while (i < name_len && tolower((unsigned char)line[i]) == tolower((unsigned char)name[i]))
                i++;
            if (i == name_len) {
                const char *v = colon + 1;
                while (v < eol && (*v == ' ' || *v == '\t')) v++;
                const char *e = eol;
                while (e > v && (e[-1] == ' ' || e[-1] == '\t')) e--;
                size_t n = (size_t)(e - v);
                if (n >= out_size) n = out_size - 1;
                memcpy(out, v, n);
                out[n] = '\0';
                return 0;
            }
        }
        line = eol;
    }
    return -1;
}

/** Ricerca case-insensitive di una sottostringa (per "Connection: keep-alive, Upgrade"). */
static int contains_ci(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < n && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i]))
            i++;
        if (i == n)
            return 1;
    }
    return 0;
}

static void conn_close(ws_server_t *srv, int id)
{
    conn_t *c = &srv->conns[id];
    if (c->state == CONN_FREE)
        return;
    int was_ws = (c->state == CONN_WEBSOCKET);
    net_close(c->sock);
    c->sock = NET_INVALID_SOCKET;
    c->state = CONN_FREE;
    c->in_len = 0;
    if (was_ws && srv->cb.on_close)
        srv->cb.on_close(srv, id, srv->user);
}

/** Invia un frame server→client (mai mascherato). */
static int send_frame(net_socket_t s, int opcode, const void *payload, size_t len)
{
    uint8_t hdr[10];
    size_t h = 0;
    hdr[h++] = (uint8_t)(0x80 | opcode);              /* FIN=1 */
    if (len < 126) {
        hdr[h++] = (uint8_t)len;
    } else if (len <= 0xFFFF) {
        hdr[h++] = 126;
        hdr[h++] = (uint8_t)(len >> 8);
        hdr[h++] = (uint8_t)len;
    } else {
        hdr[h++] = 127;
        for (int i = 7; i >= 0; i--)
            hdr[h++] = (uint8_t)((uint64_t)len >> (8 * i));
    }
    if (send_all(s, hdr, h) != 0)
        return -1;
    return len ? send_all(s, payload, len) : 0;
}

/* ========================================================================== */
/*  HTTP: file statici e handshake WebSocket                                  */
/* ========================================================================== */

static const char *mime_type(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (dot == NULL)                return "application/octet-stream";
    if (strcmp(dot, ".html") == 0)  return "text/html; charset=utf-8";
    if (strcmp(dot, ".js") == 0)    return "text/javascript; charset=utf-8";
    if (strcmp(dot, ".css") == 0)   return "text/css; charset=utf-8";
    if (strcmp(dot, ".json") == 0 || strcmp(dot, ".map") == 0) return "application/json";
    if (strcmp(dot, ".svg") == 0)   return "image/svg+xml";
    if (strcmp(dot, ".png") == 0)   return "image/png";
    if (strcmp(dot, ".ico") == 0)   return "image/x-icon";
    return "application/octet-stream";
}

static void http_simple(net_socket_t s, const char *status, const char *body)
{
    char resp[256];
    int n = snprintf(resp, sizeof resp,
                     "HTTP/1.1 %s\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\n"
                     "Connection: close\r\n\r\n%s", status, strlen(body), body);
    send_all(s, resp, (size_t)n);
}

/** Serve un file da web_root. Rifiuta percorsi con ".." per non uscire dalla cartella. */
static void http_serve_file(ws_server_t *srv, net_socket_t s, const char *url_path)
{
    char path[1024];
    char clean[512];
    size_t n = 0;

    /* toglie la query string (?v=...) */
    while (url_path[n] && url_path[n] != '?' && url_path[n] != '#' && n + 1 < sizeof clean) {
        clean[n] = url_path[n];
        n++;
    }
    clean[n] = '\0';

    if (srv->web_root[0] == '\0' || strstr(clean, "..") != NULL || clean[0] != '/') {
        http_simple(s, "404 Not Found", "not found");
        return;
    }
    snprintf(path, sizeof path, "%s%s", srv->web_root,
             strcmp(clean, "/") == 0 ? "/index.html" : clean);

    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        http_simple(s, "404 Not Found", "not found");
        return;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *body = (size > 0) ? (char *)malloc((size_t)size) : NULL;
    if (size > 0 && (body == NULL || fread(body, 1, (size_t)size, f) != (size_t)size)) {
        free(body);
        fclose(f);
        http_simple(s, "500 Internal Server Error", "read error");
        return;
    }
    fclose(f);

    char hdr[256];
    int h = snprintf(hdr, sizeof hdr,
                     "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %ld\r\n"
                     "Cache-Control: no-cache\r\nConnection: close\r\n\r\n",
                     mime_type(path), size);
    if (send_all(s, hdr, (size_t)h) == 0 && size > 0)
        send_all(s, body, (size_t)size);
    free(body);
}

/**
 * Elabora una richiesta HTTP completa (terminata da \r\n\r\n).
 * @return 1 se la connessione è diventata WebSocket, 0 se va chiusa.
 */
static int http_handle(ws_server_t *srv, int id)
{
    conn_t *c = &srv->conns[id];
    const char *req = (const char *)c->in;
    char method[8], url[512], upgrade[32], key[64], conn_hdr[128];

    if (sscanf(req, "%7s %511s", method, url) != 2 || strcmp(method, "GET") != 0) {
        http_simple(c->sock, "405 Method Not Allowed", "only GET");
        return 0;
    }

    int is_upgrade = http_header(req, "Upgrade", upgrade, sizeof upgrade) == 0 &&
                     contains_ci(upgrade, "websocket") &&
                     http_header(req, "Connection", conn_hdr, sizeof conn_hdr) == 0 &&
                     contains_ci(conn_hdr, "upgrade");

    if (!is_upgrade) {
        http_serve_file(srv, c->sock, url);
        return 0;
    }
    if (http_header(req, "Sec-WebSocket-Key", key, sizeof key) != 0) {
        http_simple(c->sock, "400 Bad Request", "missing Sec-WebSocket-Key");
        return 0;
    }

    /* Sec-WebSocket-Accept = base64( SHA1( key + GUID ) )  — RFC 6455 §4.2.2 */
    char concat[128];
    uint8_t digest[20];
    char accept[32];
    snprintf(concat, sizeof concat, "%s%s", key, WS_GUID);
    sha1(concat, strlen(concat), digest);
    base64_encode(digest, sizeof digest, accept);

    char resp[256];
    int n = snprintf(resp, sizeof resp,
                     "HTTP/1.1 101 Switching Protocols\r\n"
                     "Upgrade: websocket\r\nConnection: Upgrade\r\n"
                     "Sec-WebSocket-Accept: %s\r\n\r\n", accept);
    if (send_all(c->sock, resp, (size_t)n) != 0)
        return 0;

    c->state = CONN_WEBSOCKET;
    if (srv->cb.on_open)
        srv->cb.on_open(srv, id, srv->user);
    return 1;
}

/* ========================================================================== */
/*  WebSocket: parsing dei frame                                              */
/* ========================================================================== */

/**
 * Prova a estrarre un frame completo da c->in.
 * @return byte consumati (>0), 0 se il frame non è ancora completo, -1 se la
 *         connessione va chiusa (errore di protocollo o richiesta di close).
 */
static long ws_parse_frame(ws_server_t *srv, int id)
{
    conn_t *c = &srv->conns[id];
    const uint8_t *b = c->in;
    size_t avail = c->in_len;

    if (avail < 2)
        return 0;

    int fin    = (b[0] & 0x80) != 0;
    int opcode = b[0] & 0x0F;
    int masked = (b[1] & 0x80) != 0;
    uint64_t len = b[1] & 0x7F;
    size_t pos = 2;

    if (len == 126) {
        if (avail < 4) return 0;
        len = (uint64_t)b[2] << 8 | b[3];
        pos = 4;
    } else if (len == 127) {
        if (avail < 10) return 0;
        len = 0;
        for (int i = 0; i < 8; i++)
            len = (len << 8) | b[2 + i];
        pos = 10;
    }

    /* Il client DEVE mascherare; frame troppo grandi o frammentati non sono supportati. */
    if (!masked || len > WS_MAX_PAYLOAD || !fin || opcode == OP_CONT)
        return -1;

    if (avail < pos + 4 + len)
        return 0;

    const uint8_t *mask = b + pos;
    uint8_t *payload = c->in + pos + 4;
    for (uint64_t i = 0; i < len; i++)
        payload[i] ^= mask[i & 3];

    switch (opcode) {
    case OP_TEXT:
        if (srv->cb.on_message)
            srv->cb.on_message(srv, id, (const char *)payload, (size_t)len, srv->user);
        break;
    case OP_PING:
        send_frame(c->sock, OP_PONG, payload, (size_t)len);
        break;
    case OP_CLOSE:
        send_frame(c->sock, OP_CLOSE, payload, len >= 2 ? 2 : 0);   /* eco del codice */
        return -1;
    case OP_BINARY:   /* non usato dal protocollo del ponte: ignorato */
    case OP_PONG:
    default:
        break;
    }
    /* la connessione potrebbe essere stata chiusa dal callback */
    if (c->state == CONN_FREE)
        return -1;
    return (long)(pos + 4 + len);
}

/* ========================================================================== */
/*  Event loop                                                                */
/* ========================================================================== */

static void accept_new(ws_server_t *srv)
{
    for (;;) {
        net_socket_t s = accept(srv->listen_sock, NULL, NULL);
        if (s == NET_INVALID_SOCKET)
            return;                                    /* niente altro in coda */
        int slot = -1;
        for (int i = 0; i < WS_MAX_CLIENTS; i++)
            if (srv->conns[i].state == CONN_FREE) { slot = i; break; }
        if (slot < 0 || net_set_nonblocking(s) != 0) {
            http_simple(s, "503 Service Unavailable", "too many clients");
            net_close(s);
            continue;
        }
        srv->conns[slot].sock = s;
        srv->conns[slot].state = CONN_HTTP;
        srv->conns[slot].in_len = 0;
    }
}

static void read_conn(ws_server_t *srv, int id)
{
    conn_t *c = &srv->conns[id];
    size_t room = sizeof c->in - c->in_len - 1;     /* -1: spazio per '\0' in HTTP */
    if (room == 0) {
        conn_close(srv, id);                          /* richiesta/frame troppo grande */
        return;
    }
    int n = (int)recv(c->sock, (char *)c->in + c->in_len, (int)room, 0);
    if (n <= 0) {
        if (n < 0 && net_would_block())
            return;
        conn_close(srv, id);                          /* chiusa dal peer o errore */
        return;
    }
    c->in_len += (size_t)n;

    if (c->state == CONN_HTTP) {
        c->in[c->in_len] = '\0';
        if (strstr((const char *)c->in, "\r\n\r\n") == NULL) {
            if (c->in_len >= HTTP_MAX_REQ)
                conn_close(srv, id);
            return;                                   /* header non ancora completi */
        }
        if (!http_handle(srv, id)) {
            conn_close(srv, id);
            return;
        }
        c->in_len = 0;   /* il browser non invia frame prima di ricevere il 101 */
        return;
    }

    /* CONN_WEBSOCKET: elabora tutti i frame completi presenti nel buffer */
    for (;;) {
        long used = ws_parse_frame(srv, id);
        if (used < 0) {
            conn_close(srv, id);
            return;
        }
        if (used == 0)
            return;
        memmove(c->in, c->in + used, c->in_len - (size_t)used);
        c->in_len -= (size_t)used;
    }
}

ws_server_t *ws_server_create(const char *bind_addr, uint16_t port, const char *web_root,
                              const ws_callbacks_t *cb, void *user)
{
    ws_server_t *srv = (ws_server_t *)calloc(1, sizeof *srv);
    if (srv == NULL)
        return NULL;
    srv->listen_sock = net_tcp_listen(bind_addr, port);
    if (srv->listen_sock == NET_INVALID_SOCKET) {
        free(srv);
        return NULL;
    }
    if (web_root != NULL)
        snprintf(srv->web_root, sizeof srv->web_root, "%s", web_root);
    if (cb != NULL)
        srv->cb = *cb;
    srv->user = user;
    for (int i = 0; i < WS_MAX_CLIENTS; i++)
        srv->conns[i].sock = NET_INVALID_SOCKET;
    return srv;
}

void ws_server_destroy(ws_server_t *srv)
{
    if (srv == NULL)
        return;
    for (int i = 0; i < WS_MAX_CLIENTS; i++)
        conn_close(srv, i);
    net_close(srv->listen_sock);
    free(srv);
}

void ws_server_fill_fdset(ws_server_t *srv, fd_set *rd, net_socket_t *max_fd)
{
    FD_SET(srv->listen_sock, rd);
    if (srv->listen_sock > *max_fd)
        *max_fd = srv->listen_sock;
    for (int i = 0; i < WS_MAX_CLIENTS; i++) {
        conn_t *c = &srv->conns[i];
        if (c->state == CONN_FREE)
            continue;
        FD_SET(c->sock, rd);
        if (c->sock > *max_fd)
            *max_fd = c->sock;
    }
}

void ws_server_process(ws_server_t *srv, const fd_set *rd)
{
    if (FD_ISSET(srv->listen_sock, rd))
        accept_new(srv);
    for (int i = 0; i < WS_MAX_CLIENTS; i++) {
        conn_t *c = &srv->conns[i];
        if (c->state != CONN_FREE && FD_ISSET(c->sock, rd))
            read_conn(srv, i);
    }
}

int ws_server_send_text(ws_server_t *srv, int client_id, const char *text, size_t len)
{
    if (client_id < 0 || client_id >= WS_MAX_CLIENTS)
        return -1;
    conn_t *c = &srv->conns[client_id];
    if (c->state != CONN_WEBSOCKET)
        return -1;
    if (send_frame(c->sock, OP_TEXT, text, len) != 0) {
        conn_close(srv, client_id);
        return -1;
    }
    return 0;
}

void ws_server_broadcast_text(ws_server_t *srv, const char *text, size_t len)
{
    for (int i = 0; i < WS_MAX_CLIENTS; i++)
        if (srv->conns[i].state == CONN_WEBSOCKET)
            ws_server_send_text(srv, i, text, len);
}
