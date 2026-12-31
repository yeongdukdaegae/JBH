// 실행: python3 lite/build.py → node lite/tests/…  (Playwright 가 다른 곳에 있으면 PW=…/playwright/index.mjs · 크롬 위치는 CHROME=…)
const {chromium}=await import(process.env.PW||'playwright');
import path from 'path';import {fileURLToPath} from 'url';
const ROOT=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'..','..');
import fs from 'fs';import crypto from 'crypto';
const b=await chromium.launch({...(process.env.CHROME?{executablePath:process.env.CHROME}:{}),args:['--no-sandbox']});
const ok=(c,m)=>console.log((c?'PASS ':'FAIL ')+m);
const ctx=await b.newContext({viewport:{width:1100,height:800},locale:'ko-KR'});
const pg=await ctx.newPage();const errs=[];
pg.on('pageerror',e=>errs.push('PAGEERR '+e.message));pg.on('console',m=>{if(m.type()==='error')errs.push('CONSOLE '+m.text());});
await pg.goto('file://'+ROOT+'/lite/out/JawBreaker-Lite.html');await pg.waitForTimeout(400);
ok(await pg.title()==='JawBreaker Lite','tab title: '+await pg.title());
ok((await pg.textContent('#start h1')).trim()==='JawBreaker Lite','start title');
ok((await pg.textContent('header .brand span')).trim()==='JawBreaker Lite','header title');
fs.mkdirSync(ROOT+'/tests/out',{recursive:true});
// import the zip through the same code path as the file input
const zip=fs.readFileSync(ROOT+'/tests/fixtures/lite-proj.zip');
await pg.evaluate(async a=>{const f=new File([new Uint8Array(a)],'p.zip');await handleImport([f],'project');},[...zip]);
await pg.waitForTimeout(500);
if(await pg.evaluate(()=>!document.getElementById('modal').hidden)){console.log('  dialog:',(await pg.innerText('.mbox')).replace(/\n+/g,' | ').slice(0,200));await pg.click('#m-btns button.primary, #m-btns button:last-child');await pg.waitForTimeout(300);}
console.log('  files:',await pg.evaluate(()=>Object.keys(files).join(', ')));
ok(await pg.evaluate(()=>Object.hasOwn(files,'ext/Particle.jbx')),'ext/Particle.jbx kept on import');
const sha=u=>crypto.createHash('sha256').update(Buffer.from(u)).digest('hex');
const orig=sha(fs.readFileSync(ROOT+'/tests/fixtures/lite-Particle.jbx'));
ok(sha(await pg.evaluate(()=>[...dataUrlToBytes(files['ext/Particle.jbx'])]))===orig,'bytes unchanged in project');
// saved zip keeps it byte for byte
const out=await pg.evaluate(async()=>{const bl=await zipBlob(files,dirs,'LiteTest');return [...new Uint8Array(await bl.arrayBuffer())];});
fs.writeFileSync(ROOT+'/tests/out/lite-out.zip',Buffer.from(out));
// run → sealed message
let r=pg.evaluate(()=>doRun());await pg.waitForTimeout(400);
if(await pg.evaluate(()=>!document.getElementById('modal').hidden)){await pg.click('#m-btns button:nth-child(2)');}
await r;await pg.waitForTimeout(300);
const log=(await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent))).slice(-2).join(' || ');
console.log('  log:',log);ok(/JawBreaker Dev\. 에서만/.test(log),'sealed message on Use');
// open the file in the editor
await pg.evaluate(()=>openFile('ext/Particle.jbx'));await pg.waitForTimeout(400);
// path rules
console.log('  rules:',await pg.evaluate(()=>[pathRuleError('a.jbx',false),pathRuleError('ext/a.jbx',false),pathRuleError('ext/a.jb',false),pathRuleError('lib/a.jbl',false),pathRuleError('img/a.png',false)].join(' | ')));
// english message
await pg.evaluate(()=>setLang('en'));r=pg.evaluate(()=>doRun());await pg.waitForTimeout(400);
if(await pg.evaluate(()=>!document.getElementById('modal').hidden)){await pg.click('#m-btns button:nth-child(2)');}
await r;await pg.waitForTimeout(300);
console.log('  log(en):',(await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent))).slice(-1)[0]);
// a normal project still runs
await pg.evaluate(()=>{setLang('ko');files['main.jb']='Use jawbreaker call jaw;\nrun{\n    print("ok-run");\n}\n';openFile('main.jb');});
r=pg.evaluate(()=>doRun());await pg.waitForTimeout(400);
if(await pg.evaluate(()=>!document.getElementById('modal').hidden)){await pg.click('#m-btns button:nth-child(2)');}
await r;await pg.waitForTimeout(500);
ok((await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent))).some(x=>x.includes('ok-run')),'project without the library runs');
// Lite 에는 온라인 기능이 없음: Use Zerver → 오류 · 새 프로젝트의 「종류」 (서버) 가 안 보임
await pg.evaluate(()=>{files['main.jb']='Use jawbreaker call jaw;\nUse Zerver call zer;\nrun{\n    print("x");\n}\n';openFile('main.jb');document.querySelector('#log').replaceChildren();});
r=pg.evaluate(()=>doRun());await pg.waitForTimeout(400);
if(await pg.evaluate(()=>!document.getElementById('modal').hidden)){await pg.click('#m-btns button:nth-child(2)');}
await r;await pg.waitForTimeout(300);
ok((await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent))).some(x=>x.includes('Zerver')&&x.includes('JawBreaker Dev. 에서만')),'Lite: Zerver (online) is Dev.-only');
await pg.evaluate(()=>{files['main.jb']='Use jawbreaker call jaw;\nUse Locmitt call lm;\nrun{\n    print("x");\n}\n';openFile('main.jb');document.querySelector('#log').replaceChildren();});
r=pg.evaluate(()=>doRun());await pg.waitForTimeout(400);
if(await pg.evaluate(()=>!document.getElementById('modal').hidden)){await pg.click('#m-btns button:nth-child(2)');}
await r;await pg.waitForTimeout(300);
ok((await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent))).some(x=>x.includes('Locmitt')&&x.includes('JawBreaker Dev.')),'Lite: Locmitt is not in Lite');
ok(await pg.evaluate(()=>document.getElementById('st-kind').hidden),'Lite: no server project kind');
// 다각형 텍스쳐 · mag.rotateTexture (EXE 와 같은 plgtex-main.jb · CI 와 같은 픽셀) · Lite 에도 3D 가 있음
{
  const fs=await import('fs');
  const png='data:image/png;base64,'+fs.readFileSync(ROOT+'/tests/fixtures/plgtex-grid.png').toString('base64');
  const runMain=async(name,main,extra)=>{
    await pg.evaluate(([name,main,extra])=>{for(const k of Object.keys(files))if(k!=='project.jbs'&&!k.startsWith('lib/'))delete files[k];files['project.jbs']=`jbs 1\nname = ${name}\nmain = main.jb\n`;files['main.jb']=main;Object.assign(files,extra);openFile('main.jb');document.querySelector('#log').replaceChildren();},[name,main,extra]);
    const r=pg.evaluate(()=>doRun());await pg.waitForTimeout(500);
    if(await pg.evaluate(()=>!document.getElementById('modal').hidden)){await pg.click('#m-btns button:nth-child(2)');}
    await r;await pg.waitForTimeout(600);
    return pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent));
  };
  const PX=(x,y)=>pg.evaluate(([x,y])=>{   // 화면 단위 (가운데 = 0 · 위 = +) 의 픽셀 [r, g, b]
    const e=document.getElementById('disarea'),cv=document.getElementById('discv'),R=e.getBoundingClientRect(),H=R.height,W=R.width,u=Math.min(W,H)/720;
    const cx=R.left+W/2+x*u,cy=R.top+H/2-y*u,C=cv.getBoundingClientRect(),k=cv.width/C.width;
    return [...cv.getContext('2d').getImageData(Math.round((cx-C.left)*k),Math.round((cy-C.top)*k),1,1).data].slice(0,3);
  },[x,y]);
  await pg.setViewportSize({width:1400,height:800});   // 화면 단위 ±600 이 다 보이게 (CI 의 EXE 와 같은 자리)
  let lg=await runMain('PlgTex',fs.readFileSync(ROOT+'/tests/fixtures/plgtex-main.jb','utf8'),{'grid.png':png});
  ok(lg.includes('plgtex ok tint=#ff8080'),'Lite polygon texture: plgtex ok');
  await pg.waitForTimeout(300);
  const a=await PX(-150,145),b=await PX(-470,-140),c=await PX(-545,-230),d=await PX(-565,235);
  const blank=k=>(k[0]>245&&k[1]>245&&k[2]>245)||k[0]+k[1]+k[2]<30;
  ok(!blank(a),'Lite polygon texture: 4-corner warp '+a);ok(!blank(b),'Lite polygon texture: triangle inside '+b);
  ok(c[0]+c[1]+c[2]<=30,'Lite polygon texture: outside triangle clipped '+c);ok(d[0]>=150,'Lite rotateTexture 90: top-left '+d);
  await pg.screenshot({path:(process.env.SHOT_DIR||'/tmp')+'/lite-plgtex.png'});
  // 텍스쳐를 입힌 오브젝트의 기준점 (setObjNudge "bottom" = 아래 변이 위치)
  await runMain('NudTex','Use jawbreaker call jaw;\nUse DisPlayer call dis;\nUse Magellan call mag;\nrun {\n  dis.setDisplay();\n  dis.setDisplayColor("#000000");\n  dis.setupObject();\n  mag.importFile("grid.png") save as ("g");\n  dis.setObject([0, 0], "a", [200, 200], "#ffffff");\n  mag.setObjTexture("a", "g", [0, 0], [4, 4]);\n  dis.setObjNudge("a", "bottom");\n}\n',{'grid.png':png});
  await pg.waitForTimeout(300);{const u=await PX(0,150),w=await PX(0,-50);ok(!blank(u)&&blank(w),'Lite setObjNudge on a texture '+u+' / '+w);}
  await pg.setViewportSize({width:1100,height:800});
  // 3D (obJector · YunMint · jook) · 회전 물리 · 머티리얼 · moveEase · setPanel · 시간대 · 글자 입력 — Lite 에도 있음 · EXE (CI) 와 같은 줄
  const fx=f=>fs.readFileSync(ROOT+'/tests/fixtures/'+f,'utf8');
  const want=(lg,name,lines)=>{for(const l of lines)ok(lg.includes(l),`Lite ${name}: ${l}`+(lg.includes(l)?'':' — 받은 줄: '+lg.slice(-6).join(' | ')));};
  const runWait=async(name,main,extra,ms)=>{lg=await runMain(name,main,extra);for(let t=0;t<ms&&!lg.some(x=>/^■/.test(x));t+=300){await pg.waitForTimeout(300);lg=await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent));}return lg;};
  lg=await runWait('Oje',fx('oje-main.jb'),{'oje-torus.obj':fx('oje-torus.obj'),'oje-torus.mtl':fx('oje-torus.mtl'),'oje-grid.png':png},3000);
  want(lg,'obJector',['oje faces #ffffff #4080e0 #e08040 torus #ffffff #e63333','oje clone #4080e0 x=3 z=-2.5']);
  lg=await runWait('Yun',fx('yun-main.jb'),{},2000);want(lg,'YunMint',['yun ok']);
  lg=await runWait('Rm',fx('rmode-main.jb'),{},2000);want(lg,'setRenderMode',['rmode ok']);
  lg=await runWait('CubeCol',fx('cubecol-main.jb'),{},2000);want(lg,'setObjColor model',['one #ffffff #00ff00','all #ff0000 #ff0000 #ff0000 #ff0000','prop #0000ff #0000ff','ease #ffff00']);
  lg=await runWait('Lang14',fx('lang14-main.jb'),{'lib/zz.jbl':fx('lang14-zz.jbl'),'sub.jb':fx('lang14-sub.jb')},4000);want(lg,'lang14',['div 4.5 4.5 4 4 9 5.5 0.5','neg -4 -4.5 4.5 4','int 9 4 4','cond 1 1 0','list 3 3 [9, 6] 2 2','text 3','got 0으로 나눌 수 없습니다','safe 10 -1','ok 1','bad 4','after wait','nest one two','many 3000','dbg sub','end']);
  lg=await runWait('Light',fx('light-main.jb'),{},2000);want(lg,'setLight glow · setObjLight · setPoint',['light p=1.8,0,0.6','light ok']);
  {const a=await PX(-205,0),b=await PX(0,0),c=await PX(205,0);ok(a[0]>200&&a[1]<120,'Lite setLight glow red '+a);ok(b[1]<120,'Lite unlit panel dark '+b);ok(c[1]>180&&c[0]<80,'Lite setObjLight green '+c);}
  lg=await runWait('Panel',fx('panel-main.jb'),{},3000);want(lg,'setPanel',['panel p=-2,1 size=2x2 tri=2x2 quad z=-1','panel faces front=#ffffff back=#ffd166','panel stand pos=0,1,-1 size=2x2 yaw=90','panel floor pos=0,-1,0.5 size=2x3 pitch=90','rot axis y=90 nowait x0=0 slow=1 end x=90']);
  lg=await runWait('Jook',fx('jook-main.jb'),{},6000);want(lg,'jook',['jook ball y=0.5 vy=0 hit=ground','jook a vx=0 b vx=4','jook gate=1 by=b','jook friction slide vx=0 ice vx=5','jook heavy vx=1 vz=0']);
  lg=await runWait('JookRot',fx('jookrot-main.jb'),{},8000);want(lg,'jook rotation',['jookrot rot before=0','jookrot rot=1 angle0=0','jookrot h vx=2.4 l vx=6.4','jookrot tip fell=1 stay upright=1','jookrot fall flat=1 y=0.5']);
  lg=await runWait('ColMat',fx('colmat-main.jb'),{},6000);want(lg,'colliders mass · rotation',['colmat h vx=30 l vx=80','colmat push vx=5','colmat friction rubber vx=0 plain vx=300','colmat tip fell=1 stay upright=1','colmat old y=-280 angle=0']);
  // wakppuBall (말랑함 · 소프트바디 · 고무막 · 파열 · 소성) — CI 의 Wak · Wak3 · Wak4 · Wak5 와 같은 줄
  lg=await runWait('Wak',fx('wak-main.jb'),{'wak-bad.jb':fx('wak-bad.jb'),'wak-bad2.jb':fx('wak-bad2.jb')},5000);
  want(lg,'wakppuBall',['wak bad 1','wak ok']);ok(lg.some(x=>x.includes("'hard'")&&x.includes('말랑하지 않습니다')),'Lite wakppuBall: poke on a hard object');ok(lg.some(x=>x.includes('분할은 1 ~ 8')),'Lite wakppuBall: split 9');
  lg=await runMain('Dbl','Use jawbreaker call jaw;\nvar double call g = 1.5;\nfunc double half(double x){ return(x / 2); }\nrun{\n    var double call a = 7;\n    a = a / 2;\n    print("dbl " + a + " " + half(g));\n}\n',{});ok(lg.includes('dbl 3.5 0.75'),'Lite double = float (0.10.1) '+lg.slice(-2).join(' | '));
  lg=await runMain('RetVal','Use jawbreaker call jaw;\nfunc int dbl(int n){ returnVal(n * 2); }\nfunc int old(int n){ return(n + 1); }\nrun{\n    var int call i = 0;\n    var int call s = 0;\n    loop [i < 6]{ i = i + 1; if [i % 2 == 0]{ return(); } s = s + i; }\n    print("rv " + dbl(21) + " " + old(1) + " " + s);\n}\n',{});ok(lg.includes('rv 42 2 9'),'returnVal(값) · return(값) · return() (반복 처음)',lg);
  lg=await runWait('LangFix','Use jawbreaker call jaw;\nUse DisPlayer call dis;\nfunc stopAt(int n){ if [n > 2]{ returnVal(); } print("lf under " + n); }\nrun{\n    int a = 3;\n    int b = 5;\n    float g = 64 / 128;\n    int q = 64 / 128;\n    bit nb = not [a > b];\n    if [a > 1 and b > 4]{ print("lf and 1"); }\n    if [a > 9 or not b > 9]{ print("lf or 1"); }\n    stopAt(1);\n    stopAt(5);\n    dis.setDisplay();\n    dis.setupObject();\n    dis.setObject([0, 0], "o", [10, 10], "#ffffff");\n    dis.setObjAlpha("o", 0.5);\n    print("lf g " + g + " q " + q + " nb " + nb);\n    jaw.terminate();\n}\n',{},3000);want(lg,'Language fixes (0.10.2)',['lf and 1','lf or 1','lf under 1','lf g 0.5 q 0 nb 1']);ok(!lg.includes('lf under 5'),'Lite returnVal(); leaves the function');
  lg=await runWait('IncDec',fs.readFileSync(ROOT+'/tests/fixtures/incdec-main.jb','utf8'),{},8000);ok(['inc i 2','inc g 6 f 0.5','inc l 0 3 4','inc m 1 -1','inc x 13','inc n 100000','inc minus 3 5'].every(x=>lg.includes(x)),'i++ · --i');
  lg=await runMain('ShortVar','Use jawbreaker call jaw;\nint top = 7;\nfloat half = 0.5;\nrun{\n    int a = 5;\n    float b;\n    string s = "x";\n    list l = [1, 2, 3];\n    matrix[2, 2] m;\n    double d = 2.25;\n    var int call old = 3;\n    b = a * half;\n    print("sd " + a + " " + b + " " + s + a + " " + top + " " + l[1] + " " + d + " " + old);\n}\n',{});ok(lg.includes('sd 5 2.5 x5 7 1 2.25 3'),'Lite short var decl int a = 5; (0.10.2) '+lg.slice(-2).join(' | '));
  lg=await runMain('Abbr','Use jawbreaker call jaw;\nUse DisPlayer call dis;\nrun{\n    dis.setD();\n    dis.setDC("#202020");\n    dis.setupO();\n    dis.setObject([10, 10], "q", [20, 20], "#ff0000");\n    dis.setOA("q", 128);\n    print("ab ok");\n}\n',{});ok(lg.includes('ab ok'),'Lite 준말 dis.setD · setDC · setupO · setOA (0.10.2) '+lg.slice(-2).join(' | '));
  lg=await runMain('ExF','Use jawbreaker call jaw;\nrun{\n  var int call n;\n  jaw.openExFile("png") as ("n");\n}\n',{});ok(lg.some(x=>x.includes('openExFile 은 data 나 string 변수에 넣습니다')),'Lite openExFile as-variable type '+lg.slice(-1).join(' | '));
  lg=await runMain('ExF2','Use jawbreaker call jaw;\nrun{\n  print("x " + jaw.exFile);\n  jaw.saveExFile("hi", "C:/a.txt");\n}\n',{});ok(lg.some(x=>x.includes('x '))&&lg.some(x=>x.includes('경로로 저장할 수 없습니다')),'Lite saveExFile path refused in browser · exFile '+lg.slice(-2).join(' | '));
  lg=await runMain('Fan',fx('fan-main.jb'),{});ok(lg.includes('fan ok 0 200')&&lg.some(x=>x.includes("'box' 은(는) 부채꼴")),'Lite dis.setObjFan · setFA · setFanPivot · not a fan '+lg.slice(-2).join(' | '));
  lg=await runMain('Graph',fx('graph-main.jb'),{});ok(lg.includes('graph ok 10 0')&&lg.some(x=>x.includes("'box' 은(는) 표가 아닙니다")),'Lite dis.setGraph table · set commands · not a table '+lg.slice(-3).join(' | '));
  lg=await runMain('RunCore','Use jawbreaker call jaw;\nrun setCore(2){\n    print("rc a");\n}\nrun setMultiCore([0, 99]){\n    print("rc b");\n}\nrun setVirtualCore(1){\n    print("rc c");\n}\n',{});ok(lg.includes('rc a')&&lg.includes('rc b')&&lg.includes('rc c'),'Lite run setCore · setMultiCore (문법만 · 0.10.1) '+lg.slice(-2).join(' | '));
  { // jaw.setAlert · clearAlert — 가짜 Notification 으로: 지금 · 예약 · 없앤 예약
    await pg.evaluate(()=>{window.ALOG=[];window.Notification=class{constructor(t,o){ALOG.push(o.body);}static permission='granted';};});
    const al=await runWait('Alert','Use jawbreaker call jaw;\nrun{\n    jaw.setAlert("no") for 300;\n    jaw.clearAlert();\n    jaw.setAlert("now");\n    jaw.setAlert("later") for 200;\n    wait(700);\n    print("al ok");\n}');
    ok(al.join('\n').includes('al ok')&&(await pg.evaluate(()=>ALOG.join()))==='now,later','jaw.setAlert · clearAlert');
    const cp=await runWait('Comp','Use jawbreaker call jaw;\nrun{\n    jaw.getInputPermit();\n    print("permit " + jaw.hasInputPermit);\n    if [jaw.hasInputPermit == 1] {\n        jaw.compHold("ctrl"); jaw.compClick("a, lmb"); jaw.compReleaseKey("ctrl");\n        jaw.moveCs([10, 20]);\n        jaw.moveCs([10, 20]) for 100 ease "sin";\n    }\n    print("cp ok");\n}');
    ok(cp.join('\n').includes('permit 0')&&cp.join('\n').includes('cp ok'),'jaw.getInputPermit (Lite: 허락 0)');if(!cp.join('\n').includes('cp ok'))console.log(cp);
  }
  lg=await runWait('Class',fx('class-main.jb'),{},4000);   // 클래스 (실행자) — CI ClsGame 과 같은 줄
  {const cnt=x=>lg.filter(l=>l===x).length;ok(cnt('ai part hp 3')===1&&cnt('tool hp 13')===2&&cnt('pet amp y 5')===2&&cnt('pet alive x 70 n 1')===1&&['second ai part','make dog','pet alive x 0 n 1','pet alive x 70 n 2','main end'].every(x=>lg.includes(x)),'Lite classes setClass · belongClass · belongToClass · hookClass · runClass · "&"',lg.join(' | ').slice(0,900));}
  lg=await runWait('FpsCore','Use jawbreaker call jaw;\nUse DisPlayer call dis;\njaw.setMaxCore(2);\njaw.setCoreShare([50]);\nrun{\n    dis.setDisplay();\n    dis.setVsync(0);\n    dis.setFullscreen(0);\n    jaw.setFps(20);\n    float t0 = jaw.nowTime;\n    dis.waitF(10);\n    float dt = jaw.nowTime - t0;\n    print("fc core " + jaw.maxCore + " slow " + (dt > 0.4));\n    terminate();\n}\n',{},4000);ok(lg.includes('fc core 1 slow 1'),'Lite setFps · waitF · setMaxCore (top level) · maxCore · setVsync · setFullscreen'+(lg.includes('fc core 1 slow 1')?'':' — 받은 줄: '+lg.slice(-4).join(' | ')));
  // 점 안개 (oje · dis setFog …) — EXE fog-main.jb 에서 Terra 를 뺀 것
  lg=await runWait('Fog','Use jawbreaker call jaw;\nUse obJector call oje;\nrun{\n    oje.setDisplay();\n    oje.setupObject();\n    oje.setCamera([0, 8, 30], [0, 0, 0]);\n    oje.setCube([-8, 2, 0], [2, 4, 2], "chimney", "#884433");\n    oje.setFog([-8, 4.5, 0], [0, 2, 0], 30, "#dddddd", 1.5, 0.6, 60, 4000, "smoke");\n    oje.setFogRise("smoke", 1);\n    oje.setFog("chimney", [2, 0, 0], 120, "#cfe8ff", 2.5, 0.5, 80, 5000, "ice");\n    oje.setFogRise("ice", -2);\n    oje.setFogTexture("ice", "");\n    oje.setFogWind([0.5, 0, 0]);\n    jaw.wait(800);\n    print("fog run 1");\n    oje.offFog("smoke");\n    oje.clearFog();\n    print("fog ok");\n    oje.setFog([0, 0, 0], [0, 1, 0], 30, "#ffffff", 1, 2, 60, 1000, "bad");\n}\n',{},4000);
  ok(lg.includes('fog run 1')&&lg.includes('fog ok')&&lg.some(x=>x.includes('진하기는 0 ~ 1')),'Lite point fog 3D: setFog · setFogRise · setFogTexture · setFogWind · offFog · clearFog · bad strength'+(lg.includes('fog ok')?'':' — 받은 줄: '+lg.slice(-4).join(' | ')));
  lg=await runWait('Fog2','Use jawbreaker call jaw;\nUse DisPlayer call dis;\nrun{\n    dis.setDisplay();\n    dis.setupObject();\n    dis.setFog([0, -180], [0, 60], 50, "#ffffff", 60, 0.8, 40, 3000, "steam");\n    dis.setFogWind([30, 0]);\n    jaw.wait(600);\n    print("fog2 run");\n    dis.setFogRise("nothing", 1);\n}\n',{},3000);
  ok(lg.includes('fog2 run')&&lg.some(x=>x.includes("안개 'nothing'")),'Lite point fog 2D: dis.setFog · setFogWind · missing fog id'+(lg.includes('fog2 run')?'':' — 받은 줄: '+lg.slice(-4).join(' | ')));
  lg=await runWait('WakLat',"Use jawbreaker call jaw;\nUse obJector call oje;\nUse jook call jook;\nUse wakppuBall call wak;\nrun{\n    oje.setDisplay();\n    oje.setupObject();\n    oje.setCamera([0, 4, 8], [0, 0, 0]);\n    jook.setBox([0, -0.5, 0], [30, 1, 30], \"ground\", 0, false);\n    jook.setMaterial(\"plank\", 0.6, 1, 0.2, [3, 1, 0.4, 0.12]);\n    wak.setAdvMate(\"plank\", false, [1.3, 4, 18]);\n    oje.setCube([0, 2, 0], [4, 0.2, 1], \"pl\", \"#c08a50\");\n    jook.setBox([0, 2, 0], [4, 0.2, 1], \"pl\", 0.2, true);\n    jook.setObjMaterialAs(\"pl\", \"plank\");\n    wak.setSoftBody(\"pl\", true);\n    wak.setVunerable([16, 1, 4], 3, \"pl\");\n    print(\"lat far \" + wak.getVunerable([16, 1, 4], \"pl\"));\n    jaw.wait(1500);\n    print(\"lat y \" + (obj.pl.Ypos < 1) + \" \" + (obj.pl.Ypos > 0));\n    print(wak.getVunerable([0, 2, 0], \"pl\"));\n}\n",{},4000);
  ok(lg.includes('lat far 3')&&lg.includes('lat y 1 1')&&lg.some(x=>x.includes('[0 ~ 16, 0 ~ 1, 0 ~ 4]')),'Lite wakppuBall: per-axis lattice (setAdvMate density · thin plank 16 × 1 × 4)'+(lg.includes('lat far 3')?'':' — 받은 줄: '+lg.slice(-4).join(' | ')));
  lg=await runMain('WakNoLib',fx('wak-nolib-main.jb'),{});ok(lg.some(x=>x.includes('wakppuBall 이 있어야')),'Lite wakppuBall: fifth slot without Use wakppuBall');
  lg=await runWait('Wak3',fx('wak3-main.jb'),{'wak3-bad.jb':fx('wak3-bad.jb')},12000);
  want(lg,'wakppuBall stage 3',['wak3 ball on membrane 1','wak3 membrane sags 1','wak3 jelly rests 1','wak3 cube above 1','wak3 collided 1','wak3 values 10','wak3 squash 11','wak3 unsquash 0','wak3 bad 1','wak3 rigid again 1 0','wak3 soft again 1','wak3 ok']);
  // Wak4 · Wak5: 브라우저 프레임 시간이 고르지 않으면 가끔 흔들림 (goo 가 튐 · 공이 범위 끝에 섬 — 옛 Lite 에서도 있던 것) → 한 번만 다시 돌림 (다시 돌린 것은 RETRY 로 찍음)
  const runRetry=async(name,main,extra,ms,lines)=>{let l=await runWait(name,main,extra,ms);if(!lines.every(x=>l.includes(x))){console.log('RETRY '+name+': '+lines.filter(x=>!l.includes(x)).join(' / '));l=await runWait(name,main,extra,ms);}return l;};
  const W4=['wak4 vul 7.5 0','wak4 soft vul 2.5','wak4 self torn 1 resist holds 1','wak4 paper torn 1','wak4 rubber holds 1','wak4 soft rest 11','wak4 shatter 1 whole 1 plain 0','wak4 debris gone 1','wak4 invariant 1 1 1','wak4 bad 111','wak4 ok'];
  lg=await runRetry('Wak4',fx('wak4-main.jb'),{'wak4-bad1.jb':fx('wak4-bad1.jb'),'wak4-bad2.jb':fx('wak4-bad2.jb'),'wak4-bad3.jb':fx('wak4-bad3.jb')},10000,W4);
  want(lg,'wakppuBall rupture',['wak4 vul 7.5 0','wak4 soft vul 2.5','wak4 self torn 1 resist holds 1','wak4 paper torn 1','wak4 rubber holds 1','wak4 soft rest 11','wak4 shatter 1 whole 1 plain 0','wak4 debris gone 1','wak4 invariant 1 1 1','wak4 bad 111','wak4 ok']);
  lg=await runRetry('Wak5',fx('wak5-main.jb'),{'wak5-bad.jb':fx('wak5-bad.jb')},10000,['wak5 old back 1 clay dent 1 goo flat 1','wak5 rock 1 sb 1 pieces 1','wak5 deform 1 rigid 1','wak5 deform off 1 sb 1','wak5 bad 1','wak5 ok']);
  want(lg,'wakppuBall plasticity',['wak5 old back 1 clay dent 1 goo flat 1','wak5 rock 1 sb 1 pieces 1','wak5 deform 1 rigid 1','wak5 deform off 1 sb 1','wak5 bad 1','wak5 ok']);
  // Fluwery (액체) — CI 의 FluGame · FluNoLib 와 같은 줄
  lg=await runWait('Flu',fx('flu-main.jb'),{'flu-bad.jb':fx('flu-bad.jb'),'flu-bad2.jb':fx('flu-bad2.jb')},15000);
  want(lg,'Fluwery',['flu count 1280','flu float 1 sink 1','flu pour 1 stop 1 none 0','flu bad 11','flu ok']);ok(lg.some(x=>x.includes('입자 간격은 0.01 ~ 1')),'Lite Fluwery: spacing 2');ok(lg.some(x=>x.includes("액체 'nope'")),'Lite Fluwery: pour on a missing liquid');
  lg=await runMain('FluNoLib',fx('flu-nolib-main.jb'),{});ok(lg.some(x=>x.includes('Fluwery 는 jook (obJector 하위)')),'Lite Fluwery: without obJector');
  // SteamFunk (0.9.4 Lite · 기체 · 격자) — CI 의 SfkGame · Sfk3Game · SfkNoLib 와 같은 줄
  lg=await runWait('Sfk',fx('sfk-main.jb'),{'sfk-bad.jb':fx('sfk-bad.jb'),'sfk-bad2.jb':fx('sfk-bad2.jb')},12000);
  want(lg,'SteamFunk 2D',['sfk rise 1 lid 1 side 1','sfk push 1 heavy 1','sfk fade 1 none 0','sfk bad 11','sfk ok']);ok(lg.some(x=>x.includes("기체 'nope' 이(가) 없습니다")),'Lite SteamFunk: emit on a missing gas');
  lg=await runWait('Sfk3',fx('sfk3-main.jb'),{},10000);want(lg,'SteamFunk 3D',['sfk3 rise 1 total 1','sfk3 push 1','sfk3 ok']);
  lg=await runMain('SfkNoLib',fx('sfk-nolib-main.jb'),{});ok(lg.some(x=>x.includes('SteamFunk 는 DisPlayer · obJector 의 하위 라이브러리라')),'Lite SteamFunk: without DisPlayer / obJector');
  {   // 칸 크기 범위 · 2D 그림 (연기 화소가 보임)
    lg=await runWait('SfkCell','Use DisPlayer call dis;\nUse SteamFunk call sf;\nrun{\n    dis.setDisplay();\n    dis.setupObject();\n    sf.setCell(100);\n}\n',{},3000);ok(lg.some(x=>x.includes('2D 칸 크기는 2 ~ 64 (화소) 입니다 (받은 값: 100)')),'Lite SteamFunk: 2D cell 100');
    lg=await runWait('SfkDraw','Use jawbreaker call jaw;\nUse DisPlayer call dis;\nUse SteamFunk call sf;\nrun{\n    dis.setDisplay();\n    dis.setDisplayColor("#000000");\n    dis.setupObject();\n    sf.setGas([0, 0], [400, 400], "s", "#ffffff");\n    sf.emit("s", [0, -120], [0, 100], 30, 0);\n    jaw.wait(1500);\n    print("sfkdraw " + (sf.density("s", [0, -100]) > 0));\n}\n',{},4000);
    want(lg,'SteamFunk 2D draw',['sfkdraw 1']);{const a=await PX(0,-100),b=await PX(-190,170);ok(a[0]>60&&a[0]===a[2],'Lite SteamFunk 2D smoke drawn '+a+' / empty corner '+b);ok(b[0]<20,'Lite SteamFunk 2D empty corner dark '+b);}
    lg=await runWait('Sfk3Draw','Use jawbreaker call jaw;\nUse obJector call oje;\nUse SteamFunk call sf;\nrun{\n    oje.setDisplay();\n    oje.setDisplayColor("#000000");\n    oje.setupObject();\n    oje.setCamera([0, 0, 6], [0, 0, 0]);\n    sf.setGas([0, 0, 0], [3, 3, 2], "s", "#ffffff");\n    sf.emit("s", [0, -1, 0], [0, 1, 0], 30, 0);\n    jaw.wait(1500);\n    print("sfk3draw " + (sf.density("s", [0, -0.8, 0]) > 0));\n}\n',{},4000);
    want(lg,'SteamFunk 3D draw',['sfk3draw 1']);{const a=await PX(0,-60),b=await PX(-300,250);ok(a[0]>40,'Lite SteamFunk 3D smoke drawn '+a);ok(b[0]<20,'Lite SteamFunk 3D empty corner dark '+b);}
  }
  lg=await runWait('TermThis',fx('termthis-main.jb'),{},4000);want(lg,'terminateThis',['a 3','b n=3','b v=1','c alive']);ok(!lg.some(x=>/^(a 4|a never|b never)$/.test(x)),'Lite terminateThis: 끝난 run 은 더 안 찍음');
  lg=await runWait('Loaded',fx('loaded-main.jb'),{'loaded-sub.jb':fx('loaded-sub.jb')},4000);want(lg,'loadedAtStart',['add 12','mine 12','hit n 1','after hit 5','hit n 3','after slow 115','hit n 51','loaded ok 123']);
  lg=await runWait('RowVal',fx('rowval-main.jb'),{},4000);want(lg,'mixed [ ]',['add 7','[[1, "s", 3], [1.5, "k"], [2, "k"], [2, 3, 0, 9], ["nm", 1]]','[1, 2 | 3, 4]','["a",1.5] a|1','[3, 4, "z"]','24']);
  lg=await runWait('Ease',fx('ease-main.jb'),{},5000);want(lg,'moveEase',['ease mid in slow=1 out fast=1','ease a end x=400','ease b end x=400','ease type 0 x=100','ease type 6 x=100']);
  lg=await runWait('Ease3D',fx('ease3d-main.jb'),{},5000);want(lg,'moveEase 3D',['ease3d mid sin in slow=1 sin out fast=1','ease3d end a=4,0,-2 b=4,-2','ease3d ui x=50 y=60']);
  {   // 글자 입력: 화면을 누르면 숨은 글 상자에 초점 → 친 글자 · Enter
    const r0=runMain('TextIn',fx('textin-main.jb'),{});await pg.waitForTimeout(400);
    await pg.click('#discv');await pg.keyboard.insertText('안녕 ab');await pg.keyboard.press('Enter');
    lg=await r0;for(let t=0;t<3000&&!lg.some(x=>/^■/.test(x));t+=300){await pg.waitForTimeout(300);lg=await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent));}
    want(lg,'textInput',['input done=1 text=안녕 ab','input cleared=[] done=0']);
  }
  {   // 입력칸 (can.setInputBox): focusInput → 친 글자 · 최대 길이 · Tab 으로 숫자 칸 (숫자만) · Shift+Tab · Enter = done (읽으면 0) · 없는 칸 오류
    const src='Use jawbreaker call jaw;\nUse DisPlayer call dis;\nUse Canvas call can;\nrun{\n    dis.setDisplay();\n    dis.setupObject();\n    can.setInputBox([0, 100], [300, 40], "name", "이름", "#ffffff");\n    can.setInputMax("name", 5);\n    can.setInputBox([0, 0], [300, 40], "age", "나이", "#ffffff");\n    can.setInputMode("age", "number");\n    can.focusInput("name");\n    int n = 0;\n    loop{\n        if [can.input.name.done]{\n            print("in name " + can.input.name.text + " again " + can.input.name.done + " age " + can.input.age.text + " focus " + can.FocusedInput);\n            can.setInputMode("nope", "text");\n        }\n        n = n + 1;\n        if [n > 120]{ print("in timeout"); can.setInputMode("nope", "text"); }\n        jaw.wait(50);\n    }\n}\n';
    const r0=runMain('InBox',src,{});await pg.waitForTimeout(700);
    await pg.keyboard.type('abcdefgh');await pg.keyboard.press('Tab');await pg.keyboard.type('4x2');await pg.keyboard.press('Shift+Tab');await pg.keyboard.press('Enter');
    lg=await r0;for(let t=0;t<6000&&!lg.some(x=>/^■/.test(x));t+=300){await pg.waitForTimeout(300);lg=await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent));}
    ok(lg.includes('in name abcde again 0 age 42 focus name')&&lg.some(x=>x.includes("입력칸 'nope'")),'Lite can.setInputBox · setInputMax · number · Tab · Enter done · FocusedInput · missing box — 받은 줄: '+lg.slice(-3).join(' | '));
  }
  {   // 휠 · 손가락 (can.Wheel · TouchCount · Touch1X …): 휠 deltaY -250 = 2.5 칸 · pointerType touch 포인터 이벤트 (EXE 의 --keys 와 같은 자리)
    const r0=runMain('Touch',fx('touch-main.jb'),{});await pg.waitForFunction(()=>document.querySelector('#disarea').getBoundingClientRect().width>0&&[...document.querySelectorAll('#log .ln .tx')].some(x=>x.textContent.startsWith('start wheel')));
    const bx=await pg.evaluate(()=>{const r=document.querySelector('#disarea').getBoundingClientRect();return[r.left+r.width/2,r.top+r.height/2];});
    await pg.mouse.move(bx[0],bx[1]);await pg.mouse.wheel(0,-250);await pg.waitForTimeout(300);
    const pe=(t,id,x,y)=>pg.evaluate(([t,id,x,y])=>{const r=document.querySelector('#disarea').getBoundingClientRect();document.querySelector('#disarea').dispatchEvent(new PointerEvent(t,{pointerId:id,pointerType:'touch',isPrimary:id===11,clientX:r.left+r.width/2+x,clientY:r.top+r.height/2-y,bubbles:true}));},[t,id,x,y]);
    await pe('pointerdown',11,-50,0);await pe('pointerdown',12,50,20);await pg.waitForTimeout(300);
    await pe('pointermove',11,-100,0);await pg.waitForTimeout(300);await pe('pointerup',11,-100,0);await pg.waitForTimeout(300);await pe('pointerup',12,50,20);
    lg=await r0;for(let t=0;t<3000&&!lg.some(x=>/^■/.test(x));t+=300){await pg.waitForTimeout(300);lg=await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent));}
    want(lg,'wheel · touch',['wheel=2.5','touch n=2 a=-50,0 b=50,20','touch move a=-100 gap=151','touch up n=1 first=50,20 second=0','touch end n=0']);
  }
  // 우클릭 — 진짜 마우스 (한 단추를 누른 채 다른 단추도)
  {
    const r0=runMain('RClick',fx('rclick-main.jb'),{});await pg.waitForFunction(()=>document.querySelector('#disarea').getBoundingClientRect().width>0&&[...document.querySelectorAll('#log .ln .tx')].some(x=>x.textContent==='ready'));await pg.waitForTimeout(150);
    const bx=await pg.evaluate(()=>{const r=document.querySelector('#disarea').getBoundingClientRect();return[r.left+r.width/2,r.top+r.height/2];});const R={button:'right'},M=pg.mouse,W=()=>pg.waitForTimeout(80);
    await M.move(bx[0]+10,bx[1]);await M.down(R);await W();await M.up(R);await W();await M.down(R);await W();await M.move(bx[0]+140,bx[1]);await W();await M.up(R);await W();
    await M.move(bx[0]+10,bx[1]);await M.down();await W();await M.up();await W();await M.down();await W();await M.down(R);await W();await M.up();await W();await M.up(R);
    lg=await r0;for(let t=0;t<6000&&!lg.some(x=>x.startsWith('clicks'));t+=300){await pg.waitForTimeout(300);lg=await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent));}
    want(lg,'right click',['states L0R0l0r0 L0R1l0r1 L0R0l0r0 L0R1l0r1 L0R1l0r0 L0R0l0r0 L1R0l1r0 L0R0l0r0 L1R0l1r0 L1R1l1r1 L0R1l0r1 L0R0l0r0 ','clicks 2 2 release 2 3']);
  }
  // PageJaw — 진짜 HTML 요소 (제목 · 글 · 단추 · 게임 칸) · 단추 누르기 · 게임 칸 안 좌표
  {
    const src='Use jawbreaker call jaw;\nUse PageJaw call pj;\nUse DisPlayer call dis;\nrun{\n    dis.setupObject();\n    dis.setDisplayColor("#203040");\n    dis.setObject([0, 0], "box", [100, 60], "#ffd166");\n    pj.setPageTitle("PJ 시험");\n    pj.addTitle("t", "제목");\n    pj.addText("n", "0");\n    pj.addButton("b", "누르기");\n    pj.addCanvas("g", [400, 200]);\n    pj.addSpace(1200);\n    pj.addText("end", "끝");\n    var int call n = 0;\n    loop [n < 2]{\n        if [pj.isClicked("b")]{\n            n = n + 1;\n            pj.setText("n", "눌림 %n%");\n        }\n        jaw.wait(20);\n    }\n    print("pj clicks " + n + " size " + dis.displayX + "x" + dis.displayY);\n    print("pj view " + pj.viewingX + " " + pj.viewingY);\n    pj.scrollTo("end");\n    jaw.wait(800);\n    print("pj scrolled " + (pj.viewingY > 0.5) + " pcd " + (pj.pcdY > 300) + " " + pj.pcdX);\n    pj.removeItem("t");\n    print("pj end");\n}\n';
    const r0=runMain('PJ',src,{});await pg.waitForSelector('.pj-btn',{timeout:5000}).catch(()=>{});
    await pg.waitForTimeout(300);await pg.click('.pj-btn');await pg.waitForTimeout(200);await pg.click('.pj-btn');
    lg=await r0;for(let t=0;t<4000&&!lg.some(x=>/^■/.test(x));t+=300){await pg.waitForTimeout(300);lg=await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent));}
    const st=await pg.evaluate(()=>{const a=document.querySelector('#disarea').getBoundingClientRect(),d=document.querySelector('#display');return {n:document.querySelector('.pj-text').textContent,cv:[Math.round(a.width),Math.round(a.height)],inCv:!!document.querySelector('.pj-cv #disarea'),title:document.title,scroll:d.scrollTop,h1:document.querySelectorAll('.pj-title').length};});
    console.log('  pagejaw:',JSON.stringify(st));
    want(lg,'PageJaw',['pj clicks 2 size 400x200','pj view 0 0','pj scrolled 1 pcd 1 0','pj end']);
    ok(st.n==='눌림 2'&&st.inCv&&st.cv[0]===400&&st.cv[1]===200&&st.title==='PJ 시험'&&st.scroll>500&&st.h1===0,'Lite PageJaw: HTML elements · canvas slot · scrollTo · removeItem');
  }
}
// 자동완성 (run{ } 안 · 새 jaw 명령에 설명이 없어 통째로 멈추던 것) · 여러 줄 /* */ 주석 색칠
const acr=await pg.evaluate(()=>{files['main.jb']='Use jawbreaker call jaw;\nrun{\n    \n}\n';openFile('main.jb');const out=[];
  for(const w of ['jaw.w','pr','jaw.copy']){ta.value=files['main.jb'].replace('    \n','    '+w+'\n');const p=ta.value.indexOf(w)+w.length;ta.setSelectionRange(p,p);acUpdate(false);out.push(w+'='+(AC.open?AC.items.slice(0,3).map(i=>i.label).join('/'):'closed'));acClose();}
  ta.value='/* a\nrun{ var int call x = 1; }\n*/ var';files['main.jb']=ta.value;render();
  const ch=document.querySelector('#hl .hlc');out.push('cm='+ch.querySelectorAll('span:not(.c)').length+'/'+ch.querySelectorAll('span.k').length);return out.join(' ');});
console.log('  ac:',acr);
ok(/jaw\.w=wait/.test(acr)&&/pr=print/.test(acr)&&/jaw\.copy=\S*copyText/.test(acr),'autocomplete inside run{ }');
ok(/cm=1\/1/.test(acr),'multi-line /* */ comment colored across lines');
// JB 실시간 검사 · 오류가 있으면 저장 안 함 · jaw.Lang
{
  await pg.evaluate(()=>{if(!files['project.jbs'])files['project.jbs']='jbs 1\nname = L\nmain = main.jb\n';files['main.jb']='Use jawbreaker call jaw;\nrun {\n}\n';projectOpen=true;openFile('main.jb');
    ta.value='Use jawbreaker call jaw;\nrun {\n  jaw.log(jaw.Lang)\n}\n';onInput();});
  await pg.waitForTimeout(900);
  const r=await pg.evaluate(async()=>{const el0=errLine,sv=await flushSave();const bl=LINT_BLOCKED,el=errLine;
    ta.value='Use jawbreaker call jaw;\nrun {\n  jaw.log(jaw.Lang);\n}\n';onInput();lintNow();return {el0,el,sv,bl,el2:errLine,lang:jawLang(),bad2:!!jbLintAll(),dg:[12345,0,-987.6,9,10].map(MATH.digits.f).join(',')};});
  console.log('  lint:',JSON.stringify(r));
  ok(r.el0===0&&r.el===3&&r.sv===false&&r.bl&&r.el2===0&&!r.bad2,'JB syntax check on save only (no red line while typing · red line + save blocked on save)');
  ok(r.dg==='5,1,3,1,2','digits(x)');
  ok(/^(ko|en|ja|zh-CN|zh-TW|[a-z]{2,3})$/.test(r.lang),'jaw.Lang');
}
console.log(errs.length?errs.join('\n'):'no page errors');
await b.close();
