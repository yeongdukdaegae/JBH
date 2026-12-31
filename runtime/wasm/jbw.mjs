// JawBreaker C 엔진 (wasm 판) 을 띄우는 JS — 브라우저 (HTML · APK 게임) 와 node (시험) 가 같이 씀
//   jbw.wasm = runtime/src 를 zig 로 wasm32-wasi 로 컴파일하고 wasm-opt --asyncify 로 멈춤 · 이어 감을 넣은 것 (build.sh)
//   run 마다 코루틴 (C 스택 · Asyncify 칸이 따로) — 차례는 C 가 정함 (jbw_next) · JS 는 돌리고 (jbw_run) 풀고 (unwind) 되감기만 (rewind)
//   쓰는 법: const e = await JBW.load(wasmBytes, {out, err}); e.file(path, bytes); e.build(pick); await e.run();
export async function load(bytes, io = {}) {
  const out = io.out || (s => process.stdout.write(s)), err = io.err || (s => process.stderr.write(s));
  let mem, ex, sp0;
  const u8 = () => new Uint8Array(mem.buffer), dv = () => new DataView(mem.buffer);
  const td = new TextDecoder(), te = new TextEncoder();
  const cstr = p => { const m = u8(); let e = p; while (m[e]) e++; return td.decode(m.subarray(p, e)); };
  const t0 = typeof performance !== 'undefined' ? performance : { now: () => Date.now() };
  // ---- WASI (아주 조금) ----
  const lineBuf = { 1: '', 2: '' };
  const EBADF = 8, ENOSYS = 52, ENOENT = 44;
  const envList = () => { const o = Object.assign({}, globalThis.process?.env || {}, globalThis.JDH_ENV || {}); if (!o.JDH_LANG && globalThis.navigator?.language) o.JDH_LANG = navigator.language; return Object.keys(o).filter(k => k.startsWith('JDH_')).map(k => k + '=' + o[k]); };
  const wasi = {
    fd_write(fd, iovs, n, nw) {
      const d = dv(); let tot = 0, s = '';
      for (let i = 0; i < n; i++) { const p = d.getUint32(iovs + i * 8, true), l = d.getUint32(iovs + i * 8 + 4, true); s += td.decode(u8().subarray(p, p + l), { stream: true }); tot += l; }
      if (fd === 1) out(s); else if (fd === 2) err(s); else return EBADF;
      d.setUint32(nw, tot, true); return 0;
    },
    fd_close: () => 0, fd_seek: () => ESPIPE, fd_read: () => EBADF,
    fd_fdstat_get(fd, p) { const d = dv(); d.setUint8(p, fd <= 2 ? 2 : 0); d.setUint16(p + 2, 0, true); d.setBigUint64(p + 8, 0n, true); d.setBigUint64(p + 16, 0n, true); return fd <= 2 ? 0 : EBADF; },
    fd_fdstat_set_flags: () => 0, fd_prestat_get: () => EBADF, fd_prestat_dir_name: () => EBADF,
    path_open: () => ENOENT, path_create_directory: () => ENOSYS, path_remove_directory: () => ENOSYS, path_rename: () => ENOSYS, path_unlink_file: () => ENOSYS,
    // 환경 변수 (시험용 · JDH_ 로 시작하는 것만): node = process.env · 브라우저 = globalThis.JDH_ENV (예: JDH_LOCMITT_RELAY)
    environ_get(pp, bp) { const d = dv(), u = u8(); let b = bp; envList().forEach((e, i) => { d.setUint32(pp + i * 4, b, true); const x = te.encode(e + '\0'); u.set(x, b); b += x.length; }); return 0; },
    environ_sizes_get(c, s) { const d = dv(), L = envList(); d.setUint32(c, L.length, true); d.setUint32(s, L.reduce((n, e) => n + te.encode(e).length + 1, 0), true); return 0; },
    args_get: () => 0, args_sizes_get(c, s) { const d = dv(); d.setUint32(c, 0, true); d.setUint32(s, 0, true); return 0; },
    clock_time_get(id, prec, p) {
      const ns = id === 0 ? BigInt(Date.now()) * 1000000n : BigInt(Math.round(t0.now() * 1e6));
      dv().setBigUint64(p, ns, true); return 0;
    },
    random_get(p, n) { const b = u8().subarray(p, p + n); if (globalThis.crypto?.getRandomValues) for (let i = 0; i < n; i += 65536) crypto.getRandomValues(b.subarray(i, Math.min(n, i + 65536))); else for (let i = 0; i < n; i++) b[i] = Math.random() * 256 | 0; return 0; },
    proc_exit(c) { throw new JbwExit(c); }, sched_yield: () => 0, poll_oneoff: () => ENOSYS,
  };
  const ESPIPE = 70;
  const mapStore = new Map(), store = io.store || { get: k => mapStore.has(k) ? mapStore.get(k) : null, set: (k, v) => mapStore.set(k, v), del: k => mapStore.delete(k) };
  const storeKey = col => 'jawbreaker.store.' + (io.project || '') + '.' + col;
  // ---- 화면 (wasm_sdl.c 의 jbwg) — 브라우저: io.canvas 에 WebGL · node: 그리지 않음 (크기 io.size) ----
  const G = makeGfx(io, () => mem, p => cstr(p), n => ex.jbw_alloc(n));
  const N = makeNet(() => mem, p => cstr(p), () => t0.now());
  const files = new Map();   // 프로젝트 파일 (PageJaw 의 addImage 가 그림 주소로 씀)
  const PJ = makePage(io, files, id => { const p = str(id); try { ex.jbw_page_click(p); } finally { ex.jbw_free(p); } }, (x, y, px, py) => ex.jbw_page_view?.(x, y, px, py));
  // ---- 코루틴 ----
  const ABUF = { size: 0 };
  let state = 0;   // 0 보통 · 1 풀는 중 · 2 되감는 중
  let cur = 0;     // 지금 도는 코루틴 id
  const started = new Set();
  const clip = { st: 0, text: '' }, alerts = new Set();
  // 브라우저 알림 — 허락을 처음 한 번 물음 · 못 띄우면 (거절 · 휴대폰 브라우저) 화면 위에 잠깐 보임
  const osAlert = t => {
    const N = globalThis.Notification, d = globalThis.document; if (!d) return;
    const bar = () => { const e = d.createElement('div'); e.textContent = t; e.setAttribute('role', 'status'); e.style.cssText = 'position:fixed;top:12px;left:50%;transform:translateX(-50%);max-width:min(90vw,480px);padding:10px 16px;border-radius:8px;background:#1e1f22;color:#dfe1e5;border:1px solid #43454a;font:14px/1.5 system-ui,sans-serif;white-space:pre-wrap;z-index:2147483000;box-shadow:0 4px 18px #0008'; d.body.appendChild(e); setTimeout(() => e.remove(), 5000); };
    const show = () => { try { const n = new N(d.title || 'JawBreaker', { body: t }); n.onclick = () => { globalThis.focus(); n.close(); }; } catch (e) { bar(); } };
    if (!N || N.permission === 'denied') bar();
    else if (N.permission === 'granted') show();
    else try { Promise.resolve(N.requestPermission()).then(r => (r === 'granted' ? show : bar)(), bar); } catch (e) { bar(); }
  };
  const xf = { st: 0, bytes: null, name: '', h: null };   // jaw.openExFile
  let pyFn = null;
  const jbw = {
    yield() {
      if (state === 2) { ex.asyncify_stop_rewind(); state = 0; return; }   // 되감기 끝 = 이어 감
      const a = ex.jbw_co_abuf(cur), d = dv();
      d.setUint32(a, a + 8, true); d.setUint32(a + 4, a + ABUF.size, true);
      ex.asyncify_start_unwind(a); state = 1;
    },
    throw(kind) { throw new JbwThrow(kind); },
    tzoff() { return -new Date().getTimezoneOffset() || 0; },
    // 클립보드 (clip.c · jaw.copyText · jaw.pasteText) — APK 는 실행기의 JBClip · 브라우저는 navigator.clipboard (읽기는 허락을 물음)
    clip_set(p) {
      const t = cstr(p), B = globalThis.JBClip;
      if (B) { try { B.copy(t); return 1; } catch (e) {} }
      const old = () => { try { const d = globalThis.document; if (!d) return; const a = d.createElement('textarea'); a.value = t; a.style.position = 'fixed'; a.style.opacity = '0'; d.body.appendChild(a); a.select(); d.execCommand('copy'); a.remove(); } catch (e) {} };
      try { const c = globalThis.navigator?.clipboard; if (c?.writeText) c.writeText(t).catch(old); else old(); } catch (e) { old(); }
      return 1;
    },
    clip_req() {
      clip.st = -1; clip.text = '';
      const B = globalThis.JBClip;
      if (B) { try { clip.text = String(B.paste() || ''); clip.st = 1; } catch (e) { clip.st = 0; } return; }
      try { globalThis.navigator.clipboard.readText().then(t => { clip.text = String(t || ''); clip.st = 1; }, () => { clip.st = 0; }); } catch (e) { clip.st = 0; }
    },
    clip_state() { return clip.st; },
    // jaw.setAlert · clearAlert (alert.c) — APK 는 실행기의 JBAlert (앱을 꺼도 울림) · 브라우저는 Notification (예약은 열려 있는 동안만)
    alert(p, ms) {
      const t = cstr(p), B = globalThis.JBAlert;
      if (B) { try { B.show(t, ms); return 1; } catch (e) {} }
      if (ms > 0) { const id = setTimeout(() => { alerts.delete(id); osAlert(t); }, Math.min(ms, 2147483647)); alerts.add(id); } else osAlert(t);
      return 1;
    },
    alert_clear() { const B = globalThis.JBAlert; if (B) { try { B.clear(); } catch (e) {} } for (const id of alerts) clearTimeout(id); alerts.clear(); },
    // jaw.openExFile("png|jpg") (u06) — 바깥 파일 고르기 · showOpenFilePicker 가 있으면 핸들도 (updateExFile 이 그 파일에 바로 씀) · 없으면 <input type=file>
    xf_open(p) {
      const exts = cstr(p).split(/[|\s]+/).map(e => e.replace(/^[*.]+/, '').toLowerCase()).filter(Boolean);
      xf.st = -1; xf.bytes = null; xf.name = '';
      const done = (f, h) => { if (!f) { xf.st = 0; return; } f.arrayBuffer().then(b => { xf.bytes = new Uint8Array(b); xf.name = f.name; xf.h = h || null; xf.st = 1; }, () => { xf.st = 0; }); };
      const W = globalThis.window, D = globalThis.document;
      try {
        if (W?.showOpenFilePicker) {
          const types = exts.length ? [{ description: exts.join(' · '), accept: { 'application/octet-stream': exts.map(e => '.' + e) } }] : undefined;
          W.showOpenFilePicker({ types, excludeAcceptAllOption: false }).then(([h]) => h.getFile().then(f => done(f, h)), () => { xf.st = 0; });
          return;
        }
        if (!D) { xf.st = 0; return; }
        const i = D.createElement('input'); i.type = 'file'; if (exts.length) i.accept = exts.map(e => '.' + e).join(',');
        i.onchange = () => done(i.files && i.files[0], null); i.oncancel = () => { xf.st = 0; };
        i.click();
      } catch (e) { xf.st = 0; }
    },
    xf_save(b, n, p) {   // jaw.saveExFile — 저장 창 (showSaveFilePicker) · 없으면 내려받기 → xf.st 1 = 저장 · 2 = 내려받음 · 0 = 취소
      const exts = cstr(p).split(/[|\s]+/).map(e => e.replace(/^[*.]+/, '').toLowerCase()).filter(Boolean), data = u8().slice(b, b + n);
      xf.st = -1; const nm0 = 'file' + (exts.length ? '.' + exts[0] : '');
      const W = globalThis.window, D = globalThis.document;
      try {
        if (W?.showSaveFilePicker) {
          const types = exts.length ? [{ description: exts.join(' · '), accept: { 'application/octet-stream': exts.map(e => '.' + e) } }] : undefined;
          W.showSaveFilePicker({ suggestedName: nm0, types }).then(h => h.createWritable().then(w => w.write(data).then(() => w.close())).then(() => { xf.h = h; xf.name = h.name; xf.st = 1; }), () => { xf.st = 0; });
          return;
        }
        if (!D) { xf.st = 0; return; }
        const a = D.createElement('a'); a.href = URL.createObjectURL(new Blob([data])); a.download = nm0; D.body.appendChild(a); a.click(); a.remove(); setTimeout(() => URL.revokeObjectURL(a.href), 5000);
        xf.h = null; xf.name = nm0; xf.st = 2;
      } catch (e) { xf.st = 0; }
    },
    xf_state() { return xf.st; },
    xf_size() { return xf.bytes ? xf.bytes.length : 0; },
    xf_read(b) { if (xf.bytes) u8().set(xf.bytes, b); },
    xf_name() { return str(xf.name); },
    xf_write(b, n) {   // 1 = 그 파일에 씀 (비동기 · 실패는 로그) · 2 = 같은 이름으로 내려받음 · 0 = 못 씀
      const data = u8().slice(b, b + n);
      if (xf.h?.createWritable) { xf.h.createWritable().then(w => w.write(data).then(() => w.close())).catch(e => err('💾 ' + xf.name + ': 저장 실패 — ' + (e?.message || e) + '\n')); return 1; }
      const D = globalThis.document; if (!D) return 0;
      try { const a = D.createElement('a'); a.href = URL.createObjectURL(new Blob([data])); a.download = xf.name || 'file'; D.body.appendChild(a); a.click(); a.remove(); setTimeout(() => URL.revokeObjectURL(a.href), 5000); return 2; } catch (e) { return 0; }
    },
    ti_set(on, p) { G.ti(on, p ? cstr(p) : null); },
    inb_set(on, p, s0, s1, mode, max, x, y, w, h) { G.inb(on, p ? cstr(p) : '', s0, s1, mode, max, x, y, w, h); },   // can.setInputBox (g03c)   // jaw.textInput · jaw.setInput (textin.c)
    clip_take() { return str(clip.text); },   // 브라우저의 시간대 (분 · 동쪽 +) — jaw.now… · nowUtc
    // Store (Use Store call db;) — io.store = {get, set, del} (기본: 이 실행 동안만 · 브라우저 게임은 localStorage)
    store_get(col) { const v = store.get(storeKey(cstr(col))); if (v == null) return 0; return str(v); },
    store_set(col, txt) { try { const k = storeKey(cstr(col)); if (txt) store.set(k, cstr(txt)); else store.del(k); return 1; } catch (e) { return 0; } },
    // Python (py.c · Use python) — io.py = 미리 띄운 Pyodide (HTML · APK: 게임 틀의 JBPY · node 시험: run.mjs 가 JDH_PYODIDE 로)
    py_boot(hp) {
      const P = io.py; if (!P) return 0;
      P.setStdout({ batched: s => out(s + '\n') }); P.setStderr({ batched: s => err(s + '\n') });
      P.runPython(cstr(hp));
      P.globals.set('_host', (op, a) => {
        if (op === 'read') {   // jb.read_bytes · read_text — 프로젝트 파일 (없으면 '')
          const lp = ex.jbw_alloc(4), pa = str(a), pp = ex.jbw_py_read(pa, lp), n = dv().getInt32(lp, true); ex.jbw_free(lp); ex.jbw_free(pa);
          return n < 0 ? '' : u8().slice(pp, pp + n);
        }
        if (op === 'call') {   // jb.call("별칭.함수", …) — JB 오류는 kind 4 로 던져짐 → 되돌리고 "e글"
          const i = a.indexOf('\0'), fn = str(i < 0 ? a : a.slice(0, i)), js = str(i < 0 ? '[]' : a.slice(i + 1)), save = ex.__stack_pointer.value;
          let r; try { r = ex.jbw_py_call(fn, js); } catch (e) { if (!(e instanceof JbwThrow && e.kind === 4)) throw e; ex.__stack_pointer.value = save; r = ex.jbw_py_fail(); }
          ex.jbw_free(fn); ex.jbw_free(js); const t = cstr(r); ex.jbw_free(r); return t;
        }
        return 'e모르는 일: ' + op;
      });
      pyFn = P.globals.get('_jb'); return 1;
    },
    py_op(op, a, b, c) { return str(String(pyFn(cstr(op), cstr(a), cstr(b), cstr(c)))); },
    py_put(p, b, n) { const P = io.py, f = cstr(p); P.FS.mkdirTree(f.replace(/\/[^/]*$/, '')); P.FS.writeFile(f, u8().slice(b, b + n)); },
    page_set(p) { PJ.set(cstr(p)); },   // (0.10.0a) PageJaw — 페이지 전체를 HTML 요소로
    try_parse(path, isLib, outp) {
      const save = ex.__stack_pointer.value;
      try { ex.jbw_try_parse_impl(path, isLib, outp); return 1; }
      catch (e) { if (e instanceof JbwThrow && e.kind === 2) { ex.__stack_pointer.value = save; ex.jbw_try_reset(); return 0; } throw e; }
    },
  };
  const { instance } = await WebAssembly.instantiate(bytes, { wasi_snapshot_preview1: wasi, jbw, jbwg: G.imports, jbwn: N.imports, jbwl: N.lm, jbwr: N.rtc });
  ex = instance.exports; mem = ex.memory; sp0 = ex.__stack_pointer.value;
  ex._initialize?.();
  ABUF.size = ex.jbw_co_abuf_size();
  const str = s => { const b = te.encode(s + '\0'), p = ex.jbw_alloc(b.length); u8().set(b, p); return p; };
  let halted = null, exitCode = 0, runErrors = 0;   // 오류로 멈춤 (✖ 줄은 이미 err 로 나감) · jaw.terminate 등 = 종료 코드
  // 한 코루틴을 한 번 돌림 (멈추거나 끝날 때까지)
  function step(id) {
    cur = id;
    const resumed = started.has(id);
    ex.__stack_pointer.value = ex.jbw_co_sp(id);
    if (resumed) { ex.asyncify_start_rewind(ex.jbw_co_abuf(id)); state = 2; } else started.add(id);
    try {
      ex.jbw_run(id);
    } catch (e) {
      state = 0; ex.asyncify_stop_unwind?.();
      if (e instanceof JbwThrow && e.kind === 3) { runErrors++; finish(id); return; }   // run 안의 실행 오류: 그 run 만 끝 (✖ 줄은 이미 err 로)
      if (e instanceof JbwThrow && e.kind === 1) {   // jaw.deBug: 그 코루틴만 마무리
        ex.__stack_pointer.value = sp0; ex.jbw_caught(id);
        finish(id); return;
      }
      if (e instanceof JbwThrow) { halted = halted || 'error'; finish(id); return; }
      if (e instanceof JbwExit) { if (!halted) { halted = 'exit'; exitCode = e.code; } finish(id); return; }
      halted = halted || e; err('✖ ' + (e && e.message || e) + '\n'); finish(id); return;
    }
    if (state === 1) { ex.asyncify_stop_unwind(); state = 0; ex.jbw_co_save_sp(id, ex.__stack_pointer.value); ex.__stack_pointer.value = sp0; return; }
    finish(id);
  }
  function finish(id) { ex.__stack_pointer.value = sp0; started.delete(id); ex.jbw_co_done(id); }
  const sleep = ms => new Promise(r => setTimeout(r, ms));
  const api = {
    exports: ex,
    file(path, data) {   // data: string 또는 Uint8Array
      const b = typeof data === 'string' ? te.encode(data) : data;
      files.set(String(path).replace(/\\/g, '/').replace(/^\.\//, ''), b);
      const p = ex.jbw_alloc(b.length + 1); u8().set(b, p); u8()[p + b.length] = 0;
      ex.jbw_file(str(path), p, b.length);
    },
    // 검사 (실패하면 false · ✖ 줄은 err)
    build(pick = '') {
      try { ex.jbw_build(str(pick)); return true; }
      catch (e) { ex.__stack_pointer.value = sp0; if (e instanceof JbwThrow || e instanceof JbwExit) return false; throw e; }
    },
    stop() { halted = halted || 'stop'; },
    // 실행: 끝나거나 멈출 때까지 · 돌려줌: 0 = 끝 · 1 = 오류
    async run(opt = {}) {
      try { ex.jbw_start(); } catch (e) { ex.__stack_pointer.value = sp0; if (e instanceof JbwThrow) return 1; throw e; }
      const frame = opt.frame || (() => sleep(0));
      for (;;) {
        if (halted) break;
        if (opt.memLimitMB > 0 && mem.buffer.byteLength > opt.memLimitMB * 1048576) { err('✖ 메모리 한도 (' + opt.memLimitMB + 'MB) 를 넘었습니다 — 설정의 램 한도를 늘리십시오\n'); halted = 'error'; break; }
        G.frame(ex);
        let done;
        try { done = ex.jbw_step(); } catch (e) { ex.__stack_pointer.value = sp0; if (e instanceof JbwThrow) { halted = 'error'; break; } throw e; }
        ex.jbw_turn();
        const tStart = t0.now();
        for (;;) {
          if (halted) break;
          const id = ex.jbw_next();
          if (id <= 0) break;
          step(id);
          if (t0.now() - tStart > 12) break;
        }
        if (halted) break;
        if (done && ex.jbw_next() < 0) break;
        const idle = ex.jbw_idle_ms();
        await (idle > 4 && idle < 1e8 ? sleep(Math.min(idle, 16) - 1) : frame());
      }
      try { ex.jbw_end(); } catch (e) { ex.__stack_pointer.value = sp0; }
      G.detach(); N.closeAll();
      return halted === 'exit' ? exitCode : halted && halted !== 'stop' ? 1 : runErrors ? 1 : 0;
    },
  };
  return api;
}
// ---------- 화면 · 입력 · 글자 모양 ----------
const FONT = px => `600 ${px}px system-ui,-apple-system,"Apple SD Gothic Neo","Noto Sans KR","Malgun Gothic",sans-serif`;   // 웹 판 TEXT_FONT 와 같음
const KEYS = { Space: 32, Enter: 13, NumpadEnter: (1 << 30) | 88, Escape: 27, Backspace: 8, Tab: 9, Delete: 127, CapsLock: (1 << 30) | 57, Insert: (1 << 30) | 73, Home: (1 << 30) | 74,
  PageUp: (1 << 30) | 75, End: (1 << 30) | 77, PageDown: (1 << 30) | 78, ArrowRight: (1 << 30) | 79, ArrowLeft: (1 << 30) | 80, ArrowDown: (1 << 30) | 81, ArrowUp: (1 << 30) | 82,
  ControlLeft: (1 << 30) | 224, ShiftLeft: (1 << 30) | 225, AltLeft: (1 << 30) | 226, MetaLeft: (1 << 30) | 227, ControlRight: (1 << 30) | 228, ShiftRight: (1 << 30) | 229, AltRight: (1 << 30) | 230, MetaRight: (1 << 30) | 231,
  Comma: 44, Period: 46, Slash: 47, Semicolon: 59, Quote: 39, BracketLeft: 91, BracketRight: 93, Backslash: 92, Minus: 45, Equal: 61, Backquote: 96 };
function keySym(code) {
  if (code in KEYS) return KEYS[code];
  let m = /^Key([A-Z])$/.exec(code); if (m) return m[1].toLowerCase().charCodeAt(0);
  m = /^(?:Digit|Numpad)([0-9])$/.exec(code); if (m) return 48 + +m[1];
  m = /^F([0-9]+)$/.exec(code); if (m && +m[1] >= 1 && +m[1] <= 12) return (1 << 30) | (57 + +m[1]);
  return 0;
}
// PageJaw (page.c) — 위에서 아래로 쌓는 스크롤 페이지를 진짜 HTML 요소로 (글 고르기 · 복사 · 브라우저 스크롤)
//   JSON = [[배경, 글자색, 제목, scrollTo id, scrollTo 차례], [종류, id, 글, 주소, 색, 너비, 높이], ...] · 종류 0 제목 1 글 2 그림 3 링크 4 단추 5 빈칸 6 게임 칸
//   게임 칸 (addCanvas) = io.canvas 를 그 자리로 옮김 (크기 = CSS px · 그림 크기는 measure 가 따라감) · 칸이 없으면 게임 화면을 숨김
function makePage(io, files, click, view) {
  const doc = typeof document !== 'undefined' ? document : null, cv = io.canvas || null;
  let root = null, col = null, lastScroll = 0; const els = new Map(), urls = new Map();
  const MIME = { png: 'image/png', jpg: 'image/jpeg', jpeg: 'image/jpeg', gif: 'image/gif', webp: 'image/webp', bmp: 'image/bmp', svg: 'image/svg+xml' };
  const imgUrl = u => {
    if (/^(https?:|data:|blob:)/i.test(u)) return u;
    const k = u.replace(/\\/g, '/').replace(/^\.\//, ''); if (urls.has(k)) return urls.get(k);
    const b = files.get(k); if (!b) return '';
    const r = URL.createObjectURL(new Blob([b], { type: MIME[(k.split('.').pop() || '').toLowerCase()] || 'application/octet-stream' })); urls.set(k, r); return r;
  };
  function setup() {
    const h = doc.documentElement, b = doc.body;
    for (const e of [h, b]) { e.style.overflow = 'auto'; e.style.height = 'auto'; e.style.touchAction = 'auto'; e.style.userSelect = 'text'; e.style.webkitUserSelect = 'text'; }
    root = doc.createElement('div'); root.id = 'jbpage';
    root.style.cssText = 'min-height:100vh;box-sizing:border-box;padding:24px 24px 64px;font:17px/27px system-ui,-apple-system,"Segoe UI","Malgun Gothic",sans-serif;';
    col = doc.createElement('div'); col.style.cssText = 'max-width:720px;margin:0 auto;'; root.appendChild(col);
    b.insertBefore(root, b.firstChild);
    // pj.viewingX · viewingY = 지금 보는 자리 (처음 0, 0 · 한 화면 = 창 너비 · 높이 = 1) · pcdX · pcdY = 같은 자리를 페이지 px (정수)
    const win = doc.defaultView, sv = () => view(win.scrollX / Math.max(1, win.innerWidth), win.scrollY / Math.max(1, win.innerHeight), Math.round(win.scrollX), Math.round(win.scrollY));   // pcdX · pcdY = 페이지 px
    win.addEventListener('scroll', sv, { passive: true }); win.addEventListener('resize', sv); sv();
  }
  function make(k, it) {
    let e;
    if (k === 0) { e = doc.createElement('h1'); e.style.cssText = 'font-size:32px;line-height:44px;font-weight:700;margin:0 0 14px;overflow-wrap:anywhere;'; }
    else if (k === 1) { e = doc.createElement('p'); e.style.cssText = 'margin:0 0 14px;white-space:pre-wrap;overflow-wrap:anywhere;'; }
    else if (k === 2) { e = doc.createElement('img'); e.style.cssText = 'display:block;max-width:100%;height:auto;margin:0 0 14px;'; e.alt = ''; }
    else if (k === 3) { e = doc.createElement('a'); e.target = '_blank'; e.rel = 'noopener'; e.style.cssText = 'display:block;margin:0 0 14px;text-decoration:underline;overflow-wrap:anywhere;'; }
    else if (k === 4) { e = doc.createElement('button'); e.type = 'button'; e.style.cssText = 'display:block;height:40px;padding:0 18px;margin:0 0 14px;border:0;border-radius:6px;color:#fff;font:600 16px system-ui,-apple-system,"Segoe UI","Malgun Gothic",sans-serif;cursor:pointer;max-width:100%;';
      e.addEventListener('click', () => click(e.dataset.id)); }
    else if (k === 5) { e = doc.createElement('div'); }
    else if (k === 6) { e = doc.createElement('div'); e.style.cssText = 'margin:0 auto 14px;max-width:100%;'; if (cv) { cv.hidden = false; cv.style.cssText = 'display:block;position:static;width:100%;height:100%;outline:none;touch-action:none;'; e.appendChild(cv); } }
    e.dataset.kind = k; return e;
  }
  return {
    set(json) {
      if (!doc || !doc.body) return;
      let a; try { a = JSON.parse(json); } catch (e) { return; }
      const [hd, ...items] = a; if (!root) setup();
      doc.body.style.background = hd[0]; root.style.background = hd[0]; root.style.color = hd[1];
      if (hd[2]) doc.title = hd[2];
      const keep = new Set(); let hasCv = false;
      items.forEach((it, i) => {
        const [k, id, text, url, color, w, h] = it, key = id || '#' + i; keep.add(key);
        let e = els.get(key); if (!e || +e.dataset.kind !== k) { e?.remove(); e = make(k, it); els.set(key, e); }
        e.dataset.id = id;
        if (k === 0 || k === 1) { e.textContent = text; e.style.color = color || ''; }
        else if (k === 2) { const s = imgUrl(url); if (e.getAttribute('src') !== s) e.src = s; e.style.width = w > 0 ? w + 'px' : ''; }
        else if (k === 3) { e.textContent = text; e.href = url; e.style.color = color || '#0969da'; }
        else if (k === 4) { e.textContent = text; e.style.background = color || '#2f81f7'; }
        else if (k === 5) e.style.height = h + 'px';
        else if (k === 6) { hasCv = true; e.style.width = w + 'px'; e.style.aspectRatio = w + ' / ' + h; }
        col.appendChild(e);   // 차례대로 (이미 있으면 옮김)
      });
      for (const [key, e] of els) if (!keep.has(key)) { if (cv && e.contains(cv)) { cv.style.display = 'none'; doc.body.appendChild(cv); } e.remove(); els.delete(key); }
      if (cv && !hasCv) cv.style.display = 'none';
      if (hd[4] !== lastScroll) { lastScroll = hd[4]; const t = els.get(hd[3]); if (t) t.scrollIntoView({ behavior: 'smooth', block: 'start' }); }
    },
  };
}
function makeGfx(io, memOf, cstr, alloc) {
  const cv = io.canvas || null, doc = typeof document !== 'undefined' ? document : null;
  let gl = null, prog, vb, ib, uRes, uMod, uUse, texs = [null], W = io.size?.[0] || 1280, H = io.size?.[1] || 720, CW = W, CH = H, opened = false, ex = null, offs = [];
  const BV = new Uint8Array(20 * 65536), BI = new Uint16Array(65536 * 3); let nv = 0, ni = 0, bTex = -1, bMod = '', bBm = 0, uBmode, uBdT, bdS = { t: null, w: 0, h: 0 };
  // glm.setGL: render.c 의 GL 3D 와 같은 셰이더 (GLSL 300 es) — 꼭짓점 40 바이트 (x y z · rgba · u v · 안개 rgba · 세계 x y z)
  const g3 = { v2: false, prog: null, vao: null, vb: null, U: {}, an: 0, ti: [], p2: null, U2: {}, vao2: null, rb: [null] };
  function g3Init() {
    if (g3.prog) return true; if (!gl || !g3.v2) return false;
    const VS = '#version 300 es\nlayout(location=0) in vec3 aP; layout(location=1) in vec4 aC; layout(location=2) in vec2 aT; layout(location=3) in vec4 aF; layout(location=4) in vec3 aW; uniform vec2 uVp, uJt; uniform vec4 uPj; out vec4 vC; out vec2 vT; out vec4 vF; out vec3 vW;\n'
      + 'void main() { float z = aP.z; gl_Position = vec4((aP.x / uVp.x * 2.0 - 1.0) * z, (1.0 - aP.y / uVp.y * 2.0) * z, z * uPj.x + uPj.y, z); gl_Position.xy += uJt * z; vC = aC; vT = aT; vF = aF; vW = aW; }\n';
    const FS = '#version 300 es\nprecision highp float; in vec4 vC; in vec2 vT; in vec4 vF; in vec3 vW; out vec4 oC; uniform sampler2D uS; uniform int uTex; uniform vec2 uTz; uniform float uLb, uDf;\n#define DFX 0.0\n#define CIN vC\n'
      + 'uniform int uWn, uWu; uniform vec3 uEye; uniform vec4 uWb[4]; uniform vec4 uWl[4]; uniform vec3 uWc[4];\n'
      + 'uniform int uTdN; uniform sampler2D uTL0, uTL1, uTL2, uTL3, uTL4, uTL5, uTL6, uTL7, uTW0, uTW1; uniform vec4 uTdO, uTdH, uTdT[8]; uniform float uTdB;\n'   // (0.10.2) 가까운 땅 직접 칠하기 — 네이티브 GL 과 같은 식
      + 'vec3 tdet() { vec3 dx = dFdx(vW), dy = dFdy(vW), an = abs(cross(dx, dy)); bool top = an.y >= max(an.x, an.z), sx = an.x > an.z;\n'
      + '  vec2 p = top ? vW.xz : (sx ? vec2(vW.z, -vW.y) : vec2(vW.x, -vW.y)), px = top ? dx.xz : (sx ? vec2(dx.z, -dx.y) : vec2(dx.x, -dx.y)), py = top ? dy.xz : (sx ? vec2(dy.z, -dy.y) : vec2(dy.x, -dy.y)); float m2 = max(dot(px, px), dot(py, py));\n'
      + '  float dist = length(vW - uEye); if (dist > uTdH.z) return vec3(1.0); vec2 wu = vec2((vW.x - uTdO.x) * uTdO.z, (vW.z - uTdO.y) * uTdO.w); if (uTdH.x < 0.0) { vec2 nn = 0.5 / -uTdH.xy; wu = (floor(wu * nn) + 0.5) / nn; } else wu += uTdH.xy; vec4 w0 = texture(uTW0, wu), w1 = texture(uTW1, wu); vec3 hi = vec3(0.0), lo = vec3(0.0);\n'
      + '#define TL(k, S, W) if (uTdT[k].y > 0.0 && W > 0.004) { vec2 uv = p * uTdT[k].x + (top ? uTdT[k].zw : vec2(sx ? uTdT[k].w : uTdT[k].z, 0.0)); float al = 0.5 * log2(max(m2 * uTdT[k].x * uTdT[k].x * uTdT[k].y * uTdT[k].y, 1e-10)), lb = log2(max(uTdT[k].y * uTdT[k].x / uTdB, 1e-6)); vec3 h = texture(S, uv).rgb; hi += W * h; lo += W * (lb > al + 0.2 ? texture(S, uv, lb - al).rgb : h); }\n'
      + '  TL(0, uTL0, w0.r) TL(1, uTL1, w0.g) TL(2, uTL2, w0.b) TL(3, uTL3, w0.a) TL(4, uTL4, w1.r) TL(5, uTL5, w1.g) TL(6, uTL6, w1.b) TL(7, uTL7, w1.a)\n'
      + '#undef TL\n'
      + '  float lh = dot(hi, vec3(0.299, 0.587, 0.114)), ll = dot(lo, vec3(0.299, 0.587, 0.114)); if (ll < 0.02) return vec3(1.0); float lr = clamp(lh / ll, 0.3, 2.5); vec3 r = mix(vec3(lr), clamp(hi / max(lo, vec3(0.04)), 0.5, 2.0), 0.25); return mix(vec3(1.0), r, 1.0 - smoothstep(0.6 * uTdH.z, uTdH.z, dist)); }\n'
      + 'uniform vec4 uWq, uWk[4]; vec4 wK = vec4(1.0, 0.0, 0.0, 0.0); float wS = 1.0;\n'
      + 'vec2 wqH(vec2 c, float n) { c = mod(c, n); vec3 q = fract(vec3(c.xyx) * vec3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return fract((q.xx + q.yz) * q.zy); }\n'
      + 'float wqN(vec2 p, float n) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(wqH(i, n).x, wqH(i + vec2(1.0, 0.0), n).x, f.x), mix(wqH(i + vec2(0.0, 1.0), n).x, wqH(i + vec2(1.0, 1.0), n).x, f.x), f.y); }\n'
      + 'float wqE(vec2 p, float n, float t) { vec2 i = floor(p), f = p - i; float a = 9.0, b = 9.0; for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 g = vec2(float(x), float(y)), h = wqH(i + g, n), d = g + 0.5 + 0.42 * sin(t + 6.2831853 * h) - f; float m = length(d); if (m < a) { b = a; a = m; } else if (m < b) b = m; } return b - a; }\n'
      + 'float wqNet(vec2 p, float soft) { float t = wK.y, px = max(length(dFdx(p)), length(dFdy(p))); p += 0.9 * (vec2(wqN(p / 4.0 + vec2(0.09 * t, 0.0), 512.0), wqN(p / 4.0 + vec2(37.0, 0.09 * t), 512.0)) - 0.5) * 2.0 + 0.95 * (vec2(wqN(p, 2048.0), wqN(p + 19.0, 2048.0)) - 0.5) + 0.42 * sin(p.yx * 1.69961 + vec2(0.31, -0.27) * t + vec2(0.0, 1.7)) + 0.17 * sin(p.yx * 3.89937 + vec2(-0.6, 0.5) * t);\n'
      + '  float k = px / 2.0, fk = 1.0 - smoothstep(0.012, 0.075, k), e = wqE(p / 2.0, 1024.0, 0.8 * t), w = 0.03 + soft + 2.0 * k; return (1.0 - smoothstep(0.0, w, e)) * (0.03 + soft) / w * fk; }\n'
      + 'vec3 wqT(vec3 wc, float x) { float m = max(wc.r, max(wc.g, wc.b)); vec3 r = 1.0 - wc / max(m, 0.02); return exp(-x * (0.5 + 1.7 * r * sqrt(r))); } vec3 wqS(vec3 wc, float d) { vec3 t = wqT(wc, 1.0); return mix(wc, t * 0.84 / max(t.r, max(t.g, t.b)), 0.8 * exp(-0.55 * d)); }\n'
      + 'void wqSurf(inout vec4 c) { float bd = 1e9; for (int k = 0; k < 4; k++) if (k < uWn && uWl[k].z > 0.5 && vW.x >= uWb[k].x && vW.x <= uWb[k].y && vW.z >= uWb[k].z && vW.z <= uWb[k].w && abs(vW.y - uWl[k].x) < bd) { bd = abs(vW.y - uWl[k].x); wK = uWk[k]; wS = uWl[k].w; } if (bd > 1e8 || wK.x <= 0.0) return;\n'
      + '  vec2 p = vW.xz * wS + wK.zw; float br = smoothstep(0.38, 0.72, 0.6 * wqN(p / 2.0 + vec2(0.10 * wK.y, 7.0), 1024.0) + 0.4 * wqN(p * 1.0 + vec2(3.0, -0.16 * wK.y), 2048.0)); float n = min(1.0, 1.3 * wqNet(p, 0.0)) * br * 0.8 + 0.10 * wqNet(p, 0.22) * br; n = min(0.95, n * wK.x); float l = clamp(dot(c.rgb, vec3(0.4)) + 0.55, 0.0, 1.0); c.rgb = mix(c.rgb, vec3(0.86, 0.97, 0.97) * l, n); c.a = max(c.a, n); }\n'
      + 'uniform vec4 uWf[24];\n'
      + 'void wqWake(inout vec4 c) { float f = 0.0, g = 0.0; for (int i = 0; i < 24; i++) { vec4 w = uWf[i]; if (w.w <= 0.0) break; vec2 d = vW.xz - w.xy; float q = dot(d, d) / (w.z * w.z); if (q < 9.0) { f += w.w * exp(-2.0 * q); float e = (sqrt(q) - 1.6) / 0.17; g += w.w * exp(-e * e); } }\n'
      + '  if (f + g < 0.01) return; f = 1.0 - exp(-1.3 * f); vec2 p = vW.xz + uWq.zw; float t = uWq.y, n = 0.4 * wqN(p * 3.0 + vec2(0.35 * t, 0.0), 6144.0) + 0.35 * wqN(p * 7.0 - vec2(0.0, 0.5 * t), 14336.0) + 0.25 * wqN(p * 17.0 + vec2(0.4 * t), 34816.0);\n'
      + '  float fo = smoothstep(0.66, 1.25, f * 0.75 + n * 0.75) * min(1.0, 2.0 * f) * 0.8, mk = (uWq.x > 2.5 ? 0.62 : 0.3) * f, rg = uWq.x > 2.5 ? 0.4 * min(1.0, g) * smoothstep(0.3, 0.7, n) : 0.0, l = clamp(dot(c.rgb, vec3(0.4)) + 0.55, 0.0, 1.0);\n'
      + '  c.rgb = mix(c.rgb, vec3(0.60, 0.93, 0.90) * l, mk); fo = max(fo, rg); c.rgb = mix(c.rgb, vec3(0.95, 1.0, 1.0) * l, fo); c.a = max(c.a, max(fo, mk)); }\n'
      + 'vec3 wat(inout vec4 c, out vec3 wc) { wc = vec3(0.0); if (uWn == 0) return vec3(0.0); if (uWq.x > 1.5 && uTex == 0 && vT.x > 8000.0) { wqSurf(c); wqWake(c); } vec3 d = vW - uEye; float dist = length(d), L = 0.0, lv = 0.0, ka = 0.0, wq = 0.0; int j = uWu;\n'
      + '  if (j < 0) for (int k = 0; k < 4; k++) if (j < 0 && k < uWn && vW.x >= uWb[k].x && vW.x <= uWb[k].y && vW.z >= uWb[k].z && vW.z <= uWb[k].w && vW.y < uWl[k].x) j = k;\n'
      + '  if (j < 0) return vec3(0.0);\n'
      + '  for (int k = 0; k < 4; k++) if (k == j) { lv = uWl[k].x; ka = uWl[k].y; wq = uWl[k].z; wS = uWl[k].w; wK = uWk[k]; wc = uWc[k]; }\n'
      + '  if (uWu < 0) { float dy = uEye.y - vW.y; L = dy > 1e-6 ? dist * (lv - vW.y) / dy : dist; }\n'
      + '  else { float dy = vW.y - uEye.y; L = (vW.y < lv || dy <= 0.661 * dist) ? dist : dist * (lv - uEye.y) / dy; }\n'
      + '  L = clamp(L, 0.0, dist); if (uWq.x < 0.5 || wq < 0.5) return vec3(1.0 - exp(-ka * L)); vec2 p = vW.xz + uWq.zw;\n'
      + '  if (uWq.x > 2.5) ka *= 0.55 + 0.9 * smoothstep(0.25, 0.75, 0.65 * wqN(p / 32.0, 64.0) + 0.35 * wqN(p / 8.0 + 5.0, 256.0));\n'
      + '  float dp = lv - vW.y; if (uWq.x > 1.5 && dp > 0.0 && wK.x > 0.0) c.rgb *= 1.0 + 0.45 * wK.x * wqNet((vW.xz + 0.35 * dp) * wS + wK.zw, 0.16) * smoothstep(0.3, 0.7, wqN((vW.xz * wS + wK.zw) / 4.0 + vec2(11.0, 0.05 * wK.y), 512.0)) * exp(-0.5 * ka * dp) * smoothstep(0.0, 0.4, dp); vec3 T = wqT(wc, ka * L); wc = wqS(wc, ka * max(dp, 0.0)); return 1.0 - T; }\n'
      + 'uniform int uBm; uniform sampler2D uBd; uniform vec2 uBv;\n'   // (0.10.2) 섞기 방식 (opx.setBlendMode) — 네이티브 GL 과 같은 식
      + 'vec4 bmo(vec4 c) { if (uBm <= 0) return c; if (uBm == 1 || uBm == 3 || uBm == 5) return vec4(c.rgb * c.a, c.a); if (uBm == 2) return vec4(mix(vec3(1.0), c.rgb, c.a), 1.0);\n'
      + '  vec3 d = texture(uBd, gl_FragCoord.xy / uBv).rgb, s = c.rgb, r; vec3 Y = vec3(0.299, 0.587, 0.114); float ld = dot(d, Y), ls = dot(s, Y);\n'
      + '  if (uBm == 4) r = mix(2.0 * d * s, 1.0 - 2.0 * (1.0 - d) * (1.0 - s), step(0.5, d)); else if (uBm == 6) r = s + (ld - ls); else r = d + (ls - ld);\n'
      + '  return vec4(clamp(r, 0.0, 1.0), c.a); }\n'
      + 'vec4 fin(vec4 c) { float s = c.r + c.g + c.b + c.a; return s > -1e6 && s < 1e6 ? c : vec4(0.0); }\n'
      + 'void main() { float df_ = uDf + DFX; if (df_ != 0.0) { float dh = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); if (df_ > 0.0 ? dh >= df_ : dh < -df_) discard; }\n'
      + '  vec4 c = CIN; if (uTex >= 1) c *= texture(uS, vT, uTex == 2 ? uLb + 0.75 : uLb); if (uTex == 2) { vec2 g = vT * uTz; float md = max(dot(dFdx(g), dFdx(g)), dot(dFdy(g), dFdy(g))), lod = max(0.0, 0.5 * log2(max(md, 1e-8)) + 0.75); c.a *= 1.0 + lod * 0.25; if (c.a < 0.5) discard; c.a = 1.0; } if (uTdN > 0 && uTex == 1) c.rgb *= tdet(); if (c.a < 0.004) discard; vec3 wc; vec3 w = wat(c, wc); if (uWu >= 0) c.rgb = mix(mix(c.rgb, vF.rgb, vF.a), wc, w); else c.rgb = mix(mix(c.rgb, wc, w), vF.rgb, vF.a); oC = fin(bmo(c)); }\n';
    const sh = (t, src) => { const x = gl.createShader(t); gl.shaderSource(x, src); gl.compileShader(x); if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) { console.warn('GLManager 셰이더:', gl.getShaderInfoLog(x)); return null; } return x; };
    const SHG = ''   // 그림자 지도 읽기 (해 세 장 · 빛 칸 · 거리에 따른 번짐) — render.c SHG 와 같은 글
      + 'uniform int uShOn; uniform highp sampler2D uShM; uniform vec3 uShE, uShR, uShU, uShF, uShL, uShC, uSnE, uSnC; uniform vec4 uShP, uShQ; uniform vec3 uSnP;\n'
      + 'uniform vec3 uSfE, uSfC, uSfP; uniform vec4 uShA; uniform int uLsN; uniform vec4 uLsP[4], uLsZ[4]; uniform vec3 uLsR[4], uLsU[4];\n'
      + 'float shB(vec2 p, vec2 o, float dr) { vec2 b = floor(p), f = p - b; float v = 0.0;\n'
      + '  for (int j = 0; j < 4; j++) { float wy = j == 0 ? 1.0 - f.y : j == 3 ? f.y : 1.0; for (int i = 0; i < 4; i++) { float wx = i == 0 ? 1.0 - f.x : i == 3 ? f.x : 1.0; if (dr <= texture(uShM, (b + vec2(float(i) - 0.5, float(j) - 0.5) + o) * uShA.xy).r) v += wx * wy; } }\n'
      + '  return v / 9.0; }\n'
      + 'float shP(vec2 p, vec2 o, float S, float cz, float dr, vec2 ab, float ppm, vec3 k, float tn) { float no = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), R = clamp(k.z * ppm, 2.0, 28.0), zs = 0.0, c = 0.0;\n'
      + '  for (int i = 0; i < 10; i++) { float r = sqrt((float(i) + 0.5) / 10.0) * R, a = float(i) * 2.3999632 + no; vec2 q = clamp(p + 0.5 + vec2(cos(a), sin(a)) * r, vec2(1.0), vec2(S - 1.0)); float zb = ab.y / (texture(uShM, (q + o) * uShA.xy).r * 2.0 - 1.0 - ab.x); if (zb < cz - (r + 1.0) * tn / ppm) { zs += zb; c += 1.0; } }\n'
      + '  float h = shB(p, o, dr); if (c < 0.5) return h; zs /= c; float w = min((k.x + k.y / zs) * (cz - zs) * ppm, 32.0); if (w < 1.5) return h; float v = 0.0;\n'
      + '  for (int i = 0; i < 24; i++) { float r = sqrt((float(i) + 0.5) / 24.0) * w, a = float(i) * 2.3999632 + no; vec2 q = clamp(p + 0.5 + vec2(cos(a), sin(a)) * r, vec2(1.0), vec2(S - 1.0)); float z = cz - r * tn / ppm; if ((ab.y / z + ab.x + 1.0) * 0.5 <= texture(uShM, (q + o) * uShA.xy).r) v += 1.0; }\n'
      + '  return mix(h, v / 24.0, clamp((w - 1.5) / 1.5, 0.0, 1.0)); }\n'
      + 'float shT(vec3 w, vec3 E, float fl, vec2 o, float nl) { vec3 d = w - E; float S = uShP.x, cz = dot(d, uShF); vec2 p = vec2(dot(d, uShR), dot(d, uShU)) * fl / cz + 0.5 * S - 0.5; if (p.x < 2.0 || p.y < 2.0 || p.x > S - 4.0 || p.y > S - 4.0) return 1.0;\n'
      + '  float dr = (uShQ.w / cz + uShQ.z + 1.0) * 0.5; if (uShA.z > 2.5) return shP(p, o, S, cz, dr, uShQ.zw, fl / cz, vec3(0.018, 0.0, 0.45), min(4.0, sqrt(max(0.0, 1.0 - nl * nl)) / max(nl, 0.05))); return shB(p, o, dr); }\n'
      + 'float shV(vec3 w, vec3 n) { float nl = dot(n, uShL); if (nl <= 0.0) return 1.0; float sn = 0.6 + 2.6 * sqrt(max(0.0, 1.0 - nl * nl)); vec3 hd = w - uShC; float ed = smoothstep(0.75, 1.0, length(hd - uShL * dot(hd, uShL)) / uShP.z), en = 1.0, v = 1.0;\n'
      + '  if (uSnP.x > 0.0) { vec3 h2 = w - uSnC; en = smoothstep(0.75, 0.95, length(h2 - uShL * dot(h2, uShL)) / uSnP.x); if (en < 1.0) v = shT(w + n * (uSnP.z * sn), uSnE, uSnP.y, vec2(uShP.x, 0.0), nl); }\n'
      + '  if (en > 0.0) { float vz = 1.0; if (uSfP.x > 0.0 && ed > 0.0) { vec3 h3 = w - uSfC; float e3 = smoothstep(0.75, 1.0, length(h3 - uShL * dot(h3, uShL)) / uSfP.x); if (e3 < 1.0) vz = mix(shT(w + n * (uSfP.z * sn), uSfE, uSfP.y, vec2(0.0, uShP.x), nl), 1.0, e3); }\n'
      + '    float vf = ed < 1.0 ? mix(shT(w + n * (uShP.w * sn), uShE, uShP.y, vec2(0.0), nl), vz, ed) : vz; v = mix(v, vf, en); } return v; }\n'
      + 'float lsV(int k, vec3 lp, vec3 ld, vec3 w, vec3 n) { vec4 P = uLsP[k], Z = uLsZ[k]; vec3 d = w - lp; float dl = length(d), nl = max(-dot(n, d) / max(dl, 1e-4), 0.05), st = sqrt(max(0.0, 1.0 - nl * nl)); d += n * (dl / Z.z * (0.8 + 2.6 * st)); vec2 p, o = P.xy; float cz;\n'
      + '  if (Z.w > 0.5) { cz = dot(d, ld); p = vec2(dot(d, uLsR[k]), dot(d, uLsU[k])); } else { vec3 a = abs(d); if (a.x >= a.y && a.x >= a.z) { float s = d.x > 0.0 ? 1.0 : -1.0; cz = a.x; p = vec2(s * d.z, d.y); o.x += s > 0.0 ? 0.0 : P.z; }\n'
      + '    else if (a.y >= a.z) { float s = d.y > 0.0 ? 1.0 : -1.0; cz = a.y; p = vec2(s * d.x, d.z); o += vec2(s > 0.0 ? 0.0 : P.z, P.z); } else { float s = d.z > 0.0 ? 1.0 : -1.0; cz = a.z; p = vec2(-s * d.x, d.y); o += vec2(s > 0.0 ? 0.0 : P.z, 2.0 * P.z); } }\n'
      + '  if (cz < 0.02) return 1.0; p = clamp(p * Z.z / cz + 0.5 * P.z - 0.5, vec2(1.0), vec2(P.z - 3.0)); float dr = (Z.y / cz + Z.x + 1.0) * 0.5, v = uShA.z > 2.5 ? shP(p, o, P.z, cz, dr, Z.xy, Z.z / cz, vec3(0.0, 0.07, 0.12), min(4.0, st / nl)) : shB(p, o, dr); return mix(1.0, v, P.w); }\n'
      + 'float shK(vec3 w, vec3 n) { float v = shV(w, n); if (v >= 0.999) return 1.0; float k = uShQ.y * max(dot(n, uShL), 0.0); return clamp((uShQ.x + (1.0 - uShQ.x) * k * v) / max(1e-3, uShQ.x + (1.0 - uShQ.x) * k), 0.0, 1.0); }\n'
      + 'vec3 shFN(vec3 w, vec3 eye) { vec3 n = normalize(cross(dFdx(w), dFdy(w))); return dot(n, eye - w) < 0.0 ? -n : n; }\n';
    const FSp = FS.replace('#define CIN vC', 'float SK_ = 1.0;\n#define CIN vec4(vC.rgb * SK_, vC.a)').replace('void main() { float df_ = uDf + DFX;', SHG + 'uniform int uRtM; uniform sampler2D uRtD; uniform vec2 uRtV; uniform vec3 uCe, uCr, uCu, uCf, uCv;\nvoid main() { SK_ = 1.0; if (uShOn > 0 && vC.a > 0.98) { float z = 1.0 / gl_FragCoord.w; vec2 q = (gl_FragCoord.xy - uCv.xy * 0.5) / uCv.z * z; vec3 w = uCe + uCr * q.x + uCu * q.y + uCf * z; SK_ = shK(w, shFN(w, uCe)); } if (uRtM > 0) { float zf = texture(uRtD, gl_FragCoord.xy / uRtV).b; bool fr = zf > 0.0 && 1.0 / gl_FragCoord.w < zf * 0.9999; if ((uRtM == 1 && fr) || (uRtM == 2 && !fr)) discard; } float df_ = uDf + DFX;');   // (0.10.2) 투명체 앞 / 뒤 반투명 나눔
    const v = sh(gl.VERTEX_SHADER, VS), f = v && sh(gl.FRAGMENT_SHADER, FSp); if (!f) return false;
    const p = gl.createProgram(); gl.attachShader(p, v); gl.attachShader(p, f); gl.linkProgram(p); if (!gl.getProgramParameter(p, gl.LINK_STATUS)) { console.warn('GLManager 링크:', gl.getProgramInfoLog(p)); return false; }
    for (const n of ['uVp', 'uJt', 'uPj', 'uS', 'uTex', 'uTz', 'uLb', 'uDf', 'uWn', 'uWu', 'uEye', 'uWb', 'uWl', 'uWc', 'uWq', 'uWk', 'uWf', 'uRtM', 'uRtD', 'uRtV', 'uBm', 'uBd', 'uBv', 'uCe', 'uCr', 'uCu', 'uCf', 'uCv', 'uShOn', 'uShM', 'uShE', 'uShR', 'uShU', 'uShF', 'uShL', 'uShC', 'uShP', 'uShQ', 'uSnE', 'uSnC', 'uSnP', 'uSfE', 'uSfC', 'uSfP', 'uShA', 'uLsN', 'uLsP', 'uLsZ', 'uLsR', 'uLsU']) g3.U[n] = gl.getUniformLocation(p, n);
    g3.vao = gl.createVertexArray(); gl.bindVertexArray(g3.vao); g3.vb = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, g3.vb);
    const A = (l, n, t, nm, o) => { gl.enableVertexAttribArray(l); gl.vertexAttribPointer(l, n, t, nm, 40, o); };
    A(0, 3, gl.FLOAT, false, 0); A(1, 4, gl.UNSIGNED_BYTE, true, 12); A(2, 2, gl.FLOAT, false, 16); A(3, 4, gl.UNSIGNED_BYTE, true, 24); A(4, 3, gl.FLOAT, false, 28);
    gl.bindVertexArray(null); gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.useProgram(p); gl.uniform1i(g3.U.uS, 0); gl.uniform1i(g3.U.uRtD, 3); gl.uniform1i(g3.U.uShM, 9); gl.uniform1i(g3.U.uShOn, 0); gl.uniform1i(g3.U.uRtM, 0); gl.uniform1i(g3.U.uBd, 7); gl.uniform1i(g3.U.uBm, 0); gl.useProgram(prog);
    const ae = gl.getExtension('EXT_texture_filter_anisotropic'); if (ae) g3.an = Math.min(8, gl.getParameter(ae.MAX_TEXTURE_MAX_ANISOTROPY_EXT));
    // 붙박이 지형: 조각 꼭짓점 (세계 자리 · 빛 · 먼 풀밭색 · 28 바이트) 은 GPU 버퍼에 그대로 · 카메라 · 안개는 uniform (render.c glDrawRet 와 같은 식)
    // 붙박이 모델 (uMd 1): 모델 공간 꼭짓점 · aC = 면 법선 · aF = 부드러운 법선 (바이트) · 빛은 여기서 (render.c VS2 와 같은 식)
    const VS2 = '#version 300 es\ninvariant gl_Position;\nlayout(location=0) in vec3 aP; layout(location=1) in vec4 aC; layout(location=2) in vec2 aT; layout(location=3) in vec4 aF; uniform vec2 uVp, uJt; uniform vec4 uPj; uniform vec3 uE, uR, uU, uFw; uniform float uFl; uniform vec4 uCol;\n'
      + 'uniform int uMd; uniform highp sampler2D uPal; uniform vec2 uPl; uniform mat3 uM; uniform vec3 uMs, uMp, uGl, uLt; uniform float uAmb, uSky, uSm; uniform vec4 uUv, uIm;\n'
      // 꼭짓점 빛 (광원 오브젝트 · optix · 거울 속 금속) — render.c VS2 vtxL · vmtl 과 같은 식 (FS 의 uLn 과 정밀도가 달라 이름을 따로)
      + 'uniform vec4 uMt; uniform int uVLon, uVx, uVLn; uniform vec4 uVLp[16], uVLc[16], uVLd[16], uVLo[16], uVLoC[16]; uniform vec3 uMk, uMg; uniform float uPbV;\n'
      + 'vec3 vtxL(vec3 n, vec3 w) { vec3 lc = vec3(0.0); for (int k = 0; k < 16; k++) { if (k >= uVLn) break; vec3 d = uVLp[k].xyz - w; float dd = dot(d, d); if (dd > uVLp[k].w) continue; float dl = sqrt(dd), f = dl < 1e-6 ? 1.0 : max(0.0, dot(n, d) / dl); if (f <= 0.0) continue;\n'
      + '    float kk = 1.0 - dd / uVLp[k].w; f *= 2.4 * uVLc[k].w / (1.0 + dd / (16.0 * uVLc[k].w)) * kk * kk; if (uVLd[k].w > -1.5 && dl > 1e-6) { float ca = -dot(d, uVLd[k].xyz) / dl, c0 = uVLd[k].w; if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } } lc += f * uVLc[k].rgb; }\n'
      + '  for (int k = 0; k < 16; k++) { if (k >= uVLon) break; vec3 d = uVLo[k].xyz - w; float dd = dot(d, d), dl = sqrt(dd), f = dl < 1e-9 ? 1.0 : max(0.0, dot(n, d) / dl); lc += f * uVLo[k].w / (1.0 + dd / 16.0) * uVLoC[k].rgb; } return lc; }\n'
      + 'vec3 vmtl(vec3 n, vec3 w, vec3 base) { vec3 v = normalize(w - uE), r = reflect(v, n); float t = clamp((r.y + 0.6) / 1.0, 0.0, 1.0); t = t * t * (3.0 - 2.0 * t);\n'
      + '  float rl = max(0.0, dot(r, uLt)), r2 = rl * rl, r4 = r2 * r2, sp = (rl > 0.85 ? pow(rl, 60.0) * 320.0 : 0.0) + r4 * r4 * 40.0; float q = clamp((uMt.w - 0.9) / 0.1, 0.0, 1.0), ex = 300.0 + 2700.0 * q, ka = 2.5 * (1.0 + 5.0 * q), kb = 0.4 * (1.0 - 0.9 * q); vec3 lg = vec3(0.0);\n'
      + '  for (int k = 0; k < 16; k++) { if (k >= uVLn) break; vec3 dl = uVLp[k].xyz - w; float dd = dot(dl, dl), R2 = 576.0 * uVLc[k].w; if (dd > R2 || dd < 1e-10) continue; float s2 = dot(r, dl) / sqrt(dd); if (s2 <= 0.6) continue; float kk = 1.0 - dd / R2;\n'
      + '    lg += uVLc[k].rgb * uVLc[k].w * (pow(s2, ex) * ka + pow(s2, 24.0) * kb) * kk * kk / (1.0 + dd * 0.05) * 3.0; }\n'
      + '  return min(vec3(1.0), base * (1.0 - uMt.w) + uMt.rgb * (mix(uMg, uMk, t) + vec3(sp / 255.0) + lg) * uMt.w); }\n'
      + 'layout(location=4) in vec3 iM0; layout(location=5) in vec3 iM1; layout(location=6) in vec3 iM2; layout(location=7) in vec3 iS; layout(location=8) in vec3 iP; layout(location=9) in vec4 iC; layout(location=10) in vec4 iG; layout(location=11) in vec4 iU;\n'
      // uMd 5 = 뼈가 있는 모델 (render.c VS2 와 같은 식): iC = 팔레트 번호 · iU = 무게 · uPl.x = 첫 칸
      + 'vec4 palT(float k) { int q = int(k + uPl.x + 0.5); return texelFetch(uPal, ivec2(q % 1024, q / 1024), 0); }\n'
      + 'out vec4 vC; out vec2 vT; out vec3 vW; out vec4 vG; out vec3 vL; out float vDf; out vec3 vN; out vec4 vB; out vec4 vK; out float vPx; uniform int uPx;\n'
      + 'void main() { vDf = 0.0; vN = vec3(0.0); vB = vec4(0.0); vK = vec4(0.0); vPx = 0.0; float iLi = 1.0; vec2 iT = vec2(0.0); mat3 M_ = uM; vec3 S_ = uMs, P_ = uMp, G_ = uGl; vec4 C_ = uCol, U_ = uUv; float K_ = uSky; if (uMd == 3) { M_ = mat3(iM0, iM1, iM2); S_ = iS; P_ = iP; C_ = iC; G_ = iG.rgb; K_ = iG.a; U_ = iU; } vec3 wp = aP, nc_ = aC.xyz * 2.0 - 1.0, nq_ = aF.xyz * 2.0 - 1.0; bool m1_ = uMd == 1 || uMd == 3 || uMd == 5;\n'
      + '  if (uMd == 5) { vec4 r0 = vec4(0.0), r1 = r0, r2 = r0; for (int k = 0; k < 4; k++) { float w = iU[k], j = iC[k] * 3.0; if (w <= 0.0) continue; r0 += w * palT(j); r1 += w * palT(j + 1.0); r2 += w * palT(j + 2.0); }\n'
      + '    vec4 p4 = vec4(aP, 1.0); wp = vec3(dot(r0, p4), dot(r1, p4), dot(r2, p4)); nc_ = vec3(dot(r0.xyz, nc_), dot(r1.xyz, nc_), dot(r2.xyz, nc_)); nq_ = vec3(dot(r0.xyz, nq_), dot(r1.xyz, nq_), dot(r2.xyz, nq_)); }\n'
      + '  if (m1_) wp = M_ * (wp * S_) + P_;\n'
      // uMd 4 = 먼 나무 그림 한 번에 (render.c VS2 와 같은 식 · 나무마다 iP 자리 · iS (가로 · 세로 배율 · y 회전) · uIm = 반지름 · 가운데 높이 · 칸 수 · 0 가까운 칸 / 1 이웃 칸)
      + '  if (uMd == 4) { vec3 c = iP + vec3(0.0, uIm.y * iS.y, 0.0); vec3 dw = normalize(uE - c); float cr = cos(iS.z), sr = sin(iS.z);\n'
      + '    vec3 dm = vec3(dw.x * cr - dw.z * sr, dw.y, dw.x * sr + dw.z * cr); float ss = max(abs(dm.x) + max(dm.y, 0.0) + abs(dm.z), 1e-6); vec2 pp = dm.xz / ss;\n'
      + '    vec2 g = clamp((vec2(pp.x + pp.y, pp.x - pp.y) + 1.0) * 0.5 * uIm.z - 0.5, 0.0, uIm.z - 1.0), n = clamp(floor(g + 0.5), 0.0, uIm.z - 1.0), f = g - n, cl = n; float wn = 1.0 - max(abs(f.x), abs(f.y));\n'
      + '    if (uIm.w > 0.5) { vec2 sd = abs(f.x) > abs(f.y) ? vec2(sign(f.x), 0.0) : vec2(0.0, sign(f.y)); cl = clamp(n + sd, 0.0, uIm.z - 1.0); vDf = (cl.x == n.x && cl.y == n.y) ? -1.0 : -wn; } else vDf = wn > 0.999 ? 0.0 : wn;\n'
      + '    vec2 cu = (cl + 0.5) / uIm.z * 2.0 - 1.0; float ex = (cu.x + cu.y) * 0.5, ez = (cu.x - cu.y) * 0.5; vec3 e = normalize(vec3(ex, max(0.0, 1.0 - abs(ex) - abs(ez)), ez));\n'
      + '    vec3 up = abs(e.y) > 0.999 ? vec3(0.0, 0.0, -1.0) : vec3(0.0, 1.0, 0.0), ux = normalize(cross(up, e)), uy = normalize(cross(e, ux));\n'
      + '    vec3 ew = vec3(e.x * cr + e.z * sr, e.y, -e.x * sr + e.z * cr), uxw = vec3(ux.x * cr + ux.z * sr, ux.y, -ux.x * sr + ux.z * cr), uyw = vec3(uy.x * cr + uy.z * sr, uy.y, -uy.x * sr + uy.z * cr);\n'
      + '    float sh = iS.x, hw = uIm.x * sh, hh = uIm.x * max(sh, iS.y); wp = c - uyw * hh + uxw * (aP.x * hw) + uyw * (aP.y * 2.0 * hh);\n'
      + '    vec3 nn = vec3(ew.x * 0.55, 0.83, ew.z * 0.55); vN = nn; iLi = min(1.3, (uAmb + (1.0 - uAmb) * max(0.0, dot(nn, uLt))) / 0.78);\n'
      + '    float AT = uIm.z * 128.0; iT = vec2((cl.x * 128.0 + 0.5 + 127.0 * aT.x) / AT, (cl.y * 128.0 + 0.5 + 127.0 * aT.y) / AT); }\n'
      + '  if (uMd == 2) { vN = vec3(0.0, 1.0, 0.0); float h = aF.y * uMs.x; bool tp = aT.y < 0.5; vec3 b = aP; if (tp) b.y -= h; float fd = clamp((uMs.y - length(b - uE)) / (0.25 * uMs.y), 0.0, 1.0);\n'
      + '    if (tp) { float hh = h * fd, sw = uMp.z * hh * (0.6 * sin(uMs.z * 1.9 + aF.x * 6.2831853) + 0.4 * sin(uMs.z * 3.1 + aF.x * 10.681415)); wp = vec3(aP.x + uMp.x * sw, b.y + hh, aP.z + uMp.y * sw); } }\n'
      + '  vec3 d = wp - uE; float cz = dot(d, uFw); gl_Position = vec4(2.0 * uFl * dot(d, uR) / uVp.x, 2.0 * uFl * dot(d, uU) / uVp.y, cz * uPj.x + uPj.y, cz); gl_Position.xy += uJt * cz; vW = wp;\n'
      + '  if (m1_) { vec3 nf = normalize(M_ * (nc_ / S_)), n = nf; if (uSm > 0.5) { vec3 ns = normalize(M_ * (nq_ / S_)); n = dot(ns, nf) < 0.0 && uSm < 1.5 ? -ns : ns; }\n'
      + '    float li = (uAmb + (1.0 - uAmb) * max(0.0, dot(n, uLt))) * K_; vL = vec3(li); vN = n; vC = vec4(min(C_.rgb * li + G_, vec3(1.0)), C_.a); vT = vec2(U_.x + U_.y * aT.x, U_.z + U_.w * aT.y); vG = vec4(0.0); if (uPbV > 0.5) { vPx = 3.0; vN = n; vB = C_; vK = vec4(G_, K_); } else if (uVx > 0) { vec3 c = min(C_.rgb * (vec3(li) + vtxL(n, wp)) + G_, vec3(1.0)); if (uMt.w > 0.0) c = vmtl(n, wp, c); vC = vec4(c, C_.a); } else if (uPx > 0) { vPx = 1.0; vN = n; vB = C_; vK = vec4(G_, K_); } }\n'
      + '  else if (uMd == 4) { vL = vec3(iLi); vC = vec4(min(vec3(iLi) * uCol.rgb, vec3(1.0)), uCol.a); vT = iT; vG = vec4(0.0); }\n'
      + '  else { vL = aC.rgb; vC = vec4(min(aC.rgb * uCol.rgb, vec3(1.0)), uCol.a); vT = aT; vG = uMd == 2 ? vec4(0.0) : vec4(aF.rgb * aF.a, aF.a); if (uPx > 0) { vPx = 2.0; vB = uCol; } } }\n';
    const FS2 = FS.replace('#define DFX 0.0', 'in float vDf;\n#define DFX vDf').replace('in vec4 vF;', 'vec4 vF; uniform vec4 uCp; in vec4 vG; in vec3 vL; uniform float uExr, uGn; uniform vec3 uExf; in vec3 vN; in vec4 vB; in vec4 vK; in float vPx; uniform vec3 uLt; uniform float uAmb; uniform int uLn; uniform vec4 uLp[16], uLc[16], uLd[16];').replace('if (uTex >= 1) c *=', 'if (uTex >= 1 && !PB_) c *=').replace('#define CIN vC', 'vec4 C0; bool PB_ = false; uniform int uLon; uniform vec4 uLo[16], uLoC[16]; uniform vec3 uMk, uMg;\n#define CIN C0').replace('void main() {', 'void shade() {')
      // opx.setPixeLight — render.c FSM2 의 pxL · pxLit 와 같은 식
      + SHG + 'float SV_ = 1.0; uniform vec4 uMt;\n'
      + 'vec3 pxL(vec3 n) { vec3 lc = vec3(0.0); for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 d = uLp[k].xyz - vW; float dd = dot(d, d); if (dd > uLp[k].w) continue;\n'
      + '    float dl = sqrt(dd), f = dl < 1e-6 ? 1.0 : max(0.0, dot(n, d) / dl); if (f <= 0.0) continue; float kk = 1.0 - dd / uLp[k].w; f *= 2.4 * uLc[k].w / (1.0 + dd / (16.0 * uLc[k].w)) * kk * kk;\n'
      + '    if (uLd[k].w > -1.5 && dl > 1e-6) { float ca = -dot(d, uLd[k].xyz) / dl, c0 = uLd[k].w; if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } }\n'
      + '    if (LSQ && k < uLsN) f *= lsV(k, uLp[k].xyz, uLd[k].xyz, vW, n); lc += f * uLc[k].rgb; }\n'
      + '  for (int k = 0; k < 16; k++) { if (k >= uLon) break; vec3 d = uLo[k].xyz - vW; float dd = dot(d, d), dl = sqrt(dd), f = dl < 1e-9 ? 1.0 : max(0.0, dot(n, d) / dl); lc += f * uLo[k].w / (1.0 + dd / 16.0) * uLoC[k].rgb; } return lc; }\n'
      + 'vec3 mtl(vec3 n, vec3 base) { vec3 v = normalize(vW - uEye), r = reflect(v, n); float t = clamp((r.y + 0.6) / 1.0, 0.0, 1.0); t = t * t * (3.0 - 2.0 * t);\n'
      + '  float rl = max(0.0, dot(r, uLt)), r2 = rl * rl, r4 = r2 * r2, sp = ((rl > 0.85 ? pow(rl, 60.0) * 320.0 : 0.0) + r4 * r4 * 40.0) * SV_; float q = clamp((uMt.w - 0.9) / 0.1, 0.0, 1.0), ex = 300.0 + 2700.0 * q, ka = 2.5 * (1.0 + 5.0 * q), kb = 0.4 * (1.0 - 0.9 * q); vec3 lg = vec3(0.0);\n'
      + '  for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 dl = uLp[k].xyz - vW; float dd = dot(dl, dl), R2 = 576.0 * uLc[k].w; if (dd > R2 || dd < 1e-10) continue; float s2 = dot(r, dl) / sqrt(dd); if (s2 <= 0.6) continue; float kk = 1.0 - dd / R2;\n'
      + '    lg += uLc[k].rgb * uLc[k].w * (pow(s2, ex) * ka + pow(s2, 24.0) * kb) * kk * kk / (1.0 + dd * 0.05) * 3.0; }\n'
      + '  return min(vec3(1.0), base * (1.0 - uMt.w) + uMt.rgb * (mix(uMg, uMk, t) + vec3(sp / 255.0) + lg) * uMt.w); }\n'
      + 'vec4 pxLit() { if (vPx < 1.5) { vec3 n = normalize(vN); if (SHQ) SV_ = shV(vW, n); float li = (uAmb + (1.0 - uAmb) * max(0.0, dot(n, uLt)) * SV_) * vK.a; if (uTex == 2) li = (uAmb + (1.0 - uAmb) * (0.62 * max(0.0, dot(n, uLt)) * SV_ + 0.38 * (0.55 + 0.45 * dot(n, uLt)) * (0.45 + 0.55 * SV_))) * vK.a; vec3 bc = min(vB.rgb * (vec3(li) + pxL(n)) + vK.rgb, vec3(1.0)); if (uMt.w > 0.0) bc = mtl(n, bc); return vec4(bc, vB.a); }\n'
      + '  vec3 n = normalize(cross(dFdx(vW), dFdy(vW))); if (dot(n, uEye - vW) < 0.0) n = -n; return vec4(min(vC.rgb * (SHQ ? shK(vW, n) : 1.0) + vB.rgb * pxL(n), vec3(1.0)), vC.a); }\n'
      // opx.setMaterial — render.c FSM2 의 pbr 와 같은 식
      + 'uniform vec4 uPb, uPe; uniform float uHdr; uniform int uEnv; uniform highp sampler2D uEnA, uEnB; uniform vec3 uEnC, uEnL, uEnH;\n'   // 환경 반사 (render.c 와 같은 글)
      + 'vec2 enU(vec3 d) { return vec2(atan(d.z, d.x) * 0.15915494 + 0.5, acos(clamp(d.y, -1.0, 1.0)) * 0.31830989); }\n'
      + 'vec3 enB(vec2 u, float k) { return texture(uEnB, vec2(u.x, (k * 64.0 + clamp(u.y * 64.0, 0.5, 63.5)) / 384.0)).rgb; }\n'
      + 'vec3 enR(vec3 r, float ro) { if (uEnv > 1) { vec3 t = max((uEnH - vW) / r, (uEnL - vW) / r); float k = min(t.x, min(t.y, t.z)); if (k > 0.0) r = normalize(vW + r * k - uEnC); }\n'
      + '  vec2 u = enU(r); vec3 a = texture(uEnA, u).rgb, a2 = texture(uEnA, vec2(fract(u.x + 0.5) - 0.5, u.y)).rgb; if (abs(u.x - 0.5) > 0.25) a = a2;\n'
      + '  if (ro < 0.15) return mix(a, enB(u, 0.0), clamp((ro - 0.05) / 0.1, 0.0, 1.0)); if (ro < 0.3) return mix(enB(u, 0.0), enB(u, 1.0), (ro - 0.15) / 0.15); if (ro < 0.5) return mix(enB(u, 1.0), enB(u, 2.0), (ro - 0.3) / 0.2);\n'
      + '  if (ro < 0.7) return mix(enB(u, 2.0), enB(u, 3.0), (ro - 0.5) / 0.2); return mix(enB(u, 3.0), enB(u, 4.0), (ro - 0.7) / 0.3); }\n'
      + 'vec3 gx(vec3 n, vec3 v, vec3 l, float nv, float a, vec3 f0, vec3 dif, vec3 rad) { float nl = dot(n, l); if (nl <= 0.0) return vec3(0.0); vec3 h = normalize(v + l); float nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0), a2 = a * a;\n'
      + '  float d = nh * nh * (a2 - 1.0) + 1.0, D = a2 / (d * d), V = 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 1e-4); vec3 F = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);\n'
      + '  return (dif * (1.0 - F) + min(D * V, 200.0) * F) * rad * nl; }\n'
      + 'vec4 pbr() { vec4 tx = uTex >= 1 ? texture(uS, vT) : vec4(1.0); vec3 n = normalize(vN), v = normalize(uEye - vW); float me = uPb.y, ro = uPb.z, ao = 1.0, fl = uPb.w; bool fe = fl > 3.5; if (fe) fl -= 4.0; bool fo = fl > 1.5; if (fo) fl -= 2.0;\n'
      + '  if (fl > 0.5) { vec3 p1 = dFdx(vW), p2 = dFdy(vW), q2 = cross(p2, n), q1 = cross(n, p1); vec2 a = dFdx(vT), b = dFdy(vT); vec3 T = q2 * a.x + q1 * b.x, B = q2 * a.y + q1 * b.y; float im = 1.0 / sqrt(max(max(dot(T, T), dot(B, B)), 1e-24)); vec3 m = texture(uTL0, vT).xyz * 2.0 - 1.0; m.xy *= uPe.w; if (dot(cross(p1, p2), n) < 0.0) im = -im; n = normalize(T * (im * m.x) - B * (im * m.y) + n * m.z); }\n'
      + '  if (fo) { vec3 o = texture(uTL1, vT).rgb; ao = o.r; ro *= o.g; me *= o.b; } ro = clamp(ro, 0.045, 1.0); vec3 al = pow(vB.rgb * tx.rgb, vec3(2.2)), f0 = mix(vec3(0.04), al, me), dif = al * (1.0 - me); float nv = max(dot(n, v), 1e-3), a = ro * ro, A = pow(uAmb, 2.2), K = pow(vK.a, 2.2);\n'
      + '  vec3 gn_ = normalize(vN); SV_ = (SHQ ? shV(vW, gn_) : 1.0) * smoothstep(0.0, 0.12, dot(gn_, uLt)); vec3 c = gx(n, v, uLt, nv, a, f0, dif, vec3((1.0 - A) * K * SV_));\n'
      + '  for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 d = uLp[k].xyz - vW; float dd = dot(d, d); if (dd > uLp[k].w || dd < 1e-10) continue; float dl = sqrt(dd), kk = 1.0 - dd / uLp[k].w, f = 2.4 * uLc[k].w / (1.0 + dd / (16.0 * uLc[k].w)) * kk * kk;\n'
      + '    if (uLd[k].w > -1.5) { float ca = -dot(d, uLd[k].xyz) / dl, c0 = uLd[k].w; if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } }\n'
      + '    if (LSQ && k < uLsN) f *= lsV(k, uLp[k].xyz, uLd[k].xyz, vW, normalize(vN)); c += gx(n, v, d / dl, nv, a, f0, dif, pow(uLc[k].rgb * f, vec3(2.2))); }\n'
      + '  for (int k = 0; k < 16; k++) { if (k >= uLon) break; vec3 d = uLo[k].xyz - vW; float dd = dot(d, d); if (dd < 1e-10) continue; c += gx(n, v, d / sqrt(dd), nv, a, f0, dif, pow(uLo[k].w / (1.0 + dd / 16.0) * uLoC[k].rgb, vec3(2.2))); }\n'
      + '  vec3 r = reflect(-v, n), S = pow(uMk, vec3(2.2)), Gd = pow(uMg, vec3(2.2)); float w = mix(0.12, 1.0, ro); vec3 ev = mix(Gd, S, smoothstep(-w, w, r.y + 0.05)), ir = vec3(mix(0.75, 1.2, n.y * 0.5 + 0.5)); if (uEnv > 0) { ev = enR(r, ro); ir = enB(enU(n), 5.0); }\n'
      + '  vec4 q = ro * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04); float a4 = min(q.x * q.x, exp2(-9.28 * nv)) * q.x + q.y; vec2 ab = vec2(-1.04, 1.04) * a4 + q.zw;\n'
      + '  c += (ev * (f0 * ab.x + ab.y) + dif * A * ir) * ao * K; vec3 em = pow(vK.rgb, vec3(2.2)); if (fe) em += pow(texture(uTL2, vT).rgb, vec3(2.2)) * uPe.rgb; else em += uPe.rgb; c += em;\n'
      + '  c = pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); if (uHdr < 0.5) c = min(c, vec3(1.0)); return vec4(c, vB.a * tx.a); }\n'
      + 'void main() { if (uCp.w > -1e29 && dot(uCp.xyz, vW) < uCp.w) discard; C0 = vC; if (PBQ && vPx > 2.5) { PB_ = true; C0 = pbr(); } else if (vPx > 0.5 && (uLn > 0 || uLon > 0) || vPx > 0.5 && vPx < 1.5) C0 = pxLit(); else if (SHQ) { float sk_ = shK(vW, dot(vN, vN) > 0.1 ? normalize(vN) : shFN(vW, uEye)); C0.rgb *= uTex == 2 ? 0.4 + 0.6 * sk_ : sk_; } float dist = length(vW - uEye), A = 0.0; if (uExr > 0.0 && dist > uExr) A = min(1.0, (dist - uExr) / uExr); vec3 gc = uExf; float F = A;\n'
      + '  if (uGn > 0.0 && vG.a > 0.002) { float t = clamp((dist - 0.45 * uGn) / (0.5 * uGn), 0.0, 1.0); t = t * t * (3.0 - 2.0 * t); float g = t * vG.a;\n'
      + '    if (g > 0.0) { vec3 G3 = min(vG.rgb / vG.a * vL, vec3(1.0)); float B = 1.0 - (1.0 - g) * (1.0 - A); gc = (G3 * g * (1.0 - A) + uExf * A) / B; F = B; } }\n'
      + '  vF = vec4(gc, F); shade(); }\n';
    // 붙박이 프로그램 두 판: 가벼운 판 (그림자 · 현실적인 재질이 없는 프레임) · 다 있는 판 (처음 필요할 때 만듦) — render.c rtProgPick 과 같음
    // 깊이만 쓰는 판 (그림자 지도 · 깊이 먼저 깔기): 2 = 꽉 찬 것 (버림 없음) · 3 = 잎 · 디더 (render r03 rtDepOK 와 같음)
    const FD0 = '#version 300 es\nprecision mediump float; out vec4 o; void main() { o = vec4(1.0); }\n';
    const FD1 = '#version 300 es\nprecision highp float; precision highp int; uniform sampler2D uS; uniform int uTex; uniform vec2 uTz; uniform float uDf; in vec2 vT; in float vDf; out vec4 o;\n'
      + 'void main() { float df_ = uDf + vDf; if (df_ != 0.0) { float dh = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); if (df_ > 0.0 ? dh >= df_ : dh < -df_) discard; }\n'
      + '  if (uTex == 2) { float a = texture(uS, vT, 0.75).a; vec2 g = vT * uTz; float md = max(dot(dFdx(g), dFdx(g)), dot(dFdy(g), dFdy(g))), lod = max(0.0, 0.5 * log2(max(md, 1e-8)) + 0.75); if (a * (1.0 + lod * 0.25) < 0.5) discard; } o = vec4(1.0); }\n';
    g3.mk = full => {
    const v2 = sh(gl.VERTEX_SHADER, VS2), f2 = v2 && sh(gl.FRAGMENT_SHADER, full === 2 ? FD0 : full === 3 ? FD1 : FS2.replace('\n', full ? '\n#define SHQ (uShOn > 0)\n#define LSQ (uLsN > 0)\n#define PBQ true\n' : '\n#define SHQ false\n#define LSQ false\n#define PBQ false\n'));
    if (f2) { const p2 = gl.createProgram(); gl.attachShader(p2, v2); gl.attachShader(p2, f2); gl.linkProgram(p2);
      if (gl.getProgramParameter(p2, gl.LINK_STATUS)) { g3.U2 = {}; for (const n of ['uVp', 'uJt', 'uPj', 'uS', 'uTex', 'uTz', 'uLb', 'uDf', 'uWn', 'uWu', 'uEye', 'uWb', 'uWl', 'uWc', 'uWq', 'uWk', 'uWf', 'uE', 'uR', 'uU', 'uFw', 'uFl', 'uCol', 'uExr', 'uGn', 'uExf', 'uMd', 'uM', 'uMs', 'uMp', 'uGl', 'uLt', 'uAmb', 'uSky', 'uSm', 'uUv', 'uIm', 'uPx', 'uLn', 'uLp', 'uLc', 'uLd', 'uMt', 'uVLon', 'uVx', 'uVLn', 'uVLp', 'uVLc', 'uVLd', 'uVLo', 'uVLoC', 'uMk', 'uMg', 'uCp', 'uShOn', 'uShM', 'uShE', 'uShR', 'uShU', 'uShF', 'uShL', 'uShC', 'uShP', 'uShQ', 'uSnE', 'uSnC', 'uSnP', 'uSfE', 'uSfC', 'uSfP', 'uShA', 'uLsN', 'uLsP', 'uLsZ', 'uLsR', 'uLsU', 'uEnv', 'uEnA', 'uEnB', 'uEnC', 'uEnL', 'uEnH', 'uPbV', 'uPb', 'uPe', 'uHdr', 'uLon', 'uLo', 'uLoC', 'uPl']) g3.U2[n] = gl.getUniformLocation(p2, n);
        gl.useProgram(p2); gl.uniform1i(g3.U2.uS, 0); gl.uniform1i(gl.getUniformLocation(p2, 'uPal'), 20); gl.uniform1i(g3.U2.uShM, 9); gl.uniform1i(g3.U2.uEnA, 14); gl.uniform1i(g3.U2.uEnB, 15); gl.uniform1i(g3.U2.uEnv, 0); TDU.forEach((u, q) => gl.uniform1i(gl.getUniformLocation(p2, q < 8 ? 'uTL' + q : 'uTW' + (q - 8)), u)); for (const n of ['uTdN', 'uTdO', 'uTdH', 'uTdT', 'uTdB']) g3.U2[n] = gl.getUniformLocation(p2, n); gl.useProgram(prog); g3[full === 2 ? 'pD' : full === 3 ? 'pE' : full ? 'pB' : 'pA'] = [p2, g3.U2]; if (!g3.p2) g3.p2 = p2; if (!g3.vao2) g3.vao2 = gl.createVertexArray(); } else console.warn('GLManager 링크 (지형):', gl.getProgramInfoLog(p2)); }
    }; g3.mk(false);
    g3.prog = p; return true;
  }
  const TDU = [1, 2, 3, 4, 5, 6, 10, 11, 12, 13];   // (0.10.2) 가까운 땅 직접 칠하기: 겹 그림 8 · 몫 그림 2 의 텍스쳐 칸 (0 그림 · 7 섞기 · 9 그림자 피함)
  g3.td = {}; const tdGet = id => g3.td[id] || (g3.td[id] = { L: [], W: [], nx: 0, nz: 0, P: new Float32Array(40) });
  function umipPut(ti) { if (!ti || !ti.um) return; for (let L = 1; L < ti.um.length; L++) { const q = ti.um[L]; if (q) gl.texImage2D(gl.TEXTURE_2D, L, gl.RGBA, q.w, q.h, 0, gl.RGBA, gl.UNSIGNED_BYTE, q.d); } }
  function g3Buf(old, p, n) {   // 붙박이 버퍼 만들기 · 바꾸기 → id
    if (!g3Init() || !g3.p2) return 0; let id = old > 0 && g3.rb[old] ? old : g3.rb.indexOf(null, 1); if (id < 0) id = g3.rb.length; if (!g3.rb[id]) g3.rb[id] = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, g3.rb[id]); gl.bufferData(gl.ARRAY_BUFFER, u8().subarray(p, p + n * 28), gl.STATIC_DRAW); gl.bindBuffer(gl.ARRAY_BUFFER, vb); return id;
  }
  // opx.setShadow: 빛 카메라 (U[512 ~ 539] · render.c shCamW) 로 붙박이 목록을 깊이 지도에 한 번 더 그림
  function g3Dep() { if (g3.dep === undefined) { g3.mk(2); g3.mk(3); g3.dep = !!(g3.pD && g3.pE); } return g3.dep; }
  // 이번 프레임 그림자: su = 셰이더 값 (render.c SHU) · sv = 칸마다 20 (E R U F · 초점 · 깊이 식 둘 · 칸 x y 크기 · 목록 처음 · 개수) · si = 항목 번호 · sn = 항목 모두
  function g3ShIn(u, v, nv, idx, ni, all) { if (!u) { g3.su = null; return; } const M = memOf().buffer; g3.su = new Float32Array(M, u, 112).slice(); g3.sv = new Float32Array(M, v, nv * 20).slice(); g3.sx = new Int32Array(M, idx, ni).slice(); g3.sn = all; }
  function g3Shadow(ip, up) {
    const Q = g3.su; if (!Q || Q[1] < 16) return false; const W = Q[27], H = Q[28], nv = g3.sv.length / 20;
    const of = gl.getParameter(gl.FRAMEBUFFER_BINDING);   // 판을 만들기 전에 (만드는 동안 바뀜)
    if (!g3.sh || g3.sh.W !== W || g3.sh.H !== H) { if (g3.sh) { gl.deleteFramebuffer(g3.sh.fb); gl.deleteTexture(g3.sh.t); }
      const t = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, t); gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH_COMPONENT24, W, H, 0, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT, null);
      for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.NEAREST], [gl.TEXTURE_MAG_FILTER, gl.NEAREST], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v);
      const fb = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, fb); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, t, 0); gl.drawBuffers([gl.NONE]); gl.readBuffer(gl.NONE);
      g3.sh = { W, H, t, fb, ok: gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE }; gl.bindTexture(gl.TEXTURE_2D, null); gl.bindFramebuffer(gl.FRAMEBUFFER, of); }
    if (!g3.sh.ok) return false; if (!nv) return true;
    gl.bindFramebuffer(gl.FRAMEBUFFER, g3.sh.fb); gl.colorMask(false, false, false, false);
    gl.activeTexture(gl.TEXTURE9); gl.bindTexture(gl.TEXTURE_2D, null); gl.activeTexture(gl.TEXTURE0);
    for (let k = 1; k <= nv; k++) { if (g3Dep()) { g3Ret(ip, g3.sn, up, k, 1); g3Ret(ip, g3.sn, up, k, 2); } else g3Ret(ip, g3.sn, up, k); }
    gl.disable(gl.SCISSOR_TEST); gl.colorMask(true, true, true, true); gl.bindFramebuffer(gl.FRAMEBUFFER, of); return true;
  }
  function g3ShU(U, Q) {   // 그림자 값 (Q = su) 을 셰이더에
    const on = Q && Q[0] > 0, ln = Q ? Q[31] | 0 : 0; gl.uniform1i(U.uShOn, on ? 1 : 0); gl.uniform1i(U.uLsN, ln); if (!Q) return; const v = (n, o) => gl.uniform3f(U[n], Q[o], Q[o + 1], Q[o + 2]);
    gl.activeTexture(gl.TEXTURE9); gl.bindTexture(gl.TEXTURE_2D, g3.sh.t); gl.activeTexture(gl.TEXTURE0); gl.uniform4f(U.uShA, 1 / Q[27], 1 / Q[28], Q[29], 0);
    if (on) { v('uShE', 8); v('uShR', 11); v('uShU', 14); v('uShF', 17); v('uShC', 20); v('uShL', 23); v('uSnP', 32); v('uSnE', 35); v('uSnC', 38); v('uSfP', 41); v('uSfE', 44); v('uSfC', 47);
      gl.uniform4f(U.uShP, Q[1], Q[3], Q[2], Q[26]); gl.uniform4f(U.uShQ, Q[6], Q[7], Q[4], Q[5]); }
    if (ln) { gl.uniform4fv(U.uLsP, Q.subarray(50, 50 + ln * 4)); gl.uniform4fv(U.uLsZ, Q.subarray(66, 66 + ln * 4)); gl.uniform3fv(U.uLsR, Q.subarray(82, 82 + ln * 3)); gl.uniform3fv(U.uLsU, Q.subarray(94, 94 + ln * 3)); }
  }
  g3.env = [];   // 환경 반사 (render.c ENVS): { a, b 텍스쳐, z 구역 값 }
  function g3Envt(i, A, aw, ah, B) {
    const E = g3.env[i] || (g3.env[i] = {}); if (!E.a) { E.a = gl.createTexture(); E.b = gl.createTexture(); } const M = memOf().buffer; gl.activeTexture(gl.TEXTURE0); gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4); gl.getError();
    for (const [t, w, h, p, m] of [[E.a, aw, ah, A, 1], [E.b, 128, 384, B, 0]]) { gl.bindTexture(gl.TEXTURE_2D, t); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, w, h, 0, gl.RGBA, gl.FLOAT, new Float32Array(M.slice(p, p + w * h * 16)));
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
      if (m) { gl.generateMipmap(gl.TEXTURE_2D); m === 1 && gl.getError() !== gl.NO_ERROR ? gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR) : gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); } else gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR); }
    gl.bindTexture(gl.TEXTURE_2D, null);
  }
  function g3EnvU(U, i) {
    const E = i >= 0 ? g3.env[i] : null; if (!E || !E.a) { gl.uniform1i(U.uEnv, 0); return; }
    gl.activeTexture(gl.TEXTURE14); gl.bindTexture(gl.TEXTURE_2D, E.a); gl.activeTexture(gl.TEXTURE15); gl.bindTexture(gl.TEXTURE_2D, E.b); gl.activeTexture(gl.TEXTURE0); gl.uniform1i(U.uEnv, i ? 2 : 1);
    if (i && E.z) { const z = E.z; gl.uniform3f(U.uEnC, z[0], z[1], z[2]); gl.uniform3f(U.uEnL, z[3], z[4], z[5]); gl.uniform3f(U.uEnH, z[6], z[7], z[8]); }
  }
  function g3Ret(ip, n, up, sp, dp) {   // dp = 깊이만: 1 꽉 찬 것 · 2 나머지 (앞 깊이에 이어) 
      // 붙박이 지형을 먼저 그림 (깊이 지우고 · 불투명) · sp = 그림자 지도 그리기 (1 먼 곳 = 왼쪽 반 · 2 가까운 곳 = 오른쪽 반)
    flush(); if (!g3Init() || !g3.p2) return;
    const RIF = 64, F = new Float32Array(memOf().buffer, up, 720); let I = new Float32Array(memOf().buffer, ip, n * RIF);
    const SV = sp ? g3.sv.subarray((sp - 1) * 20, sp * 20) : null;
    if (sp) {   // 그림자 지도: 이 칸에 닿는 것만 (목록은 render.c shPlan)
      const m = SV[19] | 0, i0 = SV[18] | 0; if (!g3.si || g3.si.length < m * RIF) g3.si = new Float32Array(m * RIF * 1.5 + 1024 | 0); const D = g3.si;
      for (let k = 0; k < m; k++) { const o = g3.sx[i0 + k] * RIF; D.set(I.subarray(o, o + RIF), k * RIF); } I = D; n = m; }
    if (dp) {   // 꽉 찬 것 / 나머지로 나눔
      if (!g3.sj || g3.sj.length < n * RIF) g3.sj = new Float32Array(n * RIF * 1.5 + 1024 | 0); const D = g3.sj; let k = 0;
      for (let i = 0; i < n; i++) { const o = i * RIF, md = I[o + 8] | 0; if (I[o + 6] < 0.999) continue; const so = I[o + 35] === 0 && (md === 0 || (md === 1 && !I[o + 32])); if (so !== (dp === 1)) continue; D.set(I.subarray(o, o + RIF), k * RIF); k++; }
      I = D; n = k; if (!n && dp === 2) return; }
    if (dp) [g3.p2, g3.U2] = dp === 1 ? g3.pD : g3.pE; else { let full = !!g3.su; for (let i = 0; i < n && !full; i++) full = I[i * RIF + 50] > 0; if (full && !g3.pB) { g3.mk(true); if (!g3.pB) g3.pB = g3.pA; } [g3.p2, g3.U2] = full ? g3.pB : g3.pA; }
    const P2 = g3.p2, U = g3.U2, w = sp ? SV[17] : F[0] || W, h = sp ? SV[17] : F[1] || H;
    const shOn = !sp && !dp && g3Shadow(ip, up);
    let pre = false; if (!sp && !dp && !(F[366] > 0.5) && g3Dep()) { let pb = false; for (let i = 0; i < n && !pb; i++) pb = I[i * RIF + 50] > 0; if (pb) { gl.colorMask(false, false, false, false); g3Ret(ip, n, up, 0, 1); gl.colorMask(true, true, true, true); pre = true; } }   // 깊이 먼저 깔기 (가려질 화소의 재질 계산을 없앰)
    g3.p2 = P2; g3.U2 = U; gl.useProgram(P2); gl.bindVertexArray(g3.vao2); gl.viewport(sp ? SV[15] : 0, sp ? SV[16] : 0, w, h); if (sp) { gl.enable(gl.SCISSOR_TEST); gl.scissor(SV[15], SV[16], w, h); }
    gl.uniform2f(U.uJt, sp ? 0 : F[545], sp ? 0 : F[546]); gl.uniform2f(U.uVp, w, h); if (sp) gl.uniform4f(U.uPj, SV[13], SV[14], 1, 1); else gl.uniform4f(U.uPj, F[2], F[3], 1, 1); gl.uniform1f(U.uLb, 0.0);
    if (!sp && !dp) g3.shF = shOn ? g3.su : null; g3ShU(U, sp ? null : g3.shF);
    const nw = F[4] | 0; gl.uniform1i(U.uWn, nw); gl.uniform1i(U.uWu, F[5] | 0); gl.uniform3f(U.uEye, F[6], F[7], F[8]);
    if (nw) { gl.uniform4fv(U.uWb, F.subarray(12, 28)); gl.uniform4fv(U.uWl, F.subarray(28, 44)); gl.uniform3fv(U.uWc, F.subarray(44, 56)); gl.uniform4f(U.uWq, F[596], F[597], F[598], F[599]); gl.uniform4fv(U.uWk, F.subarray(600, 616)); gl.uniform4fv(U.uWf, F.subarray(616, 712)); }
    if (sp) { const t = (n, o) => gl.uniform3f(U[n], SV[o], SV[o + 1], SV[o + 2]); t('uE', 0); t('uR', 3); t('uU', 6); t('uFw', 9); gl.uniform1f(U.uFl, SV[12]); }
    else { gl.uniform3f(U.uE, F[6], F[7], F[8]); gl.uniform3f(U.uR, F[56], F[57], F[58]); gl.uniform3f(U.uU, F[59], F[60], F[61]); gl.uniform3f(U.uFw, F[62], F[63], F[64]); gl.uniform1f(U.uFl, F[65]); }
    gl.uniform1f(U.uExr, F[66]); gl.uniform3f(U.uExf, F[67], F[68], F[69]); gl.uniform3f(U.uLt, F[70], F[71], F[72]); gl.uniform1f(U.uAmb, F[73]);
    { const ln = F[75] | 0; gl.uniform1i(U.uPx, F[74] | 0); gl.uniform1i(U.uLn, ln); if (ln) { gl.uniform4fv(U.uLp, F.subarray(80, 80 + ln * 4)); gl.uniform4fv(U.uLc, F.subarray(144, 144 + ln * 4)); gl.uniform4fv(U.uLd, F.subarray(208, 208 + ln * 4)); }
      // 꼭짓점 빛 (광원 오브젝트 · 금속) · 거울 그림 (면 뒤 버림 · 감기는 방향 반대 · 거울 칸만)
      const vx = F[365] | 0, lon = F[364] | 0; gl.uniform1i(U.uVx, vx); gl.uniform1i(U.uVLn, vx ? ln : 0); gl.uniform1i(U.uVLon, vx ? lon : 0);
      if (vx && ln) { gl.uniform4fv(U.uVLp, F.subarray(80, 80 + ln * 4)); gl.uniform4fv(U.uVLc, F.subarray(144, 144 + ln * 4)); gl.uniform4fv(U.uVLd, F.subarray(208, 208 + ln * 4)); }
      if (vx && lon) { gl.uniform4fv(U.uVLo, F.subarray(384, 384 + lon * 4)); gl.uniform4fv(U.uVLoC, F.subarray(448, 448 + lon * 4)); }
      gl.uniform3f(U.uMk, F[372], F[373], F[374]); gl.uniform3f(U.uMg, F[375], F[376], F[377]); gl.uniform4f(U.uMt, 0, 0, 0, 0); gl.uniform4f(U.uCp, F[368], F[369], F[370], F[371]); }
    gl.uniform1f(U.uPbV, 0); gl.uniform1f(U.uHdr, hd.on ? 1 : 0); { const lon = F[364] | 0; gl.uniform1i(U.uLon, lon); if (lon) { gl.uniform4fv(U.uLo, F.subarray(384, 384 + lon * 4)); gl.uniform4fv(U.uLoC, F.subarray(448, 448 + lon * 4)); } } let pbB = 0, enB = -2; gl.uniform1i(U.uEnv, 0);
    const mirP = F[366] > 0.5, frontA = mirP ? gl.CW : gl.CCW, frontB = mirP ? gl.CCW : gl.CW, scOn = !sp && F[378] > 0.5;
    if (scOn) { gl.enable(gl.SCISSOR_TEST); gl.scissor(F[379], F[380], F[381], F[382]); }
    gl.enable(gl.DEPTH_TEST); gl.depthFunc(gl.LEQUAL); gl.depthMask(true); if (!pre && dp !== 2) gl.clear(gl.DEPTH_BUFFER_BIT); gl.disable(gl.POLYGON_OFFSET_FILL); if (dp === 1 && !sp) { gl.enable(gl.POLYGON_OFFSET_FILL); gl.polygonOffset(1, 2); }   // 먼저 까는 깊이는 살짝 뒤로 (묶는 방법이 달라도 본 그리기가 지워지지 않게)
    for (let l = 0; l < 4; l++) gl.enableVertexAttribArray(l);
    let tdB = null, tdAny = false; gl.uniform1i(U.uTdN, 0);
    let mtB = 0, bound = -1, cull = -1, bB = null, tmB = -1, mdB = -1, gnB = -1, dfB = -99, skyB = -1, smB = -1;   // (0.10.1) 앞 항목과 같은 것은 다시 보내지 않음 (C 쪽에서 버퍼 · 텍스쳐끼리 정렬)
    const colB = [-1, -1, -1, -1], glB = [-1, -1, -1], uvB = [-9, -9, -9, -9], same = (a, o, k) => { for (let q = 0; q < a.length; q++) if (a[q] !== I[o + q]) { for (let r = 0; r < a.length; r++) a[r] = I[o + r]; return false; } return true; };
    // 인스턴싱: 같은 버퍼 · 텍스쳐 · 잘라내기 · 부드럽게 · 거울인 붙박이 모델이 이어지면 (디더 · 반투명 아님) 한 번에 — render.c glDrawRet 과 같음
    const grp = new Int32Array(n), gof = new Int32Array(n); let nIB = 0;
    for (let i = 0; i < n; ) { const o = i * RIF; let j = i + 1;
      if (I[o + 63] > 0) {} else if ((sp || dp) && (I[o + 8] | 0) === 1 && I[o + 35] === 0 && !I[o + 32]) while (j < n) { const q = j * RIF; if ((I[q + 8] | 0) !== 1 || I[q + 63] > 0 || I[q + 32] || I[q] !== I[o] || I[q + 34] !== I[o + 34] || I[q + 35] !== 0) break; j++; }
      else if ((I[o + 8] | 0) === 1 && I[o + 35] === 0 && I[o + 6] >= 0.999 && I[o + 39] === 0) while (j < n) { const q = j * RIF; let pb = true; for (let r = 50; r < 62; r++) if (I[q + r] !== I[o + r]) { pb = false; break; } if (!pb) break; if ((I[q + 8] | 0) !== 1 || I[q + 63] > 0 || I[q + 39] !== 0 || I[q] !== I[o] || I[q + 2] !== I[o + 2] || I[q + 32] !== I[o + 32] || I[q + 33] !== I[o + 33] || I[q + 34] !== I[o + 34] || I[q + 35] !== 0 || I[q + 6] < 0.999) break; j++; }
      if (j - i < 2) { grp[i] = 1; i++; continue; } grp[i] = j - i; gof[i] = nIB; nIB += j - i; i = j; }
    if (nIB) { if (!g3.ib || g3.ib.length < nIB * 27) g3.ib = new Float32Array(nIB * 27 * 2 + 1024); const B = g3.ib; let k = 0;
      for (let i = 0; i < n; i++) { if (grp[i] < 2) continue; for (let m = i; m < i + grp[i]; m++) { const o = m * RIF;
        B.set(I.subarray(o + 9, o + 24), k); B.set(I.subarray(o + 3, o + 7), k + 15); B.set(I.subarray(o + 24, o + 28), k + 19); B.set(I.subarray(o + 28, o + 32), k + 23); k += 27; } }
      if (!g3.ins) g3.ins = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, g3.ins); gl.bufferData(gl.ARRAY_BUFFER, B.subarray(0, nIB * 27), gl.STREAM_DRAW); bB = null; }
    for (let i = 0; i < n; i++) {
      const gn = grp[i]; if (!gn) continue;
      const o = i * RIF, b = g3.rb[I[o] | 0]; if (!b) continue; const cnt = I[o + 1] | 0, tid = I[o + 2] | 0, t = tid > 0 ? texs[tid] : null, md = I[o + 8] | 0;
      if (b !== bB) { gl.bindBuffer(gl.ARRAY_BUFFER, b); bB = b;
        gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 28, 0); gl.vertexAttribPointer(1, 4, gl.UNSIGNED_BYTE, true, 28, 12); gl.vertexAttribPointer(2, 2, gl.FLOAT, false, 28, 16); gl.vertexAttribPointer(3, 4, gl.UNSIGNED_BYTE, true, 28, 24); }
      if (t && tid !== bound) { gl.bindTexture(gl.TEXTURE_2D, t); bound = tid; const ti = g3.ti[tid] || (g3.ti[tid] = { w: 1, h: 1, mip: false, lin: false });
        if (!ti.mip) { gl.generateMipmap(gl.TEXTURE_2D); umipPut(ti); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); if (g3.an > 0) gl.texParameterf(gl.TEXTURE_2D, 0x84FE, g3.an); ti.mip = true; }
        gl.uniform2f(U.uTz, ti.w, ti.h); }
      { const tm = t ? (I[o + 32] ? 2 : 1) : 0; if (tm !== tmB) { gl.uniform1i(U.uTex, tm); tmB = tm; } }
      { const T = !sp && md === 0 && t && I[o + 40] > 0 ? g3.td[I[o + 40] | 0] : null;   // (0.10.2) 가까운 땅 직접 칠하기
        if (T !== tdB) { gl.uniform1i(U.uTdN, T ? 1 : 0); if (T) { for (let q = 0; q < 10; q++) { gl.activeTexture(gl.TEXTURE0 + TDU[q]); gl.bindTexture(gl.TEXTURE_2D, (q < 8 ? T.L[q] : T.W[q - 8]) || null); } gl.activeTexture(gl.TEXTURE0); bound = -1; tdAny = true;
            gl.uniform4f(U.uTdO, T.P[0], T.P[1], T.P[2], T.P[3]); gl.uniform4f(U.uTdH, T.P[4], T.P[5], T.P[6], 0); gl.uniform4fv(U.uTdT, T.P.subarray(8, 40)); } tdB = T; }
        if (T) gl.uniform1f(U.uTdB, I[o + 41]); }
      if (!sp && (I[o + 50] > 0 || pbB)) { const on = I[o + 50] > 0 ? 1 : 0;   // 현실적인 재질: 값 + 그림 3 장 (땅 겹 그림 자리)
        if (on !== pbB) { gl.uniform1f(U.uPbV, on); pbB = on; } if (on) { const en = (I[o + 61] | 0) - 1; if (en !== enB) { enB = en; g3EnvU(U, en); } }
        if (on) { gl.uniform4f(U.uPb, 1, I[o + 51], I[o + 52], I[o + 53]); gl.uniform4f(U.uPe, I[o + 54], I[o + 55], I[o + 56], I[o + 57]);
          for (let q = 0; q < 3; q++) { const id = I[o + 58 + q] | 0, tx = id > 0 ? texs[id] : null; if (!tx) continue; gl.activeTexture(gl.TEXTURE0 + TDU[q]); gl.bindTexture(gl.TEXTURE_2D, tx); tdB = null; tdAny = true;
            const ti = g3.ti[id] || (g3.ti[id] = { w: 1, h: 1, mip: false, lin: false }); if (!ti.mip) { gl.generateMipmap(gl.TEXTURE_2D); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); if (g3.an > 0) gl.texParameterf(gl.TEXTURE_2D, 0x84FE, g3.an); ti.mip = true; } } gl.activeTexture(gl.TEXTURE0); } }
      if (!same(colB, o + 3)) gl.uniform4f(U.uCol, I[o + 3], I[o + 4], I[o + 5], I[o + 6]);
      if (I[o + 7] !== gnB) { gnB = I[o + 7]; gl.uniform1f(U.uGn, gnB); } { const mv = gn >= 2 ? 3 : I[o + 63] > 0 ? 5 : md; if (mv !== mdB) { mdB = mv; gl.uniform1i(U.uMd, mv); } } if (I[o + 35] !== dfB) { dfB = I[o + 35]; gl.uniform1f(U.uDf, dfB); }
      if (md && I[o + 33] !== smB) { smB = I[o + 33]; gl.uniform1f(U.uSm, smB); }
      if (md && gn < 2) { gl.uniformMatrix3fv(U.uM, false, I.subarray(o + 9, o + 18)); gl.uniform3f(U.uMs, I[o + 18], I[o + 19], I[o + 20]); gl.uniform3f(U.uMp, I[o + 21], I[o + 22], I[o + 23]);
        if (!same(glB, o + 24)) gl.uniform3f(U.uGl, I[o + 24], I[o + 25], I[o + 26]);
        if (I[o + 27] !== skyB) { skyB = I[o + 27]; gl.uniform1f(U.uSky, skyB); } if (!same(uvB, o + 28)) gl.uniform4f(U.uUv, I[o + 28], I[o + 29], I[o + 30], I[o + 31]); if (I[o + 33] !== smB) { smB = I[o + 33]; gl.uniform1f(U.uSm, smB); } }
      const c = md === 1 ? 1 + (I[o + 34] | 0) : 0; if (c !== cull) { if (!c) gl.disable(gl.CULL_FACE); else { gl.enable(gl.CULL_FACE); gl.cullFace(gl.BACK); gl.frontFace(c === 1 ? frontA : frontB); } cull = c; }
      { const mt = I[o + 39]; if (mt !== mtB || mt > 0) { mtB = mt; gl.uniform4f(U.uMt, I[o + 36], I[o + 37], I[o + 38], mt); } }
      const fade = I[o + 6] < 0.999;   // (0.10.1) 지형 텍스쳐 바뀜: 옛 그림 위에 새 그림을 겹쳐 서서히
      if (fade) { gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA); gl.depthMask(false); }
      if (md === 4 && g3.impb) {   // (0.10.1) 먼 나무 한 번에: iP (8) · iS (7) 만 · 두 번 (가까운 칸 · 이웃 칸 디더)
        gl.bindBuffer(gl.ARRAY_BUFFER, g3.impb); bB = null; const io = I[o + 12] | 0, ni = I[o + 13] | 0;
        gl.enableVertexAttribArray(8); gl.vertexAttribPointer(8, 3, gl.FLOAT, false, 24, io * 24); gl.vertexAttribDivisor(8, 1);
        gl.enableVertexAttribArray(7); gl.vertexAttribPointer(7, 3, gl.FLOAT, false, 24, io * 24 + 12); gl.vertexAttribDivisor(7, 1);
        gl.bindBuffer(gl.ARRAY_BUFFER, b); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 28, 0); gl.vertexAttribPointer(1, 4, gl.UNSIGNED_BYTE, true, 28, 12); gl.vertexAttribPointer(2, 2, gl.FLOAT, false, 28, 16); gl.vertexAttribPointer(3, 4, gl.UNSIGNED_BYTE, true, 28, 24); bB = b;
        if (dfB !== 0) { dfB = 0; gl.uniform1f(U.uDf, 0); }
        for (let ps = 0; ps < 2; ps++) { gl.uniform4f(U.uIm, I[o + 9], I[o + 10], I[o + 11], ps); gl.drawArraysInstanced(gl.TRIANGLES, 0, cnt, ni); }
        gl.vertexAttribDivisor(8, 0); gl.disableVertexAttribArray(8); gl.vertexAttribDivisor(7, 0); gl.disableVertexAttribArray(7); continue; }
      if (gn >= 2) { const SZ = [3, 3, 3, 3, 3, 4, 4, 4], OF = [0, 3, 6, 9, 12, 15, 19, 23]; gl.bindBuffer(gl.ARRAY_BUFFER, g3.ins); bB = null;
        for (let q = 0; q < 8; q++) { gl.enableVertexAttribArray(4 + q); gl.vertexAttribPointer(4 + q, SZ[q], gl.FLOAT, false, 108, (gof[i] * 27 + OF[q]) * 4); gl.vertexAttribDivisor(4 + q, 1); }
        gl.drawArraysInstanced(gl.TRIANGLES, 0, cnt, gn);
        for (let q = 0; q < 8; q++) { gl.vertexAttribDivisor(4 + q, 0); gl.disableVertexAttribArray(4 + q); } }
      else if (I[o + 63] > 0) { const sb = g3.rb[I[o + 63] | 0]; if (sb && g3.palH) { gl.uniform2f(U.uPl, I[o + 42], g3.palH); gl.bindBuffer(gl.ARRAY_BUFFER, sb); bB = null; gl.enableVertexAttribArray(9); gl.vertexAttribPointer(9, 4, gl.UNSIGNED_SHORT, false, 28, 0); gl.enableVertexAttribArray(11); gl.vertexAttribPointer(11, 4, gl.UNSIGNED_BYTE, true, 28, 8);
        gl.drawArrays(gl.TRIANGLES, 0, cnt); gl.disableVertexAttribArray(9); gl.disableVertexAttribArray(11); } }
      else gl.drawArrays(gl.TRIANGLES, 0, cnt);
      if (fade) gl.depthMask(true);
    }
    if (tdAny) { for (const u of TDU) { gl.activeTexture(gl.TEXTURE0 + u); gl.bindTexture(gl.TEXTURE_2D, null); } gl.activeTexture(gl.TEXTURE0); } gl.uniform1i(U.uTdN, 0);
    gl.disable(gl.CULL_FACE); gl.frontFace(gl.CCW); gl.uniform1i(U.uMd, 0); gl.uniform1f(U.uDf, 0); gl.uniform4f(U.uCp, 0, 0, 0, -1e30); gl.uniform1i(U.uVx, 0); gl.uniform1f(U.uPbV, 0);
    if (scOn) gl.disable(gl.SCISSOR_TEST); if (shOn) { gl.activeTexture(gl.TEXTURE9); gl.bindTexture(gl.TEXTURE_2D, null); gl.activeTexture(gl.TEXTURE0); gl.uniform1i(U.uShOn, 0); gl.uniform1i(U.uLsN, 0); }
    gl.disable(gl.DEPTH_TEST); gl.bindVertexArray(null); gl.bindBuffer(gl.ARRAY_BUFFER, vb); gl.useProgram(prog); gl.viewport(0, 0, W, H);
  }
  // opx.setRealTransp — render.c rtGLFront / rtGLComp 와 같은 식 (WebGL2): 3D 를 장면 판 (색 · 깊이 텍스쳐) 에 그린 뒤 투명체 두께 · 앞면과 합성해 화면에
  const rt = { ok: -1, w: 0, h: 0, active: false, nf: 0, nb: 0 };
  function rtInit() {
    if (rt.ok >= 0) return rt.ok; rt.ok = 0;
    if (!g3Init() || !gl.getExtension('EXT_color_buffer_float')) return 0;
    rt.f32 = !!gl.getExtension('EXT_float_blend');
    const sh = (t, src) => { const x = gl.createShader(t); gl.shaderSource(x, src); gl.compileShader(x); if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) { console.warn('사실적 투명 셰이더:', gl.getShaderInfoLog(x)); return null; } return x; };
    const mk = (vs, fs) => { const v = sh(gl.VERTEX_SHADER, vs), f = v && sh(gl.FRAGMENT_SHADER, fs); if (!f) return null; const p = gl.createProgram(); gl.attachShader(p, v); gl.attachShader(p, f); gl.linkProgram(p); return gl.getProgramParameter(p, gl.LINK_STATUS) ? p : null; };
    const VS = '#version 300 es\nlayout(location=0) in vec3 aP; layout(location=1) in vec4 aC; layout(location=2) in vec4 aN; layout(location=3) in vec4 aB; layout(location=4) in float aS; uniform vec2 uVp, uJt; uniform vec4 uPj; out vec4 vC; out vec4 vN; out vec4 vB; out float vZ; out float vS;\n'
      + 'void main() { float z = aP.z; gl_Position = vec4((aP.x / uVp.x * 2.0 - 1.0) * z, (1.0 - aP.y / uVp.y * 2.0) * z, z * uPj.x + uPj.y, z); gl_Position.xy += uJt * z; vC = aC; vN = aN; vB = aB; vZ = z; vS = aS; }\n';
    const FSF = '#version 300 es\nprecision highp float; in vec4 vC; in vec4 vN; in vec4 vB; in float vZ; in float vS; layout(location=0) out vec4 o0; layout(location=1) out vec4 o1; layout(location=2) out vec4 o2; layout(location=3) out vec4 o3;\n'
      + 'void main() { o0 = vec4(vN.x, vN.y, vZ, vN.w); o1 = vC; o2 = vB; o3 = vec4(abs(vS), 0.0, 0.0, 1.0); }\n';   // o3 = 굴절률
    const FST = '#version 300 es\nprecision highp float; in vec4 vC; in vec4 vN; in vec4 vB; in float vZ; in float vS; uniform highp sampler2D uSD; out vec4 o;\n'
      + 'void main() { if (vN.w < 0.0) discard; float d = texelFetch(uSD, ivec2(gl_FragCoord.xy), 0).r; if (gl_FragCoord.z > d + 1e-6) discard; o = vec4(vS > 0.0 ? -vZ : vZ, vS > 0.0 ? 1.0 : -1.0, 0.0, 0.0); }\n';
    const VSQ = '#version 300 es\nlayout(location=0) in vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n';
    const FSC = '#version 300 es\nprecision highp float; uniform sampler2D uSC, uTH, uFN, uFC, uFB, uMR, uMN, uMB, uMC, uBN, uFX, uHZ; uniform float uMRo, uPh; uniform vec3 uHS; uniform highp sampler2D uSD; uniform vec2 uVp, uAB; uniform float uF, uTr; uniform vec3 uUp, uLc, uSk, uGr; uniform int uLn; uniform vec4 uLq[16]; out vec4 o;\n'
      + 'float lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n'
      + 'vec4 tFN(vec2 p) { return uPh > 0.5 ? texture(uMN, p) : texture(uFN, p); } vec4 tFC(vec2 p) { return uPh > 0.5 ? texture(uMB, p) : texture(uFC, p); } vec4 tFB(vec2 p) { return uPh > 0.5 ? texture(uMB, p) : texture(uFB, p); }\n'
      + 'vec4 colAt(vec2 p) { vec4 c = texture(uSC, p); vec4 fs = texture(uMN, p); float zq = lz(texture(uSD, p).r); if (fs.z > 0.0 && fs.z < zq + fs.z * 0.02) c = vec4(texture(uMC, p).rgb * c.a, c.a); return c; }\n'   // (0.10.2) 비칠 곳이 금속이면 반사 · 반짝임까지 끝난 색
      + 'float trc(vec3 d, vec3 Pf, vec3 n, float eta, float op, float th, float z0, out vec2 su, out vec3 od) { su = vec2(-1.0); vec2 su0 = (uVp * 0.5 + uF * Pf.xy / Pf.z) / uVp; bool beh = false; vec3 t1 = refract(d, n, 1.0 / eta), P0 = Pf; od = t1;\n'   // (0.10.2) 실제 앞면 · 뒷면으로 꺾고 (못 나가면 안에서 튕김) 장면까지
      + ' if (op <= 0.0) { bool ok = false; for (int b = 0; b < 4; b++) { if (ok) break; bool toB = t1.z >= 0.0; float L = max(th, z0 * 0.002); vec3 nb = vec3(0.0, 0.0, -1.0); bool got = false;\n'
      + '  for (int it = 0; it < 3; it++) { vec3 Q = P0 + t1 * L; if (Q.z < 0.05) break; vec2 sp = (uVp * 0.5 + uF * Q.xy / Q.z) / uVp; if (sp.x < 0.0 || sp.y < 0.0 || sp.x > 1.0 || sp.y > 1.0) break; vec4 s4 = toB ? texture(uBN, sp) : texture(uFN, sp); if (s4.z <= 0.0) break;\n'
      + '   vec3 V = vec3((sp * uVp - uVp * 0.5) / uF, 1.0) * s4.z; nb = normalize(vec3(s4.xy, -sqrt(max(0.0, 1.0 - dot(s4.xy, s4.xy))))); got = true; float dn = dot(t1, nb); if (abs(dn) < 1e-3) break; L = clamp(dot(V - P0, nb) / dn, 0.0, z0 * 3.0); }\n'
      + '  { float Le = got ? L : min(th, z0 * 3.0); for (int q = 1; q <= 8; q++) { vec3 Qq = P0 + t1 * (Le * float(q) / 8.0); if (Qq.z < 0.05) break; vec2 sq = (uVp * 0.5 + uF * Qq.xy / Qq.z) / uVp; if (sq.x < 0.0 || sq.y < 0.0 || sq.x > 1.0 || sq.y > 1.0) break; if (Qq.z >= lz(texture(uSD, sq).r)) { su = sq; od = t1; return 1.0; } } }     if (!got) { if (b == 0) P0 += t1 * min(th, z0 * 3.0); ok = true; break; } P0 += t1 * L; vec3 N = dot(t1, nb) > 0.0 ? -nb : nb; vec3 t2 = refract(t1, N, eta); if (dot(t2, t2) > 1e-6) { t1 = t2; ok = true; } else t1 = reflect(t1, N); }\n'
      + '  if (!ok) return -1.0; }\n'
      + ' od = t1; float sA = 0.0, sB = -1.0, st = 0.0, ds = z0 * 0.01; vec2 lp = uVp * 0.5 + uF * P0.xy / P0.z; { float h = z0 * 0.01; vec3 Qh = P0 + t1 * h; if (Qh.z > 0.05) { vec2 fh = uVp * 0.5 + uF * Qh.xy / Qh.z; float m0 = (abs(fh.x - lp.x) + abs(fh.y - lp.y)) / h; if (m0 > 1e-6) ds = clamp(2.0 / m0, z0 * 1e-4, z0 * 2.0); } }\n'
      + ' for (int it = 0; it < 400; it++) { if (uHS.z > 0.5 && lp.x >= 0.0 && lp.y >= 0.0 && lp.x <= uVp.x && lp.y <= uVp.y) { float tm = texture(uHZ, (floor(lp / 8.0) + 0.5) / uHS.xy).r; float st2 = st, ds2 = ds; vec2 lp2 = lp; for (int k = 0; k < 8; k++) { float tn = st2 + ds2; vec3 Qs = P0 + t1 * tn; if (Qs.z < 0.05) break; vec2 fs = uVp * 0.5 + uF * Qs.xy / Qs.z; float ms = abs(fs.x - lp2.x) + abs(fs.y - lp2.y); if (ms > 3.0 && ds2 > z0 * 1e-4) { ds2 *= 0.5; continue; } if (fs.x < 0.0 || fs.y < 0.0 || fs.x > uVp.x || fs.y > uVp.y || abs(fs.x - lp.x) > 8.0 || abs(fs.y - lp.y) > 8.0 || Qs.z >= tm) break; st2 = tn; lp2 = fs; if (ms < 1.5) ds2 *= min(2.0, 2.2 / max(ms, 0.05)); if (st2 > z0 * 200.0) break; } if (st2 > st) { st = st2; lp = lp2; ds = ds2; su = lp / uVp; sA = st; continue; } }\n'
      + '  float tn = st + ds; vec3 Qk = P0 + t1 * tn; if (Qk.z < 0.05) break; vec2 fp = uVp * 0.5 + uF * Qk.xy / Qk.z; float mv = abs(fp.x - lp.x) + abs(fp.y - lp.y); if (mv > 3.0 && ds > z0 * 1e-4) { ds *= 0.5; continue; }\n'
      + '  if (fp.x < 0.0 || fp.y < 0.0 || fp.x > uVp.x || fp.y > uVp.y) break; st = tn; lp = fp; su = fp / uVp; float zs = lz(texture(uSD, su).r), dz = Qk.z - zs; if (dz >= 0.0) { if (dz <= max(abs(t1.z) * ds * 2.0 + z0 * 0.002, zs * 0.06)) { sB = st; break; } beh = true; } sA = st; if (mv < 1.5) ds *= min(2.0, 2.2 / max(mv, 0.05)); if (st > z0 * 200.0) break; }\n'
      + ' if (sB > 0.0) { for (int k = 0; k < 6; k++) { float sm = (sA + sB) * 0.5; vec3 Qm = P0 + t1 * sm; vec2 sk = (uVp * 0.5 + uF * Qm.xy / Qm.z) / uVp; if (Qm.z >= lz(texture(uSD, sk).r)) { sB = sm; su = sk; } else sA = sm; } } if (sB <= 0.0 && beh) { su = su0; return 1.0; } return sB > 0.0 ? 1.0 : 0.0; }\n'
      + 'vec4 c4(vec2 p, float fr) { vec2 o = vec2(max(fr * 0.5, 0.5)) / uVp; return 0.25 * (colAt(p + o) + colAt(p - o) + colAt(p + vec2(o.x, -o.y)) + colAt(p + vec2(-o.x, o.y))); }\n'
      + 'vec4 smp(vec2 su, float fr, float z0, vec4 dflt) { if (su.x < 0.0 || su.y < 0.0 || su.x > 1.0 || su.y > 1.0 || lz(texture(uSD, su).r) <= z0) return dflt; vec4 c = colAt(su); vec4 ac = vec4(0.0); float aw = 0.0;\n'
      + ' if (fr <= 0.6) return c; for (int j = 0; j < 16; j++) { vec2 p2 = su + (vec2(float(j - (j / 4) * 4), float(j / 4)) - 1.5) * (fr * 0.6667) / uVp; if (p2.x < 0.0 || p2.y < 0.0 || p2.x > 1.0 || p2.y > 1.0 || lz(texture(uSD, p2).r) <= z0) continue; ac += colAt(p2); aw += 1.0; }\n'
      + ' if (aw > 0.0) { vec4 bl = ac / aw; c = mix(c, bl, min(1.0, fr - 0.6) * (1.0 - smoothstep(0.15, 0.35, dot(c.rgb - bl.rgb, vec3(0.3, 0.59, 0.11))) * smoothstep(0.75, 0.95, dot(c.rgb, vec3(0.3, 0.59, 0.11))))); } return c; }\n'
      + 'void main() { vec2 px = gl_FragCoord.xy, uv = px / uVp; float dS = texture(uSD, uv).r; gl_FragDepth = dS; vec4 sc = texture(uSC, uv); vec4 fn = tFN(uv); float z0 = fn.z, zs = lz(dS);\n'
      + ' if (uPh > 0.5 && (z0 <= 0.0 || z0 > zs * 1.0001 || fn.w >= 0.0)) discard;\n'
      + ' if (z0 <= 0.0 || z0 > zs * 1.0001) { if (sc.a <= 0.0) discard; o = sc; return; }\n'
      + ' if (uPh < 0.5 && fn.w < 0.0) { vec4 fm0 = texture(uMN, uv); if (abs(fm0.z - z0) < z0 * 1e-3) { vec4 mc0 = texture(uMC, uv); if (mc0.a > 0.75) { o = vec4(mc0.rgb, 1.0); return; } } }\n'   // (0.10.2 · 최적화) 맨 앞 금속 = 1 단계 색 그대로
      + ' vec4 t4 = texture(uTH, uv); float th = t4.r, op = floor(t4.g + 0.5); if (op > 0.0) th += op * zs; th = max(th, 0.0);\n'
      + ' vec2 nn = vec2(0.0); float k = 0.0; for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { vec4 q = tFN((px + vec2(float(dx), float(dy))) / uVp); if (q.z > 0.0 && abs(q.z - z0) < z0 * 0.05) { nn += q.xy; k += 1.0; } }\n'
      + ' nn /= max(k, 1.0); vec3 n = normalize(vec3(nn, -sqrt(max(0.0, 1.0 - dot(nn, nn)))));\n'
      + ' vec3 v = vec3((px.x - uVp.x * 0.5) / uF, (px.y - uVp.y * 0.5) / uF, 1.0); float ct = abs(dot(n, v)) / length(v), e = 1.0 - ct, sch = 0.1 + 0.9 * e * e * e * e;\n'
      + ' vec4 S = tFC(uv), B = tFB(uv); float sg = fn.w, a0 = B.a; float Fv = a0 < 0.999 ? max(0.0, (S.a - a0) / (1.0 - a0)) : 0.0, F = min(1.0, max(Fv, sch));\n'
      + ' vec4 bg = sc; float trap = 0.0;\n'
      + ' if (uPh < 0.5) { float eta = texture(uFX, uv).r; if (eta < 0.5) eta = 1.4; float dsp = (eta - 1.0) * 0.03; vec3 dI = v / length(v), P0 = v * z0, od, o2; vec2 su, sur, sub; float hz = B.a;\n'   // (0.10.2 · 「실제 왜곡」) 색 갈라짐 · 눈동자 흐림
      + '  float rg = trc(dI, P0, n, eta, op, th, z0, su, od); vec2 mv = su - uv; float kd = dsp / max(eta - 1.0, 0.05); sur = su - mv * kd; sub = su + mv * kd;\n'
      + '  float coc = rg > 0.5 ? length(mv * uVp) * 0.03 : 0.0;\n'
      + '  { vec2 d1 = (sur - su) * uVp, d2 = (sub - su) * uVp; if (length(d1) > 3.0) sur = su + d1 * (3.0 / length(d1)) / uVp; if (length(d2) > 3.0) sub = su + d2 * (3.0 / length(d2)) / uVp; }\n'
      + '  vec2 spx = su * uVp; float la = length(dFdx(spx)), lb = length(dFdy(spx)), fr = max(min(max(0.5 * max(la, lb), coc * hz * 3.0), 24.0), 3.0 * hz);\n'
      + '  if (rg < -0.5) trap = 1.0; else if (rg < 0.5) { float ue = dot(od, uUp); bg = vec4(min(vec3(1.0), (mix(uGr, uSk, smoothstep(0.0, 1.0, clamp(ue + 0.6, 0.0, 1.0))) + pow(1.0 - abs(ue), 3.0) * 0.35) * 0.6), 1.0); } else if (su.x >= 0.0) { vec4 cg = smp(su, fr, z0, bg); vec4 c0 = c4(su, fr); float kf = 1.0 - smoothstep(3.0, 10.0, max(la, lb)); bg = vec4(clamp(vec3(cg.r + (c4(sur, fr).r - c0.r) * kf, cg.g, cg.b + (c4(sub, fr).b - c0.b) * kf), 0.0, 1.0), cg.a); } }\n'

      + ' vec3 dd = v / length(v), rr = reflect(dd, n); float upr = dot(rr, uUp), tt = smoothstep(0.0, 1.0, clamp((upr + 0.6) / 1.0, 0.0, 1.0)), hz = pow(1.0 - abs(upr), 3.0) * 0.35;\n'
      + ' float spd = max(dot(rr, uLc), 0.0), spc = pow(spd, 200.0) * 2.5 + pow(spd, 12.0) * 0.35; vec3 Rc = mix(uGr, uSk, tt) + hz; vec3 P0 = v * z0; float hit = 0.0, hitM = 0.0; vec3 hc = vec3(0.0);\n'
      + ' float sp0 = 0.0; for (int k2 = 1; k2 <= 24; k2++) { if (rr.z <= -0.95 || (sg < -1.5 && uMRo > 0.5)) break; float st = z0 * 0.03 * pow(float(k2), 1.35); vec3 Q = P0 + rr * st; if (Q.z < 0.05) break; vec2 sp2 = vec2(uVp.x * 0.5 + uF * Q.x / Q.z, uVp.y * 0.5 + uF * Q.y / Q.z);\n'
      + '   if (sp2.x < 0.0 || sp2.y < 0.0 || sp2.x >= uVp.x || sp2.y >= uVp.y) break; float zq = lz(texture(uSD, sp2 / uVp).r);\n'
      + '   if (Q.z > zq) { float lo = sp0, hi = st; for (int b = 0; b < 6; b++) { float md = (lo + hi) * 0.5; vec3 Qm = P0 + rr * md; if (Qm.z < 0.05) { lo = md; continue; } vec2 sm = vec2(uVp.x * 0.5 + uF * Qm.x / Qm.z, uVp.y * 0.5 + uF * Qm.y / Qm.z); if (Qm.z > lz(texture(uSD, sm / uVp).r)) hi = md; else lo = md; }\n'
      + '     Q = P0 + rr * hi; sp2 = vec2(uVp.x * 0.5 + uF * Q.x / Q.z, uVp.y * 0.5 + uF * Q.y / Q.z); zq = lz(texture(uSD, sp2 / uVp).r); if (Q.z - zq < (st - sp0) * 0.35 + z0 * 0.06) { vec4 h4 = texture(uSC, sp2 / uVp); if (h4.a < 0.25) break; { vec4 fm = texture(uMN, sp2 / uVp); if (fm.z > 0.0 && abs(fm.z - zq) < fm.z * 0.02) { hitM = 1.0; if (uPh < 0.5) h4 = vec4(texture(uMC, sp2 / uVp).rgb, 1.0); } }\n'
      + '     float ed = min(min(sp2.x, uVp.x - 1.0 - sp2.x), min(sp2.y, uVp.y - 1.0 - sp2.y)) / 40.0; hit = min(1.0, ed) * clamp(float(24 - k2) / 6.0, 0.0, 1.0); hc = h4.rgb / max(h4.a, 1e-3); break; } } sp0 = st; }\n'
      + ' vec3 lg = vec3(0.0); for (int li = 0; li < 8; li++) { if (li >= uLn) break; vec4 a = uLq[li * 2], b2 = uLq[li * 2 + 1]; vec3 dl3 = a.xyz - P0; float dd = dot(dl3, dl3); if (dd > a.w || dd < 1e-8) continue; float s2 = dot(rr, dl3) / sqrt(dd); if (s2 <= 0.0) continue; float kk = 1.0 - dd / a.w; lg += b2.rgb * (pow(s2, 900.0) * 90.0 + pow(s2, 90.0) * 0.9) * kk * kk / (1.0 + dd * 0.05); }\n'
      + ' if (sg < 0.0) { vec3 Rm = min(vec3(20.0), Rc * 0.5 * (1.0 - hit) + hc * hit + spc + lg); if (sg < -1.5 && uMRo > 0.5) Rm = texture(uMR, uv).rgb + spc + lg; vec4 s0 = texture(uSC, uv); o = vec4(min(vec3(1.0), mix(s0.rgb / max(s0.a, 1e-3), B.rgb * Rm, a0)), uPh > 0.5 && hitM > 0.5 ? 0.5 : 1.0); return; }\n'
      + ' Rc = min(vec3(20.0), (Rc * (1.0 - hit) + hc * hit) * 0.7 + S.rgb * 0.3 + spc + lg); if (trap > 0.5) bg = vec4(Rc * 0.8, 1.0);\n'
      + ' float tr = max(uTr, 0.02), sk = 0.15 + 0.85 * (1.0 - tr), sa = sg * 0.125 / tr, T = exp(-sa * th), mx = max(B.r, max(B.g, B.b)); vec3 h = mx > 1e-4 ? B.rgb / mx : vec3(1.0); vec3 Tc = exp(-sa * th * (0.4 + 1.2 * (1.0 - h))); vec3 R = Rc;\n'
      + ' float oa = (1.0 - F) * (bg.a * T + (1.0 - T) * sk) + F; o = vec4(min(vec3(oa), (1.0 - F) * (bg.rgb * Tc + B.rgb * (1.0 - T) * sk) + F * R + (op > 0.0 ? 0.0 : 0.08 * clamp(1.0 - th / 0.2, 0.0, 1.0)) * R), oa); }\n';
    rt.pf = mk(VS, FSF); rt.pt = mk(VS, FST); rt.pc = mk(VSQ, FSC);
    // (최적화) 8×8 칸마다 둘레 ±8 화소의 가장 가까운 장면 깊이 — 유리 너머 따라가기가 빈 칸을 크게 건너뜀 (그림은 같음)
    rt.ph = mk(VSQ, '#version 300 es\nprecision highp float; uniform highp sampler2D uSD; uniform vec2 uVp, uAB; out vec4 o;\nfloat lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n'
      + 'void main() { ivec2 o0 = ivec2(gl_FragCoord.xy) * 8 - 8; ivec2 sz = ivec2(uVp); float m = 1e30; for (int y = 0; y < 24; y++) for (int x = 0; x < 24; x++) { ivec2 p = o0 + ivec2(x, y); if (p.x < 0 || p.y < 0 || p.x >= sz.x || p.y >= sz.y) continue; float d = texelFetch(uSD, p, 0).r; m = min(m, lz(d)); } o = vec4(m, 0.0, 0.0, 1.0); }\n');
    if (!rt.pf || !rt.pt || !rt.pc) return 0;
    rt.uf = { vp: gl.getUniformLocation(rt.pf, 'uVp'), jt: gl.getUniformLocation(rt.pf, 'uJt'), pj: gl.getUniformLocation(rt.pf, 'uPj') }; rt.ut = { vp: gl.getUniformLocation(rt.pt, 'uVp'), jt: gl.getUniformLocation(rt.pt, 'uJt'), pj: gl.getUniformLocation(rt.pt, 'uPj') };
    rt.uc = {}; for (const n of ['uVp', 'uAB', 'uF', 'uTr', 'uUp', 'uLc', 'uSk', 'uGr', 'uLn', 'uLq', 'uMRo', 'uPh', 'uHS']) rt.uc[n] = gl.getUniformLocation(rt.pc, n);
    if (rt.ph) { gl.useProgram(rt.ph); gl.uniform1i(gl.getUniformLocation(rt.ph, 'uSD'), 4); rt.uh = { vp: gl.getUniformLocation(rt.ph, 'uVp'), ab: gl.getUniformLocation(rt.ph, 'uAB') }; gl.useProgram(rt.pc); gl.uniform1i(gl.getUniformLocation(rt.pc, 'uHZ'), 3); }
    gl.useProgram(rt.pt); gl.uniform1i(gl.getUniformLocation(rt.pt, 'uSD'), 4);
    gl.useProgram(rt.pc); ['uSC', 'uSD', 'uTH', 'uFN', 'uFC', 'uFB'].forEach((n, i) => gl.uniform1i(gl.getUniformLocation(rt.pc, n), 4 + i)); gl.uniform1i(gl.getUniformLocation(rt.pc, 'uMR'), 10); gl.uniform1i(gl.getUniformLocation(rt.pc, 'uMN'), 11); gl.uniform1i(gl.getUniformLocation(rt.pc, 'uMB'), 12); gl.uniform1i(gl.getUniformLocation(rt.pc, 'uMC'), 13); gl.uniform1i(gl.getUniformLocation(rt.pc, 'uBN'), 14); gl.uniform1i(gl.getUniformLocation(rt.pc, 'uFX'), 15); gl.useProgram(prog);
    rt.vb = gl.createBuffer(); rt.vao = gl.createVertexArray(); gl.bindVertexArray(rt.vao); gl.bindBuffer(gl.ARRAY_BUFFER, rt.vb);
    const A = (l, n, t, nm, o) => { gl.enableVertexAttribArray(l); gl.vertexAttribPointer(l, n, t, nm, 40, o); };
    A(0, 3, gl.FLOAT, false, 0); A(1, 4, gl.UNSIGNED_BYTE, true, 12); A(2, 4, gl.FLOAT, false, 16); A(3, 4, gl.UNSIGNED_BYTE, true, 32); A(4, 1, gl.FLOAT, false, 36);
    rt.qb = gl.createBuffer(); rt.qvao = gl.createVertexArray(); gl.bindVertexArray(rt.qvao); gl.bindBuffer(gl.ARRAY_BUFFER, rt.qb); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 8, 0); gl.bindVertexArray(null); gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    rt.fbS = gl.createFramebuffer(); rt.fbF = gl.createFramebuffer(); rt.fbT = gl.createFramebuffer(); rt.fbM = gl.createFramebuffer(); rt.fbC = gl.createFramebuffer(); rt.fbB = gl.createFramebuffer(); rt.t = {};
    rt.ok = 1; return 1;
  }
  function rtSize(w, h) {
    const SF = hd.on ? gl.RGBA16F : gl.RGBA8, ST = hd.on ? gl.HALF_FLOAT : gl.UNSIGNED_BYTE; if (rt.w === w && rt.h === h && rt.sf === SF) return true; rt.sf = SF;
    const T = (k, ifm, fm, ty) => { if (rt.t[k]) gl.deleteTexture(rt.t[k]); const t = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, t); gl.texImage2D(gl.TEXTURE_2D, 0, ifm, w, h, 0, fm, ty, null); const fl = k === 'SC' || k === 'SC2' || k === 'MC' ? gl.LINEAR : gl.NEAREST;   // 비칠 색은 부드럽게 섞어 읽음
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, fl); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, fl); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE); rt.t[k] = t; };
    gl.activeTexture(gl.TEXTURE4);
    T('SC', SF, gl.RGBA, ST); T('SD', gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT); T('SC2', SF, gl.RGBA, ST); T('SD2', gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT); T('FN', gl.RGBA32F, gl.RGBA, gl.FLOAT); T('FC', gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE); T('FB', gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE);
    T('FD', gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT); T('MN', gl.RGBA32F, gl.RGBA, gl.FLOAT); T('MB', gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE); T('MD', gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT); T('MC', SF, gl.RGBA, ST); T('BN', gl.RGBA32F, gl.RGBA, gl.FLOAT); T('BD', gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT); T('FX', gl.RGBA32F, gl.RGBA, gl.FLOAT); if (rt.f32) T('TH', gl.RGBA32F, gl.RGBA, gl.FLOAT); else T('TH', gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT);
    rt.hw = (w + 7) >> 3; rt.hh = (h + 7) >> 3; if (rt.hz) gl.deleteTexture(rt.hz); rt.hz = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, rt.hz); gl.texImage2D(gl.TEXTURE_2D, 0, gl.R32F, rt.hw, rt.hh, 0, gl.RED, gl.FLOAT, null);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.bindTexture(gl.TEXTURE_2D, null); gl.activeTexture(gl.TEXTURE0);
    const F = (fb, cs, d) => { gl.bindFramebuffer(gl.FRAMEBUFFER, fb); cs.forEach((t, i) => gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0 + i, gl.TEXTURE_2D, t, 0)); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, d, 0); return gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE; };
    if (!rt.fbS2) rt.fbS2 = gl.createFramebuffer(); const ok = F(rt.fbS, [rt.t.SC], rt.t.SD) && F(rt.fbS2, [rt.t.SC2], rt.t.SD2) && F(rt.fbF, [rt.t.FN, rt.t.FC, rt.t.FB, rt.t.FX], rt.t.FD) && F(rt.fbT, [rt.t.TH], null) && F(rt.fbM, [rt.t.MN, null, rt.t.MB], rt.t.MD) && F(rt.fbC, [rt.t.MC], null) && F(rt.fbB, [rt.t.BN], rt.t.BD);
    if (!rt.fbH) rt.fbH = gl.createFramebuffer(); rt.hok = rt.ph ? F(rt.fbH, [rt.hz], null) : false;
    gl.bindFramebuffer(gl.FRAMEBUFFER, hd.on ? hd.fb : null);
    if (!ok) { console.warn('사실적 투명: 판을 만들지 못해 보통 반투명으로 그립니다'); rt.ok = 0; return false; }
    rt.w = w; rt.h = h; return true;
  }
  function g3RtFront(vp, nf, nb, up) {   // 1 = 이 프레임은 투명체를 따로 (장면 판에 그리기 시작)
    flush(); if (!rtInit()) return 0;
    const F = new Float32Array(memOf().buffer, up, 548), w = gl.drawingBufferWidth, h = gl.drawingBufferHeight; if (!rtSize(w, h)) return 0;
    const nm = F[363] | 0; rt.jx = F[545]; rt.jy = F[546]; rt.near = u8().slice(vp, vp + (nf + nb + nm) * 40); rtBufs(rt.near, nf, nb, nm, F, w, h);
    // 장면 판: 투명하게 비움 → 붙박이 · 흘려 보내는 3D 가 여기에 (알파 = 미리 곱한 꼴) · 합성할 때 원래 화면 (배경 · 2D) 위에 얹음
    gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbS); gl.clearColor(0, 0, 0, 0); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    gl.enable(gl.BLEND); gl.depthFunc(gl.LEQUAL); gl.bindVertexArray(null); gl.bindBuffer(gl.ARRAY_BUFFER, vb); gl.useProgram(prog);
    gl.activeTexture(gl.TEXTURE3); gl.bindTexture(gl.TEXTURE_2D, rt.t.FN); gl.activeTexture(gl.TEXTURE0);
    rt.active = true; rt.nf = nf; rt.nb = nb; rt.mro = F[362]; rt.F = F.slice(0, 4); rt.tr = F[76]; rt.rf = F.slice(280, 292); rt.lt = F.slice(296, 361); rt.nm = nm; return 1;
  }
  // 겹친 유리: 뒤 층 꼭짓점을 받아 둠 (합성 때 먼저 장면에 넣음)
  function g3RtFar(vp, nf, nb, nm) { rt.far = nf > 0 && vp ? { d: u8().slice(vp, vp + (nf + nb + nm) * 40), nf, nb, nm } : null; }
  function rtBufs(data, nf, nb, nm, F, w, h) {   // 앞면 · 뒷면 · 금속 판 (투명체 하나 층)
    gl.bindVertexArray(rt.vao); gl.bindBuffer(gl.ARRAY_BUFFER, rt.vb); gl.bufferData(gl.ARRAY_BUFFER, data, gl.STREAM_DRAW);
    gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbF); gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.COLOR_ATTACHMENT1, gl.COLOR_ATTACHMENT2, gl.COLOR_ATTACHMENT3]); gl.viewport(0, 0, w, h);
    gl.clearColor(0, 0, 0, 0); gl.depthMask(true); gl.clearDepth(1); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT); gl.disable(gl.BLEND); gl.enable(gl.DEPTH_TEST); gl.depthFunc(gl.LESS);
    gl.useProgram(rt.pf); gl.uniform2f(rt.uf.vp, F[0] || w, F[1] || h); gl.uniform2f(rt.uf.jt, rt.jx, rt.jy); gl.uniform4f(rt.uf.pj, F[2], F[3], 1, 1); if (nf) gl.drawArrays(gl.TRIANGLES, 0, nf);
    gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbB); gl.drawBuffers([gl.COLOR_ATTACHMENT0]); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT); if (nb) gl.drawArrays(gl.TRIANGLES, nf, nb);   // (0.10.2) 맨 앞 뒷면 (방향 · 깊이)
    gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbM); gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.NONE, gl.COLOR_ATTACHMENT2]); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT); if (nm) gl.drawArrays(gl.TRIANGLES, nf + nb, nm);   // (0.10.2) 맨 앞 금속만 (유리에 가려져도) → MN · MB
  }
  function g3RtComp() {   // (0.10.2) 겹친 유리: 뒤 층을 장면 판 (SC2) 에 먼저 합성 → 장면 판 바꿔 끼움 → 앞 층 판을 다시 만들어 화면에 합성
    if (rt.far) { const fr = rt.far, sv = { nf: rt.nf, nb: rt.nb, nm: rt.nm }, F = new Float32Array(4); F.set(rt.F);
      rtBufs(fr.d, fr.nf, fr.nb, fr.nm, F, rt.w, rt.h); rt.nf = fr.nf; rt.nb = fr.nb; rt.nm = fr.nm;
      gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbS2); gl.viewport(0, 0, rt.w, rt.h); gl.clearColor(0, 0, 0, 0); gl.clearDepth(1); gl.depthMask(true); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
      g3RtComp1(rt.fbS2);
      [rt.t.SC, rt.t.SC2] = [rt.t.SC2, rt.t.SC]; [rt.t.SD, rt.t.SD2] = [rt.t.SD2, rt.t.SD]; [rt.fbS, rt.fbS2] = [rt.fbS2, rt.fbS];
      rt.nf = sv.nf; rt.nb = sv.nb; rt.nm = sv.nm; rtBufs(rt.near, sv.nf, sv.nb, sv.nm, F, rt.w, rt.h); rt.far = null; }
    g3RtComp1(hd.on ? hd.fb : null);
  }
  function g3RtComp1(target) {   // 두께 → 화면 (또는 target 판) 에 합성 (깊이도 장면 깊이로)
    const w = rt.w, h = rt.h, F = rt.F;
    if (rt.nf - rt.nm > 0) {   // (0.10.2 · 최적화) 유리가 없으면 두께 판을 건너뜀 (금속만 = 쓰지 않음)
    gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbT); gl.viewport(0, 0, w, h); gl.clearColor(0, 0, 0, 0); gl.clear(gl.COLOR_BUFFER_BIT); gl.disable(gl.DEPTH_TEST); gl.enable(gl.BLEND); gl.blendFunc(gl.ONE, gl.ONE);
    gl.activeTexture(gl.TEXTURE4); gl.bindTexture(gl.TEXTURE_2D, rt.t.SD);
    gl.useProgram(rt.pt); gl.uniform2f(rt.ut.vp, F[0] || w, F[1] || h); gl.uniform2f(rt.ut.jt, rt.jx, rt.jy); gl.uniform4f(rt.ut.pj, F[2], F[3], 1, 1); gl.bindVertexArray(rt.vao); gl.drawArrays(gl.TRIANGLES, 0, rt.nf + rt.nb); }
    const hz = false && rt.hok && rt.nf - rt.nm > 0;   // (0.10.2) 기본 끔 — 사용자 PC 에서 켜면 느렸음
    if (hz) {   // (0.10.2 · 최적화) 칸마다 가장 가까운 장면 깊이
      gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbH); gl.viewport(0, 0, rt.hw, rt.hh); gl.disable(gl.BLEND); gl.disable(gl.DEPTH_TEST);
      gl.activeTexture(gl.TEXTURE4); gl.bindTexture(gl.TEXTURE_2D, rt.t.SD); gl.useProgram(rt.ph); gl.uniform2f(rt.uh.vp, w, h); gl.uniform2f(rt.uh.ab, F[2], F[3]); gl.bindVertexArray(rt.qvao); gl.drawArrays(gl.TRIANGLES, 0, 3); }
    gl.bindFramebuffer(gl.FRAMEBUFFER, target); gl.viewport(0, 0, w, h);
    gl.activeTexture(gl.TEXTURE3); gl.bindTexture(gl.TEXTURE_2D, hz ? rt.hz : null);
    ['SC', 'SD', 'TH', 'FN', 'FC', 'FB'].forEach((k, i) => { gl.activeTexture(gl.TEXTURE4 + i); gl.bindTexture(gl.TEXTURE_2D, rt.t[k]); });
    gl.activeTexture(gl.TEXTURE10); gl.bindTexture(gl.TEXTURE_2D, rt.mro > 0.5 && mr.tc ? mr.tc : null); gl.activeTexture(gl.TEXTURE11); gl.bindTexture(gl.TEXTURE_2D, rt.t.MN); gl.activeTexture(gl.TEXTURE12); gl.bindTexture(gl.TEXTURE_2D, rt.t.MB); gl.activeTexture(gl.TEXTURE14); gl.bindTexture(gl.TEXTURE_2D, rt.t.BN); gl.activeTexture(gl.TEXTURE15); gl.bindTexture(gl.TEXTURE_2D, rt.t.FX); gl.activeTexture(gl.TEXTURE0);   // (0.10.2) 평면 거울 그림 · 맨 앞 금속
    gl.enable(gl.BLEND); gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA); gl.enable(gl.DEPTH_TEST); gl.depthFunc(gl.ALWAYS); gl.depthMask(true);
    gl.useProgram(rt.pc); gl.uniform3f(rt.uc.uHS, rt.hw || 1, rt.hh || 1, hz ? 1 : 0); gl.uniform1f(rt.uc.uMRo, rt.mro > 0.5 && mr.tc ? 1 : 0); gl.uniform2f(rt.uc.uVp, w, h); gl.uniform2f(rt.uc.uAB, F[2], F[3]); gl.uniform1f(rt.uc.uF, rt.f3); gl.uniform1f(rt.uc.uTr, rt.tr > 0 || rt.tr === 0 ? rt.tr : 1); const rf = rt.rf; gl.uniform3f(rt.uc.uUp, rf[0], rf[1], rf[2]); gl.uniform3f(rt.uc.uLc, rf[3], rf[4], rf[5]); gl.uniform3f(rt.uc.uSk, rf[6], rf[7], rf[8]); gl.uniform3f(rt.uc.uGr, rf[9], rf[10], rf[11]); { const lt = rt.lt, nl = lt[0] | 0, L4 = new Float32Array(64); for (let i = 0; i < nl; i++) { const b = 1 + i * 8; L4[i * 8] = lt[b]; L4[i * 8 + 1] = lt[b + 1]; L4[i * 8 + 2] = lt[b + 2]; L4[i * 8 + 3] = lt[b + 6]; L4[i * 8 + 4] = lt[b + 3]; L4[i * 8 + 5] = lt[b + 4]; L4[i * 8 + 6] = lt[b + 5]; } gl.uniform1i(rt.uc.uLn, nl); if (nl) gl.uniform4fv(rt.uc.uLq, L4.subarray(0, nl * 8)); } gl.bindVertexArray(rt.qvao);
    if (rt.nm > 0) {   // (0.10.2) 1 단계: 맨 앞 금속의 반사 · 반짝임까지 끝난 색 → MC (유리 너머로 비칠 때 그대로)
      gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbC); gl.disable(gl.BLEND); gl.disable(gl.DEPTH_TEST); gl.uniform1f(rt.uc.uPh, 1); gl.drawArrays(gl.TRIANGLES, 0, 3);
      gl.bindFramebuffer(gl.FRAMEBUFFER, target); gl.enable(gl.BLEND); gl.enable(gl.DEPTH_TEST); }
    gl.uniform1f(rt.uc.uPh, 0); gl.activeTexture(gl.TEXTURE13); gl.bindTexture(gl.TEXTURE_2D, rt.t.MC); gl.activeTexture(gl.TEXTURE0); gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.depthFunc(gl.LEQUAL); gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    for (let i = 4; i < 16; i++) { gl.activeTexture(gl.TEXTURE0 + i); gl.bindTexture(gl.TEXTURE_2D, null); } gl.activeTexture(gl.TEXTURE3); gl.bindTexture(gl.TEXTURE_2D, rt.t.FN); gl.activeTexture(gl.TEXTURE0);
    rt.active = false;
  }
  // 평면 반사: 거울 건너편 카메라로 그리는 동안 이 판에 (색 · 깊이) — 합성에서 거울 화소가 그대로 가져감
  const mr = { fb: null, tc: null, td: null, w: 0, h: 0 };
  function g3Mir(on, r, g, b) {
    flush();
    if (!on) { gl.bindFramebuffer(gl.FRAMEBUFFER, null); return 1; }
    const w = gl.drawingBufferWidth, h = gl.drawingBufferHeight;
    if (!mr.fb) { mr.fb = gl.createFramebuffer(); mr.tc = gl.createTexture(); mr.td = gl.createTexture(); }
    if (mr.w !== w || mr.h !== h) {
      gl.activeTexture(gl.TEXTURE4); gl.bindTexture(gl.TEXTURE_2D, mr.tc); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.bindTexture(gl.TEXTURE_2D, mr.td); gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH_COMPONENT24, w, h, 0, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT, null);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.bindTexture(gl.TEXTURE_2D, null); gl.activeTexture(gl.TEXTURE0);
      gl.bindFramebuffer(gl.FRAMEBUFFER, mr.fb); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, mr.tc, 0); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, mr.td, 0);
      if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) { gl.bindFramebuffer(gl.FRAMEBUFFER, null); mr.fb = null; mr.tc = null; return 0; }
      mr.w = w; mr.h = h; }
    gl.bindFramebuffer(gl.FRAMEBUFFER, mr.fb); gl.viewport(0, 0, w, h); gl.clearColor(r / 255, g / 255, b / 255, 1); gl.depthMask(true); gl.clearDepth(1); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    return 1;
  }
  // opx.setBloom — 3D 그림을 베껴 밝은 곳만 반 크기로 → 줄이며 번짐 → 키우며 더함 → 화면에 더해 섞음 (네이티브 blGL 과 같은 식)
  const bl = { ok: null, w: 0, h: 0, L: 0, t: [], fb: null, p: {}, vao: null };
  function blInit() {
    if (bl.ok !== null) return bl.ok; bl.ok = false;
    const sh = (t, src) => { const x = gl.createShader(t); gl.shaderSource(x, src); gl.compileShader(x); if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(x)); return x; };
    const VS = '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n', HD = '#version 300 es\nprecision highp float; uniform sampler2D uS; uniform vec2 uSrc, uDst, uTh; uniform float uK; out vec4 o;\n';
    const FS = {
      p0: HD + 'vec3 pf(vec3 c) { float br = max(c.r, max(c.g, c.b)); if (!(c.r + c.g + c.b < 1e4)) return vec3(0.0); float sf = clamp(br - uTh.x + uTh.y, 0.0, 2.0 * uTh.y); sf = sf * sf / (4.0 * uTh.y + 1e-4); return c * (max(sf, br - uTh.x) / max(br, 1e-4)); }\n'
        + 'void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 0.5 / uSrc; o = vec4(0.25 * (pf(texture(uS, uv - h).rgb) + pf(texture(uS, uv + vec2(h.x, -h.y)).rgb) + pf(texture(uS, uv + vec2(-h.x, h.y)).rgb) + pf(texture(uS, uv + h).rgb)), 1.0); }\n',
      pd: HD + 'void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 1.0 / uSrc; vec3 c = texture(uS, uv).rgb * 4.0 + texture(uS, uv - h).rgb + texture(uS, uv + h).rgb + texture(uS, uv + vec2(h.x, -h.y)).rgb + texture(uS, uv - vec2(h.x, -h.y)).rgb; o = vec4(c / 8.0, 1.0); }\n',
      pu: HD + 'void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 0.5 / uSrc; vec3 c = texture(uS, uv + vec2(-2.0 * h.x, 0.0)).rgb + texture(uS, uv + vec2(2.0 * h.x, 0.0)).rgb + texture(uS, uv + vec2(0.0, 2.0 * h.y)).rgb + texture(uS, uv + vec2(0.0, -2.0 * h.y)).rgb'
        + ' + 2.0 * (texture(uS, uv + h).rgb + texture(uS, uv - h).rgb + texture(uS, uv + vec2(h.x, -h.y)).rgb + texture(uS, uv + vec2(-h.x, h.y)).rgb); o = vec4(c / 12.0, 1.0); }\n',
      pc: HD + 'void main() { o = vec4(texture(uS, gl_FragCoord.xy / uDst).rgb * uK, 1.0); }\n' };
    try {
      for (const k in FS) { const p = gl.createProgram(); gl.attachShader(p, sh(gl.VERTEX_SHADER, VS)); gl.attachShader(p, sh(gl.FRAGMENT_SHADER, FS[k])); gl.bindAttribLocation(p, 0, 'aQ'); gl.linkProgram(p); if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return false;
        bl.p[k] = { p, uS: gl.getUniformLocation(p, 'uS'), uSrc: gl.getUniformLocation(p, 'uSrc'), uDst: gl.getUniformLocation(p, 'uDst'), uTh: gl.getUniformLocation(p, 'uTh'), uK: gl.getUniformLocation(p, 'uK') }; }
    } catch (e) { return false; }
    bl.fb = gl.createFramebuffer(); bl.vao = gl.createVertexArray(); gl.bindVertexArray(bl.vao); const b = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, b);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW); gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 8, 0); gl.bindVertexArray(null);
    for (let i = 0; i < 8; i++) bl.t.push(gl.createTexture());
    return (bl.ok = true);
  }
  function blPass(k, src, sw, sh_, dst, dw, dh, K) {
    const P = bl.p[k]; if (dst) gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, dst, 0);
    gl.viewport(0, 0, dw, dh); gl.useProgram(P.p); gl.bindTexture(gl.TEXTURE_2D, src); gl.uniform1i(P.uS, 0);
    gl.uniform2f(P.uSrc, sw, sh_); gl.uniform2f(P.uDst, dw, dh); gl.uniform2f(P.uTh, hd.on ? 1.0 : 0.7, 0.25); gl.uniform1f(P.uK, K); gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
  // opx.setHDR — 3D 를 16 비트 판에 그린 뒤 노출 · 톤매핑해 화면에 (네이티브 hdBegin / hdEnd 와 같은 식 · 판의 값 = 1 을 넘을 수 있는 감마 색)
  const hd = { on: false, ok: null, w: 0, h: 0, xi: 0, xn: false, xt: 0, p: {} };
  function hdInit() {
    if (hd.ok !== null) return hd.ok; hd.ok = false; if (!g3.v2 || !g3Init() || !blInit() || !gl.getExtension('EXT_color_buffer_float')) return false; gl.getExtension('OES_texture_float_linear');
    const sh = (t, src) => { const x = gl.createShader(t); gl.shaderSource(x, src); gl.compileShader(x); if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(x)); return x; };
    const VS = '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n', H = '#version 300 es\nprecision highp float; uniform sampler2D uS, uX; uniform vec2 uDst; uniform float uE; uniform int uTm; out vec4 o;\n';
    const FS = {
      t: H + 'void main() { vec3 c = pow(max(texture(uS, gl_FragCoord.xy / uDst).rgb, vec3(0.0)), vec3(2.2)); float e = uE > 0.0 ? uE : texture(uX, vec2(0.5)).r; c *= e;\n'
        + '  if (uTm == 1) { float p = max(c.r, max(c.g, c.b)); if (p > 0.6) { float q = 1.0 - 0.16 / (p - 0.2); c = mix(c * (q / p), vec3(q), 1.0 - 1.0 / (0.15 * (p - q) + 1.0)); } }\n'
        + '  else if (uTm == 2) { c = c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14); }\n'
        + '  o = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0); }\n',
      l: H + 'void main() { vec2 uv = gl_FragCoord.xy / uDst; float s = 0.0; for (int y = 0; y < 2; y++) for (int x = 0; x < 2; x++) { vec3 c = pow(max(texture(uS, uv + (vec2(float(x), float(y)) - 0.5) * 0.5 / uDst).rgb, vec3(0.0)), vec3(2.2)); s += log(max(dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-3)); } o = vec4(s * 0.25); }\n',
      x: H + 'void main() { float e = clamp(0.2 / exp(textureLod(uS, vec2(0.5), 6.0).r), 0.25, 6.0); o = vec4(mix(texture(uX, vec2(0.5)).r, e, uE)); }\n' };
    try { for (const k in FS) { const p = gl.createProgram(); gl.attachShader(p, sh(gl.VERTEX_SHADER, VS)); gl.attachShader(p, sh(gl.FRAGMENT_SHADER, FS[k])); gl.bindAttribLocation(p, 0, 'aQ'); gl.linkProgram(p); if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return false;
        const U = { p }; for (const n of ['uS', 'uX', 'uDst', 'uE', 'uTm']) U[n] = gl.getUniformLocation(p, n); hd.p[k] = U; } } catch (e) { console.warn('HDR:', e.message); return false; }
    hd.fb = gl.createFramebuffer(); hd.f2 = gl.createFramebuffer(); hd.t = gl.createTexture(); hd.d = gl.createTexture(); hd.l = gl.createTexture(); hd.x = [gl.createTexture(), gl.createTexture()]; return (hd.ok = true);
  }
  function hdQuad(k, s, x, w, h, e, tm) { const U = hd.p[k]; gl.useProgram(U.p); gl.viewport(0, 0, w, h); gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, x); gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, s);
    gl.uniform1i(U.uS, 0); gl.uniform1i(U.uX, 1); gl.uniform2f(U.uDst, w, h); gl.uniform1f(U.uE, e); gl.uniform1i(U.uTm, tm); gl.drawArrays(gl.TRIANGLES, 0, 3); }
  function hdPass(on, tone, expo) {
    flush(); const w = gl.drawingBufferWidth, h = gl.drawingBufferHeight;
    if (on) {
      if (w < 16 || h < 16 || !hdInit()) return 0; gl.activeTexture(gl.TEXTURE0);
      const T = (t, f, W_, H_, fl) => { const dp = f === gl.DEPTH24_STENCIL8; gl.bindTexture(gl.TEXTURE_2D, t); gl.texImage2D(gl.TEXTURE_2D, 0, f, W_, H_, 0, dp ? gl.DEPTH_STENCIL : gl.RGBA, dp ? gl.UNSIGNED_INT_24_8 : gl.HALF_FLOAT, null);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, fl); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE); };
      if (hd.w !== w || hd.h !== h) { T(hd.t, gl.RGBA16F, w, h, gl.NEAREST); T(hd.d, gl.DEPTH24_STENCIL8, w, h, gl.NEAREST); T(hd.l, gl.RGBA16F, 64, 64, gl.NEAREST_MIPMAP_NEAREST); T(hd.x[0], gl.RGBA16F, 1, 1, gl.NEAREST); T(hd.x[1], gl.RGBA16F, 1, 1, gl.NEAREST); hd.w = w; hd.h = h; hd.xn = false; gl.bindTexture(gl.TEXTURE_2D, null);
        gl.bindFramebuffer(gl.FRAMEBUFFER, hd.fb); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, hd.t, 0); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_STENCIL_ATTACHMENT, gl.TEXTURE_2D, hd.d, 0);
        if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) { gl.bindFramebuffer(gl.FRAMEBUFFER, null); hd.ok = false; return 0; } }
      gl.disable(gl.SCISSOR_TEST); gl.bindFramebuffer(gl.FRAMEBUFFER, hd.fb); gl.bindTexture(gl.TEXTURE_2D, null);
      // 화면 (배경 · 하늘) 을 판으로: 캔버스가 다중 표본이면 blit 이 안 되므로 텍스쳐로 베껴 그림
      if (!hd.s) hd.s = gl.createTexture(); gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.bindTexture(gl.TEXTURE_2D, hd.s); gl.copyTexImage2D(gl.TEXTURE_2D, 0, gl.RGB, 0, 0, w, h, 0); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.bindFramebuffer(gl.FRAMEBUFFER, hd.fb); gl.disable(gl.DEPTH_TEST); gl.disable(gl.BLEND); gl.bindVertexArray(bl.vao); hdQuad('t', hd.s, null, w, h, 1, 0);
      hd.on = true;
    } else {
      gl.disable(gl.DEPTH_TEST); gl.disable(gl.BLEND); gl.disable(gl.SCISSOR_TEST); gl.depthMask(false); gl.bindVertexArray(bl.vao);
      if (expo <= 0) { const t = performance.now(), dt = Math.max(0, Math.min(0.5, (t - hd.xt) / 1000)); hd.xt = t; const A = x => gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, x, 0);
        gl.bindFramebuffer(gl.FRAMEBUFFER, hd.f2); A(hd.l); hdQuad('l', hd.t, null, 64, 64, 0, 0); gl.bindTexture(gl.TEXTURE_2D, hd.l); gl.generateMipmap(gl.TEXTURE_2D); A(hd.x[1 - hd.xi]); hdQuad('x', hd.l, hd.x[hd.xi], 1, 1, hd.xn ? 1 - Math.exp(-1.6 * dt) : 1, 0); hd.xi = 1 - hd.xi; hd.xn = true; } else hd.xn = false;
      gl.bindFramebuffer(gl.FRAMEBUFFER, null); hdQuad('t', hd.t, hd.x[hd.xi], w, h, expo, tone); gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, null); gl.activeTexture(gl.TEXTURE0); hd.on = false; gl.depthMask(true);
    }
    gl.bindTexture(gl.TEXTURE_2D, null); gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA); gl.bindVertexArray(null); gl.bindBuffer(gl.ARRAY_BUFFER, vb); gl.useProgram(prog); gl.viewport(0, 0, W, H); return 1;
  }
  const cgS = { p: null, t: null, w: 0, h: 0, U: {} };
  function cgPass(ptr) {   // (0.10.2) 색 보정 (dis. · oje. setBright 등) — 화면을 베껴 한 번에 고쳐 그림 · 네이티브 GL 과 같은 식
    if (!gl || !g3.v2) return 0; flush(); if (!blInit()) return 0;
    if (!cgS.p) { const sh = (t, src) => { const x = gl.createShader(t); gl.shaderSource(x, src); gl.compileShader(x); return gl.getShaderParameter(x, gl.COMPILE_STATUS) ? x : null; };
      const v = sh(gl.VERTEX_SHADER, '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n'), f = sh(gl.FRAGMENT_SHADER, '#version 300 es\nprecision highp float; uniform sampler2D uS; uniform vec4 uVp, uA, uB; uniform vec3 uT; out vec4 o;\n'
        + 'void main() { vec2 uv = (gl_FragCoord.xy - uVp.xy) / uVp.zw; vec3 c = texture(uS, uv).rgb * uA.x; c = (c - 0.5) * uA.y + 0.5;\n'
        + '  float l = dot(c, vec3(0.299, 0.587, 0.114)); c = mix(vec3(l), c, uA.z); c *= vec3(1.0 + 0.2 * uA.w, 1.0 + 0.03 * uA.w, 1.0 - 0.2 * uA.w);\n'
        + '  c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / uB.x)); c = mix(c, c * uT, uB.y); float d = length(uv - 0.5) * 1.41421; c *= 1.0 - uB.z * smoothstep(uB.w, uB.w + 0.6, d);\n'
        + '  o = vec4(clamp(c, 0.0, 1.0), 1.0); }\n');
      if (!v || !f) return 0; const p = gl.createProgram(); gl.attachShader(p, v); gl.attachShader(p, f); gl.bindAttribLocation(p, 0, 'aQ'); gl.linkProgram(p); if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return 0;
      cgS.p = p; for (const n of ['uS', 'uVp', 'uA', 'uB', 'uT']) cgS.U[n] = gl.getUniformLocation(p, n); cgS.t = gl.createTexture(); }
    const vp = gl.getParameter(gl.VIEWPORT), w = vp[2], h = vp[3]; if (w < 1 || h < 1) return 0;
    const F = new Float32Array(memOf().buffer, ptr, 12);
    gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, cgS.t);
    if (cgS.w !== w || cgS.h !== h) { gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB8, w, h, 0, gl.RGB, gl.UNSIGNED_BYTE, null); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE); cgS.w = w; cgS.h = h; }
    gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, vp[0], vp[1], w, h);
    gl.disable(gl.BLEND); gl.disable(gl.DEPTH_TEST); gl.disable(gl.SCISSOR_TEST);
    gl.useProgram(cgS.p); gl.uniform1i(cgS.U.uS, 0); gl.uniform4f(cgS.U.uVp, vp[0], vp[1], w, h); gl.uniform4f(cgS.U.uA, F[0], F[1], F[2], F[3]); gl.uniform4f(cgS.U.uB, F[4], F[5], F[6], F[7]); gl.uniform3f(cgS.U.uT, F[8], F[9], F[10]);
    gl.bindVertexArray(bl.vao); gl.drawArrays(gl.TRIANGLES, 0, 3); gl.bindVertexArray(null);
    gl.bindTexture(gl.TEXTURE_2D, null); gl.useProgram(prog); gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    return 1;
  }
  const FXP = [];   // oje.setShader("파일") — 네이티브 fxApply 와 같음 (파일의 vec3 shader(vec3 color, vec2 uv))
  function fxPass(id, src, n, t, er, cap) {
    if (!gl || !g3.v2) return 0;
    if (src) {
      FXP[id] = null; const fail = m => { const b = new TextEncoder().encode(m || ''); const k = Math.min(b.length, cap - 1); u8().set(b.subarray(0, k), er); u8()[er + k] = 0; return 0; };
      if (!blInit()) return fail('WebGL2');
      const u = new TextDecoder().decode(u8().slice(src, src + n)).replace(/\btexture2D\b/g, 'texture');
      const sh = (ty, x) => { const o = gl.createShader(ty); gl.shaderSource(o, x); gl.compileShader(o); return o; };
      const v = sh(gl.VERTEX_SHADER, '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n');
      const f = sh(gl.FRAGMENT_SHADER, '#version 300 es\nprecision highp float; precision highp int; uniform sampler2D uS; uniform vec4 uVp; uniform vec2 size; uniform float time; out vec4 oC_;\nvec3 screen(vec2 uv) { return texture(uS, clamp(uv, 0.0, 1.0)).rgb; }\n#line 1\n' + u
        + '\nvoid main() { vec2 uv = (gl_FragCoord.xy - uVp.xy) / uVp.zw; oC_ = vec4(clamp(shader(texture(uS, uv).rgb, uv), 0.0, 1.0), 1.0); }\n');
      if (!gl.getShaderParameter(f, gl.COMPILE_STATUS)) return fail(gl.getShaderInfoLog(f));
      const p = gl.createProgram(); gl.attachShader(p, v); gl.attachShader(p, f); gl.bindAttribLocation(p, 0, 'aQ'); gl.linkProgram(p); if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return fail(gl.getProgramInfoLog(p));
      const U = {}; for (const k of ['uS', 'uVp', 'size', 'time']) U[k] = gl.getUniformLocation(p, k); FXP[id] = { p, U }; return 1;
    }
    const X = FXP[id]; if (!X) return 0; flush(); const vp = gl.getParameter(gl.VIEWPORT), w = vp[2], h = vp[3]; if (w < 1 || h < 1) return 0;
    if (!cgS.t) cgS.t = gl.createTexture(); gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, cgS.t);
    if (cgS.w !== w || cgS.h !== h) { gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB8, w, h, 0, gl.RGB, gl.UNSIGNED_BYTE, null); for (const k of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, k, gl.NEAREST); for (const k of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, k, gl.CLAMP_TO_EDGE); cgS.w = w; cgS.h = h; }
    gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, vp[0], vp[1], w, h); gl.disable(gl.BLEND); gl.disable(gl.DEPTH_TEST); gl.disable(gl.SCISSOR_TEST);
    gl.useProgram(X.p); gl.uniform1i(X.U.uS, 0); gl.uniform4f(X.U.uVp, vp[0], vp[1], w, h); gl.uniform2f(X.U.size, w, h); gl.uniform1f(X.U.time, t);
    gl.bindVertexArray(bl.vao); gl.drawArrays(gl.TRIANGLES, 0, 3); gl.bindVertexArray(null); gl.bindTexture(gl.TEXTURE_2D, null); gl.useProgram(prog); gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA); return 1;
  }
  // opx.setAO — 네이티브 aoGL 과 같은 식: 캔버스 깊이를 FBO 로 옮겨 (blit) 반 크기 가림 판 → 4 곳 평균을 곱해 섞음
  const ao = { ok: null, w: 0, h: 0, fbD: null, rbD: null, tD: null, tA: null, fbA: null, pA: null, pC: null, UA: {}, UC: {} };
  function aoInit() {
    if (ao.ok !== null) return ao.ok; ao.ok = false; if (!blInit()) return false;
    const sh = (t, src) => { const x = gl.createShader(t); gl.shaderSource(x, src); gl.compileShader(x); if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) { console.warn(gl.getShaderInfoLog(x)); return null; } return x; };
    const VS = '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n';
    const FA = '#version 300 es\nprecision highp float; uniform highp sampler2D uD; uniform vec2 uVp, uAB, uDst; uniform float uF, uR, uK; out vec4 o;\n'
      + 'float lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n'
      + 'vec3 vp(vec2 p) { p = floor(p) + 0.5; float z = lz(texture(uD, p / uVp).r); return vec3((p - uVp * 0.5) / uF * z, z); }\n'
      + 'void main() { vec2 px = floor(gl_FragCoord.xy / uDst * uVp) + 0.5; float d0 = texture(uD, px / uVp).r; if (d0 >= 0.99999) { o = vec4(1.0); return; }\n'
      + ' vec3 P = vp(px), a1 = vp(px + vec2(1.0, 0.0)) - P, a2 = P - vp(px - vec2(1.0, 0.0)), b1 = vp(px + vec2(0.0, 1.0)) - P, b2 = P - vp(px - vec2(0.0, 1.0));\n'
      + ' vec3 Px = abs(a1.z) < abs(a2.z) ? a1 : a2, Py = abs(b1.z) < abs(b2.z) ? b1 : b2; vec3 n = normalize(cross(Px, Py)); if (dot(n, P) > 0.0) n = -n;\n'
      + ' if (uK < 0.0) { o = vec4(fract(P.z / 4.0), fract(P.z), n.y * 0.5 + 0.5, 1.0); return; }\n'
      + ' float rp = uR * uF / P.z; float ez = clamp(log2(P.z + 1.0) / 14.0, 0.0, 0.999) * 255.0; vec3 E = vec3(floor(ez) / 255.0, fract(ez), 1.0); if (rp < 1.5) { o = vec4(1.0, E); return; } rp = min(rp, 120.0);\n'
      + ' vec2 g4 = mod(floor(gl_FragCoord.xy), 4.0); float an = 6.2831853 * fract((g4.x * 4.0 + g4.y) * 0.4375 + 0.03), rj = fract((g4.x * 4.0 + g4.y) * 0.8125 + 0.03), a = 0.0;\n'
      + ' for (int i = 0; i < 12; i++) { float t = (float(i) + rj) / 12.0, g = an + float(i) * 2.3999632; vec2 of = vec2(cos(g), sin(g)) * rp * t; vec3 Q = vp(px + of), v = Q - P; float vv = dot(v, v);\n'
      + '  a += max(0.0, dot(v, n) - 0.004 * P.z) / (vv + 0.01) * (1.0 - smoothstep(uR * uR, 4.0 * uR * uR, vv)); }\n'
      + ' a = clamp(1.0 - uK * uR * a / 12.0, 0.0, 1.0); a = 0.22 + 0.78 * a * a; a = mix(a, 1.0, smoothstep(60.0, 120.0, P.z)); o = vec4(a, E); }\n';
    const FC = '#version 300 es\nprecision highp float; uniform highp sampler2D uS, uD; uniform vec2 uSrc, uDst, uAB; out vec4 o;\n'   // 4 × 4 칸 평균 · 깊이가 다른 칸은 뺌 (render.c 와 같은 식)
      + 'void main() { float d = texture(uD, gl_FragCoord.xy / uDst).r; if (d >= 0.99999) { o = vec4(1.0); return; } float z = uAB.y / ((2.0 * d - 1.0) - uAB.x), e0 = log2(z + 1.0) / 14.0 * 255.0, sw = 1e-4, sa = 1e-4;\n'
      + '  vec2 b = floor(gl_FragCoord.xy / uDst * uSrc - 1.5); for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { vec3 t = texture(uS, (b + vec2(float(i), float(j)) + 0.5) / uSrc).rgb; float w = max(0.0, 1.0 - abs(t.g * 255.0 + t.b - e0) * 2.5); sw += w; sa += w * t.r; } o = vec4(vec3(sa / sw), 1.0); }\n';
    const mk = (fs, names, U) => { const v = sh(gl.VERTEX_SHADER, VS), f = sh(gl.FRAGMENT_SHADER, fs); if (!v || !f) return null; const p = gl.createProgram(); gl.attachShader(p, v); gl.attachShader(p, f); gl.bindAttribLocation(p, 0, 'aQ'); gl.linkProgram(p);
      if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return null; for (const k of names) U[k] = gl.getUniformLocation(p, k); return p; };
    ao.pA = mk(FA, ['uD', 'uVp', 'uAB', 'uDst', 'uF', 'uR', 'uK'], ao.UA); ao.pC = mk(FC, ['uS', 'uD', 'uAB', 'uSrc', 'uDst'], ao.UC); if (!ao.pA || !ao.pC) return false;
    ao.fbD = gl.createFramebuffer(); ao.fbA = gl.createFramebuffer(); ao.tD = gl.createTexture(); ao.tA = gl.createTexture(); ao.rbC = gl.createRenderbuffer();
    return (ao.ok = true);
  }
  function aoGL(w, h, F) {
    if (w < 16 || h < 16 || !aoInit()) return;
    const hw = (w + 1) >> 1, hh = (h + 1) >> 1, ofb = gl.getParameter(gl.FRAMEBUFFER_BINDING); gl.activeTexture(gl.TEXTURE0);
    if (ao.w !== w || ao.h !== h) { ao.w = w; ao.h = h;
      gl.bindTexture(gl.TEXTURE_2D, ao.tD); gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH24_STENCIL8, w, h, 0, gl.DEPTH_STENCIL, gl.UNSIGNED_INT_24_8, null);   // 캔버스 깊이 = DEPTH24_STENCIL8 (형식이 같아야 blit)
      for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, p, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.bindRenderbuffer(gl.RENDERBUFFER, ao.rbC); gl.renderbufferStorage(gl.RENDERBUFFER, gl.RGBA8, w, h);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ao.fbD); gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, ao.rbC); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_STENCIL_ATTACHMENT, gl.TEXTURE_2D, ao.tD, 0);
      gl.bindTexture(gl.TEXTURE_2D, ao.tA); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, hw, hh, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, p, gl.LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ao.fbA); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, ao.tA, 0);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ofb); }
    gl.getError();   // 앞의 오류가 아래 확인에 섞이지 않게
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, ofb); gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, ao.fbD);
    gl.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl.DEPTH_BUFFER_BIT, gl.NEAREST);   // 캔버스 깊이 → 깊이 텍스쳐 (형식이 안 맞으면 오류 · 그때는 끔)
    { const e = gl.getError(); if (e !== gl.NO_ERROR) { gl.bindFramebuffer(gl.FRAMEBUFFER, ofb); ao.ok = false; return; } }
    gl.disable(gl.DEPTH_TEST); gl.disable(gl.BLEND); gl.disable(gl.SCISSOR_TEST); gl.depthMask(false); gl.bindVertexArray(bl.vao);
    gl.bindFramebuffer(gl.FRAMEBUFFER, ao.fbA); gl.viewport(0, 0, hw, hh); gl.useProgram(ao.pA); gl.bindTexture(gl.TEXTURE_2D, ao.tD); const A = ao.UA;
    gl.uniform1i(A.uD, 0); gl.uniform2f(A.uVp, w, h); gl.uniform2f(A.uDst, hw, hh); gl.uniform2f(A.uAB, F[561], F[562]); gl.uniform1f(A.uF, F[563]); gl.uniform1f(A.uR, F[564]); gl.uniform1f(A.uK, F[565]);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.bindFramebuffer(gl.FRAMEBUFFER, ofb); gl.viewport(0, 0, w, h); gl.enable(gl.BLEND); if (F[565] < 0) gl.blendFuncSeparate(gl.ONE, gl.ZERO, gl.ZERO, gl.ONE); else gl.blendFuncSeparate(gl.DST_COLOR, gl.ZERO, gl.ZERO, gl.ONE);
    gl.useProgram(ao.pC); gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, ao.tD); gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, ao.tA); gl.uniform1i(ao.UC.uD, 1); gl.uniform2f(ao.UC.uAB, F[561], F[562]); gl.uniform1i(ao.UC.uS, 0); gl.uniform2f(ao.UC.uSrc, hw, hh); gl.uniform2f(ao.UC.uDst, w, h); gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.bindVertexArray(null); gl.bindTexture(gl.TEXTURE_2D, null); gl.depthMask(true);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  }
  // tra.setCloud 구름 그림자 — 네이티브 clGL 과 같은 식: 캔버스 깊이 (aoGL 과 같은 blit) → 자리 되살림 → 해 쪽 구름 평면의 덮임만큼 곱해서 어둡게 (U[576 ~ 592])
  const cl = { ok: null, p: null, U: {}, t: null, key: '' };
  function clGL(w, h, F) {
    if (w < 16 || h < 16 || !aoInit()) return;
    if (cl.ok === null) { cl.ok = false;
      const sh = (t, src) => { const x = gl.createShader(t); gl.shaderSource(x, src); gl.compileShader(x); if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) { console.warn(gl.getShaderInfoLog(x)); return null; } return x; };
      const VS = '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n';
      const FS = '#version 300 es\nprecision highp float; uniform highp sampler2D uD; uniform sampler2D uC; uniform vec2 uVp, uAB, uOf; uniform float uF, uH, uT, uK, uR; uniform vec3 uE, uR3, uU, uFw, uL; out vec4 o;\n'
        + 'void main() { vec2 px = floor(gl_FragCoord.xy) + 0.5; float d0 = texture(uD, px / uVp).r; if (d0 >= 0.99999) { o = vec4(1.0); return; }\n'
        + ' float z = uAB.y / ((2.0 * d0 - 1.0) - uAB.x); vec2 q = (px - uVp * 0.5) / uF * z; vec3 W = uE + uR3 * q.x + uU * q.y + uFw * z;\n'
        + ' float up = uH - W.y; if (up <= 0.0) { o = vec4(1.0); return; }\n'
        + ' vec3 Q = W + uL * (up / uL.y); float a = texture(uC, Q.xz / uT + uOf).a; a *= 1.0 - smoothstep(uR * 0.45, uR, length(W.xz - uE.xz)); o = vec4(vec3(1.0 - uK * a), 1.0); }\n';
      const v = sh(gl.VERTEX_SHADER, VS), f = sh(gl.FRAGMENT_SHADER, FS); if (!v || !f) return; const p = gl.createProgram(); gl.attachShader(p, v); gl.attachShader(p, f); gl.bindAttribLocation(p, 0, 'aQ'); gl.linkProgram(p);
      if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return; for (const k of ['uD', 'uC', 'uVp', 'uAB', 'uOf', 'uF', 'uH', 'uT', 'uK', 'uR', 'uE', 'uR3', 'uU', 'uFw', 'uL']) cl.U[k] = gl.getUniformLocation(p, k);
      cl.p = p; cl.t = gl.createTexture(); cl.ok = true; }
    if (!cl.ok) return;
    const ofb = gl.getParameter(gl.FRAMEBUFFER_BINDING), iw = F[591] | 0, ih = F[592] | 0, pa = (F[589] | 0) + (F[590] | 0) * 65536, key = pa + ':' + iw + 'x' + ih;
    gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, cl.t);
    if (cl.key !== key) { cl.key = key; gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, iw, ih, 0, gl.RGBA, gl.UNSIGNED_BYTE, u8().subarray(pa, pa + iw * ih * 4));
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.REPEAT); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
      gl.generateMipmap(gl.TEXTURE_2D); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); }
    gl.activeTexture(gl.TEXTURE0);
    if (ao.w !== w || ao.h !== h) { ao.w = w; ao.h = h;   // aoGL 과 같은 깊이 판 (크기가 바뀌면 다시 만듦)
      gl.bindTexture(gl.TEXTURE_2D, ao.tD); gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH24_STENCIL8, w, h, 0, gl.DEPTH_STENCIL, gl.UNSIGNED_INT_24_8, null);
      for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, p, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.bindRenderbuffer(gl.RENDERBUFFER, ao.rbC); gl.renderbufferStorage(gl.RENDERBUFFER, gl.RGBA8, w, h);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ao.fbD); gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, ao.rbC); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_STENCIL_ATTACHMENT, gl.TEXTURE_2D, ao.tD, 0);
      const hw = (w + 1) >> 1, hh = (h + 1) >> 1; gl.bindTexture(gl.TEXTURE_2D, ao.tA); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, hw, hh, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, p, gl.LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ao.fbA); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, ao.tA, 0); gl.bindFramebuffer(gl.FRAMEBUFFER, ofb); }
    gl.getError();   // 앞의 오류가 아래 확인에 섞이지 않게
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, ofb); gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, ao.fbD); gl.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl.DEPTH_BUFFER_BIT, gl.NEAREST);
    { const e = gl.getError(); gl.bindFramebuffer(gl.FRAMEBUFFER, ofb); if (e !== gl.NO_ERROR) { cl.ok = false; return; } }
    gl.disable(gl.DEPTH_TEST); gl.disable(gl.SCISSOR_TEST); gl.depthMask(false); gl.bindVertexArray(bl.vao); gl.viewport(0, 0, w, h);
    gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.DST_COLOR, gl.ZERO, gl.ZERO, gl.ONE);
    const U = cl.U; gl.useProgram(cl.p); gl.bindTexture(gl.TEXTURE_2D, ao.tD); gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, cl.t); gl.activeTexture(gl.TEXTURE0);
    gl.uniform1i(U.uD, 0); gl.uniform1i(U.uC, 1); gl.uniform2f(U.uVp, w, h); gl.uniform2f(U.uAB, F[577], F[578]); gl.uniform2f(U.uOf, F[587], F[588]); gl.uniform1f(U.uF, F[579]);
    gl.uniform1f(U.uH, F[580]); gl.uniform1f(U.uT, F[581]); gl.uniform1f(U.uK, F[582]); gl.uniform1f(U.uR, F[583]); gl.uniform3f(U.uL, F[584], F[585], F[586]);
    gl.uniform3f(U.uE, F[6], F[7], F[8]); gl.uniform3f(U.uR3, F[56], F[57], F[58]); gl.uniform3f(U.uU, F[59], F[60], F[61]); gl.uniform3f(U.uFw, F[62], F[63], F[64]);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, null); gl.activeTexture(gl.TEXTURE0); gl.bindVertexArray(null); gl.bindTexture(gl.TEXTURE_2D, null); gl.depthMask(true);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  }
  function bloomGL(w, h, mul = 1) {
    if (w < 16 || h < 16 || !blInit()) return;
    if (bl.w !== w || bl.h !== h || bl.hd !== hd.on) { bl.hd = hd.on;
      let L = 0; while (L < 6 && (w >> (L + 1)) >= 8 && (h >> (L + 1)) >= 8) L++; bl.L = L; bl.w = w; bl.h = h; gl.activeTexture(gl.TEXTURE0);
      for (let i = 0; i <= L; i++) { gl.bindTexture(gl.TEXTURE_2D, bl.t[i]); gl.texImage2D(gl.TEXTURE_2D, 0, hd.on ? gl.RGBA16F : i ? gl.RGBA8 : gl.RGB8, i ? w >> i : w, i ? h >> i : h, 0, hd.on || i ? gl.RGBA : gl.RGB, hd.on ? gl.HALF_FLOAT : gl.UNSIGNED_BYTE, null);   // 0 = 화면 베끼기 (캔버스는 alpha 없음 → RGB)
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE); }
    }
    const L = bl.L; if (L < 2) return;
    const ofb = gl.getParameter(gl.FRAMEBUFFER_BINDING);
    gl.disable(gl.DEPTH_TEST); gl.disable(gl.BLEND); gl.disable(gl.SCISSOR_TEST); gl.depthMask(false); gl.activeTexture(gl.TEXTURE0);
    if (!hd.on) { gl.bindTexture(gl.TEXTURE_2D, bl.t[0]); gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 0, 0, w, h); }   // 16 비트 판은 그대로 읽음 (실수 판 베끼기는 거부하는 브라우저가 있음)
    gl.bindVertexArray(bl.vao); gl.bindFramebuffer(gl.FRAMEBUFFER, bl.fb);
    blPass('p0', hd.on ? hd.t : bl.t[0], w, h, bl.t[1], w >> 1, h >> 1, 1);
    for (let i = 1; i < L; i++) blPass('pd', bl.t[i], w >> i, h >> i, bl.t[i + 1], w >> (i + 1), h >> (i + 1), 1);
    gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.ONE, gl.ONE, gl.ZERO, gl.ONE);
    for (let i = L - 1; i >= 1; i--) blPass('pu', bl.t[i + 1], w >> (i + 1), h >> (i + 1), bl.t[i], w >> i, h >> i, 1);
    gl.bindFramebuffer(gl.FRAMEBUFFER, ofb);
    blPass('pc', bl.t[1], w >> 1, h >> 1, null, w, h, (hd.on ? 1.2 : 4.0) * mul / L);
    gl.bindVertexArray(null); gl.bindTexture(gl.TEXTURE_2D, null); gl.depthMask(true);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  }
  // 화면 후처리의 얇은 그리기 층 (차례 · 셰이더 글은 render/r03p_post.c 가 정함) — 판 번호: 0 ~ 7 = 제 판 · 100 = 깊이 · 101 = 그림자 지도 · −1 = 없음 / 화면
  const px = { p: [], t: [], s: [], fb: null, of: null, d: null, dw: 0, dh: 0, df: null, rb: null };
  function pxProg(k, com, fs) {
    if (!g3.v2 || !blInit()) return 0; const sh = (t, src) => { const x = gl.createShader(t); gl.shaderSource(x, src); gl.compileShader(x); if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) { console.warn('후처리', k, gl.getShaderInfoLog(x)); return null; } return x; };
    const v = sh(gl.VERTEX_SHADER, '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n'), f = sh(gl.FRAGMENT_SHADER, '#version 300 es\nprecision highp float; precision highp int;\n#define TX texture\n#define OUT oC\nout vec4 oC; uniform highp sampler2D uA, uB, uC;\n' + com + fs); if (!v || !f) return 0;
    const p = gl.createProgram(); gl.attachShader(p, v); gl.attachShader(p, f); gl.bindAttribLocation(p, 0, 'aQ'); gl.linkProgram(p); if (!gl.getProgramParameter(p, gl.LINK_STATUS)) { console.warn('후처리', k, gl.getProgramInfoLog(p)); return 0; }
    const U = { p }; for (const n of ['uA', 'uB', 'uC', 'uV', 'uO']) U[n] = gl.getUniformLocation(p, n); px.p[k] = U; return 1;
  }
  function pxTexP(t, near) { gl.bindTexture(gl.TEXTURE_2D, t); const f = near ? gl.NEAREST : gl.LINEAR; gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, f); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, f); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE); }
  function pxBegin(w, h, depth) {
    flush(); if (!blInit()) return 0; px.of = gl.getParameter(gl.FRAMEBUFFER_BINDING); if (!px.fb) px.fb = gl.createFramebuffer(); gl.activeTexture(gl.TEXTURE0);
    if (depth) {   // 깊이를 읽을 수 있는 판으로 (캔버스 · 16 비트 판 모두 DEPTH24_STENCIL8)
      if (!px.d) { px.d = gl.createTexture(); px.df = gl.createFramebuffer(); px.rb = gl.createRenderbuffer(); }
      if (px.dw !== w || px.dh !== h) { px.dw = w; px.dh = h; pxTexP(px.d, true); gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH24_STENCIL8, w, h, 0, gl.DEPTH_STENCIL, gl.UNSIGNED_INT_24_8, null); gl.bindRenderbuffer(gl.RENDERBUFFER, px.rb); gl.renderbufferStorage(gl.RENDERBUFFER, gl.RGBA8, w, h);
        gl.bindFramebuffer(gl.FRAMEBUFFER, px.df); gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, px.rb); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_STENCIL_ATTACHMENT, gl.TEXTURE_2D, px.d, 0); }
      gl.getError(); gl.bindFramebuffer(gl.READ_FRAMEBUFFER, px.of); gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, px.df); gl.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl.DEPTH_BUFFER_BIT, gl.NEAREST); const e = gl.getError(); gl.bindFramebuffer(gl.FRAMEBUFFER, px.of); if (e !== gl.NO_ERROR) return 0;
    }
    gl.disable(gl.DEPTH_TEST); gl.disable(gl.BLEND); gl.disable(gl.SCISSOR_TEST); gl.depthMask(false); gl.bindVertexArray(bl.vao); return 1;
  }
  function pxTex(i, w, h, fmt) {   // 0 = RGBA8 · 1 = RGBA16F · 2 = 화면과 같은 것 (캔버스 = RGB8)
    const f = fmt === 1 || (fmt === 2 && hd.on) ? 1 : fmt === 2 ? 2 : 0, s = px.s[i]; if (s && s[0] === w && s[1] === h && s[2] === f) return 0; px.s[i] = [w, h, f]; if (!px.t[i]) px.t[i] = gl.createTexture(); gl.activeTexture(gl.TEXTURE0); pxTexP(px.t[i], i === 1);
    if (f === 1) { gl.getExtension('EXT_color_buffer_float') || gl.getExtension('EXT_color_buffer_half_float'); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, w, h, 0, gl.RGBA, gl.HALF_FLOAT, null); } else if (f === 2) gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB8, w, h, 0, gl.RGB, gl.UNSIGNED_BYTE, null); else gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    return 1;
  }
  function pxCopy(i, w, h) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, px.of); gl.activeTexture(gl.TEXTURE0);
    if (hd.on) { gl.bindTexture(gl.TEXTURE_2D, null); gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, px.fb); gl.framebufferTexture2D(gl.DRAW_FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, px.t[i], 0); gl.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl.COLOR_BUFFER_BIT, gl.NEAREST); gl.bindFramebuffer(gl.FRAMEBUFFER, px.of); }
    else { gl.bindTexture(gl.TEXTURE_2D, px.t[i]); gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 0, 0, w, h); }
  }
  function pxDraw(k, a, b, c, dst, w, h, mix, V, O, nO) {
    const U = px.p[k], M = memOf().buffer, T = [a, b, c]; for (let i = 2; i >= 0; i--) { gl.activeTexture(gl.TEXTURE0 + i); gl.bindTexture(gl.TEXTURE_2D, T[i] === 100 ? px.d : T[i] === 101 ? (g3.sh ? g3.sh.t : null) : T[i] < 0 ? null : px.t[T[i]]); }
    if (dst < 0) gl.bindFramebuffer(gl.FRAMEBUFFER, px.of); else { gl.bindFramebuffer(gl.FRAMEBUFFER, px.fb); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, px.t[dst], 0); }
    if (mix) { gl.enable(gl.BLEND); if (mix === 2) gl.blendFuncSeparate(gl.ONE, gl.ONE, gl.ZERO, gl.ONE); else gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ZERO, gl.ONE); } else gl.disable(gl.BLEND);
    gl.viewport(0, 0, w, h); gl.useProgram(U.p); gl.uniform1i(U.uA, 0); gl.uniform1i(U.uB, 1); gl.uniform1i(U.uC, 2); gl.uniform4fv(U.uV, new Float32Array(M, V, 128)); if (nO && U.uO) gl.uniform4fv(U.uO, new Float32Array(M, O, nO * 4)); gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
  function pxUp(i, w, h, v) {   // 실수 그림 올리기 (16 비트 판 · 레이저의 번짐 격자)
    px.s[i] = [w, h, 1]; if (!px.t[i]) px.t[i] = gl.createTexture(); gl.activeTexture(gl.TEXTURE0); pxTexP(px.t[i], false); gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false); gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false); gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, w, h, 0, gl.RGBA, gl.FLOAT, new Float32Array(memOf().buffer, v, w * h * 4));
  }
  function pxRect(x, y, w, h) { if (w > 0) { gl.enable(gl.SCISSOR_TEST); gl.scissor(x, y, w, h); } else gl.disable(gl.SCISSOR_TEST); }
  function pxEnd() {
    for (let i = 2; i >= 0; i--) { gl.activeTexture(gl.TEXTURE0 + i); gl.bindTexture(gl.TEXTURE_2D, null); } gl.bindFramebuffer(gl.FRAMEBUFFER, px.of); gl.depthMask(true); gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    gl.bindVertexArray(null); gl.bindBuffer(gl.ARRAY_BUFFER, vb); gl.useProgram(prog); gl.viewport(0, 0, W, H);
  }
  function g3Draw(vbp, nvx, bp, nb, up) {
    flush(); if (!g3Init()) return;
    const m = u8(), F = new Float32Array(memOf().buffer, up, 80), B = new Int32Array(memOf().buffer, bp, nb * 4), U = g3.U, FS_ = new Float32Array(memOf().buffer, up, 720), scD = FS_[378] > 0.5;
    if (scD) { gl.enable(gl.SCISSOR_TEST); gl.scissor(FS_[379], FS_[380], FS_[381], FS_[382]); }
    const w = F[0] || W, h = F[1] || H;
    gl.useProgram(g3.prog); gl.bindVertexArray(g3.vao); gl.bindBuffer(gl.ARRAY_BUFFER, g3.vb); gl.bufferData(gl.ARRAY_BUFFER, m.subarray(vbp, vbp + nvx * 40), gl.STREAM_DRAW);
    gl.viewport(0, 0, w, h); gl.uniform2f(U.uVp, w, h); gl.uniform2f(U.uJt, FS_[545], FS_[546]); gl.uniform4f(U.uPj, F[2], F[3], 1, 1); gl.uniform1f(U.uLb, 0.0);
    const nw = F[4] | 0; gl.uniform1i(U.uWn, nw); gl.uniform1i(U.uWu, F[5] | 0); gl.uniform3f(U.uEye, F[6], F[7], F[8]);
    if (nw) { gl.uniform4fv(U.uWb, F.subarray(12, 28)); gl.uniform4fv(U.uWl, F.subarray(28, 44)); gl.uniform3fv(U.uWc, F.subarray(44, 56)); gl.uniform4f(U.uWq, FS_[596], FS_[597], FS_[598], FS_[599]); gl.uniform4fv(U.uWk, FS_.subarray(600, 616)); gl.uniform4fv(U.uWf, FS_.subarray(616, 712)); }
    gl.enable(gl.DEPTH_TEST); gl.depthFunc(gl.LEQUAL);
    const rtOn = rt.active; rt.f3 = F[65]; g3ShU(U, g3.shF); if (g3.shF) { gl.uniform3f(U.uCe, F[6], F[7], F[8]); gl.uniform3f(U.uCr, F[56], F[57], F[58]); gl.uniform3f(U.uCu, F[59], F[60], F[61]); gl.uniform3f(U.uCf, F[62], F[63], F[64]); gl.uniform3f(U.uCv, w, h, F[65]); }
    for (let pass = 0; pass < (rtOn ? 2 : 1); pass++) {
    if (pass) { g3RtComp(); gl.useProgram(g3.prog); gl.bindVertexArray(g3.vao); gl.viewport(0, 0, w, h); gl.uniform2f(U.uRtV, w, h); }
    else gl.uniform2f(U.uRtV, w, h);
    let bound = -1;
    for (let i = 0; i < nb; i++) {
      const first = B[i * 4], cnt = B[i * 4 + 1], tid = B[i * 4 + 2], fl = B[i * 4 + 3];
      if (pass && !(fl & 512)) continue;   // 합성 뒤에는 투명체 앞의 반투명만
      if ((fl & 8) && !pass) { gl.depthMask(true); gl.clear(gl.DEPTH_BUFFER_BIT); }
      gl.depthMask(!!(fl & 1));
      if (fl & 4) { gl.enable(gl.POLYGON_OFFSET_FILL); gl.polygonOffset(1, 4); } else gl.disable(gl.POLYGON_OFFSET_FILL);
      const t = tid > 0 ? texs[tid] : null;
      if (t && tid !== bound) {
        gl.bindTexture(gl.TEXTURE_2D, t); bound = tid; const ti = g3.ti[tid] || (g3.ti[tid] = { w: 1, h: 1, mip: false, lin: false });
        if (!ti.mip) { gl.generateMipmap(gl.TEXTURE_2D); umipPut(ti); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); if (g3.an > 0) gl.texParameterf(gl.TEXTURE_2D, 0x84FE, g3.an); ti.mip = true; }
        gl.uniform2f(U.uTz, ti.w, ti.h);
      }
      gl.uniform1i(U.uTex, t ? ((fl & 2) ? 2 : 1) : 0); gl.uniform1f(U.uDf, (((fl >> 4) & 31) - 16) / 16);   // (0.10.1) LOD 디더 전환
      gl.uniform1i(U.uRtM, (fl & 512) ? (pass ? 2 : 1) : 0);
      let bm = (fl >> 12) & 7;   // (0.10.2) 섞기 방식: 1 더하기 · 2 곱하기 · 3 스크린 · 5 빼기 = 고정 섞기 · 4 오버레이 · 6 색만 · 7 밝기만 = 그리기 전 화면 복사
      if (bm === 1) gl.blendFuncSeparate(gl.ONE, gl.ONE, gl.ZERO, gl.ONE);
      else if (bm === 2) gl.blendFuncSeparate(gl.DST_COLOR, gl.ZERO, gl.ZERO, gl.ONE);
      else if (bm === 3) gl.blendFuncSeparate(gl.ONE_MINUS_DST_COLOR, gl.ONE, gl.ZERO, gl.ONE);
      else if (bm === 5) { gl.blendEquation(gl.FUNC_REVERSE_SUBTRACT); gl.blendFuncSeparate(gl.ONE, gl.ONE, gl.ZERO, gl.ONE); }
      else if (bm) { const vp = gl.getParameter(gl.VIEWPORT), bw = vp[2], bh = vp[3];
        if (!g3.bmT) g3.bmT = gl.createTexture(); gl.activeTexture(gl.TEXTURE7); gl.bindTexture(gl.TEXTURE_2D, g3.bmT);
        if (g3.bmW !== bw || g3.bmH !== bh || g3.bmD !== hd.on) { g3.bmD = hd.on; if (hd.on) gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, bw, bh, 0, gl.RGBA, gl.HALF_FLOAT, null); else gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB8, bw, bh, 0, gl.RGB, gl.UNSIGNED_BYTE, null); /* 캔버스 alpha:false = RGB (RGBA 로 복사하면 거부) */ gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST); g3.bmW = bw; g3.bmH = bh; }
        if (hd.on) { const cf = gl.getParameter(gl.FRAMEBUFFER_BINDING); gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, hd.f2); gl.framebufferTexture2D(gl.DRAW_FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, g3.bmT, 0); gl.blitFramebuffer(vp[0], vp[1], vp[0] + bw, vp[1] + bh, 0, 0, bw, bh, gl.COLOR_BUFFER_BIT, gl.NEAREST); gl.bindFramebuffer(gl.FRAMEBUFFER, cf); }
        else gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, vp[0], vp[1], bw, bh); gl.activeTexture(gl.TEXTURE0); gl.uniform2f(U.uBv, bw, bh); }
      if (bm) gl.uniform1i(U.uBm, bm);
      gl.drawArrays(gl.TRIANGLES, first, cnt);
      if (bm) { gl.uniform1i(U.uBm, 0); gl.blendEquation(gl.FUNC_ADD); gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA); }
    }
    }
    gl.uniform1i(U.uRtM, 0); if (scD) gl.disable(gl.SCISSOR_TEST);
    gl.disable(gl.POLYGON_OFFSET_FILL); gl.depthMask(true); gl.disable(gl.DEPTH_TEST); gl.uniform1f(U.uDf, 0);
    if (FS_[576] > 0.5) clGL(w, h, FS_);
    if (FS_[560] > 0.5) aoGL(w, h, FS_);
    if (FS_[367] > 0.5) bloomGL(w, h);
    gl.bindVertexArray(null); gl.bindBuffer(gl.ARRAY_BUFFER, vb); gl.useProgram(prog); gl.viewport(0, 0, W, H);
  }
  let gctx = null; const au = { ctx: null, node: null, buf: 0, n: 0, paused: false };
  const glyphCtx = () => { if (gctx) return gctx; const c = typeof OffscreenCanvas !== 'undefined' ? new OffscreenCanvas(8, 8) : doc ? doc.createElement('canvas') : null; gctx = c && c.getContext('2d', { willReadFrequently: true }); return gctx; };
  function glInit() {
    const co = { alpha: false, antialias: true, premultipliedAlpha: false, preserveDrawingBuffer: false };
    gl = cv.getContext('webgl2', co); g3.v2 = !!gl;   // (0.10.1) WebGL2 = glm.setGL() 3D (깊이 · 밉맵) · 없으면 WebGL1 로 2D 만
    if (!gl) gl = cv.getContext('webgl', co);
    if (!gl) throw new Error('WebGL 을 쓸 수 없습니다');
    const sh = (t, src) => { const x = gl.createShader(t); gl.shaderSource(x, src); gl.compileShader(x); if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(x)); return x; };
    prog = gl.createProgram();
    gl.attachShader(prog, sh(gl.VERTEX_SHADER, 'attribute vec2 p;attribute vec4 c;attribute vec2 t;uniform vec2 res;varying vec4 vc;varying vec2 vt;void main(){gl_Position=vec4(p.x/res.x*2.0-1.0,1.0-p.y/res.y*2.0,0.0,1.0);vc=c;vt=t;}'));
    gl.attachShader(prog, sh(gl.FRAGMENT_SHADER, '#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\nuniform sampler2D tex,bd;uniform float use,bm;uniform vec4 md;uniform vec2 bv;varying vec4 vc;varying vec2 vt;vec4 mx(vec4 c){if(bm<1.5||bm>7.5||(bm>2.5&&bm<3.5)||(bm>4.5&&bm<5.5))return vec4(c.rgb*c.a,c.a);if(bm<2.5)return vec4(mix(vec3(1.0),c.rgb,c.a),1.0);vec3 d=texture2D(bd,gl_FragCoord.xy/bv).rgb,s=c.rgb,r,Y=vec3(0.299,0.587,0.114);float ld=dot(d,Y),ls=dot(s,Y);if(bm<4.5)r=mix(2.0*d*s,1.0-2.0*(1.0-d)*(1.0-s),step(0.5,d));else if(bm<6.5)r=s+(ld-ls);else r=d+(ls-ld);return vec4(clamp(r,0.0,1.0),c.a);}void main(){vec4 k=vc*md;if(use>0.5)k*=texture2D(tex,vt);gl_FragColor=bm>0.5?mx(k):k;}'));
    gl.linkProgram(prog); gl.useProgram(prog);
    vb = gl.createBuffer(); ib = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, vb); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ib);
    const ap = gl.getAttribLocation(prog, 'p'), ac = gl.getAttribLocation(prog, 'c'), at = gl.getAttribLocation(prog, 't');
    gl.enableVertexAttribArray(ap); gl.vertexAttribPointer(ap, 2, gl.FLOAT, false, 20, 0);
    gl.enableVertexAttribArray(ac); gl.vertexAttribPointer(ac, 4, gl.UNSIGNED_BYTE, true, 20, 8);
    gl.enableVertexAttribArray(at); gl.vertexAttribPointer(at, 2, gl.FLOAT, false, 20, 12);
    uRes = gl.getUniformLocation(prog, 'res'); uMod = gl.getUniformLocation(prog, 'md'); uUse = gl.getUniformLocation(prog, 'use'); uBmode = gl.getUniformLocation(prog, 'bm'); uBdT = gl.getUniformLocation(prog, 'bv'); gl.uniform1i(gl.getUniformLocation(prog, 'bd'), 7);
    gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
  }
  function flush() {
    if (!gl || !ni) { nv = ni = 0; return; }
    gl.viewport(0, 0, W, H); gl.uniform2f(uRes, W, H);
    const m = bMod.split(',').map(Number); gl.uniform4f(uMod, m[0] / 255, m[1] / 255, m[2] / 255, m[3] / 255);
    gl.uniform1f(uUse, bTex > 0 ? 1 : 0); if (bTex > 0) gl.bindTexture(gl.TEXTURE_2D, texs[bTex]);
    gl.bufferData(gl.ARRAY_BUFFER, BV.subarray(0, nv * 20), gl.STREAM_DRAW); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, BI.subarray(0, ni), gl.STREAM_DRAW);
    if (bBm) bmOn(); gl.drawElements(gl.TRIANGLES, ni, gl.UNSIGNED_SHORT, 0); if (bBm) bmOff();
    nv = ni = 0;
  }
  // 2D 섞기 방식 (optix) — 1 더하기 · 2 곱하기 · 3 스크린 · 5 빼기 · 8 빛 (바탕 × (1 + 색)) = 고정 섞기 · 4 · 6 · 7 = 지금 화면을 베껴 셰이더에서
  function bmOn() {
    gl.uniform1f(uBmode, bBm); const f = (a, b) => gl.blendFuncSeparate(a, b, gl.ZERO, gl.ONE);
    if (bBm === 1) f(gl.ONE, gl.ONE); else if (bBm === 2) f(gl.DST_COLOR, gl.ZERO); else if (bBm === 3) f(gl.ONE_MINUS_DST_COLOR, gl.ONE); else if (bBm === 8) f(gl.DST_COLOR, gl.ONE);
    else if (bBm === 5) { gl.blendEquation(gl.FUNC_REVERSE_SUBTRACT); f(gl.ONE, gl.ONE); }
    else { gl.activeTexture(gl.TEXTURE0 + 7); if (!bdS.t) bdS.t = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, bdS.t);
      if (bdS.w !== W || bdS.h !== H) { gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB, W, H, 0, gl.RGB, gl.UNSIGNED_BYTE, null); for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.NEAREST], [gl.TEXTURE_MAG_FILTER, gl.NEAREST], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v); bdS.w = W; bdS.h = H; }
      gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 0, 0, W, H); gl.uniform2f(uBdT, W, H); gl.activeTexture(gl.TEXTURE0); }
  }
  function bmOff() { gl.uniform1f(uBmode, 0); gl.blendEquation(gl.FUNC_ADD); gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA); }
  function measure() {   // 그리는 픽셀 · 창 (CSS) 크기 — 프레임 사이에만 바꿈 (바꾸면 그림이 지워지므로)
    if (!cv) return;
    const r = cv.getBoundingClientRect(), dpr = (typeof devicePixelRatio !== 'undefined' && devicePixelRatio) || 1;
    CW = Math.max(1, Math.round(r.width)); CH = Math.max(1, Math.round(r.height));
    const pw = Math.max(1, Math.round(r.width * dpr)), ph = Math.max(1, Math.round(r.height * dpr));
    if (cv.width !== pw || cv.height !== ph) { cv.width = pw; cv.height = ph; }
    W = pw; H = ph;
  }
  const on = (t, ev, f, o) => { t.addEventListener(ev, f, o); offs.push(() => t.removeEventListener(ev, f, o)); };
  function attach() {
    if (!cv || !doc) return;
    const win = doc.defaultView;
    on(win, 'keydown', e => { const s = keySym(e.code); if (!s) return; ex.jbw_ev_key(1, s, codeId(e.code), e.repeat ? 1 : 0); if (e.target !== ti.el && /^(Arrow|Space|Tab|Backspace)/.test(e.code)) e.preventDefault(); });
    on(win, 'keyup', e => { const s = keySym(e.code); if (s) ex.jbw_ev_key(0, s, codeId(e.code), 0); });
    on(win, 'blur', () => ex.jbw_ev_window(13));
    const xy = e => { const r = cv.getBoundingClientRect(); return [Math.round(e.clientX - r.left), Math.round(e.clientY - r.top)]; };
    offs.push(() => { if (mlOn()) doc.exitPointerLock?.(); });
    on(cv, 'mousemove', e => { if (mlOn()) { if (e.movementX || e.movementY) ex.jbw_ev_look(e.movementX, e.movementY); return; } const [x, y] = xy(e); ex.jbw_ev_mouse(0, 0, x, y); });
    on(cv, 'mousedown', e => { if (ml.want && !mlOn() && e.button === 0) { mlAsk(); ml.skip = true; return; } const [x, y] = xy(e); ex.jbw_ev_mouse(1, e.button === 0 ? 1 : 3, x, y); });
    on(win, 'mouseup', e => { if (ml.skip && e.button === 0) { ml.skip = false; return; } const [x, y] = xy(e); ex.jbw_ev_mouse(2, e.button === 0 ? 1 : 3, x, y); });
    on(cv, 'mouseenter', () => ex.jbw_ev_window(10)); on(cv, 'mouseleave', () => ex.jbw_ev_window(11));
    const tf = k => e => { e.preventDefault(); const r = cv.getBoundingClientRect(); for (const t of e.changedTouches) ex.jbw_ev_finger(k, t.identifier & 0xffff, (t.clientX - r.left) / r.width, (t.clientY - r.top) / r.height); };
    on(cv, 'touchstart', tf(1), { passive: false }); on(cv, 'touchmove', tf(0), { passive: false }); on(cv, 'touchend', tf(2), { passive: false }); on(cv, 'touchcancel', tf(2), { passive: false });
    let gs = 1, gOn = 0;
    // can.Wheel — 휠 한 칸 = 1 (위 = +) · 터치패드 두 손가락 오므림 · 벌림 (브라우저는 Ctrl + 휠 · Safari 는 gesture) = 1.25 배당 1 칸
    on(cv, 'wheel', e => { e.preventDefault(); let d;
      if (e.ctrlKey && gOn) return;   // Safari 는 gesture 로 받음 (두 번 세지 않게)
      if (e.ctrlKey) d = -e.deltaY / 100 / Math.log(1.25);
      else d = -e.deltaY / (e.deltaMode === 1 ? 3 : e.deltaMode === 2 ? 0.1 : 100);
      if (d) ex.jbw_ev_wheel(d); }, { passive: false });
    on(cv, 'gesturestart', e => { e.preventDefault(); gs = 1; gOn = 1; }); on(cv, 'gestureend', () => { gOn = 0; }); on(cv, 'gesturechange', e => { e.preventDefault(); if (e.scale > 0) { ex.jbw_ev_wheel(Math.log(e.scale / gs) / Math.log(1.25)); gs = e.scale; } });
    on(cv, 'contextmenu', e => e.preventDefault());
    const tiFocus = () => { if (inb.on && inb.el) { setTimeout(() => inb.on && inb.el.focus({ preventScroll: true }), 0); return; } if (ti.on && ti.el) ti.el.focus({ preventScroll: true }); };   // jaw.textInput — 누를 때 글자 칸에 (휴대폰은 이때 화면 키보드가 뜸)
    on(cv, 'mousedown', tiFocus); on(cv, 'touchend', tiFocus);
  }
  // can.lockMouse — 브라우저의 마우스 잡기 (화면을 누른 때만 허락됨 · Esc 로 풀림)
  const ml = { want: false, skip: false };
  const mlOn = () => !!(doc && cv && doc.pointerLockElement === cv);
  const mlAsk = () => { try { const r = cv.requestPointerLock?.(); r?.catch?.(() => {}); } catch { } };
  // 글자 입력 (textin.c · jaw.textInput) — 보이지 않는 글자 칸: 기기의 입력기 (한글 · 화면 키보드) 를 그대로 · 내용 = jaw.inputText · Enter = inputDone
  const ti = { on: false, el: null, lock: false };   // lock = Enter 뒤 jaw.setInput 까지 (그 줄이 꺼내지기 전에 다음 글자가 붙지 않게)
  const tiSend = () => { if (!ex || !ti.el) return; const b = new TextEncoder().encode(ti.el.value + '\0'), p = alloc(b.length); u8().set(b, p); ex.jbw_ti_text(p); ex.jbw_free?.(p); };
  function tiMake() {
    if (ti.el || !doc || !doc.body) return;
    const a = doc.createElement('textarea'); ti.el = a;
    a.setAttribute('autocomplete', 'off'); a.setAttribute('autocorrect', 'off'); a.setAttribute('autocapitalize', 'off'); a.spellcheck = false; a.setAttribute('enterkeyhint', 'send');
    a.style.cssText = 'position:fixed;left:0;bottom:0;width:2px;height:2px;opacity:0;border:0;padding:0;margin:0;resize:none;font-size:16px;z-index:-1;';   // 16px = 휴대폰이 확대하지 않음
    doc.body.appendChild(a); offs.push(() => { a.remove(); ti.el = null; });
    a.addEventListener('beforeinput', e => { if (ti.lock) e.preventDefault(); });
    a.addEventListener('input', tiSend); a.addEventListener('compositionupdate', () => setTimeout(tiSend, 0)); a.addEventListener('compositionend', () => setTimeout(tiSend, 0));
    a.addEventListener('keydown', e => {
      if (e.key === 'Enter' && !e.isComposing) { e.preventDefault(); if (!ti.lock) { tiSend(); ti.lock = true; ex?.jbw_ti_enter(); } }
      else if (ti.lock && e.key === 'Backspace') e.preventDefault();
      else if ((e.ctrlKey || e.metaKey) && e.key === 'c' && a.selectionStart === a.selectionEnd) { try { navigator.clipboard?.writeText(a.value); } catch (err) {} }   // 고른 것이 없으면 입력 줄 모두
    });
  }
  // Canvas 입력칸 (g03c) — 고른 칸 자리에 숨은 글자 칸 (입력기 후보 창 · 휴대폰 키보드가 그 자리를 봄) · 내용 · 선택 · 조합 중 글자를 jbw_inb_text 로
  const inb = { on: false, el: null, comp: '', mode: -1 };
  const cpIdx = (v, u) => { let k = 0, i = 0; while (i < u && i < v.length) { const c = v.codePointAt(i); i += c > 0xffff ? 2 : 1; k++; } return k; };   // UTF-16 위치 → 글자 수
  const cpPos = (v, k) => { let i = 0; while (k > 0 && i < v.length) { const c = v.codePointAt(i); i += c > 0xffff ? 2 : 1; k--; } return i; };
  const inbSend = () => { const a = inb.el; if (!ex || !a || !inb.on) return; let v = a.value, s0 = a.selectionStart, s1 = a.selectionEnd, c = inb.comp;
    if (c && s1 >= c.length && v.slice(s1 - c.length, s1) === c) { v = v.slice(0, s1 - c.length) + v.slice(s1); s0 = s1 = s1 - c.length; } else c = '';
    const te = new TextEncoder(), b1 = te.encode(v + '\0'), b2 = te.encode(c + '\0'), p1 = alloc(b1.length), p2 = alloc(b2.length); u8().set(b1, p1); u8().set(b2, p2);
    ex.jbw_inb_text(p1, cpIdx(v, Math.min(s0, s1)), cpIdx(v, Math.max(s0, s1)), p2); ex.jbw_free?.(p1); ex.jbw_free?.(p2); };
  function inbMake() {
    if (inb.el || !doc || !doc.body) return;
    const a = doc.createElement('textarea'); inb.el = a;
    a.setAttribute('autocomplete', 'off'); a.setAttribute('autocorrect', 'off'); a.setAttribute('autocapitalize', 'off'); a.spellcheck = false;
    a.style.cssText = 'position:fixed;opacity:0;border:0;padding:0;margin:0;resize:none;font-size:16px;overflow:hidden;color:transparent;background:transparent;caret-color:transparent;z-index:1;pointer-events:none;';
    doc.body.appendChild(a); offs.push(() => { a.remove(); inb.el = null; });
    a.addEventListener('input', inbSend);
    a.addEventListener('compositionupdate', e => { inb.comp = e.data || ''; setTimeout(inbSend, 0); });
    a.addEventListener('compositionend', () => { inb.comp = ''; setTimeout(inbSend, 0); });
    doc.addEventListener('selectionchange', () => { if (doc.activeElement === a) inbSend(); });
    a.addEventListener('keydown', e => {
      if (e.key === 'Enter' && !e.isComposing && (inb.mode !== 3 || e.ctrlKey || e.metaKey)) { e.preventDefault(); inbSend(); ex?.jbw_inb_enter(); }
      else if (e.key === 'Tab') { e.preventDefault(); inbSend(); ex?.jbw_inb_key(e.shiftKey ? -10 : 10); }   // 칸을 옮기기 전에 지금 내용부터
      else if (e.key === 'Escape') { e.preventDefault(); inbSend(); ex?.jbw_inb_key(11); }
      else if (inb.mode === 2 && (e.ctrlKey || e.metaKey) && (e.key === 'c' || e.key === 'x')) e.preventDefault();   // 비밀번호는 복사 안 됨
      e.stopPropagation();
    });
    a.addEventListener('blur', () => { /* 칸 밖을 누르면 엔진이 풂 (mousedown) */ });
  }
  const codes = new Map(); const codeId = c => { if (!codes.has(c)) codes.set(c, codes.size + 1); return codes.get(c); };
  const f32 = () => new Float32Array(memOf().buffer), i32 = () => new Int32Array(memOf().buffer), u8 = () => new Uint8Array(memOf().buffer);
  const vids = [null];
  const vidPlay = v => { const p = v.e.play(); if (p) p.catch(x => { if (v.go && x.name === 'NotAllowedError' && !v.e.muted) { v.e.muted = v.mute = true; v.e.play().catch(() => {}); } }); };
  const imports = {
    open(title) { opened = true; if (doc) doc.title = cstr(title); if (cv) { cv.hidden = false; io.onOpen?.(); measure(); if (!gl) glInit(); attach(); } },
    size(p) { if (cv && !opened) { const h = cv.hidden; cv.hidden = false; measure(); cv.hidden = h; }   // 창을 열기 전에도 실제 크기 (dis.setDisplay 바로 뒤의 displayX)
      const a = i32(), k = p >> 2; a[k] = W; a[k + 1] = H; a[k + 2] = cv ? CW : W; a[k + 3] = cv ? CH : H; },
    tex_new(w, h) { if (!gl) return 0; const t = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, t);
      for (const [k, v] of [[gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE], [gl.TEXTURE_MIN_FILTER, gl.NEAREST], [gl.TEXTURE_MAG_FILTER, gl.NEAREST]]) gl.texParameteri(gl.TEXTURE_2D, k, v);
      let id = texs.indexOf(null, 1); if (id < 0) id = texs.length; texs[id] = t; g3.ti[id] = { w, h, mip: false, lin: false }; return id; },
    tex_up(id, p, w, h) { if (!gl || !texs[id]) return; flush(); gl.bindTexture(gl.TEXTURE_2D, texs[id]);
      const ti = g3.ti[id] || (g3.ti[id] = { w, h, mip: false, lin: false }); ti.w = w; ti.h = h; if (ti.mip) { ti.mip = false; gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, ti.lin ? gl.LINEAR : gl.NEAREST); }
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, u8().subarray(p, p + w * h * 4)); },
    tex_scale(id, lin) { if (!gl || !texs[id]) return; flush(); gl.bindTexture(gl.TEXTURE_2D, texs[id]); const f = lin ? gl.LINEAR : gl.NEAREST; gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, f); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, f);  const ti = g3.ti[id]; if (ti) { ti.lin = !!lin; if (ti.mip) gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); } },
    // tra.setPoliageMipmap — 밉맵 단계 L 이하를 사용자 그림으로 (C 에서 줄여 보냄 · generateMipmap 뒤마다 다시 씀)
    umip(id, L, p, w, h) { if (!gl || !texs[id]) return; const ti = g3.ti[id] || (g3.ti[id] = { w: 1, h: 1, mip: false, lin: false }); (ti.um || (ti.um = []))[L] = { w, h, d: u8().slice(p, p + w * h * 4) };
      if (ti.mip) { flush(); gl.bindTexture(gl.TEXTURE_2D, texs[id]); umipPut(ti); } },
    tdl(id, k, lv, nlv, p, w, h) { if (!gl || !g3.v2) return; flush(); const T = tdGet(id); gl.activeTexture(gl.TEXTURE1);
      if (lv === 0) { if (T.L[k]) gl.deleteTexture(T.L[k]); T.L[k] = gl.createTexture(); }
      gl.bindTexture(gl.TEXTURE_2D, T.L[k]); gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0); gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4); gl.texImage2D(gl.TEXTURE_2D, lv, gl.RGBA, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, u8().subarray(p, p + w * h * 4));
      if (lv === nlv - 1) { gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAX_LEVEL, nlv - 1); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.REPEAT);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR); if (g3.an > 0) gl.texParameterf(gl.TEXTURE_2D, 0x84FE, g3.an); }
      gl.bindTexture(gl.TEXTURE_2D, null); gl.activeTexture(gl.TEXTURE0); },
    tdw(id, x, y, w, h, p0, p1, nx, nz) { if (!gl || !g3.v2) return; flush(); const T = tdGet(id); gl.activeTexture(gl.TEXTURE1); gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
      for (let q = 0; q < 2; q++) { if (!T.W[q] || T.nx !== nx || T.nz !== nz) { if (T.W[q]) gl.deleteTexture(T.W[q]); T.W[q] = gl.createTexture(); gl.bindTexture(gl.TEXTURE_2D, T.W[q]); gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0);
          gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, nx, nz, 0, gl.RGBA, gl.UNSIGNED_BYTE, null); for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v); }
        else gl.bindTexture(gl.TEXTURE_2D, T.W[q]);
        const p = q ? p1 : p0; gl.pixelStorei(gl.UNPACK_ROW_LENGTH, nx); gl.texSubImage2D(gl.TEXTURE_2D, 0, x, y, w, h, gl.RGBA, gl.UNSIGNED_BYTE, u8().subarray(p, p + ((h - 1) * nx + w) * 4)); gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0); }
      T.nx = nx; T.nz = nz; gl.bindTexture(gl.TEXTURE_2D, null); gl.activeTexture(gl.TEXTURE0); },
    tdp(id, P) { tdGet(id).P.set(new Float32Array(memOf().buffer, P, 40)); },
    tdd(id) { const T = g3.td[id]; if (!T || !gl) return; flush(); for (const t of T.L.concat(T.W)) if (t) gl.deleteTexture(t); delete g3.td[id]; },
    tex_del(id) { if (!gl || !texs[id]) return; flush(); gl.deleteTexture(texs[id]); texs[id] = null; g3.ti[id] = null; },
    gl3ok() { return g3Init() ? 1 : 0; },
    cg(p) { return cgPass(p); },
    fx(id, src, n, t, er, cap) { return fxPass(id, src, n, t, er, cap); },
    gl3(vbp, nvx, bp, nb, up) { if (gl) g3Draw(vbp, nvx, bp, nb, up); },
    rbuf(old, p, n) { return gl ? g3Buf(old, p, n) : 0; },
    rdel(id) { if (gl && g3.rb[id]) { gl.deleteBuffer(g3.rb[id]); g3.rb[id] = null; } },
    envt(i, A, w, h, B) { if (gl && g3Init()) g3Envt(i, A, w, h, B); }, envz(i, p) { (g3.env[i] || (g3.env[i] = {})).z = new Float32Array(memOf().buffer.slice(p, p + 36)); },
    readpx(x, y, w, h, p) { if (!gl) return 0; flush(); const b = new Uint8Array(w * h * 4); gl.readPixels(x, H - y - h, w, h, gl.RGBA, gl.UNSIGNED_BYTE, b); const m = u8(); for (let j = 0; j < h; j++) m.set(b.subarray((h - 1 - j) * w * 4, (h - j) * w * 4), p + j * w * 4); return 1; },
    pxp(k, c, f) { return gl ? pxProg(k, cstr(c), cstr(f)) : 0; }, pxb(w, h, d) { return gl ? pxBegin(w, h, d) : 0; }, pxt(i, w, h, f) { return pxTex(i, w, h, f); }, pxc(i, w, h) { pxCopy(i, w, h); }, pxd(k, a, b, c, d, w, h, m, V, O, n) { pxDraw(k, a, b, c, d, w, h, m, V, O, n); }, pxe() { pxEnd(); }, pxu(i, w, h, v) { if (gl) pxUp(i, w, h, v); }, pxr(x, y, w, h) { if (gl) pxRect(x, y, w, h); },
    pxbl(w, h) { if (!gl) return; flush(); const d2 = w < 0; if (d2) { if (!g3.v2) return; w = -w; } bloomGL(w, h, d2 ? 0.5 : 1); gl.bindVertexArray(null); gl.bindBuffer(gl.ARRAY_BUFFER, vb); gl.useProgram(prog); gl.viewport(0, 0, W, H); },   // 후처리 뒤의 블룸
    hdr(on, tone, expo) { return gl && g3.v2 ? hdPass(on, tone, expo) : 0; },
    gl3s(u, v, nv, idx, ni, all) { if (gl) g3ShIn(u, v, nv, idx, ni, all); }, mts() { return gl ? gl.getParameter(gl.MAX_TEXTURE_SIZE) : 4096; },   // 그림자 계획 · 텍스쳐 최대 크기
    gl3r(ip, n, up) { if (gl) g3Ret(ip, n, up); },
    gl3t(vp, nf, nb, up) { return gl ? g3RtFront(vp, nf, nb, up) : 0; },
    gl3t2(vp, nf, nb, nm) { if (gl) g3RtFar(vp, nf, nb, nm); },
    mir(on, r, g, b) { return gl && g3.v2 ? g3Mir(on, r, g, b) : 0; },
    gl3p(ip, n) {   // 뼈 팔레트 (칸 = float 4 개 · 너비 1024)
      if (!gl) return; const H = Math.ceil(n / 1024); if (!g3.pal) { g3.pal = gl.createTexture(); } gl.activeTexture(gl.TEXTURE0 + 20); gl.bindTexture(gl.TEXTURE_2D, g3.pal); gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4); gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false); gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, 1024, H, 0, gl.RGBA, gl.FLOAT, new Float32Array(memOf().buffer, ip, H * 4096)); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST); g3.palH = H; gl.activeTexture(gl.TEXTURE0); },
    gl3i(ip, n) { if (gl && g3Init() && g3.p2) { if (!g3.impb) g3.impb = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, g3.impb); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(memOf().buffer, ip, n * 6), gl.STREAM_DRAW); gl.bindBuffer(gl.ARRAY_BUFFER, vb); } },   // (0.10.1) 먼 나무 인스턴스 (6 float)
    clear(r, g, b, a) { if (!gl) return; nv = ni = 0; gl.viewport(0, 0, W, H); gl.clearColor(r / 255, g / 255, b / 255, a / 255); gl.clear(gl.COLOR_BUFFER_BIT); },
    geom(tex, vp, n, ip, k, mr, mg, mb, ma) {
      if (!gl) return;
      const mod = mr + ',' + mg + ',' + mb + ',' + ma;
      if (n > 65535 || k > BI.length) {   // 한 번에 너무 많으면 (3D 의 큰 묶음 · 꼭짓점 65536 개 넘음) 삼각형마다 꼭짓점을 펼쳐 나눠 그림 — 예전에는 "offset is out of bounds"
        const m = u8(), ia = i32(), b = ip >> 2;
        for (let i = 0; i + 2 < k; i += 3) {
          if (tex !== bTex || mod !== bMod || nv + 3 > 65535 || ni + 3 > BI.length) { flush(); bTex = tex; bMod = mod; }
          for (let q = 0; q < 3; q++) { const s = vp + ia[b + i + q] * 20; BV.set(m.subarray(s, s + 20), (nv + q) * 20); BI[ni + q] = nv + q; }
          nv += 3; ni += 3;
        }
        return;
      }
      if (tex !== bTex || mod !== bMod || nv + n > 65535 || ni + k > BI.length) { flush(); bTex = tex; bMod = mod; }
      BV.set(u8().subarray(vp, vp + n * 20), nv * 20);
      const ia = i32(), b = ip >> 2; for (let i = 0; i < k; i++) BI[ni + i] = nv + ia[b + i];
      nv += n; ni += k;
    },
    present() { flush(); },
    bm(m) { if (gl && m !== bBm) { flush(); bBm = m; } },
    msg(t, m) { const text = cstr(m); if (io.onMessage) io.onMessage(cstr(t), text); else if (typeof alert !== 'undefined') alert(text); },
    full(on) { try { if (!doc) return; if (on) { const el = cv || doc.documentElement; if (!doc.fullscreenElement && el.requestFullscreen) el.requestFullscreen().catch(() => {}); } else if (doc.fullscreenElement && doc.exitFullscreen) doc.exitFullscreen().catch(() => {}); } catch (e) {} },   // (0.10.1) dis.setFullscreen
    url(u) { const s = cstr(u); if (io.onUrl) io.onUrl(s); else if (typeof window !== 'undefined') try { window.open(s, '_blank', 'noopener'); } catch (e) {} },
    now() { return typeof performance !== 'undefined' ? performance.now() : Date.now(); },
    // 소리: C 의 섞기 (audio.c 의 mix) 를 WebAudio 가 1024 프레임마다 부름 · 브라우저는 사용자가 누르기 전에는 소리를 막으므로 첫 입력에 resume
    au_open(rate) {
      const AC = typeof AudioContext !== 'undefined' ? AudioContext : typeof webkitAudioContext !== 'undefined' ? webkitAudioContext : null;
      if (!AC) return 1;   // node 등: 소리 없이 (장치가 있는 것처럼)
      try { au.ctx = new AC({ sampleRate: rate }); } catch (e) { try { au.ctx = new AC(); } catch (e2) { return 0; } }
      au.node = au.ctx.createScriptProcessor(1024, 0, 2);
      au.node.onaudioprocess = ev => {
        const n = ev.outputBuffer.length, L = ev.outputBuffer.getChannelData(0), R = ev.outputBuffer.getChannelData(1);
        if (!ex || au.paused) { L.fill(0); R.fill(0); return; }
        if (!au.buf || au.n < n) { au.buf = alloc(n * 8); au.n = n; }
        ex.jbw_au_mix(au.buf, n);
        const f = new Float32Array(memOf().buffer, au.buf, n * 2);
        for (let i = 0; i < n; i++) { L[i] = f[i * 2]; R[i] = f[i * 2 + 1]; }
      };
      au.node.connect(au.ctx.destination);
      const wake = () => { if (au.ctx && au.ctx.state === 'suspended') au.ctx.resume(); };
      if (doc) for (const t of ['keydown', 'mousedown', 'touchstart', 'pointerdown']) on(doc.defaultView, t, wake, true);
      return 1;
    },
    au_pause(p) { au.paused = !!p; },
    // 동영상 (video.c): <video> 를 화면 밖에 두고 장면을 텍스쳐로 · 소리와 함께 자동 재생이 막히면 소리 없이 틀다가 첫 누름에 소리를 켬
    pad_poll(p) {   // 게임패드 (pad.c): 패드마다 8칸 = 연결 · 버튼 비트 · LX LY RX RY (아래 = +) · LT RT
      let L = null; try { L = navigator.getGamepads && navigator.getGamepads(); } catch { } if (!L) return;
      const F = new Float32Array(memOf().buffer, p, 32);
      for (let i = 0; i < 4 && i < L.length; i++) { const g = L[i], o = i * 8; if (!g || g.connected === false) continue;
        let bits = 0; const val = k => { const b = g.buttons[k]; return b ? typeof b === 'object' ? Math.max(b.value || 0, b.pressed && !b.value ? 1 : 0) : +b : 0; };
        for (let k = 0; k < 16; k++) if (k !== 6 && k !== 7 && val(k) > 0.5) bits |= 1 << k;
        F[o] = 1; F[o + 1] = bits; for (let k = 0; k < 4; k++) F[o + 2 + k] = Math.max(-1, Math.min(1, +g.axes[k] || 0)); F[o + 6] = val(6); F[o + 7] = val(7); } },
    mouse_lock(on) { ml.want = !!on; if (!on) { if (mlOn()) doc.exitPointerLock?.(); } else if (cv && typeof navigator !== 'undefined' && navigator.userActivation?.isActive) mlAsk(); },
    mouse_locked() { return mlOn() ? 1 : 0; },
    pad_rumble(k, ms, p) { let g = null; try { g = (navigator.getGamepads() || [])[p]; } catch { } if (!g) return; const a = g.vibrationActuator, h = g.hapticActuators && g.hapticActuators[0];
      try { const r = a && a.playEffect ? k > 0 ? a.playEffect('dual-rumble', { startDelay: 0, duration: ms, strongMagnitude: k, weakMagnitude: k }) : a.reset && a.reset() : h && h.pulse ? h.pulse(k, ms) : null; if (r && r.catch) r.catch(() => { }); } catch { } },
    vid_new(p, n, nm) {
      if (!doc) return 0; const x = cstr(nm).split('.').pop().toLowerCase(), T = { mp4: 'video/mp4', m4v: 'video/mp4', mov: 'video/mp4', webm: 'video/webm', mkv: 'video/webm', ogv: 'video/ogg' };
      const e = doc.createElement('video'), v = { e, url: URL.createObjectURL(new Blob([u8().slice(p, p + n)], { type: T[x] || 'video/mp4' })), go: false, bad: false, mute: false, at: -1 };
      e.playsInline = true; e.preload = 'auto'; e.onerror = () => { v.bad = true; }; e.src = v.url; let id = vids.indexOf(null, 1); if (id < 0) id = vids.length; vids[id] = v;
      if (!vids.on) { vids.on = true; const wake = () => { for (const q of vids) if (q && q.mute) { q.mute = false; q.e.muted = false; } }; for (const t of ['keydown', 'mousedown', 'touchend', 'pointerdown']) on(doc.defaultView, t, wake, true);
        on(doc, 'visibilitychange', () => { for (const q of vids) if (q && q.go) { if (doc.hidden) q.e.pause(); else vidPlay(q); } }); }
      return id;
    },
    vid_get(id, op) { const v = vids[id], e = v.e, f = new Float64Array(memOf().buffer, op, 6), ok = e.readyState >= 1 && e.videoWidth > 0 && isFinite(e.duration); f.set([v.bad || (e.readyState >= 1 && !e.videoWidth) ? -1 : ok ? 1 : 0, e.videoWidth, e.videoHeight, ok ? e.duration * 1000 : 0, e.currentTime * 1000, e.ended ? 1 : 0]); },
    vid_set(id, go, vol, seek) { const v = vids[id], e = v.e; if (e.volume !== vol) e.volume = vol; if (seek >= 0) { e.currentTime = seek / 1000; v.at = -1; }
      if (!!go !== v.go || (go && e.ended)) { v.go = !!go; if (go) vidPlay(v); else e.pause(); } },
    vid_tex(id, vid) { const v = vids[vid], e = v?.e; if (!v || !gl || !texs[id]) return 0;
      if (e.readyState >= 2 && !e.seeking && e.currentTime !== v.at) { v.at = e.currentTime; flush(); gl.bindTexture(gl.TEXTURE_2D, texs[id]); const ti = g3.ti[id]; if (ti) { ti.w = e.videoWidth; ti.h = e.videoHeight; if (ti.mip) { ti.mip = false; gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, ti.lin ? gl.LINEAR : gl.NEAREST); } }
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, e); v.has = true; } return v.has ? 1 : 0; },
    vid_adj(dst, src, w, h, hue, sat, val, cam) {   // render/r01c_coladj.c adjPx 와 같은 식
      if (!gl || !texs[dst] || !texs[src] || !gl.createVertexArray) return 0; let A = vids.adj;
      if (A === undefined) { A = vids.adj = null; const mk = (t, s) => { const x = gl.createShader(t); gl.shaderSource(x, s); gl.compileShader(x); return x; }, p = gl.createProgram();
        gl.attachShader(p, mk(gl.VERTEX_SHADER, '#version 300 es\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }\n'));
        gl.attachShader(p, mk(gl.FRAGMENT_SHADER, '#version 300 es\nprecision highp float; uniform sampler2D uS; uniform vec3 uA; uniform ivec3 uM; out vec4 o;\n'
          + 'void main() { vec4 t = texelFetch(uS, ivec2(gl_FragCoord.xy), 0); vec3 c = t.rgb; float mx = max(c.r, max(c.g, c.b)), mn = min(c.r, min(c.g, c.b)), D = mx - mn;\n'
          + '  if (D > 0.0 && (uM.x == 1 || uA.x != 0.0)) { float h = mx == c.r ? (c.g - c.b) / D : mx == c.g ? 2.0 + (c.b - c.r) / D : 4.0 + (c.r - c.g) / D; h = mod(uM.x == 1 ? uA.x / 60.0 : h + uA.x / 60.0, 6.0);\n'
          + '    c = mn + D * clamp(vec3(abs(h - 3.0) - 1.0, 2.0 - abs(h - 2.0), 2.0 - abs(h - 4.0)), 0.0, 1.0); }\n'
          + '  if (uM.y == 1) { if (D > 0.0) c = mx - (mx - c) * (uA.y * mx / D); } else if (uA.y != 1.0) { float L = dot(c, vec3(0.299, 0.587, 0.114)); c = clamp(L + (c - L) * uA.y, 0.0, 1.0); mx = max(c.r, max(c.g, c.b)); }\n'
          + '  if (uM.z == 1) c = mx > 0.0 ? c * (uA.z / mx) : vec3(uA.z); else c *= uA.z; o = vec4(clamp(c, 0.0, 1.0), t.a); }\n')); gl.linkProgram(p);
        if (gl.getProgramParameter(p, gl.LINK_STATUS)) A = vids.adj = { p, fb: gl.createFramebuffer(), va: gl.createVertexArray(), S: gl.getUniformLocation(p, 'uS'), A: gl.getUniformLocation(p, 'uA'), M: gl.getUniformLocation(p, 'uM') }; }
      if (!A) return 0; flush(); const q = (k) => gl.getParameter(k), ofb = q(gl.FRAMEBUFFER_BINDING), op = q(gl.CURRENT_PROGRAM), ova = q(gl.VERTEX_ARRAY_BINDING), ov = q(gl.VIEWPORT), oa = q(gl.ACTIVE_TEXTURE), en = [gl.BLEND, gl.DEPTH_TEST, gl.SCISSOR_TEST, gl.CULL_FACE].filter((k) => gl.isEnabled(k)), cm = q(gl.COLOR_WRITEMASK);
      gl.activeTexture(gl.TEXTURE0); const ot = q(gl.TEXTURE_BINDING_2D), ti = g3.ti[dst]; if (ti && !ti.full) { ti.full = true; gl.bindTexture(gl.TEXTURE_2D, texs[dst]); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null); } en.forEach((k) => gl.disable(k)); gl.colorMask(true, true, true, true);
      gl.bindFramebuffer(gl.FRAMEBUFFER, A.fb); gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, texs[dst], 0); gl.viewport(0, 0, w, h);
      gl.useProgram(A.p); gl.bindVertexArray(A.va); gl.bindTexture(gl.TEXTURE_2D, texs[src]); gl.uniform1i(A.S, 0); gl.uniform3f(A.A, hue, sat, val); gl.uniform3i(A.M, cam & 1, cam >> 1 & 1, cam >> 2 & 1);
      const ok = gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE; if (ok) gl.drawArrays(gl.TRIANGLES, 0, 3);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, null, 0); gl.bindFramebuffer(gl.FRAMEBUFFER, ofb); gl.useProgram(op); gl.bindVertexArray(ova); gl.viewport(...ov); gl.colorMask(...cm); en.forEach((k) => gl.enable(k));
      if (ti?.mip) { ti.mip = false; gl.bindTexture(gl.TEXTURE_2D, texs[dst]); gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR); }
      gl.bindTexture(gl.TEXTURE_2D, ot); gl.activeTexture(oa); return ok ? 1 : 0; },
    vid_del(id) { const v = vids[id]; if (!v) return; vids[id] = null; v.go = v.mute = false; v.e.onerror = null; v.e.pause(); v.e.removeAttribute('src'); v.e.load(); URL.revokeObjectURL(v.url); },
    glyph_m(cp, op) {   // 1000px 에서: 앞으로 · 잉크 x0 y0 x1 y1 (위쪽 +) · 잉크 있음
      const f = f32(), k = op >> 2, c = glyphCtx(), ch = String.fromCodePoint(cp);
      if (!c) { f.set([600, 50, 0, 550, 700, cp > 32 ? 1 : 0], k); return; }
      c.font = FONT(1000); const m = c.measureText(ch);
      const x0 = -m.actualBoundingBoxLeft, x1 = m.actualBoundingBoxRight, y1 = m.actualBoundingBoxAscent, y0 = -m.actualBoundingBoxDescent;
      f.set([m.width, x0, y0, x1, y1, (x1 > x0 && y1 > y0 && /\S/.test(ch)) ? 1 : 0], k);
    },
    glyph(cp, px, fx, op) {   // 그 크기 · 그 소수 자리에서 글자 하나의 알파 (위에서 아래) — w h xo yo
      const a = i32(), k = op >> 2, c = glyphCtx(); a[k] = a[k + 1] = 0; if (!c || px <= 0) return 0;
      const ch = String.fromCodePoint(cp); c.font = FONT(px); const m = c.measureText(ch);
      const L = Math.ceil(m.actualBoundingBoxLeft) + 1, A = Math.ceil(m.actualBoundingBoxAscent) + 1;
      const w = Math.max(1, Math.ceil(m.actualBoundingBoxLeft + m.actualBoundingBoxRight + fx) + 3), h = Math.max(1, Math.ceil(m.actualBoundingBoxAscent + m.actualBoundingBoxDescent) + 3);
      if (w * h > 4e6) return 0;
      const cvs = c.canvas; if (cvs.width < w || cvs.height < h) { cvs.width = Math.max(cvs.width, w); cvs.height = Math.max(cvs.height, h); }
      c.clearRect(0, 0, w, h); c.font = FONT(px); c.fillStyle = '#fff'; c.textBaseline = 'alphabetic'; c.fillText(ch, L + fx, A);
      const d = c.getImageData(0, 0, w, h).data, p = alloc(w * h), mm = u8();
      for (let i = 0; i < w * h; i++) mm[p + i] = d[i * 4 + 3];
      i32().set([w, h, -L, -A], k); return p;   // alloc 으로 메모리가 커지면 앞의 a 는 옛 메모리라 다시 얻음
    },
  };
  return {
    imports,
    ti(on, text) {   // jbw.ti_set
      ti.on = !!on; tiMake(); if (!ti.el) return;
      if (text != null) { ti.lock = false; ti.el.value = text; tiSend(); }
      if (ti.on) { try { ti.el.focus({ preventScroll: true }); } catch (e) {} } else ti.el.blur();
    },
    inb(on, text, s0, s1, mode, max, x, y, w, h) {   // jbw.inb_set
      inb.on = !!on; inbMake(); const a = inb.el; if (!a) return;
      if (!inb.on) { if (doc.activeElement === a) a.blur(); return; }
      const r = cv ? cv.getBoundingClientRect() : { left: 0, top: 0 }; const st = a.style;
      st.left = (r.left + x - w / 2) + 'px'; st.top = (r.top + y - h / 2) + 'px'; st.width = Math.max(2, w) + 'px'; st.height = Math.max(2, h) + 'px';
      if (mode !== inb.mode) { inb.mode = mode; a.setAttribute('inputmode', mode === 1 ? 'decimal' : 'text'); a.setAttribute('enterkeyhint', mode === 3 ? 'enter' : 'done'); }
      if (max > 0) a.maxLength = max; else a.removeAttribute('maxlength');
      if (!inb.comp && a.value !== text) a.value = text;
      if (!inb.comp) { try { a.setSelectionRange(cpPos(text, s0), cpPos(text, s1)); } catch (e) {} }
      if (doc.activeElement !== a) { try { a.focus({ preventScroll: true }); } catch (e) {} }
    },
    frame(e) { ex = e; if (opened) measure(); try { e.jbw_au_pump?.(); } catch (err) {} },
    detach() { for (const f of offs) f(); offs = []; if (au.ctx) { try { au.node.disconnect(); au.ctx.close(); } catch (e) {} au.ctx = null; } },
  };
}
// ---------- 네트워크 (wasm_net.c 의 jbwn) — net.c 와 같은 뜻 · 브라우저 WebSocket · fetch ----------
function makeNet(memOf, cstr, now) {
  const u8 = () => new Uint8Array(memOf().buffer), td = new TextDecoder(), te = new TextEncoder();
  const ws = new Map(), http = new Map(); let nid = 1;
  const pongAt = s => { if (s.length < 14 || s.length > 120) return -1; const m = /"t"\s*:\s*"pong"/.test(s) && /"v"\s*:\s*(-?\d+)/.exec(s); return m ? +m[1] : -1; };
  const imports = {
    ws_open(up) { return imports.ws_open2(up, 0); },
    ws_open2(up, pp) {   // pp = 하위 프로토콜 (Locmitt 의 MQTT 중계 = "mqtt") · 0 = 없음
      const W = globalThis.WebSocket; if (!W) return 0;
      const id = nid++, c = { q: [], st: 0, rtt: -1, s: null };
      try { c.s = pp ? new W(cstr(up), cstr(pp)) : new W(cstr(up)); } catch (e) { return 0; }
      c.s.binaryType = 'arraybuffer';
      c.s.onopen = () => { c.st = 1; }; c.s.onclose = () => { c.st = 2; }; c.s.onerror = () => { c.st = 2; };
      c.s.onmessage = e => {
        let b;
        if (typeof e.data === 'string') { const ts = pongAt(e.data); if (ts >= 0) { const d = Math.round(now() - ts); if (d >= 0 && d < 600000) c.rtt = d; return; } b = te.encode(e.data); }
        else b = new Uint8Array(e.data);
        let tot = 0; for (const x of c.q) tot += x.length; if (tot + b.length > 16 * 1024 * 1024) return;   // 쌓인 메시지 16MB 까지 (net.c 와 같음)
        c.q.push(b);
      };
      ws.set(id, c); return id;
    },
    ws_state(id) { const c = ws.get(id); return c ? c.st : 2; },
    ws_send(id, p, n, text) { const c = ws.get(id); if (!c || c.st !== 1) return 0; const b = u8().slice(p, p + n); try { c.s.send(text ? td.decode(b) : b); return 1; } catch (e) { return 0; } },
    ws_peek(id) { const c = ws.get(id); return c && c.q.length ? c.q[0].length : -1; },
    ws_recv(id, p, n) { const c = ws.get(id); if (!c || !c.q.length) return -1; const b = c.q.shift(), k = Math.min(n, b.length); u8().set(b.subarray(0, k), p); return k; },
    ws_close(id) { const c = ws.get(id); if (!c) return; try { c.s.close(); } catch (e) {} ws.delete(id); },
    ws_rtt(id) { const c = ws.get(id); return c ? c.rtt : -1; },
    http_request(mp, up, hp, bp, n) {
      const id = nid++, r = { st: -1, body: new Uint8Array(0), ctl: typeof AbortController !== 'undefined' ? new AbortController() : null };
      const headers = {}; if (hp) for (const ln of cstr(hp).split(/\r?\n/)) { const i = ln.indexOf(':'); if (i > 0) headers[ln.slice(0, i).trim()] = ln.slice(i + 1).trim(); }
      const method = cstr(mp), opt = { method, headers, signal: r.ctl?.signal };
      if (bp && n > 0 && method !== 'GET' && method !== 'HEAD') opt.body = u8().slice(bp, bp + n);
      http.set(id, r);
      fetch(cstr(up), opt).then(async res => { r.body = new Uint8Array(await res.arrayBuffer()); r.st = res.status; }).catch(() => { r.st = 0; });
      return id;
    },
    http_status(id) { const r = http.get(id); return r ? r.st : 0; },
    http_size(id) { const r = http.get(id); return r ? r.body.length : 0; },
    http_read(id, off, p, n) { const r = http.get(id); if (!r) return -1; const k = Math.max(0, Math.min(n, r.body.length - off)); u8().set(r.body.subarray(off, off + k), p); return k; },
    http_close(id) { const r = http.get(id); if (r) { try { r.ctl?.abort(); } catch (e) {} http.delete(id); } },
  };
  // Locmitt 방장 (locmitt.c 의 jbwl) — APK 실행기 (Java) 가 여는 방 · 받은 연결은 위의 ws 와 같은 번호로 (jdh_ws_* 그대로)
  //   다리: globalThis.JBLocmitt = { listen(port) → 번호 (0 = 실패) · poll() → JSON [{e:"open",s,c,a} · {e:"msg",c,d} · {e:"close",c}] · send(c, 글자) · close(c) · unlisten(s) · lan() → "192.168.…" }
  //   HTML (브라우저) 에는 다리가 없음 → listen 0 (locmitt.c 가 「HTML 은 일련번호 방장이 될 수 없음」)
  const lsrv = new Map(), lconn = new Map(); let ltimer = null;
  const lpoll = () => {
    const B = globalThis.JBLocmitt; if (!B) return;
    let evs; try { evs = JSON.parse(B.poll() || '[]'); } catch (e) { return; }
    for (const v of evs) {
      if (v.e === 'open') { const id = nid++, c = { q: [], st: 1, rtt: -1, addr: v.a || '', s: { send(t) { B.send(v.c, typeof t === 'string' ? t : td.decode(t)); }, close() { B.close(v.c); } } }; ws.set(id, c); lconn.set(v.c, id); lsrv.get(v.s)?.push(id); }
      else if (v.e === 'msg') { const c = ws.get(lconn.get(v.c)); if (c) c.q.push(te.encode(v.d)); }
      else if (v.e === 'close') { const c = ws.get(lconn.get(v.c)); if (c) c.st = 2; lconn.delete(v.c); }
    }
  };
  const lm = {
    listen(port) { const B = globalThis.JBLocmitt; if (!B) return 0; let s = 0; try { s = B.listen(port) | 0; } catch (e) { return 0; } if (s > 0) { lsrv.set(s, []); if (!ltimer) ltimer = setInterval(lpoll, 10); } return s; },
    accept(s) { lpoll(); const q = lsrv.get(s); return q && q.length ? q.shift() : 0; },
    close(s) { const B = globalThis.JBLocmitt; try { B?.unlisten(s); } catch (e) {} lsrv.delete(s); if (!lsrv.size && ltimer) { clearInterval(ltimer); ltimer = null; } },
    lan(p, n) { const B = globalThis.JBLocmitt; if (!B) return 0; let a = ''; try { a = String(B.lan() || ''); } catch (e) {} const b = te.encode(a); if (!b.length || b.length >= n) return 0; u8().set(b, p); u8()[p + b.length] = 0; return b.length; },
  };
  // WebRTC DataChannel (locmitt.c 의 jbwr · Locmitt 코드 교환) — 후보를 다 모은 SDP 를 한 번에 (코드 하나로 주고받음)
  const rtcs = new Map();
  const rtc = {
    new(offerer, stunp) {
      const PC = globalThis.RTCPeerConnection; if (!PC) return 0;
      const id = nid++, r = { pc: null, dc: null, q: [], st: 0, local: null, failed: false };
      try { r.pc = new PC({ iceServers: [{ urls: cstr(stunp).split(',').filter(Boolean) }] }); } catch (e) { return 0; }   // STUN 여러 곳 (쉼표)
      const hook = dc => { r.dc = dc; dc.binaryType = 'arraybuffer'; dc.onopen = () => { r.st = 1; }; dc.onclose = () => { r.st = 2; }; dc.onerror = () => { r.st = 2; };
        dc.onmessage = e => { const b = typeof e.data === 'string' ? te.encode(e.data) : new Uint8Array(e.data); let tot = 0; for (const x of r.q) tot += x.length; if (tot + b.length <= 16 * 1024 * 1024) r.q.push(b); }; };
      r.pc.onconnectionstatechange = () => { const s = r.pc.connectionState; if (s === 'failed' || s === 'closed') r.st = 2; };
      const done = () => { if (r.local == null && r.pc.localDescription) r.local = r.pc.localDescription.sdp; };
      r.pc.onicegatheringstatechange = () => { if (r.pc.iceGatheringState === 'complete') done(); };
      r.pc.onicecandidate = e => { if (!e.candidate) done(); };
      r.gather = () => setTimeout(done, 3000);   // 3초 넘게 걸리면 모인 만큼
      if (offerer) { hook(r.pc.createDataChannel('lm', { ordered: true })); r.pc.createOffer().then(o => r.pc.setLocalDescription(o)).then(r.gather).catch(() => { r.failed = true; }); }
      else r.pc.ondatachannel = e => hook(e.channel);
      rtcs.set(id, r); return id;
    },
    remote(id, sp) {
      const r = rtcs.get(id); if (!r) return 0; const sdp = cstr(sp);
      if (r.pc.signalingState === 'have-local-offer') r.pc.setRemoteDescription({ type: 'answer', sdp }).catch(() => { r.st = 2; });
      else r.pc.setRemoteDescription({ type: 'offer', sdp }).then(() => r.pc.createAnswer()).then(a => r.pc.setLocalDescription(a)).then(r.gather).catch(() => { r.failed = true; });
      return 1;
    },
    local(id, p, n) { const r = rtcs.get(id); if (!r) return -2; if (r.failed) return -2; if (r.local == null) return -1; const b = te.encode(r.local); if (b.length >= n) return -2; u8().set(b, p); u8()[p + b.length] = 0; return b.length; },
    state(id) { const r = rtcs.get(id); return r ? r.st : 2; },
    send(id, p, n) { const r = rtcs.get(id); if (!r || r.st !== 1 || !r.dc) return 0; try { r.dc.send(td.decode(u8().slice(p, p + n))); return 1; } catch (e) { return 0; } },
    peek(id) { const r = rtcs.get(id); return r && r.q.length ? r.q[0].length : -1; },
    recv(id, p, n) { const r = rtcs.get(id); if (!r || !r.q.length) return -1; const b = r.q.shift(), k = Math.min(n, b.length); u8().set(b.subarray(0, k), p); return k; },
    close(id) { const r = rtcs.get(id); if (!r) return; try { r.dc?.close(); r.pc.close(); } catch (e) {} rtcs.delete(id); },
  };
  return { imports, lm, rtc, closeAll() { for (const k of [...rtcs.keys()]) rtc.close(k); for (const k of [...lsrv.keys()]) lm.close(k); for (const c of ws.values()) try { c.s.close(); } catch (e) {} ws.clear(); for (const r of http.values()) try { r.ctl?.abort(); } catch (e) {} http.clear(); } };
}
export class JbwThrow extends Error { constructor(kind) { super('jbw throw ' + kind); this.kind = kind; } }
export class JbwExit extends Error { constructor(code) { super('exit ' + code); this.code = code; } }
