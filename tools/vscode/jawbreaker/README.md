# JawBreaker for VS Code

JawBreaker (`.jb` · `.jbl` · `.jbs`) 를 VS Code 에서 씁니다. 명령어 표 · 설명서 · 검사기는 JawBreaker Dev. 와 같은 것을 씁니다.

## 하는 일

| 기능 | 내용 |
|---|---|
| **색칠** | **Dev. 와 같은 색** (키워드 분홍 · 형식 민트 · 문자열 노랑 · 숫자 보라 · 주석 회색 — 어떤 테마에서도 JB 파일에만) · 색 테마 「JawBreaker Dev」 · 「Dev Dark」 · 「Dev Light」 · 칠하는 것: 키워드 · 형식 · 문자열 (`%변수%` 끼워 넣기) · 숫자 · `#rrggbb` · 주석 · `Use 라이브러리 call 별칭` · `obj.id.값` · `별칭.명령어(…)` |
| **자동완성** | `별칭.` → 그 라이브러리의 명령어 · 값 (인자 자리까지 스니펫 · 준말 포함) · 프로젝트 `lib/*.jbl` 의 함수 · `obj.` → 프로젝트의 오브젝트 id · `obj.id.` → `Xpos` · `Position` … · `Use ` → 라이브러리 이름 · 그 밖 → 문장 틀 (`if` · `loop` · `loop for` …) · 형식 · 별칭 |
| **설명 (hover)** | 명령어 위에 마우스 → 꼴 · 한 줄 설명 · **설명서의 그 대목** + 설명서로 가는 링크 |
| **치는 동안 린트** | 다른 언어 문법 (`while` · `for (…)` · `++` · `return x;` · f-string …) · 없는 명령어 (비슷한 이름 제안) · 엔진이 모르는 키 이름 · 부모 없이 하위 라이브러리만 `Use` · 2D · 3D 섞기 · `waitF` 없는 화면 반복 · 없는 그림 경로 · 대상 (EXE · HTML · APK · Lite) 에서 안 되는 기능 |
| **저장할 때 엔진 검사** | 프로젝트에 `jawbreaker --check` (또는 `jdh check`) → 오류를 그 파일 · 그 줄에 · 상태 줄 `JB ✔` / `JB ✖` |
| **구조 알림** | 아무도 돌리지 않는 파일 · `lib/` 밖의 `.jbl` · 200 줄 넘는 파일 · 혼자 다 하는 `main` |
| **개요 · 링크 · 이동** | 개요 (Use · Lib · func · public · run · 오브젝트) · `setup("…")` · `sendto` · `importFile` 경로를 눌러 열기 · `rl.caught` → `lib/rules.jbl` 의 그 함수 · `Use rules` → 그 파일 · 내장 명령어 → 설명서의 그 줄 |
| **명령** | 실행 (F5) · 검사 (Ctrl+Shift+B) · 새 프로젝트 (2D · 3D 여러 파일 뼈대: `codes/` · `assets/` · `lib/`) · 설명서 열기 · 프로젝트 구조 보기 · 내보낼 대상 · 만들기 (`jdh build`) |

린트 · 구조 · 대상 규칙은 Claude Code 플러그인 (`tools/claude/jawbreaker`) 과 **같은 코드** 입니다 (`npm run sync` 가 복사).

## 준비

- **검사기 · 실행기** — 없으면 색칠 · 자동완성 · 설명 · 린트만 됩니다.
  - Windows: JawBreaker Dev. (JDH) 설치 → `jdh` 를 씀
  - 리눅스 · 맥: SDL2 개발 파일 (`sudo apt install libsdl2-dev` · `brew install sdl2`) → 저장소에서 `make -C runtime`
  - 저절로 찾는 순서: 설정 `jawbreaker.checkerPath` → `<home>/runtime/jawbreaker` → PATH 의 `jawbreaker` → PATH 의 `jdh`
- **설명서 · 명령어 표** — 확장에 들어 있습니다. JawBreaker 저장소를 열었거나 `jawbreaker.home` (또는 `JB_HOME`) 을 정하면 저장소의 것 (판이 늘 맞음) 을 씁니다.

## 설정

| 설정 | 기본 | 뜻 |
|---|---|---|
| `jawbreaker.home` | (비움) | JawBreaker 저장소 · JDH 폴더 |
| `jawbreaker.checkerPath` | (비움) | 검사기 (`jawbreaker` 실행기 · `jdh`) |
| `jawbreaker.docLanguage` | auto | 설명서 언어 (ko · en · ja · zh-CN · zh-TW) |
| `jawbreaker.target` | exe | 내보낼 대상 (exe · html · apk · lite) |
| `jawbreaker.checkOnSave` · `lintOnType` · `structureHints` | 켬 | 저장할 때 검사 · 치는 동안 린트 · 구조 알림 |

## 만들기 · 설치

저장소의 `tools/vscode/jawbreaker` 에서:

```
npm install
npm test          # 컴파일 + 시험 (가짜 vscode · 진짜 명령어 표 · 검사기가 있으면 진짜 검사)
npm run package   # sync (명령어 표 · 설명서 · 공유 린트 · 뼈대) + 컴파일 → jawbreaker-0.1.0.vsix
code --install-extension jawbreaker-0.1.0.vsix
```

또는 VS Code 의 확장 보기 → `⋯` → **VSIX 에서 설치…**
