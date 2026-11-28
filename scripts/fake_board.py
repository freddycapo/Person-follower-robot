#!/usr/bin/env python3
"""
Scheda finta per provare hub_node senza hardware.

Crea una pseudo-seriale (link simbolico, default /tmp/ttyFAKE), decodifica i
frame di uart-lib che arrivano (COBS + CRC16-CCITT-FALSE) e li stampa.

    scripts/fake_board.py
    ros2 launch pasqualo_teleop head_teleop.launch.py port:=/tmp/ttyFAKE
"""
import argparse
import os
import struct
import tty

MSG = {
    0x40: ('SERVO', '<Bh', lambda ch, cdeg: f'ch={ch} angle={cdeg / 100:+.2f} deg'),
}
SERVO_NAMES = {14: 'tilt', 15: 'pan'}


def crc16_ccitt(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if crc & 0x8000 else (crc << 1)
            crc &= 0xFFFF
    return crc


def cobs_decode(data: bytes) -> bytes:
    out, i = bytearray(), 0
    while i < len(data):
        code = data[i]
        i += 1
        if code == 0 or i + code - 1 > len(data):
            raise ValueError('COBS non valido')
        out += data[i:i + code - 1]
        i += code - 1
        if code != 0xFF and i < len(data):
            out.append(0)
    return bytes(out)


def handle(frame: bytes, only_changes: bool, last: dict):
    try:
        raw = cobs_decode(frame)
    except ValueError as e:
        print(f'!! {e}: {frame.hex(" ")}')
        return
    if len(raw) < 4:
        print(f'!! frame troppo corto: {raw.hex(" ")}')
        return
    body, crc = raw[:-2], struct.unpack('<H', raw[-2:])[0]
    if crc16_ccitt(body) != crc:
        print(f'!! CRC errato: {raw.hex(" ")}')
        return
    msg_id, seq, payload = body[0], body[1], body[2:]
    if msg_id not in MSG:
        print(f'?? id=0x{msg_id:02X} seq={seq} payload={payload.hex(" ")}')
        return
    name, fmt, fmt_fn = MSG[msg_id]
    if struct.calcsize(fmt) != len(payload):
        print(f'!! {name}: payload di {len(payload)} byte, attesi {struct.calcsize(fmt)}')
        return
    fields = struct.unpack(fmt, payload)
    key = (msg_id, fields[0])
    if only_changes and last.get(key) == fields:
        return
    last[key] = fields
    extra = f' ({SERVO_NAMES.get(fields[0], "?")})' if msg_id == 0x40 else ''
    print(f'{name:6} seq={seq:3} {fmt_fn(*fields)}{extra}')


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    ap.add_argument('--link', default='/tmp/ttyFAKE', help='percorso della seriale finta')
    ap.add_argument('--all', action='store_true',
                    help='stampa tutti i frame (default: solo quando un valore cambia)')
    args = ap.parse_args()

    master, slave = os.openpty()
    tty.setraw(master)
    tty.setraw(slave)
    if os.path.lexists(args.link):
        os.remove(args.link)
    os.symlink(os.ttyname(slave), args.link)
    print(f'scheda finta su {args.link} -> {os.ttyname(slave)}  (Ctrl+C per uscire)')

    buf, last = bytearray(), {}
    try:
        while True:
            for b in os.read(master, 256):
                if b == 0:
                    if buf:
                        handle(bytes(buf), not args.all, last)
                    buf.clear()
                else:
                    buf.append(b)
    except KeyboardInterrupt:
        pass
    finally:
        os.remove(args.link)


if __name__ == '__main__':
    main()
