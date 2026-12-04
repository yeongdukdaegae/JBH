<?php
// 서버 — server.bat 을 두 번 누르면 php 로 이 파일이 돕니다 (PHP 7.4+ · 끝내려면 Ctrl+C)
// 게임 (HTML · APK · EXE) 은 같은 코드로 접속합니다 — 주소는 서버를 켜면 이 창에 나옵니다:
//   zer.connect("srv", "ws://192.168.0.5:7000");
// 값: 게임의 int · float → 숫자 · string → 문자열 · list · compound → 배열 · bit → 1/0
//     돌려줄 때 true/false → 1/0 · null → 0 · 키가 있는 배열 ['a' => 1] → [["a", 1]] (게임에서 c["a"]) · 예외 → 게임의 그 줄 오류
// jdh_bridge.js 와 같은 꼴 — 함수를 걸어 두면 이 파일이 끝난 뒤 서버가 돎 ($b->run(); 은 쓰지 않아도 됨)
require __DIR__ . '/jdh_bridge.php';
$b = jdh_serve();   // serverSettings.json 대로 (port · host · maxPacket · perSec · maxClients · upnp = 공유기 포트 자동 열기 · pfx 는 node 만)
jdh_show_urls($b);

// ① 게임의 zer.ask("srv", "함수", [인자…]) as ("v") — return 한 값이 v 에 들어감
$b->expose('add', fn($a, $c) => $a + $c);                                  // zer.ask("srv", "add", [3, 4]) → 7
$b->expose('upper', fn($s) => strtoupper((string)$s));                     // ["abc"] → "ABC"
$b->expose('stats', function (...$a) {                                     // [3, 4, 5] → [12, 5, 4] (마지막 인자는 늘 $peer = 보낸 게임)
    $n = array_slice($a, 0, -1); $t = array_sum($n);
    return [$t, max($n), round($t / count($n), 2)];
});

// ② 게임의 zer.emit("srv", "알림", 값) — 보낸 게임에만 send(이름, 값, $peer) · 모두에게 send(이름, 값) → 게임의 zer.receive
$b->on('move', fn($v, $peer) => $b->send('moved', [$v[0] * 2, $v[1] * 2], $peer));   // [10, 20] → 보낸 게임에 ["moved", [20, 40]]
$b->on('chat', fn($v) => $b->send('chat', '[알림] ' . $v));                          // 모두에게

// ③ HTTP (브라우저 · curl · 다른 프로그램): http://주소:7000/api/hello?name=lee → JSON (글자는 text · 누구나 읽게 CORS *)
$b->http('/api/hello', fn($req) => ['hello' => $req['query']['name'] ?? 'world', 'method' => $req['method'], 'body' => $req['body']]);

// ④ 타이머 (초마다): $b->every(5, fn() => $b->send('tick', time()));
