# jawbreaker 플러그인 까는 법

Claude Code (터미널 · 데스크톱 앱 · 웹의 클라우드 세션) 에 JawBreaker 플러그인을 까는 순서입니다.
Claude Code 2.1.275 이상이 필요합니다.

> 플러그인과 마켓플레이스 파일 (`.claude-plugin/marketplace.json`) 이 저장소의 **기본 브랜치 (main)** 에 있어야 설치됩니다.
> 저장소가 비공개이면 까는 사람의 GitHub 계정이 이 저장소를 읽을 수 있어야 합니다.

---

## 1. 내 PC 에 까기 (한 줄)

Claude Code 를 열고 입력창에:

```
/plugin install jawbreaker --marketplace yeongdukdaegae/JBH
```

1. 「마켓플레이스를 추가할까요?」 → `y`
2. 범위를 고름 → **user** (내 모든 프로젝트에서) 를 추천
3. 끝. 켜졌는지 확인: `/jb-check`

업데이트: `claude plugin update jawbreaker` 다음 `/reload-plugins`.
끄기 · 지우기: `/plugin` 메뉴.

### 1-1. 검사기 준비 (엔진 검사 · 화면 찍기용)

플러그인은 검사기가 없어도 켜지지만, 그때는 린트 · 구조만 돌고 **엔진 검사와 `jb_run` (스크린샷) 이 빠집니다**.

| 운영체제 | 할 일 |
|---|---|
| Windows | JawBreaker Dev. (JDH) 를 설치 → `jdh check` 를 씀 (PATH 에 있으면 저절로) |
| 리눅스 | `sudo apt install libsdl2-dev` → 저장소에서 `make -C runtime` |
| 맥 | `brew install sdl2` → 저장소에서 `make -C runtime` |

저장소 밖의 프로젝트 폴더에서 일한다면 환경 변수 `JB_HOME=<JBH 저장소 경로>` 를 정해 두십시오 (설명서 · 명령어 표 · 예제 · 검사기를 거기서 찾습니다).
검사기가 다른 곳에 있으면 `JB_CHECKER=<검사기 경로>`.

### 1-2. 고치면서 쓰기 (플러그인 개발용)

설치 대신 폴더에서 바로 불러오면, 플러그인 파일을 고칠 때마다 다시 읽힙니다:

```
claude --plugin-dir <JBH 경로>/tools/claude/jawbreaker
```

---

## 2. 클라우드 세션 (claude.ai/code) 에 까기

클라우드 세션은 매번 새 컨테이너라, **저장소에 설정을 넣어 두면** 이 저장소로 여는 세션마다 플러그인이 켜집니다.

### 2-1. 저장소의 `.claude/settings.json`

```json
{
  "extraKnownMarketplaces": {
    "jbh": { "source": { "source": "github", "repo": "yeongdukdaegae/JBH" } }
  },
  "enabledPlugins": { "jawbreaker@jbh": true }
}
```

`jbh` 는 `.claude-plugin/marketplace.json` 의 `name` 과 같아야 합니다.
이 파일을 main 에 커밋하면 이 저장소에서 일하는 모든 사람의 Claude Code 가 플러그인을 쓰자고 묻습니다 (클라우드 · 내 PC 모두).

### 2-2. 검사기를 환경의 설정 스크립트로

클라우드 환경 설정 (Settings → 환경 → 설정 스크립트) 에 넣으면 세션을 열 때마다 검사기가 준비됩니다:

```bash
apt-get install -y libsdl2-dev
if [ -d JBH ]; then make -s -C JBH/runtime; fi
```

(스크립트는 저장소들을 받아 둔 폴더에서 시작합니다 — 저장소 폴더 이름이 다르면 `JBH` 를 바꾸십시오.)

---

## 3. 설정

`/config` → **jawbreaker**

| 항목 | 값 | 뜻 |
|---|---|---|
| 내보낼 대상 | exe · html · apk · lite (기본 exe) | 린트가 그 대상에서 안 되는 기능을 ✖ 로 잡음. `/jb-target lite` 로도 바꿈 |
| 끝내기 전 확인 | 켬 (기본) · 끔 | JB 코드를 고친 턴에 ✖ 가 남았거나 화면을 안 봤으면 Claude 를 한 번 되돌려 보냄 |

| 환경 변수 | 뜻 |
|---|---|
| `JB_HOME` | JawBreaker 저장소 경로 (저장소 밖에서 일할 때) |
| `JB_CHECKER` | 검사기 경로 (`jawbreaker` 실행기 · `jdh`) |
| `JB_DOC_LANG` | 설명서 언어 (기본 ko · en · ja · zh-CN · zh-TW) |

---

## 4. 처음 써 보기

```
/jb-new Catch 2d
```

→ `Catch/` 에 여러 파일로 나눈 뼈대 (`codes/` · `assets/` · `lib/`) 가 생기고 검사 결과 · 구조도가 나옵니다.
그다음 Claude 에게 「Catch 에 장애물을 추가해 줘」처럼 시키면, 고칠 때마다 검사를 받고 끝내기 전에 `jb_run` 으로 화면을 보고 끝냅니다.

| 확인할 것 | 명령 |
|---|---|
| 검사 · 린트 · 구조 | `/jb-check` |
| 구조도 | `/jb-outline` |
| 화면 찍기 | `/jb-run 1500 3000` (그림은 `build/claude-shots/`) |

---

## 안 될 때

| 증상 | 원인 · 해결 |
|---|---|
| `/jb-check` 가 없음 | 플러그인이 꺼짐 → `/plugin` 에서 켜고 `/reload-plugins` |
| 「검사 건너뜀 (검사기를 찾지 못함)」 | 1-1 의 검사기 준비 · 또는 `JB_CHECKER` |
| 「JawBreaker 저장소를 찾지 못했습니다」 | `JB_HOME` 을 저장소 경로로 |
| 설치할 때 마켓플레이스를 못 찾음 | 플러그인이 main 에 아직 없음 · 또는 저장소를 읽을 권한이 없음 |
| `jb_run` 화면이 검음 (리눅스 · 화면 없는 곳) | 정상 — 플러그인이 `SDL_VIDEODRIVER=offscreen` 으로 돌림. 그래도 검으면 `/jb-run` 의 로그를 확인 |
