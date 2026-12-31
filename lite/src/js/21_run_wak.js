  function wakSet(o, on, sq, c) {
    if (o.kind === 'f3d' && o.m3) o = objOf(o.m3.owner, c);
    if (!o.soft || o.soft.dim !== 3)
      throw rt(
        `'${o.id}' 은(는) 말랑한 3D 몸이 아닙니다 — 다섯째 칸이 있는 머티리얼을 jook.setObjMaterialAs 로 먼저 입히십시오`,
        c,
      );
    if (sq) {
      o.soft.squash = on ? 1 : 0;
      return;
    }
    if (o.kind !== 'm3d' || !o.m3 || !o.m3.body || o.m3.btrig)
      throw rt(`'${o.id}' 에 jook 몸 (setBox · setBall) 이 없습니다 — 소프트바디는 jook 몸에 붙습니다`, c);
    if (on && o.soft.deform) wakDeform(o, 0, c); // 소프트바디 (입자) 와 가변체 (리깅) 는 함께 쓰지 않음
    o.soft.want = on ? 1 : 0;
    if (on && o.soft.rigid) {
      redraw();
      return;
    }
    if (on && !o.soft.sb) sbOn(o);
    else if (!on && o.soft.sb) sbOff(o);
    redraw();
  }
  // 가변체 (리깅): wak.setDeformable("id", bit) — 충돌 · 움직임은 단단한 몸 그대로 · 격자 마디 (자동 뼈대) + wak.addBone 뼈가 리그 · 맞으면 눌려 남음 — 실행기 wakDeform 과 같음
  function wakDeform(o, on, c) {
    if (o.kind === 'f3d' && o.m3) o = objOf(o.m3.owner, c);
    if (!o.soft)
      throw rt(
        `'${o.id}' 은(는) 말랑하지 않습니다 — 다섯째 칸이 있는 머티리얼을 setObjMaterialAs 로 먼저 입히십시오`,
        c,
      );
    const s = o.soft;
    on = on ? 1 : 0;
    if (on === s.deform) return;
    if (on) {
      if (s.sb) sbOff(o);
      s.deform = 1;
      if (!s.r) s.r = new Float32Array(3 * s.nn);
    } else {
      s.deform = 0;
      s.r = null;
      s.shaped = s.nb > 0 ? 1 : 0;
      s.idle = 0;
      if (s.want && !s.rigid && s.dim === 3 && o.m3 && o.m3.body && !o.m3.btrig) sbOn(o);
    } // 끄면 눌린 모양은 펴짐 (켜 둔 소프트바디는 살아남)
    redraw();
  }
  function boneObj(c, env) {
    let o = objOf(idArg(c, 0, env), c);
    if (o.kind === 'f3d' && o.m3) o = objOf(o.m3.owner, c);
    if (!o.soft || !o.soft.deform)
      throw rt(`'${o.id}' 은(는) 가변체가 아닙니다 — wak.setDeformable("${o.id}", true); 를 먼저 하십시오`, c);
    softBox(o);
    return o;
  }
  function boneScale(o) {
    const s = o.soft,
      sc = [o.scale.d[0], o.scale.d[1], o.m3 ? o.m3.sz : 1];
    return sc.map((v, a) => {
      v = Math.abs(v) > 1e-9 ? Math.abs(v) : 1;
      return 1 / (v * (s.dim === 3 ? s.ext[a] : 1));
    });
  }
  function boneVec(o, e, env) {
    if (o.soft.dim === 3) return mat3(ev(e, env), e);
    const m = ev(e, env);
    if (!m || m.r !== 1 || m.c !== 2) throw rt('matrix[1, 2] 행렬 ([x, y]) 이 필요합니다', e);
    return [m.d[0], m.d[1], 0];
  }
  function wakCall(c, env, n) {
    const A = c.args,
      num = k => +ev(A[k], env);
    if (n === 'setDebrisLife' || n === 'setDebrisCollide') {
      // wak.setDebrisLife("id", ms) — 떨어져 나간 조각이 사라지기까지 (0 = 그대로) · wak.setDebrisCollide("id", bit) — 그 조각이 부딪히는지 (기본 1)
      let o = objOf(idArg(c, 0, env), c);
      if (o.kind === 'f3d' && o.m3) o = objOf(o.m3.owner, c);
      if (!o.soft || o.soft.dim !== 3)
        throw rt(
          `'${o.id}' 은(는) 말랑한 3D 몸이 아닙니다 (먼저 다섯째 칸이 있는 머티리얼을 setObjMaterialAs 로 입히십시오)`,
          c,
        );
      if (n === 'setDebrisCollide') {
        o.soft.dnocol = ev(A[1], env) === 0 ? 1 : 0;
        return;
      }
      const ms = num(1);
      if (!(ms >= 0) || !Number.isFinite(ms))
        throw rt(`시간은 0 이상의 ms 입니다 (0 = 사라지지 않음 · 받은 값: ${fmtAny(ms)})`, A[1]);
      o.soft.dlife = ms;
      return;
    }
    if (n === 'setDeformable') {
      wakDeform(objOf(idArg(c, 0, env), c), ev(A[1], env) !== 0, c);
      return;
    }
    if (n === 'addBone') {
      // wak.addBone("id", [x, y(, z)], 반지름) — 오브젝트 가운데에서 (돌리기 전) 그 자리에 뼈 · 반지름 안의 꼭짓점이 따라감
      const o = boneObj(c, env),
        s = o.soft,
        p = boneVec(o, A[1], env),
        R = num(2);
      if (!(R > 0) || !Number.isFinite(R)) throw rt(`반지름은 0 보다 큽니다 (받은 값: ${fmtAny(R)})`, A[2]);
      if (s.nb >= SOFT_BONES) throw rt(`뼈는 오브젝트마다 ${SOFT_BONES} 개까지입니다`, c);
      const k = boneScale(o),
        bq = [0, 0, 0],
        br = [0, 0, 0];
      for (let a = 0; a < 3; a++) {
        bq[a] = a < s.dim ? p[a] * k[a] + 0.5 : 0.5;
        br[a] = R * k[a];
      }
      if (s.dim === 3)
        for (let a = 0; a < 3; a++) {
          let sc = a === 0 ? o.scale.d[0] : a === 1 ? o.scale.d[1] : o.m3.sz;
          sc = Math.abs(sc) > 1e-9 ? sc : 1;
          bq[a] = (p[a] / sc - s.lo[a]) / s.ext[a];
        }
      s.bq.push(bq);
      s.brad.push(br);
      s.bu.push([0, 0, 0]);
      s.bvb.push([0, 0, 0]);
      s.brr.push([0, 0, 0]);
      s.nb++;
      s.shaped = 1;
      return;
    }
    if (n === 'moveBone') {
      // wak.moveBone("id", 번호, [dx, dy(, dz)]) — 그 뼈의 쉬는 자리를 원래 자리에서 이만큼 옮김 (용수철로 따라감)
      const o = boneObj(c, env),
        s = o.soft,
        k = num(1);
      if (k !== Math.floor(k) || k < 1 || k > s.nb)
        throw rt(`뼈 번호는 1 ~ ${s.nb} 입니다 (addBone 한 차례 · 받은 값: ${fmtAny(k)})`, A[1]);
      const p = boneVec(o, A[2], env),
        sk = boneScale(o),
        b = k - 1;
      for (let a = 0; a < s.dim; a++) s.brr[b][a] = p[a] * sk[a];
      s.shaped = 1;
      s.idle = 0;
      redraw();
      return;
    }
    if (n === 'clearBones') {
      const o = boneObj(c, env),
        s = o.soft;
      s.nb = 0;
      s.bq = [];
      s.brad = [];
      s.bu = [];
      s.bvb = [];
      s.brr = [];
      s.idle = 0;
      redraw();
      return;
    }
    if (n === 'setMembrane') {
      if (!objOn) throw rt(NOOBJ, c);
      setMembrane(c, env);
      return;
    }
    if (n === 'setAdvMate') {
      const t = matOf(c, env, 0),
        on = ev(A[1], env) !== 0 ? 1 : 0,
        L = ev(A[2], env),
        a = A[2],
        w = [0, 0, 0];
      if (!L || typeof L !== 'object' || !L.items || (L.items.length !== 3 && L.items.length !== 4))
        throw rt('셋째 칸은 [장력 한계, 촘촘함, 연결부 수(, 압축 한계)] 입니다', a);
      let cm = -1;
      if (L.items.length === 4) {
        const x = L.items[3];
        if (typeof x !== 'number' || !(x >= 0 && x < 1))
          throw rt('압축 한계는 0 ~ 1 미만입니다 (원래 길이의 몇 배까지 눌리는지 · 0 = 없음)', a);
        cm = x;
      }
      for (let q = 0; q < 3; q++) {
        const x = L.items[q];
        if (typeof x !== 'number' || !Number.isFinite(x))
          throw rt(`[장력 한계, 촘촘함, 연결부 수] 의 ${q + 1}번째가 수가 아닙니다`, a);
        w[q] = x;
      }
      if (!(w[0] > 1))
        throw rt(`장력 한계는 1 보다 큽니다 (원래 길이의 몇 배까지 늘어나면 끊어지는지 · 받은 값: ${fmtAny(w[0])})`, a);
      if (!(w[1] >= 0 && w[1] <= 64))
        throw rt(`촘촘함은 0 ~ 64 입니다 (단위 길이당 격자 점 · 0 = 기본 · 받은 값: ${fmtAny(w[1])})`, a);
      const cn = Math.trunc(w[2]);
      if (w[2] !== cn || (cn && cn !== 4 && cn !== 6 && cn !== 8 && cn !== 18 && cn !== 26))
        throw rt(
          `연결부 수는 0 (기본) · 4 · 6 · 8 (고무막) · 6 · 18 · 26 (말랑한 몸) 입니다 (받은 값: ${fmtAny(w[2])})`,
          a,
        );
      Object.assign(t, { adv: 1, rup: on, alim: w[0], aden: w[1], acon: cn, acmp: cm });
      return;
    }
    if (n === 'setSelfResist') {
      const id = idArg(c, 0, env),
        f = num(1);
      if (!(f >= 0) || !Number.isFinite(f))
        throw rt(`Force 는 0 이상입니다 (0 = 한계 없음 · 받은 값: ${fmtAny(f)})`, A[1]);
      const M = membOf(id);
      if (M) {
        const was = M.inv;
        M.selfRes = f;
        M.inv = f === 0 ? 1 : 0;
        if (M.inv !== was) membMake(c, id, M.P, [M.w, M.d], M.k, M.color, M.mat);
        return;
      } // 0 = 불변 강체 (평평하게 · 모든 마디 고정)
      let o = objOf(id, c);
      if (o.kind === 'f3d' && o.m3) o = objOf(o.m3.owner, c);
      if (!o.soft || o.soft.dim !== 3) throw rt(`'${o.id}' 은(는) 고무막도 말랑한 3D 몸도 아닙니다`, c);
      const s = o.soft;
      s.selfRes = f;
      s.inv = f === 0 ? 1 : 0; // 0 = 불변 강체 (찢어지지도 찌그러지지도 않음)
      if (s.inv) {
        s.rigid = 1;
        softRigid(o);
      } else if (s.rigid && !s.mrig) {
        s.rigid = 0;
        if (s.want && !s.deform && !s.sb && o.m3 && o.m3.body && !o.m3.btrig) sbOn(o);
      }
      redraw();
      return;
    }
    if (n === 'setVunerable' || n === 'setVulnerable') {
      const id = String(ev(A[2], env)),
        r = vulAt(c, A[0], env, id, 1),
        f = num(1);
      if (!(f >= 0) || !Number.isFinite(f))
        throw rt(`Force 는 0 이상입니다 (0 = 취약점 없음 · 받은 값: ${fmtAny(f)})`, A[1]);
      r.a[r.i] = f;
      return;
    }
    if (n === 'setSoftBody' || n === 'setSquashable') {
      const o = objOf(idArg(c, 0, env), c);
      wakSet(o, ev(A[1], env) !== 0, n === 'setSquashable', c);
      return;
    }
    if (n === 'poke') {
      let pid = idArg(c, 0, env),
        po = objects.get(pid);
      if (po && po.kind === 'f3d' && po.m3) {
        pid = po.m3.owner;
        po = objects.get(pid);
      }
      if (membOf(pid) || (po && po.soft && po.soft.sb)) {
        const p = mat3(ev(A[1], env), A[1]),
          f = num(2);
        if (!Number.isFinite(f) || f < 0) throw rt('힘은 0 이상입니다', A[2]);
        if (membOf(pid)) wakPokeMemb(pid, p, f);
        else wakPokeSB(po, p, f);
        return;
      }
      let o = objOf(idArg(c, 0, env), c);
      if (o.kind === 'f3d' && o.m3) o = objOf(o.m3.owner, c);
      if (!o.soft)
        throw rt(
          `'${o.id}' 은(는) 말랑하지 않습니다 — 다섯째 칸이 있는 머티리얼을 setObjMaterialAs 로 입히십시오 (col 또는 jook.setMaterial("id", 마찰, 밀도, 반발, [분할, 블렌딩, 강성, 감쇠]))`,
          c,
        );
      const f = num(2);
      let p;
      if (o.soft.dim === 3) p = mat3(ev(A[1], env), A[1]);
      else {
        const m = ev(A[1], env);
        if (!m || m.r !== 1 || m.c !== 2) throw rt('matrix[1, 2] 행렬 ([x, y]) 이 필요합니다', A[1]);
        p = [m.d[0], m.d[1], 0];
      }
      if (!Number.isFinite(f) || f < 0) throw rt('힘은 0 이상입니다', A[2]);
      const d = [o.pos.d[0] - p[0], o.pos.d[1] - p[1], (o.m3 ? o.m3.z : 0) - p[2]];
      if (o.soft.dim === 2) d[2] = 0;
      let L = Math.hypot(d[0], d[1], d[2]);
      if (L < 1e-9) {
        d[0] = 0;
        d[1] = -1;
        d[2] = 0;
        L = 1;
      }
      softHit(o, [d[0] / L, d[1] / L, d[2] / L], f, p);
      return;
    }
    throw rt(`wakppuBall 에 '${c.name}' 명령어가 없습니다`, c);
  }
