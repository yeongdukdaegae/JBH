# quatro — 256비트 실수 (0.11.1 · 구현됨)

## 1. 목적

double (유효 숫자 약 16자리) 로는 오차가 쌓이는 계산 — 긴 합 · 뺄셈으로 자릿수가 사라지는 식 · 미분방정식 · 연구용 검산 —
을 같은 코드로 71자리까지 계산한다. double 의 위 호환이라 숫자 · int · float 와 섞어 쓴다.

```jb
var quatro call q = 1 / 3;          // 0.33333…(71자리)
var data call d = q;                // 32바이트 (손실 없이 저장)
avM.setQuatroMode();                // 이 줄부터 solve · lim · dfc · taylor · ode · A \ b 도 256비트
```

## 2. 형식 — IEEE 754 binary256

| 부분 | 비트 |
|---|---|
| 부호 | 1 |
| 지수 | 19 (치우침 262143) |
| 가수 | 236 (+ 숨은 1 = 정밀도 237비트 ≈ 71.3자리) |

- 내부: `Q256 { uint32_t w[8]; int32_t e; uint8_t s, c; }` — 값 = M × 2^(e−256), w[7] 맨 위 비트가 1 (정규화).
  c = 0 영 · 1 유한 · 2 inf · 3 nan. 32비트 조각만 씀 (wasm32 에 __int128 이 없음).
- 비정규수 없음: 2^-262142 아래는 0, 2^262144 이상은 inf.
- data 변환: 32바이트 큰 끝부터 (data 의 float 가 8바이트 큰 끝부터인 것과 같은 규칙).
  32바이트 → quatro 는 그대로, 8바이트 → double 로 읽어 넓힘. 다른 크기는 data 의 기존 규칙대로 0.

## 3. 계산 (`runtime/src/quatro.c`)

- `+ − × ÷ √ fmod` 는 237비트에서 짝수 쪽 최근접으로 **정확히 반올림** (나눗셈 = 544비트 복원 나눗셈 · √ = 자릿수 방식).
- 초월함수는 256비트 (보호 비트 19개) 로 계산 뒤 반올림.
  - exp: k·ln2 로 줄이고 r/2¹² 의 급수를 제곱 12번 (expm1 꼴로 자릿수 보존).
  - ln: atanh 급수. sin · cos: π/2 의 배수로 줄임 — |x| < 2⁴⁸ 은 Cody–Waite 조각 (200비트씩 · k·p1 · k·p2 가 정확).
    |x| ≥ 2⁴⁸ 은 Payne–Hanek: 2/π 의 이진 자리 26만 4천 비트 표 (`quatro_2pi.h`, `tools/genq2pi.py` 가 만듦) 에서
    필요한 1024 비트만 꺼내 가수와 곱함 → 2^262144 까지 어떤 x 든 소수 부분이 정확. (0.11.1 처음 판은 768비트 π/2 로
    q_round(x / (π/2)) 를 써서 |x| ≳ 10²⁰ 부터 틀렸고, 10⁸⁰ 위에서는 |sin| > 1 까지 나왔음 — 고침.)
    도 단위 (sin · cos · tan 의 기본) 는 큰 각을 360 으로 정확히 나눈 나머지로 바꾸고 90° 로 정확히 줄인 뒤 라디안으로.
  - atan: 절반 공식 3번 + 급수. pow = exp(y·ln x) (정수 지수는 곱셈). rt = pow 후 뉴턴 한 번.
- 상수 π/2 · ln2 · ln10 은 mpmath 로 만든 768비트 16진 문자열.
- 글자 ↔ 값: `q_parse` (1000자리 + 지수까지 정확히 반올림), `q_fmt` (≤ 72자리 · −7 ≤ 지수 < 72 이면 그냥 · 아니면 d.ddde+NN).

**검증** (mpmath 237비트와 비교 · 각 300개 무작위): add · sub · mul · div · sqrt · fmod · binary256 왕복 · exp · ln · sin · cos · tan ·
atan · asin · sind · pow 모두 정확히 반올림한 값과 같음. 글자 읽기 400/400 · 71자리 쓰기 400/400 정확.
큰 각 (다시 잼 · 2진 비트를 직접 비교): sin · cos · tan 을 2⁴⁰ ~ 2²⁶²⁰⁰⁰ 무작위 60개씩, 10⁵ ~ 10¹⁰⁰⁰, π/2 의 큰 배수
(2⁴⁷ − 1 · 2⁴⁸ · 10²⁰ + 7 · 7³⁰⁰⁰ 배 — 결과가 10⁻⁵⁸ 처럼 작아지는 곳), 도 단위 10³⁰ ~ 7.5·10¹⁰⁰⁰ — 모두 정확히 반올림 (최대 0.5 ulp).

## 4. 엔진 연결

- 값 종류 `V_QD` (`u.qd` → 힙의 Q256) · 형식 `TY_QUATRO` (TY_COMP 다음).
- 검사기 `qPromote`: quatro 와 섞인 식 · quatro 변수에 넣는 식의 int · float 연산과 숫자를 quatro 로 다시 형식 지움 →
  `var quatro call q = 1 / 3;` 이 int 나눗셈이 아니라 71자리 1/3. 숫자는 소스 글자 (`e->str`) 를 그대로 읽음 (`0.1` 이 double 을 거치지 않음).
- 넣기: quatro ← quatro · int · float · bit · data. quatro → float (double 로 반올림) · data · comp. int 에는 직접 못 넣음 (floor · round).
- 연산: `+ - * / % **` · 비교 · 단항 `-`. `&& || !` 는 실행 전 오류. 0 나누기 · 음수의 분수 거듭제곱은 실행 오류.
- 수학 함수에 quatro 를 넣으면 256비트로 (floor · ceil · round 는 int).
- 출력 71자리 · JSON 71자리 (inf · nan = null).
- 컴파일 (cgen): quatro 를 쓰는 함수는 C 로 바꾸지 않고 실행기가 돌림 (`numT` 에서 제외) — 결과는 같음.

## 5. avM.setQuatroMode() — 수학 기능을 256비트로

되돌릴 수 없는 전역 스위치 (`JB_QMODE`). 켜진 뒤로:

| 기능 | 256비트로 하는 일 |
|---|---|
| 식 (Sym) | 숫자 · 상수 접기를 Q 로 함께 들고 다님 (`Sym.qv/hq`) · `syEvQ` 로 계산 |
| dfc · taylor · tagn · tagnVal | 기호 결과의 계수 (1/k! 포함) 를 Q 로 · 값을 Q 로 계산 |
| lim | `limSQ` (limS 의 Q 판) — 구조 판단 (꼴 · 차수) 은 double, 값은 Q |
| solve | 뉴턴 · 이분법 모두 Q |
| ode · odeSystem | Gragg–Bulirsch–Stoer (외삽 16열까지 · rtol 1e-66 · atol 1e-70) — 외삽 분모를 정수로 계산 |
| A \ b | Q 로 LU (행이 많으면 정규방정식) · 결과 행렬에 256비트 그림자 |
| 행렬 | + - @* · * (곱 · 숫자) · / · ** (정수) · ^ · -m · revMatrix · determinant (→ quatro) · 대칭 eigenValues · eigenVector (Q 야코비 · off² ≤ 1e-140‖A‖²) · 행렬 글자 · m[i, j] = q |
| 분해 | luOf (부분 피벗) · qrOf (Householder) · svdOf (단측 야코비 · 문턱 2^-232) · cond → quatro · pinv · rank (문턱 max(m, n) · σ_max · 2^-230) — 차례 · 부호 규칙은 double 판과 같음. 4×4 Hilbert 의 cond · 가장 작은 특이값 · pinv[0, 0] · R[3, 3] 이 mpmath 와 약 69자리 같음 |
| comp | + - * / ** (정수 지수 = 곱셈 · 그 밖 = exp(w·log z)) · -z · abs → quatro · z.rl / z.im 읽기 (→ quatro) · 쓰기 · 0.1 + 0.2i 글자 |

- 결과는 quatro. float 문맥에서는 double 로 반올림, quatro 변수에는 그대로.
- 인자의 숫자 · `2 * pi()` 같은 식도 Sym 으로 만들어 256비트로 읽음.

**행렬 · comp 의 그림자 (사용자 결정: "순간의 극정밀")**
- 표현은 그대로 double. setQuatroMode 의 연산 결과에만 256비트 그림자를 붙임: `Mat.q` (성분마다 Q256) · comp 칸 `CxB { double v[2]; Q256 q[2]; int hq; }` (u.cx 가 v 를 가리킴).
- 그림자는 `q_tod(q[i]) == d[i]` 일 때만 씀 → double 을 고치는 다른 코드 (setMatrixRow · 물리 · gfx) 가 있어도 저절로 버려짐 (따로 무효화할 곳이 없음).
- 출력 · JSON · data · 컴파일된 C 는 double 을 봄 (유효 숫자 12자리). 256비트로 보려면 `var quatro call v = m[0, 0];` · `z.rl` 로 꺼냄.
- 숫자 글자 (`[0.1, …]` · `m * 0.1` · `0.1 + 0.2i`) 는 글자에서 바로 Q 로 (double 을 거치지 않음).
- 속도: 3×3 행렬 곱 한 번 약 26 µs (double 의 수백 배) — 매 프레임이 아니라 짧은 정밀 계산용.
- 검증 (mpmath 237비트): 3×3 Hilbert 의 행렬식 · 역행렬 [0, 0] · 가장 작은 고윳값 · H·H⁻¹ 의 비대각 (−2.9e-70) · (0.1 + 0.2i)² / (1 + i) · |0.1 + 0.2i| · √(1 + i) 가 약 70자리 같음.

**검증**: √2 · cos x = x · 3차식 구간 · lim e · dfc(sin x · x) 의 0.5 · taylor(eˣ, 20) 의 0.5 가 mpmath 와 약 71자리 같음.
ode y′ = −0.5y (0 → 4): 상대 오차 약 6e-69, 0.24초. 조화 진동자 한 바퀴: cos 오차 약 5e-68. lim 1 · 0.5 · −0.5 정확.
Hilbert 4×4 `A \ b` = [−4, 60, −180, 140].

특이 판정 문턱 (setQuatroMode): `A \ b` 와 `revMatrix` 모두 피벗 ≤ (가장 큰 성분 × n × 1e-60) 이면 특이. (처음 판의 `A \ b` 는
double 의 1e-13 을 그대로 써서 13×13 Hilbert (조건수 5.6e17) 를 특이로 잘못 판정 — 고침. 이제 20×20 (조건수 2.5e28) 도 최대 오차 2.7e-44.)

## 6. 시험

- `tests/fixtures/quatro-main.jb`: 1/3 · π ↔ data 32바이트 왕복 · float 반올림 · √2 · H(100) (quatro 함수) · 0.1 + 0.2 − 0.3
  (quatro 2.26e-72 · double 5.55e-17) · setQuatroMode 뒤 solve · lim · ode.
- Linux CI (기대 줄 + 컴파일한 EXE = 실행기) · Windows CI (기대 줄).
- 기존 시험 133개: 바뀌기 전 실행기와 결과 비교 — 다른 것은 실행할 때마다 값이 바뀌는 물리 · 타이밍 시험 6개뿐 (같은 실행기를 두 번 돌려도 다름).

## 7. 아직 안 되는 것

- (0.11.1 마지막) lim 의 숫자 어림도 256비트 (limNumQ: 리처드슨 t = 0.1 · 2^-k · k < 64 · 24 열 · 문턱 1e-40 — 큰 x 의 상쇄 여유 · 안 맞으면 10^-k (k ≤ 60) 중 가장 잘 자리 잡은 곳에 Aitken · 그래도 안 되면 double 판의 판정). taylor 의 멱급수 (SerQ) · avM.coefs 도 256비트. 거듭제곱을 합칠 때 지수 (x · x^(1/3) = x^(4/3)) 와 도 → 라디안 상수 π/180 도 256비트로 고침 — 전에는 17자리 뒤가 틀렸음.
- (0.11.1 마지막) 비대칭 고윳값 compEigenValues · compEigenVector 와 advMath 복소 함수 (conj · exp · log · sqrt · arg · polar · roots) 도 256비트: Hessenberg + 복소 이동 QR (Givens) 을 Q 로 · 수축 2^-240 · 짝 맞춤 1e-30 · 역반복 4번. roots 는 동반 행렬 고윳값을 뉴턴 두 번으로 다듬음 · 복소 계수는 Durand–Kerner (멈춤 R · 1e-70). 3×3 예에서 mpmath (237 비트) 와 약 70자리 같음.
- 비정규수 없음. 크기가 틀린 data → quatro 는 조용히 0 (data 의 기존 규칙).
- setQuatroMode 는 끌 수 없음 (설계대로).
- Store · 피어 전송에 quatro 를 직접 넣는 경우는 따로 처리하지 않았고 확인하지 않음 — data (32바이트) 로 바꿔 보내는 것이 안전.
- JawBreaker Lite · 편집기 쪽 검사기에는 아직 없음.

## 복소수 계산 안의 실수 식 · 그래프 (0.11.1 추가)
- 복소수 계산 (`cpxBinQ`) 의 실수 식 피연산자 (N_CALL · N_BIN · N_UN 이고 형식이 float · int) 는 `avm_evq` 로 식을 펼쳐 256 비트 — 전에는 `2 * pi() * 1i` 의 pi() 가 double 이라 유수 계산이 7e-17 어긋남 (이제 π/√3 과 1e-71).
- 함수 그래프 (`graphSample`) 는 도메인 컬러링처럼 잠깐 `JB_QMODE = 0` — 그리는 용도 · ode 같은 식을 점 수천 개에서 256 비트로 풀면 계산 한도를 넘음.
