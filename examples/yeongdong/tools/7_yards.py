#!/usr/bin/env python3
"""7 단계 — 분기기 · 합류부 · 역사 · 승강장 설비   (python3 tools/7_yards.py · 필요: numpy scipy · 3 단계 다음)
  분기기: 선로 자료 (build/p_rail.geojson) 에서 세 가닥 이상 만나는 점마다, 실제로 갈라지는 만큼 휘어진 레일을 만듦
          (텅레일 · 크로싱 · 가드레일 · 긴 침목 · 전철기 상자) → models/sw/sw_<구역>.glb (구역 = 노선 1 km)
  역사: 역 가까이의 실제 건물 자리 · 크기 (build/p_bld.geojson) 에 유형별 모델을 맞춤 · 자료가 없으면 승강장 뒤 기본 자리
  → data/yards.json [구역, 종류, x, y, z, 방위, 가로 배율, 깊이 배율, 역 번호, …] · data/yardkind.json 종류 이름"""
import collections, glob, re, geo
from geo import *
from glb import Mesh
b = np.load(os.path.join(OUT, 'baked.npz')); P, Z, K, H = b['P'], b['Z'], b['K'], b['H']; J = json.load(open(os.path.join(OUT, 'yard.json'))); hdg = np.array(J['hdg'])
class Line:                                               # 본선까지의 실제 거리 (노선 점은 10 m 간격이라 점까지 재면 5 m 까지 틀림) · 번호는 가장 가까운 노선 점
    def __init__(s, P): u = np.linspace(0, 1, 20, endpoint=False); ok = np.hypot(*np.diff(P, axis=0).T) < 15; k = np.nonzero(ok)[0]; s.i = np.r_[(k[:, None] + (u > .5)).ravel(), np.arange(len(P))]; s.t = cKDTree(np.r_[(P[k][:, None] + (P[k + 1] - P[k])[:, None] * u[None, :, None]).reshape(-1, 2), P])
    def query(s, q): d, i = s.t.query(q); return d, s.i[i]
TP = Line(P)
ST = json.load(open(os.path.join(PRJ, 'data', 'stations.json'))); NM = ST[0::3]; GP = ST[1::3]; WT = ST[2::3]
gnd = lambda p: nd.map_coordinates(H, [(np.asarray(p)[..., 1] - GZ0) / CELL, (np.asarray(p)[..., 0] - GX0) / CELL], order=1)
left = lambda i: np.array([np.cos(np.radians(hdg[i])), -np.sin(np.radians(hdg[i]))])          # 노선 왼쪽
KIND = ['siding', 'platform', 'board', 'st_big', 'st_mid', 'st_small', 'st_halt', 'st_yang', 'st_seung', 'st_wood', 'poem', 'canopy', 'lamp', 'bench', 'signal', 'footbridge', 'switch', 'ribbon', 'town', 'coal', 'cement', 'build', 'plat', 'gate', 'gatearm', 'fence', 'buffer', 'portal', 'plug', 'deck', 'st_gn']      # 종류 번호 1 부터
KN = {k: i + 1 for i, k in enumerate(KIND)}; out = []
slope = np.gradient(nd.gaussian_filter1d(Z, 1)) / 10; brk = np.nonzero(np.hypot(*np.diff(P, axis=0).T) > 15)[0]
for q in brk: slope[max(q - 4, 0):q + 6] = 0                    # 구간이 바뀌는 자리
def put(kind, p, y, yaw, sx=1., sz=1., st=0, g=None, tilt=None):
    i = int(TP.query(p)[1] if g is None else g); pt = -np.degrees(np.arctan(slope[i] * np.cos(np.radians(yaw - hdg[i])))) if kind in ('siding', 'platform', 'canopy', 'deck') else 0      # 선로와 같은 기울기 → 이음매에 턱이 없음
    out.append([i // 100, KN[kind], p[0], y, p[1], yaw, sx, sz, st, pt if tilt is None else tilt])
BRN = np.array(J['branch']); BT = cKDTree(BRN[:, :2]); bh_ = np.radians(BRN[:, 4]); bu_ = np.c_[np.sin(bh_), np.cos(bh_)]
def zt(q, y, ds):                                         # 분기 노선 위의 점이면 그 노선의 레일 높이 (본선 60 m 안은 본선 높이 y)
    q = np.atleast_2d(np.asarray(q, float)); d, j = BT.query(q); return np.where((d < 8) & (np.asarray(ds) > 50), BRN[j, 2] + BRN[j, 3] * np.clip(np.einsum('ij,ij->i', q - BRN[j, :2], bu_[j]), -6, 6), y)
sid = []
for s, t, x, y, z, a, *r_ in J['yard']:
    if t == 1: r_ = r_[0] if r_ else None; put('siding', (x, z), y, a, st=int(s), tilt=r_); sid.append((x, z)); y - gnd(np.array([[x, z]]))[0] > 1.6 and put('deck', (x, z), y, a, st=int(s), tilt=r_)
SID = cKDTree(sid)
# ── 분기기 ──
adj = collections.defaultdict(set); mv = np.load(os.path.join(OUT, 'move.npz')); MOVE.append((mv['q'], mv['v']))
for q_, _ in rails(P):
    q = [tuple(p) for p in q_]
    for u, v in zip(q, q[1:]):
        if u != v: adj[u].add(v); adj[v].add(u)
V = lambda a, b_: (np.array(b_) - a) / np.hypot(*(np.array(b_) - a))
def trace(n, v, L=95):                                    # n 에서 v 쪽으로 가장 곧은 길을 따라 L m
    o = [n, v]; d = np.hypot(*(np.array(v) - n))
    while d < L:
        w = [x for x in adj[o[-1]] if x != o[-2]]
        if not w: break
        x = max(w, key=lambda x: V(o[-2], o[-1]) @ V(o[-1], x)); d += np.hypot(*(np.array(x) - o[-1])); o.append(x)
    return np.array(o, float)
def res(q, t): d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]; return np.stack([np.interp(t, d, q[:, i]) for i in (0, 1)], 1), d[-1]
class Bag(dict):
    def __missing__(s, k): m = Mesh(); m.mat_('head', '#b9bdc0', .9, .28); m.mat_('rust', '#5b4030', .1, .85); m.mat_('tie', '#8d877b', 0, .9); m.mat_('frog', '#7d7a76', .7, .45); m.mat_('box', '#55595a', .2, .6); m.mat_('yel', '#b9983a', 0, .6); s[k] = m; return m
SW = Bag(); G = .7525; nsw = [0, 0]; org = {}; sigs = []; miss = 0
for n in [n for n in adj if len(adj[n]) >= 3]:
    dm, i = TP.query(n)
    if dm > LIM or K[i] and dm < 58 or min(SID.query(n)[0], 99) > 48: continue
    nb = sorted(adj[n]); a, c = min(((u, v) for u in nb for v in nb if u < v), key=lambda q: V(n, q[0]) @ V(n, q[1]))       # 가장 곧게 지나는 두 가닥 = 기준선
    if dm < 3:                                            # 본선 위라면 본선이 기준선
        t = V(P[max(i - 1, 0)], P[min(i + 1, len(P) - 1)]); q = sorted(nb, key=lambda v: abs(V(n, v) @ t))[-3:]
        w = [(trace(n, v), v) for v in q]; w.sort(key=lambda r: np.mean(TP.query(res(r[0], np.arange(0, 60, 5.))[0])[0])); a, c = w[0][1], w[1][1]
        if V(n, a) @ V(n, c) > 0: c = min(nb, key=lambda v: V(n, v) @ V(n, a))
    for e in nb:
        if e in (a, c): continue
        th = a if V(n, a) @ V(n, e) > V(n, c) @ V(n, e) else c; bk = c if th == a else a
        t = np.arange(0, 90.); B, lb = res(trace(n, th), t); D, ld = res(trace(n, e), t); back = res(trace(n, bk, 25), np.arange(1, 17.))[0][::-1]
        m = int(min(lb, ld, 89)); 
        if m < 14: miss += 1; continue
        base = np.r_[back, B[:m]]; tg = np.gradient(nd.gaussian_filter1d(base, 4, axis=0, mode='nearest'), axis=0); tg /= np.hypot(*tg.T)[:, None]; nr = np.c_[tg[:, 1], -tg[:, 0]]      # 왼쪽
        bt = cKDTree(base); dd, j = bt.query(D[:m]); of = np.einsum('ij,ij->i', D[:m] - base[j], nr[j]); o = np.zeros(len(base)); o[16:] = np.interp(np.arange(m), j - 16, of); s = np.sign(o[-1]) or 1
        o = nd.gaussian_filter1d(np.maximum.accumulate(np.maximum(o * s, 0)), 5, mode='nearest')
        if o[-1] < 1.7: miss += 1; continue
        k1 = int(np.argmax(o > 4.4)) or len(o); k1 = min(k1 + 3, len(o)); k0 = max(int(np.argmax(o > .012)) - 1, 0)
        main = dm < 3
        if main:                                          # 본선 조각과 꼭 맞게 노선 점에 붙임
            pd = P[max(i - 12, 0):i + 13]; q = np.linspace(0, len(pd) - 1, 10 * (len(pd) - 1) + 1); pp = curve(pd, q); zz = np.interp(q, np.arange(len(pd)), Z[max(i - 12, 0):i + 13]); jj = cKDTree(pp).query(base)[1]
            pn = np.gradient(pp, axis=0); pn /= np.hypot(*pn.T)[:, None]; pn = np.c_[pn[:, 1], -pn[:, 0]]; base = pp[jj] + pn[jj] * np.einsum('ij,ij->i', base - pp[jj], pn[jj])[:, None] * 0; Y = zz[jj]
        else: d_, j_ = TP.query(base); Y = zt(base, Z[j_], d_) - .03
        cg = int(TP.query(n)[1]) // 100; M = SW[cg]; O = org.setdefault(cg, np.array([n[0], Z[i], n[1]])); W = lambda r, off, h: np.array([base[r, 0] + nr[r, 0] * s * off - O[0], Y[r] + h - O[1], base[r, 1] + nr[r, 1] * s * off - O[2]])
        def rail(rs, f, h=0., wd=.066, mat='head'):       # 레일 한 가닥 (머리 위 · 양옆)
            for r0, r1 in zip(rs, rs[1:]):
                x0, x1 = f(r0), f(r1); w = wd / 2
                for (u0, h0), (u1, h1), mt in (((-w, h), (w, h), mat), ((-w, h - .15), (-w, h), 'rust'), ((w, h), (w, h - .15), 'rust')):
                    q = [W(r0, x0 + u0, h0), W(r1, x1 + u0, h0), W(r1, x1 + u1, h1), W(r0, x0 + u1, h1)]; M.quad(mt, *(q if s > 0 else q[::-1]))
        rs = sorted(set(list(range(k0, k1, 4)) + [k1 - 1])); lift = .004 if main else .002
        for z in (-G, G): rail(rs, lambda r: o[r] + z, lift)
        fr = int(np.argmax(o > 2 * G))                    # 크로싱: 두 레일이 엇갈리는 곳
        if fr:
            rail([max(fr - 2, 0), min(fr + 2, k1 - 1)], lambda r: (o[r] - G + G) / 2 if False else (o[r] - G) * .5 + G * .5, lift - .006, .24, 'frog')
            for f in (lambda r: -G + .075, lambda r: o[r] + G - .075): rail([max(fr - 3, 0), fr, min(fr + 3, k1 - 1)], f, lift + .012, .05, 'rust')      # 가드레일
            for z in (-1, 1): rail([max(fr - 3, 0), fr, min(fr + 3, k1 - 1)], lambda r: G + (z * .11 if z > 0 else 0) + (o[r] - 2 * G) * (z < 0) - (.11 if z < 0 else 0), lift, .05, 'rust')
        for r in np.arange(k0, k1 - 1, .625 if main else 1.25):      # 긴 침목 (갈라지는 쪽으로 늘어남)
            q0 = int(r); u = r - q0; oo = o[q0] * (1 - u) + o[min(q0 + 1, len(o) - 1)] * u
            if oo > (3. if main else 2.5): break          # 그 너머는 측선의 제 침목
            c0 = W(q0, 0, 0) * (1 - u) + W(min(q0 + 1, len(o) - 1), 0, 0) * u
            v = np.array([nr[q0, 0] * s, 0, nr[q0, 1] * s]); w = np.array([tg[q0, 0], 0, tg[q0, 1]]) * .125; x0, x1 = (.9 if main else 1.12) if oo < 2.7 else oo - 1.2, oo + 1.2; y = np.array([0, -.146, 0]); q = [c0 + v * x0 - w + y, c0 + v * x0 + w + y, c0 + v * x1 + w + y, c0 + v * x1 - w + y]; M.quad('tie', *(q if s > 0 else q[::-1]))
            if main:
                for a0, b0 in ((0, 3), (2, 1)): z = [q[a0], q[b0], q[b0] - [0, .13, 0], q[a0] - [0, .13, 0]]; M.quad('tie', *(z if s < 0 else z[::-1]))
        kb = min(k0 + 2, k1 - 1); R3 = np.stack([np.r_[nr[kb, 0], 0, nr[kb, 1]], [0, 1, 0], np.r_[tg[kb, 0], 0, tg[kb, 1]]], 1)                       # 전철기: 상자 · 연결봉
        M.box('box', W(kb, -1.95, -.02), (.55, .34, .95), 'b', R3); M.box('yel', W(kb, -1.95, .16), (.3, .03, .5), 'b', R3); M.box('rust', W(kb, -.6, -.10), (2.4, .04, .06), 'b', R3)
        nsw[0 if main else 1] += 1
        if main: sigs.append((int(np.clip(TP.query(base[0])[1], 1, len(P) - 2)), i))
for f in glob.glob(os.path.join(PRJ, 'models', 'sw', '*.glb')): os.remove(f)
os.makedirs(os.path.join(PRJ, 'models', 'sw'), exist_ok=True); size = 0
for c, M in SW.items(): f = os.path.join(PRJ, 'models', 'sw', f'sw_{c}.glb'); M.save(f); size += os.path.getsize(f); out.append([c, KN['switch'], org[c][0], org[c][1], org[c][2], 0., 1., 1., 0, 0])
print('분기기 본선 %d · 측선 %d · 짧아서 뺌 %d · 구역 %d · %.1f MB' % (*nsw, miss, len(SW), size / 1e6))
# ── 측선 띠: 자갈과 레일을 곡선 · 기울기대로 끊김 없이 이음 → models/sw/rb_<구역>.glb ──
import io
from PIL import Image
pbr = lambda n: os.path.join(PRJ, 'images', 'pbr', n + '.jpg')      # 모든 구역이 한 장을 함께 씀 (구역마다 다시 올리지 않음)
pm = lambda M, n, c, me, ro, t, sc: M.mat_(n, c, me, ro, pbr(t), nrm=pbr(t + '_n'), rtex=pbr(t + '_r') if me == 0 and os.path.exists(pbr(t + '_r')) else None, scale=sc); BED = [(3.2, -.97), (2.6, -.68), (2.12, -.42), (1.74, -.3), (1.3, -.27), (-1.3, -.27), (-1.74, -.3), (-2.12, -.42), (-2.6, -.68), (-3.2, -.97)]; PROF = [('ballast', *a_, *c_) for a_, c_ in zip(BED, BED[1:])]
for z in (-G, G): PROF += [('rust', z + .033, -.15, z + .033, 0), ('head', z + .033, 0, z - .033, 0), ('rust', z - .033, 0, z - .033, -.15)]
PF_ = [BED[k] for k in (0, 3, 6, 9)]; PROFF = [('ballast', *a_, *c_) for a_, c_ in zip(PF_, PF_[1:])] + PROF[len(BED) - 1:]
def chains():                                             # 분기점 사이의 가닥
    seen = set()
    for n in adj:
        if len(adj[n]) == 2: continue
        for v in adj[n]:
            if (n, v) in seen: continue
            c = [n, v]
            while len(adj[c[-1]]) == 2: c.append([x for x in adj[c[-1]] if x != c[-2]][0])
            seen |= {(n, v), (c[-1], c[-2])}; yield c
def beyond(c):                                            # 분기점 너머 가장 곧은 가닥으로 3 m (끝의 방향을 맞춤)
    w = [x for x in adj[c[-1]] if x != c[-2]]; d = V(c[-2], c[-1]); x = max(w, key=lambda x: d @ V(c[-1], x)) if w else None; return np.array(c[-1]) + 3 * (V(c[-1], x) if x is not None and d @ V(c[-1], x) > .8 else d)
CUT = []; RB = {}; RO = {}; km = 0; sec = 0
for c in chains():
    L_ = np.hypot(*np.diff(np.array(c), axis=0).T).sum()
    if L_ < 4: continue
    q = np.vstack([beyond(c[::-1]), np.array(c), beyond(c)]); d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]; t = np.arange(0, d[-1], 1.); q = np.stack([np.interp(t, d, q[:, j]) for j in (0, 1)], 1); q = nd.gaussian_filter1d(q, 3, axis=0, mode='nearest')
    ds, i = TP.query(q); e_ = np.gradient(q, axis=0); e_ /= np.maximum(np.hypot(*e_.T), 1e-6)[:, None]; sd_, si_ = SID.query(q); v_ = SID.data[si_] - q; ok = (sd_ < 7.5) & (np.abs(v_[:, 0] * e_[:, 1] - v_[:, 1] * e_[:, 0]) < 2.6)       & (ds > 2.0) & (ds < LIM + 8) & ((K[i] < 2) | (ds > 58)); ok = nd.binary_closing(np.pad(ok, 12), iterations=9)[12:-12] & (ds > 2.0)
    tt = np.gradient(q, axis=0); tt /= np.maximum(np.hypot(*tt.T), 1e-6)[:, None]; nn = np.c_[tt[:, 1], -tt[:, 0]]
    along = np.einsum('ij,ij->i', q - P[i], np.c_[np.sin(np.radians(hdg[i])), np.cos(np.radians(hdg[i]))]); y = nd.gaussian_filter1d(zt(q, Z[i] + slope[i] * np.clip(along, -6, 6), ds), 4, mode='nearest') - .03
    turn = np.abs(np.gradient(nd.gaussian_filter1d(np.unwrap(np.arctan2(tt[:, 0], tt[:, 1])), 4)))
    lab, k = nd.label(ok)
    for z in range(1, k + 1):
        r = np.nonzero(lab == z)[0]
        if len(r) < 14: continue
        km += len(r); pick = [r[0]]
        for e, s_ in ((r[0], -1), (r[-1], 1)):            # 가닥이 더 이어지는데 끊은 끝
            if min(e, len(q) - 1 - e) > 12 and ds[e] > 6: CUT.append((q[e], tt[e] * s_, ds[e], i[e], int(K[np.clip(i[e] - 2, 0, None):i[e] + 3].max())))
        for a in r[1:]:                                   # 굽은 곳은 3 m · 곧은 곳은 20 m 마다 한 단면
            if turn[pick[-1]:a + 1].sum() > .012 and a - pick[-1] >= 3 or a - pick[-1] >= 20 or a == r[-1] or i[a] // 100 != i[pick[-1]] // 100: pick.append(a)
        for a, b_ in zip(pick, pick[1:]):
            cg = int(i[a]) // 100
            if cg not in RB: M = RB[cg] = Mesh(); M.mat_('ballast', '#cfc6ba', 0, .95, pbr('ballast5'), nrm=pbr('ballast5_n')); M.mat_('head', '#a9adb0', .9, .4); M.mat_('rust', '#5b4030', .1, .85); RO[cg] = np.array([q[a, 0], y[a], q[a, 1]])
            O = RO[cg]; sec += 1
            f = lambda e, x, h: np.array([q[e, 0] + nn[e, 0] * x - O[0], y[e] + h - O[1], q[e, 1] + nn[e, 1] * x - O[2]])
            for mt, x0, h0, x1, h1 in (PROF if min(ds[a], ds[b_]) < 40 else PROFF):      # 본선에서 40 m 밖의 노반은 세 면
                nx, ny = h1 - h0, x0 - x1; w = np.hypot(nx, ny); N_ = lambda e: [nn[e, 0] * nx / w, ny / w, nn[e, 1] * nx / w]; ln = np.hypot(x1 - x0, h1 - h0)
                if mt == 'rust': N_ = lambda e, g_=(1 if h1 > h0 else -1): [nn[e, 0] * g_, 0, nn[e, 1] * g_]
                A, B_, C, D = f(a, x0, h0), f(b_, x0, h0), f(b_, x1, h1), f(a, x1, h1); ua, ub, v0 = t[a] / 14, t[b_] / 14, 0.
                RB[cg].tri(mt, [A, D, C, A, C, B_], [N_(a), N_(a), N_(b_), N_(a), N_(b_), N_(b_)], [(v0, ua), (v0 + ln / 3.5, ua), (v0 + ln / 3.5, ub), (v0, ua), (v0 + ln / 3.5, ub), (v0, ub)])
np_ = 0
for n in range(0, len(BRN), 1):                           # 분기 노선 다리의 기둥 (20 m 마다)
    x, z, y, gr, hh, fl, dm, i = BRN[n]; cg = int(i) // 100; h = y - gnd(np.array([[x, z]]))[0]
    if not fl or dm < 55 or h < 3.2 or cg not in RB or n % 2: continue
    M = RB[cg]; O = RO[cg]; np_ += 1; 'conc' in M.mat or M.mat_('conc', '#a6a49c', 0, .9); M.box('conc', np.array([x, y - 2. - (h - 1) / 2, z]) - O, (2.6, h - 1, 1.3), 'b', np.stack([np.r_[bu_[n, 1], 0, -bu_[n, 0]], [0, 1, 0], np.r_[bu_[n, 0], 0, bu_[n, 1]]], 1))
print('분기 노선 다리 기둥', np_)
size = 0
for c, M in RB.items(): f = os.path.join(PRJ, 'models', 'sw', f'rb_{c}.glb'); M.save(f); size += os.path.getsize(f); out.append([c, KN['ribbon'], RO[c][0], RO[c][1], RO[c][2], 0., 1., 1., 0, 0])
print('측선 띠 %.1f km · 단면 %d · 구역 %d · %.1f MB' % (km / 1000, sec, len(RB), size / 1e6))
a0 = RB[min(RB)].m['head']; v = np.concatenate(a0[0])[:3]; print('윗면 방향 (양수 = 위)', np.cross(v[1] - v[0], v[2] - v[0])[1])
# ── 신호기: 역마다 본선 분기의 양 끝, 분기 20 m 바깥 ──
for g in GP:
    w = [q for q in sigs if abs(q[1] - g) < 80]
    if not w: continue
    for i, d in ((min(q[1] for q in w) - 3, 1), (max(q[1] for q in w) + 3, -1)):
        if not 0 < i < len(P) or K[i]: continue
        for s in (1, -1):
            p = P[i] + left(i) * s * d * 2.75
            if SID.query(p)[0] > 5.6: put('signal', p, Z[i], hdg[i] + (180 if d > 0 else 0)); break
# ── 역사 ──
BIG = {'영주', '동해'}; OWN = {'강릉': 'st_gn', '양원': 'st_yang', '승부': 'st_seung', '도경리': 'st_wood'}; HALT = {'문단', '봉성', '녹동', '흥전', '나한정', '안인', '마차리'}; MID = {'봉화', '춘양', '석포', '철암', '통리', '도계', '묵호', '신기', '옥계', '정동진'}
SIZE = {'st_big': (42, 14), 'st_mid': (24, 9), 'st_small': (15, 8), 'st_halt': (6, 3.2), 'st_yang': (4.6, 2.8), 'st_seung': (11, 6), 'st_wood': (16, 7), 'st_gn': (38, 11)}
# 선로가 노선에서 옆으로 떨어진 거리 (왼쪽 +) — 1 m 마다 찍은 모든 선로
RP = [curve(P, np.arange(0, len(P) - 1, .1))]
for n in list(adj):
    for v_ in adj[n]:
        if n < v_: k = max(2, int(np.hypot(v_[0] - n[0], v_[1] - n[1])) + 1); RP.append(np.stack([np.linspace(n[j], v_[j], k) for j in (0, 1)], 1))
RP = np.concatenate(RP); rail_ = cKDTree(RP)
def lat(q, i): return float((np.asarray(q) - P[i]) @ left(i))
def along(q, i): return float((np.asarray(q) - P[i]) @ np.array([np.sin(np.radians(hdg[i])), np.cos(np.radians(hdg[i]))]))
def tracks(i):                                            # 노선 점 i 를 가로지르는 선로들의 옆 거리
    q = RP[rail_.query_ball_point(P[i], 75)] - P[i]; a = np.radians(hdg[i]); y = q @ [np.sin(a), np.cos(a)]; x = np.sort(np.round((q @ left(i))[np.abs(y) < 1.6], 1)); return [float(np.mean(c)) for c in np.split(x, np.nonzero(np.diff(x) > 1.2)[0] + 1) if len(c)]
PLM = {}; PLO = {}; site = []; used = []; log = []; PLS = []      # PLS: (역 번호 0 = 없음, [(i, 안쪽, 바깥쪽)])
def fit(rows):                                            # 승강장 폭을 선로에서 1.68 m 떨어지게 맞춤 · 앞뒤로 매끈하게
    o = []
    for i, a, b_ in rows:
        if not 0 < i < len(P) - 1 or K[i]: continue
        m = (a + b_) / 2; t = tracks(i); lo = max([x for x in t if x <= m] or [-99]); hi = min([x for x in t if x > m] or [99]); a, b_ = max(a, lo + 1.68), min(b_, hi - 1.68)
        if lo > -90 and a - lo - 1.68 < 2.2: a = lo + 1.68      # 선로 옆이면 가장자리를 선로에 붙임
        if hi < 90 and hi - 1.68 - b_ < 2.2: b_ = hi - 1.68
        if b_ - a > 2: o.append((i, a, b_, lo > -90 and a - lo < 1.8, hi < 90 and hi - b_ < 1.8))
    out_ = []
    for r in np.split(np.arange(len(o)), np.nonzero(np.diff([q[0] for q in o]) != 1)[0] + 1) if o else []:
        if len(r) < 4: continue
        q = [o[j] for j in r]; w = np.array([[x[1], x[2]] for x in q]); 
        for k_, e_ in ((0, 3), (1, 4)):                     # 비탈 땅이 승강장 위로 올라오는 데까지는 좁힘 (3 m 는 남김)
            if np.mean([x[e_] for x in q]) > .5: continue
            wd_ = []
            for x, (a, b_) in zip(q, w):
                c_ = (a, b_)[1 - k_]; g_ = 1 if k_ else -1; t_ = np.arange(3., b_ - a + .01, .5) if b_ - a > 3 else np.array([b_ - a]); hi_ = gnd(P[x[0]] + left(x[0]) * (c_ + g_ * t_)[:, None]) > Z[x[0]] + .3; wd_.append(t_[max(int(hi_.argmax()) - 1, 0)] if hi_.any() else t_[-1])
            w[:, k_] = w[:, 1 - k_] + (1 if k_ else -1) * np.minimum(np.abs(w[:, k_] - w[:, 1 - k_]), np.percentile(wd_, 15))
        for k_, e_ in ((0, 3), (1, 4)):                     # 선로에 붙지 않은 가장자리는 곧게 (자료의 윤곽을 10 m 마다 재면 톱니가 됨)
            if not np.mean([x[e_] for x in q]) > .5: v_ = nd.gaussian_filter1d(nd.median_filter(w[:, k_] - w[:, 1 - k_], 9, mode='nearest'), 2, mode='nearest'); w[:, k_] = w[:, 1 - k_] + v_
        w = nd.gaussian_filter1d(w, 1, axis=0, mode='nearest'); out_.append([(x[0], a, b_, x[3], x[4]) for x, (a, b_) in zip(q, w)])
    return out_
def plat(rows, st):                                       # 이어진 승강장 입체: 콘크리트 · 흰 가장자리 · 노란 안전선
    if st == len(NM): rows = [q for q in rows if q[0] > GP[-1] - 14]
    if len(rows) < 2: return
    dn_ = {rows[0][0]: .72, rows[-1][0]: .72} if len(rows) >= 7 else {}      # 양 끝 10 m 는 경사로로 내려옴 (칼로 자른 듯 끝나지 않게)
    for r, n_ in zip(rows, rows[1:]):
        i, a0, b0, ea, eb = r; j, a1, b1 = n_[:3]; cg = i // 100
        if cg not in PLM: M = PLM[cg] = Mesh(); pm(M, 'conc', '#918c83', 0, .9, 'pave', 2.4); pm(M, 'side', '#8d8980', 0, .95, 'conc', 2.); pm(M, 'edge', '#a5a196', 0, .9, 'conc', 1.4); pm(M, 'yel', '#c39a32', 0, .75, 'dots', .3); PLO[cg] = np.array([P[i][0], Z[i], P[i][1]])
        M, O = PLM[cg], PLO[cg]; f = lambda k, x, h: np.array([P[k][0] + left(k)[0] * x - O[0], Z[k] + h - (dn_.get(k, 0) if h > 0 else 0) - O[1], P[k][1] + left(k)[1] * x - O[2]])
        def top(mt, x0, x1, u0, u1, h):                   # x0 < x1 (왼쪽이 큼)
            sc_ = M.ext[mt][3]; b0 = 0 if mt != 'yel' else x0; b1 = 0 if mt != 'yel' else u0; uv = [((x - (b0 if k == i else b1)) / sc_, k * STEP / (1.2 if mt == 'yel' else sc_)) for k, x in ((i, x1), (i, x0), (j, u0), (i, x1), (j, u0), (j, u1))]      # 줄눈이 선로와 나란하게
            M.tri(mt, [f(i, x1, h), f(i, x0, h), f(j, u0, h), f(i, x1, h), f(j, u0, h), f(j, u1, h)], np.tile([0, 1, 0], (6, 1)), uv)
        top('conc', a0, b0, a1, b1, .5)
        for e, x0, x1, s_ in ((ea, a0, a1, 1), (eb, b0, b1, -1)):
            if e: top('edge', min(x0, x0 + s_ * .45), max(x0, x0 + s_ * .45), min(x1, x1 + s_ * .45), max(x1, x1 + s_ * .45), .515); top('yel', min(x0 + s_ * .8, x0 + s_ * 1.1), max(x0 + s_ * .8, x0 + s_ * 1.1), min(x1 + s_ * .8, x1 + s_ * 1.1), max(x1 + s_ * .8, x1 + s_ * 1.1), .515)
            q = [f(i, x0, .515), f(j, x1, .515), f(j, x1, -1.8), f(i, x0, -1.8)]; M.quad('side', *(q if s_ < 0 else q[::-1]))
    for k, s_ in ((rows[0], 1), (rows[-1], -1)): q = [f_ for f_ in (lambda i, a, b_: [np.array([P[i][0] + left(i)[0] * x - PLO[rows[0][0] // 100][0], Z[i] + h - (dn_.get(i, 0) if h > 0 else 0) - PLO[rows[0][0] // 100][1], P[i][1] + left(i)[1] * x - PLO[rows[0][0] // 100][2]]) for x, h in ((a, .5), (b_, .5), (b_, -1.8), (a, -1.8))])(*k[:3])]; PLM[rows[0][0] // 100].quad('side', *(q if s_ < 0 else q[::-1])); PLM[rows[0][0] // 100].quad('side', *(q if s_ > 0 else q[::-1]))
    for i, a, b_, *_ in rows: clear.extend([i] + [int(v) for v in P[i] + left(i) * (a + b_) / 2])
    PLS.append((st, rows))
clear = json.load(open(os.path.join(PRJ, 'data', 'wet_c.json'))); GA = np.array([g for _, g, _, _ in J['base']]); BASE = {}
# 1) 자료에 있는 승강장
ALLR = []
for q in real_platforms():
    q = np.concatenate([np.linspace(a, b_, max(2, int(np.hypot(*(b_ - a)) / 2))) for a, b_ in zip(q, q[1:])]); d, i = TP.query(q); k = int(np.argmin(np.hypot(*(P[GA] - q.mean(0)).T))); st = k + 1 if np.hypot(*(P[GA[k]] - q.mean(0))) < 420 else 0
    if st and NM[st - 1] == '강릉': continue
    rows = []
    for j in range(i.min(), i.max() + 1):
        x = [lat(p, j) for p in q[np.abs(i - j) <= 1]]
        if x: a, b_ = min(x), max(x); m = (a + b_) / 2; rows.append((j, min(a, m - 2), max(b_, m + 2)))
    ALLR.append((st, rows))
for st, rows in ALLR:                                     # 나란한 승강장은 끝을 맞춤 (60 m 안의 차이만 · 선로 사이가 비는 데까지)
    ot = [q[1] for q in ALLR if q[0] == st] if st else [rows]; hi_ = max(o[-1][0] for o in ot if abs(o[-1][0] - rows[-1][0]) <= 6); lo_ = min(o[0][0] for o in ot if abs(o[0][0] - rows[0][0]) <= 6)
    rows = [(j, *rows[0][1:]) for j in range(lo_, rows[0][0])] + rows + [(j, *rows[-1][1:]) for j in range(rows[-1][0] + 1, hi_ + 1)]
    for r in fit(rows):
        m = np.mean([(a + b_) / 2 for _, a, b_, *_ in r])
        if any(s_ == st and abs(np.mean([(a + b_) / 2 for _, a, b_, *_ in t_]) - m) < 3 and abs(t_[0][0] - r[0][0]) < 12 for s_, t_ in PLS): continue      # 같은 승강장의 두 가장자리 선
        plat(r, st)
print('자료의 승강장', len(PLS), end=' · ')
# 2) 자료가 없는 역: 본선과 이웃 선로 사이가 7 m 넘게 벌어진 곳 = 섬식 승강장 자리 · 없으면 역사 쪽 바깥
for si, g, sd, bs in J['base']:
    nme = NM[si - 1]; b_ = None if nme == '강릉' else real_station(nme, P[g], 500); t = tracks(g); L_ = [x for x in t if x > 1.5]; R_ = [x for x in t if x < -1.5]
    if b_ is not None: sd = 1 if lat(b_.mean(0), g) > 0 else -1
    elif nme == '강릉': sd = -1                           # 옛 역사는 시내 쪽
    elif not L_ or not R_: sd = 1 if len(L_) <= len(R_) else -1
    if not any(s_ == si for s_, _ in PLS):
        n_ = 6 if WT[si - 1] == 0 else 10; c = [(h - l, l, h) for l, h in zip(t, t[1:]) if 7 < h - l < 16 and l > -14 and h < 14]; c.sort(key=lambda q: abs(q[1] + q[2]))
        if c: _, l, h = c[0]; a, e = l + 1.68, h - 1.68; near = min((abs(l), 0), (abs(h), 1))[1]; a, e = (a, min(e, a + 7)) if near == 0 else (max(a, e - 7), e)
        else:
            x = 0.
            for v in sorted([v * sd for v in t if v * sd > 0]):      # 역사 쪽으로 붙어 있는 선로 바깥
                if v - x < 6.5: x = v
            a, e = sorted((sd * (x + 1.68), sd * (x + 5.6)))
        for r in fit([(i, a, e) for i in range(g - n_, g + n_ + 1)]): plat(r, si)
    BASE[si] = (g, sd, max([v * sd for i in range(g - 9, g + 10, 3) if 0 < i < len(P) for v in tracks(i) if v * sd < 46] + [3.] + [max(q[1] * sd, q[2] * sd) for s_, r in PLS if s_ == si for q in r]), b_)
print('승강장', len(PLS), '없는 역', [NM[q[0] - 1] for q in J['base'] if not any(s_ == q[0] for s_, _ in PLS)])
# 3) 역사 · 설비
for si, (g, sd, bs, foot) in BASE.items():
    nme = NM[si - 1]; kd = OWN[nme] if nme in OWN else 'st_big' if nme in BIG else 'st_halt' if nme in HALT else 'st_mid' if nme in MID else 'st_small'; w, d = SIZE[kd]
    if nme == '영주': used.append(tuple(foot[:-1].mean(0))); foot = np.array([[-459.2, -2137.5], [-427., -2051.8], [-456.8, -2040.2], [-486., -2123.5], [-459.2, -2137.5]])      # 항공사진의 자리 (건물 자료는 옛 윤곽)
    if foot is not None:                                  # 실제 건물의 자리 · 크기 · 방향 (가장 작은 네모)
        best = None
        for a in range(0, 90, 2):
            u = np.array([np.cos(np.radians(a)), -np.sin(np.radians(a))]); v_ = np.array([np.sin(np.radians(a)), np.cos(np.radians(a))]); x, y = foot @ u, foot @ v_; ar = np.ptp(x) * np.ptp(y)
            if best is None or ar < best[0]: best = (ar, a, u * (x.min() + x.max()) / 2 + v_ * (y.min() + y.max()) / 2, np.ptp(x), np.ptp(y))
        _, yw, p, a, e = best
        if e > a: yw += 90; a, e = e, a
        kd = 'st_small' if kd == 'st_halt' and a > 9 else kd; w, d = SIZE[kd]; sx, sz = np.clip(a / w, .6, 1.6), np.clip(e / d, .6, 1.6); log.append(nme); used.append(tuple(foot[:-1].mean(0)))
    else:                                                 # 가장 바깥 선로와 승강장 너머 · 모든 선로에서 8 m 넘게
        yw = hdg[g] + 90; sx = sz = 1.
        for e in np.arange(bs + d / 2 + 5, 90, 2):
            p = P[g] + left(g) * sd * e
            if rail_.query(p)[0] > d / 2 + 7: break
    f = np.array([np.sin(np.radians(yw)), np.cos(np.radians(yw))]); yw += 180 if f @ (P[TP.query(p)[1]] - p) < 0 else 0
    q = [p + np.array([np.cos(np.radians(yw)), -np.sin(np.radians(yw))]) * a_ * w * sx / 2 + np.array([np.sin(np.radians(yw)), np.cos(np.radians(yw))]) * b_ * d * sz / 2 for a_ in (-1, 0, 1) for b_ in (-1, 0, 1)]
    away = p - P[TP.query(p)[1]]; away /= max(np.hypot(*away), .1); mv_ = 0.      # 승강장 · 선로에 걸치면 바깥으로 비킴
    def hit():
        for v_ in np.concatenate([np.linspace(q[a_], q[b_], 12) for a_, b_ in ((0, 2), (2, 8), (8, 6), (6, 0))]):
            j = int(TP.query(v_)[1]); x_ = lat(v_, j)
            if rail_.query(v_)[0] < 3.2 or any(r_[0] == j and r_[1] - .8 < x_ < r_[2] + .8 for _, rr in PLS for r_ in rr): return True
        return False
    while mv_ < 14 and hit(): p = p + away * .5; q = [v_ + away * .5 for v_ in q]; mv_ += .5
    if mv_: print('역사를 비킴', nme, mv_)
    y = float(np.percentile(gnd(q), 70)); put(kd, p, y, yw + (180 if kd == 'st_gn' else 0), sx, sz, si); site.append((*p, max(w * sx, d * sz))); mine = [r for s_, r in PLS if s_ == si]; big = kd in ('st_big', 'st_mid', 'st_gn'); GN = p + away * 14 if kd == 'st_gn' else np.array([1e9, 0.])
    for n_, r in enumerate(mine):
        c = min(range(len(r)), key=lambda k: abs(r[k][0] - g)); m = lambda k: P[r[k][0]] + left(r[k][0]) * (r[k][1] + r[k][2]) / 2
        for k in range(1, len(r) - 1):
            i = r[k][0]; wd = r[k][2] - r[k][1]; e = k - c; roof = big and nme != '영주' and wd > 3.6 and abs(e + .5) < (6 if kd == 'st_big' else 3)
            if roof: put('canopy', m(k) - left(i) * .5, Z[i], hdg[i], st=si, g=i)
            elif k % 2 == 0: put('lamp', m(k), Z[i], hdg[i], g=i)
            if e in (-3, 2) and kd not in ('st_halt', 'st_yang'): put('bench', m(k), Z[i], hdg[i], g=i)
        if n_ == 0: k = min(max(c + (7 if big else 4), 1), len(r) - 2); put('board', m(k), Z[r[k][0]], hdg[r[k][0]] + 90, st=si, g=r[k][0])
    if nme == '승부': i = g - 4; put('poem', P[i] + left(i) * sd * (bs + 5), Z[i], hdg[i] + 90 + (0 if sd < 0 else 180), st=si)      # 시비 (바위)
    if nme == '동해' and mine:                   # 승강장과 역사를 잇는 육교: 가장 먼 승강장 ~ 역사 앞
        i = int(TP.query(p)[1]); i = min(max(i, max(r[0][0] for r in mine) + 2), min(r[-1][0] for r in mine) - 2); far_ = min((q[1] + q[2]) / 2 * sd for r in mine for q in r if q[0] == i); to_ = lat(p, i) * sd - d * sz / 2 - 3; put('footbridge', P[i] + left(i) * sd * (far_ + to_) / 2, Z[i], hdg[i], (to_ - far_) / 23.2, 1.)
size = 0
for c, M in PLM.items(): f = os.path.join(PRJ, 'models', 'sw', f'pf_{c}.glb'); M.save(f); size += os.path.getsize(f); out.append([c, KN['plat'], PLO[c][0], PLO[c][1], PLO[c][2], 0., 1., 1., 0, 0])
json.dump([[int(s_), [[int(v[0]), float(v[1]), float(v[2])] for v in rr]] for s_, rr in PLS], open(os.path.join(OUT, 'plats.json'), 'w'))
J['base'] = [[si, g, sd, bs] for si, (g, sd, bs, _) in BASE.items()]
# ── 민가: 실제 건물 (역사와 겹치면 뺌) + 건물 자료가 거의 없는 역 둘레의 단순한 마을 ──
hs = json.load(open(os.path.join(OUT, 'houses_raw.json'))); hs = [hs[i:i + 9] for i in range(0, len(hs), 9) if np.hypot(hs[i + 1] - GN[0], hs[i + 3] - GN[1]) > 40]; S_ = np.array(site); n0 = len(hs)
hs = [h for h in hs if (np.hypot(S_[:, 0] - h[1], S_[:, 1] - h[3]) > S_[:, 2] / 2 + max(h[5], h[6]) / 2).all()]; cut = n0 - len(hs); raw_h = {tuple(h[:4]) for h in hs}
VIL = {'문단': 10, '봉화': 34, '봉성': 10, '법전': 14, '춘양': 42, '녹동': 7, '임기': 10, '현동': 18, '분천': 18, '양원': 4, '승부': 5, '동점': 14, '철암': 62, '백산': 14, '동백산': 16, '통리': 40, '심포리': 0, '흥전': 8, '나한정': 7, '도계': 46, '마차리': 8, '신기': 10, '미로': 8, '도경리': 6, '옥계': 30, '정동진': 24, '안인': 6}      # 자료에 없는 집을 어림한 수 (자리는 실제가 아님)
TOWN = {'봉화', '춘양', '철암', '통리', '도계', '옥계'}; rng = np.random.default_rng(23); road = {}; allr = rail_; wat = [np.array(q) for f in feats('p_water.geojson') for q in ([xz(f['geometry']['coordinates'][0])] if f['geometry']['type'] == 'Polygon' else [xz(w[0]) for w in f['geometry']['coordinates']])]; WT_ = cKDTree(np.concatenate(wat)); made = 0
from PIL import ImageDraw
_i = Image.new('L', (H.shape[1] , H.shape[0]), 0); _d = ImageDraw.Draw(_i); [_d.polygon([((x - GX0) / CELL, (z - GZ0) / CELL) for x, z in q], fill=1) for q in wat if len(q) > 2]; WM = np.array(_i) > 0      # 물을 땅 격자 (8 m) 에 한 번 칠함
def wetp(p): return bool(WM[min(max(int(round((p[1] - GZ0) / CELL)), 0), H.shape[0] - 1), min(max(int(round((p[0] - GX0) / CELL)), 0), H.shape[1] - 1)])
# 역 앞 길: 선로와 나란히 · 이미 있는 건물을 가장 적게 지나는 거리로 · 물과 비탈에서는 끊음
TW = {}; TO = {}
PI_ = np.zeros(len(P) + 9, bool)      # 승강장이 있는 노선 점
for _, rows in PLS:
    for r in rows: PI_[r[0]] = True
ROADTEX = os.path.join(PRJ, 'images', 'road.jpg'); CROPTEX = os.path.join(PRJ, 'images', 'crop.jpg')
CROPS = ('rice', 'rice2', 'rice3', 'stub', 'leaf'); CUP = [.445, .89, -.089]      # 작물 윗면의 법선: 해를 비스듬히 등져 역광에서 판처럼 하얗게 번쩍이지 않음 (잎은 거울이 아님)
def tw(cg, p):
    if cg not in TW:
        M = TW[cg] = Mesh(); TO[cg] = np.array([p[0], Z[cg * 100 + 50 if cg * 100 + 50 < len(Z) else -1], p[1]])
        for n_, c_, r_ in (('road', '#5c5b58', .9), ('mark', '#ffffff', .9), ('lane', '#85817a', .92), ('pad', '#3c3b39', .9), ('bank', '#cfc8b4', .95), ('far', '#535c2f', .95), ('wall', '#9a968b', .95), ('line', '#b9a04c', .8), ('edge', '#c4c2ba', .8), ('rice', '#7d9a52', 1.), ('rice2', '#71904c', 1.), ('rice3', '#8da65d', 1.), ('stub', '#6c8451', 1.), ('leaf', '#5d7a45', 1.), ('soil', '#77634a', .95), ('pool', '#46544a', .05), ('stem', '#566d36', .95), ('rk1', '#a8a399', .92), ('rk2', '#8d8981', .92), ('rk3', '#bcb6aa', .92)): M.mat_(n_, c_, 0, r_, ROADTEX if n_ == 'mark' else os.path.join(PRJ, 'images', 'field.jpg') if n_ == 'bank' else CROPTEX if n_ in ('rice', 'rice2', 'rice3', 'stub', 'leaf') else None, scale=9. if n_ == 'bank' else 24. if n_ in ('rice', 'rice2', 'rice3', 'stub', 'leaf') else None)
    return TW[cg], TO[cg]
HX = np.array([[h[1], h[3], max(h[5], h[6]) / 2] for h in hs] + [list(q) for q in site]); HT = cKDTree(HX[:, :2]); PV = curve(P, np.arange(0, len(P) - 1, .25))
def bump(p, r): return any(np.hypot(*(HX[j, :2] - p)) < HX[j, 2] + r for j in HT.query_ball_point(p, 60))
# 실제 도로 (build/p_road.geojson) 를 땅에 입힘 · 다리는 곧게 띄움 · 선로와 만나면 건널목
RW = {'motorway': 11, 'trunk': 10, 'primary': 10, 'secondary': 8, 'tertiary': 7, 'residential': 5, 'unclassified': 5, 'living_street': 5, 'service': 3.6, 'track': 2.8}; rk = 0; rpts = []; rinf = []; under = 0
RD = []; cand = []; BRK = np.r_[0, brk, len(P)]
LFT = np.array([left(i) for i in range(len(P))]); why = collections.Counter(); bad_ = []
def push(f_, w, ks):                                      # 선로에 바짝 붙은 나란한 길은 바깥으로 비켜 줌 (건너는 자리 둘레 16 m 는 그대로)
    d_, j = rail_.query(f_); need = max(w, 5) / 2 + 3.5 - d_; idx = np.arange(len(f_)); m = need > 0
    for k in ks: m &= np.abs(idx - k) > 16
    if not m.any() or len(f_) < 8: return f_
    v = f_ - rail_.data[j]; mv_ = np.where(m[:, None], v / np.maximum(d_, .3)[:, None] * need[:, None], 0.); g_ = f_ + mv_; e = nd.gaussian_filter1d(g_, 3, axis=0, mode='nearest'); k_ = np.clip(np.minimum(idx, idx[::-1]) / 9, 0, 1)[:, None]; return g_ * (1 - k_) + e * k_      # 끝은 그대로 두고 9 m 에 걸쳐 섞음 → 다음 길과 꺾이지 않게 이어짐
def bend(f_, k):                                          # 선로와 너무 비스듬히 만나는 길: 건너는 자리에서 50 도로 꺾음
    i = int(TP.query(f_[k])[1]); a, b_ = max(k - 6, 0), min(k + 6, len(f_) - 1); u = f_[b_] - f_[a]; u /= np.hypot(*u); t = np.array([np.sin(np.radians(hdg[i])), np.cos(np.radians(hdg[i]))])
    if abs(u @ t) <= .95 or k < 34 or len(f_) - k < 35: return f_, k
    n = left(i); v = t * np.sign(u @ t) * .64 + n * np.sign((f_[k + 24] - f_[k - 24]) @ n) * .77; c = f_[k]; p = np.array([f_[k - 33], f_[k - 26], c - v * 7, c, c + v * 7, f_[k + 26], f_[k + 33]]); s = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]
    from scipy.interpolate import PchipInterpolator
    q = PchipInterpolator(s, p)(np.arange(0, s[-1], 1.)); q = nd.gaussian_filter1d(q, 2, axis=0, mode='nearest'); return np.vstack([f_[:k - 33], q, f_[k + 33:]]), k - 33 + int(np.hypot(*(q - c).T).argmin())
def road_(f_, w, k):
    if k is not None and len(f_) > 9: f_, k = bend(f_, k)
    RD.append([f_, w, False, None, None, None])
    if k is None or len(f_) < 9: return
    i = int(TP.query(f_[k])[1]); no = lambda t: (why.update([t]), bad_.append((i, t)))
    if K[i]: return
    if min(abs(BRK - i)) < 3: return no('구간 끝')
    a, b_ = max(k - 6, 0), min(k + 6, len(f_) - 1); u = f_[b_] - f_[a]; u /= np.hypot(*u); tk_ = np.array([np.sin(np.radians(hdg[i])), np.cos(np.radians(hdg[i]))]); h = np.concatenate([gnd(f_[max(k - 26, 0):max(k - 13, 1)]), gnd(f_[min(k + 13, len(f_) - 1):k + 26])]) - Z[i]
    hm = float(np.median(h)) if len(h) else 0.
    if hm > 2.6:                    # 깎은 땅 위를 건너는 길 = 자료에 표시가 없는 고가 → 가운데 44 m 를 다리로
        a, b_ = max(k - 22, 0), min(k + 22, len(f_) - 1); a = 0 if a < 7 else a; b_ = len(f_) - 1 if len(f_) - 1 - b_ < 7 else b_; RD.pop(); over_.append(i)
        RD.extend([f_[u0:u1 + 1], w, b0, None, None, None] for u0, u1, b0 in ((0, a, False), (a, b_, True), (b_, len(f_) - 1, False)) if u1 - u0 > 5); return
    if hm < -4.6: return no('높이 %.1f' % hm)
    if abs(u @ tk_) > .95: return no('비스듬함')
    if PI_[max(i - 2, 0):i + 3].any(): return no('승강장')
    w_ = f_[k] - P[i]; o_ = P[i] + tk_ * (w_ @ tk_ - (w_ @ left(i)) / (u @ left(i)) * (u @ tk_)); cand.append((-w + abs(hm), i, len(RD) - 1, o_, u))
over_ = []; KB = nd.maximum_filter1d((K == 1).astype(np.uint8), 5) > 0
WAY = feats('p_road.geojson') + [{'properties': {'cls': 'track', 'flag': ''}, 'geometry': f['geometry']} for f in feats('p_lane.geojson')]      # 도로 + 농로
import shapely, shapely.ops, shapely.geometry             # 자료가 잘게 끊어 놓은 같은 길은 한 줄로 이음 → 이음새에 턱이 생기지 않음
grp_ = collections.defaultdict(list); [grp_[(f['properties']['cls'], f['properties']['flag'])].append(shapely.geometry.shape(f['geometry'])) for f in WAY]; n_ = len(WAY)
WAY = [{'properties': {'cls': c, 'flag': fl}, 'geometry': shapely.geometry.mapping(g)} for (c, fl), gs in grp_.items() for g in shapely.get_parts(shapely.ops.linemerge(shapely.MultiLineString([l for x in gs for l in shapely.get_parts(x)])))]; print('길 조각', n_, '→', len(WAY))
for f in WAY:
    pr = f['properties']; g = f['geometry']
    if 'tunnel' in pr['flag']: continue
    for c in (g['coordinates'] if g['type'].startswith('Multi') else [g['coordinates']]):
        q = warp(xz(c)); d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]
        if d[-1] < 6: continue
        br = 'bridge' in pr['flag']; t = np.linspace(0, d[-1], max(2, int(d[-1]) + 1)); f_ = np.stack([np.interp(t, d, q[:, j]) for j in (0, 1)], 1); w_ = RW[pr['cls']]
        if br or pr['cls'] == 'motorway': RD.append([f_, w_, br, None, None, None]); continue
        dd, ii = TP.query(f_); sg = np.sign(np.einsum('ij,ij->i', f_ - P[ii], LFT[ii])); ks = [int(k) for k in np.nonzero((sg[1:] * sg[:-1] <= 0) & (np.minimum(dd[1:], dd[:-1]) < 1.2))[0]]; ks = [k for n_, k in enumerate(ks) if n_ == 0 or k - ks[n_ - 1] > 8]
        f_ = push(f_, w_, ks); cuts = [0] + [(u0 + u1) // 2 for u0, u1 in zip(ks, ks[1:])] + [len(f_) - 1]        # 선로를 두 번 넘게 건너는 길 (회전교차로) 은 건널 때마다 한 토막
        for n_, (u0, u1) in enumerate(zip(cuts, cuts[1:])):
            if u1 - u0 > 2: road_(f_[u0:u1 + 1], w_, ks[n_] - u0 if ks else None)
# 건널목 고르기: 넓은 길 먼저 · 판끼리 겹치지 않으면 모두 둠 (나뉜 차로 · 시내의 촘촘한 길) · 선로가 많은 구내에는 두지 않음
XS = []; NOG = set(); up_ = np.array([0, 1, 0])
for _, i, r, o_, u in sorted(cand, key=lambda q: q[:3]):
    wn_ = lambda r, u: RD[r][1] / 2 / max(abs(u @ left(i)), .3)
    if any(np.hypot(*(o_ - x[2])) < (wn_(r, u) + wn_(x[1], x[3])) * (0 if abs(u @ x[3]) > .8 else 1) - .5 for x in XS): why.update(['겹침']); bad_.append((i, '겹침')); continue
    s_ = np.arange(-40, 40.1, .25); on = rail_.query(o_ + u * s_[:, None])[0] < .3; e = s_[on]
    if not len(e): continue
    a = b_ = float(e[np.abs(e).argmin()])                 # 이어진 선로 묶음 (사이 9 m 안)
    for v_ in e[e > b_]: b_ = v_ if v_ - b_ < 9 else b_
    for v_ in e[e < a][::-1]: a = v_ if a - v_ < 9 else a
    if b_ - a > 24: why.update(['선로 많음']); bad_.append((i, '선로 많음')); continue
    if any(np.hypot(*(o_ - x[2])) < (wn_(r, u) + wn_(x[1], x[3])) * .8 for x in XS): NOG.add(r)      # 나란한 차로가 판을 나눠 쓰는 곳은 차단기를 겹쳐 세우지 않음
    sn_ = abs(u @ left(i)); XS.append((i, r, o_, u, a - 2.3 / sn_, b_ + 2.3 / sn_)); RD[r][3] = XS[-1]
def skew(i, u):                                           # 비스듬한 건널목: 옆으로 1 m 갈 때 판 가장자리가 길을 따라 밀리는 거리
    k = np.array([np.sin(np.radians(hdg[i])), np.cos(np.radians(hdg[i]))]); a = abs(k @ [u[1], -u[0]]); return abs(k @ u) / a if a > .3 else 0.
def slab(M, O, mt, a, b_, w, uv=None): M.tri(mt, [a + w - O, a - w - O, b_ - w - O, a + w - O, b_ - w - O, b_ + w - O], np.tile([0, 1, 0], (6, 1)), uv)
v3 = lambda p, y: np.array([p[0], y, p[1]])
for i, r, o_, u, s0, s1 in XS:                           # 선로 위: 레일 윗면 높이의 고무 판 (레일 옆 7 cm 홈) · 흰 테두리 · 정지선 · 경보기 · 차단봉
    wd = RD[r][1]; hw = wd / 2 + .3; M, O = tw(i // 100, o_); w = v3([u[1], -u[0]], 0) * hw; s_ = np.arange(s0, s1 + .01, .05); d_ = rail_.query(o_ + u * s_[:, None])[0]; sn_ = abs(u @ left(i)); d_ = np.abs(d_); ok = (np.abs(d_ - .7535) > .095)      # 레일 가운데 0.7535 m
    y_ = lambda x: Z[i] + slope[i] * ((o_ + u * x - P[i]) @ np.array([np.sin(np.radians(hdg[i])), np.cos(np.radians(hdg[i]))])) - .012
    tk_ = np.array([np.sin(np.radians(hdg[i])), np.cos(np.radians(hdg[i]))]); sk = np.array([u[1], -u[0]]); sk = tk_ / (tk_ @ sk) if abs(tk_ @ sk) > .3 else sk      # 판 가장자리는 레일과 나란히
    w = v3(sk, 0) * hw; w[1] = slope[i] * (sk @ tk_) * hw
    for seg in np.split(np.arange(len(s_)), np.nonzero(np.diff(ok.astype(int)))[0] + 1):
        if not ok[seg[0]] or len(seg) < 2: continue
        a, b_ = s_[seg[0]], s_[seg[-1]]; slab(M, O, 'pad', v3(o_ + u * a, y_(a)), v3(o_ + u * b_, y_(b_)), w)
        for x in (-1, 1): e = w * (1 - .12 / hw) * x; slab(M, O, 'edge', v3(o_ + u * a, y_(a) + .006) + e, v3(o_ + u * b_, y_(b_) + .006) + e, w * (.09 / hw))
    for sg, e in ((-1, s0), (1, s1)):
        n_ = np.array([u[1], -u[0]]) * -sg; yw = np.degrees(np.arctan2(u[0] * sg, u[1] * sg)); p = o_ + u * (e + sg * (1.5 + skew(i, u) * wd / 2)); y = y_(e) + .02      # 차는 바깥에서 옴 → 기둥은 오는 차의 오른쪽
        for k_ in (() if r in NOG else (1, -1) if wd >= 7 else (1,)):
            b_ = p + n_ * k_ * (wd / 2 + .75); put('gate', b_, y, yw, st=0, g=i); L_ = wd / 2 + .5 if wd >= 7 else wd + .9; dv = -n_ * k_; put('gatearm', b_, y, np.degrees(np.arctan2(-dv[1], dv[0])), L_, 1., g=i)
        ex_ = skew(i, u) * wd / 2; E_ = v3(o_ + u * e, y_(e)); F_ = v3(o_ + u * (e + sg * ex_), y_(e)); m_ = v3([u[1], -u[0]], 0) * wd / 2; q4 = [E_ + w, E_ - w, F_ - m_, F_ + m_]      # 판과 길 사이의 세모 틈
        if ex_ > .15:
            q4 = [v_ - O for v_ in q4]; q4 = q4 if np.cross(q4[1] - q4[0], q4[2] - q4[0])[1] > 0 else q4[::-1]; M.tri('road' if wd >= 7 else 'lane', [q4[0], q4[1], q4[2], q4[0], q4[2], q4[3]], np.tile([0, 1, 0], (6, 1)))
            for a, b_ in ((E_ + w, F_ + m_), (E_ - w, F_ - m_)): a, b_ = a - O, b_ - O; dn_ = np.array([0, 1.3, 0]); M.quad('bank', a, b_, b_ - dn_, a - dn_); M.quad('bank', b_, a, a - dn_, b_ - dn_)
        c_ = o_ + u * (e + sg * (3.2 + ex_)); slab(M, O, 'edge', v3(c_ - u * .22, y + .05), v3(c_ + u * .22, y + .05), v3([u[1], -u[0]], 0) * (wd / 2 - .3))
# 길의 높이: 만나는 점마다 높이를 하나로 정함 (땅 위의 길 기준) · 다리는 그 사이를 잇고 물 위 2.5 m · 선로 위 7.6 m 넘게 띄움 · 다리로 오르는 길은 비탈로 이음
def gtri(p):                                             # 그려지는 땅 (칸을 세모 둘로 나눔 · 어느 대각선이든 높은 쪽)
    u, v = (p[..., 0] - GX0) / CELL, (p[..., 1] - GZ0) / CELL; i, j = np.floor(u).astype(int), np.floor(v).astype(int); u, v = u - i, v - j; a, b, c, d = H[j, i], H[j, i + 1], H[j + 1, i], H[j + 1, i + 1]
    return np.maximum(np.where(u + v < 1, a + u * (b - a) + v * (c - a), d + (1 - u) * (c - d) + (1 - v) * (b - d)), np.where(u > v, a + u * (b - a) + v * (d - b), a + v * (c - a) + u * (d - c)))
def lift(q, nn, hw, y, w=None, br=False):                 # 마디 사이에서 땅이 길 위로 볼록하면 양 끝을 그만큼 올림 (w = 올려도 되는 몫)
    if br or len(q) < 2: return y
    y = y.copy(); t = np.linspace(0, 1, 9)[None, :, None, None]; x = np.linspace(-1, 1, 7)[None, None, :, None] * hw; A, B = (q[:, None, None] + 0 * t[:1])[:-1], (q[:, None, None] + 0 * t[:1])[1:]; g = gtri(A * (1 - t) + B * t + x * (nn[:-1, None, None] * (1 - t) + nn[1:, None, None] * t)).max(2) + .05; t = t[0, :, 0, 0]
    for _ in range(3):
        e = np.maximum((g - y[:-1, None] * (1 - t) - y[1:, None] * t).max(1), 0); u = np.zeros(len(y)); u[:-1] = e; u[1:] = np.maximum(u[1:], e); y += u * (1 if w is None else w)
    return y
def thin(q, y, t, keep, gl, gr):                          # 곧고 고른 길은 마디를 합침: 옆 8 cm · 높이 4 cm · 옆 땅 35 cm 안에서 · 한 마디 48 m 까지
    n = len(q); out = [0]; a = 0; V = np.c_[q / .08, y / .04, gl / .35, gr / .35]
    while a < n - 1:
        b = a + 1
        while b + 1 < n and not keep[b] and t[b + 1] - t[a] <= 48:
            k = np.arange(a + 1, b + 1); u = ((t[k] - t[a]) / (t[b + 1] - t[a]))[:, None]
            if (np.abs(V[a] * (1 - u) + V[b + 1] * u - V[k]) > 1).any(): break
            b += 1
        out.append(b); a = b
    return np.array(out)
LEV = np.load(os.path.join(OUT, 'level.npy')); lev = lambda q: LEV[np.clip(((q[:, 1] - GZ0) / CELL).round().astype(int), 0, H.shape[0] - 1), np.clip(((q[:, 0] - GX0) / CELL).round().astype(int), 0, H.shape[1] - 1)]
def rows_(q): tt = np.gradient(q, axis=0); tt /= np.maximum(np.hypot(*tt.T), 1e-6)[:, None]; return np.c_[tt[:, 1], -tt[:, 0]]
ends = np.array([e for r in RD for e in (r[0][0], r[0][-1])]); nid = np.full(len(ends), -1); et = cKDTree(ends); nn_ = 0
for a in range(len(ends)):
    if nid[a] < 0: nid[et.query_ball_point(ends[a], .7)] = nn_; nn_ += 1
flat = np.concatenate([r[0] for r in RD]); own_ = np.repeat(np.arange(len(RD)), [len(r[0]) for r in RD]); st_ = np.r_[0, np.cumsum([len(r[0]) for r in RD])]; ft = cKDTree(flat)
base = []; req = []; BX = []; nbx = collections.Counter()
for f_, wd, br, X_, _, _ in RD:
    nn = rows_(f_); y0 = np.maximum.reduce([gnd(f_ - nn * wd / 2), gnd(f_), gnd(f_ + nn * wd / 2)]); base.append(np.maximum(nd.gaussian_filter1d(y0, 10, mode='nearest'), y0) + .14)
    if not br and X_ is None:                             # 분기 노선을 건너는 길: 레일 높이로 완만하게 (깊은 깎기 위는 그대로 이어 고가로)
        d_, j_ = BT.query(f_); v_ = f_ - BRN[j_, :2]; on_ = np.nonzero((np.abs(v_[:, 0] * bu_[j_, 1] - v_[:, 1] * bu_[j_, 0]) < 1.2) & (d_ < 6) & (BRN[j_, 6] > 12))[0]; y1 = base[-1].copy(); s_ = np.arange(len(f_))
        for g_ in np.split(on_, np.nonzero(np.diff(on_) > 14)[0] + 1) if len(on_) else []:
            km_ = g_[len(g_) // 2]; zb = float(zt(f_[km_], Z[TP.query(f_[km_])[1]], BRN[j_[km_], 6])[0]); fa = np.r_[y1[max(g_[0] - 30, 0):max(g_[0] - 16, 0)], y1[g_[-1] + 16:g_[-1] + 30]]; hm = float(np.median(fa)) - zb if len(fa) else 0.; x_ = np.maximum(np.maximum(g_[0] - s_, s_ - g_[-1]), 0); BX.append(f_[g_].mean(0)); nbx['고가' if hm > 5 else '건널목'] += 1
            if BRN[j_[km_], 5] and gnd(f_[km_:km_ + 1])[0] < zb - 4.6: nbx['철도 다리 밑'] += 1; nbx['건널목'] -= 1; continue
            if hm > 5: a, b_ = max(g_[0] - 22, 0), min(g_[-1] + 22, len(f_) - 1); y1[a:b_ + 1] = np.maximum(y1[a:b_ + 1], np.linspace(y1[a], y1[b_], b_ - a + 1))
            else: k_ = np.clip((x_ - 4) / max(28, abs(hm) * 14), 0, 1); k_ = k_ * k_ * (3 - 2 * k_); y1 = (zb - .02) * (1 - k_) + y1 * k_
        base[-1] = y1
    if br:
        d_, i_ = TP.query(f_); r_ = np.where(lev(f_) > -90, lev(f_) + 2.5, -99.); over = d_ < 9
        if over.any() and (max(y0[0], y0[-1]) > Z[i_[d_.argmin()]] - 1 or y0[d_.argmin()] > Z[i_[d_.argmin()]] - 3.6):      # 밑으로 지날 틈이 없으면 위로
            r_ = np.where(over, np.maximum(r_, Z[i_] + 7.6), r_)
        d_, j_ = BT.query(f_); zb = zt(f_, Z[i_], BRN[j_, 6]); over = (d_ < 8) & (BRN[j_, 6] > 12) & (y0 > zb - 4.2); r_ = np.where(over, np.maximum(r_, zb + 7.2), r_)      # 분기 노선 위로
        req.append(r_)
    else: req.append(None)
thru = collections.defaultdict(list)                      # 끝이 다른 길의 가운데에 닿는 곳
for a, e in enumerate(ends):
    for k in ft.query_ball_point(e, .8):
        w_ = own_[k]
        if w_ != a // 2 and 1.5 < k - st_[w_] < len(RD[w_][0]) - 2.5: thru[nid[a]].append(k)
ybase = np.concatenate(base); isbr = np.array([r[2] for r in RD]); Nh = np.full(nn_, -1e3); fix = np.zeros(nn_, bool)
for a in range(len(ends)):
    if not isbr[a // 2]: Nh[nid[a]] = max(Nh[nid[a]], base[a // 2][-(a % 2)]); fix[nid[a]] = True
for n_, ks in thru.items():
    v = [ybase[k] for k in ks if not isbr[own_[k]]]
    if v: Nh[n_] = max(Nh[n_], max(v)); fix[n_] = True
br_ = [(w_, nid[2 * w_], nid[2 * w_ + 1], len(RD[w_][0])) for w_ in np.nonzero(isbr)[0]]
for w_, a, b_, l in br_:                                  # 갈 데 없는 다리 끝 = 그 자리 땅
    for n_, y in ((a, base[w_][0]), (b_, base[w_][-1])):
        if not fix[n_] and sum((n_ in q[1:3]) for q in br_) == 1: Nh[n_] = y; fix[n_] = True
free = [n_ for n_ in {n for q in br_ for n in q[1:3]} if not fix[n_]]; adj_ = collections.defaultdict(list)
for w_, a, b_, l in br_: adj_[a].append((b_, l)); adj_[b_].append((a, l))
for n_ in free: Nh[n_] = np.mean([Nh[m] for m, _ in adj_[n_] if Nh[m] > -900] or [gnd(ends[nid == n_][:1])[0]])
def relax():
    for _ in range(150):
        for n_ in free: w8 = np.array([1 / l for _, l in adj_[n_]]); Nh[n_] = max(lowN[n_], float(np.dot(w8, [Nh[m] for m, _ in adj_[n_]]) / w8.sum()))
lowN = np.full(nn_, -1e3); deck = {}
for rnd in range(4):
    relax()
    for w_, a, b_, l in br_:
        s_ = np.arange(l); y = np.interp(s_, [0, l - 1], [Nh[a], Nh[b_]]); r_ = req[w_]; k = np.nonzero(r_ > y + .01)[0]
        if len(k): e_ = np.maximum.accumulate(np.where(r_ > -90, r_, -1e3) + .05 * s_) - .05 * s_; e2 = (np.maximum.accumulate((np.where(r_ > -90, r_, -1e3) + .05 * s_[::-1])[::-1]) - .05 * s_)[::-1]; y = np.maximum(y, np.maximum(e_, e2))
        y = np.maximum(y, base[w_]); deck[w_] = y            # 상판이 땅에 묻히지 않게
        for n_, v in ((a, y[0]), (b_, y[-1])): lowN[n_] = max(lowN[n_], v); Nh[n_] = max(Nh[n_], v)
for w_, (f_, wd, br, X_, _, _) in enumerate(RD):
    if br: RD[w_][4] = deck[w_]; continue
    l = len(f_); s_ = np.arange(l); c_ = np.zeros(l)
    for n_, e_, x_ in ((nid[2 * w_], base[w_][0], s_), (nid[2 * w_ + 1], base[w_][-1], s_[::-1])):
        dl = Nh[n_] - e_
        if dl > .01: k_ = np.clip(1 - x_ / np.clip(dl * 14, 10, max(l - 1, 10)), 0, 1); c_ = np.maximum(c_, dl * k_ * k_ * (3 - 2 * k_))
    RD[w_][4] = base[w_] + c_; RD[w_][5] = c_
print('길이 만나는 점', nn_, '· 다리', len(br_), '· 물이나 선로 때문에 올린 끝', int((lowN > -900).sum()), '· 가장 높이 올린 길 %.1f m' % max(r[5].max() for r in RD if r[5] is not None))
BXT = cKDTree(np.array(BX or [[1e9, 1e9]])); print('분기 노선과 만나는 길', dict(nbx))
NY = np.full(nn_, -1e3); YF = {}                              # 첫 바퀴: 만나는 점에서 가장 높이 올라간 끝을 찾음 · 둘째 바퀴: 모두 그 높이로 맞춰 그림
NW = collections.defaultdict(list)                        # 폭이 다른 두 길이 이어지는 점: 좁은 쪽 폭에 12 m 에 걸쳐 맞춤
for w_, r__ in enumerate(RD):
    for e_ in (0, 1): NW[nid[2 * w_ + e_]].append((r__[1], r__[2]))
NW = {n_: min(v)[0] / 2 for n_, v in NW.items() if len(v) == 2 and n_ not in thru and v[0][0] != v[1][0] and not v[0][1] and not v[1][1]}
DROP = []; thr_ = {n_: [k for k in ks] for n_, ks in thru.items()}
for pas, wk in [(p, k) for p in (0, 1) for k in range(len(RD))]:  # 길: 8 m 마디 (건널목 둘레 2 m) · 건널목에서는 판 높이에서 땅까지 30 m 에 걸쳐 완만하게
    f_, wd, br, X_, Y_, _ = RD[wk]; big = wd >= 7; hw = wd / 2; parts = []; n1 = len(f_)
    if pas and wk == 0:
        for n_, ks in thr_.items(): NY[n_] = max([NY[n_]] + [float(np.interp(k - st_[own_[k]], *YF[own_[k]])) for k in ks if own_[k] in YF and not isbr[own_[k]]])
    if X_:
        i, r, o_, u, s0, s1 = X_; ex_ = skew(i, u) * hw; s0 -= ex_; s1 += ex_; al = (f_ - o_) @ u; k = int(np.hypot(*(f_ - o_).T).argmin())
        A = f_[:k][al[:k] < s0 - 3]; B = f_[k:][al[k:] > s1 + 3]
        if al[0] > al[-1]: A, B = f_[:k][al[:k] > s1 + 3], f_[k:][al[k:] < s0 - 3]
        e0, e1 = (s0, s1) if al[0] < al[-1] else (s1, s0); parts = [(np.vstack([A, [o_ + u * e0]]), 1), (np.vstack([[o_ + u * e1], B]), -1)]
    else: parts = [(f_, 0)]
    for fq, end in parts:
        d = np.r_[0, np.cumsum(np.hypot(*np.diff(fq, axis=0).T))]
        if d[-1] < 3: continue
        t = np.linspace(0, d[-1], max(2, int(np.ceil(d[-1] / 8)) + 1))
        if end: e = d[-1] if end > 0 else 0.; t = np.unique(np.r_[t[np.abs(t - e) > 33], np.clip(np.abs(e - np.arange(0, 33, 3)), 0, d[-1]), e][np.r_[t[np.abs(t - e) > 33], np.clip(np.abs(e - np.arange(0, 33, 3)), 0, d[-1]), e] >= 0].round(2))
        q = np.stack([np.interp(t, d, fq[:, j]) for j in (0, 1)], 1)
        if not end and len(q) > 2: e = q.copy(); e[1:-1] = (q[:-2] + 2 * q[1:-1] + q[2:]) / 4; q = e
        dc, ii = TP.query(q); dr = rail_.query(q)[0]; tt = np.gradient(q, axis=0); tt /= np.maximum(np.hypot(*tt.T), 1e-6)[:, None]; nn = np.c_[tt[:, 1], -tt[:, 0]]; HV = np.full(len(q), hw)
        for on, n_, x_ in ((end >= 0, nid[2 * wk], t - t[0]), (end <= 0, nid[2 * wk + 1], t[-1] - t)):
            if on and n_ in NW: HV = np.minimum(HV, NW[n_] + (hw - NW[n_]) * np.clip(x_ / 12, 0, 1))
        gh = (gnd(q - nn * HV[:, None]), gnd(q + nn * HV[:, None])); y0 = np.maximum.reduce([gh[0], gnd(q), gh[1]])
        y = np.maximum(Y_[cKDTree(f_).query(q)[1]], -99 if br else y0 + .08)
        if end: x_ = np.abs(t - (t[-1] if end > 0 else t[0])); k_ = np.clip((x_ - 4) / 26, 0, 1); k_ = k_ * k_ * (3 - 2 * k_); y = (Z[X_[0]] - .012) * (1 - k_) + np.maximum(y, Z[X_[0]] - 3) * k_; y = np.maximum(y, np.where(x_ > 6, y0 + .06, -99))
        y = lift(q, nn, hw, y, np.clip((np.abs(t - (t[-1] if end > 0 else t[0])) - 5) / 6, 0, 1) if end else None, br)
        for on, n_, x_ in ((end >= 0, nid[2 * wk], t - t[0]), (end <= 0, nid[2 * wk + 1], t[-1] - t)):
            if on:
                e_ = float(y[0] if x_[0] == 0 else y[-1])
                if not pas: NY[n_] = max(NY[n_], e_)
                elif NY[n_] - e_ > .005: k_ = np.clip(1 - x_ / min(max(12, (NY[n_] - e_) * 14), max(t[-1] - (8 if end else 0), 4)), 0, 1); y = y + (NY[n_] - e_) * k_ * k_ * (3 - 2 * k_)
        if not br and not X_: cap_ = np.where((K[ii] == 1) & (dc < 40), Z[ii] - 4.1 + .1 * np.maximum(dc - 6, 0), 1e4); y = np.minimum(y, np.maximum(cap_, np.where((dc > 5) & ((dc.min() > 4) | (dc > 16)), lift(q, nn, hw, np.minimum(y, np.maximum(cap_, y0 + .05)), None, br), y0 + .05)))      # 철교 밑: 이음새를 맞추느라 올라간 만큼 되돌림 (마디 사이에 솟은 땅보다는 위로)
        if not pas:
            if not end: YF[wk] = (t * (n1 - 1) / t[-1], y)
            continue
        full_ = (q, ii, tt); id_ = thin(q, y, t, (dr < 26) | (np.abs(np.gradient(HV)) > 0) | (np.abs(np.gradient((dc > np.where(ii < len(P) - 3, 330 if big else 230, 640)).astype(float))) > 0), gh[0], gh[1]); HV = HV[id_]; q, y, t, dc, ii, dr, nn, tt, gh = q[id_], y[id_], t[id_], dc[id_], ii[id_], dr[id_], nn[id_], tt[id_], (gh[0][id_], gh[1][id_])
        SD, SX, WLL, SKT = [], [], [], []                          # 옆 비탈: 길을 따라 고르게 — 땅까지의 깊이를 이웃 마디와 함께 재고, 자리가 있으면 1 : 1.2 풀 비탈 · 없으면 (선로가 바로 옆) 그 구간 전체를 옹벽으로
        for sg in (-1, 1):
            w_ = np.linspace(0, 1, 9)[None, :, None]; e_ = q + nn * (sg * HV)[:, None]; dp = np.zeros(len(q)); L_ = (gnd(e_[:-1, None] * (1 - w_) + e_[1:, None] * w_) - y[:-1, None] * (1 - w_[..., 0]) - y[1:, None] * w_[..., 0]).min(1); dp[:-1] = L_; dp[1:] = np.minimum(dp[1:], L_)
            for _ in range(2): f_o = q + nn * (sg * (HV + np.clip(-dp * 1.2, 0, 7)))[:, None]; dp = np.minimum(dp, gnd(f_o) - y)      # 비탈 발끝의 땅까지
            dp = np.minimum(dp, 0); dp = nd.gaussian_filter1d(nd.minimum_filter1d(dp, 3), .8, mode='nearest') if len(dp) > 2 else dp; dr2 = rail_.query(q + nn * (sg * HV)[:, None])[0] - 3.1; ne_ = np.minimum(-dp * 1.2 + .6, 6.); sx = np.minimum(ne_, np.maximum(dr2, 0)); bad = (sx < ne_ * .45) & (dp < -1.2)
            bad = nd.binary_opening(nd.binary_closing(np.pad(bad, 4), iterations=3), iterations=1)[4:-4]; SD.append(dp); SX.append(sx); WLL.append(bad[:-1] | bad[1:])
            # 선로와 나란히 바로 위에 있는 길: 길 가장자리에서 노반 발끝까지 고른 비탈 한 장으로 덮음 (8 m 땅 격자의 톱니가 드러나지 않게)
            e0 = q + nn * (sg * HV)[:, None]; r2 = np.clip(dr2 - .2, .3, None); toe = e0 + nn * (sg * r2)[:, None]; k3 = np.abs(rail_.query(toe)[0] - 3.3) < 1.3; use = (dr2 > .8) & (dr2 < 15) & k3 & (y - Z[ii] > -.4) & (dc < 40) & (K[ii] == 0) & (dp < -.12)
            use = nd.binary_closing(np.pad(use, 4), iterations=2)[4:-4] & (dr2 > .8) & (dr2 < 17); C_ = np.linspace(0, 1, 5); hh = np.zeros((len(q), 5)); hh[:, 0] = y
            for m_ in range(1, 5):
                c_ = e0 + nn * (sg * r2 * C_[m_])[:, None]; gg = gnd(c_[:-1, None] * (1 - w_) + c_[1:, None] * w_).max(1); gm = gnd(c_); gm[:-1] = np.maximum(gm[:-1], gg); gm[1:] = np.maximum(gm[1:], gg); hh[:, m_] = gm + .07
            ln_ = y[:, None] * (1 - C_) + (Z[ii] - 1.02)[:, None] * C_; hh[:, 1:4] = np.maximum(hh[:, 1:4], ln_[:, 1:4]); hh[:, 4] = np.minimum(hh[:, 4], Z[ii] - .9) - .12; hh = nd.gaussian_filter1d(hh, .8, axis=0, mode='nearest') if len(q) > 2 else hh; hh[:, 0] = y; SKT.append((use, r2, hh))
        for a in range(len(q) - 1):
            m_ = rail_.query((q[a] + q[a + 1]) / 2)[0]; hit_ = min(dr[a], dr[a + 1], m_) < hw * .5 + 4.2; low_ = Z[ii[a]] - max(y[a], y[a + 1]) > 2.7
            if dc[a] > ((330 if big else 230) if ii[a] < len(P) - 3 else 640): continue
            if hit_ and not br and BXT.query(q[a])[0] > 22 and BXT.query(q[a + 1])[0] > 22 and min(y[a], y[a + 1]) - Z[ii[a]] < 6 and not (end and min(abs(a - (len(q) - 2 if end > 0 else 0)), 9) < 3):
                if not (KB[ii[a]] and low_):
                    if K[ii[a]] == 1: DROP.append((int(ii[a]), round(float(Z[ii[a]] - max(y[a], y[a + 1])), 1)))
                    continue      # 건널목이 아닌 길은 선로 앞에서 끊음 · 철교 밑으로 지나는 길은 이어짐
                under += 1
            rk += np.hypot(*(q[a + 1] - q[a])); cg = int(ii[a]) // 100; M, O = tw(cg, q[a]); f3 = lambda j, x, h=0.: np.array([q[j, 0] + nn[j, 0] * x - O[0], y[j] + h - O[1], q[j, 1] + nn[j, 1] * x - O[2]])
            v0, v1 = t[a] / 8, t[a + 1] / 8; tx_ = [(1, v0), (0, v0), (0, v1), (1, v0), (0, v1), (1, v1)] if big else None; M.tri('mark' if big else 'lane', [f3(a, HV[a]), f3(a, -HV[a]), f3(a + 1, -HV[a + 1]), f3(a, HV[a]), f3(a + 1, -HV[a + 1]), f3(a + 1, HV[a + 1])], np.tile([0, 1, 0], (6, 1)), tx_)
            for sg in (-1, 1):                            # 옆면은 땅에서 뜬 쪽만 · 땅속까지
                x, xb = sg * HV[a], sg * HV[a + 1]; k_ = int(sg > 0)
                if br: v = [f3(a, x), f3(a + 1, xb), f3(a + 1, xb, -1.), f3(a, x, -1.)]; M.quad('edge', *(v if x > 0 else v[::-1])); continue
                us_, r2_, hh_ = SKT[k_]; bk_ = 'bank' if dc[a] < 75 else 'far'      # 먼 비탈은 그림 없이 한 면 (그림이 있으면 9 m 마다 쪼개짐)
                if us_[a] and us_[a + 1]:
                    for m_ in range(4): c_ = lambda j, n_: f3(j, sg * (HV[j] + r2_[j] * n_ / 4), hh_[j, n_] - y[j]); v = [c_(a, m_), c_(a + 1, m_), c_(a + 1, m_ + 1), c_(a, m_ + 1)]; u0, w0 = np.floor((v[0][0] + O[0]) / 9), np.floor((v[0][2] + O[2]) / 9); uv = [((p_[0] + O[0]) / 9 - u0, (p_[2] + O[2]) / 9 - w0) for p_ in v]; M.quad(bk_, *(v if x > 0 else v[::-1]), uv=uv if x > 0 else uv[::-1])
                    continue
                h0, h1 = SD[k_][a], SD[k_][a + 1]
                if min(h0, h1) > -.2 or h0 == h1 == 0: continue
                wl = WLL[k_][a]; r_ = 0. if wl else 1.; v = [f3(a, x), f3(a + 1, xb), f3(a + 1, xb + sg * r_ * SX[k_][a + 1], h1 - .5), f3(a, x + sg * r_ * SX[k_][a], h0 - .5)]; bt_ = [(p_[0] / 9, p_[2] / 9) for p_ in v]; uv = [(v0 * 2, 0), (v1 * 2, 0), (v1 * 2, -h1 / 4), (v0 * 2, -h0 / 4)] if wl else bt_; M.quad('wall' if wl else bk_, *(v if x > 0 else v[::-1]), uv=uv if x > 0 else uv[::-1])
            if br: Rm = np.stack([np.r_[nn[a, 0], 0, nn[a, 1]], [0, 1, 0], np.r_[tt[a, 0], 0, tt[a, 1]]], 1); v = [f3(a, -hw, -1), f3(a, hw, -1), f3(a + 1, hw, -1), f3(a + 1, -hw, -1)]; M.quad('soil', *(v if np.cross(v[1] - v[0], v[2] - v[0])[1] < 0 else v[::-1])); f_ = f3(a + 1, 0) - f3(a, 0); Lf = np.linalg.norm(f_); f_ = f_ / max(Lf, 1e-6); n3 = Rm[:, 0]; Rr = np.stack([n3, np.cross(f_, n3) * np.sign(np.cross(f_, n3)[1]), f_], 1); [M.box('edge', (f3(a, x, .45) + f3(a + 1, x, .45)) / 2, (.2, .9, Lf + .1), 'b', Rr) for x in (-hw, hw)]
            for e in (np.arange(np.ceil(t[a] / 24), np.ceil(t[a + 1] / 24)) * 24 if br else ()):      # 다릿발은 24 m 마다
                k_ = (e - t[a]) / (t[a + 1] - t[a]); p_ = q[a] * (1 - k_) + q[a + 1] * k_; h = y[a] * (1 - k_) + y[a + 1] * k_ - gnd(p_[None])[0]
                if h > 2 and rail_.query(p_)[0] > 6 and not any(own_[k] != wk and not isbr[own_[k]] and np.hypot(*(flat[k] - p_)) < RD[own_[k]][1] / 2 + wd * .25 + .6 for k in ft.query_ball_point(p_, 9)): M.box(      # 밑의 길 위에는 세우지 않음
                    'edge', f3(a, 0, -1 - h / 2) * (1 - k_) + f3(a + 1, 0, -1 - h / 2) * k_, (wd * .5, h + 1, 1.2), 'b', Rm)
            for k_ in range(id_[a], id_[a + 1]): rpts.append(full_[0][k_]); rinf.append((full_[1][k_], *full_[2][k_], wd)); clear += [int(full_[1][k_]), int(full_[0][k_][0]), int(full_[0][k_][1])]
for q_ in BRN: clear.append([int(q_[7]), int(q_[0]), int(q_[1])]) if clear and isinstance(clear[0], list) else clear.extend([int(q_[7]), int(q_[0]), int(q_[1])])      # 분기 노선에는 나무를 심지 않음
inc = collections.defaultdict(list); caps = 0             # 길이 꺾이거나 만나는 점: 둥근 판으로 모퉁이를 메움
for w_, (f_, wd, br, X_, Y_, _) in enumerate(RD):
    n2 = min(len(f_) - 1, 2); inc[nid[2 * w_]].append((f_[0], f_[n2] - f_[0], wd, br, Y_[0])); inc[nid[2 * w_ + 1]].append((f_[-1], f_[-1 - n2] - f_[-1], wd, br, Y_[-1]))
for n_, q in inc.items():
    if n_ in thru: q = q + [(q[0][0], v, RD[own_[k]][1], RD[own_[k]][2], RD[own_[k]][4][k - st_[own_[k]]]) for k in thru[n_][:1] for v in (flat[k + 1] - flat[k], flat[k] - flat[k + 1])]
    if len(q) < 2 or (len(q) == 2 and np.dot(q[0][1], q[1][1]) < -.995 * np.hypot(*q[0][1]) * np.hypot(*q[1][1])): continue
    p = q[0][0]; dc_, i_ = TP.query(p)
    if dc_ > (230 if i_ < len(P) - 3 else 640) or rail_.query(p)[0] < 4: continue
    q = sorted(q, key=lambda v: -v[2]); r_ = q[min(1, len(q) - 1)][2] / 2 if len(q) > 2 else q[0][2] / 2; y = max(max(v[4] for v in q), NY[n_]) + .012; g_ = float(gnd(p[None])[0]); y = min(y, max(float(Z[i_]) - 4.088 + .1 * max(dc_ - 6, 0), g_ + .06)) if K[i_] == 1 and dc_ < 40 and not q[0][3] else y; M, O = tw(int(i_) // 100, p); g = np.linspace(0, 2 * np.pi, 13); c_ = np.array([p[0], y, p[1]]) - O
    M.tri('road' if q[0][2] >= 7 else 'lane', np.array([[c_, c_ + [r_ * np.sin(a), 0, r_ * np.cos(a)], c_ + [r_ * np.sin(b), 0, r_ * np.cos(b)]] for a, b in zip(g, g[1:])]).reshape(-1, 3), np.tile([0, 1, 0], (36, 1))); caps += 1
    if not q[0][3] and y - g_ > .22:                      # 땅에서 뜬 모퉁이는 옆면도 땅속까지
        for a, b in zip(g, g[1:]): s_ = [c_ + [r_ * np.sin(v), h_, r_ * np.cos(v)] for v, h_ in ((a, 0), (b, 0), (b, g_ - y - .5), (a, g_ - y - .5))]; M.quad('wall' if y - g_ > 1.2 else 'bank', *(s_ if np.cross(s_[1] - s_[0], s_[2] - s_[0]) @ [np.sin(a), 0, np.cos(a)] > 0 else s_[::-1]))
print('철교 밑에서 끊긴 길', sorted(set(DROP))); print('건널목을 못 둔 곳', dict(why), sorted(bad_)); print('모퉁이', caps, '· 고가로 바꾼 길', sorted(over_))
rinf = np.array(rinf)
print('실제 도로 %.0f km · 건널목 %d · 철교 밑 %d 조각 · 자리' % (rk / 1000, len(XS), under), sorted((int(x[0]), RD[x[1]][1]) for x in XS))
RT = cKDTree(rpts)
for si, g, sd, bs in J['base']:
    k = VIL.get(NM[si - 1], 0); pos = np.array([[h[1], h[3]] for h in hs] + [q[:2] for q in site]); c0 = None
    rs_ = [j for j in RT.query_ball_point(P[g], 420) if rinf[j][3] >= 4.5 and rail_.query(rpts[j])[0] < 170]
    for t in range(6000):
        if k <= 0: break
        i = int(np.clip(g + rng.normal(0, 9 + VIL[NM[si - 1]] * .35), 1, len(P) - 2)); s = sd if rng.random() < .72 else -sd; e = bs + rng.gamma(2.2, 17) + 20; near = len(rs_) > 8 and rng.random() < .8
        if near: j_ = rng.choice(rs_)      # 실제 길가에 줄지어
        p = P[i] + left(i) * s * e + rng.normal(0, 4, 2)
        if near: t_ = rinf[j_]; p = rpts[j_] + np.array([t_[2], -t_[1]]) * rng.choice([-1, 1]) * (t_[3] / 2 + rng.uniform(6, 9)); i = int(TP.query(p)[1]); e = TP.query(p)[0]
        if e > 150 or K[i] or RT.query(p)[0] < 7 or allr.query(p)[0] < 14 or np.hypot(*(pos - p).T).min() < rng.uniform(11, 17) or WT_.query(p)[0] < 12: continue
        r = [p + np.array(q) for q in ((0, 0), (6, 0), (-6, 0), (0, 6), (0, -6))]; y = gnd(np.array(r))
        if y.max() - y.min() > 2.0 or wetp(p): continue             # 약 9 도보다 가파르면 집을 짓지 않음
        w, d = rng.uniform(8, 13), rng.uniform(5.5, 7.5); yw = np.degrees(np.arctan2(t_[1], t_[2])) + 90 + rng.normal(0, 3) if near else hdg[i] + 90 + rng.normal(0, 9) + rng.choice([0, 0, 90]); shop = near and NM[si - 1] in TOWN and rng.random() < .6; hs.append([int(TP.query(p)[1]), round(p[0], 1), round(float(y.min()) - .3, 1), round(p[1], 1), round(float(yw % 360), 1), round(w, 1), round(d, 1), round(rng.uniform(6.2, 7.4) if shop else rng.uniform(3.3, 4.1), 1), 6 if shop else int(rng.choice([1, 1, 2, 2, 3]))]); pos = np.r_[pos, [p]]; k -= 1; made += 1
    if k > 0: print('자리가 모자람', NM[si - 1], k)
# 큰 시설: 철암 선탄장 · 옥계 시멘트 공장 — 승강장 반대쪽 측선 너머 (자리는 어림)
for si, g, sd, bs in J['base']:
    kd = {'철암': 'coal', '옥계': 'cement'}.get(NM[si - 1])
    if not kd: continue
    c = []
    for i in range(g - 45, g + 46, 3):
        for e in range(34, 130, 6):
            for s_ in (-1, 1):
                p = P[i] + left(i) * s_ * e; q = [p + np.array([np.sin(np.radians(hdg[i])), np.cos(np.radians(hdg[i]))]) * a + left(i) * b_ for a in (-52, -26, 0, 26, 52) for b_ in (-33, 0, 33)]
                if allr.query(q)[0].min() < 9 or WT_.query(q)[0].min() < 8 or wetp(p) or RT.query(q)[0].min() < 6 or bump(p, 46): continue
                y = gnd(np.array(q)); c.append((np.ptp(y) * 2 + e * .5 + abs(i - g) * .4 + (15 if s_ == sd else 0), i, s_, p))
    if not c: print('자리 없음', kd); continue
    _, i, s_, p = min(c, key=lambda q: q[0]); yw = hdg[i] + (90 if s_ < 0 else -90); q = [p + np.array([np.sin(np.radians(hdg[i])), np.cos(np.radians(hdg[i]))]) * a + left(i) * b_ for a in (-50, 0, 50) for b_ in (-18, 18)]; put(kd, p, float(np.percentile(gnd(np.array(q)), 45)), yw); n1 = len(hs)
    hs = [h for h in hs if np.hypot(h[1] - p[0], h[3] - p[1]) > 58]; site.append((*p, 104)); print(kd, NM[si - 1], '선로에서 %.0f m' % allr.query(p)[0], '치운 집', n1 - len(hs))
# ── 실제 건물: 윤곽 (build/p_foot.geojson) 그대로 세우고 종류마다 높이 · 색을 맞춤 (높이 자료가 있으면 그대로 · 없으면 어림) ──
def ears(q):                                              # 다각형 → 삼각형 (귀 자르기 · 반시계)
    ix = list(range(len(q))); o = []; cr = lambda a, b_, c: (b_[0] - a[0]) * (c[1] - a[1]) - (b_[1] - a[1]) * (c[0] - a[0]); t = 0
    while len(ix) > 3 and t < len(ix):
        a, b_, c = ix[t - 1], ix[t], ix[(t + 1) % len(ix)]
        if cr(q[a], q[b_], q[c]) > 1e-9 and not any(cr(q[a], q[b_], q[j]) >= 0 and cr(q[b_], q[c], q[j]) >= 0 and cr(q[c], q[a], q[j]) >= 0 for j in ix if j not in (a, b_, c)): o.append((a, b_, c)); ix.pop(t); t = 0
        else: t += 1
    return o + [tuple(ix[:3])]
WALL = ['#d6d0c2', '#c8b89f', '#b58d74', '#cbcbc5', '#bcc0bd']; ROOF = ['#5f7f93', '#97644c', '#64806d', '#8a8a86', '#5b6166']; SPEC = {'apartments': (15, '#d3cfc4'), 'dormitory': (15, '#d3cfc4'), 'school': (11, '#cdb9a0'), 'commercial': (7.5, '#bfb6a8'), 'warehouse': (9, '#8fa0a8'), 'industrial': (9, '#9aa3a4'), 'greenhouse': (3, '#dfe3e0'), 'church': (9, '#c3a48e'), 'train_station': (5, '#d0c8b6'), 'public': (8, '#c9c3b6'), 'supermarket': (6, '#c9c3b6')}
used += [(-296.1, -2211.9), (-277.9, -2249.), (-184.6, -1943.9), (-181.7, -1847.8), (-264., -2170.3)]      # 영주 차량기지 = 10 단계
RF = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'roofs.json'))); RFX = np.array(RF['roof']); RFT = cKDTree(RFX[:, :2])      # 영주 · 강릉: 항공사진에서 잰 지붕색 [x, z, 색 번호]
BD = {}; BO = {}; nb_ = 0; UT = cKDTree(used); bx = []
def rnd(p): return int(abs(p[0]) * 7 + abs(p[1]) * 13)
FAC = {k: os.path.join(PRJ, 'images', f'fc_{k}.jpg') for k in ('apt', 'flat', 'office', 'shed')}
TINT = ['#cfc6b4', '#b9a48c', '#a88772', '#b7b7b1']; TOP = ['#80503c', '#8f5a42', '#6f6a64', '#54707f', '#58705f']      # 벽 · 지붕 (적갈색이 많음)
QB = []                                                   # 세울 건물 (보이는지 가린 뒤 한꺼번에 만듦)
def raise_(q, i, c0, ar, cls, hh, e, dry=True):                     # q = 반시계 윤곽 → 벽 그림을 칸 · 층에 맞춰 입힌 건물 (창은 입체로 만들지 않음 = 벽 한 면에 삼각형 2 개)
    global clear, nb_
    r_ = rnd(c0); z_ = rnd(np.floor(c0 / 160) * 37); cg = int(i) // 100; low = cls in ('', 'house', 'residential', 'terrace')
    fl = {'apartments': [5, 5, 12, 15][z_ % 4], 'dormitory': 5, 'school': 4, 'commercial': 2 + r_ % 4, 'public': 3, 'supermarket': 2}.get(cls, 1 if ar < 110 else 1 + r_ % 2 if ar < 200 else 2 + r_ % 3 if ar < 900 else 2)
    h = hh or (SPEC[cls][0] if cls in ('warehouse', 'industrial', 'greenhouse', 'church', 'train_station') else fl * 3. + .3); fl = max(1, int(round((h - .3) / 3)))
    pe_ = np.hypot(*(np.roll(q, -1, 0) - q).T).sum(); tank = len(q) >= 8 and 4 * np.pi * ar / pe_ ** 2 > .94 and np.ptp(np.hypot(*(q - c0).T)) < .12 * pe_ / 6.28 and cls not in ('church', 'public', 'school', 'commercial')      # 동그란 윤곽 = 저장 탱크
    if tank: h = hh or float(np.clip(pe_ / 3.14 * .5, 4, 15)); cls = 'industrial'
    if dry: y = gnd(q); QB.append((q, i, c0, ar, cls, hh, e, float(np.percentile(y, 60)) + h + (.9 if ar >= 60 else 0))); nb_ += 1; bx.append((*c0, max(np.hypot(*(q - c0).T)))); return
    st = 'shed' if cls in ('warehouse', 'industrial') or ar > 1600 and low else 'apt' if cls in ('apartments', 'dormitory') else 'office' if cls in ('commercial', 'public', 'supermarket') and r_ % 3 else 'flat'
    wt = TINT[r_ % 4] if st != 'apt' else TINT[[0, 3][z_ % 2]]; wc = st + wt; gab = len(q) == 4 and ar < 260 and low and fl < 3; rc = TOP[r_ // 5 % 5] if gab else '#8a9091' if st == 'shed' else TOP[r_ // 5 % 3]
    rd_, rj_ = RFT.query(c0); rk_ = int(RFX[rj_, 2]) if rd_ < 6 else int(RFX[r_ % len(RFX), 2]) if rd_ < 260 else -1; rc = RF['pal'][rk_] if rk_ >= 0 else rc      # 자리가 맞으면 그 색 · 둘레의 새 건물은 같은 비율로 섞음
    if cg not in BD: BD[cg] = Mesh(); BO[cg] = np.array([c0[0], Z[i], c0[1]])
    M, O = BD[cg], BO[cg]; y = gnd(q); yb, y0 = y.min() - 1, float(np.percentile(y, 60)); v = lambda j, t_, k=0.: np.array([q[j % len(q), 0] + (c0[0] - q[j % len(q), 0]) * k - O[0], t_ - O[1], q[j % len(q), 1] + (c0[1] - q[j % len(q), 1]) * k - O[2]])
    M.mat_(wc, wt, 0, .85, FAC[st]); M.mat_('r' + rc, rc, 0, .88); M.mat_('base', '#8d877c', 0, .95); M.mat_('cap', '#a39d91', 0, .9)
    L_ = np.hypot(*(np.roll(q, -1, 0) - q).T); par = 0. if gab or tank or ar < 60 else .9
    if tank: M.mat_('tank', '#b9b8b0', 0, .6); M.mat_('dome', '#a9aaa5', 0, .6)
    for j in range(len(q)):
        n_ = max(1, round(L_[j] / 3.2)); u0 = (r_ + j) % 4 / 4; u1 = u0 + n_ / 4; vt = -fl / 4 + (r_ % 4) / 4; vb = (r_ % 4) / 4
        if tank: M.quad('tank', v(j, yb), v(j, y0 + h), v(j + 1, y0 + h), v(j + 1, yb)); M.tri('dome', [v(j, y0 + h), v(0, y0 + h + pe_ * .025, 1.), v(j + 1, y0 + h)]); continue
        if L_[j] < 1.6: M.quad('base', v(j, yb), v(j, y0 + h), v(j + 1, y0 + h), v(j + 1, yb))
        else: M.quad('base', v(j, yb), v(j, y0), v(j + 1, y0), v(j + 1, yb)); M.quad(wc, v(j, y0), v(j, y0 + h), v(j + 1, y0 + h), v(j + 1, y0), uv=((u1, vb), (u1, vt), (u0, vt), (u0, vb)))
        if par: M.quad('cap', v(j, y0 + h), v(j, y0 + h + par), v(j + 1, y0 + h + par), v(j + 1, y0 + h)); np.hypot(*(P[i] - c0)) < 120 and M.quad('cap', v(j + 1, y0 + h), v(j + 1, y0 + h + par), v(j, y0 + h + par), v(j, y0 + h))      # 옥상 난간 벽 (안팎)
    if gab:                                               # 맞배지붕: 용마루는 긴 쪽
        j = 0 if L_[0] + L_[2] < L_[1] + L_[3] else 1; rh = min(L_[j], L_[(j + 2) % 4]) * .24; m1 = (v(j, y0 + h) + v(j + 1, y0 + h)) / 2 + [0, rh, 0]; m2 = (v(j + 2, y0 + h) + v(j + 3, y0 + h)) / 2 + [0, rh, 0]
        ax = (m2 - m1) / np.linalg.norm(m2 - m1) * .5; m1o, m2o = m1 - ax, m2 + ax; M.tri('cap', [v(j, y0 + h), m1, v(j + 1, y0 + h)]); M.tri('cap', [v(j + 2, y0 + h), m2, v(j + 3, y0 + h)])
        for a, b_, e0, e1 in ((v(j + 1, y0 + h), v(j + 2, y0 + h), m2o, m1o), (v(j + 3, y0 + h), v(j, y0 + h), m1o, m2o)):
            mid = (m1 + m2) / 2; o_ = ((a + b_) / 2 - mid) * .14; s_ = ax if e0 is m2o else -ax; f_ = [a + o_ - s_, b_ + o_ + s_, e0, e1]; f_ = f_ if np.cross(f_[1] - f_[0], f_[2] - f_[0])[1] > 0 else f_[::-1]; M.quad('r' + rc, *f_)
    elif not tank:
        for a, b_, c in ears(q): M.tri('r' + rc, [v(a, y0 + h), v(c, y0 + h), v(b_, y0 + h)], np.tile([0, 1, 0], (3, 1)))
        if fl >= 3 and len(q) == 4 and st != 'shed':      # 옥탑 (계단실 · 물탱크): 긴 변과 나란히
            j = int(np.argmax(L_)); t_ = (q[(j + 1) % 4] - q[j]) / L_[j]; R = np.stack([[t_[0], 0, t_[1]], [0, 1, 0], [-t_[1], 0, t_[0]]], 1)
            for o_ in ((0,) if L_[j] < 34 else (-.28, .28)): M.box('cap', (c0[0] + t_[0] * o_ * L_[j] - O[0], y0 + h + 1.3 - O[1], c0[1] + t_[1] * o_ * L_[j] - O[2]), (4.2, 2.6, min(4., L_[(j + 1) % 4] * .5)), 'b', R)
        if st == 'shed' and ar > 900:                     # 큰 공장 지붕: 긴 쪽으로 이은 환기 용마루와 채광 띠 (밋밋한 판으로 보이지 않게)
            j = int(np.argmax(L_)); t_ = (q[(j + 1) % len(q)] - q[j]) / L_[j]; n_ = np.array([-t_[1], t_[0]]); pg_ = Polygon(q).buffer(-2.5); w_ = (q - c0) @ n_; R = np.stack([[t_[0], 0, t_[1]], [0, 1, 0], [-t_[1], 0, t_[0]]], 1); M.mat_('vent', '#7b8183', 0, .85); M.mat_('sky', '#c3cbc9', 0, .5)
            for k_, u_ in enumerate(np.arange(w_.min() + 7, w_.max() - 4, 7.5 if ar < 12000 else 11.)):
                g_ = pg_.intersection(shapely.geometry.LineString([c0 + n_ * u_ - t_ * 900, c0 + n_ * u_ + t_ * 900]))
                for l_ in getattr(g_, 'geoms', [g_]):
                    if l_.length < 8: continue
                    m_ = np.array(l_.interpolate(.5, True).coords[0]); hv = 1.3 if k_ % 2 == 0 else .12; M.box('vent' if k_ % 2 == 0 else 'sky', (m_[0] - O[0], y0 + h + hv / 2 - O[1], m_[1] - O[2]), (l_.length, hv, 2.2 if k_ % 2 == 0 else 1.6), 'b', R)
    clear += [int(i), int(c0[0]), int(c0[1])]
    if ar > 350: clear += [x for t_ in e[::3] for x in (int(i), int(t_[0]), int(t_[1]))]
KTX_ = shapely.geometry.LineString([(23908, -107626), (24481, -108210)])      # 땅속 고속철도 (2017) 의 지붕 · 승강장
for f in feats('p_foot.geojson'):
    g = f['geometry']; pr = f['properties']; q = xz(g['coordinates'][0][0] if g['type'] == 'MultiPolygon' else g['coordinates'][0])[:-1]
    if len(q) < 3 or pr['cls'] in ('roof', 'shelter', 'carport') or (pr['name'] or '').startswith('강릉역') or np.hypot(*(q.mean(0) - GN)) < 40 or KTX_.distance(shapely.geometry.Point(q.mean(0))) < 16: continue      # 지금의 강릉역 (2017) 은 뺌
    c0 = q.mean(0); dc, i = TP.query(c0); A2 = np.sum(q[:, 0] * np.roll(q[:, 1], -1) - np.roll(q[:, 0], -1) * q[:, 1]) / 2; ar = abs(A2)
    e = np.concatenate([np.linspace(a, b_, max(2, int(np.hypot(*(b_ - a)) // 6))) for a, b_ in zip(q, np.roll(q, -1, 0))])
    if ar < 12 or allr.query(e)[0].min() < 3.6 or UT.query(c0)[0] < 2.5 or any(np.hypot(c0[0] - t_[0], c0[1] - t_[1]) < t_[2] / 2 for t_ in site if t_[2] > 100): continue
    if A2 < 0: q = q[::-1]
    cg = int(i) // 100; r_ = rnd(c0); nme = pr['name'] or ''; cls = pr['cls'] or ('apartments' if nme.isdigit() or '아파트' in nme or '맨션' in nme else 'warehouse' if '창고' in nme else '')
    raise_(q, i, c0, ar, cls, pr['h'], e)
for w_ in RF['extra']:                                    # 건물 자료에 빠진 집: 항공사진을 확대해 읽은 네모 윤곽 (영주 · 강릉)
    q = np.array(w_).reshape(-1, 2); c0 = q.mean(0); i = TP.query(c0)[1]; A2 = np.sum(q[:, 0] * np.roll(q[:, 1], -1) - np.roll(q[:, 0], -1) * q[:, 1]) / 2; e = np.concatenate([np.linspace(a, b_, 4) for a, b_ in zip(q, np.roll(q, -1, 0))])
    if allr.query(e)[0].min() < 6 or UT.query(c0)[0] < 25 or np.ptp(gnd(q)) > 4 or np.hypot(*(c0 - GN)) < 40: continue
    raise_(q[::-1] if A2 < 0 else q, i, c0, abs(A2), 'commercial' if abs(A2) > 330 else '', 0, e)
# 강릉역 앞 용지로 건너편: 길과 나란한 칸 (21 × 18 m) 에 건물과 나무를 번갈아 · 주차장 둘레와 나무 섬에도 나무 → build/gntree.npy (9 단계가 심음)
from shapely.geometry import Polygon
gr = np.random.default_rng(2010); pu = shapely.unary_union(PARK); gt = []; fd = np.array([.62, .785]); fd /= np.hypot(*fd); fs = np.array([-fd[1], fd[0]]); FB = []; nf_ = 0
okp = lambda p, m: RT.query(p)[0] > m and allr.query(p)[0] > 9 and np.hypot(*(p - GN)) > 45
for F in GN_FILL:
    c_ = np.array(F.centroid.coords[0])
    for a in range(-14, 15):
        for e_ in range(-14, 15):
            p = c_ + fd * a * 21 + fs * e_ * 18
            if not F.contains(shapely.geometry.Point(p)): continue
            w, d = gr.uniform(11, 17), gr.uniform(9, 13); q = np.array([p + fd * u * w / 2 + fs * v * d / 2 for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
            if gr.random() < .68 and F.buffer(2).contains(Polygon(q)) and okp(p, d / 2 + 3) and np.ptp(gnd(q)) < 3.5:
                A2 = np.sum(q[:, 0] * np.roll(q[:, 1], -1) - np.roll(q[:, 0], -1) * q[:, 1]) / 2; e = np.concatenate([np.linspace(x, y_, 4) for x, y_ in zip(q, np.roll(q, -1, 0))]); raise_(q[::-1] if A2 < 0 else q, TP.query(p)[1], p, abs(A2), 'commercial' if gr.random() < .35 else '', 0, e); FB.append(Polygon(q)); nf_ += 1
            gt += [p + fd * gr.uniform(-9, 9) + fs * v for v in (-9, 9)]; gt += [p + fd * 10.5 + fs * gr.uniform(-5, 5)]
gt += [np.array(L.interpolate(s_).coords[0]) for q in PARK for L in [q.buffer(1.8).exterior] for s_ in np.arange(5, L.length, 11.5)]; bx0, bz0, bx1, bz1 = GN_LAWN.bounds
gt += [v for v in np.stack([gr.uniform(bx0, bx1, 60), gr.uniform(bz0, bz1, 60)], 1) if GN_LAWN.contains(shapely.geometry.Point(v))]; fb_ = shapely.unary_union(FB).buffer(2.6) if FB else Polygon(); keep_ = []
for v in gt:
    if okp(v, 5) and not fb_.contains(shapely.geometry.Point(v)) and not pu.contains(shapely.geometry.Point(v)) and all(np.hypot(*(v - k_)) > 5.5 for k_ in keep_): keep_.append(v)
np.save(os.path.join(OUT, 'gntree.npy'), np.array(keep_)); print('용지로 건너편 건물', nf_, '· 둘레 나무', len(keep_))
# 읍내의 빈 길가: 실제 건물이 모인 곳 (반경 170 m 안 25 채 넘음) 의 실제 도로를 따라 어림으로 채움
real_n = nb_; RB_ = np.array(bx); RC = cKDTree(RB_[:, :2]); put_ = {}
def hit(p, r):                                            # 이미 선 건물과 겹치는가 (16 m 칸으로 찾음)
    a, b_ = int(p[0] // 16), int(p[1] // 16); return any(np.hypot(x - p[0], z - p[1]) < r + w for u in range(-3, 4) for k in range(-3, 4) for x, z, w in put_.get((a + u, b_ + k), ()))
for x, z, w in bx + [(q[0], q[1], q[2] / 2) for q in site] + [(h[1], h[3], max(h[5], h[6]) / 2) for h in hs]: put_.setdefault((int(x // 16), int(z // 16)), []).append((x, z, min(w, 40)))
RP_ = np.array(rpts); dn = np.array([len(c) for c in RC.query_ball_point(RP_, 170)])
for j in rng.permutation(np.nonzero((dn > 25) & (rinf[:, 3] >= 3.6))[0]):
    if nb_ - real_n >= 3500: break
    i, tx, tz, wd = rinf[j]; t = np.array([tx, tz]); n_ = np.array([tz, -tx]); mid = dn[j] > 70
    for s_ in (-1, 1):
        w, d = (rng.uniform(10, 17), rng.uniform(9, 13)) if mid and wd >= 5 else (rng.uniform(8, 12), rng.uniform(7, 9)); p = RP_[j] + n_ * s_ * (wd / 2 + 1.8 + d / 2); q = np.array([p + t * a * w / 2 + n_ * b_ * d / 2 for a, b_ in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
        if pu.distance(shapely.geometry.Point(p)) < 8 or GN_LAWN.contains(shapely.geometry.Point(p)) or hit(p, np.hypot(w, d) * .43) or RT.query(p)[0] < d / 2 + 1.5 or allr.query(p)[0] < 13 or wetp(p) or WT_.query(p)[0] < 9 or np.ptp(gnd(q)) > 2.6: continue
        if np.sum(q[:, 0] * np.roll(q[:, 1], -1) - np.roll(q[:, 0], -1) * q[:, 1]) < 0: q = q[::-1]
        raise_(q, int(TP.query(p)[1]), p, w * d, 'commercial' if mid and wd >= 7 else '', 0, q); put_.setdefault((int(p[0] // 16), int(p[1] // 16)), []).append((*p, np.hypot(w, d) * .43))
# 안 보이는 건물은 만들지 않음: 선로 30 m 마다 둘레를 0.5 도로 나누어 가까운 건물부터 지붕선을 쌓고, 그 위로 두 칸 (1 도) 도 못 내미는 건물은 뺌 — 언덕 뒤도 뺌 (눈높이 = 레일 위 5 m · 더 높아서 위층이 보이면 남김)
seen_ = np.zeros(len(QB), bool); BC = np.array([v[2] for v in QB]); BT_ = np.array([v[7] for v in QB]); BCT = cKDTree(BC); full_ = [np.concatenate([v[0] + (np.roll(v[0], -1, 0) - v[0]) * k for k in (0, .5)]) for v in QB]
RR_ = np.arange(24., 700, 16)[None]; AZ_ = [f_(np.radians(np.arange(720) / 2 + .25))[:, None] * RR_ for f_ in (np.cos, np.sin)]
for g in range(0, len(P), 3):
    if K[g] == 2: continue
    ids = np.array(BCT.query_ball_point(P[g], 680 if g > len(P) - 60 else 430), int)
    if not len(ids): continue
    ids = ids[np.argsort(np.hypot(*(BC[ids] - P[g]).T))]; hz = np.full(720, -9.); ey = Z[g] + 5
    gx = P[g][0] + AZ_[0]; gz = P[g][1] + AZ_[1]; TH = np.maximum.accumulate((H[np.clip(np.rint((gz - GZ0) / CELL).astype(int), 0, H.shape[0] - 1), np.clip(np.rint((gx - GX0) / CELL).astype(int), 0, H.shape[1] - 1)] - ey) / RR_, 1)      # 땅의 지평선: 방위 × 거리
    for j in ids:
        v = full_[j] - P[g]; d_ = np.hypot(*v.T); an = np.degrees(np.arctan2(v[:, 1], v[:, 0])); a0 = an[0]; an = (an - a0 + 180) % 360 - 180 + a0; lo, hi = int(np.floor(an.min() * 2)), int(np.ceil(an.max() * 2)); up = BT_[j] - ey; dn_, df_ = max(d_.min(), 1), d_.max(); b_ = np.arange(lo, hi) % 720
        tk = up / (dn_ if up > 0 else df_)
        if not seen_[j] and (np.maximum(hz[b_], TH[b_, min(max(int((dn_ - 24) // 16) - 1, 0), TH.shape[1] - 1)] if dn_ > 45 else -9.) < tk - (.004 if dn_ > 120 else -.002)).sum() >= min(2, len(b_)): seen_[j] = True
        b_ = np.arange(int(np.ceil(an.min() * 2)), int(np.floor(an.max() * 2))) % 720
        if len(b_): hz[b_] = np.maximum(hz[b_], up / (df_ if up > 0 else dn_))
print('건물', len(QB), '가운데 가려져서 뺀 것', int((~seen_).sum()))
np.savez(os.path.join(OUT, 'built.npz'), c=BC, r=np.array([max(np.hypot(*(v[0] - v[2]).T)) for v in QB]))      # 건물 자리 → 7b 단계의 보도블록
for k in np.flatnonzero(seen_): raise_(*QB[k][:7], dry=False)
clear += [int(v) for k in np.flatnonzero(~seen_) for v in (QB[k][1], *QB[k][2])]
print('실제 윤곽', real_n, '· 길가에 어림으로 채움', nb_ - real_n, '· 삼각형', sum(len(x) for M in BD.values() for q in M.m.values() for x in q[0]) // 3)
size = 0
for c, M in BD.items(): f = os.path.join(PRJ, 'models', 'sw', f'bd_{c}.glb'); M.save(f); size += os.path.getsize(f); out.append([c, KN['build'], BO[c][0], BO[c][1], BO[c][2], 0., 1., 1., 0, 0])
print('실제 윤곽으로 세운 건물', nb_, '구역', len(BD), '%.1f MB' % (size / 1e6)); hs = [h for h in hs if tuple(h[:4]) not in raw_h]      # 네모로 어림했던 같은 건물은 뺌
def cover(c):                                              # 반지름 11 m 원 수만 개의 넓이를 크고 작은 원으로 다시 덮음 → [노선 번호, x, z, 반지름] (타일이 뜰 때마다 되풀이되는 명령이라 수를 줄임)
    q = np.array(c).reshape(-1, 3)[:, 1:]; lo = q.min(0) - 80; w = ((q - lo) / 4).astype(int); sh = tuple(w.max(0) + 22); m = np.zeros(sh, bool); m[w[:, 0], w[:, 1]] = True; bb = lambda a, r: (slice(max(a[0] - r, 0), a[0] + r + 1), slice(max(a[1] - r, 0), a[1] + r + 1)); o = []
    disk = lambda r: np.hypot(*np.mgrid[-r:r + 1, -r:r + 1]) * 4 <= r * 4 - 2
    D3 = disk(3); full = np.zeros(sh, bool)
    for a in np.unique(w, axis=0): full[bb(a, 3)] |= D3
    done = np.zeros(sh, bool); T_ = 512
    for x0 in range(0, sh[0], T_):                        # 조각마다 거리 그림
        for z0 in range(0, sh[1], T_):
            S_ = (slice(max(x0 - 20, 0), x0 + T_ + 20), slice(max(z0 - 20, 0), z0 + T_ + 20)); f_ = full[S_]
            if not f_[:].any(): continue
            dt = nd.distance_transform_edt(f_); off = (S_[0].start, S_[1].start)
            for r in (15, 10, 6, 4, 3):
                for a in np.argwhere(dt >= r - (.8 if r > 3 else 1.2)):
                    g_ = (a[0] + off[0], a[1] + off[1])
                    if not (x0 <= g_[0] < x0 + T_ and z0 <= g_[1] < z0 + T_) or g_[0] % max(1, r // 3) or g_[1] % max(1, r // 3) or g_[0] < r or g_[1] < r or g_[0] + r >= sh[0] or g_[1] + r >= sh[1]: continue
                    B_ = bb(g_, r); dk = disk(r)
                    if (dk & ~done[B_]).sum() < dk.sum() * .55: continue      # 이미 절반 가까이 덮인 자리는 건너뜀
                    done[B_] |= dk; o.append((*g_, r))
    left_ = full & ~done; r_ = np.argwhere(left_ & nd.binary_erosion(full))      # 남은 틈
    for a in r_:
        if left_[tuple(a)] and 3 <= a[0] < sh[0] - 3 and 3 <= a[1] < sh[1] - 3: left_[bb(a, 3)] &= ~D3; o.append((*a, 3))
    o = np.array(o); xy = o[:, :2] * 4 + lo + 2; d_, i = TP.query(xy); g_ = np.array([gnd(xy + np.array([x, z]) * o[:, 2:] * 4) for x in (-1, 0, 1) for z in (-1, 0, 1)]); up = np.ptp(g_, axis=0) / (o[:, 2] * 8)
    k = (up > .085) | (d_ < 50); o, xy, i = o[k], xy[k], i[k]      # 나무는 8 도 넘는 비탈에만 심으므로 평지는 풀이 보이는 선로 둘레 50 m 만
    print('나무 치울 원', len(q), '→', len(o)); return sorted([int(a), int(x), int(z), int(r * 4)] for a, (x, z), r in zip(i, xy, o[:, 2]))
# ── 논밭: 선로 둘레의 평평한 빈 땅 (초가을: 누런 벼 · 덜 익은 벼 · 벤 자리 · 채소밭 · 흙) ──
HX = np.array([[h[1], h[3], max(h[5], h[6]) / 2] for h in hs] + [[q[0], q[1], q[2] / 2] for q in site] + [list(q) for q in bx]); HT = cKDTree(HX[:, :2]); nf = 0; RPT0 = cKDTree(rpts); RT0 = cKDTree(curve(P, np.arange(0, len(P) - 1, .2))); sv = json.load(open(os.path.join(PRJ, 'data', 'seaview.json'))); SV = np.zeros(len(P), int)
for a, v in zip(sv[::2], sv[1::2]): SV[a:] = v
# 샛길이 격자로 난 들 = 논: 길 · 선로 · 물로 둘러싸인 평평한 구역 (집이 드문 곳) 과 자료의 논밭 구역을 논배미로 잘게 나눔 · 배미마다 논둑과 높이가 다름
import shapely; from shapely.geometry import Polygon, LineString, Point, box; from shapely.ops import polygonize, unary_union; from shapely import affinity
ln = lambda g: [warp(xz(c)) for c in (g['coordinates'] if g['type'].startswith('Multi') else [g['coordinates']])]
WL = [(LineString(q), RW[f['properties']['cls']]) for f in WAY if 'tunnel' not in f['properties']['flag'] for q in ln(f['geometry']) if len(q) > 1]; sml = [l for l, w in WL if w <= 5]
rl_ = [LineString(P[a:b_]) for a, b_ in zip(BRK, BRK[1:]) if b_ - a > 1]; BLK = [f for f in polygonize(unary_union([l for l, _ in WL] + rl_)) if 700 < f.area < 90000]; stree = shapely.STRtree(sml)
FM = []
for f in (f for f in feats('p_farm.geojson') if f['properties']['cls'] == 'farmland'):
    g = f['geometry']; FM += [Polygon(warp(xz(c[0]))).buffer(0) for c in (g['coordinates'] if g['type'] == 'MultiPolygon' else [g['coordinates']]) if len(c[0]) > 3]
FM = (unary_union(FM) if FM else Polygon()).difference(shapely.geometry.Point(P[-1]).buffer(1300)); gz_, gx_ = np.gradient(nd.gaussian_filter(H, 1), CELL); SL = np.hypot(gx_, gz_); del gz_, gx_; cl = lambda q: SL[np.clip(((q[:, 1] - GZ0) / CELL).round().astype(int), 0, H.shape[0] - 1), np.clip(((q[:, 0] - GX0) / CELL).round().astype(int), 0, H.shape[1] - 1)]
def grid_(f, d): a, b_, c, e = f.bounds; q = np.stack(np.meshgrid(np.arange(a + d / 2, c, d), np.arange(b_ + d / 2, e, d)), -1).reshape(-1, 2); return q[shapely.contains_xy(f, q)] if len(q) else q
area = []; nb = [0, 0]
for f in BLK:
    c = np.array(f.centroid.coords[0]); q = grid_(f, 12)
    if len(q) < 4 or np.hypot(*(c - P[-1])) < 1300 or TP.query(c)[0] > 420 or np.median(cl(q)) > .07: continue
    ho = sum(shapely.contains_xy(f, *HX[j, :2]) for j in HT.query_ball_point(c, np.sqrt(f.area) * 1.5)); ha = f.area / 1e4; e = f.exterior; sm_ = sum(l.intersection(e.buffer(.5)).length for l in (sml[k] for k in stree.query(f.buffer(1)))) / e.length
    if ho / ha > 2.5 or sm_ < .4 or f.area / f.minimum_rotated_rectangle.area < .5: continue      # 집이 드물고 둘레의 40 % 넘게 샛길
    area.append(f); nb[0] += 1
if area: FM = FM.difference(unary_union(area).buffer(.1))
road_u = unary_union([l.buffer(w / 2 + .9, cap_style='flat', join_style='mitre') for l, w in WL if TP.query(np.array(l.centroid.coords[0]))[0] < 1500])
open(os.path.join(OUT, 'fields.wkt'), 'w').write(FM.wkt); open(os.path.join(OUT, 'roads.wkt'), 'w').write(unary_union([l.buffer(w / 2 + .1, cap_style='flat', join_style='mitre') for l, w in WL]).wkt)      # 논밭 자리 → 8 단계가 피해서 나무를 심음
for f in getattr(FM.difference(road_u), 'geoms', [FM]):
    if f.geom_type == 'Polygon' and f.area > 500 and np.hypot(*(np.array(f.centroid.coords[0]) - P[-1])) > 1300 and TP.query(np.array(f.centroid.coords[0]))[0] < 700: area.append(f); nb[1] += 1
stop = [shapely.box(x - w, z - w, x + w, z + w) for x, z, w in HX.tolist()] + [Polygon(q).buffer(5) for q in wat if len(q) > 3 and TP.query(q[0])[0] < 1500]; stop_t = shapely.STRtree(stop); PDY = []; npd = 0; pr2 = np.random.default_rng(71); road_t = shapely.STRtree([l.buffer(w / 2 + .9, cap_style='flat', join_style='mitre') for l, w in WL]); pcl = []
for f in area:
    f = f.buffer(0); near_ = [road_t.geometries[k] for k in road_t.query(f)] + [stop[k].buffer(2) for k in stop_t.query(f)]; f = f.difference(unary_union(near_)) if near_ else f; r_ = np.array(f.minimum_rotated_rectangle.exterior.coords) if f.area > 200 else None
    if r_ is None: continue
    e0, e1 = r_[1] - r_[0], r_[2] - r_[1]; e0, e1 = (e0, e1) if np.hypot(*e0) > np.hypot(*e1) else (e1, e0); ang = np.degrees(np.arctan2(e0[1], e0[0])); c = f.centroid; g = affinity.rotate(f, -ang, origin=c); a, b_, c1, d1 = g.bounds      # 구역의 긴 쪽에 맞춤
    main_ = pr2.choice(5, p=[.34, .28, .2, .12, .06]); nw = max(1, round((d1 - b_) / pr2.uniform(14, 20))); ys = np.linspace(b_, d1, nw + 1)
    for y0, y1 in zip(ys, ys[1:]):
        x = a - pr2.uniform(0, 20)
        while x < c1:
            L_ = pr2.uniform(26, 48); pc = g.intersection(box(x, y0, x + L_, y1)); x += L_
            for u in getattr(pc, 'geoms', [pc]):
                if u.geom_type != 'Polygon' or u.area < 70: continue
                u = affinity.rotate(u, ang, origin=c).simplify(1.2).buffer(-1.2).buffer(1.2, join_style='mitre').simplify(1.2)
                if u.geom_type != 'Polygon' or u.area < 60 or u.interiors or len(u.exterior.coords) > 9: continue
                q = np.array(u.exterior.coords)[:-1]; p = q.mean(0); dt, i = TP.query(p)
                if dt > 330 or K[i] or allr.query(np.vstack([q, p]))[0].min() < 9.5 or RT0.query(np.vstack([q, p]))[0].min() < 9.5 or any(wetp(v_) for v_ in q): continue
                gs = grid_(u, 4); gs = np.vstack([gs, q]); y = gtri(gs)
                if np.ptp(y) > 1.8: continue
                mt = ('rice', 'rice2', 'rice3', 'stub', 'leaf')[main_ if pr2.random() < .38 else pr2.choice(5, p=[.3, .26, .2, .14, .1])]; mt = 'pool' if mt == 'stub' else mt; h = {'pool': .04, 'leaf': .45}.get(mt, .42) if dt < 150 else .04; lv_ = float(y.max()) + .1; cg = int(i) // 100; M, O = tw(cg, p); npd += 1; PDY.append(u)
                q = q if Polygon(q).exterior.is_ccw else q[::-1]; up3 = lambda q, y: np.c_[q[:, 0] - O[0], np.full(len(q), y - O[1]), q[:, 1] - O[2]]
                for ring_, top_, bot, m1, m2 in ((q, lv_ + .22, None, 'far', 'far'), (np.array(u.buffer(-.6, join_style='mitre').exterior.coords)[:-1] if u.buffer(-.6, join_style='mitre').geom_type == 'Polygon' else None, lv_ + .22 + h, lv_ + .2, mt, 'stem' if h > .3 else mt)):
                    if ring_ is None or len(ring_) < 3: continue
                    ring_ = ring_ if Polygon(ring_).exterior.is_ccw else ring_[::-1]; pg = Polygon(ring_)
                    tr_ = [np.array(t_.exterior.coords)[:3] for t_ in shapely.constrained_delaunay_triangles(pg).geoms]
                    for t_ in tr_: v = up3(t_, top_); v = v if np.cross(v[1] - v[0], v[2] - v[0])[1] > 0 else v[::-1]; M.tri(m1, list(v), np.tile(CUP if m1 in CROPS else [0, 1, 0], (3, 1)))
                    A = up3(ring_, top_); B = up3(ring_, 0.); B[:, 1] = (gtri(ring_) - .4 - O[1]) if bot is None else bot - O[1]; mid = up3(ring_.mean(0)[None], top_)[0]
                    for j in range(len(ring_)):
                        k_ = (j + 1) % len(ring_); v = [A[j], A[k_], B[k_], B[j]]; ou = (A[j] + A[k_]) / 2 - mid; n__ = np.cross(v[1] - v[0], v[2] - v[0]); M.quad(m2, *(v if n__ @ np.array([ou[0], 0, ou[2]]) > 0 else v[::-1]))
                for v_ in grid_(u, 14) if u.area > 300 else [p]: pcl.append([int(i), int(v_[0]), int(v_[1])])
print('샛길로 둘러싸인 들', nb[0], '· 자료의 논밭 구역', nb[1], '· 논배미', npd, '· 넓이 %.0f ha' % (sum(u.area for u in PDY) / 1e4)); PT_ = shapely.STRtree(PDY)
twn_ = shapely.from_wkt(open(os.path.join(OUT, 'town.wkt')).read()) if os.path.exists(os.path.join(OUT, 'town.wkt')) else Polygon(); shapely.prepare(twn_)      # 앞서 구운 시가지 (보도블록) 에는 밭을 놓지 않음
WC = cKDTree(np.array(clear[:]).reshape(-1, 3)[:, 1:]); taken = cKDTree([(0, 0)]); cen = []
for i in range(4, len(P) - 4, 3):
    if K[i]: continue
    t = np.array([np.sin(np.radians(hdg[i])), np.cos(np.radians(hdg[i]))])
    for s_ in (1, -1):
        if SV[i] == s_: continue
        lush = .5 + .5 * np.sin(i * .031 + s_) * np.sin(i * .0113 + 2 * s_)      # 들마다 논밭의 빽빽함이 다름
        for r_ in range(5):
            e = 40 + r_ * 23.5; p = P[i] + left(i) * s_ * e
            if rng.random() > .45 + .5 * lush or np.hypot(*(p - P[-1])) < 1300 or shapely.intersects(twn_, shapely.box(*(p - 17), *(p + 17))): continue
            c = [[p + t * a + left(i) * s_ * b_ for b_ in (-11, 0, 11)] for a in (-14, 0, 14)]; q = np.array(c); y = gnd(q); fl = q.reshape(-1, 2)
            if y.max() - y.min() > 1.5 or allr.query(fl)[0].min() < 15 or WC.query(fl)[0].min() < 13 or WT_.query(fl)[0].min() < 9 or bump(p, 15) or wetp(p) or len(PT_.query(Polygon(fl[[0, 2, 8, 6]]).buffer(3), 'intersects')): continue
            if cen and min(np.hypot(a_ - p[0], b_ - p[1]) for a_, b_ in cen[-40:]) < 22: continue
            if TP.query(p)[0] < e - 6: continue                # 굽은 선로 안쪽에서 겹치지 않게
            cen.append(tuple(p)); cg = i // 100; M, O = tw(cg, p); hi = Z[i] - SEA > 450; mt = rng.choice(['rice', 'rice2', 'stub', 'leaf', 'soil'], p=[.08, .12, .2, .4, .2] if hi else [.42, .24, .14, .12, .08]); h = {'rice': .5, 'rice2': .5, 'stub': .3, 'leaf': .45, 'soil': .22}[mt]; v = np.dstack([q[..., 0] - O[0], y + h - O[1], q[..., 1] - O[2]]); nf += 1
            for a in (0, 1):
                for b_ in (0, 1): f = [v[a, b_], v[a + 1, b_], v[a + 1, b_ + 1], v[a, b_ + 1]]; f = f if np.cross(f[1] - f[0], f[2] - f[0])[1] > 0 else f[::-1]; M.tri(mt, [f[0], f[1], f[2], f[0], f[2], f[3]], np.tile(CUP if mt in CROPS else [0, 1, 0], (6, 1)))
            ring = [v[0, 0], v[0, 1], v[0, 2], v[1, 2], v[2, 2], v[2, 1], v[2, 0], v[1, 0]]; mid = v[1, 1]
            for a, b_ in zip(ring, ring[1:] + ring[:1]):
                f = [a, b_, b_ - [0, h + .5, 0], a - [0, h + .5, 0]]; f = f if np.cross(f[1] - f[0], f[2] - f[0]) @ (a - mid) > 0 else f[::-1]; M.quad('stem' if h > .3 else mt, *f)
            clear += [i, int(p[0]), int(p[1])]
for q in pcl: clear += q
# 산속 강의 바위: 물가와 여울에 많고 큰 것은 드묾 · 작은 것은 면 20 개, 큰 것은 80 개
RIV = np.load(os.path.join(OUT, 'river.npy')); rr = np.random.default_rng(83); gr_ = (1 + 5 ** .5) / 2; IV = np.array([[-1, gr_, 0], [1, gr_, 0], [-1, -gr_, 0], [1, -gr_, 0], [0, -1, gr_], [0, 1, gr_], [0, -1, -gr_], [0, 1, -gr_], [gr_, 0, -1], [gr_, 0, 1], [-gr_, 0, -1], [-gr_, 0, 1]]) / np.hypot(1, gr_)
IF = np.array([[0, 11, 5], [0, 5, 1], [0, 1, 7], [0, 7, 10], [0, 10, 11], [1, 5, 9], [5, 11, 4], [11, 10, 2], [10, 7, 6], [7, 1, 8], [3, 9, 4], [3, 4, 2], [3, 2, 6], [3, 6, 8], [3, 8, 9], [4, 9, 5], [2, 4, 11], [6, 2, 10], [8, 6, 7], [9, 8, 1]]); T1 = IV[IF]; m01, m12, m20 = [(T1[:, a] + T1[:, b]) for a, b in ((0, 1), (1, 2), (2, 0))]; m01, m12, m20 = [m / np.linalg.norm(m, axis=1, keepdims=True) for m in (m01, m12, m20)]
T2 = np.concatenate([np.stack(q, 1) for q in ((T1[:, 0], m01, m20), (T1[:, 1], m12, m01), (T1[:, 2], m20, m12), (m01, m12, m20))]); rz, rx = np.nonzero((RIV < 8)); rq = np.c_[rx * CELL + GX0, rz * CELL + GZ0]; dt_, it_ = TP.query(rq); kk = dt_ < 260; rq, it_, dv = rq[kk], it_[kk], RIV[rz[kk], rx[kk]]; nrk = 0
for p0, i, dp in zip(rq, it_, dv):
    for _ in range(rr.poisson(.27 if abs(dp) < .7 else .07)):
        p = p0 + rr.uniform(-4, 4, 2); r_ = float(np.clip(.42 * np.exp(rr.normal(0, .62)), .25, 2.3))
        if RT0.query(p)[0] < 9 or (rpts and RPT0.query(p)[0] < 5): continue
        M, O = tw(int(i) // 100, p); T = T2 if r_ > .95 else T1; w_ = rr.normal(size=(3, 3)); f_ = 1 + .16 * np.sin(T @ w_[0] * 2.3 + w_[1, 0]) + .1 * np.sin(T @ w_[1] * 4.1); a = rr.uniform(0, 2 * np.pi); bv_ = T * f_[..., None] * [r_ * rr.uniform(1., 1.5), r_ * rr.uniform(.6, .9), r_]; bv_ = np.stack([bv_[..., 0] * np.cos(a) + bv_[..., 2] * np.sin(a), bv_[..., 1], bv_[..., 2] * np.cos(a) - bv_[..., 0] * np.sin(a)], -1) + [p[0] - O[0], gnd(p[None])[0] + r_ * .22 - O[1], p[1] - O[2]]
        N_ = np.cross(bv_[:, 1] - bv_[:, 0], bv_[:, 2] - bv_[:, 0]); ok = N_[:, 1] > -.3 * np.linalg.norm(N_, axis=1); bv_, N_ = bv_[ok], N_[ok]; M.tri('rk' + str(rr.integers(1, 4)), bv_.reshape(-1, 3), np.repeat(N_ / np.linalg.norm(N_, axis=1, keepdims=True), 3, 0)); nrk += 1
print('강바위', nrk)
size = 0
for c, M in TW.items(): f = os.path.join(PRJ, 'models', 'sw', f'tw_{c}.glb'); M.save(f); size += os.path.getsize(f); out.append([c, KN['town'], TO[c][0], TO[c][1], TO[c][2], 0., 1., 1., 0, 0])
print('논밭 %d · 도로와 논밭 %.1f MB' % (nf, size / 1e6))
for p in sid: clear += [0, int(p[0]), int(p[1])]
for h in hs: clear += [0, int(h[1]), int(h[3])]
clear = cover(clear); ex = [[i, P[i][0], P[i][1], 13] for i in range(0, len(P), 2) if K[i] < 2] + [[0, q[0], q[1], 62 if q[2] > 100 else min(25, q[2] / 2 + 8)] for q in site]      # 선로 둘레 9 m · 역 앞마당
for i in range(0, len(P), 3):                             # 바다 전망: 선로와 바다 사이 150 m
    if SV[i] and K[i] < 2: ex += [[i, *(P[i] + left(i) * SV[i] * e), r] for e, r in ((35, 30), (95, 40))]
clear = sorted(clear + [[int(v) for v in q] for q in ex]); print('나무 치울 원 모두', len(clear))
# 선로와 선로 사이 (26 m 까지) 의 땅 = 잔자갈: 선로를 2 m 칸에 찍고 13 m 부풀렸다 되돌려 사이를 메움 → 땅 격자점마다 칠할 자리
gv = []; rp_ = np.concatenate([P[K < 2], np.array(sid)]); tl_ = collections.defaultdict(list); [tl_[(int(x // 1024), int(z // 1024))].append((x, z)) for x, z in rp_]; RT_ = cKDTree(np.concatenate([curve(P, np.arange(0, len(P) - 1, .1)), np.array(sid)])); GT_ = cKDTree(P)
yy, xx = np.mgrid[-32:544, -32:544]
for tx_, tz_ in tl_:
    c_ = np.stack([tx_ * 1024 + xx * 2 + 1, tz_ * 1024 + yy * 2 + 1], -1).astype(float); d_ = RT_.query(c_, distance_upper_bound=16)[0]; fill = (nd.distance_transform_edt(d_ < 13) * 2 > 11.2) & (d_ > 2.6)      # 되돌리면 외길은 선만 남음 → 노반 (반폭 2.75 m) 밖에 남은 곳 = 두 선로 사이
    gx_ = np.arange(np.ceil((tx_ * 1024 - GX0) / CELL), np.ceil(((tx_ + 1) * 1024 - GX0) / CELL)) * CELL + GX0; gz_ = np.arange(np.ceil((tz_ * 1024 - GZ0) / CELL), np.ceil(((tz_ + 1) * 1024 - GZ0) / CELL)) * CELL + GZ0; X_, Y_ = np.meshgrid(gx_, gz_)
    near_ = nd.uniform_filter(fill.astype(float), 5)[((Y_ - tz_ * 1024) // 2).astype(int) + 32, ((X_ - tx_ * 1024) // 2).astype(int) + 32] > .16; q = np.c_[X_[near_], Y_[near_]]
    if len(q): dn_, i_ = GT_.query(q); gv += [(int(i), int(round(a)), int(round(b))) for i, a, b in zip(i_, *q.T) if K[i] < 2 or RT_.query((a, b))[0] < 12]
gv = {(a // 512, b // 512, a, b, 5) for _, a, b in gv}
# 산속 강의 자갈밭 (6 = 물자갈 · 반지름 13 m · 한 칸 걸러) 과 선로 옆 숲 비탈의 낙엽 바닥 (7 · 반지름 18 m · 두 줄)
rz, rx = np.nonzero(RIV < 8); k_ = (rz + rx) % 2 == 0; rq = np.c_[rx[k_] * CELL + GX0, rz[k_] * CELL + GZ0]; rq = rq[GT_.query(rq)[0] < 420]; gv |= {(int(a // 512), int(b // 512), int(round(a)), int(round(b)), 6) for a, b in rq}; n6 = len(rq); n7 = 0
for i in range(0, len(P), 2):
    for s_ in ((1, -1) if K[i] < 2 else ()):
        for e_ in (15, 35):
            p = P[i] + left(i) * s_ * e_; v_ = float(cl(p[None])[0])
            if .13 < v_ < .85 and RT_.query(p)[0] > 11 and not wetp(p): gv.add((int(p[0] // 512), int(p[1] // 512), int(round(p[0])), int(round(p[1])), 7)); n7 += 1
print('강가 자갈', n6, '낙엽 바닥', n7); gv = sorted(gv, key=lambda q: (q[0], q[1], -q[4], q[2], q[3])); gc_ = []      # 512 m 칸마다 묶음 [칸 가운데 x, z, 첫 번호, 다음 칸의 첫 번호] → 땅이 뜨기 전에 가까운 칸만 등록
for n_, q in enumerate(gv):
    if not gc_ or gc_[-1][:2] != [q[0] * 512 + 256, q[1] * 512 + 256]: gc_.append([q[0] * 512 + 256, q[1] * 512 + 256, n_ + 1, 0])
    gc_[-1][3] = n_ + 2
[json.dump([v for q in l for v in q], open(os.path.join(PRJ, 'data', f), 'w'), separators=(',', ':')) for f, l in (('gravel.json', [q[2:] for q in gv]), ('gravel_c.json', gc_))]; np.save(os.path.join(OUT, 'gravel5.npy'), np.array([q[2:4] for q in gv if q[4] == 5], float)); print('잔자갈 칠할 자리', len(gv), '칸', len(gc_), '가장 많은 칸', max(q[3] - q[2] for q in gc_))
json.dump([v for q in clear for v in q], open(os.path.join(PRJ, 'data', 'clear.json'), 'w'), separators=(',', ':'))
for h in hs:                                          # 바닥 = 네 귀퉁이 땅의 75 % 높이 (벽은 땅속까지 이어짐 · 큰 건물은 비탈 위쪽이 조금 묻힘)
    a = np.radians(h[4]); q = np.array([[h[1] + np.cos(a) * u * h[5] / 2 + np.sin(a) * w * h[6] / 2, h[3] - np.sin(a) * u * h[5] / 2 + np.cos(a) * w * h[6] / 2] for u in (-1, 0, 1) for w in (-1, 0, 1)]); y = gnd(q); h[2] = round(float(min(np.percentile(y, 75), y.min() + .4 * h[7])), 1)
# ── 전주 자리 (40 m 마다): 선로 가운데에서 2.2 m 안 · 승강장 가장자리 · 길 위에는 세우지 않음 → 가까운 옆이 비면 외기둥 · 아니면 선로들을 건너는 문형 전주 ──
PI = collections.defaultdict(list); [PI[r[0]].append((r[1], r[2])) for _, rows in PLS for r in rows]; mast = []; cnt = collections.Counter(); last = 1; RPT = cKDTree(rpts)
def spot(i, tr, s_, far, soft):                            # s_ 쪽으로 처음 비는 옆 거리
    for x in np.arange(2.7, far, .15):
        v_ = x * s_
        if min(abs(v_ - t_) for t_ in tr) < 2.2 or rail_.query(P[i] + left(i) * v_)[0] < 2.15: continue
        if any(a - .4 < v_ < b_ + .4 and not (soft and abs(v_ - (a + b_) / 2) < .5) for a, b_ in PI[i]): continue
        d_, j = RPT.query(P[i] + left(i) * v_)
        if d_ < rinf[j][3] / 2 + 1: continue
        return round(float(v_), 2)
for i in range(0, len(P), 4):
    if K[i] != 0: mast += [0, 0, 0, last * 3.15]; continue
    tr = tracks(i) or [0.]; a, b_ = spot(i, tr, last, 4.3, False), spot(i, tr, -last, 4.3, False); x = a if a is not None else b_
    if x is not None: mast += [1, x, 0, x]; last = 1 if x > 0 else -1; cnt['외기둥'] += 1; continue
    a, b_ = (next((v_ for v_ in (spot(i, tr, s_, 24, False), spot(i, tr, s_, 40, True)) if v_ is not None), None) for s_ in (-1, 1))
    if a is None or b_ is None: mast += [0, 0, 0, last * 3.15]; cnt['없음'] += 1; continue
    mast += [2, a, b_, a if last < 0 else b_]; cnt['문형'] += 1
# 철교 기둥: 30 m 까지는 양 끝 교대만 (track.jbl) · 더 길면 20 m 안팎마다 세우되 밑의 길 · 다른 선로를 피해 앞뒤로 옮김 (칸 번호마다 1 + 칸 안의 자리 · 0 = 없음)
pier = np.zeros(len(P)); e_ = np.flatnonzero(np.diff(np.r_[0, (K == 1).astype(int), 0])); up_ = lambda x: (P[min(int(x), len(P) - 2)] * (1 - x % 1) + P[min(int(x), len(P) - 2) + 1] * (x % 1)); np_, mv_, no_ = 0, 0, []; wm_ = rinf[:, 3] / 2; BRY = cKDTree(BRN[:, :2])
def blocked(x, i0):
    p = up_(x); l_ = left(min(int(x), len(P) - 1)); a = np.array([p + l_ * o for o in np.linspace(-2.3, 2.3, 7)]); d_, j_ = RPT.query(a, k=12)
    if (d_ < wm_[np.minimum(j_, len(wm_) - 1)] + 1.3).any(): return True
    if any((abs(j - x) > 20) and np.hypot(*(P[j] - p)) < 5.5 for j in GT_.query_ball_point(p, 5.5)): return True
    return bool(BRY.query(p)[0] < 4.5 and zt(p, -99., 1e3)[0] < Z[int(x)] - 3)
for a, b_ in zip(e_[::2], e_[1::2]):
    if b_ - a <= 3: continue
    n_ = int(np.ceil((b_ - a) / 2.2))
    for m_ in range(1, n_):
        x0 = a + (b_ - a) * m_ / n_; c_ = [x0 + s * o for o in np.arange(0, .95, .1) for s in (1, -1)]; c_ = [x for x in c_ if a + .6 < x < b_ - .6 and pier[int(x)] == 0 and not blocked(x, a)]
        if not c_: no_.append((int(x0), b_ - a)); continue
        pier[int(c_[0])] = round(1 + c_[0] % 1, 2); np_ += 1; mv_ += abs(c_[0] - x0) > .05
json.dump([int(v) if v == int(v) else float(v) for v in pier], open(os.path.join(PRJ, 'data', 'pier.json'), 'w'), separators=(',', ':')); print('철교', len(e_) // 2, '기둥', np_, '옮긴 것', mv_, '세울 자리가 없어 건너뛴 것', no_)
json.dump(mast, open(os.path.join(PRJ, 'data', 'mast.json'), 'w'), separators=(',', ':')); print('전주', dict(cnt), '가장 넓은 문형 %.0f m' % max([mast[k + 2] - mast[k + 1] for k in range(0, len(mast), 4) if mast[k] == 2] + [0]))
# ── 굴로 들어가는 측선 (솔안터널 · 태백선) = 갱문 · 노선에서 멀어져 자른 측선 = 차막이 ──
nm_ = 0; mouth_ = set()
for u, v in J['mouth']:                                   # 땅이 높아 굴이 되는 분기 노선
    if min([np.hypot(u[0] - q[0], u[1] - q[1]) for q in mouth_] + [99]) < 3: continue
    d_, i = TP.query(u); w = V(u, v); y = float(zt(u, Z[i], d_)[0]); mouth_.add(tuple(u)); put('portal', np.array(u) + w * 4, y, np.degrees(np.arctan2(*w))); put('plug', np.array(u) + w * 4, y, np.degrees(np.arctan2(*w)) + 180); nm_ += 1
for u, v in MOUTH:
    d_, i = TP.query(u); w = V(u, v)
    if not 2.5 < d_ < LIM or SID.query(u)[0] > 9 or u in mouth_ or len(adj[u]) != 1: continue
    mouth_.add(u)
    y = float(zt(u, Z[i], d_)[0])
    if gnd((np.array(u) + w * 14)[None])[0] - y > 3: yw = np.degrees(np.arctan2(*w)); put('portal', u, y, yw); put('plug', u, y, yw + 180); nm_ += 1
    else: put('buffer', np.array(u) + w * 1.6, y - .03, np.degrees(np.arctan2(*w)))
nc_ = 0
for q, w, d_, i, kk in CUT:
    if d_ < 860 and i > 8: print('띠가 끊김', int(i), round(float(d_)), kk, end=' · ')
    if min([np.hypot(q[0] - u[0], q[1] - u[1]) for u in mouth_] + [99]) < 16 or d_ > 400: continue
    put('buffer', q + w * 1.6, float(zt(q, Z[i], d_)[0]) - .03, np.degrees(np.arctan2(*w))); nc_ += 1
print('측선 갱문', nm_, '· 자른 끝의 차막이', nc_, [(int(q[3]), round(float(q[2])), q[4]) for q in CUT])
# ── 차막이: 자료에서 측선이 끝나는 곳 ──
for n in [n for n in adj if len(adj[n]) == 1]:
    d_, i = TP.query(n); v = V(next(iter(adj[n])), n)
    if n not in mouth_ and 2.5 < d_ < LIM and (K[i] == 0 or d_ > 75) and SID.query(n)[0] < 9: put('buffer', np.array(n) + v * 1.6, float(zt(n, Z[i], d_)[0]) - .03, np.degrees(np.arctan2(v[0], v[1])))
# ── 녹색 울타리: 마차리 ~ 동해 양쪽 (보도: 2020 년 · 총 30 km) · 동해 ~ 옥계는 집이 붙은 16 곳 (보도의 16 곳 · 정확한 자리는 어림) ──
gs = dict(zip(NM, GP)); FE = {}; FO = {}; fkm = 0; hx = cKDTree(np.array([np.mean(geo.ring(f), 0) for f in feats('p_foot.geojson')])); rail_all = rail_
span_ = [(gs['마차리'], gs['동해'], s) for s in (-1, 1)]; run = []
for s in (-1, 1):
    near = np.array([K[i] == 0 and len(hx.query_ball_point(P[i] + s * left(i) * 28, 26)) > 1 for i in range(gs['동해'] + 25, gs['옥계'])]); near = nd.binary_closing(np.pad(near, 12), iterations=8)[12:-12]; lab, k = nd.label(near)
    run += [(int(r[-1] - r[0]), int(r[0]) + gs['동해'] + 25, int(r[-1]) + gs['동해'] + 26, s) for r in (np.nonzero(lab == z)[0] for z in range(1, k + 1)) if len(r) > 6]
run = sorted(run, reverse=True)[:16]; span_ += [r[1:] for r in run]; psp = cKDTree(np.array([P[r[0]] + left(r[0]) * v for _, rows in PLS for r in rows for v in (r[1], r[2])]))
rw_ = np.concatenate([np.full(len(r[0]), r[1]) for r in RD]); brg = np.concatenate([np.full(len(r[0]), r[2]) for r in RD])
for a, e, s in span_:
    u_ = np.arange(a, e, .25); p0 = curve(P, u_); ii = np.clip(np.round(u_).astype(int), 0, len(P) - 1); tn = np.gradient(p0, axis=0); tn /= np.hypot(*tn.T)[:, None]; nl = np.c_[tn[:, 1], -tn[:, 0]] * s; off = np.full(len(u_), 99.)
    for o in np.arange(16., 5.1, -.4): off[rail_all.query(p0 + nl * o)[0] > 4.6] = np.minimum(off[rail_all.query(p0 + nl * o)[0] > 4.6], o)
    for o in np.arange(5.2, 16., .8): bad = (rail_all.query(p0 + nl * off[:, None])[0] < 4.6); off[bad] += .8      # 바깥 측선까지 벗어남
    q = nd.gaussian_filter1d(nd.maximum_filter1d(np.minimum(off, 16), 17), 6, mode='nearest'); f = p0 + nl * q[:, None]; dr, ir = ft.query(f)
    ok = (K[ii] == 0) & (off < 16) & (rail_all.query(f)[0] > 3.6) & ((dr > rw_[ir] / 2 + .7) | (brg[ir] > 0)) & (psp.query(f)[0] > 9); ok &= np.array([not any(abs(g - x[0]) < 1.2 for x in XS) for g in u_]); ok &= ~np.array([wetp(v) for v in f])
    for x in range(len(f)):                                # 역사와 건물 벽을 뚫지 않음
        if ok[x] and (bump(f[x], .3) or hx.query(f[x])[0] < 4): ok[x] = False
    y = nd.gaussian_filter1d(gnd(f), 2); lab, k = nd.label(ok)
    for z in range(1, k + 1):
        r = np.nonzero(lab == z)[0]
        if len(r) < 8: continue
        fkm += len(r) * 2.5
        nx_ = -1
        for j in r:
            cg = int(ii[j]) // 100
            if cg not in FE: M = FE[cg] = Mesh(); M.mat_('net', '#2f6a48', 0, .7, double=True); M.mat_('post', '#2c5a40', .1, .6); FO[cg] = np.array([f[j, 0], y[j], f[j, 1]])
            M, O = FE[cg], FO[cg]; W = lambda j, h: np.array([f[j, 0], y[j] + h, f[j, 1]]) - O; M.box('post', W(j, .85), (.06, 1.9, .06), 'b')
            if j == r[-1]: continue
            if j >= nx_:                                  # 가로 살: 곧은 동안 한 장으로 (3 cm 안)
                nx_ = j + 1
                while nx_ < r[-1] and nx_ - j < 12 and int(ii[nx_ + 1]) // 100 == cg:
                    A_, B_ = np.r_[f[j], y[j]], np.r_[f[nx_ + 1], y[nx_ + 1]]; s_ = np.arange(j + 1, nx_ + 1); w_ = ((s_ - j) / (nx_ + 1 - j))[:, None]
                    if np.abs(np.c_[f[s_], y[s_]] - A_ * (1 - w_) - B_ * w_).max() > .03: break
                    nx_ += 1
                for h, w_ in ((.08, .025), (.4, .008), (.72, .008), (1.04, .008), (1.36, .008), (1.72, .025)): M.quad('net', W(j, h - w_), W(nx_, h - w_), W(nx_, h + w_), W(j, h + w_))      # 철망의 가로 · 세로 살 (양면)
            tv = np.array([f[j + 1, 0] - f[j, 0], y[j + 1] - y[j], f[j + 1, 1] - f[j, 1]])
            for k_ in range(1, 6): c_ = W(j, 0) + tv * k_ / 6; e_ = tv * .0026; M.quad('net', c_ - e_ + [0, .08, 0], c_ + e_ + [0, .08, 0], c_ + e_ + [0, 1.72, 0], c_ - e_ + [0, 1.72, 0])
size = 0
for c, M in FE.items(): p_ = os.path.join(PRJ, 'models', 'sw', f'fn_{c}.glb'); M.save(p_); size += os.path.getsize(p_); out.append([c, KN['fence'], *FO[c], 0., 1., 1., 0, 0])
print('녹색 울타리 %.1f km · 동해~옥계 %d 곳 · %.1f MB' % (fkm / 1000, len(run), size / 1e6), '· 차막이', sum(q[1] == KN['buffer'] for q in out))
out.sort(key=lambda q: q[0]); json.dump([round(float(v), 2) for q in out for v in q], open(os.path.join(PRJ, 'data', 'yards.json'), 'w'), separators=(',', ':')); json.dump(KIND, open(os.path.join(PRJ, 'data', 'yardkind.json'), 'w'))
hs.sort(); json.dump([v for h in hs for v in h], open(os.path.join(PRJ, 'data', 'houses.json'), 'w'), separators=(',', ':'))
print('실제 건물 자리에 세운 역사', len(log), log); print('마당 조각', len(out), collections.Counter(KIND[int(q[1]) - 1] for q in out)); print('집', len(hs), '겹쳐서 뺌', cut, '어림해 세운 민가', made)
