// Prova end-to-end: browser simulato (Node 22, WebSocket nativo) → ponte → finta Z21.
// Uso: node tools/ws_smoke_test.mjs [ws://localhost:8080/ws]
const url = process.argv[2] ?? "ws://localhost:8080/ws";
const ws = new WebSocket(url);
const seen = [];
const wait = (ms) => new Promise((r) => setTimeout(r, ms));

ws.addEventListener("message", (m) => {
  const ev = JSON.parse(m.data);
  seen.push(ev);
  console.log("<-", m.data);
});

ws.addEventListener("open", async () => {
  const send = (o) => { console.log("->", JSON.stringify(o)); ws.send(JSON.stringify(o)); };
  await wait(200);
  send({ type: "power", on: false });
  await wait(200);
  send({ type: "power", on: true });
  await wait(200);
  send({ type: "loco.subscribe", address: 3 });
  await wait(200);
  send({ type: "loco.drive", address: 3, speed: 60, forward: false });
  await wait(200);
  send({ type: "loco.function", address: 3, fn: 0, mode: "toggle" });
  await wait(200);
  send({ type: "loco.drive", address: 1234, speed: 126, forward: true });
  await wait(200);
  send({ type: "stop" });
  await wait(200);
  send({ type: "status" });
  await wait(200);
  send({ type: "loco.drive", address: 3, speed: 500, forward: true }); // errore atteso
  await wait(300);
  ws.close();

  const has = (pred, label) => {
    const ok = seen.some(pred);
    console.log(ok ? "OK  " : "FAIL", label);
    return ok;
  };
  const results = [
    has((e) => e.type === "hello" && e.version === 1, "hello"),
    has((e) => e.type === "trackPower" && e.on === false, "trackPower off"),
    has((e) => e.type === "trackPower" && e.on === true, "trackPower on"),
    has((e) => e.type === "locoInfo" && e.address === 3 && e.speed === 60 && e.forward === false, "loco 3 a 60 indietro"),
    has((e) => e.type === "locoInfo" && e.address === 3 && e.functions[0] === true, "loco 3 F0 accesa"),
    has((e) => e.type === "locoInfo" && e.address === 1234 && e.speed === 126, "loco 1234 (indirizzo lungo) a 126"),
    has((e) => e.type === "emergencyStop", "stop d'emergenza"),
    has((e) => e.type === "systemState" && e.mainCurrent === 120, "systemState"),
    has((e) => e.type === "error", "errore su velocità fuori range"),
  ];
  process.exit(results.every(Boolean) ? 0 : 1);
});
