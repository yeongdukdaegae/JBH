# Jawbreaker IDE 가이드 — 0.10.10 (바이브코딩용)

> 이 파일은 AI 코딩 도구 (Claude · ChatGPT · Cursor 등) 에게 그대로 붙여 넣으라고 만든 설명서입니다.
> 앞부분 (1 ~ 7) 은 규칙 · 자주 틀리는 점 · 뼈대 예제이고, 뒷부분 (부록) 은 JawBreaker Dev. 에 들어 있는 내장 설명서 전문입니다.
> 길면 앞부분 + 쓰려는 라이브러리의 부록만 붙여 넣어도 됩니다.
> 기준: JDH 0.10.10 · 원본: `editor/native/docs/ko/*.jbl` (`python3 tools/genguide.py` 로 다시 만듦 · 사이트용은 `python3 tools/gensite.py`)

---

## 1. AI 에게 — 먼저 읽을 것

Jawbreaker 는 이 저장소 주인이 만든 **독자 언어 + 게임 엔진** 입니다. C · JavaScript · Python 과 비슷해 보이지만 **문법이 다릅니다.**
학습 데이터에 없는 언어이므로, 아래 규칙과 부록의 명령어 목록에 **있는 것만** 쓰십시오. 없는 명령어 · 문법을 지어내지 마십시오.
확실하지 않으면 부록에서 그 라이브러리의 설명을 찾아 그대로 따르십시오.

결과물은 보통 **프로젝트 폴더** 하나입니다:

```
MyGame/
  project.jbs        ← 꼭 있어야 함
  main.jb            ← 실행할 파일
  lib/               ← (선택) .jbl 라이브러리 · .jbx 사용자 라이브러리
  img/ snd/ …        ← (선택) 그림 · 소리 · 모델
```

`project.jbs`:

```
jbs 1
name = MyGame
main = main.jb
```

---

## 2. 꼭 지킬 문법 규칙

| 하고 싶은 것 | Jawbreaker | 쓰면 안 되는 것 |
|---|---|---|
| 라이브러리 쓰기 | `Use DisPlayer call dis;` | `import` · `#include` |
| 변수 | `var int call hp = 10;` 또는 짧게 `int hp = 10;` (0.10.2) | `let` · `const` |
| 형식 | `int` `float` `string` `bit` `list` `compound` `matrix[행, 열]` `data` (`double` = `float`) | `bool` · `array` |
| 참 · 거짓 | `true` · `false` (bit) | |
| 조건 | `if [hp > 0]{ … } else if [hp == 0]{ … } else{ … }` | `if (hp > 0)` — 조건은 **대괄호** |
| 조건 잇기 | `[a > 0] and [b > 0]` · `or` · `xor` · `not [c]` · `&&` `\|\|` 도 됨 | |
| 반복 | `loop [i < 10]{ … }` · `loop [for (10)]{ … }` (10 번 · 0.10.0b) · `loop{ … }` (무한) · `loop for 1000{ … }` (ms) | `while` · `for (…)` |
| 값 바꾸기 | `k = k + 1;` · `k += 1;` (`-=` `*=` `/=` · 0.10.0b) | `k++` |
| 반복 탈출 · 처음으로 | `break();` · `return();` | `break;` · `continue;` |
| 함수 | `func hit(int dmg){ … }` · `func int add(int a, int b){ returnVal(a + b); }` | `function` · `def` · `return a;` |
| 값 돌려주기 | `returnVal(값);` (`return(값);` 도 됨) | `return 값;` |
| 실행 코드 | 반드시 `run{ … }` 안 | 최상위에 문장 쓰기 |
| 최상위에 올 수 있는 것 | `Use` · `var` · `func` · `run` · `Type` 만 | |
| 문자열 잇기 | `"점수 " + score` · `"Lv." lv` (붙여 쓰기) · `"%score%점"` (끼워 넣기) | `f"…"` · `` `${}` `` |
| 숫자 → 문자열 | `"" + n` | `str(n)` · `toString()` |
| 문자열 → 숫자 | `jaw.toInt(s)` · `jaw.toFloat(s)` | `parseInt` |
| 번호 | **리스트 · 글자는 1 부터 · 행렬은 0 부터** (`m[0, 0]` 이 첫 성분 · 0.11.1) | 리스트도 0 부터 |
| 위치 · 크기 | 행렬 `[x, y]` · `[x, y, z]` | 객체 `{x:…}` |
| 행렬 여러 줄 | `[1, 2 \| 3, 4]` (`,` = 다음 열 · `\|` = 다음 줄) | `[[1,2],[3,4]]` (이것은 compound) |
| 주석 | `// …` | |
| 문장 끝 | `;` (블록 `}` 뒤에는 없음) | |
| 기다리기 | `jaw.wait(ms);` · 화면 프레임 `dis.waitF(1);` (3D 는 `oje.waitF(1);`) | `sleep` |
| 로그 | `print(값);` | `console.log` |
| 오브젝트 값 | `obj.id.Xpos` · `obj.id.Ypos` · `obj.id.Xscale` · `obj.id.Text` … (변수처럼 읽고 씀) | `getObject("id").x` |
| 전역 공유 | `var public int call best;` (선언 때 값 못 넣음 → run 에서 `best = 0;`) | |

**명령어 부르기**: `별칭.명령어(인자);` — 예 `dis.setObject([0, 0], "box", [100, 100], "#ff8800");`
`jawbreaker` 의 명령은 별칭 없이도 됨 (`print(…)` = `jaw.print(…)` · `wait` · `sin` · `random` …).

**특수 문법** (명령어마다 정해져 있음 · 부록 참고):
- `… save as ("id")` — 예 `mag.importFile("img/a.png") save as ("hero");`
- `… to [x, y] for ms` — 예 `dis.moveObj("box") to [200, 0] for 500;`
- `… as ("변수")` — 예 `jaw.pasteText() as ("s");`
- `can.bindInput("버튼id") to ("키");`

---

## 3. AI 가 자주 틀리는 것

1. **조건에 소괄호** — `if (x > 0)` ✖ → `if [x > 0]` ✔. `loop` 도 같음.
2. **`while` · `for (…)` 를 씀** — 없음. `loop [조건]{ }` · 횟수만큼은 `loop [for (10)]{ }` · 카운터는 `k += 1;` 또는 `k = k + 1;` (`++` 없음 · `+=` 는 0.10.0b 부터).
3. **화면을 쓰기 전에 켜지 않음** — 순서: `setDisplay();` → (`setResol(720);`) → `setupObject();` → 오브젝트 만들기.
4. **매 프레임 반복에 `waitF(1)` 을 빼먹음** — `loop{ … dis.waitF(1); }` 가 아니면 화면이 굳습니다.
5. **하위 라이브러리만 Use** — 하위 라이브러리는 같은 파일에 부모도 `Use` 해야 함:
   `colliders` · `Canvas` · `Magellan` → `DisPlayer` (또는 `obJector`) / `soundMaster` → `Magellan` / `SeongBin` → `Canvas` /
   `jook` · `YunMint` → `obJector` / `Fluwery` · `Terra` → `obJector` 와 `jook` / `wakppuBall` · `SteamFunk` · `optix` → `DisPlayer` 또는 `obJector` / `KefRame` → `wakppuBall`.
6. **2D 와 3D 를 한 장면에 섞음** — `DisPlayer` (2D) 와 `obJector` (3D) 는 같은 장면에서 같이 못 씀. 3D (`obJector`) 에서 만든 2D 오브젝트 (`oje.setText` · `oje.setObject`) 는 **화면에 고정된 UI** 입니다. 2D 화면 안에 3D 장면을 보이려면 `can.setPIPScene` (0.10.4).
7. **3D 크기를 반지름으로 줌** — `oje.setSphere([x, y, z], [지름x, 지름y, 지름z], "id", 색)` 은 **지름 행렬**, `jook.setBall([x, y, z], 반지름, "id", 탄성, 중력)` 은 **반지름 숫자**. 명령마다 부록의 인자 순서를 그대로 따르십시오.
8. **그림 오브젝트만 만들고 물리를 기대함** — 물리는 따로: 2D `col.setCollider(…)` · 3D `jook.setBox(…)` / `jook.setBall(…)` 를 **같은 id** 로.
9. **바닥이 떨어짐** — 움직이지 않을 몸은 `col.setAnchor("id", true);` · `jook.setAnchor("id", true);` (중력 false 로 만들어도 밀리면 움직임).
10. **식 안의 함수에서 기다림** — 값을 돌려주는 함수를 식 안에서 부르면 끝까지 한 번에 실행되므로 그 안에서 `wait` · `waitF` · `… for ms` · `sendto` 를 못 씀.
11. **리스트에 행렬 · 리스트를 넣음** — `list` 는 숫자 · 문자열만. 섞으려면 `compound`.
12. **없는 키 이름** — `isKeyInput` 은 `"a"`~`"z"` · `"0"`~`"9"` · `"space"` `"enter"` `"esc"` `"tab"` `"backspace"` `"up"` `"down"` `"left"` `"right"` `"shift"` `"ctrl"` `"alt"`.
13. **문자열 안 `%`** — `"%이름%"` 은 변수로 바뀜. 글자 `%` 는 `%%`.
14. **각도 단위** — `sin` · `cos` · 회전은 **도**. 라디안은 `sinRad` 처럼 끝에 `Rad`.
15. **좌표계** — 2D: 화면 가운데가 (0, 0) · 오른쪽 · **위쪽이 +** · 단위 = `setResol(n)` 이면 짧은 쪽이 n. 3D: y 가 위.
16. **시범적 기능** — 패치노트에 「(시범적 기능)」 이라고 적힌 것 (예: `jook.groupizeObj` · `jook.obj.id.isTouched`) 은 Dev. 설정 「중요 설정」 의 「시범적 기능」 을 켜야 검사를 통과함.
17. **JawBreaker Lite (웹 판)** 에서는 서버 (`Zerver`) · `Locmitt` · 사용자 라이브러리 (`.jbx`) · Python · C 하위 언어가 안 됨. `glm.setGL` 은 무시됨.
18. **GPU 그리기 없이 GPU 효과를 씀** — `opx.setQuality` · `opx.setMaterial` · `opx.setShadow` · `opx.setGodRay` · `oje.setFocus` · `oje.setMotionBlur` · `oje.setShader` 는 `Use GLManager call glm;` 과 `glm.setGL();` 이 있어야 보임.
19. **빛을 아래에서 비춤** — `oje.setLight([x, y, z], 세기)` 는 빛이 **오는 쪽**. y 를 양수로.
20. **동작 · 뼈 이름을 지어냄** — `"Run"` · `"Head"` · `"Hand_R"` 은 모델 파일 안의 이름이지 정해진 낱말이 아님. 사용자에게 이름을 묻거나, 틀린 이름을 한 번 쓰면 오류에 파일의 동작 (뼈) 이름이 모두 나옴.
21. **동작을 매 프레임 다시 틂** — `oje.playModelAnim` 은 동작이 바뀔 때만 부름.
22. **옮겨진 명령** — `dis.setPIPScene` 은 0.10.7 부터 오류. `can.setPIPScene` · `can.offPIPScene`.
23. **허락 없이 컴퓨터를 조종함** — `jaw.compClick` · `jaw.compHold` · `jaw.moveCs` 는 먼저 `jaw.getInputPermit();` 을 부르고 `jaw.hasInputPermit` 이 1 이어야 함. EXE 에서만.

---

## 4. 뼈대 예제 — 2D (DisPlayer + colliders)

이 그대로 `main.jb` 에 넣으면 돌아갑니다 (0.10.10 로 검사함).

```jb
Use jawbreaker call jaw;
Use DisPlayer call dis;
Use colliders call col;
// 2D 뼈대: ← → 로 판을 움직여 공을 계속 튕기기 (튕길 때마다 1 점 · 놓치면 0 점부터)
var int call score = 0;
var float call lastVy = 0;
func drop(){   // 공을 위쪽 아무 데나 멈춘 채로 다시 놓음 (속도도 0 으로)
    col.setVelocity("ball", [0, 0]);
    obj.ball.Xpos = jaw.random(-300, 300);
    obj.ball.Ypos = 300;
    lastVy = 0;
}
run{
    dis.setDisplay();
    dis.setResol(720);
    dis.setupObject();
    dis.setDisplayColor("#1d2230");
    dis.disableScreenScale();
    dis.setObject([0, -300], "pad", [160, 24], "#4de2b4");
    col.setCollider([0, -300], [160, 24], "pad", 0, false);
    col.setAnchor("pad", true);   // 판은 벽: 공이 튕겨 나가고 판은 떨어지지 않음
    dis.setObjCyl([0, 300], "ball", 20, "#ff5d8f");
    col.setCollider([0, 300], [40, 40], "ball", 0.9, true);
    dis.setText([0, 320], "점수 0", "score", 28, false, "#ffffff");
    loop{
        if [jaw.isKeyInput("left")]{ obj.pad.Xpos -= 8; }
        if [jaw.isKeyInput("right")]{ obj.pad.Xpos += 8; }
        if [lastVy < 0] and [obj.ball.Yvel > 0] and [obj.ball.Ypos < -200]{   // 방금 판에 튕김 (아래로 가다가 위로)
            score += 1;
            col.setVelocity("ball", [jaw.random(-150, 150), 950]);
        }
        if [obj.ball.Ypos < -380]{   // 놓침: 판 아래로 떨어짐
            score = 0;
            drop();
        }
        lastVy = obj.ball.Yvel;
        obj.score.Text = "점수 " + score;
        dis.waitF(1);
    }
}
```

## 5. 뼈대 예제 — 3D (obJector + jook + GLManager)

```jb
Use jawbreaker call jaw;
Use obJector call oje;
Use jook call jook;
Use GLManager call glm;
// 3D 뼈대: 바닥 위에 상자를 쌓고 Space 로 공을 던짐 (GPU 그리기 켬)
run{
    glm.setGL();
    oje.setDisplay();
    oje.setResol(720);
    oje.setupObject();
    oje.setDisplayColor("#20242c");
    oje.setLight([-0.5, 1, 0.4], 1);
    oje.setCamera([0, 5, 14], [0, 1, 0]);
    oje.setCube([0, -0.5, 0], [20, 1, 20], "floor", "#3a3f4b");
    jook.setBox([0, -0.5, 0], [20, 1, 20], "floor", 0, false);
    jook.setAnchor("floor", true);
    var int call k = 0;
    loop [k < 3]{
        oje.setCube([0, 0.5 + k, 0], [1, 1, 1], "c" + k, "#ffd166");
        jook.setBox([0, 0.5 + k, 0], [1, 1, 1], "c" + k, 0.2, true);
        k = k + 1;
    }
    oje.setSphere([-6, 1, 0], [1.2, 1.2, 1.2], "ball", "#ff5d8f");
    jook.setBall([-6, 1, 0], 0.6, "ball", 0.5, true);
    loop{
        if [jaw.isKeyInput("space")]{ jook.setVelocity("ball", [12, 3, 0]); }
        oje.waitF(1);
    }
}
```

- `glm.setGL();` 은 3D 를 GPU 로 그림 (EXE = OpenGL 3.3 · HTML · APK = WebGL2). 지원하지 않는 곳에서는 저절로 원래 그리기. 빼도 같은 게임이 돌아가지만 18 번의 효과는 보이지 않음.

### 동작이 있는 캐릭터 (glTF)

뼈가 든 `.glb` · `.gltf` 모델이 필요합니다. 여기 쓴 동작 이름 (`Idle` · `Walk`) 은 `examples/walker/models/hero.glb` 의 것입니다. 자기 파일의 이름으로 바꾸십시오.

```jb
Use jawbreaker call jaw;
Use obJector call oje;
Use GLManager call glm;
Use optix call opx;

run{
    float x = 0;
    string now = "";
    string want = "Idle";
    glm.setGL();
    oje.setDisplay();
    oje.setupObject();
    oje.setDisplayColor("#8fb4d8");
    oje.setLight([-0.5, 0.9, 0.6], 0.9);
    oje.setCamera([0, 1.6, 5], [0, 0.9, 0]);
    oje.setCube([0, -0.1, 0], [20, 0.2, 20], "floor", "#6f8f5a");
    oje.setModel([0, 0, 0], [1, 1, 1], "hero", "models/hero.glb");
    opx.setQuality(2);
    loop{
        want = "Idle";
        if [jaw.isKeyInput("right")]{ x += 0.03; want = "Walk"; oje.setRotation("hero", [0, 90, 0]); }
        if [jaw.isKeyInput("left")]{ x -= 0.03; want = "Walk"; oje.setRotation("hero", [0, -90, 0]); }
        if [want != now]{
            oje.playModelAnim("hero", want, 1) for 200;
            now = want;
        }
        oje.setModelPos("hero", [x, 0, 0]);
        oje.waitF(1);
    }
}
```

- 보기 · 들기 · 뻗기: `oje.setBoneLook` 고개 돌리기 · `oje.setBoneChild` 손에 물건 (부를 때의 간격이 그대로 남으니 먼저 손 자리에 놓을 것) · `oje.setBoneIK` 손 · 발을 한 점으로 · `oje.setFootIK` 울퉁불퉁한 땅에 발 붙이기.

---

## 6. 내장 라이브러리 한눈에

| 라이브러리 | Use 줄 (별칭은 자유) | 하는 일 | 부모 |
|---|---|---|---|
| jawbreaker | `Use jawbreaker call jaw;` | 기본 · 문법 · 수학 · 문자열 · JSON · JWST · 시간 · 키 입력 | — |
| DisPlayer | `Use DisPlayer call dis;` | 2D 화면 · 오브젝트 · 글자 · 이동 | — |
| obJector | `Use obJector call oje;` | 3D 화면 · 큐브 · 구 · 모델 (.obj · 뼈가 든 glTF · STL · PLY) · 빛 · 카메라 · 화면 효과 | — (DisPlayer 의 형제) |
| colliders | `Use colliders call col;` | 2D 물리 · 충돌 · 속도 · 중력 · 머티리얼 | DisPlayer |
| Canvas | `Use Canvas call can;` | 마우스 · 터치 · 버튼 · 장면 | DisPlayer / obJector |
| Magellan | `Use Magellan call mag;` | 그림 · 텍스쳐 · 소리 · 모델 파일 불러오기 | DisPlayer / obJector |
| soundMaster | `Use soundMaster call sou;` | 스피커 · 효과음 · 공간 음향 | Magellan |
| SeongBin | `Use SeongBin call seo;` | 2D 카메라 | Canvas |
| YunMint | `Use YunMint call yun;` | 3D 카메라 | obJector |
| jook | `Use jook call jook;` | 3D 물리 (상자 · 공 · 회전 · 머티리얼 · 아케이드) | obJector |
| Terra | `Use Terra call tra;` | 지형 · 오픈 월드 · 바다 · 호수 · 구름 · 식물 (0.10.1) | obJector → jook |
| optix | `Use optix call opx;` | 빛 · 그림자 · 재질 · 반사 · 유리 · 금속 (0.10.1) · 2D 는 빛 · 불꽃 · 섞기 · 블룸 | obJector 또는 DisPlayer |
| wakppuBall | `Use wakppuBall call wak;` | 말랑한 몸 · 부서짐 · 소성 변형 | DisPlayer / obJector |
| Fluwery | `Use Fluwery call fl;` | 3D 액체 (높이장 · 입자 · 보이기만) | jook (obJector → jook) |
| SteamFunk | `Use SteamFunk call sf;` | 기체 · 연기 · 바람 | DisPlayer / obJector |
| GLManager | `Use GLManager call glm;` | GPU 3D 그리기 (0.9.7) | — |
| Zerver | `Use Zerver call zer;` | 네트워크 · 서버 · 웹 API | — |
| Store | `Use Store call db;` | 저장소 (키 · 값) | — |
| Neuron | `Use Neuron call nn;` | 머신러닝 · 데이터 추정 · 회귀와 추론 통계 (CSV · 검증 · 교차 검증 · 예측 구간 · 지표 · 계수 · p · 묶음 · 시간 나누기 · 중요도 · 0.11.1) | — |
| NeuronPlus | `Use NeuronPlus call nup;` | 언어 분석 · 글을 JWST 소켓 (항목 → 문장 → 어절) 으로 나누고 말 · 바탕꼴 칸을 더함 (0.11.1) | — |
| NeuronPP | `Use NeuronPP call npp;` | 문장 만들기 · 영어 글을 읽혀 새 문장을 만들고 동사 하나 + 낱말 둘로 문장을 엮음 (0.11.1) | — |
| advMath | `Use advMath call avM;` | 렌더리스 복소좌표계: 점 · 사상 · 격자 (프랙털) · 다항식의 근 · 복소 함수 (0.11.1) | |
| Locmitt | `Use Locmitt call lm;` | 같이 하기 (LAN · 코드) | — |
| KefRame | `Use KefRame call kef;` | 키프레임 · 애니메이션 · 뼈 (0.9.8) | wakppuBall |
| PageJaw | `Use PageJaw call pj;` | 스크롤 웹페이지 (0.10.0a) | — |

---

## 7. 최근 판에서 생긴 것 (0.9.6 ~ 0.11.1 · 전부는 패치노트)

- **0.11.1**: `Neuron` — 머신러닝 · 연구용 데이터 추정 (`nn.setModel` · `addData` · `loadCsv` · `train` · `setValidation` · `setEarlyStop` · `crossValidate … as` · `setEnsemble` · `predictInterval … as` · `metric` · `predict … as` · `predictCsv` · `exportModel` / `importModel` · 회귀 `setRegression` · `summary … as` · `coef` · `optimum … as` · `setRobust` · 나누기 `setSplit("m", "group")` · `setGroup` · `importance … as` · 부록 참고).
- **0.11.1**: `NeuronPlus` — 언어 분석 (`nup.split("t", 글)` · `addSplit` · `splitFile(csv, 열, 새 파일)` · `mark("t", "lang, base"[, "again"])` · `markFile(파일, 새 파일, 단계)` · `addWord("낱말, …")` · 식 `nup.lang(글)` → `"en"` · 모르면 `""`). 어절마다 칸: `w` 낱말 · `p`/`e` 앞/뒤 부호 · `l` 말 (문장에) · `b` 바탕꼴 (`w` 와 다를 때만) → `jaw.readJWST("t/1/2/3/w") as w;` 로 읽음 · `b` 는 없을 수 있으니 `jaw.hasJWST` 로 먼저 봄 · 어절을 도는 것은 `jaw.nextJWST` · **낱말 종류 배우기**: `setWordModel("m", "en")` → `loadWords("m", "words.jwst")` (`#음식{ {w:sushi} }` — `#이름` = 종류 · `-` = 어느 것도 아님) → `addTexts("m", "글.jwst")` (또는 `("m", "a.csv", "열")`) → `train("m")` → 값 `kindOf("m", "ramen")` · `kind("m", "t/1/1/4")` (문장 속 · 뜻이 둘인 낱말) → 종류 이름, 자신이 없으면 `""` · `markKind("m", "t"[, "낱말, …"])` 은 칸 `k` · `kp` 를 적음. 낱말 목록만으로는 배울 수 없음 (`addTexts` 필수 · 낱말 20만 개 넘게 권함). `addWords` · `dropWords` · `saveWords` · `contextOnly` · `askWords("m", "ask.jwst", 30)` (되물음) · `exportModel("m", "m.jbnup")` / `importModel("m.jbnup", "m")` (`Neuron` 과 달리 파일 이름을 줌) · 값 `metric("m", "accuracy")` · `explain` · `nearWords` · `mixedWords` · `setNames("word=단어, …")` · `setCell("m", "이름")`
- **0.11.1**: `NeuronPP` — 문장 만들기 (영어만): `npp.setWriter("m", "en")` · `npp.addTexts("m", "a.csv", "text")` (또는 `.jwst` 파일 · JWST 문서 id — 열 없이) · `npp.addText("m", 글)` · `npp.train("m")` · 식 `npp.compose("m", 동사, 주어 낱말, 낱말[, 동사, 낱말, 낱말 …])` → string (4 묶음까지 · 동사 꼴과 끼우는 말은 모델이 고름 · 그 동사가 글에 없으면 `""`) · 식 `npp.write("m")` · `npp.writeFrom("m", 글)` → string · `npp.nextWords("m", 글, n)` → list · `npp.isCopy("m", 글)` → bit · `npp.metric("m", "perplexity"｜"known"｜"sentences"｜"tokens"｜"vocab"｜"classes")` → float · 명령 `setTense("m", "past"｜"present"｜"any")` · `setLinks("m", "and, but")` · `setFill("m", 0~3)` · `setFree("m", 0｜1)` · `like("m", 새 낱말, 아는 낱말)` · `setLength("m", 최소, 최대)` · `setWild("m", 0.1~3)` · `setBlock("m", "낱말, …")` · `setCopy` · `setSeed` · `writeDoc("m", "id", n)` · `exportModel("m", "m.jbnpp")` · `importModel("m.jbnpp", "m")` · train 앞에 `setOrder(1~3)` · `setVocab` · `setGlue` · `Use NeuronPlus` 없이도 됨 · 값을 돌려주는 것은 `as` 없이 식으로 씀
- **0.11.1**: `jaw.readLine("> ") as ("s");` — 디버그 창 (콘솔) 에서 한 줄 받기 (엔터까지 기다림 · 끝 · 창 없음 · 웹 = `""` · EXE 는 `jdh build exe --console`) · `npp.compose("m", "?", "chef", "steak")` 동사 자리의 `"?"` = 낱말에 어울리는 동사를 모델이 고름 · `npp.composeWords("m", "chef steak kitchen")` 낱말 2 ~ 4 개 (빈칸 · 쉼표) → 문장 (동사가 있으면 그것을, 없으면 고름 · 셋째 낱말 앞에 전치사 · 못 만들면 `""`)
- **0.11.1**: `npp.setVariety("m", 0.7);` — 같은 낱말로도 다른 문장 (`compose` · `composeWords`): 0 = 늘 가장 그럴듯한 문장 (기본) ~ 1 = 많이 다르게 · 고르는 동사와 끼우는 말이 달라지고 바로 앞에 낸 문장 8 개는 빼고 뽑음 · 동사를 적어 주면 한두 가지뿐 · `npp.setSeed` 를 주면 차례가 같음
- **0.11.1**: `NeuronPlus` 주어 · 동사 · 목적어 (영어만 · 배우지 않음 — 낱말 표와 규칙): 식 `nup.subject(글[, 절])` · `nup.verb(글[, 절])` · `nup.object(글[, 절])` → string (없으면 `""` · 명령문의 주어는 `"(you)"`) · `nup.clauseCount(글)` → int · `nup.part(글, "이름"[, 절])` → string — 이름: `"base"` 동사의 바탕꼴 (went → go) · `"type"` (`statement` / `question` / `command` / `exists`) · `"neg"` · `"passive"` (`"1"` / `"0"`) · `"doer"` / `"target"` (수동문이면 뒤집음) · `"to"` 받는 이 · `"is"` be 뒤의 말 · `"verb2"` · `"object2"` (want to eat pizza) · `"aux"` · `"subjectAll"` · `"objectAll"` · `"says"` · 전치사 (`"in"` · `"with"` …) · `"all"` · 명령 `nup.addVerbs("zap, teleport");` · `nup.addAdjectives("cursed");` · 절 번호는 1 부터 (`and` · `because` · `I think …` 로 나뉨) · 게임 명령 해석: `if [nup.part(s, "type") == "command" and nup.part(s, "base") == "open" and nup.object(s) == "door"]`
- **0.11.1 행렬 · 동적 함수**: 행렬 번호가 **0 부터** (`m[0, 0]`) · 행렬 계산 `a + b` · `a * b` (행렬 곱) · `a * 2` · `a ** k` · `a @* b` (성분끼리) · `^a` (전치) · `revMatrix(a)` · `determinant(a)` · 실행 중에 크기를 정하는 행렬 `var matrix[0, 0] call m;` + `jaw.setMatrixRow(n, "m");` · `jaw.setMatrixColumn(n, "m");` · 동적 함수 `var dynFunc call f(float a, int c);` → `f = a * 2 + c;` → `f(1, 2)` · `f()`.
- **0.11.1 고윳값**: `eigenValues(m)` (실수 대칭 행렬 · 작은 것부터 · `matrix[1, n]`) · `eigenVector(m)` (k 열 = k 번째 고윳값의 고유벡터 · 길이 1 · 가장 큰 성분이 양수) · `isSymmetric(m)` — 대칭이 아니면 실행 오류 (`(m + ^m) / 2`).
- **0.11.1 비대칭 고윳값 · advMath**: `compEigenValues(m)` → comp 리스트 (아무 실수 정사각 행렬) · `compEigenVector(m, k)` (k 는 1 부터). `Use advMath call avM;` → `avM.setCompCoord("p");` 렌더리스 복소평면 (화면 없이 계산만 · 아이디로 부름 · 평면 명령 · 값의 첫 값 = 아이디 · `removeCompCoord` · `hasPoint` · **그래프 시각화는 하위 기능 Graphite** (`Use Graphite call gph;` · advMath 와 같은 파일에 같이 Use · 아래 명령은 `gph.` 로): 창으로 보기 `setGrid("p", 간격)` (100 픽셀 = 간격 하나 · 5 간격마다 굵은 선) · `showCompCoord("p")` · `hideCompCoord("p")` · 검은 바탕 · 흰 축 · `setGridAxis("p", 가로, 세로)` · `setZoom("p", 배율)` (줄이면 눈금이 성기게) · 벡터 `setVector([x1, y1], [x2, y2], "id", "p", 색?)` (평면 id 가 넷째 · 색 생략 가능) · `removeVector` · `clearVectors` · `hasVector` · `vectorCount` · `zoom` · 함수 그래프 `setFuncDisplayed("p", axisY=f(x, a, b))` (x = 가로축 · func · dynFunc · 식 · 불연속과 정의 안 되는 곳은 끊음 · 부를 때 · setZoom · setGrid 때마다 그 배율로 계산 · 끝난 함수 안에서 만든 그래프는 예전 점 그대로) · `clearFuncs` · `funcCount` · 도메인 컬러링 `gph.setDomainColor("p", axisZ=f(z))` (z = 평면의 comp · 색 = 편각 · 밝기 띠 = |w| 가 2 배마다 · 셋째 = 칸 픽셀 1 ~ 16 · 줌 · 눈금이 바뀌면 다시) · `clearDomainColor` · `domainColorAt("p", z)` → "#rrggbb" · (여기까지 gph) · 연속 판별 `isContinuous(axisY=f(x), x0)` (이름 붙은 값 `axisY=` 는 이 둘과 lim 에서만) · 식 `formula(식)` · 다항식 계수 `coefs(식)`. **미분 · 극한** (Use 없이): `dfc(f(x, a))` = 지금 x 에서 미분한 값 (식 그대로 미분 · `var dynFunc call d(float x) = dfc(f(x));` 로 함수 · 차수 `dfc(f(x), 2)` · 펼칠 수 있는 것: 사칙 · ** · 수학 함수 · returnVal 한 줄 함수 · dynFunc — 아니면 오류) · `lim(f(x), x = 0)` · `lim(f(x), x = inf, -inf)` (inf · -inf 그대로 씀 · 두 방향 · 왼쪽 오른쪽이 다르면 오류 · 다항식 · 유리식 · 넣어 보기 · 로피탈 · x = 1/t 로 식으로 정확히 (double 끝자리) · ∞ − ∞ 도 식으로 (로그 합치기 · √ 켤레 · 통분 · 가장 큰 항으로 묶음) · 식으로 안 되는 것만 리처드슨 외삽 수치) — DisPlayer 없이 · 바뀔 때만 다시 그림): 점 `setPoint` · `mapPoints` · `rotatePoints` · `mobiusPoints` · `point` · `dist` · `angle`, 격자 `setField` · `fillField` (`poly` · `mandelbrot` · `julia` · `newton` …) · `fieldAt` · `fieldCount` · `exportField`, `roots([계수])` · `conj` · `arg` · `exp` · `log` · `sqrt` · `polar`. 복소수가 든 한 줄 `[1, 2i]` 은 리스트.
- **0.11.1 수학 (Use 없이)**: `rt(x, n)` n 제곱근 (음수의 홀수 제곱근은 실수 · dfc · lim 에서도) · `solve(f(x), x = 1)` (뉴턴) · `solve(f(x), x = a, b)` (구간 · 부호가 달라야) → f(x) = 0 인 x (끝자리까지 · 근이 없으면 오류) · 행렬 `A \ b` 연립방정식 (b 는 matrix[n, k] · 정사각 = 정확히 · 행이 더 많으면 최소제곱 · 특이하면 오류) — 숫자끼리 `\` 는 오류. · `taylor(f(x), x = c, n)` 테일러 다항식 (값은 지금 x · 식은 `avM.formula`) · `tagn(f(x), x = c)` 접선 · `tagnVal(f(x), x = c)` 접선 기울기 (c 를 빼면 지금 x) · `ode(f(t, y), t = t0, t1, y = y0)` 미분방정식의 y(끝) · `odeSystem([식…], 변수 = 처음 값 …, t = t0, t1, 칸)` 연립 → `[[t, y1, …], …]` (Dormand–Prince 적응 걸음 · 약 1e-13 · 숫자에 1e-12 같은 지수 표기는 못 씀) · 행렬 분해 `luOf(a)` → `d["L"]` `d["U"]` `d["P"]` (P a = L U) · `qrOf(a)` → Q · R · `svdOf(a)` → U · S · V · `rank(a)` · `cond(a)` · `pinv(a)` · `itg(f(x), x = a, b)` 정적분 (끝에 inf · -inf · 끝에서 무한대여도 · 구간 안의 점프 · 꺾임 · 0/0 에서 나눔 · 발산은 오류) · 부정적분 `itg(f(x))` (식 · `var dynFunc call F(float x) = itg(…)` · `avM.formula` · 식으로 된 부정적분이 없으면 오류) · `itg(f(x), x = a)` = ∫[a, x] (없으면 숫자로) · 복소 경로 적분 `itg(f(z), z = 0, 1 + 1i)` · `z = [점, …]` · `z = circle(중심, 반지름[, -1])` · `z = arc(중심, 반지름, 시작각, 끝각)` · `z = g(t), t = 시작, 끝` (아무 곡선) → comp (다항식 · 1/z² · avM.exp(일차식) 처럼 한 값 부정적분이 있으면 식으로 정확히) (z 는 그 식의 comp 변수 · 경로 위의 극은 오류) · `avM.residue(f(z), z = p)` 유수 → comp · `avM.countZeros(f(z), z = circle(0, 2))` 닫힌 경로 안의 (영점 − 극) 수 → int · `gph.setPath("p", "id", z = 경로, 색)` 경로 그림 (화살표 = 방향 · 직선은 `z = [시작, 끝]`) · `area(f(x), x = a, b)` 넓이 (아래쪽도 +) · `area(f(x), g(x), x = a, b)` 두 곡선 사이 · `area(f(x), g(x))` 둘러싼 넓이 (교점 자동)
- **0.11.1 여러 변수 · 합 · 특수함수 (Use 없이)**: 편미분 `dfc(f(x, y), y)` · `dfc(f, y, 2)` (둘째 값 = float 변수 이름) · `grad(f, x, y)` → `[∂f/∂x, ∂f/∂y]` · 다중 적분 `itg(f, x = 0, 1, y = 0, x)` (바깥 변수부터 · 안쪽 끝에 바깥 변수 · 삼중까지 · inf 도) · `itg(x * y, y = 0, 1)` · `minimize(f(x), x = 1)` (시작값에서 내려감) · `minimize(f(x), x = 0, 4)` (구간에서 가장 낮은 곳) · `maximize(…)` → 그 x (float · 값은 f 에 넣어 구함) · `critPoints(f(x), x = -3, 3)` → `[[x, f(x), 종류], …]` (-1 최소 · 1 최대 · 0 변곡점) — 변수 하나만 · `sum(1 / n ** 2, n = 1, inf)` · `prod(…, n = 1, 10)` (끝에 inf · 발산은 오류 · 복소수 항이면 comp) · `sinh cosh tanh asinh acosh atanh gamma lnGamma digamma polygamma(n, x) erf erfc` (계승 n! = `gamma(n + 1)`) · `sin cos tan sinRad cosRad tanRad sinh cosh tanh ln sqrt` 는 comp 를 받으면 comp
- **0.11.1 복소수 · 끝없는 int**: `var comp call a;` → `a = 3 + 4i;` (숫자 뒤 `i` = 허수) · `a.rl` · `a.im` (double · 한 부분만 대입 가능) · `+ - * / **` · `==` · `abs(a)` · 출력 `3+4i`. 보통 `int` 는 32비트 그대로이고 `jaw.setInfinite("n");` 로 고른 int 변수만 자릿수 제한 없음 (`+ - * / %` · 비교 · `**` 는 float 이라 큰 거듭제곱은 `*` 로).
- **0.11.1 256비트 실수 quatro**: `var quatro call q = 1 / 3;` → 71자리 (IEEE binary256 · double 의 위 호환). q 가 든 식은 숫자까지 256비트로 읽음. `+ - * / % **` · 비교 · `sqrt ln log sin cos tan asin acos atan pow rt abs` (정확히 반올림 / 마지막 자리까지). `floor ceil round` → int. `var data call d = q;` = 32바이트 (큰 끝부터), `var quatro call r = d;` 로 되돌림. float 에 넣으면 double 로 반올림, int 에는 직접 못 넣음. `&&` `||` `!` 안 됨. quatro 를 쓰는 함수는 컴파일되지 않음. `avM.setQuatroMode();` (advMath · 되돌릴 수 없음) 이후 `solve lim dfc taylor tagn tagnVal ode odeSystem A \ b` 가 256비트로 계산하고 quatro 를 돌려줌. 행렬 · comp 도 256비트 그림자를 들고 다님 (+ - * / ** @* ^ revMatrix · determinant → quatro · 대칭 eigenValues · eigenVector · A \ b · comp 사칙 · ** · abs) — 성분은 `var quatro call v = m[0, 0];` · `z.rl` 로 꺼냄 (출력은 6자리 그대로 · luOf · qrOf · svdOf · rank · cond (→ quatro) · pinv 도 256비트 · 비대칭 compEigen* · advMath 복소 함수 (conj exp log sqrt arg polar roots) · lim 의 숫자 어림 · taylor 멱급수 · avM.coefs 도 256비트). 순간의 극정밀용 (느림).
- **0.10.12**: 둘째 ~ 넷째 게임패드의 값 `jaw.pad2.LX` · `jaw.pad3.on` … · 둘째 패드 진동 `jaw.padRumble(0.6, 2) for 200;` · 콘솔용 빌드 `jdh build deck` (스팀 덱) · `jdh build switch` (스위치 홈브루) · `jdh build port --console switch|xbox|ps` (정식 이식용 소스 묶음)
- **0.10.12**: 게임패드 — `jaw.isPadInput("a")` (둘째 패드 `jaw.isPadInput("a", 2)`) · 스틱 `jaw.pad.LX` · `LY` · `RX` · `RY` (-1 ~ 1 · 위와 오른쪽이 +) · 방아쇠 `jaw.pad.LT` · `RT` (0 ~ 1) · 연결됨 `jaw.pad.on` · `jaw.padRumble(0.6) for 200;` · 버튼 이름 `a b x y lb rb lt rt up down left right start back ls rs` 만 됨 · 게임패드가 없는 사람도 있으니 키보드 입력도 같이 둠.
- **0.10.12**: `jdh build aab` 구글 플레이에 올리는 `.aab` (옵션은 `jdh build apk` 와 같음) · Android 앱은 API 36 대상
- **0.10.11**: 동영상은 `dis.` · `oje.` 로도 — `oje.setVideoPlayer([x, y, z], [가로, 세로], "id", "v", 시작 ms, 끝 ms, 볼륨);` = 3D 공간의 판 · `oje.setVideoPlayer("tv_5", "v", 시작 ms, 끝 ms, 볼륨);` = 면 (또는 모델) 에 입힘 (면 id 로 제어 · `videoOff` 는 영상만 벗김) · 오브젝트의 색조 · 채도 · 명도: `dis.setObjHue("id", 120);` `dis.setObjSat("id", 0.5);` `dis.setObjBright("id", 1.3);` (`oje.` 도 · 끝에 `"set"` = 그 값으로 · `for ms`) · 2D 회전축: `dis.setObjPivot("id", [-50, 0]);` = 가운데에서 잰 px 자리를 축으로 돎 (`[0, 0]` = 가운데 · 무게 중심은 그대로)
- **0.10.10**: `i++;` `i--;` `++i;` `--i;` 는 한 문장으로만 (값 안에서는 안 됨) · 동영상 `mag.importFile("a.mp4") save as ("v");` → `can.setVideoPlayer([x, y], [w, h], "id", "v", 시작 ms, 끝 ms (0 = 끝까지), 볼륨 0~255, "hold"|"off"|"loop");` · `can.videoOff/videoPause/videoSeek/videoVol/videoLoop` · `can.video.id.time/length/done` · 2D 에서도 optix (`opx.setLight([x, y], 세기, "#색")` · `setSpark` · `setObjGlow` · `setBloom` …) · 잔상 `opx.setObjAfI("id", true, 0.6, 0.4, 40);` (진하기 · 남는 초 · 간격 픽셀 · 2D · 3D) · 복제본에서만 도는 run `run belongObj("id") isCloned { … }` · 복제본의 `var private` 는 복제한 순간 원본의 값을 이어받음.
- **0.10.9**: 뼈 IK (`oje.setBoneIK("id", "Hand_R", [x, y, z]) for 200;` · 셋째 값은 오브젝트 id 도 됨 · 넷째 = 굽힐 뼈 수 · `oje.setIKBend("id", "Foot_L", [0, 0, 1]);` · `oje.setFootIK("id", ["Foot_L", "Foot_R"], 0.5);` · `oje.isIKReached("id", "Hand_R")`) · glTF 뼈를 키프레임으로 (`"hero.Head"` 를 KefRame 부위로 · `kef.setPointMovement` 종류 5 = 손 · 발이 갈 점 · `oje.playModelAnim("id", "", 0);` = 기본 자세) · 화면 효과 (`oje.setAntiAliasing(2);` · `oje.setFocus("hero", 1);` · `oje.setMotionBlur(0.5);` · `opx.setGodRay(1);`).
- **0.10.8**: 뼈가 든 glTF 캐릭터 — `oje.playModelAnim("id", "Run", 1) for 200;` (섞으며 전환) · `oje.stopModelAnim("id");` · `oje.setModelAnimSpeed("id", 1.5);` · `oje.setAnimLayer("id", "Spine", "Shoot");` · `oje.setBoneChild("id", "Hand_R") as ("sword");` · `oje.setBoneLook("id", "Head", [x, y, z]);` · `obj.id.anim` · `obj.id.animEnd` (예제 `examples/walker`) · 그림자 — `opx.setShadowLevel(3);` (1 ~ 3 · 거리별 세 장 · 번짐) · `opx.setLightShadow(1);` (가까운 점광 · 원뿔 빛 4 개) · 검수한 프로젝트 잠그기 `jdh lock` · `jdh verify` (바뀌면 run · build 거절 · 잠긴 프로젝트에서는 `py.exec` · `js.exec` 금지) · 물 모습 (`tra.setQuality(3);` · `tra.setWaterPattern("sea", 1, 2, 1);` · `tra.isColSoaked("id")`) · 셰이더 파일 (`oje.setShader("shaders/gray.glsl");`) · 알림 (`jaw.setAlert("글");` · `jaw.setAlert("글") for ms;` · `jaw.clearAlert();`) · 허락받은 컴퓨터 입력 조종 (`jaw.getInputPermit();` · `jaw.compClick("ctrl, a");` · `jaw.moveCs([x, y]) for 500;` · EXE 만).
- **0.10.7**: 고퀄리티 3D (`opx.setQuality(3);` 한 줄 · `opx.setMaterial("id", 금속, 거칠기);` · `opx.setMaterialMap("id", "normal", "n.png");` · `opx.setEnvMap("sky.hdr");` · `opx.setReflectZone([중심], [크기], "id");`) · 3D 구름 (`tra.setCloud` 뒤에 `tra.setUltCloud(1);` · 그림 대신 `"cloud.glb"` 모델도 됨) · 장면 상자는 `can.setPIPScene` 으로 옮김 (`dis.` 은 오류) · `oje.setLight` 방향 = 빛이 오는 쪽 (위에서 비추려면 y 를 양수로).
- **0.10.6**: `jdh build apk --html 페이지.html [--editor]` HTML 한 장을 안드로이드 앱으로 · `jaw.saveExFile` 이 HTML · APK 에서 docx · xlsx 를 받음 · Terra 높이 명령이 다른 run 을 멈추지 않음.
- **0.10.5**: 입력 칸 (`can.setInputBox([x, y], [w, h], "id", "안내 글", "#202020");` · 내용 `can.input.id.text` · Enter 뒤 `can.input.id.done` 이 1 · `can.setInputMode("id", "number");`) · 바깥 파일 (`jaw.openExFile("png|jpg") as ("v");` · `jaw.saveExFile(v, "png");` · `jaw.updateExFile(v);`) · 표 (`dis.setGraph` · `dis.setGphCont`) · 부채꼴 (`dis.setObjFan`) · `dis.saveAsSvg("id", "out.svg");` · `isCollided` · `collidedObjId` 가 지난 프레임 전체를 봄.
- **0.10.4**: 클래스 (`jaw.setClass("ai");` · `run belongClass("ai"){ }` · `jaw.hookClass("ai") to ("enemy");` 오브젝트마다 하나 · `jaw.runClass("ai");` 부분 run 을 한 번씩) · `can.setPIPScene("장면", [x, y], [w, h])` 2D 화면의 상자 안에 다른 장면 (3D 도) · 컴파일된 코드에서 `obj.id.Xpos` 등 읽기가 빨라짐.
- **0.10.3**: 오픈 월드 (`tra.setWorld` · `tra.setWorldNoise`) · 바다 · 호수 (`tra.setSea` · `tra.setLake`) · `jook.setFloat` · 구름 (`tra.setCloud`) · 점 안개 (`dis.setFog` · `oje.setFog`) · `jaw.transmittToOther`.
- **0.10.2**: 카메라 값 (`oje.CamYaw` …) · `oje.setExtrude` · 3D 글자 · 부모 · 자식 (`oje.setParentOf`) · 짧은 선언 (`int a = 5;`) · `ref(…)` 클로저 · `run belongObj("id"){ }` · `var private` · 줄임 명령 (`oje.setOC` = `oje.setObjColor`) · optix 빛 효과.
- **0.10.1**: `Terra` (지형) · `optix` (빛) · 사용자 형식 (`Type`) · 함수 값 · 익명 함수 · `returnVal(값)` · 이름 있는 run (`run call 이름{ }` · `jaw.breakRun` …) · `jaw.setFps`.
- **0.10.0b**: 복합 대입 `k += 1;` (`-=` `*=` `/=` · 리스트 항목 · 행렬 성분 · 오브젝트 속성 · 문자열 이어 붙이기) · 횟수 반복 `loop [for (10)]{ }` · 컴파일러 1 · 2단계 (`jdh build exe · html · apk` 가 숫자만 쓰는 값 함수와 모든 `run{ }` · 함수 몸통을 C 로 · 결과는 같음 · `goTo` 가 있는 몸통 · `--debug` 는 실행기 · `--interp` = 끔).
- **0.10.0a**: `PageJaw` — 위에서 아래로 쌓는 스크롤 웹페이지 (`pj.addTitle` · `addText` · `addButton` · `addCanvas` …).
- **0.10.0**: `jaw.Lang` (접속한 사람의 언어) · 실시간 문법 검사.
- **0.9.8**: `KefRame` (키프레임 · 애니메이션 · 뼈 · `wakppuBall` 의 하위).
- **0.9.7**: `GLManager` — `glm.setGL();` 하나로 프로젝트 전체 3D 를 GPU 로 (깊이 버퍼 · 원근 보정 텍스쳐 · 안 되면 원래 그리기).
- **0.9.6b** (시범적 기능): `jook.groupizeObj("a", "b") as ("묶음");` · `jook.separateObj("묶음");` (여러 몸을 한 강체로) · `jook.obj.id.isTouched` · Fluwery 높이장 물방울 튐.
- **0.9.6a**: glTF (.gltf · .glb) · STL · PLY 모델 · 예제 `examples/arcade`.
- **0.9.6**: `col.obj.id.collidedObjId` · `collidedPointX/Y(/Z)` (닿은 상대 · 접점 · `.2` `.3` …) · `jook.setArcadePhysics();` · `fl.setMode("id", "height" | "particle" | "visual")` · `fl.setAutoSimplify(거리)`.

예제 프로젝트: 저장소 `examples/` (walker · shallows · materials · station · arcade · jook · slingshot · fluwery · steamfunk · wakppuBall · yunmint · octahedron · chat-* …).

---

# 부록 — 내장 설명서 전문 (한국어 · JawBreaker Dev. 와 같음)

부록 목차: jawbreaker · Zerver · Store · Neuron · NeuronPlus · NeuronPP · advMath · Graphite · Locmitt · DisPlayer · obJector · colliders · Canvas · Magellan · soundMaster · SeongBin · YunMint · jook · wakppuBall · Fluwery · SteamFunk · GLManager · KefRame · PageJaw · Terra · optix

## 부록 · jawbreaker

```jb
// jawbreaker — 기본 내장 라이브러리 (읽기 전용 설명서)
//
// ── 프로젝트 구조 ──────────────────────
//   프로젝트폴더/
//     project.jbs      최상위에 반드시 1개. 이 폴더가 프로젝트임을 표시
//     main.jb          코드 파일 (.jb)
//     lib/             라이브러리 파일(.jbl) · 사용자 라이브러리(.jbx) 모음
//       base.jbl       Lib id base;
//       greet.jbl      Lib id greet parent base;
//
// ── project.jbs 형식 ───────────────────
//   jbs 1              (첫 줄, 필수)
//   name = 이름
//   main = main.jb     ▶ 실행할 기본 파일
//   icon = art/icon.png  (선택) EXE · HTML · APK 빌드 아이콘 — 프로젝트 폴더 안의 PNG 또는 ICO
//                      없으면 icon.ico (EXE) · icon.png (HTML · APK) · 그것도 없으면 기본 아이콘
//
// ── 코드 파일 (.jb) ────────────────────
//   Use jawbreaker call jaw;     라이브러리 id 를 별칭으로 사용
//   var 형식 call 이름 = 값;     최상위에는 Use, var, func, run 만
//   var public 형식 call 이름;   프로젝트 전체(모든 .jb · .jbl)가 함께 쓰는 변수
//                                · 선언할 때 값은 못 넣음 → run 안에서 이름 = 값;
//                                · 다른 파일에서도 같은 선언을 쓰면 같은 변수 (형식은 같아야 함)
//   var private 형식 call 이름 = 값;   run 안에서만 · obj.id.이름 으로 못 읽음 (귀속된 오브젝트 코드의 숨은 변수)
//                                · 복제본에서는 복제한 순간 원본의 값에서 시작해 그 뒤로 따로 바뀜 (var private 만 · 다른 변수는 처음 값부터)
//                                · 그 run 에서 한 번만 선언 — 반복문 · goTo 로 이 줄이 다시 실행되면 오류
//   run{ ... }                   실행할 코드는 run 안에! 여러 개 쓰면 모두 동시에 실행
//   run setCore(n){ ... }        이 run 을 n 번 코어 (0 부터) 에 묶어 실행 — PC 코어 밖이면 로그를 남기고 자동 배정 · HTML · Lite 는 코어를 묶지 않음 (그냥 run)
//   run setMultiCore([a, b, …]){ ... }  이 run 을 고른 코어들 중에서만 실행 — PC 코어 밖 · 숫자가 아닌 번호는 로그와 함께 빼고 · 남은 게 없거나 목록에 -1 이 있으면 자동
//   run call 이름{ ... }         이 run 에 이름 (id) — jaw.breakRun · freezeRun · reviveRun · runState 로 고름 (setCore 와 같이: run call 이름 setCore(n){ … })
//                                · 이름이 없으면 파일 경로 + 몇 번째 run 인지로 만든 고정 id xxxx-xxxx-xxxx-xxxx (실행마다 같음 · jaw.runId())
//   run setVirtualCore(k){ ... }  이 run 을 가상 코어 k 에 등록 — jaw.setCoreShare 의 k 번 몫만큼 차례를 받음 (몫 밖의 번호 = 로그 + 등록 안 함) · 몫을 안 정하면 자동 (똑같이 번갈아) · HTML · Lite 는 그냥 run
//                                (최상위 var 는 공유 · wait 로 순서 맞추기 ·
//                                 한 run 에서 terminate/오류가 나면 전부 멈춤)
//   run belongObj("id"){ ... }  (0.10.2) 이 run 하나만 오브젝트에 귀속 — 그 id 오브젝트가 생길 때마다 그 오브젝트 기준으로 처음부터 따로 실행 · 뗄 수 없음 (지우면 멈추고 다시 만들면 처음부터)
//                                · 그 파일의 최상위 var · 이 run 의 var 는 오브젝트마다 따로 (obj.id.변수) · 나머지 run 은 처음에 한 번 · dis.BelongObj (파일 전체 귀속) 과 함께 못 씀 · run id = 이름.오브젝트id
//   run belongObj("id") isCloned { ... }   dis.cloneObj · oje.cloneObj 로 만든 복제본에서만 도는 run — "id" 를 복제할 때마다 그 복제본 기준으로 실행 · 원본에서는 돌지 않음 · 안의 "&" · obj. = 그 복제본
//                                · 복제본을 다시 복제해도 돎 · dis.BelongObj 로 귀속된 파일에서는 run isCloned { ... } 만 써도 됨 · isCloned 없는 run belongObj 는 원본에서만
//   수식어는 run 과 { 사이에 아무 순서로 여러 개: run call ai setCore(1) setVirtualCore(0) belongObj("enemy"){ … } — 같은 것 두 번 · setCore 와 setMultiCore 함께 = 오류
//   클래스 (실행자) (0.10.4) — 위치 · 형태가 없는 오브젝트 (고스트) · 장면에 매이지 않음 · 부품 run 들의 묶음
//   run belongClass("ai", "hp"){ ... }   이 run 을 클래스의 부품으로 (여러 클래스 가능) · 처음에는 돌지 않음 · run 안 맨 위 jaw.belongToClass("ai"); 도 같음
//   jaw.setClass("ai");                  클래스를 불러옴 — 부품 run 들이 바로 시작 · 이름당 하나 (두 번째는 무시) · 파일 변수는 클래스마다 따로 · 끄기는 run 단위 (jaw.terminateThis · breakRun)
//   jaw.hookClass("ai") to ("enemy");    클래스를 오브젝트에 후킹 — 오브젝트마다 따로 하나 (파일 변수도 따로 · id "&" (또는 "") · obj.Xpos = 그 오브젝트) · 그 오브젝트가 있을 때만 존재 (지우면 멈춤 · 다시 만들면 처음부터)
//   jaw.runClass("ai");                  부품 run 들을 함수 묶음처럼 지금 차례로 한 번씩 (이 run 안에서 · 끝나면 다음 줄)
//   run 안 맨 위: var private func 형식 이름(…){ … }  (0.10.2) 이 run 만 쓰는 함수 — 다른 run · 파일에서는 안 보임 · 같은 이름의 파일 함수보다 먼저 · if · loop · 파일 최상위에는 못 씀
//
// ── 명령어 (jaw.명령어 / 그냥 명령어 둘 다 가능) ──
//   print(값) / log(값)   디버그 로그에 출력
//   wait(ms)              ms 밀리초 대기
//   isKeyInput("키")      그 키를 누르고 있으면 1, 아니면 0  (bit · 식 안에서)
//   fileExists("경로")    프로젝트에 그 파일이 있으면 1, 없으면 0  (bit · 식 안에서)
//                         · 경로: 프로젝트 기준 (./ ../ 는 이 파일 기준) · 폴더를 쓰면 그 안에 파일이 있을 때 1
//                         · 이번 실행에서 genJson 으로 만든 파일도 · C 실행 파일: 실행한 폴더 기준
//                         · 예: if [jaw.fileExists("save/s.json")]{ jaw.loadJson("save/s.json", "sav"); }
//                         · 글자 "a"~"z" · 숫자 "0"~"9" · "space" "enter" "esc" "tab" "backspace"
//                           "up" "down" "left" "right" "shift" "ctrl" "alt" (대소문자 구분 없음)
//                         · 한글 입력 상태여도 자판 위치로 알아봄 ("a" = ㅁ 자리) · 짧게 눌러도 최소 1 프레임은 1
//                         · 화면(DisPlayer)이 열려 있으면 모든 키 · 화면 없이 실행 중이면
//                           편집기(글 쓰는 칸) 밖에서 누른 키만 (실행 버튼을 누른 뒤 바로 키를 누르면 됨)
//                         · keyClick / keyPush 로 누른 키 · can.bindInput 으로 키에 묶은 버튼도 1
//                         · 예: if [jaw.isKeyInput("right")]{ obj.p.Xpos = obj.p.Xpos + 4; }
//   isPadInput("버튼")    게임패드의 그 버튼을 누르고 있으면 1, 아니면 0  (bit · 식 안에서 · EXE · HTML · APK)
//                         · 버튼: "a" "b" "x" "y" "lb" "rb" "lt" "rt" "up" "down" "left" "right" "start" "back" "ls" "rs" (Xbox 자리 · ls rs = 스틱을 눌러 딸깍)
//                         · 둘째 패드 = isPadInput("a", 2) (1 ~ 4 · 안 적으면 첫째) · 짧게 눌러도 최소 1 프레임은 1
//                         · 스틱 jaw.pad.LX · LY · RX · RY (-1 ~ 1 · 오른쪽과 위가 +) · 방아쇠 jaw.pad.LT · RT (0 ~ 1) · 연결됨 jaw.pad.on (bit) — 첫째 패드의 값 · 둘째 ~ 넷째 패드는 jaw.pad2.LX · jaw.pad3.LX · jaw.pad4.on 처럼
//                         · 예: obj.p.Xpos = obj.p.Xpos + jaw.pad.LX * 5;  if [jaw.isPadInput("a")]{ jump(); }
//                         · HTML 은 브라우저 규칙 때문에 패드의 버튼을 한 번 눌러야 연결로 보임
//   keyClick("키")        그 키를 톡 누른 것처럼 (1 프레임 동안 isKeyInput 이 1)
//   keyPush("키")         그 키를 누른 채로 둔 것처럼 (keyRlse 할 때까지 1)
//   keyRlse("키")         keyPush · keyClick 으로 누른 키를 뗌 (실제 키는 손을 떼야 0)
//   padRumble(세기(, 패드)) for ms; 게임패드를 떨게 함 — 세기 0 ~ 1 · 패드 1 ~ 4 (안 적으면 첫째 · 예: jaw.padRumble(0.6, 2)) · for 를 안 적으면 200ms · 0 = 멈춤 · 진동이 없는 패드는 아무 일도 없음  예: jaw.padRumble(0.6) for 200;
//   terminate()           진행 중인 작업 전체 종료 (동시 실행 중인 run 도 모두)
//   terminateThis()       이 run{ } 하나만 끝냄 (함수 안에서 불러도 · 다른 run · 화면은 계속)
//   collectGarbage()      지금 정리: 지워진 오브젝트 · 화면 밖 오브젝트의 그리기 캐시 · 말랑한 몸 그리기 사본을 놓고 남는 메모리를 OS 에 돌려줌 (다음 그림 직전 · 다시 필요하면 그때 만듦)
//   sendto("경로")        프로젝트 안의 .jb 파일로 넘어감 — 지금 run 은 여기서 끝 (돌아오지 않음)
//                         · 다음 줄은 실행되지 않음 · 같은 파일의 다른 run{ } 은 그대로 · 화면 · 오브젝트 · 소리는 유지
//                         · 서로 계속 넘어가도 됨 (메뉴 → 게임 → 메뉴 …, 횟수 제한 없음)
//                         (프로젝트 최상위 기준, ./ ../ 는 현재 파일 기준, 경로는 따옴표 안의 상수여야 함)
//   setup("경로")         프로젝트 안의 .jb 파일을 같이 실행 (기다리지 않고 바로 다음 줄로)
//                         · 프로그램은 setup 한 파일까지 모두 끝나야 종료
//   deBug("경로") save as ("id");   setup 처럼 같이 실행 — 그 파일에서 오류가 나도 프로그램은 멈추지 않고 그 파일만 끝남
//                         · 오류는 id 에 남음: id.bugOn (났으면 1) · id.bugMsg (오류 글) · id.bugLine (줄) · id.bugFile (파일) · id.running (도는 중이면 1)
//                         · 로그에 ⚠ 디버그 'id' — 파일:줄 · id 는 영문 · 숫자 · _ 이름 · 같은 id 로 다시 하면 앞의 것은 멈춤
//   termDebug("id")       deBug 로 띄운 파일을 멈추고 그 항목을 지움 (그 뒤 id.… 는 0 · "")
//   breakRun("id")        그 id 의 run 을 멈춤 (다음 문장에서 끝 · 다시 돌지 않음)
//   freezeRun("id")       그 id 의 run 을 얼림 (그 자리에서 멈춤 · wait 남은 시간도 멈춤)
//   reviveRun("id")       얼린 run 을 되살림 (얼린 자리부터 이어서 · 멈춘 run 은 되살리지 않음)
//                         · "id" = 일반 코드의 run · "id.오브젝트" = 그 오브젝트에 귀속된 run (Use DisPlayer 가 있는 파일만)
//                         · 같은 id 의 run 이 여럿이면 모두 · 자기를 얼리면 다른 run 이 되살려야 함
//   runState("id")        값: 0 돎 · 1 얼림 · 2 끝남 (끊김 · 끝까지 감)
//   runId()               값: 지금 run 의 id (run call 이름 · 없으면 고정 16진수)
//   throw("메시지")        일부러 오류를 냄 — deBug 로 띄운 파일이면 그 id 에 남고, 아니면 보통 오류처럼 멈춤
//   goTo(줄)              그 줄의 문장으로 넘어가 거기서부터 계속 (줄 번호는 편집기 왼쪽 숫자)
//                         · 지금 블록이나 그 바깥 블록에 있는 문장으로만 (loop 를 빠져나가 앞으로 돌아가기 등)
//                         · 안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감 · 그 줄에서 시작하는 문장이어야 함
//                         · 예: 메뉴를 그리는 줄로 돌아가기 — goTo(42);   · C 변환은 줄 번호가 숫자 상수일 때만
//                         · 위아래 줄을 넣고 빼면 번호가 바뀌니 주의
//   break()               반복문 탈출 — 가장 안쪽 loop 를 빠져나감
//                         (loop 밖의 if 안이면 그 조건문을 빠져나감)
//   return()              반복문 처음으로 — 가장 안쪽 loop 의 조건 검사로 돌아감
//                         (loop 밖의 if 안이면 그 조건문 처음(조건 검사)으로)
//   returnVal(값)         값을 돌려주는 함수에서 그 값을 돌려주고 빠져나감 (아래 라이브러리 참고)
//   준말 (0.10.2): 10 글자 이상 명령은 첫 낱말 + 나머지 낱말 첫 글자로도 씀 — oje.setOC = oje.setObjColor · opx.setBM = opx.setBlendMode · jaw.setMC = jaw.setMaxCore (긴 이름도 그대로 됨 · 표: tools/abbr.json)
//
// ── 문법 ───────────────────────────────
//   var 형식 call 이름;          형식: int float string bit  (matrix · list 는 아래) · double = float 와 같음
//                                float 출력은 유효 숫자 12자리 (0.1 + 0.2 → 0.3 · 계산은 약 16자리) · 줄이려면 round(x * 100) / 100
//   형식 이름; · 형식 이름 = 값;      짧게 (var · call 생략) — int a = 5;  float b;  matrix[2, 2] m;  public int hp;  (Type 이름 형식은 var … call 로)
//   이름 = 값;
//   a % b                        나머지 — 7 % 3 → 1 · 소수도 됨 (7.5 % 2 → 1.5) · 0 으로 나누면 실행 오류 · 예: if [tick % 180 == 0]{ }   (3 초마다 · 60 fps)
//   이름 += 값;                  복합 대입 (0.10.0b) — 이름 = 이름 + 값; 과 같음 · -= *= /= 도
//                                리스트 항목 · 행렬 성분 · obj.id.Xpos 도: l[2] += 1; · m[0, 1] *= 2; · obj.p.Xpos += 4;
//                                문자열은 += 로 이어 붙임: s += "!"; · 원래 꼴 (k = k + 1;) 도 그대로
//   이름++; · 이름--;            1 더하기 · 1 빼기 (++이름; · --이름; 도) — int · float 변수 · 리스트 항목 · 행렬 성분 · obj.id.Xpos · 한 문장으로만 (print(i++); 은 안 됨)
//   "문장 %이름% 문장"           %변수명% → 변수 값 (%별칭.변수% 도 가능, %% = % 글자)
//   "Wild %dex[n]% appeared!"   %리스트[번호]% · %행렬[행, 열]% · %c[1][2]% 도 (대괄호 안은 식)
//   "Wild " dex[n] " appeared!" 문자열 바로 앞뒤에 값을 붙여 쓰면 이어 붙임 (= "Wild " + dex[n] + " appeared!")
//                                · 띄어쓰기는 따옴표 안에 · 예: print("Lv." lv "  HP " hp * 2);
//   [[www.example.com]]          하이퍼링크 — 따옴표 밖에 씀 (문자열과 붙여 씀) · 기본은 노란색 · [[주소|#ff0000]] 이면 그 색
//                                print · 글자 오브젝트에서 밑줄 · 누르면 브라우저로 엶 (방식이 없으면 https://)
//                                예: print("방문: " [[www.example.com]]);  dis.setText([0, 0], [[jaw.dev|#4de2b4]], "lnk", 30, false, "#ffffff");
//   if [조건]{ } else if [조건]{ } else{ }
//   loop [조건]{ }               조건이 참인 동안 반복 (while 대신)
//   [조건] and [조건]            대괄호 조건 여러 개를 이어 씀 (if · loop 모두)
//                                and · or · xor (둘 중 하나만) · nand · nor · not [조건] · && · || 도 됨
//                                우선순위 not > and · nand > xor > or · nor  ·  ( ) 로 묶기
//                                예: if [hp > 0] and not [jaw.isKeyInput("esc")] or ([x < 0] xor [y < 0]){ }
//   loop{ }                      무한 반복 (terminate() 로 끝내기)
//   loop for 1000{ }             1000 밀리초 동안 반복 (시작할 때 끝날 시각을 정함 · 반복을 시작하기 전에 시간을 확인)
//   loop [조건] for 3000{ }      조건이 참이고 3000ms 가 안 지났으면 반복
//                                break() · return() 도 그대로 · 안에서 wait · waitF 해도 됨
//   loop [for (10)]{ }           10 번 되풀이 (0.10.0b) — 횟수는 처음에 한 번 읽음 · 소수는 버림 · 0 이하 = 돌지 않음
//                                break() · return() 도 그대로 (return() 도 한 번으로 셈) · 다른 조건과는 잇지 않음 · loop for ms 와 같이 써도 됨
//
// ── 행렬 (matrix) ──────────────────────
//   var matrix[행, 열] call m;          float 만 들어가는 행렬 (번호는 0 부터 · 0.11.1 — 리스트 · 글자는 1 부터)
//   var public matrix[1, 4] call coord; public 도 가능
//   m = [1, 1, 4 | 5, 1, 4];            , = 다음 열 · | = 다음 행 (크기가 같아야 함)
//   m[0, 2] = 4;                        성분 하나는 float 변수처럼 읽고 바꿈
//   var float call x = m[1, 0];
//   print(m);  "값 %m%"                 → [1, 1, 4 | 5, 1, 4]
//   · 행렬 번호는 0 부터 (0.11.1 · data 와 같음) — 리스트 · compound · 글자는 그대로 1 부터
//   ── 크기를 실행 중에 (0.11.1) ──
//   var matrix[0, 0] call d;            0 = 실행 중에 정함 (처음은 빈 행렬 []) · 값을 넣으면 그 크기
//   var matrix[0, 3] call p;            열 3 고정 · 행 수만 실행 중에 (점 N 개의 x y z 처럼)
//   jaw.setMatrixRow(5, "p");           행 수를 바꿈 · jaw.setMatrixColumn(4, "d"); 열 수 (줄이면 잘린 칸은 사라짐 · 늘리면 새 칸은 0)
//                                       · 선언에서 0 으로 둔 쪽만 바꿈 · 크기를 정하기 전에 계산에 쓰면 필요한 크기의 0 행렬로 보고 한 번 알림
//   ── 행렬 계산 (0.11.1) ──
//   a + b   a - b                       같은 크기끼리
//   a * b                               행렬 곱 (a 의 열 수 = b 의 행 수)
//   a * 2   2 * a   a / 2               숫자 곱 · 나눗셈
//   a ** 3                              거듭제곱 (정사각 · int · ** 0 = 단위 행렬 · ** -1 = 역행렬) · 숫자도 2 ** 10 = 1024
//   a @* b                              성분끼리 곱 (같은 크기)
//   a \ b                               연립방정식 A x = b 의 x (정사각 = 정확히 · 행이 더 많으면 최소제곱 · b 는 matrix[n, k])
//   luOf(a)                             LU 분해 → ["L", "U", "P"] (P a = L U · 부분 피벗 · L 대각 1)
//   qrOf(a)                             QR 분해 → ["Q", "R"] (얇은 Q · R 대각 ≥ 0 · 행 ≥ 열)
//   svdOf(a)                            특잇값 분해 → ["U", "S", "V"] (a = U · diag(S) · ^V · S 큰 것부터)
//   rank(a) · cond(a) · pinv(a)         계수 (특잇값으로) · 조건수 (σ최대/σ최소 · 특이면 inf) · 유사 역행렬
//     var compound call d = luOf(a);  var matrix[0, 0] call L = d["L"];
//   · 역행렬을 곱하는 것보다 정확함 (LU · QR + 잔차로 두 번 다듬음 · 끝자리까지) · 답이 하나가 아니면 (특이 · 계수 부족) 실행 오류
//   ^a                                  전치 (^ 는 거듭제곱이 아님)
//   -a   a == b   a != b                부호 · 같은지
//   revMatrix(a)   determinant(a)       역행렬 · 행렬식 (정사각 · 역행렬이 없으면 실행 오류)
//   (a + b)[0, 1]   revMatrix(a)[0, 0]  계산 결과의 성분을 바로
//   a *= 2;   a += b;                   복합 대입도 그대로
//   ── 고윳값 (0.11.1 · 실수 대칭 행렬) ──
//   eigenValues(m)                      matrix[1, n] — 고윳값 (작은 것부터)
//   eigenVector(m)                      matrix[n, n] — k 열 = eigenValues(m)[0, k] 의 고유벡터 (길이 1 · 가장 큰 성분이 양수)
//   isSymmetric(m)                      bit — m 과 ^m 이 같은지 (작은 계산 잡음은 허용)
//   · m * v = λ v 를 만족하는 방향 v 와 배율 λ · 계산은 야코비 회전 (n = 100 이면 수십 ms · 316 이면 약 1 초)
//   · 대칭이 아닌 행렬은 실행 오류 — (m + ^m) / 2 로 대칭으로 · 겹친 고윳값의 고유벡터는 하나로 정해지지 않음
//   · 예) PCA: var matrix[0, 0] call C = ^X * X / (n - 1);   (열마다 평균을 뺀 데이터 X)
//              var matrix[0, 0] call V = eigenVector(C);       마지막 열 = 분산이 가장 큰 방향
//   ── 비대칭 행렬의 고윳값 (0.11.1 · 복소수) ──
//   compEigenValues(m)                  comp 리스트 — 아무 실수 정사각 행렬 (실수부 작은 것부터 · 같으면 허수부) · 예) [0, -1 | 1, 0] → [0-1i, 0+1i]
//   compEigenVector(m, k)               k 번째 (1 부터 · compEigenValues(m)[k] 와 짝) 고유벡터 — comp 리스트 (길이 1 · 크기가 가장 큰 성분을 양의 실수로)
//   · 실수 행렬의 복소 고윳값은 켤레 짝 (a ± bi) 으로 나옴 · 원리: 헤센베르크 꼴 → 이동 QR 반복 → 역반복으로 벡터 (advMath 설명서)
//   · 결함 행렬 (예: [1, 1 | 0, 1]) 은 겹친 고윳값의 고유벡터가 같게 나옴 · 대칭이면 eigenValues 가 더 빠르고 정확
//   · [1, 2i, 3] 처럼 복소수가 든 한 줄은 행렬이 아니라 리스트
//
// ── 미분 · 극한 (0.11.1 · 식 그대로 · Use 없이) ──
//   dfc(f(x, a))                        f 를 x 로 미분한 식의 값 (지금 x 에서) — 결과가 그 자체로 함수: var dynFunc call d(float x) = dfc(f(x, a)); → d(2)
//   dfc(f(x), 2)                        2 계 도함수 (차수 1 ~ 10)
//   · 펼칠 수 있는 것: 사칙연산 · ** · sin cos tan asin acos atan (도) · …Rad (라디안) · sqrt · ln · log10 · abs · pow · pi()
//     몸통이 returnVal(식); 한 줄인 함수 · dynFunc (지금 몸통) — 반복문 · 여러 문장 · floor · round · random 은 미분할 수 없어 오류
//   · 다른 변수 (a, b) 는 기호로 남고 계산할 때 그 값 · 미분한 식이 그 x 에서 정의되지 않으면 (abs 의 0 · sqrt 의 0) 오류
//   · 식 보기 · 계수는 advMath: avM.formula(dfc(f(x, a))) → "2 * a * x" · avM.coefs(dfc(f(x))) → 다항식의 계수 (높은 차수부터)
//   dfc(f(x, y), y)                     편미분 ∂f/∂y — 둘째 값이 float · double · quatro 변수 이름이면 그 변수로 미분 (나머지는 지금 값) · 셋째 = 차수 dfc(f, y, 2) · 섞어서 dfc(dfc(f, x), y)
//   grad(f(x, y), x, y)                 → [∂f/∂x, ∂f/∂y] 기울기 (리스트 · 변수 8 개까지)
//   lim(f(x), x = 0)                    극한 — x = 0 의 왼쪽 · 오른쪽이 같아야 (다르면 오류) · 정의되지 않는 곳도 됨 (sin(x)/x → 1)
//   lim(f(x), x = inf)  lim(f(x), x = -inf)   끝없이 커질 때 · 결과도 inf · -inf 가 될 수 있음
//   lim(f(x), x = inf, -inf)            두 방향이 같을 때만 값 하나 (다르면 오류)
//   solve(f(x), x = 1)                  f(x) = 0 인 x — 시작값에서 뉴턴 (기울기는 기호 미분) · 근을 못 찾으면 오류 (x² + 1)
//   solve(f(x), x = 0, 2)               구간 [a, b] 안의 근 (f(a) · f(b) 부호가 달라야) — 반씩 나눠 끝자리까지 · 끊긴 곳 (1/x 의 0) 은 오류
//   minimize(f(x), x = 1)               x = 1 에서 내려가 만나는 최솟값의 위치 (값은 그 x 를 함수에 넣음) · maximize(…) 최댓값
//   minimize(f(x), x = 0, 4)            구간 [0, 4] 에서 가장 낮은 곳 (두 끝도 봄 · 골짜기가 여럿이어도) — 변수 이름은 아무것이나 (t = 0, 4)
//   critPoints(f(x), x = -3, 3)         구간 안의 극점 모두 → [[x, f(x), 종류], …] (종류 -1 최소 · 1 최대 · 0 평평한 변곡점)
//   · 함수값이 아니라 기울기 0 을 풀어 끝자리까지 · 뾰족한 곳 (abs) 도 · 반복문이 있는 함수는 값으로 견줘 약 12 자리
//   · 구간은 1024 칸으로 훑음 → 칸보다 좁은 골짜기는 놓칠 수 있음 · 끝없이 내려가면 (x³ · 1/x) 오류
//   itg(f(x), x = 0, 3)                 정적분 ∫[a, b] f(x) dx (부호 붙은 넓이 · a > b 면 부호가 바뀜) — 끝에 inf · -inf 도 됨 (itg(…, x = 0, inf))
//   · tanh-sinh 이중지수 구적법: 점을 끝으로 아주 빽빽하게 몰아 끝에서 무한대인 함수도 됨 (∫[0, 1] 1/√x = 2 · ∫[0, 1] ln x = −1) · 끝없는 구간은 exp-sinh
//   · 구간 안의 끊긴 점 (점프 floor · 꺾임 |x| · 0/0 sin x / x) 은 찾아서 거기서 나눔 — double 끝자리 근처까지 (약 1e-15)
//   · 발산 (∫[0, 1] 1/x · ∫[-1, 1] 1/x² · ∫[1, inf) 1/x) · 정의역 밖 (sqrt 의 음수) · 끝없는 구간에서 흔들림 (sin x) 은 오류
//   · func 로 만든 함수 (반복문이 있어도) 도 됨 — x 를 바꿔 가며 부름
//   itg(f(x))                           부정적분 F (적분상수 0) — 값은 지금 x 에서 · var dynFunc call F(float x) = itg(x * x); 로 함수가 됨
//                                       avM.formula(itg(x * ln(x))) = "ln(x) * x ** 2 / 2 - x ** 2 / 4"
//   itg(f(x), x = 1)                    ∫[1, x] f — 부정적분이 있으면 F(x) − F(1) · 없으면 (sin x / x · 반복문 함수) x 마다 숫자로
//   · 규칙: 합 · 상수 · 기본 함수 (안쪽이 일차식) · 유리식 (부분분수) · 치환 · 부분적분 (다항식 × eˣ · sin · ln …) — 다시 미분해 맞춰 봄
//   · 식으로 된 부정적분이 없으면 (sin x / x · e^x / x) 오류 — 구간을 주면 숫자로 · dfc(itg(f)) = f
//   itg(x * y, y = 0, 1)                다른 변수로 적분 (y 는 이 식만의 변수) · 겹쳐 쓰기 itg(itg(x * y, y = 0, 1), x = 0, 1)
//   itg(f, x = 0, 1, y = 0, x)          이중 적분 (바깥 변수부터 · 안쪽 끝에는 바깥 변수를 써도 됨) · 삼중 …, z = a, b · 끝에 inf · 원의 넓이 itg(1, x = -1, 1, y = -sqrt(1 - x * x), sqrt(1 - x * x))
//   · 매끈하면 가우스 구적 · 끝에서 무한대거나 끝없으면 tanh-sinh · 꺾이면 반씩 나눔 — 꺾임은 경계를 구간 끝으로 적으면 훨씬 빠름 (setQuatroMode 에서는 꺾임이 있으면 오류)
//   sum(1 / n ** 2, n = 1, 10)          합 Σ (n 은 이 식만의 변수 · 처음과 끝은 정수) · prod(…) 곱 Π · 복소수 항도
//   sum(1 / n ** 2, n = 1, inf)         끝없는 합 = π²/6 — 천천히 줄어도 가속해서 끝자리까지 · 발산 (1/n) 하거나 확인할 수 없으면 (sin n / n) 오류
//   area(f(x), x = 0, 3)                넓이 ∫[a, b] |f(x)| dx — 아래쪽도 + (area(sinRad(x), x = 0, 2 * pi()) = 4 · itg 는 0)
//   area(f(x), g(x), x = -1, 2)         두 곡선 사이의 넓이 ∫ |f − g|
//   area(f(x), g(x))                    두 곡선이 둘러싼 넓이 — 첫 교점 ~ 마지막 교점 ([-1000, 1000] 에서 찾음 · 교점이 2개 미만이면 오류)
//   itg(f(z), z = 0, 1 + 1i)            복소 경로 적분 ∫_C f(z) dz → comp — 직선 (시작 → 끝 · 숫자나 복소수)
//   itg(f(z), z = [1, 1i, -1, -1i, 1])  꺾은선 (점 리스트 · 리스트 변수도) — 끝이 처음과 같으면 닫힌 경로
//   itg(f(z), z = circle(0, 1))         원 (중심, 반지름) · 반시계 — circle(0, 1, -1) 은 시계 · ∮ e^z / z dz = 2πi
//   itg(f(z), z = arc(0, 2, 0, 180))    원호 (중심, 반지름, 시작각, 끝각 · 도) — 끝각 < 시작각 이면 시계 · 360° 면 원과 같음
//   itg(f(z), z = 2 * cosRad(t) + 1i * sinRad(t), t = 0, 2 * pi())   아무 곡선 z = g(t) (t 는 이 식만의 실수 변수 · 이름은 아무것) — 닫힌 매끈한 곡선은 스펙트럼 사다리꼴 (z' 는 FFT 로 · 약 1e-16 · quatro 1e-70) · 열린 곡선은 tanh-sinh (z' 는 수치 미분 · 약 1e-14 · quatro 1e-60) · 꺾인 곳에서는 itg 를 나눠 더함
//   · 한 값 부정적분이 있으면 숫자 적분 없이 식으로 바로 F(끝) − F(시작) — f 를 c · zⁿ · e^(az+b) 의 합으로 펼칠 수 있을 때 (다항식 · 1/z² · avM.exp(일차식) · 다항식 × exp · 정수 거듭제곱) · 닫힌 원은 0 · 1/z (log) · e^z / z 처럼 안 되면 숫자로
//   · z 는 이 식에서만 쓰는 comp 변수 · 식은 숫자나 comp (avM.exp · avM.log · avM.sqrt · avM.conj · func 함수도)
//   · 원 = 사다리꼴 (점을 두 배씩 · 지수적으로 수렴) · 직선 · 원호 = tanh-sinh (끝에서 무한대인 1/√z 도) — double 은 약 1e-16 · setQuatroMode 는 약 1e-70
//   · 경로 위의 극 (주값 적분은 하지 않음) · 원이 가지 자름선 (log · √) 을 지남 · 반지름 0 은 오류
//   · f (또는 f − g) 가 0 이 되는 곳 (근) 과 끊긴 점에서 나눠 조각마다 정적분 · 절댓값을 더함 · 근은 반씩 나눠 끝자리까지
//   · 고를 때 두 배 정밀도로 f 를 계산 — 이웃한 double 중 진짜 근에 가까운 것 (solve(x * x - 2, x = 1) = sqrt(2) 와 같은 double)
//   · 다항식 · 유리식은 차수로 정확히 (a 가 남으면 avM.formula 로 식: lim((a x² + 1) / (2x² − x), x = inf) → "a / 2")
//   · 나머지도 먼저 식으로: 넣어 보기 · 0/0 · ∞/∞ 는 로피탈 (분자 · 분모를 미분) · 0·∞ · 1^∞ · 0^0 은 바꿔서 · x → ±∞ 는 x = 1/t — double 끝자리까지 정확
//   · ∞ − ∞ 도 식으로 (로그는 하나로 · √ 는 켤레 · 분수는 통분 · 가장 큰 항으로 묶음) · 식으로 안 되는 것만 수치: 리처드슨 외삽 (약 10^-10 ~ 10^-12) · 흔들리는 함수 (sin(x), x → inf) 는 극한이 없어 오류
//   · lim 의 x 는 이 식만의 변수 (바깥 x 와 상관없음) · dfc 의 x 는 지금 있는 x
//   · 결과가 다른 변수에 기대면 함수로 쓸 수 있음: var dynFunc call L(float a) = lim(a * x / (x + 1), x = inf);
//   · NumPy 에서 오셨다면: * = 행렬 곱 (NumPy 의 @) · @* = 성분 곱 (NumPy 의 *) · ^a = a.T · a ** k = matrix_power · 첫 성분 a[0, 0] 은 같음
//   taylor(f(x), x = 0, 5)              c 에서의 테일러 다항식 (차수 0 ~ 20) — 값은 지금 x 에서 · avM.formula 로 식 ("x - x ** 3 / 6 + …") · avM.coefs 로 계수
//   · 도함수를 기호로 구해 계수가 정확 · c 에서 식이 정의되지 않아도 메울 수 있으면 멱급수로 (taylor(sinRad(x) / x, x = 0, 4) → 1 − x²/6 + x⁴/120)
//   tagn(f(x), x = 2)                   x = 2 에서의 접선 (1 차 테일러 · y = f(c) + f'(c)(x − c)) — avM.formula 로 "12 * (x - 2) + 8"
//   tagnVal(f(x), x = 2)  tagnVal(f(x))   접선 기울기 f'(c) · c 를 빼면 지금 x 에서 · 뾰족한 곳 (|x| 의 0) 은 오류
//   ode(-0.5 * y, t = 0, 4, y = 10)     미분방정식 dy/dt = f(t, y) 의 y(끝) — t = 시작 · 끝 · y = 처음 값 (이 식만의 변수 t · y)
//   odeSystem([w, -9.8 * sinRad(th)], th = 0.5, w = 0, t = 0, 10, 200)   여러 변수 (연립) — 식은 변수마다 d변수/dt (같은 차례로) · 결과 = [[t, th, w], …] (칸 수 + 1 줄)
//   · Dormand–Prince 5(4) 적응 걸음 (SciPy RK45 와 같은 방법 · 빠른 곳은 촘촘히) · 허용치 상대 1e-13 · 정확한 답과 약 1e-13
//   · 굳은 (stiff) 방정식 · 답이 끝없이 커지는 것 (y' = y² 의 t = 1) 은 오류
//
// ── 복소수 (comp · 0.11.1) ──────────────
//   var comp call a;                    0+0i 로 시작 · 실수부 a.rl · 허수부 a.im (둘 다 double)
//   a = 3;                              숫자를 넣으면 허수부 0 (= 3+0i)
//   a = 3 + 4i;                         4i · 1.5i 처럼 숫자 뒤에 i = 허수
//   a.rl = 2;   a.im = 5;               한 부분만 바꿈 (a.im = b 이면 허수부가 b)
//   var float call r = a.rl;            부분은 float 처럼 읽음
//   a + b  a - b  a * b  a / b  -a      숫자와 섞어도 됨 (결과는 comp)
//   a ** 2   a ** 0.5                   거듭제곱 (정수 = 곱셈 · 그 밖 = 주값)
//   a == b   a != b                     같은지 (< > 는 없음 · 크기는 abs(a))
//   abs(a)                              크기 √(rl² + im²)
//   print(a);  "z=" + a                 → 3+4i · 3-4i
//   · comp 를 int · float 변수에 그냥 넣을 수는 없음 (a.rl · abs(a) 로 꺼냄)
//
// ── 256비트 실수 (quatro · 0.11.1) ──────
//   var quatro call q = 1 / 3;           double 의 위 호환 · 256비트 부동소수점 (유효 숫자 약 71자리)
//                                        → 0.33333333333333333333333333333333333333333333333333333333333333333333333
//   q 가 들어간 식은 전부 quatro 로 계산 (1 / 3 · 0.1 같은 숫자도 71자리로 읽음)
//   + - * / % **  == != < > <= >=  -q    int · float 와 섞어도 됨 (결과는 quatro)
//   sqrt · ln · log · sin · cos · tan · asin · acos · atan · pow · rt · abs · pi()   quatro 를 넣으면 256비트로
//   floor · ceil · round                 → int
//   var data call d = q;                 32바이트 (IEEE binary256 · 큰 끝부터) — 파일 · 네트워크 · Store 에 손실 없이
//   var quatro call r = d;               32바이트 data 를 다시 quatro 로 (8바이트 data 는 double 로 읽음)
//   var float call f = q;                double 로 반올림 · comp 에도 넣을 수 있음
//   · quatro 를 int 에 그냥 넣을 수는 없음 (floor(q) · round(q))
//   · 덧셈 · 곱셈 · 나눗셈 · sqrt 는 정확히 반올림 · 초월함수는 마지막 자리까지 (mpmath 와 비교)
//   · 0.1 + 0.2 - 0.3 → 2.26e-72 (double 은 5.55e-17) — 2진수라 0 은 아니지만 오차가 10⁵⁵ 배 작음
//   · 아주 작은 수 (2^-262142 아래) 는 0 · 아주 큰 수는 inf · quatro 가 든 함수는 컴파일하지 않고 실행기가 돌림
//   · 수학 기능 (solve · lim · dfc · taylor · ode · A \ b · 행렬 · comp) 도 256비트로: avM.setQuatroMode(); (advMath)
//// ── 끝없는 int (jaw.setInfinite · 0.11.1) ──
//   보통 int 는 32비트 (−2147483648 ~ 2147483647 · 넘치면 감음)
//   var int call n = 1;
//   jaw.setInfinite("n");               n 은 자릿수 제한 없는 정수 (같은 범위 어디에 써도 선언부터)
//   n = n * i;   n = 123456789012345678901234567890;
//   + - * / %  비교  print · 글자 잇기 그대로 (/ 는 몫 · 0 쪽으로 버림 · % 는 나뉘는 수의 부호)
//   var int call k = n;                 보통 int 에 넣으면 32비트로 감음 · float 에 넣으면 가장 가까운 소수
//   · ** 는 float 이라 큰 거듭제곱은 * 를 되풀이 · 매개변수 · public · 익명 함수에 갇힌 변수에는 못 씀
//
// ── 리스트 (list) ──────────────────────
//   var list call myList;            빈 리스트 (항목은 숫자나 문자열 · 섞어도 됨)
//   var list call b = [1, 2, "셋"];     처음 항목을 넣어 만들기
//   myList[a]                        a번째 항목 (번호는 1 부터) — 바꾸기: myList[2] = "x";
//                                       범위 밖 번호에 넣으면 거기까지 늘어남 · 사이의 빈 항목은 0
//                                       (b = [1, 2]; b[5] = 9; → [1, 2, 0, 0, 9] · 읽기는 범위 안만)
//   myList.add(값);                  맨 뒤에 추가
//   myList.insert(번호, 값);         그 자리에 끼워 넣기 (뒤 항목은 한 칸씩 밀림)
//   myList.remove(번호);             그 항목 빼기
//   myList.clear();                  모두 비우기
//   myList.length                    항목 개수 (int)
//   myList.find(값)                  값이 처음 나오는 번호 (없으면 0)
//   print(myList);  "%myList%"    → [1, 2, "셋"]
//   · 항목을 숫자 자리에 쓰면 숫자인지, 문자열 자리에 쓰면 문자열인지 실행할 때 확인
//     (var int call x = b[1] + 1;   var string call s = b[3];)
//   · 항목끼리 + 는 둘 중 문자열이 있으면 이어 붙이고 아니면 더함 · - * / 는 실수 계산
//   · b = a; 는 복사 (b 를 바꿔도 a 는 그대로) · 함수 매개변수로는 못 씀 (public 리스트를 쓰세요)
//
// ── compound ───────────────────────────
//   리스트와 같지만 항목에 무엇이든 넣을 수 있음 — 숫자 · 문자열 · 행렬 · 리스트 · compound
//   var compound call c = [1, "이름", [1, 2 | 3, 4], b];   (b 는 리스트 변수)
//   c.add(m);  c.insert(1, b);  c.remove(2);  c.clear();  c.length  c.find(값)   리스트와 같음
//   c[3][0, 1]                          항목이 행렬이면 그 성분 (바꾸기: c[3][0, 1] = 5;)
//   c[4][2]                             항목이 리스트 · compound 이면 그 항목 (바꾸기: c[4][2] = "x";)
//   var matrix[2, 2] call m2 = c[3];    항목을 꺼낼 때는 쓰는 곳의 형식을 실행할 때 확인
//   var list call l2 = c[4];            (행렬은 크기까지 · 리스트 · compound · 숫자 · 문자열)
//   print(c);                           → [1, "이름", [1, 2 | 3, 4], [1, 2, "셋"]]
//   · 넣을 때 복사 (넣은 뒤 원래 변수를 바꿔도 c 안은 그대로) · == 와 find 는 안쪽까지 비교
//   · 리스트(list)에는 여전히 숫자 · 문자열만 — 행렬 · 리스트를 넣으려면 compound
//   · compound 안의 [ … ] 는 문자열 · 리스트 · 다른 [ … ] 등을 품으면 compound, 숫자만이면 행렬 ([x, y] 위치처럼)
//       var compound call party = [["피카츄", 35, [0, 0]], ["꼬부기", 44, [1, 2]]];   → party[2][1] = "꼬부기" · party[1][3] = [0, 0] (행렬)
//       party.add(["이상해씨", 45, [3, 3]]);   party[1] = ["라이츄", 60, [0, 0]];   party[1][2] = party[1][2] - 10;
//       var compound call bag = [];         [] = 빈 리스트 · compound
//
// ── 사용자 정의 타입 (Type · 0.10.1) ──
//   Type Vec{ var float call x; var float call y; }          필드는 var 형식 call 이름; (기본값: = 값)
//   Type Monster{
//       var string call name = "slime";   var int call hp = 30;
//       var Vec call pos = Vec(1.5, 2);   var list call tags = ["a"];   var compound call bag = [];
//   }
//   var Monster call m;                 필드마다 기본값 (적지 않으면 0 / "" / [] / 0 행렬 / 그 타입의 기본값)
//   var Monster call o = Monster("orc", 80);   필드 차례대로 · 덜 주면 나머지는 기본값 · Monster() = 모두 기본값
//   o.hp = o.hp - 5;   o.pos.x = 10;   o.tags[2] = "boss";   print("%o.name%");
//   · 타입 이름은 프로젝트 전체에서 하나 · 어느 .jb · .jbl 에서 만들어도 모든 파일에서 씀 (대문자로 시작 권장)
//   · 필드 이름 · 형식은 실행 전에 검사 (o.hpp · o.hp = "x" 는 빨간 줄) · 필드 기본값에는 숫자 · 글자 · [ ] · 계산 · 다른 타입 만들기만
//   · 값처럼 복사 — var Monster call b = o; 뒤 b 를 바꿔도 o 는 그대로 · 함수에 넘기고 받을 때도 복사
//       func Monster hurt(Monster m, int d){ m.hp = m.hp - d; returnVal(m); }      o = hurt(o, 15);
//   · ==  != 는 모든 필드가 같은지 · print · "" + o → Monster{name: "orc", hp: 80, …}
//   · 리스트(list)에는 못 넣음 → compound 에 넣음 (var compound call ms = [m, o];)
//       꺼낼 때는 타입 변수에 받음: var Monster call b = ms[2];   (ms[2].name 처럼 바로는 안 됨 — 실행해야 타입을 앎)
//   · JSON: toJson(o) → {"name":"orc","hp":80,…} · Monster(fromJson("…")) 처럼 compound 를 넣으면 필드 이름으로 채움 (없는 필드는 기본값)
//   · data · Store (db.set / db.get) · 네트워크로 보낼 때도 필드 이름이 붙은 JSON 으로 오감
//   · 자기 자신을 필드로 가질 수 없음 (Type Node{ var Node call next; } 는 오류) — 여러 개는 compound 필드에
//
// ── 함수 값 (func 형식 · 0.10.1) ──
//   func float dbl(float x){ returnVal(x * 2); }
//   var func(float) float call f = dbl;      함수 형식 = func(매개변수 형식, …) 돌려주는 형식 (이름 없이 형식만)
//   f(3);   var float call y = f(3) * 2;     변수로 부르기 — 문장 · 식 (식 안에서는 보통 함수처럼 기다리는 명령을 못 씀)
//   var func(string) call h = noop;         값을 돌려주지 않으면 돌려주는 형식을 비움 (식 안에서는 못 부름)
//   func float twice(func(float) float g, float x){ returnVal(g(g(x))); }       twice(dbl, 3) → 12
//   func func(float) float pick(bit big){ if [big]{ returnVal(sq); } returnVal(dbl); }    함수를 돌려주는 함수
//   · 넣을 수 있는 것: 이름 있는 func (이 파일 · jaw.extends 부모 · 라이브러리 함수 fx.half) · 메서드 값 (오브젝트id.함수) · 익명 함수 — 바깥 변수를 붙잡는 클로저도 됨 (아래 익명 함수)
//   · 매개변수 · 돌려주는 형식이 정확히 같아야 넣음 (실행 전 검사) · 선언할 때 꼭 함수를 넣음 (빈 함수 값 없음)
//   · .jb 의 함수는 값을 만든 자리의 파일 (오브젝트) 변수 위에서 · 라이브러리 함수는 그 라이브러리 변수 위에서 돎 (직접 부른 것과 같음)
//   · 타입 필드로: Type Button{ var func(string) call onClick = noop; }   (기본값 함수 이름이 꼭 필요)
//       부를 때는 먼저 변수에 받음: var func(string) call h = b.onClick; h("a");   (b.onClick("a") 처럼 바로는 안 됨)
//   · ==  != 는 같은 함수인지 · print · "" + f → <func dbl(float) float>
//   · 데이터가 아니라 코드를 가리키는 값 — 리스트 · compound · data · toJson · Store · 네트워크 · as 로는 못 보냄 (함수 필드가 있는 타입도)
//   · public 변수로는 못 씀 · 함수와 이름이 같은 함수 형식 변수는 안 됨 (f(…) 가 무엇을 부르는지 헷갈려서)
//   · 메서드 값: var func(int) call heal = hero.heal;   heal(5); = hero.heal(5);  (부를 때 그 오브젝트의 파일 · 변수 위에서 · 오브젝트가 없어졌으면 실행 오류)
//   · 익명 함수: func(형식 이름, …) 돌려주는형식 { … }   값이 필요한 자리 어디든 — 넘기기 · 변수 · 타입 필드는 이름 있는 함수만
//       var func(float) float call tri = func(float x) float { returnVal(x * 3); };     apply(func(float x) float { returnVal(x + 1); }, 2)
//       바깥 (run · 함수) 의 변수를 쓰면 붙잡음 (클로저) — 만드는 순간의 값을 복사 (뒤에 바깥을 바꿔도 그대로 · 반복문 안에서 만들어도 각자 그때 값)
//       값으로 붙잡은 변수는 읽기만 — 바꾸려면 ref(이름, …) 로 붙잡음: 바깥과 같은 칸을 함께 씀 (바꾸면 바깥도 바뀜 · 바깥 함수가 끝나도 남음)
//       var int call count = 0;   var func() int call next = func() int ref(count) { count = count + 1; returnVal(count); };
//       · 파일 변수 (맨 위 var) 는 원래 함께 씀 (ref 필요 없음) · 매개변수 · string 매개변수는 ref 못 함 · print → <func(float) float>
//   · 서버 라우트에 바로: zer.handle("srv", "GET /api/score", score);  — Zerver 설명서
//
// ── data (바이트 그대로) ───────────────
//   var data call d = 값;          무엇이든 넣을 수 있고 무엇에든 넣을 수 있는 "데이터" (바이트 묶음)
//                                · 숫자 → 8바이트 실수 · 문자열 → UTF-8 · 행렬 · 리스트 · compound → JSON 글자
//   var int call n = d;            꺼낼 때는 받는 형식으로 억지로 읽음 — 안 맞으면 건너뜀
//                                · 숫자는 8바이트일 때만 · 문자열은 올바른 UTF-8 일 때만 · 리스트 · 행렬 · compound 는 JSON [ ] 일 때만
//                                · 건너뛰면: 대입은 원래 값 그대로 · 선언 · 매개변수는 기본값
//   print(d);   "" + d             16진수로 보임 (64바이트가 넘으면 앞 32바이트 … (크기 B))
//                                · 계산 (+ - == …) 은 안 됨 · 리스트 · compound 에 넣을 수 없음 (다른 형식으로 옮겨서)
//   data.d.getPart(시작, 끝)       그 구간의 바이트 (data · 식 안에서) — 번호는 0 부터 · 끝은 빠짐 (getPart(0, 4) = 앞 4바이트)
//                                · 범위 밖은 잘라 냄 · 끝 < 시작 이면 빈 data
//   data.d.setPart(시작, 끝, 값);  그 구간을 값의 바이트로 바꿈 (길이가 달라도 됨 · 시작 = 끝 이면 끼워 넣기)
//                                · 카메라 · 마이크에 연결된 data 는 먼저 연결을 풂 (그 순간의 바이트를 고침)
//   jaw.copyFileData("경로") as ("변수"); 프로젝트 파일의 바이트를 data 변수에 넣음 (이번 실행에서 쓴 파일도)
//   jaw.overWriteFile(값, "경로"); 값의 바이트로 파일을 덮어씀 · 쓰는 곳은 genJson 과 같음
//   jaw.openExFile("png|jpg") as ("변수"); 고르는 창으로 바깥 파일을 열어 data · string 변수에 넣음 (취소하면 그대로)
//   jaw.openExFile("C:/폴더/a.png", ("png")) as ("변수"); 그 경로의 바깥 파일을 염 · EXE 만 (HTML · APK 는 고르는 창만)
//     종류 검사: 고를 수 있는 종류가 아니거나, 확장자와 내용이 다르면 (png · jpg · gif · bmp · webp · wav · mp3 · ogg · json · pdf · zip · docx · xlsx · pptx · odt · ods · odp · epub (속이 zip)) 오류
//   jaw.updateExFile(값); openExFile · saveExFile 로 연 그 파일에 다시 씀 (HTML 은 지원하는 브라우저 · 아니면 같은 이름으로 내려받기)
//   jaw.saveExFile(값, "png|jpg"); 저장 창으로 새 파일을 만들어 씀 · jaw.saveExFile(값, "C:/폴더/a.png"); 그 경로에 새로 씀 (EXE 만) · 그 뒤 updateExFile 로 다시 쓸 수 있음
//   jaw.exFile  지금 연 바깥 파일 (EXE = 전체 경로 · HTML = 이름 · 없으면 "")
//                                · 코드 (.jb · .jbl) · project.jbs · 라이브러리 (.jbx) 에는 못 씀
//
// ── 수학 함수 (식 안에서 · jaw.sin(30) 도 가능) ──
//   sin(도) cos(도) tan(도)            각도는 기본 '도'   sin(30) → 0.5
//   sinRad(x) cosRad(x) tanRad(x)      이름 끝 Rad = 라디안   sinRad(pi() / 2) → 1
//   asin acos atan atan2(y, x)         결과가 도  (asinRad … atan2Rad 는 라디안)
//   sqrt(x) pow(a, b) ln(x) log10(x)   pi()
//   abs(x) min(a, b) max(a, b)         int 끼리면 int
//   floor(x) ceil(x) round(x)          → int
//   digits(x)                          → int · 정수 부분의 자릿수 (12345 → 5 · -987.6 → 3 · 0 → 1)
//   rt(x, n)                           → float · n 제곱근 (rt(8, 3) = 2 · rt(-8, 3) = -2 · 음수의 짝수 제곱근은 오류 · dfc · lim 에서도)
//   sinh(x) cosh(x) tanh(x) asinh(x) acosh(x) atanh(x)   쌍곡선 함수
//   gamma(x) lnGamma(x)                감마 함수 (gamma(n + 1) = n!) · ln|Γ|   · digamma(x) = ψ = Γ′/Γ · polygamma(n, x) = ψ 의 n 번째 도함수
//   erf(x) erfc(x)                     오차 함수 · 1 − erf   — e^(−x²) 의 부정적분이 erf 로 나옴
//   sin cos tan sinRad cosRad tanRad sinh cosh tanh ln sqrt 에 복소수를 넣으면 → comp   sqrt(-4 + 0i) → 0+2i
//   random(a, b)                       a 이상 b 미만의 무작위 실수
//   계산할 수 없는 값(sqrt(-1), asin(2) …)은 실행 오류
//   행렬 계산 (+ - * ** @* ^ · revMatrix · determinant) 은 위 행렬 절
//
// ── 문자열 함수 (식 안에서 · jaw.strLen(s) 도 가능) ──
//   글자 번호는 1 부터 · 한글 · 이모지도 한 글자
//   strLen(s)                       글자 수 → int                strLen("가나다") → 3
//   subStr(s, 시작, 개수)            시작 번째 글자부터 개수만큼   subStr("Jawbreaker", 4, 5) → "break"
//   charAt(s, n)                    n 번째 글자 (없으면 "")
//   findStr(s, t)                   t 가 처음 나오는 글자 번호 → int (없으면 0)
//   replaceStr(s, 찾을것, 바꿀것)     모두 바꿈
//   upperStr(s) · lowerStr(s)       영문 대문자 · 소문자로
//   trimStr(s)                      앞뒤 공백 · 줄바꿈 제거
//   startsWith(s, t) · endsWith(s, t)   t 로 시작 · 끝나면 1 (bit)
//   toInt(s) · toFloat(s)           문자열 → 숫자 (숫자가 아니면 0)   toInt(" 42 ") → 42
//   splitStr(s, 구분자)              list 로 나눔 — 리스트 변수에 바로 넣을 때만
//                                   var list call a = splitStr("a,b,c", ",");   (구분자 "" = 한 글자씩)
//   joinStr(리스트, 구분자)           항목을 이어 붙인 글자   joinStr(["a", 1], "|") → "a|1"
//   toJson(값) · fromJson("…")        값 → JSON 글자 · JSON 글자 → compound ({ } → [["이름", 값], …] — c["이름"] 으로 꺼냄 · 틀리면 그 줄 오류)
//   urlEncode(s) · urlDecode(s)       주소에 넣을 글자 (%XX) · 되돌림 (+ → 빈칸)
//   base64(s) · fromBase64(s)         UTF-8 → base64 · 되돌림 (틀리면 "")
//   sha256Str(s)                      SHA-256 (16진수 64글자 · 비밀번호는 그대로 두지 말고 이것과 randomToken 을 섞어 저장)
//   randomToken(n)                    안전한 난수로 만든 16진수 n 글자 (1 ~ 1024 · 로그인 토큰 등)
//   숫자 → 문자열은 "" + 값   (예: "점수: " + score)
//
// ── 지금 시각 (식 안에서 · 값 · 이 컴퓨터의 시간대) ──
//   jaw.nowYear · jaw.nowMonth · jaw.nowDate   연 · 월 (1 ~ 12) · 일 (1 ~ 31) → int
//   jaw.nowDay                      요일 → int (0 일 · 1 월 · 2 화 · 3 수 · 4 목 · 5 금 · 6 토)
//   jaw.nowHour · jaw.nowMinute · jaw.nowSecond · jaw.nowMilli   시 (0 ~ 23) · 분 · 초 · 밀리초 (0 ~ 999) → int
//   jaw.nowTime                     1970-01-01 UTC 부터의 초 → float (소수 = 1 초 아래 · EXE · HTML 은 마이크로초까지 고르게 · 시간 재기에)
//   jaw.nowUtc                      지금 쓰는 시차 (시간) → float — 처음에는 이 컴퓨터의 시간대 (한국 = 9 · 내보낸 HTML · APK 는 브라우저의 시간대)
//   jaw.timeSetUtc(시간);           그 뒤의 nowYear ~ nowSecond · nowDay 를 UTC+시간 으로 (-14 ~ 14 · 9 = 한국 · 5.5 = 인도 · nowTime · nowMilli 는 그대로)
//   jaw.setFps(n);                초당 프레임 (1 ~ 1000 · 기본 60) — 그리기 · oje.waitF / 프레임 기다리기 · 누름 판정이 모두 이 빠르기 · 모니터 주사율 (예: 165 Hz) 보다 높이면 주사율까지 · 움직임은 jaw.now 로 시간에 맞추면 빠르기와 상관없이 같음
//   jaw.setMaxCore(n);            (변수 자리 = Use 와 run 사이에만) 엔진이 나눠 쓰는 최대 코어 수 (본 스레드 포함) — 나눠 도는 일: 지형 그림 굽기 · Fluwery 물 계산 · 물 겉면 만들기 · optix 그림자 첫 계산 · 그 밖의 명령 · run 은 OS 가 자동 배정 — 0 = 자동 (PC 코어 수 · 8 까지) · PC 코어보다 크면 PC 코어 수 · HTML 은 늘 1
//   jaw.setCoreShare([70, 20, 10]);  (변수 자리 = Use 와 run 사이에만) 코어 하나 (100) 를 가상 코어 0, 1, 2 … 에 나눔 — run setVirtualCore(k) 로 등록한 run 들이 몫대로 차례를 받음 (run 끼리는 한 번에 하나씩 돌므로) · 합이 100 보다 작으면 남는 몫 = 등록 안 한 run (없으면 5) · 0 = 아주 작은 몫 (멈추지는 않음) · [] = 자동 · 엔진 (그리기) 은 늘 먼저 · 자동 몫: 화면이 밀리는 동안 지형 굽기는 일꾼 스레드를 빌리지 않음 (코어 2 개 이하면 반만 일함) · HTML 은 아무것도 하지 않음
//                                   · 클라이언트의 jaw.nowUtc 를 서버로 보내 그 사람의 시각으로 찍을 수도 있음
//   읽을 때마다 새로 읽음 · 문자열 안에서도: print("%jaw.nowHour%:%jaw.nowMinute%");
//   jaw.setAlert("글자");          운영체제 알림을 지금 띄움 (Windows 오른쪽 아래 · 휴대폰 위쪽 · 브라우저 알림 · 창이 가려져 있어도 보임 · 게임은 멈추지 않음)
//   jaw.setAlert("글자") for ms;   그 시간 뒤에 알림 — EXE · APK 는 앱을 꺼도 울림 (예: for 3600000 = 한 시간 뒤) · HTML 은 페이지가 열려 있는 동안만
//                                  휴대폰 · 브라우저는 처음 한 번 허락을 물음 · 브라우저가 못 띄우면 화면 위에 잠깐 보임 · 1초에 10개까지 · 앱을 껐을 때 휴대폰은 절전 때문에 몇 분 늦을 수 있음 · 리눅스 · 맥은 로그아웃하면 예약이 사라짐
//   jaw.clearAlert();              예약한 알림을 모두 없앰 (다시 켤 때마다 예약하는 앱은 먼저 불러서 겹치지 않게)
//   jaw.getInputPermit();                  컴퓨터의 마우스 · 키보드를 조작할 허락을 사람에게 물음 (켤 때마다 한 번 · 거절이 기본) · 허락받았는지 = jaw.hasInputPermit (bit)
//   jaw.compClick("ctrl, a, lmb");         쓴 차례대로 눌렀다 뗌 · jaw.compHold("shift"); 누르고 있기 · jaw.compReleaseKey("shift"); 떼기 (프로그램이 끝나면 저절로 모두 뗌)
//                                          · 키: a ~ z · 0 ~ 9 · f1 ~ f12 · ctrl · shift · alt · win · enter · esc · space · tab · backspace · delete · 화살표 up down left right · home · end · pageup · pagedown · 마우스: lmb · rmb · mmb · scroll (아래로) · scrollup
//                                          · 같이 누르기: jaw.compHold("ctrl"); jaw.compClick("c"); jaw.compReleaseKey("ctrl");
//   jaw.moveCs([800, 450]) for 500 ease "sin";   커서를 화면 자리 (화소 · 주 화면 왼쪽 위가 0, 0) 로 · for (ms) 동안 이 run 이 기다림 · ease = 이름 ("linear" · "sin" · "sinleft" · "sinright") 이나 번호 0 ~ 6 · 둘 다 빼도 됨 (바로 옮김)
//                                          · EXE (Windows · 리눅스 X11 · 맥) 만 · HTML · APK · Lite 는 안 됨 · 허락 없이 부르면 오류 · 맥은 시스템 설정의 손쉬운 사용 권한도 필요
//   jaw.copyText("글자");          클립보드에 글자를 넣음 (EXE · HTML · APK)
//   jaw.pasteText() as ("s");     클립보드의 글자 → string 변수 (없거나 못 읽으면 "" · HTML 은 브라우저가 허락을 물음 · 10초까지 기다림)
//   jaw.readLine("이름 > ") as ("s");     디버그 창 (콘솔) 에서 한 줄을 받음 → string 변수 — 엔터를 칠 때까지 기다림 (물음은 줄바꿈 없이 찍힘 · "" 면 안 찍음)
//       입력이 끝났거나 (Ctrl+Z · 파이프의 끝) 창이 없으면 "" · 웹 (HTML) 에서는 늘 "" · 창을 띄우려면 jdh build exe --console · 터미널에서는 jdh run
//       기다리는 동안 다른 스레드와 화면은 계속 돌아감 (게임 루프 안에서 부르려면 스레드에서)
//                                   · 예) Locmitt 의 코드를 복사해 메신저로 보내고, 받은 코드를 붙여넣음
//   jaw.textInput(1);              글자 입력 켜기 (0 = 끄기) — 기기의 입력기 그대로 (한글 등) · 휴대폰 (HTML · APK) 은 화면을 누르면 키보드가 뜸
//   jaw.inputText                  친 글자 → string (조합 중인 글자 포함) · jaw.inputDone → bit (Enter 를 누르면 1)
//   jaw.setInput("");              입력 줄을 바꿈 (보통 "" 로 비움) · inputDone 을 0 으로 — Enter 뒤에는 이것을 부를 때까지 더 받지 않음
//                                   · Ctrl+V 붙여넣기 · Ctrl+C 입력 줄 복사 · 예) if [jaw.inputDone == 1]{ print(jaw.inputText); jaw.setInput(""); }
//   jaw.Lang                       게임을 켠 사람의 언어 → string — ko · en · ja · zh-CN · zh-TW · 그 밖은 앞 부분 (fr · de …) · 예) if [jaw.Lang == "ko"]{ print("안녕"); }
//   jaw.maxCore                    지금 쓰는 코어 수 → int (jaw.setMaxCore 로 정한 값 · 자동이면 고른 수)
//   예: if [jaw.nowDay == 0 or jaw.nowDay == 6]{ print("주말"); }
//
// ── 네트워크 · 서버 · 웹 API → Zerver.jbl (Use Zerver call zer;)
//   (0.10.2) 공유 버퍼 — var data call b = jaw.share(바이트 수);   0 으로 채운 고정 크기 data · 프로그램이 끝날 때까지 자리가 그대로
//                                · C (jb_buf) · 파이썬 (memoryview) · JS (ArrayBuffer) 에 복사 없이 같은 메모리로 넘어감 · 복사본 (var data call c = b;) 도 같은 바이트
//   data.b.f64(i) · i32(i) · u8(i) · size()    i 번째 8바이트 실수 · 4바이트 정수 · 1바이트 (식 안에서 · 이 기계의 바이트 차례)
//   data.b.setF64(i, 값); · setI32 · setU8     그 자리에 씀 (공유 버퍼면 함께 쓰는 쪽 모두 바로 봄) · 공유 버퍼는 크기를 바꾸는 setPart 를 못 씀
//
// ── C · C++ 하위 언어 (JawBreaker Dev.) ──
//   Use c "lib/x.c" call m;   ·   Use cpp "lib/x.cpp" call v;
//   C 쪽: #include "jdh.h"  JB_EXPORT int add(int a, int b) { return a + b; }   → var int call n = m.add(1, 2);
//   형식: int · bool (bit) · double (float) · const char * (string) · void — jdh 가 실행 · 내보낼 때 같이 컴파일
//   Use cs "lib/X.cs" call k;   C# 의 [JbExport] public static 메서드 (int · bool · double · string) — EXE 만 · .NET SDK 필요
//
// ── Python 하위 언어 (EXE · HTML · APK · 조기 지원) ──
//   Use python "lib/calc.py" call calc;   파일의 맨 위 단계 def 를 명령어로 (이름이 _ 로 시작하면 숨김)
//       def add(a: int, b: int) -> int: return a + b      → var int call n = calc.add(1, 2);
//       형식 힌트: int · float · str (string) · bool (bit) = 검사 · 그 밖 / 없음 = 아무 값 · -> None = 값 없음 (문장으로만)
//       list · tuple · dict ↔ compound (dict → [["이름", 값], …]) · bytes ↔ data · None → 받는 형식의 기본값
//       기본값이 있는 매개변수는 빼도 됨 · *args = 뒤로 몇 개든 · 프로젝트의 다른 .py 는 import 로
//   Use python call py;   py.exec("코드");   py.eval("식") → 값   py.set("이름", 값);   py.get("이름") → 값
//   · 파이썬 오류 = 그 JB 줄의 오류 (ValueError: … (lib/calc.py:12)) · print 는 로그로 · 실행기 안의 CPython (같은 프로세스)
//   · jdh run 은 JDH 의 파이썬 (sdk\python) · build exe 는 파이썬을 EXE 에 넣고 처음 실행 때 <이름>_data\python 에 풂 (Windows 약 +23 MB · 리눅스 약 +23 MB · 맥 약 +41 MB = 두 CPU 것) — 받는 사람은 파이썬을 깔지 않아도 됨
//   · 게임에 들어가는 .py = 모듈만 (Use 한 파일 + 그 파일들이 import 하는 프로젝트 .py · 꾸러미 __init__.py) — 서버 쪽 .py (server.py 등) · 쓰지 않는 .py 는 넣지 않음 · importlib · __import__ 처럼 실행 때 정해지는 이름은 못 찾음
//   · HTML · APK = Pyodide (브라우저용 CPython 3.13) 를 게임 HTML 에 그대로 넣음 (+약 7 MB · 인터넷 없이 · 처음 몇 초 「Python …」) · Lite 에서는 안 됨 (검사 오류)
//   · import jb — jb.read_text("data/a.txt") · jb.read_bytes(경로) (프로젝트 파일 · 없으면 FileNotFoundError) · jb.log(…) (로그) · jb.call("별칭.함수", 인자…) (Use 한 .jbl 의 func 를 부름 · 그 함수의 오류 = 파이썬 RuntimeError)
//   · pip 꾸러미 = lib/site/ 폴더 (sys.path · pip install --target lib/site 꾸러미) — 통째로 게임에 들어감 · 순수 파이썬 꾸러미만 어디서나 · C 확장 (numpy 등) 은 실행 파일에서만 (내보내는 OS 용 휠 · 파이썬 3.13)
//   잠그기 (검수한 그대로만 돌게): 검수가 끝나면 프로젝트 폴더에서  jdh lock  → jdh.lock 이 생김 (JDH 판 · 파이썬 판 · 꾸러미와 라이선스 · 파일마다 해시)
//   · 그 뒤로 파일 · 꾸러미 · JDH 판이 하나라도 다르면 jdh run · build · Dev. 의 ▶ 가 거절함 · 무엇이 바뀌었는지 = jdh verify · 다시 검수했으면 jdh lock · 풀기 = jdh.lock 을 지움
//   · 잠긴 프로젝트에서는 py.exec · py.eval · js.exec · js.eval 을 쓸 수 없음 (글자로 만든 코드는 검수할 수 없음) · 파이썬 서버는 JDH 에 든 파이썬으로만 돎
//   · jdh.lock 까지 고칠 수 있는 사람은 막지 못함 → jdh lock 이 보여 주는 해시를 검수자가 따로 적어 두고 jdh verify 의 해시와 비교
//   · EXE 옆 <이름>_data 폴더의 코드 파일 (.jb · .jbl · .py · .js …) 은 모든 게임에서 쓰지 않음 (저장한 데이터 · 그림 · 설정만 읽음)
//
// ── 변수 집 · JS · 다른 언어 파일 실행 (0.10.2 · EXE) ──
//   jaw.setVarHouse(b);            공유 버퍼 b 를 변수 집으로 (한 번만) — var house int call hp = 100;  (run 안 · int · float · bit · matrix[행, 열])
//                                · 집 변수는 보통 변수처럼 쓰고 버퍼 안에 삶 · C · 파이썬 · JS 가 이름으로 같은 자리를 읽고 씀 · 같은 이름 · 같은 형식이면 다시 선언해도 같은 자리 (값 그대로)
//   Use js "lib/x.js" call m;      JS 파일의 맨 위 function (모듈이면 export function) 을 명령어로 — 값은 파이썬과 같은 규칙 · 공유 버퍼 = ArrayBuffer · Use js call js;  js.exec("코드")  js.eval("식") → 값  js.set("이름", 값)  js.get("이름")
//   jaw.setup("ai.py");  jaw.sendto("phys.c");   .py · .js · .c · .cpp 파일도 .jb 처럼 실행 (흐름 · 프로젝트 어느 폴더든) · project.jbs 의 main 도 .py · .js · .c 가 됨
//                                · .c · .cpp 는 JAW_MAIN { … } 부터 · .py · .js 는 파일 맨 위부터 · C · JS 는 jdh run · build 로 (실행기에 같이 컴파일)
//   JawHelper — C: #include "JawHelper.h" · 파이썬: from JawHelper import … · JS: import { … } from "JawHelper"
//     setUpJaw("파일")  = jaw.setup  ·  sendJaw("파일") = jaw.sendto (이 흐름은 끝)  ·  jawWait(ms) = jaw.wait (오래 도는 반복문에 꼭)
//     jawVar("hp") 집 변수 (C: jawVarInt · jawVarFloat · jawVarBit · jawVarMatrix(이름, 행, 열) → 포인터 · 파이썬: .value · 행렬은 numpy · JS: 형식 배열 [0])
//     jawHouse(바이트) 집 (없으면 만듦 · 시작 파일이 C · 파이썬 · JS 일 때)
//     전송: transmittToOther("id", 값, "형식") · isTransmitted("id") (bit · 아직 읽지 않은 것이 있음) · transmittType("id") (온 형식) · transmittContent("id", "형식") (그 형식의 값 · 읽으면 isTransmitted = 0)
//           JB 는 jaw.transmittToOther("id", 값, 형식); (값 = 변수 · 식 · 형식을 빼면 string) · jaw.isTmed("id") · jaw.TmCn("id", 형식) — 모든 언어 · 모든 파일이 같은 우편함 (id 마다 가장 최근 것 하나) · 형식이 다르면 오류 (파이썬 · JS 에서는 잡을 수 있는 예외)
//     엔진 명령 바로: C jawCall("DisPlayer.setObjPos", "[\"hero\", [1, 2]]") · jawGet(…, out, n) (값 = JSON) · jawUse("DisPlayer", "dis")
//                     파이썬 · JS: jaw.DisPlayer.setObjPos("hero", [1, 2]) · jaw.use("SeongBin", "cam") → jaw.cam.… · jaw.call("라이브러리.명령", …)
//   · 흐름은 run 처럼 제 스레드 · 한 번에 하나만 돎 (전역 잠금) · 집 변수는 차례가 바뀔 때 · C · 파이썬 · JS 를 부르기 앞뒤에 맞춤
//   · JS 엔진 (QuickJS) 은 JS 를 쓰는 게임에만 들어감 (+약 0.7 MB) · HTML · APK · Lite 에서는 아직 안 됨
//
// ── JSON 저장 ──────────────────────────
//   jaw.setJson("id", 값);           값을 id 로 담아 둠 (그때의 복사본) — 숫자 · 문자열 · 행렬 · 리스트 · compound
//                                    [ … ] 를 바로 쓰면 compound:  jaw.setJson("save", [3, "Lee", [10, 20]]);
//                                    · 같은 id 로 다시 쓰면 바뀜
//   jaw.genJson("경로.json", "id");   담아 둔 값을 JSON 파일로 저장   → [3,"Lee",[10,20]]
//                                    · 숫자 → 숫자 · 문자열 → "…" · 리스트 · compound → [ … ]
//                                    · 행렬: 한 줄이면 [x, y], 여러 줄이면 [[…], […]]
//                                    · 경로: 프로젝트 기준 (./ 로 시작하면 이 파일 기준) · 폴더/이름.json 가능 · 있으면 덮어씀
//                                    · 편집기: 프로젝트에 .json 파일이 생김 (탐색기 · 저장해야 남음)
//                                    · C 실행 파일: 실행한 폴더 기준으로 씀 · 내보낸 HTML: 파일을 내려받음
//   jaw.loadJson("경로.json", "변수");  JSON 파일을 읽어 compound 변수에 넣음 (원래 값은 바뀜)
//                                    var compound call sav;   jaw.loadJson("save/s.json", "sav");   print(sav[2]);
//                                    · 변수 이름은 "따옴표" 로 · 그 변수는 compound 여야 함
//                                    · [ ] → compound · 숫자 · 문자열 그대로 · true/false → 1/0 · null → 0
//                                    · 행렬로 저장했던 [x, y] 도 compound 로 읽힘 (sav[3][1] 처럼 꺼냄)
//                                    · 맨 바깥이 [ ] 가 아니면 [값] 으로 · { } (객체)는 읽지 않음 (오류)
//                                    · 이번 실행에서 genJson 으로 쓴 파일도 바로 읽음 · C 실행 파일은 실행한 폴더 기준
//
// ── JWST (자우스트 · 0.11.1) — 글을 담는 작은 저장 형식 ──────────────────────────
//   typeSet{ word = w; n <int); }   data{ w:ramen/n:3; w:trailer/n:1 }     ; 항목 · / 칸 · : 이름과 값 · // 주석
//   · 빈칸과 엔터는 같음 (이어 쓰나 줄을 나누나 같은 자료) · typeSet (줄임말 · <형식) 고정) 은 없어도 됨
//   · 한 항목에 자료 여럿: 같은 이름이 다시 나오면 다음 자료   data{ w:I/w:ate/w:ramen/k:food }
//   · 소켓 { }: 칸과 다른 소켓을 담음 (64겹까지)   data{ {l:en/{w:We}{w:ate}} #ramen{w:ramen/n:3} }
//   · 소켓의 번호는 1 부터이고 지워도 바뀌지 않음 (결번) — 건너뛸 때만 7{…} · 7#이름{…} · 끝의 9/ = 9 번까지 썼음
//   · #이름{…} = id → 어디에 있든 "id/#이름/칸" 으로 바로 (칸으로 적은 id:이름 도 같음)
//   · 글자 / ; : { } < 는 <;) 처럼 < ) 안에 (여러 글자도 <AC/DC)) · 줄바꿈 = <n) · 앞뒤에 남길 빈칸 = < )
//   jaw.addJWST("id", "w:%word%/n:%n%");   자동 작성: 항목을 뒤에 붙임 (없으면 만듦) · "/" 로 시작 = 마지막 항목에 이어 붙임 · "id/2" 처럼 소켓을 적으면 그 안에 · as n = 더한 번호
//                                    · %변수% 의 특수 글자는 저절로 싸 줌 · 리스트 · 행렬 · compound · comp · quatro · data 도 · 글자 % 는 %%
//   jaw.setJWST("id", "data{…}");          글 전체를 담음 · 계산해서 만든 글 (받은 글 등) 속의 %이름% 은 바꾸지 않고 오류
//   jaw.setJWST("id/1/3/k", "음식");       칸 하나를 더하거나 바꿈 (값 그대로) · 자리가 소켓이면 그 안쪽을 새로 씀
//   jaw.removeJWST("id/1/3");              소켓이나 칸을 지움 → 결번   jaw.packJWST("id") 번호를 1 부터 다시 매김
//   jaw.loadJWST("a.jwst", "id");   jaw.genJWST("a.jwst", "id");      파일 → id (파일 속 %변수% 도 바뀜) · id → 파일 · 끝에 칸 수를 적으면 들여 씀 genJWST("a.jwst", "id", 4) (빼면 작게 붙여 씀)
//   jaw.openJWST("big.jwst", "id");   jaw.closeJWST("id");      큰 파일을 담지 않고 엶: 맨 바깥 항목의 자리만 적어 두고, 읽을 때 그 항목만 읽음 (128 MB 파일 = 메모리 12 MB)
//                                    · 읽는 명령은 그대로 readJWST("id/5000/1/w") · countJWST · nextJWST · hasJWST · placeJWST · textJWST("id/5000", 4) · "id/#이름" 은 맨 바깥 항목의 이름만
//                                    · 읽기만 함 (고치려면 loadJWST) · 파일 속 %변수% 는 연 때의 값 · 항목 안의 잘못은 그 항목을 읽을 때 오류
//   jaw.readJWST("id/1/3/w"[, 형식]) as 변수;    자리 = 문서 / 소켓 번호들 / 칸 · "id/#이름/w" · 칸을 빼면 compound 로
//                                    · 형식 = 적은 형식 → typeSet 의 형식 → 받는 변수의 형식: 같은 1 을 int · bit · string … 으로 돌려씀
//                                    · 맞지 않으면 오류 (int 인데 0.1)
//   jaw.countJWST("id") · ("id/1") 안의 소켓 수   jaw.hasJWST("자리") → 1/0   jaw.textJWST("id") → JWST 글 · textJWST("id", 4) 들여 쓴 글 · textJWST("id/1", 4) 소켓 하나만
//   jaw.nextJWST("id/1", n) → n 다음에 있는 번호 (없으면 0 · 결번을 건너뛰는 반복)   jaw.placeJWST("id/#이름") → "id/1/3"
//
// ── 라이브러리 (.jbl, lib/ 폴더) ───────
//   Lib id greet parent base;    id 로 구분, parent 는 선택
//   var / func 만 정의 — 부모의 함수·변수를 그대로 물려받음
//   func hello(string who){ ... }
//   다른 파일에서:  Use greet call g;   g.hello("x");
//   func int add(int a, int b){ returnVal(a + b); }
//                                값을 돌려주는 함수 — func 다음에 돌려줄 형식 (int float string bit matrix[행, 열] list compound)
//   다른 파일에서:  var int call s = g.add(1, 2);   print(g.add(3, 4) * 2);
//   · returnVal(값) 없이 끝나면 0 / "" / 빈 리스트 / 0 행렬 · 문장으로 g.add(1, 2); 처럼 불러도 됨 (값은 버림)
//   · 매개변수 · 돌려주는 값에 list · compound · matrix[행, 열] 도 됨 — 넘기고 받을 때 복사 (함수 안에서 바꿔도 넘긴 변수는 그대로)
//       func compound hit(compound mon, int dmg){ mon[2] = mon[2] - dmg; returnVal(mon); }
//       func matrix[1, 2] mid(matrix[1, 2] a, matrix[1, 2] b){ returnVal([(a[0, 0] + b[0, 0]) / 2, (a[0, 1] + b[0, 1]) / 2]); }
//       var compound call p = ["피카츄", 35]; p = g.hit(p, 10);   g.hit(["꼬부기", 44], 3); 처럼 [ … ] 를 바로 넘겨도 됨
//     · 돌려받은 리스트 · compound 는 변수에 넣거나 print · 다른 함수에 넘겨 씀 (g.f()[1] 처럼 바로 꺼내기는 아직 안 됨)
//   · 식 안에서 부른 함수는 기다리지 않고 끝까지 한 번에 실행
//     → 그 안에서는 wait · dis.waitF · moveObj … for · sendto 를 쓸 수 없음
//
// ── 내장 라이브러리 ────────────────────
//   jawbreaker   이 설명서
//   DisPlayer    화면 라이브러리 → DisPlayer.jbl 참고   (Use DisPlayer call dis;)
//   colliders    DisPlayer 하위 · 속도 → colliders.jbl 참고   (Use colliders call col;)
//   Canvas       DisPlayer 하위 · 입력 (클릭 · 마우스) · 장면 → Canvas.jbl 참고   (Use Canvas call can;)
//   Magellan     DisPlayer 하위 · 이미지 · 텍스쳐 · 소리 파일 → Magellan.jbl 참고   (Use Magellan call mag;)
//   soundMaster  Magellan 하위 · 스피커 · 효과음 · 공간 음향 → soundMaster.jbl 참고   (Use soundMaster call sou;)
//   SeongBin     Canvas 하위 · 카메라 → SeongBin.jbl 참고   (Use SeongBin call seo;)
```

## 부록 · Zerver

```jb
// Zerver — 네트워크 · 서버 · 웹 API 내장 라이브러리 (읽기 전용 설명서)
//   Use Zerver call zer;   (예전 jaw.connect · jaw.host … 는 모두 zer. 로 옮겼습니다)
//
// ── 밖의 프로그램 (백엔드) 과 주고받기 — JS · Python · C# 등 ──
//   zer.connect("p", "ws://127.0.0.1:7000");   따로 띄운 백엔드에 연결 (웹 · EXE · 기다리지 않음)
//   zer.spawn("p", "node", ["back.js"]);       프로그램을 띄워 표준 입출력으로 연결 (EXE 만)
//   zer.ask("p", "score", [3, 4]) as ("v");    백엔드의 함수를 부르고 답을 v 에 (10초까지 기다림)
//   zer.emit("p", "hit", [10, 20]);            알림을 보냄 · zer.receive("p") as ("e"); 다음 알림을 기다림 → e = [이름, 값]
//   zer.disconnect("p");   식: zer.peerOn("p") (연결됨 1) · zer.peerMsgs("p") (쌓인 알림 수)
//   zer.ping("p")   서버까지의 핑 ms (클라이언트 · connect · spawn · -1 = 아직 모름 · 처음 물은 뒤부터 2초마다 잼 · 서버는 jb · node · python · php · C# 도우미 모두 답함)
//   백엔드 쪽 도우미: JDH 설치 폴더의 sdk/bridge (jdh_bridge.js · jdh_bridge.py · jdh_bridge.php · JdhBridge.cs)
//
// ── 서버 (server.bat) — HTML · APK · EXE 게임이 zer.connect 로 접속 ──
//   만들기: 새 프로젝트 → 「새 서버」 (JawBreaker · Node.js · Python · PHP) · 명령은 jdh new server 이름 [jb | node | python | php] (있는 프로젝트 폴더면 그 프로젝트를 서버로 지정)
//           서버 프로젝트 = main 이 server.jb · server.js · server.py · server.bat 으로 돎 (run.bat 없음 · 두 번 누르거나 Dev. 의 ▶ · 주소가 창에 나옴 · Ctrl+C 로 끝) · 게임은 다른 프로젝트 (「새 프로그램」)
//           평소에는 이 프로젝트 폴더에서 server.bat (또는 Dev. 의 ▶) — 고친 코드 · 설정이 바로 반영됨
//           서버 EXE (다른 PC 에 하나로 건넬 때): jdh build exe 로 서버 프로젝트를 EXE 하나로 (server.bat 처럼 콘솔 창 · dis 를 쓰면 모니터 창 · serverSettings.json 은 EXE 옆 파일이 먼저)
//             node · python · php 서버도 됨 — EXE 가 프로젝트를 <이름>_data/ 에 풀고 그 PC 의 node · python · php 로 돌림 (상호 운용 · 깔려 있어야 함)
//   jb 서버 (EXE 실행기 · 웹 · HTML · APK 에서는 열 수 없음):
//   zer.host("srv", 7000);                     서버를 엶 (모든 주소 · 같은 네트워크의 휴대폰도 · 처음이면 방화벽이 물을 수 있음)
//   zer.receive("srv") as ("m");               다음 것을 기다림 → m = [종류, 연결번호, 이름, 값, 요청번호]
//                                · 종류: "open" (이름 = 보낸 곳) · "close" · "ev" (알림 · 값) · "call" (함수 · 값 = [인자] · 요청번호)
//   zer.reply("srv", m[5], 값);   zer.replyErr("srv", m[5], "메시지");   ask 에 답함 (오류면 그 클라이언트의 그 줄 오류)
//   zer.emit("srv", "알림", 값);  모두에게 · zer.emitTo("srv", 연결번호, "알림", 값);  한 명에게 · zer.disconnect("srv"); 닫음
//   게임 (클라이언트): zer.connect("srv", "ws://192.168.0.5:7000"); 그다음은 위의 ask · emit · receive 그대로
//   · APK 는 zer.connect 가 있으면 인터넷 권한 · ws:// 허용을 넣음 · https 로 연 페이지는 ws:// 에 접속하지 못함 (wss:// 필요)
//   HTTP: 브라우저 · curl 의 요청도 받음 → m = ["http", 0, 경로, [방법, 본문, 머리], 요청번호] · zer.reply = 200 · zer.respond("srv", m[5], 404, "없음");
//   (0.10.1) 답에 머리 붙이기 · 받은 머리 읽기 (로그인 · 쿠키 · 다른 주소로 보내기)
//     zer.setHeader("srv", m[5], "Set-Cookie", "sid=" + 토큰 + "; HttpOnly; Secure; SameSite=Lax; Path=/");   reply · respond 앞에 (여러 번 = 여러 줄)
//     zer.setHeader("srv", m[5], "Location", "/me");  zer.respond("srv", m[5], 302, "");   다른 주소로 보내기
//     zer.setHeader("srv", m[5], "Content-Type", "text/html; charset=utf-8");   정하면 엔진의 Content-Type 대신 · Cache-Control 등도
//     zer.getCookie(m[4][3], "sid") · zer.getHeader(m[4][3], "User-Agent")   받은 머리에서 (없으면 "" · 이름은 대소문자 무시)
//     · Content-Length · Connection · Transfer-Encoding 은 엔진이 정함 · 값에 줄바꿈 넣기 안 됨 (오류) · 이미 답한 요청이면 아무것도 안 함
//     · 쿠키는 정적 파일과 같은 서버 (zer.serve) 에서 쓰면 간단함 · 다른 주소의 페이지가 쿠키를 보내려면 zer.cors 에 그 주소를 적음 ("*" 로는 안 됨)
//   일 나누기: jaw.setup("chat.jb"); 로 띄운 파일에서 zer.receiveFor("srv", "chat") as ("m");  그 키만 (종류 · 함수 · 알림 · HTTP 경로 · [키, …])
//   zer.reconnect("srv");   같은 주소로 다시 (끊긴 뒤 · disconnect 뒤도) · 클라이언트도 zer.receiveFor("srv", "알림") 으로 그 알림만
//   zer.handle("srv", "GET /api/score", score);   (0.10.1) 그 키 (receiveFor 와 같음 · [키, …]) 의 것을 받을 때마다 함수(m) 를 부름 — 받기 반복을 엔진이 대신
//       func string score(compound m){ returnVal("점수 " + hits); }   func(compound) string 이면 돌려준 글자로 답함 (HTTP 200 · ask 의 reply) · func(compound) 이면 직접 zer.reply · respond
//       zer.handle("srv", ["open", "close"], func(compound m){ print(m[1] + " " + m[2]); });   익명 함수도 됨 · HTTP 경로는 zer.route 로 정한 것만 그 이름 (정하지 않으면 키가 맞지 않음)
//       처리기마다 실행 하나 (run 과 같음 · 하나씩 차례로) · 글자를 돌려주는 처리기 안에서는 기다리는 명령을 못 씀 (바로 답함) · 끊겨도 오류 없이 기다림 (reconnect 하면 이어서)
//       클라이언트도: zer.handle("srv", "chat", onChat);  — 웹 (Lite · HTML) 은 클라이언트 알림만 (서버는 EXE)
//   서버가 보낸 { } → [["이름", 값], …] — c["이름"] 으로 꺼내고 c["이름"] = 값; 으로 바꿈 (없으면 덧붙임) · compound 에만
//
// ── 보안 서버 · 지키기 · API 경로 (EXE) ──
//   zer.hostTls("srv", 7443, "cert.pfx", "비밀번호");   https · wss 로 엶 (EXE · Windows · 리눅스 (OpenSSL) · 인증서는 프로젝트 파일이나 디스크) · 그 밖은 host 와 같음
//   zer.hostTls("srv", 443, "fullchain.pem", "privkey.pem");   PEM 인증서 + 개인 키 (Let's Encrypt 가 주는 꼴 · 내용으로 구분)
//     · 디스크에서 읽은 인증서는 한 시간마다 바뀌었는지 보고 바뀌었으면 새 접속부터 새 인증서 (서버를 다시 켜지 않음 · 못 읽으면 옛 것 그대로)
//   zer.limit("srv", 1048576, 20);   본문 · 메시지 최대 바이트 (0 = 기본 16MB) · 보낸 곳마다 초당 새 접속 · 연결마다 초당 메시지 (0 = 제한 없음)
//   zer.route("srv", "GET /api/score");   받을 HTTP 경로 (정하면 나머지는 404) · "/api/*" = 그 아래 모두 · 받은 것의 이름 = 이 글자 (receiveFor 의 키)
//   zer.serve("srv", "/", "public");   그 폴더의 파일을 그 경로로 (0.10.1 · GET · HEAD) — 파일이 있으면 엔진이 바로 보냄 (JB 코드의 차례를 기다리지 않음 · 밴 · route 와 상관없음) · 없으면 지금처럼 receive 로
//                                · 폴더/ = 폴더/index.html · 끝에 / 가 없는 폴더는 / 를 붙여 다시 (301) · ETag → 304 · 점으로 시작하는 이름 (.env 등) · .. 는 막음
//                                · 프로젝트 폴더로 돌리면 디스크에서 (고치면 바로) · EXE 면 EXE 에 든 파일 · 여러 경로 가능 (zer.serve("srv", "/docs", "manual"))
//   zer.cors("srv", "https://forum.example.com");   그 주소의 웹 페이지만 이 서버를 읽게 (쿠키 허용 · 여러 개는 빈칸으로) · "*" = 누구나 (기본) · "" = 끔 (같은 주소만)
//                                · 모든 답 (정적 · reply · respond · 오류) 에 엔진이 붙임 · 미리 묻기 (OPTIONS) 는 엔진이 바로 답함
//   zer.every("srv", "tick", 1000);   1초마다 receive 에 ["timer", 0, "tick", 0, 0] · zer.after("srv", "save", 5000); 5초 뒤 한 번 · zer.stopTimer("srv", "tick");
//                                · 같은 이름은 바꿈 · 10ms 이상 · 서버마다 256개 · 늦으면 한 번만 (몰아서 여러 번 넣지 않음) · 일 나누기: zer.receiveFor("srv", "timer") 를 쓰는 파일
//
// ── 서버 설정 serverSettings.json · 서버 데이터 (모니터) ──
//   {"port": 7000, "host": "0.0.0.0", "maxPacket": 1048576, "perSec": 20, "maxClients": 100, "pfx": "", "password": "", "upnp": false}
//     host "127.0.0.1" = 이 PC 만 · maxPacket = 패킷 (HTTP 본문 · 메시지) 최대 바이트 (0 = 16MB) · perSec = 보낸 곳마다 초당 새 접속 · 연결마다 초당 메시지 · maxClients = 동시 접속 · pfx (+ password) 또는 cert + key (PEM) = https · wss
//     upnp = true: PortBreaker — 켤 때 공유기에 포트를 열고 (UPnP · 2시간 · 켜진 동안 다시) 끌 때 닫음 (EXE 만 · 통신사 NAT · 이중 공유기면 안 됨 · 진단 = jdh port · Dev. ☰ 「포트 열기」)
//     jb · node · python · php 서버가 모두 읽음 (node · python · php 는 sdk/bridge 의 serve() · pfx · cert 는 jb · node 만)
//   zer.start("srv");   serverSettings.json 대로 서버를 엶 (EXE 만) · zer.host · hostTls 도 port · pfx 를 뺀 지키기는 이 파일을 따름
//   식 (dis 로 모니터를 직접 그릴 때): zer.clients("srv") 접속 수 · zer.ping("srv") 평균 핑 ms · zer.ping("srv", 연결번호) 그 접속 (-1 = 아직 모름 · 2초마다 잼)
//     zer.conns("srv") → [[연결번호, "보낸 곳", 핑, "id"], …] · zer.stats("srv") → [["이름", 값], …] — s["clients"] · s["maxClients"] · s["maxPacket"] · s["perSec"] · s["ping"]
//       · s["received"] · s["sent"] · s["http"] · s["blocked"] (maxClients 로 막음) · s["static"] (zer.serve 가 보낸 파일) · s["queued"] · s["uptime"] (초) · s["port"] · s["tls"] · s["tlsReloads"] (인증서를 다시 읽은 횟수) · s["avgMs"] · s["p95Ms"] (최근 요청 1024 개의 평균 · 95% 가 이 안에 답함 · ms · 받은 때부터 답할 때까지) · s["slowMs"] · s["slowPath"] (가장 느렸던 것 · 200ms 를 넘으면 콘솔에 ⚠)
//     · 모니터: jaw.setup("monitor.jb"); 로 띄운 파일에서 jaw.wait(500) 마다 읽어 dis 로 그림 (zer.receive 가 기다리는 동안에도 돎)
//
// ── 서버 콘솔 · 강퇴 · 밴 (EXE · server.bat 창 · node · python · php 도우미도) ──
//   서버 창에 명령을 쳐 넣음: /help · /list (접속 번호 · 주소 · id · 핑) · /kick 번호|id · /banip IP|번호 · /banid id|번호 · /unban IP|id · /bans
//   그 밖의 줄은 zer.receive 에 ["console", 0, "줄", 0, 0] (receiveFor 키 "console") — /give 같은 내 명령은 여기서 직접
//   zer.setId("srv", 연결번호, "id");   그 연결에 이름을 붙임 (로그인 때 받은 이름 등) — /list · /kick · /banid 에 씀 · 밴된 id 면 바로 끊음
//   zer.kick("srv", 연결번호);   강퇴 · zer.banIp("srv", "IP" 또는 연결번호); · zer.banId("srv", "id" 또는 연결번호); · zer.unban("srv", "IP 또는 id");
//   식: zer.idOf("srv", 연결번호) → 붙인 id ("" = 없음) · zer.bans("srv") → [["ip", "1.2.3.4"], ["id", "bob"], …] · zer.conns 의 넷째 = id
//   · 밴 목록은 data/bans.json ({"ip": [...], "id": [...]}) 에 남아 서버를 다시 켜도 그대로 · 밴된 IP 는 접속 (WebSocket · HTTP 403) 부터 막음
//   · JawBreaker Dev. 의 ▶ 로그 창에서는 칠 수 없음 — server.bat · 설정 「실행 콘솔을 따로 창으로 띄움」 의 창에서
//   · node: b.console(line => …) · b.setId(peer, "id") · b.kick · b.banIp · b.banId · b.unban · b.bans()  · python: b.console · b.set_id · b.kick · b.ban_ip · b.ban_id · b.unban · b.bans()  · php: $b->console(fn($line) => …) · $b->setId($peer, "id") · $b->kick · $b->banIp · $b->banId · $b->unban · $b->bans()
//
// ── 웹 API 부르기 (웹 · HTML · APK · EXE) ──
//   var string call body = "";   zer.get("https://api.example.com/x") as ("body");   본문 (30초까지 기다림)
//   var compound call r = [];    zer.request("POST", "https://…", 값, "Authorization: Bearer …") as ("r");   → [상태, 본문]
//                                · 받는 변수: string = 본문 · int = 상태 · compound = [상태, 본문 (JSON 이면 값 · { } → [["이름", 값], …])]
//                                · 값이 글자가 아니면 JSON 으로 보냄 (Content-Type: application/json) · 머리는 "이름: 값" 을 줄바꿈으로
//                                · 웹 · HTML · APK 는 브라우저 규칙: 서버가 CORS 를 허용해야 읽음 · https 페이지에서 http 는 안 됨
```

## 부록 · Store

```jb
// Store — 저장 내장 라이브러리 (읽기 전용 설명서) · 서버의 사용자 · 점수 · 기록 등을 꺼져도 남게
//   Use Store call db;
//
// ── 이름 → 값 (모음 · 키) ──
//   db.set("users", "lee", 값);           모음 users 에 키 lee 로 넣음 (있으면 바꿈 · 값은 숫자 · 글자 · 리스트 · compound)
//   db.get("users", "lee") as ("v");      꺼냄 → 받는 변수의 형식으로 (없으면 그 형식의 기본값: 0 · "" · [])
//   db.remove("users", "lee");            지움
//   db.keys("users") as ("k");            키 목록 → compound ["lee", "kim", …]
//   식: db.has("users", "lee") (있으면 1) · db.count("users") (키 수)
//
// ── 차례로 쌓기 (기록 · 채팅) ──
//   db.append("log", 값);                 맨 뒤에 덧붙임
//   db.items("log") as ("c");             쌓인 것 모두 → compound · 식: db.length("log") (쌓인 수)
//   db.clear("log");                      그 모음을 모두 지움 (키 · 쌓인 것 · 파일)
//
// ── 일부만 · 한 칸만 (글이 많은 게시판 · 긴 기록) ──
//   db.itemsRange("log", 시작, 개수) as ("c");   쌓인 것의 일부 → compound (번호는 1 부터 · 음수 = 뒤에서: -20, 20 = 마지막 20개)
//   db.keysRange("users", 시작, 개수) as ("k");  키 목록의 일부 (넣은 차례)
//   db.itemAt("log", 번호) as ("v");            쌓인 것 하나 (-1 = 마지막 · 없으면 기본값)
//   db.update("posts", "123", "views", 값);     [["이름", 값], …] 꼴 값의 한 칸만 바꿈 (없으면 덧붙임 · 키가 없으면 새로 만듦)
//   db.flush("log");                            지금까지 쓴 것을 디스크까지 확실히 (EXE · 보통은 안 써도 됨)
//
// ── 어디에 저장되나 ──
//   EXE (jdh run · 서버 EXE · 게임 EXE): 실행 폴더의 data/<모음>.json + data/<모음>.log (jdh run 은 build/jdh/run/<이름>_data/data · EXE 는 <EXE 이름>_data/data)
//     · 쓸 때마다 .log 에 한 줄만 덧붙임 (모음이 커도 빠름) · .log 가 .json 보다 커지면 .json 으로 합침 (.tmp 에 쓴 뒤 바꿔 넣음)
//     · 쓰는 도중 꺼져도 마지막 한 줄만 잃음 · 파일 가운데가 깨졌으면 그 줄 오류
//   웹 · HTML · APK: 그 기기의 브라우저 저장 공간 (프로젝트 이름마다 따로 · 지우면 사라짐)
//   · 모음 이름은 글자 · 숫자 · _ · - (64자까지) · 값은 JSON 으로 한 번 돌려 넣음 (행렬 → 목록 · data → 16진수 글자)
//   · 비밀번호는 그대로 넣지 말고 sha256Str(randomToken(16) + 비밀번호) 처럼 섞어서
```

## 부록 · Neuron

```jb
// Neuron — 머신러닝 내장 라이브러리 (0.11.1) (읽기 전용 설명서) · 예시를 보여 주면 규칙을 스스로 찾는 신경망
//   Use Neuron call nn;
//
// ── 머신러닝은 어떻게 작동하나 ──
//   보통 프로그램: 사람이 규칙을 씀 (if [x > 0]{ … }) → 컴퓨터가 따름
//   머신러닝: 사람은 예시 (입력 → 정답) 만 줌 → 컴퓨터가 규칙 (숫자 = 가중치) 을 맞춰 감
//
//   1. 뉴런 하나:  출력 = 활성화(w1·x1 + w2·x2 + … + b)
//      입력마다 곱하는 수 w (가중치) 와 더하는 수 b (편향) 가 "배우는 것" 의 전부
//      활성화 = 직선을 굽히는 함수 (relu · tanh · sigmoid) — 없으면 층을 몇 개 쌓아도 직선 하나와 같음
//   2. 층: 뉴런 여럿이 같은 입력을 봄 · 층을 쌓으면 앞 층의 출력이 다음 층의 입력
//      [2, 8, 1] = 입력 2개 → 숨은 뉴런 8개 → 출력 1개 (가중치 2×8 + 8 + 8×1 + 1 = 33개)
//   3. 예측 (앞으로): 입력을 층마다 통과시켜 출력을 얻음
//   4. 손실: 예측이 정답과 얼마나 다른지를 숫자 하나로 (nn.loss) — 0 에 가까울수록 잘 맞음
//   5. 역전파 (뒤로): 손실을 줄이려면 가중치마다 어느 쪽으로 얼마나 움직여야 하는지 (기울기) 를
//      출력에서 입력 쪽으로 거꾸로 계산 (미분의 연쇄 법칙)
//   6. 경사 하강: 가중치를 기울기 반대쪽으로 조금 (배우는 속도 만큼) 옮김 → 손실이 줄어듦
//      Neuron 은 Adam (기울기의 평균 · 크기를 기억해 가중치마다 걸음을 맞추는 방법) 을 씀
//   7. 3 ~ 6 을 데이터 전체에 한 번 = 1 세대 (epoch) · 수백 ~ 수천 세대를 되풀이하면 규칙이 가중치에 남음
//      한 번에 몇 개씩 묶어 기울기를 평균 (미니 배치 · nn.setBatch) · 세대마다 순서를 섞음
//
//   주의 — 과적합: 데이터를 외워 버려 처음 보는 입력에 틀림 (데이터를 늘리거나 모델을 작게)
//          입력 크기: 입력은 대략 -1 ~ 1 일 때 잘 배움 — Neuron 은 정규화로 저절로 맞춤 (nn.setNormalize · 기본 켬)
//          배우는 속도: 너무 크면 손실이 튀거나 오류 · 너무 작으면 느림 (0.001 ~ 0.1 에서 고름)
//
// ── 모델 만들기 ──
//   nn.setModel("m", [2, 8, 1], "tanh", "sigmoid");
//       층 크기 (list · 첫째 = 입력 수 · 마지막 = 출력 수 · 가운데 = 숨은 층 · 층 16개 · 한 층 4096 까지)
//       숨은 층 활성화: "relu" (빠름 · 깊은 모델) · "tanh" (부드러움 · 작은 모델) · "sigmoid"
//       출력 활성화 (무엇을 맞히나에 따라 고름 · 손실도 함께 정해짐):
//         "sigmoid"  예 / 아니오 — 출력마다 0 ~ 1 (확률) · 이진 교차 엔트로피
//         "softmax"  여럿 중 하나 — 출력 합이 1 (종류마다 확률) · 교차 엔트로피 · 출력 2개 이상
//         "linear"   숫자 맞히기 (회귀) — 범위 없음 · 평균 제곱 오차
//       같은 이름이면 새 모델로 바뀜 (데이터도 비움) · 가중치는 무작위로 시작 (nn.setSeed)
//   nn.setLearnRate("m", 0.01);    배우는 속도 (기본 0.01)
//   nn.setBatch("m", 32);          미니 배치 크기 (기본 32 · 데이터 수보다 크면 한 번에 전부)
//   nn.setSeed(1);                 난수 씨앗 — 그 뒤에 만드는 모델의 처음 가중치와 섞는 순서가 정해짐
//                                  · 같은 씨앗 · 같은 데이터면 EXE · 웹 · HTML · APK 어디서나 같은 결과 (기본 1)
//   nn.removeModel("m");           모델을 지움
//
// ── 데이터 · 배우기 ──
//   nn.addData("m", 입력, 정답);   예시 하나 — 입력 = 숫자 · list · 행렬 (수가 입력 층과 같아야 함)
//                                  · 정답 = 출력 층과 같은 수의 숫자 · softmax 는 번호 하나 (1 부터) 로도 됨 → 그 칸만 1
//   nn.clearData("m");             모은 데이터를 모두 지움 (가중치는 그대로)
//   nn.train("m", 세대 수);        모은 데이터로 그만큼 배움 — 끝날 때까지 다음 줄로 가지 않음
//                                  · 게임 안에서는 프레임마다 조금씩: loop{ nn.train("m", 5); dis.waitF(1); } → 화면이 멈추지 않음
//
// ── 쓰기 (예측) ──
//   nn.predict("m", 입력) as ("out");   out 이 list · compound 면 출력 전부 · float 면 첫 출력
//   식: nn.classify("m", 입력)         예측한 번호 (int) — softmax = 가장 큰 칸의 번호 (1 부터) · 출력 하나인 sigmoid = 0 · 1 · linear = 반올림
//
// ── 값 (식) ──
//   nn.loss("m")          마지막 세대의 평균 손실 (float)
//   nn.accuracy("m")      모은 데이터에서 맞힌 비율 0 ~ 1 (float · sigmoid = 0.5 를 기준으로 · softmax = 가장 큰 칸 · linear 는 0)
//   nn.dataCount("m")     모은 데이터 수 (int)
//   nn.epochCount("m")    지금까지 배운 세대 수 (int)
//
// ── 저장 · 불러오기 ──
//   nn.exportModel("m") as ("s");    모델 (층 · 활성화 · 가중치 · 배운 세대) → JSON 글자 (string 변수)
//   nn.importModel("m2", s);         그 글자로 모델을 만듦 (데이터 · Adam 기억은 없음 · 다시 배우면 이어서)
//   · Store 와 함께: db.set("ai", "brain", s); … db.get("ai", "brain") as ("s"); nn.importModel("m", s);
//
// ── 연구용 데이터 추정 (표 데이터 · 회귀 · 분류) ──
//   nn.loadCsv("m", "data.csv", "temp,pressure", "yield");   CSV 를 데이터로 (프로젝트 안의 경로)
//       열 = "이름,이름" (머리줄의 열 이름) · "1,2" · [1, 2] (번호는 1 부터) · 구분자 , ; 탭 · "…" 따옴표 · UTF-8 BOM 자동
//       머리줄은 저절로 알아봄 · 빈칸 · NA · 숫자가 아닌 칸이 있는 줄은 건너뛰고 몇 줄인지 알림 · softmax 정답은 번호 열 하나도 됨
//   nn.setNormalize("m", true);      정규화 (기본 켬) — 입력마다 (x - 평균) / 표준편차 · linear 출력은 정답도
//                                    · 통계는 처음 배울 때 배우는 줄로만 정하고 고정 (검증 줄이 새지 않음 · 내보내기에 들어감)
//                                    · 예측 · 지표 · predictCsv 는 원래 단위 · 끄려면 nn.setModel 바로 뒤에 false
//   nn.setValidation("m", 0.2);      데이터의 20 % 를 검증으로 (씨앗으로 섞어 나눔 · 배우기에는 안 씀)
//   nn.setL2("m", 0.0001);           L2 규제 — 가중치를 작게 (과적합을 줄임 · 0 = 끔)
//   nn.setEarlyStop("m", 20);        검증 손실이 20 세대 동안 좋아지지 않으면 멈추고 가장 좋던 가중치로 되돌림 (검증 필요)
//                                    · 멈춘 뒤 nn.train 은 아무것도 안 함 (데이터 · 설정을 바꾸면 다시) · 식 nn.isStopped("m")
//   nn.history("m") as ("h");        [[세대, 손실, 검증 손실 (없으면 -1)], …] → compound (학습 곡선 그리기 · 파일로)
//   식: nn.metric("m", 지표, 데이터) (float)
//       지표 = "loss" · "mse" · "rmse" · "mae" · "r2" (결정 계수) · "accuracy" (sigmoid · softmax) · "coverage" · "width" (↓)
//       데이터 = "train" (배우는 줄) · "val" (검증 줄) · "all" · 회귀 지표는 원래 단위 · 출력이 여럿이면 출력마다 계산해 평균
//       nn.valLoss("m") = 마지막 세대의 검증 손실 (없으면 -1)
//   nn.predictCsv("m", "new.csv", "temp,pressure", "out/pred.csv");   줄마다 예측해 원래 칸 + pred (출력이 여럿이면 pred1 …) 로 씀
//                                    · 쓰는 곳은 jaw.overWriteFile 과 같음 · 입력이 빈 줄은 pred 칸이 빔
//   · 보고: 결과는 검증 (val) 지표로 — train 지표는 외운 정도까지 섞임 · 같은 씨앗 (nn.setSeed) 이면 다시 돌려도 같은 수
//   · 모든 계산은 double (64비트) · 데이터 모델마다 4M 줄까지
//
//   Use jawbreaker call jaw;
//   Use Neuron call nn;
//   run{
//       nn.setSeed(3);
//       nn.setModel("y", [2, 32, 32, 1], "tanh", "linear");
//       nn.setLearnRate("y", 0.005);
//       nn.setValidation("y", 0.2);
//       nn.setL2("y", 0.0001);
//       nn.setEarlyStop("y", 40);
//       nn.loadCsv("y", "data.csv", "temp,pressure", "yield");
//       nn.train("y", 3000);
//       print("세대 " + nn.epochCount("y") + " · val R² " + nn.metric("y", "r2", "val") + " · val RMSE " + nn.metric("y", "rmse", "val"));
//       nn.predictCsv("y", "new.csv", "temp,pressure", "out/pred.csv");
//   }
//
// ── 교차 검증 · 예측 구간 ──
//   nn.crossValidate("m", 5, 3000) as ("cv");   k 겹 교차 검증 — 데이터를 5 조각으로 나눠 조각마다 나머지로 배우고 그 조각으로 잼
//       · 겹마다 같은 구조 · 설정의 새 모델 (정규화 · 안쪽 검증 · 조기 멈춤 · 앙상블도 겹 안에서) · 원래 모델은 그대로
//       · cv = [["folds", 5], ["r2", 평균], ["r2Sd", 표준편차], ["rmse", …], ["rmseSd", …], ["mae", …], ["loss", …], …, ["perFold", [겹마다 지표]]]
//       · softmax · sigmoid 는 accuracy · loss · 앙상블이면 coverage · width 도 · 겹마다 2줄 이상 필요
//   nn.setEnsemble("m", 5);          부트스트랩 앙상블 — 구성원 5개가 데이터를 복원 추출해 따로 배움 · 예측은 평균 (0 · 1 = 끔)
//                                    · nn.setModel 뒤 · nn.train 앞에 (배운 것이 지워짐)
//   nn.setInterval("m", 0.95);       예측 구간 수준 (기본 0.95 · 0.5 ~ 0.999)
//   nn.predictInterval("m", 입력) as ("pi");   linear + 앙상블 → [평균, 아래, 위] (출력이 여럿이면 compound)
//       · 폭 = 구성원 사이 분산 (모델이 모르는 정도) + 잡음 분산 (뽑히지 않은 줄 (OOB) 의 잔차에서 모델 몫을 뺌) · 정규 분포로 가정
//       · nn.predict 는 같은 평균 · predictCsv 는 pred_lo · pred_hi 열도 씀 · 내보내기에 들어감
//   nn.metric("m", "coverage", "val") = 실제 값이 구간 안에 든 비율 (수준과 비슷해야 맞음) · "width" = 평균 구간 폭 (원래 단위)
//   · 검사 데이터 (2000줄 · 잡음 표준편차 1 · 95 %) 에서 실제로 든 비율 0.98 — 구간은 조금 넓게 (보수적으로) 나옴
//   · 구간은 데이터가 있던 범위 안에서만 믿을 것 — 범위 밖 (외삽) 은 구성원이 비슷하게 틀릴 수 있음
//
// ── 회귀 · 추론 통계 (0.11.1) — "이 변수가 영향을 주는가 · 그 크기와 오차는" ──
//   nn.setRegression("m", 입력 수, 차수);   최소 제곱 회귀 — 1 = 직선 · 2 = 2차 곡선 (꼭짓점) · 3 ~ 5 · 출력 하나
//       · 항: intercept · x · x^2 … (입력 이름은 CSV 머리줄 · 없으면 x1 x2 …) · 데이터는 addData · loadCsv 그대로
//       · nn.train("m", 1); 로 한 번에 맞춤 (세대 없음 · 숫자는 무시) · 검증 줄 (setValidation) 은 빼고 맞춤
//       · 정규화 · 앙상블 · 속도 · L2 · 조기 멈춤은 쓰지 않음 (오류)
//   nn.setInteraction("m", 1);       교호작용 항 x_i*x_j 도 (두 입력이 함께 작용하는가)
//   nn.setRobust("m", 1);            이분산 강건 표준오차 (HC3) — 오차 크기가 곳마다 다를 때 · F 는 Wald 로
//   nn.summary("m") as ("s");        s = [["n", 줄], ["nTerms", 항 수], ["df", n - 항], ["r2", …], ["adjR2", …], ["sigma", 잔차 표준편차],
//                                    ["F", …], ["pF", …], ["aic", …], ["bic", …], ["terms", [항 이름]], ["coef", […]], ["se", […]], ["t", […]], ["p", […]], ["lo", […]], ["hi", […]]]
//   nn.coef("m", "fert^2", "p")      식: 항 하나의 coef · se · t · p · lo · hi (lo · hi = 계수의 신뢰구간 · 수준 = nn.setInterval)
//   nn.optimum("m", "fert") as ("o");   2차 회귀의 꼭짓점 → [x*, 아래, 위, 표준오차, 1 = 최대 · -1 = 최소] (델타 방법)
//   nn.predictInterval("m", 입력) as ("pi");   새 관측의 예측 구간 (t 분포) · nn.meanInterval = 평균의 신뢰구간 (잡음 빼고 · 더 좁음)
//   · p 는 t 분포 (자유도 n - 항) · 계산은 QR 분해 · statsmodels OLS 와 유효 숫자 6자리까지 같음 (tools/nnbench.py)
//   · 공선성 (값이 모두 같은 열 · 다른 열의 배수 · 두 값뿐인 열의 제곱) 은 그 항 이름과 함께 오류
//   · p 가 작다 = "효과가 0 이라면 이런 데이터가 나오기 어렵다" — 인과는 아님 · 여러 항을 보면 우연히 작은 p 도 나옴
//
// ── 묶음 · 시간 나누기 · 변수 중요도 (0.11.1) ──
//   nn.setGroup("m", "밭A");          뒤따르는 addData 의 묶음 (같은 밭 · 환자 · 학교) · "" = 없음
//   nn.setGroupColumn("m", "field");  loadCsv 가 이 열을 묶음으로 읽음 (빈칸이면 그 줄을 건너뜀)
//   nn.setSplit("m", "group");        검증 · 교차 검증을 묶음째로 — 같은 묶음이 배우는 쪽과 재는 쪽에 함께 있으면 성능이 부풀려짐
//       · "time" = 넣은 순서가 시간: 검증은 마지막 줄들 · 교차 검증은 앞 구간으로 배우고 바로 뒤 구간을 잼 (k + 1 구간)
//       · "random" · "auto" (기본: 묶음이 있으면 group)
//   nn.importance("m", "val", 10) as ("imp");   순열 중요도 — 입력 열 하나만 섞었을 때 오차 (MSE · 분류는 손실) 가 늘어난 양 · 10번 평균
//       · imp = [["base", 섞기 전], ["names", [입력]], ["increase", [늘어난 양]], ["sd", [반복 표준편차]]] · 0 근처 = 그 열을 안 씀
//       · 서로 닮은 열은 몫을 나눠 가져 둘 다 작게 나올 수 있음 · 신경망 · 회귀 모두
//
// ── 예) XOR — 직선 하나로는 못 가르는 문제 ──
//   Use jawbreaker call jaw;
//   Use Neuron call nn;
//   run{
//       nn.setModel("xor", [2, 8, 1], "tanh", "sigmoid");
//       nn.setLearnRate("xor", 0.05);
//       nn.addData("xor", [0, 0], 0);
//       nn.addData("xor", [0, 1], 1);
//       nn.addData("xor", [1, 0], 1);
//       nn.addData("xor", [1, 1], 0);
//       nn.train("xor", 1500);
//       print("손실 " + nn.loss("xor") + " · 정확도 " + nn.accuracy("xor"));
//       print(nn.classify("xor", [1, 0]));    // 1
//   }
//
// ── 예) 세 가지 중 하나 (softmax · 정답은 번호) ──
//   nn.setModel("zone", [1, 16, 3], "relu", "softmax");
//   nn.addData("zone", -0.8, 1);  nn.addData("zone", 0, 2);  nn.addData("zone", 0.8, 3);  …
//   nn.train("zone", 400);
//   var list call p = [];
//   nn.predict("zone", 0.9) as ("p");      // [0.01, 0.03, 0.96] 처럼 종류마다 확률
//
// ── 예) 숫자 맞히기 (linear) ──
//   nn.setModel("price", [3, 16, 1], "relu", "linear");   // 입력 3개 → 숫자 하나
//
//   · 계산은 모두 엔진 안 (C) — 바깥 라이브러리 · 인터넷 · GPU 가 필요 없음 · 웹 · HTML · APK 도 같음
//   · 모델은 실행하는 동안만 메모리에 있음 — 남기려면 exportModel 로 글자를 만들어 Store · 파일에
//   · 예제: examples/neuron (점 두 종류를 가르는 경계를 배우는 모습 · 누르면 점 추가) · examples/neuron-csv (CSV 회귀 · 검증 지표 보고 · 예측 · 학습 곡선 파일)
```

## 부록 · NeuronPlus

```jb
// NeuronPlus — 언어 분석 내장 라이브러리 (0.11.1) (읽기 전용 설명서) · 글을 JWST 소켓으로 나누고 어절마다 칸을 더함
//   Use NeuronPlus call nup;
//
// ── 원리 ──
//   글 → 항목 → 문장 → 어절 (언제나 세 겹). 분석은 어절 소켓에 칸을 하나씩 더하는 일이고, 어절의 자리는 바뀌지 않음
//   결과는 JWST 문서에 남으므로 읽을 때는 jaw.readJWST("t/1/2/3/w") 처럼 이미 아는 명령을 씀
//
//   Use jawbreaker call jaw;
//   Use NeuronPlus call nup;
//   run{
//       nup.split("t", "We watched the trailer. 친구가 라면을 먹었다.");
//       nup.mark("t", "lang, base");
//       print(jaw.textJWST("t", 4));
//   }
//   →  data{{
//          {l:en/ {w:We}{w:watched}{w:the}{w:trailer/e:.}}
//          {l:ko/ {w:친구가/b:친구}{w:라면을/b:라면}{w:먹었다/e:.}}
//      }}
//
//   칸      자리    뜻
//   w       어절    낱말 (부호를 뗀 것)
//   p · e   어절    앞 부호 · 뒤 부호 (있을 때만)
//   l       문장    어느 말 ("en" · "ko" …) · 모르면 적지 않음 · 문장과 다른 말의 어절에는 어절에도
//   b       어절    바탕꼴 (라면을 → 라면) · w 와 다를 때만 (없으면 w 가 바탕꼴)
//
// ── 글 나누기 ──
//   nup.split("t", 글);                          글을 나눠 문서 t 로 (항목 하나 · t 가 있으면 바꿈)
//   nup.addSplit("t", 글);                       항목 하나를 더함 (빈 글 = 빈 항목 {} — 번호가 줄 번호와 맞게)
//   nup.splitFile("a.csv", "text", "a.jwst");    CSV 의 text 열 → 한 줄이 항목 하나 · 열은 머리줄의 이름이나 번호 (2 = 둘째 열 · 머리줄이 없는 파일)
//                                                구분은 , ; 탭 가운데 저절로 · 따옴표 안의 줄 바꿈도 됨 · UTF-8
//       약자 (Dr. · U.S.) 와 소수점 (3.14) 에서는 문장을 끊지 않음 · 띄어쓰기가 없는 중국어 · 일본어는 문장이 한 소켓
//
// ── 칸 더하기 ──
//   nup.mark("t", "lang, base");                 고른 단계만 · 적은 차례와 관계없이 lang → base
//   nup.mark("t", "lang, base", "again");        l · b 를 지우고 다시 (빼면 이미 있는 칸은 그대로 — 손으로 고친 것도 남음)
//   nup.markFile("a.jwst", "b.jwst", "lang, base");     큰 파일: 항목 하나씩 읽어 새 파일로 (128 MB 파일에 메모리 13 MB)
//       다 쓰고 나서 이름을 바꾸므로 멈춰도 반쪽 파일이 남지 않음 · openJWST 로 연 문서는 읽기만 되므로 markFile 을 씀
//       문장 = 어절 (w 칸이 있는 소켓) 을 담은 소켓 — 직접 만든 JWST 도 됨 · 모르는 칸은 건드리지 않음
//
// ── lang: 어느 말인가 ──
//   nup.lang("글")                                식 → "en" · 모르면 ""
//   ko 한국어 · ja 일본어 · zh 중국어 · ru uk 러시아 · 우크라이나어 · el 그리스 · ar fa 아랍 · 페르시아 · he 히브리 · th 타이 · hi 힌디 = 글자로 앎
//   en 영 · fr 프 · es 스 · it 이 · de 독 · pt 포 = 문장째로 가림 (흔한 낱말과 글자 조각)
//       4 ~ 7 낱말: 맞음 91 % · 모름 6 % · 틀림 3 %      8 낱말부터: 맞음 99 %      3 낱말: 맞음 76 % · 모름 21 % · 틀림 3 %
//       세 낱말보다 짧거나 애매하면 같은 항목의 다른 라틴 글자 문장이 모두 한 말일 때 그 말 · 아니면 적지 않음
//       여섯 말 밖의 라틴 글자 말 (네덜란드 · 터키 · 폴란드 …) 은 모름이 되어야 하지만 셋에 하나쯤은 여섯 말 가운데 하나로 적힘
//   틀린 것은 jaw.setJWST("t/1/2/l", "de"); 로 고침 — 그 뒤의 mark 가 덮어쓰지 않음
//
// ── base: 바탕꼴 ──
//   한국어: 조사를 뗌 (받침에 맞는 것만 · 초반에는 → 초반) — 영화평에서 뽑은 어절 300 개에서 290 개 맞음
//       좋은 · 하는 같은 꾸미는 꼴과 고양이 · 결과처럼 조사로 끝나는 낱말은 둠 · 동사는 원래 꼴로 바꾸지 않음 (먹었어요 는 그대로)
//   nup.addWord("먹방이, 완득이");                 여기 적은 낱말은 떼지 않음 (먹방이 는 그대로 · 먹방이가 → 먹방이) · mark 보다 먼저
//   영어: 소유격만 (wife's → wife · it's 는 그대로)      프랑스 · 이탈리아어: l'acteur → acteur   (문장의 l 이 있어야 하므로 lang 과 같이)
//
// ── 반복해서 읽기 ──
//   n = jaw.nextJWST("t/1/1", 0);
//   loop [n > 0]{
//       jaw.readJWST("t/1/1/" + n + "/w") as w;
//       if [jaw.hasJWST("t/1/1/" + n + "/b")]{ jaw.readJWST("t/1/1/" + n + "/b") as w; }
//       print(w);  n = jaw.nextJWST("t/1/1", n);
//   }
//
// ── 낱말의 종류를 가르치기 ──
//   종류 (이름은 마음대로) 마다 보기 낱말을 주고 글을 읽히면, 목록에 없는 낱말도 글에서 쓰인 자리를 보고 어느 종류인지 답함
//   문장마다 답을 달 필요는 없음 · 낱말 목록만으로는 배울 수 없음 (글도 꼭 있어야 함)
//
//   nup.setWordModel("m", "en");                 모델 m 을 새로 만듦 · 읽을 말 ("" = 가리지 않음) · 있으면 비움
//   nup.loadWords("m", "words.jwst");            보기 낱말: 파일이나 JWST 문서의 id · #이름 = 종류 · n = 무게 (빼면 1) · 종류 - = 어느 것도 아님
//       data{
//           #음식{ {w:noodles}{w:sushi}{w:pizza/n:2} }
//           #탈것{ {w:truck}{w:bus} }
//           {w:garage/k:-}
//       }
//   nup.addTexts("m", "reviews.jwst");           읽힐 글: .jwst 파일 · JWST 문서의 id · nup.addTexts("m", "a.csv", "text"); 는 CSV 의 한 열
//   nup.train("m");                              배움 (글이나 보기를 더한 뒤에는 다시 부름)
//   print(nup.kindOf("m", "ramen"));             낱말만으로 → "음식" · 자신이 없으면 ""
//   print(nup.kind("m", "t/1/1/4"));             그 문장 속의 낱말 → 뜻이 둘인 낱말 (trailer) 은 이쪽으로
//   nup.markKind("m", "t");                      문서의 모든 어절에 k (종류) · kp (확률 0 ~ 1) 칸 · 끝에 "ramen, trailer" 를 적으면 그 낱말만
//       kp 가 없는 k 는 사람이 단 답으로 보고 덮어쓰지 않음 · 가장 흔한 말 (the …) 은 건너뜀
//
//   보기 고치기    nup.addWords("m", "음식", "ramen, soup");   nup.dropWords("m", "soup");   nup.saveWords("m", "words2.jwst");
//   되물음         nup.askWords("m", "ask.jwst", 30);   헷갈리는 낱말 30개를 보기 문장과 함께 파일로 → k: 뒤를 채워 loadWords 로 다시 줌 (빈 것은 건너뜀)
//   뜻이 둘        nup.contextOnly("m", "trailer");   둘레 낱말만 보고 답함
//   까닭           nup.explain("m", "t/1/1/4") → "음식 0.99 · 탈것 0.01 ← spicy +2.5 …"      nup.nearWords("m", "ramen", 5) → 비슷하게 쓰인 낱말 (list)
//   옮기기         nup.exportModel("m", "m.jbnup");   nup.importModel("m.jbnup", "m");   글 없이 배운 것만 (게임에는 이 파일만 넣음)
//
//   얼마나 맞나    nup.metric("m", "accuracy") → 보기 낱말을 다섯에 하나씩 가려 놓고 맞힌 비율 (0 ~ 1)
//       "unseen" 글에서도 처음 보는 낱말일 때 · "word" 낱말만으로 · "answered" 답한 비율 · "sure" 답한 것 가운데 맞은 비율
//       "found" 글에 나온 보기 수 · "texts" · "sentences" · "words" 읽은 양 · "vocab" 숫자 줄을 만든 낱말 수
//       nup.mixedWords("m", 5) → 준 종류와 다르게 쓰일 때가 많은 보기 (list) — 빼거나 contextOnly 로
//   정하기 (빼도 됨)   setSure("m", 0.6) 답하는 문턱 · setSeed("m", 1) · setContext("m", 4) 둘레 낱말 수 · setSize("m", 32) 숫자 줄의 칸 · setMinCount("m", 5) 이보다 드문 낱말은 배우지 않음
//
//   잰 값: 영어 가게 후기와 뉴스 1.8만 개 (낱말 117만 개) · 다섯 종류 · 보기 83개 → 4초 · 메모리 48 MB
//       가려 둔 보기 낱말 92 ~ 93 % · 처음 보는 낱말 76 % · 직접 쓴 문장 20개에서 17 ~ 19개
//       한국어 영화평 6만 개 · 네 종류 · 보기 57개: 가려 둔 보기 90 % · 처음 보는 낱말 53 % — 한 가지 글만 읽히면 낮음
//       보기는 종류마다 열 개쯤, 글은 여러 가지로 낱말 20만 개 넘게 (적으면 train 이 알려 줌)
//
// ── 주어 · 동사 · 목적어 (영어) ──
//   배우지 않음: 낱말 표 (동사 350개쯤과 그 꼴 · 기능어) 와 규칙으로 답함 — 모델 · 읽힐 글 · train 이 필요 없음
//   s = "The chef burned the steak in the kitchen.";
//   print(nup.subject(s));   → chef            print(nup.verb(s));   → burned            print(nup.object(s));   → steak
//   print(nup.part(s, "base"));   → burn (동사의 바탕꼴)            print(nup.part(s, "in"));   → kitchen (전치사 뒤의 낱말)
//   절이 여럿   nup.clauseCount(s) → 절의 수 · 끝에 절 번호:   nup.verb("She picked up the phone and called the manager.", 2) → called (주어는 앞 절의 She)
//   nup.part 의 이름   "base" 바탕꼴 · "type" statement / question / command / exists · "neg" 부정이면 "1" · "passive" 수동이면 "1"
//       "doer" 실제로 한 이 · "target" 당한 것 — 수동문이면 뒤집어 줌 (The steak was burned by the chef. → doer chef · target steak)
//       "to" 받는 이 (brought us wine → us · gave the key to the guard → guard) · "is" be 뒤의 말 (The soup was cold. → cold)
//       "verb2" · "object2" 딸린 동사 (want to eat pizza → eat · pizza) · "aux" 조동사 · "subjectAll" · "objectAll" 꾸미는 말까지 (the red door)
//       "says" 뒤의 절을 목적어로 받으면 "1" (I think the soup was cold.) · 전치사 "in" · "on" · "with" · "at" … · "all" 한 줄로 모두
//   명령문 (Open the door.) 의 주어는 "(you)" · 없는 것은 "" · 절 번호가 절의 수보다 크면 ""
//   nup.addVerbs("zap, teleport");   표에 없는 동사를 더함 (바탕꼴로 · zapped · zapping 은 저절로)        nup.addAdjectives("cursed");   형용사로 볼 낱말
//   잰 값: 처음 보는 반듯한 문장 64절에서 58절이 맞음 (주어 · 동사 · 목적어 셋 다) · 영어 가게 후기 문장 (4 ~ 12 낱말) 60개에서 42개
//       말하듯 쓴 글 · 쉼표만으로 이어진 절 · 토막글에서 틀림 · 뜻은 모름 (it 이 무엇인지 · 부탁인지) · 영어만 · 문장 1만 개에 0.4초쯤
//
// ── 칸 이름 바꾸기 ──
//   nup.setNames("word=단어, lang=말, base=바탕");      w · l · b 대신 쓸 이름 (before · after · example 도 됨) · 그 뒤의 모든 nup 명령에 · split 보다 먼저
//   nup.setCell("m", "종류");                           k 대신 쓸 이름 (확률은 종류p) · 두 모델은 다른 칸에 적어야 함
//
// 말을 가리는 글자 조각 표는 wordfreq 3.1.1 (Robyn Speer · CC BY-SA 4.0) 의 자료로 만듦 — 자세한 출처는 NOTICE 와 runtime/src/text/lang_table.h
```

## 부록 · NeuronPP

```jb
// NeuronPP — 문장 만들기 내장 라이브러리 (0.11.1) (읽기 전용 설명서) · 글을 많이 읽혀 새 문장을 만듦 · 지금은 영어
//   Use NeuronPP call npp;
//
// ── 원리 ──
//   문장을 낱말로 자르고 "앞의 두 낱말 다음에 무엇이 왔나" 를 셈 → 만들 때는 그 확률대로 하나씩 이어 감
//   뜻은 모름 — 읽은 글의 말투 (오타까지) 를 닮음 · 대화나 질문에 답하기, 긴 이야기는 하지 못함
//   읽은 문장을 그대로 내보내지는 않음 (같으면 다시 만듦)
//
//   Use jawbreaker call jaw;
//   Use NeuronPP call npp;
//   run{
//       npp.setWriter("m", "en");
//       npp.addTexts("m", "reviews.csv", "text");
//       npp.train("m");
//       print(npp.compose("m", "go", "Amodei", "Assembly"));     →  Amodei went to Assembly.
//       print(npp.write("m"));                                    →  새 문장 하나
//   }
//
// ── 가르치기 ──
//   npp.setWriter("m", "en");                     모델 m 을 새로 만듦 (있으면 비움) · 다른 말의 문장은 읽을 때 건너뜀 · 지금은 "en" 만
//   npp.addTexts("m", "a.csv", "text");           CSV 의 한 열 (이름이나 번호) · npp.addTexts("m", "a.jwst"); 파일 · npp.addTexts("m", "t"); 불러온 JWST 문서
//   npp.addText("m", "The chef cooked the steak.");     글 하나 (여러 문장이어도 됨)
//   npp.train("m");                               배움 · 글을 더했으면 다시 부름
//       낱말 2 ~ 40개인 문장만 씀 · 문장 스물에 하나는 가려 두고 재는 데 씀
//       문장이 1,000개보다 적으면 알려 줌 (적으면 읽은 문장과 거의 같은 것만 만들 수 있음)
//
// ── 낱말 셋으로 문장: compose ──
//   npp.compose("m", "go", "Amodei", "Assembly")      (동사, 주어가 될 낱말, 다른 낱말) → "Amodei went to Assembly."
//       동사의 꼴 (go → went) 과 사이에 끼울 말 (to · the · my · a …) 은 모델이 읽은 글에서 고름 — 낱말 사이에 둘까지
//       동사는 원래 꼴 · 과거 꼴 어느 쪽으로 적어도 됨 · 그 동사의 꼴이 글에 한 번도 없으면 "" 를 돌려주고 알려 줌 (지어내지 않음)
//       처음 보는 낱말 (Amodei · glorp) 도 됨: 큰 글자로 시작하면 이름 자리, 아니면 드문 낱말 자리로 봄
//   npp.compose("m", "cook", "chef", "steak", "bring", "waiter", "wine")      세 값씩 더 적으면 절이 이어짐 (4 묶음까지)
//       → "The chef cooked the steak and the waiter brought us a wine."
//   npp.compose("m", "?", "chef", "steak")            동사 자리에 "?" → 낱말에 어울리는 동사를 모델이 고름  → "The chef cooked the steak."
//       후보 = 글에 과거 꼴이 충분히 나온 동사 (be · have · do 와 꾸미는 말로만 쓰인 -ed 는 뺌) · 흔하기만 한 동사 (said · got) 보다 그 낱말과 같이 쓰인 동사를 고름
//       글에 그 낱말이 드물면 엉뚱한 동사가 나올 수 있음 (뜻은 모름) · 처음 보는 낱말끼리는 흔한 동사가 나옴
//   npp.composeWords("m", "chef steak kitchen")       낱말 2 ~ 4 개 (빈칸이나 쉼표로 나눔 · 사람이 친 한 줄을 그대로 넘겨도 됨)
//       동사가 들어 있으면 (ate · cooked 처럼 과거 꼴이면 확실 · eat · bring 처럼 동사로만 쓰이는 낱말) 그것을 쓰고, 없으면 "?" 처럼 고름
//       park · cook · love 처럼 양쪽으로 쓰이는 낱말은 두 풀이로 문장을 만들어 더 그럴듯한 쪽을 고름 · 첫 낱말 (동사를 빼고) 이 주어
//       셋째 낱말 앞에는 전치사 같은 말이 적어도 하나 들어감 (in the kitchen · with fries) · 못 만들면 "" (낱말 수가 안 맞으면 한 번 알림)
//   npp.setLinks("m", "because");                 절을 잇는 말 (기본 "and, but, so, because, when, while" 가운데 모델이 고름)
//   npp.setTense("m", "present");                 "past" 과거 (기본) · "present" 현재 · "any" 모델이 고름
//   npp.setFill("m", 0.6);                        끼우는 말을 넣으려는 정도: 0 = 짧게 (Boy ate pizza.) ~ 3 = 많이 · 기본 0.6
//   npp.setVariety("m", 0.7);                     같은 낱말로도 다른 문장: 0 = 늘 가장 그럴듯한 문장 (기본) ~ 1 = 많이 다르게 — 고르는 동사와 끼우는 말이 달라짐
//       바로 앞에 낸 문장 8 개는 빼고 뽑음 (다른 것이 없으면 가장 오래 전에 낸 것) · 동사를 적어 주면 달라질 것이 끼우는 말뿐이라 한두 가지 · npp.setSeed 를 주면 차례가 늘 같음
//       값이 클수록 덜 그럴듯한 문장도 나옴 (0.7: The chef burned / cooked / took the steak … · 1: The chef said the steak was …)
//   npp.setFree("m", 1);                          두 낱말의 차례도 모델이 고름 (기본 0 = 먼저 적은 낱말이 주어)
//   npp.like("m", "glorp", "pizza");              처음 보는 낱말을 아는 낱말처럼 (glorp 을 pizza 가 오던 자리에)
//
// ── 그냥 만들기 ──
//   npp.write("m")                                새 문장 하나 (값) · 못 만들면 ""
//   npp.writeFrom("m", "My husband")              이 글로 시작하는 문장
//   npp.nextWords("m", "the food was", 5)         다음에 올 만한 낱말 → ["good", "great", "not", "just", "very"]
//   npp.writeDoc("m", "d", 10);                   문장 10개를 JWST 문서 d 로 (nup.split 과 같은 꼴 → nup.mark · markKind 로 이어 씀)
//   npp.isCopy("m", "The food was good.")         읽은 글에 그대로 있는 문장이면 1
//   npp.setLength("m", 3, 15);                    write 의 낱말 수 (적어도 · 많아도)
//   npp.setWild("m", 1.0);                        0.1 뻔하게 ~ 3 엉뚱하게
//   npp.setSeed("m", 1);                          같은 씨앗 = 같은 문장
//   npp.setBlock("m", "damn, hell");              만든 문장에 나오지 않게 할 낱말 ("" = 풀기)
//   npp.setCopy("m", 1);                          읽은 문장과 같은 것도 내보냄 (기본 0)
//
// ── 옮기기 ──
//   npp.exportModel("m", "m.jbnpp");   npp.importModel("m.jbnpp", "m");      센 수만 들어감 (읽은 글은 들어가지 않음) · 게임에는 이 파일만
//       불러온 모델은 이어서 가르칠 수 없음 (글이 없으므로) · metric 의 perplexity · known 도 없음
//
// ── 배우는 방법 정하기 (빼도 됨 · train 앞) ──
//   npp.setOrder("m", 2);        앞의 낱말 몇 개를 볼지 (1 ~ 3) · 3 은 조금 더 자연스럽지만 파일이 커짐
//   npp.setVocab("m", 20000);    기억할 낱말 수 (흔한 차례) · 줄이면 파일이 작아짐
//   npp.setGlue("m", 100);       끼우는 말 (기능어) 로 볼 흔한 낱말 수 · 글이 아주 적으면 줄임
//
// ── 얼마나 맞나 ──
//   npp.metric("m", "perplexity")     가려 둔 문장에서 다음 낱말을 맞힐 때 헤매는 정도 (작을수록 좋음)
//       "known" 가려 둔 문장의 낱말 가운데 아는 것의 비율 · "sentences" · "tokens" 읽은 양 · "vocab" 낱말 수 · "classes" 낱말 갈래 수
//
//   잰 값: 영어 가게 후기 2만 개 (문장 17.5만 개 · 낱말 239만 개) → 배우기 3초 · 메모리 170 MB · 모델 파일 9.6 MB · write 하나에 6 ms
//       perplexity 80 · 3,000문장을 만들어 읽은 문장과 같은 것 0개 (막지 않으면 27개)
//       compose: 직접 적은 (동사, 낱말, 낱말) 24개에서 문법이 맞는 문장 20개 · 두 절 6개에서 4개
//           글에서 저절로 뽑은 100개에서는 65개 — 주어가 될 수 없는 낱말 (worst · quick …) 을 주면 어색한 문장이 나옴
//       글을 4배로 (후기 8만 개 · 문장 68.5만 개 · 낱말 1,106만 개): 배우기 10초 · 메모리 450 MB · 모델 파일 26 MB · perplexity 68 · 같은 24개에서 21개 (2만 개로 같은 잣대: 18개)
//           setOrder 3 은 perplexity 64.5 · 파일 51 MB — compose 결과는 눈에 띄게 달라지지 않음
//       관사가 빠진 문장 (Boy ate pizza.) 이 나오기도 함 — 읽은 글 (후기) 이 그렇게 쓰였기 때문 · setFill 을 올리면 줄어듦
//       뜻은 보지 않으므로 문법이 맞아도 말이 안 되는 문장이 나옴 (The owner talked to the problem.)
```

## 부록 · advMath

```jb
// advMath — 고급 수학 내장 라이브러리 (0.11.1) (읽기 전용 설명서) · 렌더리스 복소좌표계
//   Use advMath call avM;
//
// ── 렌더리스 (renderless) 란 ──
//   화면 · 창 · GPU 없이 계산만 하는 공간 — 그리기와 계산을 나눔
//   · 서버 (Zerver) · --no-box · 웹 · APK 어디서나 같은 값 (같은 C 코드 · 같은 차례)
//   · 그림이 필요하면 계산이 끝난 값 (fieldCount · fieldAt) 을 읽어 DisPlayer · Canvas 로 따로 그리거나 exportField 로 CSV
//
// ── 복소평면 준비 (아이디로 부름) ──
//   avM.setCompCoord("p");              아이디 "p" 인 상상 속의 복소평면을 만듦 (가로 = 실수부 · 세로 = 허수부) · 같은 아이디로 다시 쓰면 점 · 격자를 비움
//   avM.removeCompCoord("p");           평면을 지움 · 평면은 아이디마다 따로 (점 · 격자를 서로 나누지 않음 · 1000 개까지)
//   · 평면을 다루는 명령 · 값은 모두 첫 값이 평면 아이디: avM.setPoint("p", "A", 1 + 2i) · avM.point("p", "A")
//   · roots · conj · arg · exp · log · sqrt · polar 는 평면 없이 씀
//
// ── 점 ──
//   avM.setPoint("p", "A", 1 + 2i);          이름 붙인 점 (같은 이름이면 옮김 · 숫자를 넣으면 허수부 0)
//   avM.removePoint("p", "A");  avM.clearPoints("p");
//   avM.point("p", "A")                      → comp (자리)
//   avM.pointCount("p")                    → int
//   avM.hasPoint("p", "A")              → bit (그 점이 있는지)
//   avM.dist("p", "A", "B")                  → float  |A − B|
//   avM.angle("p", "A")                      → float  편각 (도 · −180 ~ 180)
//
// ── 사상 (모든 점을 한꺼번에) ──
//   avM.mapPoints("p", "add", 1 - 1i);       z → z + w   (평행 이동)
//   avM.mapPoints("p", "mul", 2i);           z → z · w   (|w| 배로 늘리고 arg(w) 만큼 돌림 — 복소수 곱 = 회전 + 확대)
//   avM.mapPoints("p", "pow", 2);            z → z^w     (각도가 w 배 · 크기가 w 제곱)
//   avM.mapPoints("p", "inv", 0);            z → 1/z     (원 안 ↔ 밖을 뒤집음) · "conj" · "exp" · "log" · "sqrt" (두 번째 값은 무시)
//   avM.rotatePoints("p", 90, 0);            가운데 (comp) 를 축으로 도 단위 회전 (90 의 배수는 정확히)
//   avM.mobiusPoints("p", a, b, c, d);       z → (az + b) / (cz + d)   (원 · 직선을 원 · 직선으로 · ad − bc ≠ 0)
//
// ── 연속 판별 · 식 ──
//   avM.isContinuous(axisY=f(x, a), 1)  x = 1 에서 연속이면 1 (bit) — f(1) 이 정의되고, 양쪽에서 다가갈 때 (h = 10^-2 … 10^-12) 차이가 0 으로 줄어듦
//                                       · 정의역의 끝 (sqrt 의 0) 은 한쪽이 없어 0 · 식으로 펼칠 수 있으면 기호 극한으로 정확히 (왼쪽 · 오른쪽 극한 = f(x0)) · 아니면 수치 (아주 작은 뜀은 못 봄)
//   avM.formula(dfc(f(x, a)))           식을 글자로 — dfc · lim · 그냥 식 (예: "3 * a * x ** 2 + b") · x 는 이 식만의 변수
//   avM.coefs(dfc(f(x)))                x 의 다항식이면 계수 리스트 (높은 차수부터 · 그때의 a, b 값) — avM.roots(avM.coefs(dfc(f(x)))) = 극값 후보
//   그래프 시각화 (창 · 눈금 · 줌 · 벡터 · 함수 그래프) 는 Graphite — Use Graphite call gph; (Graphite.jbl)
//
// ── 계산 격자 (field · 평면을 칸으로 나눠 칸마다 계산) ──
//   avM.setField("p", [-2, 1], [-1.5, 1.5], [300, 200]);   실수 범위 · 허수 범위 · [가로, 세로 칸] (끝점 포함 · 4000000 칸까지)
//                                        칸 (x, y) 의 자리: x = 0 이 실수 시작 · y = 0 이 허수 시작 (아래쪽)
//   avM.fillField("p", "mandelbrot", 100);    z ← z² + c (c = 칸 자리) · |z| > 2 가 될 때까지 센 수 → fieldCount (100 = 집합 안)
//   avM.fillField("p", "julia", [-0.8 + 0.156i, 200]);     z ← z² + c (z = 칸 자리 · c 고정)
//   avM.fillField("p", "newton", [1, 0, 0, -1]);           z ← z − p(z)/p'(z) · fieldAt = 닿은 근 · fieldCount = 걸린 반복 (뉴턴 프랙털)
//   avM.fillField("p", "poly", [1, 0, 1]);    f(z) = z² + 1 (계수는 높은 차수부터) · "pow" 지수 · "exp" · "log" · "sqrt" · "inv" · "z"
//   avM.fillField("p", "mobius", [a, b, c, d]);
//   avM.fieldAt("p", x, y) → comp f(z) · avM.fieldCount("p", x, y) → int · avM.fieldZ("p", x, y) → comp (칸 자리) · fieldWidth() · fieldHeight()
//   avM.exportField("p", "out/grid.csv");     ix, iy, re, im, f_re, f_im, abs, arg, count (17 자리 · 다시 읽으면 같은 값)
//
// ── 복소 함수 (복소좌표계 없이도 됨) ──
//   avM.roots([1, 0, 1])                → [0-1i, 0+1i]  다항식의 근 (계수는 높은 차수부터 · 실수 계수 = 동반 행렬의 고윳값 · 복소 계수 = 뒤랑-케르너)
//   avM.residue(f(z), z = 1i)           → comp  z = p 에서의 유수 (p 를 도는 작은 원 위 적분 / 2πi) — 극의 차수와 상관없이 · 진성 특이점도 (avM.residue(avM.exp(1 / z), z = 0) = 1) · 정칙이면 0
//                                       · 반지름을 0.1·max(1, |p|) 에서 4 배씩 줄여 값이 더 바뀌지 않는 곳 — 가까이 다른 극이 있어도 (1/(z (z − 0.001)) 의 0 → −1000) · 1e-5·max(1, |p|) 보다 가까우면 둘의 합
//   avM.countZeros(f(z), z = circle(0, 2))  → int  닫힌 경로 안의 (영점 수 − 극 수) · 겹친 근은 겹친 수만큼 — 편각 원리 (경로를 따라 f 가 0 을 몇 번 도는지 · f' 가 필요 없음 · 반복문 함수도)
//                                       · 경로: circle (시계면 음수) · arc (360° 의 배수) · 처음 = 끝인 꺾은선 [1, 1i, -1, -1i, 1] · 경로 위의 영점 · 극은 오류 · f 는 해석적 (conj · abs 는 뜻이 없음)
//                                       · 닫힌 곡선도: avM.countZeros(f(z), z = g(t), t = 0, 2 * pi()) (g(t0) = g(t1))
//   avM.conj(z) · avM.arg(z) (도) · avM.exp(z) · avM.log(z) · avM.sqrt(z) (주값) · avM.polar(r, 도) → comp
//
// ── 256비트 수학 (avM.setQuatroMode · 0.11.1) ──
//   avM.setQuatroMode();                이 줄부터 수학 기능을 quatro (256비트 · 약 71자리) 로 계산 — 되돌릴 수 없음 (프로그램이 끝날 때까지)
//   var quatro call a = solve(x * x - 2, x = 1);    → √2 를 71자리까지 (뉴턴 · 이분법 모두 256비트)
//   var quatro call e = lim((1 + 1 / x) ** x, x = inf);   → e 를 71자리까지
//   var quatro call y = ode(-0.5 * y, t = 0, 4, y = 10);  → 10·e⁻² (Gragg–Bulirsch–Stoer · 상대 오차 약 1e-68)
//   · dfc · lim · taylor · tagn · tagnVal · solve · ode · odeSystem · A \ b 가 256비트로 계산 · 결과는 quatro (float 변수에 넣으면 double 로 반올림)
//   · 행렬 · comp 도 256비트: 성분 · 부분마다 256비트 그림자를 같이 들고 다님 (double 은 반올림 · 출력은 12자리)
//       + - * / ** · @* · ^ · -m · revMatrix · determinant (→ quatro) · eigenValues · eigenVector (대칭) · A \ b · 행렬 글자 [0.1, … ] · m[i, j] = q;
//       comp: + - * / ** · -z · abs (→ quatro) · z.rl = q; · 0.1 + 0.2i 글자
//       꺼내기: var quatro call v = m[0, 0];  ·  var quatro call r = z.rl;  (float 변수에 넣으면 double)
//   · 분해도 256비트: luOf · qrOf · svdOf (결과 행렬에 그림자) · cond → quatro · pinv · rank (문턱 = max(m, n) · σ_max · 2^-230 — double 반올림 정도로만 특이인 행렬도 꽉 찬 계수로 셈)
//   · 비대칭 고윳값도 256비트: compEigenValues · compEigenVector (comp 리스트 · 꺼내기 var quatro call r = z.rl;)
//   · advMath 의 복소 함수도: avM.conj · exp · log · sqrt · polar (→ comp) · arg (→ quatro · 도) · roots (동반 행렬 + 뉴턴 다듬기 · 복소 계수는 Durand–Kerner)
//   · 쓰는 곳: 순간의 극정밀 — 조건이 나쁜 행렬 (Hilbert) · 검산 · 짧은 계산 (느림: 3×3 행렬 곱 한 번 수십 µs)
//   · lim 이 숫자로 어림하는 경우 (리처드슨 외삽 · Aitken) · taylor 의 멱급수 산술 · avM.coefs 도 256비트 (계수 1/5040 이 71자리)
//   · 켜면 느려짐 (ode 한 번 약 0.2초) — 오차가 문제일 때만
//
// ── 작동 원리 ──
//   · 복소수 z = x + yi 는 평면의 한 점 (x, y) — 덧셈 = 화살표 잇기 · 곱셈 = 크기는 곱하고 각도는 더함
//     그래서 i 를 곱하면 90° 회전 · e^{iθ} 를 곱하면 θ 회전 (rotatePoints 는 (z − o)·e^{iθ} + o)
//   · 만델브로: 칸마다 0 에서 시작해 z² + c 를 되풀이 — 크기가 2 를 넘으면 무한히 커지므로 거기서 멈추고 센 수를 적음
//   · 뉴턴: 접선이 0 과 만나는 곳으로 한 걸음씩 — 어느 근으로 가는지가 칸마다 달라 경계가 프랙털이 됨
//   · 이 모든 계산은 화면과 상관없이 메모리의 표에만 적힘 (렌더리스) — 같은 입력이면 어디서나 같은 표
//
// ── 예: 만델브로 집합을 글자로 ──
//   avM.setCompCoord("p");
//   avM.setField("p", [-2, 1], [-1.2, 1.2], [60, 24]);
//   avM.fillField("p", "mandelbrot", 50);
//   var int call y = avM.fieldHeight("p") - 1;
//   loop [y >= 0]{
//       var string call row = ""; var int call x = 0;
//       loop [x < avM.fieldWidth("p")]{ if [avM.fieldCount("p", x, y) == 50]{ row += "#"; } else { row += "."; } x += 1; }
//       print(row); y -= 1;
//   }
//
//   · 비대칭 행렬의 고윳값은 jawbreaker 의 compEigenValues(m) · compEigenVector(m, k) (comp 리스트)
//   · 복소수 형식 comp 는 jawbreaker 설명서의 "복소수" 절
```

## 부록 · Graphite

```jb
// Graphite — advMath 의 하위 기능 · 그래프 시각화 (0.11.1) (읽기 전용 설명서)
//   Use advMath call avM;   Use Graphite call gph;   (advMath 와 같이 씀 · 평면은 avM.setCompCoord("p"); 로 만듦)
//   · 계산 (점 · 사상 · 격자 · isContinuous · formula) 은 advMath · 보여 주기 (창 · 눈금 · 축 · 줌 · 벡터 · 함수 그래프) 는 Graphite
//
// ── 그래프 시각화 (창 · 눈금 · 축 · 줌 · 벡터) ──
//   gph.setGrid("p", 0.5);              눈금 간격 — 100 픽셀이 간격 하나 (0.5 면 100 px = 0.5) · 5 간격마다 굵은 선 · 검은 바탕 · 실수축 · 허수축은 흰색 · 기본 1
//   gph.setGridAxis("p", 1, 0.25);      축마다 눈금 간격 — 값1 = 가로 (실수축) · 값2 = 세로 (허수축) · 100 픽셀이 간격 하나 (setGrid 는 둘을 같게)
//   gph.setZoom("p", 2);                창 확대 배율 — 2 = 두 배 크게 · 0.5 = 절반 · 가운데 (0) 는 그대로 · 기본 1 · 계산 값은 바뀌지 않음 (그림만)
//                                       · 줄이면 선 사이가 20 픽셀보다 좁아지지 않게 5 간격씩 묶어 성기게 그림  · gph.zoom("p") = 지금 배율
//   gph.setVector([0, 0], [2, 1], "v", "p");             벡터 (화살표) [x1, y1] → [x2, y2] · 셋째 = 벡터 id · 넷째 = 평면 id · 같은 id 면 바꿔 놓음
//   gph.setVector(1 - 1i, [3, 0.5], "w", "p", "#33ccff"); 자리는 [x, y] 나 복소수 · 다섯째 색 (헥스코드 · 생략하면 노랑)
//   gph.removeVector("p", "v");  gph.clearVectors("p");  gph.hasVector("p", "v")  gph.vectorCount("p")
//   gph.setPath("p", "C", z = arc(0, 1.4, 0, 180), "#ffe066");   경로 (itg 와 같은 꼴 · 화살표 = 방향 · 닫힌 경로 4 개 · 열린 경로 1/4 · 3/4 · 끝) — 색은 생략 가능 · 같은 id 면 바꿔 놓음
//                                        z = circle(중심, 반지름[, -1]) · arc(중심, 반지름, 시작각, 끝각) (한 바퀴 512 조각) · [점, …] (직선은 [시작, 끝]) · 리스트 변수
//   gph.setPath("p", "F", z = (1 + 0.5 * cosRad(5 * t)) * avM.exp(1i * t), t = 0, 2 * pi(), "#ffe066");   아무 곡선 (2048 조각 · 정의 안 되는 t 는 끊김)
//   gph.removePath("p", "C");  gph.clearPaths("p");  gph.pathCount("p")
//
// ── 함수 그래프 ──
//   gph.setFuncDisplayed("p", axisY=f(x, a, b));   세로축 = 식 · x 는 가로축을 따라 바뀜 (이 식만의 변수) · a, b 는 지금 변수 값
//                                       · func (값을 돌려주는 함수) · dynFunc · 그냥 식 (axisY=x * x + 1) 모두 됨 · axisY= 는 생략 가능
//                                       · 부를 때마다 그래프가 늘어남 (색은 차례로) · 같은 줄에서 다시 부르면 바꿔 놓음 · gph.clearFuncs("p"); 로 모두 지움
//                                       · 지금 배율로 창 2 배 넓이를 계산해 둠 · setZoom · setGrid · setGridAxis 를 부르면 그 배율로 다시 계산 (a, b 도 그때 값)
//                                       · 다만 이미 끝난 함수 · 블록 안에서 만든 그래프는 그 변수가 없어 다시 계산하지 않고 예전 점을 늘이거나 줄여 그림
//                                       · 불연속 (1/x · floor · tanRad) 과 정의 안 되는 곳 (sqrt 의 음수 · 0 으로 나눔) 은 선을 끊음 — 오류로 멈추지 않음
//                                       · 이웃 점의 높이 차가 1.5 픽셀 이하가 될 때까지 구간을 반씩 나눔 · 끝까지 줄지 않으면 뜀 = 불연속
//                                       · int 를 돌려주는 함수는 정의 안 되는 값이 0 이 됨 (int 에는 '없음' 이 없음) — 그래프에는 float 함수를 씀
//   gph.funcCount("p")                  그래프 수 (int)
//
// ── 도메인 컬러링 (복소함수 보기) ──
//   gph.setDomainColor("p", axisZ=f(z));     평면 전체를 w = f(z) 의 색으로 칠함 — z 는 평면의 복소수 (comp · 이 식만의 변수) · 함수 · dynFunc · 식 모두 됨
//   gph.setDomainColor("p", axisZ=z * z * z - 1, 4);   셋째 = 칸 크기 (1 ~ 16 픽셀 · 생략 = 2) — 클수록 빠르고 거침
//                                       · 색 = 편각 arg w (빨강 = 양의 실수 → 노랑 → 초록 → 청록 = 음의 실수 → 파랑 → 자홍) · 밝기 띠 = |w| 가 2 배 될 때마다
//                                       · 영점 = 모든 색이 한 점에 모임 (어두움) · 극 = 같은 모양으로 색이 반대로 돎 · 정의 안 됨 = 검정 · 무한대 = 흰색
//                                       · 창은 검은 바탕 그대로 그 위에 색 → 반투명 눈금선 · 흰 축 · 그래프 · 벡터 · 점은 위에
//                                       · 1600 × 1000 픽셀 (원점 가운데) 을 지금 배율로 계산해 둠 · setZoom · setGrid · setGridAxis 를 부르면 다시 칠함
//                                       · 그리는 용도라 setQuatroMode 에서도 double 로 계산 · 화면이 없어도 계산은 함 (domainColorAt 으로 읽음)
//   gph.clearDomainColor("p");          도메인 컬러링을 지움 (검은 바탕으로)
//   gph.domainColorAt("p", 1 + 2i)      그 점의 색 "#rrggbb" (칠하지 않았거나 범위 밖이면 "")
//   gph.showCompCoord("p");             평면 "p" 를 전용 창 (800 × 600 · 크기 조절 가능) 에 보여 줌 — 가운데가 0 · 오른쪽 = 실수 + · 위 = 허수 +
//   gph.hideCompCoord("p");             창을 닫음 (창의 × 를 눌러도 됨) · 창이 열려 있으면 run 이 끝나도 닫을 때까지 프로그램이 기다림
//   · DisPlayer 를 쓰지 않고 SDL 렌더러로 바로: 오브젝트 · 장면 · 물리를 거치지 않음 · 눈금선은 창 크기가 바뀔 때만 다시 그림 · 점은 묶음 한 번
//   · 평면이 바뀔 때만 다시 그림 — 가만히 있으면 그리지 않음 (DisPlayer 는 매 프레임 다시 그림)
//   · 화면이 없는 곳 (서버 · CI · 웹) 에서는 한 번 알리고 창 없이 계산만 (렌더리스)
//
```

## 부록 · Locmitt

```jb
// Locmitt — 같은 게임을 가진 사람끼리 주고받기 (읽기 전용 설명서 · 0.10.0) · 서버 없이 방장이 곧 서버
//   Use Locmitt call lm;      EXE · HTML · APK 에서 (웹 에디터 · Lite 에서는 안 됨)
//
// ── 방 만들기 · 들어가기 ① 일련번호 (같은 네트워크 · 공유기 · 와이파이) ──
//   lm.host(4);                          방장: 최대 4명 (방장 포함 · 2 ~ 64) 의 방을 엶 → 식 lm.serial = 일련번호 (예: "914-6364")
//                                        EXE · APK 만 (HTML (브라우저) 은 포트를 열 수 없음 → ② 코드 교환)
//   lm.netSerial (EXE 방장)              인터넷용 일련번호 (최대 16자리) — 방장 EXE 가 공유기에 포트를 열어 달라고 (UPnP) 요청해 되면 생김
//                                        · 공유기가 UPnP 를 꺼 두었거나 · 공유기 뒤에 또 공유기 · 통신사 NAT 이면 "" (그때는 짧은 코드 ②)
//                                        · 처음이면 Windows 방화벽이 물을 수 있음 (허용) · 방을 닫으면 공유기의 포트도 닫음
//   lm.join("914-6364");                 참가자: 일련번호로 들어감 (모두 · 들어갈 때까지 기다림 · 8초)
//                                        · 일련번호 = 방장의 같은 네트워크 주소 + 방 번호 (PIN) — 같은 네트워크에 있어야 함
//                                        · 같은 게임 (프로젝트 이름이 같음) 끼리만 · 틀리면 그 줄 오류 (일련번호 · 다른 게임 · 꽉 참 · 못 찾음)
//                                        · https 로 연 웹 페이지에서는 안 됨 (브라우저가 막음 → ② 코드 교환) · 파일로 연 HTML · APK · EXE 는 됨
//
// ── 방 만들기 · 들어가기 ② 짧은 코드 (인터넷 · 같은 네트워크 · P2P · 셋 다 방장) ──
//   lm.offer() as ("code");              방장: 방 코드 (10자 · 예: K7QM-2XAP-9F) → 메신저 등으로 알려 줌 (한 코드로 여러 명 · 다시 부르면 같은 코드 · 식 lm.code)
//   lm.answer(code) as ("reply");        참가자: 방장의 코드로 들어가기를 청함 → 답신 코드 (6자 · 예: 7KQ-2MX) 를 방장에게 보냄
//                                        · 방장이 받아들이면 들어감 (lm.on 이 1 · receive 에 "join") · 기다리는 동안 lm.on 은 0
//   lm.accept(reply);                    방장: 그 답신 코드의 사람을 들임 (청함이 오면 방장의 receive 에 ["knock", 0, "답신 코드"])
//                                        · 공개 MQTT 중계 (남의 공개 서버 여러 곳) 로 연결 정보만 주고받음 — 내용은 코드로 암호화 · 이어진 뒤 데이터는 바로 (P2P)
//                                        · 공개 STUN (주소만 알려 줌) · 데이터 중계 서버는 없음 → 일부 휴대폰 망끼리는 이어지지 않을 수 있음
//                                        · 그 공개 중계들이 모두 멈추면 코드는 안 됨 (일련번호는 그대로 됨)
//                                        · 코드는 jaw.copyText · jaw.pasteText 로 복사 · 붙여넣기
//
// ── 주고받기 ──
//   lm.send(값);                         방의 모두에게 (숫자 · 글자 · 리스트 · compound · 방장이 전함)
//   lm.sendTo(번호, 값);                 한 사람에게
//   lm.receive() as ("m");               올 때까지 기다림 → compound m = [종류, 보낸 번호, 값]
//                                        종류: "join" (들어옴) · "leave" (나감) · "msg" (값) · "end" (방이 닫힘 · 방장과 끊김) · "knock" (방장: 짧은 코드로 누가 들어오려 함 · 값 = 답신 코드)
//   lm.leave();                          나감 (방장이면 방을 닫음 → 참가자에게 "end")
//   lm.kick(번호);                       방장: 내보냄
//
// ── 식 ──
//   lm.on (bit · 방에 있음) · lm.isHost (bit) · lm.me (int · 내 번호 · 방장 = 1) · lm.count (int · 방의 사람 수)
//   lm.msgs (int · 쌓인 것) · lm.code (string · 방장의 방 코드) · lm.serial (string · 방장의 일련번호) · lm.peers (compound · [번호, …])
//   lm.direct (int · 참가자끼리 바로 이어진 수)
//
// ── 이어지는 모양 ──
//   방장이 모두와 이어지고 (별 모양) 참가자끼리는 방장이 다리를 놓아 WebRTC 로 바로 이음 — 안 되면 (15초) 그대로 방장을 거침
//   · 바로 온 것과 방장을 거친 것은 차례가 바뀔 수 있음 · 방장이 나가면 방이 닫힘 ("end")
//
// 예)  방장                                      참가자
//   lm.host(4);                              lm.join("914-6364");
//   print("일련번호: " + lm.serial);          var compound call m = [];
//   var compound call m = [];                loop { lm.receive() as ("m"); print(m); }
//   loop { lm.receive() as ("m");
//          if [m[1] == "msg"]{ print(m[3]); } }
```

## 부록 · DisPlayer

```jb
// DisPlayer — 내장 디스플레이 라이브러리 (읽기 전용 설명서)
// .jb 코드로 만든 라이브러리가 아니라 에디터에 들어 있는 라이브러리입니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;      별칭(dis)은 자유롭게
//
// ── 명령어 ─────────────────────────────
//   dis.setDisplay();            화면을 꽉 채우는 디스플레이를 켬
//                                · 검은 바탕, 가운데 회색 DisPlayer 로고 (색을 바꾸면 사라짐)
//                                · 위쪽 여백 + 오른쪽 위 ✕ (누르면 닫히고 실행도 멈춤)
//                                · 좌표 (0, 0) 은 화면 가운데 (오른쪽 · 위쪽이 +)
//                                · 왼쪽 아래 구석에 작게 [screenX, screenY] (화면 크기) 표시
//   dis.disableScreenScale();    구석의 [screenX, screenY] 표시 끄기
//   dis.enableScreenScale();     다시 켜기 (기본은 켜짐)
//   dis.setResol(720);          해상도 — 화면의 짧은 쪽을 그 단위 수로 (긴 쪽은 화면 비율대로 · 위치 · 크기 · 마우스 · displayX/Y 모두) · 0 = 화면에 맞춤 (기본) · 16 ~ 100000
//   dis.setDisplayColor("#hex"); 디스플레이 색을 헥스코드로 설정 ("#000", "#1e90ff")
//   dis.setVsync(bit); 화면 주사율 맞춤 (vsync) 켜기 · 끄기 (기본 true · false = jaw.setFps 만큼 그림 · HTML 은 브라우저 주사율 그대로) · oje.setVsync 도 같음
//   dis.setParticle([x, y], "텍스쳐 id", [크기 x, 크기 y], 중력 bit, 콜라이더 bit, 개수, 힘, "#색");   알갱이 (불티 · 먼지 · 김) 를 한 번에 뿌림 — 사방으로 힘 만큼 날아가 0.8 ~ 1.4 초 뒤 사라짐 (텍스쳐 "" = 둥근 점 · 텍스쳐 id = mag.setasTexture 로 만든 것) · 콜라이더 bit = 켜면 부딪혀 튕김 (2D = colliders · 3D = jook 몸 · 지형)
//   dis.setFog([x, y] 또는 "오브젝트 id", [dx, dy], 퍼짐 각, "#색", 반지름, 진하기, 뿜는 간격 ms, 수명 ms, "안개 id");   점 안개 — 그 자리에서 안개 덩어리를 계속 뿜음 (굴뚝 연기 · 김 · 드라이아이스 · 새벽 안개)
//     · [dx, dy] = 뿜는 방향 (길이 = 빠르기 단위/초 · [0, 0] = 제자리) · 퍼짐 각 0 ~ 360 도 (360 = 사방) · 반지름 = 덩어리 크기 (자라면서 1.4 배까지) · 진하기 0 ~ 1
//     · 오브젝트 id 를 주면 그 오브젝트를 따라 다님 · 오브젝트 위에 그려짐 (UI 아래) · 같은 안개 id 로 다시 부르면 바뀜
//   dis.setFogTexture("안개 id", "텍스쳐 이름");   덩어리 그림 (mag.setasTexture 로 만든 이름 · "" = 기본 구름 덩어리)
//   dis.setFogRise("안개 id", 세기);   + 위로 뜸 (연기 · 김) · − 아래로 가라앉음 · 0 = 그대로 · 가라앉으면 충돌체 (바닥 · 벽) 위에 머물러 면을 따라 흐름
//   dis.setFogWind([x, y]);   모든 2D 안개를 미는 바람 (단위/초)
//   dis.offFog("안개 id");   그만 뿜음 (이미 나온 덩어리는 수명대로 흩어짐)        dis.clearFog();   2D 안개를 모두 바로 지움
//   dis.setVideoPlayer(…) · dis.videoOff("id") · dis.video.id.time 등 — can.setVideoPlayer 와 같은 값 · 같은 뜻 (Canvas 없이도 됨 · 값의 설명은 Canvas 의 「동영상」)
//   dis.setFullscreen(bit); 전체 화면 켜기 · 끄기 (테두리 없는 전체 화면 · 처음 false · 실행할 때 --fullscreen 과 같음 · HTML 은 키 · 누르기 직후에만 브라우저가 허락) · oje.setFullscreen 도 같음
//   dis.setBright(1.2); · dis.setContrast(1.1); · dis.setSaturation(0.8); 색 보정 — 밝기 · 대비 · 채도 (1 = 그대로 · 0 ~ 4 · 채도 0 = 흑백)
//   dis.setWarmth(0.5); 색온도 (−1 파랗게 ~ 1 따뜻하게 · 0 = 그대로) · dis.setGamma(1.2); 감마 (0.2 ~ 5 · 1 = 그대로)
//   dis.setTint("#ff8040", 0.3); 색 입히기 (색 · 세기 0 ~ 1) · dis.setVignette(0.6, 0.5); 가장자리 어둡게 (세기 0 ~ 1 · 시작 거리 0 = 가운데 ~ 1 = 모서리)
//   dis.resetColor(); 색 보정을 모두 끔 — dis. 는 2D 오브젝트까지 (UI 는 그대로) · oje. 는 3D 장면만 (그 위 2D · UI 는 그대로) · GPU (glm.setGL · HTML) 가 없으면 CPU 로 고침 (느림)
//   dis.setFont("경로.ttf");      글자 오브젝트(dis.setText)의 글꼴을 바꿈 — 모든 글자가 새 글꼴로 (.ttf 만)
//                                · 글꼴은 불러오기 · 끌어다 놓기로 프로젝트에 넣음 (파일 목록에서 누르면 미리보기)
//                                · Magellan 을 쓰면 mag.importFile("fonts/a.ttf") save as ("a"); 로 붙인 이름도 됨: dis.setFont("a");
//                                · 다 읽어야 다음 줄 · 글자 폭도 새 글꼴로 다시 잼
//                                · 이때 가운데 로고가 사라짐
//   dis.setupObject();           이 프로젝트에서 오브젝트 기능을 켬 (오브젝트 명령보다 먼저!)
//   dis.waitF(n);                화면 프레임 n 개만큼 기다림 (보통 60fps → 1 프레임 ≈ 16.7ms)
//                                매 프레임 도는 반복에:  loop{ obj.ball.Xpos = obj.ball.Xpos + 2; dis.waitF(1); }
//                                (보이지 않는 탭에서는 쉬었다가 다시 이어짐 · C 변환에서는 창의 프레임, 약 60fps)
//
// ── 오브젝트 ───────────────────────────
//   []는 행렬 — 위치·크기는 (1, 2) 행렬, 위치는 오브젝트의 가운데
//   dis.setObject([x, y], "id", [가로, 세로], 색);
//                                색: "#ff8800" 또는 114514 처럼 숫자 3·6자리(헥스로 읽음)
//                                같은 id 면 덮어씀 · 처음 그려지면 가운데 로고가 사라짐
//   dis.setObjCyl([x, y], "id", 반지름, 색);
//                                원 오브젝트 — 위치는 원의 가운데 · Scale = [지름, 지름]
//                                (Scale 의 가로·세로를 다르게 바꾸면 타원) · 충돌 판정은 아직 사각형 기준
//   dis.setObjFan([x, y], "id", 반지름, 벌어진 각, 가운데 방향, 색);
//                                부채꼴 오브젝트 — [x, y] = 꼭짓점 (원의 가운데) · 벌어진 각 0 ~ 360 (360 = 원) · 가운데 방향 = 각도 (0 = 오른쪽 · 90 = 위 · 반시계)
//                                Scale = [지름, 지름] · rotateObj 도 꼭짓점을 축으로 돎
//   dis.setFanAngle("id", 각도);   벌어진 각만 바꿈 (준말 setFA) · dis.setFanPivot("id", 각도);   가운데 방향만 바꿈 (준말 setFP · 꼭짓점을 축으로 돎) · 둘 다 for ms 로 천천히 바뀜 — 세 번째 값 = 이징 종류 (moveEase 와 같은 0 ~ 6 · 빼면 고른 빠르기) · 예: dis.setFanAngle("id", 240, 3) for 500;
//   dis.setGraph([x, y], [가로, 세로], "id", [칸 x, 칸 y], [칸 너비 비율], 선 굵기, [강조 x, 강조 y], 선 색, 칸 색, 강조 색);   표 (칸 1 ~ 256개 · 칸 번호는 왼쪽 위부터 1) — 뒤쪽 값은 뺄 수 있음: 값 4개 ([x, y], [가로, 세로], "id", [칸 x, 칸 y]) · 5개 (+ 칸 너비 비율) · 9개 (+ 선 굵기 ~ 강조 색, 비율 없이) · 10개 (전부)
//     칸 너비 비율: [1, 2, 2, 1] = 가운데 두 칸이 두 배 넓음 (가로 칸 수만큼 · 세로 칸은 높이가 같음) · 강조 [x, y] = 한 칸 · [x, 0] = x 번째 열 · [0, y] = y 번째 행 · [0, 0] = 없음 · 기본: 선 2 · 선 #8a8a8a · 칸 #1e1e1e · 강조 #3a7bd5
//   dis.setGraphText("id", [칸 x, 칸 y], "글");   칸 글 ("" = 지움 · 글 색은 칸 색에 맞춰 자동 · 긴 글은 칸에 맞춰 줄어듦) · dis.setGraphGrid("id", [칸 x, 칸 y]);   칸 수 (남는 칸 글은 그대로) · dis.setGraphRatio("id", [비율, …]);   칸 너비 비율 ([] = 같은 너비)
//   dis.setGphCont("id", 행렬, ([시작 칸 x, 칸 y]));   행렬 (또는 줄 목록 [["이름", "점수"], ["가", 30]]) 을 표에 채움 — 칸 수는 그대로 · 행렬 [1, 1] 이 시작 칸에 (빼면 [1, 1] = 왼쪽 위) · 표보다 크면 오류 · 숫자는 print 처럼 글로 · 짧은 줄의 남는 칸은 비움
//   dis.setGraphLine("id", 굵기);   선 굵기 (0 = 선 없음) · dis.setGraphHighlight("id", [x, y]);   강조 칸 · dis.setGraphColor("id", 선 색, 칸 색, 강조 색);   — 표는 사각형 오브젝트라 setObjPos · setObjScale · setObjAlpha · setParent 등도 그대로 씀
//   dis.saveAsSvg("id", "경로.svg");   그 오브젝트와 자식 (setParent · 귀속) 을 SVG 벡터 그림으로 프로젝트 폴더에 저장 — 사각형 · 원 · 다각형 · 부채꼴 · 글자만 (mag 그림 텍스쳐 · 3D 는 빼고 로그에 알림 · 꺼진 · 투명 0 도 뺌) · 그리는 차례 = 층 · 글꼴은 sans-serif 로 바뀜
//   dis.setObjPlg([x1, y1], [x2, y2], [x3, y3], [x4, y4], "id", 색);
//                                다각형 오브젝트 — 꼭짓점 3개(삼각형) 또는 4개 (꼭짓점은 화면 좌표 · 둘레를 따라 차례로)
//                                · dis.setObjPlg([0, 0], [100, 0], [50, 80], "tri", "#ffffff");   ← 꼭짓점 3개
//                                · 위치 = 꼭짓점을 감싸는 사각형의 가운데 · Scale = 그 사각형 크기 (바꾸면 모양이 그 비율로 늘어남)
//                                · 움직이기 · 돌리기 · 투명도 · 레이어 · 부모 · 자식 · UI 는 다른 오브젝트와 같음
//                                · 마우스 판정 (isMouseTouched · 버튼) 은 다각형 모양대로 · 콜라이더는 따로 (사각형) · 텍스쳐 가능 (mag.setObjTexture · wearTexture — 아래 Magellan 설명서)
//   dis.setObjAlpha("id", 0 ~ 255);
//                                투명도 — 0 = 안 보임 · 255 = 불투명 (기본) · 범위 밖은 0 · 255 로 맞춤
//   dis.setObjColor("id", 색);    색 바꾸기 (obj.id.Color = 색; 과 같음)
//   dis.setObjHue("id", 값);   색조를 돌림 — 각도 (120 = 빨강 → 초록) · "set" 이면 색조를 그 각도로 맞춤 (0 빨강 · 120 초록 · 240 파랑)
//   dis.setObjSat("id", 값);   채도 — 1 = 그대로 · 0 = 흑백 · 0 ~ 4 · "set" 이면 채도를 그 값 (0 ~ 1) 으로
//   dis.setObjBright("id", 값);   명도 (밝기) — 1 = 그대로 · 0 = 검정 · 0 ~ 4 · "set" 이면 명도를 그 값 (0 ~ 1) 으로
//   dis.setObjSat("id", 값, "set");   방식 = "mul" (기본 · 늘 원래 색 기준이라 1 · 색조는 0 을 적으면 되돌아옴) · "set" (그 값으로) · 셋은 함께 쓸 수 있음 · 단색 · 글자 · 텍스쳐 · 동영상 모두 바뀜 · 덧씌운 색과 빛 번짐 색은 그대로
//   dis.setObjSat("id", 0) for 500;   서서히 흑백으로
//   dis.setObjOverlay("id", 색, 0 ~ 255);
//                                오브젝트 모양 그대로 그 색을 덧씌움 — 0 = 없음 · 255 = 그 색으로 완전히 덮음 (텍스쳐는 불투명한 곳만 · 글자는 글자 모양만)
//                                · 원래 색 · 텍스쳐는 그대로 (오버레이를 0 으로 하면 원래대로) · 오브젝트 투명도가 낮으면 오버레이도 그만큼 옅어짐
//   dis.rotateObj("id", 각도, ms);
//                                지금 각도에서 각도(도)만큼 더 돌림 — 시계 반대 방향 +, 음수 = 시계 방향 · ms 동안 서서히 (0 = 바로)
//                                · 돌고 있는 중에 또 부르면 그 목표에서 더 돎 (90 두 번 = 180) · 시작하면 한 프레임 뒤 다음 줄 · 끝은 기다리지 않음
//                                · 그림 · 원 · 글자 · 텍스쳐 · 마우스 판정(isMouseTouched · 버튼) · 콜라이더 · 트리거가 같이 돎
//                                  (콜라이더 · 트리거는 오브젝트 가운데를 축으로 간격째 돎 · 돌아간 콜라이더끼리도 정확히 부딪힘)
//                                · 같이 움직이는 것도 한 덩어리로 같이 돎 (위치가 피벗을 축으로 돌고, 각도도 같은 만큼 더해짐)
//                                  - 자식(과 그 자식): 부모의 피벗(위치)을 축으로
//                                  - setLink 로 묶인 오브젝트: 묶인 오브젝트들 피벗의 가운데를 축으로 (둘이면 두 피벗의 중점) — 돌린 오브젝트도 그 축을 돎
//                                  - 자식을 돌리면 그 자식(과 그 아래)만 돎 · 부모는 그대로
//                                · "<태그>" 가능
//   dis.setTilemap([x, y], "타일맵");  타일맵 에디터의 .tl 을 깔기 — 맵의 [0, 0] 지점을 [x, y] 에 · 타일 1칸 = tileSize 단위
//                                · [0, 0] 지점 = 타일맵 에디터의 ⌖ 로 정한 칸의 가운데 (정하지 않았으면 맵 가운데)
//                                · "타일맵" = mag.importFile("map.tl") save as ("타일맵") 로 붙인 이름, 또는 .tl 경로
//                                · 텍스쳐는 .tl 안에 들어 있음 · 레이어마다 오브젝트 하나 ("이름.layer0" …, 다른 것보다 아래에)
//                                · 콜라이더 타일은 보이지 않는 벽으로 자동 설치 ("이름.col…") — 같은 파일에 Use colliders 필요
//                                · 오르기 블럭 칸은 막지 않음 · 같은 이름으로 다시 깔면 예전 것은 지움 · 이미지를 다 그리면 다음 줄
//                                · C 변환은 아직 지원하지 않음
//   dis.setRenderLimit(반지름);   메인 카메라 가운데에서 반지름(화면 픽셀) 안의 오브젝트만 그림 — 0 = 제한 없음 (기본)
//                                · 조금이라도 원 안에 걸치면 그림 · 그리기만 줄임 (물리 · 충돌 · 코드는 그대로)
//                                · 카메라 배율이 2 면 세계 좌표로는 반지름 / 2
//   ── for ms: 시간을 들여 바꾸기 ──
//   dis.setObjAlpha("id", 0) for 500;           500ms 동안 서서히 (페이드 아웃)
//   dis.setObjColor("id", "#ff5d8f") for 800;   색이 서서히 바뀜
//   dis.setObjOverlay("id", "#ffffff", 255) for 250;   서서히 하얗게 덮임 (다시 0 으로 for 250 → 원래 색으로)
//   dis.setObjScale("id", [200, 200]) for 300;  크기가 서서히 (글자는 글자 크기)
//   dis.setObjPos("id", [0, 0]) for 400;        moveObj 처럼 움직임 (끝을 기다리지 않음)
//                                · 바뀌기 시작하면 (첫 프레임) 바로 다음 줄 — 그래서 여러 개를 함께 바꿀 수 있음
//                                  (끝날 때까지 기다리려면 jaw.wait(ms) · moveObj 는 이동이 끝나야 다음 줄) · for 0 / 생략 = 바로
//                                · 같은 오브젝트 · 같은 속성을 다시 바꾸면 앞의 것은 그 자리에서 끝 · "<태그>" 면 모두 함께
//   dis.setObjPos("id", [x, y]);            위치 바꾸기
//   dis.setObjScale("id", [가로, 세로]);     크기 바꾸기
//   dis.setText([x, y], "글자 내용", "id", 크기, 테두리, 색);
//                                글자 오브젝트 — 글자 내용을 화면에 씀 (위치는 글자의 가운데)
//                                크기 = 실제 글자 높이 (화면 단위 픽셀 수 · 가장 높은 글자 H·가 윗끝 ~ 가장 낮은 글자 g·y 아랫끝)
//                                       어떤 글꼴이든 크기 32 면 글자가 32 칸 높이 · 테두리 = true/false (글자색과 대비되는 색)
//                                obj.id.Text = "새 글자"; 로 내용만 바꿀 수 있음
//                                · "첫 줄\n둘째 줄" 처럼 \n 으로 여러 줄 (가운데 맞춤 · 줄 간격 = 크기 × 1.2 · 폭 = 가장 긴 줄)
//                                Scale 은 [글자 폭, 글자 크기] (자동) · Scale 의 Y 를 바꾸면 폰트 크기
//   dis.setTextNudge("id", "left");
//                                글자 오브젝트의 위치 기준점 — 기본 "center" (위치 = 글자 가운데)
//                                "left" 위치 = 왼쪽 끝 · "right" 오른쪽 끝 · "top" 위 끝 · "bottom" 아래 끝
//                                "top left" 처럼 둘을 합치면 그 모서리 ("topleft" · "left-top" 도 됨)
//                                · 글자가 길어지거나 바뀌어도 기준점은 그대로 (왼쪽 맞춤 · 오른쪽 맞춤 점수판 등)
//   dis.setTextNudge("id", 줄, "left");
//                                줄 0 = 글자 전체 (위와 같음) · 줄 1 부터 = 여러 줄 글자 중 그 줄만 가로 정렬 ("left" · "center" · "right" · 32 줄까지) · oje 도 같음
//                                · 눌림 · 트리거 등 판정도 실제 글자 자리로 · nudgeObj 도 기준점에 맞춰 붙임
//   dis.setObjNudge("id", "left");
//                                오브젝트(사각형 · 원 · 다각형 · 이미지 · 글자)의 위치 기준점(피벗) — 방식은 setTextNudge 와 같음
//                                · "left" 면 위치 = 왼쪽 끝 → setObjScale 로 가로를 줄여도 왼쪽 끝은 그대로 (체력바 등)
//                                · 회전은 지금처럼 가운데 기준 · 콜라이더 · 트리거 위치는 그대로 (위치 + 오프셋)
//   dis.setObjPivot("id", [x, y]);
//                                돌릴 때의 회전축 — [x, y] = 오브젝트 가운데에서 잰 px (돌리기 전 모양 기준) · [0, 0] = 가운데로 되돌림
//                                · 예) 가로 100 짜리 문을 왼쪽 끝 경첩으로: dis.setObjPivot("door", [-50, 0]);  dis.rotateObj("door", 90, 500);
//                                · rotateObj · 서서히 돌리기에 모두 적용 · 자식과 묶인 오브젝트도 같은 축으로 같이 돎 · 정해도 지금 자리와 각도는 바뀌지 않음
//                                · 돌면 위치(Xpos · Ypos)도 바뀜 · 크기를 바꿔도 축까지의 px 는 그대로 · 물리의 무게 중심(col.setCenter)은 바뀌지 않음
//   dis.nudgeObj("id", [왼쪽, 위], x간격, y간격);
//                                화면 가장자리에 붙임 — [왼쪽, 위] 는 bit 행렬
//                                [true, true] 왼쪽 위 · [false, true] 오른쪽 위
//                                [true, false] 왼쪽 아래 · [false, false] 오른쪽 아래
//                                간격 = 가장자리에서 띄울 px (dis.setDisplay() 뒤에)
//   dis.moveObj("id") to [x, y] for ms;     ms 동안 [x, y] 로 곧게 이동
//   dis.moveEase("id", [x, y], 종류) for ms;  빠르기 곡선을 골라 [x, y] 로 이동 (끝날 때까지 기다림 · for 를 빼면 1000ms)
//                                종류 0 이징 없음 · 1 ease in-out · 2 ease in · 3 ease out (세제곱) · 4 sin in-out · 5 sin in · 6 sin out
//   dis.moveObj("id") to [x, y] for ms ease ("sinleft");
//                                이동의 빠르기 곡선 — dis.setObjPos(…) for ms ease (…) 도 됨
//                                "linear" 한결같이 (기본) · "sin" 사인 0° ~ 90° (끝에서 느려짐)
//                                "sinright" 0° ~ 45° (거의 한결같이) · "sinleft" 45° ~ 90° (빠르게 나와 끝에서 확 느려짐)
//                                to 에는 [x, y] 나 matrix[1, 2] 변수 (예: to coord)
//                                for 를 빼면 0 (바로 이동) · 이동이 끝나야 다음 줄로
//                                (동시에 움직이려면 run{ } 을 여러 개)
//                                행렬 안의 obj.Xpos · obj.Ypos · obj.Xscale · obj.Yscale
//                                = 그 오브젝트의 지금 값 (예: [obj.Xpos + 10, obj.Ypos])
//   dis.setParent() ("자식") as ("부모");
//                                부모가 움직이면 자식도 같이 움직임 (자식은 따로도 움직일 수 있음)
//                                · ( ) 안은 id 문자열 — 변수 · "a" + n 도 됨 · "" = 자기 자신 (귀속된 파일)
//                                자기 자신이나 자신의 자식을 부모로 하면 오류
//   dis.setParentOf("부모") as ("자식");   dis.setChildOf("자식") as ("부모");   setParent 와 같음 (순서만 다름 · oje 는 3D 도)
//   dis.setLink("id1", "id2");   두 오브젝트를 묶음 — 어느 쪽이 움직여도 다른 쪽이 같은 만큼 같이 움직임
//                                · 부모 · 자식 관계와 상관없음 (부모 · 자식끼리 묶어도 한 번만 움직임)
//                                · 묶인 것끼리 이어짐: setLink("a", "b"); setLink("b", "c"); → a · b · c 가 같이
//                                · dis.setLink("id", ""); = 그 오브젝트를 묶음에서 뺌 · 지우면 자동으로 빠짐
//                                · 위치 · 속도 · 충돌 · moveObj · obj.id.Xpos = … 등 어떤 이동이든 · 크기 · 색은 따로
//                                · "<태그>" 가능 (태그가 붙은 오브젝트마다 묶음) · col.setLink 도 같음
//   dis.escParent("id");         부모 상속 해제 — 이 오브젝트가 부모에게서 떨어짐 (위치 그대로 · 부모가 없으면 아무 일 없음)
//   dis.splitParent("id");       부모의 가정해체 — 이 오브젝트의 자식을 모두 떼어냄 (자식들은 남고 위치 그대로)
//   dis.setVector("vid", "a", "b");   두 오브젝트를 잇는 선 (둘이 움직이면 따라감) · dis.setLine("vid", 굵기, 색); 으로 그림 (굵기 = 화면 단위 · 0 = 안 그림)
//   dis.removeObj("id");         오브젝트 지우기 (자식은 남고 부모 관계만 풀림)
//   dis.setObjRenderable("id");  어디서나 그림 — 2D 오브젝트는 화면 가운데에서 화면 2배 (같은 비율) 넓이 밖에 오래 있으면 그리기 준비 (글자 그림 · 회전 텍스쳐 …) 를 놓고 기다림 (위치 · 크기는 그대로 · 움직임 · 충돌도 그대로) · 이 오브젝트는 늘 준비해 둠
//   dis.setObjRenderableOut("id"); setObjRenderable 을 거둠 (다시 2배 넓이 규칙)
//   dis.disableObj("id");        오브젝트 비활성화 — 안 그리고 · 안 움직이고 · 충돌 · 트리거 · 마우스 판정 없음
//                                (지워지지는 않음 · 값은 읽고 바꿀 수 있음 · 자식도 같이 꺼짐 · 귀속된 코드는 쉼)
//   dis.enableObj("id");         다시 활성화 (멈췄던 속도 · 코드가 이어서 움직임)
//   dis.setTxtContent("id", "내용");  글자 오브젝트(dis.setText 로 만든 것)의 내용을 바꿈 — obj.id.Text = "내용"; 과 같음
//                                · 숫자는 "" + 값 으로 · "<태그>" · "" (자기 자신) 가능 · 글자가 아닌 오브젝트면 오류
//   dis.setObjLayer("id", n);    그리는 순서 (레이어) — 클수록 위에 그림 · 기본 0 · 같으면 먼저 만든 것이 아래
//   dis.ascendObjLayer("id", n); 오브젝트와 그 자식(과 그 아래 자식) 모두의 레이어를 n 만큼 올림 · 음수면 내림
//                                · 각자의 레이어에 더하므로 부모 · 자식 사이의 순서는 그대로 · "<태그>" 가능
//   dis.tagObj("id", "태그");     오브젝트에 태그 붙이기 (여러 개 가능 · 다시 만들어도 유지)
//                                id 란에 "<태그>" 를 쓰면 그 태그가 붙은 오브젝트 모두에 같은 명령
//                                (dis.setObjPos("<enemy>", [obj.Xpos, obj.Ypos - 5]);  dis.removeObj("<bullet>");
//                                 col.setVelocity("<enemy>", [0, -50]);  dis.moveObj("<coin>") to [0, 0] for 300;)
//                                · 행렬 안의 obj.Xpos 등은 오브젝트마다 그 오브젝트의 값
//                                · moveObj 는 모두 함께 움직이고 다 끝나면 다음 줄 · 태그가 붙은 것이 없으면 아무 일 없음
//                                · getVar 처럼 값 하나를 읽는 명령에는 못 씀
//   dis.getVar("id", "이름") as 변수;
//                                이름: coord(= position) · scale · color · text
//                                      · 성분은 "scale[0, 1]" 처럼
//                                받는 변수 형식이 같아야 함:
//                                coord/scale → matrix[1, 2] · 성분 → float · color → string
//   obj.id.Position / obj.id.Scale / obj.id.Color / obj.id.Text
//   obj.id.Xpos / obj.id.Ypos / obj.id.Xscale / obj.id.Yscale   (float 성분)
//                                변수처럼 읽고 바꿈 (var float call x = obj.yaju.Xpos;  obj.yaju.Ypos = 300;)
//                                (obj.yaju.Position = [100, 200];  obj.yaju.Scale[0, 0] = 50;)
//
// ── 파일 귀속 (귀속시킬 파일의 run{ } 바로 안에 씀) ──
//   dis.BelongObj("id");         이 파일 전체를 오브젝트에 귀속 — 그 id 오브젝트가 만들어지는 순간
//                                이 파일의 run{ } 이 그 오브젝트 기준으로 처음부터 실행됨
//                                · 경로를 쓰지 않음: 귀속 선언이 있는 .jb 파일은 누가 부르지 않아도 자동으로 읽힘
//                                · 어느 run{ } 에 써도 파일 전체가 귀속 · 여러 번 쓰면 여러 오브젝트에 귀속
//                                · 아직 귀속되지 않은 채 실행 중이면 (main · sendto 로 실행한 파일) 그 줄에서 바로 귀속
//                                  → 그 뒤로 이 파일의 모든 run{ } 에서 obj.Xpos · "" id · 자식 만들기 등이 그 오브젝트 기준
//                                  (그 오브젝트가 먼저 있어야 함 · 이미 귀속된 실행에서는 아무 일도 하지 않음)
//                                · if · loop 안에는 못 씀 · id 는 비울 수 없음 · 태그 "<…>" 는 안 됨
//                                · main 은 오브젝트가 생길 때 따로 실행되지 않고 그 줄에서만 귀속 (BelongScene 은 main 에 못 씀)
//                                · dis.removeObj 로 지우면 귀속된 코드도 멈춤 (다시 만들면 처음부터)
//                                · 여러 오브젝트에 귀속하면 오브젝트마다 따로 실행 (변수도 따로)
//   귀속된 파일 안에서는:
//     obj.Xpos · obj.Position · obj.Color · obj.Text …   id 없이 = 자기 자신 (obj.Ypos = 10; 도 됨)
//     명령의 id 란을 "" 로 비우면 자기 자신   (dis.setObjPos("", [0, 0]);  col.setVelocity("", [50, 0]);)
//     파일 최상위 var 와 run{ } 바로 안의 var = 그 오브젝트의 변수 (오브젝트마다 따로)
//       → 다른 파일에서 obj.id.변수 로 하나하나 읽고 바꿈 (obj.hero.hp = 50;  obj.enemy2.speed = 3;)
//       (run{ } 안의 var 는 그 줄이 실행된 뒤부터 · loop · if 안의 var 는 안 됨)
//     여기서 새로 만든 오브젝트는 자동으로 그 오브젝트의 자식 (부모를 따라 움직임)
//     부모 오브젝트에 귀속된 파일의 변수(public 아닌 로컬 변수도)는 자식의 귀속 코드에서 이름만으로 읽고 바꿈
//       (부모 → 그 부모 … 가까운 조상부터 찾음 · 내 변수가 같은 이름이면 내 것이 먼저)
//     (setObjPos 같은 명령의 행렬 안에서 obj.Xpos 는 지금 바꾸는 오브젝트의 값)
//   예)  main.jb:    run{ dis.setupObject(); dis.setObject([0, 0], "hero", [40, 40], "#fff"); obj.hero.hp = 80; }
//        player.jb:  var int call hp = 100;
//                    run{ dis.BelongObj("hero"); dis.setObject([obj.Xpos, obj.Ypos + 30], "hpbar", [40, 6], "#f44"); obj.Ypos = 50; }
//
// ── 객체 (메서드 · 상속 · 복제) ──
//   귀속된 파일의 func = 그 오브젝트의 메서드 — 다른 파일에서 오브젝트id.함수(…) 로 부름
//     player.jb:  var int call hp = 100;   func heal(int n){ hp = hp + n; }   func int getHp(){ returnVal(hp); }
//     main.jb:    hero.heal(5);   var int call h = hero.getHp();
//                                · 그 오브젝트의 변수 · obj. (자기 자신) 위에서 실행 · 값을 돌려주는 func 는 식 안에서도
//                                · .jb 의 func 는 그 파일 안에서는 이름만으로 부름 (heal(5);)
//   <태그>.함수(…);               그 태그가 붙은 오브젝트마다 각자의 함수 (다형성) — 예) <enemy>.hit(3);
//                                · 그 함수가 없는 오브젝트 · 꺼진 오브젝트는 건너뜀
//                                · 같은 이름의 함수는 파일마다 매개변수 · 돌려주는 형식이 같아야 함
//   jaw.extends("부모.jb");      run{ } 맨 위 (첫 줄) 에 — 부모 파일의 변수 · 함수 · run{ } 을 물려받음 (파일마다 하나)
//                                · 같은 이름의 func 는 내 것이 이김 · 같은 이름의 var 는 같은 형식으로 다시 쓰면 내 처음 값
//     slime.jb:   var int call hp = 20;   run{ jaw.extends("enemy.jb"); dis.BelongObj("slime"); }
//   dis.cloneObj("원본"(, "새 id")); 오브젝트 복제 — 모양 · 위치 · 크기 · 색 · 글자 · 태그 · 충돌 · 부모를 복사하고
//                                · 새 id 를 빼면 "원본.1" · "원본.2" … 로 붙음 · "졸병.%count%" 처럼 적으면 %count% 가 번호로 바뀜 (이미 있는 id 는 건너뜀 · 지운 번호는 다시 쓰지 않음 · count 라는 변수가 있으면 그 변수의 값) · 번호 붙은 복제본은 run belongObj("원본") isCloned 안에서 "&" 로 다룸
//                                귀속 코드를 새 오브젝트 기준으로 처음부터 (변수는 처음 값 · 자식 · 움직이는 중인 것은 복사하지 않음)
//                                · 복제한 오브젝트의 변수도 obj.새id.변수 · 메서드도 새id.함수()
//                                · var private 변수는 복제한 순간 원본의 값을 이어받고 그 뒤로 따로 · 복제본에서만 도는 코드 = run belongObj("원본") isCloned { ... }
//
// ── 변수 (읽기 전용, 별칭에 따라 이름이 바뀜) ──
//   dis.displayX                 디스플레이 가로 크기 (화면 단위) · Emulator 탭에서도 전체화면과 같은 값
//   dis.displayY                 디스플레이 세로 크기 (화면 단위, 위쪽 여백 제외)
//                                setDisplay() 전에는 0 · 창 크기가 바뀌면 같이 바뀜
//   dis.idWidthmode              bit — 가로 모드(가로 ≥ 세로)면 1, 세로 모드면 0 (화면을 돌리면 바뀜)
//
// ── 화면 단위 (기기와 상관없이 같은 크기) ──
//   화면 단위: 기본은 화면 크기 그대로 (1 단위 = 화면의 1 픽셀 · 모니터 배율 반영) — dis.setResol(n); 이면 짧은 쪽이 n 단위 (긴 쪽은 화면 비율대로 · 0.9.0 까지는 늘 720)
//   · 위치 · 크기 · 글자 크기 · 속도 · 마우스 (can.MouseX/Y) · displayX/Y · setRenderLimit 모두 이 단위
//   · 예: 세로 폰 390 × 844 px → 720 × 1558 · 가로 1280 × 720 창 → 1280 × 720 · 구석의 [screenX, screenY] 도 이 단위
//   · 짧은 쪽 끝은 항상 ±360 — [0, 300] 은 어느 기기에서나 위쪽 가까이 (세로 모드면 위아래로 더 넓음)
//
// ── 예 ─────────────────────────────────
//   Use DisPlayer call dis;
//   run{
//       dis.setDisplay();
//       dis.setDisplayColor("#101820");
//       print("화면 크기: %dis.displayX% x %dis.displayY%");
//
//       dis.setupObject();
//       dis.setObject([500, 500], "yaju", [200, 200], 114514);
//       var float call w = 0;
//       dis.getVar("yaju", "scale[0, 0]") as w;
//       dis.setObjScale("yaju", [obj.Xscale * 2, obj.Yscale]);
//       obj.yaju.Position[0, 1] = 300;
//       dis.moveObj("yaju") to [obj.Xpos + 200, obj.Ypos] for 1000;
//       dis.setText([0, 0], "SCORE 0", "score", 28, true, "#ffd166");
//       dis.nudgeObj("score", [true, true], 16, 12);   // 왼쪽 위에 붙임
//       obj.score.Text = "SCORE 10";
//   }
//
// · C 변환: DisPlayer · colliders · Canvas · Magellan 을 쓰면 SDL2 로 창(팝업)을 띄워 똑같이 그리고 움직입니다.
//   빌드:  gcc main.c -o main -pthread -lm $(sdl2-config --cflags --libs)   (글자를 쓰면 + -lSDL2_ttf · 이미지를 쓰면 + -lSDL2_image)
//   · 프로그램은 다른 스레드에서 돌고 창은 약 60fps · 창을 닫으면 프로그램도 끝
//   · 창을 열지 않았으면 프로그램이 끝날 때 끝 · 열었으면 창을 닫을 때까지 (속도 · 물리는 계속)
//   · 글자는 한글 글꼴을 자동으로 찾음 (못 찾으면 JB_FONT=글꼴.ttf 로 지정)
//   · 귀속된 파일 (BelongObj · BelongScene) 의 run 은 각자 다른 스레드로 동시에 실행
```

## 부록 · obJector

```jb
// obJector — 3D 내장 라이브러리 (읽기 전용 설명서 · 0.9.2) · DisPlayer 의 형제
//   Use obJector call oje;
//   · DisPlayer 와는 같은 장면에서 같이 쓸 수 없습니다 (Brothers Burst — 장면마다 2D 아니면 3D · 다른 장면이면 한 프로젝트에 같이 있어도 됨 · Canvas 장면 참고) · 3D 장면에서는 colliders · SeongBin 도 안 됨
//   · 2D 는 UI 로만: oje.setText · setObject · setObjCyl · setObjPlg 로 만든 2D 오브젝트는 화면에 고정 (3D 위에 그림)
//   · (0.10.2) 3D 위 2D 층: 3D 장면에서 dis. 로 만든 2D 오브젝트는 3D 위의 2D 층 — 2D 장면과 똑같이 (2D 좌표 · 레이어 · colliders 충돌 · SeongBin 카메라 · Canvas 누르기) · oje. 로 만든 2D 는 지금처럼 UI · 장면은 먼저 oje.setDisplay(); 로 3D 로 정한 뒤 dis.setupObject(); (2D 장면에서 oje. 명령은 여전히 Brothers Burst)
//   · DisPlayer 와 같은 이름의 명령은 그대로 씀 (setDisplay · setupObject · waitF · setDisplayColor · setResol · setObjColor · setObjAlpha · removeObj · cloneObj · tagObj · disableObj · BelongObj …)
//   oje.setStream("id", bit);   1 = 카메라에서 멀면 (월드 반경 · 월드가 없으면 500) 잠듦 — 안 그리고 · 안 움직임 · 지워지지 않고 값은 그대로 읽힘 · 가까워지면 깨어남
//   · 하위 라이브러리: Canvas (3D 누르기 · 버튼) · Magellan (면 텍스쳐 · 3D 모델 이름 붙이기) · YunMint (3D 카메라 · SeongBin 대신) · soundMaster (3D 위치 소리)
//   · EXE · HTML · APK · 웹 판 (Lite) 모두
//
// ── 좌표 ───────────────────────────────
//   Y 가 위 (대부분의 .obj 파일과 같음) · X 오른쪽 · Z 앞쪽 (화면 밖) · 단위는 자유 (크기 · 카메라 거리와 맞추면 됨)
//   돌림 [x, y, z] (도) — 적용 차례 Z → X → Y
//
// ── 시작 ───────────────────────────────
//   oje.setDisplay();  oje.setupObject();         DisPlayer 처럼 화면 · 오브젝트 기능을 켬
//
// ── 모델 만들기 ─────────────────────────
//   oje.setCube([x, y, z], [가로, 높이, 깊이], "id", 색);
//                                정육면체 (상자) — 면마다 오브젝트 "id_1" ~ "id_6" (색 · 투명도 · 텍스쳐를 따로)
//                                · 처음 만들 때 1 = 윗면 · 2 = x+ 쪽 · 옆면은 위에서 볼 때 시계 반대로 3 (z-) · 4 (x-) · 5 (z+) · 6 = 밑면
//                                · 면은 모델을 돌리면 같이 돎 (1 이 늘 위인 것은 아님) · 같은 id 로 다시 하면 위치 · 크기를 바꿈
//                                  (색이 앞과 같으면 면마다 바꾼 색 · 텍스쳐는 그대로 · 다르면 모든 면이 그 색)
//                                · 텍스쳐: mag.setObjTexture("id_1", "그림", [0, 0], [64, 64]); — 옆면은 그림 위쪽이 위 · 윗면은 z- 쪽 · 밑면은 z+ 쪽
//   oje.setSphere([x, y, z], [지름 x, y, z], "id", 색);      구 (면 하나 = "id_1" · 텍스쳐는 경위도로 감음)
//   oje.setPlane([x, y, z], [가로, 0, 깊이], "id", 색);       바닥판 (위를 봄 · 면 "id_1")
//   oje.setPanel([x, y, z], [x, y, z], "id", 색);        판 (두 꼭짓점 = 마주 보는 꼭짓점인 직사각형 · 양면 — 면 "id_1" 앞 · "id_2" 뒤)
//                                · 앞 (id_1) = 1점이 왼아래 · 2점이 오른위로 보이는 쪽 · 텍스쳐는 그 쪽에서 바로 놓임 (1점이 위면 뒤집힘)
//                                · y 가 다르면 선 판 (가로 = (x1, z1) → (x2, z2)) · y 가 같으면 누운 판 · [x, y] 둘 = 예전 꼴 (XY 위 · Z 는 0)
//   oje.setPolyPanel([x, y], [x, y], [x, y](, [x, y]), "id", 색);   꼭짓점 3 · 4 개의 선 판 (dis.setObjPlg 와 같은 꼴 · XY 위 · 양면)
//   oje.setVideoPlayer([x, y, z], [가로, 세로], "id", "영상", 시작 ms, 끝 ms, 볼륨);   3D 공간에 선 동영상 판 — 가운데 [x, y, z] · 크기 [가로, 세로] · 앞 = +Z · 양쪽 다 보임 · 빛과 그늘 없이 영상의 제 색 (빛을 받게 하려면 opx.setObjGlow("id", -1, true))
//                                  · 다른 3D 오브젝트처럼 옮기고 돌리고 누를 수 있음 (rotateObj · setModelPos · jook 등) · 면 "id_1" 앞 · "id_2" 뒤
//   oje.setVideoPlayer("tv_5", "영상", 시작 ms, 끝 ms, 볼륨);   오브젝트의 한 면에 동영상을 입힘 — 예: 큐브의 앞면 "tv_5" · 모델 id ("tv") 를 적으면 모든 면
//                                  · 면 id 가 동영상 id : oje.videoPause("tv_5", true) · oje.video.tv_5.time · videoOff 나 "off" 로 끝나면 동영상만 벗겨지고 오브젝트는 남음
//   oje.setVideoPlayer([x, y], [w, h], "id", "영상", 시작 ms, 끝 ms, 볼륨);   화면 위 (UI) 의 동영상 — can.setVideoPlayer 와 같음 · [w, h] 는 빼도 됨
//                                  · 제어 · 값은 can. 과 같음 : oje.videoOff · videoPause · videoSeek · videoVol · videoLoop · oje.video.id.time / length / done · 마지막 값은 "hold" (기본) · "off" · "loop"
//   oje.setObjHue("id", 값);   색조를 돌림 — 각도 (120 = 빨강 → 초록) · "set" 이면 색조를 그 각도로 맞춤 (0 빨강 · 120 초록 · 240 파랑)
//   oje.setObjSat("id", 값);   채도 — 1 = 그대로 · 0 = 흑백 · 0 ~ 4 · "set" 이면 채도를 그 값 (0 ~ 1) 으로
//   oje.setObjBright("id", 값);   명도 (밝기) — 1 = 그대로 · 0 = 검정 · 0 ~ 4 · "set" 이면 명도를 그 값 (0 ~ 1) 으로
//   oje.setObjSat("id", 값, "set");   방식 = "mul" (기본 · 늘 원래 색 기준이라 1 · 색조는 0 을 적으면 되돌아옴) · "set" (그 값으로) · 셋은 함께 쓸 수 있음 · 단색 · 글자 · 텍스쳐 · 동영상 모두 바뀜 · 덧씌운 색과 빛 번짐 색은 그대로
//   oje.setObjSat("id", 0) for 500;   서서히 흑백으로
//     3D 는 모델 id = 모든 면 · 면 id ("box_5") = 그 면만 · 지형 (Terra) · 기체에는 쓸 수 없음
//   oje.setMesh([x, y, z], [크기 x, y, z], "id", 꼭짓점, 면, 색);
//                                직접 만든 모양 — 꼭짓점 = [[x, y, z], …] · 면 = [[번호 셋이나 넷], …] (밖에서 볼 때 시계 반대 · 번호는 1 부터)
//                                · 면마다 "id_k" · 예) 정팔면체
//                                  var compound call v = [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]];
//                                  var compound call f = [[1, 3, 5], [3, 2, 5], [2, 4, 5], [4, 1, 5], [3, 1, 6], [2, 3, 6], [4, 2, 6], [1, 4, 6]];
//                                  oje.setMesh([0, 0, 0], [1, 1, 1], "oct", v, f, "#ffd166");
//   ── 부드러운 모델링 (0.9.8) — 아래 넷은 기본으로 부드러운 음영 · 크기로 늘림 · 같은 id 로 다시 하면 바꿈 ──
//   oje.setShape([x, y, z], [크기 x, y, z], "id", "도형", 값, 색);
//                                단위 상자 (-0.5 ~ 0.5) 안의 도형 · 값 = 숫자 하나 · [값, …] · 없으면 0 (빈 [] 는 쓸 수 없음 · 빠진 값은 기본)
//                                cylinder [둘레 24] · cone [24] · pyramid [옆면 수 4] · capsule [둘레 12, 끝 비율 0.5] (크기 [1, 2, 1] 이면 끝이 둥긂)
//                                torus [둘레 24, 관 둘레 12, 굵기 0.4] · hemisphere [12] (크기 y = x / 2 이면 반구) · wedge (쐐기 · 값 0)
//                                icosphere [단계 0 ~ 4 · 2] (고른 삼각형 구) · stairs [계단 수 5] · tube [24, 두께 0.25] (속 빈 관)
//                                arch [16, 두께 0.3] · roundbox [모서리 0.12, 둥근 칸 3]
//                                · 면 = "id_1" … (cylinder 1 옆 · 2 위 · 3 아래 · wedge 1 빗면 … · roundbox 는 상자처럼 6 면)
//   oje.setLathe([x, y, z], [크기], "id", [[반지름, 높이], …], 둘레 칸 (3 ~ 128), 색);
//                                옆모양 선을 y 축 둘레로 돌려 만듦 (꽃병 · 병 · 체스 말) · 반지름 0 인 점 = 막힌 끝
//   oje.setExtrude([x, y, z], [크기], "id", [[x, y], …], [[[x, y], …], …], 두께, 색);
//                                2D 외곽선 (둘째 값) 을 두께만큼 앞뒤로 돌출 · 셋째 값 = 구멍들 (없으면 []) · 면 = "id_1" 앞 · "id_2" 뒤 · "id_3" 옆
//   oje.setText([x, y, z], "글자", "id", 크기, 두께, 색);
//                                3D 글자 — 글꼴 외곽선을 두께만큼 돌출 (구멍 · 한글 그대로) · 크기 = 글자 높이 (단위) · 면 = "id_1" 앞 · "id_2" 뒤 · "id_3" 옆
//                                · [x, y] 로 쓰면 지금처럼 화면 2D 글자 (can.setText 와 같음)
//   oje.setParentOf("부모") as ("자식");   oje.setChildOf("자식") as ("부모");
//                                3D 부모 · 자식 — 코드로 부모를 옮기거나 돌리면 (setModelPos · moveModel · setRotation · rotateObj · 이징) 자식도 같이 (위치 · 회전 · 크기는 따로)
//   oje.setLink("a", "b");      둘을 묶음 — 어느 쪽을 옮기거나 돌려도 같이 · oje.escParent · splitParent 도 2D 와 같음
//                                · 물리 (jook) 로 움직인 것은 따라가지 않음
//   oje.setVector("vid", "a", "b");   두 오브젝트를 잇는 선 (둘이 움직이면 따라감 · 같은 vid 로 다시 쓰면 바꿈)
//   oje.setLine("vid", 굵기, 색);     그 선을 그림 (굵기 = 단위 · 0 = 안 그림)
//   oje.setBlob([x, y, z], [크기], "id", [[x, y, z, 반지름], …], 촘촘함 (6 ~ 96), 색);
//                                메타볼 — 공들이 녹아 이어진 모양 (값 = Σ r² / 거리² 이 1 인 곳이 표면) · 반지름이 음수면 그 자리를 파냄
//                                · 공 좌표는 위치 기준 그대로 · 촘촘함이 클수록 매끈 · 느림 (애니메이션 24 ~ 44 · 정지 64 ~ 96)
//                                · 같은 id 로 다시 부르면 모델 자리에 내용만 바꿈 → 프레임마다 불러 애니메이션 (메모리 안 쌓임 · 예제 metaball · slime)
//   oje.setSurface([x, y, z], [크기], "id", 꼭짓점, 면, 색);
//                                직접 만든 다각형 — setMesh 와 같지만 면 하나에 꼭짓점 3 개 이상 (n 각형) · 모두 한 면 "id_1" · 상자 감기 텍스쳐
//   oje.setSmooth("id", 단계);       -1 = 평평한 면 · 0 = 부드러운 음영 · 1 ~ 4 = 세분화 (둥글게 · 단계마다 면 4 배 · 모든 모델에 됨)
//                                · 모서리가 60 도보다 꺾인 곳은 날카롭게 남음 (원기둥 위 테두리 등)
//   oje.setFaceCurve("id", 면, 높이, 이징);   (0.9.8) 면을 곡선으로 부풀림 — 면 = 1 부터 (setSurface · setMesh 는 적은 차례 · 큐브는 id_1 ~ 6 과 같음 · 0 = 모든 면) · 높이 = 법선 쪽 (음수 = 오목하게)
//                                · 이징 = moveEase 와 같은 번호로 곡선 모양: 0 곧게 (뿔) · 1 in-out (종) · 2 in (뾰족) · 3 out (둥근 지붕) · 4 sin in-out · 5 sin in · 6 sin out (반구 비슷)
//                                · 모서리는 그대로 (이웃 면과 틈 없음) · 가운데로 갈수록 둥글게 · 여러 번 부르면 겹침 · 평평이었으면 부드러운 음영으로 · 모양을 새로 만드는 명령 (프레임마다 부르지 않음)
//                                예) oje.setCube([0, 0, 0], [1, 1, 1], "pillow", "#e07050"); oje.setFaceCurve("pillow", 0, 0.3, 1);   // 쿠션
//   oje.setModel([x, y, z], [크기 x, y, z], "id", "모델");
//                                .obj · .gltf · .glb · .stl · .ply 파일 — "모델" = mag.importFile("ship.obj") save as ("ship"); 의 이름 또는 프로젝트 안 경로 ("models/ship.glb")
//                                · .mtl 의 재질마다 면 "id_1" … (Kd = 색 · map_Kd = 텍스쳐 · 그림은 프로젝트에 같이 넣음) · 재질이 없으면 "id_1" 하나
//                                · v · vt · f (다각형은 삼각형으로) · 음수 번호 · vn 은 읽지 않음 (면마다 평면 음영) · 크기 1 = 파일의 크기 그대로
//                                · glTF 2.0 (.gltf + .bin · 그림 · data: · .glb 한 파일): 장면의 메쉬를 마디 변환째 하나로 · 재질마다 면 (baseColorFactor = 색 · baseColorTexture = 텍스쳐 · 안에 든 png · jpg 도)
//                                  삼각형 · 띠 · 부채만 (선 · 점 · 모프 · Draco 압축은 읽지 않음) · 스킨 · 애니메이션은 아래 「뼈 · 동작」
//                                · STL (바이너리 · 글자) · PLY (ascii · 바이너리): 면 "id_1" 하나 · STL = 흰색 · PLY 꼭짓점 색 = 그 평균 · 축은 파일 그대로 (Z 가 위인 파일은 setRotation 으로)
//
// ── 뼈 · 동작 (glTF 의 스킨 · 애니메이션) ──────────────────────────────
//   어깨가 이어진 채 뼈를 따라 휘는 캐릭터 — .glb · .gltf 를 oje.setModel 로 놓으면 뼈와 동작도 함께 읽음 (GL · HTML 은 GPU 가 · 기본 그리기는 CPU 가 휨)
//   oje.playModelAnim("id", "동작", 반복) for 200;
//                                    · 동작 이름 "" = 기본 자세로 돌아감
//                                그 동작을 틂 — 반복 1 = 계속 · 0 = 한 번 하고 끝 자세 · for 200; = 앞 동작에서 200 ms 동안 섞이며 넘어감 (빼면 바로)
//                                · 동작 이름은 파일에 든 것 (이름이 없으면 "anim1" …) · 틀리면 오류에 있는 이름을 모두 보여 줌
//   oje.stopModelAnim("id");                   지금 자세에서 멈춤
//   oje.setModelAnimSpeed("id", 빠르기);          빠르기 — 1 = 그대로 · 2 = 두 배 · 0 = 멈춤 · 음수 = 거꾸로
//   oje.setAnimLayer("id", "뼈", "동작");
//                                그 뼈부터 아래만 다른 동작을 되풀이 (달리면서 쏘기) · 동작 "" = 그만 · for 200; = 섞으며 (한 모델에 4 개까지)
//   oje.setBoneChild("id", "Hand_R") as ("sword");
//                                검이 손뼈를 따라감 — 붙이기 전의 위치 · 회전 = 뼈에서 떨어진 만큼 · 떼기 = oje.escParent("sword")
//   oje.setBoneLook("id", "Head", [x, y, z]);
//                                뼈 (고개 등) 를 그 점으로 돌림 — 동작 위에 얹힘 · 80 도까지 · 부를 때마다 새 점 · oje.setBoneLook("id", "Head"); = 그만 (4 개까지)
//   oje.setBoneIK("id", "FootL", [x, y, z]);
//                                뼈의 끝 (손 · 발) 을 그 자리 (세계 좌표) 로 — 위쪽 뼈가 함께 굽음 (IK) · 동작 위에 얹힘 · 다시 부르면 새 목표 · 못 닿으면 그쪽으로 뻗기만 함
//   oje.setBoneIK("id", "HandR", "sword", 3) for 200;
//                                셋째 값이 "id" 면 그 3D 오브젝트를 따라감 · 넷째 = 함께 굽는 뼈 수 (빼면 2 · 1 ~ 16) · for 200; = 200 ms 동안 부드럽게
//   oje.setBoneIK("id", "FootL");           그만 (for 도 됨) · 한 모델에 8 개까지
//   oje.setIKBend("id", "FootL", [0, 0, 1]);
//                                무릎 · 팔꿈치가 굽는 쪽 (모델 축) — 빼면 지금 동작에서 굽어 있는 쪽
//   oje.setFootIK("id", ["FootL", "FootR"], 0.5);
//                                발을 땅에 붙임 — Terra 땅 · 동굴 · jook 콜라이더의 높이에 맞추고 발바닥을 기울임 · 골반은 낮은 발에 맞춰 내려감 · 셋째 = 맞출 높낮이의 한도 (더 높거나 낮은 땅은 무시) · oje.setFootIK("id"); = 끔 (뛰는 동안은 끄기)
//   oje.isIKReached("id", "FootL")         setBoneIK (또는 kef 종류 5) 가 목표에 닿으면 1 · 못 닿으면 0 (bit)
//   obj.id.anim · obj.id.animEnd
//                                지금 동작의 이름 (string · 없으면 "") · 한 번짜리 동작이 끝났으면 1 (bit)
//   · 충돌 상자 · opx.setRayTrace 의 그림자는 처음 자세 기준 · 모프 타깃 (표정) 은 읽지 않음 · cloneObj 는 자세까지 복사
//   예: oje.setModel([0, 0, 0], [1, 1, 1], "hero", "models/hero.glb");  oje.playModelAnim("hero", "Walk", 1);
//
// ── 움직이기 ───────────────────────────
//   oje.setModelPos("id", [x, y, z]);           바로 그 자리로
//   oje.moveModel("id", [x, y, z], ms);         ms 동안 곧게 (기다리지 않음)
//   oje.moveEase("id", [x, y, z], 종류) for ms; 빠르기 곡선을 골라 이동 (기다리지 않음 · for 를 빼면 1000ms)
//                                종류 0 ~ 6 은 dis.moveEase 와 같음 · UI (2D) 오브젝트는 [x, y] 만 쓰고 끝날 때까지 기다림
//   oje.setRotation("id", [x, y, z]);           돌림을 그 각도로
//   oje.rotateModel("id", [x, y, z], ms);       지금 각도에서 더 돌림 (ms 동안 · 0 = 바로 · 도는 중에 또 부르면 그 목표에서 더)
//   oje.setModelScale("id", [x, y, z]);         크기
//   obj.id.Xpos · obj.id.Ypos · obj.id.Zpos     위치 (읽기 · 넣기) · obj.id.Xscale · Yscale · Zscale 크기 · obj.id.Color
//   · 태그 · removeObj · cloneObj (면도 같이) · disableObj · BelongObj (귀속 코드) · 메서드 모두 2D 오브젝트처럼 · 면만 지우거나 복제할 수는 없음
//   oje.rotateObj("id", [x, y, z], ms);         3D 모델 (면이면 그 모델) 은 rotateModel 과 같음 — x · y · z 축마다 · UI (2D) 는 dis 처럼 각도 하나
//   oje.rotateObj("id", "축", 각도, 종류) for ms;   3D 모델을 "x" · "y" · "z" 한 축으로 더 돌림 · 종류 = moveEase 와 같은 0 ~ 6 · for 를 빼면 1000ms
//                                · 기다리지 않음 (도는 동안 다음 줄이 바로 실행)
//
// ── 카메라 · 빛 ─────────────────────────
//   oje.orbitCamera(방위각, 고도, 거리);        보는 곳 (기본 [0, 0, 0]) 을 둘러싼 카메라 — 방위각 = 위에서 볼 때 돈 각도 · 고도 = 내려다보는 각도 (-89 ~ 89)
//   oje.orbitDrag(1);                           화면을 누른 채 끌면 카메라가 돎 (블렌더식 턴테이블 · 물체가 마우스를 따라 돎) · 0 = 끔
//   oje.orbitDrag(2);                           끌기 + 마우스 휠 · 두 손가락 오므리기로 거리 (가까이 · 멀리)
//   oje.orbitTarget([x, y, z]);                 각도 · 거리는 그대로 두고 보는 곳만 옮김 · … for 500; = 500 ms 동안 부드럽게 (끝으로 갈수록 느리게)
//   oje.orbitLimit(최소 거리, 최대 거리, 최소 고도, 최대 고도);   끌기 · 휠로 갈 수 있는 범위 (최대 거리 0 = 끝 없음 · 고도 -89 ~ 89)
//   oje.CamYaw · oje.CamPitch · oje.CamDist     지금 방위각 (도) · 고도 (도) · 거리 — 끌어서 돌린 것도 반영 (float · 읽기만)
//   oje.CamX · CamY · CamZ                      카메라 (눈) 위치 · oje.CamAtX · CamAtY · CamAtZ = 보는 곳
//   oje.CamZoom                                 메인 카메라의 배율 (yun.cam.이름.setZoom · 안 썼으면 1)
//                                · 궤도가 아닐 때 (setCamera · lookAt · YunMint follow 뒤) 에도 지금 눈 · 보는 곳에서 계산 · 화면이 안 켜졌으면 0
//                                · 예: var float call y = oje.CamYaw; … 나중에 oje.orbitCamera(y, p, d); 로 되살림
//   oje.setCamera([눈 x, y, z], [보는 곳 x, y, z]);   카메라 자리와 보는 곳을 바로
//   oje.setFov(도);                             세로 시야각 (기본 50 · 5 ~ 170)
//   oje.setLight([x, y, z], 1);                 빛이 오는 방향 (기본 [-0.4, 1, 0.6] = 왼쪽 위 앞)
//   oje.setAmbient(0.35);                       주변광 (0 ~ 1) — 빛을 등진 면의 밝기
//   oje.setLight("id", 1, "#ffd166");         그 오브젝트 (모델 · 면 id_k) 자체의 발광 — 빛을 받지 않아도 그 색으로 밝음 (세기 0 = 끔 · 텍스쳐 면은 원래 밝기까지)
//   oje.setObjLight("id", 1, "#ffffff");      그 오브젝트가 광원 — 둘레의 3D 면을 그 색으로 비춤 (점광 · 따라 움직임 · 4 단위 떨어지면 절반 · 자기는 비추지 않음 · 세기 0 = 끔 · 한 번에 16 개)
//   oje.setPoint("id", [x, y, z]);             보이지 않는 점 마커 — 다시 쓰면 옮김 · setModelPos · moveModel · YunMint follow · lookAt · setObjLight 에 씀
//   oje.setRenderMode("range");                그리기 범위 — "all" = 전부 (처음) · "range" = 눈에서 setRenderDistance 안의 폴리곤만 · "watchable" = 화면에 보이는 폴리곤만 (거리도 함께)
//   oje.setRenderDistance(100);                 그리기 거리 (단위 · 처음 100 · 0 = 끝 없음) — 넓은 맵 · 끝없는 맵에서 먼 것을 빼 빠르게
//   oje.setExRender(12);                       흐리게 그리기 (3D) — 12 단위 밖부터 점점 안개 (배경색) 로 흐려지고 텍스쳐는 뭉개짐 · 24 (2배) 밖은 안 보임 (그리지 않음) · 0 = 끔 (처음)
//   oje.setShader("shaders/gray.glsl");        3D 화면을 프로젝트의 셰이더 파일로 고쳐 그림 ("" = 없음 · 2D · UI 는 그대로 · glm.setGL() 필요)
//                                             · 파일 = vec3 shader(vec3 color, vec2 uv) { … }  — color = 그 화소의 색 · uv = 0 ~ 1 (왼쪽 아래가 0, 0)
//                                             · 쓸 수 있는 것: screen(uv) 화면의 다른 자리 색 · size 화면 크기 (화소) · time 흐른 초 · 흑백 예: float l = dot(color, vec3(0.299, 0.587, 0.114)); return vec3(l);
//   oje.setAntiAliasing(1);                    모서리 계단 없애기 (3D) — 0 = 끔 (처음) · 1 = 모서리만 (가벼움) · 2 = 시간 누적 (여러 장을 모아 가장 매끈함 · 가는 선의 반짝임도 줄어듦)
//                                GPU 그리기 (glm.setGL) 에서 1 과 2 가 다름 · 기본 그리기는 0 이 아니면 2배 판에 그려 줄임 · true · false 도 그대로 됨
//   oje.setFocus(8, 1);                        초점 — 카메라에서 8 만큼 떨어진 곳이 또렷하고 앞뒤가 흐려짐 · 뒤 = 흐림 (0 = 끔 · 1 = 보통 · 클수록 많이)
//   oje.setFocus("hero", 1);                   그 3D 오브젝트에 초점을 맞춤 (움직이면 초점도 따라감) · GPU 그리기 · EXE · HTML
//   oje.setMotionBlur(0.5);                    움직임 흐림 (0 ~ 1 · 0 = 끔) — 카메라와 움직이는 3D 오브젝트 (화면에서 큰 것부터 여덟 개) 가 지나간 쪽으로 번짐 · GPU 그리기 · EXE · HTML
//   oje.setParticle([x, y, z], "텍스쳐 id", [크기 x, 크기 y, 크기 z], 중력 bit, 콜라이더 bit, 개수, 힘, "#색");   3D 알갱이 — 늘 화면을 바라보는 작은 판 (불티 · 먼지 · 김 · 바닥과는 부딪히지 않음)
//   oje.setFog([x, y, z] 또는 "오브젝트 id", [dx, dy, dz], 퍼짐 각, "#색", 반지름, 진하기, 뿜는 간격 ms, 수명 ms, "안개 id");   점 안개 — 그 자리에서 안개 덩어리를 계속 뿜음 (굴뚝 연기 · 김 · 드라이아이스 · 새벽 안개)
//     · [dx, dy, dz] = 뿜는 방향 (길이 = 빠르기 단위/초 · [0, 0, 0] = 제자리) · 퍼짐 각 0 ~ 360 도 (360 = 사방) · 반지름 = 덩어리 크기 (자라면서 1.4 배까지) · 진하기 0 ~ 1
//     · 오브젝트 id 를 주면 그 오브젝트를 따라 다님 · 땅에 닿으면 땅을 타고 흐름 · optix 빛을 받음 · 카메라가 안개 속이면 화면이 안개 색으로 덮임 · 같은 안개 id 로 다시 부르면 바뀜
//   oje.setFogTexture("안개 id", "텍스쳐 이름");   덩어리 그림 (mag.setasTexture 로 만든 이름 · "" = 기본 구름 덩어리)
//   oje.setFogRise("안개 id", 세기);   + 위로 뜸 (연기 · 김) · − 가라앉아 땅을 따라 퍼짐 (드라이아이스 · 새벽 안개) · 0 = 그대로
//   oje.setFogWind([x, y, z]);   모든 3D 안개를 미는 바람 (단위/초)
//   oje.offFog("안개 id");   그만 뿜음 (이미 나온 덩어리는 수명대로 흩어짐)        oje.clearFog();   3D 안개를 모두 바로 지움
//   YunMint: yun.cam.이름.follow("모델 id") · setZoom · moveCamto([x, y, z]) · rotateCam([x, y, z]) · lookAt · setFov · orbit (YunMint 설명서) — SeongBin 은 3D 장면에서 쓸 수 없음
//
// ── 누르기 ─────────────────────────────
//   can.obj.id.isMouseTouched · can.setasButton("id") · IsButtonClicked … — 모델 id 나 면 id ("box_2") 모두 · 가장 앞에 보이는 면으로 판정
//
// ── 한계 ───────────────────────────────
//   · 깊이 버퍼가 없어 삼각형마다 깊이 순서로 그림 — 서로 꿰뚫는 면은 앞뒤가 틀릴 수 있음
//   · 텍스쳐는 삼각형을 잘게 나눠 원근을 흉내 냄 · 반복 UV (1 을 넘음) 는 삼각형마다 한 칸 안으로 옮김
//   · 그림자 · 반사 · 부드러운 음영 (법선) 은 없음 · 아주 많은 삼각형 (수만 개) 은 느림
//
// ── 예) 끌어 돌려 보는 상자 ─────────────
//   Use obJector call oje;  Use Magellan call mag;
//   run{
//       oje.setDisplay(); oje.setupObject(); oje.setDisplayColor("#3d3d3d");
//       oje.setCube([0, 0, 0], [2, 2, 2], "box", "#e08040");
//       oje.setObjColor("box_2", "#4080e0");
//       oje.orbitCamera(35, 25, 7);  oje.orbitDrag(1);
//       oje.setText([0, 0], "끌어서 돌리기", "help", 24, false, "#ffffff");  oje.nudgeObj("help", [true, true], 16, 16);
//       loop{ oje.rotateModel("box", [0, 1, 0], 0); oje.waitF(1); }
//   }
```

## 부록 · colliders

```jb
// colliders — DisPlayer 의 하위 내장 라이브러리 (읽기 전용 설명서)
// DisPlayer 에 종속됩니다: 같은 파일에 Use DisPlayer 가 있어야 하고,
// dis.setupObject() 로 만든 오브젝트에만 씁니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;
//   Use colliders call col;
//
// ── 명령어 ─────────────────────────────
//   col.setVelocity("id", [x, y]);   속도 벡터 (px/초, 오른쪽·위쪽이 +)
//                                    · 행렬 안의 obj.Xvel · obj.Yvel = 그 오브젝트의 지금 속도
//                                      (예: col.setVelocity("ball", [obj.Xvel, obj.Yvel - 10]);)
//   col.setVelocityX("id", 속도);    가로 속도만 바꿈 (세로는 그대로) · col.setVelocityY("id", 속도) 는 세로만
//                                      (예: col.setVelocityX("p", 120);  col.setVelocityY("p", obj.Yvel + 300);)
//
// ── 속도 속성 (변수처럼 읽고 바꿈) ──────
//   obj.id.Velocity   matrix[1, 2]     obj.id.Xvel · obj.id.Yvel   float
//                                    (obj.ball.Yvel = 0;  getVar("ball", "velocity") 도 가능)
//                                    · 바꾸거나 묶어두기 전까지 속도가 계속 유지됨
//                                      (프로그램이 끝나도 화면이 열려 있으면 계속 움직임 · ✕ 로 멈춤)
//                                    · [0, 0] 이면 멈춤 · 화면 프레임에 맞춰 부드럽게 움직임
//                                    · moveObj 로 옮기는 동안에는 moveObj 가 위치를 정함
//   col.setAnchor("id", true);       묶어두기 — 속도를 0 으로 하고, 속도로는 움직이지 않음
//   col.setAnchor("id", false);      풀기 — 이후 setVelocity 로 다시 움직임
//   col.setLink("id1", "id2");      dis.setLink 와 같음 — 콜라이더와 그림을 묶어 같이 움직이게 할 때
//
// ── 콜라이더 (사각형 충돌) ──────────────
//   col.setCollider([x, y], [가로, 세로], "id", 탄성계수, 중력);
//                                    · [x, y] 는 콜라이더 가운데의 화면 좌표 (오브젝트와 같은 좌표)
//                                    · id 오브젝트가 있으면 그 오브젝트에 붙음 — 붙인 뒤에는 지금의 간격대로 오브젝트를 따라감
//                                      (오브젝트와 딱 겹치게: 오브젝트 위치를 그대로 · 귀속된 파일에서는 [obj.Xpos, obj.Ypos])
//                                    · 없으면 보이지 않는 콜라이더(벽 · 바닥)를 [x, y] 에 만듦 — 멈춰 있는 동안은 부딪혀도 밀리지 않음
//                                    · 탄성계수 0 ~ 1 (0 = 튀지 않음, 1 = 그대로 튐) · 두 물체 중 큰 값 사용
//                                    · 중력 true = 아래로 빨라짐 (기본 980 px/초² · col.setGravity 로 바꿈)
//                                    · 묶어둔(setAnchor true) 오브젝트는 움직이지 않는 벽 · 바닥이 됨
//                                    · setColider 로 써도 같은 명령
//   col.setColliderVisible(true);    콜라이더 테두리 보이기 (기본: 안 보임)
//   col.setGravity(f);               중력 배율 — 1 = 980 px/초² (기본), 0.5 = 절반, 0 = 무중력, 음수 = 위쪽
//
// ── 질량 · 머티리얼 · 무게 중심 (회전 물리 · 0.9.2) ──
//   col.setMaterial("머티리얼", 마찰, 밀도, 반발계수);
//                                    머티리얼 만들기 (같은 이름이면 바꿈) · 마찰 0 이상 · 밀도 0 보다 큼 · 반발계수 0 ~ 1
//                                    · 다섯째 칸 [분할, 블렌딩, 강성, 감쇠] = 말랑함 (Use wakppuBall 이 있는 파일에서만 · wakppuBall 설명서)
//   col.obj.id.setObjMaterialAs("머티리얼");
//                                    그 콜라이더에 입힘 — 마찰 · 밀도 · 반발계수 (= setCollider 의 탄성계수) 를 옮김
//                                    · id 가 변수 · 태그면 col.setObjMaterialAs(id, "머티리얼"); · setCollider 를 다시 부르면 탄성계수가 바뀌므로 그 뒤에 입힙니다
//   col.setMass("id", 질량);          질량 (처음 = 밀도 × 가로 × 세로 ÷ 10000 — 100 × 100 · 밀도 1 = 질량 1 · 밀도는 처음 1)
//   col.push("id", [x, y]);          충격량 (질량 × 속도) — 속도가 충격량 / 질량 만큼 바뀜 (무거우면 덜 움직임)
//   col.setCenter("id", [x, y]);     무게 중심 (콜라이더 가운데 기준 · 돌리기 전 좌표) — 정하면 그 오브젝트의 회전 물리가 켜짐
//                                    · setMassCenter 도 같은 명령
//                                    · 모서리를 맞으면 돌고, 무게 중심이 받침 밖으로 나가면 넘어짐 · [0, 0] = 가운데 (고른 물체)
//   col.setSpin("id", 도);            각속도 (도/초 · 반시계 +) — 회전 물리가 켜진 것만 돎
//   obj.id.Angle                     돌아간 각도 (도 · 반시계 + · 읽기 전용)
//   · 부딪히면 질량의 역수 비율로 밀어 떼고 충격량을 줌 (운동량 보존) — 같은 크기 · 같은 밀도끼리는 예전과 같음 · 묶어둔 것 · 보이지 않는 벽은 질량 무한
//   · 마찰은 두 값의 기하 평균 √(a × b) · 머티리얼을 입히지 않은 콜라이더는 마찰 0 (예전처럼 미끄러짐)
//   · setCenter 를 부르지 않은 콜라이더는 돌지 않습니다 (예전과 같음)
//
// ── 부딪힘 알림 (읽기 전용) ─────────────
//   col.obj.id.isCollided            bit — 지난 프레임에 다른 콜라이더와 부딪혔으면 (눌려 닿아 있는 동안도) 1, 아니면 0
//   col.obj.id.collidedObj           string — 마지막으로 부딪힌 콜라이더(오브젝트) id · 부딪히는 순간 써짐 (아직 없으면 "")
//                                    · 콜라이더가 없으면 0 · "" · 귀속된 파일에서는 col.obj.isCollided = 자기 자신
//                                    · obj.id.isCollided 로 써도 같음 · setLink 로 묶인 것 · 부모 · 자식끼리는 부딪히지 않음
//                                    · 둘 다 멈춰 있는 (묶어둔) 콜라이더끼리는 부딪힘으로 치지 않음
//   col.obj.id.collidedObjId         string — 지난 프레임에 닿은 상대의 id (0.9.6) · 접점이 가운데에 가장 가까운 것 (없으면 "")
//   col.obj.id.collidedPointX · collidedPointY
//                                    float — 그 접점 (오브젝트 가운데 기준 · 위치와 같은 축 · 단위) · 없으면 0
//                                    · 여럿과 닿으면 .번호 로 — collidedObjId.1 · collidedObjId.2 · collidedPointX.2 …
//                                      (접점이 가운데에 가까운 순 · 1 부터 · 없는 번호는 "" · 0 · 번호 없이 = .1)
//                                    · 접점은 근사 (겹친 사각형의 가운데 · 회전하는 것은 잘린 모서리의 가운데) · 한 오브젝트에 8 개까지
//   예: if [col.obj.ball.isCollided && col.obj.ball.collidedObj == "floor"] { … }
//
// ── 트리거 (충돌 없는 판정 영역) ────────
//   col.setTrigger([x, y], [가로, 세로], "id", hold);
//                                    · [x, y] = 트리거 가운데의 화면 좌표 · id 오브젝트가 있으면 붙음 (그 간격대로 따라감), 없으면 보이지 않는 트리거를 만듦
//                                    · 다른 오브젝트가 경계나 안쪽에 닿으면
//                                      obj.id.IsTrigged = 1 (bit) · obj.id.TriggedId = 닿은 오브젝트 id (string)
//                                    · hold false: 닿아 있는 동안만 1, 떨어지면 0
//                                      hold true: 한 번 닿으면 obj.id.IsTrigged = 0; 으로 풀 때까지 1
//                                    · 닿음 판정은 콜라이더가 있으면 콜라이더, 없으면 오브젝트 크기 기준
//                                    · setColliderVisible(true) 면 노란 점선으로 보임
//
// ── 예 ─────────────────────────────────
//   Use jawbreaker call jaw;
//   Use DisPlayer call dis;
//   Use colliders call col;
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       dis.setObject([60, 100], "ball", [40, 40], "#4de2b4");
//       col.setVelocity("ball", [120, 60]);   // 1초에 오른쪽 120, 위로 60
//       jaw.wait(2000);
//       col.setVelocity("ball", [0, 0]);      // 멈춤
//   }
//
// · C 변환에서도 같은 물리로 움직입니다 (DisPlayer.jbl 의 C 변환 설명 참고).
```

## 부록 · Canvas

```jb
// Canvas — DisPlayer 의 하위 내장 라이브러리 · 입력 · 장면 (읽기 전용 설명서)
// DisPlayer 에 종속됩니다: 같은 파일에 Use DisPlayer 가 있어야 합니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;
//   Use Canvas call can;
//
// ── 값 (읽기 전용, 별칭에 따라 이름이 바뀜) ──
//   can.ScreenClicked            화면(디스플레이)을 누르고 있으면 1, 아니면 0  (bit)
//                                · 마우스 · 터치 · 펜 모두 · 위쪽 ✕ 막대는 제외
//                                · 아주 짧게 톡 눌러도 최소 1 프레임은 1 (프레임마다 확인하면 놓치지 않음)
//                                · 화면이 닫혀 있으면 0
//   can.MouseX · can.MouseY      마우스(터치) 위치 (float) — 오브젝트와 같은 좌표
//                                · (0, 0) = 화면 가운데 · 오른쪽 · 위쪽이 +
//                                · 마우스는 누르지 않고 움직여도 바뀜 · 터치는 누른 곳 / 끌고 있는 곳
//   can.Wheel                    마우스 휠 · 터치패드 누적값 (float) — 휠 한 칸 위 = +1 · 아래 = -1 (터치패드는 소수)
//                                · 터치패드 두 손가락 오므림 · 벌림도 여기에 (벌림 = + · 1.25 배쯤 = 1 칸) · 확대 · 축소는 지난 프레임과의 차이로
//   can.TouchCount               화면에 닿은 손가락 수 (int · 마우스는 세지 않음)
//   can.Touch1X · can.Touch1Y    첫째 손가락 위치 (float · 닿은 차례) · can.Touch2X · can.Touch2Y = 둘째 — 없으면 0
//                                · 두 손가락 사이 거리로 오므림 · 벌림 확대를 만듦 (예: examples/chip 의 lib/pinchzoom.jbl)
//   can.setUi("id");             오브젝트를 카메라에 고정 (UI) — 이후 위치는 화면 좌표 ([0, 0] = 화면 가운데 · 위쪽 +)
//                                · 카메라가 움직이거나 배율이 바뀌어도 그 자리 · 그 크기 · 세계 오브젝트보다 위에 그림 (UI 끼리는 레이어 순서)
//                                · 버튼 · isMouseTouched 도 화면 좌표로 맞음 · 콜라이더 · 트리거와는 부딪히지 않음 · 그리기 반경(setRenderLimit)과 상관없음
//                                · 자식(과 그 자식)도 같이 UI · 나중에 UI 의 자식이 된 오브젝트도 UI
//                                · "<태그>" 가능 · 예: HP 막대 · 대사 상자 · 메뉴
//   can.setasButton("id");       오브젝트를 버튼으로 만듦 ("<태그>" · "" (자기 자신) 가능)
//   can.obj.id.IsButtonClicked   그 버튼 위에서 눌렀다가 그 위에서 떼면 1  (bit)
//                                · 한 번의 클릭은 한 번만 1 (읽으면 0 으로 돌아감) — 반복문에서 프레임마다 확인
//                                · 버튼으로 만들기 전의 클릭 · 0.5초 넘게 지난 클릭은 세지 않음
//                                · 꺼져 있거나 지금 장면에 없는 버튼은 0 · 버튼이 아닌 오브젝트에 쓰면 오류
//                                · 귀속된 파일에서는 can.obj.IsButtonClicked = 자기 자신
//                                · 예: can.setasButton("start");  loop{ if [can.obj.start.IsButtonClicked]{ print("시작"); } dis.waitF(1); }
//   can.obj.id.IsButtonPushed    그 버튼을 누르고 있는 동안 1 (bit) — 손가락 · 마우스가 버튼 위에서 눌린 채 (여러 손가락 가능)
//                                · 아주 짧게 눌러도 최소 1 프레임은 1 · 예: 누르는 동안 달리기  loop{ if [can.obj.run.IsButtonPushed]{ … } dis.waitF(1); }
//   can.obj.id.IsButtonRelease   그 버튼에서 누른 것을 뗀 순간 1 (bit) — 어디서 떼든 · 한 번만 (읽으면 0) · 0.5초 넘게 지난 것은 세지 않음
//                                · IsButtonReleased 로 써도 같음 · 귀속된 파일에서는 can.obj.IsButtonPushed 처럼 id 없이 = 자기 자신
//   can.bindInput("버튼 id") to ("키");
//                                그 버튼을 누르고 있는 동안 그 키를 누른 것으로 — jaw.isKeyInput("키") 가 1
//                                · 버튼이 아니면 버튼으로 만듦 · 버튼 하나에 키 하나 (다시 쓰면 바뀜 · to ("") = 풀기)
//                                · 여러 손가락으로 여러 버튼을 동시에 누를 수 있음 (화면 조이패드)
//                                · 짧게 톡 눌러도 최소 1 프레임은 1 · 꺼져 있거나 지금 장면에 없는 버튼은 안 눌림
//                                · 예: can.bindInput("btnLeft") to ("left");  can.bindInput("btnJump") to ("space");
//   (키 입력 jaw.isKeyInput 은 jawbreaker 라이브러리로 옮겼습니다)
//                                · 화면 밖으로 나가면 마지막 위치 그대로 · 처음은 (0, 0)
//   can.obj.id.isMouseTouched    마우스(터치)가 그 오브젝트 위에 있으면 1 (bit)
//                                · 사각형 · 글자는 상자 안, 원은 원(타원) 안 · 겹친 오브젝트는 모두 1
//                                · 터치는 누르고 있는 동안만 · 화면 밖이면 0 · 투명도·레이어와 상관없음
//                                · 오브젝트를 누른 것: [can.obj.id.isMouseTouched && can.ScreenClicked]
//                                · 귀속된 파일에서는 can.obj.isMouseTouched = 자기 자신
//   can.setText([x, y], "글자", "id", 크기, 테두리, 색);   화면 2D 글자 — 2D 장면은 dis.setText · 3D 장면은 oje.setText([x, y]) 와 같음
//   can.TouchedObj               지금 마우스 (터치) 아래 오브젝트 id (string · 없으면 "") — UI 먼저 · 다음 3D 모델 (면이 아니라 모델 id) · 다음 2D 오브젝트
//                                · Canvas (버튼 · setUi · 장면 · isMouseTouched) 는 3D 장면에서도 그대로 씀
//
// ── 입력칸 (글자 입력 받기) ─────────────
//   can.setInputBox([x, y], [w, h], "id", "안내 글", #색);   화면 (UI) 에 글자 입력칸을 만듦 — 가운데 [x, y] · 크기 [w, h] · 칸 배경색
//                                · 칸을 누르면 고름 (깜박이는 커서) · 빈 곳을 누르거나 Esc = 풂 · Tab = 다음 칸 (만든 순서 · Shift+Tab 앞 칸)
//                                · ← → Home End · 누른 곳에 커서 · Shift+화살표 / 끌기 = 고르기 · Ctrl+A · C · X · V · 한글 입력기 (조합 중 글자는 밑줄)
//                                · 비어 있고 고르지 않았을 때 "안내 글" 을 흐리게 · 길면 커서 쪽으로 밀림
//                                · 고른 동안 jaw.isKeyInput 은 글자 · 화살표 · Enter · Tab · Esc 키에 0 (게임이 같이 움직이지 않게)
//                                · 글자 크기 · 색 = dis.setText([x, y], "", "id", 크기, 테두리, 색); (안 정하면 칸 높이에 맞춤 · 배경에 맞춰 검정/흰색)
//                                · 투명도 · 색 · 레이어 · 지우기 = 다른 오브젝트처럼 (setObjAlpha · setObjColor · setObjLayer · removeObj)
//   can.setInputMode("id", "text");   "text" (기본) · "number" (숫자 · - · . 만) · "password" (● 로 보임 · 복사 안 됨) · "multi" (여러 줄 · Enter = 줄바꿈 · Ctrl+Enter = 끝)
//   can.setInputMax("id", n);    글자 수 최대 (한글 한 글자 = 1 · 0 = 없음)
//   can.setInputText("id", "글"); 내용을 바꿈 ("" = 비움)
//   can.focusInput("id");        그 칸을 고름 (커서는 끝) · can.focusInput(""); = 풂
//   can.input.id.text            칸의 글자 (string · 조합 중인 글자는 빠짐)
//   can.input.id.done            Enter 를 누르면 1 (bit) — 읽으면 0 으로 돌아감 · 예: if [can.input.name.done]{ print(can.input.name.text); }
//   can.FocusedInput             지금 고른 칸 id (string · 없으면 "")
//                                · HTML · APK: 숨은 입력칸을 그 자리에 옮겨 기기 입력기 · 화면 키보드를 씀 (number = 숫자 키보드)
//
// ── 동영상 (0.10.10) ────────────────────
//   mag.importFile("intro.mp4") save as ("intro");   먼저 이름을 붙임 (Magellan)
//   can.setVideoPlayer([x, y], "id", "intro", startms, endms, volume);   그 이름의 동영상을 화면에 틂 — 가운데 [x, y] · 원래 픽셀 크기
//   can.setVideoPlayer([x, y], [w, h], "id", "intro", startms, endms, volume);   크기 [w, h] 를 정함
//                                · startms ~ endms (영상 안의 시각 · ms) 만 틂 · endms 0 = 영상 끝까지 · volume 0 ~ 255
//                                · 맨 뒤에 끝났을 때를 더할 수 있음: "hold" 마지막 장면에서 멈춤 (기본) · "off" 사라짐 · "loop" 반복
//                                  예: can.setVideoPlayer([0, 0], [1280, 720], "op", "intro", 0, 0, 255, "off");
//                                · 다른 오브젝트처럼 dis.setObjPos · setObjScale · setObjAlpha · rotateObj · 레이어를 씀 (3D 장면에서는 화면 (UI) 층)
//                                · 장면을 떠나면 멈췄다가 돌아오면 이어짐 · 게임을 일시 정지하면 같이 멈춤
//   can.videoOff("id");          끄고 지움
//   can.videoPause("id", bit);   1 = 일시 정지 · 0 = 이어서
//   can.videoSeek("id", ms);     영상 안의 그 시각으로 (startms ~ endms 안)
//   can.videoVol("id", 0 ~ 255); 볼륨
//   can.videoLoop("id", bit);    1 = 반복 · 0 = 반복 끔 (끝난 영상에 1 이면 처음부터)
//   can.video.id.time            지금 시각 ms (int) · can.video.id.length = 영상 전체 길이 ms (int)
//   can.video.id.done            끝났으면 1 (bit) · "off" 로 사라졌거나 지운 뒤에도 1
//   dis. · oje. 로도 쓸 수 있음 (0.10.11) — oje.setVideoPlayer([x, y, z], [w, h], …) = 3D 공간의 판 · oje.setVideoPlayer("면 id", "intro", …) = 면에 입히기
//                                · 파일: .mp4 · .m4v · .mov · .webm · .mkv · .avi · .wmv · .mpg · .ogv — 어디서나 되게 하려면 H.264 + AAC 로 만든 .mp4
//                                · Windows: 이 PC 가 풀 수 있는 형식 (Media Foundation) · HTML · APK: 브라우저가 풀 수 있는 형식 · 리눅스 · 맥: ffmpeg 프로그램이 깔려 있어야 함
//                                · MJPEG 으로 만든 .avi (Recorder 의 AVI) 는 모든 판에서 바로 풂
//                                · HTML: 누르기 전에는 브라우저가 소리를 막음 — 소리 없이 틀다가 처음 누를 때 소리가 켜짐
//
// ── 장면 (scene) ───────────────────────
//   can.setUpScene();            장면 기능을 켬 (장면 명령보다 먼저!) — 지금 화면이 첫 장면 (이름 없음)
//                                · 이미 있는 오브젝트는 모두 첫 장면에 속함
//                                · 장면마다 dis.setDisplay(); (또는 oje.setDisplay();) 와 setupObject(); 를 따로 불러야 합니다 — 그때 그 장면이 2D (DisPlayer) 인지 3D (obJector) 인지 정해짐 · 배경색 (setDisplayColor) 도 장면마다
//                                · 같은 장면에서 DisPlayer 와 obJector 를 섞으면 그 줄에서 Brothers Burst 오류 (3D 장면의 colliders · SeongBin · 2D 장면의 jook · YunMint 도) · 다른 장면은 상관없음
//   can.nameScene("이름");       지금 장면에 이름 붙이기
//   can.setScene("이름");        새 장면 만들기 (이동은 하지 않음)
//   can.sendtoScene("이름");     그 장면으로 이동
//                                · 그 장면에 있을 수 있는 오브젝트만 보이고 · 움직이고 · 충돌 · 트리거 · 마우스 판정
//                                · 나머지는 지워지지 않고 쉬다가 그 장면으로 돌아오면 그대로 다시 나타남
//   can.popupScene("이름");      지금 장면을 통째로 멈춰 두고 그 장면을 엶 (메뉴 · 대화창 · 일시정지 화면 등)
//                                · 멈추는 것: 지금 장면의 장면 코드 · 오브젝트 · 귀속 코드 · 움직임 · 애니메이션 · wait 남은 시간
//                                · 이 줄을 부른 코드는 팝업이 닫힐 때까지 기다렸다가 다음 줄로
//                                · 팝업 장면의 코드(BelongScene)는 열 때마다 처음부터 · 팝업 위에 또 팝업도 됨
//                                · 팝업이 열린 채 sendtoScene 하면 팝업과 멈춘 장면은 버림 · C 변환은 아직 지원하지 않음
//   can.closeScene();            팝업 장면을 닫음 → 멈춰 둔 장면이 멈춘 그 상태에서 다시 시작 (카메라도 그대로)
//   can.setPIPScene("장면", [x, y], [w, h]);   장면 칸 (PIP) — can.setScene 으로 만든 다른 장면 (3D obJector 장면도) 을 지금 2D 화면의 그 자리 · 크기 칸 안에 그림 · 칸 장면의 run · 물리 · 애니메이션은 계속 돌고 칸 안 누르기 · 끌기는 그 장면이 받음 (oje.orbitDrag 등) · 칸 배경 = 그 장면 배경색 · 다시 부르면 자리 · 크기만 바꿈 · 칸 여러 개 (장면마다 하나 · 최대 8) · 2D 장면에서만 · HTML 에서는 아직 그리지 않음
//   can.offPIPScene("장면");    장면 칸 끄기 (그 장면의 run 도 멈춤) · 레이어 = dis.setObjLayer("장면", n)
//   can.obj.setExistableScene("장면", "id");
//                                오브젝트가 있을 수 있는 장면 추가 (여러 번 쓰면 여러 장면 · "*" = 모든 장면)
//                                · 새로 만든 오브젝트는 기본으로 만든 장면에만 있음 · id 에 "<태그>" · "" (자기 자신) 가능
//   can.SceneName                지금 장면 이름 (string · 이름이 없으면 "")
//   can.BelongScene("장면");     run{ } 바로 안 — dis.BelongObj 처럼 이 파일 전체를 그 장면에 귀속
//                                그 장면에 들어오면 이 파일의 run{ } 실행 · 나가면 멈춤 (다시 오면 처음부터)
//                                · 장면에 귀속된 파일은 엔진이 실행함 (장면이 열릴 때 · 칸에 넣을 때) — setup("파일.jb") 은 필요 없음 (불러도 두 번 돌지 않음)
//   · 오브젝트에 귀속된 코드는 그 오브젝트가 지금 장면에 없거나 꺼져 있으면 쉬었다가 이어서 실행
//   · 예)  can.setUpScene(); can.nameScene("title"); can.setScene("game");
//          dis.setObject([0, 0], "hud", [100, 20], "#fff"); can.obj.setExistableScene("*", "hud");
//          if [can.ScreenClicked]{ can.sendtoScene("game"); }
//
// ── 예 ─────────────────────────────────
//   Use DisPlayer call dis;
//   Use Canvas call can;
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       dis.setObject([0, 0], "box", [80, 80], "#5c68ff");
//       loop{
//           obj.box.Position = [can.MouseX, can.MouseY];   // 마우스를 따라다님
//           if [can.ScreenClicked]{ obj.box.Color = "#ffd166"; }
//           else{ obj.box.Color = "#5c68ff"; }
//           dis.waitF(1);
//       }
//   }
```

## 부록 · Magellan

```jb
// Magellan — DisPlayer 의 하위 내장 라이브러리 · 이미지 · 텍스쳐 (읽기 전용 설명서)
// DisPlayer 에 종속됩니다: 같은 파일에 Use DisPlayer 가 있어야 합니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;
//   Use Magellan call mag;
//
// ── 이미지 넣기 ────────────────────────
//   ☰ 불러오기 · 끌어다 놓기로 .png · .jpg · .gif · .webp · .bmp 를 프로젝트에 넣음
//   (소리 .wav · .mp3 · .ogg · .m4a 도 같은 방법으로 넣고 importFile 로 이름을 붙여 soundMaster 에서 씀)
//   (글꼴 .ttf 도 importFile 로 이름을 붙여 dis.setFont("이름") 에서 씀)
//   (3D 모델 .obj · .gltf · .glb · .stl · .ply 도 importFile 로 이름을 붙여 oje.setModel 에서 씀)
//   (동영상 .mp4 · .webm · .mov · .avi … 도 importFile 로 이름을 붙여 can.setVideoPlayer 에서 씀 · 텍스쳐로는 못 씀)
//   (zip 으로 내보내면 이미지도 같이 들어감 · 파일 목록에서 누르면 미리보기)
//
// ── 명령어 ─────────────────────────────
//   mag.importFolder("경로");
//                                그 폴더(하위 폴더 포함) 안의 이미지 · 소리 · 글꼴 · 타일맵 · 3D 모델에 모두 이름을 붙임
//                                · 이름 = 확장자를 뺀 파일 이름 (assets/sounds/choose.mp3 → "choose")
//                                · 이름이 겹치면 오류 (그 파일만 importFile 로 따로) · "" = 프로젝트 전체 · 경로는 따옴표 안의 상수
//   mag.importFile("경로") save as ("id");
//                                경로에 짧은 이름(id)을 붙임 — 파일을 복사하거나 따로 저장하지 않고, 이후 id 가 곧 그 경로
//                                · 이름은 프로그램 전체(모든 파일)가 같이 씀 · 같은 id 로 다시 하면 다른 경로를 가리킴
//                                · 경로는 따옴표 안의 상수 (프로젝트 최상위 기준, ./ ../ 는 현재 파일 기준)
//                                · 기다리지 않고 바로 다음 줄 (그림은 파일이 다 읽히면 나타남)
//   mag.setObjTexture("id", "이미지 이름", [x1, y1], [x2, y2]);
//                                오브젝트에 이미지의 [x1, y1] ~ [x2, y2] 부분을 입힘 (이미지 픽셀 · 왼쪽 위가 [0, 0])
//                                · 오브젝트 색은 #ffffff 로 바뀜 — 색을 바꾸면 색 효과 (곱하기)
//                                  (dis.setObjColor("id", "#ff8080"); 붉게 · for ms 로 서서히도 됨)
//                                · 원은 사각형 이미지에서 네 모서리가 잘려나간 모양으로 입혀짐
//                                · 다각형 (dis.setObjPlg) — 꼭짓점 4개: 이미지를 그 모양으로 찌그러뜨려 입힘 (1번째 꼭짓점 = 이미지 왼쪽 위 · 2번째 = 오른쪽 위 · 3번째 = 오른쪽 아래 · 4번째 = 왼쪽 아래)
//                                  볼록하면 원근 (비스듬히 본 평면 = 3D 면처럼) · 오목하면 고르게 휨 · 꼭짓점을 매 프레임 다시 정해도 텍스쳐는 그대로
//                                  꼭짓점 3개: 꼭짓점을 감싸는 사각형에 이미지를 펴고 삼각형 모양으로 자름 (임시)
//                                · x2 < x1 이면 좌우 반전 · y2 < y1 이면 위아래 반전
//                                · 투명도 · 레이어 · 크기 · 태그("<태그>") 모두 그대로 · 이미지 이름을 "" 로 하면 텍스쳐를 벗김
//                                · 스프라이트 시트: 같은 이미지에서 칸만 바꿔 애니메이션 (아래 텍스쳐 · 애니메이션이 더 편함)
//
// ── 텍스쳐 ─────────────────────────────
//   mag.setasTexture("이미지 이름", [x1, y1], [x2, y2]) save as ("텍스쳐 id");
//                                이미지의 [x1, y1] ~ [x2, y2] 사각형을 텍스쳐로 만들고 id 를 붙임 (반전 · 범위 규칙은 setObjTexture 와 같음)
//                                · id 는 프로그램 전체가 같이 씀 · 같은 id 로 다시 하면 바뀜
//   mag.wearTexture("오브젝트 id", "텍스쳐 id");
//                                오브젝트에 텍스쳐 입히기 · "" = 벗기기 · "<태그>" 가능
//                                · 처음 입힐 때 색이 #ffffff 로 (색을 바꾸면 색 효과) · 재생 중인 애니메이션은 멈춤
//   mag.rotateTexture("오브젝트 id", 각도);
//                                텍스쳐만 지금 각도에서 그 각도(도)만큼 더 돌림 — 시계 반대 방향 + · 음수 = 시계 방향 · 바로 (서서히는 없음)
//                                · 오브젝트 · 모양 · 마우스 판정은 그대로 · 칸 밖으로 나간 모서리는 잘리고 빈 곳은 투명 · 90 의 배수면 그대로 돌아감
//                                · 사각형 · 원 · 다각형 모두 · 텍스쳐를 바꿔 입어도 각도는 남음 (반대 각도로 되돌림) · "<태그>" 가능
//                                · 각도가 바뀔 때마다 그 칸을 다시 그려 두므로 큰 그림을 매 프레임 돌리면 느릴 수 있음
//
// ── 애니메이션 ─────────────────────────
//   mag.setasAnime(["텍스쳐 id", …], ms, "애니 id");
//                                텍스쳐들을 순서대로 ms 간격으로 보여 주는 애니메이션 (리스트 변수도 됨)
//   mag.obj.id.applyAnime("애니 id");          애니메이션 재생 (1 배속 · 한 번)
//   mag.obj.id.runAnime("애니 id", 배속);       그 배속으로 재생 (2.0 = 두 배 빠르게 · 0.5 = 절반)
//                                · 한 번 재생하고 마지막 프레임에서 멈춤 · 기다리지 않고 바로 다음 줄
//                                · 재생 중에 다시 부르면 (다른 애니든 같은 애니든) 지금 것이 끝난 뒤 바뀜 — 마지막에 부른 것 하나
//                                  (걷는 동안 매 프레임 runAnime("walk", 1.0) 을 부르면 끊김 없이 이어서 반복)
//   mag.obj.id.breakAnime();                  애니메이션 정지 — 정지한 프레임의 텍스쳐 그대로 · 기다리던 다음 애니도 취소
//   mag.obj.id.animeFrame                     int — 지금 보이는 애니메이션 프레임 (1 부터) · 재생 중이 아니면 -1
//                                · 귀속된 파일에서는 mag.obj.runAnime("walk", 1.0); · mag.obj.animeFrame = 자기 자신
//                                · 글자 · 보이지 않는 오브젝트에는 쓸 수 없음
//
// ── 예 ─────────────────────────────────
//   Use jawbreaker call jaw;
//   Use DisPlayer call dis;
//   Use Magellan call mag;
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       mag.importFile("img/hero.png") save as ("hero");
//       dis.setObject([0, 0], "player", [96, 96], "#fff");
//       mag.setasTexture("hero", [0, 0], [32, 32]) save as ("w1");     // 32 × 32 칸 4개
//       mag.setasTexture("hero", [32, 0], [64, 32]) save as ("w2");
//       mag.setasTexture("hero", [64, 0], [96, 32]) save as ("w3");
//       mag.setasTexture("hero", [96, 0], [128, 32]) save as ("w4");
//       mag.wearTexture("player", "w1");
//       mag.setasAnime(["w1", "w2", "w3", "w4"], 120, "walk");
//       loop{   // 누르는 동안 걷기 반복 · 떼면 멈춤
//           if [jaw.isKeyInput("right")]{ mag.obj.player.runAnime("walk", 1.5); }
//           else{ mag.obj.player.breakAnime(); }
//           dis.waitF(1);
//       }
//   }
//
// · C 변환: 이름이 가리키는 경로의 이미지 파일을 SDL2_image 로 처음 쓸 때 읽습니다 (프로젝트 폴더에서 실행).
```

## 부록 · soundMaster

```jb
// soundMaster — Magellan 의 하위 내장 라이브러리 · 소리 (읽기 전용 설명서)
// Magellan(DisPlayer 하위)에 종속됩니다: 같은 파일에 Use DisPlayer 와 Use Magellan 이 있어야 합니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;
//   Use Magellan call mag;
//   Use soundMaster call sou;
//
// ── 소리 넣기 ──────────────────────────
//   ☰ 불러오기 · 끌어다 놓기로 .wav · .mp3 · .ogg · .m4a 를 프로젝트에 넣음 (파일 목록에서 누르면 들어 봄)
//   mag.importFile("sfx/jump.wav") save as ("jump");   이미지처럼 경로에 이름을 붙여 씀
//
// ── 스피커 ─────────────────────────────
//   sou.setSpeaker("이름");         스피커 만들기 — 소리는 모두 스피커가 냄 (같은 이름으로 다시 하면 그대로)
//                                   · 스피커 = 보이지 않는 오브젝트 (id "spk.이름") — 카메라처럼 spk.이름.Position 으로 읽고 바꿈
//                                   · 기본은 모든 장면에서 들림 — 한 장면에만: sou.spk.이름.belongtoScene("장면");
//                                   · dis.disableObj("spk.이름") = 바로 무음 (페이드 없음) · 이제 오브젝트 이름은 "spk." 으로 시작할 수 없음
//   sou.setVol("스피커", 0 ~ 255);  볼륨 (기본 255) · 페이드가 있으면 그 시간 동안 천천히 바뀜
//   sou.setFadein("스피커", ms);    소리가 켜질 때 ms 동안 점점 커짐 (0 = 바로)
//   sou.setFadeout("스피커", ms);   소리가 꺼질 때 ms 동안 점점 작아짐 — break · 재생 시간 끝 · 반복 끝 모두
//   sou.spk.스피커.belongto("오브젝트");
//                                   스피커를 오브젝트에 귀속 — 그 오브젝트로 가서 자식이 됨 (따라감) · 공간 음향 ("" = 풀기)
//   sou.spk.스피커.belongtoScene("장면");
//                                   스피커를 장면에 귀속 — 그 장면에 있는 동안만 들리고 다른 장면에서는 무음 ("*" = 모든 장면 · can.setUpScene 필요)
//                                   · 화면(카메라) 가운데에서 멀수록 작게 · 왼쪽 · 오른쪽으로 나뉘어 들림
//                                   · 오브젝트가 없거나 꺼지거나 지금 장면에 없으면 바로 무음 (페이드 없음) · 다시 생기면 들림
//
// ── 재생 ───────────────────────────────
//   sou.playSfx("스피커", "소리", ms);
//                                   소리를 한 번 재생 — ms 밀리초까지만 (소리가 더 짧으면 끝까지 · 0 = 끝까지)
//                                   · 기다리지 않고 바로 다음 줄 · 한 스피커에서 여러 소리가 겹쳐 날 수 있음
//   sou.repeatingPlay("스피커", "소리", 횟수);
//                                   반복 재생 — 횟수 0 = 무한 반복 (break 로 끔)
//   sou.repeatPart("스피커", "소리", 시작, 끝);
//                                   시작 ~ 끝 (밀리초) 구간만 무한 반복 — 처음엔 시작 지점부터 · break 로 끔
//                                   · 끝이 음수면 소리 끝까지 (예: 인트로 뒤 본편만 반복: sou.repeatPart("bgm", "song", 8000, -1);)
//                                   · 페이드 인 · 볼륨 · 공간 음향은 다른 재생과 같음 · sou.repatPart 로 써도 같은 명령
//   sou.introPart("스피커", "소리", 시작, 끝);
//                                   소리를 처음부터 재생하고, 끝 지점에 닿으면 시작 ~ 끝 구간만 무한 반복 (인트로가 있는 배경 음악)
//                                   · 끝이 음수면 소리 끝까지 · C 변환에서는 repeatPart 처럼 시작 지점부터 재생됨
//   sou.break("스피커");            그 스피커의 소리를 모두 끔 (페이드 아웃을 따름)
//   sou.break("스피커", true);      페이드 아웃을 무시하고 바로 끔 (false = 페이드 아웃을 따름)
//
// ── 예 ─────────────────────────────────
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       dis.setObject([300, 0], "bird", [30, 30], "#ffd166");
//       mag.importFile("sfx/chirp.ogg") save as ("chirp");
//       sou.setSpeaker("birdSpk");
//       sou.setFadein("birdSpk", 300);
//       sou.setFadeout("birdSpk", 500);
//       sou.spk.birdSpk.belongto("bird");          // 오른쪽에서 들림
//       sou.repeatingPlay("birdSpk", "chirp", 0);
//       jaw.wait(3000);
//       sou.break("birdSpk");                       // 0.5초 동안 작아지며 꺼짐
//   }
//
// · 브라우저가 소리를 막으면 화면을 한 번 누른 뒤 다시 실행하세요.
// · 프로그램을 멈추거나(■) 다시 실행하면 소리도 모두 멈춤.
// · C 변환: SDL2_mixer 로 같은 경로의 소리 파일을 재생합니다 (빌드에 -lSDL2_mixer).
//   볼륨 바꾸기는 C 에서는 페이드 없이 바로 바뀝니다.
```

## 부록 · SeongBin

```jb
// SeongBin — Canvas 의 하위 내장 라이브러리 · 카메라 (읽기 전용 설명서)
// Canvas(DisPlayer 하위)에 종속됩니다: 같은 파일에 Use DisPlayer 와 Use Canvas 가 있어야 합니다.
// obJector (3D) 와는 쓸 수 없습니다 — 3D 카메라는 YunMint.
// (0.10.2) 3D 장면 위의 2D 층 (dis. 오브젝트) 에서는 씀 — 2D 층만 움직임 (3D 카메라는 YunMint).
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;
//   Use Canvas call can;
//   Use SeongBin call seo;
//
// ── 명령어 ─────────────────────────────
//   seo.setUpCam();                 카메라 기능 켜기 — 기본 카메라 cam.default 가 생김
//                                   · cam.default: 장면에 들어갈 때마다 새로 (가운데 [0, 0] · 배율 1 · 따라가기 없음) · 모든 장면에 있음
//   seo.setCam("이름");             카메라 만들기 — 보이지 않는 오브젝트 (id 는 "cam.이름")
//                                   · 만든 장면에 있음 (can.obj.setExistableScene 으로 다른 장면에도) · 비활성화할 수 없음
//                                   · 장면의 메인 카메라는 기본으로 cam.default — 메인 카메라의 위치가 화면 가운데
//                                   · 이제 오브젝트 이름은 "cam." 으로 시작할 수 없음 (스피커의 "spk." 도)
//   seo.setMainCamas("이름");       지금 장면의 메인 카메라를 바꿈 (여러 카메라 · "default" = cam.default)
//   seo.cam.이름.setZoom(배율);     배율 (1 = 그대로 · 2 = 두 배로 크게 보임 · 0 보다 커야 함)
//   seo.cam.이름.moveCamto([x, y]) for ms;
//                                   ms 동안 카메라를 [x, y] 로 옮김 (끝날 때까지 기다림 · for 가 없으면 바로) · 따라가기는 풀림
//   seo.cam.이름.follow("id");      오브젝트를 따라감 — 매 프레임 그 오브젝트가 화면 가운데 (카메라는 따라갈 수 없음)
//   seo.cam.이름.followOut();       따라가기 그만
//
// ── 카메라 = 오브젝트 ──────────────────
//   cam.이름.Position · cam.이름.Xpos · cam.이름.Ypos …   obj.id 와 같이 읽고 바꿈 (cam.main.Xpos = 100;)
//   dis.setObjPos("cam.main", [0, 0]);  · dis.setLink("cam.main", "hud");   명령의 id 에도 "cam.이름"
//   · 카메라에 묶거나(setLink) 자식으로 붙인 오브젝트는 카메라와 같이 움직임 → 화면에 붙어 있는 HUD
//   · 카메라가 있으면 can.MouseX · can.MouseY · isMouseTouched · 버튼 · bindInput 은 세계 좌표 (카메라 기준)
//
// ── 예 ─────────────────────────────────
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       seo.setUpCam();
//       seo.setCam("main");
//       dis.setObject([0, 0], "player", [40, 40], "#4de2b4");
//       seo.cam.main.follow("player");
//       seo.cam.main.setZoom(1.5);
//       loop{ if [jaw.isKeyInput("right")]{ obj.player.Xpos = obj.player.Xpos + 4; } dis.waitF(1); }
//   }
//
// · C 변환: 같은 카메라 위치 · 배율로 그림 (글자도 배율만큼).
```

## 부록 · YunMint

```jb
// YunMint — obJector 의 3D 카메라 (읽기 전용 설명서 · 0.9.2)
// obJector 에서 SeongBin 대신 씁니다 (SeongBin 은 2D 장면 전용 — 3D 장면에서 부르면 Brothers Burst 오류). 같은 파일에 Use obJector 가 있어야 합니다.
// 명령 이름은 SeongBin 과 같고, 3D 용이 더 있습니다. 좌표는 obJector 와 같이 Y 가 위.
//
// ── 사용 ───────────────────────────────
//   Use obJector call oje;
//   Use YunMint call yun;
//
// ── 명령어 ─────────────────────────────
//   yun.setUpCam();                     카메라 기능 켜기 — 지금 카메라 (oje.setCamera · orbitCamera 로 놓은 것) 가 기본 카메라 default 가 됨
//   yun.setCam("이름");                 카메라 만들기 — 지금 메인 카메라와 같은 자리 · 방향 · 시야각 (배율 1)
//   yun.setMainCamas("이름");           화면에 보이는 메인 카메라를 바꿈 ("default" = 처음 카메라)
//                                       · oje.setCamera · orbitCamera · orbitDrag 는 늘 메인 카메라를 움직임 · 빛 · 주변광 · 끌기 켜기는 카메라를 바꿔도 그대로
//                                       · oje.CamYaw · CamX … 카메라 값도 화면에 보이는 메인 카메라 기준
//   yun.cam.이름.setZoom(배율);         배율 (1 = 그대로 · 2 = 두 배 가까이 · 0 보다 커야 함)
//   yun.cam.이름.moveCamto([x, y, z]) for ms;
//                                       ms 동안 카메라 (눈) 를 [x, y, z] 로 옮김 — 보는 방향은 그대로 · 기다리지 않음 · for 가 없으면 바로 · 따라가기는 풀림
//   yun.cam.이름.rotateCam([x, y, z]) for ms;
//                                       제자리에서 더 돌림 (도 · 1인칭) — x + = 위를 봄 · y + = 왼쪽으로 돎 · z + = 왼쪽으로 기울임 (위아래는 ±89.9 까지)
//                                       · 도는 중에 또 부르면 그 목표에서 더
//   yun.cam.이름.lookAt("모델 id");     그 모델 (또는 [x, y, z]) 을 봄 — 눈은 그대로 · 따라가기는 풀림
//   yun.cam.이름.follow("모델 id");     그 모델을 따라감 — 매 프레임 그 모델을 가운데에 두고 같은 거리 · 같은 방향 (면 id 면 그 모델 · UI 는 안 됨)
//   yun.cam.이름.followOut();           따라가기 · followObj 그만
//   yun.cam.이름.followObj("id");       그 오브젝트의 피벗 (jook.setCenter) 이나 KefRame 포인트를 계속 봄 — 눈은 그대로 · 코드 · 물리 · 애니메이션으로 움직여도 따라 봄
//   yun.followObj("id");                같은 뜻 · 메인 카메라 (yun.followOut(); 으로 풀기 · lookAt · follow · rotateCam · orbit 로 다른 것을 봐도 풀림)
//   yun.cam.이름.setFov(도);            시야각 (5 ~ 170 · 처음 50)
//   yun.cam.이름.orbit(좌우, 위아래, 거리);
//                                       보는 곳을 가운데로 둘레를 돎 (oje.orbitCamera 와 같은 뜻 · 그 카메라에)
//
// ── 예 ─────────────────────────────────
//   run{
//       oje.setDisplay();
//       oje.setupObject();
//       oje.setCube([0, 0, 0], [2, 2, 2], "box", "#e08040");
//       yun.setUpCam();
//       yun.setCam("side");
//       yun.cam.side.orbit(90, 20, 8);
//       yun.cam.side.follow("box");
//       yun.setMainCamas("side");
//       loop{
//           if [jaw.isKeyInput("left")]{ yun.cam.side.rotateCam([0, 2, 0]); }
//           if [jaw.isKeyInput("up")]{ oje.moveModel("box", [0, 0, -6], 2000); }
//           oje.waitF(1);
//       }
//   }
//
// · 카메라는 오브젝트가 아닙니다 (SeongBin 과 다름 · cam.이름.Xpos 같은 값은 없음).
// · C 변환: obJector 와 같이 쓸 수 없음.
```

## 부록 · jook

```jb
// jook — obJector 의 3D 충돌 (읽기 전용 설명서 · 0.9.2)
// colliders 의 3D 판입니다 (colliders 는 DisPlayer 전용). 같은 파일에 Use obJector 가 있어야 합니다.
// 뉴턴 역학: 질량 · 속도 · 충격량 · 탄성 충돌 · 중력. 좌표는 obJector 와 같이 Y 가 위 · 단위는 3D 단위 (속도 = 단위/초).
//
// ── 사용 ───────────────────────────────
//   Use obJector call oje;
//   Use jook call jook;
//
// ── 몸 (충돌 모양) ─────────────────────
//   jook.setBox([x, y, z], [가로, 높이, 깊이], "id", 탄성계수, 중력);
//                                    상자 (축에 맞춤 · jook.enableColRot(true) 면 모델의 돌림을 따름) · [x, y, z] = 상자 가운데
//                                    · id 가 3D 모델 (면 id 면 그 모델) 이면 거기에 붙음 — 지금 간격대로 모델과 같이 움직임
//                                    · 없으면 보이지 않는 상자 (벽 · 바닥) 를 만듦 — 움직이지 않음 (질량 무한)
//                                    · 탄성계수 0 ~ 1 (0 = 튀지 않음 · 1 = 그대로 튐) · 두 몸 중 큰 값 · 중력 true = 아래 (-Y) 로 빨라짐
//   jook.setBall([x, y, z], 반지름, "id", 탄성계수, 중력);
//                                    공 — 나머지는 setBox 와 같음
//   jook.setTrigger([x, y, z], [가로, 높이, 깊이], "id", hold);
//                                    부딪히지 않는 판정 상자 — 다른 몸이 겹치면 obj.id.IsTrigged = 1 · obj.id.TriggedId = 그 id
//                                    · hold false = 겹친 동안만 1 · true = obj.id.IsTrigged = 0; 으로 풀 때까지 1
//   jook.setPolygon("id", "hull" | "mesh");   (0.10.1) 3D 모델 모양 그대로의 움직이지 않는 몸 — "hull" = 볼록 껍질 (빠름)
//   jook.setFloat("id", 0.5);     바다 · 호수에 뜸 · 물에 대한 무게 비 (0.5 = 반쯤 잠김 · 1 넘으면 가라앉음 · 0 = 끔) · 물결 따라 기울고 물이 늦춤
//                                    · "mesh" = 삼각형 그대로 (오목한 곳 · 굴 · 다리 아래도 · 느림) · 모델을 옮기거나 돌리면 따라감
//   jook.setPolyTrigger("id", "hull" | "mesh", hold);
//                                    같은 모양의 판정 몸 — 부딪히지 않고 obj.id.IsTrigged · TriggedId 만 (setTrigger 와 같음)
//
// ── 움직임 ─────────────────────────────
//   jook.setVelocity("id", [x, y, z]); 속도 · jook.setVelocityX / Y / Z("id", 값) 은 한 축만
//   jook.push("id", [x, y, z]);       충격량 (질량 × 속도) — 속도가 충격량 / 질량 만큼 바뀜 (무거우면 덜 움직임)
//   jook.setMass("id", 질량);         질량 (처음 = 부피 · 상자 가로 × 높이 × 깊이 · 공 4/3 π r³)
//   jook.setFriction("id", 마찰계수);  마찰 (처음 0.5 · 0 = 얼음처럼 미끄러움) · 두 몸의 값은 기하 평균 √(a × b)
//   jook.setAnchor("id", true);       묶어두기 — 움직이지 않고 질량 무한 (벽처럼) · false = 풀기
//   jook.setAnchorObj("id", true);    코드로만 움직이는 몸 — 물리가 옮기지 않고 (중력 · 부딪힘 X) setModelPos · moveEase 로 옮긴 빠르기로
//                                    다른 몸을 밀고 실어 나름 (발판 · 문 · 승강기) · false = 풀기 (그 빠르기로 이어서 움직임)
//   jook.setGravity(배율);            중력 배율 — 1 = 9.8 단위/초² (처음) · 0 = 무중력 · 음수 = 위로
//   jook.setOccludedStatic(true);     카메라에서 벽 (움직이지 않는 상자) · 지형에 가린 움직이는 몸은 정적 콜라이더와만 부딪힘 — 가린 몸끼리 · 가린 몸과 보이는 몸 사이는 계산하지 않아 빠름 (처음 true · 끄려면 false · 가운데와 윗면이 둘 다 막히면 가림 · 공 · 폴리곤은 가리개가 아님)
//   jook.setBoxVisible(true);         몸 테두리 보이기 (초록 · 트리거는 노랑)
//
// ── 머티리얼 · 무게 중심 (회전 물리) ──
//   jook.enableColRot(true);         회전 물리 켜기 (모든 몸 · 처음 false = 돌지 않음) · 값 jook.isColRotEnabled (bit)
//                                    · 켜면 상자가 모델의 돌림을 따르고, 맞으면 돌고, 무게 중심이 받침 밖이면 넘어짐
//   jook.setMaterial("머티리얼", 마찰, 밀도, 반발계수);   colliders 와 같은 표 (같은 이름이면 바꿈)
//                                    · 다섯째 칸 [분할, 블렌딩, 강성, 감쇠] = 말랑함 (Use wakppuBall 이 있는 파일에서만 · wakppuBall 설명서)
//   jook.obj.id.setObjMaterialAs("머티리얼");
//                                    마찰 · 밀도 · 반발계수 (= 탄성계수) 를 옮김 · 질량 = 밀도 × 부피 · id 가 변수면 jook.setObjMaterialAs(id, "머티리얼");
//   jook.setCenter("id", [x, y, z]); 무게 중심 (몸 가운데 기준 · 모델을 돌리기 전 좌표 · 처음 [0, 0, 0] = 가운데)
//                                    · setMassCenter 도 같은 명령
//   jook.setSpin("id", [x, y, z]);   각속도 (도/초 · 세계 축) · [0, 0, 0] = 멈춤
//   jook.obj.id.angle.X · Y · Z      회전 각도 (도 · 처음 0 · 읽기 · 넣기 — jook.obj.c1.angle.Y = 45; · Z → X → Y 차례 · 귀속된 파일에서는 jook.obj.angle.X)
//   · 회전하는 몸끼리: 상자 = 면을 잘라 접점을 찾음 (모서리끼리만 닿을 때는 근사) · 공 = 가장 가까운 점 · 한 단계의 접점을 모아 여러 번 풀어 쌓인 상자도 섬
//
// ── 묶음 (0.9.6b · 시범적 기능) ───────
//   jook.groupizeObj("id1", "id2", …) as ("묶음");
//                                    몸 여럿을 한 몸 (복합 강체) 으로 묶음 · 묶음 id 는 새 이름 · 2 ~ 64 개
//                                    · 질량 = 부분의 합 · 무게 중심 = 질량 가중 평균 · 관성 = 부분 관성 + 평행축 정리
//                                    · 콜라이더 = 부분 모양 그대로 (같은 묶음의 부분끼리는 부딪히지 않음) · 묶기 전의 운동량 · 각운동량을 이어받음
//                                    · 부분 하나라도 묶어두기 (setAnchor) 면 묶음 전체가 고정 · 묶음을 다시 묶을 수 있음 (하위 묶음)
//                                    · 이미 묶인 몸 · 트리거 · setAnchorObj 몸 · 말랑한 몸 (wakppuBall) 은 묶을 수 없음
//                                    · obj.묶음.Xpos · Ypos · Zpos = 무게 중심 · Xvel … = 묶음 속도 · jook.obj.묶음.angle.X … = 묶음의 돌림 (넣으면 부분이 따라감)
//                                    · 묶음 (또는 그 부분 id) 에 쓰는 명령: setVelocity · setVelocityX/Y/Z · setSpin · push · setAnchor · setFriction (부분 모두)
//                                    · 부분의 Xvel … = 그 자리의 속도 · isCollided · collidedObj 는 부분마다 (묶음 id 로 읽으면 부분 아무것이나 닿았을 때)
//   jook.separateObj("묶음");         묶음 풀기 — 한 겹만 (하위 묶음은 남음) · 부분은 그 자리의 속도 (v + ω × r) 로 이어서 움직임
//   jook.obj.id.isTouched             bit — 마우스가 그 몸 위에 올라가 있음 (폰은 손가락이 닿아 있는 동안) · 가장 앞의 면 기준
//                                    · 묶음 id 면 그 부분 아무것이나 · 귀속된 파일에서는 jook.obj.isTouched
//   · 시범적 기능: 설정 「중요 설정」 의 「시범적 기능」 을 켜고 저장 및 재시작해야 씀
//
// ── 값 ─────────────────────────────────
//   obj.id.Xvel · obj.id.Yvel · obj.id.Zvel   속도 (읽기 · 넣기)
//   obj.id.isCollided                 bit — 지난 프레임에 다른 몸과 닿았으면 1
//   obj.id.collidedObj                마지막으로 닿은 몸의 id
//   obj.id.collidedObjId              지난 프레임에 닿은 몸의 id (0.9.6) · 접점이 가운데에 가장 가까운 것 (없으면 "") · jook.obj.id.collidedObjId 도 같음
//   obj.id.collidedPointX · Y · Z     그 접점 (모델 가운데 기준 · 위치와 같은 축 · 없으면 0)
//                                    · 여럿과 닿으면 .번호 — collidedObjId.2 · collidedPointY.2 … (접점이 가운데에 가까운 순 · 1 부터 · 번호 없이 = .1)
//                                    · 접점: 공은 겉 · 회전하는 상자는 잘린 면의 접점들의 평균 · 그 밖은 겹친 상자의 가운데 (근사)
//   obj.id.IsTrigged · obj.id.TriggedId     트리거
//
// ── 부딪힘 ─────────────────────────────
//   · 겹치면 질량의 역수 비율로 밀어 떼어 놓고, 다가오던 속도에 충격량 (1 + 탄성계수) 을 줌 — 운동량은 그대로
//   · 같은 질량 · 탄성 1 이면 속도를 주고받음 · 아주 느리게 닿으면 (놓여 있음) 튀지 않음
//   · 마찰 (쿨롱): 닿은 면을 따라 미끄러지는 속도를 줄임 (마찰계수 × 누르는 힘까지) · jook.enableColRot(true) 면 돎 · 화면 프레임마다 1/240 초 단위로 나눠 계산 (빠른 몸이 얇은 벽을 뚫지 않게)
//
// ── 아케이드 물리 (0.9.6) ──────────────
//   jook.setArcadePhysics();          이 줄 뒤로 (프로그램 전체 · 되돌리기 없음) 몸 · 콜라이더에 힘을 주는 다음 계산을 하지 않음
//                                    · 유체 (Fluwery 부력 · 끌림 · 액체가 몸을 미는 것 — 액체 자체는 그대로 움직임) · 부피 (wakppuBall 소성 부피 지킴)
//                                    · 바람 (SteamFunk 구역 바람 · 기체가 미는 힘) · 파열 (wakppuBall 연결부 끊어짐)
//                                    · 그것만을 위한 명령 (sf.setWind · sf.setPush · wak.setVunerable · wak.setDebrisLife · wak.setDebrisCollide) 은
//                                      "⚠ … 은(는) 지금 비활성화되어 있습니다 (jook.setArcadePhysics) — 건너뜁니다" 알림 한 줄 (이름마다 한 번) 과 함께 건너뜀
//
// ── 예 ─────────────────────────────────
//   run{
//       oje.setDisplay();
//       oje.setupObject();
//       jook.setBox([0, -0.5, 0], [30, 1, 30], "ground", 0, false);
//       oje.setSphere([0, 5, 0], [1, 1, 1], "ball", "#b69cff");
//       jook.setBall([0, 5, 0], 0.5, "ball", 0.6, true);
//       loop{
//           if [jaw.isKeyInput("space") && obj.ball.isCollided]{ jook.push("ball", [0, 3, 0]); }
//           oje.waitF(1);
//       }
//   }
```

## 부록 · wakppuBall

```jb
// wakppuBall — 말랑함 (읽기 전용 설명서 · 0.9.3c)
// DisPlayer · obJector 의 하위 라이브러리입니다. 같은 파일에 Use DisPlayer (2D · colliders 몸) 또는 Use obJector (3D · jook 몸) 가 있어야 합니다.
// 말랑함은 머티리얼에 넣습니다 — 이 라이브러리를 Use 한 파일에서만 setMaterial 이 다섯째 칸을 받습니다 (없으면 검사 오류).
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;   (또는 Use obJector call oje;)
//   Use colliders call col;   (3D 는 Use jook call jook;)
//   Use wakppuBall call wak;
//
// ── 머티리얼 다섯째 칸 ─────────────────
//   col.setMaterial("젤리", 마찰, 밀도, 반발계수, [분할, 블렌딩, 강성, 감쇠]);   (3D 는 jook.setMaterial)
//   col.obj.id.setObjMaterialAs("젤리");      그 오브젝트가 말랑해짐 (3D 는 jook.obj.id.setObjMaterialAs · 면 id 면 그 모델)
//     분할   1 ~ 8 의 정수 — 블렌더 격자 (lattice) 처럼 오브젝트를 분할 × 분할 (3D 는 × 분할) 칸의 파츠로 나눔 · 1 = 말랑함 없음
//     블렌딩 0 ~ 1 — 0 = 각 점이 가장 가까운 파츠만 따라감 (각진 덩어리) · 1 = 이웃 파츠를 부드럽게 섞음
//     강성   0 ~ 1 — 파츠끼리 · 파츠와 원래 모양을 잇는 용수철의 세기 (0 = 느리게 크게 출렁 · 1 = 빠르고 작게)
//     감쇠   0 ~ 1 — 출렁임이 멎는 빠르기 (1 = 출렁이지 않고 바로 돌아옴)
//   · 부딪히면 다가오던 빠르기만큼 닿은 방향으로 눌리고 옆으로 퍼졌다가 (부피를 지키듯이) 용수철처럼 출렁이며 원래 모양으로 돌아옵니다 · 닿은 자리 둘레가 더 움푹
//   · 그리기에만 — 충돌 모양은 단단한 상자 · 공 그대로입니다 · 놓여 있는 느린 닿음은 찌그러지지 않습니다 (3단계 setSoftBody 는 충돌 모양도 바뀜)
//   · 2D: 사각형 · 원 · 다각형 (텍스쳐 포함 · 텍스쳐는 오브젝트 상자에 폄) · 글자는 말랑하지 않음 · 3D: 모든 모델 (상자처럼 꼭짓점이 적은 것은 잘게 나눠 그림)
//
// ── 명령어 ─────────────────────────────
//   wak.poke("id", [x, y], 힘);              그 자리를 꾹 누름 (오브젝트 가운데 쪽으로 · 힘 = 단위/초 · 3D 는 [x, y, z]) · 말랑하지 않은 오브젝트면 오류
//
// ── 3단계: 진짜 소프트바디 · 고무막 (3D · obJector + jook) ──
//   wak.setSoftBody("id", bit);             말랑한 jook 몸 (setBox · setBall + 다섯째 칸 머티리얼) 을 진짜 소프트바디로 · 0 = 다시 단단한 몸
//     · 소프트바디는 강체가 변형되는 것 — 다섯째 칸에 이어 [분할, 블렌딩, 강성, 감쇠, 변형 경향성, 탄성, 변형 마찰] 로 조절 (뒤 셋은 생략 가능 · 빼면 예전과 똑같음 · 넣으면 강성 대신 1 − 변형 경향성)
//       변형 경향성 0 ~ 1 — 얼마나 잘 변형되는지 (0 = 그냥 강체 · 찌그러지지 않음 · setSoftBody 를 켜도 강체 그대로 · 1 = 아주 물렁)
//       탄성      0 ~ 1 — 원래 모양을 기억하는 정도 (1 = 늘 돌아옴 (기본) · 0 = 찌그러진 채 남음 · 사이 = 누르고 있는 동안 천천히 굳음)
//       변형 마찰  0 ~ 1 — 이만큼의 변형까지는 탄성이 0 이어도 돌아옴 (탄성 0 + 변형 마찰 = 점토 · 탄성 0 + 마찰 0 = 제 무게에 무너져 퍼짐)
//     · 탄성 < 1 인 몸은 현실처럼: 많이 변형될수록 더 단단해짐 (가공 경화) · 부피를 지킴 — 눌린 만큼 옆 · 위로 밀려나 무거운 것이 떨어진 자리 둘레가 솟음 (도넛 꼴) · 압축 한계를 따로 안 주면 0.5
//     · 마디마다 입자 — 원래 모양을 찾아가며 (강성 = 2단계와 같은 진동수) 입자 하나하나가 바닥 · 다른 몸 · 고무막 · 다른 소프트바디에 부딪힘 → 충돌 모양도 실제로 찌그러짐
//     · 자리 · 돌림 · 속도 (obj.id.Xpos · Xvel · jook.obj.id.angle.X …) 는 입자를 따라감 · setModelPos · setVelocity · push 도 됨 · isCollided · collidedObj 도 됨
//     · 분할이 클수록 입자가 많아 느려짐 (분할 3 = 64 개 · 4 = 125 개 추천)
//   wak.setSquashable("id", bit);          1 = 세게 눌려 움푹 들어가면 그대로 남음 (옛날 피구공처럼) · 0 = 다시 펴짐 (처음 0)
//   값 wak.obj.id.softBody · wak.obj.id.squashable (bit · 읽기 · 쓰기 — wak.obj.id.squashable = true; 는 setSquashable 과 같음 · 귀속된 파일은 wak.obj.squashable)
//
// ── 가변체 (리깅 · 2D · 3D) ──
//   wak.setDeformable("id", bit);          말랑한 머티리얼을 입힌 오브젝트를 가변체로 — 부딪힘 · 움직임은 단단한 몸 그대로 (jook · colliders) 이고, 폴리곤 (꼭짓점) 이 리그를 따라 움직임
//     · 리그 = 자동 격자 뼈대 (머티리얼 분할만큼의 마디) + wak.addBone 으로 넣은 뼈
//     · 맞으면 닿은 자리의 리그가 미는 방향으로 움푹 들어가고, 그 부피만큼 둘레가 옆 · 바깥으로 밀려 솟음 (점토 · 찰흙)
//     · 변형 경향성 = 얼마나 깊이 · 탄성 1 = 출렁이며 돌아옴 · 0 = 눌린 채 남음 · 변형 마찰 = 그 아래의 약한 닿음은 돌아옴
//     · setSoftBody 와 함께 쓰지 않음 (하나를 켜면 다른 하나는 꺼짐) · 0 = 다시 원래 모양
//   wak.addBone("id", [x, y, z], 반지름);   가운데에서 (돌리기 전) 그 자리에 뼈 하나 (오브젝트마다 32 개 · 차례대로 1, 2, …) — 반지름 안의 꼭짓점이 뼈를 따라감 (가까울수록 많이)
//   wak.moveBone("id", 번호, [dx, dy, dz]);  그 뼈를 원래 자리에서 이만큼 옮김 (단위 · 용수철로 따라감 · 애니메이션 · 표정 등)
//   wak.clearBones("id");                  넣은 뼈를 모두 지움 (격자 뼈대는 그대로)
//   값 wak.obj.id.deformable (bit · 읽기 · 쓰기)   · 2D 는 [x, y] 로 씀
//   wak.setMembrane([x, y, z], [w, d], "id", 강성, 색);   네 변이 고정된 고무막 (누운 판 · 가운데 [x, y, z] · 크기 w × d · 강성 0 ~ 1 = 아주 늘어남 ~ 팽팽함)
//     · 단단한 공 · 상자 · 소프트바디가 떨어지면 눌려 내려갔다가 튕겨 냄 · 같은 id 로 다시 부르면 평평하게 되돌림 · oje.removeObj 로 지움 · 면 id_1 = 윗면 · id_2 = 아랫면
//   wak.poke("id", [x, y, z], 힘);          소프트바디 · 고무막도 누름 (고무막은 그 자리 둘레를 아래로)
//   · 3단계는 jook 가 1/480 초씩 걷습니다 (고무막 · 소프트바디가 있을 때만) · 2D (colliders) 는 아직 2단계 (그리기만) 입니다
//
// ── 장력 · 파열 (wak.setAdvMate · 3D 고무막 · 소프트바디) ──
//   wak.setAdvMate("머티리얼", 파열, [장력 한계, 촘촘함, 연결부 수]);   머티리얼 (jook.setMaterial 로 먼저 만듦) 에 붙임 → jook.setObjMaterialAs("고무막 또는 몸", "머티리얼") 로 입힐 때 적용
//     · 파열 (bit) = 1 이면 연결부가 장력 한계 (원래 길이의 배 · 1 보다 큼 · 예 1.1) 를 넘게 늘어나는 순간 끊어짐 → 고무막은 그 자리가 찢어져 구멍 · 조각이 생김 · 0 = 끊어지지 않음
//     · 촘촘함 = 단위 길이당 격자 점 수 (0 = 기본 · 고무막 2 ~ 64 칸 · 말랑한 몸은 분할 대신 2 ~ 8) — 촘촘할수록 찢어진 자리가 매끈하지만 느려짐
//     · 연결부 수 = 한 점이 이웃과 잇는 연결부 수 (0 = 기본) — 고무막 4 (가로 · 세로) · 6 (+ 대각선 하나) · 8 (+ 대각선 둘 · 기본) · 말랑한 몸 6 (축) · 18 (+ 면 대각선 · 기본) · 26 (+ 몸 대각선)
//     · setAdvMate 는 입히기 전에 부름 (이미 입힌 것은 다시 setObjMaterialAs 하면 바뀜 · 고무막은 다시 평평해짐)
//     · 넷째 칸 압축 한계 (선택 · 0 ~ 1 미만): [장력 한계, 촘촘함, 연결부 수, 압축 한계] — 말랑한 몸의 연결부가 원래 길이의 이 배보다 짧아지지 않음 (밀도가 있어 끝까지 눌리지 않음 · 한계에 닿은 마디는 조각 전체가 단단히 받쳐 무거운 것도 밀어냄) · 생략하면 머티리얼 밀도로 (0.8 × 밀도 ÷ (밀도 + 1) · 밀도 1 = 0.4)
//     · 말랑한 몸 (setSoftBody) 도 파열이 1 이면 연결부가 끊어진 만큼 조각으로 갈라짐 — 조각마다 제 모양을 지키며 따로 움직이고 · 그림도 조각대로 떨어짐 (벌어진 틈의 깨진 안쪽 면도 그림 — 보이는 것만 · 같은 몸의 조각끼리도 부딪혀 무더기로 쌓임 · 위치 · 속도 = 가장 큰 조각)
//   Force = 점에서 [x, y, z] 로 뻗는 힘 (속도와 달리 질량과 함께 커짐) — 연결부는 늘어난 만큼 Force 를 받음 · 무거운 것이 누를수록 · 강체로 세게 밀수록 커짐
//   wak.setVunerable([x, y, z], Force, "id");   취약점 — 그 격자 점에 붙은 연결부의 Force 한계 (한계가 유독 작은 곳 · 넘으면 거기서 끊어짐 · 0 = 취약점 없음 · 좌표 = 처음 만들 때 맨 왼쪽 아래 점이 [0, 0, 0] · 고무막은 [x, 0, z])
//   wak.setSelfResist("id", Force);          물체 전체의 Force 한계 (두께 · 질긴 정도 · 0 = 없음) — 너무 작으면 자기 무게 (자기 Force) 를 못 이기고 스스로 찢어짐
//     · 취약점 · setSelfResist 도 파열이 1 일 때만 · 머티리얼을 다시 입히면 (setObjMaterialAs) 지워지니 입힌 뒤에 부름
//   wak.setDebrisLife("id", ms);           떨어져 나간 조각이 사라지기까지 시간 (떨어져 나온 때부터 · 0 = 사라지지 않음 · 기본 0) · 가장 큰 조각은 그대로
//   wak.setDebrisCollide("id", bit);        떨어져 나간 조각이 부딪히는지 (기본 1 · 0 = 바닥 · 다른 몸을 그냥 지나 떨어지다가 큰 조각보다 30 아래에서 사라짐)
//     · 값 wak.obj.id.pieces 는 사라진 조각을 빼고 셈 · 머티리얼을 다시 입혀도 두 설정은 그대로
//   값 wak.getVunerable([x, y, z], "id")    (float · 취약점이 아닌 점은 0)
//   값 wak.obj.id.pieces    (int · 읽기 전용 · 갈라진 조각 수 — 말랑하지 않으면 0 · 하나면 1)
//
// ── 예 ─────────────────────────────────
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       col.setGravity(1);
//       col.setMaterial("젤리", 0.5, 1, 0.3, [4, 1, 0.3, 0.15]);
//       dis.setObject([0, -320], "땅", [2000, 40], "#888888");
//       col.setCollider([0, -320], [2000, 40], "땅", 0, false);
//       dis.setObject([0, 100], "j", [160, 160], "#ff5d8f");
//       col.setCollider([0, 100], [160, 160], "j", 0.3, true);
//       col.obj.j.setObjMaterialAs("젤리");
//   }
```

## 부록 · Fluwery

```jb
// Fluwery — obJector 의 액체 (읽기 전용 설명서 · 0.9.3c · 0.9.6)
// 기본 (0.9.6) 은 가벼운 높이장 (물결 · 부력) 이고, fl.setMode 로 입자 (PBF = 위치 기반 유체 · 튀고 쏟아짐) 나 보이기만 하는 액체로 바꿉니다.
// 표면은 매끈한 3D 모델로 그려집니다.
// jook 의 하위 라이브러리입니다 (obJector → jook → Fluwery · 3D 만) — 같은 파일에 Use obJector 와 Use jook 이 있어야 합니다. 벽 · 바닥 · 물건은 jook 몸이고 액체와 서로 밉니다.
//
// ── 사용 ───────────────────────────────
//   Use obJector call oje;
//   Use jook call jook;
//   Use Fluwery call fl;
//
// ── 액체 ───────────────────────────────
//   fl.setLiquid([x, y, z], [가로, 높이, 깊이], "id", 색);
//                                    상자를 입자로 가득 채운 액체 · [x, y, z] = 상자 가운데 · 같은 id 로 다시 = 처음부터 다시 채움
//                                    · 입자 수 = 상자 부피 ÷ 간격³ (한 액체에 16000 개까지 · 넘으면 그 줄 오류)
//   fl.pour("id", [x, y, z], [vx, vy, vz], 초당);
//                                    수도꼭지 — 그 자리에서 그 속도로 초당 몇 개씩 입자를 더 부음 (액체 id 가 있어야 함)
//   fl.stopPour("id");               붓기 멈춤
//   fl.setSpacing(간격);             이후 setLiquid 의 입자 간격 (0.01 ~ 1 · 처음 0.12) — 작을수록 곱지만 무거움
//   fl.count("id")                   값 · 입자 수 (int · 없으면 0)
//   fl.isColSoaked("id")             값 · 그 jook 몸이 액체에 닿아 있으면 1 (bit)
//   oje.removeObj("id");             액체 지우기
//
// ── 방식 (0.9.6) ───────────────────────
//   fl.setMode("id", "height");      액체마다 계산 방식 (바로 바뀜 · 양은 그대로)
//                                    · "height" (기본) = 높이장: 바닥 넓이 위 격자의 물 높이 — 물결이 퍼지고 벽에서 되튐 · 떨어지거나 움직이는 몸이 물결을 만듦
//                                      · 부력 · 끌림 · 붓기도 됨 · 입자보다 훨씬 가벼움 · 물은 setLiquid 상자의 바닥 넓이 안에만 (가장자리 = 벽 · 바깥에 벽이 없으면 넘치지 않음
//                                      · 빠르게 떨어진 몸만 몇 방울 튀었다 돌아옴)
//                                    · (0.9.7a) 물줄기가 떨어지는 자리에 물이 쌓여 가장 높음 (가운데는 물줄기 힘으로 조금 패임) · 물줄기 · 물방울이 몸을 때리면 몸이 밀림 · 수면이 가장자리 바깥 몸 (벽) 윗면을 넘으면 넘쳐 흘러내림 (바깥에 벽이 없는 가장자리는 넘치지 않음)
//                                    · "particle" = 입자 (PBF) — 튀기 · 넘침 · 쏟아짐 · 둑 무너짐 · 수은 방울처럼 모양이 바뀌는 액체 (무거움 · 16000 개까지)
//                                    · "visual" = 보이기만 좋은 액체 — 잔물결 · 몸이 지난 자리의 둥근 물결만 그림 · 몸에 힘을 주지 않음 (뜨지 않음) · 거의 공짜
//   fl.setAutoSimplify(거리);        거리 단순화 (모든 액체 · 기본 25 · 0 = 끔): 카메라에서 액체 상자까지 거리 넘으면 한 단계 (particle → height → visual)
//                                    · 2 배 넘으면 두 단계 아래 · 거리의 0.9 배 안으로 오면 돌아옴
//   fl.setAutoSimplify("id", 거리);  그 액체만 (전체 값보다 먼저 · 0 = 그 액체는 끔)
//   fl.setClarity("id", 보이는거리);  유체 투명도 (0 = 끔 · 기본 0): 물속을 지난 길이 L 만큼 물색으로 흐려집니다 (1 − e^(−3L/거리) · 거리만큼 지나면 95 %)
//                                    · 물 위에서 보면 얕은 곳은 바닥이 비치고 깊을수록 물색 · 물속에 들어가면 물속 안개 (배경도 물색) · 물 밖은 굴절 창 안으로만 보임
//                                    · 수면은 비스듬히 볼수록 덜 비침 (프레넬) · GL 은 픽셀마다 · 기본 그리기는 꼭짓점마다 (큰 면은 물가에서 잘게 나눠 근사)
//                                    · 예: examples/forest 의 호수 (fl.setClarity("lake", 25))
//   fl.mode("id")                    값 · 지금 쓰는 방식 (string · 거리 단순화 뒤 · 없으면 "")
//   · 크기 0 (붓기로만 채우는 액체) 은 늘 particle · height · visual 의 fl.count = 부피 ÷ 간격³ + 날고 있는 물방울 (particle 과 같은 셈)
//   · height · visual 은 입자 수 한도가 없습니다 (큰 호수도 됨) · height 의 계산 격자는 거칠고 그림은 곱게 나눠 매끈하게 그립니다
//
// ── 머티리얼 ───────────────────────────
//   fl.setFluidMate("mat", 점성, 표면장력);
//                                    jook.setMaterial 로 만든 머티리얼에 액체 성질을 더함 (둘 다 0 ~ 1)
//                                    · 점성 0 = 물 · 1 = 꿀처럼 끈적 · 표면장력이 크면 방울로 뭉침 (수은)
//   jook.setObjMaterialAs("id", "mat"); 액체에 입힘 — 밀도 = 그 머티리얼의 밀도 (물 1)
//                                    · 밀도가 액체보다 작은 jook 몸은 뜨고 크면 가라앉음 (부력 = 잠긴 부피 × 액체 밀도)
//   실제 액체 (머티리얼을 만들지 않고 이름으로): jook.setObjMaterialAs("pool", "water");
//                                    water 물 · seawater 바닷물 · oil 기름 · honey 꿀 · mercury 수은 · milk 우유 · alcohol 알코올
//                                    · glycerin 글리세린 · blood 피 (한글 이름도 됨) — 밀도 · 점성 · 표면장력이 실제 값에 맞춰져 있음
//                                    · 같은 이름의 머티리얼을 만들면 그것이 먼저 · 머티리얼을 입히지 않은 액체 = 물
//
// ── 알아 둘 것 ─────────────────────────
//   · 중력은 jook.setGravity 를 따릅니다. 1/60 초씩 계산합니다 (화면이 느려도 같은 결과에 가깝게).
//   · 튀기기: 빠르게 떨어진 물줄기 · 물방울은 바닥 · 벽 · 물건에서 일부 되튀어 흩어지고, 빠르게 떨어지는 물건 둘레에는 왕관 물보라가 생깁니다
//     (점성이 크면 덜 튐 · 혼자 떨어진 작은 물방울도 보임).
//   · 표면장력 · 부착은 입자 간격에 맞춰 커지고 작아집니다 — fl.setSpacing 을 줄여 입자를 늘려도 같은 모양입니다.
//   · 입자 계산은 CPU 코어 여러 개로 나눠 합니다 (EXE · 결과는 한 코어와 같음).
//   · 벽은 jook.setBox + jook.setAnchor(id, true) 로 묶어 두십시오 — 안 묶으면 물이 벽을 밀어냅니다.
//   · 액체는 오브젝트 (obj.id.Xpos 등) 이지만 입자 하나하나는 오브젝트가 아닙니다.
//
// ── 예 ─────────────────────────────────
//   jook.setMaterial("water", 0.1, 1, 0);
//   fl.setFluidMate("water", 0.1, 0.3);
//   fl.setLiquid([0, 0.3, 0], [2, 0.5, 2], "pool", "#3a8cff");
//   jook.setObjMaterialAs("pool", "water");
//   fl.pour("pool", [0, 2, 0], [0, -1, 0], 150);
//   예제: examples/fluwery
```

## 부록 · SteamFunk

```jb
// SteamFunk — 기체 · 연기 (읽기 전용 설명서 · 0.9.5)
// 공간을 칸 (격자) 으로 나눠 연기의 짙기 · 온도 · 바람을 계산합니다 (stable fluids). 뜨거운 연기는 올라가고, 소용돌이치며, 물건을 돌아 흐르고, 흩어집니다.
// DisPlayer (2D) 와 obJector (3D) 둘 다 됩니다 — 같은 파일에 Use DisPlayer 또는 Use obJector 가 있어야 합니다.
// 2D 는 colliders, 3D 는 jook 몸이 연기를 막고 (돌아 흐름) · 움직이는 몸은 연기를 밀고 · 연기 (바람 · 터뜨림) 도 몸을 밉니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;   (또는 Use obJector call oje;)
//   Use SteamFunk call sf;
//
// ── 기체 ───────────────────────────────
//   sf.setGas([x, y], [가로, 세로], "id", 색);              2D · 연기가 돌 상자 (화면 단위 · 가운데)
//   sf.setGas([x, y, z], [가로, 높이, 깊이], "id", 색);     3D · 같은 id 로 다시 = 비우고 다시 만듦
//                                    · 상자 밖으로 나간 연기는 사라짐 (열린 공간) · 칸 수 = 크기 ÷ 칸 크기 (2D 256² · 3D 48³ 까지)
//   sf.setCell(크기);                이후 setGas 의 칸 크기 (2D 2 ~ 64 화소 · 처음 8 / 3D 0.02 ~ 4 · 처음 0.25) — 작을수록 곱지만 무거움
//   sf.emit("id", 자리, 속도, 양, 열);  굴뚝 — 그 자리에서 그 속도로 계속 뿜음 (양 0 ~ 100 = 초당 짙기 · 열 0 ~ 1 = 뜨거울수록 빨리 오르고 뜨거운 색)
//   sf.stopEmit("id");               뿜기 멈춤
//   sf.puff("id", 자리, 양, 힘);       한 번 터뜨림 — 연기 덩어리가 확 퍼지며 둘레의 몸을 밀어냄 (양 0 ~ 100 · 힘 0 ~ 1000)
//
// ── 성질 ───────────────────────────────
//   sf.setGasFlow("id", 부력, 흩어짐, 소용돌이);
//                                    부력 −1 ~ 1 (처음 0.3 · 음수 = 무거운 기체가 가라앉음) · 흩어짐 0 ~ 1 (처음 0.15 · 클수록 빨리 옅어짐)
//                                    · 소용돌이 0 ~ 1 (처음 0.4 · 클수록 잘게 말림)
//   sf.setWind("id", [vx, vy(, vz)]);  바람 — 연기가 이 속도로 천천히 따라감
//   sf.setWind([지점1], [지점2], [방향], 강도, 지속ms, 통과);
//                                    구역 바람 — 두 지점 사이 상자 안에서 방향 쪽으로 붊 (2D 는 [x, y] · 화소) · 기체 id 없이 장면 전체
//                                    · 강도 = 바람의 압력 (0 ~ 100000 · 1 넓이에 강도만큼의 힘 · 바람 빠르기 = √(강도 ÷ 0.6) 단위/초)
//                                    · jook 몸 · colliders · SteamFunk 기체 · Fluwery 액체를 모두 밂 (바람보다 빨리 가는 것은 더 밀지 않음)
//                                    · 지속 = ms (0 = 영원히) · 통과 false = 오브젝트가 바람을 막음 (뒤쪽은 바람 그늘)
//                                    · 기체는 그 자체가 바람처럼 몸을 밂 (sf.setPush 세기)
//   sf.setHotColor("id", 색);        뜨거운 연기의 색 (열이 식으면 setGas 의 색으로)
//   sf.setPush("id", 세기);          연기가 몸을 미는 세기 (0 ~ 10 · 처음 1 · 0 = 밀지 않음 · 몸이 연기를 막는 것은 그대로)
//   sf.setOpacity("id", 짙기);       보이는 짙기 (0 ~ 10 · 처음 1.5)
//
// ── 값 ─────────────────────────────────
//   sf.density("id", 자리)           그 자리의 연기 짙기 (float · 0 = 없음 · 상자 밖 0)
//   sf.total("id")                   연기 전체 양 (float · 없으면 0)
//   oje.removeObj("id") / dis.removeObj("id");   기체 지우기
//
// ── 알아 둘 것 ─────────────────────────
//   · 상자의 끝은 열려 있어 연기가 빠져나갑니다 — 바닥 · 벽은 상자 안에 걸치게 두십시오 (무거운 가스가 바닥 아래로 빠지지 않게).
//   · 1/60 초씩 계산합니다 (한 프레임에 3번까지 · 화면이 아주 느리면 연기만 느려짐).
//   · 몸의 무게 (머티리얼 밀도 · col.setMass) 가 가벼울수록 연기에 잘 밀립니다.
//   · 기체는 오브젝트 (obj.id.Xpos 등) 이지만 칸 하나하나는 오브젝트가 아닙니다. 3D 에서는 반투명 판을 겹쳐 그립니다.
//
// ── 예 ─────────────────────────────────
//   sf.setGas([0, 1.5, 0], [4, 3, 3], "smoke", "#9aa0a8");
//   sf.setHotColor("smoke", "#ff9a3d");
//   sf.emit("smoke", [0, 0.2, 0], [0, 1.5, 0], 8, 0.8);
//   sf.puff("smoke", [1, 0.3, 0], 5, 4);
//   예제: examples/steamfunk
```

## 부록 · GLManager

```jb
// GLManager — GPU (OpenGL) 3D 그리기 (읽기 전용 설명서 · 0.9.7)
// obJector 의 3D 장면을 그래픽 카드 (GPU) 로 그립니다. 프로젝트의 어느 파일에서든 한 번만 쓰면 프로젝트 전체에 켜집니다.
//
// ── 사용 ───────────────────────────────
//   Use GLManager call glm;
//   glm.setGL();                     이 프로젝트의 3D 를 GPU 로 그림 (실행할 때가 아니라 검사할 때 정해지므로 어디에 써도 같음)
//
// ── 무엇이 달라지나 ───────────────────────
//   · 깊이 버퍼 — 서로 파고든 물체 · 겹친 면도 화소마다 앞뒤가 맞게 그려짐 (원래 그리기는 삼각형 단위로 먼 것부터)
//   · 원근 보정 텍스쳐 — 텍스쳐를 잘게 나누지 않아도 휘지 않음 (삼각형 수가 줄어듦)
//   · 2D (UI · 글자) 와 SteamFunk 기체는 지금처럼 그림
//   · oje.setAntiAliasing(1 · 2) · setFocus · setMotionBlur · opx.setGodRay 는 GPU 그리기의 화면 효과
//
// ── 안 되는 PC ──────────────────────────
//   OpenGL 3.3 이 안 되거나 GPU 창을 만들 수 없으면 원래 그리기로 그대로 실행됩니다 (오류 없음 · --log 에 이유를 남김).
//   HTML · APK (jdh build html · apk) 는 WebGL2 로 GPU 3D 를 그립니다 (WebGL2 가 없는 브라우저는 원래 그리기). JawBreaker Lite 는 원래 그리기 그대로입니다 (glm.setGL 은 무시됨).
//   메모리를 20 ~ 60 MB 더 씁니다 (그래픽 드라이버).
//
// ── 예 ────────────────────────────────
//   Use obJector call oje;
//   Use GLManager call glm;
//   run{
//       glm.setGL();
//       oje.setDisplay();
//       oje.setupObject();
//   }
```

## 부록 · KefRame

```jb
// KefRame — 키프레임 · 애니메이션 · 뼈 (읽기 전용 설명서 · wakppuBall 의 하위 라이브러리)
// 오브젝트를 키프레임 경로로 움직이고, 묶음 (파트) 을 시간 (ms) 에 맞춰 돌리고 · 옮기고 · 늘리는 애니메이션을 만듭니다.
// ※ ModelList 플러그인이 필요합니다 — 키프레임 목록 · 초록 경로 · 아래 애니메이팅 사이드바 (타임라인) 가 플러그인에 있습니다.
//   플러그인 없이도 실행 (EXE · HTML · APK) 은 되지만, 자리 · 시각을 손으로 모두 적어야 해서 일이 매우 많습니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;     (또는 Use obJector call oje;)
//   Use wakppuBall call wak;    KefRame 은 wakppuBall 의 하위 — 둘 다 있어야 함
//   Use KefRame call kef;
//   2D = [x, y] · 3D = [x, y, z] · 모든 명령은 기다리지 않음 (줄이 바로 다음으로)
//
// ── 포인트 · 키프레임 ───────────────────
//   dis.setPoint([x, y], "id");            2D 포인트 (보이지 않음 · 다시 쓰면 옮김)
//   oje.setPoint([x, y, z], "id");         3D 포인트 (원래 꼴 oje.setPoint("id", [x, y, z]) 도 됨)
//   kef.setKeyFrame("id");                 포인트를 키프레임으로
//   kef.setMiddlePoint(["a", "b"], [x, y(, z)], "id");   a 와 b 사이에 키프레임을 하나 끼움 (포인트도 같이 만듦)
//   kef.setCurve(["a", "b", "c"], n);      세 키프레임을 지나는 곡선 y = A + B(x − C)ⁿ
//                                    · 1 = 원 (원호) · 2 이상 = n차 곡선 · −1 = 유리곡선 · 소수 = 무리곡선 · 0 = 오류
//                                    · 3D 는 세 점이 이루는 평면 안에서 (y = 위쪽을 그 평면에 비춘 쪽) · 그런 곡선이 없으면 오류
//
// ── 경로 ───────────────────────────────
//   kef.setObjKef(["k1", "k2", …], "objid", "routeid");
//                                    오브젝트를 경로에 묶음 — 오브젝트는 첫 키프레임에서 지금 자리만큼 떨어진 채 따라감
//                                    · 코드 · 충돌로 오브젝트를 옮겨도 키프레임은 그대로 (떨어진 만큼은 남음)
//   kef.outObjKef("routeid");              경로를 풂
//   kef.moveasKef("objid", "routeid", 빠르기, 이징(, "도착 키프레임"));
//                                    경로를 따라 움직임 — 빠르기 = 경로 접선 방향의 단위/초 (음수 = 거꾸로) · 이징 = moveEase 의 0 ~ 6
//                                    · 도착을 빼면 끝 (거꾸로면 처음) 까지
//   kef.telePortObj("objid", "kfid");      그 키프레임 (+ 떨어진 만큼) 으로 바로
//   kef.setObjAnchored("id");              고정 — 물리로 움직이지도 영향받지도 않음 (경로 · 애니메이션은 움직임) · kef.outObjAnchored("id") = 풂
//
// ── 애니메이션 (시간 동기 · ms) ───────────
//   kef.setAnim("objid", "animid");        그 오브젝트 (보통 묶음) 가 받는 애니메이션
//   kef.setPoint("pointid", "animid", ms); 시각 점 (애니메이션 안의 ms · 서버 시각 아님)
//   kef.setPointMovement("파트", ["p1", "p2"], type, …, 이징);   p1 → p2 사이의 움직임 (값은 모두 절대값 · 끝값)
//       1 위치:  kef.setPointMovement("파트", ["p1", "p2"], 1, [시작], [끝], 이징);
//       2 회전:  kef.setPointMovement("파트", ["p1", "p2"], 2, "축", 각도, 라디안bit, 이징);   축 = "X" · "Y" · "Z" 또는 벡터 id
//       3 크기:  kef.setPointMovement("파트", ["p1", "p2"], 3, [시작], [끝], 이징);
//       4 피벗:  kef.setPointMovement("파트", ["p1", "p2"], 4, [시작], [끝], 이징);   돌리는 중심 (파트 안 자리 · 처음 = jook.setCenter)
//       5 뼈의 자리:  kef.setPointMovement("모델.뼈", ["p1", "p2"], 5, [시작], [끝], 이징);   손 · 발 끝이 갈 자리 (모델 기준) — 위의 두 뼈가 함께 굽음 (IK) · oje.setBoneIK 가 같은 뼈에 있으면 그쪽이 먼저
//   kef.playAnim("objid", "animid");       재생 (끝에 닿으면 그 자세로 멈춰 있음 — stopAnim 까지)
//                                    · 도는 중에 setSpeed 로 방향을 바꿔 다시 playAnim 하면 처음으로 튀지 않고 지금 자리에서 거꾸로 (같은 방향이면 처음부터 다시)
//   kef.stopAnim("objid"(, "animid"));     멈춤 (animid 를 빼면 전부)
//   kef.setSpeed(빠르기, "id");            id = 애니메이션 id 또는 파트 id · 1 = 그대로 · 음수 = 거꾸로
//   kef.copyAnimTo("animid", "objid");     같은 애니메이션을 다른 오브젝트에
//                                    ⚠ 파트 id 를 맞추는 것은 사용자의 몫 — 파트 이름이 다르면 원하지 않는 동작이 나옵니다
//   kef.setAnimAnchor("objid", "animid", "파트");   애니메이션 중 그 파트는 가변체 (wak) 출렁임을 받지 않음 (팔을 들어도 손이 처지지 않게)
//   kef.setClearMotion("animid");          (0.9.10) 모션 클리닝 — 재생할 때 키에서 꺾이는 빠르기 · 이음새 · 짧은 떨림을 부드럽게 (앞뒤 120 ms 를 평균)
//                                    · 처음 · 끝 자세는 그대로 · 원본 키는 바뀌지 않음 · 카메라 애니메이션 (cam.*) 에도 됨
//   kef.offClearMotion("animid");          모션 클리닝 끔 (원래 키 그대로)
//   · 파트 id = "묶음.부분" (예: ParkHakDong.Head · ragDoll.1) — '.' 뒤의 id 로 오브젝트를 찾음 · 파트가 묶음이면 그 안을 모두 함께
//   · "모델.뼈" (예: rex.Head) = oje.setModel 로 놓은 glTF 모델의 뼈 — 회전은 관절 둘레 (축 = 모델의 X · Y · Z) · 위치는 옮긴 만큼 · 크기는 배율 · 피벗은 안 씀
//                                    · 뼈의 값은 지금 동작 (oje.playModelAnim) 위에 얹힘 · 기본 자세에서 시작하려면 oje.playModelAnim("rex", "", 0); · 같은 자리 두 번 ["p0", "p0"] = 그 축의 시작 각
//   · 값의 틀 = setAnim 때의 자리 — 오브젝트가 물리 · 코드로 움직이면 틀도 따라감
//   · 두 애니메이션이 같은 파트를 움직이면 나중에 시작한 쪽이 이김
//
// ── 카메라 키프레임 (YunMint · 0.9.8) ──
//   kef.setAnim("cam.이름", "animid");     YunMint 카메라가 받는 애니메이션 (yun.setUpCam(); 뒤 · "cam.default" = 처음 카메라)
//   파트는 "cam.이름" 하나 — type 1 = 눈 자리 [x, y, z] · 2 = 돌림 ("X" 위아래 · "Y" 좌우 · "Z" 기울임 · 재생을 시작할 때의 방향 기준)
//                           3 = 배율 ([배율, 배율, 배율] · 첫 칸) · 4 = 보는 곳 [x, y, z] (있으면 돌림 대신)
//   kef.playAnim("cam.이름", "animid");  ·  kef.stopAnim · kef.setSpeed · kef.event("cam.이름") 도 같음 (포즈는 없음)
//   · 끝에 닿으면 그 자리에 멈춤 — 그 뒤 yun 명령으로 더 움직일 수 있음 · followObj 가 켜져 있으면 보는 방향은 followObj 가 이김
//
// ── 포즈 ───────────────────────────────
//   kef.setPose("objid", "animid", ms) as ("poseid");   그 시각의 각 파트 (피벗 · 위치 · 돌림 · 크기) 를 저장
//   kef.loadPose("objid", "poseid") for ms;              ms 동안 그 포즈로 (for 를 빼면 바로)
//
// ── 뼈 ─────────────────────────────────
//   kef.setBone("부모 파트", "자식 파트"(, 강도));   두 피벗 사이를 뼈로 — 자식이 부모의 움직임을 강도만큼 따라감
//                                    · 1 = 안 구부러짐 (처음) · 0 = 뼈 없음 · 사이 = 그만큼 휨
//                                    · 자식이 가변체 (wak.setDeformable) 이고 wak.addBone 뼈가 있으면: 강도가 1 보다 작아 생긴 관절의 틈만큼
//                                      그 뼈들을 끎 (관절에 가까울수록 많이) — 뿌리는 부모에 붙고 몸은 휨 (그동안 wak.moveBone 값은 덮어씀)
//                                    · 뼈 = 계층: 애니메이션이 없어도 코드로 부모를 옮기거나 돌리면 (oje.setModelPos · setRotation · rotateObj · moveModel) 자식이 강도만큼 따라옴
//                                      (자식이 묶음이면 안의 것 전부 · 충돌은 그대로 묶음 하나 · ModelList 노드 칸에도 부모 아래로 보임)
//
// ── 물리 ───────────────────────────────
//   · 애니메이션이 도는 동안 (stopAnim 까지) 그 묶음은 움직이는 다른 몸을 밀기만 하고 밀려나지 않음
//   · 고정된 몸 (jook.setAnchor 등) 에 닿으면 묶음 전체가 밀려남 — 뼈에 묶인 파트가 부모까지 끌고 감
//   · 크기 (type 3) 는 충돌 크기 (상자 · 공) 에도 반영됨
//
// ── 벡터 (회전 축) ──────────────────────
//   kef.setVector([x, y(, z)], "vid");             직접
//   kef.setVectorBy(["p1", "p2"], "vid");          두 포인트 (p1 → p2)
//   kef.setVectorOf("파트", "up" | "front" | "right", "vid");   그 파트의 위 · 앞 · 오른쪽 (파트가 돌면 따라감)
//   kef.vec.vid.X   (Y · Z)  → float    벡터의 성분 (읽기 전용)
//   kef.outVector("vid");                          지움
//
// ── 이벤트 ─────────────────────────────
//   kef.event("objid")   → string    지난 포인트 · 키프레임 id 를 하나씩 꺼냄 (없으면 "") — 경로는 움직이는 오브젝트, 애니메이션은 받은 오브젝트
//
// ── 예 ─────────────────────────────────
//   kef.setAnim("ParkHakDong", "wave");
//   kef.setPoint("w0", "wave", 0);
//   kef.setPoint("w1", "wave", 400);
//   kef.setPointMovement("ParkHakDong.Arm_R", ["w0", "w1"], 2, "Z", 150, false, 1);
//   kef.setBone("ParkHakDong.Arm_R", "ParkHakDong.Fore_R");
//   kef.playAnim("ParkHakDong", "wave");
//   if [kef.event("ParkHakDong") == "w1"]{ … }
//
// ── 아직 ───────────────────────────────
//   래그돌 · 기록 · 루트 모션은 다음에 · Lite (웹 판) 에는 아직 없음
```

## 부록 · PageJaw

```jb
// PageJaw — 웹페이지 만들기 내장 라이브러리 (읽기 전용 설명서) · 위에서 아래로 쌓는 스크롤 페이지 (0.10.0a)
//   Use PageJaw call pj;
//
// ── 블록 쌓기 (run{} 안 · 부른 차례대로 위에서 아래로) ──
//   pj.addTitle("id", "제목");                 큰 제목
//   pj.addText("id", "글");                    문단 (긴 글은 칸 너비에 맞춰 줄을 바꿈)
//   pj.addImage("id", "그림.png", 너비);        프로젝트 안의 그림 (너비 px · 0 = 원래 크기 · 칸보다 크면 칸에 맞춤)
//   pj.addLink("id", "글", "https://…");       누르면 브라우저로 주소를 엶
//   pj.addButton("id", "글");                  단추 → 식 pj.isClicked("id") 로 확인
//   pj.addSpace(높이);                         빈 칸 (px · 4000 까지 · id 없음)
//   pj.addCanvas("id", [너비, 높이]);          게임 화면 칸 (16 ~ 4096 px · 페이지에 하나만)
//   · 페이지 칸의 너비는 720 px (가운데 정렬) · id 는 페이지 안에서 겹치면 안 됨
//
// ── 바꾸기 ──
//   pj.setText("id", "새 글");                 제목 · 글 · 링크 · 단추의 글을 바꿈 ("%변수%" 그대로 됨)
//   pj.setColor("id", "#e5534b");              글자색 (단추는 바탕색) · "#rgb" 나 "#rrggbb"
//   pj.removeItem("id");                       그 블록을 뺌 (없으면 아무 일도 없음)
//   pj.clearPage();                            모두 지움
//   pj.setPageTitle("탭 제목");                창 · 브라우저 탭의 제목
//   pj.setPageColor("#배경", "#글자");          페이지 바탕색과 기본 글자색
//   pj.scrollTo("id");                         그 블록이 보이게 스크롤
//
// ── 식 (값) ──
//   pj.isClicked("id")    단추가 눌렸으면 1 (읽으면 한 번 지움 · 여러 번 누르면 그 횟수만큼 1)
//   pj.viewingX · pj.viewingY   (float) 지금 보는 자리 · 처음 (맨 위 · 왼쪽) = 0, 0 · 한 화면 (창 너비 · 높이) = 1
//                                예: 0.5 = 반 화면 내려옴 · 2 = 두 화면 내려옴
//   pj.pcdX · pj.pcdY     (int) 페이지 좌표 (pcd) — 페이지 맨 위 · 왼쪽 = 0 · 오른쪽 · 아래로 px 가 커짐 · 보는 곳의 왼쪽 위
//
// ── 게임 화면 칸 (addCanvas) ──
//   · 블록이 하나라도 있으면 페이지 모드 — DisPlayer · Canvas · obJector 화면은 addCanvas 칸 안에만 그려짐 (칸이 없으면 게임 화면 없음)
//   · 칸 안의 좌표 · can.MouseX · Y 는 보통 게임 화면과 같음 (칸 가운데 = 0, 0)
//
// ── 페이지 좌표 (pcd) ──
//   게임 좌표와 다른 좌표 체계 — 페이지 맨 위 · 왼쪽이 0, 0 이고 아래로 갈수록 y 가 커지는 정수 px
//   · Emulator 편집 칸의 「페이지 좌표」 체크 · LayerCake / ModelList (2D) 보기 메뉴의 「페이지 좌표」 로 오브젝트 위치를 페이지 좌표로 보고 고침
//     (표시 · 편집만 바뀜 · 코드에 적히는 값은 게임 좌표 그대로) · PageJaw 의 addCanvas 가 있는 2D 게임에서만
//
// ── 어디서 어떻게 보이나 ──
//   EXE · Dev. ▶ : 창 안에 같은 배치로 그림 · 휠 · 끌기 · 스크롤 막대로 내림
//   HTML (jdh build html) · APK : 진짜 HTML 요소 (글자 선택 · 복사 · 브라우저 스크롤)
//   Lite (웹 판) : HTML 과 같음
//
// ── 예 ──
//   Use jawbreaker call jaw;
//   Use PageJaw call pj;
//   run{
//       pj.addTitle("t", "내 블로그");
//       pj.addText("a", "안녕하세요. 아래에서 바로 게임을 해 볼 수 있습니다.");
//       pj.addCanvas("game", [480, 270]);
//       pj.addButton("like", "♥ 좋아요 0");
//       var int call n = 0;
//       loop [1]{
//           if [pj.isClicked("like")]{ n = n + 1; pj.setText("like", "♥ 좋아요 %n%"); }
//           jaw.wait(30);
//       }
//   }
```

## 부록 · Terra

```jb
// Terra — 지형 내장 라이브러리 (jook 의 하위 — obJector → jook → Terra · 읽기 전용 설명서) · 높이 + 겹 텍스쳐 · jook 충돌 (0.10.1)
//   Use obJector call oje;
//   Use jook call jook;
//   Use Terra call tra;          (obJector · jook 을 먼저 Use · 3D 만 · Lite 에는 없음)
//
// ── 만들기 (pos = 지형 상자의 가운데 · 크기 [가로, 높이, 깊이] · 같은 id 로 또 부르면 새로 만듦) ──
//   tra.setTerrain(pos, [w, h, d], "id", "높이.png");          회색 그림 = 높이 (검정 = 바닥 · 흰색 = 맨 위) · 8 · 16 비트 · 그림 크기 = 격자 (한도 넘으면 줄임)
//   tra.setTerrain(pos, [w, h, d], "id", "그림.png", 칸크기);   (0.10.2) 자체 그림으로 맵: 가로 · 깊이 = (그림 픽셀 수 − 1) × 칸 크기 (w · d 는 무시) · 높이 = 명도 (색 그림도 명도로 읽음 · 흰색 = h)
//   tra.setTerrainNoise(pos, [w, h, d], "id", [칸x, 칸z], 씨앗, 거칠기);   펄린 잡음 언덕 (칸 1 ~ 한도 − 1 · 거칠기 0 ~ 1 · 같은 씨앗 = 같은 땅)
//   tra.setTerrainFlat(pos, [w, h, d], "id", [칸x, 칸z]);      평평한 땅 (높이 0 = 상자 바닥) — 아래 붓으로 깎고 쌓음
//   tra.setTerrainLimit(n);                  한 변의 꼭짓점 (= 높이 그림 픽셀) 수 한도 (17 ~ 4097 · 기본 1025 · 그 뒤에 만드는 지형부터 · 클수록 메모리 · 그리기 부담)
//   tra.setWorld("id", [x0, z0], 타일크기, 높이, "terrain/w_{x}_{z}.png", 반경);   큰 월드 — 타일 높이 그림을 칸마다 ({x} {z} = 칸 번호 · [x0, z0] = 칸 0,0 의 모서리) · 카메라 반경 안 타일만 불러오고 멀어지면 내림 · 파일이 없는 칸은 잡음 (setWorldNoise 를 같이 쓴 경우) 아니면 평지
//   tra.setWorldNoise("id", 타일크기, 높이, 씨앗, 거칠기, 반경);   끝없는 잡음 월드 (같은 씨앗 = 같은 땅 · 거칠기 0 ~ 1) · setWorld 와 같은 id 면 파일 없는 칸을 채움
//     · 월드 id 에 주는 addLayer · setLayerRule · addGrass · addScatter · 붓 (raise · paint · clearArea …) 은 모든 타일에 (새로 불러오는 타일에도) 적용 · 타일 id = "id_칸x_칸z"
//     · tra.heightAt / slopeAt / scatterCount 에 월드 id 를 그대로 씀 (불러온 타일 → 잡음 순) · 먼 곳도 떨리지 않게 그리기 원점은 카메라를 따라 저절로 옮김 (명령 없음 · 코드 좌표는 그대로)
//   tra.setSquareMode(bit);                겹 그림 경계를 칸 단위로 (1 = 칸마다 몫이 가장 큰 겹 하나 · 섞지 않은 네모 타일 · 0 = 부드럽게 섞음 (기본) · 모든 지형 · 준말 setSqM)
//
// ── 코드로 깎기 ([x, z] = 세계 좌표 · 반지름 안에서 가운데가 가장 세고 가장자리로 부드럽게 줄어듦) ──
//   tra.raise("id", [x, z], 반지름, 양);        올림 (음수 = 내림) · 상자 높이 밖으로는 안 나감
//   tra.flatten("id", [x, z], 반지름, y);       세계 높이 y 쪽으로 평평하게
//   tra.smooth("id", [x, z], 반지름, 세기);     둘레와 평균 (세기 0 ~ 1)
//   tra.setHeight("id", [x, z], y);            가장 가까운 꼭짓점 하나의 높이 (세계 y)
//
// ── 텍스쳐 겹 (1 ~ 8 · 겹 1 = 바탕) ──
//   tra.addLayer("id", 번호, "그림.png", 반복);          반복 = 그림 한 장이 덮는 세계 단위
//   tra.setLayerRule("id", 번호, [y0, y1], [경사0, 경사1]);   세계 높이 y0 ~ y1 · 경사 (도 · 0 = 평지 · 90 = 벽) 안에서 그 겹이 덮음 (가장자리는 부드럽게 · 번호가 큰 겹이 위)
//   tra.setCliffTexture("id", "그림", 경사);   (0.10.2) 경사 (도) 가 이보다 가파른 곳 (절벽 · 벽) 을 그 그림으로 덮음 — 옆에서 투영해 늘어나지 않음 · 비어 있는 겹 칸 하나를 씀 (먼저 tra.addLayer 로 바닥 겹이 있어야 함) · "" = 끔
//   tra.setSplatMap("id", "splat.png");        R G B A = 겹 1 ~ 4 의 몫 (지형 전체에 늘림 · 규칙 위에 덮음)
//   tra.paint("id", 번호, [x, z], 반지름, 세기);   그 겹을 칠함 (세기 0 ~ 1 · 맨 위에 덮음)
//   tra.setTerrainColor("id", "#7a6a50");      겹이 없을 때의 색 (그림을 못 읽은 겹도 이 색)
//
// ── 심기: 나무 · 덤불 · 바위 (흩뿌리기 · 0.10.1) ──
//   tra.addScatter("id", "종류", 모델, 개수, 씨앗);   모델 = 기본 모델 "pine" (소나무) · "oak" (활엽수) · "bush" (덤불) · "rock" (바위)
//                                    · 현실적인 나무 "realoak" (참나무) · "realbirch" (자작나무) · "realpine" (소나무) · "realbush" (덤불)
//                                      = 갈라지는 가지 + 나무껍질 · 잎 텍스쳐 (내장 에셋) · 가까우면 자세히 (~2400 삼각형) · 멀면 간단한 판 · 아주 멀면 8 방향에서 미리 그린 그림 한 장 (삼각형 2 개 · 내장 나무 · 덤불 · 바위 · 눕히지 않은 것만)
//                                    · 3D 모델 id (그 크기 · 색 · 텍스쳐를 본뜸) · 모델 파일 (.obj · .gltf · .glb · .stl · .ply)
//                                    · 개수 0 ~ 5000 · 같은 씨앗 = 늘 같은 자리 · 같은 종류로 또 부르면 다시 심음
//                                    · 심은 것은 보통 3D 모델 — id = <지형>_<종류>_<번호> (예: land_pine_3) · 기본 모델은 색이 조금씩 다름
//                                    · 심은 것은 면 오브젝트 (id_1 …) 를 따로 만들지 않음 — 면 색 · 텍스쳐는 같은 종류끼리 함께 씀 (메모리 절약 · 하나만 칠하려면 oje.setModel 로 따로 만든 모델을 씀)
//   tra.setPoliageMipmap("종류", 단계, "그림");   (0.10.2 · 준말 setPMM) 흩뿌린 종류의 텍스쳐가 멀어져 밉맵 단계 (1 = 가로세로 1/2 · 2 = 1/4 …) 이상이 되면 그 그림으로 그림 — 먼 그림 나무에도 · 종류 대신 프로젝트 그림 경로도 됨 · 같은 텍스쳐를 쓰는 다른 종류도 함께 바뀜
//                                    · 직접 만든 모델 (모델 파일 · 본뜬 모델) 을 심어도 기본 나무처럼 멀면 그림 나무 (임포스터) · 단계 바뀔 때 섞기 · GPU 묶음 그리기를 씀 (JDH_NOSCATLOD=1 = 끔)
//   tra.setPoliage("id", "모델", [최소, 최대 크기], 콜라이더, 최대 경사);   (준말 setP)   식물 종류 (지형과 상관없이) — 모델은 addScatter 와 같음 (기본 "pine" · "oak" … · 3D 모델 id · 모델 파일) · 콜라이더 0 ~ 4 (setScatterCollider 와 같음) · 최대 경사 (도) 보다 가파른 곳엔 안 심음
//   tra.setPoliagePoint([x, z], 평균 개수, 반지름, "id");   (준말 setPP)   그 둘레 (반지름 안) 에 식물을 심음 — 평균 개수는 절댓값 (정수 부분 + 남은 몫의 확률로 하나 더) · 그 자리를 덮는 지형에 심음 (지형마다 흩뿌리기 종류 "id" · scatterCount · clearScatter 그대로) · 서로 겹치지 않음 · 공터 · 동굴 구멍은 건너뜀
//   tra.setScatterRule("id", "종류", [y0, y1], [경사0, 경사1], [배율0, 배율1]);
//                                    세계 높이 · 경사 (도) 안에만 심고 크기는 배율 사이에서 고름 → 바로 다시 심음 (처음 = 높이 전부 · 경사 0 ~ 35 · 배율 0.8 ~ 1.2)
//   tra.setScatterCollider("id", "종류", 종류);   0 없음 · 1 단순화 (상자 하나 · 처음) · 2 약한 단순화 (높이별 상자 여러 개)
//                                    · 3 사실화 (볼록 껍질 · jook.setPolygon "hull") · 4 극사실화 (삼각형 그대로 · "mesh") — 모두 움직이지 않는 몸
//                                    · 현실적인 나무 (real…) 의 콜라이더는 줄기만 (잎 · 곁가지는 지나감)
//   tra.plant("id", "종류", [x, z]);        그 자리에 하나 더 (규칙과 상관없이 · 땅 높이에 맞춤)
//   tra.clearScatter("id", "종류");         그 종류를 모두 지움
//   tra.setSun(60, 2, 1, "");     해 — 각도 (0 = 동쪽 지평선 · 90 = 가장 높이 · 180 = 서쪽 · 180 ~ 360 = 지평선 아래 = 밤) · 원반 반지름 (0 ~ 45 도) · 빛 세기 (0 ~ 10) · 그림 (없어도 됨)
//                                하늘색 · 해 질 녘 붉은 지평선 · 해 쪽 빛 방향 · 밝기 · 안개색이 각도를 따라감 · tra.setSun(); = 해 없앰
//   tra.setMoon(250, 1.5, 0.3, "");   달 — 해와 같은 값 · 밤에 달 쪽 약한 빛 + 별 · tra.setMoon(); = 달 없앰
//   tra.setCloud("terra/cloud.png", 260, 30, 12);   구름층 — 그림 · 높이 (y) · 흐르는 방향 (각도 · 0 = +x · 90 = +z · 또는 [x, z]) · 빠르기 (단위/초) · 그림 한 장 = 카메라 위 높이의 3 배
//                                아래에서 보는 하늘 구름 · 지평선 쪽은 옅어짐 · 해 · 달이 있으면 낮 · 노을 · 밤을 따름 · 내장 그림 "terra/cloud.png" · tra.setCloud(); 또는 그림 "" = 구름 없앰 · 해가 있으면 구름 그림자가 땅에 드리움 (멀수록 옅어짐)
//   tra.setUltCloud(bit);          (준말 setUC)   1 = 구름을 부피가 있는 3D 안개 구름으로 · 0 = 납작한 구름 그림 (처음)
//                                햇빛이 속으로 스며들고 노을에 물듦 · 구름 위로 올라가 내려다볼 수도 있음 · 땅 그림자도 구름 모양 · tra.setCloud 를 안 했으면 높이 260 의 기본 구름
//       tra.setCloud("cloud.glb", 260, 30, 6);  tra.setUltCloud(1);   그림 자리에 3D 모델 (.glb · .gltf · .obj · .stl · .ply) 을 주면 그 모양의 구름 — 크기는 구름 높이에 맞춰짐 · 속이 닫힌 모델이 좋음
//   tra.setTerrainWater(1, 0.6);     지형 물 — fl.setMode "visual" 액체 (호수 · 바다) 가 jook 몸에 주는 힘 · 부력 몫 · 끌림 몫 (0 ~ 1 · 기본 0 0 = 힘 없음)
//   tra.setSea("sea", 0, "#2a6a80", 12);     큰 물 — 끝없는 바다 (id · 수면 높이 · 색 · 맑기 m (0 = 안 비침)) · 카메라를 따라가는 격자 · 물가 거품 · 물속 안개
//   tra.setLake("lake", [x, z], 높이, "#2a6a80", 12);     호수 — 그 점 아래 지형에서 수면보다 낮은 곳만 채움 (이어진 곳까지)
//   tra.setLakeLevel("lake", 높이);   호수 수면 높이를 바꾸고 다시 채움 (높이면 더 넓게 · 낮추면 줄어듦)
//   tra.refillLake("lake");   지금 지형으로 호수를 다시 채움 · tra.setLakeAuto(bit);   지형이 바뀌면 호수를 저절로 다시 채움 (처음 켬 · 0.1 초마다 한 번)
//     · 호수 가운데 땅이 수면보다 높아지면 물이 비고 로그에 알림 · Fluwery 액체가 바다 · 호수 수면 아래로 들어가면 큰 물에 섞여 사라짐 (빠르면 물보라)
//   tra.setWave("sea", 1.2, 30, 6, 0.6);     물결 · 파고 m (0 ~ 100) · 방향 (각도 또는 [x, z]) · 파도 빠르기 m/s (0 ~ 200 · 빠를수록 파장이 긺) · 거칠기 (0 ~ 1)
//   tra.waveAt("sea", [x, z])     그 점의 수면 높이 (float · 물결 포함)
//   tra.setSplash(1);     물 튀김 (기본 켬) — 몸이 들어갈 때 물보라 · jook 몸이 수면을 휘저은 자리에 흰 흔적 (tra.setQuality 0 물방울만 · 1 옅은 거품 · 2 부서진 거품 · 3 뿌연 물과 번지는 고리까지)
//   tra.setQuality(3);     바다 · 호수의 물빛 (0 ~ 3 · 기본 0) · 1 = 빛의 산란 (붉은빛부터 흡수 → 얕으면 옥색 · 깊으면 짙은 물색) · 2 = 거기에 수면의 빛 그물과 바닥의 빛 무늬 · 3 = 거기에 짙고 옅은 얼룩
//                         · 맑기 (setSea 마지막 값) 가 0 보다 커야 보임 · 2 · 3 의 무늬는 glm.setGL() 일 때만 (아니면 산란만) · 예: examples/shallows
//   tra.setWaterPattern("sea", 1, 2, 1);     빛 그물 · 세기 (0 ~ 3 · 0 = 없음) · 한 칸의 크기 m (0.1 ~ 200) · 바뀌는 빠르기 (0 ~ 20 · 0 = 멈춤) — 품질 2 이상에서
//   tra.isColSoaked("id")     (bit) 그 jook 몸이 바다 · 호수에 닿아 있으면 1 · Fluwery 물은 fl.isColSoaked("id")
//   tra.AutoMipMap(1);   (준말 AutoMM)     물 밉맵 자동 (가까운 물결은 자세히 · 먼 곳은 화면에서 너무 잘게 보이는 짧은 파부터 지움 · 기본 켬 · 0 = 모든 파를 끝까지)
//                                부력 1 = 잠긴 부피만큼 (가벼운 몸은 뜸) · 끌림 1 = 걸쭉하게 (나무 상자가 천천히 가라앉음) · 물결 · 튐 없이 둘만 · 모든 visual 액체에 같이
//   tra.clearArea("id", [x, z], 반지름);   공터 — 그 안의 흩뿌린 것 (모든 종류) 을 지우고 풀을 없앰 (가장자리 부드럽게) · 뒤에 addScatter · setScatterRule 로 다시 심어도 비워 둠 (plant 는 그대로 심음) · 집 · 길 · 마당 자리에
//
// ── 오브젝트로 깎기 (0.10.1) ──
//   tra.polyBrush("id", "오브젝트", "종류", [폭, 값], 부드러움, "곡선");
//                                obJector 3D 오브젝트 (상자 · 구 · setShape · 모델 무엇이든) 의 모양으로 지형을 바꿈 — 위에서 내려다본 발자국 안은 오브젝트 면에 맞추고 둘레는 비탈로 이음
//                                · "cut"   파기: 땅을 오브젝트 밑면까지 내림 (웅덩이 · 굴 입구 · 길 파기) — 값 = 더 깊이
//                                · "fill"  쌓기: 땅을 오브젝트 윗면까지 올림 (둔덕 · 둑 · 단) — 값 = 더 높이
//                                · "seat"  앉히기: 땅을 밑면에 꼭 맞춤 = 높은 쪽은 깎고 낮은 쪽은 쌓음 (산비탈 집터 · 기운 길 · 다리 끝) — 값 = 위아래로 옮김
//                                · "stamp" 찍기: 오브젝트 두께 × 값 만큼 땅에 더함 (음수 = 뺌 · 바위 자국 · 글자 · 무늬)
//                                · "set"   맞추기: 땅을 오브젝트 윗면에 꼭 맞춤 = 모자란 곳은 채우고 넘치는 곳은 깎음 (블럭 모양 그대로 땅 만들기 · 성벽 · 돌계단 · 평평한 마당) — 값 = 위아래로 옮김
//                                · 폭 = 둘레 비탈 폭 (세계 단위) · 부드러움 0 ~ 1 = 폭에 곱함 — 0 은 비탈 없이 직각 (계단 · 블록 모양) · 1 은 폭 전부를 곡선으로
//                                · 곡선 = 비탈 모양: "linear" 곧게 · "smooth" S 자 (위아래 둥글게) · "in" 가장자리 쪽이 완만 · "out" 바깥 쪽이 완만 · "round" 둥근 어깨
//                                · 발자국 안의 흩뿌린 것 (나무 · 바위) 은 지우고 · 비탈 위의 것은 땅을 따라 옮김 · 오브젝트는 그대로 남음 (필요 없으면 oje.removeObj)
//                                · 예) oje.setCube([x, y, z], [12, 0.2, 10], "pad", "#fff"); tra.polyBrush("land", "pad", "seat", [7, 0], 1, "smooth"); oje.removeObj("pad");
//
// ── 내장 에셋 (0.10.1) ──
//   그림 경로 자리에 "terra/<이름>.png" 를 쓰면 파일 없이 엔진이 만든 그림을 씀 (addLayer · addGrass · 모델 텍스쳐 등 그림을 받는 곳 어디나)
//   · 프로젝트에 같은 경로의 파일이 있으면 그 파일이 먼저 · 256 × 256 · 지형 그림은 이음매 없음
//   지형: grass (풀밭) · dirt (흙) · mud (진흙 · 자갈) · sand (모래 물결) · rock (금 · 이끼) · snow (눈) · gravel (자갈) · forest (낙엽 덮인 숲 바닥)
//   나무: bark (나무껍질) · birchbark (자작나무 껍질) · leaves (잎 묶음 · 투명) · birchleaves · needles (바늘잎)
//   풀: blade (풀잎 묶음 · 투명)
//   구조물: logs (가로 통나무 4 줄) · planks (세로 널빤지) · shingles (너와 지붕 · 이끼) · stone (막돌 + 회반죽) — 한 장 = 1.4 단위쯤 · 텍스쳐는 되풀이되지 않으므로 면을 칸으로 나눠 입힘 (mag.importFile("terra/logs.png") save as ("terra/logs.png"); 로 이름을 붙인 뒤 mag.setObjTexture("id_k", …) · 예제 cabin)
//   하늘: cloud (구름 · 투명 · tra.setCloud)
//   예: tra.addLayer("land", 1, "terra/grass.png", 6);
//
// ── 풀 (0.10.1) ──
//   tra.addGrass("id", 겹, "풀.png", 촘촘함, [키0, 키1]);   그 겹이 덮은 만큼 풀이 자람 · "" = 기본 풀잎 · 촘촘함 = 1 제곱 단위마다 포기 수 (0 ~ 50 · 0 = 뺌)
//   · 절벽 · 벽면에도 풀이 남: 포기 수는 위에서 본 넓이가 아니라 겉면 넓이로 셈 · 가파른 곳의 풀잎은 벽 바깥쪽으로 기울어 자람 (tra.paint 로 벽에 겹을 칠하면 됨)
//                                    · 풀 그림은 아래가 뿌리 · 투명한 곳은 비침 · 같은 겹으로 또 부르면 바꿈 (겹마다 하나 · 8 개까지)
//   tra.setGrassWind("id", [dx, dz], 세기);   바람 방향 · 세기 0 ~ 1 (0 = 멈춤)
//   tra.setGrassRange("id", 거리);          빽빽한 풀 거리 (처음 50) — 그 너머 GL 8 배 · 기본 그리기 3 배까지 멀수록 포기를 줄이고 넓게 그려 땅을 덮은 채 보임 (끝 15% 에서 사라짐 · 프레임 한도를 넘으면 빽빽한 거리가 저절로 줄어들고 · 남으면 끝까지 늘어남) · 풀이 자라는 겹의 땅은 풀잎 색 쪽으로 칠해짐 · 풀이 일정 이상 덮인 땅은 빽빽한 거리의 0.5 → 2 배 사이에서 점점 풀색으로 (멀리서도 풀밭)
//   tra.setGrassColor("id", 겹, "#색");      그 겹의 풀 전체 색 (곱하기 · "#ffffff" = 그림 그대로) · 땅 색도 따라감
//   tra.setGrassHeight("id", 겹, [키0, 키1]);  그 겹의 풀 키를 바꿈 (위치 단위 · 이미 난 풀도 바로)
//   tra.tintGrass("id", [x, z], 반지름, "#색", 세기);   그 자리 풀만 색 쪽으로 (세기 0 ~ 1 · 가장자리는 부드럽게 · "#ffffff" = 되돌림)
//   tra.scaleGrass("id", [x, z], 반지름, 배율);         그 자리 풀만 키 배율 쪽으로 (0 = 풀 없음 · 1 = 그대로 · 4 까지)
//   · 풀은 그리기만 (부딪히지 않음) · 한 화면에 GL 16000 포기 · 기본 그리기 3000 포기까지 (가까운 곳부터)
//
// ── 식 (값) ──
//   tra.heightAt("id", [x, z])    (float) 그 자리의 땅 높이 (세계 y · 지형 밖은 가장자리 값)
//   tra.slopeAt("id", [x, z])     (float) 그 자리의 경사 (도)
//   tra.scatterCount("id", "종류")   (int) 심은 개수
//
// ── 충돌 · 그리기 ──
//   · jook 의 상자 · 공 (setBox · setBall) 이 지형 위에 서고 굴러감 (지형은 움직이지 않는 몸) · wakppuBall (소프트바디 입자) · Fluwery (입자 액체) 도 지형 위에 멈추고 · SteamFunk 연기는 땅 아래 칸에 들어가지 않음
//   · 32 칸 조각마다 먼 곳은 성기게 (LOD) · 이음매는 치마로 가림 · 겹은 조각마다 한 장의 텍스쳐로 미리 섞어 그림 (가까울수록 선명)
//   · 기본 그리기 (소프트웨어) 에서는 지형을 먼저 그리고 언덕 뒤에 완전히 가린 모델은 그리지 않음 · glm.setGL() 이면 깊이 버퍼
//   · 화면 밖 · 1 픽셀보다 작은 모델은 그리지 않음 · 먼 나무 · 바위는 저절로 간단한 모양 · 가파른 곳은 세 방향에서 비춘 텍스쳐 (늘어나지 않음)
//   · 넓은 지형 · 나무 수천 그루는 glm.setGL() 을 권장함 (텍스쳐끼리 모아 한 번에 그림) — 예제 examples/mountain (3 km · 큰 산 · 나무 1 만 그루)
//   · 안개: oje.setExRender(n) — n 밖부터 배경색으로 흐려지고 2n 밖은 그리지 않음 (먼 산줄기가 겹겹이 옅어지고 빨라짐) — 예제 examples/forest (숲 산 · 호수 · 안개)
//
// ── Emulator 「지형 붓」 (편집 칸 · 실행 중) ──
//   · 「지형 붓」 체크 → 게임 화면을 왼쪽 단추로 끌면 올리기 · 내리기 · 평평하게 (누른 곳 높이) · 부드럽게 · 칠하기 (겹 번호)
//   · 「지형 저장」 = 프로젝트의 terrain 폴더에 <id>-height.png (16 비트) + (칠했으면) <id>-splat.png 를 쓰고
//     tra.setTerrain(…) · tra.setSplatMap(…) 줄을 클립보드에 복사함 → 코드의 setTerrainNoise / setTerrainFlat 줄을 바꾸어 붙여 넣음
//   · 스플랫 그림은 겹 1 ~ 4 만 담음 (겹 5 ~ 8 의 칠은 저장되지 않음)
//
// ── 동굴 (0.10.1 · 3D 칸을 파냄 · 땅 겉을 뚫으면 입구 · 벽 · 바닥 · 천장은 jook 충돌) ──
//   tra.addCave("지형", "동굴", 칸);            지형 안에 동굴 (칸 = 칸 크기 0.1 ~ 8 · 작을수록 매끈 · 같은 id 로 또 부르면 비움)
//   tra.addCave("", "동굴", 칸);                바위 월드: 지형 없이 어디나 바위 — 그 안을 파냄 (바깥 풍경과 섞지 않는 동굴 게임용)
//   tra.addRockCave("동굴", [가운데], [w, h, d], 칸);   바위 덩어리 하나 (상자 안만 바위 · 밖은 공기라 다른 장면과 섞을 수 있음)
//   tra.caveTunnel("동굴", [[x, y, z], …], 반지름, 거칠기);   점들을 잇는 굴 (거칠기 0 ~ 1 = 벽의 울퉁불퉁함)
//   tra.caveRoom("동굴", [x, y, z], [rx, ry, rz], 거칠기);    바닥이 평평한 방
//   tra.cavePiece("동굴", "종류", [x, y, z], [w, h, d], 돌림y);   조각: room hall tunnel shaft ramp dome box pillar (pillar = 메움)
//   tra.caveCarve("동굴", "오브젝트", "cut | fill", 부드러움);     obJector 오브젝트 모양 그대로 파기 / 메우기 (오브젝트는 남음 · fill 은 땅 위에도 바위를 덧붙임)
//   tra.caveSystem("동굴", [가운데], [w, h, d], 씨앗, [큰 방 수, 갈래 수], [굴 반지름 min, max]);
//                                    거대 동굴: 큰 방들을 구불구불한 굴로 잇고 고리 · 막다른 갈래 · 넓은 방엔 돌기둥 (첫 큰 방 = 가운데 · 같은 씨앗 = 같은 동굴)
//   tra.caveSpikes("동굴", 씨앗, 개수, [길이 min, max]);   종유석 (천장) · 석순 (바닥) · 서로 닿으면 돌기둥 (같은 씨앗 = 같은 자리)
//   tra.setCaveTexture("동굴", "wall | floor | ceiling", "그림", 반복);   면 방향별 텍스쳐 ("" = 색만)
//   tra.saveCave("동굴", "파일.cave", [lo], [hi]);   상자와 겹치는 조각만 파일로 (나눠 저장 · 같은 실행에서 loadCave 로 다시 읽을 수 있음)
//   tra.dropCave("동굴", [lo], [hi]);           상자와 겹치는 조각을 비움 (먼 구역 내려놓기 → 나중에 loadCave)
//   tra.loadCave("동굴", "terrain/동굴.cave");   저장한 동굴 불러오기 (파일에 든 조각은 파일 값으로)
//   tra.caveAt("동굴", [x, y, z])     → int    그 자리가 파낸 공기면 1
//   tra.cave.동굴.rooms               → list   큰 방 가운데 [[x, y, z], …] (caveSystem · caveRoom)
//   tra.cave.동굴.roomSizes           → list   큰 방 크기 [[rx, ry, rz], …]
//   tra.cave.동굴.roomCount           → int    큰 방 수
//   · 보이지 않는 동굴 조각 · 바위 뒤 물체는 그리지 않음 (동굴 안에서는 입구가 보일 때만 바깥 지형)
//   · 동굴 안을 어둡게 하고 횃불 · 손전등으로 밝히려면 optix (Use optix call opx;) 를 씀
//   · Emulator 편집 칸 「지형 붓」 의 「동굴 파기 · 메우기」 → 「지형 저장」 = <동굴>.cave + tra.loadCave 줄
//
// ── 예 ──
//   Use jawbreaker call jaw;
//   Use obJector call oje;
//   Use jook call jook;
//   Use Terra call tra;
//   run{
//       oje.setDisplay();
//       oje.setupObject();
//       oje.orbitCamera(0, 35, 90);
//       tra.setTerrainNoise([0, 5, 0], [80, 20, 80], "land", [128, 128], 7, 0.5);
//       tra.addLayer("land", 1, "terra/grass.png", 4);
//       tra.addLayer("land", 2, "terra/rock.png", 6);
//       tra.setLayerRule("land", 2, [-100, 100], [30, 90]);    // 가파른 곳 = 바위
//       oje.setSphere([0, 30, 0], [2, 2, 2], "ball", "#ff5d8f");
//       jook.setBall([0, 30, 0], 1, "ball", 0.2, true);
//       tra.addScatter("land", "pine", "realpine", 60, 1);
//       tra.setScatterRule("land", "pine", [-100, 100], [0, 30], [0.7, 1.3]);
//       tra.addGrass("land", 1, "", 6, [0.5, 1.1]);
//       tra.setGrassWind("land", [1, 0.4], 0.25);
//   }
```

## 부록 · optix

```jb
// optix — 빛 (obJector · DisPlayer 의 하위 · 읽기 전용 설명서 · 0.10.1)
// 점광 · 방향광 (손전등 · 스포트라이트) 과 그림자 광선. 3D · 일부는 2D 에서도 (「DisPlayer (2D) 에서」) · Lite 에는 없음.
//
// ── 사용 ───────────────────────────────
//   Use obJector call oje;
//   Use optix call opx;          (obJector 를 먼저 Use)
//
// ── 빛 ────────────────────────────────
//   opx.setLight([x, y, z], 세기, "#색");                     점광 — 사방으로 (세기 1 = 횃불 하나쯤 · 닿는 거리 ≈ 24 × √세기)
//   opx.setLight([x, y, z], 세기, "#색", [dx, dy, dz], 각도);   방향광 — 그 방향으로 원뿔 (각도 = 원뿔 전체 각 0 ~ 180 · 가장자리는 부드럽게)
//   opx.setLight([x, y, z], 세기, "#색", "id", 각도);           방향광 — 그 오브젝트 쪽을 겨눔 (오브젝트가 움직이면 따라감)
//   opx.clearLights();                                        빛 모두 지우기
//   · 빛은 한 장면에 64 개까지 · 부를 때마다 하나씩 더해짐
//   · 빛이 하나라도 있으면 동굴 (Terra) 안은 입구에서 멀수록 어두워짐 — 횃불 · 손전등으로 밝힘
//   · 예전 oje.setObjLight 는 레거시 (그대로 동작 · 새 코드는 opx.setLight)
//
// ── DisPlayer (2D) 에서 ────────────────
//   Use DisPlayer call dis;
//   Use optix call opx;          (2D 만 쓰면 obJector 는 필요 없음)
//   · 자리와 방향은 [x, y] · [dx, dy] — 화면 단위 (3D 장면에서는 그대로 [x, y, z])
//   opx.setLight([x, y], 세기, "#색");                   점 빛 (닿는 거리 = 300 × √세기) · 빛이 닿은 곳만 밝아지고 나머지 화면은 그대로 · 오브젝트에 가려지지 않음
//   opx.setLight([x, y], 세기, "#색", [dx, dy], 각도);    원뿔 빛 · 방향 자리에 "id" 를 넣으면 그 오브젝트를 따라 비춤
//   opx.setSpark([x, y], "#색", 반지름, 세기, 켜짐ms, 꺼짐ms);   불꽃 · 방향 불꽃은 [x, y] 뒤에 [dx, dy] (또는 "id"), 각도
//   opx.clearLights() · setObjGlow("id", 세기, true) · setObjBlend("id", true) · setBlendMode(방식, "id") · setBloom(true) · setObjAfI("id", true, 0.6, 0.4, 40) 도 2D 에서 동작
//   · UI 는 빛 · 블룸을 받지 않음
//   · 그 밖의 opx 명령 (재질 · 금속 · 그림자 · 반사 · 굴절 · 레이트레이싱 · HDR 등) 은 2D 장면에서 오류 없이 받기만 하고 아무 일도 하지 않음
//
// ── 그림자 광선 ─────────────────────────
//   opx.setRayTrace(true);        CPU 레이트레이싱 그림자 — 빛과 면 사이를 광선으로 확인해 가려진 곳은 그 빛을 받지 않음 (false = 끔 · 기본 끔)
//   opx.setPixeLight(true);      해 · 빛을 화소마다 계산 — 큰 면 한가운데의 빛 웅덩이 · 원뿔 경계가 또렷함 (GPU 그리기 glm.setGL · EXE · HTML · 기본 그리기는 그대로 · 그림자 광선을 켜면 빛은 꼭짓점 · false = 끔 · 기본 끔)
//   opx.setRealTransp("pool", true);   사실적 투명 — 지나온 두께만큼 색별로 흡수 (물 = 빨강부터) · 몸 색으로 산란 · 굴절 · 비스듬할수록 반사 (프레넬) · 한 몸 (유체 · 겹친 조각) 안의 경계 · 접합부 색 없음 (유리처럼 맑게 · 색은 두꺼운 곳만 옅게 · 기본 그리기 · GPU 그리기 glm.setGL · HTML (WebGL2) 모두 · false = 끔)
//                                    · 굴절 · 반사는 화면 공간 방식 (광선 따라가기를 화면의 깊이로) — 화면 밖이나 가려진 것은 비치지 않음 · 평평한 거울은 장면을 한 번 더 그려 비춤
//   opx.setRealTransRate(0.3);     사실적 투명의 비치는 정도 (1 = 유리처럼 · 기본 · 0 에 가까울수록 두께만큼 흡수 · 산란이 세져 불투명 — 꿀 등 · 모든 사실적 투명 물체에 같이 · 0 ~ 1)
//   opx.setObjRefract("lens", 1.5); 사실적 투명 물체의 굴절률 (1 = 안 꺾임 · 물 1.33 · 유리 1.5 · 다이아몬드 2.42 · 기본 1.4 · 1 ~ 3) — 앞면 · 뒷면에서 실제로 꺾이고 · 못 나가면 안에서 튕기고 (전반사) · 색마다 조금씩 다르게 꺾임 (가장자리 무지개)
//   opx.setRefraction(false, "lens"); 사실적 투명 물체의 빛 꺾임 켜기 · 끄기 (끄면 굴절률 1 처럼 곧게 지나감 · 투명 · 반사는 그대로) — id 를 "" 로 두면 전체에 적용 (물체마다 따로 정한 값도 지움) · 기본 켬
//                                   투명 물체의 알파 (oje.setObjAlpha) = 뿌연 정도: 낮을수록 맑고 선명 · 높을수록 흐리고 뿌옇게 (렌즈 예: 알파 12 = 선명 · 70 = 조금 흐림)
//   opx.setBloom(true);            블룸 — 밝은 곳이 둘레로 번져 빛나 보임 (GPU 그리기 · EXE · HTML · 기본 0)
//   opx.setGodRay(1);              빛줄기 — 창 · 나무 사이로 드는 햇빛이 공기 중에 보임 (0 = 끔 · 1 = 보통 · 클수록 짙게) · 해 그림자를 따라가므로 opx.setShadow 를 함께 켬 · GPU 그리기 · EXE · HTML
//   opx.setAO(true);               둘레 가림 — 구석 · 틈 · 맞닿은 곳이 어두워짐 (화면 공간 AO · GPU 그리기 EXE · 기본 0)
//   opx.setShadow(true);           해 그림자 — oje.setLight 방향 (빛이 오는 쪽) 의 그림자 지도로 물체 · 나무 · 지형 그림자가 드리움 (GPU 그리기 EXE · HTML · 기본 0 · 화면 앞 약 90 m · 가까운 곳은 더 촘촘한 지도)
//   opx.setShadowLevel(3);          해 그림자 품질 — 1 가까운 곳 · 먼 곳 두 장 (기본) · 2 거리별 세 장 (약 360 m 까지) · 3 거기에 번짐 (닿은 곳은 또렷하고 가리는 것이 멀수록 가장자리가 부드러움 · 아래 빛 그림자에도 적용) · opx.setShadow(true) 일 때 보임 · GPU 그리기 EXE · HTML
//   opx.setLightShadow(true);       optix 빛 그림자 — 화면에 닿는 점광 · 원뿔 빛 가운데 카메라에 가까운 4 개까지 그림자를 드리움 (빛은 화소마다 계산됨 · 둘레가 그대로면 지도를 다시 그리지 않음 · 빛을 감싼 전등 갓 같은 작은 물체 · 풀 · 불꽃 setSpark 은 빠짐 · GPU 그리기 EXE · HTML · setRayTrace 를 켜면 쓰지 않음 · 기본 0)
//
// 고퀄리티 3D (HDR · 현실적인 재질) — 부르지 않으면 화면은 예전 그대로 · GPU 그리기 (glm.setGL) EXE · HTML
//   opx.setQuality(2);             묶음 한 번에 — 0 끔 · 1 HDR + 부드러운 톤 · 2 = 1 + 화소마다 빛 · 해 그림자 · 둘레 가림 · 3 = 2 + 블룸 + 영화 톤 · 뒤에 아래 명령으로 하나씩 바꿀 수 있음
//   opx.setHDR(true);              3D 를 16 비트로 그려 1 을 넘는 밝기까지 셈한 뒤 끝에서 화면 색으로
//   opx.setExposure(1);            노출 (0 ~ 32) — 1 = 그대로 · 0 = 자동 (화면 밝기를 보고 눈처럼 천천히 맞춤) · HDR 일 때만
//   opx.setToneMap(1);             톤매핑 — 0 없음 · 1 부드럽게 (밝은 곳만 눌러 담음) · 2 영화 (대비 · 색이 진해짐) · HDR 일 때만
//   opx.setMaterial("id", 1, 0.3); 현실적인 재질 — 금속 0 ~ 1 · 거칠기 0 ~ 1 (0 = 매끈 · 1 = 무광) · setObjMetal 과 함께 부르면 마지막 것만
//   opx.setMaterialMap("id", "normal", "n.png");   재질 그림 — "normal" 요철 · "rough" 거칠기 · "metal" 금속 · "ao" 가림 · "glow" 발광 · "" = 뺌 (모델의 uv 에 맞춤 · 기본 그리기는 평균값으로)
//   opx.setEnvMap("sky.hdr");      환경 반사 — 재질 (setMaterial) 에 둘레 그림이 비침 · .hdr (실제 밝기) · png · jpg 파노라마 (가로 : 세로 = 2 : 1) · "" = 지금 하늘 · 배경색 (setQuality(2) 부터 자동) · opx.setEnvMap(); = 끔
//   opx.setReflectZone([0, 1, 0], [8, 3, 6], "room");   반사 구역 — 가운데에서 둘레를 한 번 찍어 이 상자 안의 재질에 비춤 (방 안 · 8 개까지 · 다시 부르면 다시 찍음)
//   opx.offReflectZone("room");    반사 구역 지움
//   glTF (.gltf · .glb) 는 금속 · 거칠기 · 노말 · 가림 · 발광 재질을 파일에서 읽음 (HDR 을 켰을 때 · 위 명령이 이김)
//   opx.setShader(false);           사실적 빛 켜기 · 끄기 (기본 1 = 켬 · 끄면 사실적 투명 · 굴절 · 금속 반사 · 거울 · 화소 빛 없이 보통 반투명 · 보통 색으로 · 빛과 불꽃은 그대로)
//   opx.isShader                    사실적 빛이 켜져 있으면 1 (bit)
//   opx.setObjMetal("ball", 0.9, "#e8b860");   금속 — 주변 (하늘 · 땅) 을 비추고 금속 색으로 물듦 + 해 반짝임 (반사율 0 ~ 1 · 0 = 끔 · 색 = 금 · 구리 · 은 …)
//   opx.setSpark([0, 1, 0], "#ffb040", 0.2, 1.5, 60, 900);   불꽃 — 화소마다 빛나는 동그라미 (색 더해 섞기) + 그동안 둘레를 비춤 (반지름 · 세기 · 켜지는 ms · 꺼지는 ms · 끝나면 저절로 사라짐)
//   opx.setSpark([0, 1, 0], [0, -1, 0], 60, "#ffb040", 0.2, 1.5, 60, 900);   방향 있는 불꽃 — [x, y, z] 뒤에 방향 [dx, dy, dz] 또는 "모델 id" + 원뿔 각 (도 · 전체) — opx.setLight 와 같음 · 그 방향의 3D 빛 원뿔 (가운데가 밝고 가장자리 · 끝으로 흐려짐) + 원뿔 빛
//   opx.setObjBlend("ghost", true);   오브젝트의 색을 뒤에 더해 섞음 (빛 · 불 · 유령처럼 뒤가 비침 · false = 보통)
//   opx.setBlendMode(2, "glass"); 섞기 방식 — 0 보통 · 1 더하기 · 2 곱하기 · 3 스크린 · 4 오버레이 · 5 빼기 · 6 색만 · 7 밝기만 · id 를 비우면 (또는 값 1개) 따로 정하지 않은 모든 3D 오브젝트 · setObjBlend(true) = 1
//   opx.setObjGlow("orb", 0.6, true);   오브젝트 겉면이 제 색으로 빛나고 그 자리에서 둘레를 비춤 (세기 = opx.setLight 와 같은 식 · 0 = 형광 (빛 · 그늘 없이 제 색 그대로 · 둘레는 비추지 않음) · -1 쪽으로 갈수록 형광이 줄어 -1 = 보통 물체 · 따라 움직임 · false = 끔)
//   opx.setObjAfI("id", true, 0.6, 0.4, 40);   잔상 — 움직이거나 돌거나 크기 · 동작이 바뀔 때 지나간 모습이 옅게 남음 (2D · 3D)
//                                값 = 켬, 진하기 (0 ~ 1), 남는 시간 (초 · 10 까지), 간격 (픽셀 · 정수 — 이만큼 움직일 때마다 하나 · 빨라도 사이가 같음 · 3D 는 화면에 보이는 픽셀 · 한꺼번에 64 개까지, 무거운 모델은 더 적게) · false 면 끔 · 멈추면 남은 것이 옅어지며 사라짐 · 액체 · 기체 · 말랑한 몸 · 지형은 안 남음 · cloneObj 하면 복제본도 켜짐
//   · 꼭짓점마다 빛 쪽으로 광선 하나 (화소마다 아님 · 반사 · 튕긴 빛 없음) — 그림자 경계는 꼭짓점 간격만큼 부드러움
//   · CPU 가 실제 3D 모양에 광선을 쏘는 그림자 — 하드웨어 레이트레이싱 (DXR · Vulkan RT · RTX) 은 쓰지 않음 · setShadow · setLightShadow 는 광선이 아닌 그림자 지도
//   · 가리는 것: 동굴 바위 · 지형 · 오브젝트 (움직이는 오브젝트도)
//   · 최적화: 움직이지 않는 오브젝트는 격자에 넣어 두고 결과를 저장 · 움직이는 오브젝트는 지나갈 범위를 미리 잡아 그 안을 지나는 광선만 매 프레임 다시 확인
//   · 첫 화면은 저장을 만드느라 느릴 수 있음
//
// ── 예 ────────────────────────────────
//   Use obJector call oje;
//   Use jook call jook;
//   Use Terra call tra;
//   Use optix call opx;
//   run{
//       oje.setDisplay();
//       oje.setupObject();
//       tra.addCave("", "deep", 0.5);
//       tra.caveRoom("deep", [0, 0, 0], [10, 5, 10], 0.3);
//       opx.setRayTrace(true);
//       opx.setLight([0, -2, 0], 1, "#ff9a3c");                         횃불
//       opx.setLight([-6, 0, -6], 2, "#dfe8ff", [1, -0.3, 1], 30);        손전등
//       oje.setCamera([-6, 0, -8], [0, -2, 0]);
//   }
```
