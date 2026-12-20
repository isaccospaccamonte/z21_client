# z21_client

Client in C per il protocollo **Roco/Fleischmann Z21 LAN** (UDP, porta 21105).
Si può usare come libreria (es. per il ponte WebSocket verso un frontend
TypeScript) o tramite lo strumento a riga di comando `z21_cli`.

Riferimento: *Z21 LAN Protocol Specification* v1.13 en. Nei commenti del
codice ogni comando indica il paragrafo della specifica (es. "4.2").

L'architettura riprende le librerie
[z21-client](https://github.com/nmeunier/z21-client) (TypeScript),
[z21aio](https://github.com/botmonster/z21aio) (Python) e
[Z21lib](https://github.com/Zdendaki/Z21lib) (.NET): un client unico con
comandi raggruppati per area (sistema, guida, accessori) e un flusso di
eventi per risposte e broadcast.

## Compilazione

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Funziona su Linux, macOS e Windows (Winsock, MSVC o MinGW). Opzioni:
`-DZ21_BUILD_TESTS=OFF`, `-DZ21_BUILD_EXAMPLES=OFF`.

## Prova rapida

```sh
./build/examples/z21_cli 192.168.0.111 info
./build/examples/z21_cli 192.168.0.111 power on
./build/examples/z21_cli 192.168.0.111 drive 3 40 f     # loco 3, passo 40 di 126, avanti
./build/examples/z21_cli 192.168.0.111 fn 3 0 toggle    # luci
./build/examples/z21_cli 192.168.0.111 monitor          # stampa i broadcast
```

## Struttura

```
include/z21/
  z21.h            header unico da includere
  z21_protocol.h   costanti della specifica: header LAN, X-Header, broadcast flag, bitmask
  z21_types.h      errori, enum, strutture (loco info, system state...) ed eventi
  z21_codec.h      encode/decode puri, senza I/O
  z21_client.h     client UDP: ciclo di vita, event loop, comandi
src/
  z21_frame.c      framing dei dataset, XOR X-BUS, indirizzi loco, passi di velocità
  z21_encode.c     un encoder per ogni comando client -> Z21
  z21_decode.c     dataset Z21 -> z21_event_t
  z21_transport.c  socket UDP non bloccante (POSIX + Winsock), orologio monotono
  z21_client.c     create/destroy, ricezione, dispatch, keepalive
  z21_commands.c   comandi del client (encode + send)
  z21_strings.c    nomi di errori ed eventi
tests/             test del codec (byte degli esempi della specifica) e test loopback
examples/z21_cli.c strumento a riga di comando
```

I livelli dipendono solo da quelli sotto:

```
applicazione / ponte WebSocket
        │  z21_set_loco_drive(), callback eventi
  z21_client  ── keepalive, dispatch
        │
  z21_codec   ── byte <-> strutture (testabile senza centralina)
        │
  z21_transport ── UDP
```

## Uso come libreria

```c
#include "z21/z21.h"

static void on_event(const z21_event_t *ev, void *user) {
    if (ev->type == Z21_EVT_LOCO_INFO)
        printf("loco %u velocità %u\n", ev->data.loco_info.address, ev->data.loco_info.speed);
}

int main(void) {
    z21_client_config_t cfg;
    z21_client_config_default(&cfg);
    cfg.host = "192.168.0.111";
    cfg.broadcast_flags = Z21_BC_DRIVING_SWITCHING | Z21_BC_SYSTEM_STATE;

    int err;
    z21_client_t *z21 = z21_client_create(&cfg, &err);   /* invia LAN_SET_BROADCASTFLAGS */
    z21_client_set_event_handler(z21, on_event, NULL);

    z21_set_track_power(z21, true);
    z21_get_loco_info(z21, 3);                              /* sottoscrive la loco 3 */
    z21_set_loco_drive(z21, 3, Z21_SPEED_STEPS_128, true, 40);

    for (;;) {
        uint64_t now = z21_monotonic_ms();
        z21_client_poll(z21, z21_client_next_timeout_ms(z21, now));
        z21_client_tick(z21, z21_monotonic_ms());           /* keepalive */
    }
}
```

Con un event loop esistente (poll/select/epoll) si usa `z21_client_fd()` e si
chiama `z21_client_process()` quando il socket è leggibile: niente thread.

### Concetti del protocollo da tenere a mente

- **Asincrono**: le funzioni `z21_get_*()` inviano solo la richiesta; la
  risposta arriva come evento nel callback, insieme ai broadcast.
- **Login implicito**: il primo comando registra il client. I broadcast flag
  vanno reimpostati a ogni login (lo fa `z21_client_create`).
- **Timeout di 60 s**: la Z21 dimentica i client muti; `z21_client_tick()`
  invia `LAN_GET_SERIAL_NUMBER` dopo 30 s di silenzio.
- **Sottoscrizione loco**: per ricevere i cambi di una loco serve
  `z21_get_loco_info()` più il flag `Z21_BC_DRIVING_SWITCHING` (max 16 loco).
- **Velocità**: l'API usa passi logici lineari (0 = stop, 1..126 per 128
  passi); la codifica DCC non lineare è gestita dal codec.
- **Più dataset per datagramma**: gestiti da `z21_dataset_next()`.

## Stato

Prima versione. Coperti: sistema (serial, HW info, firmware, stato,
system state, track power, stop, broadcast flag), impostazioni loco/scambi,
guida (loco info, drive, funzioni, e-stop, purge), scambi (info, set).
Non ancora interpretati (arrivano come `Z21_EVT_UNHANDLED` con i byte grezzi):
lettura/scrittura CV, R-Bus, RailCom, LocoNet, CAN, zLink, fast clock.

Licenza GPL-3.0.

## Interfaccia web

`bridge/` contiene `z21-bridge`, un server WebSocket che espone la libreria al
browser, e `web/` il frontend TypeScript + HTML (corrente binario, stop,
indirizzo loco, velocità, direzione, funzioni). Istruzioni e protocollo JSON
in [bridge/README.md](bridge/README.md).
