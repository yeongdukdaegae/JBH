#!/usr/bin/env python3
"""4 단계 — 초 ~ 중여름 그림 만들기   (python3 tools/4_textures.py · 필요: numpy scipy pillow)
  terra/*.png 은 엔진 내장 그림과 같은 경로 = 내장 나무 · 풀이 이 그림을 대신 씀 (잎 = 짙은 녹 · 올리브 · 회녹 — 채도는 낮게)
  images/canopy.jpg 숲 비탈 · field.jpg 들 · soot.jpg 굴 벽 · steel.jpg · wall.jpg roof.jpg 집"""
import os, numpy as np, scipy.ndimage as nd
from PIL import Image, ImageDraw
P = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); rng = np.random.default_rng(11); SS = 3
hexs = lambda *q: np.array([[int(h[i:i + 2], 16) for i in (1, 3, 5)] for h in q], float)
def noise(n, sig, seed=0):                    # 이음매 없는 잡음 0 ~ 1
    a = nd.gaussian_filter(np.random.default_rng(seed).random((n, n)), sig, mode='wrap'); return (a - a.min()) / (a.max() - a.min())
def leaf(d, x, y, l, w, a, c):
    t = np.linspace(0, np.pi, 7); u = np.r_[np.cos(t), np.cos(t[::-1])] * l; v = np.r_[np.sin(t), -np.sin(t[::-1])] * w
    d.polygon([(x + p * np.cos(a) - q * np.sin(a), y + p * np.sin(a) + q * np.cos(a)) for p, q in zip(u, v)], fill=tuple(int(k) for k in c) + (255,))
def cutout(im, avg):                          # 알파 0 / 1 · 투명한 곳도 잎 색 (번짐 없게)
    a = np.asarray(im.resize((256, 256), Image.LANCZOS)).astype(float); big = np.asarray(im).astype(float); m = big[..., 3:] / 255
    f = np.stack([nd.uniform_filter((big[..., i] * m[..., 0]), SS)[SS // 2::SS, SS // 2::SS] for i in range(3)], -1) / np.maximum(nd.uniform_filter(m[..., 0], SS)[SS // 2::SS, SS // 2::SS][..., None], 1e-3)
    k = a[..., 3] >= 110; o = np.zeros((256, 256, 4), np.uint8); o[..., :3] = np.where(k[..., None], np.clip(f, 0, 255), avg); o[..., 3] = k * 255; return Image.fromarray(o)
def cluster(name, pal, n, size, ratio, seed, twig):
    r = np.random.default_rng(seed); S = 256 * SS; im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im); C = hexs(*pal)
    for b in range(n):
        a = -np.pi / 2 + (b - (n - 1) / 2) * .37 + r.normal(0, .12); L = S * r.uniform(.42, .9); x0, y0 = S / 2, S - 4; x1, y1 = x0 + np.cos(a) * L, y0 + np.sin(a) * L; d.line([(x0, y0), (x1, y1)], fill=twig + (255,), width=6)
        for k in range(int(L / (7 * SS))):
            t = .16 + .84 * (k + r.random() * .5) / (L / (7 * SS)); s = 1 if k & 1 else -1; an = a + s * r.uniform(.4, 1.4); z = size * SS * r.uniform(.65, 1.25); of = z * .9 + r.random() ** 2 * 24 * SS
            c = C[r.integers(len(C))] * r.uniform(.72, 1.15); leaf(d, x0 + (x1 - x0) * t + np.cos(an) * of, y0 + (y1 - y0) * t + np.sin(an) * of, z, z * ratio, an + r.normal(0, .5), np.clip(c, 0, 255))
    cutout(im, C.mean(0)).save(os.path.join(P, 'terra', name))
# 참나무 · 덤불: 짙은 녹 + 올리브 + 회녹 (다 자란 여름 잎) · 자작: 조금 밝은 녹
cluster('leaves.png', ['#465c34', '#526838', '#5e733f', '#3d5030', '#6a7c46', '#4f6644', '#5a6e3a', '#48603c'], 8, 11.5, .5, 121, (74, 58, 42))
cluster('birchleaves.png', ['#5f7840', '#6c8347', '#788c4d', '#546c3c', '#6f8550', '#647c4a'], 8, 8, .62, 138, (84, 72, 58))
def needles():
    r = np.random.default_rng(155); S = 256 * SS; im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im); C = hexs('#2f412e', '#394d34', '#445839', '#4f6341', '#5a6c44')
    for b in range(7):
        a = -np.pi / 2 + (b - 3) * .32 + r.normal(0, .06); L = S * r.uniform(.62, .92); x0, y0 = S / 2, S - 4; dx, dy = np.cos(a), np.sin(a); d.line([(x0, y0), (x0 + dx * L, y0 + dy * L)], fill=(80, 62, 44, 255), width=6)
        for k in range(120):
            t = .14 + .86 * k / 120; s = 1 if k & 1 else -1; an = a + s * r.uniform(.5, 1.0); l = r.uniform(15, 28) * SS; x, y = x0 + dx * L * t, y0 + dy * L * t; c = C[r.integers(5)] * r.uniform(.8, 1.15); d.line([(x, y), (x + np.cos(an) * l, y + np.sin(an) * l)], fill=tuple(int(q) for q in c) + (255,), width=5)
    cutout(im, C.mean(0)).save(os.path.join(P, 'terra', 'needles.png'))
needles()
def blade():
    r = np.random.default_rng(131); S = 256 * SS; im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im); lo, hi = hexs('#435229')[0], hexs('#6f8446', '#7d8e4e', '#61783f', '#8b9558')
    for k in range(34):
        bx = r.uniform(18, 238) * SS; lean = r.normal(0, 34) * SS; top = r.uniform(12, 130) * SS; w = r.uniform(5, 9) * SS; h = hi[r.integers(4)]; q = (bx, S)
        for s in range(1, 17):
            t = s / 16; p = (bx + lean * t * t, S - (S - top) * t); c = lo + (h - lo) * t; d.line([q, p], fill=tuple(int(v) for v in c) + (255,), width=max(2, int(w * (1 - t) + 2))); q = p
    cutout(im, hexs('#5c6f3b')[0]).save(os.path.join(P, 'terra', 'blade.png'))
blade()
def jpg(a, n, q=88): Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(os.path.join(P, 'images', n), quality=q)
def canopy():                                 # 숲 비탈을 위에서 본 그림: 수관 (지름 4 ~ 9 m) 이 겹친 모양 · 한 장 = 180 m · 소나무 떼 · 참나무 떼가 20 ~ 60 m 얼룩으로 섞여 멀리서도 단색이 되지 않음
    n = 2048; px = n / 180; big = noise(n, n / 5, 71) * .6 + noise(n, n / 13, 72) * .4; big = (big - big.mean()) / big.std(); r = np.random.default_rng(3); H = np.zeros((n, n)); C = np.zeros((n, n, 3)) + hexs('#2b3626')[0]
    pal = hexs('#435834', '#4d633a', '#587040', '#3b4f31', '#31452c', '#334630', '#5f7544', '#526a3a', '#486041', '#667a4a')
    pal = pal[np.argsort(pal.sum(1))]
    for i in range(6200):
        x, y, R, z = r.uniform(0, n), r.uniform(0, n), r.uniform(2, 4.6) * px, r.uniform(0, .5); t = big[int(y) % n, int(x) % n]; c = pal[int(np.clip(4.3 + 1.8 * t + r.normal(0, 1.6), 0, 9))] * r.uniform(.78, 1.14) * (1 + .05 * np.clip(t, -1.5, 1.5)); k = int(R) + 2; g = np.arange(-k, k + 1); gx, gy = np.meshgrid(g, g); rr = np.hypot(gx, gy) / R
        rr = rr * (1 + .16 * np.sin(np.arctan2(gy, gx) * r.integers(4, 8) + r.uniform(0, 6))); h = z + np.sqrt(np.clip(1 - rr ** 2, 0, 1)); Y, X = np.ix_((int(y) + g) % n, (int(x) + g) % n); m = (rr < 1) & (h > H[Y, X])
        sh = .62 + .5 * np.clip(h - z, 0, 1) + .16 * (-gx - gy) / R; H[Y, X] = np.where(m, h, H[Y, X]); C[Y, X] = np.where(m[..., None], c * sh[..., None], C[Y, X])
    f = nd.gaussian_filter(np.random.default_rng(4).random((n, n)), .9, mode='wrap'); f = (f - f.mean()) / f.std(); jpg(C * (1 + .13 * f)[..., None], 'canopy.jpg', 85)
canopy()
def ground(n, name, pal, seed, fine=.16):
    a, b = noise(n, n / 14, seed), noise(n, n / 60, seed + 1); C = hexs(*pal); t = (a * .6 + b * .4); t = (t - t.min()) / (t.max() - t.min()) * (len(C) - 1); i = np.clip(t.astype(int), 0, len(C) - 2); f = (t - i)[..., None]; c = C[i] * (1 - f) + C[i + 1] * f
    s = nd.gaussian_filter(np.random.default_rng(seed + 2).random((n, n)), (1.6, .7), mode='wrap'); s = (s - s.mean()) / s.std(); jpg(c * (1 + fine * s)[..., None], name)
def field():                                  # 들 · 길가: 한창 자란 풀 — 한 장 = 72 m · 풀결 (4 cm) 에서 풀밭 얼룩 (20 m) 까지 여러 크기를 겹쳐 밉맵으로 줄어도 얼룩이 남음
    n = 2048; m = n / 72; t = sum(w * (lambda a: (a - a.mean()) / a.std())(noise(n, L * m, 40 + i)) for i, (L, w) in enumerate(((22, .5), (9, .45), (3.6, .5), (1.4, .55), (.5, .5), (.2, .35)))); t = (t - t.mean()) / t.std(); C = hexs('#3f4d2c', '#4b5a33', '#58693a', '#64733f', '#707c49', '#7e8553'); u = np.clip(2.4 + 1.25 * t, 0, 4.999); i = u.astype(int); f = (u - i)[..., None]; c = C[i] * (1 - f) + C[i + 1] * f
    r = np.random.default_rng(46); b = nd.gaussian_filter((r.random((n, n)) > .99965).astype(float), .32 * m, mode='wrap'); b = np.clip(b / np.percentile(b, 99.6), 0, 1); c = c * (1 - .42 * b[..., None])      # 쑥 · 싸리 포기 (지름 1 m 안팎)
    s = nd.gaussian_filter(r.random((n, n)), (1.8, .8), mode='wrap'); s = (s - s.mean()) / s.std(); jpg(c * (1 + .24 * s)[..., None], 'field.jpg', 84)
field()
ground(512, 'soot.jpg', ['#3b3a37', '#4a4845', '#55524d', '#413f3b'], 31, .06)                          # 굴 벽: 그을음 앉은 콘크리트
def wall():                                   # 집 벽: 창 둘 · 문 하나 (가로 한 장 = 벽 한 면)
    im = Image.fromarray((np.array(hexs('#d2ccbe')[0])[None, None] * (1 + .05 * (noise(256, 5, 41) - .5) - .10 * np.linspace(0, 1, 256)[:, None] ** 3)[..., None]).astype(np.uint8)); d = ImageDraw.Draw(im)
    for x0, x1, y0, y1 in ((26, 84, 78, 158), (172, 230, 78, 158), (108, 146, 76, 250)):
        d.rectangle((x0 - 4, y0 - 4, x1 + 4, y1 + 4), fill=(150, 146, 138)); d.rectangle((x0, y0, x1, y1), fill=(62, 70, 74)); d.line(((x0 + x1) / 2, y0, (x0 + x1) / 2, y1), fill=(150, 146, 138), width=4)
    d.rectangle((0, 238, 255, 255), fill=(120, 114, 106)); jpg(np.asarray(im), 'wall.jpg')
wall()
def facades():                                 # 건물 벽: 가로 4 칸 (3.2 m) × 세로 4 층 (3 m) · 이음매 없이 되풀이 · 밝은 회색으로 그려 벽 색을 곱함
    S = 64; W = 4 * S
    for n, sd in (('apt', 1), ('flat', 2), ('office', 3), ('shed', 4)):
        r = np.random.default_rng(sd); a = np.full((W, W, 3), 226.) + (noise(W, 9, sd)[..., None] - .5) * 26 + r.normal(0, 3, (W, W, 1))
        def box(x0, y0, x1, y1, c): a[y0:y1, x0:x1] = np.array(c) + r.normal(0, 3, (y1 - y0, x1 - x0, 1))
        if n == 'shed':                        # 골판 벽 + 높은 띠창
            a *= (.9 + .1 * np.sign(np.sin(np.arange(W) * 2 * np.pi / 16)))[None, :, None]; box(0, 14, W, 30, (74, 82, 86)); [box(x, 14, x + 3, 30, (170, 170, 166)) for x in range(0, W, 32)]
        else:
            for f in range(4):
                y = f * S; box(0, y, W, y + 4, (176, 174, 168))                                   # 층 사이 띠
                for b in range(4):
                    x = b * S; k = r.random(); g = np.array((58, 66, 72)) * (.8 + .5 * r.random()); g = np.array((196, 178, 132)) if k < .07 else np.array((128, 144, 154)) if k < .24 else g      # 불 켠 창 조금 · 하늘 비친 창
                    if n == 'apt': box(x + 3, y + 12, x + 61, y + 40, g); box(x + 31, y + 12, x + 33, y + 40, (190, 190, 186)); box(x + 1, y + 40, x + 63, y + 56, (206, 204, 198)); [box(x + q, y + 42, x + q + 1, y + 55, (150, 150, 146)) for q in range(5, 62, 6)]; box(x, y + 4, x + 3, y + 64, (188, 186, 180)); box(x + 3, y + 8, x + 61, y + 12, (120, 119, 115))
                    elif n == 'flat': box(x + 12, y + 16, x + 52, y + 44, (196, 194, 188)); box(x + 14, y + 18, x + 50, y + 42, g); box(x + 31, y + 18, x + 33, y + 42, (190, 190, 186)); box(x + 10, y + 44, x + 54, y + 47, (150, 148, 142))
                    else: box(x, y + 14, x + 64, y + 46, g); [box(x + q, y + 14, x + q + 2, y + 46, (168, 170, 170)) for q in (0, 21, 42)]
        jpg(a, f'fc_{n}.jpg', 80)
def road():                                    # 찻길 한 장: 가로 = 길 폭 · 세로 = 8 m (노란 가운뎃줄 · 흰 가장자리 줄)
    a = np.full((128, 128, 3), 96.) + (noise(128, 5, 9)[..., None] - .5) * 22 + np.random.default_rng(9).normal(0, 6, (128, 128, 1)); a[:, 62:65] = (176, 150, 72); a[:, 5:7] = a[:, 121:123] = (186, 184, 178); jpg(a, 'road.jpg', 85)
def roof():                                   # 골 슬레이트 · 기와: 세로 골 + 가로 이음
    x = np.arange(256); g = (.86 + .14 * np.sin(x * 2 * np.pi / 16))[None, :] * np.where((np.arange(256) % 64) < 3, .72, 1)[:, None] * (1 + .22 * (noise(256, 9, 51) - .5)); jpg(np.repeat((g * 205)[..., None], 3, 2), 'roof.jpg')
roof()
def paper():                                  # 출발 전 메뉴: 바랜 종이에 그린 노선도 · 역 점 · 도장 단추
    r = np.random.default_rng(61); w, h = 1200, 660; f = nd.gaussian_filter(r.random((h, w)), 1.1); f = (f - f.mean()) / f.std(); c = nd.gaussian_filter(r.random((h, w)), 90); c = (c - c.min()) / (c.max() - c.min()); y, x = np.mgrid[:h, :w]
    a = np.array(hexs('#e4d9bd')[0])[None, None] * (1 + .012 * f + .06 * (c - .5))[..., None]; edge = np.minimum.reduce([x, y, w - 1 - x, h - 1 - y]) + 7 * nd.gaussian_filter(r.random((h, w)), 6) / .5; a *= (1 - .16 * np.exp(-edge / 26))[..., None]
    for k in (w // 3, 2 * w // 3): a *= (1 - .09 * np.exp(-np.abs(x - k) / 2.2) + .035 * np.exp(-np.abs(x - k - 5) / 4))[..., None]       # 접은 자국
    a *= (1 - .08 * np.exp(-np.abs(y - h // 2) / 2.2) + .03 * np.exp(-np.abs(y - h // 2 - 5) / 4))[..., None]; o = np.dstack([a, np.where(edge > 6.5, 255, 0)]); im = Image.fromarray(np.clip(o, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im); ink = (92, 74, 58, 255)
    d.rectangle((26, 24, w - 27, h - 25), outline=ink, width=2); d.rectangle((31, 29, w - 32, h - 30), outline=ink, width=1); d.line((32, 104, w - 33, 104), fill=ink, width=2); d.line((32, 560, w - 33, 560), fill=ink, width=2)
    im = im.resize((w * 2, h * 2), Image.LANCZOS); d = ImageDraw.Draw(im); X = lambda x, y: (1200 + x * 2, 660 - y * 2)
    # 노선도 (lib/stage.jbl 의 sx · sy 와 같은 자리): ㄹ 자 세 줄 · 통리 ~ 도계는 옛 황지본선의 갈지자
    def line(p, c, w_):
        q = [X(*v) for v in p]; d.line(q, fill=c, width=w_, joint='curve'); [d.ellipse((x - w_ / 2, y - w_ / 2, x + w_ / 2, y + w_ / 2), fill=c) for x, y in q]
    arc = lambda x, y0, y1, s: [(x + s * 46 * np.sin(t), y0 + (y1 - y0) * (1 - np.cos(t)) / 2) for t in np.linspace(0, np.pi, 40)]
    for k_ in range(5):                        # 정동진 앞바다의 물결
        for x0 in range(250 + k_ % 2 * 22, 540, 44): t = np.linspace(0, 1, 12); line([(x0 + 30 * v, -188 - k_ * 9 + 2.6 * np.sin(v * 2 * np.pi)) for v in t], (126, 158, 166, 255), 3)
    g_ = (158, 146, 126, 255); [line(p, g_, 7) for p in ([(-490, 158), (-528, 184)], [(98, 8), (98, 40)], [(0, -142), (30, -108)])]
    A = [(-490, 158), (490, 158)] + arc(490, 158, 8, 1) + [(-98, 8)]; B = [(-98, 8), (-196, 8), (-250, 8), (-296, 38), (-424, 38)]; B2 = [(-350, 38), (-332, 34), (-312, -18), (-296, -22), (-262, -22)]; B3 = [(-262, -22), (-490, -22)]; C = arc(-490, -22, -142, -1) + [(490, -142)]
    for w_, ca, cb in ((22, (240, 230, 206, 255), (240, 230, 206, 255)), (13, (45, 84, 134, 255), (158, 62, 48, 255))): line(A, ca, w_); line(C, ca, w_); [line(p, cb, w_) for p in (B, B2, B3)]
    im.save(os.path.join(P, 'images', 'routemap.png'))
    def dot(n, f):
        q = Image.new('RGBA', (272, 272), (0, 0, 0, 0)); e = ImageDraw.Draw(q); c = lambda r, k: e.ellipse((136 - r, 136 - r, 136 + r, 136 + r), fill=k); f(c); q.resize((68, 68), Image.LANCZOS).save(os.path.join(P, 'images', n))
    cr, ik = (247, 241, 224, 255), (58, 46, 36, 255)
    dot('dot_on.png', lambda c: (c(92, ik), c(80, cr), c(62, (190, 52, 40, 255)))); dot('dot_off.png', lambda c: (c(56, ik), c(42, cr))); dot('dot_end.png', lambda c: (c(112, ik), c(98, cr), c(76, ik), c(60, (190, 52, 40, 255)))); dot('dot_here.png', lambda c: (c(130, (226, 164, 40, 255)), c(100, ik), c(86, cr), c(60, (45, 84, 134, 255))))
    def card(n, W, H, base, draw):                                 # 오려 붙인 종이 조각 + 그림자
        q = Image.new('RGBA', (W * 3, H * 3), (0, 0, 0, 0)); e = ImageDraw.Draw(q); e.rounded_rectangle((9, 12, W * 3 - 4, H * 3 - 2), 14, fill=(60, 45, 30, 70)); e.rounded_rectangle((4, 4, W * 3 - 10, H * 3 - 10), 14, fill=base); draw(e, W * 3 - 6, H * 3 - 6); q.resize((W * 2, H * 2), Image.LANCZOS).save(os.path.join(P, 'images', n))
    card('btn.png', 190, 52, (236, 226, 201, 255), lambda e, W, H: e.rounded_rectangle((14, 14, W - 20, H - 20), 10, outline=(120, 100, 78, 255), width=4))
    card('go.png', 230, 60, (166, 52, 44, 255), lambda e, W, H: e.rounded_rectangle((14, 14, W - 20, H - 20), 10, outline=(240, 226, 204, 255), width=5))
paper(); print(sorted(os.listdir(os.path.join(P, 'terra'))))
facades(); road()

# ── 기관차 글자판: 흰 바탕에 파란 KORAIL · 검은 바탕에 흰 차 번호
def livery():
    from PIL import Image, ImageDraw, ImageFont
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'images'); F = '/usr/share/fonts/truetype/liberation/LiberationSans-Bold%s.ttf'
    def card(n, t, size, bg, fg, font, frame=None):
        im = Image.new('RGB', size, bg); d = ImageDraw.Draw(im); k = 10; b = (0, 0, 9e9, 9e9)
        while b[2] - b[0] < size[0] * .86 and b[3] - b[1] < size[1] * .72 or k == 10: k += 2; b = d.textbbox((0, 0), t, font=ImageFont.truetype(font, k))
        d.text(((size[0] - b[2] - b[0]) / 2, (size[1] - b[3] - b[1]) / 2), t, font=ImageFont.truetype(font, k), fill=fg); im.save(os.path.join(out, n))
    card('korail.png', 'KORAIL', (512, 128), '#e0ded6', '#1f4f9c', F % 'Italic'); card('num7421.png', '7421', (128, 52), '#141517', '#ecebe4', F % '')
    # 행선판: 흰 판 · 파란 테두리 · 영주 ↔ 강릉 (fonts/korail_b.ttf 가 있으면 코레일체 · 없으면 시스템 한글 글꼴)
    kf = os.path.join(out, '..', 'fonts', 'korail_b.ttf'); kf = kf if os.path.exists(kf) else '/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc'
    im = Image.new('RGB', (640, 160), '#f1efe7'); d = ImageDraw.Draw(im); d.rectangle((5, 5, 634, 154), outline='#1f4f9c', width=7); f = ImageFont.truetype(kf, 104)
    for t, x in (('영주', 155), ('강릉', 485)): b = d.textbbox((0, 0), t, font=f); d.text((x - (b[0] + b[2]) / 2, 80 - (b[1] + b[3]) / 2), t, font=f, fill='#16181b')
    d.line((285, 80, 355, 80), fill='#c8202e', width=11); d.polygon([(268, 80), (298, 58), (298, 102)], fill='#c8202e'); d.polygon([(372, 80), (342, 58), (342, 102)], fill='#c8202e'); im.save(os.path.join(out, 'dest.png'))
livery()
def sun():                                    # 해: 눈부신 원반 + 넓은 빛무리 + 옅은 빛살 (tra.setSun 의 그림 · 한 장 = 지름 44 도)
    n = 512; g = (np.arange(n) - n / 2 + .5) / (n / 2); x, y = np.meshgrid(g, g); r = np.hypot(x, y); t = np.arctan2(y, x)
    ray = sum(np.cos(t * k + p) for k, p in ((7, .4), (11, 1.9), (17, 4.1))) / 3; a = np.exp(-(r / .05) ** 4) + .62 * np.exp(-r / .085) + .30 * np.exp(-r / .26) * (1 + .28 * ray); a = np.clip(a, 0, 1) * np.clip((1 - r) / .35, 0, 1)
    w = np.clip(np.exp(-r / .16), 0, 1)[..., None]; c = np.array([255, 226, 176.]) * (1 - w) + np.array([255, 251, 238.]) * w; Image.fromarray(np.dstack([c, a * 255]).astype(np.uint8)).save(os.path.join(P, 'images', 'sun.png'))
sun()
def crop():                                   # 논밭: 30 cm 줄뿌림 + 포기 얼룩 (한 장 = 24 m · 밝은 회색으로 그려 작물 색을 곱함)
    n = 1024; r = np.random.default_rng(61); y = np.arange(n)[:, None] / n * 80 * 2 * np.pi; w = (noise(n, 24, 62) - .5) * 3
    a = 200 + 26 * np.sin(y + w) + (noise(n, 60, 63) - .5) * 60 + (noise(n, 3, 64) - .5) * 90; a = np.clip(a, 90, 255); jpg(np.dstack([a, a, a * .93]), 'crop.jpg', 82)
crop()
