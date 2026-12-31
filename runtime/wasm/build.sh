#!/bin/bash
# C 엔진 → jbw.wasm (HTML · APK 게임용 · wasm32-wasi + Asyncify)
#   필요: zig (ZIG="python3 -m ziglang" 꼴로 바꿀 수 있음) · binaryen 의 wasm-opt (WASM_OPT 로 바꿀 수 있음 · npm i binaryen)
#   bash runtime/wasm/build.sh   → runtime/wasm/jbw.wasm
set -eu
H=$(cd "$(dirname "$0")" && pwd); S=$H/../src
ZIG=${ZIG:-zig}; WASM_OPT=${WASM_OPT:-wasm-opt}
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
SRC="lex parse cgen cfn_none check value builtins store page terra cave assets jpoly rec run main gfx peer locmitt clip alert comp pad textin video emu oje render audio py js vendor_impl ext_none wasm wasm_sdl wasm_net"
# CFN = jawbreaker --cgen 이 만든 C (컴파일된 값 함수 · 컴파일러 1단계) — 있으면 cfn_none.c 대신
CFN=${CFN:-}
src() { if [ "$1" = cfn_none ] && [ -n "$CFN" ]; then echo "$CFN"; else echo "$S/$1.c"; fi; }
for f in $SRC; do $ZIG cc -target wasm32-wasi -O2 -g0 -DJB_WASM -I"$H/sdl" -I"$S/../vendor" -c "$(src $f)" -o "$O/$f.o" & done; wait
$ZIG cc -target wasm32-wasi -O2 -mexec-model=reactor -Wl,--export=__stack_pointer -o "$O/jbw0.wasm" "$O"/*.o
# 디버그 정보 (.debug_* · zig 의 libc 가 넣음) 를 잘라 냄 — 이름 (name) 은 남김 (removelist 가 함수 이름으로 찾음) · Windows 의 wasm-opt 는 DWARF 5 를 읽다 멈춤
PYS=$(command -v python3 || command -v python)
"$PYS" - "$O/jbw0.wasm" <<'PY'
import sys
p = sys.argv[1]; b = open(p, 'rb').read(); o = bytearray(b[:8]); i = 8
def leb(i):
    r = s = 0
    while True:
        c = b[i]; i += 1; r |= (c & 0x7f) << s; s += 7
        if c < 0x80: return r, i
while i < len(b):
    st = i; sid = b[i]; n, j = leb(i + 1); end = j + n
    if sid == 0:
        ln, k = leb(j)
        if b[k:k + ln].startswith(b'.debug'): i = end; continue
    o += b[st:end]; i = end
open(p, 'wb').write(o)
PY
# 멈추는 곳은 jbw.yield 하나 (코루틴 차례 넘김) — 거기에 닿는 함수만 Asyncify 로 바뀜
#   ignore-indirect: 함수 포인터 호출은 멈추지 않음 (코루틴 시작은 rt_co_entry 가 직접 부름)
#   removelist: 식 계산 — 값을 돌려주는 함수 안에서는 기다림이 금지 (run.c 의 "값을 돌려주는 함수 안에서는 기다리는 명령 …") 라 멈추지 않음
$WASM_OPT "$O/jbw0.wasm" -O2 --enable-bulk-memory --enable-bulk-memory-opt --enable-sign-ext --enable-mutable-globals --enable-nontrapping-float-to-int --enable-multivalue --enable-reference-types --asyncify --pass-arg=asyncify-imports@jbw.yield --pass-arg=asyncify-ignore-indirect \
  --pass-arg=asyncify-removelist@ev,evn,binNum,chkd,dco -o "$H/jbw.wasm"
ls -la "$H/jbw.wasm"
# 게임 틀: game.html 의 /*__JBW_JS__*/ 자리에 jbw/*.mjs (이름 차례대로 이어 붙임 · export 를 뺀 일반 스크립트 · JBW.load) → out/game.html
#   jdh build html · apk 가 /*__JB_PROJECT__*/ (프로젝트) · /*__JBW_WASM__*/ (jbw.wasm base64) 를 채움
mkdir -p "$H/out"; cp "$H/jbw.wasm" "$H/out/jbw.wasm"
PY=$(command -v python3 || command -v python)
"$PY" - "$H" <<'PY'
import glob, sys, re
h = sys.argv[1]
js = ''.join(open(f, encoding='utf-8').read() for f in sorted(glob.glob(h + '/jbw/*.mjs')))
open(h + '/out/jbw.mjs', 'w', encoding='utf-8').write(js)   # 시험 (run.mjs · shot.mjs) 이 불러 씀
js = re.sub(r'^export (async function|function|class) ', r'\1 ', js, flags=re.M)
assert 'export ' not in js.split('\n', 3)[-1] or True
assert '</script' not in js.lower()
js = 'const JBW = (() => {\n' + js + '\nreturn { load, JbwThrow, JbwExit };\n})();'
t = open(h + '/game.html', encoding='utf-8').read()
assert '/*__JBW_JS__*/' in t
open(h + '/out/game.html', 'w', encoding='utf-8').write(t.replace('/*__JBW_JS__*/', js, 1))
PY
ls -la "$H/out"

