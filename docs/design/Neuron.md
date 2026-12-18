# Neuron — 머신러닝 내장 라이브러리 설계

`Use Neuron call nn;` · **0.10.5 기능** (main) · 코어 `runtime/src/neuron.c`

## 1. 목적과 범위

- jaw 코드만으로 **예시를 보여 주면 규칙을 스스로 찾는** 모델을 만들고, 배우고, 쓰게 한다.
- 게임 안에서 쓰는 크기 (적 AI · 제스처 인식 · 간단한 분류 · 회귀) 가 목표. 큰 모델 · 이미지 학습 · GPU 는 범위 밖.
- 바깥 라이브러리 · 인터넷 · 파이썬 없이 **엔진 안의 C 하나**로. EXE · 웹 · HTML · APK 가 같은 코드로 같은 결과.
- 다른 내장 라이브러리 (특히 Store) 와 같은 모양: 이름 붙은 대상 (`"모델 이름"`) + 명령 + `as ("변수")` + 식 값.

## 2. 머신러닝 작동 원리 (라이브러리가 구현하는 것)

| 단계 | 하는 일 | neuron.c |
|---|---|---|
| 뉴런 | `출력 = 활성화(Σ wᵢ·xᵢ + b)` — 배우는 것은 `w` · `b` 뿐 | `forward` |
| 활성화 | 직선을 굽힘. 없으면 층을 쌓아도 직선 하나 | relu · tanh · sigmoid · softmax · linear |
| 층 | `[2, 8, 1]` = 입력 2 → 숨은 8 → 출력 1 (가중치 33개) | `sz[]` · `W[l]` · `B[l]` |
| 예측 | 입력을 층마다 통과 | `forward` |
| 손실 | 예측과 정답의 차이를 숫자 하나로 | `lossOf` |
| 역전파 | 가중치마다 손실을 줄이는 방향 · 크기 (기울기) 를 출력 → 입력으로 거꾸로 (연쇄 법칙) | `backward` |
| 경사 하강 | 기울기 반대쪽으로 조금 이동 (Adam) | `adam` |
| 세대 | 데이터 전체를 한 번 (미니 배치 · 세대마다 섞음) | `train` |

## 3. API

### 명령 (문장)

| 명령 | 인자 | 설명 |
|---|---|---|
| `nn.setModel(id, 층, 숨은, 출력)` | string · list/행렬 · string · string | 모델 만들기 (같은 이름이면 교체 · 데이터도 비움) |
| `nn.addData(id, 입력, 정답)` | string · any · any | 예시 하나 |
| `nn.clearData(id)` | string | 데이터 비움 (가중치 유지) |
| `nn.setLearnRate(id, r)` | string · float | 0 < r ≤ 10 · 기본 0.01 |
| `nn.setBatch(id, n)` | string · int | 기본 32 |
| `nn.setSeed(n)` | int | 난수 씨앗 (전역) · 기본 1 |
| `nn.train(id, 세대)` | string · int | 동기 실행 (끝날 때까지 다음 줄로 안 감) |
| `nn.predict(id, 입력) as ("v")` | string · any | v = list · compound (출력 전부) · float (첫 출력) |
| `nn.exportModel(id) as ("s")` | string | s = string (JSON) |
| `nn.importModel(id, s)` | string · string | JSON → 모델 |
| `nn.removeModel(id)` | string | 없으면 아무 일 없음 |

### 식 (값)

| 식 | 형식 | 설명 |
|---|---|---|
| `nn.loss(id)` | float | 마지막 세대의 평균 손실 |
| `nn.accuracy(id)` | float | 모은 데이터에서 맞힌 비율 (linear 는 0) |
| `nn.classify(id, 입력)` | int | softmax = 가장 큰 칸 번호 (1 부터) · 출력 하나 sigmoid = 0 · 1 · linear = 반올림 |
| `nn.dataCount(id)` | int | 데이터 수 |
| `nn.epochCount(id)` | int | 배운 세대 수 (불러오면 이어짐) |

### 값 받기 규칙

- 입력 · 정답: 숫자 하나 · `list` · 행렬 (줄 차례로 펼침). 개수는 입력 층 · 출력 층과 같아야 함.
- softmax 의 정답은 번호 하나 (1 부터) 도 받음 → 그 칸만 1 (one-hot).
- 번호가 1 부터인 것은 언어 규칙 (리스트 · 행렬 · 글자) 과 맞춤.

## 4. 내부 구조

### 4.1 모델 (`Net`)

```c
int nl, sz[16];                 // 층 수 (입력 포함) · 층 크기
int hid, out;                   // 활성화
double *W[l], *B[l];            // W[l] = sz[l+1] × sz[l] (줄 = 다음 층 뉴런 · 한 줄이 이어진 메모리)
double *gW, *gB;                // 배치의 기울기 합
double *mW, *vW, *mB, *vB;      // Adam 1차 · 2차 모멘트
double *a[l], *d[l];            // 층마다 출력 · 오차 (견본 하나 분량 · 다시 씀)
double lr; int batch; long long step, epochs; double loss;
double *X, *Y; int nData;       // 데이터 (줄마다 입력 · 정답 · 두 배씩 늘림)
```

- 모델은 전역 배열 `NETS` 에 이름으로 (Store 의 모음과 같은 방식 · 선형 검색 — 모델 수는 몇 개뿐).
- 실행하는 동안만 메모리에 있음. 남기는 것은 `exportModel` → Store · 파일 (사용자 몫).

### 4.2 출력 활성화 ↔ 손실 짝

셋 다 출력 층의 오차가 `예측 − 정답` 으로 같아지는 짝을 골라 `backward` 의 첫 줄이 하나로 끝남.

| 출력 | 손실 | 용도 |
|---|---|---|
| sigmoid | 이진 교차 엔트로피 (출력 수로 평균) | 예 / 아니오 · 여러 개 동시 (다중 레이블) |
| softmax | 교차 엔트로피 | 여럿 중 하나 |
| linear | 평균 제곱 오차 | 숫자 맞히기 |

- log 는 확률을 `[1e-12, 1 − 1e-12]` 로 잘라 계산 (무한대 방지).
- softmax 는 최댓값을 빼고 exp (넘침 방지).

### 4.3 숨은 층 미분 (출력값 `a` 로)

sigmoid `a(1−a)` · tanh `1−a²` · relu `a > 0 ? 1 : 0`

### 4.4 처음 가중치

- 다음 층이 relu 인 숨은 층: He 고른 분포 `±√(6 / 입력 수)`
- 나머지: Xavier 고른 분포 `±√(6 / (입력 수 + 출력 수))` · 편향 0

### 4.5 최적화 — Adam

- β1 0.9 · β2 0.999 · ε 1e-8 · 편향 보정을 걸음 크기에 합침 (`lr·√(1−β2ᵗ)/(1−β1ᵗ)`).
- 배치 기울기 합을 배치 크기로 나눠 평균.
- 세대마다 Fisher–Yates 로 순서를 섞음.
- 손실이 NaN · 무한대가 되면 바로 실행 오류 (배우는 속도를 줄이라는 안내).

### 4.6 난수 — 같은 결과 보장

- 자체 xorshift64* (`seed` · `rnd01`). C 표준 `rand()` 를 쓰지 않음 → 플랫폼마다 다르지 않음.
- 씨앗은 전역 하나. `setModel` 의 처음 가중치와 `train` 의 섞기가 같은 흐름을 씀 → 같은 씨앗 · 같은 명령 차례 · 같은 데이터면 같은 결과.
- 확인: `runtime/wasm/cmp.sh` 에서 네이티브와 wasm 출력이 같음.

### 4.7 내보내기 형식

JSON 배열 하나 (엔진의 `json_parse` 로 다시 읽음 · 숫자는 `%.17g` 로 그대로 되돌아옴):

```
["jbnn", 1, [층 크기…], "숨은 활성화", "출력 활성화", 배우는 속도, 배치, 세대,
 [[W₀…], [W₁…], …], [[B₀…], [B₁…], …]]
```

- 첫 칸 `"jbnn"` · 둘째 칸 판 번호 `1` (형식이 바뀌면 올림).
- 데이터 · Adam 모멘트는 넣지 않음 (크기 · 쓸모). 불러와 다시 배우면 Adam 은 처음부터.
- 칸 수 · 가중치 개수가 층 크기와 맞지 않으면 오류.

## 5. 엔진에 연결한 자리

Store 가 연결된 자리를 그대로 따름.

| 자리 | 바뀐 것 |
|---|---|
| `runtime/src/neuron.c` | 코어 (`nn_stmt` · `nn_query`) |
| `runtime/src/rt.h` | 두 함수 선언 |
| `runtime/src/jb.h` | Node 표시 `nn` (명령) · `nnQ` (식) |
| `check/c01_tables.c` | `NN_ID` · `NN_FUNCS` 표 · `is_builtin_lib` |
| `check/c04_call.c` | 명령 찾기 · `as` 검사 (predict → list/compound/float · exportModel → string) |
| `check/c03_expr.c` | 식 값 5개 · 인자 수 · 첫 인자 string |
| `check/c06_program.c` | 대소문자 오타 안내 (`Use neuron`) |
| `run/u06_builtins.c` · `run/u03_eval.c` | 실행 분기 |
| `src/jdh.c` | 기본 라이브러리 목록 · wasm 소스 목록 |
| `runtime/wasm/build.sh` | wasm 소스 목록 |
| `src/jbdev.c` · `src/linux/jbdev.c` | 설명서 차례 |
| `editor/native/docs/*/Neuron.jbl` | 설명서 5개 언어 (ko 에 작동 원리) |
| `editor/native/ac-*.txt` | 자동완성 5개 언어 · `@lib` 줄 |
| `tools/accheck.py` · `acsig.py` · `genguide.py` | 표 · 차례 |
| `docs/ai/head.md` → `jawbreaker-guide.md` | 라이브러리 표 · 부록 |

컴파일러 (cgen) 는 손대지 않음 — 라이브러리 명령이 든 문장은 Store 와 같이 실행기 길로 감.

## 6. 제한값

| 항목 | 값 | 까닭 |
|---|---|---|
| 층 수 | 16 | 고정 배열 · 게임용으로 충분 |
| 한 층 | 4096 | 실수 방지 |
| 가중치 + 편향 | 8M (≈ 64MB · Adam 포함 그 4배) | 메모리 |
| 데이터 | 모델마다 4M 개 | 메모리 |
| 모델 이름 | 1 ~ 64 글자 | Store 와 같은 길이 |

## 7. 오류 정책

- 검사 단계 (실행 전): 없는 명령 (사용 가능 목록 · 식 값 목록을 같이 보임) · `as` 빠짐 · 받는 변수 형식 · `as` 를 쓰면 안 되는 명령 · 식 인자 수 · 대소문자 오타.
- 실행 단계: 없는 모델 · 입력 / 정답 개수 · 정답 번호 범위 · 활성화 이름 · 데이터 없이 train · 층 크기 · 손실 발산 · 잘못된 내보내기 글자.
- 메시지는 고칠 방법 (예: `nn.setModel(...)` 꼴) 을 같이 보임.

## 8. 성능

- 순수 C · 배치마다 할당 없음 (`a` · `d` · `g*` 를 다시 씀) · 섞기 배열만 `train` 마다 하나.
- `train` 은 동기 — 게임 루프에서는 `loop{ nn.train("m", 5); dis.waitF(1); }` 처럼 나눠 부르도록 설명서에 안내.
- 예제 (`[2, 12, 12, 1]` · 점 120개 · 프레임마다 4 세대 + 3 프레임마다 20×20 칸 예측) 가 화면을 멈추지 않고 돎 (프레임 속도는 재지 않음).

## 9. 시험

| 시험 | 내용 |
|---|---|
| `tests/fixtures/neuron-main.jb` | XOR (sigmoid) · 세 구간 (softmax · 번호 정답) · `y = 2x + 1` (linear) · 내보내기 → 지움 → 불러오기 |
| `tests/ci/engine/40-oop-debug-store-timer.ps1` | 위 시험을 `jdh run` 으로 · 줄 6개 확인 |
| `runtime/wasm/cmp.sh` | 같은 시험을 네이티브 · wasm 으로 돌려 줄이 같은지 |
| `examples/neuron` | 눈으로 확인 (안쪽 원 · 바깥 고리 경계 · 누르면 점 추가) |

## 10. 하지 않은 것 · 다음 후보

- **JawBreaker Lite (웹 에디터)**: 따로 업데이트하는 JS 실행기라 아직 없음 → Lite 에서 `Use Neuron` 은 오류. 넣으려면 `lite/src/jb.html` 에 같은 계산을 JS 로 (같은 xorshift · 같은 결과).
- 패치 노트 (`editor/native/patchnotes-*.txt`) · 로고 (`brand/libs/Neuron.svg`).
- 다음 후보 (필요해지면):
  - 입력 정규화 자동 (`nn.setNormalize`) — 지금은 사용자가 -1 ~ 1 로 맞춤
  - 검증 데이터 나누기 · 조기 멈춤 (과적합 확인)
  - 드롭아웃 · L2 규제
  - 비동기 학습 (스레드) — 지금은 프레임마다 나눠 부르기로 충분
  - 강화 학습 도우미 (보상으로 배우기 · 적 AI)
