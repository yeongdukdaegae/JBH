#!/usr/bin/env python3
"""5 단계 — 모델 만들기 (models/*.glb)   (python3 tools/5_models.py · 필요: numpy pillow)
  좌표: 앞 = +Z · 위 = +Y · 선로와 차량의 y = 0 은 레일 위 · 집과 식물의 y = 0 은 땅"""
import os, sys, io, numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glb import Mesh
P = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
def img(n, w=None):
    im = Image.open(os.path.join(P, 'images', n)).convert('RGB')
    if w: im = im.resize((w, w * im.height // im.width), Image.LANCZOS)
    b = io.BytesIO(); im.save(b, 'JPEG', quality=84); return b.getvalue()
def save(m, n): t = m.save(os.path.join(P, 'models', n + '.glb')); print(f'{n:10s} 삼각형 {t:6d}  {os.path.getsize(os.path.join(P, "models", n + ".glb")) / 1e3:7.0f} KB')
def strip(m, mat, prof, z0, z1, uz=1., uu=1., flip=False):      # 옆모양 (x, y) 을 z 로 뽑음 — 점 차례의 왼쪽이 밖
    s = 0
    for (ax, ay), (bx, by) in zip(prof, prof[1:]):
        l = np.hypot(bx - ax, by - ay); q = [(ax, ay, z0), (ax, ay, z1), (bx, by, z1), (bx, by, z0)]; uv = [(s * uu, z0 * uz), (s * uu, z1 * uz), ((s + l) * uu, z1 * uz), ((s + l) * uu, z0 * uz)]; s += l
        if flip: q, uv = q[::-1], uv[::-1]
        m.quad(mat, *q, uv=uv)

# ── 선로 5 m (궤간 1435 · 50 kg 레일 · PC 침목 0.625 m 간격) ──
G = .7525
def rails(m, L):
    for s in (-1, 1):
        x = s * G; m.box('head', (x, -.0225, 0), (.066, .045, L), 'bfk'); m.box('rust', (x, -.085, 0), (.02, .08, L), 'tbfk'); m.box('rust', (x, -.138, 0), (.13, .026, L), 'bfk')
def rmat(m): m.mat_('head', '#b9bdc0', .9, .28); m.mat_('rust', '#5b4030', .1, .85)
def track(L, name, tie=True):
    m = Mesh(); m.mat_('ballast', '#d8d0c6', 0, .95, img('ballast.jpg', 512)); rmat(m); m.mat_('tie', '#a29c90', 0, .9)
    e = L / 2 + .04; strip(m, 'ballast', [(2.75, -.97), (1.75, -.27), (-1.75, -.27), (-2.75, -.97)], -e, e, 1 / 4., 1 / 4., True); rails(m, 2 * e)
    for i in range(round(L / .625)):
        z = -L / 2 + .3125 + i * .625
        if tie: m.box('tie', (0, -.215, z), (2.4, .13, .25), 'b'); [m.box('rust', (s * G, -.145, z), (.30, .022, .13), 'b') for s in (-1, 1)]
        else: m.box('tie', (0, -.215, z), (2.4, .13, .25), 'blr')
    save(m, name)
track(5, 'track'); track(10, 'siding', False)
# 다리 위 선로 (나무 침목 · 자갈 없음) + 강판형 10 m
m = Mesh(); rmat(m); m.mat_('wood', '#4c4036', 0, .95); m.mat_('girder', '#6d7a72', .4, .6); m.mat_('dark', '#4f5a55', .4, .7); m.mat_('walk', '#7c807e', .5, .6); rails(m, 10.06)
for i in range(20): m.box('wood', (0, -.25, -4.75 + i * .5), (2.5, .2, .24), '')
for s in (-1, 1):
    m.box('girder', (s * .95, -1.1, 0), (.03, 1.45, 10.02), 'tbfk'); m.box('girder', (s * .95, -.37, 0), (.36, .04, 10.02)); m.box('girder', (s * .95, -1.83, 0), (.36, .04, 10.02))
    for i in range(8): m.box('dark', (s * .95, -1.1, -4.4 + i * 1.257), (.26, 1.4, .025), 'tb')
    m.box('dark', (s * .74, -.055, 0), (.1, .1, 10.02), 'b')
m.box('walk', (2.0, -.32, 0), (.8, .05, 10.02))                     # 점검 통로 · 난간
for i in range(5): m.cyl('walk', (2.38, -.32, -4 + i * 2), (2.38, .78, -4 + i * 2), .022, 5, cap=False)
for y in (.3, .78): m.cyl('walk', (2.38, y, -5), (2.38, y, 5), .02, 5, cap=False)
for i in range(4): m.box('dark', (0, -1.1, -4.4 + i * 2.93), (1.9, .1, .08))
save(m, 'bridge')
m = Mesh(); m.mat_('conc', '#a09b90', 0, .92, img('concrete.jpg', 256)); n = 20; a = np.linspace(0, 2 * np.pi, n + 1)     # 다릿기둥: 높이 1 → 크기 y 로 늘림
q = np.stack([np.sign(np.cos(a)) * np.abs(np.cos(a)) ** .5 * 1.9, np.zeros(n + 1), np.sin(a) * .85], 1)
for i in range(n): A, B = q[i], q[i + 1]; k = np.array([1.18, 1, 1.18]); m.quad('conc', B * k + [0, -1, 0], A * k + [0, -1, 0], A, B, uv=((i / 5, 3), ((i + 1) / 5, 3), ((i + 1) / 5, 0), (i / 5, 0)))
m.box('conc', (0, .0, 0), (4.4, .04, 1.9)); save(m, 'pier')
# ── 굴: 말굽 단면 (폭 5 m · 레일 위 6.1 m) 10 m · 갱문 · 앞 굴 (개착) ──
def arch(r=2.55, h=3.55, k=14, base=-1.0): t = np.linspace(0, np.pi, k + 1); return [(r, base)] + [(r * np.cos(x), h + r * np.sin(x)) for x in t] + [(-r, base)]
m = Mesh(); m.mat_('soot', '#ffffff', 0, .95, img('soot.jpg'), double=True); strip(m, 'soot', arch(), -5.15, 5.15, 1 / 5., 1 / 5., False)
for z in (-5.1, 0): strip(m, 'soot', [(x * .985, y - .04 * (y > 3)) for x, y in arch()], z, z + .12, 1, .2)
save(m, 'tunnel')
m = Mesh(); m.mat_('conc', '#a7a297', 0, .93, img('concrete.jpg', 512)); m.mat_('cap', '#8d897f', 0, .92); W, HH = 6.6, 8.3; A = arch(); top = [(W, -1.4)] + [(W, HH) if x > .9 else (x * W, HH) for x in np.cos(np.linspace(0, np.pi, 15))]; top = [(W, -1.4)]
for x, y in A[1:-1]:
    t = np.arctan2(y - 3.55, x); c, s = np.cos(t), np.sin(t); k = min(W / max(abs(c), 1e-6), (HH - 3.55) / max(s, 1e-6)); top.append((c * k, 3.55 + s * k))
top.append((-W, -1.4)); fz = -.35
f = lambda p: (p[0], p[1], fz)
for (a0, a1), (b0, b1) in zip(zip(A, A[1:]), zip(top, top[1:])): m.quad('conc', *[f(q) for q in (a0, a1, b1, b0)], uv=[(q[0] / 4, -q[1] / 4) for q in (a0, a1, b1, b0)])
for s in (1, -1): q = [(s * W, HH, fz), (s * W, -1.4, fz), (s * W, -1.4, .6), (s * W, HH, .6)]; m.quad('conc', *(q if s < 0 else q[::-1]))
for x0, x1 in ((-W, -W * .3), (W * .3, W)): m.tri('conc', [(x0 if x0 < 0 else x1, HH, fz)] * 3)
m.box('cap', (0, HH + .2, 0), (2 * W + .5, .4, 1.1)); strip(m, 'cap', [(x * 1.13, 3.55 + (y - 3.55) * 1.13 if y > 3.55 else y) for x, y in A], fz - .14, .5, 1, 1, True)
B2 = [(x * 1.13, 3.55 + (y - 3.55) * 1.13 if y > 3.55 else y) for x, y in A]
for (a0, a1), (b0, b1) in zip(zip(A, A[1:]), zip(B2, B2[1:])): m.quad('cap', *[(q[0], q[1], fz - .14) for q in (a0, a1, b1, b0)])
strip(m, 'cap', A, fz - .14, .8, 1, 1)
for s in (-1, 1):                                                    # 날개벽: 앞으로 벌어지며 낮아짐
    p = [(s * W, -1.4, fz), (s * (W + 2.6), -1.4, -7), (s * (W + 2.6), .4, -7), (s * W, HH - .6, fz)]; q = [(x + s * .5, y, z) for x, y, z in p]
    m.quad('conc', *(p if s > 0 else p[::-1])); m.quad('conc', *(q[::-1] if s > 0 else q)); m.quad('cap', *((p[3], p[2], q[2], q[3]) if s > 0 else (q[3], q[2], p[2], p[3]))); m.quad('conc', *((p[2], p[1], q[1], q[2]) if s > 0 else (q[2], q[1], p[1], p[2])))
save(m, 'portal')
m = Mesh(); m.mat_('conc', '#9a958a', 0, .95, img('concrete.jpg', 256)); strip(m, 'conc', [(3.3, -1.4), (3.3, 4.6), (2.2, 6.7), (-2.2, 6.7), (-3.3, 4.6), (-3.3, -1.4)], -5.1, 5.1, .25, .25, True); save(m, 'cover')
m = Mesh(); m.mat_('black', '#050505', 0, 1, double=True); A = arch(2.54); c = (0, 2.5, 0); m.tri('black', np.array([[c, (a[0], a[1], 0), (b[0], b[1], 0)] for a, b in zip(A, A[1:] + A[:1])]).reshape(-1, 3)); save(m, 'plug')
m = Mesh(); m.mat_('white', '#e9eef0', 0, 1, double=True); m.tri('white', np.array([[(0, 0, .06), (a[0], a[1] - 2.5, .06), (b[0], b[1] - 2.5, .06)] for a, b in zip(A, A[1:] + A[:1])]).reshape(-1, 3)); save(m, 'exit')   # 굴속에서 본 바깥 빛
m = Mesh(); m.mat_('rail', '#6b5a4c', .6, .6); m.mat_('red', '#a83226', 0, .6); m.mat_('white', '#d8d5cc', 0, .7)      # 차막이: 레일을 구부려 세운 틀 + 가로대
for x in (-.75, .75): m.cyl('rail', (x, 0, -1.8), (x, 1.15, 0), .06, 6); m.cyl('rail', (x, -.2, 0), (x, 1.15, 0), .06, 6)
for k in range(6): m.box('red' if k % 2 else 'white', (-1.1 + k * .44, 1.1, .08), (.44, .3, .14))
save(m, 'stop')
# ── 전차선: 기둥 (콘크리트 전주 + 가동 브래킷) · 40 m 경간 (전차선 + 조가선 + 드로퍼) ──
m = Mesh(); m.mat_('mast', '#99958b', 0, .85); m.mat_('steel', '#7e8586', .6, .5); m.mat_('ins', '#6d3b2a', 0, .35); X = 3.15
m.cyl('mast', (X, -1.6, 0), (X, 8.2, 0), .17, 10, .115)
for y in (5.05, 6.55): m.cyl('ins', (X - .15, y, 0), (X - .62, y + .02, 0), .06, 7)
m.cyl('steel', (X - .6, 6.57, 0), (-.05, 6.62, 0), .028, 6); m.cyl('steel', (X - .6, 5.07, 0), (.25, 6.6, 0), .028, 6); m.cyl('steel', (1.6, 5.85, 0), (-.25, 5.45, 0), .02, 5); m.cyl('steel', (-.02, 5.42, 0), (.75, 5.62, 0), .015, 5)
m.box('steel', (X, 7.6, 0), (.9, .08, .08)); [m.cyl('ins', (X + s * .4, 7.64, 0), (X + s * .4, 7.95, 0), .05, 6) for s in (-1, 1)]; save(m, 'pole')
m = Mesh(); m.mat_('wire', '#4a3c33', .6, .5)
def wire(p, r): [m.cyl('wire', a, b, r, 4, cap=False) for a, b in zip(p, p[1:])]
Y = lambda z: 5.55 + 1.05 * (z / 20) ** 2; T = np.linspace(-20, 20, 9)
wire([(0, 5.4, -20), (0, 5.4, 20)], .011); wire([(0, Y(z), z) for z in T], .009); [wire([(0, 5.4, z), (0, Y(z), z)], .005) for z in np.linspace(-16, 16, 7)]
for s in (-1, 1): wire([(3.15 + s * .4, 7.95 - .5 * (1 - (z / 20) ** 2), z) for z in T], .010)
save(m, 'wire')
# ── 집: 크기 1 의 상자 → [가로, 높이, 깊이] 로 늘림 ──
def house(name, wall, roof, eave, over=.06, flat=False, tex='wall.jpg', rep=(1, 1)):
    m = Mesh(); m.mat_('wall', wall, 0, .92, img(tex)); m.mat_('side', wall, 0, .92); m.mat_('roof', roof, 0, .8, None if flat else img('roof.jpg')); h = eave; U = ((0, rep[1]), (rep[0], rep[1]), (rep[0], 0), (0, 0))
    m.quad('wall', (-.5, 0, .5), (.5, 0, .5), (.5, h, .5), (-.5, h, .5), uv=U); m.quad('wall', (.5, 0, -.5), (-.5, 0, -.5), (-.5, h, -.5), (.5, h, -.5), uv=U)
    for s in (-1, 1): q = [(s * .5, 0, .5 * s), (s * .5, 0, -.5 * s), (s * .5, h, -.5 * s), (s * .5, h, .5 * s)]; m.quad('side', *q)
    if flat:
        m.box('side', (0, h + .02, 0), (1.05, .05, 1.05)); m.quad('roof', (-.5, h + .046, .5), (.5, h + .046, .5), (.5, h + .046, -.5), (-.5, h + .046, -.5)); m.box('side', (.24, h + .14, -.2), (.28, .19, .32)); m.cyl('tank', (-.3, h + .05, -.2), (-.3, h + .2, -.2), .07, 10) if m.mat_('tank', '#5b7f93', 0, .5) else 0
    else:
        for s in (-1, 1): m.tri('side', [(s * .5, h, .5 * s), (s * .5, h, -.5 * s), (s * .5, 1, 0)])
        a, z = .5 + over, .5 + over * 1.6; y = h - (1 - h) * (z - .5) / .5
        for s in (-1, 1): q = [(-a * s, y, z * s), (a * s, y, z * s), (a * s, 1.02, 0), (-a * s, 1.02, 0)]; m.quad('roof', *q, uv=((0, 1.5), (3, 1.5), (3, 0), (0, 0))); m.quad('side', *[(x, yy - .03, zz) for x, yy, zz in q[::-1]])
    save(m, name)
house('h1', '#cfc7b6', '#5f7d92', .66); house('h2', '#c4b7a2', '#9a5f47', .64); house('h3', '#b98f76', '#6c8a72', .84, flat=True, rep=(2, 2)); house('h4', '#a9b1b0', '#7f93a0', .8, .02, tex='roof.jpg', rep=(4, 1)); house('h5', '#d6d2c8', '#8b8f8c', .95, flat=True, rep=(6, 9))
# ── 역: 승강장 10 m (레일 위 0.5 m) · 역사 · 역명판 ──
m = Mesh(); m.mat_('conc', '#b3ada2', 0, .92, img('concrete.jpg', 256)); m.mat_('edge', '#c9c4b8', 0, .85); m.mat_('yel', '#b99a3e', 0, .8)
m.box('conc', (0, -.35, 0), (4.4, 1.7, 10.05), 'b'); m.box('edge', (-2.05, .505, 0), (.5, .03, 10.05), 'b'); m.box('yel', (-1.45, .505, 0), (.3, .03, 10.05), 'b'); save(m, 'platform')
m = Mesh(); m.mat_('brick', '#8a5b45', 0, .9); m.mat_('wall', '#cdc6b5', 0, .9); m.mat_('roof', '#4f6272', 0, .75, img('roof.jpg')); m.mat_('glass', '#39464c', .1, .15); m.mat_('frame', '#e0ddd3', 0, .6); m.mat_('sign', '#24508a', 0, .5)
m.box('wall', (0, 2.0, 0), (18, 4, 8), 'b'); m.box('brick', (0, .55, 0), (18.1, 1.1, 8.1), 'b'); m.box('wall', (0, 2.6, 0), (6, 5.2, 9), 'b')
for s in (-1, 1):
    q = [(-9.7 * s, 3.8, 4.9 * s), (9.7 * s, 3.8, 4.9 * s), (9.7 * s, 6.3, 0), (-9.7 * s, 6.3, 0)]; m.quad('roof', *q, uv=((0, 2), (8, 2), (8, 0), (0, 0))); m.tri('wall', [(s * 9, 4, 4 * s), (s * 9, 4, -4 * s), (s * 9, 6.1, 0)])
    q = [(3.6 * s, 5.0, -5.4 * s), (3.6 * s, 5.0, 5.4 * s), (0, 7.3, 5.4 * s), (0, 7.3, -5.4 * s)]; m.quad('roof', *q, uv=((0, 2), (4, 2), (4, 0), (0, 0))); m.tri('wall', [(-3 * s, 5.2, 4.5 * s), (3 * s, 5.2, 4.5 * s), (0, 7.2, 4.5 * s)])
    m.box('glass', (0, 1.6, 4.52 * s), (3.2, 2.7, .06)); m.box('sign', (0, 4.2, 4.56 * s), (4.6, .9, .12))
    for x in (-7.4, -4.8, 4.8, 7.4): m.box('frame', (x, 2.2, 4.03 * s), (1.7, 1.5, .08)); m.box('glass', (x, 2.2, 4.06 * s), (1.5, 1.3, .08))
save(m, 'station')
m = Mesh(); m.mat_('w', '#e6e4dc', 0, .5); m.mat_('b', '#1f4b8f', 0, .5); m.mat_('p', '#8b9092', .6, .5); m.box('w', (0, 2.0, 0), (2.6, 1.0, .08)); m.box('b', (0, 1.62, 0), (2.62, .22, .1)); [m.cyl('p', (x, 0, 0), (x, 2.5, 0), .045, 8) for x in (-1.36, 1.36)]; save(m, 'board')

# ── 식물 (내장에 없는 것만): 억새 · 단풍나무 ──
def reed(name, seed):                                                # 억새: 잎 9 + 꽃대 7 · 삼각형 60 개 아래 · 높이 약 1.7 m
    r = np.random.default_rng(seed); m = Mesh(); m.mat_('leaf', '#7f7c4c', 0, .6, double=True); m.mat_('plume', '#c4b79f', 0, .75, double=True)
    for i in range(9):
        a, l, o = r.uniform(0, 6.28), r.uniform(.8, 1.25), r.uniform(.25, .7); d = np.array([np.cos(a), 0, np.sin(a)]); s = np.array([-d[2], 0, d[0]]) * .016; b = d * r.uniform(0, .16); k = b + d * o * .3 + [0, l * .72, 0]; t = b + d * o + [0, l * .78, 0]; m.tri('leaf', [b - s, b + s, k + s, b - s, k + s, k - s, k - s, k + s, t], np.tile(d * .5 + [0, .8, 0], (9, 1)))
    for i in range(7):
        a, l, o = r.uniform(0, 6.28), r.uniform(1.35, 1.8), r.uniform(.05, .3); d = np.array([np.cos(a), 0, np.sin(a)]); s = np.array([-d[2], 0, d[0]]); b = d * r.uniform(0, .12); k = b + d * o * .6 + [0, l - .32, 0]; t = b + d * (o + .16) + [0, l, 0]; mid = (k + t) / 2 + d * .02; n = np.tile(d * .4 + [0, .9, 0], (6, 1))
        m.tri('leaf', [b - s * .006, b + s * .006, k], n[:3]); m.tri('plume', [k, mid - s * .045, t, k, t, mid + s * .045], n)
    save(m, name)
reed('reed', 5)
def maple(name, seed, H, cols):                                       # 단풍나무 (당단풍): 낮고 넓은 수관 · 삼각형 3000 개 아래
    r = np.random.default_rng(seed); m = Mesh(); m.mat_('bark', '#5d5145', 0, .9); [m.mat_('leaf%d' % i, c, 0, .6, double=True) for i, c in enumerate(cols)]; tips = []
    def grow(p, d, l, rad, dep):
        q = p + d * l; m.cyl('bark', p, q, rad, 6 if dep < 2 else 4, rad * .62, cap=False)
        if dep >= 2: tips.append(q); tips.append(p + d * l * .55)
        if dep == 3: return
        for k in range(4 if dep == 0 else 3):
            a = r.uniform(0, 6.28) if dep else k * 1.57 + r.uniform(-.4, .4); u = np.array([np.cos(a), r.uniform(.25, .75), np.sin(a)]); v = d * .55 + u * r.uniform(.6, .9); grow(p + d * l * r.uniform(.72, 1), v / np.linalg.norm(v), l * r.uniform(.6, .82), rad * .58, dep + 1)
    grow(np.array([0, -.15, 0.]), np.array([.05, 1, .03]), H * .34, H * .022, 0); T = np.array(tips); c = T.mean(0) - [0, H * .1, 0]
    for t in T:
        for k in range(max(1, 2350 // len(T) // 2)):
            p = t + r.normal(0, H * .055, 3); n = p - c; n /= np.linalg.norm(n); a = r.normal(size=3); a /= np.linalg.norm(a); b = np.cross(a, n + r.normal(0, .5, 3)); b /= np.linalg.norm(b); z = r.uniform(.10, .19); m.tri('leaf%d' % r.integers(len(cols)), [p - a * z, p + b * z * .7, p + a * z, p - a * z, p + a * z, p - b * z * .7], np.tile(n, (6, 1)))
    save(m, name)
maple('maple', 8, 6.5, ['#8a4a34', '#9a6238', '#7d6a3c', '#6f3b2e'])
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cars.py'), encoding='utf-8').read())
