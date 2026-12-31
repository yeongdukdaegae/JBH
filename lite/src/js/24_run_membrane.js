  function wakPre(B) {
    // 걸음 앞: 사용자가 옮기거나 속도를 바꾼 것을 입자에 · 지워진 고무막 정리
    for (let k = MBS.length - 1; k >= 0; k--) mbValid(k);
    for (const o of B) {
      const b = sbOf(o);
      if (!b) continue;
      const m = o.m3,
        bv = bodyV(o);
      const dp = [o.pos.d[0] - b.last[0], o.pos.d[1] - b.last[1], m.z - b.last[2]],
        dv = [bv[0] - b.lastV[0], bv[1] - b.lastV[1], bv[2] - b.lastV[2]];
      if (dot3(dp, dp) > 1e-18)
        for (let p = 0; p < b.np; p++)
          for (let a = 0; a < 3; a++) {
            b.x[p * 3 + a] += dp[a];
            b.xp[p * 3 + a] += dp[a];
          }
      if (dot3(dv, dv) > 1e-18) for (let p = 0; p < b.np; p++) for (let a = 0; a < 3; a++) b.v[p * 3 + a] += dv[a];
      b.hit = 0;
    }
  }
  function wakSync(B) {
    // 걸음 뒤: 오브젝트 자리 · 돌림 · 속도 · 그리기 마디 · 고무막 모델 꼭짓점
    for (const o of B) {
      const b = sbOf(o);
      if (!b) continue;
      const m = o.m3,
        s = o.soft;
      softBox(o);
      const d = mvR(b.R, b.bl);
      o.pos.d[0] = b.c[0] - d[0];
      o.pos.d[1] = b.c[1] - d[1];
      m.z = b.c[2] - d[2];
      rotEul(b.R, m.rot);
      m.boff = m.brot ? b.bl.slice() : d;
      m.bvel = Array.from(b.vc);
      b.last = [o.pos.d[0], o.pos.d[1], m.z];
      b.lastV = m.bvel.slice();
      if (b.hit) {
        m.bcolN = boxN;
        m.bcolWith = b.hitId;
      }
      const sc = [o.scale.d[0], o.scale.d[1], m.sz],
        w = [0, 0, 0],
        l = [0, 0, 0],
        free = b.split || s.el < 1;
      for (let p = 0; p < b.np; p++) {
        w[0] = b.x[p * 3] - b.c[0];
        w[1] = b.x[p * 3 + 1] - b.c[1];
        w[2] = b.x[p * 3 + 2] - b.c[2];
        mRT(b.R, 0, w, 0, l, 0);
        for (let a = 0; a < 3; a++) {
          const k = Math.abs(sc[a]) > 1e-9 ? sc[a] : 1,
            u = (l[a] - b.r0[p * 3 + a]) / k / s.ext[a];
          s.u[p * 3 + a] = free ? u : u > 1 ? 1 : u < -1 ? -1 : u;
        }
      }
      s.idle = 0;
    }
    for (const M of MBS) {
      const o = objects.get(M.id);
      if (!o || !o.m3) continue;
      const md = M.md;
      let r = 1e-9;
      if (M.tdirty) {
        M.tdirty = 0;
        membTris(M);
      }
      for (let p = 0; p < M.np; p++) {
        const v = md.v[p];
        v[0] = M.x[p * 3] - o.pos.d[0];
        v[1] = M.x[p * 3 + 1] - o.pos.d[1];
        v[2] = M.x[p * 3 + 2] - o.m3.z;
        r = Math.max(r, v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
      }
      md.rad = Math.sqrt(r);
    }
  }
  function membTris(M) {
    // 끊어진 연결부에 걸친 삼각형을 뺌 (윗면 · 아랫면)
    const nx = M.nx;
    for (let P = 0; P < 2 && P < M.md.p.length; P++) {
      const pt = M.md.p[P],
        t2 = [],
        u2 = [];
      for (let t = 0; t < M.t0[P].length; t++) {
        const cell = t >> 1,
          i = cell % nx,
          j = Math.floor(cell / nx),
          a = i + j * (nx + 1),
          e = a + nx + 1,
          c = a + 1,
          L = [0, 0, M.li[a * 4 + 2]];
        if (t % 2 === 0) {
          L[0] = M.li[a * 4 + 1];
          L[1] = M.li[e * 4];
        } else {
          L[0] = M.li[a * 4];
          L[1] = M.li[c * 4 + 1];
        }
        if (L.some(q => q >= 0 && !M.ok[q])) continue;
        t2.push(M.t0[P][t]);
        u2.push(M.u0[P][t]);
      }
      pt.t = t2;
      pt.uv = u2;
    }
  }
  function m3Grid(nx, nz, dx, dz) {
    // oje.c 의 m3_grid 와 같음 (부분 1 윗면 · 2 아랫면)
    const m = mbNew('membrane'),
      P = mbPart(m),
      Q = mbPart(m);
    for (let j = 0; j <= nz; j++) for (let i = 0; i <= nx; i++) m.v.push([(i - nx / 2) * dx, 0, (j - nz / 2) * dz]);
    for (let j = 0; j < nz; j++)
      for (let i = 0; i < nx; i++) {
        const a = i + j * (nx + 1),
          e = a + nx + 1,
          d = e + 1,
          c = a + 1,
          u0 = i / nx,
          u1 = (i + 1) / nx,
          v0 = j / nz,
          v1 = (j + 1) / nz;
        m.p[P].t.push([a, e, d], [a, d, c]);
        m.p[P].uv.push([u0, v0, u0, v1, u1, v1], [u0, v0, u1, v1, u1, v0]);
        m.p[Q].t.push([a, d, e], [a, c, d]);
        m.p[Q].uv.push([u0, v0, u1, v1, u0, v1], [u0, v0, u1, v0, u1, v1]);
      }
    return m;
  }
  function membMake(c, id, p, wd, k, color, mat) {
    const t = mat ? PMATS.get(mat) : null,
      adv = !!(t && t.adv);
    const den = adv && t.aden > 0 ? t.aden : 1 / 0.22,
      lo = adv && t.aden > 0 ? 2 : 6,
      hi = adv && t.aden > 0 ? 64 : 40;
    let nx = Math.round(wd[0] * den),
      nz = Math.round(wd[1] * den);
    if (nx < lo) nx = lo;
    if (nz < lo) nz = lo;
    if (nx > hi) nx = hi;
    if (nz > hi) nz = hi;
    const conn = adv && t.acon ? t.acon : 8;
    let M = membOf(id);
    const inv0 = M ? M.inv : 0,
      sres0 = M ? M.selfRes : 0;
    if (
      M &&
      (M.nx !== nx || M.nz !== nz || M.conn !== conn || Math.abs(M.w - wd[0]) > 1e-9 || Math.abs(M.d - wd[1]) > 1e-9)
    ) {
      MBS.splice(MBS.indexOf(M), 1);
      M = null;
    }
    const md = M ? M.md : m3Grid(nx, nz, wd[0] / nx, wd[1] / nz);
    modelPut(id, md, p, [1, 1, 1], color, c);
    if (!M) {
      const np = (nx + 1) * (nz + 1);
      M = {
        id,
        md,
        nx,
        nz,
        np,
        w: wd[0],
        d: wd[1],
        conn,
        x: new Float64Array(3 * np),
        xp: new Float64Array(3 * np),
        v: new Float64Array(3 * np),
        pin: new Uint8Array(np),
        li: new Int32Array(4 * np).fill(-1),
        vul: new Float64Array(np),
        selfRes: sres0,
        inv: inv0,
        torn: 0,
        tdirty: 0,
      };
      const dx = wd[0] / nx,
        dz = wd[1] / nz,
        dg = Math.sqrt(dx * dx + dz * dz),
        pre = 0.985,
        cs = [],
        cl = [];
      for (let j = 0; j <= nz; j++)
        for (let i = 0; i <= nx; i++) {
          const a = i + j * (nx + 1);
          if (i < nx) {
            M.li[a * 4] = cl.length;
            cs.push(a, a + 1);
            cl.push(dx * pre);
          }
          if (j < nz) {
            M.li[a * 4 + 1] = cl.length;
            cs.push(a, a + nx + 1);
            cl.push(dz * pre);
          }
          if (i < nx && j < nz && conn >= 6) {
            M.li[a * 4 + 2] = cl.length;
            cs.push(a, a + nx + 2);
            cl.push(dg * pre);
          }
          if (i < nx && j < nz && conn >= 8) {
            M.li[a * 4 + 3] = cl.length;
            cs.push(a + 1, a + nx + 1);
            cl.push(dg * pre);
          }
        }
      M.cs = Int32Array.from(cs);
      M.cl = Float64Array.from(cl);
      M.nc = cl.length;
      M.ok = new Uint8Array(M.nc);
      M.t0 = [0, 1].map(P => (P < md.p.length ? md.p[P].t.slice() : []));
      M.u0 = [0, 1].map(P => (P < md.p.length ? md.p[P].uv.slice() : []));
      MBS.push(M);
    }
    M.ok.fill(1);
    M.torn = 0;
    M.tdirty = 1;
    M.mat = t ? mat : null;
    M.rup = adv && t.rup ? 1 : 0;
    M.lim = adv ? t.alim : 0;
    M.k = k;
    M.P = p.slice();
    M.color = color;
    M.dx = wd[0] / nx;
    M.dz = wd[1] / nz;
    M.x0 = p[0] - wd[0] / 2;
    M.z0 = p[2] - wd[1] / 2;
    M.y0 = p[1];
    M.pr = 0.6 * Math.max(M.dx, M.dz);
    M.im = M.np / (0.25 * wd[0] * wd[1]);
    M.alpha = 8e-3 * Math.pow(10, 1 - 2 * k);
    for (let j = 0; j <= nz; j++)
      for (let i = 0; i <= nx; i++) {
        const a = i + j * (nx + 1),
          x = a * 3;
        M.x[x] = M.x0 + i * M.dx;
        M.x[x + 1] = p[1];
        M.x[x + 2] = M.z0 + j * M.dz;
        M.xp[x] = M.x[x];
        M.xp[x + 1] = M.x[x + 1];
        M.xp[x + 2] = M.x[x + 2];
        M.v[x] = M.v[x + 1] = M.v[x + 2] = 0;
        M.pin[a] = M.inv || i === 0 || j === 0 || i === nx || j === nz ? 1 : 0; // setSelfResist 0 = 불변 강체: 모든 마디 고정
      }
    for (let q = 0; q < M.np; q++) {
      md.v[q][0] = M.x[q * 3] - p[0];
      md.v[q][1] = 0;
      md.v[q][2] = M.x[q * 3 + 2] - p[2];
    }
    md.rad = 0;
    if (!boxOn) {
      boxOn = true;
      boxLast = performance.now();
    }
    ojeKick();
  }
  function setMembrane(c, env) {
    const A = c.args,
      p = mat3(ev(A[0], env), A[0]),
      m = ev(A[1], env);
    if (!m || m.r !== 1 || m.c !== 2) throw rt('matrix[1, 2] 행렬 ([x, y]) 이 필요합니다', A[1]);
    const wd = [m.d[0], m.d[1]];
    if (!(wd[0] > 0 && wd[1] > 0)) throw rt('크기는 0 보다 커야 합니다', A[1]);
    const id = idArg(c, 2, env),
      k = +ev(A[3], env);
    if (!(k >= 0 && k <= 1)) throw rt('강성은 0 ~ 1 입니다', A[3]);
    const color = parseColor(ev(A[4], env), A[4]),
      M = membOf(id);
    membMake(c, id, p, wd, k, color, M ? M.mat : null);
  }
  function membMat(c, env) {
    const id = idArg(c, 0, env),
      M = membOf(id),
      t = matOf(c, env, 1),
      mat = String(ev(c.args[1], env));
    if (t.adv && t.acon && t.acon !== 4 && t.acon !== 6 && t.acon !== 8)
      throw rt(
        `고무막의 연결부 수는 4 · 6 · 8 입니다 (머티리얼 '${mat}' 은(는) ${t.acon} 입니다 — 18 · 26 은 말랑한 몸용)`,
        c.args[1],
      );
    membMake(c, id, M.P.slice(), [M.w, M.d], M.k, M.color, mat);
  }
  function vulAt(c, pa, env, id, make) {
    // 격자 점 [x, y, z] → {a: 배열, i: 번호} (make 0 이고 없으면 null)
    const M = membOf(id),
      p = mat3(ev(pa, env), pa),
      g = [0, 0, 0];
    for (let a = 0; a < 3; a++) {
      if (p[a] !== Math.floor(p[a])) throw rt(`격자 점은 정수입니다 (받은 값: [${p.map(fmtAny).join(', ')}])`, pa);
      g[a] = p[a];
    }
    if (M) {
      if (g[1] !== 0 || g[0] < 0 || g[2] < 0 || g[0] > M.nx || g[2] > M.nz)
        throw rt(`고무막 '${id}' 의 격자 점은 [0 ~ ${M.nx}, 0, 0 ~ ${M.nz}] 입니다 (받은 값: [${g.join(', ')}])`, pa);
      return { a: M.vul, i: g[0] + g[2] * (M.nx + 1) };
    }
    let o = objOf(id, c);
    if (o.kind === 'f3d' && o.m3) o = objOf(o.m3.owner, c);
    const s = o.soft;
    if (!s || s.dim !== 3)
      throw rt(`'${id}' 은(는) 고무막도 말랑한 3D 몸도 아닙니다 (setMembrane · 다섯째 칸이 있는 머티리얼)`, c);
    const N0 = s.na[0] + 1,
      N1 = s.na[1] + 1;
    for (let a = 0; a < 3; a++)
      if (g[a] < 0 || g[a] > s.na[a])
        throw rt(
          `'${id}' 의 격자 점은 [0 ~ ${s.na[0]}, 0 ~ ${s.na[1]}, 0 ~ ${s.na[2]}] 입니다 (받은 값: [${g.join(', ')}])`,
          pa,
        );
    if (!s.vul) {
      if (!make) return null;
      s.vul = new Float64Array(s.nn);
    }
    return { a: s.vul, i: g[0] + g[1] * N0 + g[2] * N0 * N1 };
  }
  function wakQuery(e, env) {
    const r = vulAt(e, e.args[0], env, String(ev(e.args[1], env)), 0);
    return r ? r.a[r.i] : 0;
  }
  function wakPokeSB(o, p, f) {
    const b = sbOf(o);
    if (!b) return;
    const d = [b.c[0] - p[0], b.c[1] - p[1], b.c[2] - p[2]],
      sg = Math.max(b.rad, 0.05) * 0.6;
    let L = Math.hypot(d[0], d[1], d[2]);
    if (L < 1e-9) {
      d[0] = d[2] = 0;
      d[1] = -1;
      L = 1;
    }
    for (let i = 0; i < b.np; i++) {
      const e0 = b.x[i * 3] - p[0],
        e1 = b.x[i * 3 + 1] - p[1],
        e2 = b.x[i * 3 + 2] - p[2],
        w = (Math.exp(-(e0 * e0 + e1 * e1 + e2 * e2) / (sg * sg)) * f) / 100;
      for (let a = 0; a < 3; a++) b.v[i * 3 + a] += (d[a] / L) * w;
    }
  }
  function wakPokeMemb(id, p, f) {
    const M = membOf(id);
    if (!M) return false;
    const sg = 3 * Math.max(M.dx, M.dz);
    for (let i = 0; i < M.np; i++) {
      if (M.pin[i]) continue;
      const e0 = M.x[i * 3] - p[0],
        e2 = M.x[i * 3 + 2] - p[2];
      M.v[i * 3 + 1] -= (Math.exp(-(e0 * e0 + e2 * e2) / (sg * sg)) * f) / 100;
    }
    return true;
  }
  function wakObjVal(o, key, e) {
    // wak.obj.id.squashable · softBody · pieces
    if (o.kind === 'f3d' && o.m3) o = objOf(o.m3.owner, e);
    const s = o.soft;
    if (key === 'wpc') {
      if (!s) return 0;
      let k = s.comp ? s.ncomp : 1;
      if (s.comp && s.cgone) for (let c = 0; c < s.ncomp; c++) k -= s.cgone[c];
      return k;
    } // 사라진 조각은 빼고
    if (key === 'wdf') return s && s.deform ? 1 : 0;
    return !s ? 0 : key === 'wsq' ? s.squash : s.sb || s.want ? 1 : 0;
  }
  // YunMint — 3D 카메라 (메인 카메라 = CAM3 그 자체 · oje.setCamera · orbitCamera · orbitDrag 도 메인에 · 다른 카메라는 사본 · 빛 · 끌기는 카메라와 따로) — 실행기 gfx.c 의 yunCall 과 같음
  let yunOn = false,
    yunMain = -1;
  const YUN = [];
  const ycam = i => (i === yunMain ? CAM3 : YUN[i].c);
  const camClone = K => ({ ...K, eye: K.eye.slice(), at: K.at.slice(), light: K.light.slice() });
  const lookAngles = K => {
    const f = [K.at[0] - K.eye[0], K.at[1] - K.eye[1], K.at[2] - K.eye[2]],
      L = Math.max(1e-9, Math.hypot(...f));
    return [Math.asin(Math.max(-1, Math.min(1, f[1] / L))) * R2D, Math.atan2(f[0], f[2]) * R2D, K.roll || 0];
  };
  const lookSet = (K, a) => {
    const f = [K.at[0] - K.eye[0], K.at[1] - K.eye[1], K.at[2] - K.eye[2]],
      L = Math.hypot(...f) || 1,
      p = Math.max(-89.9, Math.min(89.9, a[0])) * D2R,
      y = a[1] * D2R;
    K.at = [
      K.eye[0] + L * Math.cos(p) * Math.sin(y),
      K.eye[1] + L * Math.sin(p),
      K.eye[2] + L * Math.cos(p) * Math.cos(y),
    ];
    K.roll = a[2];
    camFromEyeK(K);
  };
  const yunMoveTo = (K, e) => {
    for (let q = 0; q < 3; q++) {
      K.at[q] += e[q] - K.eye[q];
      K.eye[q] = e[q];
    }
  };
  function yunStep(now) {
    // 돌거나 움직이거나 따라가는 카메라가 있으면 true
    let more = false;
    YUN.forEach((y, i) => {
      const K = ycam(i);
      let ch = false;
      if (y.mv) {
        const t = Math.min(1, (now - y.mv.s) / y.mv.ms);
        yunMoveTo(
          K,
          y.mv.f.map((v, q) => v + (y.mv.t[q] - v) * t),
        );
        camFromEyeK(K);
        ch = true;
        if (t >= 1) y.mv = null;
        else more = true;
      }
      if (y.rv) {
        const t = Math.min(1, (now - y.rv.s) / y.rv.ms);
        lookSet(
          K,
          y.rv.f.map((v, q) => v + (y.rv.t[q] - v) * t),
        );
        ch = true;
        if (t >= 1) y.rv = null;
        else more = true;
      }
      if (y.follow) {
        more = true;
        let tg = objects.get(y.follow);
        if (tg && tg.kind === 'f3d') tg = objects.get(tg.m3.owner);
        if (tg && tg.kind === 'm3d') {
          const at = [tg.pos.d[0], tg.pos.d[1], tg.m3.z];
          if (at.some((v, q) => v !== K.at[q])) {
            for (let q = 0; q < 3; q++) {
              K.eye[q] += at[q] - K.at[q];
              K.at[q] = at[q];
            }
            ch = true;
          }
        }
      }
      if (ch && i === yunMain) redraw();
    });
    return more;
  }
  function yunCall(c, env, n) {
    const A = c.args;
    if (n === 'setUpCam') {
      if (!yunOn) {
        yunOn = true;
        YUN.length = 0;
        YUN.push({ name: 'default', c: camClone(CAM3) });
        yunMain = 0;
        io.sys && io.sys('YunMint: 3D 카메라 기능 활성화 (cam.default)');
      }
      return;
    }
    if (!yunOn) throw rt(`카메라 기능이 꺼져 있습니다 — 먼저 ${c.lib}.setUpCam(); 을 실행하십시오`, c);
    const nm = String(ev(A[0], env));
    if (!nm || /[<>.]/.test(nm))
      throw rt(`카메라 이름이 올바르지 않습니다 (비어 있거나 < > . 이 들어감): "${nm}"`, A[0]);
    const i = YUN.findIndex(y => y.name === nm);
    if (n === 'setCam') {
      if (i >= 0) throw rt(`카메라 '${nm}' 이(가) 이미 있습니다`, A[0]);
      const k = camClone(CAM3);
      k.zoom = 1;
      YUN.push({ name: nm, c: k });
      return;
    }
    if (i < 0) throw rt(`카메라 '${nm}' 이(가) 없습니다 (${c.lib}.setCam("${nm}"); 으로 먼저 만드십시오)`, A[0]);
    const y = YUN[i],
      K = ycam(i),
      rd = () => {
        if (i === yunMain) redraw();
      };
    if (n === 'setMainCamas') {
      if (i !== yunMain) {
        const g = CAM3;
        YUN[yunMain].c = CAM3;
        const nc = y.c;
        nc.light = g.light.slice();
        nc.amb = g.amb;
        nc.drag = g.drag;
        CAM3 = nc;
        yunMain = i;
        redraw();
      } // 빛 · 끌기는 카메라와 따로
      return;
    }
    if (n === 'setZoom') {
      const z = +ev(A[1], env);
      if (!(z > 0)) throw rt(`배율은 0 보다 커야 합니다 (받은 값: ${fmtAny(z)})`, A[1]);
      K.zoom = z;
      rd();
      return;
    }
    const msOf = what => {
      const ms = c.forExpr ? +ev(c.forExpr, env) : 0;
      if (!(ms >= 0)) throw rt(`${what} 시간은 0 이상이어야 합니다 (받은 값: ${fmtAny(ms)})`, c.forExpr);
      return ms;
    };
    if (n === 'moveCamto') {
      const to = mat3(ev(A[1], env), A[1]),
        ms = msOf('이동');
      y.follow = null;
      if (!ms) {
        y.mv = null;
        yunMoveTo(K, to);
        camFromEyeK(K);
        rd();
        return;
      }
      y.mv = { f: K.eye.slice(), t: to, s: performance.now(), ms };
      ojeKick();
      return;
    }
    if (n === 'rotateCam') {
      const d = mat3(ev(A[1], env), A[1]),
        ms = msOf('돌리는');
      const a = y.rv ? y.rv.t.slice() : lookAngles(K),
        to = [Math.max(-89.9, Math.min(89.9, a[0] + d[0])), a[1] + d[1], a[2] + d[2]]; // 도는 중이면 그 목표에서 더
      if (!ms) {
        y.rv = null;
        lookSet(K, to);
        rd();
        return;
      }
      y.rv = { f: lookAngles(K), t: to, s: performance.now(), ms };
      ojeKick();
      return;
    }
    if (n === 'follow') {
      const g = objOf(String(ev(A[1], env)), A[1]);
      if (g.kind !== 'm3d' && g.kind !== 'f3d')
        throw rt(`YunMint 카메라는 3D 모델만 따라갑니다 ('${g.id}' 은(는) UI)`, A[1]);
      y.follow = g.id;
      ojeKick();
      return;
    }
    if (n === 'followOut') {
      y.follow = null;
      return;
    }
    if (n === 'lookAt') {
      const v = ev(A[1], env);
      let t;
      if (typeof v === 'string') {
        let g = objOf(v, A[1]);
        if (g.kind === 'f3d') g = objOf(g.m3.owner, A[1]);
        if (g.kind !== 'm3d') throw rt(`'${g.id}' 은(는) 3D 모델이 아닙니다`, A[1]);
        t = [g.pos.d[0], g.pos.d[1], g.m3.z];
      } else if (v && v.r === 1 && v.c === 3) t = v.d.slice();
      else throw rt(`lookAt 에는 모델 id (문자열) 나 [x, y, z] 를 넣습니다 (받은 값: ${fmtAny(v)})`, A[1]);
      y.follow = null;
      y.rv = null;
      K.at = t;
      camFromEyeK(K);
      rd();
      return;
    }
    if (n === 'setFov') {
      const f = +ev(A[1], env);
      if (!(f >= 5 && f <= 170)) throw rt('시야각은 5 ~ 170 도입니다', A[1]);
      K.fov = f;
      rd();
      return;
    }
    if (n === 'orbit') {
      const yw = +ev(A[1], env),
        p = +ev(A[2], env),
        d = +ev(A[3], env);
      if (!(d > 0)) throw rt('거리는 0 보다 커야 합니다', A[3]);
      y.mv = y.rv = null;
      K.yaw = yw;
      K.pitch = Math.max(-89, Math.min(89, p));
      K.dist = d;
      K.orbit = true;
      camOrbitK(K);
      rd();
      return;
    }
  }
