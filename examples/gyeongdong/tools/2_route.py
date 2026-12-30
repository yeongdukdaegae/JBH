#!/usr/bin/env python3
"""2 단계 — 노선  (python3 tools/2_route.py)  노선도 (초록 선) → 실제 좌표 · 종단면도 (연두 선) → 레일 높이 · 배선도 → 역마다의 선로 배치
build/10.png 배선도 · 11.png 종단면도 · 12.png 노선도 = 사용자가 준 그림 (저장소에는 넣지 않음)
좌표: x = 동 · z = 남 · y = 해발 + 20 (m) · 원점 = 판교역 · 결과 build/route.npz (10 m 점) · data/*.json"""
import json, math, os, numpy as np, scipy.ndimage as nd
from scipy.interpolate import UnivariateSpline, PchipInterpolator
from PIL import Image
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); B = R + '/build/'
SEA = 20; LON0, LAT0 = 127.1112, 37.3947; KX, KZ = 111320 * math.cos(math.radians(37.3)), 110990
xz = lambda lo, la: ((np.asarray(lo) - LON0) * KX, -(np.asarray(la) - LAT0) * KZ)
# 역: 이름, 영문, 노선도에서 읽은 대강의 자리 (px), 배치, 등급 (1 급행 · 2 특급)
S = [('청량리', 'Cheongnyangni', 118, 91, 'C', 3), ('답십리', 'Dapsimni', 125, 114, 'A', 0), ('성수', 'Seongsu', 130, 154, 'B', 1), ('청담사거리', 'Cheongdam-sageori', 125, 181, 'A', 0), ('종합운동장', 'Sports Complex', 153, 210, 'C', 3), ('수서', 'Suseo', 190, 250, 'C', 3), ('자곡', 'Jagok', 196, 270, 'A', 0), ('세곡', 'Segok', 190, 288, 'A', 0), ('고등', 'Godeung', 185, 349, 'B', 0), ('금토', 'Geumto', 182, 379, 'A', 0), ('삼평', 'Sampyeong', 193, 394, 'D', 0), ('판교', 'Pangyo', 201, 410, 'E', 3), ('성남', 'Seongnam', 213, 413, 'D', 0), ('서현', 'Seohyeon', 222, 421, 'Q', 3), ('분당', 'Bundang', 228, 440, 'D', 0), ('내정', 'Naejeong', 218, 450, 'F', 1), ('한솔', 'Hansol', 212, 468, 'D', 0), ('구미', 'Gumi', 208, 505, 'D', 0), ('단국대', 'Dankook Univ.', 218, 534, 'F', 1), ('마북', 'Mabuk', 221, 561, 'D', 0), ('언남', 'Eonnam', 213, 579, 'D', 0), ('기흥', 'Giheung', 208, 610, 'E', 3), ('보라', 'Bora', 200, 654, 'A', 0), ('고매', 'Gomae', 200, 674, 'B', 1), ('영천', 'Yeongcheon', 184, 724, 'A', 0), ('동탄', 'Dongtan', 183, 739, 'E', 3), ('여울', 'Yeoul', 185, 760, 'A', 0), ('송동', 'Songdong', 195, 787, 'B', 1), ('남사', 'Namsa', 212, 915, 'C', 3), ('공도', 'Gongdo', 287, 1075, 'C', 3)]
KM = [104, 124.5, 155.3, 178, 210.5, 253, 269.5, 284.5, 331.5, 354.5, 369, 383, 392.5, 401.5, 421, 431.5, 447.5, 476.5, 500.5, 521, 536.5, 561, 595, 610, 650.5, 661.5, 678.5, 700, 801, 945.5]      # 종단면도의 역 눈금 (px)
def dem(p, sig=1.2, C={}):                              # 해발 (m)
    if not C: J = json.load(open(B + 'dem.json')); C.update(J=J, A=np.load(B + 'dem.npy'))
    if sig not in C: C[sig] = nd.gaussian_filter(C['A'], sig)
    J = C['J']; p = np.asarray(p, float); lo = p[..., 0] / KX + LON0; la = -p[..., 1] / KZ + LAT0; n = 2 ** J['Z']; return nd.map_coordinates(C[sig], [((1 - np.arcsinh(np.tan(np.radians(la))) / np.pi) / 2 * n - J['y0']) * 256 - .5, ((lo + 180) / 360 * n - J['x0']) * 256 - .5], order=1, mode='nearest')
def main():
    a = np.asarray(Image.open(B + '12.png').convert('RGB')).astype(int); gr = (a[..., 1] - np.maximum(a[..., 0], a[..., 2]) > 45) | ((a[..., 1] > 130) & (a[..., 1] - a[..., 2] > 90) & (a[..., 1] - a[..., 0] > 25)); gr[970:, :160] = 0
    ctr = []
    for n, e, u, v, *_ in S:                           # 역 동그라미의 흰 속
        yy, xx = np.mgrid[v - 4:v + 5, u - 4:u + 5]; w = np.clip(a[yy, xx].min(-1) - 170, 0, 85) * (np.hypot(yy - v, xx - u) < 3.6); ctr.append(((w * xx).sum() / max(w.sum(), 1), (w * yy).sum() / max(w.sum(), 1)))
    C = np.array(ctr); print('동그라미 어긋남 px', np.abs(C - np.array([(q[2], q[3]) for q in S])).max(0).round(1))
    # 노선도 → 실제 좌표: 실존 역으로 배율과 옮김을 맞춤 (회전 없음 · 웹 메르카토르)
    REF = [(C[0], 127.0470, 37.5802), (C[5], 127.1018, 37.4873), (C[11], 127.1112, 37.3947), (C[21], 127.1160, 37.2757), (C[25], 127.0957, 37.2004), ((96, 728), 127.0335, 37.2069), ((139.5, 832), 127.0664, 37.1455), ((122.5, 952), 127.0543, 37.0757)]
    M = lambda la: np.arcsinh(np.tan(np.radians(la))); p = np.array([r[0] for r in REF], float); lo = np.array([r[1] for r in REF]); la = np.array([r[2] for r in REF]); k = np.polyfit(np.r_[p[:, 0] - p[:, 0].mean(), -(p[:, 1] - p[:, 1].mean())], np.r_[np.radians(lo) - np.radians(lo).mean(), M(la) - M(la).mean()], 1)[0]
    x0 = (np.radians(lo) - k * p[:, 0]).mean(); y0 = (M(la) + k * p[:, 1]).mean(); geo = lambda q: xz(np.degrees(x0 + k * q[:, 0]), np.degrees(np.arctan(np.sinh(y0 - k * q[:, 1])))); e = np.array(geo(p)) - np.array(xz(lo, la)); print('기준역 어긋남 m', np.hypot(*e).round().tolist(), '1 px =', round(k * 6378137 * math.cos(math.radians(37.3)), 1), 'm')
    # 역의 실제 좌표 · 거리 · 레일 높이 (data/singyeongbu_stations.json = 사용자가 준 자료) 로 노선도를 다시 맞춤
    SJ = {q['name']: q for q in json.load(open(R + '/data/singyeongbu_stations.json'))['stations'] if q['role'] == 'station'}; sj = [SJ[s[0]] for s in S]; TR = np.array(xz([q['lon'] for q in sj], [q['lat'] for q in sj])).T; KMJ = np.array([q['km_from_cheongnyangni'] for q in sj]); RL = np.array([q['rail_level_m'] for q in sj], float)
    AF = np.linalg.lstsq(np.c_[C, np.ones(len(C))], TR, rcond=None)[0]; geo = lambda q: tuple((np.c_[np.asarray(q, float), np.ones(len(q))] @ AF).T); print('노선도 역 ↔ 자료 좌표 어긋남 m', np.hypot(*(np.array(geo(C)) - TR.T)).round().astype(int).tolist())
    # 초록 선 따라가기: 역 사이를 가장 싼 길 (초록 위가 쌈) 로 이음
    from skimage.graph import route_through_array as rt
    w = nd.gaussian_filter(gr.astype(float), 1.0); cost = 1 / (.02 + w) ** 2; path = []
    for i in range(len(C) - 1): q = rt(cost, tuple(np.round(C[i][::-1]).astype(int)), tuple(np.round(C[i + 1][::-1]).astype(int)), fully_connected=True, geometric=True)[0]; path += [tuple(C[i])] + [(x, y) for y, x in q[2:-2]]
    path = np.array(path + [tuple(C[-1])], float); X = np.array(geo(path)).T; d = np.r_[0, np.cumsum(np.hypot(*np.diff(X, axis=0).T))]; keep = np.r_[True, np.diff(d) > 1]; X, d = X[keep], d[keep]
    st = TR; qi = [int(np.hypot(*(X - np.array(geo(C[i:i + 1])).ravel()).T).argmin()) for i in range(len(C))]; X = X + np.stack([np.interp(d, d[qi], (TR - X[qi])[:, i]) for i in (0, 1)], 1); d = np.r_[0, np.cumsum(np.hypot(*np.diff(X, axis=0).T))]
    # 곡선: 지도의 픽셀 계단을 펴는 매끄러운 곡선 (굽음이 이어짐) · 역 앞뒤 ±140 m 는 꼿꼿하게 (굽음에 큰 벌)
    from scipy.spatial import cKDTree; import scipy.sparse as sp, scipy.sparse.linalg as sl
    def smooth(f, w, W, lam, lvl=None):
        n = len(f); D2 = sp.diags([1, -2, 1], [0, 1, 2], shape=(n - 2, n)); A = sp.diags(w) + lam * D2.T @ sp.diags(W[1:-1]) @ D2
        if lvl is not None: D1 = sp.diags([-1, 1], [0, 1], shape=(n - 1, n)); A = A + D1.T @ sp.diags(lvl[1:]) @ D1
        return sl.spsolve(A.tocsc(), sp.diags(w) @ f)
    n = int(d[-1] // 10) + 1; Y = np.stack([np.interp(np.arange(n) * 10., d, X[:, i]) for i in (0, 1)], 1); u0 = (Y[0] - Y[40]) / np.hypot(*(Y[0] - Y[40])); u1 = (Y[-1] - Y[-41]) / np.hypot(*(Y[-1] - Y[-41]))
    # 청량리 북쪽 (광운대 기지 방면): 경원선 선로 모양을 따라 선로와 굴만 3.5 km
    import heapq, collections; nb = collections.defaultdict(dict)
    for r in json.load(open(B + 'gw.json')):
        if r['g']['type'] != 'LineString' or r['c'] != 'standard_gauge' or r['n'] in ('망우선', '중앙선'): continue
        c_ = [tuple(np.round(xz(*q), 1)) for q in r['g']['coordinates']]; w_ = 1 if r['n'] == '경원선' else 1.5
        for a_, b_ in zip(c_, c_[1:]): L_ = float(np.hypot(a_[0] - b_[0], a_[1] - b_[1])); nb[a_][b_] = nb[b_][a_] = L_ * w_
    V_ = list(nb); T_ = cKDTree(np.array(V_)); JA = {q['name']: q for q in json.load(open(R + '/data/singyeongbu_stations.json'))['stations']}; e_ = V_[T_.query(np.array(xz(JA['광운대']['lon'], JA['광운대']['lat'])))[1]]; s_ = V_[T_.query(Y[0])[1]]; D_ = {s_: 0}; pv = {}; hq = [(0, s_)]
    while hq:
        q_, u_ = heapq.heappop(hq)
        if u_ == e_: break
        for v_, w_ in nb[u_].items():
            if q_ + w_ < D_.get(v_, 1e18): D_[v_] = q_ + w_; pv[v_] = u_; heapq.heappush(hq, (q_ + w_, v_))
    o_ = [e_]
    while o_[-1] != s_: o_.append(pv[o_[-1]])
    o_ = np.array(o_[::-1]); d_ = np.r_[0, np.cumsum(np.hypot(*np.diff(o_, axis=0).T))]; k_ = np.r_[True, np.diff(d_) > .05]; q_ = np.arange(200, 3500, 10.); NO = np.stack([np.interp(q_, d_[k_], o_[k_, i]) for i in (0, 1)], 1); print('경원선 따라 북쪽', d_[-1].round(), 'm 중', len(NO) * 10, '첫 점이 청량리에서', np.hypot(*(o_[0] - Y[0])).round())
    P = np.r_[NO[::-1], Y[4:], [Y[-1] + u1 * 10 * i for i in range(1, 61)]]
    for it in range(3):
        n = len(P); sg = cKDTree(P).query(st)[1]; W = np.ones(n); w = np.full(n, 1.)
        for q in sg: W[max(q - 14, 0):q + 15] = 1e6; w[max(q - 14, 0):q + 15] = .3; w[q] = 400
        if it: w *= .02
        Q = smooth(P, w, W, [33 ** 4 / 4, 200, 2][it]); d = np.r_[0, np.cumsum(np.hypot(*np.diff(Q, axis=0).T))]; n = int(d[-1] // 10); P = np.stack([np.interp(np.arange(n) * 10., d, Q[:, i]) for i in (0, 1)], 1)
    dd, sg = cKDTree(P).query(st); t = np.unwrap(np.arctan2(*np.gradient(P, axis=0).T)); rad = 10 / np.maximum(np.abs(nd.gaussian_filter1d(np.gradient(t), 2)), 1e-5)
    print('역이 노선에서 떨어진 거리 m', dd.round().astype(int).tolist()); print('자료와 거리 차 km', (KMJ - (sg - sg[0]) / 100).round(1).tolist()); print('번호', sg.tolist(), '길이 km', round(n / 100, 1), '급한 곡선 m', np.sort(rad)[[0, 100, 400]].round(), '역 곡선 m', min(int(rad[max(q - 12, 0):q + 13].min()) for q in sg))
    # 높이: 종단면도의 연두 선 (0 m = 283.4 px · 50 m = 33.4 px)
    v = np.asarray(Image.open(B + '11.png').convert('RGB')).astype(float); m = np.clip((v[..., 1] - v[..., 2]) / 200, 0, 1) * (v[..., 1] - v[..., 0] > 20); m[:96] = 0; m[310:] = 0; ys = np.arange(m.shape[0])[:, None]; w = m.sum(0); yl = (m * ys).sum(0) / np.maximum(w, 1e-6); ok = (w > .8) & (np.arange(len(w)) > 42) & (np.arange(len(w)) < 1041)
    pxs = np.nonzero(ok)[0]; kz = np.array(KM); alt = lambda px: (283.4 - np.interp(px, pxs, yl[pxs])) * 50 / 33.4
    gp = PchipInterpolator(np.r_[0, sg, n - 1], np.r_[kz[0] - sg[0] * 10 / 84.92, kz, kz[-1] + (n - 1 - sg[-1]) * 10 / 84.92])(np.arange(n)); h = alt(gp)
    h = h + PchipInterpolator(np.r_[0, sg, n - 1], np.r_[(RL - h[sg])[0], RL - h[sg], (RL - h[sg])[-1]])(np.arange(n)); W = np.ones(n); lv = np.zeros(n)      # 역의 레일 높이는 자료 값
    for q in sg: W[max(q - 14, 0):q + 15] = 1e5; lv[max(q - 13, 0):q + 14] = 1e5              # 역은 평평하게
    h = smooth(h, np.ones(n), W, 14 ** 4 / 4, lv)
    h = h + SEA; gd = np.gradient(h) * 100; print('레일 높이', h.min().round(1), h.max().round(1), '기울기 ‰ 최대', np.abs(gd).max().round(1)); print('역 높이 (해발)', (h[sg] - SEA).round().astype(int).tolist())
    band = v[88]; kind_px = np.where((band[:, 2] > 95) & (band[:, 0] < 125), 'U', np.where(band[:, 0] - band[:, 1] > 15, 'M', 'G')); print('띠', {c: int((kind_px[104:955] == c).sum()) for c in 'UMG'}); kd = kind_px[np.clip(np.round(gp).astype(int), 0, 1046)]; e_ = np.nonzero(kd[1:] != kd[:-1])[0] + 1; print([(int(a), kd[a]) for a in np.r_[0, e_]])
    # 지상 구간: 지도 1 픽셀이 65 m 라 산허리를 못 비킴 → 종단면도의 레일 높이와 실제 땅이 맞는 쪽으로 옆으로 옮김 (가장 싼 길 찾기)
    ga = 5480; off = np.arange(-720, 721, 15.); T_ = np.gradient(P, axis=0); T_ /= np.linalg.norm(T_, axis=1, keepdims=True); RT = np.stack([-T_[:, 1], T_[:, 0]], 1); ks = np.arange(ga, n, 6); E = np.stack([dem(P[ks] + RT[ks] * o) for o in off], 1); q = E - (h[ks, None] - SEA) + .5
    M = np.isin(kd[ks], ['M'])[:, None]; c = np.where(M, np.clip(12 - q, 0, 40) * .12, np.where(q > 0, np.clip(q, 0, 40) * 1.5 + 6 * (q > 9), np.clip(-q, 0, 30))) + np.abs(off) * .004; pin = np.zeros(len(ks)); pin[:4] = 1; [pin.__setitem__(np.abs(ks - q_) < 15, 5) for q_ in sg[-2:]]; c = c + pin[:, None] * np.abs(off); stp = (off[:, None] - off[None]) ** 2 / 75; cst = c[0]; bk = []
    for i in range(1, len(ks)): t_ = cst[None] + stp; j = t_.argmin(1); bk.append(j); cst = t_[np.arange(len(off)), j] + c[i]
    j = cst.argmin(); o = [j]
    for b_ in bk[::-1]: j = b_[j]; o.append(j)
    o = np.interp(np.arange(n), ks, off[np.array(o[::-1])], left=0); Q0 = P + RT * o[:, None]
    for it in range(2):
        W = np.ones(n); w = np.full(n, 1.)
        for q_ in sg: W[max(q_ - 14, 0):q_ + 15] = 1e6; w[q_] = 1e4
        w[:ga - 60] = 1e4; Q = smooth(Q0, w, W, 15 ** 4 / 4)
    d = np.r_[0, np.cumsum(np.hypot(*np.diff(Q, axis=0).T))]; g1 = np.interp(np.arange(n), np.arange(n), d) / 10; n2 = int(d[-1] // 10); u = np.interp(np.arange(n2) * 10., d, np.arange(n)); f_ = lambda a: np.interp(u, np.arange(n), a); P = np.stack([f_(Q[:, 0]), f_(Q[:, 1])], 1); h = f_(h); kd = kd[np.round(u).astype(int)]; gp = f_(gp); sg = np.round(g1[sg]).astype(int); n = n2
    t = np.unwrap(np.arctan2(*np.gradient(P, axis=0).T)); rad = 10 / np.maximum(np.abs(nd.gaussian_filter1d(np.gradient(t), 2)), 1e-5); q = dem(P) - h + SEA; k = np.arange(n) >= 5640; print('옮긴 뒤 길이', n, '옆으로 최대', np.abs(o).max(), '급한 곡선', rad[ga:].min().round(), '지상 땅-레일 분포', np.percentile(q[k & (kd == 'G')], [2, 10, 25, 50, 75, 90, 98]).round(1), '역', sg[-3:])
    np.savez(B + 'route.npz', rad=rad, P=P, h=h, sg=sg, kd=kd, gp=gp); json.dump(dict(zip(('n', 'st'), (n, sg.tolist()))), open(B + 'route.json', 'w'))
if __name__ == '__main__': main()
