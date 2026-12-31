  function leaveScene() {
    for (const tk of sceneInsts) tk.dead = true;
    sceneInsts = [];
  }
  // ---- 팝업 장면 (can.popupScene / can.closeScene) ----
  // 열 때: 지금 장면을 통째로 멈춤 — 장면 코드(BelongScene) · 그 장면 오브젝트의 귀속 코드 · 움직임 · tween · 애니메이션 · wait 남은 시간
  // 닫을 때: 멈춘 그 상태에서 다시 시작 (기다리던 시간도 이어서) · popupScene 을 부른 코드는 닫힌 뒤 다음 줄로
  const popStack = [];
  // 팝업 때문에 기다리는 동안에도 정지 버튼 · 오류 · 귀속 해제가 먹도록 (안 그러면 실행이 끝나지 않아 ▶ 실행이 먹통)
  function popWait(done, tk) {
    return new Promise((res, rej) => {
      const step = () => {
        if (halted) return rej(halted);
        if (ctl.stop) return rej(STOP);
        {
          const dk = tkDeadOf(tk);
          if (dk) return rej(dk);
        }
        if (done()) return res();
        setTimeout(step, 16);
      };
      step();
    });
  }
  const tkWait = tk => popWait(() => !tkPausedOf(tk) || !!tkDeadOf(tk), null);
  /* (0.10.1) run 마다 제 tk (up = 바깥 파일 · 오브젝트 · deBug 의 tk) · jaw.breakRun · freezeRun · reviveRun · runState (실행기 run.c 와 같음) */
  const RUNBRK = { runBreak: true }; // 끊은 run — 그 run 만 끝 (오류 아님)
  function tkDeadOf(tk) {
    for (let t = tk; t; t = t.up) if (t.dead) return t.runId ? RUNBRK : t;
    return null;
  }
  function tkPausedOf(tk) {
    for (let t = tk; t; t = t.up) if (t.paused) return true;
    return false;
  }
  let runReg = [];
  function runEnv(parent, r, m) {
    const e = new Env(parent);
    e.dc = { n: 0 };
    const t = { dead: false, paused: false, ended: false, up: parent ? parent.tk : null, runId: runIdOf(r, m) };
    e.tk = t;
    runReg = runReg.filter(x => !tkDeadOf(x.tk));
    runReg.push({ id: t.runId, tk: t, env: e });
    return e;
  }
  function runSeq(body, e) {
    // run 몸통 — 끊긴 것 (RUNBRK) 은 조용히 끝 · 끝나면 runState = 2
    const fin = () => {
      e.tk.ended = true;
    };
    let p;
    try {
      p = seq(body, 0, e);
    } catch (x) {
      fin();
      if (x === RUNBRK) return;
      throw x;
    }
    if (p && p.then)
      return p.then(fin, x => {
        fin();
        if (x === RUNBRK) return;
        throw x;
      });
    fin();
  }
  function runCtl(full, op) {
    // "run" = 일반 코드의 run · "run.오브젝트" = 그 오브젝트에 귀속된 run (첫 점에서 나눔) · op 0 break · 1 freeze · 2 revive · 3 상태
    const s = String(full),
      d = s.indexOf('.'),
      id = d < 0 ? s : s.slice(0, d),
      obj = d < 0 ? null : s.slice(d + 1);
    let n = 0,
      st = 2;
    for (const x of runReg) {
      const t = x.tk;
      if (x.id !== id || tkDeadOf(t)) continue;
      const so = x.env.self;
      if (obj !== null ? so !== obj : so !== null) continue;
      if (op === 3) {
        if (!t.ended) {
          const v = tkPausedOf(t) ? 1 : 0;
          if (v < st) st = v;
        }
        continue;
      }
      if (op === 0) t.dead = true;
      else t.paused = op === 1;
      n++;
    }
    if (!runIdKnown(prog, id)) return -1;
    return op === 3 ? st : n;
  }
  const runSelf = env => {
    for (let t = env ? env.tk : null; t; t = t.up) if (t.runId) return t.runId;
    return '';
  };
  function frozenEnv(tk, env) {
    // 팝업 때문에 멈춘 코드인가
    if (tk && tkPausedOf(tk)) return true; // jaw.freezeRun · 팝업 장면 — 기다림 시간도 멈춤
    if (!popStack.length) return false;
    if (env && env.self !== null && env.self !== undefined) {
      const o = objects.get(env.self);
      if (o && !live(o)) return true;
    }
    return false;
  }
  function camSave() {
    const o = objects.get('cam.default');
    return o ? { pos: o.pos.d.slice(), zoom: o.zoom, follow: o.follow } : null;
  }
  function camLoad(c) {
    const o = objects.get('cam.default');
    if (!o || !c) return;
    movePos(o, c.pos[0], c.pos[1]);
    o.zoom = c.zoom;
    if (c.follow) o.follow = c.follow;
    else delete o.follow;
  }
  function popOpen(k, nm) {
    const f = { scene: curScene, insts: sceneInsts, at: performance.now(), cam: camSave(), closed: false };
    for (const tk of f.insts) tk.paused = true;
    popStack.push(f);
    sceneInsts = [];
    curScene = k;
    camDefault();
    io.sys && io.sys('⧉ 팝업 장면 ' + nm);
    redraw();
    physStart();
    runSceneCode(nm);
    return f;
  }
  function popClose(f, toScene) {
    // toScene: 이 프레임의 장면으로 돌아감 (false 면 버림 — sendtoScene 등)
    const dur = performance.now() - f.at;
    leaveScene(); // 팝업 장면의 코드는 끝
    for (const [id, a] of anims) {
      const o = objects.get(id);
      if (o && !live(o)) a.start += dur;
    } // 멈춰 있던 것들의 시간을 미룸 (이어서)
    for (const w of tweens.values()) if (!live(w.o)) w.start += dur;
    for (const o of animObjs) if (o.an && !live(o)) o.an.start += dur;
    if (toScene) {
      curScene = f.scene;
      sceneInsts = f.insts;
      camLoad(f.cam);
    }
    for (const tk of f.insts) {
      tk.paused = false;
      if (!toScene) tk.dead = true;
    }
    f.closed = true;
  }
  function popAll() {
    while (popStack.length) popClose(popStack.pop(), false);
  } // sendtoScene: 열린 팝업과 멈춘 장면은 모두 버림
  // 귀속된 오브젝트가 꺼져 있으면(비활성 · 다른 장면) 그 코드는 켜질 때까지 쉼
  function untilLive(id, tk) {
    return new Promise((res, rej) => {
      const step = () => {
        if (halted) return rej(halted);
        if (ctl.stop) return rej(STOP);
        {
          const dk = tkDeadOf(tk);
          if (dk) return rej(dk);
        }
        const o = objects.get(id);
        if (!o || live(o)) {
          ctl.last = performance.now();
          return res();
        }
        raf(step);
      };
      raf(step);
    });
  }
  const isJump = (e, s) => e instanceof JBJump && e.target === s;
  // goTo: 이 문장 목록에 그 줄로 시작하는 문장이 있으면 그 번호 (없으면 -1 → 바깥 목록에서 찾음)
  const gotoIdx = (list, e) => (e instanceof JBGoto ? list.findIndex(x => x.line === e.to && x.file === e.file) : -1);
  // 문장 목록을 i 번째부터 실행 — 중간에 Promise 가 나오면 나머지는 그 뒤에 이어서
  function seq(list, i, env) {
    for (; i < list.length; i++) {
      if (halted) throw halted;
      if (ctl.stop) throw STOP;
      if (env.tk !== null) {
        const dk = tkDeadOf(env.tk);
        if (dk) throw dk;
      } // 귀속된 오브젝트가 지워짐 · jaw.breakRun → 그 코드도 멈춤
      if (env.tk !== null && tkPausedOf(env.tk)) {
        const k = i,
          tk = env.tk;
        return tkWait(tk).then(() => seq(list, k, env));
      } // 팝업 장면 · jaw.freezeRun   // 팝업 장면 때문에 멈춘 장면 코드
      if (env.self !== null && (offOn || sceneOn) && syncDepth === 0) {
        const so = objects.get(env.self);
        if (so && !live(so)) {
          const k = i;
          return untilLive(env.self, env.tk).then(() => seq(list, k, env));
        }
      }
      if (DBG !== null && syncDepth === 0) {
        // 디버거 (에디터가 io.dbg 를 넘길 때만): 중단점 · 한 줄씩 — 값을 돌려주는 함수 안 (syncDepth) 에서는 멈추지 않음
        const st = list[i];
        if (DBG.skip === st) DBG.skip = null;
        else if (DBG.hit(st, env)) {
          const k = i;
          return DBG.pause(st, env, dbgVars(env)).then(() => {
            if (ctl.stop) throw STOP;
            DBG.skip = st;
            return seq(list, k, env);
          });
        }
      }
      let r;
      try {
        r = exec(list[i], env);
      } catch (e) {
        const g = gotoIdx(list, e);
        if (g < 0) throw e;
        const y = slice();
        if (y) return y.then(() => seq(list, g, env)); // goTo 로 도는 반복도 화면 · 정지 버튼이 멈추지 않게
        i = g - 1;
        continue;
      }
      if (r) {
        if (r === RETS) return r;
        if (syncDepth > 0) {
          r.catch(() => {});
          throw rt(
            '값을 돌려주는 함수 안에서는 기다리는 명령(wait · dis.waitF · moveObj … for · sendto)을 쓸 수 없습니다',
            list[i],
          );
        }
        const k = i + 1;
        return r.then(
          () => seq(list, k, env),
          e => {
            const g = gotoIdx(list, e);
            if (g < 0) throw e;
            return seq(list, g, env);
          },
        );
      }
    }
  }
  // 블록: var 가 없으면 새 환경 없이 (반복마다 만들지 않음 — 이 블록에서 새 변수가 생기지 않으므로 같음)
  const block = (list, env) => {
    if (list.decl === undefined) list.decl = list.some(x => x.k === 'var' && !x.pub);
    return seq(list, 0, list.decl ? new Env(env) : env);
  };
  function ifBody(s, env) {
    if (ev(s.cond, env) !== 0) return block(s.then, env);
    if (s.else) return s.elseIf ? exec(s.else[0], env) : block(s.else, env);
  }
  // try { } catch (e) { }: 안에서 난 오류 (부른 함수 안의 것도 · 기다린 뒤의 것도) 를 잡아 catch 로
  function runTry(s, env) {
    const keep = [selfNow, idOvNode, idOv];
    const bad = e => {
      if (!(e instanceof JBError) || e instanceof JBGoto) throw e;
      [selfNow, idOvNode, idOv] = keep;
      if (s.name === null) return block(s.else, env);
      const e2 = new Env(env);
      e2.def(s.name, 'string', String(e.message));
      return seq(s.else, 0, e2);
    };
    let r;
    try {
      r = block(s.then, env);
    } catch (e) {
      return bad(e);
    }
    return r && r !== RETS && r.then ? r.then(undefined, bad) : r;
  }
  function runIf(s, env) {
    if (s.isTry) return runTry(s, env);
    for (;;) {
      let r;
      try {
        r = ifBody(s, env);
      } catch (e) {
        if (!isJump(e, s)) throw e;
        if (e.kind === 'break') return;
        const y = slice();
        if (y) return y.then(() => runIf(s, env)); // return(): if 처음(조건 검사)부터 다시
        continue;
      }
      if (r === RETS) return r;
      if (r)
        return r.then(undefined, e => {
          if (!isJump(e, s)) throw e;
          return e.kind === 'break' ? undefined : runIf(s, env);
        });
      return;
    }
  }
