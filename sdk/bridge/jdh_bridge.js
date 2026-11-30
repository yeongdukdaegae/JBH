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
'use strict';
const http = require('http'), crypto = require('crypto');

class Bridge {
  constructor() { this.fns = new Map(); this.evs = new Map(); this.peers = new Set(); this.routes = new Map(); }
  // HTTP: b.http('/api/score', req => 값) — req = { method, path, query, body, headers } · 글자는 text · 그 밖은 JSON · '*' = 나머지 모두 (serve 에서만)
  http(path, fn) { this.routes.set(path, fn); return this; }
  expose(name, fn) { this.fns.set(name, fn); return this; }
  on(name, fn) { this.evs.set(name, fn); return this; }
  send(name, v, peer) { const m = JSON.stringify({ t: 'ev', name, v: v === undefined ? 0 : v }); for (const p of peer ? [peer] : this.peers) p.write(m); return this; }
  async _msg(peer, line) {
    let m; try { m = JSON.parse(line); } catch (e) { return; }
    if (!m || typeof m !== 'object') return;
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

// localhost WebSocket 서버 (zer.connect) — 기본은 127.0.0.1 에서만 받음
function serve(opt = {}) {
  const b = new Bridge(), port = opt.port || 7000, host = opt.host || '127.0.0.1';
  const srv = http.createServer((q, r) => {
    const cors = { 'Access-Control-Allow-Origin': '*' };
    if (q.method === 'OPTIONS') { r.writeHead(204, { ...cors, 'Access-Control-Allow-Methods': 'GET, POST, PUT, DELETE, OPTIONS', 'Access-Control-Allow-Headers': '*' }); r.end(); return; }
    const u = new URL(q.url, 'http://x'), f = b.routes.get(u.pathname) || b.routes.get('*');
    if (!f) { r.writeHead(404, { ...cors, 'Content-Type': 'text/plain; charset=utf-8', 'Content-Length': 9 }); r.end('not found'); return; }
    let body = ''; q.setEncoding('utf8'); q.on('data', d => { body += d; });
    q.on('end', async () => {
      try {
        const v = await f({ method: q.method, path: u.pathname, query: Object.fromEntries(u.searchParams), body, headers: q.headers });
        const txt = typeof v === 'string', out = Buffer.from(txt ? v : JSON.stringify(v === undefined ? null : v), 'utf8');
        r.writeHead(200, { ...cors, 'Content-Type': (txt ? 'text/plain' : 'application/json') + '; charset=utf-8', 'Content-Length': out.length }); r.end(out);
      } catch (e) { const out = Buffer.from(String(e && e.message || e), 'utf8'); r.writeHead(500, { ...cors, 'Content-Type': 'text/plain; charset=utf-8', 'Content-Length': out.length }); r.end(out); }
    });
  });
  srv.on('upgrade', (req, sock) => {
    const key = req.headers['sec-websocket-key'];
    if (!key) { sock.destroy(); return; }
    const acc = crypto.createHash('sha1').update(key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
    sock.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${acc}\r\n\r\n`);
    const peer = {
      write(s) { const p = Buffer.from(s, 'utf8'), n = p.length, h = n < 126 ? Buffer.from([0x81, n]) : n < 65536 ? Buffer.from([0x81, 126, n >> 8, n & 255]) : Buffer.concat([Buffer.from([0x81, 127, 0, 0, 0, 0]), Buffer.from([(n >>> 24) & 255, (n >>> 16) & 255, (n >>> 8) & 255, n & 255])]); try { sock.write(Buffer.concat([h, p])); } catch (e) {} },
      close() { try { sock.end(Buffer.from([0x88, 0])); } catch (e) {} }
    };
    b.peers.add(peer); if (opt.onConnect) opt.onConnect(peer);
    let buf = Buffer.alloc(0), frag = [];
    sock.on('data', d => {
      buf = Buffer.concat([buf, d]);
      for (;;) {
        if (buf.length < 2) return;
        const fin = buf[0] & 0x80, op = buf[0] & 15, masked = buf[1] & 0x80; let n = buf[1] & 127, o = 2;
        if (n === 126) { if (buf.length < 4) return; n = buf.readUInt16BE(2); o = 4; } else if (n === 127) { if (buf.length < 10) return; n = Number(buf.readBigUInt64BE(2)); o = 10; }
        const m = masked ? buf.subarray(o, o + 4) : null; o += masked ? 4 : 0;
        if (buf.length < o + n) return;
        const p = Buffer.from(buf.subarray(o, o + n)); if (m) for (let i = 0; i < n; i++) p[i] ^= m[i & 3];
        buf = buf.subarray(o + n);
        if (op === 8) { peer.close(); sock.destroy(); return; }
        if (op === 9) { try { sock.write(Buffer.concat([Buffer.from([0x8A, p.length]), p])); } catch (e) {} continue; }
        if (op === 1 || op === 2 || op === 0) { frag.push(p); if (fin) { const s = Buffer.concat(frag).toString('utf8'); frag = []; b._msg(peer, s); } }
      }
    });
    sock.on('close', () => { b.peers.delete(peer); if (opt.onClose) opt.onClose(peer); });
    sock.on('error', () => {});
  });
  srv.listen(port, host);
  b.server = srv;
  return b;
}
// 서버 주소를 찍음 — 이 PC (127.0.0.1) 와 같은 네트워크의 다른 기기 (휴대폰 등) 가 쓸 주소
function showUrls(port) {
  const os = require('os'), ips = [];
  for (const list of Object.values(os.networkInterfaces())) for (const a of list || []) if (a.family === 'IPv4' && !a.internal) ips.push(a.address);
  console.log(`⇄ 서버 열림 — 이 PC: ws://127.0.0.1:${port}` + (ips.length ? ' · 같은 네트워크 (휴대폰 등): ' + ips.map(ip => `ws://${ip}:${port}`).join(' · ') : ''));
  console.log('  게임에서: zer.connect("srv", "위 주소");   (처음이면 Windows 방화벽이 물을 수 있음 — 허용)');
}
module.exports = { serve, stdio, Bridge, showUrls };
