#!/usr/bin/env python3
"""겉 (확장자) 과 속 (앞머리) 이 다른 파일 시험 — 이름만 그림 · 소리 · 모델 · 글꼴 · 동영상인 파일은 코드를 검사할 때부터 막히고, 진짜 파일은 그대로 열려야 함
   쓰는 법: python3 tests/file_head.py <실행기> <빈 폴더>"""
import os, shutil, socket, struct, subprocess, sys, time, urllib.request, urllib.error, zlib
from concurrent.futures import ThreadPoolExecutor
J, W = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]); HERE = os.path.dirname(os.path.abspath(__file__)); BAD = 0
def ok(name, c, more=''):
    global BAD; BAD += not c
    if not c or os.environ.get('V'): print(('✔ ' if c else '✖ ') + name, more, flush=True)
def png():
    c = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', 2, 2, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(bytes(14))) + c(b'IEND', b'')
WAV = b'RIFF' + struct.pack('<I', 836) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 1, 8000, 16000, 2, 16) + b'data' + struct.pack('<I', 800) + bytes(800)
BMP = b'BM' + struct.pack('<IIIIiiHHIIiiII', 70, 0, 54, 40, 2, 2, 1, 24, 0, 16, 0, 0, 0, 0) + bytes(16)
STL = b'solid PK\3\4 <html> made by hand'.ljust(80, b' ') + struct.pack('<I', 1) + struct.pack('<12fH', 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0)
STL2 = b'PK\3\4'.ljust(80, b' ') + STL[80:]      # 머리 80 바이트에 아무 글이나 있는 진짜 STL
OBJ = b'# <html>\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n'
EXE = b'MZ' + bytes(58) + struct.pack('<I', 128) + bytes(64) + b'PE\0\0' + bytes(300)
FAKE = {'Windows 실행 파일': EXE, '리눅스 실행 파일': b'\x7fELF\2\1\1' + bytes(300), '실행 파일': b'\xcf\xfa\xed\xfe' + bytes(300), '실행 스크립트': b'#!/bin/sh\necho hi\n', '웹페이지': b'\xef\xbb\xbf \r\n<!DOCTYPE HTML><script>alert(1)</script>',
        'PHP 코드': b'<?php system($_GET["c"]); ?>', 'svg': b'<svg onload="alert(1)"/>', 'zip 압축 파일': b'PK\3\4' + bytes(300), '압축 파일': b'\x1f\x8b\x08' + bytes(300), 'Windows 바로 가기': b'L\0\0\0\1\x14\2\0' + bytes(300), 'pdf 문서': b'%PDF-1.7\n' + bytes(300)}
HEAD = 'Use jawbreaker call jaw;\nUse DisPlayer call dis;\nUse Magellan call mag;\nUse soundMaster call sou;\n'
def proj(name, files, code):
    d = os.path.join(W, name); shutil.rmtree(d, ignore_errors=True); os.makedirs(d); open(d + '/project.jbs', 'w').write('jbs 1\nname = H\nmain = main.jb\n'); open(d + '/main.jb', 'w', encoding='utf-8').write(code)
    for f, b in files.items(): os.makedirs(os.path.dirname(d + '/' + f), exist_ok=True); open(d + '/' + f, 'wb').write(b)
    return d
def check(a):
    i, (name, ext, data, want) = a; d = proj('c%d' % i, {'a.' + ext: data}, HEAD + 'run{ mag.importFile("a.%s") save as ("f"); }\n' % ext)
    p = subprocess.run([J, '--check', '.'], cwd=d, capture_output=True, text=True, timeout=30); o = p.stdout + p.stderr
    return ('%s → .%s' % (name, ext), (p.returncode != 0 and '겉과 속이 다른' in o and want in o) if want else p.returncode == 0, o.strip()[:200])
T = [(n, e, b, n) for n, b in FAKE.items() for e in ('png', 'wav', 'mp3', 'ttf', 'glb', 'mp4', 'tl')]
T += [('소리', 'png', WAV, 'wav 소리'), ('그림', 'mp3', png(), 'png 그림'), ('그림', 'mp4', BMP, 'bmp 그림'), ('그림', 'obj', png(), 'png 그림'), ('모델', 'jpg', b'glTF' + bytes(40), 'glb 모델'), ('글꼴', 'gif', b'OTTO' + bytes(40), '글꼴')]
T += [('진짜 그림', 'png', png(), 0), ('속이 bmp 인', 'png', BMP, 0), ('속이 png 인', 'jpg', png(), 0), ('진짜 소리', 'wav', WAV, 0), ('속이 wav 인', 'mp3', WAV, 0), ('진짜 STL', 'stl', STL, 0), ('머리글이 PK 인 STL', 'stl', STL2, 0), ('진짜 OBJ', 'obj', OBJ, 0), ('알 수 없는 속', 'png', bytes(range(1, 200)), 0), ('빈', 'png', b'', 0)]
with ThreadPoolExecutor(4) as ex:
    for r in ex.map(check, enumerate(T)): ok(*r)
# 폴더째 불러오기 · 모델이 가리키는 그림 · 글꼴
d = proj('folder', {'art/a.png': png(), 'art/b.png': EXE}, HEAD + 'run{ mag.importFolder("art"); }\n'); p = subprocess.run([J, '--check', '.'], cwd=d, capture_output=True, text=True); ok('폴더째 불러올 때', p.returncode != 0 and 'art/b.png' in p.stdout + p.stderr, p.stdout + p.stderr)
d = proj('mtl', {'m.obj': b'mtllib m.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nusemtl a\nf 1/1 2/1 3/1\n', 'm.mtl': b'newmtl a\nmap_Kd t.png\n', 't.png': EXE}, 'Use jawbreaker call jaw;\nUse obJector call oje;\nUse Magellan call mag;\nrun{ mag.importFile("m.obj") save as ("m"); oje.setDisplay(); oje.setupObject(); oje.setModel([0, 0, 0], [1, 1, 1], "x", "m"); jaw.wait(300); jaw.terminate(); }\n')
p = subprocess.run([J, '--shot', 'o.png', '--shot-at', '1500', '--no-box', '.'], cwd=d, capture_output=True, text=True, timeout=30, env=dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')); ok('모델이 가리키는 그림', "t.png' 은(는) 이름은 그림" in p.stdout + p.stderr and p.returncode >= 0, p.stdout + p.stderr)
# 서버의 공개 폴더: 속이 실행 파일 · 웹페이지인 그림은 보내지 않음
s = socket.socket(); s.bind(('127.0.0.1', 0)); port = s.getsockname()[1]; s.close()
d = proj('serve', {'pub/ok.png': png(), 'pub/exe.png': EXE, 'pub/page.jpg': FAKE['웹페이지'], 'pub/real.html': b'<html>hi</html>', 'pub/tool.exe': EXE}, 'Use jawbreaker call jaw;\nUse Zerver call zer;\nvar compound call q;\nrun{\n    zer.host("web", %d);\n    zer.serve("web", "/", "pub");\n    loop{ zer.receive("web") as ("q"); }\n}\n' % port)
f = open(d + '/log.txt', 'w'); q = subprocess.Popen([J, '--hide', '.'], cwd=d, stdout=f, stderr=f, env=dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')); op = urllib.request.build_opener(urllib.request.ProxyHandler({}))
def get(p):
    try: r = op.open('http://127.0.0.1:%d/%s' % (port, p), timeout=4); return r.status, r.read()
    except urllib.error.HTTPError as e: return e.code, b''
    except Exception as e: return 0, str(e).encode()
for _ in range(40):
    if get('ok.png')[0]: break
    time.sleep(.25)
R = {n: get(n) for n in ('ok.png', 'real.html', 'tool.exe', 'exe.png', 'page.jpg')}; q.kill(); q.wait(); f.close(); log = open(d + '/log.txt', encoding='utf-8').read()
ok('서버: 진짜 그림 · 웹페이지 · 제 이름을 쓴 exe 는 보냄', R['ok.png'] == (200, png()) and R['real.html'][0] == 200 and R['tool.exe'][0] == 200, str({k: v[0] for k, v in R.items()}) + log[-300:])
ok('서버: 이름만 그림인 파일은 안 보냄', b'MZ' not in R['exe.png'][1] and R['exe.png'][0] != 200 and R['page.jpg'][0] != 200, str(R['exe.png'])[:80] + str(R['page.jpg'])[:80])
print('%s 겉과 속이 다른 파일 시험 %d가지 · 문제 %d' % ('✖' if BAD else '✔', len(T) + 4, BAD)); sys.exit(BAD > 0)
