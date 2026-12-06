# (0.9.6b) Emulator 편집 손잡이 예시 · 시험 — 오른쪽 위 도구 메뉴 (옮기기 · 크기 · 돌리기 · 피벗) 를 눌러 바꾸고 손잡이를 끌어 값이 바뀌는지 봄
#   python3 tests/emu_gizmo.py <jawbreaker 실행기> <프로젝트 폴더> <오브젝트 id> [그림 폴더]
#   그림 폴더를 주면 단계마다 화면 (shot 명령) 을 PNG 로 · PIL 이 있으면 마우스를 그려 넣은 움직이는 GIF (gizmo.gif) 도
import math, mmap, os, struct, subprocess, sys, tempfile, time
exe, proj, oid = sys.argv[1], sys.argv[2], sys.argv[3]; out = sys.argv[4] if len(sys.argv) > 4 else None
SIZE, SEQ, DONE, CMD, REP = 42040, 8240, 8244, 8248, 9272
ctl = os.path.join(tempfile.mkdtemp(), 'ctl.bin')
p = subprocess.Popen([exe, proj], env=dict(os.environ, JDH_RUN_CTRL=ctl, JDH_EXPERIMENTAL='1'), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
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
bad = 0; frames = []; cur = [None]
def want(name, ok, got=''):
    global bad
    print(('✔ ' if ok else '✖ ') + name + (' — ' + got if got else '')); bad += not ok
def shot(label):
    if not out: return
    fn = os.path.join(out, '%02d-%s.png' % (len(frames), label)); cmd('shot ' + fn); frames.append((fn, cur[0], label))
def info():
    r = cmd('info ' + oid).split('\n')[-1].split('\t'); return [float(v) for v in r[2:11]] + [float(v) for v in r[15:18]], r[1]
def giz():
    time.sleep(0.15); g = cmd('gizmo').split('\t')
    return [tuple(map(float, x.split())) for x in g[1:5]] if len(g) > 4 else None
def mouse(k, x, y): cur[0] = (x, y); cmd('mouse %s %d %d' % (k, x, y))
def drag(x0, y0, x1, y1, label):
    mouse('down', x0, y0); shot(label + '-잡기')
    for i in range(1, 7):
        mouse('move', x0 + (x1 - x0) * i / 6, y0 + (y1 - y0) * i / 6)
        if i in (3, 6): shot(label + '-끌기')
    mouse('up', x1, y1)
time.sleep(2.5)
struct.pack_into('i', m, 4, 1); time.sleep(0.3)   # 일시 정지
cmd('edit on'); cmd('sel ' + oid); time.sleep(0.2)
W = None
if out:
    os.makedirs(out, exist_ok=True); t = os.path.join(out, 'size.png'); cmd('shot ' + t)
    try:
        from PIL import Image; W = Image.open(t).size; os.remove(t)
    except Exception: W = None
v0, kind = info(); dim = 2 if kind == '2d' else 3
shot('고름')
def menu(i):   # 오른쪽 위 단추 (render.c gtmRect · 창 1280 기준 30 픽셀 · 간격 4)
    w = W[0] if W else 1280; k = max(1, w / 1280); s = 30 * k; x = w - (4 - i) * (s + 4 * k) - 6 * k + s / 2; y = 8 * k + s / 2
    return x, y
def axis_drag(k, frac, label):
    g = giz(); o, a = g[0], g[1 + k]; dx, dy = a[0] - o[0], a[1] - o[1]
    mx, my = o[0] + dx * 0.7, o[1] + dy * 0.7; drag(mx, my, mx + dx * frac, my + dy * frac, label)
TOOLS = ['move', 'scale', 'rot', 'pivot']
for i, (tool, label) in enumerate(zip(TOOLS, ['위치', '크기', '방향', '피벗'])):
    x, y = menu(i); mouse('down', x, y); mouse('up', x, y); st = cmd('state').split('\t')
    want('메뉴 단추 %d = %s' % (i + 1, tool), st[2] == tool, st[2]); shot(label + '-메뉴')
    b, _ = info()
    if tool == 'rot':
        g = giz(); o = g[0]; k = 2 if dim == 2 else 1; r = g[1 + k]; a0 = math.atan2(-(r[1] - o[1]), r[0] - o[0]); rr = math.hypot(r[0] - o[0], r[1] - o[1]); a1 = a0 + math.radians(35)
        drag(r[0], r[1], o[0] + rr * math.cos(a1), o[1] - rr * math.sin(a1), label); a, _ = info(); idx = 8 if dim == 2 else 7
        want('방향: 고리 35° 끌기', abs((a[idx] - b[idx]) - 35) < 4, '%g → %g' % (b[idx], a[idx]))
    else:
        axis_drag(0, 0.6, label); a, _ = info()
        if tool == 'move': want('위치: X 축 끌기 = X 만', a[0] > b[0] + 1e-6 and abs(a[1] - b[1]) < 1e-6, 'x %g → %g' % (b[0], a[0]))
        if tool == 'scale': want('크기: X 축 끌기 = 커짐', a[3] > b[3] * 1.2, 'sx %g → %g' % (b[3], a[3]))
        if tool == 'pivot': want('피벗: X 축 끌기 = 무게 중심 X 가 옮겨짐 (오브젝트는 그대로)', a[9] > b[9] + 1e-6 and abs(a[0] - b[0]) < 1e-9, 'cm x %g → %g · x %g' % (b[9], a[9], a[0]))
    shot(label + '-끝')
r = cmd('set %s cml 0 0 0' % oid); c, _ = info(); want('cml (setCenter 값) 로 피벗 되돌리기', r == 'ok' and c[9:12] == [0, 0, 0], r + ' ' + str(c[9:12]))
cmd('edit off'); cmd('outline'); struct.pack_into('i', m, 4, 0)
p.kill(); p.communicate()
if out and frames:
    try:
        from PIL import Image, ImageDraw
        imgs = []
        for fn, c, label in frames:
            im = Image.open(fn).convert('RGB')
            if c:
                kx = im.size[0] / (W[0] if W else im.size[0]); x, y = c[0] * kx, c[1] * kx; d = ImageDraw.Draw(im)
                d.polygon([(x, y), (x, y + 22), (x + 6, y + 16), (x + 11, y + 26), (x + 15, y + 24), (x + 10, y + 14), (x + 17, y + 14)], fill='white', outline='black')
            im.thumbnail((720, 720)); imgs.append(im)
        imgs[0].save(os.path.join(out, 'gizmo.gif'), save_all=True, append_images=imgs[1:], duration=[700 if 'menu' in l or '메뉴' in l or '끝' in l else 350 for _, _, l in frames], loop=0)
        print('GIF:', os.path.join(out, 'gizmo.gif'))
    except ImportError: pass
sys.exit(1 if bad else 0)
