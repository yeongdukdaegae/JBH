  const imports = {
    open(title) {
      opened = true;
      if (doc) doc.title = cstr(title);
      if (cv) {
        cv.hidden = false;
        io.onOpen?.();
        measure();
        if (!gl) glInit();
        attach();
      }
    },
    size(p) {
      if (cv && !opened) {
        const h = cv.hidden;
        cv.hidden = false;
        measure();
        cv.hidden = h;
      } // 창을 열기 전에도 실제 크기 (dis.setDisplay 바로 뒤의 displayX)
      const a = i32(),
        k = p >> 2;
      a[k] = W;
      a[k + 1] = H;
      a[k + 2] = cv ? CW : W;
      a[k + 3] = cv ? CH : H;
    },
    tex_new(w, h) {
      if (!gl) return 0;
      const t = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, t);
      for (const [k, v] of [
        [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE],
        [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE],
        [gl.TEXTURE_MIN_FILTER, gl.NEAREST],
        [gl.TEXTURE_MAG_FILTER, gl.NEAREST],
      ])
        gl.texParameteri(gl.TEXTURE_2D, k, v);
      let id = texs.indexOf(null, 1);
      if (id < 0) id = texs.length;
      texs[id] = t;
      g3.ti[id] = { w, h, mip: false, lin: false };
      return id;
    },
    tex_up(id, p, w, h) {
      if (!gl || !texs[id]) return;
      flush();
      gl.bindTexture(gl.TEXTURE_2D, texs[id]);
      const ti = g3.ti[id] || (g3.ti[id] = { w, h, mip: false, lin: false });
      ti.w = w;
      ti.h = h;
      ti.al = true;
      if (ti.mip) {
        ti.mip = false;
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, ti.lin ? gl.LINEAR : gl.NEAREST);
      }
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, u8().subarray(p, p + w * h * 4));
    },
    // 그림의 한 부분 (x, y, w, h) 만 바꿈 · tw × th = 텍스처 전체 크기 (아직 올린 적이 없으면 자리부터 만듦)
    tex_sub(id, p, x, y, w, h, tw, th) {
      if (!gl || !texs[id]) return;
      flush();
      gl.bindTexture(gl.TEXTURE_2D, texs[id]);
      let ti = g3.ti[id];
      if (!ti || !ti.al) {
        ti = g3.ti[id] = { ...(ti || { mip: false, lin: false }), w: tw, h: th, al: true };
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, tw, th, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      }
      if (ti.mip) {
        ti.mip = false;
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, ti.lin ? gl.LINEAR : gl.NEAREST);
      }
      gl.texSubImage2D(gl.TEXTURE_2D, 0, x, y, w, h, gl.RGBA, gl.UNSIGNED_BYTE, u8().subarray(p, p + w * h * 4));
    },
    tex_scale(id, lin) {
      if (!gl || !texs[id]) return;
      flush();
      gl.bindTexture(gl.TEXTURE_2D, texs[id]);
      const f = lin ? gl.LINEAR : gl.NEAREST;
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, f);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, f);
      const ti = g3.ti[id];
      if (ti) {
        ti.lin = !!lin;
        if (ti.mip) gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
      }
    },
    // tra.setPoliageMipmap — 밉맵 단계 L 이하를 사용자 그림으로 (C 에서 줄여 보냄 · generateMipmap 뒤마다 다시 씀)
    umip(id, L, p, w, h) {
      if (!gl || !texs[id]) return;
      const ti = g3.ti[id] || (g3.ti[id] = { w: 1, h: 1, mip: false, lin: false });
      (ti.um || (ti.um = []))[L] = { w, h, d: u8().slice(p, p + w * h * 4) };
      if (ti.mip) {
        flush();
        gl.bindTexture(gl.TEXTURE_2D, texs[id]);
        umipPut(ti);
      }
    },
    tdl(id, k, lv, nlv, p, w, h) {
      if (!gl || !g3.v2) return;
      flush();
      const T = tdGet(id);
      gl.activeTexture(gl.TEXTURE1);
      if (lv === 0) {
        if (T.L[k]) gl.deleteTexture(T.L[k]);
        T.L[k] = gl.createTexture();
      }
      gl.bindTexture(gl.TEXTURE_2D, T.L[k]);
      gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0);
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
      gl.texImage2D(gl.TEXTURE_2D, lv, gl.RGBA, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, u8().subarray(p, p + w * h * 4));
      if (lv === nlv - 1) {
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAX_LEVEL, nlv - 1);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.REPEAT);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        if (g3.an > 0) gl.texParameterf(gl.TEXTURE_2D, 0x84fe, g3.an);
      }
      gl.bindTexture(gl.TEXTURE_2D, null);
      gl.activeTexture(gl.TEXTURE0);
    },
    tdw(id, x, y, w, h, p0, p1, nx, nz) {
      if (!gl || !g3.v2) return;
      flush();
      const T = tdGet(id);
      gl.activeTexture(gl.TEXTURE1);
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
      for (let q = 0; q < 2; q++) {
        if (!T.W[q] || T.nx !== nx || T.nz !== nz) {
          if (T.W[q]) gl.deleteTexture(T.W[q]);
          T.W[q] = gl.createTexture();
          gl.bindTexture(gl.TEXTURE_2D, T.W[q]);
          gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0);
          gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, nx, nz, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
          for (const [k, v] of [
            [gl.TEXTURE_MIN_FILTER, gl.LINEAR],
            [gl.TEXTURE_MAG_FILTER, gl.LINEAR],
            [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE],
            [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE],
          ])
            gl.texParameteri(gl.TEXTURE_2D, k, v);
        } else gl.bindTexture(gl.TEXTURE_2D, T.W[q]);
        const p = q ? p1 : p0;
        gl.pixelStorei(gl.UNPACK_ROW_LENGTH, nx);
        gl.texSubImage2D(
          gl.TEXTURE_2D,
          0,
          x,
          y,
          w,
          h,
          gl.RGBA,
          gl.UNSIGNED_BYTE,
          u8().subarray(p, p + ((h - 1) * nx + w) * 4),
        );
        gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0);
      }
      T.nx = nx;
      T.nz = nz;
      gl.bindTexture(gl.TEXTURE_2D, null);
      gl.activeTexture(gl.TEXTURE0);
    },
    tdp(id, P) {
      tdGet(id).P.set(new Float32Array(memOf().buffer, P, 40));
    },
    tdd(id) {
      const T = g3.td[id];
      if (!T || !gl) return;
      flush();
      for (const t of T.L.concat(T.W)) if (t) gl.deleteTexture(t);
      delete g3.td[id];
    },
    tex_del(id) {
      if (!gl || !texs[id]) return;
      flush();
      gl.deleteTexture(texs[id]);
      texs[id] = null;
      g3.ti[id] = null;
    },
    gis(a, b) {
      // 간접광 셰이더 글 (render/r03h_gi.c) → GLSL 300 es
      const f = p => cstr(p).replace(/texture2D/g, 'texture').replace('uniform sampler2D', 'uniform highp sampler2D');
      g3.gg = [f(a), f(b)];
    },
    giu(p, w, h, y, n) {
      if (gl && g3.v2) giUp(p, w, h, y, n);
    },
    giv(u, ss) {
      g3.gi = u ? { u: new Float32Array(memOf().buffer.slice(u, u + 176)), ss } : null;
    },
    gl3ok() {
      return g3Init() ? 1 : 0;
    },
    cg(p) {
      return cgPass(p);
    },
    fx(id, src, n, t, er, cap) {
      return fxPass(id, src, n, t, er, cap);
    },
    gl3(vbp, nvx, bp, nb, up) {
      if (gl) g3Draw(vbp, nvx, bp, nb, up);
    },
    rbuf(old, p, n) {
      return gl ? g3Buf(old, p, n) : 0;
    },
    rdel(id) {
      if (gl && g3.rb[id]) {
        gl.deleteBuffer(g3.rb[id]);
        g3.rb[id] = null;
      }
    },
    envt(i, A, w, h, B) {
      if (gl && g3Init()) g3Envt(i, A, w, h, B);
    },
    envz(i, p) {
      (g3.env[i] || (g3.env[i] = {})).z = new Float32Array(memOf().buffer.slice(p, p + 36));
    },
    readpx(x, y, w, h, p) {
      if (!gl) return 0;
      flush();
      const b = new Uint8Array(w * h * 4);
      gl.readPixels(x, H - y - h, w, h, gl.RGBA, gl.UNSIGNED_BYTE, b);
      const m = u8();
      for (let j = 0; j < h; j++) m.set(b.subarray((h - 1 - j) * w * 4, (h - j) * w * 4), p + j * w * 4);
      return 1;
    },
    pxp(k, c, f) {
      return gl ? pxProg(k, cstr(c), cstr(f)) : 0;
    },
    pxb(w, h, d) {
      return gl ? pxBegin(w, h, d) : 0;
    },
    pxt(i, w, h, f) {
      return pxTex(i, w, h, f);
    },
    pxc(i, w, h) {
      pxCopy(i, w, h);
    },
    pxd(k, a, b, c, d, w, h, m, V, O, n) {
      pxDraw(k, a, b, c, d, w, h, m, V, O, n);
    },
    pxe() {
      pxEnd();
    },
    pxu(i, w, h, v) {
      if (gl) pxUp(i, w, h, v);
    },
    pxr(x, y, w, h) {
      if (gl) pxRect(x, y, w, h);
    },
    pxbl(w, h) {
      if (!gl) return;
      flush();
      const d2 = w < 0;
      if (d2) {
        if (!g3.v2) return;
        w = -w;
      }
      bloomGL(w, h, d2 ? 0.5 : 1);
      gl.bindVertexArray(null);
      gl.bindBuffer(gl.ARRAY_BUFFER, vb);
      gl.useProgram(prog);
      gl.viewport(0, 0, W, H);
    }, // 후처리 뒤의 블룸
    hdr(on, tone, expo) {
      return gl && g3.v2 ? hdPass(on, tone, expo) : 0;
    },
    gl3s(u, v, nv, idx, ni, all) {
      if (gl) g3ShIn(u, v, nv, idx, ni, all);
    },
    mts() {
      return gl ? gl.getParameter(gl.MAX_TEXTURE_SIZE) : 4096;
    }, // 그림자 계획 · 텍스쳐 최대 크기
    gl3r(ip, n, up) {
      if (gl) g3Ret(ip, n, up);
    },
    gl3t(vp, nf, nb, up) {
      return gl ? g3RtFront(vp, nf, nb, up) : 0;
    },
    gl3t2(vp, nf, nb, nm) {
      if (gl) g3RtFar(vp, nf, nb, nm);
    },
    mir(on, r, g, b) {
      return gl && g3.v2 ? g3Mir(on, r, g, b) : 0;
    },
    gl3p(ip, n) {
      // 뼈 팔레트 (칸 = float 4 개 · 너비 1024)
      if (!gl) return;
      const H = Math.ceil(n / 1024);
      if (!g3.pal) {
        g3.pal = gl.createTexture();
      }
      gl.activeTexture(gl.TEXTURE0 + 20);
      gl.bindTexture(gl.TEXTURE_2D, g3.pal);
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
      gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
      gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
      gl.texImage2D(
        gl.TEXTURE_2D,
        0,
        gl.RGBA32F,
        1024,
        H,
        0,
        gl.RGBA,
        gl.FLOAT,
        new Float32Array(memOf().buffer, ip, H * 4096),
      );
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      g3.palH = H;
      gl.activeTexture(gl.TEXTURE0);
    },
    gl3i(ip, n) {
      if (gl && g3Init() && g3.p2) {
        if (!g3.impb) g3.impb = gl.createBuffer();
        gl.bindBuffer(gl.ARRAY_BUFFER, g3.impb);
        gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(memOf().buffer, ip, n * 6), gl.STREAM_DRAW);
        gl.bindBuffer(gl.ARRAY_BUFFER, vb);
      }
    }, // (0.10.1) 먼 나무 인스턴스 (6 float)
    clear(r, g, b, a) {
      if (!gl) return;
      nv = ni = 0;
      gl.viewport(0, 0, W, H);
      gl.clearColor(r / 255, g / 255, b / 255, a / 255);
      gl.clear(gl.COLOR_BUFFER_BIT);
    },
    geom(tex, vp, n, ip, k, mr, mg, mb, ma) {
      if (!gl) return;
      const mod = mr + ',' + mg + ',' + mb + ',' + ma;
      if (n > 65535 || k > BI.length) {
        // 한 번에 너무 많으면 (3D 의 큰 묶음 · 꼭짓점 65536 개 넘음) 삼각형마다 꼭짓점을 펼쳐 나눠 그림 — 예전에는 "offset is out of bounds"
        const m = u8(),
          ia = i32(),
          b = ip >> 2;
        for (let i = 0; i + 2 < k; i += 3) {
          if (tex !== bTex || mod !== bMod || nv + 3 > 65535 || ni + 3 > BI.length) {
            flush();
            bTex = tex;
            bMod = mod;
          }
          for (let q = 0; q < 3; q++) {
            const s = vp + ia[b + i + q] * 20;
            BV.set(m.subarray(s, s + 20), (nv + q) * 20);
            BI[ni + q] = nv + q;
          }
          nv += 3;
          ni += 3;
        }
        return;
      }
      if (tex !== bTex || mod !== bMod || nv + n > 65535 || ni + k > BI.length) {
        flush();
        bTex = tex;
        bMod = mod;
      }
      BV.set(u8().subarray(vp, vp + n * 20), nv * 20);
      const ia = i32(),
        b = ip >> 2;
      for (let i = 0; i < k; i++) BI[ni + i] = nv + ia[b + i];
      nv += n;
      ni += k;
    },
    present() {
      flush();
    },
    bm(m) {
      if (gl && m !== bBm) {
        flush();
        bBm = m;
      }
    },
    msg(t, m) {
      const text = cstr(m);
      if (io.onMessage) io.onMessage(cstr(t), text);
      else if (typeof alert !== 'undefined') alert(text);
    },
    full(on) {
      try {
        if (!doc) return;
        if (on) {
          const el = cv || doc.documentElement;
          if (!doc.fullscreenElement && el.requestFullscreen) el.requestFullscreen().catch(() => {});
        } else if (doc.fullscreenElement && doc.exitFullscreen) doc.exitFullscreen().catch(() => {});
      } catch (e) {}
    }, // (0.10.1) dis.setFullscreen
    url(u) {
      const s = cstr(u);
      if (io.onUrl) io.onUrl(s);
      else if (typeof window !== 'undefined')
        try {
          window.open(s, '_blank', 'noopener');
        } catch (e) {}
    },
    now() {
      return typeof performance !== 'undefined' ? performance.now() : Date.now();
    },
    // 소리: C 의 섞기 (audio.c 의 mix) 를 WebAudio 가 1024 프레임마다 부름 · 브라우저는 사용자가 누르기 전에는 소리를 막으므로 첫 입력에 resume
    au_open(rate) {
      const AC =
        typeof AudioContext !== 'undefined'
          ? AudioContext
          : typeof webkitAudioContext !== 'undefined'
            ? webkitAudioContext
            : null;
      if (!AC) return 1; // node 등: 소리 없이 (장치가 있는 것처럼)
      try {
        au.ctx = new AC({ sampleRate: rate });
      } catch (e) {
        try {
          au.ctx = new AC();
        } catch (e2) {
          return 0;
        }
      }
      au.node = au.ctx.createScriptProcessor(1024, 0, 2);
      au.node.onaudioprocess = ev => {
        const n = ev.outputBuffer.length,
          L = ev.outputBuffer.getChannelData(0),
          R = ev.outputBuffer.getChannelData(1);
        if (!ex || au.paused) {
          L.fill(0);
          R.fill(0);
          return;
        }
        if (!au.buf || au.n < n) {
          au.buf = alloc(n * 8);
          au.n = n;
        }
        ex.jbw_au_mix(au.buf, n);
        const f = new Float32Array(memOf().buffer, au.buf, n * 2);
        for (let i = 0; i < n; i++) {
          L[i] = f[i * 2];
          R[i] = f[i * 2 + 1];
        }
      };
      au.node.connect(au.ctx.destination);
      const wake = () => {
        if (au.ctx && au.ctx.state === 'suspended') au.ctx.resume();
      };
      if (doc)
        for (const t of ['keydown', 'mousedown', 'touchstart', 'pointerdown']) on(doc.defaultView, t, wake, true);
      return 1;
    },
    au_pause(p) {
      au.paused = !!p;
    },
    // 동영상 (video.c): <video> 를 화면 밖에 두고 장면을 텍스쳐로 · 소리와 함께 자동 재생이 막히면 소리 없이 틀다가 첫 누름에 소리를 켬
    pad_poll(p) {
      // 게임패드 (pad.c): 패드마다 8칸 = 연결 · 버튼 비트 · LX LY RX RY (아래 = +) · LT RT
      let L = null;
      try {
        L = navigator.getGamepads && navigator.getGamepads();
      } catch {}
      if (!L) return;
      const F = new Float32Array(memOf().buffer, p, 32);
      for (let i = 0; i < 4 && i < L.length; i++) {
        const g = L[i],
          o = i * 8;
        if (!g || g.connected === false) continue;
        let bits = 0;
        const val = k => {
          const b = g.buttons[k];
          return b ? (typeof b === 'object' ? Math.max(b.value || 0, b.pressed && !b.value ? 1 : 0) : +b) : 0;
        };
        for (let k = 0; k < 16; k++) if (k !== 6 && k !== 7 && val(k) > 0.5) bits |= 1 << k;
        F[o] = 1;
        F[o + 1] = bits;
        for (let k = 0; k < 4; k++) F[o + 2 + k] = Math.max(-1, Math.min(1, +g.axes[k] || 0));
        F[o + 6] = val(6);
        F[o + 7] = val(7);
      }
    },
    mouse_lock(on) {
      ml.want = !!on;
      if (!on) {
        if (mlOn()) doc.exitPointerLock?.();
      } else if (cv && typeof navigator !== 'undefined' && navigator.userActivation?.isActive) mlAsk();
    },
    mouse_locked() {
      return mlOn() ? 1 : 0;
    },
    pad_rumble(k, ms, p) {
      let g = null;
      try {
        g = (navigator.getGamepads() || [])[p];
      } catch {}
      if (!g) return;
      const a = g.vibrationActuator,
        h = g.hapticActuators && g.hapticActuators[0];
      try {
        const r =
          a && a.playEffect
            ? k > 0
              ? a.playEffect('dual-rumble', { startDelay: 0, duration: ms, strongMagnitude: k, weakMagnitude: k })
              : a.reset && a.reset()
            : h && h.pulse
              ? h.pulse(k, ms)
              : null;
        if (r && r.catch) r.catch(() => {});
      } catch {}
    },
    vid_new(p, n, nm) {
      if (!doc) return 0;
      const x = cstr(nm).split('.').pop().toLowerCase(),
        T = {
          mp4: 'video/mp4',
          m4v: 'video/mp4',
          mov: 'video/mp4',
          webm: 'video/webm',
          mkv: 'video/webm',
          ogv: 'video/ogg',
        };
      const e = doc.createElement('video'),
        v = {
          e,
          url: URL.createObjectURL(new Blob([u8().slice(p, p + n)], { type: T[x] || 'video/mp4' })),
          go: false,
          bad: false,
          mute: false,
          at: -1,
        };
      e.playsInline = true;
      e.preload = 'auto';
      e.onerror = () => {
        v.bad = true;
      };
      e.src = v.url;
      let id = vids.indexOf(null, 1);
      if (id < 0) id = vids.length;
      vids[id] = v;
      if (!vids.on) {
        vids.on = true;
        const wake = () => {
          for (const q of vids)
            if (q && q.mute) {
              q.mute = false;
              q.e.muted = false;
            }
        };
        for (const t of ['keydown', 'mousedown', 'touchend', 'pointerdown']) on(doc.defaultView, t, wake, true);
        on(doc, 'visibilitychange', () => {
          for (const q of vids)
            if (q && q.go) {
              if (doc.hidden) q.e.pause();
              else vidPlay(q);
            }
        });
      }
      return id;
    },
    vid_get(id, op) {
      const v = vids[id],
        e = v.e,
        f = new Float64Array(memOf().buffer, op, 6),
        ok = e.readyState >= 1 && e.videoWidth > 0 && isFinite(e.duration);
      f.set([
        v.bad || (e.readyState >= 1 && !e.videoWidth) ? -1 : ok ? 1 : 0,
        e.videoWidth,
        e.videoHeight,
        ok ? e.duration * 1000 : 0,
        e.currentTime * 1000,
        e.ended ? 1 : 0,
      ]);
    },
    vid_set(id, go, vol, seek) {
      const v = vids[id],
        e = v.e;
      if (e.volume !== vol) e.volume = vol;
      if (seek >= 0) {
        e.currentTime = seek / 1000;
        v.at = -1;
      }
      if (!!go !== v.go || (go && e.ended)) {
        v.go = !!go;
        if (go) vidPlay(v);
        else e.pause();
      }
    },
    vid_tex(id, vid) {
      const v = vids[vid],
        e = v?.e;
      if (!v || !gl || !texs[id]) return 0;
      if (e.readyState >= 2 && !e.seeking && e.currentTime !== v.at) {
        v.at = e.currentTime;
        flush();
        gl.bindTexture(gl.TEXTURE_2D, texs[id]);
        const ti = g3.ti[id];
        if (ti) {
          ti.w = e.videoWidth;
          ti.h = e.videoHeight;
          if (ti.mip) {
            ti.mip = false;
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, ti.lin ? gl.LINEAR : gl.NEAREST);
          }
        }
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, e);
        v.has = true;
      }
      return v.has ? 1 : 0;
    },
    vid_adj(dst, src, w, h, hue, sat, val, cam) {
      // render/r01c_coladj.c adjPx 와 같은 식
      if (!gl || !texs[dst] || !texs[src] || !gl.createVertexArray) return 0;
      let A = vids.adj;
      if (A === undefined) {
        A = vids.adj = null;
        const mk = (t, s) => {
            const x = gl.createShader(t);
            gl.shaderSource(x, s);
            gl.compileShader(x);
            return x;
          },
          p = gl.createProgram();
        gl.attachShader(
          p,
          mk(
            gl.VERTEX_SHADER,
            '#version 300 es\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }\n',
          ),
        );
        gl.attachShader(
          p,
          mk(
            gl.FRAGMENT_SHADER,
            '#version 300 es\nprecision highp float; uniform sampler2D uS; uniform vec3 uA; uniform ivec3 uM; out vec4 o;\n' +
              'void main() { vec4 t = texelFetch(uS, ivec2(gl_FragCoord.xy), 0); vec3 c = t.rgb; float mx = max(c.r, max(c.g, c.b)), mn = min(c.r, min(c.g, c.b)), D = mx - mn;\n' +
              '  if (D > 0.0 && (uM.x == 1 || uA.x != 0.0)) { float h = mx == c.r ? (c.g - c.b) / D : mx == c.g ? 2.0 + (c.b - c.r) / D : 4.0 + (c.r - c.g) / D; h = mod(uM.x == 1 ? uA.x / 60.0 : h + uA.x / 60.0, 6.0);\n' +
              '    c = mn + D * clamp(vec3(abs(h - 3.0) - 1.0, 2.0 - abs(h - 2.0), 2.0 - abs(h - 4.0)), 0.0, 1.0); }\n' +
              '  if (uM.y == 1) { if (D > 0.0) c = mx - (mx - c) * (uA.y * mx / D); } else if (uA.y != 1.0) { float L = dot(c, vec3(0.299, 0.587, 0.114)); c = clamp(L + (c - L) * uA.y, 0.0, 1.0); mx = max(c.r, max(c.g, c.b)); }\n' +
              '  if (uM.z == 1) c = mx > 0.0 ? c * (uA.z / mx) : vec3(uA.z); else c *= uA.z; o = vec4(clamp(c, 0.0, 1.0), t.a); }\n',
          ),
        );
        gl.linkProgram(p);
        if (gl.getProgramParameter(p, gl.LINK_STATUS))
          A = vids.adj = {
            p,
            fb: gl.createFramebuffer(),
            va: gl.createVertexArray(),
            S: gl.getUniformLocation(p, 'uS'),
            A: gl.getUniformLocation(p, 'uA'),
            M: gl.getUniformLocation(p, 'uM'),
          };
      }
      if (!A) return 0;
      flush();
      const q = k => gl.getParameter(k),
        ofb = q(gl.FRAMEBUFFER_BINDING),
        op = q(gl.CURRENT_PROGRAM),
        ova = q(gl.VERTEX_ARRAY_BINDING),
        ov = q(gl.VIEWPORT),
        oa = q(gl.ACTIVE_TEXTURE),
        en = [gl.BLEND, gl.DEPTH_TEST, gl.SCISSOR_TEST, gl.CULL_FACE].filter(k => gl.isEnabled(k)),
        cm = q(gl.COLOR_WRITEMASK);
      gl.activeTexture(gl.TEXTURE0);
      const ot = q(gl.TEXTURE_BINDING_2D),
        ti = g3.ti[dst];
      if (ti && !ti.full) {
        ti.full = true;
        gl.bindTexture(gl.TEXTURE_2D, texs[dst]);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      }
      en.forEach(k => gl.disable(k));
      gl.colorMask(true, true, true, true);
      gl.bindFramebuffer(gl.FRAMEBUFFER, A.fb);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, texs[dst], 0);
      gl.viewport(0, 0, w, h);
      gl.useProgram(A.p);
      gl.bindVertexArray(A.va);
      gl.bindTexture(gl.TEXTURE_2D, texs[src]);
      gl.uniform1i(A.S, 0);
      gl.uniform3f(A.A, hue, sat, val);
      gl.uniform3i(A.M, cam & 1, (cam >> 1) & 1, (cam >> 2) & 1);
      const ok = gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;
      if (ok) gl.drawArrays(gl.TRIANGLES, 0, 3);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, null, 0);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ofb);
      gl.useProgram(op);
      gl.bindVertexArray(ova);
      gl.viewport(...ov);
      gl.colorMask(...cm);
      en.forEach(k => gl.enable(k));
      if (ti?.mip) {
        ti.mip = false;
        gl.bindTexture(gl.TEXTURE_2D, texs[dst]);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
      }
      gl.bindTexture(gl.TEXTURE_2D, ot);
      gl.activeTexture(oa);
      return ok ? 1 : 0;
    },
    vid_del(id) {
      const v = vids[id];
      if (!v) return;
      vids[id] = null;
      v.go = v.mute = false;
      v.e.onerror = null;
      v.e.pause();
      v.e.removeAttribute('src');
      v.e.load();
      URL.revokeObjectURL(v.url);
    },
    glyph_m(cp, op) {
      // 1000px 에서: 앞으로 · 잉크 x0 y0 x1 y1 (위쪽 +) · 잉크 있음
      const f = f32(),
        k = op >> 2,
        c = glyphCtx(),
        ch = String.fromCodePoint(cp);
      if (!c) {
        f.set([600, 50, 0, 550, 700, cp > 32 ? 1 : 0], k);
        return;
      }
      c.font = FONT(1000);
      const m = c.measureText(ch);
      const x0 = -m.actualBoundingBoxLeft,
        x1 = m.actualBoundingBoxRight,
        y1 = m.actualBoundingBoxAscent,
        y0 = -m.actualBoundingBoxDescent;
      f.set([m.width, x0, y0, x1, y1, x1 > x0 && y1 > y0 && /\S/.test(ch) ? 1 : 0], k);
    },
    glyph(cp, px, fx, op) {
      // 그 크기 · 그 소수 자리에서 글자 하나의 알파 (위에서 아래) — w h xo yo
      const a = i32(),
        k = op >> 2,
        c = glyphCtx();
      a[k] = a[k + 1] = 0;
      if (!c || px <= 0) return 0;
      const ch = String.fromCodePoint(cp);
      c.font = FONT(px);
      const m = c.measureText(ch);
      const L = Math.ceil(m.actualBoundingBoxLeft) + 1,
        A = Math.ceil(m.actualBoundingBoxAscent) + 1;
      const w = Math.max(1, Math.ceil(m.actualBoundingBoxLeft + m.actualBoundingBoxRight + fx) + 3),
        h = Math.max(1, Math.ceil(m.actualBoundingBoxAscent + m.actualBoundingBoxDescent) + 3);
      if (w * h > 4e6) return 0;
      const cvs = c.canvas;
      if (cvs.width < w || cvs.height < h) {
        cvs.width = Math.max(cvs.width, w);
        cvs.height = Math.max(cvs.height, h);
      }
      c.clearRect(0, 0, w, h);
      c.font = FONT(px);
      c.fillStyle = '#fff';
      c.textBaseline = 'alphabetic';
      c.fillText(ch, L + fx, A);
      const d = c.getImageData(0, 0, w, h).data,
        p = alloc(w * h),
        mm = u8();
      for (let i = 0; i < w * h; i++) mm[p + i] = d[i * 4 + 3];
      i32().set([w, h, -L, -A], k);
      return p; // alloc 으로 메모리가 커지면 앞의 a 는 옛 메모리라 다시 얻음
    },
  };
  return {
    imports,
    ti(on, text) {
      // jbw.ti_set
      ti.on = !!on;
      tiMake();
      if (!ti.el) return;
      if (text != null) {
        ti.lock = false;
        ti.el.value = text;
        tiSend();
      }
      if (ti.on) {
        try {
          ti.el.focus({ preventScroll: true });
        } catch (e) {}
      } else ti.el.blur();
    },
    inb(on, text, s0, s1, mode, max, x, y, w, h) {
      // jbw.inb_set
      inb.on = !!on;
      inbMake();
      const a = inb.el;
      if (!a) return;
      if (!inb.on) {
        if (doc.activeElement === a) a.blur();
        return;
      }
      const r = cv ? cv.getBoundingClientRect() : { left: 0, top: 0 };
      const st = a.style;
      st.left = r.left + x - w / 2 + 'px';
      st.top = r.top + y - h / 2 + 'px';
      st.width = Math.max(2, w) + 'px';
      st.height = Math.max(2, h) + 'px';
      if (mode !== inb.mode) {
        inb.mode = mode;
        a.setAttribute('inputmode', mode === 1 ? 'decimal' : 'text');
        a.setAttribute('enterkeyhint', mode === 3 ? 'enter' : 'done');
      }
      if (max > 0) a.maxLength = max;
      else a.removeAttribute('maxlength');
      if (!inb.comp && a.value !== text) a.value = text;
      if (!inb.comp) {
        try {
          a.setSelectionRange(cpPos(text, s0), cpPos(text, s1));
        } catch (e) {}
      }
      if (doc.activeElement !== a) {
        try {
          a.focus({ preventScroll: true });
        } catch (e) {}
      }
    },
    frame(e) {
      ex = e;
      if (opened) measure();
      try {
        e.jbw_au_pump?.();
      } catch (err) {}
    },
    detach() {
      for (const f of offs) f();
      offs = [];
      if (au.ctx) {
        try {
          au.node.disconnect();
          au.ctx.close();
        } catch (e) {}
        au.ctx = null;
      }
    },
  };
}
