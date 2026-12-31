#!/usr/bin/env python3
"""mozzarella (악기) 시험 — 실제 소리 장치 대신 파일로 받아 (SDL disk) 음높이 · 박자를 잼.   쓰는 법: python3 tests/moz.py <실행기> <빈 폴더>"""
import array, math, os, shutil, subprocess, sys, time
J, W = os.path.abspath(sys.argv[1]), sys.argv[2]; H = os.path.dirname(os.path.abspath(__file__)); bad = 0
def ok(name, c, more=''):
    global bad; bad += not c; print(('✔ ' if c else '✖ ') + name, more)
def proj(name, code):
    d = os.path.join(W, name); os.makedirs(d, exist_ok=True); open(d + '/project.jbs', 'w').write('jbs 1\nname = M\nmain = main.jb\n'); open(d + '/main.jb', 'w', encoding='utf-8').write(code); return d
d = proj('play', open(H + '/fixtures/moz-main.jb', encoding='utf-8').read()); raw = os.path.abspath(d + '/a.raw')
r = subprocess.run([J, '--hide', '.'], cwd=d, env=dict(os.environ, SDL_AUDIODRIVER='disk', SDL_DISKAUDIOFILE=raw), capture_output=True, text=True, timeout=60)
ok('끝까지 돎', r.returncode == 0 and 'moz ok' in r.stdout, r.stdout[-300:] + r.stderr[-300:] if r.returncode else '')
a = array.array('f'); a.frombytes(open(raw, 'rb').read()[:os.path.getsize(raw) // 8 * 8]); L = a[0::2]; R = 48000
def f440(x, f): c = sum(v * math.cos(2 * math.pi * f * i / R) for i, v in enumerate(x)); s = sum(v * math.sin(2 * math.pi * f * i / R) for i, v in enumerate(x)); return math.hypot(c, s) / len(x) * 2
on, last = [], -9999      # 조용하다가 소리가 나는 때
for i, v in enumerate(L):
    if abs(v) > .01:
        if i - last > R * .03: on.append(i)
        last = i
b = on[:8]; gap = [(y - x) * 1000 / R for x, y in zip(b, b[1:])]
ok('박자 (125 ms 마다)', len(gap) == 7 and sum(abs(g - 125) < 6 for g in gap) >= 5 and all(abs(g - 125) < 20 for g in gap), ' '.join('%.1f' % g for g in gap))
t = [i for i in on[8:]]; seg = []
for i in t:
    if not seg or i - seg[-1] > R * .8: seg.append(i)
for k in range(15):
    x = L[seg[k] + 4800:seg[k] + 4800 + 9600]; m = f440(x, 440); side = max(f440(x, 440 * 2 ** (c / 12)) for c in (-1, 1))
    ok('악기 %d = 440 Hz' % k, m > .02 and m > side * 3 and max(map(abs, x)) < .99, '%.3f / 옆 음 %.3f' % (m, side))
x = L[seg[15] + 4800:seg[15] + 14400]; ok('올림음 6.5 = 466 Hz', f440(x, 466.16) > 3 * f440(x, 440))
p, q = (L[seg[k] + 2400:seg[k] + 12000] for k in (16, 17)); hi = lambda x: f440(x, 1760) / f440(x, 440); ok('세기 1 은 0.3 보다 크고 밝음', f440(q, 440) > 3 * f440(p, 440) and hi(q) > 1.5 * hi(p), '크기 %.1f 배 · 높은 배음 %.1f 배' % (f440(q, 440) / f440(p, 440), hi(q) / hi(p)))
x = L[seg[18]:]; ok('80 음을 겹쳐도 넘치지 않음', .3 < max(map(abs, x)) <= 1.0, '%.2f' % max(map(abs, x))); ok('sou.break 뒤에는 조용함', max(map(abs, x[int(R * 1.5):]), default=0) < 1e-4)
HEAD = 'Use jawbreaker call jaw;\nUse DisPlayer call dis;\nUse Magellan call mag;\nUse soundMaster call sou;\nUse mozzarella call moz;\nrun{ dis.setDisplay(); sou.setSpeaker("s"); %s jaw.terminate(); }\n'
RUN = []
for i, (code, want) in enumerate((('moz.playNote("s", 8, 4, 1, 1);', '1 ~ 7'), ('moz.playNote("s", 3.5, 4, 1, 1);', '1 ~ 7'), ('moz.playNote("s", 7.5, 4, 1, 1);', '1 ~ 7'), ('moz.playNote("s", 1, 9, 1, 1);', '옥타브'), ('moz.playNote("s", 1, 4, 15, 1);', '악기'),
                                  ('moz.playNote("s", 1, 4, 1, 0);', '길이'), ('moz.playNote("x", 1, 4, 1, 1);', "스피커 'x'"), ('moz.playNote(1, 4, 1, 1);', '5개'), ('moz.playNote("s", 1, 4, 1, 1, 1.2);', '세기'), ('moz.playNote("s", 1, 4, 1, 1, -0.1);', '세기'), ('moz.play("s");', 'playNote'))):
    e = proj('bad%d' % i, HEAD % code); f = open(e + '/out.txt', 'w+', encoding='utf-8'); RUN.append((code, want, f, subprocess.Popen([J, '--hide', '--mute', '.'], cwd=e, env=dict(os.environ, SDL_AUDIODRIVER='dummy'), stdout=f, stderr=f)))
time.sleep(4)      # 오류가 나도 창은 열려 있으므로 기다렸다가 끔
for code, want, f, q in RUN:
    q.kill(); q.wait(); f.seek(0); o = f.read(); f.close(); ok('틀린 값: ' + code, '✖' in o and want in o, '' if want in o else o.strip()[-160:])
e = proj('nosou', 'Use mozzarella call moz;\nrun{ moz.playNote("s", 1, 4, 1, 1); }\n'); r = subprocess.run([J, '--check', '.'], cwd=e, capture_output=True, text=True); ok('soundMaster 없이 쓰면 알림', r.returncode != 0 and 'soundMaster' in r.stdout + r.stderr)
# moz.setAsVInst: 사인파 파일을 악기로 → 높이 · 길이
import struct, wave
d = proj('vinst', open(H + '/fixtures/vinst-main.jb', encoding='utf-8').read()); os.makedirs(d + '/assets', exist_ok=True)
def sine(name, f, t):
    w = wave.open(d + '/assets/' + name, 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(22050); w.writeframes(b''.join(struct.pack('<h', int(12000 * math.sin(2 * math.pi * f * i / 22050) * min(1, i / 200))) for i in range(int(22050 * t)))); w.close()
sine('a4.wav', 440, 2); sine('a6.wav', 1760, 2); sine('short.wav', 440, .15); raw = os.path.abspath(d + '/a.raw')
r = subprocess.run([J, '--hide', '.'], cwd=d, env=dict(os.environ, SDL_AUDIODRIVER='disk', SDL_DISKAUDIOFILE=raw), capture_output=True, text=True, timeout=60); ok('내 악기: 끝까지 돎', 'vinst ok' in r.stdout, (r.stdout + r.stderr)[-200:] if 'vinst ok' not in r.stdout else '')
a = array.array('f'); a.frombytes(open(raw, 'rb').read()[:os.path.getsize(raw) // 8 * 8]); L = a[0::2]; on, last = [], -99999
for i, v in enumerate(L):
    if abs(v) > .004:
        if i - last > R * .2: on.append(i)
        last = i
ok('내 악기: 음 7 개', len(on) == 7, len(on))
for o, (f, t) in zip(on, ((440, .64), (880, .64), (261.6, .64), (466.2, .64), (440, .15), (1760, .64), (440, .64))):
    x = L[o + 480:o + 480 + 4800]; m = f440(x, f); e = o
    while e < len(L) and max(map(abs, L[e:e + 480]), default=0) > .004: e += 480
    ok('내 악기: %g Hz · %.2f 초' % (f, t), m > .03 and abs((e - o) / R - t) < .05 and sum(1 for p, q in zip(x, x[1:]) if p < 0 <= q) in range(int(f / 10) - 1, int(f / 10) + 3), '%.3f · %.2f 초' % (m, (e - o) / R))
for i, (code, want) in enumerate((('moz.setAsVInst("nope", 4, 1, 20);', "'nope'"), ('moz.setAsVInst("nope", 4, 1, 14);', '기본 악기'), ('moz.setAsVInst("nope", 9, 1, 20);', '옥타브'), ('moz.setAsVInst("nope", 4, 3.5, 20);', '1 ~ 7'), ('moz.playNote("s", 1, 4, 77, 1);', 'setAsVInst'))):
    e = proj('vbad%d' % i, HEAD % code); r = subprocess.Popen([J, '--hide', '--mute', '.'], cwd=e, env=dict(os.environ, SDL_AUDIODRIVER='dummy'), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try: o = r.communicate(timeout=3)[0].decode()
    except subprocess.TimeoutExpired: r.kill(); o = r.communicate()[0].decode()
    ok('틀린 값: ' + code, want in o, '' if want in o else o[-160:])
print('moz: 문제 %d' % bad); sys.exit(bad > 0)
