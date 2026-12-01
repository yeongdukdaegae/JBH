// PortBreaker 시험용 가짜 STUN (RFC 5389 Binding · XOR-MAPPED-ADDRESS 로 정한 주소를 돌려줌)
//   node tests/stun_fake.js [포트=3479] [공인 주소=198.51.100.7] → JDH_PORT_STUN=127.0.0.1:3479
'use strict';
const dgram = require('dgram');
const port = +(process.argv[2] || 3479), ip = (process.argv[3] || '198.51.100.7').split('.').map(Number);
const s = dgram.createSocket('udp4');
s.on('message', (m, r) => {
  if (m.length < 20 || m.readUInt16BE(0) !== 1) return;
  const a = Buffer.alloc(12); a.writeUInt16BE(0x0020, 0); a.writeUInt16BE(8, 2); a[5] = 1; a.writeUInt16BE(r.port ^ 0x2112, 6);
  for (let i = 0; i < 4; i++) a[8 + i] = ip[i] ^ m[4 + i];
  const h = Buffer.from(m.subarray(0, 20)); h.writeUInt16BE(0x0101, 0); h.writeUInt16BE(a.length, 2);
  s.send(Buffer.concat([h, a]), r.port, r.address); console.log('stun', r.address + ':' + r.port);
});
s.bind(port, '127.0.0.1', () => console.log('fake stun 127.0.0.1:' + port + ' → ' + ip.join('.')));
