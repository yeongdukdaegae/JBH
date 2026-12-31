  // ---------- 3단계: 소프트바디 (입자 · 모양 맞추기 (Müller) · XPBD 이웃 묶음) · 고무막 ----------
  const q2m = (q, R) => {
    const w = q[0],
      x = q[1],
      y = q[2],
      z = q[3];
    R[0] = 1 - 2 * (y * y + z * z);
    R[1] = 2 * (x * y - w * z);
    R[2] = 2 * (x * z + w * y);
    R[3] = 2 * (x * y + w * z);
    R[4] = 1 - 2 * (x * x + z * z);
    R[5] = 2 * (y * z - w * x);
    R[6] = 2 * (x * z - w * y);
    R[7] = 2 * (y * z + w * x);
    R[8] = 1 - 2 * (x * x + y * y);
  };
  function m2q(R, q) {
    const t = R[0] + R[4] + R[8];
    if (t > 0) {
      const s = Math.sqrt(t + 1) * 2;
      q[0] = s / 4;
      q[1] = (R[7] - R[5]) / s;
      q[2] = (R[2] - R[6]) / s;
      q[3] = (R[3] - R[1]) / s;
    } else if (R[0] > R[4] && R[0] > R[8]) {
      const s = Math.sqrt(1 + R[0] - R[4] - R[8]) * 2;
      q[0] = (R[7] - R[5]) / s;
      q[1] = s / 4;
      q[2] = (R[1] + R[3]) / s;
      q[3] = (R[2] + R[6]) / s;
    } else if (R[4] > R[8]) {
      const s = Math.sqrt(1 + R[4] - R[0] - R[8]) * 2;
      q[0] = (R[2] - R[6]) / s;
      q[1] = (R[1] + R[3]) / s;
      q[2] = s / 4;
      q[3] = (R[5] + R[7]) / s;
    } else {
      const s = Math.sqrt(1 + R[8] - R[0] - R[4]) * 2;
      q[0] = (R[3] - R[1]) / s;
      q[1] = (R[2] + R[6]) / s;
      q[2] = (R[5] + R[7]) / s;
      q[3] = s / 4;
    }
  }
  const PQ_R = new Float64Array(9);
  function polarQ(A, ao, q, qo) {
    // A 의 돌림 부분 (Müller 2016 · 앞 걸음의 q 에서 시작) · A[ao..] · q[qo..]
    const R = PQ_R;
    for (let it = 0; it < 6; it++) {
      const Q = [q[qo], q[qo + 1], q[qo + 2], q[qo + 3]];
      q2m(Q, R);
      let o0 = 0,
        o1 = 0,
        o2 = 0,
        den = 0;
      for (let j = 0; j < 3; j++) {
        const r0 = R[j],
          r1 = R[3 + j],
          r2 = R[6 + j],
          a0 = A[ao + j],
          a1 = A[ao + 3 + j],
          a2 = A[ao + 6 + j];
        o0 += r1 * a2 - r2 * a1;
        o1 += r2 * a0 - r0 * a2;
        o2 += r0 * a1 - r1 * a0;
        den += r0 * a0 + r1 * a1 + r2 * a2;
      }
      den = Math.abs(den) + 1e-9;
      o0 /= den;
      o1 /= den;
      o2 /= den;
      const w = Math.sqrt(o0 * o0 + o1 * o1 + o2 * o2);
      if (w < 1e-9) break;
      const s = Math.sin(w / 2) / w,
        d0 = Math.cos(w / 2),
        d1 = o0 * s,
        d2 = o1 * s,
        d3 = o2 * s;
      const n0 = d0 * Q[0] - d1 * Q[1] - d2 * Q[2] - d3 * Q[3],
        n1 = d0 * Q[1] + d1 * Q[0] + d2 * Q[3] - d3 * Q[2],
        n2 = d0 * Q[2] - d1 * Q[3] + d2 * Q[0] + d3 * Q[1],
        n3 = d0 * Q[3] + d1 * Q[2] - d2 * Q[1] + d3 * Q[0];
      const L = Math.sqrt(n0 * n0 + n1 * n1 + n2 * n2 + n3 * n3);
      q[qo] = n0 / L;
      q[qo + 1] = n1 / L;
      q[qo + 2] = n2 / L;
      q[qo + 3] = n3 / L;
    }
  }
  const det3 = (M, o = 0) =>
    M[o] * (M[o + 4] * M[o + 8] - M[o + 5] * M[o + 7]) -
    M[o + 1] * (M[o + 3] * M[o + 8] - M[o + 5] * M[o + 6]) +
    M[o + 2] * (M[o + 3] * M[o + 7] - M[o + 4] * M[o + 6]);
  function inv3(M, O, mo = 0, oo = 0) {
    const d = det3(M, mo);
    if (Math.abs(d) < 1e-14) return false;
    const m = i => M[mo + i];
    O[oo] = (m(4) * m(8) - m(5) * m(7)) / d;
    O[oo + 1] = (m(2) * m(7) - m(1) * m(8)) / d;
    O[oo + 2] = (m(1) * m(5) - m(2) * m(4)) / d;
    O[oo + 3] = (m(5) * m(6) - m(3) * m(8)) / d;
    O[oo + 4] = (m(0) * m(8) - m(2) * m(6)) / d;
    O[oo + 5] = (m(2) * m(3) - m(0) * m(5)) / d;
    O[oo + 6] = (m(3) * m(7) - m(4) * m(6)) / d;
    O[oo + 7] = (m(1) * m(6) - m(0) * m(7)) / d;
    O[oo + 8] = (m(0) * m(4) - m(1) * m(3)) / d;
    return true;
  }
  // v[vo..] 를 R[ro..] 로 → o[oo..] (T = 뒤집어서)
  const mR = (R, ro, v, vo, o, oo) => {
    const x = v[vo],
      y = v[vo + 1],
      z = v[vo + 2];
    o[oo] = R[ro] * x + R[ro + 1] * y + R[ro + 2] * z;
    o[oo + 1] = R[ro + 3] * x + R[ro + 4] * y + R[ro + 5] * z;
    o[oo + 2] = R[ro + 6] * x + R[ro + 7] * y + R[ro + 8] * z;
  };
  const mRT = (R, ro, v, vo, o, oo) => {
    const x = v[vo],
      y = v[vo + 1],
      z = v[vo + 2];
    o[oo] = R[ro] * x + R[ro + 3] * y + R[ro + 6] * z;
    o[oo + 1] = R[ro + 1] * x + R[ro + 4] * y + R[ro + 7] * z;
    o[oo + 2] = R[ro + 2] * x + R[ro + 5] * y + R[ro + 8] * z;
  };
  const sbOf = o => (o && o.soft ? o.soft.sb : null);
  function sbFree(s) {
    if (s) {
      s.sb = null;
      s.comp = null;
      s.cgone = null;
    }
  }
  const sbNC = (b, s, p) => b.gone[p] || (s.dnocol && b.split && b.comp[p] !== b.big); // 사라진 마디 · 부딪히지 않는 조각
  function sbCgone(b, s) {
    if (!b.cgone || !b.split) return;
    for (let c = 0; c < b.ncomp; c++) {
      let all = b.kn[c] > 0;
      for (let i = 0; i < b.np && all; i++) if (b.comp[i] === c && !b.gone[i]) all = false;
      b.cgone[c] = all ? 1 : 0;
    }
    s.cgone = b.cgone;
  }
  function sbLife(b, s, h) {
    b.tsim += h;
    if (!b.split || (s.dlife <= 0 && !s.dnocol)) return;
    let ch = false;
    for (let p = 0; p < b.np; p++)
      if (
        !b.gone[p] &&
        b.bt[p] >= 0 &&
        ((s.dlife > 0 && b.tsim - b.bt[p] > s.dlife / 1000) || (s.dnocol && b.x[p * 3 + 1] < b.c[1] - 30))
      ) {
        b.gone[p] = 1;
        ch = true;
      }
    if (ch) sbCgone(b, s);
  }
  function sbOff(o) {
    const b = sbOf(o);
    if (!b) return;
    const m = o.m3;
    m.bvel = Array.from(b.vc);
    if (m.brot) m.boff = Array.from(b.bl);
    else m.boff = mvR(b.R, b.bl);
    sbFree(o.soft);
    o.soft.u.fill(0);
    o.soft.v.fill(0);
    o.soft.idle = 1;
    redraw();
  }
  function ufFind(p, x) {
    while (p[x] !== x) {
      p[x] = p[p[x]];
      x = p[x];
    }
    return x;
  }
  function sbComps(b, s) {
    b.cdirty = 0;
    const np = b.np,
      p = new Int32Array(np),
      id = new Int32Array(np).fill(-1);
    for (let i = 0; i < np; i++) p[i] = i;
    for (let q = 0; q < b.nc; q++)
      if (b.ok[q]) {
        const a = ufFind(p, b.cs[q * 2]),
          c = ufFind(p, b.cs[q * 2 + 1]);
        if (a !== c) p[a] = c;
      }
    let k = 0;
    for (let i = 0; i < np; i++) {
      const r = ufFind(p, i);
      if (id[r] < 0) id[r] = k++;
    }
    if (k === 1 && !b.split) return;
    const comp = new Int32Array(np);
    for (let i = 0; i < np; i++) comp[i] = id[ufFind(p, i)];
    const kq = new Float64Array(4 * k);
    for (let i = np - 1; i >= 0; i--)
      for (let e = 0; e < 4; e++) kq[comp[i] * 4 + e] = b.split ? b.kq[b.comp[i] * 4 + e] : b.q[e];
    b.comp = comp;
    b.kq = kq;
    b.ncomp = k;
    b.kc = new Float64Array(3 * k);
    b.kR = new Float64Array(9 * k);
    b.kG = new Float64Array(9 * k);
    b.krc = new Float64Array(3 * k);
    b.kAI = new Float64Array(9 * k);
    b.kn = new Int32Array(k);
    for (let i = 0; i < np; i++) {
      const c = comp[i];
      b.kn[c]++;
      for (let a = 0; a < 3; a++) b.krc[c * 3 + a] += b.r[i * 3 + a];
    }
    for (let c = 0; c < k; c++) for (let a = 0; a < 3; a++) b.krc[c * 3 + a] /= b.kn[c];
    const Aq = new Float64Array(9 * k);
    for (let i = 0; i < np; i++) {
      const c = comp[i];
      for (let a = 0; a < 3; a++) {
        const da = b.r[i * 3 + a] - b.krc[c * 3 + a];
        for (let e = 0; e < 3; e++) Aq[c * 9 + a * 3 + e] += da * (b.r[i * 3 + e] - b.krc[c * 3 + e]);
      }
    }
    b.big = 0;
    for (let c = 0; c < k; c++) {
      if (!inv3(Aq, b.kAI, c * 9, c * 9)) b.kAI.fill(0, c * 9, c * 9 + 9);
      if (b.kn[c] > b.kn[b.big]) b.big = c;
    }
    b.split = 1;
    s.comp = b.comp;
    s.ncomp = k;
    for (let i = 0; i < np; i++) {
      if (comp[i] === b.big) b.bt[i] = -1;
      else if (b.bt[i] < 0) b.bt[i] = b.tsim;
    } // 큰 조각에서 떨어져 나온 시각 (setDebrisLife)
    b.cgone = new Uint8Array(k);
    sbCgone(b, s);
    for (let q = 0; q < b.nc; q++) if (!b.ok[q]) b.surf[b.cs[q * 2]] = b.surf[b.cs[q * 2 + 1]] = 1; // 깨진 자리의 안쪽 입자도 이제 겉
  }
  function sbRestUpd(b) {
    const np = b.np,
      cm = [0, 0, 0],
      Aqq = new Float64Array(9);
    for (let p = 0; p < np; p++) for (let a = 0; a < 3; a++) cm[a] += b.r[p * 3 + a] / np;
    for (let p = 0; p < np; p++) {
      for (let a = 0; a < 3; a++) b.r[p * 3 + a] -= cm[a];
      for (let a = 0; a < 3; a++) for (let e = 0; e < 3; e++) Aqq[a * 3 + e] += b.r[p * 3 + a] * b.r[p * 3 + e];
    }
    if (!inv3(Aqq, b.AqqI)) b.AqqI.fill(0);
    for (let q = 0; q < b.nc; q++) {
      const u = b.cs[q * 2] * 3,
        w = b.cs[q * 2 + 1] * 3;
      for (let e = 0; e < 3; e++) b.cl[q * 3 + e] = b.r[w + e] - b.r[u + e];
    }
    if (b.split) {
      const K = b.ncomp;
      b.krc.fill(0);
      for (let p = 0; p < np; p++)
        for (let a = 0; a < 3; a++) b.krc[b.comp[p] * 3 + a] += b.r[p * 3 + a] / b.kn[b.comp[p]];
      const Aq = new Float64Array(9 * K);
      for (let p = 0; p < np; p++) {
        const c = b.comp[p];
        for (let a = 0; a < 3; a++) {
          const da = b.r[p * 3 + a] - b.krc[c * 3 + a];
          for (let e = 0; e < 3; e++) Aq[c * 9 + a * 3 + e] += da * (b.r[p * 3 + e] - b.krc[c * 3 + e]);
        }
      }
      for (let c = 0; c < K; c++) if (!inv3(Aq, b.kAI, c * 9, c * 9)) b.kAI.fill(0, c * 9, c * 9 + 9);
    }
  }
  const CV_E = new Float64Array(9),
    CV_E0 = new Float64Array(9),
    CV_G = new Float64Array(9),
    CV_GC = new Float64Array(24),
    CV_ID = new Int32Array(8);
  function sbCellVol(b, s) {
    // 칸마다 부피 지킴 (소성 몸만)
    const na = s.na,
      N0 = na[0] + 1,
      N1 = na[1] + 1,
      st = [1, N0, N0 * N1],
      E = CV_E,
      E0 = CV_E0,
      G = CV_G,
      gc = CV_GC,
      id = CV_ID,
      X = b.x,
      R0 = b.r0;
    for (let z = 0; z < na[2]; z++)
      for (let y = 0; y < na[1]; y++)
        for (let x = 0; x < na[0]; x++) {
          const c0 = x + y * N0 + z * N0 * N1;
          for (let c = 0; c < 8; c++) id[c] = c0 + (c & 1 ? st[0] : 0) + (c & 2 ? st[1] : 0) + (c & 4 ? st[2] : 0);
          if (b.split) {
            const k = b.comp[id[0]];
            let ok = true;
            for (let c = 1; c < 8; c++) if (b.comp[id[c]] !== k) ok = false;
            if (!ok) continue;
          }
          E.fill(0);
          E0.fill(0);
          for (let c = 0; c < 8; c++)
            for (let a = 0; a < 3; a++) {
              const sg = (c >> a) & 1 ? 0.25 : -0.25;
              for (let q = 0; q < 3; q++) {
                E[a * 3 + q] += sg * X[id[c] * 3 + q];
                E0[a * 3 + q] += sg * R0[id[c] * 3 + q];
              }
            }
          let V = det3(E),
            V0 = det3(E0);
          const sg0 = V0 < 0 ? -1 : 1;
          V0 *= sg0;
          V *= sg0;
          if (V0 < 1e-12) continue;
          const C = V - V0;
          if (Math.abs(C) < 1e-4 * V0) continue;
          // ∂V/∂ex · ey · ez (행 = cross)
          G[0] = E[4] * E[8] - E[5] * E[7];
          G[1] = E[5] * E[6] - E[3] * E[8];
          G[2] = E[3] * E[7] - E[4] * E[6];
          G[3] = E[7] * E[2] - E[8] * E[1];
          G[4] = E[8] * E[0] - E[6] * E[2];
          G[5] = E[6] * E[1] - E[7] * E[0];
          G[6] = E[1] * E[5] - E[2] * E[4];
          G[7] = E[2] * E[3] - E[0] * E[5];
          G[8] = E[0] * E[4] - E[1] * E[3];
          let sum = 0;
          for (let c = 0; c < 8; c++) {
            for (let q = 0; q < 3; q++) {
              let v = 0;
              for (let a = 0; a < 3; a++) v += ((c >> a) & 1 ? 0.25 : -0.25) * G[a * 3 + q];
              gc[c * 3 + q] = v;
            }
            sum += gc[c * 3] * gc[c * 3] + gc[c * 3 + 1] * gc[c * 3 + 1] + gc[c * 3 + 2] * gc[c * 3 + 2];
          }
          if (V < 0.25 * V0 || V > 4 * V0) continue;
          if (sum < 1e-18) continue;
          let lam = (-C / sum) * 0.5 * sg0,
            mx = 0;
          const cz = Math.cbrt(V0);
          for (let c = 0; c < 8; c++) {
            const m = Math.abs(lam) * Math.hypot(gc[c * 3], gc[c * 3 + 1], gc[c * 3 + 2]);
            if (m > mx) mx = m;
          }
          if (mx > 0.03 * cz) lam *= (0.03 * cz) / mx;
          for (let c = 0; c < 8; c++) for (let q = 0; q < 3; q++) X[id[c] * 3 + q] += lam * gc[c * 3 + q];
        }
  }
  function sbPlastic(b, s, h) {
    if (s.el >= 1 || b.im <= 0) return;
    const kap = s.el <= 0 ? 1 : 1 - Math.exp((-h * 40 * (1 - s.el) * (1 - s.el)) / (s.el + 0.02)),
      y = s.yf * 0.1 * Math.max(b.rad, 0.05),
      hd = 0.5 * s.yf;
    const K = b.split ? b.ncomp : 1,
      C = new Float64Array(3 * K),
      w = [0, 0, 0],
      l = [0, 0, 0],
      e = [0, 0, 0];
    let ch = false;
    for (let p = 0; p < b.np; p++) {
      const c = b.split ? b.comp[p] : 0,
        n = b.split ? b.kn[c] : b.np;
      for (let a = 0; a < 3; a++) C[c * 3 + a] += b.x[p * 3 + a] / n;
    }
    for (let p = 0; p < b.np; p++) {
      const c = b.split ? b.comp[p] : 0,
        R = b.split ? b.kR : b.R,
        ro = b.split ? c * 9 : 0;
      for (let a = 0; a < 3; a++) w[a] = b.x[p * 3 + a] - C[c * 3 + a];
      mRT(R, ro, w, 0, l, 0);
      for (let a = 0; a < 3; a++) e[a] = l[a] - (b.r[p * 3 + a] - (b.split ? b.krc[c * 3 + a] : 0));
      const yp = y + hd * b.ep[p],
        L = Math.hypot(e[0], e[1], e[2]);
      if (L <= yp || L < 1e-9) continue;
      const k = ((L - yp) / L) * kap;
      for (let a = 0; a < 3; a++) b.r[p * 3 + a] += e[a] * k;
      b.ep[p] += (L - yp) * kap;
      ch = true;
    }
    if (ch && !b.split) {
      const A = new Float64Array(9),
        T = new Float64Array(9);
      for (let p = 0; p < b.np; p++)
        for (let a = 0; a < 3; a++) for (let q = 0; q < 3; q++) A[a * 3 + q] += b.r[p * 3 + a] * b.r0[p * 3 + q];
      for (let a = 0; a < 3; a++)
        for (let q = 0; q < 3; q++)
          T[a * 3 + q] = A[a * 3] * b.A0I[q] + A[a * 3 + 1] * b.A0I[3 + q] + A[a * 3 + 2] * b.A0I[6 + q];
      const dt = det3(T);
      if (dt > 0.05 && Math.abs(dt - 1) > 1e-4) {
        const k = 1 / Math.cbrt(dt);
        for (let q = 0; q < 3 * b.np; q++) b.r[q] *= k;
      }
    }
    if (ch) sbRestUpd(b);
  }
  function sbOn(o) {
    const s = o.soft,
      m = o.m3,
      na = s.na,
      N0 = na[0] + 1,
      N1 = na[1] + 1,
      np = s.nn;
    const b = {
      np,
      nc: 0,
      x: new Float64Array(3 * np),
      xp: new Float64Array(3 * np),
      v: new Float64Array(3 * np),
      r: new Float64Array(3 * np),
      surf: new Uint8Array(np),
      comp: null,
      ncomp: 0,
      split: 0,
      cdirty: 0,
      big: 0,
      kc: null,
      kR: null,
      kG: null,
      kq: null,
      krc: null,
      kAI: null,
      kn: null,
      bl: [0, 0, 0],
      c: [0, 0, 0],
      R: new Float64Array(9),
      G: new Float64Array(9),
      om: 0,
      q: new Float64Array(4),
      AqqI: new Float64Array(9),
      A0I: new Float64Array(9),
      last: [0, 0, 0],
      lastV: [0, 0, 0],
      vc: new Float64Array(3),
      rad: 0,
      hit: 0,
      hitId: '',
      pr: 0,
      im: 0,
      mu: 0.5,
      tsim: 0,
      bt: new Float64Array(np).fill(-1),
      gone: new Uint8Array(np),
      cgone: null,
      hn: [0, 0, 0],
      nl: 0,
      nla: [0, 0, 0],
      rn: [0, 0, 0],
      rc: 0,
      rIdNow: '',
      rId: '',
      re: 0,
      rt: 1,
      vin: 0,
      rN: [0, 1, 0],
    }; // tsim = 시뮬레이션 시간 · bt = 큰 조각에서 떨어져 나온 시각 · gone = 사라진 마디
    const R = rotMat(m.rot),
      c = bodyC(o);
    b.bl = m.brot ? m.boff.slice() : mvRT(R, m.boff);
    const mn = m.body === 2 ? 2 * m.brad : Math.min(...m.bsize);
    {
      let p = mn * 0.2;
      for (let a = 0; a < 3; a++) {
        const sa = m.body === 2 ? 2 * m.brad : m.bsize[a];
        p = Math.min(p, sa / (2 * na[a]));
      }
      b.pr = p * 0.9;
    }
    const cm = [0, 0, 0],
      g = [0, 0, 0];
    for (let i = 0; i < np; i++) {
      const k = [i % N0, Math.floor(i / N0) % N1, Math.floor(i / (N0 * N1))],
        r = i * 3;
      for (let a = 0; a < 3; a++) {
        g[a] = (2 * k[a]) / na[a] - 1;
        if (k[a] === 0 || k[a] === na[a]) b.surf[i] = 1;
      }
      if (m.body === 2) {
        const x2 = g[0] * g[0],
          y2 = g[1] * g[1],
          z2 = g[2] * g[2],
          rr = m.brad - b.pr;
        b.r[r] = g[0] * Math.sqrt(Math.max(0, 1 - y2 / 2 - z2 / 2 + (y2 * z2) / 3)) * rr;
        b.r[r + 1] = g[1] * Math.sqrt(Math.max(0, 1 - z2 / 2 - x2 / 2 + (z2 * x2) / 3)) * rr;
        b.r[r + 2] = g[2] * Math.sqrt(Math.max(0, 1 - x2 / 2 - y2 / 2 + (x2 * y2) / 3)) * rr;
      } else for (let a = 0; a < 3; a++) b.r[r + a] = (g[a] / 2) * Math.max(m.bsize[a] - 2 * b.pr, m.bsize[a] * 0.3);
      for (let a = 0; a < 3; a++) cm[a] += b.r[r + a] / np;
    }
    const Aqq = new Float64Array(9),
      w = [0, 0, 0];
    for (let i = 0; i < np; i++) {
      const r = i * 3;
      for (let a = 0; a < 3; a++) b.r[r + a] -= cm[a];
      for (let a = 0; a < 3; a++) for (let d = 0; d < 3; d++) Aqq[a * 3 + d] += b.r[r + a] * b.r[r + d];
      b.rad = Math.max(b.rad, Math.hypot(b.r[r], b.r[r + 1], b.r[r + 2]));
      mR(R, 0, b.r, r, w, 0);
      for (let a = 0; a < 3; a++) {
        b.x[r + a] = b.xp[r + a] = c[a] + w[a];
        b.v[r + a] = m.bvel[a];
      }
    }
    if (!inv3(Aqq, b.AqqI)) b.AqqI.fill(0);
    b.r0 = Float64Array.from(b.r);
    b.A0I.set(b.AqqI);
    b.ep = new Float64Array(np);
    {
      // 이웃 마디끼리 길이 묶음 (연결부 수: 6 = 축만 · 18 = + 면 대각선 (기본) · 26 = + 몸 대각선)
      const st = [1, N0, N0 * N1],
        cn = s.conn ? s.conn : 18,
        cs = [];
      for (let i = 0; i < np; i++) {
        const k = [i % N0, Math.floor(i / N0) % N1, Math.floor(i / (N0 * N1))];
        for (let a = 0; a < 3; a++) {
          if (k[a] < na[a]) cs.push(i, i + st[a]);
          const e = (a + 1) % 3;
          if (cn >= 18 && k[a] < na[a] && k[e] < na[e]) cs.push(i, i + st[a] + st[e], i + st[a], i + st[e]);
        }
        if (cn >= 26 && k[0] < na[0] && k[1] < na[1] && k[2] < na[2])
          cs.push(i, i + 1 + N0 + N0 * N1, i + 1, i + N0 + N0 * N1, i + N0, i + 1 + N0 * N1, i + 1 + N0, i + N0 * N1);
      }
      b.cs = Int32Array.from(cs);
      b.nc = cs.length / 2;
      b.cl = new Float64Array(3 * b.nc);
      b.ok = new Uint8Array(b.nc).fill(1);
      b.lk = new Uint8Array(np);
      for (let q = 0; q < b.nc; q++) {
        const u = b.cs[q * 2] * 3,
          v = b.cs[q * 2 + 1] * 3;
        for (let e = 0; e < 3; e++) b.cl[q * 3 + e] = b.r[v + e] - b.r[u + e];
      }
    }
    b.R.set(R);
    m2q(R, b.q);
    b.c = c.slice();
    b.im = bodyInvM(o) * np;
    b.mu = m.bfricSet ? m.bfric : 0.5;
    b.last = [o.pos.d[0], o.pos.d[1], m.z];
    b.lastV = m.bvel.slice();
    b.vc.set(m.bvel);
    s.sb = b;
    s.idle = 0;
    s.ball = m.body === 2 ? 1 : 0;
    softBox(o);
  }
  // 걸음마다 단단한 몸의 가운데 · 돌림 · 반 크기 · 감싸는 반지름 (입자마다 rotMat 을 부르면 느림)
  const BCC = [];
  function bcFill(B) {
    for (let j = 0; j < B.length; j++) {
      const o = B[j],
        m = o.m3;
      let k = BCC[j];
      if (!k) k = BCC[j] = { o: null, c: [0, 0, 0], R: null, h: [0, 0, 0], rad: 0, im: 0, ball: false, skip: false };
      k.o = o;
      k.skip = !!(m.btrig || sbOf(o));
      if (k.skip) continue;
      k.c = bodyC(o);
      k.R = bodyR(o);
      k.ball = m.body === 2;
      k.im = bodyInvM(o);
      for (let a = 0; a < 3; a++) k.h[a] = m.bsize[a] / 2;
      k.rad = k.ball ? m.brad : Math.hypot(k.h[0], k.h[1], k.h[2]);
    }
  }
  const PB_N = [0, 0, 0];
  let PB_DEP = 0;
  const PB_L = [0, 0, 0],
    PB_NL = [0, 0, 0];
  function pbHitC(k, P, po, pr) {
    // 입자 P[po..] (반지름 pr) 와 단단한 몸 — 겹치면 true (PB_N = 몸 → 입자 · PB_DEP)
    const d0 = P[po] - k.c[0],
      d1 = P[po + 1] - k.c[1],
      d2 = P[po + 2] - k.c[2];
    if (k.ball) {
      const L2 = d0 * d0 + d1 * d1 + d2 * d2,
        rr = k.rad + pr;
      if (L2 >= rr * rr) return false;
      const L = Math.sqrt(L2);
      if (L > 1e-9) {
        PB_N[0] = d0 / L;
        PB_N[1] = d1 / L;
        PB_N[2] = d2 / L;
      } else {
        PB_N[0] = PB_N[2] = 0;
        PB_N[1] = 1;
      }
      PB_DEP = rr - L;
      return true;
    }
    const rr = k.rad + pr;
    if (d0 * d0 + d1 * d1 + d2 * d2 >= rr * rr) return false;
    const h = k.h,
      R = k.R,
      l = PB_L;
    l[0] = R[0] * d0 + R[3] * d1 + R[6] * d2;
    l[1] = R[1] * d0 + R[4] * d1 + R[7] * d2;
    l[2] = R[2] * d0 + R[5] * d1 + R[8] * d2;
    for (let a = 0; a < 3; a++) if (Math.abs(l[a]) > h[a] + pr) return false;
    const nl = PB_NL;
    nl[0] = nl[1] = nl[2] = 0;
    let e0, e1, e2;
    {
      const q0 = l[0] < -h[0] ? -h[0] : l[0] > h[0] ? h[0] : l[0],
        q1 = l[1] < -h[1] ? -h[1] : l[1] > h[1] ? h[1] : l[1],
        q2 = l[2] < -h[2] ? -h[2] : l[2] > h[2] ? h[2] : l[2];
      e0 = l[0] - q0;
      e1 = l[1] - q1;
      e2 = l[2] - q2;
    }
    const L2 = e0 * e0 + e1 * e1 + e2 * e2;
    if (L2 > 1e-14) {
      const L = Math.sqrt(L2);
      if (L >= pr) return false;
      nl[0] = e0 / L;
      nl[1] = e1 / L;
      nl[2] = e2 / L;
      PB_DEP = pr - L;
    } else {
      let ax = 0,
        best = 1e30;
      for (let a = 0; a < 3; a++) {
        const g = h[a] - Math.abs(l[a]);
        if (g < best) {
          best = g;
          ax = a;
        }
      }
      nl[ax] = l[ax] < 0 ? -1 : 1;
      PB_DEP = pr + best;
    }
    PB_N[0] = R[0] * nl[0] + R[1] * nl[1] + R[2] * nl[2];
    PB_N[1] = R[3] * nl[0] + R[4] * nl[1] + R[5] * nl[2];
    PB_N[2] = R[6] * nl[0] + R[7] * nl[1] + R[8] * nl[2];
    return true;
  }
  function pbPush(X, xo, XP, ip, k, n, dep, h, mu, vcap) {
    // 서로 밀어냄 — 입자 X[xo..] · 몸 k.o (속도도) · 입자 마찰 — 실행기 pbPush 와 같음 (vcap ≥ 0 = 몸이 받는 법선 속도 한도)
    const o = k.o,
      ib = k.im,
      w = ip + ib;
    if (w <= 0) return;
    if (vcap === undefined) vcap = -1;
    const bv = bodyV(o);
    if (ib > 0) {
      // 몸: 겹친 만큼 자리만 옮기고, 속도는 입자 쪽으로 다가오던 만큼만 없앰 (깊이 / h 를 속도로 주면 에너지가 생김)
      let vn = 0;
      for (let a = 0; a < 3; a++) vn += (bv[a] - (X[xo + a] - XP[xo + a]) / h) * n[a];
      let dv = vn > 0 ? (vn * ib) / w : 0;
      if (vcap >= 0 && dv > vcap) dv = vcap;
      const d = [0, 0, 0];
      for (let a = 0; a < 3; a++) {
        d[a] = (-n[a] * dep * ib) / w;
        bv[a] -= n[a] * dv;
        k.c[a] += d[a];
      }
      bodyMove(o, d);
      if (vn > 1 && o.soft && o.soft.deform)
        softHit(o, [-n[0], -n[1], -n[2]], vn * Math.min(1, (2 * ib) / w), [X[xo], X[xo + 1], X[xo + 2]]); // 가변체: 입자에 맞아도 눌림
    }
    let vin = 0;
    for (let a = 0; a < 3; a++) vin += ((X[xo + a] - XP[xo + a]) / h - bv[a]) * n[a];
    for (let a = 0; a < 3; a++) X[xo + a] += (n[a] * dep * ip) / w;
    if (ip > 0) {
      // 입자도 다가오던 것보다 빠르게 떨어져 나가지 않음 (얕은 겹침은 조금 밀어냄)
      let vpn = 0,
        vbn = 0;
      for (let a = 0; a < 3; a++) {
        vpn += ((X[xo + a] - XP[xo + a]) / h) * n[a];
        vbn += bv[a] * n[a];
      }
      const cap = vbn + Math.max(Math.max(0, -vin), Math.min(dep / h, 0.5));
      if (vpn > cap) for (let a = 0; a < 3; a++) XP[xo + a] += n[a] * (vpn - cap) * h;
    }
    if (ip <= 0 || mu <= 0) return;
    {
      // 점성: 몸에 대해 미끄러지는 빠르기가 10 × 마찰 (1/초) 로 줆 · 반작용은 몸에
      const vr = [0, 0, 0];
      let vn = 0;
      for (let a = 0; a < 3; a++) {
        vr[a] = (X[xo + a] - XP[xo + a]) / h - bv[a];
        vn += vr[a] * n[a];
      }
      const kk = 1 - Math.exp(-10 * mu * h);
      for (let a = 0; a < 3; a++) {
        const J = ((vr[a] - vn * n[a]) * kk) / w;
        XP[xo + a] += J * ip * h;
        if (ib > 0) bv[a] += J * ib;
      }
    }
    const dx0 = X[xo] - XP[xo] - bv[0] * h,
      dx1 = X[xo + 1] - XP[xo + 1] - bv[1] * h,
      dx2 = X[xo + 2] - XP[xo + 2] - bv[2] * h,
      dn = dx0 * n[0] + dx1 * n[1] + dx2 * n[2];
    const t0 = dx0 - dn * n[0],
      t1 = dx1 - dn * n[1],
      t2 = dx2 - dn * n[2],
      tl = Math.sqrt(t0 * t0 + t1 * t1 + t2 * t2),
      lim = mu * dep,
      kf = tl <= lim ? 1 : lim / tl;
    X[xo] -= (t0 * kf * ip) / w;
    X[xo + 1] -= (t1 * kf * ip) / w;
    X[xo + 2] -= (t2 * kf * ip) / w;
    if (ib > 0) {
      const f = (kf * ib) / w / h;
      bv[0] += t0 * f;
      bv[1] += t1 * f;
      bv[2] += t2 * f;
    } // 마찰의 반작용도 몸에
  }
  function ppHitX(A, AP, ao, ia, B, BP, bo, ib, rr, h) {
    // 입자끼리 (속도 제한) — 떨어지는 상대 빠르기는 다가오던 빠르기 (+ 얕은 겹침의 작은 밀어냄) 까지만 (실행기 ppHitX)
    const d0 = B[bo] - A[ao],
      d1 = B[bo + 1] - A[ao + 1],
      d2 = B[bo + 2] - A[ao + 2],
      L2 = d0 * d0 + d1 * d1 + d2 * d2,
      w = ia + ib;
    if (L2 >= rr * rr || L2 < 1e-18 || w <= 0) return false;
    const L = Math.sqrt(L2),
      n = [d0 / L, d1 / L, d2 / L],
      dep = rr - L;
    let vin = 0,
      vout = 0;
    for (let q = 0; q < 3; q++) vin += ((B[bo + q] - BP[bo + q] - (A[ao + q] - AP[ao + q])) / h) * n[q];
    for (let q = 0; q < 3; q++) {
      A[ao + q] -= (n[q] * dep * ia) / w;
      B[bo + q] += (n[q] * dep * ib) / w;
    }
    for (let q = 0; q < 3; q++) vout += ((B[bo + q] - BP[bo + q] - (A[ao + q] - AP[ao + q])) / h) * n[q];
    const cap = Math.max(Math.max(0, -vin), Math.min(dep / h, 0.5));
    if (vout > cap) {
      const ex = (vout - cap) * h;
      for (let q = 0; q < 3; q++) {
        AP[ao + q] -= (n[q] * ex * ia) / w;
        BP[bo + q] += (n[q] * ex * ib) / w;
      }
    }
    return true;
  }
  function ppHit(A, ao, ia, B, bo, ib, rr) {
    const d0 = B[bo] - A[ao],
      d1 = B[bo + 1] - A[ao + 1],
      d2 = B[bo + 2] - A[ao + 2],
      L2 = d0 * d0 + d1 * d1 + d2 * d2,
      w = ia + ib;
    if (L2 >= rr * rr || L2 < 1e-18 || w <= 0) return false;
    const L = Math.sqrt(L2),
      k = (rr - L) / L / w;
    A[ao] -= d0 * k * ia;
    A[ao + 1] -= d1 * k * ia;
    A[ao + 2] -= d2 * k * ia;
    B[bo] += d0 * k * ib;
    B[bo + 1] += d1 * k * ib;
    B[bo + 2] += d2 * k * ib;
    return true;
  }
  const MBR = [0, 0, 0, 0];
  function mbRange(M, x, y, z, r) {
    let i0 = Math.floor((x - r - M.x0) / M.dx) - 1,
      i1 = Math.ceil((x + r - M.x0) / M.dx) + 1,
      j0 = Math.floor((z - r - M.z0) / M.dz) - 1,
      j1 = Math.ceil((z + r - M.z0) / M.dz) + 1;
    MBR[0] = i0 < 0 ? 0 : i0;
    MBR[1] = i1 > M.nx ? M.nx : i1;
    MBR[2] = j0 < 0 ? 0 : j0;
    MBR[3] = j1 > M.nz ? M.nz : j1;
  }
  const MBS = []; // 고무막
  const membOf = id => MBS.find(M => M.id === id) || null;
  function mbValid(k) {
    const M = MBS[k],
      o = objects.get(M.id);
    if (o && live(o) && o.kind === 'm3d' && o.m3 && o.m3.model === M.md) return M;
    MBS[k] = MBS[MBS.length - 1];
    MBS.pop();
    return null;
  }
  function wakAny(B) {
    if (MBS.length) return true;
    for (const o of B) if (sbOf(o)) return true;
    return false;
  }
  let wkNear = new Int32Array(64),
    wkHead = new Int32Array(64),
    wkNxt = new Int32Array(64);
  const W_GP = [0, 0, 0],
    W_RL = [0, 0, 0],
    W_GE = [0, 0, 0],
    W_T = new Float64Array(9),
    W_A = new Float64Array(9),
    W_I = new Float64Array(9),
    W_II = new Float64Array(9);
  const HK = (X, Y, Z) => (Math.imul(X, 73856093) ^ Math.imul(Y, 19349663) ^ Math.imul(Z, 83492791)) >>> 0;
  // 입자 틈이 넓은 말랑한 상자: 들어오는 공 · 입자를 몸 틀의 상자 겉과 (실행기 sbEmbOk / sbEmb / sbCapV / sbVisc / sbRestit)
  function sbEmbOk(e, rin) {
    if (e.split || e.nl < 1) return false;
    let sp = 0;
    for (let a = 0; a < 3; a++) sp = Math.max(sp, (2 * e.hn[a]) / e.nla[a]);
    return sp - 2 * e.pr > 0.5 * rin;
  }
  function sbCell8(e, l, clampQ, W, ID, TT) {
    const N0 = e.nla[0] + 1,
      N1 = e.nla[1] + 1,
      i0 = [0, 0, 0];
    let s2 = 0;
    for (let a = 0; a < 3; a++) {
      const n = e.nla[a],
        hn = e.hn[a] > 1e-9 ? e.hn[a] : 1e-9,
        f = (((clampQ ? Math.min(Math.max(l[a], -hn), hn) : l[a]) + hn) / (2 * hn)) * n;
      let i = Math.floor(f);
      if (i > n - 1) i = n - 1;
      if (i < 0) i = 0;
      i0[a] = i;
      TT[a] = f - i;
    }
    for (let k = 0; k < 8; k++) {
      const dx = k & 1,
        dy = (k >> 1) & 1,
        dz = k >> 2;
      W[k] = (dx ? TT[0] : 1 - TT[0]) * (dy ? TT[1] : 1 - TT[1]) * (dz ? TT[2] : 1 - TT[2]);
      ID[k] = i0[0] + dx + (i0[1] + dy) * N0 + (i0[2] + dz) * N0 * N1;
      s2 += W[k] * W[k];
    }
    return s2;
  }
  const SE_W = new Float64Array(8),
    SE_ID = new Int32Array(8),
    SE_T = [0, 0, 0];
  let SE_FR = 0;
  function sbEmb(e, p, po, rin, ip, mv, pv, h) {
    // p[po..] (반지름 rin · 질량 역수 ip) 를 밀어낼 양 mv · 마디도 밀었으면 true · SE_FR = ip / W
    const l = mvRT(e.R, [p[po] - e.c[0], p[po + 1] - e.c[1], p[po + 2] - e.c[2]]),
      H = [0, 0, 0],
      q = [0, 0, 0],
      nl = [0, 0, 0];
    let dep;
    for (let a = 0; a < 3; a++) {
      H[a] = e.hn[a] + e.pr;
      if (Math.abs(l[a]) > H[a] + rin) return false;
      q[a] = l[a] < -H[a] ? -H[a] : l[a] > H[a] ? H[a] : l[a];
    }
    const ex = [l[0] - q[0], l[1] - q[1], l[2] - q[2]],
      L2 = ex[0] * ex[0] + ex[1] * ex[1] + ex[2] * ex[2];
    if (L2 > 1e-14) {
      const L = Math.sqrt(L2);
      if (L >= rin) return false;
      for (let a = 0; a < 3; a++) nl[a] = ex[a] / L;
      dep = rin - L;
    } else {
      let ax = 0,
        best = 1e30;
      for (let a = 0; a < 3; a++) {
        const g = H[a] - Math.abs(l[a]);
        if (g < best) {
          best = g;
          ax = a;
        }
      }
      if (best > rin + e.pr) return false;
      nl[ax] = l[ax] < 0 ? -1 : 1;
      q[ax] = H[ax] * nl[ax];
      dep = rin + best;
    }
    const s2 = sbCell8(e, q, true, SE_W, SE_ID, SE_T),
      nw = [0, 0, 0];
    mR(e.R, 0, nl, 0, nw, 0);
    const W = ip + e.im * s2;
    if (W <= 0) return false;
    for (let a = 0; a < 3; a++) mv[a] = (nw[a] * dep * ip) / W;
    SE_FR = ip / W;
    for (let k = 0; k < 8; k++) {
      if (SE_W[k] <= 0) continue;
      const s = (dep * e.im * SE_W[k]) / W,
        o = SE_ID[k] * 3,
        X = e.x,
        XP = e.xp;
      for (let a = 0; a < 3; a++) X[o + a] -= nw[a] * s;
      if (pv) {
        let vn = 0,
          bn = 0;
        for (let a = 0; a < 3; a++) {
          vn -= ((X[o + a] - XP[o + a]) / h) * nw[a];
          bn -= pv[a] * nw[a];
        }
        if (vn > bn) for (let a = 0; a < 3; a++) XP[o + a] -= nw[a] * (vn - bn) * h;
      }
    }
    return true;
  }
