#!/bin/sh
# JDH 맥판 빌드 · 묶기 — 어느 OS 에서든 zig 로 (arm64 + x64 를 universal 하나로)
#   쓰는 법: tools/mac/build.sh   →  out/mac/JDH-mac.tar.gz
#     안: jdh-<버전>/{bin/jdh, bin/jawbreaker, Frameworks/SDL2.framework, sdk/, editor/native/, install.sh, uninstall.sh}
#   필요: zig (ZIG · 없으면 PATH 의 zig · 없으면 python3 -m ziglang) · python3 · curl + 7z (SDL2 받기 · 이미 있으면 안 받음)
#   서명: zig 링커의 ad-hoc 서명 (Developer ID 없음 → 처음 열 때 「그래도 열기」 안내)
set -e
cd "$(dirname "$0")/../.."
ROOT=$PWD
VER=$(sed -n 's/^#define JDH_VERSION "\(.*\)".*/\1/p' win/version.h)
[ -n "$VER" ] || { echo "✖ win/version.h 에서 버전을 찾지 못했습니다"; exit 1; }
if [ -n "$ZIG" ]; then :; elif command -v zig >/dev/null 2>&1; then ZIG=zig; else ZIG="python3 -m ziglang"; fi
OUT=$ROOT/out/mac; mkdir -p "$OUT"
MAC=$ROOT/runtime/mac
[ -f "$MAC/include/SDL2/SDL.h" ] || sh tools/mac/sdl-mac.sh "$MAC"
B=$ROOT/build/mac; D=$B/jdh-$VER; rm -rf "${D:?}"; mkdir -p "$D/bin" "$D/Frameworks" "$D/sdk/runtime/linux" "$D/editor/native"
STUB=$B/stub; mkdir -p "$STUB"
{ echo '/* 링크용 SDL2 (이름만) */'; sed 's/.*/void &(void) {}/' runtime/linux/sdl2.syms; } > "$STUB/stub.c"
SRCS=$(ls runtime/src/*.c | grep -v '/wasm')
for A in aarch64 x86_64; do
  $ZIG cc -target $A-macos.11.0 -O2 -w -o "$B/jdh-$A" src/jdh.c runtime/src/upnp.c -lm -lpthread
  $ZIG cc -target $A-macos.11.0 -shared -fPIC -O0 -w -Wl,-install_name,@rpath/SDL2.framework/Versions/A/SDL2 -o "$STUB/sdl-$A.dylib" "$STUB/stub.c"
  # jawbreaker: 라이브러리 없는 기본 실행기 — SDL2 = ../Frameworks · OpenSSL 은 그 맥의 것 (있으면)
  $ZIG cc -target $A-macos.11.0 -O2 -w -Iruntime/vendor -I"$MAC/include/SDL2" -D_REENTRANT -o "$B/jb-$A" $SRCS "$STUB/sdl-$A.dylib" -lm -lpthread \
    -Wl,-rpath,@executable_path/../Frameworks -Wl,-rpath,@executable_path
done
python3 tools/mac/lipo.py "$D/bin/jdh" "$B/jdh-aarch64" "$B/jdh-x86_64"
python3 tools/mac/lipo.py "$D/bin/jawbreaker" "$B/jb-aarch64" "$B/jb-x86_64"
# x64 조각은 링커 서명이 없음 → 맥이면 통째로 ad-hoc 서명
if command -v codesign >/dev/null 2>&1; then codesign --force -s - "$D/bin/jdh" "$D/bin/jawbreaker"; fi
chmod +x "$D/bin/jdh" "$D/bin/jawbreaker"
cp -r "$MAC/SDL2.framework" "$D/Frameworks/"
# SDK (리눅스판과 같은 것 + 맥 대상 파일)
cp sdk/jdh.h sdk/JawHelper.h sdk/jdh_plugin.h sdk/jdh_port.h sdk/jdh_gdi.h "$D/sdk/"
mkdir -p "$D/sdk/bridge" "$D/sdk/libs" "$D/sdk/templates/server" "$D/sdk/apk" "$D/sdk/runtime/wasm/sdl" "$D/sdk/runtime/win"
find sdk/bridge -maxdepth 1 -type f -exec cp {} "$D/sdk/bridge/" \;; cp sdk/libs/*.jbx sdk/libs/*.jbl "$D/sdk/libs/"; cp sdk/templates/server/* "$D/sdk/templates/server/"
cp editor/native/apk-tpl.json "$D/sdk/apk/"; cp runtime/wasm/sdl/SDL.h "$D/sdk/runtime/wasm/sdl/"
cp -r runtime/src runtime/vendor runtime/console "$D/sdk/runtime/"
cp runtime/win/app.manifest runtime/win/icon.ico runtime/win/icon.png "$D/sdk/runtime/win/"
# 게임에 같이 넣을 파이썬 (Use python · --target linux · mac 모두) — 받지 못하면 빼고 묶음
PYU=$ROOT/build/python-unix; if python3 tools/pybundle.py "$PYU"; then cp -r "$PYU" "$D/sdk/python-unix"; else echo "⚠ 게임에 넣을 파이썬을 만들지 못해 빼고 묶습니다"; [ -z "${CI:-}" ] || exit 1; fi
cp runtime/linux/sdl2.syms "$D/sdk/runtime/linux/"; cp -r "$MAC" "$D/sdk/runtime/mac"
[ -d build/linux/include ] && cp -r build/linux/include "$D/sdk/runtime/linux/include"   # --target linux 용 (있으면)
[ -d build/linux/sdl2-win ] && cp -r build/linux/sdl2-win "$D/sdk/SDL2"                  # --target windows 용 (있으면)
[ -f runtime/wasm/out/game.html ] && { mkdir -p "$D/sdk/html"; cp runtime/wasm/out/game.html "$D/sdk/html/"; }
[ -f runtime/wasm/out/jbw.wasm ] && { mkdir -p "$D/sdk/wasm"; cp runtime/wasm/out/jbw.wasm "$D/sdk/wasm/"; }
cp -r editor/native/docs "$D/editor/native/"; cp editor/native/ac-*.txt editor/native/patchnotes-*.txt "$D/editor/native/"
cp tools/mac/install.sh tools/mac/uninstall.sh tools/mac/README.txt "$D/"; chmod +x "$D/install.sh" "$D/uninstall.sh"
cp LICENSE NOTICE "$D/" 2>/dev/null || true
# 맥 Dev. 앱 (Swift 셸 + 웹 Dev.) — swiftc 가 있는 곳 (맥) 에서만
if command -v swiftc >/dev/null 2>&1; then sh tools/mac/devapp/build.sh "$D"; else echo "⚠ swiftc 가 없어 JawBreaker Dev.app 은 넣지 않았습니다 (맥에서 만드십시오)"; fi
tar -C "$B" -czf "$OUT/JDH-mac.tar.gz" "jdh-$VER"
echo "✔ $OUT/JDH-mac.tar.gz ($(du -h "$OUT/JDH-mac.tar.gz" | cut -f1))"
# .dmg (맥에서만 · hdiutil): 열면 jdh-<버전> 폴더 → install.sh
if command -v hdiutil >/dev/null 2>&1; then
  n=1   # hdiutil 은 가끔 (Resource busy 등) 실패함 → 까닭을 보이고 5 번까지 다시
  until rm -f "$OUT/JDH-mac.dmg"; hdiutil create -volname "JDH $VER" -srcfolder "$D" -format UDZO "$OUT/JDH-mac.dmg" >/dev/null; do
    [ $n -ge 5 ] && { echo "✖ JDH-mac.dmg 를 만들지 못했습니다" >&2; exit 1; }
    echo "… dmg 다시 ($n)"; n=$((n + 1)); sleep 10
  done
  echo "✔ $OUT/JDH-mac.dmg"
fi
