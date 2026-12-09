# 설계안 — AssemJaw (어셈블리) · BosijiMuo (머신러닝)

> 상태: **설계 초안** (구현 없음) · 기준: JDH 0.10.0a · 엔진 1.9.x
> 두 메커니즘 모두 `data` (바이트) 를 바탕으로 하므로, 공통 기반 (0단계) 을 먼저 놓고 그 위에 각각 쌓는다.

Jaw 의 설계 방향 — **Python 의 간결함 · 배우기 쉬움 + C 의 확장성 · 범용성 · 저수준** — 에서
AssemJaw 는 "저수준" 을, BosijiMuo 는 "범용 · 확장성" 을 한 단계 더 넓힌다.
두 기능 모두 Jaw 의 원래 규칙 (`Use … call …` · id 로 부르기 · `as ("변수")` · 1 부터 번호 · 검사기가 줄 단위 오류) 을 그대로 따른다.

---

## 0. 공통 기반 — `data` 의 폭 지정 읽기 · 쓰기

지금 `data` 는 바이트 묶음이지만, 숫자를 넣으면 **8바이트 실수** 하나가 되고 `getPart` · `setPart` 는 바이트 구간만 다룬다.
어셈블리 (정수 폭 · 바이트 순서) 와 머신러닝 (float32 텐서) 둘 다 **"몇 바이트짜리 무슨 수를 어디서"** 를 말할 수 있어야 한다.

### 0.1 문법 (기존 `data.이름.getPart` 꼴을 그대로 넓힘)

```jb
var data call d = jaw.newData(16);        // 0 으로 채운 16바이트 (새 명령)
data.d.setU8(0, 255);                     // 0 번째 바이트 = 255
data.d.setI32(4, -7);                     // 4 ~ 7 바이트 = -7 (기본 리틀 엔디언)
data.d.setI32(4, -7, "be");               // 빅 엔디언
data.d.setF32(8, 1.5);
var int call n = data.d.getI32(4);        // 식 안에서
var float call f = data.d.getF32(8);
var int call len = data.d.size;           // 바이트 수
```

| 명령 | 폭 | 비고 |
|---|---|---|
| `getU8` `getI8` `setU8` `setI8` | 1 | |
| `getU16` `getI16` … | 2 | 끝 인자 `"le"` (기본) · `"be"` |
| `getU32` `getI32` … | 4 | |
| `getI64` `setI64` | 8 | Jaw 숫자는 double → ±2^53 넘으면 검사 경고 · 실행 때 오류 |
| `getF32` `setF32` · `getF64` `setF64` | 4 · 8 | |

- 번호는 **0 부터** (바이트 오프셋 · `getPart` 와 같음). Jaw 의 다른 곳은 1 부터 — `data` 만 저수준 관습이라는 기존 원칙을 유지.
- 범위 밖 읽기 · 쓰기 = **그 줄 오류** (`getPart` 처럼 잘라 내지 않음: 수 하나를 반만 읽는 것은 버그이기 때문).
- 구현: `run.c` 의 `N_DPART` · `N_DSET` 옆에 `N_DGET` · `N_DPUT` (폭 · 부호 · 실수 · 순서 꼬리표), `check.c` 에 이름 표.

### 0.2 `data` 를 C 라이브러리 · Python 에 넘기기

지금 `jdh_native.h` 의 형식 꼬리표에는 `data` 가 없다 (C 라이브러리에 못 넘김). Python 에는 16진수 글자 (`d` 꼬리표) 로 간다.

- `JDH_T_DATA` 추가 → C 쪽 `const unsigned char *b, int n` (읽기) · 돌려줄 때는 `jdh_data_out(b, n)`.
- Python 은 16진수 대신 **바이트 그대로** (`memoryview` · Pyodide 는 `Uint8Array` → `bytes`). 큰 텐서를 넘기는 BosijiMuo 의 성능이 여기에 달림.
- `Data.rc` (같이 쓰는 수) 가 이미 있으므로 넘길 때 복사 없이 빌려주고, 상대가 고치면 그때 복사 (지금 규칙 그대로).

---

## 1. AssemJaw — 어셈블리 호환 메커니즘

### 1.1 목표 · 범위

- `data` 를 **메모리** 로 삼아 바이트 단위로 계산하는 저수준 하위 언어.
- 같은 코드가 **EXE · HTML · APK** 모두에서 같은 결과 (Jaw 의 "한 코드 · 세 대상" 원칙).
- 피지컬 컴퓨팅 (시리얼 · GPIO · 센서) 이 생기면 그 입출력 통로가 됨.
- 하지 않는 것: 진짜 기계어 인라인 (처음 단계) · 엔진 메모리 직접 접근 · 포인터를 Jaw 쪽에 노출.

### 1.2 방식 — 가상 명령어 집합 (권장)

| 방식 | 장점 | 단점 | 판단 |
|---|---|---|---|
| **A. Jaw 가상 ISA** (실행기 C 가 해석) | 어디서나 같음 · 안전 (경계 검사) · 배우기 쉽게 설계 가능 | 기계어보다 느림 | **1단계** |
| B. WebAssembly 텍스트 (WAT) 를 공통 어셈블리로 | 웹은 그대로 · EXE 는 `.jbx` 처럼 같이 컴파일 · 빠름 | WAT 문법이 Jaw 답지 않음 · 스택 기계 | **2단계 (A 를 WASM 으로 번역)** |
| C. 진짜 x86-64 / ARM 인라인 | 진짜 저수준 | 대상마다 다름 · 웹 불가 · 위험 | 3단계 · EXE 전용 · 시범적 기능 |

**A 로 시작하고, 같은 소스를 B 로 번역해 빠르게** 하는 길이 지금 구조 (`jdh lib build` 가 C 를 WASM · 네이티브로 나눠 구움) 와 가장 잘 맞는다.

### 1.3 쓰는 법 (Jaw 쪽)

Python · C 하위 언어와 같은 꼴:

```jb
Use jawbreaker call jaw;
Use assem "lib/sum.jasm" call sm;      // 파일의 export 를 명령어로

run{
    var data call buf = jaw.newData(400);   // int32 100 개
    var int call k = 0;
    loop [k < 100]{ data.buf.setI32(k * 4, k + 1); k = k + 1; }
    var int call s = sm.sum32(buf, 100);    // 5050
    print(s);
}
```

### 1.4 AssemJaw 소스 (`.jasm`)

```asm
; 32비트 정수 n 개의 합 — 메모리 = 첫 인자 data
export sum32(data mem, int n) -> int
    mov   r1, 0          ; 합
    mov   r2, 0          ; 바이트 위치
loop:
    jz    r0, done       ; r0 = n (인자는 r0 부터 · data 는 mem 슬롯)
    ld32  r3, [mem + r2]
    add   r1, r1, r3
    add   r2, r2, 4
    sub   r0, r0, 1
    jmp   loop
done:
    ret   r1
```

**기계 모델**

- 정수 레지스터 `r0` ~ `r15` (64비트) · 실수 레지스터 `f0` ~ `f7` (double) · 비교 결과는 레지스터에 (플래그 없음 → 읽기 쉬움).
- 메모리 = `data` 인자 (여러 개면 `mem` · `buf` 처럼 이름으로). 주소 = `[이름 + 레지스터 + 상수]`. **모든 읽기 · 쓰기 경계 검사**.
- 스택 = 함수마다 정해진 크기 (`stack 256`) · `push` · `pop` · `call` · `ret`.
- `export` 의 형식 = `int` `float` `bit` `data` (+ 돌려주는 값). 검사기가 Jaw 쪽 호출과 맞춤 (Python 형식 힌트와 같은 길: `JdhLib` 표를 만들어 검사 · 호출).

**명령어 (1단계 · 약 40개)**

| 무리 | 명령 |
|---|---|
| 옮기기 | `mov` · `ld8/16/32/64` (`s` 붙이면 부호) · `st8/16/32/64` · `ldf32/64` · `stf32/64` |
| 정수 | `add` `sub` `mul` `div` `mod` `neg` · `and` `or` `xor` `not` `shl` `shr` `sar` |
| 실수 | `fadd` `fsub` `fmul` `fdiv` `fsqrt` · `itof` `ftoi` |
| 비교 | `eq` `ne` `lt` `le` `gt` `ge` (결과 0 / 1 을 레지스터에) · `flt` … |
| 흐름 | `jmp` `jz` `jnz` · `call` `ret` · `push` `pop` |
| 엔진 | `sys "jaw.print", r1` (Jaw 명령 부르기 — `jdh_call` 과 같은 길) · `yield` (한 프레임 양보) |
| 장치 (예약) | `in` · `out` (포트 번호 → 피지컬 컴퓨팅에서 채움) |

- `yield` 는 **문장으로 부른 경우만** 됨 (식 안에서 부른 함수는 기다리지 못한다는 기존 규칙 그대로).
- 한 번 부를 때 명령 수 상한 (기본 1억 · `asm.setLimit`) → 무한 반복으로 엔진이 굳지 않게, 넘으면 그 줄 오류.

### 1.5 오류 · 검사

- 어셈블 (글자 → 바이트코드) 은 **검사 때** (`check.c`) 한 번: 모르는 명령 · 없는 이름표 · 형식 안 맞음 = `lib/sum.jasm:5` 처럼 그 줄.
- 실행 오류 (경계 밖 · 0 으로 나눔 · 상한 넘음) = Python 하위 언어처럼 **그 Jaw 줄의 오류** + `.jasm` 줄 번호.
- JawBreaker Dev. 에 `.jasm` 색칠 · 자동완성 (`ac-*.txt`) · 설명서 `AssemJaw.jbl` (5개 언어).

### 1.6 구현 위치

| 파일 | 할 일 |
|---|---|
| `runtime/src/asm.c` (새) | 어셈블러 · 바이트코드 해석기 (switch 디스패치 · 미리 풀어 둔 명령) |
| `runtime/src/check.c` | `Use assem` · export 표 · 검사 오류 |
| `runtime/src/run.c` | 호출 (인자 → 레지스터 · `data` 빌려주기) |
| `src/jdh.c` | `build html · apk · exe` 때 `.jasm` 을 게임에 넣음 · (2단계) WASM 번역 |
| `editor/native/docs/*/AssemJaw.jbl` | 설명서 |
| Lite | 1단계는 안 됨 (검사 오류 · Python 하위 언어와 같은 처리) |

### 1.7 단계

1. **0단계** `data` 폭 지정 읽기 · 쓰기 (Jaw 만으로도 쓸모 있음).
2. **1단계** 가상 ISA 해석기 · `Use assem` · 설명서 · 예제 (`examples/assemjaw` — 체크섬 · 이미지 픽셀 처리).
3. **2단계** 바이트코드 → WASM 번역 (HTML · APK 빠르게) · EXE 는 같은 번역을 네이티브 C 로.
4. **3단계** (시범적 기능) `in` / `out` 포트 → 피지컬 컴퓨팅 · EXE 전용 진짜 기계어 블록.

---

## 2. BosijiMuo — 머신러닝 메커니즘

### 2.1 목표 · 범위

- Jaw 코드에서 **모델 만들기 · 학습 · 추론** 을 id 로 부르는 내장 라이브러리 (`Use BosijiMuo call bm;`).
- **학습은 Python 상호운용** (PyTorch · numpy · scikit-learn 등 — EXE), **추론은 어디서나** (EXE · HTML · APK).
- 게임과 잘 맞물리게: 학습이 화면을 멈추지 않음 · 게임 상태를 그대로 관측값으로 · 강화학습 도우미.

### 2.2 구조 — 두 백엔드

```
            Jaw 코드 (bm.*)
                 │
        BosijiMuo (C · runtime/src/bm.c)
          ├── 텐서 표 (id → 모양 · float32 data)
          ├── native 백엔드  ── 작은 MLP · CNN 추론 (+ 간단한 학습)   EXE · HTML · APK
          └── python 백엔드  ── lib/*.py (torch · numpy · sklearn)    EXE (HTML · APK = numpy · sklearn 까지만)
                 │
          .bsm 모델 파일 (공통 형식) — python 에서 학습 → native 로 추론
```

왜 두 개인가:

- 설명서대로 **C 확장 꾸러미 (numpy 등) 는 EXE 에서만** 확실히 돌고, Pyodide 에는 torch 가 없다. 그래서 내보낸 HTML · APK 게임은 **native 추론** 이 꼭 필요하다.
- 큰 학습은 Python 생태계를 쓰는 것이 맞다 (새로 만들 이유가 없음).
- 둘을 잇는 것이 **`.bsm` 형식** — Python 에서 학습한 무게를 native 가 읽음.

### 2.3 텐서 — id 로 부르기 (Jaw 방식)

Jaw 의 오브젝트처럼 **큰 값은 id 로, 작은 값은 행렬로** 주고받는다. 큰 텐서를 매번 Jaw 값으로 복사하지 않는다.

```jb
bm.setTensor("x", [0.1, 0.2 | 0.3, 0.4]);     // 행렬에서 (작은 것)
bm.setTensor("img", buf, [28, 28]);            // data (float32 바이트) + 모양 — 복사 없이
bm.zeros("w", [64, 10]);
var matrix[1, 10] call out = bm.tensor.y;      // 읽기 (작은 것만 · 크면 검사 경고)
var int call n = bm.tensor.img.size;           // 원소 수
bm.tensorData("img") as ("d");                 // data 로 꺼냄 (float32 · 리틀 엔디언)
```

- 저장: float32 · 행 순서 · 모양 최대 4차원.
- 번호: Jaw 쪽 행렬 · 리스트는 1 부터 그대로 · `data` 바이트는 0 부터 (0단계 규칙).
- python 백엔드에서는 같은 id 가 Python 쪽 `numpy.ndarray` / `torch.Tensor` 를 가리킴 (0.2 의 바이트 그대로 넘기기로 한 번만 옮김).

### 2.4 모델 — 쌓아 만들기 (native · python 공통)

```jb
Use jawbreaker call jaw;
Use BosijiMuo call bm;

run{
    bm.setModel("brain");
    bm.addLayer("brain", "dense", 32, "relu");
    bm.addLayer("brain", "dense", 4, "softmax");
    bm.setInput("brain", [8]);                  // 입력 모양
    bm.setLoss("brain", "crossentropy");
    bm.setOptimizer("brain", "adam", 0.001);

    bm.train("brain", "xs", "ys", 20);          // 20 번 (기다리지 않음 · 뒤에서 학습)
    loop [bm.model.brain.isTraining]{
        print("손실 %bm.model.brain.loss%");
        jaw.wait(500);
    }
    bm.predict("brain", [1, 0, 0, 1, 0, 0, 1, 0]) as ("p");   // matrix[1, 4]
    bm.save("brain", "models/brain.bsm");
}
```

| 명령 · 값 | 하는 일 |
|---|---|
| `bm.setModel("id")` · `bm.addLayer("id", 종류, 크기, 활성)` | 층 쌓기 — `dense` `conv2d` `flatten` `dropout` (1단계: dense 만) |
| `bm.setLoss` · `bm.setOptimizer` | `mse` `crossentropy` · `sgd` `adam` |
| `bm.train("id", "x", "y", 횟수)` | 뒤에서 학습 (**기다리지 않음**) · `bm.trainWait(…)` = 끝까지 기다림 (문장으로만) |
| `bm.model.id.loss` · `.epoch` · `.isTraining` | 읽기 (오브젝트 값과 같은 꼴) |
| `bm.stop("id")` | 학습 멈춤 |
| `bm.predict("id", 값) as ("v")` | 추론 (행렬 · data · 텐서 id) — 식 안에서도 됨 (기다리지 않는 계산) |
| `bm.save` · `bm.load("id", "models/a.bsm")` | `.bsm` 저장 · 불러오기 |

- 학습을 **뒤에서** 돌리는 것이 핵심: 게임 반복 (`dis.waitF(1)`) 이 멈추지 않아야 함. native = 실행기의 작업 스레드 · python = Python 쪽 스레드 (아래 2.5).
- 식 안에서 부른 함수는 기다리지 못한다는 기존 규칙에 맞게: `predict` 는 바로 끝나는 계산이라 식 안 허용 · `trainWait` 는 문장 전용.

### 2.5 Python 백엔드 — 상호운용

사용자가 모델을 Python 으로 직접 짜고, BosijiMuo 가 학습 반복 · 텐서 이동 · 진행 보고를 맡는다.

```jb
Use BosijiMuo call bm;
run{
    bm.usePython("brain", "lib/brain.py");      // 이 모델은 python 백엔드
    bm.train("brain", "xs", "ys", 50);
}
```

```python
# lib/brain.py — 약속된 이름만 정의하면 됨 (없는 것은 BosijiMuo 기본값)
import torch, torch.nn as nn

def build(input_shape):            # → nn.Module (또는 sklearn 모델)
    return nn.Sequential(nn.Linear(input_shape[0], 32), nn.ReLU(), nn.Linear(32, 4))

def loss():                        # 선택
    return nn.CrossEntropyLoss()

def export(model):                 # 선택 — .bsm 으로 내보낼 층 목록 (native 추론용)
    import bosijimuo
    return bosijimuo.from_torch(model)
```

- `import bosijimuo` = 엔진이 넣어 주는 도우미 모듈 (`import jb` 와 같은 방식): 텐서 id ↔ ndarray · 진행 보고 (`bosijimuo.report(loss=…, epoch=…)`) · `.bsm` 쓰기.
- 지금 `py.c` 는 **JB 의 GIL 을 쥔 채로** 부른다 → 그대로면 학습 동안 게임이 멈춤. 학습은 Python 쪽 `threading.Thread` 에서 돌리고, BosijiMuo 가 매 프레임 진행 값만 짧게 읽는다 (Python GIL 은 그때만).
- 텐서 이동은 0.2 의 **바이트 그대로 넘기기** — 지금의 16진수 글자로는 28×28×6만 장 같은 자료를 넘길 수 없음.
- 패키지는 기존처럼 `lib/site/` (`pip install --target lib/site torch`) — EXE 용 휠. HTML · APK 는 numpy · scikit-learn (Pyodide 에 있는 것) 까지만, torch 모델은 `.bsm` 으로 내보내 native 추론.

### 2.6 `.bsm` 형식

```
첫 줄: JSON 머리 (한 줄)  {"bsm":1,"input":[8],"layers":[{"type":"dense","in":8,"out":32,"act":"relu","w":0,"b":1024}, …]}
그 뒤: float32 리틀 엔디언 무게 (머리의 w · b = 바이트 위치)
```

- 사람이 머리를 읽을 수 있고, 무게는 `data` 로 그대로 읽힘 (0단계와 같은 규칙).
- native 백엔드가 지원하는 층만 내보낼 수 있음 → 못 하면 `export` 때 Python 오류 = 그 Jaw 줄 오류.

### 2.7 게임과 맞물리기 — 강화학습 도우미 (2단계)

게임 프레임 = 환경 한 걸음. 물리 (`colliders` · `jook`) 가 이미 있으므로 잘 맞는다.

```jb
bm.setAgent("npc", "brain", ["left", "right", "jump"]);   // 행동 이름
loop{
    bm.observe("npc", [obj.p.Xpos, obj.p.Ypos, obj.p.Xvel, obj.goal.Xpos]);
    bm.act("npc") as ("a");                                // "left" · "right" · "jump"
    if [a == "jump"]{ col.setVelocity("p", [0, 12]); }
    bm.reward("npc", 0 - jaw.abs(obj.p.Xpos - obj.goal.Xpos) / 100);
    dis.waitF(1);
}
```

- 처음은 DQN 하나 (native · 작은 MLP) — 내보낸 HTML 게임 안에서도 NPC 가 배움.
- python 백엔드면 `lib/agent.py` 에 사용자 알고리즘.
- Emulator 플러그인의 입력 기록 · 재생 · 고정 씨 (`JDH_RUN_SEED`) 를 쓰면 같은 판을 되풀이해 학습 · 비교할 수 있음.

### 2.8 AssemJaw 와의 관계

- native 백엔드의 무거운 부분 (행렬 곱) 은 처음에는 C. AssemJaw 2단계 (WASM 번역 · SIMD) 가 생기면 사용자가 **자기 연산 (커널) 을 `.jasm` 으로** 써서 `bm.addLayer("id", "custom", "lib/mylayer.jasm")` 처럼 끼울 수 있게 함.
- 두 기능이 같은 `float32 data` 를 복사 없이 나눠 씀 — 0단계를 공통으로 둔 이유.

### 2.9 구현 위치 · 단계

| 파일 | 할 일 |
|---|---|
| `runtime/src/bm.c` (새) | 텐서 표 · native dense 추론 · `.bsm` 읽기 · 작업 스레드 학습 |
| `runtime/src/py.c` | 바이트 그대로 넘기기 (0.2) · `bosijimuo` 도우미 모듈 · 학습 스레드 |
| `runtime/src/check.c` | `BosijiMuo` 명령 표 · `bm.model.id.*` · `bm.tensor.id.*` |
| `editor/native/docs/*/BosijiMuo.jbl` · `ac-*.txt` | 설명서 · 자동완성 (5개 언어) |
| `examples/bosijimuo` | XOR · 손글씨 숫자 (python 학습 → native 추론) · 공 받기 NPC (강화학습) |

1. **1단계** 텐서 표 · native dense 추론 · `.bsm` · python 백엔드 학습 (EXE).
2. **2단계** native 간단 학습 (dense · SGD · Adam) → HTML · APK 에서도 학습 · 강화학습 도우미.
3. **3단계** conv2d · 사용자 커널 (AssemJaw) · GPU (`GLManager` 계산 셰이더 — 시범적 기능).

---

## 3. 정할 것 (열린 질문)

1. AssemJaw 소스 확장자 — `.jasm` / `.aj` / `.asmj`?
2. AssemJaw 를 Lite 에서 허용할지 — 해석기 방식이라 기술적으로는 가능 (Lite 의 JS 엔진에 따로 구현해야 함).
3. BosijiMuo 의 별칭 관례 — `bm` (설명서 예제 기준).
4. 0단계 `getI64` 의 2^53 넘는 값 — 오류 / 문자열로 돌려주기 / `data` 8바이트로만?
5. `.bsm` 대신 ONNX 를 읽을지 — 범용이지만 native 구현이 훨씬 커짐 (1단계는 `.bsm` 권장).
