#!/bin/bash
# 콘솔로 변환 시험 (리눅스) — 쓰는 법: bash tests/console.sh <jdh 경로>
#   deck: zip 안의 run.sh 로 실행 (사용자 인수 전달 · 실행 권한) · port: 묶음을 풀어 -DJB_PORT=pc 로 컴파일 → 저장 · 패드 · 스레드가 도는지
#   switch: devkitPro 가 있으면 .nro 까지, 없으면 설치 안내 오류가 나오는지
set -e
J="$1"; R="$(cd "$(dirname "$0")/.." && pwd)"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; export LC_ALL=C.UTF-8 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
P="$T/ConGame"; mkdir "$P"; printf 'jbs 1\nname = ConGame\nmain = main.jb\n' > "$P/project.jbs"; cp "$R/tests/fixtures/consolebuild-main.jb" "$P/main.jb"
echo big > "$P/old.nro"; echo big > "$P/old.aab"
PAD="600:0:d,900:6:d"
ok() { for k in 'n 50' 'db 50' 'pad'; do grep -qxF "$k" "$1" || { echo "✖ $2: '$k' 없음"; cat "$1"; exit 1; }; done; }
"$J" build deck "$P" > "$T/deck.txt" 2>&1 || { cat "$T/deck.txt"; exit 1; }
mkdir "$T/d"; (cd "$T/d" && unzip -q "$P/ConGame-steamdeck.zip" && test -x ConGame/run.sh && test -x ConGame/ConGame)
(cd / && JDH_PADTEST="$PAD" timeout 60 "$T/d/ConGame/run.sh" < /dev/null) > "$T/d.txt" 2>&1; ok "$T/d.txt" "스팀 덱"
for c in switch xbox ps; do "$J" build port "$P" --console $c -o "$T/$c.zip" > "$T/p.txt" 2>&1 || { cat "$T/p.txt"; exit 1; }; unzip -l "$T/$c.zip" | grep -q "console/port_$c.c" || { echo "✖ port $c: 채울 파일 없음"; exit 1; }; done
"$J" build port "$P" --console wii > "$T/w.txt" 2>&1 && { echo "✖ 없는 콘솔을 받음"; exit 1; }; grep -q "알 수 없는 콘솔" "$T/w.txt"
mkdir "$T/x"; cd "$T/x"; unzip -q "$T/ps.zip"; cd ConGame-ps-port
if grep -aq "old.nro\|old.aab" assets/game.jbp; then echo "✖ 지난 결과물이 게임에 들어감"; exit 1; fi
(cmake -S . -B b -DJB_PORT=pc && cmake --build b -j4) > "$T/cm.txt" 2>&1 || { tail -30 "$T/cm.txt"; exit 1; }
for i in 1 2; do JDH_PADTEST="$PAD" timeout 60 ./b/game < /dev/null > "$T/g.txt" 2>&1; ok "$T/g.txt" "이식 참고 판 $i"; done
if [ -d "${DEVKITPRO:-/opt/devkitpro}/devkitA64" ]; then "$J" build switch "$P" -o "$T/g.nro" > "$T/s.txt" 2>&1 || { tail -20 "$T/s.txt"; exit 1; }; [ "$(head -c 20 "$T/g.nro" | tail -c 4)" = NRO0 ] || { echo "✖ .nro 가 아님"; exit 1; }; echo "switch: .nro"
else "$J" build switch "$P" > "$T/s.txt" 2>&1 && exit 1; grep -q "devkitPro 가 없습니다" "$T/s.txt" || { cat "$T/s.txt"; exit 1; }; fi
echo "console ok"
