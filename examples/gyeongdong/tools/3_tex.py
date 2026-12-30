#!/usr/bin/env python3
"""3 단계 — 굴 · 지하역 그림과 역명판  (python3 tools/3_tex.py · 글꼴 build/pret = Pretendard (OFL))"""
from layout import *; import scipy.ndimage as nd; from PIL import Image, ImageDraw, ImageFont
O = R + '/images/'; rng = np.random.default_rng(3); KF = R + '/fonts/korail'; F = lambda w, s: ImageFont.truetype(KF + ('_b.ttf' if 'Bold' in w and w != 'SemiBold' else '.ttf'), s) if os.path.exists(KF + '.ttf') else ImageFont.truetype(f'{B}pret/Pretendard-{w}.otf', s)      # 코레일체 (배포 제한이 있어 저장소에는 없음 · fonts/ 에 넣으면 쓰임)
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
def slab():                                            # 지하 콘크리트 도상 (길이 10 m × 폭 3.5 m): 매끈한 현장 타설 콘크리트에 묻힌 침목 블록 · 체결구 · 5 m 신축 줄눈
    from scipy.ndimage import gaussian_filter as gf
    w, h = 2048, 716; k = h / 3.5; r = np.random.default_rng(12); n = lambda a, m: (lambda q: q / q.std())(gf(r.standard_normal((h, w)), a, mode='wrap')) * m; a = 150 + n(90, 5) + n(14, 3) + n(1, 3); y = np.abs(np.arange(h) / k - 1.75); a *= (1 - .16 * np.exp(-((y - .7525) / .22) ** 2) - .10 * np.exp(-((y - 1.75) / .12) ** 2))[:, None]
    im = Image.fromarray(np.clip(np.stack([a * 1.01, a, a * .955], -1), 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im)
    for x in (0, 1024): d.rectangle((x, 0, x + 4, h), fill=(74, 72, 68)); d.line((x + 5, 0, x + 5, h), fill=(176, 174, 166))
    for i in range(16):
        c = (i + .5) * w / 16
        for s in (-1, 1):
            m = (1.75 + s * .7525) * k; f = lambda x0, y0, x1, y1, q: d.rectangle((c + x0 * k, m + y0 * k, c + x1 * k, m + y1 * k), fill=q); f(-.155, -.36, .165, .37, (92, 89, 84)); f(-.15, -.36, .15, .36, (178, 176, 168)); f(-.15, -.36, .15, -.345, (204, 202, 194)); f(-.10, -.20, .115, .215, (70, 66, 62)); f(-.105, -.205, .10, .20, (96, 90, 84)); f(-.08, -.10, .08, .10, (58, 54, 52))
            for e in (-1, 1): f(-.06, e * .15 - .045, .07, e * .15 + .05, (44, 40, 38)); d.ellipse((c - .045 * k, m + (e * .15 - .045) * k, c + .045 * k, m + (e * .15 + .045) * k), fill=(132, 112, 92)); d.ellipse((c - .022 * k, m + (e * .15 - .022) * k, c + .022 * k, m + (e * .15 + .022) * k), fill=(176, 158, 136))
    return im
sv('slabp.jpg', np.repeat((148 + 7 * nz(512, 512, 40, 40, 31) + 3 * nz(512, 512, 8, 8, 32) + 3 * nz(512, 512, 1, 1, 33))[..., None], 3, 2) * np.array([1.01, 1., .955]))
im = slab(); im.save(O + 'slab.jpg', quality=90)
sv('road.jpg', np.repeat((118 + 6 * nz(512, 512, 60, 60, 21) + 4 * nz(512, 512, 8, 8, 22) + 9 * nz(512, 512, 1, 1, 23))[..., None], 3, 2) * np.array([1., 1., .985]))      # 아스팔트 (차선은 8_land 가 따로 그림)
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
sv('stone.jpg', np.tile(np.array(Image.fromarray(np.clip(a + 8 * b[..., None] - 26 * (b > 2)[..., None], 0, 255).astype(np.uint8)).resize((640, 640), 3)), (3, 3, 1)))      # 3 × 3 칸을 한 장에 (모델이 덜 쪼개짐)
im = Image.new('RGB', (128, 128), (222, 172, 40)); d = ImageDraw.Draw(im); [d.ellipse((x * 21 + 5, y * 21 + 5, x * 21 + 17, y * 21 + 17), fill=(240, 196, 66), outline=(168, 124, 22)) for x in range(6) for y in range(6)]; T_ = Image.new('RGB', (2048, 2048)); [T_.paste(im, (x * 128, y * 128)) for x in range(16) for y in range(16)]; T_.save(O + 'dots.jpg', quality=88)      # 2.4 m = 8 장
# 천장 (2.4 m): 흰 금속판 · 등은 따로
a = np.full((256, 256, 3), 214.); a[::32] = 168; a[:, ::128] = 176; sv('ceil.jpg', np.tile(a + 2 * nz(256, 256, 20, 20, 14)[..., None], (4, 4, 1)))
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
# 스크린도어 머리판 (사진의 짜임): 회색 바탕 · 가운데 이 역과 색 띠 · 나아가는 쪽에 다음 역과 화살표 · 반대쪽에 흐린 지난 역   a 하행 b 상행 · r 오른쪽 l 왼쪽이 앞
BG = (178, 183, 184); K1, K2 = (24, 27, 31), (120, 126, 130)
GD = dict(l=('일반', 'Local', (96, 168, 0)), e=('급행', 'Express', (206, 38, 46)), t=('특급', 'Ltd. Express', (32, 82, 170)), m=('일반', 'Local', (96, 168, 0)), k=('특급', 'Ltd. Express', (32, 82, 170)), K=('KTX', 'KTX', (20, 38, 78)))
[os.remove(f'{O}sign/{f}') for f in os.listdir(O + 'sign') if f[0] in 'hp' and f != 'psd.jpg']
SER = dict(e=[i for i in range(MAIN) if ST[i][0] in EX], t=[i for i in range(MAIN) if ST[i][4] in MIDL]); SER['k'] = SER['t']      # 급행 · 특급이 서는 역 → 그 승강장의 앞뒤 역 이름
def badge(d, q, g):                                    # 열차 종류 표 — 두 종류가 함께 서면 위아래로 나눔
    x0, y0, x1, y1 = q; c = (x0 + x1) / 2; h = y1 - y0; two = dict(k='tK', m='le').get(g); d.rounded_rectangle(q, 20, fill=GD[g][2])
    if two:
        m = (y0 + y1) / 2; d.rounded_rectangle((x0, m, x1, y1), 20, fill=GD[two[1]][2]); d.rectangle((x0, m, x1, m + 22), fill=GD[two[1]][2])
        for k, u in enumerate(two): text(d, (c, y0 + h * (.27 + .48 * k)), GD[u][0], F('ExtraBold', int(h * .40)), (255, 255, 255))
    else: text(d, (c, y0 + h * .38), GD[g][0], F('ExtraBold', int(h * .5)), (255, 255, 255)); text(d, (c, y0 + h * .79), GD[g][1], F('Bold', int(h * (.21 if len(GD[g][1]) < 9 else .17))), (255, 255, 255))
def head(i, w, sd, gd):
    if gd in 'lm' or i >= MAIN: pv = 13 if i == MAIN else i - 1; nx = -1 if i in (MAIN - 1, len(ST) - 1) else i + 1
    else: q = SER[gd]; k = q.index(i); pv = q[k - 1] if k else -1; nx = q[k + 1] if k + 1 < len(q) else -1
    pv, nx = (pv, nx) if w == 'a' else (nx, pv); im = Image.new('RGB', (1536, 256), BG); d = ImageDraw.Draw(im); z = 1 if sd == 'r' else -1; n = ST[i][0]; gn, ge, gc = GD[gd]
    text(d, (768, 84), n, F('ExtraBold', 108 if len(n) < 5 else 94), K1); text(d, (768, 168), ST[i][1], F('SemiBold', 38), K1); d.rounded_rectangle((640, 206, 896, 232), 12, fill=gc)
    if nx >= 0: x = 768 + z * 590; text(d, (x, 104), ST[nx][0], F('Bold', 62 if len(ST[nx][0]) < 5 else 50), K1); text(d, (x, 158), ST[nx][1], F('SemiBold', 26), K1); x = 768 + z * 400; d.line((x - 34, 110, x + 34, 110), fill=K1, width=7); d.line((x + z * 8, 84, x + z * 34, 110, x + z * 8, 136), fill=K1, width=7, joint='curve')
    if pv >= 0: x = 768 - z * 330; text(d, (x, 104), ST[pv][0], F('Bold', 46), K2); text(d, (x, 150), ST[pv][1], F('SemiBold', 22), K2)
    x = 768 - z * 610; d.rounded_rectangle((x - 118, 52, x + 118, 204), 20, fill=gc); badge(d, (x - 118, 52, x + 118, 204), gd); im.save(f'{O}sign/h{i + 1}{w}{sd}{gd}.jpg', quality=90)
for i in range(len(ST)):
    for gd in {grade(i, x) for x in LAY[ST[i][4]][0]}: [head(i, w, sd, gd) for w in 'ab' for sd in 'rl']
def pair(L, Q):                                          # 매단 안내판: 왼쪽 · 오른쪽 승강장의 열차 종류
    im = Image.new('RGB', (1280, 240), (28, 32, 38)); d = ImageDraw.Draw(im)
    for k, g in enumerate((L, Q)):
        if g == '-': continue
        gn, ge, gc = GD[g]; x = 640 * k; c = x + 320; badge(d, (c - 180, 22, c + 180, 218), g); z = 1 if k else -1; q = c + z * 250; d.line((q - z * 34, 120, q + z * 30, 120), fill=(255, 255, 255), width=12); d.line((q + z * 2, 88, q + z * 34, 120, q + z * 2, 152), fill=(255, 255, 255), width=12, joint='curve')
    im.save(f'{O}sign/p{L}{Q}.jpg', quality=90)
[pair(L, Q) for L in 'letmk-' for Q in 'letmk-' if L + Q != '--']
for f_, t_, c_ in (('emer', '비상문    EMERGENCY EXIT DOOR', (163, 32, 44)), ('warn', '기대지 마시오    DO NOT LEAN', (163, 32, 44))): im = Image.new('RGB', (1024, 80), c_); d = ImageDraw.Draw(im); text(d, (512, 40), t_, F('Bold', 42), (244, 232, 226)); im.save(f'{O}sign/{f_}.jpg', quality=90)
im = Image.new('RGB', (256, 326), (232, 224, 204)); d = ImageDraw.Draw(im); d.rectangle((0, 0, 256, 106), fill=(163, 32, 44)); text(d, (128, 42), '비상문', F('ExtraBold', 58), (250, 244, 236)); text(d, (128, 84), 'EXIT', F('Bold', 24), (250, 244, 236)); [text(d, (128, 138 + k * 34), q, F('Bold', 25), (60, 54, 48)) for k, q in enumerate(('비상시에는', '손잡이를 잡고', '밀어 여십시오', 'In emergency,', 'push to open'))]; im.save(O + 'sign/tag.jpg', quality=90)
print('그림', len(os.listdir(O)), len(os.listdir(O + 'sign')))
