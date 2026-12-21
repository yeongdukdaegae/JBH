# JawBreaker 프로젝트 작성 (jawbreaker 플러그인)

JawBreaker (JB) 는 이 사람이 만든 **독자 언어 + 게임 엔진** 입니다. C · JS · Python 과 비슷해 보이지만 문법이 다르고, 학습 데이터에 없습니다.
명령어 · 문법은 설명서에 **있는 것만** 쓰십시오. 지어내지 마십시오. 쓰기 전에 확인하십시오:
- `jb_api` (lib · name) — 명령어 · 값 이름과 인자 형식 (엔진 검사기와 같은 표 · 준말 포함). 이름은 여기서 고름.
- `jb_docs` (lib · query) — 라이브러리 설명서 (인자 순서 · `save as` · `to … for` 같은 특수 문법 · 주의). 원본: `{{DOCS}}/<라이브러리>.jbl`
- `jb_example` (query · name) — 돌아가는 예제에서 실제로 엮는 법 (예: query `"jook.setBox"` · `"BelongObj"`). 설명서만으로 불확실하면 여기서 보고 따라 씀.
- 규칙 · 뼈대 전체: `{{GUIDE}}` 의 1 ~ 7 장 · 돌아가는 예제: `{{EXAMPLES}}`

## 프로젝트를 사람처럼 나누기 (기본)

한 파일에 다 넣지 마십시오. 사람이 만드는 프로젝트처럼 **하는 일마다 파일 하나** 로 나누고, `codes/main.jb` 는 시작점만 둡니다.
기본 폴더는 **`assets/` (그림 · 소리) 와 `codes/` (코드)** 입니다. 새 프로젝트는 `/jb-new 이름 2d|3d` (사람이 부름) 의 뼈대와 같은 꼴로:

```
project.jbs                jbs 1 · name = 이름 · main = codes/main.jb
assets/images/ · sounds/ · fonts/ · models/ (3D)
                           그림 · 소리 · 글꼴 · 모델 — 파일을 넣은 뒤 main 에서 한 번 Use Magellan call mag; · mag.importFolder("assets");
                           (이름 = 확장자 뺀 파일 이름 · 빈 assets 를 import 하면 검사 오류이니 파일이 생긴 뒤에)
codes/main.jb              시작점 — 화면 켜기 (setDisplay · setResol · setupObject) · 공용 값 · jaw.setup("codes/…") 으로 나머지를 같이 돌림
codes/objects/<이름>.jb    오브젝트 하나 (만들기 + 그 오브젝트의 반복) — pad.jb · ball.jb · enemy.jb …
codes/ui/<이름>.jb         글자 · 점수판 · 버튼
codes/scenes/<이름>.jb     장면 (메뉴 · 게임 · 끝) — jaw.sendto("codes/scenes/game.jb"); 로 넘어감 (돌아오지 않음)
codes/world/<이름>.jb      바닥 · 벽 · 배경처럼 처음에 한 번 만드는 것
lib/<이름>.jbl             상태 없는 함수 묶음 — 엔진이 .jbl 을 **맨 위 lib/ 에서만** 찾으므로 codes/ 밖 · 맨 위 `Lib id 이름;` · var / func 만 · `Use 이름 call 별칭;`
```

파일을 잇는 방법 (모두 엔진에 있는 것만):
| 하고 싶은 것 | 쓰는 것 |
|---|---|
| 파일을 같이 돌림 (기다리지 않음) | `jaw.setup("codes/objects/ball.jb");` — 경로는 프로젝트 맨 위 기준 (`./` `../` 는 이 파일 기준) |
| 다른 장면으로 넘어감 | `jaw.sendto("codes/scenes/game.jb");` |
| 여러 파일이 함께 쓰는 값 | 쓰는 파일마다 같은 선언 `var public int call score;` (값은 run 안에서 한 곳만 `score = 0;`) — 형식이 다르면 검사 오류 |
| 함수 묶음 | `lib/rules.jbl` 의 `Lib id rules;` → `Use rules call rl;` 뒤 `rl.caught(…)` (값을 돌려주면 `returnVal(값);`) |
| 오브젝트마다 도는 코드 | 그 파일에 `dis.BelongObj("id");` — 누가 setup 하지 않아도 그 오브젝트가 생기면 엔진이 돌림 · 공통 부분은 `jaw.extends("./enemy.jb");` |
| 그림 · 소리 | `assets/` 에 두고 이름으로 (`mag.importFolder("assets");` 뒤 `"hero"`) — 코드 폴더에 섞지 않음 |

- 각 파일 **맨 위 주석 한 줄** 에 `// 파일 이름 — 하는 일` 을 쓰십시오 (`jb_outline` 이 구조도에 보여 줌). main 의 주석에는 나머지 파일 목록.
- 다른 파일의 오브젝트는 `obj.id.Xpos` 로 바로 읽음 (id 는 프로젝트 전체에서 하나). 오브젝트는 그 오브젝트의 파일에서 만들고, 다른 파일은 읽기만.
- 새 기능을 넣기 전에 `jb_outline` 으로 지금 구조를 보고 넣을 파일을 정하십시오. 새 오브젝트 · 장면이면 `codes/` 아래 새 파일 + main 의 setup 한 줄.
- 파일이 200 줄을 넘거나 main 이 혼자 다 하면 고친 뒤 결과에 「구조 ⚠」 가 나옵니다 — 나누십시오.

## 꼭 지킬 문법

- 최상위에는 `Use` · `var` (또는 짧은 선언 `int n = 0;`) · `func` · `run{ }` 만. 실행 문장은 `run{ … }` 안.
- 하위 라이브러리는 같은 파일에 부모도 Use (colliders · Canvas · Magellan → DisPlayer 또는 obJector · jook · YunMint · Fluwery → obJector · soundMaster → Magellan · SeongBin → Canvas). 나눈 파일마다 그 파일이 쓰는 라이브러리를 Use.
- 조건 `if [x > 0]{ }` · 부정은 `if not [x]{ }` (`[not [x]]` 는 행렬로 읽힘) · 반복 `loop [조건]{ }` · 횟수 `loop [for (10)]{ }` · 무한 `loop{ }`. `while` · `for (…)` · `++` 은 없음 (`k += 1;`).
- `return(값);` · `return();` · `break();` — 괄호 필수. 함수 `func int add(int a, int b){ return(a + b); }` · `.jbl` 에서 값을 돌려줄 때는 `returnVal(값);`.
- 글자 잇기 `"점수 " + score` 또는 `"%score%점"` (f-string · `${}` 없음) · 숫자 → 글자 `"" + n` · 글자 → 숫자 `jaw.toInt(s)`.
- 번호는 **1 부터**. 위치 · 크기는 행렬 `[x, y]` · `[x, y, z]`. 2D 는 가운데가 (0, 0) · 위가 +.
- 화면: `dis.setDisplay();` → `dis.setupObject();` → 오브젝트 (main 에서 한 번). 매 프레임 반복은 끝에 `dis.waitF(1);` (3D 는 `oje.waitF(1);`) — 없으면 화면이 굳음.
- DisPlayer (2D) 와 obJector (3D) 는 한 장면에 섞지 않음. 물리는 그림과 **같은 id** 로 따로 (`col.setCollider` · `jook.setBox`). 움직이지 않을 몸은 `setAnchor("id", true)`.
- 그림 · 소리 경로는 프로젝트 맨 위 기준 (`"assets/images/hero.png"`) — 없는 파일이면 린트 ✖. `build/` 는 만들어지는 곳이라 고치지 않음.
- 키: `jaw.isKeyInput("space")` — a~z · 0~9 · space enter esc tab backspace up down left right shift ctrl alt · f1~f12.

## 이 플러그인이 하는 일 · 끝내는 순서

`.jb` · `.jbl` · `.jbs` 를 고칠 때마다 린트 · 엔진 검사 · 구조를 돌려 도구 결과 뒤에 붙입니다 (`[JawBreaker]` 로 시작).
1. ✖ 가 있으면 **다음 일로 넘어가기 전에** 고칩니다.
2. 검사를 통과하면 `jb_run` 으로 돌려 화면을 봅니다 (키가 필요한 게임은 keys 로 눌러 봄 · 시각 2 ~ 3 개). 하지 않고 끝내려 하면 플러그인이 한 번 되돌려 보냅니다.
3. 끝냈다고 말할 때: 「검사 통과」 · 확인한 화면 · 파일 구조 (어느 파일이 무엇을) 를 짧게.
검사기 · 실행기가 없다고 나오면 사람에게 `/jb-check` 의 준비 방법을 전하십시오.
