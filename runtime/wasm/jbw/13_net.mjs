// ---------- 네트워크 (wasm_net.c 의 jbwn) — net.c 와 같은 뜻 · 브라우저 WebSocket · fetch ----------
function makeNet(memOf, cstr, now) {
  const u8 = () => new Uint8Array(memOf().buffer),
    td = new TextDecoder(),
    te = new TextEncoder();
  const ws = new Map(),
    http = new Map();
  let nid = 1;
  const pongAt = s => {
    if (s.length < 14 || s.length > 120) return -1;
    const m = /"t"\s*:\s*"pong"/.test(s) && /"v"\s*:\s*(-?\d+)/.exec(s);
    return m ? +m[1] : -1;
  };
  const imports = {
    ws_open(up) {
      return imports.ws_open2(up, 0);
    },
    ws_open2(up, pp) {
      // pp = 하위 프로토콜 (Locmitt 의 MQTT 중계 = "mqtt") · 0 = 없음
      const W = globalThis.WebSocket;
      if (!W) return 0;
      const id = nid++,
        c = { q: [], st: 0, rtt: -1, s: null };
      try {
        c.s = pp ? new W(cstr(up), cstr(pp)) : new W(cstr(up));
      } catch (e) {
        return 0;
      }
      c.s.binaryType = 'arraybuffer';
      c.s.onopen = () => {
        c.st = 1;
      };
      c.s.onclose = () => {
        c.st = 2;
      };
      c.s.onerror = () => {
        c.st = 2;
      };
      c.s.onmessage = e => {
        let b;
        if (typeof e.data === 'string') {
          const ts = pongAt(e.data);
          if (ts >= 0) {
            const d = Math.round(now() - ts);
            if (d >= 0 && d < 600000) c.rtt = d;
            return;
          }
          b = te.encode(e.data);
        } else b = new Uint8Array(e.data);
        let tot = 0;
        for (const x of c.q) tot += x.length;
        if (tot + b.length > 16 * 1024 * 1024) return; // 쌓인 메시지 16MB 까지 (net.c 와 같음)
        c.q.push(b);
      };
      ws.set(id, c);
      return id;
    },
    ws_state(id) {
      const c = ws.get(id);
      return c ? c.st : 2;
    },
    ws_send(id, p, n, text) {
      const c = ws.get(id);
      if (!c || c.st !== 1) return 0;
      const b = u8().slice(p, p + n);
      try {
        c.s.send(text ? td.decode(b) : b);
        return 1;
      } catch (e) {
        return 0;
      }
    },
    ws_peek(id) {
      const c = ws.get(id);
      return c && c.q.length ? c.q[0].length : -1;
    },
    ws_recv(id, p, n) {
      const c = ws.get(id);
      if (!c || !c.q.length) return -1;
      const b = c.q.shift(),
        k = Math.min(n, b.length);
      u8().set(b.subarray(0, k), p);
      return k;
    },
    ws_close(id) {
      const c = ws.get(id);
      if (!c) return;
      try {
        c.s.close();
      } catch (e) {}
      ws.delete(id);
    },
    ws_rtt(id) {
      const c = ws.get(id);
      return c ? c.rtt : -1;
    },
    http_request(mp, up, hp, bp, n) {
      const id = nid++,
        r = {
          st: -1,
          body: new Uint8Array(0),
          ctl: typeof AbortController !== 'undefined' ? new AbortController() : null,
        };
      const headers = {};
      if (hp)
        for (const ln of cstr(hp).split(/\r?\n/)) {
          const i = ln.indexOf(':');
          if (i > 0) headers[ln.slice(0, i).trim()] = ln.slice(i + 1).trim();
        }
      const method = cstr(mp),
        opt = { method, headers, signal: r.ctl?.signal };
      if (bp && n > 0 && method !== 'GET' && method !== 'HEAD') opt.body = u8().slice(bp, bp + n);
      http.set(id, r);
      fetch(cstr(up), opt)
        .then(async res => {
          r.body = new Uint8Array(await res.arrayBuffer());
          r.st = res.status;
        })
        .catch(() => {
          r.st = 0;
        });
      return id;
    },
    http_status(id) {
      const r = http.get(id);
      return r ? r.st : 0;
    },
    http_size(id) {
      const r = http.get(id);
      return r ? r.body.length : 0;
    },
    http_read(id, off, p, n) {
      const r = http.get(id);
      if (!r) return -1;
      const k = Math.max(0, Math.min(n, r.body.length - off));
      u8().set(r.body.subarray(off, off + k), p);
      return k;
    },
    http_close(id) {
      const r = http.get(id);
      if (r) {
        try {
          r.ctl?.abort();
        } catch (e) {}
        http.delete(id);
      }
    },
  };
  // Locmitt 방장 (locmitt.c 의 jbwl) — APK 실행기 (Java) 가 여는 방 · 받은 연결은 위의 ws 와 같은 번호로 (jdh_ws_* 그대로)
  //   다리: globalThis.JBLocmitt = { listen(port) → 번호 (0 = 실패) · poll() → JSON [{e:"open",s,c,a} · {e:"msg",c,d} · {e:"close",c}] · send(c, 글자) · close(c) · unlisten(s) · lan() → "192.168.…" }
  //   HTML (브라우저) 에는 다리가 없음 → listen 0 (locmitt.c 가 「HTML 은 일련번호 방장이 될 수 없음」)
  const lsrv = new Map(),
    lconn = new Map();
  let ltimer = null;
  const lpoll = () => {
    const B = globalThis.JBLocmitt;
    if (!B) return;
    let evs;
    try {
      evs = JSON.parse(B.poll() || '[]');
    } catch (e) {
      return;
    }
    for (const v of evs) {
      if (v.e === 'open') {
        const id = nid++,
          c = {
            q: [],
            st: 1,
            rtt: -1,
            addr: v.a || '',
            s: {
              send(t) {
                B.send(v.c, typeof t === 'string' ? t : td.decode(t));
              },
              close() {
                B.close(v.c);
              },
            },
          };
        ws.set(id, c);
        lconn.set(v.c, id);
        lsrv.get(v.s)?.push(id);
      } else if (v.e === 'msg') {
        const c = ws.get(lconn.get(v.c));
        if (c) c.q.push(te.encode(v.d));
      } else if (v.e === 'close') {
        const c = ws.get(lconn.get(v.c));
        if (c) c.st = 2;
        lconn.delete(v.c);
      }
    }
  };
  const lm = {
    listen(port) {
      const B = globalThis.JBLocmitt;
      if (!B) return 0;
      let s = 0;
      try {
        s = B.listen(port) | 0;
      } catch (e) {
        return 0;
      }
      if (s > 0) {
        lsrv.set(s, []);
        if (!ltimer) ltimer = setInterval(lpoll, 10);
      }
      return s;
    },
    accept(s) {
      lpoll();
      const q = lsrv.get(s);
      return q && q.length ? q.shift() : 0;
    },
    close(s) {
      const B = globalThis.JBLocmitt;
      try {
        B?.unlisten(s);
      } catch (e) {}
      lsrv.delete(s);
      if (!lsrv.size && ltimer) {
        clearInterval(ltimer);
        ltimer = null;
      }
    },
    lan(p, n) {
      const B = globalThis.JBLocmitt;
      if (!B) return 0;
      let a = '';
      try {
        a = String(B.lan() || '');
      } catch (e) {}
      const b = te.encode(a);
      if (!b.length || b.length >= n) return 0;
      u8().set(b, p);
      u8()[p + b.length] = 0;
      return b.length;
    },
  };
  // WebRTC DataChannel (locmitt.c 의 jbwr · Locmitt 코드 교환) — 후보를 다 모은 SDP 를 한 번에 (코드 하나로 주고받음)
  const rtcs = new Map();
  const rtc = {
    new(offerer, stunp) {
      const PC = globalThis.RTCPeerConnection;
      if (!PC) return 0;
      const id = nid++,
        r = { pc: null, dc: null, q: [], st: 0, local: null, failed: false };
      try {
        r.pc = new PC({ iceServers: [{ urls: cstr(stunp).split(',').filter(Boolean) }] });
      } catch (e) {
        return 0;
      } // STUN 여러 곳 (쉼표)
      const hook = dc => {
        r.dc = dc;
        dc.binaryType = 'arraybuffer';
        dc.onopen = () => {
          r.st = 1;
        };
        dc.onclose = () => {
          r.st = 2;
        };
        dc.onerror = () => {
          r.st = 2;
        };
        dc.onmessage = e => {
          const b = typeof e.data === 'string' ? te.encode(e.data) : new Uint8Array(e.data);
          let tot = 0;
          for (const x of r.q) tot += x.length;
          if (tot + b.length <= 16 * 1024 * 1024) r.q.push(b);
        };
      };
      r.pc.onconnectionstatechange = () => {
        const s = r.pc.connectionState;
        if (s === 'failed' || s === 'closed') r.st = 2;
      };
      const done = () => {
        if (r.local == null && r.pc.localDescription) r.local = r.pc.localDescription.sdp;
      };
      r.pc.onicegatheringstatechange = () => {
        if (r.pc.iceGatheringState === 'complete') done();
      };
      r.pc.onicecandidate = e => {
        if (!e.candidate) done();
      };
      r.gather = () => setTimeout(done, 3000); // 3초 넘게 걸리면 모인 만큼
      if (offerer) {
        hook(r.pc.createDataChannel('lm', { ordered: true }));
        r.pc
          .createOffer()
          .then(o => r.pc.setLocalDescription(o))
          .then(r.gather)
          .catch(() => {
            r.failed = true;
          });
      } else r.pc.ondatachannel = e => hook(e.channel);
      rtcs.set(id, r);
      return id;
    },
    remote(id, sp) {
      const r = rtcs.get(id);
      if (!r) return 0;
      const sdp = cstr(sp);
      if (r.pc.signalingState === 'have-local-offer')
        r.pc.setRemoteDescription({ type: 'answer', sdp }).catch(() => {
          r.st = 2;
        });
      else
        r.pc
          .setRemoteDescription({ type: 'offer', sdp })
          .then(() => r.pc.createAnswer())
          .then(a => r.pc.setLocalDescription(a))
          .then(r.gather)
          .catch(() => {
            r.failed = true;
          });
      return 1;
    },
    local(id, p, n) {
      const r = rtcs.get(id);
      if (!r) return -2;
      if (r.failed) return -2;
      if (r.local == null) return -1;
      const b = te.encode(r.local);
      if (b.length >= n) return -2;
      u8().set(b, p);
      u8()[p + b.length] = 0;
      return b.length;
    },
    state(id) {
      const r = rtcs.get(id);
      return r ? r.st : 2;
    },
    send(id, p, n) {
      const r = rtcs.get(id);
      if (!r || r.st !== 1 || !r.dc) return 0;
      try {
        r.dc.send(td.decode(u8().slice(p, p + n)));
        return 1;
      } catch (e) {
        return 0;
      }
    },
    peek(id) {
      const r = rtcs.get(id);
      return r && r.q.length ? r.q[0].length : -1;
    },
    recv(id, p, n) {
      const r = rtcs.get(id);
      if (!r || !r.q.length) return -1;
      const b = r.q.shift(),
        k = Math.min(n, b.length);
      u8().set(b.subarray(0, k), p);
      return k;
    },
    close(id) {
      const r = rtcs.get(id);
      if (!r) return;
      try {
        r.dc?.close();
        r.pc.close();
      } catch (e) {}
      rtcs.delete(id);
    },
  };
  return {
    imports,
    lm,
    rtc,
    closeAll() {
      for (const k of [...rtcs.keys()]) rtc.close(k);
      for (const k of [...lsrv.keys()]) lm.close(k);
      for (const c of ws.values())
        try {
          c.s.close();
        } catch (e) {}
      ws.clear();
      for (const r of http.values())
        try {
          r.ctl?.abort();
        } catch (e) {}
      http.clear();
    },
  };
}
export class JbwThrow extends Error {
  constructor(kind) {
    super('jbw throw ' + kind);
    this.kind = kind;
  }
}
export class JbwExit extends Error {
  constructor(code) {
    super('exit ' + code);
    this.code = code;
  }
}
