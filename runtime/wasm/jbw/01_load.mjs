// JawBreaker C 엔진 (wasm 판) 을 띄우는 JS — 브라우저 (HTML · APK 게임) 와 node (시험) 가 같이 씀
//   jbw.wasm = runtime/src 를 zig 로 wasm32-wasi 로 컴파일하고 wasm-opt --asyncify 로 멈춤 · 이어 감을 넣은 것 (build.sh)
//   run 마다 코루틴 (C 스택 · Asyncify 칸이 따로) — 차례는 C 가 정함 (jbw_next) · JS 는 돌리고 (jbw_run) 풀고 (unwind) 되감기만 (rewind)
//   쓰는 법: const e = await JBW.load(wasmBytes, {out, err}); e.file(path, bytes); e.build(pick); await e.run();
export async function load(bytes, io = {}) {
  const out = io.out || (s => process.stdout.write(s)),
    err = io.err || (s => process.stderr.write(s));
  let mem, ex, sp0;
  const u8 = () => new Uint8Array(mem.buffer),
    dv = () => new DataView(mem.buffer);
  const td = new TextDecoder(),
    te = new TextEncoder();
  const cstr = p => {
    const m = u8();
    let e = p;
    while (m[e]) e++;
    return td.decode(m.subarray(p, e));
  };
  const t0 = typeof performance !== 'undefined' ? performance : { now: () => Date.now() };
  // ---- WASI (아주 조금) ----
  const lineBuf = { 1: '', 2: '' };
  const EBADF = 8,
    ENOSYS = 52,
    ENOENT = 44;
  const envList = () => {
    const o = Object.assign({}, globalThis.process?.env || {}, globalThis.JDH_ENV || {});
    if (!o.JDH_LANG && globalThis.navigator?.language) o.JDH_LANG = navigator.language;
    return Object.keys(o)
      .filter(k => k.startsWith('JDH_'))
      .map(k => k + '=' + o[k]);
  };
  const wasi = {
    fd_write(fd, iovs, n, nw) {
      const d = dv();
      let tot = 0,
        s = '';
      for (let i = 0; i < n; i++) {
        const p = d.getUint32(iovs + i * 8, true),
          l = d.getUint32(iovs + i * 8 + 4, true);
        s += td.decode(u8().subarray(p, p + l), { stream: true });
        tot += l;
      }
      if (fd === 1) out(s);
      else if (fd === 2) err(s);
      else return EBADF;
      d.setUint32(nw, tot, true);
      return 0;
    },
    fd_close: () => 0,
    fd_seek: () => ESPIPE,
    fd_read: () => EBADF,
    fd_fdstat_get(fd, p) {
      const d = dv();
      d.setUint8(p, fd <= 2 ? 2 : 0);
      d.setUint16(p + 2, 0, true);
      d.setBigUint64(p + 8, 0n, true);
      d.setBigUint64(p + 16, 0n, true);
      return fd <= 2 ? 0 : EBADF;
    },
    fd_fdstat_set_flags: () => 0,
    fd_prestat_get: () => EBADF,
    fd_prestat_dir_name: () => EBADF,
    path_open: () => ENOENT,
    path_create_directory: () => ENOSYS,
    path_remove_directory: () => ENOSYS,
    path_rename: () => ENOSYS,
    path_unlink_file: () => ENOSYS,
    // 환경 변수 (시험용 · JDH_ 로 시작하는 것만): node = process.env · 브라우저 = globalThis.JDH_ENV (예: JDH_LOCMITT_RELAY)
    environ_get(pp, bp) {
      const d = dv(),
        u = u8();
      let b = bp;
      envList().forEach((e, i) => {
        d.setUint32(pp + i * 4, b, true);
        const x = te.encode(e + '\0');
        u.set(x, b);
        b += x.length;
      });
      return 0;
    },
    environ_sizes_get(c, s) {
      const d = dv(),
        L = envList();
      d.setUint32(c, L.length, true);
      d.setUint32(
        s,
        L.reduce((n, e) => n + te.encode(e).length + 1, 0),
        true,
      );
      return 0;
    },
    args_get: () => 0,
    args_sizes_get(c, s) {
      const d = dv();
      d.setUint32(c, 0, true);
      d.setUint32(s, 0, true);
      return 0;
    },
    clock_time_get(id, prec, p) {
      const ns = id === 0 ? BigInt(Date.now()) * 1000000n : BigInt(Math.round(t0.now() * 1e6));
      dv().setBigUint64(p, ns, true);
      return 0;
    },
    random_get(p, n) {
      const b = u8().subarray(p, p + n);
      if (globalThis.crypto?.getRandomValues)
        for (let i = 0; i < n; i += 65536) crypto.getRandomValues(b.subarray(i, Math.min(n, i + 65536)));
      else for (let i = 0; i < n; i++) b[i] = (Math.random() * 256) | 0;
      return 0;
    },
    proc_exit(c) {
      throw new JbwExit(c);
    },
    sched_yield: () => 0,
    poll_oneoff: () => ENOSYS,
  };
  const ESPIPE = 70;
  const mapStore = new Map(),
    store = io.store || {
      get: k => (mapStore.has(k) ? mapStore.get(k) : null),
      set: (k, v) => mapStore.set(k, v),
      del: k => mapStore.delete(k),
    };
  const storeKey = col => 'jawbreaker.store.' + (io.project || '') + '.' + col;
  // ---- 화면 (wasm_sdl.c 의 jbwg) — 브라우저: io.canvas 에 WebGL · node: 그리지 않음 (크기 io.size) ----
  const G = makeGfx(
    io,
    () => mem,
    p => cstr(p),
    n => ex.jbw_alloc(n),
  );
  const N = makeNet(
    () => mem,
    p => cstr(p),
    () => t0.now(),
  );
  const files = new Map(); // 프로젝트 파일 (PageJaw 의 addImage 가 그림 주소로 씀)
  const PJ = makePage(
    io,
    files,
    id => {
      const p = str(id);
      try {
        ex.jbw_page_click(p);
      } finally {
        ex.jbw_free(p);
      }
    },
    (x, y, px, py) => ex.jbw_page_view?.(x, y, px, py),
  );
  // ---- 코루틴 ----
  const ABUF = { size: 0 };
  let state = 0; // 0 보통 · 1 풀는 중 · 2 되감는 중
  let cur = 0; // 지금 도는 코루틴 id
  const started = new Set();
  const clip = { st: 0, text: '' },
    alerts = new Set();
  // 브라우저 알림 — 허락을 처음 한 번 물음 · 못 띄우면 (거절 · 휴대폰 브라우저) 화면 위에 잠깐 보임
  const osAlert = t => {
    const N = globalThis.Notification,
      d = globalThis.document;
    if (!d) return;
    const bar = () => {
      const e = d.createElement('div');
      e.textContent = t;
      e.setAttribute('role', 'status');
      e.style.cssText =
        'position:fixed;top:12px;left:50%;transform:translateX(-50%);max-width:min(90vw,480px);padding:10px 16px;border-radius:8px;background:#1e1f22;color:#dfe1e5;border:1px solid #43454a;font:14px/1.5 system-ui,sans-serif;white-space:pre-wrap;z-index:2147483000;box-shadow:0 4px 18px #0008';
      d.body.appendChild(e);
      setTimeout(() => e.remove(), 5000);
    };
    const show = () => {
      try {
        const n = new N(d.title || 'JawBreaker', { body: t });
        n.onclick = () => {
          globalThis.focus();
          n.close();
        };
      } catch (e) {
        bar();
      }
    };
    if (!N || N.permission === 'denied') bar();
    else if (N.permission === 'granted') show();
    else
      try {
        Promise.resolve(N.requestPermission()).then(r => (r === 'granted' ? show : bar)(), bar);
      } catch (e) {
        bar();
      }
  };
  const xf = { st: 0, bytes: null, name: '', h: null }; // jaw.openExFile
  let pyFn = null;
