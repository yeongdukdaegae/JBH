# advMath — 렌더리스 복소좌표계 (0.11.1)

`Use advMath call avM;` · 코드 `runtime/src/advmath.c` · 검사 `check/c01_tables.c` (ADV_FUNCS) · `check/c03_expr.c` (값) · 실행 `run/u06_builtins.c` · `run/u03_eval.c`.

## 렌더리스

- 화면 · 창 · GPU 를 쓰지 않는 계산 전용 공간. 그리기와 계산을 나눠, 같은 입력이면 서버 · `--no-box` · 웹 (wasm) · APK 에서 같은 표를 만듦.
- 결과는 메모리의 표 (점 목록 · 격자) 에만 있음 — 읽기 (`point` · `gridAt` · `gridCount`) 나 CSV (`exportGrid`, 17 자리) 로 꺼내고, 그림은 원하는 곳 (DisPlayer · Canvas · 바깥 도구) 에서 따로.
- 평면은 아이디로 부름: `avM.setCompCoord("p");` 가 만들고 (같은 아이디면 비움) `removeCompCoord` 가 지움 · 평면 명령 · 값은 모두 첫 값이 아이디 · 평면끼리 점 · 격자를 나누지 않음 · 1000 개까지.

## 무엇이 있나

| 부분 | 명령 · 값 |
|---|---|
| 평면 | `setCompCoord` · `removeCompCoord` |
| 점 | `hasPoint` · `setPoint` · `removePoint` · `clearPoints` · `point` · `pointCount` · `dist` · `angle` |
| 사상 (모든 점) | `mapPoints` (add · mul · pow · inv · conj · exp · log · sqrt) · `rotatePoints` (90 의 배수 정확) · `mobiusPoints` (ad − bc ≠ 0) |
| 격자 | `setGrid` (끝점 포함 · 4000000 칸까지 · y = 0 이 허수 시작) · `fillGrid` (z · poly · pow · exp · log · sqrt · inv · mobius · mandelbrot · julia · newton) · `gridAt` · `gridCount` · `gridZ` · `gridWidth` · `gridHeight` · `exportGrid` |
| 함수 | `roots` (실수 계수 = 동반 행렬의 `cx_eig` · 복소 계수 = 뒤랑-케르너 500 번) · `conj` · `arg` · `exp` · `log` · `sqrt` · `polar` |

- 0 · 무한대: 점 사상에서 1/0 · log 0 · 뫼비우스 분모 0 은 실행 오류. 격자에서는 그 칸만 inf (전체 계산을 멈추지 않음).
- 같은 결과: 정수 거듭제곱은 곱셈 · 90° 회전은 정확한 값. exp · log · sin 은 각 플랫폼 libm 이라 마지막 자리가 다를 수 있음 (wasm 비교는 같았음 · CI 문자열 비교에서는 그 줄을 뺌).

## 시험

`tests/fixtures/advmath-main.jb` (비대칭 고윳값 포함) — Linux CI (CSV 줄 수 · 컴파일한 EXE 와 같음) · Windows CI · wasm 비교.

## 다음 후보

- 평면 사이 복사 · 점 무리 (리스트로 한 번에 넣기) · 사용자 식 사상 (dynFunc 가 comp 를 받게 되면).
- 격자를 그림 (PNG) 으로 바로 쓰기 · 정해진 팔레트.

## 렌더리스의 효과 (잰 값 · 이 컨테이너 · 만델브로 300 × 200 · 200 번)

| 방법 | 시간 | 안쪽 칸 |
|---|---|---|
| advMath `fillGrid` (C) + 스크립트로 60000 칸 읽기 | 0.036 초 | 12626 |
| 스크립트 comp 반복 (실행기) | 0.80 초 | 12626 |
| 스크립트 float 반복 (실행기) | 0.99 초 | 12626 |
| 스크립트 float 반복 (컴파일) | 0.12 초 | 12626 |

- 빠른 까닭은 "그리지 않아서" 가 아니라 반복을 C 안에서 한 번에 돌아서. 렌더리스의 효과는 (1) 화면이 없는 곳 (이 컨테이너 · 서버 · CI) 에서도 돎 — 같은 컨테이너에서 DisPlayer 예제는 화면이 없어 시작하지 못함, (2) 플랫폼마다 같은 표, (3) 한 번 계산하고 여러 번 · 다른 크기로 그릴 수 있음.
- 렌더리스가 그리기를 빠르게 하지는 않음 — 나중에 칸마다 그리면 그 비용은 그대로.
- 재다가 찾은 것: comp 자리의 정수 나눗셈이 정수로 계산되던 것 (`var comp call c = 7 / 2` 가 3) → float 자리처럼 3.5 로 고침.
