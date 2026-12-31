#!/bin/sh
# JDH 리눅스판 빌드 · 묶기 — x86_64 · aarch64 를 한 PC 에서 (zig 로 교차 컴파일)
#   쓰는 법: tools/linux/build.sh [x64|arm64 …]     (기본 = 둘 다)
#   필요: zig (ZIG 환경 변수 · 없으면 PATH 의 zig · 없으면 python3 -m ziglang) · libsdl2-dev (머리 파일만) · dpkg-deb (.deb · 없으면 건너뜀)
#   ZIGPKG = 묶음에 넣을 zig 폴더 (대상 CPU 의 것 · CI 가 pip 로 받아 줌 · 없으면 넣지 않음 → 라이브러리 굽기 · build exe 에 zig 가 따로 필요)
#   결과: out/linux/JDH-linux-<arch>.tar.gz · out/linux/jdh_<버전>_<amd64|arm64>.deb
#     tar.gz 안: jdh-<버전>/{bin/jdh, bin/jawbreaker, bin/jbdev (리눅스 Dev.), share/ (아이콘 · .desktop), sdk/, editor/native/, toolchain/zig/, install.sh, uninstall.sh}
#   리눅스 Dev. 에는 libx11-dev · libxext-dev (머리 파일만) 도 필요
set -e
cd "$(dirname "$0")/../.."
ROOT=$PWD
VER=$(sed -n 's/^#define JDH_VERSION "\(.*\)".*/\1/p' win/version.h)
[ -n "$VER" ] || { echo "✖ win/version.h 에서 버전을 찾지 못했습니다"; exit 1; }
if [ -n "$ZIG" ]; then :; elif command -v zig >/dev/null 2>&1; then ZIG=zig; else ZIG="python3 -m ziglang"; fi
ARCHES=${*:-x64 arm64}
OUT=$ROOT/out/linux; mkdir -p "$OUT"
INC=$ROOT/build/linux/include
[ -f "$INC/SDL2/SDL.h" ] || "$ROOT/tools/linux/sdl-headers.sh" "$INC"
XINC=$ROOT/build/linux/xinclude
[ -f "$XINC/X11/Xlib.h" ] || "$ROOT/tools/linux/x11-headers.sh" "$XINC"
# 실행 성능이 먼저 (CLAUDE.md): 배포본은 -O2 · 디버그 정보 없이 (-s) — -march=x86-64-v2 · LTO 는 재 보고 정함 (아직 안 씀)
# 게임에 같이 넣을 파이썬 (Use python · --target linux · mac 모두) — 받지 못하면 빼고 묶음 (그때는 실행하는 PC 의 파이썬)
PYU=$ROOT/build/python-unix; python3 tools/pybundle.py "$PYU" || { rm -rf "${PYU:?}"; echo "⚠ 게임에 넣을 파이썬을 만들지 못해 빼고 묶습니다"; [ -z "${CI:-}" ] || exit 1; }
for A in $ARCHES; do
  case $A in
    x64) ZT=x86_64; DEB=amd64 ;;
    arm64) ZT=aarch64; DEB=arm64 ;;
    *) echo "✖ 알 수 없는 CPU: $A (x64 · arm64)"; exit 1 ;;
  esac
  echo "== $A"
  D=$ROOT/build/linux/$A/jdh-$VER; rm -rf "${D:?}"; mkdir -p "$D/bin" "$D/sdk/runtime/linux" "$D/editor/native"
  # jdh: musl 로 정적 링크 (어느 배포판에서든 그대로 돎 · dlopen 을 쓰지 않음)
  $ZIG cc -target $ZT-linux-musl -O2 -s -static -w -o "$D/bin/jdh" src/jdh.c runtime/src/upnp.c -lm -lpthread
  # jawbreaker: 라이브러리 없는 기본 실행기 (jawbreaker <프로젝트 폴더>) — SDL2 · OpenSSL 은 그 PC 의 것 (glibc 2.28 부터)
  STUB=$ROOT/build/linux/$A/stub; mkdir -p "$STUB"
  { echo '/* 링크용 SDL2 (이름만) */'; sed 's/.*/void &(void) {}/' runtime/linux/sdl2.syms; } > "$STUB/stub.c"
  $ZIG cc -target $ZT-linux-gnu.2.28 -shared -fPIC -O0 -w -Wl,-soname,libSDL2-2.0.so.0 -o "$STUB/libSDL2-2.0.so.0" "$STUB/stub.c"
  SRCS=$(ls runtime/src/*.c | grep -v '/wasm')
  $ZIG cc -target $ZT-linux-gnu.2.28 -O2 -s -w -Iruntime/vendor -I"$INC/SDL2" -D_REENTRANT -o "$D/bin/jawbreaker" $SRCS "$STUB/libSDL2-2.0.so.0" -lm -lpthread -ldl
  # jbdev (리눅스 Dev.): X11 을 직접 씀 — libX11 · libXext 는 그 PC 의 것 (링크용은 이름만 · SDL2 와 같은 방법)
  for L in X11:x11 Xext:xext; do n=${L%%:*}; f=${L##*:}
    { echo '/* 링크용 (이름만) */'; sed 's/.*/void &(void) {}/' src/linux/$f.syms; } > "$STUB/$f.c"
    $ZIG cc -target $ZT-linux-gnu.2.28 -shared -fPIC -O0 -w -Wl,-soname,lib$n.so.6 -o "$STUB/lib$n.so.6" "$STUB/$f.c"; done
  $ZIG cc -target $ZT-linux-gnu.2.28 -O2 -s -w -Iruntime/vendor -I"$XINC" -o "$D/bin/jbdev" src/linux/jbdev.c "$STUB/libX11.so.6" "$STUB/libXext.so.6" -lm -ldl
  mkdir -p "$D/share"; cp win/jdh.png "$D/share/jbdev.png"; cp tools/linux/jbdev.desktop "$D/share/jbdev.desktop"
  # 공식 플러그인 묶음 — Dev. 가 처음 열 때 ~/.config/jdh/plugins 에 풂 (git · guide 는 켬)
  for p in git guide; do mkdir -p "$D/plugins/$p"; $ZIG cc -target $ZT-linux-gnu.2.28 -shared -fPIC -O2 -s -w -Isdk -o "$D/plugins/$p/$p.so" sdk/plugins/$p/$p.c
    cp sdk/plugins/$p/plugin.json "$D/plugins/$p/"; cp -r sdk/plugins/$p/lang "$D/plugins/$p/"; done
  # SDK (build-win.bat 과 같은 것 + 리눅스 대상 파일)
  cp sdk/jdh.h sdk/JawHelper.h sdk/jdh_plugin.h sdk/jdh_port.h sdk/jdh_gdi.h "$D/sdk/"
  mkdir -p "$D/sdk/bridge" "$D/sdk/libs" "$D/sdk/templates/server" "$D/sdk/apk" "$D/sdk/runtime/wasm/sdl"
  find sdk/bridge -maxdepth 1 -type f -exec cp {} "$D/sdk/bridge/" \;; cp sdk/libs/*.jbx sdk/libs/*.jbl "$D/sdk/libs/"; cp sdk/templates/server/* "$D/sdk/templates/server/"
  for p in hello forest emulator styler modellist layercake git recorder guide; do mkdir -p "$D/sdk/plugins/$p"; cp sdk/plugins/$p/*.c sdk/plugins/$p/plugin.json "$D/sdk/plugins/$p/"; for h in sdk/plugins/$p/*.h; do [ -f "$h" ] && cp "$h" "$D/sdk/plugins/$p/"; done; [ -d sdk/plugins/$p/lang ] && cp -r sdk/plugins/$p/lang "$D/sdk/plugins/$p/"; done
  cp editor/native/apk-tpl.json "$D/sdk/apk/"; cp runtime/wasm/sdl/SDL.h "$D/sdk/runtime/wasm/sdl/"
  cp -r runtime/src runtime/vendor runtime/console "$D/sdk/runtime/"
  mkdir -p "$D/sdk/runtime/win"; cp runtime/win/app.manifest runtime/win/icon.ico runtime/win/icon.png "$D/sdk/runtime/win/"
  [ -f runtime/mac/include/SDL2/SDL.h ] || sh tools/mac/sdl-mac.sh runtime/mac || echo "⚠ 맥용 SDL2 를 받지 못해 --target mac 의 .app 에 SDL2 가 빠집니다"
  [ -d runtime/mac ] && cp -r runtime/mac "$D/sdk/runtime/mac"   # --target mac 용
  [ -d "$PYU" ] && cp -r "$PYU" "$D/sdk/python-unix"
  cp runtime/linux/sdl2.syms "$D/sdk/runtime/linux/"; cp -r "$INC" "$D/sdk/runtime/linux/include"
  [ -d build/linux/sdl2-win ] && cp -r build/linux/sdl2-win "$D/sdk/SDL2"   # --target windows 용 (CI 가 받아 둠)
  [ -f runtime/wasm/out/game.html ] && { mkdir -p "$D/sdk/html"; cp runtime/wasm/out/game.html "$D/sdk/html/"; }
  [ -f runtime/wasm/out/jbw.wasm ] && { mkdir -p "$D/sdk/wasm"; cp runtime/wasm/out/jbw.wasm "$D/sdk/wasm/"; }
  cp -r editor/native/docs "$D/editor/native/"; cp editor/native/ac-*.txt editor/native/patchnotes-*.txt "$D/editor/native/"
  ZP=$(eval echo \${ZIGPKG_$A:-}); [ -n "$ZP" ] && [ -d "$ZP" ] && { mkdir -p "$D/toolchain"; cp -r "$ZP" "$D/toolchain/zig"; }
  cp tools/linux/install.sh tools/linux/uninstall.sh "$D/"; chmod +x "$D/install.sh" "$D/uninstall.sh"
  cp LICENSE NOTICE "$D/" 2>/dev/null || true
  tar -C "$(dirname "$D")" -czf "$OUT/JDH-linux-$A.tar.gz" "jdh-$VER"
  echo "✔ $OUT/JDH-linux-$A.tar.gz ($(du -h "$OUT/JDH-linux-$A.tar.gz" | cut -f1))"
  # .deb (Ubuntu · Debian): /opt/jdh + /usr/bin 링크
  if command -v dpkg-deb >/dev/null 2>&1; then
    P=$ROOT/build/linux/$A/deb; rm -rf "${P:?}"; mkdir -p "$P/DEBIAN" "$P/opt" "$P/usr/bin"
    cp -r "$D" "$P/opt/jdh"; rm -f "$P/opt/jdh/install.sh" "$P/opt/jdh/uninstall.sh"
    ln -s /opt/jdh/bin/jdh "$P/usr/bin/jdh"; ln -s /opt/jdh/bin/jawbreaker "$P/usr/bin/jawbreaker"; ln -s /opt/jdh/bin/jbdev "$P/usr/bin/jbdev"
    mkdir -p "$P/usr/share/applications" "$P/usr/share/icons/hicolor/256x256/apps"   # 바탕화면 메뉴 · 아이콘
    sed -e 's|@BIN@|/opt/jdh/bin|' -e 's|@ICON@|jbdev|' tools/linux/jbdev.desktop > "$P/usr/share/applications/jbdev.desktop"; cp win/jdh.png "$P/usr/share/icons/hicolor/256x256/apps/jbdev.png"
    DV=$(echo "$VER" | sed 's/^\([0-9.]*\)\([a-z]\)$/\1+\2/')
    SZ=$(du -sk "$P/opt" | cut -f1)
    cat > "$P/DEBIAN/control" <<EOC
Package: jdh
Version: $DV
Architecture: $DEB
Maintainer: JawBreaker
Installed-Size: $SZ
Depends: libc6 (>= 2.28), libsdl2-2.0-0, libx11-6, libxext6
Recommends: libssl3 | libssl1.1, xdg-desktop-portal | zenity
Suggests: python3
Section: devel
Priority: optional
Homepage: https://github.com/yeongdukdaegae/JBH
Description: JawBreaker Development Helper (JDH)
 jdh command, jawbreaker runner and JawBreaker Dev. (jbdev) editor for the
 Jawbreaker language and game engine.
EOC
    dpkg-deb --root-owner-group --build "$P" "$OUT/jdh_${DV}_$DEB.deb" >/dev/null
    echo "✔ $OUT/jdh_${DV}_$DEB.deb"
  fi
done
