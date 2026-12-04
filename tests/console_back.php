<?php
// 서버 콘솔 시험용 PHP 서버 (tests/console_test.js 가 띄움) — console-main.jb 와 같은 줄을 찍음
require __DIR__ . '/../sdk/bridge/jdh_bridge.php';
$b = jdh_serve(['port' => 7470, 'settings' => false]);
$b->on('login', function ($v, $peer) use ($b) { $b->setId($peer, $v); JdhBridge::out("login $v id {$peer->id}"); $b->send('welcome', $v, $peer); });
$b->on('kickme', fn($v, $peer) => $b->kick($peer));
$b->console(function ($line) use ($b) {
    JdhBridge::out('console ' . $line);
    if ($line === 'code ban carl') $b->banId('carl');
    if ($line === 'code unban carl') $b->unban('carl');
    if ($line === 'count') { JdhBridge::out('bans ' . JdhBridge::enc($b->bans())); JdhBridge::out('clients ' . count($b->peers)); }
    if ($line === 'quit') { JdhBridge::out('console done'); exit(0); }
});
