#!/usr/bin/env python3
"""6c 단계 — 구동음  (python3 tools/6c_sound.py → sfx/accel · brake · cruise10 ~ 130 · roll · wind · idle)   소리 만드는 법은 ../emu/tools/sound.py 와 같음
속도 곡선 (lib/emusound.jbl 과 같은 식): 40 까지 3.0 km/h/s · 130 까지 정출력 120 / v · 그 위 15600 / v² · 제동 2.8 · 살살 늦출 때의 brakeb 1.7 · brakec 0.9 (실제 운전과 같아야 소리를 되감아 맞추지 않음) · 되풀이하는 소리는 19 ~ 31 초로 길게"""
import sys, os; HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE + '/../../emu/tools'); import numpy as np, sound as s; from concurrent.futures import ProcessPoolExecutor
s.OUT = HERE + '/../sfx'; V = 200.; T1 = 40 / 3; T2 = T1 + (130 ** 2 - 40 ** 2) / 240; T3 = T2 + (V ** 3 - 130 ** 3) / 46800
def va(t): return np.where(t < T1, 3 * t, np.where(t < T2, np.sqrt(np.maximum(1600 + 240 * (t - T1), 0)), np.cbrt(130. ** 3 + 46800 * (t - T2))))
def vb(t): return np.maximum(V - 2.8 * t, 0)
for d in (s.OD, s.SY):                                 # 120 km/h 위: 음이 높아지는 만큼 더 작게 (귀에 거슬리지 않게) · 굴림소리와 바람이 대신 커짐
    for k in d: d[k] = d[k] + [d[k][-1] - 16]
s.G = s.G + [440]
SLOW = {'brakeb': 1.7, 'brakec': .9}
def one(q):
    n, u = q
    if n == 'accel': return n, s.motor(va, T3, 0, 1)[0]
    if n == 'brake': return n, s.motor(vb, V / 2.8 + 4, 1, 3)[0]
    if n in SLOW: return n, s.motor(lambda t: np.maximum(135 - SLOW[n] * t, 0), 135 / SLOW[n] + 4, 1, 3)[0]
    return n, s.cruise(u, 19) if u else {'roll': s.rolling, 'wind': s.wind, 'idle': s.idle}[n]({'roll': 31, 'wind': 23, 'idle': 17}[n])
if __name__ == '__main__':
    with ProcessPoolExecutor(3) as ex: [s.save(n + '.ogg', x) for n, x in ex.map(one, [(n, 0) for n in ('accel', 'brake', 'brakeb', 'brakec', 'roll', 'wind', 'idle') if len(sys.argv) < 2 or n in sys.argv] + [(f'cruise{u}', u) for u in s.CV + (125, 130) if len(sys.argv) < 2 or str(u) in sys.argv])]
