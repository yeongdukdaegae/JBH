<?php
// jdh_bridge.php — JawBreaker 게임과 주고받는 PHP 백엔드 도우미 (설치할 것 없음 · PHP 7.4+ · 확장 없이 기본 함수만)
//
//   게임 쪽:  zer.connect("p", "ws://127.0.0.1:7000");              (웹 · EXE)
//             zer.spawn("p", "php", ["back.php", "--stdio"]);       (EXE 만 · 표준 입출력)
//
//   back.php (jdh_bridge.js 와 같은 꼴 — 함수를 걸어 두면 파일 끝에서 저절로 돎):
//     require __DIR__ . '/jdh_bridge.php';
//     $b = in_array('--stdio', $argv) ? jdh_stdio() : jdh_serve(['port' => 7000]);   // host => '0.0.0.0' = 다른 PC · 휴대폰도 (기본은 이 PC 만)
//     $b->expose('score', fn($a, $c) => $a * $c);                           // 게임의 zer.ask 에 답함 (return 한 값)
//     $b->on('hit', fn($v, $peer) => $b->send('boom', $v[0] + $v[1], $peer));  // 게임의 zer.emit 을 받음
//     $b->send('spawn', [1, 2]);                                            // 게임에 알림 → zer.receive 로 [이름, 값]
//     // $b->run();  을 쓰지 않아도 파일이 끝나면 돎 (쓰면 거기서 돎 · 그 뒤 줄은 서버가 끝난 다음)
//
//   규약은 jdh_bridge.js 와 같음 (JSON 한 줄 = 메시지 하나 · WebSocket 은 글자 틀 하나 = 메시지 하나):
//     게임 → 여기  {"t":"call","id":1,"fn":"score","args":[3,4]}   → 답  {"t":"ret","id":1,"v":12}  (실패 {"t":"err","id":1,"msg":"…"})
//     양쪽         {"t":"ev","name":"hit","v":[10,20]}
//   값: 숫자 · 문자열 · 배열 (리스트 · compound) · true/false → 1/0 · null → 0 · 키가 있는 배열 ['a' => 1] → 게임에서 [["a", 1]] (c["a"])
//   PHP 는 한 번에 하나씩 처리함 — 오래 걸리는 함수 (sleep · 큰 파일) 가 도는 동안 다른 게임의 메시지는 기다림
//
//   서버 콘솔 (serve · server.bat 창에 명령을 쳐 넣음): /help · /list · /kick 번호|id · /banip IP|번호 · /banid id|번호 · /unban IP|id · /bans
//     그 밖의 줄 = $b->console(fn($line) => …) · 코드에서 $b->setId($peer, 'id') · kick($peer|번호|id) · banIp(…) · banId(…) · unban(…) · bans()
//     밴 목록 = data/bans.json ({"ip": [...], "id": [...]} · 다시 켜도 그대로) · $peer->num = 연결번호 · $peer->ip · $peer->id
//   타이머: $b->every(1.5, fn() => …) — 초마다 (serve 에서만)

final class JdhPeer {
    public $num = 0; public $ip = ''; public $id = '';
    public $sock = null; public $buf = ''; public $ws = false; public $closed = false;
    public $frag = ''; public $msgSec = 0; public $msgN = 0; public $out = null;   // out = 표준 입출력 (stdio)
    public function write(string $s): void {
        if ($this->closed) return;
        if ($this->out) { fwrite($this->out, $s . "\n"); fflush($this->out); return; }
        $n = strlen($s);
        $h = $n < 126 ? chr(0x81) . chr($n) : ($n < 65536 ? chr(0x81) . chr(126) . pack('n', $n) : chr(0x81) . chr(127) . pack('NN', 0, $n));
        JdhBridge::rawWrite($this->sock, $h . $s);
    }
    public function close(): void {
        if ($this->closed || $this->out) return;
        if ($this->ws) JdhBridge::rawWrite($this->sock, chr(0x88) . chr(0));
        $this->closed = true;
    }
}

final class JdhBridge {
    public $fns = []; public $evs = []; public $routes = []; public $peers = []; public $settings = [];
    public $port = 0; public $banFile = ''; public $banIps = []; public $banIds = [];
    private $consoleFn = null; private $seq = 0; private $server = null; private $stdioPeer = null;
    private $running = false; private $timers = []; private $opt = []; private $rate = []; private $rateSec = 0;
    private $conBuf = ''; private $useConsole = false; private $upnp = null;

    // ---- 게임과 주고받기 (jdh_bridge.js 와 같은 이름) ----
    public function expose(string $name, callable $fn): self { $this->fns[$name] = $fn; return $this; }
    public function on(string $name, callable $fn): self { $this->evs[$name] = $fn; return $this; }
    public function http(string $path, callable $fn): self { $this->routes[$path] = $fn; return $this; }   // $req = ['method','path','query','body','headers'] · 글자는 text · 그 밖은 JSON · '*' = 나머지
    public function console(callable $fn): self { $this->consoleFn = $fn; return $this; }
    public function every(float $sec, callable $fn): self { $this->timers[] = [$sec, microtime(true) + $sec, $fn]; return $this; }
    public function send(string $name, $v = 0, ?JdhPeer $peer = null): self {
        $m = self::enc(['t' => 'ev', 'name' => $name, 'v' => $v === null ? 0 : $v]);
        foreach ($peer ? [$peer] : $this->peers as $p) $p->write($m);
        return $this;
    }

    public static function enc($v): string {   // 한글 그대로 · 소수 그대로 (7.0 → 7.0)
        $s = json_encode($v, JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES | JSON_PRESERVE_ZERO_FRACTION | JSON_INVALID_UTF8_SUBSTITUTE);
        return $s === false ? 'null' : $s;
    }
    public static function rawWrite($sock, string $data): void {
        if (!$sock) return;
        $left = $data; $tries = 0;
        while ($left !== '') {
            $w = @fwrite($sock, $left);
            if ($w === false) return;
            if ($w === 0) { if (++$tries > 2000) return; usleep(1000); continue; }   // 보내는 칸이 가득 (느린 게임) — 잠깐 기다림
            $left = (string)substr($left, $w);
        }
    }
    private static function errMsg(\Throwable $e): string { return $e->getMessage() !== '' ? $e->getMessage() : get_class($e); }

    public function msg(JdhPeer $peer, string $line): void {
        $m = json_decode($line, true);
        if (!is_array($m) || !isset($m['t'])) return;
        if ($m['t'] === 'ping') { $peer->write(self::enc(['t' => 'pong', 'v' => is_numeric($m['v'] ?? null) ? $m['v'] : 0])); return; }   // 게임의 zer.ping
        if ($m['t'] === 'call') {
            $id = $m['id'] ?? 0; $fn = is_string($m['fn'] ?? null) ? $m['fn'] : '';
            if (!isset($this->fns[$fn])) { $peer->write(self::enc(['t' => 'err', 'id' => $id, 'msg' => "'$fn' 함수가 없습니다"])); return; }
            try {
                $args = is_array($m['args'] ?? null) ? array_values($m['args']) : [];
                $args[] = $peer;   // 마지막 인자 = 보낸 게임 (안 받아도 됨)
                $v = ($this->fns[$fn])(...$args);
                $peer->write(self::enc(['t' => 'ret', 'id' => $id, 'v' => $v === null ? 0 : $v]));
            } catch (\Throwable $e) { $peer->write(self::enc(['t' => 'err', 'id' => $id, 'msg' => self::errMsg($e)])); }
        } elseif ($m['t'] === 'ev') {
            $name = is_string($m['name'] ?? null) ? $m['name'] : ''; $f = $this->evs[$name] ?? ($this->evs['*'] ?? null);
            if ($f) { try { $f($m['v'] ?? 0, $peer, $name); } catch (\Throwable $e) { fwrite(STDERR, '✖ ' . $name . ': ' . self::errMsg($e) . "\n"); } }
        }
    }

    // ---- 서버 콘솔 · 강퇴 · 밴 ----
    private function find($x): ?JdhPeer {
        if ($x instanceof JdhPeer) return $x;
        $s = (string)$x;
        foreach ($this->peers as $p) if ((string)$p->num === $s || ($p->id !== '' && $p->id === $s)) return $p;
        return null;
    }
    private function drop(JdhPeer $p, string $why): void { self::out("⛔ 연결 {$p->num} ({$p->ip}" . ($p->id !== '' ? ' · ' . $p->id : '') . ") — $why"); $p->close(); }
    public static function out(string $s): void { echo $s, "\n"; @fflush(STDOUT); }
    private function bansLoad(): void {
        if (!is_file($this->banFile)) return;
        $j = json_decode((string)@file_get_contents($this->banFile), true);
        if (!is_array($j)) { self::out('⚠ data/bans.json 을 읽지 못했습니다 — 밴 목록 없이 시작합니다'); return; }
        foreach ((array)($j['ip'] ?? []) as $v) $this->banIps[(string)$v] = 1;
        foreach ((array)($j['id'] ?? []) as $v) $this->banIds[(string)$v] = 1;
    }
    private function bansSave(): void {
        $d = dirname($this->banFile);
        if (!is_dir($d)) @mkdir($d, 0777, true);
        $ok = @file_put_contents($this->banFile . '.tmp', self::enc(['ip' => array_map('strval', array_keys($this->banIps)), 'id' => array_map('strval', array_keys($this->banIds))]) . "\n") !== false && @rename($this->banFile . '.tmp', $this->banFile);
        if (!$ok) self::out('⚠ data/bans.json 에 저장하지 못했습니다 (밴은 이번 실행 동안만)');
    }
    private function sweep(): void {
        foreach ($this->peers as $p) { if (isset($this->banIps[$p->ip])) $this->drop($p, 'IP 밴'); elseif ($p->id !== '' && isset($this->banIds[$p->id])) $this->drop($p, 'id 밴'); }
    }
    public function setId($peer, $id): self { $p = $this->find($peer); if (!$p) return $this; $p->id = (string)$id; if ($p->id !== '' && isset($this->banIds[$p->id])) $this->drop($p, 'id 밴'); return $this; }
    public function kick($x): bool { $p = $this->find($x); if (!$p) return false; $this->drop($p, '강퇴'); return true; }
    public function banIp($x): self {
        $p = $this->find($x); $ip = $p ? $p->ip : (string)$x;
        if (!preg_match('/[.:]/', $ip)) throw new \RuntimeException("'$x' 은(는) IP 도 연결번호도 아닙니다");
        $this->banIps[$ip] = 1; $this->bansSave(); self::out('⛔ IP 밴: ' . $ip); $this->sweep(); return $this;
    }
    public function banId($x): self {
        $p = $this->find($x); $id = $p && $p->id !== '' ? $p->id : (string)$x;
        if ($id === '') throw new \RuntimeException('id 가 비었습니다');
        $this->banIds[$id] = 1; $this->bansSave(); self::out('⛔ id 밴: ' . $id); $this->sweep(); return $this;
    }
    public function unban($x): bool {
        $s = (string)$x; $had = isset($this->banIps[$s]) || isset($this->banIds[$s]);
        unset($this->banIps[$s], $this->banIds[$s]);
        if ($had) { $this->bansSave(); self::out('✔ 밴 풀림: ' . $s); }
        return $had;
    }
    public function bans(): array {
        $r = []; foreach (array_keys($this->banIps) as $v) $r[] = ['ip', (string)$v]; foreach (array_keys($this->banIds) as $v) $r[] = ['id', (string)$v]; return $r;
    }
    private function consoleLine(string $line): void {
        if (!preg_match('/^\/(help|list|kick|banip|banid|unban|bans)(?:\s+(.*?))?\s*$/', $line, $m)) {
            if (trim($line) !== '' && $this->consoleFn) { try { ($this->consoleFn)($line); } catch (\Throwable $e) { self::out('✖ ' . self::errMsg($e)); } }
            return;
        }
        $c = $m[1]; $a = $m[2] ?? '';
        try {
            if ($c === 'help') self::out("  /list = 접속 목록 · /kick 번호|id = 강퇴 · /banip IP|번호 = IP 밴 · /banid id|번호 = id 밴 · /unban IP|id = 밴 풀기 · /bans = 밴 목록\n  그 밖의 줄은 \$b->console(fn(\$line) => …) 로 받음");
            elseif ($c === 'list') { self::out('  접속 ' . count($this->peers)); foreach ($this->peers as $p) self::out("    {$p->num}  {$p->ip}  " . ($p->id !== '' ? $p->id : '-')); }
            elseif ($c === 'bans') { self::out('  IP 밴 ' . count($this->banIps) . ' · id 밴 ' . count($this->banIds)); foreach (array_keys($this->banIps) as $v) self::out('    ip  ' . $v); foreach (array_keys($this->banIds) as $v) self::out('    id  ' . $v); }
            elseif ($a === '') self::out("✖ /$c 다음에 대상을 씁니다 (/help)");
            elseif ($c === 'kick') { if (!$this->kick($a)) self::out("✖ 연결 '$a' 이(가) 없습니다 (/list 로 번호 · id 확인)"); }
            elseif ($c === 'banip') $this->banIp($a);
            elseif ($c === 'banid') $this->banId($a);
            elseif (!$this->unban($a)) self::out("✖ '$a' 은(는) 밴 목록에 없습니다 (/bans)");
        } catch (\Throwable $e) { self::out('✖ ' . self::errMsg($e)); }
    }

    // ---- 표준 입출력 (zer.spawn) — 한 줄 = 메시지 하나 · 로그는 STDERR 로 (STDOUT 은 규약 전용) ----
    public function startStdio(): void {
        $p = new JdhPeer(); $p->out = STDOUT; $p->num = 1; $p->ip = 'stdio';
        $this->stdioPeer = $p; $this->peers = [$p];
    }

    // ---- WebSocket + HTTP 서버 ----
    public function startServe(array $opt): void {
        $S = ($opt['settings'] ?? true) === false ? null : jdh_settings();
        $C = array_merge($S ?: [], $opt);
        $this->opt = $opt;
        $port = (int)($C['port'] ?? 0) ?: 7000;
        $host = (string)($C['host'] ?? ($S ? '0.0.0.0' : '127.0.0.1'));
        $maxPacket = min((int)($C['maxPacket'] ?? 0) ?: 16777216, 16777216);
        $this->port = $port;
        $this->settings = ['port' => $port, 'host' => $host, 'maxPacket' => $maxPacket, 'perSec' => (int)($C['perSec'] ?? 0), 'maxClients' => (int)($C['maxClients'] ?? 0), 'tls' => false];
        if (!empty($C['pfx']) || !empty($C['cert'])) self::out('⚠ serverSettings.json 의 pfx · cert (https · wss) 는 PHP 도우미에서 쓰지 않습니다 — node 서버를 쓰거나 앞에 https 서버 (nginx 등) 를 두십시오');
        $this->banFile = getcwd() . DIRECTORY_SEPARATOR . 'data' . DIRECTORY_SEPARATOR . 'bans.json';
        $this->bansLoad();
        $addr = (strpos($host, ':') !== false ? "[$host]" : $host) . ':' . $port;
        $ctx = stream_context_create(['socket' => ['so_reuseaddr' => true, 'backlog' => 128]]);
        $srv = @stream_socket_server('tcp://' . $addr, $errno, $errstr, STREAM_SERVER_BIND | STREAM_SERVER_LISTEN, $ctx);
        if (!$srv) throw new \RuntimeException("포트 $port 을(를) 열지 못했습니다 ($errstr) — 다른 프로그램이 쓰고 있는지 확인하십시오");
        stream_set_blocking($srv, false);
        $this->server = $srv;
        if ($S) self::out("⇄ serverSettings.json — maxPacket $maxPacket · perSec {$this->settings['perSec']} · maxClients {$this->settings['maxClients']}" . ($host === '127.0.0.1' ? ' · 이 PC 만 (127.0.0.1)' : ''));
        if (($opt['console'] ?? true) !== false && defined('STDIN')) {
            $this->useConsole = true; stream_set_blocking(STDIN, false);
            self::out('  콘솔 명령: /help · /list · /kick · /banip · /banid · /unban · /bans (그 밖의 줄은 $b->console(fn($line) => …))');
        }
        if (!empty($C['upnp'])) $this->upnp = jdh_port_breaker($port, $host);
    }

    private function accept(): void {
        while (($s = @stream_socket_accept($this->server, 0, $peerName)) !== false) {
            $pn = (string)$peerName; $i = strrpos($pn, ':'); $ip = $i === false ? $pn : substr($pn, 0, $i);
            $ip = preg_replace('/^::ffff:/', '', trim($ip, '[]'));
            $ps = $this->settings['perSec'];
            if ($ps) { $now = time(); if ($now !== $this->rateSec) { $this->rate = []; $this->rateSec = $now; } $this->rate[$ip] = ($this->rate[$ip] ?? 0) + 1; if ($this->rate[$ip] > $ps) { fclose($s); continue; } }   // IP 마다 초당 새 접속
            stream_set_blocking($s, false);
            $p = new JdhPeer(); $p->sock = $s; $p->ip = $ip; $p->num = 0;
            if (count($this->pending) >= 256) { $k = array_key_first($this->pending); @fclose($this->pending[$k]->sock); unset($this->pending[$k]); }   // 머리를 끝내지 않는 접속은 256 개까지 (오래된 것부터 끊음)
            $this->pending[(int)$s] = $p;
        }
    }
    private $pending = [];   // 아직 HTTP 머리를 읽는 중 (WebSocket 이면 peers 로)

    private function httpReply(JdhPeer $p, int $st, string $type, string $body, array $extra = []): void {
        $txt = [200 => 'OK', 204 => 'No Content', 400 => 'Bad Request', 403 => 'Forbidden', 404 => 'Not Found', 413 => 'Payload Too Large', 426 => 'Upgrade Required', 500 => 'Internal Server Error', 503 => 'Service Unavailable'][$st] ?? 'OK';
        $h = "HTTP/1.1 $st $txt\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\nContent-Length: " . strlen($body) . "\r\n";
        if ($type !== '') $h .= "Content-Type: $type; charset=utf-8\r\n";
        foreach ($extra as $k => $v) $h .= "$k: $v\r\n";
        self::rawWrite($p->sock, $h . "\r\n" . $body);
        $p->closed = true;
    }

    // 요청 머리 → 배열 · 속인 머리면 null (Host 없음 · 두 번 온 머리 · 어긋나는 길이 · chunked) · 인터넷에서 바로 온 접속이 지어낸 「내 주소는 …」 머리는 뺌
    private static function headers(array $lines, bool $v11, string $ip): ?array {
        $one = ['host', 'transfer-encoding', 'origin', 'upgrade', 'sec-websocket-key', 'sec-websocket-version', 'authorization', 'content-type', 'content-encoding']; $h = [];
        foreach ($lines as $l) {
            if (!preg_match('/^([!#$%&\'*+\-.^_`|~0-9A-Za-z]+):([^\x00-\x08\x0a-\x1f\x7f]*)$/D', $l, $m)) return null;
            $k = strtolower($m[1]); $v = trim($m[2], " \t");
            if (isset($h[$k])) { if (in_array($k, $one, true) || ($k === 'content-length' && $h[$k] !== $v)) return null; if ($k !== 'content-length') $v = $h[$k] . ($k === 'cookie' ? '; ' : ', ') . $v; }
            $h[$k] = $v;
        }
        if (isset($h['transfer-encoding']) || !preg_match('/^[0-9]{1,10}$/D', $h['content-length'] ?? '0')) return null;
        if (!preg_match('~^(\[[0-9A-Fa-f:.]+\]|[^\s/@:?#\\\\]+)(:[0-9]{1,5})?$~D', $h['host'] ?? ($v11 ? '' : 'x'))) return null;
        if (filter_var(str_replace('::ffff:', '', $ip), FILTER_VALIDATE_IP, FILTER_FLAG_NO_PRIV_RANGE | FILTER_FLAG_NO_RES_RANGE) !== false)
            foreach (array_keys($h) as $k) if (preg_match('/^(x-)?forwarded|^(x-real|x-client|client|x-cluster-client|true-client|cf-connecting|fastly-client)-ip$|^x-(original-url|rewrite-url|original-host|host)$/', (string)$k)) unset($h[$k]);
        return $h;
    }

    private function onHead(JdhPeer $p): void {   // HTTP 머리를 다 받았으면 — WebSocket 이면 넘어가고 · 아니면 본문을 다 받은 뒤 답함
        $e = strpos($p->buf, "\r\n\r\n"); if ($e === false) { if (strlen($p->buf) > 65536) $p->closed = true; return; }
        $head = substr($p->buf, 0, $e); $lines = explode("\r\n", $head);
        $req = explode(' ', array_shift($lines)); $method = strtoupper($req[0] ?? 'GET'); $url = $req[1] ?? '/';
        $hd = self::headers($lines, ($req[2] ?? '') === 'HTTP/1.1', $p->ip); if ($hd === null) { $this->httpReply($p, 400, '', ''); return; }
        if (isset($this->banIps[$p->ip])) { if (isset($hd['upgrade'])) self::out("⛔ 밴된 IP {$p->ip} 의 접속을 막았습니다"); $this->httpReply($p, 403, 'text/plain', 'banned'); return; }
        if (strtolower($hd['upgrade'] ?? '') === 'websocket' && isset($hd['sec-websocket-key'])) {
            $mc = $this->settings['maxClients'];
            if ($mc && count($this->peers) >= $mc) { $this->httpReply($p, 503, '', ''); return; }
            $acc = base64_encode(sha1($hd['sec-websocket-key'] . '258EAFA5-E914-47DA-95CA-C5AB0DC85B11', true));
            self::rawWrite($p->sock, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: $acc\r\n\r\n");
            $p->buf = (string)substr($p->buf, $e + 4); $p->ws = true; $p->num = ++$this->seq;
            unset($this->pending[(int)$p->sock]); $this->peers[(int)$p->sock] = $p;
            if (isset($this->opt['onConnect'])) ($this->opt['onConnect'])($p);
            $this->wsData($p);
            return;
        }
        $len = max(0, (int)($hd['content-length'] ?? 0));
        if ($len > $this->settings['maxPacket']) { $this->httpReply($p, 413, 'text/plain', 'payload too large'); return; }
        if (strlen($p->buf) < $e + 4 + $len) return;   // 본문이 덜 옴
        $body = substr($p->buf, $e + 4, $len);
        if ($method === 'OPTIONS') { $this->httpReply($p, 204, '', '', ['Access-Control-Allow-Methods' => 'GET, POST, PUT, DELETE, OPTIONS', 'Access-Control-Allow-Headers' => '*']); return; }
        $path = (string)parse_url($url, PHP_URL_PATH); $qs = (string)parse_url($url, PHP_URL_QUERY); parse_str($qs, $query);
        $f = $this->routes[$path] ?? ($this->routes['*'] ?? null);
        if (!$f) { $this->httpReply($p, 404, 'text/plain', 'not found'); return; }
        try {
            $v = $f(['method' => $method, 'path' => $path, 'query' => $query, 'body' => $body, 'headers' => $hd]);
            if (is_string($v)) $this->httpReply($p, 200, 'text/plain', $v);
            else $this->httpReply($p, 200, 'application/json', self::enc($v));
        } catch (\Throwable $ex) { $this->httpReply($p, 500, 'text/plain', self::errMsg($ex)); }
    }

    private function kill(JdhPeer $p, int $code): void { self::rawWrite($p->sock, chr(0x88) . chr(2) . pack('n', $code)); $p->closed = true; $p->buf = ''; }

    private function wsData(JdhPeer $p): void {   // 받은 바이트에서 틀을 꺼냄
        $max = $this->settings['maxPacket'];
        while (!$p->closed) {
            $b = $p->buf; $L = strlen($b); if ($L < 2) return;
            $b0 = ord($b[0]); $b1 = ord($b[1]); $fin = $b0 & 0x80; $op = $b0 & 15; $masked = $b1 & 0x80; $n = $b1 & 127; $o = 2;
            if ($n === 126) { if ($L < 4) return; $n = unpack('n', substr($b, 2, 2))[1]; $o = 4; }
            elseif ($n === 127) { if ($L < 10) return; $u = unpack('N2', substr($b, 2, 8)); $n = $u[1] ? PHP_INT_MAX : $u[2]; $o = 10; }
            if ($n > $max || strlen($p->frag) + $n > $max) { $this->kill($p, 1009); return; }   // 패킷 최대 (serverSettings.json maxPacket)
            $mk = ''; if ($masked) { if ($L < $o + 4) return; $mk = substr($b, $o, 4); $o += 4; }
            if ($L < $o + $n) return;
            $pl = substr($b, $o, $n);
            if ($masked && $n) { $pl = substr($b, $o, $n) ^ substr(str_repeat($mk, intdiv($n + 3, 4)), 0, $n); }
            $p->buf = (string)substr($b, $o + $n);
            if ($op === 8) { $p->close(); return; }
            if ($op === 9) { self::rawWrite($p->sock, chr(0x8A) . chr(strlen($pl)) . $pl); continue; }
            if ($op === 10) continue;
            if ($op === 0 || $op === 1 || $op === 2) {
                $p->frag .= $pl;
                if (!$fin) continue;
                $s = $p->frag; $p->frag = '';
                $ps = $this->settings['perSec'];
                if ($ps) { $now = time(); if ($now !== $p->msgSec) { $p->msgSec = $now; $p->msgN = 0; } if (++$p->msgN > $ps) { $this->kill($p, 1008); return; } }   // 연결마다 초당 메시지
                $this->msg($p, $s);
            }
        }
    }

    private function closePeer(JdhPeer $p): void {
        $k = (int)$p->sock;
        if ($p->sock) @fclose($p->sock);
        unset($this->pending[$k]);
        if (isset($this->peers[$k])) { unset($this->peers[$k]); if (isset($this->opt['onClose'])) ($this->opt['onClose'])($p); }
    }

    private function timers(): float {   // 다음 타이머까지 남은 초 (없으면 0.5)
        $now = microtime(true); $next = 0.5;
        foreach ($this->timers as $i => $t) {
            if ($now >= $t[1]) { $this->timers[$i][1] = $now + $t[0]; try { ($t[2])(); } catch (\Throwable $e) { self::out('✖ 타이머: ' . self::errMsg($e)); } }
            $next = min($next, max(0, $this->timers[$i][1] - $now));
        }
        return $next;
    }

    public function run(): void {
        if ($this->running) return; $this->running = true;
        if ($this->stdioPeer) {   // 게임이 끝나면 (표준 입력이 닫히면) 같이 끝남
            while (($ln = fgets(STDIN)) !== false) { $ln = rtrim($ln, "\r\n"); if (trim($ln) !== '') $this->msg($this->stdioPeer, $ln); }
            return;
        }
        if (!$this->server) return;
        for (;;) {
            $r = [$this->server];
            foreach ($this->pending as $p) $r[] = $p->sock;
            foreach ($this->peers as $p) $r[] = $p->sock;
            if ($this->useConsole) $r[] = STDIN;
            $w = null; $x = null;
            $wait = $this->timers(); $sec = (int)$wait; $us = (int)(($wait - $sec) * 1e6);
            $n = @stream_select($r, $w, $x, $sec, $us);
            if ($n === false) { usleep(10000); continue; }
            foreach ($r as $s) {
                if ($s === $this->server) { $this->accept(); continue; }
                if ($this->useConsole && $s === STDIN) {
                    $d = fread(STDIN, 8192);
                    if ($d === '' || $d === false) { if (feof(STDIN)) $this->useConsole = false; continue; }   // 콘솔이 닫힘 (리디렉트) — 서버는 계속
                    $this->conBuf .= $d;
                    while (($i = strpos($this->conBuf, "\n")) !== false) { $ln = rtrim(substr($this->conBuf, 0, $i), "\r"); $this->conBuf = (string)substr($this->conBuf, $i + 1); $this->consoleLine($ln); }
                    continue;
                }
                $k = (int)$s; $p = $this->peers[$k] ?? ($this->pending[$k] ?? null); if (!$p) continue;
                $d = @fread($s, 65536);
                if ($d === '' || $d === false) { if (feof($s) || $d === false) $p->closed = true; }
                else { $p->buf .= $d; if ($p->ws) $this->wsData($p); else $this->onHead($p); }
            }
            foreach ($this->pending as $p) if ($p->closed) $this->closePeer($p);
            foreach ($this->peers as $p) if ($p->closed) $this->closePeer($p);
        }
    }
}

// 서버 설정 serverSettings.json (지금 폴더 · server.bat 이 서버 폴더로 옮겨 둠) — 없으면 null · 틀리면 오류 (jdh_bridge.js 와 같은 항목)
function jdh_settings(?string $file = null): ?array {
    $file = $file ?? getcwd() . DIRECTORY_SEPARATOR . 'serverSettings.json';
    if (!is_file($file)) return null;
    $t = preg_replace('/^\xEF\xBB\xBF/', '', (string)file_get_contents($file));
    $S = json_decode($t);
    if (json_last_error() !== JSON_ERROR_NONE) throw new \RuntimeException('serverSettings.json 을 읽지 못했습니다 — { "port": 7000 } 꼴의 JSON 이어야 합니다 (' . json_last_error_msg() . ')');
    if (!($S instanceof \stdClass)) throw new \RuntimeException('serverSettings.json 은 { } 꼴이어야 합니다');
    $S = (array)$S; $KEYS = ['port', 'host', 'maxPacket', 'perSec', 'maxClients', 'pfx', 'password', 'cert', 'key', 'upnp'];
    foreach (array_keys($S) as $k) if (!in_array($k, $KEYS, true)) throw new \RuntimeException("serverSettings.json 에 모르는 항목 '$k' 이(가) 있습니다 (" . implode(' · ', $KEYS) . ')');
    foreach (['maxPacket', 'perSec', 'maxClients'] as $k) if (isset($S[$k]) && !((is_int($S[$k]) || is_float($S[$k])) && $S[$k] >= 0)) throw new \RuntimeException("serverSettings.json 의 $k 는 0 이상의 수입니다 (0 = 기본 · 제한 없음)");
    if (isset($S['upnp']) && !is_bool($S['upnp'])) throw new \RuntimeException('serverSettings.json 의 upnp 는 true 또는 false 입니다');
    if (isset($S['port']) && !(is_int($S['port']) && $S['port'] >= 1 && $S['port'] <= 65535)) throw new \RuntimeException('serverSettings.json 의 port 는 1 ~ 65535 입니다');
    return $S;
}

function jdh__autorun(JdhBridge $b): void {   // run() 을 쓰지 않았으면 파일이 끝난 뒤 돎 (JS 처럼) — exit() 이나 치명 오류로 끝났으면 돌지 않음
    register_shutdown_function(function () use ($b) {
        $e = error_get_last();
        if ($e && in_array($e['type'], [E_ERROR, E_PARSE, E_CORE_ERROR, E_COMPILE_ERROR, E_USER_ERROR], true)) return;
        if (!empty($GLOBALS['__jdh_exit'])) return;
        $b->run();
    });
}

// 표준 입출력 (zer.spawn 으로 띄웠을 때)
function jdh_stdio(): JdhBridge { $b = new JdhBridge(); $b->startStdio(); jdh__autorun($b); return $b; }

// WebSocket + HTTP 서버 (zer.connect) — serverSettings.json 이 있으면 그대로 ($opt 가 이김) · 없으면 127.0.0.1:7000
//   $opt: port · host · maxPacket · perSec · maxClients · upnp · settings => false (파일 안 읽음) · console => false · onConnect / onClose => fn($peer)
function jdh_serve(array $opt = []): JdhBridge { $b = new JdhBridge(); $b->startServe($opt); jdh__autorun($b); return $b; }

// PortBreaker: jdh port open <포트> --hold 를 자식으로 — 이 서버가 끝나면 (표준 입력 파이프가 닫히면) 공유기의 포트를 닫고 끝남
function jdh_port_breaker(int $port, string $host) {
    if ($host === '127.0.0.1' || $host === 'localhost') { JdhBridge::out('⚠ PortBreaker — serverSettings.json 의 host 가 이 PC 만 (127.0.0.1) 이라 공유기 포트를 열지 않습니다'); return null; }
    $name = 'server';
    $pj = @file_get_contents(getcwd() . DIRECTORY_SEPARATOR . 'project.jbs');
    if ($pj !== false && preg_match('/^\s*name\s*=\s*(.+?)\s*$/m', $pj, $m)) $name = preg_replace('/["<>&\']/', '_', $m[1]);
    $exe = getenv('JDH_EXE') ?: 'jdh';
    $p = @proc_open([$exe, 'port', 'open', (string)$port, '--hold', '--desc', 'JawBreaker:' . $name], [0 => ['pipe', 'r'], 1 => STDOUT, 2 => STDERR], $pipes);
    if (!is_resource($p)) { JdhBridge::out("⚠ PortBreaker — jdh 를 찾지 못해 공유기 포트를 열지 않았습니다 (JDH 가 깔린 PC 에서 · 또는 jdh port open $port 를 따로 실행)"); return null; }
    return [$p, $pipes];   // 파이프를 쥐고 있음 — PHP 가 끝나면 닫혀 jdh 가 스스로 포트를 닫음
}

// 서버 주소를 찍음 — 이 PC (127.0.0.1) 와 같은 네트워크의 다른 기기 (휴대폰 등) 가 쓸 주소 · jdh_show_urls($b) 도 됨
function jdh_show_urls($port, bool $tls = false): void {
    if ($port instanceof JdhBridge) { $tls = !empty($port->settings['tls']); $port = $port->port; }
    $w = $tls ? 'wss' : 'ws'; $ips = [];
    $u = @stream_socket_client('udp://192.0.2.1:9', $en, $es, 1);   // 보내지 않음 — 이 PC 가 밖으로 나갈 때 쓰는 주소만 알아냄
    if ($u) { $me = (string)stream_socket_get_name($u, false); fclose($u); $ip = preg_replace('/:\d+$/', '', $me); if ($ip && $ip !== '0.0.0.0' && strpos($ip, '127.') !== 0) $ips[] = $ip; }
    foreach ((array)@gethostbynamel((string)gethostname()) as $ip) if ($ip && strpos($ip, '127.') !== 0 && !in_array($ip, $ips, true)) $ips[] = $ip;
    JdhBridge::out("⇄ 서버 열림 — 이 PC: $w://127.0.0.1:$port" . ($ips ? ' · 같은 네트워크 (휴대폰 등): ' . implode(' · ', array_map(fn($ip) => "$w://$ip:$port", $ips)) : ''));
    JdhBridge::out('  게임에서: zer.connect("srv", "위 주소");   (처음이면 Windows 방화벽이 물을 수 있음 — 허용)');
}
