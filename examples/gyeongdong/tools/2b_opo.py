#!/usr/bin/env python3
"""2b 단계 — 오포지선  (python3 tools/2b_opo.py)  서현에서 본선과 나란히 가다 서현로 (국지도 57호선) 를 따라감 · 서현로가 끝난 뒤는 곧장 이어지는 57호선 → 오포로
역 자리와 깊이는 자료가 없어 어림 (땅 밑 18 m 이상 · 기울기 32 ‰ 이하) · 결과 build/opo.npz"""
import os, heapq, collections; os.environ['MAINONLY'] = '1'; from layout import *; import scipy.ndimage as nd, scipy.sparse as sp, scipy.sparse.linalg as sl; from scipy.spatial import cKDTree
OS = [('분당', 'Bundang (Opo Br.)', 127.13611, 37.37946, 'G', 0), ('율동공원', 'Yuldong Park', 127.1470, 37.3725, 'A', 0), ('신현', 'Sinhyeon', 127.1609, 37.3587, 'B', 1), ('능평', 'Neungpyeong', 127.1736, 37.3482, 'A', 0), ('오포', 'Opo', 127.1991, 37.3422, 'G', 1)]
J0 = int(SG[13]) + 30; C1 = J0 + 16; X1 = C1 + 34          # 지선이 갈라지기 시작 · 제 굴로 들어감 · 본선 위로 다 올라와 서현로로 들어섬
def ground(p):
    J = json.load(open(B + 'dem2.json')); A = nd.gaussian_filter(np.load(B + 'dem2.npy'), 1.5); lo = p[:, 0] / r2.KX + r2.LON0; la = -p[:, 1] / r2.KZ + r2.LAT0; n = 2 ** J['Z']; return nd.map_coordinates(A, [((1 - np.arcsinh(np.tan(np.radians(la))) / np.pi) / 2 * n - J['y0']) * 256 - .5, ((lo + 180) / 360 * n - J['x0']) * 256 - .5], order=1, mode='nearest')
def road():
    nb = collections.defaultdict(dict); X = lambda c: tuple(np.round(np.array(r2.xz(c[0], c[1])), 1))
    for r in json.load(open(B + 'road_opo.json')):
        if r['g']['type'] != 'LineString': continue
        c = [X(q) for q in r['g']['coordinates']]; w = {'서현로': 1, '오포로': 1.2}.get(r['n'], 1.15 if '57' in (r['r'] or []) else 1.6)
        for a, b in zip(c, c[1:]): L = float(np.hypot(a[0] - b[0], a[1] - b[1])); nb[a][b] = nb[b][a] = L * w
    V = list(nb); T = cKDTree(np.array(V)); near = lambda p: V[T.query(p)[1]]; pts = [P[X1]] + [np.array(r2.xz(lo, la)) for _, _, lo, la, *_ in OS]; out = []
    for a, b in zip(pts, pts[1:]):
        s, g = near(a), near(b); D_ = {s: 0}; pv = {}; q = [(0, s)]
        while q:
            d, u = heapq.heappop(q)
            if u == g: break
            if d > D_[u]: continue
            for v, w in nb[u].items():
                if d + w < D_.get(v, 1e18): D_[v] = d + w; pv[v] = u; heapq.heappush(q, (d + w, v))
        o = [g]
        while o[-1] != s: o.append(pv[o[-1]])
        out += o[::-1]
    return np.array(out), np.array([near(p) for p in pts[1:]])
def rs(a, step=10.): d = np.r_[0, np.cumsum(np.hypot(*np.diff(a, axis=0).T))]; k = np.r_[True, np.diff(d) > .01]; n = int(d[-1] // step) + 1; return np.stack([np.interp(np.arange(n) * step, d[k], a[k, i]) for i in (0, 1)], 1)
def solve(f, w, W, lam): n = len(f); D2 = sp.diags([1., -2., 1.], [0, 1, 2], shape=(n - 2, n)); return sl.spsolve((sp.diags(w) + lam * D2.T @ sp.diags(W[1:-1]) @ D2).tocsc(), sp.diags(w) @ f)
def level(f, w, lam, sg, r=13):                        # 역 구간 (±r 칸) 은 한 높이로 묶어서 (기울기 0) 매끄러운 세로 선을 품
    n = len(f); g = np.arange(n)
    for q in sg: g[max(q - r, 0):min(q + r + 1, n)] = max(q - r, 0)
    _, g = np.unique(g, return_inverse=True); S = sp.csr_matrix((np.ones(n), (np.arange(n), g))); D2 = sp.diags([1., -2., 1.], [0, 1, 2], shape=(n - 2, n)) @ S; W = sp.diags(w)
    return S @ sl.spsolve((S.T @ W @ S + lam * D2.T @ D2).tocsc(), S.T @ (w * f))
def pin(a, m, c):                                      # 앞머리 c 칸은 본선과 똑같이 · 그 뒤 24 칸에 걸쳐 어긋남을 풂
    a = a.copy(); k = np.clip((np.arange(len(a)) - c) / 24, 0, 1); k = 1 - k ** 3 * (10 - 15 * k + 6 * k * k); d = np.zeros_like(a); d[:c + 1] = m[:c + 1] - a[:c + 1]; d[c + 1:] = d[c]; return a + d * (k[:, None] if a.ndim > 1 else k)
if __name__ == '__main__':
    rd, st = road(); print('서현로와 본선의 거리 (X1)', np.hypot(*(rd[0] - P[X1])).round()); a = rs(rd); u = (a[-1] - a[-12]) / np.hypot(*(a[-1] - a[-12])); a = np.r_[P[J0:X1 + 1], a[8:], [a[-1] + u * 10 * i for i in range(1, 46)]]; a = rs(a)
    for it in range(3):
        n = len(a); sg = cKDTree(a).query(st)[1]; w = np.full(n, 1. if it == 0 else .02); W = np.ones(n); w[:X1 - J0 - 6] = 1e5
        for q, s in zip(sg, OS): W[max(q - 14, 0):q + 15] = 1e6
        la_ = -a[:, 1] / r2.KZ + r2.LAT0; W[(la_ < 37.3706) & (la_ > 37.3648) & (np.arange(n) > sg[1]) & (np.arange(n) < sg[2])] = 1e6      # 지역난방공사 옆은 곧게
        a = rs(solve(a, w, W, [26 ** 4 / 4, 200, 2][it]))
    a = pin(a, P[J0:], C1 - J0); n = len(a); sg = cKDTree(a).query(st)[1]; t = np.unwrap(np.arctan2(*np.gradient(a, axis=0).T)); rad = 10 / np.maximum(np.abs(nd.gaussian_filter1d(np.gradient(t), 2)), 1e-5)
    e = ground(a) + SEA; k = np.arange(n); lim = e - 21; f = nd.minimum_filter1d(lim, 9); f[:X1 - J0 + 12] = 1e3                  # 땅 밑 21 m 를 넘지 않는 가장 높은 완만한 선
    m0 = H[J0:J0 + n]; h = f.copy(); s = .25
    for i in range(1, n): h[i] = min(h[i], h[i - 1] + s)
    for i in range(n - 2, -1, -1): h[i] = min(h[i], h[i + 1] + s)
    top = m0[X1 - J0] + 7.8; g0 = X1 - J0; c = C1 - J0
    for i in range(g0 + 12, n): h[i] = min(h[i], max(top, h[i]) if i < g0 + 14 else max(top, 0) + s * (i - g0 - 12) if h[i] > top else h[i])
    h[:c + 1] = m0[:c + 1]; h[c:g0 + 13] = np.interp(np.arange(c, g0 + 13), [c, g0 - 8, g0 + 12], [m0[c], m0[g0 - 8] + 7.9, m0[g0 + 12] + 8.1]); W = np.ones(n); w = np.ones(n); w[g0 - 9:g0 + 13] = 60      # 본선 굴 위로 넘어가기 전에 다 올라옴
    w[:c] = 1e4
    for q in sg: W[max(q - 13, 0):q + 14] = 1e5; v = h[max(q - 13, 0):q + 14].min(); h[max(q - 13, 0):q + 14] = v
    w[:c] = 1e6; h = pin(level(h, w, 16 ** 4 / 4, sg), m0, c); gr = np.gradient(h) * 100
    ov = [(i, round(float(h[i] - H[j]), 1)) for i, (dd, j) in enumerate(zip(*cKDTree(P).query(a))) if c + 5 < i < 200 and dd < 24]; print('본선과 겹치는 곳의 높이 차', ov[::6]); print('길이 km', n / 100, '역', sg.tolist(), '해발', (h[sg] - SEA).round(1), '토피', (e - h)[sg].round(1), '토피 최소', (e - h)[c:].min().round(1), '기울기 ‰', np.abs(gr).max().round(), '급한 곡선', np.sort(rad)[[0, 20]].round(), '역 거리', [int(np.hypot(*(a[q] - s))) for q, s in zip(sg, st)])
    np.savez(B + 'opo.npz', P=a, h=h, sg=sg, rad=rad, J0=J0, C1=C1, X1=X1)
    from PIL import Image, ImageDraw; im = Image.new('RGB', (1500, 1050), 'white'); d = ImageDraw.Draw(im); X = lambda q: [(float(x) / 5 - 40, float(z) / 5 - 40) for x, z in q]; d.line(X(rd), fill=(230, 160, 160), width=7); d.line(X(P[2500:2900]), fill=(0, 140, 0), width=3); d.line(X(a), fill=(0, 0, 200), width=2); [d.ellipse((x - 5, y - 5, x + 5, y + 5), fill='red') for x, y in X(a[sg])]
    [d.line((i * 1.6, 1040 - e[i] * 2, i * 1.6 + 1.6, 1040 - e[i + 1] * 2), fill=(90, 160, 60)) or d.line((i * 1.6, 1040 - h[i] * 2, i * 1.6 + 1.6, 1040 - h[i + 1] * 2), fill=(200, 0, 0)) for i in range(n - 1)]; im.save(B + 'opo.png')
