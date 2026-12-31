  function sbCapV(Y, YP, yo, mv, v0, vb, h) {
    // 밀린 입자: mv 방향 빠르기를 (몸에 대해) 다가오던 만큼까지만
    const L = Math.hypot(mv[0], mv[1], mv[2]);
    if (L < 1e-12) return;
    const m = [mv[0] / L, mv[1] / L, mv[2] / L];
    let vin = 0,
      vo = 0;
    for (let a = 0; a < 3; a++) {
      vin += (v0[a] - vb[a]) * m[a];
      vo += ((Y[yo + a] - YP[yo + a]) / h - vb[a]) * m[a];
    }
    const cap = Math.max(Math.max(0, -vin), Math.min(L / h, 0.5));
    if (vo > cap) for (let a = 0; a < 3; a++) YP[yo + a] += m[a] * (vo - cap) * h;
  }
  function sbVisc(e, p, ib, bv, h) {
    // 점성: 박힌 단단한 몸의 속도를 둘레 마디 속도 쪽으로 (반대 충격은 마디에)
    if (ib <= 0 || e.im <= 0 || e.mu <= 0 || e.split || e.nl < 1) return;
    const l = mvRT(e.R, [p[0] - e.c[0], p[1] - e.c[1], p[2] - e.c[2]]);
    for (let a = 0; a < 3; a++) if (Math.abs(l[a]) > e.hn[a]) return;
    const s2 = sbCell8(e, l, false, SE_W, SE_ID, SE_T),
      vl = [0, 0, 0];
    for (let k = 0; k < 8; k++)
      for (let a = 0; a < 3; a++) vl[a] += (SE_W[k] * (e.x[SE_ID[k] * 3 + a] - e.xp[SE_ID[k] * 3 + a])) / h;
    const W = ib + e.im * s2,
      kk = 1 - Math.exp(-50 * e.mu * h);
    if (W <= 0) return;
    for (let a = 0; a < 3; a++) {
      const J = ((vl[a] - bv[a]) * kk) / W;
      bv[a] += J * ib;
      for (let k = 0; k < 8; k++) if (SE_W[k] > 0) e.xp[SE_ID[k] * 3 + a] += J * e.im * SE_W[k] * h;
    }
  }
  function sbRestit(b, h) {
    // 반발계수 (단단한 몸과 부딪힐 때) + 몸 전체 마찰
    if (b.rc > 0) {
      const L = Math.hypot(b.rn[0], b.rn[1], b.rn[2]),
        r = objects.get(b.rIdNow);
      if (L > 1e-9 && r && r.m3) {
        const N = [b.rn[0] / L, b.rn[1] / L, b.rn[2] / L],
          vm = [0, 0, 0],
          rv = bodyV(r);
        for (let p = 0; p < b.np; p++) for (let a = 0; a < 3; a++) vm[a] += b.v[p * 3 + a] / b.np;
        let vr = 0;
        for (let a = 0; a < 3; a++) vr += (vm[a] - rv[a]) * N[a];
        if (N[1] > 0 && b.im > 0 && b.mu > 0) {
          const mu = Math.sqrt(b.mu * (r.m3.bfricSet ? r.m3.bfric : 0.5)),
            t = [0, 0, 0];
          let tl = 0;
          for (let a = 0; a < 3; a++) {
            t[a] = vm[a] - rv[a] - vr * N[a];
            tl += t[a] * t[a];
          }
          tl = Math.sqrt(tl);
          if (tl > 1e-9) {
            const dv = Math.min(tl, mu * BOX_G * Math.abs(boxGrav) * N[1] * h),
              ir = sbOf(r) ? 0 : bodyInvM(r),
              Ms = b.np / b.im;
            for (let p = 0; p < b.np; p++) for (let a = 0; a < 3; a++) b.v[p * 3 + a] -= (t[a] / tl) * dv;
            for (let a = 0; a < 3; a++) {
              b.vc[a] -= (t[a] / tl) * dv;
              rv[a] += (t[a] / tl) * dv * Ms * ir;
            }
          }
        }
        if (b.rId !== b.rIdNow || b.rt > 0.1) b.vin = 0;
        if (vr < 0 && -vr > b.vin) {
          b.vin = -vr;
          b.rN = N;
        }
        if (b.vin <= 0) b.rN = N;
        b.rId = b.rIdNow;
      }
      b.rt = 0;
      b.rn = [0, 0, 0];
      b.rc = 0;
    } else b.rt += h;
    if (b.vin <= 0 || b.rt > 0.1 || !b.rId) return;
    const r = objects.get(b.rId);
    if (!r || !r.m3 || !live(r)) {
      b.vin = 0;
      return;
    }
    const vm = [0, 0, 0],
      rv = bodyV(r);
    for (let p = 0; p < b.np; p++) for (let a = 0; a < 3; a++) vm[a] += b.v[p * 3 + a] / b.np;
    let vr = 0;
    for (let a = 0; a < 3; a++) vr += (vm[a] - rv[a]) * b.rN[a];
    const lim = b.re * b.vin;
    if (vr <= lim) return;
    const is = b.im > 0 ? b.im / b.np : 0,
      ir = sbOf(r) ? 0 : bodyInvM(r),
      w = is + ir;
    if (w <= 0) return;
    const dv = vr - lim,
      ds = (dv * is) / w,
      dr = (dv * ir) / w;
    for (let p = 0; p < b.np; p++) for (let a = 0; a < 3; a++) b.v[p * 3 + a] -= ds * b.rN[a];
    for (let a = 0; a < 3; a++) {
      b.vc[a] -= ds * b.rN[a];
      rv[a] += dr * b.rN[a];
    }
  }
  function wakSub(B, h) {
    const g = BOX_G * boxGrav,
      nb = B.length;
    // 1. 미리 움직임
    for (let i = 0; i < nb; i++) {
      const b = sbOf(B[i]);
      if (!b) continue;
      const gr = B[i].m3.bgrav && b.im > 0,
        X = b.x,
        V = b.v,
        XP = b.xp,
        mv = b.im > 0;
      sbLife(b, B[i].soft, h);
      for (let p = 0; p < b.np * 3; p += 3) {
        if (b.gone[p / 3]) {
          XP[p] = X[p];
          XP[p + 1] = X[p + 1];
          XP[p + 2] = X[p + 2];
          continue;
        }
        if (gr) V[p + 1] -= g * h;
        for (let a = 0; a < 3; a++) {
          XP[p + a] = X[p + a];
          if (mv) X[p + a] += V[p + a] * h;
        }
      }
    }
    for (const M of MBS) {
      const X = M.x,
        V = M.v,
        XP = M.xp;
      for (let p = 0; p < M.np; p++) {
        if (M.pin[p]) continue;
        const q = p * 3;
        V[q + 1] -= g * h;
        for (let a = 0; a < 3; a++) {
          XP[q + a] = X[q + a];
          X[q + a] += V[q + a] * h;
        }
      }
    }
    for (let i = 0; i < nb; i++) {
      const b = sbOf(B[i]);
      if (b && B[i].soft.el < 1 && b.im > 0) sbCellVol(b, B[i].soft);
    } // 1b. 소성 몸 칸 부피
    // 2. 모양 맞추기
    for (let i = 0; i < nb; i++) {
      const b = sbOf(B[i]);
      if (!b) continue;
      const s = B[i].soft,
        X = b.x,
        Rr = b.r;
      const f = 0.8 + 7.2 * s.k,
        om = 2 * Math.PI * f;
      let al = om * h * om * h;
      if (al > 1) al = 1;
      if (b.im <= 0) al = 1;
      const beta = 0.45 * (1 - s.k);
      if (b.split) {
        const K = b.ncomp,
          A = new Float64Array(9 * K),
          kc = b.kc,
          krc = b.krc,
          kn = b.kn,
          comp = b.comp;
        kc.fill(0);
        for (let p = 0; p < b.np; p++) {
          const c = comp[p];
          for (let a = 0; a < 3; a++) kc[c * 3 + a] += X[p * 3 + a] / kn[c];
        }
        for (let p = 0; p < b.np; p++) {
          const c = comp[p];
          for (let a = 0; a < 3; a++) {
            const d = X[p * 3 + a] - kc[c * 3 + a];
            for (let e = 0; e < 3; e++) A[c * 9 + a * 3 + e] += d * (Rr[p * 3 + e] - krc[c * 3 + e]);
          }
        }
        for (let c = 0; c < K; c++) {
          const ro = c * 9,
            R = b.kR,
            G = b.kG;
          if (kn[c] < 2) {
            for (let q = 0; q < 9; q++) R[ro + q] = G[ro + q] = q % 4 === 0 ? 1 : 0;
            continue;
          }
          polarQ(A, ro, b.kq, c * 4);
          q2m(b.kq.subarray(c * 4, c * 4 + 4), W_T);
          for (let q = 0; q < 9; q++) R[ro + q] = G[ro + q] = W_T[q];
          if (beta > 0 && kn[c] >= 4) {
            const AI = b.kAI,
              T = W_T;
            for (let a = 0; a < 3; a++)
              for (let e = 0; e < 3; e++)
                T[a * 3 + e] =
                  A[ro + a * 3] * AI[ro + e] + A[ro + a * 3 + 1] * AI[ro + 3 + e] + A[ro + a * 3 + 2] * AI[ro + 6 + e];
            const dt = det3(T);
            if (dt > 1e-6) {
              const k = 1 / Math.cbrt(dt);
              for (let q = 0; q < 9; q++) G[ro + q] = beta * T[q] * k + (1 - beta) * R[ro + q];
            }
          }
        }
        for (let p = 0; p < b.np; p++) {
          const c = comp[p];
          for (let a = 0; a < 3; a++) W_RL[a] = Rr[p * 3 + a] - krc[c * 3 + a];
          mR(b.kG, c * 9, W_RL, 0, W_GP, 0);
          for (let a = 0; a < 3; a++) X[p * 3 + a] += (kc[c * 3 + a] + W_GP[a] - X[p * 3 + a]) * al;
        }
        {
          const gg = b.big;
          for (let q = 0; q < 9; q++) {
            b.R[q] = b.kR[gg * 9 + q];
            b.G[q] = b.kG[gg * 9 + q];
          }
          mR(b.R, 0, krc, gg * 3, W_GP, 0);
          for (let a = 0; a < 3; a++) b.c[a] = kc[gg * 3 + a] - W_GP[a];
          m2q(b.R, b.q);
        }
        b.om = om;
        continue;
      }
      const c = [0, 0, 0];
      for (let p = 0; p < b.np; p++) for (let a = 0; a < 3; a++) c[a] += X[p * 3 + a] / b.np;
      const A = W_A;
      A.fill(0);
      for (let p = 0; p < b.np; p++) {
        for (let a = 0; a < 3; a++) {
          const d = X[p * 3 + a] - c[a];
          for (let e = 0; e < 3; e++) A[a * 3 + e] += d * Rr[p * 3 + e];
        }
      }
      polarQ(A, 0, b.q, 0);
      q2m(b.q, b.R);
      b.c = c;
      const G = b.G;
      G.set(b.R);
      if (beta > 0) {
        const T = W_T;
        for (let a = 0; a < 3; a++)
          for (let e = 0; e < 3; e++)
            T[a * 3 + e] = A[a * 3] * b.AqqI[e] + A[a * 3 + 1] * b.AqqI[3 + e] + A[a * 3 + 2] * b.AqqI[6 + e];
        const dt = det3(T);
        if (dt > 1e-6) {
          const k = 1 / Math.cbrt(dt);
          for (let q = 0; q < 9; q++) G[q] = beta * T[q] * k + (1 - beta) * b.R[q];
        }
      }
      for (let p = 0; p < b.np; p++) {
        mR(G, 0, Rr, p * 3, W_GP, 0);
        for (let a = 0; a < 3; a++) X[p * 3 + a] += (c[a] + W_GP[a] - X[p * 3 + a]) * al;
      }
      b.om = om;
    }
    // 3. 고무막 길이 묶음 (XPBD)
    for (const M of MBS) {
      if (M.inv) continue; // 불변 강체 = 모든 마디 고정
      const at = M.alpha / (h * h),
        X = M.x;
      for (let q = 0; q < M.nc; q++) {
        if (!M.ok[q]) continue;
        const i = M.cs[q * 2],
          j = M.cs[q * 2 + 1],
          wi = M.pin[i] ? 0 : M.im,
          wj = M.pin[j] ? 0 : M.im,
          w = wi + wj;
        if (w <= 0) continue;
        const a = i * 3,
          bq = j * 3,
          d0 = X[bq] - X[a],
          d1 = X[bq + 1] - X[a + 1],
          d2 = X[bq + 2] - X[a + 2],
          L = Math.sqrt(d0 * d0 + d1 * d1 + d2 * d2);
        if (L < 1e-12) continue;
        if (M.rup && L > (M.lim * M.cl[q]) / 0.985) {
          M.ok[q] = 0;
          M.torn++;
          M.tdirty = 1;
          continue;
        }
        const dl = -(L - M.cl[q]) / (w + at) / L;
        if (M.rup && L > M.cl[q]) {
          const F = (L - M.cl[q]) / (w + at) / (h * h);
          let lv = M.selfRes;
          if (M.vul[i] > 0 && (lv <= 0 || M.vul[i] < lv)) lv = M.vul[i];
          if (M.vul[j] > 0 && (lv <= 0 || M.vul[j] < lv)) lv = M.vul[j];
          if (lv > 0 && F > lv) {
            M.ok[q] = 0;
            M.torn++;
            M.tdirty = 1;
            continue;
          }
        }
        X[a] -= d0 * dl * wi;
        X[a + 1] -= d1 * dl * wi;
        X[a + 2] -= d2 * dl * wi;
        X[bq] += d0 * dl * wj;
        X[bq + 1] += d1 * dl * wj;
        X[bq + 2] += d2 * dl * wj;
      }
    }
    // 4. 부딪힘 (먼저 감싸는 공끼리 멀면 건너뜀)
    bcFill(B);
    if (nb > wkNear.length) wkNear = new Int32Array(nb * 2);
    const near = wkNear;
    for (let i = 0; i < nb; i++) {
      const b = sbOf(B[i]);
      if (!b) continue;
      const oi = B[i],
        si = oi.soft,
        X = b.x,
        XP = b.xp;
      const bc = [0, 0, 0],
        bvc = [0, 0, 0];
      let nlive = 0;
      for (let p = 0; p < b.np; p++)
        if (!sbNC(b, si, p)) {
          nlive++;
          for (let a = 0; a < 3; a++) {
            bc[a] += X[p * 3 + a];
            bvc[a] += (X[p * 3 + a] - XP[p * 3 + a]) / h;
          }
        }
      if (nlive)
        for (let a = 0; a < 3; a++) {
          bc[a] /= nlive;
          bvc[a] /= nlive;
        }
      else continue;
      b.nl = si.ball ? 0 : si.n;
      b.nla = si.na.slice();
      b.hn = [0, 0, 0];
      if (!si.ball)
        for (let p = 0; p < b.np; p++)
          for (let a = 0; a < 3; a++) b.hn[a] = Math.max(b.hn[a], Math.abs(b.r[p * 3 + a]));
      let br = b.rad * 1.8 + b.pr,
        nn = 0;
      if (b.split) {
        let r2 = 0;
        for (let p = 0; p < b.np; p++) {
          if (sbNC(b, si, p)) continue;
          const d0 = X[p * 3] - bc[0],
            d1 = X[p * 3 + 1] - bc[1],
            d2 = X[p * 3 + 2] - bc[2];
          r2 = Math.max(r2, d0 * d0 + d1 * d1 + d2 * d2);
        }
        br = Math.sqrt(r2) + 2 * b.pr;
      }
      for (let j = 0; j < nb; j++) {
        const k = BCC[j];
        if (j === i || k.skip) continue;
        const d0 = k.c[0] - bc[0],
          d1 = k.c[1] - bc[1],
          d2 = k.c[2] - bc[2],
          rr = br + k.rad;
        if (d0 * d0 + d1 * d1 + d2 * d2 < rr * rr) near[nn++] = j;
      }
      let nm = 0;
      for (const M of MBS) {
        if (
          bc[0] + br < M.x0 - M.dx ||
          bc[0] - br > M.x0 + M.w + M.dx ||
          bc[2] + br < M.z0 - M.dz ||
          bc[2] - br > M.z0 + M.d + M.dz ||
          bc[1] - br > M.y0 + 0.5 * Math.max(M.w, M.d)
        )
          continue;
        nm++;
      }
      for (let q = 0; q < nn; q++) {
        // 틈이 넓은 상자: 단단한 공을 몸 틀의 상자 겉과
        const k = BCC[near[q]];
        if (!k.ball) continue;
        const rin = k.rad,
          mv = [0, 0, 0],
          bv = bodyV(k.o);
        sbVisc(b, k.c, k.im, bv, h);
        if (!sbEmbOk(b, rin)) continue;
        const ib = k.im;
        if (!sbEmb(b, k.c, 0, rin, ib, mv, bv, h)) continue;
        const fr = SE_FR;
        if (ib > 0) {
          const L = Math.hypot(mv[0], mv[1], mv[2]);
          if (L > 1e-12) {
            const m = [mv[0] / L, mv[1] / L, mv[2] / L],
              ap = -((bv[0] - bvc[0]) * m[0] + (bv[1] - bvc[1]) * m[1] + (bv[2] - bvc[2]) * m[2]);
            if (ap > 0) for (let a = 0; a < 3; a++) bv[a] += m[a] * ap * fr;
          }
          for (let a = 0; a < 3; a++) k.c[a] += mv[a];
          bodyMove(k.o, mv);
        }
        b.hit = 1;
        b.hitId = k.o.id;
        k.o.m3.bcolN = boxN;
        k.o.m3.bcolWith = oi.id;
      }
      for (let j = 0; j < nb; j++) {
        // 틈이 넓은 상자: 다른 말랑한 몸의 겉 입자를 몸 틀의 상자 겉과
        const e = sbOf(B[j]);
        if (!e || j === i || !sbEmbOk(b, e.split ? e.pr : e.rad)) continue;
        {
          const d0 = bc[0] - e.c[0],
            d1 = bc[1] - e.c[1],
            d2 = bc[2] - e.c[2],
            R2 = br + (e.split ? 1e30 : e.rad * 1.6 + e.pr);
          if (d0 * d0 + d1 * d1 + d2 * d2 > R2 * R2) continue;
        }
        for (let q = 0; q < e.np; q++) {
          if (!e.surf[q] || sbNC(e, B[j].soft, q)) continue;
          const mv = [0, 0, 0],
            yo = q * 3,
            yv = [(e.x[yo] - e.xp[yo]) / h, (e.x[yo + 1] - e.xp[yo + 1]) / h, (e.x[yo + 2] - e.xp[yo + 2]) / h];
          if (sbEmb(b, e.x, yo, e.pr, e.im, mv, yv, h)) {
            for (let a = 0; a < 3; a++) e.x[yo + a] += mv[a];
            sbCapV(e.x, e.xp, yo, mv, yv, bvc, h);
            b.hit = e.hit = 1;
            b.hitId = B[j].id;
            e.hitId = oi.id;
          }
        }
      }
      for (let p = 0; p < b.np; p++) {
        if (sbNC(b, si, p)) continue;
        const xo = p * 3;
        for (let q = 0; q < nn; q++) {
          // 단단한 몸은 안쪽 입자와도 (실행기와 같음 — 겉만 보면 펴진 점토의 안쪽 입자가 몸 안으로 들어가 용수철이 터짐)
          const k = BCC[near[q]],
            oj = k.o;
          if (!pbHitC(k, X, xo, b.pr)) continue;
          const mu = Math.sqrt(b.mu * (oj.m3.bfricSet ? oj.m3.bfric : 0.5));
          const bw = bodyV(oj);
          let ipp = b.im,
            vcap = -1;
          const ap = -((bvc[0] - bw[0]) * PB_N[0] + (bvc[1] - bw[1]) * PB_N[1] + (bvc[2] - bw[2]) * PB_N[2]); // 덩어리 전체가 다가오는 빠르기
          if (b.lk[p] && PB_N[1] < -0.5 && ap < 1) {
            ipp = b.im / (b.split ? b.kn[b.comp[p]] : b.np);
            vcap = (ap > 0 ? ap : 0) + 2 * BOX_G * Math.abs(boxGrav) * h;
          } // 압축 한계 마디는 위에 얹힌 몸을 천천히 받칠 때만 덩어리로 · 몸 속도는 다가오던 만큼 + 중력 두 걸음까지 (운동량이 생기지 않게)
          pbPush(X, xo, XP, ipp, k, PB_N, PB_DEP, h, mu, vcap);
          b.hit = 1;
          b.hitId = oj.id;
          for (let a = 0; a < 3; a++) b.rn[a] += PB_N[a];
          b.rc++;
          b.rIdNow = oj.id;
          b.re = Math.max(oi.m3.be || 0, oj.m3.be || 0);
          oj.m3.bcolN = boxN;
          oj.m3.bcolWith = oi.id;
        }
        if (!b.surf[p]) continue; // 고무막 · 말랑한 몸끼리는 겉 입자만
        if (nm)
          for (const M of MBS) {
            const rr = b.pr + M.pr;
            mbRange(M, X[xo], X[xo + 1], X[xo + 2], rr);
            const i1 = MBR[1],
              j1 = MBR[3];
            for (let jj = MBR[2]; jj <= j1; jj++)
              for (let ii = MBR[0]; ii <= i1; ii++) {
                const q = ii + jj * (M.nx + 1);
                if (ppHit(X, xo, b.im, M.x, q * 3, M.pin[q] ? 0 : M.im, rr)) {
                  b.hit = 1;
                  b.hitId = M.id;
                }
              }
          }
        for (let j = i + 1; j < nb; j++) {
          const e = sbOf(B[j]);
          if (!e) continue;
          const rr = b.pr + e.pr,
            rad = e.split ? 1e30 : e.rad * 1.6 + rr;
          {
            const d0 = bc[0] - e.c[0],
              d1 = bc[1] - e.c[1],
              d2 = bc[2] - e.c[2],
              R2 = br + rad;
            if (d0 * d0 + d1 * d1 + d2 * d2 > R2 * R2) continue;
          }
          {
            const d0 = X[xo] - e.c[0],
              d1 = X[xo + 1] - e.c[1],
              d2 = X[xo + 2] - e.c[2];
            if (d0 * d0 + d1 * d1 + d2 * d2 > rad * rad) continue;
          }
          for (let q = 0; q < e.np; q++)
            if (e.surf[q] && !sbNC(e, B[j].soft, q) && ppHitX(X, XP, xo, b.im, e.x, e.xp, q * 3, e.im, rr, h)) {
              b.hit = e.hit = 1;
              b.hitId = B[j].id;
              e.hitId = oi.id;
            }
        }
      }
      if (b.split && b.ncomp > 1) {
        // 같은 몸의 다른 조각끼리 (겉 입자 · 칸 = 입자 지름 해시)
        let T = 1;
        while (T < b.np * 2) T <<= 1;
        if (T > wkHead.length) wkHead = new Int32Array(T);
        if (b.np > wkNxt.length) wkNxt = new Int32Array(b.np);
        const head = wkHead,
          nxt = wkNxt;
        head.fill(-1, 0, T);
        let rs = 1e30;
        for (let q = 0; q < b.nc; q++) {
          const L2 = b.cl[q * 3] ** 2 + b.cl[q * 3 + 1] ** 2 + b.cl[q * 3 + 2] ** 2;
          if (L2 < rs) rs = L2;
        }
        const rr = Math.min(2 * b.pr, 0.9 * Math.sqrt(rs)),
          cs = rr;
        for (let p = 0; p < b.np; p++) {
          if (!b.surf[p] || sbNC(b, si, p)) continue;
          const hk =
            HK(Math.floor(X[p * 3] / cs), Math.floor(X[p * 3 + 1] / cs), Math.floor(X[p * 3 + 2] / cs)) & (T - 1);
          nxt[p] = head[hk];
          head[hk] = p;
        }
        for (let p = 0; p < b.np; p++) {
          if (!b.surf[p] || sbNC(b, si, p)) continue;
          const c0 = Math.floor(X[p * 3] / cs),
            c1 = Math.floor(X[p * 3 + 1] / cs),
            c2 = Math.floor(X[p * 3 + 2] / cs);
          for (let dz = -1; dz <= 1; dz++)
            for (let dy = -1; dy <= 1; dy++)
              for (let dx = -1; dx <= 1; dx++)
                for (let q = head[HK(c0 + dx, c1 + dy, c2 + dz) & (T - 1)]; q >= 0; q = nxt[q])
                  if (q > p && b.comp[q] !== b.comp[p]) ppHitX(X, XP, p * 3, b.im, X, XP, q * 3, b.im, rr, h);
        }
      }
    }
    for (const M of MBS) {
      for (let j = 0; j < nb; j++) {
        const kc = BCC[j];
        if (kc.skip) continue;
        const m = kc.o.m3,
          c = kc.c,
          rb = kc.rad + M.pr;
        if (c[1] - rb > M.y0 + 0.5 * Math.max(M.w, M.d) || c[1] + rb < M.y0 - 2 * Math.max(M.w, M.d)) continue;
        if (
          c[0] + rb < M.x0 - M.dx ||
          c[0] - rb > M.x0 + M.w + M.dx ||
          c[2] + rb < M.z0 - M.dz ||
          c[2] - rb > M.z0 + M.d + M.dz
        )
          continue;
        mbRange(M, c[0], c[1], c[2], rb);
        const i0 = MBR[0],
          i1 = MBR[1],
          j0 = MBR[2],
          j1 = MBR[3];
        for (let jj = j0; jj <= j1; jj++)
          for (let ii = i0; ii <= i1; ii++) {
            const q = ii + jj * (M.nx + 1);
            if (!pbHitC(kc, M.x, q * 3, M.pr)) continue;
            pbPush(M.x, q * 3, M.xp, M.pin[q] ? 0 : M.im, kc, PB_N, PB_DEP, h, 0);
            m.bcolN = boxN;
            m.bcolWith = M.id;
          }
      }
    }
    // 4b. 이웃 묶음 — 부딪힘 뒤에 풂
    for (let i = 0; i < nb; i++) {
      const b = sbOf(B[i]);
      if (!b) continue;
      const s = B[i].soft,
        om = b.om,
        X = b.x,
        XP = b.xp,
        CL = b.cl,
        cs = b.cs;
      if (s.cmin > 0) for (let p = 0; p < b.np; p++) if (b.lk[p]) b.lk[p]--;
      if (b.im > 0) {
        const at = b.im / (om * om * 24) / (h * h),
          w = 2 * b.im,
          k = b.im / (w + at),
          av = b.im / (om * om * 4) / (h * h),
          kv = b.im / (w + av);
        const zc = 0.4 + 0.6 * s.damp,
          kd = 0.5 * (1 - Math.exp(-2 * zc * om * Math.sqrt(24) * h));
        let G = b.G,
          go = 0;
        for (let q = 0; q < b.nc; q++) {
          if (!b.ok[q]) continue;
          const ia = cs[q * 2],
            ib = cs[q * 2 + 1],
            u = ia * 3,
            v = ib * 3,
            r = q * 3;
          if (b.split) {
            G = b.kG;
            go = b.comp[ia] * 9;
          }
          const R2 = CL[r] * CL[r] + CL[r + 1] * CL[r + 1] + CL[r + 2] * CL[r + 2];
          if (s.rup && !s.inv) {
            const d0 = X[v] - X[u],
              d1 = X[v + 1] - X[u + 1],
              d2 = X[v + 2] - X[u + 2],
              L2 = d0 * d0 + d1 * d1 + d2 * d2;
            if (L2 > s.lim * s.lim * R2) {
              b.ok[q] = 0;
              b.cdirty = 1;
              continue;
            }
            const ex = Math.sqrt(L2) - Math.sqrt(R2);
            if (ex > 0) {
              const F = (ex * k) / b.im / (h * h);
              let lv = s.selfRes;
              if (s.vul) {
                if (s.vul[ia] > 0 && (lv <= 0 || s.vul[ia] < lv)) lv = s.vul[ia];
                if (s.vul[ib] > 0 && (lv <= 0 || s.vul[ib] < lv)) lv = s.vul[ib];
              }
              if (lv > 0 && F > lv) {
                b.ok[q] = 0;
                b.cdirty = 1;
                continue;
              }
            }
          }
          if (s.cmin > 0) {
            const d0 = X[v] - X[u],
              d1 = X[v + 1] - X[u + 1],
              d2 = X[v + 2] - X[u + 2],
              L = Math.sqrt(d0 * d0 + d1 * d1 + d2 * d2),
              Lm = s.cmin * Math.sqrt(R2);
            if (L < Lm * 1.02 && L > 1e-12) {
              b.lk[ia] = b.lk[ib] = 2;
              if (L < Lm) {
                const c = (Lm - L) / L / 2;
                X[u] -= d0 * c;
                X[u + 1] -= d1 * c;
                X[u + 2] -= d2 * c;
                X[v] += d0 * c;
                X[v + 1] += d1 * c;
                X[v + 2] += d2 * c;
              }
            }
          }
          {
            const d0 = X[v] - X[u],
              d1 = X[v + 1] - X[u + 1],
              d2 = X[v + 2] - X[u + 2],
              L = Math.sqrt(d0 * d0 + d1 * d1 + d2 * d2);
            if (L < 1e-12) continue;
            const rv =
              (X[v] - XP[v] - X[u] + XP[u]) * d0 +
              (X[v + 1] - XP[v + 1] - X[u + 1] + XP[u + 1]) * d1 +
              (X[v + 2] - XP[v + 2] - X[u + 2] + XP[u + 2]) * d2;
            const dl = (-(L - Math.sqrt(R2)) / L) * k - (rv / (L * L)) * kd;
            X[u] -= d0 * dl;
            X[u + 1] -= d1 * dl;
            X[u + 2] -= d2 * dl;
            X[v] += d0 * dl;
            X[v + 1] += d1 * dl;
            X[v + 2] += d2 * dl;
          }
          if (s.squash) continue;
          mR(G, go, CL, r, W_GE, 0);
          for (let e = 0; e < 3; e++) {
            const C = (X[v + e] - X[u + e] - W_GE[e]) * kv;
            X[u + e] += C;
            X[v + e] -= C;
          }
        }
      }
      if (b.cdirty) {
        // 연결부가 반 넘게 끊긴 마디는 통째 떨어져 나감 (부스러기)
        const tot = new Int32Array(b.np),
          liv = new Int32Array(b.np);
        for (let q = 0; q < b.nc; q++)
          for (let e = 0; e < 2; e++) {
            tot[cs[q * 2 + e]]++;
            if (b.ok[q]) liv[cs[q * 2 + e]]++;
          }
        for (let q = 0; q < b.nc; q++)
          if (b.ok[q]) {
            const ia = cs[q * 2],
              ib = cs[q * 2 + 1];
            if (liv[ia] * 2 < tot[ia] || liv[ib] * 2 < tot[ib]) b.ok[q] = 0;
          }
        sbComps(b, s);
      }
    }
    // 5. 속도 = 움직인 만큼 · 감쇠 (통째 움직임 쪽으로)
    for (let i = 0; i < nb; i++) {
      const b = sbOf(B[i]);
      if (!b) continue;
      const s = B[i].soft,
        X = b.x,
        XP = b.xp,
        V = b.v;
      const f = 0.8 + 7.2 * s.k,
        z = 0.04 + 0.96 * s.damp,
        keep = Math.exp(-2 * z * 2 * Math.PI * f * h);
      if (b.split) {
        const K = b.ncomp,
          VC = new Float64Array(3 * K),
          CC = new Float64Array(3 * K),
          LL = new Float64Array(3 * K),
          II = new Float64Array(9 * K),
          comp = b.comp,
          kn = b.kn;
        for (let p = 0; p < b.np; p++) {
          const c = comp[p];
          for (let a = 0; a < 3; a++) {
            V[p * 3 + a] = (X[p * 3 + a] - XP[p * 3 + a]) / h;
            VC[c * 3 + a] += V[p * 3 + a] / kn[c];
            CC[c * 3 + a] += X[p * 3 + a] / kn[c];
          }
        }
        for (let p = 0; p < b.np; p++) {
          const c = comp[p],
            r0 = X[p * 3] - CC[c * 3],
            r1 = X[p * 3 + 1] - CC[c * 3 + 1],
            r2 = X[p * 3 + 2] - CC[c * 3 + 2],
            v0 = V[p * 3],
            v1 = V[p * 3 + 1],
            v2 = V[p * 3 + 2],
            L = c * 3,
            I = c * 9;
          LL[L] += r1 * v2 - r2 * v1;
          LL[L + 1] += r2 * v0 - r0 * v2;
          LL[L + 2] += r0 * v1 - r1 * v0;
          const rq = r0 * r0 + r1 * r1 + r2 * r2,
            rr = [r0, r1, r2];
          for (let a = 0; a < 3; a++)
            for (let e = 0; e < 3; e++) II[I + a * 3 + e] += (a === e ? rq : 0) - rr[a] * rr[e];
        }
        for (let c = 0; c < K; c++) {
          if (kn[c] >= 3 && inv3(II, W_II, c * 9, 0)) {
            mR(W_II, 0, LL, c * 3, W_GP, 0);
            LL[c * 3] = W_GP[0];
            LL[c * 3 + 1] = W_GP[1];
            LL[c * 3 + 2] = W_GP[2];
          } else LL[c * 3] = LL[c * 3 + 1] = LL[c * 3 + 2] = 0;
        }
        for (let p = 0; p < b.np; p++) {
          const c = comp[p],
            w0 = LL[c * 3],
            w1 = LL[c * 3 + 1],
            w2 = LL[c * 3 + 2],
            r0 = X[p * 3] - CC[c * 3],
            r1 = X[p * 3 + 1] - CC[c * 3 + 1],
            r2 = X[p * 3 + 2] - CC[c * 3 + 2];
          const vr0 = VC[c * 3] + w1 * r2 - w2 * r1,
            vr1 = VC[c * 3 + 1] + w2 * r0 - w0 * r2,
            vr2 = VC[c * 3 + 2] + w0 * r1 - w1 * r0;
          V[p * 3] = vr0 + (V[p * 3] - vr0) * keep;
          V[p * 3 + 1] = vr1 + (V[p * 3 + 1] - vr1) * keep;
          V[p * 3 + 2] = vr2 + (V[p * 3 + 2] - vr2) * keep;
        }
        for (let a = 0; a < 3; a++) b.vc[a] = VC[b.big * 3 + a];
        continue;
      }
      const vc = [0, 0, 0],
        L = [0, 0, 0],
        I = W_I,
        c = [0, 0, 0];
      I.fill(0);
      for (let p = 0; p < b.np; p++)
        for (let a = 0; a < 3; a++) {
          V[p * 3 + a] = (X[p * 3 + a] - XP[p * 3 + a]) / h;
          vc[a] += V[p * 3 + a] / b.np;
          c[a] += X[p * 3 + a] / b.np;
        }
      for (let p = 0; p < b.np; p++) {
        const r0 = X[p * 3] - c[0],
          r1 = X[p * 3 + 1] - c[1],
          r2 = X[p * 3 + 2] - c[2],
          v0 = V[p * 3],
          v1 = V[p * 3 + 1],
          v2 = V[p * 3 + 2];
        L[0] += r1 * v2 - r2 * v1;
        L[1] += r2 * v0 - r0 * v2;
        L[2] += r0 * v1 - r1 * v0;
        const rq = r0 * r0 + r1 * r1 + r2 * r2;
        I[0] += rq - r0 * r0;
        I[1] -= r0 * r1;
        I[2] -= r0 * r2;
        I[3] -= r1 * r0;
        I[4] += rq - r1 * r1;
        I[5] -= r1 * r2;
        I[6] -= r2 * r0;
        I[7] -= r2 * r1;
        I[8] += rq - r2 * r2;
      }
      let w0 = 0,
        w1 = 0,
        w2 = 0;
      if (inv3(I, W_II)) {
        mR(W_II, 0, L, 0, W_GP, 0);
        w0 = W_GP[0];
        w1 = W_GP[1];
        w2 = W_GP[2];
      }
      for (let p = 0; p < b.np; p++) {
        const r0 = X[p * 3] - c[0],
          r1 = X[p * 3 + 1] - c[1],
          r2 = X[p * 3 + 2] - c[2],
          vr0 = vc[0] + w1 * r2 - w2 * r1,
          vr1 = vc[1] + w2 * r0 - w0 * r2,
          vr2 = vc[2] + w0 * r1 - w1 * r0;
        V[p * 3] = vr0 + (V[p * 3] - vr0) * keep;
        V[p * 3 + 1] = vr1 + (V[p * 3 + 1] - vr1) * keep;
        V[p * 3 + 2] = vr2 + (V[p * 3 + 2] - vr2) * keep;
      }
      b.vc[0] = vc[0];
      b.vc[1] = vc[1];
      b.vc[2] = vc[2];
    }
    for (let i = 0; i < nb; i++) {
      const b = sbOf(B[i]);
      if (b) sbRestit(b, h);
    } // 5b. 반발계수
    for (let i = 0; i < nb; i++) {
      const b = sbOf(B[i]);
      if (b) sbPlastic(b, B[i].soft, h);
    } // 6. 소성 변형
    for (let i = 0; i < nb; i++) {
      const b = sbOf(B[i]);
      if (!b || !b.split) continue;
      for (let p = 0; p < b.np; p++)
        if (b.gone[p]) {
          for (let a = 0; a < 3; a++) {
            b.x[p * 3 + a] = b.xp[p * 3 + a];
            b.v[p * 3 + a] = 0;
          }
        }
    } // 사라진 마디는 그 자리에 멈춤
    for (const M of MBS) {
      const keep = Math.exp(-1.2 * h);
      for (let p = 0; p < M.np; p++)
        for (let a = 0; a < 3; a++) M.v[p * 3 + a] = M.pin[p] ? 0 : ((M.x[p * 3 + a] - M.xp[p * 3 + a]) / h) * keep;
    }
  }
