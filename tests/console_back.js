// 서버 콘솔 시험용 node 서버 (tests/console_test.js 가 띄움) — console-main.jb 와 같은 줄을 찍음
const jdh = require('../sdk/bridge/jdh_bridge');
const b = jdh.serve({ port: 7470, settings: false });
b.on('login', (v, peer) => { b.setId(peer, v); console.log('login ' + v + ' id ' + (peer.id || '')); b.send('welcome', v, peer); });
b.on('kickme', (v, peer) => b.kick(peer));
b.console(line => {
  console.log('console ' + line);
  if (line === 'code ban carl') b.banId('carl');
  if (line === 'code unban carl') b.unban('carl');
  if (line === 'count') { console.log('bans ' + JSON.stringify(b.bans())); console.log('clients ' + b.peers.size); }
  if (line === 'quit') { console.log('console done'); process.exit(0); }
});
