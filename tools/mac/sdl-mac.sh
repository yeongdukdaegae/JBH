#!/bin/sh
# 맥 대상 (jdh build exe --target mac) 용 SDL2 — SDL 공식 맥 판 (dmg) 의 SDL2.framework 에서 실행 파일 · Info.plist 만 꺼냄 (서명 그대로)
#   쓰는 법: tools/mac/sdl-mac.sh <만들 폴더>   (예: runtime/mac → <폴더>/SDL2.framework/Versions/A/SDL2)
#   필요: curl · 7z (리눅스 · Windows) 또는 hdiutil (맥)
set -e
out="${1:?만들 폴더}"; ver="${SDL_MAC_VER:-2.30.11}"
[ -f "$out/SDL2.framework/Versions/A/SDL2" ] && [ -f "$out/include/SDL2/SDL.h" ] && { echo "✔ 이미 있음: $out/SDL2.framework"; exit 0; }
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
curl -fsSL -o "$tmp/SDL2.dmg" "https://github.com/libsdl-org/SDL/releases/download/release-$ver/SDL2-$ver.dmg"
if command -v hdiutil >/dev/null 2>&1; then
  hdiutil attach -nobrowse -readonly -mountpoint "$tmp/m" "$tmp/SDL2.dmg" >/dev/null; fw="$tmp/m/SDL2.framework"
else
  7z x -y -o"$tmp/x" "$tmp/SDL2.dmg" >/dev/null || true   # HFS 의 링크 몇 개는 못 풀어도 됨
  fw=$(find "$tmp/x" -type d -name SDL2.framework | head -1)
fi
[ -f "$fw/Versions/A/SDL2" ] || { echo "✖ SDL2.framework 를 찾지 못했습니다"; exit 1; }
mkdir -p "$out/SDL2.framework/Versions/A/Resources"
cp "$fw/Versions/A/SDL2" "$out/SDL2.framework/Versions/A/SDL2"
cp "$fw/Versions/A/Resources/Info.plist" "$out/SDL2.framework/Versions/A/Resources/Info.plist"
mkdir -p "$out/include/SDL2"; cp "$fw/Versions/A/Headers/"*.h "$out/include/SDL2/"   # 맥 설정 (SDL_config_macosx.h) 의 머리 파일
sed -i.bak 's|#include <SDL2/|#include <|' "$out/include/SDL2/"*.h && rm -f "$out/include/SDL2/"*.bak   # 프레임워크식 <SDL2/x.h> → <x.h> (리눅스 · Windows 와 같은 -I 방식)
lic=$(find "$tmp" -name License.txt | head -1); [ -n "$lic" ] && cp "$lic" "$out/SDL2-License.txt"
command -v hdiutil >/dev/null 2>&1 && hdiutil detach "$tmp/m" >/dev/null || true
echo "✔ SDL2 $ver (맥 · arm64 + x64): $out/SDL2.framework"
