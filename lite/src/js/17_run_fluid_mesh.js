  // 등치면 (marching tetrahedra · oje.c 의 m3_iso 와 같음) — 칸마다 0–7 대각선을 같이 쓰는 사면체 6 개
  const ISO_TET = [
    [0, 1, 3, 7],
    [0, 3, 2, 7],
    [0, 2, 6, 7],
    [0, 6, 4, 7],
    [0, 4, 5, 7],
    [0, 5, 1, 7],
  ];
  function isoV(p, q, a, b, iso) {
    let t = Math.abs(b - a) > 1e-12 ? (iso - a) / (b - a) : 0.5;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return [p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t, p[2] + (q[2] - p[2]) * t];
  }
  function isoTri(out, a, b, c, inn) {
    if (out.length >= FLU_TRI * 3) return;
    const u = [b[0] - a[0], b[1] - a[1], b[2] - a[2]],
      v = [c[0] - a[0], c[1] - a[1], c[2] - a[2]],
      nr = cross3(u, v);
    if (dot3(nr, nr) < 1e-24) return;
    const d = [inn[0] - (a[0] + b[0] + c[0]) / 3, inn[1] - (a[1] + b[1] + c[1]) / 3, inn[2] - (a[2] + b[2] + c[2]) / 3],
      flip = dot3(nr, d) > 0;
    out.push(a, flip ? c : b, flip ? b : c);
  }
  function m3Iso(f, nx, ny, nz, iso, org, cs) {
    const out = [],
      sy = nx,
      sz = nx * ny,
      fv = new Float64Array(8),
      P = [
        [0, 0, 0],
        [0, 0, 0],
        [0, 0, 0],
        [0, 0, 0],
        [0, 0, 0],
        [0, 0, 0],
        [0, 0, 0],
        [0, 0, 0],
      ];
    for (let z = 0; z + 1 < nz; z++)
      for (let y = 0; y + 1 < ny; y++)
        for (let x = 0; x + 1 < nx; x++) {
          const o = x + nx * (y + ny * z);
          fv[0] = f[o];
          fv[1] = f[o + 1];
          fv[2] = f[o + sy];
          fv[3] = f[o + sy + 1];
          fv[4] = f[o + sz];
          fv[5] = f[o + sz + 1];
          fv[6] = f[o + sz + sy];
          fv[7] = f[o + sz + sy + 1];
          let in8 = 0;
          for (let c = 0; c < 8; c++) if (fv[c] > iso) in8++;
          if (in8 === 0 || in8 === 8) continue;
          for (let c = 0; c < 8; c++) {
            P[c] = [
              org[0] + (x + (c & 1)) * cs,
              org[1] + (y + ((c >> 1) & 1)) * cs,
              org[2] + (z + ((c >> 2) & 1)) * cs,
            ];
          }
          for (const T of ISO_TET) {
            const I = [],
              O = [];
            for (const id of T) (fv[id] > iso ? I : O).push(id);
            if (!I.length || I.length === 4) continue;
            const inn = [0, 0, 0];
            for (const k of I) for (let q = 0; q < 3; q++) inn[q] += P[k][q] / I.length;
            if (I.length === 1 || I.length === 3) {
              const s = I.length === 1 ? I[0] : O[0],
                R = I.length === 1 ? O : I;
              isoTri(
                out,
                isoV(P[s], P[R[0]], fv[s], fv[R[0]], iso),
                isoV(P[s], P[R[1]], fv[s], fv[R[1]], iso),
                isoV(P[s], P[R[2]], fv[s], fv[R[2]], iso),
                inn,
              );
            } else {
              const e0 = isoV(P[I[0]], P[O[0]], fv[I[0]], fv[O[0]], iso),
                e1 = isoV(P[I[0]], P[O[1]], fv[I[0]], fv[O[1]], iso),
                e2 = isoV(P[I[1]], P[O[1]], fv[I[1]], fv[O[1]], iso),
                e3 = isoV(P[I[1]], P[O[0]], fv[I[1]], fv[O[0]], iso);
              isoTri(out, e0, e1, e2, inn);
              isoTri(out, e0, e2, e3, inn);
            }
            if (out.length >= FLU_TRI * 3) return out;
          }
        }
    return out;
  }
  function fluMesh(F) {
    // 입자 → 장 (격자) → 등치면 삼각형 → 모델 (오브젝트 자리 P 기준)
    const md = F.md,
      pt = md.p[0];
    if (!F.n) {
      md.v = [];
      pt.t = [];
      pt.uv = [];
      md.rad = 0;
      return;
    }
    const lo = [1e30, 1e30, 1e30],
      hi = [-1e30, -1e30, -1e30],
      Rs = 2 * F.sp,
      X = F.x;
    for (let i = 0; i < F.n; i++)
      for (let a = 0; a < 3; a++) {
        const v = X[i * 3 + a];
        if (v < lo[a]) lo[a] = v;
        if (v > hi[a]) hi[a] = v;
      }
    let cs = 1.0 * F.sp;
    const N = [0, 0, 0]; // 실행기는 0.7 × 간격 — Lite 는 캔버스 2D 로 삼각형을 하나씩 그려서 덜 잘게 (삼각형 약 절반)
    for (let a = 0; a < 3; a++) {
      lo[a] -= Rs + cs;
      hi[a] += Rs + cs;
    }
    for (;;) {
      let tot = 1;
      for (let a = 0; a < 3; a++) {
        N[a] = Math.ceil((hi[a] - lo[a]) / cs) + 1;
        tot *= N[a];
      }
      if (tot <= 72 * 72 * 72) break;
      cs *= 1.25;
    }
    const tot = N[0] * N[1] * N[2];
    if (!F.fld || F.fld.length < tot) F.fld = new Float32Array(tot);
    else F.fld.fill(0, 0, tot);
    const fld = F.fld,
      iR = 1 / (Rs * Rs);
    let Rc = Math.ceil(Rs / cs);
    if (Rc > 7) Rc = 7;
    const D = [new Float64Array(15), new Float64Array(15), new Float64Array(15)],
      c0 = [0, 0, 0];
    for (let i = 0; i < F.n; i++) {
      for (let a = 0; a < 3; a++) {
        c0[a] = Math.round((X[i * 3 + a] - lo[a]) / cs);
        for (let k = -Rc; k <= Rc; k++) {
          const d = lo[a] + (c0[a] + k) * cs - X[i * 3 + a];
          D[a][k + Rc] = d * d * iR;
        }
      }
      for (let z = -Rc; z <= Rc; z++) {
        const zz = c0[2] + z;
        if (zz < 0 || zz >= N[2]) continue;
        const qz = 1 - D[2][z + Rc];
        if (qz <= 0) continue;
        for (let y = -Rc; y <= Rc; y++) {
          const yy = c0[1] + y;
          if (yy < 0 || yy >= N[1]) continue;
          const qy = qz - D[1][y + Rc];
          if (qy <= 0) continue;
          const row = N[0] * (yy + N[1] * zz);
          for (let x = -Rc; x <= Rc; x++) {
            const xx = c0[0] + x;
            if (xx < 0 || xx >= N[0]) continue;
            const q = qy - D[0][x + Rc];
            if (q > 0) fld[row + xx] += q * q * q;
          }
        }
      }
    }
    const tri = m3Iso(fld, N[0], N[1], N[2], F.fI, lo, cs),
      nt = tri.length / 3,
      P = F.P;
    md.v = tri.map(v => [v[0] - P[0], v[1] - P[1], v[2] - P[2]]);
    pt.t = new Array(nt);
    pt.uv = new Array(nt);
    for (let k = 0; k < nt; k++) {
      pt.t[k] = [k * 3, k * 3 + 1, k * 3 + 2];
      pt.uv[k] = [0, 0, 0, 0, 0, 0];
    }
    md.rad = 0;
  }
  function fluValid(k) {
    const F = FLS[k],
      o = objects.get(F.id);
    if (o && live(o) && o.kind === 'm3d' && o.m3 && o.m3.model === F.md) return F;
    FLS[k] = FLS[FLS.length - 1];
    FLS.pop();
    return null;
  }
  let fluAcc = 0;
  function fluStep(B, dt) {
    // boxStep 끝에서: 1/60 초씩 (한 프레임 ≤ 4 · 느리면 액체만 느려짐)
    for (let k = FLS.length - 1; k >= 0; k--) fluValid(k);
    if (!FLS.length) return false;
    const HZ = 60;
    fluAcc += dt;
    let sub = Math.floor(fluAcc * HZ + 1e-9);
    if (sub > 4) {
      sub = 4;
      fluAcc = 4 / HZ;
    }
    fluAcc -= sub / HZ;
    const h = 1 / HZ;
    if (!sub) return false;
    for (let s = 0; s < sub; s++) {
      bcFill(B);
      for (const F of FLS) {
        const m = F.ten > 0.5 ? 2 : 1;
        for (let q = 0; q < m; q++) fluSub(F, B, h / m);
      }
    } // 표면장력이 세면 (수은) 반 걸음씩 둘
    for (const F of FLS) fluMesh(F);
    return true;
  }
  function fluMake(c, id, p, sz, color) {
    let F = fluOf(id);
    if (!F) {
      F = {
        id,
        cap: 0,
        n: 0,
        G: [0, 0, 0],
        glo: [0, 0, 0],
        reord: 0,
        visc: 0.1,
        ten: 0.3,
        dens: 1,
        pour: 0,
        spn: 0,
        acc: 0,
        ep: [0, 0, 0],
        ev: [0, 0, 0],
        rate: 0,
        P: [0, 0, 0],
      };
      F.md = mbNew('liquid');
      mbPart(F.md);
      FLS.push(F);
    }
    F.sp = FLU_SP;
    fluCalib(F);
    F.mass = F.dens * F.sp * F.sp * F.sp; // 입자 하나의 질량 = 밀도 × 간격³
    F.P = p.slice();
    F.color = color;
    modelPut(id, F.md, p, [1, 1, 1], color, c);
    F.n = 0;
    F.pour = 0;
    F.acc = 0;
    const nx = Math.floor(sz[0] / F.sp + 1e-9),
      ny = Math.floor(sz[1] / F.sp + 1e-9),
      nz = Math.floor(sz[2] / F.sp + 1e-9),
      want = nx * ny * nz;
    if (want > FLU_MAX)
      throw rt(
        `입자가 너무 많습니다 (${want} 개 · 한도 ${FLU_MAX}) — 상자를 줄이거나 fl.setSpacing 을 키우십시오`,
        c.args[1],
      );
    fluGrow(F, want > 0 ? want : 1);
    for (let z = 0; z < nz; z++)
      for (let y = 0; y < ny; y++)
        for (let x = 0; x < nx; x++) {
          const i = F.n++,
            q = i * 3;
          F.x[q] = p[0] - sz[0] / 2 + (x + 0.5) * F.sp + (Math.random() - 0.5) * 0.01 * F.sp;
          F.x[q + 1] = p[1] - sz[1] / 2 + (y + 0.5) * F.sp;
          F.x[q + 2] = p[2] - sz[2] / 2 + (z + 0.5) * F.sp + (Math.random() - 0.5) * 0.01 * F.sp;
          F.v[q] = F.v[q + 1] = F.v[q + 2] = 0;
        }
    fluMesh(F);
    if (!boxOn) {
      boxOn = true;
      boxLast = performance.now();
    }
    ojeKick();
  }
  function fluMat(c, env) {
    // jook.setObjMaterialAs("액체", "머티리얼") — 밀도 · 점성 · 표면장력
    const F = fluOf(idArg(c, 0, env)),
      t = matOf(c, env, 1);
    F.visc = t.fl ? t.fvisc : 0.1;
    F.ten = t.fl ? t.ften : 0.3;
    F.dens = t.d;
    F.mass = t.d * F.sp * F.sp * F.sp;
  }
  function fluCall(c, env, n) {
    const A = c.args,
      num = k => +ev(A[k], env);
    if (!objOn) throw rt(NOOBJ, c);
    if (n === 'setLiquid') {
      const p = mat3(ev(A[0], env), A[0]),
        sz = mat3(ev(A[1], env), A[1]);
      if (!sz.every(v => v >= 0)) throw rt('크기는 0 이상입니다', A[1]);
      fluMake(c, idArg(c, 2, env), p, sz, parseColor(ev(A[3], env), A[3]));
      return;
    }
    if (n === 'setSpacing') {
      const s = num(0);
      if (!(s >= 0.01 && s <= 1)) throw rt(`입자 간격은 0.01 ~ 1 입니다 (받은 값: ${fmtAny(s)})`, A[0]);
      FLU_SP = s;
      return;
    }
    if (n === 'setFluidMate') {
      const t = matOf(c, env, 0),
        v = num(1),
        s = num(2);
      if (!(v >= 0 && v <= 1)) throw rt(`점성은 0 ~ 1 입니다 (받은 값: ${fmtAny(v)})`, A[1]);
      if (!(s >= 0 && s <= 1)) throw rt(`표면장력은 0 ~ 1 입니다 (받은 값: ${fmtAny(s)})`, A[2]);
      t.fl = 1;
      t.fvisc = v;
      t.ften = s;
      return;
    }
    const id = idArg(c, 0, env),
      F = fluOf(id);
    if (!F) throw rt(`액체 '${id}' 이(가) 없습니다 (fl.setLiquid 로 먼저 만드십시오 · 빈 액체 = 크기 [0, 0, 0])`, A[0]);
    if (n === 'pour') {
      F.ep = mat3(ev(A[1], env), A[1]);
      F.ev = mat3(ev(A[2], env), A[2]);
      const r = num(3);
      if (!(r > 0 && r <= 20000)) throw rt(`초당 개수는 0 보다 크고 20000 이하입니다 (받은 값: ${fmtAny(r)})`, A[3]);
      F.rate = r;
      F.pour = 1;
      if (!boxOn) {
        boxOn = true;
        boxLast = performance.now();
      }
      ojeKick();
      return;
    }
    if (n === 'stopPour') {
      F.pour = 0;
      F.acc = 0;
      return;
    }
    throw rt(`Fluwery 에 '${c.name}' 명령어가 없습니다`, c);
  }
  function fluCount(e, env) {
    const F = fluOf(String(ev(e.args[0], env)));
    return F ? F.n : 0;
  }
