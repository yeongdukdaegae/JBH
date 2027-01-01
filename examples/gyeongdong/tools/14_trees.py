#!/usr/bin/env python3
"""14 단계 — 사진 잎 · 껍질의 나무   (python3 tools/14_trees.py ez-tree꾸러미폴더)
사진: npm @dgreenheck/ez-tree 1.1.0 의 잎가지 · 껍질 (MIT © 2024 Daniel Greenheck)
terra/ = 사진 잎가지와 껍질 (엔진은 terra/ 의 그림만 잎 모양대로 오려 그림) · models/t_*.glb = 그 그림으로 만든 나무"""
import sys, os, colorsys, numpy as np; from PIL import Image, ImageDraw
A = sys.argv[1] + '/src/lib/assets/'; R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + '/terra/'; N = 1024
def sprig(n): im = Image.open(A + f'leaves/{n}_color.png').convert('RGBA'); return im.crop(im.getchannel('A').point(lambda v: 255 * (v > 90)).getbbox())
def grade(a, hue, sat, val, keep=.35):                 # 색을 숲의 올리브 쪽으로: 밝기의 결은 두고 색상 · 채도만 모음
    x = a[..., :3] / 255.; l = x @ [.3, .59, .11]; t = np.array(colorsys.hsv_to_rgb(hue / 360, sat, 1.)); t = t / (t @ [.3, .59, .11]); y = l[..., None] * t; g = x / (l[..., None] + 1e-6) * l[..., None]; y = y * (1 - keep) + (g * .5 + l[..., None] * .5) * keep; m = l[a[..., 3] > 128].mean(); return np.clip(y / m * val, 0, 1) * 255
def card(names, name, hue, sat, val, seed, leaf, n, spread, twig='#5a4c3c'):      # 잔가지 하나: 굽은 줄기 양옆으로 작은 잎가지가 어긋나게 붙음 · 잎 사이로 하늘이 비침 (leaf = 잎가지의 길이 비율)
    r = np.random.default_rng(seed); o = Image.new('RGBA', (N, N)); d = ImageDraw.Draw(o); SP = [sprig(k) for k in names]
    def stem(p, th, L, w, k=14):                       # 조금씩 휘는 가지 → 점들
        q = [np.array(p, float)]; b = r.normal(0, .035)
        for _ in range(k): th += b + r.normal(0, .05); q.append(q[-1] + np.array([np.sin(th), -np.cos(th)]) * L / k)
        for a, (u, v) in enumerate(zip(q, q[1:])): d.line((*u, *v), fill=twig, width=max(2, int(w * (1 - .75 * a / k))))
        return np.array(q), th
    M, _ = stem((N / 2, N * .99), r.normal(0, .08), N * .80, 13); T = [(M, N * .80)]
    for i, f in enumerate(np.linspace(.20, .86, n)): s_ = 1 if i % 2 else -1; L = N * spread * (1 - .55 * f) * r.uniform(.75, 1.15); T.append((stem(M[int(f * 14)], s_ * r.uniform(.65, 1.05), L, 7)[0], L))
    put = []
    for q, L in T:
        m = max(3, int(L / (N * leaf * .30)))
        for i in range(m): f = .18 + .82 * (i + r.uniform(0, .6)) / m; p = q[min(int(f * 14), 14)]; t = q[min(int(f * 14) + 1, 14)] - q[max(int(f * 14) - 1, 0)]; a0 = np.degrees(np.arctan2(t[0], -t[1])); put.append((r.random(), p, a0 + (1 if i % 2 else -1) * r.uniform(18, 62) * (1 - .6 * (f > .9))))
    for q, (_, p, a) in enumerate(sorted(put, key=lambda v: v[0])):
        s = SP[int(r.integers(len(SP)))]; s = s.transpose(Image.FLIP_LEFT_RIGHT) if r.random() < .5 else s; h = int(N * leaf * r.uniform(.75, 1.15)); w = max(4, int(s.width * h / s.height * r.uniform(.75, 1.1))); s = s.resize((w, h), 3); b = np.asarray(s, float).copy(); b[..., :3] = grade(b, hue + r.normal(0, 8), sat * r.uniform(.8, 1.12), val * (.62 + .52 * q / len(put)) * r.uniform(.88, 1.12)); s = Image.fromarray(b.astype('uint8'), 'RGBA'); R_ = 2 * h + 4; c = Image.new('RGBA', (R_, R_)); c.alpha_composite(s, (max(0, R_ // 2 - w // 2), max(0, R_ // 2 - h))); c = c.rotate(-a, 3); x, y = int(p[0] - R_ // 2), int(p[1] - R_ // 2); big = Image.new('RGBA', (N, N)); big.paste(c, (x, y)); o.alpha_composite(big)
    a = np.asarray(o); ys, xs = np.nonzero(a[..., 3] > 90); w = int(max(abs(xs - N / 2).max(), (N - ys.min()) / 2)) + 8; c = Image.new('RGBA', (2 * w, N - ys.min() + 8)); c.paste(o.crop((N // 2 - w, ys.min() - 8, N // 2 + w, N)), (0, 0)); o = c.resize((N, N), 3)      # 빈 둘레를 잘라 판을 꽉 채움
    a = np.asarray(o).copy(); a[..., 3] = np.clip((a[..., 3].astype(float) - 60) * 1.7, 0, 255); e = 6; a[:e, :, 3] = 0; a[:, :e, 3] = 0; a[:, -e:, 3] = 0
    # 투명한 곳의 색을 잎 색으로 채워 멀리서 테두리가 검거나 희게 번지지 않게 함
    m = a[..., 3] > 128; mean = a[m][:, :3].mean(0); a[~m, :3] = mean; Image.fromarray(a, 'RGBA').resize((512, 512), 3).save(R + name); print(name, '덮음 %.2f' % m.mean(), '색', mean.round())
def bark(n, name, sat, val, keepw=1):
    x = np.asarray(Image.open(A + f'bark/{n}_color_1k.jpg').convert('RGB').resize((512, 512), 3), float); l = (x @ [.3, .59, .11])[..., None]; y = l + (x - l) * sat; y *= val / y.mean(); Image.fromarray(y.clip(0, 255).astype('uint8')).save(R + name); print(name, y.mean((0, 1)).round())
if __name__ == '__main__':
    card(['oak', 'oak', 'ash'], 'leaves.png', 79, .56, .40, 3, .17, 10, .42)
    card(['ash', 'oak', 'ash'], 'birchleaves.png', 73, .55, .45, 5, .17, 9, .40)
    card(['pine'], 'needles.png', 90, .42, .32, 7, .20, 10, .34)
    bark('willow', 'bark.png', .75, 92); bark('birch', 'birchbark.png', .6, 150)
# ── 나무 모델: 사진 잎가지로 채운 수관 (엔진의 기본 나무는 멀어지면 단색 덩어리가 됨 · 모델 파일은 제 모습을 찍은 그림으로 바뀜)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from glb import Mesh, both; OUT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + '/models/'
def unit(v): return v / (np.linalg.norm(v) + 1e-9)
class Tree:
    def __init__(s, leaf, bark_, seed, tint='#ffffff'):
        s.m = Mesh(); s.r = np.random.default_rng(seed); s.m.mat_('bark', '#ffffff', 0, .95, tex=R + bark_); s.m.mat_('leaf', tint, 0, 1., tex=R + leaf, double=True); s.m.mat_('leafd', '#' + ''.join('%02x' % int(int(tint[k:k + 2], 16) * .84) for k in (1, 3, 5)), 0, 1., tex=R + leaf, double=True); s.cards = []
    def limb(s, pts, r0, r1, n=6):                     # 굽은 가지 (껍질 그림: 둘레 1 · 길이 1.2 m 마다)
        P = np.array(pts, float); D = np.gradient(P, axis=0); rr = np.linspace(r0, r1, len(P)); t = np.arange(n + 1) * 2 * np.pi / n; rings = []
        for p, d, q in zip(P, D, rr): d = unit(d); u = unit(np.cross(d, [1, .1, .3])); w = np.cross(d, u); rings.append((p + q * (np.cos(t)[:, None] * u + np.sin(t)[:, None] * w), np.cos(t)[:, None] * u + np.sin(t)[:, None] * w))
        L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))] / 1.2
        for i in range(len(P) - 1):
            (A, NA), (B, NB) = rings[i], rings[i + 1]; a = L[i] % 1; h = min(L[i + 1] - L[i], 1 - 1e-3); a = min(a, 1 - h)
            for k in range(n):
                q = [(A[k], NA[k], k / n, a), (A[k + 1], NA[k + 1], (k + 1) / n, a), (B[k + 1], NB[k + 1], (k + 1) / n, a + h), (B[k], NB[k], k / n, a + h)]; f = np.cross(q[1][0] - q[0][0], q[2][0] - q[0][0]); ix = (0, 1, 2, 0, 2, 3) if f @ NA[k] > 0 else (2, 1, 0, 3, 2, 0); s.m.tri('bark', [q[j][0] for j in ix], [q[j][1] for j in ix], [(q[j][2], q[j][3]) for j in ix])
    def bend(s, a, b, sag=.12, n=4): a, b = np.array(a, float), np.array(b, float); t = np.linspace(0, 1, n)[:, None]; l = np.linalg.norm(b - a); j = (np.sin(t * np.pi) * s.r.normal(0, .07, 3) + np.sin(t * 2 * np.pi) * s.r.normal(0, .035, 3)) * l; return a + (b - a) * t + j - np.array([0, 1, 0]) * np.sin(t * np.pi) * sag * np.linalg.norm(b - a)
    def card(s, p, g, size, c=None): s.cards.append((np.array(p, float), unit(np.array(g, float)), size, c))      # c = 그 잎이 딸린 덩이의 가운데
    def save(s, name, C, E):                           # C E = 수관 가운데 · 반지름 → 법선은 덩이 밖 + 수관 밖 (덩이마다 밝은 쪽 · 그늘진 쪽이 생김)
        y0, y1 = min(p[1] for p, *_ in s.cards), max(p[1] for p, *_ in s.cards)
        for p, g, z, c in s.cards:
            o_ = unit(unit(p - (C if c is None else c)) + s.r.normal(0, .35, 3)); g = unit(g - o_ * (g @ o_) * .72 + np.array([0, .18, 0])); sd = unit(np.cross(g, o_)); deep = np.linalg.norm((p - C) / E); dk = deep < .50 or (p[1] - y0) / (y1 - y0) < .20 and s.r.random() < .7 or c is not None and p[1] < c[1] - .25 and s.r.random() < .6
            for q in (0, 1):
                w = sd if q == 0 else np.cross(g, sd); k = z * (1 if q == 0 else .85); b = p - g * k * .35; dr = np.array([0, -k * .16, 0]); v = [b - w * k / 2, b + w * k / 2, b + w * k / 2 + g * k + dr, b - w * k / 2 + g * k + dr]; n = [unit(unit((x - C) / E) * .95 + (unit(x - c) * .38 if c is not None else 0) + np.array([0, .30, 0])) for x in v]; ix = (0, 1, 2, 0, 2, 3); uv = ((0, .995), (1, .995), (1, .005), (0, .005)); s.m.tri('leafd' if dk else 'leaf', [v[i] for i in ix], [n[i] for i in ix], [uv[i] for i in ix])
        both(s.m, ('leaf', 'leafd'), True); print(name, s.m.save(OUT + name + '.glb'))
def broad(name, seed, H, crown, leaf, size, r0, low=.24, forks=5, n=132, barkf='bark.png', tint='#ffffff', lean=.35):      # 활엽수: 줄기가 갈라져 오르고 가지 끝마다 크기가 다른 잎 덩이가 달림 (한쪽으로 치우친 수관)
    t = Tree(leaf, barkf, seed, tint); r = t.r; y0 = H * r.uniform(.20, .27); top = np.array([r.normal(0, lean), y0, r.normal(0, lean)]); t.limb(t.bend([0, -.3, 0], top, 0, 5), r0 * 1.15, r0 * .80, 8); L = []; bias = r.uniform(0, 2 * np.pi)
    for i in range(forks):                             # 큰 가지
        a = i * 2 * np.pi / forks + r.normal(0, .35); up = 1. if i == 0 else r.uniform(.42, .92); rad = crown * (.18 if i == 0 else r.uniform(.45, .80)) * (1 + .22 * np.cos(a - bias)); e = np.array([np.cos(a) * rad, y0 + (H * .86 - y0) * up, np.sin(a) * rad]); B = t.bend(top, e, .06, 6); t.limb(np.r_[[top - np.array([top[0], y0, top[2]]) / y0 * .45], B], r0 * (.80 if i == 0 else .50), r0 * .14, 6); L.append((e, crown * r.uniform(.34, .48)))
        for k in range(3 if i else 4):                 # 곁가지
            f = r.uniform(.30, .88); p = np.array([np.interp(f, np.linspace(0, 1, 6), B[:, j]) for j in range(3)]); b = a + r.normal(0, 1.1); q = p + np.array([np.cos(b), r.uniform(-.10, .60), np.sin(b)]) * crown * r.uniform(.34, .62); q[1] = max(q[1], H * low); t.limb(t.bend(p, q, .08), r0 * .20, .025, 4); L.append((q, crown * r.uniform(.20, .38)))
    w = np.array([R_ ** 2 for _, R_ in L]); w = np.maximum(3, (n * w / w.sum()).round().astype(int)); C = np.average([q for q, _ in L], 0, w); E = np.maximum(np.ptp([q for q, _ in L], 0) / 2 + crown * .3, .5)
    for (q, R_), m in zip(L, w):
        for j in range(m): u = unit(r.normal(0, 1, 3) + unit((q - C) / E) * .55 + [0, .22, 0]); t.card(q + u * R_ * r.uniform(.35, 1.) * [1.1, .72, 1.1], u * [1, .8, 1] + [0, r.uniform(-.15, .45), 0] + r.normal(0, .30, 3), size * r.uniform(.72, 1.25), q)
    t.save(name, C - [0, E[1] * .25, 0], E)
def pine(name, seed, H, crown, h0=.44, tint='#ffffff'):      # 소나무: 굽은 줄기 · 위쪽에 층층이 납작하고 성긴 솔잎 덩이
    t = Tree('needles.png', 'pinebark.png', seed, tint); r = t.r; ln = r.normal(0, .6, 2); tr = np.array([[ln[0] * h ** 1.5 + .28 * np.sin(h * 6 + seed), -.3 + h * (H - .5), ln[1] * h ** 1.5 + .28 * np.cos(h * 5 + seed)] for h in np.linspace(0, 1, 10)]); t.limb(tr, .23, .05, 7); at = lambda h: np.array([np.interp(h, np.linspace(0, 1, 10), tr[:, j]) for j in range(3)]); n = 13
    for i in range(3): h = r.uniform(.22, h0); a = r.uniform(0, 6.28); b = at(h); t.limb([b, b + np.array([np.cos(a), .1, np.sin(a)]) * r.uniform(.3, .9)], .035, .015, 4)      # 죽은 가지 그루터기
    for i in range(n):
        f_ = (i / (n - 1)) ** .9; h = h0 + (.97 - h0) * f_; a = i * 2.39996 + r.normal(0, .5); L = crown * (1.05 - .70 * f_ ** 1.7) * r.uniform(.50, 1.15); b = at(h); e = b + np.array([np.cos(a) * L, L * r.uniform(.02, .30) + .1, np.sin(a) * L]); B = t.bend(b, e, .07, 5); t.limb(B, .07, .02, 4); R_ = .42 + .30 * L / crown
        for c_, m in ((e, 6), (B[3] + r.normal(0, .25, 3) * [1, .3, 1], 4), (B[2] + r.normal(0, .3, 3) * [1, .2, 1], 2)):
            for q in range(m if L > crown * .45 else max(2, m // 2)): u = unit(r.normal(0, 1, 3) * [1, .45, 1] + [np.cos(a) * .4, .55, np.sin(a) * .4]); t.card(c_ + u * R_ * r.uniform(.2, .95) * [1.15, .40, 1.15], u + [0, .25, 0] + r.normal(0, .22, 3), r.uniform(.85, 1.25), c_)
    for q in range(8): t.card(tr[-1] + r.normal(0, .30, 3) * [1, .7, 1], [r.normal(0, .6), 1, r.normal(0, .6)], r.uniform(.8, 1.15), tr[-1] - [0, .3, 0])
    t.save(name, np.array([0, H * .68, 0]), np.array([crown, H * .30, crown]))
def bush(name, seed):
    t = Tree('leaves.png', 'bark.png', seed, '#f4f6e6'); r = t.r; Q = [(np.array([r.normal(0, .38), r.uniform(.25, .55), r.normal(0, .38)]), r.uniform(.28, .46)) for _ in range(5)]
    for q, R_ in Q:
        t.limb(t.bend([q[0] * .2, -.1, q[2] * .2], q, .05), .03, .012, 4)
        for i in range(8): u = unit(r.normal(0, 1, 3) + [0, .5, 0]); t.card(q + u * R_ * r.uniform(.3, 1), u + [0, .5, 0], r.uniform(.48, .78), q)
    t.save(name, np.array([0, .15, 0]), np.array([1., .9, 1.]))
if __name__ == '__main__':
    bark('pine', 'pinebark.png', .7, 96)
    broad('t_oak1', 3, 9.2, 3.4, 'leaves.png', 1.55, .24); broad('t_oak2', 21, 10.2, 2.9, 'leaves.png', 1.50, .22, forks=4, tint='#f6f3da'); broad('t_ash', 5, 8.4, 2.2, 'birchleaves.png', 1.15, .13, forks=4, n=100)
    pine('t_pine1', 4, 10.5, 2.7); pine('t_pine2', 9, 9.6, 3.0, .50, '#f4f4e2'); bush('t_bush', 6)
