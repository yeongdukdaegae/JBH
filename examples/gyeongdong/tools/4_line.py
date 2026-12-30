#!/usr/bin/env python3
"""4 단계 — 선로 · 굴 · 다리 토막 (160 m 씩 models/tn/t{k}.glb)   (python3 tools/4_line.py)
원점 = 토막 가운데 번호의 노선 중심 · 레일 윗면 · 굴 벽은 등불 밝기를 구운 그림이 스스로 빛남"""
from layout import *; from glb import Mesh; from surface import kinds; import concurrent.futures as cf, sys
C = 16; BW = 1.75; OUT = R + '/models/tn/'; I = '../../images/'; PB = '../../images/pbr/'; K, Q, G0 = kinds(); W = half(); TR = tracks()
BOX = {}                                               # 역 상자가 차지하는 칸 (벽 · 바닥은 역 모델이 그림)
for i, (g, s) in enumerate(zip(SG, ST)): q = int(LAY[s[4]][3] / 10) + 1 + (LAY[s[4]][3] % 10 > 0); BOX[i] = (g - q, g + q)
INB = np.zeros(N, bool); [INB.__setitem__(np.s_[a:b], True) for a, b in BOX.values()]
SIDE = [[] for _ in range(N)]                          # 번호마다 선로 자리 (양쪽)
for g0, o, i, j in TR: [SIDE[g0 + k].append(v) for k, v in enumerate(o) if g0 + k < N]
INB[NM:TW0] = True                                     # 지선의 첫머리는 본선 굴 안 (벽은 본선이 그림)
gaps = []
for g in range(N): v = np.unique(np.round(np.array([x for q in SIDE[g] for x in (q, -q)] or [0.]), 2)); d = np.diff(v); gaps.append([(v[i] + v[i + 1]) / 2 for i in np.nonzero(d >= 4.1)[0]])
LEAD = [{} for _ in range(N)]                          # 번호마다 가닥 → (이웃 가닥과의 사이 앞 · 뒤, 묶음의 범위) — 2.6 m 안쪽으로 붙은 가닥은 한 분기기로 보고 판과 침목을 함께 씀
for g in range(N): LEAD[g] = []
for ti, (g0, o, i, j) in enumerate(TR): [LEAD[g0 + k].append((float(o[k] + o[k + 1]) / 2, ti, float(o[k]), float(o[k + 1]))) for k in range(len(o) - 1) if g0 + k < N]
def groups(q):
    q = sorted(q); out = {}; grp = []
    for e in q + [None]:
        if grp and (e is None or e[0] - grp[-1][0] > 2.6):
            lo, hi = (min(x[2] for x in grp), min(x[3] for x in grp)), (max(x[2] for x in grp), max(x[3] for x in grp))
            for n, x in enumerate(grp): out[x[1]] = (n, len(grp), lo, hi, (x[2] - grp[n - 1][2], x[3] - grp[n - 1][3]) if n else (9., 9.))
            grp = []
        if e: grp.append(e)
    return out
LEAD = [groups(q) for q in LEAD]
def prof(w):                                           # 굴 안쪽 반쪽 단면 (밖 → 꼭대기) — 좁으면 아치 · 넓으면 상자
    if w < 7.3: a = np.linspace(0, np.pi / 2, 8); return np.r_[[[w, -.32]], np.stack([w * np.cos(a) ** .86, 2.6 + (4.1 + (w - 4.9) * .3) * np.sin(a)], 1)]
    t = np.linspace(w - 1.2, 0, 6); return np.array([[w, -.32], [w, 2.6], [w, 5.9], [w - .5, 6.4], [w - 1.2, 6.45]] + [[x, 6.45] for x in t[1:-2]] + [[0, 6.45]])
CH = [(a, min(a + C, e)) for s0, e in ((0, NM - 1), (NM, N - 1)) for a in range(s0, e, C)]
def chunk(k):
    a, b = CH[k]; c = min(a + C // 2, N - 1); O = np.array([P[c, 0], H[c], P[c, 1]]); m = Mesh()
    m.mat_('tube', '#ffffff', 0, .9, I + 'tube.jpg', glow=.9); m.mat_('slab', '#e6e5e0', 0, .85, I + 'slab.jpg', glow=.16); m.mat_('floor', '#b4b4b0', 0, .9, I + 'tfloor.jpg', scale=4, glow=.12); m.mat_('rail', '#9a938c', .75, .36, glow=.03); m.mat_('rust', '#6b4a38', .1, .8, glow=.03)
    m.mat_('bar', '#5a5e62', .4, .5, glow=.05); m.mat_('lamp', '#fff6e0', 0, .4, glow=3.); m.mat_('conc', '#c4c2ba', 0, .85, PB + 'conc.jpg', nrm=PB + 'conc_n.jpg', scale=4, double=True); m.mat_('conc_u', '#a8a69e', 0, .85, PB + 'conc.jpg', scale=4, glow=.14)
    m.mat_('bal', '#ffffff', 0, .95, PB + 'ballast.jpg', nrm=PB + 'ballast_n.jpg', scale=3.5); m.mat_('sleep', '#b9b6ae', 0, .85); m.mat_('sleep_u', '#c3c1b9', 0, .85, glow=.2); m.mat_('slabp', '#cfcdc6', 0, .85, I + 'slabp.jpg', scale=4, glow=.16); m.mat_('pole', '#8d9396', .5, .45); m.mat_('wire', '#3c3a38', .5, .5, double=True); m.mat_('ins', '#7a4a3a', 0, .4); m.mat_('grn', '#4d7a5c', .2, .5, double=True)
    def pt(g, o, y): return np.array([P[g, 0] + RT[g, 0] * o, H[g] + y, P[g, 1] + RT[g, 1] * o]) - O
    def face(mat, A, B, C_, D_, look, uv=None):        # look = 바라보는 쪽의 한 점 → 겉면이 그쪽을 봄
        n = np.cross(B - A, C_ - A); f = n @ (look - (A + C_) / 2) >= 0; q = (A, B, C_, D_) if f else (D_, C_, B, A); u = uv if (uv is None or f) else uv[::-1]; m.quad(mat, *q, uv=u)
    def strip(mat, g, o0, o1, y0, y1, up, uv=None, p0=None): face(mat, pt(g, o0[0], y0[0]), pt(g, o0[1], y0[1]), pt(g + 1, o1[1], y1[1]), pt(g + 1, o1[0], y1[0]), up, uv)
    def bed(g, wb, wc):                                # 자갈 면: 침목 윗면보다 5 ~ 6 cm 낮음 · 2.5 m 마다 잔 굴곡
        xs = sorted({round(float(s * u), 3) for u in SIDE[g] for s in (-1, 1)}); xe = sorted({round(float(s * u), 3) for u in SIDE[g + 1] for s in (-1, 1)}); xe = xe if len(xe) == len(xs) else xs
        prof_ = ((-1.7, -.236), (-1.25, -.226), (-.72, -.238), (0, -.242), (.72, -.238), (1.25, -.226), (1.7, -.236)); A = [(-wb, -wc, -.26)]
        for x0, x1 in zip(xs, xe): A += [(x0 + d, x1 + d, y) for d, y in prof_ if x0 + d > A[-1][0] + .05]
        A = [q for q in A if q[0] < wb - .05] + [(wb, wc, -.26)]
        def row(k): r = np.random.default_rng(g * 4 + k); t = k / 4; return [pt(g, a0, y + r.uniform(-.006, .006)) * (1 - t) + pt(g + 1, a1, y + r.uniform(-.006, .006)) * t for a0, a1, y in A]
        R_ = [row(k) if k < 4 else None for k in range(5)]; R_[4] = [pt(g + 1, a1, y) for _, a1, y in A]; R_[0] = [pt(g, a0, y) for a0, _, y in A]
        for r0, r1 in zip(R_, R_[1:]): [face('bal', r0[i], r0[i + 1], r1[i + 1], r1[i], pt(g, 0, 9)) for i in range(len(A) - 1)]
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
        hn = HAN0 <= g < HAN1
        if hn:                                         # 한강 밑: 둥근 단선 굴 둘 (반지름 3.5 · 가운데 높이 2.7)
            A_ = np.linspace(np.arcsin(3.02 / 3.5), -np.pi / 2, 11); X_, Y_ = 3.5 * np.cos(A_), 2.7 - 3.5 * np.sin(A_); V = np.r_[np.linspace(1, .22, 8), .16, .1, .06]
            for s in (-1, 1):
                for e in (-1, 1):
                    for i in range(10): o2 = (s * HX + e * X_[i], s * HX + e * X_[i + 1]); strip('tube', g, o2, o2, (Y_[i], Y_[i + 1]), (Y_[i], Y_[i + 1]), pt(g, s * HX, 2.7), ((0, V[i]), (0, V[i + 1]), (1, V[i + 1]), (1, V[i])))
                o2 = (s * HX - X_[0], s * HX + X_[0]); strip('floor', g, o2, o2, (-.32, -.32), (-.32, -.32), pt(g, 0, 9)); e = -s; o2 = (s * HX + e * 2.35, s * HX + e * 3.3); strip('conc_u', g, o2, o2, (1.05, 1.05), (1.05, 1.05), pt(g, 0, 9)); o2 = (s * HX + e * 2.35,) * 2; strip('conc_u', g, o2, o2, (-.32, 1.05), (-.32, 1.05), pt(g, s * HX, 2.7))
        if g in (HAN0, HAN1):                          # 넓은 굴의 막음벽: 둥근 구멍 둘
            A_ = np.linspace(-np.arcsin(3.02 / 3.5), np.pi + np.arcsin(3.02 / 3.5), 25); w = W[g]
            for s in (-1, 1):
                x0, x1 = sorted((0, s * w)); cx = s * HX; ring = [(cx + 3.5 * np.cos(th), 2.7 + 3.5 * np.sin(th)) for th in A_]; out = []
                for th in A_: cs, sn = np.cos(th), np.sin(th); t = min([((x1 if cs > 0 else x0) - cx) / cs if abs(cs) > 1e-6 else 99, (6.6 - 2.7) / sn if sn > 1e-6 else 99, (-.32 - 2.7) / sn if sn < -1e-6 else 99]); out.append((cx + cs * t, 2.7 + sn * t))
                look = pt(g + (-2 if g == HAN0 else 2), 0, 3)
                for i in range(24): face('conc_u', pt(g, *ring[i]), pt(g, *ring[i + 1]), pt(g, *out[i + 1]), pt(g, *out[i]), look)
        if g == C1:                                    # 넓은 굴이 끝나고 셋으로 갈라지는 벽
            for s in (-1, 1): face('conc_u', pt(g, s * W[g], -.32), pt(g, s * (OUTB - 2.9), -.32), pt(g, s * (OUTB - 2.9), 6.5), pt(g, s * W[g], 6.5), pt(g - 1, 0, 3))
        if und and not INB[g] and not tw and not hn:
            WN = W[g] if g + 1 == C1 else W[g + 1]; p, q = prof(W[g]), prof(WN); n = max(len(p), len(q))
            if len(p) != len(q): p, q = prof(max(W[g], 7.31)), prof(max(WN, 7.31))
            L = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]; L = np.where(p[:, 1] < 6.4, np.clip((p[:, 1] + .32) / 8.6, 0, .78), .78 + (1 - p[:, 0] / max(p[0, 0], 1)) * .2)
            for s in (-1, 1):
                for i in range(len(p) - 1): strip('tube', g, (s * p[i, 0], s * p[i + 1, 0]), (s * q[i, 0], s * q[i + 1, 0]), (p[i, 1], p[i + 1, 1]), (q[i, 1], q[i + 1, 1]), cen, ((0, 1 - L[i]), (0, 1 - L[i + 1]), (1, 1 - L[i + 1]), (1, 1 - L[i])))
                w0, w1 = W[g], WN
                if w0 < 12: strip('conc_u', g, (s * w0, s * (w0 - .85)), (s * w1, s * (w1 - .85)), (.55, .55), (.55, .55), pt(g, 0, 9)); strip('conc_u', g, (s * (w0 - .85), s * (w0 - .85)), (s * (w1 - .85), s * (w1 - .85)), (-.32, .55), (-.32, .55), cen)      # 옆 통로
                if w0 < 12 and (K[g - 1] < 2 or K[min(g + 1, N - 1)] < 2): e = g if K[g - 1] < 2 else g + 1; ww = w0 if e == g else w1; face('conc_u', pt(e, s * ww, -.6), pt(e, s * (ww - .85), -.6), pt(e, s * (ww - .85), .55), pt(e, s * ww, .55), pt(e + (-3 if e == g else 3), 0, 0))      # 통로 끝막이
            strip('floor', g, (-W[g], W[g]), (-WN, WN), (-.32, -.32), (-.32, -.32), pt(g, 0, 9))
        if und:
            for x in gaps[g]:                          # 기둥 (선로 사이가 넓은 곳 · 역 안은 승강장이 있는 곳만 뺌)
                if W[g] < 7.3 or INB[g] or tw or HAN0 - 1 <= g <= HAN1 or (J0 <= g < C1 + 2): continue
                f = np.arctan2(D[g, 0], D[g, 1]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]])
                for z in (2.5, 7.5): c0 = pt(g, x, 3.05) * (1 - z / 10) + pt(g + 1, x, 3.05) * z / 10; m.box('conc_u', c0, (.42, 6.8, .7), 'tb', Rm)
        elif not INB[g] or True:
            y = -.26; wb, wc = [W[q] + (.7 if K[max(q - 3, 0)] >= 2 or K[min(q + 2, N - 1)] >= 2 else -1.3) for q in (g, g + 1)]      # 갱문 앞은 옹벽까지 자갈을 채움
            if K[g] == 0 or K[g] == 1:
                bed(g, wb, wc)
                for s in (-1, 1): strip('bal', g, (s * wb, s * (wb + (1.1 if K[g] else 1.75))), (s * wc, s * (wc + (1.1 if K[g] else 1.75))), (y, -1.05 if K[g] else -1.42), (y, -1.05 if K[g] else -1.42), pt(g, s * (wb + 9), 6))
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
                n_, many, lo, hi, dd = LEAD[g][ti]; long_ = hi[0] + hi[1] - lo[0] - lo[1] > .3; f = np.arctan2(D[g, 0], D[g, 1]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]])
                if n_ == 0:                             # 바닥은 묶음의 첫 가닥이 그림
                    m0, m1 = s * (lo[0] + hi[0]) / 2, s * (lo[1] + hi[1]) / 2; b0, b1 = (hi[0] - lo[0]) / 2, (hi[1] - lo[1]) / 2
                    if und:                             # 콘크리트 도상: 궤도마다 폭 3.5 m 의 판 · 판 사이와 벽 옆이 배수로
                        strip('slabp' if long_ else 'slab', g, (m0 - BW - b0, m0 + BW + b0), (m1 - BW - b1, m1 + BW + b1), (-.17,) * 2, (-.17,) * 2, pt(g, 0, 9), None if long_ else U4)
                        for e in (-1, 1): strip('slabp', g, (m0 + e * (BW + b0),) * 2, (m1 + e * (BW + b1),) * 2, (-.32, -.17), (-.32, -.17), pt(g, m0 + e * 19, 1))
                    if long_ or not und:                # 침목 (분기기에서는 두 선로를 함께 받치는 긴 침목)
                        for t in range(16): z = (t + .5) / 16; wd = 2 * (b0 * (1 - z) + b1 * z) + (2.4 if not und else 2.3); m.box('sleep' if not und else 'sleep_u', pt(g, m0, -.29 if not und else -.20) * (1 - z) + pt(g + 1, m1, -.29 if not und else -.20) * z, (wd, .22 if not und else .09, .26), 'b', Rm)
                    if und and (K[g - 1] < 2 or K[min(g + 1, N - 1)] < 2): e = g if K[g - 1] < 2 else g + 1; mm, bb = (m0, b0) if e == g else (m1, b1); face('slabp', pt(e, mm - BW - bb, -.6), pt(e, mm + BW + bb, -.6), pt(e, mm + BW + bb, -.17), pt(e, mm - BW - bb, -.17), pt(e + (-3 if e == g else 3), 0, 0))
                if max(dd) < .08: continue              # 앞 가닥과 겹친 끝 (텅레일이 붙은 자리)
                for lim in (.08, 1.505):
                    if (dd[0] - lim) * (dd[1] - lim) < 0:
                        t = (lim - dd[0]) / (dd[1] - dd[0]); at_ = lambda x, y: pt(g, x, y) * (1 - t) + pt(g + 1, x, y) * t; c = u + (v - u) * t
                        if lim > 1: m.box('rust', at_(c - s * .7525, -.085), (.20, .16, 2.2), 'b', Rm); m.box('rail', at_(c - s * .7525, -.008), (.10, .018, 2.6), 'b', Rm)      # 크로싱
                        else: m.box('bar', at_(c + s * 1.75, -.06), (.55, .24, 1.0), 'b', Rm); m.box('bar', at_(c + s * .5, -.13), (2.4, .04, .06), 'b', Rm)      # 전철기 · 당김대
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
