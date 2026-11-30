# JDH (JawBreaker Development Helper)

Jawbreaker 는 이 저장소 주인이 만드는 프로그래밍 언어와 게임 엔진이고, JDH 는 그 Windows 개발 환경이다.
답은 한국어 존댓말로, 결론부터 짧게 한다.

## 구성

| 경로 | 내용 |
|---|---|
| `editor/src/jb.html` | 에디터 소스 (Lite 와 Dev. 공통 · 엔진 · 내장 실행기 포함, 약 3MB) |
| `editor/build.py` | 소스 → `editor/out/JawBreaker-Lite.html` · `editor/jbdev.html` (Dev.) |
| `editor/jbdev.html` | 웹 판 빌드 결과 (내보낸 HTML 의 틀 · 직접 고치지 말 것) |
| `src/jdh.c` | `jdh` 명령 (new lib · lib check · lib build · lib add · build exe) |
| `src/jbdev.c` | JawBreaker Dev. — Windows 네이티브 에디터 (C · Win32 · HTML 을 쓰지 않음) |
| `sdk/jdh.h` | 사용자 라이브러리가 포함하는 헤더 |
| `runtime/` | C 실행기 소스 (SDL2) — EXE 내보내기에 쓰임 |
| `installer/jdh.iss` | 설치 프로그램 (Inno Setup) |
| `tests/` | 에디터 시험 (Playwright) · 시험용 라이브러리 `tests/libs/Counter` |
| `.github/workflows/build.yml` | Windows 빌드와 시험 |

## 핵심 규칙

- 에디터는 두 판이다. **Lite** 는 기존 에디터 (HTML · 브라우저 안 실행) 로 계속 지원하며 사용자 라이브러리가 봉인돼 있다 (코드가 아예 없음). **Dev.** 는 Windows 네이티브 프로그램 (`src/jbdev.c`) 으로 바꾸는 중이다 (아래).
- JawBreaker Dev. (네이티브 · 설치 프로그램에 들어감): 디스크의 프로젝트 폴더를 직접 열고 저장한다 (브라우저 저장 공간 없음). 모양은 **IntelliJ IDEA (New UI) 꼴** — 테마 셋 (설정 · `theme=` · 0 기본 = 회색 바탕 #1e1f22 · 패널 #2b2d30 · 1 다크 = 더 어두운 #0e0e10 · 2 라이트 = 흰 바탕 · 창 제목 줄 · 스크롤 막대도 따라 바뀜 · 파란 강조 없음) · 그라데이션 · 빛 번짐 · 움직이는 아이콘 없음 · 글자 색 (구문 · 로그) 은 **원래 JawBreaker 색** — 웹 판 `#hl` 과 같음 (키워드 분홍 #ff5d8f 굵게 · 형식 민트 #4de2b4 · 문자열 노랑 #ffd166 · 숫자 보라 #b69cff · 주석 #6f6a8a 기울임 · 글자 #e9e6f5 · 로그 알림 민트 · ✖ 빨강 #ff6b6b). 라이트에서는 같은 갈래의 짙은 색 (`SY_LIGHT`).
  - 화면 = 메인 도구 막대 (☰ · 프로젝트 이름 ▾ · 오른쪽 ▶ ✓ ■ ⚙) · 왼쪽 도구 창 줄 (프로젝트 · 아래 ▶ = 로그) · [프로젝트 도구 창 (＋ 파일 · ＋ 폴더 · TreeView — 줄은 직접 그림 (`treeDraw` · ㄴ 표시로 위계 · ▸/▾ · 아이콘은 흑백 선 그림 — 폴더 (펼치면 열린 모양) · 파일은 모양으로 구별: .jb `< >` · .jbl 책 · .jbs 육각형 · .jbx 상자 · 그림 · 음표 · 글꼴 A · .json `{ }` · 그 밖 종이) · 누름 = 열기 · 폴더는 펼치기/접기 · 0.45초 길게 누르면 끌어서 옮김 (`treeSub` · 폴더 위 = 그 안 · 파일 위 = 그 파일의 폴더 · 빈 곳 = 최상위 · Esc 취소) · 다시 읽어도 펼친 폴더는 그대로 · 오른쪽 단추 = 새 파일 · 새 폴더 · 이름·이동 (웹 판처럼 경로 통째 · `tools/new.jb` 꼴 · 없는 폴더는 만듦 · `..` 거부 · `movePath` 를 끌어 놓기와 같이 씀) · 지우기 (휴지통) · 탐색기에서 열기 · 맨 아래 「내장 설명서」 = 읽기 전용) · 시험: selftest 의 `[selftest] tree move ok=1` · `-tree` 그림] · 탭 줄 (직접 그림 · 파일 표식 + 밑줄 · 자물쇠 표시 없음 — 읽기 전용 탭도 모두 ✕ / 가운데 단추 / Ctrl+W 로 닫음 · Ctrl+Tab) · 줄 번호 (오류 줄 빨강) + 코드 칸 (RichEdit 서식 있는 글 · 붙여 넣기는 글자만) · 아래 도구 창 「디버그 로그」 (위쪽을 끌면 높이 · 줄마다 시각 · ✖ 빨강) · 상태 줄 (경로 · 알림 · 줄/열 · UTF-8 · LF).
  - 시작 창 (IntelliJ 시작 창 꼴): 프로젝트가 없을 때 · 「프로젝트 닫기」 뒤. 왼쪽 막대 (로고 · 이름 · 버전 · 프로젝트 · 설정) · 오른쪽 [새 프로젝트] [열기] + 최근 프로젝트 목록 (`%APPDATA%\JDH\dev-recent.txt` · 오른쪽 단추 = 목록에서 지우기). `--shots <프로젝트> <결과>` = 창 그림만 (CI `shots.yml` · 작업 브랜치에 jbdev.c 를 올리면 돎).
  - ☰ 메뉴 (웹 판 프로젝트 메뉴 차례): 새 파일 · 새 프로젝트 · 폴더 열기 · 저장 · 검사 · HTML 로 내보내기 · EXE 로 변환 · APK 로 변환 · 실행 전 저장 묻기 · 설정 · 탐색기에서 열기. 메뉴 · 작은 창 · 단추는 직접 그림 (어두운 모양).
  - 설정 창: 언어 (5개) · 테마 (기본 · 다크 · 라이트 — 바꾸면 창을 새 색으로 다시 엶) · 램 한도 ([자동] · [직접 정함] + 슬라이더 128 ~ 8192 MB (128 단위) + 숫자 칸 (쳐서 바꿈 · 칸을 떠나면 범위로 맞춤) → `jdh build html|apk --ram <MB>`) · 버전. `%APPDATA%\JDH\dev-settings.txt` (lang · ram = auto 또는 MB · runask · theme). 웹 판 설정도 같은 항목 (테마 = `data-ui` 없음 · `dark` · `light` · `jawbreaker.ui` · 램 = `jawbreaker.ram` 에 auto 또는 MB · 슬라이더 + 숫자 칸). 시험용 `JDH_LANG` 이 언제나 이김. 버전은 `win/version.h` 한 곳 (`JDH_VERSION` = "0.8.7a" 꼴 · 끝 소문자 = 같은 번호의 고친 판 · `JDH_VERDOT` · `JDH_VERNUM` = 숫자 넷 (a = 1) · `JDH_PRODUCT`) — jdh.c · jbdev.c · exe 버전 정보 (`win/app.rc` 의 VERSIONINFO) · 설치 프로그램 (ISPP `#include`) 이 같이 씀.
  - APK 창 (웹 판 exportApk 와 같은 칸): 앱 이름 · 패키지 · 버전 번호 (지난번 + 1) · 버전 이름 · 화면 방향 · 아이콘 (프로젝트의 PNG) · 서명 키 (있는지 · 만든 날 · 내보내기 · 가져오기 = `jdh apk-key import`) → `jdh build apk`. 칸 값은 `%APPDATA%\JDH\apk-<프로젝트 폴더>.cfg`.
  - ▶ 실행 (F5) = 모두 저장 후 프로젝트의 `run.bat` (없으면 `jdh run`) 을 창 없이 띄우고 출력을 로그 칸으로 · ■ 정지 = 작업 개체 (Job) 로 자식까지 끔 · 검사 (F7) = `jdh check` · EXE = `jdh build exe` · HTML = `jdh build html --lang <화면 언어>` · 새 프로젝트 = `jdh new project`.
  - 색칠은 줄 안에서 끝나므로 (주석 · 문자열이 줄을 넘지 않음) 고친 뒤에는 보이는 줄 (+ 커서 줄) 만 바로 칠하고 나머지는 타이머로 조금씩 (12ms 씩) 칠한다. TOM (`ITextDocument` · `EM_GETOLEINTERFACE`) 범위로 칠해 선택 · 스크롤을 건드리지 않고 되돌리기 기록에 남기지 않는다 (`tomSuspend` · `Freeze`). 한글 등 조합 중에는 칠하지 않는다. 휠 스크롤은 RichEdit 의 부드러운 스크롤 (관성) 을 쓰지 않고 `EM_LINESCROLL` 로 바로 옮긴다 (코드 칸 · 로그 칸).
  - 그림 · 소리 보기 (웹 판 imgview 처럼 · 읽기 전용 탭 · `Doc.kind` 1 = 그림 · 2 = 소리 · `hView`): 그림은 WIC (png · jpg · gif · bmp · webp · ico) 로 읽어 모눈 바탕 위에 (크면 줄이고 작으면 그대로 · 픽셀 그대로) · 아래에 이름 · 크기 · 용량. 소리는 MCI (`-lwinmm` · wav · mp3 · m4a · ogg 는 코덱이 있을 때) → ▶ / ⏸ · ■ · 진행 막대 (누르면 그 자리로) · Space. 탭을 옮기면 소리는 멈춤. 시험: `--shots` · selftest 가 프로젝트에서 처음 찾은 그림 · 소리를 열어 `-img` · `-aud` 그림을 남김.
  - 자동 들여쓰기 (웹 판 `ta` keydown 과 같음): Enter = 윗줄의 들여쓰기를 따라감 · `{` 로 끝나면 빈칸 4개 더 · `{|}` 사이면 세 줄로 벌리고 가운데에 커서 · 줄 첫머리 (앞이 빈칸뿐) 에서 `}` 를 치면 빈칸 4개 (또는 탭 하나) 를 지움 (`autoIndentEnter` · `autoDedent` · 되돌리기 한 번). 시험: selftest 의 `[selftest] indent …` 줄.
  - 로그 칸의 "✖ 파일:줄" 을 두 번 누르면 그 파일 · 그 줄로. 찾기 Ctrl+F · 바꾸기 Ctrl+H · 다음 F3 (Windows 찾기 창). 자동완성 = 웹 판처럼 단어를 치는 동안 목록 (주석 · 문자열 · 숫자 빼고) · 별칭 뒤 `.` 를 치면 그 라이브러리 목록 (`Use 라이브러리 call 별칭;` 을 읽음) · Ctrl+Space = 지금 단어 (jawbreaker · 문장 틀 · `Use ` 뒤는 라이브러리 이름) · ↑↓ · Enter/Tab · Esc · `$0` 자리에 커서.
  - 설명서 · 자동완성 목록 · HTML 틀은 웹 판에서 뽑는다: `python3 editor/build.py` 다음 `node editor/gen_native.mjs` → `editor/native/` (docs/<언어>/*.jbl · ac-<언어>.txt · game-<언어>.html · 저장소에 넣음). 설치본: `editor\native\` (jbdev 가 bin\..\editor\native 에서 찾음) · `sdk\html\game-*.html` (jdh build html 의 틀 · 시험용 `JDH_HTML_TEMPLATE`).
  - 화면 글자는 `TR` 표 (5개 언어 · Windows 표시 언어 · 시험용 `JDH_LANG`). 지난 프로젝트는 `%APPDATA%\JDH\dev-last.txt`. `--selftest <프로젝트> <결과>` = 열기 → 검사 → 실행 → HTML → APK → 자동완성 (실제 키 메시지 `\rjaw.wa` → 목록 → Enter · 메인 루프와 같은 `handleMsg`) → 설명서 → 설정 · APK 창 그림을 차례로 하고 로그 · 창 그림을 남김 (CI · 창 그림은 CI 로그에 PNG base64 로도 찍음 — `SHOTL <이름> …` 줄을 이어 붙여 풂).
- `jdh build apk [프로젝트] [-o] [--label] [--pkg] [--version-code] [--version-name] [--orientation auto|landscape|portrait] [--icon 그림.png] [--lang] [--ram]`: 웹 판 `JBX.apk` 를 C 로 옮긴 것 — manifest (바이너리 XML · 웹 판과 바이트까지 같음) · zip (압축 없이 · 4 바이트 정렬) · APK 서명 v2 (RSA 2048 · SHA-256). 게임은 `jdh build html` 과 같은 HTML (`assets/index.html`) · 네트워크 라이브러리가 있으면 INTERNET 권한. 실행기 틀 = `editor/native/apk-tpl.json` (gen_native 가 웹 판 `#jbapk-tpl` 에서 뽑음 → 설치본 `sdk\apk\`). 아이콘은 PNG 를 그대로 넣음 (웹 판은 192 로 줄임 — 차이).
  - 서명 키: `%APPDATA%\JDH\apk-key.json` (`JDH_APK_KEY` 로 바꿈) = 웹 판 「키 내보내기」 파일과 같은 꼴 (`pkcs8` · `cert` · `made`) — 서로 가져올 수 있다 (로컬에서 양쪽으로 확인). 없으면 새로 만든다. RSA 는 Windows CNG (NCrypt · `-lncrypt`) · 그 밖 (시험용) 은 `openssl` 명령. `jdh apk-key [path | export <파일> | import <파일>]`.
  - 시험: CI 의 APK 단계 (Android SDK 의 `apksigner verify` · `aapt dump badging` · 키가 PKCS#8 인지) · jbdev selftest 도 APK 를 만듦.
- `jdh check [프로젝트]`: `jdh run` 과 같은 실행기로 `--check` (실행하지 않고 검사 · 오류는 "✖ 파일:줄  메시지"). 실행기의 `--no-box` = 오류를 메시지 상자 없이 콘솔에만 (jdh run · check 가 씀).
- `jdh build html [프로젝트] [-o 파일] [--lang 언어]`: 틀의 `/*__JB_PROJECT__*/` 자리에 프로젝트 JSON (`name` · `main` · `files` = 글자 파일은 글자 · 그림 · 소리 · 글꼴 · .jbx 는 data: 주소 · run.bat 은 뺌) · `__JB_TITLE__` 에 이름. 사용자 라이브러리의 files.read · network 는 선언한 대로 허락해 넣는다 (`extGrant` · `extNet`).
- 사용자 라이브러리는 **C 로 한 번만** 쓴다. 웹 (Dev. 실행 · HTML · APK) 에서는 `jdh lib build` 가 WebAssembly 로 컴파일한 것을 엔진과 같은 스레드에서 돌리고 (엔진 1.8 부터 · 격리 없음 · `jbxInstance`), EXE 에서는 `jdh build exe` 가 같은 C 소스를 실행기와 함께 컴파일한다.
- 컴파일러는 zig (`zig cc`). 웹은 `wasm32-wasi`, EXE 는 `x86_64-windows-gnu`.
- 웹에서 라이브러리는 엔진 기능 (host 함수) 으로만 엔진에 닿는다 (격리는 없음 · 내 코드와 같은 믿음). 프로젝트 파일은 선언에 `files.read` 권한이 있고 사용자가 허락한 경우에만, 그 프로젝트의 파일을 읽기 전용으로 연다 (쓰기는 없음 · 사용자 라이브러리 `.jbx` 는 못 읽음). 허락은 신뢰 확인 창에서 고른다. 내보낸 HTML · APK 는 에디터에서 허락한 것을 그대로 가진다. EXE 는 격리가 없으므로 선언만 있으면 읽는다.
- 네트워크 (`network` 권한 · 엔진 1.5 부터): HTTP 요청 (`jdh_http_*`) 과 WebSocket (`jdh_ws_*`). 모두 기다리지 않는다 — 걸어 두고 다음 명령 · `JDH_FRAME` 에서 상태를 물어본다.
  - 웹에서는 선언에 `network` 가 있고 사용자가 신뢰 확인 창에서 허락한 경우에만 접속한다 (허락하지 않으면 시작하지 못함 = 0). 허락하면 어느 서버든 접속할 수 있다 — 창에 "읽은 것을 밖으로 보낼 수 있음" 을 알린다. 허락은 `jawbreaker.jbx.trust` 의 `net` 에 기억하고, 내보낸 HTML · APK 는 에디터에서 허락한 것을 그대로 가진다 (`PROJECT.extNet` · APK 는 INTERNET 권한을 넣음). EXE 는 격리가 없으므로 선언만 있으면 된다.
  - 웹은 같은 스레드에서 `fetch` · `WebSocket` 을 쓴다 (`jbxInstance` 의 `HOST`). 그래서 브라우저 규칙을 따른다: HTTP 는 서버가 CORS 를 허용해야 응답을 읽고, https 페이지에서는 http · ws 에 접속하지 못한다. EXE (`runtime/src/net.c` · WinHTTP · 스레드) 에는 이 제한이 없다 — 차이로 남아 있음.
  - 한도: 동시에 64개 · 응답 본문과 WebSocket 에 쌓인 메시지는 16MB.
  - 시험: `tests/libs/Net` · `tests/fixtures/net-main.jb` · `tests/net_server.py` (HTTP + WebSocket) 를 웹 (`tests/dev.mjs`) 과 EXE (CI) 가 같이 돌린다. Windows 가 아닌 빌드의 `net.c` 는 소켓으로 http · ws 만 한다 (시험용).
- 서버 (`server` 권한 · 엔진 1.6 · EXE 에서만): 라이브러리 C 코드에서 `jdh_srv_listen(포트, JDH_SRV_LOCAL 또는 0)` 으로 포트를 열고, 한 포트에서 HTTP 와 WebSocket 을 같이 받는다. `JDH_FRAME` (또는 명령) 에서 `jdh_srv_next` (HTTP 요청) · `jdh_srv_ws` (새 WebSocket) 로 꺼낸다 — 기다리지 않음.
  - HTTP: `jdh_req_info` (방법 · 경로 · 머리 · 보낸 곳) · `jdh_req_size` · `jdh_req_read` → `jdh_req_respond(번호, 상태, 머리, 본문, n)`. 요청마다 연결을 닫는다 (Connection: close) · 30초 안에 답하지 않으면 엔진이 503 · Content-Length 없는 chunked 본문은 411.
  - WebSocket: 받은 번호는 클라이언트와 같은 `jdh_ws_state · send · peek · recv · close` 로 쓴다 (이 다섯은 `network` 나 `server` 어느 쪽 권한으로도 씀 — 표에 `"network|server"`).
  - https · wss: `jdh_srv_listen_tls(포트, flags, "인증서.pfx", "비밀번호")` — Windows 의 SChannel (`-lsecur32 -lcrypt32 -lncrypt`). .pfx 는 프로젝트 파일 (EXE 에 들어감) 에서 먼저 찾고, 없으면 디스크 (절대 경로 · 지금 폴더 · 실행 파일 폴더). 개인 키는 여는 동안 사용자 키 저장소에 두고 서버를 닫을 때 지운다 (강제 종료면 남을 수 있음). 그 밖 (요청 · WebSocket) 은 평문 서버와 같은 함수 · 같은 코드 (`Io` = 소켓 또는 TLS). Windows 가 아닌 빌드는 늘 0.
  - 구현: `runtime/src/net.c` 의 "서버" 부분 (소켓 · Windows 는 Winsock `-lws2_32` · 접속마다 스레드 · SHA-1 은 직접). 한도: 서버 8개 · 받은 접속 192개 (클라이언트 64개와 따로) · 머리 64KB · 본문 16MB.
  - 보호 (보안 점검 · 0.8.8): 소켓 입출력은 `MU` 를 잡은 채로 하지 않는다 — 서버 WebSocket 은 `outPush` 로 큐 (16MB) 에 넣고 연결마다 쓰기 스레드 (`wsWriter`) 가 보냄 · 보내기는 `SO_SNDTIMEO` 30초. 받을 때 스레드 수 `NET_PEND` (224 · 넘으면 바로 끊음) · 본문 메모리 예산 `REQ_BUDGET` (256MB · 본문을 받기 전에 잡음) · 머리 + 본문 마감 30초 (408) · WebSocket 은 `NET_WSMAX` 128 (HTTP 자리를 남김) · 60초 조용하면 ping, 다시 60초면 닫음. 요청은 엄격히 읽음 (방법 = 대문자 16자 · 경로는 / · `HTTP/1.x` · CRLF 만 · 이름 = 토큰 · NUL · 제어 문자 · 이어 쓰기 거부 · Content-Length 숫자만 · 여럿이면 같아야 → 400 / 414 / 501) · WebSocket 은 GET · 판 13 · 키 24자 · 가린 틀만 · RSV · 없는 opcode · 126+ 제어 틀 거부 · 악수와 같이 온 첫 틀도 읽음. 응답 머리의 제어 문자 줄 · 빈칸 든 이름은 버림. 시험: 로컬 ASan · UBSan · TSan 로 점검 시나리오 (받지 않는 WS · 반쯤 보낸 접속 600개 · 16MB 본문 300개 · WS 200개 · 느리게 보내기 · 잘못된 요청) 를 다시 돌려 모두 막힘 (저장소에 넣은 시험은 아님).
  - 디도스 막기 (엔진 1.7 · 라이브러리 코드에서 설정): `jdh_srv_limit(서버, max_bytes, per_sec)` — max_bytes = 그 서버의 HTTP 본문 · WebSocket 메시지 최대 **바이트** (0 = 기본 16MB · 16MB 까지 · 넘으면 413 / WebSocket 1009 로 닫음) · per_sec = 보낸 곳 (IP) 마다 초당 새 접속 수 (넘으면 받자마자 끊음 · `rateHit` · 1024칸 표) 와 WebSocket 연결마다 초당 틀 수 (넘으면 1008 로 닫음) · 0 = 제한 없음. 셈은 벽시계 1초 단위라 초가 바뀌는 때에 걸치면 짧게 두 배까지 지나갈 수 있음. 웹은 늘 0. 시험: 로컬 ASan (저장소의 시험은 아님).
  - 웹은 브라우저 안이라 포트를 열 수 없다: `jdh_srv_listen` 이 늘 0 이고 로그에 "EXE 에서만" 을 알린다.
  - 시험: `tests/libs/Server` · `tests/fixtures/server-main.jb` (Net 라이브러리로 자기 자신에 접속 · 웹은 "server off" 와 compound 줄만) — EXE 는 CI 의 서버 시험 단계. TLS 는 CI 의 https · wss 단계 (`tests/fixtures/server-tls-main.jb` · 스스로 서명한 인증서를 그 PC 의 루트에 넣고 엔진의 WinHTTP 클라이언트 · `tests/tls_client.py` · curl 로 접속).
- 라이브러리 값 형식 `compound` (엔진 1.6): C 는 `JDH_VALUE(const char *, 이름)` 으로 JSON 글자를 돌려주고 엔진이 compound 로 바꾼다. 규칙은 `jaw.loadJson` 과 같다 (`[ ]` · 숫자 · 문자열 · true/false → 1/0 · null → 0 · 맨 바깥이 배열이 아니면 `[값]` · 빈 글자 = `[]` · `{ }` 나 틀린 JSON 은 그 값을 읽는 줄에서 오류). 웹 (`JBEXT.val`) 과 EXE (`run.c` 의 `ext_value`) 가 같은 문구.
- `data` 형식 (변수 형식 · Lite 와 Dev. 모두): 무엇이든 넣고 무엇에든 넣을 수 있는 바이트 묶음. 규칙은 에디터 (`toData` · `fromData` · `dco`) 와 C (`value.c` 의 `to_data` · `from_data` · `run.c` 의 `dco`) 를 같게 둔다.
  - 바이트는 복사하지 않고 나눠 쓴다: EXE 는 `Data.rc` (참조 수 · `v_copy` 는 rc 만 올림), 웹은 나눠 준 `Uint8Array` 에 `__sh` 표시. setPart 는 혼자 쓰는 바이트면 그 자리에서 (웹은 같은 길이일 때), 나눠 쓰는 중이면 새로 만든다. 프로젝트 파일 ↔ 바이트 · UTF-8 판정 · 쓰기 금지 경로는 core 의 `fileBytes` · `bytesFile` · `utf8Of` · `noWritePath` (EXE 는 `run.c` 의 `noWritePath`) 한 곳에만 둔다.
  - 넣을 때: 숫자 → 8바이트 실수 (big-endian) · 문자열 → UTF-8 · 행렬 · 리스트 · compound → JSON 글자 · data → 나눠 씀 (복사 없음).
  - 꺼낼 때: 받는 형식으로 억지로 읽고 안 맞으면 건너뜀 — 숫자는 8바이트일 때만 · 문자열은 올바른 UTF-8 (0 바이트 없음) · 리스트 · 행렬 · compound 는 JSON `[ ]` (행렬은 크기까지). 건너뛰면 대입은 원래 값 그대로 · 선언 · 매개변수 · 돌려줄 값은 기본값.
  - print · 문자열과 `+` · `%이름%`: 16진수 (64바이트가 넘으면 앞 32바이트 + `… (N B)`) · JSON 으로는 16진수 전체. 계산 (`+ - == …`) 은 검사 오류 · 리스트 · compound 에 못 넣음.
  - 일부분: `data.이름.getPart(시작, 끝)` (식 · data) · `data.이름.setPart(시작, 끝, 값);` (그 구간을 값의 바이트로 · 길이가 달라도 됨). 번호는 0 부터 · 끝은 빠짐 · 범위 밖은 잘라 냄.
  - 파일: `jaw.copyFileData("경로") as ("data 변수");` (프로젝트 파일의 바이트를 그 변수에 · 이번 실행에서 쓴 파일도) · `jaw.overWriteFile(값, "경로");` (쓰기는 genJson 과 같은 곳 · 코드 .jb · .jbl · project.jbs · .jbx 는 거부). 시험: `tests/fixtures/datafile-main.jb` (웹 · EXE).
  - 시험: `tests/fixtures/data-main.jb` 를 웹 (`tests/dev.mjs`) 과 EXE (CI) 가 같이 돌려 같은 줄이 나오는지 본다.
- 하이퍼링크 `[[주소]]` · `[[주소|색]]` (따옴표 밖 · 문자열과 붙여 씀 `print("방문: " [[www.a.com]]);`): 렉서 (웹 `lexLink` · C `lex.c` 의 `lexLink`) 가 주소꼴일 때만 (`urlish` = `://` · `www.` · `이름.tld` (소문자 2자 이상) · 빈칸 · 따옴표 · 쉼표 · 대괄호 없음 — 아니면 리스트 `[[1, 2]]` 그대로) 문자열 `"\x1d주소\x1f#rrggbb\x1e"` 로 (기본 노랑 #ffd166 · 색은 `#abc` · `aabbcc` · 틀리면 검사 오류 · `%…%` 는 읽지 않음). 보이는 글자 = 주소 · 여는 주소 (`linkHref` · `jb_link_href`) = 방식이 없으면 `https://` · http · https · mailto 만 엶. 웹: 로그 칸 `a.jlink` (그 색 · 밑줄) · 글자 오브젝트 (`textImg` 가 조각마다 색 · 밑줄 · 누를 자리 `linkHits` → `linkClick` · 돌린 글자도) → `window.open`. EXE: `print` 는 터미널 링크 (`jb_link_term` = OSC 8 + 24비트 색 · 콘솔이면 VT 를 켜고 안 되면 주소만) · 글자 오브젝트 (`render.c` 의 `linkLine` · `linkHit` · `linkClick` · 마우스 · 손가락 · `--keys click@`) → `ShellExecuteW` (그 밖 xdg-open · `JDH_LINK_LOG` = 열지 않고 `[link] 주소` 를 찍음 · 시험용). JawBreaker Dev. 로그 칸은 그 터미널 링크를 읽어 그 색 · 밑줄 · `CFE_LINK` (누르면 브라우저 · `logSeg` · 나뉘어 온 ESC 는 이어 붙임). 코드 칸 색칠도 `[[…]]` (웹 `.u` · 네이티브 문자열 색). 시험: `tests/fixtures/link-main.jb` (웹 `dev.mjs` · CI 의 하이퍼링크 단계) · selftest 의 `[selftest] link ok=1`. APK (WebView) 에서 `window.open` 이 바깥 브라우저를 여는지는 미확인.
- 지금 시각 값 (`jaw.now…` · 식 안 · 문자열 안 `%jaw.nowDay%` 도 · 읽기 전용 · 이 컴퓨터의 시간대 · 읽을 때마다 새로): `nowYear` · `nowMonth` (1 ~ 12) · `nowDate` (1 ~ 31) · `nowDay` (요일 · 0 일 ~ 6 토) · `nowHour` · `nowMinute` · `nowSecond` · `nowMilli` (int) · `nowTime` (1970 UTC 부터의 초 · float). 웹 (`JAW_VARS` · `jawNow`) · C 변환 (`jb_now`) · EXE (`check.c` · `run.c` 의 `jaw_now` · `M_JAW`) 를 같게 둔다. 시험: `tests/dev.mjs` 의 `jaw.now` 줄 (EXE 는 로컬 Linux 빌드로만).
- 프로젝트 폴더의 `run.bat` (`jdh new project` 가 만듦): 두 번 누르면 `jdh run .` 으로 main 을 실행한다 — 서버처럼 계속 도는 프로그램을 띄우기 쉽게. `jdh run` 은 콘솔 판 실행기 (`-mconsole` · print 가 그 창에 보임) 를 `build/jdh/run-base.exe` 에 두고 (JDH 버전 · SDK · `lib/*.jbx` 의 이름 · 크기 · 고친 때가 같으면 다시 컴파일하지 않음 · `run-base.exe.key`) 프로젝트 파일만 붙여 `build/jdh/run/<이름>.exe` 로 실행한다. 종료 코드를 그대로 돌려준다. run.bat 은 끝나면 늘 "실행이 끝났습니다 (종료 코드 N). 아무 키나 누르면 창을 닫습니다." 를 찍고 키를 기다린다 (창이 바로 닫히지 않게) — 단 `JDH_NOPAUSE` 가 있으면 기다리지 않는다 (JawBreaker Dev. 의 ▶ 가 넣음 · 입력이 NUL 이면 pause 는 바로 끝남). 이미 만든 프로젝트의 run.bat 은 그대로 (새로 만든 프로젝트부터). 시험: CI 의 run.bat 단계.
- `jdh_log` 는 `print` 와 같은 디버그 출력이다. 에디터에서는 로그 패널에, EXE 에서는 표준 출력에 나온다 (창 프로그램이라 화면에는 안 보임).
- 엔진 버전은 1.8 (1.8 = 명령어의 `"returns"` · 웹 같은 스레드 · C · C++ 하위 언어 · 1.7 = `jdh_srv_limit` · 에디터의 `JB_VER` · `JBX_ENGINE` · `src/jdh.c` 의 `JDH_ENGINE_*` 를 같이 올린다). 라이브러리 선언의 `requires.engine` (">=1.2" 꼴) 을 `jdh lib check` 와 에디터가 검사한다.
- 신뢰 확인 (Dev.): `.jbx` 내용의 SHA-256 마다 한 번 묻고 `localStorage` 의 `jawbreaker.jbx.trust` 에 기억한다 (다시 구우면 다시 물음). 창에는 버전 · 명령어 · 값 개수 · 쓰는 권한 · "격리 없이 내 코드와 같은 권한" 을 보여 주고, files.read 가 있으면 허락 여부도 고른다. 묻는 때: 「라이브러리 불러오기 (.jbx)」 메뉴 · 파일로 넣을 때 (불러오기 · 끌어 놓기) · 프로젝트 zip 등으로 들어온 것은 처음 실행할 때. 신뢰하지 않은 라이브러리를 쓰는 프로그램은 실행하지 않는다. 코드는 에디터 쪽 DEV 구간 (`jbxTrustRun` · `jbxImport` · `jbxDocText` · `jbxAcMembers`) — 내보낸 게임에는 없다.
- 사용자 라이브러리는 `lib/` 에 `.jbl` 과 같이 둔다 (`lib/<id>.jbx` · lib 바로 아래만 · 예전 프로젝트의 `ext/*.jbx` 도 읽음 — 웹 `jbxScan` · `jdh.c` 의 `jbxFind` · 새로 넣을 때 (`jdh lib add` · 불러오기 · 끌어 놓기) 는 lib/ 에 넣고 ext/ 의 같은 것은 뺌 · `jdh new project` 는 ext/ 를 만들지 않음). EXE 에 붙이는 프로젝트 파일에는 .jbx 를 넣지 않는다 (C 로 같이 컴파일하므로). `files.read` · `copyFileData` 는 .jbx 를 못 읽는다 (`jbxPathP` · `run.c` 의 `jbxPath`).
- `lib/*.jbx` 를 열면 설명서 (선언 · 권한 · `doc/` 파일) 를 읽기 전용으로 보여 준다. 자동완성은 `Use ` · `별칭.` · 문자열 안 `%별칭.값%` 에서 라이브러리의 명령어 · 값을 낸다.
- 엔진 기능 (host 함수) 은 `sdk/jdh.h` 에 선언하고 웹 (`jbxInstance` 의 `HOST` · `JBEXT`) 과 EXE (`runtime/src/gfx.c` · `render.c` · `run.c` 의 `jdh_*`) 에 같은 뜻으로 구현한다. 함수 → 권한 표는 `src/jdh.c` 의 `HOSTFN` 과 에디터의 `JBX_HOST` 를 같게 둔다.
  - `draw`: 라이브러리마다 그리기 층 하나 (사각형 · 타원 · 선 · 글자) · 지울 때까지 남음 · 화면 단위. 놓이는 곳은 `jdh_draw_layer(층, n)` 으로 고른다 (그 뒤에 그리는 것부터 · 엔진 1.4 부터): `JDH_LAYER_OWN` = 오브젝트 위 · UI 아래 (기본) · `JDH_LAYER_OBJECT` = 오브젝트 사이 (n = `dis.setObjLayer` 와 같은 번호 — 번호가 n 이하인 오브젝트 위 · n 보다 큰 오브젝트 아래) · `JDH_LAYER_UI` = 화면에 고정 (카메라를 따르지 않음 · 배율 1) · UI 오브젝트 위. `jdh_draw_clear` 는 놓인 곳과 상관없이 모두 지운다. 시험: `tests/libs/Layers` · `tests/fixtures/layers-main.jb`.
  - `objects.read`: 위치 · 크기 · 속도 · 색 · 글자. `objects.write`: 같은 것을 바꿈 (없는 오브젝트는 오류). 만들기 · 지우기는 없다.
  - 권한은 컴파일된 `lib.wasm` 이 가져다 쓰는 host 함수로 확인한다: `jdh lib check` · `jdh build exe` · 에디터 (불러올 때) 세 곳 모두 거부한다.
  - 읽기 · 쓰기 · 그리기 모두 바로 (웹도 엔진 1.8 부터 같은 스레드).
  - 시험: `tests/libs/Probe` (모든 기능) · `tests/libs/NoPerm` (권한 없이 씀 → 거부) · `tests/fixtures/probe-main.jb` 를 웹 (`tests/dev.mjs`) 과 EXE (CI) 가 같이 돌려 같은 줄이 나오는지 본다.
- Windows 에 보이는 이름 · 버전: 이름은 **JawBreaker Development** (설치 프로그램 `AppName` · `UninstallDisplayName` · 「앱」 목록 · 제어판 「프로그램 제거」 · exe 속성 — 이름 칸에는 버전을 붙이지 않음 · 버전은 `DisplayVersion` 칸). `jdh update` 로 올리면 설치 때 적힌 값이 남으므로 jbdev 가 열 때 (`regSync`) 와 `jdh update` 뒤에 `HKCU\…\Uninstall\{6B1E6C0E-…}_is1` 의 `DisplayVersion` · `DisplayName` 을 지금 것으로 고친다 (열쇠가 있을 때만). 버전 비교 (`verOk` · `verCmp` · CI 의 `VKey`) 는 끝 글자를 안다 (0.8.7 < 0.8.7a < 0.8.7b < 0.8.8).
- JDH 프로그램 아이콘: `win/jdh.ico` (원래 JawBreaker 고리 · 바탕만 검정 · `win/jdh.png` 은 256 그림) → `win/app.rc` 로 jdh.exe · jbdev.exe 에 · 설치 프로그램 (`SetupIconFile`). 게임 EXE 의 기본 아이콘 (`runtime/win/icon.ico`) 은 그대로.
- `jdh build exe` 결과물은 창 프로그램 (`-mwindows`) 이라 콘솔 창이 뜨지 않는다 (print · jdh_log 는 표준 출력으로만). 콘솔 판 (`-mconsole`) 은 `jdh run` 만 씀.
- `jdh build exe` 결과물: 디버그 정보를 뺀다 (`-s` · `.pdb` 도 안 생김). 아이콘과 고해상도 화면 설정 (`runtime/win/app.manifest` · PerMonitorV2) 을 리소스로 넣는다. 아이콘은 프로젝트 폴더의 `icon.ico` 가 있으면 그것, 없으면 `runtime/win/icon.ico`. 설치본에는 `sdk/runtime/win/` 으로 들어간다.
- 업데이트 (`jdh update` · `src/jdh.c` 의 "업데이트" 부분): 새 버전은 GitHub 릴리스에서 받는다. 방식은 **바뀐 파일을 미리 앎** (0.8.6 부터) — 릴리스의 변경 목록 `jdh-changes.txt` (파일마다 마지막으로 바뀐 버전 `since` · 지운 파일 `gone`) 에서 지금 버전보다 뒤에 바뀐 파일과 없거나 크기가 다른 파일만 받는다 (설치된 파일을 모두 검사하지 않음). 받은 것은 SHA-256 으로 검사한 뒤 한꺼번에 바꾼다. 같은 버전 · `--repair` · 변경 목록이 없거나 맞지 않을 때는 예전 무결성 검사 (설치된 파일마다 SHA-256 대조). 0.8.5 이하 클라이언트는 변경 목록을 모르고 무결성 검사로 올라온다 (목록 · latest 꼴은 그대로).
  - 변경 목록은 CI 가 만든다: `jdh pack-update <dist> <out> <버전> --prev <폴더>` — 지난 릴리스 (이 버전보다 낮고 목록이 붙은 가장 새 것 · `gh release download`) 의 `jdh-manifest.txt` 와 SHA-256 이 같으면 `since` 를 이어받고, 다르면 이번 버전. 지난 것이 없으면 모두 이번 버전. 변경 목록 안의 `manifest` 줄이 `jdh-latest.txt` 와 같아야 쓴다.
  - 릴리스의 파일: `jdh-latest.txt` (버전 · 목록의 SHA-256) · `jdh-changes.txt` (변경 목록) · `jdh-manifest.txt` (파일마다 묶음 · 시작 · 크기 · SHA-256 · 경로) · `jdh-core.pack` · `jdh-zig.pack` (파일을 이어 붙인 것 — 필요한 자리만 HTTP Range 로 받음). `jdh pack-update <dist> <out> <버전>` 이 만든다 (CI).
  - 하나라도 SHA-256 이 틀리면 아무것도 바꾸지 않는다. 바꾸다 실패하면 되돌린다. 같은 버전이어도 파일이 깨졌으면 고친다. 지난 목록 (`{설치 폴더}/jdh-manifest.txt`) 에 있고 새 목록에 없는 파일은 지운다. 목록의 경로는 설치 폴더 안의 상대 경로만 받는다.
  - `jbdev.exe` 는 열 때 `jdh update --check` (5초 한도 · 실패하면 조용히 넘어감) 로 확인하고, 새 버전이면 "업데이트하시겠습니까?" 를 묻는다 (예 · 아니요 = 그 버전 건너뛰기 · 취소 = 다음에). `JDH_NO_UPDATE=1` 이면 확인하지 않는다. `JDH_UPDATE_URL` 로 받는 곳을 바꿀 수 있다 (시험용 · 폴더도 됨).
  - 게시: 버전 태그 (`v0.6.0` 꼴 · `JDH_VERSION` 과 같아야 함) 를 올리면 CI 가 릴리스로 게시한다. main 에 올리는 것만으로는 게시되지 않는다. **태그는 요청받았을 때만 만든다.**
  - 내려받은 것이 맞는지는 HTTPS 와 SHA-256 으로 본다 (서명은 없음 — GitHub 계정이 믿음의 뿌리).
- 실행이 끝난 뒤: 웹은 라이브러리를 끄고 그리기 층은 다음 실행까지 화면에 남긴다. EXE 는 창이 열려 있는 동안 `JDH_FRAME` 이 계속 불린다 (웹은 멈춤 — 차이로 남아 있음).
- 명령어 인자 형식 (`jdl.json` 의 `params`): `int` · `float` · `string` · `bit` · `color` · `mat12` · 리스트 · 행렬 (리스트 · 행렬은 엔진 1.3 부터). 규칙은 `src/jdh.c` 의 `ptParse` 와 에디터의 `jbxPT` 를 같게 둔다.
  - 리스트 `"[int, string]"`: 항목 수가 정해짐 (8개까지 · 항목은 int · float · string · bit) → C 에서는 항목마다 인자 하나 (`int a, const char *b`).
  - 리스트 `"[int, ...]"`: 몇 개든 (0개도 · `...` 는 이 꼴로만) → 배열과 개수 (`const int *items, int n` · float 은 `const double *` · string 은 `const char *const *`).
  - 행렬 `"matrix[2, 3]"` → `const double *m` (행 순서). 크기 자리의 `...` 는 아무 크기이고, 그 크기가 뒤에 붙는다 (`matrix[..., 3]` → `const double *m, int rows`).
  - 리스트 인자는 list · compound 변수와 `[ ]` 를 받고, 행렬 인자는 행렬만 받는다. 검사 때 아는 것 (형식 · `[ ]` 의 항목 수 · 행렬 크기) 은 검사기가, 나머지 (항목 수 · 항목 형식) 는 실행할 때 그 줄에서 오류를 낸다 — 웹 (`jbxArg`) 과 EXE (`run.c` 의 `ext_call`) 가 같은 문구. int 항목은 소수점 아래를 버린다.
  - C 에서 인자는 모두 합쳐 64칸까지 (리스트 항목 · 개수 · 크기 포함). 웹에서는 인자를 `jdh_scratch` (64KB 를 넘으면 malloc) 에 넣는다.
  - 시험: `tests/libs/Lists` · `tests/fixtures/lists-main.jb` 를 웹 (`tests/dev.mjs`) 과 EXE (CI) 가 같이 돌린다.
- `.jbx` 에는 `lib.wasm` 이 반드시 있어야 한다 (`jdh build exe` 가 init · frame · stop 이 있는지를 거기서 읽음 — 없으면 오류).
- 명령어는 선언에 `"returns"` (int · float · string · bit · compound) 가 있으면 값을 돌려준다 (엔진 1.8 · C 는 `JDH_FUNCTION(형식, 이름, …)` · 식 안에서 `별칭.명령어(…)` · 문장으로 부르면 버림 · 웹 `JBEXT.call` · EXE `run.c` 의 `ext_invoke` · 생성 표의 `JdhCmd.rt`). "값" (`별칭.값이름`) 도 그대로 · 웹 · EXE 모두 바로 새 값. 시험: `tests/libs/Ret` · `tests/fixtures/ret-main.jb` (웹 · CI).
- `.jbx` 형식: `"JBLX"` · u32 개수 · (u32 경로 길이 · 경로 · u32 크기 · 내용)… — 안에 `jdl.json` · `lib.wasm` · `native/*.c` · `doc/*`. (`"JBX1"` 은 `jaw.exportFile` 의 난독화 파일이 쓰는 표시라 쓰지 않는다.)
- 결정 기준은 실행 성능이다. 단 격리는 안전을 우선한다.
- 화면 문구 (안내 · 알림 · 창 제목 · 네이티브 `TR` 과 웹 `I18N`) 는 **합니다체** 로 쓴다 ("저장했습니다" · "먼저 정지하십시오" · "저장하겠습니까?") — 해요체 (~세요 · ~까요) · ~함 꼴은 쓰지 않는다. 단추 · 메뉴 · 상태 표시 (저장됨 · 없음) · 자동완성 설명은 짧은 말 그대로. 언어의 오류 메시지 · 내장 설명서는 예전 문체 그대로.
- 실행 성능 (실행기 · 웹 · EXE 같은 규칙 · 뜻은 그대로): ① var 가 없는 블록 (반복 몸통 등) 은 새 환경 없이 (`block` · `NodeList.decl` / `list.decl`) ② 변수 자리 캐시 — 노드에 (환경 id · 그 환경의 변수 수 · 자리) 를 두고 같으면 그대로 (`slot_of` · `slotOf` · `Env.id` · 다시 선언하면 같은 자리 `def`) — 바깥 환경은 안쪽이 도는 동안 새 변수가 생기지 않음 · goTo 로 같은 블록의 var 앞으로 돌아가면 변수 수가 달라 다시 찾음 ③ EXE: 숫자 식은 값을 만들지 않고 double 로 (`evn` · `binNum` · 숫자 대입) · `i32` 는 범위 안이면 바로 · `s = s + "글자"` (오른쪽이 글자 · 숫자 · 변수) 는 그 자리에 이어 붙임 ④ 웹: `return(값)` · `break()` · `return()` 은 큰 `callFn` 을 거치지 않음 (거기서 throw 하면 V8 이 매우 느림 — 호출 1번에 약 9µs). 측정 (로컬 Linux · 같은 프로그램 · 결과 같음): EXE 795 → 324ms · 웹 4087 → 약 1030ms (함수 30만 번 2774 → 300ms). 시험: 최적화 전후 실행기로 같은 프로그램 (그늘진 변수 · goTo · 재귀 · 리스트 · 문자열 · 행렬) 을 돌려 줄이 같음 (저장소의 시험은 아님) · `tests/dev.mjs` · CI.
- 웹 판 코드 칸 그리기 (`render`): 줄마다 색칠 결과를 기억하고 (`HL_CACHE` · 여러 줄 주석은 상태를 넘김) 64줄 덩어리 (`.hlc` · 블록 · `contain`) 중 바뀐 것만 갈아 끼운다 · 줄 번호는 늘고 준 만큼만 · 줄 높이는 창 크기가 바뀔 때만 다시 잼 · 자동완성의 파일 읽기 (`acSyms`) 는 글자가 같으면 다시 하지 않음. 휠은 `wheelNow` 로 브라우저의 부드러운 스크롤 없이 바로 옮긴다 (코드 칸 · 로그).
- 웹 판 에디터 (Lite · Dev.) 도 IntelliJ 꼴: 색은 `:root` (기본 = 회색 강조 · `[data-ui=dark]` 더 어둡게 · `[data-ui=light]` 흰 바탕 + 짙은 글자 색 · 테두리는 `--bd` · `--bd2`) · 글자 색 (`#hl` · 로그 · 파일 표식) 은 원래 JawBreaker 색 (`--pink` · `--mint` · `--yellow` · `--violet` · `--code`) · 둥근 정도 4px · 그라데이션 · 그림자 빛 · 로고 움직임 없음. 시작 화면은 IntelliJ 시작 창 꼴 (왼쪽 막대 · 오른쪽 단추 + 「계속하기」 목록 · 좁은 화면은 위아래로).
- 에디터의 화면 글자는 5개 언어 (ko · en · ja · zh-CN · zh-TW) 다. 새 문구는 `I18N_EN` 과 `I18N_X` 의 같은 자리에 넣는다.

## 작업 방식

- 에디터를 고치면: `python3 editor/build.py` → `node tests/dev.mjs` · `node tests/lite.mjs` (Playwright 필요 · `PW` 와 `CHROME` 환경 변수로 위치 지정 가능).
- 라이브러리 굽기 시험: `JDH_ZIG="python3 -m ziglang" JDH_SDK=sdk ./jdh lib build tests/libs/Counter` (`pip install ziglang`).
- Windows 에서만 확인되는 것은 GitHub Actions 로 확인한다. 전체 시험 (`build.yml` · 약 10분) 은 **큰 변화에서만** 돈다: 버전 태그 · 직접 실행 (Run workflow) · main 에 올린 커밋 메시지에 `[full-ci]` 가 있을 때 (같은 브랜치에 새로 올리면 앞의 것은 취소). 사소한 화면 수정은 `shots.yml` (창 그림만 · 작업 브랜치에 jbdev.c 를 올리면 돎) 로 확인하고 캡처를 보낸다. 도구 (llvm-mingw · zig · SDL2) 와 zig 컴파일 캐시는 actions/cache 로 다시 씀.
- 확인하지 못한 것은 확인하지 못했다고 말한다.
- 설계에서 벗어나는 결정은 먼저 묻는다.
- 릴리스 게시처럼 밖으로 공개되는 일은 요청받았을 때만 한다.

## 다른 언어와의 호환 (설계 확정 · 만드는 중)

- **.jbx 는 C 와 같은 믿음**: 격리 (워커 · iframe) 없이 엔진과 같은 스레드에서 돌고 명령어가 값을 바로 돌려준다 (jdl.json 명령어의 `"returns"`). 신뢰 확인 창은 남긴다 (처음 넣을 때 한 번 · 문구는 "격리 없음").
- **C 는 하위 언어** (Kotlin ↔ Java 꼴): `Use c "lib/x.c" call al;` → `JB_EXPORT` 함수를 식 · 명령으로 바로 부름. jdh 가 프로젝트와 같이 컴파일 (EXE 는 실행기와 함께 · 웹은 같은 스레드의 wasm · C 변환은 소스 그대로). 검사기가 서명을 읽어 인자 · 형식을 미리 검사.
- **C++ 도 같은 하위 언어**: `Use cpp "lib/x.cpp" call al;` (또는 .jbx 의 `native/*.cpp`) — `zig c++` 로 같이 컴파일 · 내보내는 함수는 `extern "C"` (jdh.h 가 감쌈 · `JB_EXPORT` 도 extern "C") · 예외는 C 경계를 넘지 않게 잡아서 오류로 (`jdh_error`). 웹은 wasm32-wasi 의 libc++ (예외 끔).
- **C# 은 둘 다**: ① 백엔드 (따로 도는 C# 프로그램 · JSON Lines · 웹 · EXE · 도우미 `JdhBridge.cs`) ② EXE 에서는 하위 언어로도 — `Use cs "lib/X.cs" call al;` · `[UnmanagedCallersOnly(EntryPoint = "…")]` 정적 메서드를 jdh 가 .NET NativeAOT 로 네이티브 DLL 로 만들어 같은 프로세스에서 바로 부름 (.NET SDK 필요 · 웹 · HTML · APK 에서는 "EXE 에서만" 검사 오류).
- **JS 는 백엔드로만**: 게임 안에 넣지 않고 따로 도는 프로그램 (Node 등) 으로 돌며 아래 규약으로 주고받음.
- **밖의 프로그램과 통신**: JSON Lines 규약 (`{"t":"call","id","fn","args"}` · `{"t":"ret","id","v"}` · `{"t":"ev","name","v"}` · 값은 data · compound 의 JSON 규칙). 통로 = localhost WebSocket (`jaw.connect` · 웹 · EXE) · 자식 프로세스 표준 입출력 (`jaw.spawn` · EXE 만). 웹은 처음 접속할 때 묻는다.
- 된 것: A1 명령어 돌려주는 값 · A2 웹 같은 스레드 · B C · C++ 하위 언어 (`jdh.c` 의 `srcLibs` — 코드의 `Use c|cpp "경로"` 를 찾아 `JB_EXPORT` 선언 (int · bool · double · const char * · void) 을 읽고 `build/jdh/src/<id>/` 에 jdl.json · `jb_wrap.c` 를 만들어 굽기 · 바뀌지 않으면 다시 굽지 않음 (`.key`) · EXE 는 같이 링크 (C++ 가 있으면 `zig c++`) · HTML · APK 는 `lib/<id>.jbx` 자리로 넣음 · id = `src_` + 경로 (`srcId` · `srcLibId`) · 내 코드라 신뢰 창 없이 files.read · network 허락 · 웹 에디터에서 굽지 않은 소스는 검사 오류 · 시험: `tests/fixtures/sub-*` (웹 · CI)).
- C 통신 (된 것): jawbreaker 명령 `jaw.connect("이름", "ws://…")` (웹 · EXE · 기다리지 않음) · `jaw.spawn("이름", "명령", ["인자", …])` (EXE 만 · 표준 입출력 · 웹은 실행 오류) · `jaw.emit(이름, 알림, 값)` · `jaw.ask(이름, 함수, [인자…]) as ("변수")` (10초까지 기다림 · 받는 변수 형식으로 · 백엔드의 err 는 그 줄 오류) · `jaw.receive(이름) as ("compound 변수")` (→ [이름, 값]) · `jaw.disconnect(이름)` · 식 `jaw.peerOn` (bit) · `jaw.peerMsgs` (int). `call` 은 키워드라 `ask` · `emit` 으로. 웹 = `execProgram` 의 `peers` (`peerMsg` · `peerVal` · 실행이 끝나면 닫음) · EXE = `runtime/src/peer.c` (WebSocket 은 net.c 의 클라이언트 · spawn 은 Windows `CreateProcessW` + 파이프 · 그 밖 fork · 읽기 스레드) · C 변환은 거부. 도우미 `sdk/bridge/` (`jdh_bridge.js` · `jdh_bridge.py` · `JdhBridge.cs` · 설치본 `sdk\bridge\`) — JS · Python 은 표준 입출력 · WebSocket 모두 시험 (`tests/peer_back.js` · `.py`), C# 은 .NET 이 없어 확인하지 못함. EXE 는 게임 창이 열려 있는 동안 연결이 남음 (웹은 실행이 끝나면 닫음 — 차이). 시험: `tests/fixtures/peer-main.jb` · `peer-spawn-main.jb` (웹 · CI).
- D C# 하위 언어 (만듦 · Windows CI 로만 확인): `Use cs "lib/X.cs" call al;` — `jdh.c` 의 `csBuild`: `[JbExport]` 를 붙인 public static 메서드 (int · bool · double · string · void · 클래스 · namespace 를 읽어 `global::NS.Class.Method`) → `build/jdh/src/<id>/` 에 csproj (net8.0 · PublishAot · NativeLib Shared · win-x64) · 받침 `JbExports.g.cs` (`[UnmanagedCallersOnly(EntryPoint = "jbcs_이름")]` · 문자열은 UTF-8 · 예외는 잡아 `jbcs__err` 로 → C 쪽 `chk` 가 `jdh_error` = 그 줄 오류 · `JbExportAttribute` 도 여기서 정의) → `dotnet publish` → `<id>.dll` · `jb_wrap.c` (LoadLibrary 로 실행 파일 옆 DLL · GetProcAddress) 와 jdl.json (`"lang": "cs"` · wasm 없음) 을 .jbx 로 → build exe 가 다른 라이브러리처럼 링크 · DLL 은 `csCopyDlls` 로 실행 파일 옆에. HTML · APK · 웹 에디터는 "EXE 에서만" 오류 (`srcLibs(…, allowCs)`). .NET SDK 가 없으면 jdh 가 안내. 시험: `tests/fixtures/sub-Calc.cs` · `sub-cs-main.jb` (CI 만 · 이 컨테이너에는 .NET 이 없어 받침 생성 · C 쪽 컴파일까지만 확인).
- E1 C → JB 부르기 (된 것): `jdh_call("별칭.함수", "[인자 JSON]", out, n)` (+ `jdh_call_num`) — JB 가 부른 명령어 · 값 안에서만 (EXE `EXT_NODE` · 웹 `L.cur`) · 부를 .jbl 은 어딘가에서 `Use` 해야 함 · 돌려준 값은 JSON 으로 out · 길이 (없는 함수 = -1) · host 함수 `call` (권한 없음). 시험: `tests/libs/Ret` 의 viaJb · greetJb · `tests/fixtures/retcall-*` (웹 · EXE).
- E2 `Use c` 의 리스트 · 행렬 · compound (된 것): jdh.h 의 typedef `jb_ints` · `jb_floats` · `jb_strs` (+ `int` 개수) · `jb_matrix` (+ `int rows, int cols`) · `jb_json` (compound 를 JSON 글자로 · 돌려주는 형식으로도) → `cType` 이 jdl 의 `[int, ...]` · `matrix[..., ...]` · 새 인자 형식 `compound` (`PK_JSON` · 엔진 1.8) 로. 시험: `sub-m.c` 의 isum · fmean · chars · trace · echo · mk (웹 · EXE).

## 남은 일 (순서대로)

1. 창을 띄우는 게임 (DisPlayer) 을 `jdh build exe` 로 만든 EXE 의 실제 화면 확인 (CI 는 dummy 화면에서 실행 · 화면 저장까지만)
2. APK 에서의 라이브러리 동작 확인
3. `jbdev.exe` (네이티브 에디터) 설치 후 실제 PC 에서의 동작 확인 (설치 · PATH · 바로 가기 · 창 · 한글 입력 · 화면 배율)

## 아직 확인하지 못한 것

- 설치 파일을 실제 PC 에서 실행한 적이 없다.
- 격리 방식 (권한을 뺀 프레임 안의 워커) 은 헤드리스 Chrome 에서만 확인했다. Edge 앱 창 · Android WebView 는 미확인.
- 번역 (ja · zh-CN · zh-TW) 은 원어민 검수를 받지 않았다.
- data 형식: 에디터의 "EXE 로 내보내기" 에 든 미리 만든 실행기 (`jbrt-win`) 는 다시 만들지 않아 이 기능이 없다 (`jdh build exe` 는 됨).
- `run.bat`: 실제 PC 에서 두 번 눌러 본 적은 없다 (CI 에서 cmd 로 실행 · 콘솔 프로그램만).
- APK (`jdh build apk`): 실제 Android 기기에 설치해 본 적이 없다 (CI 는 apksigner · aapt 로 검사만). 웹 판 키로 만든 APK 가 웹 판 APK 위에 업데이트로 설치되는지도 기기에서 확인하지 못했다.
- 네이티브 에디터의 새 모양: CI 창 그림으로만 봤다 (실제 PC 의 화면 배율 · 한글 입력 · 메뉴 · 콤보 상자 어두운 모양은 미확인).
- 서버 보호 (0.8.8): Linux 소켓 빌드로만 점검 · 시험했다 (Windows 의 SChannel TLS · 쓰기 스레드와 TLS 읽기가 같은 연결을 같이 쓰는 경우는 CI 의 https · wss 시험뿐). Origin · Host 확인은 없다 (127.0.0.1 서버에 브라우저의 다른 사이트가 ws 로 붙을 수 있음 — 라이브러리가 `jdh_req_info` 의 머리로 직접 볼 수 있음).
- 서버 (`server`): 실제 PC 의 방화벽 창 (모든 주소로 열 때) · 다른 PC 에서의 접속 · 공인 인증서 (Let's Encrypt 등) 로 연 https · 브라우저에서의 wss 접속은 확인하지 못했다 (CI 는 같은 PC 의 127.0.0.1 · 스스로 서명한 인증서).
- 네트워크: https · wss (실제 인터넷의 서버) 는 확인하지 못했다 (시험은 로컬의 http · ws 서버). APK 에서의 네트워크 (INTERNET 권한) 도 미확인.
- 업데이트: 실제 GitHub 릴리스에서 받는 것 · 변경 목록 방식의 실제 릴리스 간 업데이트 (0.8.6 → 다음) · `jbdev.exe` 의 "업데이트하시겠습니까?" 창은 확인하지 못했다 (CI 는 로컬 HTTP 서버로 `jdh update` 만 시험 · 릴리스를 게시한 적이 없음).
