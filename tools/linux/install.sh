#!/bin/sh
# JDH 리눅스판 설치 — 관리자 권한 없이 ~/.local 에 (PREFIX 로 바꿀 수 있음 · 예: sudo PREFIX=/opt/jdh BIN=/usr/local/bin ./install.sh)
set -e
SRC=$(cd "$(dirname "$0")" && pwd)
PREFIX=${PREFIX:-${XDG_DATA_HOME:-$HOME/.local/share}/jdh}
BIN=${BIN:-$HOME/.local/bin}
if [ "$SRC" != "$PREFIX" ]; then
  rm -rf "${PREFIX:?}.new"; mkdir -p "$(dirname "$PREFIX")"; cp -r "$SRC" "$PREFIX.new"
  rm -rf "${PREFIX:?}"; mv "$PREFIX.new" "$PREFIX"
fi
mkdir -p "$BIN"
ln -sf "$PREFIX/bin/jdh" "$BIN/jdh"; ln -sf "$PREFIX/bin/jawbreaker" "$BIN/jawbreaker"
echo "✔ 설치했습니다: $PREFIX  (명령: $BIN/jdh · $BIN/jawbreaker)"
case ":$PATH:" in *":$BIN:"*) ;; *) echo "• $BIN 이 PATH 에 없습니다 — ~/.profile 에 다음 줄을 넣으십시오: export PATH=\"$BIN:\$PATH\"";; esac
# 이 PC 에 있어야 하는 것 (없어도 jdh 는 돎 · 게임 창 · https 에만 필요)
have() { { ldconfig -p || /sbin/ldconfig -p; } 2>/dev/null | grep -q "$1" && return 0
  for d in /usr/lib /usr/lib64 /lib /lib64 /usr/lib/*-linux-gnu /lib/*-linux-gnu /usr/local/lib; do [ -e "$d/$1" ] && return 0; done; return 1; }
miss=""
have libSDL2-2.0.so.0 || miss="$miss libsdl2-2.0-0"
have libssl.so.3 || have libssl.so.1.1 || miss="$miss libssl3"
[ -n "$miss" ] && echo "• 게임 창 · https 에 필요한 것이 없습니다:$miss  (Ubuntu · Debian: sudo apt install$miss · Fedora: sudo dnf install SDL2 openssl-libs · Arch: sudo pacman -S sdl2 openssl)"
[ -d "$PREFIX/toolchain/zig" ] || echo "• zig 가 묶여 있지 않습니다 — 라이브러리 굽기 · jdh build exe 에는 zig 가 필요합니다 (JDH_ZIG 로 위치 지정)"
exit 0
