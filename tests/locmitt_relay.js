// Locmitt 짧은 코드 시험용 MQTT 중계 (WebSocket · 하위 프로토콜 "mqtt" · QoS 0 · 주제는 그대로 맞춤)
//   node tests/locmitt_relay.js [포트=7098] → JDH_LOCMITT_RELAY=ws://127.0.0.1:7098/mqtt
//   실제로는 공개 중계 (broker.emqx.io · broker.hivemq.com · test.mosquitto.org) 를 씀
'use strict';
const http = require('http'), crypto = require('crypto');
const port = +(process.argv[2] || 7098), subs = new Map();   // 주제 → Set(소켓)
const frame = b => { const n = b.length, h = n < 126 ? Buffer.from([0x82, n]) : n < 65536 ? Buffer.from([0x82, 126, n >> 8, n & 255]) : Buffer.concat([Buffer.from([0x82, 127, 0, 0, 0, 0]), Buffer.from([n >>> 24, (n >> 16) & 255, (n >> 8) & 255, n & 255])]); return Buffer.concat([h, b]); };
const pkt = (t, body) => { const len = []; let x = body.length; do { let d = x % 128; x = Math.floor(x / 128); if (x) d |= 128; len.push(d); } while (x); return Buffer.concat([Buffer.from([t, ...len]), body]); };
const srv = http.createServer((q, s) => { s.writeHead(426); s.end(); });
srv.on('upgrade', (req, so) => {
  const key = req.headers['sec-websocket-key']; if (!key) return so.destroy();
  const acc = crypto.createHash('sha1').update(key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
  so.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${acc}\r\nSec-WebSocket-Protocol: mqtt\r\n\r\n`);
  let wbuf = Buffer.alloc(0), mbuf = Buffer.alloc(0); const mine = new Set();
  const send = b => { try { so.write(frame(b)); } catch (e) {} };
  so.on('data', d => {
    wbuf = Buffer.concat([wbuf, d]);
    for (;;) {
      if (wbuf.length < 2) break; let n = wbuf[1] & 127, o = 2; const op = wbuf[0] & 15;
      if (n === 126) { if (wbuf.length < 4) break; n = wbuf.readUInt16BE(2); o = 4; } else if (n === 127) { if (wbuf.length < 10) break; n = wbuf.readUInt32BE(6); o = 10; }
      const mk = wbuf[1] & 128 ? wbuf.slice(o, o + 4) : null; if (mk) o += 4; if (wbuf.length < o + n) break;
      let p = wbuf.slice(o, o + n); if (mk) p = Buffer.from(p.map((b, i) => b ^ mk[i & 3])); wbuf = wbuf.slice(o + n);
      if (op === 8) { so.end(); return; } if (op !== 2 && op !== 0 && op !== 1) continue;
      mbuf = Buffer.concat([mbuf, p]);
      for (;;) {
        if (mbuf.length < 2) break; let len = 0, mul = 1, k = 1, d2;
        do { if (k >= mbuf.length) { len = -1; break; } d2 = mbuf[k++]; len += (d2 & 127) * mul; mul *= 128; } while (d2 & 128);
        if (len < 0 || mbuf.length < k + len) break;
        const t = mbuf[0] >> 4, body = mbuf.slice(k, k + len); mbuf = mbuf.slice(k + len);
        if (t === 1) send(pkt(0x20, Buffer.from([0, 0])));
        else if (t === 8) { const tl = body.readUInt16BE(2), tp = body.slice(4, 4 + tl).toString(); if (!subs.has(tp)) subs.set(tp, new Set()); subs.get(tp).add(send); mine.add(tp); send(pkt(0x90, Buffer.from([body[0], body[1], 0]))); }
        else if (t === 3) { const tl = body.readUInt16BE(0), tp = body.slice(2, 2 + tl).toString(); console.log('publish', tp, body.length); for (const f of subs.get(tp) || []) f(pkt(0x30, body)); }
        else if (t === 12) send(pkt(0xD0, Buffer.alloc(0)));
      }
    }
  });
  const bye = () => { for (const tp of mine) subs.get(tp)?.delete(send); };
  so.on('close', bye); so.on('error', bye);
});
srv.listen(port, () => console.log('relay ws://127.0.0.1:' + port + '/mqtt'));
