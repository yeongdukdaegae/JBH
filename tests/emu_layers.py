# (0.10.2) Emulator 층 목록 · 장면 보기 시험 — list 의 층 · 장면 칸 · scenes · sceneview (그림만 바뀜 · 멈춤 표시) · layercode (LayerCake 로 넘길 코드)
#   python3 tests/emu_layers.py <jawbreaker 실행기> <프로젝트 폴더 (tests/fixtures/layers-main.jb)> [찍을 png 폴더]
import mmap, os, struct, subprocess, sys, tempfile, time
exe, proj = sys.argv[1], sys.argv[2]
out = sys.argv[3] if len(sys.argv) > 3 else tempfile.mkdtemp()
SIZE, SEQ, DONE, CMD, REP = 42040, 8240, 8244, 8248, 9272
ctl = os.path.join(tempfile.mkdtemp(), 'ctl.bin')
p = subprocess.Popen([exe, proj], env=dict(os.environ, JDH_RUN_CTRL=ctl, JDH_EXPERIMENTAL='1', JDH_RUN_EDIT='1'), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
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
time.sleep(2.0)
struct.pack_into('i', m, 4, 1); time.sleep(0.3)   # 일시 정지
rows = {r.split('\t')[0]: r.split('\t') for r in cmd('list').split('\n')[1:]}
want('list: 층 (캔버스 = 1) · 레이어 · 장면 · 모양', rows.get('score', [''] * 22)[18] == '1' and rows['hero'][18] == '0' and rows['coin'][19] == '3' and rows['coin'][21] == 'circle' and rows['panel'][20] == '1' and rows['hero'][20] == '0',
     ' '.join('%s:%s' % (k, '/'.join(v[18:22])) for k, v in rows.items() if len(v) > 21))
s = cmd('scenes'); L = s.split('\n')
want('scenes: 켜짐 · 지금 = 0 · 장면 둘', L[0].startswith('ok\t1\t0\t-1') and L[1].startswith('0\tfield\t2d\tnow') and L[2].startswith('1\tpause\t'), s)
c = cmd('layercode obj 0')
want('layercode obj 0: hero · coin (레이어 3) · score · panel 은 없음', 'dis.setObject([-200, 0], "hero", [80, 80]' in c and 'dis.setObjCyl([150, 50], "coin", 30' in c and 'setObjLayer("coin", 3)' in c and '"score"' not in c and '"panel"' not in c, c)
u = cmd('layercode ui 0'); want('layercode ui 0: score 만', '"score"' in u and '"hero"' not in u, u)
want('layercode obj 1: panel 만', '"panel"' in cmd('layercode obj 1') and '"hero"' not in cmd('layercode obj 1'), cmd('layercode obj 1'))
cmd('shot ' + os.path.join(out, 'layers-now.png'))
v = cmd('sceneview 1'); time.sleep(0.3); cmd('shot ' + os.path.join(out, 'layers-pause.png'))
s2 = cmd('scenes').split('\n')[0]
want('sceneview 1: 보는 장면만 바뀜 (게임의 지금 장면은 그대로 0)', v == 'ok\t1' and s2 == 'ok\t1\t0\t1', v + ' / ' + s2)
want('sceneview 범위 밖 = 끔', cmd('sceneview 9') == 'ok\t-1', '')
want('sceneview off', cmd('sceneview off') == 'ok\t-1', '')
try:
    from PIL import Image
    a = Image.open(os.path.join(out, 'layers-now.png')).convert('RGB'); b = Image.open(os.path.join(out, 'layers-pause.png')).convert('RGB')
    W, H = a.size; c0 = a.getpixel((W // 2, H // 2)); c1 = b.getpixel((W // 2, H // 2)); hb = a.getpixel((W // 2 - int(200 * H / 720), H // 2)); hp = b.getpixel((W // 2 - int(200 * H / 720), H // 2))
    want('그림: 장면 보기 = 판 (파랑) 이 보이고 hero 는 안 보임', c1[2] > 200 and c1[0] < 120 and hb[0] > 200 and hp[0] < 120, 'now %s → pause %s · hero %s → %s' % (c0, c1, hb, hp))
except ImportError: print('(PIL 없음 — 그림 비교 건너뜀)')
p.kill()
print('emu layers ok' if not bad else 'emu layers FAIL %d' % bad); sys.exit(1 if bad else 0)
