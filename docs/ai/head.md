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
@@A@@
```

## 5. 뼈대 예제 — 3D (obJector + jook + GLManager)

```jb
@@B@@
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

