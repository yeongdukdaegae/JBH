#!/usr/bin/env python3
"""8a 단계 — 논밭 · 지붕 그림과 거리표   (python3 tools/8a_fields.py)"""
import os, numpy as np, scipy.ndimage as nd; from PIL import Image, ImageDraw, ImageFont
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); O = R + '/images/'; rng = np.random.default_rng(8)
def nz(n, s, k): a = nd.gaussian_filter(np.random.default_rng(k).normal(size=(n, n)), s, mode='wrap'); return a / a.std()
def sv(n, a): Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(O + n, quality=88)
n = 1024; y, x = np.mgrid[0:n, 0:n] / n            # 한 장 = 24 m
big, mid, fine = nz(n, 90, 1), nz(n, 18, 2), nz(n, 1.1, 3)
row = .5 + .5 * np.cos(x * 80 * 2 * np.pi + .5 * mid)          # 모줄 30 cm
v = 1 + .07 * big + .06 * mid + .16 * fine; g = np.clip(row * 1.1 + .25 * fine, 0, 1)[..., None]
sv('f_rice.jpg', (np.array([66, 78, 48.]) * (1 - g) + np.array([116, 134, 66.]) * g) * v[..., None])
row = .5 + .5 * np.cos(x * 20 * 2 * np.pi + .25 * mid); w = np.clip((row - .62) * 6, 0, 1)      # 두둑 1.2 m · 이랑 위 포기
leaf = np.clip((nz(n, 3.2, 4) + .5) * 2, 0, 1) * w; soil = np.array([124, 104, 78.]) * (1 + .1 * fine + .08 * mid)[..., None] * (.72 + .4 * row)[..., None]
sv('f_dry.jpg', soil * (1 - leaf[..., None]) + np.array([92, 116, 58.]) * (1 + .2 * fine)[..., None] * leaf[..., None])
film = np.clip((row - .45) * 8, 0, 1)[..., None]; hole = (np.clip((nz(n, 4, 5) - .5) * 3, 0, 1) * np.clip((row - .8) * 8, 0, 1))[..., None]      # 검은 비닐을 덮은 밭
a = np.array([128, 108, 82.]) * (1 + .1 * fine)[..., None] * (1 - film) + (np.array([62, 64, 66.]) + 26 * np.clip(row - .9, 0, 1)[..., None] * 8) * film; sv('f_mulch.jpg', a * (1 - hole) + np.array([96, 124, 60.]) * hole)
sv('f_weed.jpg', (np.array([112, 116, 74.]) + np.array([24, 12, 6.]) * np.clip(mid, -1.5, 1.5)[..., None]) * (1 + .1 * big + .2 * fine)[..., None])
n = 512; y, x = np.mgrid[0:n, 0:n] / n; k = np.abs(np.sin(x * 16 * np.pi)); b = np.abs(((y * 10) % 1) - .02) < .05       # 기와 모양 강판 (한 장 4 m)
sv('f_tile.jpg', np.repeat(((150 + 80 * k) * np.where(b, .62, 1) * (1 + .03 * nz(n, 30, 6)) + 4 * nz(n, 1, 7))[..., None], 3, 2))
sv('f_vinyl.jpg', np.repeat((205 + 14 * nz(n, 40, 9) + 6 * nz(n, 2, 10) - 60 * (np.abs(((x * 5) % 1) - .5) > .47))[..., None], 3, 2) * np.array([.97, 1, 1.]))
F = ImageFont.truetype(R + '/build/pret/' + next(f for f in os.listdir(R + '/build/pret') if 'Bold' in f), 78) if os.path.isdir(R + '/build/pret') else ImageFont.load_default()
im = Image.new('RGB', (1280, 1536), (236, 236, 230)); d = ImageDraw.Draw(im)      # 거리표: 200 m 마다 (km 위 · 나머지 아래) 10 × 8 칸
for i in range(80):
    m = 60000 + i * 200; X, Y = i % 10 * 128, i // 10 * 192; d.rectangle((X + 3, Y + 3, X + 124, Y + 188), outline=(40, 42, 46), width=4); d.text((X + 64, Y + 62), str(m // 1000), font=F, fill=(20, 22, 26), anchor='mm')
    if m % 1000: d.text((X + 64, Y + 138), str(m % 1000 // 100), font=F, fill=(170, 30, 30), anchor='mm')
im.save(O + 'f_km.png')
n = 512; y, x = np.mgrid[0:n, 0:n] / n; a = 34 + 4 * nz(n, 30, 21) + 5 * nz(n, 1, 22); L = np.zeros((n, n))      # 가로등 불빛이 고인 길바닥 (세로 34 m · 가로 = 길 폭)
for cy, cx in ((0, .25), (.5, .75), (1, .25)): L += np.exp(-(((y - cy) / .13) ** 2 + ((x - cx) / .34) ** 2))
sv('f_lit.jpg', (a * (.35 + 3.2 * L))[..., None] * np.array([1.12, .9, .62]))
PAL = '#a9a79f #9aa1a5 #2b2d30 #c3c8ca #e6e6da #d3b23a #3c6f9c #c9c7bf #dcd8cc #2f6b4a #a5a299 #a4abae #1e2022 #aeb4b2 #d8b42c #33241f #e9eaea #1d1f22 #8f9598 #f1f1ee #3b5f94 #d9dcdd #1b2329 #17181a #b9bcbd #fff6df #c81e14 #35ff8a #ffd79a #e8f0ff #ffc36b #ff2a18 #fff1d2 #8f8468 #d8d6cc #c79a2e #c2bfb6 #a9a69e #4f5f58 #24272b #e7c9a9 #f0d8bd #d8b08c #3f658c #8a4b3b #5a6368 #4c6f59 #a5643a #74787a #b98a6a #7f93a6 #8fa08a'.split()      # 무늬 없는 재질의 색판
im = Image.new('RGB', (128, 128), (255, 0, 255)); d = ImageDraw.Draw(im); [d.rectangle((k % 16 * 8, k // 16 * 8, k % 16 * 8 + 7, k // 16 * 8 + 7), fill=c) for k, c in enumerate(PAL)]; im.save(O + 'f_pal.png')
