  function peerMsg(P, line) {
    // {"t":"ret"|"err"|"ev", …} — 값은 JSON 규칙 (true/false → 1/0 · null → 0 · { } → [[이름, 값], …])
    let m;
    try {
      m = JSON.parse(line);
    } catch (e) {
      return;
    }
    if (!m || typeof m !== 'object') return;
    let v = 0;
    try {
      v = m.v === undefined ? 0 : jsonToJb(objPairs(m.v));
    } catch (e) {
      v = 0;
      m.bad = 1;
    } // { } → [[이름, 값], …]
    if (m.t === 'ret' || m.t === 'err') {
      const x = P.pend.get(m.id);
      if (!x) return;
      P.pend.delete(m.id);
      if (m.t === 'err') x.rej(String(m.msg || '오류'));
      else if (m.bad) x.rej('답에 { } (객체) 가 있습니다 — [ ] · 숫자 · 문자열 · true/false · null 만 씁니다');
      else x.res(v);
    } else if (m.t === 'ev' && typeof m.name === 'string' && !m.bad && P.q.length < 10000)
      P.q.push({ name: m.name, v });
    else if (m.t === 'pong' && typeof m.v === 'number') {
      const d = Math.round(performance.now()) - m.v;
      if (d >= 0 && d < 600000) P.rtt = d;
    } // zer.ping — 보낸 시각을 그대로 돌려받음
  }
  function peerPing(P) {
    if (P.st === 1 && P.send)
      try {
        P.send(`{"t":"ping","v":${Math.round(performance.now())}}`);
      } catch (e) {}
  }
  /* 저장 (Store) — store.c 와 같은 규칙 · 모음마다 브라우저 저장 공간의 한 칸: jawbreaker.store.<프로젝트 이름>.<모음> = [[["키", 값], …], [쌓인 값, …]] (JB 의 JSON 꼴)
   *   값은 JSON 으로 한 번 돌려서 넣음 (행렬 → 목록 · data → 16진수 글자 — EXE 와 같음) */
  const STORE_NS = 'jawbreaker.store.' + ((prog.proj && prog.proj.name) || '') + '.',
    storeCache = new Map();
  const storeNorm = v => jsonToJb(objPairs(JSON.parse(jbJson(v)))); // (0.10.1) 타입 ({ }) → [이름, 값] 짝
  function storeCol(nm, c) {
    if (!/^[A-Za-z0-9_-]{1,64}$/.test(nm))
      throw rt(`저장 모음 이름은 글자 · 숫자 · _ · - 로 64자까지입니다 (받은 값: "${nm}")`, c);
    let k = storeCache.get(nm);
    if (k) return k;
    k = { pairs: { items: [], comp: true }, items: { items: [], comp: true } };
    let t = null;
    try {
      t = localStorage.getItem(STORE_NS + nm);
    } catch (e) {}
    if (t !== null) {
      let v;
      try {
        v = jsonToJb(JSON.parse(t));
      } catch (e) {
        v = null;
      }
      if (!v || !v.items || v.items.length !== 2 || !v.items[0].items || !v.items[1].items)
        throw rt(`저장 파일이 깨졌습니다: data/${nm}.json — 고치거나 지운 뒤 다시 하십시오`, c);
      k.pairs = v.items[0];
      k.items = v.items[1];
    }
    storeCache.set(nm, k);
    return k;
  }
  function storeSave(nm, k, c) {
    try {
      localStorage.setItem(STORE_NS + nm, jbJson({ items: [k.pairs, k.items], comp: true }));
    } catch (e) {
      throw rt(`저장하지 못했습니다: data/${nm}.json (브라우저 저장 공간이 가득 찼거나 막힘)`, c);
    }
  }
  function storeAs(v, info, c) {
    // store.c 의 asType 과 같은 문구
    const ty = info.ty;
    if (isRec(ty)) {
      const r = recFrom(v, ty);
      if (r === null)
        throw rt(
          `저장된 값 ${jbJson(v)} 은(는) ${ty} 이(가) 아니라 변수 '${c.asName}' 에 넣을 수 없습니다 (필드 이름과 형식이 맞아야 함)`,
          c,
        );
      return r;
    } // (0.10.1)
    if (ty === 'compound') return typeof v === 'object' ? v : { items: [v], comp: true };
    if (ty === 'list') {
      if (typeof v !== 'object') return { items: [v] };
      if (v.items.some(x => typeof x === 'object'))
        throw rt(
          `저장된 값 ${jbJson(v)} 은(는) 안에 목록이 있어 list 변수에 넣을 수 없습니다 — compound 를 쓰십시오`,
          c,
        );
      return { items: v.items.slice() };
    }
    if (ty === 'string') {
      if (typeof v !== 'string')
        throw rt(`저장된 값 ${jbJson(v)} 은(는) 문자열이 아니라 string 변수 '${c.asName}' 에 넣을 수 없습니다`, c);
      return v;
    }
    if (typeof v !== 'number')
      throw rt(`저장된 값 ${jbJson(v)} 은(는) 숫자가 아니라 ${ty} 변수 '${c.asName}' 에 넣을 수 없습니다`, c);
    return ty === 'int' ? Math.trunc(v) | 0 : ty === 'bit' ? (v !== 0 ? 1 : 0) : v;
  }
  // ---- (0.10.0a) PageJaw — 페이지 모델 (EXE page.c 와 같은 규칙) · 그리기는 io.dis.page (진짜 HTML 요소) ----
  const PG = { items: [], bg: '#ffffff', fg: '#1f2328', title: '', scrollId: '', scrollSeq: 0 };
  const pjFind = id => PG.items.find(x => x.id === id) || null;
  function pjPush() {
    if (PG.items.some(x => x.k === 6)) disOn = true; // 게임 칸이 있으면 화면이 열린 것 (dis.displayX · Y = 칸 크기 · EXE 와 같음)
    if (io.dis && io.dis.page) {
      if (PG.items.length && !io.dis.isOpen()) io.dis.open();
      io.dis.page(
        PG,
        id => {
          const it = pjFind(id);
          if (it && it.k === 4) it.clicks++;
        },
        p => {
          const k = normPath(p);
          return prog.files[k] || '';
        },
      );
    }
  }
  function pjCall(n, c, env) {
    const A = c.args,
      S = i => String(ev(A[i], env));
    const add = (k, id) => {
      if (id !== null) {
        if (!id) throw rt('PageJaw 의 id 가 비었습니다', c);
        if (pjFind(id))
          throw rt(`PageJaw 에 이미 '${id}' 이(가) 있습니다 — 다른 id 를 쓰거나 setText 로 바꾸십시오`, c);
      }
      if (k === 6) {
        const o = PG.items.find(x => x.k === 6);
        if (o) throw rt(`게임 화면 칸 (addCanvas) 은 페이지에 하나만 둡니다 (이미 '${o.id}')`, c);
      }
      const it = { k, id: id || '', text: '', url: '', color: '', w: 0, h: 0, clicks: 0 };
      PG.items.push(it);
      return it;
    };
    const need = id => {
      const it = pjFind(id);
      if (!it) throw rt(`PageJaw 에 '${id}' 이(가) 없습니다`, c);
      return it;
    };
    switch (n) {
      case 'addTitle':
      case 'addText':
      case 'addButton': {
        const id = S(0),
          t = S(1);
        add(n === 'addTitle' ? 0 : n === 'addText' ? 1 : 4, id).text = t;
        break;
      }
      case 'addLink': {
        const id = S(0),
          t = S(1),
          u = S(2),
          it = add(3, id);
        it.text = t;
        it.url = u;
        break;
      }
      case 'addImage': {
        const id = S(0),
          u = S(1),
          w = +ev(A[2], env),
          it = add(2, id);
        it.url = u;
        it.w = w > 0 ? Math.floor(w) : 0;
        break;
      }
      case 'addSpace': {
        const h = +ev(A[0], env);
        add(5, null).h = Math.min(4000, h > 0 ? Math.floor(h) : 0);
        break;
      }
      case 'addCanvas': {
        const id = S(0),
          m = ev(A[1], env),
          d = (m && (m.d || (m.items && m.items.map(Number)))) || [],
          w = Math.floor(+d[0]),
          h = Math.floor(+d[1]);
        if (!(d.length >= 2)) throw rt('addCanvas 의 둘째 값은 [너비, 높이] 입니다', c);
        if (!(w >= 16 && h >= 16 && w <= 4096 && h <= 4096))
          throw rt(`addCanvas 크기는 16 ~ 4096 px 입니다 (받은 값: [${w}, ${h}])`, c);
        const it = add(6, id);
        it.w = w;
        it.h = h;
        break;
      }
      case 'setText': {
        const id = S(0),
          t = S(1);
        need(id).text = t;
        break;
      }
      case 'setColor': {
        const id = S(0),
          col = parseColor(ev(A[1], env), A[1]);
        need(id).color = col;
        break;
      }
      case 'removeItem': {
        const id = S(0),
          i = PG.items.findIndex(x => x.id === id);
        if (i >= 0) PG.items.splice(i, 1);
        break;
      }
      case 'clearPage':
        PG.items = [];
        break;
      case 'setPageTitle':
        PG.title = S(0);
        break;
      case 'setPageColor': {
        const b = parseColor(ev(A[0], env), A[0]),
          f = parseColor(ev(A[1], env), A[1]);
        PG.bg = b;
        PG.fg = f;
        break;
      }
      case 'scrollTo': {
        const id = S(0);
        need(id);
        PG.scrollId = id;
        PG.scrollSeq++;
        break;
      }
    }
    pjPush();
  }
  function storeCall(n, c, env) {
    const nm = String(ev(c.args[0], env)),
      k = storeCol(nm, c),
      at = key => k.pairs.items.findIndex(p => p.items[0] === key);
    switch (n) {
      case 'set': {
        const key = String(ev(c.args[1], env)),
          v = storeNorm(ev(c.args[2], env)),
          i = at(key);
        if (i >= 0) k.pairs.items[i].items[1] = v;
        else k.pairs.items.push({ items: [key, v], comp: true });
        storeSave(nm, k, c);
        return;
      }
      case 'get': {
        const i = at(String(ev(c.args[1], env))),
          ty = c.asInfo.ty;
        slotOf(c.asInfo, c.asName, env, c).v =
          i < 0
            ? ty === 'string'
              ? ''
              : ty === 'list'
                ? { items: [] }
                : ty === 'compound'
                  ? { items: [], comp: true }
                  : isRec(ty)
                    ? recNew(ty)
                    : 0
            : storeAs(deepCopy(k.pairs.items[i].items[1]), c.asInfo, c);
        return;
      }
      case 'remove': {
        const i = at(String(ev(c.args[1], env)));
        if (i >= 0) {
          k.pairs.items.splice(i, 1);
          storeSave(nm, k, c);
        }
        return;
      }
      case 'keys':
        slotOf(c.asInfo, c.asName, env, c).v = { items: k.pairs.items.map(p => p.items[0]), comp: true };
        return;
      case 'append':
        k.items.items.push(storeNorm(ev(c.args[1], env)));
        storeSave(nm, k, c);
        return;
      case 'items':
        slotOf(c.asInfo, c.asName, env, c).v = deepCopy(k.items);
        return;
      case 'clear':
        k.pairs = { items: [], comp: true };
        k.items = { items: [], comp: true };
        try {
          localStorage.removeItem(STORE_NS + nm);
        } catch (e) {}
        return;
      case 'keysRange':
      case 'itemsRange': {
        // 1 부터 · 음수 = 뒤에서 (-1 = 마지막) — store.c 의 rangeStart 와 같게
        const src = n === 'keysRange' ? k.pairs.items.map(p => p.items[0]) : k.items.items,
          s0 = Math.trunc(ev(c.args[1], env)),
          cnt = Math.trunc(ev(c.args[2], env));
        const st = storeStart(s0, src.length, c.args[1]);
        slotOf(c.asInfo, c.asName, env, c).v = {
          items: deepCopy({ items: src.slice(st, st + Math.max(0, cnt)) }).items,
          comp: true,
        };
        return;
      }
      case 'itemAt': {
        const a = Math.trunc(ev(c.args[1], env)),
          nn = k.items.items.length;
        if (a === 0) throw rt('번호는 1 부터입니다 (뒤에서 세려면 -1 = 마지막)', c.args[1]);
        const i = a > 0 ? a - 1 : nn + a,
          ty = c.asInfo.ty;
        slotOf(c.asInfo, c.asName, env, c).v =
          i < 0 || i >= nn
            ? ty === 'string'
              ? ''
              : ty === 'list'
                ? { items: [] }
                : ty === 'compound'
                  ? { items: [], comp: true }
                  : isRec(ty)
                    ? recNew(ty)
                    : 0
            : storeAs(deepCopy(k.items.items[i]), c.asInfo, c);
        return;
      }
      case 'update': {
        const key = String(ev(c.args[1], env)),
          f = String(ev(c.args[2], env)),
          v = storeNorm(ev(c.args[3], env)),
          i = at(key);
        if (i < 0) {
          k.pairs.items.push({ items: [key, { items: [{ items: [f, v], comp: true }], comp: true }], comp: true });
          storeSave(nm, k, c);
          return;
        }
        const cur = k.pairs.items[i].items[1];
        if (!storePairs(cur))
          throw rt(
            `db.update 는 [["이름", 값], …] 꼴의 값에만 씁니다 — '${key}' 의 값: ${jbJson(cur)} (통째로 바꾸려면 db.set)`,
            c,
          );
        const j = cur.items.findIndex(p => p.items[0] === f);
        if (j >= 0) cur.items[j].items[1] = v;
        else cur.items.push({ items: [f, v], comp: true });
        cur.comp = true;
        storeSave(nm, k, c);
        return;
      }
      case 'flush':
        return; // 웹은 쓸 때마다 이미 localStorage 에 저장
    }
  }
  function storeStart(s0, n, c) {
    if (s0 === 0) throw rt('번호는 1 부터입니다 (뒤에서 세려면 -1 = 마지막)', c);
    const s = s0 > 0 ? s0 - 1 : n + s0;
    return s < 0 ? 0 : s > n ? n : s;
  }
  function storePairs(v) {
    return (
      typeof v === 'object' &&
      v &&
      !v.bytes &&
      Array.isArray(v.items) &&
      v.items.every(
        p =>
          typeof p === 'object' &&
          p &&
          Array.isArray(p.items) &&
          p.items.length === 2 &&
          typeof p.items[0] === 'string',
      )
    );
  }
