#!/usr/bin/env python3
"""10 단계 — 종일 다이어  (python3 tools/10_dia.py)  경동선 종일 다이어 (05 ~ 25 시) 를 실제로 달릴 수 있는 시각으로 짜서 data/dia*.json 으로
낮 = 기본 다이어 (20 분) · 출퇴근 7:00 ~ 9:40 · 17:00 ~ 20:00 = 13 분 20 초 (특급 · 특급 · KTX 가 40 분) · 이른 아침과 심야 = 낮에서 솎음 (약 20 분) · 첫차는 수서 · 판교 · 기흥 · 동탄에서도 떠나고 막차는 그 역에서 끝남
특급 · KTX · ITX → 급행 → 완행 차례로 놓음: 5 초 칸마다 선로의 빈 곳을 보고 앞뒤 열차와 사이를 비우며 가장 일찍 닿는 길을 찾음 (먼저 보내는 역에서 기다림) · 상행 = 때를 거꾸로 (K - t) 놓고 같은 방법
dia.json   열차마다 14 칸: 종별 · 등급(1 완행 2 급행 3 특급) · 지선 · 모델 · 첫 역 · 끝 역 · 계통(0 = 탈 수 없음) · 역 자료 시작 · 수 · 나타나는 때 · 사라지는 때 · 차례(분) · 방향 · 0
diat.json  역마다 [역 (0 = 나타남 · 사라짐), 도착, 출발] (0 시부터의 초) · dial.json 그 줄에서 다음 줄까지의 구간 · diag.json 구간마다 [표본 시작, 수] · dias.json 구간의 고른 때마다의 길 위 자리 (m, 하행)"""
from layout import *; import sys, math, collections
_ = None
S_ = lambda *a: a
SV = [
 S_('특급', 3, 0, 4, 150, 20, (), [(0, 2), (4, 7), (5, 11), (11, 19), (13, 22), (21, 32), (25, 40), (28, 46), (29, 51)], {}),
 S_('KTX', 3, 0, 3, 200, 20, (), [(0, 11), (11, 25), (21, 36.6), (27, None, 46.9)], {}),
 S_('ITX', 3, 0, 5, 150, 20, (2,), [(0, 13), (5, 21), (11, 28.4), (21, 38.8), (25, 46), (29, None)], {}),
 S_('동부선 직결 완행', 1, 0, 1, 118, 40, (), [(5, 3), (6, 5), (7, 7), (8, 11), (9, 13), (10, 15), (11, 21), (12, 24), (13, 26), (14, 28), (15, 30), (16, 32), (17, 34), (18, 37), (19, 39), (20, 41), (21, 42)], {11: 5}),
 S_('동부선 직결 완행', 1, 0, 1, 118, 40, (), [(5, 23), (6, 25), (7, 27), (8, 31), (9, 33), (10, 35), (11, 37)], {}),
 S_('완행', 1, 0, 1, 118, 20, (), [(0, 4), (1, 6), (2, 9), (3, 11), (4, 20), (5, 25), (6, 27), (7, 30), (8, 37), (9, 39), (10, 41), (11, 44), (12, 46), (13, 48), (14, 50), (15, 52), (16, 54), (17, 57), (18, 65), (19, 67), (20, 69), (21, 70)], {4: 7, 8: 4, 18: 6}),
 S_('완행', 1, 0, 1, 118, 20, (), [(0, 15), (1, 17), (2, 20), (3, 22), (4, 29), (5, 34), (6, 36), (7, 45), (8, 48), (9, 51), (10, 53), (11, 55), (12, 58), (13, 60), (14, 62), (15, 68), (16, 70), (17, 72), (18, 75), (19, 77), (20, 79), (21, 80)], {4: 4, 7: 7, 15: 4}),
 S_('급행', 2, 0, 1, 128, 20, (), [(11, 9), (13, 13), (15, 16), (18, 21), (21, 25), (23, 29), (25, 35), (27, 39), (28, 43), (29, 49)], {}),
 S_('신분당선 직결 급행', 2, 0, 2, 128, 20, (), [(10, None), (11, 11), (13, 15), (15, 18), (18, 23), (21, 27), (23, 31), (25, 37), (27, 40)], {}),
 S_('신분당선 직결 급행', 2, 0, 2, 128, 20, (), [(10, None), (11, 19.7), (13, 23.4), (15, 26), (18, 30), (21, 33)], {}),
 S_('오포지선 완행', 1, 1, 1, 118, 20, (), [(11, 13), (12, 16), (13, 17), (30, 0), (31, 0), (32, 0), (33, 0), (34, 0)], {}),
 S_('오포지선 급행', 2, 1, 1, 128, 20, (), [(11, 7), (13, 10), (32, 0), (34, 0)], {}),
 S_('완행', 1, 0, 1, 118, 20, (), [(21, 0), (22, 4), (23, 6), (24, 10), (25, 12), (26, 14), (27, 17), (28, 21), (29, 27)], {}),
 S_('완행', 1, 0, 1, 118, 20, (), [(21, 9), (22, 16), (23, 24), (24, 27), (25, 30), (26, 32), (27, 34), (28, 39), (29, 45)], {22: 4, 23: 6}),
]
# 선로의 좌우 자리와 제한 속도: 등급마다
def path(gr):                                          # 등급 3 (특급 · KTX · ITX): 어느 역이든 가장 안쪽 선로
    if gr == 1: return local()
    if gr == 2: return local(True)
    o = np.full(N, G2); T = {(t[2], t[3]): t for t in tracks() if t[2] >= 0}; k = np.arange(HAN0 - 16, HAN1 + 17); o[k] += han(k)
    for i, s in enumerate(ST):
        if i < MAIN: g0, v = T[(i, 0)][:2]; o[g0:g0 + len(v)] = v
    return o
O_3 = {g: path(g) for g in (1, 2, 3)}
import scipy.ndimage as nd
cap = np.full(N, 120.)
for a, b, c in ((0, 5, 160), (5, 13, 120), (13, 14, 80), (14, 18, 130), (18, 27, 170), (27, 29, 200)): cap[int(SG[a]) if a else 0:int(SG[b])] = c
cap[int(SG[29]):NM] = 200
v0 = nd.minimum_filter1d(np.minimum(cap, np.floor(4.5 * np.sqrt(SW) / 5) * 5), 5)
def lim(gr):
    o = O_3[gr]; w = np.abs(np.gradient(o)) > .12; w[HAN0 - 20:HAN0 + 5] = w[HAN1 - 5:HAN1 + 20] = False; w[NM - 3:NM + 3] = False; w = nd.binary_dilation(w, np.ones(9)); v = v0.copy(); v[w] = np.minimum(v[w], 60 if gr < 3 else 90); return v
L_ = {g: lim(g) for g in (1, 2, 3)}
q2g = lambda q, br: np.where((br > 0) & (q >= J0), q - J0 + NM, q)      # 길 번호 → 점 번호
g2q = lambda g, br: g - NM + J0 if br and g >= NM else g
def run(m0, m1, br, gr, vm):
    """m0 (정지) → m1 (정지) 의 [때, 자리] · 5 m 칸으로 앞뒤에서 훑음 · 가감속 0.68 m/s² (KTX 도 같게: 되풀이가 좌우 같아야 함)"""
    n = max(int((m1 - m0) / 5), 2); m = np.linspace(m0, m1, n + 1); d = m[1] - m[0]; q = np.clip((m / 10).round().astype(int), 0, 10 ** 6); v = np.minimum(L_[gr][np.minimum(q2g(q, br), N - 1)], vm) / 3.6; v[0] = v[-1] = 0; a, P_ = (.68, 14) if gr < 3 else (.6, 24)
    for i in range(1, n + 1): v[i] = min(v[i], np.sqrt(v[i - 1] ** 2 + 2 * (a if v[i - 1] < P_ else a * P_ / v[i - 1]) * d))
    for i in range(n - 1, -1, -1): v[i] = min(v[i], np.sqrt(v[i + 1] ** 2 + 2 * (a if v[i + 1] < P_ else a * P_ / v[i + 1]) * d))
    return np.r_[0, np.cumsum(2 * d / np.maximum(v[1:] + v[:-1], .3))], m, v
LEN = {1: 60, 2: 60, 3: 100, 4: 72, 5: 72, 6: 72, 7: 200}      # 편성 길이의 반
VM = {'완행': 118, '급행': 128, '특급': 150, 'KTX': 200, 'ITX': 150}; B = 5; T0 = 4 * 3600; NB = 23 * 720; K_ = 30 * 3600 + 13.3 * 60; CELL = 5; SEP = ((1, 150),)      # 비우는 [칸 (5 초), m]: 떠난 열차의 끝에서
hm = lambda s: '%02d:%02d' % (s // 3600 % 24, s // 60 % 60); H_ = lambda h, m=0: h * 3600 + m * 60
def tid(gr): o = O_3; a = np.abs(o[gr] - o[1]) < 3.1; return np.zeros(N, int) if gr == 1 else np.where(a, 0, 1) if gr == 2 else np.where(a, 0, np.where(np.abs(o[3] - o[2]) < 3.1, 1, 2))
TI = {g: tid(g) for g in (1, 2, 3)}
SQ_ = lambda i, br: g2q(int(SG[i]), br) * 10.
LEG = {}; LL = []
def leg(m0, m1, gr, br, vm, cut=None):                 # 구간: 걸리는 칸 수 · 5 초마다의 자리 · 표본
    k = (round(m0), round(m1), gr, br, vm, cut)
    if k not in LEG:
        t, m, v = run(m0, m1, br, gr, vm)
        if cut: c = m <= cut; t, m = t[c], m[c]
        n = math.ceil(t[-1] * 1.03 / B); u = np.linspace(0, t[-1], n + 1); s_ = max(int(t[-1] / 2), 2); LEG[k] = (len(LL), n, np.interp(u, t, m)); LL.append(np.interp(np.linspace(0, t[-1], s_ + 1), t, m))
    return LEG[k]
class Dir:                                              # 한 방향의 하루: 선로 · 때 · 자리의 빈 칸
    def __init__(s): s.OO = [np.zeros((3, NB, N // CELL + 2), bool) for _ in SEP]; s.O = s.OO[0]; s.tr = []; s.lost = collections.Counter()
    def mark(s, m, b, gr, br, L):                       # 때 칸 b.. 에 자리 m.. (앞뒤 SEP 만큼 더)
        for O, (w, GAP) in zip(s.OO, SEP):
          for x, c in zip(m, b):
            q = np.arange((x - L - GAP) // 10, (x + L + GAP) // 10 + 1, 2).astype(int); g = np.clip(q2g(np.maximum(q, 0), br), 0, N - 1); t, p = TI[gr][g], g // CELL
            O[t[:, None], np.clip(np.arange(c - w, c + w + 1), 0, NB - 1)[None], p[:, None]] = True
    def free(s, m, d, gr, br, L):                       # 떠나는 칸 d 마다 구간 m 이 비었는지
        ok = np.ones(len(d), bool); b = np.arange(len(m))
        for o in (-L, 0, L): g = np.clip(q2g(np.maximum((m + o) // 10, 0).astype(int), br), 0, N - 1); ok &= ~s.O[TI[gr][g][None], np.clip(d[:, None] + b[None], 0, NB - 1), (g // CELL)[None]].any(1)
        return ok
    def put(s, kind, gr, br, md, stops, want, route, vm, end=None, slack=420, hold=600):
        """stops 역 번호 차례 · want {역: 이보다 일찍 떠나지 않음 (초)} · 첫 역은 want 부터 slack 초 안에"""
        L = LEN[md]; X = [SQ_(i, br) for i in stops]; dw = 12 if gr == 3 else 8; w0 = int(round((want[stops[0]] - T0) / B)); lo = w0 - 40; W = int((X[-1] - X[0]) / 9 / B) + 700
        f0 = X[0] - (860 if stops[0] == 11 else 330 if stops[0] else 0); ent = leg(f0, X[0], gr, br, 80 if stops[0] == 11 else 60) if f0 < X[0] else None; T = np.arange(lo, lo + W)
        if lo < 0 or lo + W >= NB - 200: s.lost[kind + ' 밖'] += 1; return None
        A = np.zeros(W, bool)
        if ent: d = np.arange(lo - ent[1], lo - ent[1] + 40 + slack // B); A[:len(d)] = s.free(ent[2], d, gr, br, L)
        else: A[:40 + slack // B] = True
        AR, ST_, legs = [], [], []
        for k, x in enumerate(X):
            fr = s.free(np.array([x]), T, gr, br, L); ar = np.full(W, -1); cur = -1
            for t in range(W):                          # ar = 그때까지 쉬지 않고 서 있을 수 있는 가장 이른 도착
                if not fr[t]: cur = -1; continue
                if cur >= 0 and t - cur > (hold // B): cur = next((q for q in range(t - hold // B, t + 1) if A[q]), -1)
                if A[t] and cur < 0: cur = t
                ar[t] = cur
            D = (ar >= 0) & (np.arange(W) - ar >= dw); w = want.get(stops[k])
            if w is not None: D &= T * B + T0 >= w - 1
            if k == 0: D &= T <= w0 + slack // B
            A0 = A & fr; AR.append((A0, ar, fr)); last = k == len(X) - 1
            if last and end is None: l = leg(x, min(x + 330, ((N - 3 - NM + J0) if br else NM - 3) * 10.), gr, br, 60)
            elif last: l = leg(x, end[0], gr, br, vm, end[1])
            else: l = leg(x, X[k + 1], gr, br, vm)
            legs.append(l); d = np.flatnonzero(D)
            if len(d): d = d[s.free(l[2], T[d], gr, br, L)]
            if not len(d): s.lost[f'{kind} {ST[stops[0]][0]}→ {ST[stops[k]][0]}'] += 1; return None
            if last: t = d[0]; break
            A = np.zeros(W, bool); q = d + l[1]; A[q[q < W]] = True
        R = []                                          # 뒤에서부터: 먼저 보내는 역에서는 일찍 와서, 다른 역에서는 짧게 섬
        for k in range(len(X) - 1, -1, -1):
            A0, ar, fr = AR[k]; a = ar[t]
            if not (stops[k] in WAITS and gr == 1): c = [q for q in range(t - dw, a - 1, -1) if A0[q]]; a = c[0]
            R.append((stops[k], a + lo, t + lo)); t = a - (legs[k - 1][1] if k else 0)
        R = R[::-1]; r = [(-1, R[0][1] - (ent[1] if ent else 0), R[0][1] - (ent[1] if ent else 0), ent[0] if ent else -1)] + [(i, a, d, legs[k][0]) for k, (i, a, d) in enumerate(R)]; e = R[-1][2] + legs[-1][1]; r.append((-1, e, e, -1))
        if ent: s.mark(ent[2], np.arange(len(ent[2])) + r[0][1], gr, br, L)
        for k, (i, a, d) in enumerate(R): s.mark(np.full((d - a) // 6 + 2, X[k]), np.linspace(a, d, (d - a) // 6 + 2).astype(int), gr, br, L); s.mark(legs[k][2], np.arange(len(legs[k][2])) + d, gr, br, L)
        q = dict(kind=kind, gr=gr, br=br, md=md, route=route, rows=[(i, a * B + T0, d * B + T0, g) for i, a, d, g in r]); s.tr.append(q); return q
WAITS = {i for i, s_ in enumerate(ST) if i < MAIN and s_[4] in 'BCHQEF'}; TERM = (5, 11, 21, 25); MJ = {'특급': 1, 'KTX': 2, 'ITX': 3, '급행': 4, '신분당선 직결 급행': 5, '완행': 6, '동부선 직결 완행': 7, '오포지선 급행': 8, '오포지선 완행': 9}; NMS = ['특급', 'KTX', 'ITX', '급행', '직결 급행', '완행', '동부선 완행', '오포 급행', '오포 완행']
FULL = {'완행A': 1, '완행B': 2, '급행': 3, '오포지선 완행': 4, '오포지선 급행': 5}
def period(r): return 'R' if H_(7) <= r < H_(9, 40) or H_(17) <= r < H_(20) else 'D' if H_(6, 30) <= r < H_(22, 30) else 'E' if r < H_(6, 30) else 'N'
def stops_(a, b, ex): q = list(range(a, b + 1)) if b < MAIN else [11, 12, 13] + list(range(MAIN, b + 1)); return [i for i in q if ST[i][0] in EX or i == b] if ex else q
def day(up):
    s = Dir(); real = (lambda t: K_ - t) if up else (lambda t: t); RQ = {3: [], 2: [], 1: []}; END = {'KTX': (KB2 * 10. + 4115, KB2 * 10. + 115), 'ITX': (min(SQ_(29, 0) + 460, (NM - 3) * 10.), None)}
    est = {}                                            # 완행 · 급행이 막힘 없이 달릴 때의 역마다의 때 (떠남에서부터)
    def times(st, gr, br, vm):
        k = (tuple(st), gr)
        if k not in est:
            t = 0; o = [0]
            for a, b in zip(st, st[1:]): t += leg(SQ_(a, br), SQ_(b, br), gr, br, vm)[1] * B; o.append(t); t += 40
            est[k] = o
        return est[k]
    def ask(nm, gr, br, md, st, want, route, vm, full, ref):      # 첫차 · 막차 자르기
        o = times(st, gr, br, vm) if gr < 3 else [0] * len(st); t = want[st[0]]
        if gr < 3:
            a, b = real(t), real(t + o[-1]); b0, e0 = (b, a) if up else (a, b)      # 실제 첫 역을 떠남 · 끝 역에 닿음
            if b0 < H_(5, 20):                          # 이른 아침: 5:20 뒤에 지나는 역에서 떠남
                c = [k for k, i in enumerate(st) if i in TERM and H_(5, 20) <= real(t + o[k])]; c = [k for k in c if 0 < k < len(st) - 1]
                if not c: return
                k = c[-1] if up else c[0]
                if up: st = st[:k + 1]
                else: want = {st[k]: t + o[k]}; st = st[k:]
            elif e0 > H_(24, 52):                       # 막차: 0:52 앞에 닿는 역에서 끝남
                CUT = {(1, 0): {5: 10, 11: 11}, (1, 1): {11: 12}, (2, 0): {25: 13}, (6, 0): {21: 7}, (3, 1): {21: 9}}.get((route, int(up)), {}); c = [k for k, i in enumerate(st) if i in CUT and real(t + o[k]) <= H_(24, 52)]
                if not c: return
                k = c[0] if up else c[-1]; route = CUT[st[k]]
                if up: want = {st[k]: t + o[k]}; st = st[k:]
                else: st = st[:k + 1]
                if b0 > H_(24, 30): return
        RQ[gr].append((nm, gr, br, md, st, want, route, vm, ref))
    ki = 0
    for h in range(-2, 28 * 3):                         # 20 분마다: 낮의 기본 다이어 (이른 아침 · 심야는 솎음)
        for n, (nm, gr, br, md, vm, per, skip, tab, waits) in enumerate(SV):
            if per == 40 and h % 2: continue
            t = h * 1200; ref = next((x[1] for x in tab if x[0] == 11 and x[1] is not None), None); ref = t + 60 * (ref if ref is not None else tab[0][1]); p = period(real(ref)); full = tab[-1][1] is not None
            tb = [x for x in tab if x[1] is not None]; st = [x[0] for x in tb]; want = {x[0]: t + x[1] * 60 for x in tb if not (br and x[0] >= MAIN)}; b = h % 3
            if nm == '특급':
                c0 = real(t + 120) if not up else real(t + 51 * 60)
                if p == 'R' or not (H_(6, 25) <= c0 <= H_(23, 49) if up else H_(6, 1) <= c0 <= H_(22, 43)): continue
                ask(nm, 3, 0, 4, st, want, 0, vm, full, ref); continue
            if nm == 'KTX':
                if p != 'D': continue
                ktx(ask, st, want, ref, vm, h); continue
            if nm == 'ITX':
                if p != 'D' or b in skip or not H_(6, 30) <= real(ref) < H_(17): continue
                ask(nm, 3, 0, 5 + h % 2, st, want, 0, vm, full, ref); continue
            if p == 'R': continue
            if p in 'EN':
                if n in (6, 9, 11, 13) or (n == 4 and p == 'N'): continue      # 솎음: 완행 · 직결 · 기흥 완행의 한 줄씩 · 오포 급행
                want = {st[0]: want[st[0]]}
            r = 8 if nm[0] == '동' else 6 if n == 8 else 7 if n == 9 else (1 if st[0] == 0 else 2) if nm == '완행' else FULL[nm]
            if n == 4: r = 8 if up else 14
            ask(nm, gr, br, md, st, want, r, vm, full, ref)
    A = K_ - H_(6, 28) - 49 * 60 if up else H_(6, 57.6)      # 출퇴근: 13 분 20 초 칸 · 특급 · 특급 · KTX
    for h in range(-75, 75):
        t = A + h * 800; c = h % 3; tk = lambda n, d: ([x[0] for x in SV[n][7] if x[1] is not None], {x[0]: t + (x[1] - SV[n][7][0][1]) * 60 + d for x in SV[n][7] if x[1] is not None}); R_ = lambda x: period(real(x)) == 'R'
        if c < 2 and R_(t + 1020): q, w = tk(0, 0); ask('특급', 3, 0, 4, q, w, 0, 150, 1, t + 1020)
        if c == 2 and R_(t + 140 + 840): q, w = tk(1, 140); ktx(ask, q, w, t + 980, 200, h // 3 + 1)
        for nm, gr, br, md, a, b, d, dr, r in (('완행', 1, 0, 1, 0, 21, 264, 2400, 1), ('완행', 1, 0, 1, 0, 21, 564, 2400, 1), ('동부선 직결 완행', 1, 0, 1, 5, 21, 792, 840, 8), ('신분당선 직결 급행', 2, 0, 2, 11, 27, 590, 0, 6), ('신분당선 직결 급행', 2, 0, 2, 11, 21, 230, 0, 7),
          ('오포지선 급행', 2, 1, 1, 11, 34, 420, 0, 5), ('오포지선 완행', 1, 1, 1, 11, 34, 30, 0, 4), ('완행', 1, 0, 1, 21, 29, 330, 0, 2), ('완행', 1, 0, 1, 21, 29, 730, 0, 2), ('급행', 2, 0, 1, 21, 29, 410, 0, 9)):
            if nm == '급행' and c == 2: continue
            if R_(t + d + dr): q = stops_(a, b, gr == 2); ask(nm, gr, br, md, q, {a: t + d}, r, 118 if gr == 1 else 128, 1, t + d + dr)
    for gr in (3, 2, 1):
        for nm, gr, br, md, st, want, r, vm, ref in sorted(RQ[gr], key=lambda q: q[8]):
            lost = s.lost.copy()
            for sl, back in ((900, 0),) if gr == 3 else ((420, 0), (420, 420), (900, 300)):        # 자리가 없으면 조금 앞 · 뒤에서도 찾음
                q = s.put(nm, gr, br, md, st, {k: v - back for k, v in want.items()}, r, vm, END.get(nm), sl, 600)
                if q: s.lost = lost; break
            if q: q['ref'] = ref
    if up:
        for q in s.tr: q['rows'] = [(i, K_ - d, K_ - a, g) for i, a, d, g in q['rows'][::-1]]; g = [x[3] for x in q['rows']]; q['rows'] = [(*x[:3], g[k + 1] if k + 1 < len(g) else -1) for k, x in enumerate(q['rows'])]; q['ref'] = K_ - q['ref']
    s.O = s.OO = None; s.want = {k: len(v) for k, v in RQ.items()}; return s
KN = [0]
KS = ((0, 11), (0, 11, 21), (0, 11, 25))
def ktx(ask, st, want, ref, vm, h):                     # KTX: 정차는 판교만 / 판교 · 기흥 / 판교 · 동탄 이 차례로 · 8 량과 8 + 8 량이 번갈아 · 세 편에 한 편은 판교 착발 (정차 차례와 겹치지 않게 시간마다 옮김)
    KN[0] += 1; st = [i for i in KS[h % 3] if i or (h + h // 3) % 3]
    ask('KTX', 3, 0, 3 if KN[0] % 2 else 7, st, {st[0]: want[st[0]]} | ({11: want[11]} if 11 in want else {}), 0, vm, 0, ref)
def nob(r): return [(a, b) for a, b in zip(r, r[1:])]
if __name__ == '__main__':
    out = []
    for up in (0, 1):
        s = day(up); out.append(s); s.tr.sort(key=lambda q: q['ref']); print('상행' if up else '하행', '놓음', len(s.tr), '바람', sum(s.want.values()), '못 놓음', dict(s.lost)); c = collections.Counter(q['kind'] for q in s.tr); print('  ', dict(c))
        for i in (0, 4, 5, 11, 13, 21, 25, 28, 29):
            for w in ((1, 2), (3,)): z = sorted((r[2] if r[0] == i else 0, ST[q['rows'][-2][0]][0]) for q in s.tr if q['gr'] in w and q['md'] in (1, 2, 4) for r in q['rows'] if r[0] == i and i != q['rows'][-2][0]); print('  ', ST[i][0], '특급' if w == (3,) else '통근', hm(z[0][0]) + z[0][1], hm(z[-1][0]) + z[-1][1], end=' ') if z else None
        print(); W_ = sorted([(d - a, q['kind'], ST[i][0], hm(a)) for q in s.tr for i, a, d, g in q['rows'][2:-2]], reverse=True); print('   긴 정차', W_[:4], '10 분 넘음', sum(x[0] > 600 for x in W_))
    D_, TT, TL = [], [], []
    for up, s in enumerate(out):
        for q in s.tr:
            r = q['rows']; D_ += [MJ[q['kind']], q['gr'], q['br'], q['md'], r[1][0] + 1, r[-2][0] + 1, q['route'], len(TL), len(r), round(r[0][2]), round(r[-1][1]), round(q['ref'] / 60), -1 if up else 1, 0]
            for i, a, d, g in r: TT += [i + 1, round(a), round(d)]; TL.append(g + 1)
    SS, GG = [], []
    for m in LL: GG += [len(SS), len(m)]; SS += [round(float(x), 1) for x in m]
    W = lambda n, d: json.dump(d, open(f'{R}/data/{n}.json', 'w'), ensure_ascii=False, separators=(',', ':'))
    W('dia', D_); W('diat', TT); W('dial', TL); W('diag', GG); W('dias', SS); W('dian', NMS); W('diam', [len(out[0].tr), len(out[1].tr)])
    W('pass', [round(float(x), 3) for x in O_3[3]]); k_ = O_3[3].copy(); k_[KB0:NM] = kbr(np.arange(KB0, NM)); W('passk', [round(float(x), 3) for x in k_]); print('열차', len(D_) // 14, '역 자료', len(TL), '구간', len(LL), '표본', len(SS))
