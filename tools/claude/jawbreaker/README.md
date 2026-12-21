# jawbreaker — Claude Code 플러그인 (JawBreaker 게임 프로젝트 작성)

Claude 가 JawBreaker (JB) 게임 프로젝트를 쓸 때 문법을 지어내지 않고, 고칠 때마다 스스로 검사해 고치게 하는 플러그인입니다. (1 단계 · 0.1.0)

## 하는 일

| | 언제 | 무엇 |
|---|---|---|
| 규칙 | JB 프로젝트 (`.jbs` 가 있는 폴더 · 그 아래 · JawBreaker 저장소 안) 에서 일할 때 | 시스템 프롬프트에 짧은 규칙 (`rules/ko.md`) 과 설명서 · 예제 경로를 넣음 |
| 린트 + 검사 | Claude 가 `.jb` · `.jbl` · `.jbs` 를 Edit / Write 한 뒤 | 그 파일의 린트 (`hooks/lint.ts`) + 그 프로젝트의 엔진 검사 (`jawbreaker --check`) → 결과를 도구 결과 뒤에 붙여 Claude 가 바로 읽음 · 상태 줄 `JB ✔ 이름` / `JB ✖ 이름` |
| `/jb-new 이름 [2d\|3d] [폴더]` | 사람이 | `project.jbs` + `main.jb` (저장소의 `docs/ai/sample-2d.jb` · `sample-3d.jb`) 를 만들고 검사 |
| `/jb-check [폴더]` | 사람이 | 프로젝트의 모든 `.jb` · `.jbl` 린트 + 엔진 검사 (폴더를 안 주면 지금 폴더 · 위 · 바로 아래 프로젝트들) |
| `.jbx` 막기 | Edit / Write | 이진 라이브러리 묶음은 고치지 않음 (`jdh lib build` 로 다시 굽기) |

린트는 엔진 검사기가 잡는 실수에 **고칠 방법** 을 붙이고, 검사기는 통과하지만 실행 때 틀리는 것도 잡습니다:
f-string · 엔진이 모르는 키 이름 · 하위 라이브러리만 `Use` · 2D 와 3D 섞기 · 화면 무한 반복에 `waitF` 없음 · 없는 명령어 (비슷한 이름 제안 · 준말 포함).
규칙은 엔진 0.10.2 의 실제 동작에 맞췄습니다 (`int n = 0;` 짧은 선언 · `if (…)` · `+=` · `double` 은 맞는 코드). `examples/` 의 46 개 파일에서 오탐 0 건.

## 준비

- **JawBreaker 저장소** — 설명서 · 자동완성 표 · 뼈대를 여기서 읽습니다. 저장소 안에서 일하거나 플러그인을 저장소의 `tools/claude/jawbreaker` 에서 불러오면 저절로 찾고, 아니면 `JB_HOME=저장소 경로`.
- **검사기** — 찾는 차례: `JB_CHECKER` → `$JB_HOME/runtime/jawbreaker` → PATH 의 `jawbreaker` → PATH 의 `jdh` (`jdh check`).
  리눅스 · 맥은 SDL2 개발 파일 (`sudo apt install libsdl2-dev`) 을 깐 뒤 `make -C runtime`. 없으면 린트만 돌고 `/jb-check` 가 준비 방법을 알려 줍니다.
- `JB_DOC_LANG` — 설명서 · 자동완성 표 언어 (`ko` 기본 · `en` `ja` `zh-CN` `zh-TW`).

## 쓰기

```
claude --plugin-dir tools/claude/jawbreaker
```

## 시험

```
claude plugin validate tools/claude/jawbreaker
claude plugin test tools/claude/jawbreaker
```
