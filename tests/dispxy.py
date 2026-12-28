# dispxy-main.jb 의 그림 (BMP · 960×540): 빨간 사각형이 가운데 위 (아래 변 = 화면 가운데) · 화면의 1/4 크기인지
import struct, sys
d = open(sys.argv[1], 'rb').read(); off, w, h, bpp = struct.unpack_from('<I', d, 10)[0], *struct.unpack_from('<ii', d, 18), struct.unpack_from('<H', d, 28)[0] // 8
row = (w * bpp + 3) // 4 * 4; H = abs(h); P = []
for y in range(H):
    r = d[off + (y if h < 0 else H - 1 - y) * row:][:w * bpp]
    P += [(x, y) for x in range(w) if r[x * bpp + 2] > 200 and r[x * bpp] < 60]
if not P: sys.exit('✖ 사각형이 보이지 않음')
b = [min(p[0] for p in P), min(p[1] for p in P), max(p[0] for p in P) + 1, max(p[1] for p in P) + 1]
want = [w * 3 // 8, H // 4, w * 5 // 8, H // 2]; print(w, H, b, want)
if any(abs(a - c) > 1 for a, c in zip(b, want)): sys.exit('✖ 사각형 자리가 다름')
