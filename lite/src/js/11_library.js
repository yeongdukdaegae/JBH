const JBX_ENGINE = '1.9.3'; // 엔진 버전 (편집기의 JB_VER 와 같게 · 주.부.수)
const JBX_CACHE = new Map(); // 경로 → {src, lib}
function jbxRead(d, path) {
  const bad = m => new JBError(`${path}: ${m}`, 1, path);
  const m = /^data:[^;,]*;base64,(.*)$/.exec(d || '');
  if (!m) throw bad('.jbx 파일을 읽을 수 없습니다');
  const b = atob(m[1]),
    u = new Uint8Array(b.length);
  for (let i = 0; i < b.length; i++) u[i] = b.charCodeAt(i);
  const dv = new DataView(u.buffer),
    td = new TextDecoder('utf-8');
  if (u.length < 8 || td.decode(u.subarray(0, 4)) !== 'JBLX')
    throw bad('.jbx 파일이 아니거나 손상되었습니다 (JDH 의 jdh lib build 로 구운 파일이어야 합니다)');
  const n = dv.getUint32(4, true),
    ent = {};
  let p = 8;
  for (let k = 0; k < n; k++) {
    if (p + 4 > u.length) throw bad('.jbx 파일이 손상되었습니다');
    const nl = dv.getUint32(p, true);
    p += 4;
    const name = td.decode(u.subarray(p, p + nl));
    p += nl;
    if (p + 4 > u.length) throw bad('.jbx 파일이 손상되었습니다');
    const sz = dv.getUint32(p, true);
    p += 4;
    if (p + sz > u.length) throw bad('.jbx 파일이 손상되었습니다');
    ent[name] = u.subarray(p, p + sz);
    p += sz;
  }
  if (!ent['jdl.json']) throw bad('선언(jdl.json)이 없습니다');
  let man;
  try {
    man = JSON.parse(td.decode(ent['jdl.json']));
  } catch (e) {
    throw bad('선언(jdl.json)을 읽을 수 없습니다');
  }
  if (!man || typeof man.id !== 'string' || !/^[\p{L}_][\p{L}\p{N}_]*$/u.test(man.id))
    throw bad('선언의 id 가 올바르지 않습니다');
  if (!ent['lib.wasm']) throw bad('컴파일된 구현(lib.wasm)이 없습니다 — JDH 의 jdh lib build 로 다시 구워 주세요');
  const cmds = Object.create(null),
    vals = Object.create(null);
  for (const [k, c] of Object.entries(man.commands || {})) {
    const ps = (c && c.params) || [];
    if (!Array.isArray(ps)) throw bad(`명령어 '${k}' 의 인자 형식은 ${JBX_PT_HELP} 중에서 씁니다`);
    const spec = ps.map(jbxPT),
      bi = spec.findIndex(x => !x);
    if (bi >= 0)
      throw bad(`명령어 '${k}' 의 ${bi + 1}번째 인자 형식 '${ps[bi]}' 은(는) 쓸 수 없습니다 (${JBX_PT_HELP})`);
    if (ps.length > 8 || spec.reduce((n, x) => n + jbxSlots(x), 0) > 64)
      throw bad(`명령어 '${k}': 인자가 너무 많습니다 (8개까지 · 리스트 항목을 모두 합쳐 64칸까지)`);
    if (c.returns != null && !JBX_VT.has(c.returns))
      throw bad(`명령어 '${k}' 의 "returns" 는 ${[...JBX_VT].join(' · ')} 중에서 씁니다`);
    cmds[k] = { params: ps, spec, returns: c.returns || null, doc: c.doc || null };
  }
  for (const [k, t] of Object.entries(man.values || {})) {
    if (!JBX_VT.has(t)) throw bad(`값 '${k}' 의 형식은 ${[...JBX_VT].join(' · ')} 중에서 씁니다`);
    vals[k] = t;
  }
  // 필요한 엔진 버전 (선언의 requires.engine: ">=1.2" 꼴) — 이 엔진보다 높으면 불러오지 않음
  const need = man.requires && man.requires.engine;
  if (need != null) {
    const m2 = /^\s*>=\s*(\d+)\.(\d+)(?:\.(\d+))?\s*$/.exec(String(need));
    if (!m2) throw bad(`requires.engine 은 ">=1.2" 꼴로 씁니다 (받은 값: ${need})`);
    const ev = JBX_ENGINE.split('.').map(Number);
    const nv = [+m2[1], +m2[2], +(m2[3] || 0)],
      cv = [ev[0], ev[1], ev[2] || 0];
    if (nv[0] > cv[0] || (nv[0] === cv[0] && (nv[1] > cv[1] || (nv[1] === cv[1] && nv[2] > cv[2]))))
      throw bad(
        `이 라이브러리는 엔진 ${m2[1]}.${m2[2]}${m2[3] ? '.' + m2[3] : ''} 이상이 필요합니다 (지금 엔진: ${JBX_ENGINE})`,
      );
  }
  const perms = Array.isArray(man.permissions) ? man.permissions : [];
  for (const q of perms) if (!JBX_PERMS.has(q)) throw bad(`알 수 없는 권한입니다: ${q}`);
  return {
    id: man.id,
    version: String(man.version || ''),
    path,
    cmds,
    vals,
    perms,
    requires: (man.requires && man.requires.libs) || [],
    wasm: ent['lib.wasm'].slice(),
    native: Object.keys(ent).some(k => k.startsWith('native/')),
    docs: Object.keys(ent)
      .filter(k => k.startsWith('doc/'))
      .map(k => ({ name: k.slice(4), text: td.decode(ent[k]) })),
    lang: jbxLangs(ent, td),
  };
}
// 라이브러리의 보이는 글 (0.9.5): lang/<언어>.json → {ko:{키:글}, …} (jdh.h 의 jdh_tr · 깨진 파일은 jdh lib build 가 막음 · 여기선 건너뜀)
function jbxLangs(ent, td) {
  const o = {};
  for (const k of Object.keys(ent)) {
    const m = /^lang\/(ko|en|ja|zh-CN|zh-TW)\.json$/.exec(k);
    if (!m) continue;
    try {
      const j = JSON.parse(td.decode(ent[k]));
      if (j && typeof j === 'object' && !Array.isArray(j)) o[m[1]] = j;
    } catch (e) {}
  }
  return o;
}
function jbxLangCode() {
  const l = String(
    (typeof LANG !== 'undefined' && LANG) || (typeof navigator !== 'undefined' && navigator.language) || 'en',
  ).toLowerCase();
  return l.startsWith('ko')
    ? 'ko'
    : l.startsWith('ja')
      ? 'ja'
      : l.startsWith('zh')
        ? /tw|hk|hant/.test(l)
          ? 'zh-TW'
          : 'zh-CN'
        : 'en';
}
// 프로젝트의 lib/*.jbx (예전 자리 ext/*.jbx 도) → Map(id → 라이브러리)
function jbxScan(files) {
  const reg = new Map();
  for (const f of Object.keys(files).sort()) {
    if (!/^(lib|ext)\/[^/]+\.jbx$/i.test(f)) continue;
    let c = JBX_CACHE.get(f);
    if (!c || c.src !== files[f]) {
      c = { src: files[f], lib: jbxRead(files[f], f) };
      JBX_CACHE.set(f, c);
    }
    if (reg.has(c.lib.id))
      throw new JBError(
        `라이브러리 id '${c.lib.id}' 이(가) 여러 파일에 중복되었습니다: ${reg.get(c.lib.id).path}, ${f}`,
        1,
        f,
      );
    reg.set(c.lib.id, c.lib);
  }
  return reg;
}
// host 함수 → 필요한 권한 ('' = 늘 쓸 수 있음) — jdh 의 HOSTFN 과 같게
const JBX_HOST = {
  log: '',
  error: '',
  call: '',
  lang: '',
  tr: '',
  draw_clear: 'draw',
  draw_layer: 'draw',
  draw_rect: 'draw',
  draw_circle: 'draw',
  draw_line: 'draw',
  draw_text: 'draw',
  obj_exists: 'objects.read',
  obj_pos: 'objects.read',
  obj_scale: 'objects.read',
  obj_vel: 'objects.read',
  obj_color: 'objects.read',
  obj_text: 'objects.read',
  obj_set_pos: 'objects.write',
  obj_set_scale: 'objects.write',
  obj_set_vel: 'objects.write',
  obj_set_color: 'objects.write',
  obj_set_text: 'objects.write',
  file_size: 'files.read',
  file_read: 'files.read',
  file_write: 'files.write',
  store_set: 'store',
  store_get: 'store',
  store_remove: 'store',
  store_append: 'store',
  http_request: 'network',
  http_status: 'network',
  http_size: 'network',
  http_read: 'network',
  http_close: 'network',
  ws_open: 'network',
  ws_state: 'network|server',
  ws_send: 'network|server',
  ws_peek: 'network|server',
  ws_recv: 'network|server',
  ws_close: 'network|server',
  srv_listen: 'server',
  srv_listen_tls: 'server',
  srv_port: 'server',
  srv_limit: 'server',
  srv_close: 'server',
  srv_next: 'server',
  srv_ws: 'server',
  req_info: 'server',
  req_size: 'server',
  req_read: 'server',
  req_respond: 'server',
};
// "files.read": 이 프로젝트의 파일 → 바이트 (사용자 라이브러리 .jbx 는 빼고 · 그림 · 소리 · 글꼴은 data: 주소를 풂)
function jbxFiles(files) {
  const m = new Map(),
    bin = /\.(png|jpe?g|gif|webp|bmp|wav|mp3|ogg|m4a|ttf|otf)$/i,
    te = new TextEncoder();
  for (const [p, v] of Object.entries(files || {})) {
    if (jbxPathP(p) || typeof v !== 'string') continue;
    const d = bin.test(p) && /^data:[^;,]*;base64,(.*)$/.exec(v);
    if (d) {
      const b = atob(d[1]),
        u = new Uint8Array(b.length);
      for (let i = 0; i < b.length; i++) u[i] = b.charCodeAt(i);
      m.set(p, u);
    } else m.set(p, te.encode(v));
  }
  return m;
}
// 사용자 라이브러리 (.jbx) — 엔진 1.8 부터 C 하위 언어와 같은 믿음: 격리 없이 엔진과 같은 스레드에서 lib.wasm 을 돌림
//   명령어 · 값은 바로 (한 박자 늦지 않음) · 명령어는 "returns" 가 있으면 값을 돌려줌 · 쓰기 · 그리기는 바로 엔진에
//   실행기 (EXE) 의 run.c · gfx.c · render.c 와 같은 뜻
const JBX_NET_CAP = 16 << 20;
function jbxInstance(lib, man, files, host, io) {
  const td = new TextDecoder('utf-8'),
    te = new TextEncoder();
  let X = null;
  const L = { lib, X: null, layer: [], lw: 0, ln: 0, dn: 0, NET: new Map(), seq: 0 };
  const mem = () => new Uint8Array(X.memory.buffer),
    dv = () => new DataView(X.memory.buffer);
  const cstr = p => {
    if (!p) return '';
    const m = mem();
    let e = p;
    while (e < m.length && m[e]) e++;
    return td.decode(m.slice(p, e));
  };
  const HEX = /^#?([0-9a-fA-F]{3}|[0-9a-fA-F]{6})$/;
  const col = p => {
    const c = cstr(p);
    if (!HEX.test(c)) throw new Error('색은 헥스코드여야 합니다 (예: "#ff8800") — 받은 값: "' + c + '"');
    const h = c.replace('#', '');
    return '#' + (h.length === 3 ? h.replace(/./g, '$&$&') : h);
  };
  const fin = (...a) => a.every(Number.isFinite);
  const drew = () => {
    if (host) host.redraw();
  };
  const drawAdd = op => {
    if (L.dn >= 20000)
      throw new Error('그리기 층에 그린 것이 너무 많습니다 (20000개까지 · jdh_draw_clear 로 지우세요)');
    L.dn++;
    op.lw = L.lw;
    op.ln = L.ln;
    L.layer.push(op);
    drew();
  };
  const objs = () => {
    try {
      return host && host.objs();
    } catch (e) {
      return null;
    }
  };
  const objR = p => {
    const m = objs(),
      o = m && m.get(cstr(p));
    if (o && o.kind === 'text') host.fit(o);
    return o || null;
  };
  const objW = p => {
    const id = cstr(p),
      m = objs();
    if (!m || !m.has(id)) throw new Error("오브젝트 '" + id + "' 이(가) 없습니다");
    return id;
  };
  const out2 = (d, a, b) => {
    if (!d) return 0;
    const v = dv();
    if (a) v.setFloat64(a, d[0], true);
    if (b) v.setFloat64(b, d[1], true);
    return 1;
  };
  const outS = (s, p, n) => {
    const b = te.encode(s);
    if (p && n > 0) {
      const k = Math.min(b.length, n - 1),
        m = mem();
      m.set(b.subarray(0, k), p);
      m[p + k] = 0;
    }
    return b.length;
  };
  const fileOf = p => {
    const path = cstr(p);
    return files && !jbxPathP(path) ? files.get(path) || null : null;
  };
  const netId = () => (L.NET.size >= 64 ? 0 : ++L.seq);
  const HOST = {
    log: p => {
      (io.log || io.sys) && (io.log || io.sys)(`[${lib.id}] ${cstr(p)}`);
    },
    // JB 함수 부르기 (엔진 1.8 · jdh.h 의 jdh_call) — EXE 의 run.c jdh_call 과 같은 뜻 · JB 가 부른 명령 · 값 안에서만
    call(fp, ap, o, n) {
      if (!L.cur)
        throw new Error('jdh_call 은 JB 가 부른 명령 · 값 안에서만 쓸 수 있습니다 (JDH_INIT · JDH_FRAME 에서는 안 됨)');
      const r = host && host.callJb ? host.callJb(cstr(fp), cstr(ap), L.cur) : null;
      return r == null ? -1 : outS(r, o, n);
    },
    error: p => {
      throw new Error(cstr(p));
    },
    lang: (o, n) => outS(jbxLangCode(), o, n),
    tr(k, o, n) {
      const key = cstr(k),
        T = lib.lang || {},
        c = jbxLangCode();
      for (const w of [c, 'en', 'ko']) {
        const t = T[w];
        if (t && typeof t[key] === 'string') return outS(t[key], o, n);
      }
      return outS(key, o, n);
    },
    draw_clear() {
      L.layer = [];
      L.dn = 0;
      drew();
    },
    draw_layer(k, n) {
      if (k !== 0 && k !== 1 && k !== 2)
        throw new Error(
          'jdh_draw_layer 의 층은 JDH_LAYER_OWN · JDH_LAYER_OBJECT · JDH_LAYER_UI 중 하나입니다 (받은 값: ' + k + ')',
        );
      L.lw = k;
      L.ln = k === 1 ? n | 0 : 0;
    },
    draw_rect(x, y, w, h, c) {
      const k = col(c);
      if (fin(x, y, w, h)) drawAdd({ k: 1, x, y, w, h, color: k });
    },
    draw_circle(x, y, w, h, c) {
      const k = col(c);
      if (fin(x, y, w, h)) drawAdd({ k: 2, x, y, w, h, color: k });
    },
    draw_line(x1, y1, x2, y2, w, c) {
      const k = col(c);
      if (fin(x1, y1, x2, y2, w)) drawAdd({ k: 3, x: x1, y: y1, x2, y2, w, color: k });
    },
    draw_text(x, y, s, t, c) {
      const k = col(c),
        tx = cstr(t);
      if (fin(x, y, s)) drawAdd({ k: 4, x, y, size: s, text: tx, color: k, outline: 0 });
    },
    obj_exists(p) {
      const m = objs();
      return m && m.has(cstr(p)) ? 1 : 0;
    },
    obj_pos(p, a, b) {
      const o = objR(p);
      return out2(o && o.pos.d, a, b);
    },
    obj_scale(p, a, b) {
      const o = objR(p);
      return out2(o && o.scale.d, a, b);
    },
    obj_vel(p, a, b) {
      const o = objR(p);
      return out2(o && ((o.vel && o.vel.d) || [0, 0]), a, b);
    },
    obj_color(p, s, n) {
      const o = objR(p);
      return o ? outS(String(o.color), s, n) : -1;
    },
    obj_text(p, s, n) {
      const o = objR(p);
      return o && o.kind === 'text' ? outS(String(o.text), s, n) : -1;
    },
    obj_set_pos(p, x, y) {
      const id = objW(p);
      if (fin(x, y)) host.set(10, id, x, y);
    },
    obj_set_scale(p, w, h) {
      const id = objW(p);
      if (fin(w, h)) host.set(11, id, w, h);
    },
    obj_set_vel(p, x, y) {
      const id = objW(p);
      if (fin(x, y)) host.set(12, id, x, y);
    },
    obj_set_color(p, c) {
      const id = objW(p),
        k = col(c);
      host.set(13, id, k);
    },
    obj_set_text(p, t) {
      const id = objW(p);
      host.set(14, id, cstr(t));
    },
    file_size(p) {
      const f = fileOf(p);
      return f ? f.length : -1;
    },
    file_read(p, b, n) {
      const f = fileOf(p);
      if (!f) return -1;
      const k = Math.max(0, Math.min(n, f.length));
      if (k && b) mem().set(f.subarray(0, k), b);
      return k;
    },
    // "files.write" — 프로젝트 안 파일만 (u02 의 jdh_file_write 와 같은 규칙) · 파일 허락이 없으면 -1
    file_write(p, b, n) {
      const path = cstr(p);
      if (
        !files ||
        !host ||
        !host.fileWrite ||
        !path ||
        /^[\/\\]/.test(path) ||
        path.includes('..') ||
        path.includes(':') ||
        jbxPathP(path) ||
        n < 0
      )
        return -1;
      const d = mem().slice(b, b + n),
        r = host.fileWrite(path, d);
      if (r >= 0) files.set(path, d);
      return r;
    },
    // "store" — Use Store 와 같은 모음 (값은 JSON 글자)
    store_set(c, k, j) {
      return host && host.store ? host.store('set', cstr(c), cstr(k), cstr(j)) : 0;
    },
    store_get(c, k, o, n) {
      const t = host && host.store ? host.store('get', cstr(c), cstr(k)) : null;
      if (t === null) return -1;
      const u = new TextEncoder().encode(t);
      if (o && n > 0) {
        const m = Math.min(u.length, n - 1);
        mem().set(u.subarray(0, m), o);
        mem()[o + m] = 0;
      }
      return u.length;
    },
    store_remove(c, k) {
      return host && host.store ? host.store('remove', cstr(c), cstr(k)) : 0;
    },
    store_append(c, j) {
      return host && host.store ? host.store('append', cstr(c), '', cstr(j)) : 0;
    },
    // "network" — 실행기(EXE) 의 net.c 와 같은 뜻 · 허락하지 않았으면 (man.net 이 아니면) 시작하지 못함 (0)
    http_request(m, u, h, b, n) {
      if (!man.net) return 0;
      const method = cstr(m),
        url = cstr(u);
      if (!/^https?:\/\//.test(url) || url.length > 3900 || n < 0 || n > JBX_NET_CAP || !method || method.length > 12)
        return 0;
      const id = netId();
      if (!id) return 0;
      const hd = {};
      for (const ln of cstr(h).split('\n')) {
        const i = ln.indexOf(':');
        if (i > 0) hd[ln.slice(0, i).trim()] = ln.slice(i + 1).trim();
      }
      const e = { k: 1, status: -1, body: null, ac: new AbortController() };
      L.NET.set(id, e);
      try {
        fetch(url, {
          method,
          headers: hd,
          body: b && n > 0 ? mem().slice(b, b + n) : undefined,
          cache: 'no-store',
          credentials: 'omit',
          signal: e.ac.signal,
        })
          .then(r =>
            r.arrayBuffer().then(a => {
              if (a.byteLength > JBX_NET_CAP) throw new Error('too big');
              e.body = new Uint8Array(a);
              e.status = r.status;
            }),
          )
          .catch(() => {
            e.status = 0;
          });
      } catch (x) {
        e.status = 0;
      }
      return id;
    },
    http_status(id) {
      const e = L.NET.get(id);
      return e && e.k === 1 ? e.status : 0;
    },
    http_size(id) {
      const e = L.NET.get(id);
      return e && e.k === 1 && e.status > 0 ? e.body.length : 0;
    },
    http_read(id, off, buf, n) {
      const e = L.NET.get(id);
      if (!e || e.k !== 1 || e.status <= 0 || off < 0 || off >= e.body.length || n <= 0 || !buf) return 0;
      const k = Math.min(n, e.body.length - off);
      mem().set(e.body.subarray(off, off + k), buf);
      return k;
    },
    http_close(id) {
      const e = L.NET.get(id);
      if (e && e.k === 1) {
        try {
          e.ac.abort();
        } catch (x) {}
        L.NET.delete(id);
      }
    },
    ws_open(u) {
      if (!man.net) return 0;
      const url = cstr(u);
      if (!/^wss?:\/\//.test(url) || url.length > 3900) return 0;
      const id = netId();
      if (!id) return 0;
      const e = { k: 2, st: 0, q: [], bytes: 0, ws: null };
      L.NET.set(id, e);
      try {
        const w = new WebSocket(url);
        w.binaryType = 'arraybuffer';
        e.ws = w;
        let opened = false;
        w.onopen = () => {
          opened = true;
          e.st = 1;
        };
        w.onmessage = v => {
          const d = typeof v.data === 'string' ? te.encode(v.data) : new Uint8Array(v.data);
          if (e.bytes + d.length > JBX_NET_CAP) return;
          e.q.push(d);
          e.bytes += d.length;
        };
        w.onclose = () => {
          e.st = opened ? 2 : -1;
        };
        w.onerror = () => {};
      } catch (x) {
        e.st = -1;
      }
      return id;
    },
    ws_state(id) {
      const e = L.NET.get(id);
      return e && e.k === 2 ? e.st : -1;
    },
    ws_send(id, p, n, text) {
      const e = L.NET.get(id);
      if (!e || e.k !== 2 || e.st !== 1 || n < 0 || n > JBX_NET_CAP || (n && !p)) return 0;
      const d = mem().slice(p, p + n);
      try {
        e.ws.send(text ? td.decode(d) : d);
        return 1;
      } catch (x) {
        return 0;
      }
    },
    ws_peek(id) {
      const e = L.NET.get(id);
      return e && e.k === 2 && e.q.length ? e.q[0].length : -1;
    },
    ws_recv(id, buf, n) {
      const e = L.NET.get(id);
      if (!e || e.k !== 2 || !e.q.length) return -1;
      const d = e.q.shift();
      e.bytes -= d.length;
      if (buf && n > 0) mem().set(d.subarray(0, Math.min(n, d.length)), buf);
      return d.length;
    },
    ws_close(id) {
      const e = L.NET.get(id);
      if (e && e.k === 2) {
        try {
          if (e.ws) e.ws.close();
        } catch (x) {}
        L.NET.delete(id);
      }
    },
    // "server" — 브라우저 안에서는 포트를 열 수 없음: 늘 실패 (EXE 의 net.c 만 됨)
    srv_listen() {
      return 0;
    },
    srv_listen_tls() {
      return 0;
    },
    srv_port() {
      return 0;
    },
    srv_limit() {
      return 0;
    },
    srv_close() {},
    srv_next() {
      return 0;
    },
    srv_ws() {
      return 0;
    },
    req_info() {
      return -1;
    },
    req_size() {
      return 0;
    },
    req_read() {
      return 0;
    },
    req_respond() {
      return 0;
    },
  };
  // 파일 · 환경 변수는 "없음" 으로, 시계와 난수만 실제 값으로
  const WASI = {
    proc_exit() {
      throw new Error('라이브러리가 멈췄습니다 (abort · exit)');
    },
    environ_sizes_get(a, b) {
      dv().setUint32(a, 0, true);
      dv().setUint32(b, 0, true);
      return 0;
    },
    environ_get() {
      return 0;
    },
    args_sizes_get(a, b) {
      dv().setUint32(a, 0, true);
      dv().setUint32(b, 0, true);
      return 0;
    },
    args_get() {
      return 0;
    },
    fd_prestat_get() {
      return 8;
    },
    fd_prestat_dir_name() {
      return 8;
    },
    fd_fdstat_get() {
      return 8;
    },
    fd_close() {
      return 8;
    },
    fd_seek() {
      return 8;
    },
    fd_read() {
      return 8;
    },
    fd_write(fd, iov, n, out) {
      let t = 0;
      const d = dv();
      for (let i = 0; i < n; i++) t += d.getUint32(iov + i * 8 + 4, true);
      d.setUint32(out, t, true);
      return 0;
    }, // printf 등은 버림
    clock_time_get(id, pr, out) {
      dv().setBigUint64(out, BigInt(Math.round((id === 0 ? Date.now() : performance.now()) * 1e6)), true);
      return 0;
    },
    clock_res_get(id, out) {
      dv().setBigUint64(out, 1000000n, true);
      return 0;
    },
    random_get(p, n) {
      const m = mem();
      for (let i = 0; i < n; i += 65536) crypto.getRandomValues(m.subarray(p + i, p + Math.min(n, i + 65536)));
      return 0;
    },
  };
  const scratch = n => {
    const p = X.jdh_scratch ? X.jdh_scratch(n + 8) : 0;
    if (!p) throw new Error('인자를 넣을 메모리가 모자랍니다 (글자 · 리스트 · 행렬이 너무 큽니다)');
    return (p + 7) & ~7;
  };
  const putStr = v => {
    const b = te.encode(String(v)),
      p = scratch(b.length + 1),
      m = mem();
    m.set(b, p);
    m[p + b.length] = 0;
    return p;
  };
  const put1 = (a, t, v) => {
    if (t === 'int' || t === 'bit') a.push(v | 0);
    else if (t === 'float') a.push(+v);
    else a.push(putStr(v));
  };
  L.ready = (async () => {
    const mod = await WebAssembly.compile(lib.wasm),
      imp = { jdh: {} };
    // 엔진 기능은 선언한 권한 (permissions) 의 것만 · C 표준 라이브러리가 바깥(파일 · 시계 등)을 부르는 자리는 "지원하지 않음"
    for (const im of WebAssembly.Module.imports(mod)) {
      if (im.kind !== 'function') continue;
      if (im.module === 'jdh') {
        const need = man.host[im.name];
        if (need === undefined || !HOST[im.name])
          throw new Error('jdh_' + im.name + ' 은(는) 엔진이 주는 함수가 아닙니다');
        if (need && !need.split('|').some(q => man.perms.includes(q)))
          throw new Error(
            'jdh_' +
              im.name +
              ' 을(를) 쓰려면 선언의 "permissions" 에 "' +
              need.split('|').join('" 나 "') +
              '" 가 있어야 합니다',
          );
        imp.jdh[im.name] = HOST[im.name];
        continue;
      }
      (imp[im.module] || (imp[im.module] = {}))[im.name] = WASI[im.name] || (() => 52);
    }
    X = L.X = (await WebAssembly.instantiate(mod, imp)).exports;
    if (!X.memory) throw new Error('컴파일된 구현에 memory 가 없습니다');
    if (X._initialize) X._initialize();
    const miss = Object.keys(lib.cmds)
      .filter(k => typeof X['jdh_cmd_' + k] !== 'function')
      .concat(Object.keys(lib.vals).filter(k => typeof X['jdh_val_' + k] !== 'function'));
    if (miss.length) throw new Error(`컴파일된 구현에 선언된 명령어 · 값이 없습니다: ${miss.join(', ')}`);
    if (X.jdh_init) X.jdh_init();
  })();
  // 명령어: 인자를 wasm 메모리에 넣고 부름 → 돌려준 값 (returns 가 없으면 undefined)
  L.call = (name, args) => {
    const sp = lib.cmds[name].spec,
      f = X['jdh_cmd_' + name];
    if (X.jdh_scratch && !L.depth) X.jdh_scratch(-1); // jdh_call 로 다시 들어온 호출이면 바깥 인자를 지우지 않음
    const a = [];
    // 리스트 [a, b] → 항목마다 한 칸 · [형식, ...] → 배열 주소 · 개수 · 행렬 → 주소 (행 순서) 뒤에 ... 인 크기
    sp.forEach((t, i) => {
      const v = args[i];
      if (t.k === 'mat12') {
        a.push(+v[0], +v[1]);
      } else if (t.k === 'list' && !t.var) t.el.forEach((e, q) => put1(a, e, v[q]));
      else if (t.k === 'list') {
        const e = t.el[0],
          n = v.length;
        if (e === 'string') {
          const ps = v.map(putStr),
            p = scratch(4 * n),
            d = dv();
          ps.forEach((x, q) => d.setUint32(p + 4 * q, x, true));
          a.push(p, n);
        } else {
          const p = scratch((e === 'float' ? 8 : 4) * n),
            d = dv();
          for (let q = 0; q < n; q++) {
            if (e === 'float') d.setFloat64(p + 8 * q, +v[q], true);
            else d.setInt32(p + 4 * q, v[q] | 0, true);
          }
          a.push(p, n);
        }
      } else if (t.k === 'compound') a.push(putStr(jbJson(v)));
      else if (t.k === 'matrix') {
        const n = v.d.length,
          p = scratch(8 * n),
          d = dv();
        for (let q = 0; q < n; q++) d.setFloat64(p + 8 * q, +v.d[q], true);
        a.push(p);
        if (!t.r) a.push(v.r);
        if (!t.c) a.push(v.c);
      } else put1(a, t.k, v);
    });
    const r = f.apply(null, a),
      rt = lib.cmds[name].returns;
    return rt === 'string' || rt === 'compound' ? cstr(r) : r;
  };
  L.val = name => {
    const r = X['jdh_val_' + name]();
    const t = lib.vals[name];
    return t === 'string' || t === 'compound' ? cstr(r) : r;
  };
  return L;
}
const JBEXT = {
  live: new Map(),
  raf: 0,
  host: null,
  kept: [], // kept: 실행이 끝난 뒤에도 화면에 남는 그리기 층 (다음 실행까지 · EXE 도 창이 닫힐 때까지 남음)
  // 실행 시작: 이 프로그램이 쓰는 라이브러리마다 lib.wasm 을 같은 스레드에 올림 (끝날 때까지 기다림 — 그 뒤 호출 · 값은 바로)
  //   host: 엔진 쪽 (오브젝트 · 다시 그리기) · grant: files.read 를 허락한 라이브러리 id
  async start(prog, io, onErr, host) {
    this.stopAll();
    this.kept = [];
    if (!prog.exts || !prog.exts.size) return;
    this.host = host || null;
    const grant = io.extGrant || new Set(),
      netGrant = io.extNet || new Set();
    const all = [];
    for (const lib of prog.exts.values()) {
      const man = {
        perms: lib.perms.slice(),
        host: JBX_HOST,
        net: lib.perms.includes('network') && netGrant.has(lib.id),
      };
      if ((lib.perms.includes('files.read') || lib.perms.includes('files.write')) && !grant.has(lib.id))
        io.sys && io.sys(`⧉ 라이브러리 ${lib.id}: 파일 읽기 · 쓰기를 허락하지 않아 파일이 없는 것처럼 실행합니다`);
      if (lib.perms.includes('network') && !netGrant.has(lib.id))
        io.sys && io.sys(`⧉ 라이브러리 ${lib.id}: 네트워크를 허락하지 않아 접속하지 않습니다`);
      if (lib.perms.includes('server') && !lib.id.startsWith('src_'))
        io.sys &&
          io.sys(`⧉ 라이브러리 ${lib.id}: 서버 (접속 받기) 는 EXE 에서만 됩니다 — 여기서는 포트를 열지 않습니다`);
      const fperm = lib.perms.includes('files.read') || lib.perms.includes('files.write'),
        files = fperm && grant.has(lib.id) ? jbxFiles(prog.files) : null; // files.read · files.write = 같은 파일 허락
      const L = jbxInstance(lib, man, files, this.host, io);
      L.onErr = onErr;
      this.live.set(lib.id, L);
      all.push(
        L.ready.then(
          () => {
            L.ok = true;
            io.sys && io.sys(`⧉ 라이브러리 ${lib.id}${lib.version ? ' ' + lib.version : ''}`);
          },
          e => {
            L.dead = true;
            onErr(new JBError(`라이브러리 '${lib.id}' 을(를) 시작하지 못했습니다: ${e.message || e}`, 1, lib.path));
          },
        ),
      );
    }
    await Promise.all(all);
    // 화면 프레임마다 JDH_FRAME (실행이 끝나면 멈춤)
    const fr = [...this.live.values()].filter(L => L.ok && L.X.jdh_frame);
    if (fr.length && typeof requestAnimationFrame !== 'undefined') {
      let last = performance.now();
      const tick = () => {
        if (!this.live.size) return;
        const n = performance.now(),
          dt = n - last;
        last = n;
        for (const L of fr) {
          if (L.dead) continue;
          try {
            L.X.jdh_frame(dt);
          } catch (e) {
            L.dead = true;
            L.onErr(new JBError(`라이브러리 '${L.lib.id}': ${e.message || e}`, 1, L.lib.path));
          }
        }
        this.raf = requestAnimationFrame(tick);
      };
      this.raf = requestAnimationFrame(tick);
    }
  },
  layers() {
    const a = this.kept.slice();
    for (const L of this.live.values()) if (L.layer.length) a.push(L.layer);
    return a;
  },
  lib(id, c) {
    const L = this.live.get(id);
    if (!L || !L.ok || L.dead) throw new JBError(`라이브러리 '${id}' 이(가) 시작되지 않았습니다`, c.line, c.file);
    return L;
  },
  // 명령 호출 (바로 · 돌려준 값이 있으면 그것을 형식에 맞게)
  call(id, name, args, c) {
    const L = this.lib(id, c);
    let r;
    const pc = L.cur;
    L.cur = c;
    L.depth = (L.depth || 0) + 1;
    try {
      r = L.call(name, args);
    } catch (e) {
      if (e instanceof JBError) throw e;
      throw new JBError(`라이브러리 '${id}': ${e.message || e}`, c.line, c.file);
    } finally {
      L.cur = pc;
      L.depth--;
    }
    const rt = L.lib.cmds[name].returns;
    return rt ? this.conv(id, name, rt, r, c) : undefined;
  },
  val(id, name, ty, e) {
    const L = this.lib(id, e);
    let v;
    const pc = L.cur;
    L.cur = e;
    L.depth = (L.depth || 0) + 1;
    try {
      v = L.val(name);
    } catch (x) {
      if (x instanceof JBError) throw x;
      throw new JBError(`라이브러리 '${id}': ${x.message || x}`, e.line, e.file);
    } finally {
      L.cur = pc;
      L.depth--;
    }
    return this.conv(id, name, ty, v, e);
  },
  conv(id, name, ty, v, e) {
    if (ty === 'compound') {
      // JSON → compound (jaw.loadJson 과 같은 규칙 · 빈 글자 = []) — EXE 의 ext_ret 과 같은 문구
      const s = v == null ? '' : String(v);
      if (!s.trim()) return { items: [], comp: true };
      let j;
      try {
        j = JSON.parse(s);
      } catch (x) {
        throw new JBError(`라이브러리 '${id}' 의 값 '${name}' 이(가) 올바른 JSON 이 아닙니다`, e.line, e.file);
      }
      let r;
      try {
        r = jsonToJb(j);
      } catch (x) {
        throw new JBError(
          `라이브러리 '${id}' 의 값 '${name}' 에 { } (객체)가 있습니다 — compound 값은 [ ] · 숫자 · 문자열 · true/false · null 만 씁니다`,
          e.line,
          e.file,
        );
      }
      return r && r.items ? r : { items: [r], comp: true };
    }
    return ty === 'string'
      ? v == null
        ? ''
        : String(v)
      : ty === 'bit'
        ? v
          ? 1
          : 0
        : ty === 'int'
          ? Number(v) | 0
          : Number(v) || 0;
  },
  stopAll() {
    if (this.raf) {
      cancelAnimationFrame(this.raf);
      this.raf = 0;
    }
    for (const L of this.live.values()) {
      if (L.layer.length) this.kept.push(L.layer);
      if (L.ok && !L.dead) {
        try {
          if (L.X.jdh_stop) L.X.jdh_stop();
        } catch (e) {}
      }
      for (const e of L.NET.values()) {
        try {
          if (e.ac) e.ac.abort();
          if (e.ws) e.ws.close();
        } catch (x) {}
      }
      L.dead = true;
    }
    this.live.clear();
    this.host = null;
  },
};
/*DEV-END*/
