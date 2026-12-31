/* ----- DisPlayer 화면 ----- */
/*DISUI-START*/
const disUI = (() => {
  const el = $('#display'),
    area = $('#disarea'),
    cv = $('#discv');
  let last = [0, 0],
    objs = [],
    rq = 0,
    ticker = null,
    tickLast = 0,
    showCol = false;
  // can.ScreenClicked: 화면을 누르고 있는 동안 1 · 아주 짧게 눌러도 1 프레임은 1 (프레임마다 확인해도 놓치지 않게)
  // 누르기 기록은 단추마다 따로: [0] 왼쪽 · 터치 · 펜 · [1] 오른쪽 (지금 처리하는 단추는 [pB(e)])
  const pDown = [0, 0],
    tapF = [-9, -9];
  let mx = 0,
    my = 0,
    mIn = false; // mIn: 포인터가 화면 위에 있음 (터치는 누르는 동안) · tapF: 마지막으로 누른 프레임
  // 화면 프레임 번호 — 짧게 누른 것도 최소 1 프레임은 보이게 (누른 프레임 · 그 다음 프레임까지 1)
  let fN = 0;
  {
    const fl = () => {
      fN++;
      requestAnimationFrame(fl);
    };
    requestAnimationFrame(fl);
  }
  area.style.touchAction = 'none';
  const logoEl = $('#dislogo');
  let bgNow = null;
  // 캔버스: 불투명 · 컨텍스트는 한 번만 얻음 (해상도는 화면 그대로)
  const RES = () => devicePixelRatio || 1;
  let ctx2 = null;
  const C2 = () => ctx2 || (ctx2 = cv.getContext('2d', { alpha: false }));
  // 화면 단위: 기본 = 화면 픽셀 (CSS px) 그대로 · dis.setResol(n) = 짧은 쪽이 n 단위 (0.9.1 전에는 늘 720) — 위치 · 크기 · 마우스 · displayX/Y 모두 이 단위
  let resol = 0;
  // 화면 위치 · 크기는 한 번 재서 기억 (크기가 바뀔 때만 다시 잼) — 포인터 이벤트 · 그리기마다 레이아웃을 다시 계산하지 않게 (버튼 입력 시 프레임 드롭)
  let geo = null;
  let pjOn = false,
    pjRoot = null,
    pjCol = null,
    pjLast = 0;
  const pjEls = new Map(),
    areaHome = [area.parentNode, area.nextSibling]; // (0.10.0a) PageJaw: 페이지 모드 (화면 영역 = addCanvas 칸)
  const geom = () => {
    if (!geo) {
      const r = area.getBoundingClientRect(),
        er = el.getBoundingClientRect(),
        w = area.clientWidth,
        h = area.clientHeight,
        m = Math.min(w, h);
      geo = pjOn
        ? { l: r.left, t: r.top, w, h, u: resol > 0 && m > 0 ? m / resol : 1, ox: 0, oy: 0, EW: w, EH: h }
        : {
            l: r.left,
            t: r.top,
            w,
            h,
            u: resol > 0 && m > 0 ? m / resol : 1,
            ox: r.left - er.left,
            oy: r.top - er.top,
            EW: el.clientWidth || w,
            EH: el.clientHeight || h,
          };
    }
    return geo;
  }; // ox · oy · EW · EH: 디스플레이 전체 (패딩 포함) 안에서 화면 영역의 위치 · 전체 크기
  if (typeof ResizeObserver === 'function')
    new ResizeObserver(() => {
      geo = null;
    }).observe(area);
  const UN = () => geom().u;
  const pMove = e => {
    const g = geom(),
      u = g.u;
    mx = (e.clientX - g.l - g.w / 2) / u;
    my = (g.h / 2 - (e.clientY - g.t)) / u;
  }; // 오브젝트와 같은 좌표
  area.addEventListener('pointermove', e => {
    mIn = true;
    pMove(e);
  });
  area.addEventListener('pointerenter', () => {
    mIn = true;
  });
  area.addEventListener('pointerleave', () => {
    mIn = false;
  });
  // 버튼 클릭: 누른 곳 · 뗀 곳 (최근 32개)
  const downAt = [new Map(), new Map()],
    clickLog = [[], []],
    ptrs = [new Map(), new Map()]; // ptrs: 누르고 있는 포인터(손가락) → 지금 위치 (여러 손가락 가능)
  const ptrXY = e => {
    const g = geom(),
      u = g.u;
    return [(e.clientX - g.l - g.w / 2) / u, (g.h / 2 - (e.clientY - g.t)) / u];
  };
  // 누른 포인터의 누름 · 움직임 · 뗌 기록 (최근 256개) — 버튼 밖으로 나간 순간을 뗀 것으로 보기 위해
  let pSeq = 0;
  const ptrLog = [[], []];
  const plog = (b, id, k, xy) => {
    ptrLog[b].push({ s: ++pSeq, id, k, x: xy[0], y: xy[1], t: performance.now() });
    if (ptrLog[b].length > 256) ptrLog[b].shift();
  };
  // can.Wheel (휠 · 터치패드 누적 · 한 칸 위 = +1 · Ctrl + 휠 = 터치패드 오므림 · 벌림 → 1.25 배당 1 칸 · Safari 는 gesture) · can.TouchCount · Touch1X … (손가락 · 닿은 차례) — C 엔진 render.c 와 같은 규칙
  let wheelSum = 0,
    gs = 1,
    gOn = 0;
  const fing = [];
  area.addEventListener(
    'wheel',
    e => {
      e.preventDefault();
      if (e.ctrlKey && gOn) return;
      wheelSum += e.ctrlKey
        ? -e.deltaY / 100 / Math.log(1.25)
        : -e.deltaY / (e.deltaMode === 1 ? 3 : e.deltaMode === 2 ? 0.1 : 100);
    },
    { passive: false },
  );
  area.addEventListener('gesturestart', e => {
    e.preventDefault();
    gs = 1;
    gOn = 1;
  });
  area.addEventListener('gestureend', () => {
    gOn = 0;
  });
  area.addEventListener('gesturechange', e => {
    e.preventDefault();
    if (e.scale > 0) {
      wheelSum += Math.log(e.scale / gs) / Math.log(1.25);
      gs = e.scale;
    }
  });
  area.addEventListener('pointerdown', e => {
    if (e.pointerType === 'touch' && !fing.includes(e.pointerId)) fing.push(e.pointerId);
  });
  const fingOff = e => {
    const i = fing.indexOf(e.pointerId);
    if (i >= 0) fing.splice(i, 1);
  };
  area.addEventListener('pointerup', fingOff);
  area.addEventListener('pointercancel', fingOff);
  const pB = e => (e.button === 2 ? 1 : e.button === 0 ? 0 : -1); // 가운데 단추 등은 쓰지 않음
  const pDn = e => {
    const b = pB(e);
    if (b < 0) return;
    mIn = true;
    pMove(e);
    pDown[b]++;
    tapF[b] = fN;
    downAt[b].set(e.pointerId, [mx, my, fN]);
    ptrs[b].set(e.pointerId, ptrXY(e));
    plog(b, e.pointerId, 'd', ptrXY(e));
    try {
      area.setPointerCapture(e.pointerId);
    } catch (_) {}
  };
  const pUp = e => {
    const b = pB(e);
    if (b < 0) return;
    if (ptrs[b].has(e.pointerId)) plog(b, e.pointerId, 'u', ptrXY(e));
    pDown[b] = Math.max(0, pDown[b] - 1);
    ptrs[b].delete(e.pointerId);
    const d = downAt[b].get(e.pointerId);
    downAt[b].delete(e.pointerId);
    if (!d) return;
    pMove(e);
    clickLog[b].push({ dx: d[0], dy: d[1], ux: mx, uy: my, t: performance.now(), f: fN, df: d[2] });
    if (clickLog[b].length > 32) clickLog[b].shift();
    if (!b && linkHits.length && Math.hypot(mx - d[0], my - d[1]) < 12) linkClick(e); // 글자 오브젝트의 링크 [[…]] 를 누름 → 브라우저로
  };
  area.addEventListener('pointerdown', pDn);
  area.addEventListener('pointermove', e => {
    // 한 단추를 누른 채 다른 단추를 누르거나 떼면 브라우저가 pointermove 로 알림 (e.button = 바뀐 단추)
    if (e.pointerType === 'mouse' && e.button >= 0) (e.buttons & (e.button === 2 ? 2 : e.button === 0 ? 1 : 0) ? pDn : pUp)(e);
    for (const b of [0, 1])
      if (ptrs[b].has(e.pointerId)) {
        const xy = ptrXY(e);
        ptrs[b].set(e.pointerId, xy);
        plog(b, e.pointerId, 'm', xy);
      }
  });
  area.addEventListener('pointerup', pUp);
  area.addEventListener('contextmenu', e => e.preventDefault()); // 우클릭 메뉴 대신 프로그램이 받음
  // 링크 누르기: 그릴 때 기억한 변환으로 캔버스 픽셀 → 글자 그림 픽셀 (돌린 글자도)
  let linkHits = [];
  const linkClick = e => {
    const g = geom(),
      R = RES(),
      P = new DOMPoint((e.clientX - g.l + g.ox) * R, (e.clientY - g.t + g.oy) * R);
    for (let i = linkHits.length - 1; i >= 0; i--) {
      const h = linkHits[i],
        w = h.m.inverse().transformPoint(P);
      let X, Y;
      if (h.rot) {
        const dx = w.x - h.px,
          dy = w.y - h.py,
          cs = Math.cos(h.rot),
          sn = Math.sin(h.rot);
        X = (dx * cs + dy * sn - h.x) * h.s;
        Y = (h.y - (-dx * sn + dy * cs)) * h.s;
      } else {
        X = (w.x - h.x) * h.s;
        Y = (h.y - w.y) * h.s;
      }
      for (const l of h.links)
        if (X >= l.x0 && X <= l.x1 && Y >= l.y0 && Y <= l.y1) {
          linkOpen(l.url);
          return;
        }
    }
  };
  area.addEventListener('pointercancel', e => {
    for (const b of [0, 1]) {
      const q = ptrs[b].get(e.pointerId);
      if (!q) continue;
      plog(b, e.pointerId, 'u', q);
      pDown[b] = Math.max(0, pDown[b] - 1);
      ptrs[b].delete(e.pointerId);
      downAt[b].delete(e.pointerId);
    }
  });
  // jaw.isKeyInput("키"): 누르고 있으면 1 · 짧게 눌러도 1 프레임은 1
  //   화면이 열려 있으면 모든 키 · 화면 없이 실행 중이면 편집기(글 쓰는 칸) 밖에서 누른 키만
  let keysLive = false;
  const editable = t => !!t && (t.tagName === 'TEXTAREA' || t.tagName === 'INPUT' || t.isContentEditable);
  const keyHeld = new Map(),
    keyTap = new Map();
  let keySet = new Set(); // keyHeld: 물리 키(code) → 이름들
  const keyRebuild = () => {
    keySet = new Set();
    for (const ns of keyHeld.values()) for (const n of ns) keySet.add(n);
  };
  function keyNames(e) {
    const o = new Set(),
      c = e.code || '';
    let m;
    if (e.key && e.key !== 'Unidentified' && e.key !== 'Process' && e.key !== 'Dead') o.add(keyCanon(e.key));
    if ((m = /^Key([A-Z])$/.exec(c))) o.add(m[1].toLowerCase());
    else if ((m = /^Digit(\d)$/.exec(c))) o.add(m[1]);
    else if (c) o.add(keyCanon(c));
    return [...o];
  }
  // Canvas 입력칸 (can.setInputBox) — 칸 위에 투명한 진짜 입력 요소 (커서 · 고르기 · 입력기 · 화면 키보드는 브라우저 그대로) · 칸 배경은 캔버스가 그림
  const INB = new Map(); // 오브젝트 → 요소
  function inbEl(o) {
    let x = INB.get(o);
    if (x && x.multi === (o.inb.mode === 'multi')) return x;
    if (x) x.el.remove();
    const b = o.inb,
      m = b.mode === 'multi',
      e = document.createElement(m ? 'textarea' : 'input');
    e.dataset.jbinb = '1';
    e.setAttribute('autocomplete', 'off');
    e.setAttribute('autocapitalize', 'off');
    e.spellcheck = false;
    e.style.cssText =
      'position:fixed;z-index:5;border:0;margin:0;outline:none;background:transparent;resize:none;overflow:hidden;box-sizing:border-box;';
    e.addEventListener('input', () => {
      const v = inbFix(o.inb, e.value);
      if (v !== e.value) {
        const k = e.selectionStart - (e.value.length - v.length);
        e.value = v;
        try {
          e.setSelectionRange(k, k);
        } catch (err) {}
      }
      o.inb.text = v;
    });
    e.addEventListener('focus', () => {
      for (const q of INB.keys()) if (q.inb) q.inb.foc = false;
      o.inb.foc = true;
    });
    e.addEventListener('blur', () => {
      o.inb.foc = false;
    });
    e.addEventListener('keydown', ev => {
      if (ev.key === 'Enter' && !ev.isComposing && (o.inb.mode !== 'multi' || ev.ctrlKey || ev.metaKey)) {
        ev.preventDefault();
        o.inb.text = e.value;
        o.inb.done = 1;
      } else if (ev.key === 'Escape') {
        ev.preventDefault();
        e.blur();
      } else if (ev.key === 'Tab') {
        ev.preventDefault();
        const L = [...INB.keys()]
          .filter(q => q.inb && INB.get(q).el.style.display !== 'none')
          .sort((a, b) => a.inb.ord - b.inb.ord);
        if (L.length) {
          const i = L.indexOf(o),
            n = L[(i + (ev.shiftKey ? L.length - 1 : 1)) % L.length];
          INB.get(n).el.focus();
        }
      } else if (o.inb.mode === 'password' && (ev.ctrlKey || ev.metaKey) && (ev.key === 'c' || ev.key === 'x'))
        ev.preventDefault();
    });
    document.body.appendChild(e);
    x = { el: e, multi: m, rev: -1 };
    INB.set(o, x);
    return x;
  }
  const inbFix = (b, t) => {
    t = t.replace(/\r/g, '');
    if (b.mode === 'number') t = t.replace(/[^0-9.\-]/g, '');
    else if (b.mode !== 'multi') t = t.replace(/[\n\t]/g, ' ');
    if (b.max > 0) t = [...t].slice(0, b.max).join('');
    return t;
  };
  function inbPlace(CX, CY, d) {
    const seen = new Set(),
      r = cv.getBoundingClientRect(),
      R = RES();
    for (const o of objs)
      if (o.inb && o.ui && o.kind === 'rect' && (o.alpha == null || o.alpha !== 0)) {
        const b = o.inb,
          x = inbEl(o),
          e = x.el;
        seen.add(o);
        const w = (Math.abs(o.scale.d[0]) * d) / R,
          h = (Math.abs(o.scale.d[1]) * d) / R,
          cx = r.left + (CX + o.pos.d[0] * d) / R,
          cy = r.top + (CY - o.pos.d[1] * d) / R;
        const sz =
          ((b.size ||
            (b.mode === 'multi' ? Math.min(Math.abs(o.scale.d[1]) * 0.5, 24) : Math.abs(o.scale.d[1]) * 0.5)) *
            d) /
          R;
        e.style.display = '';
        e.style.left = cx - w / 2 + 'px';
        e.style.top = cy - h / 2 + 'px';
        e.style.width = w + 'px';
        e.style.height = h + 'px';
        e.style.font = TEXT_FONT(sz / fontK().k);
        e.style.padding = b.mode === 'multi' ? `${sz * 0.35}px ${sz * 0.35}px` : `0 ${sz * 0.35}px`;
        e.style.color = b.tcol || (lum(o.color || '#fff') > 0.55 ? '#1b1b1b' : '#ffffff');
        if (x.rev !== b.rev) {
          x.rev = b.rev;
          if (e.tagName === 'INPUT') e.type = b.mode === 'password' ? 'password' : 'text';
          e.inputMode = b.mode === 'number' ? 'decimal' : 'text';
          if (b.max > 0) e.maxLength = b.max;
          else e.removeAttribute('maxlength');
          if (e.value !== b.text) e.value = b.text;
        }
        e.placeholder = b.ph || '';
        if (b.focReq) {
          if (b.focReq > 0) {
            e.focus({ preventScroll: true });
            const n = e.value.length;
            try {
              e.setSelectionRange(n, n);
            } catch (err) {}
          } else e.blur();
          b.focReq = 0;
        }
      }
    for (const [o, x] of INB)
      if (!seen.has(o)) {
        if (document.activeElement === x.el) x.el.blur();
        x.el.remove();
        INB.delete(o);
      }
  }
  window.addEventListener(
    'keydown',
    e => {
      if (e.target && e.target.dataset && e.target.dataset.jbinb) return; // 입력칸에 치는 동안 isKeyInput 은 0
      if (el.hidden && !(keysLive && !editable(e.target))) return;
      const ns = keyNames(e),
        now = performance.now();
      keyHeld.set(e.code || e.key, ns);
      if (!e.repeat) for (const n of ns) keyTap.set(n, fN);
      keyRebuild(); // 짧게 눌러도 1 프레임
      if (!el.hidden && !e.ctrlKey && !e.metaKey && !/^F\d+$/.test(e.key)) e.preventDefault(); // 화면이 떠 있는 동안 편집기 · 스크롤로 가지 않게
    },
    true,
  );
  window.addEventListener(
    'keyup',
    e => {
      if (keyHeld.delete(e.code || e.key)) keyRebuild();
    },
    true,
  );
  const keyClear = () => {
    keyHeld.clear();
    keyTap.clear();
    keySet = new Set();
  };
  window.addEventListener('blur', keyClear);
  const sizeEl = document.getElementById('dissize');
  let userFont = '',
    fontN = 0; // dis.setFont 으로 정한 글꼴 (없으면 기본 글꼴)
  const TEXT_FONT = size =>
    `600 ${size}px ${userFont ? `"${userFont}",` : ''}system-ui,-apple-system,"Apple SD Gothic Neo","Noto Sans KR",sans-serif`;
  const lum = h => {
    h = h.replace('#', '');
    if (h.length === 3) h = h.replace(/./g, '$&$&');
    const n = parseInt(h, 16);
    return (0.299 * ((n >> 16) & 255) + 0.587 * ((n >> 8) & 255) + 0.114 * (n & 255)) / 255;
  };
  const mctx = document.createElement('canvas').getContext('2d');
  // 글자 크기 = 실제 글자 높이 (화면 단위): 가장 높은 글자(H · 가) 윗끝 ~ 가장 낮은 글자(g · j · p · y) 아랫끝
  // → 글꼴마다 '글자 높이 / 글꼴 크기(em)' 비율 k 를 재서, 크기 / k 로 글꼴을 고름 · asc · desc = 높이 1 일 때 기준선 위 · 아래
  const fkCache = new Map();
  function fontK() {
    const key = userFont;
    let r = fkCache.get(key);
    if (r) return r;
    mctx.font = TEXT_FONT(100);
    const a = mctx.measureText('H가'),
      d = mctx.measureText('gjpy');
    const asc = a.actualBoundingBoxAscent || 72,
      desc = d.actualBoundingBoxDescent || 20,
      h = Math.max(1, asc + desc);
    r = { k: h / 100, asc: asc / h, desc: desc / h };
    fkCache.set(key, r);
    return r;
  }
  // 한 프레임: 움직임 계산(ticker) → 그리기. 움직이는 동안만 다음 프레임을 예약
  function frame(now) {
    rq = 0;
    if (ticker) {
      const dt = Math.min(0.1, Math.max(0, (now - tickLast) / 1000));
      tickLast = now; // 느린 기기에서도 실제 시간만큼 움직임 (0.1초까지)
      let keep = false;
      try {
        keep = ticker(dt);
      } catch (e) {
        keep = false;
      }
      if (keep === false) ticker = null;
    }
    paint();
    if (ticker) {
      rq = requestAnimationFrame(frame);
      rqT = frameT();
    }
  }
  function killTicker() {
    if (ticker) {
      const t = ticker;
      ticker = null;
      try {
        t(0, true);
      } catch (e) {}
    }
  }
  // 프레임 시각 (같은 화면 프레임 안에서는 같은 값)
  const frameT = () =>
    document.timeline && document.timeline.currentTime != null ? document.timeline.currentTime : -1;
  let paintedT = -2,
    paintN = 0,
    rqT = -3;
