# (0.10.1) Terra 동굴 붓 (Emulator 「지형 붓」 의 동굴 파기 · 메우기) 시험 — cavelist · cavehit · terbrush cavecut / cavefill · tersave (.cave + 코드 줄) → 다시 실행
#   python3 tests/emu_cave.py <jawbreaker 실행기> <프로젝트 폴더 (main.jb = tests/fixtures/cave-main.jb)>
import mmap, os, shutil, struct, subprocess, sys, tempfile, time
exe, proj = sys.argv[1], sys.argv[2]
SIZE, SEQ, DONE, CMD, REP = 42040, 8240, 8244, 8248, 9272
d = tempfile.mkdtemp(); ctl = os.path.join(d, 'ctl.bin')
p = subprocess.Popen([exe, proj], env=dict(os.environ, JDH_RUN_CTRL=ctl), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
for _ in range(200):
    if os.path.exists(ctl) and os.path.getsize(ctl) >= SIZE: break
    time.sleep(0.05)
f = open(ctl, 'r+b'); m = mmap.mmap(f.fileno(), SIZE)
def cmd(s):
    seq = struct.unpack_from('i', m, SEQ)[0] + 1; b = s.encode() + b'\0'; m[CMD:CMD + len(b)] = b; struct.pack_into('i', m, SEQ, seq)
    for _ in range(1000):
        if struct.unpack_from('i', m, DONE)[0] == seq: break
        time.sleep(0.01)
    else: return 'timeout'
    r = m[REP:REP + 32768]; return r[:r.index(b'\0')].decode()
bad = 0
def want(name, ok, got):
    global bad
    print(('✔ ' if ok else '✖ ') + name + ' — ' + got.replace('\t', ' | ').replace('\n', ' / ')[:300]); bad += not ok
def hit(x, y): r = cmd('cavehit %d %d' % (x, y)).split('\t'); return tuple(map(float, r[1].split())) if len(r) > 1 else None
time.sleep(2.5)
struct.pack_into('i', m, 4, 1); time.sleep(0.3)
L = cmd('cavelist'); want('cavelist', L.startswith('ok\nc1\tland\t0.5\t'), L)
h0 = hit(640, 360); want('cavehit (방 안쪽 벽 · z ≈ 14)', h0 is not None and 12 < h0[2] < 15, str(h0))
cmd('edit on'); want('terbrush cavecut', cmd('terbrush cavecut 3 1') == 'ok', '')
cmd('mouse down 640 360'); time.sleep(0.15); cmd('mouse up 640 360'); time.sleep(0.3)
h1 = hit(640, 360); want('파기 = 벽이 멀어짐', h1 is not None and h0 is not None and h1[2] > h0[2] + 1.5, '%s -> %s' % (h0, h1))
cmd('terbrush cavefill 3 1'); cmd('mouse down 640 360'); time.sleep(0.15); cmd('mouse up 640 360'); time.sleep(0.3)
h2 = hit(640, 360); want('메우기 = 벽이 가까워짐', h2 is not None and h1 is not None and h2[2] < h1[2] - 0.5, '%s -> %s' % (h1, h2))
cmd('terbrush cavecut 3 1'); cmd('mouse down 640 360'); time.sleep(0.15); cmd('mouse up 640 360'); time.sleep(0.3)
h3 = hit(640, 360); cmd('terbrush off')
out = os.path.join(proj, 'terrain'); os.makedirs(out, exist_ok=True)
r = cmd('tersave land ' + out)
want('tersave (.cave + 코드 줄)', r.startswith('ok\t') and '\ttra.addCave("land", "c1", 0.5);\ttra.loadCave("c1", "terrain/c1.cave");' in r and os.path.exists(out + '/c1.cave'), r)
p.kill(); p.wait()
code = [c for c in r.split('\t')[1:] if 'Cave' in c]
p2 = os.path.join(tempfile.mkdtemp(), 'CaveRe'); shutil.copytree(proj, p2)
mid = (h0[2] + h3[2]) / 2 if h0 and h3 else 15
m2 = open(os.path.join(proj, 'main.jb'), encoding='utf-8').read().split('tra.addCave')[0]
m2 += '\n    '.join(code) + '\n    print("reload=" + tra.caveAt("c1", [0, -6, %g]) + tra.caveAt("c1", [0, -6, 8]));\n    jaw.terminate();\n}\n' % mid
open(os.path.join(p2, 'main.jb'), 'w', encoding='utf-8').write(m2)
o = subprocess.run([exe, p2], capture_output=True, text=True, timeout=60, env=dict(os.environ, SDL_AUDIODRIVER='dummy')).stdout
want('저장한 동굴로 다시 실행 = 붓으로 판 곳도 동굴', 'reload=11' in o, o.strip()[-200:])
print('emu cave ' + ('ok' if not bad else 'BAD (%d)' % bad)); sys.exit(1 if bad else 0)
