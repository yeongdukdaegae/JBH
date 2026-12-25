#!/bin/sh
# Use python 게임이 파이썬 없는 PC 에서 도는지 — 실행 파일과 그것이 쓰는 공유 라이브러리만 있는 폴더 (chroot) 에서 돌림
#   쓰는 법: tests/py_clean.sh <프로젝트> <출력 파일>     (jdh 가 PATH 에 있어야 함 · root 가 아니면 sudo)
set -e
PROJ=$1; OUT=$2; C=$(mktemp -d); SU=; [ "$(id -u)" = 0 ] || SU=sudo
mkdir -p "$C/g" "$C/tmp" "$C/dev" "$C/proc"
jdh build exe "$PROJ" --target linux -o "$C/g/game" | tail -n 3
SDL=$(ldconfig -p | sed -n 's/.*libSDL2-2.0.so.0 .*=> //p' | head -n 1)
D=$(dirname "$(ldd "$C/g/game" | sed -n 's/.*libc.so.6 => \([^ ]*\).*/\1/p')")
for l in $( { ldd "$SDL"; ldd "$C/g/game"; echo "$SDL $D/libstdc++.so.6 $D/libgcc_s.so.1 $D/libutil.so.1 $D/libdl.so.2 $D/libpthread.so.0"; } | grep -o '/[^ ]*' | sort -u); do mkdir -p "$C$(dirname "$l")"; cp -L "$l" "$C$l"; done
[ -z "$(find "$C" -iname '*python*')" ] || { echo "✖ 시험 폴더에 파이썬이 있음"; exit 1; }
$SU mknod -m 666 "$C/dev/null" c 1 3; $SU mknod -m 666 "$C/dev/urandom" c 1 9
$SU unshare -m -p -f sh -c "mount -t proc proc '$C/proc'; env -i SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME=/tmp LD_LIBRARY_PATH='$D:$(dirname "$SDL")' '$(command -v timeout)' 40 '$(command -v chroot)' '$C' /g/game --no-box" < /dev/null > "$OUT" 2>&1 || true
cat "$OUT"
test -f "$C/g/game_data/python/common/lib/python313.zip" || { echo "✖ 파이썬이 풀리지 않음"; exit 1; }
$SU rm -rf "${C:?}"
