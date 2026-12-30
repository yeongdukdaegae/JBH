#!/usr/bin/env python3
"""대형 중전철 4 도어 전동차  (python3 tools/emu.py → models/*.glb)
단위 m · 원점 = 레일 윗면 · 차 가운데 · 위 +Y · 운전실 쪽 +Z · 왼쪽 +X
도면에서 읽은 비율: 정면 그림의 차체 폭 569 px = 3.12 m · 높이 632 px = 0.45 ~ 3.80 m"""
import os, sys, numpy as np, shapely
from shapely.geometry import Polygon, box as sbox, Point
from shapely.ops import unary_union
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from glb import Mesh
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'models')
W = 1.56; IN = 1.44                                    # 바깥 반폭 (폭 3.12) · 안벽
Y0, YT = .45, 3.80; SILL, FL = .95, 1.15               # 앞치마 밑 · 지붕 · 옆판 밑 · 바닥
fy = lambda px: Y0 + (746 - px) * (YT - Y0) / 632      # 정면 그림의 세로 px → m
fx = lambda px: (px - 1564.5) * 3.12 / 569
G0, G1 = fy(601), fy(508); B0, B1 = fy(482), fy(220)   # 녹색 띠 · 검은 창 띠
KY = G1                                                # 꺾이는 높이 = 녹색 띠 윗변 (옆 그림의 꺾임과 같은 자리)
HB = 9.75; ZF = 10.65                                  # 차체 길이 19.5 의 반 · 운전실은 0.9 m 더 나옴 (문 자리는 모든 차가 같게)
zf = lambda y: ZF - np.maximum(np.asarray(y, float) - KY, 0) / 3.       # 빗변 기울기 -3 (1 m 뒤로 갈 때 3 m 오름)
DC = (-7.305, -2.435, 2.435, 7.305); DW = .65; DY0, DY1 = 1.13, 3.02    # 문 넷 · 폭 1.3 m · 높이 1.87 m
R = .11; RC = .12                                      # 앞 모서리 · 지붕 모서리 반지름
WHITE, GREEN, BLACK = '#f1f3f2', '#08ed06', '#08090a'
def rr(x0, y0, x1, y1, r): return sbox(x0 + r, y0 + r, x1 - r, y1 - r).buffer(r, 6) if r else sbox(x0, y0, x1, y1)
def mats(m):
    m.mat_('white', WHITE, 0, .38, double=True); m.mat_('green', GREEN, 0, .42, double=True); m.mat_('black', BLACK, 0, .16, double=True); m.mat_('roof', '#b9bdbd', 0, .75, double=True); m.mat_('under', '#2b2d30', .2, .8); m.mat_('dark', '#3d3d3d', 0, .5)
    m.mat_('gask', '#141516', 0, .85, double=True); m.mat_('inw', '#e4e6e3', 0, .55, double=True); m.mat_('ceil', '#f0f1ee', 0, .6, double=True); m.mat_('floor', '#7f858a', 0, .7); m.mat_('steel', '#c3c8ca', .85, .32); m.mat_('seat', '#2f7d4a', 0, .9); m.mat_('lamp', '#fffdf4', 0, .5, glow=1.6); m.mat_('wheel', '#5a5450', .7, .5); m.mat_('conc', '#8b8f91', .1, .7)
def face(m, mat, g, f, n):
    """평면 다각형 g → f(u, v) 로 옮겨 붙임 · n = 바깥 방향"""
    for p in getattr(g, 'geoms', [g]):
        if p.geom_type != 'Polygon' or p.area < 1e-5: continue
        t = np.array([np.array(q.exterior.coords)[:3] for q in shapely.constrained_delaunay_triangles(p).geoms]).reshape(-1, 2); v = np.array([f(a, b) for a, b in t]).reshape(-1, 3, 3)
        bad = np.einsum('ij,j->i', np.cross(v[:, 1] - v[:, 0], v[:, 2] - v[:, 0]), np.array(n, float)) < 0; v[bad] = v[bad][:, ::-1]; m.tri(mat, v.reshape(-1, 3))
def reveal(m, mat, hole, f0, f1):                      # 구멍 둘레의 두께 (바깥 면 f0 → 안쪽 면 f1)
    for p in getattr(hole, 'geoms', [hole]):
        c = np.array(p.exterior.coords)
        for a, b in zip(c, c[1:]): q = [f0(*a), f0(*b), f1(*b), f1(*a)]; m.quad(mat, *q); m.quad(mat, *q[::-1])      # 엔진은 뒷면을 그리지 않으므로 두 번
BANDS = [(Y0, G0, 'white'), (G0, G1, 'green'), (G1, B0, 'white'), (B0, B1, 'black'), (B1, YT, 'white')]
def bands(m, g, f, n):                                 # 높이에 따라 흰 · 녹 · 검 띠로 나눠 붙임 (v = 높이)
    x0, _, x1, _ = g.bounds
    for a, b, mt in BANDS: face(m, mt, g.intersection(sbox(x0 - 1, a, x1 + 1, b)), f, n)
def sidewall(cab):                                     # 옆면 윤곽 (z, y) 과 구멍
    top = YT - RC; e = zf if cab else (lambda y: HB)
    g = Polygon([(-HB, SILL), (float(e(SILL)) - (R if cab else 0), SILL), (float(e(KY)) - (R if cab else 0), KY), (float(e(top)) - (R if cab else 0), top), (-HB, top)])
    if cab: g = g.union(Polygon([(ZF - 1.75, SILL + .001), (ZF - 1.45, Y0), (ZF - R, Y0), (ZF - R, SILL + .001)]))
    doors = unary_union([sbox(c - DW, DY0, c + DW, DY1) for c in DC]); wy0, wy1 = 1.97, 3.03; win = []
    for a, b in zip(DC, DC[1:]): mid = (a + b) / 2; win += [rr(mid - 1.50, wy0, mid - .03, wy1, .07), rr(mid + .03, wy0, mid + 1.50, wy1, .07)]
    win.append(rr(-HB + .42, wy0, DC[0] - DW - .28, wy1, .07))
    if not cab: win.append(rr(DC[3] + DW + .28, wy0, HB - .42, wy1, .07))
    q = None
    if cab: d = lambda y: float(zf(y)) - R - .13; win.append(rr(8.57, 1.97, 9.03, 3.0, .06)); q = Polygon([(9.30, 1.99), (d(1.99), 1.99), (d(3.08), 3.08), (9.30, 3.08)]).buffer(-.06).buffer(.06, 6); win.append(q)       # 승무원 문 창 · 앞 유리에서 이어지는 옆 창
    return g, doors, unary_union(win)
def body(kind):
    cab = kind == 'tc'; m = Mesh(); mats(m); gl = Mesh(); gl.mat_('glass', '#1f313b', .1, .06, double=True); g, doors, win = sidewall(cab); PZ = 8.22 if cab else HB - .06
    for s in (-1, 1):
        O = lambda z, y, s=s: (s * W, y, z); I_ = lambda z, y, s=s: (s * IN, y, z); GL = lambda z, y, s=s: (s * (W - .008), y, z)
        bands(m, g.difference(doors).difference(win), O, (s, 0, 0)); reveal(m, 'gask', win, O, I_); reveal(m, 'gask', doors, O, I_); face(gl, 'glass', win, GL, (s, 0, 0))
        inn = sbox(-HB + .06, FL, PZ, 3.30).difference(doors).difference(win); face(m, 'inw', inn, I_, (-s, 0, 0))
        if cab: face(m, 'dark', sbox(PZ, FL, 9.75, 3.45).difference(win).intersection(g), I_, (-s, 0, 0)); m.quad('gask', *[(s * (W + .002), y, z) for y, z in ((1.0, 8.43), (1.0, 8.45), (3.25, 8.45), (3.25, 8.43))]); m.quad('gask', *[(s * (W + .002), y, z) for y, z in ((1.0, 9.15), (1.0, 9.17), (3.25, 9.17), (3.25, 9.15))]); m.quad('gask', *[(s * (W + .002), y, z) for y, z in ((3.25, 8.43), (3.27, 8.43), (3.27, 9.17), (3.25, 9.17))]); [m.cyl('steel', (s * (W + .045), 1.25, z), (s * (W + .045), 2.75, z), .014, 6) for z in (8.33, 9.24)]      # 승무원 문 둘레 · 손잡이
        for c in DC: m.box('steel', (s * (W + .012), DY0 - .03, c), (.05, .03, 1.34)); m.box('gask', (s * (W + .006), DY1 + .05, c), (.014, .03, 1.5))      # 문턱 · 빗물받이
        t = np.linspace(0, np.pi / 2, 7); arc = [(s * (W - RC + RC * np.cos(a)), YT - RC + RC * np.sin(a)) for a in t]; nr = [(s * np.cos(a), np.sin(a)) for a in t]      # 지붕 모서리
        for (p, q), (np_, nq) in zip(zip(arc, arc[1:]), zip(nr, nr[1:])):
            za, zb = ((float(zf(y)) - R) if cab else HB for y in (p[1], q[1])); v = [(*p, -HB), (*p, za), (*q, zb), (*q, -HB)]; n = [(*np_, 0), (*np_, 0), (*nq, 0), (*nq, 0)]; k = (0, 1, 2, 0, 2, 3) if s < 0 else (2, 1, 0, 3, 2, 0); k = k if np.cross(np.subtract(v[k[1]], v[k[0]]), np.subtract(v[k[2]], v[k[0]])) @ np.array(n[0]) + 1e-9 > 0 else k[::-1]; m.tri('white', [v[i] for i in k], [n[i] for i in k])
    zr = float(zf(YT)) - R if cab else HB; m.quad('roof', (-W + RC, YT, zr), (W - RC, YT, zr), (W - RC, YT, -HB), (-W + RC, YT, -HB)); m.quad('under', (-W, SILL, -HB), (W, SILL, -HB), (W, SILL, ZF - .3 if cab else HB), (-W, SILL, ZF - .3 if cab else HB))
    # 차 끝: 통로문 구멍과 주름막
    for e in ((-1,) if cab else (-1, 1)):
        hole = rr(-.45, FL, .45, 3.07, .06); prof = sbox(-W, SILL, W, YT - RC).union(rr(-W, SILL + 1, W, YT, RC)); E_ = lambda x, y, e=e: (x, y, e * HB); EI = lambda x, y, e=e: (x, y, e * (HB - .07)); face(m, 'white', prof.difference(hole), E_, (0, 0, e)); face(m, 'inw', sbox(-IN, FL, IN, 3.30).difference(hole), EI, (0, 0, -e)); reveal(m, 'gask', hole, E_, EI)
        for i in range(5): z = e * (HB + .025 + i * .05); m.box('gask', (0, 3.17, z), (1.24, .12, .026)); m.box('gask', (0, 1.02, z), (1.24, .12, .026)); [m.box('gask', (x * .57, 2.1, z), (.10, 2.1, .026)) for x in (-1, 1)]
        m.box('gask', (0, 3.14, e * (HB + .125)), (1.16, .05, .25)); [m.box('gask', (x * .53, 2.1, e * (HB + .125)), (.03, 2.1, .25)) for x in (-1, 1)]; m.box('steel', (0, FL - .012, e * (HB + .125)), (.96, .02, .25)); m.box('under', (0, .74, e * (HB + .08)), (.30, .26, .34)); m.box('under', (0, .74, e * (HB - .7)), (.22, .22, 1.3))
    if cab:
        k0 = {k: len(m.m[k][0]) for k in ('white', 'green', 'black')}; nose(m, gl)
        for k, a in k0.items(): [m.tri('dark', np.asarray(v).reshape(-1, 3, 3)[:, ::-1].reshape(-1, 3)) for v in m.m[k][0][a:]]      # 운전실 안에서 보이는 앞머리의 뒷면
        cabin(m, PZ)
    saloon(m, PZ, cab); under(m, kind); roof(m, kind); m.save(f'{OUT}/emu_{kind}.glb'); gl.save(f'{OUT}/emu_{kind}_glass.glb')
def nose(m, gl):
    top = lambda d: YT - d                             # 앞판: 둘레를 R 로 둥글린 뒤 안쪽 평면
    ys = sorted({Y0, SILL, G0, G1, B0, B1, YT - RC}); an = np.linspace(0, np.pi / 2, 7)[1:]
    side = [(W, y, 1., 0.) for y in ys]; out = side + [(W - RC + RC * np.cos(a), YT - RC + RC * np.sin(a), np.cos(a), np.sin(a)) for a in an]; out += [(-x, y, -nx, ny) for x, y, nx, ny in out[::-1]]
    rings = []
    for f in np.linspace(0, np.pi / 2, 6): d = R * (1 - np.cos(f)); rings.append([(np.array([x - nx * d, y - ny * d, float(zf(y - ny * d)) - R + R * np.sin(f)]), np.array([nx * np.cos(f), ny * np.cos(f) + (np.sin(f) * .316 if y > KY + .01 else 0), np.sin(f) * (.949 if y > KY + .01 else 1)])) for x, y, nx, ny in out])
    col = lambda y: next(c for a, b, c in BANDS if a <= y <= b)
    for A, B in zip(rings, rings[1:]):
        for j in range(len(out) - 1):
            mt = col((out[j][1] + out[j + 1][1]) / 2); q = [A[j], A[j + 1], B[j + 1], B[j]]; k = (0, 1, 2, 0, 2, 3); c = np.cross(q[1][0] - q[0][0], q[2][0] - q[0][0]); c = c if np.linalg.norm(c) > 1e-9 else np.cross(q[2][0] - q[0][0], q[3][0] - q[0][0]); k = k if c @ (q[0][1] + q[2][1]) > 0 else k[::-1]; m.tri(mt, [q[i][0] for i in k], [q[i][1] for i in k])
    cap = Polygon([(p[0][0], p[0][1]) for p in rings[-1]]).buffer(0); F = lambda d=0.: (lambda x, y: (x, y, float(zf(y)) + d)); n = (0, .1, 1); low, up = sbox(-9, -9, 9, KY), sbox(-9, KY, 9, 9)
    ws = rr(fx(1304), fy(461), fx(1825), fy(241), .13); skirt = rr(fx(1326), Y0 - .4, fx(1803), fy(636), .15).intersection(sbox(-9, Y0, 9, 9)); disp = [rr(fx(a), fy(199), fx(b), fy(127), .03) for a, b in ((1345, 1489), (1639, 1783))]; hl = Point(0, fy(162)).buffer(36 * 3.12 / 569, 12); sq = [rr(fx(a), fy(588), fx(b), fy(520), .03) for a, b in ((1383, 1451), (1677, 1745))]; tl = [sbox(fx(a), fy(585), fx(b), fy(524)) for a, b in ((1342, 1361), (1768, 1787))]
    cut = unary_union([ws, skirt, hl, *disp, *sq, *tl]); c_ = cap.difference(cut)
    for z in (low, up): bands(m, c_.intersection(z), F(), n)
    reveal(m, 'gask', ws, F(), F(-.05)); face(gl, 'glass', ws, F(-.012), n); m.mat_('disp', '#3d3d3d', 0, .2); m.mat_('lens', '#ffffff', 0, .12); m.mat_('red', '#ff0000', 0, .25); m.mat_('frame', '#212121', 0, .7); m.mat_('rib', '#473f3f', 0, .8); m.mat_('rib2', '#3b3434', 0, .8); m.mat_('coup', '#3e3535', .3, .6); m.mat_('cone', '#544747', .4, .5); m.mat_('hole', '#171313', 0, .9)
    for d in disp: face(m, 'disp', d, F(-.015), n); reveal(m, 'gask', d, F(), F(-.015))
    Hd, Tl = Mesh(), Mesh(); Hd.mat_('on', '#fffbe8', 0, .4, glow=6.); Tl.mat_('on', '#ff1408', 0, .4, glow=4.)
    for d in (hl, *sq): face(m, 'lens', d, F(-.02), n); reveal(m, 'steel', d, F(.006), F(-.02)); face(Hd, 'on', d.buffer(-.012), F(-.012), n)
    for d in tl: face(m, 'red', d, F(-.008), n); reveal(m, 'gask', d, F(), F(-.008)); face(Tl, 'on', d.buffer(-.006), F(-.002), n)
    ring = hl.buffer(.012).difference(hl); face(m, 'gask', ring, F(.003), n); Hd.save(f'{OUT}/emu_head.glb'); Tl.save(f'{OUT}/emu_tail.glb')
    # 앞치마의 검은 자리: 10 cm 들어간 판 · 고무 완충 둘 · 밀착 연결기
    face(m, 'frame', skirt, F(-.10), n); reveal(m, 'frame', skirt, F(), F(-.10))
    for a, b in ((1351, 1442), (1679, 1770)):
        x0, x1 = fx(a), fx(b); y0, y1 = fy(722), fy(661); k = 7; m.rbox('rib2', ((x0 + x1) / 2, (y0 + y1) / 2, ZF - .05), (x1 - x0, y1 - y0, .10), .03)
        for i in range(0, k, 2): m.rbox('rib', (x0 + (i + .5) * (x1 - x0) / k, (y0 + y1) / 2, ZF - .02), ((x1 - x0) / k, y1 - y0 - .02, .10), .02)
    y0, y1 = fy(729), fy(654); yc = (y0 + y1) / 2; zc = ZF + .16; m.rbox('coup', (0, yc, zc - .16), (fx(1638) - fx(1491), y1 - y0, .32), .03); m.box('under', (0, yc, ZF - .5), (.24, .24, 1.0)); r = .147
    x = fx(1528); b_ = [(x + a * r, yc + b * r, zc) for a, b in ((1, 0), (0, 1), (-1, 0), (0, -1))]; t_ = [(x + a * r * .35, yc + b * r * .35, zc + .16) for a, b in ((1, 0), (0, 1), (-1, 0), (0, -1))]
    for i in range(4): m.quad('cone', b_[i], b_[(i + 1) % 4], t_[(i + 1) % 4], t_[i])
    m.quad('cone', *t_); x = fx(1601); m.quad('hole', *[(x + a * r, yc + b * r, zc + .003) for a, b in ((1, 0), (0, 1), (-1, 0), (0, -1))])
    for s in (-1, 1): m.cyl('gask', (s * .16, 1.93, float(zf(1.93)) + .02), (s * .72, 2.42, float(zf(2.42)) + .025), .010, 5); m.box('gask', (s * .95, 2.52, float(zf(2.52)) + .022), (.62, .022, .012), '', np.array([[np.cos(.42 * s), -np.sin(.42 * s), 0], [np.sin(.42 * s), np.cos(.42 * s), 0], [0, 0, 1]]))      # 와이퍼
def cabin(m, PZ):
    m.quad('floor', (-IN, FL, 10.3), (IN, FL, 10.3), (IN, FL, PZ), (-IN, FL, PZ)); m.quad('dark', (-IN, 3.45, PZ), (IN, 3.45, PZ), (IN, 3.45, 10.0), (-IN, 3.45, 10.0)); door = sbox(-.36, FL, .36, 3.0)
    for z, n, mt in ((PZ, -1, 'inw'), (PZ + .05, 1, 'dark')): face(m, mt, sbox(-IN, FL, IN, 3.45), lambda x, y, z=z: (x, y, z), (0, 0, n))
    face(m, 'steel', door.difference(door.buffer(-.03)), lambda x, y: (x, y, PZ - .004), (0, 0, -1)); face(m, 'black', rr(-.24, 2.0, .24, 2.8, .05), lambda x, y: (x, y, PZ - .005), (0, 0, -1))
    m.rbox('dark', (0, 1.55, 10.08), (2.7, .80, .62), .06); m.rbox('under', (0, 2.0, 10.02), (2.5, .07, .5), .03); m.mat_('scr', '#24485c', 0, .3, glow=.5); [m.box('scr', (x, 2.09, 10.02), (.30, .16, .03)) for x in (.25, .62, .99)]; m.cyl('steel', (.62, 2.03, 9.86), (.62, 2.17, 9.80), .018, 8); m.rbox('gask', (.62, 2.18, 9.80), (.16, .04, .04), .015); m.rbox('gask', (.62, 1.62, 9.12), (.48, .10, .46), .04); m.rbox('gask', (.62, 2.0, 8.90), (.46, .66, .09), .04); m.cyl('under', (.62, FL, 9.12), (.62, 1.57, 9.12), .05, 8)
def saloon(m, PZ, cab):
    A, B = -HB + .07, PZ; m.quad('floor', (-W, FL, B), (W, FL, B), (W, FL, A), (-W, FL, A))
    pr = [(IN, 3.30), (1.22, 3.42), (.50, 3.44)]
    for s in (-1, 1):
        for (x0, y0), (x1, y1) in zip(pr, pr[1:]): q = [(s * x0, y0, A), (s * x0, y0, B), (s * x1, y1, B), (s * x1, y1, A)]; m.quad('ceil', *q[::1 if np.cross(np.subtract(q[1], q[0]), np.subtract(q[2], q[0]))[1] < 0 else -1])
        m.rbox('lamp', (s * .68, 3.425, (A + B) / 2), (.20, .035, B - A - .5), .015); m.box('steel', (s * 1.02, 3.05, (A + B) / 2), (.028, .028, B - A - .5))       # 등 두 줄 · 손잡이 봉
        segs = [(a + DW + .22, b - DW - .22) for a, b in zip(DC, DC[1:])] + [(A + .1, DC[0] - DW - .22)] + ([] if cab else [(DC[3] + DW + .22, B - .1)])
        for a, b in segs:                              # 긴 의자 · 끝 가림판 · 봉
            c, L = (a + b) / 2, b - a; m.rbox('seat', (s * 1.21, 1.56, c), (.46, .12, L - .06), .04); m.rbox('seat', (s * 1.395, 1.86, c), (.085, .48, L - .06), .035); m.box('conc', (s * 1.33, 1.33, c), (.20, .34, L - .1))
            for z in (a, b): m.rbox('conc', (s * 1.21, 1.85, z), (.44, .86, .035), .015); m.cyl('steel', (s * .99, FL, z), (s * .99, 3.42, z), .016, 6)
            for z in np.arange(a + .25, b - .1, .36): m.box('conc', (s * 1.02, 2.94, z), (.012, .20, .025)); m.box('conc', (s * 1.02, 2.80, z), (.02, .02, .11)); m.box('conc', (s * 1.02, 2.72, z), (.02, .02, .11)); [m.box('conc', (s * 1.02, 2.76, z + e * .05), (.02, .10, .015)) for e in (-1, 1)]
            m.cyl('steel', (s * 1.10, 3.08, a), (s * 1.10, 3.08, b), .012, 6)
        for c in DC: m.box('conc', (s * (IN - .05), 3.16, c), (.10, .24, 1.5)); m.quad('disp_', *[(s * (IN - .102), y, z) for y, z in ((3.09, c - .4), (3.09, c + .4), (3.23, c + .4), (3.23, c - .4))]) if m.mat_('disp_', '#101418', 0, .3, double=True) else 0      # 문 위 안내 화면
    m.quad('ceil', (-.5, 3.44, A), (.5, 3.44, A), (.5, 3.44, B), (-.5, 3.44, B)); [m.quad('inw', *[(x, y, z) for x, y in ((-IN, 3.28), (IN, 3.28), (IN, 3.46), (-IN, 3.46))][::d]) for z, d in ((A, 1), (B - .001, -1))]; [m.box('conc', (0, 3.435, z), (.42, .02, 1.3)) for z in np.linspace(A + 1.5, B - 1.5, 5)]
def under(m, kind):
    for z0 in (-6.9, 6.9):                             # 대차: 축거 2.1 · 바퀴 0.86
        for s in (-1, 1):
            m.rbox('under', (s * 1.02, .62, z0), (.17, .20, 2.7), .05); m.rbox('under', (s * 1.02, .52, z0), (.19, .20, .9), .05); m.cyl('gask', (s * 1.0, .70, z0), (s * 1.0, .95, z0), .25, 14)
            for z in (-1.05, 1.05): c = np.array([s * .7175, .43, z0 + z]); m.cyl('wheel', c - [s * .0, 0, 0], c + [s * .125, 0, 0], .43, 28); m.cyl('wheel', c - [s * .035, 0, 0], c, .458, 28); m.rbox('under', (s * 1.03, .45, z0 + z), (.20, .28, .34), .05)
        m.box('under', (0, .66, z0), (1.9, .22, .5)); [m.cyl('wheel', (-.72, .43, z0 + z), (.72, .43, z0 + z), .075, 10) for z in (-1.05, 1.05)]
        if kind == 'm': [m.cyl('under', (-.42, .46, z0 + z), (.30, .46, z0 + z), .26, 14) for z in (-.62, .62)]
    eq = {'tc': [(-3.9, 1.6, 1.0, -1), (-1.6, 1.8, .9, -1), (.9, 2.2, 1.0, -1), (-3.2, 2.4, .9, 1), (0, 1.5, 1.0, 1), (2.6, 2.0, .8, 1)], 'm': [(-2.6, 3.6, 1.1, -1), (1.8, 3.2, 1.1, -1), (-3.2, 2.2, 1.0, 1), (0, 2.8, 1.1, 1), (3.2, 2.0, .9, 1)], 't': [(-2.8, 2.0, .9, -1), (2.0, 1.6, .9, -1), (-.4, 2.6, 1.0, 1), (3.2, 1.2, .8, 1)]}[kind]
    for z, L, w, s in eq: m.rbox('conc', (s * (1.44 - w / 2), .64, z), (w, .58, L), .03); [m.box('under', (s * 1.443, .64, z + (k - .5) * L * .25 - L * .375 + L * .125), (.01, .44, L * .22)) for k in range(1, 5)]
    for s in (-1, 1): m.box('under', (s * 1.5, .92, 0), (.10, .08, 2 * HB - .3))
def roof(m, kind):
    hw = 1.88 / 2; h = 44 * (YT - Y0) / 632
    for c in (-4.6, 4.6):                              # 냉방기: 정면 그림의 폭 1.88 · 높이 0.23
        m.rbox('white', (0, YT + h / 2 - .02, c), (2 * hw, h + .04, 3.9), .07); m.mat_('gril', '#54595b', .3, .7)
        for z in (-1.1, 1.1): m.cyl('gril', (0, YT + h - .01, c + z), (0, YT + h + .012, c + z), .42, 24); m.cyl('under', (0, YT + h, c + z), (0, YT + h + .02, c + z), .12, 12)
        for s in (-1, 1): [m.box('gril', (s * (hw + .002), YT + h / 2, c + z), (.008, h * .55, .5)) for z in (-1.3, -.65, 0, .65, 1.3)]
    if kind == 'm': m.box('conc', (0, YT + .06, 0), (1.5, .12, 2.6)); [m.cyl('gask', (x, YT + .1, z), (x, YT + .26, z), .05, 8) for x in (-.55, .55) for z in (-.5, .5)]
    for s in (-1, 1): m.box('conc', (s * 1.2, YT + .012, 0), (.28, .02, 18.4))
def doors():                                           # 왼쪽 l · 오른쪽 r × 앞으로 열림 f · 뒤로 열림 b — 넷씩 한 묶음 (z 로 0 ~ ±0.62 밀면 열림)
    for sn, s in (('l', 1), ('r', -1)):
        for dn, d in (('f', 1), ('b', -1)):
            m, gl = Mesh(), Mesh(); mats(m); gl.mat_('glass', '#1f313b', .1, .06, double=True)
            for c in DC:
                a, b = sorted((c, c + d * DW)); leaf = sbox(a, DY0, b, DY1); w = rr(a + .11, 1.93, b - .11, 2.93, .07); O = lambda z, y: (s * 1.515, y, z); I_ = lambda z, y: (s * 1.475, y, z)
                bands(m, leaf.difference(w), O, (s, 0, 0)); face(m, 'inw', leaf.difference(w), I_, (-s, 0, 0)); reveal(m, 'gask', w, O, I_); reveal(m, 'gask', leaf, O, I_); face(gl, 'glass', w, lambda z, y: (s * 1.505, y, z), (s, 0, 0)); m.box('gask', (s * 1.497, (DY0 + DY1) / 2, c + d * .012), (.05, DY1 - DY0, .024))
            m.save(f'{OUT}/emu_door_{sn}{dn}.glb'); gl.save(f'{OUT}/emu_door_{sn}{dn}_glass.glb')
def panto():                                           # 외팔 집전기 (M 차 지붕 가운데) · 올림: 전차선 5.2 m · 내림
    for nme, top in (('up', 5.20), ('down', 4.36)):
        m = Mesh(); m.mat_('pt', '#8f2f2a', .2, .6); m.mat_('bar', '#3a3b3d', .3, .6); m.mat_('steel', '#c3c8ca', .85, .35); b = YT + .28; [m.box('pt', (x, b, 0), (.05, .05, 1.3)) for x in (-.55, .55)]; [m.box('pt', (0, b, z), (1.15, .05, .05)) for z in (-.5, .5)]
        A = np.array([0, b + .05, -.5]); H_ = top - .08 - A[1]; L1, L2 = 1.15, 1.25; D = np.array([0, H_, .30]); d = np.linalg.norm(D[1:]); q = np.arctan2(D[1], D[2]) + np.arccos(np.clip((L1 ** 2 + d ** 2 - L2 ** 2) / (2 * L1 * d), -1, 1)); K = A + np.array([0, np.sin(q) * L1, np.cos(q) * L1]); 
        if K[1] < b + .05: K[1] = b + .08
        T = A + D; m.cyl('pt', A, K, .045, 10); [m.cyl('pt', K + [x * .06, 0, 0], T + [x * .42, 0, 0], .02, 8) for x in (-1, 1)]; m.cyl('pt', K + [0, -.02, .02], A + [0, 0, .42], .014, 6)
        for z in (-.18, .18): m.box('bar', T + [0, .05, z], (1.1, .05, .06)); [m.cyl('bar', T + [x * .55, .06, z], T + [x * .87, -.14, z], .02, 6) for x in (-1, 1)]; m.box('steel', T + [0, .078, z], (1.0, .006, .05))
        m.cyl('pt', T + [-.5, 0, 0], T + [.5, 0, 0], .02, 8); m.save(f'{OUT}/emu_panto_{nme}.glb')
def track():                                           # 보기용 곧은 선로 25 m
    m = Mesh(); m.mat_('bal', '#8b867e', 0, 1.); m.mat_('tie', '#b1aca1', 0, .9); m.mat_('rail', '#a9adb0', .9, .3); m.mat_('web', '#5b4030', .1, .85); b = [(2.9, -.8), (1.7, -.24), (-1.7, -.24), (-2.9, -.8)]
    for (x0, y0), (x1, y1) in zip(b, b[1:]): m.quad('bal', (x0, y0, 12.5), (x0, y0, -12.5), (x1, y1, -12.5), (x1, y1, 12.5))
    for i in range(40): m.box('tie', (0, -.21, -12.5 + .3125 + i * .625), (2.4, .13, .26), 'b')
    for s in (-.7525, .7525): m.box('rail', (s, -.02, 0), (.07, .04, 25)); m.box('web', (s, -.09, 0), (.02, .11, 25)); m.box('web', (s, -.145, 0), (.13, .02, 25))
    m.save(f'{OUT}/demo_track.glb')
if __name__ == '__main__':
    track()
    [body(k) for k in ('tc', 'm', 't')]; doors(); panto()
    print('녹 %.2f~%.2f 검 %.2f~%.2f 꺾임 %.2f 지붕 앞끝 z %.2f' % (G0, G1, B0, B1, KY, zf(YT)))
