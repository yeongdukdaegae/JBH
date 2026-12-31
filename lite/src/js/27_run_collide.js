  // 접점마다 충격량 (누적 jn ≥ 0 · 쿨롱 마찰 |jt| ≤ μ·jn) — C 엔진의 colSolve
  function colSolve(C) {
    const va = C.ia ? C.a.vel.d : C.za,
      vb = C.ib ? C.b.vel.d : C.zb;
    let wA = C.Ia ? C.a.angVel || 0 : 0,
      wB = C.Ib ? C.b.angVel || 0 : 0;
    const nx = C.n[0],
      ny = C.n[1],
      tx = -ny,
      ty = nx;
    for (let k = 0; k < C.np; k++) {
      const r = C.r[k],
        vx = va[0] - wA * r[1] - (vb[0] - wB * r[3]),
        vy = va[1] + wA * r[0] - (vb[1] + wB * r[2]);
      const vn = vx * nx + vy * ny,
        nj = Math.max(C.jn[k] + (C.bias[k] - vn) / C.kn[k], 0),
        dj = nj - C.jn[k];
      C.jn[k] = nj;
      let Jx = dj * nx,
        Jy = dj * ny;
      if (C.mu > 0) {
        const vt = vx * tx + vy * ty,
          lim = C.mu * C.jn[k],
          nt = Math.max(-lim, Math.min(lim, C.jt[k] - vt / C.kt[k])),
          dt = nt - C.jt[k];
        C.jt[k] = nt;
        Jx += dt * tx;
        Jy += dt * ty;
      }
      va[0] += Jx * C.ia;
      va[1] += Jy * C.ia;
      vb[0] -= Jx * C.ib;
      vb[1] -= Jy * C.ib;
      wA += C.Ia * (r[0] * Jy - r[1] * Jx);
      wB -= C.Ib * (r[2] * Jy - r[3] * Jx);
    }
    if (C.Ia) C.a.angVel = wA;
    if (C.Ib) C.b.angVel = wB;
  }
  let colH = 0;
  function colPrep(a, b, da, db, nx, ny, pen, oa, ob, q, h) {
    const ia = colInvM(a, da),
      ib = colInvM(b, db),
      s = ia + ib;
    if (s <= 0) return null;
    const Ia = colInvI(a, ia),
      Ib = colInvI(b, ib),
      rot = !!(Ia || Ib),
      pts = [],
      dep = [pen, pen];
    let np = 0;
    if (oa) np = obbContacts(oa, ob, nx, ny, q, pts, dep);
    let ca = colCom(a),
      cb = colCom(b);
    if (!np) {
      np = 1;
      pts[0] = [(ca[0] + cb[0]) / 2, (ca[1] + cb[1]) / 2];
      dep[0] = pen;
    }
    const cpen = rot ? 0 : pen,
      wa = ia / s,
      wb = ib / s; // 회전하는 쌍: 위치를 직접 옮기지 않음 (Baumgarte)
    if (wa) movePos(a, a.pos.d[0] + nx * cpen * wa, a.pos.d[1] + ny * cpen * wa);
    if (wb) movePos(b, b.pos.d[0] - nx * cpen * wb, b.pos.d[1] - ny * cpen * wb);
    if (wa) animBlock(a);
    if (wb) animBlock(b); // 움직이던 중 부딪히면 그 자리에서 이동 끝 (통과하지 않음)
    if (wa || wb)
      for (let k = 0; k < np; k++) {
        pts[k][0] += (nx * cpen * (wa - wb)) / 2;
        pts[k][1] += (ny * cpen * (wa - wb)) / 2;
      }
    ca = colCom(a);
    cb = colCom(b);
    const C = {
      a,
      b,
      np,
      n: [nx, ny],
      ia,
      ib,
      s,
      Ia,
      Ib,
      r: [],
      kn: [],
      kt: [],
      bias: [],
      jn: [0, 0],
      jt: [0, 0],
      za: [0, 0],
      zb: [0, 0],
    };
    const fa = a.cFricSet ? a.cFric : 0,
      fb = b.cFricSet ? b.cFric : 0,
      e = Math.max(a.col.e, b.col.e),
      tx = -ny,
      ty = nx;
    C.mu = Math.sqrt(fa * fb);
    const va = ia ? a.vel.d : C.za,
      vb = ib ? b.vel.d : C.zb,
      wA = Ia ? a.angVel || 0 : 0,
      wB = Ib ? b.angVel || 0 : 0;
    for (let k = 0; k < np; k++) {
      const r = [pts[k][0] - ca[0], pts[k][1] - ca[1], pts[k][0] - cb[0], pts[k][1] - cb[1]];
      C.r[k] = r;
      const ran = r[0] * ny - r[1] * nx,
        rbn = r[2] * ny - r[3] * nx,
        rat = r[0] * ty - r[1] * tx,
        rbt = r[2] * ty - r[3] * tx;
      C.kn[k] = s + Ia * ran * ran + Ib * rbn * rbn;
      C.kt[k] = s + Ia * rat * rat + Ib * rbt * rbt;
      const vx = va[0] - wA * r[1] - (vb[0] - wB * r[3]),
        vy = va[1] + wA * r[0] - (vb[1] + wB * r[2]),
        vn = vx * nx + vy * ny;
      let nv = vn < 0 ? -vn * e : 0;
      if ((!ia || !ib || rot) && nv < 40) nv = 0; // 느리게 닿으면 (놓여 있음) 튀지 않음
      if (rot && h > 0) nv = Math.max(nv, (0.2 / h) * Math.max(0, dep[k] - 0.5));
      C.bias[k] = nv;
    }
    if (a.soft || b.soft) {
      // wakppuBall: 다가오던 빠르기만큼 찌그러짐 (놓여 있는 느린 닿음은 빼고)
      const vn = (va[0] - vb[0]) * nx + (va[1] - vb[1]) * ny;
      if (vn < -40) {
        const p = [0, 0, 0];
        for (let k = 0; k < np; k++) {
          p[0] += pts[k][0] / np;
          p[1] += pts[k][1] / np;
        }
        softHit(a, [nx, ny, 0], -vn, p);
        softHit(b, [-nx, -ny, 0], -vn, p);
      }
    }
    return C;
  }
  // 콜라이더 충돌 — x 로 정렬해 겹칠 수 있는 짝만 검사 · 회전하는 쌍은 접점을 모아 12 번 번갈아 풂 (C 엔진의 collide 와 같음)
  let colBuf = [];
  function collide(cs) {
    const n = cs.length;
    if (n < 2) return;
    const L = colBuf;
    L.length = n;
    const CCS = [];
    for (let i = 0; i < n; i++) {
      const o = cs[i];
      let cx, ex;
      if (o.angle) {
        const B = obb(o, o.col);
        cx = B.x;
        ex = B.hx * Math.abs(B.c) + B.hy * Math.abs(B.s);
      } // 돌아간 콜라이더: 그 상자를 감싸는 x 범위
      else {
        cx = o.pos.d[0] + o.col.off[0];
        ex = Math.abs(o.col.size[0]) / 2;
      }
      L[i] = { o, x0: cx - ex, x1: cx + ex, d: pushable(o) || (!o.anchored && anims.has(o.id)) }; // moveObj · setObjPos for 로 움직이는 중이어도 막힘
    }
    L.sort((p, q) => p.x0 - q.x0);
    for (let i = 0; i < n; i++) {
      const A = L[i],
        a = A.o;
      for (let k = i + 1; k < n; k++) {
        const B = L[k];
        if (B.x0 > A.x1) break; // 이 뒤로는 x 가 안 겹침
        if (!A.d && !B.d) continue;
        const b = B.o;
        if ((a.parent || b.parent) && (isAncestor(a.id, b.id) || isAncestor(b.id, a.id))) continue;
        const lk = links.get(a.id);
        if (lk && lk.has(b.id)) continue; // setLink 로 묶인 것끼리는 부딪히지 않음
        const da = A.d,
          db = B.d,
          rot = (da && a.cRot) || (db && b.cRot);
        let nx,
          ny,
          pen,
          q = 0,
          oa = null,
          ob = null;
        if (a.angle || b.angle || rot) {
          // 돌아간 콜라이더: 분리축
          oa = obb(a, a.col);
          ob = obb(b, b.col);
          const h = satHit(oa, ob, false);
          if (!h) continue;
          nx = h[0];
          ny = h[1];
          pen = h[2];
          q = h[3];
        } else {
          const ax = a.pos.d[0] + a.col.off[0],
            ay = a.pos.d[1] + a.col.off[1],
            bx = b.pos.d[0] + b.col.off[0],
            by = b.pos.d[1] + b.col.off[1];
          const dx = ax - bx,
            dy = ay - by;
          const px = (Math.abs(a.col.size[0]) + Math.abs(b.col.size[0])) / 2 - Math.abs(dx);
          if (px <= 0) continue;
          const py = (Math.abs(a.col.size[1]) + Math.abs(b.col.size[1])) / 2 - Math.abs(dy);
          if (py <= 0) continue;
          nx = px < py ? (dx < 0 ? -1 : 1) : 0;
          ny = px < py ? 0 : dy < 0 ? -1 : 1;
          pen = px < py ? px : py; // b → a 방향
        }
        a.colN = b.colN = physN;
        a.colWith = b.id;
        b.colWith = a.id; // isCollided · collidedObj
        const C = colPrep(a, b, da, db, nx, ny, pen, rot ? oa : null, ob, q, colH);
        if (C) {
          if (rot) CCS.push(C);
          else colSolve(C);
        } // 회전 없음: 한 번 (예전 결과 그대로)
      }
    }
    for (let it = 0; it < 12 && CCS.length; it++) for (const C of CCS) colSolve(C);
  }
  // 트리거: 충돌은 없고, 다른 오브젝트가 경계나 안쪽에 닿으면 IsTrigged = 1, TriggedId = 닿은 오브젝트 id
  //   hold false: 닿아 있는 동안만 1 · hold true: 한 번 닿으면 obj.id.IsTrigged = 0; 으로 풀 때까지 1
  let trigOn = false;
  function boxOf(o) {
    if (o.col)
      return [
        o.pos.d[0] + o.col.off[0],
        o.pos.d[1] + o.col.off[1],
        Math.abs(o.col.size[0]) / 2,
        Math.abs(o.col.size[1]) / 2,
      ];
    if (o.kind === 'none') return null;
    if (o.kind === 'text') {
      fitText(o);
      return [o.pos.d[0] + nudX(o), o.pos.d[1] + nudY(o), Math.abs(o.scale.d[0]) / 2, textH(o) / 2];
    }
    return [o.pos.d[0] + nudX(o), o.pos.d[1] + nudY(o), Math.abs(o.scale.d[0]) / 2, Math.abs(o.scale.d[1]) / 2];
  }
  function checkTriggers() {
    if (!trigOn) return;
    for (const t of objects.values()) {
      if (!t.trig || !live(t) || t.ui) continue;
      const tx = t.pos.d[0] + t.trig.off[0],
        ty = t.pos.d[1] + t.trig.off[1],
        tw = Math.abs(t.trig.size[0]) / 2,
        th = Math.abs(t.trig.size[1]) / 2;
      let TB = null;
      const touch = o => {
        // 닿음 (경계 포함) · 둘 중 하나라도 돌아가 있으면 분리축
        const b = boxOf(o);
        if (!b) return false;
        if (!t.angle && !o.angle) return Math.abs(b[0] - tx) <= b[2] + tw && Math.abs(b[1] - ty) <= b[3] + th;
        if (!TB) TB = obb(t, t.trig);
        const r = (o.angle || 0) * D2R;
        return !!satHit(
          TB,
          o.col ? obb(o, o.col) : { x: b[0], y: b[1], hx: b[2], hy: b[3], c: Math.cos(r), s: Math.sin(r) },
          true,
        );
      };
      let hit = '';
      if (t.trigId && objects.has(t.trigId)) {
        // 지금 닿아 있는 오브젝트가 계속 닿아 있으면 그대로
        if (live(objects.get(t.trigId)) && touch(objects.get(t.trigId))) hit = t.trigId;
      }
      if (!hit)
        for (const o of objects.values()) {
          if (
            o === t ||
            o.ui ||
            (o.trig && !o.col && o.kind === 'none') ||
            !live(o) ||
            isAncestor(o.id, t.id) ||
            isAncestor(t.id, o.id)
          )
            continue;
          if (touch(o)) {
            hit = o.id;
            break;
          } // 경계에 닿아도 포함
        }
      if (hit) {
        t.isTrig = 1;
        t.trigId = hit;
      } else if (!t.trig.hold) {
        t.isTrig = 0;
        t.trigId = '';
      }
    }
  }
  function trigOf(o, n) {
    if (!o.trig) throw rt(`'${o.id}' 은(는) 트리거가 아닙니다 (col.setTrigger 로 만든 오브젝트만)`, n);
    checkTriggers();
    return o;
  }
  const isActive = o =>
    !o.anchored && (o.vel.d[0] !== 0 || o.vel.d[1] !== 0 || (o.col && o.col.grav) || (o.cRot && o.angVel));
  function physTick(dt, kill) {
    if (kill || halted || ctl.stop) {
      sndStopAll();
      for (const a of anims.values()) a.rej(halted || STOP);
      for (const w of tweens.values()) w.rej(halted || STOP);
      anims.clear();
      tweens.clear();
      return false;
    }
    physN++;
    const now = performance.now();
    let any = tweens.size > 0 || animObjs.size > 0,
      active = anims.size > 0 || tweens.size > 0 || animObjs.size > 0;
    if (animObjs.size) animeStep(now);
    if (tweens.size) {
      const tx = [];
      for (const w of tweens.values()) if (w.o.kind === 'text') tx.push(w.o);
      tweenStep(now);
      for (const o of tx) fitText(o);
    } // 바뀐 글자만 다시 잼 (모든 오브젝트를 훑지 않음)
    if (anims.size)
      for (const [id, a] of [...anims]) {
        // 움직이는 오브젝트만 (틱마다 모든 오브젝트를 훑지 않음)
        const o = objects.get(id);
        if (!o) {
          anims.delete(id);
          a.res();
          continue;
        }
        if (popStack.length && !live(o)) continue; // 팝업 장면 때문에 멈춤
        const k = Math.min(1, (now - a.start) / a.ms),
          q = a.ease && k < 1 ? a.ease(k) : k; // ease: 시간 → 간 거리
        movePos(o, a.from[0] + (a.to[0] - a.from[0]) * q, a.from[1] + (a.to[1] - a.from[1]) * q);
        any = true;
        if (a.first) {
          const f = a.first;
          a.first = null;
          f();
        } // 시작됨
        if (k >= 1) {
          anims.delete(id);
          a.res();
        }
      }
    // 이번 프레임의 콜라이더 목록 · 나눌 횟수: 가장 빠른 물체가 한 번에 가장 작은 콜라이더 반 크기 이상 가지 않게 (빠른 물체가 뚫지 않음)
    const cs = [];
    let minH = Infinity,
      maxV = 0;
    if (colOn)
      for (const o of objects.values())
        if (o.col && live(o) && !o.ui) {
          cs.push(o);
          minH = Math.min(minH, Math.abs(o.col.size[0]) / 2 || Infinity, Math.abs(o.col.size[1]) / 2 || Infinity);
        }
    for (const o of objects.values())
      if (isActive(o)) {
        const g = o.col && o.col.grav ? Math.abs(GRAVITY * gravScale) * dt : 0;
        maxV = Math.max(
          maxV,
          Math.abs(o.vel.d[0]) +
            Math.abs(o.vel.d[1]) +
            g +
            (o.cRot && o.col ? (Math.abs(o.angVel || 0) * Math.hypot(o.col.size[0], o.col.size[1])) / 2 : 0),
        );
      }
    const steps =
        cs.length && minH < Infinity ? Math.min(16, Math.max(1, Math.ceil((maxV * dt) / Math.max(1, minH)))) : 1,
      h = dt / steps;
    for (let st = 0; st < steps; st++) {
      let moved = false;
      for (const o of objects.values()) {
        if (anims.has(o.id) || !isActive(o) || !live(o)) continue;
        active = true;
        const v = o.vel.d;
        if (o.col && o.col.grav) v[1] -= GRAVITY * gravScale * h;
        if (v[0] !== 0 || v[1] !== 0) {
          movePos(o, o.pos.d[0] + v[0] * h, o.pos.d[1] + v[1] * h);
          moved = true;
        }
        if (o.cRot && o.angVel && o.col) {
          // 무게 중심을 축으로 돌림
          const c0 = colCom(o),
            da = o.angVel * h,
            cc = Math.cos(da),
            ss = Math.sin(da),
            dx = o.pos.d[0] - c0[0],
            dy = o.pos.d[1] - c0[1];
          o.angle = (o.angle || 0) + da / D2R;
          if (o.angle > 360 || o.angle < -360) o.angle %= 360;
          movePos(o, c0[0] + dx * cc - dy * ss, c0[1] + dx * ss + dy * cc);
          moved = true;
        }
      }
      if (cs.length > 1 && (moved || st === 0)) {
        colH = h;
        collide(cs);
      }
      any = any || moved;
    }
    if (FOGE.size || FOGP.length) {
      fogStep(dt);
      any = true;
      active = true;
    } // 점 안개 (덩어리가 남아 있는 동안 틱이 계속 돎)
    if (RW.length && rwStep2(dt)) {
      any = true;
      active = true;
    } // 구역 바람 (2D colliders)
    if (GSS.length) {
      if (gasStep(2, null, dt)) any = true;
      if (gasAny(2)) active = true;
    } // SteamFunk 2D 기체 (있는 동안 틱이 계속 돎)
    if (camOn && camFollow()) {
      any = true;
      active = true;
    } // 오브젝트를 따라가는 카메라
    if (any || anims.size) checkTriggers();
    if (any && io.dis && io.dis.draw) drawPend = true; // 그리기는 화면 프레임에 한 번 (틱마다 그리지 않음 · hubFlush 가 그림)
    if (snd.timer && now - spatT >= 16) {
      spatT = now;
      spatial();
    }
    return active;
  }
  // 내부 작업 (움직임 · 물리 · tween · 애니메이션 · 카메라 · 트리거): 화면 주사율과 따로 기본 250 tps (4ms 틱) 고정 간격
  //   타이머가 깨어날 때마다 밀린 시간만큼 틱을 몰아서 처리 · 화면은 주사율대로 최신 상태만 그림
  const TPS = 250,
    TICK_MS = 1000 / TPS;
  let tickAcc = 0,
    inTick = false,
    spatT = 0;
  function tickCatch() {
    // 밀린 시간만큼 틱 처리 — 움직이는 것이 없거나 멈추면 false
    if (disOn && io.dis && io.dis.isOpen && !io.dis.isOpen()) {
      physTick(0, true);
      return false;
    } // 화면을 닫음 → 멈춤
    const now = performance.now();
    let el = now - physLast;
    physLast = now;
    if (el > 250) el = 250; // 탭이 가려졌다 돌아온 경우 등 — 너무 밀린 시간은 버림
    tickAcc += el;
    inTick = true;
    try {
      let n = 0;
      while (tickAcc >= TICK_MS) {
        tickAcc -= TICK_MS;
        if (physTick(TICK_MS / 1000) === false) {
          tickAcc = 0;
          return false;
        }
        if (++n * TICK_MS >= 250) {
          tickAcc = 0;
          break;
        } // 한 번에 0.25초 어치까지
      }
    } finally {
      inTick = false;
    }
    return true;
  }
  function tickEnd() {
    if (physT !== null) {
      clearTimeout(physT);
      physT = null;
    }
  }
  function tickRun() {
    // 화면 프레임 사이: 타이머로 (브라우저가 바빠서 늦어도 다음 화면 프레임에서 따라잡음)
    physT = null;
    if (!tickCatch()) {
      tickEnd();
      return;
    }
    physT = setTimeout(tickRun, TICK_MS);
  }
  function physStart() {
    if (physT !== null || inTick) return;
    physLast = performance.now();
    tickAcc = 0;
    physT = setTimeout(tickRun, TICK_MS);
    if (io.dis && io.dis.draw) hubKick(); // 화면 프레임마다 따라잡아 그림
  }
  function physStop() {
    // 화면이 없을 때만: 프로그램이 끝나면 멈춤 (화면이 열려 있으면 닫거나 ■ 정지할 때까지 계속 움직임)
    if (io.dis && io.dis.setTicker) return;
    if (physT === null) return;
    tickEnd();
    for (const a of anims.values()) a.rej(halted || STOP);
    for (const w of tweens.values()) w.rej(halted || STOP);
    anims.clear();
    tweens.clear();
  }
  function keepRel(old, o) {
    // 같은 id 로 다시 만들 때: 부모 · 콜라이더 · 묶음 유지, 자식은 같이 이동
    if (old) {
      o.parent = old.parent;
      o.col = old.col;
      o.anchored = old.anchored;
      o.trig = old.trig;
      o.isTrig = old.isTrig;
      o.trigId = old.trigId;
      o.insts = old.insts;
      o.layer = old.layer;
      o.tags = old.tags;
      o.alpha = old.alpha;
      o.ov = old.ov;
      o.glow = old.glow;
      o.off = old.off;
      o.scenes = old.scenes;
      o.texture = old.texture;
      o.texRot = old.texRot;
      o.angle = old.angle;
      o.colN = old.colN;
      o.colWith = old.colWith;
      o.an = old.an;
      if (o.an) animObjs.add(o);
      o.ui = old.ui;
      o.soft = old.soft;
      o.nud = old.nud;
      o.btn = old.btn;
      o.btnSeen = old.btnSeen;
      o.relSeen = old.relSeen;
      o.relSeenR = old.relSeenR;
      o.bst = old.bst; // 버튼도 그대로
      shiftKids(o.id, o.pos.d[0] - old.pos.d[0], o.pos.d[1] - old.pos.d[1]);
    }
    if (o.col) physKick(o);
    return o;
  }
  const velNew = old => (old && old.vel ? old.vel : { r: 1, c: 2, d: [0, 0] }); // 같은 id 로 다시 만들어도 속도는 유지
  let colOn = false; // 콜라이더가 하나라도 있으면 충돌 검사
  const PMATS = new Map(); // 머티리얼 (colliders · jook 같은 표): id → {f, d, e}
  function matSet(c, env) {
    const id = String(ev(c.args[0], env));
    if (!id) throw rt('머티리얼 id 가 비어 있습니다', c.args[0]);
    const f = +ev(c.args[1], env),
      d = +ev(c.args[2], env),
      e = +ev(c.args[3], env);
    if (!(f >= 0) || !Number.isFinite(f)) throw rt('마찰계수는 0 이상입니다 (0 = 미끄러움)', c.args[1]);
    if (!(d > 0) || !Number.isFinite(d)) throw rt('밀도는 0 보다 커야 합니다', c.args[2]);
    if (!(e >= 0 && e <= 1)) throw rt('반발계수는 0 ~ 1 입니다', c.args[3]);
    let wn = 0,
      wl = 0;
    const w = [0, 0, 0, 0, 0, 1, 0];
    if (c.args.length >= 5) {
      // wakppuBall 다섯째 칸 [분할, 블렌딩, 강성, 감쇠(, 변형 경향성, 탄성, 변형 마찰)] — 검사기가 그 파일에 Use wakppuBall 이 있을 때만 받음
      const a = c.args[4],
        L = ev(a, env);
      if (!L || typeof L !== 'object' || !L.items || L.items.length < 4 || L.items.length > 7)
        throw rt(
          `말랑함 칸은 [분할, 블렌딩, 강성, 감쇠] 네 수 (+ 변형 경향성, 탄성, 변형 마찰 · 7개까지) 입니다 (받은 값: ${kindTxt(L)})`,
          a,
        );
      wl = L.items.length;
      for (let q = 0; q < wl; q++) {
        const x = L.items[q];
        if (typeof x !== 'number' || !Number.isFinite(x))
          throw rt(`말랑함 칸 ${q + 1}번째가 수가 아닙니다 (받은 값: ${fmtAny(x)})`, a);
        w[q] = x;
      }
      if (w[0] !== Math.floor(w[0]) || w[0] < 1 || w[0] > 8)
        throw rt(`분할은 1 ~ 8 의 정수입니다 (1 = 말랑함 없음 · 받은 값: ${fmtAny(w[0])})`, a);
      const WN = ['분할', '블렌딩', '강성', '감쇠', '변형 경향성', '탄성', '변형 마찰'];
      for (let q = 1; q < 7; q++)
        if (!(w[q] >= 0 && w[q] <= 1)) throw rt(`${WN[q]} 은(는) 0 ~ 1 입니다 (받은 값: ${fmtAny(w[q])})`, a);
      wn = w[0];
    }
    let m = PMATS.get(id);
    if (!m) {
      m = { id, adv: 0, rup: 0, acon: 0, alim: 0, aden: 0, acmp: -1 };
      PMATS.set(id, m);
    } // setAdvMate 는 그대로 둠
    Object.assign(m, { f, d, e, wn, wb: w[1], wk: w[2], wd: w[3], wx: wl >= 5, wt: w[4], we: w[5], wf: w[6] });
  }
  function matOf(c, env, k) {
    const id = String(ev(c.args[k], env)),
      m = PMATS.get(id);
    if (!m)
      throw rt(
        `머티리얼 '${id}' 이(가) 없습니다 (setMaterial("${id}", 마찰, 밀도, 반발계수); 로 먼저 만드십시오)`,
        c.args[k],
      );
    return m;
  }
  let gravScale = 1; // col.setGravity(f): 1 = 980 px/초², 0 = 무중력, 음수 = 위쪽
  const physKick = o => {
    if (isActive(o)) physStart();
  };
  const sameMat = (a, b) => a && b && a.r === b.r && a.c === b.c && a.d.every((v, i) => v === b.d[i]);
  // 값이 실제로 바뀐 때만 다시 그림
  function setMat(o, key, m) {
    if (sameMat(o[key], m)) return;
    if (key === 'pos') movePos(o, m.d[0], m.d[1]);
    else o[key] = matCopy(m);
    redraw();
  }
  function textOf(o, n) {
    if (o.kind !== 'text')
      throw rt(`'${o.id}' 은(는) 글자 오브젝트가 아니라 Text 가 없습니다 (dis.setText 로 만든 오브젝트만)`, n);
    return o.text;
  }
  const bg = new Set(); // setup() 으로 같이 실행 중인 작업
  let disOn = false;
  // 변수 자리: 같은 환경 (id) · 같은 변수 수면 지난번 자리 (바깥 환경은 안쪽이 도는 동안 멈춰 있어 새 변수가 생기지 않음 — C 의 slot_of 와 같음)
  const slotOf = (info, name, env, n) => {
    if (info && info.kind === 'public') return pub.get(name);
    if (info && info.kind === 'pvar') return pslot(name, env, n);
    if (n && n.cId === env.id && n.cN === env.m.size && n.cName === name) return n.cSlot;
    const sl = env.get(name);
    if (n && sl) {
      n.cId = env.id;
      n.cN = env.m.size;
      n.cName = name;
      n.cSlot = sl;
    }
    return sl;
  };
  function pslot(name, env, n) {
    // 부모 → 그 부모 … 순서로, 귀속된 파일의 최상위 변수를 찾음
    if (env.self === null) throw rt(`부모 변수 '${name}' 은(는) 오브젝트에 귀속되어 실행될 때만 쓸 수 있습니다`, n);
    const me = objects.get(env.self);
    for (let pid = me && me.parent, k = 0; pid && k < 256; k++) {
      const po = objects.get(pid);
      if (!po) break;
      const sl = instSlot(po, name);
      if (sl) return sl;
      pid = po.parent;
    }
    throw rt(
      `'${name}' 을(를) 찾을 수 없습니다 — 부모 오브젝트들에 귀속된 파일에 이 변수가 없습니다 (지금 부모: ${me && me.parent ? me.parent : '없음'})`,
      n,
    );
  }
  let depth = 0,
    taskDepth = 0,
    halted = null;
  const dc0 = { n: 0 }; // run 밖(라이브러리 변수 초기화 등)에서 부른 함수의 호출 깊이
  const dcOf = env => {
    for (let e = env; e; e = e.p) if (e.dc) return e.dc;
    return dc0;
  }; // 함수 호출 깊이 — run(task) 마다 따로 셈   // halted: 한 run 에서 terminate/오류가 나면 나머지 run 도 멈춤
  // 동기 우선 실행: 문장은 바로 실행하고, 기다려야 할 때(wait · moveObj · sendto …)만 Promise 를 돌려줌.
  // 반복문은 512번마다 시간을 보고 30ms 가 넘으면 한 번 화면에 양보 (■ 정지 · 화면 갱신이 계속 동작)
  let ops = 0;
  const yieldNow = () =>
    new Promise(r => setTimeout(r, 0)).then(() => {
      ctl.last = performance.now();
      if (halted) throw halted;
      if (ctl.stop) throw STOP;
    });
  // 화면이 켜져 있으면: 한 프레임에 6ms 까지만 계속 돌고 다음 프레임으로 (화면 · 물리가 매 프레임 그려지게)
  // 대기 없이 계속 도는 반복은 화면 프레임을 기다리지 않고 잠깐만 양보 (실행 속도는 화면 주사율에 묶이지 않음)
  const mch = typeof MessageChannel === 'function' && typeof document !== 'undefined' ? new MessageChannel() : null,
    mchQ = [];
  if (mch)
    mch.port1.onmessage = () => {
      const f = mchQ.shift();
      if (f) f();
    };
  const yieldFrame = () =>
    new Promise(r => {
      if (mch) {
        mchQ.push(r);
        mch.port2.postMessage(0);
      } else setTimeout(r, 0);
    }).then(() => {
      ctl.last = performance.now();
      if (halted) throw halted;
      if (ctl.stop) throw STOP;
    });
  function slice() {
    if (halted) throw halted;
    if (ctl.stop) throw STOP;
    if (++ops < (disOn ? 128 : 512)) return;
    ops = 0;
    if (syncDepth > 0) {
      if (performance.now() - syncStart > 8000)
        throw rt('값을 돌려주는 함수가 8초 넘게 끝나지 않습니다 (무한 반복?)', syncNode);
      return;
    }
    const busy = performance.now() - ctl.last;
    if (disOn) {
      // 화면 프레임을 기다리지 않음 — 4ms 마다 잠깐 양보해서 입력 · 그리기 · 내부 틱이 끼어들게 (실행 속도는 주사율과 무관)
      if (busy > 4) return yieldFrame();
    } else if (busy > 30) return yieldNow();
  }
  // ---- 밖의 프로그램 (백엔드) 연결: 이름 → {st: 0 여는 중 · 1 열림 · 2 닫힘, q: 받은 알림, pend: 기다리는 ask} ----
  const peers = new Map();
  const peerOf = (nm, c) => {
    const P = peers.get(nm);
    if (!P) throw rt(`'${nm}' 연결이 없습니다 — 먼저 zer.connect("${nm}", "ws://…") 로 접속하십시오`, c);
    return P;
  };
  const peerLast = new Map(); // 닫은 연결의 이름 → 주소 (jaw.disconnect 뒤에도 jaw.reconnect 가 됨)
  function peerClose(nm) {
    const P = peers.get(nm);
    if (!P) return;
    peers.delete(nm);
    if (P.pingT) clearInterval(P.pingT);
    if (P.url) peerLast.set(nm, P.url);
    P.st = 2;
    try {
      if (P.ws) P.ws.close();
    } catch (e) {}
    for (const x of P.pend.values()) x.rej('연결을 닫았습니다');
    P.pend.clear();
  }
