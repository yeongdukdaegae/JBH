#!/bin/sh
# jdh lock · verify 와 <이름>_data 의 코드 무시 시험 (리눅스) — 쓰는 법: tests/lock.sh <빈 폴더>   (jdh 가 PATH 에 · Use python 묶음이 있어야 함)
set -e
mkdir -p "$1"; cd "$1"; rm -rf Lk lk-game lk-game_data; export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
no() { echo "✖ $1"; exit 1; }
jdh new project Lk > /dev/null
mkdir -p Lk/lib/site/foo Lk/lib/site/foo-1.2.dist-info
echo 'V = 7' > Lk/lib/site/foo/__init__.py
printf 'Metadata-Version: 2.1\nName: foo\nVersion: 1.2\nLicense-Expression: GPL-3.0-only\n\n' > Lk/lib/site/foo-1.2.dist-info/METADATA
printf 'import foo\ndef f() -> int:\n    return foo.V\n' > Lk/lib/a.py
printf 'Use jawbreaker call jaw;\nUse python "lib/a.py" call a;\nvar compound call d;\nrun{\n    print("v " + a.f());\n    jaw.loadJson("n.json", "d");\n    print(d);\n    jaw.terminateThis();\n}\n' > Lk/main.jb
echo '["one"]' > Lk/n.json
jdh verify Lk > /dev/null 2>&1 && no "잠그지 않았는데 verify 가 통과"
jdh lock Lk > lock.txt; grep -q 'foo.*GPL' lock.txt || no "GPL 알림"
grep -q '^python 3\.13\.' Lk/jdh.lock || no "파이썬 판"
jdh verify Lk > /dev/null || no "그대로인데 verify 실패"
sed -i 's/$/\r/' Lk/main.jb; jdh verify Lk > /dev/null || no "줄 끝만 바뀌었는데 verify 실패"; sed -i 's/\r$//' Lk/main.jb
jdh run Lk < /dev/null > run.txt 2>&1 || true; grep -q '^v 7' run.txt || { cat run.txt; no "잠긴 프로젝트 실행"; }
echo '{}' > Lk/save.json; jdh verify Lk > /dev/null || no "새 데이터 파일은 막지 않음"
echo 'V = 8' > Lk/lib/site/foo/__init__.py
if jdh run Lk < /dev/null > run.txt 2>&1; then no "바뀐 꾸러미로 실행됨"; fi; grep -q '바뀜: lib/site/foo/__init__.py' run.txt || { cat run.txt; no "바뀜 알림"; }
echo 'V = 7' > Lk/lib/site/foo/__init__.py; echo 'x = 1' > Lk/lib/json.py
if jdh build exe Lk -o lk-game > run.txt 2>&1; then no "검수하지 않은 .py 로 빌드됨"; fi; grep -q '검수하지 않은 코드 파일: lib/json.py' run.txt || no "새 코드 알림"; rm Lk/lib/json.py
sed -i 's/^jdh .*/jdh 0.0.1/' Lk/jdh.lock; if jdh run Lk < /dev/null > run.txt 2>&1; then no "다른 JDH 판으로 실행됨"; fi; grep -q 'JDH 판이 다릅니다' run.txt || no "판 알림"
jdh lock Lk > /dev/null; jdh build exe Lk -o lk-game > /dev/null
# EXE 옆 _data: 데이터는 덮음 · 코드는 무시 · 풀어 둔 파이썬을 고치면 되돌아감
mkdir -p lk-game_data/lib; echo '["two"]' > lk-game_data/n.json; printf 'Use jawbreaker call jaw;\nrun{ print("바뀐 코드"); jaw.terminateThis(); }\n' > lk-game_data/main.jb; printf 'def f() -> int:\n    return 99\n' > lk-game_data/lib/a.py
./lk-game --no-box > run.txt 2>&1 < /dev/null || true; grep -q '^v 7' run.txt && ! grep -q '바뀐 코드' run.txt || { cat run.txt; no "_data 의 코드가 돎"; }
grep -q 'two' run.txt || { cat run.txt; no "_data 의 데이터를 읽지 않음"; }
echo 'V = 9' > lk-game_data/site/foo/__init__.py; ./lk-game --no-box 2>&1 < /dev/null | grep -q '^v 7' || no "고친 꾸러미가 돎"
# 글자로 만든 코드
printf 'Use jawbreaker call jaw;\nUse python call py;\nrun{\n    py.exec("x = 1");\n    jaw.terminateThis();\n}\n' > Lk/main.jb; jdh lock Lk > /dev/null
if jdh run Lk < /dev/null > run.txt 2>&1; then no "잠긴 프로젝트에서 py.exec"; fi; grep -q "잠긴 프로젝트 (jdh.lock) 에서는 'exec'" run.txt || { cat run.txt; no "exec 알림"; }
rm Lk/jdh.lock; jdh run Lk < /dev/null > run.txt 2>&1 || true; ! grep -q '✖' run.txt || { cat run.txt; no "풀었는데 오류"; }
echo "lock ok"
