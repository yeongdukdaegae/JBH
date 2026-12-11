#!/bin/sh
# 리눅스 Dev. (jbdev · 0.10.1) 를 zig 로 교차 컴파일할 때 쓸 X11 머리 파일 — 이 PC 의 libx11-dev · libxext-dev 에서 한 폴더로 모음
#   쓰는 법: tools/linux/x11-headers.sh <만들 폴더>   (→ <폴더>/X11/Xlib.h) · CPU 와 상관없는 머리 파일이라 x64 · arm64 가 같이 씀
set -e
out="${1:?만들 폴더}"; src=/usr/include/X11
for f in Xlib.h Xutil.h Xatom.h extensions/XShm.h; do [ -f "$src/$f" ] || { echo "✖ $src/$f 가 없습니다 (sudo apt install libx11-dev libxext-dev)"; exit 1; }; done
mkdir -p "$out"; rm -rf "$out/X11"; cp -r "$src" "$out/X11"
echo "✔ X11 머리 파일: $out/X11"
