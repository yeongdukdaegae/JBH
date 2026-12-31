/* Locmitt — 같은 게임을 가진 사람끼리 주고받기 (EXE · HTML · APK · 서버 없음 · Use Locmitt call lm;)
 *   ① 일련번호 (같은 네트워크): 방장 lm.host(최대 인원);  (EXE · APK — 브라우저 (HTML) 는 포트를 열 수 없음) → 식 lm.serial
 *      참가자 lm.join("일련번호");  (모두) — 일련번호 = 방장의 같은 네트워크 주소 · 포트 · 방 PIN (네트워크에 알리는
 *        방송 없이 HTML 도 참가)
 *   ③ 짧은 코드 (인터넷 · 셋 다 방장 · 참가): 방장 lm.offer() as ("코드") (10자) → 참가자 lm.answer("코드") as
 *     ("답신") (6자) → 방장 lm.accept("답신");
 *      공개 중계로 연결 정보만 · 이어진 뒤는 WebRTC (P2P) · 방장에게는 receive 에 ["knock", 0, "답신"] (누가 들어오려 함)
 *   주고받기: lm.send(값); (모두에게) · lm.sendTo(번호, 값); · lm.receive() as ("m"); → m = [종류, 보낸 번호, 값] —
 *     "join" · "leave" · "msg" · "end" (방이 닫힘)
 *      lm.leave(); (나감 · 방장이면 방을 닫음) · lm.kick(번호); (방장)
 *   식: lm.on (방에 있음) · lm.isHost · lm.me (내 번호 · 방장 = 1) · lm.count (방의 사람 수) · lm.msgs (쌓인 것) ·
 *     lm.serial · lm.code (방장의 짧은 코드) · lm.peers ([번호, …]) · lm.direct (참가자끼리 바로 이어진 수)
 *   규약 (WebSocket · DataChannel 의 글자 메시지 하나 = JSON 하나):
 *      참가자 → 방장 {"t":"hello","v":1,"pin":N,"game":"…"} → {"t":"welcome","me":n,"max":m,"peers":[…]} 또는
 *        {"t":"deny","why":"pin|game|full"}
 *      {"t":"join","p":n} · {"t":"left","p":n} (방장 → 모두) · 참가자 → 방장 {"t":"msg","to":0|n,"v":값} → 방장이
 *        {"t":"msg","from":n,"v":값} 로 전함
 *   방장이 모두 이어 줌 (별 모양) · 참가자끼리는 방장이 다리를 놓아 WebRTC 로 바로 이음 (아래 「참가자끼리 바로」 ·
 *     안 되면 방장을 거침)
 *   EXE: 받기 · 전하기는 따로 도는 스레드가 함 (JB 코드가 lm 을 부르지 않아도 방장이 계속 전함) · 그 스레드는 글자만
 *     다룸 (값은 receive 에서 만듦)
 *   wasm (HTML · APK): 스레드가 없어 lm 명령 · 식과 차례 넘김 (jbw_next → lm_tick) 마다 */
#include "locmitt/l1_link.c" /* 연결 · 방장 · 참가자 · 파일 주고받기 */
#include "locmitt/l2_address.c" /* 주소 · 연결 정보 줄이기 · 짧은 코드 */
#include "locmitt/l3_relay.c" /* 공개 중계 (MQTT) · 직접 연결 */
#include "locmitt/l4_stmt.c" /* Locmitt 명령과 값 */
