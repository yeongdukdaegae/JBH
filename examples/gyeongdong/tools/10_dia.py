#!/usr/bin/env python3
"""10 단계 — 기본 다이어  (python3 tools/10_dia.py [그림.png])  경동선 기본 다이어 (낮 · 20 분 되풀이) 의 시각을 달릴 수 있는 시각으로 다듬어 data/dia*.json 으로
표의 시각 = 출발 분 (끝 역은 도착) · 열차마다 제한 속도와 가감속으로 구간 시간을 재고, 모자라면 그만큼 늦춤 · 상행 = 하행을 시간 축으로 뒤집음 (C - t)
dia.json   열차 줄마다 14 칸: 이름번호 · 등급(1 완행 2 급행 3 특급) · 지선 · 모델 · 첫 역 · 끝 역 · 되풀이(초) · 자료 시작 · 자료 수 · 표본 시작 · 표본 수 · 첫 표본의 때 · 방향 · 빠지는 회차
diat.json  역마다 [역, 도착, 출발]  ·  dias.json 2 초마다의 길 번호 × 10 (m)"""
from layout import *; import sys
DT = 2.; C = 13.3 * 60; CYC = 7200
_ = None
#        이름, 등급, 지선, 모델, 최고 속도, 되풀이(분), 쉬는 회차, {역: 출발 분 (이어지는 분)} — 표를 위에서 아래로 · 큰 수로 이어 감
MB = {'완행': 1, '급행': 2, '특급': 3}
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
def stretch(m0, m1, br, gr, vm, T):                    # T 초에 맞춰 최고 속도를 낮춤 (여유가 있으면 천천히)
    t, m, v = run(m0, m1, br, gr, vm)
    if t[-1] >= T - .5: return t, m
    lo, hi = 25., vm
    for _ in range(14):
        c = (lo + hi) / 2; t, m, v = run(m0, m1, br, gr, c)
        if t[-1] > T: lo = c
        else: hi = c
    return t, m
LEN = {1: 60, 2: 60, 3: 200, 4: 72, 5: 72}; TG = np.arange(0, CYC, 4.)
def insts(l): return [k * l['per'] for k in range(CYC // l['per']) if k % 3 not in l['skip']]          # 두 시간 되풀이 안의 회차
def grid(l):                                           # [(자리, 있음)] 회차마다 4 초 칸
    if 'gr_' not in l:
        out = []
        for a in insts(l): u = ((TG - a - l['t0']) % CYC) / DT; ok = u < len(l['m']) - 1; out.append((np.interp(u, np.arange(len(l['m'])), l['m']), ok))
        l['gr_'] = out
    return l['gr_']
def clash(a, b, lim=230):                              # 같은 방향의 두 줄이 같은 선로에서 lim m 보다 가까운 초
    tot = 0; HL_ = LEN[a['md']] + LEN[b['md']]
    for x, ox in grid(a):
        for y, oy in grid(b):
            k = ox & oy & (np.abs(x - y) - HL_ < lim)
            if a is b or not k.any(): continue
            gx, gy = (np.clip(q2g((m[k] / 10).astype(int), l['br']), 0, N - 1) for m, l in ((x, a), (y, b))); same = (gx >= NM) == (gy >= NM); off = np.maximum(*[np.abs(O_3[a['gr']][g] - O_3[b['gr']][g]) for g in (gx, gy)]); tot += int((same & (off < 3.1)).sum()) * 4
    return tot
LINES = []; late = []
for si, (nm, gr, br, md, vm, per, skip, tab, waits) in enumerate(SV):
  def make(win, wout, nm=nm, gr=gr, br=br, md=md, vm=vm, per=per, skip=skip, tab=tab, waits=waits, late=late):
      sq = [g2q(int(SG[i]), br) * 10. for i, *_ in tab]; dwell = 60 if gr == 3 else 40; ends = tab[-1][1] is not None; head = tab[0][1] is None
      m0 = sq[0] - (860 if tab[0][0] == 11 else 330 if tab[0][0] else 0); m0 = max(m0, 30.); T, M, rows = [], [], []
      dep = 0.
      if head: t0 = tab[1][1] * 60 - 100; k0 = 1; t, m, v = run(sq[1] - 860, sq[1], br, gr, 80); arr = tab[1][1] * 60 - dwell; T.append(t - t[-1] + arr); M.append(m); rows.append((tab[1][0], arr, tab[1][1] * 60)); dep = tab[1][1] * 60; k0 = 1
      else:                                              # 첫 역: 뒤에서 들어와 섬
          dep = tab[0][1] * 60; w = win if tab[0][0] else 76 if md == 5 else 90;      # ITX 는 앞의 KTX (16 량 = 400 m) 가 빠진 뒤에 들어섬
          k0 = 0
          if sq[0] - m0 > 60: t, m, v = run(m0, sq[0], br, gr, 60); T.append(t - t[-1] + dep - w); M.append(m)
          else: T.append(np.array([dep - w])); M.append(np.array([sq[0]]))
          rows.append((tab[0][0], dep - w, dep))
      for k in range(k0 + 1, len(tab)):
          i, mn = tab[k][:2]
          if mn is None:                                 # 지나감 (KTX · ITX 의 공도): 끝까지 달려 사라짐
              e = min(sq[k] + 460, (NM - 3) * 10.) if md != 3 else KB2 * 10. + 4115;     # KTX 는 송동 남쪽에서 고속선으로 빠져 사라짐 (4 km 더 간 것으로 셈해 느려지지 않게 하고 잘라 냄)
              t, m = stretch(sq[k - 1], e, br, gr, vm, tab[k][2] * 60 - dep) if len(tab[k]) > 2 else run(sq[k - 1], e, br, gr, vm)[:2]; c_ = m <= KB2 * 10. + 115 if md == 3 else m >= 0; t, m = t[c_], m[c_]; T.append(t + dep); M.append(m); break
          t, m, v = run(sq[k - 1], sq[k], br, gr, vm); need = t[-1]; last = k == len(tab) - 1
          if br and i >= MAIN: want = dep + need + 6 + (0 if last else 35)      # 표에 없는 오포지선: 달리는 시간 그대로
          else: want = mn * 60 + (20 if last else 0)
          stay = waits[i] * 60 if i in waits else 30; tgt = want - (0 if last else (stay if i in waits else dwell))
          if i in waits: tgt = min(tgt, max(dep + need, want - stay))
          arr = max(dep + need, tgt); t, m = stretch(sq[k - 1], sq[k], br, gr, vm, arr - dep); arr = dep + max(t[-1], 0); T.append(t + dep); M.append(m)
          d1 = max(want, arr + (0 if last else 30)); late.append((round(d1 - want), nm, ST[i][0])); rows.append((i, arr, d1)); dep = d1
          if last:                                       # 끝 역: 손님을 내리고 (50 초) 앞으로 빠짐
              e = min(sq[k] + 330, ((N - 3 - NM + J0) if br else NM - 3) * 10.); t, m, v = run(sq[k], e, br, gr, 60); rows[-1] = (i, arr, arr + wout); T.append(t + arr + wout); M.append(m)
      T = np.concatenate(T); M = np.concatenate(M); g = np.arange(np.ceil(T[0] / DT) * DT, T[-1], DT); return dict(nm=nm, gr=gr, br=br, md=md, per=per * 60, skip=skip, rows=rows, t0=g[0], m=np.interp(g, T, M), way=1)
  got = None
  for win in (70, 45, 100, 130):                       # 드나드는 때: 다른 열차와 겹치지 않는 가장 짧은 것
    for wout in range(50, 420, 20):
        l = make(win, wout); w = [clash(l, o) for o in LINES]
        if got is None or max([0, *w]) < got[0]: got = (max([0, *w]), l, win, wout)
        if got[0] == 0: break
    if got[0] == 0: break
  LINES.append(got[1]); print(nm, ST[tab[0][0]][0], '들어옴', got[2], '나감', got[3], '겹침', got[0])
UP = []
for l in LINES: m = l['m'][::-1]; t1 = l['t0'] + DT * (len(m) - 1); UP.append({**l, 'm': m, 't0': C - t1, 'way': -1, 'rows': [(i, C - d, C - a) for i, a, d in l['rows'][::-1]]})
ALL = LINES + UP
if __name__ == '__main__':
    print('표보다 늦은 곳 (초)', sorted(set(late), reverse=True)[:14])
    for W_ in (LINES, UP): print('같은 선로 230 m 미만', [(a['nm'], b['nm'], c, clash(a, b, 60)) for i, a in enumerate(W_) for b in W_[:i] for c in [clash(a, b)] if c])
    NMS = []; D_, TT, SS = [], [], []
    for l in ALL:
        if l['nm'] not in NMS: NMS.append(l['nm'])
        D_ += [NMS.index(l['nm']) + 1, l['gr'], l['br'], l['md'], l['rows'][0][0] + 1, l['rows'][-1][0] + 1, l['per'], len(TT) // 3, len(l['rows']), len(SS), len(l['m']), round(float(l['t0']), 1), l['way'], l['skip'][0] if l['skip'] else -1]
        TT += [round(float(x), 1) if j else int(x) + 1 for r in l['rows'] for j, x in enumerate(r)]; SS += [round(float(x), 1) for x in l['m']]
    W = lambda n, d: json.dump(d, open(f'{R}/data/{n}.json', 'w'), ensure_ascii=False, separators=(',', ':'))
    W('dia', D_); W('diat', TT); W('dias', SS); W('dian', NMS); W('pass', [round(float(x), 3) for x in O_3[3]]); k_ = O_3[3].copy(); k_[KB0:NM] = kbr(np.arange(KB0, NM)); W('passk', [round(float(x), 3) for x in k_]); print('줄', len(ALL), '표본', len(SS), NMS)
    for l in LINES: print(l['nm'], ' '.join(f'{ST[i][0]}{d / 60:.1f}' for i, a, d in l['rows']))
