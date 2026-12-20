/**
 * @file main.c
 * @brief Punto d'ingresso di z21-bridge: legge la riga di comando e avvia il ponte.
 *
 * Uso:
 *   z21-bridge [--z21 IP] [--z21-port 21105] [--listen 0.0.0.0] [--port 8080] [--web DIR]
 *
 * Poi aprire http://localhost:8080 nel browser.
 */
#include "bridge.h"
#include "net.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile sig_atomic_t g_stop = 0;

static void on_signal(int sig)
{
    (void)sig;
    g_stop = 1;
}

static void usage(const char *prog)
{
    fprintf(stderr,
            "Uso: %s [opzioni]\n"
            "  --z21 IP         indirizzo della centralina (default 192.168.0.111)\n"
            "  --z21-port N     porta UDP della centralina (default 21105)\n"
            "  --listen IP      indirizzo HTTP/WebSocket locale (default 0.0.0.0)\n"
            "  --port N         porta HTTP/WebSocket locale (default 8080)\n"
            "  --web DIR        cartella del frontend da servire (default web)\n",
            prog);
}

static int parse_port(const char *s, uint16_t *out)
{
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s || *end != '\0' || v < 1 || v > 65535)
        return -1;
    *out = (uint16_t)v;
    return 0;
}

int main(int argc, char **argv)
{
    bridge_config_t cfg = {
        .z21_host    = "192.168.0.111",   /* IP di fabbrica della Z21 */
        .z21_port    = 21105,
        .listen_addr = "0.0.0.0",
        .listen_port = 8080,
        .web_root    = "web",
    };

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        const char *val = (i + 1 < argc) ? argv[i + 1] : NULL;
        int ok = (val != NULL);
        if (strcmp(arg, "--z21") == 0 && ok)                cfg.z21_host = val;
        else if (strcmp(arg, "--z21-port") == 0 && ok)      ok = parse_port(val, &cfg.z21_port) == 0;
        else if (strcmp(arg, "--listen") == 0 && ok)        cfg.listen_addr = val;
        else if (strcmp(arg, "--port") == 0 && ok)          ok = parse_port(val, &cfg.listen_port) == 0;
        else if (strcmp(arg, "--web") == 0 && ok)           cfg.web_root = val;
        else { usage(argv[0]); return strcmp(arg, "--help") == 0 ? 0 : 2; }
        if (!ok) { usage(argv[0]); return 2; }
        i++;
    }

    if (net_init() != 0) {
        fprintf(stderr, "inizializzazione della rete fallita\n");
        return 1;
    }
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    bridge_t *b = bridge_create(&cfg);
    if (b == NULL) {
        net_shutdown();
        return 1;
    }
    fprintf(stderr, "[bridge] Z21 %s:%u, interfaccia su http://%s:%u (Ctrl+C per uscire)\n",
            cfg.z21_host, (unsigned)cfg.z21_port,
            strcmp(cfg.listen_addr, "0.0.0.0") == 0 ? "localhost" : cfg.listen_addr,
            (unsigned)cfg.listen_port);

    int rc = bridge_run(b, &g_stop);
    bridge_destroy(b);
    net_shutdown();
    fprintf(stderr, "[bridge] chiuso\n");
    return rc;
}
