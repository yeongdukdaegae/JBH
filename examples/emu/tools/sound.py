#!/usr/bin/env python3
"""구동음 합성  (python3 tools/sound.py → sfx/*.ogg · 들어 보기 sfx/demo_joint.mp3 · demo_smooth.mp3)
영구자석 동기 전동기(PMSM) + 2 레벨 VVVF 인버터: 세 상의 스위칭 파형을 만들고 → 회전 좌표의 리플 전류 → 전자기력 → 차체 울림 순으로 계산.
녹음이 아니라 계산한 소리. 변조 순서와 주파수 · 기어비 (109:14) 는 도쿄메트로 16000 계 자료 · 극수와 바뀌는 속도는 어림"""
import os, subprocess, numpy as np
from concurrent.futures import ProcessPoolExecutor
from scipy.signal import butter, fftconvolve, sosfilt, iirpeak, lfilter, resample_poly
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sfx'); FS = 44100; OV = 4; F4 = FS * OV
WH, GEAR, PP, PIN = .86, 109 / 14, 3, 14                   # 바퀴 지름 · 기어비 · 극쌍 · 작은 기어의 이 수
VMAX = 120.
# 속도 (km/h) ↔ 시각: 35 까지 3.0 km/h/s · 70 까지 정출력 · 그 위는 특성 영역 / 제동 3.5 km/h/s  (lib/emusound.jbl 과 같은 식)
T1, T2, T3 = 35 / 3, 35 / 3 + (70 ** 2 - 35 ** 2) / 210, 35 / 3 + (70 ** 2 - 35 ** 2) / 210 + (VMAX ** 3 - 70 ** 3) / 22050
def v_acc(t): return np.where(t < T1, 3 * t, np.where(t < T2, np.sqrt(np.maximum(35 ** 2 + 210 * (t - T1), 0)), np.cbrt(70 ** 3 + 22050 * (t - T2))))
def v_brk(t): return np.maximum(VMAX - 3.5 * t, 0)
fe_ = lambda v: v / 3.6 / (np.pi * WH) * GEAR * PP     # 전기 주파수 (120 km/h 에서 약 288 Hz)
# 도시바 IGBT-VVVF + PMSM (도쿄메트로 16000 계 앞 편성) 의 순서: 비동기 1000 Hz 에 250 Hz 를 겹친 화음 → 겹침 없는 1000 Hz → 3 펄스 → 1 펄스. 바뀌는 속도는 어림
ACC = [(0, 26, 'c'), (26, 86, 0), (86, 172, 3), (172, 999, 1)]       # 전기 주파수 구간별 ('c' 겹친 비동기 · 0 비동기 · N 펄스): 약 11 · 36 · 72 km/h
BRK = [(0, 22, 'c'), (22, 80, 0), (80, 165, 3), (165, 999, 1)]
FC, FO, BO = 1000., 250., 1.1                          # 반송파 · 겹치는 주파수 · 겹치는 깊이
def inverter(v, sched, load, seed):
    fe = fe_(v); th = 2 * np.pi * np.cumsum(fe) / F4; m = np.clip(.05 + fe / 170., 0, 1.12); rng = np.random.default_rng(seed); ph = [th - k * 2 * np.pi / 3 for k in range(3)]; zero = .16 * m * np.sin(3 * th); s = np.zeros((3, len(v)))
    for a, b, N in sched:
        k = (fe >= a) & (fe < b)
        if not k.any(): continue
        t_ = np.arange(k.sum()) / F4; asy = N in (0, 'c'); fc = FC * (1 + .003 * np.sin(2 * np.pi * 5.3 * t_)) if asy else N * fe[k]; pc = 2 * np.pi * np.cumsum(fc) / F4 + (BO * np.sin(2 * np.pi * FO * t_) if N == 'c' else 0) if asy else N * th[k]; tri = 2 / np.pi * np.arcsin(np.sin(pc)); w = np.maximum(2 * fc / F4, 1e-6)
        for q in range(3): r = m[k] * np.sin(ph[q][k]) + zero[k] if N != 1 else 9 * np.sin(ph[q][k]); s[q][k] = np.clip((r - (tri if N != 1 else 0)) / w, -1, 1)
    al = (2 * s[0] - s[1] - s[2]) / 3; be = (s[1] - s[2]) / np.sqrt(3); d = al * np.sin(th) - be * np.cos(th); q = al * np.cos(th) + be * np.sin(th); hp = butter(2, 90, 'high', fs=F4, output='sos')
    i_ = [sosfilt(hp, np.cumsum(sosfilt(hp, x)) / F4 * 2000) for x in (d, q)]                    # 전압 → 전류 리플 (인덕턴스)
    return resample_poly(i_[0] + load * .8 * i_[1], 1, OV)
def body(x, modes, dry):                               # 전동기 틀 · 대차 · 차체의 울림
    y = dry * x
    for f, Q, g in modes: b, a = iirpeak(f, Q, fs=FS); y = y + g * lfilter(b, a, x)
    return y
MODES = [(210, 2.5, .8), (420, 3, 1.1), (760, 3.5, .8), (1150, 4, .35)]                # 높은 울림은 뺌
def noise(n, seed): return np.random.default_rng(seed).standard_normal(n)
def bp(x, a, b, o=2): return sosfilt(butter(o, [a, b], 'band', fs=FS, output='sos'), x)
def room(x, seed, mix=.34):                            # 차 밑과 노반에 부딪혀 돌아오는 짧은 울림
    t = np.arange(int(.32 * FS)) / FS; h = sosfilt(butter(2, [90, 1900], 'band', fs=FS, output='sos'), noise(len(t), seed) * np.exp(-t * 17)) * np.minimum(t / .004, 1); h /= np.sqrt(np.sum(h ** 2)); return (1 - mix * .5) * x + mix * 1.4 * fftconvolve(x, h)[:len(x)]
def motor(vf, dur, sched, load, seed):                 # 전동기 둘이 미세하게 어긋나 맥놀이를 냄
    t4 = np.arange(int(dur * F4)) / F4; t = np.arange(len(t4) // OV) / FS; v = vf(t); e = 0.
    for k, (dw, g) in enumerate(((1., 1.), (1.0035, .55))): e = e + g * inverter(vf(t4) * dw, sched, load, seed + k)[:len(t)]
    e = body(e, MODES, .25); e = sosfilt(butter(4, 950, 'low', fs=FS, output='sos'), e); env = np.sqrt(sosfilt(butter(1, 3, 'low', fs=FS, output='sos'), e ** 2).clip(1e-9)); e = e / (env + .35 * np.median(env)) ** .72      # 크기 차이를 반쯤 고름
    e *= np.interp(v, [0, .4, 6, 45, 75, 120], [0, .75, 1, .9, .55, .36]); fr = v / 3.6 / (np.pi * WH) * GEAR; pm = 2 * np.pi * np.cumsum(fr) / FS; gw = np.interp(v, [0, 8, 30, 60, 90, 120], [0, .10, .32, .50, .46, .38])
    gear = gw * (np.sin(PIN * pm) * (1 + .25 * np.sin(pm)) + .16 * np.sin(2 * PIN * pm + .6) + .6 * np.sin(PIN * pm / 2 + 1.1) + .30 * np.sin(PIN * 1.003 * pm)) * (1 + .15 * bp(noise(len(t), seed + 9), 2, 9) * 40)          # 기어 물림
    hum = np.interp(v, [0, 3, 40, 120], [0, .45, .75, .45]) * (np.sin(6 * PP * pm) + .25 * np.sin(12 * PP * pm) + .4 * np.sin(2 * PP * pm))                                                       # 자석의 코깅 · 전자기 맥동
    y = .62 * e / np.sqrt(np.mean(e ** 2)) * .30 + .115 * gear + .055 * hum; fl = bp(noise(len(t), seed + 20), 150, 1100); fl /= np.std(fl); y = y * (1 + .10 * bp(noise(len(t), seed + 21), 3, 14) * 30) + .012 * fl * np.interp(v, [0, 30, 120], [0, .8, 1.8])
    return .82 * sosfilt(butter(2, 1500, 'low', fs=FS, output='sos'), room(y, 77 + seed)), v
def loop(x, n):                                        # 끝을 앞과 겹쳐 이음매 없는 되풀이
    f = len(x) - n; w = np.linspace(0, np.pi / 2, f); y = x[:n].copy(); y[:f] = x[:f] * np.sin(w) + x[n:] * np.cos(w); return y
def rolling():                                         # 바퀴 · 레일: 크기는 게임이 속도로 조절
    n = 8 * FS; x = noise(n + FS, 5); y = 1.0 * bp(x, 45, 170) + .75 * bp(noise(n + FS, 6), 180, 620) + .28 * bp(noise(n + FS, 7), 700, 1600); y *= 1 + .16 * bp(noise(n + FS, 8), .4, 2.5) * 80; return loop(y / np.std(y) * .13, n)
def wind():
    n = 8 * FS; y = bp(noise(n + FS, 15), 300, 2200, 1) + .5 * bp(noise(n + FS, 16), 90, 400); return loop(y / np.std(y) * .10, n)
def idle():                                            # 정차 중: 보조 전원 · 송풍기
    n = 8 * FS; t = np.arange(n + FS) / FS; y = .5 * np.sin(2 * np.pi * 120 * t) + .22 * np.sin(2 * np.pi * 240 * t) + .10 * np.sin(2 * np.pi * 360 * t); y = y * .045 + .035 * bp(noise(len(t), 25), 150, 900) / np.std(bp(noise(len(t), 25), 150, 900)); return loop(y, n)
def release(): n = int(1.7 * FS); t = np.arange(n) / FS; return bp(noise(n, 35), 500, 3200, 1) * np.minimum(t / .015, 1) * (np.exp(-t * 3.2) + .25 * np.exp(-((t - .9) / .12) ** 2)) * .35      # 제동 풀림
WB, RAIL = 2.1, 25.                                    # 대차의 축 사이 · 레일 한 토막 (m)
JV = (10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120)
AX = ((6.9, 1.), (-6.9, 1.), (-13.1, .5), (-26.9, .25))                                       # 맨 앞 차에서 듣는 대차의 자리와 크기 (lib/emusound.jbl 과 같음)
def hit(seed, v):                                      # 바퀴 하나가 이음매를 밟음: 묵직한 쿵 + 짧은 쇳소리
    n = int(.42 * FS); t = np.arange(n) / FS; r = np.random.default_rng(seed); y = 1.0 * np.sin(2 * np.pi * (62 + 26 * np.exp(-t * 40)) * t) * np.exp(-t * 17) + .55 * np.sin(2 * np.pi * 148 * t + 1) * np.exp(-t * 26) + .30 * np.sin(2 * np.pi * 318 * t) * np.exp(-t * 38)
    c = bp(r.standard_normal(n), 380, 1500); y += (.22 + .16 * v / 120) * c / c.std() * np.exp(-t * 75) + .10 * bp(r.standard_normal(n), 120, 420) * 6 * np.exp(-t * 20); return y * np.minimum(t / .0015, 1) * np.minimum((n - np.arange(n)) / 900, 1)
def joint(v):                                          # 대차 하나 (축 둘) 가 지나는 '덜컹'
    g = int(WB / (v / 3.6) * FS); a, b = hit(100 + v, v), hit(300 + v, v); y = np.zeros(g + len(b)); y[:len(a)] += a; y[g:] += .86 * b; return room(y, 55, .22) * (.25 + .30 * (v / 120) ** .7)
def joints(v):                                         # 들어 보기용: 속도 곡선을 따라 모든 대차의 이음매 소리를 늘어놓음
    x = np.cumsum(v / 3.6) / FS; y = np.zeros(len(v) + 3 * FS); J = {u: joint(u) for u in JV}
    for z, g in AX:
        k = np.floor((x + z - RAIL / 2) / RAIL)
        for i in np.nonzero(np.diff(k))[0]:
            if v[i] > 4: s = J[min(JV, key=lambda u: abs(u - v[i]))]; y[i:i + len(s)] += g * s[:len(y) - i]
    return y[:len(v)]
def save(name, x, st=None):
    x = np.tanh(x * 1.15) / 1.15; st = x if st is None else st; p = subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-f', 'f32le', '-ar', str(FS), '-ac', '1', '-i', '-', *(('-c:a', 'libvorbis', '-q:a', '5') if name.endswith('ogg') else ('-b:a', '192k')), os.path.join(OUT, name)], input=x.astype('<f4').tobytes(), check=True); print(name, '%.2f 초 최대 %.2f 평균 %.3f' % (len(x) / FS, np.abs(x).max(), np.sqrt(np.mean(x ** 2))))
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    with ProcessPoolExecutor(2) as ex: fa = ex.submit(motor, v_acc, T3, ACC, 1., 1); fb = ex.submit(motor, v_brk, VMAX / 3.5 + 4, BRK, .8, 3); (A, va), (B, vb) = fa.result(), fb.result()
    for u in JV: save(f'joint{u}.ogg', joint(u))
    B *= .9; r, w, i, p = rolling(), wind(), idle(), release()
    save('accel.ogg', A); save('brake.ogg', B); save('roll.ogg', r); save('wind.ogg', w); save('idle.ogg', i); save('release.ogg', p)
    # 들어 보기: 정차 2 초 → 120 km/h 까지 가속 → 6 초 타행 → 정차
    n8 = len(A); b8 = 0; z = np.zeros; fd = int(.15 * FS); a8 = A[:n8].copy(); a8[-fd:] *= np.linspace(1, 0, fd); q8 = B[b8:int((VMAX / 3.5 + .5) * FS)].copy(); q8[:fd] *= np.linspace(0, 1, fd)
    mo = np.concatenate([z(2 * FS), a8, z(6 * FS), q8, z(2 * FS)]); v = np.concatenate([z(2 * FS), va[:n8], np.full(6 * FS, VMAX), vb[b8:int((VMAX / 3.5 + .5) * FS)], z(2 * FS)]); R = lambda x: np.resize(x, len(mo)); mix = mo + R(r) * (v / 80) ** 1.2 * .9 + R(w) * (v / 80) ** 2.2 * .55 + R(i) * .8; mix[int(1.2 * FS):int(1.2 * FS) + len(p)] += p * .6; mix[-int(1.9 * FS):-int(1.9 * FS) + len(p)] += p * .7; save('demo_smooth.mp3', mix * .9); save('demo_joint.mp3', (mix + joints(v)) * .9)
