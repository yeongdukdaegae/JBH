#!/usr/bin/env bash
# 게임을 돌리다가 마지막으로 기다리는 줄이 나오면 바로 끝냄 (jaw.terminateThis 뒤에도 창이 남아 timeout 까지 기다리던 시험용)
#   tests/rununtil.sh <프로젝트 폴더> <출력 파일> '<마지막 줄>' [최대 초 = 120]
d=$1; out=$2; last=$3; max=${4:-120}
(cd "$d" && exec jawbreaker . < /dev/null > "../$out" 2>&1) & p=$!
for _ in $(seq $((max * 10))); do
  grep -qxF "$last" "$out" 2>/dev/null && break
  kill -0 $p 2>/dev/null || break
  sleep 0.1
done
kill $p 2>/dev/null; wait $p 2>/dev/null
cat "$out"
grep -qxF "$last" "$out"
