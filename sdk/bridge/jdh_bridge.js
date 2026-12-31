// jdh_bridge.js — JawBreaker 게임과 주고받는 Node 백엔드 도우미 (설치할 것 없음 · Node 18+)
//
//   게임 쪽:  zer.connect("p", "ws://127.0.0.1:7000");   (웹 · EXE)
//             zer.spawn("p", "node", ["back.js"]);        (EXE 만 · 표준 입출력으로 연결)
//             jaw.call("p", "score", [3, 4]) as ("v");    jaw.send("p", "hit", [10, 20]);   jaw.recv("p") as ("e");
//
//   이쪽 (back.js):
//     const jdh = require('./jdh_bridge');
//     const b = process.argv.includes('--stdio') ? jdh.stdio() : jdh.serve({ port: 7000 });   // host: '0.0.0.0' = 다른 PC · 휴대폰도 (기본은 이 PC 만)
//     b.expose('score', (a, b) => a * b);            // 게임의 jaw.call 에 답함 (async 함수도 됨)
//     b.on('hit', (v, peer) => b.send('boom', v));    // 게임의 jaw.send 를 받음
//     b.send('spawn', [1, 2]);                         // 게임에 알림 → jaw.recv 로 [이름, 값]
//
//   규약 (JSON 한 줄 = 메시지 하나 · WebSocket 은 글자 틀 하나 = 메시지 하나):
//     게임 → 여기  {"t":"call","id":1,"fn":"score","args":[3,4]}   → 답  {"t":"ret","id":1,"v":12}  (실패 {"t":"err","id":1,"msg":"…"})
//     양쪽         {"t":"ev","name":"hit","v":[10,20]}
//   값: 숫자 · 문자열 · 배열 (리스트 · compound) · true/false → 1/0 · null → 0 · { } (객체) 는 쓰지 않음
//
//   서버 콘솔 (serve · server.bat 창에 명령을 쳐 넣음): /help · /list · /kick 번호|id · /banip IP|번호 · /banid id|번호 · /unban IP|id · /bans
//     그 밖의 줄 = b.console(line => …) · 코드에서 b.setId(peer, 'id') · b.kick(peer|번호|id) · b.banIp(…) · b.banId(…) · b.unban(…) · b.bans()
//     밴 목록 = data/bans.json ({"ip": [...], "id": [...]} · 다시 켜도 그대로) · peer.num = 연결번호 · peer.ip · peer.id
'use strict';
const http = require('http'), https = require('https'), crypto = require('crypto'), fs = require('fs'), path = require('path');

class Bridge {
  constructor() { this.fns = new Map(); this.evs = new Map(); this.peers = new Set(); this.routes = new Map(); this.consoleFn = null; this.banIps = new Set(); this.banIds = new Set(); this.seq = 0; }
  // ---- 서버 콘솔 · 강퇴 · 밴 ----
  console(fn) { this.consoleFn = fn; return this; }
  _find(x) { if (x && typeof x === 'object') return x; const s = String(x); for (const p of this.peers) if (String(p.num) === s || (p.id && p.id === s)) return p; return null; }
  _drop(p, why) { console.log(`⛔ 연결 ${p.num} (${p.ip}${p.id ? ' · ' + p.id : ''}) — ${why}`); p.close(); if (p.destroy) p.destroy(); }
  _bansLoad() { try { const j = JSON.parse(fs.readFileSync(this.banFile, 'utf8')); for (const x of j.ip || []) this.banIps.add(String(x)); for (const x of j.id || []) this.banIds.add(String(x)); } catch (e) { if (e.code !== 'ENOENT') console.log('⚠ data/bans.json 을 읽지 못했습니다 — 밴 목록 없이 시작합니다'); } }
  _bansSave() { try { fs.mkdirSync(path.dirname(this.banFile), { recursive: true }); fs.writeFileSync(this.banFile + '.tmp', JSON.stringify({ ip: [...this.banIps], id: [...this.banIds] }) + '\n'); fs.renameSync(this.banFile + '.tmp', this.banFile); } catch (e) { console.log('⚠ data/bans.json 에 저장하지 못했습니다 (밴은 이번 실행 동안만)'); } }
  _sweep() { for (const p of [...this.peers]) { if (this.banIps.has(p.ip)) this._drop(p, 'IP 밴'); else if (p.id && this.banIds.has(p.id)) this._drop(p, 'id 밴'); } }
  setId(peer, id) { const p = this._find(peer); if (!p) return this; p.id = String(id || ''); if (p.id && this.banIds.has(p.id)) this._drop(p, 'id 밴'); return this; }
  kick(x) { const p = this._find(x); if (!p) return false; this._drop(p, '강퇴'); return true; }
  banIp(x) { const p = this._find(x); const ip = p ? p.ip : String(x); if (!/[.:]/.test(ip)) throw new Error(`'${x}' 은(는) IP 도 연결번호도 아닙니다`); this.banIps.add(ip); this._bansSave(); console.log('⛔ IP 밴: ' + ip); this._sweep(); return this; }
  banId(x) { const p = this._find(x); const id = p && p.id ? p.id : String(x); if (!id) throw new Error('id 가 비었습니다'); this.banIds.add(id); this._bansSave(); console.log('⛔ id 밴: ' + id); this._sweep(); return this; }
  unban(x) { const s = String(x), had = this.banIps.delete(s) | this.banIds.delete(s); if (had) { this._bansSave(); console.log('✔ 밴 풀림: ' + s); } return !!had; }
  bans() { return [...[...this.banIps].map(v => ['ip', v]), ...[...this.banIds].map(v => ['id', v])]; }
  _consoleLine(line) {
    const m = /^\/(help|list|kick|banip|banid|unban|bans)(?:\s+(.*?))?\s*$/.exec(line);
    if (!m) { if (line.trim() && this.consoleFn) { try { this.consoleFn(line); } catch (e) { console.error(e); } } return; }
    const [, c, a = ''] = m;
    try {
      if (c === 'help') console.log('  /list = 접속 목록 · /kick 번호|id = 강퇴 · /banip IP|번호 = IP 밴 · /banid id|번호 = id 밴 · /unban IP|id = 밴 풀기 · /bans = 밴 목록\n  그 밖의 줄은 b.console(line => …) 로 받음');
      else if (c === 'list') { console.log(`  접속 ${this.peers.size}`); for (const p of this.peers) console.log(`    ${p.num}  ${p.ip}  ${p.id || '-'}`); }
      else if (c === 'bans') { console.log(`  IP 밴 ${this.banIps.size} · id 밴 ${this.banIds.size}`); for (const v of this.banIps) console.log('    ip  ' + v); for (const v of this.banIds) console.log('    id  ' + v); }
      else if (!a) console.log(`✖ /${c} 다음에 대상을 씁니다 (/help)`);
      else if (c === 'kick') { if (!this.kick(a)) console.log(`✖ 연결 '${a}' 이(가) 없습니다 (/list 로 번호 · id 확인)`); }
      else if (c === 'banip') this.banIp(a); else if (c === 'banid') this.banId(a);
      else if (!this.unban(a)) console.log(`✖ '${a}' 은(는) 밴 목록에 없습니다 (/bans)`);
    } catch (e) { console.log('✖ ' + e.message); }
  }
  // HTTP: b.http('/api/score', req => 값) — req = { method, path, query, body, headers } · 글자는 text · 그 밖은 JSON · '*' = 나머지 모두 (serve 에서만)
  http(path, fn) { this.routes.set(path, fn); return this; }
  expose(name, fn) { this.fns.set(name, fn); return this; }
  on(name, fn) { this.evs.set(name, fn); return this; }
  send(name, v, peer) { const m = JSON.stringify({ t: 'ev', name, v: v === undefined ? 0 : v }); for (const p of peer ? [peer] : this.peers) p.write(m); return this; }
  async _msg(peer, line) {
    let m; try { m = JSON.parse(line); } catch (e) { return; }
    if (!m || typeof m !== 'object') return;
    if (typeof m.fn === 'object') m.fn = ''; if (typeof m.name === 'object') m.name = '';   // 이름은 글자만 (글자로 바꿀 수 없는 것을 보내 서버를 끄지 못하게)
    if (m.t === 'ping') { peer.write(JSON.stringify({ t: 'pong', v: typeof m.v === 'number' ? m.v : 0 })); return; }   // 게임의 zer.ping (받은 시각을 그대로)
    if (m.t === 'call') {
      const f = this.fns.get(m.fn);
      if (!f) { peer.write(JSON.stringify({ t: 'err', id: m.id, msg: `'${m.fn}' 함수가 없습니다` })); return; }
      try { const v = await f(...(Array.isArray(m.args) ? m.args : []), peer); peer.write(JSON.stringify({ t: 'ret', id: m.id, v: v === undefined ? 0 : v })); }
      catch (e) { peer.write(JSON.stringify({ t: 'err', id: m.id, msg: String(e && e.message || e) })); }
    } else if (m.t === 'ev') { const f = this.evs.get(m.name) || this.evs.get('*'); if (f) { try { await f(m.v, peer, m.name); } catch (e) { console.error(e); } } }
  }
}

// 표준 입출력 (zer.spawn 으로 띄웠을 때) — 한 줄 = 메시지 하나 · 로그는 console.error 로 (stdout 은 규약 전용)
function stdio() {
  const b = new Bridge(), peer = { write: s => process.stdout.write(s + '\n') };
  b.peers.add(peer); let buf = '';
  process.stdin.setEncoding('utf8');
  process.stdin.on('data', d => { buf += d; let i; while ((i = buf.indexOf('\n')) >= 0) { const ln = buf.slice(0, i).replace(/\r$/, ''); buf = buf.slice(i + 1); if (ln.trim()) b._msg(peer, ln); } });
  process.stdin.on('end', () => process.exit(0));   // 게임이 끝나면 같이 끝남
  return b;
}

// 서버 설정 serverSettings.json (지금 폴더 · server.bat 이 서버 폴더로 옮겨 둠) — 없으면 null · 틀리면 오류
//   {"port": 7000, "host": "0.0.0.0", "maxPacket": 1048576, "perSec": 20, "maxClients": 100, "pfx": "", "password": "", "upnp": false}
//   "cert": "fullchain.pem", "key": "privkey.pem" = PEM 인증서 (Let's Encrypt) — pfx 대신 · 파일이 바뀌면 한 시간 안에 다시 읽음
//   upnp = true: PortBreaker — 켤 때 공유기에 포트를 엶 (jdh port open … --hold 를 같이 띄움 · 이 서버가 끝나면 그쪽이 닫음 · JDH 가 깔린 PC 에서)
function settings(file = path.join(process.cwd(), 'serverSettings.json')) {
  let t; try { t = fs.readFileSync(file, 'utf8'); } catch (e) { if (e.code === 'ENOENT') return null; throw e; }
  let S; try { S = JSON.parse(t.replace(/^\uFEFF/, '')); } catch (e) { throw new Error('serverSettings.json 을 읽지 못했습니다 — { "port": 7000 } 꼴의 JSON 이어야 합니다 (' + e.message + ')'); }
  if (!S || typeof S !== 'object' || Array.isArray(S)) throw new Error('serverSettings.json 은 { } 꼴이어야 합니다');
  const KEYS = ['port', 'host', 'maxPacket', 'perSec', 'maxClients', 'pfx', 'password', 'cert', 'key', 'upnp'];
  for (const k of Object.keys(S)) if (!KEYS.includes(k)) throw new Error(`serverSettings.json 에 모르는 항목 '${k}' 이(가) 있습니다 (${KEYS.join(' · ')})`);
  for (const k of ['maxPacket', 'perSec', 'maxClients']) if (S[k] !== undefined && !(typeof S[k] === 'number' && S[k] >= 0)) throw new Error(`serverSettings.json 의 ${k} 는 0 이상의 수입니다 (0 = 기본 · 제한 없음)`);
  if (S.upnp !== undefined && typeof S.upnp !== 'boolean') throw new Error('serverSettings.json 의 upnp 는 true 또는 false 입니다');
  if (S.port !== undefined && !(Number.isInteger(S.port) && S.port >= 1 && S.port <= 65535)) throw new Error('serverSettings.json 의 port 는 1 ~ 65535 입니다');
  if (S.cert && S.pfx) throw new Error('serverSettings.json 에 pfx 와 cert 를 같이 쓸 수 없습니다 — .pfx 하나 또는 cert (PEM 인증서) + key (PEM 개인 키)');
  if (!S.cert !== !S.key) throw new Error('serverSettings.json 의 cert (PEM 인증서) 와 key (PEM 개인 키) 는 같이 씁니다 (예: "cert": "fullchain.pem", "key": "privkey.pem")');
  return S;
}

// WebSocket + HTTP 서버 (zer.connect) — serverSettings.json 이 있으면 그대로 (opt 가 이김) · 없으면 127.0.0.1:7000
//   maxPacket = HTTP 본문 · 메시지 최대 바이트 (0 = 16MB · 넘으면 413 · 1009 로 닫음) · perSec = IP 마다 초당 새 접속 · 연결마다 초당 메시지 (넘으면 끊음 · 1008)
//   maxClients = 동시 WebSocket 접속 (넘으면 503) · pfx (+ password) 또는 cert + key (PEM) = https · wss
function serve(opt = {}) {
  const S = opt.settings === false ? null : settings(), C = Object.assign({}, S || {}, opt);
  const b = new Bridge(), port = C.port || 7000, host = C.host || (S ? '0.0.0.0' : '127.0.0.1');
  const maxPacket = Math.min(C.maxPacket || 16777216, 16777216), perSec = C.perSec || 0, maxClients = C.maxClients || 0;
  b.port = port; b.settings = { port, host, maxPacket, perSec, maxClients, tls: !!(C.pfx || C.cert) };
  b.banFile = path.join(process.cwd(), 'data', 'bans.json'); b._bansLoad();
  // 인터넷에서 바로 온 접속이 지어낸 「내 주소는 …」 머리는 빼고 넘김 (이 컴퓨터 · 같은 네트워크의 프록시가 붙인 것은 남김)
  const near = ip => /^(127\.|10\.|192\.168\.|169\.254\.|172\.(1[6-9]|2\d|3[01])\.|100\.(6[4-9]|[7-9]\d|1[01]\d|12[0-7])\.|::1$|f[cd]|fe80:)/i.test(ip);
  const clean = q => near(ipOf(q.socket)) ? q.headers : Object.fromEntries(Object.entries(q.headers).filter(([k]) => !/^(x-)?forwarded|^(x-real|x-client|client|x-cluster-client|true-client|cf-connecting|fastly-client)-ip$|^x-(original-url|rewrite-url|original-host|host)$/.test(k)));
  // 속인 머리: 한 번만 와야 하는 것이 두 번 · Host 가 주소 모양이 아님 · 본문을 chunked 로 (어긋난 길이 등은 node 가 거절)
  const lies = q => { const n = {}; for (let i = 0; i < q.rawHeaders.length; i += 2) { const k = q.rawHeaders[i].toLowerCase(); if (n[k] && /^(host|transfer-encoding|origin|upgrade|sec-websocket-key|sec-websocket-version|authorization|content-type|content-encoding)$/.test(k)) return true; n[k] = 1; }
    return !!n['transfer-encoding'] || (q.headers.host === undefined ? q.httpVersion !== '1.0' : !/^(\[[0-9A-Fa-f:.]+\]|[^\s/@:?#\\]+)(:\d{1,5})?$/.test(q.headers.host)); };
  const ipOf = sock => String(sock.remoteAddress || '').replace(/^::ffff:/, '');
  const rate = new Map(); let rateSec = 0;   // IP 마다 이번 초의 새 접속 수
  const handler = (q, r) => {
    const cors = { 'Access-Control-Allow-Origin': '*' };
    if (lies(q)) { r.writeHead(400, { 'Content-Length': 0, Connection: 'close' }); r.end(); return; }
    if (b.banIps.has(ipOf(q.socket))) { r.writeHead(403, { 'Content-Type': 'text/plain; charset=utf-8', 'Content-Length': 6 }); r.end('banned'); return; }   // IP 밴
    if (q.method === 'OPTIONS') { r.writeHead(204, { ...cors, 'Access-Control-Allow-Methods': 'GET, POST, PUT, DELETE, OPTIONS', 'Access-Control-Allow-Headers': '*' }); r.end(); return; }
    let u; try { u = new URL(q.url.replace(/^\/+/, '/'), 'http://x'); } catch (e) { r.writeHead(400, { 'Content-Length': 0, Connection: 'close' }); r.end(); return; }   // 읽을 수 없는 주소
    const f = b.routes.get(u.pathname) || b.routes.get('*');
    if (!f) { r.writeHead(404, { ...cors, 'Content-Type': 'text/plain; charset=utf-8', 'Content-Length': 9 }); r.end('not found'); return; }
    let body = '', size = 0, over = false; q.setEncoding('utf8');
    q.on('data', d => { if (over) return; size += Buffer.byteLength(d); if (size > maxPacket) { over = true; r.writeHead(413, { ...cors, 'Content-Type': 'text/plain; charset=utf-8', 'Content-Length': 17, Connection: 'close' }); r.end('payload too large'); q.destroy(); return; } body += d; });
    q.on('end', async () => {
      if (over) return;
      try {
        const v = await f({ method: q.method, path: u.pathname, query: Object.fromEntries(u.searchParams), body, headers: clean(q) });
        const txt = typeof v === 'string', out = Buffer.from(txt ? v : JSON.stringify(v === undefined ? null : v), 'utf8');
        r.writeHead(200, { ...cors, 'Content-Type': (txt ? 'text/plain' : 'application/json') + '; charset=utf-8', 'Content-Length': out.length }); r.end(out);
      } catch (e) { const out = Buffer.from(String(e && e.message || e), 'utf8'); r.writeHead(500, { ...cors, 'Content-Type': 'text/plain; charset=utf-8', 'Content-Length': out.length }); r.end(out); }
    });
  };
  const tlsOpt = () => C.cert ? { cert: fs.readFileSync(C.cert), key: fs.readFileSync(C.key) } : { pfx: fs.readFileSync(C.pfx), passphrase: C.password || '' };
  const tls = !!(C.pfx || C.cert), srv = tls ? https.createServer(tlsOpt(), handler) : http.createServer(handler);
  if (tls) {   // (0.10.1) 한 시간마다 인증서 파일이 바뀌었는지 보고 바뀌었으면 새 접속부터 새 인증서 (못 읽으면 옛 것 그대로)
    const mt = () => [C.cert || C.pfx, C.key].filter(Boolean).map(f => { try { return fs.statSync(f).mtimeMs; } catch { return -1; } }).join(',');
    let last = mt();
    setInterval(() => { const m = mt(); if (m === last) return; try { srv.setSecureContext(tlsOpt()); last = m; console.log('🔒 인증서를 다시 읽었습니다'); } catch (e) {} }, 3600e3).unref();
  }
  if (perSec) srv.on('connection', sock => {   // IP 마다 초당 새 접속
    const now = Math.floor(Date.now() / 1000); if (now !== rateSec) { rate.clear(); rateSec = now; }
    const ip = sock.remoteAddress || '', n = (rate.get(ip) || 0) + 1; rate.set(ip, n);
    if (n > perSec) sock.destroy();
  });
  srv.on('upgrade', (req, sock, first) => {
    sock.on('error', () => {});   // 답하기 전에 끊긴 접속도 서버를 끄지 않게 맨 먼저
    const key = req.headers['sec-websocket-key'];
    if (!key || lies(req)) { sock.destroy(); return; }
    if (b.banIps.has(ipOf(sock))) { console.log('⛔ 밴된 IP ' + ipOf(sock) + ' 의 접속을 막았습니다'); sock.end('HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n'); setTimeout(() => sock.destroy(), 100); return; }
    if (maxClients && b.peers.size >= maxClients) { sock.end('HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n'); return; }
    const acc = crypto.createHash('sha1').update(key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
    sock.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${acc}\r\n\r\n`);
    const peer = {
      write(s) { const p = Buffer.from(s, 'utf8'), n = p.length, h = n < 126 ? Buffer.from([0x81, n]) : n < 65536 ? Buffer.from([0x81, 126, n >> 8, n & 255]) : Buffer.concat([Buffer.from([0x81, 127, 0, 0, 0, 0]), Buffer.from([(n >>> 24) & 255, (n >>> 16) & 255, (n >>> 8) & 255, n & 255])]); try { sock.write(Buffer.concat([h, p])); } catch (e) {} },
      close() { try { sock.end(Buffer.from([0x88, 0])); } catch (e) {} },
      destroy() { setTimeout(() => sock.destroy(), 200); },
      num: ++b.seq, ip: ipOf(sock), id: ''
    };
    b.peers.add(peer); if (opt.onConnect) opt.onConnect(peer);
    let buf = Buffer.alloc(0), frag = [], fragN = 0, msgSec = 0, msgN = 0;
    const kill = code => { try { sock.end(Buffer.from([0x88, 2, code >> 8, code & 255])); } catch (e) {} sock.destroy(); buf = Buffer.alloc(0); };
    sock.on('data', d => {
      if (sock.destroyed) return;
      buf = Buffer.concat([buf, d]);
      for (;;) {
        if (buf.length < 2) return;
        const fin = buf[0] & 0x80, op = buf[0] & 15, masked = buf[1] & 0x80; let n = buf[1] & 127, o = 2;
        if (n === 126) { if (buf.length < 4) return; n = buf.readUInt16BE(2); o = 4; } else if (n === 127) { if (buf.length < 10) return; n = Number(buf.readBigUInt64BE(2)); o = 10; }
        const m = masked ? buf.subarray(o, o + 4) : null; o += masked ? 4 : 0;
        if (n > maxPacket || fragN + n > maxPacket || (op >= 8 && n > 125)) { kill(1009); return; }   // 패킷 최대 (serverSettings.json maxPacket)
        if (buf.length < o + n) return;
        const p = Buffer.from(buf.subarray(o, o + n)); if (m) for (let i = 0; i < n; i++) p[i] ^= m[i & 3];
        buf = buf.subarray(o + n);
        if (op === 8) { peer.close(); sock.destroy(); return; }
        if (op === 9) { try { sock.write(Buffer.concat([Buffer.from([0x8A, p.length]), p])); } catch (e) {} continue; }
        if (op === 1 || op === 2 || op === 0) { frag.push(p); fragN += n; if (fin) {
          fragN = 0;
          if (perSec) { const now = Math.floor(Date.now() / 1000); if (now !== msgSec) { msgSec = now; msgN = 0; } if (++msgN > perSec) { kill(1008); return; } } const s = Buffer.concat(frag).toString('utf8'); frag = []; b._msg(peer, s); }
        }
      }
    });
    sock.on('close', () => { b.peers.delete(peer); if (opt.onClose) opt.onClose(peer); });
    if (first && first.length) sock.unshift(first);   // 악수와 같이 온 첫 메시지
  });
  srv.listen(port, host);
  if (S) console.log(`⇄ serverSettings.json — maxPacket ${maxPacket} · perSec ${perSec} · maxClients ${maxClients}${host === '127.0.0.1' ? ' · 이 PC 만 (127.0.0.1)' : ''}${C.pfx || C.cert ? ' · https · wss' : ''}`);
  b.server = srv;
  if (opt.console !== false && process.stdin) {   // 서버 콘솔 (server.bat 창) — 표준 입력 한 줄씩
    let cb = ''; process.stdin.setEncoding('utf8');
    process.stdin.on('data', d => { cb += d; let i; while ((i = cb.indexOf('\n')) >= 0) { const ln = cb.slice(0, i).replace(/\r$/, ''); cb = cb.slice(i + 1); b._consoleLine(ln); } });
    process.stdin.on('error', () => {});
    console.log('  콘솔 명령: /help · /list · /kick · /banip · /banid · /unban · /bans (그 밖의 줄은 b.console(line => …))');
  }
  if (C.upnp) b.upnp = portBreaker(port, host);
  return b;
}
// PortBreaker: jdh port open <포트> --hold 를 자식으로 — 표준 입력 파이프가 닫히면 (이 서버가 끝나면) 공유기의 포트를 닫고 끝남
function portBreaker(port, host) {
  if (host === '127.0.0.1' || host === 'localhost') { console.log('⚠ PortBreaker — serverSettings.json 의 host 가 이 PC 만 (127.0.0.1) 이라 공유기 포트를 열지 않습니다'); return null; }
  let name = 'server';
  try { const m = /^\s*name\s*=\s*(.+?)\s*$/m.exec(fs.readFileSync(path.join(process.cwd(), 'project.jbs'), 'utf8')); if (m) name = m[1].replace(/["<>&']/g, '_'); } catch (e) {}
  const cp = require('child_process').spawn(process.env.JDH_EXE || 'jdh', ['port', 'open', String(port), '--hold', '--desc', 'JawBreaker:' + name], { stdio: ['pipe', 'inherit', 'inherit'], detached: true, windowsHide: true });   // detached: Windows 에서 node 가 끝날 때 자식을 같이 죽이지 않게 (libuv 의 job) — 파이프가 닫혀 jdh 가 스스로 닫고 끝남
  cp.on('error', () => console.log('⚠ PortBreaker — jdh 를 찾지 못해 공유기 포트를 열지 않았습니다 (JDH 가 깔린 PC 에서 · 또는 jdh port open ' + port + ' 를 따로 실행)'));
  cp.stdin.on('error', () => {});
  return cp;
}
// 서버 주소를 찍음 — 이 PC (127.0.0.1) 와 같은 네트워크의 다른 기기 (휴대폰 등) 가 쓸 주소
function showUrls(port, tls) {   // showUrls(b) 도 됨 (serve 가 돌려준 것 · 포트 · wss 를 앎)
  if (port && typeof port === 'object') { tls = port.settings && port.settings.tls; port = port.port; }
  const os = require('os'), ips = [], w = tls ? 'wss' : 'ws';
  for (const list of Object.values(os.networkInterfaces())) for (const a of list || []) if (a.family === 'IPv4' && !a.internal) ips.push(a.address);
  console.log(`⇄ 서버 열림 — 이 PC: ${w}://127.0.0.1:${port}` + (ips.length ? ' · 같은 네트워크 (휴대폰 등): ' + ips.map(ip => `${w}://${ip}:${port}`).join(' · ') : ''));
  console.log('  게임에서: zer.connect("srv", "위 주소");   (처음이면 Windows 방화벽이 물을 수 있음 — 허용)');
}
module.exports = { serve, stdio, Bridge, showUrls, settings };
