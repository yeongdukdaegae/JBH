#!/usr/bin/env python3
"""8c 단계 — 길을 다니는 차 여섯 가지   (python3 tools/8c_cars.py) — 앞 = +z · 바닥 = 0"""
import os, sys, numpy as np; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from glb import Mesh, one
O = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'models', 'cr_'); T = [0, 0]
def car(n, col, prof, w, wheels, glass=None, extra=None):
    m = Mesh(); m.mat_('b', col, .25, .35); m.mat_('g', '#1b2329', .2, .15); m.mat_('k', '#17181a', 0, .8); m.mat_('h', '#fff6df', 0, .3, glow=1.6); m.mat_('t', '#c81e14', 0, .4, glow=.8); m.mat_('c', '#b9bcbd', .1, .6)
    for (z0, y0, k0), (z1, y1, k1) in zip(prof, prof[1:]):      # 옆모습 (z, 위 높이, 폭 비율) 을 이은 판
        mt = 'g' if glass and any(a <= (z0 + z1) / 2 <= b for a, b in glass) and abs(y1 - y0) > .2 else 'b'; m.quad(mt, *[(x, y, z) for x, y, z in ((w * k0, y0, z0), (w * k1, y1, z1), (-w * k1, y1, z1), (-w * k0, y0, z0))][::-1])
        belt = .95
        for s in (-1, 1):
            q = [(s * w, .28, z0), (s * w, .28, z1), (s * w, min(belt, y1), z1), (s * w, min(belt, y0), z0)]; m.quad('b', *(q if s < 0 else q[::-1]))
            if y0 > belt or y1 > belt: q = [(s * w, min(belt, y0), z0), (s * w, min(belt, y1), z1), (s * w * k1, y1, z1), (s * w * k0, y0, z0)]; m.quad('g' if glass else 'b', *(q if s < 0 else q[::-1]))
    zf, zb = prof[-1][0], prof[0][0]; m.quad('b', (-w, .28, zf), (w, .28, zf), (w, prof[-1][1], zf), (-w, prof[-1][1], zf)); m.quad('b', (w, .28, zb), (-w, .28, zb), (-w, prof[0][1], zb), (w, prof[0][1], zb))
    for s in (-1, 1): m.box('h', (s * w * .72, .62, zf + .01), (.34, .16, .04)); m.box('t', (s * w * .75, .72, zb - .01), (.3, .16, .04)); [m.cyl('k', (s * (w - .2), .33, z), (s * (w + .01), .33, z), .33, 10) for z in wheels]
    if extra: extra(m)
    one(m, ['b', 'g', 'k', 'c'], '../images/f_pal.png', rough=.35); one(m, ['h', 't'], '../images/f_pal.png', 'lit', glow=1.4); T[0] += m.save(f'{O}{n}.glb'); T[1] += 1
SED = [(-2.25, .8, .95), (-1.75, 1.0, .95), (-1.15, 1.42, .74), (.25, 1.45, .74), (1.0, .98, .93), (2.2, .74, .93)]; SUV = [(-2.2, .95, .95), (-2.05, 1.62, .8), (.3, 1.68, .8), (1.0, 1.08, .94), (2.2, .92, .94)]
for i, c in enumerate(('#e9eaea', '#1d1f22', '#8f9598')): car(i + 1, c, SED, .9, (-1.35, 1.38), ((-1.8, -1.1), (.2, 1.05)))
car(4, '#f1f1ee', SUV, .93, (-1.35, 1.38), ((-2.3, -2.0), (.25, 1.05)))
car(5, '#3b5f94', [(1.0, 1.9, .95), (1.05, 2.1, .95), (2.0, 2.05, .93), (2.45, 1.0, .97), (2.5, .8, .97)], .92, (-1.6, 1.7), ((1.9, 2.46),), lambda m: (m.box('c', (0, 1.55, -.85), (1.86, 1.75, 3.6)), m.box('k', (0, .5, -.6), (1.0, .2, 4.0))))      # 1 톤 탑차
car(6, '#d9dcdd', [(-5.4, 3.1, .97), (-5.3, 3.25, .95), (5.1, 3.25, .95), (5.4, 1.1, 1), (5.45, .9, 1)], 1.22, (-3.2, 3.6), ((5.0, 5.42),), lambda m: [m.quad('b', *[(s * 1.225, y, z) for y, z in ((.28, -5.4), (.28, 5.3), (1.5, 5.3), (1.5, -5.4))][::1 if s < 0 else -1]) for s in (-1, 1)])      # 버스
print('차', T)
