  function gasValid(k) {
    const G = GSS[k],
      o = objects.get(G.id);
    if (o && o === G.o && o.gas === G) return G;
    GSS[k] = GSS[GSS.length - 1];
    GSS.pop();
    return null;
  } // 기체 오브젝트가 지워졌거나 같은 id 로 바뀌면 기체도 없앰
  const gasAny = dim => GSS.some(G => G.dim === dim);
  function gasStep(dim, B, dt) {
    // 1/60 초씩 · 한 프레임 ≤ 3 (느리면 기체만 느려짐) — 걸었으면 true
    for (let k = GSS.length - 1; k >= 0; k--) gasValid(k);
    if (!gasAny(dim)) return false;
    const H = 1 / 60;
    let acc = (dim === 2 ? gasAcc2 : gasAcc3) + dt,
      sub = Math.floor(acc / H + 1e-9);
    if (sub > 3) {
      sub = 3;
      acc = 3 * H;
    }
    acc -= sub * H;
    if (dim === 2) gasAcc2 = acc;
    else gasAcc3 = acc;
    for (let s = 0; s < sub; s++) for (const G of GSS) if (G.dim === dim) gasSub(G, H, B);
    return sub > 0;
  }
  function gasMake(c, id, p, sz, color, D) {
    const cs = D === 2 ? SFK_CS2 : SFK_CS3,
      N = [1, 1, 1];
    let tot = 1;
    for (let a = 0; a < D; a++) {
      N[a] = Math.ceil(sz[a] / cs - 1e-9);
      if (N[a] < 2) N[a] = 2;
      tot *= N[a];
    }
    const lim = D === 2 ? SFK_MAX2 : SFK_MAX3;
    if (tot > lim)
      throw rt(
        `칸이 너무 많습니다 (${tot} 칸 · 한도 ${lim}) — 상자를 줄이거나 sf.setCell 로 칸을 키우십시오`,
        c.args[1],
      );
    const old = gasOf(id);
    if (old) GSS.splice(GSS.indexOf(old), 1);
    const F = () => new Float32Array(tot),
      U8 = () => new Uint8Array(tot);
    const G = {
      id,
      dim: D,
      cs,
      opac: 1.5,
      buoy: 0.3,
      fade: 0.15,
      swirl: 0.4,
      push: 1,
      wind: [0, 0, 0],
      N,
      nx: N[0],
      ny: N[1],
      nz: N[2],
      sxy: N[0] * N[1],
      n: tot,
      ext: [0, 0, 0],
      lo: [0, 0, 0],
      color,
      hot: color,
      hasHot: 0,
      d: F(),
      T: F(),
      d0: F(),
      T0: F(),
      p: F(),
      dv: F(),
      cm: F(),
      ex: F(),
      exOn: 0,
      sol: U8(),
      out: U8(),
      nb: U8(),
      nc: U8(),
      u: [F(), F(), F()],
      u0: [F(), F(), F()],
      cv: [F(), F(), F()],
      sv: [F(), F(), F()],
      emit: 0,
      ep: [0, 0, 0],
      ev: [0, 0, 0],
      eamt: 0,
      eheat: 0,
      o: null,
      dirty: 1,
    };
    for (let a = 0; a < 3; a++) {
      G.ext[a] = a < D ? N[a] * cs : 0;
      G.lo[a] = a < D ? p[a] - G.ext[a] / 2 : 0;
    }
    GSS.push(G);
    let o;
    if (D === 3) {
      const md = mbNew('gas');
      mbPart(md);
      o = modelPut(id, md, p, [1, 1, 1], color, c);
      if (!boxOn) {
        boxOn = true;
        boxLast = performance.now();
      }
      ojeKick();
    } else {
      camName(id, c);
      const old2 = objects.get(id);
      o = keepRel(old2, {
        id,
        kind: 'none',
        pos: { r: 1, c: 2, d: [p[0], p[1]] },
        scale: { r: 1, c: 2, d: [G.ext[0], G.ext[1]] },
        color,
        vel: velNew(old2),
      });
      objects.set(id, o);
      if (!old2) born(o, c);
      physStart();
    }
    o.gas = G;
    G.o = o;
    redraw();
  }
  const sfkVec = (v, n, D) => {
    if (D === 3) return mat3(v, n);
    if (!v || v.r !== 1 || v.c !== 2) throw rt('matrix[1, 2] 행렬 ([x, y]) 이 필요합니다', n);
    return [v.d[0], v.d[1], 0];
  };
  // 구역 바람 (sf.setWind 여섯 칸 · C 엔진 g08 RWind 와 같은 식): 바람 빠르기 w = √(2q/1.2) · 힘 = q × 넓이 × (상대 빠르기 / w)² · 통과 false = 앞의 몸이 바람 그늘
  const RW = [];
  function rwPrune() {
    const now = performance.now();
    for (let i = RW.length - 1; i >= 0; i--) if (RW[i].until > 0 && now >= RW[i].until) RW.splice(i, 1);
  }
  function rwUp(r, p) {
    let t = 1e300;
    for (let a = 0; a < r.dim; a++) {
      const u = -r.d[a];
      if (u > 1e-12) t = Math.min(t, (r.hi[a] - p[a]) / u);
      else if (u < -1e-12) t = Math.min(t, (r.lo[a] - p[a]) / u);
    }
    return t > 0 ? t : 0;
  }
  function rwSeg(p, u, tm, c, hf, D) {
    let t0 = 1e-6,
      t1 = tm;
    for (let a = 0; a < D; a++) {
      const lo = c[a] - hf[a] - p[a],
        hi = c[a] + hf[a] - p[a];
      if (Math.abs(u[a]) < 1e-12) {
        if (lo > 0 || hi < 0) return false;
        continue;
      }
      let ta = lo / u[a],
        tb = hi / u[a];
      if (ta > tb) {
        const w = ta;
        ta = tb;
        tb = w;
      }
      if (ta > t0) t0 = ta;
      if (tb < t1) t1 = tb;
      if (t0 > t1) return false;
    }
    return true;
  }
  function rwFrac(r, c, hf) {
    let f = 1;
    for (let a = 0; a < r.dim; a++) {
      const s = 2 * hf[a];
      if (s < 1e-9) {
        if (c[a] < r.lo[a] || c[a] > r.hi[a]) return 0;
        continue;
      }
      const o = Math.min(c[a] + hf[a], r.hi[a]) - Math.max(c[a] - hf[a], r.lo[a]);
      if (o <= 0) return 0;
      f *= Math.min(1, o / s);
    }
    return f;
  }
  const rwAny = D => {
    rwPrune();
    return RW.some(r => r.dim === D);
  };
  function rwStep2(dt) {
    // 2D colliders
    if (!rwAny(2) || dt <= 0) return false;
    if (dt > 0.05) dt = 0.05;
    const O = [],
      C = [],
      H = [];
    for (const o of objects.values()) {
      if (!o.col || !live(o) || o.ui) continue;
      const an = (o.angle || 0) * D2R,
        ca = Math.abs(Math.cos(an)),
        sa = Math.abs(Math.sin(an)),
        hx = Math.abs(o.col.size[0]) / 2,
        hy = Math.abs(o.col.size[1]) / 2;
      O.push(o);
      C.push([o.pos.d[0] + o.col.off[0], o.pos.d[1] + o.col.off[1], 0]);
      H.push([ca * hx + sa * hy, sa * hx + ca * hy, 0]);
    }
    let moved = false;
    for (const r of RW) {
      if (r.dim !== 2) continue;
      const u = [-r.d[0], -r.d[1], 0],
        W = r.w * 100;
      for (let i = 0; i < O.length; i++) {
        const o = O[i];
        if (o.anchored) continue;
        const im = colInvM(o, 1);
        if (im >= 1e11) continue;
        const f = rwFrac(r, C[i], H[i]);
        if (f <= 0) continue;
        const vr = W - (o.vel.d[0] * r.d[0] + o.vel.d[1] * r.d[1]);
        if (vr <= 0) continue;
        if (!r.pass) {
          const tm = rwUp(r, C[i]);
          let sh = false;
          for (let j = 0; j < O.length && !sh; j++) if (j !== i) sh = rwSeg(C[i], u, tm, C[j], H[j], 2);
          if (sh) continue;
        }
        const L = (Math.abs(r.d[0]) * 2 * H[i][1] + Math.abs(r.d[1]) * 2 * H[i][0]) / 100,
          x = vr / W,
          dv = Math.min(vr, r.q * L * f * x * x * im * dt * 100);
        o.vel = { r: 1, c: 2, d: [o.vel.d[0] + r.d[0] * dv, o.vel.d[1] + r.d[1] * dv] };
        moved = true;
      }
    }
    return moved;
  }
  function rwBodyBox(o) {
    const m = o.m3,
      c = bodyC(o);
    if (m.body === 2) return [c, [m.brad, m.brad, m.brad]];
    const h = [m.bsize[0] / 2, m.bsize[1] / 2, m.bsize[2] / 2];
    if (m.brot && (m.rot[0] || m.rot[1] || m.rot[2])) {
      const R = rotMat(m.rot),
        g = k => (R.d ? R.d[k] : R[k]);
      return [
        c,
        [0, 1, 2].map(a => Math.abs(g(a * 3)) * h[0] + Math.abs(g(a * 3 + 1)) * h[1] + Math.abs(g(a * 3 + 2)) * h[2]),
      ];
    }
    return [c, h];
  }
  function rwBodies3(B, dt) {
    // jook 몸
    if (!rwAny(3) || !B.length) return false;
    const C = [],
      H = [];
    for (const o of B) {
      const [c, h] = rwBodyBox(o);
      C.push(c);
      H.push(h);
    }
    let moved = false;
    for (const r of RW) {
      if (r.dim !== 3) continue;
      const u = [-r.d[0], -r.d[1], -r.d[2]];
      for (let i = 0; i < B.length; i++) {
        const o = B[i],
          m = o.m3,
          im = bodyInvM(o);
        if (m.btrig || im <= 0 || sbOf(o)) continue;
        const f = rwFrac(r, C[i], H[i]);
        if (f <= 0) continue;
        const bv = bodyV(o);
        const vr = r.w - (bv[0] * r.d[0] + bv[1] * r.d[1] + bv[2] * r.d[2]);
        if (vr <= 0) continue;
        if (!r.pass) {
          const tm = rwUp(r, C[i]);
          let sh = false;
          for (let j = 0; j < B.length && !sh; j++)
            if (j !== i && !B[j].m3.btrig) sh = rwSeg(C[i], u, tm, C[j], H[j], 3);
          if (sh) continue;
        }
        const A =
          m.body === 2
            ? Math.PI * m.brad * m.brad
            : Math.abs(r.d[0]) * 4 * H[i][1] * H[i][2] +
              Math.abs(r.d[1]) * 4 * H[i][0] * H[i][2] +
              Math.abs(r.d[2]) * 4 * H[i][0] * H[i][1];
        const x = vr / r.w,
          dv = Math.min(vr, r.q * A * f * x * x * im * dt);
        for (let a = 0; a < 3; a++) bv[a] += r.d[a] * dv;
        moved = true;
      }
    }
    return moved;
  }
  function rwGas(G, dt) {
    // 기체: 구역 안 칸의 속도를 바람 쪽으로 (그늘은 막힌 칸 뒤 한 줄만 — C 엔진보다 단순)
    const D = G.dim,
      h = G.cs,
      N = [G.nx, G.ny, D === 3 ? G.nz : 1],
      kk = 1 - Math.exp(-4 * dt);
    for (const r of RW) {
      if (r.dim !== D) continue;
      const lo = [0, 0, 0],
        hi = [0, 0, 0];
      let empty = false;
      for (let a = 0; a < D; a++) {
        lo[a] = Math.max(0, Math.ceil((r.lo[a] - G.lo[a]) / h - 0.5));
        hi[a] = Math.min(N[a] - 1, Math.floor((r.hi[a] - G.lo[a]) / h - 0.5));
        if (lo[a] > hi[a]) empty = true;
      }
      if (empty) continue;
      const W = r.w * (D === 2 ? 100 : 1);
      for (let k = lo[2]; k <= hi[2]; k++)
        for (let j = lo[1]; j <= hi[1]; j++)
          for (let i = lo[0]; i <= hi[0]; i++) {
            const c = i + G.nx * j + G.sxy * k;
            if (G.sol[c]) continue;
            if (!r.pass) {
              const pi = Math.round(i - r.d[0]),
                pj = Math.round(j - r.d[1]),
                pk = D === 3 ? Math.round(k - r.d[2]) : k;
              if (
                pi >= 0 &&
                pj >= 0 &&
                pk >= 0 &&
                pi < N[0] &&
                pj < N[1] &&
                pk < N[2] &&
                G.sol[pi + G.nx * pj + G.sxy * pk]
              )
                continue;
            }
            for (let a = 0; a < D; a++) {
              const u = G.u[a];
              u[c] += (W * r.d[a] - u[c]) * kk;
            }
          }
    }
  }
  function sfkCall(c, env, n) {
    const A = c.args,
      num = k => +ev(A[k], env);
    if (!objOn) throw rt(NOOBJ, c);
    const D = ojeOn ? 3 : 2,
      vec = k => sfkVec(ev(A[k], env), A[k], D);
    if (n === 'setGas') {
      const p = vec(0),
        sz = vec(1);
      for (let a = 0; a < D; a++) if (!(sz[a] > 0)) throw rt('크기는 0 보다 큽니다', A[1]);
      const id = idArg(c, 2, env);
      if (!id) throw rt('id 가 비어 있습니다', A[2]);
      gasMake(c, id, p, sz, parseColor(ev(A[3], env), A[3]), D);
      return;
    }
    if (n === 'setCell') {
      const s = num(0);
      if (D === 2) {
        if (!(s >= 2 && s <= 64)) throw rt(`2D 칸 크기는 2 ~ 64 (화소) 입니다 (받은 값: ${fmtAny(s)})`, A[0]);
        SFK_CS2 = s;
      } else {
        if (!(s >= 0.02 && s <= 4)) throw rt(`3D 칸 크기는 0.02 ~ 4 입니다 (받은 값: ${fmtAny(s)})`, A[0]);
        SFK_CS3 = s;
      }
      return;
    }
    if (n === 'setWind' && A.length === 6) {
      // 구역 바람 (C 엔진 g11 와 같은 규칙)
      const p1 = vec(0),
        p2 = vec(1),
        d = vec(2),
        L = Math.hypot(...d),
        q = num(3),
        ms = num(4),
        pass = !!ev(A[5], env);
      if (!(L > 1e-9) || !isFinite(L)) throw rt('방향이 0 입니다 (바람이 부는 쪽 벡터)', A[2]);
      if (!(q >= 0 && q <= 100000))
        throw rt(`강도는 0 ~ 100000 (바람의 압력 · 1 넓이에 강도만큼의 힘) 입니다 (받은 값: ${fmtAny(q)})`, A[3]);
      if (!(ms >= 0 && ms <= 86400000))
        throw rt(`지속은 0 ~ 86400000 ms 입니다 (0 = 영원히) (받은 값: ${fmtAny(ms)})`, A[4]);
      rwPrune();
      if (q <= 0) return;
      if (RW.length >= 64) RW.shift();
      const r = {
        dim: D,
        q,
        w: Math.sqrt((2 * q) / 1.2),
        pass,
        until: ms > 0 ? performance.now() + ms : 0,
        lo: [0, 0, 0],
        hi: [0, 0, 0],
        d: [0, 0, 0],
      };
      for (let a = 0; a < D; a++) {
        r.lo[a] = Math.min(p1[a], p2[a]);
        r.hi[a] = Math.max(p1[a], p2[a]);
        r.d[a] = d[a] / L;
      }
      RW.push(r);
      if (D === 3) {
        if (!boxOn) {
          boxOn = true;
          boxLast = performance.now();
        }
        ojeKick();
      } else physStart();
      return;
    }
    const id = idArg(c, 0, env),
      G = gasOf(id);
    if (!G) throw rt(`기체 '${id}' 이(가) 없습니다 (sf.setGas 로 먼저 만드십시오)`, A[0]);
    if (G.dim !== D) throw rt(`기체 '${id}' 은(는) ${G.dim}D 장면에서 만들었습니다`, A[0]);
    if (n === 'emit') {
      const ep = vec(1),
        evv = vec(2),
        a = num(3),
        t = num(4);
      if (!(a >= 0 && a <= 100)) throw rt(`양은 0 ~ 100 (초당 밀도) 입니다 (받은 값: ${fmtAny(a)})`, A[3]);
      if (!(t >= 0 && t <= 1)) throw rt(`열은 0 ~ 1 입니다 (0 = 찬 연기 · 1 = 불꽃) (받은 값: ${fmtAny(t)})`, A[4]);
      G.ep = ep;
      G.ev = evv;
      G.eamt = a;
      G.eheat = t;
      G.emit = 1;
      return;
    }
    if (n === 'stopEmit') {
      G.emit = 0;
      return;
    }
    if (n === 'puff') {
      const p = vec(1),
        a = num(2),
        pw = num(3);
      if (!(a >= 0 && a <= 100)) throw rt(`양은 0 ~ 100 입니다 (받은 값: ${fmtAny(a)})`, A[2]);
      if (!(pw >= 0 && pw <= 1000))
        throw rt(
          `힘은 0 ~ 1000 (가운데에서 밖으로 · 세계 단위 /초 · 2D 는 화소 /초 ÷ 10) 입니다 (받은 값: ${fmtAny(pw)})`,
          A[3],
        );
      const r = 3,
        sp = pw * (D === 2 ? 10 : 1);
      gSplat(G, p, r, a, pw > 0 ? 0.6 : 0, null, 0);
      if (sp > 0) {
        // 팽창 (발산) 으로 — 압력을 풀면 상자 전체에 밖으로 흐름이 생김 (반지름 끝에서 속도 ≈ 힘 · 0.15 초쯤)
        const q = gCell(G, p),
          e0 = ((D === 2 ? 2 : 3) * sp) / (r * G.cs);
        for (let kz = 0; kz < G.nz; kz++)
          for (let j = 0; j < G.ny; j++)
            for (let i = 0; i < G.nx; i++) {
              const dx = i - q[0],
                dy = j - q[1],
                dz = D === 3 ? kz - q[2] : 0,
                r2 = dx * dx + dy * dy + dz * dz;
              if (r2 > r * r) continue;
              G.ex[i + G.nx * j + G.sxy * kz] += e0;
            }
        G.exOn = 1;
        gBlast(G, p, r * G.cs, sp);
      }
      G.dirty = 1;
      redraw();
      return;
    }
    if (n === 'setGasFlow') {
      const b = num(1),
        f = num(2),
        s = num(3);
      if (!(b >= -1 && b <= 1)) throw rt(`부력은 -1 ~ 1 입니다 (음수 = 가라앉음) (받은 값: ${fmtAny(b)})`, A[1]);
      if (!(f >= 0 && f <= 1)) throw rt(`사라짐은 0 ~ 1 입니다 (0 = 그대로 남음) (받은 값: ${fmtAny(f)})`, A[2]);
      if (!(s >= 0 && s <= 1)) throw rt(`소용돌이는 0 ~ 1 입니다 (받은 값: ${fmtAny(s)})`, A[3]);
      G.buoy = b;
      G.fade = f;
      G.swirl = s;
      return;
    }
    if (n === 'setWind') {
      G.wind = vec(1);
      return;
    }
    if (n === 'setHotColor') {
      G.hot = parseColor(ev(A[1], env), A[1]);
      G.hasHot = 1;
      G.dirty = 1;
      return;
    }
    if (n === 'setPush') {
      const k = num(1);
      if (!(k >= 0 && k <= 10)) throw rt(`미는 힘은 0 ~ 10 입니다 (0 = 몸을 밀지 않음) (받은 값: ${fmtAny(k)})`, A[1]);
      G.push = k;
      return;
    }
    if (n === 'setOpacity') {
      const k = num(1);
      if (!(k >= 0 && k <= 10)) throw rt(`짙기는 0 ~ 10 입니다 (받은 값: ${fmtAny(k)})`, A[1]);
      G.opac = k;
      G.dirty = 1;
      redraw();
      return;
    }
    throw rt(`SteamFunk 에 '${c.name}' 명령어가 없습니다`, c);
  }
  function sfkQuery(e, env) {
    // sf.density("id", 자리) · sf.total("id")
    const G = gasOf(String(ev(e.args[0], env)));
    if (!G) return 0;
    if (e.name === 'total') {
      let s = 0;
      const d = G.d;
      for (let c = 0; c < G.n; c++) s += d[c];
      return (s * Math.pow(G.cs, G.dim)) / (G.dim === 2 ? 10000 : 1);
    }
    const p = sfkVec(ev(e.args[1], env), e.args[1], G.dim),
      q = gCell(G, p);
    return gSample(G, G.d, q[0], q[1], q[2], 0);
  }
