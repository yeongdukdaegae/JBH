# GymLink (`gym`) — Gymnasium 꼴로 잇기 설계

상태: **설계만** (코드 없음 · 측정값 없음). `Use GymLink call gym;` + Python 꾸러미 `jawgym`.

## 0. 무엇을 잇나

Gymnasium 은 강화학습에서 "환경" 을 쓰는 표준 꼴 (Python · Farama 재단 · MIT). 학습 코드는 환경이 무엇이든 두 가지만 부름:

```python
obs, info = env.reset(seed=1)                              # 처음으로
obs, reward, terminated, truncated, info = env.step(action)  # 한 걸음
```

잇는 방향은 셋이고, 이 문서는 **A 를 중심**으로 함.

| | 방향 | 쓰임 | 이 문서 |
|---|---|---|---|
| **A** | **JawBreaker 게임 = Gymnasium 환경** | Python 의 학습 코드 (Stable-Baselines3 · CleanRL …) 가 JB 로 만든 게임을 조종하며 배움 | 1 ~ 4 절 · 1 · 2 단계 |
| B | 같은 환경 코드를 JB 안의 에이전트가 배움 | Python 없이 `Neuron` 으로 | 5 절 · 3 단계 |
| C | JB 에서 Python 의 Gymnasium 환경을 부름 | CartPole 같은 기존 환경을 JB 로 풀기 | 6 절 (지금도 `Use python` 으로 됨) |

"Gymnasium 꼴 연결" 을 A 로 읽은 까닭: 환경을 만드는 쪽이 JawBreaker 의 일 (게임 · 물리 · 화면) 이고, 배우는 쪽은 Python 에 이미 좋은 도구가 많음. 다른 뜻이었으면 5 · 6 절을 앞으로 당김.

## 1. 게임 쪽 — `Use GymLink call gym;`

Gymnasium 은 **학습 코드가 환경을 부르는** 꼴이고, JB 게임은 **게임이 스스로 도는** 꼴 → 제어를 뒤집음: 게임은 평소처럼 반복을 돌고, 행동이 필요한 자리에서 `gym.act()` 가 Python 의 `env.step(a)` 를 기다림.

```jb
Use jawbreaker call jaw;
Use GymLink call gym;

run{
    gym.setObs("box", 4, -5.0, 5.0);          // 관측: 실수 4 개 (−5 ~ 5)
    gym.setAction("discrete", 2);             // 행동: 0 또는 1
    gym.setMaxSteps(500);                     // 넘으면 truncated

    var float call x; var float call v; var float call th; var float call w;
    loop{
        gym.waitReset();                      // env.reset(seed) 를 기다림 — 난수 씨앗도 이때 맞춰짐
        x = random(-0.05, 0.05); v = 0; th = random(-0.05, 0.05); w = 0;
        gym.begin([x, v, th, w]);             // 첫 관측 → reset 의 답
        loop [gym.running()]{
            var int call a = gym.act();       // env.step(a) 의 a (올 때까지 기다림)
            // … a 로 한 걸음 계산 (x · v · th · w 를 고침) …
            gym.step([x, v, th, w], 1.0, abs(th) > 0.21 or abs(x) > 2.4);   // 관측 · 보상 · terminated
        }
    }
}
```

### 1.1 명령

| 명령 | 하는 일 |
|---|---|
| `gym.setObs("box", 개수, 낮은 값, 높은 값);` | 관측 공간: 실수 여러 개 (낮은 · 높은 값은 리스트로 칸마다 줄 수도) |
| `gym.setObs("discrete", n);` | 관측 = 0 ~ n−1 의 정수 하나 (칸 세계 등) |
| `gym.setObs("screen", 84, 84, "gray");` | 관측 = 게임 화면을 줄인 그림 (`"gray"` · `"rgb"`) — 2 단계 |
| `gym.setAction("discrete", n);` | 행동 = 0 ~ n−1 |
| `gym.setAction("box", 개수, 낮은 값, 높은 값);` | 행동 = 실수 여러 개 (조이스틱 등) |
| `gym.setAction("multi", [3, 2, 2]);` | 행동 = 정수 여러 개 (방향 3 가지 × 점프 × 쏘기) |
| `gym.setMaxSteps(n);` | 한 판의 걸음 한도 (넘으면 truncated · 0 = 없음) |
| `gym.setFrameSkip(n);` | 행동 하나를 n 프레임 동안 유지 (보상은 더함) |
| `gym.waitReset();` | `env.reset()` 을 기다림. 씨앗이 오면 `random` 의 씨앗을 맞춤 |
| `gym.begin(관측);` | 첫 관측을 보냄 |
| `gym.act()` · `gym.actAt(i)` · `gym.actList()` | 행동 (식): 정수 · i 번째 실수 · 리스트. `reset` 이나 닫기가 오면 판이 끝남 (`running()` = 0) |
| `gym.step(관측, 보상, 끝났나);` · `(관측, 보상, 끝났나, 잘렸나)` | 걸음의 결과를 보냄 |
| `gym.info("이름", 값);` | 다음 답의 `info` 에 넣을 값 |
| `gym.running()` | 판이 이어지고 있나 (식) |
| `gym.linked()` | Python 과 이어져 있나 (식) — 0 이면 `act()` 는 0 을 주고 게임은 혼자 돎 (같은 코드로 사람이 해 볼 수 있게) |

- 공간과 맞지 않는 관측 (개수 · 범위 밖) 은 그 줄의 오류. 범위 밖 값을 잘라 보내지 않음 (학습이 조용히 틀어지므로).
- `"screen"` 이 아니면 그리기를 건너뛰어 빠르게 돎.

### 1.2 시간과 화면

`jawbreaker --gym <프로젝트>` 로 띄우면:

- 창을 만들지 않고, 프레임을 실제 시간에 맞추지 않음 (`dis.waitF(1)` · `oje.waitF(1)` 은 물리 한 걸음만 하고 바로 돌아옴). 걸음의 길이는 `jaw.setFps` 대로 고정 → 컴퓨터가 빨라도 느려도 같은 결과.
- 소리 없음. 키 · 마우스 입력 없음.
- `render_mode="human"` 이면 창을 띄우고 실제 빠르기로. `"rgb_array"` 면 `env.render()` 가 지금 화면을 그림으로 (2 단계).

### 1.3 다시 해도 같게

`reset(seed=n)` 이면 `random` · `jook` 의 난수를 그 씨앗으로 맞춤. 같은 씨앗 · 같은 행동이면 같은 관측이 나와야 함 (Gymnasium 의 `check_env` 가 이것을 봄). 벽시계 · 네트워크처럼 밖에서 오는 값에 기대는 게임은 이 약속을 지킬 수 없음 → 설명서에 적음.

## 2. Python 쪽 — `jawgym`

```python
import gymnasium as gym
import jawgym                                    # "JawBreaker-v0" 을 등록

env = gym.make("JawBreaker-v0", project="games/cartpole")
obs, info = env.reset(seed=1)
for _ in range(1000):
    obs, reward, terminated, truncated, info = env.step(env.action_space.sample())
    if terminated or truncated:
        obs, info = env.reset()
env.close()
```

- 순수 Python 한 파일 (`tools/jawgym/`). 기대는 것은 `gymnasium` 과 `numpy` 뿐.
- `env.observation_space` · `env.action_space` 는 게임이 `setObs` · `setAction` 으로 알린 것에서 만듦.
- 여러 환경: `jawgym.make_vec("games/cartpole", num_envs=8)` → 프로세스 8 개 (Gymnasium 의 벡터 환경 꼴).
- 환경마다 값을 건넴: `gym.make(…, options={"level": 3})` → 게임에서 `gym.option("level")`.
- Stable-Baselines3 예: `PPO("MlpPolicy", env).learn(100_000)`.

## 3. 둘 사이의 약속

`jawgym` 이 `jawbreaker --gym` 을 자식 프로세스로 띄우고 **표준 입출력 파이프**로 이야기함 (포트를 열지 않음 · Windows · Linux · macOS 같음). `--gym` 에서 `print` 는 표준 오류로 감.

틀 = 길이 4 바이트 + 종류 1 바이트 + 내용 (숫자는 작은 끝부터 · 실수는 32 비트).

| 종류 | 방향 | 내용 |
|---|---|---|
| `H` | 게임 → Python | 공간 · 걸음 한도 · 판 번호 (JSON) — 게임이 첫 `waitReset` 에 닿을 때 한 번 |
| `R` | Python → 게임 | 씨앗 · 옵션 |
| `S` | Python → 게임 | 행동 |
| `O` | 게임 → Python | 관측 · 보상 · terminated · truncated · info — `R` 과 `S` 의 답 |
| `F` | 양쪽 | 화면 한 장 (`render`) |
| `E` | 게임 → Python | 오류 (그 JB 줄과 글) → Python 의 예외 |
| `C` | Python → 게임 | 닫기 |

- 게임이 답 없이 죽으면 Python 은 표준 오류의 마지막 줄을 넣어 예외를 냄. 걸음마다 기다리는 한도 (기본 30 초).
- 파이프 대신 `Zerver` 의 소켓으로 다른 컴퓨터의 게임과 잇는 것은 하지 않음 (필요가 보이면 같은 틀로).

## 4. 배운 것을 게임에 넣기 (2 단계)

Python 으로 배운 정책을 Python 없이 게임에서 쓰게 함.

```python
jawgym.export_policy(model, "policy.jbnn")       # Stable-Baselines3 의 MlpPolicy
```
```jb
nn.importModel("policy.jbnn", "bot");            // 지금 있는 Neuron 의 명령
var int call a = nn.classify("bot", [x, v, th, w]);
```

- 되는 것: 완전 연결 층만으로 된 정책 (MLP · tanh / relu). 관측을 고르게 하는 값 (평균 · 표준편차) 도 함께 옮김.
- 안 되는 것: 합성곱 (화면 관측) · 순환 층. `Neuron` 에 그런 층이 없음.
- `Neuron` 의 모델 파일 형식에 맞춰 쓰는 일이라 엔진은 고칠 것이 없을 것으로 보이나, 형식을 확인하지 않음.

## 5. JB 안에서 배우기 (3 단계 · 윤곽만)

같은 환경 코드에서 행동을 Python 대신 엔진의 에이전트가 줌.

```jb
gym.setAgent("bot", "dqn");        // 또는 "qtable" (관측이 discrete 일 때)
gym.train(200);                    // 200 판
gym.saveAgent("bot.jbnn");
```

- `"qtable"`: 표 하나 (상태 × 행동). 칸 세계 · 보드 게임.
- `"dqn"`: `Neuron` 의 신경망 + 기억 창고 (replay) + 목표망. `Neuron` 에 없는 것 (한 줄씩 배우기 · 가중치 베끼기) 을 더해야 함.
- Python 쪽 (A) 을 먼저 만드는 까닭: 환경이 맞게 도는지를 이미 검증된 학습 코드로 볼 수 있음. 엔진의 에이전트는 그 뒤에 같은 환경으로 견줌.

## 6. JB 에서 Gymnasium 환경 부르기 (C)

지금도 됨: `Use python "lib/env.py" call env;` 로 Python 파일의 `reset` · `step` 을 부름. 다만 Gymnasium 이 numpy 에 기대어 **EXE (Windows) 에서만** 됨 (HTML · APK 의 Pyodide 는 순수 Python 꾸러미만 · `lib/site/` 에 넣어야 함). 새 명령은 만들지 않고 예제 하나로 보임.

## 7. 구현 차례와 합격선

| | 할 일 | 합격선 |
|---|---|---|
| 1 | `GymLink` (box · discrete · multi) · `--gym` (창 없이 · 고정 걸음 · 씨앗) · `jawgym` | Gymnasium 의 `check_env` 통과 · 같은 씨앗 + 같은 행동 1,000 걸음을 두 번 돌려 관측이 비트까지 같음 · JB 로 쓴 CartPole 을 SB3 의 PPO 가 평균 475 점 넘게 풂 · 초당 걸음 수를 재서 적음 |
| 2 | 화면 관측 · `rgb_array` · 벡터 환경 · 정책 내보내기 | 내보낸 정책이 JB 안에서 Python 과 같은 행동을 고름 (1,000 관측에서 모두) |
| 3 | 엔진의 에이전트 (`qtable` · `dqn`) | 칸 세계를 `qtable` 로, CartPole 을 `dqn` 으로 풂 (Python 쪽 결과와 견줌) |

## 8. 정하지 않은 것 · 재지 않은 것

- 속도. 파이프로 한 번 오가는 비용과 엔진의 한 걸음을 재지 않음.
- 내보낸 게임 (EXE · HTML · APK) 에 `--gym` 을 둘지. 기본은 **개발 실행 (`jdh run` · `jawbreaker`) 에서만**.
- 여러 에이전트가 한 게임에 있는 꼴 (PettingZoo). 범위 밖.
- 관측이 여러 가지 (숫자 + 화면) 인 `Dict` 공간. 2 단계에서 필요가 보이면.
- 라이브러리 이름 (`GymLink`) 과 별칭 (`gym`).
