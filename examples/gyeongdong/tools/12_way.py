#!/usr/bin/env python3
"""12 단계 — 환승 통로 ("갈아타는 곳")   (python3 -W ignore tools/12_way.py) → models/tp_역.glb · images/tp_*.jpg"""
import os, sys, numpy as np; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from glb import Mesh; from PIL import Image, ImageDraw, ImageFont
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); I = '../images/'; rng = np.random.default_rng(12)
# 환승 통로 (승강장 모델의 좌표: x = 하행의 왼쪽 · z = 하행 쪽)
kf = R + '/fonts/korail_b.ttf'; F = lambda s: ImageFont.truetype(kf if os.path.exists(kf) else R + '/build/pret/Pretendard-Bold.otf', s)
im = Image.new('RGB', (768, 160), (246, 196, 40)); d = ImageDraw.Draw(im); d.text((150, 58), '갈아타는 곳', font=F(76), fill=(24, 24, 28), anchor='lm'); d.text((152, 124), 'Transfer', font=F(36), fill=(24, 24, 28), anchor='lm'); d.ellipse((34, 32, 126, 124), fill=(24, 24, 28)); [d.polygon([(80 + e * 26, 78 - e * 14 + b) for b in (-14, 14)] + [(80 + e * 26 + (e * 0) + 0, 78)], fill=(246, 196, 40)) for e in ()]; d.line((56, 66, 104, 66), fill=(246, 196, 40), width=8); d.polygon([(92, 50), (112, 66), (92, 82)], fill=(246, 196, 40)); d.line((56, 94, 104, 94), fill=(246, 196, 40), width=8); d.polygon([(68, 78), (48, 94), (68, 110)], fill=(246, 196, 40)); im.save(R + '/images/tp_sign.jpg', quality=92)
w, h = 1024, 768; a = np.zeros((h, w, 3)); yy, xx = np.mgrid[0:h, 0:w]; X, Y = (xx - w / 2) / (w / 2), (yy - h * .47) / (h / 2); dep = 1 / np.maximum(np.maximum(np.abs(X), np.where(Y > 0, Y / 1.06, -Y / .94)), .085)      # 안쪽으로 깊어지는 통로 그림
side = np.abs(X) >= np.maximum(np.where(Y > 0, Y / 1.06, -Y / .94), 0); floor_ = ~side & (Y > 0); ceil_ = ~side & (Y <= 0); base = np.where(side, 205, np.where(floor_, 150, 222.)); gr = ((dep * 3) % 1 < .05 * dep / 3) | (side & (((Y * dep * 5) % 1) < .05)) | (floor_ & (((X * dep * 3) % 1) < .04)); base = np.where(gr, base * .86, base); lamp = ceil_ & (np.abs(X * dep) < .28) & ((dep * 1.2) % 1 < .6); base = np.where(lamp, 262, base) * (1 - .035 * np.minimum(dep, 11)); a = base[..., None] * np.array([1, .985, .95]); a = np.where((side & (np.abs(Y * dep - .12) < .06))[..., None], np.array([222, 172, 40.]) * (1 - .035 * np.minimum(dep, 11))[..., None], a); Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(R + '/images/tp_way.jpg', quality=90)
PF, U = 1.13, ((0, 1), (1, 1), (1, 0), (0, 0))
def face(m, mt, c, u, w, y0, y1, uv=U):            # 가운데 c (x, z) · 보는 쪽 u (x, z)
    t = np.array([u[1], -u[0]]) * w / 2; c = np.array(c); L, Rr = c - t, c + t; V = [(L[0], y0, L[1]), (Rr[0], y0, Rr[1]), (Rr[0], y1, Rr[1]), (L[0], y1, L[1])]; n = np.cross(np.subtract(V[1], V[0]), np.subtract(V[2], V[0])); m.quad(mt, *(V if n[0] * u[0] + n[2] * u[1] > 0 else V[::-1]), uv=uv if n[0] * u[0] + n[2] * u[1] > 0 else uv[::-1])
def gate(m, c, u, w=3.2):                          # 벽에 낸 통로: 그림 · 틀 · 노란 표지
    c, u = np.array(c, float), np.array(u, float); face(m, 'way', c + u * .03, u, w, PF, PF + 2.45); t = np.array([u[1], -u[0]]); bx = lambda mt, a, y, sx, sy, sz: m.box(mt, (a[0], y, a[1]), (sx, sy, sz) if abs(u[1]) > .5 else (sz, sy, sx))
    for e in (-1, 1): bx('st', c + t * e * (w / 2 + .08) + u * .08, PF + 1.3, .16, 2.6, .18)
    bx('st', c + u * .08, PF + 2.52, w + .3, .14, .18); bx('st', c + u * .1, PF + 2.92, 3.0, .66, .16); face(m, 'sign', c + u * .19, u, 2.9, PF + 2.62, PF + 3.225)
def hut(m, x, sides):                              # 섬식 승강장 한가운데의 통로 입구 (폭 2.4 · 길이 4)
    m.box('wall', (x, PF + 1.7, 0), (2.4, 3.4, 4.2), 'b'); [gate(m, (x + e * 1.2, 0), (e, 0)) for e in sides]
for st, spec in {1: ('W', 15.48), 2: ('w', -9.75, 7., 1), 3: ('c', 7.74), 4: ('w', -9.75, 7., 1), 5: ('c', 15.48), 6: ('n', 15.48), 13: ('w', 13.95, 7., -1), 14: ('r', 15.48), 26: ('r', 23.22)}.items():
    m = Mesh(); m.mat_('way', '#ffffff', 0, .6, I + 'tp_way.jpg', glow=.55); m.mat_('sign', '#ffffff', 0, .5, I + 'tp_sign.jpg', glow=.7); m.mat_('st', '#a9afb3', .35, .4); m.mat_('wall', '#ffffff', 0, .5, I + 'tile.jpg', scale=4); t = spec[0]; x = spec[1]
    if t == 'w': gate(m, (x, spec[2]), (spec[3], 0))
    if t == 'W': [hut(m, e * x, (-1,)) for e in (-1, 1)]
    if t == 'c': [hut(m, e * x, (-1, 1)) for e in (-1, 1)]
    if t == 'r': hut(m, -x, (-1, 1))
    if t == 'n': [gate(m, (e * x, -69.97), (0, 1), 4.6) for e in (-1, 1)]
    m.save(f'{R}/models/tp_{st}.glb')
