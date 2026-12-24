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
    for k in ('body', 'band', 'trim', 'roof', 'under', 'white', 'loco'): pm(m, k, COL[k], 0, .3 if k != 'under' else .9, 'paint', 1.6)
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
# ── 속 (눈 가까이): 재질 그림을 입힌 벽 · 바닥 · 좌석 · 선반 · 커튼 · 등 · 창틀 ──
I = CW - .09; HB = CL / 2 - 1.55
def innards(m):
    pm(m, 'inw', '#e6e0d0', 0, .6, 'wall', 1.6); pm(m, 'dado', '#a89a84', 0, .6, 'wall', 1.6); pm(m, 'ceil', '#f0ede3', 0, .7, 'wall', 1.6); pm(m, 'floor', '#948b7d', 0, .55, 'floor', 1.2); pm(m, 'seat', '#a84a45', 0, .95, 'cloth', .62); pm(m, 'seatb', '#5d2f30', 0, .8, 'skin', 1.2)
    pm(m, 'head', '#efece2', 0, .95, 'linen', .6); pm(m, 'curt', '#b79a6c', 0, .95, 'linen', .6); pm(m, 'arm', '#46474a', 0, .6, 'skin', 1.2, ns=.35); pm(m, 'alu', '#c4c7c8', .85, .36, 'metal', 3.); pm(m, 'wood', '#a97f54', 0, .45, 'wood', 1.2); m.mat_('gask', '#232427', 0, .7)
    pm(m, 'grille', '#c9c8c0', .1, .6, 'grille', .4); m.mat_('lamp', '#fff4dc', 0, .5, glow=2.6); m.mat_('rod', '#c4c7c8', .85, .3); m.mat_('led', '#ffffff', 0, .4, pbr('led'), glow=1.6); m.mat_('sign', '#ffffff', 0, .5, pbr('sign')); m.mat_('map', '#ffffff', 0, .35, pbr('map')); m.mat_('bagA', '#2f3b4c', 0, .9); m.mat_('bagB', '#6a4a33', 0, .7); m.mat_('bagC', '#54584a', 0, .9); m.mat_('ext', '#c0261f', 0, .35); m.mat_('gap', '#2a2a2a', 0, .9)
def board(m, mt, c, w, h, n):                             # 글씨가 바로 읽히는 판
    n = np.array(n, float); r = np.cross([0, 1, 0], n); u = np.array([0, 1., 0]); c = np.array(c, float); m.quad(mt, c - r * w / 2 - u * h / 2, c + r * w / 2 - u * h / 2, c + r * w / 2 + u * h / 2, c - r * w / 2 + u * h / 2, uv=[(0, 1), (1, 1), (1, 0), (0, 0)])
def window(m, s, a, b, c, d):                             # 창 하나: 둥근 모서리의 고무 · 알루미늄 안틀 · 창턱 · 묶은 커튼
    x0, x1 = s * (CW - .012), s * (I - .012); w = .045; R_ = .11
    for z0, z1 in ((a, a + w), (b - w, b)): m.box('gask', ((x0 + x1) / 2, (c + d) / 2, (z0 + z1) / 2), (abs(x1 - x0), d - c, w))
    for y0 in (c, d - w): m.box('gask', ((x0 + x1) / 2, y0 + w / 2, (a + b) / 2), (abs(x1 - x0), w, b - a))
    for z, sz in ((a + w, 1), (b - w, -1)):               # 모서리 둥글림 (밖 · 안 두 면)
        for y, sy in ((c + w, 1), (d - w, -1)):
            t = np.linspace(0, np.pi / 2, 6); arc = [(y + sy * R_ * (1 - np.sin(q)), z + sz * R_ * (1 - np.cos(q))) for q in t]
            for x, nx in ((x0 - s * .01, s), (x1 + s * .01, -s)):
                T_ = []
                for p, q in zip(arc, arc[1:]): v = [np.array([x, y, z]), np.array([x, *p]), np.array([x, *q])]; T_ += v if np.cross(v[1] - v[0], v[2] - v[0])[0] * nx > 0 else [v[0], v[2], v[1]]
                m.tri('gask', T_)
            for p, q in zip(arc, arc[1:]):
                v = [(x0, *p), (x1, *p), (x1, *q), (x0, *q)]; n = np.cross(np.subtract(v[1], v[0]), np.subtract(v[2], v[0])); m.quad('gask', *(v if n[1] * sy + n[2] * sz > 0 else v[::-1]))
    f = .05; x = s * (I - .008)                           # 안쪽 알루미늄 테
    for z0 in (a - f / 2, b + f / 2): m.rbox('alu', (x, (c + d) / 2, z0), (.03, d - c + 2 * f, f), .01)
    m.rbox('alu', (x, d + f / 2, (a + b) / 2), (.03, f, b - a), .01); m.rbox('alu', (s * (I - .045), c - .018, (a + b) / 2), (.12, .035, b - a + .16), .012)      # 위 테 · 창턱
    m.cyl('alu', (s * (I - .05), d + .10, a - .12), (s * (I - .05), d + .10, b + .12), .011, 6)      # 커튼 봉 · 한쪽으로 묶은 커튼 (주름)
    for z0, sg in ((a - .13, 1), (b + .13, -1)):
        n = 15 if type(m).rbox is getattr(m.rbox, '__func__', None) else 6; t = np.linspace(0, 1, n); ys = np.array([d + .095, d - .2, c + .42, c + .3, c - .02]); wd = np.array([.25, .24, .15, .10, .17]); V = np.array([[(s * (I - .055 - .022 * np.sin(k * 2.4) * (1 if q != 3 else .4)), ys[q], z0 + sg * t[k] * wd[q]) for k in range(n)] for q in range(5)])
        for q in range(4):
            for k in range(n - 1): m.quad('curt', V[q, k], V[q, k + 1], V[q + 1, k + 1], V[q + 1, k]); m.quad('curt', V[q + 1, k], V[q + 1, k + 1], V[q, k + 1], V[q, k])      # 앞뒤 면
        m.rbox('curt', (s * (I - .055), c + .3, z0 + sg * .05), (.07, .035, .115), .012)
def seatlite(m, s, z):                                     # 안을 들여다볼 일이 없는 앞쪽 객차의 자리
    for x in (.615, 1.095): m.box('seat', (s * x, FL + .43, z), (.455, .15, .48)); m.box('seat', (s * x, FL + .84, z - .33), (.455, .80, .12), 'b'); m.box('head', (s * x, FL + 1.12, z - .33), (.375, .24, .14), 'b')
def seat(m, s, z, row):                                   # 두 사람 자리: 둥글린 방석 · 날개 달린 등받이 · 흰 덮개 · 팔걸이 · 뒤 주머니와 받침대
    y = FL; tilt = 13.
    for x in (.615, 1.095):
        X = s * x; m.rbox('seat', (X, y + .43, z + .02), (.462, .15, .50), .05, rot=5.); m.rbox('seat', (X, y + .445, z + .235), (.455, .12, .10), .045)
        B = lambda h, f: (X, y + .44 + h * np.cos(np.radians(tilt)) + f * np.sin(np.radians(tilt)), z - .235 - h * np.sin(np.radians(tilt)) + f * np.cos(np.radians(tilt)))
        m.rbox('seat', B(.30, .0), (.455, .56, .12), .045, rot=-tilt); m.rbox('seat', B(.20, .045), (.36, .20, .07), .03, rot=-tilt); m.rbox('seat', B(.69, .0), (.455, .27, .125), .05, rot=-tilt)
        for e in (-1, 1): q = B(.40, .05); m.rbox('seat', (q[0] + e * .20, q[1], q[2]), (.055, .56, .09), .026, rot=-tilt)
        m.rbox('head', B(.715, .004), (.375, .235, .142), .05, rot=-tilt)
        m.rbox('seatb', B(.36, -.068), (.42, .84, .03), .012, rot=-tilt); m.rbox('arm', B(.24, -.09), (.34, .24, .025), .01, rot=-tilt); m.rbox('alu', B(.62, -.088), (.30, .03, .02), .008, rot=-tilt)
    for x in (.365, .855, 1.345): m.rbox('arm', (s * x, y + .635, z - .02), (.05, .045, .44), .02); m.rbox('alu', (s * x, y + .52, z - .19), (.03, .22, .04), .01)
    m.rbox('alu', (s * .365, y + .43, z), (.03, .16, .42), .014); m.box('gap', (s * .86, y + .19, z), (.62, .30, .20), 'b'); m.rbox('alu', (s * .86, y + .035, z), (.80, .05, .30), .02)
    m.cyl('alu', (s * .42, y + .16, z - .40), (s * 1.30, y + .16, z - .40), .016, 6); [m.cyl('alu', (s * x, y + .16, z - .40), (s * x, y + .26, z - .16), .012, 5) for x in (.5, 1.22)]      # 발걸이
def interior(m, lite=False):
    if lite: m.rbox = lambda mat, c, sz, r=.02, R=None, rot=0.: m.box(mat, c, sz, '', R)      # 들어가지 않는 앞 객차: 모서리를 둥글리지 않음
    innards(m); H = CL / 2; L = 2 * HB; DY = SI - .20
    for a, b, c, d in WIN:
        for s in (-1, 1): window(m, s, a, b, c, d)
    for s in (-1, 1):
        grid(m, s * I, s, [-H, H], [FL, DY, EV], WIN + DOOR, lambda y, z: 'dado' if y < DY else 'inw', False)
        m.rbox('alu', (s * (I - .012), DY, 0), (.025, .03, L), .008); m.rbox('arm', (s * (I - .015), FL + .06, 0), (.03, .12, L), .01)      # 허리띠 · 걸레받이
        m.rbox('dado', (s * (I - .06), FL + .16, 0), (.11, .16, L), .02); q = [(s * (I - .118), FL + .11, L / 2 - .1), (s * (I - .118), FL + .11, .1 - L / 2), (s * (I - .118), FL + .21, .1 - L / 2), (s * (I - .118), FL + .21, L / 2 - .1)]; m.quad('grille', *(q[::-1] if s > 0 else q), uv=(lambda u: u[::-1] if s > 0 else u)([(0, 0), (L / 1.2, 0), (L / 1.2, .25), (0, .25)]))      # 바닥 난방 덮개
        for z in np.linspace(-8.55, 8.55, 9)[:-1] + 1.069: m.box('gap', (s * (I - .002), 2.36, z), (.006, 1.42, .008)); m.box('gap', (s * (I - .002), 1.5, z), (.006, .55, .008)); m.cyl('alu', (s * (I - .005), 2.42, z), (s * (I - .07), 2.42, z), .008, 5); m.cyl('alu', (s * (I - .07), 2.42, z), (s * (I - .075), 2.46, z), .012, 5)      # 판 이음 · 옷걸이
        R0, R1 = I - .02, .97                              # 선반: 가로대 다섯 · 앞 테 · 받침쇠
        for k in range(6): x = R0 - .05 - (R0 - R1 - .06) * k / 5; m.cyl('rod', (s * x, 2.985 + .004 * k, -L / 2 + .15), (s * x, 2.985 + .004 * k, L / 2 - .15), .009, 6, cap=False)
        m.rbox('alu', (s * R1, 3.0, 0), (.035, .06, L - .3), .014); m.box('sign', (s * (R1 - .0185), 3.0, 0), (.001, .03, .001))
        for z in np.linspace(-L / 2 + .3, L / 2 - .3, 12): m.rbox('alu', (s * (R0 + R1) / 2, 2.965, z), (R0 - R1, .028, .026), .008); m.cyl('alu', (s * (R0 - .005), 2.84, z), (s * (R1 + .1), 2.965, z), .010, 5, cap=False)
        # 천장: 옆 곡면 · 등 (빛나는 덮개 + 알루미늄 테) · 가운데 판
        pr = [(I, EV - .02), (I - .05, EV + .05), (1.28, 3.37), (1.12, 3.425), (.80, 3.45)]
        for (xa, ya), (xb, yb) in zip(pr, pr[1:]): q = [(s * xa, ya, -H), (s * xa, ya, H), (s * xb, yb, H), (s * xb, yb, -H)]; m.quad('ceil', *(q if s > 0 else q[::-1]))
        m.rbox('lamp', (s * .69, 3.428, 0), (.17, .06, L - .5), .028)
        for x in (.80, .58): m.rbox('alu', (s * x, 3.44, 0), (.022, .05, L - .4), .008)
        q = [(s * .80, 3.45, -H), (s * .80, 3.45, H), (s * .20, 3.462, H), (s * .20, 3.462, -H)]; m.quad('ceil', *(q if s > 0 else q[::-1])); m.rbox('alu', (s * .205, 3.455, 0), (.02, .025, L - .4), .006)
        for z in np.arange(-9, 9.1, 2.25): m.box('gap', (s * .39, 3.4575, z), (.36, .003, .008)); m.box('gap', (s * 1.0, 3.436, z), (.34, .003, .008)); m.cyl('alu', (s * .39, 3.452, z + 1.1), (s * .39, 3.462, z + 1.1), .07, 14)      # 판 이음 · 스피커
    q = [(.20, 3.452, -H), (.20, 3.452, H), (-.20, 3.452, H), (-.20, 3.452, -H)]; m.quad('grille', *q, uv=[(1, -H / .4), (1, H / .4), (0, H / .4), (0, -H / .4)])      # 가운데 냉난방 창살
    m.quad('floor', (-I, FL, H), (I, FL, H), (I, FL, -H), (-I, FL, -H)); [m.box('alu', (s * .33, FL + .002, 0), (.03, .004, L)) for s in (-1, 1)]
    for z, f in ((-HB, 1), (HB, -1)):                     # 객실 끝 칸막이: 나뭇결 판 · 문틀 · 전광판 · 안내판 · 소화기
        for s in (-1, 1): m.box('wood', (s * .955, FL + 1.12, z), (.95, 2.24, .05)); m.rbox('alu', (s * .485, FL + 1.02, z), (.04, 2.04, .075), .012); m.box('arm', (s * .955, FL + .06, z), (.93, .12, .058)); board(m, 'map' if s < 0 else 'sign', (s * .95, FL + 1.42, z + f * .0265), .50 if s < 0 else .52, .70 if s < 0 else .17, (0, 0, f))
        m.box('wood', (0, FL + 2.14, z), (.98, .20, .05)); m.rbox('alu', (0, FL + 2.035, z), (.98, .03, .075), .01); m.rbox('gask', (0, FL + 2.15, z + f * .035), (.80, .13, .05), .015); board(m, 'led', (0, FL + 2.15, z + f * .061), .76, .095, (0, 0, f))
        m.cyl('ext', (1.32, FL + .12, z + f * .11), (1.32, FL + .52, z + f * .11), .07, 14); m.cyl('gask', (1.32, FL + .52, z + f * .11), (1.32, FL + .60, z + f * .11), .025, 8)
    for s in (-1, 1): [seatlite(m, s, -HB + .75 + i * (2 * HB - 1.4) / 17) if lite else seat(m, s, -HB + .75 + i * (2 * HB - 1.4) / 17, i) for i in range(18)]
    rg = np.random.default_rng(3)                          # 선반 위의 짐 (드문드문)
    for s, z, k in ((1, -6.6, 0), (1, -3.2, 1), (-1, -7.6, 2), (-1, -2.4, 0), (1, 1.8, 2), (-1, 2.6, 1), (1, 6.4, 0), (-1, 7.0, 1)): w = rg.uniform(.36, .58); h = rg.uniform(.19, .25); mt = 'bag' + 'ABC'[k]; m.rbox(mt, (s * 1.20, 3.0 + h / 2, z), (.32, h, w), .05); m.rbox(mt, (s * 1.02, 3.0 + h * .45, z), (.05, h * .5, w * .6), .02); m.rbox('gask', (s * 1.03, 3.0 + h * .8, z), (.03, .02, .14), .008)
    for z, s in ((-H, -1), (H, 1)):                       # 통로문: 고무 테의 창 (뒤쪽 전망) · 손잡이 · 끝벽
        m.box('alu', (0, FL + .38, z), (.84, .76, .05)); m.box('alu', (0, FL + 1.94, z), (.84, .12, .05)); [m.box('alu', (a * .385, FL + 1.32, z), (.07, 1.12, .05)) for a in (-1, 1)]
        for a in (-1, 1): m.rbox('gask', (a * .345, FL + 1.32, z), (.026, 1.14, .07), .01); m.box('inw', (a * .95, FL + 1.1, z - s * .06), (1.0, 2.2, .04)); m.rbox('alu', (a * .46, FL + 1.0, z - s * .085), (.045, 2.0, .03), .01); m.cyl('alu', (a * .56, FL + .7, z - s * .12), (a * .56, FL + 1.6, z - s * .12), .016, 8)
        for y in (FL + .765, FL + 1.875): m.rbox('gask', (0, y, z), (.70, .026, .07), .01)
        m.rbox('alu', (.30, FL + .72, z - s * .05), (.03, .03, .10), .01); m.box('inw', (0, FL + 2.12, z - s * .06), (.84, .24, .04))
for nme_, lite_ in (('coach', False), ('coachb', True)):
    m = Mesh(); paint(m); shell(m, WIN, DOOR); leafdoor(m)
    interior(m, lite_)
    m.mat_('dest', '#ffffff', 0, .5, img('dest.png'))            # 행선판 (창 아래 · 차체 가운데 · 양쪽)
    for s in (-1, 1):
        x = s * (CW + .03); y = SI - .36; m.box('steel', (s * (CW + .012), y, 0), (.03, .31, 1.18))
        q = [(x, y - .14, s * .56), (x, y - .14, -s * .56), (x, y + .14, -s * .56), (x, y + .14, s * .56)]; m.quad('dest', *q, uv=[(0, 1), (1, 1), (1, 0), (0, 0)])
    save(m, nme_)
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
pm(m, 'cabw', '#b4bfae', 0, .6, 'paint', 1.6); pm(m, 'desk', '#7d8a80', 0, .55, 'paint', .8); pm(m, 'pad', '#4a4d50', 0, .8, 'skin', 1.2, ns=.35); pm(m, 'floor', '#5b5750', 0, .8, 'floor', 1.2); pm(m, 'seat', '#3a4048', 0, .9, 'cloth', .62); pm(m, 'alu', '#c4c7c8', .85, .36, 'metal', 3.); pm(m, 'padc', '#d6d4c6', 0, .85, 'skin', 1.2, ns=.3); m.mat_('panel', '#ffffff', 0, .5, pbr('panel'), nrm=pbr('panel_n'), glow=.35); m.mat_('sheet', '#ffffff', 0, .9, pbr('sheet')); m.mat_('amber', '#ffb45a', 0, .4, glow=1.2)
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
    face('padc', [(-CX, YT - .045, Z0), (CX, YT - .045, Z0), (CX, YT - .045, Z1), (-CX, YT - .045, Z1)], (0, -1, 0)); [m.box('dark', (0, YT - .048, z), (2 * CX, .004, .012)) for z in (7.3, 7.9, 8.5)]
    m.rbox('desk', (.72, 2.42, 8.90), (1.5, .94, .40), .03); m.rbox('pad', (.72, 2.905, 8.86), (1.54, .05, .50), .022)      # 운전대 · 윗판
    n = np.array([0, .34, -.94]); n /= np.linalg.norm(n); up_ = np.array([0, n[1] * 0 + .94, .34]); up_ /= np.linalg.norm(up_); c = np.array([.72, 3.02, 8.955]); r_ = np.array([-1., 0, 0])      # 비스듬한 계기판 (운전석을 봄) · 차양
    m.quad('panel', *[c + r_ * a * .63 + up_ * b * .105 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))], uv=[(0, 1), (1, 1), (1, 0), (0, 0)]); m.box('desk', (.72, 3.0, 9.03), (1.34, .2, .09)); m.rbox('pad', (.72, 3.125, 8.975), (1.38, .028, .20), .013); [m.rbox('pad', (.72 + e * .665, 3.02, 8.965), (.035, .22, .18), .014) for e in (-1, 1)]
    q = [np.array([.30 + a * .10, 2.934 + (b + 1) * .003, 8.76 + b * .135]) for a, b in ((1, -1), (-1, -1), (-1, 1), (1, 1))]; m.quad('sheet', *q, uv=[(0, 1), (1, 1), (1, 0), (0, 0)]); m.rbox('alu', (.30, 2.944, 8.90), (.10, .012, .03), .005)      # 시각표와 집게
    m.rbox('desk', (1.27, 2.46, 8.33), (.34, .98, .62), .03); m.rbox('pad', (1.27, 2.965, 8.33), (.36, .03, .64), .013)      # 제어대: 가감간 · 역전기 · 제동 변
    for z, h, mt in ((8.12, .15, 'red'), (8.30, .11, 'dark')): m.box('dark', (1.24, 2.983, z), (.16, .008, .035)); m.cyl('alu', (1.24, 2.97, z), (1.19, 2.97 + h, z - .02), .011, 8); m.cyl(mt, (1.19, 2.965 + h, z - .055), (1.19, 2.965 + h, z + .03), .021, 10)
    m.cyl('alu', (1.27, 2.97, 8.52), (1.27, 3.05, 8.52), .035, 12); m.cyl('alu', (1.27, 3.05, 8.52), (1.09, 3.075, 8.47), .012, 8); m.cyl('dark', (1.11, 3.06, 8.475), (1.05, 3.085, 8.458), .02, 8)
    m.rbox('pad', (.02, 3.0, 8.86), (.17, .15, .14), .015); m.rbox('dark', (.02, 3.02, 8.775), (.055, .2, .05), .02); m.cyl('amber', (.07, 3.05, 8.789), (.07, 3.05, 8.782), .012, 10)      # 무전기 · 수화기
    for k in range(9): a, b = [(.02 + .025 * np.cos(q * 5), 2.93 - .02 * q, 8.76 + .025 * np.sin(q * 5)) for q in (k * .5, k * .5 + .5)]; m.cyl('dark', a, b, .006, 5, cap=False)
    for a0, a1 in ((-1.4, -.14), (.14, 1.4)):             # 앞창: 두꺼운 고무 테 · 햇빛 가리개
        for x in (a0, a1): m.rbox('pad', (x, 3.44, Z1 - .05), (.05, .72, .06), .018)
        for y in (3.12, 3.77): m.rbox('pad', ((a0 + a1) / 2, y, Z1 - .05), (a1 - a0 + .05, .05, .06), .018)
        m.rbox('padc', ((a0 + a1) / 2, 3.70, Z1 - .12), (.62, .16, .014), .006, rot=16.); [m.cyl('alu', ((a0 + a1) / 2 + e * .2, 3.79, Z1 - .09), ((a0 + a1) / 2 + e * .2, 3.76, Z1 - .11), .007, 5) for e in (-1, 1)]
    for k in (-1, 1):                                     # 옆창 테 · 팔걸이
        for z0, z1 in ((7.14, 7.96), (8.04, 8.89)):
            for z in (z0, z1): m.rbox('pad', (k * (CX - .05), 3.44, z), (.05, .72, .045), .016)
            for y in (3.12, 3.77): m.rbox('pad', (k * (CX - .05), y, (z0 + z1) / 2), (.05, .045, z1 - z0), .016)
        m.rbox('pad', (k * (CX - .09), 3.07, 8.0), (.12, .05, 1.4), .02)
    m.cyl('dark', (0, 3.70, 9.0), (0, 3.70, 8.93), .085, 14); [m.cyl('alu', (.085 * np.cos(q), 3.70 + .085 * np.sin(q), 8.93), (-.085 * np.cos(q), 3.70 - .085 * np.sin(q), 8.93), .003, 4) for q in np.linspace(0, np.pi, 7)[:-1]]      # 선풍기
    for x in (.75, -.85): m.rbox('seat', (x, 2.45, 7.44), (.5, .13, .48), .05); m.rbox('seat', (x, 2.80, 7.19), (.48, .6, .12), .05, rot=-8.); m.rbox('pad', (x, 2.18, 7.44), (.14, .46, .14), .03); [m.rbox('pad', (x + e * .28, 2.68, 7.42), (.05, .05, .34), .02) for e in (-1, 1)]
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
