#!/bin/sh
# JDH 맥판 설치 — 관리자 권한 없이 ~/Library/Application Support/jdh 에 (PREFIX · BIN 으로 바꿀 수 있음)
set -e
SRC=$(cd "$(dirname "$0")" && pwd)
PREFIX=${PREFIX:-$HOME/Library/Application Support/jdh}
BIN=${BIN:-$HOME/.local/bin}
if [ "$SRC" != "$PREFIX" ]; then
  rm -rf "${PREFIX:?}.new"; mkdir -p "$(dirname "$PREFIX")"; cp -R "$SRC" "$PREFIX.new"
  rm -rf "${PREFIX:?}"; mv "$PREFIX.new" "$PREFIX"
fi
xattr -dr com.apple.quarantine "$PREFIX" 2>/dev/null || true   # 인터넷에서 받은 표시 지우기 (Gatekeeper 가 막지 않게)
mkdir -p "$BIN"
ln -sf "$PREFIX/bin/jdh" "$BIN/jdh"; ln -sf "$PREFIX/bin/jawbreaker" "$BIN/jawbreaker"
[ -d "$PREFIX/JawBreaker Dev.app" ] && { rm -rf "$HOME/Applications/JawBreaker Dev.app"; mkdir -p "$HOME/Applications"; ln -s "$PREFIX/JawBreaker Dev.app" "$HOME/Applications/JawBreaker Dev.app"; }
echo "✔ 설치했습니다: $PREFIX  (명령: $BIN/jdh · $BIN/jawbreaker)"
case ":$PATH:" in *":$BIN:"*) ;; *) echo "• $BIN 이 PATH 에 없습니다 — ~/.zshrc 에 다음 줄을 넣으십시오: export PATH=\"$BIN:\$PATH\"";; esac
command -v zig >/dev/null 2>&1 || [ -d "$PREFIX/toolchain/zig" ] || echo "• zig 가 없습니다 — 라이브러리 굽기 · jdh build exe 에 필요합니다 (brew install zig · 또는 JDH_ZIG 로 위치 지정)"
[ -e /opt/homebrew/opt/openssl@3/lib/libssl.3.dylib ] || [ -e /usr/local/opt/openssl@3/lib/libssl.3.dylib ] || echo "• https · wss 를 쓰려면 OpenSSL 3 이 필요합니다 (brew install openssl@3)"
exit 0
