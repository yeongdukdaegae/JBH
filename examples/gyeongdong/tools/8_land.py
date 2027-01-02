#!/usr/bin/env python3
"""8 단계 — 지상 구간 (송동 남쪽 ~ 공도) 의 땅 · 길 · 건물 · 논 · 물 · 숲   (python3 -W ignore tools/8_land.py)
terrain/w_x_z.png (1024 m · 8 m 칸 · 16 비트) · models/gd/g_x_z.glb (512 m 칸: 길 · 건물 · 논 · 물) · models/gt_번호.glb (갱문) · data/land.json clear.json wood.json paint.json caves.json"""
from layout import *; from surface import kinds; from glb import Mesh, both, one as fuse; import shapely, shapely.geometry as sg, shapely.ops as so, scipy.ndimage as nd, concurrent.futures as cf, glob; from shapely.strtree import STRtree; from scipy.spatial import cKDTree; from PIL import Image, ImageDraw
K, Q, G0 = kinds(); W = half(); xz = r2.xz; CELL, TILE, HM = 8, 1024, 1400.; I = '../../images/'; rng = np.random.default_rng(5)
A0 = G0 - 150; LP = P[A0:NM]; TX0, TZ0 = np.floor((LP.min(0) - 2000) / TILE).astype(int); TX1, TZ1 = np.ceil((LP.max(0) + 2000) / TILE).astype(int); X0, Z0 = TX0 * TILE, TZ0 * TILE; nx, nz = (TX1 - TX0) * TILE // CELL + 1, (TZ1 - TZ0) * TILE // CELL + 1
gx, gz = np.meshgrid(X0 + np.arange(nx) * CELL, Z0 + np.arange(nz) * CELL); GP = np.stack([gx, gz], -1).astype(float)
geo = lambda g: [np.array([xz(*c[:2]) for c in r]) for r in (g['coordinates'] if g['type'] == 'Polygon' else [g['coordinates']] if g['type'] == 'LineString' else [q for h in g['coordinates'] for q in (h if g['type'] == 'MultiPolygon' else [h])])]
def J(n):                                              # 섞인 도형 (GeometryCollection) 은 면 · 선으로 나눔
    o = []
    for r in json.load(open(f'{B}{n}.json')): o += [r] if 'coordinates' in r['g'] and r['g']['type'] != 'MultiPolygon' else [{**r, 'g': dict(type='Polygon', coordinates=c)} for c in r['g']['coordinates']] if r['g']['type'] == 'MultiPolygon' else [{**r, 'g': g} for g in r['g'].get('geometries', []) if g['type'] == 'Polygon']
    return o
cr = lambda t: (t[1][0] - t[0][0]) * (t[2][1] - t[0][1]) - (t[1][1] - t[0][1]) * (t[2][0] - t[0][0])
def raster(ps, v, im): d = ImageDraw.Draw(im); [d.polygon([((x - X0) / CELL, (z - Z0) / CELL) for x, z in p], fill=v) for p in ps]
H0 = r2.dem(GP.reshape(-1, 2), 1.2).reshape(nz, nx) + SEA; HB = nd.gaussian_filter(H0, 2.2)
cov = Image.new('L', (nx, nz), 0); CV = {'forest': 1, 'shrub': 2, 'crop': 3, 'urban': 4, 'barren': 5, 'wetland': 6, 'grass': 2}
for r in sorted(J('cover'), key=lambda r: r['c'] == 'forest'): raster([geo(r['g'])[0]], CV.get(r['c'], 0), cov)
cov = np.array(cov); flat = nd.gaussian_filter((cov == 3).astype(float), 2); H1 = H0 * (1 - flat) + nd.gaussian_filter(H0, 5) * flat       # 논밭은 평평하게
RT_ = cKDTree(P[:NM]); dr, ir = RT_.query(GP.reshape(-1, 2)); dr, ir = dr.reshape(nz, nx), ir.reshape(nz, nx)
def rail_cut(h):                                       # 노반을 깎고 쌓음 · 고가 밑은 낮춤 · 굴 위는 덮음
    k = K[ir]; w = W[ir] + 5.; bed = H[ir] - 1.15; e = dr - w; a = h.copy(); s = (k == 0) & (dr < 160) & (ir > A0); a = np.where(s, np.clip(h, bed - np.maximum(e, 0) * .55, bed + np.maximum(e, 0) * .75), a)
    ng = np.zeros(NM + 1, bool); [ng.__setitem__(np.s_[max(i - 4, 0):i + 5], True) for i in range(G0 - 3, NM - 5) if (K[i] >= 2) != (K[i - 1] >= 2)]; a = np.where(ng[ir] & (dr < W[ir] + 14) & (k == 0), np.minimum(a, bed - .3), a)      # 갱문 앞 옹벽 사이는 바닥까지
    v = (k == 1) & (dr < 60); a = np.where(v, np.minimum(a, H[ir] - 6.6 + np.maximum(e - 6, 0) * .5), a); t = (k >= 2) & (dr < W[ir] + 11.5) & (ir > G0 - 700); return np.where(t, np.minimum(a, bed - .4), a)      # 굴 자리는 끝까지 비움 (땅이 굴을 막지 않음 · 위는 갱문 모델의 풀 덮개가 가림)
H2 = rail_cut(H1)
def hm(h, p):
    p = np.asarray(p, float)
    if p.ndim == 1: return float(hm(h, p[None])[0])
    return nd.map_coordinates(h, [(p[..., 1] - Z0) / CELL, (p[..., 0] - X0) / CELL], order=1, mode='nearest')
TZ_ = (K[ir] >= 2) & (dr < W[ir] + 11.5) & (ir > G0 - 700); HT = np.where(TZ_, np.maximum(H1 + .1, H[ir] + 10.35), H2)      # 굴 위는 파낸 땅이 아니라 덮개의 높이로 셈
HR = np.where(TZ_, np.maximum(nd.gaussian_filter(HT, 2.6), H[ir] + 10.5), nd.gaussian_filter(HT, 2.6))                       # 길의 높이 바탕 (자리마다 하나 → 이어진 길끼리 어긋나지 않음)
# ── 물 ──
WTR = {'river': 26, 'stream': 7, 'drain': 3.5, 'ditch': 2.5}; water = []; wm = np.zeros((nz, nx), bool)
for r in J('water'):
    if r['g']['type'] not in ('LineString', 'Polygon'): continue
    q = geo(r['g'])
    if r['g']['type'] == 'LineString':
        if r['c'] in WTR and len(q[0]) > 1: l = sg.LineString(q[0]); water.append((l, WTR[r['c']]))
    elif r['g']['type'] == 'Polygon' and r['c'] != 'swimming_pool': water.append((sg.Polygon(q[0]).buffer(0), 0))
for g, w in water:
    c = g if w == 0 else g.buffer(w / 2); im = Image.new('1', (nx, nz)); [raster([np.array(p.exterior.coords)], 1, im) for p in shapely.get_parts(c) if p.geom_type == 'Polygon']; m = np.array(im)
    if w == 0: lv = np.percentile(hm(H2, np.array(c.exterior.coords) if c.geom_type == 'Polygon' else np.array(c.geoms[0].exterior.coords)), 15) if m.any() else 0; H2 = np.where(m, np.minimum(H2, lv - 1.6), H2); wm |= m
H2 = np.where((dr < 40) & (ir > A0) & (K[ir] == 0), rail_cut(H1), H2)
# ── 길 ──
RW = {'motorway': 14.5, 'trunk': 11.5, 'primary': 12, 'secondary': 11, 'tertiary': 8.5, 'unclassified': 6.5, 'residential': 6, 'living_street': 5, 'service': 4.5, 'track': 3.2}; RD = []; MID = sg.LineString(P[G0:NM])
raw = [r for r in J('road') if r['t'] == 'road' and r['c'] in RW and not r['u']]
def near_line(q, d): return RT_.query(q)[0].min() < d
# 공도 북쪽 (g 6985 ~ 7115): 고속도로가 노선과 거의 나란히 가며 지상에서 선로 위를 비스듬히 덮음 → 굴 위에서 미리 동쪽으로 넘어가게 옆으로 옮김 (길 전체를 고르게 밀어 이어진 길도 함께 감)
SH_G = np.arange(6960, 7131); SH = nd.gaussian_filter1d(np.interp(SH_G, [6985, 7034, 7043, 7050, 7060, 7070, 7080, 7092, 7112], [0, 50, 50, 48, 36, 23, 13, 6, 0]), 3.5)
def nudge(q):
    d, j = RT_.query(q); m = (j > 6965) & (j < 7125) & (d < 230)
    if not m.any(): return q
    l = sg.LineString(q); n = max(1, int(np.ceil(l.length / 8))); q = np.array([l.interpolate(t, True).coords[0] for t in np.linspace(0, 1, n + 1)]); d, j = RT_.query(q); t = P[np.minimum(j + 1, NM - 1)] - P[j - 1]; t /= np.linalg.norm(t, axis=1, keepdims=True); nn = np.stack([-t[:, 1], t[:, 0]], 1); v = q - P[j]; s = (v * nn).sum(1)
    a = np.interp(j + (v * t).sum(1) / 10, SH_G, SH) * np.clip((190 - np.abs(s)) / 125, 0, 1) * (d < 230); e = s + a; k = (j >= 7034) & (j <= 7112) & (np.abs(e) < 15.5) & (s > -60); e = np.where(k, 15.5, e); return q + nn * (e - s)[:, None]
cross = []
for r in raw:
    q = geo(r['g'])[0]; q = nudge(q[np.r_[True, np.hypot(*np.diff(q, axis=0).T) > .3]])
    if len(q) < 2 or not near_line(q, 1700): continue
    l = sg.LineString(q); L = l.length; n = max(1, int(np.ceil(L / 8))); p = np.array([l.interpolate(t, True).coords[0] for t in np.linspace(0, 1, n + 1)]); RD.append(dict(p=p, w=RW[r['c']], c=r['c'], b=r['b'], n=r['n'], l=l))
    for x in shapely.get_parts(l.intersection(MID)):
        if x.geom_type == 'Point':
            g = int(RT_.query([x.x, x.y])[1])
            if K[g] == 0: cross.append((np.array([x.x, x.y]), g, len(RD) - 1))
MIN = ('track', 'service', 'living_street'); TOPL = 7.7; lifts = {}
for x, g, i in cross:
    if RD[i]['c'] in MIN: RD[i]['cut'] = True
    else:
        key = (RD[i]['n'], RD[i]['c'])
        for j, r in enumerate(RD):
            if (r['n'], r['c']) == key and np.hypot(*(r['p'] - x).T).min() < 160: lifts.setdefault(j, []).append((x, H[g] + TOPL, W[g]))
def height(j):
    r = RD[j]; h = hm(HR, r['p']); base = hm(HT, r['p']); gr = .06
    if r['b']: t = np.linspace(0, 1, len(h)); h = np.maximum(h, h[0] * (1 - t) + h[-1] * t)
    for x, top, w in lifts.get(j, []): d = np.hypot(*(r['p'] - x).T); h = np.maximum(h, top - np.maximum(d - w - 8, 0) * gr)
    r['h'] = h; r['up'] = (h - base > 2.2) if (r['b'] or j in lifts) else np.zeros(len(h), bool)
[height(j) for j in range(len(RD))]
def ease_roads():                                      # 길의 기울기를 등급에 맞게: 낮은 쪽을 돋움 · 이어진 길끼리 함께 (만나는 점을 묶어 퍼뜨림)
    import heapq; from scipy.spatial import cKDTree
    GR = {'motorway': .05, 'trunk': .055, 'primary': .07, 'secondary': .07, 'tertiary': .09}; o = np.cumsum([0] + [len(r['p']) for r in RD]); A = np.concatenate([r['p'] for r in RD]); h = np.concatenate([r['h'] for r in RD]); g = np.concatenate([np.full(len(r['p']), GR.get(r['c'], .13)) for r in RD]); nb = [[] for _ in A]; T_ = cKDTree(A)
    def tie(a, b): d = float(np.hypot(*(A[a] - A[b]))); nb[a].append((b, d)); nb[b].append((a, d))
    for j, r in enumerate(RD):
        for a in range(o[j], o[j + 1] - 1): tie(a, a + 1)
        for e in (o[j], o[j + 1] - 1):
            for q in T_.query_ball_point(A[e], 4.6):
                if not o[j] <= q < o[j + 1]:
                    k = int(np.searchsorted(o, q, 'right')) - 1
                    if RD[k]['l'].distance(sg.Point(A[e])) < .6: tie(e, q)
    h0 = h.copy(); hp = [(-v, i) for i, v in enumerate(h)]; heapq.heapify(hp)
    while hp:
        v, i = heapq.heappop(hp); v = -v
        if v < h[i] - 1e-9: continue
        for b, d in nb[i]:
            u = v - max(g[i], g[b]) * d
            if u > h[b] + 1e-6: h[b] = u; heapq.heappush(hp, (-u, b))
    for j, r in enumerate(RD): q = h[o[j]:o[j + 1]]; r['up'] = r['up'] & (q - hm(HT, r['p']) > 2.2) | ((q - hm(HT, r['p']) > 2.2) & (r['b'] or j in lifts)); r['h'] = q.copy()
    print('돋운 길점', int((h - h0 > .3).sum()), '최대', round(float((h - h0).max()), 1))
ease_roads()
num = np.zeros((nz, nx)); den = np.zeros((nz, nx)); road_d = np.full((nz, nx), 99.)
for r in sorted(RD, key=lambda r: r['w']):              # 길 자리의 땅을 길 높이로
    R_ = int((r['w'] / 2 + 14) // CELL) + 1
    for k, (p, h) in enumerate(zip(r['p'], r['h'])):
        if r['up'][k]: continue
        i, j = int((p[0] - X0) / CELL), int((p[1] - Z0) / CELL); a, b, c, d = max(j - R_, 0), j + R_ + 2, max(i - R_, 0), i + R_ + 2; s = np.hypot(gx[a:b, c:d] - p[0], gz[a:b, c:d] - p[1]) - r['w'] / 2; w = np.exp(-np.maximum(s, 0) / 2.5) * np.exp(-np.maximum(s + r['w'] / 2, 0) / 9.); w[s > 13] = 0; num[a:b, c:d] += w * h; den[a:b, c:d] += w; road_d[a:b, c:d] = np.minimum(road_d[a:b, c:d], s)
f = np.clip(1.25 - np.maximum(road_d - 4, 0) / 8, 0, 1) * (den > 1e-6); ry_ = np.where(den > 1e-6, (num / np.maximum(den, 1e-6)) - .12, 0) * f; H3 = H2 * (1 - f) + ry_; HTF = HT * (1 - f) + ry_      # HTF = 굴 위 덮개까지 넣은 겉면
ns = (dr < W[ir] + 12) & (ir > G0 - 700) & (K[ir] != 1); H3 = np.where(ns | wm, H2, H3)
for g, w in water:                                     # 개울은 길보다 나중에 팜
    if w: im = Image.new('1', (nx, nz)); [raster([np.array(p.exterior.coords)], 1, im) for p in shapely.get_parts(g.buffer(w / 2 + 3)) if p.geom_type == 'Polygon']; m = np.array(im) & (road_d > 3) & ~ns; H3 = np.where(m, H3 - (1.9 if w > 10 else 1.1), H3); wm |= m
HF = H3; hf = lambda p: hm(HF, p); HS = np.where(TZ_ | nd.binary_dilation(TZ_, iterations=1), np.maximum(HTF, HF), HF); hs = lambda p: hm(HS, p)      # hs = 눈에 보이는 겉면 (덮개 포함)
slb = nd.gaussian_filter(np.hypot(*np.gradient(nd.gaussian_filter(H0, 1.5), CELL)), 3); mix = nd.gaussian_filter(np.random.default_rng(77).normal(size=(nz, nx)), 9); mix /= mix.std()
cv2 = np.where(cov == 0, np.where(slb + .022 * mix > .125, 1, np.where(mix > 1.35, 2, 3)), cov); cv2 = np.where((cov == 5) & (slb < .1), 3, cv2)      # 토지 자료의 빈칸: 가파르면 숲 · 완만하면 논밭 · 군데군데 풀밭
# ── 갱문 ──
FACE = [(i, 1 if K[i] >= 2 else -1) for i in range(G0 - 3, NM - 5) if (K[i] >= 2) != (K[i - 1] >= 2)]; gates = []
for i, s in FACE:                                      # s = 1: 번호가 커지는 쪽이 굴속
    m = Mesh(); m.mat_('c', '#c9c6bd', 0, .85, '../images/pbr/conc.jpg', nrm='../images/pbr/conc_n.jpg', scale=4, double=True); f = np.arctan2(*D[i]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]]); w = W[i]; fr = lambda x, y, z: Rm @ np.array([x, y, z * s]); from_ = lambda x0, x1, y0, y1, z0, z1: m.box('c', fr((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (x1 - x0, y1 - y0, abs(z1 - z0)), '', Rm)
    arc = [(w * np.cos(a) ** .86, 2.6 + (4.1 + (w - 4.9) * .3) * np.sin(a)) for a in np.linspace(0, np.pi / 2, 8)] if w < 7.3 else [(w, 5.9), (0, 6.45)]; tp = 10.4
    for e in (-1, 1):
        from_(*sorted((e * w, e * (w + 7.5))), -2.5, tp, -.5, .3)
        for (x0, y0), (x1, y1) in zip(arc, arc[1:]):
            for V in ([fr(e * x0, y0, -.5), fr(e * x1, y1, -.5), fr(e * x1, tp, -.5), fr(e * x0, tp, -.5)], [fr(e * x0, y0, -.5), fr(e * x1, y1, -.5), fr(e * x1, y1, .3), fr(e * x0, y0, .3)]): m.quad('c', *V); m.quad('c', *V[::-1])      # 앞뒤 모두
        for z in range(3): h_ = tp - 1.5 - 2.7 * z; from_(*sorted((e * (w + 1.6 + z * .9), e * (w + 2.2 + z * .9))), -2.5, h_, -.5 - 5 * (z + 1), -.5 - 5 * z)      # 날개벽
    from_(-w - 7.8, w + 7.8, tp, tp + .4, -.8, .5); from_(-w - 1.5, w + 1.5, 7.6, 8.2, .3, 12); [from_(*sorted((e * (w + .6), e * (w + 1.5))), -1, 7.6, .3, 12) for e in (-1, 1)]
    m.mat_('grass', '#ffffff', 0, .95, '../images/field.jpg', scale=72, double=True, plain=True); c0 = np.array([P[i, 0], H[i], P[i, 1]]); nr = 0; row0 = None      # 굴 위 풀 덮개: 600 m 까지 · 양 끝은 땅에 이어짐
    while nr <= 120 and G0 - 690 < i + s * (nr // 2 + 1) < NM - 1 and K[i + s * (nr // 2) - (s < 0)] >= 2:      # 5 m 마다 · 옆으로 4 m 마다 → 길을 따라 솟고 꺼짐
        g, g2, u = i + s * (nr // 2), i + s * (nr // 2 + 1), (nr % 2) * .5; c1 = P[g] * (1 - u) + P[g2] * u; d1 = D[g] * (1 - u) + D[g2] * u; nl = np.array([-d1[1], d1[0]]) / np.hypot(*d1); hr = H[g] * (1 - u) + H[g2] * u; wo = np.linspace(-w - 27, w + 27, 17); q = c1 + np.outer(wo, nl)
        rd = hm(road_d, q) < 7; h = hs(q); in_ = np.abs(wo) < w + 9; h = np.where(in_, np.maximum(h, hr + (10.3 if nr < 4 else 8.9)), h); h = np.where(in_ & ~rd, np.minimum(h, hr + 10.35 + 3.5 * nr), h); h[[0, -1]] = hf(q[[0, -1]]) - .05; h[[1, -2]] = np.maximum(h[[1, -2]], hf(q[[1, -2]]) + .03); row = np.c_[q[:, 0], h, q[:, 1]] - c0
        if row0 is not None: [m.quad('grass', row0[a], row0[a + 1], row[a + 1], row[a]) if (np.cross(row0[a + 1] - row0[a], row[a + 1] - row0[a])[1] > 0) else m.quad('grass', row[a], row[a + 1], row0[a + 1], row0[a]) for a in range(len(wo) - 1)]
        row0 = row; nr += 1
    m.save(f'{R}/models/gt_{i}.glb'); gates += [i, round(float(P[i, 0]), 2), round(float(H[i]), 2), round(float(P[i, 1]), 2), s, round(float(w), 1)]
if __name__ == '__main__' and 'gates' in __import__('sys').argv: raise SystemExit      # 갱문만 다시
def level(r):                                          # 길 바닥의 높이 (점마다): 폭 안에서 땅이 솟은 곳까지 덮음 (1.4 m 까지)
    if 'lv' in r: return r['lv']
    p, h, w = r['p'], np.array(r['h'], float), r['w'] / 2; t = np.gradient(p, axis=0); t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-6); nn = np.stack([-t[:, 1], t[:, 0]], 1); G_ = np.array([[float(hs(q + v * o)) for o in np.linspace(-w - .5, w + .5, 6)] for q, v in zip(p, nn)]); c_ = np.maximum(h, G_[:, 2:4].mean(1)); y = np.maximum(c_, np.minimum(G_.max(1), c_ + 1.4)); up = np.array(r['up'], bool)
    if len(y) > 6: y = np.where(up, y, np.maximum(y, nd.gaussian_filter1d(nd.maximum_filter1d(y, 3), 1.2, mode='nearest')))
    return np.where(up, h, y)
# 길 자리의 땅은 길바닥 아래로 깎음 (넓은 길 · 교차로에서 풀이 솟지 않게)
for r in RD: r['lv'] = level(r)
# 만나는 길끼리 (1.5 m 안의 끝점 · 중간점) 는 한 높이로: 다리 쪽이 있으면 그 높이
EP_ = np.concatenate([r['p'] for r in RD]); EO_ = [(k, a) for k, r in enumerate(RD) for a in range(len(r['p']))]; ET_ = cKDTree(EP_); fix = {}
for k, r in enumerate(RD):
    for a in (0, len(r['p']) - 1):
        g_ = [EO_[i] for i in ET_.query_ball_point(r['p'][a], 1.5)]; g_ = [(q, b) for q, b in g_ if abs(RD[q]['lv'][b] - r['lv'][a]) < 2.5]
        if len({q for q, _ in g_}) < 2: continue
        f_ = [RD[q]['lv'][b] for q, b in g_ if RD[q]['up'][b]] or [RD[q]['lv'][b] for q, b in g_ if RD[q]['w'] >= 8.5] or [RD[q]['lv'][b] for q, b in g_]; v = float(np.mean(f_))
        for q, b in g_: fix.setdefault(q, {})[b] = v
for q, f in fix.items():
    y = RD[q]['lv']; k = np.array(sorted(f)); e = np.array([f[b] for b in k]) - y[k]; L_ = np.r_[0, np.cumsum(np.hypot(*np.diff(RD[q]['p'], axis=0).T))]; g_ = np.abs(L_[:, None] - L_[k][None]); z = g_.argmin(1); u_ = np.clip(1 - g_.min(1) / 45, 0, 1); RD[q]['lv'] = y + e[z] * u_ * u_ * (3 - 2 * u_)
print('만나는 길의 높이를 맞춘 곳', sum(map(len, fix.values())))
WD_ = [r for r in RD if r['w'] >= 8.5]; w_p = np.concatenate([r['p'] for r in WD_]); w_h = np.concatenate([r['lv'] for r in WD_]); w_w = np.concatenate([np.full(len(r['p']), r['w'] / 2) for r in WD_]); WT_ = cKDTree(w_p); jn = 0
for r in RD:                                           # 샛길의 끝은 큰길 바닥에 맞춤 (턱이 지지 않게 · 앞 다섯 점에 걸쳐 이어짐)
    if r['w'] >= 8.5: continue
    d, i = WT_.query(r['p']); y = r['lv']; on = (d < w_w[i] + 1.5) & (np.abs(w_h[i] - y) < 2.2); e = np.where(on, w_h[i] - .04 - y, 0.); jn += on.any()
    if on.any(): k = np.flatnonzero(on); g_ = np.abs(np.arange(len(y))[:, None] - k[None]); z = g_.argmin(1); r['lv'] = y + e[k][z] * np.clip(1 - g_.min(1) / 5, 0, 1)
print('큰길에 맞춘 샛길', jn)
CV = np.full(HF.shape, 1e9)
for r in RD:
    p, y, w = r['p'], r['lv'], r['w'] / 2 + .6; t = np.gradient(p, axis=0); t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-6); nn = np.stack([-t[:, 1], t[:, 0]], 1)
    for a in range(len(p) - 1):
        if r['up'][a] or r['up'][a + 1]: continue
        n = max(2, int(np.hypot(*(p[a + 1] - p[a])) / 1.5) + 1); u = np.linspace(0, 1, n)[:, None]; o = np.linspace(-w, w, int(w * 2 / 1.5) + 2)[None]; q = [(p[a, e] * (1 - u) + p[a + 1, e] * u + (nn[a, e] * (1 - u) + nn[a + 1, e] * u) * o) for e in (0, 1)]; yy = np.broadcast_to(y[a] * (1 - u) + y[a + 1] * u - .15, q[0].shape)
        x_, z_ = np.floor((q[0] - X0) / CELL).astype(int), np.floor((q[1] - Z0) / CELL).astype(int); m_ = (x_ >= 0) & (z_ >= 0) & (x_ < nx - 1) & (z_ < nz - 1)
        for dx in (0, 1):
            for dz in (0, 1): np.minimum.at(CV, (z_[m_] + dz, x_[m_] + dx), yy[m_])
for g in range(G0, NM - 1):                            # 선로 옆 배수로 자리 (W + 3.8 m) 까지도 고르게
    if K[g] or K[g + 1]: continue
    for t in np.arange(0, 1, .2):
        q = P[g] * (1 - t) + P[g + 1] * t; n = np.array([-D[g, 1], D[g, 0]]) / np.hypot(*D[g]); w = W[g] * (1 - t) + W[g + 1] * t + 3.8; o = np.arange(-w, w + .1, 1.)[:, None]; c = (q + n * o - [X0, Z0]) / CELL; i_ = np.floor(c).astype(int)
        for dx in (0, 1):
            for dz in (0, 1): np.minimum.at(CV, (i_[:, 1] + dz, i_[:, 0] + dx), H[g] * (1 - t) + H[g + 1] * t - 1.15)
dp_ = HF - np.minimum(HF, CV); print('길 아래로 깎은 칸', int((CV < HF).sum()), '가장 깊게', round(float((HF - np.minimum(HF, CV)).max()), 2)); HF = np.minimum(HF, CV); HS = np.minimum(HS, np.where(TZ_, HS, CV))
# ── 땅 그림 ──
N_ = TILE // CELL; tiles = []; [os.remove(f) for f in glob.glob(R + '/terrain/w_*.png')]; os.makedirs(R + '/terrain', exist_ok=True); q_ = np.round(np.clip(HF, 0, HM - 1) / HM * 65535 / 4) * 4
for j in range(TZ1 - TZ0):
    for i in range(TX1 - TX0):
        c = np.array([(TX0 + i + .5) * TILE, (TZ0 + j + .5) * TILE])
        if RT_.query(c)[0] < 3000: Image.fromarray(q_[j * N_:j * N_ + N_ + 1, i * N_:i * N_ + N_ + 1].astype(np.uint16)).save(f'{R}/terrain/w_{TX0 + i}_{TZ0 + j}.png'); tiles.append((TX0 + i, TZ0 + j))
# ── 512 m 칸의 모델 ──
BL = []
RL = [(sg.LineString(r['p']).buffer(r['w'] / 2 + .6), r) for r in RD]; RTr = STRtree([a for a, _ in RL]); RAIL = MID.buffer(16, cap_style=2)
for r in J('bld'):
    g = geo(r['g'])[0]; c = g.mean(0); d, i = RT_.query(c)
    if d > 1150 or i < A0 or (K[i] < 2 and d < W[i] + 9): continue
    p = sg.Polygon(g).buffer(0).simplify(.6)
    if p.is_empty or p.geom_type != 'Polygon' or p.area < 18 or (d > 600 and p.area < 90): continue
    if K[i] < 2 and p.distance(MID) < W[i] + 3: continue
    ar = p.area; t = r['c'] or ''; big = ar > 900; f = float(r['f'] or 0); q = p.minimum_rotated_rectangle; e = np.array(q.exterior.coords) if q.geom_type == 'Polygon' else g; sd = sorted(np.hypot(*np.diff(e, axis=0).T))[::2] if len(e) > 4 else (10, 10)
    ap = t == 'apartments' or (300 < ar < 1300 and sd[0] < 17 and sd[-1] > 30 and cov[int(np.clip((c[1] - Z0) / CELL, 0, nz - 1)), int(np.clip((c[0] - X0) / CELL, 0, nx - 1))] == 4 and t == '')
    if t == 'apartments': h, mt = (f or rng.integers(15, 24)) * 2.9, 'apt'
    elif t in ('roof', 'shelter', 'greenhouse'): h, mt = 3.2, 'shed'
    elif t in ('industrial', 'warehouse') or big: h, mt = rng.uniform(8, 12.5), 'shed'
    elif t in ('commercial', 'school', 'college', 'public'): h, mt = (f or rng.integers(3, 6)) * 3.6, 'office'
    elif ar > 260: h, mt = (f or rng.integers(2, 5)) * 3.4, 'office'
    else: h, mt = (f or rng.integers(1, 3)) * 3.1, 'flat'
    BL.append((p, h, mt, float(hs(np.array(p.exterior.coords)).min()), rng.integers(0, 4), c))
MR_ = so.unary_union([a for a, r in RL if r['w'] >= 7]); shapely.prepare(MR_); DONG = {}; n_ = {}      # 큰길 (상가가 앉는 쪽) · 아파트 동 번호 (단지 = 400 m 칸)
for k, b in enumerate(BL):
    if b[2] == 'apt': z = tuple((b[5] // 400).astype(int)); n_[z] = n_.get(z, 0) + 1; DONG[k] = (n_[z] - 1) % 24
FW = {'af': [(b * 256 + 20, b * 256 + 236, 14, 170) for b in range(4)], 'ab': [(34, 184, 62, 166), (232, 294, 62, 128), (560, 622, 62, 128), (670, 820, 62, 166)], 'cm': [(b * 256 + 8, b * 256 + 248, 42, 180) for b in range(4)], 'vb': [(48, 216, 54, 182), (300, 376, 54, 126), (560, 728, 54, 182), (830, 940, 54, 154)], 'hs': [(40, 230, 50, 150), (330, 410, 60, 130), (560, 760, 20, 196), (840, 950, 60, 150)]}; FW['vi'] = FW['vb']      # 외벽 그림의 창 자리 (1024 점 가운데 · tools/8d_facades.py)
PAD = []; busy = so.unary_union([a.buffer(1.) for a, r in RL if near_line(r['p'], 560)] + [b[0].buffer(4) for b in BL if RT_.query(b[5])[0] < 560] + [g.buffer(w / 2 + 3) for g, w in water] + [MID.buffer(24)] + [sg.Point(P[i]).buffer(W[i] + 30) for i in range(max(G0 - 700, 0), NM) if K[i] >= 2]); shapely.prepare(busy)
NEAR_ = 470
def block(a, b, n=64):                                 # 512 m 칸의 논밭 자리 (칸에서 숲 · 마을 · 물을 뺀 곳) 를 다각형으로
    m = (cv2[b:b + n, a:a + n] == 3) & (dr[b:b + n, a:a + n] < NEAR_ + 30) & (ir[b:b + n, a:a + n] > G0 - 40) & ~wm[b:b + n, a:a + n]
    o = [sg.box(X0 + (a + u) * CELL - 4, Z0 + (b + v) * CELL - 4, X0 + (a + w) * CELL - 4, Z0 + (b + v) * CELL + 4) for v in range(m.shape[0]) for u, w in zip(*[np.flatnonzero(np.diff(np.r_[0, m[v].astype(int), 0]) == e) for e in (1, -1)])]
    return so.unary_union(o).simplify(7) if o else None
TH = lambda c: float(np.arctan2(*D[RT_.query(c)[1]][::-1])) + .5 * float(np.sin(c[0] / 610. + 1) + np.sin(c[1] / 730.))      # 필지의 방향: 둘레마다 조금씩 다름
for b_ in range(0, nz - 1, 64):
    for a_ in range(0, nx - 1, 64):
        if dr[min(b_ + 32, nz - 1), min(a_ + 32, nx - 1)] > NEAR_ + 380: continue
        pol = block(a_, b_)
        if pol is None or pol.is_empty: continue
        c0 = np.array([X0 + (a_ + 32) * CELL, Z0 + (b_ + 32) * CELL]); th = TH(c0); c, s_ = np.cos(th), np.sin(th); M_ = np.array([[c, s_], [-s_, c]]); q = np.array(sg.box(*pol.bounds).exterior.coords) @ M_.T; a, b = q.min(0), q.max(0); y = a[1]; pol = shapely.make_valid(pol).difference(busy)
        while y < b[1]:
            dy = rng.uniform(18, 32); x = a[0] - rng.uniform(0, 30); run = rng.random() < .6
            while x < b[0]:
                dx = rng.uniform(38, 96); bx_ = sg.Polygon(np.array([[x, y], [x + dx - 1.1, y], [x + dx - 1.1, y + dy - 1.1], [x, y + dy - 1.1]]) @ M_); mid_ = np.array([x + dx / 2, y + dy / 2]) @ M_; x += dx
                if not pol.intersects(bx_): continue
                flat_ = float(hm(slb, mid_[None])[0]) < .055
                for z in shapely.get_parts(pol.intersection(bx_)):
                    if z.geom_type != 'Polygon' or z.area < 90: continue
                    z = z.simplify(.8).buffer(0)
                    if z.geom_type != 'Polygon': continue
                    h = hf(np.array(z.exterior.coords)); u = rng.random()
                    if np.ptp(h) > 5.5: continue
                    k_ = (0 if u < .42 else 1 if u < .74 else 2 if u < .8 else 6 if u < .87 else 3 if u < .94 else 5) if flat_ and run else (3 if u < .34 else 4 if u < .56 else 5 if u < .70 else 1 if u < .84 else 6 if u < .92 else 2)
                    if k_ == 6 and (z.area < 500 or np.ptp(h) > 1.6): k_ = 3
                    PAD.append((z, k_, th))
            y += dy
def drape(poly, off, st=8.):                           # 땅 격자 (8 m · 대각선) 에 맞춰 잘라 얹은 삼각형
    x0, z0, x1, z1 = poly.bounds; o = []; shapely.prepare(poly)
    for i in range(int(np.floor((x0 - X0) / st)), int(np.ceil((x1 - X0) / st))):
        for j in range(int(np.floor((z0 - Z0) / st)), int(np.ceil((z1 - Z0) / st))):
            a, b = X0 + i * st, Z0 + j * st; bx_ = sg.box(a, b, a + st, b + st)
            if not poly.intersects(bx_): continue
            for c in shapely.get_parts(poly.intersection(bx_)):
                if c.geom_type != 'Polygon' or c.area < .05: continue
                for t in shapely.get_parts(shapely.constrained_delaunay_triangles(c)) if hasattr(shapely, 'constrained_delaunay_triangles') else [t for t in so.triangulate(c) if c.contains(t.representative_point())]:
                    q = np.array(t.exterior.coords)[:3]; q = q if cr(q) < 0 else q[::-1]; o.append(q)
    if not o: return None
    q = np.concatenate(o); return np.c_[q[:, 0], hf(q) + off, q[:, 1]]
def coarse(poly, far):                                # 먼 필지: 땅이 평평하면 성긴 격자로 (삼각형 줄이기)
    for st in (48., 24., 16.) if far else ():
        v = drape(poly, .24, st)
        if v is None: continue
        t = v.reshape(-1, 3, 3); q = np.concatenate([t.mean(1), (t[:, 0] + t[:, 1]) / 2, (t[:, 1] + t[:, 2]) / 2, (t[:, 2] + t[:, 0]) / 2])
        if np.max(hf(q[:, [0, 2]]) - q[:, 1]) < -.05 and np.min(hf(q[:, [0, 2]]) - q[:, 1]) > -.6: return v
    return drape(poly, .10)
CEL = {}
for k, b in enumerate(BL): CEL.setdefault(tuple((b[5] // 512).astype(int)), ([], [], [], []))[0].append(k)
for k, r in enumerate(RD): CEL.setdefault(tuple((r['p'].mean(0) // 512).astype(int)), ([], [], [], []))[1].append(k)
for k, r in enumerate(PAD): CEL.setdefault(tuple((np.array(r[0].centroid.coords[0]) // 512).astype(int)), ([], [], [], []))[2].append(k)
for k, (g, w) in enumerate(water):
    for c in {tuple((np.array(q) // 512).astype(int)) for p in shapely.get_parts(g) for q in (p.coords if p.geom_type == 'LineString' else p.exterior.coords)}:
        if RT_.query((np.array(c) + .5) * 512)[0] < 1250: CEL.setdefault(c, ([], [], [], []))[3].append(k)
ck = sorted(c for c in CEL if RT_.query((np.array(c) + .5) * 512)[0] < 1250)
FINE = ('pole', 'steel', 'line', 'rail', 'bulb', 'tank', 'tank2', 'box', 'gut')      # 잔 시설: 가까운 칸에서만 보이는 따로 된 모델 (d_x_z)
def cell(c):
    bs, rs, ps, ws = CEL[c]; O = np.array([(c[0] + .5) * 512, 0, (c[1] + .5) * 512]); m = Mesh(); q3 = lambda p, y: np.array([p[0] - O[0], y, p[1] - O[2]])
    m.mat_('road', '#a3a6a9', 0, .9, I + 'road.jpg', scale=9, plain=True); m.mat_('lane', '#d8d6cc', 0, .8); m.mat_('gold', '#c79a2e', 0, .8); m.mat_('dirt', '#8f8468', 0, .95, plain=True); m.mat_('conc', '#c2bfb6', 0, .85, double=True); m.mat_('deck', '#a9a69e', 0, .85, double=True)
    for i, (a, t_) in enumerate((('#eef2e6', 'rice'), ('#d3e0c4', 'rice'), ('#fff6c8', 'rice'), ('#ffffff', 'dry'), ('#ffffff', 'mulch'), ('#f4f0e2', 'weed'), ('#c9bfa6', 'weed'))): m.mat_(f'pad{i}', a, 0, .95, I + f'f_{t_}.jpg', scale=24, plain=True)
    m.mat_('vinyl', '#ffffff', 0, .55, I + 'f_vinyl.jpg', scale=4); m.mat_('pole', '#a9a79f', 0, .85); m.mat_('steel', '#9aa1a5', .4, .5); m.mat_('line', '#2b2d30', 0, .8, double=True); m.mat_('rail', '#c3c8ca', .5, .45, double=True); m.mat_('bulb', '#e6e6da', 0, .4); m.mat_('tank', '#d3b23a', 0, .6); m.mat_('tank2', '#3c6f9c', 0, .6); m.mat_('box', '#c9c7bf', 0, .85); m.mat_('gut', '#dcd8cc', 0, .85, double=True)
    for i, a in enumerate(('#3f658c', '#8a4b3b', '#5a6368', '#4c6f59', '#a5643a', '#74787a')): m.mat_(f'tl{i}', a, .05, .6, I + 'f_tile.jpg', scale=4)
    E_M = Mesh(); [E_M.mat_(n_, m.mat[n_][0], 0, .8) for n_ in FINE]
    L_ = Mesh(); [L_.mat_(n_, a, 0, .5, glow=g_) for n_, a, g_ in (('warm', '#ffd79a', 1.5), ('cool', '#e8f0ff', 1.4), ('amb', '#ffc36b', 3.), ('red', '#ff2a18', 2.), ('hall', '#fff1d2', .75))]; L_.mat_('lit', '#ffffff', 0, .9, I + 'f_lit.jpg', glow=.9)      # 밤에만 켜는 불빛
    m.mat_('mud', '#8f8468', 0, .95); m.mat_('water', '#4f5f58', .15, .12)
    for n, cs in (('af', ('#ffffff', '#efe3d0', '#dfe5ea')), ('ab', ('#ffffff', '#efe3d0', '#dfe5ea')), ('as', ('#ffffff', '#efe3d0', '#dfe5ea')), ('st', ('#ffffff',)), ('cm', ('#ffffff', '#d9cdbb', '#c4cbd0')), ('sh', ('#ffffff',)), ('vb', ('#ffffff',)), ('vi', ('#ffffff',)), ('hs', ('#ffffff', '#e8dcc2', '#d5dcda')), ('pn', ('#ffffff', '#b9cbd8', '#d8d2c0')), ('dr', ('#ffffff',))): [m.mat_(f'{n}{i}', a, 0, .8, I + f'bd_{n}.jpg') for i, a in enumerate(cs)]
    E_M.mat_('sg', '#ffffff', 0, .6, I + 'bd_sg.jpg'); m.mat_('num', '#ffffff', 0, .8, '../../terra/bdnum.png', alpha=.99)
    for i, a in enumerate(('#b98a6a', '#7f93a6', '#8fa08a')): m.mat_(f'tc{i}', a, 0, .8)
    for i, a in enumerate(('#b5b8b8', '#5f8a6e')): m.mat_(f'rf{i}', a, .05, .8)
    for k in rs:
        r = RD[k]; p, h, w = r['p'], level(r), r['w'] / 2; t = np.gradient(p, axis=0); t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-6); nn = np.stack([-t[:, 1], t[:, 0]], 1); mt = 'dirt' if r['c'] == 'track' else 'road'; dist = RT_.query(p)[0]; gi = RT_.query(p)[1]
        off = np.array([(r.get('cut') or r['c'] in MIN) and min(dist[a], dist[a + 1]) < W[gi[a]] + 3 and K[gi[a]] == 0 for a in range(len(p) - 1)])
        if off.any():
            e_ = np.flatnonzero(np.diff(np.r_[1, off.astype(int), 1])); runs = list(zip(e_[::2], e_[1::2]))
            for a0, a1 in runs:
                if a1 - a0 < 6: off[a0:a1] = True
        for a in range(len(p) - 1):
            if off[a]: continue
            if (r.get('cut') or r['c'] in MIN) and min(dist[a], dist[a + 1]) < W[gi[a]] + 3 and K[gi[a]] == 0: continue
            up = r['up'][a] and r['up'][a + 1]; E = [(p[a] + nn[a] * w * s, h[a]) for s in (-1, 1)] + [(p[a + 1] + nn[a + 1] * w * s, h[a + 1]) for s in (1, -1)]; y = [z + .06 + .004 * (r['w'] % 7) for v, z in E]; V = [q3(v, yy) for (v, _), yy in zip(E, y)]; n = np.cross(V[1] - V[0], V[2] - V[0]); m.quad(mt, *(V if n[1] > 0 else V[::-1]))
            if not up and dist[a] < 700:                # 길섶: 땅까지 내려가는 옆면
                for i0, i1, sd in ((0, 3, -1), (1, 2, 1)): v = [V[i0], V[i1], V[i1] + [nn[a + 1][0] * sd * 1.1, -.9, nn[a + 1][1] * sd * 1.1], V[i0] + [nn[a][0] * sd * 1.1, -.9, nn[a][1] * sd * 1.1]]; n = np.cross(v[1] - v[0], v[2] - v[0]); m.quad('dirt', *(v if n[1] > 0 else v[::-1]))
            if r['w'] >= 11 and r['c'] != 'motorway' and dist[a] < 430: v0, v1 = [np.hypot(*np.diff(p[:q + 1], axis=0).T).sum() / 34. for q in (a, a + 1)]; o_ = np.floor(v0); V_ = [v + [0, .012, 0] for v in V]; uv = ((0, v0 - o_), (1, v0 - o_), (1, v1 - o_), (0, v1 - o_)); f_ = n0_[1] > 0 if (n0_ := np.cross(V[1] - V[0], V[2] - V[0])) is not None else True; L_.quad('lit', *(V_ if f_ else V_[::-1]), uv=uv if f_ else uv[::-1])
            if min(dist[a], 999) < 420 and r['w'] >= 8.5:
                one = r['c'] in ('motorway', 'trunk')      # 한 방향 길: 흰 점선 차로 · 두 방향 길: 가운데 노란 줄
                for u, hw, col in ([(-w + .6 + 3.6 * q, .07, 'lane') for q in range(1, 4) if a % 2 and -w + .6 + 3.6 * q < w - 1.5] if one else [(0, .09, 'gold')]) + ([(-w + .5, .08, 'gold' if one else 'lane'), (w - .5, .08, 'lane')] if r['w'] > 10 else []):
                    f0, f1 = (u + w) / (2 * w), (u + w) / (2 * w); A_ = [q3(p[a] + nn[a] * (u + e), y[0] * (1 - f0) + y[1] * f0 + .02) for e in (-hw, hw)] + [q3(p[a + 1] + nn[a + 1] * (u + e), y[3] * (1 - f1) + y[2] * f1 + .02) for e in (hw, -hw)]; n = np.cross(A_[1] - A_[0], A_[2] - A_[0]); m.quad(col, *(A_ if n[1] > 0 else A_[::-1]))
            if up:
                for s, (i0, i1) in ((-1, (0, 3)), (1, (1, 2))): a0, a1 = V[i0], V[i1]; m.quad('conc', a0 + [0, -1.5, 0], a1 + [0, -1.5, 0], a1 + [0, .95, 0], a0 + [0, .95, 0])
                m.quad('deck', *(v + [0, -1.5, 0] for v in V))
                if a % 4 == 2 and (dist[a] > W[gi[a]] + 3 or K[gi[a]] >= 2):
                    g_ = float(hs(p[a]))
                    if h[a] - g_ > 3: [m.cyl('conc', q3(p[a] + nn[a] * e * w * .55, g_ - 1), q3(p[a] + nn[a] * e * w * .55, h[a] - 1.4), .8, 10, cap=False) for e in (-1, 1)]
        L = np.r_[0, np.cumsum(np.hypot(*np.diff(p, axis=0).T))]; rr = np.random.default_rng(900 + k); hy = lambda a: h[a]; dmin = dist.min()
        if r['c'] in ('unclassified', 'residential', 'tertiary', 'living_street') and dmin < 420 and L[-1] > 60:      # 전봇대 45 m · 가로대 · 전선 세 줄
            old = None; sd = 1 if rr.random() < .5 else -1
            for u in np.arange(rr.uniform(4, 20), L[-1], 45.):
                a = min(int(np.searchsorted(L, u)), len(p) - 1); q = p[a] + nn[a] * sd * (w + .9)
                if dist[a] > 430 or (K[gi[a]] < 2 and RT_.query(q)[0] < W[gi[a]] + 6) or r['up'][a]: old = None; continue
                gy = float(hs(q)); E_M.cyl('pole', q3(q, gy - .5), q3(q, gy + 9.4), .17, 6, .11); T_ = [q3(q + nn[a] * o, gy + y_) for o, y_ in ((-.75, 9.0), (.0, 9.35), (.75, 9.0))]; E_M.cyl('steel', T_[0] - [0, .1, 0], T_[2] - [0, .1, 0], .045, 4)
                if rr.random() < .3: E_M.cyl('steel', q3(q + nn[a] * .42, gy + 6.6), q3(q + nn[a] * .42, gy + 7.7), .27, 8)
                if rr.random() < .5: e = q3(q - nn[a] * sd * 1.3, gy + 6.4); E_M.cyl('steel', q3(q, gy + 6.1), e, .03, 4); E_M.box('bulb', e, (.34, .1, .34)); L_.box('amb', e - [0, .07, 0], (.36, .06, .36))
                if old is not None:
                    for A_, B_ in zip(old, T_):
                        P_ = [A_ * (1 - t_) + B_ * t_ - [0, 1.1 * 4 * t_ * (1 - t_), 0] for t_ in (0, .25, .5, .75, 1)]; [E_M.quad('line', c1, c2, c2 + [0, .035, 0], c1 + [0, .035, 0]) for c1, c2 in zip(P_, P_[1:])]
                old = T_
        if r['w'] >= 11 and r['c'] != 'motorway' and dmin < 420:        # 큰길 가로등
            for n_, u in enumerate(np.arange(10, L[-1], 34.)):
                a = min(int(np.searchsorted(L, u)), len(p) - 1); sd = 1 if n_ % 2 else -1; q = p[a] + nn[a] * sd * (w + .5)
                if dist[a] > 430 or (K[gi[a]] < 2 and RT_.query(q)[0] < W[gi[a]] + 4): continue
                gy = hy(a); e = q3(q - nn[a] * sd * 2.1, gy + 9.3); E_M.cyl('steel', q3(q, gy - .5), q3(q, gy + 8.8), .1, 6, .07); E_M.cyl('steel', q3(q, gy + 8.8), e, .05, 5); E_M.box('bulb', e, (.5, .12, .5)); L_.box('amb', e - [0, .09, 0], (.5, .06, .5))
        if r['w'] >= 8.5 and dmin < 260:                                # 가드레일 (다리에는 방호벽이 있음)
            for a in range(len(p) - 1):
                if off[a] or r['up'][a] or r['up'][a + 1] or dist[a] > 270 or not (r['w'] >= 11 or r['c'] == 'motorway'): continue
                for sd in (-1, 1):
                    A_, B_ = q3(p[a] + nn[a] * sd * (w - .1), hy(a) + .5), q3(p[a + 1] + nn[a + 1] * sd * (w - .1), hy(a + 1) + .5); E_M.quad('rail', A_, B_, B_ + [0, .32, 0], A_ + [0, .32, 0])
                    if a % 1 == 0: E_M.box('steel', A_ - [0, .1, 0], (.1, .9, .1), 'b')
    for k in bs:
        p, h, mt, y, col, _ = BL[k]; cz = col % 3; col %= 2; rr = np.random.default_rng(300 + k); mr = p.minimum_rotated_rectangle; rect = mr.geom_type == 'Polygon' and p.area > .72 * mr.area; gable = mt == 'flat' and p.area < 230 and rect and rr.random() < .8; slope = mt == 'shed' and rect and p.area > 150 and p.area > .88 * mr.area and rr.random() < .8
        if gable: h = min(h, 5.4) if rr.random() < .8 else h
        if gable or slope: p = mr
        near_ = RT_.query(_)[0] < 520; q = np.array(p.exterior.coords)[:-1]; q = q if sg.LinearRing(q).is_ccw else q[::-1]; q = q[::-1]; e = np.array(mr.exterior.coords)[:3] if mr.geom_type == 'Polygon' else q[:3]; ax = e[1] - e[0] if np.hypot(*(e[1] - e[0])) > np.hypot(*(e[2] - e[1])) else e[2] - e[1]; ax = ax / np.hypot(*ax); WL = []
        shop = mt == 'office' and p.distance(MR_) < 22; kd = {'apt': 'a', 'shed': 'pn'}.get(mt) or ('cm' if shop or p.area > 700 else ('hs' if gable and rr.random() < .62 else 'vb' if rr.random() < .5 else 'vi')); fh, bw = {'a': (2.9, 15.), 'pn': (h, 24.), 'cm': (3.6, 16.), 'hs': (2.9, 11.), 'vb': (3.1, 12.), 'vi': (3.1, 12.)}[kd]; nf = max(1, int(round(h / fh))); h = nf * fh; ro = int(rr.integers(0, 4)) / 4; cz = cz if kd in ('a', 'cm', 'hs', 'pn') else 0
        if kd == 'a': cz = int(np.abs((_ // 400).astype(int) @ [7, 13])) % 3      # 한 단지는 한 가지 빛깔
        def wl(M_, n, a, b, y0, y1, uv4, o=0.): t_ = (b - a) / max(np.hypot(*(b - a)), 1e-6); o_ = np.array([-t_[1], t_[0]]) * o; u0, u1, v0, v1 = uv4; M_.quad(n, q3(a + o_, y0), q3(b + o_, y0), q3(b + o_, y1), q3(a + o_, y1), uv=((u0, v0), (u1, v0), (u1, v1), (u0, v1)))      # v0 = 아래
        for a, b in zip(q, np.roll(q, -1, 0)):          # 벽: 층과 칸을 딱 맞춰 창이 잘리지 않게
            L = np.hypot(*(b - a))
            if L < .05: continue
            t_ = (b - a) / L; no = np.array([-t_[1], t_[0]]); nb = max(1, int(round(L / bw * 4))) / 4; wl(m, 'st0', a, b, y - 1.5, y + .02, (0, L / 6, .25, 0), .02)
            if kd == 'pn': wl(m, f'pn{cz}', a, b, y, y + h, (0, max(1, round(L / 6)) / 4, 1, 0)); continue
            if kd == 'a':
                lo = abs(t_ @ ax) > .7; n = ('af' if (no[1] > 0 if abs(no[1]) > .25 else no[0] > 0) else 'ab') if lo and L > 5.5 else 'as'; wl(m, f'{n}{cz}', a, b, y, y + h, (0, nb, 0, -nf / 4))
                if n != 'as': WL.append((a, b, n, nb, 0)); continue
                if not lo and L > 7:
                    c1, c2 = a + t_ * L * .36, a + t_ * L * .64; wl(m, 'st0', a, b, y, y + 2 * fh, (0, L / 6, 1, 0), .05); wl(m, f'tc{cz}', c1, c2, y + 2 * fh, y + h, (0, 1, 0, 1), .04)
                    if near_ and k in DONG: z = DONG[k]; c0 = (a + b) / 2; w_ = min(3.1, L * .4); u_, v_ = z % 6 * 170 / 1024, z // 6 * 192 / 768; wl(m, f'{n}{cz}', c0 - t_ * w_, c0 + t_ * w_, y + h - 2.1 * fh, y + h - .6 * fh, (.02, .3, .9, .6), .07); wl(m, 'num', c0 - t_ * w_ * .9, c0 + t_ * w_ * .9, y + h - 2.2 * fh, y + h - .5 * fh, (u_ + .004, u_ + .162, v_ + .24, v_ + .01), .12)
                continue
            fr = shop and L > 4 and MR_.distance(sg.Point((a + b) / 2 + no * 5)) < 14
            if L < 2.2: wl(m, f'as{cz}' if kd in ('cm', 'hs') else f'{kd}{cz}', a, b, y, y + h, (.44, .46, 0, -nf / 4)); continue
            f0 = 1 if fr else 0
            if fr:
                ns = max(1, int(round(L / 4.2))); wl(m, 'sh0', a, b, y, y + fh, (ro, ro + ns / 4, 1, 0))
                if near_:
                    for iu in range(ns): z = int(rr.integers(32)); u_, v_ = z % 4 / 4, z // 4 / 8; c1, c2 = a + t_ * L * (iu + .04) / ns, a + t_ * L * (iu + .96) / ns; wl(E_M, 'sg', c1, c2, y + 2.55, y + 3.42, (u_ + .002, u_ + .248, v_ + .123, v_ + .002), .16)
                    for iv in range(1, nf):
                        for iu in range(ns):
                            if rr.random() < .5: z = int(rr.integers(32)); u_, v_ = z % 4 / 4, z // 4 / 8; w_ = L / ns; c1, c2 = a + t_ * w_ * (iu + .1), a + t_ * w_ * (iu + .9); wl(E_M, 'sg', c1, c2, y + iv * fh + .02, y + iv * fh + .92, (u_ + .002, u_ + .248, v_ + .123, v_ + .002), .14)
            if nf > f0: wl(m, f'{kd}{cz}', a, b, y + f0 * fh, y + h, (ro, ro + nb, 0, -(nf - f0) / 4)); WL.append((a, b, kd, nb, f0))
        if kd == 'pn' and near_ and h > 5:              # 공장의 셔터 문 · 작은 문
            a, b = max(zip(q, np.roll(q, -1, 0)), key=lambda z: np.hypot(*(z[1] - z[0]))); L = np.hypot(*(b - a)); t_ = (b - a) / L
            for x0 in np.arange(5, L - 9, 14): wl(m, 'dr0', a + t_ * x0, a + t_ * (x0 + 4.4), y, y + 4.3, (0, .5, 1, 0), .06); wl(m, 'dr0', a + t_ * (x0 + 5.6), a + t_ * (x0 + 6.6), y, y + 2.2, (.5, 1, 1, 0), .06)
        if near_ and mt != 'shed':                      # 밤의 창 불빛: 그림의 창 자리에 맞춤
            lit = {'a': .42, 'cm': .24}.get(kd, .4)
            for a, b, n, nb, f0 in WL:
                wi = 1 / nb; r0_ = ro if n not in ('af', 'ab') else 0
                for iu in range(int(np.ceil(nb + r0_))):
                    for x0, x1, v0, v1 in FW[n]:
                        c0, c1 = (iu + x0 / 1024 - r0_) * wi, (iu + x1 / 1024 - r0_) * wi
                        if c0 < 0 or c1 > 1: continue
                        for iv in range(f0, nf):
                            if rr.random() < lit: wl(L_, 'warm' if rr.random() < .6 else 'cool', a + (b - a) * c0, a + (b - a) * c1, y + (iv + 1 - v1 / 256) * fh, y + (iv + 1 - v0 / 256) * fh, (0, 1, 0, 1), .06)
        if slope:                                       # 공장의 낮은 맞배지붕
            e = np.array(p.exterior.coords)[:4]; e = e if np.hypot(*(e[1] - e[0])) >= np.hypot(*(e[2] - e[1])) else np.roll(e, -1, 0); z0, z1 = (e[0] + e[3]) / 2, (e[1] + e[2]) / 2; rs_ = np.hypot(*(e[2] - e[1])) * .07
            for V in ([q3(e[0], y + h), q3(e[1], y + h), q3(z1, y + h + rs_), q3(z0, y + h + rs_)], [q3(e[3], y + h), q3(e[2], y + h), q3(z1, y + h + rs_), q3(z0, y + h + rs_)]): n_ = np.cross(V[1] - V[0], V[2] - V[0]); m.quad(f'tl{[2, 0, 5][cz]}', *(V if n_[1] > 0 else V[::-1]))
            for c1, c2, z in ((e[0], e[3], z0), (e[1], e[2], z1)): V = np.array([q3(c1, y + h), q3(c2, y + h), q3(z, y + h + rs_)]); m.tri('gut', V); m.tri('gut', V[::-1])
            continue
        if gable:                                       # 박공지붕 (처마 50 cm · 기와 모양 강판) · 박공벽
            e = np.array(p.exterior.coords)[:4]; e = e if np.hypot(*(e[1] - e[0])) >= np.hypot(*(e[2] - e[1])) else np.roll(e, -1, 0); u = e[1] - e[0]; La = np.hypot(*u); u = u / La; v = e[2] - e[1]; Lb = np.hypot(*v); v = v / Lb; rs_ = Lb / 2 * rr.uniform(.38, .55); tl = f'tl{rr.choice(6, p=[.24, .22, .2, .12, .1, .12])}'; o = .5; dn = o * rs_ / (Lb / 2)
            r0, r1 = e[0] + v * Lb / 2 - u * o, e[0] + v * Lb / 2 + u * (La + o)
            for sd, c1 in ((-1, e[0] - v * o), (1, e[0] + v * (Lb + o))):
                a0, a1 = c1 - u * o, c1 + u * (La + o); V = [q3(a0, y + h - dn), q3(a1, y + h - dn), q3(r1, y + h + rs_), q3(r0, y + h + rs_)]; n_ = np.cross(V[1] - V[0], V[2] - V[0]); V = V if n_[1] > 0 else V[::-1]; m.quad(tl, *V); E_M.quad('box', *[z_ - [0, .12, 0] for z_ in V[::-1]]); E_M.quad('gut', q3(a0, y + h - dn - .14), q3(a1, y + h - dn - .14), q3(a1, y + h - dn + .02), q3(a0, y + h - dn + .02))
            for c1, c2, s1 in ((e[0], e[3], -1), (e[1], e[2], 1)): V = np.array([q3(c1, y + h), q3(c2, y + h), q3((c1 + c2) / 2, y + h + rs_)]); n_ = np.cross(V[1] - V[0], V[2] - V[0]); f_ = n_[0] * u[0] * s1 + n_[2] * u[1] * s1 > 0; m.tri('gut', V if f_ else V[::-1])
            continue
        if near_ and mt != 'shed' and p.area > 40:      # 옥상: 난간벽 · 계단실 · 물탱크
            for a, b in zip(q, np.roll(q, -1, 0)): (wl(m, f'tc{cz}', a, b, y + h, y + h + 1.5, (0, 1, 0, 1), .03), wl(m, f'tc{cz}', b, a, y + h, y + h + 1.5, (0, 1, 0, 1))) if mt == 'apt' else E_M.quad('gut', q3(a, y + h), q3(b, y + h), q3(b, y + h + .9), q3(a, y + h + .9))
            c1 = np.array(p.representative_point().coords[0]); hb = 5.2 if mt == 'apt' else 2.6; f2 = np.arctan2(ax[0], ax[1]); R2 = np.array([[np.cos(f2), 0, np.sin(f2)], [0, 1, 0], [-np.sin(f2), 0, np.cos(f2)]])
            if mt == 'apt':                             # 계단탑: 길이를 따라 18 m 마다 하나씩 솟음
                pr = (q - c1) @ ax; nt = max(1, int(round((pr.max() - pr.min()) / 18)))
                for z in range(nt):
                    c3 = c1 + ax * (pr.min() + (pr.max() - pr.min()) * (z + .5) / nt)
                    if p.contains(sg.Point(c3)): m.box(f'tc{cz}', q3(c3, y + h + hb / 2), (5., hb, 6.4), 'b', R2); E_M.box('box', q3(c3, y + h + hb + .12), (5.7, .24, 7.1), '', R2)
            else: E_M.box('box', q3(c1, y + h + hb / 2), (3.2, hb, 3.4), 'b', R2); E_M.box('steel', q3(c1, y + h + 1.) + R2 @ np.array([1.62, 0, 0]), (.06, 2., .9), 'b', R2)
            if mt != 'apt' and rr.random() < .7: c2 = c1 + [2.9, .4]; E_M.cyl('tank' if rr.random() < .5 else 'tank2', q3(c2, y + h), q3(c2, y + h + 1.7), .85, 10)
            if mt == 'apt': L_.box('red', q3(c1, y + h + hb + .3), (.4, .4, .4))
        T = [np.array(t.exterior.coords)[:3] for t in (shapely.get_parts(shapely.constrained_delaunay_triangles(p)))]; T = np.concatenate([t if cr(t) < 0 else t[::-1] for t in T]); m.tri(f'rf{col}', np.c_[T[:, 0] - O[0], np.full(len(T), y + h), T[:, 1] - O[2]])
    for k in ps:
        z, i, th = PAD[k]; v = coarse(z, RT_.query(np.array(z.centroid.coords[0]))[0] > 170); c1, s1 = np.cos(th), np.sin(th)
        if v is None: continue
        uv = np.stack([v[:, 0] * c1 + v[:, 2] * s1, -v[:, 0] * s1 + v[:, 2] * c1], 1) / 24.; m.tri(f'pad{i}', v - O, uv=uv)
        if i != 6: continue
        M_ = np.array([[c1, s1], [-s1, c1]]); qz = np.array(z.exterior.coords) @ M_.T; a, b = qz.min(0), qz.max(0); zi = z.buffer(-.6)      # 비닐하우스: 폭 6 m · 사이 1.4 m
        for y1 in np.arange(a[1] + 4.2, b[1] - 3.6, 7.4):
            ln_ = sg.LineString(np.array([[a[0] - 5, y1], [b[0] + 5, y1]]) @ M_).intersection(zi.buffer(-2.6))
            if ln_.geom_type != 'LineString' or ln_.length < 14: continue
            A_, B_ = [np.array(t_) for t_ in ln_.coords[:2]]; nn_ = np.array([-(B_ - A_)[1], (B_ - A_)[0]]) / ln_.length; ha, hb = float(hf(A_)) + .05, float(hf(B_)) + .05; ar_ = [(3 * np.cos(t_), 2.7 * np.sin(t_) ** .8) for t_ in np.linspace(0, np.pi, 9)]
            for (x0, y0), (x1, y2) in zip(ar_, ar_[1:]):
                V = [q3(A_ + nn_ * x0, ha + y0), q3(B_ + nn_ * x0, hb + y0), q3(B_ + nn_ * x1, hb + y2), q3(A_ + nn_ * x1, ha + y2)]; n_ = np.cross(V[1] - V[0], V[2] - V[0]); f_ = n_[1] + (n_[0] * nn_[0] + n_[2] * nn_[1]) * np.sign(x0 + x1) * .5 > 0; nu = max(1, int(ln_.length // 4)); uv = ((0, 0), (1, 0), (1, 1), (0, 1))
                for t_ in range(nu): W_ = [V[0] + (V[1] - V[0]) * t_ / nu, V[0] + (V[1] - V[0]) * (t_ + 1) / nu, V[3] + (V[2] - V[3]) * (t_ + 1) / nu, V[3] + (V[2] - V[3]) * t_ / nu]; m.quad('vinyl', *(W_ if f_ else W_[::-1]), uv=uv)
            for E_, he, sd in ((A_, ha, -1), (B_, hb, 1)):
                T = np.concatenate([[q3(E_, he), q3(E_ + nn_ * x0, he + y0), q3(E_ + nn_ * x1, he + y2)] for (x0, y0), (x1, y2) in zip(ar_, ar_[1:])]); d_ = (B_ - A_) * sd; n_ = np.cross(T[1] - T[0], T[2] - T[0]); m.tri('vinyl', T if n_[0] * d_[0] + n_[2] * d_[1] > 0 else T[::-1], uv=np.tile([[.5, .5], [.52, .5], [.5, .52]], (8, 1)))
    for g_, s_ in zip(SG, ST):                         # 지상 역의 위층 창: 밤에 환함
        g_ = int(g_)
        if K[g_] >= 2 or tuple((P[g_] // 512).astype(int)) != tuple(c): continue
        d_ = D[g_] / np.hypot(*D[g_]); nv = np.array([-d_[1], d_[0]]); w_ = max(LAY[s_[4]][0][-1] + 2.8, 19.48) + 4.47
        for zc in (-40, 40):
            for z0, x0, x1 in [(zc + e * 15.47, -w_, w_) for e in (-1, 1)]:
                for k_ in range(18): u0, u1 = x0 + (x1 - x0) * (k_ + .06) / 18, x0 + (x1 - x0) * (k_ + .94) / 18; V = [q3(P[g_] + d_ * z0 + nv * u, H[g_] + y_) for u, y_ in ((u0, 7.9), (u1, 7.9), (u1, 11.3), (u0, 11.3))]; n_ = np.cross(V[1] - V[0], V[2] - V[0]); f_ = (n_[0] * d_[0] + n_[2] * d_[1]) * (z0 - zc) > 0; L_.quad('hall', *(V if f_ else V[::-1]))
            for x0 in (-w_, w_):
                for k_ in range(10): u0, u1 = zc - 15.4 + 3.08 * (k_ + .05), zc - 15.4 + 3.08 * (k_ + .95); V = [q3(P[g_] + d_ * u + nv * x0, H[g_] + y_) for u, y_ in ((u0, 7.9), (u1, 7.9), (u1, 11.3), (u0, 11.3))]; n_ = np.cross(V[1] - V[0], V[2] - V[0]); f_ = (n_[0] * nv[0] + n_[2] * nv[1]) * x0 > 0; L_.quad('hall', *(V if f_ else V[::-1]))
    box_ = sg.box(c[0] * 512, c[1] * 512, c[0] * 512 + 512, c[1] * 512 + 512)
    for k in ws:
        g, w = water[k]
        if w == 0:
            g = g.intersection(box_)
            for po in shapely.get_parts(g):
                if po.geom_type == 'Polygon' and po.area > 4: lv = float(np.percentile(hm(H2, np.array(water[k][0].exterior.coords if water[k][0].geom_type == 'Polygon' else po.exterior.coords)), 15)) - .35; T = np.concatenate([t if cr(t) < 0 else t[::-1] for t in (np.array(t.exterior.coords)[:3] for t in shapely.get_parts(shapely.constrained_delaunay_triangles(po)))]); m.tri('water', np.c_[T[:, 0] - O[0], np.full(len(T), lv), T[:, 1] - O[2]])
        else:
            n = max(2, int(g.length / 10)); q = np.array([g.interpolate(t, True).coords[0] for t in np.linspace(0, 1, n)]); t = np.gradient(q, axis=0); t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-6); nn = np.stack([-t[:, 1], t[:, 0]], 1); y = nd.minimum_filter1d(nd.gaussian_filter1d(hf(q), 2, mode='nearest'), 3) + (.75 if w > 10 else .4)
            for a in range(n - 1):
                if box_.contains(sg.Point(q[a])): V = [q3(q[a] - nn[a] * w / 2, y[a]), q3(q[a] + nn[a] * w / 2, y[a]), q3(q[a + 1] + nn[a + 1] * w / 2, y[a + 1]), q3(q[a + 1] - nn[a + 1] * w / 2, y[a + 1])]; nr = np.cross(V[1] - V[0], V[2] - V[0]); m.quad('water', *(V if nr[1] > 0 else V[::-1]))
    both(m, ('conc', 'deck', 'gut')); both(E_M, ('line', 'rail', 'gut')); fuse(m, ['lane', 'gold', 'dirt', 'conc', 'deck', 'gut', 'mud', 'tc0', 'tc1', 'tc2'], I + 'f_pal.png', rough=.9); fuse(E_M, FINE, I + 'f_pal.png'); fuse(L_, ['warm', 'cool', 'hall'], I + 'f_pal.png', glow=1.3); fuse(L_, ['amb', 'red'], I + 'f_pal.png', 'pal2', glow=2.6); dt_ = len(E_M.m['pal'][0]) + len(E_M.m['sg'][0]) > 0
    if dt_: E_M.save(f'{R}/models/gd/d_{c[0]}_{c[1]}.glb')
    n = m.save(f'{R}/models/gd/g_{c[0]}_{c[1]}.glb'); lt = any(v[0] for v in L_.m.values())
    if lt: L_.save(f'{R}/models/gd/n_{c[0]}_{c[1]}.glb')
    return n, int(lt) + 2 * int(dt_)
if __name__ == '__main__':
    os.makedirs(R + '/models/gd', exist_ok=True); [os.remove(f) for f in glob.glob(R + '/models/gd/[gnd]_*.glb')]
    with cf.ProcessPoolExecutor(4) as ex: tri, lit = map(list, zip(*ex.map(cell, ck, chunksize=2)))
    out = lambda n, d: json.dump(d, open(f'{R}/data/{n}.json', 'w'))
    out('land', [v for c in ck for v in (int(c[0]), int(c[1]))]); out('gates', gates); out('lit', lit)
    # 나무를 치울 원: 선로 · 길 · 건물 (숲 비탈에 저절로 심기는 먼 나무만 문제이므로 가파른 곳과 숲 언저리만)
    sl = np.hypot(*np.gradient(HF, CELL)); steep = nd.maximum_filter(sl, 5) > .1; at = lambda a, p: a[np.clip(((p[:, 1] - Z0) / CELL).astype(int), 0, nz - 1), np.clip(((p[:, 0] - X0) / CELL).astype(int), 0, nx - 1)]
    clr = [(P[i, 0], P[i, 1], W[i] + (9 if K[i] < 2 else 25)) for i in range(G0 - 705, NM) if K[i] < 2 or i % 2 == 0]      # 굴 자리는 파낸 비탈의 나무가 굴 안으로 들어오지 않게 넓게
    for r in RD: q = r['p'][::2]; k = at(steep, q); clr += [(*p, r['w'] / 2 + 5) for p in q[k]]
    for b in BL:
        if at(steep, b[5][None])[0]: clr.append((*b[5], np.sqrt(b[0].area) * .75 + 3))
    out('clear', [round(float(v), 1) for q in clr for v in q])
    # 숲 무리 · 붓칠
    im = Image.new('L', (nx, nz), 0); [raster([np.array(b[0].exterior.coords)], 1, im) for b in BL]; [raster([np.array(z.exterior.coords)], 1, im) for z, _, _ in PAD]; bz = nd.binary_dilation(np.array(im) > 0, iterations=1) | (road_d < 5) | wm | (dr < W[ir] + np.where(K[ir] < 2, 10, 32)); st = 3; wd = []; pt = []
    for j in range(0, nz, st):
        for i in range(0, nx, st):
            if dr[j, i] > 620 or ir[j, i] < G0 - 40 or bz[j, i]: continue
            c = cv2[j, i]; x, z = gx[j, i] + rng.uniform(-8, 8), gz[j, i] + rng.uniform(-8, 8); u = rng.random()
            if c == 1: wd.append((x, z, 9 if u < .55 else 10))
            elif c == 2 or c == 0: wd.append((x, z, 11 if u < .5 else 9)) if u < .8 else None
            elif c in (4, 5, 3) and u < (.16 if c != 3 else .05): wd.append((x, z, 12))
    for i in range(G0 - 20, NM - 1):                    # 깎은 비탈 · 울타리 밖의 덤불과 어린나무
        if K[i] >= 2: continue
        n_ = np.array([-D[i, 1], D[i, 0]]) / np.hypot(*D[i])
        for e in (-1, 1):
            for _ in range(3):
                o = W[i] + rng.uniform(7, 20); q = P[i] + n_ * e * o + D[i] / np.hypot(*D[i]) * rng.uniform(-5, 5); a, b = int(np.clip((q[1] - Z0) / CELL, 0, nz - 1)), int(np.clip((q[0] - X0) / CELL, 0, nx - 1)); u = rng.random()
                if road_d[a, b] < 6 or wm[a, b] or u > (.75 if sl[a, b] > .15 else .16): continue
                wd.append((*q, 11 if u < .12 and o > W[i] + 13 else 12))
    for j in range(0, nz, 6):
        for i in range(0, nx, 6):
            if dr[j, i] < 1500 and ir[j, i] > G0 - 60:
                if cv2[j, i] == 1 and sl[j, i] < .2: pt.append((gx[j, i], gz[j, i], 2))
                elif cv2[j, i] == 3 and dr[j, i] > NEAR_ - 10: pt.append((gx[j, i], gz[j, i], 3))
    def cells(a, n, s=256):
        a = np.array(a); k = np.floor(a[:, :2] / s).astype(int); o = np.lexsort((k[:, 1], k[:, 0])); a, k = a[o], k[o]; e = np.flatnonzero(np.r_[True, (np.diff(k, axis=0) != 0).any(1), True]); out(n, [v for x, z, t in a for v in (round(float(x), 1), round(float(z), 1), int(t))]); out(n + '_c', [v for p, q in zip(e, e[1:]) for v in ((int(k[p, 0]) + .5) * s, (int(k[p, 1]) + .5) * s, int(p) + 1, int(q) + 1)])
    cells(wd, 'wood'); cells(pt, 'paint', 512)
    # 길을 다니는 차: 큰길의 가운데 줄 (x, y, z) · 가까운 자리를 노선 번호 순으로
    cr_, ps_ = [], []
    for r in RD:
        if r['c'] not in ('motorway', 'trunk', 'primary', 'secondary') or RT_.query(r['p'])[0].min() > 380 or len(r['p']) < 12: continue
        y = level(r); L = np.r_[0, np.cumsum(np.hypot(*np.diff(r['p'], axis=0).T))]
        if L[-1] < 160: continue
        one = r['c'] in ('motorway', 'trunk'); u = np.arange(0, L[-1], 12.); q = np.stack([np.interp(u, L, v) for v in (r['p'][:, 0], y + .09, r['p'][:, 1])], 1); d, i = RT_.query(q[:, [0, 2]]); k = len(cr_) // 4 + 1; cr_ += [int(k), len(q), int(one), r['w'] / 2]; ps_.append(q)
    A_ = sorted((int(i), k + 1, j + 1) for k, q in enumerate(ps_) for j, (d, i) in enumerate(zip(*RT_.query(q[:, [0, 2]]))) if d < 420 and 2 < j < len(q) - 4 and K[i] < 2)
    n0 = np.cumsum([0] + [len(q) for q in ps_]); out('cars', [v for k in range(len(ps_)) for v in (int(n0[k]), len(ps_[k]), cr_[k * 4 + 2], cr_[k * 4 + 3])]); out('carp', [round(float(v), 2) for q in ps_ for p_ in q for v in p_]); out('cara', [v for a in A_ for v in a]); print('차가 다니는 길', len(ps_), '자리', len(A_))
    print('타일', len(tiles), '칸', len(ck), '삼각형', sum(tri), max(tri), '건물', len(BL), '길', len(RD), '논', len(PAD), '위로 넘는 길', len(lifts), '갱문', gates[::6], '치울 원', len(clr), '숲', len(wd), '붓', len(pt), '땅', HF.min().round(), HF.max().round(), 'MB', sum(os.path.getsize(f) for f in glob.glob(R + '/models/gd/*')) / 1e6)
