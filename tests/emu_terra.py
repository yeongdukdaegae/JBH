# (0.10.1) Terra 붓 (Emulator 「지형 붓」) 시험 — 실행기를 제어 파일과 띄워 terlist · terhit · terbrush (올리기 · 내리기 · 부드럽게 · 평평하게 · 칠하기) · tersave
#   python3 tests/emu_terra.py <jawbreaker 실행기> <프로젝트 폴더 (main.jb = tests/fixtures/ter-main.jb)>
#   그 뒤 저장한 그림 (16 비트 높이 + 스플랫) 으로 다시 실행해 같은 점의 높이가 같은지 봄 · 겹 그림 (grass.png · rock.png) 은 여기서 만듦
import mmap, os, shutil, struct, subprocess, sys, tempfile, time, zlib
exe, proj = sys.argv[1], sys.argv[2]
def png(path, rgb):
    raw = b''.join(b'\0' + bytes(rgb) * 4 for _ in range(4))
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', 4, 4, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw)) + ch(b'IEND', b''))
png(os.path.join(proj, 'grass.png'), (80, 160, 60)); png(os.path.join(proj, 'rock.png'), (120, 110, 100))
SIZE, SEQ, DONE, CMD, REP = 42040, 8240, 8244, 8248, 9272
d = tempfile.mkdtemp(); ctl = os.path.join(d, 'ctl.bin')
p = subprocess.Popen([exe, proj], env=dict(os.environ, JDH_RUN_CTRL=ctl), stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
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
def drag(x0, y0, x1, y1, k=8):
    cmd('mouse down %d %d' % (x0, y0))
    for i in range(1, k + 1): time.sleep(0.03); cmd('mouse move %d %d' % (x0 + (x1 - x0) * i / k, y0 + (y1 - y0) * i / k))
    cmd('mouse up %d %d' % (x1, y1))
def hy(x, y): r = cmd('terhit %d %d' % (x, y)).split('\t'); return float(r[2].split()[1]) if len(r) > 2 else None
time.sleep(2.0)
struct.pack_into('i', m, 4, 1); time.sleep(0.3)
L = cmd('terlist'); want('terlist', L.startswith('ok\nland\t2\tgrass.png\trock.png'), L)
h0 = hy(640, 360); want('terhit', h0 is not None, str(h0))
cmd('edit on'); want('terbrush', cmd('terbrush raise 8 1') == 'ok', '')
drag(640, 360, 650, 362); time.sleep(0.3); h1 = hy(640, 360)
want('raise', h1 is not None and h1 > h0 + 0.3, '%s -> %s' % (h0, h1))
cmd('terbrush lower 8 1'); drag(640, 360, 650, 362); time.sleep(0.3); h2 = hy(640, 360)
want('lower', h2 is not None and h2 < h1 - 0.3, '%s -> %s' % (h1, h2))
cmd('terbrush smooth 8 1'); drag(640, 360, 700, 380)
cmd('terbrush flatten 10 1'); drag(500, 400, 600, 400)
cmd('terbrush paint 10 1 2'); drag(640, 360, 700, 360)
want('bad brush', cmd('terbrush dig 3 1').startswith('err'), '')
want('brush off', cmd('terbrush off') == 'ok', '')
out = os.path.join(proj, 'terrain'); os.makedirs(out, exist_ok=True)
r = cmd('tersave land ' + out); want('tersave', r.startswith('ok\ttra.setTerrain([0, 5, 0], [80, 20, 80], "land", "terrain/land-height.png");\ttra.setSplatMap(') and os.path.exists(out + '/land-height.png') and os.path.exists(out + '/land-splat.png'), r)
want('missing', cmd('tersave nope ' + out).startswith('err'), '')
hit = cmd('terhit 640 360').split('\t'); p.kill(); p.wait()
x, y, z = map(float, hit[2].split()) if len(hit) > 2 else (0, 0, 0)
code = r.split('\t')[1:]
p2 = os.path.join(tempfile.mkdtemp(), 'TerRe'); shutil.copytree(proj, p2)
m2 = open(os.path.join(proj, 'main.jb'), encoding='utf-8').read().split('tra.setTerrainNoise')[0]
m2 += '\n    '.join(code) + '\n    tra.addLayer("land", 1, "grass.png", 4);\n    tra.addLayer("land", 2, "rock.png", 6);\n    print("reload=" + tra.heightAt("land", [%g, %g]));\n    jaw.terminate();\n}\n' % (x, z)
open(os.path.join(p2, 'main.jb'), 'w', encoding='utf-8').write(m2)
o = subprocess.run([exe, p2], capture_output=True, text=True, timeout=60).stdout
rv = float(o.split('reload=')[1].split()[0]) if 'reload=' in o else None
want('저장한 그림으로 다시 실행 = 같은 높이 (16 비트)', rv is not None and abs(rv - y) < 0.01, '%s vs %g' % (rv, y))
print('BAD', bad); sys.exit(1 if bad else 0)
