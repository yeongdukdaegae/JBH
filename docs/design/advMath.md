# advMath — 렌더리스 복소좌표계 (0.11.1)

`Use advMath call avM;` · 코드 `runtime/src/advmath.c` · 검사 `check/c01_tables.c` (ADV_FUNCS) · `check/c03_expr.c` (값) · 실행 `run/u06_builtins.c` · `run/u03_eval.c`.

## 렌더리스

- 화면 · 창 · GPU 를 쓰지 않는 계산 전용 공간. 그리기와 계산을 나눠, 같은 입력이면 서버 · `--no-box` · 웹 (wasm) · APK 에서 같은 표를 만듦.
- 결과는 메모리의 표 (점 목록 · 격자) 에만 있음 — 읽기 (`point` · `gridAt` · `gridCount`) 나 CSV (`exportGrid`, 17 자리) 로 꺼내고, 그림은 원하는 곳 (DisPlayer · Canvas · 바깥 도구) 에서 따로.
- 프로그램에 하나 (`avM.setCompCoord();` 가 만들고 다시 부르면 비움). 여러 평면이 필요해지면 이름을 받는 꼴을 더함.

## 무엇이 있나

| 부분 | 명령 · 값 |
|---|---|
| 점 | `setPoint` · `removePoint` · `clearPoints` · `point` · `pointCount` · `dist` · `angle` |
| 사상 (모든 점) | `mapPoints` (add · mul · pow · inv · conj · exp · log · sqrt) · `rotatePoints` (90 의 배수 정확) · `mobiusPoints` (ad − bc ≠ 0) |
| 격자 | `setGrid` (끝점 포함 · 4000000 칸까지 · y = 0 이 허수 시작) · `fillGrid` (z · poly · pow · exp · log · sqrt · inv · mobius · mandelbrot · julia · newton) · `gridAt` · `gridCount` · `gridZ` · `gridWidth` · `gridHeight` · `exportGrid` |
| 함수 | `roots` (실수 계수 = 동반 행렬의 `cx_eig` · 복소 계수 = 뒤랑-케르너 500 번) · `conj` · `arg` · `exp` · `log` · `sqrt` · `polar` |

- 0 · 무한대: 점 사상에서 1/0 · log 0 · 뫼비우스 분모 0 은 실행 오류. 격자에서는 그 칸만 inf (전체 계산을 멈추지 않음).
- 같은 결과: 정수 거듭제곱은 곱셈 · 90° 회전은 정확한 값. exp · log · sin 은 각 플랫폼 libm 이라 마지막 자리가 다를 수 있음 (wasm 비교는 같았음 · CI 문자열 비교에서는 그 줄을 뺌).

## 시험

`tests/fixtures/advmath-main.jb` (비대칭 고윳값 포함) — Linux CI (CSV 줄 수 · 컴파일한 EXE 와 같음) · Windows CI · wasm 비교.

## 다음 후보

- 이름 붙인 여러 평면 · 점 무리 (리스트로 한 번에 넣기) · 사용자 식 사상 (dynFunc 가 comp 를 받게 되면).
- 격자를 그림 (PNG) 으로 바로 쓰기 · 정해진 팔레트.
