  function g3Ret(ip, n, up, sp, dp) {
    // dp = 깊이만: 1 꽉 찬 것 · 2 나머지 (앞 깊이에 이어)
    // 붙박이 지형을 먼저 그림 (깊이 지우고 · 불투명) · sp = 그림자 지도 그리기 (1 먼 곳 = 왼쪽 반 · 2 가까운 곳 = 오른쪽 반)
    flush();
    if (!g3Init() || !g3.p2) return;
    const RIF = 64,
      F = new Float32Array(memOf().buffer, up, 720);
    let I = new Float32Array(memOf().buffer, ip, n * RIF);
    const SV = sp ? g3.sv.subarray((sp - 1) * 20, sp * 20) : null;
    if (sp) {
      // 그림자 지도: 이 칸에 닿는 것만 (목록은 render.c shPlan)
      const m = SV[19] | 0,
        i0 = SV[18] | 0;
      if (!g3.si || g3.si.length < m * RIF) g3.si = new Float32Array((m * RIF * 1.5 + 1024) | 0);
      const D = g3.si;
      for (let k = 0; k < m; k++) {
        const o = g3.sx[i0 + k] * RIF;
        D.set(I.subarray(o, o + RIF), k * RIF);
      }
      I = D;
      n = m;
    }
    if (dp) {
      // 꽉 찬 것 / 나머지로 나눔
      if (!g3.sj || g3.sj.length < n * RIF) g3.sj = new Float32Array((n * RIF * 1.5 + 1024) | 0);
      const D = g3.sj;
      let k = 0;
      for (let i = 0; i < n; i++) {
        const o = i * RIF,
          md = I[o + 8] | 0;
        if (I[o + 6] < 0.999) continue;
        const so = I[o + 35] === 0 && (md === 0 || (md === 1 && !I[o + 32]));
        if (so !== (dp === 1)) continue;
        D.set(I.subarray(o, o + RIF), k * RIF);
        k++;
      }
      I = D;
      n = k;
      if (!n && dp === 2) return;
    }
    if (dp) [g3.p2, g3.U2] = dp === 1 ? g3.pD : g3.pE;
    else {
      let full = !!g3.su || !!g3.gi;
      for (let i = 0; i < n && !full; i++) full = I[i * RIF + 50] > 0;
      if (full && !g3.pB) {
        g3.mk(true);
        if (!g3.pB) g3.pB = g3.pA;
      }
      [g3.p2, g3.U2] = full ? g3.pB : g3.pA;
    }
    const P2 = g3.p2,
      U = g3.U2,
      w = sp ? SV[17] : F[0] || W,
      h = sp ? SV[17] : F[1] || H;
    const shOn = !sp && !dp && g3Shadow(ip, up);
    let pre = false;
    if (!sp && !dp && !(F[366] > 0.5) && g3Dep()) {
      let pb = false;
      for (let i = 0; i < n && !pb; i++) pb = I[i * RIF + 50] > 0;
      if (pb) {
        gl.colorMask(false, false, false, false);
        g3Ret(ip, n, up, 0, 1);
        gl.colorMask(true, true, true, true);
        pre = true;
      }
    } // 깊이 먼저 깔기 (가려질 화소의 재질 계산을 없앰)
    g3.p2 = P2;
    g3.U2 = U;
    gl.useProgram(P2);
    gl.bindVertexArray(g3.vao2);
    gl.viewport(sp ? SV[15] : 0, sp ? SV[16] : 0, w, h);
    if (sp) {
      gl.enable(gl.SCISSOR_TEST);
      gl.scissor(SV[15], SV[16], w, h);
    }
    gl.uniform2f(U.uJt, sp ? 0 : F[545], sp ? 0 : F[546]);
    gl.uniform2f(U.uVp, w, h);
    if (sp) gl.uniform4f(U.uPj, SV[13], SV[14], 1, 1);
    else gl.uniform4f(U.uPj, F[2], F[3], 1, 1);
    gl.uniform1f(U.uLb, 0.0);
    if (!sp && !dp) g3.shF = shOn ? g3.su : null;
    g3ShU(U, sp ? null : g3.shF);
    if (!dp) giU(U, !sp);
    const nw = F[4] | 0;
    gl.uniform1i(U.uWn, nw);
    gl.uniform1i(U.uWu, F[5] | 0);
    gl.uniform3f(U.uEye, F[6], F[7], F[8]);
    if (nw) {
      gl.uniform4fv(U.uWb, F.subarray(12, 28));
      gl.uniform4fv(U.uWl, F.subarray(28, 44));
      gl.uniform3fv(U.uWc, F.subarray(44, 56));
      gl.uniform4f(U.uWq, F[596], F[597], F[598], F[599]);
      gl.uniform4fv(U.uWk, F.subarray(600, 616));
      gl.uniform4fv(U.uWf, F.subarray(616, 712));
    }
    if (sp) {
      const t = (n, o) => gl.uniform3f(U[n], SV[o], SV[o + 1], SV[o + 2]);
      t('uE', 0);
      t('uR', 3);
      t('uU', 6);
      t('uFw', 9);
      gl.uniform1f(U.uFl, SV[12]);
    } else {
      gl.uniform3f(U.uE, F[6], F[7], F[8]);
      gl.uniform3f(U.uR, F[56], F[57], F[58]);
      gl.uniform3f(U.uU, F[59], F[60], F[61]);
      gl.uniform3f(U.uFw, F[62], F[63], F[64]);
      gl.uniform1f(U.uFl, F[65]);
    }
    gl.uniform1f(U.uExr, F[66]);
    gl.uniform3f(U.uExf, F[67], F[68], F[69]);
    gl.uniform3f(U.uLt, F[70], F[71], F[72]);
    gl.uniform1f(U.uAmb, F[73]);
    {
      const ln = F[75] | 0;
      gl.uniform1i(U.uPx, F[74] | 0);
      gl.uniform1i(U.uLn, ln);
      if (ln) {
        gl.uniform4fv(U.uLp, F.subarray(80, 80 + ln * 4));
        gl.uniform4fv(U.uLc, F.subarray(144, 144 + ln * 4));
        gl.uniform4fv(U.uLd, F.subarray(208, 208 + ln * 4));
      }
      // 꼭짓점 빛 (광원 오브젝트 · 금속) · 거울 그림 (면 뒤 버림 · 감기는 방향 반대 · 거울 칸만)
      const vx = F[365] | 0,
        lon = F[364] | 0;
      gl.uniform1i(U.uVx, vx);
      gl.uniform1i(U.uVLn, vx ? ln : 0);
      gl.uniform1i(U.uVLon, vx ? lon : 0);
      if (vx && ln) {
        gl.uniform4fv(U.uVLp, F.subarray(80, 80 + ln * 4));
        gl.uniform4fv(U.uVLc, F.subarray(144, 144 + ln * 4));
        gl.uniform4fv(U.uVLd, F.subarray(208, 208 + ln * 4));
      }
      if (vx && lon) {
        gl.uniform4fv(U.uVLo, F.subarray(384, 384 + lon * 4));
        gl.uniform4fv(U.uVLoC, F.subarray(448, 448 + lon * 4));
      }
      gl.uniform3f(U.uMk, F[372], F[373], F[374]);
      gl.uniform3f(U.uMg, F[375], F[376], F[377]);
      gl.uniform4f(U.uMt, 0, 0, 0, 0);
      gl.uniform4f(U.uCp, F[368], F[369], F[370], F[371]);
    }
    gl.uniform1f(U.uPbV, 0);
    gl.uniform1f(U.uHdr, hd.on ? 1 : 0);
    {
      const lon = F[364] | 0;
      gl.uniform1i(U.uLon, lon);
      if (lon) {
        gl.uniform4fv(U.uLo, F.subarray(384, 384 + lon * 4));
        gl.uniform4fv(U.uLoC, F.subarray(448, 448 + lon * 4));
      }
    }
    let pbB = 0,
      enB = -2;
    gl.uniform1i(U.uEnv, 0);
    const mirP = F[366] > 0.5,
      frontA = mirP ? gl.CW : gl.CCW,
      frontB = mirP ? gl.CCW : gl.CW,
      scOn = !sp && F[378] > 0.5;
    if (scOn) {
      gl.enable(gl.SCISSOR_TEST);
      gl.scissor(F[379], F[380], F[381], F[382]);
    }
    gl.enable(gl.DEPTH_TEST);
    gl.depthFunc(gl.LEQUAL);
    gl.depthMask(true);
    if (!pre && dp !== 2) gl.clear(gl.DEPTH_BUFFER_BIT);
    gl.disable(gl.POLYGON_OFFSET_FILL);
    if (dp === 1 && !sp) {
      gl.enable(gl.POLYGON_OFFSET_FILL);
      gl.polygonOffset(1, 2);
    } // 먼저 까는 깊이는 살짝 뒤로 (묶는 방법이 달라도 본 그리기가 지워지지 않게)
    for (let l = 0; l < 4; l++) gl.enableVertexAttribArray(l);
    let tdB = null,
      tdAny = false;
    gl.uniform1i(U.uTdN, 0);
    let mtB = 0,
      bound = -1,
      cull = -1,
      bB = null,
      tmB = -1,
      mdB = -1,
      gnB = -1,
      dfB = -99,
      skyB = -1,
      smB = -1; // (0.10.1) 앞 항목과 같은 것은 다시 보내지 않음 (C 쪽에서 버퍼 · 텍스쳐끼리 정렬)
    const colB = [-1, -1, -1, -1],
      glB = [-1, -1, -1],
      uvB = [-9, -9, -9, -9],
      same = (a, o, k) => {
        for (let q = 0; q < a.length; q++)
          if (a[q] !== I[o + q]) {
            for (let r = 0; r < a.length; r++) a[r] = I[o + r];
            return false;
          }
        return true;
      };
    // 인스턴싱: 같은 버퍼 · 텍스쳐 · 잘라내기 · 부드럽게 · 거울인 붙박이 모델이 이어지면 (디더 · 반투명 아님) 한 번에 — render.c glDrawRet 과 같음
    const grp = new Int32Array(n),
      gof = new Int32Array(n);
    let nIB = 0;
    for (let i = 0; i < n;) {
      const o = i * RIF;
      let j = i + 1;
      if (I[o + 63] > 0) {
      } else if ((sp || dp) && (I[o + 8] | 0) === 1 && I[o + 35] === 0 && !I[o + 32])
        while (j < n) {
          const q = j * RIF;
          if (
            (I[q + 8] | 0) !== 1 ||
            I[q + 63] > 0 ||
            I[q + 32] ||
            I[q] !== I[o] ||
            I[q + 34] !== I[o + 34] ||
            I[q + 35] !== 0
          )
            break;
          j++;
        }
      else if ((I[o + 8] | 0) === 1 && I[o + 35] === 0 && I[o + 6] >= 0.999 && I[o + 39] === 0)
        while (j < n) {
          const q = j * RIF;
          let pb = true;
          for (let r = 50; r < 62; r++)
            if (I[q + r] !== I[o + r]) {
              pb = false;
              break;
            }
          if (!pb) break;
          if (
            (I[q + 8] | 0) !== 1 ||
            I[q + 63] > 0 ||
            I[q + 39] !== 0 ||
            I[q] !== I[o] ||
            I[q + 2] !== I[o + 2] ||
            I[q + 32] !== I[o + 32] ||
            I[q + 33] !== I[o + 33] ||
            I[q + 34] !== I[o + 34] ||
            I[q + 35] !== 0 ||
            I[q + 6] < 0.999
          )
            break;
          j++;
        }
      if (j - i < 2) {
        grp[i] = 1;
        i++;
        continue;
      }
      grp[i] = j - i;
      gof[i] = nIB;
      nIB += j - i;
      i = j;
    }
    if (nIB) {
      if (!g3.ib || g3.ib.length < nIB * 27) g3.ib = new Float32Array(nIB * 27 * 2 + 1024);
      const B = g3.ib;
      let k = 0;
      for (let i = 0; i < n; i++) {
        if (grp[i] < 2) continue;
        for (let m = i; m < i + grp[i]; m++) {
          const o = m * RIF;
          B.set(I.subarray(o + 9, o + 24), k);
          B.set(I.subarray(o + 3, o + 7), k + 15);
          B.set(I.subarray(o + 24, o + 28), k + 19);
          B.set(I.subarray(o + 28, o + 32), k + 23);
          k += 27;
        }
      }
      if (!g3.ins) g3.ins = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, g3.ins);
      gl.bufferData(gl.ARRAY_BUFFER, B.subarray(0, nIB * 27), gl.STREAM_DRAW);
      bB = null;
    }
    for (let i = 0; i < n; i++) {
      const gn = grp[i];
      if (!gn) continue;
      const o = i * RIF,
        b = g3.rb[I[o] | 0];
      if (!b) continue;
      const cnt = I[o + 1] | 0,
        tid = I[o + 2] | 0,
        t = tid > 0 ? texs[tid] : null,
        md = I[o + 8] | 0;
      if (b !== bB) {
        gl.bindBuffer(gl.ARRAY_BUFFER, b);
        bB = b;
        gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 28, 0);
        gl.vertexAttribPointer(1, 4, gl.UNSIGNED_BYTE, true, 28, 12);
        gl.vertexAttribPointer(2, 2, gl.FLOAT, false, 28, 16);
        gl.vertexAttribPointer(3, 4, gl.UNSIGNED_BYTE, true, 28, 24);
      }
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
      {
        const tm = t ? (I[o + 32] ? 2 : 1) : 0;
        if (tm !== tmB) {
          gl.uniform1i(U.uTex, tm);
          tmB = tm;
        }
      }
      {
        const T = !sp && md === 0 && t && I[o + 40] > 0 ? g3.td[I[o + 40] | 0] : null; // (0.10.2) 가까운 땅 직접 칠하기
        if (T !== tdB) {
          gl.uniform1i(U.uTdN, T ? 1 : 0);
          if (T) {
            for (let q = 0; q < 10; q++) {
              gl.activeTexture(gl.TEXTURE0 + TDU[q]);
              gl.bindTexture(gl.TEXTURE_2D, (q < 8 ? T.L[q] : T.W[q - 8]) || null);
            }
            gl.activeTexture(gl.TEXTURE0);
            bound = -1;
            tdAny = true;
            gl.uniform4f(U.uTdO, T.P[0], T.P[1], T.P[2], T.P[3]);
            gl.uniform4f(U.uTdH, T.P[4], T.P[5], T.P[6], 0);
            gl.uniform4fv(U.uTdT, T.P.subarray(8, 40));
          }
          tdB = T;
        }
        if (T) gl.uniform1f(U.uTdB, I[o + 41]);
      }
      if (!sp && (I[o + 50] > 0 || pbB)) {
        const on = I[o + 50] > 0 ? 1 : 0; // 현실적인 재질: 값 + 그림 3 장 (땅 겹 그림 자리)
        if (on !== pbB) {
          gl.uniform1f(U.uPbV, on);
          pbB = on;
        }
        if (on) {
          const en = (I[o + 61] | 0) - 1;
          if (en !== enB) {
            enB = en;
            g3EnvU(U, en);
          }
        }
        if (on) {
          gl.uniform4f(U.uPb, 1, I[o + 51], I[o + 52], I[o + 53]);
          gl.uniform4f(U.uPe, I[o + 54], I[o + 55], I[o + 56], I[o + 57]);
          for (let q = 0; q < 3; q++) {
            const id = I[o + 58 + q] | 0,
              tx = id > 0 ? texs[id] : null;
            if (!tx) continue;
            gl.activeTexture(gl.TEXTURE0 + TDU[q]);
            gl.bindTexture(gl.TEXTURE_2D, tx);
            tdB = null;
            tdAny = true;
            const ti = g3.ti[id] || (g3.ti[id] = { w: 1, h: 1, mip: false, lin: false });
            if (!ti.mip) {
              gl.generateMipmap(gl.TEXTURE_2D);
              gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
              if (g3.an > 0) gl.texParameterf(gl.TEXTURE_2D, 0x84fe, g3.an);
              ti.mip = true;
            }
          }
          gl.activeTexture(gl.TEXTURE0);
        }
      }
      if (!same(colB, o + 3)) gl.uniform4f(U.uCol, I[o + 3], I[o + 4], I[o + 5], I[o + 6]);
      if (I[o + 7] !== gnB) {
        gnB = I[o + 7];
        gl.uniform1f(U.uGn, gnB);
      }
      {
        const mv = gn >= 2 ? 3 : I[o + 63] > 0 ? 5 : md;
        if (mv !== mdB) {
          mdB = mv;
          gl.uniform1i(U.uMd, mv);
        }
      }
      if (I[o + 35] !== dfB) {
        dfB = I[o + 35];
        gl.uniform1f(U.uDf, dfB);
      }
      if (md && I[o + 33] !== smB) {
        smB = I[o + 33];
        gl.uniform1f(U.uSm, smB);
      }
      if (md && gn < 2) {
        gl.uniformMatrix3fv(U.uM, false, I.subarray(o + 9, o + 18));
        gl.uniform3f(U.uMs, I[o + 18], I[o + 19], I[o + 20]);
        gl.uniform3f(U.uMp, I[o + 21], I[o + 22], I[o + 23]);
        if (!same(glB, o + 24)) gl.uniform3f(U.uGl, I[o + 24], I[o + 25], I[o + 26]);
        if (I[o + 27] !== skyB) {
          skyB = I[o + 27];
          gl.uniform1f(U.uSky, skyB);
        }
        if (!same(uvB, o + 28)) gl.uniform4f(U.uUv, I[o + 28], I[o + 29], I[o + 30], I[o + 31]);
        if (I[o + 33] !== smB) {
          smB = I[o + 33];
          gl.uniform1f(U.uSm, smB);
        }
      }
      const c = md === 1 ? 1 + (I[o + 34] | 0) : 0;
      if (c !== cull) {
        if (!c) gl.disable(gl.CULL_FACE);
        else {
          gl.enable(gl.CULL_FACE);
          gl.cullFace(gl.BACK);
          gl.frontFace(c === 1 ? frontA : frontB);
        }
        cull = c;
      }
      {
        const mt = I[o + 39];
        if (mt !== mtB || mt > 0) {
          mtB = mt;
          gl.uniform4f(U.uMt, I[o + 36], I[o + 37], I[o + 38], mt);
        }
      }
      const fade = I[o + 6] < 0.999; // (0.10.1) 지형 텍스쳐 바뀜: 옛 그림 위에 새 그림을 겹쳐 서서히
      if (fade) {
        gl.enable(gl.BLEND);
        gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
        gl.depthMask(false);
      }
      if (md === 4 && g3.impb) {
        // (0.10.1) 먼 나무 한 번에: iP (8) · iS (7) 만 · 두 번 (가까운 칸 · 이웃 칸 디더)
        gl.bindBuffer(gl.ARRAY_BUFFER, g3.impb);
        bB = null;
        const io = I[o + 12] | 0,
          ni = I[o + 13] | 0;
        gl.enableVertexAttribArray(8);
        gl.vertexAttribPointer(8, 3, gl.FLOAT, false, 24, io * 24);
        gl.vertexAttribDivisor(8, 1);
        gl.enableVertexAttribArray(7);
        gl.vertexAttribPointer(7, 3, gl.FLOAT, false, 24, io * 24 + 12);
        gl.vertexAttribDivisor(7, 1);
        gl.bindBuffer(gl.ARRAY_BUFFER, b);
        gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 28, 0);
        gl.vertexAttribPointer(1, 4, gl.UNSIGNED_BYTE, true, 28, 12);
        gl.vertexAttribPointer(2, 2, gl.FLOAT, false, 28, 16);
        gl.vertexAttribPointer(3, 4, gl.UNSIGNED_BYTE, true, 28, 24);
        bB = b;
        if (dfB !== 0) {
          dfB = 0;
          gl.uniform1f(U.uDf, 0);
        }
        for (let ps = 0; ps < 2; ps++) {
          gl.uniform4f(U.uIm, I[o + 9], I[o + 10], I[o + 11], ps);
          gl.drawArraysInstanced(gl.TRIANGLES, 0, cnt, ni);
        }
        gl.vertexAttribDivisor(8, 0);
        gl.disableVertexAttribArray(8);
        gl.vertexAttribDivisor(7, 0);
        gl.disableVertexAttribArray(7);
        continue;
      }
      if (gn >= 2) {
        const SZ = [3, 3, 3, 3, 3, 4, 4, 4],
          OF = [0, 3, 6, 9, 12, 15, 19, 23];
        gl.bindBuffer(gl.ARRAY_BUFFER, g3.ins);
        bB = null;
        for (let q = 0; q < 8; q++) {
          gl.enableVertexAttribArray(4 + q);
          gl.vertexAttribPointer(4 + q, SZ[q], gl.FLOAT, false, 108, (gof[i] * 27 + OF[q]) * 4);
          gl.vertexAttribDivisor(4 + q, 1);
        }
        gl.drawArraysInstanced(gl.TRIANGLES, 0, cnt, gn);
        for (let q = 0; q < 8; q++) {
          gl.vertexAttribDivisor(4 + q, 0);
          gl.disableVertexAttribArray(4 + q);
        }
      } else if (I[o + 63] > 0) {
        const sb = g3.rb[I[o + 63] | 0];
        if (sb && g3.palH) {
          gl.uniform2f(U.uPl, I[o + 42], g3.palH);
          gl.bindBuffer(gl.ARRAY_BUFFER, sb);
          bB = null;
          gl.enableVertexAttribArray(9);
          gl.vertexAttribPointer(9, 4, gl.UNSIGNED_SHORT, false, 28, 0);
          gl.enableVertexAttribArray(11);
          gl.vertexAttribPointer(11, 4, gl.UNSIGNED_BYTE, true, 28, 8);
          gl.drawArrays(gl.TRIANGLES, 0, cnt);
          gl.disableVertexAttribArray(9);
          gl.disableVertexAttribArray(11);
        }
      } else gl.drawArrays(gl.TRIANGLES, 0, cnt);
      if (fade) gl.depthMask(true);
    }
    if (tdAny) {
      for (const u of TDU) {
        gl.activeTexture(gl.TEXTURE0 + u);
        gl.bindTexture(gl.TEXTURE_2D, null);
      }
      gl.activeTexture(gl.TEXTURE0);
    }
    gl.uniform1i(U.uTdN, 0);
    gl.disable(gl.CULL_FACE);
    gl.frontFace(gl.CCW);
    gl.uniform1i(U.uMd, 0);
    gl.uniform1f(U.uDf, 0);
    gl.uniform4f(U.uCp, 0, 0, 0, -1e30);
    gl.uniform1i(U.uVx, 0);
    gl.uniform1f(U.uPbV, 0);
    if (scOn) gl.disable(gl.SCISSOR_TEST);
    if (shOn) {
      gl.activeTexture(gl.TEXTURE9);
      gl.bindTexture(gl.TEXTURE_2D, null);
      gl.activeTexture(gl.TEXTURE0);
      gl.uniform1i(U.uShOn, 0);
      gl.uniform1i(U.uLsN, 0);
    }
    gl.disable(gl.DEPTH_TEST);
    gl.bindVertexArray(null);
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.useProgram(prog);
    gl.viewport(0, 0, W, H);
  }
