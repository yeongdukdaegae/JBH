  // SteamFunk — 기체 · 연기 (Use SteamFunk call sf; · DisPlayer = 2D 화소 · colliders 몸 / obJector = 3D 세계 단위 · jook 몸) — 실행기 gfx.c 의 GasX · gasSub · gasStep 과 같음
  //   격자 (Stam 의 stable fluids): 칸마다 밀도 d · 온도 T · 속도 u — 걸음마다 ① 내뿜기 ② 힘 (부력 · 바람 · 소용돌이 살리기) ③ 압력으로 발산 없앰 (SOR 가우스-자이델 · 물체 칸은 막힘 · 가장자리는 열림)
  //   ④ 속도 옮기기 (되짚기 한 번을 모든 장이 같이 씀) ⑤ 밀도 (MacCormack) · 온도 옮기기 ⑥ 사라짐 · 식음 — 1/60 초씩 (한 프레임 ≤ 3)
  const GSS = [];
  let SFK_CS2 = 8,
    SFK_CS3 = 0.25,
    gasAcc2 = 0,
    gasAcc3 = 0;
  const SFK_MAX2 = 256 * 256,
    SFK_MAX3 = 48 * 48 * 48;
  const gasOf = id => GSS.find(G => G.id === id) || null;
  function gTrace(G, dt) {
    // 되짚은 자리 (칸 단위) · out = 상자 밖
    const k = dt / G.cs,
      X = G.nx - 0.5,
      Y = G.ny - 0.5,
      Z = G.nz - 0.5,
      D3 = G.dim === 3,
      bx = G.cv[0],
      by = G.cv[1],
      bz = G.cv[2],
      out = G.out,
      u0 = G.u0[0],
      u1 = G.u0[1],
      u2 = G.u0[2],
      nx = G.nx,
      ny = G.ny,
      nz = G.nz;
    let c = 0;
    for (let kz = 0; kz < nz; kz++)
      for (let j = 0; j < ny; j++)
        for (let i = 0; i < nx; i++, c++) {
          const x = i - k * u0[c],
            y = j - k * u1[c],
            z = D3 ? kz - k * u2[c] : 0;
          bx[c] = x;
          by[c] = y;
          bz[c] = z;
          out[c] = x < -0.5 || y < -0.5 || x > X || y > Y || (D3 && (z < -0.5 || z > Z)) ? 1 : 0;
        }
  }
  function gS2(G, f, x, y) {
    // 2D 쌍선형 (상자 안으로 자름)
    const nx = G.nx,
      ny = G.ny;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > nx - 1.001) x = nx - 1.001;
    if (y > ny - 1.001) y = ny - 1.001;
    const i = x | 0,
      j = y | 0,
      fx = x - i,
      fy = y - j,
      r = i + nx * j;
    return (f[r] * (1 - fx) + f[r + 1] * fx) * (1 - fy) + (f[r + nx] * (1 - fx) + f[r + nx + 1] * fx) * fy;
  }
  function gS3(G, f, x, y, z) {
    // 3D 삼선형
    const nx = G.nx,
      ny = G.ny,
      nz = G.nz,
      sxy = G.sxy;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (z < 0) z = 0;
    if (x > nx - 1.001) x = nx - 1.001;
    if (y > ny - 1.001) y = ny - 1.001;
    if (z > nz - 1.001) z = nz - 1.001;
    const i = x | 0,
      j = y | 0,
      k = z | 0,
      fx = x - i,
      fy = y - j,
      fz = z - k,
      a = i + nx * j + sxy * k,
      b = a + sxy;
    const c0 = (f[a] * (1 - fx) + f[a + 1] * fx) * (1 - fy) + (f[a + nx] * (1 - fx) + f[a + nx + 1] * fx) * fy;
    const c1 = (f[b] * (1 - fx) + f[b + 1] * fx) * (1 - fy) + (f[b + nx] * (1 - fx) + f[b + nx + 1] * fx) * fy;
    return c0 * (1 - fz) + c1 * fz;
  }
  function gSample(G, f, x, y, z, clampOut) {
    // 한 점 — 밖이면 0 (clampOut = 가장자리 값)
    if (
      !clampOut &&
      (x < -0.5 || y < -0.5 || x > G.nx - 0.5 || y > G.ny - 0.5 || (G.dim === 3 && (z < -0.5 || z > G.nz - 0.5)))
    )
      return 0;
    return G.dim === 2 ? gS2(G, f, x, y) : gS3(G, f, x, y, z);
  }
  function gAdvect(G, dst, src, isVel, outV) {
    // 상자 밖: 속도는 바람 (outV) · 밀도 · 온도 0 · 물체 칸: 속도 그대로 · 나머지 0
    const bx = G.cv[0],
      by = G.cv[1],
      bz = G.cv[2],
      out = G.out,
      sol = G.sol,
      n = G.n;
    if (G.dim === 2) {
      for (let c = 0; c < n; c++)
        dst[c] = sol[c] ? (isVel ? src[c] : 0) : out[c] ? (isVel ? outV : 0) : gS2(G, src, bx[c], by[c]);
    } else {
      for (let c = 0; c < n; c++)
        dst[c] = sol[c] ? (isVel ? src[c] : 0) : out[c] ? (isVel ? outV : 0) : gS3(G, src, bx[c], by[c], bz[c]);
    }
  }
  function gAdvectMC(G, dst, src, dt, hat, back) {
    // 밀도 옮기기 (MacCormack · Selle 2008) — 되짚은 값 → 거꾸로 옮긴 오차의 반을 고침 → 둘레 칸 최소 ~ 최대로 자름
    const k = dt / G.cs,
      D3 = G.dim === 3,
      nx = G.nx,
      ny = G.ny,
      nz = G.nz,
      sxy = G.sxy,
      sol = G.sol,
      out = G.out,
      u0 = G.u0[0],
      u1 = G.u0[1],
      u2 = G.u0[2];
    gAdvect(G, hat, src, 0, 0);
    let c = 0;
    for (let kz = 0; kz < nz; kz++)
      for (let j = 0; j < ny; j++)
        for (let i = 0; i < nx; i++, c++) {
          if (sol[c]) {
            back[c] = 0;
            continue;
          }
          back[c] = gSample(G, hat, i + k * u0[c], j + k * u1[c], D3 ? kz + k * u2[c] : 0, 0);
        }
    const bx = G.cv[0],
      by = G.cv[1],
      bz = G.cv[2];
    for (c = 0; c < G.n; c++) {
      if (sol[c] || out[c]) {
        dst[c] = hat[c];
        continue;
      }
      const v = hat[c] + 0.5 * (src[c] - back[c]);
      let x = bx[c],
        y = by[c],
        z = bz[c];
      if (x < 0) x = 0;
      if (y < 0) y = 0;
      if (x > nx - 1.001) x = nx - 1.001;
      if (y > ny - 1.001) y = ny - 1.001;
      const i0 = x | 0,
        j0 = y | 0;
      let a = i0 + nx * j0,
        lo,
        hi;
      if (!D3) {
        const p = src[a],
          q = src[a + 1],
          r = src[a + nx],
          s = src[a + nx + 1];
        lo = Math.min(p, q, r, s);
        hi = Math.max(p, q, r, s);
      } else {
        if (z < 0) z = 0;
        if (z > nz - 1.001) z = nz - 1.001;
        a += sxy * (z | 0);
        const b = a + sxy,
          p = src[a],
          q = src[a + 1],
          r = src[a + nx],
          s = src[a + nx + 1],
          p2 = src[b],
          q2 = src[b + 1],
          r2 = src[b + nx],
          s2 = src[b + nx + 1];
        lo = Math.min(p, q, r, s, p2, q2, r2, s2);
        hi = Math.max(p, q, r, s, p2, q2, r2, s2);
      }
      dst[c] = v < lo || v > hi ? hat[c] : v; // 범위를 넘으면 그냥 되짚은 값 (흔들림 · 음수 없음)
    }
  }
  function gNbr(G) {
    // 이웃 표: 막히지 않은 이웃 비트 (−x +x −y +y −z +z) · 압력에서 세는 이웃 수 (상자 밖 = 압력 0 도 셈 · 물체는 안 셈)
    const D3 = G.dim === 3,
      nx = G.nx,
      ny = G.ny,
      nz = G.nz,
      sxy = G.sxy,
      sol = G.sol,
      NB = G.nb,
      NC = G.nc;
    let c = 0;
    for (let kz = 0; kz < nz; kz++)
      for (let j = 0; j < ny; j++)
        for (let i = 0; i < nx; i++, c++) {
          let m = 0,
            cnt = 0;
          if (i > 0) {
            if (!sol[c - 1]) {
              m |= 1;
              cnt++;
            }
          } else cnt++;
          if (i + 1 < nx) {
            if (!sol[c + 1]) {
              m |= 2;
              cnt++;
            }
          } else cnt++;
          if (j > 0) {
            if (!sol[c - nx]) {
              m |= 4;
              cnt++;
            }
          } else cnt++;
          if (j + 1 < ny) {
            if (!sol[c + nx]) {
              m |= 8;
              cnt++;
            }
          } else cnt++;
          if (D3) {
            if (kz > 0) {
              if (!sol[c - sxy]) {
                m |= 16;
                cnt++;
              }
            } else cnt++;
            if (kz + 1 < nz) {
              if (!sol[c + sxy]) {
                m |= 32;
                cnt++;
              }
            } else cnt++;
          }
          NB[c] = m;
          NC[c] = cnt;
        }
  }
  function gProject(G) {
    // 압력: 발산을 없애는 p (SOR 가우스-자이델 16 번 · 지난 걸음의 p 에서 시작) — 물체 칸 이웃은 막힘 · 상자 밖은 0 (열림)
    const D3 = G.dim === 3,
      nx = G.nx,
      ny = G.ny,
      nz = G.nz,
      sxy = G.sxy,
      n = G.n,
      h = G.cs,
      h2 = h * h,
      sol = G.sol,
      P = G.p,
      R = G.dv,
      ex = G.exOn ? G.ex : null;
    const U = G.u[0],
      V = G.u[1],
      W = G.u[2],
      SU = G.sv[0],
      SV = G.sv[1],
      SW = G.sv[2];
    let c = 0;
    for (let kz = 0; kz < nz; kz++)
      for (let j = 0; j < ny; j++)
        for (let i = 0; i < nx; i++, c++) {
          if (sol[c]) {
            R[c] = 0;
            P[c] = 0;
            continue;
          }
          let up, dn, q, s;
          if (i + 1 < nx) {
            q = c + 1;
            up = sol[q] ? SU[q] : U[q];
          } else up = U[c];
          if (i > 0) {
            q = c - 1;
            dn = sol[q] ? SU[q] : U[q];
          } else dn = U[c];
          s = (up - dn) * 0.5;
          if (j + 1 < ny) {
            q = c + nx;
            up = sol[q] ? SV[q] : V[q];
          } else up = V[c];
          if (j > 0) {
            q = c - nx;
            dn = sol[q] ? SV[q] : V[q];
          } else dn = V[c];
          s += (up - dn) * 0.5;
          if (D3) {
            if (kz + 1 < nz) {
              q = c + sxy;
              up = sol[q] ? SW[q] : W[q];
            } else up = W[c];
            if (kz > 0) {
              q = c - sxy;
              dn = sol[q] ? SW[q] : W[q];
            } else dn = W[c];
            s += (up - dn) * 0.5;
          }
          R[c] = (s / h - (ex ? ex[c] : 0)) * h2; // 오른쪽 = 발산 × h² · ex = 터뜨림의 팽창
        }
    const om = 1.6,
      NB = G.nb,
      NC = G.nc;
    for (let it = 0; it < 16; it++) {
      if (D3)
        for (c = 0; c < n; c++) {
          // 이웃이 다 열린 칸 (대부분) 은 바로
          if (sol[c]) continue;
          const m = NB[c];
          if (m === 63) {
            P[c] +=
              om * ((P[c - 1] + P[c + 1] + P[c - nx] + P[c + nx] + P[c - sxy] + P[c + sxy] - R[c]) * (1 / 6) - P[c]);
            continue;
          }
          let sm = 0;
          if (m & 1) sm += P[c - 1];
          if (m & 2) sm += P[c + 1];
          if (m & 4) sm += P[c - nx];
          if (m & 8) sm += P[c + nx];
          if (m & 16) sm += P[c - sxy];
          if (m & 32) sm += P[c + sxy];
          const cnt = NC[c];
          if (cnt) P[c] += om * ((sm - R[c]) / cnt - P[c]);
        }
      else
        for (c = 0; c < n; c++) {
          if (sol[c]) continue;
          const m = NB[c];
          if (m === 15) {
            P[c] += om * ((P[c - 1] + P[c + 1] + P[c - nx] + P[c + nx] - R[c]) * 0.25 - P[c]);
            continue;
          }
          let sm = 0;
          if (m & 1) sm += P[c - 1];
          if (m & 2) sm += P[c + 1];
          if (m & 4) sm += P[c - nx];
          if (m & 8) sm += P[c + nx];
          const cnt = NC[c];
          if (cnt) P[c] += om * ((sm - R[c]) / cnt - P[c]);
        }
    }
    const ih = 1 / (2 * h);
    c = 0;
    for (let kz = 0; kz < nz; kz++)
      for (let j = 0; j < ny; j++)
        for (let i = 0; i < nx; i++, c++) {
          if (sol[c]) continue;
          const pc = P[c];
          let pu, pd;
          pu = i + 1 < nx ? (sol[c + 1] ? pc : P[c + 1]) : 0;
          pd = i > 0 ? (sol[c - 1] ? pc : P[c - 1]) : 0;
          U[c] -= (pu - pd) * ih;
          pu = j + 1 < ny ? (sol[c + nx] ? pc : P[c + nx]) : 0;
          pd = j > 0 ? (sol[c - nx] ? pc : P[c - nx]) : 0;
          V[c] -= (pu - pd) * ih;
          if (D3) {
            pu = kz + 1 < nz ? (sol[c + sxy] ? pc : P[c + sxy]) : 0;
            pd = kz > 0 ? (sol[c - sxy] ? pc : P[c - sxy]) : 0;
            W[c] -= (pu - pd) * ih;
          }
        }
  }
  function gSwirl(G, dt) {
    // 소용돌이 살리기 (vorticity confinement · Fedkiw 2001)
    if (G.swirl <= 0) return;
    const D3 = G.dim === 3,
      nx = G.nx,
      ny = G.ny,
      nz = G.nz,
      sxy = G.sxy,
      h = G.cs,
      eps = G.swirl * 2.5 * h,
      U = G.u[0],
      V = G.u[1],
      W = G.u[2],
      CX = G.cv[0],
      CY = G.cv[1],
      CZ = G.cv[2],
      CM = G.cm,
      sol = G.sol,
      i2h = 1 / (2 * h);
    let c = 0;
    for (let kz = 0; kz < nz; kz++)
      for (let j = 0; j < ny; j++)
        for (let i = 0; i < nx; i++, c++) {
          const xp = i + 1 < nx ? c + 1 : c,
            xm = i > 0 ? c - 1 : c,
            yp = j + 1 < ny ? c + nx : c,
            ym = j > 0 ? c - nx : c;
          if (!D3) {
            const w = (V[xp] - V[xm] - (U[yp] - U[ym])) * i2h;
            CZ[c] = w;
            CM[c] = Math.abs(CZ[c]);
            continue;
          }
          const zp = kz + 1 < nz ? c + sxy : c,
            zm = kz > 0 ? c - sxy : c;
          const wx = (W[yp] - W[ym] - (V[zp] - V[zm])) * i2h,
            wy = (U[zp] - U[zm] - (W[xp] - W[xm])) * i2h,
            wz = (V[xp] - V[xm] - (U[yp] - U[ym])) * i2h;
          CX[c] = wx;
          CY[c] = wy;
          CZ[c] = wz;
          CM[c] = Math.sqrt(wx * wx + wy * wy + wz * wz);
        }
    c = 0;
    for (let kz = 0; kz < nz; kz++)
      for (let j = 0; j < ny; j++)
        for (let i = 0; i < nx; i++, c++) {
          if (sol[c]) continue;
          const xp = i + 1 < nx ? c + 1 : c,
            xm = i > 0 ? c - 1 : c,
            yp = j + 1 < ny ? c + nx : c,
            ym = j > 0 ? c - nx : c;
          let gx = (CM[xp] - CM[xm]) * i2h,
            gy = (CM[yp] - CM[ym]) * i2h,
            gz = 0;
          if (D3) {
            const zp = kz + 1 < nz ? c + sxy : c,
              zm = kz > 0 ? c - sxy : c;
            gz = (CM[zp] - CM[zm]) * i2h;
          }
          const L = Math.sqrt(gx * gx + gy * gy + gz * gz);
          if (L < 1e-9) continue;
          gx /= L;
          gy /= L;
          gz /= L;
          if (!D3) {
            const w = CZ[c];
            U[c] += eps * gy * w * dt;
            V[c] -= eps * gx * w * dt;
            continue;
          }
          const wx = CX[c],
            wy = CY[c],
            wz = CZ[c];
          U[c] += eps * (gy * wz - gz * wy) * dt;
          V[c] += eps * (gz * wx - gx * wz) * dt;
          W[c] += eps * (gx * wy - gy * wx) * dt;
        }
  }
  const gCell = (G, p) => {
    const q = [0, 0, 0];
    for (let a = 0; a < G.dim; a++) q[a] = (p[a] - G.lo[a]) / G.cs - 0.5;
    return q;
  }; // 세계 자리 → 칸 단위 (칸 가운데 = 정수)
  function gSplat(G, p, r, dd, dT, vel, radial) {
    // 반지름 r (칸) 안의 칸에 밀도 · 온도 · 속도를 더함 — 내뿜기 · 터뜨리기
    const q = gCell(G, p),
      D = G.dim,
      lo = [0, 0, 0],
      hi = [0, 0, 0],
      NN = [G.nx, G.ny, G.nz];
    for (let a = 0; a < D; a++) {
      lo[a] = Math.floor(q[a] - r);
      hi[a] = Math.ceil(q[a] + r);
      if (lo[a] < 0) lo[a] = 0;
      if (hi[a] > NN[a] - 1) hi[a] = NN[a] - 1;
    }
    for (let kz = lo[2]; kz <= hi[2]; kz++)
      for (let j = lo[1]; j <= hi[1]; j++)
        for (let i = lo[0]; i <= hi[0]; i++) {
          const dx = i - q[0],
            dy = j - q[1],
            dz = D === 3 ? kz - q[2] : 0,
            r2 = dx * dx + dy * dy + dz * dz;
          if (r2 > r * r) continue;
          const c = i + G.nx * j + G.sxy * kz;
          if (G.sol[c]) continue;
          let w = 1 - r2 / (r * r);
          w *= w;
          G.d[c] += dd * w;
          G.T[c] += dT * w;
          if (G.T[c] > 4) G.T[c] = 4;
          if (vel) for (let a = 0; a < D; a++) G.u[a][c] += (vel[a] - G.u[a][c]) * w * 0.3;
          if (radial !== 0) {
            const L = Math.sqrt(r2);
            if (L > 1e-6) {
              const dv = [dx, dy, dz];
              for (let a = 0; a < D; a++) G.u[a][c] += (radial * w * dv[a]) / L;
            }
          }
        }
  }
  function gBodies2(G, dt) {
    // colliders 몸 → 막힌 칸 (몸 속도) · 기체 → 몸 (끌림)
    G.sol.fill(0);
    const h = G.cs,
      lo = G.lo,
      nx = G.nx,
      ny = G.ny;
    for (const o of objects.values()) {
      if (!o.col || !live(o) || o.ui) continue;
      const cx = o.pos.d[0] + o.col.off[0],
        cy = o.pos.d[1] + o.col.off[1],
        hx = Math.abs(o.col.size[0]) / 2,
        hy = Math.abs(o.col.size[1]) / 2,
        R = Math.hypot(hx, hy);
      if (cx + R < lo[0] || cy + R < lo[1] || cx - R > lo[0] + G.ext[0] || cy - R > lo[1] + G.ext[1]) continue;
      const an = (o.angle || 0) * D2R,
        ca = Math.cos(an),
        sa = Math.sin(an);
      let i0 = Math.floor((cx - R - lo[0]) / h),
        i1 = Math.ceil((cx + R - lo[0]) / h),
        j0 = Math.floor((cy - R - lo[1]) / h),
        j1 = Math.ceil((cy + R - lo[1]) / h);
      if (i0 < 0) i0 = 0;
      if (j0 < 0) j0 = 0;
      if (i1 > nx - 1) i1 = nx - 1;
      if (j1 > ny - 1) j1 = ny - 1;
      let ug0 = 0,
        ug1 = 0,
        nu = 0;
      const dyn = !o.anchored && colInvM(o, 1) < 1e11,
        w = o.cRot ? o.angVel || 0 : 0;
      for (let j = j0 - 1; j <= j1 + 1; j++)
        for (let i = i0 - 1; i <= i1 + 1; i++) {
          if (i < 0 || j < 0 || i >= nx || j >= ny) continue;
          const wx = lo[0] + (i + 0.5) * h - cx,
            wy = lo[1] + (j + 0.5) * h - cy,
            lx = wx * ca + wy * sa,
            ly = -wx * sa + wy * ca,
            c = i + nx * j;
          if (Math.abs(lx) <= hx && Math.abs(ly) <= hy) {
            G.sol[c] = 1;
            G.sv[0][c] = o.vel.d[0] - w * wy;
            G.sv[1][c] = o.vel.d[1] + w * wx;
            G.d[c] = 0;
            G.T[c] = 0;
          } else if (dyn && Math.abs(lx) <= hx + h * 1.5 && Math.abs(ly) <= hy + h * 1.5) {
            ug0 += G.u[0][c];
            ug1 += G.u[1][c];
            nu++;
          } // 둘레 한 칸 반의 기체 속도
        }
      if (dyn && nu && G.push > 0) {
        const m = 1 / colInvM(o, 1),
          S = Math.sqrt(Math.abs(o.col.size[0] * o.col.size[1])) / 100,
          rate = (G.push * 0.15 * S) / Math.max(m, 1e-6),
          k = 1 - Math.exp(-rate * dt);
        const dvx = (ug0 / nu - o.vel.d[0]) * k,
          dvy = (ug1 / nu - o.vel.d[1]) * k;
        if (Math.abs(dvx) + Math.abs(dvy) > 1e-3) {
          o.vel.d[0] += dvx;
          o.vel.d[1] += dvy;
          physKick(o);
        }
      }
    }
  }
  function gBodies3(G, B, dt) {
    // jook 몸 (상자 · 공) → 막힌 칸 · 기체 → 몸
    G.sol.fill(0);
    const h = G.cs,
      NN = [G.nx, G.ny, G.nz];
    for (const o of B) {
      const m = o.m3;
      if (m.btrig || !live(o)) continue;
      const c = bodyC(o),
        ball = m.body === 2,
        hs = ball ? [m.brad, m.brad, m.brad] : [m.bsize[0] / 2, m.bsize[1] / 2, m.bsize[2] / 2];
      const R = ball ? m.brad : Math.sqrt(hs[0] * hs[0] + hs[1] * hs[1] + hs[2] * hs[2]),
        lo = [0, 0, 0],
        hi = [0, 0, 0];
      let skip = false;
      for (let a = 0; a < 3; a++) {
        if (c[a] + R < G.lo[a] || c[a] - R > G.lo[a] + G.ext[a]) skip = true;
        lo[a] = Math.floor((c[a] - R - G.lo[a]) / h) - 1;
        hi[a] = Math.ceil((c[a] + R - G.lo[a]) / h) + 1;
        if (lo[a] < 0) lo[a] = 0;
        if (hi[a] > NN[a] - 1) hi[a] = NN[a] - 1;
      }
      if (skip) continue;
      const rot = m.brot && (m.rot[0] !== 0 || m.rot[1] !== 0 || m.rot[2] !== 0),
        Rm = rot ? rotMat(m.rot) : null,
        bv = bodyV(o),
        om = m.brot ? m.bw : null;
      const ug = [0, 0, 0];
      let nu = 0;
      const dyn = bodyInvM(o) > 0 && !sbOf(o),
        Rn = (R + 1.5 * h) * (R + 1.5 * h);
      for (let kz = lo[2]; kz <= hi[2]; kz++)
        for (let j = lo[1]; j <= hi[1]; j++)
          for (let i = lo[0]; i <= hi[0]; i++) {
            const w0 = G.lo[0] + (i + 0.5) * h - c[0],
              w1 = G.lo[1] + (j + 0.5) * h - c[1],
              w2 = G.lo[2] + (kz + 0.5) * h - c[2];
            let l0 = w0,
              l1 = w1,
              l2 = w2;
            if (rot) {
              l0 = Rm[0] * w0 + Rm[3] * w1 + Rm[6] * w2;
              l1 = Rm[1] * w0 + Rm[4] * w1 + Rm[7] * w2;
              l2 = Rm[2] * w0 + Rm[5] * w1 + Rm[8] * w2;
            } // 몸 좌표 = Rᵀ w
            const inn = ball
                ? l0 * l0 + l1 * l1 + l2 * l2 <= R * R
                : Math.abs(l0) <= hs[0] && Math.abs(l1) <= hs[1] && Math.abs(l2) <= hs[2],
              cc = i + G.nx * j + G.sxy * kz;
            if (inn) {
              G.sol[cc] = 1;
              G.sv[0][cc] = bv[0];
              G.sv[1][cc] = bv[1];
              G.sv[2][cc] = bv[2];
              if (om) {
                G.sv[0][cc] += om[1] * w2 - om[2] * w1;
                G.sv[1][cc] += om[2] * w0 - om[0] * w2;
                G.sv[2][cc] += om[0] * w1 - om[1] * w0;
              }
              G.d[cc] = 0;
              G.T[cc] = 0;
            } else if (dyn) {
              const near = ball
                ? l0 * l0 + l1 * l1 + l2 * l2 <= Rn
                : Math.abs(l0) <= hs[0] + 1.5 * h && Math.abs(l1) <= hs[1] + 1.5 * h && Math.abs(l2) <= hs[2] + 1.5 * h;
              if (near) {
                ug[0] += G.u[0][cc];
                ug[1] += G.u[1][cc];
                ug[2] += G.u[2][cc];
                nu++;
              }
            }
          }
      if (dyn && nu && G.push > 0) {
        const ms = 1 / bodyInvM(o),
          vol = ball ? 4.18879 * R * R * R : m.bsize[0] * m.bsize[1] * m.bsize[2],
          S = Math.pow(Math.max(vol, 1e-9), 2 / 3),
          rate = (G.push * 0.15 * S) / Math.max(ms, 1e-6),
          k = 1 - Math.exp(-rate * dt);
        for (let a = 0; a < 3; a++) bv[a] += (ug[a] / nu - bv[a]) * k;
      }
    }
  }
  function gBlast(G, p, R, sp) {
    // 터뜨림의 충격: 둘레 몸 (반지름 × 6 안) 에 밖으로 속도 — 가벼울수록 · 가까울수록 많이
    if (G.push <= 0) return;
    if (G.dim === 2) {
      for (const o of objects.values()) {
        if (!o.col || !live(o) || o.ui || o.anchored || colInvM(o, 1) >= 1e11) continue;
        const dx = o.pos.d[0] + o.col.off[0] - p[0],
          dy = o.pos.d[1] + o.col.off[1] - p[1],
          L = Math.hypot(dx, dy);
        if (L > 6 * R || L < 1e-6) continue;
        const m = 1 / colInvM(o, 1),
          S = Math.sqrt(Math.abs(o.col.size[0] * o.col.size[1])) / 100,
          f = Math.min(1, R / L) * Math.min(1, (0.5 * G.push * S) / Math.max(m, 1e-6));
        o.vel.d[0] += (sp * f * dx) / L;
        o.vel.d[1] += (sp * f * dy) / L;
        physKick(o);
      }
      return;
    }
    for (const o of objects.values()) {
      if (o.kind !== 'm3d' || !o.m3 || !o.m3.body || o.m3.btrig || !live(o) || bodyInvM(o) <= 0 || sbOf(o)) continue;
      const c = bodyC(o),
        d = [c[0] - p[0], c[1] - p[1], c[2] - p[2]],
        L = Math.hypot(d[0], d[1], d[2]);
      if (L > 6 * R || L < 1e-6) continue;
      const m = o.m3,
        ms = 1 / bodyInvM(o),
        vol = m.body === 2 ? 4.18879 * m.brad * m.brad * m.brad : m.bsize[0] * m.bsize[1] * m.bsize[2],
        S = Math.pow(Math.max(vol, 1e-9), 2 / 3);
      const f = Math.min(1, (R / L) * (R / L)) * Math.min(1, (0.5 * G.push * S) / Math.max(ms, 1e-6)),
        bv = bodyV(o);
      for (let a = 0; a < 3; a++) bv[a] += (sp * f * d[a]) / L;
      if (!boxOn) {
        boxOn = true;
        boxLast = performance.now();
      }
    }
    ojeKick();
  }
  function gasSub(G, dt, B) {
    const D = G.dim,
      n = G.n,
      h = G.cs,
      sol = G.sol,
      d = G.d,
      T = G.T;
    if (D === 2) gBodies2(G, dt);
    else gBodies3(G, B, dt);
    gNbr(G);
    if (G.exOn) {
      const k = Math.exp(-dt / 0.12),
        ex = G.ex;
      let on = 0;
      for (let c = 0; c < n; c++) {
        if (ex[c] === 0) continue;
        ex[c] *= k;
        if (ex[c] < 1e-3) ex[c] = 0;
        else on = 1;
      }
      G.exOn = on;
    }
    if (G.emit) gSplat(G, G.ep, 2.0, G.eamt * dt, G.eheat * dt * 4, G.ev, 0);
    const gk = D === 2 ? 1500 : 15,
      wk = 1 - Math.exp(-0.6 * dt),
      U1 = G.u[1],
      bu = G.buoy,
      wind = G.wind; // 부력 가속 (밀도 · 열 1 당 · 2D 화소/s² · 3D 세계 단위/s²) · 바람 쪽으로 천천히
    for (let c = 0; c < n; c++) {
      if (sol[c]) continue;
      const dc = d[c];
      U1[c] += gk * (bu * (dc < 2 ? dc : 2) + 3.0 * T[c]) * dt;
      const f = wk * (dc < 0.02 ? 1 : 0.4);
      for (let a = 0; a < D; a++) {
        const u = G.u[a];
        u[c] += (wind[a] - u[c]) * f;
      }
    }
    if (RW.length && rwAny(D)) rwGas(G, dt); // 구역 바람
    gSwirl(G, dt);
    const vmax = (4 * h) / dt;
    for (let a = 0; a < D; a++) {
      const u = G.u[a];
      for (let c = 0; c < n; c++) {
        const v = u[c];
        if (v > vmax) u[c] = vmax;
        else if (v < -vmax) u[c] = -vmax;
      }
    }
    gProject(G); // 압력은 한 번 (힘 뒤) — 옮기기는 발산 없는 속도로
    for (let a = 0; a < D; a++) G.u0[a].set(G.u[a]);
    gTrace(G, dt);
    for (let a = 0; a < D; a++) gAdvect(G, G.u[a], G.u0[a], 1, wind[a]);
    G.d0.set(d);
    G.T0.set(T);
    gAdvectMC(G, d, G.d0, dt, G.cm, G.dv);
    gAdvect(G, T, G.T0, 0, 0);
    const fd = Math.exp(-G.fade * 2 * dt),
      fT = Math.exp(-1.2 * dt);
    for (let c = 0; c < n; c++) {
      d[c] *= fd;
      T[c] *= fT;
      if (d[c] < 1e-5) d[c] = 0;
      if (T[c] < 1e-5) T[c] = 0;
    }
    G.dirty = 1;
  }
