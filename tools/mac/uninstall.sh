#!/bin/sh
# JDH 맥판 지우기 (설치한 곳 · 명령 링크) — 프로젝트 · 설정 (~/Library/Application Support/jdh-config) 은 그대로
PREFIX=${PREFIX:-$HOME/Library/Application Support/jdh}
BIN=${BIN:-$HOME/.local/bin}
rm -f "$BIN/jdh" "$BIN/jawbreaker"; rm -rf "$HOME/Applications/JawBreaker Dev.app" "${PREFIX:?}"
echo "✔ 지웠습니다: $PREFIX"
