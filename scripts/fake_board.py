#!/usr/bin/env python3
"""
STM32 finto per provare il lato Pi senza hardware.

Crea una pseudo-seriale (link simbolico, default /tmp/ttyFAKE), decodifica i
frame di uart-lib che arrivano (COBS + CRC16-CCITT-FALSE) e li stampa.
Puntate il nodo che apre la UART su questa porta (parametro port:=/tmp/ttyFAKE).

Con --imu-rate > 0 manda anche frame IMU (0x01) di un robot fermo: gravità su +z,
rumore gaussiano e un piccolo bias costante sul giroscopio. Le scale (±4 g, ±500 dps)
e il timestamp in microsecondi sono PROVVISORI, come in config/hub.yaml.

Quando aggiungete un messaggio in uart-msg.h, aggiungetelo anche a MSG qui sotto
(formato struct di Python, '<' = little endian e packed come #pragma pack(1)).
"""
import argparse
import os
import random
import select
import struct
import time
import tty

# id -> (nome, formato struct, funzione che formatta i campi)
MSG = {
    0x01: ('IMU', '<I6h', lambda t, ax, ay, az, gx, gy, gz:
           f't={t} acc=({ax},{ay},{az}) gyro=({gx},{gy},{gz})'),
    0x40: ('SERVO', '<Bh', lambda ch, cdeg: f'ch={ch} angle={cdeg / 100:+.2f} deg'),
}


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


def cobs_encode(data: bytes) -> bytes:
    out, block = bytearray(), bytearray()
    for b in data:
        if b == 0:
            out += bytes([len(block) + 1]) + block
            block.clear()
        else:
            block.append(b)
            if len(block) == 254:
                out += bytes([255]) + block
                block.clear()
    out += bytes([len(block) + 1]) + block
    return bytes(out)


def encode_frame(msg_id: int, seq: int, payload: bytes) -> bytes:
    body = bytes([msg_id, seq & 0xFF]) + payload
    return cobs_encode(body + struct.pack('<H', crc16_ccitt(body))) + b'\x00'


# fake IMU: scale provvisorie, uguali ai default di hub.yaml
ACC_LSB_PER_G = 8192.0                  # ±4 g
GYRO_LSB_PER_DPS = 32768.0 / 500.0      # ±500 dps
GYRO_BIAS_DPS = (0.3, -0.2, 0.1)


def imu_payload(t_us: int) -> bytes:
    def clamp(v):
        return max(-32768, min(32767, round(v)))
    acc = [random.gauss(0, 0.01) for _ in range(3)]
    acc[2] += 1.0
    gyro = [b + random.gauss(0, 0.05) for b in GYRO_BIAS_DPS]
    return struct.pack('<I6h', t_us & 0xFFFFFFFF,
                       *(clamp(a * ACC_LSB_PER_G) for a in acc),
                       *(clamp(g * GYRO_LSB_PER_DPS) for g in gyro))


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
    if only_changes and last.get(msg_id) == fields:
        return
    last[msg_id] = fields
    print(f'{name:6} seq={seq:3} {fmt_fn(*fields)}')


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    ap.add_argument('--link', default='/tmp/ttyFAKE', help='percorso della seriale finta')
    ap.add_argument('--all', action='store_true',
                    help='stampa tutti i frame (default: solo quando un valore cambia)')
    ap.add_argument('--imu-rate', type=float, default=200.0,
                    help='frequenza dei frame IMU inviati in Hz (0 = non inviare)')
    args = ap.parse_args()

    master, slave = os.openpty()
    tty.setraw(master)
    tty.setraw(slave)
    os.set_blocking(master, False)  # se nessuno legge, i frame IMU si perdono come su una UART vera
    if os.path.lexists(args.link):
        os.remove(args.link)
    os.symlink(os.ttyname(slave), args.link)
    print(f'scheda finta su {args.link} -> {os.ttyname(slave)}  (Ctrl+C per uscire)')

    buf, last = bytearray(), {}
    period = 1.0 / args.imu_rate if args.imu_rate > 0 else None
    t0 = time.monotonic()
    next_imu, seq = t0, 0
    try:
        while True:
            if period is not None:
                now = time.monotonic()
                while now >= next_imu:
                    t_us = int((next_imu - t0) * 1e6)
                    try:
                        os.write(master, encode_frame(0x01, seq, imu_payload(t_us)))
                    except BlockingIOError:
                        pass
                    seq += 1
                    next_imu += period
                timeout = max(0.0, next_imu - time.monotonic())
            else:
                timeout = None
            if not select.select([master], [], [], timeout)[0]:
                continue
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
