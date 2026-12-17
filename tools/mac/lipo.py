#!/usr/bin/env python3
# 맥 universal 합치기 (lipo 대신 · 어느 OS 에서든): lipo.py <출력> <arm64 Mach-O> <x64 Mach-O>
import struct, sys
out, a, x = sys.argv[1:4]
A, X = open(a, 'rb').read(), open(x, 'rb').read()
for b in (A, X):
    if struct.unpack_from('<I', b, 0)[0] != 0xFEEDFACF: sys.exit('✖ 64비트 Mach-O 가 아닙니다')
al = 16384; oa = al; ox = (oa + len(X) + al - 1) // al * al
def ent(b, off): ct, st = struct.unpack_from('<II', b, 4); return struct.pack('>IIIII', ct, st & 0xFFFFFF, off, len(b), 14)
h = struct.pack('>II', 0xCAFEBABE, 2) + ent(X, oa) + ent(A, ox)
o = bytearray(ox + len(A)); o[:len(h)] = h; o[oa:oa + len(X)] = X; o[ox:] = A
open(out, 'wb').write(o)
