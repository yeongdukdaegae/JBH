#!/usr/bin/env python3
"""8 단계 — 지상 구간 (송동 남쪽 ~ 공도) 의 땅 · 길 · 건물 · 논 · 물 · 숲   (python3 -W ignore tools/8_land.py)
terrain/w_x_z.png (1024 m · 8 m 칸 · 16 비트) · models/gd/g_x_z.glb (512 m 칸: 길 · 건물 · 논 · 물) · models/gt_번호.glb (갱문) · data/land.json clear.json wood.json paint.json caves.json"""
from layout import *; from surface import kinds; from glb import Mesh; import shapely, shapely.geometry as sg, shapely.ops as so, scipy.ndimage as nd, concurrent.futures as cf, glob; from shapely.strtree import STRtree; from scipy.spatial import cKDTree; from PIL import Image, ImageDraw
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
# ── 땅 그림 ──
N_ = TILE // CELL; tiles = []; [os.remove(f) for f in glob.glob(R + '/terrain/w_*.png')]; os.makedirs(R + '/terrain', exist_ok=True); q_ = np.round(np.clip(HF, 0, HM - 1) / HM * 65535 / 4) * 4
for j in range(TZ1 - TZ0):
    for i in range(TX1 - TX0):
        c = np.array([(TX0 + i + .5) * TILE, (TZ0 + j + .5) * TILE])
        if RT_.query(c)[0] < 3000: Image.fromarray(q_[j * N_:j * N_ + N_ + 1, i * N_:i * N_ + N_ + 1].astype(np.uint16)).save(f'{R}/terrain/w_{TX0 + i}_{TZ0 + j}.png'); tiles.append((TX0 + i, TZ0 + j))
# ── 512 m 칸의 모델 ──
def split(polys): return polys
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
PAD = []; busy = so.unary_union([a.buffer(1.) for a, r in RL if near_line(r['p'], 560)] + [b[0].buffer(4) for b in BL if RT_.query(b[5])[0] < 560] + [g.buffer(w / 2 + 3) for g, w in water] + [MID.buffer(24)] + [sg.Point(P[i]).buffer(W[i] + 30) for i in range(max(G0 - 700, 0), NM) if K[i] >= 2]); shapely.prepare(busy)
for r in J('cover'):
    if r['c'] != 'crop': continue
    pol = sg.Polygon(geo(r['g'])[0]).buffer(0).intersection(MID.buffer(520))
    for po in shapely.get_parts(pol):
        if po.geom_type != 'Polygon' or po.area < 900: continue
        e = np.array(po.minimum_rotated_rectangle.exterior.coords); u = e[1] - e[0]; th = np.arctan2(u[1], u[0]) + rng.normal(0, .02); c, s = np.cos(th), np.sin(th); M_ = np.array([[c, s], [-s, c]]); q = np.array(po.exterior.coords) @ M_.T; a, b = q.min(0), q.max(0); y = a[1]
        while y < b[1]:
            dy = rng.uniform(20, 30); x = a[0] - rng.uniform(0, 30)
            while x < b[0]:
                dx = rng.uniform(48, 92); bx_ = sg.Polygon(np.array([[x, y], [x + dx - 1.3, y], [x + dx - 1.3, y + dy - 1.3], [x, y + dy - 1.3]]) @ M_); x += dx
                k = po.intersection(bx_)
                if k.area < 120: continue
                k = k.difference(busy)
                for z in shapely.get_parts(k):
                    if z.geom_type == 'Polygon' and z.area > 110:
                        z = z.simplify(.8).buffer(0); h = hf(np.array(z.exterior.coords))
                        if z.geom_type == 'Polygon' and np.ptp(h) < 2.6: PAD.append((z, rng.choice(4, p=[.4, .3, .18, .12]), th))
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
CEL = {}
for k, b in enumerate(BL): CEL.setdefault(tuple((b[5] // 512).astype(int)), ([], [], [], []))[0].append(k)
for k, r in enumerate(RD): CEL.setdefault(tuple((r['p'].mean(0) // 512).astype(int)), ([], [], [], []))[1].append(k)
for k, r in enumerate(PAD): CEL.setdefault(tuple((np.array(r[0].centroid.coords[0]) // 512).astype(int)), ([], [], [], []))[2].append(k)
for k, (g, w) in enumerate(water):
    for c in {tuple((np.array(q) // 512).astype(int)) for p in shapely.get_parts(g) for q in (p.coords if p.geom_type == 'LineString' else p.exterior.coords)}:
        if RT_.query((np.array(c) + .5) * 512)[0] < 1500: CEL.setdefault(c, ([], [], [], []))[3].append(k)
ck = sorted(c for c in CEL if RT_.query((np.array(c) + .5) * 512)[0] < 1500)
def cell(c):
    bs, rs, ps, ws = CEL[c]; O = np.array([(c[0] + .5) * 512, 0, (c[1] + .5) * 512]); m = Mesh(); q3 = lambda p, y: np.array([p[0] - O[0], y, p[1] - O[2]])
    m.mat_('road', '#a3a6a9', 0, .9, I + 'road.jpg', scale=9, plain=True); m.mat_('lane', '#d8d6cc', 0, .8); m.mat_('gold', '#c79a2e', 0, .8); m.mat_('dirt', '#8f8468', 0, .95, plain=True); m.mat_('conc', '#c2bfb6', 0, .85, double=True); m.mat_('deck', '#a9a69e', 0, .85, double=True)
    for i, a in enumerate(('#5f7440', '#6c7b44', '#52683b', '#7b7a4e')): m.mat_(f'pad{i}', a, 0, .9)
    m.mat_('mud', '#8d8468', 0, .95); m.mat_('water', '#4f5f58', .15, .12)
    for n in ('apt', 'flat', 'office', 'shed'): [m.mat_(n + str(i), a, 0, .75, I + f'fc_{n}.jpg') for i, a in enumerate(('#ffffff', '#ece6da', '#dfe6ea', '#e8dccb'))]
    for i, a in enumerate(('#b5b8b8', '#7f8f86', '#8d7468', '#6f8296')): m.mat_(f'rf{i}', a, .05, .8)
    for k in rs:
        r = RD[k]; p, h, w = r['p'], r['h'], r['w'] / 2; t = np.gradient(p, axis=0); t /= np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-6); nn = np.stack([-t[:, 1], t[:, 0]], 1); mt = 'dirt' if r['c'] == 'track' else 'road'; dist = RT_.query(p)[0]; gi = RT_.query(p)[1]
        off = np.array([(r.get('cut') or r['c'] in MIN) and min(dist[a], dist[a + 1]) < W[gi[a]] + 3 and K[gi[a]] == 0 for a in range(len(p) - 1)])
        if off.any():
            e_ = np.flatnonzero(np.diff(np.r_[1, off.astype(int), 1])); runs = list(zip(e_[::2], e_[1::2]))
            for a0, a1 in runs:
                if a1 - a0 < 6: off[a0:a1] = True
        for a in range(len(p) - 1):
            if off[a]: continue
            if (r.get('cut') or r['c'] in MIN) and min(dist[a], dist[a + 1]) < W[gi[a]] + 3 and K[gi[a]] == 0: continue
            up = r['up'][a] and r['up'][a + 1]; E = [(p[a] + nn[a] * w * s, h[a]) for s in (-1, 1)] + [(p[a + 1] + nn[a + 1] * w * s, h[a + 1]) for s in (1, -1)]; y = [(z if up else max(z, float(hs(v)))) + .06 + .004 * (r['w'] % 7) for v, z in E]; V = [q3(v, yy) for (v, _), yy in zip(E, y)]; n = np.cross(V[1] - V[0], V[2] - V[0]); m.quad(mt, *(V if n[1] > 0 else V[::-1]))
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
    for k in bs:
        p, h, mt, y, col, _ = BL[k]; q = np.array(p.exterior.coords)[:-1]; q = q if sg.LinearRing(q).is_ccw else q[::-1]; q = q[::-1]; bay, fl = (48., 45.) if False else (24., 24.); fl = {'apt': 11.6, 'flat': 12.4, 'office': 14.4, 'shed': 10.}[mt]; bay = {'apt': 15., 'flat': 12., 'office': 18., 'shed': 24.}[mt]; n = f'{mt}{col}'; s = 0
        for a, b in zip(q, np.roll(q, -1, 0)):
            L = np.hypot(*(b - a)); nu = max(1, int(np.ceil(L / bay))); nv = max(1, int(np.ceil(h / fl)))
            for iu in range(nu):
                a_, b_ = a + (b - a) * iu / nu, a + (b - a) * (iu + 1) / nu; uu = L / nu / bay
                for iv in range(nv):
                    y0, y1 = y + h * iv / nv, y + h * (iv + 1) / nv; vv = h / nv / fl; V = [q3(a_, y0 - (1.5 if iv == 0 else 0)), q3(b_, y0 - (1.5 if iv == 0 else 0)), q3(b_, y1), q3(a_, y1)]; nr = np.cross(V[1] - V[0], V[2] - V[0]); d = np.array([b_[1] - a_[1], 0, -(b_[0] - a_[0])]); uv = ((0, 1), (uu, 1), (uu, 1 - vv), (0, 1 - vv)); m.quad(n, *V, uv=uv)
        T = [np.array(t.exterior.coords)[:3] for t in (shapely.get_parts(shapely.constrained_delaunay_triangles(p)))]; T = np.concatenate([t if cr(t) < 0 else t[::-1] for t in T]); m.tri(f'rf{col}', np.c_[T[:, 0] - O[0], np.full(len(T), y + h), T[:, 1] - O[2]])
    for k in ps:
        z, i, th = PAD[k]; v = drape(z, .10)
        if v is not None: m.tri(f'pad{i}' if i < 4 else 'mud', v - O)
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
    n = m.save(f'{R}/models/gd/g_{c[0]}_{c[1]}.glb'); return n
if __name__ == '__main__':
    os.makedirs(R + '/models/gd', exist_ok=True); [os.remove(f) for f in glob.glob(R + '/models/gd/g_*.glb')]
    with cf.ProcessPoolExecutor(4) as ex: tri = list(ex.map(cell, ck, chunksize=2))
    out = lambda n, d: json.dump(d, open(f'{R}/data/{n}.json', 'w'))
    out('land', [v for c in ck for v in (int(c[0]), int(c[1]))]); out('gates', gates)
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
            c = cov[j, i]; x, z = gx[j, i] + rng.uniform(-8, 8), gz[j, i] + rng.uniform(-8, 8); u = rng.random()
            if c == 1: wd.append((x, z, 9 if u < .55 else 10))
            elif c == 2 or c == 0: wd.append((x, z, 11 if u < .5 else 9)) if u < .8 else None
            elif c in (4, 5, 3) and u < (.16 if c != 3 else .05): wd.append((x, z, 12))
    for j in range(0, nz, 6):
        for i in range(0, nx, 6):
            if dr[j, i] < 1500 and ir[j, i] > G0 - 60:
                if cov[j, i] == 1 and sl[j, i] < .2: pt.append((gx[j, i], gz[j, i], 2))
                elif cov[j, i] == 3 and dr[j, i] > 480: pt.append((gx[j, i], gz[j, i], 3))
    def cells(a, n, s=256):
        a = np.array(a); k = np.floor(a[:, :2] / s).astype(int); o = np.lexsort((k[:, 1], k[:, 0])); a, k = a[o], k[o]; e = np.flatnonzero(np.r_[True, (np.diff(k, axis=0) != 0).any(1), True]); out(n, [v for x, z, t in a for v in (round(float(x), 1), round(float(z), 1), int(t))]); out(n + '_c', [v for p, q in zip(e, e[1:]) for v in ((int(k[p, 0]) + .5) * s, (int(k[p, 1]) + .5) * s, int(p) + 1, int(q) + 1)])
    cells(wd, 'wood'); cells(pt, 'paint', 512)
    print('타일', len(tiles), '칸', len(ck), '삼각형', sum(tri), max(tri), '건물', len(BL), '길', len(RD), '논', len(PAD), '위로 넘는 길', len(lifts), '갱문', gates[::6], '치울 원', len(clr), '숲', len(wd), '붓', len(pt), '땅', HF.min().round(), HF.max().round(), 'MB', sum(os.path.getsize(f) for f in glob.glob(R + '/models/gd/*')) / 1e6)
