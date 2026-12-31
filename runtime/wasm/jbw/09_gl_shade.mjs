  // opx.setAO — 네이티브 aoGL 과 같은 식: 캔버스 깊이를 FBO 로 옮겨 (blit) 반 크기 가림 판 → 4 곳 평균을 곱해 섞음
  const ao = {
    ok: null,
    w: 0,
    h: 0,
    fbD: null,
    rbD: null,
    tD: null,
    tA: null,
    fbA: null,
    pA: null,
    pC: null,
    UA: {},
    UC: {},
  };
  function aoInit() {
    if (ao.ok !== null) return ao.ok;
    ao.ok = false;
    if (!blInit()) return false;
    const sh = (t, src) => {
      const x = gl.createShader(t);
      gl.shaderSource(x, src);
      gl.compileShader(x);
      if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) {
        console.warn(gl.getShaderInfoLog(x));
        return null;
      }
      return x;
    };
    const VS = '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n';
    const FA =
      '#version 300 es\nprecision highp float; uniform highp sampler2D uD; uniform vec2 uVp, uAB, uDst; uniform float uF, uR, uK; out vec4 o;\n' +
      'float lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n' +
      'vec3 vp(vec2 p) { p = floor(p) + 0.5; float z = lz(texture(uD, p / uVp).r); return vec3((p - uVp * 0.5) / uF * z, z); }\n' +
      'void main() { vec2 px = floor(gl_FragCoord.xy / uDst * uVp) + 0.5; float d0 = texture(uD, px / uVp).r; if (d0 >= 0.99999) { o = vec4(1.0); return; }\n' +
      ' vec3 P = vp(px), a1 = vp(px + vec2(1.0, 0.0)) - P, a2 = P - vp(px - vec2(1.0, 0.0)), b1 = vp(px + vec2(0.0, 1.0)) - P, b2 = P - vp(px - vec2(0.0, 1.0));\n' +
      ' vec3 Px = abs(a1.z) < abs(a2.z) ? a1 : a2, Py = abs(b1.z) < abs(b2.z) ? b1 : b2; vec3 n = normalize(cross(Px, Py)); if (dot(n, P) > 0.0) n = -n;\n' +
      ' if (uK < 0.0) { o = vec4(fract(P.z / 4.0), fract(P.z), n.y * 0.5 + 0.5, 1.0); return; }\n' +
      ' float rp = uR * uF / P.z; float ez = clamp(log2(P.z + 1.0) / 14.0, 0.0, 0.999) * 255.0; vec3 E = vec3(floor(ez) / 255.0, fract(ez), 1.0); if (rp < 1.5) { o = vec4(1.0, E); return; } rp = min(rp, 120.0);\n' +
      ' vec2 g4 = mod(floor(gl_FragCoord.xy), 4.0); float an = 6.2831853 * fract((g4.x * 4.0 + g4.y) * 0.4375 + 0.03), rj = fract((g4.x * 4.0 + g4.y) * 0.8125 + 0.03), a = 0.0;\n' +
      ' for (int i = 0; i < 12; i++) { float t = (float(i) + rj) / 12.0, g = an + float(i) * 2.3999632; vec2 of = vec2(cos(g), sin(g)) * rp * t; vec3 Q = vp(px + of), v = Q - P; float vv = dot(v, v);\n' +
      '  a += max(0.0, dot(v, n) - 0.004 * P.z) / (vv + 0.01) * (1.0 - smoothstep(uR * uR, 4.0 * uR * uR, vv)); }\n' +
      ' a = clamp(1.0 - uK * uR * a / 12.0, 0.0, 1.0); a = 0.22 + 0.78 * a * a; a = mix(a, 1.0, smoothstep(60.0, 120.0, P.z)); o = vec4(a, E); }\n';
    const FC =
      '#version 300 es\nprecision highp float; uniform highp sampler2D uS, uD; uniform vec2 uSrc, uDst, uAB; out vec4 o;\n' + // 4 × 4 칸 평균 · 깊이가 다른 칸은 뺌 (render.c 와 같은 식)
      'void main() { float d = texture(uD, gl_FragCoord.xy / uDst).r; if (d >= 0.99999) { o = vec4(1.0); return; } float z = uAB.y / ((2.0 * d - 1.0) - uAB.x), e0 = log2(z + 1.0) / 14.0 * 255.0, sw = 1e-4, sa = 1e-4;\n' +
      '  vec2 b = floor(gl_FragCoord.xy / uDst * uSrc - 1.5); for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { vec3 t = texture(uS, (b + vec2(float(i), float(j)) + 0.5) / uSrc).rgb; float w = max(0.0, 1.0 - abs(t.g * 255.0 + t.b - e0) * 2.5); sw += w; sa += w * t.r; } o = vec4(vec3(sa / sw), 1.0); }\n';
    const mk = (fs, names, U) => {
      const v = sh(gl.VERTEX_SHADER, VS),
        f = sh(gl.FRAGMENT_SHADER, fs);
      if (!v || !f) return null;
      const p = gl.createProgram();
      gl.attachShader(p, v);
      gl.attachShader(p, f);
      gl.bindAttribLocation(p, 0, 'aQ');
      gl.linkProgram(p);
      if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return null;
      for (const k of names) U[k] = gl.getUniformLocation(p, k);
      return p;
    };
    ao.pA = mk(FA, ['uD', 'uVp', 'uAB', 'uDst', 'uF', 'uR', 'uK'], ao.UA);
    ao.pC = mk(FC, ['uS', 'uD', 'uAB', 'uSrc', 'uDst'], ao.UC);
    if (!ao.pA || !ao.pC) return false;
    ao.fbD = gl.createFramebuffer();
    ao.fbA = gl.createFramebuffer();
    ao.tD = gl.createTexture();
    ao.tA = gl.createTexture();
    ao.rbC = gl.createRenderbuffer();
    return (ao.ok = true);
  }
  function aoGL(w, h, F) {
    if (w < 16 || h < 16 || !aoInit()) return;
    const hw = (w + 1) >> 1,
      hh = (h + 1) >> 1,
      ofb = gl.getParameter(gl.FRAMEBUFFER_BINDING);
    gl.activeTexture(gl.TEXTURE0);
    if (ao.w !== w || ao.h !== h) {
      ao.w = w;
      ao.h = h;
      gl.bindTexture(gl.TEXTURE_2D, ao.tD);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH24_STENCIL8, w, h, 0, gl.DEPTH_STENCIL, gl.UNSIGNED_INT_24_8, null); // 캔버스 깊이 = DEPTH24_STENCIL8 (형식이 같아야 blit)
      for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, p, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.bindRenderbuffer(gl.RENDERBUFFER, ao.rbC);
      gl.renderbufferStorage(gl.RENDERBUFFER, gl.RGBA8, w, h);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ao.fbD);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, ao.rbC);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_STENCIL_ATTACHMENT, gl.TEXTURE_2D, ao.tD, 0);
      gl.bindTexture(gl.TEXTURE_2D, ao.tA);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, hw, hh, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, p, gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ao.fbA);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, ao.tA, 0);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ofb);
    }
    gl.getError(); // 앞의 오류가 아래 확인에 섞이지 않게
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, ofb);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, ao.fbD);
    gl.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl.DEPTH_BUFFER_BIT, gl.NEAREST); // 캔버스 깊이 → 깊이 텍스쳐 (형식이 안 맞으면 오류 · 그때는 끔)
    {
      const e = gl.getError();
      if (e !== gl.NO_ERROR) {
        gl.bindFramebuffer(gl.FRAMEBUFFER, ofb);
        ao.ok = false;
        return;
      }
    }
    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.BLEND);
    gl.disable(gl.SCISSOR_TEST);
    gl.depthMask(false);
    gl.bindVertexArray(bl.vao);
    gl.bindFramebuffer(gl.FRAMEBUFFER, ao.fbA);
    gl.viewport(0, 0, hw, hh);
    gl.useProgram(ao.pA);
    gl.bindTexture(gl.TEXTURE_2D, ao.tD);
    const A = ao.UA;
    gl.uniform1i(A.uD, 0);
    gl.uniform2f(A.uVp, w, h);
    gl.uniform2f(A.uDst, hw, hh);
    gl.uniform2f(A.uAB, F[561], F[562]);
    gl.uniform1f(A.uF, F[563]);
    gl.uniform1f(A.uR, F[564]);
    gl.uniform1f(A.uK, F[565]);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.bindFramebuffer(gl.FRAMEBUFFER, ofb);
    gl.viewport(0, 0, w, h);
    gl.enable(gl.BLEND);
    if (F[565] < 0) gl.blendFuncSeparate(gl.ONE, gl.ZERO, gl.ZERO, gl.ONE);
    else gl.blendFuncSeparate(gl.DST_COLOR, gl.ZERO, gl.ZERO, gl.ONE);
    gl.useProgram(ao.pC);
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D, ao.tD);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, ao.tA);
    gl.uniform1i(ao.UC.uD, 1);
    gl.uniform2f(ao.UC.uAB, F[561], F[562]);
    gl.uniform1i(ao.UC.uS, 0);
    gl.uniform2f(ao.UC.uSrc, hw, hh);
    gl.uniform2f(ao.UC.uDst, w, h);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.bindVertexArray(null);
    gl.bindTexture(gl.TEXTURE_2D, null);
    gl.depthMask(true);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  }
  // tra.setCloud 구름 그림자 — 네이티브 clGL 과 같은 식: 캔버스 깊이 (aoGL 과 같은 blit) → 자리 되살림 → 해 쪽 구름 평면의 덮임만큼 곱해서 어둡게 (U[576 ~ 592])
  const cl = { ok: null, p: null, U: {}, t: null, key: '' };
  function clGL(w, h, F) {
    if (w < 16 || h < 16 || !aoInit()) return;
    if (cl.ok === null) {
      cl.ok = false;
      const sh = (t, src) => {
        const x = gl.createShader(t);
        gl.shaderSource(x, src);
        gl.compileShader(x);
        if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) {
          console.warn(gl.getShaderInfoLog(x));
          return null;
        }
        return x;
      };
      const VS = '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n';
      const FS =
        '#version 300 es\nprecision highp float; uniform highp sampler2D uD; uniform sampler2D uC; uniform vec2 uVp, uAB, uOf; uniform float uF, uH, uT, uK, uR; uniform vec3 uE, uR3, uU, uFw, uL; out vec4 o;\n' +
        'void main() { vec2 px = floor(gl_FragCoord.xy) + 0.5; float d0 = texture(uD, px / uVp).r; if (d0 >= 0.99999) { o = vec4(1.0); return; }\n' +
        ' float z = uAB.y / ((2.0 * d0 - 1.0) - uAB.x); vec2 q = (px - uVp * 0.5) / uF * z; vec3 W = uE + uR3 * q.x + uU * q.y + uFw * z;\n' +
        ' float up = uH - W.y; if (up <= 0.0) { o = vec4(1.0); return; }\n' +
        ' vec3 Q = W + uL * (up / uL.y); float a = texture(uC, Q.xz / uT + uOf).a; a *= 1.0 - smoothstep(uR * 0.45, uR, length(W.xz - uE.xz)); o = vec4(vec3(1.0 - uK * a), 1.0); }\n';
      const v = sh(gl.VERTEX_SHADER, VS),
        f = sh(gl.FRAGMENT_SHADER, FS);
      if (!v || !f) return;
      const p = gl.createProgram();
      gl.attachShader(p, v);
      gl.attachShader(p, f);
      gl.bindAttribLocation(p, 0, 'aQ');
      gl.linkProgram(p);
      if (!gl.getProgramParameter(p, gl.LINK_STATUS)) return;
      for (const k of ['uD', 'uC', 'uVp', 'uAB', 'uOf', 'uF', 'uH', 'uT', 'uK', 'uR', 'uE', 'uR3', 'uU', 'uFw', 'uL'])
        cl.U[k] = gl.getUniformLocation(p, k);
      cl.p = p;
      cl.t = gl.createTexture();
      cl.ok = true;
    }
    if (!cl.ok) return;
    const ofb = gl.getParameter(gl.FRAMEBUFFER_BINDING),
      iw = F[591] | 0,
      ih = F[592] | 0,
      pa = (F[589] | 0) + (F[590] | 0) * 65536,
      key = pa + ':' + iw + 'x' + ih;
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D, cl.t);
    if (cl.key !== key) {
      cl.key = key;
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
      gl.texImage2D(
        gl.TEXTURE_2D,
        0,
        gl.RGBA8,
        iw,
        ih,
        0,
        gl.RGBA,
        gl.UNSIGNED_BYTE,
        u8().subarray(pa, pa + iw * ih * 4),
      );
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.REPEAT);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
      gl.generateMipmap(gl.TEXTURE_2D);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
    }
    gl.activeTexture(gl.TEXTURE0);
    if (ao.w !== w || ao.h !== h) {
      ao.w = w;
      ao.h = h; // aoGL 과 같은 깊이 판 (크기가 바뀌면 다시 만듦)
      gl.bindTexture(gl.TEXTURE_2D, ao.tD);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH24_STENCIL8, w, h, 0, gl.DEPTH_STENCIL, gl.UNSIGNED_INT_24_8, null);
      for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, p, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.bindRenderbuffer(gl.RENDERBUFFER, ao.rbC);
      gl.renderbufferStorage(gl.RENDERBUFFER, gl.RGBA8, w, h);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ao.fbD);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, ao.rbC);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_STENCIL_ATTACHMENT, gl.TEXTURE_2D, ao.tD, 0);
      const hw = (w + 1) >> 1,
        hh = (h + 1) >> 1;
      gl.bindTexture(gl.TEXTURE_2D, ao.tA);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, hw, hh, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      for (const p of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, p, gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ao.fbA);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, ao.tA, 0);
      gl.bindFramebuffer(gl.FRAMEBUFFER, ofb);
    }
    gl.getError(); // 앞의 오류가 아래 확인에 섞이지 않게
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, ofb);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, ao.fbD);
    gl.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl.DEPTH_BUFFER_BIT, gl.NEAREST);
    {
      const e = gl.getError();
      gl.bindFramebuffer(gl.FRAMEBUFFER, ofb);
      if (e !== gl.NO_ERROR) {
        cl.ok = false;
        return;
      }
    }
    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.SCISSOR_TEST);
    gl.depthMask(false);
    gl.bindVertexArray(bl.vao);
    gl.viewport(0, 0, w, h);
    gl.enable(gl.BLEND);
    gl.blendFuncSeparate(gl.DST_COLOR, gl.ZERO, gl.ZERO, gl.ONE);
    const U = cl.U;
    gl.useProgram(cl.p);
    gl.bindTexture(gl.TEXTURE_2D, ao.tD);
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D, cl.t);
    gl.activeTexture(gl.TEXTURE0);
    gl.uniform1i(U.uD, 0);
    gl.uniform1i(U.uC, 1);
    gl.uniform2f(U.uVp, w, h);
    gl.uniform2f(U.uAB, F[577], F[578]);
    gl.uniform2f(U.uOf, F[587], F[588]);
    gl.uniform1f(U.uF, F[579]);
    gl.uniform1f(U.uH, F[580]);
    gl.uniform1f(U.uT, F[581]);
    gl.uniform1f(U.uK, F[582]);
    gl.uniform1f(U.uR, F[583]);
    gl.uniform3f(U.uL, F[584], F[585], F[586]);
    gl.uniform3f(U.uE, F[6], F[7], F[8]);
    gl.uniform3f(U.uR3, F[56], F[57], F[58]);
    gl.uniform3f(U.uU, F[59], F[60], F[61]);
    gl.uniform3f(U.uFw, F[62], F[63], F[64]);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D, null);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindVertexArray(null);
    gl.bindTexture(gl.TEXTURE_2D, null);
    gl.depthMask(true);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  }
  function bloomGL(w, h, mul = 1) {
    if (w < 16 || h < 16 || !blInit()) return;
    if (bl.w !== w || bl.h !== h || bl.hd !== hd.on) {
      bl.hd = hd.on;
      let L = 0;
      while (L < 6 && w >> (L + 1) >= 8 && h >> (L + 1) >= 8) L++;
      bl.L = L;
      bl.w = w;
      bl.h = h;
      gl.activeTexture(gl.TEXTURE0);
      for (let i = 0; i <= L; i++) {
        gl.bindTexture(gl.TEXTURE_2D, bl.t[i]);
        gl.texImage2D(
          gl.TEXTURE_2D,
          0,
          hd.on ? gl.RGBA16F : i ? gl.RGBA8 : gl.RGB8,
          i ? w >> i : w,
          i ? h >> i : h,
          0,
          hd.on || i ? gl.RGBA : gl.RGB,
          hd.on ? gl.HALF_FLOAT : gl.UNSIGNED_BYTE,
          null,
        ); // 0 = 화면 베끼기 (캔버스는 alpha 없음 → RGB)
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      }
    }
    const L = bl.L;
    if (L < 2) return;
    const ofb = gl.getParameter(gl.FRAMEBUFFER_BINDING);
    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.BLEND);
    gl.disable(gl.SCISSOR_TEST);
    gl.depthMask(false);
    gl.activeTexture(gl.TEXTURE0);
    if (!hd.on) {
      gl.bindTexture(gl.TEXTURE_2D, bl.t[0]);
      gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    } // 16 비트 판은 그대로 읽음 (실수 판 베끼기는 거부하는 브라우저가 있음)
    gl.bindVertexArray(bl.vao);
    gl.bindFramebuffer(gl.FRAMEBUFFER, bl.fb);
    blPass('p0', hd.on ? hd.t : bl.t[0], w, h, bl.t[1], w >> 1, h >> 1, 1);
    for (let i = 1; i < L; i++) blPass('pd', bl.t[i], w >> i, h >> i, bl.t[i + 1], w >> (i + 1), h >> (i + 1), 1);
    gl.enable(gl.BLEND);
    gl.blendFuncSeparate(gl.ONE, gl.ONE, gl.ZERO, gl.ONE);
    for (let i = L - 1; i >= 1; i--) blPass('pu', bl.t[i + 1], w >> (i + 1), h >> (i + 1), bl.t[i], w >> i, h >> i, 1);
    gl.bindFramebuffer(gl.FRAMEBUFFER, ofb);
    blPass('pc', bl.t[1], w >> 1, h >> 1, null, w, h, ((hd.on ? 1.2 : 4.0) * mul) / L);
    gl.bindVertexArray(null);
    gl.bindTexture(gl.TEXTURE_2D, null);
    gl.depthMask(true);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  }
  // 화면 후처리의 얇은 그리기 층 (차례 · 셰이더 글은 render/r03p_post.c 가 정함) — 판 번호: 0 ~ 7 = 제 판 · 100 = 깊이 · 101 = 그림자 지도 · −1 = 없음 / 화면
  const px = { p: [], t: [], s: [], fb: null, of: null, d: null, dw: 0, dh: 0, df: null, rb: null };
  function pxProg(k, com, fs) {
    if (!g3.v2 || !blInit()) return 0;
    const sh = (t, src) => {
      const x = gl.createShader(t);
      gl.shaderSource(x, src);
      gl.compileShader(x);
      if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) {
        console.warn('후처리', k, gl.getShaderInfoLog(x));
        return null;
      }
      return x;
    };
    const v = sh(gl.VERTEX_SHADER, '#version 300 es\nin vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n'),
      f = sh(
        gl.FRAGMENT_SHADER,
        '#version 300 es\nprecision highp float; precision highp int;\n#define TX texture\n#define OUT oC\nout vec4 oC; uniform highp sampler2D uA, uB, uC;\n' +
          com +
          fs,
      );
    if (!v || !f) return 0;
    const p = gl.createProgram();
    gl.attachShader(p, v);
    gl.attachShader(p, f);
    gl.bindAttribLocation(p, 0, 'aQ');
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
      console.warn('후처리', k, gl.getProgramInfoLog(p));
      return 0;
    }
    const U = { p };
    for (const n of ['uA', 'uB', 'uC', 'uV', 'uO']) U[n] = gl.getUniformLocation(p, n);
    px.p[k] = U;
    return 1;
  }
  function pxTexP(t, near) {
    gl.bindTexture(gl.TEXTURE_2D, t);
    const f = near ? gl.NEAREST : gl.LINEAR;
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, f);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, f);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  }
  function pxBegin(w, h, depth) {
    flush();
    if (!blInit()) return 0;
    px.of = gl.getParameter(gl.FRAMEBUFFER_BINDING);
    if (!px.fb) px.fb = gl.createFramebuffer();
    gl.activeTexture(gl.TEXTURE0);
    if (depth) {
      // 깊이를 읽을 수 있는 판으로 (캔버스 · 16 비트 판 모두 DEPTH24_STENCIL8)
      if (!px.d) {
        px.d = gl.createTexture();
        px.df = gl.createFramebuffer();
        px.rb = gl.createRenderbuffer();
      }
      if (px.dw !== w || px.dh !== h) {
        px.dw = w;
        px.dh = h;
        pxTexP(px.d, true);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH24_STENCIL8, w, h, 0, gl.DEPTH_STENCIL, gl.UNSIGNED_INT_24_8, null);
        gl.bindRenderbuffer(gl.RENDERBUFFER, px.rb);
        gl.renderbufferStorage(gl.RENDERBUFFER, gl.RGBA8, w, h);
        gl.bindFramebuffer(gl.FRAMEBUFFER, px.df);
        gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, px.rb);
        gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_STENCIL_ATTACHMENT, gl.TEXTURE_2D, px.d, 0);
      }
      gl.getError();
      gl.bindFramebuffer(gl.READ_FRAMEBUFFER, px.of);
      gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, px.df);
      gl.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl.DEPTH_BUFFER_BIT, gl.NEAREST);
      const e = gl.getError();
      gl.bindFramebuffer(gl.FRAMEBUFFER, px.of);
      if (e !== gl.NO_ERROR) return 0;
    }
    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.BLEND);
    gl.disable(gl.SCISSOR_TEST);
    gl.depthMask(false);
    gl.bindVertexArray(bl.vao);
    return 1;
  }
  function pxTex(i, w, h, fmt) {
    // 0 = RGBA8 · 1 = RGBA16F · 2 = 화면과 같은 것 (캔버스 = RGB8)
    const f = fmt === 1 || (fmt === 2 && hd.on) ? 1 : fmt === 2 ? 2 : 0,
      s = px.s[i];
    if (s && s[0] === w && s[1] === h && s[2] === f) return 0;
    px.s[i] = [w, h, f];
    if (!px.t[i]) px.t[i] = gl.createTexture();
    gl.activeTexture(gl.TEXTURE0);
    pxTexP(px.t[i], i === 1);
    if (f === 1) {
      gl.getExtension('EXT_color_buffer_float') || gl.getExtension('EXT_color_buffer_half_float');
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, w, h, 0, gl.RGBA, gl.HALF_FLOAT, null);
    } else if (f === 2) gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB8, w, h, 0, gl.RGB, gl.UNSIGNED_BYTE, null);
    else gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    return 1;
  }
  function pxCopy(i, w, h) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, px.of);
    gl.activeTexture(gl.TEXTURE0);
    if (hd.on) {
      gl.bindTexture(gl.TEXTURE_2D, null);
      gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, px.fb);
      gl.framebufferTexture2D(gl.DRAW_FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, px.t[i], 0);
      gl.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl.COLOR_BUFFER_BIT, gl.NEAREST);
      gl.bindFramebuffer(gl.FRAMEBUFFER, px.of);
    } else {
      gl.bindTexture(gl.TEXTURE_2D, px.t[i]);
      gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    }
  }
  function pxDraw(k, a, b, c, dst, w, h, mix, V, O, nO) {
    const U = px.p[k],
      M = memOf().buffer,
      T = [a, b, c];
    for (let i = 2; i >= 0; i--) {
      gl.activeTexture(gl.TEXTURE0 + i);
      gl.bindTexture(
        gl.TEXTURE_2D,
        T[i] === 100 ? px.d : T[i] === 101 ? (g3.sh ? g3.sh.t : null) : T[i] < 0 ? null : px.t[T[i]],
      );
    }
    if (dst < 0) gl.bindFramebuffer(gl.FRAMEBUFFER, px.of);
    else {
      gl.bindFramebuffer(gl.FRAMEBUFFER, px.fb);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, px.t[dst], 0);
    }
    if (mix) {
      gl.enable(gl.BLEND);
      if (mix === 2) gl.blendFuncSeparate(gl.ONE, gl.ONE, gl.ZERO, gl.ONE);
      else gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ZERO, gl.ONE);
    } else gl.disable(gl.BLEND);
    gl.viewport(0, 0, w, h);
    gl.useProgram(U.p);
    gl.uniform1i(U.uA, 0);
    gl.uniform1i(U.uB, 1);
    gl.uniform1i(U.uC, 2);
    gl.uniform4fv(U.uV, new Float32Array(M, V, 128));
    if (nO && U.uO) gl.uniform4fv(U.uO, new Float32Array(M, O, nO * 4));
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
  function pxUp(i, w, h, v) {
    // 실수 그림 올리기 (16 비트 판 · 레이저의 번짐 격자)
    px.s[i] = [w, h, 1];
    if (!px.t[i]) px.t[i] = gl.createTexture();
    gl.activeTexture(gl.TEXTURE0);
    pxTexP(px.t[i], false);
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
    gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
    gl.texImage2D(
      gl.TEXTURE_2D,
      0,
      gl.RGBA16F,
      w,
      h,
      0,
      gl.RGBA,
      gl.FLOAT,
      new Float32Array(memOf().buffer, v, w * h * 4),
    );
  }
  function pxRect(x, y, w, h) {
    if (w > 0) {
      gl.enable(gl.SCISSOR_TEST);
      gl.scissor(x, y, w, h);
    } else gl.disable(gl.SCISSOR_TEST);
  }
  function pxEnd() {
    for (let i = 2; i >= 0; i--) {
      gl.activeTexture(gl.TEXTURE0 + i);
      gl.bindTexture(gl.TEXTURE_2D, null);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, px.of);
    gl.depthMask(true);
    gl.enable(gl.BLEND);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    gl.bindVertexArray(null);
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.useProgram(prog);
    gl.viewport(0, 0, W, H);
  }
