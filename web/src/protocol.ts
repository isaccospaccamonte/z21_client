/**
 * Tipi dei messaggi JSON scambiati con il ponte C (bridge/src/bridge.c).
 *
 * Tenere questo file allineato al commento in testa a bridge.c: è il
 * "contratto" tra frontend e ponte.
 */

/** Versione del protocollo annunciata dal ponte nel messaggio "hello". */
export const PROTOCOL_VERSION = 1;

// ---------------------------------------------------------------------------
// Browser → ponte
// ---------------------------------------------------------------------------

export type FunctionMode = "on" | "off" | "toggle";

export type Command =
  | { type: "power"; on: boolean }
  | { type: "stop" }
  | { type: "status" }
  | { type: "loco.subscribe"; address: number }
  | { type: "loco.drive"; address: number; speed: number; forward: boolean }
  | { type: "loco.estop"; address: number }
  | { type: "loco.function"; address: number; fn: number; mode: FunctionMode };

// ---------------------------------------------------------------------------
// Ponte → browser
// ---------------------------------------------------------------------------

/** Flag di CentralState della Z21 (LAN_X_STATUS_CHANGED / SystemState). */
export interface CentralState {
  emergencyStop: boolean;
  trackVoltageOff: boolean;
  shortCircuit: boolean;
  programmingMode: boolean;
}

export interface HelloEvent { type: "hello"; version: number; z21Host: string; z21Online: boolean }
export interface Z21OnlineEvent { type: "z21"; online: boolean }
export interface TrackPowerEvent { type: "trackPower"; on: boolean }
export interface ShortCircuitEvent { type: "shortCircuit" }
export interface EmergencyStopEvent { type: "emergencyStop" }
export interface StatusEvent extends CentralState { type: "status" }

export interface SystemStateEvent extends CentralState {
  type: "systemState";
  /** mA sul binario principale */
  mainCurrent: number;
  /** mA sul binario di programmazione */
  progCurrent: number;
  /** °C interni della centralina */
  temperature: number;
  /** mV di alimentazione */
  supplyVoltage: number;
  /** mV sul binario */
  trackVoltage: number;
}

export interface LocoInfoEvent {
  type: "locoInfo";
  address: number;
  speedSteps: 14 | 28 | 128;
  /** velocità logica: 0 = fermo, poi 1..(step-2) */
  speed: number;
  forward: boolean;
  /** il decoder è in stop d'emergenza */
  emergencyStop: boolean;
  /** la loco è comandata da un altro palmare X-Bus */
  busy: boolean;
  /** stato di F0..F31 */
  functions: boolean[];
}

export interface ErrorEvent { type: "error"; message: string }

export type BridgeEvent =
  | HelloEvent
  | Z21OnlineEvent
  | TrackPowerEvent
  | ShortCircuitEvent
  | EmergencyStopEvent
  | StatusEvent
  | SystemStateEvent
  | LocoInfoEvent
  | ErrorEvent;
