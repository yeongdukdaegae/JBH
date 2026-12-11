#!/usr/bin/env python3
"""두 PNG (8비트 RGB · RGBA · 엔진의 --shot) 의 다른 픽셀 수 — 외부 패키지 없이 (zlib 만)
   쓰는 법: png_diff.py a.png b.png [문턱=40] [최대 다른 픽셀=0]  → 다른 픽셀이 최대보다 많으면 1 로 끝남"""
import sys, zlib, struct

def load(p):
    b = open(p, 'rb').read()
    assert b[:8] == b'\x89PNG\r\n\x1a\n', p
    i, idat, w = 8, b'', 0
    while i < len(b):
        n, t = struct.unpack('>I4s', b[i:i + 8]); d = b[i + 8:i + 8 + n]; i += 12 + n
        if t == b'IHDR': w, h, bd, ct = struct.unpack('>IIBB', d[:10]); assert bd == 8 and ct in (2, 6), (p, bd, ct); ch = 3 if ct == 2 else 4
        elif t == b'IDAT': idat += d
    raw = zlib.decompress(idat); st = w * ch; out = bytearray(); prev = bytearray(st); k = 0
    for _ in range(h):
        f = raw[k]; row = bytearray(raw[k + 1:k + 1 + st]); k += 1 + st
        for x in range(st):
            a = row[x - ch] if x >= ch else 0; c = prev[x - ch] if x >= ch else 0; u = prev[x]
            if f == 1: row[x] = (row[x] + a) & 255
            elif f == 2: row[x] = (row[x] + u) & 255
            elif f == 3: row[x] = (row[x] + (a + u) // 2) & 255
            elif f == 4:
                pp = a + u - c; pa, pb, pc = abs(pp - a), abs(pp - u), abs(pp - c)
                row[x] = (row[x] + (a if pa <= pb and pa <= pc else u if pb <= pc else c)) & 255
        out += row; prev = row
    return w, h, ch, out

a, b = load(sys.argv[1]), load(sys.argv[2])
th = int(sys.argv[3]) if len(sys.argv) > 3 else 40; mx = int(sys.argv[4]) if len(sys.argv) > 4 else 0
if a[:2] != b[:2]: print(f'크기가 다름: {a[:2]} {b[:2]}'); sys.exit(1)
n = 0
for i in range(a[0] * a[1]):
    if max(abs(a[3][i * a[2] + c] - b[3][i * b[2] + c]) for c in range(3)) > th: n += 1
print(f'다른 픽셀 {n} / {a[0] * a[1]} (문턱 {th})')
sys.exit(1 if n > mx else 0)
