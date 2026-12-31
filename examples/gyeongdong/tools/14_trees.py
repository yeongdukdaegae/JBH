#!/usr/bin/env python3
"""14 단계 — 사진 잎 · 껍질의 나무   (python3 tools/14_trees.py ez-tree꾸러미폴더)
사진: npm @dgreenheck/ez-tree 1.1.0 의 잎가지 · 껍질 (MIT © 2024 Daniel Greenheck)
terra/ = 사진 잎가지와 껍질 (엔진은 terra/ 의 그림만 잎 모양대로 오려 그림) · models/t_*.glb = 그 그림으로 만든 나무"""
import sys, os, colorsys, numpy as np; from PIL import Image
A = sys.argv[1] + '/src/lib/assets/'; R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + '/terra/'; N = 1024
def sprig(n): im = Image.open(A + f'leaves/{n}_color.png').convert('RGBA'); return im.crop(im.getchannel('A').point(lambda v: 255 * (v > 90)).getbbox())
def grade(a, hue, sat, val, keep=.35):                 # 색을 숲의 올리브 쪽으로: 밝기의 결은 두고 색상 · 채도만 모음
    x = a[..., :3] / 255.; l = x @ [.3, .59, .11]; t = np.array(colorsys.hsv_to_rgb(hue / 360, sat, 1.)); t = t / (t @ [.3, .59, .11]); y = l[..., None] * t; g = x / (l[..., None] + 1e-6) * l[..., None]; y = y * (1 - keep) + (g * .5 + l[..., None] * .5) * keep; m = l[a[..., 3] > 128].mean(); return np.clip(y / m * val, 0, 1) * 255
def card(names, name, hue, sat, val, seed, fan, size, n):   # 가지 여럿을 밑동에서 부채꼴로 겹침 (뒤는 어둡게)
    r = np.random.default_rng(seed); o = Image.new('RGBA', (N, N)); th = np.linspace(-fan, fan, n); order = np.argsort(-np.abs(th) + r.normal(0, 8, n))
    for q, i in enumerate(order):
        s = sprig(names[i % len(names)]); s = s.transpose(Image.FLIP_LEFT_RIGHT) if r.random() < .5 else s; a = np.asarray(s, float).copy(); a[..., :3] = grade(a, hue + r.normal(0, 7), sat * r.uniform(.85, 1.1), val * (.62 + .5 * q / n) * r.uniform(.93, 1.07)); s = Image.fromarray(a.astype('uint8'), 'RGBA')
        h = int(N * size * (1 - .22 * abs(th[i]) / max(fan, 1)) * r.uniform(.9, 1.08)); w = int(s.width * h / s.height * 1.12); s = s.resize((w, h), 3); c = Image.new('RGBA', (N * 2, N * 2)); c.alpha_composite(s, (max(0, N - w // 2), max(0, N - h))); c = c.rotate(-th[i], 3, center=(N, N)); x, y = N // 2, N - int(N * .015); o.alpha_composite(c.crop((N - x, N - y, N - x + N, N - y + N)))
    a = np.asarray(o).copy(); a[..., 3] = np.clip((a[..., 3].astype(float) - 60) * 1.7, 0, 255); e = 6; a[:e, :, 3] = 0; a[:, :e, 3] = 0; a[:, -e:, 3] = 0
    # 투명한 곳의 색을 잎 색으로 채워 멀리서 테두리가 검거나 희게 번지지 않게 함
    m = a[..., 3] > 128; mean = a[m][:, :3].mean(0); a[~m, :3] = mean; Image.fromarray(a, 'RGBA').resize((512, 512), 3).save(R + name); print(name, '덮음 %.2f' % m.mean(), '색', mean.round())
def bark(n, name, sat, val, keepw=1):
    x = np.asarray(Image.open(A + f'bark/{n}_color_1k.jpg').convert('RGB').resize((512, 512), 3), float); l = (x @ [.3, .59, .11])[..., None]; y = l + (x - l) * sat; y *= val / y.mean(); Image.fromarray(y.clip(0, 255).astype('uint8')).save(R + name); print(name, y.mean((0, 1)).round())
if __name__ == '__main__':
    card(['oak', 'oak', 'ash'], 'leaves.png', 88, .52, .335, 3, 78, .74, 9)
    card(['ash', 'oak', 'ash'], 'birchleaves.png', 80, .50, .40, 5, 74, .72, 9)
    card(['pine'], 'needles.png', 100, .40, .26, 7, 72, .78, 8)
    bark('willow', 'bark.png', .75, 92); bark('birch', 'birchbark.png', .6, 150)
# ── 나무 모델: 사진 잎가지로 채운 수관 (엔진의 기본 나무는 멀어지면 단색 덩어리가 됨 · 모델 파일은 제 모습을 찍은 그림으로 바뀜)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from glb import Mesh, both; OUT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + '/models/'
def unit(v): return v / (np.linalg.norm(v) + 1e-9)
class Tree:
    def __init__(s, leaf, bark_, seed):
        s.m = Mesh(); s.r = np.random.default_rng(seed); s.m.mat_('bark', '#ffffff', 0, .95, tex=R + bark_); s.m.mat_('leaf', '#ffffff', 0, .8, tex=R + leaf, double=True); s.cards = []
    def limb(s, pts, r0, r1, n=6):                     # 굽은 가지 (껍질 그림: 둘레 1 · 길이 1.2 m 마다)
        P = np.array(pts, float); D = np.gradient(P, axis=0); rr = np.linspace(r0, r1, len(P)); t = np.arange(n + 1) * 2 * np.pi / n; rings = []
        for p, d, q in zip(P, D, rr): d = unit(d); u = unit(np.cross(d, [1, .1, .3])); w = np.cross(d, u); rings.append((p + q * (np.cos(t)[:, None] * u + np.sin(t)[:, None] * w), np.cos(t)[:, None] * u + np.sin(t)[:, None] * w))
        L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))] / 1.2
        for i in range(len(P) - 1):
            (A, NA), (B, NB) = rings[i], rings[i + 1]; a = L[i] % 1; h = min(L[i + 1] - L[i], 1 - 1e-3); a = min(a, 1 - h)
            for k in range(n):
                q = [(A[k], NA[k], k / n, a), (A[k + 1], NA[k + 1], (k + 1) / n, a), (B[k + 1], NB[k + 1], (k + 1) / n, a + h), (B[k], NB[k], k / n, a + h)]; f = np.cross(q[1][0] - q[0][0], q[2][0] - q[0][0]); ix = (0, 1, 2, 0, 2, 3) if f @ NA[k] > 0 else (2, 1, 0, 3, 2, 0); s.m.tri('bark', [q[j][0] for j in ix], [q[j][1] for j in ix], [(q[j][2], q[j][3]) for j in ix])
    def bend(s, a, b, sag=.12, n=4): a, b = np.array(a, float), np.array(b, float); t = np.linspace(0, 1, n)[:, None]; j = s.r.normal(0, .05, (n, 3)) * np.linalg.norm(b - a); j[0] = j[-1] = 0; return a + (b - a) * t + j - np.array([0, 1, 0]) * np.sin(t * np.pi) * sag * np.linalg.norm(b - a)
    def card(s, p, g, size): s.cards.append((np.array(p, float), unit(np.array(g, float)), size))
    def save(s, name, C, E, dark=.0):                  # C E = 수관 가운데 · 반지름 → 법선은 수관 밖으로
        for p, g, z in s.cards:
            sd = unit(np.cross(g, unit(s.r.normal(0, 1, 3)))); 
            for q in (0, 1):
                w = sd if q == 0 else np.cross(g, sd); k = z * (1 if q == 0 else .88); b = p - g * k * .30; v = [b - w * k / 2, b + w * k / 2, b + w * k / 2 + g * k, b - w * k / 2 + g * k]; n = [unit(unit((x - C) / E) + np.array([0, .30, 0])) for x in v]; ix = (0, 1, 2, 0, 2, 3); uv = ((0, .995), (1, .995), (1, .005), (0, .005)); s.m.tri('leaf', [v[i] for i in ix], [n[i] for i in ix], [uv[i] for i in ix])
        both(s.m, ('leaf',), True); print(name, s.m.save(OUT + name + '.glb'))
def broad(name, seed, H, crown, lumps, per, leaf, size, r0, low=.34, barkf='bark.png'):      # 활엽수: 덩어리진 수관
    t = Tree(leaf, barkf, seed); r = t.r; C = np.array([0, H * (.5 + low / 2) + .2, 0]); E = np.array([crown, H * (1 - low) / 2, crown]); top = [0, H * .72, 0]; tr = t.bend([0, -.3, 0], [r.normal(0, .3), H * .74, r.normal(0, .3)], 0, 6); t.limb(tr, r0, r0 * .25, 7); Ls = []
    for i in range(lumps):                             # 덩어리 가운데: 수관 타원체 안을 고르게 (금각)
        y = 1 - 2 * (i + .5) / lumps; a = i * 2.39996 + r.normal(0, .25); q = np.sqrt(1 - y * y); d = np.array([np.cos(a) * q, y, np.sin(a) * q]); k = r.uniform(.56, .74); L = C + d * E * k; Ls.append((L, d)); h = np.clip((L[1] - .16 * H) / (H * .74), .30, .93); t.limb(t.bend(np.array([np.interp(h, np.linspace(0, 1, 6), tr[:, j]) for j in range(3)]), L, .05), r0 * .34, .03, 4)
    for L, d in Ls:
        R_ = crown * r.uniform(.40, .52)
        for j in range(per): u = unit(r.normal(0, 1, 3) + d * .8 + [0, .25, 0]); t.card(L + u * R_ * r.uniform(.55, 1.) * [1, .8, 1], u + [0, .35, 0] + r.normal(0, .25, 3), size * r.uniform(.8, 1.2))
    t.save(name, C - [0, E[1] * .3, 0], E)
def pine(name, seed, H, crown):                        # 소나무: 굽은 줄기 · 위쪽에 층층이 납작한 솔잎 덩이
    t = Tree('needles.png', 'pinebark.png', seed); r = t.r; lean = r.normal(0, .5, 2); tr = np.array([[lean[0] * h ** 1.5 + .22 * np.sin(h * 7 + seed), -.3 + h * (H - .5), lean[1] * h ** 1.5 + .22 * np.cos(h * 6 + seed)] for h in np.linspace(0, 1, 8)]); t.limb(tr, .24, .06, 7); at = lambda h: np.array([np.interp(h, np.linspace(0, 1, 8), tr[:, j]) for j in range(3)]); n = 15
    for i in range(n):
        h = .42 + .56 * (i / (n - 1)) ** .85; a = i * 2.39996 + r.normal(0, .3); L = crown * (1.05 - .75 * ((h - .42) / .58) ** 1.6) * r.uniform(.72, 1.08); b = at(h); e = b + np.array([np.cos(a) * L, L * .16 + .2, np.sin(a) * L]); t.limb(t.bend(b, e, .06), .075, .025, 4)
        for f in (.55, .82, 1.02):
            for q in range(4 if f > .6 else 2): p = b + (e - b) * f + [*(r.normal(0, .34, 1)), r.uniform(-.05, .3), *(r.normal(0, .34, 1))]; u = np.array([np.cos(a), .75, np.sin(a)]) + r.normal(0, .5, 3); t.card(p, u, r.uniform(.92, 1.24))
    for q in range(6): t.card(tr[-1] + r.normal(0, .25, 3), [r.normal(0, .6), 1, r.normal(0, .6)], 1.3)
    t.save(name, np.array([0, H * .66, 0]), np.array([crown, H * .34, crown]))
def bush(name, seed):
    t = Tree('leaves.png', 'bark.png', seed); r = t.r
    for i in range(40): a = i * 2.39996; q = np.sqrt((i + .5) / 40) * .75; u = np.array([np.cos(a) * q, 0, np.sin(a) * q]); t.card(u + [0, .35 + .45 * (1 - q) * r.uniform(.7, 1.2), 0], [u[0] * .9, .8, u[2] * .9] + r.normal(0, .2, 3), r.uniform(.5, .75))
    t.save(name, np.array([0, .2, 0]), np.array([1., .9, 1.]))
if __name__ == '__main__':
    bark('pine', 'pinebark.png', .7, 96)
    broad('t_oak1', 3, 9.0, 3.3, 14, 11, 'leaves.png', 1.48, .26); broad('t_oak2', 8, 10.0, 2.8, 14, 11, 'leaves.png', 1.42, .24, .30); broad('t_ash', 5, 8.6, 2.1, 11, 10, 'birchleaves.png', 1.02, .15, .28)
    pine('t_pine1', 4, 10.5, 2.7); pine('t_pine2', 9, 9.4, 3.1); bush('t_bush', 6)
