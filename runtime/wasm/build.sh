#!/bin/bash
# C 엔진 → jbw.wasm (HTML · APK 게임용 · wasm32-wasi + Asyncify)
#   필요: zig (ZIG="python3 -m ziglang" 꼴로 바꿀 수 있음) · binaryen 의 wasm-opt (WASM_OPT 로 바꿀 수 있음 · npm i binaryen)
#   bash runtime/wasm/build.sh   → runtime/wasm/jbw.wasm
set -eu
H=$(cd "$(dirname "$0")" && pwd); S=$H/../src
ZIG=${ZIG:-zig}; WASM_OPT=${WASM_OPT:-wasm-opt}
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
SRC="lex parse check value builtins store run main gfx peer render audio vendor_impl ext_none wasm wasm_sdl wasm_stub"
for f in $SRC; do $ZIG cc -target wasm32-wasi -O2 -DJB_WASM -I"$H/sdl" -I"$S/../vendor" -c "$S/$f.c" -o "$O/$f.o" & done; wait
$ZIG cc -target wasm32-wasi -O2 -mexec-model=reactor -Wl,--export=__stack_pointer -o "$O/jbw0.wasm" "$O"/*.o
# 멈추는 곳은 jbw.yield 하나 (코루틴 차례 넘김) — 거기에 닿는 함수만 Asyncify 로 바뀜
#   ignore-indirect: 함수 포인터 호출은 멈추지 않음 (코루틴 시작은 rt_co_entry 가 직접 부름)
#   removelist: 식 계산 — 값을 돌려주는 함수 안에서는 기다림이 금지 (run.c 의 "값을 돌려주는 함수 안에서는 기다리는 명령 …") 라 멈추지 않음
$WASM_OPT "$O/jbw0.wasm" -O2 --asyncify --pass-arg=asyncify-imports@jbw.yield --pass-arg=asyncify-ignore-indirect \
  --pass-arg=asyncify-removelist@ev,evn,binNum,chkd,dco -o "$H/jbw.wasm"
ls -la "$H/jbw.wasm"
