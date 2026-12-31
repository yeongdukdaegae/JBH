  // 식 안에서 부르는 함수 — 기다리지 않고 끝까지 실행해 값을 돌려줌
  // C · C++ · .jbx 에서 JB 함수 부르기 (jdh_call) — "라이브러리id.함수" · 인자 JSON 배열 → 돌려준 값 JSON (없는 함수 = null) · EXE 의 run.c 와 같은 문구
  const dcJ = { n: 0 };
  function jbCallJson(fn, args, c) {
    const i = fn.lastIndexOf('.');
    if (i <= 0) return null;
    const f = fns.get(fn);
    if (!f) return null;
    let a;
    try {
      a = args && args.trim() ? JSON.parse(args) : [];
    } catch (e) {
      throw rt('jdh_call 의 인자는 JSON 배열이어야 합니다 (예: "[1, \\"a\\"]")', c);
    }
    if (!Array.isArray(a)) a = [a];
    const ps = f.def.params;
    if (a.length !== ps.length)
      throw rt(`'${fn}' 은(는) 값 ${ps.length}개가 필요합니다 (jdh_call 이 넘긴 값: ${a.length}개)`, c);
    if (dcJ.n >= 200) throw rt('함수 호출이 너무 깊습니다 (무한 재귀?)', c);
    const fenv = new Env(f.env);
    fenv.dc = dcJ;
    ps.forEach((p, k) => {
      let x;
      try {
        x = jsonToJb(a[k]);
      } catch (e) {
        x = null;
      }
      const ty = p.ty,
        ok =
          x !== null &&
          (ty === 'string'
            ? typeof x === 'string'
            : ty === 'int' || ty === 'float' || ty === 'bit'
              ? typeof x === 'number'
              : ty === 'list' || ty === 'compound'
                ? typeof x === 'object' && !!x.items
                : ty === 'data');
      if (!ok) throw rt(`jdh_call: '${fn}' 의 ${k + 1}번째 값 ${JSON.stringify(a[k])} 은(는) ${ty} 형식이 아닙니다`, c);
      if (ty === 'list') x = { items: x.items };
      fenv.def(p.name, ty, dco(x, ty, p.dims, dflt(ty, p.dims)));
    });
    const prevSelf = selfNow;
    dcJ.n++;
    if (syncDepth++ === 0) {
      syncNode = c;
      syncStart = performance.now();
    }
    let r = dflt(f.def.retTy, f.def.retDims);
    try {
      if (seq(f.def.body, 0, fenv) === RETS) {
        r = RETS.v;
        RETS.v = undefined;
      }
    } catch (e) {
      if (e instanceof JBRet) r = e.v;
      else if (e instanceof JBGoto) throw new JBError(e.message, e.line, e.file);
      else throw e;
    } finally {
      dcJ.n--;
      syncDepth--;
      selfNow = prevSelf;
    }
    return f.def.retTy ? jbJson(r) : '0';
  }
  const envRoot = e => {
    while (e.p) e = e.p;
    return e;
  };
  // (0.10.1) 함수 값 — 라이브러리 함수는 그 라이브러리 변수 위 · .jb 의 함수는 값을 만든 자리의 파일 (오브젝트) 변수 위 (직접 부른 것과 같음) — 실행기 run.c 의 fnEnv · fnBind · fnvRun 과 같음
  function fnBind(v, env) {
    // 타입 필드의 기본값 (환경 없이 만든 .jb 함수 값) → 이 자리의 파일
    if (!env) return v;
    if (isFnV(v)) return !v.env && !v.lib && !v.obj ? fnRef(v.def, v.mod, false, envRoot(env), v.sig) : v;
    if (v && typeof v === 'object' && v.rec)
      for (let q = 0; q < v.items.length; q++) v.items[q] = fnBind(v.items[q], env);
    return v;
  }
  function fnvRun(c, env, val) {
    // 문장 (val=false · 기다리는 명령 가능) · 식 (val=true · 값 함수처럼 기다리지 못함)
    const R = slotOf(c.info, c.name, env, c).v;
    if (!isFnV(R)) throw rt(`'${c.name}' 에 함수가 들어 있지 않습니다`, c);
    return fnInvoke(
      R,
      c,
      c.args.map(a => ev(a, env)),
      env,
      val,
    );
  }
  // (0.10.1) 클로저 만들기: 붙잡은 칸 = 새 환경 (위 = 파일 · 라이브러리) · 값 복사는 제 칸 (깊은 복사) · ref 는 바깥 칸 객체를 그대로 — 실행기 run.c 의 cloMake 와 같음
  function cloMake(e, env) {
    const f = e.fdef,
      base = e.flib ? envs.get(e.fmod) : envRoot(env),
      ce = new Env(base);
    ce.tk = null;
    for (const c of f.caps) {
      const sl = env.get(c.name);
      if (!sl) throw rt(`익명 함수가 붙잡을 바깥 변수 '${c.name}' 를 찾지 못했습니다`, e);
      ce.m.set(c.name, c.ref ? sl : { ty: sl.ty, v: deepCopy(sl.v) });
    }
    return { fnv: 1, def: f, mod: e.fmod, lib: e.flib, env: ce, sig: e.ty, obj: null, clo: true };
  }
  // 함수 값 하나를 부름 — 값은 av · 메서드 값은 그 오브젝트 (지금 귀속된 파일의 같은 이름 메서드) 위에서 — 실행기 run.c 의 rt_fn_invoke 와 같음
  function fnInvoke(R, c, av, env, val) {
    let def = R.def,
      base;
    const dc = dcOf(env);
    if (dc.n >= 200) throw rt('함수 호출이 너무 깊습니다 (무한 재귀?)', c);
    if (R.obj) {
      if (!objOn) throw rt(NOOBJ, c);
      const fm = methFind(R.obj, def.name);
      if (!fm) throw rt(`오브젝트 '${R.obj}' 에 귀속된 파일에 메서드 '${def.name}' 이(가) 없습니다`, c);
      def = fm.def;
      base = fm.env;
    } else base = R.clo ? R.env : R.lib ? envs.get(R.mod) : R.env || envRoot(env); // 클로저 = 붙잡은 칸 · 라이브러리 함수 · 익명 함수는 그 라이브러리 변수 위
    const fenv = new Env(base);
    fenv.dc = dc;
    def.params.forEach((p, i) => fenv.def(p.name, p.ty, dco(av[i], p.ty, p.dims, dflt(p.ty, p.dims))));
    const prevSelf = selfNow;
    if (R.obj) selfNow = R.obj;
    dc.n++;
    if (val) {
      let out = dflt(def.retTy, def.retDims);
      if (syncDepth++ === 0) {
        syncNode = c;
        syncStart = performance.now();
      }
      try {
        if (seq(def.body, 0, fenv) === RETS) {
          out = RETS.v;
          RETS.v = undefined;
        }
      } catch (e) {
        if (e instanceof JBRet) out = e.v;
        else if (e instanceof JBGoto) throw new JBError(e.message, e.line, e.file);
        else throw e;
      } finally {
        dc.n--;
        syncDepth--;
        selfNow = prevSelf;
      }
      return fnBind(out, env);
    }
    let r;
    try {
      r = seq(def.body, 0, fenv);
    } catch (e) {
      dc.n--;
      selfNow = prevSelf;
      if (e instanceof JBRet) return;
      if (e instanceof JBGoto) throw new JBError(e.message, e.line, e.file);
      throw e;
    }
    if (r === RETS) {
      RETS.v = undefined;
      dc.n--;
      selfNow = prevSelf;
      return;
    }
    if (r)
      return r
        .then(undefined, e => {
          if (e instanceof JBGoto) throw new JBError(e.message, e.line, e.file);
          if (!(e instanceof JBRet)) throw e;
        })
        .finally(() => {
          dc.n--;
          selfNow = prevSelf;
        });
    dc.n--;
    selfNow = prevSelf;
  }
  // 오브젝트의 메서드 — hero.iceTea(…) · <태그>.iceTea(…) (태그면 그 메서드가 있는 오브젝트마다 · 없는 것 · 꺼진 것은 건너뜀) — 실행기 run.c 의 methCall 과 같음
  //   그 오브젝트의 귀속 파일 (jaw.extends 부모 포함 · 내 것이 먼저) 의 func 를 그 오브젝트의 변수 · obj. (자기 자신) 위에서 · 인자는 한 번만 계산
  function methFind(id, name) {
    const o = objects.get(id);
    if (!o || !o.insts) return null;
    for (const inst of o.insts)
      for (let m = prog.tasks.get(inst.path), k = 0; m && k < 64; m = m.ext ? prog.tasks.get(m.ext) : null, k++) {
        const d = m.funcs && m.funcs.get(name);
        if (d) return { def: d, env: inst.env };
      }
    return null;
  }
  function methCall(c, env, val) {
    if (!objOn) throw rt(NOOBJ, c);
    const args = c.args.map(a => ev(a, env)),
      d0 = c.target.def;
    let ids;
    if (!c.tagCall) ids = [objOf(c.lib, c).id];
    else {
      const tag = c.lib.slice(1, -1);
      ids = [];
      for (const o of objects.values()) if (o.tags && o.tags.has(tag) && live(o)) ids.push(o.id);
    }
    let out = val ? dflt(d0.retTy, d0.retDims) : undefined;
    const one = k => {
      for (; k < ids.length; k++) {
        const fm = methFind(ids[k], c.name);
        if (!fm) {
          if (c.tagCall) continue;
          throw rt(`오브젝트 '${ids[k]}' 에 귀속된 파일에 메서드 '${c.name}' 이(가) 없습니다`, c);
        }
        const dc = dcOf(env);
        if (dc.n >= 200) throw rt('함수 호출이 너무 깊습니다 (무한 재귀?)', c);
        const fenv = new Env(fm.env);
        fenv.dc = dc;
        if (!val) fenv.tk = env.tk;
        fm.def.params.forEach((p, i) => fenv.def(p.name, p.ty, dco(args[i], p.ty, p.dims, dflt(p.ty, p.dims))));
        const prevSelf = selfNow;
        selfNow = ids[k];
        dc.n++;
        if (val) {
          if (syncDepth++ === 0) {
            syncNode = c;
            syncStart = performance.now();
          }
          try {
            if (seq(fm.def.body, 0, fenv) === RETS) {
              out = RETS.v;
              RETS.v = undefined;
            }
          } catch (e) {
            if (e instanceof JBRet) out = e.v;
            else if (e instanceof JBGoto) throw new JBError(e.message, e.line, e.file);
            else throw e;
          } finally {
            dc.n--;
            syncDepth--;
            selfNow = prevSelf;
          }
          continue;
        }
        let r;
        try {
          r = seq(fm.def.body, 0, fenv);
        } catch (e) {
          dc.n--;
          selfNow = prevSelf;
          if (e instanceof JBRet) continue;
          if (e instanceof JBGoto) throw new JBError(e.message, e.line, e.file);
          throw e;
        }
        if (r === RETS) {
          RETS.v = undefined;
          dc.n--;
          selfNow = prevSelf;
          continue;
        }
        if (r && r.then) {
          const kk = k;
          return r
            .then(undefined, e => {
              if (e instanceof JBGoto) throw new JBError(e.message, e.line, e.file);
              if (!(e instanceof JBRet)) throw e;
            })
            .finally(() => {
              dc.n--;
              selfNow = prevSelf;
            })
            .then(() => one(kk + 1));
        }
        dc.n--;
        selfNow = prevSelf;
      }
      return out;
    };
    return one(0);
  }
  function callValue(c, env) {
    if (c.target.mod === '@meth') return methCall(c, env, true);
    let f;
    if (c.target.task) f = { def: c.target.def, env: envRoot(env) };
    else if (c._fns === fns) f = c._fn;
    else {
      f = fns.get(c.target.mod + '.' + c.name);
      c._fns = fns;
      c._fn = f;
    } // 이번 실행의 함수 표에서 한 번만 찾음
    const dc = dcOf(env);
    if (dc.n >= 200) throw rt('함수 호출이 너무 깊습니다 (무한 재귀?)', c);
    const fenv = new Env(f.env);
    fenv.dc = dc;
    f.def.params.forEach((p, i) => fenv.def(p.name, p.ty, dco(ev(c.args[i], env), p.ty, p.dims, dflt(p.ty, p.dims))));
    const prevSelf = selfNow;
    dc.n++;
    if (syncDepth++ === 0) {
      syncNode = c;
      syncStart = performance.now();
    }
    try {
      if (seq(f.def.body, 0, fenv) === RETS) {
        const v = RETS.v;
        RETS.v = undefined;
        return v;
      }
    } catch (e) {
      if (e instanceof JBRet) return e.v;
      if (e instanceof JBGoto) throw new JBError(e.message, e.line, e.file);
      throw e;
    } finally {
      dc.n--;
      syncDepth--;
      selfNow = prevSelf;
    }
    return dflt(f.def.retTy, f.def.retDims); // return(값) 없이 끝나면 기본값 (0 · "" · 빈 리스트 · 0 행렬)
  }
  function waitFrames(n, tk, env) {
    n = n | 0;
    if (n <= 0) return;
    if (JFPS !== 60) return sleep((n * 1000) / JFPS, tk, env); // jaw.setFps — 그 빠르기의 프레임 n 개
    return new Promise((res, rej) => {
      const step = () => {
        if (halted) return rej(halted);
        if (ctl.stop) return rej(STOP);
        {
          const dk = tkDeadOf(tk);
          if (dk) return rej(dk);
        }
        if (frozenEnv(tk, env)) {
          raf(step);
          return;
        } // 팝업 장면이 열려 멈춘 동안은 프레임을 세지 않음
        if (--n <= 0) {
          ctl.last = performance.now();
          return res();
        }
        raf(step);
      };
      raf(step);
    });
  }
  /*DEV-START*/ await jbxReady;
  if (halted) throw halted; /*DEV-END*/ // 사용자 라이브러리가 다 올라간 뒤 (그 뒤 호출 · 값은 바로)
  for (const m of prog.libs) {
    const env = envs.get(m.name);
    for (const s of m.ast) if (s.k === 'var') exec(s, env);
  }
  if (io.dis && io.dis.setResol) io.dis.setResol(0); // 해상도는 실행마다 기본 (화면 픽셀 그대로)
  if (io.dis && io.dis.keysOn) io.dis.keysOn(true); // 실행하는 동안 키 입력을 받음
  try {
    await runTask(prog.mainPath);
  } finally {
    while (bg.size) await Promise.allSettled([...bg]);
    await null;
    if (drawPend) {
      drawPend = false;
      if (io.dis && io.dis.draw) io.dis.draw(drawList());
    }
    physStop();
    if (io.dis && io.dis.keysOn) io.dis.keysOn(false);
    for (const nm of [...peers.keys()]) peerClose(nm); // 실행이 끝나면 백엔드 연결도 닫음
    sndStopAll();
    if (snd.timer) {
      clearInterval(snd.timer);
      snd.timer = null;
    } // 정상 종료여도 소리 · 공간 음향 타이머 정리
    if (snd.ctx) {
      try {
        snd.ctx.close().catch(() => {});
      } catch (e) {}
      snd.ctx = null;
    }
  } // setup 으로 띄운 작업이 끝날 때까지 · 끝나면 움직임도 멈춤
  if (halted) throw halted;
}

