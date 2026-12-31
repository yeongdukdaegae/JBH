#!/usr/bin/env python3
"""6 단계 — 안내방송 (한국어 · 영어) · 도착 알림음 · 문 닫힘 주의   (python3 tools/6_voice.py <모델 폴더>)
목소리 = Supertonic 3 (OpenRAIL-M) 를 sherpa-onnx 로 직접 합성 · 알림음 = 사인파로 직접 만든 가락 · 결과 sfx/ann/*.ogg"""
import sys, os, subprocess, numpy as np; from scipy.signal import butter, sosfilt; from concurrent.futures import ProcessPoolExecutor
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); O = R + '/sfx/ann/'; M = sys.argv[1].rstrip('/') + '/' if len(sys.argv) > 1 else ''; SR = 44100
ST = [('청량리', 'Cheongnyangni', '1호선, 경의중앙선, 경춘선이나 수인분당선', 'IT'), ('답십리', 'Dapsimni', '5호선', ''), ('성수', 'Seongsu', '2호선', ''), ('청담사거리', 'Cheongdam sageori', '7호선', ''), ('종합운동장', 'Sports Complex', '2호선이나 9호선', 'IT'), ('수서', 'Suseo', '3호선, 수인분당선이나 동부선', 'IT'), ('자곡', 'Jagok', '', ''), ('세곡', 'Segok', '', ''), ('고등', 'Godeung', '', ''), ('금토', 'Geumto', '', ''), ('삼평', 'Sampyeong', '신분당선', ''), ('판교', 'Pangyo', '신분당선이나 경강선', 'KIT'), ('성남', 'Seongnam', '경강선', ''), ('서현', 'Seohyeon', '수인분당선이나 오포지선', 'T'), ('분당', 'Bundang', '', ''), ('내정', 'Naejeong', '', ''), ('한솔', 'Hansol', '', ''), ('구미', 'Gumi', '', ''), ('단국대', 'Dankook University', '', ''), ('마북', 'Mabuk', '', ''), ('언남', 'Eonnam', '', ''), ('기흥', 'Giheung', '수인분당선이나 에버라인', 'KIT'), ('보라', 'Bora', '', ''), ('고매', 'Gomae', '', ''), ('영천', 'Yeongcheon', '', ''), ('동탄', 'Dongtan', '', 'KIT'), ('여울', 'Yeoul', '', ''), ('송동', 'Songdong', '', ''), ('남사', 'Namsa', '', 'T'), ('공도', 'Gongdo', '', 'T'), ('분당', 'Bundang', '', ''), ('율동공원', 'Yuldong Park', '', ''), ('신현', 'Sinhyeon', '', ''), ('능평', 'Neungpyeong', '', ''), ('오포', 'Opo', '', '')]
ROUTE = [('청량리', '기흥', '완행'), ('기흥', '공도', '완행'), ('판교', '공도', '급행'), ('판교', '오포', '완행'), ('판교', '오포', '급행'), ('판교', '송동', '신분당선 직결 급행'), ('판교', '기흥', '신분당선 직결 급행'), ('수서', '기흥', '동부선 직결 완행'), ('기흥', '공도', '급행'), ('청량리', '수서', '완행'), ('청량리', '판교', '완행'), ('판교', '기흥', '완행'), ('기흥', '동탄', '완행'), ('수서', '판교', '동부선 직결 완행')]      # lib/line.jbl 의 계통 1 ~ 14 과 같은 차례
INNER = (0, 2, 4, 5, 8, 11, 13, 15, 18, 21, 23, 25, 27, 28, 29, 30, 32, 34)      # 완행이 바깥 선로에 서서 (좌측통행) 오른쪽 문이 열리는 역
PASS = (0, 2, 4, 5, 8, 11, 13, 15, 18, 21, 23, 25, 27, 28, 29, 32)      # 급행 선로가 따로 있는 역: 급행은 왼쪽 문
FASTS = (0, 2, 4, 5, 6, 9, 11, 13, 15, 18, 21, 23, 25, 27, 28, 29, 32, 34)      # 급행이 서는 역
def lines():
    T = {}; left = lambda i, x: i not in INNER or (x and i in PASS); f = lambda i, x=0: '왼' if left(i, x) else '오른'; fe = lambda i, x=0: 'left' if left(i, x) else 'right'
    for i, (n, e, tr, x) in enumerate(ST):
        T[f'next{i + 1}'] = [('ko', f'다음 역은 {n}, {n}역입니다.')]; a = [('ko', f'이번 역은 {n}, {n}역입니다. 내리실 문은 {f(i)}쪽입니다.')]
        if tr: a.append(('ko', f'{tr}으로 갈아타실 고객께서는 이번 역에서 내리시기 바랍니다.'))
        if n in ('성수', '종합운동장', '수서', '자곡', '금토', '판교', '서현', '내정', '단국대', '기흥', '고매', '동탄', '송동', '남사') and i < 30: a.append(('ko', '급행 열차를 이용하실 고객께서는 이번 역에서 갈아타시기 바랍니다.'))
        if 'K' in x: a.append(('ko', '아울러, 빠르고 편안한 케이티엑스를 이용하실 고객께서는 이번 역에서 갈아타시기 바랍니다.'))
        if 'I' in x: a.append(('ko', '대전, 부산, 포항, 목포, 홍성, 천안 방면으로 가실 고객께서는 이번 역에서 아이티엑스로 갈아타시기 바랍니다.'))
        if 'T' in x: a.append(('ko', '신청주, 진천, 대전 방면으로 가실 고객께서는 이번 역에서 특급 열차로 갈아타시기 바랍니다.'))
        if i in FASTS and i in PASS:
            c = [(l, t.replace('오른쪽', '왼쪽') if k == 0 else t.replace('급행 열차를', '완행 열차를')) for k, (l, t) in enumerate(a)]; T[f'this{i + 1}f'] = c + [('en', f'This stop is {e}, {e}. The doors are on your left.')]
        if i in FASTS and i in PASS: T[f'this{i + 1}x'] = [(l, t.replace('급행 열차를', '완행 열차를')) for l, t in a] + [('en', f'This stop is {e}, {e}. The doors are on your {fe(i)}.')]      # 급행이 완행 승강장에 설 때
        elif i in FASTS: T[f'this{i + 1}f'] = [(l, t.replace('급행 열차를', '완행 열차를')) for l, t in a] + [('en', f'This stop is {e}, {e}. The doors are on your {fe(i)}.')]
        a.append(('en', f'This stop is {e}, {e}. The doors are on your {fe(i)}.')); T[f'this{i + 1}'] = a
    for i, x in [(i, x) for i in (0, 5, 11, 21, 25, 27, 29, 34) for x in (0, 1)]: n, e = ST[i][:2]; T[f'end{i + 1}' + 'f' * x] = [('ko', f'이번 역은 이 열차의 마지막 역인 {n}, {n}역입니다. 내리실 문은 {f(i, x)}쪽입니다.'), ('ko', '두고 내리는 물건이 없는지 다시 한번 확인하시기 바랍니다. 이용해 주셔서 고맙습니다.'), ('en', f'This is the last stop, {e}. The doors are on your {fe(i, x)}. Thank you.')]
    for k, (a, b, w) in enumerate(ROUTE):
        for d, x in ((1, b), (-1, a)):
            T[f'go{k + 1}{"a" if d > 0 else "b"}'] = [('ko', f'이 열차는 {x}, {x}행 {w}열차입니다.')]
    for q in (4, 5, 6, 7): T[f'wait{q}'] = [('ko', f'안내 말씀 드립니다. 뒤따라오는 열차를 먼저 보내기 위해, 이 역에서 약 {"사오육칠"[q - 4]} 분간 정차하겠습니다. 바쁘신 고객께서는 양해하여 주시기 바랍니다.')]
    T['side'] = [('ko', '안내 말씀 드립니다. 앞서 가는 열차가 승강장에 있어, 이 열차는 이번 역에서 일반열차 승강장에 정차하겠습니다.')]
    T['door'] = [('ko', '출입문이 닫힙니다. 한 걸음 물러서 주시기 바랍니다.')]; return T
def bell(f, t, d=1.2, a=.3): n = int(SR * (t + d)) + 2; x = np.zeros(n); u = np.arange(int(SR * d)) / SR; x[int(SR * t):int(SR * t) + len(u)] = a * (1 - np.exp(-u * 700)) * (np.sin(2 * np.pi * f * u) * np.exp(-u * 3.2) + .32 * np.sin(4 * np.pi * f * u) * np.exp(-u * 6) + .16 * np.sin(2 * np.pi * 3.01 * f * u) * np.exp(-u * 11)); return x
def mix(*q): n = max(map(len, q)); x = np.zeros(n); [x.__setitem__(slice(0, len(p)), x[:len(p)] + p) for p in q]; return x
def arrive(): return mix(*[bell(f, t) for f, t in ((523.25, 0), (659.26, .24), (783.99, .48), (659.26, .78), (1046.5, 1.02))])      # 도착 알림: 직접 지은 다섯 음
def closing(): return mix(*[bell(f, .30 * k, .55, .30) for k, f in enumerate((880, 698.46) * 4)])      # 문 닫힘 주의: 두 음을 네 번
def pa(x):                                              # 객실 스피커: 200 ~ 6500 Hz · 짧은 울림
    x = sosfilt(butter(2, [200, 6500], 'band', fs=SR, output='sos'), x); y = np.r_[x, np.zeros(int(.25 * SR))]; z = y.copy()
    for d, g in ((.011, .20), (.019, .15), (.031, .11), (.047, .08), (.071, .05)): k = int(d * SR); z[k:] += g * y[:-k]
    return z
def pace(x, n):                                         # 말 빠르기: 1 초에 5.3 글자 · 쉼표에서 0.36 초 (참고 녹음을 잰 값) · n = 글자 수 (0 이면 1.08 배)
    h = SR // 100; e = np.sqrt(np.convolve(x ** 2, np.ones(2 * h) / (2 * h), 'same'))[::h]; q = e < e.max() * .03; d = np.flatnonzero(np.diff(np.r_[0, q.astype(int), 0])); gap = [(a * h, b * h) for a, b in zip(d[::2], d[1::2]) if b - a > 15 and a > 8 and b < len(q) - 8]; seg = []; p = 0
    for a, b in gap: seg.append(x[p:a + h]); p = b - h
    seg.append(x[p:]); k = 1.08 if not n else np.clip(sum(map(len, seg)) / SR / (n / 5.3), .8, 1.35); out = []
    for i, y in enumerate(seg):
        r = subprocess.run(['ffmpeg', '-loglevel', 'error', '-f', 'f32le', '-ar', str(SR), '-ac', '1', '-i', '-', '-af', f'atempo={k:.3f}', '-f', 'f32le', '-'], input=y.astype('<f4').tobytes(), capture_output=True, check=True).stdout; y = np.frombuffer(r, '<f4').astype(float); f = min(200, len(y) // 4); y[:f] *= np.linspace(0, 1, f); y[-f:] *= np.linspace(1, 0, f); out += [y] + ([np.zeros(int(.34 * SR))] if i < len(seg) - 1 else [])
    return np.concatenate(out)
def loud(x): x = x / max(np.abs(x).max(), 1e-6); return np.tanh(x * 2.9) / np.tanh(2.9) * .93      # 봉우리를 눌러 약 6 dB 더 크게 (객실 밖 시점은 게임이 절반으로 줄임)
def save(n, x): x = loud(x); subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-f', 'f32le', '-ar', str(SR), '-ac', '1', '-i', '-', '-c:a', 'libvorbis', '-q:a', '3', O + n + '.ogg'], input=x.astype('<f4').tobytes(), check=True)
E_ = {}
def make(it):
    import sherpa_onnx as so
    if not E_: E_['t'] = so.OfflineTts(so.OfflineTtsConfig(model=so.OfflineTtsModelConfig(supertonic=so.OfflineTtsSupertonicModelConfig(M + 'duration_predictor.onnx', M + 'text_encoder.onnx', M + 'vector_estimator.onnx', M + 'vocoder.onnx', M + 'tts.json', M + 'unicode_indexer.bin', M + 'voice.bin'), num_threads=1)))
    n, ls = it; out = [arrive()[:int(1.75 * SR)]] if n[:3] in ('thi', 'end') else []
    for lang, t in ls:
        g = so.GenerationConfig(); g.sid = 0; g.speed = .95; g.num_steps = 10; g.extra = {'lang': lang}; a = E_['t'].generate(t, g); x = np.array(a.samples, float); k = np.nonzero(np.abs(x) > .012)[0]; x = x[max(k[0] - 900, 0):k[-1] + 2500]; r = np.sqrt((x[np.abs(x) > .02] ** 2).mean()); x = pace(x, sum('가' <= c <= '힣' for c in t) if lang == 'ko' else 0); out += [x * .16 / r, np.zeros(int(.62 * SR))]
    if n == 'door': save('chime', pa(closing())); save('door', pa(np.r_[closing()[:int(2.5 * SR)], out[0]])); return n, 0
    y = pa(np.concatenate(out)); save(n, y); return n, len(y) / SR
if __name__ == '__main__':
    os.makedirs(O, exist_ok=True); T = lines(); w = sys.argv[2:]; T = {k: v for k, v in T.items() if not w or k in w}
    with ProcessPoolExecutor(4) as ex: r = dict(ex.map(make, sorted(T.items(), key=lambda q: -len(str(q)))))
    import json; F_ = R + '/data/voice.json'; o = json.load(open(F_)) if w else []; r = {**dict(zip(o[::2], o[1::2])), **r}; json.dump([x for k, v in r.items() for x in (k, round(v, 1))], open(F_, 'w'))
    print(len(r), '개 · 가장 긴 것', max(r.items(), key=lambda q: q[1]))
