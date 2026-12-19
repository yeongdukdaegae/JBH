/* Snacks Found. 사이드 메뉴 — 맨 위 막대의 재단 로고 왼쪽 ☰ 단추 · 누르면 왼쪽에서 칸이 나옴
 *   모든 페이지가 <script src="(뿌리)/menu.js"> 로 씀 (i18n.js 보다 먼저 — 문구는 i18n.js 가 data-t 로 채움)
 *   메뉴 항목은 아래 ITEMS 에 (주소는 사이트 뿌리 기준)
 */
(() => {
  const root = new URL('./', document.currentScript.src);
  /* JawBreaker 아래 항목 — Main = JawBreaker 소개 페이지 */
  const GROUP = ['common.jawbreaker', 'JawBreaker'];
  const ITEMS = [
    ['jawbreaker/', 'common.menuMain', 'Main'],
    ['extensions/', 'common.extensions', 'Extensions'],
    ['bug/', 'common.bugReport', 'Bug Report'],
  ];

  const css = `
.menubtn{flex:none;width:34px;height:34px;margin-right:-8px;display:grid;place-items:center;background:none;border:1px solid transparent;color:var(--text);cursor:pointer;padding:0}
.menubtn:hover{background:var(--panel2);border-color:var(--line)}
.menubtn:focus-visible{outline:2px solid var(--jaw);outline-offset:2px}
.menubtn svg{width:18px;height:18px}
.drawer-veil{position:fixed;inset:0;z-index:40;background:rgba(0,0,0,.45);opacity:0;pointer-events:none;transition:opacity .18s}
.drawer{position:fixed;top:0;left:0;bottom:0;z-index:41;width:260px;max-width:82vw;background:var(--panel);border-right:1px solid var(--line);transform:translateX(-100%);transition:transform .18s ease-out;display:flex;flex-direction:column}
.drawer-open .drawer{transform:none}
.drawer-open .drawer-veil{opacity:1;pointer-events:auto}
.drawer .dhead{height:52px;display:flex;align-items:center;gap:10px;padding:0 12px;border-bottom:1px solid var(--line);font-weight:700;color:var(--strong)}
.drawer .dhead button{margin-left:auto}
.drawer nav{display:flex;flex-direction:column;padding:8px 0}
.drawer .group{display:flex;align-items:center;gap:8px;padding:12px 18px 6px;font-size:12px;font-weight:600;color:var(--dim)}
.drawer .group svg{width:16px;height:16px}
.drawer .dhead a{color:inherit;text-decoration:none}
.drawer nav a{display:block;padding:10px 18px 10px 42px;color:var(--text);text-decoration:none;font-size:15px;border-left:3px solid transparent}
.drawer nav a:hover{background:var(--panel2)}
.drawer nav a[aria-current="page"]{background:var(--sel);border-left-color:var(--jaw);color:var(--strong);font-weight:600}
@media (prefers-reduced-motion: reduce){.drawer,.drawer-veil{transition:none}}
`;
  const st = document.createElement('style'); st.textContent = css; document.head.appendChild(st);

  const ICON_MENU = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M3 6h18M3 12h18M3 18h18" stroke="currentColor" stroke-width="2" fill="none"/></svg>';
  const ICON_X = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M5 5l14 14M19 5L5 19" stroke="currentColor" stroke-width="2" fill="none"/></svg>';

  const here = location.pathname.replace(/index\.html$/, '');
  const links = ITEMS.map(([path, key, text]) => {
    const u = new URL(path, root);
    const cur = u.pathname === here ? ' aria-current="page"' : '';
    return `<a href="${u.href}"${cur} data-t="${key}">${text}</a>`;
  }).join('');

  const veil = document.createElement('div'); veil.className = 'drawer-veil';
  const drawer = document.createElement('aside'); drawer.className = 'drawer'; drawer.id = 'site-drawer';
  drawer.setAttribute('aria-hidden', 'true');
  const JAW = '<svg viewBox="0 0 256 256" aria-hidden="true"><rect width="256" height="256" rx="56" fill="#000"/><circle cx="128" cy="128" r="96.8" fill="none" stroke="#255ff5" stroke-width="34.4"/><circle cx="185" cy="48.2" r="16.9" fill="#fff"/></svg>';
  drawer.innerHTML = `<div class="dhead"><a href="${root.href}" data-t="common.brand">Snacks Found.</a><button type="button" class="menubtn" data-t-attr="aria-label:common.menuClose" aria-label="Close menu">${ICON_X}</button></div><nav aria-label="JawBreaker"><div class="group">${JAW}<span data-t="${GROUP[0]}">${GROUP[1]}</span></div>${links}</nav>`;
  document.body.append(veil, drawer);

  const btn = document.createElement('button');
  btn.type = 'button'; btn.className = 'menubtn';
  btn.setAttribute('aria-controls', 'site-drawer'); btn.setAttribute('aria-expanded', 'false');
  btn.setAttribute('aria-label', 'Menu'); btn.dataset.tAttr = 'aria-label:common.menu';
  btn.innerHTML = ICON_MENU;
  const bar = document.querySelector('header .in');
  if (bar) bar.insertBefore(btn, bar.firstChild);

  const set = open => {
    document.documentElement.classList.toggle('drawer-open', open);
    btn.setAttribute('aria-expanded', String(open));
    drawer.setAttribute('aria-hidden', String(!open));
    if (open) drawer.querySelector('nav a').focus(); else btn.focus();
  };
  btn.addEventListener('click', () => set(true));
  drawer.querySelector('.dhead button').addEventListener('click', () => set(false));
  veil.addEventListener('click', () => set(false));
  addEventListener('keydown', e => { if (e.key === 'Escape' && document.documentElement.classList.contains('drawer-open')) set(false); });
})();
