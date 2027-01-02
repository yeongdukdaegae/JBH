#!/usr/bin/env python3
"""8b 단계 — 지상 선로변: 울타리 · 전선로 · 배수로 · 거리표 · 신호기 · 기기함   (python3 -W ignore tools/8b_side.py · 8_land 뒤에)
models/sd/s_번호.glb (200 m 토막) · data/side.json [첫 점, 끝 점, x, y, z, …]"""
import re, sys, os; sys.argv = ['x']; src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '8_land.py')).read(); exec(src[:src.index('# ── 갱문 ──')])
I = '../../images/'; OUT = R + '/models/sd/'; os.makedirs(OUT, exist_ok=True)
RB = so.unary_union([sg.LineString(r['p']).buffer(r['w'] / 2 + .8) for r in RD if RT_.query(r['p'])[0].min() < 60]); shapely.prepare(RB)
NV = np.stack([-D[:, 1], D[:, 0]], 1) / np.hypot(*D.T)[:, None]          # 길의 왼쪽
def at(g, o, y=0.):                                    # 점 g (소수) 의 옆 o 자리 · y = 레일에서의 높이
    i = min(int(g), NM - 2); f = g - i; q = P[i] * (1 - f) + P[i + 1] * f; n = NV[i] * (1 - f) + NV[i + 1] * f; return np.array([q[0] + n[0] * o, H[i] * (1 - f) + H[i + 1] * f + y, q[1] + n[1] * o])
def wid(g): i = min(int(g), NM - 2); f = g - i; return W[i] * (1 - f) + W[i + 1] * f
gy = lambda p: float(hf(np.array([p[0], p[2]])))
def top(g, s, a, b):                                    # 그 둘레 땅의 가장 높은 곳 (비탈에 묻히지 않게)
    return max(gy(at(min(max(g + u, 0), NM - 1.001), s * (wid(min(max(g + u, 0), NM - 1.001)) + o))) for u in (-.5, -.25, 0, .25, .5) for o in (a, (a + b) / 2, b))
ST_G = [int(g) for g, s in zip(SG, ST) if K[int(g)] < 2]
def chunk(a):
    b = min(a + 20, NM - 1); m = Mesh(); O = at(a + 10 if a + 10 < NM - 1 else a, 0)
    m.mat_('fen', '#2f6b4a', .1, .6, double=True); m.mat_('conc', '#b9b6ad', 0, .9, '../../images/pbr/conc.jpg', nrm='../../images/pbr/conc_n.jpg', scale=4); m.mat_('conc2', '#a5a299', 0, .9, double=True); m.mat_('steel', '#a4abae', .45, .45); m.mat_('dark', '#1e2022', 0, .7); m.mat_('km', '#ffffff', 0, .6, I + 'f_km.png', double=True); m.mat_('box', '#aeb4b2', .1, .6); m.mat_('yel', '#d8b42c', 0, .6); m.mat_('grn', '#35ff8a', 0, .4, glow=2.5); m.mat_('off', '#33241f', 0, .5)
    def face(mat, *v):                                 # 위 · 안쪽을 보게
        v = [np.array(q) - O for q in v]; n = np.cross(v[1] - v[0], v[2] - v[0]); m.quad(mat, *(v if n[1] > 0 else v[::-1]))
    n = 0
    for g in range(a, b):
        if K[g] >= 2 or K[g + 1] >= 2: continue
        sta = min(abs(g - q) for q in ST_G) < 8; f = np.arctan2(D[g, 0], D[g, 1]); Rm = np.array([[np.cos(f), 0, np.sin(f)], [0, 1, 0], [-np.sin(f), 0, np.cos(f)]])
        for s in (-1, 1):
            if K[g] == 0 and K[g + 1] == 0:
                w0, w1 = wid(g), wid(g + 1)
                if not sta:                            # 전선로 (콘크리트 뚜껑 홈통): 자갈 어깨 바깥
                    c0, c1 = at(g, s * (w0 + .42), -.42), at(g + 1, s * (w1 + .42), -.42); e0, e1 = at(g, s * (w0 + .86), -.42), at(g + 1, s * (w1 + .86), -.42)
                    for q in (c0, e0): q[1] = max(q[1], top(g, s, .42, .86) + .05)
                    for q in (c1, e1): q[1] = max(q[1], top(g + 1, s, .42, .86) + .05)
                    face('conc', c0, c1, e1, e0)
                    for p0, p1, k in ((c0, c1, -s), (e0, e1, s)): v = [p0 - [0, .5, 0], p1 - [0, .5, 0], p1, p0]; v = [q - O for q in v]; m.quad('conc2', *v)
                    for u in np.arange(0, 1, .2): q = (c0 + e0) / 2 * (1 - u) + (c1 + e1) / 2 * u + [0, .005, 0]; m.box('dark', q - O, (.42, .012, .025), 'b', Rm)
                # 배수로 (U 형 콘크리트)
                q0, q1 = at(g, s * (w0 + 2.7)), at(g + 1, s * (w1 + 2.7)); y0, y1 = top(g, s, 2.7, 3.4) + .08, top(g + 1, s, 2.7, 3.4) + .08; r0, r1 = at(g, s * (w0 + 3.4)), at(g + 1, s * (w1 + 3.4)); L_ = lambda q, y: [q[0], y, q[2]]
                if abs(y0 - H[g]) < 4 and not sta:
                    face('dark', L_(q0, y0 - .1), L_(q1, y1 - .1), L_(r1, y1 - .1), L_(r0, y0 - .1))
                    for i0, i1, d in ((q0, q1, -1), (r0, r1, 1)): t = NV[g] * s * d * .14; face('conc2', L_(i0, y0 + .04), L_(i1, y1 + .04), [i1[0] + t[0], y1 + .04, i1[2] + t[1]], [i0[0] + t[0], y0 + .04, i0[2] + t[1]]); v = [np.array(q) - O for q in (L_(i0, y0 - .12), L_(i1, y1 - .12), L_(i1, y1 + .04), L_(i0, y0 + .04))]; m.quad('conc2', *v)
                for u in range(4):                     # 울타리 (녹색 · 1.8 m · 기둥 2.5 m)
                    a0, a1 = at(g + u / 4, s * (wid(g + u / 4) + 5.2)), at(g + (u + 1) / 4, s * (wid(g + (u + 1) / 4) + 5.2))
                    if RB.intersects(sg.LineString([a0[[0, 2]], a1[[0, 2]]])): continue
                    a0[1], a1[1] = gy(a0), gy(a1); m.cyl('fen', a0 - O - [0, .3, 0], a0 - O + [0, 1.95, 0], .035, 5)
                    for h_, t_ in ((.12, .05), (.95, .04), (1.72, .05)): m.quad('fen', a0 - O + [0, h_, 0], a1 - O + [0, h_, 0], a1 - O + [0, h_ + t_, 0], a0 - O + [0, h_ + t_, 0])
                    for v in np.arange(1, 14) / 14: q = a0 * (1 - v) + a1 * v - O; t = (a1 - a0) / 2.5 * .013; m.quad('fen', q - t + [0, .1, 0], q + t + [0, .1, 0], q + t + [0, 1.8, 0], q - t + [0, 1.8, 0])
        mt_ = g * 10
        if g % 20 == 0 and 60000 <= mt_ < 76000:        # 거리표
            i = (mt_ - 60000) // 200; u0, v0 = i % 10 / 10, i // 10 / 8
            for s in (-1, 1):
                q = at(g, s * (wid(g) + 1.25), 0) - O; m.box('steel', q + [0, -.1, 0], (.07, 1.6, .07), 'b', Rm)
                for d in (-1, 1): t = NV[g] * .21; z = np.array([D[g, 0], 0, D[g, 1]]) / np.hypot(*D[g]) * d * .045; l, r = q + [-t[0] * d, 0, -t[1] * d] + z, q + [t[0] * d, 0, t[1] * d] + z; m.quad('km', l + [0, .4, 0], r + [0, .4, 0], r + [0, 1.03, 0], l + [0, 1.03, 0], uv=((u0 + .002, v0 + .123), (u0 + .098, v0 + .123), (u0 + .098, v0 + .002), (u0 + .002, v0 + .002)))
        if g % 60 == 30 and not sta:                    # 폐색 신호기 (5 현시 · 진행) · 기기함
            for s in (-1, 1):                          # 좌측통행: 왼쪽 (s) 선로의 열차를 마주봄
                q = at(g, s * (wid(g) + .95), 0) - O; d = -s; z = np.array([D[g, 0], 0, D[g, 1]]) / np.hypot(*D[g]) * d; m.cyl('steel', q - [0, 1, 0], q + [0, 5.2, 0], .07, 8); m.box('dark', q + [0, 4.3, 0] + z * .12, (.42, 1.75, .16), '', Rm)
                for k in range(5): c = q + [0, 5. - k * .34, 0] + z * .21; m.cyl('grn' if k == 4 else 'off', c, c + z * .02, .105, 12); m.cyl('dark', c + [0, .1, 0], c + [0, .1, 0] + z * .18, .1, 6, cap=False)
                for k in range(12): m.box('steel', q - z * .12 + [0, .3 + k * .33, 0], (.34, .025, .025), '', Rm)
                m.box('yel', q + [0, 2.2, 0] + z * .1, (.3, .42, .02), '', Rm)
        if g % 60 == 36 and not sta and K[g] == 0: q = at(g, wid(g) + 1.6, 0) - O; q[1] = max(q[1] - .5, -O[1] + gy(at(g, wid(g) + 1.6))); m.box('conc2', q, (1.0, .3, 1.7), 'b', Rm); m.box('box', q + [0, .85, 0], (.7, 1.45, 1.3), 'b', Rm); m.box('box', q + [0, 1.6, 0], (.85, .07, 1.45), '', Rm); m.box('dark', q + [0, .85, 0], (.72, 1.2, .02), '', Rm)
        n += 1
    if not n: return None
    fuse(m, ['fen', 'conc2', 'steel', 'dark', 'box', 'yel', 'off'], I + 'f_pal.png'); t = m.save(f'{OUT}s_{a}.glb'); return [a, b, *[round(float(v), 3) for v in O]], t
if __name__ == '__main__':
    [os.remove(f) for f in glob.glob(OUT + 's_*.glb')]
    A = [a for a in range(G0 // 20 * 20, NM - 1, 20)]
    with cf.ProcessPoolExecutor(4) as ex: r = [q for q in ex.map(chunk, A) if q]
    json.dump([v for q, _ in r for v in q], open(R + '/data/side.json', 'w')); print('토막', len(r), '삼각형', sum(t for _, t in r), max(t for _, t in r), 'MB', sum(os.path.getsize(f) for f in glob.glob(OUT + '*')) / 1e6)
