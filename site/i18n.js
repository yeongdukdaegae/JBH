/* Snacks Found. 문구 — site/lang/<언어>.json 을 읽어 페이지에 넣음
 *   data-t="키"          글자만 (textContent)
 *   data-t-html="키"     <b> · <code> · <br> · <a> 를 쓰는 문구 (innerHTML · 키 이름이 _html 로 끝남)
 *   data-t-attr="속성:키;속성:키"   aria-label · content 등
 *   키는 점으로 이음 (jawbreaker.why.items.0.title) · {n} {v} 는 페이지가 채움
 *   언어 고르기: 주소의 ?lang=ko → 지난번 고른 것 → 브라우저 언어 → en
 *   JSON 을 못 읽으면 (파일로 직접 연 경우 등) HTML 안의 영어가 그대로 보임
 */
(() => {
  const LANGS = ['en'];   // ← 언어를 더하면 여기에 코드 추가 (lang/<코드>.json)
  const base = new URL('lang/', document.currentScript.src);

  const want = [];
  const q = new URLSearchParams(location.search).get('lang');
  if (q) want.push(q);
  try { const s = localStorage.getItem('snacks-lang'); if (s) want.push(s); } catch (e) {}
  for (const l of navigator.languages || [navigator.language || '']) want.push(l, l.split('-')[0]);
  const lang = want.map(l => (l || '').toLowerCase()).find(l => LANGS.includes(l)) || 'en';
  if (q && LANGS.includes(q)) try { localStorage.setItem('snacks-lang', q); } catch (e) {}

  let dict = null;
  const get = k => k.split('.').reduce((o, p) => (o == null ? o : o[p]), dict);
  const fill = (v, vars) => vars ? v.replace(/\{(\w+)\}/g, (m, n) => (n in vars ? vars[n] : m)) : v;

  /* T('키', {n: 3}, '없을 때 쓸 영어') — 스크립트가 만드는 글자에 씀 */
  function T(k, vars, fallback){
    const v = dict && get(k);
    return fill(typeof v === 'string' ? v : (fallback != null ? fallback : k), vars);
  }

  function apply(root){
    if (!dict) return;
    root = root || document;
    root.querySelectorAll('[data-t]').forEach(el => { const v = get(el.dataset.t); if (typeof v === 'string') el.textContent = v; });
    root.querySelectorAll('[data-t-html]').forEach(el => { const v = get(el.dataset.tHtml); if (typeof v === 'string') el.innerHTML = v; });
    root.querySelectorAll('[data-t-attr]').forEach(el => el.dataset.tAttr.split(';').forEach(pair => {
      const [attr, key] = pair.split(':').map(x => x.trim()); const v = get(key);
      if (attr && typeof v === 'string') el.setAttribute(attr, v);
    }));
  }

  const ready = fetch(new URL(lang + '.json', base))
    .then(r => (r.ok ? r.json() : Promise.reject(r.status)))
    .then(j => { dict = j; document.documentElement.lang = lang; apply(); })
    .catch(() => {});

  window.i18n = { lang, ready, T, apply };
})();
