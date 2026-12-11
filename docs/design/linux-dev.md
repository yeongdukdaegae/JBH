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

## 4단계 — 플러그인 (API II 에 덧붙임 · 0.10.1)

**깨지 않음**: `JdhHost` 끝에 칸만 더함. 예전 플러그인 (Win32 `HWND` · `HDC` 를 쓰는 것) 은 Windows Dev. 에서 그대로 돎.

| 무엇 | 어떻게 |
|---|---|
| 어디서나 그리기 `cv*` | `cvPanel` (왼쪽 도구 창) · `cvSide` (오른쪽 사이드바) · `cvTab` (플러그인 탭) — Dev. 가 창을 만들고, 플러그인은 그리기 함수 (`JdhDrawFn`) 와 입력 함수 (`JdhInputFn`) 만 줌. 그리기: `cvFill` · `cvFrame` · `cvLine` · `cvText` · `cvTextW` · `cvLineH` (색 = `COLORREF` · `h->color(JDH_C_*)`) · 다시 그리기 `cvRedraw` · 열기 `cvShow` |
| 있는지 보기 | `JDH_HAS_CANVAS(h)` (API 2 · Dev. 0.10.1 이상) |
| 헤더 | `sdk/jdh_plugin.h` 가 리눅스에서도 컴파일됨 — `HWND` 같은 이름은 `void *` 로만 정의 · 내보내기는 `JDH_EXPORT__` (리눅스 = `visibility("default")`) |
| 리눅스 Dev. 에서 | `main` · `edit` · `panel` · `view` · `key` · `paint` · `tabView` · `side` · `below` 같은 Win32 칸은 **NULL**. 그 밖 (`log` · `status` · `command` · 글 읽기·쓰기 · `complete` · `doc` · `on` · `color` · `theme` · `hide` · `button` · `menuHide` · `relayout` · 실행 · `option` · `lang` · `tr` · `setting` · `plugin`) 은 Windows 와 같음. `plugin(id)` = `dlopen` 핸들 (→ `dlsym`) |
| 파일 | `~/.config/jdh/plugins/<id>/` (jdh 와 같은 곳) · `plugin.json` 의 `"so"` (없으면 `"dll"` 의 `.dll` → `.so`) · 켜진 목록 `plugins.txt` · 켜고 끄기 = 설정 메뉴 「플러그인: …」 (다음에 열 때부터) |
| 멈춤 지킴 | Windows 0.10.1 과 같음: 불러오는 중 (`plugins-loading.txt`) · 그 뒤 플러그인 코드에서 멈춤 (SIGSEGV · SIGBUS · SIGILL · SIGFPE · SIGABRT → 멈춘 주소 · 호출 스택이 그 `.so` 안인지 `dl_iterate_phdr` 로 본 범위와 비교 → `plugins-crash.txt`) → 다음에 열 때 끔 (자식도) · 로그 · 상태 줄에 알림 · `--safe` = 불러오지 않음 |
| 빌드 · 배포 | `jdh plugin build <폴더> [--windows | --linux | --all]` (기본 = 지금 OS · 리눅스 = `cc -shared -fPIC`, 없으면 zig · Windows 에서 `.so` = zig `x86_64-linux-gnu`) · `pack` 은 DLL · `.so` 중 있는 것을 넣음 · `.jbp` 는 둘 다 담을 수 있음 (`"dll"` · `"so"`) |
| 예제 | `sdk/plugins/cvdemo` — cv* 만 씀 (도구 창 · 사이드바 · 격자 탭 · 명령 · 단추 · 자동완성 · 설명서) |

잰 값 (Xvfb · 예제 프로젝트): cvdemo 를 켜고 개인 메모리 1.62 MB · 끄면 1.47 MB (+0.15 MB).
