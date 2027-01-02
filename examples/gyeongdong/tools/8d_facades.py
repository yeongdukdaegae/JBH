#!/usr/bin/env python3
"""8d 단계 — 건물 외벽 그림 (한국 아파트 · 상가 · 빌라 · 단독주택 · 조립식 공장)   (python3 tools/8d_facades.py · 8_land 앞에)
안성 시내 (옥산동 · 석정동) 와 용인의 실물 사진을 보고 칸의 비례 · 창틀 · 간판 · 마감을 직접 그림 (사진 자체는 쓰지 않음) → images/bd_*.jpg · terra/bdnum.png
한 장 = 네 칸 × 네 층 (1024 점)"""
import os, numpy as np, scipy.ndimage as nd; from PIL import Image, ImageDraw, ImageFont
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); N = 1024; C = 256; rng = np.random.default_rng(8)
h2 = lambda c: tuple(int(c[i:i + 2], 16) for i in (1, 3, 5)); mul = lambda c, k: tuple(int(min(255, v * k)) for v in (h2(c) if isinstance(c, str) else c))
def wall(c, grain=3, blot=5): im = np.zeros((N, N, 3)) + h2(c); g = rng.normal(0, grain, (N, N, 1)); b = nd.gaussian_filter(rng.normal(0, 1, (N, N)), (60, 26), mode='wrap'); return Image.fromarray((im + g + (b / b.std() * blot)[..., None]).clip(0, 255).astype('uint8'))
def streak(im, n=260, k=.30):                           # 창턱 · 슬래브 끝에서 흘러내린 물때
    a = np.asarray(im, float); s = np.zeros((N, N))
    for _ in range(n): x = int(rng.integers(0, N - 3)); y = int(rng.integers(0, 4) * C + rng.choice([10, 200]) + rng.integers(0, 12)); l = int(rng.exponential(40) + 10); e = min(N, y + l); s[y:e, x:x + int(rng.integers(1, 4))] += np.linspace(1, 0, l)[:e - y, None] * rng.uniform(.2, 1)
    s = (nd.gaussian_filter(s, (2, .8)) * k).clip(0, .5)[..., None]; return Image.fromarray((a * (1 - s) + np.array([92, 88, 80.]) * s).astype('uint8'))
def glass(d, x0, y0, x1, y1, fr, n=2, cur=.5, t=5, tone=1.):      # 미닫이 창: 틀 · 유리 (하늘 비침 · 커튼 · 블라인드)
    d.rectangle((x0, y0, x1, y1), fill=fr); w = (x1 - x0) / n; cu = rng.random() < cur; base = np.array([(44, 56, 64), (58, 74, 84), (36, 44, 50), (78, 98, 110)][rng.integers(4)]) * tone; cc = np.array([(196, 190, 176), (170, 176, 176), (206, 200, 190), (150, 142, 128)][rng.integers(4)])
    for i in range(n):
        a, b = x0 + w * i + t, x0 + w * (i + 1) - (t if i == n - 1 else 1); H = int(y1 - t) - int(y0 + t); q = rng.uniform(.25, 1.) if cu and rng.random() < .75 else 0
        for y in range(H): u = y / max(H, 1); c = base * (1.32 - .62 * u); c = c * .45 + cc * .55 * (.9 - .2 * u) if u < q else c; d.line((a, y0 + t + y, b, y0 + t + y), fill=tuple(int(min(255, v)) for v in c))
    if rng.random() < .55:                             # 비스듬한 하늘빛: 유리 안에서만
        z = x0 + rng.uniform(.05, .5) * (x1 - x0); w_ = (x1 - x0) * rng.uniform(.06, .16)
        for y in range(int(y0 + t), int(y1 - t)):
            k = (y1 - y) * .35; l, r_ = max(z + k, x0 + t), min(z + k + w_, x1 - t)
            if r_ > l: d.line((l, y, r_, y), fill=tuple(int(min(255, v * 1.22)) for v in base))
        for i in range(1, n): d.line((x0 + w * i, y0, x0 + w * i, y1), fill=fr, width=t)
def ac(d, x, y, w=44, h=34): d.rectangle((x, y, x + w, y + h), fill=(214, 214, 208)); d.ellipse((x + 6, y + 4, x + h - 2, y + h - 4), fill=(92, 96, 98)); d.rectangle((x, y + h, x + w, y + h + 3), fill=(90, 90, 88))
def save(im, n, q=88): im.save(f'{R}/images/bd_{n}.jpg', quality=q)
def apt_f():                                            # 앞면: 발코니 샤시가 층마다 벽에서 벽까지 · 얇은 슬래브 · 세대 사이 벽
    im = wall('#dedbd2'); d = ImageDraw.Draw(im)
    for f in range(4):
        y = f * C; d.rectangle((0, y + 232, N, y + 255), fill=h2('#e9e6dd')); d.line((0, y + 232, N, y + 232), fill=h2('#f6f4ec'), width=2); d.rectangle((0, y, N, y + 7), fill=h2('#8f8d86'))
        for b in range(4):
            x = b * C; l = 20 if b % 2 == 0 else 6; r = 20 if b % 2 == 1 else 6; fr = (206, 210, 208) if (b // 2 + f) % 5 else (104, 88, 74); glass(d, x + l, y + 12, x + C - r, y + 172, fr, 4 if b % 2 else 3, .6, 5); d.rectangle((x + l, y + 172, x + C - r, y + 231), fill=h2('#d3d0c6'))
            for z in range(x + l + 4, x + C - r, 13): d.line((z, y + 178, z, y + 226), fill=h2('#a3a198'), width=3)
            d.rectangle((x + l, y + 174, x + C - r, y + 179), fill=h2('#8d9294'))
            if rng.random() < .35: ac(d, x + l + 10 + int(rng.integers(0, 120)), y + 188)
        for b in (0, 2, 4): d.rectangle((b * C - 18, y, b * C + 18, y + 255), fill=h2('#e6e3da')); d.line((b * C + 18, y, b * C + 18, y + 255), fill=h2('#aeaba2'), width=2)
    save(streak(im), 'af')
def apt_b():                                            # 뒷면: 작은 창 · 계단실의 엇갈린 창 · 배관
    im = wall('#dedbd2', 3, 6); d = ImageDraw.Draw(im)
    for f in range(4):
        y = f * C; d.line((0, y + 2, N, y + 2), fill=h2('#bcb9b0'), width=3)
        for x0, w, hh in ((34, 150, 104), (232, 62, 66), (560, 62, 66), (670, 150, 104), (880, 70, 70)):
            glass(d, x0, y + 62, x0 + w, y + 62 + hh, (212, 214, 210), 2, .5, 5); d.rectangle((x0 - 4, y + 62 + hh, x0 + w + 4, y + 69 + hh), fill=h2('#c2bfb5')); d.line((x0 - 4, y + 70 + hh, x0 + w + 4, y + 70 + hh), fill=h2('#96938a'), width=2)
        d.rectangle((356, y, 508, y + 255), fill=h2('#cfccc2')); d.line((356, y, 356, y + 255), fill=h2('#a5a299'), width=3); d.line((508, y, 508, y + 255), fill=h2('#f0ede4'), width=2); glass(d, 384, y + 150, 480, y + 236, (150, 154, 152), 2, 0, 5)
        for x in (318, 648): d.rectangle((x, y, x + 9, y + 255), fill=h2('#b7b4ab')); d.line((x + 10, y, x + 10, y + 255), fill=h2('#8f8c84'), width=2)
        if f % 2: ac(d, 240, y + 180)
    save(streak(im, 320, .34), 'ab')
def apt_s():                                            # 옆벽: 창 없이 층마다 줄눈
    im = wall('#dcd9d0', 3, 8); d = ImageDraw.Draw(im); [d.line((0, f * C + 3, N, f * C + 3), fill=h2('#b9b6ac'), width=3) for f in range(4)]; [d.line((x, 0, x, N), fill=h2('#cbc8be'), width=2) for x in (340, 682)]; save(streak(im, 420, .36), 'as')
def stone():                                            # 화강석 판 붙임 (아래층)
    im = wall('#9a958b', 9, 4); d = ImageDraw.Draw(im)
    for j in range(8):
        for i in range(9): x = i * 128 - (64 if j % 2 else 0); k = rng.uniform(.9, 1.08); d.rectangle((x + 2, j * 128 + 2, x + 126, j * 128 + 126), fill=mul('#9c978d', k))
    a = np.asarray(im, float) + rng.normal(0, 9, (N, N, 1)); save(Image.fromarray(a.clip(0, 255).astype('uint8')), 'st')
def comm():                                             # 상가 위층: 화강석 띠 · 푸른 띠창 · 창에 붙인 글자 필름
    im = wall('#c9c4b8', 7, 4); d = ImageDraw.Draw(im)
    for j in range(16): [d.line((0, j * 64, N, j * 64), fill=h2('#a9a498'), width=2)]
    for i in range(12): d.line((i * 86, 0, i * 86, N), fill=h2('#b2ada1'), width=2)
    for f in range(4):
        y = f * C
        for b in range(4):
            x = b * C; glass(d, x + 6, y + 40, x + C - 6, y + 182, (70, 76, 80), 3, .25, 6, 1.15 if b % 3 else .95)
            if rng.random() < .55: c = [(214, 72, 56), (38, 92, 160), (232, 182, 52), (60, 128, 84), (240, 240, 236)][rng.integers(5)]; k = int(rng.integers(0, 3)); d.rectangle((x + 14 + k * 80, y + 138, x + 84 + k * 80, y + 166), fill=c); [d.rectangle((x + 20 + k * 80 + q * 15, y + 145, x + 30 + k * 80 + q * 15, y + 159), fill=(246, 246, 240) if c[0] < 235 else (60, 60, 64)) for q in range(4)]
        d.rectangle((0, y + 182, N, y + 190), fill=h2('#8f8b81'))
    save(streak(im, 200, .24), 'cm')
def shop():                                             # 상가 1 층: 통유리 · 출입문 · 차양 · 셔터 (한 층이 그림의 전부)
    im = wall('#77736b', 6, 3); d = ImageDraw.Draw(im); W_ = [('#3b6b4f', 0), ('#b9402f', 1), ('#e6e2d6', 0), ('#2f4f7c', 1)]
    for b, (c, aw) in enumerate(W_):
        x = b * C; d.rectangle((x + 10, 300, x + C - 10, N), fill=(52, 56, 58)); cc = [(226, 206, 160), (236, 226, 200), (190, 196, 194), (70, 78, 82)][b]
        if b == 3:
            for y in range(330, N - 20, 26): d.rectangle((x + 20, y, x + C - 20, y + 22), fill=(168, 172, 172)); d.line((x + 20, y + 23, x + C - 20, y + 23), fill=(112, 116, 116), width=3)
        else:
            for i, (a0, a1) in enumerate(((20, 96), (102, 162), (168, 236))): g = np.linspace(1.1, .55, N - 350); [d.line((x + a0, 340 + y, x + a1, 340 + y), fill=mul(cc, .62 * k)) for y, k in enumerate(g)]; d.rectangle((x + a0, 340, x + a1, N - 20), outline=(40, 42, 44), width=7)
            for s in range(3): y = 560 + s * 130; [d.rectangle((x + 26 + q * 24, y + rng.integers(0, 30), x + 44 + q * 24, y + 90), fill=tuple(int(v) for v in rng.integers(70, 230, 3))) for q in range(3)]
            d.rectangle((x + 150, 640, x + 157, 820), fill=(200, 204, 206))
        d.rectangle((x + 6, 60, x + C - 6, 290), fill=h2(c)); d.rectangle((x + 6, 60, x + C - 6, 290), outline=(60, 60, 60), width=4)
        if aw:
            for q in range(8): d.polygon([(x + 8 + q * 30, 292), (x + 38 + q * 30, 292), (x + 38 + q * 30, 384), (x + 8 + q * 30, 384)], fill=h2(c) if q % 2 else (236, 232, 222))
    F = lambda s: ImageFont.truetype(R + '/fonts/korail_b.ttf', s) if os.path.exists(R + '/fonts/korail_b.ttf') else ImageFont.load_default(s)
    for b, t in enumerate(('초록마트', '분식', '부동산', '철물')): d.text((b * C + 128, 176), t, font=F(78 if len(t) < 4 else 58), fill=(250, 248, 240) if b != 2 else (40, 70, 130), anchor='mm')
    save(im, 'sh')
def brick(c, n, mortar='#b9b0a2'):                      # 벽돌 빌라: 벽돌 켜 · 흰 창틀 · 창 난간 · 가스관
    im = wall(mortar, 4, 3); d = ImageDraw.Draw(im)
    for j in range(64):
        for i in range(-1, 27): x = i * 39.4 + (19 if j % 2 else 0); d.rectangle((x, j * 16, x + 36, j * 16 + 13), fill=mul(c, rng.uniform(.84, 1.12)))
    for f in range(4):
        y = f * C; d.rectangle((0, y + 236, N, y + 254), fill=h2('#cfc8ba')); d.line((0, y + 254, N, y + 254), fill=h2('#8d877b'), width=3)
        for x0, w, hh in ((48, 168, 128), (300, 76, 72), (560, 168, 128), (830, 110, 100)):
            d.rectangle((x0 - 8, y + 46, x0 + w + 8, y + 60 + hh), fill=h2('#d8d2c5')); glass(d, x0, y + 54, x0 + w, y + 54 + hh, (226, 228, 224), 2, .6, 6)
            if w > 150: [d.line((x0 + q, y + 54 + hh - 52, x0 + q, y + 54 + hh), fill=(196, 200, 202), width=2) for q in range(0, w + 1, 12)]; d.line((x0, y + 2 + hh, x0 + w, y + 2 + hh), fill=(214, 218, 220), width=4)
        if f % 2 == 0: ac(d, 400, y + 150)
    d.rectangle((486, 0, 492, N), fill=h2('#d9b53c')); d.rectangle((770, 0, 782, N), fill=h2('#d8d4ca')); save(streak(im, 200, .26), n)
def house():                                            # 단독주택: 가로 비닐 사이딩 · 큰 창 · 방범창
    im = wall('#e2ddcf', 2, 4); d = ImageDraw.Draw(im)
    for y in range(0, N, 18): d.line((0, y, N, y), fill=h2('#b7b1a2'), width=3); d.line((0, y + 3, N, y + 3), fill=h2('#f1ecdf'), width=2)
    for f in range(4):
        y = f * C
        for x0, w, a, b in ((40, 190, 50, 150), (330, 80, 60, 130), (560, 200, 20, 196), (840, 110, 60, 150)):
            d.rectangle((x0 - 9, y + a - 9, x0 + w + 9, y + b + 9), fill=h2('#f2efe6')); glass(d, x0, y + a, x0 + w, y + b, (122, 92, 66) if w == 200 else (226, 228, 222), 2, .6, 6)
            if w in (80, 110): [d.line((x0 + q, y + a, x0 + q, y + b), fill=(178, 182, 182), width=3) for q in range(8, w, 16)]
    save(streak(im, 120, .2), 'hs')
def panel():                                            # 조립식 공장: 1 m 세로 골판 · 이음 · 높은 띠창 · 녹물
    yy, xx = np.mgrid[0:N, 0:N]; u = (xx % 32) / 32; a = np.full((N, N), 226.) + 12 * np.cos(u * 2 * np.pi) - 34 * (xx % 128 < 4) - 20 * (u < .1); a += nd.gaussian_filter(rng.normal(0, 1, (N, N)), (80, 20), mode='wrap') * 150; a = a * (1 - .16 * np.clip((yy - 820) / 200, 0, 1)); im = Image.fromarray(np.stack([a * .985, a, a * .995], -1).clip(0, 255).astype('uint8')); d = ImageDraw.Draw(im)
    d.rectangle((0, 0, N, 26), fill=h2('#7d8a94')); d.rectangle((0, 980, N, N), fill=h2('#9a978e'))
    for b in range(4): x = b * C + 34; glass(d, x, 120, x + 188, 210, (120, 128, 132), 4, .1, 5); d.rectangle((x - 4, 210, x + 192, 217), fill=(150, 156, 158))
    save(streak(im, 420, .22), 'pn')
def extras():                                           # 셔터 문 · 창호 문 (왼쪽 반 · 오른쪽 반)
    im = Image.new('RGB', (512, 512)); d = ImageDraw.Draw(im)
    for y in range(0, 512, 16): d.rectangle((0, y, 255, y + 12), fill=(150 + int(rng.integers(-6, 6)), 158, 162)); d.rectangle((0, y + 13, 255, y + 15), fill=(96, 102, 106))
    d.rectangle((0, 0, 255, 511), outline=(70, 74, 78), width=9); d.rectangle((256, 0, 511, 511), fill=(70, 92, 112)); d.rectangle((270, 14, 497, 511), fill=(92, 116, 138)); d.rectangle((300, 60, 466, 220), fill=(52, 62, 70)); d.rectangle((452, 270, 470, 320), fill=(206, 208, 208)); im.save(R + '/images/bd_dr.jpg', quality=86)
def signs():                                            # 간판 32 장 (지어낸 상호) · 동 번호 101 ~ 124
    F = lambda s: ImageFont.truetype(R + '/fonts/korail_b.ttf', s); T = ['한빛약국', '공도치과', '참좋은내과', '수학의길', '미소한의원', '바른정형외과', '별난호프', '대박노래방', '행복부동산', '우리세탁소', '소담분식', '태권도장', '영어교실', '고운미용실', '온누리교회', '당구클럽', '피아노학원', '진미식당', '왕만두', '새마을식당', '편한안경', '꽃담은집', '스크린골프', '독서실', '24시 편의점', '커피볶는집', '황토사우나', '만나순대국', '자동차정비', '통닭한마리', '건강원', '인테리어']
    K_ = [('#f4f1e6', '#1f4f9a'), ('#e9b21f', '#2a2320'), ('#23262b', '#f0c33c'), ('#b6281f', '#ffffff'), ('#1f6a46', '#ffffff'), ('#f4f1e6', '#b6281f'), ('#1d3f73', '#ffffff'), ('#5a3a24', '#f2e6c8')]; im = Image.new('RGB', (1536, 1024)); d = ImageDraw.Draw(im)
    for k, t in enumerate(T):
        x, y = k % 4 * 384, k // 4 * 128; b, f = K_[int(rng.integers(8))]; d.rectangle((x, y, x + 383, y + 127), fill=h2(b)); d.rectangle((x + 3, y + 3, x + 380, y + 124), outline=mul(b, .7), width=4); s = min(84, int(340 / len(t) * 1.05)); d.text((x + 192, y + 66), t, font=F(s), fill=h2(f), anchor='mm')
    im.save(R + '/images/bd_sg.jpg', quality=90); im = Image.new('RGBA', (1024, 768), (84, 112, 138, 0)); d = ImageDraw.Draw(im)
    for k in range(24): d.text((k % 6 * 170 + 86, k // 6 * 192 + 96), str(101 + k), font=F(92), fill=(84, 112, 138, 255), anchor='mm')
    im.save(R + '/terra/bdnum.png')
if __name__ == '__main__':
    apt_f(); apt_b(); apt_s(); stone(); comm(); shop(); brick('#8f4f3c', 'vb'); brick('#cdbfa4', 'vi', '#aaa08c'); house(); panel(); extras(); signs()
