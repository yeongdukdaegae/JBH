#!/usr/bin/env python3
"""2c 단계 — 16 량 (400 m) 승강장이 있는 역 (청량리 · 판교 · 기흥 · 동탄) 앞뒤 ±220 m 를 곧고 평평하게 폄  (python3 tools/2c_long.py · 2_route 다음에 한 번)
점의 수와 창 바깥의 자리는 그대로 (역 번호 · 분기 번호가 바뀌지 않음) · 굽음이 가장 완만한 곡선으로 다시 이음"""
import numpy as np, os, warnings; warnings.simplefilter('ignore')
import scipy.sparse as sp, scipy.sparse.linalg as sl, scipy.ndimage as nd
F = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'build', 'route.npz'); Z = dict(np.load(F)); P, H, SG = Z['P'].copy(), Z['h'].copy(), Z['sg']; LONG = (0, 11, 21, 25); HF = 22
from scipy.spatial import cKDTree
W0 = [float(v) for v in os.environ.get('W0', '.02,.035,.01,.01').split(',')]
def fit(f, a, b, g, lam, w0, tight):                    # 창 a ~ b 를 다시 이음: 양 끝 세 점은 그대로 · 역 앞뒤는 곧게
    n = b - a + 1; D2 = sp.diags([1, -2, 1], [0, 1, 2], shape=(n - 2, n)); W = np.ones(n); W[g - a - HF:g - a + HF + 1] = 1e6; w = np.full(n, w0); w[g - a] = tight; w[:3] = w[-3:] = 1e9
    M = sp.diags(w) + lam * D2.T @ sp.diags(W[1:-1]) @ D2
    if f.ndim == 1: lv = np.zeros(n); lv[g - a - HF:g - a + HF + 1] = 1e6; D1 = sp.diags([-1, 1], [0, 1], shape=(n - 1, n)); M = M + D1.T @ sp.diags(lv[1:]) @ D1
    return sl.spsolve(M.tocsc(), sp.diags(w) @ f[a:b + 1])
for i in LONG:
    g = int(SG[i]); a = max(g - 170, 4) if i == 0 else max(int(SG[i - 1]) + 15, g - 170); b = min(int(SG[i + 1]) - 15, g + 170); q = P[a:b + 1].copy()
    FI = np.arange(a, b + .001, .02); PF = np.stack([np.interp(FI, np.arange(len(P)), Z['P'][:, k]) for k in (0, 1)], 1); TT = cKDTree(PF)
    def bend(w0):                                       # 처음 노선으로 당기는 힘 w0 → 곡선과 점 사이 (m)
        q = P[a:b + 1].copy()
        for _ in range(25):                             # 이은 뒤 창 전체의 점 사이를 고르게 (늘 처음 노선의 가장 가까운 점으로 당김)
            f = PF[TT.query(q)[1]]; f[:3], f[-3:] = P[a:a + 3], P[b - 2:b + 1]; q = fit(np.r_[P[:a], f, P[b + 1:]], a, b, g, 4000., w0, w0); d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]; u = np.linspace(0, d[-1], len(q)); q = np.stack([np.interp(u, d, q[:, k]) for k in (0, 1)], 1)
        return q, d[-1] / (b - a)
    q, sp_ = bend(W0[LONG.index(i)])
    c = q[g - a]; m = q[g - a - HF:g - a + HF + 1]; v = np.linalg.svd(m - m.mean(0))[2][0]; k = np.arange(len(q)); o = m.mean(0) + np.outer((q - m.mean(0)) @ v, v) - q; q = q + o * np.clip((HF + 10 - np.abs(k - (g - a))) / 10., 0, 1)[:, None]      # 남은 몇 cm 의 휨을 없앰
    k0 = g - a; HZ = HF + 2; e = q[k0 + 1] - q[k0 - 1]; e /= np.hypot(*e); far = lambda s, t: np.stack([np.interp(t, np.r_[0, np.cumsum(np.hypot(*np.diff(s, axis=0).T))], s[:, k]) for k in (0, 1)], 1); ln_ = lambda s: np.hypot(*np.diff(s, axis=0).T).sum(); c = q[k0].copy()
    A_, B_ = q[:k0 + 1], q[k0:]; la, lb = ln_(A_) - HZ * 10, ln_(B_) - HZ * 10      # 역 안은 꼭 10 m · 나머지를 바깥에 고르게 나눔
    q = np.r_[far(A_, np.linspace(0, la, k0 - HZ + 1))[:-1], c + np.arange(-HZ, HZ + 1)[:, None] * 10. * e, far(B_, HZ * 10 + np.linspace(0, lb, len(B_) - HZ))[1:]]
    mv = np.hypot(*(q - P[a:b + 1]).T).max(); P[a:b + 1] = q; H[a:b + 1] = fit(H, a, b, g, 4000., 1e-2, 1e4)
    d = np.hypot(*np.diff(P[a - 2:b + 3], axis=0).T); t = np.unwrap(np.arctan2(*np.gradient(P, axis=0).T)); r = 10 / np.maximum(np.abs(nd.gaussian_filter1d(np.gradient(t), 2)), 1e-5); k = np.arange(g - 21, g + 22); v = P[g + 1] - P[g - 1]; v /= np.hypot(*v); e = P[k] - P[g]
    print(i, g, (a, b), '옮긴 거리', mv.round(1), '역', np.hypot(*(P[g] - Z['P'][g])).round(1), '점 사이', d.min().round(2), d.max().round(2), '급한 곡선', int(r[a:b].min()), '(전에', int(Z['rad'][a:b].min()), ') 곧음', np.abs(e[:, 0] * v[1] - e[:, 1] * v[0]).max().round(3), '평평', np.ptp(H[k]).round(3), '기울기 ‰', np.abs(np.diff(H[a - 2:b + 3]) * 100).max().round(1), '높이 옮김', np.abs(H - Z['h'])[a:b].max().round(1))
t = np.unwrap(np.arctan2(*np.gradient(P, axis=0).T)); Z['rad'] = 10 / np.maximum(np.abs(nd.gaussian_filter1d(np.gradient(t), 2)), 1e-5); Z['P'], Z['h'] = P, H; np.savez(F.replace('route', 'route_long') if os.environ.get('DRY') else F, **Z)
