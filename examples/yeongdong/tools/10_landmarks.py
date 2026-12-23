#!/usr/bin/env python3
"""10 단계 — 영주역 구조물   (python3 tools/10_landmarks.py · 9 단계 뒤 · 다시 돌려도 됨)
  항공사진에서 읽은 자리로 만듦: 역사에서 승강장 4 개를 잇는 흰 통로와 계단집 · 철골 구름다리 · 파란 승강장 지붕 · 차량기지 창고 · 저유 탱크 · 세워 둔 화차
  → models/sw/lm_<구역>.glb · data/yards.json 의 'land'"""
import sys, os, glob, collections; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from geo import *
from glb import Mesh
b = np.load(os.path.join(OUT, 'baked.npz')); H, P, Z = b['H'], b['P'], b['Z']; mv = np.load(os.path.join(OUT, 'move.npz')); MOVE.append((mv['q'], mv['v'])); T = cKDTree(P); J = lambda n: os.path.join(PRJ, 'data', n)
def ht(p): x, z = (p[0] - GX0) / CELL, (p[1] - GZ0) / CELL; j, i = int(x), int(z); u, v = x - j, z - i; return float(H[i, j] * (1 - u) * (1 - v) + H[i, j + 1] * u * (1 - v) + H[i + 1, j] * (1 - u) * v + H[i + 1, j + 1] * u * v)
W = lambda u, v: np.array([-189.8 + (u - 1200) / 4.26, -2135.7 + (v - 437) / 4.26])                       # 사진의 점 → 게임 좌표 (도로와 맞춘 배율 4.26 점/m)
y = np.array(json.load(open(J('yards.json')))).reshape(-1, 10); kind = json.load(open(J('yardkind.json'))); 'land' in kind or kind.append('land'); kn = kind.index('land') + 1; y = y[y[:, 1] != kn]
RL = [q for q, m in rails(P)]; rail = cKDTree(np.concatenate([a + (b_ - a) * np.linspace(0, 1, max(2, int(np.hypot(*(b_ - a)) / 1.5)))[:, None] for q in RL + [main_curve(P)] for a, b_ in zip(q, q[1:]) if np.abs(a - W(700, 560)).max() < 900])); sd = y[y[:, 1] == 1]; sd = sd[np.abs(sd[:, 2] + 300) < 900]; ST = cKDTree(sd[:, [2, 4]])
MS = {}; img = lambda n: os.path.join(PRJ, 'images', n); O = {}
def mesh(p):                                              # 구역의 묶음 (원점 = 처음 온 점)
    c = int(T.query(p)[1]) // 100
    if c not in MS:
        m = MS[c] = Mesh(); O[c] = np.array([p[0], Z[min(c * 100 + 50, len(Z) - 1)], p[1]])
        for n_, c_, k_, r_, t_ in (('white', '#d9d7cd', .05, .6, None), ('rib', '#b9b8b0', .1, .6, None), ('glass', '#4b5a60', .1, .2, None), ('deck', '#8f8c84', 0, .9, None), ('truss', '#cfc7b4', .1, .65, None), ('blue', '#2f4b86', .1, .55, None), ('under', '#b9bdbb', 0, .8, None), ('post', '#8a9296', .3, .55, None), ('teal', '#5f9c9c', .1, .65, 'roof.jpg'), ('grey', '#8f9a92', .1, .7, 'roof.jpg'), ('solar', '#3d5a74', .2, .3, None), ('green', '#5d8a55', 0, .85, None), ('wall', '#b5b3a8', 0, .85, 'wall.jpg'), ('dark', '#26282a', 0, .9, None), ('tank', '#dcdad2', .05, .5, None), ('hopper', '#2c5f7c', .1, .65, None), ('red', '#9c4238', .1, .65, None), ('cream', '#c9b98d', .1, .65, None), ('coal', '#1f1f20', 0, .95, None), ('bogie', '#33302c', .2, .8, None)): m.mat_(n_, c_, k_, r_, img(t_) if t_ else None)
    return MS[c], O[c]
def seg(p, q):                                            # p → q 의 가로 축들 (열 = 옆 · 위 · 앞)
    t = (q - p) / np.hypot(*(q - p)); return np.stack([[t[1], 0, -t[0]], [0, 1, 0], [t[0], 0, t[1]]], 1), t
def bar(mt, p, q, w, h, y0, y1=None, x=0., M=None, skip=''):         # 평면의 p → q 를 잇는 각재: 아랫면 높이 y0 → y1 · 옆으로 x
    M, o = M or mesh(p); y1 = y0 if y1 is None else y1; a, b_ = np.array([p[0], y0 + h / 2, p[1]]) - o, np.array([q[0], y1 + h / 2, q[1]]) - o; d = b_ - a; L = np.linalg.norm(d); f = d / L; R0, _ = seg(np.asarray(p), np.asarray(q)); s_ = R0[:, 0]; u = np.cross(f, s_); M.box(mt, (a + b_) / 2 + s_ * x, (w, h, L), skip, np.stack([s_, u, f], 1))
def hall(p, q, w, y0, y1=None, rib=3.2):                    # 벽 · 창 · 지붕이 있는 통로 (비스듬해도 됨)
    M = mesh(p); y1 = y0 if y1 is None else y1; L = np.hypot(*(q - p)); bar('deck', p, q, w, .35, y0 - .35, y1 - .35, 0, M); bar('white', p, q, w + .5, .22, y0 + 3.1, y1 + 3.1, 0, M)
    for s in (-1, 1): bar('white', p, q, .14, 1.15, y0 - .2, y1 - .2, s * w / 2, M); bar('glass', p, q, .06, 1.35, y0 + .95, y1 + .95, s * w / 2, M); bar('white', p, q, .14, .85, y0 + 2.3, y1 + 2.3, s * w / 2, M)
    n = max(1, int(L / rib)); m, o = M; R, t = seg(p, q)
    for k in range(n + 1):
        c = p + (q - p) * k / n; yy = y0 + (y1 - y0) * k / n
        for s in (-1, 1): m.box('rib', np.array([c[0], yy + 1.5, c[1]]) - o + R[:, 0] * s * (w / 2 + .02), (.2, 3.3, .16), 'b', R)
g0 = int(T.query(W(330, 680))[1]); Y0 = float(Z[g0]); FL = Y0 + 9.05                                       # 바닥 = 전차선 위 (레일 + 9 m)
A, B = W(187, 745), W(441, 621); hall(A, B, 8.4, FL)
pl = [np.array([(*(P[i] + left_(i) * (a + e) / 2), e - a, Z[i], i) for i, a, e in r]) for left_ in [lambda i, h=np.unwrap(np.arctan2(*np.gradient(P, axis=0).T)): np.array([np.cos(h[i]), -np.sin(h[i])])] for s_, r in json.load(open(os.path.join(OUT, 'plats.json'))) if s_ == 1]
def on(p):                                                # 가장 가까운 승강장과 그 가운데 줄 위의 자리 (번호, 몇째 칸)
    k = min(range(len(pl)), key=lambda k: np.hypot(*(pl[k][:, :2] - p).T).min()); return k
def slide(k, p): r = pl[k]; d = np.gradient(r[:, :2], axis=0); d /= np.hypot(*d.T)[:, None]; j = int(np.hypot(*(r[:, :2] - p).T).argmin()); return r[j, :2] + d[j] * ((p - r[j, :2]) @ d[j]), r[j, 3], r[j, 2]
print('영주 승강장', [(len(r), round(float(r[:, 2].mean()), 1)) for r in pl])
ax = (B - A) / np.hypot(*(B - A)); stairs = collections.defaultdict(list)
for mid, ends in (((163, 690), ((150, 622),)), ((283, 683), ((235, 538), (345, 782))), ((350, 655), ((301, 506), (409, 753))), ((416, 632), ((362, 478), (470, 724)))):
    k = on(W(*mid)); c, yc, wd = slide(k, W(*mid))
    for e in ends:
        e_, ye, we = slide(k, W(*e)); u = (e_ - c) / np.hypot(*(e_ - c)); s = c + u * 4.6; w = min(4.2, we - 2.4); hall(s, e_, max(w, 2.4), FL, ye + .55); stairs[k].append((s, e_, w)); M = mesh(s)
        for f in (.12, .45): v = s + (e_ - s) * f; h = FL + (ye + .55 - FL) * f; [M[0].box('rib', np.array([v[0], (ye + .5 + h - .3) / 2, v[1]]) - M[1] + seg(s, e_)[0][:, 0] * x, (.35, h - .8 - ye, .35), 'tb') for x in (-w / 2 + .3, w / 2 - .3)]
# 승강장 지붕: 파란 골함석 · 계단집 자리는 양옆만
n = 0
for a, e in ((W(150, 588), W(335, 962)), (W(215, 490), W(490, 1100)), (W(243, 380), W(505, 960)), (W(343, 428), W(555, 902))):
    k = on((a + e) / 2); r = pl[k]; d = (e - a) / np.hypot(*(e - a)); s = (r[:, :2] - a) @ d; r = r[(s > -4) & (s < np.hypot(*(e - a)) + 4)]
    for p, q in zip(r, r[1:]):
        R, t = seg(p[:2], q[:2]); hw = min(p[2], q[2]) / 2 + .25; M = mesh(p[:2]); m, o = M; mid = (p[:2] + q[:2]) / 2; blk = max([0.] + [w / 2 + .35 for s0, e0, w in stairs[k] if -5 < (mid - s0) @ (e0 - s0) / np.hypot(*(e0 - s0)) < np.hypot(*(e0 - s0)) + 4]); n += 1
        if hw - blk < .8: continue
        for sg in (-1, 1):
            f = lambda c, x, h: np.array([c[0], c[3] + h, c[1]]) - o + R[:, 0] * sg * x; hy = lambda x: 4.55 - .5 * x / hw; v = [f(p, blk, hy(blk)), f(q, blk, hy(blk)), f(q, hw, hy(hw)), f(p, hw, hy(hw))]; up = np.cross(v[1] - v[0], v[2] - v[0])[1] > 0; m.quad('blue', *(v if up else v[::-1])); dn = [c - [0, .14, 0] for c in v]; m.quad('under', *(dn[::-1] if up else dn)); bar('blue', p[:2], q[:2], .1, .28, p[3] + hy(hw) - .2, q[3] + hy(hw) - .2, sg * hw, M)
            if blk: bar('post', p[:2], q[:2], .12, .2, p[3] + hy(blk) - .25, q[3] + hy(blk) - .25, sg * blk, M)
        for x in ((0,) if hw < 3 else (-1.6, 1.6)) if not blk else (-blk - .15, blk + .15): c = np.array([p[0], p[3] + 2.45, p[1]]) - o + R[:, 0] * x; m.box('post', c, (.22, 3.95, .22), 'tb', R); m.box('post', c + [0, 1.75, 0] + R[:, 0] * 0, (min(hw * 1.7, 5) if not blk else .4, .16, .16), '', R)
# 철골 구름다리: 승강장 끝 → 동쪽 출입구 (3 번)
way = [B, W(575, 557), W(830, 505), W(1200, 437)]; legs = 0
for p, q in zip(way, way[1:]):
    L = np.hypot(*(q - p)); N = max(1, round(L / 2.4)); R, t = seg(p, q); k_ = int(np.ceil(L / 24))
    for j in range(k_):
        a, e = p + (q - p) * j / k_, p + (q - p) * (j + 1) / k_; M = mesh(a); bar('deck', a, e, 3., .3, FL - .3, None, 0, M)
        for s in (-1, 1): [bar('truss', a, e, .14, .16, FL + h, None, s * 1.55, M) for h in (-.35, 1.1, 2.7)]; bar('truss', a, e, .04, .95, FL + .1, None, s * 1.5, M)
        for i in range(round(N / k_)): c = a + (e - a) * (i + .5) / round(N / k_); v = np.array([c[0], FL, c[1]]) - M[1]; [M[0].box('truss', v + R[:, 0] * s * 1.55 + [0, 1.2, 0], (.1, 3., .1), 'tb', R) for s in (-1, 1)]; M[0].box('truss', v + [0, 2.78, 0], (3.1, .1, .1), 'lr', R)
    for d in np.arange(9, L - 4, 19.):                         # 다릿기둥: 선로 사이에서 가장 넓은 틈
        o_ = max(np.arange(-7, 7.1, .5), key=lambda v: min(rail.query(p + t * (d + v))[0], 3.2) - abs(v) * .01); c = p + t * (d + o_)
        if rail.query(c)[0] < 2.5: continue
        M = mesh(c); g = ht(c); [M[0].box('truss', np.array([c[0], (FL - .3 + g - .5) / 2, c[1]]) - M[1] + R[:, 0] * s * 1.1, (.32, FL - .3 - g + .5, .32), 'tb', R) for s in (-1, 1)]; legs += 1
way = [W(1200, 437), W(1180, 388), W(1220, 374), W(1226, 410)]; Ls = [np.hypot(*(q - p)) for p, q in zip(way, way[1:])]; g = ht(way[-1]) + .1; h = FL
for p, q, l in zip(way, way[1:], Ls):
    e = h + (g - FL) * l / sum(Ls); M = mesh(p); bar('deck', p, q, 2.4, .3, h - .3, e - .3, 0, M); [bar('truss', p, q, .08, 1.1, h, e, s * 1.2, M) for s in (-1, 1)]; k = ht(q); M[0].box('truss', np.array([q[0], (e + k) / 2 - .4, q[1]]) - M[1], (.3, max(e - k + .4, .2), .3), 'tb'); h = e
# 차량기지 · 저유소
def depot(c, u, L, w, h, roof, gab=.16, door=True, strip=False):      # c 가운데 · u 긴 쪽 · 선로가 드나드는 쪽은 문을 엶
    c = np.asarray(c, float); u = np.asarray(u) / np.hypot(*u); s = np.array([u[1], -u[0]]); M, o = mesh(c); q = [c + u * a * L / 2 + s * e * w / 2 for a, e in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; g = min(ht(v) for v in q); yb = float(np.median([ht(v) for v in q])); f = lambda v, t: np.array([v[0], t, v[1]]) - o; rg = w / 2 * gab
    def wall(a, e, t0, t1): l = np.hypot(*(e - a)); v = [f(a, t0), f(e, t0), f(e, t1), f(a, t1)]; n_ = np.cross(v[1] - v[0], v[2] - v[0]); out_ = (a + e) / 2 - c; ok = n_[0] * out_[0] + n_[2] * out_[1] > 0; uv = [(0, 0), (l / 4, 0), (l / 4, (t1 - t0) / 4), (0, (t1 - t0) / 4)]; M.quad('wall', *(v if ok else v[::-1]), uv=uv if ok else uv[::-1]); M.quad('dark', *(v[::-1] if ok else v))
    for a, e in ((q[0], q[1]), (q[2], q[3])):
        for k in range(int(L // 8)):                                # 옆벽: 선로가 걸리는 칸은 비움
            v0, v1 = a + (e - a) * k / (L // 8), a + (e - a) * (k + 1) / (L // 8); near = rail.query(np.linspace(v0, v1, 6))[0].min() < 2.6; wall(v0, v1, yb + 6 if near else g - 1, yb + h)
    for a, e in ((q[1], q[2]), (q[3], q[0])):
        n_ = max(1, int(w // 5))
        for k in range(n_): v0, v1 = a + (e - a) * k / n_, a + (e - a) * (k + 1) / n_; near = rail.query(np.linspace(v0, v1, 6))[0].min() < 2.4; wall(v0, v1, yb + 6 if near else g - 1, yb + h)
        r_ = (a + e) / 2; v = [f(a, yb + h), f(e, yb + h), f(r_, yb + h + rg)]; [M.tri('wall', np.array(x), None, np.array([(0, 0), (w / 4, 0), (w / 8, rg / 4)])) for x in (v, v[::-1])]
    a0, a1 = c - u * (L / 2 + .5), c + u * (L / 2 + .5)
    for e in (-1, 1):
        o1 = s * e * (w / 2 + .5); v = [f(a0, yb + h + rg + .05), f(a1, yb + h + rg + .05), f(a1 + o1, yb + h - .1), f(a0 + o1, yb + h - .1)]; up = np.cross(v[1] - v[0], v[2] - v[0])[1] > 0; uv = [(0, 0), (L / 4, 0), (L / 4, w / 8), (0, w / 8)]; M.quad(roof, *(v if up else v[::-1]), uv=uv if up else uv[::-1]); M.quad('dark', *(v[::-1] if up else v))
        if strip:                                                   # 햇빛판 줄
            for k in range(int(L // 7)): b0 = c + u * (-L / 2 + 3 + k * 7); M.box('solar', f(b0 + s * e * w * .25, yb + h + rg * .5 + .16), (3.4, .08, w * .36), 'b', np.stack([[u[0], 0, u[1]], np.cross([s[0] * e, -gab, s[1] * e], [u[0], 0, u[1]]) * (1 if np.cross([s[0] * e, -gab, s[1] * e], [u[0], 0, u[1]])[1] > 0 else -1) / np.hypot(1, gab), np.array([s[0] * e, -gab, s[1] * e]) / np.hypot(1, gab)], 1))
bl, br = np.array([-302.6, -2181.2]), np.array([-260.1, -2200.3]); s = (br - bl) / np.hypot(*(br - bl)); u = np.array([s[1], -s[0]]); u = u if u[1] < 0 else -u
at = lambda x, l: bl + s * x + u * l / 2
depot(at(4.2, 57), u, 57, 7.6, 6.5, 'teal'); depot(at(20, 63), u, 63, 20, 8.5, 'grey', strip=True); depot(at(38, 63), u, 63, 15.4, 7.5, 'green', .03)
depot((-264, -2170.3), u, 27.9, 14.9, 7.5, 'teal', .22); depot((-184.6, -1943.9), (.045, 1), 92, 54, 11, 'teal', .1); depot((-181.7, -1847.8), (.045, 1), 50, 20.8, 9, 'grey'); depot((W(945, 205) + W(1018, 385)) / 2, W(1018, 385) - W(945, 205), 46, 7.4, 5, 'white', .12); depot(W(1228, 568), W(1236, 640) - W(1215, 500), 33, 11, 5.5, 'white', .05)
for v in (40, 84, 126, 168):
    c = W(1078, v); M, o = mesh(c); g = ht(c); p = np.array([c[0], g, c[1]]) - o; M.cyl('tank', p - [0, .5, 0], p + [0, 8.5, 0], 3.9, 24, None, False); M.cyl('tank', p + [0, 8.5, 0], p + [0, 9.5, 0], 3.95, 24, .3); M.cyl('rib', p + [0, 8.4, 0], p + [0, 8.6, 0], 4.05, 24)
# 세워 둔 화차: 사진의 줄에서 가장 가까운 측선 위
cars = 0
def car(p, t, yy, k):
    M, o = mesh(p); R = np.stack([[t[1], 0, -t[0]], [0, 1, 0], [t[0], 0, t[1]]], 1); f = lambda x, h, z: np.array([p[0], yy + h, p[1]]) - o + R @ np.array([x, 0, z]); bx = lambda mt, x, h, z, sz, sk='': M.box(mt, f(x, h, z), sz, sk, R)
    bx('bogie', 0, 1.0, 0, (2.5, .3, 13)); [bx('bogie', 0, .55, z, (2.1, .7, 2.6)) for z in (-4.4, 4.4)]; [bx('bogie', 0, .95, z, (.5, .3, .6)) for z in (-6.8, 6.8)]
    if k == 'cream' or k == 'red': bx(k, 0, 2.4, 0, (2.8, 2.6, 12.8)); bx(k, 0, 3.8, 0, (2.2, .25, 12.6)); return
    bx(k, 0, 2.5, 0, (2.85, 1.9, 12.6), 't'); bx('coal', 0, 3.15, 0, (2.6, .2, 12.2), 'b'); [bx('bogie', s * 1.46, 2.5, z, (.1, 1.9, .14)) for s in (-1, 1) for z in np.linspace(-6, 6, 7)]; [bx(k, 0, 1.35, z, (2.2, .9, 2.4)) for z in (-1.5, 1.5)]
taken = []; MSC = [np.array([1e9, 0.])]
for k, ln in (('hopper', ((400, 20), (545, 330))), ('hopper', ((448, 90), (630, 480))), ('hopper', ((652, 625), (870, 1105))), ('hopper', ((688, 618), (835, 940))), ('red', ((522, 45), (562, 128))), ('red', ((592, 198), (632, 280))), ('cream', ((872, 1025), (905, 1095)))):
    a, e = W(*ln[0]), W(*ln[1]); mid = (a + e) / 2; d = (e - a) / np.hypot(*(e - a)); best = None
    for i, q in enumerate(RL):
        if i in taken or np.abs(q - mid).max(1).min() > 60: continue
        c = np.concatenate([p + (r - p) * np.linspace(0, 1, max(2, int(np.hypot(*(r - p)) / .5) + 1))[:-1, None] for p, r in zip(q, q[1:])]); s_ = (c - a) @ d; off = np.abs(np.cross(np.c_[c - a, 0 * s_], [*d, 0])[:, 2]); w = (s_ > 0) & (s_ < np.hypot(*(e - a))) & (off < 4.5) & (ST.query(c)[0] < 5.8) & (T.query(c)[0] > 3.4)
        if w.sum() > 24 and (best is None or off[w].mean() - w.sum() * .01 < best[0]): best = (off[w].mean() - w.sum() * .01, i, c[w])
    if best is None: print('화차 자리 없음', k, ln); continue
    taken.append(best[1]); c = best[2]; j = 13
    while j + 13 < len(c):
        t = c[min(j + 10, len(c) - 1)] - c[max(j - 10, 0)]; t /= np.hypot(*t); r_ = ST.query(c[j])[1]
        if all(np.hypot(*(c[j] - v)) > 4 for v in MSC): car(c[j], t, float(sd[r_, 3]), k); MSC.append(c[j]); cars += 1
        j += 28
# ── 강릉역 앞마당: 역사 둘레를 보도블록으로 (땅 삼각형마다 잘라 얹음 · 집 · 길 · 선로는 뺌)
import shapely; from shapely.geometry import Polygon, LineString
s_ = y[y[:, 1] == kind.index('st_gn') + 1][0]; g_ = np.array([s_[2], s_[4]]); a_ = np.radians(s_[5]); fw, sd_ = np.array([np.sin(a_), np.cos(a_)]), np.array([np.cos(a_), -np.sin(a_)]); r_ = rails(P); near = lambda q: np.hypot(*(q - g_).T).min() < 90
pg = Polygon([g_ + sd_ * u + fw * v for u, v in ((-34, -13), (34, -13), (34, 34), (-34, 34))]); print('강릉역 정면 쪽 선로 거리', round(float(T.query(g_ + fw * 20)[0])), '뒤쪽', round(float(T.query(g_ - fw * 20)[0])))
cut = [LineString(q).buffer(4.6) for q in [q for q, m in r_] + [main_curve(P)] if len(q) > 1 and near(q)]
for n_, w_ in (('p_road.geojson', 3.4), ('p_lane.geojson', 2.4)):
    for f in feats(n_):
        for l in (f['geometry']['coordinates'] if 'Multi' in f['geometry']['type'] else [f['geometry']['coordinates']]):
            if near(xz(l)): cut.append(LineString(xz(l)).buffer(w_))
hs_ = np.array(json.load(open(J('houses.json'))), dtype=object).reshape(-1, 9); cut += [shapely.Point(float(h[1]), float(h[3])).buffer(6) for h in hs_ if abs(float(h[1]) - g_[0]) < 60 and abs(float(h[3]) - g_[1]) < 60]
for f in feats('p_foot.geojson'):
    q = xz(shapely.get_coordinates(shapely.geometry.shape(f['geometry']).envelope.exterior if False else shapely.geometry.shape(f['geometry'])))
    if len(q) > 2 and near(q) and np.hypot(*(q.mean(0) - g_)) > 32: cut.append(Polygon(q).buffer(.3))
pg = pg.difference(shapely.unary_union(cut)); pg = max(getattr(pg, 'geoms', [pg]), key=lambda v: v.area); M, o = mesh(g_); M.mat_('pave', '#a7a299', 0, .9, img('pbr/pave.jpg'), 2.4); np_ = 0
j0, i0, j1, i1 = [int(v) for v in ((np.array(pg.bounds) - [GX0, GZ0, GX0, GZ0]) // CELL)]
for i in range(i0, i1 + 1):
    for j in range(j0, j1 + 1):
        X, Q = j * CELL + GX0, i * CELL + GZ0
        for c3, hh in ((((X, Q), (X, Q + CELL), (X + CELL, Q)), (H[i, j], H[i + 1, j], H[i, j + 1])), (((X + CELL, Q), (X, Q + CELL), (X + CELL, Q + CELL)), (H[i, j + 1], H[i + 1, j], H[i + 1, j + 1]))):
            ab = np.linalg.solve(np.c_[np.array(c3), np.ones(3)], np.array(hh, float))
            for u in shapely.get_parts(shapely.intersection(pg, Polygon(c3))):
                if u.geom_type != 'Polygon' or u.area < .05: continue
                for v in shapely.constrained_delaunay_triangles(u).geoms:
                    q = np.array(v.exterior.coords)[:3]; e1, e2 = q[1] - q[0], q[2] - q[0]; q = q[::-1] if e1[0] * e2[1] - e1[1] * e2[0] > 0 else q; w0 = np.floor(q[0] / 2.4); M.tri('pave', [(p[0] - o[0], ab @ [p[0], p[1], 1] + .07 - o[1], p[1] - o[2]) for p in q], None, [tuple(p / 2.4 - w0) for p in q]); np_ += 1
print('강릉역 앞마당 %d m² · 조각 %d' % (pg.area, np_))
[os.remove(f) for f in glob.glob(os.path.join(PRJ, 'models', 'sw', 'lm_*.glb'))]; nt = 0
for c, M in MS.items(): M.save(os.path.join(PRJ, 'models', 'sw', f'lm_{c}.glb')); nt += sum(len(x) for q in M.m.values() for x in q[0]) // 3; y = np.concatenate([y, [[c, kn, *O[c], 0, 1, 1, 0, 0]]])
y = y[np.argsort(y[:, 0], kind='stable')]; json.dump([round(float(v), 2) for v in y.ravel()], open(J('yards.json'), 'w'), separators=(',', ':')); json.dump(kind, open(J('yardkind.json'), 'w'))
print('구조물', sorted(MS), '구역 ·', nt, '삼각형 · 지붕', n, '칸 · 다릿기둥', legs, '· 화차', cars)
