#!/usr/bin/env python3
"""5 단계 — 모델 만들기 (models/*.glb)   (python3 tools/5_models.py · 필요: numpy pillow)
  좌표: 앞 = +Z · 위 = +Y · 선로와 차량의 y = 0 은 레일 위 · 집과 식물의 y = 0 은 땅"""
import os, sys, io, numpy as np
from scipy import ndimage as nd
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glb import Mesh
P = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
def img(n, w=None):
    im = Image.open(os.path.join(P, 'images', n)).convert('RGB')
    if w: im = im.resize((w, w * im.height // im.width), Image.LANCZOS)
    b = io.BytesIO(); im.save(b, 'JPEG', quality=84); return b.getvalue()
def pbr(n):                                                # 4b 단계의 재질 그림 (없으면 None)
    f = os.path.join(P, 'images', 'pbr', n + '.jpg'); return f if os.path.exists(f) else None
def pm(m, name, color, metal, rough, tx, scale, ns=1., **k): return m.mat_(name, color, metal, rough, pbr(tx), nrm=pbr(tx + '_n'), rtex=pbr(tx + '_r') if metal == 0 else None, scale=scale, ns=ns, **k)      # 재질 그림을 입힌 재질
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
def rmat(m): m.mat_('head', '#b4b8ba', .95, .24); pm(m, 'rust', '#6b4a38', .1, .85, 'rust', .6)
BED = [(3.2, -.97), (2.6, -.68), (2.12, -.42), (1.74, -.3), (1.3, -.27), (-1.3, -.27), (-1.74, -.3), (-2.12, -.42), (-2.6, -.68), (-3.2, -.97)]      # 자갈 어깨는 둥글게 굴리고 발끝을 흘려 땅에 이어지게
def bed(m, L, e, n=8):                                       # 자갈 노반: 어깨와 발끝이 0.6 m 마다 조금씩 들쭉날쭉 (L 마다 되풀이되어 이웃 조각과 이어짐) · 둥근 법선
    r = np.random.default_rng(77); B = np.array(BED); k = len(B); w = np.array([1., .8, .55, .2, 0, 0, .2, .55, .8, 1.]); dx = r.uniform(-.09, .09, (n, 2)); dy = r.uniform(-.025, .025, (n, k)) * np.minimum(w * 2, 1) * (w < 1); zs = np.r_[-e, -L / 2 + np.arange(1, n) * L / n, e]; g = np.zeros((n + 1, k, 3)); s = np.r_[0, np.cumsum(np.hypot(*np.diff(B, axis=0).T))]
    for a in range(n + 1): q = a % n; g[a, :, 0] = B[:, 0] + np.sign(B[:, 0]) * w * np.where(B[:, 0] > 0, dx[q, 0], dx[q, 1]); g[a, :, 1] = B[:, 1] + dy[q]; g[a, :, 2] = zs[a]
    tx, tz = np.gradient(g, axis=1), np.gradient(g, axis=0); N = np.cross(tx, tz); N *= np.sign(N[..., 1:2]); N /= np.linalg.norm(N, axis=2, keepdims=True); U = np.dstack([np.repeat(s[None] / 3.5, n + 1, 0), np.repeat(zs[:, None] / 3.5, k, 1)])
    for a in range(n):
        for b in range(k - 1): i = [(a, b), (a, b + 1), (a + 1, b + 1), (a, b), (a + 1, b + 1), (a + 1, b)]; m.tri('ballast', np.array([g[j] for j in i]), np.array([N[j] for j in i]), np.array([U[j] for j in i]))
def track(L, name, tie=True):
    m = Mesh(); m.mat_('ballast', '#cfc6ba', 0, .95, pbr('ballast'), nrm=pbr('ballast_n')); rmat(m); pm(m, 'tie', '#b3ada1', 0, .9, 'conc', 1.3); pm(m, 'stone', '#8f8a82', 0, .92, 'conc', .5); m.mat_('pad', '#26272a', 0, .8); rg = np.random.default_rng(5)
    e = L / 2 + .12;      # 이웃 조각과 24 cm 겹쳐 굽은 곳에서도 틈이 없음
    bed(m, L, e); rails(m, 2 * e)
    for i in range(round(L / .625)):
        z = -L / 2 + .3125 + i * .625
        if tie:                                           # 침목: 위가 좁고 가운데가 낮은 PC 침목 · 패드 · 팬드롤 클립 넷
            sec = lambda x, y, w: [(x, -.28, -.135), (x, y, -w), (x, y, w), (x, -.28, .135)]; xs = [(-1.2, -.165, .095), (-1.17, -.148, .105), (-.5, -.148, .105), (-.36, -.175, .095), (.36, -.175, .095), (.5, -.148, .105), (1.17, -.148, .105), (1.2, -.165, .095)]
            for (x0, y0, w0), (x1, y1, w1) in zip(xs, xs[1:]):
                a, b = [[np.add(q, (0, 0, z)) for q in sec(*v)] for v in ((x0, y0, w0), (x1, y1, w1))]; [m.quad('tie', a[k], a[k + 1], b[k + 1], b[k]) for k in range(3)]
            for x, d in ((-1.2, 1), (1.2, -1)): q = [np.add(v, (0, 0, z)) for v in sec(x, -.165, .095)]; m.quad('tie', *(q[::-1] if d > 0 else q))
            for s in (-1, 1):
                m.box('pad', (s * G, -.147, z), (.16, .012, .17), 'b')
                for d in (-1, 1): X = s * G + d * .105; m.box('rust', (X + d * .01, -.128, z), (.05, .04, .09), 'b'); m.cyl('rust', (X - d * .045, -.118, z - .05), (X + d * .03, -.098, z - .05), .009, 5, cap=False); m.cyl('rust', (X + d * .03, -.098, z - .05), (X + d * .03, -.098, z + .05), .009, 5, cap=False); m.cyl('rust', (X - d * .045, -.118, z + .05), (X + d * .03, -.098, z + .05), .009, 5, cap=False)
        else: m.box('tie', (0, -.215, z), (2.4, .13, .25), 'blr')
    for _ in range(int(L * 34)):                          # 튀어나온 자갈돌 — 가장자리가 그림처럼 납작하지 않게
        x = rg.uniform(-2.3, 2.3); z = rg.uniform(-L / 2, L / 2); d = abs((z + L / 2) % .625 - .3125)
        if min(abs(x - G), abs(x + G)) < .12 or abs(x) < 1.28 and d < .19: continue
        y = -.27 - max(0, abs(x) - 1.75) * .7; r = rg.uniform(.022, .042); v = rg.normal(size=(6, 3)) * .22 + [(1, 0, 0), (0, 1, 0), (0, 0, 1), (-1, 0, 0), (0, -1, 0), (0, 0, -1)]; v = v * r * [1, .75, 1] + (x, y + r * .25, z)
        m.tri('stone', np.array([v[list(t)] for t in ((0, 1, 5), (5, 1, 3), (3, 1, 2), (2, 1, 0))]).reshape(-1, 3))
    save(m, name)
track(5, 'track')
def far_(name, bridge):                                   # 100 m 밖에서 쓰는 10 m 조각: 고정쇠 · 자갈돌 · 난간처럼 한 점도 안 되는 것은 뺌
    m = Mesh(); m.mat_('head', '#b4b8ba', .95, .24); m.mat_('rust', '#5b4236', .1, .85); rails(m, 10.24)
    if bridge:
        m.mat_('wood', '#4c4036', 0, .95); m.mat_('girder', '#6d7a72', .4, .6); m.mat_('walk', '#7c807e', .5, .6)
        for i in range(20): m.box('wood', (0, -.25, -4.75 + i * .5), (2.5, .2, .24), 'b')
        for s in (-1, 1): m.box('girder', (s * .95, -1.1, 0), (.12, 1.5, 10.02), 'fk')
        m.box('walk', (2.0, -.32, 0), (.8, .05, 10.02), 'fk')
    else:
        m.mat_('ballast', '#cfc6ba', 0, .95, pbr('ballast'), nrm=pbr('ballast_n')); m.mat_('tie', '#a29c90', 0, .9); q = [BED[k] for k in (0, 2, 3, 6, 7, 9)]
        for (x0, y0), (x1, y1) in zip(q, q[1:]): w = np.hypot(x1 - x0, y1 - y0) / 3.5; m.quad('ballast', (x0, y0, 5.12), (x0, y0, -5.12), (x1, y1, -5.12), (x1, y1, 5.12), uv=((0, 0), (0, 10.24 / 3.5), (w, 10.24 / 3.5), (w, 0)))
        for i in range(16): m.box('tie', (0, -.215, -5 + .3125 + i * .625), (2.4, .13, .25), 'blr')
    save(m, name)
far_('trackf', False); far_('bridgef', True)
m = Mesh(); pm(m, 'tie', '#a29c90', 0, .9, 'conc', 1.3)                          # 측선 침목 10 m (자갈 · 레일은 7 단계의 이어진 띠)
for i in range(16): m.box('tie', (0, -.215, -5 + .3125 + i * .625), (2.4, .13, .25), 'b')
save(m, 'siding')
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
m = Mesh(); rmat(m); m.mat_('girder', '#6d7a72', .4, .6); m.mat_('dark', '#4f5a55', .4, .7)      # 측선 밑 다리 상판 (자갈 띠 · 레일은 7_yards 가 이음)
m.box('girder', (0, -.78, 0), (3.6, .12, 10.06), '')
for s in (-1, 1): m.box('girder', (s * .95, -1.42, 0), (.05, 1.16, 10.04), 'tbfk'); m.box('girder', (s * .95, -1.98, 0), (.36, .04, 10.04)); [m.box('dark', (s * .95, -1.4, -4.4 + i * 1.257), (.26, 1.1, .025), 'tb') for i in range(8)]
save(m, 'deck')
m = Mesh(); m.mat_('conc', '#a09b90', 0, .92, img('concrete.jpg', 256)); n = 20; a = np.linspace(0, 2 * np.pi, n + 1)     # 다릿기둥: 높이 1 → 크기 y 로 늘림
q = np.stack([np.sign(np.cos(a)) * np.abs(np.cos(a)) ** .5 * 1.9, np.zeros(n + 1), np.sin(a) * .85], 1)
for i in range(n): A, B = q[i], q[i + 1]; k = np.array([1.18, 1, 1.18]); m.quad('conc', B * k + [0, -1, 0], A * k + [0, -1, 0], A, B, uv=((i / 5, 3), ((i + 1) / 5, 3), ((i + 1) / 5, 0), (i / 5, 0)))
m.box('conc', (0, .0, 0), (4.4, .04, 1.9)); save(m, 'pier')
m = Mesh(); m.mat_('conc', '#a09b90', 0, .92, img('concrete.jpg', 256)); m.box('conc', (0, -5.4, -.55), (5.4, 7.1, 2.0)); m.box('conc', (0, -1.1, -.9), (5.4, 1.54, 1.3)); save(m, 'abut')      # 교대: 받침 자리와 흙막이 벽 (원점 = 다리 끝의 레일 높이 · 다리는 +z)
# ── 굴: 말굽 단면 (폭 5 m · 레일 위 6.1 m) 10 m · 갱문 · 앞 굴 (개착) ──
def arch(r=2.55, h=3.55, k=14, base=-1.0): t = np.linspace(0, np.pi, k + 1); return [(r, base)] + [(r * np.cos(x), h + r * np.sin(x)) for x in t] + [(-r, base)]
m = Mesh(); m.mat_('soot', '#ffffff', 0, .95, img('soot.jpg'), double=True); strip(m, 'soot', arch(), -5.15, 5.15, 1 / 5., 1 / 5., False)
for z in (-5.1, 0): strip(m, 'soot', [(x * .985, y - .04 * (y > 3)) for x, y in arch()], z, z + .12, 1, .2)
m.mat_('shell', '#1c1b1a', 0, 1, double=True); X_ = 3.15; [m.quad('shell', (a[0], a[1], -5.2), (b[0], b[1], -5.2), (b[0], b[1], 5.2), (a[0], a[1], 5.2)) for a, b in (((X_, -1), (X_, 6.55)), ((X_, 6.55), (-X_, 6.55)), ((-X_, 6.55), (-X_, -1)))]      # 겉껍데기: 땅을 숨겨도 햇살이 굴 벽에 새지 않게 그림자만 드리움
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
def out(mt, q, n, uv=True):                               # n 쪽을 보는 네모 (감는 방향을 스스로 맞춤 → 뒤집혀 사라지는 면이 없음)
    q = [np.array(v, float) for v in q]; q = q if np.cross(q[1] - q[0], q[2] - q[0]) @ np.array(n, float) > 0 else q[::-1]; m.quad(mt, *q, uv=[(v[2] / 4, -v[1] / 4) for v in q])
for s in (-1, 1):                                                    # 날개벽: 갱문 모서리에 붙어 앞으로 벌어지며 낮아짐 · 땅속 3 m 까지
    p = [(s * (W - .02), -3, fz + .3), (s * (W + 2.6), -3, -7), (s * (W + 2.6), .4, -7), (s * (W - .02), HH - .6, fz + .3)]; q = [(x + s * .5, y, z) for x, y, z in p]
    out('conc', p, (-s, 0, -.4)); out('conc', q, (s, 0, .4)); out('cap', (p[3], p[2], q[2], q[3]), (0, 1, 0)); out('conc', (p[2], p[1], q[1], q[2]), (0, 0, -1))
save(m, 'portal')
m = Mesh(); m.mat_('conc', '#9a958a', 0, .95, img('concrete.jpg', 256)); strip(m, 'conc', [(3.3, -1.4), (3.3, 4.6), (2.2, 6.7), (-2.2, 6.7), (-3.3, 4.6), (-3.3, -1.4)], -5.1, 5.1, .25, .25, True); save(m, 'cover')
m = Mesh(); m.mat_('black', '#050505', 0, 1, double=True); A = arch(2.54); c = (0, 2.5, 0); m.tri('black', np.array([[c, (a[0], a[1], 0), (b[0], b[1], 0)] for a, b in zip(A, A[1:] + A[:1])]).reshape(-1, 3)); save(m, 'plug')
m = Mesh(); m.mat_('white', '#e9eef0', 0, 1, double=True); m.tri('white', np.array([[(0, 0, .06), (a[0], a[1] - 2.5, .06), (b[0], b[1] - 2.5, .06)] for a, b in zip(A, A[1:] + A[:1])]).reshape(-1, 3)); save(m, 'exit')   # 굴속에서 본 바깥 빛
m = Mesh(); m.mat_('rail', '#6b5a4c', .6, .6); m.mat_('red', '#a83226', 0, .6); m.mat_('white', '#d8d5cc', 0, .7)      # 차막이: 레일을 구부려 세운 틀 + 가로대
for x in (-.75, .75): m.cyl('rail', (x, 0, -1.8), (x, 1.15, 0), .06, 6); m.cyl('rail', (x, -.2, 0), (x, 1.15, 0), .06, 6)
for k in range(6): m.box('red' if k % 2 else 'white', (-1.1 + k * .44, 1.1, .08), (.44, .3, .14))
save(m, 'stop')
# ── 전차선: 기둥 (콘크리트 전주 + 가동 브래킷) · 40 m 경간 (전차선 + 조가선 + 드로퍼) ──
m = Mesh(); pm(m, 'mast', '#a8a499', 0, .85, 'conc', 2.); m.mat_('steel', '#7e8586', .6, .5); m.mat_('ins', '#6d3b2a', 0, .35); X = 3.15
m.cyl('mast', (X, -1.6, 0), (X, 8.2, 0), .17, 10, .115)
for y in (5.05, 6.55): m.cyl('ins', (X - .15, y, 0), (X - .62, y + .02, 0), .06, 7)
m.cyl('steel', (X - .6, 6.57, 0), (-.05, 6.62, 0), .028, 6); m.cyl('steel', (X - .6, 5.07, 0), (.25, 6.6, 0), .028, 6); m.cyl('steel', (1.6, 5.85, 0), (-.25, 5.45, 0), .02, 5); m.cyl('steel', (-.02, 5.42, 0), (.75, 5.62, 0), .015, 5)
m.box('steel', (X, 7.6, 0), (.9, .08, .08)); [m.cyl('ins', (X + s * .4, 7.64, 0), (X + s * .4, 7.95, 0), .05, 6) for s in (-1, 1)]; save(m, 'pole')
m = Mesh(); pm(m, 'mast', '#a8a499', 0, .85, 'conc', 2.); m.mat_('steel', '#7e8586', .6, .5); m.mat_('ins', '#6d3b2a', 0, .35); m.cyl('mast', (0, -1.6, 0), (0, 8.2, 0), .17, 10, .13); m.box('steel', (0, 7.75, 0), (.9, .08, .08)); [m.cyl('ins', (s * .4, 7.64, 0), (s * .4, 7.95, 0), .05, 6) for s in (-1, 1)]; save(m, 'leg')      # 문형 전주의 다리
m = Mesh(); m.mat_('steel', '#7e8586', .6, .5); [m.box('steel', (0, y, 0), (1, .1, .12)) for y in (7.0, 7.5)]; [m.cyl('steel', (-.5 + k / 12, 7.0 + .5 * (k % 2), 0), (-.5 + (k + 1) / 12, 7.5 - .5 * (k % 2), 0), .025, 4, cap=False) for k in range(12)]; save(m, 'beam')      # 폭 1 m → 문형 폭만큼 늘림
m = Mesh(); m.mat_('steel', '#7e8586', .6, .5); m.mat_('ins', '#6d3b2a', 0, .35); m.cyl('steel', (.9, 7.0, 0), (.9, 5.5, 0), .04, 6); m.cyl('ins', (.86, 6.6, 0), (.5, 6.6, 0), .05, 6); m.cyl('steel', (.5, 6.6, 0), (-.05, 6.6, 0), .025, 5); m.cyl('ins', (.86, 5.6, 0), (.5, 5.55, 0), .05, 6); m.cyl('steel', (.5, 5.55, 0), (-.2, 5.42, 0), .018, 5); save(m, 'arm')      # 들보에서 내린 팔
m = Mesh(); m.mat_('wire', '#4a3c33', .6, .5)
def wire(p, r): [m.cyl('wire', a, b, r, 4, cap=False) for a, b in zip(p, p[1:])]
Y = lambda z: 5.55 + 1.05 * (z / 20) ** 2; T = np.linspace(-20, 20, 9)
wire([(0, 5.4, -20), (0, 5.4, 20)], .011); wire([(0, Y(z), z) for z in T], .009); [wire([(0, 5.4, z), (0, Y(z), z)], .005) for z in np.linspace(-16, 16, 7)]
save(m, 'wire')
m = Mesh(); m.mat_('wire', '#4a3c33', .6, .5); [wire([(s * .4, 7.95 - .5 * (1 - (z / 20) ** 2), z) for z in T], .010) for s in (-1, 1)]; save(m, 'feed')      # 급전선: 전주 머리끼리 이음
# ── 집: 크기 1 의 상자 → [가로, 높이, 깊이] 로 늘림 ──
def house(name, wall, roof, eave, over=.06, flat=False, tex='wall.jpg', rep=(1, 1)):
    m = Mesh(); m.mat_('wall', wall, 0, .92, img(tex)); m.mat_('side', wall, 0, .92); m.mat_('roof', roof, 0, .8, None if flat else img('roof.jpg')); h = eave; U = ((0, rep[1] * 1.45), (rep[0], rep[1] * 1.45), (rep[0], 0), (0, 0)); b = -.45 * h      # 비탈에서 뜨지 않게 벽을 땅속까지
    m.quad('wall', (-.5, b, .5), (.5, b, .5), (.5, h, .5), (-.5, h, .5), uv=U); m.quad('wall', (.5, b, -.5), (-.5, b, -.5), (-.5, h, -.5), (.5, h, -.5), uv=U)
    for s in (-1, 1): q = [(s * .5, b, .5 * s), (s * .5, b, -.5 * s), (s * .5, h, -.5 * s), (s * .5, h, .5 * s)]; m.quad('side', *q)
    if flat:
        m.box('side', (0, h + .02, 0), (1.05, .05, 1.05)); m.quad('roof', (-.5, h + .046, .5), (.5, h + .046, .5), (.5, h + .046, -.5), (-.5, h + .046, -.5)); m.box('side', (.24, h + .14, -.2), (.28, .19, .32)); m.cyl('tank', (-.3, h + .05, -.2), (-.3, h + .2, -.2), .07, 10) if m.mat_('tank', '#5b7f93', 0, .5) else 0
    else:
        for s in (-1, 1): m.tri('side', [(s * .5, h, .5 * s), (s * .5, h, -.5 * s), (s * .5, 1, 0)])
        a, z = .5 + over, .5 + over * 1.6; y = h - (1 - h) * (z - .5) / .5
        for s in (-1, 1): q = [(-a * s, y, z * s), (a * s, y, z * s), (a * s, 1.02, 0), (-a * s, 1.02, 0)]; m.quad('roof', *q, uv=((0, 1.5), (3, 1.5), (3, 0), (0, 0))); m.quad('side', *[(x, yy - .03, zz) for x, yy, zz in q[::-1]])
    save(m, name)
house('h6', '#b7aa98', '#8b8f8c', .93, flat=True, rep=(3, 2)); house('h1', '#cfc7b6', '#5f7d92', .66); house('h2', '#c4b7a2', '#9a5f47', .64); house('h3', '#b98f76', '#6c8a72', .84, flat=True, rep=(2, 2)); house('h4', '#a9b1b0', '#7f93a0', .8, .02, tex='roof.jpg', rep=(4, 1)); house('h5', '#d6d2c8', '#8b8f8c', .95, flat=True, rep=(6, 9))
# ── 역: 승강장 10 m (레일 위 0.5 m) · 역사 · 역명판 ──
m = Mesh(); m.mat_('conc', '#b3ada2', 0, .92, img('concrete.jpg', 256)); m.mat_('edge', '#c9c4b8', 0, .85); m.mat_('yel', '#b99a3e', 0, .8)
m.box('conc', (0, -.35, 0), (4.4, 1.7, 10.35), 'b'); m.box('edge', (-2.05, .505, 0), (.5, .03, 10.35), 'b'); m.box('yel', (-1.45, .505, 0), (.3, .03, 10.35), 'b'); save(m, 'platform')
# 역사 (정면 = +z · 밑동은 땅속 1.5 m 까지) — 유형별 어림 모양 · 창과 문은 정면 · 뒷면에 같이
def smat(m, wall='#cdc6b5', roof='#4f6272', base='#8a5b45', flat=False):
    m.mat_('wall', wall, 0, .9); m.mat_('base', base, 0, .9); m.mat_('roof', roof, 0, .75, None if flat else img('roof.jpg')); m.mat_('glass', '#39464c', .1, .15); m.mat_('frame', '#dcd8cc', 0, .6); m.mat_('sign', '#24508a', 0, .5); m.mat_('dark', '#4a4038', 0, .85)
def gable(m, w, d, h, r, ov=.7, x0=0., z0=0., mt='wall', turn=False):      # 몸통 + 맞배지붕 (turn = 용마루가 z 쪽)
    m.box(mt, (x0, h / 2 - .75, z0), (w, h + 1.5, d), 'b'); W, D = (d, w) if turn else (w, d); T = (lambda x, y, z: (x0 + z, y, z0 - x)) if turn else (lambda x, y, z: (x0 + x, y, z0 + z)); a, e = W / 2 + ov, D / 2 + ov; y = h - (r - 0) * ov / (D / 2)
    for s in (-1, 1):
        q = [T(-a * s, y, e * s), T(a * s, y, e * s), T(a * s, h + r, 0), T(-a * s, h + r, 0)]; m.quad('roof', *q, uv=((0, 2), (W / 2.4, 2), (W / 2.4, 0), (0, 0))); m.quad('dark', *[(p[0], p[1] - .12, p[2]) for p in q[::-1]]); m.quad('dark', *[(p[0], p[1] - o, p[2]) for p, o in ((q[0], .12), (q[1], .12), (q[1], 0), (q[0], 0))]); m.tri(mt, [T(s * W / 2, h, D / 2 * s), T(s * W / 2, h, -D / 2 * s), T(s * W / 2, h + r, 0)])
def win(m, x, y, z, w, h, s=1): m.box('frame', (x, y, z), (w + .16, h + .16, .1)); m.box('glass', (x, y, z + .03 * s), (w, h, .1)); m.box('frame', (x, y, z + .05 * s), (.06, h, .1))
# 큰 역 (영주 · 동해 · 강릉): 2 층 유리 전면 + 처마 판
m = Mesh(); smat(m, '#c3c4c0', '#7c878d', '#8d8f8d', True); m.box('wall', (0, 4.2, 0), (42, 11.4, 14), 'b'); m.box('roof', (0, 10.2, .6), (44, .6, 17)); m.box('base', (0, -0.260, 0), (42.2, 2.720, 14.2), 'b'); m.box('wall', (0, 11.6, -1), (16, 2.6, 8), 'b'); m.box('roof', (0, 13.0, -1), (17, .3, 9))
for s in (-1, 1):
    for i in range(8): x = -14 + i * 4; m.box('glass', (x, 5.6, 7.02 * s), (3.7, 7.2, .1)); m.box('frame', (x + 2, 5.6, 7.05 * s), (.16, 7.4, .2))
    for y in (2.0, 4.4, 6.8, 9.2): m.box('frame', (0, y, 7.06 * s), (32.2, .1, .16))
    for x in (-18.6, 18.6): [win(m, x, y, 7.02 * s, 2.6, 1.6, s) for y in (2.6, 6.6)]
    m.box('roof', (0, 3.5, 9.0 * s), (20, .3, 4)); [m.cyl('frame', (x, -1, 10.4 * s), (x, 3.4, 10.4 * s), .14, 8) for x in (-9, -3, 3, 9)]; m.box('sign', (0, 9.75, 9.0 * s), (12, 1.3, .2)) if s > 0 else None
save(m, 'st_big')
# 옛 강릉역 (사진 기준): 민트색 단층 · 파란 띠를 두른 평지붕 · 지붕 위 반원 간판 · 오른쪽에 둥근 반투명 차양
m = Mesh(); smat(m, '#8fc4bd', '#a9aca8', '#7fb3ad', True); m.mat_('band', '#2f63a8', .05, .55); m.mat_('white', '#dfe3e0', 0, .6); m.mat_('navy', '#1d2f63', 0, .5); m.mat_('arch', '#5f8f7c', .1, .3); m.mat_('steel', '#8d9498', .3, .5); m.mat_('black', '#25282c', 0, .7)
m.box('wall', (0, 2.0, 0), (38, 5.0, 11), 'b'); m.box('base', (0, -.6, 0), (38.1, 1.4, 11.1), 'b'); m.box('white', (0, 4.75, 0), (38.7, .75, 11.7), 'b'); m.box('band', (0, 4.42, 0), (38.8, .2, 11.8), 'tb'); m.box('roof', (0, 5.02, 0), (37.9, .22, 10.9), 'b'); m.box('wall', (12, 5.7, -2), (6, 1.5, 4), 'b')
for s in (-1, 1):
    for x in (-16.6, -12.6, -8.6, -4.6): m.box('frame', (x, 2.15, 5.52 * s), (3.0, 1.9, .1)); [m.box('glass', (x + e, 2.15, 5.56 * s), (1.35, 1.7, .1)) for e in (-.72, .72)]
    m.box('frame', (7, 1.65, 5.52 * s), (22.4, 3.1, .1))
    for k in range(11): m.box('glass', (-3.1 + k * 2.02, 1.6, 5.57 * s), (1.8, 2.7, .1))
    n = 7; a = np.linspace(0, np.pi / 2, n + 1); pr = [(5.6 + 3.4 * np.sin(t), 2.75 + 1.25 * np.cos(t)) for t in a]                  # 둥근 차양 (4 분의 1 원)
    for (z0, y0), (z1, y1) in zip(pr, pr[1:]):
        q = [(-5, y0, z0 * s), (19, y0, z0 * s), (19, y1, z1 * s), (-5, y1, z1 * s)]; m.quad('arch', *(q[::-1] if s > 0 else q)); m.quad('arch', *(q if s > 0 else q[::-1]))
        for x in np.linspace(-5, 19, 13): m.box('steel', (x, (y0 + y1) / 2 + .02, (z0 + z1) / 2 * s), (.08, .1, np.hypot(z1 - z0, y1 - y0) + .04), '', (lambda f: np.stack([[1, 0, 0], np.cross(f, [1, 0, 0]), f], 1))(np.array([0, y1 - y0, (z1 - z0) * s]) / np.hypot(z1 - z0, y1 - y0)))
    for x in (-5, 1, 7, 13, 19): m.cyl('steel', (x, -.6, 8.9 * s), (x, 2.8, 8.9 * s), .07, 8)
def disc(mt, R_, z, d, y0, h0=0.):                                        # 반원 판 (앞뒤 · 테두리)
    a = np.linspace(0, np.pi, 25); q = [(-1.2 + R_ * np.cos(t), y0 + R_ * .86 * np.sin(t)) for t in a]; c = (-1.2, y0)
    for (x0, u0), (x1, u1) in zip(q, q[1:]): m.tri(mt, [(*c, z + d), (x0, u0, z + d), (x1, u1, z + d)]); m.tri(mt, [(*c, z - d), (x1, u1, z - d), (x0, u0, z - d)]); m.quad(mt, (x0, u0, z + d), (x0, u0, z - d), (x1, u1, z - d), (x1, u1, z + d))
disc('white', 3.7, 3.6, .28, 7.1); disc('navy', 3.25, 3.6, .33, 7.1); m.box('white', (-1.2, 9.35, 3.6), (4.4, .9, .7)); m.box('black', (-1.2, 6.55, 3.6), (7.4, .8, .5)); [m.box('steel', (x, 5.7, 3.4), (.18, 1.9, .18), 'b') for x in (-4, -1.2, 1.6)]
m.cyl('steel', (-18, 5, 3), (-18, 11, 3), .06, 6); m.cyl('steel', (17, 5, 3), (17, 8.5, 3), .08, 8); m.box('white', (17, 8.5, 3), (1.3, .3, .3))
save(m, 'st_gn')
# 보통 역 (봉화 · 춘양 · 철암 …): 벽돌 띠 + 맞배지붕 + 가운데 박공 현관
m = Mesh(); smat(m); gable(m, 24, 9, 4.2, 2.3); gable(m, 7, 11.4, 5.2, 2.0, turn=True, ov=.5); m.box('base', (0, -0.260, 0), (24.1, 2.720, 9.1), 'b')
for s in (-1, 1):
    m.box('glass', (0, 1.5, 5.73 * s), (4.0, 2.8, .08)); [m.box('frame', (x, 1.5, 5.76 * s), (.1, 2.8, .1)) for x in (-2, -.7, .7, 2)]; m.box('sign', (0, 4.2, 5.8 * s), (5.2, 1.0, .14)); [win(m, x, 2.3, 4.5 * s, 1.8, 1.4, s) for x in (-10.2, -7.6, -5.0, 5.0, 7.6, 10.2)]
save(m, 'st_mid')
# 작은 역: 한 칸 역사
m = Mesh(); smat(m, '#d3ccba', '#5b6f63', '#9a8f7e'); gable(m, 15, 8, 3.6, 2.1); gable(m, 4.4, 9.6, 3.5, 1.4, x0=-2, turn=True, ov=.4); m.box('base', (0, -0.435, 0), (15.1, 2.370, 8.1), 'b')
for s in (-1, 1): m.box('dark', (-2, 1.2, 4.82 * s), (1.9, 2.3, .08)); m.box('glass', (-2, 1.5, 4.85 * s), (1.6, 1.3, .08)); m.box('sign', (-2, 3.0, 4.86 * s), (3.0, .7, .12)); [win(m, x, 2.0, 4.0 * s, 1.5, 1.3, s) for x in (-6, 1.8, 4.0, 6.2)]
save(m, 'st_small')
# 간이역: 벽 세 면 · 앞이 트인 대합실
m = Mesh(); smat(m, '#c9c5b8', '#667a86', '#9a958a'); m.box('wall', (0, .6, -1.5), (6, 4.2, .16), 'b'); [m.box('wall', (s * 2.92, .6, 0), (.16, 4.2, 3.0), 'b') for s in (-1, 1)]; m.box('base', (0, -0.760, 0), (6.6, 1.720, 3.8), 'b'); m.box('roof', (0, 2.85, .2), (7, .16, 4.4)); m.box('dark', (0, .55, -1.1), (5.2, .08, .5)); m.box('sign', (0, 2.5, 1.52), (3.4, .6, .08)); [m.cyl('frame', (s * 2.9, 0, 1.45), (s * 2.9, 2.8, 1.45), .06, 6) for s in (-1, 1)]
save(m, 'st_halt')
# 양원역: 마을에서 손수 지은 아주 작은 대합실 (4.6 × 2.8 m) + 옆의 뒷간 + 긴 의자
m = Mesh(); smat(m, '#dad5c6', '#5a6266', '#a39c8d'); gable(m, 4.6, 2.8, 2.5, .8, ov=.45); m.box('base', (0, -0.772, .3), (5.6, 1.695, 4.4), 'b'); m.box('dark', (.7, 1.05, 1.42), (.95, 2.0, .06)); m.box('glass', (.7, 1.45, 1.44), (.6, .8, .06)); win(m, -1.1, 1.5, 1.4, 1.1, .9); m.box('frame', (0, 2.32, 1.62), (2.2, .42, .05)); m.box('dark', (-1.1, .45, 1.95), (1.8, .07, .4)); [m.box('dark', (-1.1 + s * .8, .25, 1.95), (.08, .4, .36)) for s in (-1, 1)]
gable(m, 1.6, 1.5, 2.1, .5, x0=5.6, z0=-.4, ov=.25); m.box('dark', (5.6, .95, .37), (.75, 1.8, .06)); save(m, 'st_yang')
# 승부역: 골짜기 벽에 붙은 작은 역사
m = Mesh(); smat(m, '#e0dbcd', '#8a4f3c', '#8f8a7e'); gable(m, 11, 6, 3.2, 1.7); m.box('base', (0, -0.485, 0), (11.1, 2.270, 6.1), 'b'); m.box('roof', (-1.5, 2.75, 3.9), (4.2, .12, 1.9)); [m.cyl('dark', (x, -1, 4.7), (x, 2.7, 4.7), .07, 6) for x in (-3.4, .4)]
for s in (-1, 1): m.box('dark', (-1.5, 1.1, 3.02 * s), (1.7, 2.2, .06)); m.box('glass', (-1.5, 1.4, 3.05 * s), (1.4, 1.2, .06)); [win(m, x, 1.8, 3.0 * s, 1.4, 1.2, s) for x in (-4.3, 1.4, 3.9)]
m.box('sign', (-1.5, 3.0, 4.86), (2.8, .5, .06)); save(m, 'st_seung')
# 도경리역: 일제강점기 목조 역사 (비늘판벽 · 가운데 박공 · 앞 차양)
m = Mesh(); smat(m, '#b9b09b', '#4d5257', '#6b6156'); gable(m, 16, 7, 3.4, 2.5, ov=.8); gable(m, 5, 8.6, 3.5, 2.1, x0=2.2, turn=True, ov=.5); m.box('roof', (-3.6, 2.75, 4.5), (7.6, .12, 2.2)); [m.box('dark', (x, .4, 5.4), (.13, 4.6, .13)) for x in (-7.2, -4.8, -2.4, -.3)]
for s in (-1, 1):
    [m.box('dark', (0, .35 + k * .3, 3.51 * s), (16, .03, .03)) for k in range(10)]; [win(m, x, 1.8, 3.52 * s, 1.6, 1.3, s) for x in (-6.4, -4.0, 6.4)]; m.box('dark', (2.2, 1.15, 4.32 * s), (1.9, 2.3, .06)); m.box('glass', (2.2, 1.5, 4.35 * s), (1.6, 1.2, .06)); m.box('frame', (2.2, 3.0, 4.36 * s), (2.6, .55, .06)); win(m, 2.2, 4.5, 4.3 * s, .7, .6, s)
save(m, 'st_wood')
# 시비 (승부): 넓적한 바위
m = Mesh(); m.mat_('stone', '#8d8b84', 0, .9); r = np.random.default_rng(4); n = 14; ang = np.linspace(0, 2 * np.pi, n + 1)[:-1]; rad = 1 + r.normal(0, .06, n); pr = [(1.7 * c * abs(c) ** -.35 * q, 1.35 + 1.55 * s_ * abs(s_) ** -.35 * q) for c, s_, q in zip(np.cos(ang) + 1e-6, np.sin(ang) + 1e-6, rad)]
for i in range(n): a_, b_ = pr[i], pr[(i + 1) % n]; m.quad('stone', (*a_, .28), (*a_, -.35), (*b_, -.35), (*b_, .28)); m.tri('stone', [(0, 1.35, .32), (*a_, .28), (*b_, .28), (0, 1.35, -.4), (*b_, -.35), (*a_, -.35)])
save(m, 'poem')
# 승강장 설비 (원점 = 승강장 가운데 · 레일 높이 · 승강장 윗면 0.5 m): 지붕 10 m · 등 · 의자
m = Mesh(); pm(m, 'st', '#7f8a8f', .4, .5, 'paint', 1.); pm(m, 'rf', '#8fa0a6', .2, .55, 'paint', 1.6); pm(m, 'un', '#c9ccc9', 0, .8, 'wall', 1.6); [m.box('st', (.5, .52, z), (.42, .04, .42), 'b') for z in (-2.5, 2.5)]; [m.cyl('st', (.5 + a, .52, z + b), (.5 + a, .58, z + b), .016, 6) for z in (-2.5, 2.5) for a in (-.15, .15) for b in (-.15, .15)]; [m.cyl('st', (.5, .4, z), (.5, 3.7, z), .11, 8) for z in (-2.5, 2.5)]
for s in (-1, 1): m.quad('rf', *([(.5, 3.7, -5.03), (.5, 3.7, 5.03), (.5 + s * 2.6, 4.1, 5.03), (.5 + s * 2.6, 4.1, -5.03)][::-1 if s < 0 else 1])); m.quad('un', *([(.5, 3.62, -5.03), (.5, 3.62, 5.03), (.5 + s * 2.6, 4.02, 5.03), (.5 + s * 2.6, 4.02, -5.03)][::1 if s < 0 else -1])); m.box('st', (.5 + s * 2.6, 4.06, 0), (.08, .2, 10.06)); [m.cyl('st', (.5, 3.2, z), (.5 + s * 1.9, 3.9, z), .05, 5) for z in (-2.5, 2.5)]
save(m, 'canopy')
m = Mesh(); pm(m, 'st', '#8b9092', .4, .5, 'paint', 1.); m.mat_('lamp', '#efe9d6', 0, .5); m.box('st', (0, .52, 0), (.28, .03, .28), 'b'); m.cyl('st', (0, .5, 0), (0, 1.1, 0), .085, 10); m.cyl('st', (0, .4, 0), (0, 5.0, 0), .06, 8, .045); m.cyl('st', (0, 4.95, 0), (-.9, 5.15, 0), .035, 6); m.box('lamp', (-1.05, 5.13, 0), (.55, .09, .22)); save(m, 'lamp')
m = Mesh(); pm(m, 'w', '#94734a', 0, .7, 'wood', 1.2); pm(m, 'st', '#4c5154', .4, .5, 'paint', .8)
for k in range(5): m.rbox('w', (-.18 + k * .092, .955 - abs(k - 2) * .004, 0), (.078, .032, 2.2), .008)
for k in range(3): m.rbox('w', (.265 + k * .022, 1.13 + k * .12, 0), (.028, .09, 2.2), .008)
for z in (-.9, 0, .9): m.box('st', (.02, .92, z), (.44, .03, .05)); m.cyl('st', (-.15, .5, z), (-.12, .92, z), .02, 6); m.cyl('st', (.2, .5, z), (.19, .92, z), .02, 6); m.cyl('st', (.22, .9, z), (.33, 1.42, z), .018, 6); [m.box('st', (x, .505, z), (.1, .012, .1), 'b') for x in (-.15, .2)]
save(m, 'bench')
# 철암 선탄장 (어림): 비탈을 따라 층층이 오르는 골함석 건물 + 경사 벨트 통로 + 저탄 더미 · 길이 110 (x = 선로 방향) · 깊이 44
m = Mesh(); m.mat_('sheet', '#7f8784', .1, .8, img('roof.jpg')); m.mat_('dark', '#4b504f', .1, .8, img('roof.jpg')); m.mat_('conc', '#8d8a82', 0, .92, img('concrete.jpg', 256)); m.mat_('glass', '#2c3436', .1, .3); m.mat_('coal', '#1b1b1c', 0, .95); m.mat_('rust', '#6b4a38', .2, .8)
def shed(x, z, w, d, y0, h, r, mt='sheet'):                        # 골함석 창고 (앞이 낮은 한쪽 지붕)
    U = lambda a, b: ((0, b / 4), (a / 4, b / 4), (a / 4, 0), (0, 0)); x0, x1, z0, z1 = x - w / 2, x + w / 2, z - d / 2, z + d / 2; b = -3
    m.quad(mt, (x0, b, z1), (x1, b, z1), (x1, y0 + h, z1), (x0, y0 + h, z1), uv=U(w, y0 + h - b)); m.quad(mt, (x1, b, z0), (x0, b, z0), (x0, y0 + h + r, z0), (x1, y0 + h + r, z0), uv=U(w, y0 + h + r - b))
    m.quad(mt, (x1, b, z1), (x1, b, z0), (x1, y0 + h + r, z0), (x1, y0 + h, z1), uv=U(d, y0 + h)); m.quad(mt, (x0, b, z0), (x0, b, z1), (x0, y0 + h, z1), (x0, y0 + h + r, z0), uv=U(d, y0 + h)); m.quad('dark', (x0 - .4, y0 + h - .05, z1 + .5), (x1 + .4, y0 + h - .05, z1 + .5), (x1 + .4, y0 + h + r + .1, z0 - .3), (x0 - .4, y0 + h + r + .1, z0 - .3), uv=U(w, d))
    for k in range(int(w // 5)): X = x0 + 2.5 + k * 5; m.box('glass', (X, y0 + h - 2.2, z1 + .04), (3.2, 1.3, .08))
shed(-8, 13, 62, 12, 0, 9, 2.5); shed(-4, 2, 50, 11, 0, 17, 3); shed(4, -9, 34, 12, 0, 25, 3.5); shed(-36, 0, 14, 16, 0, 12, 2, 'dark')
for k in range(6): m.box('conc', (-34 + k * 10.4, 2, 19.6), (1.2, 10, 1.2), 'b')
m.box('conc', (-8, 6.6, 19.6), (60, .7, 2.6))
def gallery(a, b, w=3.2, h=3.0):                                    # 벨트 통로 (비스듬한 상자 + 다리)
    a, b = np.array(a, float), np.array(b, float); t = (b - a) / np.linalg.norm(b - a); sd = np.cross([0, 1, 0], t); sd /= np.linalg.norm(sd); up = np.cross(t, sd); m.box('dark', (a + b) / 2, (w, h, np.linalg.norm(b - a)), '', np.stack([sd, up, t], 1))
    for f in (.2, .5, .8): c = a + (b - a) * f; [m.box('rust', (c[0], (c[1] - 4) / 2, c[2] + s * 1.2), (.35, c[1] + 2, .35), 'b') for s in (-1, 1)]
gallery((52, 3, 14), (19, 26, -8)); gallery((-52, 2.5, 6), (-29, 17, 0)); r = np.random.default_rng(6)
for x, z, R_, h in ((50, 6, 11, 7), (38, 14, 8, 5), (-50, 12, 9, 5.5)):
    a = np.linspace(0, 2 * np.pi, 15); q = [(x + R_ * np.cos(t) * k, -1, z + R_ * np.sin(t) * k) for t, k in zip(a, np.r_[r.uniform(.85, 1.15, 14), 0])]; q[-1] = q[0]; [m.tri('coal', [q[i + 1], q[i], (x, h, z)]) for i in range(14)]
save(m, 'coal')
# 시멘트 공장 (옥계 · 어림): 사일로 · 예열탑 · 창고
m = Mesh(); m.mat_('conc', '#b1ada3', 0, .9); m.mat_('st', '#8f979a', .3, .6); m.mat_('sheet', '#a3a9a8', .1, .8, img('roof.jpg'))
for k in range(5): m.cyl('conc', (-30 + k * 13, -2, 0), (-30 + k * 13, 30, 0), 6, 20)
m.box('conc', (-4, 31.6, 0), (66, 3, 7), 'b'); m.box('conc', (44, 27, -4), (13, 58, 13), 'b'); [m.box('st', (44, y, -4), (15, .5, 15)) for y in range(10, 58, 9)]; [m.cyl('st', (41 + 6 * (k % 2), 20 + k * 8, 4.5), (41 + 6 * (k % 2), 27 + k * 8, 4.5), 1.8, 12) for k in range(4)]; m.cyl('st', (54, -2, 6), (54, 66, 6), 1.7, 14, 1.2)
m.box('sheet', (0, 5, 22), (74, 14, 18), 'b'); save(m, 'cement')
# 신호기 (5 현시 등렬식) · 육교 20 m
m = Mesh(); m.mat_('st', '#8b9092', .5, .5); m.mat_('bk', '#15171a', 0, .8); m.mat_('off', '#24272a', .1, .3); m.mat_('gr', '#2f9e6a', 0, .4); m.cyl('st', (0, -1, 0), (0, 4.9, 0), .075, 8); m.box('bk', (0, 4.1, .16), (.44, 1.75, .12)); [m.cyl('gr' if k == 1 else 'off', (0, 3.42 + k * .34, .2), (0, 3.42 + k * .34, .25), .105, 12) for k in range(5)]; [m.box('bk', (0, 3.56 + k * .34, .31), (.24, .02, .2)) for k in range(5)]; m.box('st', (0, 2.2, .1), (.3, .4, .03)); [m.box('st', (.22, .2 + k * .35, -.12), (.36, .03, .03)) for k in range(12)]; save(m, 'signal')
m = Mesh(); m.mat_('st', '#7d8a90', .3, .6); m.mat_('dk', '#a9a79e', 0, .9); m.mat_('gl', '#51626a', .1, .3); m.box('dk', (0, 9.0, 0), (24, .3, 3)); m.box('st', (0, 11.8, 0), (24.4, .2, 3.4)); [m.box('gl', (0, 10.5, s * 1.45), (24, 1.9, .06)) for s in (-1, 1)]; [m.box('st', (0, 9.4, s * 1.48), (24, .5, .08)) for s in (-1, 1)]; [m.box('st', (x, 10.4, s * 1.48), (.14, 2.8, .14)) for x in np.linspace(-12, 12, 9) for s in (-1, 1)]
for s in (-1, 1): [m.box('dk', (s * 11.6, 3.9, z), (.5, 10, .5)) for z in (-1.2, 1.2)]; [m.box('dk', (s * 11.6, .5 + k * .29, 1.6 + (29 - k) * .42), (2.0, .3, .44)) for k in range(30)]; [m.quad('st', (s * 11.6 + e, .6, 14), (s * 11.6 + e, 1.7, 14), (s * 11.6 + e, 10.2, 1.6), (s * 11.6 + e, 9.1, 1.6)) for e in (-1, 1)]; [m.quad('st', (s * 11.6 + e, 9.1, 1.6), (s * 11.6 + e, 10.2, 1.6), (s * 11.6 + e, 1.7, 14), (s * 11.6 + e, .6, 14)) for e in (-1, 1)]
save(m, 'footbridge')
m = Mesh(); m.mat_('w', '#e6e4dc', 0, .5); m.mat_('b', '#1f4b8f', 0, .5); m.mat_('p', '#8b9092', .6, .5); m.box('w', (0, 2.0, 0), (2.6, 1.0, .08)); m.box('b', (0, 1.62, 0), (2.62, .22, .1)); [m.cyl('p', (x, 0, 0), (x, 2.5, 0), .045, 8) for x in (-1.36, 1.36)]; save(m, 'board')

# ── 건널목: 경보기 + 차단기 기둥 (차가 오는 쪽 = +Z 를 봄) · 내려온 차단봉 (길이 1 m → 길 폭만큼 늘림 · +X 로 뻗음)
m = Mesh(); m.mat_('st', '#8b9092', .5, .5); m.mat_('y', '#c9a227', 0, .6); m.mat_('k', '#1d1e20', 0, .7); m.mat_('w', '#dedbd2', 0, .6); m.mat_('r', '#b3392e', 0, .4); m.mat_('box', '#a8a79f', .2, .6)
for k in range(8): m.cyl('y' if k % 2 else 'k', (0, -.6 + k * .5, 0), (0, -.1 + k * .5, 0), .06, 8, cap=False)
for s_ in (-1, 1):                                      # 가위표 · 번갈아 켜지는 빨간 등
    R_ = np.array([[np.cos(s_ * .72), -np.sin(s_ * .72), 0], [np.sin(s_ * .72), np.cos(s_ * .72), 0], [0, 0, 1]]); m.box('w', (0, 3.25, .1 + s_ * .012), (1.25, .17, .02), R=R_)
    m.cyl('k', (s_ * .36, 2.45, .04), (s_ * .36, 2.45, .12), .2, 14); m.cyl('r', (s_ * .36, 2.45, .12), (s_ * .36, 2.45, .15), .115, 12)
m.box('k', (0, 2.45, .05), (.8, .07, .05)); m.box('box', (0, .55, -.32), (.42, 1.3, .42)); save(m, 'gate')
m = Mesh(); m.mat_('y', '#c9a227', 0, .6); m.mat_('k', '#1d1e20', 0, .7); [m.box('y' if k % 2 else 'k', ((k + .5) / 8, .95, -.3), (1 / 8, .1, .06), 'lr') for k in range(8)]; save(m, 'gatearm')

# ── 식물 (내장에 없는 것만): 억새 (여름: 꽃대 없는 푸른 포기) · 단풍나무 (푸른 잎) ──
def reed(name, seed):                                                # 억새: 잎 19 · 삼각형 60 개 아래 · 높이 약 1.2 m
    r = np.random.default_rng(seed); m = Mesh(); m.mat_('leaf', '#5d7440', 0, .6, double=True)
    for i in range(19):
        a, l, o = r.uniform(0, 6.28), r.uniform(.8, 1.25), r.uniform(.25, .7); d = np.array([np.cos(a), 0, np.sin(a)]); s = np.array([-d[2], 0, d[0]]) * .016; b = d * r.uniform(0, .16); k = b + d * o * .3 + [0, l * .72, 0]; t = b + d * o + [0, l * .78, 0]; m.tri('leaf', [b - s, b + s, k + s, b - s, k + s, k - s, k - s, k + s, t], np.tile(d * .5 + [0, .8, 0], (9, 1)))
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
maple('maple', 8, 6.5, ['#4f6a38', '#5c763e', '#465f34', '#687f46'])
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cars.py'), encoding='utf-8').read())
# 차막이: 측선 끝 (레일로 만든 버팀대 · 붉고 흰 가로대)
m = Mesh(); m.mat_('rust', '#5b4030', .1, .85); m.mat_('red', '#b3322b', 0, .6); m.mat_('white', '#e6e3da', 0, .6)
for x in (-.75, .75): m.box('rust', (x, .5, .1), (.14, 1.1, .14)); m.box('rust', (x, .3, .55), (.1, .1, 1.1), R=[[1, 0, 0], [0, .87, -.5], [0, .5, .87]])
for i in range(6): m.box('red' if i % 2 else 'white', (-1.0 + i * .4, .98, -.02), (.4, .34, .16))
save(m, 'buffer')
# 3D 구름 (tra.setCloud 의 모양 · 엔진이 96 × 48 × 96 칸의 안개로 바꾸고 네 방향으로 돌려 씀): 큰 덩이 · 작은 덩이 · 찢긴 조각을 한 벌에 치우치게 섞어 어느 방향도 닮지 않게 함
def cumulus(name, seed, parts):                                      # 여름 뭉게구름: 바닥은 한 높이로 평평 · 위로 둥근 덩이가 겹겹이 솟음   parts: x z 반지름 높이 (모두 폭 1 기준)
    r = np.random.default_rng(seed); n, h = 84, 46; g = (np.arange(n) + .5) / n - .5; X, Y, Z_ = np.meshgrid(g, (np.arange(h) + .5) / n, g, indexing='ij'); F = np.full(X.shape, -9.)
    def noise(s0): q = nd.gaussian_filter(r.normal(size=X.shape), s0); return q / q.std()
    wx, wz, tex = noise(7), noise(7), noise(1.7) * .6 + noise(3.4)
    for x, z, a, t in parts:
        B = []; m = int(26 + 120 * a)
        for _ in range(m):                                           # 덩이: 아래는 넓고 크게 · 위로 갈수록 좁고 작게 · 꼭대기는 자리마다 다름
            k = r.random() ** 1.15; w = a * (1 - k ** 1.6 * .82); an = r.uniform(0, 2 * np.pi); d = w * r.random() ** .5; rad = a * r.uniform(.24, .42) * (1 - .45 * k); B.append((x + d * np.cos(an) * 1.12, .03 + k * max(t - rad, .02), z + d * np.sin(an) * .86, rad))
        for bx, by, bz, rad in B: F = np.maximum(F, 1 - ((X + wx * .008 - bx) ** 2 + ((Y - by) * 1.12) ** 2 + (Z_ + wz * .008 - bz) ** 2) / rad ** 2)
    base = .03 + .006 * noise(9)[:, :1]; F = np.minimum(F, (Y - base) / .016) + tex * .10
    S = r.random(F.shape) < np.clip((F + .10) / .34, 0, 1) ** 1.3; S[[0, -1]] = 0; S[:, :, [0, -1]] = 0; S[:, [0, -1]] = 0; m = Mesh(); m.mat_('cloud', '#ffffff', 0, 1.); E = np.eye(3)
    for ax in range(3):
        for e in (-1, 1):
            I = np.argwhere(S & ~np.roll(S, -e, ax)); o = I + .5 + E[ax] * e / 2; a, b = E[(ax + 1) % 3] / 2, E[(ax + 2) % 3] / 2; a, b = (a, b) if e > 0 else (b, a); m.tri('cloud', (np.stack([o - a - b, o + a - b, o + a + b, o - a - b, o + a + b, o - a + b], 1).reshape(-1, 3) / n - [.5, 0, .5]))
    save(m, name)
cumulus('cloud1', 21, [(-.10, .05, .24, .48), (.12, .12, .19, .33), (.02, -.14, .17, .26), (-.30, -.02, .12, .17), (.32, -.20, .10, .12), (.36, .24, .07, .07)])      # 크게 솟은 덩이와 어깨
cumulus('cloud2', 37, [(.14, -.10, .20, .34), (-.06, -.02, .17, .24), (-.24, .20, .13, .19), (.30, .22, .10, .12), (-.34, -.24, .09, .10), (.02, .36, .06, .06)])      # 가운데 크기 여럿
cumulus('cloud3', 53, [(-.18, -.12, .19, .42), (-.02, -.18, .15, .29), (.24, .14, .16, .25), (.10, .30, .10, .14), (-.30, .24, .10, .12), (.38, -.26, .06, .06)])      # 봉우리 둘
