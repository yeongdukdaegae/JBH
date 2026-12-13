#!/bin/sh
# JDH 리눅스판 지우기 (install.sh 로 설치한 것 · 설정 ~/.config/jdh 는 남김)
PREFIX=${PREFIX:-${XDG_DATA_HOME:-$HOME/.local/share}/jdh}
BIN=${BIN:-$HOME/.local/bin}
for c in jdh jawbreaker jbdev; do [ "$(readlink "$BIN/$c")" = "$PREFIX/bin/$c" ] && rm -f "$BIN/$c"; done
APPS=${XDG_DATA_HOME:-$HOME/.local/share}/applications; grep -qs "$PREFIX/bin/jbdev" "$APPS/jbdev.desktop" && rm -f "$APPS/jbdev.desktop"
[ -f "$PREFIX/bin/jdh" ] && rm -rf "${PREFIX:?}"
echo "✔ 지웠습니다 ($PREFIX) — 설정은 ~/.config/jdh 에 남아 있습니다"
