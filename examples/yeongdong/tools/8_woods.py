#!/usr/bin/env python3
"""8 단계 — 낮은 산의 숲   (python3 tools/8_woods.py · 7 단계 뒤)
  식생 규칙은 경사 (9 도 위 = 숲) 로만 정해져 둥글고 낮은 산이 민둥 들판이 됨
  → 위성 토지피복 (ESA WorldCover 10 m) 이 숲인데 규칙이 놓친 자리를 골라 data/gravel.json 에 보탬 (8 = 숲 바닥 칠 · 11 = 먼 논 · 12 = 노반 가장자리) · 나무 무리는 data/wood.json [x, z, 9 참나무 · 10 소나무] — 달리면서 가까운 칸부터 심음"""
import sys, os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geo import *
from PIL import Image, ImageDraw
Image.MAX_IMAGE_PIXELS = None
def mask(name, shape, w=0, cls=None):                                  # 도형 → 칸 (w = 선 굵기 m)
    im = Image.new('L', shape[::-1]); d = ImageDraw.Draw(im); px = lambda r: [tuple(q) for q in (xz(r) - [GX0, GZ0]) / CELL]; hole = []
    for f in feats(name):
        if cls and f['properties']['cls'] != cls: continue
        t, c = f['geometry']['type'], f['geometry']['coordinates']
        if 'Line' in t:
            for l in (c if 'Multi' in t else [c]): d.line(px(l), fill=1, width=max(1, round(w / CELL)))
        elif 'Polygon' in t:
            for p in (c if 'Multi' in t else [c]): d.polygon(px(p[0]), fill=1); hole += p[1:]      # 구멍 (숲 속 밭) 은 비움
    for r in hole: d.polygon(px(r), fill=0)
    return np.array(im) > 0
b = np.load(os.path.join(OUT, 'baked.npz')); H, P, K = b['H'], b['P'], b['K']; W = mask('p_cover.geojson', H.shape, 0, 'forest'); CR = mask('p_cover.geojson', H.shape, 0, 'crop'); gy, gx = np.gradient(H, CELL); sl = np.degrees(np.arctan(np.hypot(gx, gy)))
keep = mask('p_bld.geojson', H.shape) | mask('p_farm.geojson', H.shape) | mask('p_water.geojson', H.shape, 16) | mask('p_road.geojson', H.shape, 8) | mask('p_lane.geojson', H.shape, 8) | mask('p_rail.geojson', H.shape, 8) | (H < SEA + 1.5)
c = ((P - [GX0, GZ0]) / CELL).round().astype(int)[K < 2]; keep[c[:, 1].clip(0, H.shape[0] - 1), c[:, 0].clip(0, H.shape[1] - 1)] = True
HS = np.array(json.load(open(os.path.join(PRJ, 'data', 'houses.json'))), dtype=object).reshape(-1, 9)[:, [1, 3]].astype(float); c = ((HS - [GX0, GZ0]) / CELL).round().astype(int); keep[c[:, 1], c[:, 0]] = True
free = nd.distance_transform_edt(~keep) * CELL; low = W & (sl < 11); r = np.random.default_rng(8); s = 6; T = cKDTree(P)
fr = nd.uniform_filter(low.astype(np.float32), s); q = np.argwhere((fr > .35)[3::s, 3::s] & (free > 20)[3::s, 3::s]) * s + 3; p = np.c_[q[:, 1] * CELL + GX0, q[:, 0] * CELL + GZ0]; p = p[T.query(p)[0] < 1300]; out = [(*a, 8) for a in p]      # 48 m 칸
pt = [(*a, 9 + (r.random() < .75)) for a in p]
# 선로에서 300 m 안의 숲은 비탈이라도 규칙의 간격 (17 m) 이 휑해 보임 → 36 m 칸마다 한 무리 더
rl = np.zeros((H.shape[0] // 4 + 1, H.shape[1] // 4 + 1), bool); c = ((P - [GX0, GZ0]) / CELL / 4).astype(int); rl[c[:, 1], c[:, 0]] = True; rl = nd.binary_dilation(rl, iterations=16); g_ = ((W | (sl > 11)) & (sl < 44) & (free > 16))[2::4, 2::4]; q = np.argwhere(g_ & rl[:g_.shape[0], :g_.shape[1]]) * 4 + 2; q = q + r.integers(-1, 2, q.shape); q = np.c_[q[:, 1] * CELL + GX0, q[:, 0] * CELL + GZ0]; dq, iq = T.query(q); k = (dq > 48) & (dq < 300) & (K[iq] < 2); q = q[k]; pt += [(*a, 9 + (r.random() < .5)) for a in q]
# 논밭도 건물도 길도 아닌 평지: 32 m 칸마다 작은 숲 (참나무 · 소나무 · 사이사이 어린나무와 덤불) — 바다가 보이는 쪽은 비워 둠
import shapely
im = Image.new('L', H.shape[::-1]); d = ImageDraw.Draw(im); fm = shapely.from_wkt(open(os.path.join(OUT, 'fields.wkt')).read()); [d.polygon([tuple(q) for q in (np.array(g.exterior.coords)[:, :2] - [GX0, GZ0]) / CELL], fill=1) for g in getattr(fm, 'geoms', [fm]) if g.geom_type == 'Polygon']; FLD = np.array(im) > 0
tw = shapely.from_wkt(open(os.path.join(OUT, 'town.wkt')).read()); d.rectangle((0, 0, *im.size), fill=0); [d.polygon([tuple(q) for q in (np.array(g.exterior.coords)[:, :2] - [GX0, GZ0]) / CELL], fill=1) for g in getattr(tw, 'geoms', [tw]) if g.geom_type == 'Polygon']; TW = np.array(im) > 0
fl_ = ~keep & ~FLD; f2 = nd.distance_transform_edt(fl_[::2, ::2]) * CELL * 2; rl2 = nd.binary_dilation(rl, iterations=16); sea = np.zeros(H.shape, bool); L_, n_ = nd.label(H[::4, ::4] < SEA + .3); big = np.bincount(L_.ravel()); big[0] = 0; sea4 = L_ == big.argmax(); ds_ = nd.distance_transform_edt(~sea4) * CELL * 4
q = np.argwhere(((sl < 11) & fl_)[2::4, 2::4] & rl2[:len(range(2, H.shape[0], 4)), :len(range(2, H.shape[1], 4))]) * 4 + 2; q = q + r.integers(-1, 2, q.shape); fq = f2[(q[:, 0] // 2).clip(0, f2.shape[0] - 1), (q[:, 1] // 2).clip(0, f2.shape[1] - 1)]; hq, sq = H[q[:, 0], q[:, 1]], ds_[(q[:, 0] // 4).clip(0, ds_.shape[0] - 1), (q[:, 1] // 4).clip(0, ds_.shape[1] - 1)]; w = W[q[:, 0], q[:, 1]] | (TW[q[:, 0], q[:, 1]] & (r.random(len(q)) < .88))      # 시가지 (보도블록) 에는 드문드문만
q = np.c_[q[:, 1] * CELL + GX0, q[:, 0] * CELL + GZ0]; dq, iq = T.query(q); k = (dq > 24) & (dq < 430) & (K[iq] < 2) & (fq > 12) & ~w & ~((sq < 700) & (hq < P[iq][:, 0] * 0 + b['Z'][iq] + 3)) & (r.random(len(q)) < .86); q, dq, fq = q[k], dq[k], fq[k]
pt += [(*a, 11 if e < 22 or x < 44 or r.random() < .22 else 9 + (r.random() < .5)) for a, x, e in zip(q, dq, fq)]; print('평지에 심은 무리', len(q), '노선 1500 점마다', np.bincount(T.query(q)[1] // 1500).tolist())
y_ = np.array(json.load(open(os.path.join(PRJ, 'data', 'yards.json')))).reshape(-1, 10); s_ = y_[y_[:, 1] == json.load(open(os.path.join(PRJ, 'data', 'yardkind.json'))).index('st_gn') + 1][0, [2, 4]]; pt = [a for a in pt if np.hypot(a[0] - s_[0], a[1] - s_[1]) > 62]      # 강릉역 앞마당은 비움
st5 = np.load(os.path.join(OUT, 'gravel5.npy')) if os.path.exists(os.path.join(OUT, 'gravel5.npy')) else np.zeros((1, 2)); sd_ = nd.distance_transform_edt(~TW) * CELL; pt = np.array(pt, float); e_ = np.minimum(sd_[((pt[:, 1] - GZ0) / CELL).astype(int).clip(0, H.shape[0] - 1), ((pt[:, 0] - GX0) / CELL).astype(int).clip(0, H.shape[1] - 1)], cKDTree(st5[:, :2]).query(pt[:, :2])[0] - 4)
n0_ = len(pt); pt[(e_ < 27), 2] = 11; pt = pt[e_ > 15]; print('보도블록 · 자갈에 걸려 뺀 무리', n0_ - len(pt))      # 무리의 반지름 (큰나무 24 m · 어린나무 12 m) 만큼 돌바닥에서 떨어짐
pt = np.round(pt).astype(int); cx = np.floor(pt[:, :2] / 256).astype(int); o = np.lexsort((pt[:, 0], cx[:, 1], cx[:, 0])); pt, cx = pt[o], cx[o]; u, st = np.unique(cx, axis=0, return_index=True); en = np.r_[st[1:], len(pt)]
for f, v in (('wood.json', pt.ravel().tolist()), ('wood_c.json', [int(v) for a, s_, e in zip(u, st, en) for v in (a[0] * 256 + 128, a[1] * 256 + 128, s_ + 1, e + 1)])): json.dump(v, open(os.path.join(PRJ, 'data', f), 'w'), separators=(',', ':'))
print('나무 무리: 낮은 산', len(p), '선로 둘레', len(q), '· 1.5 km 안 최대', max(int((((pt[:, :2] - P[g]) ** 2).sum(1) < 1500 ** 2).sum()) for g in range(0, len(P), 100)))
s = 8; q = np.argwhere((nd.uniform_filter((CR & (sl < 5) & (H > SEA + 1)).astype(np.float32), s) > .6)[4::s, 4::s]) * s + 4; q = np.c_[q[:, 1] * CELL + GX0, q[:, 0] * CELL + GZ0]; dq = T.query(q)[0]; q = q[(dq > 330) & (dq < 1900)]; out += [(*a, 11) for a in q]; print('먼 논 (64 m 칸)', len(q))      # 가까운 논은 7 단계가 입체로 만듦
i_ = np.nonzero(K == '')[0]; out += [(*P[i], 12) for i in i_]      # 본선 노반 발끝에서 풀밭으로 옅게 번지는 잔자갈 (10 m 마다)
f = os.path.join(PRJ, 'data', 'gravel.json'); g = np.array(json.load(open(f))).reshape(-1, 3); g = g[(g[:, 2] < 8) | (g[:, 2] == 16)]; n0 = len(g)
g = np.unique(np.concatenate([g, np.round(np.array(out)).astype(int)]), axis=0); cx = np.floor(g[:, :2] / 512).astype(int); g, cx = [v[np.lexsort((g[:, 1], g[:, 0], -g[:, 2], cx[:, 1], cx[:, 0]))] for v in (g, cx)]; u, st = np.unique(cx, axis=0, return_index=True); en = np.r_[st[1:], len(g)]
json.dump(g.ravel().tolist(), open(f, 'w'), separators=(',', ':')); json.dump([int(v) for a, s_, e in zip(u, st, en) for v in (a[0] * 512 + 256, a[1] * 512 + 256, s_ + 1, e + 1)], open(os.path.join(PRJ, 'data', 'gravel_c.json'), 'w'), separators=(',', ':'))
i = T.query(p)[1]; print('숲 바닥', len(p), '· 앞서 있던 자갈 · 낙엽', n0, '· 가장 많은 칸', int((en - st).max())); print('노선 1500 점마다', np.bincount(i // 1500).tolist())
