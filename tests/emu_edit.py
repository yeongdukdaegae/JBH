# (0.9.6b) Emulator 편집 채널 시험 — 실행기를 제어 파일 (JDH_RUN_CTRL) 과 띄워 pick · list · set · cam · outline 을 보냄 (CI 리눅스 · 로컬 같은 것)
#   python3 tests/emu_edit.py <jawbreaker 실행기> <프로젝트 폴더 (tests/fixtures/grp-main.jb)>
#   --shot-at 8000 (게임 시각 · 일시 정지 동안은 멈춤) 에 화면을 찍고 끝남 · 제어 파일 배치 = runtime/src/emu.c 의 EmuCtl (x86_64 · aarch64 같음)
import mmap, os, struct, subprocess, sys, tempfile, time
exe, proj = sys.argv[1], sys.argv[2]
SIZE, SEQ, DONE, CMD, REP = 42040, 8240, 8244, 8248, 9272
ctl = os.path.join(tempfile.mkdtemp(), 'ctl.bin')
p = subprocess.Popen([exe, proj, '--shot', os.path.join(os.path.dirname(ctl), 'emu.png'), '--shot-at', '8000'], env=dict(os.environ, JDH_RUN_CTRL=ctl, JDH_EXPERIMENTAL='1'), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
for _ in range(200):
    if os.path.exists(ctl) and os.path.getsize(ctl) >= SIZE: break
    time.sleep(0.05)
f = open(ctl, 'r+b'); m = mmap.mmap(f.fileno(), SIZE)
def cmd(s):
    seq = struct.unpack_from('i', m, SEQ)[0] + 1; b = s.encode() + b'\0'; m[CMD:CMD + len(b)] = b; struct.pack_into('i', m, SEQ, seq)
    for _ in range(500):
        if struct.unpack_from('i', m, DONE)[0] == seq: break
        time.sleep(0.01)
    else: return 'timeout'
    r = m[REP:REP + 32768]; return r[:r.index(b'\0')].decode()
bad = 0
def want(name, ok, got):
    global bad
    print(('✔ ' if ok else '✖ ') + name + ' — ' + got.replace('\t', ' | ').replace('\n', ' / ')[:300]); bad += not ok
time.sleep(2.5)
struct.pack_into('i', m, 4, 1); time.sleep(0.3)   # 일시 정지
L = cmd('list'); want('list (묶음 · 부분 · 만든 줄)', '\nbell\tgroup\t' in L and '\tmain.jb\t' in L and '\nl1\t3d\t' in L and L.split('\n')[0] == 'ok', L[:200])
r = cmd('set bell pos 0 6 0'); i = cmd('info l1').split('\n')[-1].split('\t'); want('set 묶음 pos → 부분이 따라감', r == 'ok' and i[2:5] == ['-2', '6', '0'], r + ' ' + ' '.join(i[2:5]))
r = cmd('cam on 0 30 0.01 0 0 0 60'); time.sleep(0.3); k = cmd('pick 640 360'); want('자유 시점 · pick (일시 정지 중 · 부분 → 묶음)', r == 'ok' and k.endswith('\tbell') and ('\tbar\t' in k or '\tl1\t' in k or '\tl2\t' in k), k)
g = cmd('cam get'); want('cam get', g.startswith('ok\t0\t30\t0.01\t0\t0\t0\t60'), g)
want('outline · collider', cmd('outline bell') == 'ok' and cmd('collider off') == 'ok', '')
want('모르는 명령', cmd('bogus').startswith('err '), cmd('bogus'))
want('set 없는 id', cmd('set nope pos 0 0 0').startswith('err '), '')
cmd('outline'); cmd('cam off'); struct.pack_into('i', m, 4, 0)
try: out = p.communicate(timeout=60)[0].decode()
except subprocess.TimeoutExpired: p.kill(); out = p.communicate()[0].decode(); bad += 1; print('✖ 60초 안에 끝나지 않았습니다')
print(out)
sys.exit(1 if bad else 0)
