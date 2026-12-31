const JBX = {
  le32(n) {
    const b = new Uint8Array(4);
    new DataView(b.buffer).setUint32(0, n >>> 0, true);
    return b;
  },
  le64(n) {
    const b = new Uint8Array(8);
    const v = new DataView(b.buffer);
    v.setUint32(0, n % 4294967296, true);
    v.setUint32(4, Math.floor(n / 4294967296), true);
    return b;
  },
  cat(parts) {
    let n = 0;
    for (const p of parts) n += p.length;
    const o = new Uint8Array(n);
    let k = 0;
    for (const p of parts) {
      o.set(p, k);
      k += p.length;
    }
    return o;
  },
  utf8(s) {
    return new TextEncoder().encode(s);
  },
  b64(s) {
    const b = atob(s),
      u = new Uint8Array(b.length);
    for (let i = 0; i < b.length; i++) u[i] = b.charCodeAt(i);
    return u;
  },
  tob64(u8) {
    let s = '';
    for (let i = 0; i < u8.length; i += 0x8000) s += String.fromCharCode.apply(null, u8.subarray(i, i + 0x8000));
    return btoa(s);
  },
  async gunzip(u8) {
    return new Uint8Array(
      await new Response(new Blob([u8]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer(),
    );
  },
  async deflate(u8) {
    return new Uint8Array(
      await new Response(new Blob([u8]).stream().pipeThrough(new CompressionStream('deflate-raw'))).arrayBuffer(),
    );
  },
  async sha256(u8) {
    return new Uint8Array(await crypto.subtle.digest('SHA-256', u8));
  },
  crc32(u8) {
    if (!JBX._crc) {
      const t = new Uint32Array(256);
      for (let n = 0; n < 256; n++) {
        let c = n;
        for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
        t[n] = c >>> 0;
      }
      JBX._crc = t;
    }
    const T = JBX._crc;
    let c = 0xffffffff;
    for (let i = 0; i < u8.length; i++) c = T[(c ^ u8[i]) & 255] ^ (c >>> 8);
    return (c ^ 0xffffffff) >>> 0;
  },
  // 프로젝트 파일 → 바이트 (그림 · 소리 · 글꼴은 data URL 문자열)
  fileBytes(name, v) {
    if (typeof v !== 'string') return v;
    const m = /^data:[^;,]*;base64,(.*)$/s.exec(v);
    return m ? JBX.b64(m[1]) : JBX.utf8(v);
  },

  /* ---------- EXE ---------- */
  async exe(runtimeGzB64, files) {
    const rt = await JBX.gunzip(JBX.b64(runtimeGzB64));
    const parts = [rt, JBX.utf8('JBPK'), JBX.le32(Object.keys(files).length)];
    for (const k of Object.keys(files).sort()) {
      const p = JBX.utf8(k),
        d = JBX.fileBytes(k, files[k]);
      parts.push(JBX.le32(p.length), p, JBX.le32(d.length), d);
    }
    parts.push(JBX.le64(rt.length), JBX.utf8('JBPAYLD1'));
    return JBX.cat(parts);
  },

  // exe 의 아이콘 (RT_ICON · 32 비트 DIB 크기별) 을 그 자리에서 바꿈 — px(s) = s×s RGBA · 바꾼 개수
  exeIcon(bin, px) {
    const v = new DataView(bin.buffer, bin.byteOffset, bin.byteLength);
    const pe = v.getUint32(0x3c, true);
    if (v.getUint32(pe, true) !== 0x4550) return 0;
    const nsec = v.getUint16(pe + 6, true),
      optSz = v.getUint16(pe + 20, true),
      opt = pe + 24;
    const dd = opt + (v.getUint16(opt, true) === 0x20b ? 112 : 96);
    const rva = v.getUint32(dd + 16, true);
    if (!rva) return 0;
    const secs = [];
    for (let i = 0; i < nsec; i++) {
      const p = opt + optSz + i * 40;
      secs.push({
        va: v.getUint32(p + 12, true),
        vs: Math.max(v.getUint32(p + 8, true), v.getUint32(p + 16, true)),
        raw: v.getUint32(p + 20, true),
      });
    }
    const off = r => {
      for (const x of secs) if (r >= x.va && r < x.va + x.vs) return r - x.va + x.raw;
      return -1;
    };
    const base = off(rva);
    if (base < 0) return 0;
    const ents = d => {
      const n = v.getUint16(base + d + 12, true) + v.getUint16(base + d + 14, true),
        o = [];
      for (let i = 0; i < n; i++) {
        const p = base + d + 16 + i * 8;
        o.push({ id: v.getUint32(p, true), to: v.getUint32(p + 4, true) });
      }
      return o;
    };
    let done = 0;
    for (const t of ents(0)) {
      if (t.id !== 3 || !(t.to & 0x80000000)) continue;
      for (const ic of ents(t.to & 0x7fffffff)) {
        if (!(ic.to & 0x80000000)) continue;
        for (const lg of ents(ic.to & 0x7fffffff)) {
          if (lg.to & 0x80000000) continue;
          const de = base + lg.to,
            p = off(v.getUint32(de, true)),
            size = v.getUint32(de + 4, true);
          if (p < 0 || v.getUint32(p, true) !== 40 || v.getUint16(p + 14, true) !== 32) continue;
          const s = v.getInt32(p + 4, true);
          if (s < 1 || s > 256 || v.getInt32(p + 8, true) !== s * 2) continue;
          const mask = Math.ceil(s / 32) * 4 * s;
          if (40 + s * s * 4 + mask > size) continue;
          const rgba = px(s);
          let q = p + 40;
          for (let y = s - 1; y >= 0; y--)
            for (let x = 0; x < s; x++) {
              const k = (y * s + x) * 4;
              bin[q++] = rgba[k + 2];
              bin[q++] = rgba[k + 1];
              bin[q++] = rgba[k];
              bin[q++] = rgba[k + 3];
            }
          bin.fill(0, q, q + mask);
          done++;
        }
      }
    }
    return done;
  },

  /* ---------- 바이너리 XML (AndroidManifest.xml) ---------- */
  // el: {name, attrs:[{name, ns(true=android), id(리소스 id), type:'str'|'int'|'bool'|'ref', v}], kids:[]}
  axml(root) {
    const ANDROID = 'http://schemas.android.com/apk/res/android';
    const resAttrs = [],
      strs = []; // 리소스 id 가 있는 속성 이름이 문자열 풀의 맨 앞 (리소스 맵과 같은 순서)
    const walk = e => {
      for (const a of e.attrs)
        if (a.id && !resAttrs.some(x => x.name === a.name)) resAttrs.push({ name: a.name, id: a.id });
      for (const k of e.kids || []) walk(k);
    };
    walk(root);
    resAttrs.sort((a, b) => a.id - b.id);
    for (const a of resAttrs) strs.push(a.name);
    const S = s => {
      let i = strs.indexOf(s);
      if (i < 0) {
        strs.push(s);
        i = strs.length - 1;
      }
      return i;
    };
    S('android');
    S(ANDROID);
    const walk2 = e => {
      S(e.name);
      for (const a of e.attrs) {
        S(a.name);
        if (a.type === 'str') S(a.v);
      }
      for (const k of e.kids || []) walk2(k);
    };
    walk2(root);
    // 문자열 풀 (UTF-16)
    const enc = s => {
      const u = new Uint8Array(2 + s.length * 2 + 2);
      const v = new DataView(u.buffer);
      v.setUint16(0, s.length, true);
      for (let i = 0; i < s.length; i++) v.setUint16(2 + i * 2, s.charCodeAt(i), true);
      return u;
    };
    const sd = strs.map(enc);
    let dataLen = sd.reduce((a, b) => a + b.length, 0);
    const pad = (4 - (dataLen % 4)) % 4;
    const hdr = 28,
      offs = strs.length * 4,
      poolSize = hdr + offs + dataLen + pad;
    const pool = new Uint8Array(poolSize),
      pv = new DataView(pool.buffer);
    pv.setUint16(0, 0x0001, true);
    pv.setUint16(2, hdr, true);
    pv.setUint32(4, poolSize, true);
    pv.setUint32(8, strs.length, true);
    pv.setUint32(12, 0, true);
    pv.setUint32(16, 0, true);
    pv.setUint32(20, hdr + offs, true);
    pv.setUint32(24, 0, true);
    let o = 0;
    sd.forEach((b, i) => {
      pv.setUint32(hdr + i * 4, o, true);
      pool.set(b, hdr + offs + o);
      o += b.length;
    });
    const rm = new Uint8Array(8 + resAttrs.length * 4),
      rv = new DataView(rm.buffer);
    rv.setUint16(0, 0x0180, true);
    rv.setUint16(2, 8, true);
    rv.setUint32(4, rm.length, true);
    resAttrs.forEach((a, i) => rv.setUint32(8 + i * 4, a.id, true));
    const chunks = [];
    let line = 1;
    const node = (type, size) => {
      const b = new Uint8Array(size),
        v = new DataView(b.buffer);
      v.setUint16(0, type, true);
      v.setUint16(2, 16, true);
      v.setUint32(4, size, true);
      v.setUint32(8, line++, true);
      v.setInt32(12, -1, true);
      return [b, v];
    };
    {
      const [b, v] = node(0x0100, 24);
      v.setUint32(16, S('android'), true);
      v.setUint32(20, S(ANDROID), true);
      chunks.push(b);
    }
    const TYPES = { str: 0x03, int: 0x10, hex: 0x11, bool: 0x12, ref: 0x01 };
    const elem = e => {
      const at = [...e.attrs].sort((a, b) => (a.id ? a.id : 0x7fffffff) - (b.id ? b.id : 0x7fffffff));
      const [b, v] = node(0x0102, 36 + at.length * 20);
      v.setInt32(16, -1, true);
      v.setUint32(20, S(e.name), true);
      v.setUint16(24, 20, true);
      v.setUint16(26, 20, true);
      v.setUint16(28, at.length, true);
      v.setUint16(30, 0, true);
      v.setUint16(32, 0, true);
      v.setUint16(34, 0, true);
      at.forEach((a, i) => {
        const p = 36 + i * 20;
        v.setInt32(p, a.ns ? S(ANDROID) : -1, true);
        v.setUint32(p + 4, S(a.name), true);
        v.setInt32(p + 8, a.type === 'str' ? S(a.v) : -1, true);
        v.setUint16(p + 12, 8, true);
        v.setUint8(p + 14, 0);
        v.setUint8(p + 15, TYPES[a.type]);
        v.setUint32(p + 16, a.type === 'str' ? S(a.v) : a.type === 'bool' ? (a.v ? 0xffffffff : 0) : a.v >>> 0, true);
      });
      chunks.push(b);
      for (const k of e.kids || []) elem(k);
      const [eb, ev] = node(0x0103, 24);
      ev.setInt32(16, -1, true);
      ev.setUint32(20, S(e.name), true);
      chunks.push(eb);
    };
    elem(root);
    {
      const [b, v] = node(0x0101, 24);
      v.setUint32(16, S('android'), true);
      v.setUint32(20, S(ANDROID), true);
      chunks.push(b);
    }
    const body = JBX.cat([pool, rm, ...chunks]);
    const head = new Uint8Array(8),
      hv = new DataView(head.buffer);
    hv.setUint16(0, 0x0003, true);
    hv.setUint16(2, 8, true);
    hv.setUint32(4, 8 + body.length, true);
    if (strs.length !== new Set(strs).size) throw new Error('axml: 문자열 중복');
    return JBX.cat([head, body]);
  },
  manifest(o) {
    const A = (name, id, type, v) => ({ name, id, ns: true, type, v });
    const orient = { auto: 10, portrait: 7, landscape: 6 }[o.orientation] ?? 10; // fullSensor · sensorPortrait · sensorLandscape
    return JBX.axml({
      name: 'manifest',
      attrs: [
        A('versionCode', 0x0101021b, 'int', o.versionCode),
        A('versionName', 0x0101021c, 'str', o.versionName),
        { name: 'package', type: 'str', v: o.pkg },
      ],
      kids: [
        {
          name: 'uses-sdk',
          attrs: [A('minSdkVersion', 0x0101020c, 'int', 24), A('targetSdkVersion', 0x01010270, 'int', 34)],
        },
        ...(o.net
          ? [{ name: 'uses-permission', attrs: [A('name', 0x01010003, 'str', 'android.permission.INTERNET')] }]
          : []), // 네트워크를 허락한 사용자 라이브러리 · zer.connect 가 있을 때만
        {
          name: 'application',
          attrs: [
            A('label', 0x01010001, 'str', o.label),
            A('icon', 0x01010002, 'ref', 0x7f010000),
            A('hardwareAccelerated', 0x010102d3, 'bool', true),
            A('allowBackup', 0x01010280, 'bool', true),
            ...(o.net ? [A('usesCleartextTraffic', 0x010104ec, 'bool', true)] : []),
          ],
          kids: [
            // ws:// · http:// (같은 네트워크의 PC 서버 등) — Android 9 부터는 기본으로 막힘
            {
              name: 'activity',
              attrs: [
                A('theme', 0x01010000, 'ref', 0x01030007),
                A('name', 0x01010003, 'str', 'com.jawbreaker.app.MainActivity'),
                A('exported', 0x01010010, 'bool', true),
                A('screenOrientation', 0x0101001e, 'int', orient),
                A('configChanges', 0x0101001f, 'hex', 0x0ff0),
                A('launchMode', 0x0101001d, 'int', 2),
              ],
              kids: [
                {
                  name: 'intent-filter',
                  attrs: [],
                  kids: [
                    { name: 'action', attrs: [A('name', 0x01010003, 'str', 'android.intent.action.MAIN')] },
                    { name: 'category', attrs: [A('name', 0x01010003, 'str', 'android.intent.category.LAUNCHER')] },
                  ],
                },
              ],
            },
          ],
        },
      ],
    });
  },

  /* ---------- zip (APK) ---------- */
  // entries: [{name, data, store(압축 안 함), align}] → {bytes, cdStart}
  async zip(entries) {
    const parts = [],
      central = [];
    let off = 0;
    for (const e of entries) {
      const nb = JBX.utf8(e.name),
        raw = e.data,
        crc = JBX.crc32(raw);
      let method = 0,
        comp = raw;
      if (!e.store) {
        const z = await JBX.deflate(raw);
        if (z.length < raw.length) {
          method = 8;
          comp = z;
        }
      }
      let extra = 0;
      if (method === 0 && e.align) {
        const pos = off + 30 + nb.length;
        extra = (e.align - (pos % e.align)) % e.align;
      }
      const lh = new Uint8Array(30 + nb.length + extra),
        lv = new DataView(lh.buffer);
      lv.setUint32(0, 0x04034b50, true);
      lv.setUint16(4, 20, true);
      lv.setUint16(6, 0x0800, true);
      lv.setUint16(8, method, true);
      lv.setUint16(10, 0, true);
      lv.setUint16(12, 0x21, true);
      lv.setUint32(14, crc, true);
      lv.setUint32(18, comp.length, true);
      lv.setUint32(22, raw.length, true);
      lv.setUint16(26, nb.length, true);
      lv.setUint16(28, extra, true);
      lh.set(nb, 30);
      parts.push(lh, comp);
      const ch = new Uint8Array(46 + nb.length),
        cv = new DataView(ch.buffer);
      cv.setUint32(0, 0x02014b50, true);
      cv.setUint16(4, 20, true);
      cv.setUint16(6, 20, true);
      cv.setUint16(8, 0x0800, true);
      cv.setUint16(10, method, true);
      cv.setUint16(12, 0, true);
      cv.setUint16(14, 0x21, true);
      cv.setUint32(16, crc, true);
      cv.setUint32(20, comp.length, true);
      cv.setUint32(24, raw.length, true);
      cv.setUint16(28, nb.length, true);
      cv.setUint32(42, off, true);
      ch.set(nb, 46);
      central.push(ch);
      off += lh.length + comp.length;
    }
    const body = JBX.cat(parts),
      cd = JBX.cat(central);
    const eo = new Uint8Array(22),
      ev = new DataView(eo.buffer);
    ev.setUint32(0, 0x06054b50, true);
    ev.setUint16(8, entries.length, true);
    ev.setUint16(10, entries.length, true);
    ev.setUint32(12, cd.length, true);
    ev.setUint32(16, body.length, true);
    return { body, cd, eocd: eo };
  },

  /* ---------- DER (인증서) ---------- */
  der(tag, content) {
    const n = content.length;
    let len;
    if (n < 128) len = [n];
    else {
      const b = [];
      for (let x = n; x > 0; x = Math.floor(x / 256)) b.unshift(x & 255);
      len = [0x80 | b.length, ...b];
    }
    return JBX.cat([new Uint8Array([tag, ...len]), content]);
  },
  seq(...x) {
    return JBX.der(0x30, JBX.cat(x));
  },
  oid(s) {
    const p = s.split('.').map(Number),
      o = [40 * p[0] + p[1]];
    for (const v of p.slice(2)) {
      const b = [v & 127];
      for (let x = Math.floor(v / 128); x > 0; x = Math.floor(x / 128)) b.unshift((x & 127) | 128);
      o.push(...b);
    }
    return JBX.der(0x06, new Uint8Array(o));
  },
  async cert(keys, cn) {
    const spki = new Uint8Array(await crypto.subtle.exportKey('spki', keys.publicKey));
    const alg = JBX.seq(JBX.oid('1.2.840.113549.1.1.11'), new Uint8Array([5, 0]));
    const name = JBX.seq(JBX.der(0x31, JBX.seq(JBX.oid('2.5.4.3'), JBX.der(0x0c, JBX.utf8(cn)))));
    const gt = d => JBX.der(0x18, JBX.utf8(d.toISOString().replace(/[-:T]/g, '').slice(0, 14) + 'Z'));
    const now = new Date(),
      end = new Date(now.getTime());
    end.setUTCFullYear(now.getUTCFullYear() + 50);
    const serial = crypto.getRandomValues(new Uint8Array(8));
    serial[0] &= 0x7f;
    serial[0] |= 1;
    const tbs = JBX.seq(
      JBX.der(0xa0, JBX.der(0x02, new Uint8Array([2]))),
      JBX.der(0x02, serial),
      alg,
      name,
      JBX.seq(gt(now), gt(end)),
      name,
      spki,
    );
    const sig = new Uint8Array(await crypto.subtle.sign('RSASSA-PKCS1-v1_5', keys.privateKey, tbs));
    return JBX.seq(tbs, alg, JBX.der(0x03, JBX.cat([new Uint8Array([0]), sig])));
  },
  // 서명 키: {pkcs8 (base64), cert (base64)} — 없으면 새로 만듦
  async keyNew(cn) {
    const keys = await crypto.subtle.generateKey(
      { name: 'RSASSA-PKCS1-v1_5', modulusLength: 2048, publicExponent: new Uint8Array([1, 0, 1]), hash: 'SHA-256' },
      true,
      ['sign', 'verify'],
    );
    const cert = await JBX.cert(keys, cn);
    const pkcs8 = new Uint8Array(await crypto.subtle.exportKey('pkcs8', keys.privateKey));
    return { pkcs8: JBX.tob64(pkcs8), cert: JBX.tob64(cert) };
  },

  /* ---------- APK 서명 v2 ---------- */
  async v2digest(sections) {
    const chunks = [];
    for (const s of sections)
      for (let i = 0; i < s.length; i += 1048576) {
        const c = s.subarray(i, Math.min(s.length, i + 1048576));
        chunks.push(await JBX.sha256(JBX.cat([new Uint8Array([0xa5]), JBX.le32(c.length), c])));
      }
    return JBX.sha256(JBX.cat([new Uint8Array([0x5a]), JBX.le32(chunks.length), ...chunks]));
  },
  lp(...x) {
    const b = JBX.cat(x);
    return JBX.cat([JBX.le32(b.length), b]);
  },
  async signV2(z, key) {
    const priv = await crypto.subtle.importKey(
      'pkcs8',
      JBX.b64(key.pkcs8),
      { name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-256' },
      false,
      ['sign'],
    );
    const cert = JBX.b64(key.cert);
    const spki = JBX.spkiOf(cert);
    const digest = await JBX.v2digest([z.body, z.cd, z.eocd]); // eocd 의 중앙 디렉토리 위치 = 서명 블록 자리 (아직 블록이 없으니 그대로)
    const ALG = 0x0103;
    const digests = JBX.lp(JBX.lp(JBX.le32(ALG), JBX.lp(digest)));
    const signedData = JBX.cat([digests, JBX.lp(JBX.lp(cert)), JBX.lp()]);
    const sig = new Uint8Array(await crypto.subtle.sign('RSASSA-PKCS1-v1_5', priv, signedData));
    const signer = JBX.lp(JBX.lp(signedData), JBX.lp(JBX.lp(JBX.le32(ALG), JBX.lp(sig))), JBX.lp(spki));
    const value = JBX.lp(signer);
    const pair = JBX.cat([JBX.le64(4 + value.length), JBX.le32(0x7109871a), value]);
    const size = pair.length + 8 + 16;
    const block = JBX.cat([JBX.le64(size), pair, JBX.le64(size), JBX.utf8('APK Sig Block 42')]);
    const eocd = z.eocd.slice();
    new DataView(eocd.buffer).setUint32(16, z.body.length + block.length, true);
    return JBX.cat([z.body, block, z.cd, eocd]);
  },
  // 인증서 DER 에서 SubjectPublicKeyInfo 를 꺼냄 (tbs 의 7 번째 원소)
  spkiOf(cert) {
    const rd = (u, p) => {
      let len = u[p + 1],
        h = 2;
      if (len & 0x80) {
        const n = len & 0x7f;
        len = 0;
        for (let i = 0; i < n; i++) len = len * 256 + u[p + 2 + i];
        h = 2 + n;
      }
      return { h, len, end: p + h + len };
    };
    const c = rd(cert, 0),
      t = rd(cert, c.h);
    let p = c.h + t.h;
    for (let i = 0; i < 6; i++) p = rd(cert, p).end;
    return cert.subarray(p, rd(cert, p).end);
  },
  async apk(o) {
    // o: {tpl:{arsc, dex, icon} (base64), html (문자열), icon (Uint8Array png · 없으면 기본), label, pkg, versionCode, versionName, orientation, key}
    const entries = [
      { name: 'AndroidManifest.xml', data: JBX.manifest(o) },
      { name: 'classes.dex', data: JBX.b64(o.tpl.dex) },
      { name: 'resources.arsc', data: JBX.b64(o.tpl.arsc), store: true, align: 4 },
      { name: 'res/drawable/icon.png', data: o.icon || JBX.b64(o.tpl.icon), store: true, align: 4 },
      { name: 'assets/index.html', data: JBX.utf8(o.html) },
    ];
    const z = await JBX.zip(entries);
    return JBX.signV2(z, o.key);
  },
};
