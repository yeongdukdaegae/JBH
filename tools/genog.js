// 공유 미리보기 그림 (Open Graph · 1200×630) 만들기 — site/img/og-snacks.png · og-jawbreaker.png
//   node tools/genog.js site/img 0.10.13   (Playwright 가 필요 · 판 번호는 win/version.h 와 맞출 것)
const { chromium } = require('playwright');
const FOUND = '<svg viewBox="0 0 64 64"><rect width="64" height="64" rx="14" fill="#111" stroke="#303237" stroke-width="1.5"/><path d="M32 32H51A19 19 0 1 1 32 13Z" fill="#fff"/></svg>';
const JAW = '<svg viewBox="0 0 256 256"><rect width="256" height="256" rx="56" fill="#000" stroke="#303237" stroke-width="6"/><circle cx="128" cy="128" r="96.8" fill="none" stroke="#255ff5" stroke-width="34.4"/><circle cx="185" cy="48.2" r="16.9" fill="#fff"/></svg>';
const css = `*{margin:0;box-sizing:border-box}body{width:1200px;height:630px;background:#0e0e10;color:#d6d8dd;font-family:"Segoe UI","Inter",system-ui,sans-serif;position:relative;overflow:hidden}
.bar{position:absolute;left:0;right:0;top:0;height:76px;background:#16171a;border-bottom:1px solid #303237;display:flex;align-items:center;gap:14px;padding:0 56px;font-weight:700;font-size:26px;color:#f0f1f3}
.bar svg{width:38px;height:38px}
.main{position:absolute;left:56px;right:56px;top:76px;bottom:64px;display:flex;align-items:center;gap:64px}
.mark{position:relative;flex:none}
.mark::before{content:"";position:absolute;width:300%;height:300%;left:-100%;top:-100%;background:radial-gradient(closest-side,rgba(37,95,245,.30),transparent)}
.mark svg{position:relative;display:block;width:240px;height:240px}
h1{font-size:84px;line-height:1;color:#f0f1f3;font-weight:700;letter-spacing:-1px}
p{margin-top:20px;font-size:30px;line-height:1.35;color:#9a9ea6;max-width:720px}
p b{color:#f0f1f3;font-weight:600}
.foot{position:absolute;left:0;right:0;bottom:0;height:64px;border-top:1px solid #303237;display:flex;align-items:center;justify-content:space-between;padding:0 56px;font:22px Consolas,ui-monospace,monospace;color:#767a82}
.foot i{font-style:normal;color:#5b86ff}`;
const cards = {
  'og-snacks.png': `<div class="bar">${FOUND}Snacks Found.</div><div class="main"><div class="mark">${FOUND.replace('<svg','<svg style="width:240px;height:240px"')}</div><div><h1>Snacks Found.</h1><p>The foundation behind <b>JawBreaker</b> and the tools that come next.</p></div></div><div class="foot"><span>yeongdukdaegae.github.io/JBH</span><span>JawBreaker <i>@VER@</i></span></div>`,
  'og-jawbreaker.png': `<div class="bar">${FOUND}Snacks Found.</div><div class="main"><div class="mark">${JAW}</div><div><h1>JawBreaker</h1><p>A programming language and editor. Write <b>2D, 3D, physics and servers</b> in one .jb file, ship it as <b>EXE · HTML · APK</b>.</p></div></div><div class="foot"><span>yeongdukdaegae.github.io/JBH</span><span>v<i>@VER@</i></span></div>`,
};
(async () => {
  const [, , out, ver] = process.argv;
  const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 1200, height: 630 } });
  for (const [f, body] of Object.entries(cards)) {
    await p.setContent(`<!DOCTYPE html><html><head><style>${css}</style></head><body>${body.replaceAll('@VER@', ver)}</body></html>`);
    await p.waitForTimeout(200); await p.screenshot({ path: out + '/' + f });
  }
  await b.close();
})();
