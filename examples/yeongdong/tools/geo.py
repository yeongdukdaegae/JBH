"""3 단계가 함께 쓰는 것 — 노선 (평면 · 종단) 계산"""
import os, json, numpy as np, scipy.sparse as sp, scipy.ndimage as nd, osqp
from scipy.spatial import cKDTree
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, '..', 'build'); PRJ = os.path.join(HERE, '..')
G = json.load(open(os.path.join(OUT, 'grid.json'))); E0, N0, CELL, TILE = G['E0'], G['N0'], G['cell'], G['tile']
SEA = 20.0                                   # 게임 높이 = 해발 + 20 (바다 밑바닥이 0 아래로 안 가게)
GX0, GZ0 = G['west'] - E0, N0 - G['north']   # 격자 왼쪽 위 (게임 좌표)
STEP = 10.0                                  # 노선 점 간격 m
DEM = nd.gaussian_filter(np.load(os.path.join(OUT, 'dem8.npy')), 1.6)      # SRTM 계단 · 잡음을 눌러 줌 (약 13 m)
xz = lambda c: np.array([[p[0] - E0, N0 - p[1]] for p in c])
def dem(p): p = np.asarray(p); return nd.map_coordinates(DEM, [(p[..., 1] - GZ0) / CELL, (p[..., 0] - GX0) / CELL], order=1, mode='nearest') + SEA
def feats(n): return json.load(open(os.path.join(OUT, n)))['features']
def resample(P, K, step=STEP):               # 고른 간격 · 꼭짓점의 꺾임을 약 20 m 로 둥글림 (반지름 250 m 곡선이 0.8 m 만 안쪽으로)
    d = np.r_[0, np.cumsum(np.hypot(*np.diff(P, axis=0).T))]; s = np.arange(0, d[-1], 1.0)
    Q = np.stack([np.interp(s, d, P[:, i]) for i in (0, 1)], 1); R = Q.copy(); w = 60
    ext = np.r_[2 * Q[0] - Q[w:0:-1], Q, 2 * Q[-1] - Q[-2:-w - 2:-1]]
    R = nd.gaussian_filter1d(ext, 20, axis=0)[w:-w]
    d2 = np.r_[0, np.cumsum(np.hypot(*np.diff(R, axis=0).T))]; n = int(d2[-1] // step); t = np.arange(n + 1) * step
    k = np.array(K)[np.clip(np.searchsorted(d, np.interp(t, d2, s), 'right') - 1, 0, len(K) - 1)]
    return np.stack([np.interp(t, d2, R[:, i]) for i in (0, 1)], 1), k
def load_legs():
    L = {}
    for f in feats('p_legs.geojson'):
        c = f['geometry']['coordinates']; c = c[0] if f['geometry']['type'].startswith('Multi') else c
        P, K = L.setdefault(f['properties']['leg'], ([], [])); q = xz(c).tolist(); kd = f['properties']['kind'] or ''
        P += q if not P else q[1:]; K += [kd] * (len(q) - 1)
    return {k: (np.array(P), K) for k, (P, K) in L.items()}
def profile(P, K, gmax, fix=None):           # 종단: 땅 높이에 가깝게 · 매끈하게 · 기울기 ≤ gmax · 굴과 다리에서는 땅을 보지 않음
    n = len(P); h = dem(P); w = np.where(K == '', 1.0, 0.0)
    for k in range(1, 4):                    # 굴 · 다리 입구 가까이는 약하게
        w[k:] = np.minimum(w[k:], np.where(K[:-k] == '', 1, .25)); w[:-k] = np.minimum(w[:-k], np.where(K[k:] == '', 1, .25))
    w = np.maximum(w, 1e-4)
    D1 = sp.diags([-1., 1.], [0, 1], (n - 1, n)) / STEP; D2 = sp.diags([1., -2., 1.], [0, 1, 2], (n - 2, n)) / STEP ** 2
    A = [D1]; lo = [-np.broadcast_to(gmax, n)[:-1]]; hi = [np.broadcast_to(gmax, n)[:-1]]
    if fix is not None: S = sp.identity(n, format='csr')[fix[0]]; A.append(S); lo.append(fix[1] - .02); hi.append(fix[1] + .02)
    A = sp.vstack(A, 'csc'); z = h.copy(); r = w
    for it in range(4):                      # 튀는 높이 (SRTM 잡음 · 옆 산비탈) 는 다음 번에 덜 믿음
        H = sp.diags(r) + 4e6 * D2.T @ D2
        m = osqp.OSQP(); m.setup(sp.triu(H, format='csc'), -r * h, A, np.concatenate(lo), np.concatenate(hi), verbose=False, eps_abs=1e-4, eps_rel=1e-6, max_iter=20000)
        z = m.solve().x; e = np.abs(z - h); r = w / np.maximum(1, e / 4)
    return z
def route():
    L = load_legs(); out = {}
    A, KA = resample(*L['A']); g = np.full(len(A), .0255); d = np.hypot(*(A - A[-1]).T); g[-1700:] = .0305     # 본선 25 ‰ · 황지본선 30 ‰
    zA = profile(A, KA, g); out['A'] = (A, zA, KA)
    prev, zp = A, zA
    for k in 'BC':
        P, K = resample(*L[k]); t = cKDTree(prev[-90:]); d, i = t.query(P[:90]); dup = np.zeros(len(P), bool); m = int(np.argmax(d > 5.2)); dup[:m] = True   # 앞 구간의 인상선과 겹치는 부분
        z = profile(P, K, .0305, (np.arange(m), zp[-90:][i[:m]])); out[k] = (P, z, K, dup); prev, zp = P, z
    return out
