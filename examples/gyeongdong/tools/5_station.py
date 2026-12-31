#!/usr/bin/env python3
"""5 단계 — 역  (python3 tools/5_station.py)  배치마다 하나 (st_A … st_F · 지상 st_O) + 역마다 역명판 (sg_1 … 30) + 여는 스크린도어 짝
원점 = 역 가운데의 노선 중심 · 레일 윗면 · +z = 공도 쪽 · 배선도의 오른쪽 (하행) = -x"""
from layout import *; from glb import Mesh
I = '../images/'; PB = I + 'pbr/'; OUT = R + '/models/'; PF = 1.13; DOOR = np.array([c + d for c in range(-50, 51, 20) for d in (-7.305, -2.435, 2.435, 7.305)])
WALL = ['#3f7f8c', '#a8573f', '#5b7f45', '#8a6aa0', '#c08a35', '#3d6ea5', '#6f8f86', '#9b5a72', '#4f8f6f', '#7a7f9b']
def base(m):
    a = lambda n, c, me, ro, **k: m.mat_(n, c, me, ro, **k)
    a('tile', '#e9e7e0', 0, .35, tex=I + 'tile.jpg', scale=4, glow=0.58); a('stone', '#dcdad4', 0, .32, tex=I + 'stone.jpg', scale=7.2, glow=0.51); a('dots', '#ffffff', 0, .6, tex=I + 'dots.jpg', scale=4.8, glow=.34); a('ceil', '#e6e6e2', .1, .5, tex=I + 'ceil.jpg', scale=9.6, glow=0.51)
    a('lamp', '#fffaf0', 0, .4, glow=2.2); a('edge', '#4c5054', 0, .7, glow=.12); a('dark', '#26292c', 0, .8, glow=.05); a('conc', '#a5a39b', 0, .85, tex=PB + 'conc.jpg', scale=4, glow=0.27); a('floor', '#a0a09c', 0, .9, tex=I + 'tfloor.jpg', scale=4, glow=.14)
    a('steel', '#c3c8cb', .55, .32, glow=.16); a('frame', '#8d9498', .5, .4, glow=.14); a('psd', '#ffffff', 0, .5, tex=I + 'sign/psd.jpg', glow=.55); a('exit', '#ffffff', 0, .5, tex=I + 'sign/exit.jpg', glow=.6); a('col', '#d6d8d6', .1, .35, glow=0.44); a('seat', '#a9824f', 0, .5, glow=.2); a('vend', '#c9473a', 0, .4, glow=.35); a('vend2', '#dfe9ee', 0, .3, glow=.8); a('esy', '#e0b21c', 0, .5, glow=.3); a('stair', '#b4b5b1', 0, .7, glow=.34); a('conc_o', '#c9c7bf', 0, .85, tex=PB + 'conc.jpg', nrm=PB + 'conc_n.jpg', scale=4); a('stone_o', '#cfccc4', 0, .8, tex=I + 'stone.jpg', scale=7.2); a('roof', '#eceeec', .2, .5); a('steel_o', '#e4e8ea', .3, .4); a('glaz', '#2c4552', .3, .12)
    pmat(m)
def bx(m, mat, o, y0, y1, z0, z1, skip=''): m.box(mat, (-(o[0] + o[1]) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (abs(o[1] - o[0]), y1 - y0, z1 - z0), skip)
def plats(t):                                           # (안, 바깥, 안쪽 끝이 선로인지, 바깥 끝이 선로인지)
    xs, pf, lo, hl = LAY[t]; return [(a, b, min((abs(x + EDGE - a) for x in np.r_[xs, -np.array(xs)])) < .02 if a > 0 else True, min(abs(x - EDGE - b) for x in xs) < .02) for a, b in pf], xs, hl
def pl(m, mat, o, f, y0, y1, z, w):                    # 노선 자리 o 에 세워 -f 쪽 (승강장) 에서 읽는 그림판 · f = 보는 사람이 바라보는 쪽
    m.quad(mat, (-o, y0, z + f * w / 2), (-o, y0, z - f * w / 2), (-o, y1, z - f * w / 2), (-o, y1, z + f * w / 2), uv=((0, 1), (1, 1), (1, 0), (0, 0)))
def pane(m, G, c, face, a, b, d, tag):                  # 유리 한 칸 (사진의 짜임): 은색 틀 · 검은 테 · 가운데 살 · 아래 유리의 붉은 띠 · 두께 d
    e = lambda p, q: (c + p, c + q); w = b - a
    for u, v in ((a, a + .085), (b - .085, b)): bx(m, 'silver', e(-d, d), PF + .02, PF + 2.35, u, v, 'tb')
    for y0, y1 in ((.02, .12), (.70, .80), (2.25, 2.35)): bx(m, 'silver', e(-d, d), PF + y0, PF + y1, a + .085, b - .085, 'fk')
    k = d * .55
    for y0, y1 in ((.12, .70), (.80, 2.25)):
        for u, v in ((a + .085, a + .15), (b - .15, b - .085)): bx(m, 'black', e(-k, k), PF + y0, PF + y1, u, v, 'tb')
        for y2, y3 in ((y0, y0 + .055), (y1 - .055, y1)): bx(m, 'black', e(-k, k), PF + y2, PF + y3, a + .15, b - .15, 'fk')
    bx(G, 'glass', e(-.006, .006), PF + .17, PF + .65, a + .15, b - .15, 'tbfk'); bx(G, 'glass', e(-.006, .006), PF + .85, PF + 2.2, a + .15, b - .15, 'tbfk')
    z = (a + b) / 2; q = c - face * .012; pl(m, 'emer' if tag else 'warn', q, face, PF + .36, PF + .45, z, w - .30); pl(m, 'red', c + face * .012, -face, PF + .36, PF + .45, z, w - .30)
    if tag: pl(m, 'tag', q, face, PF + 1.28, PF + 1.56, z + face * (w / 2 - .27), .22); bx(m, 'handle', tuple(sorted((c - face * d, c - face * (d + .02)))), PF + .62, PF + .92, z + face * (w / 2 - .065) - .025, z + face * (w / 2 - .065) + .025)
WIDE = [(z, 3.5) for z in (-48.5, -24.25, 0, 24.25, 48.5)] + [(z, 1.05) for z in (-66.3, 66.3)]      # 특급 승강장의 넓은 문: KTX (24.9 m) 와 ITX (23.6 m) 의 문이 모두 드는 자리 (가운데, 반 폭)
LONG = [(48.75, 3.55, -1), (66.3, 1.05, -1), (74.95, 2.4, -1), (91.2, 1.05, -1), (100.05, 2.25, -1), (124.95, 2.25, -1), (149.85, 2.25, -1), (174.75, 2.25, -1), (191.25, 1.05, -1), (8.85, 1.05, 1)]      # 400 m 승강장: KTX 8 량 · 8 + 8 량 · ITX 의 문이 모두 드는 자리 (좌우 같음) · 끝 = 좁은 문이 밀려 가는 쪽 (-1 안쪽)
LONG = [(0, 3.5, 0), (-24.25, 3.5, 0), (24.25, 3.5, 0)] + [(q * z, w, q * e) for z, w, e in LONG for q in (-1, 1)]
gates = lambda hl: LONG if hl > 100 else [(z, w, -np.sign(z)) for z, w in WIDE]
def psd(m, G, x, face, hl, top, D=None):                        # x = 승강장 끝 · face = 선로 쪽 (+1 바깥 · -1 안) · 유리 벽 두께 .16 은 승강장 안쪽
    c = x - face * .14; L = hl - .1; e = lambda a, b: (c + a, c + b); D = D or [(z, 1.05) for z in DOOR]; zs = np.r_[-L, np.sort([z + q * w for z, w, *_ in D for q in (-1, 1)]), L]
    bx(m, 'head', e(-.15, .13), PF + 2.35, PF + 2.98, -L, L); bx(m, 'head2', e(-.13, .11), PF + 2.98, PF + 3.02, -L, L); bx(m, 'head', e(-.17, .13), PF + 3.02, PF + 3.32, -L, L); bx(m, 'silver', e(-.1, .1), PF, PF + .02, -L, L)
    for z, *_ in D: bx(m, 'gled', tuple(sorted((c - face * .15, c - face * .158))), PF + 2.385, PF + 2.41, z - .12, z + .12)
    for a, b in zip(zs[::2], zs[1::2]):                 # 문 사이 = 비상문 (밀어 여는 유리)
        n = max(1, int(round((b - a) / 1.45))); t = np.linspace(a, b, n + 1); [pane(m, G, c, face, u, v, .06, True) for u, v in zip(t, t[1:])]
def leaves(x, face, sgn, m=None, G=None):                               # 여는 문짝 (모든 문의 한쪽) — 열면 ±z 로 1 m
    if m is None: m = Mesh(); pmat(m); G = Mesh(); G.mat_('glass', '#bcd0d4', 0, .1, alpha=.28)
    c = x - face * .02
    for z in DOOR: a, b = (z - 1.03, z - .005) if sgn < 0 else (z + .005, z + 1.03); pane(m, G, c, face, a, b, .03, False)
    return m, G
def wide(x, face, sgn, hl, m=None, G=None, zr=(0, 999)):                # 특급 승강장의 문짝: 양쪽으로 3.4 m · 끝의 좁은 문은 통째로 안쪽으로
    if m is None: m = Mesh(); pmat(m); G = Mesh(); G.mat_('glass', '#bcd0d4', 0, .1, alpha=.28)
    c = x - face * .02
    for z, w, go in gates(hl):
        if not zr[0] <= abs(z) < zr[1]: continue
        if w > 2: a, b = (z - w + .02, z - .005) if sgn < 0 else (z + .005, z + w - .02); [pane(m, G, c, face, u, v, .03, False) for u, v in ((a, (a + b) / 2), ((a + b) / 2, b))]
        elif go * sgn > 0: pane(m, G, c, face, z - 1.03, z + 1.03, .03, False)
    return m, G
def pmat(m):
    a = lambda n, c, me, ro, **k: m.mat_(n, c, me, ro, **k)
    a('silver', '#c4c9cc', .3, .4, glow=.36); a('head', '#b2b7b8', 0, .5, glow=.55); a('head2', '#5e6466', .2, .6, glow=.06); a('black', '#0c0e10', 0, .18, glow=.02); a('handle', '#cfc6a6', .3, .4, glow=.2); a('gled', '#5cff8a', 0, .4, glow=1.4)
    a('red', '#a3202c', 0, .5, glow=.32); a('emer', '#ffffff', 0, .5, tex=I + 'sign/emer.jpg', glow=.5); a('warn', '#ffffff', 0, .5, tex=I + 'sign/warn.jpg', glow=.5); a('tag', '#ffffff', 0, .5, tex=I + 'sign/tag.jpg', glow=.5)
def cut(m, mat, o0, o1, y0, y1, z0, z1, holes, skip=''): # 구멍 (o0, o1, z0, z1) 을 뺀 판
    os_ = sorted({o0, o1, *(np.clip(v, o0, o1) for h in holes for v in h[:2])}); zs = sorted({z0, z1, *(np.clip(v, z0, z1) for h in holes for v in h[2:])})
    for a, b in zip(os_, os_[1:]):
        for c, d in zip(zs, zs[1:]):
            if b - a < 1e-4 or d - c < 1e-4 or any(h[0] - 1e-3 <= a and b <= h[1] + 1e-3 and h[2] - 1e-3 <= c and d <= h[3] + 1e-3 for h in holes): continue
            bx(m, mat, (a, b), y0, y1, c, d, skip + ('' if b >= o1 - 1e-4 else 'l') + ('' if a <= o0 + 1e-4 else 'r') + 'fk')
class Stair:                                            # 계단 (+ 에스컬레이터) 하나: 디딤판 · 챌면 · 미끄럼 막이 · 두 단 손잡이 · 유리 난간 · 천장 위 통로
    TR, LD = .30, 1.3
    def __init__(s, mid, w, zc, open_):
        s.mid, s.op, s.d = mid, open_, 1 if zc > 0 else -1; s.hw = min(1.8, w / 2 - 1.95); s.cy = PF + 4.0 if open_ else 4.55; s.up = 6.57 if open_ else 5.95; s.n = 40 if open_ else 36; s.r = s.up / s.n; s.z0 = zc - s.d * 6.5; s.esc = s.hw > 1.6; s.run = s.n * s.TR + s.LD; s.sl = s.up / (s.run - 1.6)
        s.top = 7.1 if open_ else 6.45; y = lambda v: (v - PF); s.h0 = 2.1; s.h1 = s.at(s.cy); s.t0 = s.h0 if open_ else s.h0 + (s.top - s.cy) / .5; s.t1 = s.run + 1.6 if open_ else s.at(s.top) + .3
    def at(s, y): k = int(np.ceil((y - PF) / s.r)); return k * s.TR + (s.LD if k > s.n // 2 else 0)
    def z(s, u): return s.z0 + s.d * u
    def hole(s, a, b): return (s.mid - s.hw, s.mid + s.hw, *sorted((s.z(a), s.z(b))))
    def draw(s, m, G):
        S_ = ('stone', 'stair', 'tile', 'steel') if not s.op else ('stone_o', 'conc_o', 'conc_o', 'steel_o'); st, rs, wl, sl = S_; lo, hi = s.mid - s.hw, s.mid + s.hw; b = hi - 1.12 if s.esc else hi
        def zz(a, c): return sorted((s.z(a), s.z(c)))
        def q4(mat, o, pts, side, M=m):                 # 옆면 (o 자리) 의 네모 · side = 바라보는 쪽
            P_ = [(-o, y, s.z(u)) for u, y in pts]; n = np.cross(np.subtract(P_[1], P_[0]), np.subtract(P_[2], P_[0])); M.quad(mat, *(P_ if n[0] * -side > 0 else P_[::-1]))
        half = s.n // 2; U = [(k * s.TR + (s.LD if k >= half else 0), PF + (k + 1) * s.r) for k in range(s.n)]
        for k, (u, y) in enumerate(U):
            w = s.TR + (s.LD if k == half - 1 else 0); a0, a1 = zz(u - .025, u + w); bx(m, st, (lo, b), y - .035, y, a0, a1, ''); r0, r1 = zz(u, u + .02); bx(m, rs, (lo, b), y - s.r, y - .035, r0, r1, 'tblr'); c0, c1 = zz(u + .015, u + .06); bx(m, 'edge', (lo + .04, b - .04), y, y + .012, c0, c1, 'b')
        for u in (-.42, s.TR * half + .25, s.run + .1): c0, c1 = zz(u, u + .3); y = PF if u < 0 else (U[half - 1][1] if u < s.run else PF + s.up); bx(m, 'dots', (lo + .05, b - .05), y, y + .02, c0, c1, 'b')
        prof = [(0, PF), (half * s.TR, PF + half * s.r), (half * s.TR + s.LD, PF + half * s.r), (s.run, PF + s.up)]
        def lift(o, side, y0, y1, mat, M=m, umax=99):   # 계단 기울기를 따라가는 띠
            for (u0, a), (u1, c) in zip(prof, prof[1:]):
                if u0 >= umax: continue
                if u1 > umax: c = a + (c - a) * (umax - u0) / (u1 - u0); u1 = umax
                q4(mat, o, [(u0, a + y0), (u1, c + y0), (u1, c + y1), (u0, a + y1)], side, M)
        for o, e in ((lo, -1), (hi, 1)):                # 바깥 옆판 (바닥 ~ 계단 위 25 cm) · 유리 난간 · 안쪽 걸레받이
            for (u0, a), (u1, c) in zip(prof, prof[1:]):
                if u0 >= s.h1: continue
                f = min(1, (s.h1 - u0) / (u1 - u0)); q4(wl if not s.op else 'conc_o', o + e * .08, [(u0, PF), (u0 + (u1 - u0) * f, PF), (u0 + (u1 - u0) * f, min(s.cy, a + (c - a) * f + .3)), (u0, min(s.cy, a + .3))], e)
            lift(o - e * .015, -e, 0, .3, sl); [q4(sl, o + v * e, [(0, PF), (.0, PF + .3), (.0, PF + .3), (0, PF)], e) for v in ()]
            for (u0, a), (u1, c) in zip(prof, prof[1:]):
                P_ = [(-o, a + .3, s.z(u0)), (-o - e * .08, a + .3, s.z(u0)), (-o - e * .08, c + .3, s.z(u1)), (-o, c + .3, s.z(u1))]; n = np.cross(np.subtract(P_[1], P_[0]), np.subtract(P_[2], P_[0])); m.quad(sl, *(P_ if n[1] > 0 else P_[::-1]))
            lift(o + e * .04, e, .3, 1.05, 'glass', G, s.h1 - 1.2)
            for u in np.arange(.05, s.h1 - 1.1, 1.2): y = np.interp(u, *zip(*prof)); bx(m, sl, tuple(sorted((o + e * .02, o + e * .06))), y + .2, y + 1.08, *zz(u - .02, u + .02), 'b')
            m.cyl(sl, (-(o + e * .04), PF + 1.08, s.z(0)), (-(o + e * .04), np.interp(s.h1 - 1.2, *zip(*prof)) + 1.08, s.z(s.h1 - 1.2)), .001, 3) if False else None
        rail = [lo + .09, b - .09]
        for o in rail:                                  # 두 단 손잡이 (85 · 65 cm)
            for h in (.88, .66):
                Q = [(-.3, PF + h)] + [(u, y + h) for u, y in prof] + [(s.run + .35, PF + s.up + h)]; [m.cyl(sl, (-o, y0, s.z(u0)), (-o, y1, s.z(u1)), .021, 8) for (u0, y0), (u1, y1) in zip(Q, Q[1:])]
            for u in np.r_[-.28, np.arange(1., s.run, 1.5), s.run + .3]: y = np.interp(u, *zip(*prof)); m.cyl(sl, (-o, y, s.z(u)), (-o, y + .88, s.z(u)), .016, 6, cap=False)
        if s.esc:                                       # 에스컬레이터 (30 도)
            e0, e1 = b + .06, hi - .04; F = [(-.9, PF), (.8, PF), (s.run - .8, PF + s.up), (s.run + .9, PF + s.up)]; yv = lambda u: float(np.interp(u, *zip(*F))); n = int((s.run + 1.6) / .4)
            for o0, o1 in ((e0, e0 + .16), (e1 - .16, e1)):
                oo = [(-o0, -o1)]; mid_ = (o0 + o1) / 2
                for (u0, a), (u1, c) in zip(F, F[1:]):
                    for o, e in ((o0, -1), (o1, 1)): q4(sl, o, [(u0, a - .3), (u1, c - .3), (u1, c + .22), (u0, a + .22)], e); q4('glass', mid_, [(u0, a + .22), (u1, c + .22), (u1, c + .86), (u0, a + .86)], e, G)
                    P_ = [(-o0, a + .22, s.z(u0)), (-o1, a + .22, s.z(u0)), (-o1, c + .22, s.z(u1)), (-o0, c + .22, s.z(u1))]; nn = np.cross(np.subtract(P_[1], P_[0]), np.subtract(P_[2], P_[0])); m.quad(sl, *(P_ if nn[1] > 0 else P_[::-1])); m.cyl('dark', (-mid_, a + .9, s.z(u0)), (-mid_, c + .9, s.z(u1)), .045, 8)
                for u, y in ((-.9, PF), (s.run + .9, PF + s.up)): m.cyl('dark', (-mid_, y + .3, s.z(u)), (-mid_, y + .9, s.z(u)), .045, 8)
            for k in range(n):                          # 발판 (노란 테 · 골)
                u = -.8 + k * .4; y = yv(u + .2); a0, a1 = zz(u, u + .4); bx(m, 'edge', (e0 + .16, e1 - .16), y - .22, y, a0, a1, 'b'); [bx(m, 'esy', (o - .014, o + .014), y, y + .012, a0, a1, 'b') for o in (e0 + .185, e1 - .185)]; c0, c1 = zz(u + .37, u + .4); bx(m, 'esy', (e0 + .17, e1 - .17), y, y + .012, c0, c1, 'b'); [bx(m, 'steel', (o - .006, o + .006), y, y + .014, *zz(u + .02, u + .36), 'b') for o in np.linspace(e0 + .24, e1 - .24, 7)]
            for u, y in ((-1.3, PF), (s.run + .8, PF + s.up)): bx(m, sl, (e0 + .1, e1 - .1), y, y + .012, *zz(u, u + .5), 'b')
        bx(m, wl, (lo - .08, hi + .08), PF, s.cy, *zz(s.h1 - .05, s.h1), 'tb'); bx(m, 'frame', (s.mid - .5, s.mid + .5), PF, PF + 2.05, *zz(s.h1, s.h1 + .03), 'b')       # 계단 밑 막음벽과 창고 문
        ye = PF + s.up; end = s.run + (1.6 if s.op else 4.2); ce = s.top if s.op else ye + 2.7; ru = lambda u: ce if s.op else min(ce, s.cy + max(0, u - s.h0) * .5)
        for o, e in ((lo, 1), (hi, -1)):                # 천장 위 통로의 옆벽
            us = [s.h0, s.h0 + (ce - s.cy) / .5 if not s.op else s.h0 + .01, end]
            for u0, u1 in zip(us, us[1:]): q4(wl, o - e * .001, [(u0, s.cy), (u1, s.cy), (u1, ru(u1)), (u0, ru(u0) if not (s.op and u0 == s.h0) else s.top)], e)
        if s.op: bx(m, wl, (lo, hi), s.cy, s.top, *zz(s.h0 - .04, s.h0), 'tb')
        else:
            ur = s.h0 + (ce - s.cy) / .5
            for u0, u1 in ((s.h0, ur), (ur, end)): P_ = [(-lo, ru(u0), s.z(u0)), (-hi, ru(u0), s.z(u0)), (-hi, ru(u1), s.z(u1)), (-lo, ru(u1), s.z(u1))]; n = np.cross(np.subtract(P_[1], P_[0]), np.subtract(P_[2], P_[0])); m.quad('ceil', *(P_ if n[1] < 0 else P_[::-1]))
            for u in np.arange(s.h0 + .6, end - .6, 1.8): m.box('lamp', (-s.mid, ru(u) - .05, s.z(u)), (1.3, .04, .16))
            bx(m, st, (lo, hi), ye - .06, ye, *zz(s.run, end), 'b'); bx(m, wl, (lo, hi), ye, ce, *zz(end, end + .05), 'tb')
            f = s.d; y0, y1 = ye + 1.5, ye + 1.9; Z = s.z(end - .02); k = -f; m.quad('exit', (-s.mid - k * 1.55, y0, Z), (-s.mid + k * 1.55, y0, Z), (-s.mid + k * 1.55, y1, Z), (-s.mid - k * 1.55, y1, Z), uv=((0, 1), (1, 1), (1, 0), (0, 0)))
def station(t, open_=False):
    m, G = Mesh(), Mesh(); base(m); G.mat_('glass', '#a9c4c8', 0, .1, alpha=.22); pf, xs, hl = plats(t); q = int(hl / 10) + 1 + (hl % 10 > 0); Z0 = q * 10; W = max(pf[-1][1] if not pf[-1][3] else 0, xs[-1] + 2.8); TOP = 6.45; tile, stone = ('tile', 'stone') if not open_ else ('conc_o', 'stone_o')
    bx_ = hl; long_ = lambda a: HK if bx_ > 100 and a < 4 else HL; zcs = lambda a: (-130., -40., 40., 130.) if long_(a) > 100 else (-40., 40.)      # 긴 승강장은 계단을 네 곳에
    ST_ = [Stair((a + b) / 2 if a < 0 else s * (a + b) / 2, b - a, zc, open_) for a, b, _, _ in pf for s in ((1,) if a < 0 else (-1, 1)) if b - a > 5 for zc in zcs(a)]; H1 = [v.hole(v.h0, v.h1) for v in ST_]; H2 = [v.hole(v.t0, v.t1) for v in ST_]
    [v.draw(m, G) for v in ST_]
    if not open_:
        n = q * 2
        for i in range(n):
            z0 = -Z0 + i * 10
            bx(m, 'floor', (-W, W), -.34, -.32, z0, z0 + 10, 'blrfk'); cut(m, 'conc', -W, W, TOP, TOP + .02, z0, z0 + 10, H2, 'tlr')
            for s in (-1, 1): bx(m, 'conc', (s * W, s * (W + .02)), -.32, TOP, z0, z0 + 10, 'tbfk' + ('l' if s > 0 else 'r'))
        if t == 'G':                                    # 지선 분당: 굴 둘 사이의 벽
            for z in (-Z0, Z0): bx(m, 'conc', (-2.74, 2.74), -.32, TOP, z - .1, z + .1, 'tb')
    if t in 'DF' and not open_:                         # 네 줄 선로의 한가운데 기둥 (10 m 마다) · 받침 · 보
        bx(m, 'conc', (-.62, .62), TOP - .55, TOP, -Z0, Z0, 't')
        for z in np.arange(-Z0 + 5, Z0, 10.): bx(m, 'col', (-.40, .40), -.32, TOP - .9, z - .7, z + .7, 'tb'); bx(m, 'conc', (-.52, .52), -.32, .55, z - .85, z + .85, 'b'); bx(m, 'conc', (-.58, .58), TOP - .9, TOP - .55, z - 1.05, z + 1.05, 't')
    box_ = hl
    for (a, b, ta, tb) in pf:
        hl = min(box_, HL) if open_ else HK if box_ > 100 and a < 4 else HL
        for s in ((1,) if a < 0 else (-1, 1)):
            p, r = (a, b) if a < 0 else (s * a, s * b); lo_, hi = min(p, r), max(p, r)
            # 바닥은 점자블록 · 모서리 띠 자리를 잘라 냄 (몇 mm 띄워 겹치면 멀리서 깜빡임)
            cutx = [tuple(sorted(q)) for X, Fc, on in ([(x, f, on) if a < 0 else (s * x, s * f, on) for x, f, on in ((a, -1, ta), (b, 1, tb))]) if on for q in ((X, X - Fc * .12), (X - Fc * .75, X - Fc * 1.05))]; xs_ = sorted({lo_, hi, *[v for q in cutx for v in q]})
            for x0, x1 in zip(xs_, xs_[1:]):
                if x1 - x0 > 1e-6 and not any(q[0] - 1e-6 <= x0 and x1 <= q[1] + 1e-6 for q in cutx): bx(m, stone, (x0, x1), PF - .02, PF, -hl, hl, 'blrfk')
            for q in cutx:
                if q[1] - q[0] > .2: [bx(m, stone, q, PF - .02, PF, *sorted((e * (hl - .2), e * hl)), 'blrfk') for e in (-1, 1)]
            bx(m, 'edge' if not open_ else 'conc_o', (lo_, hi), PF - .3, PF - .06, -hl, hl, 'tb'); bx(m, 'conc' if not open_ else 'conc_o', (lo_ + .35, hi - .35), -.32, PF - .3, -hl, hl, 'tb')
            if not open_:                               # 승강장의 끝: 천장까지 막힌 벽 (뒤는 기계실) — 굴이 시작되는 곳까지 채움
                for e in (-1, 1): bx(m, 'tile', (lo_ + .12, hi - .12), -.32, TOP, *sorted((e * (hl - .02), e * Z0)), 'tb')
            tr = [(a, -1 if a > 0 else -1, ta), (b, 1, tb)]
            for x, f, on in tr:
                if not on: continue
                X, Fc = (x, f) if a < 0 else (s * x, s * f); bx(m, 'dots', tuple(sorted((X - Fc * .75, X - Fc * 1.05))), PF, PF + .006, -hl + .2, hl - .2, 'b')
                bx(m, 'steel', tuple(sorted((X, X - Fc * .12))), PF - .06, PF + .004, -hl, hl, 'b')
                sp_ = (t == 'E' and a < 4) or (t in 'CHQ' and a < 0); psd(m, G, X, Fc, hl, TOP, gates(box_) if sp_ else None)      # 특급 승강장은 넓은 문
                if t == 'E' and sp_ and f > 0: [wide(X, Fc, q, box_, m, G) for q in (-1, 1)]      # 특급이 서지 않는 면은 늘 닫힘
            mid = (lo_ + hi) / 2; w = hi - lo_
            back = None if (ta and tb) else (hi if s > 0 else lo_)       # 상대식: 뒤가 벽
            if not open_:
                cy = 4.55
                cut(m, 'ceil', lo_, hi, cy, cy + .02, -hl, hl, H1, 'tlr'); bx(m, 'ceil', (lo_, hi), cy, TOP, -hl, hl, 'tb')
                for x in ((mid - 1.6, mid + 1.6) if w > 5 else (mid,)):
                    for z in [z for z in np.arange(-hl + 1, hl - 3, 5.) if not any(h[0] - .2 < x < h[1] + .2 and h[2] < z + 3.6 and z < h[3] for h in H1)]: bx(m, 'lamp', (x - .12, x + .12), cy - .05, cy, z, z + 3.6, 't')
                if back is not None:
                    sb = np.sign(back); bx(m, 'tile', tuple(sorted((back, back - sb * .05))), PF, cy, -hl, hl, 'tb')
                    for z in np.arange(-hl + 9, hl - 6, 15.): bx(m, 'steel', tuple(sorted((back - sb * .06, back - sb * .46))), PF + .40, PF + .44, z, z + 2.2); bx(m, 'seat', tuple(sorted((back - sb * .06, back - sb * .5))), PF + .44, PF + .48, z, z + 2.2); bx(m, 'frame', tuple(sorted((back - sb * .1, back - sb * .4))), PF, PF + .4, z + .2, z + .3); bx(m, 'frame', tuple(sorted((back - sb * .1, back - sb * .4))), PF, PF + .4, z + 1.9, z + 2.0)
                    for z in (-24., 31.): bx(m, 'vend', tuple(sorted((back - sb * .06, back - sb * .8))), PF, PF + 1.85, z, z + 1.05); bx(m, 'vend2', tuple(sorted((back - sb * .8, back - sb * .82))), PF + .75, PF + 1.7, z + .1, z + .95)
            for z in np.arange(-hl + 5, hl, 10.):       # 기둥
                if any(abs(z - c) < 9 for c in zcs(a)) and w > 5 and not open_: continue
                x = mid if w > 5 else mid + s * .4
                if not open_: h_ = .56 if w > 5 else .46; bx(m, 'col', (x - h_, x + h_), PF, 4.55, z - h_, z + h_, 'tb'); bx(m, 'steel', (x - h_ - .03, x + h_ + .03), PF, PF + .22, z - h_ - .03, z + h_ + .03, 'b'); bx(m, 'conc', (x - h_ - .14, x + h_ + .14), 4.25, 4.55, z - h_ - .14, z + h_ + .14, 't')
                elif abs(z) < hl: m.cyl('steel_o', (-x, PF, z), (-x, PF + 3.6, z), .26, 14); m.cyl('steel_o', (-x, PF, z), (-x, PF + .12, z), .40, 14); [m.cyl('steel_o', (-x, PF + 3.0, z), (-(x + e * w * .42), PF + 3.95, z), .12, 8) for e in (-1, 1)]
            # 계단 · 엘리베이터
            if w > 5:
                for zc in zcs(a):
                    d = 1 if zc > 0 else -1
                    if not open_: P0 = [(-(mid + 1.6), 3.75, zc - d * 7.4), (-(mid - 1.6), 3.75, zc - d * 7.4)]; bx(m, 'frame', (mid - 1.65, mid + 1.65), 3.70, 4.2, zc - d * 7.4 - .06, zc - d * 7.4 + .06); [m.quad('exit', *(((mid * -1 - k * 1.6, 3.75, zc - d * 7.4 + k * .07), (mid * -1 + k * 1.6, 3.75, zc - d * 7.4 + k * .07), (mid * -1 + k * 1.6, 4.15, zc - d * 7.4 + k * .07), (mid * -1 - k * 1.6, 4.15, zc - d * 7.4 + k * .07))), uv=((0, 1), (1, 1), (1, 0), (0, 0))) for k in (-1, 1)]
            if open_:                                   # 지붕
                cut(m, 'roof', lo_ - .5, hi + .5, PF + 4.0, PF + 4.16, -hl, hl, H1); cut(m, 'steel_o', mid - .12, mid + .12, PF + 3.6, PF + 4.0, -hl, hl, H1)
                [bx(m, 'lamp', (mid + e * 1.2 - .07, mid + e * 1.2 + .07), PF + 3.95, PF + 4.0, z, z + 1.8, 't') for e in (-1, 1) for z in np.arange(-hl + 2, hl - 2, 6.)]
                for e in (-1, 1):                       # 승강장 끝의 난간: 기둥 · 가로대 셋 · 세로살 · 발막이 (양옆은 스크린도어 끝에 붙음)
                    zf = e * (hl - .16); xa, xb = lo_ + .29, hi - .29; nb = max(2, int(round((xb - xa) / 1.5)))
                    for u in np.linspace(xa + .04, xb - .04, nb + 1): bx(m, 'steel_o', (u - .035, u + .035), PF, PF + 1.3, zf - .035, zf + .035, 'b')
                    for y0, y1, h_ in ((1.26, 1.32, .045), (.70, .73, .02), (.12, .15, .02)): bx(m, 'steel_o', (xa, xb), PF + y0, PF + y1, zf - h_, zf + h_)
                    for u in np.arange(xa + .15, xb - .05, .15): bx(m, 'steel_o', (u - .01, u + .01), PF + .15, PF + 1.26, zf - .01, zf + .01, 'tb')
                    bx(m, 'conc_o', (xa, xb), PF, PF + .1, zf - .06, zf + .06, 'b')
                for z in np.arange(-60, 60, 20.): bx(m, 'seat', (mid - .5, mid + .5), PF + .42, PF + .47, z + 3, z + 5.4); bx(m, 'steel_o', (mid - .3, mid + .3), PF, PF + .42, z + 3.3, z + 3.5); bx(m, 'steel_o', (mid - .3, mid + .3), PF, PF + .42, z + 4.9, z + 5.1)
    hl = box_
    if open_:                                           # 선로 위 역사
        for z in (-40, 40):
            cut(m, 'conc_o', -W - 5, W + 5, 7.1, 7.7, z - 16, z + 16, H2); [bx(m, 'conc_o', (-W - 5, W + 5), 7.1, 7.7, zz, zz + .01, 'tblr') for zz in (z - 16, z + 15.99)]; bx(m, 'glaz', (-W - 4.4, W + 4.4), 7.7, 11.6, z - 15.4, z + 15.4, 'tb'); bx(m, 'roof', (-W - 6.5, W + 6.5), 11.6, 12.3, z - 17.5, z + 17.5)
            for x in np.arange(-W - 4.4, W + 4.5, (2 * W + 8.8) / 18): [bx(m, 'steel_o', (x - .07, x + .07), 7.7, 11.6, zz - .08, zz + .08, 'tb') for zz in (z - 15.42, z + 15.42)]
            for x in (-W - 4.4, W + 4.4): [bx(m, 'steel_o', (x - .08, x + .08), 7.7, 11.6, zz - .07, zz + .07, 'tb') for zz in np.arange(z - 15.4, z + 15.5, 3.08)]
            for x in (-W - 3, W + 3): [bx(m, 'conc_o', (x - .9, x + .9), -1.2, 7.1, zz - .9, zz + .9, 'tb') for zz in (z - 14, z, z + 14)]
    return m, G
def sign(i, t, open_):                                  # 역명판: 매단 판 + 벽 판 + 벽의 색 띠
    m = Mesh(); m.mat_('n', '#ffffff', 0, .5, tex=f'{I}sign/n{i + 1}.jpg', glow=.6); m.mat_('fr', '#3a4046', .3, .5, glow=.1); m.mat_('band', WALL[i % 10], 0, .4, glow=.45); pf, xs, hl = plats(t); U = ((0, 1), (1, 1), (1, 0), (0, 0))
    def bs(x, y, z, w, d):                              # 폭 w 의 판 (x 쪽을 봄 · d = 보는 쪽 부호)
        h = w / 4; m.quad('n', (x, y - h / 2, z + d * w / 2), (x, y - h / 2, z - d * w / 2), (x, y + h / 2, z - d * w / 2), (x, y + h / 2, z + d * w / 2), uv=U)
    for a, b, ta, tb in pf:
        for s in ((1,) if a < 0 else (-1, 1)):
            mid = 0 if a < 0 else s * (a + b) / 2; w = b - a
            for z in (-60, -20, 20, 60) + ((-190, -150, -100, 100, 150, 190) if hl > 100 and a < 4 else ()):      # 기둥 (10 m 마다) 의 한가운데
                y = 3.72 if not open_ else PF + 3.1; m.box('fr', (-mid, y, z), (2.7, .72, .1)); [m.quad('n', (-mid - k * 1.3, y - .325, z + k * .06), (-mid + k * 1.3, y - .325, z + k * .06), (-mid + k * 1.3, y + .325, z + k * .06), (-mid - k * 1.3, y + .325, z + k * .06), uv=U) for k in (-1, 1)]; [m.box('fr', (-mid + e, y + .6, z), (.05, .5, .05)) for e in (-1.1, 1.1)]
            e0, e1 = (a, b) if a < 0 else sorted((s * a, s * b)); on0, on1 = (ta, tb) if (a < 0 or s > 0) else (tb, ta); g0 = grade(i, e0 - EDGE) if on0 else '-'; g1 = grade(i, e1 + EDGE) if on1 else '-'      # 매단 판: 어느 쪽이 일반 · 급행 · 특급인지
            for z in (-50, -10, 10, 50) + ((-170, -110, -80, 80, 110, 170) if hl > 100 and a < 4 else ()):
                y = 3.72 if not open_ else PF + 3.1; m.box('fr', (-mid, y, z), (3.6, .74, .1)); [m.box('fr', (-mid + e, y + .6, z), (.05, .5, .05)) for e in (-1.5, 1.5)]
                for k in (-1, 1):                       # k = 판이 보는 쪽 (z) · 읽는 사람의 왼쪽 = 노선 자리 -k 쪽 … 모델 x = -자리
                    L_, R_ = (g1, g0) if k > 0 else (g0, g1); n_ = 'p' + L_ + R_
                    if n_ not in m.mat: m.mat_(n_, '#ffffff', 0, .5, tex=f'{I}sign/{n_}.jpg', glow=.75)
                    m.quad(n_, (-mid - k * 1.76, y - .33, z + k * .06), (-mid + k * 1.76, y - .33, z + k * .06), (-mid + k * 1.76, y + .33, z + k * .06), (-mid - k * 1.76, y + .33, z + k * .06), uv=U)
            if not open_:
                if not tb and a > 0:
                    x = s * b; bx(m, 'band', tuple(sorted((x - s * .05, x - s * .07))), PF + 2.62, PF + 2.92, -hl, hl)
                    for z in range(-int(hl) + 15, int(hl), 25): bs(-(x - s * .09), PF + 1.95, z, 3.2, 1 if s > 0 else -1)
                else:                                   # 섬식: 선로 건너 굴 벽에서 보이는 스크린도어 위 이름
                    for x, on, f in ((s * a if a > 0 else a, ta, -s if a > 0 else -1), (s * b if a > 0 else b, tb, s if a > 0 else 1)):
                        if False: [bs(-(x + f * .012), PF + 2.53, z, 1.3, -1 if f > 0 else 1) for z in np.arange(-50, 51, 10.)]
    # 스크린도어 머리판 (다음 역 ← 이 역 · 지난 역): 출입문마다 바로 위 · 아랫변은 문 열림 등 위
    for a, b, ta, tb in pf:
        for s in ((1,) if a < 0 else (-1, 1)):
            for x, f, on in ((a, -1, ta), (b, 1, tb)):
                if on:
                    X, Fc = (x, f) if a < 0 else (s * x, s * f); way = -1 if X + Fc * EDGE > 0 else 1; k = ('a' if way > 0 else 'b') + ('r' if -Fc * way > 0 else 'l')
                    k += grade(i, X + Fc * EDGE)
                    if 'h' + k not in m.mat: m.mat_('h' + k, '#ffffff', 0, .5, tex=f'{I}sign/h{i + 1}{k}.jpg', glow=.55)
                    for z in (DOOR if hl < 100 or a > 4 else np.array([c + d for c in range(-190, 191, 20) for d in (-7.305, 2.435)])): pl(m, 'h' + k, X - Fc * .295, Fc, PF + 2.43, PF + 2.97, z, 3.24)
    W = max(pf[-1][1] if not pf[-1][3] else 0, xs[-1] + 2.8)
    if not open_ and pf[-1][3]:                         # 바깥 선로 뒤 벽
        for s in (-1, 1): bx(m, 'band', tuple(sorted((s * (W - .02), s * (W - .04)))), 2.3, 2.7, -hl, hl); [bs(-s * (W - .06), 3.4, z, 4, 1 if s > 0 else -1) for z in range(-60, 61, 30)]
    m.save(f'{OUT}sg_{i + 1}.glb')
if __name__ == '__main__':
    import sys, concurrent.futures as cf
    if len(sys.argv) == 1:
        import subprocess as sp; ps = [sp.Popen([sys.executable, __file__, a]) for a in ('ABG', 'CD', 'E', 'FH', 'O')]; [p.wait() for p in ps]; sys.exit()
    for t in sys.argv[1].replace('O', ''):
        m, G = station(t); a = m.save(f'{OUT}st_{t}.glb'); b = G.save(f'{OUT}sg_{t}.glb'); xs, pf, lo, hl = LAY[t]; x = pf[-1]; e, f = (x[0], -1) if xs[lo] < x[0] else (x[1], 1)
        for u, e, f in [('', e, f)] + ([('f', xs[FIN[t]] + EDGE, -1)] if t in FIN else []):      # 완행 · 급행 선로의 문짝: 왼쪽 · 오른쪽 반 (열림) · c 닫힌 한 벌
            for n in 'lrc':
                lm, lg = leaves(e, f, -1 if n == 'l' else 1)
                if n == 'c': leaves(e, f, -1, lm, lg)
                lm.save(f'{OUT}ps_{t}{u}{n}.glb'); lg.save(f'{OUT}pg_{t}{u}{n}.glb')
        if t in 'CHQE':                                  # 특급 선로의 문짝: 섬식 (C · Q) 은 바깥 모서리
            wx, wf = (pf[0][0], -1) if t == 'E' else (pf[0][1], 1)
            for n in 'lrc':
                lm, lg = wide(wx, wf, -1 if n == 'l' else 1, LAY[t][3])
                if n == 'c': wide(wx, wf, -1, LAY[t][3], lm, lg)
                lm.save(f'{OUT}ps_{t}k{n}.glb'); lg.save(f'{OUT}pg_{t}k{n}.glb')
            for v, zm in (('s', 70), ('m', 95)) if LAY[t][3] > 100 else ():      # 짧은 열차 (s ITX · 특급 140 m · m KTX 8 량 200 m): 그 길이 안의 문짝만 열고 z 나머지는 닫힌 채로
                for n in 'lrz':
                    zr = (zm, 999) if n == 'z' else (0, zm); lm, lg = wide(wx, wf, -1 if n == 'l' else 1, LAY[t][3], zr=zr)
                    if n == 'z': wide(wx, wf, -1, LAY[t][3], lm, lg, zr=zr)
                    lm.save(f'{OUT}ps_{t}k{v}{n}.glb'); lg.save(f'{OUT}pg_{t}k{v}{n}.glb')
        print(t, a, b, '타는 끝', e, f)
    if sys.argv[1] != 'O': sys.exit()
    m, G = station('C', True); print('지상', m.save(OUT + 'st_O.glb'), G.save(OUT + 'sg_O.glb'))
    for i, s in enumerate(ST): sign(i, s[4], MAIN - 2 <= i < MAIN)
