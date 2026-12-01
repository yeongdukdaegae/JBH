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
    environ_get: () => 0, environ_sizes_get(c, s) { const d = dv(); d.setUint32(c, 0, true); d.setUint32(s, 0, true); return 0; },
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
  // ---- 코루틴 ----
  const ABUF = { size: 0 };
  let state = 0;   // 0 보통 · 1 풀는 중 · 2 되감는 중
  let cur = 0;     // 지금 도는 코루틴 id
  const started = new Set();
  const jbw = {
    yield() {
      if (state === 2) { ex.asyncify_stop_rewind(); state = 0; return; }   // 되감기 끝 = 이어 감
      const a = ex.jbw_co_abuf(cur), d = dv();
      d.setUint32(a, a + 8, true); d.setUint32(a + 4, a + ABUF.size, true);
      ex.asyncify_start_unwind(a); state = 1;
    },
    throw(kind) { throw new JbwThrow(kind); },
    // Store (Use Store call db;) — io.store = {get, set, del} (기본: 이 실행 동안만 · 브라우저 게임은 localStorage)
    store_get(col) { const v = store.get(storeKey(cstr(col))); if (v == null) return 0; return str(v); },
    store_set(col, txt) { try { const k = storeKey(cstr(col)); if (txt) store.set(k, cstr(txt)); else store.del(k); return 1; } catch (e) { return 0; } },
    try_parse(path, isLib, outp) {
      const save = ex.__stack_pointer.value;
      try { ex.jbw_try_parse_impl(path, isLib, outp); return 1; }
      catch (e) { if (e instanceof JbwThrow && e.kind === 2) { ex.__stack_pointer.value = save; ex.jbw_try_reset(); return 0; } throw e; }
    },
  };
  const { instance } = await WebAssembly.instantiate(bytes, { wasi_snapshot_preview1: wasi, jbw });
  ex = instance.exports; mem = ex.memory; sp0 = ex.__stack_pointer.value;
  ex._initialize?.();
  ABUF.size = ex.jbw_co_abuf_size();
  const str = s => { const b = te.encode(s + '\0'), p = ex.jbw_alloc(b.length); u8().set(b, p); return p; };
  let halted = null, exitCode = 0;   // 오류로 멈춤 (✖ 줄은 이미 err 로 나감) · jaw.terminate 등 = 종료 코드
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
      return halted === 'exit' ? exitCode : halted && halted !== 'stop' ? 1 : 0;
    },
  };
  return api;
}
export class JbwThrow extends Error { constructor(kind) { super('jbw throw ' + kind); this.kind = kind; } }
export class JbwExit extends Error { constructor(code) { super('exit ' + code); this.code = code; } }
