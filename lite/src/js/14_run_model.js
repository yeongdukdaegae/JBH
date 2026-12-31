  function m3Sphere(seg) {
    if (m3Cache.has('@sphere')) return m3Cache.get('@sphere');
    const m = mbNew('sphere'),
      P = mbPart(m),
      W = seg * 2;
    for (let i = 0; i <= seg; i++)
      for (let j = 0; j <= W; j++) {
        const th = (Math.PI * i) / seg,
          ph = (2 * Math.PI * j) / W;
        m.v.push([0.5 * Math.sin(th) * Math.sin(ph), 0.5 * Math.cos(th), 0.5 * Math.sin(th) * Math.cos(ph)]);
      }
    for (let i = 0; i < seg; i++)
      for (let j = 0; j < W; j++) {
        const a = i * (W + 1) + j,
          c = a + W + 1,
          u0 = j / W,
          u1 = (j + 1) / W,
          v0 = i / seg,
          v1 = (i + 1) / seg;
        if (i < seg - 1) {
          m.p[P].t.push([a, c, c + 1]);
          m.p[P].uv.push([u0, v0, u0, v1, u1, v1]);
        }
        if (i) {
          m.p[P].t.push([a, c + 1, a + 1]);
          m.p[P].uv.push([u0, v0, u1, v1, u1, v0]);
        }
      }
    m3Cache.set('@sphere', m);
    return m;
  }
  function m3Plane() {
    if (m3Cache.has('@plane')) return m3Cache.get('@plane');
    const m = mbNew('plane'),
      P = mbPart(m);
    m.v.push([-0.5, 0, -0.5], [0.5, 0, -0.5], [0.5, 0, 0.5], [-0.5, 0, 0.5]);
    m.p[P].t.push([0, 3, 2], [0, 2, 1]);
    m.p[P].uv.push([0, 0, 0, 1, 1, 1], [0, 0, 1, 1, 1, 0]);
    m3Cache.set('@plane', m);
    return m;
  }
  function m3Panel(pts) {
    // 3D 공간에 선 얇은 판 (XY · 앞 +Z · 양면 · 부분 1 앞 · 2 뒤) — oje.c 의 m3_panel 과 같음
    const sq = !pts;
    if (sq && m3Cache.has('@panel')) return m3Cache.get('@panel');
    if (sq)
      pts = [
        [-0.5, 0.5],
        [-0.5, -0.5],
        [0.5, -0.5],
        [0.5, 0.5],
      ];
    const m = mbNew('panel'),
      F = mbPart(m),
      B = mbPart(m),
      n = pts.length;
    let area = 0;
    for (let i = 0; i < n; i++) {
      const p = pts[i],
        q = pts[(i + 1) % n];
      area += p[0] * q[1] - q[0] * p[1];
    }
    const v = [];
    for (let i = 0; i < n; i++) {
      const k = area >= 0 ? i : n - 1 - i;
      v.push(m.v.length);
      m.v.push([pts[k][0], pts[k][1], 0]);
    } // 반시계 (앞에서 볼 때)
    for (let i = 1; i + 1 < n; i++) {
      const ix = [v[0], v[i], v[i + 1]],
        jx = [ix[0], ix[2], ix[1]];
      m.p[F].t.push(ix);
      m.p[F].uv.push(ix.flatMap(k => [m.v[k][0] + 0.5, 0.5 - m.v[k][1]]));
      m.p[B].t.push(jx);
      m.p[B].uv.push(jx.flatMap(k => [0.5 - m.v[k][0], 0.5 - m.v[k][1]])); // 뒷면 = 반대 차례 · 그림은 뒤에서 봐도 바로
    }
    if (sq) m3Cache.set('@panel', m);
    return m;
  }
  const nums = x =>
    x && x.d ? x.d.slice() : x && x.items ? x.items.map(Number) : Array.isArray(x) ? x.map(Number) : null;
  function m3Mesh(vv, ff, n) {
    const m = mbNew('mesh'),
      V = vv && vv.items,
      F = ff && ff.items;
    if (!V || !F) throw rt('setMesh: 꼭짓점 · 면은 compound ([[x, y, z], …] · [[1, 2, 3], …]) 입니다', n);
    V.forEach((x, i) => {
      const q = nums(x);
      if (!q || q.length !== 3 || q.some(v => !Number.isFinite(v)))
        throw rt(`setMesh: 꼭짓점 ${i + 1} 번이 [x, y, z] 가 아닙니다`, n);
      m.v.push(q);
    });
    F.forEach((x, i) => {
      const q = nums(x);
      if (!q || (q.length !== 3 && q.length !== 4))
        throw rt(`setMesh: 면 ${i + 1} 번은 꼭짓점 번호 3 개나 4 개입니다`, n);
      for (const k of q)
        if (!(k >= 1 && k <= m.v.length))
          throw rt(`setMesh: 면 ${i + 1} 번의 꼭짓점 번호 ${k} 이(가) 없습니다 (1 ~ ${m.v.length})`, n);
      const P = mbPart(m),
        ix = q.map(k => Math.trunc(k) - 1);
      if (ix.length === 3) {
        m.p[P].t.push(ix);
        m.p[P].uv.push([0.5, 0, 0, 1, 1, 1]);
      } else {
        m.p[P].t.push([ix[0], ix[1], ix[2]], [ix[0], ix[2], ix[3]]);
        m.p[P].uv.push([0, 0, 0, 1, 1, 1], [0, 0, 1, 1, 1, 0]);
      }
    });
    return m;
  }
  const pathJoin = (base, rel) => {
    const d = base.includes('/') ? base.slice(0, base.lastIndexOf('/') + 1) : '';
    const out = [];
    for (const x of (d + rel.trim().replace(/\\/g, '/')).split('/')) {
      if (x === '.' || x === '') continue;
      if (x === '..') out.pop();
      else out.push(x);
    }
    return out.join('/');
  };
  const hex3 = (r, g, b) =>
    '#' +
    [r, g, b]
      .map(v =>
        Math.max(0, Math.min(255, Math.round(v * 255)))
          .toString(16)
          .padStart(2, '0'),
      )
      .join('');
  function m3Obj(path, n) {
    if (m3Cache.has(path)) return m3Cache.get(path);
    const t = prog.files[path];
    if (typeof t !== 'string') throw rt(`프로젝트에 '${path}' 파일이 없습니다`, n);
    const m = mbNew(path),
      vt = [],
      mt = new Map(),
      pname = [];
    let cur = -1,
      ln = 0;
    const mtl = f => {
      const tx = prog.files[f];
      if (typeof tx !== 'string') return;
      let c = null;
      for (const L of tx.split('\n')) {
        const l = L.trim();
        if (/^newmtl\s/.test(l)) {
          c = { color: '#ffffff', tex: null };
          mt.set(l.slice(7).trim(), c);
        } else if (c && /^Kd\s/.test(l)) {
          const v = l.slice(3).trim().split(/\s+/).map(Number);
          c.color = hex3(v[0] ?? 1, v[1] ?? 1, v[2] ?? 1);
        } else if (c && /^map_Kd\s/.test(l)) {
          const parts = l.slice(7).trim().split(/\s+/);
          c.tex = pathJoin(f, parts[parts.length - 1]);
        }
      }
    };
    for (const L of t.split('\n')) {
      ln++;
      const l = L.trim();
      if (/^v\s/.test(l)) {
        const v = l.slice(2).trim().split(/\s+/).map(Number);
        m.v.push([v[0] || 0, v[1] || 0, v[2] || 0]);
      } else if (/^vt\s/.test(l)) {
        const v = l.slice(3).trim().split(/\s+/).map(Number);
        vt.push([v[0] || 0, 1 - (v[1] || 0)]);
      } else if (/^mtllib\s/.test(l)) mtl(pathJoin(path, l.slice(7)));
      else if (/^usemtl\s/.test(l)) {
        const nm = l.slice(7).trim();
        cur = pname.indexOf(nm);
        if (cur < 0) {
          const mm = mt.get(nm);
          cur = mbPart(m, mm ? mm.color : '#ffffff');
          pname[cur] = nm;
          if (mm && mm.tex) m.p[cur].tex = mm.tex;
        }
      } else if (/^f\s/.test(l)) {
        if (cur < 0) {
          cur = mbPart(m, '#ffffff');
          pname[cur] = '';
        }
        const vs = [],
          ts = [];
        for (const w of l.slice(2).trim().split(/\s+/)) {
          const q = w.split('/'),
            a = parseInt(q[0], 10),
            c = q[1] ? parseInt(q[1], 10) : 0;
          const A = a < 0 ? m.v.length + a : a - 1,
            T = c < 0 ? vt.length + c : c ? c - 1 : -1;
          if (!(A >= 0 && A < m.v.length)) throw rt(`${path}:${ln}  면의 꼭짓점 번호 ${a} 이(가) 없습니다`, n);
          vs.push(A);
          ts.push(T >= 0 && T < vt.length ? T : -1);
        }
        for (let k = 1; k + 1 < vs.length; k++) {
          const q = [0, k, k + 1],
            has = q.every(z => ts[z] >= 0);
          m.p[cur].t.push([vs[0], vs[k], vs[k + 1]]);
          m.p[cur].uv.push(has ? q.flatMap(z => vt[ts[z]]) : null);
        }
      }
    }
    if (!m.v.length || !m.p.length) throw rt(`'${path}' 에 면이 없습니다 (v · f 줄이 필요합니다)`, n);
    m3Cache.set(path, m);
    io.sys &&
      io.sys(
        `🧊 모델 '${path}' — 꼭짓점 ${m.v.length} · 삼각형 ${m.p.reduce((a, p) => a + p.t.length, 0)} · 부분 ${m.p.length}`,
      );
    return m;
  }
  const mat3 = (a, n) => {
    if (!a || a.r !== 1 || a.c !== 3) throw rt('matrix[1, 3] 행렬 ([x, y, z]) 이 필요합니다', n);
    return a.d.slice();
  };
  function faceNew(m, k, color, old) {
    const fid = m.m3.fids[k],
      f = {
        id: fid,
        kind: 'f3d',
        pos: { r: 1, c: 2, d: [0, 0] },
        scale: { r: 1, c: 2, d: [0, 0] },
        color,
        vel: { r: 1, c: 2, d: [0, 0] },
        m3: { owner: m.id, part: k },
        parent: m.id,
      };
    if (old && old.kind === 'f3d') {
      f.texture = old.texture;
      f.alpha = old.alpha;
      f.tags = old.tags;
      f.btn = old.btn;
      f.bst = old.bst;
      f.texRot = old.texRot;
    }
    if (!kids.has(m.id)) kids.set(m.id, new Set());
    kids.get(m.id).add(fid);
    objects.set(fid, f);
    return f;
  }
  function modelPut(id, md, pos, size, color, n) {
    if (!id) throw rt('오브젝트 id 가 비어 있습니다', n);
    if (/[<>]/.test(id)) throw rt('모델 id 에 < > 는 쓸 수 없습니다 (태그는 oje.tagObj 로)', n);
    camName(id, n);
    const old = objects.get(id);
    if (old && old.kind !== 'm3d') throw rt(`'${id}' 은(는) 이미 3D 모델이 아닌 오브젝트입니다`, n);
    const no = keepRel(old, {
      id,
      kind: 'm3d',
      pos: { r: 1, c: 2, d: [pos[0], pos[1]] },
      scale: { r: 1, c: 2, d: [size[0], size[1]] },
      color,
      vel: velNew(old),
      m3: {
        model: md,
        z: pos[2],
        sz: size[2],
        rot: old && old.m3 ? old.m3.rot.slice() : [0, 0, 0],
        fids: md.p.map((_, k) => `${id}_${k + 1}`),
      },
    });
    if (old && old.m3)
      for (const k in old.m3)
        if (k[0] === 'b' || k === 'glow' || k === 'glowC' || k === 'lightK' || k === 'lightC') no.m3[k] = old.m3[k]; // 같은 id 로 다시 만들어도 jook 몸은 그대로
    const keepCol = old && old.color === color;
    objects.set(id, no);
    md.p.forEach((pt, k) => {
      const of = objects.get(no.m3.fids[k]);
      faceNew(
        no,
        k,
        keepCol && of && of.kind === 'f3d' ? of.color : pt.color && !old && color === '#ffffff' ? pt.color : color,
        of,
      );
    });
    redraw();
    if (!old) born(no, n);
    return no;
  }
  const modelOf = (c, env) => {
    const o = objOf(idArg(c, 0, env), c);
    if (o.kind !== 'm3d') throw rt(`'${o.id}' 은(는) 3D 모델이 아닙니다 (oje.setCube 등으로 만든 것만)`, c);
    return o;
  };
  // 이동 · 돌림 트윈 + 끌어 돌리기 + SeongBin 따라가기 — 화면 프레임마다 (돌 때만)
  const t3 = new Map();
  let ojeRq = 0;
  const m3Set = (o, prop, v) => {
    if (prop === 0) {
      o.pos.d[0] = v[0];
      o.pos.d[1] = v[1];
      o.m3.z = v[2];
    } else o.m3.rot = v.slice();
  };
  function t3Add(o, prop, to, ms) {
    t3.delete(o.id + '|' + prop);
    if (!(ms > 0)) {
      m3Set(o, prop, to);
      redraw();
      return;
    }
    const t = {
      id: o.id,
      prop,
      from: prop === 0 ? [o.pos.d[0], o.pos.d[1], o.m3.z] : o.m3.rot.slice(),
      to: to.slice(),
      start: performance.now(),
      ms,
      ease: null,
    };
    t3.set(o.id + '|' + prop, t);
    ojeKick();
    return t;
  }
  let dragHeld = false,
    dragL = [0, 0];
  function ojeStep() {
    ojeRq = 0;
    if (ojeGen !== OJE_GEN) return;
    let more = false;
    const now = performance.now();
    for (const [k, t] of t3) {
      const o = objects.get(t.id);
      if (!o || o.kind !== 'm3d') {
        t3.delete(k);
        continue;
      }
      let q = Math.min(1, (now - t.start) / t.ms);
      if (t.ease && q < 1) q = t.ease(q);
      m3Set(
        o,
        t.prop,
        t.from.map((v, i) => v + (t.to[i] - v) * q),
      );
      redraw();
      if (q >= 1) t3.delete(k);
      else more = true;
    }
    if (CAM3.drag && io.dis && io.dis.clicked && io.dis.mouse) {
      if (io.dis.clicked()) {
        const m = io.dis.mouse();
        if (dragHeld && (m[0] !== dragL[0] || m[1] !== dragL[1])) {
          CAM3.yaw -= (m[0] - dragL[0]) * 0.4;
          CAM3.pitch = Math.max(-89, Math.min(89, CAM3.pitch - (m[1] - dragL[1]) * 0.4));
          CAM3.orbit = true;
          camOrbit();
          redraw();
        }
        dragHeld = true;
        dragL = m;
      } else dragHeld = false;
      more = true;
    }
    if (yunOn && yunStep(now)) more = true;
    if (softStep()) more = true; // wakppuBall 2단계 (그리기 마디)
    if (boxOn) {
      boxStep();
      more = true;
    } // jook 물리 (화면 프레임마다)
    if (more && !ojeStop) ojeRq = raf0(ojeStep);
  }
  let ojeStop = false;
  // jook — obJector 의 3D 충돌 (0.9.2 · colliders 의 3D 판 · 뉴턴 역학) — 실행기 gfx.c 의 boxCall · boxStep 과 같음
  //   몸 = 3D 모델에 붙은 상자 · 공 (o.m3.body 1 · 2) · 모델이 없으면 보이지 않는 벽 (model null · 그리지 않음)
  let JOOK_ROT = 0,
    BOX_VIS = 0,
    boxOn = false,
    boxGrav = 1,
    boxLast = 0,
    boxN = 0;
  const BOX_G = 9.8;
  const bodyV = o => o.m3.bvel || (o.m3.bvel = [0, 0, 0]);
  const I3 = [1, 0, 0, 0, 1, 0, 0, 0, 1];
  function rotMat(rot) {
    // 크기 → Z → X → Y 차례 (render3d 와 같음) · R[행 * 3 + 열]
    const x = rot[0] * D2R,
      y = rot[1] * D2R,
      z = rot[2] * D2R,
      cx = Math.cos(x),
      sx = Math.sin(x),
      cy = Math.cos(y),
      sy = Math.sin(y),
      cz = Math.cos(z),
      sz = Math.sin(z);
    const A = [cy, sy * sx, sy * cx, 0, cx, -sx, -sy, cy * sx, cy * cx],
      Z = [cz, -sz, 0, sz, cz, 0, 0, 0, 1],
      R = new Array(9);
    for (let i = 0; i < 3; i++)
      for (let j = 0; j < 3; j++) R[i * 3 + j] = A[i * 3] * Z[j] + A[i * 3 + 1] * Z[3 + j] + A[i * 3 + 2] * Z[6 + j];
    return R;
  }
  function rotEul(R, rot) {
    let sx = -R[5];
    if (sx > 1) sx = 1;
    if (sx < -1) sx = -1;
    if (Math.abs(sx) < 0.999999) {
      rot[0] = Math.asin(sx) / D2R;
      rot[1] = Math.atan2(R[2], R[8]) / D2R;
      rot[2] = Math.atan2(R[3], R[4]) / D2R;
    } else {
      rot[0] = sx > 0 ? 90 : -90;
      rot[2] = 0;
      rot[1] = Math.atan2(-R[6], R[0]) / D2R;
    }
  }
  const mvR = (R, v) => [
    R[0] * v[0] + R[1] * v[1] + R[2] * v[2],
    R[3] * v[0] + R[4] * v[1] + R[5] * v[2],
    R[6] * v[0] + R[7] * v[1] + R[8] * v[2],
  ];
  const mvRT = (R, v) => [
    R[0] * v[0] + R[3] * v[1] + R[6] * v[2],
    R[1] * v[0] + R[4] * v[1] + R[7] * v[2],
    R[2] * v[0] + R[5] * v[1] + R[8] * v[2],
  ];
