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
// obJector (3D · 0.9.2): EXE 와 같은 main.jb (tests/fixtures/oje-main.jb) · 같은 줄 · 면 box_2 누르기 · DisPlayer 와 같이 쓰면 오류
{
  const fs=await import('fs');
  const main=fs.readFileSync(ROOT+'/tests/fixtures/oje-main.jb','utf8'),obj=fs.readFileSync(ROOT+'/tests/fixtures/oje-torus.obj','utf8'),mtl=fs.readFileSync(ROOT+'/tests/fixtures/oje-torus.mtl','utf8');
  const png='data:image/png;base64,'+fs.readFileSync(ROOT+'/tests/fixtures/plgtex-grid.png').toString('base64');
  await pg.evaluate(([main,obj,mtl,png])=>{files['project.jbs']='jbs 1\nname = OjeGame\nmain = main.jb\n';files['main.jb']=main;files['oje-torus.obj']=obj;files['oje-torus.mtl']=mtl;files['oje-grid.png']=png;openFile('main.jb');document.querySelector('#log').replaceChildren();},[main,obj,mtl,png]);
  r=pg.evaluate(()=>doRun());await pg.waitForTimeout(500);
  if(await pg.evaluate(()=>!document.getElementById('modal').hidden)){await pg.click('#m-btns button:nth-child(2)');}
  await pg.waitForTimeout(300);
  const vp=pg.viewportSize(),top=await pg.evaluate(()=>{const e=document.getElementById('dis')||document.querySelector('.dis');return e?e.getBoundingClientRect().top:46;}),H=vp.height-top,u=Math.min(vp.width,H)/720;
  await pg.mouse.move(vp.width/2+70*u,top+H/2+70*u);await pg.mouse.down();await pg.waitForTimeout(80);await pg.mouse.up();
  await r;await pg.waitForTimeout(400);
  const lg=await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent));
  for(const e of ['oje faces #ffffff #4080e0 #e08040 torus #ffffff #e63333','oje clone #4080e0 x=3 z=-2.5','oje button box_2=1'])ok(lg.includes(e),'obJector: '+e);
  await pg.evaluate(()=>{files['main.jb']='Use obJector call oje;\nUse DisPlayer call dis;\nrun{ oje.setDisplay(); }\n';openFile('main.jb');document.querySelector('#log').replaceChildren();});
  r=pg.evaluate(()=>doRun());await pg.waitForTimeout(400);
  if(await pg.evaluate(()=>!document.getElementById('modal').hidden)){await pg.click('#m-btns button:nth-child(2)');}
  await r;await pg.waitForTimeout(300);
  ok((await pg.evaluate(()=>[...document.querySelectorAll('#log .ln .tx')].map(x=>x.textContent))).some(x=>x.includes('DisPlayer')&&x.includes('obJector')),'obJector: not together with DisPlayer');
}
// 다각형 텍스쳐 · mag.rotateTexture (0.9.2 · EXE 와 같은 plgtex-main.jb · CI 와 같은 픽셀) · YunMint + oje.rotateObj [x, y, z] (yun-main.jb) · SeongBin + obJector 는 오류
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
  await pg.setViewportSize({width:1100,height:800});
  lg=await runMain('Yun',fs.readFileSync(ROOT+'/tests/fixtures/yun-main.jb','utf8'),{});
  ok(lg.includes('yun ok'),'Lite YunMint: yun ok');
  await pg.waitForTimeout(300);
  const g=await PX(100,-100);ok(g[1]>g[0]*2&&g[1]>g[2]*2,'Lite YunMint + rotateObj [x,y,z]: z+ face green '+g);
  await pg.screenshot({path:(process.env.SHOT_DIR||'/tmp')+'/lite-yun.png'});
  lg=await runMain('Rmode',fs.readFileSync(ROOT+'/tests/fixtures/rmode-main.jb','utf8'),{});
  ok(lg.includes('rmode ok'),'Lite setRenderMode: rmode ok');
  await pg.waitForTimeout(300);
  {const r=await PX(-170,0),gq=await PX(190,0);ok(r[0]>200&&r[1]<120,'Lite setRenderMode: near cube drawn '+r);ok(gq[0]+gq[1]+gq[2]<40,'Lite setRenderDistance(15): far cube not drawn '+gq);}
  lg=await runMain('SeoBad','Use obJector call oje;\nUse Canvas call can;\nUse SeongBin call seo;\nrun{ oje.setDisplay(); seo.setUpCam(); }\n',{});
  ok(lg.some(x=>x.includes('YunMint')),'Lite: SeongBin not with obJector');
}
console.log(errs.length?errs.join('\n'):'no page errors');
await b.close();
