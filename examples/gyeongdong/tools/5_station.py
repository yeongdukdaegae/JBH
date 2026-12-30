#!/usr/bin/env python3
"""5 단계 — 역  (python3 tools/5_station.py)  배치마다 하나 (st_A … st_F · 지상 st_O) + 역마다 역명판 (sg_1 … 30) + 여는 스크린도어 짝
원점 = 역 가운데의 노선 중심 · 레일 윗면 · +z = 공도 쪽 · 배선도의 오른쪽 (하행) = -x"""
from layout import *; from glb import Mesh
I = '../images/'; PB = I + 'pbr/'; OUT = R + '/models/'; PF = 1.13; DOOR = np.array([c + d for c in range(-50, 51, 20) for d in (-7.305, -2.435, 2.435, 7.305)])
WALL = ['#3f7f8c', '#a8573f', '#5b7f45', '#8a6aa0', '#c08a35', '#3d6ea5', '#6f8f86', '#9b5a72', '#4f8f6f', '#7a7f9b']
def base(m):
    a = lambda n, c, me, ro, **k: m.mat_(n, c, me, ro, **k)
    a('tile', '#e9e7e0', 0, .35, tex=I + 'tile.jpg', scale=4, glow=.34); a('stone', '#dcdad4', 0, .32, tex=I + 'stone.jpg', scale=2.4, glow=.30); a('dots', '#ffffff', 0, .6, tex=I + 'dots.jpg', scale=2.4, glow=.34); a('ceil', '#e6e6e2', .1, .5, tex=I + 'ceil.jpg', scale=2.4, glow=.30)
    a('lamp', '#fffaf0', 0, .4, glow=2.2); a('edge', '#4c5054', 0, .7, glow=.12); a('dark', '#26292c', 0, .8, glow=.05); a('conc', '#a5a39b', 0, .85, tex=PB + 'conc.jpg', scale=4, glow=.16); a('floor', '#a0a09c', 0, .9, tex=I + 'tfloor.jpg', scale=4, glow=.14)
    a('steel', '#c3c8cb', .55, .32, glow=.16); a('frame', '#8d9498', .5, .4, glow=.14); a('psd', '#ffffff', 0, .5, tex=I + 'sign/psd.jpg', glow=.55); a('exit', '#ffffff', 0, .5, tex=I + 'sign/exit.jpg', glow=.6); a('col', '#d6d8d6', .1, .35, glow=.26); a('seat', '#a9824f', 0, .5, glow=.2); a('vend', '#c9473a', 0, .4, glow=.35); a('vend2', '#dfe9ee', 0, .3, glow=.8); a('stair', '#8b8c8a', 0, .7, glow=.2); a('conc_o', '#c9c7bf', 0, .85, tex=PB + 'conc.jpg', nrm=PB + 'conc_n.jpg', scale=4); a('stone_o', '#cfccc4', 0, .8, tex=I + 'stone.jpg', scale=2.4); a('roof', '#eceeec', .2, .5); a('steel_o', '#e4e8ea', .3, .4); a('glaz', '#2c4552', .3, .12)
def bx(m, mat, o, y0, y1, z0, z1, skip=''): m.box(mat, (-(o[0] + o[1]) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (abs(o[1] - o[0]), y1 - y0, z1 - z0), skip)
def plats(t):                                           # (안, 바깥, 안쪽 끝이 선로인지, 바깥 끝이 선로인지)
    xs, pf, lo, hl = LAY[t]; return [(a, b, min((abs(x + EDGE - a) for x in np.r_[xs, -np.array(xs)])) < .02 if a > 0 else True, min(abs(x - EDGE - b) for x in xs) < .02) for a, b in pf], xs, hl
def psd(m, G, x, face, hl, top):                        # x = 승강장 끝 · face = 선로 쪽 (+1 바깥 · -1 안) · 유리 벽 두께 .16 은 승강장 안쪽
    c = x - face * .14; L = 66 if hl < 100 else 66; e = lambda a, b: (c + a, c + b); zs = np.r_[-L, np.sort(np.r_[DOOR - 1.05, DOOR + 1.05]), L]
    bx(m, 'frame', e(-.13, .13), PF + 2.35, PF + 2.72, -L, L); bx(m, 'frame', e(-.1, .1), PF, PF + .1, -L, L)
    for a, b in zip(zs[::2], zs[1::2]):                 # 문 사이 고정 유리
        for z in np.linspace(a, b, max(2, int(round((b - a) / 1.45)) + 1)): bx(m, 'frame', e(-.07, .07), PF + .1, PF + 2.35, z - .045, z + .045, 'tb')
        bx(m, 'frame', e(-.05, .05), PF + 1.02, PF + 1.1, a, b); bx(G, 'glass', e(-.012, .012), PF + .1, PF + 2.35, a, b, 'tbfk')
    for z in np.arange(-L, L - .1, 5.):                 # 위 판의 안내 띠 (승강장 쪽)
        q = c - face * .135; s = -face; P4 = [(-q, PF + 2.37, z), (-q, PF + 2.37, z + 5), (-q, PF + 2.70, z + 5), (-q, PF + 2.70, z)]; n = np.cross(np.subtract(P4[1], P4[0]), np.subtract(P4[2], P4[0])); fl = n[0] * (-s) > 0; P4 = P4 if fl else P4[::-1]; m.quad('psd', *P4, uv=((0, 1), (1, 1), (1, 0), (0, 0)) if fl else ((1, 0), (0, 0), (0, 1), (1, 1))) if False else m.quad('psd', *P4, uv=[(((p[2] - z) / 5) if s * 1 > 0 else 1 - (p[2] - z) / 5, 0 if p[1] > PF + 2.6 else 1) for p in P4])
def leaves(x, face, sgn):                               # 여는 문짝 (모든 문의 한쪽) — 열면 ±z 로 1 m
    m = Mesh(); m.mat_('frame', '#9aa1a5', .5, .4, glow=.16); G = Mesh(); G.mat_('glass', '#bcd0d4', 0, .1, alpha=.28); c = x - face * .02
    for z in DOOR:
        a, b = (z - 1.03, z - .005) if sgn < 0 else (z + .005, z + 1.03); e = lambda p, q: (c + p, c + q)
        for u, v in ((a, a + .07), (b - .07, b)): bx(m, 'frame', e(-.03, .03), PF + .02, PF + 2.34, u, v, 'tb')
        for y0, y1 in ((.02, .16), (2.24, 2.34)): bx(m, 'frame', e(-.03, .03), PF + y0, PF + y1, a, b)
        bx(G, 'glass', e(-.008, .008), PF + .16, PF + 2.24, a, b, 'tbfk')
    return m, G
def station(t, open_=False):
    m, G = Mesh(), Mesh(); base(m); G.mat_('glass', '#a9c4c8', 0, .1, alpha=.22); pf, xs, hl = plats(t); q = int(hl / 10) + 1 + (hl % 10 > 0); Z0 = q * 10; W = max(pf[-1][1] if not pf[-1][3] else 0, xs[-1] + 2.8); TOP = 6.45; tile, stone = ('tile', 'stone') if not open_ else ('conc_o', 'stone_o')
    if not open_:
        n = q * 2
        for i in range(n):
            z0 = -Z0 + i * 10
            bx(m, 'floor', (-W, W), -.34, -.32, z0, z0 + 10, 'blrfk'); bx(m, 'conc', (-W, W), TOP, TOP + .02, z0, z0 + 10, 'tlrfk')
            for s in (-1, 1): bx(m, 'conc', (s * W, s * (W + .02)), -.32, TOP, z0, z0 + 10, 'tbfk' + ('l' if s > 0 else 'r'))
        if t == 'G':                                    # 지선 분당: 굴 둘 사이의 벽
            for z in (-Z0, Z0): bx(m, 'conc', (-2.74, 2.74), -.32, TOP, z - .1, z + .1, 'tb')
    for (a, b, ta, tb) in pf:
        for s in ((1,) if a < 0 else (-1, 1)):
            p, r = (a, b) if a < 0 else (s * a, s * b); lo_, hi = min(p, r), max(p, r)
            bx(m, stone, (lo_, hi), PF - .02, PF, -hl, hl, 'blrfk'); bx(m, 'edge' if not open_ else 'conc_o', (lo_, hi), PF - .3, PF - .001, -hl, hl, 'tb'); bx(m, 'conc' if not open_ else 'conc_o', (lo_ + .35, hi - .35), -.32, PF - .3, -hl, hl, 'tb')
            tr = [(a, -1 if a > 0 else -1, ta), (b, 1, tb)]
            for x, f, on in tr:
                if not on: continue
                X, Fc = (x, f) if a < 0 else (s * x, s * f); bx(m, 'dots', tuple(sorted((X - Fc * .75, X - Fc * 1.05))), PF, PF + .006, -hl + .2, hl - .2, 'b')
                bx(m, 'steel', tuple(sorted((X, X - Fc * .12))), PF - .06, PF + .004, -hl, hl, 'b')
                if a > 0 or t == 'G': psd(m, G, X, Fc, hl, TOP)
                elif not open_:                         # 특급 승강장: 낮은 울타리
                    for z in np.arange(-hl + 6, hl - 12, 14.): bx(m, 'steel', tuple(sorted((X - Fc * .5, X - Fc * .56))), PF + 1.0, PF + 1.07, z, z + 8); [bx(m, 'steel', tuple(sorted((X - Fc * .5, X - Fc * .56))), PF, PF + 1.0, zz, zz + .06) for zz in np.arange(z, z + 8.1, 2)]
            mid = (lo_ + hi) / 2; w = hi - lo_
            back = None if (ta and tb) else (hi if s > 0 else lo_)       # 상대식: 뒤가 벽
            if not open_:
                cy = 4.55
                bx(m, 'ceil', (lo_, hi), cy, TOP, -hl, hl, 't')
                for x in ((mid - 1.6, mid + 1.6) if w > 5 else (mid,)):
                    for z in np.arange(-hl + 1, hl - 3, 5.): bx(m, 'lamp', (x - .12, x + .12), cy - .05, cy, z, z + 3.6, 't')
                if back is not None:
                    sb = np.sign(back); bx(m, 'tile', tuple(sorted((back, back - sb * .05))), PF, cy, -hl, hl, 'tb')
                    for z in np.arange(-hl + 9, hl - 6, 15.): bx(m, 'steel', tuple(sorted((back - sb * .06, back - sb * .46))), PF + .40, PF + .44, z, z + 2.2); bx(m, 'seat', tuple(sorted((back - sb * .06, back - sb * .5))), PF + .44, PF + .48, z, z + 2.2); bx(m, 'frame', tuple(sorted((back - sb * .1, back - sb * .4))), PF, PF + .4, z + .2, z + .3); bx(m, 'frame', tuple(sorted((back - sb * .1, back - sb * .4))), PF, PF + .4, z + 1.9, z + 2.0)
                    for z in (-24., 31.): bx(m, 'vend', tuple(sorted((back - sb * .06, back - sb * .8))), PF, PF + 1.85, z, z + 1.05); bx(m, 'vend2', tuple(sorted((back - sb * .8, back - sb * .82))), PF + .75, PF + 1.7, z + .1, z + .95)
            for z in np.arange(-hl + 5, hl, 10.):       # 기둥
                if abs(abs(z) - 40) < 9 and w > 5 and not open_: continue
                x = mid if w > 5 else mid + s * .4
                if not open_: bx(m, 'col', (x - .38, x + .38), PF, 4.55, z - .38, z + .38, 'tb'); bx(m, 'steel', (x - .40, x + .40), PF, PF + .15, z - .4, z + .4, 'b')
                elif abs(z) < 80: m.cyl('steel_o', (-x, PF, z), (-x, PF + 3.6, z), .17, 12); [m.cyl('steel_o', (-x, PF + 3.0, z), (-(x + e * w * .42), PF + 3.95, z), .08, 8) for e in (-1, 1)]
            # 계단 · 엘리베이터
            if w > 5:
                for zc in (-40., 40.):
                    d = 1 if zc > 0 else -1; hw = min(1.7, w / 2 - 1.9); top = 4.55 if not open_ else 5.2; n = 14
                    for i in range(n): z = zc - d * 6 + d * i * 12 / n; y = PF + (i + 1) * (top - PF) / n; bx(m, 'stair' if not open_ else 'conc_o', (mid - hw, mid + hw), PF, y, min(z, z + d * 12 / n), max(z, z + d * 12 / n), 'b')
                    for e in (-1, 1): bx(m, 'steel' if not open_ else 'steel_o', tuple(sorted((mid + e * hw, mid + e * (hw + .1)))), PF, PF + 1.05, zc - 6, zc + 6); bx(G, 'glass', tuple(sorted((mid + e * (hw + .03), mid + e * (hw + .06)))), PF + 1.05, top, zc - 6, zc + 6, 'tb')
                    if not open_: P0 = [(-(mid + 1.6), 3.75, zc - d * 6.4), (-(mid - 1.6), 3.75, zc - d * 6.4)]; bx(m, 'frame', (mid - 1.65, mid + 1.65), 3.70, 4.2, zc - d * 6.4 - .06, zc - d * 6.4 + .06); [m.quad('exit', *(((mid * -1 - k * 1.6, 3.75, zc - d * 6.4 + k * .07), (mid * -1 + k * 1.6, 3.75, zc - d * 6.4 + k * .07), (mid * -1 + k * 1.6, 4.15, zc - d * 6.4 + k * .07), (mid * -1 - k * 1.6, 4.15, zc - d * 6.4 + k * .07))), uv=((0, 1), (1, 1), (1, 0), (0, 0))) for k in (-1, 1)]
            if open_:                                   # 지붕
                bx(m, 'roof', (lo_ - .5, hi + .5), PF + 4.0, PF + 4.16, -80, 80); bx(m, 'steel_o', (mid - .12, mid + .12), PF + 3.6, PF + 4.0, -80, 80)
                [bx(m, 'lamp', (mid + e * 1.2 - .07, mid + e * 1.2 + .07), PF + 3.95, PF + 4.0, z, z + 1.8, 't') for e in (-1, 1) for z in np.arange(-78, 78, 6.)]
                for z in np.arange(-70, 70, 20.): bx(m, 'seat', (mid - .5, mid + .5), PF + .42, PF + .47, z + 3, z + 5.4); bx(m, 'steel_o', (mid - .3, mid + .3), PF, PF + .42, z + 3.3, z + 3.5); bx(m, 'steel_o', (mid - .3, mid + .3), PF, PF + .42, z + 4.9, z + 5.1)
    if open_:                                           # 선로 위 역사
        for z in (-40, 40):
            bx(m, 'conc_o', (-W - 5, W + 5), 7.1, 7.7, z - 16, z + 16); bx(m, 'glaz', (-W - 4.4, W + 4.4), 7.7, 11.6, z - 15.4, z + 15.4, 'tb'); bx(m, 'roof', (-W - 6.5, W + 6.5), 11.6, 12.3, z - 17.5, z + 17.5)
            for x in np.arange(-W - 4.4, W + 4.5, (2 * W + 8.8) / 18): [bx(m, 'steel_o', (x - .07, x + .07), 7.7, 11.6, zz - .08, zz + .08, 'tb') for zz in (z - 15.42, z + 15.42)]
            for x in (-W - 4.4, W + 4.4): [bx(m, 'steel_o', (x - .08, x + .08), 7.7, 11.6, zz - .07, zz + .07, 'tb') for zz in np.arange(z - 15.4, z + 15.5, 3.08)]
            for x in (-W - 3, W + 3): [bx(m, 'conc_o', (x - .6, x + .6), -1.2, 7.1, zz - .6, zz + .6, 'tb') for zz in (z - 14, z, z + 14)]
    return m, G
def sign(i, t, open_):                                  # 역명판: 매단 판 + 벽 판 + 벽의 색 띠
    m = Mesh(); m.mat_('n', '#ffffff', 0, .5, tex=f'{I}sign/n{i + 1}.jpg', glow=.6); m.mat_('fr', '#3a4046', .3, .5, glow=.1); m.mat_('band', WALL[i % 10], 0, .4, glow=.45); pf, xs, hl = plats(t); U = ((0, 1), (1, 1), (1, 0), (0, 0))
    def bs(x, y, z, w, d):                              # 폭 w 의 판 (x 쪽을 봄 · d = 보는 쪽 부호)
        h = w / 4; m.quad('n', (x, y - h / 2, z + d * w / 2), (x, y - h / 2, z - d * w / 2), (x, y + h / 2, z - d * w / 2), (x, y + h / 2, z + d * w / 2), uv=U)
    for a, b, ta, tb in pf:
        for s in ((1,) if a < 0 else (-1, 1)):
            mid = 0 if a < 0 else s * (a + b) / 2; w = b - a
            for z in (-60, -20, 20, 60) if hl > 100 else (-55, -18, 18, 55):
                y = 3.72 if not open_ else PF + 3.1; m.box('fr', (-mid, y, z), (2.7, .72, .1)); [m.quad('n', (-mid - k * 1.3, y - .325, z + k * .06), (-mid + k * 1.3, y - .325, z + k * .06), (-mid + k * 1.3, y + .325, z + k * .06), (-mid - k * 1.3, y + .325, z + k * .06), uv=U) for k in (-1, 1)]; [m.box('fr', (-mid + e, y + .6, z), (.05, .5, .05)) for e in (-1.1, 1.1)]
            if not open_:
                if not tb and a > 0:
                    x = s * b; bx(m, 'band', tuple(sorted((x - s * .05, x - s * .07))), PF + 2.62, PF + 2.92, -hl, hl)
                    for z in range(-int(hl) + 15, int(hl), 25): bs(-(x - s * .09), PF + 1.95, z, 3.2, 1 if s > 0 else -1)
                else:                                   # 섬식: 선로 건너 굴 벽에서 보이는 스크린도어 위 이름
                    for x, on, f in ((s * a if a > 0 else a, ta, -s if a > 0 else -1), (s * b if a > 0 else b, tb, s if a > 0 else 1)):
                        if on and a > 0: [bs(-(x + f * .012), PF + 2.53, z, 1.3, -1 if f > 0 else 1) for z in np.arange(-50, 51, 10.)]
    W = max(pf[-1][1] if not pf[-1][3] else 0, xs[-1] + 2.8)
    if not open_ and pf[-1][3]:                         # 바깥 선로 뒤 벽
        for s in (-1, 1): bx(m, 'band', tuple(sorted((s * (W - .02), s * (W - .04)))), 2.3, 2.7, -hl, hl); [bs(-s * (W - .06), 3.4, z, 4, 1 if s > 0 else -1) for z in range(-90, 91, 30)]
    m.save(f'{OUT}sg_{i + 1}.glb')
if __name__ == '__main__':
    import sys, concurrent.futures as cf
    if len(sys.argv) == 1:
        import subprocess as sp; ps = [sp.Popen([sys.executable, __file__, a]) for a in ('ABG', 'CD', 'EF', 'O')]; [p.wait() for p in ps]; sys.exit()
    for t in sys.argv[1].replace('O', ''):
        m, G = station(t); a = m.save(f'{OUT}st_{t}.glb'); b = G.save(f'{OUT}sg_{t}.glb'); xs, pf, lo, hl = LAY[t]; x = pf[-1]; e, f = (x[0], -1) if xs[lo] < x[0] else (x[1], 1)
        for s, n in ((-1, 'l'), (1, 'r')): lm, lg = leaves(e, f, s); lm.save(f'{OUT}ps_{t}{n}.glb'); lg.save(f'{OUT}pg_{t}{n}.glb')
        print(t, a, b, '타는 끝', e, f)
    if sys.argv[1] != 'O': sys.exit()
    m, G = station('C', True); print('지상', m.save(OUT + 'st_O.glb'), G.save(OUT + 'sg_O.glb'))
    for i, s in enumerate(ST): sign(i, s[4], MAIN - 2 <= i < MAIN)
