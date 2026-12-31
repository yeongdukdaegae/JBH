const $ = s => document.querySelector(s);
const ta = $('#ta'),
  hl = $('#hl'),
  gutter = $('#gutter'),
  gnums = $('#gnums'),
  tabsEl = $('#tabs');
const logEl = $('#log'),
  cview = $('#cview'),
  pbody = $('#pbody');
let errLine = 0,
  running = false,
  ctl = null,
  lastC = '',
  lastCName = 'out.c',
  panelMode = 'log',
  LH = 22;
// 설명서: 한국어 · 영어 · 그 밖의 언어는 DOCS_X[언어] (없으면 영어)
const docSrc = (k, ko, en) => (LANG === 'ko' ? ko : (DOCS_X[LANG] && DOCS_X[LANG][k]) || en);
const getContent = n =>
  n === PJ_DOC
    ? docSrc('PJ_SRC', PJ_SRC, PJ_SRC_EN)
    : n === SFK_DOC
      ? docSrc('SFK_SRC', SFK_SRC, SFK_SRC_EN)
      : n === FLW_DOC
        ? docSrc('FLW_SRC', FLW_SRC, FLW_SRC_EN)
        : n === WAK_DOC
          ? docSrc('WAK_SRC', WAK_SRC, WAK_SRC_EN)
          : n === STORE_DOC
            ? docSrc('STORE_SRC', STORE_SRC, STORE_SRC_EN)
            : n === ZER_DOC
              ? docSrc('ZER_SRC', ZER_SRC, ZER_SRC_EN)
              : n === BUILTIN
                ? docSrc('BUILTIN_SRC', BUILTIN_SRC, BUILTIN_SRC_EN)
                : n === DIS_DOC
                  ? docSrc('DIS_SRC', DIS_SRC, DIS_SRC_EN)
                  : n === COL_DOC
                    ? docSrc('COL_SRC', COL_SRC, COL_SRC_EN)
                    : n === CAN_DOC
                      ? docSrc('CAN_SRC', CAN_SRC, CAN_SRC_EN)
                      : n === MAG_DOC
                        ? docSrc('MAG_SRC', MAG_SRC, MAG_SRC_EN)
                        : n === SND_DOC
                          ? docSrc('SND_SRC', SND_SRC, SND_SRC_EN)
                          : n === CAM_DOC
                            ? docSrc('CAM_SRC', CAM_SRC, CAM_SRC_EN)
                            : n === OJE_DOC
                              ? docSrc('OJE_SRC', OJE_SRC, OJE_SRC_EN)
                              : n === YUN_DOC
                                ? docSrc('YUN_SRC', YUN_SRC, YUN_SRC_EN)
                                : n === BOX_DOC
                                  ? docSrc('BOX_SRC', BOX_SRC, BOX_SRC_EN)
                                  : files[n];

/* ----- highlight ----- */
const KW = new Set([
  'Use',
  'use',
  'Lib',
  'call',
  'var',
  'public',
  'if',
  'else',
  'loop',
  'while',
  'run',
  'func',
  'as',
  'obj',
  'to',
  'for',
  'Type',
  'try',
  'catch',
]);
const esc = s => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
const PCT = /%%|%([\p{L}_][\p{L}\p{N}_]*(?:\.[\p{L}_][\p{L}\p{N}_]*)?)%/gu;
function highlight(src) {
  const re =
    /(\/\/[^\n]*|\/\*[\s\S]*?(?:\*\/|$))|("(?:[^"\\\n]|\\.)*"?)|(\[\[[^\s"\[\],]+?\]\])|(\d+(?:\.\d+)?)|([\p{L}_][\p{L}\p{N}_]*)|([\s\S])/gu;
  return src.replace(re, (m, cm, st, lk, num, id, other, off) => {
    if (cm) return `<span class="c">${esc(cm)}</span>`;
    if (lk) return urlish(lk.slice(2, -2).split('|')[0]) ? `<span class="u">${esc(lk)}</span>` : esc(lk); // 링크 [[주소|색]]
    if (st)
      return `<span class="s">${esc(st)
        .replace(PCT, (q, n) => (n ? `<span class="p">${q}</span>` : q))
        .replace(/\\(?:&amp;|&lt;|&gt;|.)/g, q => `<span class="t">${q}</span>`)}</span>`; // (0.10.2) \n 등 이스케이프 = 민트
    if (num) return `<span class="n">${num}</span>`;
    if (id) {
      if (KW.has(id)) return `<span class="k">${id}</span>`;
      if (TYPES.has(id)) return `<span class="t">${id}</span>`;
      if (
        /^(and|or|xor|nand|nor|not)$/.test(id) &&
        /^\s*[\[(]/.test(src.slice(off + id.length, off + id.length + 64)) &&
        /(^|[\]\)]|\b(if|loop|and|or|xor|nand|nor|not))\s*$/.test(src.slice(Math.max(0, off - 12), off))
      )
        return `<span class="k">${id}</span>`; // 조건 잇기
      if (id === 'true' || id === 'false') return `<span class="n">${id}</span>`;
      const prev = src[off - 1],
        after = src[off + id.length];
      if (after === '(') return `<span class="f">${esc(id)}</span>`;
      if (prev === '.') return esc(id);
      if (after === '.') return `<span class="l">${esc(id)}</span>`;
      return esc(id);
    }
    return esc(other);
  });
}
/* 다른 언어의 색칠 (한 줄씩 · 같은 색 갈래: 키워드 .k · 형식 .t · 문자열 .s · 숫자 .n · 주석 .c · 함수 .f) — 여러 줄 주석은 hlLine 이 넘김 */
const HLW = s => new Set(s.split(' '));
const HLX_C_KW =
  'if else for while do switch case default break continue return goto sizeof typedef struct union enum static extern const volatile inline register restrict NULL true false';
const HLX_C_TY =
  'int char short long float double void unsigned signed bool size_t int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t wchar_t FILE';
const HLX = {
  c: { kw: HLW(HLX_C_KW), ty: HLW(HLX_C_TY), pp: 1 },
  cpp: {
    kw: HLW(
      HLX_C_KW +
        ' class namespace template typename public private protected virtual override new delete this try catch throw using nullptr operator friend constexpr noexcept explicit mutable static_cast reinterpret_cast const_cast dynamic_cast final',
    ),
    ty: HLW(HLX_C_TY + ' auto string vector map std'),
    pp: 1,
  },
  cs: {
    kw: HLW(
      'if else for foreach in while do switch case default break continue return goto class struct interface enum namespace using public private protected internal static readonly const new this base try catch finally throw null true false async await var override virtual abstract sealed partial out ref params is as typeof unsafe fixed lock get set record',
    ),
    ty: HLW(
      'int long short byte sbyte uint ulong ushort float double decimal bool char string object void dynamic nint List Dictionary Task',
    ),
    pp: 1,
  },
  js: {
    kw: HLW(
      'if else for of in while do switch case default break continue return function class extends new this super const let var try catch finally throw typeof instanceof delete void yield async await import export from require module exports null undefined true false static get set',
    ),
    ty: HLW('Array Object String Number Boolean Map Set Promise JSON Math console process Buffer Date Error'),
  },
  py: {
    kw: HLW(
      'if elif else for while in not and or is def class return yield import from as with try except finally raise pass break continue lambda global nonlocal assert del async await None True False self',
    ),
    ty: HLW('int float str bool list dict tuple set bytes object print len range open'),
  },
  bat: {
    kw: HLW(
      'echo set if else goto call exit for in do not exist errorlevel defined cd pause where chcp setlocal endlocal start shift off on nul',
    ),
  },
  json: { kw: HLW('true false null') },
};
const HLX_BLOCK = new Set(['c', 'cpp', 'cs', 'js']),
  HLX_RE = {};
function highlightX(src, md) {
  if (md === 'txt') return esc(src);
  const L = HLX[md] || HLX.json;
  let re = HLX_RE[md];
  if (!re) {
    const com = HLX_BLOCK.has(md)
      ? String.raw`\/\/[^\n]*|\/\*[\s\S]*?(?:\*\/|$)`
      : md === 'py'
        ? '#[^\\n]*'
        : md === 'bat'
          ? String.raw`^\s*(?:@?rem\b|::)[^\n]*`
          : '(?!)';
    const str =
      md === 'py'
        ? String.raw`'''.*?(?:'''|$)|""".*?(?:"""|$)|"(?:[^"\\\n]|\\.)*"?|'(?:[^'\\\n]|\\.)*'?`
        : md === 'bat' || md === 'json'
          ? String.raw`"[^"\n]*"?`
          : String.raw`"(?:[^"\\\n]|\\.)*"?|'(?:[^'\\\n]|\\.)*'?` +
            (md === 'js' ? String.raw`|\`(?:[^\`\\\n]|\\.)*\`?` : '');
    const pp = L.pp ? String.raw`^\s*#\s*[A-Za-z]+(?:\s*<[^>\n]*>?)?` : '(?!)';
    const vr = md === 'bat' ? String.raw`%~?[A-Za-z0-9_]*%?|^:[A-Za-z0-9_]+` : '(?!)';
    re = HLX_RE[md] = new RegExp(
      `(${com})|(${pp})|(${str})|(${vr})|(\\b\\d[\\w.]*)|([A-Za-z_@][A-Za-z0-9_]*)|([\\s\\S])`,
      md === 'bat' ? 'gi' : 'g',
    );
  }
  re.lastIndex = 0;
  return src.replace(re, (m, cm, pp, st, vr, num, id, other, off) => {
    if (cm) return `<span class="c">${esc(cm)}</span>`;
    if (pp) {
      const a = /^(\s*#\s*[A-Za-z]+)(.*)$/.exec(pp);
      return `<span class="k">${esc(a[1])}</span>` + (a[2] ? `<span class="s">${esc(a[2])}</span>` : '');
    }
    if (st) return `<span class="s">${esc(st)}</span>`;
    if (vr) return `<span class="${vr[0] === ':' ? 'k' : 'n'}">${esc(vr)}</span>`;
    if (num) return `<span class="n">${esc(num)}</span>`;
    if (id) {
      const w = md === 'bat' ? id.replace(/^@/, '').toLowerCase() : id;
      if (L.kw && L.kw.has(w)) return `<span class="k">${esc(id)}</span>`;
      if (L.ty && L.ty.has(id)) return `<span class="t">${esc(id)}</span>`;
      if (md !== 'bat' && md !== 'json' && src[off + id.length] === '(') return `<span class="f">${esc(id)}</span>`;
      return esc(id);
    }
    return esc(other);
  });
}
/* 그리기: 줄마다 색칠 결과를 기억하고 (같은 줄 · 같은 상태면 다시 칠하지 않음) · 64줄 덩어리 중 바뀐 것만 갈아 끼움 · 줄 번호는 줄 수가 바뀔 때만
 *   여러 줄 주석 (/* … *\/) 은 줄 사이로 상태를 넘김 */
const HL_CACHE = new Map(),
  HL_CH = 64;
let hlChunks = [],
  hlBand = null,
  hlTail = null,
  gnN = -1,
  gnErr = -1,
  lhOk = false;
addEventListener('resize', () => {
  lhOk = false;
});
function hlBlockOut(t, inB, md) {
  // 이 줄 끝에서 여러 줄 주석 안인지 (JB 도 /* … */ 가 줄을 넘음 — lex.c 와 같음)
  if (md && md !== 'jb' && !HLX_BLOCK.has(md)) return false;
  for (let i = 0; i < t.length; i++) {
    const c = t[i];
    if (inB) {
      if (c === '*' && t[i + 1] === '/') {
        inB = false;
        i++;
      }
      continue;
    }
    if (c === '/' && t[i + 1] === '/') return false;
    if (c === '/' && t[i + 1] === '*') {
      inB = true;
      i++;
      continue;
    }
    if (c === '"' || (md && md !== 'jb' && (c === "'" || (c === '`' && md === 'js')))) {
      const q = c;
      i++;
      while (i < t.length && t[i] !== q) {
        if (t[i] === '\\') i++;
        i++;
      }
    }
  }
  return inB;
}
function hlLine(t, inB, md) {
  md = md || 'jb';
  const hf = md === 'jb' ? highlight : x => highlightX(x, md);
  const k = md + (inB ? '1' : '0') + t;
  let r = HL_CACHE.get(k);
  if (r) return r;
  let html;
  try {
    if (inB) {
      const e = t.indexOf('*/');
      html =
        e < 0
          ? `<span class="c">${esc(t)}</span>`
          : `<span class="c">${esc(t.slice(0, e + 2))}</span>` + hf(t.slice(e + 2));
    } else html = hf(t);
  } catch (e) {
    console.error('색칠:', e);
    html = esc(t);
  } // 한 줄이 실패해도 나머지는 칠함
  r = [html, hlBlockOut(t, inB, md)];
  if (HL_CACHE.size > 20000) HL_CACHE.clear();
  HL_CACHE.set(k, r);
  return r;
}
function render() {
  if (!lhOk) {
    LH = parseFloat(getComputedStyle(ta).lineHeight) || 22;
    lhOk = true;
  }
  const lines = ta.value.split('\n'),
    n = lines.length;
  if (!hlBand) {
    hl.textContent = '';
    hlBand = document.createElement('div');
    hlBand.className = 'errband';
    hl.appendChild(hlBand);
    hlTail = document.createTextNode('\n ');
    hl.appendChild(hlTail);
    hlChunks = [];
  }
  hlBand.hidden = !errLine;
  if (errLine) hlBand.style.top = `${10 + (errLine - 1) * LH}px`;
  let inB = false;
  const nc = Math.ceil(n / HL_CH),
    md = hlModeOf(active);
  for (let c = 0; c < nc; c++) {
    let h = '';
    const e = Math.min(n, (c + 1) * HL_CH);
    for (let i = c * HL_CH; i < e; i++) {
      const r = hlLine(lines[i], inB, md);
      h += r[0];
      inB = r[1];
      if (i < e - 1) h += '\n';
    }
    if (lines[e - 1] === '') h += '\u200b'; // 덩어리 끝의 빈 줄도 높이를 가지게
    let ch = hlChunks[c];
    if (!ch) {
      ch = { el: document.createElement('div'), h: null };
      ch.el.className = 'hlc';
      hl.insertBefore(ch.el, hlTail);
      hlChunks.push(ch);
    }
    if (ch.h !== h) {
      ch.el.innerHTML = h;
      ch.h = h;
    }
  }
  while (hlChunks.length > nc) hlChunks.pop().el.remove();
  if (n !== gnN || errLine !== gnErr) {
    if (n !== gnN) {
      // 줄 번호는 늘고 준 만큼만
      if (gnN < 0) {
        gnums.textContent = '';
        gnN = 0;
      }
      if (n > gnN) {
        let g = '';
        for (let i = gnN + 1; i <= n; i++) g += `<div>${i}</div>`;
        gnums.insertAdjacentHTML('beforeend', g);
      } else while (gnums.childElementCount > n) gnums.lastElementChild.remove();
      gnN = n;
    }
    if (gnErr > 0 && gnums.children[gnErr - 1]) gnums.children[gnErr - 1].className = '';
    if (errLine > 0 && gnums.children[errLine - 1]) gnums.children[errLine - 1].className = 'err';
    gnErr = errLine;
  }
  dbgPaint();
  syncScroll();
}
function syncScroll() {
  hl.scrollTop = ta.scrollTop;
  hl.scrollLeft = ta.scrollLeft;
  gutter.scrollTop = ta.scrollTop;
}
ta.addEventListener('scroll', syncScroll);
// 휠 스크롤: 브라우저의 부드러운 스크롤 (미끄러짐) 없이 그 자리에서 바로 옮김 (마우스 · 터치패드 · 코드 칸과 로그)
function wheelNow(el) {
  el.addEventListener(
    'wheel',
    e => {
      if (e.ctrlKey || e.defaultPrevented) return;
      const k = e.deltaMode === 1 ? LH : e.deltaMode === 2 ? el.clientHeight : 1;
      let dx = e.deltaX * k,
        dy = e.deltaY * k;
      if (e.shiftKey && !dx) {
        dx = dy;
        dy = 0;
      }
      const t0 = el.scrollTop,
        l0 = el.scrollLeft;
      el.scrollTop = t0 + dy;
      el.scrollLeft = l0 + dx;
      if (el.scrollTop !== t0 || el.scrollLeft !== l0) e.preventDefault(); // 끝에 닿으면 바깥으로 넘김
    },
    { passive: false },
  );
}
wheelNow(ta);
wheelNow(pbody);
/* ----- 되돌리기 · 다시 하기: 파일마다 따로 (탭을 바꿔도 남음) ----- */
const hist = new Map();
let histMute = false,
  histT = 0;
function histOf(f) {
  let h = hist.get(f);
  if (!h) {
    h = { st: [{ v: files[f] || '', ss: 0, se: 0 }], i: 0, typing: false };
    hist.set(f, h);
  }
  return h;
}
function histRec() {
  // 내용이 바뀔 때마다 기록 · 빠르게 이어 친 글자는 한 번으로 묶음
  if (histMute || isDoc(active) || isImg(active) || !Object.hasOwn(files, active)) return;
  const h = histOf(active),
    v = ta.value,
    cur = h.st[h.i];
  if (cur.v === v) return;
  const now = performance.now(),
    st = { v, ss: ta.selectionStart, se: ta.selectionEnd };
  const small =
    Math.abs(v.length - cur.v.length) <= 2 &&
    !/\n/.test(v.slice(Math.min(ta.selectionStart, cur.ss), Math.max(ta.selectionStart, cur.ss)));
  if (h.i > 0 && h.i === h.st.length - 1 && h.typing && small && now - histT < 800) h.st[h.i] = st;
  else {
    h.st.length = h.i + 1;
    h.st.push(st);
    if (h.st.length > 200) h.st.shift();
    h.i = h.st.length - 1;
  }
  h.typing = small;
  histT = now;
  histUI();
}
function histSync(f) {
  // 파일을 열 때: 밖에서 바뀐 내용(불러오기 등)도 한 단계로
  if (isDoc(f) || isImg(f) || !Object.hasOwn(files, f)) {
    histUI();
    return;
  }
  const h = histOf(f);
  if (h.st[h.i].v !== files[f]) {
    h.st.length = h.i + 1;
    h.st.push({ v: files[f], ss: 0, se: 0 });
    h.i = h.st.length - 1;
    h.typing = false;
  }
  histUI();
}
function histGo(d) {
  if (ta.readOnly || isDoc(active) || isImg(active) || !Object.hasOwn(files, active)) return;
  const h = histOf(active),
    j = h.i + d;
  if (j < 0 || j >= h.st.length) return;
  h.i = j;
  h.typing = false;
  histT = 0;
  const st = h.st[j];
  histMute = true;
  try {
    ta.value = st.v;
    ta.setSelectionRange(Math.min(st.ss, st.v.length), Math.min(st.se, st.v.length));
    onInput();
  } finally {
    histMute = false;
  }
  if (typeof acClose === 'function') acClose();
  histUI();
}
const undo = () => histGo(-1),
  redo = () => histGo(1);
function histUI() {
  const u = document.getElementById('undo'),
    r = document.getElementById('redo');
  if (!u || !r) return;
  const h = active && hist.get(active),
    ok = !ta.readOnly && h;
  u.disabled = !(ok && h.i > 0);
  r.disabled = !(ok && h.i < h.st.length - 1);
}
/* ----- 다른 언어 파일의 문법 검사 (웹 판 · 고치다 멈추면) — 네이티브 jdh check 는 실제 검사기 (zig · node · python) 를 씀
 *   js = 브라우저 파서 (함수로 감싸 실행하지 않음 · import/export 가 있으면 짝만) · json = JSON.parse · C · C++ · C# · Python = 괄호 · 따옴표 짝 (jdh.c 의 brCheck 와 같은 규칙) */
function brCheck(t, lang) {
  // lang 'c' | 'p' → {line,msg} | null
  const st = [];
  let ln = 1;
  for (let i = 0; i < t.length; i++) {
    const c = t[i];
    if (c === '\n') {
      ln++;
      continue;
    }
    if (lang === 'c' && c === '/' && t[i + 1] === '/') {
      while (i + 1 < t.length && t[i + 1] !== '\n') i++;
      continue;
    }
    if (lang === 'c' && c === '/' && t[i + 1] === '*') {
      const l0 = ln;
      i += 2;
      while (i < t.length && !(t[i] === '*' && t[i + 1] === '/')) {
        if (t[i] === '\n') ln++;
        i++;
      }
      if (i >= t.length) return { line: l0, msg: '여러 줄 주석이 닫히지 않았습니다' };
      i++;
      continue;
    }
    if (lang === 'p' && c === '#') {
      while (i + 1 < t.length && t[i + 1] !== '\n') i++;
      continue;
    }
    if (lang === 'p' && (c === "'" || c === '"') && t[i + 1] === c && t[i + 2] === c) {
      const l0 = ln;
      i += 3;
      while (i < t.length && !(t[i] === c && t[i + 1] === c && t[i + 2] === c)) {
        if (t[i] === '\n') ln++;
        i++;
      }
      if (i >= t.length) return { line: l0, msg: c + c + c + ' 문자열이 닫히지 않았습니다' };
      i += 2;
      continue;
    }
    if (c === '"' || c === "'" || (c === '`' && lang === 'c')) {
      const l0 = ln;
      i++;
      while (i < t.length && t[i] !== c) {
        if (t[i] === '\\' && i + 1 < t.length) i++;
        else if (t[i] === '\n') {
          if (c !== '`') return { line: l0, msg: c + ' 문자열이 그 줄에서 닫히지 않았습니다' };
          ln++;
        }
        i++;
      }
      if (i >= t.length) return { line: l0, msg: c + ' 문자열이 닫히지 않았습니다' };
      continue;
    }
    if (c === '(' || c === '[' || c === '{') {
      st.push([c, ln]);
      continue;
    }
    if (c === ')' || c === ']' || c === '}') {
      const want = c === ')' ? '(' : c === ']' ? '[' : '{';
      if (!st.length) return { line: ln, msg: `'${c}' 에 맞는 여는 괄호가 없습니다` };
      const [o, ol] = st.pop();
      if (o !== want) return { line: ln, msg: `'${c}' 가 ${ol} 줄의 '${o}' 와 짝이 맞지 않습니다` };
    }
  }
  if (st.length) {
    const [o, ol] = st[st.length - 1];
    return { line: ol, msg: `'${o}' 가 닫히지 않았습니다` };
  }
  return null;
}
function jsSyntax(src) {
  // 브라우저의 JS 파서로 읽기만 함 (함수를 만들기만 하고 부르지 않음 — 코드가 실행되지 않음)
  if (/^\s*(import|export)\b/m.test(src)) return brCheck(src, 'c');
  const AF = Object.getPrototypeOf(async function () {}).constructor,
    body = src.replace(/^#!.*/, '');
  const bad = t => {
    try {
      new AF(t);
      return null;
    } catch (e) {
      return e instanceof SyntaxError ? String(e.message || 'SyntaxError') : null;
    }
  };
  const msg = bad(body);
  if (!msg) return null;
  // 줄: 앞에서부터 늘려 가며 처음으로 '끝나지 않음' 이 아닌 오류가 나는 줄 (괄호 짝이 먼저 알면 그 줄) — 3000줄까지
  const b = brCheck(body, 'c');
  if (b) return { line: b.line, msg: 'SyntaxError: ' + msg };
  const L = body.split('\n'),
    open = m => /end of input|Unterminated|missing \) after|Unexpected end/i.test(m);
  let line = L.length;
  if (L.length <= 3000)
    for (let k = 1; k <= L.length; k++) {
      const m = bad(L.slice(0, k).join('\n'));
      if (m && !open(m)) {
        line = k;
        break;
      }
    }
  return { line, msg: 'SyntaxError: ' + msg };
}
