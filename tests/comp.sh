#!/bin/bash
# 컴퓨터 입력 제어 (jaw.getInputPermit · compClick · compHold · compReleaseKey · moveCs) — 가상 화면에서 다른 프로그램이 커서 · 키 · 버튼을 지켜봄
#   tests/comp.sh <jawbreaker>   (Xvfb · libXtst 필요)
set -e; J=$1; H=$(cd "$(dirname "$0")" && pwd); D=$(mktemp -d); trap 'rm -rf "${D:?}"' EXIT
mkdir "$D/CompGame"; cp "$H/fixtures/comp-main.jb" "$D/CompGame/main.jb"; printf 'jbs 1\nname = CompGame\nmain = main.jb\n' > "$D/CompGame/project.jbs"
cat > "$D/watch.py" <<'PY'
import ctypes as C, time, sys
x = C.CDLL('libX11.so.6'); x.XOpenDisplay.restype = C.c_void_p; x.XDefaultRootWindow.restype = C.c_ulong; x.XDefaultRootWindow.argtypes = [C.c_void_p]
x.XQueryPointer.argtypes = [C.c_void_p, C.c_ulong] + [C.c_void_p] * 7; x.XQueryKeymap.argtypes = [C.c_void_p, C.c_char_p]; x.XKeysymToKeycode.argtypes = [C.c_void_p, C.c_ulong]
d = x.XOpenDisplay(None); r = x.XDefaultRootWindow(d); a, b = C.c_ulong(), C.c_ulong(); px, py, wx, wy = (C.c_int() for _ in range(4)); m = C.c_uint()
seen = {'lmb': 0, 'rmb': 0, 'a': 0, 'b': 0, 'shift': 0}; path = []; key = {k: x.XKeysymToKeycode(d, s) for k, s in (('a', 0x61), ('b', 0x62), ('shift', 0xffe1))}; end = time.time() + float(sys.argv[1])
while time.time() < end:
    x.XQueryPointer(d, r, *(C.byref(v) for v in (a, b, px, py, wx, wy, m))); km = C.create_string_buffer(32); x.XQueryKeymap(d, km)
    if not path or path[-1] != (px.value, py.value): path.append((px.value, py.value))
    seen['lmb'] |= (m.value >> 8) & 1; seen['rmb'] |= (m.value >> 10) & 1
    down = {k: (km.raw[c >> 3] >> (c & 7)) & 1 for k, c in key.items()}
    for k in down: seen[k] |= down[k]
    time.sleep(0.001)
print('seen', all(seen.values()), 'smooth', len([p for p in path if 200 < p[0] < 400]) > 8, 'via', (200, 150) in path and (400, 300) in path and (100, 120) in path, 'end', path[-1] == (410, 310), 'released', not any(down.values()) and not m.value & 0x700)
PY
cat > "$D/go.sh" <<GO
python3 "$D/watch.py" 5 & sleep 0.6
SDL_AUDIODRIVER=dummy JB_INPUT_PERMIT=1 "$J" "$D/CompGame"; wait
GO
xvfb-run -a -s "-screen 0 800x600x24" bash "$D/go.sh" > "$D/out.txt" 2>&1 || true; cat "$D/out.txt"
grep -q "^comp ok" "$D/out.txt"; grep -q "^permit 0" "$D/out.txt"; grep -q "^move for 1" "$D/out.txt"
grep -q "seen True smooth True via True end True released True" "$D/out.txt"
JB_INPUT_PERMIT=0 "$J" "$D/CompGame" > "$D/no.txt" 2>&1 || true; grep -q "허락받지 않았습니다" "$D/no.txt"; ! grep -q "comp ok" "$D/no.txt"
echo "comp test ok"
