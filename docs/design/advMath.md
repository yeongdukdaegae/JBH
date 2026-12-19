# advMath — 렌더리스 복소좌표계 (0.11.1)

`Use advMath call avM;` · 코드 `runtime/src/advmath.c` · 검사 `check/c01_tables.c` (ADV_FUNCS) · `check/c03_expr.c` (값) · 실행 `run/u06_builtins.c` · `run/u03_eval.c`.

## 렌더리스

- 화면 · 창 · GPU 를 쓰지 않는 계산 전용 공간. 그리기와 계산을 나눠, 같은 입력이면 서버 · `--no-box` · 웹 (wasm) · APK 에서 같은 표를 만듦.
- 결과는 메모리의 표 (점 목록 · 격자) 에만 있음 — 읽기 (`point` · `fieldAt` · `fieldCount`) 나 CSV (`exportField`, 17 자리) 로 꺼내고, 그림은 원하는 곳 (DisPlayer · Canvas · 바깥 도구) 에서 따로.
- 평면은 아이디로 부름: `avM.setCompCoord("p");` 가 만들고 (같은 아이디면 비움) `removeCompCoord` 가 지움 · 평면 명령 · 값은 모두 첫 값이 아이디 · 평면끼리 점 · 격자를 나누지 않음 · 1000 개까지.

## 무엇이 있나

| 부분 | 명령 · 값 |
|---|---|
| 평면 | `setCompCoord` · `removeCompCoord` |
| 점 | `hasPoint` · `setPoint` · `removePoint` · `clearPoints` · `point` · `pointCount` · `dist` · `angle` |
| 사상 (모든 점) | `mapPoints` (add · mul · pow · inv · conj · exp · log · sqrt) · `rotatePoints` (90 의 배수 정확) · `mobiusPoints` (ad − bc ≠ 0) |
| 창 | `setGrid` (눈금 간격 · 100 px = 1 간격 · 5 간격마다 굵은 선) · `showCompCoord` · `hideCompCoord` |
| 계산 격자 (field) | `setField` (끝점 포함 · 4000000 칸까지 · y = 0 이 허수 시작) · `fillField` (z · poly · pow · exp · log · sqrt · inv · mobius · mandelbrot · julia · newton) · `fieldAt` · `fieldCount` · `fieldZ` · `fieldWidth` · `fieldHeight` · `exportField` |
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
| advMath `fillField` (C) + 스크립트로 60000 칸 읽기 | 0.036 초 | 12626 |
| 스크립트 comp 반복 (실행기) | 0.80 초 | 12626 |
| 스크립트 float 반복 (실행기) | 0.99 초 | 12626 |
| 스크립트 float 반복 (컴파일) | 0.12 초 | 12626 |

- 빠른 까닭은 "그리지 않아서" 가 아니라 반복을 C 안에서 한 번에 돌아서. 렌더리스의 효과는 (1) 화면이 없는 곳 (이 컨테이너 · 서버 · CI) 에서도 돎 — 같은 컨테이너에서 DisPlayer 예제는 화면이 없어 시작하지 못함, (2) 플랫폼마다 같은 표, (3) 한 번 계산하고 여러 번 · 다른 크기로 그릴 수 있음.
- 렌더리스가 그리기를 빠르게 하지는 않음 — 나중에 칸마다 그리면 그 비용은 그대로.
- 재다가 찾은 것: comp 자리의 정수 나눗셈이 정수로 계산되던 것 (`var comp call c = 7 / 2` 가 3) → float 자리처럼 3.5 로 고침.

## 창 (avM.showCompCoord · 0.11.1)

- DisPlayer 를 거치지 않고 SDL 렌더러로 바로 그림 (오브젝트 · 장면 · 물리 없음). 창은 주 스레드 (`run/u07_start.c` 의 화면 차례 · GIL 안) 에서만 만들고 그림 — 스크립트는 바라는 상태만 적음. 이벤트는 `rd_poll` 이 `avm_event` 로 넘김 (DisPlayer 창이 없으면 `avm_frame` 이 직접).
- 평면의 `seq` 가 바뀔 때만 다시 그림 (점 · 사상 · 눈금 등 모든 명령이 `seq++`). 눈금선은 창 크기가 바뀔 때만 텍스처 한 장에.
- 창이 열려 있으면 run 이 끝나도 닫을 때까지 프로그램이 기다림. 실제 화면이 없어 SDL 이 offscreen · dummy 로 넘어가면 (SDL_VIDEODRIVER 로 일부러 고른 게 아니면) 창을 만들지 않고 한 번 알림 — 기다리지 않음.
- 웹: 다른 창을 열 수 없어 한 번 알리고 계산만.

### 잰 값 (SDL offscreen · 소프트웨어 렌더러 · 800 × 600 · 점 2000 개)

| | 바뀔 때 한 번 그리기 | 가만히 있을 때 |
|---|---|---|
| advMath 창 (눈금 텍스처) | 1.20 ms | 0 번 그림 (프레임당 0.01 ms) |
| advMath 창 (눈금을 매번 그림 · JB_AVM_NOCACHE) | 1.13 ms | 0 번 |
| DisPlayer 오브젝트 2000 개 | — | 매 프레임 그리기 0.6 + 내보내기 0.8 ~ 1.0 ms (초당 약 90 ms) |

- 눈금 텍스처는 소프트웨어 렌더러에서는 이득이 없었음 (선 20 개 남짓은 원래 쌈). GPU 에서는 재지 못함.
- 이득은 "가만히 있으면 그리지 않음" 과 "오브젝트를 거치지 않음" 에서 옴. 매 프레임 바뀌는 그림이면 그리는 비용은 남음 (없어지지 않음).
