<?php
// 채팅 · 점수판 서버 예제 (PHP 7.4+ · 확장 없음) — server.bat 을 두 번 누르거나 JawBreaker Dev. 의 ▶ · chat-server-node 와 같은 일 · 같은 게임 (examples/chat-game) 이 접속
//   설정: serverSettings.json (jdh_serve 가 읽음) · 저장: data/scores.json · data/chat.json
require __DIR__ . '/jdh_bridge.php';
$DATA = __DIR__ . '/data'; if (!is_dir($DATA)) mkdir($DATA, 0777, true);
$load = function (string $n, $d) use ($DATA) { $j = json_decode((string)@file_get_contents("$DATA/$n"), true); return $j === null ? $d : $j; };
$save = function (string $n, $v) use ($DATA) { $f = "$DATA/$n"; file_put_contents("$f.tmp", json_encode($v, JSON_UNESCAPED_UNICODE)); rename("$f.tmp", $f); };   // 쓰는 도중 꺼져도 깨지지 않게
$scores = $load('scores.json', []); $chat = $load('chat.json', []);
$names = [];   // 연결번호 → 이름
$top = function (int $n) use (&$scores) { arsort($scores); $r = []; foreach (array_slice($scores, 0, $n, true) as $k => $v) $r[] = [(string)$k, $v]; return $r; };   // [["이름", 점수], …]

$b = jdh_serve(['onClose' => function ($peer) use (&$names, &$b) {
    $who = $names[$peer->num] ?? null; unset($names[$peer->num]);
    if ($who !== null) $b->send('chat', "[서버] $who 님이 나갔습니다");
}]);
jdh_show_urls($b);

$b->on('join', function ($name, $peer) use (&$names, &$chat, $b) {
    $names[$peer->num] = (string)$name;
    $b->send('history', array_slice($chat, -20), $peer);   // 들어온 사람에게만 최근 대화
    $b->send('chat', "[서버] $name 님이 들어왔습니다");      // 모두에게
});
$b->on('chat', function ($text, $peer) use (&$names, &$chat, $save, $b) {
    $line = ($names[$peer->num] ?? '?') . ": $text";
    $chat[] = $line; if (count($chat) > 200) $chat = array_slice($chat, -200);
    $save('chat.json', $chat); $b->send('chat', $line);
});
$b->on('score', function ($v, $peer) use (&$names, &$scores, $save, $b) {
    $who = $names[$peer->num] ?? null; if ($who === null) return;
    if (!isset($scores[$who]) || $v > $scores[$who]) { $scores[$who] = $v; $save('scores.json', $scores); $b->send('chat', "[서버] $who 님의 새 최고 점수: $v"); }
});
$b->expose('top', fn() => $top(5));                 // 게임의 zer.ask("srv", "top", [])
$b->http('/api/top', fn($req) => $top(10));         // 브라우저: http://127.0.0.1:7000/api/top
$b->every(30, function () use ($b, &$scores, &$chat) { JdhBridge::out('[상태] 접속 ' . count($b->peers) . ' · 점수 ' . count($scores) . '명 · 대화 ' . count($chat) . '줄'); });
