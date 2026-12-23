"""3 단계가 함께 쓰는 것 — 노선 (평면 · 종단) 계산"""
import shapely, shapely.geometry, shapely.ops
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
GN_TOWN = shapely.geometry.Polygon([[23884, -107605], [24011, -107852], [24024, -107929], [24109, -107814], [24144, -107770], [24144, -107725], [24065, -107643], [24008, -107611], [23922, -107592]])      # 강릉역 앞: 땅속 고속철도 (2017) 의 시설을 뺀 자리 = 논이 아니라 시가지 바닥
PARK = [shapely.geometry.Polygon(q) for q in ([[23904.6, -107617.3], [24011.0, -107820.6], [24034.8, -107887.3], [24048.5, -107877.1], [24110.1, -107804.1], [24144.4, -107757.1], [24142.8, -107725.3], [24096.8, -107674.5], [24077.7, -107668.1], [24039.6, -107706.2], [24014.2, -107693.5], [24046.0, -107652.3], [24065.0, -107644.3], [24061.8, -107639.6], [24011.0, -107614.2], [23950.7, -107594.5], [23904.6, -107594.5]],      # 역 앞
    [[24104.9, -107990.1], [24165.9, -108065.2], [24175.3, -108046.5], [24214.8, -108088.7], [24288.0, -108152.5], [24349.0, -108096.2], [24288.0, -108037.1], [24239.2, -107983.6], [24192.2, -107940.4]], [[24218.5, -107852.2], [24256.1, -107936.6], [24346.2, -108021.1], [24370.6, -108039.9], [24397.8, -108013.6], [24310.5, -107932.9], [24231.7, -107849.3]])]      # 용지로 건너편 두 곳 — 2020 년대 항공사진의 주차장 윤곽
GN_FILL = [shapely.geometry.Polygon(q) for q in ([[24038.3, -107938.5], [24059.9, -108000.5], [24104.9, -107985.5], [24189.4, -107934.8], [24250.4, -107931.0], [24212.9, -107852.2], [24198.8, -107816.5], [24156.6, -107790.2], [24089.0, -107870.9]], [[24060.8, -108008.0], [24156.6, -108103.7], [24173.5, -108051.2], [24164.1, -108066.2], [24104.0, -107993.0]])]      # 지금의 둥근 역을 뺀 자리: 건물과 나무로 채움 (어림)
GN_LAWN = shapely.geometry.Polygon([[24014.2, -107693.5], [24039.6, -107706.2], [24077.7, -107668.1], [24065.0, -107645.3], [24046.0, -107652.3]])      # 주차장 안의 나무 섬
def feats(n): return [f for f in json.load(open(os.path.join(OUT, n)))['features'] if f['geometry'] and f['geometry']['coordinates']]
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
def profile(P, K, gmax, fix=None, up=None, dn=None):           # 종단: 땅 높이에 가깝게 · 매끈하게 · 기울기 ≤ gmax · 굴과 다리에서는 땅을 보지 않음
    n = len(P); h = dem(P); w = np.where(K == '', 1.0, 0.0)
    for k in range(1, 4):                    # 굴 · 다리 입구 가까이는 약하게
        w[k:] = np.minimum(w[k:], np.where(K[:-k] == '', 1, .25)); w[:-k] = np.minimum(w[:-k], np.where(K[k:] == '', 1, .25))
    w = np.maximum(w, 1e-4)
    D1 = sp.diags([-1., 1.], [0, 1], (n - 1, n)) / STEP; D2 = sp.diags([1., -2., 1.], [0, 1, 2], (n - 2, n)) / STEP ** 2
    A = [D1]; lo = [-np.broadcast_to(gmax if dn is None else dn, n)[:-1]]; hi = [np.broadcast_to(gmax if up is None else up, n)[:-1]]      # up · dn = 오르막 · 내리막의 한도를 따로 둘 때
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
    up, dn = g.copy(), g.copy(); up[9720:] = .0005; dn[-42:] = .006      # 통리 → 흥전은 내려가기만 함 (땅 자료의 둔덕을 타고 솟지 않게) · 흥전 인상선은 거의 평평하게
    zA = profile(A, KA, g, None, up, dn); out['A'] = (A, zA, KA)
    prev, zp = A, zA
    for k in 'BC':
        q, K = resample(*L[k]); w = np.ones(len(q)); tr = cKDTree(MOVE[-1][0][-90:]); d, i = tr.query(q[:90]); same = d < .9; same[int(np.argmin(same)) if not same.all() else 90:] = False; tq = q.copy(); m = np.nonzero(same)[0]
        if len(m): c = curve(prev, np.linspace(len(prev) - 91, len(prev) - 1, 1801)); tq[m] = c[cKDTree(c).query(q[m] + MOVE[-1][1][-90:][i[m]])[1]]; w[m] = 60      # 겹치는 인상선은 앞 구간과 같은 자리
        X = align(tq, w); MOVE.append((q, X - q)); P, K = even(X, K); t = cKDTree(prev[-90:]); d, i = t.query(P[:90]); d[:3] = 0; dup = np.zeros(len(P), bool); m = int(np.argmax(d > 5.2)); dup[:m] = True   # 앞 구간의 인상선과 겹치는 부분
        g = np.full(len(P), .0305); g[-6500:] = .0125 if k == 'C' else .0305; up, dn = g.copy(), g.copy(); e_ = len(P) - 60 if k == 'B' else 1930; up[m:e_] = .0005; up[e_:] = .015 if k == 'B' else g[e_:]; dn[e_:] = .003 if k == 'B' else g[e_:]; z = profile(P, K, g, (np.arange(m), zp[-90:][i[:m]]), up, dn)      # 흥전 → 나한정 → 신기도 내려가기만 함 · 나한정 인상선은 15 ‰ 까지
        #     # 신기부터는 냇가와 해안의 평지 = 12.5 ‰ 까지
        out[k] = (P, z, K, dup); prev, zp = P, z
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
# ── 분기 다듬기: 자료의 분기 각은 0 ~ 20° 로 제각각 → 분기마다 46 m 에 걸쳐 4 m 벌어지는 곡선 (8 ~ 10 번 분기기) 으로 · 두 선로를 잇는 건넘선은 S 자로 · 끝이 떨어진 가닥은 이웃 선로에 붙임
_k = lambda p: (round(float(p[0]), 1), round(float(p[1]), 1))
def _len(q): return np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]
def _fine(q, st=1.): d = _len(q); t = np.linspace(0, d[-1], max(2, int(round(d[-1] / st)) + 1)); return np.stack([np.interp(t, d, q[:, j]) for j in (0, 1)], 1)
def _cut(R, s, p):                            # 가닥 s 를 p 에서 가장 가까운 곳에서 둘로 나눔 → 새 마디 (끝에서 3 m 안이면 그 끝)
    q = s[0]; d = _len(q); a, b = q[:-1], q[1:] - q[:-1]; t = np.clip(((p - a) * b).sum(1) / np.maximum((b * b).sum(1), 1e-9), 0, 1); c = a + b * t[:, None]; i = int(np.hypot(*(c - p).T).argmin()); x = d[i] + t[i] * (d[i + 1] - d[i])
    if x < 3: return _k(q[0])
    if x > d[-1] - 3: return _k(q[-1])
    n = np.array(_k(c[i])); far = lambda v: v[np.hypot(*(v - n).T) > .4]; del R[next(i for i, x in enumerate(R) if x is s)]; R += [[np.vstack([far(q[:i + 1]), n]), s[1]], [np.vstack([n, far(q[i + 1:])]), s[1]]]; return tuple(n)
def _at(R, n): return [(s, e) for s in R for e in (0, -1) if _k(s[0][e]) == n]
def _dir(s, e): q = s[0] if e == 0 else s[0][::-1]; d = _len(q); x = min(d[-1], 12.); v = np.array([np.interp(x, d, q[:, j]) for j in (0, 1)]) - q[0]; return v / max(np.hypot(*v), 1e-9)
def _walk(R, n, s, e, L, ban):                # n 에서 가닥 s 쪽으로 가장 곧게 L m
    o = s[0] if e == 0 else s[0][::-1]; used = {id(s), id(ban)}
    while _len(o)[-1] < L:
        d = o[-1] - o[max(len(o) - 3, 0)]; d = d / max(np.hypot(*d), 1e-9); w = [(d @ _dir(x, g), x, g) for x, g in _at(R, _k(o[-1])) if id(x) not in used]
        if not w: break
        c, x, g = max(w, key=lambda r: r[0])
        if c < .9: break
        used.add(id(x)); o = np.vstack([o, (x[0] if g == 0 else x[0][::-1])[1:]])
    return _fine(o)[:int(L) + 1]
def _base(R, n, ban, v):                      # 분기점 n 을 곧게 지나는 선로 = (점들, n 의 번호, 뒤쪽 여유, 앞쪽 여유) — v 쪽이 앞
    w = [(s, e, _dir(s, e)) for s, e in _at(R, n) if s is not ban]
    if len(w) < 2: return None
    a, c = min(((x, y) for i, x in enumerate(w) for y in w[:i]), key=lambda r: r[0][2] @ r[1][2] - (2 if r[0][0][1] and r[1][0][1] else 0))
    if a[2] @ c[2] > -.8: return None
    if a[2] @ v < c[2] @ v: a, c = c, a
    f, b = _walk(R, n, a[0], a[1], 170, ban), _walk(R, n, c[0], c[1], 110, ban); return np.vstack([b[:0:-1], f]), len(b) - 1, _len(c[0][0])[-1] - 4, _len(a[0][0])[-1] - 4
def _side(B): t = np.gradient(nd.gaussian_filter1d(B, 4, axis=0, mode='nearest'), axis=0); t /= np.maximum(np.hypot(*t.T), 1e-9)[:, None]; return np.c_[t[:, 1], -t[:, 0]]
def _node(R, p, ban):                         # p 에서 가장 가까운 (ban 이 아닌) 가닥을 나눔
    s = min((s for s in R if s is not ban), key=lambda s: np.hypot(*(_fine(s[0]) - p).T).min() if np.hypot(*(s[0] - p).T).min() < 200 else 1e9); return _cut(R, s, np.asarray(p))
def ease(res, C):
    T = cKDTree(C); R = []; cnt = [0, 0, 0, 0]; cut = []
    for q, m in res:                          # 뾰족하게 되돌아오는 곳 (자료가 잘린 분기) 은 두 가닥으로 나누고 한쪽을 7 m 줄임
        q = np.asarray(q, float); v = np.diff(q, axis=0); a = np.abs((np.diff(np.arctan2(*v.T)) + np.pi) % (2 * np.pi) - np.pi); b = np.nonzero(a > 1.8)[0]; L = _len(q)
        if m or not len(b) or min(L[b[0] + 1], L[-1] - L[b[0] + 1]) < 20: cut.append((q, m)); continue
        x = _fine(q[b[0] + 1:]); cut += [(q[:b[0] + 2], m), (np.vstack([x[7::4], q[-1]]), m)]
    for q, m in cut:
        q = np.asarray(q, float)
        if m: x = _fine(q, 5.); d, j = T.query(x); x = np.where(d[:, None] < 2.6, C[j], x); x[0], x[-1] = [C[j[i]] if d[i] < 2.4 else q[i] for i in (0, -1)]; q = x
        else:                                 # 되짚어 돌아오는 점을 뺌
            for _ in range(8):
                v = np.diff(q, axis=0); a = np.abs((np.diff(np.arctan2(*v.T)) + np.pi) % (2 * np.pi) - np.pi); bad = np.nonzero(a > .9)[0]
                if not len(bad) or len(q) < 4: break
                q = np.delete(q, bad[0] + 1, 0)
            d, j = T.query(q[[0, -1]]); q = q.copy()
            for i in (0, 1):
                if d[i] < 2.4: q[-i] = C[j[i]]
        q = q.round(1); q = q[np.r_[True, np.hypot(*np.diff(q, axis=0).T) > .05]]
        if len(q) > 1: R.append([q, m])
    deg = lambda s, e: len(_at(R, _k(s[0][e])))
    for s in list(R):                         # 1.4 m 안에서 끊긴 끝 → 이웃 가닥에 붙임
        if s[1] or not any(x is s for x in R): continue
        for e in (0, -1):
            p = s[0][e]
            if deg(s, e) > 1: continue
            near = [np.hypot(*(_fine(x[0]) - p).T).min() if x is not s and np.hypot(*(x[0] - p).T).min() < 200 else 9 for x in R]
            if min(near) < 1.4: s[0] = s[0].copy(); s[0][e] = _node(R, p, s); cnt[0] += 1
    for s in list(R):                         # 양 끝이 본선 곁에서 끊긴 교행선 → 두 끝을 본선에 이음
        L = _len(s[0])[-1]
        if s[1] or L < 200 or deg(s, 0) > 1 or deg(s, -1) > 1 or max(T.query(s[0][[0, -1]])[0]) > 13: continue
        q = _fine(s[0])
        for e in (0, -1):
            x = q[::-1] if e else q; x = x[66:]; d, j = T.query(x[0]); d2, j2 = T.query(x[8]); g = 1 if j < j2 else -1; W = max(46, 10.5 * d); u = np.arange(0, W + 1, 3.); h = u / W; h = h * h * (3 - 2 * h); jj = np.clip(j - (g * (W - u) / .5).round().astype(int), 0, len(C) - 1)
            o = _side(C[::2]); v = x[0] - C[j]; sg = np.sign(v @ o[j // 2]); a = C[jj] + o[np.minimum(jj // 2, len(o) - 1)] * (sg * d * h)[:, None]; q = np.vstack([a, x]); q = q[::-1] if e else q
        s[0] = q.round(1); cnt[1] += 1
        for e in (0, -1): s[0][e] = _node(R, s[0][e], s)
    R = [s for s in R if s[1] or deg(s, 0) > 1 or deg(s, -1) > 1 or _len(s[0])[-1] > 300 or T.query(s[0])[0].min() < 20]      # 아무 데도 닿지 않는 짧은 조각은 버림
    done = set()                              # 가닥을 나누면 이웃 분기의 가닥도 바뀌므로 세 번 되풀이
    for _ in range(3):
        jobs = [(n, s) for n in {_k(s[0][e]) for s in R for e in (0, -1)} for s, e in _at(R, n) if not s[1] and len(_at(R, n)) > 2]
        for n, s in sorted(jobs, key=lambda r: r[0]):
            if not any(x is s for x in R): continue
            w = [e for e in (0, -1) if _k(s[0][e]) == n]
            if len(w) != 1 or n in done: continue
            e = w[0]; D = _fine(s[0] if e == 0 else s[0][::-1]); v = _dir(s, e); others = [(x, g) for x, g in _at(R, n) if x is not s]
            B = _base(R, n, s, v)
            if B is None: continue
            c = min(((_dir(x, g) @ _dir(y, h), id(x), id(y)) for i, (x, g) in enumerate(others) for y, h in others[:i]), default=None); mine = min(v @ _dir(x, g) for x, g in others)
            if not s[1] and c and mine < c[0] - .002 and len(others) == 2: continue      # 이 가닥이 곧게 지나는 쪽 = 분기하는 것은 다른 가닥
            B, i0, bk, fw = B; nr = _side(B); d, j = cKDTree(B).query(D); of = np.einsum('ij,ij->i', D - B[j], nr[j]); z_ = np.nonzero(j >= len(B) - 3)[0]; of[z_[0] if len(z_) else len(of):] = 0; of[160:] = 0; sg = np.sign(of[np.abs(of).argmax()]) or 1; of = of * sg; far = _k(D[-1])
            B2 = _base(R, far, s, v) if len(D) < 95 and len(_at(R, far)) > 2 and 2.5 < of[-1] < 9.5 else None
            if B2 is not None:                    # 건넘선
                B2, i2, bk2, fw2 = B2; W = np.clip(11 * of[-1], 42, 80); um = (i0 + j[-1]) / 2; u0 = int(np.clip(um - W / 2, i0 - max(bk, 0), i0 + max(fw, 0))); u1 = int(np.clip(um + W / 2, max(u0 + 26, 0), len(B) - 1)); t2 = cKDTree(B2); j1 = int(np.clip(t2.query(B[u1])[1], i2 - max(bk2, 0), i2 + max(fw2, 0))); u1 = int(cKDTree(B).query(B2[j1])[1])
                if u1 - u0 < 20: continue
                u = np.unique(np.r_[np.arange(u0, u1, 3), u1]); h = (u - u0) / (u1 - u0); h = (h * h * (3 - 2 * h))[:, None]; q = B[u] * (1 - h) + B2[t2.query(B[u])[1]] * h; cnt[3] += 1; two = True
            else:
                hit = np.nonzero(of > 3.7)[0]
                if not len(hit) or hit[0] > 150: continue
                t4 = int(hit[0]); u4 = int(j[t4]); o4 = float(of[t4]); t5 = min(t4 + 5, len(D) - 1); m4 = float(np.clip((of[t5] - of[max(t4 - 5, 0)]) / max(j[t5] - j[max(t4 - 5, 0)], 1), 0, .17)); u0 = int(np.clip(u4 - 46, i0 - max(bk, 0), i0 + max(fw, 0))); W = u4 - u0
                if W < 16: continue
                u = np.unique(np.r_[np.arange(u0, u4, 3), u4]); h = (u - u0) / W; y = o4 * h * h * (3 - 2 * h) + m4 * W * (h ** 3 - h * h); y = np.maximum(y, 0); q = np.vstack([B[u] + nr[u] * (sg * y)[:, None], D[t4 + 3:-3:4], D[-1:]]); cnt[2] += 1; two = False
            q[-1] = D[-1] if not two else q[-1]; s[0] = q
            a = _node(R, q[0], s); q[0] = a; done.add(a)
            if two: b = _node(R, q[-1], s); q[-1] = b; done.add(b)
            q = np.r_[q[:1], q[1:-1].round(1), q[-1:]]; k = np.hypot(*(q[1:-1] - q[0]).T) > 1.2; k &= np.hypot(*(q[1:-1] - q[-1]).T) > 1.2; q = np.vstack([q[:1], q[1:-1][k], q[-1:]]); s[0] = q if e == 0 else q[::-1]
    for s in R:                               # 남은 꺾임은 그 둘레만 폄 (양 끝은 그대로)
        q = s[0]
        if s[1] or len(q) < 6: continue
        for _ in range(12):
            v = np.diff(q, axis=0); a = np.abs((np.diff(np.arctan2(*v.T)) + np.pi) % (2 * np.pi) - np.pi); k = nd.binary_dilation(a > .07, iterations=3)
            if a.max() < .07: break
            w = np.zeros(len(q)); w[1:-1] = k * .5; q = q + w[:, None] * (np.r_[q[:1], (q[:-2] + q[2:]) / 2, q[-1:]] - q)
        s[0] = np.r_[q[:1], q[1:-1].round(2), q[-1:]]
    print('분기 다듬음: 붙인 끝 %d · 이은 교행선 %d · 분기 %d · 건넘선 %d' % tuple(cnt)); return [(np.asarray(s[0]), s[1]) for s in R]
def rails(P, GAP=4.0):
    """선로 자료를 분기점 사이의 가닥으로 나눔 → [(점들, 본선인가)] · 본선에 너무 붙은 측선은 GAP m 까지 비켜 놓음 (본선에서 갈라지는 40 m 는 서서히)
       거리는 10 m 점이 아니라 실제 곡선에서 잼 — 점에서 재면 본선이 측선으로 잡혀 침목이 겹침"""
    import collections
    C = main_curve(P); T = cKDTree(C); tg = np.gradient(C, axis=0); tg /= np.hypot(*tg.T)[:, None]; nr = np.c_[tg[:, 1], -tg[:, 0]]; adj = collections.defaultdict(set)
    U = np.concatenate([warp(xz(shapely.get_coordinates(shapely.segmentize(shapely.geometry.shape(f['geometry']), 2)))) for f in feats('p_tunnel.geojson')]); U = U[T.query(U)[0] > 2.6]; U = cKDTree(U); MOUTH.clear()      # 본선이 아닌 굴 (솔안터널 등) = 땅 위에 놓지 않음
    gn = np.hypot(*(P[-1] - [24027., -107898.])) < 80      # 옛 강릉역
    for f in feats('p_rail.geojson'):
        if '강삭' in (f['properties'].get('name') or ''): continue      # 관광용 강삭철도 (뒷날 생김)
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
    if gn:                                                # 옛 강릉역 구내 (2014 년에 걷혀 지도에 없음): 시내 쪽 두 가닥 (본선과의 사이가 섬식 승강장) · 그 바깥에 역사 앞에서 끝나는 화물 두 가닥
        n = len(P); tn_ = np.gradient(P, axis=0); tn_ /= np.hypot(*tn_.T)[:, None]; ez = lambda x: (lambda x: x * x * (3 - 2 * x))(np.clip(x, 0, 1)); v = np.concatenate([c for c, m in res if m])
        def at(g, o): g = np.asarray(g); k = np.minimum(g, n - 1); return P[k] + tn_[k] * (STEP * (g - k))[:, None] + np.c_[tn_[k][:, 1], -tn_[k][:, 0]] * np.asarray(o)[:, None]      # 노선 끝 너머는 곧게
        for sd, rows in ((-1, ((40, 8.4, 9, -2), (0, 13., 7, -4), (0, 17.6, 6, -14), (0, 22.2, 6, -15))),):
            prev, o0 = None, 0.
            for back, o1, m_, end_ in rows:
                if prev is None: a = v[np.hypot(*(v - P[n - back]).T).argmin()]; g0 = int(np.hypot(*(P - a).T).argmin())
                else: a = prev[pe + 1]; g0 = pg + pe + 1
                g = np.arange(g0 + 1, n + end_); q = np.vstack([a, at(g, sd * (o0 + (o1 - o0) * ez((g - g0) / m_)))]).round(1); res.append((q, False)); prev, pg, pe, o0 = q, g0, m_, o1
    print('선로 가닥 %d · 본선 %d · 본선에서 비켜 놓은 측선 %d m' % (len(res), sum(m for _, m in res), moved))
    return ease(res, C)
LIM = 900.                                                # 본선에서 갈라져 나가는 노선을 이만큼까지 이음 (흐림이 950 m 부터라 그 뒤는 안 보임)
def branches(P, Z, K, rs, wet):
    """본선에서 60 m 넘게 멀어지는 가닥 (중앙선 · 경북선 · 태백선 · 삼척선 …) 을 10 m 점으로 나누고 제 높이를 셈 → [x, z, y, 기울기, 방위, 다리, 본선 거리, 번호]
       본선 60 m 안은 본선 높이 · 그 밖은 땅을 따라 완만하게 (30 ‰ 안쪽으로 당김) · 나란한 선로는 같은 높이 · 땅이 14 m 넘게 높으면 굴 = 거기서 끝"""
    C = main_curve(P); T = cKDTree(C); tp = cKDTree(P); hd = np.gradient(P, axis=0); br = np.nonzero(np.hypot(*np.diff(P, axis=0).T) > 15)[0]; sl = np.gradient(nd.gaussian_filter1d(Z, 1)) / STEP
    for b in br: hd[b] = P[b] - P[b - 1]; hd[b + 1] = P[b + 2] - P[b + 1]; sl[max(b - 4, 0):b + 6] = 0
    hd /= np.hypot(*hd.T)[:, None]; pts, key, E, ln = [], {}, [], []
    def node(p, share):
        k = tuple(np.round(p, 1))
        if share and k in key: return key[k]
        pts.append(p); n = len(pts) - 1
        if share: key[k] = n
        return n
    for li, (c, m) in enumerate(rs):
        if m: continue
        c = np.asarray(c, float); d = np.r_[0, np.cumsum(np.hypot(*np.diff(c, axis=0).T))]; t = np.linspace(0, d[-1], max(2, int(round(d[-1] / STEP)) + 1)); q = np.stack([np.interp(t, d, c[:, j]) for j in (0, 1)], 1); dm = T.query(q)[0]
        prev = None; low = dm.max() < 60; it_ = tp.query(q)[1]      # 역 구내의 짧은 측선도 함께 (이미 놓인 침목은 3 단계에서 거름)
        for k, p in enumerate(q):
            if dm[k] > LIM or low and K[it_[k]] == 'T': prev = None; continue
            n = node(p, k in (0, len(q) - 1))
            if prev is not None and prev != n: E.append((prev, n)); ln.append(li)
            prev = n
    X = np.array(pts); E = np.array(E); n = len(X); L = np.maximum(np.hypot(*(X[E[:, 1]] - X[E[:, 0]]).T), 1.); dm = T.query(X)[0]; i = tp.query(X)[1]; h = dem(X); w8 = wet(X)
    near = (dm < 60) & ((K[i] != 'T') | (dm < 20)); y0 = Z[i] + sl[i] * np.clip(np.einsum('ij,ij->i', X - P[i], hd[i]), -6, 6)
    A = sp.csr_matrix((np.r_[-1 / L, 1 / L], (np.r_[np.arange(len(E))] .tolist() * 2, np.r_[E[:, 0], E[:, 1]])), (len(E), n))      # 마디의 기울기
    nb = [[] for _ in range(n)]
    for e, (a, b) in enumerate(E): nb[a].append(e); nb[b].append(e)
    r, c, v = [], [], []; k = 0
    for a in range(n):                                    # 이어지는 두 마디의 기울기 차 = 굽이 (분기점은 가장 곧은 쌍)
        for x in range(len(nb[a])):
            for y in range(x):
                u = [X[E[e][0] + 0] + X[E[e][1]] - 2 * X[a] for e in (nb[a][x], nb[a][y])]
                if u[0] @ u[1] > -.8 * np.hypot(*u[0]) * np.hypot(*u[1]): continue
                sg = [1 if E[e][0] == a else -1 for e in (nb[a][x], nb[a][y])]; r += [k, k]; c += [nb[a][x], nb[a][y]]; v += [sg[0], sg[1]]; k += 1
    B = sp.csr_matrix((v, (r, c)), (k, len(E))) @ A; pr = cKDTree(X).query_pairs(8., output_type='ndarray'); es = {tuple(sorted(e)) for e in E.tolist()}; pr = np.array([q for q in pr.tolist() if tuple(sorted(q)) not in es]).reshape(-1, 2)
    Q = sp.csr_matrix((np.r_[np.ones(len(pr)), -np.ones(len(pr))], (np.r_[np.arange(len(pr)), np.arange(len(pr))], pr.T.ravel())), (len(pr), n)); wd = np.where(w8, .05, 1.); wf = np.where(near, 1e4, 0); gs = np.zeros(len(E)); ge = np.full(len(E), 1.); wh = wd.copy()
    for it in range(30):
        M = sp.diags(wh + wf) + 4e5 * B.T @ B + A.T @ sp.diags(ge) @ A + 3 * Q.T @ Q; z = spsolve(M.tocsc(), wh * h + wf * y0 + A.T @ (ge * gs)); g = A @ z; gs = np.clip(g, -.028, .028); ge = np.where(np.abs(g) > .028, np.minimum(ge * 2, 1e7), ge); wh = wd / np.maximum(1, np.abs(z - h) / 5)
    tun = (h - z > 14) & (dm > 60); ok = ~tun; G = sp.coo_matrix((ok[E[:, 0]] & ok[E[:, 1]], (E[:, 0], E[:, 1])), (n, n))
    from scipy.sparse.csgraph import connected_components
    lb = connected_components(G, directed=False)[1]; good = {l for l in lb[near & ok]}; keep = ok & np.isin(lb, list(good))
    rd = [cKDTree(X[keep])] if keep.any() else []; out = []
    for a in np.nonzero(keep)[0]:
        es_ = nb[a]; e = max(es_, key=lambda e: L[e]) if es_ else None
        if e is None: continue
        v = X[E[es_[0]][1]] - X[E[es_[0]][0]]
        if len(es_) == 2: u = [X[E[e][1]] - X[E[e][0]] for e in es_]; v = u[0] / np.hypot(*u[0]) + np.sign(u[0] @ u[1]) * u[1] / np.hypot(*u[1])
        v = v / np.hypot(*v); gr = float(np.mean([g[e] * np.sign((X[E[e][1]] - X[E[e][0]]) @ v) for e in es_])); out.append([X[a, 0], X[a, 1], z[a], gr, np.degrees(np.arctan2(*v)), float(w8[a] or z[a] - h[a] > 7), dm[a], i[a]])
    mo = [(X[a].tolist(), X[b].tolist()) for e in E for a, b in (e, e[::-1]) if keep[a] and tun[b]]
    print('분기 노선 점 %d · 가장 가파름 %.1f ‰ · 95%% %.1f ‰ · 땅과의 차 %.1f ~ %.1f · 다리 점 %d · 굴 %d' % (len(out), np.abs(g).max() * 1e3, np.percentile(np.abs(g), 95) * 1e3, (z - h)[keep].min(), (z - h)[keep].max(), sum(o[5] for o in out), len(mo)))
    return np.array(out), mo
