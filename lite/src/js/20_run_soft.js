  // wakppuBall — 말랑함 (0.9.3c · Use wakppuBall call wak; · DisPlayer · obJector 하위) — 실행기 gfx.c 의 soft* · SB · Memb 와 같음
  //   머티리얼 다섯째 칸 [분할, 블렌딩, 강성, 감쇠(, 변형 경향성, 탄성, 변형 마찰)] → setObjMaterialAs 가 격자 마디로 나눔 (2단계: 그리기만)
  //   wak.setSoftBody = 3단계 (입자 · 모양 맞추기 · XPBD · 충돌 모양도 바뀜) · wak.setMembrane = 고무막 · wak.setAdvMate = 장력 · 파열
  const softNew = (n, dim, na) => {
    na = na ? na.slice() : [n, n, dim === 3 ? n : 0];
    const nn = (na[0] + 1) * (na[1] + 1) * (dim === 3 ? na[2] + 1 : 1);
    return {
      n,
      na,
      dim,
      nn,
      idle: 1,
      blend: 1,
      k: 0,
      damp: 0,
      u: new Float32Array(3 * nn),
      v: new Float32Array(3 * nn),
      model: null,
      lo: [-0.5, -0.5, -0.5],
      ext: [1, 1, 1],
      sb: null,
      squash: 0,
      conn: 0,
      rup: 0,
      lim: 0,
      vul: null,
      selfRes: 0,
      cmin: 0,
      comp: null,
      ncomp: 0,
      rigid: 0,
      want: 0,
      el: 1,
      yf: 0,
      ball: 0,
      deform: 0,
      r: null,
      nb: 0,
      bq: [],
      brad: [],
      bu: [],
      bvb: [],
      brr: [],
      shaped: 0,
      inv: 0,
      mrig: 0,
      dlife: 0,
      dnocol: 0,
      cgone: null,
    };
  };
  const SOFT_BONES = 32;
  function softDup(s) {
    if (!s) return null;
    const d = {
      ...s,
      na: s.na.slice(),
      sb: null,
      comp: null,
      ncomp: 0,
      cgone: null,
      u: s.r ? Float32Array.from(s.r) : new Float32Array(3 * s.nn),
      v: new Float32Array(3 * s.nn),
      idle: 1,
      lo: s.lo.slice(),
      ext: s.ext.slice(),
      r: s.r ? Float32Array.from(s.r) : null,
      bq: s.bq.map(x => x.slice()),
      brad: s.brad.map(x => x.slice()),
      brr: s.brr.map(x => x.slice()),
      bu: s.brr.map(x => x.slice()),
      bvb: s.brr.map(() => [0, 0, 0]),
    };
    if (s.vul) d.vul = Float64Array.from(s.vul);
    return d;
  }
  function softRigid(o) {
    // 강체로: 입자 끔 · 눌린 모양 · 뼈 · 출렁임을 모두 원래대로
    const s = o.soft;
    if (s.sb) sbOff(o);
    s.u.fill(0);
    s.v.fill(0);
    if (s.r) s.r.fill(0);
    for (let k = 0; k < s.nb; k++)
      for (let a = 0; a < 3; a++) {
        s.bu[k][a] = s.brr[k][a];
        s.bvb[k][a] = 0;
      }
    s.idle = 1;
  }
  function softBox(o) {
    const s = o.soft;
    if (!s) return;
    if (s.dim === 2) {
      s.lo = [-0.5, -0.5, -0.5];
      s.ext = [1, 1, 1];
      return;
    }
    const md = o.m3 ? o.m3.model : null;
    if (!md || md === s.model) return;
    s.model = md;
    const lo = [1e30, 1e30, 1e30],
      hi = [-1e30, -1e30, -1e30];
    for (const v of md.v)
      for (let a = 0; a < 3; a++) {
        if (v[a] < lo[a]) lo[a] = v[a];
        if (v[a] > hi[a]) hi[a] = v[a];
      }
    if (!md.v.length)
      for (let a = 0; a < 3; a++) {
        lo[a] = -0.5;
        hi[a] = 0.5;
      }
    for (let a = 0; a < 3; a++) {
      s.lo[a] = lo[a];
      s.ext[a] = Math.max(hi[a] - lo[a], 1e-6);
    }
  }
  function softAttach(o, t) {
    if (!(t.wn >= 2)) {
      o.soft = null;
      return;
    }
    const dim = o.kind === 'm3d' ? 3 : 2;
    let n = t.wn;
    const na = [n, n, dim === 3 ? n : 0];
    if (dim === 3 && t.adv && t.aden > 0 && o.m3) {
      // setAdvMate 촘촘함 = 단위당 칸 · 축마다 따로 (얇은 판자는 두께 쪽 1 ~ 2 칸 · 마디 ≤ 6000)
      const m = o.m3,
        ex = [0, 1, 2].map(a =>
          m.body === 2
            ? 2 * m.brad
            : m.body === 1
              ? m.bsize[a]
              : Math.abs(a === 0 ? o.scale.d[0] : a === 1 ? o.scale.d[1] : m.sz),
        );
      let sc = 1;
      for (let tr = 0; tr < 40; tr++) {
        let tot = 1;
        n = 0;
        for (let a = 0; a < 3; a++) {
          let k = Math.round(ex[a] * t.aden * sc);
          if (k < 1) k = 1;
          if (k > 32) k = 32;
          na[a] = k;
          if (k > n) n = k;
          tot *= k + 1;
        }
        if (m.body === 2) {
          const k = n < 2 ? 2 : n > 16 ? 16 : n;
          na[0] = na[1] = na[2] = n = k;
          tot = (k + 1) ** 3;
        }
        if (n < 2) {
          for (let a = 0; a < 3; a++) if (na[a] === n) na[a] = 2;
          n = 2;
          tot = (na[0] + 1) * (na[1] + 1) * (na[2] + 1);
        }
        if (tot <= 6000) break;
        sc *= 0.9;
      }
    }
    if (o.kind === 'text') return; // 글자는 말랑하지 않음
    if (!o.soft || o.soft.n !== n || o.soft.dim !== dim || o.soft.na.some((v, a) => v !== na[a])) {
      const O = o.soft,
        ns = softNew(n, dim, na);
      if (O) {
        ns.squash = O.squash;
        ns.want = O.want;
        ns.inv = O.inv;
        ns.deform = O.deform;
        ns.dlife = O.dlife;
        ns.dnocol = O.dnocol;
        if (O.dim === dim && O.nb) {
          ns.nb = O.nb;
          ns.bq = O.bq.map(x => x.slice());
          ns.brad = O.brad.map(x => x.slice());
          ns.brr = O.brr.map(x => x.slice());
          ns.bu = O.brr.map(x => x.slice());
          ns.bvb = O.brr.map(() => [0, 0, 0]);
          ns.shaped = 1;
        }
      } // 머티리얼을 다시 입혀도 가변체 · 뼈는 그대로 (눌린 모양은 격자가 바뀌면 처음부터)
      if (ns.deform) ns.r = new Float32Array(3 * ns.nn);
      o.soft = ns;
    }
    const s = o.soft;
    s.blend = t.wb;
    s.k = t.wk;
    s.damp = t.wd;
    softBox(o);
    s.rigid = 0;
    s.el = 1;
    s.yf = 0;
    if (t.wx) {
      s.k = 1 - t.wt;
      s.rigid = t.wt <= 0 ? 1 : 0;
      s.el = t.we;
      s.yf = t.wf;
    }
    s.mrig = s.rigid;
    if (s.inv) s.rigid = 1; // setSelfResist 0 = 불변 강체 (머티리얼을 다시 입혀도 그대로)
    if (s.rigid) softRigid(o);
    s.conn = t.adv ? t.acon : 0;
    s.rup = t.adv && t.rup ? 1 : 0;
    s.lim = t.alim || 0;
    const dd = t.d > 0 ? t.d : 1;
    s.cmin = !t.adv ? 0 : t.acmp >= 0 ? t.acmp : (0.8 * dd) / (dd + 1);
    if (t.wx && t.we < 1 && s.cmin <= 0) s.cmin = 0.5;
    if (!s.rigid && s.want && !s.deform && !s.sb && dim === 3 && o.m3 && o.m3.body && !o.m3.btrig) sbOn(o);
  }
  function softNodeP(s, idx, p) {
    for (let a = 0; a < 3; a++) {
      const N = s.na[a] + 1;
      p[a] = a < s.dim ? (idx % N) / s.na[a] - 0.5 : 0;
      idx = Math.floor(idx / N);
    }
  }
  function softKick(s, q, dv) {
    if (s.rigid) return;
    if (s.deform) {
      softDent(s, q, dv);
      return;
    }
    let sp = Math.hypot(dv[0], dv[1], dv[2]);
    if (sp < 0.15) return;
    if (sp > 8) sp = 8;
    const L = Math.hypot(dv[0], dv[1], dv[2]),
      h = [dv[0] / L, dv[1] / L, dv[2] / L],
      g = 0.8 * sp,
      spread = s.dim === 3 ? 0.5 : 1,
      p = [0, 0, 0];
    for (let i = 0; i < s.nn; i++) {
      softNodeP(s, i, p);
      const al = p[0] * h[0] + p[1] * h[1] + p[2] * h[2];
      let r2 = 0;
      for (let a = 0; a < s.dim; a++) r2 += (p[a] - q[a]) * (p[a] - q[a]);
      const dent = 0.6 * Math.exp(-r2 / 0.12);
      for (let a = 0; a < s.dim; a++) {
        const tg = p[a] - al * h[a];
        s.v[i * 3 + a] += g * (-al * h[a] + spread * tg + dent * h[a]);
      }
    }
    s.idle = 0;
    ojeKick();
  }
  // 가변체 (리깅) 누름: 닿은 자리 둘레 마디 (+ 뼈) 가 미는 방향으로 움푹 들어가고, 그 부피만큼 둘레 마디가 옆 · 바깥으로 밀려 솟음 — 실행기 softDent · softDentAt 과 같음
  function softDentAt(s, p, q, h, A, sg, o) {
    const rel = [0, 0, 0],
      tg = [0, 0, 0];
    let al = 0,
      rt = 0;
    for (let a = 0; a < 3; a++) {
      rel[a] = a < s.dim ? p[a] - q[a] : 0;
      al += rel[a] * h[a];
    }
    for (let a = 0; a < 3; a++) {
      tg[a] = rel[a] - al * h[a];
      rt += tg[a] * tg[a];
    }
    rt = Math.sqrt(rt);
    const dp = Math.exp(-Math.max(0, al) / (1.5 * sg)),
      r2 = rt / sg,
      g = Math.exp(-r2 * r2) * dp,
      ring = r2 * Math.exp(-r2 * r2) * dp;
    for (let a = 0; a < 3; a++) o[a] = A * (g * h[a] + (rt > 1e-9 ? (0.6 * ring * tg[a]) / rt : 0) - 0.8 * ring * h[a]);
  }
  function softDent(s, q, dv) {
    const sp = Math.hypot(dv[0], dv[1], dv[2]);
    if (sp < 0.3) return;
    const h = [dv[0] / sp, dv[1] / sp, s.dim === 3 ? dv[2] / sp : 0],
      tend = 1 - s.k;
    let A = tend * 0.014 * sp;
    if (A > 0.3) A = 0.3;
    const Ap = Math.max(0, A - s.yf * 0.03) * (1 - s.el),
      Ae = A - Ap;
    const sg = 0.22 + 0.6 * A,
      f = 0.8 + 7.2 * s.k,
      om = 2 * Math.PI * f,
      p = [0, 0, 0],
      d = [0, 0, 0];
    for (let i = 0; i < s.nn; i++) {
      softNodeP(s, i, p);
      softDentAt(s, p, q, h, 1, sg, d);
      for (let a = 0; a < s.dim; a++) {
        const pl = Ap * d[a];
        if (s.r) {
          const r0 = s.r[i * 3 + a];
          let r1 = r0 + pl;
          r1 = r1 > 0.45 ? 0.45 : r1 < -0.45 ? -0.45 : r1;
          r1 = Math.fround(r1);
          s.r[i * 3 + a] = r1;
          s.u[i * 3 + a] += r1 - r0;
        }
        s.v[i * 3 + a] += Ae * d[a] * om;
      }
    }
    for (let b = 0; b < s.nb; b++) {
      const bp = [s.bq[b][0] - 0.5, s.bq[b][1] - 0.5, s.bq[b][2] - 0.5];
      softDentAt(s, bp, q, h, 1, sg, d);
      for (let a = 0; a < s.dim; a++) {
        const pl = Ap * d[a];
        s.brr[b][a] += pl;
        s.bu[b][a] += pl;
        s.bvb[b][a] += Ae * d[a] * om;
      }
    }
    if (Ap > 0) s.shaped = 1;
    s.idle = 0;
    ojeKick();
  }
  function softLocal(o, w, vec) {
    const s = o.soft;
    if (s.dim === 2) {
      const x = w[0] - (vec ? 0 : o.pos.d[0]),
        y = w[1] - (vec ? 0 : o.pos.d[1]),
        r = -(o.angle || 0) * D2R,
        c = Math.cos(r),
        sn = Math.sin(r);
      const lx = x * c - y * sn,
        ly = x * sn + y * c,
        sw = Math.abs(o.scale.d[0]) > 1e-9 ? Math.abs(o.scale.d[0]) : 1,
        sh = Math.abs(o.scale.d[1]) > 1e-9 ? Math.abs(o.scale.d[1]) : 1;
      return [lx / sw, ly / sh, 0];
    }
    const m = o.m3;
    softBox(o);
    let x = w[0] - (vec ? 0 : o.pos.d[0]),
      y = w[1] - (vec ? 0 : o.pos.d[1]),
      z = w[2] - (vec ? 0 : m.z),
      t;
    const rx = -m.rot[0] * D2R,
      ry = -m.rot[1] * D2R,
      rz = -m.rot[2] * D2R;
    t = x * Math.cos(ry) + z * Math.sin(ry);
    z = -x * Math.sin(ry) + z * Math.cos(ry);
    x = t;
    t = y * Math.cos(rx) - z * Math.sin(rx);
    z = y * Math.sin(rx) + z * Math.cos(rx);
    y = t;
    t = x * Math.cos(rz) - y * Math.sin(rz);
    y = x * Math.sin(rz) + y * Math.cos(rz);
    x = t;
    const sc = [o.scale.d[0], o.scale.d[1], m.sz],
      v = [x, y, z],
      out = [0, 0, 0];
    for (let a = 0; a < 3; a++) {
      const k = Math.abs(sc[a]) > 1e-9 ? sc[a] : 1;
      v[a] /= k;
      out[a] = vec ? v[a] / s.ext[a] : (v[a] - s.lo[a]) / s.ext[a] - 0.5;
    }
    return out;
  }
  function softHit(o, dir, speed, pt) {
    if (!o || !o.soft || o.soft.sb || !(speed > 0)) return;
    const dw = [dir[0] * speed, dir[1] * speed, o.soft.dim === 3 ? (dir[2] || 0) * speed : 0];
    softKick(o.soft, softLocal(o, pt, 0), softLocal(o, dw, 1));
  }
  let softLast = performance.now(),
    softBusy = false;
  function softStep() {
    // 2단계 마디 용수철 (ojeStep 에서 · 화면 프레임마다) — 움직이는 것이 있으면 true
    const now = performance.now();
    let dt = (now - softLast) / 1000;
    softLast = now;
    let busy = false;
    if (!(dt > 0)) return softBusy;
    if (dt > 0.05) dt = 0.05;
    for (const o of objects.values()) {
      const s = o.soft;
      if (!s || s.sb || s.idle) continue;
      busy = true;
      const f = 0.8 + 7.2 * s.k,
        k0 = 4 * Math.PI * Math.PI * f * f,
        kc = 0.8 * k0,
        zeta = 0.04 + 0.96 * s.damp,
        cd = 2 * zeta * Math.sqrt(k0);
      let steps = Math.ceil(dt * 480);
      if (steps < 1) steps = 1;
      if (steps > 40) steps = 40;
      const h = dt / steps,
        N0 = s.na[0] + 1,
        N1 = s.na[1] + 1,
        D = s.dim,
        st = [1, N0, N0 * N1],
        U = s.u,
        V = s.v,
        nn = s.nn,
        na = s.na,
        R = s.r; // 가변체: 눌린 모양 (r) 이 쉬는 자리
      for (let it = 0; it < steps; it++) {
        for (let i = 0; i < nn; i++) {
          const c0 = i % N0,
            c1 = Math.floor(i / N0) % N1,
            c2 = Math.floor(i / (N0 * N1));
          for (let a = 0; a < D; a++) {
            const u = U[i * 3 + a] - (R ? R[i * 3 + a] : 0);
            let acc = -k0 * u - cd * V[i * 3 + a];
            for (let b = 0; b < D; b++) {
              const cb = b === 0 ? c0 : b === 1 ? c1 : c2;
              if (cb > 0) {
                const j = (i - st[b]) * 3 + a;
                acc += kc * (U[j] - (R ? R[j] : 0) - u);
              }
              if (cb < na[b]) {
                const j = (i + st[b]) * 3 + a;
                acc += kc * (U[j] - (R ? R[j] : 0) - u);
              }
            }
            V[i * 3 + a] += acc * h;
          }
        }
        for (let i = 0; i < nn * 3; i++) {
          const r = R ? R[i] : 0,
            u = Math.fround(U[i] + V[i] * h) - r;
          U[i] = r + (u > 0.45 ? 0.45 : u < -0.45 ? -0.45 : u);
        }
        for (let b = 0; b < s.nb; b++)
          for (let a = 0; a < D; a++) {
            const e = s.bu[b][a] - s.brr[b][a];
            s.bvb[b][a] += (-k0 * e - cd * s.bvb[b][a]) * h;
            s.bu[b][a] += s.bvb[b][a] * h;
          } // 뼈: 쉬는 자리 (moveBone · 눌린 모양) 로 용수철
      }
      let mx = 0;
      for (let i = 0; i < nn * 3; i++) mx = Math.max(mx, Math.abs(U[i] - (R ? R[i] : 0)), Math.abs(V[i]) * 0.05);
      for (let b = 0; b < s.nb; b++)
        for (let a = 0; a < 3; a++) mx = Math.max(mx, Math.abs(s.bu[b][a] - s.brr[b][a]), Math.abs(s.bvb[b][a]) * 0.05);
      if (mx < 2e-4) {
        if (R) U.set(R);
        else U.fill(0);
        V.fill(0);
        for (let b = 0; b < s.nb; b++)
          for (let a = 0; a < 3; a++) {
            s.bu[b][a] = s.brr[b][a];
            s.bvb[b][a] = 0;
          }
        s.idle = 1;
      }
      redraw();
    }
    softBusy = busy;
    return busy;
  }
