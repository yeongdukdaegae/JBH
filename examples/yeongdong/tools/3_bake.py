#!/usr/bin/env python3
"""3 단계 — 땅 · 노선 · 집 · 강 굽기   (python3 tools/3_bake.py · 필요: numpy scipy pillow osqp shapely)
  terrain/w_<x>_<z>.png 높이 타일 (16 비트) · data/route.json 노선 · data/stations.json 역 · data/houses.json 집 · models/water/*.glb 강"""
import glob, shapely, zlib, struct
from geo import *
from glb import Mesh
R = route(); T0 = GX0; HMAX = 1400.0
P = np.concatenate([R[k][0] for k in 'ABC']); Z = np.concatenate([R[k][1] for k in 'ABC']); K = np.concatenate([R[k][2] for k in 'ABC']).copy()
DUP = np.concatenate([np.zeros(len(R['A'][0]), bool), R['B'][3], R['C'][3]]); NA, NB, NC = (len(R[k][0]) for k in 'ABC'); OFF = {'A': 0, 'B': NA, 'C': NA + NB}
# ── 땅 ──
H = DEM + SEA; nz, nx = H.shape; X = GX0 + np.arange(nx) * CELL; ZZ = GZ0 + np.arange(nz) * CELL
km = np.arange(len(P)) * STEP / 1000
# 바다: 해안 가까이 해발 0.6 m 아래를 바닥으로 내림
seaz = ZZ < P[NA + NB + 4400][1]; m = (H < SEA + .6) & seaz[:, None]; H[m] = SEA + .6 - np.minimum((SEA + .6 - H[m]) * 9, 7)
# 굴: OSM 의 굴 구간 + 땅이 선로보다 15 m 넘게 높은 곳은 굴로 이어 붙임 (짧은 틈 메움)
over = dem(P) - Z; K[(K == '') & (nd.minimum_filter1d(over, 5) > 15)] = 'T'
for a in range(1, len(K) - 4):                       # 40 m 보다 짧은 틈은 굴로 이음
    if K[a - 1] == 'T' and K[a] == '' and 'T' in K[a:a + 4]: K[a] = 'T'
def runs(kind):
    e = np.flatnonzero(np.diff(np.r_[0, (K == kind).astype(int), 0])); return [(a, b - 1) for a, b in zip(e[::2], e[1::2])]
for a, b in runs('T'):
    if b - a < 3: K[a:b + 1] = ''
# ── 역 마당: 측선 (QGIS 60 m 버퍼 안의 선로) · 승강장 · 역사 자리 — 땅도 함께 평평하게 ──
ST = [('영주', 'A', .62, 0), ('문단', 'A', 9.7, 0), ('봉화', 'A', 15.4, 40), ('봉성', 'A', 26.4, 0), ('법전', 'A', 32.9, 0), ('춘양', 'A', 38.55, 40), ('녹동', 'A', 43.4, 0), ('임기', 'A', 48.25, 0), ('현동', 'A', 53.4, 30), ('분천', 'A', 59.98, 30), ('양원', 'A', 66.1, 0), ('승부', 'A', 69.83, 30),
      ('석포', 'A', 77.45, 40), ('동점', 'A', 83.5, 0), ('철암', 'A', 87.6, 60), ('백산', 'A', 92.15, 0), ('동백산', 'A', 93.95, 0), ('통리', 'A', 96.3, 60), ('심포리', 'A', 103.55, 0), ('흥전', 'A', NA * STEP / 1000 - .13, 45), ('나한정', 'B', NB * STEP / 1000 - .13, 45), ('도계', 'C', 3.87, 50),
      ('고사리', 'C', 8.6, 0), ('마차리', 'C', 13.8, 0), ('신기', 'C', 19.29, 30), ('미로', 'C', 29.0, 0), ('도경리', 'C', 32.8, 0), ('동해', 'C', 40.25, 60), ('묵호', 'C', 46.24, 45), ('옥계', 'C', 58.8, 0), ('정동진', 'C', 68.92, 60), ('안인', 'C', 76.3, 0), ('강릉', 'C', NC * STEP / 1000 - .25, 999)]
tP = cKDTree(P); raw_ = [xz(c) for f in feats('p_rail.geojson') for c in (f['geometry']['coordinates'] if f['geometry']['type'].startswith('Multi') else [f['geometry']['coordinates']])]
hdg = np.concatenate([np.degrees(np.arctan2(*np.gradient(R[k][0], axis=0).T)) for k in 'ABC']); yard, YP, YZ = [], [], []
for si, (nme, l, k_, w_) in enumerate(ST):
    g0 = OFF[l] + int(k_ * 100); o0 = OFF[l]; o1 = o0 + {'A': NA, 'B': NB, 'C': NC}[l]; near_ = []; done = []
    u = lambda i: np.array([np.cos(np.radians(hdg[i])), -np.sin(np.radians(hdg[i]))])
    for q in raw_:
        if len(q) < 2 or np.hypot(*(q - P[g0]).T).min() > 700: continue
        d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]
        for t in np.arange(5, d[-1] - 4, 10.0):
            p, p2 = [np.array([np.interp(t + e, d, q[:, j]) for j in (0, 1)]) for e in (-1, 1)]; m = (p + p2) / 2; i0, i1 = max(o0, g0 - 60), min(o1, g0 + 60); i = i0 + int(np.argmin(np.hypot(*(P[i0:i1] - m).T))); di = tP.query(m)[0]
            off = float((m - P[i]) @ u(i))
            if i in (i0, i1 - 1) or di < 2.4 or abs(off) > 48 or K[i] in 'BT' and K[i] or (done and np.hypot(*(np.array(done) - m).T).min() < 2.2): continue
            done.append(m); near_.append((i, off)); yard.append([si + 1, 1, m[0], Z[i], m[1], np.degrees(np.arctan2(*(p2 - p)))]); YP.append(m); YZ.append(Z[i])
    c = [o for i, o in near_ if abs(i - g0) < 9]; s1 = [o for o in c if o > 0]; s2 = [-o for o in c if o < 0]
    sd, base = (1, 0) if not [o for o in s1 if o < 9] else (-1, 0) if not [o for o in s2 if o < 9] else (1, max(s1)) if len(s1) <= len(s2) else (-1, max(s2))
    n_ = 6 if w_ == 0 else 10
    for i in range(max(o0 + 1, g0 - n_), min(o1 - 1, g0 + n_)):
        if K[i]: continue
        m = P[i] + u(i) * sd * (base + 3.75); yard.append([si + 1, 2, m[0], Z[i], m[1], hdg[i] + (0 if sd > 0 else 180)])
        for e in (3, 10, 17): YP.append(P[i] + u(i) * sd * (base + e)); YZ.append(Z[i])
    for ty, e, i, yw in ((3, 13.5, g0, 90), (4, 5.2, g0 + 3, 90)): i = min(max(i, o0), o1 - 1); m = P[i] + u(i) * sd * (base + e); yard.append([si + 1, ty, m[0], Z[i], m[1], hdg[i] + yw])
up = np.full(H.shape, 1e9, np.float32); lo = np.full(H.shape, -1e9, np.float32); band = np.zeros(H.shape, bool); W = 15; ox, oz = np.meshgrid(np.arange(-W, W + 1), np.arange(-W, W + 1))
deep = np.zeros(len(K), bool)
for a, b in runs('T'): deep[a + 2:b - 1] = True      # 갱문에서 20 m 안쪽부터 산을 덮음 (갱문 앞이 흙에 막히지 않게)
PQ = np.concatenate([P, YP]); ZQ = np.r_[Z, YZ]; KQ = np.r_[K, [''] * len(YP)]; dq = np.r_[deep, np.zeros(len(YP), bool)]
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
from PIL import Image, ImageDraw
im = Image.new('1', (nx, nz)); dr = ImageDraw.Draw(im); px = lambda c: [((a - E0 - GX0) / CELL, (N0 - b - GZ0) / CELL) for a, b in c]
for f in feats('p_water.geojson'):
    g = f['geometry']
    for pol in (g['coordinates'] if g['type'] == 'MultiPolygon' else [g['coordinates']]):
        dr.polygon(px([q[:2] for q in pol[0]]), fill=1)
        for h in pol[1:]: dr.polygon(px([q[:2] for q in h]), fill=0)
wm = np.array(im); del im
raw = np.where(wm, np.minimum(DEM + SEA, up - 3), 0).astype(np.float32); s1, s2 = nd.gaussian_filter(raw, 7), nd.gaussian_filter(wm.astype(np.float32), 7)
ext = nd.binary_dilation(wm, iterations=2); LV = np.where(ext, s1 / np.maximum(s2, 1e-6), 0) - 1.2; LV = np.minimum(LV, up - 2.2)
H = np.where(wm & (H < bed.max() + 1e3), np.minimum(H, np.maximum(LV - 1.6, 0)), H)
tr = cKDTree(P[K == '']); ii = np.argwhere(ext & band)                 # 선로 둑이 물에 잠기지 않게
if len(ii):
    d, j = tr.query(np.c_[X[ii[:, 1]], ZZ[ii[:, 0]]]); q = d < 11; H[ii[q, 0], ii[q, 1]] = bed[:len(P)][K == ''][j[q]]
H = np.clip(H, 0, HMAX - 1); 
wnear = np.zeros(H.shape, bool)                                         # 물은 선로에서 700 m 까지만
for i in range(0, len(P), 10):
    c, r = int((P[i, 0] - GX0) / CELL), int((P[i, 1] - GZ0) / CELL); wnear[max(r - 88, 0):r + 89, max(c - 88, 0):c + 89] = True
LVx = np.where(ext, LV, 0); q = nd.grey_dilation(np.where(ext, LV, -1e3), 5); LVx = np.where(ext, LV, np.maximum(q, 0)).astype(np.float32)   # 칸 모서리가 물 밖이면 이웃 수면
# ── 타일 (선로가 지나는 곳 = 8 m · 먼 곳 = 16 m) ──
def png16(a):
    a = a.astype('>u2'); h, w = a.shape; b = a.view(np.uint8).reshape(h, -1).astype(np.int16); up_ = np.r_[np.zeros((1, b.shape[1]), np.int16), b[:-1]]; lf = np.c_[np.zeros((h, 2), np.int16), b[:, :-2]]; ul = np.r_[np.zeros((1, b.shape[1]), np.int16), lf[:-1]]
    p = lf + up_ - ul; pa, pb, pc = abs(p - lf), abs(p - up_), abs(p - ul); pr = np.where((pa <= pb) & (pa <= pc), lf, np.where(pb <= pc, up_, ul)); raw = np.c_[np.full((h, 1), 4, np.uint8), ((b - pr) & 255).astype(np.uint8)].tobytes()
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d)); return b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 16, 0, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b'')
for q in glob.glob(os.path.join(PRJ, 'terrain', 'w_*.png')) + glob.glob(os.path.join(PRJ, 'models', 'water', '*.glb')): os.remove(q)
os.makedirs(os.path.join(PRJ, 'models', 'water'), exist_ok=True); os.makedirs(os.path.join(PRJ, 'data'), exist_ok=True)
N = TILE // CELL; tot = 0; top = 0; tiles = []; water = []; Q = np.round(H / HMAX * 65535 / 4) * 4       # 8.5 cm 단위 (파일이 작아짐)
for f in feats('p_tiles.geojson'):
    c = np.array(f['geometry']['coordinates'][0]); ix, iz = int(round((c[:, 0].min() - E0) / TILE)), int(round((N0 - c[:, 1].max()) / TILE)); c0, r0 = int((ix * TILE - GX0) // CELL), int((iz * TILE - GZ0) // CELL); s = np.s_[r0:r0 + N + 1, c0:c0 + N + 1]
    a = Q[s]; a = a if band[s].any() or wm[s].mean() > .02 else a[::2, ::2]; top = max(top, a.max()); b = png16(a); tot += len(b); open(os.path.join(PRJ, 'terrain', f'w_{ix}_{iz}.png'), 'wb').write(b); tiles.append((ix, iz))
    # 강물: 물 칸 + 둘레 두 칸 (땅 속으로 들어가 물가선이 저절로 생김)
    e = (ext & wnear)[s]; q = nd.maximum_filter(e, 2, origin=-1)[:-1, :-1][::2, ::2]; rr, cc = np.nonzero(q); rr, cc = rr * 2, cc * 2                    # 16 m 칸 (파일 크기)
    if len(rr) > 3:
        y = LVx[s].round(1); v = lambda i, j: np.stack([(cc + i) * CELL, y[rr + j, cc + i], (rr + j) * CELL], 1); M = Mesh(); M.mat_('water', '#3b4f4a', 0, .12)
        M.tri('water', np.stack([v(0, 0), v(0, 2), v(2, 2), v(0, 0), v(2, 2), v(2, 0)], 1).reshape(-1, 3), np.tile([0, 1, 0], (len(rr) * 6, 1))); M.save(os.path.join(PRJ, 'models', 'water', f'wa_{ix}_{iz}.glb')); water += [ix, iz]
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
dump('yards.json', [round(float(v), 2) for q in yard for v in q]); print('역 마당 조각', len(yard))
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
o.sort(); dump('houses.json', [x for q in o for x in q]); import collections; print('집', len(o), collections.Counter(q[8] for q in o))
print('굴', len(runs('T')), '%.1f km' % ((K == 'T').sum() / 100), '다리', len(runs('B')), '점', len(P))
np.savez(os.path.join(OUT, 'baked.npz'), P=P, Z=Z, K=code, H=H.astype(np.float32), NA=NA, NB=NB)
