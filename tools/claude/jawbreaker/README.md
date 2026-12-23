# jawbreaker — Claude Code 플러그인 (JawBreaker 프로젝트 작성)

Claude 가 JawBreaker (JB) 프로젝트를 쓸 때 문법 · 명령어를 지어내지 않고, 사람처럼 여러 파일로 나눠 쓰고, 고칠 때마다 스스로 검사하고, 끝내기 전에 실제 화면을 보고 확인하게 하는 플러그인입니다. (0.3.0)

## 설치

```
/plugin install jawbreaker --marketplace yeongdukdaegae/JBH
```

`y` (마켓플레이스 추가) → 범위 고르기. 검사기 준비 · 클라우드 세션 · 설정은 [INSTALL.md](INSTALL.md).

## 하는 일

| | 누가 · 언제 | 무엇 |
|---|---|---|
| 규칙 | JB 프로젝트에서 일할 때 (`.jbs` 가 있는 폴더 · 그 아래 · 바로 아래 · JawBreaker 저장소 안) | 시스템 프롬프트에 규칙 (`rules/ko.md`): 문법 · **사람처럼 나누기** (기본 폴더 assets/ · codes/ · main 은 시작점 · codes/objects/ ui/ scenes/ world/ · 맨 위 lib/ · setup · sendto · public · Lib · BelongObj) · 끝내는 순서 |
| 고친 뒤 검사 | Claude 가 `.jb` · `.jbl` · `.jbs` 를 Edit / Write 한 뒤 | 그 파일 린트 + 프로젝트 엔진 검사 (`jawbreaker --check`) + 구조 (아무도 돌리지 않는 파일 · 큰 파일 · 혼자 다 하는 main) → 도구 결과 뒤에 · 상태 줄 `JB ✔` / `JB ✖` |
| `jb_api` | Claude | 명령어 · 값 이름 · 인자 형식 · 준말 (자동완성 표 = 엔진 검사기와 맞춰진 표) |
| `jb_docs` | Claude | 라이브러리 설명서 한 권 · 또는 찾는 낱말 둘레의 줄만 |
| `jb_outline` | Claude | 프로젝트 구조도 (파일마다 맨 위 설명 · setup / sendto / extends · Use 한 Lib · public · func · 오브젝트) + 나누기 조언 |
| `jb_example` | Claude | 돌아가는 예제 (`examples/`) — 목록 · 낱말이 든 줄 (예: `jook.setBox`) · 한 예제의 구조도와 코드 |
| `jb_run` | Claude | 화면 없이 실행해 정한 시각의 화면을 PNG 로 (최대 4 장) + print 로그 · 키 입력 흉내 (`"ms:키:d\|u,…"`) · 같은 씨 |
| `/jb-new 이름 [2d\|3d] [폴더] [--single]` | 사람 | **여러 파일로 나눈 뼈대** (`templates/2d` · `templates/3d` — 검사 통과 · 실행해 화면 확인함) · `--single` 은 한 파일 (`docs/ai/sample-*.jb`) |
| `/jb-check [폴더]` · `/jb-outline [폴더]` · `/jb-docs 라이브러리 [낱말]` · `/jb-run [폴더] [ms …]` | 사람 | 위 도구의 사람용 (찍은 그림은 `build/claude-shots/`) |
| `/jb-target [exe\|html\|apk\|lite]` | 사람 | 내보낼 대상 (설정 「내보낼 대상」 과 같음) — 린트가 그 대상에서 안 되는 것을 ✖: 서버 열기 · `spawn` · `Use cs` · `Use js` (EXE 만) · Lite 는 Locmitt · 하위 언어 · 사용자 라이브러리 (`.jbx`) 도 |
| `/jb-build [exe\|html\|apk] [폴더]` | 사람 | `jdh build` (jdh 가 있을 때 · Windows) |
| 그림 경로 | 고친 뒤 | `mag.importFile` · `importFolder` 의 경로가 없으면 ✖ (`terra/` 내장 그림은 뺌) · `codes/` 꼴에서 `assets/` 밖의 그림 · 소리는 ⚠ |
| 끝내기 전 확인 | 턴을 끝낼 때 (`classic.Stop`) | JB 코드를 고친 프로젝트에 ✖ 가 남았거나 `jb_run` 으로 화면을 보지 않았으면 **한 번** 되돌려 보냄 (설정 「끝내기 전 확인」 으로 끔) |
| 막기 | Edit / Write | `.jbx` (이진 라이브러리 묶음 → `jdh lib build`) · 프로젝트의 `build/` (만들어지는 곳) · `project.jbs` 에서 `main =` 이 빠지면 ⚠ |

### 뼈대 (2d) — 기본 폴더는 `assets/` · `codes/`

```
project.jbs                main = codes/main.jb
assets/images · sounds · fonts   그림 · 소리 · 글꼴 (빈 폴더로 만들어 둠 · 3d 는 models 도)
codes/main.jb              시작점: 화면 켜기 · public score · jaw.setup 으로 아래 셋
codes/objects/pad.jb       판 (← →)
codes/objects/ball.jb      공 (떨어지고 · 받았는지)
codes/ui/hud.jb            점수 글자 (score 가 바뀌면)
lib/rules.jbl              Lib id rules — caught · clampX  (엔진이 .jbl 을 맨 위 lib/ 에서만 찾음)
```

3d: `codes/main.jb` (화면 · 빛 · 카메라) · `codes/world/floor.jb` · `codes/objects/tower.jb` · `codes/objects/ball.jb` · `lib/build.jbl` (그림 + 물리를 같은 id 로).

### 린트 · 구조가 잡는 것

엔진 검사기가 잡는 실수에는 **고칠 방법** 을, 검사기는 통과하지만 실행 때 틀리는 것은 따로:
f-string · 엔진이 모르는 키 이름 · `[not [x]]` · 하위 라이브러리만 `Use` · 2D 와 3D 섞기 · 화면 무한 반복에 `waitF` 없음 · 없는 명령어 (비슷한 이름 · 준말) · 아무도 돌리지 않는 `.jb` · `Lib id` 없는 `.jbl` · `lib/` 밖의 `.jbl` · `codes/` 꼴인데 밖에 둔 `.jb`.
규칙은 엔진 0.10.2 의 실제 동작에 맞췄습니다 (`int n = 0;` · `if (…)` · `+=` · `double` 은 맞는 코드). `examples/` 전체에서 린트 오탐 0 · 구조 오탐 0 (나누기 조언만).

## 준비

- **JawBreaker 저장소** — 설명서 · 자동완성 표 · 한 파일 뼈대를 여기서 읽습니다. 저장소 안에서 일하거나 플러그인을 저장소의 `tools/claude/jawbreaker` 에서 불러오면 저절로 찾고, 아니면 `JB_HOME=저장소 경로`.
- **검사기** — `JB_CHECKER` → `$JB_HOME/runtime/jawbreaker` → PATH 의 `jawbreaker` → PATH 의 `jdh` (`jdh check`).
- **실행기 (jb_run)** — `JB_RUNNER` → 위와 같음 (단 `jdh` 는 안 됨: C 실행기가 필요). 화면이 없는 곳 (클라우드 · SSH) 에서는 `SDL_VIDEODRIVER=offscreen` 으로 돌림.
  리눅스 · 맥: SDL2 개발 파일 (`sudo apt install libsdl2-dev`) 을 깐 뒤 `make -C runtime`.
- `JB_DOC_LANG` — 설명서 · 자동완성 표 언어 (`ko` 기본 · `en` `ja` `zh-CN` `zh-TW`).

## 쓰기 · 시험

```
claude --plugin-dir tools/claude/jawbreaker
claude plugin validate tools/claude/jawbreaker
claude plugin test tools/claude/jawbreaker
```

## 파일

```
hooks/register.ts   잇기만 (명령 · 도구 · 훅)
hooks/env.ts        바깥: 저장소 · 검사기 · 프로젝트 찾기
hooks/lint.ts       한 파일 린트 (순수)
hooks/structure.ts  파일 사이 구조 · 나누기 조언 (순수)
hooks/report.ts     고친 뒤 · /jb-check · 구조도의 글
hooks/tools.ts      도구 · 명령의 몸 (설명서 · 표 · 실행 · 뼈대)
rules/ko.md         규칙
templates/2d · 3d   /jb-new 뼈대
tests/              claude plugin test
```
