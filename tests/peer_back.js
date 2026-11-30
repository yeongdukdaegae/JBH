// 시험용 백엔드 (sdk/bridge/jdh_bridge.js) — node tests/peer_back.js [포트]  ·  --stdio 면 표준 입출력 (zer.spawn)
const jdh = require('../sdk/bridge/jdh_bridge');
const b = process.argv.includes('--stdio') ? jdh.stdio() : jdh.serve({ port: +(process.argv[2] || 7010) });
b.expose('score', (a, c) => a * c);
b.expose('greet', n => 'hi ' + n);
b.expose('pair', x => [x, 'x' + x]);
b.expose('slow', () => new Promise(r => setTimeout(() => r(1), 200)));
b.expose('fail', () => { throw new Error('일부러 실패'); });
b.on('hit', (v, peer) => b.send('boom', v[0] + v[1], peer));
b.expose('me', () => ({ name: 'lee', lv: 3, bag: { gold: 10 } }));   // { } → 게임에서 [[이름, 값], …] · c["name"]
b.on('ping', (v, peer) => { b.send('other', 1, peer); b.send('pong', v, peer); });   // receiveFor("p", "pong") 은 other 를 남겨 둠
// 웹 API (zer.get · zer.request 시험) — 같은 포트의 HTTP
b.http('/api/hello', r => 'hello ' + r.query.name);
b.http('/api/echo', r => ({ got: JSON.parse(r.body || 'null'), h: r.headers['x-test'] || '', m: r.method }));
if (!process.argv.includes('--stdio')) console.log('peer_back ready');
