# JawBreaker for VS Code — 설치 튜토리얼

VS Code 에서 JawBreaker (`.jb` · `.jbl` · `.jbs`) 를 쓰게 해 주는 확장입니다.
이 묶음 (zip) 에 든 것:

| 파일 | 뜻 |
|---|---|
| `jawbreaker-0.1.1.vsix` | 확장 설치 파일 |
| `INSTALL.md` | 이 안내 |

VS Code **1.85 이상** 이 필요합니다 (도움말 → 정보 에서 판 확인).

---

## 1. 확장 설치 (2 분)

### 방법 A — 화면에서

1. zip 을 풉니다.
2. VS Code 를 엽니다.
3. 왼쪽 막대의 **확장** (네모 넷 아이콘 · `Ctrl+Shift+X` · 맥 `Cmd+Shift+X`) 을 누릅니다.
4. 확장 창 위쪽 오른편의 **`⋯`** (더 보기) → **VSIX 에서 설치…** (Install from VSIX…)
5. 푼 폴더의 `jawbreaker-0.1.1.vsix` 를 고릅니다.
6. 오른쪽 아래에 「설치를 마쳤습니다」 가 뜨면 끝. (「다시 로드」 를 물으면 누릅니다.)

### 방법 B — 터미널에서

```
code --install-extension jawbreaker-0.1.1.vsix
```

(`code` 명령이 없으면: VS Code 에서 `Ctrl+Shift+P` → 「셸 명령: PATH 에 'code' 명령 설치」 · Windows 는 설치할 때 보통 이미 들어 있음)

### 잘 깔렸는지

1. 확장 목록에 **JawBreaker for VS Code** 가 보이면 됩니다.
2. `.jb` 파일을 열면 오른쪽 아래 언어 표시가 **JawBreaker** 이고 글자에 **Dev. 와 같은 색** 이 칠해집니다 (키워드 분홍 · 형식 민트 · 문자열 노랑 · 숫자 보라 · 주석 회색).
   - 설치 전에 열어 둔 파일은 탭을 닫고 다시 여십시오.
   - 화면 전체도 Dev. 처럼: `Ctrl+K` `Ctrl+T` (색 테마) → **JawBreaker Dev** (또는 Dev Dark · Dev Light)
3. `dis.` 를 쳐 보면 DisPlayer 의 명령어 목록이 뜹니다 (위에 `Use DisPlayer call dis;` 가 있어야 함).

---

## 2. 검사기 · 실행기 준비 (엔진 검사 · F5 실행용)

이것 없이도 **색칠 · 자동완성 · 마우스 설명 · 치는 동안 린트** 는 됩니다.
저장할 때 엔진 검사와 F5 실행을 쓰려면 검사기가 있어야 합니다.

### Windows
1. **JawBreaker Dev. (JDH)** 를 설치합니다.
2. 끝 — 확장이 PATH 의 `jdh` 를 저절로 찾습니다 (`jdh check` · `jdh run`).
   - 못 찾으면: 설정 (`Ctrl+,`) → `jawbreaker.checkerPath` 에 `jdh.exe` 의 전체 경로.

### 리눅스
```
sudo apt install libsdl2-dev
git clone https://github.com/yeongdukdaegae/JBH.git
make -C JBH/runtime
```
그다음 VS Code 설정 `jawbreaker.home` 에 `JBH` 폴더 경로 (또는 `jawbreaker.checkerPath` 에 `JBH/runtime/jawbreaker`).

### 맥
```
brew install sdl2
git clone https://github.com/yeongdukdaegae/JBH.git
make -C JBH/runtime
```
설정은 리눅스와 같습니다.

> 저장소 (JBH) 폴더 자체를 VS Code 로 열면 `jawbreaker.home` 을 정하지 않아도 저절로 찾습니다.

### 잘 됐는지
`.jb` 를 저장하면 아래 상태 줄 왼쪽에 **`✔ JB 프로젝트이름`** (또는 오류면 `✖ JB 2`) 이 뜹니다.
`?` 가 뜨면 검사기를 못 찾은 것 — 위 설정을 확인하십시오.

---

## 3. 첫 프로젝트

1. `Ctrl+Shift+P` (맥 `Cmd+Shift+P`) → **JawBreaker: 새 프로젝트…**
2. **2D** 또는 **3D** → 이름 (예: `Catch`) → 만들 폴더를 고름
3. 이렇게 생기고 `codes/main.jb` 가 열립니다:
   ```
   Catch/
     project.jbs          main = codes/main.jb
     assets/              그림 images · 소리 sounds · 글꼴 fonts (3D 는 models 도)
     codes/main.jb        시작점
     codes/objects/…      오브젝트마다 파일 하나
     codes/ui/hud.jb      점수 글자
     lib/rules.jbl        함수 묶음 (.jbl 은 맨 위 lib/ 에)
   ```
4. **F5** — 실행 (터미널 창에서 게임 창이 뜸)
5. 파일을 고치고 **저장** — 엔진 검사 결과가 그 줄에 빨간 밑줄로

| 하고 싶은 것 | 방법 |
|---|---|
| 실행 | `F5` · 편집기 오른쪽 위 ▶ |
| 검사만 | `Ctrl+Shift+B` · 오른쪽 위 ✓ · 상태 줄의 JB 누르기 |
| 명령어 설명 | 명령어 위에 마우스 → 설명서의 그 대목 · 링크 |
| 설명서 한 권 | `Ctrl+Shift+P` → **JawBreaker: 라이브러리 설명서 열기…** |
| 파일 사이 이동 | `jaw.setup("codes/…")` 의 경로를 `Ctrl` + 클릭 · 함수 이름에서 `F12` |
| 파일 개요 | 탐색기 아래 **개요** (OUTLINE) — Use · func · public · run · 오브젝트 |
| 프로젝트 구조 | `Ctrl+Shift+P` → **JawBreaker: 프로젝트 구조 보기** |
| 내보낼 대상 (Lite 등) | `Ctrl+Shift+P` → **JawBreaker: 내보낼 대상 정하기…** |
| EXE · HTML · APK 만들기 | `Ctrl+Shift+P` → **JawBreaker: 만들기 (jdh build)…** (JDH 가 있을 때) |

---

## 4. 설정 (`Ctrl+,` → 「jawbreaker」 검색)

| 설정 | 기본 | 뜻 |
|---|---|---|
| `jawbreaker.home` | (비움) | JawBreaker 저장소 · JDH 폴더 (설명서 · 명령어 표 · 검사기를 거기서) |
| `jawbreaker.checkerPath` | (비움) | 검사기 경로 (`jawbreaker` 실행기 · `jdh`) |
| `jawbreaker.docLanguage` | auto | 설명서 언어 (ko · en · ja · zh-CN · zh-TW · auto = VS Code 언어) |
| `jawbreaker.target` | exe | 내보낼 대상 — 그 대상에서 안 되는 기능을 린트가 표시 |
| `jawbreaker.checkOnSave` | 켬 | 저장할 때 엔진 검사 |
| `jawbreaker.lintOnType` | 켬 | 치는 동안 린트 |
| `jawbreaker.structureHints` | 켬 | 구조 알림 (아무도 안 돌리는 파일 등 · 파란 정보 표시) |

---

## 5. 안 될 때

| 증상 | 해결 |
|---|---|
| 「VSIX 에서 설치」 가 안 보임 | 확장 창 위 `⋯` 안에 있습니다 · 또는 `Ctrl+Shift+P` → 「Extensions: Install from VSIX…」 |
| 「호환되지 않는 판」 | VS Code 를 1.85 이상으로 업데이트 |
| `.jb` 에 색이 안 칠해짐 | ① 오른쪽 아래 언어 표시가 **JawBreaker** 인지 — 아니면 눌러서 JawBreaker 로 (다른 확장이나 `files.associations` 설정이 `.jb` 를 가져간 경우) ② 설치 전에 열어 둔 탭은 닫고 다시 열기 · 또는 `Ctrl+Shift+P` → 「창 다시 로드」 ③ 확장 목록에서 JawBreaker for VS Code 가 **사용** 상태인지 |
| 색이 Dev. 와 다름 | 설정의 `editor.tokenColorCustomizations` 를 직접 쓰고 있으면 그것이 이깁니다 — 지우거나 색 테마를 **JawBreaker Dev** 로 · 고대비 테마는 테마 색 그대로 |
| 자동완성이 안 뜸 | 파일 위쪽에 `Use 라이브러리 call 별칭;` 이 있는지 · `Ctrl+Space` 로 직접 띄우기 |
| 상태 줄에 `? JB` | 검사기를 못 찾음 → 2 장 |
| F5 가 디버거를 띄움 | `.jb` 편집기에 커서를 두고 누르기 · 또는 오른쪽 위 ▶ |
| 검사 오류가 엉뚱한 파일에 | 프로젝트 폴더 (`project.jbs` 가 있는 곳) 바깥 파일이면 검사하지 않습니다 |

## 지우기 · 업데이트

- 지우기: 확장 목록에서 JawBreaker for VS Code → **제거**
- 업데이트: 새 `.vsix` 로 1 장을 다시 하면 덮어씁니다.
