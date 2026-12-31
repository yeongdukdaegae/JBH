  function runLoop(s, env, end, cnt, k) {
    if (s.ms && end === undefined) end = performance.now() + +ev(s.ms, env); // loop for ms: 시작할 때 정한 시각까지
    if (s.rep && cnt === undefined) {
      cnt = Math.floor(+ev(s.rep, env));
      k = 0;
    } // loop [for (횟수)]: 처음에 한 번 읽음 · 0 이하 = 돌지 않음
    for (;;) {
      if (s.rep && k++ >= cnt) return;
      if (end !== undefined && performance.now() >= end) return;
      if (s.cond && ev(s.cond, env) === 0) return;
      let r;
      try {
        r = block(s.body, env);
      } catch (e) {
        if (!isJump(e, s)) throw e;
        if (e.kind === 'break') return; // return(): 다음 반복(조건 검사)으로
      }
      if (r === RETS) return r;
      if (r)
        return r.then(
          () => runLoop(s, env, end, cnt, k),
          e => {
            if (!isJump(e, s)) throw e;
            return e.kind === 'break' ? undefined : runLoop(s, env, end, cnt, k);
          },
        );
      const y = slice();
      if (y) return y.then(() => runLoop(s, env, end, cnt, k));
    }
  }
  function exec(s, env) {
    switch (s.k) {
      case 'use':
      case 'lib':
      case 'func':
      case 'belong':
      case 'type':
        return;
      case 'fassign': {
        const v = dco(ev(s.expr, env), s.ty, s.target.dims, dflt(s.ty, s.target.dims));
        ev(s.target.base, env).items[s.target.fld] = v;
        return;
      } // (0.10.1) 값.필드 = 식; — 식을 먼저
      case 'var':
        if (s.pub) return;
        if (s.priv) {
          // (0.10.1) var private: 같은 run 에서 이 선언이 다시 실행되면 오류 (반복문 · goTo)
          let t = env.tk;
          while (t && !t.runId) t = t.up;
          if (t) {
            t.privDone = t.privDone || new Set();
            if (t.privDone.has(s))
              throw rt(
                `private 변수 '${s.name}' 은(는) 한 run 에서 한 번만 선언합니다 — 이 줄이 다시 실행되었습니다 (반복문 · goTo 밖으로 옮깁니다)`,
                s,
              );
            t.privDone.add(s);
          }
          env.def(
            s.name,
            s.ty,
            isRec(s.ty)
              ? fnBind(s.init ? dco(ev(s.init, env), s.ty, s.dims, dflt(s.ty, s.dims)) : dflt(s.ty, s.dims), env)
              : s.init
                ? dco(ev(s.init, env), s.ty, s.dims, dflt(s.ty, s.dims))
                : dflt(s.ty, s.dims),
          );
          env.m.get(s.name).priv = true;
          return;
        }
        if (isRec(s.ty)) {
          env.def(
            s.name,
            s.ty,
            fnBind(s.init ? dco(ev(s.init, env), s.ty, s.dims, dflt(s.ty, s.dims)) : dflt(s.ty, s.dims), env),
          );
          return;
        }
        env.def(s.name, s.ty, s.init ? dco(ev(s.init, env), s.ty, s.dims, dflt(s.ty, s.dims)) : dflt(s.ty, s.dims));
        return;
      case 'assign': {
        const sl = slotOf(s.info, s.name, env, s);
        sl.v = dco(ev(s.expr, env), sl.ty, s.dims, sl.v);
        return;
      }
      case 'dset': {
        // data.이름.setPart(시작, 끝, 값); — 장치에 귀속돼 있으면 먼저 풂 (그 순간의 바이트를 고침)
        const sl = slotOf(s.info, s.name, env, s),
          v = bytesOf(ev(s.args[2], env));
        const b = sl.v.bytes,
          [a, e] = dRange(env, s.args, b.length);
        if (e - a === v.length && !b.__sh && b !== v) {
          b.set(v, a);
          return;
        } // 같은 길이 · 혼자 쓰는 바이트: 그 자리에서 (복사 없음)
        const o = new Uint8Array(a + v.length + b.length - e);
        o.set(b.subarray(0, a));
        o.set(v, a);
        o.set(b.subarray(e), a + v.length);
        sl.v = { bytes: o };
        return;
      }
      case 'eassign': {
        if (s.isList) {
          const L = ev(s.target, env);
          if (s.anyBase && rowMat(L)) {
            // 숫자만 든 줄: 그 칸이면 바로 · 글자를 넣거나 늘리면 compound 로 바꿔서
            if (!s.strKey) {
              const i = ev(s.i, env);
              if (i >= 1 && i < L.c + 1) {
                const v = ev(s.expr, env);
                if (typeof v === 'number') {
                  L.d[Math.trunc(i) - 1] = v;
                  return;
                }
              }
            }
            L.items = L.d;
            L.comp = true;
            delete L.d;
            delete L.r;
            delete L.c;
          }
          if (s.anyBase && (typeof L !== 'object' || !L.items))
            throw rt(`[번호] 는 리스트 · compound 에만 쓸 수 있습니다 (값: ${kindTxt(L)})`, s);
          if (s.strKey) {
            const k = String(ev(s.i, env)),
              v = own(ev(s.expr, env)),
              p = keyOf(L, k);
            if (p) p.items[1] = v;
            else L.items.push({ items: [k, v], comp: true });
            return;
          } // 있으면 바꾸고 없으면 덧붙임
          const i = ev(s.i, env);
          if (!(i >= 1) || !Number.isFinite(i)) throw rt(`리스트 번호는 1 이상이어야 합니다 (받은 값: ${i})`, s.i);
          if (i > L.items.length && i > 1e6) throw rt(`리스트 번호 ${i} 이(가) 너무 큽니다 (최대 1000000)`, s.i);
          while (L.items.length < Math.trunc(i)) L.items.push(0); // 범위 밖에 넣으면 거기까지 늘림 · 사이의 빈 항목은 0
          const k = lix(i, L, s),
            v = ev(s.expr, env);
          if (!L.comp && typeof v === 'object')
            throw rt(
              `리스트에는 숫자나 문자열만 넣을 수 있습니다 (받은 값: ${kindTxt(v)}) — compound 를 쓰세요`,
              s.expr,
            );
          L.items[k] = own(v);
          return;
        }
        const m = ev(s.target, env);
        if (s.anyMat && (typeof m !== 'object' || !m.d))
          throw rt(`[행, 열] 은 행렬에만 쓸 수 있습니다 (값: ${kindTxt(m)})`, s);
        const k = ix(ev(s.i, env), m.r, '행', s) * m.c + ix(ev(s.j, env), m.c, '열', s),
          v = +ev(s.expr, env);
        if (m.d[k] === v) return;
        const old = m.d[k];
        m.d[k] = v;
        if (s.target.k === 'objprop') {
          const o = objT(s.target, env);
          if (s.target.key === 'vel' && o.kind === 'm3d') {
            bodyV(o)[k] = v;
            return;
          }
          if (s.target.key === 'vel') physKick(o);
          else {
            if (s.target.key === 'pos') shiftKids(o.id, k === 0 ? v - old : 0, k === 1 ? v - old : 0);
            redraw();
          }
        }
        return;
      }
      case 'oassign': {
        if (s.target.k === 'objvar') {
          const sl = ovSlot(s.target, env);
          sl.v = co(ev(s.expr, env), sl.ty);
          return;
        }
        const o = objT(s.target, env),
          v = ev(s.expr, env);
        if (s.target.key === 'wpc') throw rt('pieces 는 읽기 전용입니다', s);
        if (s.target.key === 'wdf') {
          wakDeform(o, typeof v === 'number' && v !== 0, s);
          return;
        } // wak.obj.id.deformable = bit;
        if (s.target.key === 'wsq' || s.target.key === 'wsb') {
          wakSet(o, typeof v === 'number' && v !== 0, s.target.key === 'wsq', s);
          return;
        } // wak.obj.id.squashable = bit; · softBody = bit;
        if (s.target.key === 'zpos' || s.target.key === 'zscale') {
          if (o.kind !== 'm3d')
            throw rt(
              `'${o.id}' 은(는) 3D 모델이 아니라 ${s.target.key === 'zpos' ? 'Zpos' : 'Zscale'} 이(가) 없습니다 (oje.setCube 등으로 만든 것만)`,
              s,
            );
          if (s.target.key === 'zpos') o.m3.z = +v;
          else o.m3.sz = +v;
          redraw();
          return;
        }
        if (/^rot/.test(s.target.key)) {
          // jook.obj.id.angle.X = 각도; — 그 축의 회전을 바꿈 (도)
          const M = o.kind === 'f3d' ? objOf(o.m3.owner, s) : o;
          if (M.kind !== 'm3d')
            throw rt(`'${o.id}' 은(는) 3D 모델이 아니라 angle.X · Y · Z 가 없습니다 (oje.setCube 등으로 만든 것만)`, s);
          if (!Number.isFinite(+v)) throw rt('각도가 수가 아닙니다', s);
          M.m3.rot[+s.target.key[3]] = +v;
          redraw();
          return;
        }
        if (s.target.key === 'zvel') {
          if (o.kind !== 'm3d') throw rt(`'${o.id}' 은(는) 3D 모델이 아니라 Zvel 이 없습니다`, s);
          bodyV(o)[2] = +v;
          return;
        }
        if (s.target.key === 'vel' && o.kind === 'm3d') {
          const b = bodyV(o);
          b[0] = v.d[0];
          b[1] = v.d[1];
          return;
        }
        if (s.target.key === 'istrig' && o.kind === 'm3d' && o.m3.btrig) {
          o.m3.bisTrig = v !== 0 ? 1 : 0;
          if (!o.m3.bisTrig) o.m3.btrigId = '';
          return;
        }
        if (s.target.key === 'istrig') {
          trigOf(o, s);
          o.isTrig = v !== 0 ? 1 : 0;
          if (!o.isTrig) o.trigId = '';
          return;
        } // hold 트리거 풀기
        if (s.target.key === 'color') {
          const cl = parseColor(v, s);
          if (cl === o.color && !o.m3) return;
          colPut(o, cl);
        } else if (s.target.key === 'text') {
          textOf(o, s);
          if (o.text === String(v)) return;
          o.text = String(v);
        } else if (s.target.key === 'vel') {
          o.vel = matCopy(v);
          physKick(o);
          return;
        } else return setMat(o, s.target.key, v);
        redraw();
        return;
      }
      case 'if':
        return runIf(s, env);
      case 'loop':
        return runLoop(s, env);
      case 'run':
        return block(s.body, env);
      case 'call':
        if (s.target.mod === 'jawbreaker' && (s.target.name === 'return' || s.target.name === 'break')) {
          // 빠른 길: 큰 callFn 에 들어가지 않음 (callFn 의 같은 case 와 같음)
          selfNow = env.self;
          if (s.ret) {
            const v = co(ev(s.args[0], env), s.retTy);
            if (syncDepth > 0) {
              RETS.v = v;
              return RETS;
            }
            throw new JBRet(v);
          }
          throw new JBJump(s.target.name, s.jump);
        }
        return callFn(s, env);
    }
  }
  // 파일 최상위 var 를 먼저 만들고, run{ } 블록들은 동시에 실행 (변수는 공유)
  /* jaw.deBug: setup 처럼 띄우되 오류는 그 항목에 (run.c 의 debugThread · debugRun 과 같음) · termDebug = tk.dead */
  const dbgs = new Map(),
    TMS = new Map(); // TMS: (0.10.2) 전송 우편함 (id → {msg, fresh})
  function dbgFail(d, e) {
    if (!(e instanceof JBError)) throw e;
    if (!d.on) {
      d.on = true;
      d.msg = String(e.message);
      d.file = e.file || '';
      d.line = e.line || 0;
    }
    io.log && io.log(`⚠ 디버그 '${d.id}' — ${e.file || ''}:${e.line || 0}  ${e.message}`);
  }
  function runDebug(path, d) {
    const m = prog.tasks.get(path),
      env = new Env(null);
    env.tk = d.tk;
    env.runEnvs = [];
    try {
      modVars(m, env);
    } catch (e) {
      d.running--;
      dbgFail(d, e);
      return;
    }
    for (const r of m.ast) {
      if (r.k !== 'run' || r.cls) continue; // 클래스 부품 run 은 그 클래스가 시작될 때만
      const renv = runEnv(env, r, m);
      env.runEnvs.push(renv);
      d.running++;
      const end = () => {
          d.running--;
        },
        bad = e => {
          if (e === d.tk) return;
          if (e === STOP || e === TERM || e instanceof JBSend) {
            if (!halted && !(e instanceof JBSend)) halted = e;
            return;
          }
          try {
            dbgFail(d, e);
          } catch (x) {
            if (!halted) halted = x;
          }
        };
      let p;
      try {
        p = runSeq(r.body, renv);
      } catch (e) {
        bad(e);
        end();
        continue;
      }
      if (p && p.then)
        p.then(end, e => {
          bad(e);
          end();
        });
      else end();
    }
    d.running--;
  }
  /* run call 이름 loadedAtStart { } 부르기 — 같은 파일이면 부른 쪽의 파일 변수 위 · 다른 파일이면 그 파일의 변수 위 (가장 나중에 실행된 것 · 없으면 켜질 때 만든 것) */
  const startEnvs = new Map(),
    hasStart = m => m.ast.some(s => s.k === 'func' && s.atStart);
  let startDone = false;
  function loadedEnv(m) {
    let e = startEnvs.get(m);
    if (!e) {
      e = new Env(null);
      e.runEnvs = [];
      startEnvs.set(m, e);
      const ps = selfNow;
      selfNow = null;
      try {
        modVars(m, e);
      } finally {
        selfNow = ps;
      }
    }
    return e;
  }
  function loadedCall(c, m, def, env) {
    let own = false;
    for (let a = prog.tasks.get(c.file), k = 0; a && k < 64; a = a.ext ? prog.tasks.get(a.ext) : null, k++)
      if (a === m) own = true;
    const dc = dcOf(env);
    if (dc.n >= 200) throw rt('run 부르기가 너무 깊습니다 (무한 재귀?)', c);
    const fenv = new Env(own ? envRoot(env) : loadedEnv(m));
    fenv.dc = dc;
    fenv.tk = env.tk;
    dc.n++;
    const bad = e => {
      if (e instanceof JBRet) return;
      if (e instanceof JBGoto) throw new JBError(e.message, e.line, e.file);
      throw e;
    };
    let r;
    try {
      r = seq(def.body, 0, fenv);
    } catch (e) {
      dc.n--;
      return bad(e);
    }
    if (r === RETS) {
      RETS.v = undefined;
      dc.n--;
      return;
    }
    if (r)
      return r.then(undefined, bad).finally(() => {
        dc.n--;
      });
    dc.n--;
  }
  function runTask(path) {
    if (!startDone) {
      startDone = true;
      for (const x of prog.tasks.values()) if (x.file !== path && hasStart(x)) loadedEnv(x);
    } // loadedAtStart 가 있는 파일의 변수를 켜질 때 준비
    const m = prog.tasks.get(path),
      env = new Env(null);
    env.runEnvs = [];
    modVars(m, env);
    if (hasStart(m)) startEnvs.set(m, env);
    const fail = e => {
      if (!halted) halted = e;
      throw e;
    };
    const ps = [];
    for (const r of m.ast) {
      if (r.k !== 'run' || r.cls) continue; // 클래스 부품 run 은 그 클래스가 시작될 때만
      let p;
      const renv = runEnv(env, r, m);
      env.runEnvs.push(renv); // 실행 중 귀속되면 run{ } 바로 안의 var 도 obj.id.변수 로 보임 · run 마다 제 tk
      renv.dc = { n: 0 }; // 함수 호출 깊이 — run 마다 따로
      try {
        p = runSeq(r.body, renv);
      } catch (e) {
        if (!(e instanceof JBSend)) {
          if (!halted) halted = e;
          continue;
        }
        p = sendLater(e.path); // sendto: 이 run 대신 그 파일 (setTimeout 뒤 — 계속 넘어가도 스택이 쌓이지 않고 탭도 멈추지 않음)
      }
      if (p) ps.push(p.catch(e => (e instanceof JBSend ? sendLater(e.path) : Promise.reject(e))).catch(fail));
    }
    const done = () => {
      if (halted) throw halted;
    };
    if (!ps.length) return done();
    return Promise.allSettled(ps).then(done);
  }
  // 지금 위치 → to 위치로 ms 동안 곧게 이동
  // 이동 경로에 다른 콜라이더(벽 등)가 있으면 true — 시작 위치 → 도착 위치를 덮는 상자로 검사 (닿기만 하는 것은 괜찮음 · 이미 겹쳐 있던 것은 무시)
  function pathBlocked(o, to) {
    if (!colOn || !o.col || !live(o) || o.ui) return false;
    const hw = Math.abs(o.col.size[0]) / 2,
      hh = Math.abs(o.col.size[1]) / 2,
      E = 1e-6;
    const sx = o.pos.d[0] + o.col.off[0],
      sy = o.pos.d[1] + o.col.off[1],
      ex = to[0] + o.col.off[0],
      ey = to[1] + o.col.off[1];
    const x0 = Math.min(sx, ex) - hw,
      x1 = Math.max(sx, ex) + hw,
      y0 = Math.min(sy, ey) - hh,
      y1 = Math.max(sy, ey) + hh;
    const lk = links.get(o.id);
    for (const b of objects.values()) {
      if (b === o || !b.col || !live(b) || b.ui) continue;
      if ((o.parent || b.parent) && (isAncestor(o.id, b.id) || isAncestor(b.id, o.id))) continue;
      if (lk && lk.has(b.id)) continue;
      const bx = b.pos.d[0] + b.col.off[0],
        by = b.pos.d[1] + b.col.off[1],
        bw = Math.abs(b.col.size[0]) / 2,
        bh = Math.abs(b.col.size[1]) / 2;
      if (Math.abs(bx - sx) < bw + hw - E && Math.abs(by - sy) < bh + hh - E) continue; // 처음부터 겹쳐 있던 것
      if (bx - bw < x1 - E && bx + bw > x0 + E && by - bh < y1 - E && by + bh > y0 + E) return true;
    }
    return false;
  }
  function moveAnim(o, to, ms, startOnly, ease) {
    // 프레임마다 움직이고, 끝나면 다음 줄로 (startOnly: 움직이기 시작하면 다음 줄)
    if (pathBlocked(o, to.d)) {
      // 움직이는 쪽에 벽이 있으면 아예 움직이지 않음 (바로 다음 줄)
      const prev = anims.get(o.id);
      if (prev) {
        anims.delete(o.id);
        prev.res();
        if (prev.first) prev.first();
      }
      return;
    }
    return new Promise((res, rej) => {
      const prev = anims.get(o.id);
      if (prev) {
        prev.res();
        if (prev.first) prev.first();
      } // 같은 오브젝트의 이전 이동은 여기서 끝
      let done = false;
      const go = () => {
        if (done) return;
        done = true;
        ctl.last = performance.now();
        res();
      };
      anims.set(o.id, {
        ease: ease || null,
        from: o.pos.d.slice(),
        to: to.d.slice(),
        start: performance.now(),
        ms,
        res: startOnly ? () => {} : go,
        first: startOnly ? go : null,
        rej: e => {
          if (!done) {
            done = true;
            rej(e);
          }
        },
      });
      physStart();
    });
  }
