# JawBreaker Dev. 리눅스판 (설계)

Windows Dev. (`src/jbdev.c`, Win32) 를 옮기지 않고 리눅스용으로 바닥부터 새로 짠다.

## 정한 것

| 항목 | 정한 것 | 까닭 |
|---|---|---|
| 화면 바탕 | **X11 직접** (Xlib + MIT-SHM) · 툴킷 없음 · 직접 그림 | 가장 가벼움 — GTK · Qt 는 빈 창만으로 수십 MB. SDL2 도 쓰지 않음 |
| Wayland | XWayland 로 돎 (GNOME · KDE 모두 기본으로 있음) · 네이티브 Wayland 는 나중 | 백엔드 하나로 시작 · 한글 입력 (XIM) 을 한 번만 |
| 글꼴 | `stb_truetype` (엔진과 같은 것) · 글꼴 파일은 `mmap` (쓰는 쪽만 메모리에) · 글자 그림 캐시 | CJK 글꼴은 수십 MB — 통째로 읽으면 그것만으로 Windows 판을 넘음 |
| 한글 입력 | XIM (`XOpenIM` · `Xutf8LookupString`) — ibus · fcitx 는 XIM 다리로 | Xlib 에 들어 있어 추가 라이브러리 없음 |
| 범위 | **리눅스판만** 새로 짬 (Windows Dev. 는 그대로) | |
| 플러그인 | **API 2 를 더하기만** (트레이드마크 · 깨지 않음) — `JdhHost` 끝에 OS 와 상관없는 그리기 · 입력 함수를 붙임 | 같은 플러그인 소스가 Windows · 리눅스 양쪽에서 |

## 성능 목표 (Windows 판 이상)

- 가만히 있을 때 CPU 0% — 이벤트가 올 때만 깸 (커서 깜박임은 `select` 시간 제한 하나)
- 키 → 화면 8 ms 이하 — 바뀐 줄만 다시 그리고 그 사각형만 화면에 올림 (`XShmPutImage`)
- 10 만 줄 파일도 부드럽게 — gap buffer · 줄 머리 색인 · 보이는 줄만 그림
- 시작 100 ms 이하 · 설명서 · 자동완성은 처음 쓸 때 불러옴
- 메모리: 그 프로세스만 쓰는 양 (`/proc/<pid>/smaps_rollup` 의 Private) 으로 Windows 판의 「개인 작업 집합」 과 견줌

## 단계

1. **뼈대** — X11 창 · 공유 메모리 그림판 · 글꼴 · 코드 칸 (gap buffer · 색칠 · 줄 번호 · 스크롤 · 한글 입력 · 저장) · `--selftest` (메모리 · 시간)
2. 주 창 — 탭 · 프로젝트 트리 · 로그 칸 · 상태 줄 · 메뉴 · 대화상자 · 클립보드 · 선택 · 되돌리기
3. 기능 맞추기 — 실행 · 멈춤 · 디버거 · 실시간 검사 · 자동완성 · 설명서 · 시작 창 · 설정 · 자동 저장 · 서버 탭
4. API 2 넓히기 — OS 와 상관없는 그리기 · 입력 · 공식 플러그인 (Emulator 부터)
5. 배포 · 시험 — `jdh open` · `.desktop` · tar.gz · deb · 리눅스 CI 에서 Xvfb 로 자가 시험 · 성능 측정

## 4단계 — 플러그인 (API II 에 덧붙인 OS 공통 칸 · 0.10.1)

**API 3 로 나누지 않음** — API II 의 둘째 판: `JdhHost` 끝에 칸만 더함 (`api` 는 그대로 2 · 있는지는 `JDH_HAS_PORTABLE(h)` = Dev. 0.10.1 이상). 예전 플러그인 (Win32 `HWND` · `HDC` · `wchar_t`) 은 Windows Dev. 에서 그대로 돎.

### OS 공통으로 만들 때 걸리는 곳과 정한 것

| 걸리는 곳 | 정한 것 |
|---|---|
| `wchar_t` 크기 (Windows 2 바이트 UTF-16 · 리눅스 · 맥 4 바이트 UTF-32) — 한글 · 이모지 · 위치가 OS 마다 어긋남 | OS 공통 칸은 **UTF-8 `char *`** 만: `uLog` · `uStatus` · `uCommand` · `uButton` · `uText` · `uSetText` · `uSelection` · `uSelect` (위치 = UTF-8 바이트) · `uReplace` · `uFile` · `uProject` · `uOpen` · `uComplete` · `uDoc` · `uOn` (사건 arg = UTF-8) · `uLang` · `uTr` · `uOption` · `uOptGet` · `uSetting` · `uRunEnv` · `uTheme` · `uPlugin` · `uSym` · 입력 `JdhInput.text` (UTF-8 · Windows 는 surrogate 둘을 모아 한 글자로) · 언어 파일 도우미 `jdhTrU` |
| 창 핸들 · 그리기 타입 (`HWND` · `HDC` · `RECT` · `HMODULE` · `UINT` · `WPARAM`) | 리눅스 · 맥에서는 헤더가 그 이름을 `void *` 등으로만 정의 (컴파일됨 · 그 칸은 NULL). OS 공통 플러그인은 창을 **번호**로: `cvPanel` · `cvSide` · `cvTab` + `cvShow` · `cvRedraw` · 그리기 `cvFill` · `cvFrame` · `cvLine` · `cvText` · `cvTextW` · `cvLineH` (Dev. 가 그리는 곳 · 플러그인은 그리기 · 입력 함수만) · 다른 플러그인 함수 = `uPlugin` + `uSym` (GetProcAddress · dlsym) |
| `long` 크기 (Windows 4 · 리눅스 · 맥 8 바이트) | 색 = **`JdhColor` (`uint32_t` · 0x00BBGGRR)** — `color()` · `JdhTheme.ui` · `syn` 도 바꿈 (Windows 에서는 `unsigned long` 과 같은 4 바이트라 예전 플러그인 그대로) |
| 파일 형식 (`.dll` · `.so` · `.dylib`) | `plugin.json` 의 `"dll"` · `"so"` · `"dylib"` — **한 `.jbp` 에 함께**, Dev. 가 제 OS 것을 고름 (하나만 든 묶음도 됨) · `jdh plugin build <폴더> --all` = zig 로 셋 다 (기본 = 지금 OS) · `plugin.json` 에 칸이 없으면 build 가 넣어 줌 |
| 맥 서명 · 격리 | zig 가 arm64 `.dylib` 에 ad-hoc 서명을 넣음 · `jdh plugin install` 이 맥에서 푼 파일의 `com.apple.quarantine` 을 지움 (맥 Dev. 는 아직 없음 — 미리 맞춰 둠) |
| 내보내기 표시 | `JDH_PLUGIN` = Windows `__declspec(dllexport)` · 리눅스 · 맥 `__attribute__((visibility("default")))` (C++ 는 `extern "C"` 도) |

### 리눅스 Dev. 에서

| 무엇 | 어떻게 |
|---|---|
| 칸 | Win32 칸 (`main` · `edit` · `panel` · `view` · `key` · `paint` · `tabView` · `side` · `below` …) 은 NULL. OS 공통 칸 · 예전 `wchar_t` 칸 (UTF-32 → UTF-8 로 바꿔 같은 일) · OS 와 상관없는 칸 (`run` · `stop` · `running` · `hide` · `menuHide` · `relayout` · `free`) 은 있음 |
| 파일 | `~/.config/jdh/plugins/<id>/` (jdh 와 같은 곳) · 켜진 목록 `plugins.txt` · 켜고 끄기 = 설정 메뉴 「플러그인: …」 (다음에 열 때부터) · 명령 = 「플러그인」 메뉴 |
| 멈춤 지킴 | Windows 0.10.1 과 같음: 불러오는 중 (`plugins-loading.txt`) · 그 뒤 플러그인 코드에서 멈춤 (SIGSEGV · SIGBUS · SIGILL · SIGFPE · SIGABRT → 멈춘 주소 · 호출 스택이 그 `.so` 안인지 `dl_iterate_phdr` 로 본 범위와 비교 → `plugins-crash.txt`) → 다음에 열 때 끔 (자식도) · 로그 · 상태 줄에 알림 · `--safe` = 불러오지 않음 |
| 예제 | `sdk/plugins/cvdemo` (저장소에만 · 설치본에는 넣지 않음 · CI 시험용) — OS 공통 칸만 씀 (`wchar_t` 없음): 도구 창 · 사이드바 · 격자 탭 · 명령 · 단추 · 자동완성 · 설명서 · 한글 · 이모지 입력. Windows CI (`20-jbdev`) 가 불러와 창 3 개 · UTF-8 로그 줄을 확인 |

잰 값 (Xvfb · 예제 프로젝트): cvdemo 를 켜고 개인 메모리 1.62 MB · 끄면 1.47 MB (+0.15 MB).

### 공식 플러그인 옮기기 (끝)
Forest · Styler · ModelList · LayerCake · Emulator 를 OS 공통 칸 (u* · cv*) 으로 다시 짬 — 같은 소스가 Windows · 리눅스 Dev. 에서 돎. 옮긴 것이 곧 제작자용 예제.

| 플러그인 | 바꾼 것 |
|---|---|
| Forest | `uTheme` (예전 Windows Dev. 에서는 `theme`) |
| Styler | 그리기 · 입력 = cv* · C# 은 뺌 (C · C++ · JS · Python 만) |
| ModelList · LayerCake | `sdk/jdh_gdi.h` (GDI 그리기 → cv*) · 칸 고치기 = `uAsk` · 작은 메뉴 = `uMenu` · 열기 · 저장 = `uPickFile` · 재생 = `uTimer` |
| Emulator | 단추 · 칸 · 슬라이더 · 체크 상자 = 플러그인이 cv* 로 그림 (칸을 누르면 `uAsk`) · 게임 창 = `cvNative` (Windows HWND · 리눅스 X11 창 → 실행기 `JDH_RUN_EMBED`) · 미리보기 = `uSpawn` (jdh run --shot → BMP → `cvImage`) · 제어 파일 = 파일 매핑 / `mmap` · 매크로 = 「매크로」 탭 (편집은 Dev. 편집기 · Ctrl+S 로 반영) · 오브젝트 창 = 왼쪽 도구 창 (`cvPanel`) · 해상도 = `uAsk` · 시험용 `emulator_ui` ("click <단추 글>" · "loadpt N" · "sel" · "objects") |

리눅스 Dev. 가 함께 고친 것: ▶ 를 누르면 플러그인 사건 (`JDH_EV_RUN`) 을 실행기를 띄우기 **전에** 보냄 (그래야 그 실행의 `runEnv` 가 들어감 — Windows 와 같은 차례) · `hide` 가 모든 칸 (도구 막대 · 도구 창 줄 · 탭 줄 · 상태 줄 · 오른쪽 줄) 을 숨김 (Emulator 전체화면)

## 5단계 — 배포 · 시험 (0.10.1)

| 무엇 | 어떻게 |
|---|---|
| 빌드 | `tools/linux/build.sh` 가 `bin/jbdev` 를 zig 로 교차 컴파일 (x64 · arm64 · glibc 2.28) — libX11 · libXext 는 그 PC 의 것 (링크용은 이름만: `src/linux/x11.syms` · `xext.syms` · SDL2 와 같은 방법) · 머리 파일 = `tools/linux/x11-headers.sh` (libx11-dev · libxext-dev) |
| tar.gz | `bin/jbdev` · `share/jbdev.png` · `share/jbdev.desktop` · `install.sh` 가 `~/.local/bin/jbdev` 링크 + `~/.local/share/applications/jbdev.desktop` (바탕화면 메뉴 「JawBreaker Dev.」) · `uninstall.sh` 가 지움 |
| deb | `/opt/jdh/bin/jbdev` · `/usr/bin/jbdev` · `/usr/share/applications/jbdev.desktop` · 아이콘 · 의존 `libx11-6` · `libxext6` |
| `jdh open [폴더 \| 파일]` | jdh 옆의 jbdev 를 터미널과 떨어뜨려 띄움 (`setsid`) · `jdh safe open` = `--safe` (플러그인 없이) |
| CI (`linux`) | 묶음을 설치 → Xvfb → `jbdev --selftest` (그리기 시간 · 메모리) · `jdh open` 으로 창이 뜨는지 · cvdemo · Emulator `.so` 를 `jdh plugin build --linux` 로 만들어 켠 채 자가 시험 (`[plug] loaded=2` · 멈춤 기록 없음) |

남은 것: 리눅스에서 Emulator 미리보기는 미리보기 실행 파일을 만드느라 zig 가 필요 — CI 묶음 (ZIGPKG) 에는 들어 있음 · 직접 빌드한 묶음에 없으면 `JDH_ZIG`.
