// node 에서 wasm 판 엔진으로 프로젝트를 돌림 (시험용) — node runtime/wasm/run.mjs [--check] <프로젝트 폴더> [--main 파일.jb]
//   EXE (jdh run) 와 같은 줄이 나오는지 보는 데 씀 · 화면 · 소리 · 네트워크는 아직 (M1)
import fs from 'fs'; import path from 'path'; import { fileURLToPath, pathToFileURL } from 'url';
// 엔진 연결 코드는 jbw/*.mjs 를 이름 차례로 이은 것 (build.sh 와 같음 — 엔진을 빌드하지 않은 폴더에서도 돌게 여기서 이음)
const here = path.dirname(fileURLToPath(import.meta.url));
fs.mkdirSync(here + '/out', { recursive: true });
fs.writeFileSync(here + '/out/jbw.mjs', fs.readdirSync(here + '/jbw').filter(f => f.endsWith('.mjs')).sort().map(f => fs.readFileSync(here + '/jbw/' + f, 'utf8')).join(''));
const { load } = await import('./out/jbw.mjs');
const args = process.argv.slice(2); let check = false, dir = null, pick = '', wasm = path.join(here, 'jbw.wasm');
for (let i = 0; i < args.length; i++) {
  if (args[i] === '--check') check = true; else if (args[i] === '--main') pick = args[++i]; else if (args[i] === '--wasm') wasm = args[++i]; else dir = args[i];
}
if (!dir) { console.error('사용법: node run.mjs [--check] <프로젝트 폴더> [--main 파일.jb]'); process.exit(2); }
// Use python: JDH_PYODIDE = pyodide 꾸러미 폴더 (npm 의 pyodide) — 있으면 미리 띄워 넘김
let py = null;
if (process.env.JDH_PYODIDE) { const { loadPyodide } = await import(pathToFileURL(path.join(process.env.JDH_PYODIDE, 'pyodide.mjs')).href); py = await loadPyodide({ indexURL: path.resolve(process.env.JDH_PYODIDE) + path.sep }); }
const e = await load(fs.readFileSync(wasm), { py });
const walk = (d, rel = '') => { for (const n of fs.readdirSync(d)) { if (n.startsWith('.')) continue; const f = path.join(d, n), r = rel ? rel + '/' + n : n; if (fs.statSync(f).isDirectory()) { if (!(rel === '' && (n === 'build' || n.endsWith('_data')))) walk(f, r); } else e.file(r, fs.readFileSync(f)); } };
walk(dir);
if (!e.build(pick)) process.exit(1);
if (check) { console.log('검사 통과'); process.exit(0); }
process.exit(await e.run());
