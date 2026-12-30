# Neuron — 머신러닝 내장 라이브러리 설계

`Use Neuron call nn;` · **0.11.1 기능** (main) · 코어 `runtime/src/neuron.c`

## 1. 목적과 범위

- **목표: 연구에 쓸 수 있는 데이터 추정.** 표 데이터 (CSV) 를 읽어 회귀 · 분류 모델을 배우고, 검증 데이터로 성능을 재서 보고하고, 새 데이터를 예측해 파일로 내보내는 데까지를 jaw 코드만으로.
  - 재현성: 같은 씨앗 · 같은 데이터면 EXE · 웹 · HTML · APK 어디서나 같은 수.
  - 정직한 평가: 검증 줄은 배우기에도 정규화 통계에도 쓰지 않음. 지표는 원래 단위.
  - 계산은 모두 double (64비트).
- 게임 안의 작은 용도 (적 AI · 제스처 · 간단한 분류) 도 같은 API 로 (프레임마다 나눠 배우기).
- 바깥 라이브러리 · 인터넷 · 파이썬 없이 **엔진 안의 C 하나**로.
- 범위 밖: 이미지 · 소리 · 글 같은 큰 모델 (CNN · RNN · 트랜스포머) · GPU · 수백만 가중치 이상.
- 다른 내장 라이브러리 (특히 Store) 와 같은 모양: 이름 붙은 대상 (`"모델 이름"`) + 명령 + `as ("변수")` + 식 값.

## 2. 머신러닝 작동 원리 (라이브러리가 구현하는 것)

| 단계 | 하는 일 | neuron.c |
|---|---|---|
| 뉴런 | `출력 = 활성화(Σ wᵢ·xᵢ + b)` — 배우는 것은 `w` · `b` 뿐 | `forwardN` |
| 활성화 | 직선을 굽힘. 없으면 층을 쌓아도 직선 하나 | relu · tanh · sigmoid · softmax · linear |
| 층 | `[2, 8, 1]` = 입력 2 → 숨은 8 → 출력 1 (가중치 33개) | `sz[]` · `W[l]` · `B[l]` |
| 정규화 | 입력 (과 회귀 정답) 을 평균 0 · 표준편차 1 로 | `prepare` |
| 예측 | 입력을 층마다 통과 | `forwardN` · `forwardRaw` |
| 손실 | 예측과 정답의 차이를 숫자 하나로 | `lossOf` |
| 역전파 | 가중치마다 손실을 줄이는 방향 · 크기 (기울기) 를 출력 → 입력으로 거꾸로 (연쇄 법칙) | `backward` |
| 경사 하강 | 기울기 반대쪽으로 조금 이동 (Adam · L2) | `adam` |
| 세대 | 배우는 줄 전체를 한 번 (미니 배치 · 세대마다 섞음) | `train` |
| 검증 | 배우지 않은 줄로 손실 · 지표를 잼 · 조기 멈춤 | `evalLoss` · `metric` |

## 3. API

### 3.1 모델 · 데이터 · 배우기

| 명령 | 인자 | 설명 |
|---|---|---|
| `nn.setModel(id, 층, 숨은, 출력)` | string · list/행렬 · string · string | 모델 만들기 (같은 이름이면 교체 · 데이터도 비움) |
| `nn.addData(id, 입력, 정답)` | string · any · any | 예시 하나 |
| `nn.loadCsv(id, 경로, 입력 열, 정답 열)` | string · string · any · any | CSV 를 데이터로 |
| `nn.clearData(id)` | string | 데이터 비움 (가중치 · 정규화 통계 유지) |
| `nn.setNormalize(id, bit)` | string · bit | 정규화 (기본 켬 · 배우기 전에만 바꿈) |
| `nn.setValidation(id, 비율)` | string · float | 0 ~ 0.9 · 씨앗으로 섞어 나눔 |
| `nn.setLearnRate(id, r)` | string · float | 0 < r ≤ 10 · 기본 0.01 |
| `nn.setBatch(id, n)` | string · int | 기본 32 |
| `nn.setL2(id, λ)` | string · float | 0 ~ 1 · 기본 0 (가중치에만 · 편향은 아님) |
| `nn.setEarlyStop(id, 세대)` | string · int | 0 = 끔 · 검증 필요 |
| `nn.setSeed(n)` | int | 난수 씨앗 (전역) · 기본 1 |
| `nn.train(id, 세대)` | string · int | 동기 실행 (끝날 때까지 다음 줄로 안 감) |
| `nn.removeModel(id)` | string | 없으면 아무 일 없음 |
| `nn.setEnsemble(id, K)` | string · int | 부트스트랩 앙상블 구성원 2 ~ 50 (0 · 1 = 끔) · 배운 것을 지움 |
| `nn.setInterval(id, 수준)` | string · float | 예측 구간 수준 0.5 ~ 0.999 · 기본 0.95 |

### 3.2 쓰기 · 보고 · 저장

| 명령 | 인자 | 설명 |
|---|---|---|
| `nn.predict(id, 입력) as ("v")` | string · any | v = list · compound (출력 전부) · float (첫 출력) · 원래 단위 |
| `nn.predictCsv(id, 경로, 입력 열, 쓸 경로)` | string · string · any · string | 줄마다 예측 → 원래 칸 + `pred` (여럿이면 `pred1` …) · linear 앙상블이면 `pred_lo` · `pred_hi` 도 |
| `nn.predictInterval(id, 입력) as ("v")` | string · any | linear 앙상블 → v = list `[평균, 아래, 위]` · compound (출력마다) |
| `nn.crossValidate(id, k, 세대) as ("cv")` | string · int · int | k 겹 교차 검증 → compound (4.10) · 원래 모델은 그대로 |
| `nn.history(id) as ("h")` | string | `[[세대, 손실, 검증 손실 (없으면 -1)], …]` → compound |
| `nn.exportModel(id) as ("s")` | string | s = string (JSON · 정규화 통계 포함) |
| `nn.importModel(id, s)` | string · string | JSON → 모델 (판 1 · 2 · 3) |

### 3.3 식 (값)

| 식 | 형식 | 설명 |
|---|---|---|
| `nn.metric(id, 지표, 데이터)` | float | 지표 `loss` · `mse` · `rmse` · `mae` · `r2` · `accuracy` · `coverage` · `width` (구간 · linear 앙상블) / 데이터 `train` · `val` · `all` |
| `nn.loss(id)` · `nn.valLoss(id)` | float | 마지막 세대의 배우기 · 검증 손실 (검증 없으면 -1) |
| `nn.accuracy(id)` | float | `metric(id, "accuracy", "all")` (linear 는 0) |
| `nn.classify(id, 입력)` | int | softmax = 가장 큰 칸 번호 (1 부터) · 출력 하나 sigmoid = 0 · 1 · linear = 반올림 |
| `nn.dataCount(id)` · `nn.epochCount(id)` | int | 데이터 수 · 배운 세대 수 (불러오면 이어짐) |
| `nn.isStopped(id)` | bit | 조기 멈춤으로 멈췄으면 1 |

### 3.4 값 받기 규칙

- 입력 · 정답: 숫자 하나 · `list` · 행렬 (줄 차례로 펼침). 개수는 입력 층 · 출력 층과 같아야 함.
- softmax 의 정답은 번호 하나 (1 부터) 도 받음 → 그 칸만 1 (one-hot). CSV 도 번호 열 하나로 됨.
- CSV 열 지정: `"temp,pressure"` (쉼표로 이은 머리줄 이름 · 이름이 없으면 번호로 읽음) · `"1,2"` · `[1, 2]` · `3`. 번호는 1 부터.
  - `["temp", "pressure"]` 는 언어에서 행렬 글자로 읽혀 검사 오류가 나므로 쉼표 글자 꼴을 둠.
- 번호가 1 부터인 것은 언어 규칙 (리스트 · 행렬 · 글자) 과 맞춤.

### 3.5 회귀 · 추론 · 나누기 · 중요도 (0.11.1)

| 명령 · 식 | 뜻 |
|---|---|
| `nn.setRegression(id, 입력 수, 차수)` | 최소 제곱 회귀 모델 (차수 1 ~ 5 · 출력 하나) · `nn.train(id, 1)` 로 맞춤 |
| `nn.setInteraction(id, 1)` · `nn.setRobust(id, 1)` | 교호작용 항 · HC3 표준오차 |
| `nn.summary(id) as ("s")` | compound: `n` `nTerms` `df` `r2` `adjR2` `sigma` `F` `pF` `aic` `bic` `robust` `level` `terms` `coef` `se` `t` `p` `lo` `hi` |
| `nn.coef(id, "항", "coef·se·t·p·lo·hi")` | 식 (float) |
| `nn.optimum(id, "입력") as ("o")` | list `[x*, 아래, 위, 표준오차, 1 최대 · -1 최소]` |
| `nn.meanInterval(id, 입력) as ("ci")` | 평균의 신뢰구간 (회귀 · 앙상블) |
| `nn.setSplit(id, "auto·random·group·time")` | 검증 · 교차 검증의 나누기 |
| `nn.setGroup(id, 묶음)` · `nn.setGroupColumn(id, 열)` | 뒤따르는 `addData` 의 묶음 · `loadCsv` 가 읽을 묶음 열 |
| `nn.importance(id, "train·val·all", 반복) as ("imp")` | compound: `base` `names` `increase` `sd` |

회귀에 `setLearnRate` · `setBatch` · `setL2` · `setEarlyStop` · `setEnsemble` · `setNormalize` 는 오류 (쓰지 않는 설정을 조용히 무시하지 않음).

## 4. 내부 구조

### 4.1 모델 (`Net`)

```c
int nl, sz[16];                       // 층 수 (입력 포함) · 층 크기
int hid, out;                         // 활성화
double *W[l], *B[l];                  // W[l] = sz[l+1] × sz[l] (줄 = 다음 층 뉴런 · 한 줄이 이어진 메모리)
double *gW, *gB;                      // 배치의 기울기 합
double *mW, *vW, *mB, *vB;            // Adam 1차 · 2차 모멘트
double *bW, *bB; int hasBest;         // 조기 멈춤: 검증 손실이 가장 낮던 가중치
double *a[l], *d[l];                  // 층마다 출력 · 오차 (견본 하나 분량 · 다시 씀)
double lr, l2; int batch; long long step, epochs; double loss, valLoss;
double *X, *Y, *Xn, *Yn; int nData;   // 원래 단위 · 정규화한 사본 (줄마다 · 두 배씩 늘림)
int norm, statsOk; double *xm, *xs, *ym, *ys;   // 정규화 통계
double valFrac; int *perm, nTrain, nVal, dirty; // perm 앞 nTrain = 배우는 줄 · 뒤 nVal = 검증 줄
int patience, wait, stopped; double best;       // 조기 멈춤
double *hT, *hV; int nH;              // 학습 기록
```

- 모델은 전역 배열 `NETS` 에 이름으로 (Store 의 모음과 같은 방식 · 선형 검색 — 모델 수는 몇 개뿐).
- 실행하는 동안만 메모리에 있음. 남기는 것은 `exportModel` → Store · 파일.

### 4.2 데이터 흐름 — `prepare`

데이터는 원래 단위로 `X` · `Y` 에 모으고, 배우기 · 지표 전에 `dirty` 일 때만 다시 준비한다.

1. **검증 분리**: `perm` = 0 … n−1. 검증 비율이 있으면 씨앗 난수로 섞고 뒤 `round(n·비율)` 줄 (1 ~ n−1) 을 검증으로. 비율이 0 이면 섞지 않음 (난수 흐름이 그대로 → 검증을 안 쓰는 코드의 결과가 바뀌지 않음).
2. **정규화 통계** (켬 · 아직 없을 때만): **배우는 줄로만** 입력마다 평균 · 표준편차 (모집단 · 0 이면 1). linear 출력이면 정답도. 한 번 정하면 고정 → 데이터를 더하거나 검증 비율을 바꿔도 그대로 (경고). 내보내기에 들어감.
3. `Xn = (X − xm) / xs` · `Yn` (linear 만 정규화).
4. 조기 멈춤 기록 (best · wait · stopped) 을 처음으로.

`addData` · `loadCsv` · `clearData` · `setValidation` · `setNormalize` 가 `dirty` 를 켬.

### 4.3 출력 활성화 ↔ 손실 짝

셋 다 출력 층의 오차가 `예측 − 정답` 으로 같아지는 짝을 골라 `backward` 의 첫 줄이 하나로 끝남.

| 출력 | 손실 | 용도 |
|---|---|---|
| sigmoid | 이진 교차 엔트로피 (출력 수로 평균) | 예 / 아니오 · 여러 개 동시 (다중 레이블) |
| softmax | 교차 엔트로피 | 여럿 중 하나 |
| linear | 평균 제곱 오차 (정규화한 단위) | 숫자 맞히기 |

- log 는 확률을 `[1e-12, 1 − 1e-12]` 로 잘라 계산 (무한대 방지) · softmax 는 최댓값을 빼고 exp (넘침 방지).
- `loss` · `valLoss` 는 배우는 단위 (정규화) · `metric` 의 `mse` · `rmse` · `mae` · `r2` 는 원래 단위.

### 4.4 숨은 층 미분 (출력값 `a` 로)

sigmoid `a(1−a)` · tanh `1−a²` · relu `a > 0 ? 1 : 0`

`backward` 는 가중치 줄을 한 번씩 차례로 읽으며 기울기 합과 앞 층 오차를 같이 계산 (열을 건너뛰어 읽지 않음 · 오차가 0 인 relu 뉴런은 건너뜀). 더하는 차례는 그대로라 결과는 같은 수.

### 4.5 처음 가중치

- 다음 층이 relu 인 숨은 층: He 고른 분포 `±√(6 / 입력 수)`
- 나머지: Xavier 고른 분포 `±√(6 / (입력 수 + 출력 수))` · 편향 0

### 4.6 최적화 — Adam + L2 · 조기 멈춤

- β1 0.9 · β2 0.999 · ε 1e-8 · 편향 보정을 걸음 크기에 합침 (`lr·√(1−β2ᵗ)/(1−β1ᵗ)`).
- 기울기 = 배치 평균 + `λ·w` (L2 · 가중치만).
- 세대마다 배우는 줄의 차례를 Fisher–Yates 로 섞음.
- 세대마다 검증 손실을 재서 기록 (`history`).
- 조기 멈춤: 검증 손실이 가장 낮으면 가중치를 남기고, `patience` 세대 동안 낮아지지 않으면 남긴 가중치로 되돌리고 멈춤. 멈춘 뒤 `train` 은 아무것도 안 함 (데이터 · 설정이 바뀌면 다시).
- 손실 · 검증 손실이 NaN · 무한대가 되면 바로 실행 오류 (배우는 속도를 줄이라는 안내).

### 4.7 난수 — 같은 결과 보장

- 자체 xorshift64* (`seed` · `rnd01`). C 표준 `rand()` 를 쓰지 않음 → 플랫폼마다 다르지 않음.
- 씨앗은 전역 하나. 처음 가중치 · 검증 분리 · 세대마다 섞기가 같은 흐름을 씀 → 같은 씨앗 · 같은 명령 차례 · 같은 데이터면 같은 결과.
- 확인: `runtime/wasm/cmp.sh` 에서 네이티브와 wasm 출력이 같음 (neuron · neuroncsv).

### 4.8 CSV

- 구분자: 첫 줄에서 `,` `;` 탭 중 가장 많은 것. `"…"` 안의 구분자 · 줄바꿈 · `""` (따옴표). UTF-8 BOM · CRLF. 빈 줄은 건너뜀.
- 머리줄: 열 이름을 썼거나, 첫 줄의 고른 칸 중 숫자가 아닌 것이 있으면.
- 칸: 앞뒤 빈칸 무시 · `strtod` 로 끝까지 읽혀야 숫자. 빈칸 · `NA` · 글자 · 무한대가 고른 칸에 있으면 그 줄을 건너뛰고 수를 알림 (`⚠ nn.loadCsv: N줄 넣음 · M줄은 …`).
- 읽기: 이번 실행에서 쓴 파일 → 프로젝트 파일 차례 (`rt_read_text` · `jaw.loadJson` 과 같음).
- `predictCsv` 쓰기: `jaw.overWriteFile` 과 같은 곳 · 같은 금지 경로 (`rt_write_text`). 원래 칸은 그대로 (필요하면 따옴표) · 예측은 `%.10g` · 입력이 빈 줄은 `pred` 칸을 비움.

### 4.9 내보내기 형식 (판 3)

JSON 배열 하나 (엔진의 `json_parse` 로 다시 읽음 · 숫자는 `%.17g` 로 그대로 되돌아옴):

```
["jbnn", 2, [층 크기…], "숨은 활성화", "출력 활성화", 배우는 속도, 배치, 세대,
 [[W₀…], [W₁…], …], [[B₀…], [B₁…], …],
 정규화 (0/1), 통계 있음 (0/1), [입력 평균…], [입력 표준편차…], [출력 평균…], [출력 표준편차…]]
```

- 판 3 = 판 2 의 16칸 뒤에 `구간 수준, [[구성원 W…], [구성원 B…]] …, [잡음 분산 (출력마다)…], 잡음 분산 있음 (0/1)` (앙상블이 없으면 구성원 목록이 빔).
- 판 1 (정규화 칸 없음 · 10칸) · 판 2 (16칸) 도 읽음 → 판 1 은 정규화 없이 배운 모델로.
- 데이터 · Adam 모멘트 · 학습 기록은 넣지 않음. 불러와 다시 배우면 Adam 은 처음부터 · 통계는 그대로.
- 칸 수 · 가중치 · 통계 개수가 층 크기와 맞지 않으면 오류.

### 4.10 교차 검증 — `crossValidate`

- 데이터 줄을 씨앗으로 섞어 k 조각 (조각 크기 차이 ≤ 1 · 조각마다 2줄 이상 필요).
- 겹마다 **새 모델**: 같은 층 · 활성화 · 배우는 속도 · 배치 · L2 · 조기 멈춤 · 검증 비율 · 정규화 · 앙상블 · 구간 수준. 나머지 조각을 그 모델의 데이터로 넣고 `세대` 만큼 배움 → 정규화 통계 · 안쪽 검증 (조기 멈춤용) · 부트스트랩이 모두 그 겹 안에서만 정해짐 (빼 둔 조각이 새지 않음).
- 빼 둔 조각으로 `evalSet` → 지표. 결과는 `[["folds", k], [지표, 평균], [지표Sd, 표본 표준편차 (k-1)], …, ["perFold", [[[지표, 값], …], …]]]`.
  - linear: `r2` · `rmse` · `mae` · `loss` (+ 앙상블이면 `coverage` · `width`) · sigmoid · softmax: `accuracy` · `loss`.
- 원래 모델의 가중치 · 데이터 · 세대는 바뀌지 않음 (난수 흐름만 앞으로 감 → 뒤의 결과도 씨앗으로 정해짐).

### 4.11 앙상블 · 예측 구간

- `setEnsemble(id, K)`: 원래 모델 (`k`) 은 정규화 통계 · 데이터 · 설정을 들고, 구성원 K 개 (`k->mem`) 가 따로 가중치 · Adam 을 가짐. 구성원마다 처음 가중치가 다름 (같은 씨앗 흐름에서 차례로).
- `prepare` 에서 구성원마다 배우는 줄 n 개를 복원 추출 (`boot`). 세대마다 구성원을 차례로 한 세대씩 (lockstep) · 구성원마다 조기 멈춤 · 가장 좋던 가중치. 모두 멈추면 `isStopped` = 1. `valLoss` · `history` 는 앙상블 평균 예측의 손실.
- 예측 `fwd`: 정규화된 출력 공간에서 구성원 평균 μ · 구성원 사이 분산 σ²ₘ (모델이 모르는 정도).
- 잡음 분산 σ²ₙ (`ensureS2`, 출력마다 · 원래 단위): 배우는 줄마다 그 줄을 뽑지 않은 구성원 (OOB) 의 평균 예측과의 잔차² 평균에서, 그 줄의 구성원 사이 분산 평균을 뺌 (Heskes 1997 — OOB 잔차에는 잡음과 모델 오차가 함께 들어 있어 그대로 더하면 두 번 셈). 음수면 잔차² 의 1 %. OOB 가 하나도 없으면 배우는 줄 전체 잔차 (낙관적).
- 구간: `μ ± z · √(σ²ₘ · ys² + σ²ₙ)` · z = 정규 분위수 (Acklam 근사 · 수준 (1+p)/2). 정규 분포 · 고른 분산을 가정.
- `coverage` = 실제 값이 구간 안에 든 비율 · `width` = 평균 폭 (원래 단위 · 출력이 여럿이면 출력마다 평균).
- 출력이 sigmoid · softmax 이면 구간은 없음 (앙상블 평균 확률은 그대로 씀).

### 4.12 회귀 · 추론 통계 — `setRegression`

신경망과 같은 `Net` 을 쓰되 `ols = 1` 이면 신경망 칸 (가중치 · Adam) 을 쓰지 않습니다. 데이터 (`addData` · `loadCsv` · 검증 분리) · 지표 · `predictCsv` · 교차 검증 · 내보내기는 그대로 탑니다. 정규화는 끕니다 (계수를 원래 단위로 읽기 위해).

- **항** `olsRow`: `[1, x₁ … xₙ, x₁² … xₙ², …, x₁^d … xₙ^d, (교호작용) xᵢ·xⱼ (i < j)]` · 256 항까지 · 이름 `intercept` · `temp` · `temp^2` · `temp*pressure` (CSV 머리줄 · 없으면 `x1`)
- **맞춤** `olsFit`: 배우는 줄 (`perm` 앞 `nTrain`) 의 설계 행렬 X (n × p) 를 Householder QR 로. `Rβ = Qᵀy` (뒤로 대입) · `C = (XᵀX)⁻¹ = R⁻¹R⁻ᵀ`. 정규 방정식 (XᵀX 를 직접 역) 은 조건수를 제곱해서 쓰지 않음.
- **공선성**: 열 j 를 처리할 때 남은 크기 (‖a_j..n‖) 가 열 크기의 1e-10 배 이하면 그 항 이름으로 오류. 예: diabetes 의 `sex` (두 값) 는 `sex^2` 가 절편 · `sex` 의 일차 결합.
- **σ²** = RSS / (n − p) · **V** = σ²C. `setRobust` 면 HC3: `V = C (Σ eᵢ² / (1 − hᵢ)² φᵢφᵢᵀ) C` (hᵢ = φᵢᵀCφᵢ · hᵢ ≈ 1 인 줄은 0 으로).
- **t · p** = β / se · 양쪽 p = `I_{df/(df+t²)}(df/2, 1/2)` (정규화한 불완전 베타) · 신뢰구간 = β ± t_{(1+수준)/2, df} · se. robust 여도 t 분포 (statsmodels `use_t=True` 와 같음).
- **F** = 기울기가 모두 0 (보통 F · robust 면 Wald `bᵀV_s⁻¹b / (p − 1)`) · p = `I_{d₂/(d₂+d₁F)}(d₂/2, d₁/2)`.
- **AIC · BIC**: 정규 오차의 로그 가능도 `llf = −n/2 (ln 2π + ln(RSS/n) + 1)` · AIC = −2llf + 2p · BIC = −2llf + p ln n (statsmodels 와 같은 정의).
- **분포 함수는 자체 구현**: `lgam` (Lanczos g = 7) · `betacf` (연분수 · Lentz) · `tQ` (t 분위수 = 이분법 200번). libm 의 `lgamma` 를 쓰지 않아 네이티브 · wasm 이 같은 수를 냄.
- **예측 · 구간**: `forwardN` 이 회귀면 `ŷ = βᵀφ` 와 `ev = φᵀVφ` (평균의 분산) 를 채우고, `s2 = σ²` 로 둠 → 신경망 앙상블과 같은 `bounds` 가 `ŷ ± t·√(ev + σ²)` (새 관측의 예측 구간) 를 냄. `meanInterval` 은 `ŷ ± t·√ev`.
- **꼭짓점** `optimum`: 차수 2 · 교호작용 없음 · `x* = −b₁/(2b₂)` · 표준오차는 델타 방법 `g = [−1/(2b₂), b₁/(2b₂²)]` · `√(gᵀV g)` · 구간은 t (Fieller 구간이 더 정확하지만 b₂ 가 0 에 가까우면 끝이 없어 쓰지 않음).
- **다시 맞춤** `olsReady`: 데이터 · 나누기 · robust 가 바뀌면 (`dirty`) 값을 읽을 때 저절로 다시 맞춤.
- **내보내기**: `["jbols", 1, 입력 수, 차수, 교호작용, robust, [입력 이름], [β], [C], [V], σ², RSS, TSS, df, F, pF, llf, n, 수준]` (데이터 없이 요약 · 구간을 다시 냄).

### 4.13 묶음 · 시간 나누기 — `setSplit`

- 줄마다 묶음 번호 `G[r]` (`setGroup` 이 정한 지금 묶음 · `setGroupColumn` 이면 CSV 열) · 묶음이 없는 줄은 저마다 한 묶음.
- `split`: 0 자동 (묶음이 있으면 group) · 1 random · 2 group · 3 time. 검증 분리 (`prepare`) 와 교차 검증이 같은 규칙.
- **group 검증**: 묶음을 섞어 줄 수가 비율에 닿을 때까지 검증으로 (배우는 묶음은 하나 이상) · **group 교차 검증**: 섞은 묶음을 차례로 줄이 가장 적은 겹에 (묶음 수 ≥ 겹 수).
- **time**: 넣은 순서가 시간. 검증 = 마지막 줄들 · 교차 검증 = k + 1 구간으로 나눠 겹 f 는 구간 0 ~ f 로 배우고 f + 1 을 잼 (앞으로 굴리는 원점 · 미래로 과거를 맞히지 않음).
- random 은 예전과 난수를 같은 차례로 써서 0.11.1 이전 시험의 결과가 그대로.

### 4.14 순열 중요도 — `importance`

열 j 의 값만 고른 줄끼리 섞은 사본으로 오차 (linear = MSE · 분류 = 손실) 를 다시 재어 늘어난 양 · 반복 평균 · 표준편차. 모델은 다시 배우지 않음 (Breiman 2001 · Fisher et al. 2019 의 model reliance). 서로 상관이 큰 열은 몫을 나눠 가져 둘 다 작게 나올 수 있음.

## 5. 엔진에 연결한 자리

Store 가 연결된 자리를 그대로 따름.

| 자리 | 바뀐 것 |
|---|---|
| `runtime/src/neuron.c` | 코어 (`nn_stmt` · `nn_query`) |
| `runtime/src/rt.h` | 선언 · `rt_read_text` · `rt_write_text` |
| `run/u06_builtins.c` | 실행 분기 · 파일 출입구 (`rt_read_text` · `rt_write_text`) |
| `run/u03_eval.c` | 식 분기 |
| `runtime/src/jb.h` | Node 표시 `nn` (명령) · `nnQ` (식) |
| `check/c01_tables.c` | `NN_ID` · `NN_FUNCS` 표 · `is_builtin_lib` |
| `check/c04_call.c` | 명령 찾기 · `as` 검사 (predict → list/compound/float · history · crossValidate → compound · predictInterval → list/compound · exportModel → string) |
| `check/c03_expr.c` | 식 값 8개 · 인자 수 · string 인자 |
| `check/c06_program.c` | 대소문자 오타 안내 (`Use neuron`) |
| `src/jdh.c` | 기본 라이브러리 목록 · wasm 소스 목록 |
| `runtime/wasm/build.sh` · `cmp.sh` | wasm 소스 목록 · 네이티브 / wasm 비교 |
| `src/jbdev.c` · `src/linux/jbdev.c` | 설명서 차례 |
| `editor/native/docs/*/Neuron.jbl` | 설명서 5개 언어 (작동 원리 · 연구용 절) |
| `editor/native/ac-*.txt` | 자동완성 5개 언어 · `@lib` 줄 |
| `editor/native/patchnotes-*.txt` · `win/version.h` | 0.11.1 |
| `tools/accheck.py` · `acsig.py` · `genguide.py` | 표 · 차례 |
| `docs/ai/head.md` → `jawbreaker-guide.md` | 라이브러리 표 · 최근 판 · 부록 |

컴파일러 (cgen) 는 손대지 않음 — 라이브러리 명령이 든 문장은 Store 와 같이 실행기 길로 감.

## 6. 제한값

| 항목 | 값 | 까닭 |
|---|---|---|
| 층 수 | 16 | 고정 배열 · 표 데이터에는 충분 |
| 한 층 | 4096 | 실수 방지 |
| 가중치 + 편향 | 8M (≈ 64MB · 기울기 · Adam · 최선 사본 포함 그 5배) | 메모리 |
| 데이터 | 모델마다 4M 줄 (원래 + 정규화 사본) | 메모리 |
| CSV 열 지정 | 4096개 | 층 크기와 같음 |
| 모델 이름 | 1 ~ 64 글자 | Store 와 같은 길이 |
| 앙상블 구성원 | 2 ~ 50 | 메모리 · 시간이 K 배 |
| 교차 검증 겹 | 2 ~ 50 · 겹마다 2줄 이상 | |
| 구간 수준 | 0.5 ~ 0.999 | |

## 7. 오류 정책

- 검사 단계 (실행 전): 없는 명령 (사용 가능 목록 · 식 값 목록을 같이 보임) · `as` 빠짐 · 받는 변수 형식 · `as` 를 쓰면 안 되는 명령 · 식 인자 수 · 형식 · 대소문자 오타.
- 실행 단계: 없는 모델 · 입력 / 정답 개수 · 정답 번호 범위 · 활성화 이름 · 데이터 없이 train · 층 크기 · 손실 발산 · 잘못된 내보내기 글자 · 없는 파일 · 없는 열 이름 · 열 수가 층과 다름 · 쓸 수 없는 경로 · 검증 없이 조기 멈춤 · 검증 없이 `val` 지표 · linear 에 `accuracy` 지표 · 배운 뒤 정규화 바꾸기 · 앙상블 아닌 모델의 `predictInterval` · `coverage` · `width` · 줄이 모자란 교차 검증.
- 조용히 넘기지 않는 것: CSV 에서 건너뛴 줄 수는 늘 알림.
- 메시지는 고칠 방법 (예: `nn.setValidation("m", 0.2);`) 을 같이 보임.

## 8. 검증한 수 · 성능

리눅스 실행기 (gcc -O2) 에서 잰 것:

| 시험 | 결과 |
|---|---|
| `neuron-data.csv` (참값 `50·sin(temp/20) + 0.01·pressure` · 잡음 σ = 1 · 400줄 + NA 2줄) · `[2, 32, 32, 1]` tanh · 검증 20 % · L2 1e-4 · 조기 멈춤 40 | 204 세대에서 멈춤 · val R² 0.9987 · val RMSE 1.25 (잡음 σ 1 이 한계) · 0.5 초 |
| 같은 모델을 `predictCsv` 로 400줄 예측 → 파이썬으로 R² · MSE · MAE 다시 계산 | 엔진 `metric(…, "all")` 과 소수점까지 같음 (R² 0.999019 · MSE 1.45952 · MAE 0.953696) |
| 정규화를 끈 같은 모델 (pressure 1000 ~ 5000 그대로) | val R² 가 더 낮음 (정규화가 필요한 까닭) |
| 50,000줄 × 10열 · `[10, 64, 64, 1]` relu · 배치 64 · 20 세대 | CSV 읽기 0.14 초 · 학습 5.8 초 (세대당 약 0.3 초) · val R² 0.997 |

| 교차 검증 · 구간 — 같은 데이터 · 같은 모델 · 5겹 CV | R² 0.9989 ± 0.0003 · RMSE 1.22 ± 0.11 |
| 앙상블 8개 · 95 % 구간 · 검증 줄 | val R² 0.9993 · coverage 0.975 · 평균 폭 4.97 |
| 같은 모델 · 새로 뽑은 2000줄 (같은 식 · 같은 잡음) | coverage 0.979 · 평균 폭 5.08 · 새 데이터 RMSE 1.19 → 바르게 맞춘 폭은 약 4.66 · 구간이 약 10 % 넓음 (보수적) |
| 고치기 전 (OOB 잔차를 그대로 잡음으로) | coverage 0.989 · 폭 5.46 — 모델 오차를 두 번 세어 너무 넓었음 |

- 순수 C · 배치마다 할당 없음 (`a` · `d` · `g*` 를 다시 씀).
- 한 스레드. `train` 은 동기 — 게임 루프에서는 `loop{ nn.train("m", 5); dis.waitF(1); }` 처럼 나눠 부름.

## 9. 시험

| 시험 | 내용 |
|---|---|
| `tests/fixtures/neuron-main.jb` | XOR (sigmoid) · 세 구간 (softmax · 번호 정답) · `y = 2x + 1` (linear) · 내보내기 → 지움 → 불러오기 |
| `tests/fixtures/neuron-csv.jb` + `neuron-data.csv` · `neuron-query.csv` | CSV (열 이름 · 번호 · NA 줄) → 검증 · L2 · 조기 멈춤 → R² · RMSE · MAE → 예측 → `predictCsv` → 내보내기 / 불러오기 같은 예측 · 정규화 끔과 비교 |
| `tests/fixtures/neuron-cv.jb` | 4겹 CV (지표 · 겹 수 · 원래 모델은 0 세대 그대로) → 앙상블 5 · 90 % 구간 → coverage · width → `predictInterval` (아래 < 평균 < 위 · `predict` 와 같은 평균) → 내보내기 / 불러오기 같은 구간 → `predictCsv` 의 `pred_lo` · `pred_hi` |
| `tests/ci/engine/40-oop-debug-store-timer.ps1` (Windows) · `.github/workflows/build.yml` (Linux) | 위 셋을 돌려 줄 확인 · `pred.csv` 꼴 · 건너뛴 줄 알림 |
| `runtime/wasm/cmp.sh` | 위 셋을 네이티브 · wasm 으로 돌려 줄이 같은지 |
| `examples/neuron` | 눈으로 확인 (안쪽 원 · 바깥 고리 경계 · 누르면 점 추가) |
| `examples/neuron-csv` | 연구 흐름 예제 (5겹 CV · 앙상블 95 % 구간 · 보고 · `out/pred.csv` · `out/history.csv` · `out/model.json`) |

## 9.5 공개 데이터 벤치마크 — `tools/nnbench.py`

scikit-learn 에 들어 있는 공개 데이터 (내려받기 없음) 로 Neuron 과 statsmodels 0.15 · scikit-learn 1.10 을 나란히 잽니다. Linux CI 에서도 돌림.

| 비교 | 데이터 | 결과 |
|---|---|---|
| 최소 제곱 (10열 · 11항) 계수 · 표준오차 · p · R² · F · AIC · BIC | diabetes 442줄 | statsmodels 와 최대 상대 오차 3.4e-6 (그때 print 가 유효 숫자 6자리였음 · 지금은 12자리) |
| 같은 모델의 HC3 표준오차 · Wald F | diabetes | 최대 3.0e-6 |
| 2차 + 교호작용 (9열 · 55항) | diabetes (sex 제외) | 최대 4.6e-6 |
| 최소 제곱 5겹 CV R² | diabetes | Neuron 0.472 ± 0.074 · scikit-learn 0.489 ± 0.100 |
| 신경망 (32 relu · 검증 20 % · 30세대 조기 멈춤) 5겹 CV R² | diabetes | Neuron 0.430 ± 0.079 · MLPRegressor 0.456 ± 0.146 |
| 신경망 분류 5겹 CV 정확도 | breast_cancer 569줄 · 30열 | Neuron 0.970 ± 0.010 · MLPClassifier 0.949 ± 0.023 |

교차 검증은 겹을 나누는 난수가 달라 숫자가 그대로 같을 수는 없고, 표준편차 범위 안에서 겹칩니다. 비료 예제 (11줄 · 2차) 의 꼭짓점 6.40404 · 구간 6.1538 ~ 6.65429 도 델타 방법을 scipy 로 따로 계산한 값과 같습니다.

## 10. 연구에 쓸 때의 한계 · 다음 후보

지금 없는 것 (보고서에 쓸 때 알아야 함):

- **회귀는 최소 제곱 (정규 오차) 하나**: 로지스틱 · 포아송 (일반화 선형 모형) · 혼합 효과 (묶음마다 다른 절편을 모형 안에) · 가중 회귀가 없음. 묶음 효과는 지금은 나누기 (`setSplit("m", "group")`) 로 평가만 정직하게 할 수 있음.
- **여러 비교 보정 없음**: 항이 많으면 p 를 사람이 보정 (Bonferroni · Holm) 해야 함. 모형 비교 (F 검정 · 우도비) 는 AIC · BIC 로만.
- **예측 구간의 가정** (신경망 앙상블): 정규 분포 · 고른 분산. 시험에서는 조금 넓게 나옴 (95 % 에 0.98). 데이터 범위 밖에서는 구성원이 함께 틀려 너무 좁을 수 있음. 분류에는 구간이 없음. 회귀의 구간은 t 분포로 정확 (모형이 맞다면).
- **교차 검증**: 바깥 겹 안에서 설정을 고르는 중첩 CV 가 없음.
- **범주형 열**: 글자 열은 숫자가 아니면 줄을 건너뜀 → one-hot 은 미리 (묶음 열은 글자 그대로 됨).
- **결측값 채우기 없음**: 빈칸 · NA 줄은 버림.
- **해석**: 순열 중요도만 (부분 의존 · SHAP 없음).
- **최적화 설정**: Adam 고정 · 배우는 속도 일정 없음 · 드롭아웃 없음. **한 스레드 · CPU 만**.
- **출력 정밀도**: `print` 는 유효 숫자 12자리. 더 많은 자리는 `exportModel` (17자리) 로.
- **JawBreaker Lite (웹 에디터)**: 아직 없음 → Lite 에서 `Use Neuron` 은 오류.

다음 후보 (연구용 우선 차례):

1. 로지스틱 회귀 (IRLS · 오즈비 · Wald / 우도비 검정) · 가중 회귀
2. 혼합 효과 (묶음마다 무작위 절편) · 군집 강건 표준오차 (묶음 열로)
3. `loadCsv` 의 범주형 열 one-hot (`"site:cat"`) · 결측값 대치 옵션
4. 여러 비교 보정 (`nn.adjust(p 리스트, "holm")`) · 중첩 모형 F 검정
5. 배우는 속도 일정 · 드롭아웃 · 여러 스레드 학습
6. Lite (JS) 판 · 로고
