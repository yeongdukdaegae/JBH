#!/bin/bash
# cores.sh <실행기> <examples 폴더> : 같은 장면을 코어 1 개와 4 개로 녹화 → 파일이 완전히 같아야 함
#   (여러 코어로 나눈 계산 · 그리기가 차례대로 돈 것과 같은 결과인지 · 기체 · 물 · 물체 천 개)
J=$1; E=$2; T=$(mktemp -d); bad=0
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
for n in steamfunk dambreak paw; do
  for c in 1 4; do
    (cd "$E/$n" && JDH_RUN_DATA=$T/d$c JDH_FLU_THREADS=$c timeout 90 "$J" --size 640x360 --mute --record "$T/$n$c.avi" --rec-fps 10 --rec-max 1200 . > "$T/$n$c.log" 2>&1) &
  done
  wait
  if [ -s "$T/${n}1.avi" ] && cmp -s "$T/${n}1.avi" "$T/${n}4.avi"; then echo "OK $n $(stat -c %s "$T/${n}1.avi")"; else echo "FAIL $n"; tail -n 3 "$T/${n}1.log" "$T/${n}4.log"; bad=1; fi
done
rm -rf "${T:?}"
exit $bad
