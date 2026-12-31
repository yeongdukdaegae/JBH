#!/usr/bin/env python3
"""6c 단계 — 문 여닫는 소리  (python3 tools/6c_door.py)  sfx/door/dopen.ogg · dclose.ogg — 문이 움직이는 2.4 초에 맞춘 합성음 (lib/main 의 doors 와 같은 시간)"""
import numpy as np, subprocess, os; from scipy.signal import butter, sosfilt
SR = 44100; O = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sfx', 'door') + '/'; R = np.random.default_rng(7); T = 2.38
bp = lambda x, a, b: sosfilt(butter(2, [a, b], 'band', fs=SR, output='sos'), x)
def put(x, t, y, g=1.): i = int(t * SR); y = y[:len(x) - i]; x[i:i + len(y)] += g * y
def thud(d, fs, br, a=4000): u = np.arange(int(d * SR)) / SR; return sum(g * np.sin(2 * np.pi * f * u + p) * np.exp(-u * k) for f, k, g, p in fs) + br * bp(R.normal(size=len(u)), 300, a) * np.exp(-u * 70)
CLUNK = lambda: thud(.5, ((62, 13, 1., 0), (118, 19, .7, .4), (243, 30, .35, 1.), (512, 48, .18, 2.), (905, 70, .10, .5)), .5)      # 고무 테끼리 맞닿는 묵직한 쿵
LATCH = lambda: thud(.2, ((410, 60, .5, 0), (1130, 95, .4, 1.), (1870, 130, .22, .3)), .9, 6000)      # 잠금쇠의 철컥
def slide(up):                                         # 전동기의 윙 + 레일을 구르는 쉬익 · 느리게 출발해 빠르게 가다 끝에서 느려짐
    u = np.arange(int(T * SR)) / SR; v = np.clip(np.minimum(u / .35, (T - u) / .55), 0, 1); v = v * v * (3 - 2 * v); f = 150 + 210 * v; p = 2 * np.pi * np.cumsum(f) / SR
    m = (.30 * np.sin(p) + .20 * np.sin(2 * p + .4) + .10 * np.sin(3.02 * p) + .06 * np.sin(5.01 * p)) * v; n = bp(R.normal(size=len(u)), 250, 2400) * (.05 + .55 * v) * (1 + .25 * np.sin(2 * np.pi * 11 * u)); return m * .55 + n * .5
def air(d): u = np.arange(int(d * SR)) / SR; return bp(R.normal(size=len(u)), 1200, 5200) * np.exp(-u * 9) * np.clip(u * 200, 0, 1)
def room(x):                                           # 객실의 짧은 울림
    y = x.copy()
    for d, g in ((.013, .22), (.023, .17), (.037, .12), (.058, .08)): k = int(d * SR); y[k:] += g * x[:-k]
    return y
def save(n, x): x = np.tanh(x / np.abs(x).max() * 1.6) / np.tanh(1.6) * .88; subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-f', 'f32le', '-ar', str(SR), '-ac', '1', '-i', '-', '-c:a', 'libvorbis', '-q:a', '4', O + n + '.ogg'], input=x.astype('<f4').tobytes(), check=True)
os.makedirs(O, exist_ok=True)
x = np.zeros(int(3.4 * SR)); put(x, 0, LATCH(), .8); put(x, .05, air(.5), .35); put(x, .10, slide(1), .55); put(x, .16, slide(1), .22); put(x, T + .02, CLUNK(), .55); save('dopen', room(x))
x = np.zeros(int(3.6 * SR)); put(x, 0, slide(0), .55); put(x, .07, slide(0), .22); put(x, T - .05, CLUNK(), 1.25); put(x, T + .02, CLUNK(), .5); put(x, T + .16, LATCH(), .75); put(x, T + .25, air(.6), .30); put(x, T + .34, CLUNK(), .30); save('dclose', room(x))      # 마지막은 조금 늦게 닫히는 스크린도어
# KTX · ITX: 공기로 밀려 나와 옆으로 미끄러지는 문 — 쉬익 · 툭 · 낮은 미끄러짐 · 끝의 쿵
def hiss(d, k): u = np.arange(int(d * SR)) / SR; return bp(R.normal(size=len(u)), 700, 3200) * np.exp(-u * k) * np.clip(u * 60, 0, 1)
def glide(): u = np.arange(int(1.7 * SR)) / SR; v = np.sin(np.pi * u / 1.7) ** .7; return bp(R.normal(size=len(u)), 160, 1300) * v * .7 + .16 * np.sin(2 * np.pi * np.cumsum(95 + 45 * v) / SR) * v
x = np.zeros(int(3.4 * SR)); put(x, 0, hiss(.9, 4.), .75); put(x, .12, LATCH(), .45); put(x, .32, CLUNK(), .45); put(x, .5, glide(), .5); put(x, 2.22, CLUNK(), .4); save('kopen', room(x))
x = np.zeros(int(3.6 * SR)); put(x, 0, glide(), .5); put(x, 1.72, CLUNK(), .45); put(x, 1.85, hiss(1.1, 3.4), .8); put(x, T, CLUNK(), 1.1); put(x, T + .12, LATCH(), .5); save('kclose', room(x))
for n in ('dopen', 'dclose', 'kopen', 'kclose'): y = np.frombuffer(subprocess.run(['ffmpeg', '-loglevel', 'error', '-i', O + n + '.ogg', '-f', 'f32le', '-ac', '1', '-'], capture_output=True).stdout, '<f4'); print(n, round(len(y) / SR, 2), '초', [round(float(np.sqrt(np.mean(q ** 2))), 2) for q in np.array_split(y, 12)])
