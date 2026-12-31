  const ojeKick = () => {
    if (!ojeRq && !ojeStop) ojeRq = raf0(ojeStep);
  };
  const OJE_NO = {};
  function ojeCall(c, env, n) {
    const A = c.args;
    if (n === 'setCube' || n === 'setSphere' || n === 'setPlane' || n === 'setMesh' || n === 'setModel') {
      if (!objOn) throw rt(NOOBJ, c);
      const pos = mat3(ev(A[0], env), A[0]),
        size = mat3(ev(A[1], env), A[1]),
        id = idArg(c, 2, env);
      if (n === 'setModel') {
        const nm = String(ev(A[3], env)),
          path = imgAlias.get(nm) || nm.replace(/^(\.\/)+/, '');
        if (!OBJ_RE.test(path))
          throw rt(
            `'${nm}' 은(는) 3D 모델 (.obj) 이 아닙니다 — mag.importFile("모델.obj") save as ("${nm}"); 로 이름을 붙이거나 .obj 경로를 씁니다`,
            A[3],
          );
        const md = m3Obj(path, A[3]),
          no = modelPut(id, md, pos, size, '#ffffff', c);
        md.p.forEach((pt, k) => {
          if (!pt.tex) return;
          const f = objects.get(no.m3.fids[k]);
          if (!f || f.texture) return;
          if (!(pt.tex in prog.files)) {
            io.sys && io.sys(`⚠ 모델 '${path}' 의 텍스쳐 '${pt.tex}' 이(가) 프로젝트에 없습니다`);
            return;
          }
          const e = imgOf(pt.tex, c);
          f.texture = { ref: e, path: pt.tex, x1: 0, y1: 0, x2: -1, y2: -1, full: true };
        });
        return;
      }
      if (n === 'setMesh') {
        const md = m3Mesh(ev(A[3], env), ev(A[4], env), c);
        modelPut(id, md, pos, size, parseColor(ev(A[5], env), A[5]), c);
        return;
      }
      const color = parseColor(ev(A[3], env), A[3]);
      if (n === 'setPlane') size[1] = 1;
      modelPut(id, n === 'setCube' ? m3Cube() : n === 'setSphere' ? m3Sphere(16) : m3Plane(), pos, size, color, c);
      return;
    }
    if (n === 'setPanel') {
      // 두 점이 마주 보는 꼭짓점인 직사각형 · 앞 (id_1) = 1점이 왼아래 · 2점이 오른위로 보이는 쪽 (gfx.c 와 같음)
      if (!objOn) throw rt(NOOBJ, c);
      const P = [0, 1].map(i => {
        const m = ev(A[i], env);
        if (!m || m.r !== 1 || (m.c !== 2 && m.c !== 3))
          throw rt(`setPanel 의 ${i + 1}번째 값은 꼭짓점 [x, y, z] (또는 [x, y]) 입니다 (받은 값: ${fmtAny(m)})`, A[i]);
        return [m.d[0], m.d[1], m.c === 3 ? m.d[2] : null];
      });
      if ((P[0][2] === null) !== (P[1][2] === null))
        throw rt('setPanel 의 두 꼭짓점은 같은 꼴 ([x, y, z] 둘 또는 [x, y] 둘) 이어야 합니다', A[1]);
      const id = idArg(c, 2, env),
        color = parseColor(ev(A[3], env), A[3]),
        d2 = P[0][2] === null;
      if (d2) {
        const old = objects.get(id);
        P[0][2] = P[1][2] = old && old.kind === 'm3d' ? old.m3.z : 0;
      }
      const [a, b] = P,
        dx = b[0] - a[0],
        dy = b[1] - a[1],
        dz = b[2] - a[2],
        pos = [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2];
      let r, u, size;
      if (Math.abs(dy) > 1e-12) {
        const w = Math.hypot(dx, dz);
        if (!(w > 1e-12))
          throw rt('패널의 가로가 0 입니다 (두 꼭짓점의 x · z 가 같음 — 선 판은 x 나 z 가 달라야 합니다)', c);
        r = [dx / w, 0, dz / w];
        u = [0, dy > 0 ? 1 : -1, 0];
        size = [w, Math.abs(dy), 1];
      } else {
        if (!(Math.abs(dx) > 1e-12) || !(Math.abs(dz) > 1e-12))
          throw rt(
            d2
              ? '패널의 가로 · 세로가 0 입니다 (꼭짓점이 한 줄 위에 있음)'
              : '패널의 가로 · 세로가 0 입니다 (두 꼭짓점의 y 가 같으면 x 와 z 가 모두 달라야 합니다)',
            c,
          );
        r = [dx > 0 ? 1 : -1, 0, 0];
        u = [0, 0, dz > 0 ? 1 : -1];
        size = [Math.abs(dx), Math.abs(dz), 1];
      }
      const nn = cross3(r, u),
        R = new Array(9),
        rot = [0, 0, 0];
      for (let q = 0; q < 3; q++) {
        R[q * 3] = r[q];
        R[q * 3 + 1] = u[q];
        R[q * 3 + 2] = nn[q];
      }
      rotEul(R, rot);
      for (let q = 0; q < 3; q++) if (Math.abs(rot[q]) < 1e-9) rot[q] = 0;
      modelPut(id, m3Panel(null), pos, size, color, c);
      const o = objects.get(id);
      if (o && o.kind === 'm3d') {
        o.m3.rot = rot;
        t3.delete(id + '|1');
        redraw();
      }
      return;
    }
    if (n === 'setPolyPanel') {
      // 꼭짓점 3 · 4 개 (dis.setObjPlg 처럼) · Z 는 0 (같은 id 를 다시 만들면 지금 Z 그대로)
      if (!objOn) throw rt(NOOBJ, c);
      const nv = A.length - 2,
        vs = [];
      for (let i = 0; i < nv; i++) {
        const m = ev(A[i], env);
        vs.push([m.d[0], m.d[1]]);
      }
      const id = idArg(c, nv, env),
        color = parseColor(ev(A[nv + 1], env), A[nv + 1]);
      const xs = vs.map(p => p[0]),
        ys = vs.map(p => p[1]),
        x0 = Math.min(...xs),
        x1 = Math.max(...xs),
        y0 = Math.min(...ys),
        y1 = Math.max(...ys),
        w = x1 - x0,
        h = y1 - y0;
      if (!(w > 0) || !(h > 0)) throw rt('패널의 가로 · 세로가 0 입니다 (꼭짓점이 한 줄 위에 있음)', c);
      const old = objects.get(id),
        pos = [(x0 + x1) / 2, (y0 + y1) / 2, old && old.kind === 'm3d' ? old.m3.z : 0];
      modelPut(id, m3Panel(vs.map(p => [(p[0] - pos[0]) / w, (p[1] - pos[1]) / h])), pos, [w, h, 1], color, c);
      return;
    }
    if (n === 'moveEase') {
      // 3D 모델 (면이면 그 모델) = [x, y, z] · 기다리지 않음 (moveModel 처럼) · UI (2D) 는 [x, y] 만 쓰고 DisPlayer 처럼 기다림
      let o = objOf(idArg(c, 0, env), c);
      if (o.kind === 'f3d') o = objOf(o.m3.owner, c);
      const p = mat3(ev(A[1], env), A[1]),
        ez = easeN(c, env),
        ms = easeMs(c, env);
      if (o.kind !== 'm3d') {
        const to = { r: 1, c: 2, d: [p[0], p[1]] };
        if (ms === 0) {
          if (!pathBlocked(o, to.d)) setMat(o, 'pos', to);
          return;
        }
        return moveAnim(o, to, ms, false, EASE_N[ez]);
      }
      const t = t3Add(o, 0, p, ms);
      if (t) t.ease = EASE_N[ez];
      return;
    }
    if (n === 'setCamera') {
      CAM3.eye = mat3(ev(A[0], env), A[0]);
      CAM3.at = mat3(ev(A[1], env), A[1]);
      camFromEye();
      CAM3.orbit = false;
      redraw();
      return;
    }
    if (n === 'setFov') {
      const f = +ev(A[0], env);
      if (!(f >= 5 && f <= 170)) throw rt('시야각은 5 ~ 170 도입니다', A[0]);
      CAM3.fov = f;
      redraw();
      return;
    }
    if (n === 'orbitCamera') {
      CAM3.yaw = +ev(A[0], env);
      CAM3.pitch = Math.max(-89, Math.min(89, +ev(A[1], env)));
      const d = +ev(A[2], env);
      if (!(d > 0)) throw rt('거리는 0 보다 커야 합니다', A[2]);
      CAM3.dist = d;
      CAM3.orbit = true;
      camOrbit();
      redraw();
      return;
    }
    if (n === 'orbitDrag') {
      CAM3.drag = !!+ev(A[0], env);
      if (CAM3.drag && !CAM3.orbit) {
        camFromEye();
        CAM3.orbit = true;
      }
      ojeKick();
      return;
    }
    if (n === 'setLight' && A.length === 3) {
      // (0.9.3) oje.setLight("id", 세기, 색) = 그 오브젝트 (모델 · 면) 자체의 발광 · 0 = 끔
      const o = objOf(idArg(c, 0, env), c);
      if (!o.m3 || (o.kind !== 'm3d' && o.kind !== 'f3d'))
        throw rt(`'${o.id}' 은(는) 3D 오브젝트가 아닙니다 (setLight 의 발광은 3D 모델 · 면만)`, c);
      const k = +ev(A[1], env);
      if (!(k >= 0)) throw rt('발광 세기는 0 이상입니다 (0 = 끔)', A[1]);
      o.m3.glow = k;
      o.m3.glowC = hexRgb(parseColor(ev(A[2], env), A[2])).map(v => v / 255);
      redraw();
      return;
    }
    if (n === 'setObjLight') {
      // (0.9.3) 그 오브젝트가 광원 (점광 · 4 단위에서 절반 · 0 = 끔) — 면이면 그 모델
      let o = objOf(idArg(c, 0, env), c);
      if (o.kind === 'f3d' && o.m3) o = objOf(o.m3.owner, c);
      if (o.kind !== 'm3d' || !o.m3)
        throw rt(`'${o.id}' 은(는) 3D 오브젝트가 아닙니다 (광원은 3D 모델 · setPoint 마커만)`, c);
      const k = +ev(A[1], env);
      if (!(k >= 0)) throw rt('빛의 세기는 0 이상입니다 (0 = 끔)', A[1]);
      o.m3.lightK = k;
      o.m3.lightC = hexRgb(parseColor(ev(A[2], env), A[2])).map(v => v / 255);
      redraw();
      return;
    }
    if (n === 'setPoint') {
      // (0.9.3) 보이지 않는 점 마커 (다시 쓰면 옮김)
      const id = idArg(c, 0, env),
        p = mat3(ev(A[1], env), A[1]);
      if (!id) throw rt('오브젝트 id 가 비어 있습니다', c);
      if (/[<>]/.test(id)) throw rt('id 에 < > 는 쓸 수 없습니다 (태그는 oje.tagObj 로)', c);
      let o = objects.get(id);
      if (o && !(o.kind === 'm3d' && o.m3 && o.m3.point))
        throw rt(`'${id}' 은(는) 이미 포인트가 아닌 오브젝트입니다`, c);
      if (!o) {
        camName(id, c);
        o = {
          id,
          kind: 'm3d',
          pos: { r: 1, c: 2, d: [p[0], p[1]] },
          scale: { r: 1, c: 2, d: [1, 1] },
          color: '#000000',
          vel: { r: 1, c: 2, d: [0, 0] },
          m3: { model: null, point: 1, z: p[2], sz: 1, rot: [0, 0, 0], fids: [] },
        };
        objects.set(id, o);
        born(o, c);
      } else {
        o.pos.d[0] = p[0];
        o.pos.d[1] = p[1];
        o.m3.z = p[2];
      }
      redraw();
      return;
    }
    if (n === 'setLight') {
      const d = mat3(ev(A[0], env), A[0]),
        L = Math.hypot(...d);
      if (L < 1e-9) throw rt('빛의 방향이 [0, 0, 0] 입니다', A[0]);
      CAM3.light = d.map(v => v / L);
      ev(A[1], env);
      redraw();
      return;
    }
    if (n === 'setRenderMode') {
      const m = String(ev(A[0], env)),
        k = m === 'all' ? 0 : m === 'range' ? 1 : m === 'watchable' || m === 'wathable' ? 2 : -1;
      if (k < 0) throw rt(`그리기 모드는 "all" · "range" · "watchable" 입니다 (받은 값: "${m}")`, A[0]);
      if (k !== OJE_R.mode) {
        OJE_R.mode = k;
        redraw();
      }
      return;
    }
    if (n === 'setRenderDistance') {
      const d = +ev(A[0], env);
      if (!(d >= 0)) throw rt('그리기 거리는 0 이상입니다 (0 = 끝 없음)', A[0]);
      if (d !== OJE_R.dist) {
        OJE_R.dist = d;
        redraw();
      }
      return;
    }
    if (n === 'setAmbient') {
      const a = +ev(A[0], env);
      if (!(a >= 0 && a <= 1)) throw rt('주변광은 0 ~ 1 입니다', A[0]);
      CAM3.amb = a;
      redraw();
      return;
    }
    if (n === 'setModelPos') {
      const o = modelOf(c, env);
      t3Add(o, 0, mat3(ev(A[1], env), A[1]), 0);
      return;
    }
    if (n === 'moveModel') {
      const o = modelOf(c, env),
        p = mat3(ev(A[1], env), A[1]),
        ms = +ev(A[2], env);
      if (ms < 0) throw rt('시간은 0 이상입니다', A[2]);
      t3Add(o, 0, p, ms);
      return;
    }
    if (n === 'setRotation') {
      const o = modelOf(c, env);
      t3Add(o, 1, mat3(ev(A[1], env), A[1]), 0);
      return;
    }
    if (n === 'rotateObj' && A.length === 4) {
      // oje.rotateObj("id", "축", 각도, 종류) for ms; — 그 축으로 각도만큼 더 · 이징 · 기다리지 않음
      let o = objOf(idArg(c, 0, env), c);
      if (o.kind === 'f3d') o = objOf(o.m3.owner, c);
      if (o.kind !== 'm3d')
        throw rt(
          `축 · 이징으로 돌리기는 3D 모델 (면이면 그 모델) 에만 씁니다 — UI 오브젝트는 ${c.lib}.rotateObj("id", 각도, ms);`,
          c,
        );
      const ax = String(ev(A[1], env)).toLowerCase(),
        k = 'xyz'.indexOf(ax);
      if (ax.length !== 1 || k < 0) throw rt('rotateObj 의 축은 "x" · "y" · "z" 입니다', A[1]);
      const ang = +ev(A[2], env),
        e = +ev(A[3], env);
      if (!(e >= 0 && e <= 6 && e === Math.trunc(e)))
        throw rt(`rotateObj 의 이징 종류는 0 ~ 6 입니다 (0 = 이징 없음 · 받은 값: ${fmtAny(e)})`, A[3]);
      const ms = easeMs(c, env),
        t = t3.get(o.id + '|1'),
        base = (t ? t.to : o.m3.rot).slice();
      base[k] += ang;
      const nt = t3Add(o, 1, base, ms);
      if (nt) nt.ease = EASE_N[e];
      return;
    }
    if (n === 'rotateModel' || n === 'rotateObj') {
      let o;
      if (n === 'rotateObj') {
        o = objOf(idArg(c, 0, env), c);
        if (o.kind === 'f3d') o = objOf(o.m3.owner, c);
        if (o.kind !== 'm3d') return OJE_NO;
      } // 3D 모델 (면이면 그 모델) = [x, y, z] · UI (2D) 는 DisPlayer 와 같이 각도
      else o = modelOf(c, env);
      const r = mat3(ev(A[1], env), A[1]),
        ms = +ev(A[2], env);
      if (ms < 0) throw rt('시간은 0 이상입니다', A[2]);
      const t = t3.get(o.id + '|1'),
        base = t ? t.to : o.m3.rot;
      t3Add(
        o,
        1,
        base.map((v, i) => v + r[i]),
        ms,
      );
      return;
    }
    if (n === 'setModelScale') {
      const o = modelOf(c, env),
        sc = mat3(ev(A[1], env), A[1]);
      o.scale.d[0] = sc[0];
      o.scale.d[1] = sc[1];
      o.m3.sz = sc[2];
      redraw();
      return;
    }
    return OJE_NO;
  }
