// 지금 언어의 [한국어, 번역] 목록
function i18nPairs() {
  const x = I18N_X[LANG];
  return x ? I18N_EN.map((p, i) => [p[0], x[i] || p[1]]) : I18N_EN;
}
// 정확히 같은 문장은 Map 으로, {} 가 있는 문장은 정규식으로 (그 언어를 처음 쓸 때 한 번만 만듦 · 언어를 바꾸면 다시)
let I18N_EXACT = null,
  I18N_PAT = null;
function i18nBuild() {
  I18N_EXACT = new Map();
  I18N_PAT = [];
  for (const [ko, en] of i18nPairs()) {
    if (!ko.includes('{}')) {
      I18N_EXACT.set(ko, en);
      continue;
    }
    const re = new RegExp(
      '^' +
        ko
          .split('{}')
          .map(x => x.replace(/[.*+?^$()|[\]\\]/g, '\\$&'))
          .join('([\\s\\S]*?)') +
        '$',
    );
    I18N_PAT.push([re, en, ko.length]);
  }
  I18N_PAT.sort((a, b) => b[2] - a[2]); // 긴(구체적인) 문장부터 맞춰 봄
}
const HAS_KO = /[가-힣]/;
function tr(s, depth) {
  if (LANG === 'ko' || !s || !HAS_KO.test(s)) return s;
  if (!I18N_EXACT) i18nBuild();
  depth = depth || 0;
  const t = s.trim();
  if (t !== s) {
    const a = s.slice(0, s.indexOf(t)),
      b = s.slice(s.indexOf(t) + t.length);
    return a + tr(t, depth) + b;
  }
  const ex = I18N_EXACT.get(s);
  if (ex !== undefined) return ex;
  if (depth > 4) return s;
  if (s.includes('\n'))
    return s
      .split('\n')
      .map(x => tr(x, depth + 1))
      .join('\n');
  // "✖ main.jb:3  메시지" 처럼 앞에 위치가 붙은 경우 — 위치는 두고 메시지만
  const loc = /^(✖ )?(\S+:\d+  +)([\s\S]+)$/.exec(s);
  if (loc) return (loc[1] || '') + loc[2] + tr(loc[3], depth + 1);
  for (const [re, en] of I18N_PAT) {
    const m = re.exec(s);
    if (m) return en.replace(/\{(\d)\}/g, (_, k) => tr(m[+k] || '', depth + 1));
  }
  return s;
}
// 화면 반영: 한국어 원문을 기억해 두고 바꿈 (다시 한국어로 돌아올 때 되돌림)
const I18N_SKIP = '#hl,#ta,#gnums,#cview,.ln.out,.ac-lb,[data-noi18n]';
const koText = new WeakMap(),
  koAttr = new WeakMap();
function trAttrs(n, back) {
  // back: 한국어 원문으로 되돌림
  for (const a of ['title', 'placeholder']) {
    const v = n.getAttribute(a);
    if (!v) continue;
    let m = koAttr.get(n);
    if (back) {
      if (m && m[a] && m[a].en === v) n.setAttribute(a, m[a].ko);
      continue;
    }
    if (!HAS_KO.test(v)) continue;
    const e = tr(v);
    if (e !== v) {
      if (!m) koAttr.set(n, (m = {}));
      m[a] = { ko: v, en: e };
      n.setAttribute(a, e);
    }
  }
}
function trNode(n, back) {
  if (n.nodeType === 3) {
    const p = n.parentElement;
    if (!p || p.closest(I18N_SKIP) || p.closest('style,script,template')) return;
    const v = n.nodeValue;
    if (back) {
      const o = koText.get(n);
      if (o !== undefined && o.en === v) n.nodeValue = o.ko;
      return;
    }
    if (!HAS_KO.test(v)) return;
    const e = tr(v);
    if (e !== v) {
      koText.set(n, { ko: v, en: e });
      n.nodeValue = e;
    }
    return;
  }
  if (n.nodeType !== 1 || n.closest(I18N_SKIP) || /^(STYLE|SCRIPT|TEMPLATE|TEXTAREA)$/.test(n.tagName)) return;
  trAttrs(n, back);
  for (const c of n.childNodes) trNode(c, back);
}
let i18nObs = null;
function applyLang() {
  document.documentElement.lang = LANG;
  if (i18nObs) i18nObs.disconnect();
  trNode(document.body, true); // 먼저 한국어 원문으로 되돌린 뒤 지금 언어로 (다른 언어 → 다른 언어도 됨)
  if (LANG !== 'ko') {
    trNode(document.body);
    if (!i18nObs) {
      i18nObs = new MutationObserver(ms => {
        for (const m of ms) {
          if (m.type === 'childList') for (const n of m.addedNodes) trNode(n);
          else if (m.type === 'characterData') trNode(m.target);
          else if (m.type === 'attributes' && !m.target.closest(I18N_SKIP)) trAttrs(m.target);
        }
      });
    }
    i18nObs.observe(document.body, {
      subtree: true,
      childList: true,
      characterData: true,
      attributes: true,
      attributeFilter: ['title', 'placeholder'],
    });
  } // 한국어일 때는 감시하지 않음 (부담 0)
  if (typeof active !== 'undefined' && isDoc(active) && projectOpen) openFile(active); // 설명서를 그 언어로 다시 열기
}
function setLang(l) {
  if (!isLang(l) || l === LANG) return;
  LANG = l;
  try {
    localStorage.setItem(LSL, l);
  } catch (e) {}
  I18N_EXACT = I18N_PAT = null; // 사전은 그 언어로 다시 만듦
  applyLang();
}
/* ===================== 설정 (☰ → 설정): 언어 · 램 한도 · UI ===================== */
const JB_VER = '1.9.3';
const LSU = 'jawbreaker.ui',
  LSM = 'jawbreaker.ram';
// 램 한도: 게임 실행 중 풀어 둔 이미지 · 소리 · 글자 그림이 쓰는 램의 상한 (JBMEM) — 넘으면 오래 안 쓴 것부터 비움
//   'auto' 또는 MB (128 ~ 8192 · 네이티브 JawBreaker Dev. 와 같음 · 예전의 '0' = 무제한 → 8192)
const RAM_MIN = 128,
  RAM_MAX = 8192;
const ramClamp = v => Math.min(RAM_MAX, Math.max(RAM_MIN, Math.round(+v) || RAM_MIN));
function ramGet() {
  try {
    const v = localStorage.getItem(LSM);
    if (v === '0') return RAM_MAX;
    if (v && /^\d+$/.test(v)) return ramClamp(v);
  } catch (e) {}
  return 'auto';
}
function ramCfg() {
  return ramGet();
} // JBMEM.set 에 넘기는 값 ('auto' · MB 수)
function ramSet(v) {
  v = v === 'auto' ? 'auto' : ramClamp(v);
  try {
    v === 'auto' ? localStorage.removeItem(LSM) : localStorage.setItem(LSM, String(v));
  } catch (e) {}
  JBMEM.set(v); // 실행 중이어도 바로 적용
}
// 테마: 기본 (회색) · 다크 · 라이트 — 편집기 화면만 (게임 화면은 그대로)
const THEMES = [
  ['base', '기본'],
  ['dark', '다크'],
  ['light', '라이트'],
];
function uiGet() {
  const u = document.documentElement.dataset.ui;
  return u === 'dark' || u === 'light' ? u : 'base';
}
function uiSet(v) {
  if (v === 'dark' || v === 'light') document.documentElement.dataset.ui = v;
  else delete document.documentElement.dataset.ui;
  try {
    v === 'dark' || v === 'light' ? localStorage.setItem(LSU, v) : localStorage.removeItem(LSU);
  } catch (e) {}
}
/* 패치 노트 (0.8.9 부터 · 버전마다 위에 덧붙임) — 설정 창 맨 아래 · 네이티브 JawBreaker Dev. 는 gen_native 가 뽑은 editor/native/patchnotes-<언어>.txt */
