/**
 * Interfaccia del regolatore: collega i controlli HTML al BridgeClient.
 *
 * Principio: l'interfaccia mostra lo stato che arriva DALLA Z21 (broadcast
 * inoltrati dal ponte), non quello che crede di aver impostato. Così, se
 * un multiMaus o un'altra scheda cambia la velocità, lo vediamo subito.
 */
import { BridgeClient, type ConnectionState } from "./bridge-client.js";
import type { BridgeEvent, CentralState, LocoInfoEvent } from "./protocol.js";

/** Quante funzioni mostrare nella griglia (F0..F9). */
const FUNCTION_COUNT = 10;
/** Intervallo minimo tra due comandi di velocità mentre si trascina lo slider. */
const DRIVE_THROTTLE_MS = 100;

// ---------------------------------------------------------------------------
// Riferimenti al DOM
// ---------------------------------------------------------------------------

function $<T extends HTMLElement>(id: string): T {
  const el = document.getElementById(id);
  if (!el) throw new Error(`elemento #${id} mancante in index.html`);
  return el as T;
}

const ui = {
  bridgeState: $("bridge-state"),
  z21State: $("z21-state"),
  trackStatus: $("track-status"),
  powerOn: $<HTMLButtonElement>("power-on"),
  powerOff: $<HTMLButtonElement>("power-off"),
  stopAll: $<HTMLButtonElement>("stop-all"),
  mCurrent: $("m-current"),
  mVoltage: $("m-voltage"),
  mTemp: $("m-temp"),
  locoForm: $<HTMLFormElement>("loco-form"),
  locoAddress: $<HTMLInputElement>("loco-address"),
  locoInfo: $("loco-info"),
  speed: $<HTMLInputElement>("speed"),
  speedValue: $<HTMLOutputElement>("speed-value"),
  dirFwd: $<HTMLButtonElement>("dir-fwd"),
  dirRev: $<HTMLButtonElement>("dir-rev"),
  locoStop: $<HTMLButtonElement>("loco-stop"),
  locoEstop: $<HTMLButtonElement>("loco-estop"),
  functions: $("functions"),
  toast: $("toast"),
};

// ---------------------------------------------------------------------------
// Stato locale dell'interfaccia
// ---------------------------------------------------------------------------

const state = {
  address: null as number | null, // loco selezionata
  forward: true,
  speed: 0,
  dragging: false, // l'utente sta muovendo lo slider: non sovrascriverlo dai broadcast
  lastDriveSent: 0,
  pendingDrive: 0 as ReturnType<typeof setTimeout> | 0,
};

// ---------------------------------------------------------------------------
// Connessione al ponte
// ---------------------------------------------------------------------------

/**
 * URL del WebSocket: per default lo stesso host che serve la pagina, percorso
 * /ws. Si può forzare con ?bridge=ws://192.168.0.10:8080/ws (utile se la
 * pagina è servita da un altro server durante lo sviluppo).
 */
function bridgeUrl(): string {
  const override = new URLSearchParams(location.search).get("bridge");
  if (override) return override;
  const proto = location.protocol === "https:" ? "wss:" : "ws:";
  const host = location.host || "localhost:8080";
  return `${proto}//${host}/ws`;
}

const bridge = new BridgeClient(bridgeUrl());

bridge.onState(renderConnection);
bridge.onEvent(handleEvent);

// ---------------------------------------------------------------------------
// Eventi dal ponte → interfaccia
// ---------------------------------------------------------------------------

function handleEvent(ev: BridgeEvent): void {
  switch (ev.type) {
    case "hello":
      renderZ21Online(ev.z21Online, ev.z21Host);
      if (state.address !== null) bridge.subscribeLoco(state.address); // dopo una riconnessione
      break;
    case "z21":
      renderZ21Online(ev.online);
      break;
    case "trackPower":
      renderTrack(ev.on ? "on" : "off");
      break;
    case "shortCircuit":
      renderTrack("short");
      break;
    case "emergencyStop":
      renderTrack("stop");
      break;
    case "status":
      renderCentralState(ev);
      break;
    case "systemState":
      renderCentralState(ev);
      ui.mCurrent.textContent = `${ev.mainCurrent} mA`;
      ui.mVoltage.textContent = `${(ev.trackVoltage / 1000).toFixed(1)} V`;
      ui.mTemp.textContent = `${ev.temperature} °C`;
      break;
    case "locoInfo":
      if (ev.address === state.address) renderLoco(ev);
      break;
    case "error":
      showToast(ev.message);
      break;
  }
}

function renderConnection(s: ConnectionState): void {
  const label = { connecting: "connessione…", open: "connesso", closed: "disconnesso" }[s];
  ui.bridgeState.dataset.state = s;
  ui.bridgeState.textContent = `Ponte: ${label}`;
  if (s !== "open") renderZ21Online(null);
  updateEnabled();
}

function renderZ21Online(online: boolean | null, host?: string): void {
  ui.z21State.dataset.state = online === null ? "unknown" : online ? "online" : "offline";
  const where = host ? ` (${host})` : "";
  ui.z21State.textContent =
    online === null ? "Centralina: ?" : `Centralina${where}: ${online ? "online" : "non risponde"}`;
}

type TrackState = "on" | "off" | "stop" | "short" | "unknown";

function renderTrack(s: TrackState): void {
  const text: Record<TrackState, string> = {
    on: "Corrente inserita",
    off: "Corrente disinserita",
    stop: "Stop d'emergenza attivo",
    short: "CORTOCIRCUITO",
    unknown: "Stato sconosciuto",
  };
  ui.trackStatus.dataset.state = s;
  ui.trackStatus.textContent = text[s];
}

/** Il CentralState riassume tutto: la priorità va alla condizione più grave. */
function renderCentralState(cs: CentralState): void {
  if (cs.shortCircuit) renderTrack("short");
  else if (cs.trackVoltageOff) renderTrack("off");
  else if (cs.emergencyStop) renderTrack("stop");
  else renderTrack("on");
}

function renderLoco(info: LocoInfoEvent): void {
  state.forward = info.forward;
  if (!state.dragging) {
    state.speed = info.speed;
    ui.speed.value = String(info.speed);
    ui.speedValue.value = String(info.speed);
  }
  ui.dirFwd.setAttribute("aria-pressed", String(info.forward));
  ui.dirRev.setAttribute("aria-pressed", String(!info.forward));

  const notes = [`${info.speedSteps} step`];
  if (info.busy) notes.push("comandata da un altro palmare");
  ui.locoInfo.textContent = `Loco ${info.address} · ${notes.join(" · ")}`;

  ui.functions.querySelectorAll<HTMLButtonElement>("button").forEach((btn, i) => {
    btn.setAttribute("aria-pressed", String(Boolean(info.functions[i])));
  });
}

// ---------------------------------------------------------------------------
// Interfaccia → comandi al ponte
// ---------------------------------------------------------------------------

ui.powerOn.addEventListener("click", () => bridge.power(true));
ui.powerOff.addEventListener("click", () => bridge.power(false));
ui.stopAll.addEventListener("click", () => bridge.emergencyStopAll());

ui.locoForm.addEventListener("submit", (e) => {
  e.preventDefault();
  const addr = Number(ui.locoAddress.value);
  if (!Number.isInteger(addr) || addr < 1 || addr > 9999) {
    showToast("Indirizzo non valido (1–9999)");
    return;
  }
  state.address = addr;
  ui.locoInfo.textContent = `Loco ${addr} · in attesa di risposta…`;
  bridge.subscribeLoco(addr); // la Z21 risponde con locoInfo e ci iscrive ai cambiamenti
  updateEnabled();
});

ui.speed.addEventListener("pointerdown", () => (state.dragging = true));
ui.speed.addEventListener("pointerup", () => (state.dragging = false));
ui.speed.addEventListener("input", () => {
  state.speed = Number(ui.speed.value);
  ui.speedValue.value = ui.speed.value;
  scheduleDrive();
});

ui.dirFwd.addEventListener("click", () => setDirection(true));
ui.dirRev.addEventListener("click", () => setDirection(false));

ui.locoStop.addEventListener("click", () => {
  state.speed = 0;
  ui.speed.value = "0";
  ui.speedValue.value = "0";
  sendDrive();
});

ui.locoEstop.addEventListener("click", () => {
  if (state.address !== null) bridge.emergencyStopLoco(state.address);
});

for (let fn = 0; fn < FUNCTION_COUNT; fn++) {
  const btn = document.createElement("button");
  btn.className = "btn";
  btn.type = "button";
  btn.textContent = fn === 0 ? "F0 💡" : `F${fn}`;
  btn.setAttribute("aria-pressed", "false");
  btn.addEventListener("click", () => {
    if (state.address !== null) bridge.setFunction(state.address, fn, "toggle");
  });
  ui.functions.appendChild(btn);
}

function setDirection(forward: boolean): void {
  state.forward = forward;
  ui.dirFwd.setAttribute("aria-pressed", String(forward));
  ui.dirRev.setAttribute("aria-pressed", String(!forward));
  sendDrive();
}

/**
 * Lo slider genera decine di eventi al secondo: inviamo al massimo un comando
 * ogni DRIVE_THROTTLE_MS, e comunque sempre l'ultimo valore, per non
 * intasare la rete (la Z21 avverte che l'UDP può perdere pacchetti sotto carico).
 */
function scheduleDrive(): void {
  const wait = state.lastDriveSent + DRIVE_THROTTLE_MS - Date.now();
  if (wait <= 0) {
    sendDrive();
  } else if (!state.pendingDrive) {
    state.pendingDrive = setTimeout(sendDrive, wait);
  }
}

function sendDrive(): void {
  if (state.pendingDrive) clearTimeout(state.pendingDrive);
  state.pendingDrive = 0;
  state.lastDriveSent = Date.now();
  if (state.address !== null) bridge.drive(state.address, state.speed, state.forward);
}

// ---------------------------------------------------------------------------
// Varie
// ---------------------------------------------------------------------------

function updateEnabled(): void {
  const online = bridge.isOpen;
  const hasLoco = online && state.address !== null;
  for (const el of [ui.powerOn, ui.powerOff, ui.stopAll]) el.disabled = !online;
  for (const el of [ui.speed, ui.dirFwd, ui.dirRev, ui.locoStop, ui.locoEstop]) el.disabled = !hasLoco;
  ui.functions.querySelectorAll<HTMLButtonElement>("button").forEach((b) => (b.disabled = !hasLoco));
}

let toastTimer: ReturnType<typeof setTimeout> | undefined;
function showToast(message: string): void {
  ui.toast.textContent = message;
  ui.toast.hidden = false;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => (ui.toast.hidden = true), 4000);
}

updateEnabled();
bridge.connect();
