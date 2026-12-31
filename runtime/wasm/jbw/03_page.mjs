// ---------- 화면 · 입력 · 글자 모양 ----------
const FONT = px =>
  `600 ${px}px system-ui,-apple-system,"Apple SD Gothic Neo","Noto Sans KR","Malgun Gothic",sans-serif`; // 웹 판 TEXT_FONT 와 같음
const KEYS = {
  Space: 32,
  Enter: 13,
  NumpadEnter: (1 << 30) | 88,
  Escape: 27,
  Backspace: 8,
  Tab: 9,
  Delete: 127,
  CapsLock: (1 << 30) | 57,
  Insert: (1 << 30) | 73,
  Home: (1 << 30) | 74,
  PageUp: (1 << 30) | 75,
  End: (1 << 30) | 77,
  PageDown: (1 << 30) | 78,
  ArrowRight: (1 << 30) | 79,
  ArrowLeft: (1 << 30) | 80,
  ArrowDown: (1 << 30) | 81,
  ArrowUp: (1 << 30) | 82,
  ControlLeft: (1 << 30) | 224,
  ShiftLeft: (1 << 30) | 225,
  AltLeft: (1 << 30) | 226,
  MetaLeft: (1 << 30) | 227,
  ControlRight: (1 << 30) | 228,
  ShiftRight: (1 << 30) | 229,
  AltRight: (1 << 30) | 230,
  MetaRight: (1 << 30) | 231,
  Comma: 44,
  Period: 46,
  Slash: 47,
  Semicolon: 59,
  Quote: 39,
  BracketLeft: 91,
  BracketRight: 93,
  Backslash: 92,
  Minus: 45,
  Equal: 61,
  Backquote: 96,
};
function keySym(code) {
  if (code in KEYS) return KEYS[code];
  let m = /^Key([A-Z])$/.exec(code);
  if (m) return m[1].toLowerCase().charCodeAt(0);
  m = /^(?:Digit|Numpad)([0-9])$/.exec(code);
  if (m) return 48 + +m[1];
  m = /^F([0-9]+)$/.exec(code);
  if (m && +m[1] >= 1 && +m[1] <= 12) return (1 << 30) | (57 + +m[1]);
  return 0;
}
// PageJaw (page.c) — 위에서 아래로 쌓는 스크롤 페이지를 진짜 HTML 요소로 (글 고르기 · 복사 · 브라우저 스크롤)
//   JSON = [[배경, 글자색, 제목, scrollTo id, scrollTo 차례], [종류, id, 글, 주소, 색, 너비, 높이], ...] · 종류 0 제목 1 글 2 그림 3 링크 4 단추 5 빈칸 6 게임 칸
//   게임 칸 (addCanvas) = io.canvas 를 그 자리로 옮김 (크기 = CSS px · 그림 크기는 measure 가 따라감) · 칸이 없으면 게임 화면을 숨김
function makePage(io, files, click, view) {
  const doc = typeof document !== 'undefined' ? document : null,
    cv = io.canvas || null;
  let root = null,
    col = null,
    lastScroll = 0;
  const els = new Map(),
    urls = new Map();
  const MIME = {
    png: 'image/png',
    jpg: 'image/jpeg',
    jpeg: 'image/jpeg',
    gif: 'image/gif',
    webp: 'image/webp',
    bmp: 'image/bmp',
    svg: 'image/svg+xml',
  };
  const imgUrl = u => {
    if (/^(https?:|data:|blob:)/i.test(u)) return u;
    const k = u.replace(/\\/g, '/').replace(/^\.\//, '');
    if (urls.has(k)) return urls.get(k);
    const b = files.get(k);
    if (!b) return '';
    const r = URL.createObjectURL(
      new Blob([b], { type: MIME[(k.split('.').pop() || '').toLowerCase()] || 'application/octet-stream' }),
    );
    urls.set(k, r);
    return r;
  };
  function setup() {
    const h = doc.documentElement,
      b = doc.body;
    for (const e of [h, b]) {
      e.style.overflow = 'auto';
      e.style.height = 'auto';
      e.style.touchAction = 'auto';
      e.style.userSelect = 'text';
      e.style.webkitUserSelect = 'text';
    }
    root = doc.createElement('div');
    root.id = 'jbpage';
    root.style.cssText =
      'min-height:100vh;box-sizing:border-box;padding:24px 24px 64px;font:17px/27px system-ui,-apple-system,"Segoe UI","Malgun Gothic",sans-serif;';
    col = doc.createElement('div');
    col.style.cssText = 'max-width:720px;margin:0 auto;';
    root.appendChild(col);
    b.insertBefore(root, b.firstChild);
    // pj.viewingX · viewingY = 지금 보는 자리 (처음 0, 0 · 한 화면 = 창 너비 · 높이 = 1) · pcdX · pcdY = 같은 자리를 페이지 px (정수)
    const win = doc.defaultView,
      sv = () =>
        view(
          win.scrollX / Math.max(1, win.innerWidth),
          win.scrollY / Math.max(1, win.innerHeight),
          Math.round(win.scrollX),
          Math.round(win.scrollY),
        ); // pcdX · pcdY = 페이지 px
    win.addEventListener('scroll', sv, { passive: true });
    win.addEventListener('resize', sv);
    sv();
  }
  function make(k, it) {
    let e;
    if (k === 0) {
      e = doc.createElement('h1');
      e.style.cssText = 'font-size:32px;line-height:44px;font-weight:700;margin:0 0 14px;overflow-wrap:anywhere;';
    } else if (k === 1) {
      e = doc.createElement('p');
      e.style.cssText = 'margin:0 0 14px;white-space:pre-wrap;overflow-wrap:anywhere;';
    } else if (k === 2) {
      e = doc.createElement('img');
      e.style.cssText = 'display:block;max-width:100%;height:auto;margin:0 0 14px;';
      e.alt = '';
    } else if (k === 3) {
      e = doc.createElement('a');
      e.target = '_blank';
      e.rel = 'noopener';
      e.style.cssText = 'display:block;margin:0 0 14px;text-decoration:underline;overflow-wrap:anywhere;';
    } else if (k === 4) {
      e = doc.createElement('button');
      e.type = 'button';
      e.style.cssText =
        'display:block;height:40px;padding:0 18px;margin:0 0 14px;border:0;border-radius:6px;color:#fff;font:600 16px system-ui,-apple-system,"Segoe UI","Malgun Gothic",sans-serif;cursor:pointer;max-width:100%;';
      e.addEventListener('click', () => click(e.dataset.id));
    } else if (k === 5) {
      e = doc.createElement('div');
    } else if (k === 6) {
      e = doc.createElement('div');
      e.style.cssText = 'margin:0 auto 14px;max-width:100%;';
      if (cv) {
        cv.hidden = false;
        cv.style.cssText = 'display:block;position:static;width:100%;height:100%;outline:none;touch-action:none;';
        e.appendChild(cv);
      }
    }
    e.dataset.kind = k;
    return e;
  }
  return {
    set(json) {
      if (!doc || !doc.body) return;
      let a;
      try {
        a = JSON.parse(json);
      } catch (e) {
        return;
      }
      const [hd, ...items] = a;
      if (!root) setup();
      doc.body.style.background = hd[0];
      root.style.background = hd[0];
      root.style.color = hd[1];
      if (hd[2]) doc.title = hd[2];
      const keep = new Set();
      let hasCv = false;
      items.forEach((it, i) => {
        const [k, id, text, url, color, w, h] = it,
          key = id || '#' + i;
        keep.add(key);
        let e = els.get(key);
        if (!e || +e.dataset.kind !== k) {
          e?.remove();
          e = make(k, it);
          els.set(key, e);
        }
        e.dataset.id = id;
        if (k === 0 || k === 1) {
          e.textContent = text;
          e.style.color = color || '';
        } else if (k === 2) {
          const s = imgUrl(url);
          if (e.getAttribute('src') !== s) e.src = s;
          e.style.width = w > 0 ? w + 'px' : '';
        } else if (k === 3) {
          e.textContent = text;
          e.href = url;
          e.style.color = color || '#0969da';
        } else if (k === 4) {
          e.textContent = text;
          e.style.background = color || '#2f81f7';
        } else if (k === 5) e.style.height = h + 'px';
        else if (k === 6) {
          hasCv = true;
          e.style.width = w + 'px';
          e.style.aspectRatio = w + ' / ' + h;
        }
        col.appendChild(e); // 차례대로 (이미 있으면 옮김)
      });
      for (const [key, e] of els)
        if (!keep.has(key)) {
          if (cv && e.contains(cv)) {
            cv.style.display = 'none';
            doc.body.appendChild(cv);
          }
          e.remove();
          els.delete(key);
        }
      if (cv && !hasCv) cv.style.display = 'none';
      if (hd[4] !== lastScroll) {
        lastScroll = hd[4];
        const t = els.get(hd[3]);
        if (t) t.scrollIntoView({ behavior: 'smooth', block: 'start' });
      }
    },
  };
}
