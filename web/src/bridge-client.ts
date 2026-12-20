/**
 * Client WebSocket verso il ponte C, con riconnessione automatica.
 *
 * Espone un'API tipizzata (power(), drive(), ...) così che l'interfaccia non
 * debba mai comporre JSON a mano, ed emette gli eventi del ponte già
 * convertiti nei tipi di protocol.ts.
 */
import type { BridgeEvent, Command, FunctionMode } from "./protocol.js";

export type ConnectionState = "connecting" | "open" | "closed";

type EventHandler = (ev: BridgeEvent) => void;
type StateHandler = (state: ConnectionState) => void;

export class BridgeClient {
  private ws: WebSocket | null = null;
  private retryMs = 500;
  private readonly maxRetryMs = 5000;
  private readonly eventHandlers = new Set<EventHandler>();
  private readonly stateHandlers = new Set<StateHandler>();

  constructor(private readonly url: string) {}

  /** Apre la connessione; se cade riprova con attesa crescente (0,5 s → 5 s). */
  connect(): void {
    this.setState("connecting");
    const ws = new WebSocket(this.url);
    this.ws = ws;

    ws.addEventListener("open", () => {
      this.retryMs = 500;
      this.setState("open");
    });

    ws.addEventListener("message", (msg) => {
      let ev: BridgeEvent;
      try {
        ev = JSON.parse(String(msg.data)) as BridgeEvent;
      } catch {
        console.warn("messaggio non JSON dal ponte", msg.data);
        return;
      }
      this.eventHandlers.forEach((h) => h(ev));
    });

    ws.addEventListener("close", () => {
      if (this.ws !== ws) return;
      this.ws = null;
      this.setState("closed");
      setTimeout(() => this.connect(), this.retryMs);
      this.retryMs = Math.min(this.retryMs * 2, this.maxRetryMs);
    });
  }

  onEvent(handler: EventHandler): void {
    this.eventHandlers.add(handler);
  }

  onState(handler: StateHandler): void {
    this.stateHandlers.add(handler);
  }

  get isOpen(): boolean {
    return this.ws?.readyState === WebSocket.OPEN;
  }

  // ---- comandi -------------------------------------------------------------

  power(on: boolean): void { this.send({ type: "power", on }); }
  emergencyStopAll(): void { this.send({ type: "stop" }); }
  requestStatus(): void { this.send({ type: "status" }); }
  subscribeLoco(address: number): void { this.send({ type: "loco.subscribe", address }); }
  drive(address: number, speed: number, forward: boolean): void {
    this.send({ type: "loco.drive", address, speed, forward });
  }
  emergencyStopLoco(address: number): void { this.send({ type: "loco.estop", address }); }
  setFunction(address: number, fn: number, mode: FunctionMode): void {
    this.send({ type: "loco.function", address, fn, mode });
  }

  private send(cmd: Command): void {
    if (!this.isOpen) return; // offline: il comando viene scartato, non accodato
    this.ws!.send(JSON.stringify(cmd));
  }

  private setState(state: ConnectionState): void {
    this.stateHandlers.forEach((h) => h(state));
  }
}
