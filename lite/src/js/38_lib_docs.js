/* ===================== Project file system (DOM 없음) ===================== */
const BUILTIN = 'jawbreaker.jbl'; // 가상 파일 (내장 라이브러리 설명서, 읽기 전용)
const DIS_DOC = 'DisPlayer.jbl'; // 가상 파일 (DisPlayer 설명서, 읽기 전용)
const COL_DOC = 'colliders.jbl'; // 가상 파일 (colliders 설명서, 읽기 전용)
const CAN_DOC = 'Canvas.jbl'; // 가상 파일 (Canvas 설명서, 읽기 전용)
const MAG_DOC = 'Magellan.jbl'; // 가상 파일 (Magellan 설명서, 읽기 전용)
const SND_DOC = 'soundMaster.jbl';
const STORE_DOC = 'Store.jbl',
  PJ_DOC = 'PageJaw.jbl'; // 가상 파일 (Store 설명서, 읽기 전용)
const ZER_DOC = 'Zerver.jbl'; // 가상 파일 (Zerver 설명서, 읽기 전용)   // 가상 파일 (soundMaster 설명서, 읽기 전용)
const CAM_DOC = 'SeongBin.jbl'; // 가상 파일 (SeongBin 설명서, 읽기 전용)
const OJE_DOC = 'obJector.jbl',
  YUN_DOC = 'YunMint.jbl',
  BOX_DOC = 'jook.jbl',
  WAK_DOC = 'wakppuBall.jbl',
  FLW_DOC = 'Fluwery.jbl',
  SFK_DOC = 'SteamFunk.jbl'; // 가상 파일 (3D 설명서, 읽기 전용)
const isDoc = n =>
  n === PJ_DOC ||
  n === SFK_DOC ||
  n === FLW_DOC ||
  n === WAK_DOC ||
  n === OJE_DOC ||
  n === YUN_DOC ||
  n === BOX_DOC ||
  n === STORE_DOC ||
  n === ZER_DOC ||
  n === BUILTIN ||
  n === DIS_DOC ||
  n === COL_DOC ||
  n === CAN_DOC ||
  n === MAG_DOC ||
  n === SND_DOC ||
  n === CAM_DOC;
const PJ_SRC = `// PageJaw — 웹페이지 만들기 내장 라이브러리 (읽기 전용 설명서) · 위에서 아래로 쌓는 스크롤 페이지 (0.10.0a)
//   Use PageJaw call pj;
//
// ── 블록 쌓기 (run{} 안 · 부른 차례대로 위에서 아래로) ──
//   pj.addTitle("id", "제목");                 큰 제목
//   pj.addText("id", "글");                    문단 (긴 글은 칸 너비에 맞춰 줄을 바꿈)
//   pj.addImage("id", "그림.png", 너비);        프로젝트 안의 그림 (너비 px · 0 = 원래 크기 · 칸보다 크면 칸에 맞춤)
//   pj.addLink("id", "글", "https://…");       누르면 브라우저로 주소를 엶
//   pj.addButton("id", "글");                  단추 → 식 pj.isClicked("id") 로 확인
//   pj.addSpace(높이);                         빈 칸 (px · 4000 까지 · id 없음)
//   pj.addCanvas("id", [너비, 높이]);          게임 화면 칸 (16 ~ 4096 px · 페이지에 하나만)
//   · 페이지 칸의 너비는 720 px (가운데 정렬) · id 는 페이지 안에서 겹치면 안 됨
//
// ── 바꾸기 ──
//   pj.setText("id", "새 글");                 제목 · 글 · 링크 · 단추의 글을 바꿈 ("%변수%" 그대로 됨)
//   pj.setColor("id", "#e5534b");              글자색 (단추는 바탕색) · "#rgb" 나 "#rrggbb"
//   pj.removeItem("id");                       그 블록을 뺌 (없으면 아무 일도 없음)
//   pj.clearPage();                            모두 지움
//   pj.setPageTitle("탭 제목");                창 · 브라우저 탭의 제목
//   pj.setPageColor("#배경", "#글자");          페이지 바탕색과 기본 글자색
//   pj.scrollTo("id");                         그 블록이 보이게 스크롤
//
// ── 식 (값) ──
//   pj.isClicked("id")    단추가 눌렸으면 1 (읽으면 한 번 지움 · 여러 번 누르면 그 횟수만큼 1)
//   pj.viewingX · pj.viewingY   (float) 지금 보는 자리 · 처음 (맨 위 · 왼쪽) = 0, 0 · 한 화면 (창 너비 · 높이) = 1
//                                예: 0.5 = 반 화면 내려옴 · 2 = 두 화면 내려옴
//   pj.pcdX · pj.pcdY     (int) 페이지 좌표 (pcd) — 페이지 맨 위 · 왼쪽 = 0 · 오른쪽 · 아래로 px 가 커짐 · 보는 곳의 왼쪽 위
//
// ── 게임 화면 칸 (addCanvas) ──
//   · 블록이 하나라도 있으면 페이지 모드 — DisPlayer · Canvas · obJector 화면은 addCanvas 칸 안에만 그려짐 (칸이 없으면 게임 화면 없음)
//   · 칸 안의 좌표 · can.MouseX · Y 는 보통 게임 화면과 같음 (칸 가운데 = 0, 0)
//
// ── 페이지 좌표 (pcd) ──
//   게임 좌표와 다른 좌표 체계 — 페이지 맨 위 · 왼쪽이 0, 0 이고 아래로 갈수록 y 가 커지는 정수 px
//
// ── 어디서 어떻게 보이나 ──
//   EXE · Dev. ▶ : 창 안에 같은 배치로 그림 · 휠 · 끌기 · 스크롤 막대로 내림
//   HTML (jdh build html) · APK : 진짜 HTML 요소 (글자 선택 · 복사 · 브라우저 스크롤)
//   Lite (웹 판) : HTML 과 같음
//
// ── 예 ──
//   Use jawbreaker call jaw;
//   Use PageJaw call pj;
//   run{
//       pj.addTitle("t", "내 블로그");
//       pj.addText("a", "안녕하세요. 아래에서 바로 게임을 해 볼 수 있습니다.");
//       pj.addCanvas("game", [480, 270]);
//       pj.addButton("like", "♥ 좋아요 0");
//       var int call n = 0;
//       loop [1]{
//           if [pj.isClicked("like")]{ n = n + 1; pj.setText("like", "♥ 좋아요 %n%"); }
//           jaw.wait(30);
//       }
//   }
`;
const PJ_SRC_EN = `// PageJaw — built-in web page library (read-only reference) · a scrolling page stacked top to bottom (0.10.0a)
//   Use PageJaw call pj;
//
// ── Stacking blocks (inside run{} · top to bottom in call order) ──
//   pj.addTitle("id", "Title");                big heading
//   pj.addText("id", "text");                  paragraph (long text wraps to the column width)
//   pj.addImage("id", "pic.png", width);       an image in the project (width px · 0 = original size · shrunk to fit the column)
//   pj.addLink("id", "text", "https://…");     opens the address in the browser when clicked
//   pj.addButton("id", "text");                button → check it with the expression pj.isClicked("id")
//   pj.addSpace(height);                       empty space (px · up to 4000 · no id)
//   pj.addCanvas("id", [width, height]);       game screen slot (16 ~ 4096 px · only one per page)
//   · the page column is 720 px wide (centred) · ids must be unique within the page
//
// ── Changing ──
//   pj.setText("id", "new text");              changes the text of a title · text · link · button ("%var%" works)
//   pj.setColor("id", "#e5534b");              text colour (background for buttons) · "#rgb" or "#rrggbb"
//   pj.removeItem("id");                       removes that block (nothing happens if it does not exist)
//   pj.clearPage();                            removes everything
//   pj.setPageTitle("tab title");              title of the window · browser tab
//   pj.setPageColor("#bg", "#text");           page background and default text colour
//   pj.scrollTo("id");                         scrolls so that the block is visible
//
// ── Expressions (values) ──
//   pj.isClicked("id")    1 if the button was clicked (reading clears one click · several clicks give 1 that many times)
//   pj.viewingX · pj.viewingY   (float) where you are looking now · start (top · left) = 0, 0 · one screen (window width · height) = 1
//                                e.g. 0.5 = half a screen down · 2 = two screens down
//   pj.pcdX · pj.pcdY     (int) page coordinates (pcd) — page top · left = 0 · px grow to the right · downward · top-left of the view
//
// ── Game screen slot (addCanvas) ──
//   · with at least one block the program is in page mode — DisPlayer · Canvas · obJector draw only inside the addCanvas slot (no slot = no game screen)
//   · coordinates and can.MouseX · Y inside the slot are the same as on a normal game screen (slot centre = 0, 0)
//
// ── Page coordinates (pcd) ──
//   a coordinate system separate from game coordinates — page top · left is 0, 0 and y grows downward, in integer px
//
// ── Where it shows and how ──
//   EXE · Dev. ▶ : drawn in the window with the same layout · scroll with the wheel · dragging · the scroll bar
//   HTML (jdh build html) · APK : real HTML elements (text selection · copy · browser scrolling)
//   Lite (web edition) : same as HTML
//
// ── Example ──
//   Use jawbreaker call jaw;
//   Use PageJaw call pj;
//   run{
//       pj.addTitle("t", "My blog");
//       pj.addText("a", "Hello. You can play the game right below.");
//       pj.addCanvas("game", [480, 270]);
//       pj.addButton("like", "♥ Like 0");
//       var int call n = 0;
//       loop [1]{
//           if [pj.isClicked("like")]{ n = n + 1; pj.setText("like", "♥ Like %n%"); }
//           jaw.wait(30);
//       }
//   }
`;
const STORE_SRC = `// Store — 저장 내장 라이브러리 (읽기 전용 설명서) · 서버의 사용자 · 점수 · 기록 등을 꺼져도 남게
//   Use Store call db;
//
// ── 이름 → 값 (모음 · 키) ──
//   db.set("users", "lee", 값);           모음 users 에 키 lee 로 넣음 (있으면 바꿈 · 값은 숫자 · 글자 · 리스트 · compound)
//   db.get("users", "lee") as ("v");      꺼냄 → 받는 변수의 형식으로 (없으면 그 형식의 기본값: 0 · "" · [])
//   db.remove("users", "lee");            지움
//   db.keys("users") as ("k");            키 목록 → compound ["lee", "kim", …]
//   식: db.has("users", "lee") (있으면 1) · db.count("users") (키 수)
//
// ── 차례로 쌓기 (기록 · 채팅) ──
//   db.append("log", 값);                 맨 뒤에 덧붙임
//   db.items("log") as ("c");             쌓인 것 모두 → compound · 식: db.length("log") (쌓인 수)
//   db.clear("log");                      그 모음을 모두 지움 (키 · 쌓인 것 · 파일)
//
// ── 일부만 · 한 칸만 (글이 많은 게시판 · 긴 기록) ──
//   db.itemsRange("log", 시작, 개수) as ("c");   쌓인 것의 일부 → compound (번호는 1 부터 · 음수 = 뒤에서: -20, 20 = 마지막 20개)
//   db.keysRange("users", 시작, 개수) as ("k");  키 목록의 일부 (넣은 차례)
//   db.itemAt("log", 번호) as ("v");            쌓인 것 하나 (-1 = 마지막 · 없으면 기본값)
//   db.update("posts", "123", "views", 값);     [["이름", 값], …] 꼴 값의 한 칸만 바꿈 (없으면 덧붙임 · 키가 없으면 새로 만듦)
//   db.flush("log");                            지금까지 쓴 것을 디스크까지 확실히 (EXE · 보통은 안 써도 됨)
//
// ── 어디에 저장되나 ──
//   EXE (jdh run · 서버 EXE · 게임 EXE): 실행 폴더의 data/<모음>.json + data/<모음>.log (jdh run 은 build/jdh/run/<이름>_data/data · EXE 는 <EXE 이름>_data/data)
//     · 쓸 때마다 .log 에 한 줄만 덧붙임 (모음이 커도 빠름) · .log 가 .json 보다 커지면 .json 으로 합침 (.tmp 에 쓴 뒤 바꿔 넣음)
//     · 쓰는 도중 꺼져도 마지막 한 줄만 잃음 · 파일 가운데가 깨졌으면 그 줄 오류
//   웹 · HTML · APK: 그 기기의 브라우저 저장 공간 (프로젝트 이름마다 따로 · 지우면 사라짐)
//   · 모음 이름은 글자 · 숫자 · _ · - (64자까지) · 값은 JSON 으로 한 번 돌려 넣음 (행렬 → 목록 · data → 16진수 글자)
//   · 비밀번호는 그대로 넣지 말고 sha256Str(randomToken(16) + 비밀번호) 처럼 섞어서`;
const STORE_SRC_EN = `// Store — built-in storage library (read-only reference) · keep a server's users · scores · logs after it stops
//   Use Store call db;
//
// ── name → value (collection · key) ──
//   db.set("users", "lee", value);        put under key lee in collection users (replaces · numbers · text · list · compound)
//   db.get("users", "lee") as ("v");      read → into the receiving variable's type (missing → that type's default: 0 · "" · [])
//   db.remove("users", "lee");            delete
//   db.keys("users") as ("k");            the keys → compound ["lee", "kim", …]
//   expressions: db.has("users", "lee") (1 if present) · db.count("users") (number of keys)
//
// ── appending in order (logs · chat) ──
//   db.append("log", value);              add at the end
//   db.items("log") as ("c");             everything appended → compound · expression: db.length("log") (how many)
//   db.clear("log");                      clear the whole collection (keys · items · file)
//
// ── part of it · one field (big boards · long logs) ──
//   db.itemsRange("log", start, count) as ("c");   part of what was appended → compound (numbers start at 1 · negative = from the end: -20, 20 = last 20)
//   db.keysRange("users", start, count) as ("k");  part of the key list (in insertion order)
//   db.itemAt("log", n) as ("v");                  one appended item (-1 = last · missing → default)
//   db.update("posts", "123", "views", value);     change one field of a [["name", value], …] value (added if missing · key created if missing)
//   db.flush("log");                               make sure everything written so far is on disk (EXE · usually not needed)
//
// ── where it is stored ──
//   EXE (jdh run · server EXE · game EXE): data/<collection>.json + data/<collection>.log in the run folder (jdh run: build/jdh/run/<name>_data/data · EXE: <EXE name>_data/data)
//     · each write appends one line to .log (fast even for big collections) · when .log grows past .json they are merged into .json (written to .tmp, then swapped in)
//     · stopping while writing loses at most the last line · a file broken in the middle is an error on that line
//   web · HTML · APK: that device's browser storage (separate per project name · gone if cleared)
//   · collection names: letters · digits · _ · - (up to 64) · values go through JSON once (matrix → list · data → hex text)
//   · never store passwords as they are — mix them, e.g. sha256Str(randomToken(16) + password)`;
const ZER_SRC = `// Zerver — 네트워크 · 서버 · 웹 API 내장 라이브러리 (읽기 전용 설명서)
//   Use Zerver call zer;   (예전 jaw.connect · jaw.host … 는 모두 zer. 로 옮겼습니다)
//
// ── 밖의 프로그램 (백엔드) 과 주고받기 — JS · Python · C# 등 ──
//   zer.connect("p", "ws://127.0.0.1:7000");   따로 띄운 백엔드에 연결 (웹 · EXE · 기다리지 않음)
//   zer.spawn("p", "node", ["back.js"]);       프로그램을 띄워 표준 입출력으로 연결 (EXE 만)
//   zer.ask("p", "score", [3, 4]) as ("v");    백엔드의 함수를 부르고 답을 v 에 (10초까지 기다림)
//   zer.emit("p", "hit", [10, 20]);            알림을 보냄 · zer.receive("p") as ("e"); 다음 알림을 기다림 → e = [이름, 값]
//   zer.disconnect("p");   식: zer.peerOn("p") (연결됨 1) · zer.peerMsgs("p") (쌓인 알림 수)
//   zer.ping("p")   서버까지의 핑 ms (클라이언트 · connect · spawn · -1 = 아직 모름 · 처음 물은 뒤부터 2초마다 잼 · 서버는 jb · node · python · C# 도우미 모두 답함)
//   백엔드 쪽 도우미: JDH 설치 폴더의 sdk/bridge (jdh_bridge.js · jdh_bridge.py · JdhBridge.cs)
//
// ── 서버 (server.bat) — HTML · APK · EXE 게임이 zer.connect 로 접속 ──
//   만들기: 새 프로젝트 → 「새 서버」 (JawBreaker · Node.js · Python) · 명령은 jdh new server 이름 [jb | node | python] (있는 프로젝트 폴더면 그 프로젝트를 서버로 지정)
//           서버 프로젝트 = main 이 server.jb · server.js · server.py · server.bat 으로 돎 (run.bat 없음 · 두 번 누르거나 Dev. 의 ▶ · 주소가 창에 나옴 · Ctrl+C 로 끝) · 게임은 다른 프로젝트 (「새 프로그램」)
//           평소에는 이 프로젝트 폴더에서 server.bat (또는 Dev. 의 ▶) — 고친 코드 · 설정이 바로 반영됨
//           서버 EXE (다른 PC 에 하나로 건넬 때): jdh build exe 로 서버 프로젝트를 EXE 하나로 (server.bat 처럼 콘솔 창 · dis 를 쓰면 모니터 창 · serverSettings.json 은 EXE 옆 파일이 먼저)
//             node · python 서버도 됨 — EXE 가 프로젝트를 <이름>_data/ 에 풀고 그 PC 의 node · python 으로 돌림 (상호 운용 · 깔려 있어야 함)
//   jb 서버 (EXE 실행기 · 웹 · HTML · APK 에서는 열 수 없음):
//   zer.host("srv", 7000);                     서버를 엶 (모든 주소 · 같은 네트워크의 휴대폰도 · 처음이면 방화벽이 물을 수 있음)
//   zer.receive("srv") as ("m");               다음 것을 기다림 → m = [종류, 연결번호, 이름, 값, 요청번호]
//                                · 종류: "open" (이름 = 보낸 곳) · "close" · "ev" (알림 · 값) · "call" (함수 · 값 = [인자] · 요청번호)
//   zer.reply("srv", m[5], 값);   zer.replyErr("srv", m[5], "메시지");   ask 에 답함 (오류면 그 클라이언트의 그 줄 오류)
//   zer.emit("srv", "알림", 값);  모두에게 · zer.emitTo("srv", 연결번호, "알림", 값);  한 명에게 · zer.disconnect("srv"); 닫음
//   게임 (클라이언트): zer.connect("srv", "ws://192.168.0.5:7000"); 그다음은 위의 ask · emit · receive 그대로
//   · APK 는 zer.connect 가 있으면 인터넷 권한 · ws:// 허용을 넣음 · https 로 연 페이지는 ws:// 에 접속하지 못함 (wss:// 필요)
//   HTTP: 브라우저 · curl 의 요청도 받음 → m = ["http", 0, 경로, [방법, 본문, 머리], 요청번호] · zer.reply = 200 · zer.respond("srv", m[5], 404, "없음");
//   (0.10.1) 답에 머리 붙이기 · 받은 머리 읽기 (로그인 · 쿠키 · 다른 주소로 보내기)
//     zer.setHeader("srv", m[5], "Set-Cookie", "sid=" + 토큰 + "; HttpOnly; Secure; SameSite=Lax; Path=/");   reply · respond 앞에 (여러 번 = 여러 줄)
//     zer.setHeader("srv", m[5], "Location", "/me");  zer.respond("srv", m[5], 302, "");   다른 주소로 보내기
//     zer.setHeader("srv", m[5], "Content-Type", "text/html; charset=utf-8");   정하면 엔진의 Content-Type 대신 · Cache-Control 등도
//     zer.getCookie(m[4][3], "sid") · zer.getHeader(m[4][3], "User-Agent")   받은 머리에서 (없으면 "" · 이름은 대소문자 무시)
//     · Content-Length · Connection · Transfer-Encoding 은 엔진이 정함 · 값에 줄바꿈 넣기 안 됨 (오류) · 이미 답한 요청이면 아무것도 안 함
//     · 쿠키는 정적 파일과 같은 서버 (zer.serve) 에서 쓰면 간단함 · 다른 주소의 페이지가 쿠키를 보내려면 zer.cors 에 그 주소를 적음 ("*" 로는 안 됨)
//   일 나누기: jaw.setup("chat.jb"); 로 띄운 파일에서 zer.receiveFor("srv", "chat") as ("m");  그 키만 (종류 · 함수 · 알림 · HTTP 경로 · [키, …])
//   zer.reconnect("srv");   같은 주소로 다시 (끊긴 뒤 · disconnect 뒤도) · 클라이언트도 zer.receiveFor("srv", "알림") 으로 그 알림만
//   zer.handle("srv", "GET /api/score", score);   (0.10.1) 그 키 (receiveFor 와 같음 · [키, …]) 의 것을 받을 때마다 함수(m) 를 부름 — 받기 반복을 엔진이 대신
//       func string score(compound m){ returnVal("점수 " + hits); }   func(compound) string 이면 돌려준 글자로 답함 (HTTP 200 · ask 의 reply) · func(compound) 이면 직접 zer.reply · respond
//       zer.handle("srv", ["open", "close"], func(compound m){ print(m[1] + " " + m[2]); });   익명 함수도 됨 · HTTP 경로는 zer.route 로 정한 것만 그 이름 (정하지 않으면 키가 맞지 않음)
//       처리기마다 실행 하나 (run 과 같음 · 하나씩 차례로) · 글자를 돌려주는 처리기 안에서는 기다리는 명령을 못 씀 (바로 답함) · 끊겨도 오류 없이 기다림 (reconnect 하면 이어서)
//       클라이언트도: zer.handle("srv", "chat", onChat);  — 웹 (Lite · HTML) 은 클라이언트 알림만 (서버는 EXE)
//   서버가 보낸 { } → [["이름", 값], …] — c["이름"] 으로 꺼내고 c["이름"] = 값; 으로 바꿈 (없으면 덧붙임) · compound 에만
//
// ── 보안 서버 · 지키기 · API 경로 (EXE) ──
//   zer.hostTls("srv", 7443, "cert.pfx", "비밀번호");   https · wss 로 엶 (EXE · Windows · 리눅스 (OpenSSL) · 인증서는 프로젝트 파일이나 디스크) · 그 밖은 host 와 같음
//   zer.hostTls("srv", 443, "fullchain.pem", "privkey.pem");   PEM 인증서 + 개인 키 (Let's Encrypt 가 주는 꼴 · 내용으로 구분)
//     · 디스크에서 읽은 인증서는 한 시간마다 바뀌었는지 보고 바뀌었으면 새 접속부터 새 인증서 (서버를 다시 켜지 않음 · 못 읽으면 옛 것 그대로)
//   zer.limit("srv", 1048576, 20);   본문 · 메시지 최대 바이트 (0 = 기본 16MB) · 보낸 곳마다 초당 새 접속 · 연결마다 초당 메시지 (0 = 제한 없음)
//   zer.route("srv", "GET /api/score");   받을 HTTP 경로 (정하면 나머지는 404) · "/api/*" = 그 아래 모두 · 받은 것의 이름 = 이 글자 (receiveFor 의 키)
//   zer.serve("srv", "/", "public");   그 폴더의 파일을 그 경로로 (0.10.1 · GET · HEAD) — 파일이 있으면 엔진이 바로 보냄 (JB 코드의 차례를 기다리지 않음 · 밴 · route 와 상관없음) · 없으면 지금처럼 receive 로
//                                · 폴더/ = 폴더/index.html · 끝에 / 가 없는 폴더는 / 를 붙여 다시 (301) · ETag → 304 · 점으로 시작하는 이름 (.env 등) · .. 는 막음
//                                · 프로젝트 폴더로 돌리면 디스크에서 (고치면 바로) · EXE 면 EXE 에 든 파일 · 여러 경로 가능 (zer.serve("srv", "/docs", "manual"))
//   zer.cors("srv", "https://forum.example.com");   그 주소의 웹 페이지만 이 서버를 읽게 (쿠키 허용 · 여러 개는 빈칸으로) · "*" = 누구나 (기본) · "" = 끔 (같은 주소만)
//                                · 모든 답 (정적 · reply · respond · 오류) 에 엔진이 붙임 · 미리 묻기 (OPTIONS) 는 엔진이 바로 답함
//   zer.every("srv", "tick", 1000);   1초마다 receive 에 ["timer", 0, "tick", 0, 0] · zer.after("srv", "save", 5000); 5초 뒤 한 번 · zer.stopTimer("srv", "tick");
//                                · 같은 이름은 바꿈 · 10ms 이상 · 서버마다 256개 · 늦으면 한 번만 (몰아서 여러 번 넣지 않음) · 일 나누기: zer.receiveFor("srv", "timer") 를 쓰는 파일
//
// ── 서버 설정 serverSettings.json · 서버 데이터 (모니터) ──
//   {"port": 7000, "host": "0.0.0.0", "maxPacket": 1048576, "perSec": 20, "maxClients": 100, "pfx": "", "password": ""}
//     host "127.0.0.1" = 이 PC 만 · maxPacket = 패킷 (HTTP 본문 · 메시지) 최대 바이트 (0 = 16MB) · perSec = 보낸 곳마다 초당 새 접속 · 연결마다 초당 메시지 · maxClients = 동시 접속 · pfx (+ password) 또는 cert + key (PEM) = https · wss
//     jb · node · python 서버가 모두 읽음 (node · python 은 sdk/bridge 의 serve() · pfx 는 jb · node 만)
//   zer.start("srv");   serverSettings.json 대로 서버를 엶 (EXE 만) · zer.host · hostTls 도 port · pfx 를 뺀 지키기는 이 파일을 따름
//   식 (dis 로 모니터를 직접 그릴 때): zer.clients("srv") 접속 수 · zer.ping("srv") 평균 핑 ms · zer.ping("srv", 연결번호) 그 접속 (-1 = 아직 모름 · 2초마다 잼)
//     zer.conns("srv") → [[연결번호, "보낸 곳", 핑], …] · zer.stats("srv") → [["이름", 값], …] — s["clients"] · s["maxClients"] · s["maxPacket"] · s["perSec"] · s["ping"]
//       · s["received"] · s["sent"] · s["http"] · s["blocked"] (maxClients 로 막음) · s["static"] (zer.serve 가 보낸 파일) · s["queued"] · s["uptime"] (초) · s["port"] · s["tls"] · s["tlsReloads"] (인증서를 다시 읽은 횟수) · s["avgMs"] · s["p95Ms"] (최근 요청 1024 개의 평균 · 95% 가 이 안에 답함 · ms · 받은 때부터 답할 때까지) · s["slowMs"] · s["slowPath"] (가장 느렸던 것 · 200ms 를 넘으면 콘솔에 ⚠)
//     · 모니터: jaw.setup("monitor.jb"); 로 띄운 파일에서 jaw.wait(500) 마다 읽어 dis 로 그림 (zer.receive 가 기다리는 동안에도 돎)
//
// ── 웹 API 부르기 (웹 · HTML · APK · EXE) ──
//   var string call body = "";   zer.get("https://api.example.com/x") as ("body");   본문 (30초까지 기다림)
//   var compound call r = [];    zer.request("POST", "https://…", 값, "Authorization: Bearer …") as ("r");   → [상태, 본문]
//                                · 받는 변수: string = 본문 · int = 상태 · compound = [상태, 본문 (JSON 이면 값 · { } → [["이름", 값], …])]
//                                · 값이 글자가 아니면 JSON 으로 보냄 (Content-Type: application/json) · 머리는 "이름: 값" 을 줄바꿈으로
//                                · 웹 · HTML · APK 는 브라우저 규칙: 서버가 CORS 를 허용해야 읽음 · https 페이지에서 http 는 안 됨
`;
const ZER_SRC_EN = `// Zerver — built-in library for networking · servers · web APIs (read-only reference)
//   Use Zerver call zer;   (the old jaw.connect · jaw.host … all moved to zer.)
//
// ── Talking to outside programs (backends) — JS · Python · C# … ──
//   zer.connect("p", "ws://127.0.0.1:7000");   connect to a backend you started (web · EXE · does not wait)
//   zer.spawn("p", "node", ["back.js"]);       start a program and connect over stdin/stdout (EXE only)
//   zer.ask("p", "score", [3, 4]) as ("v");    call a backend function, answer into v (waits up to 10 s)
//   zer.emit("p", "hit", [10, 20]);            send an event · zer.receive("p") as ("e"); wait for the next event → e = [name, value]
//   zer.disconnect("p");   expressions: zer.peerOn("p") (1 when connected) · zer.peerMsgs("p") (queued events)
//   zer.ping("p")   ping to the server in ms (client · connect · spawn · -1 = not known yet · measured every 2 s after the first read · jb · node · python · C# helpers all answer)
//   backend helpers: sdk/bridge in the JDH install folder (jdh_bridge.js · jdh_bridge.py · JdhBridge.cs)
//
// ── Servers (server.bat) — HTML · APK · EXE games connect with zer.connect ──
//   create: New project → "New server" (JawBreaker · Node.js · Python) · command: jdh new server name [jb | node | python] (an existing project folder becomes a server)
//           a server project = main is server.jb · server.js · server.py · runs with server.bat (no run.bat · double-click or ▶ in Dev. · the address is shown · stop with Ctrl+C) · the game is another project ("New program")
//           usually run server.bat in this project folder (or ▶ in Dev.) — code · setting changes apply right away
//           server EXE (to hand one file to another PC): jdh build exe makes the server project one EXE (a console window like server.bat · a monitor window if it uses dis · serverSettings.json next to the EXE wins)
//             node · python servers too — the EXE unpacks the project into <name>_data/ and runs it with that PC's node · python (interop · must be installed)
//   jb server (EXE runtime · cannot be opened in web · HTML · APK):
//   zer.host("srv", 7000);                     open a server (all addresses · phones on the same network too · the firewall may ask the first time)
//   zer.receive("srv") as ("m");               wait for the next thing → m = [kind, connection, name, value, request]
//                                · kind: "open" (name = sender) · "close" · "ev" (event · value) · "call" (function · value = [args] · request number)
//   zer.reply("srv", m[5], value);   zer.replyErr("srv", m[5], "message");   answer an ask (an error fails that line in that client)
//   zer.emit("srv", "event", value);  to everyone · zer.emitTo("srv", connection, "event", value);  to one · zer.disconnect("srv"); close
//   game (client): zer.connect("srv", "ws://192.168.0.5:7000"); then ask · emit · receive as above
//   · an APK gets the internet permission · ws:// allowed when it uses zer.connect · a page opened over https cannot use ws:// (wss:// needed)
//   HTTP: requests from browsers · curl too → m = ["http", 0, path, [method, body, headers], request] · zer.reply = 200 · zer.respond("srv", m[5], 404, "none");
//   (0.10.1) adding headers to a reply · reading request headers (login · cookies · redirects)
//     zer.setHeader("srv", m[5], "Set-Cookie", "sid=" + token + "; HttpOnly; Secure; SameSite=Lax; Path=/");   before reply · respond (several calls = several lines)
//     zer.setHeader("srv", m[5], "Location", "/me");  zer.respond("srv", m[5], 302, "");   redirect
//     zer.setHeader("srv", m[5], "Content-Type", "text/html; charset=utf-8");   replaces the engine's Content-Type · Cache-Control etc. too
//     zer.getCookie(m[4][3], "sid") · zer.getHeader(m[4][3], "User-Agent")   from the received headers ("" if missing · names ignore case)
//     · Content-Length · Connection · Transfer-Encoding are set by the engine · line breaks in values are an error · a request already answered is left alone
//     · cookies are simplest on the same server as the static files (zer.serve) · for a page on another origin to send cookies, list that origin in zer.cors ("*" does not allow it)
//   split the work: in a file started with jaw.setup("chat.jb"); use zer.receiveFor("srv", "chat") as ("m");  only that key (kind · function · event · HTTP path · [key, …])
//   zer.reconnect("srv");   reconnect to the same address (after a drop · also after disconnect) · clients can also zer.receiveFor("srv", "event")
//   zer.handle("srv", "GET /api/score", score);   (0.10.1) call the function(m) each time something with that key arrives (same keys as receiveFor · [key, …]) — the engine runs the receive loop for you
//       func string score(compound m){ returnVal("score " + hits); }   a func(compound) string answers with the returned text (HTTP 200 · reply to ask) · a func(compound) replies itself with zer.reply · respond
//       zer.handle("srv", ["open", "close"], func(compound m){ print(m[1] + " " + m[2]); });   anonymous functions work too · HTTP paths get that name only when set with zer.route (otherwise the key does not match)
//       one run per handler (like run · one at a time) · a text-returning handler cannot use waiting commands (it answers at once) · keeps waiting after a drop (continues after reconnect)
//       clients too: zer.handle("srv", "chat", onChat);  — on the web (Lite · HTML) client events only (servers are EXE)
//   a { } from a server → [["name", value], …] — read with c["name"] and change with c["name"] = value; (appended if missing) · compound only
//
// ── Secure servers · protection · API paths (EXE) ──
//   zer.hostTls("srv", 7443, "cert.pfx", "password");   open over https · wss (EXE · Windows · Linux (OpenSSL) · certificate from project files or disk) · otherwise like host
//   zer.hostTls("srv", 443, "fullchain.pem", "privkey.pem");   PEM certificate + private key (the form Let's Encrypt gives · told apart by content)
//     · a certificate read from disk is checked hourly; if it changed, new connections get the new one (no restart · if it cannot be read, the old one stays)
//   zer.limit("srv", 1048576, 20);   max bytes per body · message (0 = default 16MB) · new connections per second per sender · messages per second per connection (0 = no limit)
//   zer.route("srv", "GET /api/score");   HTTP paths to accept (others get 404 once set) · "/api/*" = everything below · the name of what you receive = this text (key for receiveFor)
//   zer.serve("srv", "/", "public");   serve that folder's files at that path (0.10.1 · GET · HEAD) — if the file exists the engine sends it right away (does not wait for your JB code · bans · route do not apply) · otherwise it goes to receive as before
//                                · folder/ = folder/index.html · a folder without the trailing / is redirected with it (301) · ETag → 304 · names starting with a dot (.env …) · .. are blocked
//                                · run as a project folder = from disk (changes show at once) · as an EXE = the files inside the EXE · several paths are fine (zer.serve("srv", "/docs", "manual"))
//   zer.cors("srv", "https://forum.example.com");   only web pages from that address may read this server (cookies allowed · several = separated by spaces) · "*" = anyone (default) · "" = off (same address only)
//                                · the engine adds it to every answer (static · reply · respond · errors) · it answers preflight (OPTIONS) itself
//   zer.every("srv", "tick", 1000);   ["timer", 0, "tick", 0, 0] in receive every second · zer.after("srv", "save", 5000); once after 5 s · zer.stopTimer("srv", "tick");
//                                · the same name replaces · 10 ms or more · 256 per server · if late, only once (no burst) · split work: a file that uses zer.receiveFor("srv", "timer")
//
// ── Server settings serverSettings.json · server data (monitor) ──
//   {"port": 7000, "host": "0.0.0.0", "maxPacket": 1048576, "perSec": 20, "maxClients": 100, "pfx": "", "password": ""}
//     host "127.0.0.1" = this PC only · maxPacket = max bytes per packet (HTTP body · message · 0 = 16MB) · perSec = new connections per second per sender · messages per second per connection · maxClients = connections at once · pfx (+ password) or cert + key (PEM) = https · wss
//     read by jb · node · python servers (node · python: serve() in sdk/bridge · pfx only in jb · node)
//   zer.start("srv");   open the server as serverSettings.json says (EXE only) · zer.host · hostTls also follow its protection settings (not port · pfx)
//   expressions (to draw your own monitor with dis): zer.clients("srv") connections · zer.ping("srv") average ping ms · zer.ping("srv", connection) that one (-1 = not known yet · measured every 2 s)
//     zer.conns("srv") → [[connection, "from", ping], …] · zer.stats("srv") → [["name", value], …] — s["clients"] · s["maxClients"] · s["maxPacket"] · s["perSec"] · s["ping"]
//       · s["received"] · s["sent"] · s["http"] · s["blocked"] (stopped by maxClients) · s["static"] (files sent by zer.serve) · s["queued"] · s["uptime"] (s) · s["port"] · s["tls"] · s["tlsReloads"] (times the certificate was reloaded) · s["avgMs"] · s["p95Ms"] (average · 95% answered within, over the last 1024 requests · ms · from arrival to reply) · s["slowMs"] · s["slowPath"] (the slowest · over 200ms prints ⚠ on the console)
//     · monitor: in a file started with jaw.setup("monitor.jb"); read them every jaw.wait(500) and draw with dis (runs while zer.receive waits)
//
// ── Calling web APIs (web · HTML · APK · EXE) ──
//   var string call body = "";   zer.get("https://api.example.com/x") as ("body");   the body (waits up to 30 s)
//   var compound call r = [];    zer.request("POST", "https://…", value, "Authorization: Bearer …") as ("r");   → [status, body]
//                                · receiving variable: string = body · int = status · compound = [status, body (a value if JSON · { } → [["name", value], …])]
//                                · a non-string value is sent as JSON (Content-Type: application/json) · headers are "Name: value" lines
//                                · web · HTML · APK follow browser rules: the server must allow CORS · an https page cannot call http
`;
const SND_SRC = `// soundMaster — Magellan 의 하위 내장 라이브러리 · 소리 (읽기 전용 설명서)
// Magellan(DisPlayer 하위)에 종속됩니다: 같은 파일에 Use DisPlayer 와 Use Magellan 이 있어야 합니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;
//   Use Magellan call mag;
//   Use soundMaster call sou;
//
// ── 소리 넣기 ──────────────────────────
//   ☰ 불러오기 · 끌어다 놓기로 .wav · .mp3 · .ogg · .m4a 를 프로젝트에 넣음 (파일 목록에서 누르면 들어 봄)
//   mag.importFile("sfx/jump.wav") save as ("jump");   이미지처럼 경로에 이름을 붙여 씀
//
// ── 스피커 ─────────────────────────────
//   sou.setSpeaker("이름");         스피커 만들기 — 소리는 모두 스피커가 냄 (같은 이름으로 다시 하면 그대로)
//                                   · 스피커 = 보이지 않는 오브젝트 (id "spk.이름") — 카메라처럼 spk.이름.Position 으로 읽고 바꿈
//                                   · 기본은 모든 장면에서 들림 — 한 장면에만: sou.spk.이름.belongtoScene("장면");
//                                   · dis.disableObj("spk.이름") = 바로 무음 (페이드 없음) · 이제 오브젝트 이름은 "spk." 으로 시작할 수 없음
//   sou.setVol("스피커", 0 ~ 255);  볼륨 (기본 255) · 페이드가 있으면 그 시간 동안 천천히 바뀜
//   sou.setFadein("스피커", ms);    소리가 켜질 때 ms 동안 점점 커짐 (0 = 바로)
//   sou.setFadeout("스피커", ms);   소리가 꺼질 때 ms 동안 점점 작아짐 — break · 재생 시간 끝 · 반복 끝 모두
//   sou.spk.스피커.belongto("오브젝트");
//                                   스피커를 오브젝트에 귀속 — 그 오브젝트로 가서 자식이 됨 (따라감) · 공간 음향 ("" = 풀기)
//   sou.spk.스피커.belongtoScene("장면");
//                                   스피커를 장면에 귀속 — 그 장면에 있는 동안만 들리고 다른 장면에서는 무음 ("*" = 모든 장면 · can.setUpScene 필요)
//                                   · 화면(카메라) 가운데에서 멀수록 작게 · 왼쪽 · 오른쪽으로 나뉘어 들림
//                                   · 오브젝트가 없거나 꺼지거나 지금 장면에 없으면 바로 무음 (페이드 없음) · 다시 생기면 들림
//
// ── 재생 ───────────────────────────────
//   sou.playSfx("스피커", "소리", ms);
//                                   소리를 한 번 재생 — ms 밀리초까지만 (소리가 더 짧으면 끝까지 · 0 = 끝까지)
//                                   · 기다리지 않고 바로 다음 줄 · 한 스피커에서 여러 소리가 겹쳐 날 수 있음
//   sou.repeatingPlay("스피커", "소리", 횟수);
//                                   반복 재생 — 횟수 0 = 무한 반복 (break 로 끔)
//   sou.repeatPart("스피커", "소리", 시작, 끝);
//                                   시작 ~ 끝 (밀리초) 구간만 무한 반복 — 처음엔 시작 지점부터 · break 로 끔
//                                   · 끝이 음수면 소리 끝까지 (예: 인트로 뒤 본편만 반복: sou.repeatPart("bgm", "song", 8000, -1);)
//                                   · 페이드 인 · 볼륨 · 공간 음향은 다른 재생과 같음 · sou.repatPart 로 써도 같은 명령
//   sou.introPart("스피커", "소리", 시작, 끝);
//                                   소리를 처음부터 재생하고, 끝 지점에 닿으면 시작 ~ 끝 구간만 무한 반복 (인트로가 있는 배경 음악)
//                                   · 끝이 음수면 소리 끝까지 · C 변환에서는 repeatPart 처럼 시작 지점부터 재생됨
//   sou.break("스피커");            그 스피커의 소리를 모두 끔 (페이드 아웃을 따름)
//   sou.break("스피커", true);      페이드 아웃을 무시하고 바로 끔 (false = 페이드 아웃을 따름)
//
// ── 예 ─────────────────────────────────
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       dis.setObject([300, 0], "bird", [30, 30], "#ffd166");
//       mag.importFile("sfx/chirp.ogg") save as ("chirp");
//       sou.setSpeaker("birdSpk");
//       sou.setFadein("birdSpk", 300);
//       sou.setFadeout("birdSpk", 500);
//       sou.spk.birdSpk.belongto("bird");          // 오른쪽에서 들림
//       sou.repeatingPlay("birdSpk", "chirp", 0);
//       jaw.wait(3000);
//       sou.break("birdSpk");                       // 0.5초 동안 작아지며 꺼짐
//   }
//
// · 브라우저가 소리를 막으면 화면을 한 번 누른 뒤 다시 실행하세요.
// · 프로그램을 멈추거나(■) 다시 실행하면 소리도 모두 멈춤.
// · C 변환: SDL2_mixer 로 같은 경로의 소리 파일을 재생합니다 (빌드에 -lSDL2_mixer).
//   볼륨 바꾸기는 C 에서는 페이드 없이 바로 바뀝니다.`;
const SND_SRC_EN = `// soundMaster — built-in sub-library of Magellan · sound (read-only reference)
