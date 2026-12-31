# 깨진 파일 시험: 글꼴 · 소리 · 그림 · 모델 · 타일맵이 망가져 있어도 실행기가 꺼지거나 멈추거나 메모리를 다 쓰지 않는지
#   python3 tests/bad_files.py <jawbreaker> <시험 폴더>
import glob, os, random, resource, shutil, struct, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor
J, W = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]); R = random.Random(7); BAD = 0
HERE = os.path.dirname(os.path.abspath(__file__))
def wav(n, say): return b'RIFF' + struct.pack('<I', say & 0xffffffff) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 1, 8000, 16000, 2, 16) + b'data' + struct.pack('<I', say & 0xffffffff) + bytes(n)
def png(w, h):
    c = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(bytes(100))) + c(b'IEND', b'')
def hurt(d, k):   # k 번째 망가뜨리기: 자르기 · 바이트 몇 개 · 큰 수 넣기
    d = bytearray(d)
    if k % 3 == 0: return bytes(d[:R.randrange(4, len(d))])
    for _ in range(4 << k % 5):
        i = R.randrange(min(len(d) - 4, 4000 if k % 2 else len(d)))
        if k % 3 == 1: d[i] = R.randrange(256)
        else: d[i:i + 4] = R.choice([b'\xff\xff\xff\xff', b'\x7f\xff\xff\xff', b'\0\0\0\0', b'\x80\0\0\0'])
    return bytes(d)
GLB = b'glTF' + struct.pack('<II', 2, 0xfffffff0) + struct.pack('<I', 0xffffff00) + b'JSON{"meshes":[]}'
GLTF = b'{"asset":{"version":"2.0"},"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0,"children":[0]}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":9}]}],"accessors":[{"bufferView":0,"byteOffset":-8,"componentType":5126,"count":999999999,"type":"VEC3"}],"bufferViews":[{"buffer":0,"byteLength":4000000000}],"buffers":[{"byteLength":4,"uri":"data:application/octet-stream;base64,AAAAAA=="}]}'
TL = lambda w, h: ('{"format":"jawbreaker-tilemap","width":%d,"height":%d,"tileSize":32,"textures":[{"collider":true}],"layers":[{"visible":true,"tiles":[1,1]}]}' % (w, h)).encode()
C = [('소리 (4 GB 라고 적힌 wav)', 'a.wav', wav(64, 0xfffffff0)), ('소리 (2 GB 라고 적힌 wav)', 'a.wav', wav(64, 0x7ffffff0)), ('그림 (60000 x 60000 이라고 적힌 png)', 'a.png', png(60000, 60000)), ('모델 (길이를 속인 glb)', 'a.glb', GLB), ('모델 (범위 밖을 가리키는 gltf)', 'a.gltf', GLTF),
     ('타일맵 (칸 수가 넘치는 .tl)', 'a.tl', TL(65536, 65536)), ('타일맵 (음수)', 'a.tl', TL(-5, 2147483647))]
# 불러오기는 되지만 그릴 때 위험한 모델: 꼭짓점 하나가 숫자가 아님 (NaN) · 무한대 · 아주 큰 수
def pokeGlb(d, vals):
    d = bytearray(d); n = struct.unpack('<I', d[12:16])[0]; j = __import__('json').loads(bytes(d[20:20 + n])); p = j['meshes'][0]['primitives'][0]['attributes']; o = 28 + n
    for key, v in vals:
        if key not in p: continue
        a = j['accessors'][p[key]]; bv = j['bufferViews'][a['bufferView']]; at = o + bv.get('byteOffset', 0) + a.get('byteOffset', 0); st = bv.get('byteStride') or {'VEC2': 8, 'VEC3': 12, 'VEC4': 16}[a['type']]
        for q in range(0, a['count'], 3): d[at + q * st:at + q * st + 4] = struct.pack('<f', v)
    return bytes(d)
for f in ('skel.glb', 'mdl-tex.glb'):
    d = open(os.path.join(HERE, 'fixtures', f), 'rb').read()
    for v in (float('nan'), float('inf'), 1e38, -1e20): C += [('모델자리 %s %g' % (f, v), 'a.glb', pokeGlb(d, [('POSITION', v)])), ('모델그림 %s %g' % (f, v), 'a.glb', pokeGlb(d, [('TEXCOORD_0', v)]))]
d = bytearray(open(os.path.join(HERE, 'fixtures', 'skel.glb'), 'rb').read()); at = 28 + struct.unpack('<I', d[12:16])[0] + 5656   # 뼈 행렬의 한 값: 유한하지만 그릴 때 넘쳐서 NaN 이 됨
for v in (1.5516043346793528e33, 1e38, -1e30, float('nan')): d[at:at + 4] = struct.pack('<f', v); C += [('모델뼈 %g' % v, 'b.glb', bytes(d))]
C += [('그림 (38 바이트 · 40000 x 10000 이라고 적힌 gif)', 'a.png', b'GIF89a' + struct.pack('<HHBBB', 40000, 10000, 0x80, 0, 0) + bytes(6) + b',' + struct.pack('<HHHHB', 0, 0, 40000, 10000, 0) + b'\x02\x02\x44\x01\x00;')]
CAVE = lambda cs, pos, n: b'JBCAVE 2 %s %d\n' % (cs, n) + struct.pack('<iii', *pos) + bytes(range(256)) * 16
C += [('동굴 (자리가 끝없이 먼)', 'a.cave', CAVE(b'1', (2147483647, 0, -2147483648), 1)), ('동굴 (칸 크기 1e-9)', 'a.cave', CAVE(b'1e-9', (0, 0, 0), 1)), ('동굴 (조각 수를 속임)', 'a.cave', CAVE(b'1', (0, 0, 0), 99999999)), ('동굴 (맞는 파일)', 'a.cave', CAVE(b'1', (0, 0, 0), 1))]
F = [f for f in glob.glob('/usr/share/fonts/**/*.ttf', recursive=True) if 20000 < os.path.getsize(f) < 900000]
if F:
    d = open(sorted(F)[0], 'rb').read(); C += [('글꼴 %d' % k, 'a.ttf', hurt(d, k)) for k in range(24)]
for ext in ('ogg', 'mp3', 'glb', 'png', 'obj'):
    g = sorted((f for f in glob.glob(os.path.join(HERE, '..', 'examples', '**', '*.' + ext), recursive=True) + glob.glob(os.path.join(HERE, 'fixtures', '*.' + ext)) if 200 < os.path.getsize(f) < 3 << 20), key=os.path.getsize)
    if g: d = open(g[0], 'rb').read(); C += [('%s %d' % (ext, k), 'a.' + ext, hurt(d, k)) for k in range(8)]
USE = {'.wav': 'sou.setSpeaker("s"); sou.playSfx("s", "f", 0);', '.png': 'dis.setObject([0, 0], "q", [50, 50], "#ffffff"); mag.setObjTexture("q", "f", [0, 0], [8, 8]);', '.ttf': 'dis.setFont("f"); dis.setText([0, 0], "Hamburg 0123 é", "t", 40, 0, "#ffffff");', '.tl': 'dis.setTilemap([0, 0], "f");', '.glb': 'oje.setModel([0, 0, 0], [1, 1, 1], "m", "f"); oje.setCamera([0, 1, 5], [0, 0, 0]);', '.cave': 'tra.addRockCave("c", [0, 0, 0], [40, 40, 40], 1); oje.setCamera([0, 1, 50], [0, 0, 0]); tra.loadCave("c", "f");'}
for a, b in (('.ogg', '.wav'), ('.mp3', '.wav'), ('.gltf', '.glb'), ('.obj', '.glb')): USE[a] = USE[b]
def one(x):
    i, (name, fn, data) = x; e = os.path.splitext(fn)[1]; bone = fn == 'b.glb'; d3 = 'oje.' in USE[e]; d = os.path.join(W, str(i)); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    open(d + '/' + fn, 'wb').write(data); open(d + '/project.jbs', 'w').write('jbs 1\nname = Bad\nmain = main.jb\n'); L, a = ('obJector', 'oje') if d3 else ('DisPlayer', 'dis')
    open(d + '/main.jb', 'w', encoding='utf-8').write('Use jawbreaker call jaw;\nUse %s call %s;\nUse Magellan call mag;\nUse soundMaster call sou;\n%srun{\n    %s.setDisplay();\n    %s.setupObject();\n    %s\n    %s\n    jaw.wait(500);\n    print("STAY");\n}\n' % (L, a, 'Use colliders call col;\n' if e == '.tl' else 'Use jook call jo;\nUse Terra call tra;\n' if e == '.cave' else '', a, a, '' if e == '.cave' else 'mag.importFile("%s") save as ("f");' % fn, USE[e].replace('"f")', '"a.cave")') if e == '.cave' else USE[e] + (' oje.playModelAnim("m", "Bend", 0);' if bone else '')))
    try: p = subprocess.run([J, '--shot', 'o.png', '--shot-at', '900', '--no-box', '.'], cwd=d, capture_output=True, timeout=25, env=dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy'), preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_AS, (3 << 30, 3 << 30)))
    except subprocess.TimeoutExpired: return name, '멈춤 (25 초)', ''
    return name, '꺼짐 (신호 %d)' % -p.returncode if p.returncode < 0 else '', (p.stdout + p.stderr).decode('utf-8', 'replace')
# 저장한 동굴은 자리와 상관없이 다시 열려야 함: 첫 조각의 번호가 줄바꿈 · 공백과 같은 바이트 (10 · 32) 일 때
def back(k):
    d = os.path.join(W, 'back%d' % k); shutil.rmtree(d, ignore_errors=True); os.makedirs(d); x = k * 16 + 8; open(d + '/project.jbs', 'w').write('jbs 1\nname = Bad\nmain = main.jb\n')
    open(d + '/main.jb', 'w', encoding='utf-8').write('Use jawbreaker call jaw;\nUse obJector call oje;\nUse jook call jo;\nUse Terra call tra;\nrun{\n    oje.setDisplay();\n    oje.setupObject();\n    tra.addCave("", "c", 1);\n    tra.caveRoom("c", [%d, 8, 8], [5, 5, 5], 0);\n    tra.saveCave("c", "s.cave", [%d, 1, 1], [%d, 15, 15]);\n    tra.loadCave("c", "s.cave");\n    print("STAY");\n}\n' % (x, x - 7, x + 7))
    p = subprocess.run([J, '--shot', 'o.png', '--shot-at', '2500', '--no-box', '.'], cwd=d, capture_output=True, timeout=60, env=dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')); o = (p.stdout + p.stderr).decode('utf-8', 'replace'); return '' if 'STAY' in o else o[:200]
for k in (10, 32):
    o = back(k)
    if o: BAD += 1; print('✖ 저장한 동굴이 다시 열리지 않음 (조각 %d): %s' % (k, o), flush=True)
with ThreadPoolExecutor(4) as ex:
    seen = {}
    for name, bad, out in ex.map(one, enumerate(C)):
        k = name.split(' ')[0]; seen.setdefault(k, set()).update(l[:110] for l in out.splitlines() if '✖' in l or '⚠' in l or 'STAY' in l)
        if not bad and any('명령어가 없습니다' in l or "';' 이" in l or '꺼져 있습니다' in l or '도 필요합' in l for l in out.splitlines()): bad = '시험 코드가 돌지 않음: ' + out[:200]
        if bad: BAD += 1; print('✖ %s: %s' % (name, bad), flush=True)
if os.environ.get('V'): [print(k, *v, sep='\n   ') for k, v in seen.items()]
print('%s 깨진 파일 %d개 · 문제 %d개' % ('✖' if BAD else '✔', len(C), BAD)); sys.exit(1 if BAD else 0)
