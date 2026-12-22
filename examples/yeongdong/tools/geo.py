"""3 단계가 함께 쓰는 것 — 노선 (평면 · 종단) 계산"""
import shapely, shapely.geometry
import os, json, numpy as np, scipy.sparse as sp, scipy.ndimage as nd, osqp
from scipy.spatial import cKDTree
from scipy.sparse.linalg import spsolve
from scipy.interpolate import CubicSpline
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, '..', 'build'); PRJ = os.path.join(HERE, '..')
G = json.load(open(os.path.join(OUT, 'grid.json'))); E0, N0, CELL, TILE = G['E0'], G['N0'], G['cell'], G['tile']
SEA = 20.0                                   # 게임 높이 = 해발 + 20 (바다 밑바닥이 0 아래로 안 가게)
GX0, GZ0 = G['west'] - E0, N0 - G['north']   # 격자 왼쪽 위 (게임 좌표)
STEP = 10.0                                  # 노선 점 간격 m
DEM = nd.gaussian_filter(np.load(os.path.join(OUT, 'dem8.npy')), 1.6)      # SRTM 계단 · 잡음을 눌러 줌 (약 13 m)
xz = lambda c: np.array([[p[0] - E0, N0 - p[1]] for p in c])
def dem(p): p = np.asarray(p); return nd.map_coordinates(DEM, [(p[..., 1] - GZ0) / CELL, (p[..., 0] - GX0) / CELL], order=1, mode='nearest') + SEA
def feats(n): return json.load(open(os.path.join(OUT, n)))['features']
def resample(P, K, step=STEP):               # 고른 간격 · 꼭짓점의 꺾임만 8 m 로 둥글림 (곡선은 align 이 다시 맞춤)
    d = np.r_[0, np.cumsum(np.hypot(*np.diff(P, axis=0).T))]; s = np.arange(0, d[-1], 1.0)
    Q = np.stack([np.interp(s, d, P[:, i]) for i in (0, 1)], 1); R = Q.copy(); w = 60
    ext = np.r_[2 * Q[0] - Q[w:0:-1], Q, 2 * Q[-1] - Q[-2:-w - 2:-1]]
    R = nd.gaussian_filter1d(ext, 8, axis=0)[w:-w]
    d2 = np.r_[0, np.cumsum(np.hypot(*np.diff(R, axis=0).T))]; n = int(d2[-1] // step); t = np.arange(n + 1) * step
    k = np.array(K)[np.clip(np.searchsorted(d, np.interp(t, d2, s), 'right') - 1, 0, len(K) - 1)]
    return np.stack([np.interp(t, d2, R[:, i]) for i in (0, 1)], 1), k
def align(Q, w=None, lam=90., tol=2.0):       # 평면 선형: 지도 점의 흔들림을 걷어 내고 직선 · 일정 반경 원곡선 · 완화곡선으로
    n = len(Q); w = np.ones(n) if w is None else w; D = sp.diags([-1., 3., -3., 1.], [0, 1, 2, 3], (n - 3, n), 'csc'); om = np.ones(n - 3) * 20; r = w.copy(); X = Q.copy()
    for it in range(40):                       # 곡률 변화 (3 차 차분) 의 L1 → 곡률이 계단 = 직선과 원곡선 · 2 m 넘게 벗어나면 지도 쪽으로 당김
        A = (sp.diags(r) + lam * D.T @ sp.diags(om) @ D).tocsc(); X = spsolve(A, r[:, None] * Q); d3 = np.hypot(*(D @ X).T); om = 1 / np.maximum(d3, 2e-3); e = np.hypot(*(X - Q).T); r = .5 * r + .5 * w * np.maximum(1, (e / tol) ** 3)
    g = lambda v: nd.gaussian_filter1d(np.r_[2 * v[0] - v[12:0:-1], v, 2 * v[-1] - v[-2:-14:-1]], 2.2, axis=0)[12:-12]; X = 2 * g(X) - g(g(X))      # 곡률 계단을 60 ~ 80 m 로 풂 = 완화곡선
    return X
def even(X, K):                               # 다시 고른 10 m 간격 (3 차 곡선을 따라)
    c = CubicSpline(np.arange(len(X)), X); u = np.arange(0, len(X) - 1 + 1e-9, .02); q = c(u); d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]; t = np.arange(int(d[-1] // STEP) + 1) * STEP; v = np.interp(t, d, u); return c(v), np.asarray(K)[np.clip(v.round().astype(int), 0, len(K) - 1)]
def curve(P, g):                              # 노선 점 사이를 지나는 매끈한 곡선 (Catmull-Rom) — lib/route.jbl 의 at() 과 같은 식
    g = np.asarray(g, float); i = np.clip(np.floor(g).astype(int), 0, len(P) - 2); f = (g - i)[..., None]; a, b, c, d = P[np.maximum(i - 1, 0)], P[i], P[i + 1], P[np.minimum(i + 2, len(P) - 1)]
    a = np.where((np.hypot(*(b - a).T).T > 15)[..., None] | (i == 0)[..., None], 2 * b - c, a); d = np.where((np.hypot(*(d - c).T).T > 15)[..., None] | (i >= len(P) - 2)[..., None], 2 * c - b, d)
    return b + .5 * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)))
MOVE = []                                     # (지도의 본선 점, 옮긴 양) — 측선도 같이 옮김
def warp(q):                                  # 본선에서 40 m 안은 그대로 따라 옮기고 80 m 에서 0
    q = np.asarray(q, float); a = np.concatenate([m[0] for m in MOVE]); v = np.concatenate([m[1] for m in MOVE]); d, i = cKDTree(a).query(q, k=6); return q + v[i].mean(-2) * np.clip((80 - d[..., :1]) / 40, 0, 1)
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
    q, KA = resample(*L['A']); X = align(q); MOVE.append((q, X - q)); A, KA = even(X, KA); g = np.full(len(A), .0255); d = np.hypot(*(A - A[-1]).T); g[-1700:] = .0305     # 본선 25 ‰ · 황지본선 30 ‰
    zA = profile(A, KA, g); out['A'] = (A, zA, KA)
    prev, zp = A, zA
    for k in 'BC':
        q, K = resample(*L[k]); w = np.ones(len(q)); tr = cKDTree(MOVE[-1][0][-90:]); d, i = tr.query(q[:90]); same = d < .9; same[int(np.argmin(same)) if not same.all() else 90:] = False; tq = q.copy(); m = np.nonzero(same)[0]
        if len(m): c = curve(prev, np.linspace(len(prev) - 91, len(prev) - 1, 1801)); tq[m] = c[cKDTree(c).query(q[m] + MOVE[-1][1][-90:][i[m]])[1]]; w[m] = 60      # 겹치는 인상선은 앞 구간과 같은 자리
        X = align(tq, w); MOVE.append((q, X - q)); P, K = even(X, K); t = cKDTree(prev[-90:]); d, i = t.query(P[:90]); d[:3] = 0; dup = np.zeros(len(P), bool); m = int(np.argmax(d > 5.2)); dup[:m] = True   # 앞 구간의 인상선과 겹치는 부분
        z = profile(P, K, .0305, (np.arange(m), zp[-90:][i[:m]])); out[k] = (P, z, K, dup); prev, zp = P, z
    np.savez(os.path.join(OUT, 'move.npz'), q=np.concatenate([m[0] for m in MOVE]), v=np.concatenate([m[1] for m in MOVE])); return out

def ring(f):                                  # 바깥 테두리 (게임 좌표 · 본선 따라 옮김)
    g = f['geometry']; c = g['coordinates']; return warp(xz(c[0][0] if g['type'] == 'MultiPolygon' else c[0] if g['type'] in ('Polygon', 'MultiLineString') else c))
def real_station(nme, p, r=900):              # 이름이 맞는 (없으면 역이라고 적힌 가장 가까운) 실제 역 건물의 테두리
    o = []
    for f in feats('p_foot.geojson'):
        a = f['properties']; q = None
        if a['name'].rstrip('역') == nme and (a['name'].endswith('역') or a['cls'] == 'train_station'): q = ring(f); w = 0
        elif a['cls'] == 'train_station' and not a['name']: q = ring(f); w = 1e4; 
        if q is None: continue
        d = np.hypot(*(q.mean(0) - p)); ar = np.ptp(q[:, 0]) * np.ptp(q[:, 1])
        if d < (r if w == 0 else 160): o.append((w + d - ar * .3, len(o), q))
    return min(o)[2] if o else None
def real_platforms(): return [ring(f) for f in feats('p_platform.geojson')]
def main_curve(P):                                        # 본선의 실제 곡선 0.5 m 마다 (구간 사이는 잇지 않음)
    br = np.nonzero(np.hypot(*np.diff(P, axis=0).T) > 15)[0] + 1; C = []
    for a, e in zip(np.r_[0, br], np.r_[br, len(P)]): C.append(curve(P[a:e], np.arange(0, e - a - 1, .05)))
    return np.concatenate(C)
MOUTH = []
def rails(P, GAP=4.0):
    """선로 자료를 분기점 사이의 가닥으로 나눔 → [(점들, 본선인가)] · 본선에 너무 붙은 측선은 GAP m 까지 비켜 놓음 (본선에서 갈라지는 40 m 는 서서히)
       거리는 10 m 점이 아니라 실제 곡선에서 잼 — 점에서 재면 본선이 측선으로 잡혀 침목이 겹침"""
    import collections
    C = main_curve(P); T = cKDTree(C); tg = np.gradient(C, axis=0); tg /= np.hypot(*tg.T)[:, None]; nr = np.c_[tg[:, 1], -tg[:, 0]]; adj = collections.defaultdict(set)
    U = np.concatenate([warp(xz(shapely.get_coordinates(shapely.segmentize(shapely.geometry.shape(f['geometry']), 2)))) for f in feats('p_tunnel.geojson')]); U = U[T.query(U)[0] > 2.6]; U = cKDTree(U); MOUTH.clear()      # 본선이 아닌 굴 (솔안터널 등) = 땅 위에 놓지 않음
    for f in feats('p_rail.geojson'):
        g = f['geometry']
        for c in (g['coordinates'] if g['type'].startswith('Multi') else [g['coordinates']]):
            q = [tuple(p) for p in warp(xz(c)).round(1)]
            for u, v in zip(q, q[1:]):
                if u == v: continue
                n = max(2, int(np.hypot(v[0] - u[0], v[1] - u[1]) / 2)); s = np.stack([np.linspace(u[k], v[k], n) for k in (0, 1)], 1); w = U.query(s)[0] < 1.6
                if w[1:-1].mean() > .5 if n > 2 else w.all(): MOUTH.append((u, v)); MOUTH.append((v, u)); continue
                adj[u].add(v); adj[v].add(u)
    MOUTH[:] = [(u, v) for u, v in MOUTH if u in adj]      # (땅 위의 끝, 굴 안쪽 점)
    seen = set(); ch = []; keys = [n for n in adj if len(adj[n]) != 2]
    for n in keys + list(adj):                            # 뒤쪽은 끝이 없는 고리
        for v in list(adj[n]):
            if (n, v) in seen or (n not in keys and (v, n) in seen): continue
            c = [n, v]; seen |= {(n, v), (v, n)}
            while len(adj[c[-1]]) == 2 and c[-1] != n:
                x = [x for x in adj[c[-1]] if x != c[-2]][0]; seen |= {(c[-1], x), (x, c[-1])}; c.append(x)
            ch.append(np.array(c))
    def off(q): d, j = T.query(q); return d, j, np.einsum('ij,ij->i', q - C[j], nr[j])
    node = {}
    def end(p):                                           # 가닥의 끝: 본선 위는 그대로 · 본선에 붙은 측선 위의 분기점은 비켜 놓음
        k = tuple(p)
        if k not in node:
            d, j, o = off(p[None]); node[k] = p if d[0] < 2.4 or d[0] >= GAP else (C[j[0]] + nr[j[0]] * np.sign(o[0]) * GAP).round(1)
        return node[k]
    res = []; moved = 0
    for c in ch:
        L = np.r_[0, np.cumsum(np.hypot(*np.diff(c, axis=0).T))]; t = np.linspace(0, L[-1], max(2, int(L[-1] / 5) + 1)); q = np.stack([np.interp(t, L, c[:, k]) for k in (0, 1)], 1); d, j, o = off(q)
        if d.max() < 2.6 or np.median(d) < 1.0: res.append((c, True)); continue
        if L[-1] > 60 and len(c) > 2:                     # 꺾인 측선을 12 m 폭으로 부드럽게 (양 끝은 그대로)
            b_ = q[0] + (q[-1] - q[0]) * (t / L[-1])[:, None]; v = q - b_; n = len(v); v = nd.gaussian_filter1d(np.r_[-v[:0:-1], v, -v[-2::-1]], 2.5, axis=0)[n - 1:2 * n - 1]; q = b_ + v; q[0], q[-1] = c[0], c[-1]; d, j, o = off(q)
        a, e = end(c[0]), end(c[-1]); sm = lambda x: (lambda x: x * x * (3 - 2 * x))(np.clip(x / 40, 0, 1))
        w = np.minimum(sm(t) if d[0] < 2.4 else 1, sm(L[-1] - t) if d[-1] < 2.4 else 1) * GAP; s = np.sign(nd.gaussian_filter1d(o, 2)); push = np.where((d < GAP) & (d < w), w - np.abs(o), 0)
        if (L[-1] <= 60 or len(c) == 2) and push.max() < .3 and (a == c[0]).all() and (e == c[-1]).all(): res.append((c, False)); continue
        q = q + nr[j] * (s * nd.gaussian_filter1d(push, 1))[:, None]; q[0], q[-1] = a, e; moved += (push > .3).sum() * 5; res.append((q.round(1), False))
    print('선로 가닥 %d · 본선 %d · 본선에서 비켜 놓은 측선 %d m' % (len(res), sum(m for _, m in res), moved))
    return res
