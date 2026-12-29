#!/bin/bash
# jaw.setAlert (리눅스): 가짜 notify-send 로 — 지금 · 없앤 예약은 안 울림 · 프로그램이 끝난 뒤에도 예약이 울림
#   bash tests/alert.sh <jawbreaker>
J=$(realpath "$1"); F=$(dirname "$(realpath "$0")")/fixtures/alert-main.jb; W=$(mktemp -d); cd "$W" || exit 1
mkdir bin A; cp "$F" A/main.jb; printf 'jbs 1\nname = AlertGame\nmain = main.jb\n' > A/project.jbs
printf '#!/bin/sh\nprintf "%%s|" "$@" >> "%s/log"\necho >> "%s/log"\n' "$W" "$W" > bin/notify-send; chmod +x bin/notify-send; touch log
export XDG_CACHE_HOME="$W/cache" PATH="$W/bin:$PATH" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
timeout 20 "$J" A | grep -q "alert ok" || { echo "✖ 실행"; exit 1; }
[ "$(wc -l < log)" = 1 ] && grep -qF -- '-a|AlertGame|--|AlertGame|now $(touch HACK) "q" <b>|' log || { echo "✖ 지금 알림"; cat log; exit 1; }
for i in 1 2 3 4 5 6 7 8 9 10; do grep -q "after exit" log && break; sleep 0.5; done
grep -q "after exit" log || { echo "✖ 끝난 뒤 예약"; exit 1; }
grep -q cancelled log && { echo "✖ 없앤 예약이 울림"; exit 1; }
[ -z "$(find . -name HACK)" ] && [ -z "$(find cache -type f)" ] || { echo "✖ 남은 것"; exit 1; }
rm -r "$W"; echo "alert test ok"
