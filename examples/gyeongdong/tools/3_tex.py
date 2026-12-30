#!/usr/bin/env python3
"""3 단계 — 굴 · 지하역 그림과 역명판  (python3 tools/3_tex.py · 글꼴 build/pret = Pretendard (OFL))"""
from layout import *; import scipy.ndimage as nd; from PIL import Image, ImageDraw, ImageFont
O = R + '/images/'; rng = np.random.default_rng(3); F = lambda w, s: ImageFont.truetype(f'{B}pret/Pretendard-{w}.otf', s)
def nz(h, w, sy, sx, seed): a = nd.gaussian_filter(np.random.default_rng(seed).normal(size=(h, w)), (sy, sx), mode='wrap'); return a / a.std()
def sv(n, a, q=88): Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).convert('RGB').save(O + n, quality=q)
# 굴 벽 반쪽: 가로 10 m · 세로 = 바닥에서 꼭대기까지 8.6 m (118 px/m) — 등불이 번진 밝기를 그림에 구워 둠
W, Hh = 1200, 1020; pm = Hh / 8.6; yy, xx = np.mgrid[0:Hh, 0:W]; up = (Hh - yy) / pm
def tube(name, seed, warm):
    g = 150 + 9 * nz(Hh, W, 60, 60, seed) + 5 * nz(Hh, W, 90, 6, seed + 1) + 3 * nz(Hh, W, 1, 1, seed + 2) - 22 * np.clip(nz(Hh, W, 150, 5, seed + 3) - 1.5, 0, 1.2); g[:, :3] -= 40; g[:, W // 2:W // 2 + 2] -= 22
    im = Image.fromarray(np.clip(g, 0, 255).astype(np.uint8)).convert('RGB'); d = ImageDraw.Draw(im); Y = lambda h: Hh - h * pm
    for h, r, c in ((1.62, 6, (46, 47, 50)), (1.78, 5, (58, 56, 52)), (1.94, 6, (40, 42, 46)), (2.10, 4, (120, 60, 40)), (2.24, 5, (50, 52, 54)), (.72, 9, (142, 60, 50))): d.rectangle((0, Y(h) - r, W, Y(h) + r), fill=c); d.line((0, Y(h) - r, W, Y(h) - r), fill=tuple(min(255, q + 46) for q in c), width=2)      # 케이블 · 소화수관
    for i in range(8): x = 75 + i * 150; d.rectangle((x - 5, Y(2.36), x + 5, Y(1.5)), fill=(98, 100, 102))
    d.rectangle((560, Y(1.35), 640, Y(.95)), fill=(170, 172, 168)); d.rectangle((566, Y(1.31), 634, Y(.99)), outline=(110, 112, 110), width=2)
    a = np.asarray(im).astype(float); lx = np.minimum(xx / 120, 10 - xx / 120); L = .20 + 1.05 * np.exp(-((lx / 1.9) ** 2 + ((up - 3.25) / 1.25) ** 2)) + .5 * np.exp(-((lx / 4.) ** 2 + ((up - 2.9) / 2.6) ** 2)); L *= np.clip(1.15 - up / 11, .3, 1.1); a = a * L[..., None] * warm
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im); return im
t = tube('t', 11, np.array([1.02, .98, .9])); d = ImageDraw.Draw(t); hY = Hh - 3.25 * pm
for x0 in (0, W): d.rounded_rectangle((x0 - 74, hY - 11, x0 + 74, hY + 11), 6, fill=(255, 250, 232))
t.save(O + 'tube.jpg', quality=88)
# 콘크리트 도상 (10 m × 2.6 m): 침목 자리 16 · 레일 체결구
a = 118 + 8 * nz(300, 1200, 30, 30, 5) + 5 * nz(300, 1200, 1, 1, 6) - 16 * np.exp(-((np.mgrid[0:300, 0:1200][0] - 150) / 46.) ** 2); im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).convert('RGB'); d = ImageDraw.Draw(im); q = 300 / 2.6
for i in range(16):
    x = 37.5 + i * 75
    for s in (-1, 1): y = 150 + s * .7175 * q; d.rectangle((x - 17, y - 36, x + 17, y + 36), fill=(138, 137, 131)); d.rectangle((x - 17, y - 36, x + 17, y + 36), outline=(78, 76, 72)); d.rectangle((x - 9, y - 17, x + 9, y + 17), fill=(60, 48, 40)); d.ellipse((x - 5, y - 27, x + 5, y - 18), fill=(84, 66, 52)); d.ellipse((x - 5, y + 18, x + 5, y + 27), fill=(84, 66, 52))
im.save(O + 'slab.jpg', quality=90)
sv('tfloor.jpg', np.repeat((92 + 9 * nz(512, 512, 40, 40, 7) + 5 * nz(512, 512, 1, 1, 8))[..., None], 3, 2))
# 역 벽 타일 (4 m × 4 m · 40 × 20 cm)
h = 768; a = np.full((h, h, 3), 226.); r = np.random.default_rng(9)
for j in range(20):
    for i in range(10): y0, y1, x0, x1 = [int(v) for v in (j * h / 20, (j + 1) * h / 20, i * h / 10, (i + 1) * h / 10)]; a[y0:y1, x0:x1] += r.normal(0, 3.2); a[y0:y0 + 2, x0:x1] = 178; a[y0:y1, x0:x0 + 2] = 178
sv('tile.jpg', a + 3 * nz(h, h, 60, 60, 10)[..., None])
# 승강장 바닥 (2.4 m · 60 cm 판돌) · 노란 점자 블록 띠 (0.3 × 0.3)
a = np.zeros((768, 768, 3)); b = nz(768, 768, .8, .8, 12)
for j in range(4):
    for i in range(4): a[j * 192:j * 192 + 192, i * 192:i * 192 + 192] = np.array([172, 170, 166]) + r.normal(0, 5); a[j * 192:j * 192 + 2, i * 192:i * 192 + 192] -= 34; a[j * 192:j * 192 + 192, i * 192:i * 192 + 2] -= 34
sv('stone.jpg', a + 8 * b[..., None] - 26 * (b > 2)[..., None])
im = Image.new('RGB', (128, 128), (222, 172, 40)); d = ImageDraw.Draw(im); [d.ellipse((x * 21 + 5, y * 21 + 5, x * 21 + 17, y * 21 + 17), fill=(240, 196, 66), outline=(168, 124, 22)) for x in range(6) for y in range(6)]; T_ = Image.new('RGB', (1024, 1024)); [T_.paste(im, (x * 128, y * 128)) for x in range(8) for y in range(8)]; T_.save(O + 'dots.jpg', quality=88)      # 2.4 m = 8 장
# 천장 (2.4 m): 흰 금속판 · 등은 따로
a = np.full((256, 256, 3), 214.); a[::32] = 168; a[:, ::128] = 176; sv('ceil.jpg', a + 2 * nz(256, 256, 20, 20, 14)[..., None])
# 스크린도어 위 판: 노선 띠 + 화살 (역마다 다른 역명판과 별개) · 비상구 · 출구 안내
CI = (0, 84, 166); GR = (143, 212, 0)
def text(d, xy, s, f, c, a='mm'): d.text(xy, s, font=f, fill=c, anchor=a)
for i, s in enumerate(ST):
    n, e = s[0], s[1]; L = ST[13] if i == MAIN else ST[i - 1] if i else None; Q = ST[i + 1] if i not in (MAIN - 1, len(ST) - 1) else None; no = str(101 + i) if i < MAIN else 'O' + str(i - MAIN + 1)
    im = Image.new('RGB', (1280, 320), (250, 250, 248)); d = ImageDraw.Draw(im); d.rectangle((0, 226, 1280, 262), fill=GR); d.ellipse((600, 204, 680, 284), fill='white', outline=(60, 110, 0), width=8); text(d, (640, 244), no, F('Bold', 28), (40, 60, 20)); text(d, (640, 78), n, F('ExtraBold', 104 if len(n) < 5 else 88), (20, 24, 30)); text(d, (640, 170), e, F('SemiBold', 40), (70, 76, 84))
    if L: text(d, (36, 180), '◀ ' + L[0], F('SemiBold', 40), (90, 96, 104), 'lm')
    if Q: text(d, (1244, 180), Q[0] + ' ▶', F('SemiBold', 40), (20, 24, 30), 'rm')
    text(d, (36, 292), '경동선  Gyeongdong Line' if i < MAIN else '오포지선  Opo Branch', F('Medium', 24), (110, 116, 122), 'lm'); im.save(f'{O}sign/n{i + 1}.jpg', quality=90)
im = Image.new('RGB', (1024, 128), (24, 40, 66)); d = ImageDraw.Draw(im); text(d, (60, 64), '나가는 곳', F('Bold', 60), (255, 214, 40), 'lm'); text(d, (330, 68), 'Exit', F('SemiBold', 46), (255, 255, 255), 'lm'); text(d, (980, 64), '↑ 1 · 2 · 3 · 4', F('Bold', 50), (255, 214, 40), 'rm'); im.save(O + 'sign/exit.jpg', quality=90)
im = Image.new('RGB', (1024, 96), (236, 238, 238)); d = ImageDraw.Draw(im); d.rectangle((0, 70, 1024, 96), fill=GR); text(d, (40, 36), '타는 곳', F('Bold', 44), (20, 30, 40), 'lm'); text(d, (984, 36), '발빠짐 주의  Mind the gap', F('Medium', 34), (60, 70, 80), 'rm'); im.save(O + 'sign/psd.jpg', quality=90)
print('그림', len(os.listdir(O)), len(os.listdir(O + 'sign')))
