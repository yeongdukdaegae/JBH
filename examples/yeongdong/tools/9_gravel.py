#!/usr/bin/env python3
"""9 단계 — 구내 자갈 바닥의 자갈 면   (python3 tools/9_gravel.py · 8 단계 뒤 · 다시 돌려도 됨)
  엔진은 땅 그림을 거리에 따라 낮은 해상도로 뭉쳐 15 m 밖이 매끈한 회색 판으로 보임
  → 잔자갈을 칠한 자리 (data/gravel.json 의 5) 를 땅과 똑같은 삼각형으로 3 cm 위에 덮음 → models/sw/gv_<구역>.glb · data/yards.json 의 'gravel'"""
import sys, os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geo import *
from glb import Mesh
b = np.load(os.path.join(OUT, 'baked.npz')); H, P = b['H'], b['P']; J = lambda n: os.path.join(PRJ, 'data', n); N = 4; s = CELL / N      # 땅 한 칸 (8 m) 을 넷으로
g = np.array(json.load(open(J('gravel.json')))).reshape(-1, 3); g = np.unique(g[g[:, 2] == 5][:, :2], axis=0).astype(float); T = cKDTree(g)
rd = np.concatenate([(lambda q: np.concatenate([a + (b_ - a) * np.linspace(0, 1, max(2, int(np.hypot(*(b_ - a)) / 2)))[:, None] for a, b_ in zip(q, q[1:])]))(xz(l)) for n in ('p_road.geojson', 'p_lane.geojson') for f in feats(n) for l in (f['geometry']['coordinates'] if 'Multi' in f['geometry']['type'] else [f['geometry']['coordinates']]) if len(l) > 1])
c = np.unique(np.concatenate([np.floor((g - [GX0, GZ0]) / s).astype(int) + [i, k] for i in range(-4, 5) for k in range(-4, 5)]), axis=0); m = c * s + [GX0 + s / 2, GZ0 + s / 2]; ok = (T.query(m)[0] < 6.5) & (cKDTree(rd).query(m)[0] > 5.5); c, m = c[ok], m[ok]
def ht(q):                                                # 땅 높이 — 엔진과 같은 대각선으로 나눈 두 삼각형
    x, z = q[:, 0] / N, q[:, 1] / N; j, i = np.floor(x).astype(int), np.floor(z).astype(int); u, v = x - j, z - i; a, b1, c1, d = H[i, j], H[i, j + 1], H[i + 1, j], H[i + 1, j + 1]
    return np.where(u + v <= 1, a + u * (b1 - a) + v * (c1 - a), d + (1 - u) * (c1 - d) + (1 - v) * (b1 - d))
# 다 찬 칸은 8 m · 4 m 한 장으로 (같은 평면이라 이음매가 없음)
sq, left_ = [], c
for w_ in (N, 2, 1):
    big, inv, n_ = np.unique(left_ // w_, axis=0, return_inverse=True, return_counts=True); full = n_ == w_ * w_; sq.append(np.c_[big[full] * w_, np.full(full.sum(), w_)]); left_ = left_[~full[inv.ravel()]]
sq = np.concatenate(sq)
kind = json.load(open(J('yardkind.json'))); 'gravel' in kind or kind.append('gravel'); kn = kind.index('gravel') + 1; y = np.array(json.load(open(J('yards.json')))).reshape(-1, 10); y = y[y[:, 1] != kn]
cg = cKDTree(P).query((sq[:, :2] + sq[:, 2:] / 2) * s + [GX0, GZ0])[1] // 100; out = []; big_ = 0; img = lambda n: os.path.join(PRJ, 'images', n)
for k in np.unique(cg):
    q = sq[cg == k]; w = q[:, 2:]; cs = [q[:, :2] + w * o for o in ((0, 0), (1, 0), (0, 1), (1, 1))]; v = [np.c_[a[:, 0] * s + GX0, ht(np.minimum(a, (np.array(H.shape[::-1]) - 2) * N)) + .03, a[:, 1] * s + GZ0] for a in cs]; o = np.r_[v[0][0, 0], v[0][:, 1].min(), v[0][0, 2]]; A, B, C, D = [e - o for e in v]
    t = np.stack([A, C, B, B, C, D], 1).reshape(-1, 3); uv = (t + o)[:, [0, 2]] / 10.5; uv -= np.floor(uv.min(0)); n = np.cross(t[1::3] - t[0::3], t[2::3] - t[0::3]); n /= np.linalg.norm(n, axis=1, keepdims=True); assert n[:, 1].min() > 0
    M = Mesh(); M.mat_('gravel', '#cfc6ba', 0, .95, img('pbr/gravel_c.jpg'), nrm=img('pbr/gravel_n.jpg')); M.tri('gravel', t, np.repeat(n, 3, 0), uv); f = os.path.join(PRJ, 'models', 'sw', f'gv_{k}.glb'); M.save(f); big_ += os.path.getsize(f); out.append([k, kn, *o, 0, 1, 1, 0, 0])
y = np.concatenate([y, np.array(out, float)]); y = y[np.argsort(y[:, 0], kind='stable')]; json.dump([round(float(v), 2) for v in y.ravel()], open(J('yards.json'), 'w'), separators=(',', ':')); json.dump(kind, open(J('yardkind.json'), 'w'))
print('자갈 면', len(out), '구역 ·', len(sq) * 2, '삼각형 · %.1f ha · %.1f MB' % (len(c) * s * s / 1e4, big_ / 1e6))
