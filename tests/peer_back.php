<?php
// 시험용 PHP 백엔드 (sdk/bridge/jdh_bridge.php) — php tests/peer_back.php [포트]  ·  --stdio 면 표준 입출력 (zer.spawn)
require __DIR__ . '/../sdk/bridge/jdh_bridge.php';
$stdio = in_array('--stdio', $argv, true);
$b = $stdio ? jdh_stdio() : jdh_serve(['port' => (int)($argv[1] ?? 7012), 'settings' => false, 'console' => false]);
$b->expose('score', fn($a, $c) => $a * $c);
$b->expose('greet', fn($n) => 'hi ' . $n);
$b->expose('pair', fn($x) => [$x, 'x' . $x]);
$b->expose('slow', function () { usleep(200000); return 1; });
$b->expose('fail', function () { throw new RuntimeException('일부러 실패'); });
$b->on('hit', fn($v, $peer) => $b->send('boom', $v[0] + $v[1], $peer));
$b->expose('me', fn() => ['name' => 'lee', 'lv' => 3, 'bag' => ['gold' => 10]]);   // 키가 있는 배열 → 게임에서 [[이름, 값], …] · c["name"]
$b->on('ping', function ($v, $peer) use ($b) { $b->send('other', 1, $peer); $b->send('pong', $v, $peer); });
$b->http('/api/hello', fn($r) => 'hello ' . ($r['query']['name'] ?? ''));
$b->http('/api/echo', fn($r) => ['got' => json_decode($r['body'] ?: 'null', true), 'h' => $r['headers']['x-test'] ?? '', 'm' => $r['method']]);
if (!$stdio) JdhBridge::out('peer_back ready');
