  const cross3 = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  const dot3 = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  const bodyR = o => (o.m3.brot ? rotMat(o.m3.rot) : I3);
  function bodyC(o) {
    const m = o.m3,
      d = m.brot ? mvR(rotMat(m.rot), m.boff) : m.boff;
    return [o.pos.d[0] + d[0], o.pos.d[1] + d[1], m.z + d[2]];
  }
  function bodyCom(o) {
    const c = bodyC(o);
    if (!o.m3.brot) return c;
    const d = mvR(rotMat(o.m3.rot), o.m3.bcom);
    return [c[0] + d[0], c[1] + d[1], c[2] + d[2]];
  }
  function bodyMove(o, d) {
    o.pos.d[0] += d[0];
    o.pos.d[1] += d[1];
    o.m3.z += d[2];
  }
  function bodyInvM(o) {
    const m = o.m3;
    if (m.banch || !m.model) return 0;
    const ms =
      m.bmass > 0
        ? m.bmass
        : (m.bdens > 0 ? m.bdens : 1) *
          (m.body === 2 ? 4.18879 * m.brad * m.brad * m.brad : m.bsize[0] * m.bsize[1] * m.bsize[2]);
    return ms > 1e-12 ? 1 / ms : 1e12;
  }
  function bodyHit(a, b) {
    // a 에서 b 쪽 방향 n · 겹친 깊이 — 안 겹치면 null
    let ca = bodyC(a),
      cb = bodyC(b),
      A = a.m3,
      B = b.m3,
      flip = false,
      n = [0, 0, 0],
      depth;
    if (A.body === 1 && B.body === 2) {
      [a, b] = [b, a];
      [A, B] = [B, A];
      [ca, cb] = [cb, ca];
      flip = true;
    }
    if (A.body === 1 && B.body === 1) {
      let best = 1e300,
        ax = -1;
      for (let q = 0; q < 3; q++) {
        const d = cb[q] - ca[q],
          o = (A.bsize[q] + B.bsize[q]) / 2 - Math.abs(d);
        if (o <= 0) return null;
        if (o < best) {
          best = o;
          ax = q;
        }
      }
      n[ax] = cb[ax] >= ca[ax] ? 1 : -1;
      depth = best;
    } else if (A.body === 2 && B.body === 2) {
      const d = [cb[0] - ca[0], cb[1] - ca[1], cb[2] - ca[2]],
        L = Math.hypot(...d),
        o = A.brad + B.brad - L;
      if (o <= 0) return null;
      n = L < 1e-9 ? [0, 1, 0] : d.map(v => v / L);
      depth = o;
    } else {
      // 공 (a) · 상자 (b)
      const q3 = [];
      let inside = true;
      for (let q = 0; q < 3; q++) {
        const h = B.bsize[q] / 2,
          lo = cb[q] - h,
          hi = cb[q] + h;
        q3[q] = Math.max(lo, Math.min(hi, ca[q]));
        if (ca[q] < lo || ca[q] > hi) inside = false;
      }
      if (!inside) {
        const d = [q3[0] - ca[0], q3[1] - ca[1], q3[2] - ca[2]],
          L = Math.hypot(...d);
        if (L >= A.brad || L < 1e-12) return null;
        n = d.map(v => v / L);
        depth = A.brad - L;
      } else {
        let best = 1e300,
          ax = 0,
          sg = 1;
        for (let q = 0; q < 3; q++) {
          const h = B.bsize[q] / 2,
            dl = ca[q] - (cb[q] - h),
            dh = cb[q] + h - ca[q];
          if (dl < best) {
            best = dl;
            ax = q;
            sg = 1;
          }
          if (dh < best) {
            best = dh;
            ax = q;
            sg = -1;
          }
        }
        n[ax] = sg;
        depth = best + A.brad;
      }
    }
    if (flip) n = n.map(v => -v);
    return [n, depth];
  }
  function bodyResolve(a, b, h) {
    const H = bodyHit(a, b);
    if (!H) return;
    const [n, dep] = H;
    const ia = bodyInvM(a),
      ib = bodyInvM(b),
      s = ia + ib;
    a.m3.bcolN = boxN;
    a.m3.bcolWith = b.id;
    b.m3.bcolN = boxN;
    b.m3.bcolWith = a.id;
    if (s <= 0) return;
    bodyMove(
      a,
      n.map(v => (-v * dep * ia) / s),
    );
    bodyMove(
      b,
      n.map(v => (v * dep * ib) / s),
    );
    const va = bodyV(a),
      vb = bodyV(b),
      vn = (vb[0] - va[0]) * n[0] + (vb[1] - va[1]) * n[1] + (vb[2] - va[2]) * n[2];
    if (vn >= 0) return;
    let e = Math.max(a.m3.be || 0, b.m3.be || 0);
    if (-vn < BOX_G * Math.abs(boxGrav) * h * 4 + 0.05)
      e = 0; // 아주 느린 부딪힘 (놓여 있음) 은 튀지 않음
    else if (a.soft || b.soft) {
      const ca = bodyC(a),
        cb = bodyC(b),
        p = [(ca[0] + cb[0]) / 2, (ca[1] + cb[1]) / 2, (ca[2] + cb[2]) / 2];
      softHit(a, [-n[0], -n[1], -n[2]], -vn, p);
      softHit(b, n, -vn, p);
    } // wakppuBall
    const j = (-(1 + e) * vn) / s;
    for (let q = 0; q < 3; q++) {
      va[q] -= j * ia * n[q];
      vb[q] += j * ib * n[q];
    }
    const fa = a.m3.bfricSet ? a.m3.bfric : 0.5,
      fb = b.m3.bfricSet ? b.m3.bfric : 0.5,
      mu = Math.sqrt(fa * fb); // 쿨롱 마찰
    if (mu > 0) {
      const rv = [vb[0] - va[0], vb[1] - va[1], vb[2] - va[2]],
        rn = dot3(rv, n),
        t = [rv[0] - rn * n[0], rv[1] - rn * n[1], rv[2] - rn * n[2]],
        tl = Math.hypot(...t);
      if (tl > 1e-9) {
        const jt = Math.min(tl / s, mu * j);
        for (let q = 0; q < 3; q++) {
          const d = (t[q] / tl) * jt;
          va[q] += d * ia;
          vb[q] -= d * ib;
        }
      }
    }
  }
  function bodyIinv(o, im, R) {
    // 세계 관성의 역 (3×3) · 안 돌면 0
    const Iw = [0, 0, 0, 0, 0, 0, 0, 0, 0],
      m = o.m3;
    if (!m.brot || im <= 0 || im >= 1e12) return Iw;
    const ms = 1 / im,
      c2 = dot3(m.bcom, m.bcom);
    let I;
    if (m.body === 2) I = [0.4 * ms * m.brad * m.brad, 0.4 * ms * m.brad * m.brad, 0.4 * ms * m.brad * m.brad];
    else {
      const w = m.bsize[0],
        h = m.bsize[1],
        d = m.bsize[2];
      I = [(ms * (h * h + d * d)) / 12, (ms * (w * w + d * d)) / 12, (ms * (w * w + h * h)) / 12];
    }
    I = I.map(v => 1 / (v + ms * c2 + 1e-12));
    for (let i = 0; i < 3; i++)
      for (let j = 0; j < 3; j++)
        Iw[i * 3 + j] =
          R[i * 3] * I[0] * R[j * 3] + R[i * 3 + 1] * I[1] * R[j * 3 + 1] + R[i * 3 + 2] * I[2] * R[j * 3 + 2];
    return Iw;
  }
  function boxClamp(p, C, R, h) {
    const l = mvRT(R, [p[0] - C[0], p[1] - C[1], p[2] - C[2]]).map((v, q) => Math.max(-h[q], Math.min(h[q], v))),
      w = mvR(R, l);
    return [C[0] + w[0], C[1] + w[1], C[2] + w[2]];
  }
  function bodyContacts(a, b) {
    // {n (a → b), dep, pts, pd} 또는 null
    const A = a.m3,
      B = b.m3,
      ca = bodyC(a),
      cb = bodyC(b),
      Ra = bodyR(a),
      Rb = bodyR(b);
    if (A.body === 2 && B.body === 2) {
      const d = [cb[0] - ca[0], cb[1] - ca[1], cb[2] - ca[2]],
        L = Math.hypot(...d),
        o = A.brad + B.brad - L;
      if (o <= 0) return null;
      const n = L < 1e-9 ? [0, 1, 0] : d.map(v => v / L);
      return { n, dep: o, pts: [ca.map((v, q) => v + n[q] * (A.brad - o / 2))], pd: [o] };
    }
    if (A.body === 2 || B.body === 2) {
      // 공 · 상자
      const flip = A.body === 1,
        S = flip ? B : A,
        X = flip ? A : B,
        cs = flip ? cb : ca,
        cx = flip ? ca : cb,
        Rx = flip ? Ra : Rb,
        h = [X.bsize[0] / 2, X.bsize[1] / 2, X.bsize[2] / 2];
      const l = mvRT(Rx, [cs[0] - cx[0], cs[1] - cx[1], cs[2] - cx[2]]),
        q3 = [];
      let inside = true,
        nl,
        dep;
      for (let q = 0; q < 3; q++) {
        q3[q] = Math.max(-h[q], Math.min(h[q], l[q]));
        if (q3[q] !== l[q]) inside = false;
      }
      if (!inside) {
        const e = [q3[0] - l[0], q3[1] - l[1], q3[2] - l[2]],
          L = Math.hypot(...e);
        if (L >= S.brad || L < 1e-12) return null;
        nl = e.map(v => v / L);
        dep = S.brad - L;
      } else {
        let best = 1e300,
          ax = 0,
          sg = 1;
        for (let q = 0; q < 3; q++) {
          const dl = l[q] + h[q],
            dh = h[q] - l[q];
          if (dl < best) {
            best = dl;
            ax = q;
            sg = 1;
          }
          if (dh < best) {
            best = dh;
            ax = q;
            sg = -1;
          }
        }
        nl = [0, 0, 0];
        nl[ax] = sg;
        dep = best + S.brad;
        q3[ax] = sg > 0 ? -h[ax] : h[ax];
      }
      let n = mvR(Rx, nl);
      const w = mvR(Rx, q3);
      if (flip) n = n.map(v => -v);
      return { n, dep, pts: [[cx[0] + w[0], cx[1] + w[1], cx[2] + w[2]]], pd: [dep] };
    }
    const ha = A.bsize.map(v => v / 2),
      hb = B.bsize.map(v => v / 2),
      d = [cb[0] - ca[0], cb[1] - ca[1], cb[2] - ca[2]],
      ax = [];
    for (let i = 0; i < 3; i++) ax.push([Ra[i], Ra[3 + i], Ra[6 + i]]);
    for (let i = 0; i < 3; i++) ax.push([Rb[i], Rb[3 + i], Rb[6 + i]]);
    for (let i = 0; i < 3; i++)
      for (let j = 0; j < 3; j++) {
        const c = cross3(ax[i], ax[3 + j]),
          L = Math.hypot(...c);
        if (L < 1e-6) continue;
        ax.push(c.map(v => v / L));
      }
    let best = 1e300,
      bi = -1;
    for (let k = 0; k < ax.length; k++) {
      let ra = 0,
        rb = 0;
      for (let q = 0; q < 3; q++) {
        ra += ha[q] * Math.abs(dot3(ax[q], ax[k]));
        rb += hb[q] * Math.abs(dot3(ax[3 + q], ax[k]));
      }
      const ov = ra + rb - Math.abs(dot3(d, ax[k]));
      if (ov <= 0) return null;
      if (k >= 6 ? ov < best * 0.95 - 1e-6 : ov < best) {
        best = ov;
        bi = k;
      }
    }
    const sg = dot3(d, ax[bi]) < 0 ? -1 : 1,
      n = ax[bi].map(v => v * sg),
      pts = [],
      pd = [];
    if (bi < 6) {
      // 면 접촉: 상대 면 (사각형) 을 기준 면의 네 옆면으로 자르고, 기준 면 안쪽에 들어간 점이 접점
      const ra_ = bi < 3,
        Cr = ra_ ? ca : cb,
        Rr = ra_ ? Ra : Rb,
        hr = ra_ ? ha : hb,
        Ci = ra_ ? cb : ca,
        Ri = ra_ ? Rb : Ra,
        hi = ra_ ? hb : ha,
        axr = bi % 3,
        nf = ra_ ? n : n.map(v => -v);
      const nl = mvRT(Rr, nf),
        sgr = nl[axr] < 0 ? -1 : 1,
        ni = mvRT(Ri, nf);
      let fa = 0;
      for (let q = 1; q < 3; q++) if (Math.abs(ni[q]) > Math.abs(ni[fa])) fa = q;
      const sgi = ni[fa] > 0 ? -1 : 1,
        u = (fa + 1) % 3,
        v = (fa + 2) % 3;
      let poly = [];
      for (let k = 0; k < 4; k++) {
        const l = [0, 0, 0];
        l[fa] = sgi * hi[fa];
        l[u] = (k === 0 || k === 3 ? -1 : 1) * hi[u];
        l[v] = (k < 2 ? -1 : 1) * hi[v];
        const w = mvR(Ri, l);
        poly.push(mvRT(Rr, [Ci[0] + w[0] - Cr[0], Ci[1] + w[1] - Cr[1], Ci[2] + w[2] - Cr[2]]));
      }
      for (let pl = 0; pl < 4 && poly.length; pl++) {
        const a2 = (axr + 1 + (pl >> 1)) % 3,
          sgp = pl % 2 ? -1 : 1,
          lim = hr[a2],
          out = [];
        for (let k = 0; k < poly.length; k++) {
          const P = poly[k],
            Q = poly[(k + 1) % poly.length],
            dp = sgp * P[a2] - lim,
            dq = sgp * Q[a2] - lim;
          if (dp <= 0) out.push(P.slice());
          if (dp < 0 !== dq < 0 && out.length < 16) {
            const t = dp / (dp - dq);
            out.push(P.map((x, q) => x + (Q[q] - x) * t));
          }
        }
        poly = out;
      }
      for (const P of poly) {
        if (pts.length >= 16) break;
        if (sgr * P[axr] - hr[axr] > 1e-6) continue;
        const w = mvR(Rr, P);
        pts.push([Cr[0] + w[0], Cr[1] + w[1], Cr[2] + w[2]]);
        pd.push(hr[axr] - sgr * P[axr]);
      }
    }
    if (!pts.length) {
      const p1 = boxClamp(cb, ca, Ra, ha),
        p2 = boxClamp(ca, cb, Rb, hb);
      pts.push(p1.map((v, q) => (v + p2[q]) / 2));
      pd.push(best);
    }
    return { n, dep: best, pts, pd };
  }
  function bodyPrep(a, b, h) {
    const K = bodyContacts(a, b);
    if (!K) return null;
    const ia = bodyInvM(a),
      ib = bodyInvM(b),
      s = ia + ib,
      n = K.n;
    a.m3.bcolN = boxN;
    a.m3.bcolWith = b.id;
    b.m3.bcolN = boxN;
    b.m3.bcolWith = a.id;
    if (s <= 0) return null;
    const C = {
      a,
      b,
      np: K.pts.length,
      n,
      ia,
      ib,
      s,
      Ia: bodyIinv(a, ia, bodyR(a)),
      Ib: bodyIinv(b, ib, bodyR(b)),
      ra: [],
      rb: [],
      kn: [],
      bias: [],
      jn: [],
      jt: [],
      za: [0, 0, 0],
      zb: [0, 0, 0],
      zwa: [0, 0, 0],
      zwb: [0, 0, 0],
    };
    const cd = Math.max(0, K.dep - 0.05) * 0.8,
      da = n.map(v => (-v * cd * ia) / s),
      db = n.map(v => (v * cd * ib) / s); // 크게 겹친 것만 바로 옮김
    bodyMove(a, da);
    bodyMove(b, db);
    const ga = bodyCom(a),
      gb = bodyCom(b);
    const va = ia ? bodyV(a) : C.za,
      wa = ia ? a.m3.bw : C.zwa,
      vb = ib ? bodyV(b) : C.zb,
      wb = ib ? b.m3.bw : C.zwb;
    const fa = a.m3.bfricSet ? a.m3.bfric : 0.5,
      fb = b.m3.bfricSet ? b.m3.bfric : 0.5,
      e0 = Math.max(a.m3.be || 0, b.m3.be || 0);
    C.mu = Math.sqrt(fa * fb);
    if (a.soft || b.soft) {
      // wakppuBall: 무게 중심끼리 다가오던 빠르기만큼 찌그러짐
      const vn = (vb[0] - va[0]) * n[0] + (vb[1] - va[1]) * n[1] + (vb[2] - va[2]) * n[2];
      if (-vn > BOX_G * Math.abs(boxGrav) * h * 4 + 0.05) {
        const p = [0, 0, 0];
        for (const q of K.pts) for (let k = 0; k < 3; k++) p[k] += q[k] / K.pts.length;
        softHit(a, [-n[0], -n[1], -n[2]], -vn, p);
        softHit(b, n, -vn, p);
      }
    }
    for (let k = 0; k < C.np; k++) {
      const p = K.pts[k].map((v, q) => v + (da[q] * ia + db[q] * ib) / s),
        ra = [p[0] - ga[0], p[1] - ga[1], p[2] - ga[2]],
        rb = [p[0] - gb[0], p[1] - gb[1], p[2] - gb[2]];
      C.ra[k] = ra;
      C.rb[k] = rb;
      C.kn[k] = s + dot3(n, cross3(mvR(C.Ia, cross3(ra, n)), ra)) + dot3(n, cross3(mvR(C.Ib, cross3(rb, n)), rb));
      const u1 = cross3(wa, ra),
        u2 = cross3(wb, rb),
        rv = [0, 1, 2].map(q => vb[q] + u2[q] - va[q] - u1[q]);
      const vn = dot3(rv, n);
      let e = e0;
      if (-vn < BOX_G * Math.abs(boxGrav) * h * 4 + 0.05) e = 0;
      C.bias[k] = Math.max(vn < 0 ? -e * vn : 0, (0.2 / h) * Math.max(0, K.pd[k] - cd - 0.004));
      C.jn[k] = 0;
      C.jt[k] = [0, 0, 0];
    }
    return C;
  }
  function bodySolve(C) {
    const n = C.n,
      s = C.s,
      va = C.ia ? bodyV(C.a) : C.za,
      wa = C.ia ? C.a.m3.bw : C.zwa,
      vb = C.ib ? bodyV(C.b) : C.zb,
      wb = C.ib ? C.b.m3.bw : C.zwb;
    for (let k = 0; k < C.np; k++) {
      const ra = C.ra[k],
        rb = C.rb[k],
        u1 = cross3(wa, ra),
        u2 = cross3(wb, rb),
        rv = [0, 1, 2].map(q => vb[q] + u2[q] - va[q] - u1[q]);
      const vn = dot3(rv, n),
        nj = Math.max(C.jn[k] + (C.bias[k] - vn) / C.kn[k], 0),
        dj = nj - C.jn[k];
      C.jn[k] = nj;
      const J = n.map(v => v * dj);
      if (C.mu > 0) {
        const t = [rv[0] - vn * n[0], rv[1] - vn * n[1], rv[2] - vn * n[2]],
          tl = Math.hypot(...t);
        if (tl > 1e-9) {
          const tu = t.map(v => v / tl),
            kt = s + dot3(tu, cross3(mvR(C.Ia, cross3(ra, tu)), ra)) + dot3(tu, cross3(mvR(C.Ib, cross3(rb, tu)), rb)),
            lim = C.mu * C.jn[k];
          let nt = C.jt[k].map((v, q) => v - (tu[q] * tl) / kt);
          const L = Math.hypot(...nt);
          if (L > lim) nt = nt.map(v => (v * lim) / L);
          for (let q = 0; q < 3; q++) {
            J[q] += nt[q] - C.jt[k][q];
          }
          C.jt[k] = nt;
        }
      }
      const t1 = mvR(C.Ia, cross3(ra, J)),
        t2 = mvR(C.Ib, cross3(rb, J));
      for (let q = 0; q < 3; q++) {
        va[q] -= J[q] * C.ia;
        vb[q] += J[q] * C.ib;
        wa[q] -= t1[q];
        wb[q] += t2[q];
      }
    }
  }
  function bodySpin(o, h) {
    // ω (rad/s · 세계) 만큼 무게 중심을 축으로
    const m = o.m3,
      w = Math.hypot(...m.bw);
    if (w < 1e-9) return;
    const g0 = bodyCom(o),
      ang = w * h,
      k = m.bw.map(v => v / w),
      c = Math.cos(ang),
      s_ = Math.sin(ang),
      t = 1 - c;
    const dR = [
      t * k[0] * k[0] + c,
      t * k[0] * k[1] - s_ * k[2],
      t * k[0] * k[2] + s_ * k[1],
      t * k[0] * k[1] + s_ * k[2],
      t * k[1] * k[1] + c,
      t * k[1] * k[2] - s_ * k[0],
      t * k[0] * k[2] - s_ * k[1],
      t * k[1] * k[2] + s_ * k[0],
      t * k[2] * k[2] + c,
    ];
    const R = rotMat(m.rot),
      Rn = new Array(9);
    for (let i = 0; i < 3; i++)
      for (let j = 0; j < 3; j++)
        Rn[i * 3 + j] = dR[i * 3] * R[j] + dR[i * 3 + 1] * R[3 + j] + dR[i * 3 + 2] * R[6 + j];
    rotEul(Rn, m.rot);
    const wv = mvR(rotMat(m.rot), [m.boff[0] + m.bcom[0], m.boff[1] + m.bcom[1], m.boff[2] + m.bcom[2]]);
    o.pos.d[0] = g0[0] - wv[0];
    o.pos.d[1] = g0[1] - wv[1];
    m.z = g0[2] - wv[2];
    const damp = 1 - 0.05 * h;
    for (let q = 0; q < 3; q++) m.bw[q] *= damp;
  }
  function bodyOverlapAABB(a, b) {
    const ca = bodyC(a),
      cb = bodyC(b);
    for (let q = 0; q < 3; q++) {
      const ha = a.m3.body === 2 ? a.m3.brad : a.m3.bsize[q] / 2,
        hb = b.m3.body === 2 ? b.m3.brad : b.m3.bsize[q] / 2;
      if (Math.abs(cb[q] - ca[q]) > ha + hb) return false;
    }
    return true;
  }
  function boxStep() {
    if (!boxOn) return;
    const now = performance.now();
    let dt = (now - boxLast) / 1000;
    boxLast = now;
    if (dt > 0.05) dt = 0.05;
    if (dt <= 0) return;
    const B = [];
    for (const o of objects.values()) if (o.kind === 'm3d' && o.m3 && o.m3.body && live(o)) B.push(o);
    for (const o of B) {
      // 회전 물리 (jook.enableColRot) 를 켜고 끈 것을 몸마다 맞춤
      const m = o.m3;
      if (m.brot === JOOK_ROT) continue;
      const R = rotMat(m.rot);
      if (JOOK_ROT) m.boff = mvRT(R, m.boff);
      else {
        m.boff = mvR(R, m.boff);
        m.bw = [0, 0, 0];
      }
      m.brot = JOOK_ROT;
    }
    const wk = wakAny(B),
      sub = Math.min(wk ? 24 : 12, Math.max(1, Math.ceil(dt * (wk ? 480 : 240)))),
      h = dt / sub;
    let moved = false; // wakppuBall 소프트바디 · 고무막이 있으면 480 Hz
    boxN++;
    if (wk) wakPre(B);
    for (let st = 0; st < sub; st++) {
      for (const o of B) {
        const m = o.m3;
        if (m.btrig || bodyInvM(o) === 0 || sbOf(o)) continue;
        const v = bodyV(o);
        if (m.bgrav) v[1] -= BOX_G * boxGrav * h;
        if (v[0] !== 0 || v[1] !== 0 || v[2] !== 0) {
          bodyMove(o, [v[0] * h, v[1] * h, v[2] * h]);
          moved = true;
        }
        if (m.brot && (m.bw[0] !== 0 || m.bw[1] !== 0 || m.bw[2] !== 0)) {
          bodySpin(o, h);
          moved = true;
        }
      }
      const CT = [];
      for (let i = 0; i < B.length; i++)
        for (let j = i + 1; j < B.length; j++) {
          const a = B[i],
            b = B[j];
          if (a.m3.btrig || b.m3.btrig || sbOf(a) || sbOf(b)) continue;
          if (bodyInvM(a) === 0 && bodyInvM(b) === 0) continue;
          if (a.m3.brot || b.m3.brot) {
            const C = bodyPrep(a, b, h);
            if (C) CT.push(C);
          } else bodyResolve(a, b, h);
        }
      for (let it = 0; it < 12 && CT.length; it++) for (const C of CT) bodySolve(C);
      if (wk) {
        wakSub(B, h);
        moved = true;
      }
    }
    if (wk) wakSync(B);
    if (RW.length && rwBodies3(B, dt)) moved = true; // 구역 바람 (sf.setWind 여섯 칸)
    if (FLS.length && fluStep(B, dt)) moved = true; // Fluwery 액체
    if (GSS.length && gasStep(3, B, dt)) moved = true; // SteamFunk 3D 기체
    for (const o of B) {
      // 트리거
      const m = o.m3;
      if (!m.btrig) continue;
      let hit = '';
      for (const b of B)
        if (b !== o && !b.m3.btrig && bodyOverlapAABB(o, b)) {
          hit = b.id;
          break;
        }
      if (hit) {
        m.bisTrig = 1;
        m.btrigId = hit;
      } else if (!m.bhold) {
        m.bisTrig = 0;
        m.btrigId = '';
      }
    }
    if (moved) redraw();
  }
  function bodyOf(c, env) {
    let o = objOf(idArg(c, 0, env), c);
    if (o.kind === 'f3d') o = objOf(o.m3.owner, c);
    if (o.kind !== 'm3d' || !o.m3 || !o.m3.body)
      throw rt(`'${o.id}' 에 jook 몸이 없습니다 (jook.setBox · setBall 로 먼저 붙이십시오)`, c);
    return o;
  }
  function bodyPut(c, id, ctr) {
    if (!id) throw rt('id 가 비어 있습니다', c);
    let o = objects.get(id);
    if (o && o.kind === 'f3d') o = objects.get(o.m3.owner);
    if (o && o.kind !== 'm3d') throw rt(`'${id}' 은(는) 3D 모델이 아닙니다 (jook 는 obJector 의 3D 모델에 붙음)`, c);
    if (!o) {
      camName(id, c);
      o = {
        id,
        kind: 'm3d',
        pos: { r: 1, c: 2, d: [ctr[0], ctr[1]] },
        scale: { r: 1, c: 2, d: [1, 1] },
        color: '#000000',
        vel: { r: 1, c: 2, d: [0, 0] },
        m3: { model: null, z: ctr[2], sz: 1, rot: [0, 0, 0], fids: [] },
      };
      objects.set(id, o);
      born(o, c);
    }
    const m = o.m3;
    if (!m.bvel)
      Object.assign(m, {
        bvel: [0, 0, 0],
        bw: [0, 0, 0],
        bcom: [0, 0, 0],
        bsize: [1, 1, 1],
        brad: 0.5,
        be: 0,
        bgrav: 0,
        banch: 0,
        bmass: 0,
        bdens: 0,
        bfric: 0.5,
        bfricSet: 0,
        btrig: 0,
        bhold: 0,
        bisTrig: 0,
        btrigId: '',
        bcolN: -1,
        bcolWith: '',
        brot: 0,
      });
    m.boff = [ctr[0] - o.pos.d[0], ctr[1] - o.pos.d[1], ctr[2] - m.z];
    if (!boxOn) {
      boxOn = true;
      boxLast = performance.now();
    }
    ojeKick();
    return o;
  }
  function boxCall(c, env, n) {
    const A = c.args,
      num = k => +ev(A[k], env),
      bit = k => (ev(A[k], env) !== 0 ? 1 : 0);
    if (n === 'setGravity') {
      boxGrav = num(0);
      return;
    }
    if (n === 'enableColRot') {
      JOOK_ROT = bit(0);
      return;
    } // 모든 jook 몸의 회전 물리 켜기 · 끄기 (처음 끔)
    if (n === 'setBoxVisible') {
      BOX_VIS = bit(0);
      redraw();
      return;
    }
    if (!objOn) throw rt(NOOBJ, c);
    if (n === 'setBox' || n === 'setTrigger') {
      const p = mat3(ev(A[0], env), A[0]),
        sz = mat3(ev(A[1], env), A[1]);
      if (!sz.every(v => v > 0)) throw rt('크기는 0 보다 커야 합니다', A[1]);
      const o = bodyPut(c, idArg(c, 2, env), p),
        m = o.m3;
      m.body = 1;
      m.bsize = sz;
      if (n === 'setTrigger') {
        m.btrig = 1;
        m.bhold = bit(3);
        m.bisTrig = 0;
        m.btrigId = '';
      } else {
        const e = num(3);
        if (!(e >= 0 && e <= 1)) throw rt('탄성계수는 0 ~ 1 입니다', A[3]);
        m.be = e;
        m.bgrav = bit(4);
        m.btrig = 0;
      }
      redraw();
      return;
    }
    if (n === 'setBall') {
      const p = mat3(ev(A[0], env), A[0]),
        r = num(1);
      if (!(r > 0)) throw rt('반지름은 0 보다 커야 합니다', A[1]);
      const o = bodyPut(c, idArg(c, 2, env), p),
        m = o.m3,
        e = num(3);
      if (!(e >= 0 && e <= 1)) throw rt('탄성계수는 0 ~ 1 입니다', A[3]);
      m.body = 2;
      m.brad = r;
      m.be = e;
      m.bgrav = bit(4);
      m.btrig = 0;
      redraw();
      return;
    }
    if (n === 'setMaterial') return matSet(c, env);
    if (n === 'setObjMaterialAs' && fluOf(idArg(c, 0, env))) return fluMat(c, env); // Fluwery 액체: 밀도 · 점성 · 표면장력
    if (n === 'setObjMaterialAs' && membOf(idArg(c, 0, env))) return membMat(c, env); // 고무막: setAdvMate (촘촘함 · 연결부 수 · 장력 한계)
    const o = bodyOf(c, env),
      m = o.m3;
    if (n === 'setObjMaterialAs') {
      const t = matOf(c, env, 1);
      if (t.adv && t.acon && t.acon !== 6 && t.acon !== 18 && t.acon !== 26)
        throw rt(
          `말랑한 몸의 연결부 수는 6 · 18 · 26 입니다 (머티리얼 '${t.id}' 은(는) ${t.acon} 입니다 — 4 · 8 은 고무막용)`,
          A[1],
        );
      m.bfric = t.f;
      m.bfricSet = 1;
      m.bdens = t.d;
      m.bmass = 0;
      m.be = t.e;
      softAttach(o, t);
      return;
    }
    if (n === 'setCenter' || n === 'setMassCenter') {
      m.bcom = mat3(ev(A[1], env), A[1]);
      return;
    } // 무게 중심 (몸 가운데 기준 · 돌리기 전 좌표) — 회전 물리는 jook.enableColRot(true)
    if (n === 'setVelocity') {
      m.bvel = mat3(ev(A[1], env), A[1]);
      return;
    }
    if (n === 'setSpin') {
      m.bw = mat3(ev(A[1], env), A[1]).map(v => v * D2R);
      return;
    }
    if (n === 'setVelocityX' || n === 'setVelocityY' || n === 'setVelocityZ') {
      const v = num(1);
      if (!Number.isFinite(v)) throw rt('속도가 수가 아닙니다', A[1]);
      m.bvel[n.charCodeAt(11) - 88] = v;
      return;
    }
    if (n === 'push') {
      const J = mat3(ev(A[1], env), A[1]),
        im = bodyInvM(o);
      for (let q = 0; q < 3; q++) m.bvel[q] += J[q] * im;
      return;
    }
    if (n === 'setFriction') {
      const f = num(1);
      if (!(f >= 0)) throw rt('마찰계수는 0 이상입니다 (0 = 미끄러움)', A[1]);
      m.bfric = f;
      m.bfricSet = 1;
      return;
    }
    if (n === 'setMass') {
      const ms = num(1);
      if (!(ms > 0)) throw rt('질량은 0 보다 커야 합니다', A[1]);
      m.bmass = ms;
      return;
    }
    if (n === 'setAnchor') {
      m.banch = bit(1);
      if (m.banch) {
        m.bvel = [0, 0, 0];
        m.bw = [0, 0, 0];
      }
      return;
    }
  }
