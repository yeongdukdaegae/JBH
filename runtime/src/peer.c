/* 밖의 프로그램 (백엔드) 과 주고받기 — 엔진 1.8 · 에디터 (웹) 의 peers 와 같은 뜻 · sdk/bridge 의 도우미와 같은 규약
 *   zer.connect("p", "ws://…")  · zer.spawn("p", "명령", ["인자", …]) (표준 입출력 · 한 줄 = 메시지 하나)
 *   zer.emit("p", "알림", 값) · zer.ask("p", "함수", [인자…]) as ("변수") (10초) · zer.receive("p") as ("compound
 *     변수") · zer.disconnect("p")
 *   식: zer.peerOn("p") (연결됨 1) · zer.peerMsgs("p") (쌓인 알림 수)
 *   규약: {"t":"call","id":n,"fn":"…","args":[…]} → {"t":"ret","id":n,"v":…} · {"t":"err","id":n,"msg":"…"} ·
 *     {"t":"ev","name":"…","v":…} */
#include "peer/p1_message.c" /* 메시지 읽기와 보내기 */
#include "peer/p2_host.c" /* 참가자 목록 · 차단 · 콘솔 */
#include "peer/p3_port.c" /* 서버 설정 · 포트 자동 열기 · 요청 스레드 */
#include "peer/p4_stmt.c" /* Zerver 명령과 값 */
