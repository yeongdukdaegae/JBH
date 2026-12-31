  // Fluwery — 액체 (0.9.4 · Use Fluwery call fl; · obJector 하위 · PBF 입자 · 표면 = 등치면) — 실행기 gfx.c 의 Flu · fluSub · fluMesh 와 같음
  const FLS = [];
  let FLU_SP = 0.12;
  const FLU_NB = 64,
    FLU_MAX = 16000,
    FLU_TRI = 60000;
  const fluOf = id => FLS.find(F => F.id === id) || null;
  const fluW = (F, r2) => {
    if (r2 >= F.h2) return 0;
    const q = F.h2 - r2;
    return F.kp * q * q * q;
  };
  const fluG = (F, r) => {
    if (r >= F.h || r <= 1e-12) return 0;
    const q = F.h - r;
    return F.kg * q * q;
  };
  function fluGrow(F, need) {
    if (need <= F.cap) return;
    let c = F.cap || 256;
    while (c < need) c *= 2;
    if (c > FLU_MAX) c = FLU_MAX;
    const g = (a, k, T) => {
      const b = new T(k * c);
      if (a) b.set(a.subarray(0, Math.min(a.length, b.length)));
      return b;
    };
    F.x = g(F.x, 3, Float64Array);
    F.xp = g(F.xp, 3, Float64Array);
    F.v = g(F.v, 3, Float64Array);
    F.dp = g(F.dp, 3, Float64Array);
    F.lam = g(F.lam, 1, Float64Array);
    F.rho = g(F.rho, 1, Float64Array);
    F.nbr = new Int32Array(FLU_NB * c);
    F.pw = new Float32Array(FLU_NB * c);
    F.pg = new Float32Array(FLU_NB * c);
    F.pr = new Float32Array(FLU_NB * c);
    F.nn = new Uint8Array(c);
    F.hc = new Int32Array(c);
    F.hs = new Int32Array(c);
    F.cap = c;
  }
  function fluCalib(F) {
    // 간격 sp 의 격자 가운데 입자의 밀도 = 정지 밀도 · 완화 ε · 표면 등치값
    F.h = 1.8 * F.sp;
    F.h2 = F.h * F.h;
    F.kp = 315 / (64 * Math.PI * Math.pow(F.h, 9));
    F.kg = -45 / (Math.PI * Math.pow(F.h, 6));
    let r0 = 0,
      g2 = 0;
    const R = 3;
    for (let z = -R; z <= R; z++)
      for (let y = -R; y <= R; y++)
        for (let x = -R; x <= R; x++) {
          const d2 = (x * x + y * y + z * z) * F.sp * F.sp;
          r0 += fluW(F, d2);
          const g = fluG(F, Math.sqrt(d2));
          g2 += g * g;
        }
    F.rho0 = r0;
    F.eps = (0.15 * g2) / (r0 * r0);
    F.wq = fluW(F, 0.04 * F.h * F.h);
    const Rs = 2 * F.sp;
    let fc = 0;
    for (let z = -R; z <= R; z++)
      for (let y = -R; y <= R; y++)
        for (let x = -R; x <= R; x++) {
          const d2 = ((x + 0.5) * (x + 0.5) + (y + 0.5) * (y + 0.5) + (z + 0.5) * (z + 0.5)) * F.sp * F.sp,
            q = 1 - d2 / (Rs * Rs);
          if (q > 0) fc += q * q * q;
        }
    F.fI = 0.5 * fc;
  }
  const fluKey = (F, x, y, z) => (F.hmask ? HK(x, y, z) & F.hmask : x + F.G[0] * (y + F.G[1] * z));
  const FRG = new Int32Array(250);
  function fluRanges(F, c, R) {
    // 둘레 칸의 입자 차례 구간들 (FRG 에 [시작, 끝] 쌍) → 구간 수
    let k = 0;
    if (F.hmask) {
      if (R > 2) R = 2;
      const seen = [];
      for (let z = c[2] - R; z <= c[2] + R; z++)
        for (let y = c[1] - R; y <= c[1] + R; y++)
          for (let x = c[0] - R; x <= c[0] + R; x++) {
            const h = fluKey(F, x, y, z);
            if (seen.includes(h)) continue;
            seen.push(h);
            if (F.ho[h] < F.ho[h + 1]) {
              FRG[k * 2] = F.ho[h];
              FRG[k * 2 + 1] = F.ho[h + 1];
              k++;
            }
          }
      return k;
    }
    const G = F.G,
      x0 = c[0] - R < 0 ? 0 : c[0] - R,
      x1 = c[0] + R >= G[0] ? G[0] - 1 : c[0] + R;
    if (x0 > x1) return 0;
    for (let z = c[2] - R; z <= c[2] + R; z++) {
      if (z < 0 || z >= G[2]) continue;
      for (let y = c[1] - R; y <= c[1] + R; y++) {
        if (y < 0 || y >= G[1]) continue;
        const row = G[0] * (y + G[1] * z),
          s0 = F.ho[row + x0],
          s1 = F.ho[row + x1 + 1];
        if (s0 < s1) {
          FRG[k * 2] = s0;
          FRG[k * 2 + 1] = s1;
          k++;
        }
      }
    }
    return k;
  }
  const FC = [0, 0, 0];
  function fluCellOf(F, P, o) {
    for (let a = 0; a < 3; a++) {
      let c = Math.floor((P[o + a] - F.glo[a]) * F.gih);
      if (!F.hmask) {
        if (c < 0) c = 0;
        if (c >= F.G[a]) c = F.G[a] - 1;
      }
      FC[a] = c;
    }
    return FC;
  }
  function fluNeigh(F) {
    // 칸 크기 h 의 격자 (액체를 감싸는 상자 · 세어 늘어놓기 · 넓게 흩어지면 해시) → 입자마다 이웃 목록
    const n = F.n,
      X = F.xp,
      lo = [1e30, 1e30, 1e30],
      hi = [-1e30, -1e30, -1e30];
    for (let i = 0; i < n; i++)
      for (let a = 0; a < 3; a++) {
        const v = X[i * 3 + a];
        if (v < lo[a]) lo[a] = v;
        if (v > hi[a]) hi[a] = v;
      }
    F.gih = 1 / F.h;
    let tot = 1;
    for (let a = 0; a < 3; a++) {
      F.G[a] = Math.floor((hi[a] - lo[a]) * F.gih) + 1;
      tot *= F.G[a];
      F.glo[a] = lo[a];
    }
    F.hmask = 0;
    if (tot > 8 * n + 4096) {
      let hs = 1;
      while (hs < 2 * n) hs *= 2;
      F.hmask = hs - 1;
      tot = hs;
    }
    if (!F.ho || F.ho.length < tot + 2) F.ho = new Int32Array(tot + 2);
    else F.ho.fill(0, 0, tot + 1);
    for (let i = 0; i < n; i++) {
      const c = fluCellOf(F, X, i * 3);
      F.hc[i] = fluKey(F, c[0], c[1], c[2]);
      F.ho[F.hc[i] + 1]++;
    }
    for (let k = 0; k < tot; k++) F.ho[k + 1] += F.ho[k];
    if (!F.fill || F.fill.length < tot) F.fill = new Int32Array(tot);
    F.fill.set(F.ho.subarray(0, tot));
    for (let i = 0; i < n; i++) F.hs[F.fill[F.hc[i]]++] = i;
    if (++F.reord >= 16) {
      // 가끔 입자를 칸 차례로 다시 늘어놓음 (캐시)
      F.reord = 0;
      const t = F.dp;
      for (const A of [F.x, F.xp, F.v]) {
        for (let s = 0; s < n; s++) {
          const j = F.hs[s] * 3;
          t[s * 3] = A[j];
          t[s * 3 + 1] = A[j + 1];
          t[s * 3 + 2] = A[j + 2];
        }
        A.set(t.subarray(0, n * 3));
      }
      const hc2 = new Int32Array(n);
      for (let s = 0; s < n; s++) hc2[s] = F.hc[F.hs[s]];
      F.hc.set(hc2);
      for (let s = 0; s < n; s++) F.hs[s] = s;
    }
    const h2 = F.h * F.h;
    for (let i = 0; i < n; i++) {
      const p = i * 3,
        c = fluCellOf(F, X, p),
        base = i * FLU_NB;
      let cnt = 0;
      const nr = fluRanges(F, c, 1);
      for (let t = 0; t < nr && cnt < FLU_NB; t++)
        for (let s = FRG[t * 2]; s < FRG[t * 2 + 1] && cnt < FLU_NB; s++) {
          const j = F.hs[s];
          if (j === i) continue;
          const q = j * 3,
            d0 = X[q] - X[p],
            d1 = X[q + 1] - X[p + 1],
            d2 = X[q + 2] - X[p + 2];
          if (d0 * d0 + d1 * d1 + d2 * d2 < h2) F.nbr[base + cnt++] = j;
        }
      F.nn[i] = cnt;
    }
  }
  function fluSolid(F, B, h, fin) {
    // jook 몸 · 고무막 · 소프트바디 입자와 서로 밀어냄
    const pr = 0.5 * F.sp,
      ip = F.mass > 0 ? 1 / F.mass : 0,
      nb = B.length,
      X = F.xp,
      XO = F.x;
    for (let i = 0; i < F.n; i++) {
      const xo = i * 3;
      for (let j = 0; j < nb; j++) {
        const k = BCC[j];
        if (k.skip || !pbHitC(k, X, xo, pr)) continue;
        const nr = [PB_N[0], PB_N[1], PB_N[2]];
        let dep = PB_DEP;
        if (!k.ball && dep > pr) {
          // 가운데가 상자 안: 들어온 쪽 면으로 (바닥에 붙은 벽 밑으로 새지 않게)
          const l = mvRT(k.R, [X[xo] - k.c[0], X[xo + 1] - k.c[1], X[xo + 2] - k.c[2]]),
            lq = mvRT(k.R, [XO[xo] - k.c[0], XO[xo + 1] - k.c[1], XO[xo + 2] - k.c[2]]);
          let ax = -1,
            best = 0;
          for (let a = 0; a < 3; a++) {
            const o = Math.abs(lq[a]) - k.h[a];
            if (o > best) {
              best = o;
              ax = a;
            }
          }
          if (ax >= 0) {
            const s = lq[ax] < 0 ? -1 : 1,
              nl = [0, 0, 0];
            nl[ax] = s;
            dep = k.h[ax] + pr - l[ax] * s;
            const w = mvR(k.R, nl);
            nr[0] = w[0];
            nr[1] = w[1];
            nr[2] = w[2];
          }
        }
        const bv = bodyV(k.o);
        let vn = 0;
        for (let a = 0; a < 3; a++) vn += ((X[xo + a] - XO[xo + a]) / h - bv[a]) * nr[a];
        const w = ip + k.im;
        for (let a = 0; a < 3; a++) X[xo + a] += nr[a] * dep;
        if (fin && vn < -1 && k.im > 0 && ip > 0) {
          const jn = -(vn + 1) / w;
          for (let a = 0; a < 3; a++) bv[a] -= nr[a] * jn * k.im;
        } // 튀기는 것만 (받치는 힘은 부력)
      }
      if (fin)
        for (const M of MBS) {
          if (X[xo + 1] > M.y0 + 3 * (M.w + M.d) || X[xo + 1] < M.y0 - 3 * (M.w + M.d)) continue;
          mbRange(M, X[xo], X[xo + 1], X[xo + 2], pr + M.pr);
          for (let jj = MBR[2]; jj <= MBR[3]; jj++)
            for (let ii = MBR[0]; ii <= MBR[1]; ii++) {
              const a = ii + jj * (M.nx + 1);
              ppHit(X, xo, ip, M.x, a * 3, M.pin[a] ? 0 : M.im, pr + M.pr);
            }
        }
    }
    if (!F.n || !fin) return;
    const ih = F.gih;
    for (let j = 0; j < nb; j++) {
      // 소프트바디: 겉 입자마다 둘레 칸의 액체 입자
      const b = sbOf(B[j]);
      if (!b) continue;
      const rr = pr + b.pr,
        R = Math.ceil(rr * ih),
        c = [0, 0, 0];
      for (let p = 0; p < b.np; p++) {
        if (!b.surf[p]) continue;
        let out = false;
        for (let a = 0; a < 3; a++) {
          c[a] = Math.floor((b.x[p * 3 + a] - F.glo[a]) * ih);
          if (!F.hmask && (c[a] + R < 0 || c[a] - R >= F.G[a])) out = true;
        }
        if (out) continue;
        const nr = fluRanges(F, c, R);
        for (let t = 0; t < nr; t++)
          for (let s = FRG[t * 2]; s < FRG[t * 2 + 1]; s++) ppHit(X, F.hs[s] * 3, ip, b.x, p * 3, b.im, rr);
      }
    }
  }
  function fluBuoy(F, B, h) {
    // 아르키메데스: 몸 둘레 물 높이 아래로 잠긴 몫 (4×4×4 점) → 액체 밀도 × 잠긴 부피 × g 위로 + 액체 속도 쪽 끌림
    const g = BOX_G * boxGrav,
      X = F.xp;
    for (let j = 0; j < B.length; j++) {
      const k = BCC[j];
      if (k.skip || k.im <= 0) continue;
      const R = k.rad + 2 * F.h,
        vf = [0, 0, 0];
      let top = -1e30,
        sw = 0,
        lo = 1e30;
      for (let i = 0; i < F.n; i++) {
        const dx = X[i * 3] - k.c[0],
          dz = X[i * 3 + 2] - k.c[2];
        if (dx * dx + dz * dz > R * R || F.nn[i] < 8) continue;
        const y = X[i * 3 + 1];
        if (y > top) top = y;
        if (y < lo) lo = y;
        if (Math.abs(y - k.c[1]) < k.rad + F.h) {
          sw++;
          for (let a = 0; a < 3; a++) vf[a] += F.v[i * 3 + a];
        }
      }
      if (top < -1e29) continue;
      top += 0.5 * F.sp;
      let fr = 0,
        cnt = 0;
      const N = 4;
      for (let z = 0; z < N; z++)
        for (let y = 0; y < N; y++)
          for (let x = 0; x < N; x++) {
            const l = [((x + 0.5) / N) * 2 - 1, ((y + 0.5) / N) * 2 - 1, ((z + 0.5) / N) * 2 - 1];
            let w;
            if (k.ball) {
              if (dot3(l, l) > 1) continue;
              w = [l[0] * k.rad, l[1] * k.rad, l[2] * k.rad];
            } else w = mvR(k.R, [l[0] * k.h[0], l[1] * k.h[1], l[2] * k.h[2]]);
            const py = k.c[1] + w[1];
            cnt++;
            if (py < top && py > lo - F.sp) fr++;
          }
      if (!cnt || fr <= 0) continue;
      fr /= cnt;
      if (sw > 0) for (let a = 0; a < 3; a++) vf[a] /= sw;
      const V = k.ball ? (4 / 3) * Math.PI * k.rad * k.rad * k.rad : 8 * k.h[0] * k.h[1] * k.h[2],
        bv = bodyV(k.o);
      bv[1] += F.dens * V * fr * g * k.im * h;
      const dr = 1 - Math.exp(-h * (1.5 + 6 * F.visc) * fr * F.dens * V * k.im);
      for (let a = 0; a < 3; a++) bv[a] += (vf[a] - bv[a]) * dr;
    }
  }
  function fluSub(F, B, h) {
    const g = BOX_G * boxGrav,
      nb = B.length;
    if (F.pour && F.n < FLU_MAX) {
      // 붓기: 붓는 방향에 수직인 작은 원판에서 입자를 냄 (해바라기 꼴 · 흐르는 쪽으로 나눠 놓음)
      F.acc += F.rate * h;
      const d = F.ev.slice();
      let L = Math.hypot(d[0], d[1], d[2]);
      if (L < 1e-9) {
        d[0] = 0;
        d[1] = -1;
        d[2] = 0;
        L = 1;
      }
      for (let a = 0; a < 3; a++) d[a] /= L;
      const t = [Math.abs(d[1]) < 0.9 ? 0 : 1, Math.abs(d[1]) < 0.9 ? 1 : 0, 0];
      let u = cross3(d, t);
      const ul = Math.hypot(u[0], u[1], u[2]);
      u = u.map(v => v / ul);
      const w = cross3(d, u);
      let k = 0;
      const tot = Math.floor(F.acc);
      while (F.acc >= 1 && F.n < FLU_MAX) {
        F.acc -= 1;
        fluGrow(F, F.n + 1);
        const i = F.n++;
        F.spn++;
        const an = F.spn * 2.39996323,
          rr = 1.2 * F.sp * Math.sqrt(((F.spn % 7) + 0.5) / 7),
          along = (L * h * (k + 0.5)) / (tot > 0 ? tot : 1);
        k++;
        for (let a = 0; a < 3; a++) {
          F.x[i * 3 + a] = F.ep[a] + (u[a] * Math.cos(an) + w[a] * Math.sin(an)) * rr + d[a] * along;
          F.v[i * 3 + a] = F.ev[a];
        }
      }
    }
    const n = F.n;
    if (!n) return;
    const X = F.xp,
      V = F.v,
      XO = F.x,
      NB = F.nbr,
      PW = F.pw,
      PG = F.pg,
      PR = F.pr,
      DP = F.dp;
    for (let i = 0; i < n; i++) {
      V[i * 3 + 1] -= g * h;
      for (let a = 0; a < 3; a++) X[i * 3 + a] = XO[i * 3 + a] + V[i * 3 + a] * h;
    }
    fluNeigh(F);
    const ir = 1 / F.rho0,
      sc = -0.0015 / (F.eps / 0.15),
      att = 0.5 * F.ten,
      iwq = 1 / F.wq,
      mx = 0.5 * F.sp;
    fluSolid(F, B, h, 0);
    for (let it = 0; it < 4; it++) {
      for (let i = 0; i < n; i++) {
        // 밀도 · λ
        const p = i * 3,
          base = i * FLU_NB;
        let rho = fluW(F, 0),
          g0 = 0,
          g1 = 0,
          g2 = 0,
          s2 = 0;
        for (let u = 0; u < F.nn[i]; u++) {
          const q = NB[base + u] * 3,
            d0 = X[p] - X[q],
            d1 = X[p + 1] - X[q + 1],
            d2 = X[p + 2] - X[q + 2],
            r2 = d0 * d0 + d1 * d1 + d2 * d2,
            r = Math.sqrt(r2),
            w = fluW(F, r2);
          rho += w;
          const gm = fluG(F, r) * ir,
            gr = r > 1e-12 ? gm / r : 0;
          PW[base + u] = w;
          PG[base + u] = gr;
          PR[base + u] = r;
          g0 += gr * d0;
          g1 += gr * d1;
          g2 += gr * d2;
          s2 += gm * gm;
        }
        let C = rho * ir - 1;
        if (C < 0) C *= att; // 덜 빽빽하면 표면장력만큼만 당김
        F.rho[i] = rho;
        F.lam[i] = -C / (g0 * g0 + g1 * g1 + g2 * g2 + s2 + F.eps);
      }
      for (let i = 0; i < n; i++) {
        // 위치 고침 (야코비)
        const p = i * 3,
          base = i * FLU_NB;
        let e0 = 0,
          e1 = 0,
          e2 = 0;
        for (let u = 0; u < F.nn[i]; u++) {
          const j = NB[base + u],
            q = j * 3,
            wr = PW[base + u] * iwq,
            w2 = wr * wr,
            s = sc * w2 * w2,
            k = (F.lam[i] + F.lam[j] + s) * PG[base + u];
          e0 += k * (X[p] - X[q]);
          e1 += k * (X[p + 1] - X[q + 1]);
          e2 += k * (X[p + 2] - X[q + 2]);
        }
        const dl = Math.sqrt(e0 * e0 + e1 * e1 + e2 * e2);
        if (dl > mx) {
          const f = mx / dl;
          e0 *= f;
          e1 *= f;
          e2 *= f;
        }
        DP[p] = e0;
        DP[p + 1] = e1;
        DP[p + 2] = e2;
      }
      for (let i = 0; i < n * 3; i++) X[i] += DP[i];
      fluSolid(F, B, h, it === 3);
    }
    for (let i = 0; i < n * 3; i++) V[i] = (X[i] - XO[i]) / h;
    fluBuoy(F, B, h);
    const cv = 0.02 + 0.5 * F.visc; // XSPH 점성: 이웃 속도 쪽으로
    for (let i = 0; i < n; i++) {
      const p = i * 3,
        base = i * FLU_NB;
      let e0 = 0,
        e1 = 0,
        e2 = 0;
      for (let u = 0; u < F.nn[i]; u++) {
        const q = NB[base + u] * 3,
          w = PW[base + u] * ir;
        e0 += (V[q] - V[p]) * w;
        e1 += (V[q + 1] - V[p + 1]) * w;
        e2 += (V[q + 2] - V[p + 2]) * w;
      }
      DP[p] = e0;
      DP[p + 1] = e1;
      DP[p + 2] = e2;
    }
    for (let i = 0; i < n * 3; i++) {
      V[i] += cv * DP[i];
      XO[i] = X[i];
    }
    {
      let vm = (4 * F.h) / h;
      if (vm < 20) vm = 20;
      const vm2 = vm * vm; // 안전: 한 걸음에 h 의 4 배보다 빨리 날아가지 않음
      for (let i = 0; i < n; i++) {
        const p = i * 3,
          s2 = V[p] * V[p] + V[p + 1] * V[p + 1] + V[p + 2] * V[p + 2];
        if (s2 > vm2) {
          const k = vm / Math.sqrt(s2);
          V[p] *= k;
          V[p + 1] *= k;
          V[p + 2] *= k;
        }
      }
    }
    if (F.ten > 0) {
      // 부착 (벽 타고 오름 · 적심)
      const ad = 14 * F.ten * (0.4 + F.visc),
        hh = F.h,
        pr = 0.5 * F.sp;
      for (let i = 0; i < n; i++) {
        const p = i * 3;
        for (let j = 0; j < nb; j++) {
          const k = BCC[j];
          if (k.skip || !pbHitC(k, XO, p, hh)) continue;
          let r = hh - PB_DEP;
          if (r < 0) r = 0;
          const f = 4 * (r / hh) * (1 - r / hh),
            nr = PB_N,
            vn = V[p] * nr[0] + V[p + 1] * nr[1] + V[p + 2] * nr[2];
          for (let a = 0; a < 3; a++) V[p + a] -= nr[a] * ad * f * h;
          if (r < pr * 1.6) {
            const dmp = 1 - Math.exp(-h * 30 * F.visc);
            for (let a = 0; a < 3; a++) {
              const vt = V[p + a] - vn * nr[a];
              V[p + a] -= vt * dmp;
            }
          }
        }
      }
    }
    if (F.ten > 0) {
      // 표면장력 (Akinci 2013): 응집 + 곡률
      const hh = F.h,
        h6 = Math.pow(hh / 2, 6),
        gm = 9 * F.ten,
        c64 = (hh * hh * hh * hh * hh * hh) / 64;
      for (let i = 0; i < n; i++) {
        const p = i * 3,
          base = i * FLU_NB;
        let e0 = 0,
          e1 = 0,
          e2 = 0;
        for (let u = 0; u < F.nn[i]; u++) {
          const j = NB[base + u],
            q = j * 3,
            d0 = XO[p] - XO[q],
            d1 = XO[p + 1] - XO[q + 1],
            d2 = XO[p + 2] - XO[q + 2],
            r = Math.sqrt(d0 * d0 + d1 * d1 + d2 * d2);
          PR[base + u] = r;
          if (r < 1e-12 || r >= hh) continue;
          const k = (hh * fluG(F, r)) / (F.rho[j] > 1e-9 ? F.rho[j] : F.rho0) / r;
          e0 += k * d0;
          e1 += k * d1;
          e2 += k * d2;
        }
        DP[p] = e0;
        DP[p + 1] = e1;
        DP[p + 2] = e2;
      }
      for (let i = 0; i < n; i++) {
        const p = i * 3,
          base = i * FLU_NB;
        let a0 = 0,
          a1 = 0,
          a2 = 0;
        for (let u = 0; u < F.nn[i]; u++) {
          const j = NB[base + u],
            q = j * 3,
            r = PR[base + u];
          if (r < 1e-12 || r >= hh) continue;
          const d0 = XO[p] - XO[q],
            d1 = XO[p + 1] - XO[q + 1],
            d2 = XO[p + 2] - XO[q + 2],
            hr = hh - r;
          let cc = 2 * r > hh ? hr * hr * hr * r * r * r : 2 * hr * hr * hr * r * r * r - c64;
          cc /= h6;
          const K = (2 * F.rho0) / (F.rho[i] + F.rho[j] + 1e-9);
          a0 -= gm * K * ((cc * d0) / r + (DP[p] - DP[q]));
          a1 -= gm * K * ((cc * d1) / r + (DP[p + 1] - DP[q + 1]));
          a2 -= gm * K * ((cc * d2) / r + (DP[p + 2] - DP[q + 2]));
        }
        V[p] += a0 * h;
        V[p + 1] += a1 * h;
        V[p + 2] += a2 * h;
      }
    }
    let w = 0; // 아주 아래로 떨어진 입자는 버림
    for (let i = 0; i < n; i++) {
      if (XO[i * 3 + 1] < -60) continue;
      if (w !== i)
        for (let a = 0; a < 3; a++) {
          XO[w * 3 + a] = XO[i * 3 + a];
          V[w * 3 + a] = V[i * 3 + a];
        }
      w++;
    }
    F.n = w;
  }
