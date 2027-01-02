#!/usr/bin/env python3
"""4 단계 — 선로 · 굴 · 다리 토막 (160 m 씩 models/tn/t{k}.glb)   (python3 tools/4_line.py)
원점 = 토막 가운데 번호의 노선 중심 · 레일 윗면 · 굴 벽은 등불 밝기를 구운 그림이 스스로 빛남"""
from layout import *; from glb import Mesh; from surface import kinds; import concurrent.futures as cf, sys
C = 16; BW = 1.75; OUT = R + '/models/tn/'; I = '../../images/'; PB = '../../images/pbr/'; K, Q, G0 = kinds(); W = half(); TR = tracks()
TR = [t for q in TR for t in ([(J0, q[1][:C1 - J0 + 1], *q[2:]), (TW0, q[1][TW0 - NM:], *q[2:])] if q[0] == NM else [q])]      # 갈라지는 동안의 지선은 본선의 번호로 옮김 (판 · 침목 · 굴 · 기둥이 한 분기기로 이어지게)
BOX = {}                                               # 역 상자가 차지하는 칸 (벽 · 바닥은 역 모델이 그림)
for i, (g, s) in enumerate(zip(SG, ST)): q = int(LAY[s[4]][3] / 10) + 1 + (LAY[s[4]][3] % 10 > 0); BOX[i] = (g - q, g + q)
INB = np.zeros(N, bool); [INB.__setitem__(np.s_[a:b], True) for a, b in BOX.values()]
SIDE = [[] for _ in range(N)]                          # 번호마다 선로 자리 (양쪽)
for g0, o, i, j in TR: [SIDE[g0 + k].append(v) for k, v in enumerate(o) if g0 + k < N]
INB[NM:TW0] = True                                     # 지선의 첫머리는 본선 굴 안 (벽은 본선이 그림)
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
gaps = []                                              # 기둥 자리 (처음 · 끝, 폭): 토막 양끝에서 모두 자리가 나는 곳만
for g in range(N):
    q = sorted({(round(s * v[2 if s > 0 else 3][0], 3), round(s * v[2 if s > 0 else 3][1], 3), round(s * v[3 if s > 0 else 2][0], 3), round(s * v[3 if s > 0 else 2][1], 3)) for v in LEAD[g].values() for s in (-1, 1)})
    gaps.append([((a[2] + b[0]) / 2, (a[3] + b[1]) / 2, min(1.1, min(b[0] - a[2], b[1] - a[3]) - 3.6)) for a, b in zip(q, q[1:]) if min(b[0] - a[2], b[1] - a[3]) >= 4.15])
def prof(w):                                           # 굴 안쪽 반쪽 단면 (밖 → 꼭대기) — 좁으면 아치 · 넓으면 상자
    if w < 7.3: a = np.linspace(0, np.pi / 2, 8); return np.r_[[[w, -.32]], np.stack([w * np.cos(a) ** (.86 if w > 4.5 else .72), 2.6 + max(4.1 + (w - 4.9) * .3, 3.75) * np.sin(a)], 1)]
    t = np.linspace(w - 1.2, 0, 6); return np.array([[w, -.32], [w, 2.6], [w, 5.9], [w - .5, 6.4], [w - 1.2, 6.45]] + [[x, 6.45] for x in t[1:-2]] + [[0, 6.45]])
XL, XN = 6, 0                                          # 건넘선: 60 m 에 4.2 m 를 건넘 (약 1/14)
XO = {}                                                # 토막 번호 → (놓은 첫 번호, 모양) — 1 = / · 2 = X (종착 · 중간 종착역 앞뒤는 X, 사이사이 / )
LOC, EXP = local(), local(True)
def free(g):                                           # 상 · 하행 안쪽 선로만 곧게 나란한 토막인가
    x = [abs(t) for v in LEAD[g].values() for q in v[2:4] for t in q if abs(t) < 4.3]; return x and max(abs(t - G2) for t in x) < 1e-3 and min(abs(LOC[g] - G2), abs(EXP[g] - G2)) < 1e-3 and not INB[g] and not HAN0 - 1 <= g <= HAN1 and not NM - 2 <= g <= TW0
def free4(g): x = [abs(t) for v in LEAD[g].values() for q in v[2:4] for t in q if abs(t) < 10.6]; return len(x) >= 8 and max(min(abs(t - G2), abs(t - G4)) for t in x) < 1e-3 and max(x) > 6 and not INB[g] and not NM - 2 <= g <= TW0      # 네 줄이 곧게 나란한 토막
for i_, side, kind_ in ((0, 1, 2), (2, 1, 1), (4, -1, 1), (5, 1, 2), (7, 1, 1), (9, -1, -1), (11, -1, 2), (11, 1, 2), (13, -1, 1), (15, 1, -1), (18, 1, 1), (21, -1, 2), (21, 1, 2), (23, 1, -1), (25, -1, 1), (25, 1, 2), (27, -1, 2), (27, 1, 2), (28, -1, 1), (28, 1, -1), (29, -1, 2), (30, 1, 1), (32, 1, -1), (34, -1, 2)):
    for k_ in range(8, 100):
        a_ = SG[i_] + side * k_ - (XL if side < 0 else 0); w_ = range(a_ - 1, a_ + XL + 1)
        if a_ > 1 and a_ + XL + 2 < N and all(free(q) for q in w_) and len({int(K[q]) for q in w_}) == 1 and not any(q in XO for q in range(a_ - 8, a_ + XL + 8)): [XO.__setitem__(a_ + q, (a_, kind_)) for q in range(XL)]; XN += 1; break
    else:                                              # 네 줄 구간: 안쪽 두 줄의 / · X 에 이어 안쪽과 바깥쪽을 잇는 / (kd 3 · -3) 를 양옆에
        for k_ in range(8, 130):
            a_ = SG[i_] + side * k_ - (2 * XL + 2 if side < 0 else 0); w_ = range(a_ - 1, a_ + 2 * XL + 3)
            if all(free4(q) for q in w_) and len({int(K[q]) for q in w_}) == 1 and not any(q in XO for q in range(a_ - 8, a_ + 2 * XL + 10)): [(XO.__setitem__(a_ + q, (a_, kind_)), XO.__setitem__(a_ + XL + 2 + q, (a_ + XL + 2, 3 * side))) for q in range(XL)]; XN += 1; break
        else: print('건넘선 자리 없음', ST[i_][0], side)
import shapely; from shapely.geometry import Polygon, box as sbox; from shapely.ops import unary_union
IST = np.full(N, -1); [IST.__setitem__(np.s_[a:b], i) for i, (a, b) in BOX.items()]
def swide(t): xs, pf = LAY[t][:2]; b = pf[-1][1]; return max(b if min(abs(x - EDGE - b) for x in xs) >= .02 else 0, xs[-1] + 2.8)
def pairs(w0, w1): p, q = prof(w0), prof(w1); return (p, q) if len(p) == len(q) else (prof(max(w0, 7.31)), prof(max(w1, 7.31)))
SPLIT, HB_ = 6.15, 2.9                                 # 선로 사이가 이보다 넓으면 굴을 나눔 · 외줄 굴의 반폭
BORE = {}
def bores(g):                                          # 토막의 굴들: (가운데, 반폭) 처음 · 끝 — 떨어진 선로는 저마다 외줄 굴, 가까워지면 한 굴로 합침
    if g in BORE: return BORE[g]
    q = sorted({(round(s * v[2 if s > 0 else 3][0], 3), round(s * v[2 if s > 0 else 3][1], 3), round(s * v[3 if s > 0 else 2][0], 3), round(s * v[3 if s > 0 else 2][1], 3)) for v in LEAD[g].values() for s in (-1, 1)}); out = []
    for l0, l1, h0, h1 in q:
        if out and min(l0 - out[-1][2], l1 - out[-1][3]) < SPLIT: o = out[-1]; out[-1] = [min(o[0], l0), min(o[1], l1), max(o[2], h0), max(o[3], h1)]
        else: out.append([l0, l1, h0, h1])
    if len(out) < 2: r = [(0., W[g], 0., W[g + 1])]
    else: r = [((a + c) / 2, (c - a) / 2 + HB_, (b + d) / 2, (d - b) / 2 + HB_) for a, b, c, d in out]
    BORE[g] = r; return r
def arch(c, w, p): return Polygon([(c + x, y) for x, y in p] + [(c - x, y) for x, y in p[::-1]]).buffer(0)
def ring(s, u): A_ = np.linspace(np.arcsin(3.02 / 3.5), -np.pi / 2, 11); r = [(u + 3.5 * np.cos(a), 2.7 - 3.5 * np.sin(a)) for a in A_]; return Polygon(r + [(2 * u - x, y) for x, y in r[-2::-1]])
def section(g, e):                                     # 토막 [g, g+1] 의 e = 0 처음 · 1 끝 단면 (빈 공간) · None = 굴이 아님
    if not 0 <= g < N - 1 or g == NM - 1 or K[g] < 2 or NM <= g < TW0: return None
    if IST[g] >= 0: w = swide(ST[IST[g]][4]); return sbox(-w, -.32, w, 6.45)
    if HAN0 <= g < HAN1: return unary_union([ring(1, s * HX) for s in (-1, 1)])
    return unary_union([arch(b[2 * e], b[2 * e + 1], pairs(b[1], b[3])[e]) for b in bores(g)])
def walk(g):                                           # 옆 통로의 단면
    if not 0 <= g < N - 1 or K[g] < 2 or IST[g] >= 0 or NM <= g < TW0: return None
    if HAN0 <= g < HAN1: return unary_union([sbox(*sorted((s * (HX - 2.35), s * (HX - 3.3)))[:1], -.32, max(s * (HX - 2.35), s * (HX - 3.3)), 1.05) for s in (-1, 1)])
    q = [sbox(min(c + s * w, c + s * (w - .85)), -.32, max(c + s * w, c + s * (w - .85)), .55) for c, w, _, _ in bores(g) if w < 12 for s in (-1, 1)]; return unary_union(q) if q else None
def diff(a, b):
    if a is None or b is None: return []
    d = a.difference(b.buffer(-.004)); return [t for q in getattr(d, 'geoms', [d]) if q.area > 1e-3 for t in shapely.constrained_delaunay_triangles(q).geoms]
CH = [(a, min(a + C, e)) for s0, e in ((0, NM - 1), (TW0, N - 1)) for a in range(s0, e, C)]
def chunk(k):
    a, b = CH[k]; c = min(a + C // 2, N - 1); O = np.array([P[c, 0], H[c], P[c, 1]]); m = Mesh()
    m.mat_('tube', '#ffffff', 0, .9, I + 'tube.jpg', glow=.9); m.mat_('slab', '#e6e5e0', 0, .85, I + 'slab.jpg', glow=.16); m.mat_('floor', '#b4b4b0', 0, .9, I + 'tfloor.jpg', scale=4, glow=.12); m.mat_('rail', '#9a938c', .75, .36, glow=.03); m.mat_('rust', '#6b4a38', .1, .8, glow=.03)
    m.mat_('col', '#b5b3aa', 0, .85, PB + 'conc.jpg', scale=16, glow=.16); m.mat_('foot', '#8f8d85', 0, .9, glow=.1); m.mat_('bar', '#5a5e62', .4, .5, glow=.05); m.mat_('lamp', '#fff6e0', 0, .4, glow=3.); m.mat_('conc', '#c4c2ba', 0, .85, PB + 'conc.jpg', nrm=PB + 'conc_n.jpg', scale=4, double=True); m.mat_('conc_u', '#a8a69e', 0, .85, PB + 'conc.jpg', scale=4, glow=.14)
    m.mat_('bal', '#ffffff', 0, .95, PB + 'ballast.jpg', nrm=PB + 'ballast_n.jpg', scale=3.5); m.mat_('sleep', '#b9b6ae', 0, .85); m.mat_('sleep_u', '#c3c1b9', 0, .85, glow=.2); m.mat_('slabp', '#cfcdc6', 0, .85, I + 'slabp.jpg', scale=4, glow=.16); m.mat_('pole', '#8d9396', .5, .45); m.mat_('wire', '#3c3a38', .5, .5, double=True); m.mat_('ins', '#7a4a3a', 0, .4); m.mat_('grn', '#4d7a5c', .2, .5, double=True)
    def pt(g, o, y): return np.array([P[g, 0] + RT[g, 0] * o, H[g] + y, P[g, 1] + RT[g, 1] * o]) - O
    def pe(g, o, y): return pt(g, o, y) + (np.array([D[g - 1, 0], 0, D[g - 1, 1]]) * .06 if g == b else 0)      # 토막의 끝은 6 cm 겹쳐 실틈을 막음
    def face(mat, A, B, C_, D_, look, uv=None):        # look = 바라보는 쪽의 한 점 → 겉면이 그쪽을 봄
        uv = None if uv is None else tuple((.003 + .994 * u_, .003 + .994 * v_) for u_, v_ in uv)      # 그림의 테두리 바깥이 비치지 않게 안쪽으로
        n = np.cross(B - A, C_ - A); f = n @ (look - (A + C_) / 2) >= 0; q = (A, B, C_, D_) if f else (D_, C_, B, A); u = uv if (uv is None or f) else uv[::-1]; m.quad(mat, *q, uv=u)
    def strip(mat, g, o0, o1, y0, y1, up, uv=None, p0=None): face(mat, pt(g, o0[0], y0[0]), pt(g, o0[1], y0[1]), pe(g + 1, o1[1], y1[1]), pe(g + 1, o1[0], y1[0]), up, uv)
    def bed(g, wb, wc):                                # 자갈 면: 침목 윗면보다 5 ~ 6 cm 낮음 · 2.5 m 마다 잔 굴곡
        xs = sorted({round(float(s * u), 3) for u in SIDE[g] for s in (-1, 1)}); xe = sorted({round(float(s * u), 3) for u in SIDE[g + 1] for s in (-1, 1)}); xe = xe if len(xe) == len(xs) else xs
        prof_ = ((-1.7, -.236), (-1.25, -.226), (-.72, -.238), (0, -.242), (.72, -.238), (1.25, -.226), (1.7, -.236)); A = [(-wb, -wc, -.26)]
        for x0, x1 in zip(xs, xe): A += [(x0 + d, x1 + d, y) for d, y in prof_ if x0 + d > A[-1][0] + .05]
        A = [q for q in A if q[0] < wb - .05] + [(wb, wc, -.26)]
        def row(k): r = np.random.default_rng(g * 4 + k); t = k / 4; return [px(g, t, a0 * (1 - t) + a1 * t, y + r.uniform(-.006, .006)) for a0, a1, y in A]
        R_ = [row(k) if k < 4 else None for k in range(5)]; R_[4] = [pt(g + 1, a1, y) for _, a1, y in A]; R_[0] = [pt(g, a0, y) for a0, _, y in A]
        for r0, r1 in zip(R_, R_[1:]): [face('bal', r0[i], r0[i + 1], r1[i + 1], r1[i], pt(g, 0, 9)) for i in range(len(A) - 1)]
    U4 = ((0, 0), (0, 1), (1, 1), (1, 0))
    cr = lambda p, a_, b_, e, t: .5 * (2 * a_ + (b_ - p) * t + (2 * p - 5 * a_ + 4 * b_ - e) * t * t + (3 * a_ - p - 3 * b_ + e) * t ** 3)      # 네 점을 지나는 매끈한 곡선 (열차 자리를 세는 lib/line.jbl 의 tread 와 같은 식)
    def px(g, t, o, y):                                # 번호 g + t (0 ~ 1) 의 옆 o 자리 — 10 m 마다 꺾이지 않는 선
        q = [min(max(k, 0), N - 1) for k in (g - 1, g, g + 1, g + 2)]
        if (g < NM) != (q[3] < NM): q[3] = g + 1
        if (g >= NM) != (q[0] >= NM): q[0] = g
        x, h, z = [cr(*[float(v[k]) for k in q], t) for v in (P[:, 0], H, P[:, 1])]; n = RT[g] * (1 - t) + RT[g + 1] * t; n = n / np.hypot(*n); return np.array([x + n[0] * o, h + y, z + n[1] * o]) - O
    for g in range(a, b):
        und = K[g] >= 2; cen = pt(g, 0, 3.)
        hn = HAN0 <= g < HAN1
        if hn:                                         # 한강 밑: 둥근 단선 굴 둘 (반지름 3.5 · 가운데 높이 2.7)
            A_ = np.linspace(np.arcsin(3.02 / 3.5), -np.pi / 2, 11); X_, Y_ = 3.5 * np.cos(A_), 2.7 - 3.5 * np.sin(A_); V = np.r_[np.linspace(1, .22, 8), .16, .1, .06]
            for s in (-1, 1):
                for e in (-1, 1):
                    for i in range(10): o2 = (s * HX + e * X_[i], s * HX + e * X_[i + 1]); strip('tube', g, o2, o2, (Y_[i], Y_[i + 1]), (Y_[i], Y_[i + 1]), pt(g, s * HX, 2.7), ((0, V[i]), (0, V[i + 1]), (1, V[i + 1]), (1, V[i])))
                o2 = (s * HX - X_[0], s * HX + X_[0]); strip('floor', g, o2, o2, (-.32, -.32), (-.32, -.32), pt(g, 0, 9)); e = -s; o2 = (s * HX + e * 2.35, s * HX + e * 3.3); strip('conc_u', g, o2, o2, (1.05, 1.05), (1.05, 1.05), pt(g, 0, 9)); o2 = (s * HX + e * 2.35,) * 2; strip('conc_u', g, o2, o2, (-.32, 1.05), (-.32, 1.05), pt(g, s * HX, 2.7))
        L_, R_ = section(g - 1, 1), section(g, 0)
        if g in (0, NM - 1) or g + 1 == N: L_ = None
        if g == C1 and R_ is not None: R_ = R_.union(section(TW0, 0))      # 지선의 굴이 떨어져 나감
        if g == TW0: L_ = None
        wl, wr = walk(g - 1), walk(g)
        if g == C1 and walk(TW0) is not None: wr = walk(TW0) if wr is None else wr.union(walk(TW0))
        for A_, B_, e in ((L_, R_, -2), (R_, L_, 2), (wr, wl, -2), (wl, wr, 2)):      # 앞뒤 단면이 다르면 그 차이를 벽으로 막음 (양쪽에서)
            if A_ is None: continue
            if B_ is None:
                if A_.bounds[3] > 1.1 or section(g + (0 if e < 0 else -1), 0) is None: continue
                B_ = sbox(90, 0, 91, 1)
            for t in diff(A_, B_):
                q = [pt(g, *c_) for c_ in t.exterior.coords[:3]]; face('conc_u', q[0], q[1], q[2], q[2], pt(min(max(g + e, 0), N - 1), 0, 3))
        for g_, e, h_ in ((g, 0, 3), (g + 1, 1, -3)):  # 노선의 막다른 끝
            if und and ((e == 0 and g == 0) or (e == 1 and g + 1 == N - 1)) and IST[g] < 0:
                for t in diff(section(g, e), sbox(90, 0, 91, 1)): q = [pt(g_, *c_) for c_ in t.exterior.coords[:3]]; face('conc_u', q[0], q[1], q[2], q[2], pt(g_ + h_, 0, 3))
        if und and not INB[g] and not hn:
            for c0_, w0, c1_, w1 in bores(g):
                p, q = pairs(w0, w1); cb = pt(g, c0_, 3.)
                L = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]; L = np.where(p[:, 1] < 6.4, np.clip((p[:, 1] + .32) / 8.6, 0, .78), .78 + (1 - p[:, 0] / max(p[0, 0], 1)) * .2)
                for s in (-1, 1):
                    for i in range(len(p) - 1): strip('tube', g, (c0_ + s * p[i, 0], c0_ + s * p[i + 1, 0]), (c1_ + s * q[i, 0], c1_ + s * q[i + 1, 0]), (p[i, 1], p[i + 1, 1]), (q[i, 1], q[i + 1, 1]), cb, ((0, 1 - L[i]), (0, 1 - L[i + 1]), (1, 1 - L[i + 1]), (1, 1 - L[i])))
                    if w0 < 12:                        # 옆 통로
                        a0, a1 = c0_ + s * w0, c0_ + s * (w0 - .85); d0, d1 = c1_ + s * w1, c1_ + s * (w1 - .85); strip('conc_u', g, (a0, a1), (d0, d1), (.55, .55), (.55, .55), pt(g, c0_, 9)); strip('conc_u', g, (a1, a1), (d1, d1), (-.32, .55), (-.32, .55), cb)
                        if K[g - 1] < 2 or K[min(g + 1, N - 1)] < 2: e = g if K[g - 1] < 2 else g + 1; u0, u1 = (a0, a1) if e == g else (d0, d1); face('conc_u', pt(e, u0, -.6), pt(e, u1, -.6), pt(e, u1, .55), pt(e, u0, .55), pt(e + (-3 if e == g else 3), 0, 0))      # 통로 끝막이
                strip('floor', g, (c0_ - w0, c0_ + w0), (c1_ - w1, c1_ + w1), (-.32, -.32), (-.32, -.32), pt(g, c0_, 9))
        if und:
            for x, xe, wd in gaps[g]:                      # 기둥 (선로 사이가 넓은 곳 · 역 안은 승강장이 있는 곳만 뺌) — 차 옆 20 cm 를 남기고 가장 굵게 · 받침 · 위의 보
                if INB[g] or hn or not any(min(w0, w1) > 5.5 and abs(x - c) < w0 - 3 for c, w0, _, w1 in bores(g) if not (len(bores(g)) == 1 and w0 < 7.3)): continue
                if any(q in XO and (abs(x) < 1.2 or (abs(XO[q][1]) == 3 and abs(x) < 5.5)) for q in (g - 1, g, g + 1)): continue      # 건넘선이 지나는 가운데
                f = np.arctan2(D[g, 0], D[g, 1]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]])
                for z in (2.5, 7.5): c0 = pt(g, x, 0) * (1 - z / 10) + pt(g + 1, xe, 0) * z / 10; m.box('col', c0 + [0, 2.75, 0], (wd, 6.1, 1.4), 'tb', Rm); m.box('foot', c0 + [0, .1, 0], (wd + .16, .9, 1.6), 'b', Rm)
                m.box('col', (pt(g, x, 6.1) + pt(g + 1, xe, 6.1)) / 2, (wd + .3, .74, 10.3), 't', Rm)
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
                    f = np.arctan2(D[g, 0], D[g, 1]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]]); h = -Q[g] + 2; m.box('conc', pt(g, 0, -4.75), (7.4, 1.5, 3.2), 't', Rm); [m.cyl('conc', pt(g, x, -h - 2), pt(g, x, -5.3), 1.25, 16, cap=False) for x in (-2.1, 2.1)]
    # 선로 가닥
    for ti, (g0, o, i, j) in enumerate(TR):
        for g in range(max(a, g0), min(b, g0 + len(o) - 1)):
            und = K[g] >= 2; x0, x1 = o[g - g0], o[g - g0 + 1]
            qo = [float(o[min(max(k, 0), len(o) - 1)]) for k in (g - g0 - 1, g - g0, g - g0 + 1, g - g0 + 2)]
            for s in (-1, 1):
                U_ = lambda t, s=s, qo=qo: s * cr(*qo, t); q_ = [px(g, t, U_(t), 0) for t in (0, .5, 1)]; sag = np.linalg.norm(q_[1] - (q_[0] + q_[2]) / 2); ns = 4 if sag > .012 else 2 if sag > .003 else 1; TS = [(k / ns, (k + 1) / ns) for k in range(ns)]
                def ts(mat, d0, d1, y0, y1, up, uv=None):  # 선로를 따라 가늘게 나눈 띠: 선로에서 d0 ~ d1 만큼 옆 (앞 · 뒤), 높이 y0 ~ y1
                    for t0, t1 in TS:
                        e_ = np.array([D[g, 0], 0, D[g, 1]]) * (.06 if g + 1 == b and t1 == 1 else 0); w = lambda d, t: d[0] * (1 - t) + d[1] * t
                        face(mat, px(g, t0, U_(t0) + w(d0, t0), y0), px(g, t0, U_(t0) + w(d1, t0), y1), px(g, t1, U_(t1) + w(d1, t1), y1) + e_, px(g, t1, U_(t1) + w(d0, t1), y0) + e_, up, None if uv is None else ((t0, 0), (t0, 1), (t1, 1), (t1, 0)))
                u, v = s * x0, s * x1; d = -.004 * (j + 1 if i >= 0 else 0)
                n_, many, lo, hi, dd = LEAD[g][ti]; long_ = hi[0] + hi[1] - lo[0] - lo[1] > .3; f = np.arctan2(D[g, 0], D[g, 1]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]])
                if n_ == 0:                             # 바닥은 묶음의 첫 가닥이 그림
                    m0, m1 = s * (lo[0] + hi[0]) / 2, s * (lo[1] + hi[1]) / 2; b0, b1 = (hi[0] - lo[0]) / 2, (hi[1] - lo[1]) / 2
                    xo = g in XO and abs(m0) < (6.5 if abs(XO[g][1]) == 3 else 2.2); long_ = long_ or xo
                    if und:                             # 콘크리트 도상: 궤도마다 폭 3.5 m 의 판 · 판 사이와 벽 옆이 배수로
                        ts('slabp' if long_ else 'slab', (m0 - BW - b0 - u, m1 - BW - b1 - v), (m0 + BW + b0 - u, m1 + BW + b1 - v), -.17, -.17, pt(g, 0, 9), None if long_ else U4)
                        for e in (-1, 1): ts('slabp', (m0 + e * (BW + b0) - u, m1 + e * (BW + b1) - v), (m0 + e * (BW + b0) - u, m1 + e * (BW + b1) - v), -.32, -.17, pt(g, m0 + e * 19, 1))
                    if (long_ or not und) and not xo:   # 침목 (분기기에서는 두 선로를 함께 받치는 긴 침목)
                        for t in range(16):
                            z = (t + .5) / 16; wd = 2 * (b0 * (1 - z) + b1 * z) + (2.4 if not und else 2.3); c_ = lambda z: px(g, z, U_(z) + (m0 - u) * (1 - z) + (m1 - v) * z, -.29 if not und else -.20); tv = c_(min(z + .03, 1)) - c_(max(z - .03, 0)); f2 = np.arctan2(tv[0], tv[2]); R2 = np.array([[np.cos(f2), 0, np.sin(f2)], [0, 1, 0], [-np.sin(f2), 0, np.cos(f2)]]); m.box('sleep' if not und else 'sleep_u', c_(z), (wd, .22 if not und else .09, .26), 'b', R2)
                    if und and (K[g - 1] < 2 or K[min(g + 1, N - 1)] < 2): e = g if K[g - 1] < 2 else g + 1; mm, bb = (m0, b0) if e == g else (m1, b1); face('slabp', pt(e, mm - BW - bb, -.6), pt(e, mm + BW + bb, -.6), pt(e, mm + BW + bb, -.17), pt(e, mm - BW - bb, -.17), pt(e + (-3 if e == g else 3), 0, 0))
                if max(dd) < .08: continue              # 앞 가닥과 겹친 끝 (텅레일이 붙은 자리)
                for lim in (.08, 1.505):
                    if (dd[0] - lim) * (dd[1] - lim) < 0:
                        t = (lim - dd[0]) / (dd[1] - dd[0]); at_ = lambda x, y: pt(g, x, y) * (1 - t) + pt(g + 1, x, y) * t; c = u + (v - u) * t
                        if lim > 1: m.box('rust', at_(c - s * .7525, -.085), (.20, .16, 2.2), 'b', Rm); m.box('rail', at_(c - s * .7525, -.008), (.10, .018, 2.6), 'b', Rm)      # 크로싱
                        else: m.box('bar', at_(c + s * 1.75, -.06), (.55, .24, 1.0), 'b', Rm); m.box('bar', at_(c + s * .5, -.13), (2.4, .04, .06), 'b', Rm)      # 전철기 · 당김대
                for e in (-.7525, .7525):
                    ts('rail', (e - .036,) * 2, (e + .036,) * 2, 0, 0, pt(g, 0, 9))
                    for h0 in (-1, 1): ts('rust', (e + h0 * .036,) * 2, (e + h0 * .03,) * 2, 0, -.17, pt(g, u + e + h0 * 5, 0))
                y = 5.22                                # 전차선: 굴 = 강체 · 밖 = 줄
                if und:
                    ts('bar', (-.05,) * 2, (.05,) * 2, y, y, pt(g, u, 0)); [ts('bar', (e,) * 2, (e,) * 2, y, y + .12, pt(g, u + e * 60, 5)) for e in (-.05, .05)]
                    if g % 1 == 0: m.box('bar', pt(g, u, 5.72), (.06, .8, .06), 'tb'); m.box('ins', pt(g, u, 5.45), (.14, .16, .14), '')
                else:
                    for h0, h1 in ((y, y), ): strip('wire', g, (u - .012, u + .012), (v - .012, v + .012), (h0, h0), (h1, h1), pt(g, u, 0)); strip('wire', g, (u, u), (v, v), (h0, h0 + .02), (h1, h1 + .02), pt(g, 90, 5))
                    ph = lambda q: 1.25 - .95 * (1 - (2 * ((q % 5) / 5.) - 1) ** 2); strip('wire', g, (u, u), (v, v), (y + ph(g), y + ph(g) + .025), (y + (ph(g + 1) if (g + 1) % 5 else 1.25), y + (ph(g + 1) if (g + 1) % 5 else 1.25) + .025), pt(g, 90, 5)); q = ph(g + .5); c0 = (pt(g, u, y) + pt(g + 1, v, y)) / 2; m.box('wire', c0 + [0, q / 2, 0], (.012, q, .012), 'tb')
    for g in range(a, b):                              # 건넘선: 두 선로를 함께 받치는 긴 침목 · 비스듬한 레일 · 크로싱 · 전철기
        if g not in XO: continue
        g0, kd = XO[g]; und = K[g] >= 2; f = np.arctan2(D[g, 0], D[g, 1]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]])
        for c_ in ((-(G2 + G4) / 2, (G2 + G4) / 2) if abs(kd) == 3 else (0,)):
            if und:
                e = G2 - BW; strip('slabp', g, (c_ - e, c_ + e), (c_ - e, c_ + e), (-.17,) * 2, (-.17,) * 2, pt(g, 0, 9))
                for q, z in ((g, -3), (g + 1, 3)):
                    if q - (z > 0) in (g0, g0 + XL - 1) and (q == g0 or q == g0 + XL): face('slabp', pt(q, c_ - e, -.32), pt(q, c_ + e, -.32), pt(q, c_ + e, -.17), pt(q, c_ - e, -.17), pt(q + z, 0, 0))
            for t in range(16): z = (t + .5) / 16; y = -.20 if und else -.29; m.box('sleep_u' if und else 'sleep', pt(g, c_, y) * (1 - z) + pt(g + 1, c_, y) * z, (2 * G2 + 2.4, .09 if und else .22, .26), 'b', Rm)
            for n_, s in enumerate((-1, 1) if kd == 2 else (int(np.sign(kd) * (-1 if c_ < 0 else 1)),)):
                u, v = [c_ + s * G2 * (1 - 2 * q / XL) for q in (g - g0, g + 1 - g0)]; h = (-.003 - .003 * n_,) * 2; y = 5.215 - .004 * n_
                for e in (-.7525, .7525):
                    strip('rail', g, (u + e - .036, u + e + .036), (v + e - .036, v + e + .036), h, h, pt(g, 0, 9))
                    for h0 in (-1, 1): strip('rust', g, (u + e + h0 * .036, u + e + h0 * .03), (v + e + h0 * .036, v + e + h0 * .03), (-.004, -.17), (-.004, -.17), pt(g, u + e + h0 * 5, 0))
                if und: strip('bar', g, (u - .05, u + .05), (v - .05, v + .05), (y, y), (y, y), pt(g, u, 0)); [strip('bar', g, (u + e, u + e), (v + e, v + e), (y, y + .12), (y, y + .12), pt(g, u + e * 60, 5)) for e in (-.05, .05)]
                else: strip('wire', g, (u - .012, u + .012), (v - .012, v + .012), (y, y), (y, y), pt(g, u, 0)); strip('wire', g, (u, u), (v, v), (y, y + .02), (y, y + .02), pt(g, 90, 5))
                fr = [(q * .595, q * 1.3475) for q in (-1, 1)] + ([(0, -.7525), (0, .7525), (.7525, 0), (-.7525, 0)] if kd == 2 and n_ == 0 else [])      # (비스듬한 선로의 자리, 레일이 만나는 자리)
                for c, x in fr:
                    c, x = c + c_, x + c_; t = (c - u) / (v - u)
                    if 0 <= t < 1: at_ = pt(g, x, 0) * (1 - t) + pt(g + 1, x, 0) * t; m.box('rust', at_ - [0, .09, 0], (.22, .15, 2.4), 'b', Rm); m.box('rail', at_ - [0, .012, 0], (.11, .018, 2.8), 'b', Rm)
                for q, x, z in ((0, s, .06), (XL - 1, -s, .94)):      # 전철기 · 당김대
                    if g - g0 == q: sg_ = x; x = c_ + x * G2; at_ = pt(g, x, 0) * (1 - z) + pt(g + 1, x, 0) * z; o_ = pt(g, x + sg_ * 1.75, 0) - pt(g, x, 0); m.box('bar', at_ + o_ - [0, .06, 0], (.55, .24, 1.0), 'b', Rm); m.box('bar', at_ + o_ * .3 - [0, .13, 0], (2.4, .04, .06), 'b', Rm)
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
    print('건넘선', XN, [(g, v[1]) for g, v in sorted(XO.items()) if g == v[0]]); print('토막', len(r), '삼각형 평균', int(np.mean([t for t, _ in r])), '최대', max(t for t, _ in r), 'MB', sum(os.path.getsize(OUT + f) for f in os.listdir(OUT)) / 1e6)
