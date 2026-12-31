/* ---------- program builder ---------- */
function loadedRun(prog, name) {
  // run call 이름 loadedAtStart { } — 프로젝트 전체에서 이름으로
  for (const m of prog.tasks.values())
    for (const s of m.ast)
      if (s.k === 'func' && s.atStart && s.name === name) return { mod: m.name, def: s, task: true, file: m.file };
  return null;
}
function walkCalls(list, fn) {
  for (const s of list) {
    if (s.k === 'call') fn(s);
    else if (s.k === 'run' || s.k === 'loop' || (s.k === 'func' && s.atStart)) walkCalls(s.body, fn);
    else if (s.k === 'if') {
      walkCalls(s.then, fn);
      if (s.else) walkCalls(s.else, fn);
    }
  }
}
const DBG_IDS = new Set(); // jaw.deBug(…) save as ("id") 의 id 들 (buildProgram 이 모음 · 검사기의 id.bugLine …)
// ---- (0.10.1) 사용자 정의 타입: 모든 파일의 Type 을 모으고 형식 이름을 확인 (실행기 check.c 의 recCollect 와 같음) ----
const JB_TYS = new Set(['int', 'float', 'string', 'bit', 'matrix', 'list', 'compound', 'data']);
function tyOk(file, line, t) {
  if (isFn(t)) {
    for (const q of fnNames(t)) tyOk(file, line, q);
    return;
  }
  if (!JB_TYS.has(t) && !RECS.has(t))
    throw new JBError(`타입 '${t}' 이(가) 없습니다 (Type ${t}{ … } 로 만듭니다)`, line, file);
}
function recWalk(l, file) {
  for (const s of l || []) {
    // var · func 의 형식 이름 확인 (실행기 check.c 의 recWalk 와 같음)
    if (!s) continue;
    if (s.k === 'var') tyOk(file, s.line, s.ty);
    if (s.k === 'func') {
      if (s.retTy) tyOk(file, s.line, s.retTy);
      for (const q of s.params) tyOk(file, s.line, q.ty);
      if (RECS.has(s.name))
        throw new JBError(
          `함수 '${s.name}' 은(는) 타입 이름과 같습니다 — ${s.name}(…) 는 타입을 만드는 데 씁니다 (함수 이름을 바꾸세요)`,
          s.line,
          file,
        );
    }
    recWalk(s.body, file);
    recWalk(s.then, file);
    recWalk(Array.isArray(s.else) ? s.else : s.else ? [s.else] : null, file);
  }
}
function recCollect(ms) {
  RECS = new Map();
  for (const m of ms)
    for (const s of m.ast) {
      if (s.k !== 'type') continue;
      const d = RECS.get(s.name);
      if (d)
        throw new JBError(
          `타입 '${s.name}' 이(가) 이미 있습니다 (${d.file}:${d.line}) — 타입 이름은 프로젝트 전체에서 하나입니다`,
          s.line,
          m.file,
        );
      if (!s.fields.length)
        throw new JBError(
          `타입 '${s.name}' 에 필드가 없습니다 (예: Type ${s.name}{ var int call hp = 100; })`,
          s.line,
          m.file,
        );
      const R = { name: s.name, file: m.file, line: s.line, f: [], st: 0 };
      for (const f of s.fields) {
        if (R.f.some(x => x.name === f.name))
          throw new JBError(`타입 '${s.name}' 에 필드 '${f.name}' 이(가) 두 번 있습니다`, f.line, m.file);
        if (f.ty === 'data') throw new JBError('타입의 필드에는 data 를 쓸 수 없습니다', f.line, m.file);
        if (isFn(f.ty) && !f.init)
          throw new JBError(
            `함수 형식 필드 '${f.name}' 에는 기본값 (함수 이름) 이 필요합니다 (예: var ${f.ty} call ${f.name} = 함수이름;)`,
            f.line,
            m.file,
          );
        R.f.push({ name: f.name, ty: f.ty, dims: f.dims, def: f.init, line: f.line, dv: 0 });
      }
      RECS.set(s.name, R);
    }
  for (const R of RECS.values()) for (const f of R.f) tyOk(R.file, f.line, f.ty);
  const cyc = R => {
    if (R.st === 2) return;
    if (R.st === 1)
      throw new JBError(
        `타입 '${R.name}' 이(가) 자기 자신을 필드로 가집니다 (돌고 돎) — 여러 개를 담으려면 compound 필드를 씁니다`,
        R.line,
        R.file,
      );
    R.st = 1;
    for (const f of R.f) if (RECS.has(f.ty)) cyc(RECS.get(f.ty));
    R.st = 2;
  };
  for (const R of RECS.values()) cyc(R);
  for (const m of ms) recWalk(m.ast, m.file);
}
function buildProgram(files, mainPath) {
  const proj = readProject(files);
  if (!Object.hasOwn(files, mainPath) || !/\.jb$/.test(mainPath))
    throw new JBError(`실행할 .jb 파일이 없습니다: ${mainPath}`, 1, '');
  // 라이브러리 목록: lib/ 아래 .jbl 파일을 id 로 구분
  const reg = new Map();
  for (const f of Object.keys(files)) {
    if (/^lib\/.+\.jbl$/.test(f)) {
      const id = scanLibId(files[f], f);
      if (!reg.has(id)) reg.set(id, []);
      reg.get(id).push(f);
    }
  }
  const libs = [],
    byId = new Map(),
    tasks = new Map(),
    loading = [];
  /*DEV-START*/ const exts = jbxScan(files),
    usedExt = new Map(); /*DEV-END*/
  function bindUses(mod) {
    for (const s of mod.ast) {
      if (s.k !== 'use') continue;
      if (hget(mod.uses, s.alias)) throw new JBError(`별칭 '${s.alias}' 이(가) 중복되었습니다`, s.line, mod.file);
      if (s.lib === 'jawbreaker') {
        mod.uses[s.alias] = 'jawbreaker';
        continue;
      }
      /*LITE-START*/ if (s.lib === ZER_ID)
        throw new JBError(
          'Zerver (네트워크 · 서버 · 웹 API) 는 JawBreaker Dev. 에서만 쓸 수 있습니다 (JawBreaker Lite 에는 온라인 기능이 없습니다)',
          s.line,
          mod.file,
        ); /*LITE-END*/
      /*LITE-START*/ if (s.lib === 'Locmitt')
        throw new JBError(
          'Locmitt (같은 게임끼리 주고받기) 는 JawBreaker Dev. 로 만든 EXE · HTML · APK 에서만 쓸 수 있습니다 (JawBreaker Lite 에는 온라인 기능이 없습니다)',
          s.line,
          mod.file,
        ); /*LITE-END*/
      if (s.lib === ZER_ID) {
        mod.uses[s.alias] = ZER_ID;
        continue;
      }
      if (s.lib === STORE_ID) {
        mod.uses[s.alias] = STORE_ID;
        continue;
      }
      if (s.lib === PJ_ID) {
        mod.uses[s.alias] = PJ_ID;
        continue;
      }
      if (s.lib === DIS_ID) {
        mod.uses[s.alias] = DIS_ID;
        continue;
      }
      if (s.lib === OJE_ID) {
        mod.uses[s.alias] = OJE_ID;
        continue;
      }
      if (s.lib === COL_ID) {
        mod.uses[s.alias] = COL_ID;
        continue;
      }
      if (s.lib === CAN_ID) {
        mod.uses[s.alias] = CAN_ID;
        continue;
      }
      if (s.lib === MAG_ID) {
        mod.uses[s.alias] = MAG_ID;
        continue;
      }
      if (s.lib === SND_ID) {
        mod.uses[s.alias] = SND_ID;
        continue;
      }
      if (s.lib === CAM_ID) {
        mod.uses[s.alias] = CAM_ID;
        continue;
      }
      if (s.lib === YUN_ID) {
        mod.uses[s.alias] = YUN_ID;
        continue;
      }
      if (s.lib === BOX_ID) {
        mod.uses[s.alias] = BOX_ID;
        continue;
      }
      if (s.lib === WAK_ID) {
        mod.uses[s.alias] = WAK_ID;
        continue;
      }
      if (s.lib === FLW_ID) {
        mod.uses[s.alias] = FLW_ID;
        continue;
      }
      if (s.lib === SFK_ID) {
        mod.uses[s.alias] = SFK_ID;
        continue;
      }
      /*DEV-START*/ if (exts.has(s.lib) && !reg.has(s.lib)) {
        mod.uses[s.alias] = '@ext:' + s.lib;
        usedExt.set(s.lib, exts.get(s.lib));
        continue;
      } /*DEV-END*/
      loadLib(s.lib, mod.file, s.line);
      mod.uses[s.alias] = s.lib;
    }
  }
  function loadLib(id, fromFile, fromLine) {
    if (byId.has(id)) return byId.get(id);
    const paths = reg.get(id);
    /*LITE-START*/ if (!paths && id.startsWith('src_'))
      throw new JBError(
        'C · C++ 하위 언어 (Use c · Use cpp) 는 JawBreaker Dev. 에서만 쓸 수 있습니다',
        fromLine,
        fromFile,
      ); /*LITE-END*/
    /*LITE-START*/ if (
      !paths &&
      Object.keys(files).some(
        f =>
          f.toLowerCase() === 'lib/' + id.toLowerCase() + '.jbx' ||
          f.toLowerCase() === 'ext/' + id.toLowerCase() + '.jbx',
      )
    )
      throw new JBError(
        `라이브러리 '${id}' 은(는) JawBreaker Dev. 에서만 쓸 수 있습니다 (JawBreaker Lite 에서는 사용자 라이브러리가 봉인되어 있습니다)`,
        fromLine,
        fromFile,
      ); /*LITE-END*/
    if (!paths && id.startsWith('src_'))
      throw new JBError(
        'C · C++ 소스가 컴파일되지 않았습니다 — jdh (JawBreaker Dev. 의 ▶ · jdh run · jdh build) 로 실행하면 같이 컴파일합니다',
        fromLine,
        fromFile,
      );
    if (!paths) {
      const bi = [
        'jawbreaker',
        ZER_ID,
        STORE_ID,
        PJ_ID,
        DIS_ID,
        OJE_ID,
        COL_ID,
        CAN_ID,
        MAG_ID,
        SND_ID,
        CAM_ID,
        YUN_ID,
        BOX_ID,
        WAK_ID,
        FLW_ID,
        SFK_ID,
      ].find(x => x.toLowerCase() === id.toLowerCase()); // (0.9.10) 대소문자만 틀린 기본 라이브러리 (Use objector)
      if (bi)
        throw new JBError(
          `라이브러리 id '${id}' 은(는) 없습니다 — 대소문자가 다릅니다: 'Use ${bi} call …;' 로 씁니다`,
          fromLine,
          fromFile,
        );
    }
    if (!paths)
      throw new JBError(
        `라이브러리 id '${id}' 을(를) 찾을 수 없습니다 (lib/ 폴더의 .jbl 파일 맨 위에 'Lib id ${id};' 가 있어야 합니다)`,
        fromLine,
        fromFile,
      );
    if (paths.length > 1)
      throw new JBError(
        `라이브러리 id '${id}' 이(가) 여러 파일에 중복되었습니다: ${paths.join(', ')}`,
        fromLine,
        fromFile,
      );
    if (loading.includes(id))
      throw new JBError(`라이브러리가 서로를 순환 참조합니다: ${[...loading, id].join(' → ')}`, fromLine, fromFile);
    loading.push(id);
    const file = paths[0];
    const mod = { name: id, file, kind: 'lib', isLib: true, uses: {}, parentId: null };
    mod.ast = parse(lex(files[file], file), file, 'jbl');
    const h = mod.ast[0] && mod.ast[0].k === 'lib' ? mod.ast[0] : null;
    if (h && h.parent && h.parent !== 'jawbreaker') {
      mod.parentId = h.parent;
      loadLib(h.parent, file, h.line);
    }
    bindUses(mod);
    loading.pop();
    byId.set(id, mod);
    libs.push(mod);
    return mod;
  }
  function loadTask(path) {
    if (tasks.has(path)) return tasks.get(path);
    const mod = { name: '@' + path, file: path, kind: 'task', isLib: false, uses: {} };
    tasks.set(path, mod);
    mod.ast = parse(lex(files[path], path), path, 'jb');
    {
      const seen = new Map();
      for (const r of mod.ast) {
        if (r.k !== 'run' || !r.name) continue;
        if (seen.has(r.name))
          throw new JBError(
            `run 이름 '${r.name}' 은(는) 이 파일 ${seen.get(r.name)}번째 줄에서 이미 썼습니다`,
            r.line,
            path,
          );
        seen.set(r.name, r.line);
      }
    } // (0.10.1) 한 파일 안에서는 겹치지 않게
    bindUses(mod);
    // run{ } 바로 안의 dis.BelongObj("id"); · can.BelongScene("장면"); → 이 파일 전체가 귀속
    mod.belongDecl = [];
    for (const r of mod.ast) {
      if (r.k !== 'run') continue;
      for (const c of r.body) {
        if (c.k !== 'call' || c.lib === null || (c.name !== 'BelongObj' && c.name !== 'BelongScene')) continue;
        const scene = c.name === 'BelongScene';
        const al = hget(mod.uses, c.lib);
        if (!al)
          throw new JBError(
            `'${c.lib}' 은(는) 라이브러리 별칭이 아닙니다 (파일 위쪽에 'Use ${scene ? 'Canvas' : 'DisPlayer'} call ${c.lib};' 이 필요합니다)`,
            c.line,
            path,
          );
        if (scene ? al !== CAN_ID : al !== DIS_ID && al !== OJE_ID) continue; // 다른 라이브러리면 검사기가 알려줌
        const ex = `${c.lib}.${c.name}("${scene ? 'title' : 'player'}");`;
        if (c.args.length !== 1 || c.args[0].k !== 'str')
          throw new JBError(
            `${c.name} 에는 ${scene ? '장면 이름' : '오브젝트 id'}을(를) 따옴표 안의 문자열 하나로 씁니다 (예: ${ex})`,
            c.line,
            path,
          );
        const id = c.args[0].v;
        if (!id)
          throw new JBError(
            `${c.name} 의 ${scene ? '장면 이름' : 'id'} 이(가) 비어 있습니다 — 귀속시킬 ${scene ? '장면' : '오브젝트'}을(를) 써야 합니다 (예: ${ex})`,
            c.line,
            path,
          );
        if (scene && id === '*') throw new JBError(`'*' 은(는) 장면 이름으로 쓸 수 없습니다`, c.line, path);
        if (!scene && /[<>]/.test(id))
          throw new JBError(`BelongObj 에는 태그("<태그>")가 아니라 오브젝트 id 를 씁니다`, c.line, path);
        if (path === mainPath && scene)
          throw new JBError(
            `처음 실행하는 파일(${path})은 장면에 귀속시킬 수 없습니다 — 장면 코드는 다른 .jb 파일에 두세요`,
            c.line,
            path,
          );
        c.belongOk = true;
        mod.belongDecl.push({ scene, id });
      }
    }
    for (const r of mod.ast) {
      // run{ jaw.belongToClass("id"); … } = run belongClass("id"){ … } (run 몸통 바로 안 · 여러 번 = 여러 클래스)
      if (r.k !== 'run') continue;
      for (const c of r.body) {
        if (c.k !== 'call' || c.lib === null || c.name !== 'belongToClass' || hget(mod.uses, c.lib) !== 'jawbreaker')
          continue;
        if (c.args.length !== 1 || c.args[0].k !== 'str' || !c.args[0].v)
          throw new JBError(
            'jaw.belongToClass 에는 클래스 id 를 따옴표 문자열 하나로 씁니다 (예: jaw.belongToClass("ai");)',
            c.line,
            path,
          );
        if (!r.cls) r.cls = [];
        if (r.cls.includes(c.args[0].v))
          throw new JBError(`이 run 은 이미 클래스 '${c.args[0].v}' 에 속합니다`, c.line, path);
        r.cls.push(c.args[0].v);
        c.belongOk = true;
      }
    }
    for (const r of mod.ast) {
      // jaw.extends("부모.jb"); — run{ } 맨 위 · 파일마다 하나 (실행기 check.c 와 같은 문구)
      if (r.k !== 'run' || !r.body.length) continue;
      const isExt = c =>
        c.k === 'call' && c.lib !== null && c.name === 'extends' && hget(mod.uses, c.lib) === 'jawbreaker';
      for (let q = 1; q < r.body.length; q++)
        if (isExt(r.body[q]))
          throw new JBError('jaw.extends("부모.jb"); 는 run{ } 맨 위 (첫 줄) 에 씁니다', r.body[q].line, path);
      const c = r.body[0];
      if (!isExt(c)) continue;
      if (c.args.length !== 1 || c.args[0].k !== 'str')
        throw new JBError(
          'jaw.extends 의 경로는 따옴표 안의 문자열 상수로 씁니다 (예: jaw.extends("enemy.jb");)',
          c.line,
          path,
        );
      if (mod.ext) throw new JBError('jaw.extends 는 파일마다 한 번만 씁니다 (부모 파일은 하나)', c.line, path);
      const raw = c.args[0].v,
        n = resolveTaskPath(raw, path);
      if (n === null) throw new JBError(`경로가 프로젝트 폴더 밖을 가리킵니다: ${raw}`, c.line, path);
      if (!Object.hasOwn(files, n)) throw new JBError(`프로젝트에 '${n}' 파일이 없습니다`, c.line, path);
      if (!/\.jb$/.test(n)) throw new JBError(`jaw.extends 는 .jb 코드 파일만 물려받습니다: ${n}`, c.line, path);
      if (n === path) throw new JBError('자기 자신을 jaw.extends 할 수 없습니다', c.line, path);
      c.extOk = true;
      c.taskPath = n;
      mod.ext = n;
      mod.extLine = c.line;
      loadTask(n);
    }
    const found = [];
    walkCalls(mod.ast, c => {
      if (c.name !== 'sendto' && c.name !== 'setup' && c.name !== 'deBug') return;
      if (c.lib !== null && hget(mod.uses, c.lib) !== 'jawbreaker') return;
      if (c.args.length !== 1) return;
      if (c.args[0].k !== 'str')
        throw new JBError(
          `${c.name} 경로는 따옴표 안의 문자열 상수여야 합니다 (예: jaw.${c.name}("tools/a.jb");)`,
          c.line,
          path,
        );
      found.push(c);
    });
    for (const c of found) {
      const raw = c.args[0].v,
        n = resolveTaskPath(raw, path);
      if (n === null) throw new JBError(`경로가 프로젝트 폴더 밖을 가리킵니다: ${raw}`, c.line, path);
      if (!Object.hasOwn(files, n)) throw new JBError(`프로젝트에 '${n}' 파일이 없습니다`, c.line, path);
      if (!/\.jb$/.test(n)) throw new JBError(`${c.name} 는 .jb 코드 파일만 실행할 수 있습니다: ${n}`, c.line, path);
      c.taskPath = n;
      if (c.name === 'deBug') {
        // jaw.deBug("파일.jb") save as ("id") — id 는 식 id.bugLine … 에 쓰므로 이름 꼴의 글자 상수
        if (!c.saveAs || c.saveAs.k !== 'str')
          throw new JBError(
            'deBug 는 save as ("id") 로 이름을 정합니다 (예: jaw.deBug("tools/a.jb") save as ("a");)',
            c.line,
            path,
          );
        if (!/^[A-Za-z_][A-Za-z0-9_]*$/.test(c.saveAs.v))
          throw new JBError(
            `deBug 의 id 는 영문 · 숫자 · _ 로 된 이름이어야 합니다 (id.bugLine 처럼 씀 · 받은 값: "${c.saveAs.v}")`,
            c.line,
            path,
          );
        DBG_IDS.add(c.saveAs.v);
      }
      loadTask(n);
    }
    return mod;
  }
  DBG_IDS.clear();
  loadTask(mainPath);
  // 귀속 선언(BelongObj · BelongScene)이 있는 .jb 파일은 누가 부르지 않아도 모두 불러옴
  for (const f of Object.keys(files).sort()) {
    if (!f.endsWith('.jb') || tasks.has(f)) continue;
    if (
      /\.\s*Belong(?:Obj|Scene)\s*\(|\bbelong(?:Class|ToClass)\s*\(|\brun\b[^{]*\bloadedAtStart\b/.test(
        files[f].replace(/\/\/[^\n]*|\/\*[\s\S]*?(?:\*\/|$)/g, ''),
      )
    )
      loadTask(f);
  }
  const extOf = m => (m.ext ? tasks.get(m.ext) : null);
  for (const m of tasks.values()) {
    // jaw.extends 가 돌고 도는지
    let k = 0;
    for (let a = extOf(m); a && k < 64; a = extOf(a), k++)
      if (a === m)
        throw new JBError(
          `jaw.extends 가 돌고 돕니다 (부모를 따라가면 이 파일 '${m.file}' 로 돌아옴)`,
          m.extLine,
          m.file,
        );
  }
  {
    const seen = new Map(); // run call 이름 loadedAtStart — 이름은 프로젝트 전체에서 하나
    for (const m of tasks.values())
      for (const s of m.ast)
        if (s.k === 'func' && s.atStart) {
          if ((m.belongDecl || []).some(d => !d.scene))
            throw new JBError(
              `이 파일은 dis.BelongObj 로 귀속되어 있어 loadedAtStart 를 쓸 수 없습니다 — 귀속된 파일에서는 func 를 만들고 오브젝트id.${s.name}(); 로 부릅니다`,
              s.line,
              m.file,
            );
          if (hget(BUILTINS, s.name) || hget(MATH, s.name))
            throw new JBError(
              `loadedAtStart 의 이름 '${s.name}' 은(는) 이미 있는 명령어 이름입니다 — 다른 이름을 씁니다`,
              s.line,
              m.file,
            );
          const o = seen.get(s.name);
          if (o)
            throw new JBError(
              `loadedAtStart 의 이름 '${s.name}' 은(는) ${o[0]} 파일 ${o[1]}번째 줄에서 이미 썼습니다 — 어느 파일에서나 부르므로 이름이 겹치면 안 됩니다`,
              s.line,
              m.file,
            );
          seen.set(s.name, [m.file, s.line]);
          const y = m.ast.find(r => r.k === 'run' && r.name === s.name);
          if (y)
            throw new JBError(`run 이름 '${s.name}' 은(는) 이 파일 ${y.line}번째 줄에서 이미 썼습니다`, s.line, m.file);
        }
  }
  recCollect([...libs, ...tasks.values()]); // (0.10.1) Type — public 변수 · 함수 표보다 먼저
  for (const m of tasks.values()) {
    // .jb 의 func — 메서드를 다른 파일에서 찾으므로 검사 전에 모두 모음
    m.funcs = new Map();
    for (const s of m.ast)
      if (s.k === 'func') {
        if (m.funcs.has(s.name)) throw new JBError(`함수 '${s.name}' 이(가) 중복 정의되었습니다`, s.line, m.file);
        m.funcs.set(s.name, s);
      }
    m.funcsDone = true;
  }
  // var public — 프로젝트 전체가 함께 쓰는 변수 (같은 이름이면 같은 변수, 형식은 같아야 함)
  const publics = new Map();
  const badDecl = [];
  // 실행에 쓰이지 않는 파일도 포함해 프로젝트 안의 모든 .jb · .jbl 에서 public 선언을 모음
  const declSrc = [...libs, ...tasks.values()].map(m => ({ ast: m.ast, file: m.file }));
  const loaded = new Set(declSrc.map(d => d.file));
  for (const f of Object.keys(files).sort()) {
    if (loaded.has(f) || !/\.(jb|jbl)$/.test(f)) continue;
    if (f.endsWith('.jbl') && !/^lib\//.test(f)) continue;
    let ast;
    try {
      ast = parse(lex(files[f], f), f, f.endsWith('.jbl') ? 'jbl' : 'jb');
    } catch (e) {
      const t = files[f];
      badDecl.push({
        err: e,
        has: n =>
          [...t.matchAll(/public[^;{}]*?call\s+([\p{L}\p{N}_]+)/gu)].some(x => x[1] === n),
      });
      continue;
    } // 오류가 있는 파일은 건너뜀 (거기 선언한 변수를 쓰면 그 오류를 보여 줌)
    declSrc.push({ ast, file: f });
  }
  for (const m of declSrc)
    for (const s of m.ast) {
      if (s.k !== 'var' || !s.pub) continue;
      const ex = publics.get(s.name);
      const tt = (ty, d) => (ty === 'matrix' ? dimsTxt(d) : ty);
      if (ex && (ex.ty !== s.ty || (s.ty === 'matrix' && (ex.dims[0] !== s.dims[0] || ex.dims[1] !== s.dims[1]))))
        throw new JBError(
          `public 변수 '${s.name}' 의 형식이 다릅니다 (${ex.file}:${ex.line} 에서는 ${tt(ex.ty, ex.dims)}, 여기서는 ${tt(s.ty, s.dims)})`,
          s.line,
          m.file,
        );
      if (!ex)
        publics.set(s.name, {
          name: s.name,
          ty: s.ty,
          dims: s.dims,
          kind: 'public',
          mod: 'public',
          file: m.file,
          line: s.line,
        });
    }
  // 귀속: id → 파일 목록 (프로그램 시작 때 모두 등록) · 파일 → 그 파일이 붙는 오브젝트 id 들
  const belongs = new Map(),
    boundIds = new Map(),
    sceneBelongs = new Map(),
    sceneFiles = new Set();
  const idsOf = f => {
    if (!boundIds.has(f)) boundIds.set(f, new Set());
    return boundIds.get(f);
  };
  for (const m of tasks.values())
    for (const d of m.belongDecl) {
      if (d.scene) {
        // can.BelongScene("장면")
        if (!sceneBelongs.has(d.id)) sceneBelongs.set(d.id, []);
        if (!sceneBelongs.get(d.id).includes(m.file)) sceneBelongs.get(d.id).push(m.file);
        sceneFiles.add(m.file);
        continue;
      }
      idsOf(m.file).add(d.id); // obj.id.변수 · id 없는 obj.속성 검사용
      if (m.file === mainPath) continue; // main 은 그 줄을 실행할 때 귀속 (오브젝트가 생길 때 따로 실행하지 않음)
      if (!belongs.has(d.id)) belongs.set(d.id, []);
      if (!belongs.get(d.id).includes(m.file)) belongs.get(d.id).push(m.file);
    }
  // obj.id.변수 — 귀속된 파일의 최상위 변수 (형식은 미리 앎)
  const objVars = new Map();
  for (const m of tasks.values()) {
    const ids = idsOf(m.file);
    m.bound = ids.size > 0 || m.ast.some(r => r.k === 'run' && r.cls && r.cls.length); // 클래스 부품 = hookClass 하면 그 오브젝트가 자기 자신
    m.sceneBound = sceneFiles.has(m.file);
    const ovDecl = []; // 파일 최상위 var + run{ } 바로 안의 var (runK = 몇 번째 run)
    for (let a = m; a; a = extOf(a)) for (const s of a.ast) if (s.k === 'var' && !s.pub) ovDecl.push([s, null]); // 내 것 + jaw.extends 로 물려받은 파일 변수
    let rk = 0;
    for (const r of m.ast)
      if (r.k === 'run') {
        for (const s of r.body) if (s.k === 'var' && !s.pub && !s.priv) ovDecl.push([s, rk]);
        rk++;
      } // (0.10.1) private 은 obj.id 로 못 읽음
    for (const [s, runK] of ovDecl) {
      for (const id of ids) {
        if (!objVars.has(id)) objVars.set(id, new Map());
        const ex = objVars.get(id).get(s.name);
        if (ex && (ex.ty !== s.ty || (s.ty === 'matrix' && (ex.dims[0] !== s.dims[0] || ex.dims[1] !== s.dims[1]))))
          throw new JBError(
            `오브젝트 '${id}' 에 귀속된 파일들에서 변수 '${s.name}' 의 형식이 다릅니다 (${ex.file} 과 여기)`,
            s.line,
            m.file,
          );
        if (!ex) objVars.get(id).set(s.name, { name: s.name, ty: s.ty, dims: s.dims, file: m.file, runK });
      }
    }
  }
  // 부모 변수: 귀속된 코드는 조상 오브젝트(부모, 그 부모 …)에 귀속된 파일의 변수를 이름만으로 씀 — 가까운 조상이 먼저
  const parentVars = new Map();
  for (const vm of objVars.values())
    for (const [n, i] of vm) {
      const ex = parentVars.get(n);
      if (!ex) parentVars.set(n, { name: n, ty: i.ty, dims: i.dims, kind: 'pvar', file: i.file });
      else if (ex.ty !== i.ty || (i.ty === 'matrix' && (ex.dims[0] !== i.dims[0] || ex.dims[1] !== i.dims[1])))
        ex.clash = i.file;
    }
  for (const m of tasks.values()) if (m.bound) for (let a = extOf(m); a; a = extOf(a)) a.bound = true; // 귀속된 파일의 부모도 그 오브젝트 기준 (obj.Xpos · "" id)
  const prog = { libs, byId, tasks, mainPath, proj, publics, belongs, objVars, parentVars, sceneBelongs, files, badDecl };
  /*DEV-START*/ prog.exts = usedExt; /*DEV-END*/
  {
    // DisPlayer 와 obJector 는 형제라 같이 쓸 수 없음 (프로그램 전체) · obJector 면 colliders 도 안 됨 — 실행기 check.c 와 같은 문구
    const all = [...libs, ...tasks.values()],
      has = (m, l) => Object.values(m.uses).includes(l),
      d = all.find(m => has(m, DIS_ID)),
      o = all.find(m => has(m, OJE_ID));
    if (d && o)
      throw new JBError(
        `DisPlayer 와 obJector 는 같이 쓸 수 없습니다 (형제가 싸웁니다) — '${d.file}' 은(는) DisPlayer · '${o.file}' 은(는) obJector 를 씁니다. obJector 에서는 2D 를 UI 로만 씁니다 (oje.setText · setObject 등은 UI 로 만들어짐)`,
        1,
        o.file,
      );
    if (o) {
      const sm = all.find(m => has(m, CAM_ID));
      if (sm)
        throw new JBError(
          "SeongBin 은 DisPlayer 전용입니다 — obJector (3D) 에서는 3D 카메라 YunMint 를 씁니다 ('Use YunMint call yun;')",
          1,
          sm.file,
        );
    }
    if (o) {
      const cm = all.find(m => has(m, COL_ID));
      if (cm) throw new JBError('colliders 는 DisPlayer 전용입니다 — obJector (3D) 와는 쓸 수 없습니다', 1, cm.file);
    }
    prog.oje = !!o;
  }
  for (const m of libs) check(m, prog);
  for (const m of tasks.values()) {
    const ch = [];
    for (let a = m; a && !a.checked; a = extOf(a)) ch.push(a);
    while (ch.length) {
      const a = ch.pop();
      a.checked = true;
      check(a, prog);
    }
  } // 부모 (jaw.extends) 를 먼저 — 변수를 물려받으므로
  return prog;
}

