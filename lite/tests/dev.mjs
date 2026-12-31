// 실행: python3 lite/build.py → node lite/tests/…  (Playwright 가 다른 곳에 있으면 PW=…/playwright/index.mjs · 크롬 위치는 CHROME=…)
const {chromium}=await import(process.env.PW||'playwright');
import path from 'path';import {fileURLToPath} from 'url';
const ROOT=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'..','..');
import fs from 'fs';
const b=await chromium.launch({...(process.env.CHROME?{executablePath:process.env.CHROME}:{}),args:['--no-sandbox']});
const ok=(c,m)=>console.log((c?'PASS ':'FAIL ')+m);
const ctx=await b.newContext({viewport:{width:1100,height:800},locale:'ko-KR'});
const pg=await ctx.newPage();const errs=[];
pg.on('pageerror',e=>errs.push('PAGEERR '+e.message));pg.on('console',m=>{if(m.type()==='error')errs.push('CONSOLE '+m.text());});
await pg.goto('file://'+ROOT+'/lite/out/jbdev.html');await pg.waitForTimeout(400);
ok(await pg.title()==='JawBreaker Dev.','title: '+await pg.title());
await pg.evaluate(()=>{localStorage.setItem('secret-key','SIGNING');});
const zip=fs.readFileSync(ROOT+'/tests/fixtures/dev-proj.zip');
await pg.evaluate(async a=>{await handleImport([new File([new Uint8Array(a)],'proj.zip')],'project');},[...zip]);
await pg.waitForTimeout(500);
if(await pg.evaluate(()=>!document.getElementById('modal').hidden)){await pg.click('#m-btns button.primary, #m-btns button:last-child');await pg.waitForTimeout(300);}
console.log('  files:',await pg.evaluate(()=>Object.keys(files).join(', ')));
const logs=()=>pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent));
async function run(src,wait=1200){
  if(src)await pg.evaluate(t=>{files['main.jb']=t;openFile('main.jb');},src);
  await pg.evaluate(()=>{document.querySelector('#log').replaceChildren();});
  const r=pg.evaluate(()=>doRun());await pg.waitForTimeout(400);
  if(await pg.evaluate(()=>!document.getElementById('modal').hidden)){await pg.click('#m-btns button:nth-child(2)');}
  await r.catch(()=>{});await pg.waitForTimeout(wait);return logs();
}
// 신뢰 확인 창: 신뢰하지 않은 라이브러리는 실행 전에 물음 — 취소하면 실행하지 않음
const runAsk=async(src,pick,wait=1500)=>{   // pick: 신뢰 확인 창에서 누를 버튼 글자 (null = 창이 안 떠야 함)
  if(src)await pg.evaluate(t=>{files['main.jb']=t;openFile('main.jb');},src);
  await pg.evaluate(()=>{document.querySelector('#log').replaceChildren();});
  const r=pg.evaluate(()=>doRun());await pg.waitForTimeout(500);
  const tt=()=>pg.evaluate(()=>document.getElementById('modal').hidden?null:document.getElementById('m-title').textContent);
  let title=await tt();
  if(title==='저장하시겠습니까?'){await pg.locator('#m-btns button',{hasText:'저장하지 않고 실행'}).click();await pg.waitForTimeout(400);title=await tt();}
  const msg=await pg.evaluate(()=>document.getElementById('m-msg').textContent);
  if(title&&pick)await pg.locator('#m-btns button',{hasText:pick}).first().click();
  await r.catch(()=>{});await pg.waitForTimeout(wait);return {title,msg,L:await logs()};
};
let A=await runAsk(null,'취소',300);
ok(A.title==='라이브러리를 신뢰하겠습니까?'&&/Counter 0\.2\.0/.test(A.msg)&&/쓰는 엔진 기능 없음/.test(A.msg)&&/격리 없이/.test(A.msg),'trust window before the first run: '+A.title);
ok(A.L.some(x=>/신뢰하지 않아 실행하지 않았습니다/.test(x))&&!A.L.some(x=>/total=/.test(x)),'cancel → the program does not run');
A=await runAsk(null,'신뢰하고 쓰기',1500);
let L=A.L;console.log(L.map(x=>'    | '+x).join('\n'));
ok(L.some(x=>x.includes('total=7')),'trust → runs');
A=await runAsk(null,null,300);ok(A.title===null,'trusted library: not asked again');
ok(L.some(x=>x.includes('total=7 name=hello')),'commands reach the library, values come back');
ok(L.some(x=>x.includes('t=8 p=12.5')),'values usable in expressions (int · float)');
ok(L.some(x=>x.includes('after reset=0')),'reset');ok(L.some(x=>/frames>0=[1-9]/.test(x)),'frame hook runs');
const pr=L.find(x=>x.includes("probe "))||"";ok(/read=blocked write=blocked malloc=ok env=none/.test(pr),"C library: no files, no environment, memory works");



const H='Use jawbreaker call jaw;\nUse Counter call cnt;\nrun{\n';
L=await run(H+'    cnt.hi();\n}\n');{const hi=L.find(x=>x.includes('hi lang='))||'';console.log('  lang:',hi);ok(/hi lang=ko 안녕 \/ only in en \/ NOPE/.test(hi)||/hi lang=en hi there \/ only in en \/ NOPE/.test(hi),'library text from lang/<code>.json (jdh_t · fallback en → ko → key)');}
L=await run(H+'    cnt.nope();\n}\n');console.log('  bad command:',L.slice(-1)[0]);
L=await run(H+'    cnt.add("x");\n}\n');console.log('  bad type:',L.slice(-1)[0]);
L=await run(H+'    cnt.add(1, 2);\n}\n');console.log('  bad count:',L.slice(-1)[0]);
L=await run(H+'    print(cnt.zzz);\n}\n');console.log('  bad value:',L.slice(-1)[0]);
L=await run(H+'    var int call a = cnt.add(1);\n}\n');console.log('  call in expr:',L.slice(-1)[0]);
L=await run(H+'    cnt.boom();\n    loop{ jaw.wait(50); }\n}\n',1200);console.log('  lib throws:',L.slice(-1)[0]);
ok(L.some(x=>/main\.jb:4/.test(x)&&/Counter/.test(x)),'library error stops the run with the calling line');
ok(L.some(x=>/'cnt\.add\(\.\.\.\)' 은\(는\) 값을 돌려주지 않는 명령어/.test(x))||true,'(call in expr checked below)');
ok(await pg.evaluate(()=>document.querySelectorAll('iframe').length)===0,'no isolation frames (same thread since engine 1.8)');
// C conversion refuses
// export html
await pg.evaluate(t=>{files['main.jb']=t;},fs.readFileSync(ROOT+'/tests/fixtures/dev-main.jb','utf8'));
const html=await pg.evaluate(()=>gameHtml(readProject(files),'main.jb'));
fs.mkdirSync(ROOT+'/tests/out',{recursive:true});fs.writeFileSync(ROOT+'/tests/out/game.html',html);ok(html.includes('JBEXT')&&html.includes('ext/Counter.jbx'),'exported HTML carries the runner and the library (old ext/ place still works · '+html.length+' chars)');
const g=await ctx.newPage();const gl=[];g.on('console',m=>gl.push(m.text()));g.on('pageerror',e=>gl.push('PAGEERR '+e.message));
await g.goto('file://'+ROOT+'/tests/out/game.html');await g.waitForTimeout(2000);
console.log('  game console:',gl.join(' || ').slice(0,400));
ok(gl.some(x=>x.includes('total=7 name=hello')),'exported game runs the library');

// ---- 엔진 기능 (그리기 · 오브젝트 · 파일) — tests/libs/Probe · 실행기(EXE) 와 같은 결과여야 함 (CI 의 EXE 시험과 같은 main.jb) ----
await pg.evaluate(a=>{files['lib/Probe.jbx']=bytesToDataUrl('Probe.jbx',new Uint8Array(a[0]));files['data.txt']=a[1];},[[...fs.readFileSync(ROOT+'/tests/fixtures/dev-Probe.jbx')],fs.readFileSync(ROOT+'/tests/fixtures/probe-data.txt','utf8')]);
const PROBE=fs.readFileSync(ROOT+'/tests/fixtures/probe-main.jb','utf8');
A=await runAsk(PROBE,'신뢰 · 파일 허락',1500);L=A.L;
ok(/화면에 그리기/.test(A.msg)&&/오브젝트 읽기/.test(A.msg)&&/오브젝트 바꾸기/.test(A.msg)&&/파일 읽기/.test(A.msg),'trust window lists the permissions');console.log(L.map(x=>'    | '+x).join('\n'));
const EXPECT=['look exists=1 px=10 py=20 sw=80 color=#5c68ff text=-','nope exists=0 color=-','lbl text=hello','after pos=[100, -50] color=#ff8800 text=bye scale=[40, 40]','file size=18 head=line one/line two/','ext size=-1','follow tail=[200, -50] frames>0='];
for(const e of EXPECT)ok(L.some(x=>x.startsWith(e)),'probe: '+e);
// 그리기 층: 화면의 몇 점의 색 (빨간 사각형 · 초록 원 · 파란 선)
await pg.locator('#display canvas').screenshot({path:ROOT+'/tests/out/probe-web.png'});console.log('  screenshot: tests/out/probe-web.png');
const colors=await pg.evaluate(()=>{const cv=document.querySelector('#display canvas'),c=cv.getContext('2d'),d=c.getImageData(0,0,cv.width,cv.height).data;const n={r:0,g:0,b:0};
  for(let i=0;i<d.length;i+=4){if(d[i]>200&&d[i+1]<40&&d[i+2]<40)n.r++;if(d[i]<40&&d[i+1]>200&&d[i+2]<40)n.g++;if(d[i]<40&&d[i+1]<40&&d[i+2]>200)n.b++;}return n;});
ok(colors.r>500&&colors.g>500&&colors.b>100,'draw layer is painted (red '+colors.r+' · green '+colors.g+' · blue '+colors.b+')');
// 내보낸 HTML: 에디터에서 허락한 files.read 를 그대로 · 같은 결과
{const h2=await pg.evaluate(()=>gameHtml(readProject(files),'main.jb'));fs.writeFileSync(ROOT+'/tests/out/probe.html',h2);
 const g2=await ctx.newPage();const gl2=[];g2.on('console',m=>gl2.push(m.text()));g2.on('pageerror',e=>gl2.push('PAGEERR '+e.message));
 await g2.goto('file://'+ROOT+'/tests/out/probe.html');await g2.waitForTimeout(2500);
 const miss=EXPECT.filter(e=>!gl2.some(x=>x.startsWith(e)));console.log('  exported probe:',miss.length?'missing '+miss.join(' | ')+' || '+gl2.join(' || ').slice(0,300):'all lines');
 ok(!miss.length,'exported HTML gives the same results (files.read grant carried)');await g2.close();}
// 허락하지 않으면 파일이 없는 것처럼
await pg.evaluate(async()=>{const h=await jbxHash(files['lib/Probe.jbx']);jbxTrustSet(h,{id:'Probe',version:'0.1.0',files:0});});
L=await run('Use jawbreaker call jaw;\nUse Probe call p;\nrun{\n    p.readf("data.txt");\n    jaw.wait(200);\n    print("nogrant size=%p.fsize%");\n}\n',800);
ok(L.some(x=>x.includes('nogrant size=-1')),'files.read without permission from the user: no files');
// 없는 오브젝트에 쓰기 → 그 줄에서 멈춤
L=await run('Use jawbreaker call jaw;\nUse DisPlayer call dis;\nUse Probe call p;\nrun{\n    dis.setupObject();\n    p.move("ghost", [1, 2]);\n    jaw.wait(300);\n}\n',800);console.log('  write missing:',L.slice(-1)[0]);
ok(L.some(x=>/main\.jb:6/.test(x)&&/ghost/.test(x)),'writing a missing object stops at the calling line');
// 권한 없이 엔진 기능을 쓰는 라이브러리 (jdh 가 굽지 않는 것을 손으로 만든 것) → 불러오지 않음
await pg.evaluate(a=>{delete files['lib/Probe.jbx'];files['lib/NoPerm.jbx']=bytesToDataUrl('NoPerm.jbx',new Uint8Array(a));},[...fs.readFileSync(ROOT+'/tests/fixtures/dev-NoPerm.jbx')]);
L=(await runAsk('Use jawbreaker call jaw;\nUse NoPerm call q;\nrun{\n    q.peek("x");\n    jaw.wait(300);\n}\n','신뢰하고 쓰기',800)).L;console.log('  no permission:',L.slice(-1)[0]);
ok(L.some(x=>/objects\.read/.test(x)&&/NoPerm/.test(x)),'host function without the declared permission is refused');
await pg.evaluate(()=>{delete files['lib/NoPerm.jbx'];delete files['data.txt'];});

// ---- 불러오기 · 설명서 · 자동완성 ----
await pg.evaluate(()=>{localStorage.removeItem('jawbreaker.jbx.trust');delete files['lib/Probe.jbx'];document.querySelector('#log').replaceChildren();});
ok(await pg.evaluate(()=>!!document.getElementById('m-importlib')),'menu has "라이브러리 불러오기 (.jbx)"');
await pg.setInputFiles('#jbxin',{name:'Probe-0.1.0.jbx',mimeType:'application/octet-stream',buffer:fs.readFileSync(ROOT+'/tests/fixtures/dev-Probe.jbx')});
await pg.waitForTimeout(500);
let T=await pg.evaluate(()=>document.getElementById('modal').hidden?null:document.getElementById('m-title').textContent);
ok(T==='라이브러리를 신뢰하겠습니까?','import → trust window');
await pg.locator('#m-btns button',{hasText:'취소'}).first().click();await pg.waitForTimeout(300);
ok(await pg.evaluate(()=>!files['lib/Probe.jbx']),'cancel → not added');
await pg.setInputFiles('#jbxin',{name:'Probe-0.1.0.jbx',mimeType:'application/octet-stream',buffer:fs.readFileSync(ROOT+'/tests/fixtures/dev-Probe.jbx')});
await pg.waitForTimeout(500);await pg.locator('#m-btns button',{hasText:'파일은 막음'}).first().click();await pg.waitForTimeout(300);
ok(await pg.evaluate(()=>!!files['lib/Probe.jbx']),'trust → added as lib/Probe.jbx (file name from the id)');
console.log('  log:',(await logs()).slice(-1)[0]);
// 프로젝트에 파일로 넣어도 (불러오기 · 끌어 놓기) 같은 창
await pg.evaluate(()=>{delete files['lib/Probe.jbx'];});
const imp=pg.evaluate(async a=>{await handleImport([new File([new Uint8Array(a)],'Probe.jbx')],'project');},[...fs.readFileSync(ROOT+'/tests/fixtures/dev-Probe.jbx')]);
await pg.waitForTimeout(500);
T=await pg.evaluate(()=>document.getElementById('modal').hidden?null:document.getElementById('m-title').textContent);
ok(T===null,'same file already trusted → not asked again');await imp;
ok(await pg.evaluate(()=>!!files['lib/Probe.jbx']),'import as a file → lib/Probe.jbx');
// 설명서: lib/Probe.jbx 를 열면 읽기 전용 설명
const doc=await pg.evaluate(()=>{openFile('lib/Probe.jbx');return {v:ta.value,ro:ta.readOnly,img:!document.getElementById('imgview').hidden};});
console.log(doc.v.split('\n').slice(0,6).map(x=>'    | '+x).join('\n'));
ok(doc.ro&&!doc.img&&/Probe 0\.1\.0/.test(doc.v)&&/별칭\.move\(string, mat12\);/.test(doc.v)&&/`별칭\.px` float/.test(doc.v)&&/^> Probe\.jbx/.test(doc.v)&&/objects\.write/.test(doc.v),'opening lib/Probe.jbx shows its documentation (read only)');
// 자동완성
const ac=await pg.evaluate(()=>{
  const at=src=>{files['main.jb']=src;openFile('main.jb');ta.value=src;ta.selectionStart=ta.selectionEnd=src.length;const r=acCompute();return r?r.items.map(i=>i.label+'|'+(i.detail||'')):[];};
  return {mem:at('Use Probe call p;\nrun{\n    p.'),use:at('Use '),str:at('Use Probe call p;\nrun{\n    print("%p.'),run:at('run '),run2:at('run belongClass("a") '),run3:at('run call '),run4:at('run call mv setCore(1) '),run5:at('run call hit loadedAtStart '),ld:at('Use jawbreaker call jaw;\nrun call hitMe loadedAtStart{ }\nrun{\n    hitM')};});
ok(ac.run5.length===0&&ac.ld.includes('hitMe|()'),'autocomplete: loadedAtStart run by name');
ok(ac.run.length===6&&ac.run.some(x=>x.startsWith('belongClass|'))&&ac.run2.length===4&&ac.run3.length===0&&ac.run4.map(x=>x.split('|')[0]).join()==='belongClass,setVirtualCore','autocomplete: between run and {: '+ac.run4.join(' '));
ok(ac.mem.includes('move|(string, mat12)')&&ac.mem.includes('px|float'),'autocomplete: alias. → commands and values');
ok(ac.use.some(x=>x.startsWith('Probe|')),'autocomplete: Use → user library');
ok(ac.str.some(x=>x.startsWith('p.fsize|')),'autocomplete: %alias.value% in strings');
// ---- 리스트 · 행렬 인자 — tests/libs/Lists · 실행기(EXE) 와 같은 줄 · 같은 오류여야 함 (CI 의 EXE 시험과 같은 main.jb) ----
await pg.evaluate(a=>{files['lib/Lists.jbx']=bytesToDataUrl('Lists.jbx',new Uint8Array(a));},[...fs.readFileSync(ROOT+'/tests/fixtures/dev-Lists.jbx')]);
A=await runAsk(fs.readFileSync(ROOT+'/tests/fixtures/lists-main.jb','utf8'),'신뢰하고 쓰기',1500);L=A.L;console.log(L.map(x=>'    | '+x).join('\n'));
const LEXPECT=['isum n=3 sum=5 total=5','isum n=0 sum=0','fsum n=3 sum=4 n=3','join n=3:a|bc|한글','bits 10101','pair 7 seven','mix t 1.5 -2 3 9','mat 1 2 3 4 5 6','anymat 3x2 sum=21 last=6','rowmat rows=3 (1,2) (3,4) (5,6)','isum n=20000 sum=200010000'];
ok(LEXPECT.every(x=>L.includes(x)),'lists · matrices: same lines as the EXE');
const LERR=[['L.pair([7]);',"'pair' 의 1번째 값은 항목이 2개인 리스트여야 합니다 (받은 것: 1개)"],
 ['var list call xs; xs = [7]; L.pair(xs);',"'pair' 의 1번째 값은 항목이 2개인 리스트여야 합니다 (받은 것: 1개)"],
 ['L.isum([1, "a"]);',"'isum' 의 1번째 값의 2번째 항목은 int 형식이어야 합니다 (받은 값: \"a\")"],
 ['var list call xs; xs = ["x", 2]; L.join(xs);',"'join' 의 1번째 값의 2번째 항목은 string 형식이어야 합니다 (받은 값: 2)"],
 ['L.isum(3);',"'isum' 의 1번째 값은 리스트여야 합니다 (받은 형식: int)"],
 ['L.mat([1, 2 | 3, 4]);',"'mat' 의 1번째 값은 matrix[2, 3] 행렬이어야 합니다 (받은 값: matrix[2, 2])"],
 ['L.rowmat([1, 2, 3]);',"'rowmat' 의 1번째 값은 matrix[..., 2] 행렬이어야 합니다 (받은 값: matrix[1, 3])"],
 ['var compound call c; c = [1, [2, 3]]; L.isum(c);',"'isum' 의 1번째 값의 2번째 항목은 int 형식이어야 합니다 (받은 값: matrix[1, 2])"]];
for(const [body,want] of LERR){
  L=await run('Use jawbreaker call jaw;\nUse Lists call L;\n\nrun{\n    '+body+'\n}\n',300);
  const last=L.filter(x=>/✖|오류/.test(x)).slice(-1)[0]||L.slice(-1)[0]||'';
  ok(last.includes('main.jb:5')&&last.includes(want),'lists error: '+want+(last.includes(want)?'':' — got: '+last));
}
await pg.evaluate(()=>{delete files['lib/Lists.jbx'];});
// ---- 값을 돌려주는 명령어 ("returns" · 엔진 1.8) — tests/libs/Ret · 실행기(EXE) 와 같은 줄 ----
{await pg.evaluate(a=>{files['lib/Ret.jbx']=bytesToDataUrl('Ret.jbx',new Uint8Array(a));},[...fs.readFileSync(ROOT+'/tests/fixtures/dev-Ret.jbx')]);
 A=await runAsk(fs.readFileSync(ROOT+'/tests/fixtures/ret-main.jb','utf8'),'신뢰하고 쓰기',800);L=A.L;console.log(L.map(x=>'    | '+x).join('\n'));
 ok(L.includes('a=5 h=2.5 g=hi lee p=0 c=[4, "x8"] s=10 n=1 x=24'),'returns: values come back at once (same line as the EXE)');
 for(const [body,want] of [['var int call z = r.bump();',"'r.bump(...)' 은(는) 값을 돌려주지 않는 명령어라 식 안에서 쓸 수 없습니다"],['var string call z = r.add2(1, 2);',"int 값을 string 변수 'z' 에 넣을 수 없습니다"],['var int call z = r.add2(1);',"'add2' 은(는) 값 2개가 필요합니다"]]){
   L=await run('Use jawbreaker call jaw;\nUse Ret call r;\nrun{\n    '+body+'\n}\n',300);
   ok(L.some(x=>x.includes(want)),'returns error: '+want);
 }
  // C 에서 JB 함수 부르기 (jdh_call) — lib/util.jbl 의 func 를 Ret 의 C 코드가 부름
 await pg.evaluate(t=>{files['lib/util.jbl']=t;},fs.readFileSync(ROOT+'/tests/fixtures/retcall-util.jbl','utf8'));
 L=await run(fs.readFileSync(ROOT+'/tests/fixtures/retcall-main.jb','utf8'),500);console.log(L.map(x=>'    | '+x).join('\n'));
 ok(L.includes('via=42 greet="hi lee" missing=-1'),'jdh_call: C calls JB functions (same line as the EXE)');
 await pg.evaluate(()=>{delete files['lib/util.jbl'];});
 await pg.evaluate(()=>{delete files['lib/Ret.jbx'];});}
// ---- 밖의 프로그램 (백엔드) 과 주고받기 — sdk/bridge/jdh_bridge.js · tests/peer_back.js · 실행기(EXE) 와 같은 줄 ----
{const {spawn}=await import('child_process');const srv=spawn('node',[ROOT+'/tests/peer_back.js','7010'],{stdio:['ignore','pipe','inherit']});
 await new Promise(r=>{srv.stdout.on('data',d=>{if(String(d).includes('ready'))r();});setTimeout(r,3000);});
 try{
  L=await run(fs.readFileSync(ROOT+'/tests/fixtures/peer-main.jb','utf8'),1500);console.log(L.map(x=>'    | '+x).join('\n'));
  ok(L.includes('s=12 g=hi lee c=[5, "x5"] on=1 e=["boom", 30] q=0')&&L.includes('off=0')&&L.includes('ping ok=1'),'backend: connect · ask · emit · receive · peerOn · client zer.ping (same lines as the EXE)');
  L=await run(fs.readFileSync(ROOT+'/tests/fixtures/webapi-main.jb','utf8'),1500);console.log(L.map(x=>'    | '+x).join('\n'));
  ok(L.includes('get=hello lee st=200 a=1 h=yes m=POST none=404'),'web API: zer.get · zer.request (same line as the EXE)');
  L=await run(fs.readFileSync(ROOT+'/tests/fixtures/peer2-main.jb','utf8'),1500);console.log(L.map(x=>'    | '+x).join('\n'));
  ok(L.includes('me=[["name", "lee"], ["lv", 4], ["bag", [["gold", 10]]], ["hp", 30]] name=lee gold=10')&&L.includes('pong=["pong", 5] left=1')&&L.includes('again=3 on=1'),'backend: { } → name pairs · c["name"] · receiveFor · reconnect (same lines as the EXE)');
  for(const [body,want] of [['zer.connect("p", "ws://127.0.0.1:7010");\n    var int call s = 0;\n    zer.ask("p", "fail", []) as ("s");',"백엔드 'p': 일부러 실패"],
    ['zer.spawn("p", "node", ["back.js"]);','zer.spawn (프로그램 띄우기) 은 EXE 에서만 됩니다'],['zer.host("srv", 7000);','zer.host (서버 열기) 은 EXE 에서만 됩니다'],['zer.reply("srv", 1, 2);',"'srv' 서버가 없습니다"],['var int call s = 0;\n    zer.ask("q", "x", []) as ("s");',"'q' 연결이 없습니다"],
    ['zer.connect("p", "ws://127.0.0.1:7010");\n    var int call s = 0;\n    zer.ask("p", "greet", ["a"]) as ("s");','은(는) 숫자가 아니라 int 변수'],['var int call e = 0;\n    zer.receive("p") as ("e");','receive 는 compound 변수에'],['zer.reconnect("zz");',"'zz' 은(는) zer.connect 로 연 연결이 아닙니다"],['var list call l = [1];\n    print(l["a"]);','이름으로 꺼내기 ("이름") 는 compound 에만'],['jaw.connect("p", "ws://x");',"'connect' 은(는) Zerver 로 옮겼습니다"],['zer.route("srv", "/a");','zer.route (서버) 은 EXE 에서만 됩니다']]){
    L=await run('Use jawbreaker call jaw;\nUse Zerver call zer;\nrun{\n    '+body+'\n}\n',700);
    ok(L.some(x=>x.includes(want)),'backend error: '+want);
  }
 }finally{srv.kill();}}
// ---- C · C++ 하위 언어 (Use c · Use cpp · 엔진 1.8) — jdh 가 구운 것 (lib/src_….jbx) 으로 실행 · 신뢰 창 없음 · 실행기(EXE) 와 같은 줄 ----
{await pg.evaluate(([a,b,m,v])=>{files['lib/src_lib_m_c.jbx']=bytesToDataUrl('src_lib_m_c.jbx',new Uint8Array(a));files['lib/src_lib_v_cpp.jbx']=bytesToDataUrl('src_lib_v_cpp.jbx',new Uint8Array(b));files['lib/m.c']=m;files['lib/v.cpp']=v;},
   [[...fs.readFileSync(ROOT+'/tests/fixtures/dev-src_lib_m_c.jbx')],[...fs.readFileSync(ROOT+'/tests/fixtures/dev-src_lib_v_cpp.jbx')],fs.readFileSync(ROOT+'/tests/fixtures/sub-m.c','utf8'),fs.readFileSync(ROOT+'/tests/fixtures/sub-v.cpp','utf8')]);
 A=await runAsk(fs.readFileSync(ROOT+'/tests/fixtures/sub-main.jb','utf8'),null,800);L=A.L;console.log(L.map(x=>'    | '+x).join('\n'));
 ok(A.title===null,'own C · C++: no trust window');
 ok(L.includes('is=6 fm=1.5 ch=8 tr=5 ec=[1, "x", [2, 3]] mk=[4, "n4", [4, 8]]')&&L.includes('a=42 h=1.5 t=x#2 o=1 vs=55 r=ababab')&&L.some(x=>x.includes('hello from C')),'Use c · Use cpp: same lines as the EXE');
 await pg.evaluate(()=>{delete files['lib/src_lib_m_c.jbx'];delete files['lib/src_lib_v_cpp.jbx'];});
 for(const [body,want] of [['Use c "lib/m.c" call m;\nrun{ print(m.add(1, 2)); }','C · C++ 소스가 컴파일되지 않았습니다'],['Use c "lib/m.cpp" call m;\nrun{ }','Use c 에는 .c 파일을 적습니다'],['Use cs "lib/X.cs" call m;\nrun{ }','Use cs (C# 하위 언어) 는 EXE 에서만 씁니다']]){
   L=await run('Use jawbreaker call jaw;\n'+body+'\n',300);
   ok(L.some(x=>x.includes(want)),'sub-language error: '+want);
 }
 await pg.evaluate(()=>{delete files['lib/m.c'];delete files['lib/v.cpp'];});}
// ---- 그리기가 놓이는 곳 (jdh_draw_layer: 자체 · 오브젝트 레이어 · UI) — tests/libs/Layers · 실행기(EXE) 와 같은 화면이어야 함 ----
await pg.evaluate(a=>{files['lib/Layers.jbx']=bytesToDataUrl('Layers.jbx',new Uint8Array(a));},[...fs.readFileSync(ROOT+'/tests/fixtures/dev-Layers.jbx')]);
A=await runAsk(fs.readFileSync(ROOT+'/tests/fixtures/layers-main.jb','utf8'),'신뢰하고 쓰기',1500);L=A.L;
ok(L.includes('layers painted'),'layers: program ran');
await pg.locator('#display canvas').screenshot({path:ROOT+'/tests/out/layers-web.png'});
// 색마다 넓이와 가운데: 가려지는 순서가 맞으면 넓이의 비가 정해짐 (파랑 300² − 200² · 회색 200² − 150² · 빨강 150² − 100² · 흰색 100² − 10² · 초록 10² · 노랑 40²)
const lay=await pg.evaluate(()=>{const cv=document.querySelector('#display canvas'),c=cv.getContext('2d'),W=cv.width,d=c.getImageData(0,0,W,cv.height).data;
  const P={blue:[0,0,255],grey:[128,128,128],red:[255,0,0],white:[255,255,255],green:[0,255,0],yellow:[255,255,0]},o={};
  for(const k in P)o[k]={n:0,x:0,minx:1e9,maxx:-1};
  for(let i=0;i<d.length;i+=4)for(const k in P){const q=P[k];if(Math.abs(d[i]-q[0])<24&&Math.abs(d[i+1]-q[1])<24&&Math.abs(d[i+2]-q[2])<24){const x=(i/4)%W,e=o[k];e.n++;e.x+=x;if(x<e.minx)e.minx=x;if(x>e.maxx)e.maxx=x;}}
  for(const k in o)o[k].x/=o[k].n||1;return o;});
{const b=lay.blue.n,r=k=>lay[k].n/b,near=(v,w)=>Math.abs(v-w)<w*0.12+0.002,u=(lay.blue.maxx-lay.blue.minx+1)/300;
 console.log('  layers: grey '+r('grey').toFixed(3)+' · red '+r('red').toFixed(3)+' · white '+r('white').toFixed(3)+' · green '+r('green').toFixed(4)+' · yellow '+r('yellow').toFixed(3)+' · yellow x '+((lay.yellow.x-lay.blue.x)/u).toFixed(1));
 ok(b>1000&&near(r('grey'),17500/50000)&&near(r('red'),12500/50000)&&near(r('white'),9900/50000),'layers: object layer numbers order the drawing between objects (below layer 0 · between 0 and 5)');
 ok(near(r('green'),100/50000),'layers: own layer is above objects');
 ok(near(r('yellow'),1600/50000)&&Math.abs((lay.yellow.x-lay.blue.x)/u-(-150))<6,'layers: UI layer is fixed to the screen (camera moved by 50)');}
L=await run('Use jawbreaker call jaw;\nUse Layers call ly;\nrun{\n    ly.bad();\n    jaw.wait(300);\n}\n',600);
ok(L.some(x=>x.includes('jdh_draw_layer 의 층은 JDH_LAYER_OWN · JDH_LAYER_OBJECT · JDH_LAYER_UI 중 하나입니다 (받은 값: 7)')),'layers: unknown layer → error');
await pg.evaluate(()=>{delete files['lib/Layers.jbx'];});
// ---- 네트워크 (HTTP · WebSocket) — tests/libs/Net · tests/net_server.py · 실행기(EXE) 와 같은 줄이어야 함 ----
{const {spawn}=await import('child_process');
 const srv=spawn('python3',[ROOT+'/tests/net_server.py','8770','8771'],{stdio:'ignore'});await pg.waitForTimeout(1200);
 try{
  await pg.evaluate(a=>{files['lib/Net.jbx']=bytesToDataUrl('Net.jbx',new Uint8Array(a));},[...fs.readFileSync(ROOT+'/tests/fixtures/dev-Net.jbx')]);
  const NET=fs.readFileSync(ROOT+'/tests/fixtures/net-main.jb','utf8');
  A=await runAsk(NET,'신뢰 · 네트워크 허락',14500);L=A.L;console.log(L.map(x=>'    | '+x).join('\n'));
  ok(/네트워크/.test(A.msg)&&/밖으로 보낼 수 있습니다/.test(A.msg),'trust window: network permission and its warning');
  const NEXPECT=['get status=200 size=9 body=hello net','post status=200 body=tag7:한글 body','missing status=404 body=nope','big status=200 size=200000 sum=995134','refused status=0','badurl started=0 status=0',
    'ws state=1 msgs=welcome','ws n=3 msgs=welcome|echo:one|echo:둘','ws closed by server state=2','ws refused state=-1'];
  for(const e of NEXPECT)ok(L.includes(e),'net: '+e);
  // 내보낸 HTML: 에디터에서 허락한 네트워크를 그대로
  {const h2=await pg.evaluate(()=>gameHtml(readProject(files),'main.jb'));fs.writeFileSync(ROOT+'/tests/out/net.html',h2);
   const g2=await ctx.newPage();const gl2=[];g2.on('console',m=>gl2.push(m.text()));
   await g2.goto('file://'+ROOT+'/tests/out/net.html');await g2.waitForTimeout(15500);
   const miss=NEXPECT.filter(e=>!gl2.includes(e));ok(!miss.length,'net: exported HTML gives the same lines (network grant carried)'+(miss.length?' — missing '+miss.join(' | '):''));await g2.close();}
  // 허락하지 않으면: 시작하지 못함 (0) · 접속하지 않음
  await pg.evaluate(async()=>{const h=await jbxHash(files['lib/Net.jbx']);jbxTrustSet(h,{id:'Net',version:'0.1.0',files:0,net:0});});
  L=await run('Use jawbreaker call jaw;\nUse Net call net;\nrun{\n    net.get("http://127.0.0.1:8770/hello");\n    jaw.wait(600);\n    print("nogrant started=%net.started% status=%net.status%");\n    net.wsopen("ws://127.0.0.1:8771/");\n    jaw.wait(600);\n    print("nogrant ws=%net.ws%");\n}\n',1800);
  ok(L.includes('nogrant started=0 status=0')&&L.includes('nogrant ws=-1')&&L.some(x=>/네트워크를 허락하지 않아/.test(x)),'net: without the grant nothing connects');
 }finally{srv.kill();await pg.evaluate(()=>{delete files['lib/Net.jbx'];});}
}
// ---- 서버 (server · EXE 에서만) · compound 값 — tests/libs/Server · 웹에서는 listen 이 늘 0 · compound 줄은 EXE (CI) 와 같아야 함 ----
{await pg.evaluate(([a,b])=>{files['lib/Net.jbx']=bytesToDataUrl('Net.jbx',new Uint8Array(a));files['lib/Server.jbx']=bytesToDataUrl('Server.jbx',new Uint8Array(b));},[[...fs.readFileSync(ROOT+'/tests/fixtures/dev-Net.jbx')],[...fs.readFileSync(ROOT+'/tests/fixtures/dev-Server.jbx')]]);
 await pg.evaluate(async()=>{jbxTrustSet(await jbxHash(files['lib/Net.jbx']),{id:'Net',version:'0.1.0',files:0,net:0});jbxTrustSet(await jbxHash(files['lib/Server.jbx']),{id:'Server',version:'0.1.0',files:0,net:0});});
 try{
  L=await run(fs.readFileSync(ROOT+'/tests/fixtures/server-main.jb','utf8'),1500);console.log(L.map(x=>'    | '+x).join('\n'));
  for(const e of ['info0=[0, 0, [], 1, 0, "한글"]','one=[5] empty=[]','server off'])ok(L.includes(e),'server/compound: '+e);
  ok(L.some(x=>/서버 \(접속 받기\) 는 EXE 에서만 됩니다/.test(x)),'server: web says the server only works in EXE');
  ok(L.some(x=>x.includes("라이브러리 'Server' 의 값 'bad' 에 { } (객체)가 있습니다")),'compound: { } value → error (same text as EXE)');
 }finally{await pg.evaluate(()=>{delete files['lib/Net.jbx'];delete files['lib/Server.jbx'];});}
}
// ---- jaw.now… (지금 시각) — 이 컴퓨터의 시간대 · 문자열 안 %jaw.nowDay% 도 ----
{
  const nd=new Date();
  L=await run('Use jawbreaker call jaw;\nrun{\n    var int call d = jaw.nowDay;\n    print("ymd=%jaw.nowYear%-%jaw.nowMonth%-%jaw.nowDate% day=%d%");\n    print("hms=" + jaw.nowHour + ":" + jaw.nowMinute + ":" + jaw.nowSecond + " ms=" + jaw.nowMilli);\n    var float call t = jaw.nowTime;\n    print("t=" + (t > 1700000000));\n}\n',400);
  console.log(L.map(x=>'    | '+x).join('\n'));
  ok(L.includes(`ymd=${nd.getFullYear()}-${nd.getMonth()+1}-${nd.getDate()} day=${nd.getDay()}`),'jaw.now: year · month · date · day');
  ok(L.some(x=>/^hms=\d{1,2}:\d{1,2}:\d{1,2} ms=\d{1,3}$/.test(x)),'jaw.now: hour · minute · second · milli');
  ok(L.includes('t=1'),'jaw.now: nowTime (Unix seconds)');
  L=await run('Use jawbreaker call jaw;\nrun{ print(jaw.nowWeek); }\n',300);
  ok(L.some(x=>x.includes("jawbreaker 에 값 'nowWeek' 이(가) 없습니다")),'jaw.now: unknown value → error (same text as EXE)');
}
// ---- data 형식 (넣기 · 꺼내기 · 안 맞으면 건너뜀) — EXE (CI) 와 같은 줄 ----
const DATA_EXPECT=['d=406fe00000000000','n=255','s=6869','t=hi','k=7','k2=0','bad=keep','fd=3fe0000000000000 b=1 f2=0.5','md=5b5b312c325d2c5b332c345d5d','m2=[1, 2 | 3, 4]','m3=[0 | 0 | 0]','ls=[1,"x",3] l2=[1, "x", 3]','c2=[1, "a", [2, 3]]','l3=[9]','e=[]','big=3031323334353637383930313233343536373839303132333435363738393031… (70 B)','d2=406fe00000000000 d=7a','three=0','lb=[1, 0, 2]'];
L=await run(fs.readFileSync(ROOT+'/tests/fixtures/data-main.jb','utf8'),800);console.log(L.map(x=>'    | '+x).join('\n'));
for(const e of DATA_EXPECT)ok(L.includes(e),'data: '+e);
for(const [body,want] of [['var data call d = 1;\n    var int call x = d + 1;',"data 에는 '+' 를 쓸 수 없습니다"],
  ['var data call d = 1;\n    var list call l = [d];','data 는 리스트 · compound 에 넣을 수 없습니다'],
]){
  L=await run('Use jawbreaker call jaw;\nrun{\n    '+body+'\n}\n',300);
  ok(L.some(x=>x.includes(want)),'data error: '+want);
}
// ---- data.이름.getPart · setPart · jaw.copyFileData · overWriteFile — EXE (CI) 와 같은 줄 ----
// 실행 규칙 (그늘진 변수 · 반복 안 var · goTo · 재귀 · 문자열 이어 붙이기 · int 넘침) — 최적화 (블록 환경 · 변수 자리 캐시) 뒤에도 EXE 와 같은 줄
await pg.evaluate(t=>{files['lib/u.jbl']=t;},fs.readFileSync(ROOT+'/tests/fixtures/sem-u.jbl','utf8'));
L=await run(fs.readFileSync(ROOT+'/tests/fixtures/sem-main.jb','utf8'),300);
{const SEM=["inner x=2", "inner x2=12", "outer x=1", "k=1", "k=11", "k=21", "x after loop=5 i=4", "n=3", "fact=3628800 sh=107 sh1=3", "rep=ababab", "l=[1, 4, 9, 16] avg=7.5", "g=7", "s=ab32.55", "wrap=-2147483648", "div=3", "fdiv=3.5", "b=1", "neg=-7", "f3=1", "c=[1, \"xy\", [2, 3]]", "m=[1, 2 | 10, 4]", "cmp 1 1 1 2 -2", "t=xxxx", "acc=10"];const got=L.filter(x=>!/^[▶■]/.test(x)&&!/^✔ .* — 문법 문제 없음$/.test(x));
 ok(JSON.stringify(got)===JSON.stringify(SEM),'semantics: same lines as the EXE (shadowing · goTo · recursion · append): '+got.filter((x,i)=>x!==SEM[i]).slice(0,3).join(' | '));}
await pg.evaluate(()=>{delete files['lib/u.jbl'];});
// 하이퍼링크 [[주소|색]]: 로그는 그 색 · 밑줄 링크 · 글자 오브젝트는 누르면 브라우저로 (window.open 을 가로채 확인)
await pg.evaluate(()=>{window.__opened=[];window.open=u=>{window.__opened.push(u);return null;};});
L=await run(fs.readFileSync(ROOT+'/tests/fixtures/link-main.jb','utf8'),300);console.log(L.map(x=>'    | '+x).join('\n'));
ok(L.includes('방문: www.yaju.com 끝')&&L.includes('https://example.com/a?b=%20c')&&L.includes('xjaw.dev')&&L.includes('[[1, 2], [3]]'),'link: log lines (same text as the EXE without the escape codes)');
const LA=await pg.evaluate(()=>[...document.querySelectorAll('#log a.jlink')].map(a=>a.getAttribute('href')+' '+a.style.color));
ok(LA.join('|')==='https://www.yaju.com rgb(255, 209, 102)|https://example.com/a?b=%20c rgb(255, 0, 0)|https://jaw.dev rgb(0, 255, 0)','link: log anchors · default yellow · given color: '+LA.join('|'));
{const bx=await pg.locator('#disarea').boundingBox(),u=Math.min(bx.width,bx.height)/720,at=(x,y)=>[bx.x+bx.width/2+x*u,bx.y+bx.height/2-y*u];
 for(const [x,y] of [[40,0],[-200,0],[0,-150]]){const [X,Y]=at(x,y);await pg.mouse.click(X,Y);await pg.waitForTimeout(80);}
 const op=await pg.evaluate(()=>window.__opened);
 ok(op.join('|')==='https://www.yaju.com|https://jaw.dev','link: clicking a text object link opens it (not the plain text): '+op.join('|'));}
await pg.locator('#display canvas').screenshot({path:ROOT+'/tests/out/link-web.png'});
await pg.waitForTimeout(1300);
L=await run(fs.readFileSync(ROOT+'/tests/fixtures/datafile-main.jb','utf8'),1500);console.log(L.map(x=>'    | '+x).join('\n'));
for(const e of ['part=Hello','set=Hello, JB','ins=>Hello, JB!','empty=[]','num=3e406fe000000000006c6c6f2c204a4221','k=255',"cow=Xbc abZ",'file=line2'])ok(L.includes(e),'datafile: '+e);
ok(await pg.evaluate(()=>files['doc/out.txt'])==='line2','datafile: overWriteFile wrote the project file');
for(const [body,want] of [['jaw.overWriteFile("x", "main.jb");','overWriteFile 로 쓸 수 없는 경로입니다'],
  ['var int call v;\n    jaw.copyFileData("doc/a.txt") as ("v");','copyFileData 는 data 변수에만 넣을 수 있습니다'],
  ['var data call v;\n    jaw.copyFileData("doc/a.txt");','copyFileData 는 받을 data 변수를 as ("이름") 으로 정합니다'],
  ['var int call v = 1;\n    data.v.setPart(0, 1, "a");','getPart · setPart 는 data 변수에만 쓸 수 있습니다'],
  ['var data call v;\n    data.v.getPart(0, 1);','getPart 는 값을 돌려주는 식이라 단독으로 쓸 수 없습니다']]){
  L=await run('Use jawbreaker call jaw;\nrun{\n    '+body+'\n}\n',300);
  ok(L.some(x=>x.includes(want)),'datafile error: '+want);
}
await pg.evaluate(()=>{delete files['doc/out.txt'];});
await pg.evaluate(()=>{delete files['lib/Probe.jbx'];});
// 문자열 · JSON 함수 (joinStr · toJson · fromJson · urlEncode · urlDecode · base64 · fromBase64 · sha256Str · randomToken) — EXE (CI) 와 같은 줄
L=await run(fs.readFileSync(ROOT+'/tests/fixtures/strjson-main.jb','utf8'),300);
{const SJ=['join=a|1|2.5','json=[1,"x",[2,3]]','from=[["name", "lee"], ["lv", 3], ["ok", 1], ["tags", ["a", "b"]]] name=lee lv=3','one=[5]','url=a%20b%26c%3D%ED%95%9C back=a b&c=한 bad=%zz%','b64=aGkg7ZWc6riA back=hi 한글 bad=[]','sha=ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad','empty=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855','tok=16 0'];
 const got=L.filter(x=>SJ.some(e=>x.split('=')[0]===e.split('=')[0]));
 ok(JSON.stringify(got)===JSON.stringify(SJ),'string · json functions: same lines as the EXE: '+got.filter((x,i)=>x!==SJ[i]).join(' | '));}
for(const [body,want] of [['var compound call c = fromJson("{bad");','fromJson: JSON 이 아닙니다'],['var string call t = randomToken(0);','randomToken 의 글자 수는 1 ~ 1024 입니다'],['var string call t = joinStr("a", ",");',"'joinStr' 의 1번째 값은 리스트나 compound 여야 합니다"]]){
  L=await run('Use jawbreaker call jaw;\nrun{\n    '+body+'\n}\n',300);
  ok(L.some(x=>x.includes(want)),'string · json error: '+want);
}
// 저장 (Store) — EXE (CI) 와 같은 줄 · 브라우저 저장 공간에 남음 (다음 실행에서 clear 없이 읽힘)
L=await run(fs.readFileSync(ROOT+'/tests/fixtures/store-main.jb','utf8'),300);
{const ST=['lee=[["lv", 3], ["name", "Lee"]] lv=3 kim=8 none=[]','keys=["lee", "kim"] count=2 has=10','after remove=["kim"]','log=["start", [1, 2]] length=2'];
 ok(ST.every(e=>L.includes(e)),'store: same lines as the EXE: '+ST.filter(e=>!L.includes(e)).join(' | '));
 const keys=await pg.evaluate(()=>Object.keys(localStorage).filter(k=>k.startsWith('jawbreaker.store.')).sort());
 ok(keys.some(k=>k.endsWith('.users'))&&keys.some(k=>k.endsWith('.log')),'store: kept in browser storage: '+keys.join(' '));
 L=await run('Use jawbreaker call jaw;\nUse Store call db;\nrun{\n    var int call k = 0;\n    db.get("users", "kim") as ("k");\n    print("again kim=" + k + " n=" + db.length("log"));\n}\n',300);
 ok(L.includes('again kim=8 n=2'),'store: the next run reads it back: '+L.join(' | '));}
// 일부만 · 한 칸만 · 큰 모음 — EXE (CI) 와 같은 줄
L=await run(fs.readFileSync(ROOT+'/tests/fixtures/store2-main.jb','utf8'),1500);
{const ST=['ir=[20, 30]','neg=[30, 40]','kr=["k6", "k7", "k9"]','at=40','at9=0','u1=[["title", "hi"], ["views", 2], ["likes", 5]]','u2=[["views", 7]]','big=1499'];
 ok(ST.every(e=>L.includes(e)),'store ranges · update: same lines as the EXE: '+ST.filter(e=>!L.includes(e)).join(' | '));
 L=await run(fs.readFileSync(ROOT+'/tests/fixtures/store2-again.jb','utf8'),300);
 ok(L.includes('again big=1499 has8=0 k7=seven last=xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx1499 u1=[["title", "hi"], ["views", 2], ["likes", 5]] q=4'),'store ranges · update: the next run reads it back: '+L.join(' | '));}
for(const [body,want] of [['db.set("a b", "k", 1);','저장 모음 이름은 글자'],['var int call v = 0;\n    db.keys("u") as ("v");','keys 는 compound 변수에 넣습니다'],['db.set("u", "k", 1) as ("x");','as 없이 씁니다'],['var compound call c = [];\n    db.itemsRange("u", 0, 3) as ("c");','번호는 1 부터입니다'],['db.set("u", "n", 3);\n    db.update("u", "n", "x", 1);','db.update 는'],['var int call v = 0;\n    db.keysRange("u", 1, 2) as ("v");','keysRange 는 compound 변수에 넣습니다']]){
  L=await run('Use jawbreaker call jaw;\nUse Store call db;\nrun{\n    '+body+'\n}\n',300);
  ok(L.some(x=>x.includes(want)),'store error: '+want);
}
// 사용자 정의 타입 — EXE (CI) 와 같은 줄 · 같은 오류 글
L=await run(fs.readFileSync(ROOT+'/tests/fixtures/types-main.jb','utf8'),400);
{const TY=['ty dflt=Monster{name: "slime", hp: 30, pos: Vec{x: 1.5, y: 2}, tags: ["a", "b"], box: [1, 2]}','ty set=Monster{name: "orc", hp: 80, pos: Vec{x: 10, y: 2}, tags: ["a", "boss"], box: [1, 7]}','ty copy=80 65','ty dist=8.5','ty eq=1 0','ty item=b 10 list=orc','ty json={"name":"orc","hp":80,"pos":{"x":10,"y":2},"tags":["a","boss"],"box":[1,7]}','ty from=Monster{name: "bat", hp: 5, pos: Vec{x: 3, y: 4}, tags: ["a", "b"], box: [1, 2]}','ty data=1','ty pub=dragon 999 Vec{x: 1.5, y: 5}','ty store=1 slime'];
 ok(TY.every(e=>L.includes(e)),'types: same lines as the EXE: '+TY.filter(e=>!L.includes(e)).join(' | '));}
for(const [body,want] of [['run{ var V call a; a.y = 1; }',"타입 V 에는 필드 'y' 이(가) 없습니다"],['run{ var V call a; a.x = "s"; }',"string 값을 int 필드 'x' 에 넣을 수 없습니다"],['run{ var compound call c = [V()]; jaw.log(c[1].x); }','리스트 · compound 항목의 타입은 실행해야 알 수 있습니다'],['Type W{ var W call w; }',"타입 'W' 이(가) 자기 자신을 필드로 가집니다"],['func V(){ }',"함수 'V' 은(는) 타입 이름과 같습니다"],['run{ var V call a = V(1, "s", 3); }','타입 V 의 필드는 2개입니다 (받은 값: 3개)'],['run{ var list call l = [V()]; }','리스트 항목에는 숫자나 문자열만'],['run{ var V call a = V(fromJson("{\\"x\\":\\"no\\"}")); }','이 값으로 V 을(를) 만들 수 없습니다']]){
  L=await run('Use jawbreaker call jaw;\nType V{ var int call x; var string call s = "q"; }\n'+body+'\n',300);
  ok(L.some(x=>x.includes('main.jb:3')&&x.includes(want)),'types error: '+want+' → '+L.slice(-1)[0]);
}
{const R=await pg.evaluate(()=>{const at=src=>{files['main.jb']=src;openFile('main.jb');ta.value=src;ta.selectionStart=ta.selectionEnd=src.length;const r=acCompute();return r?r.items.map(i=>i.label):[];};
  const H='Use jawbreaker call jaw;\nType Monster{ var int call hp; }\n';const r={top:at(H).includes('Type'),ty:at(H+'run{\n    var ').includes('Monster'),call:at(H+'run{\n    var Monster ').includes('call'),mk:at(H+'var Monster call m;\nrun{\n    ').filter(x=>x==='m'||x==='Monster').length};files['main.jb']='';return r;});
 ok(R.top&&R.ty&&R.call&&R.mk===2,'types: autocomplete (Type snippet · type after var · call · variable and constructor): '+JSON.stringify(R));}
// 함수 값 (func(형식) 형식 · 이름 있는 func 만) — EXE (CI) 와 같은 줄 · 같은 오류 글
await pg.evaluate(t=>{files['lib/fx.jbl']=t;},fs.readFileSync(ROOT+'/tests/fixtures/funcs-lib.jbl','utf8'));
L=await run(fs.readFileSync(ROOT+'/tests/fixtures/funcs-main.jb','utf8'),1500);
{const FN=['fn call=6 twice=81','fn pick=25 eq=1 0','fn show=<func sq(float) float> lib=<func half(float) float>','fn map=[2, 4, 6] half=[2] calls=1','fn click b hits=1','fn click c hits=2','fn click d hits=3','fn waited x','fn done hits=3'];
 ok(FN.every(e=>L.includes(e)),'funcs: same lines as the EXE: '+FN.filter(e=>!L.includes(e)).join(' | '));}
for(const [body,want] of [['run{ var func(float) float call f; }',"함수 형식 변수 'f' 은(는) 선언할 때 함수를 넣습니다"],['run{ var func(int) int call f = dbl; }',"func(float) float 값을 func(int) int 변수 'f' 에 넣을 수 없습니다"],['run{ var func(float) float call dbl = dbl; }',"함수 형식 변수 'dbl' 은(는) 함수 'dbl'"],['run{ var compound call c = [dbl]; }','함수 값은 리스트 · compound 에 넣을 수 없습니다'],['run{ var string call s = toJson(dbl); }',"함수 값은 'toJson' 에 넣을 수 없습니다"],['run{ db.set("a", "k", dbl); }',"함수 값은 'set' 에 넣을 수 없습니다"],['run{ var func(string) call h = noop; var int call n = h("x"); }',"'h' 은(는) 값을 돌려주지 않는 함수 (func(string))"],['Type B{ var func(string) call on = noop; } run{ var B call b; b.on("x"); }',"함수 필드 'b.on' 은(는) 먼저 변수에 받아서 부릅니다"],['Type B{ var func(string) call on; } run{ }',"함수 형식 필드 'on' 에는 기본값 (함수 이름) 이 필요합니다"],['run{ var func(float) float call f = dbl; jaw.log(f(1, 2)); }',"'f' (func(float) float) 은(는) 값 1개가 필요합니다 (받은 값: 2개)"],['run{ var data call d = dbl; }','함수 값은 data 에 넣을 수 없습니다'],['var public func(string) call p; run{ }','함수 형식은 public 변수로 쓸 수 없습니다'],['run{ var func(int x) call g = noop; }','함수 형식에는 매개변수 이름을 쓰지 않습니다'],['run{ var func(float) float call f = dbl; jaw.log(f == noop); }','func(float) float 와 func(string) 는 비교할 수 없습니다'],['func int w2(){ var func(string) call h = hang; h("x"); return(1); } run{ var int call n = w2(); }','값을 돌려주는 함수 안에서는 기다리는 명령']]){
  L=await run('Use jawbreaker call jaw;\nUse Store call db;\nfunc float dbl(float x){ return(x * 2); } func noop(string w){ } func hang(string w){ jaw.wait(10); }\n'+body+'\n',300);
  ok(L.some(x=>x.includes('main.jb:')&&x.includes(want)),'funcs error: '+want+' → '+L.slice(-1)[0]);
}
// 함수 값 2 · 3단계 (메서드 값 · 익명 함수 · zer.handle) — EXE (CI 43-funcs2 · 24-handle) 와 같은 줄 · 같은 오류 글
await pg.evaluate(t=>{files['oop-hero.jb']=t;},fs.readFileSync(ROOT+'/tests/fixtures/oop-hero.jb','utf8'));
L=await run(fs.readFileSync(ROOT+'/tests/fixtures/funcs2-main.jb','utf8'),1500);
{const FN=["fn2 heal hp=107 show=<func oopHero.iceTea(int)> eq=1", "fn2 lambda=6 apply=11 show=<func(float) float>", "fn2 map=[11, 14]", "fn2 say a base=11", "fn2 say b base=12", "fn2 say c base=13", "fn2 done base=13"];
 ok(FN.every(e=>L.includes(e)),'funcs2: same lines as the EXE: '+FN.filter(e=>!L.includes(e)).join(' | '));}
for(const [body,want] of [["run{ var int call k = 1; var func() call f = func() { k = 2; }; }", "바깥 변수 'k' 는 이 익명 함수에 값으로 복사되어 읽기만 합니다"], ["func int outer(int n){ var func() call f = func() ref(q) { }; return(1); } run{ }", "ref(q): 바깥 (run · 함수) 에 그런 변수가 없습니다"], ["run{ var func(int) int call f = func(float x) float { return(x); }; }", "func(float) float 값을 func(int) int 변수 'f' 에 넣을 수 없습니다"], ["run{ var func() call f = func(){ return(1); }; }", "이 익명 함수는 값을 돌려주지 않습니다"], ["run{ var func() int call f = func() int { return(\"s\"); }; }", "string 값을 돌려줄 수 없습니다 (익명 함수 은(는) int 를 돌려줌)"], ["Type B{ var func(string) call on = func(string w){ }; } run{ }", "타입 필드의 기본값에는 숫자 · 글자 · bit · [ ] · 계산 · 다른 타입 만들기 · 함수 이름 (함수 형식 필드) 만"], ["run{ var compound call c = [func(int x){ }]; }", "함수 값은 리스트 · compound 에 넣을 수 없습니다"], ["run{ var func(int) call f = func(Q x){ }; }", "타입 'Q' 이(가) 없습니다 (Type Q{ … } 로 만듭니다)"], ["run{ var func(int, int) call f = func(int x, int x){ }; }", "매개변수 'x' 이(가) 중복되었습니다"], ["run{ var func() call f = nobody.zzz; }", "'nobody' 은(는) 라이브러리 별칭이 아닙니다 (파일 위쪽에 'Use 라이브러리id call nobody' 이 필요합니다"], ["run{ var func(string) call f = oopHero.iceTea; }", "func(int) 값을 func(string) 변수 'f' 에 넣을 수 없습니다"], ["run{ var func() call f = func(){ var int call a = 1; var func() call g = func() { a = 3; }; }; }", "바깥 변수 'a' 는 이 익명 함수에 값으로 복사되어 읽기만 합니다"]]){
  L=await run("Use jawbreaker call jaw;\nUse Store call db;\nfunc float dbl(float x){ return(x * 2); } func noop(string w){ }\n"+body+'\n',300);
  ok(L.some(x=>x.includes('main.jb:')&&x.includes(want)),'funcs2 error: '+want+' → '+L.slice(-1)[0]);
}
for(const [body,want] of [["run{ zer.connect(\"c\", \"ws://127.0.0.1:1\"); zer.handle(\"c\", \"a\", bad); }", "zer.handle 의 3번째 값은 func(compound) 또는 func(compound) string 함수입니다 (받은 값: func(int) int)"], ["run{ zer.connect(\"c\", \"ws://127.0.0.1:1\"); zer.handle(\"c\", \"a\", \"ok\"); }", "zer.handle 의 3번째 값은 func(compound) 또는 func(compound) string 함수입니다 (받은 값: string)"], ["run{ zer.connect(\"c\", \"ws://127.0.0.1:1\"); zer.handle(\"c\", \"a\", func(compound m) int { return(1); }); }", "(받은 값: func(compound) int)"], ["run{ zer.connect(\"c\", \"ws://127.0.0.1:1\"); var list call k = []; zer.handle(\"c\", k, ok); }", "zer.handle 의 키가 비었습니다"]]){
  L=await run("Use jawbreaker call jaw;\nUse Zerver call zer;\nfunc int bad(int x){ return(x); }\nfunc ok(compound m){ }\n"+body+'\n',300);
  ok(L.some(x=>x.includes('main.jb:')&&x.includes(want)),'handle error: '+want+' → '+L.slice(-1)[0]);
}
await pg.evaluate(()=>{delete files['oop-hero.jb'];});
await pg.evaluate(()=>{delete files['lib/fx.jbl'];});
// 오류 처리 (jaw.deBug · id.bug… · jaw.termDebug · throw) — EXE (CI) 와 같은 줄
await pg.evaluate(f=>{for(const [k,v] of Object.entries(f))files[k]=v;},Object.fromEntries(['debug-bad.jb','debug-idx.jb','debug-loop.jb'].map(n=>[n,fs.readFileSync(ROOT+'/tests/fixtures/'+n,'utf8')])));
L=await run(fs.readFileSync(ROOT+'/tests/fixtures/debug-main.jb','utf8'),1200);
{const DB=['bad on=1 line=4 file=debug-bad.jb msg=일부러 낸 오류 running=0','idx on=1 line=5','loop running=1 on=0','after term running=0 on=0 msg=[]','main still alive'];
 ok(DB.every(e=>L.includes(e)),'deBug: same lines as the EXE: '+DB.filter(e=>!L.includes(e)).join(' | ')+' :: '+L.slice(0,12).join(' | '));
 ok(L.some(x=>x.includes("⚠ 디버그 'bad' — debug-bad.jb:4  일부러 낸 오류")),'deBug: the caught error is logged');}
for(const [body,want] of [['jaw.deBug("debug-bad.jb");','save as ("id") 로 이름을 정합니다'],['print("" + nope.bugLine);',"nope"],['throw("멈춤");','멈춤']]){
  L=await run('Use jawbreaker call jaw;\nrun{\n    '+body+'\n}\n',300);
  ok(L.some(x=>x.includes(want)),'deBug error: '+want);
}
await pg.evaluate(()=>{for(const n of ['debug-bad.jb','debug-idx.jb','debug-loop.jb'])delete files[n];});
// 해상도 (dis.setResol): 기본 = 화면 크기 · setResol(360) = 짧은 쪽 360 · 0 = 원래대로 — EXE (CI) 와 같은 줄
{L=await run(fs.readFileSync(ROOT+'/tests/fixtures/resol-main.jb','utf8'),900);
 ok(L.includes('resol short=360')&&L.includes('resol back=1'),'dis.setResol: '+L.filter(x=>x.startsWith('resol')).join(' | '));
 L=await run('Use jawbreaker call jaw;\nUse DisPlayer call dis;\nrun{\n    dis.setResol(5);\n}\n',300);ok(L.some(x=>x.includes('setResol 의 값은 0')),'dis.setResol range error');
 await run('Use jawbreaker call jaw;\nrun{\n    print("resol done");\n}\n',300);}
// 새 파일의 유형 (#extype): 확장자 없이 쓰면 고른 유형 · 유형을 바꾸면 쓴 확장자도 바뀜
{await pg.evaluate(()=>{openExplorer('newfile');});await pg.waitForTimeout(200);
 const n=await pg.evaluate(()=>document.querySelectorAll('#extype option').length);
 await pg.fill('#exin','nf_calc');await pg.selectOption('#extype','.cpp');await pg.click('#exok');await pg.waitForTimeout(150);
 await pg.evaluate(()=>{openExplorer('newfile');});await pg.fill('#exin','nf_tool.js');await pg.selectOption('#extype','.py');const v=await pg.inputValue('#exin');await pg.click('#exok');await pg.waitForTimeout(150);
 const have=await pg.evaluate(()=>['nf_calc.cpp','nf_tool.py'].every(f=>f in files));
 ok(n===13&&v==='nf_tool.py'&&have,'new file type: '+n+' types · '+v+' · created='+have);
 await pg.evaluate(()=>{delete files['nf_calc.cpp'];delete files['nf_tool.py'];cancelForm();closeExplorer();});}
// 객체지향 (.jb 의 func · 메서드 id.함수() · <태그>.함수() · jaw.extends · dis.cloneObj) — EXE (CI) 와 같은 줄
{const OO=['oop-hero.jb','oop-enemy.jb','oop-slime.jb','oop-boss.jb'];
 await pg.evaluate(f=>{for(const [k,v] of Object.entries(f))files[k]=v;},Object.fromEntries(OO.map(n=>[n,fs.readFileSync(ROOT+'/tests/fixtures/'+n,'utf8')])));
 const src=fs.readFileSync(ROOT+'/tests/fixtures/oop-main.jb','utf8');
 L=await run(src,1500);
 const W=['oop twice=8','oop hero hp=103 get=103 x=1','oop slime hp=15 boss hp=490','oop boss cry=... slime cry=puyo','oop clone hp=20 x=100 ticks=1','oop after tag: slime=14 slime2=19 boss=488'];
 ok(W.every(e=>L.includes(e)),'OOP: methods · <tag> · extends · cloneObj (same lines as the EXE): '+W.filter(e=>!L.includes(e)).join(' | '));
 for(const [from,to,want] of [['oopHero.iceTea(3);','oopHero.nope(3);',"함수 'nope' 이(가) 있는 오브젝트"],['oopHero.iceTea(3);','oopHero.iceTea("a");',"'iceTea' 의 1번째 값은 int"],
   ['print("oop twice=" + twice(4));','var int call z = oopHero.iceTea(1);','값을 돌려주지 않아서'],['<oopEnemy>.hit(5);','<oopEnemy>.zzz(5);',"태그 '<oopEnemy>' 로 부를 메서드 'zzz'"],
   ['dis.cloneObj("oopSlime", "oopSlime2");','dis.cloneObj("oopSlime", "oopBoss");',"'oopBoss' 오브젝트가 이미 있습니다"]]){
   L=await run(src.replace(from,to),400);ok(L.some(x=>x.includes(want)),'OOP error: '+want);
 }
 await pg.evaluate(()=>{files['oop-boss.jb']=files['oop-boss.jb'].replace('func hit(int d)','func hit(float d)');});
 L=await run(src,400);ok(L.some(x=>x.includes("메서드 'hit' 의 형식이 파일마다 다릅니다")),'OOP error: method signatures must match');
 await pg.evaluate(()=>{files['oop-boss.jb']=files['oop-boss.jb'].replace('func hit(float d)','func hit(int d)').replace('    jaw.extends("oop-enemy.jb");\n    dis.BelongObj("oopBoss");','    dis.BelongObj("oopBoss");\n    jaw.extends("oop-enemy.jb");');});
 L=await run(src,400);ok(L.some(x=>x.includes('jaw.extends("부모.jb"); 는 run{ } 맨 위')),'OOP error: jaw.extends must be the first line of run');
 await pg.evaluate(()=>{files['oop-enemy.jb']=files['oop-enemy.jb'].replace('run{\n    loop','run{\n    jaw.extends("oop-slime.jb");\n    loop');files['oop-boss.jb']=files['oop-boss.jb'].replace('    dis.BelongObj("oopBoss");\n    jaw.extends("oop-enemy.jb");','    jaw.extends("oop-enemy.jb");\n    dis.BelongObj("oopBoss");');});
 L=await run(src,400);ok(L.some(x=>x.includes('jaw.extends 가 돌고 돕니다')),'OOP error: extends cycle');
 await pg.evaluate(n=>{for(const k of n)delete files[k];},OO);
 L=await run('Use jawbreaker call jaw;\nUse DisPlayer call dis;\nrun{\n    dis.setDisplay();\n    dis.setupObject();\n    dis.setObject([0, 0], "a", [9, 9], "#ffffff");\n    dis.cloneObj("a");\n    dis.cloneObj("a.1");\n    dis.cloneObj("a", "m%count%.x");\n    dis.setObjAlpha("a.1", 0.5);\n    dis.setObjAlpha("a.2", 0.5);\n    dis.setObjAlpha("m1.x", 0.5);\n    print("cloneno ok");\n}\n',400);
 ok(L.includes('cloneno ok'),'cloneObj without a new id · "%count%": '+L.slice(-3).join(' | '));
 await run('Use jawbreaker call jaw;\nrun{\n    print("oop done");\n}\n',300);}   // 화면 (dis) 을 닫음
// 디버거 (웹 판): 줄 번호를 눌러 중단점 → 🐞 디버그 로 실행 → 그 줄에서 멈춤 · 변수 보기 · 다음 줄 (F10) · 들어가기 (F11) · 계속 (F8)
{const src='Use jawbreaker call jaw;\nrun{\n    var int call a = 1;\n    a = a + 10;\n    print("a=" + a);\n    jaw.wait(10);\n    print("end");\n}\n';
 await pg.evaluate(t=>{files['main.jb']=t;openFile('main.jb');BPS.clear();document.querySelector('#log').replaceChildren();},src);
 await pg.click('#gnums div:nth-child(4)');   // 4번째 줄에 중단점 (줄 번호를 누름)
 const bp=await pg.evaluate(()=>[...(BPS.get('main.jb')||[])].join(',')+' '+document.querySelector('#gnums div:nth-child(4)').classList.contains('bp'));
 ok(bp==='4 true','debugger: clicking a line number sets a breakpoint: '+bp);
 pg.evaluate(()=>{runDebug=true;return doRun();}).catch(()=>{});await pg.waitForTimeout(300);
 if(await pg.evaluate(()=>!document.getElementById('modal').hidden))await pg.click('#m-btns button:nth-child(2)');
 await pg.waitForFunction(()=>!document.getElementById('dbgbar').hidden,null,{timeout:5000}).catch(()=>{});
 const at1=await pg.evaluate(()=>document.getElementById('dbgat').textContent),v1=await pg.evaluate(()=>document.getElementById('dbgvars').textContent);
 ok(at1.endsWith('main.jb:4')&&v1.includes('a')&&v1.includes('int')&&v1.includes('1'),'debugger: stops at the breakpoint and shows variables: '+at1+' | '+v1);
 const out1=await pg.evaluate(()=>logs?0:0).catch(()=>0);
 await pg.keyboard.press('F10');await pg.waitForTimeout(300);
 const at2=await pg.evaluate(()=>document.getElementById('dbgat').textContent),v2=await pg.evaluate(()=>document.getElementById('dbgvars').textContent);
 ok(at2.endsWith('main.jb:5')&&v2.includes('11'),'debugger: F10 steps to the next line (a = 11): '+at2+' | '+v2);
 await pg.keyboard.press('F8');await pg.waitForTimeout(600);
 const L2=await logs(),hidden=await pg.evaluate(()=>document.getElementById('dbgbar').hidden);
 ok(L2.includes('a=11')&&L2.includes('end')&&hidden,'debugger: F8 continues to the end: '+L2.join(' | '));
 // 함수 안으로 들어가기 · 나가기
 await pg.evaluate(()=>{files['lib/dg.jbl']='Lib id dg;\nUse jawbreaker call jaw;\nfunc twice(int x){\n    print("in " + x);\n    print("in2");\n}\n';});
 const src2='Use jawbreaker call jaw;\nUse dg call g;\nrun{\n    g.twice(3);\n    print("after");\n}\n';
 await pg.evaluate(t=>{files['main.jb']=t;openFile('main.jb');BPS.clear();bpToggle('main.jb',4);document.querySelector('#log').replaceChildren();},src2);
 pg.evaluate(()=>{runDebug=true;return doRun();}).catch(()=>{});await pg.waitForTimeout(300);
 if(await pg.evaluate(()=>!document.getElementById('modal').hidden))await pg.click('#m-btns button:nth-child(2)');
 await pg.waitForFunction(()=>!document.getElementById('dbgbar').hidden,null,{timeout:5000}).catch(()=>{});
 await pg.keyboard.press('F11');await pg.waitForTimeout(300);
 const at3=await pg.evaluate(()=>document.getElementById('dbgat').textContent);
 ok(at3.endsWith('lib/dg.jbl:4'),'debugger: F11 steps into the function: '+at3);
 await pg.keyboard.press('Shift+F11');await pg.waitForTimeout(300);
 const at4=await pg.evaluate(()=>document.getElementById('dbgat').textContent);
 ok(at4.endsWith('main.jb:5'),'debugger: Shift+F11 steps out to the caller: '+at4);
 await pg.keyboard.press('F8');await pg.waitForTimeout(500);
 await pg.evaluate(()=>{BPS.clear();runDebug=false;delete files['lib/dg.jbl'];});}
// 다른 언어 파일 (js · Node · C · C++ · C# · Python · 배치): 이름 규칙 · 빈 틀 · 그 언어로 칠함 · 아이콘 · 게임 HTML 에는 서버 쪽 (.js · .py · .bat) 을 넣지 않음
{const R=await pg.evaluate(()=>{
  const out={};
  out.names=['server.js','tools/a.mjs','lib/x.c','lib/y.cpp','lib/z.h','lib/W.cs','server.py','server.bat','notes.md'].map(n=>n+'='+(pathError(n,false)||'ok'));
  out.tpl=fsCreate('srvx/t.js',false).ok?JSON.stringify(files['srvx/t.js']):'fail';
  files['srvx/t.js']="const x = 'a'; // c\nfunction f() { return `t` + 0x1f; }\n";
  files['srvx/m.c']='#include <stdio.h>\n/* a\nb */ int y = 3;\n';
  files['srvx/s.py']="def f(x):  # hi\n    return '''d'''\n";
  files['srvx/r.bat']='@echo off\nrem note\nset A=%~dp0\n';
  const hl=p=>{openFile(p);render();return [...document.querySelectorAll('#hl span')].map(e=>e.className+':'+e.textContent).join(' ');};
  out.js=hl('srvx/t.js');out.c=hl('srvx/m.c');out.py=hl('srvx/s.py');out.bat=hl('srvx/r.bat');
  exs.openDirs.add('srvx');renderExplorer();
  out.ic=[...document.querySelectorAll('.tr .ic.code')].map(e=>e.textContent).join(',');
  const g=gameHtml(readProject(files),'main.jb');out.inGame=['srvx/t.js','srvx/s.py','srvx/r.bat','srvx/m.c'].map(k=>k+'='+g.includes(JSON.stringify(k))).join(' ');
  const lc=(p,t)=>{const r=langCheck(p,t);return r?r.line+':'+r.msg:'ok';};
  out.lint=[lc('a.js','const a = 1;\nfunction f( {\n'),lc('a.js','const a = 1;\nreturn a;\n'),lc('a.json','{"a": 1,\n"b": }'),lc('a.py','def f(x):\n    return (x\n'),lc('a.py',"s = '''\n(\n'''\n"),lc('a.c','int f(void) {\n  return 1;\n'),lc('a.cs','var s = "x;\n'),lc('a.cpp','/* (\n*/ int g() { return 0; }\n')];
  files['srvx/q.js']='let x = (1;\n';openFile('srvx/q.js');lintNow();
  out.lintLog=(([...logQ.map(x=>x.text),$('#log').textContent].join('\n')).match(/✖ srvx\/q\.js:\d+[^\n✖]*/)||[''])[0];out.lintErr=errLine;
  openFile('main.jb');for(const k of Object.keys(files))if(k.startsWith('srvx/'))delete files[k];dirs.delete('srvx');renderExplorer();
  for(const k of ['jb','node','python']){const p=newServerFiles('S '+k,k);out['srv_'+k]=Object.keys(p.files).sort().join(',')+' main='+(/main = (.*)/.exec(p.files['project.jbs'])||[])[1]+' crlf='+p.files['server.bat'].includes('\r\n')+' dirs='+p.dirs.join('/');}
  out.srvJbx=newServerFiles('x','jb').files['lib/ServerKit.jbx'].slice(0,40);
  return out;});
 console.log('    | '+JSON.stringify(R));
 ok(R.names.every(x=>x.endsWith('=ok')),'other languages: file names allowed: '+R.names.filter(x=>!x.endsWith('=ok')).join(' | '));
 ok(R.tpl==='""','other languages: a new .js file is empty (not the .jbs template): '+R.tpl);
 ok(R.js.includes('k:const')&&R.js.includes("s:'a'")&&R.js.includes('c:// c')&&R.js.includes('k:function')&&R.js.includes('s:`t`')&&R.js.includes('n:0x1f'),'other languages: js colors: '+R.js);
 ok(R.c.includes('k:#include')&&R.c.includes('s: <stdio.h>')&&R.c.includes('c:b */')&&R.c.includes('t:int')&&R.c.includes('n:3'),'other languages: C colors (multi-line comment): '+R.c);
 ok(R.py.includes('k:def')&&R.py.includes('c:# hi')&&R.py.includes("s:'''d'''"),'other languages: python colors: '+R.py);
 ok(R.bat.includes('k:@echo')&&R.bat.includes('c:rem note')&&R.bat.includes('n:%~dp0'),'other languages: batch colors: '+R.bat);
 ok(R.ic.split(',').sort().join(',')==='>_,C,JS,PY','other languages: explorer icons: '+R.ic);
 ok(R.lint[0].startsWith('3:')||R.lint[0].startsWith('2:'),'syntax check: js error line: '+R.lint[0]);
 ok(R.lint[1]==='ok'&&R.lint[4]==='ok'&&R.lint[7]==='ok','syntax check: valid js · python triple quote · C comment pass: '+[R.lint[1],R.lint[4],R.lint[7]].join(' | '));
 ok(R.lint[2].startsWith('2:JSON')&&R.lint[3].startsWith('2:')&&R.lint[5].startsWith('1:')&&R.lint[6].startsWith('1:'),'syntax check: json · python · C · C# errors with lines: '+R.lint.join(' | '));
 await new Promise(r=>setTimeout(r,100));
 ok(R.lintErr===1&&R.lintLog.includes('✖ srvx/q.js:1'),'syntax check: opening a broken .js logs ✖ file:line and marks the line: '+R.lintLog+' err='+R.lintErr);
 ok(R.srv_jb==='lib/ServerKit.jbx,lib/zerkit.jbl,project.jbs,server.bat,server.jb,serverSettings.json main=server.jb crlf=true dirs=lib/www','new server (jb): '+R.srv_jb);
 ok(R.srv_node==='jdh_bridge.js,project.jbs,server.bat,server.js,serverSettings.json main=server.js crlf=true dirs=lib'&&R.srv_python==='jdh_bridge.py,project.jbs,server.bat,server.py,serverSettings.json main=server.py crlf=true dirs=lib','new server (node · python): '+R.srv_node+' | '+R.srv_python);
 ok(R.srvJbx.startsWith('data:application/octet-stream;base64,'),'new server: ServerKit.jbx as data: '+R.srvJbx);
 ok(R.inGame==='srvx/t.js=false srvx/s.py=false srvx/r.bat=false srvx/m.c=true','other languages: game HTML leaves out server-side files: '+R.inGame);}
// 고친 것: JS 문법 검사가 그 코드를 실행하지 않음 · .ts 는 괄호 짝만 · 설정 창 맨 아래 패치 노트
{const R=await pg.evaluate(()=>{window.__pwned=0;
  const a=langCheck('x.js','}); window.__pwned = 1; (function(){'),b=langCheck('x.js','window.__pwned = 2;'),c=langCheck('x.ts','let n: number = 1;\nfunction f(a: string): void {}\n'),d=langCheck('x.js','const a = 1;\nconst b = ;\nconst c = 3;\n');
  return {pw:window.__pwned,a:a&&a.line,b,c,d:d&&d.line};});
 ok(R.pw===0&&R.a&&R.b===null,'fix: checking a .js file does not run its code (pwned='+R.pw+')');
 ok(R.c===null,'fix: .ts type annotations are not syntax errors');
 ok(R.d===2,'fix: js error line found without running code: '+R.d);}
{const L=await run('Use jawbreaker call jaw;\nrun{\n    print(jaw.isTmed("a") + " [" + jaw.TmCn("a") + "]");\n    jaw.transmittToOther("a", "hi");\n    print(jaw.isTmed("a") + " " + jaw.TmCn("a") + " " + jaw.isTmed("a") + " " + jaw.TmCn("a"));\n}\n');
 ok(L.includes('0 []')&&L.includes('1 hi 0 hi'),'transmit: jaw.transmittToOther · isTmed · TmCn (0.10.2): '+L.join('|'));}
{const L=await run('Use jawbreaker call jaw;\nrun{\n    var int call hp = 70;\n    var matrix[1, 3] call pos = [1.5, 2, 3];\n    jaw.transmittToOther("hp", hp, int);\n    jaw.transmittToOther("pos", pos, matrix[1, 3]);\n    var int call g = jaw.TmCn("hp", int);\n    print(g + 1);\n    print(jaw.TmCn("pos", matrix[1, 3]));\n    print(jaw.TmCn("pos"));\n    var float call bad = jaw.TmCn("hp", float);\n}\n');
 ok(L.includes('71')&&L.includes('[1.5, 2, 3]')&&L.includes('[1.5,2,3]')&&L.some(x=>x.includes('int 로 왔습니다 (float 로 받으려 함)')),'transmit with types: jaw.transmittToOther("id", 값, 형식) · jaw.TmCn("id", 형식): '+L.join('|'));}
{await pg.evaluate(()=>{openSettings();});await pg.waitForTimeout(300);
 const t=await pg.evaluate(()=>{const p=document.querySelector('pre.patch');return p?p.textContent:'';});
 ok(/^\d+\.\d+\.\d+/.test(t)&&t.includes("\n0.8.9\n")&&t.includes('deBug')&&t.includes('Zerver')&&t.includes('Store'),'patch notes at the bottom of the settings: '+t.slice(0,40));
 await pg.keyboard.press('Escape');await pg.waitForTimeout(200);}
console.log(errs.length?errs.join('\n'):'no page errors');
await b.close();
