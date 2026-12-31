# Jawbreaker IDE 가이드 — 0.10.14 (바이브코딩용)

> 이 파일은 AI 코딩 도구 (Claude · ChatGPT · Cursor 등) 에게 그대로 붙여 넣으라고 만든 설명서입니다.
> 앞부분 (1 ~ 7) 은 규칙 · 자주 틀리는 점 · 뼈대 예제이고, 뒷부분 (부록) 은 JawBreaker Dev. 에 들어 있는 내장 설명서 전문입니다.
> 길면 앞부분 + 쓰려는 라이브러리의 부록만 붙여 넣어도 됩니다.
> 기준: JDH 0.10.14 · 원본: `editor/native/docs/ko/*.jbl` (`python3 tools/genguide.py` 로 다시 만듦 · 사이트용은 `python3 tools/gensite.py`)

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
| 값 바꾸기 | `k = k + 1;` · `k += 1;` (`-=` `*=` `/=` · 0.10.0b) · 한 문장으로만 `k++;` `k--;` (0.10.10) | `print(k++);` · `a = k++;` |
| 반복 탈출 · 처음으로 | `break();` · `return();` | `break;` · `continue;` |
| 함수 | `func hit(int dmg){ … }` · `func int add(int a, int b){ returnVal(a + b); }` | `function` · `def` · `return a;` |
| 값 돌려주기 | `returnVal(값);` (`return(값);` 도 됨) | `return 값;` |
| 실행 코드 | 반드시 `run{ … }` 안 | 최상위에 문장 쓰기 |
| 최상위에 올 수 있는 것 | `Use` · `var` · `func` · `run` · `Type` 만 | |
| 문자열 잇기 | `"점수 " + score` · `"Lv." lv` (붙여 쓰기) · `"%score%점"` (끼워 넣기) | `f"…"` · `` `${}` `` |
| 숫자 → 문자열 | `"" + n` | `str(n)` · `toString()` |
| 문자열 → 숫자 | `jaw.toInt(s)` · `jaw.toFloat(s)` | `parseInt` |
| 번호 | **1 부터** (리스트 · 행렬 · 글자) | 0 부터 |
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
2. **`while` · `for (…)` 를 씀** — 없음. `loop [조건]{ }` · 횟수만큼은 `loop [for (10)]{ }` · 카운터는 `k += 1;` 또는 `k++;`.
3. **화면을 쓰기 전에 켜지 않음** — 순서: `setDisplay();` → (`setResol(720);`) → `setupObject();` → 오브젝트 만들기.
4. **매 프레임 반복에 `waitF(1)` 을 빼먹음** — `loop{ … dis.waitF(1); }` 가 아니면 화면이 굳습니다.
5. **하위 라이브러리만 Use** — 하위 라이브러리는 같은 파일에 부모도 `Use` 해야 함:
   `colliders` · `Canvas` · `Magellan` → `DisPlayer` (또는 `obJector`) / `soundMaster` → `Magellan` / `mozzarella` → `soundMaster` / `SeongBin` → `Canvas` /
   `jook` · `YunMint` → `obJector` / `Fluwery` · `Terra` → `obJector` 와 `jook` / `wakppuBall` · `SteamFunk` · `optix` → `DisPlayer` 또는 `obJector` / `KefRame` → `wakppuBall`.
6. **2D 와 3D 를 한 장면에 섞음** — `DisPlayer` (2D) 와 `obJector` (3D) 는 같은 장면에서 같이 못 씀. 3D (`obJector`) 에서 만든 2D 오브젝트 (`oje.setText` · `oje.setObject`) 는 **화면에 고정된 UI** 입니다. 2D 화면 안에 3D 장면을 보이려면 `can.setPIPScene` (0.10.4).
7. **3D 크기를 반지름으로 줌** — `oje.setSphere([x, y, z], [지름x, 지름y, 지름z], "id", 색)` 은 **지름 행렬**, `jook.setBall([x, y, z], 반지름, "id", 탄성, 중력)` 은 **반지름 숫자**. 명령마다 부록의 인자 순서를 그대로 따르십시오.
8. **그림 오브젝트만 만들고 물리를 기대함** — 물리는 따로: 2D `col.setCollider(…)` · 3D `jook.setBox(…)` / `jook.setBall(…)` 를 **같은 id** 로.
9. **바닥이 떨어짐** — 움직이지 않을 몸은 `col.setAnchor("id", true);` · `jook.setAnchor("id", true);` (중력 false 로 만들어도 밀리면 움직임).
10. **식 안의 함수에서 기다림** — 값을 돌려주는 함수를 식 안에서 부르면 끝까지 한 번에 실행되므로 그 안에서 `wait` · `waitF` · `… for ms` · `sendto` 를 못 씀.
11. **리스트에 행렬 · 리스트를 넣음** — `list` 는 숫자 · 문자열만. 섞으려면 `compound` (`[1, "a", [2, 3]]` 은 compound).
12. **없는 키 이름** — `isKeyInput` 은 `"a"`~`"z"` · `"0"`~`"9"` · `"space"` `"enter"` `"esc"` `"tab"` `"backspace"` `"up"` `"down"` `"left"` `"right"` `"shift"` `"ctrl"` `"alt"`.
13. **문자열 안 `%`** — `"%이름%"` 은 변수로 바뀜. 글자 `%` 는 `%%`.
14. **각도 단위** — `sin` · `cos` · 회전은 **도**. 라디안은 `sinRad` 처럼 끝에 `Rad`.
15. **좌표계** — 2D: 화면 가운데가 (0, 0) · 오른쪽 · **위쪽이 +** · 단위 = `setResol(n)` 이면 짧은 쪽이 n. 3D: y 가 위.
16. **시범적 기능** — 패치노트에 「(시범적 기능)」 이라고 적힌 것 (예: `jook.groupizeObj` · `jook.obj.id.isTouched`) 은 Dev. 설정 「중요 설정」 의 「시범적 기능」 을 켜야 검사를 통과함.
17. **JawBreaker Lite (웹 판)** 에서는 서버 (`Zerver`) · `Locmitt` · 사용자 라이브러리 (`.jbx`) · Python · C 하위 언어가 안 됨. `optix` · `Terra` · `KefRame` · `mozzarella` 도 없고 `glm.setGL` 은 무시됨.
18. **GPU 그리기 없이 GPU 효과를 씀** — `opx.setQuality` · `opx.setMaterial` · `opx.setShadow` · `opx.setGodRay` · `opx.setWaterRay` · `oje.setFocus` · `oje.setMotionBlur` · `oje.setShader` 는 `Use GLManager call glm;` 과 `glm.setGL();` 이 있어야 보임.
19. **빛을 아래에서 비춤** — `oje.setLight([x, y, z], 세기)` 는 빛이 **오는 쪽**. y 를 양수로.
20. **동작 · 뼈 이름을 지어냄** — `"Run"` · `"Head"` · `"Hand_R"` 은 모델 파일 안의 이름이지 정해진 낱말이 아님. 사용자에게 이름을 묻거나, 틀린 이름을 한 번 쓰면 오류에 파일의 동작 (뼈) 이름이 모두 나옴.
21. **동작을 매 프레임 다시 틂** — `oje.playModelAnim` 은 동작이 바뀔 때만 부름.
22. **옮겨진 명령** — `dis.setPIPScene` 은 0.10.7 부터 오류. `can.setPIPScene` · `can.offPIPScene`.
23. **허락 없이 컴퓨터를 조종함** — `jaw.compClick` · `jaw.compHold` · `jaw.moveCs` 는 먼저 `jaw.getInputPermit();` 을 부르고 `jaw.hasInputPermit` 이 1 이어야 함. EXE 에서만.
24. **값 안에 `++` 를 씀** — `i++;` 는 한 문장으로만. `print(i++);` · `x = i++;` · `list[i++]` 는 오류.
25. **없는 파일을 씀** — 사용자가 가진 파일이 아니면 `mag.importFile("jump.wav")` 를 쓰지 말 것. 그림은 도형으로, 소리는 `moz.playNote` 로. 내용이 확장자와 다른 파일 (이름만 `.png` 인 프로그램 등) 은 열지 않음.
26. **1인칭 시점을 커서 위치로 만듦** — `can.lockMouse(true);` 뒤에 매 프레임 `can.MoveX` · `can.MoveY` 를 더할 것. Esc 로 놓고 클릭으로 다시 잡는 것은 이미 들어 있음. 브라우저에서는 처음에 한 번 클릭해야 잡힘.
27. **게임패드만 받음** — 없는 사람도 있으니 키보드에 더할 것: `jaw.isKeyInput("d") - jaw.isKeyInput("a") + jaw.pad.LX`. 버튼 이름은 `a b x y lb rb lt rt up down left right start back ls rs` 만.
28. **복제본을 손으로 다룸** — `dis.cloneObj("coin", "coin.%count%");` 가 번호를 붙이고, `run belongObj("coin") isCloned { … }` 이 복제본마다 하나씩 돎. 그 안에서는 id 없이 `obj.Xpos`, 명령에는 id `"&"` (`dis.removeObj("&");`) 가 그 복제본. 원본에서는 돌지 않음.
29. **부르는 run 에 인자를 줌** — `run call hit loadedAtStart { … }` 은 `hit();` 로만 부름 (인자 · 반환값 없음). 값은 `var public` 으로 주고받거나 `func` 를 쓸 것.
30. **동영상 시간** — 끝 시각 0 = 끝까지. 먼저 `mag.importFile("a.mp4") save as ("v");`. 리눅스 · macOS 는 ffmpeg 가 있어야 함.

---

## 4. 뼈대 예제 — 2D (DisPlayer + colliders)

이 그대로 `main.jb` 에 넣으면 돌아갑니다 (0.10.13 으로 검사함).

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

### 1인칭 시점 (0.10.13)

WASD 나 왼쪽 스틱 = 걷기 · 마우스 = 둘러보기 · Esc = 마우스 놓기 (클릭 = 다시 잡기).

```jb
Use jawbreaker call jaw;
Use obJector call oje;
Use Canvas call can;
Use GLManager call glm;

run{
    float x = 0;
    float z = 6;
    float yaw = 0;
    float pitch = 0;
    float ax = 0;
    float az = 0;
    glm.setGL();
    oje.setDisplay();
    oje.setupObject();
    oje.setDisplayColor("#8fb4d8");
    oje.setLight([-0.5, 0.9, 0.6], 0.9);
    oje.setCube([0, -0.1, 0], [40, 0.2, 40], "floor", "#6f8f5a");
    oje.setCube([0, 1, 0], [1, 2, 1], "pillar", "#e0a040");
    can.lockMouse(true);
    loop{
        yaw += can.MoveX * 0.14;
        pitch = max(-80, min(80, pitch + can.MoveY * 0.14));
        ax = jaw.isKeyInput("d") - jaw.isKeyInput("a") + jaw.pad.LX;
        az = jaw.isKeyInput("w") - jaw.isKeyInput("s") + jaw.pad.LY;
        x += (cos(yaw) * ax + sin(yaw) * az) * 0.06;
        z += (sin(yaw) * ax - cos(yaw) * az) * 0.06;
        oje.setCamera([x, 1.6, z], [x + sin(yaw) * cos(pitch), 1.6 + sin(pitch), z - cos(yaw) * cos(pitch)]);
        oje.waitF(1);
    }
}
```

### 파일 없이 소리 내기 · 복제본

`moz.playNote("스피커", 음 1 ~ 7, 옥타브, 악기, 초, 세기 0 ~ 1);`. 악기 1 = 피아노 · 14 = 오르골 · 나머지는 부록 mozzarella.

```jb
Use jawbreaker call jaw;
Use DisPlayer call dis;
Use Magellan call mag;
Use soundMaster call sou;
Use mozzarella call moz;

run{
    int i = 0;
    dis.setDisplay();
    dis.setResol(720);
    dis.setupObject();
    dis.setDisplayColor("#1e2230");
    sou.setSpeaker("band");
    dis.setObject([0, 0], "coin", [60, 60], "#ffd34a");
    loop [for (5)]{
        i++;
        dis.cloneObj("coin", "coin.%count%");
        moz.playNote("band", i, 5, 14, 0.4, 0.8);
        wait(200);
    }
    loop{
        dis.waitF(1);
    }
}

run belongObj("coin") isCloned {
    float speed = 3 + random(1, 5);
    loop{
        obj.Xpos += speed;
        if [abs(obj.Xpos) > 500]{ speed = 0 - speed; }
        dis.waitF(1);
    }
}
```

---

## 6. 내장 라이브러리 한눈에

| 라이브러리 | Use 줄 (별칭은 자유) | 하는 일 | 부모 |
|---|---|---|---|
| jawbreaker | `Use jawbreaker call jaw;` | 기본 · 문법 · 수학 · 문자열 · JSON · 시간 · 키 입력 | — |
| DisPlayer | `Use DisPlayer call dis;` | 2D 화면 · 오브젝트 · 글자 · 이동 | — |
| obJector | `Use obJector call oje;` | 3D 화면 · 큐브 · 구 · 모델 (.obj · 뼈가 든 glTF · STL · PLY) · 빛 · 카메라 · 화면 효과 | — (DisPlayer 의 형제) |
| colliders | `Use colliders call col;` | 2D 물리 · 충돌 · 속도 · 중력 · 머티리얼 | DisPlayer |
| Canvas | `Use Canvas call can;` | 마우스 · 터치 · 버튼 · 장면 | DisPlayer / obJector |
| Magellan | `Use Magellan call mag;` | 그림 · 텍스쳐 · 소리 · 모델 파일 불러오기 | DisPlayer / obJector |
| soundMaster | `Use soundMaster call sou;` | 스피커 · 효과음 · 공간 음향 | Magellan |
| mozzarella | `Use mozzarella call moz;` | 악기 소리 (파일 없이 음 연주) | soundMaster |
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
| Locmitt | `Use Locmitt call lm;` | 같이 하기 (LAN · 코드) | — |
| KefRame | `Use KefRame call kef;` | 키프레임 · 애니메이션 · 뼈 (0.9.8) | wakppuBall |
| PageJaw | `Use PageJaw call pj;` | 스크롤 웹페이지 (0.10.0a) | — |

---

## 7. 최근 판에서 생긴 것 (0.9.6 ~ 0.10.14 · 전부는 패치노트)

- **0.10.14**: 오류 잡기 `try { … } catch (e) { … }` (저장 실패 등 · `e` = 오류 글) · 나누기는 언제나 소수 `9 / 2` = 4.5, `int k = 9 / 2;` 만 4 (몫 = `floor(9 / 2)`) · 조건을 값으로 `hit([p] or [q]);` `var bit call z = [a] and not [b];` · 라이브러리의 리스트 `zz.items.length` · `zz.items.find(값)` · `oje.setObjColor("box", "#색")` 은 큐브의 모든 면 · 간접광 `opx.setIndirect(1);` (튄 빛이 둘레를 그 색으로 물들임 · 0 = 끔 · 하늘빛은 트인 곳으로만 들어와 막힌 방은 어두워지므로 창 · 전등 (`opx.setLight`) 을 둠) · 우클릭 `can.ScreenRightClicked` · `can.obj.id.IsButtonRightClicked`
- **0.10.13**: 함수처럼 부르는 run `run call hit loadedAtStart { … }` — 그 파일을 `jaw.setup` 하지 않아도 켜질 때 불러와 둠 · 어느 파일에서나 `hit();` 또는 `jaw.runLoaded("hit");` · 끝날 때까지 기다림 · 매개변수 · 반환값 없음 (`var public` 으로 주고받음) · 이름은 프로젝트에서 하나 · 안개 속 레이저 `opx.setLaser("id", [x, y, z], [dx, dy, dz], 1, "#ff3040", 0.05);` (방향 자리에 오브젝트 id = 겨눔 · 유리 (setRealTransp) 에서 꺾임 · 무지개 · 3D) · `opx.offLaser("id");` · `opx.setAirFog(1, "#ffffff");` · 레이저의 넓은 빛 = `opx.setLaser(…, 굵기, [가로, 세로]);` (도) · 물속 빛기둥 `opx.setWaterRay(1);` (카메라가 물속 · GPU 그리기 · HTML) · 슬라이더 `can.setSlider([x, y], [w, h], "id", 최소, 최대, 처음 값, "#4aa3ff");` 값 `can.slider.id.value` · `held` · `done` · 1인칭 마우스 `can.lockMouse(true);` 와 `can.MoveX` · `can.MoveY` · `can.MouseLocked` · 파일 없이 음 연주 `moz.playNote("스피커", 1, 4, 1, 0.5, 0.7);` · 내 소리를 악기로 `moz.setAsVInst("파일", 옥타브, 음, 번호);` (번호 15 ~ 999, 옥타브 · 음 = 녹음된 높이) · `project.jbs` 의 `hide_directory = 0` = 만든 프로그램의 오류에 파일 이름을 보임 (기본은 숨김)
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

예제 프로젝트: 저장소 `examples/` (fps · mozzarella · laser · undersea · walker · shallows · materials · station · arcade · jook · slingshot · fluwery · steamfunk · wakppuBall · yunmint · octahedron · chat-* …).

---

# 부록 — 내장 설명서 전문 (한국어 · JawBreaker Dev. 와 같음)

