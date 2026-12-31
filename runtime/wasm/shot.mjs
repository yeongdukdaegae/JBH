// 브라우저 (Playwright · Chrome) 에서 wasm 판으로 프로젝트를 돌리고 화면을 찍음 (시험용)
//   node runtime/wasm/shot.mjs <프로젝트 폴더> <결과.png> [ms=1500] [WxH=960x540]
//   로그 (print · ✖) 는 표준 출력으로
import fs from 'fs'; import path from 'path'; import { fileURLToPath } from 'url';
const { chromium } = await import(process.env.PW || 'playwright');
const here = path.dirname(fileURLToPath(import.meta.url));
const [dir, out, msA, sizeA] = process.argv.slice(2);
if (!dir || !out) { console.error('사용법: node shot.mjs <프로젝트 폴더> <결과.png> [ms] [WxH]'); process.exit(2); }
const ms = +(msA || 1500), [W, H] = (sizeA || '960x540').split('x').map(Number);
const files = {};
const walk = (d, rel = '') => { for (const n of fs.readdirSync(d)) { if (n.startsWith('.')) continue; const f = path.join(d, n), r = rel ? rel + '/' + n : n; if (fs.statSync(f).isDirectory()) { if (!(rel === '' && (n === 'build' || n.endsWith('_data')))) walk(f, r); } else files[r] = fs.readFileSync(f).toString('base64'); } };
walk(dir);
const b = await chromium.launch({ ...(process.env.CHROME ? { executablePath: process.env.CHROME } : {}), args: ['--no-sandbox', '--use-gl=swiftshader', '--enable-unsafe-swiftshader'] });
const pg = await b.newPage({ viewport: { width: W, height: H }, deviceScaleFactor: 1 });
if (process.env.JBW_INIT) await pg.addInitScript({ path: process.env.JBW_INIT });   // 페이지보다 먼저 돌 스크립트 (가짜 게임패드 등)
pg.on('console', m => console.log(m.text())); pg.on('pageerror', e => console.log('PAGEERR ' + e.message));
await pg.route('http://jbw.test/**', r => { const u = new URL(r.request().url()); const f = path.join(here, u.pathname.slice(1)); r.fulfill({ body: fs.readFileSync(f), contentType: f.endsWith('.mjs') ? 'text/javascript' : f.endsWith('.wasm') ? 'application/wasm' : 'text/html' }); });
await pg.route('http://jbw.test/', r => r.fulfill({ contentType: 'text/html', body: '<!doctype html><meta charset=utf-8><style>html,body{margin:0;height:100%;background:#000}canvas{display:block;width:100vw;height:100vh}</style><canvas id=c hidden></canvas>' }));
await pg.goto('http://jbw.test/');
const code = await pg.evaluate(async ([files, ms]) => {
  const { load } = await import('http://jbw.test/out/jbw.mjs');
  const wasm = await (await fetch('http://jbw.test/jbw.wasm')).arrayBuffer();
  const out = s => console.log(s.replace(/\n$/, '')), e = await load(wasm, { out, err: out, canvas: document.getElementById('c'), project: 'shot' });
  for (const [p, b64] of Object.entries(files)) e.file(p, Uint8Array.from(atob(b64), c => c.charCodeAt(0)));
  if (!e.build()) return 1;
  window.__jbw = e;
  e.run({ frame: () => new Promise(r => requestAnimationFrame(r)) }).then(c => { window.__done = c; });
  await new Promise(r => setTimeout(r, ms));
  return window.__done ?? -1;
}, [files, ms]);
await pg.screenshot({ path: out });
console.log('exit ' + code + ' → ' + out);
await b.close();
