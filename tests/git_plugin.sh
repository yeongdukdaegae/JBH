#!/bin/bash
# Git 공식 플러그인 시험 (리눅스 Dev.) — 쓰는 법: bash tests/git_plugin.sh <jbdev 경로>
#   새 HOME: 설치본 bin/../plugins/git 을 Dev. 가 처음 열 때 풀고 켜는지 · 임시 저장소에서 스테이지 (네모 누름) · 메시지 · Ctrl+Enter 커밋
#   이름 · 이메일이 없으면 안내 → 넣은 뒤 커밋이 들어가는지 (git log)
set -e
JB="$1"; T=$(mktemp -d); export HOME="$T/home" XDG_CONFIG_HOME="$T/home/.config" LC_ALL=C.UTF-8; mkdir -p "$HOME"
P="$T/P"; mkdir -p "$P"; cd "$P"
printf 'jbs 1\nname = P\nmain = main.jb\n' > project.jbs; printf 'Use jawbreaker call jaw;\nrun { print("a"); }\n' > main.jb
git init -q; git -c user.name=t -c user.email=t@t add -A; git -c user.name=t -c user.email=t@t commit -qm init
printf 'Use jawbreaker call jaw;\nrun { print("b"); }\n' > main.jb; echo new > added.jb; mkdir -p songs/deep; git init -q --bare "$T/r.git"
Xvfb :94 -screen 0 1400x900x24 >/dev/null 2>&1 & XP=$!; export DISPLAY=:94
for i in $(seq 50); do xwininfo -root >/dev/null 2>&1 && break; sleep 0.2; done
run() { "$JB" "$P/main.jb" > "$T/dev.log" 2>&1 & DP=$!; W=""
  for i in $(seq 60); do W=$(xdotool search --name "JawBreaker Dev" 2>/dev/null | head -1); [ -n "$W" ] && break; sleep 0.25; done
  [ -n "$W" ] || { echo "✖ Dev. 창이 뜨지 않았습니다"; cat "$T/dev.log"; exit 1; }
  sleep 2.5; xdotool windowactivate "$W" 2>/dev/null || true; sleep 0.5; }
stop() { kill $DP 2>/dev/null || true; wait $DP 2>/dev/null || true; }
run
grep -qx git "$HOME/.config/jdh/plugins.txt" 2>/dev/null || { echo "✖ git 이 켜지지 않았습니다"; ls -la "$(dirname "$(readlink -f "$JB")")/../plugins" "$HOME/.config/jdh" 2>&1; cat "$T/dev.log"; exit 1; }
sleep 0.1
stop; ls "$HOME/.config/jdh/plugins/git/git.so" >/dev/null || { echo "✖ 묶음을 풀지 않았습니다"; exit 1; }
git config --global user.name Tester; git config --global user.email t@example.com
run
xdotool key ctrl+shift+g; sleep 1.5
xdotool mousemove 61 157 click 1; sleep 1.5      # 「바뀜」 의 첫 파일 (main.jb) 의 네모 = 스테이지
xdotool mousemove 170 440 click 1; sleep 0.3; xdotool type --delay 20 "from dev"; sleep 0.3
xdotool key ctrl+Return; sleep 2.5
git remote add origin "$T/r.git"; sleep 4
# Push 단추: 글꼴마다 커밋 단추의 너비가 달라 오른쪽으로 훑으며 누름
for y in 474 487 501; do for x in 105 120 135 150 165 180 200; do xdotool mousemove $x $y click 1; sleep 0.8; if git ls-remote origin | grep -q refs/heads; then break 2; fi; done; done
stop; kill $XP 2>/dev/null || true
cd "$P"; git log -1 --format=%s | grep -qx 'from dev' || { echo "✖ 커밋이 들어가지 않았습니다"; git log --oneline | head -3; git status --short; exit 1; }
git show --stat HEAD | grep -q 'main.jb' || { echo "✖ main.jb 가 커밋에 없습니다"; exit 1; }
git status --short | grep -q '^?? added.jb' || { echo "✖ 스테이지하지 않은 파일이 커밋됨"; exit 1; }
git ls-tree -r --name-only HEAD | grep -qx 'songs/deep/.gitkeep' || { echo "✖ 빈 폴더에 .gitkeep 이 없습니다"; exit 1; }
[ "$(git ls-remote origin | head -1 | cut -c1-40)" = "$(git rev-parse HEAD)" ] || { echo "✖ Push 단추로 올라가지 않았습니다"; exit 1; }
test ! -s "$HOME/.config/jdh/plugins-crash.txt"
echo "git plugin ok"
