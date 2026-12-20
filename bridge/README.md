# z21-bridge

Ponte tra il browser e la centralina: un piccolo server in C che parla
**WebSocket/JSON** verso il frontend e **UDP/Z21 LAN** verso la Z21, usando la
libreria `z21` di questo repository.

```
Browser (web/, TypeScript) ──WebSocket JSON──► z21-bridge ──UDP 21105──► Z21
                           ◄── broadcast ─────             ◄──────────
```

- un solo thread e un solo `select()` per il socket UDP della Z21 e per tutti i browser;
- serve anche i file statici di `web/`: basta aprire `http://localhost:8080`;
- nessuna dipendenza esterna (WebSocket RFC 6455, SHA-1 e JSON minimali inclusi);
- Linux, macOS e Windows (Winsock).

## Avvio

```sh
cmake -S . -B build && cmake --build build      # dalla radice del repo
(cd web && npm install && npm run build)         # compila il frontend in web/dist
./build/bridge/z21-bridge --z21 192.168.0.111 --web web
```

Poi apri `http://localhost:8080` (o `http://IP-del-PC:8080` dal telefono).

| Opzione       | Default         | Significato                         |
|---------------|-----------------|-------------------------------------|
| `--z21`       | `192.168.0.111` | IP della centralina                 |
| `--z21-port`  | `21105`         | porta UDP della centralina          |
| `--listen`    | `0.0.0.0`       | indirizzo locale HTTP/WebSocket     |
| `--port`      | `8080`          | porta locale HTTP/WebSocket         |
| `--web`       | `web`           | cartella del frontend               |

## Prova senza centralina

```sh
python3 tools/fake_z21.py &                                   # finta Z21 su 127.0.0.1:21105
./build/bridge/z21-bridge --z21 127.0.0.1 --web web &
node tools/ws_smoke_test.mjs                                  # prova end-to-end (Node ≥ 22)
```

## Protocollo JSON

Il WebSocket è su `ws://HOST:8080/ws`. Ogni messaggio è un oggetto con il campo `type`.
I tipi TypeScript sono in `web/src/protocol.ts`.

**Browser → ponte**

| `type`           | Campi                                          | Comando Z21                       |
|------------------|------------------------------------------------|-----------------------------------|
| `power`          | `on: boolean`                                  | LAN_X_SET_TRACK_POWER_ON/OFF      |
| `stop`           | –                                              | LAN_X_SET_STOP                    |
| `status`         | –                                              | LAN_X_GET_STATUS + SYSTEMSTATE    |
| `loco.subscribe` | `address`                                      | LAN_X_GET_LOCO_INFO               |
| `loco.drive`     | `address`, `speed` 0–126, `forward`            | LAN_X_SET_LOCO_DRIVE (128 step)   |
| `loco.estop`     | `address`                                      | LAN_X_SET_LOCO_E_STOP             |
| `loco.function`  | `address`, `fn` 0–31, `mode` on/off/toggle     | LAN_X_SET_LOCO_FUNCTION           |

**Ponte → browser** (inoltrati a tutti i browser connessi)

| `type`          | Campi                                                                 |
|-----------------|-----------------------------------------------------------------------|
| `hello`         | `version`, `z21Host`, `z21Online` (solo al client appena connesso)   |
| `z21`           | `online`: la centralina risponde o no (nessuna risposta per 12 s)    |
| `trackPower`    | `on`                                                                  |
| `shortCircuit`  | –                                                                     |
| `emergencyStop` | –                                                                     |
| `status`        | `emergencyStop`, `trackVoltageOff`, `shortCircuit`, `programmingMode`|
| `systemState`   | correnti (mA), `temperature`, tensioni (mV) + i flag di `status`     |
| `locoInfo`      | `address`, `speedSteps`, `speed`, `forward`, `busy`, `emergencyStop`, `functions[32]` |
| `error`         | `message`                                                             |

## Limiti della prima versione

- guida sempre a 128 step;
- nessuna autenticazione né TLS: da usare solo nella rete di casa;
- frame WebSocket non frammentati fino a 4 KB, massimo 16 browser.
