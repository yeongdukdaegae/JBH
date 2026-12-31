  // opx.setBloom — 3D 그림을 베껴 밝은 곳만 반 크기로 → 줄이며 번짐 → 키우며 더함 → 화면에 더해 섞음 (네이티브 blGL 과 같은 식)
  const bl = { ok: null, w: 0, h: 0, L: 0, t: [], fb: null, p: {}, vao: null };
  function blInit() {
    if (bl.ok !== null) return bl.ok;
    bl.ok = false;
    const sh = (t, src) => {
      const x = gl.createShader(t);
      gl.shaderSource(x, src);
      gl.compileShader(x);
      if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(x));
      return x;
    };
    const VS = '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n',
      HD =
        '#version 300 es\nprecision highp float; uniform sampler2D uS; uniform vec2 uSrc, uDst, uTh; uniform float uK; out vec4 o;\n';
    const FS = {
      p0:
        HD +
        'vec3 pf(vec3 c) { float br = max(c.r, max(c.g, c.b)); if (!(c.r + c.g + c.b < 1e4)) return vec3(0.0); float sf = clamp(br - uTh.x + uTh.y, 0.0, 2.0 * uTh.y); sf = sf * sf / (4.0 * uTh.y + 1e-4); return c * (max(sf, br - uTh.x) / max(br, 1e-4)); }\n' +
        'void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 0.5 / uSrc; o = vec4(0.25 * (pf(texture(uS, uv - h).rgb) + pf(texture(uS, uv + vec2(h.x, -h.y)).rgb) + pf(texture(uS, uv + vec2(-h.x, h.y)).rgb) + pf(texture(uS, uv + h).rgb)), 1.0); }\n',
      pd:
        HD +
        'void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 1.0 / uSrc; vec3 c = texture(uS, uv).rgb * 4.0 + texture(uS, uv - h).rgb + texture(uS, uv + h).rgb + texture(uS, uv + vec2(h.x, -h.y)).rgb + texture(uS, uv - vec2(h.x, -h.y)).rgb; o = vec4(c / 8.0, 1.0); }\n',
      pu:
        HD +
        'void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 0.5 / uSrc; vec3 c = texture(uS, uv + vec2(-2.0 * h.x, 0.0)).rgb + texture(uS, uv + vec2(2.0 * h.x, 0.0)).rgb + texture(uS, uv + vec2(0.0, 2.0 * h.y)).rgb + texture(uS, uv + vec2(0.0, -2.0 * h.y)).rgb' +
        ' + 2.0 * (texture(uS, uv + h).rgb + texture(uS, uv - h).rgb + texture(uS, uv + vec2(h.x, -h.y)).rgb + texture(uS, uv + vec2(-h.x, h.y)).rgb); o = vec4(c / 12.0, 1.0); }\n',
      pc: HD + 'void main() { o = vec4(texture(uS, gl_FragCoord.xy / uDst).rgb * uK, 1.0); }\n',
    };
    try {
      for (const k in FS) {
        const p = gl.createProgram();
        gl.attachShader(p, sh(gl.VERTEX_SHADER, VS));
        gl.attachShader(p, sh(gl.FRAGMENT_SHADER, FS[k]));
        gl.bindAttribLocation(p, 0, 'aQ');
        gl.linkProgram(p);
        if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return false;
        bl.p[k] = {
          p,
          uS: gl.getUniformLocation(p, 'uS'),
          uSrc: gl.getUniformLocation(p, 'uSrc'),
          uDst: gl.getUniformLocation(p, 'uDst'),
          uTh: gl.getUniformLocation(p, 'uTh'),
          uK: gl.getUniformLocation(p, 'uK'),
        };
      }
    } catch (e) {
      return false;
    }
    bl.fb = gl.createFramebuffer();
    bl.vao = gl.createVertexArray();
    gl.bindVertexArray(bl.vao);
    const b = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, b);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 8, 0);
    gl.bindVertexArray(null);
    for (let i = 0; i < 8; i++) bl.t.push(gl.createTexture());
    return (bl.ok = true);
  }
  function blPass(k, src, sw, sh_, dst, dw, dh, K) {
    const P = bl.p[k];
    if (dst) gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, dst, 0);
    gl.viewport(0, 0, dw, dh);
    gl.useProgram(P.p);
    gl.bindTexture(gl.TEXTURE_2D, src);
    gl.uniform1i(P.uS, 0);
    gl.uniform2f(P.uSrc, sw, sh_);
    gl.uniform2f(P.uDst, dw, dh);
    gl.uniform2f(P.uTh, hd.on ? 1.0 : 0.7, 0.25);
    gl.uniform1f(P.uK, K);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
  // opx.setHDR — 3D 를 16 비트 판에 그린 뒤 노출 · 톤매핑해 화면에 (네이티브 hdBegin / hdEnd 와 같은 식 · 판의 값 = 1 을 넘을 수 있는 감마 색)
  const hd = { on: false, ok: null, w: 0, h: 0, xi: 0, xn: false, xt: 0, p: {} };
  function hdInit() {
    if (hd.ok !== null) return hd.ok;
    hd.ok = false;
    if (!g3.v2 || !g3Init() || !blInit() || !gl.getExtension('EXT_color_buffer_float')) return false;
    gl.getExtension('OES_texture_float_linear');
    const sh = (t, src) => {
      const x = gl.createShader(t);
      gl.shaderSource(x, src);
      gl.compileShader(x);
      if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(x));
      return x;
    };
    const VS = '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n',
      H =
        '#version 300 es\nprecision highp float; uniform sampler2D uS, uX; uniform vec2 uDst; uniform float uE; uniform int uTm; out vec4 o;\n';
    const FS = {
      t:
        H +
        'void main() { vec3 c = pow(max(texture(uS, gl_FragCoord.xy / uDst).rgb, vec3(0.0)), vec3(2.2)); float e = uE > 0.0 ? uE : texture(uX, vec2(0.5)).r; c *= e;\n' +
        '  if (uTm == 1) { float p = max(c.r, max(c.g, c.b)); if (p > 0.6) { float q = 1.0 - 0.16 / (p - 0.2); c = mix(c * (q / p), vec3(q), 1.0 - 1.0 / (0.15 * (p - q) + 1.0)); } }\n' +
        '  else if (uTm == 2) { c = c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14); }\n' +
        '  o = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0); }\n',
      l:
        H +
        'void main() { vec2 uv = gl_FragCoord.xy / uDst; float s = 0.0; for (int y = 0; y < 2; y++) for (int x = 0; x < 2; x++) { vec3 c = pow(max(texture(uS, uv + (vec2(float(x), float(y)) - 0.5) * 0.5 / uDst).rgb, vec3(0.0)), vec3(2.2)); s += log(max(dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-3)); } o = vec4(s * 0.25); }\n',
      x:
        H +
        'void main() { float e = clamp(0.2 / exp(textureLod(uS, vec2(0.5), 6.0).r), 0.25, 6.0); o = vec4(mix(texture(uX, vec2(0.5)).r, e, uE)); }\n',
    };
    try {
      for (const k in FS) {
        const p = gl.createProgram();
        gl.attachShader(p, sh(gl.VERTEX_SHADER, VS));
        gl.attachShader(p, sh(gl.FRAGMENT_SHADER, FS[k]));
        gl.bindAttribLocation(p, 0, 'aQ');
        gl.linkProgram(p);
        if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return false;
        const U = { p };
        for (const n of ['uS', 'uX', 'uDst', 'uE', 'uTm']) U[n] = gl.getUniformLocation(p, n);
        hd.p[k] = U;
      }
    } catch (e) {
      console.warn('HDR:', e.message);
      return false;
    }
    hd.fb = gl.createFramebuffer();
    hd.f2 = gl.createFramebuffer();
    hd.t = gl.createTexture();
    hd.d = gl.createTexture();
    hd.l = gl.createTexture();
    hd.x = [gl.createTexture(), gl.createTexture()];
    return (hd.ok = true);
  }
  function hdQuad(k, s, x, w, h, e, tm) {
    const U = hd.p[k];
    gl.useProgram(U.p);
    gl.viewport(0, 0, w, h);
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D, x);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, s);
    gl.uniform1i(U.uS, 0);
    gl.uniform1i(U.uX, 1);
    gl.uniform2f(U.uDst, w, h);
    gl.uniform1f(U.uE, e);
    gl.uniform1i(U.uTm, tm);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
  function hdPass(on, tone, expo) {
    flush();
    const w = gl.drawingBufferWidth,
      h = gl.drawingBufferHeight;
    if (on) {
      if (w < 16 || h < 16 || !hdInit()) return 0;
      gl.activeTexture(gl.TEXTURE0);
      const T = (t, f, W_, H_, fl) => {
        const dp = f === gl.DEPTH24_STENCIL8;
        gl.bindTexture(gl.TEXTURE_2D, t);
        gl.texImage2D(
          gl.TEXTURE_2D,
          0,
          f,
          W_,
          H_,
          0,
          dp ? gl.DEPTH_STENCIL : gl.RGBA,
          dp ? gl.UNSIGNED_INT_24_8 : gl.HALF_FLOAT,
          null,
        );
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, fl);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      };
      if (hd.w !== w || hd.h !== h) {
        T(hd.t, gl.RGBA16F, w, h, gl.NEAREST);
        T(hd.d, gl.DEPTH24_STENCIL8, w, h, gl.NEAREST);
        T(hd.l, gl.RGBA16F, 64, 64, gl.NEAREST_MIPMAP_NEAREST);
        T(hd.x[0], gl.RGBA16F, 1, 1, gl.NEAREST);
        T(hd.x[1], gl.RGBA16F, 1, 1, gl.NEAREST);
        hd.w = w;
        hd.h = h;
        hd.xn = false;
        gl.bindTexture(gl.TEXTURE_2D, null);
        gl.bindFramebuffer(gl.FRAMEBUFFER, hd.fb);
        gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, hd.t, 0);
        gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_STENCIL_ATTACHMENT, gl.TEXTURE_2D, hd.d, 0);
        if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) {
          gl.bindFramebuffer(gl.FRAMEBUFFER, null);
          hd.ok = false;
          return 0;
        }
      }
      gl.disable(gl.SCISSOR_TEST);
      gl.bindFramebuffer(gl.FRAMEBUFFER, hd.fb);
      gl.bindTexture(gl.TEXTURE_2D, null);
      // 화면 (배경 · 하늘) 을 판으로: 캔버스가 다중 표본이면 blit 이 안 되므로 텍스쳐로 베껴 그림
      if (!hd.s) hd.s = gl.createTexture();
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
      gl.bindTexture(gl.TEXTURE_2D, hd.s);
      gl.copyTexImage2D(gl.TEXTURE_2D, 0, gl.RGB, 0, 0, w, h, 0);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.bindFramebuffer(gl.FRAMEBUFFER, hd.fb);
      gl.disable(gl.DEPTH_TEST);
      gl.disable(gl.BLEND);
      gl.bindVertexArray(bl.vao);
      hdQuad('t', hd.s, null, w, h, 1, 0);
      hd.on = true;
    } else {
      gl.disable(gl.DEPTH_TEST);
      gl.disable(gl.BLEND);
      gl.disable(gl.SCISSOR_TEST);
      gl.depthMask(false);
      gl.bindVertexArray(bl.vao);
      if (expo <= 0) {
        const t = performance.now(),
          dt = Math.max(0, Math.min(0.5, (t - hd.xt) / 1000));
        hd.xt = t;
        const A = x => gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, x, 0);
        gl.bindFramebuffer(gl.FRAMEBUFFER, hd.f2);
        A(hd.l);
        hdQuad('l', hd.t, null, 64, 64, 0, 0);
        gl.bindTexture(gl.TEXTURE_2D, hd.l);
        gl.generateMipmap(gl.TEXTURE_2D);
        A(hd.x[1 - hd.xi]);
        hdQuad('x', hd.l, hd.x[hd.xi], 1, 1, hd.xn ? 1 - Math.exp(-1.6 * dt) : 1, 0);
        hd.xi = 1 - hd.xi;
        hd.xn = true;
      } else hd.xn = false;
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
      hdQuad('t', hd.t, hd.x[hd.xi], w, h, expo, tone);
      gl.activeTexture(gl.TEXTURE1);
      gl.bindTexture(gl.TEXTURE_2D, null);
      gl.activeTexture(gl.TEXTURE0);
      hd.on = false;
      gl.depthMask(true);
    }
    gl.bindTexture(gl.TEXTURE_2D, null);
    gl.enable(gl.BLEND);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    gl.bindVertexArray(null);
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.useProgram(prog);
    gl.viewport(0, 0, W, H);
    return 1;
  }
  const cgS = { p: null, t: null, w: 0, h: 0, U: {} };
  function cgPass(ptr) {
    // (0.10.2) 색 보정 (dis. · oje. setBright 등) — 화면을 베껴 한 번에 고쳐 그림 · 네이티브 GL 과 같은 식
    if (!gl || !g3.v2) return 0;
    flush();
    if (!blInit()) return 0;
    if (!cgS.p) {
      const sh = (t, src) => {
        const x = gl.createShader(t);
        gl.shaderSource(x, src);
        gl.compileShader(x);
        return gl.getShaderParameter(x, gl.COMPILE_STATUS) ? x : null;
      };
      const v = sh(
          gl.VERTEX_SHADER,
          '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n',
        ),
        f = sh(
          gl.FRAGMENT_SHADER,
          '#version 300 es\nprecision highp float; uniform sampler2D uS; uniform vec4 uVp, uA, uB; uniform vec3 uT; out vec4 o;\n' +
            'void main() { vec2 uv = (gl_FragCoord.xy - uVp.xy) / uVp.zw; vec3 c = texture(uS, uv).rgb * uA.x; c = (c - 0.5) * uA.y + 0.5;\n' +
            '  float l = dot(c, vec3(0.299, 0.587, 0.114)); c = mix(vec3(l), c, uA.z); c *= vec3(1.0 + 0.2 * uA.w, 1.0 + 0.03 * uA.w, 1.0 - 0.2 * uA.w);\n' +
            '  c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / uB.x)); c = mix(c, c * uT, uB.y); float d = length(uv - 0.5) * 1.41421; c *= 1.0 - uB.z * smoothstep(uB.w, uB.w + 0.6, d);\n' +
            '  o = vec4(clamp(c, 0.0, 1.0), 1.0); }\n',
        );
      if (!v || !f) return 0;
      const p = gl.createProgram();
      gl.attachShader(p, v);
      gl.attachShader(p, f);
      gl.bindAttribLocation(p, 0, 'aQ');
      gl.linkProgram(p);
      if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return 0;
      cgS.p = p;
      for (const n of ['uS', 'uVp', 'uA', 'uB', 'uT']) cgS.U[n] = gl.getUniformLocation(p, n);
      cgS.t = gl.createTexture();
    }
    const vp = gl.getParameter(gl.VIEWPORT),
      w = vp[2],
      h = vp[3];
    if (w < 1 || h < 1) return 0;
    const F = new Float32Array(memOf().buffer, ptr, 12);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, cgS.t);
    if (cgS.w !== w || cgS.h !== h) {
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB8, w, h, 0, gl.RGB, gl.UNSIGNED_BYTE, null);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      cgS.w = w;
      cgS.h = h;
    }
    gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, vp[0], vp[1], w, h);
    gl.disable(gl.BLEND);
    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.SCISSOR_TEST);
    gl.useProgram(cgS.p);
    gl.uniform1i(cgS.U.uS, 0);
    gl.uniform4f(cgS.U.uVp, vp[0], vp[1], w, h);
    gl.uniform4f(cgS.U.uA, F[0], F[1], F[2], F[3]);
    gl.uniform4f(cgS.U.uB, F[4], F[5], F[6], F[7]);
    gl.uniform3f(cgS.U.uT, F[8], F[9], F[10]);
    gl.bindVertexArray(bl.vao);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.bindVertexArray(null);
    gl.bindTexture(gl.TEXTURE_2D, null);
    gl.useProgram(prog);
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.enable(gl.BLEND);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    return 1;
  }
  const FXP = []; // oje.setShader("파일") — 네이티브 fxApply 와 같음 (파일의 vec3 shader(vec3 color, vec2 uv))
  function fxPass(id, src, n, t, er, cap) {
    if (!gl || !g3.v2) return 0;
    if (src) {
      FXP[id] = null;
      const fail = m => {
        const b = new TextEncoder().encode(m || '');
        const k = Math.min(b.length, cap - 1);
        u8().set(b.subarray(0, k), er);
        u8()[er + k] = 0;
        return 0;
      };
      if (!blInit()) return fail('WebGL2');
      const u = new TextDecoder().decode(u8().slice(src, src + n)).replace(/\btexture2D\b/g, 'texture');
      const sh = (ty, x) => {
        const o = gl.createShader(ty);
        gl.shaderSource(o, x);
        gl.compileShader(o);
        return o;
      };
      const v = sh(
        gl.VERTEX_SHADER,
        '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n',
      );
      const f = sh(
        gl.FRAGMENT_SHADER,
        '#version 300 es\nprecision highp float; precision highp int; uniform sampler2D uS; uniform vec4 uVp; uniform vec2 size; uniform float time; out vec4 oC_;\nvec3 screen(vec2 uv) { return texture(uS, clamp(uv, 0.0, 1.0)).rgb; }\n#line 1\n' +
          u +
          '\nvoid main() { vec2 uv = (gl_FragCoord.xy - uVp.xy) / uVp.zw; oC_ = vec4(clamp(shader(texture(uS, uv).rgb, uv), 0.0, 1.0), 1.0); }\n',
      );
      if (!gl.getShaderParameter(f, gl.COMPILE_STATUS)) return fail(gl.getShaderInfoLog(f));
      const p = gl.createProgram();
      gl.attachShader(p, v);
      gl.attachShader(p, f);
      gl.bindAttribLocation(p, 0, 'aQ');
      gl.linkProgram(p);
      if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return fail(gl.getProgramInfoLog(p));
      const U = {};
      for (const k of ['uS', 'uVp', 'size', 'time']) U[k] = gl.getUniformLocation(p, k);
      FXP[id] = { p, U };
      return 1;
    }
    const X = FXP[id];
    if (!X) return 0;
    flush();
    const vp = gl.getParameter(gl.VIEWPORT),
      w = vp[2],
      h = vp[3];
    if (w < 1 || h < 1) return 0;
    if (!cgS.t) cgS.t = gl.createTexture();
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, cgS.t);
    if (cgS.w !== w || cgS.h !== h) {
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB8, w, h, 0, gl.RGB, gl.UNSIGNED_BYTE, null);
      for (const k of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, k, gl.NEAREST);
      for (const k of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, k, gl.CLAMP_TO_EDGE);
      cgS.w = w;
      cgS.h = h;
    }
    gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, vp[0], vp[1], w, h);
    gl.disable(gl.BLEND);
    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.SCISSOR_TEST);
    gl.useProgram(X.p);
    gl.uniform1i(X.U.uS, 0);
    gl.uniform4f(X.U.uVp, vp[0], vp[1], w, h);
    gl.uniform2f(X.U.size, w, h);
    gl.uniform1f(X.U.time, t);
    gl.bindVertexArray(bl.vao);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.bindVertexArray(null);
    gl.bindTexture(gl.TEXTURE_2D, null);
    gl.useProgram(prog);
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.enable(gl.BLEND);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    return 1;
  }
