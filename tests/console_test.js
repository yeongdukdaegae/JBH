// 서버 콘솔 시험 — node tests/console_test.js <실행 명령 …>
//   서버 (tests/fixtures/console-main.jb) 를 띄워 표준 입력에 명령을 쳐 넣고, WebSocket 클라이언트로 강퇴 · id 밴 · IP 밴을 확인 · 마지막 줄 "console test ok"
const { spawn } = require('child_process');
const cmd = process.argv.slice(2); if (!cmd.length) { console.error('usage: node console_test.js <server command…>'); process.exit(2); }
const srv = spawn(cmd[0], cmd.slice(1), { stdio: ['pipe', 'pipe', 'inherit'] });
let out = ''; srv.stdout.on('data', d => { out += d; process.stdout.write(d); });
const sleep = ms => new Promise(r => setTimeout(r, ms));
const say = l => { process.stdout.write('> ' + l + '\n'); srv.stdin.write(l + '\n'); };
const waitFor = async (re, ms = 8000) => { const t = Date.now(); while (Date.now() - t < ms) { if (re.test(out)) return true; await sleep(50); } return false; };
function client(name) {   // 접속 → login 보냄 · 닫히면 closed = true
  return new Promise(res => {
    const ws = new WebSocket('ws://127.0.0.1:7470'); const c = { ws, closed: false, welcome: false };
    ws.onopen = () => { ws.send(JSON.stringify({ t: 'ev', name: 'login', v: name })); };
    ws.onmessage = e => { try { const m = JSON.parse(e.data); if (m.t === 'ev' && m.name === 'welcome') { c.welcome = true; res(c); } } catch {} };
    ws.onclose = () => { c.closed = true; res(c); };
    ws.onerror = () => { c.closed = true; res(c); };   // 403 (밴된 IP) 이면 close 없이 error 만 오는 브라우저 · node 가 있음
  });
}
const fails = []; const ok = (cond, what) => { console.log((cond ? '[ok] ' : '[FAIL] ') + what); if (!cond) fails.push(what); };
(async () => {
  if (!await waitFor(/콘솔 명령/, 300000)) {   /* jdh run 이면 처음에 실행기를 만듦 */ ok(false, 'server started'); srv.kill(); process.exit(1); }
  say('/unban 127.0.0.1'); say('/unban bob'); say('/unban carl'); await sleep(300);   // 지난 시험의 밴 목록이 남아 있으면 지움
  const a = await client('alice'), b = await client('bob');
  ok(a.welcome && b.welcome, 'two clients logged in');
  say('/list'); ok(await waitFor(/alice/) && /bob/.test(out), '/list shows ids');
  say('hello server'); ok(await waitFor(/console hello server/), 'plain line reaches zer.receive');
  say('/kick alice'); await sleep(500); ok(a.closed, '/kick alice closes alice'); ok(!b.closed, 'bob still connected');
  say('/banid bob'); await sleep(500); ok(b.closed, '/banid bob closes bob');
  const b2 = await client('bob'); await sleep(300); ok(b2.closed && !b2.welcome || b2.closed, 'banned id bob is closed again after login');
  say('code ban carl'); await sleep(300); const c = await client('carl'); await sleep(300); ok(c.closed, 'zer.banId from code');
  say('code unban carl'); await sleep(300); const c2 = await client('carl'); await sleep(300); ok(c2.welcome && !c2.closed, 'zer.unban from code');
  say('/banip 127.0.0.1'); await sleep(500); ok(c2.closed, '/banip closes current connection');
  const d = await client('dave'); ok(d.closed && !d.welcome, 'banned IP cannot connect');
  say('/bans'); ok(await waitFor(/ip  127\.0\.0\.1/), '/bans lists the IP');
  say('/unban 127.0.0.1'); say('/unban bob'); await sleep(300);
  const e = await client('erin'); ok(e.welcome && !e.closed, 'after /unban the IP can connect');
  e.ws.send(JSON.stringify({ t: 'ev', name: 'kickme', v: 0 })); await sleep(500); ok(e.closed, 'zer.kick from code');
  say('count'); ok(await waitFor(/bans \[\]/), 'zer.bans empty after unban');
  say('quit'); ok(await waitFor(/console done/), 'server ends');
  await sleep(300); srv.kill();
  console.log(fails.length ? 'console test FAIL: ' + fails.join(' · ') : 'console test ok'); process.exit(fails.length ? 1 : 0);
})();
