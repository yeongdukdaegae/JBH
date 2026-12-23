#!/usr/bin/env python3
"""3 단계 — 땅 · 노선 · 집 · 강 굽기   (python3 tools/3_bake.py · 필요: numpy scipy pillow osqp shapely)
  terrain/w_<x>_<z>.png 높이 타일 (16 비트) · data/route.json 노선 · data/stations.json 역 · data/houses.json 집 · models/water/*.glb 강"""
import collections
import glob, shapely, zlib, struct
from geo import *
from glb import Mesh
R = route(); T0 = GX0; HMAX = 1400.0
P = np.concatenate([R[k][0] for k in 'ABC']); Z = np.concatenate([R[k][1] for k in 'ABC']); K = np.concatenate([R[k][2] for k in 'ABC']).copy()
DUP = np.concatenate([np.zeros(len(R['A'][0]), bool), R['B'][3], R['C'][3]]); NA, NB, NC = (len(R[k][0]) for k in 'ABC'); OFF = {'A': 0, 'B': NA, 'C': NA + NB}
# ── 땅 ──
H = DEM + SEA; nz, nx = H.shape; X = GX0 + np.arange(nx) * CELL; ZZ = GZ0 + np.arange(nz) * CELL
km = np.arange(len(P)) * STEP / 1000
# 바다: 높이 자료가 0.25 m 아래인 곳만 바닥으로 내림 · 그 위 (백사장 · 해발 0.3 ~ 1 m) 는 물 위로 남김
# 자료의 해안은 백사장이 물 아래로 꺼지고 300 m 앞에 가짜 둔덕이 있음 → 해발 1.6 m 선에서의 거리로 백사장 (완만한 곳 48 m · 가파른 곳 10 m) 을 다시 만듦
seaz = ZZ < P[NA + NB + 4400][1]; zi = np.nonzero(seaz)[0]; zs = slice(zi[0], zi[-1] + 1); h_ = H[zs]; ld, k_ = nd.label(h_ > SEA + 1.6); big = np.bincount(ld.ravel()) > 1500; big[0] = False; hard = big[ld]
dl = nd.distance_transform_edt(~hard) * CELL; gy, gx = np.gradient(nd.gaussian_filter(h_, 2), CELL); st_ = nd.maximum_filter(np.hypot(gx, gy), 9); wb = nd.gaussian_filter(np.where(st_ > .3, 10., 48.), 6)
wet = nd.label(~hard & (h_ < SEA + .25)); sz = np.bincount(wet[0].ravel()); sz[0] = 0; near = nd.distance_transform_edt(wet[0] != sz.argmax()) * CELL < 420      # 큰 바다와 이어진 물가만 (안쪽 낮은 논은 그대로)
sh = ~hard & near; h_[sh] = np.where(dl < wb, SEA + 1.5 - 1.9 * dl / wb, SEA - .5 - np.minimum((dl - wb) * .06, 6.5))[sh]; SHO = np.zeros(H.shape, bool); SHO[zs] = nd.binary_dilation(sh, iterations=2); print('다시 만든 해안 칸', int(sh.sum()))
# 백사장 옆 선로: 자료 (30 m 간격) 가 남긴 넓은 둔덕을 깎아 선로에서 12 m 밖부터 3 할 비탈로 백사장까지 내림 — 객차에서 모래가 보이게
be_ = sh & (dl < wb) & (wb > 30); db = nd.distance_transform_edt(~be_) * CELL; ds_ = nd.distance_transform_edt(~(sh & (dl > wb))) * CELL; ce = np.argwhere((db < 95) & (h_ > SEA + 1.6)); xy = np.c_[ce[:, 1] * CELL + GX0, (ce[:, 0] + zi[0]) * CELL + GZ0]; d_, i_ = cKDTree(P).query(xy)
pr_ = np.clip(((P[i_][:, 1] - GZ0) / CELL).astype(int) - zi[0], 0, h_.shape[0] - 1), np.clip(((P[i_][:, 0] - GX0) / CELL).astype(int), 0, h_.shape[1] - 1); k = (d_ < 130) & (d_ > 11) & (ds_[ce[:, 0], ce[:, 1]] < ds_[pr_] - 9) & (K[i_] != 'tunnel') & (K[i_] != 'bridge')
ce, tg = ce[k], np.maximum(SEA + 1.6, Z[i_[k]] - 1 - (d_[k] - 12) * .3); h_[ce[:, 0], ce[:, 1]] = np.minimum(h_[ce[:, 0], ce[:, 1]], tg); print('백사장 쪽으로 깎은 칸', int(k.sum()))
# 굴: OSM 의 굴 구간 + 땅이 선로보다 15 m 넘게 높은 곳은 굴로 이어 붙임 (짧은 틈 메움)
over = dem(P) - Z; K[(K == '') & (nd.minimum_filter1d(over, 5) > 15)] = 'T'
for a in range(1, len(K) - 4):                       # 40 m 보다 짧은 틈은 굴로 이음
    if K[a - 1] == 'T' and K[a] == '' and 'T' in K[a:a + 4]: K[a] = 'T'
def runs(kind):
    e = np.flatnonzero(np.diff(np.r_[0, (K == kind).astype(int), 0])); return [(a, b - 1) for a, b in zip(e[::2], e[1::2])]
for a, b in runs('T'):
    if b - a < 3: K[a:b + 1] = ''
# 굴다리: 길이 선로를 건너는데 둘레 땅이 레일보다 2.6 m 넘게 낮은 곳 = 둑 밑으로 지나감 → 30 m 철교를 놓음 (철도 자료에는 빠져 있는 짧은 다리)
_u = np.arange(0, len(P) - 1, .1); PF = curve(P, _u); FT = cKDTree(PF); near_i = lambda q: (lambda d, j: (d, np.clip(np.round(_u[j]).astype(int), 0, len(P) - 1)))(*FT.query(q)); gul = []
def roads(skip):
    for f in feats('p_road.geojson'):
        if any(w in f['properties']['flag'] for w in skip): continue
        g = f['geometry']
        for c in (g['coordinates'] if g['type'].startswith('Multi') else [g['coordinates']]):
            q = warp(xz(c)); d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]
            if d[-1] >= 12: t = np.arange(0, d[-1], 2.); yield np.stack([np.interp(t, d, q[:, j]) for j in (0, 1)], 1)
for q in roads(('bridge', 'tunnel')):
    dd, ii = near_i(q); k = int(dd.argmin()); i = int(ii[k]); w = np.r_[q[max(k - 13, 0):max(k - 6, 0)], q[k + 7:k + 14]]
    if dd[k] < 1.6 and 0 < k < len(q) - 1 and K[i] == '' and len(w) and np.median(dem(w)) - Z[i] < -2.6 and 3 < i < len(P) - 4 and np.hypot(*np.diff(P[i - 3:i + 4], axis=0).T).max() < 15: gul.append(i)
for c in json.load(open(os.path.join(OUT, 'under.json'))):          # 자료에 '굴' 로 적힌 짧은 길 = 선로 밑의 굴다리
    q = warp(xz(c)); d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]; q = np.stack([np.interp(np.arange(0, d[-1], 1.), d, q[:, j]) for j in (0, 1)], 1); dd, ii = near_i(q); i = int(ii[dd.argmin()])
    if dd.min() < 1.6 and K[i] == '' and 3 < i < len(P) - 4 and all(abs(i - g) > 4 for g in gul): gul.append(i)
gul += [i for i in (2795, 5508, 11533, 17761, 19240, 19432) if K[i] == '']           # 철교 바로 옆이나 골짜기에서 4 ~ 5 m 낮게 지나는 짧은 길 (봉성 · 현동 · 도계 · 정동진 앞 · 강릉 앞 두 곳): 철교를 놓거나 그만큼 늘임
for i in gul: K[i - 1:i + 2] = np.where(K[i - 1:i + 2] == '', 'B', K[i - 1:i + 2])
print('굴다리', sorted(gul))
# 다리 끝에 바짝 붙어 밑으로 지나는 길: 교대가 길을 막지 않게 다리를 그쪽으로 늘임
_w = {'trunk': 10, 'primary': 10, 'secondary': 8, 'tertiary': 7, 'service': 3.6}; _t = np.gradient(PF, axis=0); _t /= np.maximum(np.hypot(*_t.T), 1e-6)[:, None]; crs = []
for f in feats('p_road.geojson') + feats('p_lane.geojson'):
    fl = f['properties'].get('flag') or ''; g = f['geometry']
    if 'bridge' in fl or 'tunnel' in fl: continue
    for c in (g['coordinates'] if g['type'].startswith('Multi') else [g['coordinates']]):
        q = warp(xz(c)); d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]
        if d[-1] < 3: continue
        t = np.arange(0, d[-1], 1.); q = np.stack([np.interp(t, d, q[:, j]) for j in (0, 1)], 1); dd, j = FT.query(q); v = q - PF[j]; sg = np.sign(v[:, 0] * _t[j, 1] - v[:, 1] * _t[j, 0])
        for k in np.nonzero((sg[1:] != sg[:-1]) & (dd[1:] < 1.6))[0]: w_ = q[k + 1] - q[k]; co = abs(w_ @ _t[j[k]]) / np.hypot(*w_); h_ = float(np.median(dem(np.r_[q[max(k - 26, 0):max(k - 12, 0)], q[k + 13:k + 27], q[k:k + 1]]))) - Z[int(_u[j[k]])]; crs.append((_u[j[k]], (_w.get(f['properties'].get('cls'), 5 if 'cls' in f['properties'] else 2.8) / 2 + 2.9 * co) / max((1 - co * co) ** .5, .25) + 1.0, h_, q, k))
ext_ = []
for _ in range(4):
    for a, b in runs('B'):
        for x, need, h_, *_q in crs:
            if not (a <= x <= b + 1 or a - .6 <= x <= b + 1.6): continue
            for e_, s_ in ((a - 1, x - a), (b + 1, b + 1 - x)):
                if s_ * 10 < need and 3 < e_ < len(P) - 4 and K[e_] == '' and np.hypot(*np.diff(P[e_ - 1:e_ + 3], axis=0).T).max() < 15: K[e_] = 'B'; ext_.append(e_)
print('길을 피해 늘인 다리', len(ext_), sorted(map(int, ext_)))
# ── 역 마당: 측선 (QGIS 60 m 버퍼 안의 선로) · 승강장 · 역사 자리 — 땅도 함께 평평하게 ──
ST = [('영주', 'A', .62, 0), ('문단', 'A', 9.7, 0), ('봉화', 'A', 15.4, 40), ('봉성', 'A', 26.4, 0), ('법전', 'A', 32.9, 0), ('춘양', 'A', 38.55, 40), ('녹동', 'A', 43.4, 0), ('임기', 'A', 48.25, 0), ('현동', 'A', 53.4, 30), ('분천', 'A', 59.98, 30), ('양원', 'A', 66.1, 0), ('승부', 'A', 69.83, 30),
      ('석포', 'A', 77.45, 40), ('동점', 'A', 83.5, 0), ('철암', 'A', 87.6, 60), ('백산', 'A', 92.15, 0), ('동백산', 'A', 93.95, 0), ('통리', 'A', 96.3, 60), ('심포리', 'A', 103.55, 0), ('흥전', 'A', NA * STEP / 1000 - .13, 45), ('나한정', 'B', NB * STEP / 1000 - .13, 45), ('도계', 'C', 3.87, 50),
      ('고사리', 'C', 8.6, 0), ('마차리', 'C', 13.8, 0), ('신기', 'C', 19.29, 30), ('미로', 'C', 29.0, 0), ('도경리', 'C', 32.8, 0), ('동해', 'C', 40.25, 60), ('묵호', 'C', 46.24, 45), ('옥계', 'C', 58.8, 0), ('정동진', 'C', 68.92, 60), ('안인', 'C', 76.3, 0), ('강릉', 'C', NC * STEP / 1000 - .05, 999)]
JX = [170, 9310, 11370, 16874, 18088, 18985, 19234]        # 역에서 700 m 밖의 분기 · 합류부 (노선 번호) — 역 번호 0 으로 같은 일을 함
tP = cKDTree(P); raw_ = [q for q, m in rails(P) if not m]; tC = cKDTree(main_curve(P))
hdg = np.concatenate([np.degrees(np.arctan2(*np.gradient(R[k][0], axis=0).T)) for k in 'ABC']); yard, YP, YZ, CUTY = [], [], [], []
# 역의 자리: 실제 승강장의 가운데 → 없으면 실제 역 건물 → 없으면 위의 어림 거리
PL_ = real_platforms()
for j, (nme, l, k_, w_) in enumerate(ST):
    if nme == '강릉': continue
    o0 = OFF[l]; n_ = {'A': NA, 'B': NB, 'C': NC}[l]; g = o0 + int(k_ * 100); q = [p for p in PL_ if np.hypot(*(p.mean(0) - P[g])) < 420]; b_ = real_station(nme, P[g]); c = np.concatenate(q).mean(0) if q else b_.mean(0) if b_ is not None else None
    if c is not None: i = int(np.argmin(np.hypot(*(P[o0:o0 + n_] - c).T))); print(nme, '역 자리 %+d m' % ((o0 + i - g) * 10), end=' · '); ST[j] = (nme, l, min(max(i, 12), n_ - 13) / 100 + 1e-6, w_)
# ── 갈라져 나가는 노선 (중앙선 · 경북선 · 태백선 · 태백삼각선 · 삼척선 · 시멘트선 …): 제 높이로 본선에서 900 m 까지 ──
from PIL import Image, ImageDraw
im = Image.new('1', (nx, nz)); dr = ImageDraw.Draw(im); px = lambda c: [((a - E0 - GX0) / CELL, (N0 - b - GZ0) / CELL) for a, b in c]
for f in feats('p_water.geojson'):
    if f['properties'].get('cls') == 'sea': continue            # 바다 다각형을 강으로 파면 백사장 안쪽에 물길이 생김
    g = f['geometry']
    for pol in (g['coordinates'] if g['type'] == 'MultiPolygon' else [g['coordinates']]):
        dr.polygon(px([q[:2] for q in pol[0]]), fill=1)
        for h in pol[1:]: dr.polygon(px([q[:2] for q in h]), fill=0)
wm = np.array(im); del im
_w = nd.binary_dilation(wm, iterations=1); at_ = lambda q: (np.clip(((q[:, 1] - GZ0) / CELL).round().astype(int), 0, nz - 1), np.clip(((q[:, 0] - GX0) / CELL).round().astype(int), 0, nx - 1))
BRN, MO = branches(P, Z, K, [(q, False) for q in raw_], lambda q: _w[at_(q)]); BT = cKDTree(BRN[:, :2]); bh_ = np.radians(BRN[:, 4]); bu_ = np.c_[np.sin(bh_), np.cos(bh_)]; ngul = 0
for q in roads(('bridge', 'tunnel')):                      # 둑 밑으로 지나는 길 → 다리
    dd, j = BT.query(q); v = q - BRN[j, :2]; on = np.nonzero((np.abs(v[:, 0] * bu_[j, 1] - v[:, 1] * bu_[j, 0]) < 1.3) & (dd < 6) & (BRN[j, 6] > 60))[0]
    for k in on:
        w = np.r_[q[max(k - 13, 0):max(k - 6, 0)], q[k + 7:k + 14]]
        if len(w) and np.median(dem(w)) - BRN[j[k], 2] < -3.4: ngul += 1; BRN[[n for n in BT.query_ball_point(BRN[j[k], :2], 11) if BRN[n, 6] > 55], 5] = 1
print('분기 노선 밑으로 지나는 길', ngul)
isb = lambda m, h: any(BRN[n, 6] > 58 and abs((m - BRN[n, :2]) @ [bu_[n, 1], -bu_[n, 0]]) < 1.3 for n in BT.query_ball_point(m, 7.5))
base_ = []; allm = []
def tY(m):                                             # 이웃 역 범위와 겹쳐 두 번 놓지 않게
    if allm and np.hypot(*(np.array(allm) - m).T).min() < 1.5: return False
    allm.append(m); return True
for si, (nme, l, k_, w_) in list(enumerate(ST)) + [(-1, ('', 'A' if g < NA else 'C', (g - OFF['A' if g < NA else 'C']) / 100, -1)) for g in JX]:
    g0 = OFF[l] + int(round(k_ * 100)) if si < 0 else OFF[l] + int(k_ * 100); o0 = OFF[l]; o1 = o0 + {'A': NA, 'B': NB, 'C': NC}[l]; near_ = []; done = []
    u = lambda i: np.array([np.cos(np.radians(hdg[i])), -np.sin(np.radians(hdg[i]))])
    for q in raw_:
        if len(q) < 2 or np.hypot(*(q - P[g0]).T).min() > 700: continue
        d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]
        for t in np.arange(5, d[-1] - 4, 10.0):
            p, p2 = [np.array([np.interp(t + e, d, q[:, j]) for j in (0, 1)]) for e in (-1, 1)]; m = (p + p2) / 2; i0, i1 = max(o0, g0 - 60), min(o1, g0 + 60); i = i0 + int(np.argmin(np.hypot(*(P[i0:i1] - m).T))); di = tC.query(m)[0]
            off = float((m - P[i]) @ u(i))
            if i in (i0, i1 - 1) or di < 2.4 or abs(off) > 75 or K[i] == 'T' or (done and np.hypot(*(np.array(done) - m).T).min() < 2.2): continue
            if di > 50 and isb(m, 0): continue             # 분기 노선은 아래에서 제 높이로 놓음
            done.append(m); near_.append((i, off)); yard.append([si + 1, 1, m[0], Z[i], m[1], np.degrees(np.arctan2(*(p2 - p)))]) if tY(m) else None
            YP.append(m); YZ.append(Z[i])
            if K[i] == 'B': CUTY.append(len(YP) - 1)              # 작은 다리 옆의 측선: 밑은 메우지 않고 솟은 땅만 깎음
    c = [o for i, o in near_ if abs(i - g0) < 9]; s1 = [o for o in c if o > 0]; s2 = [-o for o in c if o < 0]
    sd, base = (1, 0) if not [o for o in s1 if o < 9] else (-1, 0) if not [o for o in s2 if o < 9] else (1, max(s1)) if len(s1) <= len(s2) else (-1, max(s2))
    if si < 0: continue
    base_.append([si + 1, g0, sd, float(base)])            # 승강장 쪽 (1 왼쪽 · -1 오른쪽) 과 그쪽 측선의 끝
    n_ = 6 if w_ == 0 else 10
    for i in range(max(o0 + 1, g0 - n_), min(o1 - 1, g0 + n_)):
        if K[i]: continue
        m = P[i] + u(i) * sd * (base + 3.75); yard.append([si + 1, 2, m[0], Z[i], m[1], hdg[i] + (0 if sd > 0 else 180)])
        for e in (3, 10, 17): YP.append(P[i] + u(i) * sd * (base + e)); YZ.append(Z[i])
    for q in [p for p in PL_ if np.hypot(*(p.mean(0) - P[g0])) < 420] + [q for q in [real_station(nme, P[g0])] if q is not None]:
        for p in np.vstack([q, q.mean(0)]): i = int(tP.query(p)[1]); YP.append(p); YZ.append(Z[i])
    i = min(max(g0 + 3, o0), o1 - 1); m = P[i] + u(i) * sd * (base + 5.2); yard.append([si + 1, 4, m[0], Z[i], m[1], hdg[i] + 90])      # 역명판 (역사는 7 단계)
s_ = cKDTree(np.array([q[2:5:2] for q in yard if q[1] == 1])); BP = []
for x, z, y, gr, hh, fl, dm, i in BRN:                      # 이미 놓은 측선과 겹치지 않는 점만
    m = np.array([x, z]); h = np.radians(hh)
    if dm < 2.4 or any(abs((s_.data[n] - m) @ [np.cos(h), -np.sin(h)]) < 1.3 for n in s_.query_ball_point(m, 5.5)): continue
    yard.append([0, 1, x, y, z, hh, -np.degrees(np.arctan(gr))]); BP.append((x, z, y, fl))
BP = np.array(BP); print('분기 노선 침목', len(BP))
s_ = np.array([q[2:5:2] for q in yard if q[1] == 1]); pr_ = cKDTree(s_).query_pairs(13, output_type='ndarray')            # 본선과 이어지지 않은 짧은 측선 조각은 버림
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
lb_ = connected_components(coo_matrix((np.ones(len(pr_)), (pr_[:, 0], pr_[:, 1])), shape=(len(s_),) * 2))[1]; dm_ = tC.query(s_)[0]; bad = {k for k in set(lb_) if dm_[lb_ == k].min() > 8 and (lb_ == k).sum() < 30}; it_ = iter(lb_)
n_ = len(yard); yard = [q for q in yard if q[1] != 1 or next(it_) not in bad or q[0] == 0]; print('외딴 측선 침목 버림', n_ - len(yard))
up = np.full(H.shape, 1e9, np.float32); lo = np.full(H.shape, -1e9, np.float32); band = np.zeros(H.shape, bool); W = 15; ox, oz = np.meshgrid(np.arange(-W, W + 1), np.arange(-W, W + 1))
deep = np.zeros(len(K), bool)
for a, b in runs('T'): deep[a + 2:b - 1] = True      # 갱문에서 20 m 안쪽부터 산을 덮음 (갱문 앞이 흙에 막히지 않게)
PQ = np.concatenate([P, YP, BP[:, :2]]); ZQ = np.r_[Z, YZ, BP[:, 2]]; KQ = np.r_[K, np.where(np.isin(np.arange(len(YP)), CUTY), 'T', ''), np.where(BP[:, 3] > 0, 'B', '')]; dq = np.r_[deep, np.zeros(len(YP) + len(BP), bool)]
bed = ZQ - .95                                        # 레일 위에서 자갈 바닥까지 0.95 m
for i in range(len(PQ)):
    c, r = int(round((PQ[i, 0] - GX0) / CELL)), int(round((PQ[i, 1] - GZ0) / CELL)); s = np.s_[r - W:r + W + 1, c - W:c + W + 1]
    d = np.hypot((c + ox) * CELL + GX0 - PQ[i, 0], (r + oz) * CELL + GZ0 - PQ[i, 1]); e = np.maximum(d - 7.5, 0); band[s] |= d < 70
    if dq[i]: lo[s] = np.maximum(lo[s], np.where(d < 40, ZQ[i] + 9.5 - np.maximum(d - 9, 0) * .8, -1e9))
    elif KQ[i] == 'B': up[s] = np.minimum(up[s], ZQ[i] - 4 + e * 1.0)
    else:
        up[s] = np.minimum(up[s], bed[i] + e * .95)  # 깎기 비탈 44 도
        lo[s] = np.maximum(lo[s], np.where(KQ[i] == 'T', -1e9, bed[i] - e * .62))   # 쌓기 비탈 32 도
H = np.maximum(np.minimum(H, up), np.where(lo > -1e8, lo, H)); H = np.minimum(H, np.where(lo > up, up, 1e9))
# ── 강: 물 다각형 안 = 이웃 물가 높이를 고르게 한 수면 · 강바닥은 1.6 m 아래 ──
raw = np.where(wm, np.minimum(DEM + SEA, up - 3), 0).astype(np.float32); s1, s2 = nd.gaussian_filter(raw, 7), nd.gaussian_filter(wm.astype(np.float32), 7)
wm &= ~(nd.binary_dilation(H < SEA - .5, iterations=2) & seaz[:, None])      # 바다는 tra.setSea 가 그림
wm &= ~SHO                                                       # 강물이 백사장을 덮지 않음
ext = nd.binary_dilation(wm, iterations=2); LV = np.where(ext, s1 / np.maximum(s2, 1e-6), 0) - 1.2; LV = np.minimum(LV, up - 2.2)
rg = nd.binary_dilation(wm, iterations=3) & ~wm; lowb = nd.minimum_filter(np.where(rg, H, 1e4).astype(np.float32), 13); ok_ = lowb < 9e3; w_ = nd.gaussian_filter(ok_.astype(np.float32), 3); lowb = np.where(ok_, nd.gaussian_filter(np.where(ok_, lowb, 0), 3) / np.maximum(w_, 1e-6), 1e4)      # 물가 (24 m 안) 의 가장 낮은 땅보다 수면을 낮게 → 물이 들로 번지지 않음
LV = np.where(ext, np.minimum(LV, np.minimum(lowb, nd.minimum_filter(np.where(rg, H, 1e4).astype(np.float32), 5)) - .3), LV)
# 산속 (해발 250 m 위) 의 강: 자갈밭 사이로 얕은 물이 좌우로 굽이침 — 강폭 안의 자리 (0 물가 ~ 1 가운데) 에 큰 얼룩 잡음을 더해 물길을 정함 · 바닥 = 수면 + 0.8 (자갈밭) ~ - 0.9 m (여울 · 소)
hi_ = wm & (LV > SEA + 250); dep = np.full(H.shape, -1.6, np.float32); rz, rx = np.nonzero(hi_); zs = np.s_[max(rz.min() - 60, 0):rz.max() + 60, max(rx.min() - 60, 0):rx.max() + 60]
e_ = nd.distance_transform_edt(wm[zs]) * CELL; hw_ = nd.gaussian_filter(nd.maximum_filter(e_, 9), 3); n_ = nd.gaussian_filter(np.random.default_rng(17).normal(size=e_.shape), 5).astype(np.float32); n_ /= n_.std(); t_ = np.clip((np.clip(e_ / np.maximum(hw_, 12), 0, 1) + .42 * n_ - .4) / .45, 0, 1); t_ = t_ * t_ * (3 - 2 * t_)
dep[zs] = np.where(hi_[zs], .85 - 1.75 * t_, dep[zs]); np.save(os.path.join(OUT, 'river.npy'), np.where(hi_, dep, 9).astype(np.float32))      # 7_yards 가 자갈 · 바위를 놓음
H = np.where(wm & (H < bed.max() + 1e3), np.minimum(H, np.maximum(LV + dep, 0)), H)
ko_ = np.nonzero((K[:-1] == '') & (K[1:] == '') & (np.hypot(*np.diff(P, axis=0).T) < 15))[0]; u_ = np.linspace(0, 1, 5, endpoint=False); tq = (P[ko_][:, None] + (P[ko_ + 1] - P[ko_])[:, None] * u_[None, :, None]).reshape(-1, 2); tb = (bed[ko_][:, None] + (bed[ko_ + 1] - bed[ko_])[:, None] * u_[None]).ravel(); tr = cKDTree(tq); ii = np.argwhere(ext & band)                 # 선로 둑이 물에 잠기지 않게
if len(ii):
    d, j = tr.query(np.c_[X[ii[:, 1]], ZZ[ii[:, 0]]]); q = d < 26; h_ = tb[j[q]] - np.maximum(d[q] - 8, 0) * .8; H[ii[q, 0], ii[q, 1]] = np.where(d[q] < 9, tb[j[q]], np.maximum(H[ii[q, 0], ii[q, 1]], h_))      # 둑은 39 도로 물속까지 이어짐 → 물가가 선로와 나란함
# ── 구내의 자갈 평지: 두 선로 사이 (26 m 까지) 의 땅을 노반 윗면 (레일 - 0.27) 바로 아래까지 올림. 땅 칸이 8 m 라 사이에 걸린 칸의 네 모서리를 모두 올려야 고름
sd_ = np.array([[q[2], q[4], q[3]] for q in yard if q[1] == 1 and q[0] > 0]); Zf = np.interp(_u, np.arange(len(P)), Z); kf = np.nonzero(nd.maximum_filter1d((K != '').astype(int), 5)[np.round(_u).astype(int)] == 0)[0][::2]
d_, j_ = FT.query(sd_[:, :2]); TKP = np.concatenate([PF[kf], sd_[:, :2]]); TKD = np.r_[np.zeros(len(kf)), sd_[:, 2] - Zf[j_]]; kt = cKDTree(TKP); flat = np.zeros(H.shape, bool)
gd_ = np.argwhere(nd.binary_dilation(np.isin(np.arange(H.size).reshape(H.shape), np.unique(np.ravel_multi_index(at_(sd_[:, :2]), H.shape))), iterations=4)); xy = np.c_[X[gd_[:, 1]], ZZ[gd_[:, 0]]]; fine = np.concatenate([xy + [a, c] for a in (-2, 2) for c in (-2, 2)]); cell_ = np.tile(np.arange(len(xy)), 4); dm_, jm_ = FT.query(fine)
tn_ = np.radians(hdg[np.round(_u[jm_]).astype(int)]); al = np.c_[np.sin(tn_), np.cos(tn_)]; nb = kt.query_ball_point(fine, 22); goal = np.full(H.shape, 1e9)
for n, (p, js) in enumerate(zip(fine, nb)):
    if dm_[n] > 75 or len(js) < 2: continue
    js = np.array(js); v = TKP[js] - p; l_ = v @ al[n]; o_ = v[:, 0] * al[n, 1] - v[:, 1] * al[n, 0]; m = np.abs(l_) < 5.5; L_, R_ = m & (o_ <= .3), m & (o_ >= -.3)
    if not L_.any() or not R_.any(): continue
    a, c = o_[L_].max(), o_[R_].min()
    if a > -.3 and c < .3: a, c = (lambda s0: (min(s0), max(s0)))(o_[m][np.abs(o_[m]) < 8])                # 선로 바로 위: 옆 선로가 8 m 안에 있을 때만
    if not 3 < c - a < 26: continue
    q = TKD[js][m & (o_ > a - .5) & (o_ < c + .5)]
    if np.ptp(q) > .5: continue                                                                      # 높이가 다른 선로 (고가 · 역전 비탈) 사이는 비탈 그대로
    r, c_ = gd_[cell_[n]]; r0, c0 = r - (p[1] < ZZ[r]), c_ - (p[0] < X[c_]); s = np.s_[r0:r0 + 2, c0:c0 + 2]; goal[s] = np.minimum(goal[s], q.min()); flat[s] = True
ii = np.argwhere(flat & ~wm); q = np.c_[X[ii[:, 1]], ZZ[ii[:, 0]]]; d_, j_ = FT.query(q); hm_ = Zf[j_] + goal[ii[:, 0], ii[:, 1]] - .42; o_ = H[ii[:, 0], ii[:, 1]]; H[ii[:, 0], ii[:, 1]] = np.maximum(o_, hm_); print('자갈 평지로 올린 땅 점', len(ii), '올린 높이 중앙 %.2f 최대 %.2f' % (np.median(hm_ - o_), (hm_ - o_).max()))
tk_ = cKDTree(sd_[:, :2]); ii = np.argwhere(nd.binary_dilation(np.isin(np.arange(H.size).reshape(H.shape), np.unique(np.ravel_multi_index(at_(sd_[:, :2]), H.shape))), iterations=2)); q = np.c_[X[ii[:, 1]], ZZ[ii[:, 0]]]; nb = tk_.query_ball_point(q, 11.5); m_ = np.array([sd_[n, 2].min() - .42 if n else 1e9 for n in nb]); o_ = H[ii[:, 0], ii[:, 1]]; H[ii[:, 0], ii[:, 1]] = np.minimum(o_, m_); print('측선 침목을 덮던 땅 점', int((o_ > m_ + .02).sum()), '깎은 깊이 최대 %.2f' % np.maximum(o_ - m_, 0).max())
# ── 길을 따라 땅을 고름: 땅 자료의 울퉁불퉁함을 그대로 타면 큰길이 계단처럼 꺾임 → 등급마다 정한 기울기 안에서 깎고 돋움 (건널목 = 레일 높이 · 철교 밑 = 레일 5.1 m 아래 · 큰길 먼저, 작은 길은 만나는 곳에서 큰길 높이로)
_g = {'motorway': .05, 'trunk': .07, 'primary': .07, 'secondary': .09, 'tertiary': .1, 'residential': .14, 'unclassified': .14}; _o = ['trunk', 'primary', 'secondary', 'tertiary', 'unclassified', 'residential']; ln_ = collections.defaultdict(list)
for f in feats('p_road.geojson'):
    a = f['properties']; g = f['geometry']; c0 = a.get('cls') or 'service'
    if c0 == 'motorway' or any(w in (a.get('flag') or '') for w in ('bridge', 'tunnel')): continue
    ln_[c0 if c0 in _o else 'service'] += [shapely.LineString(warp(xz(c)).round(1)) for c in (g['coordinates'] if g['type'].startswith('Multi') else [g['coordinates']]) if len(c) > 1]
have = {}; RQ, RY, RWd = [], [], []; tp_ = cKDTree(P); key = lambda p: (int(p[0] // 2), int(p[1] // 2)); hb = lambda q: nd.map_coordinates(H, [(q[:, 1] - GZ0) / CELL, (q[:, 0] - GX0) / CELL], order=1, mode='nearest')
def lip(h, g): f = lambda v: np.maximum.accumulate(v + g * np.arange(len(v))) - g * np.arange(len(v)); up = np.maximum(f(h), f(h[::-1])[::-1]); lo = -np.maximum(f(-h), f(-h[::-1])[::-1]); return (up + lo) / 2
for c0 in _o + ['service']:
    for l in shapely.get_parts(shapely.ops.linemerge(shapely.union_all(ln_[c0]) if ln_[c0] else shapely.MultiLineString())):
        q = np.array(l.coords); d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]
        if d[-1] < 4: continue
        t = np.linspace(0, d[-1], max(3, int(d[-1] / 2) + 1)); q = np.stack([np.interp(t, d, q[:, j]) for j in (0, 1)], 1); dr = tp_.query(q)[0]
        if dr.min() > 620: continue
        st = t[1]; g = _g.get(c0, .18) * st; r, c = at_(q); y = np.maximum(nd.gaussian_filter1d(hb(q), 4, mode='nearest'), np.where(ext[r, c], LV[r, c] + 1.4, 0)); y = nd.gaussian_filter1d(lip(y, g), 4, mode='nearest'); n = np.arange(len(q)); hard = []
        for e in (0, len(q) - 1):
            k = key(q[e]); w = [have[(k[0] + a, k[1] + b)] for a in (-1, 0, 1) for b in (-1, 0, 1) if (k[0] + a, k[1] + b) in have]
            if w: hard.append((e, float(np.mean(w)), 0))
        dd, j = FT.query(q)
        for k in np.nonzero((dd < 1.6) & (dd <= nd.minimum_filter1d(dd, 9)))[0]:
            i = int(np.clip(round(_u[j[k]]), 0, len(P) - 1)); cap = (K[max(i - 1, 0):i + 2] == 'B').any()
            if K[i] != 'T': hard.append((k, float(np.interp(_u[j[k]], np.arange(len(P)), Z)) - (5.2 if cap else .15), 1 if cap else 0))
        for k, v, cap in hard: a = np.maximum(np.abs(n - k) - (5 if cap or k not in (0, len(q) - 1) else 0), 0) * g; y = np.minimum(y, v + a) if cap else np.clip(y, v - a, v + a)
        h_ = hb(q); y = np.clip(y, h_ - 7, h_ + 5)      # 산비탈을 터무니없이 깎거나 돋우지 않음
        for a, b in zip(q[::1], y): have.setdefault(key(a), b)
        m = dr < 640; RQ.append(q[m]); RY.append(y[m]); RWd.append(np.full(m.sum(), {'trunk': 10, 'primary': 10, 'secondary': 8, 'tertiary': 7, 'service': 3.6}.get(c0, 5) / 2))
RQ, RY, RWd = np.concatenate(RQ), np.concatenate(RY), np.concatenate(RWd); rm = np.zeros(H.shape, bool); rm[at_(RQ)] = True; ii = np.argwhere(nd.binary_dilation(rm, iterations=4) & ~wm); q = np.c_[X[ii[:, 1]], ZZ[ii[:, 0]]]; rt_ = cKDTree(RQ); d_, j_ = rt_.query(q, k=6); w_ = 1 / (d_ - d_[:, :1] + 2.) ** 2; yr = (RY[j_] * w_).sum(1) / w_.sum(1); e_ = np.maximum(d_[:, 0] - RWd[j_[:, 0]] - 5.7, 0)
h0 = H[ii[:, 0], ii[:, 1]]; nw = np.clip(h0, yr - e_ * .65, yr + e_ * .75); ok = (cKDTree(tq).query(q)[0] > 9.5) & (tk_.query(q)[0] > 8) & ~ext[ii[:, 0], ii[:, 1]]; nw = np.where(ok, nw, h0); H[ii[:, 0], ii[:, 1]] = nw; RM = np.zeros(H.shape, bool); RM[ii[:, 0], ii[:, 1]] = np.abs(nw - h0) > .4; print('길을 따라 고른 칸 %d · 깎음 최대 %.1f · 돋움 최대 %.1f · 0.5 m 넘게 바뀐 칸 %d' % (ok.sum(), (h0 - nw).max(), (nw - h0).max(), (np.abs(nw - h0) > .5).sum()))
del RQ, RY, RWd, have, ln_, rm, rt_, d_, j_, w_, yr, e_, h0, nw, ok, ii, q
# ── 철교 밑으로 지나는 길: 레일에서 5.1 m 아래로 길 폭만큼 땅을 팜 (길을 따라 8 % 로 올라옴)
nk = cKDTree(tq); cut_ = 0
for x, need, h_, q, k in crs:                             # 교차 자리마다 (한 길이 여러 번 지나도, 농로도) · 강 수면 0.4 m 위까지만
    i = int(np.clip(round(x), 0, len(P) - 1))
    if not (K[max(i - 1, 0):i + 2] == 'B').any() or (K[min(int(x), len(P) - 1)] != 'B' and h_ > -1.5): continue
    for a in range(max(k - 90, 0), min(k + 91, len(q)), 2):
        lim = Z[i] - 5.1 + .08 * max(abs(a - k) - 14, 0); c0, r0 = int((q[a, 0] - GX0) / CELL), int((q[a, 1] - GZ0) / CELL)
        for r in range(r0 - 1, r0 + 3):
            for c_ in range(c0 - 1, c0 + 3):
                xy = np.array([c_ * CELL + GX0, r * CELL + GZ0]); e = np.hypot(*(xy - q[a])); l_ = max(lim + max(e - 6, 0) * .5, LV[r, c_] + .4 if ext[r, c_] else -99)
                if e < 11 and H[r, c_] > l_ and nk.query(xy)[0] > 4.5: H[r, c_] = l_; cut_ += 1
print('철교 밑 길을 판 칸', cut_)
g_ = len(P) - 6; t_ = P[g_ + 2] - P[g_ - 2]; t_ /= np.hypot(*t_); XX_, ZZ_ = np.meshgrid(X, ZZ[:int((P[g_][1] + 260 - GZ0) / CELL)]); e_ = (XX_ - P[g_][0]) * t_[0] + (ZZ_ - P[g_][1]) * t_[1]; o_ = -(XX_ - P[g_][0]) * t_[1] + (ZZ_ - P[g_][1]) * t_[0]      # 강릉역 앞마당: 평평하게 · 둘레 40 m 는 완만하게 이음
w_ = np.clip(1 - np.hypot(np.maximum(np.abs(e_) - 48, 0), np.maximum(o_ - 88, 0)) / 40, 0, 1) * np.clip((o_ - 15) / 5, 0, 1); w_ = w_ * w_ * (3 - 2 * w_); n_ = len(XX_); print('강릉역 앞마당을 고름 %.1f m 까지' % np.abs((H[:n_] - Z[g_] + .6)[w_ > .5]).max()); H[:n_] = H[:n_] * (1 - w_) + (Z[g_] - .6) * w_; del XX_, ZZ_, e_, o_, w_
# ── 마무리: 고른 길과 선로 사이의 비탈은 이웃과 섞어 톱니를 없애고, 선로가 지나는 칸의 네 모서리는 레일보다 낮게 (땅이 침목 위로 솟지 않게)
ii = np.argwhere(nd.binary_dilation(RM, iterations=2)); q = np.c_[X[ii[:, 1]], ZZ[ii[:, 0]]]; d_, j_ = cKDTree(P).query(q, distance_upper_bound=55); kb_ = np.r_[nd.binary_dilation(K == 'B', iterations=5), False]; ii = ii[(d_ < 55) & (d_ > 5) & ~kb_[j_]]; del RM
for _ in range(3):
    a, b_ = ii[:, 0], ii[:, 1]; H[a, b_] = H[a, b_] * .34 + (H[a - 1, b_] + H[a + 1, b_] + H[a, b_ - 1] + H[a, b_ + 1]) * .165
C_ = main_curve(P); f_ = np.arange(len(C_)) * (len(P) - 1) / (len(C_) - 1); bore = K == 'T'                                   # 갱문 바로 앞까지 누름 (굴 안쪽은 track.jbl 이 파냄)
on = (K[np.clip(np.round(f_).astype(int), 0, len(P) - 1)] == '') & ~bore[np.clip(np.round(f_).astype(int), 0, len(P) - 1)]
t_ = np.gradient(C_, axis=0); t_ /= np.hypot(*t_.T)[:, None]; n_ = np.c_[t_[:, 1], -t_[:, 0]]; z_ = np.interp(f_, np.arange(len(P)), Z)
f_y = os.path.join(PRJ, 'data', 'yards.json')                   # 측선은 7 단계에서 조금 옮겨지므로, 지난번에 놓은 마지막 자리도 함께 (처음 구울 때는 없음 → 한 번 더 구우면 맞음)
if os.path.exists(f_y): y_ = np.array(json.load(open(f_y)), float).reshape(-1, 10); y_ = y_[y_[:, 1] == json.load(open(os.path.join(PRJ, 'data', 'yardkind.json'))).index('siding') + 1]; a_ = np.radians(y_[:, 5]); sd_ = np.concatenate([sd_] + [np.c_[y_[:, 2] + np.sin(a_) * f, y_[:, 4] + np.cos(a_) * f, y_[:, 3]] for f in (-3.6, 0, 3.6)])
sb = ~bore[cKDTree(P).query(sd_[:, :2])[1]]; pts = [np.c_[(C_ + n_ * x)[on], z_[on]] for x in (-2.2, -1.1, 0, 1.1, 2.2)] + [np.c_[sd_[sb, 0] + dx, sd_[sb, 1] + dz, sd_[sb, 2]] for dx in (-1.6, 0, 1.6) for dz in (-1.6, 0, 1.6)]
pts = np.concatenate(pts); h0 = H.copy()
for _ in range(4):                                        # 땅 면이 실제로 노반 윗면보다 높은 자리의 칸만
    x_, y_ = (pts[:, 0] - GX0) / CELL, (pts[:, 1] - GZ0) / CELL; c_, r_ = x_.astype(int), y_.astype(int); u, v = x_ - c_, y_ - r_; A_, B_, C1, D_ = H[r_, c_], H[r_, c_ + 1], H[r_ + 1, c_], H[r_ + 1, c_ + 1]
    b_ = np.where(u + v <= 1, A_ + u * (B_ - A_) + v * (C1 - A_), D_ + (1 - u) * (C1 - D_) + (1 - v) * (B_ - D_)) > pts[:, 2] - .3
    for a, e_, w_ in ((0, 0, (1 - u) * (1 - v)), (0, 1, u * (1 - v)), (1, 0, (1 - u) * v), (1, 1, u * v)): m_ = b_ & (w_ > .02); np.minimum.at(H, (r_[m_] + a, c_[m_] + e_), (pts[m_, 2] - .45).astype(H.dtype))
print('선로 위로 솟은 땅 점을 누름', int((h0 > H + .02).sum()), '최대 %.2f' % (h0 - H).max()); del h0, pts
H = np.clip(H, 0, HMAX - 1); 
wnear = np.zeros(H.shape, bool)                                         # 물은 선로에서 700 m 까지만
for i in range(0, len(P), 10):
    c, r = int((P[i, 0] - GX0) / CELL), int((P[i, 1] - GZ0) / CELL); wnear[max(r - 88, 0):r + 89, max(c - 88, 0):c + 89] = True
LVx = np.where(ext, LV, 0); q = nd.grey_dilation(np.where(ext, LV, -1e3), 5); LVx = np.where(ext, LV, np.maximum(q, 0)).astype(np.float32)   # 칸 모서리가 물 밖이면 이웃 수면
np.save(os.path.join(OUT, 'level.npy'), np.where(wm, LV, -99).astype(np.float32))      # 수면 (7_yards 의 다리 높이)
# ── 타일 (선로가 지나는 곳 = 8 m · 먼 곳 = 16 m) ──
def png16(a):
    a = a.astype('>u2'); h, w = a.shape; b = a.view(np.uint8).reshape(h, -1).astype(np.int16); up_ = np.r_[np.zeros((1, b.shape[1]), np.int16), b[:-1]]; lf = np.c_[np.zeros((h, 2), np.int16), b[:, :-2]]; ul = np.r_[np.zeros((1, b.shape[1]), np.int16), lf[:-1]]
    p = lf + up_ - ul; pa, pb, pc = abs(p - lf), abs(p - up_), abs(p - ul); pr = np.where((pa <= pb) & (pa <= pc), lf, np.where(pb <= pc, up_, ul)); raw = np.c_[np.full((h, 1), 4, np.uint8), ((b - pr) & 255).astype(np.uint8)].tobytes()
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d)); return b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 16, 0, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b'')
for q in glob.glob(os.path.join(PRJ, 'terrain', 'w_*.png')) + glob.glob(os.path.join(PRJ, 'models', 'water', '*.glb')): os.remove(q)
os.makedirs(os.path.join(PRJ, 'models', 'water'), exist_ok=True); os.makedirs(os.path.join(PRJ, 'data'), exist_ok=True)
# 물이 실제로 보이는 칸 (수면이 땅보다 높음) → 나무를 심지 않을 자리
wet = nd.maximum_filter(ext & wnear, 3) & (LVx > H - .15); LF = np.zeros((len(P), 2), int); ci = lambda q: (np.clip(((q[..., 1] - GZ0) / CELL).round().astype(int), 0, H.shape[0] - 1), np.clip(((q[..., 0] - GX0) / CELL).round().astype(int), 0, H.shape[1] - 1))
for k in 'ABC':
    a = {'A': 0, 'B': NA, 'C': NA + NB}[k]; e = {'A': NA, 'B': NA + NB, 'C': len(P)}[k]; t = np.gradient(P[a:e], axis=0); t /= np.hypot(*t.T)[:, None]; nl = np.c_[t[:, 1], -t[:, 0]]
    for j, sg in enumerate((1, -1)):                    # 선로에서 옆으로 물까지의 거리 (m · 99 = 없음) — 앞뒤 10 m 도 봄
        o = np.arange(8, 99, 4); w = wet[ci(P[a:e, None] + nl[:, None] * sg * o[None, :, None])]; w = nd.maximum_filter1d(w.astype(np.uint8), 5, axis=0) > 0; LF[a:e, j] = np.where(w.any(1), o[w.argmax(1)], 99)
def pair(j): return [v for q in rle_(LF[:, j]) for v in q]
def rle_(v): return [(i, int(x)) for i, x in enumerate(v) if not i or x != v[i - 1]]
gy, gx = np.gradient(H, CELL); st = nd.maximum_filter(np.hypot(gx, gy) > .14, 3); r, c = np.nonzero((wet & st)[::3, ::3]); q = np.c_[c * 3 * CELL + GX0, r * 3 * CELL + GZ0]; dw, iw = cKDTree(P).query(q); o = np.argsort(iw); o = o[dw[o] < 320]      # 비탈진 강둑의 물 (먼 숲이 걸리는 곳)
[json.dump(v, open(os.path.join(PRJ, 'data', n), 'w'), separators=(',', ':')) for n, v in (('wet_l.json', pair(0)), ('wet_r.json', pair(1)), ('wet_c.json', [int(v) for i in o for v in (iw[i], q[i, 0], q[i, 1])]))]; print('물가 칸', len(o), 'CELL', CELL, '물가 노선 점', (LF < 99).any(1).sum())
# 바다가 보이는 자리: 동쪽 700 m 안이 바다이고 사이의 땅이 눈 (레일 위 2.8 m) 보다 낮음 → 1 왼쪽 · -1 오른쪽 (나아가는 쪽 기준)
SV = np.zeros(len(P), int)
for i in range(NA + NB, len(P)):
    if K[i] == 'T': continue
    o = np.arange(8, 700, 8); a = min(max(i, NA + NB + 1), len(P) - 2); t = P[a + 1] - P[a - 1]; t = t / np.hypot(*t); nl = np.array([t[1], -t[0]])
    for sg in (1, -1):
        h = H[ci(P[i] + nl * sg * o[:, None])]; w = np.nonzero(h < SEA - .3)[0]
        if len(w) and (w[0] == 0 or h[:w[0]].max() < Z[i] + 1.2): SV[i] = sg
SV = np.where(nd.uniform_filter1d((SV != 0).astype(float), 15) > .4, np.sign(nd.uniform_filter1d(SV.astype(float), 15)), 0).astype(int); print('바다가 보이는 길 %.1f km' % ((SV != 0).sum() / 100))
json.dump([v for q in rle_(SV) for v in q], open(os.path.join(PRJ, 'data', 'seaview.json'), 'w'), separators=(',', ':'))
# 모래사장: 바다에서 90 m 안 · 해발 4 m 아래 · 완만한 물가 → tra.paint 로 칠할 자리 (24 m 마다)
sea_ = (H < SEA - .5) & seaz[:, None] & (nd.distance_transform_edt(~((H < SEA - 4) & seaz[:, None])) < 25); gy, gx = np.gradient(H, CELL); be = (nd.distance_transform_edt(~sea_) * CELL < 90) & (H > SEA - 5.5) & (H < SEA + 4) & (np.hypot(gx, gy) < .2) & seaz[:, None]; r, c = np.nonzero(be[::3, ::3]); q = np.c_[c * 3 * CELL + GX0, r * 3 * CELL + GZ0]; dw, iw = cKDTree(P).query(q); o = np.argsort(iw); o = o[(dw[o] < 700) & (dw[o] > 14)]
json.dump([int(v) for i in o for v in (iw[i], q[i, 0], q[i, 1])], open(os.path.join(PRJ, 'data', 'sand.json'), 'w'), separators=(',', ':')); print('모래 칠할 자리', len(o))
# 물빛: 깊이 (산속 = 물길 자료 · 아래쪽 강 = 물가에서 멀수록 깊음 + 얼룩) 를 열한 단계로 잘라 얕은 곳은 자갈이 비친 황록, 깊은 곳은 짙은 녹 · 잔물결은 요철 그림 (한 장 32 m · 뒤집어 이어 붙임)
WCOL = ['#8b8566', '#858262', '#7f7f5d', '#787c59', '#707855', '#687454', '#617052', '#5b6a4e', '#55654a', '#506046', '#4b5b43']; WLEV = [.12, .28, .45, .63, .82, 1.02, 1.24, 1.48, 1.75, 2.05]; WN = os.path.join(PRJ, 'images', 'pbr', 'water_n.jpg'); WR = os.path.join(PRJ, 'images', 'pbr', 'water_r.png')
wn_ = nd.gaussian_filter(np.random.default_rng(29).normal(size=H.shape).astype(np.float32), 3); wn_ /= wn_.std(); WD = np.where(hi_, -dep * 1.9 + .1, np.minimum(nd.distance_transform_edt(wm) * CELL * .055, 2.3) + .3 * wn_).astype(np.float32); WD = np.where(wm, WD, 0); WD = nd.gaussian_filter(WD, .8)
def cut(p, lo, hi):                                     # 삼각형 p (x y z u v 깊이) 에서 깊이 lo ~ hi 인 부분
    for s_, l_ in ((1, lo), (-1, -hi)):
        o = []
        for a, b in zip(p, p[1:] + p[:1]):
            da, db = a[5] * s_ - l_, b[5] * s_ - l_
            if da >= 0: o.append(a)
            if (da >= 0) != (db >= 0): o.append(a + (b - a) * (da / (da - db)))
        p = o
        if len(p) < 3: return []
    return p
N = TILE // CELL; tot = 0; top = 0; tiles = []; water = []; Q = np.round(H / HMAX * 65535 / 4) * 4       # 8.5 cm 단위 (파일이 작아짐)
for f in feats('p_tiles.geojson'):
    c = np.array(f['geometry']['coordinates'][0]); ix, iz = int(round((c[:, 0].min() - E0) / TILE)), int(round((N0 - c[:, 1].max()) / TILE)); c0, r0 = int((ix * TILE - GX0) // CELL), int((iz * TILE - GZ0) // CELL); s = np.s_[r0:r0 + N + 1, c0:c0 + N + 1]
    a = Q[s]; a = a if band[s].any() or wm[s].mean() > .02 else a[::2, ::2]; top = max(top, a.max()); b = png16(a); tot += len(b); open(os.path.join(PRJ, 'terrain', f'w_{ix}_{iz}.png'), 'wb').write(b); tiles.append((ix, iz))
    # 강물: 물 칸 + 둘레 두 칸 (땅 속으로 들어가 물가선이 저절로 생김)
    e = (ext & wnear)[s]; rr, cc = np.nonzero(nd.maximum_filter(e, 2, origin=-1)[:-1, :-1])                    # 8 m 칸
    if len(rr) > 3:
        y = LVx[s].round(1); d_ = np.clip(WD[s], 0, 3); w_ = lambda k: 1 - np.abs(k % 8 / 4. - 1); v = lambda i, j: np.stack([(cc + i) * CELL, y[rr + j, cc + i], (rr + j) * CELL, w_(cc + i), w_(rr + j), d_[rr + j, cc + i]], 1).astype(float); M = Mesh(); [M.mat_('w%d' % k, c_, 0, .1, nrm=WN, rtex=WR, ns=.5) for k, c_ in enumerate(WCOL)]
        TR = np.stack([v(0, 0), v(0, 1), v(1, 1), v(0, 0), v(1, 1), v(1, 0)], 1).reshape(-1, 3, 6); bk = np.digitize(TR[:, :, 5], WLEV); sm = bk.min(1) == bk.max(1); BU = collections.defaultdict(list)
        for k in range(11): BU[k] += list(TR[sm & (bk[:, 0] == k)])
        for t_, a_, b_ in zip(TR[~sm], bk[~sm].min(1), bk[~sm].max(1)):
            for k in range(a_, b_ + 1): p_ = cut(list(t_), -9 if k == 0 else WLEV[k - 1], 99 if k == 10 else WLEV[k]); BU[k] += [np.array([p_[0], p_[n_], p_[n_ + 1]]) for n_ in range(1, len(p_) - 1)]
        for k, t_ in BU.items():
            if t_: t_ = np.array(t_).reshape(-1, 6); M.tri('w%d' % k, t_[:, :3], np.tile([0, 1, 0], (len(t_), 1)), t_[:, 3:5])
        M.save(os.path.join(PRJ, 'models', 'water', f'wa_{ix}_{iz}.glb')); water += [ix, iz]
print('타일', len(tiles), '가장 높은 곳 %.0f' % (top / 65535 * HMAX), '%.1f MB' % (tot / 1e6), '강', len(water) // 2, '%.1f MB' % (sum(os.path.getsize(q) for q in glob.glob(os.path.join(PRJ, 'models', 'water', '*.glb'))) / 1e6))
# ── 노선 ──
dump = lambda n, o: json.dump(o, open(os.path.join(PRJ, 'data', n), 'w'), ensure_ascii=False, separators=(',', ':'))
dump('route.json', [round(float(v), 2) for q in np.c_[P[:, 0], Z, P[:, 1]] for v in q])
def rle(v):
    o = []
    for i, x in enumerate(v):
        if not o or x != o[-1]: o += [i, int(x)]
    return o
code = np.array([{'': 0, 'B': 1, 'T': 2}[k] for k in K])                 # 0 땅 · 1 다리 · 2 굴
hd = np.concatenate([np.unwrap(np.arctan2(*np.gradient(R[k][0], axis=0).T)) for k in 'ABC']); cv = np.abs(nd.gaussian_filter1d(np.gradient(hd), 3)) / STEP; cv[[0, NA - 1, NA, NA + NB - 1, NA + NB, -1]] = 0
v = np.minimum(3.9 * np.sqrt(1 / np.maximum(cv, 1e-5)), 90); v[NA - 1270:NA] = np.minimum(v[NA - 1270:NA], 45); v[NA - 90:NA + NB] = 25; v[NA + NB:NA + NB + 330] = np.minimum(v[NA + NB:NA + NB + 330], 40); v = nd.minimum_filter1d(np.maximum(v, 25), 9)
dump('kinds.json', rle(code)); dump('dup.json', rle(DUP)); dump('speed.json', rle(np.floor(v / 5) * 5)); dump('water.json', water); dump('legs.json', [0, NA, NA + NB, NA + NB + NC])
# ── 역 (이름 · 구간 · km · 정차 초 · 0 = 통과) — 없어진 역은 교행선 (측선) 자리와 옛 역 순서로 ──
json.dump({'yard': [[float(v) for v in q] for q in yard], 'base': [[int(a), int(b), int(c), d] for a, b, c, d in base_], 'hdg': [float(v) for v in hdg], 'branch': BRN.round(4).tolist(), 'mouth': MO}, open(os.path.join(OUT, 'yard.json'), 'w')); print('역 마당 조각', len(yard))
dump('stations.json', [x for n, l, k, w in ST for x in (n, OFF[l] + int(k * 100), w)])
# ── 집: 가까운 노선 점 순서로 (번호 x y z 방위 가로 깊이 높이 종류) ──
o = []; rng = np.random.default_rng(7); tP = cKDTree(P); stx = np.array([P[OFF[l] + int(k * 100)] for _, l, k, _ in ST]); tS = cKDTree(stx); seen = []
rl = cKDTree(np.concatenate([xz(shapely.get_coordinates(shapely.segmentize(shapely.geometry.shape(f['geometry']), 6))) for f in feats('p_rail.geojson')]))
for f in feats('p_bld.geojson'):
    g = f['geometry']; c = xz((g['coordinates'][0][0] if g['type'] == 'MultiPolygon' else g['coordinates'][0])[:4]); u, w = c[1] - c[0], c[2] - c[1]; a, b = np.hypot(*u), np.hypot(*w)
    if a < b: u, w, a, b = w, u, b, a
    m = c.mean(0)
    if a * b < 28 or b < 3 or a > 120: continue
    d, i = tP.query(m); half = b / 2 + 3
    if rl.query(m)[0] < max(half + 2, 7) + a * .25 or tP.query(m)[0] < half + 9 or tS.query(m)[0] < 45: continue      # 선로 · 역 마당에 걸친 집은 뺌
    cs = np.r_[c, [m]]; r = ((cs[:, 1] - GZ0) / CELL).astype(int); q = ((cs[:, 0] - GX0) / CELL).astype(int); y = H[r, q].min()
    if wm[r, q].any(): continue
    h = f['properties'].get('h') or 0; A_ = a * b
    kd = 5 if h > 14 or (A_ > 500 and a / b > 3.2 and h > 9) else 4 if A_ > 420 else 3 if A_ > 170 or (A_ > 90 and rng.random() < .3) else 1 + int(rng.random() < .42)
    h = max(h, {1: 3.4, 2: 3.6, 3: 6.4, 4: 6.5, 5: 24}[kd]); o.append([int(i), round(m[0], 1), round(float(y) - .3, 1), round(m[1], 1), round(float(np.degrees(np.arctan2(-u[1], u[0]))) % 180, 1), round(a, 1), round(b, 1), round(h * rng.uniform(.92, 1.1), 1), kd])
o.sort(); json.dump([x for q in o for x in q], open(os.path.join(OUT, 'houses_raw.json'), 'w')); import collections; print('집', len(o), collections.Counter(q[8] for q in o))
print('굴', len(runs('T')), '%.1f km' % ((K == 'T').sum() / 100), '다리', len(runs('B')), '점', len(P))
np.savez(os.path.join(OUT, 'baked.npz'), P=P, Z=Z, K=code, H=H.astype(np.float32), NA=NA, NB=NB)
