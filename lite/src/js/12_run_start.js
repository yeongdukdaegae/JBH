// ---- soundMaster: Web Audio (브라우저) — 실행이 바뀌어도 이전 소리는 모두 멈춤 ----
const SND_LIVE = new Set();
function sndStopAll() {
  for (const v of SND_LIVE) {
    try {
      v.src.stop();
    } catch (e) {}
  }
  SND_LIVE.clear();
  /*DEV-START*/ JBEXT.stopAll(); /*DEV-END*/
}
async function execProgram(prog, io, ctl) {
  JAW_UTC = null;
  TI.on = false;
  TI.text = '';
  TI.done = 0;
  if (TI.ta) {
    TI.ta.value = '';
    TI.ta.blur();
  }
  sndStopAll();
  JBMEM.reset(io.sys ? t => io.sys(t) : null); // 램 한도: 지난 실행의 것은 세지 않음
  /*DEV-START*/ const jbxReady = JBEXT.start(
    prog,
    io,
    e => {
      if (!halted) halted = e;
    },
    {
      // 사용자 라이브러리가 엔진에 닿는 곳 (objects.read · objects.write · draw) — 실행기(EXE) 의 gfx.c 와 같은 뜻
      objs: () => (objOn ? objects : null),
      fit: o => fitText(o),
      callJb: (fn, args, c) => jbCallJson(fn, args, c),
      fileWrite(path, b) {
        if (noWritePath(path)) return -1;
        const t = bytesFile(path, b);
        jsonOut.set(path, t);
        if (io.writeFile) io.writeFile(path, t);
        return b.length;
      }, // "files.write" (u02 의 jdh_file_write)
      store(op, col, key, json) {
        // "store" — Use Store 와 같은 모음 (store.c 의 store_x_*) · 잘못된 이름 · JSON = 0 / -1
        if (!/^[A-Za-z0-9_-]{1,64}$/.test(col)) return op === 'get' ? null : 0;
        const k = storeCol(col, null),
          at = q => k.pairs.items.findIndex(p => p.items[0] === q);
        let v;
        if (op === 'set' || op === 'append') {
          try {
            v = storeNorm(jsonToJb(objPairs(JSON.parse(json))));
          } catch (e) {
            return 0;
          }
        }
        if (op === 'set') {
          const i = at(key);
          if (i >= 0) k.pairs.items[i].items[1] = v;
          else k.pairs.items.push({ items: [key, v], comp: true });
          storeSave(col, k, null);
          return 1;
        }
        if (op === 'get') {
          const i = at(key);
          return i < 0 ? null : jbJson(k.pairs.items[i].items[1]);
        }
        if (op === 'remove') {
          const i = at(key);
          if (i < 0) return 0;
          k.pairs.items.splice(i, 1);
          storeSave(col, k, null);
          return 1;
        }
        if (op === 'append') {
          k.items.items.push(v);
          storeSave(col, k, null);
          return k.items.items.length;
        }
        return 0;
      },
      redraw: () => {
        if (io.dis && io.dis.draw) {
          drawPend = true;
          hubKick();
        }
      },
      set(k, id, a, b) {
        const o = objOn ? objects.get(id) : null;
        if (!o) throw new Error(`오브젝트 '${id}' 이(가) 없습니다`);
        if (k === 10) setMat(o, 'pos', { r: 1, c: 2, d: [a, b] });
        else if (k === 11) setMat(o, 'scale', { r: 1, c: 2, d: [a, b] });
        else if (k === 12) {
          o.vel = { r: 1, c: 2, d: [a, b] };
          physKick(o);
        } else if (k === 13) {
          if (o.color !== a) {
            o.color = a;
            redraw();
          }
        } else if (k === 14) {
          if (o.kind !== 'text')
            throw new Error(`'${id}' 은(는) 글자 오브젝트가 아니라 Text 가 없습니다 (dis.setText 로 만든 오브젝트만)`);
          if (o.text !== a) {
            o.text = a;
            redraw();
          }
        }
      },
    },
  ); /*DEV-END*/
  const envs = new Map(),
    fns = new Map();
  for (const m of prog.libs) {
    const env = new Env(m.parentId ? envs.get(m.parentId) : null);
    envs.set(m.name, env);
    for (const s of m.ast) if (s.k === 'func') fns.set(m.name + '.' + s.name, { def: s, env });
  }
  const rt = (msg, n) => new JBError(msg, n.line, n.file);
  const co = (v, ty) =>
    isRec(ty)
      ? deepCopy(v)
      : ty === 'int'
        ? v | 0
        : ty === 'bit'
          ? v !== 0
            ? 1
            : 0
          : ty === 'matrix'
            ? matCopy(v)
            : ty === 'list'
              ? { items: v.items.slice() }
              : ty === 'compound'
                ? deepCopy(v)
                : v;
  // data ↔ 다른 형식: 넣을 때는 바이트로 · 꺼낼 때 안 맞으면 keep (지금 값 · 처음이면 기본값)
  const dco = (v, ty, dims, keep) => {
    if (ty === 'data') return toData(v);
    if (isData(v)) {
      const r = fromData(v, ty, dims);
      return r === DATA_SKIP ? keep : ty === 'matrix' ? r : co(r, ty);
    }
    return co(v, ty);
  };
  const dflt = (ty, dims) =>
    isRec(ty)
      ? recNew(ty)
      : ty === 'data'
        ? { bytes: new Uint8Array(0) }
        : ty === 'string'
          ? ''
          : ty === 'matrix'
            ? matNew(dims[0], dims[1])
            : ty === 'list'
              ? { items: [] }
              : ty === 'compound'
                ? { items: [], comp: true }
                : 0;
  const own = v => (typeof v === 'object' ? deepCopy(v) : v); // 리스트 · compound 에 넣을 때 복사
  {
    const done = new Set(),
      ready = R => {
        if (done.has(R.name)) return;
        done.add(R.name);
        for (const f of R.f) {
          if (isRec(f.ty)) ready(RECS.get(f.ty));
          f.dv = f.def ? dco(ev(f.def, null), f.ty, f.dims, dflt(f.ty, f.dims)) : dflt(f.ty, f.dims);
        }
      };
    for (const R of RECS.values()) ready(R);
  } // (0.10.1) 타입 필드의 기본값 (품은 타입부터)
  // 리스트 항목 형식 확인 (쓰이는 곳이 숫자/문자열을 원할 때)
  const rowMat = v => typeof v === 'object' && v !== null && !!v.d && v.r === 1;
  // 꺼낸 항목을 받는 형식으로 — 숫자만 든 [1, 2, 3] 은 행렬 · 리스트 · compound 어느 것으로도 받음
  const itemConv = (v, w) => {
    if (typeof v !== 'object' || v === null || v.rec) return v;
    if (w === 'matrix' && v.items && v.items.length) {
      if (v.items.every(x => typeof x === 'number')) return { r: 1, c: v.items.length, d: v.items.slice() };
      const R = v.items.map(x =>
        typeof x !== 'object' || x === null || x.rec
          ? null
          : rowMat(x)
            ? x.d
            : x.items && x.items.length && x.items.every(y => typeof y === 'number')
              ? x.items
              : null,
      );
      return R.every(x => x && x.length === R[0].length) ? { r: R.length, c: R[0].length, d: R.flat() } : v;
    }
    if (w !== 'matrix' && rowMat(v)) return w === 'list' ? { items: v.d.slice() } : { items: v.d.slice(), comp: true };
    if (w === 'list' && v.items && v.comp && v.items.every(x => typeof x !== 'object'))
      return { items: v.items.slice() };
    if (w === 'compound' && v.items && !v.comp) return { items: v.items.slice(), comp: true };
    return v;
  };
  function dynChk(v, w, n) {
    if (w === 'matrix' || w === 'list' || w === 'compound') v = itemConv(v, w);
    if (isRec(w)) {
      const r = recFrom(v, w);
      if (r === null) throw rt(`항목이 ${w} 이(가) 아닙니다 (값: ${kindTxt(v)})`, n);
      return r;
    } // (0.10.1) 항목 → 타입: 같은 타입 · compound 의 [이름, 값] 짝
    if (w === 'string') {
      if (typeof v !== 'string') throw rt(`리스트 항목이 문자열이 아닙니다 (값: ${kindTxt(v)})`, n);
      return v;
    }
    if (w === 'scalar') {
      if (typeof v === 'object')
        throw rt(`리스트에는 숫자나 문자열만 넣을 수 있습니다 (받은 값: ${kindTxt(v)}) — compound 를 쓰세요`, n);
      return v;
    }
    if (w === 'matrix') {
      if (typeof v !== 'object' || !v.d) throw rt(`항목이 행렬이 아닙니다 (값: ${kindTxt(v)})`, n);
      if (n.chkDims && (v.r !== n.chkDims[0] || v.c !== n.chkDims[1]))
        throw rt(`${dimsTxt(n.chkDims)} 행렬이 필요합니다 (항목: ${dimsTxt([v.r, v.c])})`, n);
      return v;
    }
    if (w === 'list') {
      if (typeof v !== 'object' || !v.items || v.comp) throw rt(`항목이 리스트가 아닙니다 (값: ${kindTxt(v)})`, n);
      return v;
    }
    if (w === 'compound') {
      if (typeof v !== 'object' || !v.comp) throw rt(`항목이 compound 가 아닙니다 (값: ${kindTxt(v)})`, n);
      return v;
    }
    if (typeof v === 'string') throw rt(`리스트 항목이 숫자가 아닙니다 (값: "${v}")`, n);
    if (typeof v === 'object') throw rt(`항목이 숫자가 아닙니다 (값: ${kindTxt(v)})`, n);
    return w === 'int' ? Math.trunc(v) : v;
  }
  function lix(i, L, n, extra) {
    const len = L.items.length + (extra || 0);
    if (!len) throw rt('리스트가 비어 있습니다', n);
    if (i < 1 || i > len) throw rt(`리스트 번호 ${i} 이(가) 범위(1~${len})를 벗어났습니다`, n);
    return i - 1;
  }
  let syncDepth = 0,
    syncNode = null,
    syncStart = 0;
  const DBG = io.dbg || null; // 디버거 (에디터만 · 내보낸 게임에는 없음)
  function dbgVars(env) {
    // 멈춘 자리에서 보이는 변수 — 안쪽부터 [이름, 형식, 값] · 같은 이름은 안쪽 것만 (지역 · 파일 변수)
    const out = [],
      seen = new Set(),
      fmt = v => {
        const t = fmtAny(v);
        return t.length > 300 ? t.slice(0, 300) + '…' : t;
      };
    for (let e = env; e; e = e.p)
      for (const [n, sl] of e.m) {
        if (seen.has(n)) continue;
        seen.add(n);
        out.push([n, sl.ty, fmt(sl.v)]);
      }
    return out;
  } // 값을 돌려주는 함수는 기다리지 않고 한 번에 실행
  let JFPS = 60; // jaw.setFps
  const raf0 = typeof requestAnimationFrame === 'function' ? requestAnimationFrame : f => setTimeout(f, 1000 / 60);
  // 화면 주사율은 그리기 · 대기에만: 대기 중인 작업은 한 화면 프레임에서 함께 깨우고, 다 돈 뒤 그 프레임에 한 번만 그림
  let hubQ = [],
    hubRq = false,
    drawPend = false,
    hubT = 0,
    hubDt = 16.7; // hubT: 이번 화면 프레임 시작 · hubDt: 화면 프레임 간격 (어림)
  function hubKick() {
    if (hubRq) return;
    hubRq = true;
    raf0(hubRun);
    raf0(hubFlush);
  }
  function hubRun() {
    const t = performance.now(),
      g = t - hubT;
    if (g > 2 && g < 50) hubDt = hubDt * 0.8 + g * 0.2;
    hubT = t;
    const q = hubQ;
    hubQ = [];
    for (const f of q) {
      try {
        f();
      } catch (e) {}
    }
  }
  function hubFlush() {
    hubRq = false;
    if (physT !== null && !tickCatch()) tickEnd(); // 그리기 직전에 밀린 내부 틱 처리 (타이머가 늦어도 화면은 최신 상태)
    if (drawPend) {
      drawPend = false;
      if (io.dis && io.dis.draw) io.dis.draw(drawList());
    }
    if (hubQ.length || physT !== null) hubKick(); // 내부 틱이 도는 동안은 화면 프레임마다 한 번 그림
  }
