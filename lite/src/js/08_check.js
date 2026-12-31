function check(mod, prog) {
  const isLib = mod.isLib;
  const E = (m, n) => new JBError(m, n.line, mod.file);
  const gs = new Map();
  mod.globals = gs;
  if (!mod.funcsDone) mod.funcs = new Map();
  let runs = 0;
  for (const s of mod.ast) {
    if (s.k === 'func' && !mod.funcsDone) {
      if (mod.funcs.has(s.name)) throw E(`함수 '${s.name}' 이(가) 중복 정의되었습니다`, s);
      mod.funcs.set(s.name, s);
    } else if (s.k === 'run') runs++;
    if (s.k === 'func' && s.atStart) runs++;
  }
  mod.funcsDone = true;
  const pm = mod.ext ? prog.tasks.get(mod.ext) : null;
  if (pm && pm.globals) for (const [n, i] of pm.globals) gs.set(n, { ...i, inh: true }); // jaw.extends: 부모 파일의 변수를 물려받음 (내가 같은 형식으로 다시 선언하면 내 값)
  if (!isLib && runs === 0 && !mod.bound && !mod.sceneBound)
    throw E('run{ } 블록이 없습니다 — 실행할 코드는 run{ ... } 안에 써야 합니다', { line: 1 });
  let curLine = 1;
  // (0.10.1) 클로저: 익명 함수를 검사하는 동안 바깥 (run · 함수 · 바깥 익명 함수) 의 변수를 쓰면 붙잡음 — 실행기 check.c 의 lamCap 과 같음
  let LAM = null;
  const lamCap = (L, n) => {
    const c = L.caps.get(n);
    if (c) return c;
    let o = null;
    for (let i = L.outer.length - 1; i >= 0 && !o; i--) o = L.outer[i].get(n) || null;
    if (!o && L.parent) o = lamCap(L.parent, n);
    if (!o) return null;
    const isRef = L.f.refN.includes(n);
    if (isRef && o.cap === 1)
      throw new JBError(
        `바깥 익명 함수가 값으로 복사한 변수 '${n}' 는 ref 로 붙잡을 수 없습니다 — 바깥 익명 함수에서도 ref(${n}) 로 붙잡습니다`,
        curLine,
        mod.file,
      );
    if (isRef && o.param && o.ty === 'string')
      throw new JBError(
        `string 매개변수 '${n}' 는 바꿀 수 없어 ref 로 붙잡을 수 없습니다 (값으로 붙잡으면 읽을 수 있습니다)`,
        curLine,
        mod.file,
      );
    const ci = { ...o, kind: 'local', mod: mod.name, cap: isRef ? 2 : 1, used: true };
    L.caps.set(n, ci);
    L.f.caps.push({ name: n, ref: isRef });
    return ci;
  };
  // 보이지 않는 변수: 같은 이름의 선언이 어디에 있는지 찾아 까닭을 알림 (없으면 null → 보통 문구) — 엔진 undecl 과 같음
  const varIn = (l, n, line, best) => {
    for (const s of Array.isArray(l) ? l : []) {
      if (!s) continue;
      if (s.k === 'var' && !s.pub && s.name === n) {
        const b = best.v;
        if (
          !b ||
          (s.line <= line ? b.line > line || s.line > b.line : b.line > line && s.line < b.line)
        )
          best.v = s;
      }
      for (const q of [s.body, s.then, s.else]) varIn(q, n, line, best);
    }
    return best.v;
  };
  const undecl = (n, at) => {
    const line = at.line,
      JE = m => new JBError(m, line, mod.file),
      ast = mod.ast,
      runs = ast.filter(s => s.k === 'run');
    const below = l =>
      JE(`변수 '${n}' 은(는) 더 아래인 ${l}번째 줄에서 만들어 아직 쓸 수 없습니다 — 그 줄을 여기보다 위로 옮기세요`);
    const top = curFn && ast.includes(curFn) ? curFn : runK >= 0 ? runs[runK] : null;
    if (top) {
      const b = varIn(top.body, n, line, {});
      if (b && b.line <= line)
        return JE(
          `변수 '${n}' 은(는) ${b.line}번째 줄의 { } 안에서 만들어 그 { } 밖에서는 쓸 수 없습니다 — 밖에서도 쓰려면 그 { } 보다 앞에서 만드세요`,
        );
      if (b) return below(b.line);
    }
    const own = ast.find(s => s.k === 'var' && !s.pub && s.name === n && s.line > line);
    if (own) return below(own.line);
    for (const f of prog.badDecl || []) if (f.has(n)) return f.err; // 선언이 있는 파일의 오류를 보여 줌
    const b = varIn(ast, n, line, {});
    if (b)
      return JE(
        `변수 '${n}' 은(는) ${b.line}번째 줄의 다른 run{ } 이나 함수 안에서 만들어 여기서는 쓸 수 없습니다 — 함께 쓰려면 파일 맨 위 (run{ } 밖) 에서 만드세요`,
      );
    for (const m of prog.tasks ? prog.tasks.values() : []) {
      const o = m !== mod && m.ast.find(s => s.k === 'var' && !s.pub && s.name === n);
      if (o)
        return JE(
          `변수 '${n}' 은(는) 다른 파일 ${m.file} 의 ${o.line}번째 줄에서 만들어 그 파일에서만 쓸 수 있습니다 — 함께 쓰려면 두 파일 모두 var public 으로 선언하세요`,
        );
    }
    return null;
  };
  const capRO = (at, i) => {
    if (i && i.cap === 1)
      throw E(
        `바깥 변수 '${i.name}' 는 이 익명 함수에 값으로 복사되어 읽기만 합니다 — 바꾸려면 ref(${i.name}) 로 붙잡습니다 (예: func() int ref(${i.name}) { … })`,
        at,
      );
  };
  const capROroot = x => {
    let r = x;
    while (r && (r.k === 'field' || r.k === 'idx')) r = r.base;
    if (r && r.k === 'id') capRO(x, r.info);
  };
  const look = (n, sc) => {
    for (let i = sc.length - 1; i >= (LAM ? 1 : 0); i--) {
      const v = sc[i].get(n);
      if (v) return v;
    }
    if (LAM) {
      const c = lamCap(LAM, n);
      if (c) return c;
      const v = sc.length ? sc[0].get(n) : null;
      if (v) return v;
    } // 익명 함수 안: 매개변수 · 안쪽 → 바깥 (붙잡음) → 파일 변수
    const v = isLib && mod.parentId ? resolveVar(prog, mod.parentId, n) : null;
    const pv = v || prog.publics.get(n);
    if (pv) return pv; // 그다음 프로젝트 전체 public 변수
    if (mod.bound) {
      // 귀속된 파일: 부모 오브젝트의 변수
      const i = prog.parentVars.get(n);
      if (i && i.clash)
        throw new JBError(
          `부모 변수 '${n}' 의 형식이 파일마다 달라 정할 수 없습니다 (${i.file} · ${i.clash})`,
          curLine,
          mod.file,
        );
      if (i) {
        i.used = true;
        return i;
      }
    }
    return null;
  };
  let objCtx = false; // setObject · setObjPos · setObjScale 의 인자를 검사하는 중
  const isNum = t => t === 'int' || t === 'float' || t === 'bit';
  // 리스트 항목(any)은 실행할 때 형식을 확인 — 쓰이는 곳의 형식을 e.chk 에 적어 둠
  const isNumA = (e, t, w) => {
    if (t === 'any') {
      e.chk = w || 'float';
      return true;
    }
    return isNum(t);
  };
  const tyLitTy = (a, who) => {
    // 전송 형식 → [형식, dims]
    if (!a || a.k !== 'str' || !a.tyLit)
      throw E(
        `${who} 의 마지막 값은 형식입니다 (int · float · bit · string · matrix[행, 열] · list · compound)`,
        a || null,
      );
    a.tyOk = true;
    const v = a.v;
    if (v === 'double') return ['float', null];
    if (['int', 'float', 'bit', 'string', 'list', 'compound'].includes(v)) return [v, null];
    const m = /^matrix\[(\d+), (\d+)\]$/.exec(v);
    if (m) return ['matrix', [+m[1], +m[2]]];
    throw E(
      `${who} 로 보낼 수 있는 형식은 int · float · bit · string · matrix[행, 열] · list · compound 입니다 (받은 형식: ${v})`,
      a,
    );
  };
  const promoteF = e => {
    if (!e || !(e.ty === 'int' || (e.ty === 'float' && e.anyInt))) return;
    if (e.k === 'bin' && '+-*/%'.includes(e.op) && e.op.length === 1) {
      e.ty = 'float';
      promoteF(e.l);
      promoteF(e.r);
    } else if (e.k === 'un' && e.op === '-') {
      e.ty = 'float';
      promoteF(e.e);
    }
  }; // (0.10.2) float 자리의 정수 계산은 소수로 — 64 / 128 = 0.5
  // 정수끼리 나눈 값 (n / 2 = 4.5) 이 들어간 계산을 int 자리에: 소수 아래를 버림 — 안쪽 나눗셈은 소수 그대로
  const hasDiv = e =>
    !!e &&
    (e.k === 'bin'
      ? !!e.idv || hasDiv(e.l) || hasDiv(e.r)
      : e.k === 'un'
        ? hasDiv(e.e)
        : e.k === 'call' && !!e.math && e.args.some(hasDiv));
  const toInt = e => {
    if (!e || e.ty !== 'float' || !hasDiv(e)) return;
    if ((e.k === 'bin' && '+-*/%'.includes(e.op)) || (e.k === 'un' && e.op === '-') || (e.k === 'call' && e.math))
      e.trunc = true;
  };
  const fit = (e, t, to) => {
    if (to === 'float' && (t === 'int' || t === 'float')) promoteF(e);
    if (t === 'any') {
      if (to === 'matrix') return false;
      e.chk = to;
      return true;
    }
    if (to === 'int' && t === 'float' && e && e.anyInt) {
      toInt(e);
      return true;
    }
    return assignable(to, t);
  }; // 리스트 항목으로 계산한 값(l[1] - 1)은 int 에도 넣을 수 있음   // list · compound 도 실행할 때 확인
  let curFn = null; // 지금 검사 중인 함수 (return(값) 용)
  let runK = -1,
    runN = 0; // 지금 검사 중인 run 이 몇 번째인지
  const listOf = (n, sc) => {
    if (hget(mod.uses, n)) return null;
    const i = look(n, sc);
    return i && isL(i.ty) ? i : null;
  };
  // 리스트 명령의 값 검사 (add · insert · remove · clear)
  function listCall(c, lty, sc) {
    const ps = hget({ add: ['v'], insert: ['i', 'v'], remove: ['i'], clear: [] }, c.name);
    if (!ps) throw E(`리스트 명령어는 add, insert, remove, clear 입니다 (값: find, length) — 받은 이름: ${c.name}`, c);
    if (c.args.length !== ps.length)
      throw E(`'${c.name}' 은(는) 값 ${ps.length}개가 필요합니다 (받은 값: ${c.args.length}개)`, c);
    c.args.forEach((a, i) => {
      if (ps[i] === 'v' && lty === 'compound') compMark(a, sc); // party.add(["피카츄", 35]);
      const t = ex(a, sc);
      if (ps[i] === 'v') itemOk(a, t, lty === 'compound');
      else if (t === 'any') a.chk = 'int';
      else if (t === 'float' && a.anyInt) toInt(a);
      else if (t !== 'int' && t !== 'bit') throw E(`리스트 번호는 int 여야 합니다 (받은 형식: ${tyTxt(t, a)})`, a);
    });
    c.target = { mod: '@list', name: c.name };
  }
  // zz.items.find(값) · hero.bag.add(값): 앞의 식 (n.of) 이 리스트인지 → 그 형식
  function listExpr(n, sc) {
    const t = ex(n.of, sc);
    if (!isL(t) || (n.of.k !== 'member' && n.of.k !== 'field'))
      throw E(`'.${n.name}(...)' 은(는) 리스트 · compound 에만 씁니다 (받은 형식: ${tyTxt(t, n.of)})`, n);
    return t;
  }
  const lnode = (name, info, line) => ({ k: 'id', name, info, line, file: mod.file, ty: info.ty });
  // 식 안에서 부르는 사용자 함수 (lib.함수(...) · 라이브러리 안에서는 함수(...))
  // .jb 의 func — 이 파일 → jaw.extends 부모 → … 차례로 (내 것이 먼저)
  const taskFunc = (m, n) => {
    for (let k = 0; m && k < 64; m = m.ext ? prog.tasks.get(m.ext) : null, k++) {
      const f = m.funcs && m.funcs.get(n);
      if (f) return { mod: m.name, def: f, task: true, file: m.file };
    }
    return null;
  };
  const sigEq = (a, b) =>
    a.params.length === b.params.length &&
    a.retTy === b.retTy &&
    (a.retTy !== 'matrix' || (a.retDims[0] === b.retDims[0] && a.retDims[1] === b.retDims[1])) &&
    a.params.every(
      (x, i) =>
        x.ty === b.params[i].ty &&
        (x.ty !== 'matrix' || (x.dims[0] === b.params[i].dims[0] && x.dims[1] === b.params[i].dims[1])),
    );
  // 오브젝트의 메서드 — hero.iceTea() 는 hero 에 귀속된 파일들 (없으면 귀속된 모든 파일 · 복제 · 실행 중 귀속), <태그>.iceTea() 는 귀속된 모든 파일 — 같은 이름은 형식이 같아야 함 (실행기 check.c 와 같은 문구)
  function methodFn(c) {
    const b = c.tagCall ? null : prog.belongs.get(c.lib);
    let first = null;
    for (const m of prog.tasks.values()) {
      if (b ? !b.includes(m.file) : !m.bound) continue;
      const f = taskFunc(m, c.name);
      if (!f) continue;
      if (!first) {
        first = f;
        continue;
      }
      if (f.def !== first.def && !sigEq(f.def, first.def))
        throw E(
          `메서드 '${c.name}' 의 형식이 파일마다 다릅니다 (${first.file}:${first.def.line} 와 ${f.file}:${f.def.line}) — 같은 이름으로 부르려면 매개변수 · 돌려주는 형식을 같게 씁니다`,
          c,
        );
    }
    return first;
  }
  const methErr = c =>
    c.tagCall
      ? E(
          `태그 '${c.lib}' 로 부를 메서드 '${c.name}' 이(가) 귀속된 파일 어디에도 없습니다 (귀속된 .jb 파일에 func ${c.name}(…){ } 를 씁니다)`,
          c,
        )
      : E(
          `'${c.lib}' 은(는) 라이브러리 별칭이 아니고, 함수 '${c.name}' 이(가) 있는 오브젝트 (귀속된 파일) 도 아닙니다 — 라이브러리면 파일 위쪽에 'Use 라이브러리id call ${c.lib};' · 오브젝트의 메서드면 그 오브젝트에 귀속된 .jb 파일에 func ${c.name}(…){ } 를 씁니다`,
          c,
        );
  function userFn(c) {
    if (c.lib === null) return isLib ? resolveFunc(prog, mod.name, c.name) : taskFunc(mod, c.name);
    const al = hget(mod.uses, c.lib);
    /*DEV-START*/ if (al && al.startsWith('@ext:')) return null; /*DEV-END*/
    if (
      !al ||
      al === 'jawbreaker' ||
      al === ZER_ID ||
      al === STORE_ID ||
      al === PJ_ID ||
      al === DIS_ID ||
      al === OJE_ID ||
      al === COL_ID ||
      al === CAN_ID ||
      al === MAG_ID ||
      al === SND_ID ||
      al === CAM_ID ||
      al === YUN_ID ||
      al === BOX_ID ||
      al === WAK_ID ||
      al === FLW_ID ||
      al === SFK_ID
    )
      return null;
    return resolveFunc(prog, al, c.name);
  }
  // (0.10.1) 함수 값: 이름 있는 func 만 (이 파일 · jaw.extends 부모 · 라이브러리면 부모 라이브러리까지) — 실행기 check.c 와 같은 문구
  const fnByName = n => (isLib ? resolveFunc(prog, mod.name, n) : taskFunc(mod, n));
  const fnRefNode = (e, f) => {
    e.k = 'fnref';
    e.fdef = f.def;
    e.fmod = f.mod;
    e.flib = !f.task;
    return (e.ty = defSig(f.def));
  };
  const fnClash = (at, n, ty) => {
    const d = isFn(ty) && fnByName(n);
    if (d)
      throw E(
        `함수 형식 변수 '${n}' 은(는) 함수 '${n}' (${d.def.file}:${d.def.line}) 와 이름이 같습니다 — ${n}(…) 가 무엇을 부르는지 헷갈려서 다른 이름을 씁니다`,
        at,
      );
  };
  const noFn = (a, t, where) => {
    if (!tyHasFn(t)) return;
    if (isFn(t))
      throw E(
        `함수 값은 ${where} 에 넣을 수 없습니다 — 함수는 데이터가 아니라 코드를 가리키는 값이라 저장 · 전송 · 변환하지 않습니다`,
        a,
      );
    throw E(
      `함수 필드가 있는 타입 ${t} 은(는) ${where} 에 넣을 수 없습니다 — 함수는 데이터가 아니라 코드를 가리키는 값이라 저장 · 전송 · 변환하지 않습니다`,
      a,
    );
  };
  function fnvArgs(c, ft, sc) {
    // 함수 형식 변수로 부를 때의 값: 서명의 형식대로
    const S = fnSig(ft);
    if (c.args.length !== S.pt.length)
      throw E(`'${c.name}' (${ft}) 은(는) 값 ${S.pt.length}개가 필요합니다 (받은 값: ${c.args.length}개)`, c);
    c.args.forEach((a, i) => {
      const pt = S.pt[i];
      if (isL(pt) && a.k === 'mat') {
        a.asList = true;
        a.comp = pt === 'compound';
      }
      const t = ex(a, sc);
      if (pt === 'data') noFn(a, t, 'data');
      if (pt === 'data' || t === 'data') return;
      if (pt === 'matrix') {
        needMat(a, t, S.pd[i], `'${c.name}' 의 ${i + 1}번째 값`);
        return;
      }
      if (!fit(a, t, pt))
        throw E(`'${c.name}' 의 ${i + 1}번째 값은 ${pt} 형식이어야 합니다 (받은 형식: ${tyTxt(t, a)})`, a);
    });
  }
  const fnVar = (c, sc) => {
    if (c.lib !== null) return null;
    const v = look(c.name, sc);
    return v && isFn(v.ty) ? v : null;
  };
  function fnFieldCall(c, sc) {
    // b.onClick(…) — 타입 값의 함수 필드는 먼저 변수에 받음
    if (c.lib === null || hget(mod.uses, c.lib)) return;
    const v = look(c.lib, sc);
    if (!v || !isRec(v.ty)) return;
    const f = RECS.get(v.ty).f.find(x => x.name === c.name);
    if (f && isFn(f.ty))
      throw E(
        `함수 필드 '${c.lib}.${c.name}' 은(는) 먼저 변수에 받아서 부릅니다 — var ${f.ty} call f = ${c.lib}.${c.name}; f(…);`,
        c,
      );
    throw E(
      `'${c.lib}' 은(는) ${v.ty} 값이라 '.${c.name}(…)' 로 부를 수 없습니다 (타입 값의 필드는 ${c.lib}.${c.name} 로 읽음)`,
      c,
    );
  }
  function fnArgs(c, def, sc) {
    if (c.args.length !== def.params.length)
      throw E(`'${c.name}' 은(는) 값 ${def.params.length}개가 필요합니다 (받은 값: ${c.args.length}개)`, c);
    c.args.forEach((a, i) => {
      const pp = def.params[i],
        pt = pp.ty;
      if (isL(pt) && a.k === 'mat') {
        a.asList = true;
        a.comp = pt === 'compound';
      } // [ … ] 를 바로 넘김
      const t = ex(a, sc);
      if (pt === 'data') noFn(a, t, 'data');
      if (pt === 'matrix') {
        needMat(a, t, pp.dims, `'${c.name}' 의 ${i + 1}번째 값`);
        return;
      }
      if (!fit(a, t, pt))
        throw E(`'${c.name}' 의 ${i + 1}번째 값은 ${pt} 형식이어야 합니다 (받은 형식: ${tyTxt(t, a)})`, a);
    });
  }
  // compound 안의 [ … ]: 문자열 · 리스트 · compound · 행렬 변수 · 빈 [] 을 품으면 compound (숫자만이면 그대로 행렬 — [x, y] 위치 등)
  const strish = (y, sc) => {
    if (y.k === 'str') return true;
    if (y.k === 'bin' && y.op === '+') return strish(y.l, sc) || strish(y.r, sc);
    if (y.k === 'mat') return wantComp(y, sc);
    if (y.k === 'id') {
      const i = look(y.name, sc);
      return !!i && ['string', 'list', 'compound', 'matrix'].includes(i.ty);
    }
    if (y.k === 'call') return !!(hget(STRF, y.name) && hget(STRF, y.name).r === 'string');
    return false;
  };
  const wantComp = (x, sc) => x.k === 'mat' && (x.empty || (x.rows.length === 1 && x.rows[0].some(y => strish(y, sc))));
  const compMark = (x, sc) => {
    if (wantComp(x, sc)) {
      x.asList = true;
      x.comp = true;
    } else if (x.k === 'mat' && x.rows.length === 1 && !x.empty) x.dynMat = true;
  }; // dynMat: 실행할 때 항목이 모두 숫자면 행렬 · 아니면 compound
  // 리스트 항목: 숫자 · 문자열만 (compound 는 무엇이든). 다른 항목(any)은 실행할 때 확인
  // data.이름.… 의 이름: 선언된 data 변수 · 번호 인자: int
  const dataVar = (e, sc) => {
    const i = look(e.name, sc);
    if (!i) throw undecl(e.name, e) || E(`변수 '${e.name}' 이(가) 선언되지 않았습니다 (var data call ${e.name}; 로 먼저 만드세요)`, e);
    if (i.ty !== 'data')
      throw E(`getPart · setPart 는 data 변수에만 쓸 수 있습니다 ('${e.name}' 은(는) ${tyTxt(i.ty, i)})`, e);
    e.info = i;
    return i;
  };
  const idxInt = (a, t, nm, i) => {
    if (t === 'any') {
      a.chk = 'int';
      return;
    }
    if (t === 'int' || t === 'bit' || (t === 'float' && a.anyInt)) {
      toInt(a);
      return;
    }
    throw E(`'${nm}' 의 ${i + 1}번째 값은 바이트 번호 (int) 입니다 (받은 형식: ${tyTxt(t, a)})`, a);
  };
  const itemOk = (a, t, comp) => {
    if (t === 'data') throw E('data 는 리스트 · compound 에 넣을 수 없습니다 — 다른 형식으로 바꿔서 넣으세요', a);
    noFn(a, t, '리스트 · compound');
    if (comp) return;
    if (t === 'any') {
      a.chk = 'scalar';
      return;
    }
    if (t === 'matrix' || isL(t) || isRec(t))
      throw E(
        `리스트 항목에는 숫자나 문자열만 넣을 수 있습니다 (받은 형식: ${tyTxt(t, a)}) — 행렬 · 리스트까지 넣으려면 compound 를 쓰세요`,
        a,
      );
  };
  const tyTxt = (t, e) => (t === 'matrix' && e && e.dims ? dimsTxt(e.dims) : t);
  const sameDims = (a, b) => a && b && a[0] === b[0] && a[1] === b[1];
  function needMat(e, t, dims, what) {
    if (t === 'any') {
      e.chk = 'matrix';
      e.chkDims = dims;
      e.dims = dims;
      return;
    } // compound 항목: 실행할 때 행렬 · 크기 확인
    if (t !== 'matrix' || !sameDims(e.dims, dims))
      throw E(`${what} 에는 ${dimsTxt(dims)} 행렬이 필요합니다 (받은 값: ${tyTxt(t, e)})`, e);
  }
  function idxCheck(e, sc, dims) {
    [
      [e.i, dims && dims[0], '행'],
      [e.j, dims && dims[1], '열'],
    ].forEach(([x, n, w]) => {
      const t = ex(x, sc);
      if (t === 'any') {
        x.chk = 'int';
        return;
      }
      if (t === 'float' && x.anyInt) return toInt(x); // selectedBox[1] - 1 처럼 리스트 항목으로 계산한 번호
      if (t !== 'int' && t !== 'bit') throw E(`행렬의 ${w} 번호는 int 여야 합니다 (받은 형식: ${t})`, x);
      if (n && x.k === 'num' && (x.v < 1 || x.v > n))
        throw E(`행렬의 ${w} 번호 ${x.v} 이(가) 범위(1~${n})를 벗어났습니다`, x);
    });
  }
  function colorCheck(a, t, what) {
    if (t === 'any') {
      a.chk = 'string';
      return;
    }
    if (t !== 'string' && t !== 'int' && t !== 'bit')
      throw E(`${what} 은(는) 헥스코드여야 합니다 (예: "#ff8800" 또는 114514)`, a);
    if (a.k === 'str' && !HEX_RE.test(a.v))
      throw E(`색은 헥스코드여야 합니다 (예: "#1e90ff", "#fff") — 받은 값: "${a.v}"`, a);
    if (a.k === 'num' && !/^(\d{3}|\d{6})$/.test(a.raw != null ? a.raw : String(a.v)))
      throw E(`숫자로 쓴 색은 3자리나 6자리여야 합니다 (예: 114514 → #114514) — 받은 값: ${a.v}`, a);
  }
  const aliasErr = (name, n) =>
    E(`'${name}' 은(는) 라이브러리 별칭이 아닙니다 (파일 위쪽에 'Use 라이브러리id call ${name}' 이 필요합니다)`, n);

  function ex(e, sc) {
    switch (e.k) {
      case 'num':
        if (!e.isFloat && e.v > 2147483647) throw E('int 범위(최대 2147483647)를 넘는 숫자입니다', e);
        return (e.ty = e.isFloat ? 'float' : 'int');
      case 'str':
        if (e.tyLit && !e.tyOk)
          throw E(
            `형식 '${e.v}' 은(는) 값 자리에 쓸 수 없습니다 — jaw.transmittToOther("id", 값, 형식) · jaw.TmCn("id", 형식) 의 마지막 값에만 씁니다`,
            e,
          );
        return (e.ty = 'string');
      case 'bool':
        return (e.ty = 'bit');
      case 'id': {
        curLine = e.line;
        const i = look(e.name, sc);
        if (!i) {
          const f = fnByName(e.name);
          if (f) return fnRefNode(e, f);
        } // (0.10.1) 함수 이름 = 함수 값
        if (!i && !hget(mod.uses, e.name)) {
          const u = undecl(e.name, e);
          if (u) throw u;
        }
        if (!i)
          throw E(
            hget(mod.uses, e.name)
              ? `'${e.name}' 은(는) 라이브러리 별칭입니다 — '${e.name}.명령어' 형태로 쓰세요`
              : `변수 '${e.name}' 이(가) 선언되지 않았습니다 (var 형식 call ${e.name}; 으로 먼저 만드세요)`,
            e,
          );
        e.info = i;
        e.dims = i.dims;
        return (e.ty = i.ty);
      }
      case 'mat': {
        if (!e.asList && !e.empty && wantComp(e, sc)) {
          e.asList = true;
          e.comp = true;
        } // 글자 · 목록이 섞인 [ ] 는 어디서나 compound
        if (e.asList) {
          // var list call x = [1, "a", 3];
          if (e.rows.length !== 1) throw E("리스트는 [a, b, c] 처럼 한 줄로 씁니다 ('|' 는 쓸 수 없음)", e);
          for (const x of e.rows[0]) {
            if (e.comp) compMark(x, sc);
            itemOk(x, ex(x, sc), e.comp);
          }
          return (e.ty = e.comp ? 'compound' : 'list');
        }
        if (e.empty) throw E('빈 행렬은 쓸 수 없습니다', e);
        if (e.rows.length === 1) {
          // 숫자가 아닌 항목이 하나라도 있으면 compound
          const ts = e.rows[0].map(x => ex(x, sc));
          if (ts.some(t => t !== 'any' && !isNum(t))) {
            e.asList = true;
            e.comp = true;
            e.rows[0].forEach((x, i) => itemOk(x, ts[i], true));
            return (e.ty = 'compound');
          }
          if (!ts.includes('any')) e.dynMat = false;
          if (!e.dynMat) e.rows[0].forEach((x, i) => isNumA(x, ts[i]));
        } else
          for (const row of e.rows)
            for (const x of row) {
              const t = ex(x, sc);
              if (!isNumA(x, t)) throw E(`행렬에는 숫자(float)만 넣을 수 있습니다 (받은 형식: ${tyTxt(t, x)})`, x);
            }
        e.dims = [e.rows.length, e.rows[0].length];
        return (e.ty = 'matrix');
      }
      case 'idx': {
        const t = ex(e.base, sc);
        if (t === 'any' && e.j !== null) {
          idxCheck(e, sc, null);
          e.anyBase = true;
          return (e.ty = 'float');
        } // c[2][1, 2] — 실행할 때 행렬인지 확인
        if (isL(t) || t === 'any') {
          if (e.j !== null) throw E('리스트 항목은 [번호] 하나로 씁니다 (예: list[2])', e);
          if (t === 'any') e.anyBase = true; // c[3][1] — 실행할 때 리스트 · compound 인지 확인
          const it = ex(e.i, sc);
          if (it === 'string' && (t === 'compound' || t === 'any')) {
            e.strKey = true;
            return (e.ty = 'any');
          } // c["이름"] — [이름, 값] 짝
          if (it === 'string') throw E('이름으로 꺼내기 ("이름") 는 compound 에만 씁니다 — list 는 [번호]', e.i);
          if (it === 'any') e.i.chk = 'int';
          else if (it === 'float' && e.i.anyInt) toInt(e.i);
          else if (it !== 'int' && it !== 'bit')
            throw E(`리스트 번호는 int 여야 합니다 (받은 형식: ${tyTxt(it, e.i)})`, e.i);
          return (e.ty = 'any');
        }
        if (t !== 'matrix') throw E(`[행, 열] 은 행렬에만 쓸 수 있습니다 (받은 형식: ${t})`, e);
        if (e.j === null) throw E('행렬 성분은 [행, 열] 두 번호로 씁니다 (예: m[1, 2])', e);
        idxCheck(e, sc, e.base.dims);
        return (e.ty = 'float');
      }
      case 'objprop':
        if (e.colLib !== undefined) {
          // col.obj.id.isCollided
          const al = hget(mod.uses, e.colLib);
          if (!al) throw aliasErr(e.colLib, e);
          if (e.key === 'anifr') {
            if (al !== MAG_ID)
              throw E(`'${e.colLib}.obj.….${e.prop}' 는 Magellan 라이브러리 값입니다 ('${e.colLib}' 은(는) ${al})`, e);
          } else if (/^rot/.test(e.key)) {
            if (al !== BOX_ID)
              throw E(`'${e.colLib}.obj.….${e.prop}' 는 jook 라이브러리 값입니다 ('${e.colLib}' 은(는) ${al})`, e);
          } else if (WAK_KEYS.has(e.key)) {
            if (al !== WAK_ID)
              throw E(
                `'${e.colLib}.obj.….${e.prop}' 는 wakppuBall 라이브러리 값입니다 ('${e.colLib}' 은(는) ${al})`,
                e,
              );
          } else if (al !== COL_ID && al !== BOX_ID)
            throw E(
              `'${e.colLib}.obj.….${e.prop}' 는 colliders · jook 라이브러리 값입니다 ('${e.colLib}' 은(는) ${al})`,
              e,
            );
        }
        if (e.id === null && !mod.bound)
          throw E(
            `obj.${e.prop} 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 obj.id.${e.prop})`,
            e,
          );
        if (STR_KEYS.has(e.key)) return (e.ty = 'string');
        if (e.key === 'istrig' || e.key === 'iscol' || e.key === 'wsq' || e.key === 'wsb' || e.key === 'wdf')
          return (e.ty = 'bit');
        if (e.key === 'anifr' || e.key === 'wpc') return (e.ty = 'int');
        if (e.key === 'zpos' || e.key === 'zscale' || e.key === 'zvel' || e.key === 'angle' || /^rot/.test(e.key))
          return (e.ty = 'float'); // obJector 의 3D 모델 · 돌아간 각도 (읽기 전용)
        e.dims = [1, 2];
        return (e.ty = 'matrix');
      case 'objkeep':
        if (!objCtx && !mod.bound)
          throw E(
            `obj.${e.name} 은(는) dis.setObjPos / setObjScale / setObject / col.setVelocity 의 값 안이나, dis.BelongObj 로 오브젝트에 귀속된 파일에서만 쓸 수 있습니다`,
            e,
          );
        return (e.ty = 'float');
      case 'objvar': {
        // obj.id.변수 — dis.BelongObj 로 그 오브젝트에 귀속된 파일의 최상위 변수
        const vm = prog.objVars.get(e.id);
        let i = vm && vm.get(e.name);
        if (!i && !vm) {
          const pv = prog.parentVars.get(e.name); // 귀속 선언이 없는 id (dis.cloneObj 로 만든 것 · 실행 중 귀속) — 귀속된 파일들의 같은 이름 변수 (형식이 하나일 때)
          if (pv && pv.clash)
            throw E(
              `귀속된 파일들에서 변수 '${e.name}' 의 형식이 서로 달라 오브젝트 '${e.id}' 의 것을 정할 수 없습니다 — 그 오브젝트에 귀속 선언 (dis.BelongObj("${e.id}")) 이 있는 파일을 씁니다`,
              e,
            );
          i = pv;
        }
        if (!i)
          throw E(
            vm
              ? `오브젝트 '${e.id}' 에 귀속된 파일에 변수 '${e.name}' 이(가) 없습니다 (있는 변수: ${[...vm.keys()].join(', ') || '없음'})`
              : `'${e.name}' 은(는) 오브젝트 속성이 아닙니다 (Position, Scale, Velocity, Color, Text, Xpos, Ypos, Xscale, Yscale, Xvel, Yvel, IsTrigged, TriggedId) — 귀속된 파일의 변수라면 dis.BelongObj 로 '${e.id}' 에 파일을 귀속시키세요`,
            e,
          );
        e.info = i;
        e.dims = i.dims;
        return (e.ty = i.ty);
      }
      case 'caninp': {
        const al = hget(mod.uses, e.lib);
        if (!al) throw aliasErr(e.lib, e);
        if (al !== CAN_ID)
          throw E(`'${e.lib}.input.….${e.prop}' 는 Canvas 라이브러리 값입니다 ('${e.lib}' 은(는) ${al})`, e);
        if (!usesDisp(mod))
          throw E(`Canvas 는 DisPlayer 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 도 필요합니다`, e);
        return (e.ty = e.prop === 'done' ? 'bit' : 'string');
      }
      case 'canobj': {
        const al = hget(mod.uses, e.lib);
        if (!al) throw aliasErr(e.lib, e);
        if (al !== CAN_ID)
          throw E(`'${e.lib}.obj.….isMouseTouched' 는 Canvas 라이브러리 값입니다 ('${e.lib}' 은(는) ${al})`, e);
        if (!usesDisp(mod))
          throw E(`Canvas 는 DisPlayer 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 도 필요합니다`, e);
        if (e.id === null && !mod.bound)
          throw E(
            `${e.lib}.obj.isMouseTouched 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 ${e.lib}.obj.id.isMouseTouched)`,
            e,
          );
        return (e.ty = 'bit');
      }
      case 'dpart': {
        // data.이름.getPart(시작, 끝) → data (0 부터 · 끝은 빠짐)
        dataVar(e, sc);
        if (e.args.length !== 2) throw E(`'getPart' 은(는) 값 2개가 필요합니다 (받은 값: ${e.args.length}개)`, e);
        e.args.forEach((a, i) => idxInt(a, ex(a, sc), 'getPart', i));
        return (e.ty = 'data');
      }
      case 'member': {
        if (!hget(mod.uses, e.lib)) {
          // (0.10.1) 변수.필드 — 그 변수가 Type 으로 만든 값이면
          const vi = look(e.lib, sc);
          if (vi && isRec(vi.ty)) {
            const b = { k: 'id', line: e.line, file: e.file, name: e.lib };
            e.k = 'field';
            e.base = b;
            delete e.lib;
            return ex(e, sc);
          }
          if (vi && !isL(vi.ty) && !DBG_IDS.has(e.lib))
            throw E(
              `'${e.lib}.${e.name}' — '.필드' 는 Type 으로 만든 값에만 씁니다 ('${e.lib}' 은(는) ${tyTxt(vi.ty, null)})`,
              e,
            );
        }
        const li = listOf(e.lib, sc);
        if (li) {
          // 리스트.length
          if (e.name !== 'length')
            throw E(
              `리스트 '${e.lib}' 에서 읽을 수 있는 값은 ${e.lib}.length (항목 개수) 와 ${e.lib}.find(값) 입니다`,
              e,
            );
          e.lnode = lnode(e.lib, li, e.line);
          return (e.ty = 'int');
        }
        const al = hget(mod.uses, e.lib);
        if (!al && DBG_IDS.has(e.lib)) {
          // jaw.deBug(…) save as ("id") 의 값
          const T = { bugOn: 'bit', bugMsg: 'string', bugLine: 'int', bugFile: 'string', running: 'bit' };
          if (!Object.hasOwn(T, e.name))
            throw E(
              `디버그 '${e.lib}' 의 값은 ${e.lib}.bugOn · bugMsg · bugLine · bugFile · running 입니다 (받은 이름: ${e.name})`,
              e,
            );
          e.mod = '@dbg';
          return (e.ty = T[e.name]);
        }
        if (!al && !look(e.lib, sc)) {
          const f = methodFn(e);
          if (f) {
            fnRefNode(e, f);
            e.fobj = e.lib;
            return e.ty;
          }
        } // (0.10.1) hero.heal = 오브젝트의 메서드 값
        if (!al) throw aliasErr(e.lib, e);
        if (al === BOX_ID && e.name === 'isColRotEnabled') {
          e.mod = BOX_ID;
          return (e.ty = 'bit');
        }
        if (al === PJ_ID) {
          // (0.10.0a) pj.viewingX · viewingY — 지금 보는 자리 (처음 0, 0 · 한 화면 = 1)
          if (e.name === 'pcdX' || e.name === 'pcdY') {
            e.mod = PJ_ID;
            return (e.ty = 'int');
          } // 페이지 좌표 (정수 px · 페이지 맨 위 · 왼쪽 = 0)
          if (e.name !== 'viewingX' && e.name !== 'viewingY')
            throw E(
              `PageJaw 에 값 '${e.name}' 이(가) 없습니다 (사용 가능: viewingX, viewingY, pcdX, pcdY · 단추는 ${e.lib}.isClicked("id"))`,
              e,
            );
          e.mod = PJ_ID;
          return (e.ty = 'float');
        } // jook 회전 물리가 켜졌는지
        if (al === 'jawbreaker') {
          // jaw.nowYear … (지금 시각)
          if (!JAW_VARS.has(e.name))
            throw E(
              `jawbreaker 에 값 '${e.name}' 이(가) 없습니다 (사용 가능: ${[...JAW_VARS.keys()].join(', ')} · 명령어는 ${e.lib}.${e.name}(...) 로 호출)`,
              e,
            );
          e.mod = 'jawbreaker';
          return (e.ty = JAW_VARS.get(e.name));
        }
        if (al === COL_ID)
          throw E(`colliders 라이브러리에는 변수가 없습니다 (명령어는 ${e.lib}.${e.name}(...) 로 호출)`, e);
        if (al === MAG_ID)
          throw E(`Magellan 라이브러리에는 변수가 없습니다 (명령어는 ${e.lib}.${e.name}(...) 로 호출)`, e);
        if (al === CAN_ID) {
          if (!usesDisp(mod))
            throw E(`Canvas 는 DisPlayer 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 도 필요합니다`, e);
          if (!CAN_VARS.has(e.name))
            throw E(`Canvas 에 변수 '${e.name}' 이(가) 없습니다 (사용 가능: ${[...CAN_VARS.keys()].join(', ')})`, e);
          e.mod = CAN_ID;
          return (e.ty = CAN_VARS.get(e.name));
        }
        if (al === DIS_ID || al === OJE_ID) {
          if (!DIS_VARS.has(e.name))
            throw E(`DisPlayer 에 변수 '${e.name}' 이(가) 없습니다 (사용 가능: ${[...DIS_VARS].join(', ')})`, e);
          e.mod = DIS_ID;
          return (e.ty = e.name === 'idWidthmode' ? 'bit' : 'int');
        }
        /*DEV-START*/ if (al.startsWith('@ext:')) {
          const xl = prog.exts.get(al.slice(5)),
            vt = xl.vals[e.name];
          if (!vt)
            throw E(
              `라이브러리 '${xl.id}' 에 값 '${e.name}' 이(가) 없습니다 (사용 가능: ${Object.keys(xl.vals).join(', ')})`,
              e,
            );
          e.mod = '@ext';
          e.ext = xl.id;
          return (e.ty = vt);
        } /*DEV-END*/
        const i = resolveVar(prog, al, e.name);
        if (!i) {
          const f = resolveFunc(prog, al, e.name);
          if (f) return fnRefNode(e, f);
        } // (0.10.1) g.add = 라이브러리 함수 값
        if (!i) throw E(`라이브러리 '${al}' (부모 포함) 에 변수 '${e.name}' 이(가) 없습니다`, e);
        e.mod = i.mod;
        e.info = i;
        e.dims = i.dims;
        return (e.ty = i.ty);
      }
      case 'fnref':
        return e.ty; // (0.10.1) 함수 값 (다시 검사할 때)
      case 'lambda': {
        // (0.10.1) 익명 함수: 매개변수 + 파일 변수만 보고 검사 → 함수 값 — 실행기 check.c 의 lambdaCheck 와 같음
        const f = e.fn;
        if (f.retTy) tyOk(mod.file, f.line, f.retTy);
        for (const q of f.params) tyOk(mod.file, f.line, q.ty);
        recWalk(f.body, mod.file);
        const fs = new Map();
        for (const q of f.params) {
          if (fs.has(q.name)) throw E(`매개변수 '${q.name}' 이(가) 중복되었습니다`, e);
          fnClash(e, q.name, q.ty);
          q.info = { name: q.name, ty: q.ty, kind: 'local', mod: mod.name, param: true, dims: q.dims };
          fs.set(q.name, q.info);
        }
        const pFn = curFn,
          pRun = runK,
          pObj = objCtx,
          pL = LAM;
        f.caps = [];
        if (!f.refN) f.refN = [];
        const L = { f, outer: sc.slice(1), caps: new Map(), parent: LAM };
        LAM = L;
        curLine = f.line;
        try {
          for (const r of f.refN) {
            // ref(이름): 바깥 (run · 함수) 의 변수여야 함
            if (fs.has(r)) throw E(`ref(${r}): 매개변수는 ref 로 붙잡지 않습니다`, e);
            if (!lamCap(L, r)) {
              if (sc.length && sc[0].get(r))
                throw E(`ref(${r}): 파일 변수 (맨 위 var) 는 원래 함께 씀 — ref 가 필요 없습니다`, e);
              throw E(`ref(${r}): 바깥 (run · 함수) 에 그런 변수가 없습니다`, e);
            }
          }
          curFn = f;
          runK = -1;
          objCtx = false;
          body(f.body, [sc[0], fs], []);
        } finally {
          LAM = pL;
          curFn = pFn;
          runK = pRun;
          objCtx = pObj;
        }
        return fnRefNode(e, { mod: mod.name, def: f, task: !isLib });
      }
      case 'field': {
        // (0.10.1) 값.필드
        curLine = e.line;
        const t = ex(e.base, sc);
        if (t === 'any')
          throw E(
            `'.${e.name}' — 리스트 · compound 항목의 타입은 실행해야 알 수 있습니다 — 먼저 'var 타입이름 call x = 항목;' 으로 받고 x.${e.name} 를 씁니다`,
            e,
          );
        if (isL(t) && (e.base.k === 'member' || e.base.k === 'field')) {
          // zz.items.length · hero.bag.length
          if (e.name !== 'length')
            throw E(
              `리스트에서 읽을 수 있는 값은 .length (항목 개수) 와 .find(값) 입니다 (받은 값: .${e.name})`,
              e,
            );
          e.k = 'member';
          e.lnode = e.base;
          delete e.base;
          return (e.ty = 'int');
        }
        if (!isRec(t))
          throw E(`'.${e.name}' 은(는) Type 으로 만든 값의 필드에만 씁니다 (받은 형식: ${tyTxt(t, e.base)})`, e);
        const R = RECS.get(t),
          k = R.f.findIndex(f => f.name === e.name);
        if (k < 0)
          throw E(`타입 ${R.name} 에는 필드 '${e.name}' 이(가) 없습니다 (필드: ${R.f.map(f => f.name).join(', ')})`, e);
        const f = R.f[k];
        e.fld = k;
        if (f.dims) e.dims = f.dims;
        return (e.ty = f.ty);
      }
      case 'call': {
        {
          const fv = fnVar(e, sc);
          if (fv) {
            // (0.10.1) 함수 형식 변수로 부르기 — f(3)
            const S = fnSig(fv.ty);
            if (!S.ret)
              throw E(
                `'${e.name}' 은(는) 값을 돌려주지 않는 함수 (${fv.ty}) 라 식 안에서 쓸 수 없습니다 — 문장으로 ${e.name}(…); 처럼 부릅니다`,
                e,
              );
            fnvArgs(e, fv.ty, sc);
            e.fnv = true;
            e.info = fv;
            e.target = { mod: '@fnv', name: e.name };
            if (S.ret === 'matrix') e.dims = S.rd;
            return (e.ty = S.ret);
          }
          fnFieldCall(e, sc);
        }
        if (e.lib === null && isRec(e.name)) {
          // (0.10.1) 타입이름(필드 값, …) — 앞에서부터 · 빠진 필드는 기본값 · 타입이름(compound) = 이름으로
          const R = RECS.get(e.name);
          e.recCtor = e.name;
          if (e.args.length > R.f.length)
            throw E(`타입 ${R.name} 의 필드는 ${R.f.length}개입니다 (받은 값: ${e.args.length}개)`, e);
          if (e.args.length === 1 && R.f.length && !isL(R.f[0].ty) && e.args[0].k !== 'mat') {
            const t = ex(e.args[0], sc);
            if (t === 'compound' || t === 'any') {
              e.strKey = true;
              return (e.ty = e.name);
            } // compound 의 [이름, 값] 짝 (fromJson · Store) → 이름으로
          }
          e.args.forEach((a, q) => {
            const f = R.f[q];
            if (isL(f.ty) && a.k === 'mat') {
              a.asList = true;
              a.comp = f.ty === 'compound';
            }
            const t = ex(a, sc);
            if (f.ty === 'data' || t === 'data') throw E('타입의 필드에는 data 를 쓸 수 없습니다', a);
            const w = `${R.name} 의 필드 ${f.name}`;
            if (f.ty === 'matrix') needMat(a, t, f.dims, w);
            else if (!fit(a, t, f.ty)) throw E(`${w} 은(는) ${f.ty} 형식입니다 (받은 형식: ${tyTxt(t, a)})`, a);
          });
          return (e.ty = e.name);
        }
        if (e.of) {
          // zz.items.find(값)
          const lt = listExpr(e, sc);
          if (e.name !== 'find')
            throw E(
              `'.${e.name}(...)' 은(는) 값을 돌려주지 않습니다 — 식 안에서는 .find(값) 과 .length 를 씁니다`,
              e,
            );
          if (e.args.length !== 1) throw E(`'find' 은(는) 값 1개가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          const ft = ex(e.args[0], sc);
          if (ft !== 'any') itemOk(e.args[0], ft, lt === 'compound');
          e.lnode = e.of;
          e.of = null;
          e.lfind = true;
          return (e.ty = 'int');
        }
        const fm = hget(MATH, e.name);
        const li = e.lib !== null ? listOf(e.lib, sc) : null;
        if (li) {
          // 리스트.find(값) → 처음 나오는 번호 (없으면 0)
          if (e.name !== 'find')
            throw E(
              `'${e.lib}.${e.name}(...)' 은(는) 값을 돌려주지 않습니다 — 식 안에서는 ${e.lib}.find(값) 과 ${e.lib}.length 를 씁니다`,
              e,
            );
          if (e.args.length !== 1) throw E(`'find' 은(는) 값 1개가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          const ft = ex(e.args[0], sc);
          if (ft !== 'any') itemOk(e.args[0], ft, li.ty === 'compound');
          e.lnode = lnode(e.lib, li, e.line);
          e.lfind = true;
          return (e.ty = 'int');
        }
        if (e.lib !== null && hget(mod.uses, e.lib) === CAN_ID && e.name === 'isKeyInput')
          throw E(
            `isKeyInput 은 jawbreaker 로 옮겼습니다 — jaw.isKeyInput("키") 로 쓰세요 (Use jawbreaker call jaw;)`,
            e,
          );
        const uf = userFn(e);
        if (e.name === 'isKeyInput' && (e.lib === null ? !uf : hget(mod.uses, e.lib) === 'jawbreaker')) {
          // jaw.isKeyInput("키") → 눌려 있으면 1
          if (e.args.length !== 1) throw E(`'isKeyInput' 은(는) 값 1개가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          const kt = ex(e.args[0], sc);
          if (!fit(e.args[0], kt, 'string'))
            throw E(
              `isKeyInput 에는 키 이름(문자열)을 넣습니다 (예: "a", "space", "up") — 받은 형식: ${tyTxt(kt, e.args[0])}`,
              e.args[0],
            );
          e.canKey = true;
          return (e.ty = 'bit');
        }
        if (e.name === 'fileExists' && (e.lib === null ? !uf : hget(mod.uses, e.lib) === 'jawbreaker')) {
          // jaw.fileExists("경로") → 프로젝트에 그 파일(또는 폴더)이 있으면 1
          if (e.args.length !== 1) throw E(`'fileExists' 은(는) 값 1개가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          const pt = ex(e.args[0], sc);
          if (!fit(e.args[0], pt, 'string'))
            throw E(
              `fileExists 에는 경로(문자열)를 넣습니다 (예: "save/s.json") — 받은 형식: ${tyTxt(pt, e.args[0])}`,
              e.args[0],
            );
          e.fileEx = true;
          return (e.ty = 'bit');
        }
        if (
          (e.name === 'peerOn' || e.name === 'peerMsgs') &&
          (e.lib === null ? !uf : hget(mod.uses, e.lib) === 'jawbreaker')
        )
          throw E(
            `'${e.name}' 은(는) Zerver 로 옮겼습니다 — 파일 위쪽에 'Use Zerver call zer;' 을 쓰고 zer.${e.name}(…) 로 쓰십시오`,
            e,
          );
        if (e.name === 'isClicked' && e.lib !== null && hget(mod.uses, e.lib) === PJ_ID) {
          // pj.isClicked("id") → bit (읽으면 지움)
          if (e.args.length !== 1)
            throw E(`'isClicked' 은(는) 값 1개 ("단추 id") 가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          const pt = ex(e.args[0], sc);
          if (!fit(e.args[0], pt, 'string'))
            throw E(`isClicked 에는 단추 id (문자열) 를 넣습니다 — 받은 형식: ${tyTxt(pt, e.args[0])}`, e.args[0]);
          e.pjQ = 1;
          return (e.ty = 'bit');
        }
        if (Object.hasOwn(STORE_Q, e.name) && e.lib !== null && hget(mod.uses, e.lib) === STORE_ID) {
          // db.has("모음", "키") · db.count("모음") · db.length("모음")
          const want = STORE_Q[e.name];
          if (e.args.length !== want)
            throw E(`'${e.name}' 은(는) 값 ${want}개가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          e.args.forEach((a, i) => {
            const pt = ex(a, sc);
            if (!fit(a, pt, 'string'))
              throw E(`${e.name} 의 ${i + 1}번째 값은 문자열 (모음 · 키 이름) 입니다 — 받은 형식: ${tyTxt(pt, a)}`, a);
          });
          e.storeQ = e.name;
          return (e.ty = e.name === 'has' ? 'bit' : 'int');
        }
        if (e.name === 'count' && e.lib !== null && hget(mod.uses, e.lib) === FLW_ID) {
          // fl.count("id") → int (액체 입자 수)
          if (e.args.length !== 1)
            throw E(`'count' 은(는) 값 1개 ("id") 가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          const p0 = ex(e.args[0], sc);
          if (!fit(e.args[0], p0, 'string'))
            throw E(`count 의 값은 액체 id (문자열) 입니다 — 받은 형식: ${tyTxt(p0, e.args[0])}`, e.args[0]);
          e.flQ = 1;
          return (e.ty = 'int');
        }
        if ((e.name === 'density' || e.name === 'total') && e.lib !== null && hget(mod.uses, e.lib) === SFK_ID) {
          // sf.density("id", 자리) → float · sf.total("id") → float
          const den = e.name === 'density',
            want = den ? 2 : 1;
          if (e.args.length !== want)
            throw E(
              den
                ? `'density' 은(는) 값 2개 ("id", 자리) 가 필요합니다 (받은 값: ${e.args.length}개)`
                : `'total' 은(는) 값 1개 ("id") 가 필요합니다 (받은 값: ${e.args.length}개)`,
              e,
            );
          const p0 = ex(e.args[0], sc);
          if (!fit(e.args[0], p0, 'string'))
            throw E(`${e.name} 의 첫째 값은 기체 id (문자열) 입니다 — 받은 형식: ${tyTxt(p0, e.args[0])}`, e.args[0]);
          if (den) {
            const o3 = Object.values(mod.uses).includes(OJE_ID),
              p1 = ex(e.args[1], sc);
            if (p1 !== 'any' && p1 !== 'matrix')
              throw E(
                `density 의 둘째 값은 자리 ${o3 ? '[x, y, z]' : '[x, y]'} 입니다 — 받은 형식: ${tyTxt(p1, e.args[1])}`,
                e.args[1],
              );
          }
          e.sfQ = 1;
          return (e.ty = 'float');
        }
        if (
          (e.name === 'getVunerable' || e.name === 'getVulnerable') &&
          e.lib !== null &&
          hget(mod.uses, e.lib) === WAK_ID
        ) {
          // wak.getVunerable([x, y, z], "id") → float
          if (!Object.values(mod.uses).includes(OJE_ID)) throw E('getVunerable 은 3D (obJector) 에서만 씁니다', e);
          if (e.args.length !== 2)
            throw E(`'${e.name}' 은(는) 값 2개 ([x, y, z], "id") 가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          const p0 = ex(e.args[0], sc),
            p1 = ex(e.args[1], sc);
          if (p0 !== 'any' && p0 !== 'matrix')
            throw E(`${e.name} 의 첫째 값은 격자 점 [x, y, z] 입니다 — 받은 형식: ${tyTxt(p0, e.args[0])}`, e.args[0]);
          if (!fit(e.args[1], p1, 'string'))
            throw E(`${e.name} 의 둘째 값은 id (문자열) 입니다 — 받은 형식: ${tyTxt(p1, e.args[1])}`, e.args[1]);
          e.wakQ = 1;
          return (e.ty = 'float');
        }
        if ((e.name === 'getHeader' || e.name === 'getCookie') && e.lib !== null && hget(mod.uses, e.lib) === ZER_ID) {
          // (0.10.1) zer.getHeader(m[4][3], "이름") · zer.getCookie(m[4][3], "이름") → string
          if (e.args.length !== 2)
            throw E(
              `'${e.name}' 은(는) 값 2개 (머리 글자 m[4][3], "이름") 가 필요합니다 (받은 값: ${e.args.length}개)`,
              e,
            );
          e.args.forEach((a, i) => {
            const t = ex(a, sc);
            if (!fit(a, t, 'string'))
              throw E(`${e.name} 의 ${i ? '둘째' : '첫째'} 값은 문자열입니다 — 받은 형식: ${tyTxt(t, a)}`, a);
          });
          e.hdrQ = e.name;
          return (e.ty = 'string');
        }
        if (ZER_Q.has(e.name) && e.lib !== null && hget(mod.uses, e.lib) === ZER_ID) {
          // zer.peerOn("p") → 연결됨 1 · zer.peerMsgs("p") → 쌓인 알림 수 · 서버 데이터 clients · ping("srv"[, 연결번호]) · stats · conns
          const ping = e.name === 'ping';
          if (ping && e.args.length !== 1 && e.args.length !== 2)
            throw E(
              `'ping' 은(는) 값 1개 (평균) 나 2개 ("이름", 연결번호) 가 필요합니다 (받은 값: ${e.args.length}개)`,
              e,
            );
          if (!ping && e.args.length !== 1)
            throw E(`'${e.name}' 은(는) 값 1개가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          const pt = ex(e.args[0], sc);
          if (!fit(e.args[0], pt, 'string'))
            throw E(
              `${e.name} 에는 연결 이름(문자열)을 넣습니다 (예: "p") — 받은 형식: ${tyTxt(pt, e.args[0])}`,
              e.args[0],
            );
          if (e.args.length === 2) {
            const p2 = ex(e.args[1], sc);
            if (!fit(e.args[1], p2, 'int'))
              throw E(
                `ping 의 둘째 값은 연결번호 (int · receive 로 받은 m[2]) 입니다 — 받은 형식: ${tyTxt(p2, e.args[1])}`,
                e.args[1],
              );
          }
          e.peerQ = e.name;
          return (e.ty = e.name === 'peerOn' ? 'bit' : e.name === 'stats' || e.name === 'conns' ? 'compound' : 'int');
        }
        if (
          (e.name === 'isTmed' || e.name === 'TmCn') &&
          (e.lib === null ? !uf : hget(mod.uses, e.lib) === 'jawbreaker')
        ) {
          // (0.10.2) 전송 받기: jaw.isTmed("id") → bit · jaw.TmCn("id"[, 형식]) → 그 형식 (빼면 string · 가장 최근 · 읽음으로)
          if (e.name === 'TmCn' && e.args.length === 2) {
            const t = ex(e.args[0], sc);
            if (!fit(e.args[0], t, 'string'))
              throw E(`TmCn 의 첫 값은 문자열 (전송 id) 입니다 — 받은 형식: ${tyTxt(t, e.args[0])}`, e.args[0]);
            const [w, d] = tyLitTy(e.args[1], 'TmCn');
            if (d) e.dims = d;
            e.strf = 'TmCn';
            return (e.ty = w);
          }
          if (e.args.length !== 1)
            throw E(`'${e.name}' 은(는) 값 1개 ("전송 id") 가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          const t = ex(e.args[0], sc);
          if (!fit(e.args[0], t, 'string'))
            throw E(`${e.name} 의 값은 문자열 (전송 id) 입니다 — 받은 형식: ${tyTxt(t, e.args[0])}`, e.args[0]);
          e.strf = e.name;
          return (e.ty = e.name === 'isTmed' ? 'bit' : 'string');
        }
        if (e.name === 'runState' && (e.lib === null ? !uf : hget(mod.uses, e.lib) === 'jawbreaker')) {
          // (0.10.1) jaw.runState("id" · "id.오브젝트") → 0 돎 · 1 얼림 · 2 끝남
          if (e.args.length !== 1)
            throw E(
              `'runState' 은(는) 값 1개 ("id" · 오브젝트 코드는 "id.오브젝트 id") 가 필요합니다 (받은 값: ${e.args.length}개)`,
              e,
            );
          const t = ex(e.args[0], sc);
          if (!fit(e.args[0], t, 'string'))
            throw E(`runState 의 값은 문자열입니다 — 받은 형식: ${tyTxt(t, e.args[0])}`, e.args[0]);
          if (e.args[0].k === 'str') {
            const v = String(e.args[0].v);
            if (v.includes('.') && !usesDis(mod))
              throw E(
                '"run.오브젝트" 꼴은 오브젝트 코드의 run 을 고릅니다 — 이 파일에 Use DisPlayer (또는 obJector) 가 있어야 합니다',
                e.args[0],
              );
            if (!runIdKnown(prog, v))
              throw E(
                `"${v.split('.')[0]}" 라는 id 의 run 이 없습니다 — run call 이름 { } 으로 이름을 붙이거나 jaw.runId() 로 자동 id 를 보십시오`,
                e.args[0],
              );
          }
          e.strf = 'runState';
          return (e.ty = 'int');
        }
        const sf = hget(STRF, e.name);
        if (sf && (e.lib === null ? !uf : hget(mod.uses, e.lib) === 'jawbreaker')) {
          // 문자열 함수
          if (e.args.length !== sf.a.length)
            throw E(`'${e.name}' 은(는) 값 ${sf.a.length}개가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          e.args.forEach((a, i) => {
            const t = ex(a, sc);
            if (sf.a[i] === 's') {
              if (!fit(a, t, 'string'))
                throw E(`'${e.name}' 의 ${i + 1}번째 값은 문자열이어야 합니다 (받은 형식: ${tyTxt(t, a)})`, a);
            } else if (sf.a[i] === 'l') {
              if (!isL(t))
                throw E(
                  `'${e.name}' 의 ${i + 1}번째 값은 리스트나 compound 여야 합니다 (받은 형식: ${tyTxt(t, a)})`,
                  a,
                );
            } else if (sf.a[i] === 'a') {
              noFn(a, t, `'${e.name}'`);
            } else if (!isNumA(a, t))
              throw E(`'${e.name}' 의 ${i + 1}번째 값은 숫자(번호)여야 합니다 (받은 형식: ${tyTxt(t, a)})`, a);
          });
          if (e.name === 'splitStr' && !e.splitOK)
            throw E(
              `splitStr 은 리스트 변수에 바로 넣을 때만 씁니다 (예: var list call a = splitStr(s, ","); 또는 a = splitStr(s, ",");)`,
              e,
            );
          e.strf = e.name;
          return (e.ty = sf.r);
        }
        if (fm && (e.lib === null || hget(mod.uses, e.lib) === 'jawbreaker') && !(e.lib === null && uf)) {
          if (e.args.length !== fm.n)
            throw E(`'${e.name}' 은(는) 값 ${fm.n}개가 필요합니다 (받은 값: ${e.args.length}개)`, e);
          let anyA = false;
          const ts = e.args.map(a => {
            const t = ex(a, sc);
            if (!isNumA(a, t)) throw E(`'${e.name}' 에는 숫자만 넣을 수 있습니다 (받은 형식: ${tyTxt(t, a)})`, a);
            if (t === 'any') anyA = true;
            return t === 'any' ? 'float' : t;
          });
          e.math = e.name;
          if (!anyA && e.args.every((a, i) => ts[i] !== 'float' || a.anyInt) && (fm.r === 'same' || fm.r === 'num')) e.anyInt = true;
          if (fm.r === 'same') return (e.ty = ts[0] === 'float' ? 'float' : 'int');
          if (fm.r === 'num') return (e.ty = ts.some(t => t === 'float') ? 'float' : 'int');
          return (e.ty = fm.r);
        }
        if (uf) {
          if (uf.def.atStart)
            throw E(
              `run '${e.name}' (loadedAtStart) 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 값은 var public 변수로 주고받습니다`,
              e,
            );
          if (!uf.def.retTy)
            throw E(
              `함수 '${e.name}' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 'func 형식 ${e.name}(...)' 로 만들고 returnVal(값); 으로 돌려주세요`,
              e,
            );
          fnArgs(e, uf.def, sc);
          e.target = { mod: uf.mod, name: e.name, def: uf.def, task: !!uf.task };
          if (uf.def.retTy === 'matrix') e.dims = uf.def.retDims;
          return (e.ty = uf.def.retTy);
        }
        if (e.lib !== null && !hget(mod.uses, e.lib)) {
          // 오브젝트의 메서드 — 값을 돌려주는 것: hero.getHp()
          const f = methodFn(e);
          if (!f) throw methErr(e);
          if (!f.def.retTy)
            throw E(
              `메서드 '${e.name}' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 'func 형식 ${e.name}(...)' 로 만들고 returnVal(값); 으로 돌려줍니다`,
              e,
            );
          fnArgs(e, f.def, sc);
          e.target = { mod: '@meth', name: e.name, def: f.def };
          if (f.def.retTy === 'matrix') e.dims = f.def.retDims;
          return (e.ty = f.def.retTy);
        }
        /*DEV-START*/ if (e.lib !== null && hget(mod.uses, e.lib).startsWith('@ext:')) {
          // 라이브러리 명령어: "returns" 가 있으면 값을 돌려줌 (엔진 1.8)
          const xl = prog.exts.get(hget(mod.uses, e.lib).slice(5)),
            sp = xl.cmds[e.name];
          if (sp && !sp.returns)
            throw E(
              `'${e.lib}.${e.name}(...)' 은(는) 값을 돌려주지 않는 명령어라 식 안에서 쓸 수 없습니다 (돌려주려면 선언에 "returns" 를 적습니다)`,
              e,
            );
          call(e, sc, []);
          e.extRet = sp.returns;
          return (e.ty = sp.returns);
        } /*DEV-END*/
        throw E(
          `'${e.name}' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 (식 안에서는 수학 함수와 'func 형식 이름(...)' 로 만든 함수만 쓸 수 있음)`,
          e,
        );
      }
      case 'un': {
        let t = ex(e.e, sc);
        if (t === 'any' || e.e.anyInt) e.anyInt = true; // -l[1] 도 번호 · int 로 씀
        if (t === 'any') {
          e.e.chk = 'float';
          t = 'float';
        }
        if (isL(t)) throw E(`리스트에는 '${e.op}' 를 쓸 수 없습니다`, e);
        if (t === 'string') throw E(`문자열에는 '${e.op}' 를 쓸 수 없습니다`, e);
        if (t === 'matrix') throw E(`행렬에는 '${e.op}' 를 쓸 수 없습니다`, e);
        if (t === 'data')
          throw E(
            `data 에는 '${e.op}' 를 쓸 수 없습니다 — 다른 형식의 변수에 옮겨서 쓰세요 (문자열과 + 로 이어 붙이면 16진수)`,
            e,
          );
        return (e.ty = e.op === '!' ? 'bit' : t === 'float' ? 'float' : 'int');
      }
      case 'bin': {
        let a = ex(e.l, sc),
          b = ex(e.r, sc);
        if (e.inc) {
          // 이름++ · 이름-- : 수만
          if (a !== 'int' && a !== 'float' && a !== 'any')
            throw E(`'${e.op}${e.op}' 는 int · float 에만 쓸 수 있습니다`, e);
          if (a === 'any' && e.op === '+') {
            e.op = '-';
            e.r.v = -1;
            e.r.raw = '-1';
          } // 리스트 항목: 글자에 이어 붙지 않게 뺄셈으로
        }
        const op = e.op;
        if (a === 'data' || b === 'data') {
          // data 는 계산하지 않음 — 문자열과 + 로 이으면 16진수 글자
          if (op === '+' && (a === 'string' || b === 'string')) return (e.ty = 'string');
          throw E(
            `data 에는 '${op}' 를 쓸 수 없습니다 — 다른 형식의 변수에 옮겨서 쓰세요 (문자열과 + 로 이어 붙이면 16진수)`,
            e,
          );
        }
        if (isRec(a) || isRec(b) || isFn(a) || isFn(b)) {
          // (0.10.1) 타입 · 함수 값: == · != (같은 형식끼리) 와 문자열 + 만
          if (op === '+' && (a === 'string' || b === 'string')) return (e.ty = 'string');
          if ((op === '==' || op === '!=') && (a === b || a === 'any' || b === 'any')) return (e.ty = 'bit');
          if (op === '==' || op === '!=') throw E(`${a} 와 ${b} 는 비교할 수 없습니다 (같은 형식끼리만)`, e);
          throw E(
            `${isRec(a) || isFn(a) ? a : b} 에는 '${op}' 를 쓸 수 없습니다 (== · != 와 문자열과 + 로 이어 붙이기만 됨)`,
            e,
          );
        }
        if (
          (isL(a) || isL(b)) &&
          !(op === '+' && (a === 'string' || b === 'string')) &&
          !((op === '==' || op === '!=') && (a === 'any' || b === 'any'))
        )
          throw E(
            `리스트에는 '${op}' 를 쓸 수 없습니다 (항목 list[번호] 는 계산할 수 있고, 문자열과 + 로 이어 붙일 수는 있음)`,
            e,
          );
        if (a === 'any' || b === 'any') {
          // 리스트 항목: 실행할 때 숫자/문자열 확인
          if (op === '+') {
            if (a === 'string' || b === 'string') return (e.ty = 'string');
            if (a === 'matrix' || b === 'matrix') throw E(`행렬에는 '+' 를 쓸 수 없습니다`, e);
            return (e.ty = 'any'); // 둘 중 문자열이 있으면 이어 붙이고, 아니면 더함
          }
          if (op === '==' || op === '!=') return (e.ty = 'bit'); // compound 항목과 행렬 · 리스트 비교는 안쪽까지
          const w = op === '%' ? 'int' : 'float';
          if ([a, b].every(t => t === 'any' || t === 'int' || t === 'bit')) e.anyInt = true; // 항목 - 1 · 항목 * 2 … : 번호로도 씀 (실행할 때 정수 확인)
          if (a === 'any') {
            e.l.chk = w;
            a = w;
          }
          if (b === 'any') {
            e.r.chk = w;
            b = w;
          }
        }
        if ((a === 'matrix' || b === 'matrix') && !(op === '+' && (a === 'string' || b === 'string')))
          throw E(
            `행렬에는 '${op}' 를 쓸 수 없습니다 (성분 m[행, 열] 은 계산할 수 있고, 문자열과 + 로 이어 붙일 수는 있음)`,
            e,
          );
        const intish = (x, t) => t !== 'float' || x.anyInt; // 정수이거나 리스트 항목으로 계산한 번호
        if (op === '+') {
          if (a === 'string' || b === 'string') return (e.ty = 'string');
          if (intish(e.l, a) && intish(e.r, b)) e.anyInt = true;
          return (e.ty = a === 'float' || b === 'float' ? 'float' : 'int');
        }
        if (op === '-' || op === '*' || op === '/') {
          if (a === 'string' || b === 'string')
            throw E(`문자열에는 '${op}' 를 쓸 수 없습니다 (문자열 연결은 + 만 가능)`, e);
          if (intish(e.l, a) && intish(e.r, b)) {
            e.anyInt = true;
            if (op === '/') {
              e.idv = true; // 정수끼리 나누기: 9 / 2 = 4.5 (0 으로 나누면 오류)
              return (e.ty = 'float');
            }
          }
          return (e.ty = a === 'float' || b === 'float' ? 'float' : 'int');
        }
        if (op === '%') {
          // 나머지: int 끼리면 int · float 이 섞이면 float (C 의 % · fmod 처럼 부호는 나뉘는 수를 따름)
          if (a === 'string' || b === 'string') throw E(`문자열에는 '%' 를 쓸 수 없습니다`, e);
          if (intish(e.l, a) && intish(e.r, b)) e.anyInt = true;
          return (e.ty = a === 'float' || b === 'float' ? 'float' : 'int');
        }
        if (op === '==' || op === '!=') {
          if ((a === 'string') !== (b === 'string')) throw E(`문자열과 숫자는 비교할 수 없습니다 (${a} ${op} ${b})`, e);
          return (e.ty = 'bit');
        }
        if (a === 'string' || b === 'string') throw E(`문자열에는 '${op}' 를 쓸 수 없습니다`, e);
        return (e.ty = 'bit');
      }
    }
  }
  function call(c, sc, cs) {
    let params, target;
    if (c.of) {
      // hero.bag.add(값);
      const lt = listExpr(c, sc);
      if (c.name === 'find')
        throw E(
          'find(값) 은(는) 번호를 돌려주는 값이라 식 안에서 씁니다 (예: var int call k = hero.bag.find(3);)',
          c,
        );
      if (c.of.k === 'member')
        throw E(
          `라이브러리의 리스트는 밖에서 바꿀 수 없습니다 — var public 리스트면 이름만으로 ${c.of.name}.${c.name}(…); 처럼 부르고, 아니면 라이브러리에 바꾸는 함수를 만듭니다`,
          c,
        );
      fieldRoot(c.of);
      capROroot(c.of);
      listCall(c, lt, sc);
      c.lnode = c.of;
      c.of = null;
      return;
    }
    if (
      hget(MATH, c.name) &&
      (c.lib === null || hget(mod.uses, c.lib) === 'jawbreaker') &&
      !(c.lib === null && isLib && resolveFunc(prog, mod.name, c.name))
    )
      throw E(
        `'${c.name}' 은(는) 값을 돌려주는 함수라 식 안에서 씁니다 (예: var float call y = ${c.name}(${hget(MATH, c.name).n ? '30' : ''});)`,
        c,
      );
    if (
      hget(STRF, c.name) &&
      (c.lib === null || hget(mod.uses, c.lib) === 'jawbreaker') &&
      !(c.lib === null && isLib && resolveFunc(prog, mod.name, c.name))
    )
      throw E(`'${c.name}' 은(는) 값을 돌려주는 함수라 식 안에서 씁니다 (예: var int call n = strLen("abc");)`, c);
    {
      const fv = fnVar(c, sc);
      if (fv) {
        fnvArgs(c, fv.ty, sc);
        c.fnv = true;
        c.info = fv;
        c.target = { mod: '@fnv', name: c.name };
        return;
      }
      fnFieldCall(c, sc);
    } // (0.10.1) f(3);
    const disFn = () => {
      let sp =
        (c.name === 'setFanAngle' || c.name === 'setFanPivot') && c.args.length === 3
          ? { params: ['string', 'float', 'int'] }
          : hget(DIS_FUNCS, c.name);
      if (c.name === 'setGphCont' && c.args[1] && c.args[1].k === 'mat') compMark(c.args[1], sc);
      if (c.name === 'setGphCont' && c.args.length === 2) sp = { params: ['string', 'any'] }; // [["이름", 3], …] = 줄 목록
      if (c.name === 'setGraph') {
        const n = c.args.length,
          P = sp.params; // 표: 값 4 · 5 (+칸 너비 비율) · 9 · 10 개
        if (n === 4) sp = { params: P.slice(0, 4) };
        else if (n === 5) sp = { params: P.slice(0, 5) };
        else if (n === 9) sp = { params: [...P.slice(0, 4), ...P.slice(5)] };
        else if (n !== 10)
          throw E(
            `setGraph 는 ([x, y], [가로, 세로], "id", [칸 x, 칸 y]) · + [칸 너비 비율] · + 선 굵기, [강조 x, y], #선, #칸, #강조 를 씁니다 (값 4 · 5 · 9 · 10개 · 받은 값: ${n}개)`,
            c,
          );
      } // 부채꼴 ("id", 각도, 이징 종류) for ms
      if (!sp)
        throw E(`DisPlayer 에 '${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(DIS_FUNCS).join(', ')})`, c);
      params = sp.params;
      target = { mod: DIS_ID, name: c.name };
    };
    const ojeFn = () => {
      // obJector: 3D 명령 + DisPlayer 와 같은 이름의 명령 (만든 2D 는 UI) — 실행은 DisPlayer 와 같은 길 (c.oje)
      const sp =
        (c.name === 'setLight' && c.args.length === 3 ? { params: ['string', 'float', 'color'] } : null) ||
        hget(OJE_FUNCS, c.name) ||
        (c.name === 'rotateObj'
          ? { params: c.args.length === 4 ? ['string', 'string', 'float', 'int'] : ['string', 'any', 'int'] }
          : null) ||
        (c.name !== 'setTilemap' ? hget(DIS_FUNCS, c.name) : null); // rotateObj: 3D 모델은 [x, y, z] · UI 는 각도 (실행 때 가름)
      if (!sp)
        throw E(
          `obJector 에 '${c.name}' 명령어가 없습니다 (3D: ${Object.keys(OJE_FUNCS).join(', ')} · 그 밖에 DisPlayer 와 같은 명령)`,
          c,
        );
      params = sp.params;
      target = { mod: DIS_ID, name: c.name };
      c.oje = true;
    };
    const builtin = () => {
      if (hget(ZER_FUNCS, c.name))
        throw E(
          `'${c.name}' 은(는) Zerver 로 옮겼습니다 — 파일 위쪽에 'Use Zerver call zer;' 을 쓰고 zer.${c.name}(…) 로 쓰십시오`,
          c,
        );
      let sp = hget(BUILTINS, c.name);
      if (c.name === 'openExFile' && c.args.length === 1) sp = { params: ['string'] }; // 종류는 빼도 됨
      if (!sp)
        throw E(
          `jawbreaker 라이브러리에 '${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(BUILTINS).join(', ')})`,
          c,
        );
      params = sp.params;
      target = { mod: 'jawbreaker', name: c.name };
      if (c.name === 'transmittToOther' && c.args.length === 3) {
        // (0.10.2) jaw.transmittToOther("id", 값, 형식);
        const [w, d] = tyLitTy(c.args[2], 'transmittToOther'),
          v = c.args[1],
          t = ex(v, sc);
        if (w === 'matrix') {
          if (t !== 'any' && (t !== 'matrix' || (v.dims && (v.dims[0] !== d[0] || v.dims[1] !== d[1]))))
            throw E(`transmittToOther: 내용은 ${c.args[2].v} 이어야 합니다 (받은 형식: ${tyTxt(t, v)})`, v);
        } else if (!fit(v, t, w))
          throw E(`transmittToOther: 내용은 ${c.args[2].v} 이어야 합니다 (받은 형식: ${tyTxt(t, v)})`, v);
        params = ['string', 'any', 'any'];
      }
      if (
        (c.name === 'breakRun' || c.name === 'freezeRun' || c.name === 'reviveRun') &&
        c.args.length === 1 &&
        c.args[0].k === 'str'
      ) {
        // (0.10.1) 글자로 쓴 id 는 검사 때 확인
        const v = String(c.args[0].v);
        if (v.includes('.') && !usesDis(mod))
          throw E(
            '"run.오브젝트" 꼴은 오브젝트 코드의 run 을 고릅니다 — 이 파일에 Use DisPlayer (또는 obJector) 가 있어야 합니다',
            c.args[0],
          );
        if (!runIdKnown(prog, v))
          throw E(
            `"${v.split('.')[0]}" 라는 id 의 run 이 없습니다 — run call 이름 { } 으로 이름을 붙이거나 jaw.runId() 로 자동 id 를 보십시오`,
            c.args[0],
          );
      }
    };
    const fromLib = id => {
      const f = resolveFunc(prog, id, c.name);
      if (!f) throw E(`라이브러리 '${id}' (부모 포함) 에 함수 '${c.name}' 이(가) 없습니다`, c);
      params = f.def.params.map(p => p.ty);
      target = { mod: f.mod, name: c.name, def: f.def };
    };
    if (c.lib === null) {
      let f = isLib ? resolveFunc(prog, mod.name, c.name) : taskFunc(mod, c.name);
      if (!f && !hget(BUILTINS, c.name) && (f = loadedRun(prog, c.name))) c.cross = true; // 다른 파일의 run … loadedAtStart
      if (f) {
        params = f.def.params.map(p => p.ty);
        target = { mod: f.mod, name: c.name, def: f.def, task: !!f.task };
      } else if (hget(BUILTINS, c.name)) builtin();
      else throw E(`함수 '${c.name}' 을(를) 찾을 수 없습니다`, c);
    } else {
      const li = listOf(c.lib, sc);
      if (li && c.name !== 'find') capRO(c, li); // (0.10.1) 값으로 붙잡은 리스트는 add · insert · remove · clear 못 함
      if (li) {
        // 리스트.add(값) · insert(번호, 값) · remove(번호) · clear()
        if (c.name === 'find')
          throw E(
            `${c.lib}.find(값) 은(는) 번호를 돌려주는 값이라 식 안에서 씁니다 (예: var int call k = ${c.lib}.find(3);)`,
            c,
          );
        listCall(c, li.ty, sc);
        c.lnode = lnode(c.lib, li, c.line);
        return;
      }
      const al = c.tagCall ? null : hget(mod.uses, c.lib);
      if (!al) {
        const f = methodFn(c);
        if (!f) throw methErr(c);
        params = f.def.params.map(p => p.ty);
        target = { mod: '@meth', name: c.name, def: f.def };
      } // 오브젝트의 메서드: hero.iceTea(…) · <태그>.iceTea(…)
      else {
        if (
          ((al === DIS_ID || al === OJE_ID) && c.name === 'BelongObj') ||
          (al === CAN_ID && c.name === 'BelongScene')
        ) {
          // 귀속 선언 (불러올 때 이미 처리)
          if (al === CAN_ID && !usesDisp(mod))
            throw E(`Canvas 는 DisPlayer 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 도 필요합니다`, c);
          if (!c.belongOk)
            throw E(
              `${c.name} 은(는) .jb 파일의 run{ } 바로 안에 씁니다 (if · loop · 함수 안은 안 됨) — 그 파일 전체가 귀속됩니다`,
              c,
            );
          c.target = { mod: '@belong', name: c.name };
          return;
        }
        /*DEV-START*/ if (al.startsWith('@ext:')) {
          const xl = prog.exts.get(al.slice(5)),
            sp = xl.cmds[c.name];
          if (!sp)
            throw E(
              `라이브러리 '${xl.id}' 에 '${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(xl.cmds).join(', ')})`,
              c,
            );
          params = sp.spec.map(t => t.k);
          target = { mod: '@ext', lib: xl.id, name: c.name, spec: sp.spec };
        } else /*DEV-END*/ if (al === CAN_ID) {
          if (!usesDisp(mod))
            throw E(`Canvas 는 DisPlayer 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 도 필요합니다`, c);
          const key = c.canObj ? 'obj.' + c.name : c.name,
            sp = hget(CAN_FUNCS, key);
          if (!sp)
            throw E(
              c.name === 'setExistableScene'
                ? `setExistableScene 은 ${c.lib}.obj.setExistableScene("장면", "id"); 로 씁니다`
                : `Canvas 에 '${c.canObj ? 'obj.' : ''}${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(CAN_FUNCS)
                    .map(n => c.lib + '.' + n)
                    .join(', ')} · 값: ${[...CAN_VARS.keys()].join(', ')})`,
              c,
            );
          params = sp.params;
          target = { mod: CAN_ID, name: c.name };
        } else if (al === SND_ID) {
          const us = Object.values(mod.uses);
          if (!us.includes(MAG_ID) || !usesDisp(mod))
            throw E(
              `soundMaster 는 Magellan(DisPlayer 하위)의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 과 'Use Magellan call 별칭;' 도 필요합니다`,
              c,
            );
          const key = c.sub === 'spk' ? 'spk.' + c.name : c.name,
            sp = hget(SND_FUNCS, key);
          if (!sp)
            throw E(
              c.name === 'belongto' || c.name === 'belongSpeakerto'
                ? `스피커 귀속은 ${c.lib}.spk.스피커id.belongto("오브젝트 id"); 로 씁니다`
                : `soundMaster 에 '${c.sub ? c.sub + '.id.' : ''}${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(
                    SND_FUNCS,
                  )
                    .map(n => c.lib + '.' + (n.startsWith('spk.') ? 'spk.id.' + n.slice(4) : n))
                    .join(', ')})`,
              c,
            );
          params = sp.params;
          target = { mod: SND_ID, name: c.name };
        } else if (al === CAM_ID) {
          const us = Object.values(mod.uses);
          if (!us.includes(CAN_ID) || !usesDisp(mod))
            throw E(
              `SeongBin 은 Canvas(DisPlayer 하위)의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 과 'Use Canvas call 별칭;' 도 필요합니다`,
              c,
            );
          const key = c.sub === 'cam' ? 'cam.' + c.name : c.name,
            sp = hget(CAM_FUNCS, key);
          if (!sp)
            throw E(
              !c.sub && hget(CAM_FUNCS, 'cam.' + c.name)
                ? `${c.name} 은(는) 카메라마다 씁니다 — ${c.lib}.cam.카메라id.${c.name}(…);`
                : `SeongBin 에 '${c.sub ? c.sub + '.id.' : ''}${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(
                    CAM_FUNCS,
                  )
                    .map(n => c.lib + '.' + (n.startsWith('cam.') ? 'cam.id.' + n.slice(4) : n))
                    .join(', ')})`,
              c,
            );
          params = sp.params;
          target = { mod: CAM_ID, name: c.name };
        } else if (al === YUN_ID) {
          if (!Object.values(mod.uses).includes(OJE_ID))
            throw E(`YunMint 는 obJector 의 3D 카메라라 이 파일에 'Use obJector call 별칭;' 도 필요합니다`, c);
          const key = c.sub === 'cam' ? 'cam.' + c.name : c.name,
            sp = hget(YUN_FUNCS, key);
          if (!sp)
            throw E(
              !c.sub && hget(YUN_FUNCS, 'cam.' + c.name)
                ? `${c.name} 은(는) 카메라마다 씁니다 — ${c.lib}.cam.카메라id.${c.name}(…);`
                : `YunMint 에 '${c.sub ? c.sub + '.id.' : ''}${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(
                    YUN_FUNCS,
                  )
                    .map(n => c.lib + '.' + (n.startsWith('cam.') ? 'cam.id.' + n.slice(4) : n))
                    .join(', ')})`,
              c,
            );
          params = sp.params;
          target = { mod: YUN_ID, name: c.name };
        } else if (al === BOX_ID) {
          if (!Object.values(mod.uses).includes(OJE_ID))
            throw E(`jook 은 obJector 의 3D 충돌이라 이 파일에 'Use obJector call 별칭;' 도 필요합니다`, c);
          const sp = hget(BOX_FUNCS, (c.canObj ? 'obj.' : '') + c.name);
          if (!sp)
            throw E(
              `jook 에 '${(c.canObj ? 'obj.' : '') + c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(BOX_FUNCS)
                .map(n => c.lib + '.' + (n.startsWith('obj.') ? 'obj.id.' + n.slice(4) : n))
                .join(', ')} · 값: obj.id.Xvel · Yvel · Zvel · isCollided · collidedObj · IsTrigged · TriggedId)`,
              c,
            );
          if (c.canObj && !c.objId) {
            if (!mod.bound)
              throw E(
                `${c.lib}.obj.${c.name}(…) 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 ${c.lib}.obj.id.${c.name}(…))`,
                c,
              );
            c.args.unshift({ k: 'str', v: '', line: c.line, file: c.file });
            c.objId = true;
          }
          params = sp.params;
          target = { mod: BOX_ID, name: c.name };
        } else if (al === WAK_ID) {
          // wakppuBall — 말랑함 (DisPlayer · obJector 하위 · 3단계 소프트바디 · 고무막은 3D 만)
          if (!usesDisp(mod))
            throw E(
              `wakppuBall 은 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다`,
              c,
            );
          const T = Object.values(mod.uses).includes(OJE_ID) ? WAK_FUNCS3 : WAK_FUNCS2,
            sp = hget(T, c.name);
          if (!sp)
            throw E(
              `wakppuBall 에 '${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(T)
                .map(n => c.lib + '.' + n)
                .join(
                  ', ',
                )} · 말랑함은 머티리얼 다섯째 칸으로: setMaterial("id", 마찰, 밀도, 반발, [분할, 블렌딩, 강성, 감쇠]))`,
              c,
            );
          params = sp.params;
          target = { mod: WAK_ID, name: c.name };
        } else if (al === FLW_ID) {
          // Fluwery — 액체 (지금은 3D 만)
          if (!Object.values(mod.uses).includes(OJE_ID) || !Object.values(mod.uses).includes(BOX_ID))
            throw E(
              "Fluwery 는 jook (obJector 하위) 의 하위 라이브러리라 이 파일에 'Use obJector call 별칭;' 과 'Use jook call 별칭;' 도 필요합니다",
              c,
            ); // (0.10.1) obJector → jook → Fluwery
          const sp = hget(FLW_FUNCS, c.name);
          if (!sp)
            throw E(
              `Fluwery 에 '${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(FLW_FUNCS)
                .map(n => c.lib + '.' + n)
                .join(', ')} · 값: ${c.lib}.count("id"))`,
              c,
            );
          params = sp.params;
          target = { mod: FLW_ID, name: c.name };
        } else if (al === SFK_ID) {
          // SteamFunk — 기체 (DisPlayer = 2D · obJector = 3D)
          if (!usesDisp(mod))
            throw E(
              "SteamFunk 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다",
              c,
            );
          const T = Object.values(mod.uses).includes(OJE_ID) ? SFK_FUNCS3 : SFK_FUNCS2;
          let sp = hget(T, c.name);
          if (sp && c.name === 'setWind' && c.args.length === 6)
            sp = {
              params:
                T === SFK_FUNCS3
                  ? ['mat13', 'mat13', 'mat13', 'float', 'int', 'bit']
                  : ['mat12', 'mat12', 'mat12', 'float', 'int', 'bit'],
            }; // 구역 바람 (C 엔진 RWIND2/3 와 같음)
          if (!sp)
            throw E(
              `SteamFunk 에 '${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(T)
                .map(n => c.lib + '.' + n)
                .join(', ')} · 값: ${c.lib}.density("id", 자리) · ${c.lib}.total("id"))`,
              c,
            );
          params = sp.params;
          target = { mod: SFK_ID, name: c.name };
        } else if (al === MAG_ID) {
          if (!usesDisp(mod))
            throw E(`Magellan 은 DisPlayer 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 도 필요합니다`, c);
          const sp = hget(MAG_FUNCS, c.canObj ? 'obj.' + c.name : c.name);
          if (!sp)
            throw E(
              `Magellan 에 '${(c.canObj ? 'obj.' : '') + c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(MAG_FUNCS)
                .map(n => (n.startsWith('obj.') ? 'obj.id.' + n.slice(4) : n))
                .join(', ')})`,
              c,
            );
          if (c.canObj && !c.objId) {
            // mag.obj.runAnime(…) = 자기 자신 (귀속된 파일)
            if (!mod.bound)
              throw E(
                `${c.lib}.obj.${c.name}(…) 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 ${c.lib}.obj.id.${c.name}(…))`,
                c,
              );
            c.args.unshift({ k: 'str', v: '', line: c.line, file: c.file });
          }
          params = sp.params;
          target = { mod: MAG_ID, name: c.name };
        } else if (al === 'jawbreaker') builtin();
        else if (al === DIS_ID) disFn();
        else if (al === OJE_ID) ojeFn();
        else if (al === PJ_ID) {
          const sp = hget(PJ_FUNCS, c.name);
          if (!sp)
            throw E(
              `PageJaw 에 '${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(PJ_FUNCS)
                .map(n => c.lib + '.' + n)
                .join(', ')} · 값: ${c.lib}.isClicked("id"))`,
              c,
            );
          params = sp.params;
          target = { mod: PJ_ID, name: c.name };
        } else if (al === STORE_ID) {
          const sp = hget(STORE_FUNCS, c.name);
          if (!sp)
            throw E(
              `Store 에 '${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(STORE_FUNCS)
                .map(n => c.lib + '.' + n)
                .join(', ')} · 값: ${c.lib}.has("모음", "키") · ${c.lib}.count("모음") · ${c.lib}.length("모음"))`,
              c,
            );
          params = sp.params;
          target = { mod: 'store', name: c.name };
        } else if (al === ZER_ID) {
          const sp = hget(ZER_FUNCS, c.name);
          if (!sp)
            throw E(
              `Zerver 에 '${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(ZER_FUNCS)
                .map(n => c.lib + '.' + n)
                .join(', ')} · 값: ${c.lib}.peerOn("이름") · ${c.lib}.peerMsgs("이름"))`,
              c,
            );
          params = sp.params;
          target = { mod: 'jawbreaker', name: c.name, zer: true };
        } else if (al === COL_ID) {
          if (Object.values(mod.uses).includes(OJE_ID))
            throw E('colliders 는 DisPlayer 전용입니다 — obJector (3D) 와는 쓸 수 없습니다', c);
          if (!Object.values(mod.uses).includes(DIS_ID))
            throw E(
              `colliders 는 DisPlayer 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 도 필요합니다`,
              c,
            );
          if (c.name === 'setColliderof')
            throw E(`setColliderof 는 setLink 로 바뀌었습니다 — dis.setLink("id1", "id2"); (둘이 묶여 같이 움직임)`, c);
          const sp = hget(COL_FUNCS, c.canObj ? 'obj.' + c.name : c.name);
          if (!sp)
            throw E(
              `colliders 에 '${c.canObj ? 'obj.' : ''}${c.name}' 명령어가 없습니다 (사용 가능: ${Object.keys(COL_FUNCS)
                .map(n => c.lib + '.' + (n.startsWith('obj.') ? 'obj.id.' + n.slice(4) : n))
                .join(', ')})`,
              c,
            );
          params = sp.params;
          target = { mod: COL_ID, name: c.name };
        } else fromLib(al);
      }
    }
    if ((target.mod === BOX_ID || target.mod === COL_ID) && c.name === 'setMaterial' && c.args.length === 5) {
      // 다섯째 칸 = wakppuBall 말랑함
      if (!Object.values(mod.uses).includes(WAK_ID))
        throw E(
          `setMaterial 의 다섯째 칸 [분할, 블렌딩, 강성, 감쇠] 은 wakppuBall 이 있어야 씁니다 — 이 파일 위쪽에 'Use wakppuBall call wak;' 을 쓰십시오`,
          c,
        );
      params = ['string', 'float', 'float', 'float', 'list'];
    }
    c.target = target;
    if (target.mod === 'jawbreaker' && c.name === 'belongToClass' && !c.belongOk)
      throw E(
        'jaw.belongToClass("id"); 는 .jb 파일의 run{ } 바로 안에 씁니다 (if · loop · 함수 안은 안 됨) — 그 run 이 클래스의 부품이 됩니다',
        c,
      );
    if (target.mod === 'jawbreaker' && c.name === 'extends' && !c.extOk)
      throw E('jaw.extends("부모.jb"); 는 .jb 파일의 run{ } 맨 위 (첫 줄) 에 파일마다 한 번 씁니다', c);
    if (target.mod === 'jawbreaker' && target.name === 'return' && c.leave) {
      // (0.10.2) returnVal();
      if (!curFn)
        throw E(
          'returnVal(); 은 함수(func 이름(...) { }) 안에서 그 함수를 끝낼 때 씁니다 — run{ } 하나를 끝내려면 jaw.terminateThis();',
          c,
        );
      if (curFn.retTy) throw E('값을 돌려주는 함수는 returnVal(값); 으로 끝냅니다', c);
      ex(c.args[0], sc);
      c.ret = true;
      c.retTy = 'int';
      return;
    }
    if (target.mod === 'jawbreaker' && target.name === 'return' && c.args.length === 1) {
      // return(값);
      if (!curFn) throw E('returnVal(값) 은 값을 돌려주는 함수(func 형식 이름(...) { }) 안에서만 씁니다', c);
      if (!curFn.retTy && !curFn.name)
        throw E('이 익명 함수는 값을 돌려주지 않습니다 — func(…) 형식 { } 처럼 ) 뒤에 돌려줄 형식을 쓰세요', c);
      if (!curFn.retTy)
        throw E(
          `함수 '${curFn.name}' 은(는) 값을 돌려주지 않습니다 — 'func 형식 ${curFn.name}(...)' 처럼 돌려줄 형식을 쓰세요`,
          c,
        );
      const a = c.args[0];
      if (isL(curFn.retTy) && a.k === 'mat') {
        a.asList = true;
        a.comp = curFn.retTy === 'compound';
      }
      const t = ex(a, sc);
      const who = curFn.name ? `함수 '${curFn.name}'` : '익명 함수';
      if (curFn.retTy === 'matrix') needMat(a, t, curFn.retDims, `${who} 이(가) 돌려줄 값`);
      else if (!fit(a, t, curFn.retTy))
        throw E(`${tyTxt(t, a)} 값을 돌려줄 수 없습니다 (${who} 은(는) ${curFn.retTy} 를 돌려줌)`, a);
      c.ret = true;
      c.retTy = curFn.retTy;
      c.retDims = curFn.retDims;
      return;
    }
    if (target.mod === DIS_ID && c.name === 'cloneObj') {
      // 새 id 는 빼도 됨 · "이름.%count%" = 복제 번호 (count 라는 변수가 있으면 그 변수)
      if (c.args.length < 1 || c.args.length > 2)
        throw E(`cloneObj 는 ("원본") 또는 ("원본", "새 id") 로 씁니다 (받은 값: ${c.args.length}개)`, c);
      if (c.args.length === 1) params = ['string'];
      else {
        const w = e => {
          if (e.k === 'bin' && e.op === '+') {
            w(e.l);
            w(e.r);
          } else if (e.k === 'id' && e.name === 'count' && !look('count', sc)) {
            e.k = 'str';
            e.v = '%count%';
          }
        };
        w(c.args[1]);
      }
    }
    if (target.mod === SND_ID && c.name === 'break' && c.args.length === 2) params = ['string', 'bit']; // sou.break("스피커", true) = 페이드 무시
    if (target.mod === SND_ID && c.name === 'break' && c.args.length > 2)
      throw E(`sou.break 는 ("스피커") 또는 ("스피커", 페이드 무시 bit) 입니다 (받은 값: ${c.args.length}개)`, c);
    if (c.oje && c.name === 'setPolyPanel' && c.args.length === 5)
      params = ['mat12', 'mat12', 'mat12', 'string', 'color'];
    if (c.oje && c.name === 'setPolyPanel' && c.args.length !== 5 && c.args.length !== 6)
      throw E(
        `setPolyPanel 은 꼭짓점 3개 또는 4개 ([x, y]) 다음에 "id" · 색을 씁니다 (예: oje.setPolyPanel([0, 0], [2, 0], [1, 2], "tri", "#ffffff");)`,
        c,
      );
    if (target.mod === DIS_ID && c.name === 'setObjPlg' && c.args.length === 5)
      params = ['mat12', 'mat12', 'mat12', 'string', 'color']; // 꼭짓점 3개
    if (target.mod === DIS_ID && c.name === 'setObjPlg' && c.args.length !== 5 && c.args.length !== 6)
      throw E(
        `setObjPlg 는 꼭짓점 3개 또는 4개 다음에 "id" · 색을 씁니다 (예: dis.setObjPlg([0, 0], [100, 0], [50, 80], "tri", "#ffffff");)`,
        c,
      );
    // label("이름"); — 줄 라벨 (아무것도 하지 않는 문장) · goTo("이름"); — 그 라벨이 있는 줄로 (같은 파일 · 줄 번호 goTo 와 같은 규칙)
    if (target.mod === 'jawbreaker' && c.name === 'label' && c.args.length === 1) {
      const a = c.args[0];
      if (a.k !== 'str') throw E(`label 이름은 따옴표 안의 문자열 상수여야 합니다 (예: label("메뉴");)`, a);
      if (!/^[^\s"]+$/.test(a.v)) throw E(`label 이름은 빈칸 없이 한 단어로 씁니다 (받은 값: "${a.v}")`, a);
      if (!mod.labelSeen) mod.labelSeen = new Map();
      if (mod.labelSeen.has(a.v) && mod.labelSeen.get(a.v) !== c.line)
        throw E(
          `label("${a.v}") 이(가) 두 번 있습니다 (${mod.labelSeen.get(a.v)}번째 줄 · ${c.line}번째 줄) — 한 파일 안에서 라벨 이름은 하나씩`,
          a,
        );
      mod.labelSeen.set(a.v, c.line);
    }
    if (target.mod === 'jawbreaker' && c.name === 'goTo' && c.args.length === 1 && c.args[0].k === 'str') {
      if (!mod.gotoLabels) {
        // 이 파일의 label("이름") → 줄 (같은 이름이 둘이면 오류)
        const m = new Map();
        const walk = l => {
          for (const x of l) {
            if (
              x.k === 'call' &&
              x.name === 'label' &&
              x.args &&
              x.args.length === 1 &&
              x.args[0].k === 'str' &&
              (x.lib == null || hget(mod.uses, x.lib) === 'jawbreaker')
            ) {
              if (m.has(x.args[0].v))
                throw E(
                  `label("${x.args[0].v}") 이(가) 두 번 있습니다 (${m.get(x.args[0].v)}번째 줄 · ${x.line}번째 줄) — 한 파일 안에서 라벨 이름은 하나씩`,
                  x,
                );
              m.set(x.args[0].v, x.line);
            }
            if (x.body) walk(x.body);
            if (x.then) walk(x.then);
            if (x.else) walk(x.else);
          }
        };
        walk(mod.ast);
        mod.gotoLabels = m;
      }
      const a = c.args[0],
        ln = mod.gotoLabels.get(a.v);
      if (ln === undefined) throw E(`goTo("${a.v}"): 이 파일에 label("${a.v}"); 이(가) 없습니다`, a);
      c.gotoLabel = a.v;
      c.args[0] = { k: 'num', v: ln, raw: String(ln), line: a.line, file: a.file }; // 줄 번호 goTo 로 바꿈 (아래 검사 · 실행 · C 변환은 그대로)
    }
    if (c.args.length !== params.length)
      throw E(`'${c.name}' 은(는) 값 ${params.length}개가 필요합니다 (받은 값: ${c.args.length}개)`, c);
    const isObjSet = (target.mod === DIS_ID || target.mod === COL_ID) && OBJ_SET.has(c.name);
    c.args.forEach((a, i) => {
      const pt = params[i];
      objCtx = isObjSet;
      if (pt === 'json' && a.k === 'mat') {
        a.asList = true;
        a.comp = true;
      }
      if (isL(pt) && a.k === 'mat') {
        a.asList = true;
        a.comp = pt === 'compound';
      } // mag.setasAnime(["a", "b"], …) · 함수의 list · compound 매개변수   // jaw.setJson("id", [1, "a", [2, 3]]) — compound
      const zerH = !!target.zer && c.name === 'handle';
      if (zerH && i === 1 && a.k === 'mat') a.asList = true; // zer.handle 의 키 [키, …] = 글자 리스트
      let t;
      try {
        t = ex(a, sc);
      } finally {
        objCtx = false;
      }
      if (zerH && i === 2) {
        // (0.10.1) zer.handle 의 처리 함수: func(compound) 또는 func(compound) string (check.c 와 같음)
        const S = isFn(t) ? fnSig(t) : null;
        if (!S || S.pt.length !== 1 || S.pt[0] !== 'compound' || (S.ret && S.ret !== 'string'))
          throw E(
            `zer.handle 의 3번째 값은 func(compound) 또는 func(compound) string 함수입니다 (받은 값: ${tyTxt(t, a)}) — 받은 것 m 을 받고, 글자를 돌려주면 그것으로 답함`,
            a,
          );
        return;
      }
      if (
        tyHasFn(t) &&
        (!target.def || target.mod === '@meth' || pt === 'data') &&
        !(target.mod === 'jawbreaker' && (c.name === 'print' || c.name === 'log'))
      )
        noFn(a, t, `'${c.name}'`); // (0.10.1) 함수 값은 명령어 · 메서드로 넘기지 않음 (print · log 는 보여 주기만)
      if (pt === 'json') return;
      /*DEV-START*/ if (target.mod === '@ext' && (pt === 'list' || pt === 'matrix')) {
        // 사용자 라이브러리의 리스트 · 행렬 인자 (검사 때 알 수 있는 것만 · 나머지는 실행 때 jbxArg) — 실행기 check.c 의 ext_arg 와 같게
        const x = target.spec[i];
        if (x.k === 'list') {
          if (t !== 'any' && !isL(t))
            throw E(`'${c.name}' 의 ${i + 1}번째 값은 리스트여야 합니다 (받은 형식: ${tyTxt(t, a)})`, a);
          const n = a.k === 'mat' && a.asList ? (a.empty ? 0 : a.rows[0].length) : -1;
          if (!x.var && n >= 0 && n !== x.n)
            throw E(`'${c.name}' 의 ${i + 1}번째 값은 항목이 ${x.n}개인 리스트여야 합니다 (받은 것: ${n}개)`, a);
          return;
        }
        if (t !== 'any' && t !== 'matrix')
          throw E(`'${c.name}' 의 ${i + 1}번째 값은 행렬이어야 합니다 (받은 형식: ${tyTxt(t, a)})`, a);
        if (t === 'matrix' && a.dims && ((x.r && a.dims[0] !== x.r) || (x.c && a.dims[1] !== x.c)))
          throw E(
            `'${c.name}' 의 ${i + 1}번째 값은 ${jbxMatTxt(x)} 행렬이어야 합니다 (받은 값: matrix[${a.dims[0]}, ${a.dims[1]}])`,
            a,
          );
        return;
      } /*DEV-END*/
      if (pt === 'mat12') {
        needMat(a, t, [1, 2], `'${c.name}' 의 ${i + 1}번째 값`);
        return;
      }
      if (pt === 'mat13') {
        needMat(a, t, [1, 3], `'${c.name}' 의 ${i + 1}번째 값`);
        return;
      }
      if (target.def && (pt === 'data' || t === 'data')) return; // 함수의 data 매개변수 ↔ 무엇이든
      if (pt === 'matrix' && target.def) {
        needMat(a, t, target.def.params[i].dims, `'${c.name}' 의 ${i + 1}번째 값`);
        return;
      } // 함수의 행렬 매개변수
      if (pt === 'color') {
        colorCheck(a, t, `'${c.name}' 의 ${i + 1}번째 값(색)`);
        return;
      }
      if (pt !== 'any' && !fit(a, t, pt))
        throw E(`'${c.name}' 의 ${i + 1}번째 값은 ${pt} 형식이어야 합니다 (받은 형식: ${tyTxt(t, a)})`, a);
    });
    if (target.mod === 'jawbreaker' && c.name === 'loadJson') {
      // jaw.loadJson("경로.json", "compound 변수 이름")
      const a = c.args[1];
      if (a.k !== 'str')
        throw E(
          `loadJson 의 두 번째 값은 compound 변수 이름을 "따옴표" 로 씁니다 (예: jaw.loadJson("save.json", "sav");)`,
          a,
        );
      const i = look(a.v, sc);
      if (!i) throw undecl(a.v, a) || E(`변수 '${a.v}' 이(가) 선언되지 않았습니다 (var compound call ${a.v}; 로 먼저 만드세요)`, a);
      if (i.ty !== 'compound')
        throw E(`loadJson 은 compound 변수에만 넣을 수 있습니다 ('${a.v}' 은(는) ${tyTxt(i.ty, i)})`, a);
      c.jinfo = i;
      c.jname = a.v;
    }
    if (target.mod === DIS_ID && c.name === 'setParent') {
      if (c.relChild === undefined) throw E(`setParent 는 'dis.setParent() ("자식") as ("부모");' 형태로 씁니다`, c);
      for (const x of [c.relChild, c.relParent]) {
        const t = ex(x, sc);
        if (!fit(x, t, 'string'))
          throw E(`setParent 의 ( ) 안에는 오브젝트 id (문자열)를 씁니다 (받은 형식: ${tyTxt(t, x)})`, x);
      }
    }
    if (
      target.mod === COL_ID &&
      (c.name === 'setCollider' || c.name === 'setColider') &&
      c.args[3].k === 'num' &&
      (c.args[3].v < 0 || c.args[3].v > 1)
    )
      throw E(`탄성계수는 0 ~ 1 사이입니다 (받은 값: ${c.args[3].raw})`, c.args[3]);
    // dis.moveObj("id") to [x, y] for ms;
    const isMove = target.mod === DIS_ID && c.name === 'moveObj';
    if (target.mod === CAN_ID && c.name === 'bindInput') {
      // can.bindInput("버튼 id") to ("키");
      if (c.toExpr === undefined) throw E(`bindInput 은 ${c.lib}.bindInput("버튼 id") to ("키"); 로 씁니다`, c);
      if (c.forExpr) throw E(`bindInput 뒤에는 for 를 쓸 수 없습니다`, c.forExpr);
      const kt = ex(c.toExpr, sc);
      if (!fit(c.toExpr, kt, 'string'))
        throw E(
          `bindInput 의 to 에는 키 이름(문자열)을 넣습니다 (예: to ("space")) — 받은 형식: ${tyTxt(kt, c.toExpr)}`,
          c.toExpr,
        );
    } else if (target.mod === 'jawbreaker' && c.name === 'hookClass') {
      // jaw.hookClass("클래스") to ("오브젝트");
      if (c.toExpr === undefined) throw E('hookClass 는 jaw.hookClass("클래스 id") to ("오브젝트 id"); 로 씁니다', c);
      if (c.forExpr) throw E('hookClass 뒤에는 for 를 쓸 수 없습니다', c.forExpr);
      const kt = ex(c.toExpr, sc);
      if (!fit(c.toExpr, kt, 'string'))
        throw E(
          `hookClass 의 to 에는 오브젝트 id (문자열) 를 넣습니다 (예: to ("enemy")) — 받은 형식: ${tyTxt(kt, c.toExpr)}`,
          c.toExpr,
        );
    } else if (c.toExpr !== undefined && !isMove)
      throw E(`'to' 는 dis.moveObj(...) · can.bindInput(...) 뒤에서만 쓸 수 있습니다`, c);
    if (c.oje && c.name === 'setPanel')
      for (let i = 0; i < 2; i++) {
        // 꼭짓점 [x, y, z] (또는 예전 [x, y])
        const a = c.args[i],
          t = ex(a, sc);
        if (t === 'any') continue;
        if (t !== 'matrix' || (a.dims && !(a.dims[0] === 1 && (a.dims[1] === 2 || a.dims[1] === 3))))
          throw E(`setPanel 의 ${i + 1}번째 값은 꼭짓점 [x, y, z] (또는 [x, y]) 입니다 (받은 값: ${tyTxt(t, a)})`, a);
      }
    if (c.oje && c.name === 'rotateObj' && c.args.length === 4) {
      // oje.rotateObj("id", "축", 각도, 종류) for ms;
      const a = c.args[1],
        e = c.args[3];
      if (a && a.k === 'str' && !/^[xyz]$/i.test(a.v))
        throw E(`rotateObj 의 축은 "x" · "y" · "z" 입니다 (받은 값: "${a.v}")`, a);
      if (e && e.k === 'num' && !(e.v >= 0 && e.v <= 6 && e.v === Math.trunc(e.v)))
        throw E(
          `rotateObj 의 이징 종류는 0 ~ 6 입니다 (0 이징 없음 · 1 ease in-out · 2 ease in · 3 ease out · 4 sin in-out · 5 sin in · 6 sin out — 받은 값: ${e.raw ?? e.v})`,
          e,
        );
      if (c.toExpr !== undefined)
        throw E(`rotateObj 뒤에는 to 를 쓸 수 없습니다 — ${c.lib}.rotateObj("id", "y", 90, 3) for ms; 로 씁니다`, c);
    }
    if (target.mod === DIS_ID && c.name === 'moveEase') {
      const e = c.args[2];
      if (e && e.k === 'num' && !(e.v >= 0 && e.v <= 6 && e.v === Math.trunc(e.v)))
        throw E(
          `moveEase 의 이징 종류는 0 ~ 6 입니다 (0 이징 없음 · 1 ease in-out · 2 ease in · 3 ease out · 4 sin in-out · 5 sin in · 6 sin out — 받은 값: ${e.raw ?? e.v})`,
          e,
        );
      if (c.toExpr !== undefined)
        throw E(`moveEase 뒤에는 to 를 쓸 수 없습니다 — ${c.lib}.moveEase("id", [x, y], 종류) for ms; 로 씁니다`, c);
    }
    if (c.forExpr && !isMove) {
      if (
        !(
          target.mod === DIS_ID &&
          (TWEEN_SET.has(c.name) || c.name === 'moveEase' || (c.oje && c.name === 'rotateObj' && c.args.length === 4))
        ) &&
        !(target.mod === CAM_ID && c.name === 'moveCamto') &&
        !(target.mod === YUN_ID && (c.name === 'moveCamto' || c.name === 'rotateCam')) &&
        !(target.mod === 'jawbreaker' && (c.name === 'setAlert' || c.name === 'moveCs'))
      )
        throw E(
          `'for' 는 moveObj · moveEase · setObjPos · setObjScale · setObjAlpha · setObjColor · setObjOverlay 뒤에서만 쓸 수 있습니다 (예: dis.setObjAlpha("id", 0) for 500;)`,
          c.forExpr,
        );
      const ft = ex(c.forExpr, sc);
      if (ft === 'any') c.forExpr.chk = 'int';
      else if (ft !== 'int' && ft !== 'bit')
        throw E(`for 다음은 걸리는 시간 ms(int)입니다 (받은 형식: ${tyTxt(ft, c.forExpr)})`, c.forExpr);
    }
    if (c.easeExpr) {
      // ease ("이름"): moveObj · setObjPos 의 for 이동에만
      if (!(
        isMove ||
        (target.mod === 'jawbreaker' && c.name === 'moveCs') ||
        (target.mod === DIS_ID && c.name === 'setObjPos')
      ))
        throw E(
          `'ease' 는 dis.moveObj · dis.setObjPos 뒤에서만 쓸 수 있습니다 (예: dis.moveObj("id") to [100, 0] for 500 ease ("sinleft");)`,
          c.easeExpr,
        );
      if (!c.forExpr && c.name !== 'moveCs')
        throw E(
          `'ease' 는 'for ms' 와 함께 씁니다 (예: dis.moveObj("id") to [100, 0] for 500 ease ("sin");)`,
          c.easeExpr,
        );
      const et = ex(c.easeExpr, sc);
      if (et !== 'string' && et !== 'any' && !(et === 'int' && c.name === 'moveCs'))
        throw E(
          `ease 다음은 이름(문자열)입니다 — "linear" · "sin" · "sinleft" · "sinright" (받은 형식: ${tyTxt(et, c.easeExpr)})`,
          c.easeExpr,
        );
      if (c.easeExpr.k === 'str' && !EASES[String(c.easeExpr.v).toLowerCase()])
        throw E(EASE_BAD(c.easeExpr.v), c.easeExpr);
    }
    if (isMove) {
      if (c.toExpr === undefined)
        throw E(`moveObj 는 갈 위치를 'to' 로 정해야 합니다 (예: dis.moveObj("yaju") to [100, 200] for 500;)`, c);
      objCtx = true;
      let t;
      try {
        t = ex(c.toExpr, sc);
      } finally {
        objCtx = false;
      }
      needMat(c.toExpr, t, [1, 2], `moveObj 의 to (위치 [x, y])`);
      if (c.forExpr) {
        const ft = ex(c.forExpr, sc);
        if (ft !== 'int' && ft !== 'bit')
          throw E(`for 다음은 걸리는 시간 ms(int)입니다 (받은 형식: ${tyTxt(ft, c.forExpr)})`, c.forExpr);
      }
    }
    // mag.importFile("경로") save as ("id");
    const isImport = target.mod === MAG_ID && c.name === 'importFile';
    if (
      c.saveAs !== undefined &&
      !isImport &&
      !(target.mod === MAG_ID && c.name === 'setasTexture') &&
      !(target.mod === 'jawbreaker' && c.name === 'deBug')
    )
      throw E(`'save as' 는 mag.importFile(...) · mag.setasTexture(...) · jaw.deBug(...) 뒤에서만 쓸 수 있습니다`, c);
    if (target.mod === MAG_ID && c.name === 'setasTexture') {
      // mag.setasTexture("이미지", [x1, y1], [x2, y2]) save as ("텍스쳐 id");
      if (c.saveAs === undefined)
        throw E(
          `setasTexture 는 텍스쳐 id 를 'save as' 로 정해야 합니다 (예: ${c.lib}.setasTexture("hero", [0, 0], [32, 32]) save as ("walk1");)`,
          c,
        );
      const st = ex(c.saveAs, sc);
      if (st !== 'string' && st !== 'any')
        throw E(`save as 다음은 id 문자열입니다 (받은 형식: ${tyTxt(st, c.saveAs)})`, c.saveAs);
      if (st === 'any') c.saveAs.chk = 'string';
    }
    if (target.mod === MAG_ID && c.name === 'setasAnime' && c.args[0].k === 'mat')
      for (const x of c.args[0].rows[0]) {
        // C 에서도 바로 쓰게: 항목은 텍스쳐 id 문자열
        if (x.ty === 'any') x.chk = 'string';
        else if (x.ty !== 'string')
          throw E(`애니메이션의 프레임은 텍스쳐 id 문자열입니다 (받은 형식: ${tyTxt(x.ty, x)})`, x);
      }
    if (target.mod === MAG_ID && c.name === 'importFolder') {
      // mag.importFolder("경로"); — 그 폴더(하위 폴더 포함)의 파일에 모두 이름을 붙임 · 이름 = 확장자를 뺀 파일 이름
      const a = c.args[0];
      if (a.k !== 'str')
        throw E(
          `importFolder 경로는 따옴표 안의 문자열 상수여야 합니다 (예: ${c.lib}.importFolder("assets/sounds");)`,
          a,
        );
      const raw = a.v.replace(/\/+$/, '');
      const n = raw === '' || raw === '.' ? '' : resolveTaskPath(raw, mod.file);
      if (n === null) throw E(`경로가 프로젝트 폴더 밖을 가리킵니다: ${a.v}`, a);
      const pre = n ? n + '/' : '',
        seen = new Map(),
        list = [];
      for (const f of Object.keys(prog.files).sort()) {
        if (!f.startsWith(pre)) continue;
        if (!IMG_RE.test(f) && !AUD_RE.test(f) && !TTF_RE.test(f) && !TL_RE.test(f) && !OBJ_RE.test(f)) continue;
        const nm = f.slice(f.lastIndexOf('/') + 1).replace(/\.[^.]+$/, '');
        if (seen.has(nm))
          throw E(
            `importFolder: 이름 '${nm}' 이(가) 겹칩니다 — ${seen.get(nm)} · ${f} (파일 이름을 바꾸거나 importFile 로 따로 이름을 붙이세요)`,
            a,
          );
        seen.set(nm, f);
        list.push([nm, f]);
      }
      if (!list.length)
        throw E(`'${n || '(프로젝트 최상위)'}' 폴더에 불러올 파일이 없습니다 (이미지 · 소리 · 글꼴 · 타일맵)`, a);
      c.folderFiles = list;
    }
    if (isImport) {
      if (c.saveAs === undefined)
        throw E(
          `importFile 은 저장할 id 를 'save as' 로 정해야 합니다 (예: ${c.lib}.importFile("img/hero.png") save as ("hero");)`,
          c,
        );
      const a = c.args[0];
      if (a.k !== 'str')
        throw E(
          `importFile 경로는 따옴표 안의 문자열 상수여야 합니다 (예: ${c.lib}.importFile("img/hero.png") save as ("hero");)`,
          a,
        );
      const n = resolveTaskPath(a.v, mod.file);
      if (n === null) throw E(`경로가 프로젝트 폴더 밖을 가리킵니다: ${a.v}`, a);
      if (!Object.hasOwn(prog.files, n))
        throw E(`프로젝트에 '${n}' 파일이 없습니다 (이미지는 불러오기 · 끌어다 놓기로 프로젝트에 넣으세요)`, a);
      if (!IMG_RE.test(n) && !AUD_RE.test(n) && !TTF_RE.test(n) && !TL_RE.test(n) && !OBJ_RE.test(n))
        throw E(
          `importFile 은 이미지(.png · .jpg · .gif · .webp · .bmp) · 소리(.wav · .mp3 · .ogg · .m4a) · 글꼴(.ttf · .otf) · 타일맵(.tl) · 3D 모델(.obj) 파일만 불러옵니다: ${n}`,
          a,
        );
      c.imgPath = n;
      const st = ex(c.saveAs, sc);
      if (st !== 'string' && st !== 'any')
        throw E(`save as 다음은 id 문자열입니다 (받은 형식: ${tyTxt(st, c.saveAs)})`, c.saveAs);
      if (st === 'any') c.saveAs.chk = 'string';
    }
    // dis.getVar("id", "이름") as 변수;
    const isStore =
      target.mod === 'store' && ['get', 'keys', 'items', 'itemsRange', 'keysRange', 'itemAt'].includes(c.name);
    if (isStore) {
      // db.get("모음", "키") as ("v") · db.keys("모음") as ("k") · db.items("모음") as ("c")
      if (c.asName === undefined || !c.asQ)
        throw E(
          `${c.name} 은(는) 받을 변수를 as ("이름") 으로 정합니다 (예: ${c.lib}.${c.name === 'get' ? 'get("users", "lee")' : c.name === 'keys' ? 'keys("users")' : 'items("log")'} as ("v");)`,
          c,
        );
      const i = look(c.asName, sc);
      if (!i) throw undecl(c.asName, { line: c.asLine }) || E(`변수 '${c.asName}' 이(가) 선언되지 않았습니다`, { line: c.asLine });
      if (c.name !== 'get' && c.name !== 'itemAt' && i.ty !== 'compound')
        throw E(`${c.name} 는 compound 변수에 넣습니다 ('${c.asName}' 은(는) ${tyTxt(i.ty, i)})`, { line: c.asLine });
      if (i.ty === 'matrix' || i.ty === 'data')
        throw E(
          `저장된 값은 int · float · string · bit · list · compound 변수에 넣습니다 ('${c.asName}' 은(는) ${tyTxt(i.ty, i)})`,
          { line: c.asLine },
        );
      c.asInfo = i;
    } else if (target.mod === 'store' && c.asName !== undefined)
      throw E(
        `Store 의 ${c.name} 는 as 없이 씁니다 (as 는 get · keys · items · itemsRange · keysRange · itemAt 뒤에)`,
        c,
      );
    const isPaste = target.mod === 'jawbreaker' && c.name === 'pasteText';
    if (isPaste) {
      // jaw.pasteText() as ("s"); — string 변수
      if (c.asName === undefined || !c.asQ)
        throw E('pasteText 는 받을 string 변수를 as ("이름") 으로 정합니다 (예: jaw.pasteText() as ("s");)', c);
      const i = look(c.asName, sc);
      if (!i) throw undecl(c.asName, { line: c.asLine }) || E(`변수 '${c.asName}' 이(가) 선언되지 않았습니다`, { line: c.asLine });
      if (i.ty !== 'string')
        throw E(`pasteText 는 string 변수에만 넣을 수 있습니다 ('${c.asName}' 은(는) ${tyTxt(i.ty, i)})`, {
          line: c.asLine,
        });
      c.asInfo = i;
    }
    const isExOpen = target.mod === 'jawbreaker' && c.name === 'openExFile',
      isCopy = target.mod === 'jawbreaker' && (c.name === 'copyFileData' || isExOpen),
      isPeer = target.mod === 'jawbreaker' && (c.name === 'ask' || c.name === 'receive' || c.name === 'receiveFor'),
      isWeb = target.mod === 'jawbreaker' && (c.name === 'get' || c.name === 'request');
    if (
      c.asName !== undefined &&
      !(target.mod === DIS_ID && c.name === 'getVar') &&
      !isCopy &&
      !isPaste &&
      !isPeer &&
      !isWeb &&
      !isStore
    )
      throw E(
        `'as' 는 dis.getVar(...) · jaw.copyFileData(...) · jaw.pasteText() · zer.ask · receive · get · request 뒤에서만 쓸 수 있습니다`,
        c,
      );
    if (isWeb) {
      // zer.get("주소") as ("v") · zer.request(방법, 주소, 본문, 머리) as ("v") — string = 본문 · int = 상태 · compound = [상태, 본문 (JSON 이면 값)]
      if (c.asName === undefined || !c.asQ)
        throw E(`${c.name} 은(는) 답을 받을 변수를 as ("이름") 으로 정합니다 (예: zer.get("https://…") as ("v");)`, c);
      const i = look(c.asName, sc);
      if (!i) throw undecl(c.asName, { line: c.asLine }) || E(`변수 '${c.asName}' 이(가) 선언되지 않았습니다`, { line: c.asLine });
      if (i.ty !== 'string' && i.ty !== 'int' && i.ty !== 'compound')
        throw E(
          `${c.name} 의 답은 string (본문) · int (상태) · compound ([상태, 본문]) 변수에 넣습니다 ('${c.asName}' 은(는) ${tyTxt(i.ty, i)})`,
          { line: c.asLine },
        );
      c.asInfo = i;
    }
    if (isPeer) {
      // jaw.ask(…) as ("변수") · jaw.receive("이름") as ("compound 변수")
      if (c.asName === undefined || !c.asQ)
        throw E(
          `${c.name} 은(는) 받을 변수를 as ("이름") 으로 정합니다 (예: zer.${c.name === 'ask' ? 'ask("p", "score", [3, 4])' : 'receive("p")'} as ("v");)`,
          c,
        );
      const i = look(c.asName, sc);
      if (!i) throw undecl(c.asName, { line: c.asLine }) || E(`변수 '${c.asName}' 이(가) 선언되지 않았습니다`, { line: c.asLine });
      if (c.name !== 'ask' && i.ty !== 'compound')
        throw E(`receive 는 compound 변수에 [이름, 값] 으로 넣습니다 ('${c.asName}' 은(는) ${tyTxt(i.ty, i)})`, {
          line: c.asLine,
        });
      if (i.ty === 'matrix' || i.ty === 'data')
        throw E(
          `ask 의 답은 int · float · string · bit · list · compound 변수에 넣습니다 ('${c.asName}' 은(는) ${tyTxt(i.ty, i)})`,
          { line: c.asLine },
        );
      c.asInfo = i;
    }
    if (isCopy) {
      // jaw.copyFileData("경로") as ("data 변수");
      if (isExOpen && (c.asName === undefined || !c.asQ))
        throw E('openExFile 은 받을 변수를 as ("이름") 으로 정합니다 (예: jaw.openExFile("png|jpg") as ("pic");)', c);
      if (c.asName === undefined || !c.asQ)
        throw E(
          'copyFileData 는 받을 data 변수를 as ("이름") 으로 정합니다 (예: jaw.copyFileData("doc/a.txt") as ("doc");)',
          c,
        );
      const i = look(c.asName, sc);
      if (!i)
        throw undecl(c.asName, { line: c.asLine }) || E(`변수 '${c.asName}' 이(가) 선언되지 않았습니다 (var data call ${c.asName}; 로 먼저 만드세요)`, {
          line: c.asLine,
        });
      if (isExOpen ? i.ty !== 'data' && i.ty !== 'string' : i.ty !== 'data')
        throw E(
          isExOpen
            ? `openExFile 은 data 나 string 변수에 넣습니다 ('${c.asName}' 은(는) ${tyTxt(i.ty, i)})`
            : `copyFileData 는 data 변수에만 넣을 수 있습니다 ('${c.asName}' 은(는) ${tyTxt(i.ty, i)})`,
          { line: c.asLine },
        );
      c.asInfo = i;
    }
    if (target.mod === DIS_ID && c.name === 'getVar') {
      if (c.asName === undefined)
        throw E(`getVar 는 받을 변수를 'as' 로 정해야 합니다 (예: dis.getVar("yaju", "scale[1, 2]") as s;)`, c);
      const info = look(c.asName, sc);
      if (!info)
        throw undecl(c.asName, { line: c.asLine }) || E(`변수 '${c.asName}' 이(가) 선언되지 않았습니다 (getVar 로 받을 변수를 먼저 만드세요)`, {
          line: c.asLine,
        });
      c.asInfo = info;
      const nameArg = c.args[1];
      if (nameArg.k === 'str') {
        const pv = parseObjVar(nameArg.v);
        if (!pv)
          throw E(
            `getVar 이름은 coord(position) · scale · color · text 중 하나입니다 (성분은 "scale[1, 2]") — 받은 값: "${nameArg.v}"`,
            nameArg,
          );
        if (pv.idx) {
          if (STR_KEYS.has(pv.key) || pv.key === 'istrig') throw E(`${pv.key} 에는 [행, 열] 성분이 없습니다`, nameArg);
          if (pv.idx[0] !== 1 || pv.idx[1] < 1 || pv.idx[1] > 2)
            throw E(
              `${pv.key === 'pos' ? 'coord' : 'scale'} 는 (1, 2) 행렬이라 성분은 [1, 1] 또는 [1, 2] 입니다`,
              nameArg,
            );
          if (!assignable(info.ty, 'float'))
            throw E(
              `행렬 성분(float)은 ${tyTxt(info.ty, info)} 변수 '${c.asName}' 에 넣을 수 없습니다 (float 변수가 필요)`,
              { line: c.asLine },
            );
        } else if (pv.key === 'istrig') {
          if (!assignable(info.ty, 'bit'))
            throw E(`istrigged(bit)는 ${tyTxt(info.ty, info)} 변수 '${c.asName}' 에 넣을 수 없습니다`, {
              line: c.asLine,
            });
        } else if (STR_KEYS.has(pv.key)) {
          if (info.ty !== 'string')
            throw E(
              `${pv.key}(string)는 ${tyTxt(info.ty, info)} 변수 '${c.asName}' 에 넣을 수 없습니다 (string 변수가 필요)`,
              { line: c.asLine },
            );
        } else if (info.ty !== 'matrix' || !sameDims(info.dims, [1, 2]))
          throw E(
            `${pv.key === 'pos' ? 'coord' : 'scale'} 는 matrix[1, 2] 라서 ${tyTxt(info.ty, info)} 변수 '${c.asName}' 에 넣을 수 없습니다`,
            { line: c.asLine },
          );
      }
    }
    if (target.mod === 'jawbreaker' && (target.name === 'sendto' || target.name === 'setup')) {
      if (isLib) throw E(`${target.name} 는 코드 파일(.jb) 의 run{ } 안에서만 쓸 수 있습니다`, c);
      if (!c.taskPath)
        throw E(`${target.name} 경로는 따옴표 안의 문자열 상수여야 합니다 (예: jaw.${target.name}("tools/a.jb");)`, c);
    }
    // break() / return(): 가장 안쪽 loop 가 대상, loop 가 없으면 가장 안쪽 if (else if 묶음 전체)
    if (target.mod === 'jawbreaker' && target.name === 'goTo' && c.args[0] && c.args[0].k === 'num') {
      const ln = c.args[0].v;
      if (!Number.isInteger(ln) || ln < 1)
        throw E(`goTo 의 줄 번호는 1 이상의 정수입니다 (받은 값: ${c.args[0].raw})`, c.args[0]);
      if (!mod.stmtLines) {
        // 이 파일의 모든 문장 시작 줄 · goTo 마다 '지금 블록이나 바깥 블록' (run · func 몸통까지) 의 문장 목록들
        const set = new Set(),
          reach = new Map();
        const walk = (l, st) => {
          const st2 = [...st, l];
          for (const x of l) {
            set.add(x.line);
            if (x.k === 'call') reach.set(x, st2);
            if (x.body) walk(x.body, x.k === 'loop' ? st2 : []); // run · func 몸통은 새로 시작 (바깥으로는 못 감)
            if (x.then) walk(x.then, st2);
            if (x.else) walk(x.else, st2);
          }
        };
        for (const x of mod.ast) {
          set.add(x.line);
          if (x.body) walk(x.body, []);
        }
        mod.stmtLines = set;
        mod.gotoReach = reach;
      }
      if (!mod.stmtLines.has(ln))
        throw E(`goTo(${ln}): ${ln}번째 줄에 문장이 없습니다 (그 줄에서 시작하는 문장으로만 갈 수 있음)`, c.args[0]);
      {
        const st = mod.gotoReach.get(c);
        if (st && !st.some(l => l.some(x => x.line === ln)))
          throw E(
            `goTo(${c.gotoLabel != null ? '"' + c.gotoLabel + '" → ' + ln : ln}): ${ln}번째 줄은 지금 있는 블록이나 그 바깥 블록의 문장이 아닙니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)`,
            c.args[0],
          );
      }
    }
    if (target.mod === 'jawbreaker' && (target.name === 'break' || target.name === 'return')) {
      let tg = null;
      for (let i = cs.length - 1; i >= 0; i--)
        if (cs[i].kind === 'loop') {
          tg = cs[i].node;
          break;
        }
      if (!tg && cs.length) tg = cs[cs.length - 1].node;
      if (!tg) throw E(`${target.name}() 는 반복문(loop)이나 조건문(if) 안에서만 쓸 수 있습니다`, c);
      c.jump = tg;
      if (tg.k === 'if') {
        tg.jumpTarget = true;
        tg[target.name === 'break' ? 'jBreak' : 'jReturn'] = true;
      }
    }
    if (
      target.mod === DIS_ID &&
      target.name === 'setObjAlpha' &&
      c.args[1].k === 'num' &&
      c.args[1].isFloat &&
      (c.args[1].v < 0 || c.args[1].v > 1)
    )
      throw E(`투명도는 소수면 0 (안 보임) ~ 1 (불투명), 정수면 0 ~ 255 입니다 (받은 값: ${c.args[1].raw})`, c.args[1]);
    if (
      target.mod === DIS_ID &&
      target.name === 'setObjAlpha' &&
      c.args[1].k === 'num' &&
      !c.args[1].isFloat &&
      (c.args[1].v < 0 || c.args[1].v > 255)
    )
      throw E(`투명도는 0 (안 보임) ~ 255 (불투명) 입니다 · 소수로 쓰면 0 ~ 1 (받은 값: ${c.args[1].raw})`, c.args[1]);
    if (target.mod === DIS_ID && target.name === 'setObjCyl' && c.args[2].k === 'num' && c.args[2].v < 0)
      throw E(`반지름은 0 이상이어야 합니다 (받은 값: ${c.args[2].raw})`, c.args[2]);
    if (
      target.mod === DIS_ID &&
      target.name === 'tagObj' &&
      c.args[1].k === 'str' &&
      (!c.args[1].v || /[<>]/.test(c.args[1].v))
    )
      throw E(
        `태그 이름은 비어 있거나 < > 가 들어갈 수 없습니다 (붙일 때는 "enemy", 부를 때는 "<enemy>") — 받은 값: "${c.args[1].v}"`,
        c.args[1],
      );
    if (
      target.mod === DIS_ID &&
      (target.name === 'setTextNudge' || target.name === 'setObjNudge') &&
      c.args[1].k === 'str' &&
      !parseNudge(c.args[1].v)
    )
      throw E(NUDGE_BAD(c.args[1].v), c.args[1]);
    if (target.mod === DIS_ID && target.name === 'setFont' && c.args[0].k === 'str') {
      // 상수: 프로젝트 안 .ttf 경로 · 아니면 (Magellan 이 있으면) importFile 로 붙인 이름
      const a = c.args[0],
        n = resolveTaskPath(a.v, mod.file),
        mag = Object.values(mod.uses).includes(MAG_ID);
      if (n !== null && Object.hasOwn(prog.files, n)) {
        if (!TTF_RE.test(n)) throw E(`setFont 은 .ttf · .otf 글꼴 파일만 씁니다: ${n}`, a);
        c.fontPath = n;
      } else if (!mag)
        throw E(
          TTF_RE.test(a.v)
            ? `프로젝트에 '${n || a.v}' 파일이 없습니다 (글꼴은 불러오기 · 끌어다 놓기로 프로젝트에 넣으세요)`
            : `setFont 에는 .ttf 경로를 씁니다 (Magellan 을 쓰면 mag.importFile 로 붙인 이름도) — 받은 값: "${a.v}"`,
          a,
        );
    }
    if (target.mod === DIS_ID && target.name === 'setTilemap') {
      // 콜라이더를 깔므로 colliders 필요 · 상수 경로면 미리 확인
      if (!Object.values(mod.uses).includes(COL_ID))
        throw E(`setTilemap 은 콜라이더도 깔아서 이 파일에 'Use colliders call 별칭;' 이 필요합니다`, c);
      const a = c.args[1];
      if (a.k === 'str' && TL_RE.test(a.v)) {
        const n = resolveTaskPath(a.v, mod.file);
        if (n === null || !Object.hasOwn(prog.files, n))
          throw E(`프로젝트에 '${n || a.v}' 파일이 없습니다 (타일맵 에디터에서 저장한 .tl 을 프로젝트에 넣으세요)`, a);
        c.tlPath = n;
      }
    }
    if (
      target.mod === DIS_ID &&
      target.name === 'setDisplayColor' &&
      c.args[0].k === 'str' &&
      !HEX_RE.test(c.args[0].v)
    )
      throw E(`색은 헥스코드여야 합니다 (예: "#1e90ff", "#fff") — 받은 값: "${c.args[0].v}"`, c.args[0]);
  }
  // (0.10.1) 필드에 넣을 때: 맨 앞이 변수여야 함 (함수가 돌려준 값 · 리스트 항목의 필드는 넣어도 남지 않음)
  function fieldRoot(x) {
    let r = x;
    while (r.k === 'field' || r.k === 'idx') r = r.base;
    if (r.k !== 'id')
      throw E('필드에 넣으려면 맨 앞이 변수여야 합니다 (함수가 돌려준 값 · 리스트 항목은 먼저 변수에 받습니다)', x);
    for (let q = x; q !== r; q = q.base)
      if (q.k === 'idx' && q.base.ty === 'any')
        throw E(
          "리스트 · compound 항목의 필드에는 바로 넣을 수 없습니다 — 'var 타입이름 call x = 항목;' 으로 받아 고친 뒤 다시 넣습니다",
          x,
        );
  }
  function constOnly(e) {
    // 타입 필드의 기본값: 숫자 · 글자 · bit · [ ] · 계산 · 다른 타입 만들기
    if (!e) return;
    switch (e.k) {
      case 'num':
      case 'str':
      case 'bool':
        return;
      case 'bin':
        constOnly(e.l);
        constOnly(e.r);
        return;
      case 'un':
        constOnly(e.e);
        return;
      case 'mat':
        for (const x of e.args || []) constOnly(x);
        for (const r of e.rows || []) for (const x of r) constOnly(x);
        return;
      case 'call':
        if (e.lib === null && isRec(e.name)) {
          for (const x of e.args) constOnly(x);
          return;
        }
        break;
      case 'id':
        if (fnByName(e.name)) return;
        break; // (0.10.1) 함수 형식 필드의 기본값 = 함수 이름
      case 'member': {
        const al = hget(mod.uses, e.lib);
        if (al && resolveFunc(prog, al, e.name)) return;
        break;
      }
    }
    throw E(
      '타입 필드의 기본값에는 숫자 · 글자 · bit · [ ] · 계산 · 다른 타입 만들기 · 함수 이름 (함수 형식 필드) 만 씁니다 (변수 · 명령어는 run{ } 안에서 넣습니다)',
      e,
    );
  }
  function stmt(s, sc, cs, chainHead) {
    switch (s.k) {
      case 'use':
      case 'lib':
        return;
      case 'type': {
        // (0.10.1) 필드의 기본값: 상수 · 다른 타입 만들기만 (변수 · 함수 없이)
        for (const f of s.fields) {
          if (!f.init) continue;
          constOnly(f.init);
          if (isL(f.ty) && f.init.k === 'mat') {
            f.init.asList = true;
            f.init.comp = f.ty === 'compound';
          }
          const t = ex(f.init, [new Map()]),
            w = `${s.name} 의 필드 ${f.name}`;
          if (f.ty === 'matrix') needMat(f.init, t, f.dims, w);
          else if (!fit(f.init, t, f.ty))
            throw E(`${tyTxt(t, f.init)} 값을 ${f.ty} ${w} 의 기본값으로 쓸 수 없습니다`, f);
        }
        return;
      }
      case 'fassign': {
        // (0.10.1) 값.필드 = 식;
        curLine = s.line;
        const t = ex(s.target, sc);
        if (s.target.k !== 'field') throw E("'=' 앞에는 변수 · 필드가 옵니다 (예: hero.hp = 10;)", s);
        fieldRoot(s.target);
        capROroot(s.target);
        if (isL(t) && s.expr.k === 'mat') {
          s.expr.asList = true;
          s.expr.comp = t === 'compound';
        }
        const vt = ex(s.expr, sc),
          w = `필드 '${s.target.name}'`;
        if (t === 'matrix') needMat(s.expr, vt, s.target.dims, w);
        else if (!fit(s.expr, vt, t)) throw E(`${tyTxt(vt, s.expr)} 값을 ${t} ${w} 에 넣을 수 없습니다`, s);
        s.ty = t;
        return;
      }
      case 'var': {
        if (s.priv && curFn && curFn.atStart) s.priv = false; // loadedAtStart 안의 private = 이번 한 번만 있는 보통 변수
        if (s.priv && (isLib || runK < 0 || curFn))
          throw E(
            `private 변수 '${s.name}' 은(는) run{ } 안에서만 선언할 수 있습니다 (func · 익명 함수 · 라이브러리 안에서는 못 씀)`,
            s,
          );
        const cur = sc[sc.length - 1];
        const old = cur.get(s.name);
        if (old && !(old.inh && sc.length === 1)) throw E(`'${s.name}' 은(는) 이미 같은 범위에 선언되어 있습니다`, s);
        if (old && (old.ty !== s.ty || (s.ty === 'matrix' && (old.dims[0] !== s.dims[0] || old.dims[1] !== s.dims[1]))))
          throw E(
            `'${s.name}' 은(는) 부모 파일 (jaw.extends) 에서 ${old.ty} 형식으로 물려받은 변수입니다 — 다시 선언하려면 같은 형식으로 씁니다`,
            s,
          );
        if (isFn(s.ty)) {
          // (0.10.1) 함수 형식 변수: 선언할 때 함수를 넣음 (빈 함수 값이 없게)
          if (s.pub)
            throw E(
              '함수 형식은 public 변수로 쓸 수 없습니다 (public 은 선언할 때 값을 넣을 수 없어서) — 파일 변수로 쓰거나 함수에 매개변수로 넘깁니다',
              s,
            );
          if (!s.init)
            throw E(
              `함수 형식 변수 '${s.name}' 은(는) 선언할 때 함수를 넣습니다 (예: var ${s.ty} call ${s.name} = 함수이름;)`,
              s,
            );
          fnClash(s, s.name, s.ty);
        }
        if (s.pub) {
          s.info = prog.publics.get(s.name);
          cur.set(s.name, s.info);
          return;
        }
        if (s.init) {
          if (isL(s.ty) && s.init.k === 'mat') {
            s.init.asList = true;
            s.init.comp = s.ty === 'compound';
          }
          if (s.ty === 'list' && s.init.k === 'call') s.init.splitOK = true; // var list call a = splitStr(…);
          const t = ex(s.init, sc);
          if (s.ty === 'data') noFn(s.init, t, 'data');
          if (s.ty === 'data' || t === 'data') {
          } // data ↔ 무엇이든 (실행할 때 바꿈 · 안 맞으면 건너뜀)
          else if (s.ty === 'matrix') needMat(s.init, t, s.dims, `행렬 변수 '${s.name}'`);
          else if (!fit(s.init, t, s.ty))
            throw E(`${tyTxt(t, s.init)} 값을 ${s.ty} 변수 '${s.name}' 에 넣을 수 없습니다`, s);
        }
        s.info = {
          name: s.name,
          ty: s.ty,
          dims: s.dims,
          kind:
            sc.length === 1 ? (isLib ? 'global' : 'tvar') : !isLib && runK >= 0 && sc.length === 2 ? 'rvar' : 'local',
          mod: mod.name,
          runK,
        };
        cur.set(s.name, s.info);
        return;
      }
      case 'dset': {
        // data.이름.setPart(시작, 끝, 값); — 그 구간을 값의 바이트로 바꿈
        curLine = s.line;
        dataVar(s, sc);
        if (s.args.length !== 3) throw E(`'setPart' 은(는) 값 3개가 필요합니다 (받은 값: ${s.args.length}개)`, s);
        idxInt(s.args[0], ex(s.args[0], sc), 'setPart', 0);
        idxInt(s.args[1], ex(s.args[1], sc), 'setPart', 1);
        ex(s.args[2], sc);
        return;
      }
      case 'assign': {
        curLine = s.line;
        const i = look(s.name, sc);
        if (!i) throw undecl(s.name, s) || E(`변수 '${s.name}' 이(가) 선언되지 않았습니다 (var 로 먼저 만드세요)`, s);
        capRO(s, i);
        if (i.param && i.ty === 'string') throw E(`string 매개변수 '${s.name}' 의 값은 바꿀 수 없습니다`, s);
        if (isL(i.ty) && s.expr.k === 'mat') {
          s.expr.asList = true;
          s.expr.comp = i.ty === 'compound';
        }
        if (i.ty === 'list' && s.expr.k === 'call') s.expr.splitOK = true;
        const t = ex(s.expr, sc);
        if (i.ty === 'data') noFn(s.expr, t, 'data');
        if (i.ty === 'data' || t === 'data') {
        } // data ↔ 무엇이든
        else if (i.ty === 'matrix') needMat(s.expr, t, i.dims, `행렬 변수 '${s.name}'`);
        else if (!fit(s.expr, t, i.ty))
          throw E(`${tyTxt(t, s.expr)} 값을 ${i.ty} 변수 '${s.name}' 에 넣을 수 없습니다`, s);
        s.info = i;
        s.ty = i.ty;
        s.dims = i.dims;
        return;
      }
      case 'eassign': {
        // m[행, 열] = 값;   obj.id.Position[1, 1] = 값;   list[번호] = 값;
        const bt = ex(s.target, sc);
        capROroot(s.target);
        if (s.target.k === 'field') fieldRoot(s.target);
        if (bt === 'any' && s.j !== null) {
          // c[2][1, 2] = 값;
          idxCheck(s, sc, null);
          const t = ex(s.expr, sc);
          if (!isNumA(s.expr, t))
            throw E(`행렬 성분에는 숫자(float)만 넣을 수 있습니다 (받은 형식: ${tyTxt(t, s.expr)})`, s.expr);
          s.anyMat = true;
          return;
        }
        if (isL(bt) || bt === 'any') {
          if (s.j !== null) throw E('리스트 항목은 [번호] 하나로 씁니다 (예: list[2] = 값;)', s);
          const it = ex(s.i, sc);
          if (it === 'string' && (bt === 'compound' || bt === 'any'))
            s.strKey = true; // c["이름"] = 값; — 있으면 바꾸고 없으면 [이름, 값] 을 덧붙임
          else if (it === 'string') throw E('이름으로 넣기 ("이름") 는 compound 에만 씁니다 — list 는 [번호]', s.i);
          else if (it === 'any') s.i.chk = 'int';
          else if (it === 'float' && s.i.anyInt) toInt(s.i);
          else if (it !== 'int' && it !== 'bit')
            throw E(`리스트 번호는 int 여야 합니다 (받은 형식: ${tyTxt(it, s.i)})`, s.i);
          if (bt === 'compound' || bt === 'any') compMark(s.expr, sc); // party[1] = ["라이츄", 60];
          const vt = ex(s.expr, sc);
          if (bt === 'any')
            s.anyBase = true; // c[3][1] = 값; — 실행할 때 확인 (리스트면 숫자 · 문자열만)
          else itemOk(s.expr, vt, bt === 'compound');
          s.isList = true;
          return;
        }
        if (bt === 'matrix' && s.j === null) throw E('행렬 성분은 [행, 열] 두 번호로 씁니다 (예: m[1, 2] = 값;)', s);
        if (bt !== 'matrix')
          throw E(`[행, 열] 은 행렬에만 쓸 수 있습니다 ('${s.target.name || s.target.prop}' 은(는) ${bt})`, s);
        idxCheck(s, sc, s.target.dims);
        const t = ex(s.expr, sc);
        if (!isNumA(s.expr, t))
          throw E(`행렬 성분에는 숫자(float)만 넣을 수 있습니다 (받은 형식: ${tyTxt(t, s.expr)})`, s.expr);
        return;
      }
      case 'oassign': {
        // obj.id.Position = [x, y];   obj.id.Color = "#fff";   obj.id.변수 = 값;
        const tg = s.target;
        if (tg.k === 'objvar') {
          const i = ex(tg, sc);
          if (isL(i) && s.expr.k === 'mat') {
            s.expr.asList = true;
            s.expr.comp = i === 'compound';
          }
          if (i === 'list' && s.expr.k === 'call') s.expr.splitOK = true;
          const t = ex(s.expr, sc);
          if (i === 'matrix') needMat(s.expr, t, tg.dims, `obj.${tg.id}.${tg.name}`);
          else if (!fit(s.expr, t, i))
            throw E(`${tyTxt(t, s.expr)} 값을 ${i} 변수 obj.${tg.id}.${tg.name} 에 넣을 수 없습니다`, s);
          return;
        }
        ex(tg, sc); // id 없이 쓴 경우 검사
        const t = ex(s.expr, sc),
          on = tg.id === null ? `obj.${tg.prop}` : `obj.${tg.id}.${tg.prop}`;
        if (tg.key === 'trigid' || tg.key === 'iscol' || tg.key === 'colid' || tg.key === 'angle' || tg.key === 'wpc')
          throw E(`${on} 은(는) 읽기 전용입니다`, s);
        if (tg.key === 'zpos' || tg.key === 'zscale' || tg.key === 'zvel' || /^rot/.test(tg.key)) {
          if (!fit(s.expr, t, 'float')) throw E(`${on} 에는 수를 넣습니다 (받은 형식: ${tyTxt(t, s.expr)})`, s.expr);
          return;
        }
        if (tg.key === 'istrig' || tg.key === 'wsq' || tg.key === 'wsb' || tg.key === 'wdf') {
          if (!fit(s.expr, t, 'bit'))
            throw E(`${on} 에는 bit(0 · 1)를 넣습니다 (받은 형식: ${tyTxt(t, s.expr)})`, s.expr);
        } else if (tg.key === 'color') colorCheck(s.expr, t, on);
        else if (tg.key === 'text') {
          if (!fit(s.expr, t, 'string')) throw E(`${on} 에는 문자열이 필요합니다 (숫자는 "" + 값 으로)`, s.expr);
        } else needMat(s.expr, t, [1, 2], on);
        return;
      }
      case 'if': {
        const head = chainHead || s;
        if (s.isTry) {
          // try { } catch (e) { } — break() · return() 은 바깥 반복문의 것
          body(s.then, [...sc, new Map()], cs);
          const m = new Map();
          if (s.name !== null) m.set(s.name, { ty: 'string' });
          body(s.else, [...sc, m, new Map()], cs);
          return;
        }
        const t = ex(s.cond, sc);
        if (t === 'any') s.cond.chk = 'float';
        if (t === 'string' || t === 'matrix' || isL(t))
          throw E(`조건에는 ${t === 'string' ? '문자열' : isL(t) ? '리스트' : '행렬'}을 쓸 수 없습니다`, s.cond);
        const ncs = [...cs, { kind: 'if', node: head }];
        body(s.then, [...sc, new Map()], ncs);
        if (s.else) {
          if (s.elseIf) stmt(s.else[0], sc, cs, head);
          else body(s.else, [...sc, new Map()], ncs);
        }
        return;
      }
      case 'loop': {
        if (s.rep) {
          // loop [for (횟수)]
          const t = ex(s.rep, sc);
          if (t === 'any') s.rep.chk = 'int';
          else if (!isNum(t))
            throw E(`loop [for (횟수)] 의 횟수는 숫자여야 합니다 (받은 형식: ${tyTxt(t, s.rep)})`, s.rep);
        }
        if (s.ms) {
          // loop for ms
          const t = ex(s.ms, sc);
          if (t === 'any') s.ms.chk = 'int';
          else if (!isNum(t)) throw E(`loop for 의 시간(ms)은 숫자여야 합니다 (받은 형식: ${tyTxt(t, s.ms)})`, s.ms);
        }
        if (s.cond) {
          const t = ex(s.cond, sc);
          if (t === 'any') s.cond.chk = 'float';
          if (t === 'string' || t === 'matrix' || isL(t))
            throw E(`조건에는 ${t === 'string' ? '문자열' : isL(t) ? '리스트' : '행렬'}을 쓸 수 없습니다`, s.cond);
        }
        body(s.body, [...sc, new Map()], [...cs, { kind: 'loop', node: s }]);
        return;
      }
      case 'run':
        runK = runN++;
        try {
          body(s.body, [...sc, new Map()], []);
        } finally {
          runK = -1;
        }
        return;
      case 'call':
        call(s, sc, cs);
        if (s.asInfo && tyHasFn(s.asInfo.ty))
          throw E(
            '함수 값 (또는 함수 필드가 있는 타입) 은 as 로 받을 수 없습니다 — 저장 · 전송 · 파일에서 오는 값은 데이터라서',
            { line: s.asLine || s.line },
          );
        return;
    }
  }
  function body(list, sc, cs) {
    for (const s of list) stmt(s, sc, cs);
  }
  for (const s of mod.ast) {
    if (s.k === 'func') {
      const fs = new Map();
      for (const p of s.params) {
        if (fs.has(p.name)) throw E(`매개변수 '${p.name}' 이(가) 중복되었습니다`, s);
        fnClash(s, p.name, p.ty);
        p.info = { name: p.name, ty: p.ty, kind: 'local', mod: mod.name, param: true, dims: p.dims };
        fs.set(p.name, p.info);
      }
      curFn = s;
      try {
        body(s.body, [gs, fs], []);
      } finally {
        curFn = null;
      }
    } else stmt(s, [gs], []);
  }
}

