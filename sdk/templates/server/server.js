// 서버 — server.bat 을 두 번 누르면 node 로 이 파일이 돕니다 (Node 18+ · 끝내려면 Ctrl+C)
// 게임 (HTML · APK · EXE) 은 같은 코드로 접속합니다 — 주소는 서버를 켜면 이 창에 나옵니다:
//   zer.connect("srv", "ws://192.168.0.5:7000");
// 값: 게임의 int · float → 숫자 · string → 문자열 · list · compound → 배열 · bit → 1/0
//     돌려줄 때 true/false → 1/0 · null → 0 · { } (객체) → [["이름", 값], …] (게임에서 c["이름"]) · 예외 → 게임의 그 줄 오류
const jdh = require('./jdh_bridge');
const b = jdh.serve();   // serverSettings.json 대로 (port · host · maxPacket · perSec · maxClients · pfx = https · wss · upnp = 공유기 포트 자동 열기)
jdh.showUrls(b);

// ① 게임의 zer.ask("srv", "함수", [인자…]) as ("v") — return 한 값이 v 에 들어감 (async 도 됨)
b.expose('add', (a, c) => a + c);                                         // zer.ask("srv", "add", [3, 4]) → 7
b.expose('upper', s => String(s).toUpperCase());                           // ["abc"] → "ABC"
b.expose('stats', (...a) => { const n = a.slice(0, -1), t = n.reduce((x, y) => x + y, 0); return [t, Math.max(...n), +(t / n.length).toFixed(2)]; });   // [3, 4, 5] → [12, 5, 4] (마지막 인자는 늘 peer = 보낸 게임)
// b.expose('page', async url => (await (await fetch(url)).text()).slice(0, 200));   // 인터넷에서 가져와 바꿔 주기

// ② 게임의 zer.emit("srv", "알림", 값) — 보낸 게임에만 send(이름, 값, peer) · 모두에게 send(이름, 값) → 게임의 zer.receive
b.on('move', ([x, y], peer) => b.send('moved', [x * 2, y * 2], peer));    // [10, 20] → 보낸 게임에 ["moved", [20, 40]]
b.on('chat', v => b.send('chat', '[알림] ' + v));                         // 모두에게

// ③ HTTP (브라우저 · curl · 다른 프로그램): http://주소:7000/api/hello?name=lee → JSON (글자는 text · 누구나 읽게 CORS *)
b.http('/api/hello', req => ({ hello: req.query.name || 'world', method: req.method, body: req.body }));
