// 채팅 · 점수판 서버 예제 (Node.js 18+) — server.bat 을 두 번 누르거나 JawBreaker Dev. 의 ▶ · chat-server-jb 와 같은 일 · 같은 게임 (examples/chat-game) 이 접속
//   설정: serverSettings.json (jdh_bridge 의 serve() 가 읽음) · 저장: data/scores.json · data/chat.json
const fs = require('fs'), path = require('path'), jdh = require('./jdh_bridge');
const DATA = path.join(__dirname, 'data'); fs.mkdirSync(DATA, { recursive: true });
const load = (n, d) => { try { return JSON.parse(fs.readFileSync(path.join(DATA, n), 'utf8')); } catch (e) { return d; } };
const save = (n, v) => { const f = path.join(DATA, n); fs.writeFileSync(f + '.tmp', JSON.stringify(v)); fs.renameSync(f + '.tmp', f); };   // 쓰는 도중 꺼져도 깨지지 않게
const scores = load('scores.json', {}), chat = load('chat.json', []);
const names = new Map();   // 연결 (peer) → 이름
const top = n => Object.entries(scores).sort((a, b) => b[1] - a[1]).slice(0, n);   // [["이름", 점수], …]

const b = jdh.serve({ onClose: peer => { const who = names.get(peer); names.delete(peer); if (who) b.send('chat', `[서버] ${who} 님이 나갔습니다`); } });
jdh.showUrls(b);

b.on('join', (name, peer) => {
  names.set(peer, String(name));
  b.send('history', chat.slice(-20), peer);           // 들어온 사람에게만 최근 대화
  b.send('chat', `[서버] ${name} 님이 들어왔습니다`);  // 모두에게
});
b.on('chat', (text, peer) => {
  const line = `${names.get(peer) || '?'}: ${text}`;
  chat.push(line); if (chat.length > 200) chat.splice(0, chat.length - 200);
  save('chat.json', chat); b.send('chat', line);
});
b.on('score', (v, peer) => {
  const who = names.get(peer); if (!who) return;
  if (!(who in scores) || v > scores[who]) { scores[who] = v; save('scores.json', scores); b.send('chat', `[서버] ${who} 님의 새 최고 점수: ${v}`); }
});
b.expose('top', () => top(5));                       // 게임의 zer.ask("srv", "top", [])
b.http('/api/top', () => top(10));                   // 브라우저: http://127.0.0.1:7000/api/top
setInterval(() => console.log(`[상태] 접속 ${b.peers.size} · 점수 ${Object.keys(scores).length}명 · 대화 ${chat.length}줄`), 30000);
