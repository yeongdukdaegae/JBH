# 설계안 — 맥 (macOS) 판

> 상태: **설계 초안** · 기준: JDH 0.10.0b · 목표: 0.11 (가능하면)
> 범위: ① 만든 게임을 맥에서 실행 (.app) · ② 맥에서 `jdh` 로 개발 (run · check · build) · ③ 맥용 Dev. 에디터

---

## 1. 지금 상태

| 무엇 | Windows | 리눅스 | 맥 |
|---|---|---|---|
| 실행기 (`runtime/src`) | ✔ | ✔ (SDL2 · OpenSSL 은 그 PC 의 것) | 소스는 거의 POSIX — **교차 컴파일 · 링크 확인함** (아래 1.1) |
| `jdh` (명령줄) | ✔ | ✔ (musl 정적) | POSIX 판 그대로 + 몇 곳 (`/proc/self/exe` 등) |
| 내보내기 `--target` | win | linux-x64 · linux-arm64 | 없음 |
| Dev. 에디터 (`src/jbdev.c`) | ✔ (Win32) | ✖ | ✖ |
| 웹 Dev. (`lite/out/jbdev.html`) · Lite | 브라우저 | 브라우저 | 브라우저 |

### 1.1 이 저장소에서 확인한 것 (리눅스 PC · zig 0.17.1)

- `runtime/src/*.c` 27 개 (wasm 제외) 를 `zig cc -target aarch64-macos` 로 **모두 컴파일**.
  SDL 머리 파일은 `tools/linux/sdl-headers.sh` 가 만든 것 그대로 (`immintrin.h` 를 x86 에서만 쓰게 한 것이 맥 arm64 에도 맞음).
- 리눅스와 같은 방법 (SDL2 함수 이름만 있는 가짜 라이브러리 · `runtime/linux/sdl2.syms`) 으로 **링크 성공**:
  `Mach-O 64-bit arm64` · `@executable_path/../Frameworks/libSDL2-2.0.0.dylib` · `/usr/lib/libSystem.B.dylib` · **ad-hoc 서명 (LC_CODE_SIGNATURE) 이 저절로 들어감**.
- 즉 **맥 SDK · 맥 PC 없이 Windows · 리눅스에서 맥용 게임을 만들 수 있음** (zig 가 libSystem 을 가지고 있음).
- 아직 확인 못 한 것: 맥에서 실제로 돌리기 (CI 의 맥 러너에서 — 6장).
- 고칠 것: 최소 OS 가 15.0 으로 들어감 → `-target aarch64-macos.11.0` 처럼 낮춤.

---

## 2. 핵심 결정

### 2.1 게임 = `.app` 번들 (실행 파일 끝에 프로젝트를 붙이지 않음)

지금 EXE 는 실행 파일 **끝에 프로젝트를 붙임** (payload). 맥 (특히 Apple Silicon) 은 서명된 실행 파일만 돌리고, 끝에 붙이면 **서명이 깨짐**. 그래서:

```
게임.app/Contents/
  Info.plist                     이름 · 번들 id · 최소 OS · 고해상도 (NSHighResolutionCapable)
  MacOS/게임                      실행기 (ad-hoc 서명 · zig 가 넣음)
  Frameworks/libSDL2-2.0.0.dylib  SDK 에 넣어 둔 SDL2 (arm64 + x64 · 공식 릴리스)
  Resources/game.jbp             프로젝트 (지금 payload 와 같은 꼴 · 실행 파일 밖)
  Resources/icon.icns            프로젝트의 icon.png → icns (PNG 를 그대로 담는 형식 · jdh 가 씀)
```

- 실행기 (`main.c`) 는 `selfExe()` 옆 `../Resources/game.jbp` 를 먼저 찾음 (없으면 지금처럼 끝에 붙은 것).
- 저장 폴더 (`<이름>_data`): `.app` 안은 쓰면 서명이 깨지므로 `~/Library/Application Support/<번들 id>/`.
- 결과 파일: `게임-mac.zip` — Windows 에서 만들면 실행 권한 비트가 없어지므로 zip 의 유닉스 속성으로 넣음 (APK 를 만드는 zip 코드를 다시 씀).

### 2.2 맥용 내보내기는 어디서나 (교차 컴파일)

`jdh build exe --target mac-arm64 | mac-x64 | mac` (`mac` = 둘을 합친 universal).

- zig 대상: `aarch64-macos.11.0` · `x86_64-macos.11.0`.
- SDL2: 리눅스의 `linuxSdlStub` 처럼 가짜 dylib 로 링크 · 진짜는 `.app/Contents/Frameworks` 에.
- universal: zig 에 `lipo` 가 없음 → **jdh 가 fat 머리를 직접 씀** (머리 + 두 조각을 정렬해 이어 붙이는 몇십 줄 · 조각마다 서명은 그대로).
- 컴파일러 1단계 (`--cgen`): 맥용을 다른 OS 에서 만들 때는 그 PC 의 run-base 로 cfn.c 를 만들면 됨 (C 코드는 OS 와 상관없음) → 리눅스 · Windows 의 「다른 OS 라 건너뜀」 을 맥 대상에서는 하지 않게.

### 2.3 서명 · Gatekeeper

- 기본: **ad-hoc 서명** (zig 링커) → 같은 맥에서 만든 것 · 압축을 풀어 바로 돌린 것은 됨.
- 인터넷에서 받은 앱 (격리 표시) 은 「확인되지 않은 개발자」 → 처음 한 번 **설정 › 개인정보 보호 및 보안 › 그래도 열기** (macOS 15 부터 우클릭 열기가 없어짐).
  내보내기 창 · 결과 메시지 · 설명서에 이 안내를 넣음.
- 선택: **Developer ID 서명 + 공증** — Apple Developer (연 99 달러) 가 있으면 `rcodesign` (Windows · 리눅스에서도 됨) 으로 jdh 가 대신 서명 · 공증. 「정할 것」.

### 2.4 맥용 Dev. 에디터 = 웹 Dev. + 작은 맥 셸

`src/jbdev.c` 는 Win32 (약 49만 바이트 · `HWND` · `wchar_t` 가 850 곳 넘음) 라 옮기면 다시 쓰는 것과 같음.
웹 Dev. (`jbdev.html`) 는 이미 **같은 편집기 · 설명서 · 자동완성 · 5 개 언어 · 실시간 검사** 를 갖고 있음 → 이것을 띄우는 셸을 만듦:

```
JawBreaker Dev.app (Swift · WKWebView 하나)
  ├ jbdev.html (Lite 빌드에서 나오는 것 · DEV 코드 포함)
  └ 다리 (window.webkit.messageHandlers.jdh)
       열기 · 저장 = 진짜 프로젝트 폴더 (지금 웹 Dev. 의 브라우저 저장 대신)
       ▶ = jdh run (출력 · 오류 줄을 로그 칸으로 · "✖ 파일:줄" 을 누르면 그 줄로)
       검사 = jdh check · 내보내기 = jdh build exe · html · apk
```

- 셸만은 맥 SDK (WebKit · AppKit) 가 필요 → **GitHub 의 맥 러너에서 빌드** (실행기 · jdh 는 어디서나).
- 처음에는 **플러그인 (Emulator · ModelList · LayerCake · Styler) 없음** — 지금 플러그인은 Win32 DLL (`jdh_plugin.h`). 웹 Dev. 쪽 플러그인 자리를 만드는 것은 그 다음.
- 다른 길 (안 고름): Win32 를 SDL · Dear ImGui 로 다시 쓰기 (가장 큼) · Wine (설치 · 글꼴 · 한글 입력이 불편) · 브라우저만 (진짜 폴더 · ▶ 가 안 됨).

---

## 3. 실행기 · jdh 에서 고칠 곳

| 파일 | 지금 (리눅스) | 맥 |
|---|---|---|
| `main.c` `selfExe` | `readlink("/proc/self/exe")` | `_NSGetExecutablePath` · 프로젝트 = `../Resources/game.jbp` · 저장 폴더 = Application Support |
| `net.c` · `ossl.h` (https · wss · 서버 TLS) | 그 PC 의 OpenSSL 을 `dlopen` | 맥에는 쓸 수 있는 OpenSSL 이 없음 (시스템 것을 열면 프로세스가 멈춤) → **mbedTLS 를 같이 컴파일** (`runtime/rtc` 에 Locmitt 용으로 이미 있음). 서버 인증서는 `.pfx` 에 더해 `.pem` (인증서 + 키) 도 받음 |
| `render.c` 글꼴 | fontconfig · `/usr/share/fonts/…` | `/System/Library/Fonts/` 의 Apple SD Gothic Neo (한) · Hiragino (일) · PingFang (중) · Helvetica |
| `render.c` 주소 열기 | `xdg-open` | `open` (이미 `__APPLE__` 로 나뉘어 있음) |
| GLManager (`glm.setGL`) | GLSL 120 | 맥의 기본 (레거시 2.1) 문맥이 GLSL 120 을 받음 → 그대로. Apple Silicon 은 Metal 위에서 돎. 고해상도 (Retina): `SDL_WINDOW_ALLOW_HIGHDPI` · 그리는 크기 = 창 크기 × 배율 |
| `winpick.c` (파일 고르기 창) | D-Bus 포털 | `osascript -e 'choose file'` · `'choose file name'` (프레임워크 링크 없이) |
| `clip.c` (클립보드) | 이 프로그램 안에서만 (시험용) | `SDL_SetClipboardText` · `SDL_GetClipboardText` — 리눅스도 같이 진짜로 |
| `py.c` (`Use python`) | `libpython3.x.so` | python.org (`/Library/Frameworks/Python.framework/…`) · Homebrew (`/opt/homebrew/…` · `/usr/local/…`) 의 `libpython3.x.dylib` |
| `locmitt.c` (WebRTC 코드 교환) | `runtime/rtc/lib-linux-*` | 맥용 libdatachannel 을 만들기 전까지 코드 교환만 안 됨 (일련번호 host · join 은 됨 — 리눅스와 같은 안내) |
| `emu.c` | Emulator (Dev. 플러그인) | 맥 Dev. 에 Emulator 가 생길 때까지 `JDH_RUN_*` 만 (지금처럼 없으면 아무것도 안 함) |
| `jdh.c` | `TG_LINUX_*` | `TG_MAC_ARM64` · `TG_MAC_X64` · `hostRuns` · `.app` 조립 · icns · zip · fat 머리 · `_NSGetExecutablePath` |
| 하위 언어 C# | Windows 만 | 맥의 .NET 은 나중 |

키 이름: `isKeyInput("ctrl")` 이 맥에서 **Control 인지 Command 인지** — 「정할 것」.

---

## 4. 배포

- `JDH-mac-arm64.tar.gz` · `JDH-mac-x64.tar.gz` — 리눅스 묶음과 같은 꼴: `bin/jdh` · `bin/jawbreaker` · `sdk/` (맥용 SDL2 dylib 포함) · `editor/native/` · `toolchain/zig` (pip 의 ziglang 맥판) · `toolchain/binaryen` (wasm-opt 맥판 · HTML · APK 용) · `install.sh` (리눅스 것을 다시 씀).
- 맥 Dev. 셸이 생기면 `JawBreaker Dev.app` 을 `.dmg` 에 같이.
- 받은 묶음의 격리 표시: `install.sh` 가 `xattr -dr com.apple.quarantine` 으로 풂 (터미널에서 직접 실행하므로 사용자가 고른 것).
- Windows 판 설치본 · 리눅스 묶음에도 `sdk/mac/` (SDL2 dylib · 맥용 stub 목록) 를 넣어 **어디서나 맥용 게임을 만들 수 있게**.

---

## 5. 단계

| 단계 | 내용 | 확인 |
|---|---|---|
| **M0** | 실행기 · jdh 를 맥에서 네이티브로 (명령줄 판 · 리눅스와 같은 수준) · 최소 OS 11 | 맥 러너: `jdh new · run · check · build exe` · 콘솔 시험 · 컴파일러 시험 |
| **M1** | `--target mac-arm64 · mac-x64 · mac` 교차 내보내기 (.app · zip · icns · universal) | 리눅스 · Windows 에서 만든 .app 을 맥 러너에서 실행 (`SDL_VIDEODRIVER=dummy`) |
| **M2** | 맥에 맞춤: TLS (mbedTLS) · 글꼴 · 파일 창 · 클립보드 · 파이썬 · Retina · 저장 폴더 | 서버 · https · wss 시험 (net 묶음) · 화면 찍기 비교 |
| **M3** | 맥 Dev. 셸 (WKWebView + jdh 다리) · .dmg | Dev. 시험 (`lite/tests/dev.mjs`) 의 맥판 |
| **M4** | 선택: Developer ID 서명 · 공증 · 플러그인 자리 (웹 Dev.) · 맥용 libdatachannel · C# | — |

**0.11 에 권하는 범위: M0 ~ M2** — 맥에서 게임이 돌고, 어느 OS 에서든 맥용으로 내보내고, 맥에서 명령줄로 개발.
에디터는 그동안 웹 Dev. · Lite (브라우저) 로 대신하고 M3 는 0.11.x 또는 0.12.

---

## 6. CI

- `macos-14` (arm64) · `macos-13` (x64) 작업 추가 — 리눅스 작업과 같은 bash 시험 (`jdh new` · `run` · `build exe` · 컴파일러 · 콘솔 fixture 출력 비교).
- 교차 확인: 리눅스 작업이 `--target mac-arm64` 로 만든 `.app` zip 을 산출물로 넘기고, 맥 작업이 풀어서 돌림 (2.2 가 진짜 되는지).
- 맥 러너는 분 단가가 높음 → 태그 · `[full-ci]` · 맥 관련 파일이 바뀐 때만.

---

## 7. 정할 것

1. **`ctrl` 키**: 맥에서 Control 그대로 · Command 로 · 둘 다 (Command 를 누르면 ctrl 도 참).
2. **Developer ID**: 살지 (공증된 앱 = 경고 없이 열림) · ad-hoc + 안내로 갈지.
3. **최소 macOS**: 11 (Big Sur · Apple Silicon 첫 판) 을 권함.
4. **인텔 맥 (x64)**: 계속 낼지 (지금 맥의 대부분은 Apple Silicon · universal 이면 하나로 둘 다).
5. **맥 Dev. 셸 언어**: Swift (권함 · WKWebView 가 간단) · Objective-C.
6. **0.11 범위**: M0 ~ M2 만 · M3 (에디터) 까지.
