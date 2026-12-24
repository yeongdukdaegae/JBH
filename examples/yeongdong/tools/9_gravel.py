#!/usr/bin/env python3
"""9 단계 — 구내 자갈 바닥과 그 바깥의 나무 줄   (python3 tools/9_gravel.py · 8 단계 뒤 · 다시 돌려도 됨)
  엔진은 땅 그림을 거리에 따라 낮은 해상도로 뭉쳐 15 m 밖이 매끈한 회색 판으로 보임 → 땅과 똑같은 삼각형으로 4.5 cm 위에 자갈 면을 덮음
  자갈의 끝: 가장 바깥 선로에서 3.9 m 를 선로와 나란히 · 그 바깥 4 ~ 5 m 에 나무 줄 (느티 · 소나무 · 관목) 이 군데군데
  → models/sw/gv_<구역>.glb · data/yards.json 의 'gravel' · data/gravel.json 의 5 (칠) · 13 ~ 15 (나무)"""
import sys, os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geo import *
from glb import Mesh
import shapely
from shapely.geometry import LineString, Polygon, Point, box
from shapely.ops import unary_union
mv = np.load(os.path.join(OUT, 'move.npz')); MOVE.append((mv['q'], mv['v'])); b = np.load(os.path.join(OUT, 'baked.npz')); H, P, K, Z = b['H'], b['P'], b['K'], b['Z']; J = lambda n: os.path.join(PRJ, 'data', n); T = cKDTree(P); W0 = 3.9
def ht(q):                                                # 땅 높이 — 엔진과 같은 대각선으로 나눈 두 삼각형
    x, z = (q[:, 0] - GX0) / CELL, (q[:, 1] - GZ0) / CELL; j, i = np.floor(x + 1e-9).astype(int), np.floor(z + 1e-9).astype(int); u, v = x - j, z - i; a, b1, c1, d = H[i, j], H[i, j + 1], H[i + 1, j], H[i + 1, j + 1]
    return np.where(u + v <= 1, a + u * (b1 - a) + v * (c1 - a), d + (1 - u) * (c1 - d) + (1 - v) * (b1 - d))
# ── 자갈 바닥의 도형: 측선과 그 곁의 본선을 3.9 m 로 두르고, 나란한 선로 사이 (26 m 까지) 를 메움 — 메우는 것은 땅을 고른 자리만 (높이가 다른 선로 사이는 비탈 그대로)
y = np.array(json.load(open(J('yards.json')))).reshape(-1, 10); sd = y[y[:, 1] == 1][:, [2, 4]]; TS = cKDTree(sd); ln = []; MC = main_curve(P)
def runs(q, ok): e = np.flatnonzero(np.diff(np.r_[0, ok.astype(int), 0])); return [q[a:b_] for a, b_ in zip(e[::2], e[1::2]) if b_ - a > 3]
for q, m in rails(P):
    if m: continue
    q = np.concatenate([a + (b_ - a) * np.linspace(0, 1, max(2, int(np.hypot(*(b_ - a)) / 2) + 1))[:-1, None] for a, b_ in zip(q, q[1:])] + [q[-1:]]); ln += runs(q, (TS.query(q)[0] < 5.8) & (T.query(q)[0] < 90))
SL = unary_union([LineString(q) for q in ln]); tr = cKDTree(np.concatenate(ln)); km = K[np.round(np.clip(T.query(MC)[1], 0, len(K) - 1)).astype(int)]; mr = runs(MC, (tr.query(MC)[0] < 14) & (km == 0)); ML = unary_union([LineString(q) for q in mr])
G5 = np.load(os.path.join(OUT, 'gravel5.npy')); core = unary_union([SL.buffer(W0, cap_style='flat'), ML.buffer(W0, cap_style='flat')]); fill = core.buffer(9.2, join_style='mitre').buffer(-9.2, join_style='mitre').intersection(unary_union(shapely.points(G5).tolist()).buffer(9, 8)); R = core.union(fill).buffer(2.5).buffer(-5).buffer(2.5).union(core)
RW = {'motorway': 8, 'trunk': 7, 'primary': 6}; rl = [LineString(xz(l)) for n in ('p_road.geojson', 'p_lane.geojson') for f in feats(n) for l in (f['geometry']['coordinates'] if 'Multi' in f['geometry']['type'] else [f['geometry']['coordinates']]) if len(l) > 1]; rt = shapely.STRtree(rl); RU = unary_union([rl[k] for k in np.unique(rt.query(R.buffer(12)))]) ; R = R.difference(RU.buffer(2.6, cap_style='flat')).simplify(.06)
R = unary_union([Polygon(p.exterior, [h for h in p.interiors if Polygon(h).area > 260]) for p in getattr(R, 'geoms', [R]) if p.area > 60]); 
R = R.difference(unary_union([LineString(q) for q in (*ln, *mr) if len(q) > 1]).buffer(1.45, cap_style='flat')); R = unary_union([p for p in getattr(R, 'geoms', [R]) if p.area > 12]); R = R.simplify(.09); parts = [p for p in getattr(R, 'geoms', [R]) if p.geom_type == 'Polygon' and p.is_valid and p.area > 12]      # 선로 자리는 도려냄 (노반이 덮는 폭 안) → 자갈 면이 레일 · 침목을 덮을 수 없음
sd_ = y[y[:, 1] == json.load(open(J('yardkind.json'))).index('siding') + 1]; a_ = np.radians(sd_[:, 5]); tz_ = [np.c_[sd_[:, 2] + np.sin(a_) * f, sd_[:, 4] + np.cos(a_) * f, sd_[:, 3] - .03] for f in (-4., 0., 4.)]; u_ = np.clip(T.query(MC)[1], 1, len(P) - 2); tz_.append(np.c_[MC, Z[u_]][K[u_] != 2]); tz_ = np.concatenate(tz_); TZ_ = cKDTree(tz_[:, :2])      # 선로의 레일 높이
# ── 땅 삼각형마다 잘라 낸 자갈 면
RB_ = cKDTree(shapely.get_coordinates(shapely.segmentize(shapely.boundary(R), .7))); ptree = shapely.STRtree(parts); [shapely.prepare(p) for p in parts]
import collections; tri_ = collections.defaultdict(list)
for pi, p in enumerate(parts):
    x0, z0, x1, z1 = p.bounds; J0, J1, I0, I1 = int((x0 - GX0) // CELL), int((x1 - GX0) // CELL), int((z0 - GZ0) // CELL), int((z1 - GZ0) // CELL)
    jj, ii = [v.ravel() for v in np.meshgrid(np.arange(J0, J1 + 1), np.arange(I0, I1 + 1))]; X, Z_ = jj * CELL + GX0, ii * CELL + GZ0; bx = shapely.box(X, Z_, X + CELL, Z_ + CELL); hit = shapely.intersects(p, bx); X, Z_, bx = X[hit], Z_[hit], bx[hit]; inn = shapely.contains(p, bx)
    c = [np.c_[X + a * CELL, Z_ + e * CELL] for a, e in ((0, 0), (1, 0), (0, 1), (1, 1))]; A, B, C, D = [v[inn] for v in c]
    if len(A): t = np.stack([A, C, B, B, C, D], 1).reshape(-1, 3, 2); cg = T.query(t.mean(1))[1] // 100; [tri_[k].append(t[cg == k]) for k in np.unique(cg)]
    A, B, C, D = [v[~inn] for v in c]
    for s_ in ((A, C, B), (B, C, D)):
        for g in shapely.intersection(p, shapely.polygons(np.stack(s_, 1))):
            for u in getattr(g, 'geoms', [g]):
                if u.geom_type != 'Polygon' or u.area < .02: continue
                t = np.array([np.array(v.exterior.coords)[:3] for v in shapely.constrained_delaunay_triangles(u).geoms])
                e1, e2 = t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]; w = e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]; t[w > 0] = t[w > 0][:, ::-1]; tri_[int(T.query(t[0].mean(0))[1]) // 100].append(t)
kind = json.load(open(J('yardkind.json'))); 'gravel' in kind or kind.append('gravel'); kn = kind.index('gravel') + 1; y = y[y[:, 1] != kn]; out = []; big_ = nt = 0; img = lambda n: os.path.join(PRJ, 'images', n); import glob; [os.remove(f) for f in glob.glob(os.path.join(PRJ, 'models', 'sw', 'gv_*.glb'))]
for k in sorted(tri_):
    t = np.concatenate(tri_[k]); c = t.mean(1, keepdims=True); fl = t.reshape(-1, 2); h = ht((t * .9999 + c * .0001).reshape(-1, 2)) + .045 + .09 * np.clip(RB_.query(fl)[0] / 2.5, 0, 1);      # 안쪽은 노반 윗면 5 cm 밑까지 · 가장자리는 땅에 붙임
    dz_, jz_ = TZ_.query(fl, distance_upper_bound=6); m_ = np.isfinite(dz_); h[m_] = np.minimum(h[m_], tz_[jz_[m_], 2] - .27 + np.maximum(dz_[m_] - 3.2, 0) * .5); t = np.c_[fl[:, 0], h, fl[:, 1]]; o = np.array([t[0, 0], h.min(), t[0, 2]]); uv = t[:, [0, 2]] / 10.5; uv -= np.floor(uv.min(0)); t = t - o
    n = np.cross(t[1::3] - t[0::3], t[2::3] - t[0::3]); l_ = np.linalg.norm(n, axis=1); ok = l_ > 1e-4; n = n[ok] / l_[ok, None]; assert n[:, 1].min() > 0, n[:, 1].min(); t, uv = t[np.repeat(ok, 3)], uv[np.repeat(ok, 3)]; nt += len(n)
    M = Mesh(); M.mat_('gravel', '#cfc7bb', 0, 1., img('pbr/gravel_c.jpg'), nrm=img('pbr/gravel_n.jpg')); M.tri('gravel', t, np.tile([0., 1., 0.], (len(t), 1)), uv); f = os.path.join(PRJ, 'models', 'sw', f'gv_{k}.glb'); M.save(f); big_ += os.path.getsize(f); out.append([k, kn, *o, 0, 1, 1, 0, 0])
y = np.concatenate([y, np.array(out, float)]); y = y[np.argsort(y[:, 0], kind='stable')]; json.dump([round(float(v), 2) for v in y.ravel()], open(J('yards.json'), 'w'), separators=(',', ':')); json.dump(kind, open(J('yardkind.json'), 'w'))
print('자갈 면', len(out), '구역 ·', nt, '삼각형 · %.1f ha · %.1f MB' % (R.area / 1e4, big_ / 1e6))
# ── 땅 칠: 안쪽에만 (붓 반지름 9 m 가 자갈 면 밖으로 번지지 않게)
In = R.buffer(-6); q = np.concatenate([np.stack(np.meshgrid(np.arange(p.bounds[0], p.bounds[2], 6), np.arange(p.bounds[1], p.bounds[3], 6)), -1).reshape(-1, 2) for p in parts]); q = q[shapely.contains_xy(In, q)]; add = [(*a, 5) for a in q]
# ── 나무 줄: 자갈 끝에서 4.6 m 밖 · 5 ~ 8 m 간격 · 줄이 이어지다 끊기다 함
rg = np.random.default_rng(12); rail = cKDTree(np.concatenate([MC, *ln])); poly = lambda n, w: [shapely.geometry.shape(f['geometry']) for f in feats(n)]; blk = [Polygon(xz(r)).buffer(3.5) for n in ('p_bld.geojson', 'p_platform.geojson', 'p_water.geojson') for f in feats(n) for r in ([f['geometry']['coordinates'][0]] if f['geometry']['type'] == 'Polygon' else [v[0] for v in f['geometry']['coordinates']] if f['geometry']['type'] == 'MultiPolygon' else []) if len(r) > 3]; bt = shapely.STRtree(blk)
HS = np.array(json.load(open(J('houses.json'))), dtype=object).reshape(-1, 9)[:, [1, 3]].astype(float); hs = cKDTree(HS); st = cKDTree(y[np.isin(y[:, 1], [kind.index(n) + 1 for n in kind if n.startswith('st_') or n in ('footbridge', 'coal', 'cement', 'signal', 'gate')])][:, [2, 4]]); row = []; seen = np.zeros((0, 2))
for p in getattr(R.buffer(4.6), 'geoms', [R.buffer(4.6)]):
    L = p.exterior; s = 0.; on = True; left = rg.uniform(40, 120)
    while s < L.length:
        g = rg.uniform(5, 8); s += g; left -= g
        if left < 0: on = not on; left = rg.uniform(50, 170) if on else rg.uniform(25, 70)
        c = np.array(L.interpolate(s).coords[0]) + rg.uniform(-.7, .7, 2); i = T.query(c)[1]; m = np.mod(c, 1024)
        if not on or rail.query(c)[0] < 7.2 or K[i] == 2 or hs.query(c)[0] < 9 or st.query(c)[0] < 14 or (m < 2.6).any() or (m > 1021.4).any() or ht(c[None])[0] < SEA + 1.5: continue
        pt = Point(c)
        if len(rt.query(pt.buffer(4.5), predicate='intersects')) or len(bt.query(pt, predicate='intersects')): continue
        gz = np.ptp(ht(c + np.array([[-3, 0], [3, 0], [0, -3], [0, 3]])))
        if gz > 5: continue
        row.append((*c, 15 if rg.random() < .3 else 14 if np.sin(s / 90 + i) > .35 else 13))
PK_ = unary_union(PARK); shapely.prepare(PK_); row = [r for r in row if not PK_.contains(Point(r[:2]))]; gt_ = np.load(os.path.join(OUT, 'gntree.npy')); row += [(*v, 13 if rg.random() < .8 else 14) for v in gt_ if hs.query(v)[0] > 6 and rail.query(v)[0] > 7 and not len(bt.query(Point(v), predicate='intersects'))]      # 강릉역 둘레
# ── 보도블록 위의 나무: 흙을 채운 네모 화분 자리에만 — 길가의 가로수 (15 ~ 19 m 간격) 와 위의 나무 줄
TW = shapely.from_wkt(open(os.path.join(OUT, 'town.wkt')).read()); shapely.prepare(TW); RD_ = shapely.from_wkt(open(os.path.join(OUT, 'roads.wkt')).read()); shapely.prepare(RD_); n1 = len(row); row = [tuple(np.round(r[:2])) + (r[2],) for r in row]; have = []
NRW = unary_union([p for p in getattr(TW, 'geoms', [TW])]).intersection(shapely.LineString(P[::6]).buffer(240)); E_ = shapely.intersection(RD_, NRW.envelope).buffer(1.5, join_style='mitre')
for p in getattr(E_, 'geoms', [E_]):
    if p.geom_type != 'Polygon': continue
    for L in (p.exterior, *p.interiors):
        s = rg.uniform(0, 12)
        while s < L.length:
            c = np.round(np.array(L.interpolate(s).coords[0])); s += rg.uniform(15, 19); d_, i = T.query(c); m = np.mod(c, 1024)
            if d_ > 230 or K[i] == 2 or rail.query(c)[0] < 8 or (m < 2.6).any() or (m > 1021.4).any() or hs.query(c)[0] < 7 or st.query(c)[0] < 9: continue
            q_ = Point(c)
            if not TW.contains(q_) or PK_.contains(q_) or RD_.distance(q_) < .95 or len(bt.query(q_, predicate='intersects')) or (have and min(np.hypot(c[0] - a, c[1] - b_) for a, b_ in have[-60:]) < 9): continue
            have.append(tuple(c)); row.append((*c, 13))
pit = collections.defaultdict(list); [pit[int(T.query(r[:2])[1]) // 100].append(r[:2]) for r in row if TW.contains(Point(r[:2])) and not GN_LAWN.contains(Point(r[:2]))]; 'pit' in kind or kind.append('pit'); kp = kind.index('pit') + 1; y = y[y[:, 1] != kp]; out = []; [os.remove(f) for f in glob.glob(os.path.join(PRJ, 'models', 'sw', 'pt_*.glb'))]
for k in sorted(pit):
    q = np.array(pit[k], float); h = np.max([ht(q + [a, b_]) for a in (-.8, .8) for b_ in (-.8, .8)], 0) + .06; o = np.array([q[0, 0], h.min(), q[0, 1]]); M = Mesh(); M.mat_('kerb', '#b7b3a9', 0, .9); M.mat_('soil', '#5b4a37', 0, 1.)
    for (x, z), v in zip(q, h):
        c = np.array([x, v, z]) - o
        cr = [(-1, 1), (1, 1), (1, -1), (-1, -1)]         # 화분 턱: 바깥 네 면과 윗면만
        for (a, b_), (d_, e_) in zip(cr, cr[1:] + cr[:1]): V_ = lambda x_, z_, s_, h_: c + [x_ * s_, h_, z_ * s_]; M.quad('kerb', V_(a, b_, .88, -.2), V_(d_, e_, .88, -.2), V_(d_, e_, .88, .1), V_(a, b_, .88, .1)); M.quad('kerb', V_(a, b_, .88, .1), V_(d_, e_, .88, .1), V_(d_, e_, .72, .1), V_(a, b_, .72, .1))
        M.quad('soil', c + [-.72, .04, .72], c + [.72, .04, .72], c + [.72, .04, -.72], c + [-.72, .04, -.72])
    M.save(os.path.join(PRJ, 'models', 'sw', f'pt_{k}.glb')); out.append([k, kp, *o, 0, 1, 1, 0, 0])
y = np.concatenate([y, np.array(out, float)]); y = y[np.argsort(y[:, 0], kind='stable')]; json.dump([round(float(v), 2) for v in y.ravel()], open(J('yards.json'), 'w'), separators=(',', ':')); json.dump(kind, open(J('yardkind.json'), 'w')); print('가로수', len(row) - n1, '· 화분 자리', sum(len(v) for v in pit.values()))
f = J('gravel.json'); g = np.array(json.load(open(f))).reshape(-1, 3); g = g[(g[:, 2] != 5) & ((g[:, 2] < 13) | (g[:, 2] == 16))]; g = np.unique(np.concatenate([g, np.round(np.array(add + row)).astype(int)]), axis=0); cx = np.floor(g[:, :2] / 512).astype(int); g, cx = [v[np.lexsort((g[:, 1], g[:, 0], -g[:, 2], cx[:, 1], cx[:, 0]))] for v in (g, cx)]; u, s_ = np.unique(cx, axis=0, return_index=True); en = np.r_[s_[1:], len(g)]
json.dump(g.ravel().tolist(), open(f, 'w'), separators=(',', ':')); json.dump([int(v) for a, b0, e in zip(u, s_, en) for v in (a[0] * 512 + 256, a[1] * 512 + 256, b0 + 1, e + 1)], open(J('gravel_c.json'), 'w'), separators=(',', ':'))
print('칠', len(add), '· 나무 줄', len(row), dict(collections.Counter(r[2] for r in row)))
