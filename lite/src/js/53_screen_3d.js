  const v3sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]],
    v3dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2],
    v3cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  const v3norm = a => {
    const L = Math.hypot(a[0], a[1], a[2]);
    return L > 1e-12 ? [a[0] / L, a[1] / L, a[2] / L] : a;
  };
  const hexRgb = h => {
    const x = String(h || '#fff').replace('#', '');
    const f =
      x.length === 3
        ? x
            .split('')
            .map(q => q + q)
            .join('')
        : x;
    return [parseInt(f.slice(0, 2), 16) || 0, parseInt(f.slice(2, 4), 16) || 0, parseInt(f.slice(4, 6), 16) || 0];
  };
  // wakppuBall 3D 말랑함: 모델을 마디 격자만큼 잘게 나눈 사본 (꼭짓점마다 soft_at 로 옮김 · 모델 · 분할마다 한 번) — 실행기 render.c 의 softMesh · softLatP · fracFaces 와 같음
  const SMC = new WeakMap();
  function softMeshL(md, sf) {
    let e = SMC.get(md);
    if (e && e.n === sf.n && e.na === sf.na.join()) return e.m;
    let tot = 0,
      L = 0;
    for (const pt of md.p) tot += pt.t.length;
    for (const pt of md.p)
      for (const tr of pt.t)
        for (let q = 0; q < 3; q++) {
          const A = md.v[tr[q]],
            B = md.v[tr[(q + 1) % 3]];
          let d = 0;
          for (let a = 0; a < 3; a++) {
            const x = (A[a] - B[a]) / sf.ext[a];
            d += x * x;
          }
          L = Math.max(L, Math.sqrt(d));
        }
    let k = Math.ceil(L * 2 * sf.n);
    if (k > 2 * sf.n) k = 2 * sf.n;
    while (k > 1 && tot * k * k > 60000) k--;
    let m = md;
    if (k > 1 && tot) {
      m = { name: md.name, v: [], p: [], rad: 0 };
      const SIX = (i, j) => i * (k + 1) - (i * (i - 1)) / 2 + j;
      for (const s0 of md.p) {
        const d0 = { t: [], uv: [], color: s0.color, tex: s0.tex };
        m.p.push(d0);
        s0.t.forEach((tr, ti) => {
          const A = md.v[tr[0]],
            B = md.v[tr[1]],
            C = md.v[tr[2]],
            base = m.v.length,
            u = s0.uv && s0.uv[ti],
            uvv = [];
          for (let i = 0; i <= k; i++)
            for (let j = 0; j <= k - i; j++) {
              const a = i / k,
                b = j / k;
              m.v.push([0, 1, 2].map(q => A[q] + (B[q] - A[q]) * a + (C[q] - A[q]) * b));
              if (u)
                uvv.push([u[0] + (u[2] - u[0]) * a + (u[4] - u[0]) * b, u[1] + (u[3] - u[1]) * a + (u[5] - u[1]) * b]);
            }
          for (let i = 0; i < k; i++)
            for (let j = 0; j < k - i; j++) {
              const T2 = [
                [SIX(i, j), SIX(i + 1, j), SIX(i, j + 1)],
                [SIX(i + 1, j), SIX(i + 1, j + 1), SIX(i, j + 1)],
              ];
              for (let h = 0; h < (j < k - 1 - i ? 2 : 1); h++) {
                d0.t.push(T2[h].map(q => base + q));
                d0.uv.push(u ? T2[h].flatMap(q => uvv[q]) : null);
              }
            }
        });
      }
    }
    SMC.set(md, { n: sf.n, na: sf.na.join(), m });
    return m;
  }
  function softLatP(sf, q, comp) {
    // 격자 자리 q (0 ~ 1) → 모델 자리 (공 몸이면 정육면체를 공으로 폄) + 그 조각의 변형
    let g = [2 * q[0] - 1, 2 * q[1] - 1, 2 * q[2] - 1];
    const d = [0, 0, 0];
    if (sf.ball) {
      const x2 = g[0] * g[0],
        y2 = g[1] * g[1],
        z2 = g[2] * g[2];
      g = [
        g[0] * Math.sqrt(Math.max(0, 1 - y2 / 2 - z2 / 2 + (y2 * z2) / 3)),
        g[1] * Math.sqrt(Math.max(0, 1 - z2 / 2 - x2 / 2 + (z2 * x2) / 3)),
        g[2] * Math.sqrt(Math.max(0, 1 - x2 / 2 - y2 / 2 + (x2 * y2) / 3)),
      ];
    }
    softAtC(sf, q, comp, d);
    return [0, 1, 2].map(a => sf.lo[a] + ((g[a] + 1) / 2) * sf.ext[a] + d[a] * sf.ext[a]);
  }
  // 점 안개 덩어리 하나: 가운데 진하고 가장자리 0 (기본) 또는 setFogTexture 그림 — (x, y) 화면 픽셀 · r 반지름 픽셀 · rot 돌림
  const fogFade = q => {
    const t = q.age / q.life;
    return t < 0.15 ? t / 0.15 : t > 0.6 ? Math.max(0, 1 - (t - 0.6) / 0.4) : 1;
  }; // 처음 0.15 에 짙어지고 0.6 부터 옅어짐
  function fogPuff(c, q, x, y, r, a, rot) {
    if (!(r > 0.3) || a <= 0.004) return;
    const [R, G, B] = q.c;
    const T = q.tex,
      img = T && T.ref && T.ref.img;
    if (img) {
      const fu = T.x2 < 0,
        x1 = fu ? 0 : Math.min(T.x1, T.x2),
        y1 = fu ? 0 : Math.min(T.y1, T.y2),
        w = fu ? img.width || img.naturalWidth : Math.abs(T.x2 - T.x1),
        h = fu ? img.height || img.naturalHeight : Math.abs(T.y2 - T.y1);
      c.save();
      c.globalAlpha = Math.min(1, a);
      c.translate(x, y);
      c.rotate(rot);
      c.drawImage(img, x1, y1, w, h, -r, -r, 2 * r, 2 * r);
      c.restore();
      return;
    }
    const g = c.createRadialGradient(x, y, 0, x, y, r);
    g.addColorStop(0, `rgba(${R},${G},${B},${Math.min(1, a)})`);
    g.addColorStop(0.45, `rgba(${R},${G},${B},${Math.min(1, a) * 0.62})`);
    g.addColorStop(1, `rgba(${R},${G},${B},0)`);
    c.globalAlpha = 1;
    c.fillStyle = g;
    c.beginPath();
    c.arc(x, y, r, 0, Math.PI * 2);
    c.fill();
  }
  function render3d(c, list, CX, CY, Hpx, dpx) {
    const C = list.c3;
    H3 = [];
    H3d = dpx;
    H3cx = CX;
    H3cy = CY;
    const faces = new Map();
    for (const o of list) if (o.kind === 'f3d') faces.set(o.id, o);
    let E = C.eye.slice();
    if (C.zoom > 0 && C.zoom !== 1) E = C.at.map((a, i) => a + (C.eye[i] - a) / C.zoom);
    const F = v3norm(v3sub(C.at, E));
    let R = v3cross(F, [0, 1, 0]);
    if (v3dot(R, R) < 1e-12) R = v3cross(F, [0, 0, -1]);
    R = v3norm(R);
    let U = v3cross(R, F);
    if (C.roll) {
      const r = C.roll * D2R,
        cr = Math.cos(r),
        sr = Math.sin(r),
        R0 = R,
        U0 = U;
      R = R0.map((v, q) => v * cr + U0[q] * sr);
      U = U0.map((v, q) => v * cr - R0[q] * sr);
    } // YunMint rotateCam 의 z (기울임)
    const fo = Hpx / 2 / Math.tan((C.fov * D2R) / 2),
      NEAR = 0.05,
      tris = [];
    const RM = list.r3 ? list.r3.mode : 0,
      RD = list.r3 ? list.r3.dist : 0; // oje.setRenderMode · setRenderDistance
    const HW = Math.max(CX, c.canvas.width - CX),
      HH = Math.max(CY, c.canvas.height - CY); // 보이는 반폭 · 반높이 (캔버스는 여백까지 덮음)
    const frP = (k, v) =>
      k === 0
        ? v[0] * fo + v[2] * HW
        : k === 1
          ? -v[0] * fo + v[2] * HW
          : k === 2
            ? v[1] * fo + v[2] * HH
            : -v[1] * fo + v[2] * HH; // 화면 (시야) 의 네 면 — 안쪽이면 ≥ 0
    const proj = q => [CX + (fo * q[0]) / q[2], CY - (fo * q[1]) / q[2]];
    const wire = () => {
      // jook.setBoxVisible(true): 몸 테두리 (상자 = 모서리 12 개 · 공 = 큰 원 3 개 · 트리거 노랑 · 그 밖은 초록)
      if (!list.bw) return;
      const cs = p => {
        const d = v3sub(p, E);
        return [v3dot(d, R), v3dot(d, U), v3dot(d, F)];
      };
      const ln = (a, b) => {
        const A = cs(a),
          B = cs(b);
        if (A[2] < NEAR || B[2] < NEAR) return;
        const P = proj(A),
          Q = proj(B);
        c.moveTo(P[0], P[1]);
        c.lineTo(Q[0], Q[1]);
      };
      c.save();
      c.setTransform(1, 0, 0, 1, 0, 0);
      c.lineWidth = 1;
      for (const o of list) {
        const m = o.m3;
        if (o.kind !== 'm3d' || !m || !m.body) continue;
        const d = m.brot
          ? (() => {
              const x = m.rot[0] * D2R,
                y = m.rot[1] * D2R,
                z = m.rot[2] * D2R,
                b = m.boff;
              let X = b[0],
                Y = b[1],
                Z = b[2],
                t;
              t = X * Math.cos(z) - Y * Math.sin(z);
              Y = X * Math.sin(z) + Y * Math.cos(z);
              X = t;
              t = Y * Math.cos(x) - Z * Math.sin(x);
              Z = Y * Math.sin(x) + Z * Math.cos(x);
              Y = t;
              t = X * Math.cos(y) + Z * Math.sin(y);
              Z = -X * Math.sin(y) + Z * Math.cos(y);
              X = t;
              return [X, Y, Z];
            })()
          : m.boff;
        const ct = [o.pos.d[0] + d[0], o.pos.d[1] + d[1], m.z + d[2]];
        c.strokeStyle = m.btrig ? 'rgb(255,214,0)' : 'rgb(77,226,120)';
        c.beginPath();
        if (m.body === 1) {
          const h = m.bsize.map(v => v / 2),
            P = [];
          for (let k = 0; k < 8; k++)
            P.push([ct[0] + (k & 1 ? h[0] : -h[0]), ct[1] + (k & 2 ? h[1] : -h[1]), ct[2] + (k & 4 ? h[2] : -h[2])]);
          for (let k = 0; k < 8; k++) for (let b = 1; b < 8; b <<= 1) if (!(k & b)) ln(P[k], P[k | b]);
        } else
          for (let ax = 0; ax < 3; ax++)
            for (let k = 0; k < 32; k++) {
              const a0 = (k * 2 * Math.PI) / 32,
                a1 = ((k + 1) * 2 * Math.PI) / 32,
                p0 = ct.slice(),
                p1 = ct.slice(),
                u = (ax + 1) % 3,
                v = (ax + 2) % 3;
              p0[u] += m.brad * Math.cos(a0);
              p0[v] += m.brad * Math.sin(a0);
              p1[u] += m.brad * Math.cos(a1);
              p1[v] += m.brad * Math.sin(a1);
              ln(p0, p1);
            }
        c.stroke();
      }
      c.restore();
    };
    const push = (a, b, cc, col, tex) => {
      const A = proj(a.c),
        B = proj(b.c),
        Cq = proj(cc.c);
      tris.push({
        p: [A, B, Cq],
        uv: tex ? [a.u, a.v, b.u, b.v, cc.u, cc.v] : null,
        d: (a.c[2] + b.c[2] + cc.c[2]) / 3,
        col,
        tex,
      });
    };
    const lerp = (p, q, k) => ({
      c: p.c.map((v, i) => v + (q.c[i] - v) * k),
      u: p.u + (q.u - p.u) * k,
      v: p.v + (q.v - p.v) * k,
    });
    function emit(a, b, cc, col, tex) {
      const inp = [a, b, cc],
        out = [];
      for (let i = 0; i < 3; i++) {
        const p = inp[i],
          q = inp[(i + 1) % 3],
          pi = p.c[2] >= NEAR,
          qi = q.c[2] >= NEAR;
        if (pi) out.push(p);
        if (pi !== qi) out.push(lerp(p, q, (NEAR - p.c[2]) / (q.c[2] - p.c[2])));
      }
      if (out.length < 3) return;
      for (let k = 1; k + 1 < out.length; k++) {
        const A = out[0],
          B = out[k],
          Cc = out[k + 1],
          s3 = [A, B, Cc].map(q => [(fo * q.c[0]) / q.c[2], (fo * q.c[1]) / q.c[2]]);
        const L = Math.max(
          Math.hypot(s3[1][0] - s3[0][0], s3[1][1] - s3[0][1]),
          Math.hypot(s3[2][0] - s3[1][0], s3[2][1] - s3[1][1]),
          Math.hypot(s3[0][0] - s3[2][0], s3[0][1] - s3[2][1]),
        );
        const N = Math.min(12, Math.max(1, Math.ceil(L / (tex ? 40 : 90))));
        if (N === 1) {
          push(A, B, Cc, col, tex);
          continue;
        }
        const bary = (i, j) => {
          const wb = i / N,
            wc = j / N,
            wa = 1 - wb - wc;
          return {
            c: [0, 1, 2].map(q => A.c[q] * wa + B.c[q] * wb + Cc.c[q] * wc),
            u: A.u * wa + B.u * wb + Cc.u * wc,
            v: A.v * wa + B.v * wb + Cc.v * wc,
          };
        };
        for (let i = 0; i < N; i++)
          for (let j = 0; j < N - i; j++) {
            const p0 = bary(i, j),
              p1 = bary(i + 1, j),
              p2 = bary(i, j + 1);
            push(p0, p1, p2, col, tex);
            if (i + j + 1 < N) push(p1, bary(i + 1, j + 1), p2, col, tex);
          }
      }
    }
    // SteamFunk 3D 기체: 보는 방향에 가장 가까운 축으로 칸 가운데마다 자른 층 — 층 하나 = 칸 하나가 화소 하나인 그림 (모아 둔 큰 그림의 한 칸) 을 부드럽게 늘림
    //   실행기 render.c 의 gasDraw3 은 꼭짓점마다 투명도인 삼각형 · Lite 는 캔버스 2D 라 그림 조각 (조각마다 네 모서리에 가장 가깝게 맞춘 평행사변형 — 원근으로 모서리가 0.5 픽셀 넘게 어긋나면 반으로 나눔 · 깊이 정렬은 3D 삼각형과 함께)
    //   층 하나의 투명도 = 1 − e^(−밀도 × 짙기 × 2 / 층 수) · 빈 조각은 건너뜀 (칸마다 보이는지의 누적 합)
    const gasDraw3 = o => {
      const g = o.gas;
      let ax = 0;
      for (let a = 1; a < 3; a++) if (Math.abs(F[a]) > Math.abs(F[ax])) ax = a;
      const b = (ax + 1) % 3,
        cc = (ax + 2) % 3,
        N = g.N,
        st = [1, g.nx, g.sxy],
        Wb = N[b],
        Hc = N[cc],
        Na = N[ax];
      if (Wb < 2 || Hc < 2) return;
      const SH = Hc + 2,
        AW = Wb + 2,
        AH = SH * Na,
        IW = Wb + 1,
        IS = IW * (Hc + 1); // 층마다 둘레 1 화소는 비움 (늘릴 때 옆 층이 번지지 않게) · IW · IS = 누적 합 한 줄 · 한 층
      if (!g.cv3 || g.cv3.width !== AW || g.cv3.height !== AH) {
        g.cv3 = document.createElement('canvas');
        g.cv3.width = AW;
        g.cv3.height = AH;
        g.img3 = g.cv3.getContext('2d').createImageData(AW, AH);
        g.ax3 = -1;
        g.oc3 = new Uint8Array(Wb * Hc);
        g.is3 = new Int32Array(IS * Na);
      }
      if (g.dirty || g.ax3 !== ax) {
        const c0 = hexRgb(g.color),
          c1 = g.hasHot ? hexRgb(g.hot) : c0,
          px = g.img3.data,
          D = g.d,
          T = g.T,
          hot = g.hasHot,
          kk = (g.opac * 2) / Na,
          hk = ((0.35 * 2) / Na) * 4,
          oc = g.oc3,
          I = g.is3;
        for (let k = 0; k < Na; k++) {
          oc.fill(0);
          let any = 0;
          for (let j = 0; j < Hc; j++) {
            let id = k * st[ax] + j * st[cc],
              q = ((k * SH + 1 + j) * AW + 1) * 4;
            for (let i = 0; i < Wb; i++, id += st[b], q += 4) {
              const d = D[id],
                t = T[id];
              if (d === 0 && t === 0) {
                px[q + 3] = 0;
                continue;
              }
              const h = hot ? Math.min(1, t * 1.2) : 0;
              let a = d > 0 ? 1 - Math.exp(-d * kk) : 0;
              if (hot && t > 0.05) a = Math.min(1, a + hk * Math.min(1, t));
              px[q] = c0[0] + (c1[0] - c0[0]) * h;
              px[q + 1] = c0[1] + (c1[1] - c0[1]) * h;
              px[q + 2] = c0[2] + (c1[2] - c0[2]) * h;
              px[q + 3] = a * 255 + 0.5;
              if (a > 0.008) {
                any = 1;
                for (let y = Math.max(0, j - 1); y <= Math.min(Hc - 1, j + 1); y++)
                  for (let x = Math.max(0, i - 1); x <= Math.min(Wb - 1, i + 1); x++) oc[y * Wb + x] = 1;
              } // 늘리면 옆 칸까지 번지므로 둘레도
            }
          }
          const o0 = k * IS;
          if (!any) {
            I[o0 + IS - 1] = 0;
            continue;
          } // 빈 층 (누적 합의 끝 = 0)
          for (let i = 0; i < IW; i++) I[o0 + i] = 0;
          for (let j = 0; j < Hc; j++) {
            let r = 0;
            I[o0 + (j + 1) * IW] = 0;
            for (let i = 0; i < Wb; i++) {
              r += oc[j * Wb + i];
              I[o0 + (j + 1) * IW + i + 1] = I[o0 + j * IW + i + 1] + r;
            }
          }
        }
        g.cv3.getContext('2d').putImageData(g.img3, 0, 0);
        g.dirty = 0;
        g.ax3 = ax;
      }
      const al = o.alpha != null ? o.alpha / 255 : 1,
        cs = g.cs,
        lo = g.lo,
        I = g.is3,
        Wp = [0, 0, 0];
      const cam = (i, j, k) => {
        Wp[ax] = lo[ax] + (k + 0.5) * cs;
        Wp[b] = lo[b] + i * cs;
        Wp[cc] = lo[cc] + j * cs;
        const d = v3sub(Wp, E);
        return [v3dot(d, R), v3dot(d, U), v3dot(d, F)];
      };
      const piece = (k, i0, j0, i1, j1, lv) => {
        const o0 = k * IS,
          full = I[o0 + j1 * IW + i1] - I[o0 + j0 * IW + i1] - I[o0 + j1 * IW + i0] + I[o0 + j0 * IW + i0];
        if (full === 0) return; // 빈 조각
        const Q = [cam(i0, j0, k), cam(i1, j0, k), cam(i1, j1, k), cam(i0, j1, k)],
          near = Q[0][2] < NEAR || Q[1][2] < NEAR || Q[2][2] < NEAR || Q[3][2] < NEAR,
          can = lv < 7 && (i1 - i0 > 1 || j1 - j0 > 1);
        let P = null,
          err = 0;
        if (!near) {
          P = Q.map(proj);
          err = Math.hypot(P[0][0] - P[1][0] + P[2][0] - P[3][0], P[0][1] - P[1][1] + P[2][1] - P[3][1]) / 4;
        }
        // 원근으로 어긋남 · 반 넘게 비었으면 (칠할 넓이를 줄임) 나눔
        if ((near || err > 0.5 || (full < 0.6 * (i1 - i0) * (j1 - j0) && i1 - i0 >= 6 && j1 - j0 >= 6)) && can) {
          const im = i1 - i0 > 1 ? (i0 + i1) >> 1 : i1,
            jm = j1 - j0 > 1 ? (j0 + j1) >> 1 : j1;
          piece(k, i0, j0, im, jm, lv + 1);
          if (im < i1) piece(k, im, j0, i1, jm, lv + 1);
          if (jm < j1) {
            piece(k, i0, jm, im, j1, lv + 1);
            if (im < i1) piece(k, im, jm, i1, j1, lv + 1);
          }
          return;
        }
        if (near) return;
        tris.push({
          gas: g.cv3,
          src: [i0 + 1, k * SH + 1 + j0, i1 - i0, j1 - j0],
          q: P,
          d: (Q[0][2] + Q[1][2] + Q[2][2] + Q[3][2]) / 4,
          col: [255, 255, 255, al],
        });
      };
      for (let k = 0; k < Na; k++) if (I[k * IS + IS - 1]) piece(k, 0, 0, Wb, Hc, 0);
    };
    const LO = [];
    for (const o of list) if (o.kind === 'm3d' && o.m3 && o.m3.lightK > 0 && !o.off && LO.length < 16) LO.push(o); // (0.9.3) 광원 오브젝트 (oje.setObjLight)
    for (const o of list) {
      if (o.gas) {
        if (o.gas.dim === 3 && o.kind === 'm3d' && !o.off && o.alpha !== 0) gasDraw3(o);
        continue;
      } // SteamFunk 기체
      if (o.kind !== 'm3d' || o.alpha === 0 || !o.m3 || !o.m3.model) continue;
      const m = o.m3,
        sf = o.soft && o.soft.dim === 3 && (!o.soft.idle || o.soft.shaped) && o.soft.model === m.model ? o.soft : null,
        md = sf ? softMeshL(m.model, sf) : m.model,
        sc = [o.scale.d[0], o.scale.d[1], m.sz],
        P = [o.pos.d[0], o.pos.d[1], m.z]; // wakppuBall: 말랑한 몸은 잘게 나눈 사본
      if (RM) {
        // 그리기 범위: 모델 전체가 밖이면 건너뜀 (둘레 구)
        if (!(md.rad > 0)) {
          let r = 1e-9;
          for (const v of md.v) r = Math.max(r, Math.hypot(v[0], v[1], v[2]));
          md.rad = r;
        }
        const Rr = md.rad * Math.max(Math.abs(sc[0]), Math.abs(sc[1]), Math.abs(sc[2])),
          d = v3sub(P, E);
        if (RD > 0 && Math.hypot(...d) - Rr > RD) continue;
        if (RM === 2) {
          const cc = [v3dot(d, R), v3dot(d, U), v3dot(d, F)];
          let out = cc[2] < NEAR - Rr;
          for (let k = 0; k < 4 && !out; k++) {
            const nl = k < 2 ? Math.hypot(fo, HW) : Math.hypot(fo, HH);
            if (frP(k, cc) < -Rr * nl) out = true;
          }
          if (out) continue;
        }
      }
      const rx = m.rot[0] * D2R,
        ry = m.rot[1] * D2R,
        rz = m.rot[2] * D2R,
        cx = Math.cos(rx),
        sx = Math.sin(rx),
        cy = Math.cos(ry),
        sy = Math.sin(ry),
        cz = Math.cos(rz),
        sz = Math.sin(rz);
      const W = [],
        Cm = [],
        VC = sf && sf.comp ? [] : null,
        sq = [0, 0, 0],
        sd = [0, 0, 0]; // VC = 갈라진 소프트바디의 꼭짓점마다 조각
      const xf = (X, Y, Z) => {
        let x = X * sc[0],
          y = Y * sc[1],
          z = Z * sc[2],
          t;
        t = x * cz - y * sz;
        y = x * sz + y * cz;
        x = t;
        t = y * cx - z * sx;
        z = y * sx + z * cx;
        y = t;
        t = x * cy + z * sy;
        z = -x * sy + z * cy;
        x = t;
        const w = [x + P[0], y + P[1], z + P[2]],
          d = v3sub(w, E);
        W.push(w);
        Cm.push([v3dot(d, R), v3dot(d, U), v3dot(d, F)]);
        return W.length - 1;
      };
      for (const v of md.v) {
        // 크기 → Z → X → Y 로 돌림 → 위치
        let x = v[0],
          y = v[1],
          z = v[2];
        if (sf) {
          for (let a = 0; a < 3; a++) sq[a] = (v[a] - sf.lo[a]) / sf.ext[a];
          if (VC) {
            const k = softComp(sf, sq);
            VC.push(k);
            softAtC(sf, sq, k, sd);
          } else softAt(sf, sq, sd);
          x += sd[0] * sf.ext[0];
          y += sd[1] * sf.ext[1];
          z += sd[2] * sf.ext[2];
        }
        xf(x, y, z);
      }
      const mirror = ((sc[0] < 0) ^ (sc[1] < 0) ^ (sc[2] < 0)) === 1;
      md.p.forEach((pt, pi) => {
        const fc = faces.get(m.fids[pi]);
        if (fc && (fc.off || fc.alpha === 0)) return;
        let al = fc && fc.alpha != null ? fc.alpha : 255;
        if (o.alpha != null) al = (al * o.alpha) / 255;
        const [r, g, b] = hexRgb(fc ? fc.color : pt.color || o.color);
        let T = fc && fc.texture && fc.texture.ref && fc.texture.ref.img ? fc.texture : null;
        if (T && fc.texRot) {
          // mag.rotateTexture: 면의 텍스쳐를 돌린 그림으로
          const im = T.ref.img,
            full = T.full || T.x2 < 0,
            W = im.width || im.naturalWidth,
            Hh = im.height || im.naturalHeight;
          const cv = rotSrc(
            fc,
            im,
            full ? 0 : Math.min(T.x1, T.x2),
            full ? 0 : Math.min(T.y1, T.y2),
            full ? W : Math.abs(T.x2 - T.x1),
            full ? Hh : Math.abs(T.y2 - T.y1),
            !full && T.x2 < T.x1,
            !full && T.y2 < T.y1,
            'p' + T.path,
            '__rot',
          );
          if (cv) T = { ref: { img: cv, mem: T.ref.mem }, full: true, x1: 0, y1: 0, x2: -1, y2: -1, path: T.path };
        }
        if (T && T.ref.mem) T.ref.mem.t = JBMEM.n;
        const pc = [0, 0, 0];
        if (LO.length && pt.t.length) {
          for (const tr of pt.t) for (const q of tr) for (let a = 0; a < 3; a++) pc[a] += W[q][a];
          for (let a = 0; a < 3; a++) pc[a] /= 3 * pt.t.length;
        } // 광원은 면 가운데에서 잼
        const fg = fc && fc.m3 && fc.m3.glow > 0 ? fc.m3 : m,
          gk = fg.glow || 0,
          gc = fg.glowC || [0, 0, 0];
        pt.t.forEach((tr, ti) => {
          let ia = tr[0],
            ib = tr[1],
            ic = tr[2];
          if (VC && sf.cgone && sf.cgone[VC[ia]] && sf.cgone[VC[ib]] && sf.cgone[VC[ic]]) return; // 사라진 조각 (setDebrisLife)
          if (VC && (VC[ia] !== VC[ib] || VC[ia] !== VC[ic])) {
            // 두 조각에 걸친 삼각형: 가운데 자리의 조각 하나로 세 꼭짓점을 다시 셈 (금이 생기지 않게)
            for (let a = 0; a < 3; a++) sq[a] = ((md.v[ia][a] + md.v[ib][a] + md.v[ic][a]) / 3 - sf.lo[a]) / sf.ext[a];
            const cc = softComp(sf, sq),
              ix = [ia, ib, ic].map(q => {
                const v = md.v[q];
                for (let a = 0; a < 3; a++) sq[a] = (v[a] - sf.lo[a]) / sf.ext[a];
                softAtC(sf, sq, cc, sd);
                return xf(v[0] + sd[0] * sf.ext[0], v[1] + sd[1] * sf.ext[1], v[2] + sd[2] * sf.ext[2]);
              });
            [ia, ib, ic] = ix;
          }
          if (mirror) {
            const q = ib;
            ib = ic;
            ic = q;
          }
          const nn = v3norm(v3cross(v3sub(W[ib], W[ia]), v3sub(W[ic], W[ia])));
          if (v3dot(nn, v3sub(E, W[ia])) <= 0) return; // 뒷면
          if (RM) {
            // range: 눈에서 거리 안의 폴리곤만 · watchable: 화면 (시야) 안에 걸친 폴리곤만 (+ 거리)
            if (RD > 0 && triDist2(E, W[ia], W[ib], W[ic]) > RD * RD) return;
            if (RM === 2) {
              let out = Cm[ia][2] < NEAR && Cm[ib][2] < NEAR && Cm[ic][2] < NEAR;
              for (let k = 0; k < 4 && !out; k++) out = frP(k, Cm[ia]) < 0 && frP(k, Cm[ib]) < 0 && frP(k, Cm[ic]) < 0;
              if (out) return;
            }
          }
          const lit = C.amb + (1 - C.amb) * Math.max(0, v3dot(nn, C.light)),
            lc = [lit, lit, lit];
          for (const lo of LO) {
            if (lo === o) continue;
            const d = [lo.pos.d[0] - pc[0], lo.pos.d[1] - pc[1], lo.m3.z - pc[2]],
              dd = v3dot(d, d),
              dl = Math.sqrt(dd);
            const f = ((dl < 1e-9 ? 1 : Math.max(0, v3dot(nn, d) / dl)) * lo.m3.lightK) / (1 + dd / 16);
            for (let q = 0; q < 3; q++) lc[q] += f * lo.m3.lightC[q];
          }
          const col = [
            Math.min(255, r * lc[0] + 255 * gk * gc[0]),
            Math.min(255, g * lc[1] + 255 * gk * gc[1]),
            Math.min(255, b * lc[2] + 255 * gk * gc[2]),
            al / 255,
          ];
          if (Cm[ia][2] > NEAR && Cm[ib][2] > NEAR && Cm[ic][2] > NEAR)
            H3.push({
              face: fc ? fc.id : null,
              model: o.id,
              p: [ia, ib, ic].map(q => proj(Cm[q])),
              d: (Cm[ia][2] + Cm[ib][2] + Cm[ic][2]) / 3,
            });
          const uv = T ? pt.uv[ti] : null,
            ka = 0,
            kb = mirror ? 2 : 1,
            kc = mirror ? 1 : 2;
          const A = { c: Cm[ia], u: uv ? uv[ka * 2] : 0, v: uv ? uv[ka * 2 + 1] : 0 },
            B = { c: Cm[ib], u: uv ? uv[kb * 2] : 0, v: uv ? uv[kb * 2 + 1] : 0 },
            Cc = { c: Cm[ic], u: uv ? uv[kc * 2] : 0, v: uv ? uv[kc * 2 + 1] : 0 };
          if (uv) {
            const ku = Math.floor(Math.min(A.u, B.u, Cc.u) + 1e-6),
              kv = Math.floor(Math.min(A.v, B.v, Cc.v) + 1e-6);
            for (const q of [A, B, Cc]) {
              q.u = Math.max(0, Math.min(1, q.u - ku));
              q.v = Math.max(0, Math.min(1, q.v - kv));
            }
          } // 반복 UV → 한 칸 안으로
          emit(A, B, Cc, col, uv ? T : null);
        });
      });
      if (VC) {
        // 깨진 안쪽 면 (fracFaces): 서로 다른 조각의 이웃 마디 사이 — 두 마디 가운데 평면에 조각마다 하나씩 · 아직 붙어 있으면 (서로 가림) · 뒷면은 넣지 않음 · 색 = 조금 어둡게 (속살)
        const na = sf.na,
          N0 = na[0] + 1,
          N1 = na[1] + 1,
          st = [1, N0, N0 * N1],
          [r, g, b] = hexRgb(o.color),
          al = (o.alpha != null ? o.alpha : 255) / 255,
          SG = [
            [-1, -1],
            [1, -1],
            [1, 1],
            [-1, 1],
          ];
        const at = (q, cmp) => {
          const x = softLatP(sf, q, cmp),
            i = xf(x[0], x[1], x[2]);
          return i;
        };
        for (let i = 0; i < sf.nn; i++) {
          const k = [i % N0, Math.floor(i / N0) % N1, Math.floor(i / (N0 * N1))];
          for (let ax = 0; ax < 3; ax++) {
            if (k[ax] >= na[ax]) continue;
            const j = i + st[ax],
              ci = sf.comp[i],
              cj = sf.comp[j];
            if (ci === cj || (sf.cgone && (sf.cgone[ci] || sf.cgone[cj]))) continue;
            const b1 = (ax + 1) % 3,
              b2 = (ax + 2) % 3,
              QA = [],
              QB = [];
            let gap = 0;
            for (let cn = 0; cn < 4; cn++) {
              const q = [0, 0, 0];
              q[ax] = (k[ax] + 0.5) / na[ax];
              q[b1] = Math.min(1, Math.max(0, (k[b1] + 0.5 * SG[cn][0]) / na[b1]));
              q[b2] = Math.min(1, Math.max(0, (k[b2] + 0.5 * SG[cn][1]) / na[b2]));
              const A = at(q, ci),
                B = at(q, cj);
              QA.push(A);
              QB.push(B);
              const d = v3sub(W[A], W[B]);
              gap = Math.max(gap, v3dot(d, d));
            }
            const cell = (Math.abs(sc[ax]) * sf.ext[ax]) / na[ax];
            if (gap < (0.04 * cell) ** 2) continue; // 아직 붙어 있음
            for (let side = 0; side < 2; side++) {
              const Q = side ? QB : QA,
                node = side ? j : i,
                cc = side ? cj : ci,
                qn = [0, 1, 2].map(a => (Math.floor(node / st[a]) % (na[a] + 1)) / na[a]),
                Wn = W[at(qn, cc)];
              const ctr = [0, 0, 0];
              for (const q of Q) for (let a = 0; a < 3; a++) ctr[a] += W[q][a] / 4;
              const out = v3sub(ctr, Wn);
              for (let t = 0; t < 2; t++) {
                let ia = Q[0],
                  ib = Q[t ? 2 : 1],
                  ic = Q[t ? 3 : 2];
                let nn = v3cross(v3sub(W[ib], W[ia]), v3sub(W[ic], W[ia]));
                if (v3dot(nn, nn) < 1e-24) continue;
                nn = v3norm(nn);
                if (v3dot(nn, out) < 0) {
                  const q = ib;
                  ib = ic;
                  ic = q;
                  nn = nn.map(v => -v);
                }
                if (v3dot(nn, v3sub(E, W[ia])) <= 0) continue; // 뒷면
                if (RM) {
                  if (RD > 0 && triDist2(E, W[ia], W[ib], W[ic]) > RD * RD) continue;
                  if (RM === 2) {
                    let ou = Cm[ia][2] < NEAR && Cm[ib][2] < NEAR && Cm[ic][2] < NEAR;
                    for (let kk = 0; kk < 4 && !ou; kk++)
                      ou = frP(kk, Cm[ia]) < 0 && frP(kk, Cm[ib]) < 0 && frP(kk, Cm[ic]) < 0;
                    if (ou) continue;
                  }
                }
                const lit = C.amb + (1 - C.amb) * Math.max(0, v3dot(nn, C.light)),
                  lc = [lit, lit, lit];
                for (const lo of LO) {
                  if (lo === o) continue;
                  const d = [lo.pos.d[0] - ctr[0], lo.pos.d[1] - ctr[1], lo.m3.z - ctr[2]],
                    dd = v3dot(d, d),
                    dl = Math.sqrt(dd);
                  const f = ((dl < 1e-9 ? 1 : Math.max(0, v3dot(nn, d) / dl)) * lo.m3.lightK) / (1 + dd / 16);
                  for (let q = 0; q < 3; q++) lc[q] += f * lo.m3.lightC[q];
                }
                const col = [
                  Math.min(255, r * 0.8 * lc[0]),
                  Math.min(255, g * 0.8 * lc[1]),
                  Math.min(255, b * 0.8 * lc[2]),
                  al,
                ];
                if (Cm[ia][2] > NEAR && Cm[ib][2] > NEAR && Cm[ic][2] > NEAR)
                  H3.push({
                    face: null,
                    model: o.id,
                    p: [ia, ib, ic].map(q => proj(Cm[q])),
                    d: (Cm[ia][2] + Cm[ib][2] + Cm[ic][2]) / 3,
                  });
                emit({ c: Cm[ia], u: 0, v: 0 }, { c: Cm[ib], u: 0, v: 0 }, { c: Cm[ic], u: 0, v: 0 }, col, null);
              }
            }
          }
        }
      }
    }
    let fogA = 0;
    const fogC = [0, 0, 0];
    function fogCov() {
      if (fogA <= 0.004) return;
      const al = Math.min(0.92, 1 - Math.exp(-fogA));
      c.save();
      c.setTransform(1, 0, 0, 1, 0, 0);
      c.globalAlpha = 1;
      c.fillStyle = `rgba(${fogC.map(v => (v / fogA) | 0).join(',')},${al})`;
      c.fillRect(0, 0, c.canvas.width, c.canvas.height);
      c.restore();
    }
    if (list.fog)
      for (const q of list.fog) {
        // 점 안개 (3D): 카메라를 보는 덩어리 · 카메라가 덩어리 안이면 화면을 덮음
        if (q.dim !== 3) continue;
        let a = fogFade(q) * q.a;
        if (a <= 0.004) continue;
        const r = q.r0 * (0.6 + (0.8 * q.age) / q.life),
          d = v3sub(q.p, E),
          d2 = v3dot(d, d);
        if (d2 < r * r) {
          const k = a * (1 - Math.sqrt(d2) / r) * 0.6;
          for (let i = 0; i < 3; i++) fogC[i] += q.c[i] * k;
          fogA += k;
        }
        if (d2 < r * r * 0.5) continue;
        a *= Math.min(1, (Math.sqrt(d2) - r * 0.7) / (r * 0.6 + 1e-9));
        const z = v3dot(d, F);
        if (z < NEAR) continue;
        const P = proj([v3dot(d, R), v3dot(d, U), z]);
        tris.push({ fog: q, d: z, x: P[0], y: P[1], r: (r * fo) / z, a, rot: q.k * 2.399963 });
      }
    if (!tris.length) {
      fogCov();
      wire();
      return;
    }
    tris.sort((a, b) => b.d - a.d);
    c.save();
    c.setTransform(1, 0, 0, 1, 0, 0);
    c.globalCompositeOperation = 'source-over';
    const sm0 = c.imageSmoothingEnabled;
    for (const t of tris) {
      if (t.fog) {
        fogPuff(c, t.fog, t.x, t.y, t.r, t.a, t.rot);
        continue;
      }
      if (t.gas) {
        // SteamFunk 층 조각: 네 모서리에 가장 가깝게 맞춘 평행사변형으로 늘림
        const [P0, P1, P2, P3] = t.q,
          e0 = (P1[0] - P0[0] + P2[0] - P3[0]) / 2,
          e1 = (P1[1] - P0[1] + P2[1] - P3[1]) / 2,
          f0 = (P3[0] - P0[0] + P2[0] - P1[0]) / 2,
          f1 = (P3[1] - P0[1] + P2[1] - P1[1]) / 2;
        const ox = (P0[0] + P1[0] + P2[0] + P3[0]) / 4 - (e0 + f0) / 2,
          oy = (P0[1] + P1[1] + P2[1] + P3[1]) / 4 - (e1 + f1) / 2,
          sr = t.src;
        c.globalAlpha = t.col[3];
        c.imageSmoothingEnabled = true;
        c.setTransform(e0, e1, f0, f1, ox, oy);
        c.drawImage(t.gas, sr[0], sr[1], sr[2], sr[3], 0, 0, 1, 1);
        c.setTransform(1, 0, 0, 1, 0, 0);
        c.imageSmoothingEnabled = sm0;
        continue;
      }
      const [A, B, Cq] = t.p,
        rgba = `rgba(${t.col[0] | 0},${t.col[1] | 0},${t.col[2] | 0},${t.col[3]})`;
      if (!t.tex) {
        c.globalAlpha = 1;
        c.fillStyle = rgba;
        c.beginPath();
        c.moveTo(A[0], A[1]);
        c.lineTo(B[0], B[1]);
        c.lineTo(Cq[0], Cq[1]);
        c.closePath();
        c.fill();
        if (t.col[3] >= 1) {
          c.strokeStyle = rgba;
          c.lineWidth = 1.2;
          c.lineJoin = 'round';
          c.stroke();
        }
        continue;
      }
      const T = t.tex,
        img = T.ref.img,
        full = T.full || T.x2 < 0,
        x1 = full ? 0 : Math.min(T.x1, T.x2),
        y1 = full ? 0 : Math.min(T.y1, T.y2),
        rw = full ? img.width || img.naturalWidth : Math.abs(T.x2 - T.x1),
        rh = full ? img.height || img.naturalHeight : Math.abs(T.y2 - T.y1);
      const fx = !full && T.x2 < T.x1,
        fy = !full && T.y2 < T.y1,
        U_ = k => {
          let u = t.uv[k * 2],
            v = t.uv[k * 2 + 1];
          if (fx) u = 1 - u;
          if (fy) v = 1 - v;
          return [x1 + u * rw, y1 + v * rh];
        };
      const [u0, v0] = U_(0),
        [u1, v1] = U_(1),
        [u2, v2] = U_(2),
        den = (u1 - u0) * (v2 - v0) - (u2 - u0) * (v1 - v0);
      if (Math.abs(den) < 1e-9) continue;
      const a = ((B[0] - A[0]) * (v2 - v0) - (Cq[0] - A[0]) * (v1 - v0)) / den,
        cc = ((Cq[0] - A[0]) * (u1 - u0) - (B[0] - A[0]) * (u2 - u0)) / den,
        b = ((B[1] - A[1]) * (v2 - v0) - (Cq[1] - A[1]) * (v1 - v0)) / den,
        dd = ((Cq[1] - A[1]) * (u1 - u0) - (B[1] - A[1]) * (u2 - u0)) / den;
      const ox = (A[0] + B[0] + Cq[0]) / 3,
        oy = (A[1] + B[1] + Cq[1]) / 3,
        gr = q => {
          const dx = q[0] - ox,
            dy = q[1] - oy,
            L = Math.hypot(dx, dy) || 1;
          return [q[0] + (dx / L) * 0.6, q[1] + (dy / L) * 0.6];
        }; // 이음매가 보이지 않게 조금 넓혀 자름
      const [GA, GB, GC] = [gr(A), gr(B), gr(Cq)];
      c.save();
      c.beginPath();
      c.moveTo(GA[0], GA[1]);
      c.lineTo(GB[0], GB[1]);
      c.lineTo(GC[0], GC[1]);
      c.closePath();
      c.clip();
      c.globalAlpha = t.col[3];
      c.setTransform(a, b, cc, dd, A[0] - a * u0 - cc * v0, A[1] - b * u0 - dd * v0);
      c.drawImage(img, 0, 0);
      c.setTransform(1, 0, 0, 1, 0, 0);
      if (t.col[0] < 254.5 || t.col[1] < 254.5 || t.col[2] < 254.5) {
        c.globalCompositeOperation = 'multiply';
        c.fillStyle = `rgb(${t.col[0] | 0},${t.col[1] | 0},${t.col[2] | 0})`;
        c.fillRect(
          Math.min(GA[0], GB[0], GC[0]) - 1,
          Math.min(GA[1], GB[1], GC[1]) - 1,
          Math.abs(Math.max(GA[0], GB[0], GC[0]) - Math.min(GA[0], GB[0], GC[0])) + 2,
          Math.abs(Math.max(GA[1], GB[1], GC[1]) - Math.min(GA[1], GB[1], GC[1])) + 2,
        );
        c.globalCompositeOperation = 'source-over';
      } // 색 · 밝기 (곱하기)
      c.restore();
    }
    c.restore();
    fogCov();
    wire();
  }
