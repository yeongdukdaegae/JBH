#!/usr/bin/env python3
"""11 단계 — 강릉역 둘레의 주차장   (python3 tools/11_parking.py · 10 단계 뒤 · 다시 돌려도 됨)

윤곽 = geo.py 의 PARK (항공사진) · 아스팔트에 주차선 그림 (16 × 10 m 한 장을 이어 붙임) · 세워 둔 차는 절반쯤 → models/sw/pk_<구역>.glb"""
import sys, os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geo import *
from glb import Mesh
import glob, shapely
from shapely.geometry import Polygon, LineString, Point
from PIL import Image, ImageDraw, ImageFilter
mv = np.load(os.path.join(OUT, 'move.npz')); MOVE.append((mv['q'], mv['v'])); b = np.load(os.path.join(OUT, 'baked.npz')); P, Z, H = b['P'], b['Z'], b['H']; T = cKDTree(P); J = lambda n: os.path.join(PRJ, 'data', n); rg = np.random.default_rng(7)
# ── 그림: 가로 16 m = 주차 5 · 통로 6 · 주차 5 · 세로 10 m = 2.5 m 네 칸
w, h = 1024, 640; a = np.full((h, w), 112.); r = np.random.default_rng(3)
for s, k in ((1, 9), (3, 7), (24, 10), (70, 9)): n = nd.gaussian_filter(r.normal(size=(h, w)), s, mode='wrap'); a += n / n.std() * k * .6
im = Image.fromarray(np.dstack([a * 1., a * 1., a * .985]).clip(40, 200).astype(np.uint8)); d = ImageDraw.Draw(im); m = 64
for k in range(4):
    for x0, x1 in ((0, 5 * m), (11 * m, 16 * m)): d.rectangle((x0, k * 160, x1, k * 160 + 7), fill=(214, 213, 206))
d.rectangle((0, 0, 4, h), fill=(214, 213, 206)); d.rectangle((w - 4, 0, w, h), fill=(214, 213, 206)); im.filter(ImageFilter.GaussianBlur(.6)).save(os.path.join(PRJ, 'images', 'pbr', 'lot.jpg'), quality=88)
# ── 비울 곳: 길 · 선로 · 역사 앞마당 · 건물
y = np.array(json.load(open(J('yards.json')))).reshape(-1, 10); kind = json.load(open(J('yardkind.json'))); 'park' in kind or kind.append('park'); kn = kind.index('park') + 1; y = y[y[:, 1] != kn]
s_ = y[y[:, 1] == kind.index('st_gn') + 1][0]; g_ = np.array([s_[2], s_[4]]); a_ = np.radians(s_[5]); fw, sd_ = np.array([np.sin(a_), np.cos(a_)]), np.array([np.cos(a_), -np.sin(a_)]); near = lambda q: np.hypot(*(np.asarray(q) - g_).T).min() < 520
cut = [Polygon([g_ + sd_ * u + fw * v for u, v in ((-34, -13), (34, -13), (34, 34), (-34, 34))]), shapely.from_wkt(open(os.path.join(OUT, 'roads.wkt')).read()).buffer(1.2)] + [LineString(q).buffer(5.2) for q in [q for q, m_ in rails(P)] + [main_curve(P)] if len(q) > 1 and near(q)]
hs = np.array(json.load(open(J('houses.json'))), dtype=object).reshape(-1, 9); cut += [Point(float(v[1]), float(v[3])).buffer(8) for v in hs if near([[float(v[1]), float(v[3])]])]

for f in feats('p_foot.geojson'):
    g = f['geometry']; q = xz(g['coordinates'][0] if g['type'] == 'Polygon' else g['coordinates'][0][0])
    if len(q) > 3 and near(q) and LineString([(23908, -107626), (24481, -108210)]).distance(Point(q.mean(0))) > 16: cut.append(Polygon(q).buffer(1))
for v in json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'roofs.json')))['extra']:
    q = np.array(v).reshape(-1, 2)
    if near(q): cut.append(Polygon(q).buffer(1))
cut = shapely.unary_union([shapely.make_valid(c) for c in cut]); lots = [p for q in PARK for p in getattr(q.difference(cut), 'geoms', [q.difference(cut)]) if p.geom_type == 'Polygon' and p.area > 60]
def ht(q):
    x, z = (q[..., 0] - GX0) / CELL, (q[..., 1] - GZ0) / CELL; j, i = np.floor(x + 1e-9).astype(int), np.floor(z + 1e-9).astype(int); u, v = x - j, z - i; a, b1, c1, d_ = H[i, j], H[i, j + 1], H[i + 1, j], H[i + 1, j + 1]; return np.where(u + v <= 1, a + u * (b1 - a) + v * (c1 - a), d_ + (1 - u) * (c1 - d_) + (1 - v) * (b1 - d_))
MS, O = {}, {}; COL = [('w', '#dfe0de', 30), ('s', '#a9adb0', 28), ('k', '#23262a', 20), ('g', '#5c6268', 10), ('b', '#2f4668', 6), ('r', '#7d2a28', 6)]
def mesh(p):
    c = int(T.query(p)[1]) // 100
    if c not in MS: M = MS[c] = Mesh(); O[c] = np.array([p[0], float(ht(np.asarray(p, float))), p[1]]); M.mat_('lot', '#a9a8a4', 0, .95, os.path.join(PRJ, 'images', 'pbr', 'lot.jpg')); [M.mat_(n, c_, .3, .35) for n, c_, _ in COL]; M.mat_('glass', '#1c252b', .1, .15); M.mat_('tyre', '#17181a', 0, .9)
    return MS[c], O[c]
nt = nc = 0; area = 0.; pc = np.array([v[2] for v in COL]) / sum(v[2] for v in COL)
for p in lots:
    e = np.array(p.minimum_rotated_rectangle.exterior.coords); e0, e1 = e[1] - e[0], e[2] - e[1]; u = e0 if np.hypot(*e0) > np.hypot(*e1) else e1; u = u / np.hypot(*u); v = np.array([-u[1], u[0]]); o0 = np.array(p.centroid.coords[0]); area += p.area; shapely.prepare(p); M, O_ = mesh(o0)
    tw = lambda q: np.stack([(q - o0) @ v / 16, (q - o0) @ u / 10], -1)
    x0, z0, x1, z1 = p.bounds
    for j in range(int((x0 - GX0) // CELL), int((x1 - GX0) // CELL) + 1):
        for i in range(int((z0 - GZ0) // CELL), int((z1 - GZ0) // CELL) + 1):
            X, Q = j * CELL + GX0, i * CELL + GZ0
            for c3, hh in ((((X, Q), (X, Q + CELL), (X + CELL, Q)), (H[i, j], H[i + 1, j], H[i, j + 1])), (((X + CELL, Q), (X, Q + CELL), (X + CELL, Q + CELL)), (H[i, j + 1], H[i + 1, j], H[i + 1, j + 1]))):
                g = shapely.intersection(p, Polygon(c3))
                if g.is_empty: continue
                ab = np.linalg.solve(np.c_[np.array(c3), np.ones(3)], np.array(hh, float))
                for k in getattr(g, 'geoms', [g]):
                    if k.geom_type != 'Polygon' or k.area < .05: continue
                    for t_ in shapely.constrained_delaunay_triangles(k).geoms:
                        q = np.array(t_.exterior.coords)[:3]; a1, a2 = q[1] - q[0], q[2] - q[0]; q = q[::-1] if a1[0] * a2[1] - a1[1] * a2[0] > 0 else q; uv = tw(q); uv = uv - np.floor(uv.min(0)); M.tri('lot', np.c_[q[:, 0], q @ ab[:2] + ab[2] + .1, q[:, 1]] - O_, None, uv); nt += 1
    R = int(np.hypot(x1 - x0, z1 - z0) / 2) + 16                 # 차: 칸의 가운데 (통로를 보고 앞 · 뒤 섞임)
    for a in range(-R // 16 - 1, R // 16 + 2):
        for s, off in ((-1, 2.5), (1, 13.5)):
            for k in range(int(-R / 2.5) - 1, int(R / 2.5) + 2):
                if rg.random() > .5 + .3 * np.sin(k * .11 + a * 1.7): continue
                c = o0 + v * (a * 16 + off + rg.uniform(-.2, .2)) + u * (k * 2.5 + 1.25 + rg.uniform(-.1, .1)); bx = Polygon([c + v * i * 2.5 + u * j * 1.1 for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
                if not p.contains(bx): continue
                M, o = mesh(c); f = v * (1 if rg.random() < .5 else -1); sx = np.array([f[1], -f[0]]); hh = ht(np.array([c + f * 1.4, c - f * 1.4, c + sx * .8, c - sx * .8])); F = np.array([f[0] * 2.8, hh[0] - hh[1], f[1] * 2.8]); F /= np.linalg.norm(F); X_ = np.array([sx[0] * 1.6, hh[2] - hh[3], sx[1] * 1.6]); X_ -= F * (X_ @ F); X_ /= np.linalg.norm(X_); U = np.cross(F, X_); B = np.stack([X_, U, F], 1); c0 = np.array([c[0], hh.mean() + .1, c[1]]) - o; fp = lambda x, h_, z: c0 + B @ np.array([x, h_, z]); mt = COL[rg.choice(len(COL), p=pc)][0]; suv = rg.random() < .28; top = 1.72 if suv else 1.44; L = 2.2
                M.box(mt, fp(0, .62, 0), (1.76, .62, 2 * L), 'b', B); [M.box('tyre', fp(0, .3, z), (1.72, .6, .6), 't', B) for z in (-1.35, 1.35)]
                lo = [fp(x, .93, z) for x, z in ((-.84, -1.95 if suv else -1.6), (.84, -1.95 if suv else -1.6), (.84, 1.0), (-.84, 1.0))]; hi = [fp(x, top, z) for x, z in ((-.66, -1.6 if suv else -.95), (.66, -1.6 if suv else -.95), (.66, .25), (-.66, .25))]; mid = np.mean(lo + hi, 0)
                for i in range(4):
                    q = [lo[i], lo[(i + 1) % 4], hi[(i + 1) % 4], hi[i]]; M.quad('glass', *(q if np.cross(q[1] - q[0], q[2] - q[0]) @ (np.mean(q, 0) - mid) > 0 else q[::-1]))
                q = hi if np.cross(hi[1] - hi[0], hi[2] - hi[0]) @ U > 0 else hi[::-1]; M.quad(mt, *q); nc += 1
[os.remove(f) for f in glob.glob(os.path.join(PRJ, 'models', 'sw', 'pk_*.glb'))]; sz = 0
for c, M in MS.items(): f = os.path.join(PRJ, 'models', 'sw', f'pk_{c}.glb'); M.save(f); sz += os.path.getsize(f); y = np.concatenate([y, [[c, kn, *O[c], 0, 1, 1, 0, 0]]])
y = y[np.argsort(y[:, 0], kind='stable')]; json.dump([round(float(v), 2) for v in y.ravel()], open(J('yards.json'), 'w'), separators=(',', ':')); json.dump(kind, open(J('yardkind.json'), 'w'))
print('주차장 %.2f ha · %d 조각 · 차 %d · 구역 %s · %.1f MB' % (area / 1e4, nt, nc, sorted(MS), sz / 1e6))
