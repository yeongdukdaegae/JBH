# 5_models.py 가 이어서 실행함 — 차량: 7400호대 · 발전차 · 클래식 무궁화 객차 (겉 · 속 · 유리)
# 도색 = 2010 년 무렵의 KORAIL 도색. 2009-03 (7401 + 무궁화 객차) · 2015 (7375) · 2021 (7465 · 옆모습 7382) 사진에서 띠의 자리를 읽음
#   기관차: 운전실 위 빨강 · 흰 띠 · 아래 파랑 / 옆 몸통 흰색 + 아랫단 파랑 / 뒤끝 위 빨강 · 객차: 처마 파랑 띠 · 창 둘레 빨강 · 아래 흰색 · 지붕 회색
#   확인한 것: 7400호대 길이 20.787 · 폭 3.127 m / 어림한 것: 색의 정확한 값 · 객차 치수 · 발전차의 띠 (객차와 같게 봄) → 아래 표만 고치면 바뀜
COL = dict(body='#dbd9d1', band='#b3262b', trim='#23509b', roof='#858684', under='#3a3835', loco='#1f4f9c', white='#e0ded6', red='#b8232a')
CL, CW, FL, SI, EV = 23.5, 1.52, 1.18, 2.02, 3.28        # 객차: 길이 · 반폭 · 바닥 · 창턱 · 처마 (레일 위 m)
def grid(m, x, side, zs, ys, holes, mat, ext):           # 옆벽: 구멍을 뺀 칸마다 네모 (ext = 밖을 봄)
    zs = sorted(set(zs) | {h[k] for h in holes for k in (0, 1)}); ys = sorted(set(ys) | {h[k] for h in holes for k in (2, 3)})
    for a, b in zip(zs, zs[1:]):
        for c, d in zip(ys, ys[1:]):
            if any(h[0] <= (a + b) / 2 <= h[1] and h[2] <= (c + d) / 2 <= h[3] for h in holes): continue
            q = [(x, c, a), (x, c, b), (x, d, b), (x, d, a)]; m.quad(mat((c + d) / 2, (a + b) / 2), *(q if (side > 0) != ext else q[::-1]))
def bogie(m, z, wb, n=2, r=.43):
    for s in (-1, 1):
        m.box('under', (s * 1.0, .55, z), (.16, .26, wb * (n - 1) + 1.0)); m.box('under', (s * 1.02, .82, z), (.34, .3, .5))
        for i in range(n):
            w = z + (i - (n - 1) / 2) * wb; m.cyl('wheel', (s * .70, r, w), (s * .82, r, w), r, 18); m.cyl('under', (s * .82, r, w), (s * 1.12, r, w), .14, 8); m.box('under', (s * 1.0, .43, w), (.22, .34, .36))
    for i in range(n): m.cyl('wheel', (-.7, r, z + (i - (n - 1) / 2) * wb), (.7, r, z + (i - (n - 1) / 2) * wb), .07, 6, cap=False)
def paint(m):
    for k in ('body', 'band', 'trim', 'roof', 'under', 'white', 'loco'): m.mat_(k, COL[k], .05, .45 if k != 'under' else .9)
    m.mat_('wheel', '#5c5753', .7, .45); m.mat_('rub', '#17181a', 0, .9); m.mat_('dark', '#1c1f22', 0, .7); m.mat_('red', COL['red'], .05, .42); m.mat_('lampw', '#f2ead2', 0, .4); m.mat_('steel', '#8f9496', .8, .4)
ROOF = [(CW, EV), (1.44, 3.46), (1.2, 3.62), (.7, 3.74), (0, 3.78), (-.7, 3.74), (-1.2, 3.62), (-1.44, 3.46), (-CW, EV)]
def shell(m, wins, doors, end_windows=True):
    H = CL / 2; hol = wins + doors; ms = lambda y, z: 'trim' if y > 3.04 or abs(z) > H - .14 else 'band' if SI - .17 < y and abs(z) < H - 1.3 else 'body'
    for s in (-1, 1): grid(m, s * CW, s, [-H, -H + .14, -H + 1.3, H - 1.3, H - .14, H], [.98, SI - .17, 3.04, EV], hol, ms, True)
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
        for s in (-1, 1): m.box('body', (s * (CW - .05), (c + 2.05) / 2, (a + b) / 2), (.04, 2.05 - c, b - a)); m.box('body', (s * (CW - .05), 3.02, (a + b) / 2), (.04, .2, b - a)); [m.box('body', (s * (CW - .05), 2.48, z), (.05, .9, .13)) for z in (a + .06, b - .06)]; m.cyl('steel', (s * (CW + .04), 1.35, b + .08), (s * (CW + .04), 2.7, b + .08), .016, 5)
m = Mesh(); paint(m); shell(m, WIN, DOOR); leafdoor(m)
for a, b, c, d in WIN:
    for s in (-1, 1):
        for q in ((a, a + .05), (b - .05, b)): m.box('rub', (s * (CW - .02), (c + d) / 2, (q[0] + q[1]) / 2), (.06, d - c, .05))
        for y in (c + .02, d - .02): m.box('rub', (s * (CW - .02), y, (a + b) / 2), (.06, .05, b - a))
# 속: 벽 · 천장 · 바닥 · 좌석 (2 + 2 · 한쪽 18 줄) · 선반 · 직접 조명 (형광등 두 줄)
m.mat_('inw', '#cfc9b8', 0, .8); m.mat_('floor', '#6e675c', 0, .8); m.mat_('seat', '#7b3b38', 0, .9); m.mat_('head', '#dedbd0', 0, .9); m.mat_('arm', '#3a3b3d', 0, .6); m.mat_('lamp', '#fff6df', 0, .5); m.mat_('wood', '#8b6a48', 0, .6); I = CW - .09; HB = CL / 2 - 1.55
for s in (-1, 1): grid(m, s * I, s, [-CL / 2, CL / 2], [FL, EV], WIN + DOOR, lambda y, z: 'inw', False); m.box('steel', (s * 1.17, 3.0, 0), (.5, .035, 2 * HB - .4)); m.box('lamp', (s * .55, 3.40, 0), (.14, .03, 2 * HB - 1.2), 't')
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
m.mat_('dest', '#ffffff', 0, .5, img('dest.png'))            # 행선판 (창 아래 · 차체 가운데 · 양쪽)
for s in (-1, 1):
    x = s * (CW + .03); y = SI - .36; m.box('steel', (s * (CW + .012), y, 0), (.03, .31, 1.18))
    q = [(x, y - .14, s * .56), (x, y - .14, -s * .56), (x, y + .14, -s * .56), (x, y + .14, s * .56)]; m.quad('dest', *q, uv=[(0, 1), (1, 1), (1, 0), (0, 0)])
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
m.mat_('logo', '#ffffff', .05, .42, img('korail.png')); m.mat_('num', '#ffffff', 0, .5, img('num7421.png')); m.mat_('warn', '#c9a227', 0, .6)
m.box('under', (0, 1.32, 0), (2.7, .32, L - 1.3)); m.box('loco', (0, 1.42, 0), (2 * W, .16, L - .7)); m.box('under', (0, .78, 0), (2.6, .85, 5.2)); [bogie(m, z, 1.7, 3, .508) for z in (-6.5, 6.5)]
m.mat_('cabw', '#a9b3a4', 0, .8); m.mat_('desk', '#4b5350', .1, .7); m.mat_('dial', '#e9e6da', 0, .5); m.mat_('floor', '#4a4742', 0, .9); m.mat_('seat', '#2f3338', 0, .9)
def face(mt, q, n):                                       # 네모 하나 · n 쪽을 봄 (뒤에서는 안 보임 → 유리는 밖에서만 보임)
    q = [np.array(v, float) for v in q]; m.quad(mt, *(q if np.cross(q[1] - q[0], q[2] - q[0]) @ np.array(n, float) > 0 else q[::-1]))
def cab():                                                # 운전실: 앞 · 뒤 · 옆이 창으로 뚫린 벽 (겉 = 도색 · 속 = 회녹색) · 왼쪽이 운전석
    CX, Z0, Z1, YF, YT = W - .03, 6.84, 9.14, 1.95, 3.85
    def wall(P, us, holes, n):
        us = sorted(set(us) | {h[k] for h in holes for k in (0, 1)}); ys = [1.5, YF, 2.1, 2.7, 3.18, 3.78, YT]
        for a, b in zip(us, us[1:]):
            for c, d in zip(ys, ys[1:]):
                g = any(h[0] <= (a + b) / 2 <= h[1] and 3.1 < (c + d) / 2 < 3.78 for h in holes); q = lambda o: [np.add(P(u, y), np.multiply(n, o)) for u, y in ((a, c), (b, c), (b, d), (a, d))]
                face('glass' if g else 'loco' if d < 2.11 else 'white' if d < 2.71 else 'red', q(0), n)
                if not g and c >= YF: face('cabw', q(-.05), [-v for v in n])
    for z, k in ((Z1, 1), (Z0, -1)): wall(lambda x, y: (x, y, z), [-CX, CX], [(-1.4, -.14), (.14, 1.4)] if k > 0 else [(-1.44, -1.0), (1.0, 1.44)], (0, 0, k))
    for k in (-1, 1): wall(lambda z, y: (k * CX, y, z), [Z0, Z1], [(7.14, 7.96), (8.04, 8.89)], (k, 0, 0))
    face('floor', [(-CX, YF, Z0), (CX, YF, Z0), (CX, YF, Z1), (-CX, YF, Z1)], (0, 1, 0)); face('cabw', [(-CX, YT - .04, Z0), (CX, YT - .04, Z0), (CX, YT - .04, Z1), (-CX, YT - .04, Z1)], (0, -1, 0))
    m.box('desk', (.8, 2.42, 8.860), (1.2, .94, .42)); m.box('desk', (.8, 2.93, 8.940), (1.2, .22, .26)); m.box('desk', (1.28, 2.5, 8.240), (.3, 1.0, .55))      # 운전대 · 제어대
    for x in (.42, .62, .82, 1.02):                       # 계기: 검은 테 · 흰 눈금판 · 바늘 (운전석을 봄)
        for r, z, mt in ((.06, 8.800, 'dark'), (.05, 8.795, 'dial')): ring = [(x + r * np.cos(t), 2.965 + r * np.sin(t), z) for t in np.linspace(0, 2 * np.pi, 17)]; m.tri(mt, np.array([[(x, 2.965, z), b, a] for a, b in zip(ring, ring[1:])]).reshape(-1, 3), np.tile([0, 0, -1.], (48, 1)))
        m.box('dark', (x + .01, 2.977, 8.790), (.006, .042, .003))
    m.cyl('steel', (1.22, 3.0, 8.140), (1.12, 3.1, 8.120), .014, 6); m.cyl('red', (1.12, 3.1, 8.120), (1.08, 3.12, 8.120), .026, 8); m.cyl('steel', (1.3, 3.0, 8.340), (1.16, 3.08, 8.340), .012, 6)
    for x in (.75, -.85): m.box('seat', (x, 2.45, 7.440), (.5, .12, .48)); m.box('seat', (x, 2.8, 7.200), (.5, .6, .1)); m.box('desk', (x, 2.18, 7.440), (.12, .46, .12))
    for x in (.55, -.75): m.cyl('dark', (x, 3.17, 9.170), (x + .34, 3.62, 9.170), .012, 5)      # 창닦이
def band(x, z0, z1, ys, mts):                              # 옆 몸통: 아래에서 위로 띠마다 한 색
    for s in (-1, 1): [face(mt, [(s * x, a, z0), (s * x, b, z0), (s * x, b, z1), (s * x, a, z1)], (s, 0, 0)) for a, b, mt in zip(ys, ys[1:], mts)]
def pic(mt, c, w, h, n):                                  # 그림판 (글자가 바로 읽히게) · n = 보는 쪽
    n = np.array(n, float); r = np.cross([0, 1, 0], n); u = np.array([0, 1., 0]); c = np.array(c, float); m.quad(mt, c - r * w / 2 - u * h / 2, c + r * w / 2 - u * h / 2, c + r * w / 2 + u * h / 2, c - r * w / 2 + u * h / 2, uv=[(0, 1), (1, 1), (1, 0), (0, 0)])
cab(); X = 1.12; B = -f + 1.0; B1 = B + 2.3; T = 3.85
band(X, B1, 6.84, [1.5, 2.1, T], ['loco', 'white']); band(X, B, B1, [1.5, 2.1, 2.7, T], ['loco', 'white', 'red'])      # 긴 몸통 · 뒤끝 2.3 m 는 빨강
strip(m, 'loco', [(X, T), (X - .34, T + .28), (-X + .34, T + .28), (-X, T)], B1, 6.84, 1, 1, True); strip(m, 'red', [(X, T), (X - .34, T + .28), (-X + .34, T + .28), (-X, T)], B, B1, 1, 1, True)
for a, b, mt in ((1.5, 2.1, 'loco'), (2.1, 2.7, 'white'), (2.7, T, 'red')): face(mt, [(-X, a, B), (X, a, B), (X, b, B), (-X, b, B)], (0, 0, -1))
face('red', [(-X, T, B), (X, T, B), (X - .34, T + .28, B), (-X + .34, T + .28, B)], (0, 0, -1))
strip(m, 'red', [(W - .03, 3.85), (W - .75, 4.3), (-W + .75, 4.3), (-W + .03, 3.85)], 6.8, 9.16, 1, 1, True)      # 운전실 지붕
for z, n in ((9.16, 1), (6.8, -1)): face('red', [(W - .03, 3.85, z), (W - .75, 4.3, z), (-W + .75, 4.3, z), (-W + .03, 3.85, z)], (0, 0, n))
NX, NZ = .82, 9.98                                         # 앞 코: 창 밑까지 · 빨강 / 흰 띠 / 파랑
for a, b, mt in ((1.5, 2.1, 'loco'), (2.1, 2.7, 'white'), (2.7, 2.92, 'red')): face(mt, [(-NX, a, NZ), (NX, a, NZ), (NX, b, NZ), (-NX, b, NZ)], (0, 0, 1)); [face(mt, [(s * NX, a, 9.14), (s * NX, a, NZ), (s * NX, b, NZ), (s * NX, b, 9.14)], (s, 0, 0)) for s in (-1, 1)]
face('red', [(-NX, 2.92, NZ), (NX, 2.92, NZ), (NX, 3.12, 9.14), (-NX, 3.12, 9.14)], (0, 1, .2)); [face('red', [(s * NX, 2.92, NZ), (s * NX, 3.12, 9.14), (s * NX, 2.92, 9.14)] + [(s * NX, 2.92, 9.5)], (s, 0, 0)) for s in (-1, 1)]
pic('logo', (0, 2.4, NZ + .012), 1.3, .33, (0, 0, 1)); [pic('logo', (s * (X + .012), 3.0, 2.45), 3.4, .85, (s, 0, 0)) for s in (-1, 1)]
[pic('num', (x, 4.04, 9.175), .5, .2, (0, 0, 1)) for x in (-.46, .46)]; [pic('num', (x, 3.6, B - .012), .5, .2, (0, 0, -1)) for x in (-.5, .5)]; [pic('num', (s * (W - .015), 2.4, 8.0), .5, .2, (s, 0, 0)) for s in (-1, 1)]
for y in (3.96, 4.16): m.cyl('lampw', (0, y, 9.16), (0, y, 9.22), .085, 12)
for y in (3.5, 3.72): m.cyl('lampw', (0, y, B), (0, y, B - .05), .085, 12)
for s in (-1, 1):
    for z0, z1, y0, y1 in ((4.4, 6.2, 2.5, 3.5), (-8.9, -5.4, 2.2, 3.1), (-1.6, .4, 3.1, 3.7)):      # 흡기 · 냉각기 그릴
        m.box('dark', (s * X, (y0 + y1) / 2, (z0 + z1) / 2), (.03, y1 - y0, z1 - z0)); [m.box('steel', (s * (X + .02), y0 + .08 + k * .13, (z0 + z1) / 2), (.02, .03, z1 - z0)) for k in range(int((y1 - y0) / .13))]
    for z in np.arange(-5.0, 4.2, .95): m.box('white', (s * (X + .006), 2.42, z), (.02, .5, .86), 'k' if 0 else '')      # 옆 문짝
    for y in (2.05, 2.55): m.cyl('loco', (s * 1.5, y, B - .3), (s * 1.5, y, 6.7), .02, 5, cap=False)
    for z in np.linspace(B - .3, 6.7, 11): m.cyl('loco', (s * 1.5, 1.5, z), (s * 1.5, 2.55, z), .02, 5, cap=False)
    m.cyl('loco', (s * 1.5, 1.5, f - .2), (s * 1.5, 2.75, f - .2), .022, 5, cap=False); m.cyl('loco', (s * 1.5, 2.75, f - .2), (s * .85, 2.75, f - .2), .022, 5, cap=False); m.cyl('loco', (s * 1.5, 1.5, -f + .2), (s * 1.5, 2.6, -f + .2), .022, 5, cap=False)
for z in (-8.4, -6.9, -5.4): m.cyl('dark', (0, T + .27, z), (0, T + .39, z), .58, 18)
m.box('under', (0, T + .36, 1.6), (.9, .2, 1.6)); m.box('under', (0, 4.38, 8.0), (.5, .14, .5)); [m.cyl('dark', (x, 4.42, 8.7), (x, 4.42, 9.15), .11, 12) for x in (-.16, .16)]
for z, s in ((f - .35, 1), (-f + .35, -1)):              # 앞뒤 벽판: 파랑 · 아래에 노랑 검정 빗금
    m.box('loco', (0, 1.08, z), (2.95, .95, .2)); m.box('under', (0, .88, z + s * .32), (.3, .3, .6)); [m.box('warn' if k % 2 else 'dark', (-1.4 + k * .2, .66, z + s * .105), (.2, .13, .012)) for k in range(15) if abs(k - 7) > 1]
    for x in (-.55, .55): m.cyl('steel', (x, 1.42, z + s * .1), (x, 1.42, z + s * .14), .1, 12)
save(m, 'loco')
