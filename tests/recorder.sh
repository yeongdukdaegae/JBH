#!/bin/bash
# Recorder 플러그인 시험 (리눅스 · 디스플레이 없이 SDL dummy)
#   가짜 Dev. (tests/recorder_host.c) 로 recorder.so 를 불러: 메뉴 (매크로 1 · 30 fps) → ● 녹화 → 2 초 뒤 ■ 중지
#   "jdh" 자리에 작은 스크립트 (jdh run <proj> 옵션… → jawbreaker 옵션… <proj>) — 실행기 컴파일 없이
#   확인: recorder.json · AVI (RIFF · MJPG · 30 fps · 프레임 수) · 매크로 (오른쪽 키 0.3 ~ 1.3 초) 로 상자가 움직였는지 (프레임 JPEG 의 노란 상자 x)
#   쓰는 법: bash tests/recorder.sh   (PATH 에 jawbreaker · cc · python3)
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd); W=$(mktemp -d)
cc -shared -fPIC -O2 -I "$ROOT/sdk" -o "$W/recorder.so" "$ROOT/sdk/plugins/recorder/recorder.c"
cc -O1 -rdynamic -I "$ROOT/sdk" -o "$W/host" "$ROOT/tests/recorder_host.c" -ldl
mkdir -p "$W/g"; printf 'jbs 1\n' > "$W/g/project.jbs"; cp "$ROOT/tests/fixtures/rec-main.jb" "$W/g/main.jb"
cat > "$W/jdh" <<'EOS'
#!/bin/sh
p="$2"; shift 2; cd "$p" && exec jawbreaker "$@" .
EOS
chmod +x "$W/jdh"
printf 'proj %s\npicks 2\nclick\npicks 18\nclick\npicks 0\nclick\nsleep 6000\npicks 0\nclick\nwait 60000\npicks 23\nclick\npicks 0\nclick\nsleep 4000\npicks 0\nclick\nwait 60000\nclose\n' "$W/g" | (cd "$W" && SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 120 "$W/host" "$W/recorder.so" "$W/jdh" "$W/cfg") > "$W/out.txt" 2>&1 || true
grep -v '^\[menu\]\|^\[/menu\]' "$W/out.txt" | uniq | tail -12
python3 - "$W" <<'EOP'
import sys, os, glob, json, struct, io
W = sys.argv[1]; bad = []
def check(c, m): print(('✔ ' if c else '✖ ') + m); (None if c else bad.append(m))
cfg = json.load(open(os.path.join(W, 'g', 'emulator', 'recorder.json')))
check(cfg.get('macro') == 1 and cfg.get('fps') == 30, 'recorder.json 매크로 1 · 30 fps (%s)' % cfg)
out = open(os.path.join(W, 'out.txt'), encoding='utf-8', errors='replace').read()
check('● 녹화를 마쳤습니다' in out and '(중지)' in out, '실행기가 중지로 마침')
f = sorted(glob.glob(os.path.join(W, 'g', 'recordings', '*.avi')), key=os.path.getmtime); check(len(f) == 2, 'AVI 둘 (%d)' % len(f))
check(cfg.get('sound') == 0, 'recorder.json 소리 끔')
if len(f) == 2:
    e = open(f[1], 'rb').read(); i = e.find(b'avih'); ns, = struct.unpack('<I', e[i+32:i+36])
    check(ns == 1 and b'auds' not in e[:600] and b'01wb' not in e, '소리를 끈 녹화 = 영상 줄만 (%d)' % ns)
if f:
    d = open(f[0], 'rb').read()
    check(d[:4] == b'RIFF' and d[8:12] == b'AVI ', 'RIFF AVI')
    i = d.find(b'avih'); us, = struct.unpack('<I', d[i+8:i+12]); n, = struct.unpack('<I', d[i+24:i+28])
    check(abs(us - 33333) < 5, 'fps 30 (%d µs)' % us); check(n >= 30, '프레임 %d' % n)
    check(b'MJPG' in d[:400], 'MJPG')
    frames = []; p = d.find(b'movi') + 4; ie = d.rfind(b'idx1')   # movi 의 덩어리를 차례로 (홀수 길이는 1 바이트 채움) · idx1 앞까지
    snd = 0
    while 0 < p < ie and d[p:p+4] in (b'00dc', b'01wb'):
        L, = struct.unpack('<I', d[p+4:p+8])
        if d[p:p+4] == b'00dc': frames.append(d[p+8:p+8+L])
        else: snd += L // 4
        p += 8 + L + (L & 1)
    check(abs(snd / 48000 - n / 30) < 0.05, '소리 줄 길이 %.2f 초 = 영상 %.2f 초' % (snd / 48000, n / 30))
    check(len(frames) == n, 'idx 프레임 수 %d = %d' % (len(frames), n))
    try:
        from PIL import Image
        def boxx(k):
            im = Image.open(io.BytesIO(frames[k])).convert('RGB'); w, h = im.size; xs = [x for x in range(w) if (lambda c: c[0] > 200 and c[1] > 150 and c[2] < 80)(im.getpixel((x, h // 2)))]
            return xs[0] if xs else -1
        a, b = boxx(3), boxx(min(len(frames) - 1, 60))
        check(a >= 0 and b - a > 200, '매크로로 상자가 오른쪽으로 (%d → %d)' % (a, b))
    except ImportError:
        print('· PIL 없음 — 상자 위치 확인 건너뜀')
print('recorder ok' if not bad else 'recorder FAIL')
EOP
