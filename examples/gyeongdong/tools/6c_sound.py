#!/usr/bin/env python3
"""6c 단계 — 200 km/h 까지의 구동음  (python3 tools/6c_sound.py → sfx/accel · brake · cruise125 ~ 200)   소리 만드는 법은 ../emu/tools/sound.py 와 같음
속도 곡선 (lib/emusound.jbl 과 같은 식): 40 까지 3.0 km/h/s · 130 까지 정출력 120 / v · 그 위 15600 / v² · 제동 3.5"""
import sys, os; HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE + '/../../emu/tools'); import numpy as np, sound as s; from concurrent.futures import ProcessPoolExecutor
s.OUT = HERE + '/../sfx'; V = 200.; T1 = 40 / 3; T2 = T1 + (130 ** 2 - 40 ** 2) / 240; T3 = T2 + (V ** 3 - 130 ** 3) / 46800
def va(t): return np.where(t < T1, 3 * t, np.where(t < T2, np.sqrt(np.maximum(1600 + 240 * (t - T1), 0)), np.cbrt(130. ** 3 + 46800 * (t - T2))))
def vb(t): return np.maximum(V - 3.5 * t, 0)
for d in (s.OD, s.SY):                                 # 120 km/h 위: 음이 높아지는 만큼 더 작게 (귀에 거슬리지 않게) · 굴림소리와 바람이 대신 커짐
    for k in d: d[k] = d[k] + [d[k][-1] - 16]
s.G = s.G + [440]
def one(q): n, u = q; return n, s.motor(va, T3, 0, 1)[0] if n == 'accel' else s.motor(vb, V / 3.5 + 4, 1, 3)[0] if n == 'brake' else s.cruise(u)
if __name__ == '__main__':
    with ProcessPoolExecutor(3) as ex: [s.save(n + '.ogg', x) for n, x in ex.map(one, [('accel', 0), ('brake', 0)] + [(f'cruise{u}', u) for u in range(125, 201, 5)])]
