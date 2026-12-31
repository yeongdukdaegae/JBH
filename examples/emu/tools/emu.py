#!/usr/bin/env python3
"""대형 중전철 4 도어 전동차  (python3 tools/emu.py → models/*.glb)
단위 m · 원점 = 레일 윗면 · 차 가운데 · 위 +Y · 운전실 쪽 +Z · 왼쪽 +X
도면에서 읽은 비율: 정면 그림의 차체 폭 569 px = 3.12 m · 높이 632 px = 0.45 ~ 3.80 m"""
import os, sys, numpy as np, shapely, shapely.affinity
from shapely.geometry import Polygon, box as sbox, Point
from shapely.ops import unary_union
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from glb import Mesh; import skin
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
WW = 1.0                                               # 문 사이 통창의 반폭 (분당선 전동차 사진: 문 사이 벽의 약 55 %)
R = .11; RC = .12                                      # 앞 모서리 · 지붕 모서리 반지름
WHITE, GREEN, BLACK = '#f1f3f2', '#08ed06', '#08090a'      # 도면의 색 (실제 겉칠은 skin.py 의 그림)
def rr(x0, y0, x1, y1, r): return sbox(x0 + r, y0 + r, x1 - r, y1 - r).buffer(r, 6) if r else sbox(x0, y0, x1, y1)
SK = os.path.join(OUT, '..', 'images', 'skin_g.jpg'); TX = lambda n: os.path.join(OUT, '..', 'images', n + '.jpg')
GR = dict(box1=('#a9aeb0', 1.3), box2=('#8b9093', 1.1), cast=('#5d5c5a', .9), under=('#3c3e41', 1.6), acw=('#dfe1dd', 2.6), gril=('#666b6d', .8), wheel=('#6a625c', .9), rub=('#26282a', .8))      # 밑 기기: 쇳가루 · 녹 먼지
def mats(m):
    paints(m)
    for k, (c, s) in GR.items(): _, me, ro, _, d, al = m.mat.get(k) or ('', .1, .7, None, False, None); m.mat_(k, c, me, ro, tex=TX('grime'), double=d, scale=s)
    for k, t, c, s in (('floor', 'floor', '#8f959b', 1.), ('seat', 'fabric', '#33865a', .5), ('seat2', 'fabric', '#b25a78', .5), ('inw', 'panel', '#e9ebe7', 2.4), ('ceil', 'panel', '#f3f4f0', 2.4)): _, me, ro, _, d, al = m.mat[k]; g = m.ext[k][2]; m.mat_(k, c, me, ro, tex=TX(t), double=d, glow=g, scale=s)
def paints(m):
    m.mat_('white', WHITE, 0, .38, double=True); m.mat_('green', GREEN, 0, .42, double=True); m.mat_('black', BLACK, 0, .16, double=True); m.mat_('roof', '#b9bdbd', 0, .75, double=True); m.mat_('under', '#2b2d30', .2, .8); m.mat_('dark', '#3d3d3d', 0, .5)
    m.mat_('alum', '#c4c8ca', .45, .38, double=True); m.mat_('amber', '#e0851c', 0, .4, glow=.5); m.mat_('rlamp', '#a01812', 0, .3); m.mat_('glamp', '#1c7a3c', 0, .3); m.mat_('box1', '#8d9294', .15, .6); m.mat_('box2', '#74797c', .15, .65); m.mat_('yel', '#d8b21c', 0, .6); m.mat_('rub', '#1a1b1c', 0, .9); m.mat_('cast', '#4a4a49', .35, .6); m.mat_('gask', '#141516', 0, .85, double=True); m.mat_('inw', '#e4e6e3', 0, .55, double=True, glow=.30); m.mat_('ceil', '#f0f1ee', 0, .6, double=True, glow=.36); m.mat_('floor', '#7f858a', 0, .7, glow=.16); m.mat_('steel', '#c3c8ca', .85, .32); m.mat_('seat', '#2f7d4a', 0, .9, glow=.14); m.mat_('seat2', '#a8506e', 0, .9, glow=.16); m.mat_('red', '#c4201c', 0, .4, glow=.22); m.mat_('lamp', '#fffdf4', 0, .5, glow=1.6); m.mat_('wheel', '#5a5450', .7, .5); m.mat_('conc', '#8b8f91', .1, .7, glow=.12)
def face(m, mat, g, f, n):
    """평면 다각형 g → f(u, v) 로 옮겨 붙임 · n = 바깥 방향"""
    for p in getattr(g, 'geoms', [g]):
        if p.geom_type != 'Polygon' or p.area < 1e-5: continue
        t = np.array([np.array(q.exterior.coords)[:3] for q in shapely.constrained_delaunay_triangles(p).geoms]).reshape(-1, 2); v = np.array([f(a, b) for a, b in t]).reshape(-1, 3, 3)
        bad = np.einsum('ij,j->i', np.cross(v[:, 1] - v[:, 0], v[:, 2] - v[:, 0]), np.array(n, float)) < 0; v[bad] = v[bad][:, ::-1]; m.tri(mat, v.reshape(-1, 3))
def ext(m, mat, g, x0, x1):                            # 옆모습 (z, y) 을 x0 ~ x1 두께로
    face(m, mat, g, lambda z, y: (x0, y, z), (np.sign(x0 - x1), 0, 0)); face(m, mat, g, lambda z, y: (x1, y, z), (np.sign(x1 - x0), 0, 0)); reveal(m, mat, g, lambda z, y: (x0, y, z), lambda z, y: (x1, y, z))
def hose(m, mat, pts, r, n=10, k=7):                   # 조절점을 따라 휘는 호스 (베지에)
    p = np.array(pts, float); q = []
    for t in np.linspace(0, 1, n + 1):
        c = p
        while len(c) > 1: c = c[:-1] * (1 - t) + c[1:] * t
        q.append(c[0])
    for a, b in zip(q, q[1:]): m.cyl(mat, a, b, r, k, cap=False)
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
    for a, b in zip(DC, DC[1:]): mid = (a + b) / 2; win.append(rr(mid - WW, wy0, mid + WW, wy1, .10))
    win.append(rr(-HB + .42, wy0, -HB + 1.04, wy1, .10))
    if not cab: win.append(rr(HB - 1.04, wy0, HB - .42, wy1, .10))
    q = None
    if cab: d = lambda y: float(zf(y)) - R - .13; win.append(rr(8.57, 1.97, 9.03, 3.0, .06)); q = Polygon([(9.30, 1.99), (d(1.99), 1.99), (d(3.08), 3.08), (9.30, 3.08)]).buffer(-.06).buffer(.06, 6); win.append(q)       # 승무원 문 창 · 앞 유리에서 이어지는 옆 창
    return g, doors, unary_union(win)
def body(kind):
    cab = kind == 'tc'; m = Mesh(); mats(m); gl = Mesh(); gl.mat_('glass', '#1f313b', .1, .06, double=True); g, doors, win = sidewall(cab); PZ = 8.22 if cab else HB - .06
    for s in (-1, 1):
        O = lambda z, y, s=s: (s * W, y, z); I_ = lambda z, y, s=s: (s * IN, y, z); GL = lambda z, y, s=s: (s * (W - .008), y, z)
        bands(m, g.difference(doors).difference(win), O, (s, 0, 0)); reveal(m, 'gask', win, O, I_); reveal(m, 'gask', doors, O, I_); face(gl, 'glass', win, GL, (s, 0, 0))
        fr = [w for w in win.geoms if w.bounds[2] < 8.3 or not cab]; face(m, 'alum', unary_union([w.buffer(.034).difference(w) for w in fr]), lambda z, y, s=s: (s * (W + .005), y, z), (s, 0, 0)); reveal(m, 'alum', unary_union([w.buffer(.034) for w in fr]), lambda z, y, s=s: (s * (W + .005), y, z), O)      # 창 둘레 알루미늄 테
        for c in DC:                                   # 문 둘레: 스테인리스 기둥 · 물받이
            for e in (-1, 1): m.box('alum', (s * (W + .008), (DY0 + DY1) / 2, c + e * (DW + .022)), (.028, DY1 - DY0 + .05, .044))
        z1 = ZF - 1.9 if cab else HB - .04
        for y in (1.02, 1.14): 
            for a, b in zip([-HB + .04] + [c + DW + .05 for c in DC], [c - DW - .05 for c in DC] + [z1]): m.box('alum', (s * (W + .002), y, (a + b) / 2), (.010, .012, b - a))      # 옆판 아래의 가로 줄
        m.box('alum', (s * (W + .004), YT - RC - .02, (-HB + (float(zf(YT)) - .15 if cab else HB)) / 2), (.03, .03, HB + (float(zf(YT)) - .15 if cab else HB)))      # 지붕 물받이
        m.box('gask', (s * (W + .006), 3.42, -.95), (.014, .17, .62));  m.box('gask', (s * (W + .008), 3.42, 1.10), (.02, .24, .07)); [m.box(k, (s * (W + .016), y, 1.10), (.02, .045, .045)) for k, y in (('rlamp', 3.50), ('amber', 3.42), ('glamp', 3.34))]      # 옆 행선 표시기 · 차측등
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
        m.box('gask', (0, 3.14, e * (HB + .125)), (1.16, .05, .25)); [m.box('gask', (x * .53, 2.1, e * (HB + .125)), (.03, 2.1, .25)) for x in (-1, 1)]; m.box('steel', (0, FL - .012, e * (HB + .125)), (.96, .02, .25)); m.cyl('cast', (0, .80, e * (HB - 1.2)), (0, .80, e * (HB + .25)), .075, 12); m.cyl('cast', (0, .80, e * (HB + .19)), (0, .80, e * (HB + .25)), .15, 16); [m.cyl('alum', (.12 * np.cos(q), .80 + .12 * np.sin(q), e * (HB + .175)), (.12 * np.cos(q), .80 + .12 * np.sin(q), e * (HB + .19)), .014, 6) for q in np.arange(6) * np.pi / 3]; m.rbox('cast', (0, .80, e * (HB - .35)), (.42, .30, .30), .04)
        for x in (-1.05, -.88, -.71, .71, .88, 1.05): m.box('box2', (x, 1.02, e * (HB + .03)), (.12, .12, .06)); hose(m, 'rub', [(x, .98, e * (HB + .05)), (x, .72, e * (HB + .10)), (x, .56, e * (HB + .17)), (x, .56, e * (HB + .25))], .026, 7, 6)
        m.box('under', (0, .90, e * (HB - .05)), (2.5, .10, .10))
    if cab:
        k0 = {k: len(m.m[k][0]) for k in ('white', 'green', 'black')}; nose(m, gl)
        for k, a in k0.items(): [m.tri('dark', np.asarray(v).reshape(-1, 3, 3)[:, ::-1].reshape(-1, 3)) for v in m.m[k][0][a:]]      # 운전실 안에서 보이는 앞머리의 뒷면
        cabin(m, PZ)
    saloon(m, PZ, cab); ends(m, gl, -HB + .07, PZ, cab); under(m, kind); roof(m, kind); [m.box('roof', (x, YT + .008, (zr - HB) / 2), (.030, .018, zr + HB - .1), 'b') for x in np.arange(-1.26, 1.27, .21)]; skin.skin(m, SK); m.save(f'{OUT}/emu_{kind}.glb'); gl.save(f'{OUT}/emu_{kind}_glass.glb')
DISP = [rr(fx(a), fy(199), fx(b), fy(127), .03) for a, b in ((1345, 1489), (1639, 1783))]      # 앞에서 볼 때 왼쪽 (행선지) · 오른쪽 (편성 번호)
def ledq(m, k, d, tex): x0, y0, x1, y1 = d.bounds; x0 += .05; x1 -= .05; ym, hh = (y0 + y1) / 2, (x1 - x0) / 4; f = lambda x, y: (x, y, float(zf(y)) - .012); m.mat_(k, '#ffffff', 0, .5, tex=tex, glow=1.5); m.quad(k, f(x0, ym - hh), f(x1, ym - hh), f(x1, ym + hh), f(x0, ym + hh), uv=((0, 1), (1, 1), (1, 0), (0, 0)))
def signs(out=None):                                   # 행선지: ds_역 = 옆 둘 · df_역 = 옆 둘과 앞 (tc) · 끝의 x = 급행
    for k in skin.DEST:
        for x in ('', 'x'):
            for t in 'gf':
                m = Mesh(); m.mat_('s', '#ffffff', 0, .5, tex=TX(f'led/{k}{x}_s'), glow=1.5); [pic(m, 's', (s * (W + .0145), 3.42, -.95), (0, 0, -s), .58, .1055) for s in (-1, 1)]
                if t == 'f': ledq(m, 'f', DISP[0], TX(f'led/{k}{x}_f'))
                m.save(f'{out or OUT}/{'ds' if t == 'g' else 'df'}_{k}{x}.glb')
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
    ws = rr(fx(1304), fy(461), fx(1825), fy(241), .13); skirt = rr(fx(1326), Y0 - .4, fx(1803), fy(636), .15).intersection(sbox(-9, Y0, 9, 9)); disp = DISP; hl = Point(0, fy(162)).buffer(36 * 3.12 / 569, 12); sq = [rr(fx(a), fy(588), fx(b), fy(520), .03) for a, b in ((1383, 1451), (1677, 1745))]; tl = [sbox(fx(a), fy(585), fx(b), fy(524)) for a, b in ((1342, 1361), (1768, 1787))]
    cut = unary_union([ws, skirt, hl, *disp, *sq, *tl]); c_ = cap.difference(cut)
    for z in (low, up): bands(m, c_.intersection(z), F(), n)
    reveal(m, 'gask', ws, F(), F(-.05)); face(gl, 'glass', ws, F(-.012), n); m.mat_('disp', '#3d3d3d', 0, .2); m.mat_('lens', '#ffffff', 0, .12); m.mat_('red', '#ff0000', 0, .25); m.mat_('frame', '#212121', 0, .7); m.mat_('rib', '#473f3f', 0, .8); m.mat_('rib2', '#3b3434', 0, .8); m.mat_('coup', '#3e3535', .3, .6); m.mat_('cone', '#544747', .4, .5); m.mat_('hole', '#171313', 0, .9)
    for d in disp: face(m, 'disp', d, F(-.015), n); reveal(m, 'gask', d, F(), F(-.015))      # LED 표시기의 검은 유리 (글자 = signs)
    ledq(m, 'led_no', disp[1], TX('led/no'))
    Hd, Tl = Mesh(), Mesh(); Hd.mat_('on', '#fffbe8', 0, .4, glow=6.); Tl.mat_('on', '#ff1408', 0, .4, glow=4.)
    for d in (hl, *sq):                                # 전조등: 검은 집 안의 둥근 반사경 · 테 · 볼록한 유리
        face(m, 'gask', d, F(-.05), n); reveal(m, 'gask', d, F(.004), F(-.05)); c = d.centroid; r0 = .14 if d is hl else .135; T_ = np.linspace(0, 2 * np.pi, 25)
        P_ = lambda r, k: [(c.x + r * np.cos(a), c.y + r * np.sin(a), float(zf(c.y + r * np.sin(a))) + k) for a in T_]; prof = [(r0 + .018, -.01), (r0, .004), (r0 - .012, -.004), (r0 * .72, -.030), (r0 * .30, -.044)]
        for (ra, ka), (rb, kb) in zip(prof, prof[1:]): A_, B_ = P_(ra, ka), P_(rb, kb); [m.quad('steel', A_[i], A_[i + 1], B_[i + 1], B_[i]) for i in range(24)]
        face(m, 'lens', Point(c).buffer(r0 * .34, 8), F(-.042), n); face(Hd, 'on', Point(c).buffer(r0 * .80, 10), F(-.020), n)
        if d is not hl: [m.cyl('alum', (c.x + a * .155, c.y + b * .155, float(zf(c.y)) - .05), (c.x + a * .155, c.y + b * .155, float(zf(c.y)) - .038), .009, 6) for a in (-1, 1) for b in (-1, 1)]
    for d in tl: face(m, 'red', d, F(-.008), n); reveal(m, 'gask', d, F(), F(-.008)); face(Tl, 'on', d.buffer(-.006), F(-.002), n)
    ring = hl.buffer(.012).difference(hl); face(m, 'gask', ring, F(.003), n); Hd.save(f'{OUT}/emu_head.glb'); Tl.save(f'{OUT}/emu_tail.glb')
    # 앞치마의 검은 자리: 10 cm 들어간 판 · 고무 완충 둘 · 밀착 연결기
    face(m, 'frame', skirt, F(-.10), n); reveal(m, 'frame', skirt, F(), F(-.10))
    front(m)
    for s in (-1, 1): m.cyl('gask', (s * .16, 1.93, float(zf(1.93)) + .02), (s * .72, 2.42, float(zf(2.42)) + .025), .010, 5); m.box('gask', (s * .95, 2.52, float(zf(2.52)) + .022), (.62, .022, .012), '', np.array([[np.cos(.42 * s), -np.sin(.42 * s), 0], [np.sin(.42 * s), np.cos(.42 * s), 0], [0, 0, 1]]))      # 와이퍼
def front(m):                                          # 앞 아래: 가로 골 완충판 · 밀착 연결기 · 공기 호스 · 배장기 (코레일 351000 호대 사진)
    for a, b in ((1351, 1442), (1679, 1770)):          # 충돌 때 서로 물리는 골 판 (자리와 폭은 도면)
        x0, x1 = fx(a), fx(b); xm = (x0 + x1) / 2; m.rbox('rib2', (xm, .80, ZF - .07), (x1 - x0, .33, .14), .04); [m.rbox('rib', (xm, .80 + (i - 1.5) * .076, ZF + .015), (x1 - x0 - .02, .046, .09), .018) for i in range(4)]
    y = .80; z = ZF + .20                               # 연결면: 앞판에서 20 cm 앞
    m.cyl('cast', (0, y, ZF - .9), (0, y, z - .30), .085, 14); m.cyl('cast', (0, y, z - .32), (0, y, z - .24), .13, 16); g = rr(-.205, y - .175, .205, y + .175, .045); so = sbox(.035, y - .10, .165, y + .10); f0, f1 = (lambda x, q: (x, q, z)), (lambda x, q: (x, q, z - .27))
    face(m, 'cast', g.difference(so), f0, (0, 0, 1)); face(m, 'cast', g, f1, (0, 0, -1)); reveal(m, 'cast', g, f0, f1); reveal(m, 'hole', so, f0, lambda x, q: (.10 + (x - .10) * .7, y + (q - y) * .7, z - .16)); face(m, 'hole', sbox(.055, y - .07, .145, y + .07), lambda x, q: (x, q, z - .155), (0, 0, 1))      # 받는 구멍
    b_ = [(-.165, y - .10), (-.035, y - .10), (-.035, y + .10), (-.165, y + .10)]; t_ = [(-.10 + (a + .10) * .62, y + (q - y) * .62) for a, q in b_]                        # 튀어나온 각뿔
    for i in range(4): j = (i + 1) % 4; m.quad('cone', (*b_[i], z), (*b_[j], z), (*t_[j], z + .17), (*t_[i], z + .17))
    m.quad('cone', *[(*q, z + .17) for q in t_])
    for e in (-1, 1): m.cyl('rub', (0, y + e * .138, z - .02), (0, y + e * .138, z + .012), .036, 16); m.cyl('alum', (0, y + e * .138, z), (0, y + e * .138, z + .018), .024, 14); m.cyl('hole', (0, y + e * .138, z + .01), (0, y + e * .138, z + .020), .011, 10); m.rbox('cast', (e * .225, y + .02, z - .13), (.05, .16, .15), .015); [m.cyl('alum', (e * .18, y + q * .15, z), (e * .18, y + q * .15, z + .010), .012, 6) for q in (-1, 1)]      # 공기관 구멍 둘 · 볼트
    m.cyl('alum', (.20, y + .10, z - .12), (.36, y + .15, z - .12), .012, 6); m.cyl('alum', (.36, y + .15, z - .12), (.36, y - .05, z - .10), .012, 6); m.cyl('rub', (.36, y - .05, z - .10), (.36, y - .13, z - .09), .018, 8)      # 풀림 손잡이
    m.rbox('cast', (0, y - .235, z - .15), (.34, .05, .24), .015); [m.cyl('cast', (e * .20, .47, ZF - .05), (e * .20, y - .22, ZF - .02), .025, 8) for e in (-1, 1)]; m.box('cast', (0, .50, ZF - .06), (.62, .07, .12))      # 받침
    hose(m, 'rub', [(-.05, y - .20, z - .10), (.0, .28, z + .10), (.42, .30, z + .04), (.52, .70, ZF - .06)], .022, 14); m.cyl('alum', (.52, .66, ZF - .05), (.52, .76, ZF - .07), .030, 8); m.cyl('alum', (-.05, y - .22, z - .10), (-.05, y - .17, z - .10), .028, 8)      # 주 공기 호스
    hose(m, 'rub', [(-1.33, .80, ZF + .02), (-1.36, .34, ZF + .10), (-1.10, .26, ZF + .08), (-1.12, .56, ZF - .02)], .018, 12); m.rbox('rub', (-1.33, .84, ZF + .02), (.09, .13, .07), .02); m.rbox('rub', (1.33, .84, ZF + .02), (.09, .13, .07), .02); m.cyl('alum', (1.33, .84, ZF + .05), (1.33, .84, ZF + .065), .025, 10)      # 점퍼선 · 빈 꽂이
    t = [(-1.18, .43), (1.18, .43), (1.05, .15), (-1.05, .15)]; Z = lambda x: ZF - .34 - .22 * abs(x) / 1.18; X = np.linspace(-1, 1, 9)                                     # 배장기: 가운데가 앞으로 나온 V 판
    for u, v in zip(X, X[1:]): q = [(u * 1.05, .15, Z(u * 1.05)), (v * 1.05, .15, Z(v * 1.05)), (v * 1.18, .47, Z(v * 1.18) - .05), (u * 1.18, .47, Z(u * 1.18) - .05)]; m.quad('frame', *q); m.quad('frame', *q[::-1])
    for e in (-1, 1): m.box('under', (e * .8, .55, ZF - .65), (.08, .30, .10)); m.box('alum', (e * 1.42, .36, ZF - .30), (.22, .025, .12)); m.box('under', (e * 1.42, .41, ZF - .30), (.03, .10, .10))      # 버팀 · 발판
def cabin(m, PZ):
    m.quad('floor', (-IN, FL, 10.3), (IN, FL, 10.3), (IN, FL, PZ), (-IN, FL, PZ)); m.quad('dark', (-IN, 3.45, PZ), (IN, 3.45, PZ), (IN, 3.45, 10.0), (-IN, 3.45, 10.0)); door = sbox(-.36, FL, .36, 3.0)
    for z, n, mt in ((PZ, -1, 'inw'), (PZ + .05, 1, 'dark')): face(m, mt, sbox(-IN, FL, IN, 3.45), lambda x, y, z=z: (x, y, z), (0, 0, n))
    face(m, 'steel', door.difference(door.buffer(-.03)), lambda x, y: (x, y, PZ - .004), (0, 0, -1)); face(m, 'gask', rr(-.24, 2.0, .24, 2.8, .05), lambda x, y: (x, y, PZ - .005), (0, 0, -1))
    m.rbox('dark', (0, 1.55, 10.08), (2.7, .80, .62), .06); m.rbox('under', (0, 2.0, 10.02), (2.5, .07, .5), .03); m.mat_('scr', '#24485c', 0, .3, glow=.5); [m.box('scr', (x, 2.09, 10.02), (.30, .16, .03)) for x in (.25, .62, .99)]; m.cyl('steel', (.62, 2.03, 9.86), (.62, 2.17, 9.80), .018, 8); m.rbox('gask', (.62, 2.18, 9.80), (.16, .04, .04), .015); m.rbox('gask', (.62, 1.62, 9.12), (.48, .10, .46), .04); m.rbox('gask', (.62, 2.0, 8.90), (.46, .66, .09), .04); m.cyl('under', (.62, FL, 9.12), (.62, 1.57, 9.12), .05, 8)
IMG = os.path.join(OUT, '..', 'images'); WIDE = ('anseong', 'milk', 'seat', 'yongin', 'book', 'plane', 'seongnam', 'quiet', 'bank', 'hwaseong', 'pear'); TALL = ('anseong', 'quiet', 'milk', 'pear', 'book')
def pic(m, mat, c, right, w, h, up=(0, 1, 0)):         # 그림 한 장: 보는 사람의 오른쪽 방향 right
    c, r, u = (np.array(x, float) for x in (c, right, up)); r *= w / 2; u *= h / 2; m.quad(mat, c - r - u, c + r - u, c + r + u, c - r + u, uv=((0, 1), (1, 1), (1, 0), (0, 0)))
def posters(m, PZ, cab):
    m.mat_('map', '#ffffff', 0, .45, tex=f'{IMG}/routemap.jpg'); [m.mat_('w_' + a, '#ffffff', 0, .5, tex=f'{IMG}/ads/{a}_w.jpg') for a in WIDE]; [m.mat_('p_' + a, '#ffffff', 0, .5, tex=f'{IMG}/ads/{a}_p.jpg') for a in TALL]; k = q = 0
    for s in (-1, 1):
        for c in DC: pic(m, 'map', (s * (IN - .103), 3.19, c), (0, 0, s), .90, .276)                      # 문 위 노선도 (가로 : 세로 = 2000 : 614)
        for a, b in zip(DC, DC[1:]):
            for o in (-1.06, 0, 1.06): z = (a + b) / 2 + o; m.box('alum', (s * (IN - .006), 3.183, z), (.012, .245, .96)); pic(m, 'w_' + WIDE[k % 11], (s * (IN - .0135), 3.183, z), (0, 0, s), .94, .235); k += 1      # 창 위 가로 광고
            z = a + DW + .39; m.box('alum', (s * (IN - .006), 2.62, z), (.012, .60, .44)); pic(m, 'p_' + TALL[q % 5], (s * (IN - .0135), 2.62, z), (0, 0, s), .42, .588); q += 1                                 # 문 옆 세로 광고
    for z, d in ((-HB + .07, 1), (PZ, -1)):            # 차 끝 벽의 큰 노선도
        for x in (-.945, .945): m.box('alum', (x, 2.42, z + d * .006), (.95, .31, .012)); pic(m, 'map', (x, 2.42, z + d * .0135), (d, 0, 0), .93, .2855)
UZ = (-4.87, 0., 4.87)                                 # 가운데 통로 위 안내 화면의 자리
def screens():                                         # 화면 두 장짜리 유닛 셋 · 앞뒤 양면 — 면 _1 = 안내 · _2 = 광고 (게임이 그림을 갈아 끼움)
    m = Mesh(); m.mat_('info', '#ffffff', 0, .5, tex=f'{IMG}/info/g101a.jpg'); m.mat_('ad', '#ffffff', 0, .5, tex=f'{IMG}/ads/anseong_s.jpg'); m.mat_('case', '#2a2d31', .1, .5); m.mat_('rod', '#c3c8ca', .6, .4)
    for z in UZ:
        m.rbox('case', (0, 3.205, z), (1.07, .315, .07), .02); [m.cyl('rod', (x, 3.35, z), (x, 3.45, z), .018, 8) for x in (-.36, .36)]
        for d in (1, -1): pic(m, 'info', (d * .262, 3.205, z + d * .0362), (d, 0, 0), .50, .281); pic(m, 'ad', (-d * .262, 3.205, z + d * .0362), (d, 0, 0), .50, .281)
    m.save(f'{OUT}/emu_screen.glb')
def saloon(m, PZ, cab):
    posters(m, PZ, cab)
    A, B = -HB + .07, PZ; m.quad('floor', (-W, FL, B), (W, FL, B), (W, FL, A), (-W, FL, A))
    pr = [(IN, 3.30), (1.22, 3.42), (.50, 3.44)]
    for s in (-1, 1):
        for (x0, y0), (x1, y1) in zip(pr, pr[1:]): q = [(s * x0, y0, A), (s * x0, y0, B), (s * x1, y1, B), (s * x1, y1, A)]; m.quad('ceil', *q[::1 if np.cross(np.subtract(q[1], q[0]), np.subtract(q[2], q[0]))[1] < 0 else -1])
        m.rbox('lamp', (s * .68, 3.425, (A + B) / 2), (.20, .035, B - A - .5), .015); m.box('steel', (s * 1.02, 3.05, (A + B) / 2), (.028, .028, B - A - .5))       # 등 두 줄 · 손잡이 봉
        segs = [(a + DW + .22, b - DW - .22) for a, b in zip(DC, DC[1:])] + [(A + .1, DC[0] - DW - .22)] + ([] if cab else [(DC[3] + DW + .22, B - .1)])
        for a, b in segs:                              # 긴 의자 · 끝 가림판 · 봉
            c, L = (a + b) / 2, b - a; sm = 'seat2' if L < 2. else 'seat'; k_ = max(1, round((L - .08) / .455)); w_ = (L - .08) / k_; [(m.rbox(sm, (s * 1.205, 1.565, a + .04 + (i + .5) * w_), (.45, .085, w_ - .012), .035), m.rbox(sm, (s * 1.392, 1.87, a + .04 + (i + .5) * w_), (.075, .46, w_ - .012), .032)) for i in range(k_)]; m.box('steel', (s * 1.21, 1.505, c), (.44, .03, L - .05)); m.box('conc', (s * 1.33, 1.33, c), (.20, .34, L - .1))
            for z in (a, b): m.rbox('conc', (s * 1.21, 1.85, z), (.44, .86, .035), .015); m.cyl('steel', (s * .99, FL, z), (s * .99, 3.42, z), .016, 6)
            for z in np.arange(a + .25, b - .1, .36): m.box('conc', (s * 1.02, 2.94, z), (.012, .20, .025)); m.box('conc', (s * 1.02, 2.80, z), (.02, .02, .11)); m.box('conc', (s * 1.02, 2.72, z), (.02, .02, .11)); [m.box('conc', (s * 1.02, 2.76, z + e * .05), (.02, .10, .015)) for e in (-1, 1)]
            m.cyl('steel', (s * 1.10, 3.08, a), (s * 1.10, 3.08, b), .012, 6)
        for c in DC: m.box('conc', (s * (IN - .05), 3.19, c), (.10, .30, 1.36))      # 문 위 덮개 (노선도 자리)
    m.quad('ceil', (-.5, 3.44, A), (.5, 3.44, A), (.5, 3.44, B), (-.5, 3.44, B)); [m.quad('inw', *[(x, y, z) for x, y in ((-IN, 3.28), (IN, 3.28), (IN, 3.46), (-IN, 3.46))][::d]) for z, d in ((A, 1), (B - .001, -1))]; [m.box('conc', (0, 3.435, z), (.42, .02, 1.3)) for z in np.linspace(A + 1.5, B - 1.5, 5)]
def ends(m, gl, A, B, cab):                           # 차 끝: 유리 통로문 · 문 위 상자 · 소화기 · 비상 통화 장치 · 안내 딱지 · 광고 · 가로 손잡이 봉
    for n_ in ('sos', 'ext', 'pri', 'car'): m.mat_('e_' + n_, '#ffffff', 0, .5, tex=f'{IMG}/end_{n_}.jpg', glow=.3)
    for z, d, wall in ((A, 1, False), (B, -1, cab)):
        P = lambda x, y, e: (x, y, z + d * e)
        if not wall:                                   # 통로문: 은색 틀 · 유리 두 칸 · 손잡이 (구멍 폭 .90 · 높이 1.94)
            y0, y1 = FL + .01, 3.06; [m.box('alum', P(x * .415, (y0 + y1) / 2, -.03), (.07, y1 - y0, .04)) for x in (-1, 1)]; [m.box('alum', P(0, y, -.03), (.78, h, .04)) for y, h in ((y0 + .09, .18), (y0 + .80, .06), (y1 - .04, .08))]
            for a, b in ((y0 + .18, y0 + .77), (y0 + .83, y1 - .08)): gl.quad('glass', P(-.38, a, -.03), P(.38, a, -.03), P(.38, b, -.03), P(-.38, b, -.03))
            m.box('steel', P(.33, y0 + 1.0, .012), (.03, .34, .03)); [m.box('alum', P(x * .49, 2.1, .008), (.06, 2.0, .016)) for x in (-1, 1)]
        m.rbox('conc', P(0, 3.165, .05), (1.10, .16, .10), .02); pic(m, 'e_car', P(0, 3.165, .102), (d, 0, 0), .52, .13)
        for s, w in ((-1, 'milk'), (1, 'quiet')): m.box('alum', P(s * .945, 2.80, .006), (.95, .25, .012)); pic(m, 'w_' + w, P(s * .945, 2.80, .0135), (d, 0, 0), .94, .235); pic(m, 'e_pri', P(s * .945, 2.14, .008), (d, 0, 0), .60, .20)
        m.rbox('inw', P(-.74, 1.62, .05), (.30, .72, .10), .02); m.cyl('red', P(-.74, 1.33, .13), P(-.74, 1.74, .13), .07, 14); m.cyl('box2', P(-.74, 1.74, .13), P(-.74, 1.83, .13), .03, 8); m.box('box2', P(-.70, 1.82, .13), (.12, .025, .03)); pic(m, 'e_ext', P(-.74, 1.90, .103), (d, 0, 0), .22, .11)
        m.rbox('alum', P(.74, 1.80, .04), (.26, .38, .08), .02); pic(m, 'e_sos', P(.74, 1.80, .082), (d, 0, 0), .22, .33); m.rbox('conc', P(.74, 1.34, .06), (.34, .40, .12), .02)
        zz = z + d * .95; m.cyl('steel', (-1.10, 3.08, zz), (1.10, 3.08, zz), .014, 8)
        for x in (-.72, -.36, 0, .36, .72): m.box('conc', (x, 2.94, zz), (.025, .28, .012)); m.box('conc', (x, 2.80, zz), (.11, .02, .02)); m.box('conc', (x, 2.72, zz), (.11, .02, .02)); [m.box('conc', (x + e * .05, 2.76, zz), (.015, .10, .02)) for e in (-1, 1)]
def under(m, kind):
    fr = Polygon([(-1.36, .70), (-.78, .70), (-.50, .54), (.50, .54), (.78, .70), (1.36, .70), (1.36, .60), (.86, .57), (.56, .39), (-.56, .39), (-.86, .57), (-1.36, .60)])
    for z0 in (-6.9, 6.9):                             # 볼스터 없는 공기 스프링 대차: 축거 2.1 · 바퀴 0.86
        for s in (-1, 1):
            ext(m, 'cast', shapely.affinity.translate(fr, z0, 0), s * 1.10, s * .94)
            for y, r in ((.56, .20), (.62, .27), (.70, .25), (.78, .27), (.86, .23)): m.cyl('rub', (s * 1.0, y, z0), (s * 1.0, y + .08, z0), r, 18)      # 주름진 공기 스프링
            for z in (-1.05, 1.05):
                c = np.array([s * .7175, .43, z0 + z]); m.cyl('wheel', c, c + [s * .125, 0, 0], .43, 28); m.cyl('wheel', c - [s * .035, 0, 0], c, .458, 28); m.cyl('cast', c + [s * .124, 0, 0], c + [s * .132, 0, 0], .33, 24); m.cyl('wheel', c + [s * .12, 0, 0], c + [s * .17, 0, 0], .12, 14)
                m.rbox('cast', (s * 1.02, .43, z0 + z), (.20, .25, .27), .05); m.cyl('box2', (s * 1.11, .43, z0 + z), (s * 1.155, .43, z0 + z), .105, 16); m.cyl('alum', (s * 1.15, .43, z0 + z), (s * 1.165, .43, z0 + z), .035, 8)      # 축상 · 덮개
                for e in (-1, 1): m.cyl('rub', (s * 1.02, .47, z0 + z + e * .205), (s * 1.02, .62, z0 + z + e * .205), .085, 12, .06); m.box('cast', (s * 1.02, .45, z0 + z + e * .18), (.16, .05, .20))      # 고무 축스프링
                q = z0 + z - np.sign(z) * .50; m.rbox('box2', (s * .76, .52, q), (.15, .20, .14), .03); m.box('rub', (s * .78, .45, q + np.sign(z) * .075), (.09, .20, .04))      # 제륜자와 제동통
            m.cyl('alum', (s * 1.13, .50, z0 - .30), (s * 1.13, .50, z0 + .02), .022, 8); m.cyl('box2', (s * 1.13, .50, z0 + .0), (s * 1.13, .50, z0 + .30), .034, 8); hose(m, 'rub', [(s * 1.08, .72, z0 + .55), (s * 1.16, .60, z0 + .75), (s * 1.12, .92, z0 + .85)], .014, 6, 5)      # 댐퍼 · 제동 호스
        m.box('cast', (0, .56, z0 - .22), (1.9, .18, .16)); m.box('cast', (0, .56, z0 + .22), (1.9, .18, .16)); m.cyl('cast', (0, .50, z0), (0, .98, z0), .11, 12); m.cyl('box2', (.12, .48, z0 - .6), (.12, .48, z0 + .1), .035, 8); [m.cyl('wheel', (-.72, .43, z0 + z), (.72, .43, z0 + z), .08, 12) for z in (-1.05, 1.05)]
        if kind == 'm':                                # 견인 전동기 · 기어 상자
            for e in (-1, 1): z = z0 + e * .60; m.cyl('box2', (-e * .40, .48, z), (e * .16, .48, z), .235, 16); [m.cyl('cast', (-e * x, .48, z), (-e * (x + .02), .48, z), .25, 16) for x in (.36, .10)]; m.rbox('cast', (e * .42, .45, z0 + e * .95), (.20, .46, .56), .08)
        else: [m.cyl('alum', (x, .43, z0 + z), (x + .09, .43, z0 + z), .31, 24) for x in (-.40, .31) for z in (-1.05, 1.05)]      # 제동 원판
    # 바닥 아래 기기: (앞뒤 자리, 길이, 폭, 높이, 왼/오른쪽, 종류) — b 문짝 상자 · f 냉각 창살 · t 공기통 · c 작은 상자 묶음
    eq = {'tc': [(-4.1, 1.5, .9, .56, -1, 'b'), (-2.3, 1.6, .0, 0, -1, 't'), (-.3, 1.9, 1.0, .60, -1, 'b'), (1.7, 1.4, .8, .46, -1, 'c'), (3.6, 1.6, .9, .56, -1, 'f'), (-3.6, 2.2, 1.0, .58, 1, 'f'), (-1.3, 1.5, .8, .44, 1, 'c'), (.7, 1.8, 0, 0, 1, 't'), (3.1, 2.2, .9, .56, 1, 'b')],
          'm': [(-3.2, 3.2, 1.1, .64, -1, 'f'), (-.4, 1.6, .9, .50, -1, 'c'), (2.7, 3.4, 1.1, .64, -1, 'b'), (-3.7, 2.0, 1.0, .60, 1, 'b'), (-1.0, 2.6, 1.1, .64, 1, 'f'), (1.5, 1.4, .8, .46, 1, 'c'), (3.5, 1.8, 1.0, .60, 1, 'b')],
          't': [(-3.8, 1.8, .9, .56, -1, 'b'), (-1.6, 1.8, 0, 0, -1, 't'), (.6, 1.6, .8, .46, -1, 'c'), (3.2, 2.0, 1.0, .58, -1, 'f'), (-3.4, 1.6, .8, .46, 1, 'c'), (-.8, 2.6, 1.0, .60, 1, 'b'), (2.6, 1.8, 0, 0, 1, 't')]}[kind]
    for z, L, w, h, s, k in eq:
        X = s * 1.43
        for e in (-1, 1): m.box('under', (s * 1.0, .91, z + e * L * .36), (.86, .07, .06))
        if k == 't':
            for x in (1.22, .84): y = .68; m.cyl('box2', (s * x, y, z - L / 2 + .1), (s * x, y, z + L / 2 - .1), .165, 16); [m.cyl('box2', (s * x, y, z + e * (L / 2 - .1)), (s * x, y, z + e * L / 2), .165, 16, .07) for e in (-1, 1)]; [m.cyl('alum', (s * x, y, z + e * L * .28 - .02), (s * x, y, z + e * L * .28 + .02), .170, 16) for e in (-1, 1)]; m.cyl('alum', (s * x, y - .16, z), (s * x, y - .24, z), .015, 6)
            continue
        if k == 'c':                                   # 크기가 다른 상자 셋과 밸브
            for i, (a, hh) in enumerate(((.30, .40), (.40, .30), (.26, .46))): c = z - L / 2 + (.15, .52, .86)[i] * L; m.rbox(('box1', 'box2', 'box1')[i], (X - s * w * .42, .93 - hh / 2, c), (w * .84, hh, a * L), .02); m.box('alum', (X + s * .004, .93 - hh * .3, c), (.012, .05, .03)); m.box('yel' if i == 1 else 'box2', (X + s * .002, .93 - hh * .65, c), (.008, .06, .10))
            hose(m, 'rub', [(X, .50, z - L * .3), (X + s * .04, .40, z), (X, .60, z + L * .3)], .016, 8, 5); continue
        m.rbox('box1' if k == 'b' else 'box2', (X - s * w / 2, .94 - h / 2, z), (w, h, L), .025); n = max(2, round(L / .75)); y = .94 - h / 2
        for i in range(n):
            c = z - L / 2 + (i + .5) * L / n; b = L / n - .05
            if k == 'b' or i % 2: m.box('box2' if k == 'b' else 'box1', (X + s * .006, y, c), (.016, h - .10, b)); [m.box('alum', (X + s * .018, y + h * .30, c + e * b * .32), (.014, .055, .028)) for e in (-1, 1)]; m.box('yel', (X + s * .016, y - h * .15, c - b * .25), (.005, .07, .09)) if i == 0 else 0      # 뚜껑 · 걸쇠 · 주의 딱지
            else: m.box('under', (X + s * .004, y, c), (.012, h - .12, b)); [m.box('box1', (X + s * .012, y + (j - 2.5) * (h - .14) / 6, c), (.016, .022, b)) for j in range(6)]      # 창살
    for s in (-1, 1):                                  # 옆보 · 배관 · 전선관
        m.box('under', (s * 1.5, .92, 0), (.10, .08, 2 * HB - .3)); m.cyl('alum', (s * .34, .88, -HB + .5), (s * .34, .88, HB - .5), .022, 6); m.cyl('box2', (s * .44, .88, -HB + .5), (s * .44, .88, HB - .5), .030, 6); m.box('box2', (s * .16, .90, 0), (.16, .08, 2 * HB - 1.2))
        for z in np.arange(-5.0, 5.1, 1.25): m.box('under', (0, .93, z), (2.8, .05, .06)) if s > 0 else 0
def roof(m, kind):
    hw = 1.88 / 2; h = 44 * (YT - Y0) / 632
    for c in (-4.6, 4.6):                              # 냉방기: 정면 그림의 폭 1.88 · 높이 0.23
        m.rbox('acw', (0, YT + h / 2 - .02, c), (2 * hw, h + .04, 3.9), .10)
        for z in (-1.1, 1.1): m.cyl('gril', (0, YT + h - .01, c + z), (0, YT + h + .012, c + z), .42, 24); m.cyl('under', (0, YT + h, c + z), (0, YT + h + .02, c + z), .12, 12)
        for s in (-1, 1): [m.box('gril', (s * (hw + .002), YT + h / 2, c + z), (.008, h * .55, .5)) for z in (-1.3, -.65, 0, .65, 1.3)]
    if kind == 'm': m.box('conc', (0, YT + .06, 0), (1.5, .12, 2.6)); [m.cyl('gask', (x, YT + .1, z), (x, YT + .26, z), .05, 8) for x in (-.55, .55) for z in (-.5, .5)]
    for s in (-1, 1): m.box('conc', (s * 1.2, YT + .012, 0), (.28, .02, 18.4))
def doors():                                           # 왼쪽 l · 오른쪽 r × 앞으로 열림 f · 뒤로 열림 b — 넷씩 한 묶음 (z 로 0 ~ ±0.62 밀면 열림)
    for sn, s in (('l', 1), ('r', -1)):
        for dn, d in (('f', 1), ('b', -1)):
            m, gl = Mesh(), Mesh(); mats(m); gl.mat_('glass', '#1f313b', .1, .06, double=True)
            for c in DC:
                a, b = sorted((c, c + d * DW)); leaf = sbox(a, DY0, b, DY1); w = rr(a + .15, 1.92, b - .15, 2.94, .09); O = lambda z, y: (s * 1.515, y, z); I_ = lambda z, y: (s * 1.475, y, z)
                bands(m, leaf.difference(w), O, (s, 0, 0)); face(m, 'inw', leaf.difference(w), I_, (-s, 0, 0)); face(m, 'alum', w.buffer(.02).difference(w), lambda z, y: (s * 1.518, y, z), (s, 0, 0)); reveal(m, 'gask', w, O, I_); reveal(m, 'gask', leaf, O, I_); face(gl, 'glass', w, lambda z, y: (s * 1.505, y, z), (s, 0, 0)); m.box('gask', (s * 1.497, (DY0 + DY1) / 2, c + d * .012), (.05, DY1 - DY0, .024))
            skin.skin(m, SK); m.save(f'{OUT}/emu_door_{sn}{dn}.glb'); gl.save(f'{OUT}/emu_door_{sn}{dn}_glass.glb')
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
    m.save(f'{OUT}/demo_track.glb'); m = Mesh(); m.mat_('c', '#a9a9a4', .3, .6); m.mat_('i', '#7a4a38', 0, .5); m.box('c', (-3.4, 2.7, 0), (.22, 7.2, .22)); m.cyl('c', (-3.4, 5.9, 0), (-.2, 5.75, 0), .03, 8); m.cyl('c', (-3.4, 5.2, 0), (-1.0, 5.8, 0), .025, 8); m.cyl('i', (-3.25, 5.88, 0), (-2.8, 5.87, 0), .07, 8); m.cyl('c', (-.2, 5.75, 0), (0, 5.26, 0), .012, 6); m.save(f'{OUT}/demo_pole.glb')
if __name__ == '__main__':
    track()
    [body(k) for k in ('tc', 'm', 't')]; doors(); panto(); screens(); signs()
    print('녹 %.2f~%.2f 검 %.2f~%.2f 꺾임 %.2f 지붕 앞끝 z %.2f' % (G0, G1, B0, B1, KY, zf(YT)))
