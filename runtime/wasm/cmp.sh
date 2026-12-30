#!/bin/bash
# wasm 판과 네이티브 실행기 (EXE 와 같은 C · 리눅스 빌드) 가 같은 줄을 내는지 — 콘솔 시험 (tests/fixtures)
#   bash runtime/wasm/cmp.sh <네이티브 실행기> [작업 폴더]
#   네이티브 실행기 = runtime 에서 make 한 jawbreaker
set -u
NAT=${1:?네이티브 실행기 (runtime/jawbreaker)}; W=${2:-$(mktemp -d)}
R=$(cd "$(dirname "$0")/../.." && pwd); F=$R/tests/fixtures
mk() { local d=$W/$1; mkdir -p "$d/lib"; printf 'jbs 1\nname = %s\nmain = main.jb\n' "$1" > "$d/project.jbs"; cp "$F/$2" "$d/main.jb"; }
mk data data-main.jb
mk datafile datafile-main.jb
mk sem sem-main.jb; cp "$F/sem-u.jbl" "$W/sem/lib/u.jbl"
mk strjson strjson-main.jb
mk debug debug-main.jb; for n in debug-bad.jb debug-idx.jb debug-loop.jb; do cp "$F/$n" "$W/debug/$n"; done
mk store store-main.jb
mk neuron neuron-main.jb
mk neuroncsv neuron-csv.jb; cp "$F/neuron-data.csv" "$F/neuron-query.csv" "$W/neuroncsv/"
mk neuroncv neuron-cv.jb; cp "$F/neuron-data.csv" "$F/neuron-query.csv" "$W/neuroncv/"
mk neuronreg neuron-reg.jb
mk matrix matrix-main.jb
mk comp complex-main.jb
mk eigen matrix-eigen.jb
mk advmath advmath-main.jb
mk quatro quatro-main.jb
mk jwst jwst-main.jb; cp "$F/jwst-user.jwst" "$F/jwst-var.jwst" "$W/jwst/"
mk jwsock jwst-sock.jb; cp "$F/jwst-sock.jwst" "$W/jwsock/"
mk jwopen jwst-open.jb; cp "$F/jwst-open.jwst" "$W/jwopen/"
mk nplus nup-main.jb; cp "$F/nup-main.csv" "$W/nplus/"
mk npword nup-words.jb
mk nprole nup-role.jb
mk npp npp-main.jb
mk nppw npp-words.jb
mk link link-main.jb
mk runerr runerr-main.jb
mk utc utc-main.jb
mk termthis termthis-main.jb
fail=0
for p in data datafile sem strjson debug store neuron neuroncsv neuroncv neuronreg matrix comp eigen advmath quatro jwst jwsock jwopen nplus npword nprole npp nppw link runerr utc termthis; do
  rm -rf "$W/$p/data" "$W/$p/_data"
  SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy JDH_LINK_LOG=1 timeout 60 "$NAT" --no-box "$W/$p" < /dev/null > "$W/$p.nat" 2>&1; echo "exit $?" >> "$W/$p.nat"
  rm -rf "$W/$p/data" "$W/$p/_data"
  timeout 60 node "$R/runtime/wasm/run.mjs" "$W/$p" > "$W/$p.wasm" 2>&1; echo "exit $?" >> "$W/$p.wasm"
  # debug: 네이티브는 deBug 파일들의 스레드가 시작하는 차례에 따라 ⚠ 줄 순서가 바뀜 → 줄 순서 없이 비교
  if [ $p = debug ]; then sort -o "$W/$p.nat" "$W/$p.nat"; sort -o "$W/$p.wasm" "$W/$p.wasm"; fi
  if diff -q "$W/$p.nat" "$W/$p.wasm" > /dev/null; then echo "SAME $p ($(wc -l < "$W/$p.nat") 줄)"; else echo "DIFF $p"; diff "$W/$p.nat" "$W/$p.wasm" | head -12; fail=1; fi
done
exit $fail
