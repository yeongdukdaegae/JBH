#!/usr/bin/env python3
"""구동음 합성  (python3 tools/sound.py → sfx/*.ogg · 들어 보기 sfx/listen/*.mp3)
부산 1 호선 우진산전 신차 (IGBT · 영구자석 동기 전동기) 녹음을 재서 맞춤: 전기 주파수 fe 를 따라가며 음 (차수) 마다의 세기 · 퍼진 반송파의 띠 · 굴림소리의 빛깔을 잰 값이 아래 표.
녹음에서 기어 음이 fe 의 14/3 배, 자기음이 6 · 12 · 18 배로 나와 극쌍 3 · 작은 기어 14 이를 확인. 녹음 자체는 들어 있지 않고 모두 계산한 소리. 1.1 kHz 위는 듣기 편하게 더 낮춤"""
import os, subprocess, numpy as np
from concurrent.futures import ProcessPoolExecutor
from scipy.signal import butter, fftconvolve, sosfilt
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sfx'); FS = 44100
WH, GEAR, PP, PIN = .86, 99 / 14, 3, 14                   # 바퀴 지름 · 기어비 · 극쌍 · 작은 기어의 이 수
VMAX = 120.
# 속도 (km/h) ↔ 시각: 35 까지 3.0 km/h/s · 70 까지 정출력 · 그 위는 특성 영역 / 제동 3.5 km/h/s  (lib/emusound.jbl 과 같은 식)
T1, T2, T3 = 35 / 3, 35 / 3 + (70 ** 2 - 35 ** 2) / 210, 35 / 3 + (70 ** 2 - 35 ** 2) / 210 + (VMAX ** 3 - 70 ** 3) / 22050
def v_acc(t): return np.where(t < T1, 3 * t, np.where(t < T2, np.sqrt(np.maximum(35 ** 2 + 210 * (t - T1), 0)), np.cbrt(70 ** 3 + 22050 * (t - T2))))
def v_brk(t): return np.maximum(VMAX - 3.5 * t, 0)
fe_ = lambda v: v / 3.6 / (np.pi * WH) * GEAR * PP     # 전기 주파수 (120 km/h 에서 약 262 Hz)
G = [0, 8, 20, 35, 45, 55, 65, 75, 90, 105, 120, 155, 262]                                    # fe (Hz) 눈금 · 155 (71 km/h) 위는 이어 그림
OD = {14 / 3: [-60, -38, -31, -19, -20, -21, -26, -28, -28, -28, -27, -29, -37],              # 기어 물림: 으뜸가는 소리
      7 / 3: [-60, -42, -40, -35, -31, -34, -33, -32, -31, -27, -31, -36, -35], 2: [-60, -42, -44, -36, -31, -31, -31, -32, -29, -26, -28, -32, -31], 4 / 3: [-60, -44, -44, -42, -38, -33, -26, -29, -32, -34, -34, -34, -30],
      28 / 3: [-70, -53, -50, -44, -47, -52, -50, -46, -41, -41, -41, -49, -58], 6: [-60, -37, -41, -34, -31, -38, -39, -33, -41, -36, -36, -44, -50]}
SY = {10: [-52, -46, -52, -52, -53, -50, -50, -62], 12: [-37, -38, -42, -46, -52, -51, -56, -64], 18: [-36, -41, -46, -49, -50, -52, -53, -64], 24: [-53, -55, -54, -52, -51, -52, -60, -70], 30: [-55, -52, -45, -43, -55, -62, -68, -80], 48: [-47, -55, -62, -72, -72, -73, -80, -90]}      # 동기 펄스: fe 50 Hz 위에서만 (G 의 55 부터)
FS1, FS2 = 20., 50.                                    # 센 반송파 띠가 사라지는 fe · 동기 펄스로 넘어가는 fe
def noise(n, seed): return np.random.default_rng(seed).standard_normal(n)
def bp(x, a, b, o=2): return sosfilt(butter(o, [a, b], 'band', fs=FS, output='sos'), x)
def room(x, seed, mix=.34):                            # 차 밑과 노반에 부딪혀 돌아오는 짧은 울림
    t = np.arange(int(.32 * FS)) / FS; h = sosfilt(butter(2, [90, 1900], 'band', fs=FS, output='sos'), noise(len(t), seed) * np.exp(-t * 17)) * np.minimum(t / .004, 1); h /= np.sqrt(np.sum(h ** 2)); return (1 - mix * .5) * x + mix * 1.4 * fftconvolve(x, h)[:len(x)]
def motor(vf, dur, brk, seed, load=1.):              # load: 힘을 쓰는 정도 (정속 · 타행은 작게)
    t = np.arange(int(dur * FS)) / FS; v = vf(t); fe = fe_(v); th = 2 * np.pi * np.cumsum(fe) / FS; y = np.zeros(len(t)); rng = np.random.default_rng(seed); soft = lambda c, w: 1 / (1 + np.exp(-(fe - c) / w)); on = soft(FS2 - 5 * brk, .25)
    def tone(o, db, gate, wob):                        # 차수 o 의 음 하나 · 느린 떨림
        f = o * fe; g = 10 ** ((db - 10 * np.log2(np.maximum(f, 1100) / 1100)) / 20) * gate * (f < 9000); w = bp(rng.standard_normal(len(t)), .6, 5, 1); w /= w.std(); return g * (1 + wob * np.clip(w, -2, 2)) * (np.sin(o * th + rng.uniform(0, 6)) + (.45 * np.sin(o * 1.0025 * th + rng.uniform(0, 6)) if o < 5 else 0))
    up = 4.5 * load ** 2                               # 힘을 쓸 때: 낮은 차수 (기어 · 회전력) 를 더 키움 · 1.1 kHz 위는 그대로
    for o, a in OD.items(): y += tone(o, np.interp(fe, G, a) + up * (1 - np.clip((o * fe - 600) / 500, 0, 1)), np.minimum(fe / 6, 1) * load, .28)
    y += tone(1, np.interp(fe, G[:13], [-60, -40, -34, -30, -28, -27, -27, -27, -27, -28, -29, -31, -36]) + up, load, .22)      # 몸으로 느끼는 낮은 울림
    gr = bp(noise(len(t), seed + 9), 55, 240); y += 10 ** (-29 / 20) * load ** 2.2 * gr / gr.std() * np.minimum(fe / 10, 1) * (1 + .5 * np.sin(th)) * np.interp(fe, [0, 60, 160, 440], [1, 1, .7, .4])      # 토크로 떠는 차체의 으르렁
    for o, a in SY.items(): y += load ** 1.6 * tone(o, np.interp(fe, G[5:], a) + (4 if brk and o == 18 else 0), on, .18)
    low = 1 - soft(FS1 - 5 * brk, .4); mid = (1 - low) * (1 - on)                              # 저속: 흩어진 반송파라 음이 아니라 띠로 들림
    for a, b, db, g in ((600, 860, -33, low), (2490, 2750, -53, low), (1200, 1530, -52, mid), (600, 860, -49, mid)): n = bp(noise(len(t), seed + int(a)), a, b, 5); y += 10 ** (db / 20) * n / n.std() * g
    y = 3.6 * room(y, 77 + seed, .26); k = 1 + .5 * load ** 2; y = np.tanh(k * y) / k ** .45; return sosfilt(butter(3, 1150, 'low', fs=FS, output='sos'), y), v      # 눌러서 묵직하게 (작은 소리가 커지고 꼭대기는 안 넘침)
def loop(x, n):                                        # 끝을 앞과 겹쳐 이음매 없는 되풀이
    f = len(x) - n; w = np.linspace(0, np.pi / 2, f); y = x[:n].copy(); y[:f] = x[:f] * np.sin(w) + x[n:] * np.cos(w); return y
SPEC = ([31, 45, 63, 90, 125, 180, 250, 355, 500, 710, 1000, 1400, 2000, 2800, 5600, 20000], [-31, -33, -32, -28, -34, -35, -35, -45, -47, -49, -57, -62, -68, -75, -92, -120])                   # 71 km/h 굴림소리의 스펙트럼 (dB)
def rolling(L=8):                                         # 바퀴 · 레일: 크기는 게임이 속도로 조절
    n = L * FS; X = np.fft.rfft(noise(n + FS, 5)); f = np.maximum(np.fft.rfftfreq(n + FS, 1 / FS), 1); X *= 10 ** (np.interp(np.log(f), np.log(SPEC[0]), SPEC[1], left=-60) / 20); y = np.fft.irfft(X); y *= 1 + .16 * bp(noise(n + FS, 8), .4, 2.5) * 80; return loop(y / np.std(y) * .15, n)
def wind(L=8):
    n = L * FS; y = bp(noise(n + FS, 15), 200, 900, 1) + .5 * bp(noise(n + FS, 16), 90, 400); return loop(y / np.std(y) * .10, n)
def idle(L=8):                                            # 정차 중: 보조 전원 · 송풍기
    n = L * FS; t = np.arange(n + FS) / FS; y = .5 * np.sin(2 * np.pi * 120 * t) + .22 * np.sin(2 * np.pi * 240 * t) + .10 * np.sin(2 * np.pi * 360 * t); y = y * .045 + .035 * bp(noise(len(t), 25), 150, 900) / np.std(bp(noise(len(t), 25), 150, 900)); return loop(y, n)
def release(): n = int(1.7 * FS); t = np.arange(n) / FS; return bp(noise(n, 35), 500, 3200, 1) * np.minimum(t / .015, 1) * (np.exp(-t * 3.2) + .25 * np.exp(-((t - .9) / .12) ** 2)) * .35      # 제동 풀림
WB, RAIL = 2.1, 25.                                    # 대차의 축 사이 · 레일 한 토막 (m)
JV = (10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120)
AX = ((6.9, 1.), (-6.9, 1.), (-13.1, .55), (-26.9, .3))                                       # 맨 앞 차에서 듣는 대차의 자리와 크기 (lib/emusound.jbl 과 같음)
# 이음매: 잰 녹음의 충격 세기 (dB) 와 여운 (초) — 160 ~ 350 Hz 가 0.1 초 넘게 남고 550 Hz 위는 짧은 '탁'
JF = ([45, 75, 120, 200, 290, 450, 700, 1150, 1900, 3000], [-24, -19, -20, -15, -16, -20, -21, -24, -35, -48], [.075, .070, .060, .055, .045, .030, .014, .008, .005, .003])
NM = 420; MR = np.random.default_rng(7); MF = 45 * (3000 / 45) ** ((np.arange(NM) + MR.random(NM)) / NM); MP = MR.standard_normal(NM); LF = np.log(JF[0])       # 차체 · 대차 · 레일의 진동 모드 (늘 같은 차라 고정)
MA = 10 ** (np.interp(np.log(MF), LF, JF[1]) / 20) * MP; MT = np.exp(np.interp(np.log(MF), LF, np.log(JF[2])))
def strike(rng, hard):                                 # 모드 묶음을 한 번 때림: 때리는 자리가 조금씩 달라 매번 빛깔이 다름
    n = int(.6 * FS); t = np.arange(n) / FS; y = np.zeros(n); a = MA * (1 + .45 * rng.standard_normal(NM)) * np.where(MF > 600, hard, 1.)
    for f, g, d in zip(MF, a, MT * rng.uniform(.85, 1.2, NM)): m = min(n, int(d * 9 * FS)); u = t[:m]; y[:m] += g * np.sin(2 * np.pi * f * u) * np.exp(-u / d) * (1 - np.exp(-u * f * 1.6))
    return y
def hit(rng, v):                                       # 바퀴 하나: 앞 레일 끝에서 떨어짐 → 다음 레일 머리를 때림 · 좌우 레일이 몇 ms 어긋남 · 뒤이어 바닥 판이 잘게 떪
    n = int(.75 * FS); y = np.zeros(n); hard = .7 + .6 * v / 120; drop = .024 / max(v / 3.6, 3)
    for dt, g, h in ((0, .35, .5), (drop + .002, 1., hard), (drop + .002 + rng.uniform(.002, .009), .7, hard * .8)): k = int(dt * FS); z = strike(rng, h); y[k:k + len(z)] += g * z[:n - k]
    for _ in range(5): k = int(rng.uniform(.02, .11) * FS); m = int(.012 * FS); y[k:k + m] += .035 * rng.uniform(.3, 1) * bp(rng.standard_normal(m + 400), 500, 1500)[400:] * np.exp(-np.arange(m) / FS * 300)
    return y
def joint(v, var=0, far=False):                        # 대차 하나 (축 둘): 두 번째 축은 조금 작고 빛깔이 다름 · far = 옆 차의 대차 (벽을 거쳐 먹먹함)
    rng = np.random.default_rng(1000 * v + var + 500 * far); g = int(WB / (v / 3.6) * FS); a, b = hit(rng, v), hit(rng, v); y = np.zeros(g + len(b)); y[:len(a)] += a; y[g:] += rng.uniform(.72, .92) * b; y = room(y, 55, .30)
    if far: y = room(sosfilt(butter(2, 420, 'low', fs=FS, output='sos'), y), 91, .5)
    y /= np.abs(y).max(); y = np.tanh(1.5 * y) / np.tanh(1.5) * (.38 + .54 * v / 120) * rng.uniform(.88, 1.); n = min(len(y), g + int(.45 * FS)); y = y[:n]; e = int(.08 * FS); y[-e:] *= np.linspace(1, 0, e) ** 2; return y
CV = tuple(range(10, 121, 5))                          # 정속 · 타행: 5 km/h 마다 되풀이 소리 하나
def cruise(u, n=5): return loop(motor(lambda t: float(u) + (.5 * np.sin(2 * np.pi * t / n) + .35 * np.sin(6 * np.pi * t / n + u) if n > 5 else 0. * t), n + 1, 0, 40 + u, .55)[0], n * FS)      # 긴 것은 음높이가 아주 조금씩 오르내림
def job(q): return q, joint(*q[1:]) if q[0] == 'j' else cruise(q[1])
def joints(v, J):                                         # 들어 보기용: 속도 곡선을 따라 모든 대차의 이음매 소리를 늘어놓음
    x = np.cumsum(v / 3.6) / FS; y = np.zeros(len(v) + 3 * FS); rng = np.random.default_rng(3)
    for z, g in AX:
        k = np.floor((x + z - RAIL / 2) / RAIL)
        for i in np.nonzero(np.diff(k))[0]:
            if v[i] > 4: s = J[min(JV, key=lambda u: abs(u - v[i])), int(rng.integers(3)) if abs(z) < 7 else 0, abs(z) > 7]; y[i:i + len(s)] += g * s[:len(y) - i]
    return y[:len(v)]
def save(name, x, st=None):
    x = np.tanh(x * 1.15) / 1.15; st = x if st is None else st; p = subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-f', 'f32le', '-ar', str(FS), '-ac', '1', '-i', '-', *(('-c:a', 'libvorbis', '-q:a', '5') if name.endswith('ogg') else ('-b:a', '192k')), os.path.join(OUT, name)], input=x.astype('<f4').tobytes(), check=True); print(name, '%.2f 초 최대 %.2f 평균 %.3f' % (len(x) / FS, np.abs(x).max(), np.sqrt(np.mean(x ** 2))))
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    with ProcessPoolExecutor(4) as ex:
        fa = ex.submit(motor, v_acc, T3, 0, 1); fb = ex.submit(motor, v_brk, VMAX / 3.5 + 4, 1, 3); K = dict(ex.map(job, [('j', u, w, False) for u in JV for w in range(3)] + [('j', u, 0, True) for u in JV] + [('c', u) for u in CV])); (A, va), (B, vb) = fa.result(), fb.result()
    J = {q[1:]: x for q, x in K.items() if q[0] == 'j'}; [save(f'joint{u}{"f" if h else "abc"[w]}.ogg', x) for (u, w, h), x in J.items()]; [save(f'cruise{u}.ogg', K['c', u]) for u in CV]
    r, w, i, p = rolling(), wind(), idle(), release(); save('accel.ogg', A); save('brake.ogg', B); save('roll.ogg', r); save('wind.ogg', w); save('idle.ogg', i); save('release.ogg', p)
    # 들어 보기 (sfx/listen): 가속 · 정속 · 감속을 따로, 이음매 있음 · 없음
    os.makedirs(OUT + '/listen', exist_ok=True); R = lambda x, n: np.resize(x, n); z = np.zeros
    def scene(name, mo, v, at=None):
        n = len(mo); m = mo * .8 + R(r, n) * (v / 80) ** .8 * .8 + R(w, n) * (v / 80) ** 2.2 * .3 + R(i, n) * .8; f = int(.4 * FS)
        if at is not None: k = int(at * FS) % n; m[k:k + len(p)] += p[:n - k] * .65
        for tag, x in (('smooth', m), ('joint', m + joints(v, J))): x = x * .9; x[:f] *= np.linspace(0, 1, f); x[-f:] *= np.linspace(1, 0, f); save(f'listen/{name}_{tag}.mp3', x)
    b = B[:int((VMAX / 3.5 + .5) * FS)]; scene('1_accel', np.concatenate([z(2 * FS), A]), np.concatenate([z(2 * FS), va]), 1.2); scene('3_brake', np.concatenate([b, z(2 * FS)]), np.concatenate([vb[:len(b)], z(2 * FS)]), -1.9)
    for u in (60, 90, 120): scene(f'2_cruise{u}', R(K['c', u], 25 * FS), np.full(25 * FS, float(u)))
