# 5_models.py 가 이어서 실행함 — 차량: 7400호대 · 발전차 · 클래식 무궁화 객차 (겉 · 속 · 유리)
# 확인한 것: 7400호대 길이 20.787 · 폭 3.127 m / 확인하지 못해 어림한 것: 도색의 띠 자리와 색 · 객차 치수 → 아래 표만 고치면 바뀜
COL = dict(body='#dcd8cc', band='#a5342c', low='#a5342c', roof='#6f7374', under='#2c2d2e', loco='#c2602a', loco2='#22375c', white='#e4e1d8')
CL, CW, FL, SI, EV = 23.5, 1.52, 1.18, 2.02, 3.28        # 객차: 길이 · 반폭 · 바닥 · 창턱 · 처마 (레일 위 m)
def grid(m, x, side, zs, ys, holes, mat, ext):           # 옆벽: 구멍을 뺀 칸마다 네모 (ext = 밖을 봄)
    zs = sorted(set(zs) | {h[k] for h in holes for k in (0, 1)}); ys = sorted(set(ys) | {h[k] for h in holes for k in (2, 3)})
    for a, b in zip(zs, zs[1:]):
        for c, d in zip(ys, ys[1:]):
            if any(h[0] <= (a + b) / 2 <= h[1] and h[2] <= (c + d) / 2 <= h[3] for h in holes): continue
            q = [(x, c, a), (x, c, b), (x, d, b), (x, d, a)]; m.quad(mat((c + d) / 2), *(q if (side > 0) != ext else q[::-1]))
def bogie(m, z, wb, n=2, r=.43):
    for s in (-1, 1):
        m.box('under', (s * 1.0, .55, z), (.16, .26, wb * (n - 1) + 1.0)); m.box('under', (s * 1.02, .82, z), (.34, .3, .5))
        for i in range(n):
            w = z + (i - (n - 1) / 2) * wb; m.cyl('wheel', (s * .70, r, w), (s * .82, r, w), r, 18); m.cyl('under', (s * .82, r, w), (s * 1.12, r, w), .14, 8); m.box('under', (s * 1.0, .43, w), (.22, .34, .36))
    for i in range(n): m.cyl('wheel', (-.7, r, z + (i - (n - 1) / 2) * wb), (.7, r, z + (i - (n - 1) / 2) * wb), .07, 6, cap=False)
def paint(m):
    for k in ('body', 'band', 'low', 'roof', 'under', 'white', 'loco', 'loco2'): m.mat_(k, COL[k], .05, .45 if k != 'under' else .9)
    m.mat_('wheel', '#5c5753', .7, .45); m.mat_('rub', '#17181a', 0, .9); m.mat_('dark', '#1c1f22', 0, .7); m.mat_('red', '#c01818', 0, .4); m.mat_('lampw', '#f2ead2', 0, .4); m.mat_('steel', '#8f9496', .8, .4)
ROOF = [(CW, EV), (1.44, 3.46), (1.2, 3.62), (.7, 3.74), (0, 3.78), (-.7, 3.74), (-1.2, 3.62), (-1.44, 3.46), (-CW, EV)]
def shell(m, wins, doors, end_windows=True):
    H = CL / 2; hol = wins + doors; ms = lambda y: 'low' if y < 1.35 else 'band' if SI - .12 < y < 2.98 else 'body'
    for s in (-1, 1): grid(m, s * CW, s, [-H, H], [.98, 1.35, SI - .12, 2.98, EV], hol, ms, True)
    strip(m, 'roof', ROOF, -H, H, 1, 1, True)
    for i in range(5): m.box('roof', (0, 3.82, -8.4 + i * 4.2), (1.5, .12, 2.0), 'b')
    for z, s in ((-H, -1), (H, 1)):                       # 끝벽: 가운데 통로문 구멍 (폭 0.84 · 높이 2.0)
        def q4(x0, x1, y0, y1, mt='body'):
            q = [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]; m.quad(mt, *(q if s > 0 else q[::-1]))
        q4(-CW, -.42, .98, EV); q4(.42, CW, .98, EV); q4(-.42, .42, FL + 2.0, EV); q4(-.42, .42, .98, FL)
        p = [(x, y, z) for x, y in ROOF]; m.tri('body', np.array([[(0, EV, z)] + ([p[i], p[i + 1]] if s > 0 else [p[i + 1], p[i]]) for i in range(8)]).reshape(-1, 3))
        for a in (-1, 1): m.box('rub', (a * .56, FL + 1.0, z + s * .17), (.16, 2.25, .34)); m.box('red', (a * 1.22, 1.55, z + s * .02), (.16, .22, .05)); m.cyl('steel', (a * .95, 1.3, z + s * .06), (a * .95, 3.0, z + s * .06), .018, 5)
        m.box('rub', (0, FL + 2.14, z + s * .17), (1.28, .16, .34)); m.box('steel', (0, FL - .03, z + s * .2), (1.0, .05, .4)); m.box('under', (0, .88, z + s * .28), (.22, .26, .56))
    for z in (-7.9, 7.9): bogie(m, z, 2.3)
    m.box('under', (0, .93, 0), (2.7, .16, CL - .3)); [m.box('under', (s * .95, .62, z), (.8, .5, l)) for s, z, l in ((-1, -2.2, 3.0), (1, 1.6, 3.6), (-1, 2.8, 1.8))]
    for s in (-1, 1):
        for z in (-H + .75, H - .75): m.box('under', (s * 1.33, .62, z), (.3, .06, .8)); m.box('under', (s * 1.33, .32, z), (.3, .06, .8))
WIN = [(z - .86, z + .86, SI, 2.86) for z in np.linspace(-8.55, 8.55, 9)]          # 두 줄에 하나씩 넓은 창
DOOR = [(-CL / 2 + .35, -CL / 2 + 1.15, FL, 3.12), (CL / 2 - 1.15, CL / 2 - .35, FL, 3.12)]
def leafdoor(m, solid=True):                              # 옆문 (접이문): 위쪽 창
    for a, b, c, d in DOOR:
        for s in (-1, 1): m.box('band', (s * (CW - .05), (c + 2.05) / 2, (a + b) / 2), (.04, 2.05 - c, b - a)); m.box('band', (s * (CW - .05), 3.02, (a + b) / 2), (.04, .2, b - a)); [m.box('band', (s * (CW - .05), 2.48, z), (.05, .9, .13)) for z in (a + .06, b - .06)]; m.cyl('steel', (s * (CW + .04), 1.35, b + .08), (s * (CW + .04), 2.7, b + .08), .016, 5)
m = Mesh(); paint(m); shell(m, WIN, DOOR); leafdoor(m)
for a, b, c, d in WIN:
    for s in (-1, 1):
        for q in ((a, a + .05), (b - .05, b)): m.box('rub', (s * (CW - .02), (c + d) / 2, (q[0] + q[1]) / 2), (.06, d - c, .05))
        for y in (c + .02, d - .02): m.box('rub', (s * (CW - .02), y, (a + b) / 2), (.06, .05, b - a))
# 속: 벽 · 천장 · 바닥 · 좌석 (2 + 2 · 한쪽 18 줄) · 선반 · 직접 조명 (형광등 두 줄)
m.mat_('inw', '#cfc9b8', 0, .8); m.mat_('floor', '#6e675c', 0, .8); m.mat_('seat', '#7b3b38', 0, .9); m.mat_('head', '#dedbd0', 0, .9); m.mat_('arm', '#3a3b3d', 0, .6); m.mat_('lamp', '#fff6df', 0, .5); m.mat_('wood', '#8b6a48', 0, .6); I = CW - .09; HB = CL / 2 - 1.55
for s in (-1, 1): grid(m, s * I, s, [-CL / 2, CL / 2], [FL, EV], WIN + DOOR, lambda y: 'inw', False); m.box('steel', (s * 1.17, 3.0, 0), (.5, .035, 2 * HB - .4)); m.box('lamp', (s * .55, 3.40, 0), (.14, .03, 2 * HB - 1.2), 't')
m.quad('floor', (-I, FL, CL / 2), (I, FL, CL / 2), (I, FL, -CL / 2), (-I, FL, -CL / 2)); m.quad('inw', (-I, EV, -CL / 2), (-.95, 3.44, -CL / 2), (-.95, 3.44, CL / 2), (-I, EV, CL / 2)); m.quad('inw', (-.95, 3.44, -CL / 2), (.95, 3.44, -CL / 2), (.95, 3.44, CL / 2), (-.95, 3.44, CL / 2)); m.quad('inw', (.95, 3.44, -CL / 2), (I, EV, -CL / 2), (I, EV, CL / 2), (.95, 3.44, CL / 2))
for z in (-HB, HB):                                       # 객실 끝 칸막이 (가운데는 열린 문)
    for s in (-1, 1): m.box('wood', (s * .955, FL + 1.12, z), (.95, 2.24, .05))
    m.box('wood', (0, FL + 2.12, z), (.98, .24, .05))
for s in (-1, 1):
    for i in range(18):
        z = -HB + .75 + i * (2 * HB - 1.4) / 17
        for x in (.62, 1.10): m.box('seat', (s * x, FL + .42, z), (.45, .15, .46)); m.box('seat', (s * x, FL + .82, z - .24), (.45, .74, .11)); m.box('head', (s * x, FL + 1.10, z - .24), (.36, .2, .125), 'b')
        m.box('arm', (s * .37, FL + .6, z), (.05, .05, .42)); m.box('arm', (s * .86, FL + .2, z), (.5, .3, .1), 'tb')
for z, s in ((-CL / 2, -1), (CL / 2, 1)):                 # 통로문: 위쪽이 창 (뒤쪽 전망)
    m.box('steel', (0, FL + .38, z), (.84, .76, .05)); m.box('steel', (0, FL + 1.94, z), (.84, .12, .05)); [m.box('steel', (a * .385, FL + 1.32, z), (.07, 1.12, .05)) for a in (-1, 1)]
    for a in (-1, 1): m.box('inw', (a * .95, FL + 1.1, z - s * .06), (1.0, 2.2, .04))
    m.box('inw', (0, FL + 2.12, z - s * .06), (.84, .24, .04))
save(m, 'coach')
m = Mesh(); m.mat_('glass', '#26343a', 0, .06, double=True)
for a, b, c, d in WIN + [(q[0] + .1, q[1] - .1, 2.05, 2.92) for q in DOOR]:
    for s in (-1, 1): q = [(s * (CW - .03), c, a), (s * (CW - .03), c, b), (s * (CW - .03), d, b), (s * (CW - .03), d, a)]; m.quad('glass', *(q if s < 0 else q[::-1]))
save(m, 'coachglass')
# 발전차: 창 대신 흡기 그릴 · 지붕 배기구
m = Mesh(); paint(m); GR = [(-7.6, -4.4), (-3.8, -.6), (.4, 3.6)]; shell(m, [], DOOR); leafdoor(m)
for a, b in GR:
    for s in (-1, 1): m.box('dark', (s * (CW + .005), 2.3, (a + b) / 2), (.03, 1.25, b - a)); [m.box('steel', (s * (CW + .02), 1.75 + k * .1, (a + b) / 2), (.03, .035, b - a)) for k in range(12)]
for z in (5.4, 7.6): [m.box('dark', (s * (CW + .005), 2.45, z), (.02, .8, 1.2)) for s in (-1, 1)]
for z in (-6, -2.2, 2): m.cyl('dark', (.35, 3.7, z), (.35, 4.02, z), .16, 10); m.box('dark', (-.4, 3.84, z), (.9, .16, 1.6))
save(m, 'gencar')
# 7400호대 (특대형 · C-C): 짧은 앞후드 · 운전실 · 긴 후드
m = Mesh(); paint(m); L, W = 20.787, 3.127 / 2; m.mat_('glass', '#1d282d', .1, .08); f = L / 2
m.box('under', (0, 1.32, 0), (2 * W, .32, L - 1.3)); m.box('loco', (0, 1.50, 0), (2 * W + .01, .10, L - 1.3)); m.box('under', (0, .72, 0), (2.5, .8, 5.2)); [bogie(m, z, 1.7, 3, .508) for z in (-6.5, 6.5)]
hood = lambda z0, z1, w, y1, mt: (m.box(mt, (0, (1.5 + y1 - .25) / 2 + .0, (z0 + z1) / 2), (2 * w, y1 - .25 - 1.5, z1 - z0), 'b'), strip(m, 'loco2', [(w, y1 - .25), (w - .28, y1), (-w + .28, y1), (-w, y1 - .25)], z0, z1, 1, 1, True), [m.tri('loco2', np.array([[(w, y1 - .25, z), (w - .28, y1, z), (-w + .28, y1, z)], [(w, y1 - .25, z), (-w + .28, y1, z), (-w, y1 - .25, z)]]).reshape(-1, 3)[::s]) for z, s in ((z1, 1), (z0, -1))])
m.mat_('cabw', '#a9b3a4', 0, .8); m.mat_('desk', '#4b5350', .1, .7); m.mat_('dial', '#e9e6da', 0, .5); m.mat_('floor', '#4a4742', 0, .9); m.mat_('seat', '#2f3338', 0, .9)
def face(mt, q, n):                                       # 네모 하나 · n 쪽을 봄 (뒤에서는 안 보임 → 유리는 밖에서만 보임)
    q = [np.array(v, float) for v in q]; m.quad(mt, *(q if np.cross(q[1] - q[0], q[2] - q[0]) @ np.array(n, float) > 0 else q[::-1]))
def cab():                                                # 운전실: 앞 · 뒤 · 옆이 창으로 뚫린 벽 (겉 = 도색 · 속 = 회녹색) · 왼쪽이 운전석
    CX, Z0, Z1, YF, YT = W - .03, 4.7, 7.0, 1.95, 3.85
    def wall(P, us, holes, n):
        us = sorted(set(us) | {h[k] for h in holes for k in (0, 1)}); ys = [1.5, YF, 3.12, 3.18, 3.78, YT]
        for a, b in zip(us, us[1:]):
            for c, d in zip(ys, ys[1:]):
                g = any(h[0] <= (a + b) / 2 <= h[1] and 3.1 < (c + d) / 2 < 3.78 for h in holes); q = lambda o: [np.add(P(u, y), np.multiply(n, o)) for u, y in ((a, c), (b, c), (b, d), (a, d))]
                face('glass' if g else 'loco' if d < 3.15 else 'loco2', q(0), n)
                if not g and c >= YF: face('cabw', q(-.05), [-v for v in n])
    for z, k in ((Z1, 1), (Z0, -1)): wall(lambda x, y: (x, y, z), [-CX, CX], [(-1.4, -.14), (.14, 1.4)] if k > 0 else [(-1.44, -1.0), (1.0, 1.44)], (0, 0, k))
    for k in (-1, 1): wall(lambda z, y: (k * CX, y, z), [Z0, Z1], [(5.0, 5.82), (5.9, 6.75)], (k, 0, 0))
    face('floor', [(-CX, YF, Z0), (CX, YF, Z0), (CX, YF, Z1), (-CX, YF, Z1)], (0, 1, 0)); face('cabw', [(-CX, YT - .04, Z0), (CX, YT - .04, Z0), (CX, YT - .04, Z1), (-CX, YT - .04, Z1)], (0, -1, 0))
    m.box('desk', (.8, 2.42, 6.72), (1.2, .94, .42)); m.box('desk', (.8, 2.93, 6.8), (1.2, .22, .26)); m.box('desk', (1.28, 2.5, 6.1), (.3, 1.0, .55))      # 운전대 · 제어대
    for x in (.42, .62, .82, 1.02):                       # 계기: 검은 테 · 흰 눈금판 · 바늘 (운전석을 봄)
        for r, z, mt in ((.06, 6.66, 'dark'), (.05, 6.655, 'dial')): ring = [(x + r * np.cos(t), 2.965 + r * np.sin(t), z) for t in np.linspace(0, 2 * np.pi, 17)]; m.tri(mt, np.array([[(x, 2.965, z), b, a] for a, b in zip(ring, ring[1:])]).reshape(-1, 3), np.tile([0, 0, -1.], (48, 1)))
        m.box('dark', (x + .01, 2.977, 6.65), (.006, .042, .003))
    m.cyl('steel', (1.22, 3.0, 6.0), (1.12, 3.1, 5.98), .014, 6); m.cyl('red', (1.12, 3.1, 5.98), (1.08, 3.12, 5.98), .026, 8); m.cyl('steel', (1.3, 3.0, 6.2), (1.16, 3.08, 6.2), .012, 6)
    for x in (.75, -.85): m.box('seat', (x, 2.45, 5.3), (.5, .12, .48)); m.box('seat', (x, 2.8, 5.06), (.5, .6, .1)); m.box('desk', (x, 2.18, 5.3), (.12, .46, .12))
    for x in (.55, -.75): m.cyl('dark', (x, 3.17, 7.03), (x + .34, 3.62, 7.03), .012, 5)      # 창닦이
hood(-f + 1.1, 4.7, .92, 4.05, 'loco'); hood(7.0, f - .9, .92, 2.95, 'loco'); cab(); strip(m, 'loco2', [(W - .03, 3.85), (W - .4, 4.2), (-W + .4, 4.2), (-W + .03, 3.85)], 4.65, 7.05, 1, 1, True)
for s in (-1, 1):
    m.box('white', (s * .925, 2.55, -2.4), (.02, .16, 13.6)); m.box('white', (s * .925, 2.2, 8.2), (.02, .16, 2.4))
    for z in np.arange(-8.6, 4, 1.05): m.box('loco2' if z < -5.6 else 'loco', (s * .935, 2.05, z), (.03, .75, .92)); 
    for z in (-8.2, -7.0, -5.8): m.box('dark', (s * .93, 3.25, z), (.04, .75, 1.05)); [m.box('steel', (s * .95, 2.95 + k * .12, z), (.02, .03, 1.05)) for k in range(6)]
    for y in (2.1, 2.62): m.cyl('white', (s * 1.5, y, -f + .9), (s * 1.5, y, 4.5), .02, 5, cap=False); m.cyl('white', (s * 1.5, y, 7.3), (s * 1.5, y, f - .8), .02, 5, cap=False)
    for z in list(np.arange(-f + .9, 4.6, 1.7)) + [7.3, 8.4, f - .8]: m.cyl('white', (s * 1.5, 1.5, z), (s * 1.5, 2.62, z), .02, 5, cap=False)
for z in (-8.2, -6.6, -5.0): m.cyl('dark', (0, 4.04, z), (0, 4.16, z), .6, 18)
m.box('loco2', (0, 4.12, -1.8), (1.5, .2, 3.4)); m.box('dark', (0, 4.18, 1.4), (.5, .3, .9)); m.box('under', (0, 4.28, 3.6), (.3, .16, .5))
for z, s in ((f - .55, 1), (-f + .55, -1)): m.box('loco2', (0, 1.15, z), (2.9, .95, .2)); m.box('under', (0, .88, z + s * .32), (.3, .3, .6)); [m.box('white', (x, 1.15, z + s * .11), (.14, .9, .01)) for x in (-1.1, -.55, .55, 1.1)]
for x in (-.18, .18): m.cyl('lampw', (x, 2.72, f - .92), (x, 2.72, f - .82), .11, 12); m.cyl('lampw', (x, 3.85, -f + 1.14), (x, 3.85, -f + 1.04), .11, 12)
save(m, 'loco')
