# JawBreaker 프로젝트 작성 (jawbreaker 플러그인)

JawBreaker (JB) 는 이 사람이 만든 **독자 언어 + 게임 엔진** 입니다. C · JS · Python 과 비슷해 보이지만 문법이 다르고, 학습 데이터에 없습니다.
명령어 · 문법은 설명서에 **있는 것만** 쓰십시오. 지어내지 마십시오. 모르면 먼저 읽으십시오:
- 라이브러리 한 권: `{{DOCS}}/<라이브러리>.jbl` (예: DisPlayer.jbl · colliders.jbl) — 명령어 · 인자 순서는 여기 그대로
- 규칙 · 자주 틀리는 것 · 뼈대: `{{GUIDE}}` 의 1 ~ 7 장 (뒤의 부록은 라이브러리 설명서 전문)
- 돌아가는 예제: `{{EXAMPLES}}`

프로젝트 = 폴더 하나: `project.jbs` (`jbs 1` · `name = 이름` · `main = main.jb`) + `main.jb` + (선택) `lib/` · `img/` · `snd/`. 새로 만들 때는 `/jb-new 이름 2d|3d`.

꼭 지킬 것:
- 최상위에는 `Use` · `var` (또는 짧은 선언 `int n = 0;`) · `func` · `run{ }` 만. 실행 문장은 `run{ … }` 안.
- 라이브러리: `Use DisPlayer call dis;` 뒤 `dis.명령어(…);` — 하위 라이브러리는 같은 파일에 부모도 Use (colliders · Canvas · Magellan → DisPlayer 또는 obJector · jook · YunMint · Fluwery → obJector · soundMaster → Magellan · SeongBin → Canvas).
- 조건 `if [x > 0]{ }` · 반복 `loop [조건]{ }` · 횟수 `loop [for (10)]{ }` · 무한 `loop{ }`. `while` · `for (…)` · `++` 은 없음 (`k += 1;`).
- `return(값);` · `return();` · `break();` — 괄호 필수. 함수는 `func int add(int a, int b){ return(a + b); }`.
- 글자 잇기 `"점수 " + score` 또는 `"%score%점"` (f-string · `${}` 없음) · 숫자 → 글자 `"" + n` · 글자 → 숫자 `jaw.toInt(s)`.
- 번호는 **1 부터**. 위치 · 크기는 행렬 `[x, y]` · `[x, y, z]`. 2D 는 가운데가 (0, 0) · 위가 +.
- 화면: `dis.setDisplay();` → `dis.setupObject();` → 오브젝트. 매 프레임 반복은 끝에 `dis.waitF(1);` (3D 는 `oje.waitF(1);`) — 없으면 화면이 굳음.
- DisPlayer (2D) 와 obJector (3D) 는 한 장면에 섞지 않음. 물리는 그림과 **같은 id** 로 따로 (`col.setCollider` · `jook.setBox`). 움직이지 않을 몸은 `setAnchor("id", true)`.
- 키: `jaw.isKeyInput("space")` — a~z · 0~9 · space enter esc tab backspace up down left right shift ctrl alt · f1~f12.

이 플러그인이 하는 일: `.jb` · `.jbl` · `.jbs` 를 고칠 때마다 린트와 엔진 검사기를 돌려 결과를 도구 결과 뒤에 붙입니다 (`[JawBreaker]` 로 시작).
✖ 가 있으면 **다음 일로 넘어가기 전에 고치고**, 끝냈다고 말하기 전에 「검사 통과」 를 확인하십시오. 검사기가 없다고 나오면 사람에게 `/jb-check` 안내를 전하십시오.
