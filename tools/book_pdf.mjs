// HTML → PDF (tools/genbook.py 가 부름) — node tools/book_pdf.mjs <입력.html> <출력.pdf> <쪽 번호 1|0>
//   크라운판 176 × 248 mm · 책갈피 (outline) 는 제목 → 쪽 찾기에 씀 · 쪽 번호는 아래 가운데
import { createRequire } from 'module';
const require = createRequire(import.meta.url);
const { chromium } = require('playwright');
import { pathToFileURL } from 'url';

const [, , input, output, withFooter] = process.argv;
const browser = await chromium.launch();
const page = await browser.newPage();
await page.goto(pathToFileURL(input).href, { waitUntil: 'load' });
await page.evaluate(() => document.fonts.ready);
const footer = `<div style="width:100%;font-family:'NanumBarunGothic',sans-serif;font-size:7.5pt;color:#7a8190;display:flex;justify-content:space-between;padding:0 20mm 0 22mm;">
  <span>Jaw 프로그래밍 가이드</span><span class="pageNumber"></span></div>`;
await page.pdf({
  path: output, width: '176mm', height: '248mm', printBackground: true, preferCSSPageSize: true,
  outline: true, tagged: true,
  displayHeaderFooter: withFooter === '1', headerTemplate: '<div></div>', footerTemplate: footer,
});
await browser.close();
