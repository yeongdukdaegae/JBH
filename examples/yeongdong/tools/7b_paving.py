#!/usr/bin/env python3
"""7b 단계 — 시가지의 보도블록   (python3 tools/7b_paving.py · 7 단계 뒤 · 8 단계 앞)
  건물이 빽빽이 모인 곳 (영주 · 봉화 · 동해 · 묵호 · 강릉 …) 의 풀밭을 네모난 보도블록 바닥으로 덮음 — 길 · 논밭 · 선로 · 물은 뺌
  선로 230 m 안 = 땅 삼각형마다 잘라 얹은 면 (models/sw/pv_<구역>.glb) · 그 밖 = 회색 칠 (data/gravel.json 의 16) · build/town.wkt = 시가지 (나무를 드물게)"""
import sys, os, glob, collections; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geo import *
from glb import Mesh
import shapely
from shapely.geometry import Polygon, LineString
from shapely.ops import unary_union
from PIL import Image
J = lambda n: os.path.join(PRJ, 'data', n); b = np.load(os.path.join(OUT, 'baked.npz')); H, P, K = b['H'], b['P'], b['K']; mv = np.load(os.path.join(OUT, 'move.npz')); MOVE.append((mv['q'], mv['v'])); T = cKDTree(P)
# ── 그림: 8 m = 1024 점 · 20 × 10 cm 블록을 반 장씩 어긋나게 · 회색 바탕에 붉은 장을 띠로
def nz(n, s, seed): v = nd.gaussian_filter(np.random.default_rng(seed).normal(size=(n, n)), s, mode='wrap'); return v / v.std()
n = 1024; y, x = np.mgrid[0:n, 0:n]; ro = (y * 80 // n); xx = (x * 40 / n + .5 * (ro % 2)) % 40; co = xx.astype(int); fx, fy = xx - co, (y * 80 / n) % 1; r = np.random.default_rng(5); tone = r.normal(0, 7, (80, 40))[ro, co]
base = np.where(((ro % 40 < 2) | (co % 20 == 0))[..., None], (150, 112, 98), np.where((r.random((80, 40)) < .12)[ro, co][..., None], (140, 138, 134), (168, 165, 158))).astype(float); jt = np.maximum(np.clip(1 - np.minimum(fx, 1 - fx) * 25.6 / 1.1, 0, 1), np.clip(1 - np.minimum(fy, 1 - fy) * 12.8 / 1.1, 0, 1))
a = base + (tone + 5 * nz(n, 60, 6) + 6 * nz(n, .8, 7) - 52 * jt - 12 * np.clip(nz(n, 26, 8) - 1, 0, 1.5))[..., None]; Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(os.path.join(PRJ, 'images', 'pbr', 'block.jpg'), quality=84)
h = -2.2 * jt + tone / 26 + .25 * nz(n, .9, 9); gx, gy = np.roll(h, -1, 1) - np.roll(h, 1, 1), np.roll(h, -1, 0) - np.roll(h, 1, 0); v = np.dstack([-gx * .5, gy * .5, np.ones_like(h)]); v /= np.linalg.norm(v, axis=2, keepdims=True); Image.fromarray(((v * .5 + .5) * 255).astype(np.uint8)).save(os.path.join(PRJ, 'images', 'pbr', 'block_n.jpg'), quality=84)
# ── 시가지: 건물 둘레를 합친 덩어리 가운데 집이 45 채 넘는 것
q = np.load(os.path.join(OUT, 'built.npz')); c, rr = q['c'], q['r']; k = T.query(c)[0] < 900; c, rr = c[k], rr[k]
U = shapely.simplify(unary_union(shapely.buffer(shapely.points(c), np.minimum(rr, 22) + 9, quad_segs=2)), 1.5); parts = np.array(list(getattr(U, 'geoms', [U]))); tr = shapely.STRtree(shapely.points(c)); num = np.array([len(tr.query(p, 'contains')) for p in parts]); TW = unary_union(parts[num > 45]).buffer(7).buffer(-7).simplify(1)
wkt = lambda n: shapely.from_wkt(open(os.path.join(OUT, n)).read()); rl = unary_union([LineString(v) for v, m in rails(P) if len(v) > 1] + [LineString(main_curve(P))]).buffer(4.6, quad_segs=2)
g5 = unary_union(shapely.buffer(shapely.points(np.load(os.path.join(OUT, 'gravel5.npy'))), 6, quad_segs=1)); wt = unary_union([shapely.make_valid(Polygon(xz(r_))).buffer(5) for f in feats('p_water.geojson') for r_ in ([f['geometry']['coordinates'][0]] if f['geometry']['type'] == 'Polygon' else [v[0] for v in f['geometry']['coordinates']]) if len(r_) > 3])
TW = TW.union(unary_union([GN_TOWN, GN_LAWN, *PARK, *GN_FILL])).difference(wt); open(os.path.join(OUT, 'town.wkt'), 'w').write(TW.wkt)
R = TW.difference(wkt('fields.wkt').buffer(1.5)).difference(unary_union([rl, g5])).difference(wkt('roads.wkt')).difference(unary_union([GN_LAWN, *PARK])); R = [p.simplify(.25) for p in getattr(R, 'geoms', [R]) if p.geom_type == 'Polygon' and p.area > 14]; print('시가지 덩어리', int((num > 45).sum()), '%.1f ha · 보도블록 %.1f ha' % (TW.area / 1e4, sum(p.area for p in R) / 1e4), flush=True)
# ── 땅 칸마다
R = np.array(R); shapely.prepare(R); st = shapely.STRtree(R); ij = []
for p in R:
    x0, z0, x1, z1 = p.bounds; jj, ii = [v.ravel() for v in np.meshgrid(np.arange(int((x0 - GX0) // CELL), int((x1 - GX0) // CELL) + 1), np.arange(int((z0 - GZ0) // CELL), int((z1 - GZ0) // CELL) + 1))]; ij.append(np.c_[ii, jj])
ij = np.unique(np.concatenate(ij), axis=0); X, Z_ = ij[:, 1] * CELL + GX0, ij[:, 0] * CELL + GZ0; cg = np.c_[X + CELL / 2, Z_ + CELL / 2]; dq, iq = T.query(cg); bx = shapely.box(X, Z_, X + CELL, Z_ + CELL)
inn = np.zeros(len(ij), bool); inn[st.query(shapely.points(cg), 'intersects')[0]] = True; b2 = ij // 2; ub, iv, nb = np.unique(b2[inn & (dq < 1900)], axis=0, return_inverse=True, return_counts=True); ub = ub[nb >= 3]; pts = np.c_[(ub[:, 1] * 2 + 1) * CELL + GX0, (ub[:, 0] * 2 + 1) * CELL + GZ0]      # 칠할 자리 (16 m 칸의 4 분의 3 이상이 보도블록)
gul = K[iq] == (2 if K.dtype.kind in 'iu' else 'T'); sel = (dq < 230) & ~gul; ij, bx, X, Z_, iq = ij[sel], bx[sel], X[sel], Z_[sel], iq[sel]; whole = np.zeros(len(ij), bool); whole[st.query(bx, 'within')[0]] = True; tri = collections.defaultdict(list)
C4 = [np.c_[X + a * CELL, Z_ + e * CELL] for a, e in ((0, 0), (1, 0), (0, 1), (1, 1))]; hh = [H[ij[:, 0] + e, ij[:, 1] + a] for a, e in ((0, 0), (1, 0), (0, 1), (1, 1))]; seg = iq // 100
def emit(t, cell, up):                                                # t (n, 3, 2) · 칸 번호 · 위쪽 삼각형인가 → 높이 · 그림 자리
    u, v = (t[..., 0] - X[cell, None]) / CELL, (t[..., 1] - Z_[cell, None]) / CELL; a, b1, c1, d1 = [w[cell, None] for w in hh]; y_ = np.where(up[:, None], a + u * (b1 - a) + v * (c1 - a), d1 + (1 - u) * (c1 - d1) + (1 - v) * (b1 - d1)) + .1
    for s_ in np.unique(seg[cell]): m = seg[cell] == s_; tri[s_].append(np.dstack([t[m, :, 0], y_[m], t[m, :, 1], u[m].clip(0, 1), v[m].clip(0, 1)]))
w = np.flatnonzero(whole); A, B_, C_, D_ = [v[w] for v in C4]
emit(np.stack([A, C_, B_], 1), w, np.ones(len(w), bool)); emit(np.stack([B_, C_, D_], 1), w, np.zeros(len(w), bool))
w = np.flatnonzero(~whole)
for up, s3 in ((True, (0, 2, 1)), (False, (1, 2, 3))):
    tp = shapely.polygons(np.stack([C4[k][w] for k in s3], 1)); e, p = st.query(tp, 'intersects'); g, i1 = shapely.get_parts(shapely.intersection(tp[e], R[p]), return_index=True); m = (shapely.get_type_id(g) == 3) & (shapely.area(g) > .08); g, i1 = g[m], i1[m]; g, i2 = shapely.get_parts(shapely.constrained_delaunay_triangles(g), return_index=True); cell = w[e[i1[i2]]]
    t = shapely.get_coordinates(g).reshape(-1, 4, 2)[:, :3].copy(); e1, e2 = t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]; cr = e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]; t[cr > 0] = t[cr > 0][:, ::-1]; m = np.abs(cr) > .02; emit(t[m], cell[m], np.full(m.sum(), up))
kind = json.load(open(J('yardkind.json'))); 'pave' in kind or kind.append('pave'); kn = kind.index('pave') + 1; y = np.array(json.load(open(J('yards.json')))).reshape(-1, 10); y = y[y[:, 1] != kn]; [os.remove(f) for f in glob.glob(os.path.join(PRJ, 'models', 'sw', 'pv_*.glb'))]; img = lambda n: os.path.join(PRJ, 'images', 'pbr', n); nt = sz = 0; out = []
for s_ in sorted(tri):
    t = np.concatenate(tri[s_]).reshape(-1, 5); o = np.array([t[0, 0], t[:, 1].min(), t[0, 2]]); M = Mesh(); M.mat_('pave', '#b4b0a8', 0, .95, img('block.jpg'), nrm=img('block_n.jpg')); M.tri('pave', t[:, :3] - o, np.tile([0., 1., 0.], (len(t), 1)), t[:, 3:]); f = os.path.join(PRJ, 'models', 'sw', f'pv_{s_}.glb'); M.save(f); sz += os.path.getsize(f); nt += len(t) // 3; out.append([s_, kn, *o, 0, 1, 1, 0, 0])
y = np.concatenate([y, np.array(out, float)]); y = y[np.argsort(y[:, 0], kind='stable')]; json.dump([round(float(v), 2) for v in y.ravel()], open(J('yards.json'), 'w'), separators=(',', ':')); json.dump(kind, open(J('yardkind.json'), 'w'))
f = J('gravel.json'); g = np.array(json.load(open(f))).reshape(-1, 3); g = np.concatenate([g[g[:, 2] != 16], np.c_[np.round(pts), np.full(len(pts), 16)].astype(int)]); json.dump(g.ravel().tolist(), open(f, 'w'), separators=(',', ':'))      # 칸 나누기는 8 · 9 단계가 다시 함
print('보도블록 면', len(out), '구역 ·', nt, '삼각형 · %.1f MB · 칠' % (sz / 1e6), len(pts))
