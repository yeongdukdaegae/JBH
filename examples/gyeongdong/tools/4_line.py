#!/usr/bin/env python3
"""4 단계 — 선로 · 굴 · 다리 토막 (160 m 씩 models/tn/t{k}.glb)   (python3 tools/4_line.py)
원점 = 토막 가운데 번호의 노선 중심 · 레일 윗면 · 굴 벽은 등불 밝기를 구운 그림이 스스로 빛남"""
from layout import *; from glb import Mesh; from surface import kinds; import concurrent.futures as cf, sys
C = 16; OUT = R + '/models/tn/'; I = '../../images/'; PB = '../../images/pbr/'; K, Q, G0 = kinds(); W = half(); TR = tracks()
BOX = {}                                               # 역 상자가 차지하는 칸 (벽 · 바닥은 역 모델이 그림)
for i, (g, s) in enumerate(zip(SG, ST)): q = int(LAY[s[4]][3] / 10) + 1 + (LAY[s[4]][3] % 10 > 0); BOX[i] = (g - q, g + q)
INB = np.zeros(N, bool); [INB.__setitem__(np.s_[a:b], True) for a, b in BOX.values()]
SIDE = [[] for _ in range(N)]                          # 번호마다 선로 자리 (양쪽)
for g0, o, i, j in TR: [SIDE[g0 + k].append(v) for k, v in enumerate(o) if g0 + k < N]
INB[NM:TW0] = True                                     # 지선의 첫머리는 본선 굴 안 (벽은 본선이 그림)
gaps = []
for g in range(N): v = np.unique(np.round(np.array([x for q in SIDE[g] for x in (q, -q)] or [0.]), 2)); d = np.diff(v); gaps.append([(v[i] + v[i + 1]) / 2 for i in np.nonzero(d >= 4.1)[0]])
def prof(w):                                           # 굴 안쪽 반쪽 단면 (밖 → 꼭대기) — 좁으면 아치 · 넓으면 상자
    if w < 7.3: a = np.linspace(0, np.pi / 2, 8); return np.r_[[[w, -.32]], np.stack([w * np.cos(a) ** .86, 2.6 + (4.1 + (w - 4.9) * .3) * np.sin(a)], 1)]
    t = np.linspace(w - 1.2, 0, 6); return np.array([[w, -.32], [w, 2.6], [w, 5.9], [w - .5, 6.4], [w - 1.2, 6.45]] + [[x, 6.45] for x in t[1:-2]] + [[0, 6.45]])
CH = [(a, min(a + C, e)) for s0, e in ((0, NM - 1), (NM, N - 1)) for a in range(s0, e, C)]
def chunk(k):
    a, b = CH[k]; c = min(a + C // 2, N - 1); O = np.array([P[c, 0], H[c], P[c, 1]]); m = Mesh()
    m.mat_('tube', '#ffffff', 0, .9, I + 'tube.jpg', glow=.9); m.mat_('slab', '#d8d8d4', 0, .85, I + 'slab.jpg', glow=.16); m.mat_('floor', '#b4b4b0', 0, .9, I + 'tfloor.jpg', scale=4, glow=.12); m.mat_('rail', '#9a938c', .75, .36, glow=.03); m.mat_('rust', '#6b4a38', .1, .8, glow=.03)
    m.mat_('bar', '#5a5e62', .4, .5, glow=.05); m.mat_('lamp', '#fff6e0', 0, .4, glow=3.); m.mat_('conc', '#c4c2ba', 0, .85, PB + 'conc.jpg', nrm=PB + 'conc_n.jpg', scale=4, double=True); m.mat_('conc_u', '#a8a69e', 0, .85, PB + 'conc.jpg', scale=4, glow=.14)
    m.mat_('bal', '#ffffff', 0, .95, PB + 'ballast.jpg', nrm=PB + 'ballast_n.jpg', scale=3.5); m.mat_('sleep', '#b9b6ae', 0, .85); m.mat_('pole', '#8d9396', .5, .45); m.mat_('wire', '#3c3a38', .5, .5, double=True); m.mat_('ins', '#7a4a3a', 0, .4); m.mat_('grn', '#4d7a5c', .2, .5, double=True)
    def pt(g, o, y): return np.array([P[g, 0] + RT[g, 0] * o, H[g] + y, P[g, 1] + RT[g, 1] * o]) - O
    def face(mat, A, B, C_, D_, look, uv=None):        # look = 바라보는 쪽의 한 점 → 겉면이 그쪽을 봄
        n = np.cross(B - A, C_ - A); f = n @ (look - (A + C_) / 2) >= 0; q = (A, B, C_, D_) if f else (D_, C_, B, A); u = uv if (uv is None or f) else uv[::-1]; m.quad(mat, *q, uv=u)
    def strip(mat, g, o0, o1, y0, y1, up, uv=None, p0=None): face(mat, pt(g, o0[0], y0[0]), pt(g, o0[1], y0[1]), pt(g + 1, o1[1], y1[1]), pt(g + 1, o1[0], y1[0]), up, uv)
    U4 = ((0, 0), (0, 1), (1, 1), (1, 0))
    for g in range(a, b):
        und = K[g] >= 2; cen = pt(g, 0, 3.)
        tw = TW0 <= g < TW1
        if tw:                                         # 따로 가는 외줄 굴 둘
            u0, u1 = SIDE[g][0], SIDE[g + 1][0]; Pt = [(2.9, -.32), (2.9, 1.), (2.9, 2.6), (2.9, 4.2), (2.9, 6.45), (0, 6.45)]; V = [1, .845, .66, .47, .25, .08]
            for s in (-1, 1):
                for e in (-1, 1):
                    for i in range(5): strip('tube', g, (s * u0 + e * Pt[i][0], s * u0 + e * Pt[i + 1][0]), (s * u1 + e * Pt[i][0], s * u1 + e * Pt[i + 1][0]), (Pt[i][1], Pt[i + 1][1]), (Pt[i][1], Pt[i + 1][1]), pt(g, s * u0, 3.), ((0, V[i]), (0, V[i + 1]), (1, V[i + 1]), (1, V[i])))
                strip('floor', g, (s * u0 - 2.9, s * u0 + 2.9), (s * u1 - 2.9, s * u1 + 2.9), (-.32, -.32), (-.32, -.32), pt(g, 0, 9))
        if g == C1:                                    # 넓은 굴이 끝나고 셋으로 갈라지는 벽
            for s in (-1, 1): face('conc_u', pt(g, s * W[g], -.32), pt(g, s * (OUTB - 2.9), -.32), pt(g, s * (OUTB - 2.9), 6.5), pt(g, s * W[g], 6.5), pt(g - 1, 0, 3))
        if und and not INB[g] and not tw:
            WN = W[g] if g + 1 == C1 else W[g + 1]; p, q = prof(W[g]), prof(WN); n = max(len(p), len(q))
            if len(p) != len(q): p, q = prof(max(W[g], 7.31)), prof(max(WN, 7.31))
            L = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]; L = np.where(p[:, 1] < 6.4, np.clip((p[:, 1] + .32) / 8.6, 0, .78), .78 + (1 - p[:, 0] / max(p[0, 0], 1)) * .2)
            for s in (-1, 1):
                for i in range(len(p) - 1): strip('tube', g, (s * p[i, 0], s * p[i + 1, 0]), (s * q[i, 0], s * q[i + 1, 0]), (p[i, 1], p[i + 1, 1]), (q[i, 1], q[i + 1, 1]), cen, ((0, 1 - L[i]), (0, 1 - L[i + 1]), (1, 1 - L[i + 1]), (1, 1 - L[i])))
                w0, w1 = W[g], WN
                if w0 < 12: strip('conc_u', g, (s * w0, s * (w0 - .85)), (s * w1, s * (w1 - .85)), (.55, .55), (.55, .55), pt(g, 0, 9)); strip('conc_u', g, (s * (w0 - .85), s * (w0 - .85)), (s * (w1 - .85), s * (w1 - .85)), (-.32, .55), (-.32, .55), cen)      # 옆 통로
            strip('floor', g, (-W[g], W[g]), (-WN, WN), (-.32, -.32), (-.32, -.32), pt(g, 0, 9))
        if und:
            for x in gaps[g]:                          # 기둥 (선로 사이가 넓은 곳 · 역 안은 승강장이 있는 곳만 뺌)
                if W[g] < 7.3 or INB[g] or tw or (J0 <= g < C1 + 2): continue
                f = np.arctan2(D[g, 0], D[g, 1]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]])
                for z in (2.5, 7.5): c0 = pt(g, x, 3.05) * (1 - z / 10) + pt(g + 1, x, 3.05) * z / 10; m.box('conc_u', c0, (.42, 6.8, .7), 'tb', Rm)
        elif not INB[g] or True:
            y = -.36; wb, wc = W[g] - 1.5, W[g + 1] - 1.5
            if K[g] == 0 or K[g] == 1:
                strip('bal', g, (-wb, wb), (-wc, wc), (y, y), (y, y), pt(g, 0, 9))
                for s in (-1, 1): strip('bal', g, (s * wb, s * (wb + 1.1)), (s * wc, s * (wc + 1.1)), (y, -1.05), (y, -1.05), pt(g, s * (wb + 9), 6))
            if K[g] == 1:                              # 고가: 상판 · 난간 · 상자보
                for s in (-1, 1):
                    e, f_ = wb + 1.9, wc + 1.9; strip('conc', g, (s * e, s * e), (s * f_, s * f_), (-2.1, .75), (-2.1, .75), pt(g, s * 50, 0)); strip('conc', g, (s * (e - .25), s * (e - .25)), (s * (f_ - .25), s * (f_ - .25)), (-1.05, .75), (-1.05, .75), cen); strip('conc', g, (s * e, s * (e - .25)), (s * f_, s * (f_ - .25)), (.75, .75), (.75, .75), pt(g, 0, 30)); strip('conc', g, (s * e, s * 2.9), (s * f_, s * 2.9), (-2.1, -2.4), (-2.1, -2.4), pt(g, 0, -40)); strip('conc', g, (s * 2.9, s * 2.4), (s * 2.9, s * 2.4), (-2.4, -4.1), (-2.4, -4.1), pt(g, s * 40, -9))
                strip('conc', g, (-2.4, 2.4), (-2.4, 2.4), (-4.1, -4.1), (-4.1, -4.1), pt(g, 0, -40)); strip('conc', g, (-W[g] - .2, W[g] + .2), (-W[g + 1] - .2, W[g + 1] + .2), (-1.05, -1.05), (-1.05, -1.05), pt(g, 0, 30))
                if g % 4 == 0 and Q[g] < -4.6:
                    f = np.arctan2(D[g, 0], D[g, 1]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]]); h = -Q[g] + 2; m.box('conc', pt(g, 0, -4.75), (6.4, 1.3, 2.4), 't', Rm); [m.cyl('conc', pt(g, x, -h - 2), pt(g, x, -5.3), .85, 12, cap=False) for x in (-1.9, 1.9)]
    # 선로 가닥
    for ti, (g0, o, i, j) in enumerate(TR):
        for g in range(max(a, g0), min(b, g0 + len(o) - 1)):
            und = K[g] >= 2; x0, x1 = o[g - g0], o[g - g0 + 1]
            for s in (-1, 1):
                u, v = s * x0, s * x1; d = -.004 * (j + 1 if i >= 0 else 0)
                if und: strip('slab', g, (u - 1.3, u + 1.3), (v - 1.3, v + 1.3), (-.17 + d,) * 2, (-.17 + d,) * 2, pt(g, 0, 9), U4); [strip('slab', g, (u + e, u + e), (v + e, v + e), (-.32, -.17 + d), (-.32, -.17 + d), pt(g, u + e * 9, 1), ((0, .1), (0, 0), (1, 0), (1, .1))) for e in (-1.3, 1.3)]
                else:
                    f = np.arctan2(D[g, 0], D[g, 1]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]])
                    for t in range(16): z = (t + .5) / 16; m.box('sleep', pt(g, u, -.27 + d) * (1 - z) + pt(g + 1, v, -.27 + d) * z, (2.4, .2, .26), 'b', Rm)
                for e in (-.7525, .7525):
                    for (h0, h1), hh in (((-.036, .036), (0, 0)),): strip('rail', g, (u + e + h0, u + e + h1), (v + e + h0, v + e + h1), hh, hh, pt(g, 0, 9))
                    for h0 in (-1, 1): strip('rust', g, (u + e + h0 * .036, u + e + h0 * .03), (v + e + h0 * .036, v + e + h0 * .03), (0, -.17), (0, -.17), pt(g, u + e + h0 * 5, 0))
                y = 5.22                                # 전차선: 굴 = 강체 · 밖 = 줄
                if und:
                    strip('bar', g, (u - .05, u + .05), (v - .05, v + .05), (y, y), (y, y), pt(g, u, 0)); [strip('bar', g, (u + e, u + e), (v + e, v + e), (y, y + .12), (y, y + .12), pt(g, u + e * 60, 5)) for e in (-.05, .05)]
                    if g % 1 == 0: m.box('bar', pt(g, u, 5.72), (.06, .8, .06), 'tb'); m.box('ins', pt(g, u, 5.45), (.14, .16, .14), '')
                else:
                    for h0, h1 in ((y, y), ): strip('wire', g, (u - .012, u + .012), (v - .012, v + .012), (h0, h0), (h1, h1), pt(g, u, 0)); strip('wire', g, (u, u), (v, v), (h0, h0 + .02), (h1, h1 + .02), pt(g, 90, 5))
                    ph = lambda q: 1.25 - .95 * (1 - (2 * ((q % 5) / 5.) - 1) ** 2); strip('wire', g, (u, u), (v, v), (y + ph(g), y + ph(g) + .025), (y + (ph(g + 1) if (g + 1) % 5 else 1.25), y + (ph(g + 1) if (g + 1) % 5 else 1.25) + .025), pt(g, 90, 5)); q = ph(g + .5); c0 = (pt(g, u, y) + pt(g + 1, v, y)) / 2; m.box('wire', c0 + [0, q / 2, 0], (.012, q, .012), 'tb')
    for g in range(a, b):                              # 전주 (50 m)
        if K[g] < 2 and g % 5 == 0:
            xs = max(SIDE[g] or [2.1]); w = max(W[g] + .1, xs + 2.6); f = np.arctan2(D[g, 0], D[g, 1]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]])
            if INB[g]: continue
            for s in (-1, 1):
                m.cyl('pole', pt(g, s * w, -1.3), pt(g, s * w, 7.4), .16, 10, .13); m.cyl('ins', pt(g, s * (w - .1), 7.0), pt(g, s * (w - .55), 6.92), .06, 6)
                if w < 6: m.cyl('pole', pt(g, s * (w - .5), 6.9), pt(g, s * xs, 6.47), .03, 6); m.cyl('pole', pt(g, s * (w - .1), 5.75), pt(g, s * (xs + .1), 6.4), .03, 6); m.cyl('pole', pt(g, s * (w - .4), 5.85), pt(g, s * xs, 5.27), .02, 6)
            if w >= 6:
                for y in (7.3, 6.75): m.cyl('pole', pt(g, -w, y), pt(g, w, y), .05, 6)
                n = int(2 * w / 1.4); [m.cyl('pole', pt(g, -w + 2 * w * i / n, 6.75), pt(g, -w + 2 * w * (i + 1) / n, 7.3) if i % 2 == 0 else pt(g, -w + 2 * w * (i + 1) / n, 7.3), .025, 4, cap=False) for i in range(n)]
    return m.save(f'{OUT}t{k}.glb'), O.round(3).tolist()
if __name__ == '__main__':
    n = len(CH); ks = [int(x) for x in sys.argv[1:]] or range(n)
    with cf.ProcessPoolExecutor(4) as ex: r = list(ex.map(chunk, ks, chunksize=4))
    if len(sys.argv) == 1: json.dump([v for (_, o), (a, b) in zip(r, CH) for v in [a, b] + o], open(R + '/data/chunks.json', 'w'))
    print('토막', len(r), '삼각형 평균', int(np.mean([t for t, _ in r])), '최대', max(t for t, _ in r), 'MB', sum(os.path.getsize(OUT + f) for f in os.listdir(OUT)) / 1e6)
