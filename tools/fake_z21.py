#!/usr/bin/env python3
"""
Finta centralina Z21 per provare il ponte senza hardware.

Ascolta su UDP (default 127.0.0.1:21105), capisce un sottoinsieme del
protocollo LAN Z21 e risponde come farebbe la centralina vera:

  LAN_X_SET_TRACK_POWER_ON/OFF  -> LAN_X_BC_TRACK_POWER_ON/OFF
  LAN_X_SET_STOP                -> LAN_X_BC_STOPPED
  LAN_X_GET_STATUS              -> LAN_X_STATUS_CHANGED
  LAN_SYSTEMSTATE_GETDATA       -> LAN_SYSTEMSTATE_DATACHANGED
  LAN_X_GET_LOCO_INFO           -> LAN_X_LOCO_INFO
  LAN_X_SET_LOCO_DRIVE          -> LAN_X_LOCO_INFO (a tutti i client)
  LAN_X_SET_LOCO_FUNCTION       -> LAN_X_LOCO_INFO
  LAN_X_SET_LOCO_E_STOP         -> LAN_X_LOCO_INFO (velocità 0)

Uso:  python3 tools/fake_z21.py [--host 127.0.0.1] [--port 21105]
"""
import argparse
import socket
import struct


def xor(data: bytes) -> int:
    x = 0
    for b in data:
        x ^= b
    return x


def x_packet(xbytes: bytes) -> bytes:
    """Incapsula un messaggio X-Bus (header LAN 0x40) aggiungendo lo XOR."""
    payload = xbytes + bytes([xor(xbytes)])
    return struct.pack("<HH", 4 + len(payload), 0x40) + payload


class FakeZ21:
    def __init__(self) -> None:
        self.power = True
        self.estop = False
        self.locos: dict[int, dict] = {}
        self.clients: set = set()

    def loco(self, addr: int) -> dict:
        return self.locos.setdefault(addr, {"speed": 0, "fwd": True, "fn": 0})

    def central_state(self) -> int:
        return (0x01 if self.estop else 0) | (0 if self.power else 0x02)

    def loco_info(self, addr: int) -> bytes:
        l = self.loco(addr)
        # velocità logica 0..126 -> codifica DCC128: 0=stop, 1=e-stop, n+1=step n
        v = 0 if l["speed"] == 0 else l["speed"] + 1
        db3 = (0x80 if l["fwd"] else 0) | v
        fn = l["fn"]
        db4 = ((fn & 1) << 4) | ((fn >> 1) & 0x0F)            # F0, F1..F4
        db5 = (fn >> 5) & 0xFF                                  # F5..F12
        db6 = (fn >> 13) & 0xFF
        db7 = (fn >> 21) & 0xFF
        db8 = (fn >> 29) & 0x07
        msb = (addr >> 8) & 0x3F
        if addr >= 128:
            msb |= 0xC0
        return x_packet(bytes([0xEF, msb, addr & 0xFF, 0x04, db3, db4, db5, db6, db7, db8]))

    def handle(self, pkt: bytes, src, sock: socket.socket) -> None:
        self.clients.add(src)
        if len(pkt) < 4:
            return
        length, header = struct.unpack_from("<HH", pkt)
        data = pkt[4:length]

        def reply(p: bytes) -> None:
            sock.sendto(p, src)

        def broadcast(p: bytes) -> None:
            for c in self.clients:
                sock.sendto(p, c)

        if header == 0x30:                                     # LAN_LOGOFF
            self.clients.discard(src)
            print(f"{src} logoff")
            return
        if header == 0x50:                                     # LAN_SET_BROADCASTFLAGS
            print(f"{src} broadcast flags 0x{struct.unpack_from('<I', data)[0]:08x}")
            return
        if header == 0x10:                                     # LAN_GET_SERIAL_NUMBER
            reply(struct.pack("<HHI", 8, 0x10, 123456))
            return
        if header == 0x85:                                     # LAN_SYSTEMSTATE_GETDATA
            reply(struct.pack("<HHhhhhHHBBBB", 0x14, 0x84, 120, 0, 115, 35,
                              18000, 16000, self.central_state(), 0, 0, 0x1F))
            return
        if header != 0x40 or not data:
            print(f"{src} pacchetto ignorato: {pkt.hex(' ')}")
            return

        x = data
        if xor(x[:-1]) != x[-1]:
            print(f"{src} XOR errato: {pkt.hex(' ')}")
            return
        print(f"{src} X {x.hex(' ')}")

        if x[0] == 0x21 and x[1] == 0x81:                     # TRACK_POWER_ON
            self.power, self.estop = True, False
            broadcast(x_packet(bytes([0x61, 0x01])))
        elif x[0] == 0x21 and x[1] == 0x80:                   # TRACK_POWER_OFF
            self.power = False
            broadcast(x_packet(bytes([0x61, 0x00])))
        elif x[0] == 0x21 and x[1] == 0x24:                   # GET_STATUS
            reply(x_packet(bytes([0x62, 0x22, self.central_state()])))
        elif x[0] == 0x80:                                     # SET_STOP
            self.estop = True
            broadcast(x_packet(bytes([0x81, 0x00])))
        elif x[0] == 0xE3 and x[1] == 0xF0:                   # GET_LOCO_INFO
            addr = ((x[2] & 0x3F) << 8) | x[3]
            reply(self.loco_info(addr))
        elif x[0] == 0xE4 and (x[1] & 0xF0) == 0x10:          # SET_LOCO_DRIVE
            addr = ((x[2] & 0x3F) << 8) | x[3]
            l = self.loco(addr)
            v = x[4] & 0x7F
            l["fwd"] = bool(x[4] & 0x80)
            l["speed"] = 0 if v <= 1 else v - 1
            broadcast(self.loco_info(addr))
        elif x[0] == 0xE4 and x[1] == 0xF8:                   # SET_LOCO_FUNCTION
            addr = ((x[2] & 0x3F) << 8) | x[3]
            l = self.loco(addr)
            mode, fn = x[4] >> 6, x[4] & 0x3F
            if mode == 0:
                l["fn"] &= ~(1 << fn)
            elif mode == 1:
                l["fn"] |= 1 << fn
            elif mode == 2:
                l["fn"] ^= 1 << fn
            broadcast(self.loco_info(addr))
        elif x[0] == 0x92:                                     # SET_LOCO_E_STOP
            addr = ((x[1] & 0x3F) << 8) | x[2]
            self.loco(addr)["speed"] = 0
            broadcast(self.loco_info(addr))
        else:
            reply(x_packet(bytes([0x61, 0x82])))               # LAN_X_UNKNOWN_COMMAND


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=21105)
    args = ap.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((args.host, args.port))
    print(f"finta Z21 in ascolto su {args.host}:{args.port}", flush=True)
    z21 = FakeZ21()
    while True:
        pkt, src = sock.recvfrom(1472)
        z21.handle(pkt, src, sock)


if __name__ == "__main__":
    main()
