#!/bin/sh
# 리눅스 대상 실행 파일용 SDL2 머리 파일 (jdh build exe --target linux) — 이 PC 의 libsdl2-dev 에서 한 폴더로 모음
#   Debian · Ubuntu 는 SDL_config.h 를 CPU 마다 나눠 둠 (_real_SDL_config.h) → 한 파일로 합침 (x86_64 · aarch64 는 같은 설정)
#   쓰는 법: tools/linux/sdl-headers.sh <만들 폴더>   (예: runtime/linux/include → <폴더>/SDL2/SDL.h)
set -e
out="${1:?만들 폴더}"; src=/usr/include/SDL2
[ -f "$src/SDL.h" ] || { echo "✖ $src 가 없습니다 (sudo apt install libsdl2-dev)"; exit 1; }
mkdir -p "$out/SDL2"; cp "$src"/*.h "$out/SDL2/"
if grep -q '_real_SDL_config.h' "$out/SDL2/SDL_config.h"; then
  real=$(ls /usr/include/*/SDL2/_real_SDL_config.h 2>/dev/null | head -1)
  [ -n "$real" ] || { echo "✖ _real_SDL_config.h 를 찾지 못했습니다"; exit 1; }
  cp "$real" "$out/SDL2/SDL_config.h"
fi
# x86 에서 만든 설정이라도 aarch64 에서 쓸 수 있게: immintrin.h 는 x86 에서만
sed -i 's|^#define HAVE_IMMINTRIN_H 1|#if defined(__x86_64__) \|\| defined(__i386__)\n#define HAVE_IMMINTRIN_H 1\n#endif|' "$out/SDL2/SDL_config.h"
echo "✔ SDL2 머리 파일: $out/SDL2 ($(ls "$out/SDL2" | wc -l) 개)"
