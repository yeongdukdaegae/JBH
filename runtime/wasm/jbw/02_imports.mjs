  const jbw = {
    yield() {
      if (state === 2) {
        ex.asyncify_stop_rewind();
        state = 0;
        return;
      } // 되감기 끝 = 이어 감
      const a = ex.jbw_co_abuf(cur),
        d = dv();
      d.setUint32(a, a + 8, true);
      d.setUint32(a + 4, a + ABUF.size, true);
      ex.asyncify_start_unwind(a);
      state = 1;
    },
    throw(kind) {
      throw new JbwThrow(kind);
    },
    tzoff() {
      return -new Date().getTimezoneOffset() || 0;
    },
    // 클립보드 (clip.c · jaw.copyText · jaw.pasteText) — APK 는 실행기의 JBClip · 브라우저는 navigator.clipboard (읽기는 허락을 물음)
    clip_set(p) {
      const t = cstr(p),
        B = globalThis.JBClip;
      if (B) {
        try {
          B.copy(t);
          return 1;
        } catch (e) {}
      }
      const old = () => {
        try {
          const d = globalThis.document;
          if (!d) return;
          const a = d.createElement('textarea');
          a.value = t;
          a.style.position = 'fixed';
          a.style.opacity = '0';
          d.body.appendChild(a);
          a.select();
          d.execCommand('copy');
          a.remove();
        } catch (e) {}
      };
      try {
        const c = globalThis.navigator?.clipboard;
        if (c?.writeText) c.writeText(t).catch(old);
        else old();
      } catch (e) {
        old();
      }
      return 1;
    },
    clip_req() {
      clip.st = -1;
      clip.text = '';
      const B = globalThis.JBClip;
      if (B) {
        try {
          clip.text = String(B.paste() || '');
          clip.st = 1;
        } catch (e) {
          clip.st = 0;
        }
        return;
      }
      try {
        globalThis.navigator.clipboard.readText().then(
          t => {
            clip.text = String(t || '');
            clip.st = 1;
          },
          () => {
            clip.st = 0;
          },
        );
      } catch (e) {
        clip.st = 0;
      }
    },
    clip_state() {
      return clip.st;
    },
    // jaw.setAlert · clearAlert (alert.c) — APK 는 실행기의 JBAlert (앱을 꺼도 울림) · 브라우저는 Notification (예약은 열려 있는 동안만)
    alert(p, ms) {
      const t = cstr(p),
        B = globalThis.JBAlert;
      if (B) {
        try {
          B.show(t, ms);
          return 1;
        } catch (e) {}
      }
      if (ms > 0) {
        const id = setTimeout(
          () => {
            alerts.delete(id);
            osAlert(t);
          },
          Math.min(ms, 2147483647),
        );
        alerts.add(id);
      } else osAlert(t);
      return 1;
    },
    alert_clear() {
      const B = globalThis.JBAlert;
      if (B) {
        try {
          B.clear();
        } catch (e) {}
      }
      for (const id of alerts) clearTimeout(id);
      alerts.clear();
    },
    // jaw.openExFile("png|jpg") (u06) — 바깥 파일 고르기 · showOpenFilePicker 가 있으면 핸들도 (updateExFile 이 그 파일에 바로 씀) · 없으면 <input type=file>
    xf_open(p) {
      const exts = cstr(p)
        .split(/[|\s]+/)
        .map(e => e.replace(/^[*.]+/, '').toLowerCase())
        .filter(Boolean);
      xf.st = -1;
      xf.bytes = null;
      xf.name = '';
      const done = (f, h) => {
        if (!f) {
          xf.st = 0;
          return;
        }
        f.arrayBuffer().then(
          b => {
            xf.bytes = new Uint8Array(b);
            xf.name = f.name;
            xf.h = h || null;
            xf.st = 1;
          },
          () => {
            xf.st = 0;
          },
        );
      };
      const W = globalThis.window,
        D = globalThis.document;
      try {
        if (W?.showOpenFilePicker) {
          const types = exts.length
            ? [{ description: exts.join(' · '), accept: { 'application/octet-stream': exts.map(e => '.' + e) } }]
            : undefined;
          W.showOpenFilePicker({ types, excludeAcceptAllOption: false }).then(
            ([h]) => h.getFile().then(f => done(f, h)),
            () => {
              xf.st = 0;
            },
          );
          return;
        }
        if (!D) {
          xf.st = 0;
          return;
        }
        const i = D.createElement('input');
        i.type = 'file';
        if (exts.length) i.accept = exts.map(e => '.' + e).join(',');
        i.onchange = () => done(i.files && i.files[0], null);
        i.oncancel = () => {
          xf.st = 0;
        };
        i.click();
      } catch (e) {
        xf.st = 0;
      }
    },
    xf_save(b, n, p) {
      // jaw.saveExFile — 저장 창 (showSaveFilePicker) · 없으면 내려받기 → xf.st 1 = 저장 · 2 = 내려받음 · 0 = 취소
      const exts = cstr(p)
          .split(/[|\s]+/)
          .map(e => e.replace(/^[*.]+/, '').toLowerCase())
          .filter(Boolean),
        data = u8().slice(b, b + n);
      xf.st = -1;
      const nm0 = 'file' + (exts.length ? '.' + exts[0] : '');
      const W = globalThis.window,
        D = globalThis.document;
      try {
        if (W?.showSaveFilePicker) {
          const types = exts.length
            ? [{ description: exts.join(' · '), accept: { 'application/octet-stream': exts.map(e => '.' + e) } }]
            : undefined;
          W.showSaveFilePicker({ suggestedName: nm0, types }).then(
            h =>
              h
                .createWritable()
                .then(w => w.write(data).then(() => w.close()))
                .then(() => {
                  xf.h = h;
                  xf.name = h.name;
                  xf.st = 1;
                }),
            () => {
              xf.st = 0;
            },
          );
          return;
        }
        if (!D) {
          xf.st = 0;
          return;
        }
        const a = D.createElement('a');
        a.href = URL.createObjectURL(new Blob([data]));
        a.download = nm0;
        D.body.appendChild(a);
        a.click();
        a.remove();
        setTimeout(() => URL.revokeObjectURL(a.href), 5000);
        xf.h = null;
        xf.name = nm0;
        xf.st = 2;
      } catch (e) {
        xf.st = 0;
      }
    },
    xf_state() {
      return xf.st;
    },
    xf_size() {
      return xf.bytes ? xf.bytes.length : 0;
    },
    xf_read(b) {
      if (xf.bytes) u8().set(xf.bytes, b);
    },
    xf_name() {
      return str(xf.name);
    },
    xf_write(b, n) {
      // 1 = 그 파일에 씀 (비동기 · 실패는 로그) · 2 = 같은 이름으로 내려받음 · 0 = 못 씀
      const data = u8().slice(b, b + n);
      if (xf.h?.createWritable) {
        xf.h
          .createWritable()
          .then(w => w.write(data).then(() => w.close()))
          .catch(e => err('💾 ' + xf.name + ': 저장 실패 — ' + (e?.message || e) + '\n'));
        return 1;
      }
      const D = globalThis.document;
      if (!D) return 0;
      try {
        const a = D.createElement('a');
        a.href = URL.createObjectURL(new Blob([data]));
        a.download = xf.name || 'file';
        D.body.appendChild(a);
        a.click();
        a.remove();
        setTimeout(() => URL.revokeObjectURL(a.href), 5000);
        return 2;
      } catch (e) {
        return 0;
      }
    },
    ti_set(on, p) {
      G.ti(on, p ? cstr(p) : null);
    },
    inb_set(on, p, s0, s1, mode, max, x, y, w, h) {
      G.inb(on, p ? cstr(p) : '', s0, s1, mode, max, x, y, w, h);
    }, // can.setInputBox (g03c)   // jaw.textInput · jaw.setInput (textin.c)
    clip_take() {
      return str(clip.text);
    }, // 브라우저의 시간대 (분 · 동쪽 +) — jaw.now… · nowUtc
    // Store (Use Store call db;) — io.store = {get, set, del} (기본: 이 실행 동안만 · 브라우저 게임은 localStorage)
    store_get(col) {
      const v = store.get(storeKey(cstr(col)));
      if (v == null) return 0;
      return str(v);
    },
    store_set(col, txt) {
      try {
        const k = storeKey(cstr(col));
        if (txt) store.set(k, cstr(txt));
        else store.del(k);
        return 1;
      } catch (e) {
        return 0;
      }
    },
    // Python (py.c · Use python) — io.py = 미리 띄운 Pyodide (HTML · APK: 게임 틀의 JBPY · node 시험: run.mjs 가 JDH_PYODIDE 로)
    py_boot(hp) {
      const P = io.py;
      if (!P) return 0;
      P.setStdout({ batched: s => out(s + '\n') });
      P.setStderr({ batched: s => err(s + '\n') });
      P.runPython(cstr(hp));
      P.globals.set('_host', (op, a) => {
        if (op === 'read') {
          // jb.read_bytes · read_text — 프로젝트 파일 (없으면 '')
          const lp = ex.jbw_alloc(4),
            pa = str(a),
            pp = ex.jbw_py_read(pa, lp),
            n = dv().getInt32(lp, true);
          ex.jbw_free(lp);
          ex.jbw_free(pa);
          return n < 0 ? '' : u8().slice(pp, pp + n);
        }
        if (op === 'call') {
          // jb.call("별칭.함수", …) — JB 오류는 kind 4 로 던져짐 → 되돌리고 "e글"
          const i = a.indexOf('\0'),
            fn = str(i < 0 ? a : a.slice(0, i)),
            js = str(i < 0 ? '[]' : a.slice(i + 1)),
            save = ex.__stack_pointer.value;
          let r;
          try {
            r = ex.jbw_py_call(fn, js);
          } catch (e) {
            if (!(e instanceof JbwThrow && e.kind === 4)) throw e;
            ex.__stack_pointer.value = save;
            r = ex.jbw_py_fail();
          }
          ex.jbw_free(fn);
          ex.jbw_free(js);
          const t = cstr(r);
          ex.jbw_free(r);
          return t;
        }
        return 'e모르는 일: ' + op;
      });
      pyFn = P.globals.get('_jb');
      return 1;
    },
    py_op(op, a, b, c) {
      return str(String(pyFn(cstr(op), cstr(a), cstr(b), cstr(c))));
    },
    py_put(p, b, n) {
      const P = io.py,
        f = cstr(p);
      P.FS.mkdirTree(f.replace(/\/[^/]*$/, ''));
      P.FS.writeFile(f, u8().slice(b, b + n));
    },
    page_set(p) {
      PJ.set(cstr(p));
    }, // (0.10.0a) PageJaw — 페이지 전체를 HTML 요소로
    try_body(s, env, rp) {
      const save = ex.__stack_pointer.value;
      try {
        dv().setInt32(rp, ex.jbw_try_body_impl(s, env), true);
        return 1;
      } catch (e) {
        if (e instanceof JbwThrow && e.kind === 5) {
          ex.__stack_pointer.value = save;
          return 0;
        }
        throw e;
      }
    },
    try_parse(path, isLib, outp) {
      const save = ex.__stack_pointer.value;
      try {
        ex.jbw_try_parse_impl(path, isLib, outp);
        return 1;
      } catch (e) {
        if (e instanceof JbwThrow && e.kind === 2) {
          ex.__stack_pointer.value = save;
          ex.jbw_try_reset();
          return 0;
        }
        throw e;
      }
    },
  };
  const { instance } = await WebAssembly.instantiate(bytes, {
    wasi_snapshot_preview1: wasi,
    jbw,
    jbwg: G.imports,
    jbwn: N.imports,
    jbwl: N.lm,
    jbwr: N.rtc,
  });
  ex = instance.exports;
  mem = ex.memory;
  sp0 = ex.__stack_pointer.value;
  ex._initialize?.();
  ABUF.size = ex.jbw_co_abuf_size();
  const str = s => {
    const b = te.encode(s + '\0'),
      p = ex.jbw_alloc(b.length);
    u8().set(b, p);
    return p;
  };
  let halted = null,
    exitCode = 0,
    runErrors = 0; // 오류로 멈춤 (✖ 줄은 이미 err 로 나감) · jaw.terminate 등 = 종료 코드
  // 한 코루틴을 한 번 돌림 (멈추거나 끝날 때까지)
  function step(id) {
    cur = id;
    const resumed = started.has(id);
    ex.__stack_pointer.value = ex.jbw_co_sp(id);
    if (resumed) {
      ex.asyncify_start_rewind(ex.jbw_co_abuf(id));
      state = 2;
    } else started.add(id);
    try {
      ex.jbw_run(id);
    } catch (e) {
      state = 0;
      ex.asyncify_stop_unwind?.();
      if (e instanceof JbwThrow && e.kind === 3) {
        runErrors++;
        finish(id);
        return;
      } // run 안의 실행 오류: 그 run 만 끝 (✖ 줄은 이미 err 로)
      if (e instanceof JbwThrow && e.kind === 1) {
        // jaw.deBug: 그 코루틴만 마무리
        ex.__stack_pointer.value = sp0;
        ex.jbw_caught(id);
        finish(id);
        return;
      }
      if (e instanceof JbwThrow) {
        halted = halted || 'error';
        finish(id);
        return;
      }
      if (e instanceof JbwExit) {
        if (!halted) {
          halted = 'exit';
          exitCode = e.code;
        }
        finish(id);
        return;
      }
      halted = halted || e;
      err('✖ ' + ((e && e.message) || e) + '\n');
      finish(id);
      return;
    }
    if (state === 1) {
      ex.asyncify_stop_unwind();
      state = 0;
      ex.jbw_co_save_sp(id, ex.__stack_pointer.value);
      ex.__stack_pointer.value = sp0;
      return;
    }
    finish(id);
  }
  function finish(id) {
    ex.__stack_pointer.value = sp0;
    started.delete(id);
    ex.jbw_co_done(id);
  }
  const sleep = ms => new Promise(r => setTimeout(r, ms));
  const api = {
    exports: ex,
    file(path, data) {
      // data: string 또는 Uint8Array
      const b = typeof data === 'string' ? te.encode(data) : data;
      files.set(String(path).replace(/\\/g, '/').replace(/^\.\//, ''), b);
      const p = ex.jbw_alloc(b.length + 1);
      u8().set(b, p);
      u8()[p + b.length] = 0;
      ex.jbw_file(str(path), p, b.length);
    },
    // 검사 (실패하면 false · ✖ 줄은 err)
    build(pick = '') {
      try {
        ex.jbw_build(str(pick));
        return true;
      } catch (e) {
        ex.__stack_pointer.value = sp0;
        if (e instanceof JbwThrow || e instanceof JbwExit) return false;
        throw e;
      }
    },
    stop() {
      halted = halted || 'stop';
    },
    // 실행: 끝나거나 멈출 때까지 · 돌려줌: 0 = 끝 · 1 = 오류
    async run(opt = {}) {
      try {
        ex.jbw_start();
      } catch (e) {
        ex.__stack_pointer.value = sp0;
        if (e instanceof JbwThrow) return 1;
        throw e;
      }
      const frame = opt.frame || (() => sleep(0));
      for (;;) {
        if (halted) break;
        if (opt.memLimitMB > 0 && mem.buffer.byteLength > opt.memLimitMB * 1048576) {
          err('✖ 메모리 한도 (' + opt.memLimitMB + 'MB) 를 넘었습니다 — 설정의 램 한도를 늘리십시오\n');
          halted = 'error';
          break;
        }
        G.frame(ex);
        let done;
        try {
          done = ex.jbw_step();
        } catch (e) {
          ex.__stack_pointer.value = sp0;
          if (e instanceof JbwThrow) {
            halted = 'error';
            break;
          }
          throw e;
        }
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
      try {
        ex.jbw_end();
      } catch (e) {
        ex.__stack_pointer.value = sp0;
      }
      G.detach();
      N.closeAll();
      return halted === 'exit' ? exitCode : halted && halted !== 'stop' ? 1 : runErrors ? 1 : 0;
    },
  };
  return api;
}
