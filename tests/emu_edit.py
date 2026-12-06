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
# 편집 모드: 누르기로 고르기 (묶음 → 부분) · 손잡이 끌기 (옮기기 · 돌리기 · 크기) — 실제 마우스와 같은 길 (mouse 명령)
import math
def st(): return cmd('state').split('\t')
def giz():
    time.sleep(0.25); g = cmd('gizmo').split('\t')
    return [tuple(map(float, x.split())) for x in g[1:5]], float(g[5]) if len(g) > 5 else 0
def click(x, y): cmd('mouse down %d %d' % (x, y)); cmd('mouse up %d %d' % (x, y))
def drag(x0, y0, x1, y1):
    cmd('mouse down %d %d' % (x0, y0))
    for i in range(1, 6): cmd('mouse move %d %d' % (x0 + (x1 - x0) * i / 5, y0 + (y1 - y0) * i / 5))
    cmd('mouse up %d %d' % (x1, y1))
def pos(i): r = cmd('info ' + i).split('\n')[-1].split('\t'); return [float(v) for v in r[2:11]]
cmd('edit on'); cmd('tool move'); cmd('sel'); time.sleep(0.25)
b = pos('bell'); click(640, 360); s1 = st()[3]
(o, ax, ay, az), L = giz(); want('편집: 누르면 맨 바깥 묶음', s1 == 'bell' and L > 0, s1 + ' L=%g' % L)
ux, uy = (ax[0] - o[0]) / 90, (ax[1] - o[1]) / 90   # 축 1 세계 단위 = 90/L 픽셀
click(o[0] - (ax[0] - o[0]) * 2 / L, o[1] - (ax[1] - o[1]) * 2 / L); s2 = st()[3]
want('편집: 또 누르면 안쪽 부분', s2 == 'l1', s2)
cmd('sel bell'); (o, ax, ay, az), L = giz()
mx, my = (o[0] + ax[0]) / 2, (o[1] + ax[1]) / 2; dx, dy = (ax[0] - o[0]) / 2, (ax[1] - o[1]) / 2
drag(mx, my, mx + dx, my + dy); a = pos('bell')
want('손잡이: X 축 끌기 = X 만 옮김', abs(a[0] - (b[0] + L / 2)) < 0.08 * L and abs(a[1] - b[1]) < 1e-6 and abs(a[2] - b[2]) < 1e-6, 'x %g → %g (기대 %g)' % (b[0], a[0], b[0] + L / 2))
cmd('tool rot'); (o, rx, ry, rz), L = giz()
r0 = pos('bell')[7]; a0 = math.atan2(-(ry[1] - o[1]), ry[0] - o[0]); rr = math.hypot(ry[0] - o[0], ry[1] - o[1]); a1 = a0 + math.radians(30)
drag(ry[0], ry[1], o[0] + rr * math.cos(a1), o[1] - rr * math.sin(a1)); r1 = pos('bell')[7]
want('손잡이: Y 고리를 위에서 시계 반대로 30° = Y 각도 +30', abs((r1 - r0) - 30) < 3, 'ry %g → %g' % (r0, r1))
cmd('sel bar'); cmd('tool scale'); (o, ax, ay, az), L = giz(); s0 = pos('bar')[3]
drag((o[0] + ax[0]) / 2, (o[1] + ax[1]) / 2, (o[0] + ax[0]) / 2 + (ax[0] - o[0]) / 2, (o[1] + ax[1]) / 2 + (ax[1] - o[1]) / 2); s1 = pos('bar')[3]
want('손잡이: 크기 X 축 반만큼 끌기 = 1.5 배', abs(s1 / s0 - 1.5) < 0.08, 'sx %g → %g' % (s0, s1))
c0 = cmd('cam get'); cmd('mouse rdown 640 360'); cmd('mouse move 700 360'); cmd('mouse rup 700 360'); cmd('mouse wheel 1'); c1 = cmd('cam get')
want('오른쪽 끌기 · 휠 = 자유 시점', c0 != c1 and st()[5] == '1', c1)
md = cmd('model bell').split('\n')
want('model 묶음 → ModelList 줄 (묶음 · 부분 · 면)', md[0] == 'ok' and md[1].startswith('node\tbell\tgroup\t\t') and any(l.startswith('node\tl1\tsphere\tbell\t') for l in md) and any(l.startswith('node\tbar\tcube\tbell\t') for l in md) and any(l.startswith('face\tbar\t') for l in md), ' / '.join(md[:3]))
want('model 2D · 없는 id = 오류', cmd('model nope').startswith('err '), '')
cmd('edit off'); cmd('outline'); cmd('cam off'); struct.pack_into('i', m, 4, 0)
try: out = p.communicate(timeout=60)[0].decode()
except subprocess.TimeoutExpired: p.kill(); out = p.communicate()[0].decode(); bad += 1; print('✖ 60초 안에 끝나지 않았습니다')
print(out)
sys.exit(1 if bad else 0)
