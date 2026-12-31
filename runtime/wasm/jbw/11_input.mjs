  let gctx = null;
  const au = { ctx: null, node: null, buf: 0, n: 0, paused: false };
  const glyphCtx = () => {
    if (gctx) return gctx;
    const c =
      typeof OffscreenCanvas !== 'undefined' ? new OffscreenCanvas(8, 8) : doc ? doc.createElement('canvas') : null;
    gctx = c && c.getContext('2d', { willReadFrequently: true });
    return gctx;
  };
  function glInit() {
    const co = { alpha: false, antialias: true, premultipliedAlpha: false, preserveDrawingBuffer: false };
    gl = cv.getContext('webgl2', co);
    g3.v2 = !!gl; // (0.10.1) WebGL2 = glm.setGL() 3D (깊이 · 밉맵) · 없으면 WebGL1 로 2D 만
    if (!gl) gl = cv.getContext('webgl', co);
    if (!gl) throw new Error('WebGL 을 쓸 수 없습니다');
    const sh = (t, src) => {
      const x = gl.createShader(t);
      gl.shaderSource(x, src);
      gl.compileShader(x);
      if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(x));
      return x;
    };
    prog = gl.createProgram();
    gl.attachShader(
      prog,
      sh(
        gl.VERTEX_SHADER,
        'attribute vec2 p;attribute vec4 c;attribute vec2 t;uniform vec2 res;varying vec4 vc;varying vec2 vt;void main(){gl_Position=vec4(p.x/res.x*2.0-1.0,1.0-p.y/res.y*2.0,0.0,1.0);vc=c;vt=t;}',
      ),
    );
    gl.attachShader(
      prog,
      sh(
        gl.FRAGMENT_SHADER,
        '#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\nuniform sampler2D tex,bd;uniform float use,bm;uniform vec4 md;uniform vec2 bv;varying vec4 vc;varying vec2 vt;vec4 mx(vec4 c){if(bm<1.5||bm>7.5||(bm>2.5&&bm<3.5)||(bm>4.5&&bm<5.5))return vec4(c.rgb*c.a,c.a);if(bm<2.5)return vec4(mix(vec3(1.0),c.rgb,c.a),1.0);vec3 d=texture2D(bd,gl_FragCoord.xy/bv).rgb,s=c.rgb,r,Y=vec3(0.299,0.587,0.114);float ld=dot(d,Y),ls=dot(s,Y);if(bm<4.5)r=mix(2.0*d*s,1.0-2.0*(1.0-d)*(1.0-s),step(0.5,d));else if(bm<6.5)r=s+(ld-ls);else r=d+(ls-ld);return vec4(clamp(r,0.0,1.0),c.a);}void main(){vec4 k=vc*md;if(use>0.5)k*=texture2D(tex,vt);gl_FragColor=bm>0.5?mx(k):k;}',
      ),
    );
    gl.linkProgram(prog);
    gl.useProgram(prog);
    vb = gl.createBuffer();
    ib = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ib);
    const ap = gl.getAttribLocation(prog, 'p'),
      ac = gl.getAttribLocation(prog, 'c'),
      at = gl.getAttribLocation(prog, 't');
    gl.enableVertexAttribArray(ap);
    gl.vertexAttribPointer(ap, 2, gl.FLOAT, false, 20, 0);
    gl.enableVertexAttribArray(ac);
    gl.vertexAttribPointer(ac, 4, gl.UNSIGNED_BYTE, true, 20, 8);
    gl.enableVertexAttribArray(at);
    gl.vertexAttribPointer(at, 2, gl.FLOAT, false, 20, 12);
    uRes = gl.getUniformLocation(prog, 'res');
    uMod = gl.getUniformLocation(prog, 'md');
    uUse = gl.getUniformLocation(prog, 'use');
    uBmode = gl.getUniformLocation(prog, 'bm');
    uBdT = gl.getUniformLocation(prog, 'bv');
    gl.uniform1i(gl.getUniformLocation(prog, 'bd'), 7);
    gl.enable(gl.BLEND);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
  }
  function flush() {
    if (!gl || !ni) {
      nv = ni = 0;
      return;
    }
    gl.viewport(0, 0, W, H);
    gl.uniform2f(uRes, W, H);
    const m = bMod.split(',').map(Number);
    gl.uniform4f(uMod, m[0] / 255, m[1] / 255, m[2] / 255, m[3] / 255);
    gl.uniform1f(uUse, bTex > 0 ? 1 : 0);
    if (bTex > 0) gl.bindTexture(gl.TEXTURE_2D, texs[bTex]);
    gl.bufferData(gl.ARRAY_BUFFER, BV.subarray(0, nv * 20), gl.STREAM_DRAW);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, BI.subarray(0, ni), gl.STREAM_DRAW);
    if (bBm) bmOn();
    gl.drawElements(gl.TRIANGLES, ni, gl.UNSIGNED_SHORT, 0);
    if (bBm) bmOff();
    nv = ni = 0;
  }
  // 2D 섞기 방식 (optix) — 1 더하기 · 2 곱하기 · 3 스크린 · 5 빼기 · 8 빛 (바탕 × (1 + 색)) = 고정 섞기 · 4 · 6 · 7 = 지금 화면을 베껴 셰이더에서
  function bmOn() {
    gl.uniform1f(uBmode, bBm);
    const f = (a, b) => gl.blendFuncSeparate(a, b, gl.ZERO, gl.ONE);
    if (bBm === 1) f(gl.ONE, gl.ONE);
    else if (bBm === 2) f(gl.DST_COLOR, gl.ZERO);
    else if (bBm === 3) f(gl.ONE_MINUS_DST_COLOR, gl.ONE);
    else if (bBm === 8) f(gl.DST_COLOR, gl.ONE);
    else if (bBm === 5) {
      gl.blendEquation(gl.FUNC_REVERSE_SUBTRACT);
      f(gl.ONE, gl.ONE);
    } else {
      gl.activeTexture(gl.TEXTURE0 + 7);
      if (!bdS.t) bdS.t = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, bdS.t);
      if (bdS.w !== W || bdS.h !== H) {
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB, W, H, 0, gl.RGB, gl.UNSIGNED_BYTE, null);
        for (const [k, v] of [
          [gl.TEXTURE_MIN_FILTER, gl.NEAREST],
          [gl.TEXTURE_MAG_FILTER, gl.NEAREST],
          [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE],
          [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE],
        ])
          gl.texParameteri(gl.TEXTURE_2D, k, v);
        bdS.w = W;
        bdS.h = H;
      }
      gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 0, 0, W, H);
      gl.uniform2f(uBdT, W, H);
      gl.activeTexture(gl.TEXTURE0);
    }
  }
  function bmOff() {
    gl.uniform1f(uBmode, 0);
    gl.blendEquation(gl.FUNC_ADD);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  }
  function measure() {
    // 그리는 픽셀 · 창 (CSS) 크기 — 프레임 사이에만 바꿈 (바꾸면 그림이 지워지므로)
    if (!cv) return;
    const r = cv.getBoundingClientRect(),
      dpr = (typeof devicePixelRatio !== 'undefined' && devicePixelRatio) || 1;
    CW = Math.max(1, Math.round(r.width));
    CH = Math.max(1, Math.round(r.height));
    const pw = Math.max(1, Math.round(r.width * dpr)),
      ph = Math.max(1, Math.round(r.height * dpr));
    if (cv.width !== pw || cv.height !== ph) {
      cv.width = pw;
      cv.height = ph;
    }
    W = pw;
    H = ph;
  }
  const on = (t, ev, f, o) => {
    t.addEventListener(ev, f, o);
    offs.push(() => t.removeEventListener(ev, f, o));
  };
  function attach() {
    if (!cv || !doc) return;
    const win = doc.defaultView;
    on(win, 'keydown', e => {
      const s = keySym(e.code);
      if (!s) return;
      ex.jbw_ev_key(1, s, codeId(e.code), e.repeat ? 1 : 0);
      if (e.target !== ti.el && /^(Arrow|Space|Tab|Backspace)/.test(e.code)) e.preventDefault();
    });
    on(win, 'keyup', e => {
      const s = keySym(e.code);
      if (s) ex.jbw_ev_key(0, s, codeId(e.code), 0);
    });
    on(win, 'blur', () => ex.jbw_ev_window(13));
    const xy = e => {
      const r = cv.getBoundingClientRect();
      return [Math.round(e.clientX - r.left), Math.round(e.clientY - r.top)];
    };
    offs.push(() => {
      if (mlOn()) doc.exitPointerLock?.();
    });
    on(cv, 'mousemove', e => {
      if (mlOn()) {
        if (e.movementX || e.movementY) ex.jbw_ev_look(e.movementX, e.movementY);
        return;
      }
      const [x, y] = xy(e);
      ex.jbw_ev_mouse(0, 0, x, y);
    });
    on(cv, 'mousedown', e => {
      if (ml.want && !mlOn() && e.button === 0) {
        mlAsk();
        ml.skip = true;
        return;
      }
      const [x, y] = xy(e);
      ex.jbw_ev_mouse(1, e.button + 1, x, y); // 1 왼쪽 · 2 가운데 · 3 오른쪽
    });
    on(win, 'mouseup', e => {
      if (ml.skip && e.button === 0) {
        ml.skip = false;
        return;
      }
      const [x, y] = xy(e);
      ex.jbw_ev_mouse(2, e.button + 1, x, y);
    });
    on(cv, 'mouseenter', () => ex.jbw_ev_window(10));
    on(cv, 'mouseleave', () => ex.jbw_ev_window(11));
    const tf = k => e => {
      e.preventDefault();
      const r = cv.getBoundingClientRect();
      for (const t of e.changedTouches)
        ex.jbw_ev_finger(k, t.identifier & 0xffff, (t.clientX - r.left) / r.width, (t.clientY - r.top) / r.height);
    };
    on(cv, 'touchstart', tf(1), { passive: false });
    on(cv, 'touchmove', tf(0), { passive: false });
    on(cv, 'touchend', tf(2), { passive: false });
    on(cv, 'touchcancel', tf(2), { passive: false });
    let gs = 1,
      gOn = 0;
    // can.Wheel — 휠 한 칸 = 1 (위 = +) · 터치패드 두 손가락 오므림 · 벌림 (브라우저는 Ctrl + 휠 · Safari 는 gesture) = 1.25 배당 1 칸
    on(
      cv,
      'wheel',
      e => {
        e.preventDefault();
        let d;
        if (e.ctrlKey && gOn) return; // Safari 는 gesture 로 받음 (두 번 세지 않게)
        if (e.ctrlKey) d = -e.deltaY / 100 / Math.log(1.25);
        else d = -e.deltaY / (e.deltaMode === 1 ? 3 : e.deltaMode === 2 ? 0.1 : 100);
        if (d) ex.jbw_ev_wheel(d);
      },
      { passive: false },
    );
    on(cv, 'gesturestart', e => {
      e.preventDefault();
      gs = 1;
      gOn = 1;
    });
    on(cv, 'gestureend', () => {
      gOn = 0;
    });
    on(cv, 'gesturechange', e => {
      e.preventDefault();
      if (e.scale > 0) {
        ex.jbw_ev_wheel(Math.log(e.scale / gs) / Math.log(1.25));
        gs = e.scale;
      }
    });
    on(cv, 'contextmenu', e => e.preventDefault());
    const tiFocus = () => {
      if (inb.on && inb.el) {
        setTimeout(() => inb.on && inb.el.focus({ preventScroll: true }), 0);
        return;
      }
      if (ti.on && ti.el) ti.el.focus({ preventScroll: true });
    }; // jaw.textInput — 누를 때 글자 칸에 (휴대폰은 이때 화면 키보드가 뜸)
    on(cv, 'mousedown', tiFocus);
    on(cv, 'touchend', tiFocus);
  }
  // can.lockMouse — 브라우저의 마우스 잡기 (화면을 누른 때만 허락됨 · Esc 로 풀림)
  const ml = { want: false, skip: false };
  const mlOn = () => !!(doc && cv && doc.pointerLockElement === cv);
  const mlAsk = () => {
    try {
      const r = cv.requestPointerLock?.();
      r?.catch?.(() => {});
    } catch {}
  };
  // 글자 입력 (textin.c · jaw.textInput) — 보이지 않는 글자 칸: 기기의 입력기 (한글 · 화면 키보드) 를 그대로 · 내용 = jaw.inputText · Enter = inputDone
  const ti = { on: false, el: null, lock: false }; // lock = Enter 뒤 jaw.setInput 까지 (그 줄이 꺼내지기 전에 다음 글자가 붙지 않게)
  const tiSend = () => {
    if (!ex || !ti.el) return;
    const b = new TextEncoder().encode(ti.el.value + '\0'),
      p = alloc(b.length);
    u8().set(b, p);
    ex.jbw_ti_text(p);
    ex.jbw_free?.(p);
  };
  function tiMake() {
    if (ti.el || !doc || !doc.body) return;
    const a = doc.createElement('textarea');
    ti.el = a;
    a.setAttribute('autocomplete', 'off');
    a.setAttribute('autocorrect', 'off');
    a.setAttribute('autocapitalize', 'off');
    a.spellcheck = false;
    a.setAttribute('enterkeyhint', 'send');
    a.style.cssText =
      'position:fixed;left:0;bottom:0;width:2px;height:2px;opacity:0;border:0;padding:0;margin:0;resize:none;font-size:16px;z-index:-1;'; // 16px = 휴대폰이 확대하지 않음
    doc.body.appendChild(a);
    offs.push(() => {
      a.remove();
      ti.el = null;
    });
    a.addEventListener('beforeinput', e => {
      if (ti.lock) e.preventDefault();
    });
    a.addEventListener('input', tiSend);
    a.addEventListener('compositionupdate', () => setTimeout(tiSend, 0));
    a.addEventListener('compositionend', () => setTimeout(tiSend, 0));
    a.addEventListener('keydown', e => {
      if (e.key === 'Enter' && !e.isComposing) {
        e.preventDefault();
        if (!ti.lock) {
          tiSend();
          ti.lock = true;
          ex?.jbw_ti_enter();
        }
      } else if (ti.lock && e.key === 'Backspace') e.preventDefault();
      else if ((e.ctrlKey || e.metaKey) && e.key === 'c' && a.selectionStart === a.selectionEnd) {
        try {
          navigator.clipboard?.writeText(a.value);
        } catch (err) {}
      } // 고른 것이 없으면 입력 줄 모두
    });
  }
  // Canvas 입력칸 (g03c) — 고른 칸 자리에 숨은 글자 칸 (입력기 후보 창 · 휴대폰 키보드가 그 자리를 봄) · 내용 · 선택 · 조합 중 글자를 jbw_inb_text 로
  const inb = { on: false, el: null, comp: '', mode: -1 };
  const cpIdx = (v, u) => {
    let k = 0,
      i = 0;
    while (i < u && i < v.length) {
      const c = v.codePointAt(i);
      i += c > 0xffff ? 2 : 1;
      k++;
    }
    return k;
  }; // UTF-16 위치 → 글자 수
  const cpPos = (v, k) => {
    let i = 0;
    while (k > 0 && i < v.length) {
      const c = v.codePointAt(i);
      i += c > 0xffff ? 2 : 1;
      k--;
    }
    return i;
  };
  const inbSend = () => {
    const a = inb.el;
    if (!ex || !a || !inb.on) return;
    let v = a.value,
      s0 = a.selectionStart,
      s1 = a.selectionEnd,
      c = inb.comp;
    if (c && s1 >= c.length && v.slice(s1 - c.length, s1) === c) {
      v = v.slice(0, s1 - c.length) + v.slice(s1);
      s0 = s1 = s1 - c.length;
    } else c = '';
    const te = new TextEncoder(),
      b1 = te.encode(v + '\0'),
      b2 = te.encode(c + '\0'),
      p1 = alloc(b1.length),
      p2 = alloc(b2.length);
    u8().set(b1, p1);
    u8().set(b2, p2);
    ex.jbw_inb_text(p1, cpIdx(v, Math.min(s0, s1)), cpIdx(v, Math.max(s0, s1)), p2);
    ex.jbw_free?.(p1);
    ex.jbw_free?.(p2);
  };
  function inbMake() {
    if (inb.el || !doc || !doc.body) return;
    const a = doc.createElement('textarea');
    inb.el = a;
    a.setAttribute('autocomplete', 'off');
    a.setAttribute('autocorrect', 'off');
    a.setAttribute('autocapitalize', 'off');
    a.spellcheck = false;
    a.style.cssText =
      'position:fixed;opacity:0;border:0;padding:0;margin:0;resize:none;font-size:16px;overflow:hidden;color:transparent;background:transparent;caret-color:transparent;z-index:1;pointer-events:none;';
    doc.body.appendChild(a);
    offs.push(() => {
      a.remove();
      inb.el = null;
    });
    a.addEventListener('input', inbSend);
    a.addEventListener('compositionupdate', e => {
      inb.comp = e.data || '';
      setTimeout(inbSend, 0);
    });
    a.addEventListener('compositionend', () => {
      inb.comp = '';
      setTimeout(inbSend, 0);
    });
    doc.addEventListener('selectionchange', () => {
      if (doc.activeElement === a) inbSend();
    });
    a.addEventListener('keydown', e => {
      if (e.key === 'Enter' && !e.isComposing && (inb.mode !== 3 || e.ctrlKey || e.metaKey)) {
        e.preventDefault();
        inbSend();
        ex?.jbw_inb_enter();
      } else if (e.key === 'Tab') {
        e.preventDefault();
        inbSend();
        ex?.jbw_inb_key(e.shiftKey ? -10 : 10);
      } // 칸을 옮기기 전에 지금 내용부터
      else if (e.key === 'Escape') {
        e.preventDefault();
        inbSend();
        ex?.jbw_inb_key(11);
      } else if (inb.mode === 2 && (e.ctrlKey || e.metaKey) && (e.key === 'c' || e.key === 'x')) e.preventDefault(); // 비밀번호는 복사 안 됨
      e.stopPropagation();
    });
    a.addEventListener('blur', () => {
      /* 칸 밖을 누르면 엔진이 풂 (mousedown) */
    });
  }
  const codes = new Map();
  const codeId = c => {
    if (!codes.has(c)) codes.set(c, codes.size + 1);
    return codes.get(c);
  };
  const f32 = () => new Float32Array(memOf().buffer),
    i32 = () => new Int32Array(memOf().buffer),
    u8 = () => new Uint8Array(memOf().buffer);
  const vids = [null];
  const vidPlay = v => {
    const p = v.e.play();
    if (p)
      p.catch(x => {
        if (v.go && x.name === 'NotAllowedError' && !v.e.muted) {
          v.e.muted = v.mute = true;
          v.e.play().catch(() => {});
        }
      });
  };
