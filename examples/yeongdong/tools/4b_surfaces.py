#!/usr/bin/env python3
"""4b 단계 — 눈 가까이 보이는 재질 그림 (바탕 · 요철 · 거칠기)   (python3 tools/4b_surfaces.py · 필요: numpy scipy pillow)
  images/pbr/*.jpg 로 쓰고 모델들이 한 장을 함께 씀 · 바탕은 거의 흰 회색 = 모델의 색을 곱해 씀 · 모두 이음매 없음"""
import os, numpy as np, scipy.ndimage as nd
from scipy.spatial import cKDTree
from PIL import Image, ImageDraw, ImageFont
P = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); O = os.path.join(P, 'images', 'pbr'); os.makedirs(O, exist_ok=True)
def nz(n, sx, sy=None, seed=0):
    a = nd.gaussian_filter(np.random.default_rng(seed).normal(size=(n, n)), (sy or sx, sx), mode='wrap'); return a / a.std()
def put(name, a, h=None, k=1., rough=None, q=86):          # a = 바탕 · h = 높이 (픽셀) → 요철 · rough = 거칠기 0 ~ 1
    a = np.asarray(a, float); a = np.repeat(a[..., None], 3, 2) if a.ndim == 2 else a; Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(f'{O}/{name}.jpg', quality=q, subsampling=0)
    if h is not None:
        gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * k / 2; gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * k / 2; v = np.stack([-gx, gy, np.ones_like(h)], 2); v /= np.linalg.norm(v, axis=2, keepdims=True); Image.fromarray(((v * .5 + .5) * 255).round().astype(np.uint8)).save(f'{O}/{name}_n.jpg', quality=90, subsampling=0)
    if rough is not None: r = np.clip(rough, .04, 1) * 255; z = np.zeros_like(r); Image.fromarray(np.stack([z + 255, r, z], 2).astype(np.uint8)).save(f'{O}/{name}_r.jpg', quality=82)
N = 512; Y, X = np.mgrid[0:N, 0:N]; tint = lambda g, c: g[..., None] * np.array(c)
# 벽 · 천장 판 (1.6 m): 엷은 얼룩 + 세로로 흐른 때
m = 236 + 5 * nz(N, 60, seed=1) + 3 * nz(N, 3, 120, 2) + 1.6 * nz(N, 1, seed=3) - 14 * np.clip(nz(N, 9, 60, 4) - 1.6, 0, 1); put('wall', m, nz(N, 2.2, seed=5) * .5, .25, .52 + .06 * nz(N, 30, seed=6))
# 도장한 철판 (1.6 m): 잔물결 + 튄 자국
m = 240 + 4 * nz(N, 50, seed=7) + 4 * nz(N, 2, 90, 8) - 26 * np.clip(nz(N, 1.4, seed=9) - 2.9, 0, 1); put('paint', m, nz(N, 26, seed=10) * 3, .22, .4 + .07 * nz(N, 24, seed=11) + .1 * np.clip(nz(N, 2, 70, 12) - 1, 0, 1))
# 바닥재 (1.2 m): 알갱이 무늬 + 신발 자국
s = nz(N, .9, seed=13); m = 214 + 5 * nz(N, 46, seed=14) + 16 * (s > 1.5) - 26 * (s < -1.45); im = Image.new('L', (N, N), 0); d = ImageDraw.Draw(im); r = np.random.default_rng(15)
for _ in range(90): x, y, a, l = r.integers(0, N), r.integers(0, N), r.normal(np.pi / 2, .5), r.uniform(10, 60); d.line((x, y, x + l * np.cos(a), y + l * np.sin(a)), fill=int(r.integers(30, 90)), width=1)
sc = nd.gaussian_filter(np.asarray(im, float), .7); put('floor', m - sc * .32, nz(N, 1.1, seed=16), .16, .46 + .1 * nz(N, 34, seed=17) + sc / 500)
# 좌석 천 (0.5 m): 짠 올 + 작은 마름모 무늬
w = np.sin(X * np.pi / 2) * np.sin(Y * np.pi / 2 + (X // 2 % 2) * np.pi); c = 32; u, v = (X % c) - c / 2, (Y % c) - c / 2; di = np.abs(u) + np.abs(v); pat = 34 * (np.abs(di - 9) < 1.6) + 48 * (di < 3) - 20 * (np.abs(di - 15) < 1)
put('cloth', 200 + pat + 9 * nz(N, 1, seed=18) + 7 * nz(N, 40, seed=19) + 5 * w, w + .5 * nz(N, 1, seed=20) + .5 * (di < 3), .5)
# 무늬 없는 천 (0.4 m): 머리 덮개 · 커튼
put('linen', 232 + 6 * nz(N, 1.1, seed=21) + 5 * nz(N, 50, seed=22) + 4 * w, w + .4 * nz(N, 1, seed=23), .4)
# 결 있는 금속 (0.5 m)
b = nz(N, 60, .7, 24); put('metal', 226 + 8 * b + 5 * nz(N, 40, seed=25), b, .07, .34 + .05 * b + .05 * nz(N, 26, seed=26))
# 가죽 · 고무 결 (0.3 m)
g = nd.gaussian_filter(np.abs(nz(N, 4, seed=27)), 1, mode='wrap'); put('skin', 216 + 18 * np.clip(g, 0, 1.2), np.clip(g, 0, .8) * 3, .6)
# 나뭇결 판 (1.2 m)
t = nz(N, 5, 160, 28) + .5 * nz(N, 1.2, 60, 29); put('wood', 214 + 13 * t + 4 * nz(N, 60, seed=30), t, .1, .42 + .04 * t)
# 콘크리트 (2 m): 얼룩 · 기포 구멍 · 물 흐른 자국
p = nz(N, 1.5, seed=31); hole = np.clip(p - 2.5, 0, 1.2); m = 214 + 11 * nz(N, 55, seed=32) + 6 * nz(N, 8, seed=33) + 5 * nz(N, .8, seed=34) + 7 * nz(N, 7, 130, 35) - 62 * hole; put('conc', m, .7 * nz(N, 1.2, seed=36) + .8 * nz(N, 6, seed=37) - 5 * hole, .45, .9 + .04 * nz(N, 20, seed=38))
# 자갈 (3.5 m · 돌 3 ~ 8 cm): 각진 돌 (면 열 개로 깎은 볼록한 덩이) 을 실제로 겹겹이 쌓아 가장 위의 돌만 남김 → 높이 · 틈의 그늘 · 돌마다 다른 색
r = np.random.default_rng(39); M = 1024; hz = np.full((M, M), -30.); sid = np.zeros((M, M), int); nS = 19000; yy, xx = np.mgrid[0:M, 0:M]; hue = r.random(nS); sh = r.normal(0, 1, nS)
C = np.array([[166, 163, 158], [178, 173, 163], [150, 151, 153], [156, 144, 131], [124, 122, 121]])[np.searchsorted([.42, .66, .86, .95], hue)] * (1 + .1 * sh[:, None])
for k in range(nS):
    R = r.uniform(5, 11.5) if k % 5 else r.uniform(3, 5); cx, cy = r.random(2) * M; w = int(R * 1.5) + 1; ix, iy = np.arange(int(cx) - w, int(cx) + w + 1), np.arange(int(cy) - w, int(cy) + w + 1); u, v = np.meshgrid(ix - cx, iy - cy); an = np.arange(9) * 2 * np.pi / 9 + r.uniform(-.3, .3, 9); el = r.uniform(.12, .75, 9)
    d_ = R * r.uniform(.72, 1.05, 9); pl = np.min([(d_[m] - u * np.cos(an[m]) - v * np.sin(an[m])) / np.tan(el[m] + .12) for m in range(9)], 0); tx, ty = r.normal(0, .28, 2); h_ = np.minimum(pl, R * r.uniform(.35, .7) + tx * u + ty * v) + r.uniform(-4, 4) - 9 * (k < nS * .5); t_ = np.ix_(iy % M, ix % M); ok = (pl > 0) & (h_ > hz[t_]); hz[t_] = np.where(ok, h_, hz[t_]); sid[t_] = np.where(ok, k, sid[t_])
hz = np.maximum(hz, -12); ao = np.clip(.70 + .05 * (hz - nd.gaussian_filter(hz, 7, mode='wrap')), .3, 1.1) * np.clip(.8 + .05 * (hz - nd.gaussian_filter(hz, 2.5, mode='wrap')) * 2, .5, 1.12)
a = C[sid] * ao[..., None] * (1 + .06 * nz(M, 1, seed=42) + .04 * nz(M, 5, seed=43))[..., None]; a *= 119 / a.mean(); put('ballast', a, nd.gaussian_filter(hz, .6, mode='wrap') * 1.0, .5, q=86)
for x in ('', '_n'): a_ = np.asarray(Image.open(f'{O}/ballast{x}.jpg').resize((512, 512), Image.LANCZOS)); Image.fromarray(np.tile(a_, (4, 1, 1) if a_.ndim == 3 else (4, 1))).save(f'{O}/ballast5{x}.jpg', quality=78)      # 측선 띠: 길이로 네 장 = 14 m (그림 경계마다 쪼개지는 삼각형을 줄임)
# 선로 사이의 자갈 바닥 (10.5 m): 노반과 같은 자갈을 3 x 3 으로 깔고, 멀리서도 매끈해 보이지 않게 흙먼지 · 기름때 · 밟힌 자리의 큰 얼룩을 얹음. 땅의 겹에는 요철 그림이 없어 햇빛 음영을 그림에 넣음 · GT = 화면에서 잰 노반 빛깔에 맞춘 배율
GT = (.87, .885, .92); G = 2049; q = G // 3; im_ = lambda n: np.tile(np.asarray(Image.open(f'{O}/{n}.jpg').convert('RGB').resize((q, q), Image.LANCZOS)).astype(float), (3, 3, 1)); a, n_ = im_('ballast'), im_('ballast_n') / 127.5 - 1
m1, m2, m3 = nz(G, 95, seed=64), nz(G, 38, seed=65), nz(G, 14, seed=66)
a = a * (1 + .1 * m1 + .1 * m2 + .08 * m3)[..., None]; du = np.clip(.22 * m1 + .16 * nz(G, 30, seed=67) - .1, 0, .5)[..., None]; a = a * (1 - du) + np.array([140, 126, 106]) * (.75 + .25 * a / 119) * du; oil = np.clip(nz(G, 45, seed=68) * .3 + .12 * m3 - .38, 0, .5)[..., None]; a = a * (1 - oil) + np.array([62, 58, 55]) * oil
a = a / a.mean() * 119; o_ = lambda v, n: Image.fromarray(np.clip(v, 0, 255).astype(np.uint8)).resize((2048, 2048), Image.LANCZOS).save(n, quality=84)
_b = nd.gaussian_filter(a.mean(2), 55, mode='wrap'); a = a * ((_b.mean() / _b) ** .65)[..., None]; o_(a, f'{O}/gravel_c.jpg'); o_((n_ + 1) * 127.5, f'{O}/gravel_n.jpg')      # 자갈 면 (9 단계) 이 쓰는 그림 · 요철
o_(a * np.clip(1 + .9 * (n_[..., 0] * -.6 + n_[..., 1] * .6), .4, 1.6)[..., None] * GT, f'{P}/images/gravel.jpg')
# 강가 자갈 (7 m · 둥근 돌 8 ~ 40 cm 사이를 잔돌이 메움) → images/cobble.jpg · 숲 바닥 (5 m · 여름: 묵은 낙엽 위의 풀과 어린잎) → images/litter.jpg
def stones(n, seed, col, sd, k, gap):
    r = np.random.default_rng(seed); S = r.random((n, 2)) * M; e, j = cKDTree(S, boxsize=M).query(np.c_[xx.ravel(), yy.ravel()], k=2); e = (e[:, 1] - e[:, 0]).reshape(M, M); C = np.array(col) + r.normal(0, sd, n)[:, None] + r.normal(0, sd * .18, (n, 3)); return C[j[:, 0]].reshape(M, M, 3) * (gap + (1 - gap) * np.clip(e / k, 0, 1) ** .6)[..., None], e, r.random(n)[j[:, 0]].reshape(M, M)
a, _, _ = stones(16000, 71, (158, 153, 144), 22, 3, .45); b, e, u = stones(900, 72, (182, 178, 170), 20, 15, .55); w = np.clip((e - 5) / 2, 0, 1) * (u > .3); a = a * (1 - w[..., None]) + b * w[..., None] * (1 + .04 * nz(M, 2, seed=73))[..., None]; Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(f'{P}/images/cobble.jpg', quality=86)
a, _, _ = stones(9000, 74, (88, 86, 58), 15, 3, .45); b, e, u = stones(5200, 75, (92, 108, 60), 18, 5, .6); w = np.clip((e - 1.5) / 2, 0, 1) * (u > .45); a = a * (1 - w[..., None]) + b * w[..., None]; g = np.clip(nz(M, 26, seed=76) * .35 + .3, 0, .7)[..., None]; a = a * (1 - g) + np.array([80, 98, 52]) * (1 + .12 * nz(M, 1.4, seed=77))[..., None] * g; Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(f'{P}/images/litter.jpg', quality=86)
# 보도블록 (2.4 m = 30 cm 여덟 장): 장마다 밝기가 조금씩 · 줄눈 · 물때
n = 1024; y, x = np.mgrid[0:n, 0:n]; c = n / 8; gx, gy = x % c, y % c; ed = np.minimum(np.minimum(gx, c - 1 - gx), np.minimum(gy, c - 1 - gy)); tone = np.random.default_rng(45).normal(0, 9, (8, 8))[(y // c).astype(int), (x // c).astype(int)]; j_ = np.clip(1 - ed / 2.6, 0, 1)
g = nz(n, .8, seed=47); chip = np.clip(nz(n, 2.2, seed=54) - 2.1, 0, 1)      # 굵은 모래알 · 패인 자국 (가까이서 또렷하게)
put('pave', 204 + tone + 7 * nz(n, 72, seed=46) + 13 * g + 6 * nz(n, 3, seed=55) - 95 * j_ - 60 * chip - 14 * np.clip(nz(n, 32, seed=48) - 1.2, 0, 1.4), np.clip(ed / 4, 0, 1) * 6 + .9 * g + .8 * nz(n, 3, seed=49) - 4 * chip + tone / 20, .5, .84 + .06 * nz(n, 60, seed=50))
# 점자블록 (30 cm 한 장 · 돌기 6 × 6)
n = 256; y, x = np.mgrid[0:n, 0:n]; k = n / 6; rr = np.hypot(x % k - k / 2, y % k - k / 2); h = np.clip((k * .34 - rr) / 5, 0, 1); ed = np.minimum(np.minimum(x, n - 1 - x), np.minimum(y, n - 1 - y)); put('dots', 218 + 20 * h + 5 * nz(n, 1, seed=51) + 6 * nz(n, 30, seed=52) - 90 * np.clip(1 - ed / 3, 0, 1) - 22 * (np.abs(rr - k * .37) < 2), h * 7, .5)
for f in ('dots', 'dots_n'): q = np.asarray(Image.open(f'{O}/{f}.jpg').resize((128, 128), Image.LANCZOS)); Image.fromarray(np.tile(q, (4, 1, 1))).save(f'{O}/{f}.jpg', quality=88)      # 세로로 네 장 (1.2 m)
# 냉난방 창살 (0.4 m · 가로 살 20 줄)
s = (Y % 25.6) / 25.6; f = np.clip(np.minimum(s, 1 - s) * 9 - 1.6, 0, 1); rib = np.clip(1 - np.abs((X % 128) - 64) / 5, 0, 1); f = np.maximum(f, rib); put('grille', 40 + 190 * f + 4 * nz(N, 2, seed=53), f * 9, .5)
# 녹슨 레일 옆면 (0.6 m)
put('rust', 196 + 20 * nz(N, 5, seed=54) + 12 * nz(N, 1, seed=55), nz(N, 1.4, seed=56) + nz(N, 6, seed=57), .4)
# ── 글씨와 그림이 있는 판 ──
kf = lambda b, s: ImageFont.truetype(next(f for f in (f'{P}/fonts/korail{"_b" if b else ""}.ttf', '/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc') if os.path.exists(f)), s)
def mid(d, x, y, t, f, c): d.text((x, y), t, font=f, fill=c, anchor='mm')
im = Image.new('RGB', (1024, 128), '#0b0a09'); d = ImageDraw.Draw(im); mid(d, 512, 62, '무궁화호   영주 ↔ 강릉'.replace('↔', '-'), kf(1, 78), '#ff8a2a'); a = np.asarray(im, float); yy, xx = np.mgrid[0:128, 0:1024]; a *= (((xx % 4) > 0) & ((yy % 4) > 0))[..., None]; put('led', a + 6)      # 끝벽 전광판 (점으로 찍힌 글씨)
im = Image.new('RGB', (512, 160), '#e9e6da'); d = ImageDraw.Draw(im); d.rectangle((0, 0, 511, 44), fill='#2a5aa0'); mid(d, 256, 23, '비상용 망치 · 소화기', kf(1, 30), '#ffffff'); mid(d, 256, 78, '비상시 유리창을 깨고 탈출하십시오', kf(0, 27), '#22262a'); mid(d, 256, 124, '금연  NO SMOKING', kf(1, 32), '#b3262b'); put('sign', np.asarray(im))
im = Image.new('RGB', (512, 724), '#f2efe4'); d = ImageDraw.Draw(im); d.rectangle((0, 0, 511, 120), fill='#1f4f9c'); mid(d, 256, 62, '영동선 노선 안내', kf(1, 52), '#ffffff')
for n_, t in enumerate(('영주', '봉화', '춘양', '분천', '승부', '석포', '철암', '통리', '도계', '신기', '동해', '묵호', '옥계', '정동진', '강릉')): y = 158 + n_ * 37; d.line((150, 158, 150, 676), fill='#c8202e', width=7); d.ellipse((140, y - 10, 160, y + 10), fill='#ffffff', outline='#22262a', width=3); d.text((186, y), t, font=kf(0, 27), fill='#22262a', anchor='lm')
put('map', np.asarray(im))
# 운전대 계기판 (1.2 × 0.36 m): 압력계 둘 · 속도계 · 전류계 · 표시등 · 스위치 줄
W, H = 1280, 384; im = Image.new('RGB', (W, H), '#3f4744'); d = ImageDraw.Draw(im); hh = Image.new('L', (W, H), 90); e_ = ImageDraw.Draw(hh)
for x, R, nm, top, val, red in ((150, 104, 'BP kg/cm²', 12, 5, 10), (390, 104, 'MR kg/cm²', 12, 9, 10), (650, 124, 'km/h', 180, 60, 150), (900, 96, 'A ×100', 18, 6, 15)):
    y = 160; d.ellipse((x - R - 12, y - R - 12, x + R + 12, y + R + 12), fill='#17191a'); d.ellipse((x - R, y - R, x + R, y + R), fill='#ece8da'); e_.ellipse((x - R - 12, y - R - 12, x + R + 12, y + R + 12), fill=190); e_.ellipse((x - R, y - R, x + R, y + R), fill=120)
    for i_ in range(31):
        a = np.radians(225 - 270 * i_ / 30); r0 = R * (.78 if i_ % 5 else .68); red_ = i_ / 30 >= red / top; d.line((x + r0 * np.cos(a), y - r0 * np.sin(a), x + R * .92 * np.cos(a), y - R * .92 * np.sin(a)), fill='#c02a22' if red_ else '#1c1d1e', width=5 if i_ % 5 == 0 else 2)
        if i_ % 5 == 0: mid(d, x + R * .5 * np.cos(a), y - R * .5 * np.sin(a), '%g' % (top * i_ / 30), kf(0, 19), '#1c1d1e')
    mid(d, x, y + R * .62, nm, kf(0, 17), '#1c1d1e'); a = np.radians(225 - 270 * val / top); d.line((x - 14 * np.cos(a), y + 14 * np.sin(a), x + R * .8 * np.cos(a), y - R * .8 * np.sin(a)), fill='#c02a22', width=6); d.ellipse((x - 9, y - 9, x + 9, y + 9), fill='#17191a')
for k_, (c_, t) in enumerate((('#38c06a', 'ATS'), ('#e6b53a', '공전'), ('#d63a30', '기관'), ('#38c06a', '충전'), ('#e6b53a', '제동'), ('#d63a30', '화재'))): x = 1050 + k_ % 3 * 78; y = 70 + k_ // 3 * 96; d.ellipse((x - 25, y - 25, x + 25, y + 25), fill='#17191a'); d.ellipse((x - 18, y - 18, x + 18, y + 18), fill=c_); e_.ellipse((x - 25, y - 25, x + 25, y + 25), fill=200); mid(d, x, y + 40, t, kf(0, 18), '#e8e6dc')
for k_ in range(13): x = 70 + k_ * 94; d.rounded_rectangle((x - 20, 306, x + 20, 366), 6, fill='#15171a'); d.rectangle((x - 9, 314, x + 9, 338), fill='#c9c6bb'); e_.rounded_rectangle((x - 20, 306, x + 20, 366), 6, fill=150); e_.rectangle((x - 9, 314, x + 9, 338), fill=235)
g = np.asarray(im, float) + 5 * np.random.default_rng(58).normal(size=(H, W, 1)); put('panel', g, nd.gaussian_filter(np.asarray(hh, float), 1.5) / 12, .5)
im = Image.new('RGB', (360, 512), '#f6f3e8'); d = ImageDraw.Draw(im); mid(d, 180, 34, '운전 시각표', kf(1, 32), '#22262a')      # 운전대의 시각표
for i_ in range(15): d.line((20, 68 + i_ * 29, 340, 68 + i_ * 29), fill='#8a877c', width=1)
for i_, t in enumerate(('영주', '봉화', '춘양', '분천', '승부', '석포', '철암', '백산', '통리', '도계', '신기', '동해', '정동진', '강릉')): d.text((34, 72 + i_ * 29), t, font=kf(0, 20), fill='#22262a'); d.line((210, 84 + i_ * 29, 300, 84 + i_ * 29), fill='#6d6a62', width=2)
put('sheet', np.asarray(im)); print('재질 그림', len(os.listdir(O)), '장 · %.1f MB' % (sum(os.path.getsize(f'{O}/{f}') for f in os.listdir(O)) / 1e6))
# 잔물결 (32 m · 바람결 쪽으로 조금 긴 물결 세 겹) → images/pbr/water_n.jpg · 비침을 누르는 그림 → water_r.png (빨강 = 하늘이 비치는 몫)
def ripple(n=1024):
    r = np.random.default_rng(91); fx, fy = np.fft.fftfreq(n, 1 / n), np.fft.fftfreq(n, 1 / n)[:, None]; k = np.hypot(fx, fy); a = np.arctan2(fy, fx); h = np.zeros((n, n))
    for k0, am, dr in ((14, 1., .5), (38, .55, .9), (95, .3, .2)): f = np.exp(-(np.log(np.maximum(k, .5) / k0) / .42) ** 2) * (.25 + np.cos(a - dr) ** 2) * np.exp(2j * np.pi * r.random((n, n))); f[0, 0] = 0; g = np.fft.ifft2(f).real; h += g / g.std() * am / k0
    f = np.exp(-(k / 3.2) ** 2) * np.exp(2j * np.pi * r.random((n, n))); c = np.fft.ifft2(f).real; h *= .25 + .75 * np.clip(.5 + .55 * c / c.std(), 0, 1.5); gx, gy = np.gradient(h, axis=1), np.gradient(h, axis=0); s = np.hypot(gx, gy).std() / .16; v = np.dstack([-gx / s, gy / s, np.ones((n, n))]); v /= np.linalg.norm(v, axis=2, keepdims=True); Image.fromarray(((v * .5 + .5) * 255).round().astype(np.uint8)).save(f'{P}/images/pbr/water_n.jpg', quality=88)
    Image.fromarray(np.full((8, 8, 3), (104, 255, 0), np.uint8)).save(f'{P}/images/pbr/water_r.png')
ripple()
def paddy(n=1536, w=300.):                                   # 먼 논: 한 장 300 m · 논배미 100 × 25 m 남짓 · 농로와 논둑 · 배미마다 벼 빛깔이 다르고 몇 곳은 물이 비침
    from PIL import ImageDraw
    r = np.random.default_rng(12); m = n / w; im = Image.new('RGB', (n, n), (116, 124, 78)); d = ImageDraw.Draw(im); C = ((72, 98, 48), (80, 106, 52), (66, 90, 46), (88, 110, 58), (78, 100, 56), (96, 112, 64), (112, 116, 74), (104, 124, 128))
    for i in range(3):
        y = 0.
        while y < w - 8:
            h = min(r.uniform(17, 36), w - y); h = w - y if w - y - h < 12 else h; x1 = i * 100 + 100; cut = i * 100 + r.choice([100, 100, 45, 60])
            for a, b in ((i * 100, cut), (cut, x1)):
                if b - a > 5: d.rectangle([(a + (2.6 if a == i * 100 else .7)) * m, (y + .8) * m, (b - .7) * m, (y + h - .8) * m], fill=C[r.choice(8, p=[.2, .2, .17, .14, .12, .08, .05, .04])])
            y += h
        d.rectangle([(i * 100) * m, 0, (i * 100 + 2) * m, n], fill=(150, 146, 128))
    d.rectangle([0, 0, n, 3 * m], fill=(150, 146, 128)); a = np.asarray(im).astype(float) * (1 + .05 * r.normal(size=(n, n, 1))); Image.fromarray(a.clip(0, 255).astype(np.uint8)).save(f'{P}/images/paddy.jpg', quality=88)
paddy()
