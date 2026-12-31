  function g3Draw(vbp, nvx, bp, nb, up) {
    flush();
    if (!g3Init()) return;
    const m = u8(),
      F = new Float32Array(memOf().buffer, up, 80),
      B = new Int32Array(memOf().buffer, bp, nb * 4),
      U = g3.U,
      FS_ = new Float32Array(memOf().buffer, up, 720),
      scD = FS_[378] > 0.5;
    if (scD) {
      gl.enable(gl.SCISSOR_TEST);
      gl.scissor(FS_[379], FS_[380], FS_[381], FS_[382]);
    }
    const w = F[0] || W,
      h = F[1] || H;
    gl.useProgram(g3.prog);
    gl.bindVertexArray(g3.vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, g3.vb);
    gl.bufferData(gl.ARRAY_BUFFER, m.subarray(vbp, vbp + nvx * 40), gl.STREAM_DRAW);
    gl.viewport(0, 0, w, h);
    gl.uniform2f(U.uVp, w, h);
    gl.uniform2f(U.uJt, FS_[545], FS_[546]);
    gl.uniform4f(U.uPj, F[2], F[3], 1, 1);
    gl.uniform1f(U.uLb, 0.0);
    const nw = F[4] | 0;
    gl.uniform1i(U.uWn, nw);
    gl.uniform1i(U.uWu, F[5] | 0);
    gl.uniform3f(U.uEye, F[6], F[7], F[8]);
    if (nw) {
      gl.uniform4fv(U.uWb, F.subarray(12, 28));
      gl.uniform4fv(U.uWl, F.subarray(28, 44));
      gl.uniform3fv(U.uWc, F.subarray(44, 56));
      gl.uniform4f(U.uWq, FS_[596], FS_[597], FS_[598], FS_[599]);
      gl.uniform4fv(U.uWk, FS_.subarray(600, 616));
      gl.uniform4fv(U.uWf, FS_.subarray(616, 712));
    }
    gl.enable(gl.DEPTH_TEST);
    gl.depthFunc(gl.LEQUAL);
    const rtOn = rt.active;
    rt.f3 = F[65];
    g3ShU(U, g3.shF);
    giU(U, true);
    if (g3.gi) {
      const ln = FS_[75] | 0;
      gl.uniform1i(U.uGiN, ln);
      if (ln) {
        gl.uniform4fv(U.uGiLp, FS_.subarray(80, 80 + ln * 4));
        gl.uniform4fv(U.uGiLc, FS_.subarray(144, 144 + ln * 4));
        gl.uniform4fv(U.uGiLd, FS_.subarray(208, 208 + ln * 4));
      }
    }
    if (g3.shF || g3.gi) {
      gl.uniform3f(U.uCe, F[6], F[7], F[8]);
      gl.uniform3f(U.uCr, F[56], F[57], F[58]);
      gl.uniform3f(U.uCu, F[59], F[60], F[61]);
      gl.uniform3f(U.uCf, F[62], F[63], F[64]);
      gl.uniform3f(U.uCv, w, h, F[65]);
    }
    for (let pass = 0; pass < (rtOn ? 2 : 1); pass++) {
      if (pass) {
        g3RtComp();
        gl.useProgram(g3.prog);
        gl.bindVertexArray(g3.vao);
        gl.viewport(0, 0, w, h);
        gl.uniform2f(U.uRtV, w, h);
      } else gl.uniform2f(U.uRtV, w, h);
      let bound = -1;
      for (let i = 0; i < nb; i++) {
        const first = B[i * 4],
          cnt = B[i * 4 + 1],
          tid = B[i * 4 + 2],
          fl = B[i * 4 + 3];
        if (pass && !(fl & 512)) continue; // 합성 뒤에는 투명체 앞의 반투명만
        if (fl & 8 && !pass) {
          gl.depthMask(true);
          gl.clear(gl.DEPTH_BUFFER_BIT);
        }
        gl.depthMask(!!(fl & 1));
        if (fl & 4) {
          gl.enable(gl.POLYGON_OFFSET_FILL);
          gl.polygonOffset(1, 4);
        } else gl.disable(gl.POLYGON_OFFSET_FILL);
        const t = tid > 0 ? texs[tid] : null;
        if (t && tid !== bound) {
          gl.bindTexture(gl.TEXTURE_2D, t);
          bound = tid;
          const ti = g3.ti[tid] || (g3.ti[tid] = { w: 1, h: 1, mip: false, lin: false });
          if (!ti.mip) {
            gl.generateMipmap(gl.TEXTURE_2D);
            umipPut(ti);
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
            if (g3.an > 0) gl.texParameterf(gl.TEXTURE_2D, 0x84fe, g3.an);
            ti.mip = true;
          }
          gl.uniform2f(U.uTz, ti.w, ti.h);
        }
        gl.uniform1i(U.uTex, t ? (fl & 2 ? 2 : 1) : 0);
        gl.uniform1f(U.uDf, (((fl >> 4) & 31) - 16) / 16); // (0.10.1) LOD 디더 전환
        gl.uniform1i(U.uRtM, fl & 512 ? (pass ? 2 : 1) : 0);
        let bm = (fl >> 12) & 7; // (0.10.2) 섞기 방식: 1 더하기 · 2 곱하기 · 3 스크린 · 5 빼기 = 고정 섞기 · 4 오버레이 · 6 색만 · 7 밝기만 = 그리기 전 화면 복사
        if (bm === 1) gl.blendFuncSeparate(gl.ONE, gl.ONE, gl.ZERO, gl.ONE);
        else if (bm === 2) gl.blendFuncSeparate(gl.DST_COLOR, gl.ZERO, gl.ZERO, gl.ONE);
        else if (bm === 3) gl.blendFuncSeparate(gl.ONE_MINUS_DST_COLOR, gl.ONE, gl.ZERO, gl.ONE);
        else if (bm === 5) {
          gl.blendEquation(gl.FUNC_REVERSE_SUBTRACT);
          gl.blendFuncSeparate(gl.ONE, gl.ONE, gl.ZERO, gl.ONE);
        } else if (bm) {
          const vp = gl.getParameter(gl.VIEWPORT),
            bw = vp[2],
            bh = vp[3];
          if (!g3.bmT) g3.bmT = gl.createTexture();
          gl.activeTexture(gl.TEXTURE7);
          gl.bindTexture(gl.TEXTURE_2D, g3.bmT);
          if (g3.bmW !== bw || g3.bmH !== bh || g3.bmD !== hd.on) {
            g3.bmD = hd.on;
            if (hd.on) gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, bw, bh, 0, gl.RGBA, gl.HALF_FLOAT, null);
            else gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB8, bw, bh, 0, gl.RGB, gl.UNSIGNED_BYTE, null);
            /* 캔버스 alpha:false = RGB (RGBA 로 복사하면 거부) */ gl.texParameteri(
              gl.TEXTURE_2D,
              gl.TEXTURE_MIN_FILTER,
              gl.NEAREST,
            );
            gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
            g3.bmW = bw;
            g3.bmH = bh;
          }
          if (hd.on) {
            const cf = gl.getParameter(gl.FRAMEBUFFER_BINDING);
            gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, hd.f2);
            gl.framebufferTexture2D(gl.DRAW_FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, g3.bmT, 0);
            gl.blitFramebuffer(vp[0], vp[1], vp[0] + bw, vp[1] + bh, 0, 0, bw, bh, gl.COLOR_BUFFER_BIT, gl.NEAREST);
            gl.bindFramebuffer(gl.FRAMEBUFFER, cf);
          } else gl.copyTexSubImage2D(gl.TEXTURE_2D, 0, 0, 0, vp[0], vp[1], bw, bh);
          gl.activeTexture(gl.TEXTURE0);
          gl.uniform2f(U.uBv, bw, bh);
        }
        if (bm) gl.uniform1i(U.uBm, bm);
        gl.drawArrays(gl.TRIANGLES, first, cnt);
        if (bm) {
          gl.uniform1i(U.uBm, 0);
          gl.blendEquation(gl.FUNC_ADD);
          gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
        }
      }
    }
    gl.uniform1i(U.uRtM, 0);
    if (scD) gl.disable(gl.SCISSOR_TEST);
    gl.disable(gl.POLYGON_OFFSET_FILL);
    gl.depthMask(true);
    gl.disable(gl.DEPTH_TEST);
    gl.uniform1f(U.uDf, 0);
    if (FS_[576] > 0.5) clGL(w, h, FS_);
    if (FS_[560] > 0.5) aoGL(w, h, FS_);
    if (FS_[367] > 0.5) bloomGL(w, h);
    gl.bindVertexArray(null);
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.useProgram(prog);
    gl.viewport(0, 0, W, H);
  }
