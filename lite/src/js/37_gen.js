// C 키 입력: 키 이름 · 가상 키 (jaw.keyClick · keyPush · keyRlse)
const JB_KEY_C1 = [
  '/* ---- 키 입력 (jaw.isKeyInput · keyClick · keyPush · keyRlse) ---- */',
  'static inline const char *jb_kcanon(const char *n, char *b) {   /* 소문자 · 별칭 → 기본 이름 (b 는 24칸) */',
  '    int k = 0;',
  "    while (n[k] && k < 23) { char ch = n[k]; b[k] = (ch >= 'A' && ch <= 'Z') ? (char)(ch + 32) : ch; k++; }",
  '    b[k] = 0;',
  '    static const char *A[][2] = { {" ", "space"}, {"spacebar", "space"}, {"return", "enter"}, {"escape", "esc"}, {"control", "ctrl"},',
  '        {"arrowup", "up"}, {"arrowdown", "down"}, {"arrowleft", "left"}, {"arrowright", "right"} };',
  '    for (size_t i = 0; i < sizeof A / sizeof A[0]; i++) if (!strcmp(b, A[i][0])) return A[i][1];',
  '    return b;',
  '}',
  'static inline double jb_kms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }',
  'static pthread_mutex_t jb_kmx = PTHREAD_MUTEX_INITIALIZER;',
  'static struct { char n[24]; int held; double tap; } jb_vk[64]; static int jb_nvk = 0;   /* 가상 키 · 터미널 키 */',
  'static inline int jb_vkIdx(const char *n) {   /* jb_kmx 잡은 상태에서 */',
  '    for (int i = 0; i < jb_nvk; i++) if (!strcmp(jb_vk[i].n, n)) return i;',
  '    if (jb_nvk >= 64) return -1;',
  '    strcpy(jb_vk[jb_nvk].n, n); jb_vk[jb_nvk].held = 0; jb_vk[jb_nvk].tap = 0;',
  '    return jb_nvk++;',
  '}',
  'static inline void jb_keyVirt(const char *name, int mode, int line) {   /* 0 톡 · 1 누름 · 2 뗌 */',
  '    char b[24]; const char *n = jb_kcanon(name, b);',
  '    if (!n[0]) { fprintf(stderr, "line %d: the key name is empty\\n", line); exit(1); }',
  '    pthread_mutex_lock(&jb_kmx);',
  '    int i = jb_vkIdx(n);',
  '    if (i >= 0) { if (mode == 0) jb_vk[i].tap = jb_kms() + 17; else if (mode == 1) jb_vk[i].held = 1; else { jb_vk[i].held = 0; jb_vk[i].tap = 0; } }',
  '    pthread_mutex_unlock(&jb_kmx);',
  '}',
  'static inline int jb_vkOn(const char *n) {',
  '    pthread_mutex_lock(&jb_kmx);',
  '    int r = 0; double now = jb_kms();',
  '    for (int i = 0; i < jb_nvk; i++) if (!strcmp(jb_vk[i].n, n)) { r = jb_vk[i].held || now < jb_vk[i].tap; break; }',
  '    pthread_mutex_unlock(&jb_kmx);',
  '    return r;',
  '}',
];
// 화면(SDL)이 있으면 SDL 키보드 · 키에 묶인 버튼
const JB_KEY_DIS = [
  'static int jb_key(const char *name) { char b[24]; const char *n = jb_kcanon(name, b); return jb_vkOn(n) || jb_sdlKey(n) || jb_btnKey(n); }',
];
// 화면이 없으면 터미널에서 (글자가 들어올 때마다 잠깐 눌림 · 누르고 있으면 반복 입력으로 이어짐)
const JB_KEY_TERM = [
  '#ifndef _WIN32',
  '#include <termios.h>',
  '#include <unistd.h>',
  '#include <signal.h>',
  '#include <poll.h>',
  'static struct termios jb_tio0; static int jb_tioOn = 0, jb_termTried = 0;',
  'static void jb_tioRestore(void) { if (jb_tioOn) { tcsetattr(0, TCSANOW, &jb_tio0); jb_tioOn = 0; } }',
  'static void jb_tioSig(int s) { jb_tioRestore(); signal(s, SIG_DFL); raise(s); }',
  'static void jb_termTap(const char *n) {',
  '    pthread_mutex_lock(&jb_kmx);',
  '    int i = jb_vkIdx(n); if (i >= 0) jb_vk[i].tap = jb_kms() + 120;',
  '    pthread_mutex_unlock(&jb_kmx);',
  '}',
  'static void *jb_termRd(void *a) {',
  '    (void)a; unsigned char c;',
  '    for (;;) {',
  '        if (read(0, &c, 1) != 1) return NULL;',
  '        char one[2] = {0, 0}; const char *n = one;',
  '        if (c == 27) {   /* ESC 또는 화살표 (ESC [ A~D) */',
  '            struct pollfd pf = {0, POLLIN, 0}; unsigned char s2[2];',
  '            if (poll(&pf, 1, 30) > 0 && read(0, s2, 1) == 1 && (s2[0] == 91 || s2[0] == 79) && read(0, s2 + 1, 1) == 1)',
  '                n = s2[1] == 65 ? "up" : s2[1] == 66 ? "down" : s2[1] == 67 ? "right" : s2[1] == 68 ? "left" : "";',
  '            else n = "esc";',
  '        }',
  '        else if (c == 13 || c == 10) n = "enter";',
  '        else if (c == 9) n = "tab";',
  '        else if (c == 127 || c == 8) n = "backspace";',
  '        else if (c == 32) n = "space";',
  '        else if (c >= 65 && c <= 90) one[0] = (char)(c + 32);',
  '        else one[0] = (char)c;',
  '        if (n[0]) jb_termTap(n);',
  '    }',
  '}',
  'static void jb_termStart(void) {',
  '    if (jb_termTried) return;',
  '    jb_termTried = 1;',
  '    if (!isatty(0) || tcgetattr(0, &jb_tio0) != 0) return;',
  '    struct termios t = jb_tio0; t.c_lflag &= ~(tcflag_t)(ICANON | ECHO); t.c_cc[VMIN] = 1; t.c_cc[VTIME] = 0;',
  '    if (tcsetattr(0, TCSANOW, &t) != 0) return;',
  '    jb_tioOn = 1; atexit(jb_tioRestore); signal(SIGINT, jb_tioSig); signal(SIGTERM, jb_tioSig);',
  '    pthread_t th; if (pthread_create(&th, NULL, jb_termRd, NULL) == 0) pthread_detach(th);',
  '}',
  '#else',
  'static void jb_termStart(void) {}',
  '#endif',
  'static int jb_key(const char *name) {',
  '    pthread_mutex_lock(&jb_kmx); jb_termStart(); pthread_mutex_unlock(&jb_kmx);',
  '    char b[24]; return jb_vkOn(jb_kcanon(name, b));',
  '}',
];
// C 변환이 아직 모르는 명령 (0.9.2 · 0.9.3 에 Lite 에 들어온 것) — 조용히 빠지지 않게 오류
const C_NEW = new Set([
  'colliders.setMaterial',
  'colliders.setObjMaterialAs',
  'colliders.setCenter',
  'colliders.setMassCenter',
  'colliders.setMass',
  'colliders.push',
  'colliders.setSpin',
  'DisPlayer.moveEase',
  'jawbreaker.timeSetUtc',
  'jawbreaker.copyText',
  'jawbreaker.pasteText',
  'jawbreaker.textInput',
  'jawbreaker.setInput',
  'jawbreaker.terminateThis',
]);
function genC(prog) {
  if (prog.oje)
    throw new JBError(
      'C 변환은 아직 obJector (3D) 를 지원하지 않습니다 (편집기 · HTML 내보내기 · jdh build exe 에서 실행됨)',
      1,
      prog.mainPath,
    );
  {
    const walk = l => {
      for (const x of l || []) {
        if ((x.k === 'var' && x.ty === 'data') || (x.k === 'func' && (x.params || []).some(q => q.ty === 'data')))
          throw new JBError(
            'C 변환은 아직 data 형식을 지원하지 않습니다 (편집기 · HTML 내보내기 · jdh build exe 에서 실행됨)',
            x.line,
            x.file,
          );
        walk(x.body);
        walk(x.then);
        walk(x.else);
      }
    };
    for (const m of [...prog.libs, ...prog.tasks.values()]) walk(m.ast);
  }
  for (const m of prog.tasks.values()) {
    // 객체지향 (.jb 의 func · 메서드 · jaw.extends · cloneObj) 은 아직 C 변환이 안 됨
    const f = m.ast.find(x => x.k === 'func');
    if (f)
      throw new JBError(
        'C 변환은 아직 .jb 파일의 func (메서드) 를 지원하지 않습니다 (편집기 · HTML · EXE 에서만 실행됨)',
        f.line,
        m.file,
      );
    walkCalls(m.ast, c => {
      if (
        c.target &&
        (c.target.mod === '@meth' ||
          (c.target.mod === 'jawbreaker' && c.name === 'extends') ||
          (c.target.mod === DIS_ID && c.name === 'cloneObj') ||
          c.target.mod === WAK_ID ||
          c.target.mod === FLW_ID ||
          c.target.mod === SFK_ID ||
          C_NEW.has(c.target.mod + '.' + c.target.name))
      )
        throw new JBError(
          `C 변환은 아직 ${c.target.mod === '@meth' ? '오브젝트의 메서드' : c.name} 를 지원하지 않습니다 (편집기 · HTML · EXE 에서만 실행됨)`,
          c.line,
          c.file || m.file,
        );
    });
  }
  {
    const seen = new Set(),
      walk = (x, file) => {
        if (!x || typeof x !== 'object' || seen.has(x)) return;
        seen.add(x); // (0.10.1) 함수 형식 · 함수 값
        if (Array.isArray(x)) {
          for (const y of x) walk(y, file);
          return;
        }
        if (x.k && (x.k === 'fnref' || x.fnv || isFn(x.ty) || isFn(x.retTy) || (x.params || []).some(q => isFn(q.ty))))
          throw new JBError(
            'C 변환은 아직 함수 형식 (함수 값) 을 지원하지 않습니다 (편집기 · HTML · EXE 에서만 실행됨)',
            x.line || 1,
            x.file || file,
          );
        for (const k in x) if (k !== 'info' && k !== 'target' && k !== 'asInfo' && k !== 'lnode') walk(x[k], file);
      };
    for (const m of [...prog.libs, ...prog.tasks.values()]) walk(m.ast, m.file);
  }
  if (RECS.size) {
    const R = RECS.values().next().value;
    throw new JBError(
      `Type (사용자 정의 타입 · ${[...RECS.keys()].join(', ')}) 을 쓰는 프로젝트의 C 변환은 아직 지원하지 않습니다 (편집기 · HTML · EXE 에서만 실행됨)`,
      R.line,
      R.file,
    );
  } // (0.10.1)
  /*DEV-START*/ if (prog.exts && prog.exts.size)
    throw new JBError(
      `사용자 라이브러리(${[...prog.exts.keys()].join(', ')})를 쓰는 프로젝트의 C 변환은 아직 지원하지 않습니다`,
      1,
      prog.mainPath,
    ); /*DEV-END*/
  const used = {
    wait: false,
    cat: false,
    set: false,
    ls: false,
    li: false,
    lf: false,
    exit: false,
    send: false,
    thread: false,
    dis: false,
    ttf: false,
    img: false,
  };
  const D = () => {
    used.dis = true;
    used.thread = true;
    used.math = true;
  }; // 화면 런타임 사용
  const anySetup = [...prog.tasks.values()].some(m => {
    let f = false;
    walkCalls(m.ast, c => {
      if (c.target && c.target.mod === 'jawbreaker' && c.target.name === 'setup') f = true;
    });
    return f;
  });
  used.setup = anySetup;
  used.thread = anySetup || [...prog.tasks.values()].some(m => m.ast.filter(s => s.k === 'run').length > 1);
  let lblN = 0;
  // goTo(줄) → C 의 goto: 대상 줄 (파일:줄) 을 미리 모아 그 문장 앞에 이름표 jb_go_파일_줄: 을 붙임 · 줄은 상수여야 함
  const gotoAt = new Set();
  {
    const walk = l => {
      for (const x of l) {
        if (x.k === 'call' && x.target && x.target.mod === 'jawbreaker' && x.target.name === 'goTo') {
          if (x.args[0].k !== 'num')
            throw new JBError('C 변환은 goTo 의 줄 번호가 숫자 상수일 때만 됩니다 (예: goTo(12);)', x.line, x.file);
          gotoAt.add(x.file + ':' + x.args[0].v);
        }
        if (x.body) walk(x.body);
        if (x.then) walk(x.then);
        if (x.else) walk(x.else);
      }
    };
    for (const m of prog.tasks.values()) walk(m.ast);
    for (const m of prog.libs.values()) walk(m.ast);
  }
  const cid = n => n.replace(/[^A-Za-z0-9_]/gu, ch => '_u' + ch.codePointAt(0).toString(16) + '_');
  const pvT = i =>
    i.ty === 'string'
      ? `((char *)jb_pv_${cid(i.name)}())`
      : i.ty === 'matrix'
        ? `(*(double (*)[${i.dims[0]}][${i.dims[1]}])jb_pv_${cid(i.name)}())`
        : `(*(${CT[i.ty]} *)jb_pv_${cid(i.name)}())`;
  const pvUsed = new Map();
  const vname = i =>
    i.kind === 'pvar'
      ? (D(), pvUsed.set(i.name, i), pvT(i))
      : i.kind === 'public'
        ? `p_${cid(i.name)}`
        : i.kind === 'global'
          ? `g_${cid(i.mod)}_${cid(i.name)}`
          : i.kind === 'tvar'
            ? `c->v_${cid(i.name)}`
            : i.kind === 'rvar'
              ? `c->r${i.runK}_v_${cid(i.name)}`
              : `v_${cid(i.name)}`;
  const fname = (m, n) => `f_${cid(m)}_${cid(n)}`;
  const tidx = new Map([...prog.tasks.keys()].map((k, i) => [k, i]));
  const dynB = m => (m.belongDecl || []).some(d => !d.scene); // run 안에 dis.BelongObj 가 있는 파일
  const tname = p => `task_${tidx.get(p)}`;
  const CT = {
    int: 'int',
    float: 'double',
    bit: 'unsigned char',
    string: 'char',
    matrix: 'double',
    list: 'jb_list',
    compound: 'jb_list',
  };
  const RT = {
    int: 'int',
    float: 'double',
    bit: 'unsigned char',
    string: 'const char *',
    list: 'jb_list *',
    compound: 'jb_list *',
    matrix: 'const double *',
  };
  // 함수에 넘기는 값: 리스트 · compound → const jb_list * · 행렬 → const double * (함수 안에서 복사)
  const lptr = (a, ty) => {
    used.list = true;
    if (a.k === 'mat') {
      used.ltmp = true;
      return `jb_ltmp(${a.rows[0].length}${a.rows[0].map(x => ', ' + toIt(x)).join('')})`;
    }
    if (a.ty === 'any') return `jb_ilist(${anyx(a)}, ${ty === 'compound' ? 4 : 3}, ${a.line})`;
    return `&${lv(a)}`;
  };
  const argC = (a, pp) => (pp.ty === 'matrix' ? msrc(a) : isL(pp.ty) ? lptr(a, pp.ty) : conv(a, pp.ty));
  // 문자열 · 리스트 · 행렬을 돌려주는 함수: 호출하는 쪽이 결과 자리(jb_o_)를 넘김 — 호출마다 따로 (f("a") == f("b") · 스레드 · 재귀)
  const retOut = d =>
    d.retTy === 'string'
      ? ['(char[JB_STR_MAX]){0}']
      : isL(d.retTy)
        ? ((used.list = used.lring = true), ['jb_lring()'])
        : d.retTy === 'matrix'
          ? ((used.mat = true), [`(double[${msz(d.retDims)}]){0}`])
          : [];
  let curFnC = null,
    sendHere = false;
  // 리스트: jb_list 변수 · 항목(any) 은 jb_it 값
  const lv = e => (
    (used.list = true),
    e.k === 'call' ? `(*${cx(e)})` : e.k === 'objvar' ? ovx(e) : e.k === 'member' ? marr(e) : vname(e.info)
  ); // 함수가 돌려준 리스트 = (*f(…))
  // obj.id.변수 → 그 오브젝트에 귀속된 파일 실행의 변수
  const ovx = e => (
    D(),
    `((struct ${tname(e.info.file)}_ctx *)jb_inst_ctx(${cstr(e.id)}, ${tidx.get(e.info.file)}, ${e.line}))->${e.info.runK != null ? `r${e.info.runK}_` : ''}v_${cid(e.name)}`
  );
  const OKEY = { pos: "'p'", scale: "'s'", vel: "'v'", color: "'c'", text: "'x'", trigid: "'i'" };
  const oid = e => (e.id === null ? '""' : cstr(e.id)); // id 없음 = 자기 자신 (귀속된 파일)
  let curIdC = null; // setObjPos 등의 행렬 안 obj.Xpos → 지금 바꾸는 오브젝트
  function anyx(e) {
    // any 식 → jb_it
    used.list = true;
    if (e.k === 'idx')
      return `jb_lget(${e.base.ty === 'any' ? `jb_ilist(${anyx(e.base)}, 0, ${e.line})` : '&' + lv(e.base)}, ${cx(e.i)}, ${e.line})`;
    return `jb_iadd(${toIt(e.l)}, ${toIt(e.r)}, ${e.line})`;
  }
  function toIt(e) {
    // 값 → 리스트 항목 jb_it (넣을 때 jb_own 으로 복사)
    used.list = true;
    if (e.k === 'mat' && e.asList) {
      used.lnest = true;
      return `jb_ltmpit(${e.comp ? 4 : 3}, ${e.rows[0].length}${e.rows[0].map(x => ', ' + toIt(x)).join('')})`;
    }
    if (e.ty === 'any') {
      const r = anyx(e);
      return e.chk === 'scalar' ? `jb_iscal(${r}, ${e.line})` : r;
    }
    if (e.ty === 'string') return `jb_sit(${cx(e)})`;
    if (e.ty === 'matrix') return `jb_mit(${msrc(e)}, ${e.dims[0]}, ${e.dims[1]})`;
    if (isL(e.ty)) return `jb_lit(&${lv(e)}, ${e.ty === 'list' ? 3 : 4})`;
    return `jb_dit(${cx(e)})`;
  }
  function lassign(nm, e, push) {
    used.list = true;
    if (e.k === 'mat') {
      // 새 리스트를 다 만든 뒤 바꿈 (a = [a[2], 1]; 도 됨)
      push('{ jb_list _t = {0};');
      for (const x of e.rows[0]) push(`    jb_ladd(&_t, ${toIt(x)});`);
      push(`    jb_lmove(&${nm}, &_t); }`);
    } else if (e.k === 'call' && e.strf === 'splitStr') {
      used.str = used.split = true;
      push(`{ jb_list _t = {0}; jb_lsplit(&_t, ${cx(e.args[0])}, ${cx(e.args[1])}); jb_lmove(&${nm}, &_t); }`);
    } else if (e.ty === 'any')
      push(`jb_lcopy(&${nm}, jb_ilist(${anyx(e)}, ${e.chk === 'compound' ? 4 : 3}, ${e.line}));`);
    else push(`jb_lcopy(&${nm}, &${lv(e)});`);
  }
  const sfx = (ty, d) => (ty === 'string' ? '[JB_STR_MAX]' : ty === 'matrix' ? `[${d[0]}][${d[1]}]` : '');
  // 행렬 변수의 C 배열 이름
  const marr = e =>
    e.k === 'objvar'
      ? ovx(e)
      : e.k === 'id'
        ? vname(e.info)
        : e.info && e.info.kind === 'public'
          ? vname(e.info)
          : `g_${cid(e.mod)}_${cid(e.name)}`;
  // 행렬 식 → const double * (성분은 행 순서)
  function msrc(e) {
    used.mat = true;
    if (e.ty === 'any') return `jb_imat(${anyx(e)}, ${e.dims[0]}, ${e.dims[1]}, ${e.line})`; // compound 항목
    if (e.k === 'mat')
      return `(const double[]){${e.rows
        .flat()
        .map(x => cx(x))
        .join(', ')}}`;
    if (e.k === 'id' || e.k === 'objvar' || (e.k === 'member' && e.info)) return `&${marr(e)}[0][0]`;
    if (e.k === 'objprop') {
      D();
      return `jb_getm(${oid(e)}, ${OKEY[e.key]}, ${e.line})`;
    }
    if (e.k === 'call') return cx(e); // 행렬을 돌려주는 함수
    return `(const double[]){${new Array(e.dims[0] * e.dims[1]).fill('0').join(', ')}}`;
  }
  const mstr = e => ((used.mstr = true), `jb_mstr(${msrc(e)}, ${e.dims[0]}, ${e.dims[1]})`);
  const msz = d => d[0] * d[1];
  const cstr = s =>
    '"' +
    s
      .replace(/[\\"]/g, '\\$&')
      .replace(/[\x00-\x1f]/g, c =>
        c === '\n'
          ? '\\n'
          : c === '\t'
            ? '\\t'
            : c === '\r'
              ? '\\r'
              : '\\' + c.charCodeAt(0).toString(8).padStart(3, '0'),
      ) +
    '"';
  const FM = { int: '%d', bit: '%d', float: '%g', string: '%s' };
  function flat(e, acc) {
    if (e.k === 'bin' && e.op === '+' && e.ty === 'string') {
      flat(e.l, acc);
      flat(e.r, acc);
    } else acc.push(e);
    return acc;
  }
  function cat(e) {
    used.cat = true;
    let fmt = '';
    const a = [];
    for (const p of flat(e, [])) {
      if (p.k === 'str') fmt += p.v.replace(/%/g, '%%');
      else if (p.ty === 'matrix') {
        fmt += '%s';
        a.push(mstr(p));
      } else if (p.ty === 'any') {
        fmt += '%s';
        a.push(`jb_ifmt(${anyx(p)})`);
      } else if (isL(p.ty)) {
        fmt += '%s';
        a.push(`jb_lfmt(&${lv(p)})`);
      } else {
        fmt += FM[p.ty];
        a.push(cx(p));
      }
    }
    return `jb_cat(${cstr(fmt)}${a.map(x => ', ' + x).join('')})`;
  }
  function cx(e) {
    if (e.ty === 'any') {
      const r = anyx(e);
      return e.chk === 'string' ? `jb_istr(${r}, ${e.line})` : e.chk ? `jb_inum(${r}, ${e.line})` : r;
    }
    switch (e.k) {
      case 'num':
        return e.isFloat ? e.raw : String(e.v);
      case 'str':
        return cstr(e.v);
      case 'bool':
        return e.v ? '1' : '0';
      case 'id':
        return vname(e.info);
      case 'member':
        if (e.lnode) return `${lv(e.lnode)}.n`;
        if (e.mod === DIS_ID) {
          D();
          return e.name === 'idWidthmode' ? 'jb_widthmode()' : e.name === 'displayX' ? 'jb_disw()' : 'jb_dish()';
        }
        if (e.mod === 'jawbreaker') {
          used.now = true;
          const k = JAW_NOW_I.indexOf(e.name);
          return k === 8 ? 'jb_now(8)' : `((int)jb_now(${k}))`;
        }
        if (e.mod === CAN_ID) {
          D();
          const r = {
            ScreenClicked: 'jb_clicked()',
            MouseX: 'jb_mousex()',
            MouseY: 'jb_mousey()',
            SceneName: 'jb_scenename()',
          }[e.name];
          if (!r)
            throw new JBError(
              `C 변환은 아직 can.${e.name} 을(를) 지원하지 않습니다 (편집기 · HTML · EXE 에서만 실행됨)`,
              e.line,
              e.file,
            );
          return r;
        }
        if (e.info && e.info.kind === 'public') return vname(e.info);
        return `g_${cid(e.mod)}_${cid(e.name)}`;
      case 'un':
        return `(${e.op}${cx(e.e)})`;
      case 'idx':
        if (e.anyBase) {
          used.list = true;
          return `(*jb_imel(${anyx(e.base)}, ${cx(e.i)}, ${cx(e.j)}, ${e.line}))`;
        }
        if (e.base.k === 'objprop') {
          D();
          const comp =
            e.i.k === 'num' && e.j.k === 'num'
              ? String(e.j.v - 1)
              : ((used.ix = true), `jb_ix(${cx(e.i)}, 1) * 0 + jb_ix(${cx(e.j)}, 2)`);
          return `jb_getf(${oid(e.base)}, ${OKEY[e.base.key]}, ${comp}, ${e.line})`;
        }
        used.ix = true;
        return `${marr(e.base)}[jb_ix(${cx(e.i)}, ${e.base.dims[0]})][jb_ix(${cx(e.j)}, ${e.base.dims[1]})]`;
      case 'objprop':
        D();
        if (e.key === 'istrig') return `jb_geti(${oid(e)}, ${e.line})`;
        if (e.key === 'iscol') return `jb_iscol(${oid(e)}, ${e.line})`;
        if (e.key === 'anifr') return `jb_anifr(${oid(e)}, ${e.line})`;
        if (e.key === 'colid') return `jb_colid(${oid(e)}, ${e.line})`;
        if (STR_KEYS.has(e.key)) return `jb_gets(${oid(e)}, ${OKEY[e.key]}, ${e.line})`;
        return msrc(e);
      case 'objkeep':
        D();
        return `jb_keep(${curIdC || '""'}, '${e.key[0] === 'pos' ? 'p' : e.key[0] === 'scale' ? 's' : 'v'}', ${e.key[1]})`;
      case 'caninp':
        throw new JBError(
          `C 변환은 아직 can.input 을 지원하지 않습니다 (편집기 · HTML · EXE 에서만 실행됨)`,
          e.line,
          e.file,
        );
      case 'canobj':
        D();
        if (e.right)
          throw new JBError(`C 변환은 아직 can.${e.prop} 을(를) 지원하지 않습니다 (편집기 · HTML · EXE 에서만 실행됨)`, e.line, e.file);
        return `${e.btn === 'push' ? 'jb_btnPush' : e.btn === 'rel' ? 'jb_btnRel' : e.btn ? 'jb_btnClick' : 'jb_mtouch'}(${oid(e)}, ${e.line})`;
      case 'objvar':
        return ovx(e);
      case 'mat':
        return msrc(e);
      case 'call': {
        if (e.lfind) return `jb_lfind(&${lv(e.lnode)}, ${toIt(e.args[0])})`;
        if (e.canKey) {
          used.key = true;
          used.thread = true;
          return `jb_key(${cx(e.args[0])})`;
        }
        if (e.fileEx) {
          used.fexist = true;
          const a = e.args[0]; // 따옴표 안의 경로는 미리 프로젝트 기준으로 (./ ../ 처리)
          if (a.k === 'str') {
            const r = resolveTaskPath(a.v, e.file);
            return `jb_fileExists(${cstr(r == null ? a.v : r)})`;
          }
          return `jb_fileExists(${cx(a)})`;
        }
        if (e.strf) {
          if (!STRF[e.strf].c)
            throw new JBError(
              `C 변환은 아직 ${e.strf} 을(를) 지원하지 않습니다 (편집기 · HTML · EXE 에서만 실행됨)`,
              e.line,
              e.file,
            );
          used.str = true;
          const a = e.args.map(x => cx(x));
          return STRF[e.strf].c.replace(/%(\d)/g, (_, k) => a[+k]);
        }
        if (!e.math)
          return `${fname(e.target.mod, e.name)}(${[...retOut(e.target.def), ...e.args.map((a, i) => argC(a, e.target.def.params[i]))].join(', ')})`;
        used.math = true;
        const a = e.args.map(x => cx(x)),
          fm = MATH[e.math];
        if (e.math === 'random') used.rand = true;
        if (e.math === 'abs') return e.ty === 'int' ? `abs(${a[0]})` : `fabs(${a[0]})`;
        if (e.math === 'min' || e.math === 'max')
          return e.ty === 'int'
            ? `jb_${e.math}i(${a[0]}, ${a[1]})`
            : ((used[e.math + 'f'] = true), `jb_${e.math}f(${a[0]}, ${a[1]})`);
        return fm.c.replace(/%(\d)/g, (_, k) => a[+k]);
      }
      case 'bin':
        if (e.ty === 'string') return cat(e);
        if ((e.op === '==' || e.op === '!=') && (e.l.ty === 'any' || e.r.ty === 'any'))
          return `(${e.op === '!=' ? '!' : ''}jb_ieq(${toIt(e.l)}, ${toIt(e.r)}))`;
        if ((e.op === '==' || e.op === '!=') && e.l.ty === 'string')
          return `(strcmp(${cx(e.l)}, ${cx(e.r)}) ${e.op} 0)`;
        if (e.ty === 'int' && (e.op === '/' || e.op === '%')) {
          used.idiv = true;
          return `${e.op === '/' ? 'jb_idiv' : 'jb_imod'}(${cx(e.l)}, ${cx(e.r)}, ${e.line})`;
        } // 0 으로 나누면 오류 · 32비트로 감쌈
        if (e.trunc || e.idv) {
          used.math = true;
          if (e.idv) used.idiv = true;
          const v = e.idv
            ? `jb_ddiv(${cx(e.l)}, ${cx(e.r)}, ${e.line})`
            : e.op === '%'
              ? `fmod((double)(${cx(e.l)}), (double)(${cx(e.r)}))`
              : `(${cx(e.l)} ${e.op} ${cx(e.r)})`;
          return e.trunc ? `trunc(${v})` : v;
        } // 정수끼리 나눈 값 (9 / 2 = 4.5) · 정수 자리면 소수점 아래를 버림
        if (e.op === '%') {
          used.math = true;
          return `fmod((double)(${cx(e.l)}), (double)(${cx(e.r)}))`;
        } // float 나머지
        return `(${cx(e.l)} ${e.op} ${cx(e.r)})`;
    }
  }
  const conv = (e, to) => (to === 'bit' && e.ty !== 'bit' ? `((${cx(e)}) != 0)` : cx(e));
  const I = n => '    '.repeat(n);
  let ckOn = false; // 귀속된 파일의 run: 문장마다 '지워졌나 · 꺼졌나' 확인
  let selfOn = false; // BelongObj 가 있는 파일의 run: 문장마다 '실행 중 귀속됐나' 를 이 스레드에 반영
  function stmts(list, ind, out) {
    for (const s of list) {
      if (gotoAt.has(s.file + ':' + s.line))
        out.push(`${I(ind)}jb_go_${cid(s.file)}_${s.line}: ;   /* goTo(${s.line}) */`);
      if (ckOn) out.push(I(ind) + 'JB_CK();');
      if (s.k === 'loop') used.spin = true;
      if (selfOn) out.push(I(ind) + 'JB_SELF(c);');
      stmt(s, ind, out);
    }
  }
  // id 란: "<태그>" · "" (자기 자신) 이면 실행할 때 id 목록으로, 보통 글자면 그대로
  function withIds(a, L, body) {
    if (a.k === 'str' && a.v && !(a.v.length > 2 && a.v[0] === '<' && a.v.endsWith('>'))) {
      const p = curIdC;
      curIdC = cstr(a.v);
      try {
        L(body(curIdC));
      } finally {
        curIdC = p;
      }
      return;
    }
    const p = curIdC;
    curIdC = '_id';
    try {
      L(
        `{ jb_ids _L = jb_resolve(${cx(a)}, ${a.line}); for (int _k = 0; _k < _L.n; _k++) { const char *_id = _L.v[_k]; ${body('_id')} } free(_L.v); }`,
      );
    } finally {
      curIdC = p;
    }
  }
  const colorC = a => (a.ty === 'string' ? `jb_colstr(${cx(a)}, ${a.line})` : `jb_coli(${cx(a)}, ${a.line})`);
  // 화면 명령 → 런타임 함수
  function disCall(s, t, L) {
    D();
    const A = s.args,
      ln = s.line;
    if (t.mod === SND_ID) {
      // soundMaster → SDL2_mixer
      used.snd = true;
      switch (t.name) {
        case 'setSpeaker':
          return L(`jb_setSpeaker(${cx(A[0])}, ${ln});`);
        case 'playSfx':
          return L(`jb_sndPlay(${cx(A[0])}, ${cx(A[1])}, ${cx(A[2])}, -1, ${ln});`);
        case 'repeatPart':
        case 'repatPart':
        case 'introPart':
          return L(`jb_sndPart(${cx(A[0])}, ${cx(A[1])}, ${cx(A[2])}, ${cx(A[3])}, ${ln});`);
        case 'repeatingPlay':
          return L(
            `jb_sndPlay(${cx(A[0])}, ${cx(A[1])}, 0, ${cx(A[2])} < 0 ? (jb_err(${ln}, "the repeat count must be 0 (forever) or more"), 0) : ${cx(A[2])}, ${ln});`,
          );
        case 'setVol':
          return L(`jb_setVol(${cx(A[0])}, ${cx(A[1])}, ${ln});`);
        case 'break':
          return L(`jb_sndBreak(${cx(A[0])}, ${A.length > 1 ? `(${cx(A[1])}) != 0` : '0'}, ${ln});`);
        case 'setFadein':
        case 'setFadeout':
          return L(`jb_setFade(${cx(A[0])}, ${t.name === 'setFadein' ? 1 : 0}, ${cx(A[1])}, ${ln});`);
        case 'belongto':
          return L(`jb_spkBelong(${cx(A[0])}, ${cx(A[1])}, ${ln});`);
        case 'belongtoScene':
          return L(`jb_spkScene(${cx(A[0])}, ${cx(A[1])}, ${ln});`);
      }
    }
    if (t.mod === CAM_ID) {
      // SeongBin
      switch (t.name) {
        case 'setUpCam':
          return L('jb_setUpCam();');
        case 'setCam':
          return L(`jb_setCam(${cx(A[0])}, ${ln});`);
        case 'setMainCamas':
          return L(`jb_setMainCam(${cx(A[0])}, ${ln});`);
        case 'setZoom':
          return L(`jb_setZoom(${cx(A[0])}, ${cx(A[1])}, ${ln});`);
        case 'follow':
          return L(`jb_camFollow(${cx(A[0])}, ${cx(A[1])}, ${ln});`);
        case 'followOut':
          return L(`jb_camFollow(${cx(A[0])}, "", ${ln});`);
        case 'moveCamto': {
          const ms = s.forExpr ? cx(s.forExpr) : '0';
          return L(
            `{ const char *_c = jb_camid(${cx(A[0])}, ${ln}); int _ms = ${ms}; if (_ms < 0) jb_err(${ln}, "the move time must be 0 or more"); if (_ms > 0) { jb_moveStart(_c, ${msrc(A[1])}, _ms, ${ln}); jb_moveWait(_c); } else jb_setPos(_c, ${msrc(A[1])}, ${ln}); }`,
          );
        }
      }
    }
    if (t.mod === MAG_ID) {
      // 이미지 파일은 실행하는 폴더 기준 같은 경로에서 읽음
      if (t.name === 'setasTexture')
        return L(`jb_setasTexture(${cx(A[0])}, ${msrc(A[1])}, ${msrc(A[2])}, ${cx(s.saveAs)}, ${ln});`);
      if (t.name === 'setasAnime') {
        const a = A[0];
        if (a.k === 'mat')
          return L(
            `jb_setasAnime((const char *[]){ ${a.rows[0].map(x => cx(x)).join(', ')} }, ${a.rows[0].length}, ${cx(A[1])}, ${cx(A[2])}, ${ln});`,
          );
        used.list = true;
        return L(
          `{ const jb_list *_l = ${a.ty === 'any' ? `jb_ilist(${anyx(a)}, 3, ${a.line})` : '&' + lv(a)}; const char **_f = malloc(sizeof(char *) * (size_t)(_l->n + 1)); for (int _k = 0; _k < _l->n; _k++) _f[_k] = jb_istr(_l->a[_k], ${ln}); jb_setasAnime(_f, _l->n, ${cx(A[1])}, ${cx(A[2])}, ${ln}); free(_f); }`,
        );
      }
      if (t.name === 'wearTexture') return withIds(A[0], L, id => `jb_wearTexture(${id}, ${cx(A[1])}, ${ln});`);
      if (t.name === 'applyAnime') return withIds(A[0], L, id => `jb_runAnime(${id}, ${cx(A[1])}, 1.0, ${ln});`);
      if (t.name === 'runAnime') return withIds(A[0], L, id => `jb_runAnime(${id}, ${cx(A[1])}, ${cx(A[2])}, ${ln});`);
      if (t.name === 'breakAnime') return withIds(A[0], L, id => `jb_breakAnime(${id}, ${ln});`);
      if (t.name === 'importFile') {
        if (IMG_RE.test(s.imgPath)) used.img = true;
        return L(`jb_importFile(${cstr(s.imgPath)}, ${cx(s.saveAs)}, ${ln});   /* 이름 → 경로 */`);
      }
      if (t.name === 'importFolder') {
        for (const [nm, path] of s.folderFiles) {
          if (IMG_RE.test(path)) used.img = true;
          L(`jb_importFile(${cstr(path)}, ${cstr(nm)}, ${ln});`);
        }
        return;
      } /* 폴더 안 파일마다 */
      return withIds(A[0], L, id => `jb_setTexture(${id}, ${cx(A[1])}, ${msrc(A[2])}, ${msrc(A[3])}, ${ln});`);
    }
    if (t.mod === CAN_ID) {
      if (t.name === 'popupScene' || t.name === 'closeScene')
        throw new JBError(
          `C 변환은 아직 can.${t.name} 을 지원하지 않습니다 (편집기 · HTML 내보내기에서만 실행됨)`,
          s.line,
          s.file,
        );
      if (t.name === 'setUpScene') return L('jb_setUpScene();');
      if (t.name === 'setasButton') return withIds(A[0], L, id => `jb_setButton(${id}, ${ln});`);
      if (t.name === 'bindInput') {
        used.key = true;
        return withIds(A[0], L, id => `jb_bindInput(${id}, ${cx(s.toExpr)}, ${ln});`);
      }
      if (t.name === 'setExistableScene') return withIds(A[1], L, id => `jb_existScene(${cx(A[0])}, ${id}, ${ln});`);
      return L(`jb_${t.name}(${cx(A[0])}, ${ln});`);
    }
    if (t.mod === COL_ID)
      switch (t.name) {
        case 'setLink':
          return withIds(A[0], L, id => `jb_setLink(${id}, ${cx(A[1])}, ${ln});`);
        case 'setVelocity':
          return withIds(A[0], L, id => `jb_setVelocity(${id}, ${msrc(A[1])}, ${ln});`);
        case 'setVelocityX':
        case 'setVelocityY': {
          // 다른 방향은 지금 속도 그대로
          const X = t.name === 'setVelocityX';
          return withIds(
            A[0],
            L,
            id =>
              `{ double _v = ${cx(A[1])}, _w = jb_getf(${id}, 'v', ${X ? 1 : 0}, ${ln}); jb_setVelocity(${id}, (const double[]){ ${X ? '_v, _w' : '_w, _v'} }, ${ln}); }`,
          );
        }
        case 'setAnchor':
          return withIds(A[0], L, id => `jb_setAnchor(${id}, ${cx(A[1])}, ${ln});`);
        case 'setCollider':
        case 'setColider':
          return withIds(
            A[2],
            L,
            id => `jb_setCollider(${msrc(A[0])}, ${msrc(A[1])}, ${id}, ${cx(A[3])}, ${cx(A[4])}, ${ln});`,
          );
        case 'setTrigger':
          return withIds(A[2], L, id => `jb_setTrigger(${msrc(A[0])}, ${msrc(A[1])}, ${id}, ${cx(A[3])}, ${ln});`);
        case 'setColliderVisible':
          return L(`jb_colVisible(${cx(A[0])});`);
        case 'setMaterial':
        case 'setObjMaterialAs':
        case 'setCenter':
        case 'setMassCenter':
        case 'setMass':
        case 'push':
        case 'setSpin':
          throw new JBError(
            `C 변환은 아직 col.${t.name} (질량 · 머티리얼 · 회전 물리) 를 지원하지 않습니다 (편집기 · HTML 내보내기 · jdh build exe 에서 실행됨)`,
            s.line,
            s.file,
          );
        case 'setGravity':
          return L(`jb_setGravity(${cx(A[0])});`);
      }
    switch (t.name) {
      case 'waitF':
        return L(`jb_waitF(${cx(A[0])});`);
      case 'setDisplay':
        return L('jb_setDisplay();');
      case 'setDisplayColor':
        return L(`jb_setDisplayColor(${cx(A[0])}, ${ln});`);
      case 'setFont':
        used.ttf = true;
        return L(
          s.fontPath ? `jb_setFont(${cstr(s.fontPath)}, ${ln});` : `jb_setFont(jb_fontArg(${cx(A[0])}), ${ln});`,
        );
      case 'setupObject':
        return L('jb_setupObject();');
      case 'enableScreenScale':
      case 'disableScreenScale':
        return L(`jb_screenScale(${t.name === 'enableScreenScale' ? 1 : 0});`);
      case 'setResol':
        return L(`jb_setResol((int)(${cx(A[0])}), ${ln});`);
      case 'setObject':
        return withIds(A[1], L, id => `jb_setObject(${id}, ${msrc(A[0])}, ${msrc(A[2])}, ${colorC(A[3])}, ${ln});`);
      case 'setObjPlg': {
        const nv = A.length - 2,
          pv = k => (k < nv ? msrc(A[k]) : 'NULL');
        return withIds(
          A[nv],
          L,
          id => `jb_setObjPlg(${id}, ${nv}, ${pv(0)}, ${pv(1)}, ${pv(2)}, ${pv(3)}, ${colorC(A[nv + 1])}, ${ln});`,
        );
      }
      case 'setObjCyl':
        return withIds(A[1], L, id => `jb_setObjCyl(${id}, ${msrc(A[0])}, ${cx(A[2])}, ${colorC(A[3])}, ${ln});`);
      case 'setText':
        used.ttf = true;
        return withIds(
          A[2],
          L,
          id => `jb_setText(${id}, ${msrc(A[0])}, ${cx(A[1])}, ${cx(A[3])}, ${cx(A[4])}, ${colorC(A[5])}, ${ln});`,
        );
      case 'setObjPos':
      case 'setObjScale':
      case 'setObjAlpha':
      case 'setObjColor':
      case 'setObjOverlay': {
        const aK = t.name === 'setObjAlpha' && A[1].ty === 'float' && !A[1].anyInt ? ' * 255' : '',
          to =
            t.name === 'setObjAlpha'
              ? `(const double[]){ (double)(${cx(A[1])})${aK} }`
              : t.name === 'setObjColor'
                ? `jb_colrgb(${colorC(A[1])})`
                : t.name === 'setObjOverlay'
                  ? `jb_ovrgba(${colorC(A[1])}, ${cx(A[2])})`
                  : msrc(A[1]);
        if (!s.forExpr) {
          if (t.name === 'setObjPos') return withIds(A[0], L, id => `jb_setPos(${id}, ${msrc(A[1])}, ${ln});`);
          if (t.name === 'setObjScale') return withIds(A[0], L, id => `jb_setScale(${id}, ${msrc(A[1])}, ${ln});`);
          if (t.name === 'setObjAlpha') return withIds(A[0], L, id => `jb_setAlpha(${id}, ${cx(A[1])}${aK}, ${ln});`);
          if (t.name === 'setObjOverlay')
            return withIds(A[0], L, id => `jb_setOverlay(${id}, ${colorC(A[1])}, ${cx(A[2])}, ${ln});`);
          return withIds(A[0], L, id => `jb_setcolor(${id}, ${colorC(A[1])}, ${ln});`);
        }
        // for ms: 모두 함께 바뀌기 시작하면 (한 프레임) 다음 줄 — 끝은 기다리지 않음
        const kind = {
          setObjPos: "'p'",
          setObjScale: "'s'",
          setObjAlpha: "'a'",
          setObjColor: "'c'",
          setObjOverlay: "'o'",
        }[t.name];
        const p = curIdC;
        curIdC = '_id';
        try {
          L(
            `{ jb_ids _L = jb_resolve(${cx(A[0])}, ${ln}); int _ms = ${cx(s.forExpr)}; for (int _k = 0; _k < _L.n; _k++) { const char *_id = _L.v[_k]; jb_easeNext = ${s.easeExpr ? `jb_easeId(${cx(s.easeExpr)}, ${ln})` : '0'}; jb_tweenStart(_id, ${kind}, ${to}, _ms, ${ln}); } if (_ms > 0 && _L.n > 0) jb_waitF(1); free(_L.v); }`,
          );
        } finally {
          curIdC = p;
        }
        return;
      }
      case 'rotateObj': {
        // 모두 함께 돌기 시작하면 (한 프레임) 다음 줄
        const p = curIdC;
        curIdC = '_id';
        try {
          L(
            `{ jb_ids _L = jb_resolve(${cx(A[0])}, ${ln}); double _a = ${cx(A[1])}; int _ms = ${cx(A[2])}; for (int _k = 0; _k < _L.n; _k++) jb_rotate(_L.v[_k], _a, _ms, ${ln}); if (_ms > 0 && _L.n > 0) jb_waitF(1); free(_L.v); }`,
          );
        } finally {
          curIdC = p;
        }
        return;
      }
      case 'setGlow':
        return L(`/* dis.setGlow: C 변환에서는 빛 번짐을 그리지 않음 */`);
      case 'setRenderLimit':
        return L(`jb_setRenderLimit(${cx(A[0])}, ${ln});`);
      case 'setTilemap':
        throw new JBError(
          'C 변환은 아직 dis.setTilemap 을 지원하지 않습니다 (편집기 · HTML 내보내기에서만 실행됨)',
          s.line,
          s.file,
        );
      case 'nudgeObj':
        return withIds(A[0], L, id => `jb_nudge(${id}, ${msrc(A[1])}, ${cx(A[2])}, ${cx(A[3])}, ${ln});`);
      case 'setTextNudge':
        return withIds(A[0], L, id => `jb_setTextNudge(${id}, ${cx(A[1])}, ${ln});`);
      case 'setObjNudge':
        return withIds(A[0], L, id => `jb_setObjNudge(${id}, ${cx(A[1])}, ${ln});`);
      case 'moveObj': {
        // 모두 함께 움직이고, 다 끝나면 다음 줄
        const ms = s.forExpr ? cx(s.forExpr) : '0';
        const p = curIdC;
        curIdC = '_id';
        try {
          L(
            `{ jb_ids _L = jb_resolve(${cx(A[0])}, ${ln}); int _ms = ${ms}; for (int _k = 0; _k < _L.n; _k++) { const char *_id = _L.v[_k]; jb_easeNext = ${s.easeExpr ? `jb_easeId(${cx(s.easeExpr)}, ${ln})` : '0'}; jb_moveStart(_id, ${msrc(s.toExpr)}, _ms, ${ln}); } if (_ms > 0) for (int _k = 0; _k < _L.n; _k++) jb_moveWait(_L.v[_k]); free(_L.v); }`,
          );
        } finally {
          curIdC = p;
        }
        return;
      }
      case 'setLink':
        return withIds(A[0], L, id => `jb_setLink(${id}, ${cx(A[1])}, ${ln});`);
      case 'removeObj':
      case 'escParent':
      case 'splitParent':
        return withIds(A[0], L, id => `jb_${t.name}(${id}, ${ln});`);
      case 'setParent':
        return L(`jb_setParent(${cx(s.relChild)}, ${cx(s.relParent)}, ${ln});`);
      case 'setObjLayer':
        return withIds(A[0], L, id => `jb_setLayer(${id}, ${cx(A[1])}, ${ln});`);
      case 'ascendObjLayer':
        return withIds(A[0], L, id => `jb_ascendLayer(${id}, ${cx(A[1])}, ${ln});`);
      case 'setTxtContent':
        return withIds(A[0], L, id => `jb_settext(${id}, ${cx(A[1])}, ${ln});`);
      case 'tagObj':
        return withIds(A[0], L, id => `jb_tagObj(${id}, ${cx(A[1])}, ${ln});`);
      case 'setObjAlpha': {
        const aK = A[1].ty === 'float' && !A[1].anyInt ? ' * 255' : '';
        return withIds(A[0], L, id => `jb_setAlpha(${id}, (${cx(A[1])})${aK}, ${ln});`);
      }
      case 'disableObj':
      case 'enableObj':
        return withIds(A[0], L, id => `jb_enableObj(${id}, ${t.name === 'enableObj' ? 1 : 0}, ${ln});`);
      case 'getVar': {
        const ty = s.asInfo.ty,
          nm = vname(s.asInfo);
        const take =
          ty === 'string'
            ? ((used.set = true),
              `if (_t != 's') jb_err(${ln}, "getVar: the variable must be a string"); jb_set(${nm}, _s);`)
            : ty === 'matrix'
              ? ((used.mat = true),
                `if (_t != 'm') jb_err(${ln}, "getVar: the variable must be a matrix[1, 2]"); jb_mcpy(&${nm}[0][0], _m, 2);`)
              : `if (_t != 'f') jb_err(${ln}, "getVar: the variable must be a number"); ${nm} = (${CT[ty]})${ty === 'bit' ? '(_f != 0)' : '_f'};`;
        return L(
          `{ double _f = 0, _m[2] = {0, 0}; const char *_s = ""; int _t = jb_getvar(${cx(A[0])}, ${cx(A[1])}, ${ln}, &_f, &_s, _m); ${take} }`,
        );
      }
    }
    L(`/* ${s.lib}.${t.name}() */`);
  }
  function ifs(s, ind, head, out) {
    if (s.isTry)
      throw new JBError(
        'C 변환은 아직 try { } catch { } 를 지원하지 않습니다 (편집기 · HTML 내보내기 · jdh build exe 에서 실행됨)',
        s.line,
        s.file,
      );
    out.push(`${I(ind)}${head} (${cx(s.cond)}) {`);
    stmts(s.then, ind + 1, out);
    if (s.else) {
      if (s.elseIf) {
        ifs(s.else[0], ind, '} else if', out);
        return;
      }
      out.push(`${I(ind)}} else {`);
      stmts(s.else, ind + 1, out);
    }
    out.push(`${I(ind)}}`);
  }
  function stmt(s, ind, out) {
    const L = t => out.push(I(ind) + t);
    switch (s.k) {
      case 'use':
      case 'lib':
      case 'func':
        return;
      case 'belong':
        return; // 귀속은 실행 시작 표 (jb_start_bound · jb_start_scene) 로
      case 'var': {
        if (s.pub) return;
        const nm = vname(s.info);
        if (isL(s.ty)) {
          used.list = true;
          if (s.info.kind !== 'tvar' && s.info.kind !== 'rvar') L(`jb_list ${nm} = {0};`);
          if (s.init) lassign(nm, s.init, L);
          return;
        }
        if (s.ty === 'matrix') {
          if (s.info.kind !== 'tvar' && s.info.kind !== 'rvar') L(`double ${nm}${sfx('matrix', s.dims)} = {{0}};`);
          if (s.init) L(`jb_mcpy(&${nm}[0][0], ${msrc(s.init)}, ${msz(s.dims)});`);
          return;
        }
        if (s.info.kind === 'tvar' || s.info.kind === 'rvar') {
          // 구조체 필드 (0 으로 초기화되어 있음)
          if (s.init) {
            if (s.ty === 'string') {
              used.set = true;
              L(`jb_set(${nm}, ${cx(s.init)});`);
            } else L(`${nm} = ${conv(s.init, s.ty)};`);
          }
          return;
        }
        if (s.ty === 'string') {
          if (s.init) {
            L(`char ${nm}[JB_STR_MAX];`);
            L(`jb_set(${nm}, ${cx(s.init)});`);
            used.set = true;
          } else L(`char ${nm}[JB_STR_MAX] = "";`);
        } else L(`${CT[s.ty]} ${nm} = ${s.init ? conv(s.init, s.ty) : '0'};`);
        return;
      }
      case 'assign': {
        const nm = vname(s.info);
        if (isL(s.ty)) {
          lassign(nm, s.expr, L);
          return;
        }
        if (s.ty === 'matrix') {
          L(`jb_mcpy(&${nm}[0][0], ${msrc(s.expr)}, ${msz(s.dims)});`);
          return;
        }
        if (s.ty === 'string') {
          used.set = true;
          L(`jb_set(${nm}, ${cx(s.expr)});`);
        } else L(`${nm} = ${conv(s.expr, s.ty)};`);
        return;
      }
      case 'eassign':
        if (s.isList) {
          if (s.anyBase) L(`jb_lsetd(${anyx(s.target)}, ${cx(s.i)}, ${toIt(s.expr)}, ${s.line});`);
          else L(`jb_lset(&${lv(s.target)}, ${cx(s.i)}, ${toIt(s.expr)}, ${s.line});`);
          return;
        }
        if (s.anyMat) {
          L(`*jb_imel(${anyx(s.target)}, ${cx(s.i)}, ${cx(s.j)}, ${s.line}) = ${cx(s.expr)};`);
          return;
        }
        if (s.target.k === 'objprop') {
          D();
          used.ix = true;
          L(
            `jb_setf(${oid(s.target)}, ${OKEY[s.target.key]}, jb_ix(${cx(s.i)}, 1) * 0 + jb_ix(${cx(s.j)}, 2), ${cx(s.expr)}, ${s.line});`,
          );
          return;
        }
        used.ix = true;
        L(
          `${marr(s.target)}[jb_ix(${cx(s.i)}, ${s.target.dims[0]})][jb_ix(${cx(s.j)}, ${s.target.dims[1]})] = ${cx(s.expr)};`,
        );
        return;
      case 'oassign': {
        const tg = s.target;
        D();
        if (tg.k === 'objvar') {
          const nm = ovx(tg);
          if (isL(tg.ty)) lassign(nm, s.expr, L);
          else if (tg.ty === 'matrix') {
            used.mat = true;
            L(`jb_mcpy(&${nm}[0][0], ${msrc(s.expr)}, ${msz(tg.dims)});`);
          } else if (tg.ty === 'string') {
            used.set = true;
            L(`jb_set(${nm}, ${cx(s.expr)});`);
          } else L(`${nm} = ${conv(s.expr, tg.ty)};`);
          return;
        }
        if (tg.key === 'color') L(`jb_setcolor(${oid(tg)}, ${colorC(s.expr)}, ${s.line});`);
        else if (tg.key === 'text') L(`jb_settext(${oid(tg)}, ${cx(s.expr)}, ${s.line});`);
        else if (tg.key === 'istrig') L(`jb_setistrig(${oid(tg)}, ${cx(s.expr)}, ${s.line});`);
        else L(`jb_setm(${oid(tg)}, ${OKEY[tg.key]}, ${msrc(s.expr)}, ${s.line});`);
        return;
      }
      case 'if':
        if (s.jumpTarget) s.lbl = ++lblN;
        if (s.jReturn) L(`jb_if_${s.lbl}:;`);
        ifs(s, ind, 'if', out);
        if (s.jBreak) L(`jb_ifend_${s.lbl}:;`);
        return;
      case 'loop':
        if (s.rep) {
          // loop [for (횟수)]
          used.math = true;
          const k = ++lblN;
          L(`for (double jb_r${k} = 0, jb_n${k} = floor((double)(${cx(s.rep)})); jb_r${k} < jb_n${k}; jb_r${k}++) {`);
          L('    JB_SPIN();');
          stmts(s.body, ind + 1, out);
          L('}');
          return;
        }
        if (s.ms) {
          // loop for ms
          used.clock = true;
          const k = ++lblN;
          L(
            `for (double jb_e${k} = jb_msnow() + (double)(${cx(s.ms)}); jb_msnow() < jb_e${k}${s.cond ? ` && (${cx(s.cond)})` : ''}; ) {`,
          );
          L('    JB_SPIN();');
          stmts(s.body, ind + 1, out);
          L('}');
          return;
        }
        L(`while (${s.cond ? cx(s.cond) : '1'}) {`);
        L('    JB_SPIN();');
        stmts(s.body, ind + 1, out);
        L('}');
        return;
      case 'run':
        L('{');
        stmts(s.body, ind + 1, out);
        L('}');
        return;
      case 'call': {
        const t = s.target;
        if (t.mod === 'store')
          throw new JBError(
            `C 변환은 아직 Store (저장) 를 지원하지 않습니다 (편집기 · HTML · EXE 에서만 실행됨)`,
            s.line,
            s.file,
          );
        if (t.mod === PJ_ID)
          throw new JBError(
            `C 변환은 아직 PageJaw (스크롤 페이지) 를 지원하지 않습니다 (편집기 · HTML 에서만 실행됨)`,
            s.line,
            s.file,
          );
        if (t.mod === 'jawbreaker') {
          if (t.name === 'log' || t.name === 'print') {
            const a = s.args[0];
            if (a.ty === 'matrix') {
              used.ls = true;
              L(`jb_log_s(${mstr(a)});`);
              return;
            }
            if (a.ty === 'any') {
              used.ls = true;
              L(`jb_log_s(jb_ifmt(${anyx(a)}));`);
              return;
            }
            if (isL(a.ty)) {
              used.ls = true;
              L(`jb_log_s(jb_lfmt(&${lv(a)}));`);
              return;
            }
            const f =
              a.ty === 'string'
                ? ((used.ls = true), 'jb_log_s')
                : a.ty === 'float'
                  ? ((used.lf = true), 'jb_log_f')
                  : ((used.li = true), 'jb_log_i');
            L(`${f}(${cx(a)});`);
          } else if (t.name === 'wait') {
            used.wait = true;
            L(`jb_wait(${cx(s.args[0])});`);
          } else if (t.name === 'keyClick' || t.name === 'keyPush' || t.name === 'keyRlse') {
            used.key = true;
            used.thread = true;
            L(`jb_keyVirt(${cx(s.args[0])}, ${t.name === 'keyClick' ? 0 : t.name === 'keyPush' ? 1 : 2}, ${s.line});`);
          } else if (t.name === 'setJson') {
            used.json = true;
            used.list = true;
            const a = s.args[1];
            if (a.k === 'mat' && a.asList) {
              L('{ jb_list _t = {0};');
              for (const x of a.rows[0]) L(`    jb_ladd(&_t, ${toIt(x)});`);
              L(`    jb_setJson(${cx(s.args[0])}, jb_lit(&_t, 4), ${s.line}); jb_lfree(&_t); }`);
            } else L(`jb_setJson(${cx(s.args[0])}, ${toIt(a)}, ${s.line});`);
          } else if (t.name === 'loadJson') {
            used.json = true;
            used.list = true;
            L(
              `{ jb_list _t = {0}; jb_loadJson(&_t, ${cx(s.args[0])}, ${s.line}); jb_lmove(&${vname(s.jinfo)}, &_t); }`,
            );
          } else if (t.name === 'genJson') {
            used.json = true;
            used.list = true;
            L(`jb_genJson(${cx(s.args[0])}, ${cx(s.args[1])}, ${s.line});`);
          } else if (
            [
              'exportFile',
              'openFile',
              'overWriteFile',
              'copyFileData',
              'openExFile',
              'updateExFile',
              'saveExFile',
              'connect',
              'spawn',
              'emit',
              'ask',
              'receive',
              'disconnect',
              'host',
              'reply',
              'replyErr',
              'emitTo',
              'reconnect',
              'receiveFor',
              'respond',
              'hostTls',
              'start',
              'limit',
              'route',
              'serve',
              'cors',
              'every',
              'after',
              'stopTimer',
              'get',
              'request',
              'deBug',
              'termDebug',
              'throw',
            ].includes(t.name)
          )
            throw new JBError(
              `C 변환은 아직 jaw.${t.name} 을 지원하지 않습니다 (편집기 · HTML 내보내기에서만 실행됨)`,
              s.line,
              s.file,
            );
          else if (t.name === 'terminate') {
            used.exit = true;
            L('exit(0);');
          } else if (t.name === 'sendto') {
            used.sendto = true;
            sendHere = true;
            L(`{ jb_next_ = ${tname(s.taskPath)}; goto jb_send_end_; }   /* sendto: 이 run 은 끝 → 그 파일로 */`);
          } else if (t.name === 'setup') {
            const sm = prog.tasks.get(s.taskPath);
            if (!(sm && sm.sceneBound)) L(`jb_setup(${tidx.get(s.taskPath)});`);
          } else if (t.name === 'goTo')
            L(
              `goto jb_go_${cid(s.file)}_${s.args[0].v};${s.gotoLabel ? `   /* goTo("${s.gotoLabel.replace(/\*\//g, '')}") */` : ''}`,
            );
          else if (t.name === 'label') L(`/* label("${String(s.args[0].v).replace(/\*\//g, '')}") */`);
          else if (t.name === 'break') L(s.jump.k === 'loop' ? 'break;' : `goto jb_ifend_${s.jump.lbl};`);
          else if (t.name === 'return' && s.leave) L('return;');
          else if (t.name === 'return' && s.ret) {
            if (s.retTy === 'string') {
              used.set = true;
              L(`{ jb_set(jb_o_, ${cx(s.args[0])}); return jb_o_; }`);
            } else if (isL(s.retTy)) {
              L('{');
              lassign('(*jb_o_)', s.args[0], x => L('    ' + x));
              L('    return jb_o_;');
              L('}');
            } else if (s.retTy === 'matrix') {
              used.mat = true;
              L(`{ jb_mcpy(jb_o_, ${msrc(s.args[0])}, ${msz(s.retDims)}); return jb_o_; }`);
            } else L(`return ${conv(s.args[0], s.retTy)};`);
          } else if (t.name === 'return') L(s.jump.k === 'loop' ? 'continue;' : `goto jb_if_${s.jump.lbl};`);
        } else if (t.mod === '@belong') {
          /* 오브젝트가 생길 때는 시작 표 (jb_start_bound · jb_start_scene) 로 · 아직 귀속되지 않은 실행이면 지금 귀속 */
          if (t.name === 'BelongObj') {
            D();
            L(`jb_bindNow(${cstr(s.args[0].v)}, ${tidx.get(s.file)}, c, c->jb_self_, ${s.line});`);
          }
        } else if (t.mod === '@list') {
          const nm = lv(s.lnode);
          if (t.name === 'add') L(`jb_ladd(&${nm}, ${toIt(s.args[0])});`);
          else if (t.name === 'insert') L(`jb_lins(&${nm}, ${cx(s.args[0])}, ${toIt(s.args[1])}, ${s.line});`);
          else if (t.name === 'remove') L(`jb_ldel(&${nm}, ${cx(s.args[0])}, ${s.line});`);
          else L(`jb_lclr(&${nm});`);
        } else if (
          t.mod === DIS_ID ||
          t.mod === COL_ID ||
          t.mod === CAN_ID ||
          t.mod === MAG_ID ||
          t.mod === SND_ID ||
          t.mod === CAM_ID
        ) {
          disCall(s, t, L);
        } else
          L(
            `${fname(t.mod, t.name)}(${[...retOut(t.def), ...s.args.map((a, i) => argC(a, t.def.params[i]))].join(', ')});`,
          );
      }
    }
  }

  const globalsL = [],
    protoL = [],
    funcL = [],
    initCalls = [],
    taskProto = [],
    taskL = [];
  for (const [n, i] of prog.publics)
    globalsL.push(`static ${CT[i.ty]} p_${cid(n)}${sfx(i.ty, i.dims)};   /* public */`);
  const structL = [];
  for (const [path, m] of prog.tasks) {
    const vars = m.ast.filter(s => s.k === 'var' && !s.pub);
    structL.push(`/* ${path} */`, `struct ${tname(path)}_ctx {`);
    if (dynB(m)) structL.push('    char jb_self_[JB_ID_MAX];   /* 실행 중 dis.BelongObj 로 귀속된 오브젝트 */');
    else if (!vars.length) structL.push('    int unused_;');
    for (const v of vars) structL.push(`    ${CT[v.ty]} v_${cid(v.name)}${sfx(v.ty, v.dims)};`);
    let rk = 0;
    for (const r of m.ast)
      if (r.k === 'run') {
        for (const v of r.body)
          if (v.k === 'var' && !v.pub)
            structL.push(`    ${CT[v.ty]} r${rk}_v_${cid(v.name)}${sfx(v.ty, v.dims)};   /* run ${rk + 1} */`);
        rk++;
      }
    structL.push('};');
  }
  structL.push('');
  for (const m of prog.libs) {
    const initL = [];
    for (const s of m.ast) {
      if (s.k === 'var' && !s.pub) {
        const nm = vname(s.info);
        globalsL.push(`static ${CT[s.ty]} ${nm}${sfx(s.ty, s.dims)};`);
        if (s.init) {
          if (isL(s.ty)) lassign(nm, s.init, x => initL.push('    ' + x));
          else if (s.ty === 'matrix') initL.push(`    jb_mcpy(&${nm}[0][0], ${msrc(s.init)}, ${msz(s.dims)});`);
          else if (s.ty === 'string') {
            used.set = true;
            initL.push(`    jb_set(${nm}, ${cx(s.init)});`);
          } else initL.push(`    ${nm} = ${conv(s.init, s.ty)};`);
        }
      }
    }
    if (initL.length) {
      funcL.push(`static void jb_init_${cid(m.name)}(void) {`, ...initL, '}', '');
      initCalls.push(`    jb_init_${cid(m.name)}();`);
    }
  }
  for (const m of prog.libs) {
    for (const s of m.ast) {
      if (s.k !== 'func') continue;
      const outP =
        s.retTy === 'string'
          ? ['char *jb_o_']
          : isL(s.retTy)
            ? ['jb_list *jb_o_']
            : s.retTy === 'matrix'
              ? ['double *jb_o_']
              : []; // 결과 자리 (호출하는 쪽이 줌)
      const ps0 = s.params.map(p =>
        p.ty === 'string'
          ? 'const char *' + vname(p.info)
          : isL(p.ty)
            ? `const jb_list *${vname(p.info)}_p`
            : p.ty === 'matrix'
              ? `const double *${vname(p.info)}_p`
              : CT[p.ty] + ' ' + vname(p.info),
      );
      const ps = outP.length || ps0.length ? [...outP, ...ps0].join(', ') : 'void';
      const fn = fname(m.name, s.name);
      if (isL(s.retTy) || s.params.some(p => isL(p.ty))) used.list = true;
      if (s.retTy === 'matrix' || s.params.some(p => p.ty === 'matrix')) used.mat = true;
      const sig = `static ${s.retTy ? RT[s.retTy] : 'void'} ${fn}(${ps})`;
      protoL.push(sig + ';');
      curFnC = fn;
      funcL.push(`/* lib ${m.name}${m.parentId ? ' (parent ' + m.parentId + ')' : ''} */`, sig + ' {');
      for (const p of s.params) {
        // 리스트 · compound · 행렬 매개변수는 복사본 (바꿔도 넘긴 쪽은 그대로)
        const v = vname(p.info);
        if (isL(p.ty)) funcL.push(`    jb_list ${v} = {0}; jb_lcopy(&${v}, ${v}_p);`);
        else if (p.ty === 'matrix')
          funcL.push(`    double ${v}[${p.dims[0]}][${p.dims[1]}]; jb_mcpy(&${v}[0][0], ${v}_p, ${msz(p.dims)});`);
      }
      stmts(s.body, 1, funcL);
      if (s.retTy === 'string') funcL.push('    jb_o_[0] = 0;', '    return jb_o_;   /* return(값) 없이 끝나면 "" */');
      else if (isL(s.retTy))
        funcL.push('    jb_lfree(jb_o_);', '    return jb_o_;   /* return(값) 없이 끝나면 빈 리스트 */');
      else if (s.retTy === 'matrix')
        funcL.push(
          `    memset(jb_o_, 0, sizeof(double) * ${msz(s.retDims)});`,
          '    return jb_o_;   /* return(값) 없이 끝나면 0 행렬 */',
        );
      else if (s.retTy) funcL.push('    return 0;   /* return(값) 없이 끝나면 0 */');
      funcL.push('}', '');
      curFnC = null;
    }
  }
  for (const [path, m] of prog.tasks) {
    const tn = tname(path),
      ctx = `struct ${tn}_ctx`;
    const sig = `static void ${tn}(void)`;
    taskProto.push(sig + ';');
    const vars = m.ast.filter(s => s.k === 'var' && !s.pub),
      runs = m.ast.filter(s => s.k === 'run');
    const bound = m.bound || m.sceneBound;
    taskL.push(`/* ${path} */`);
    runs.forEach((r, k) => {
      taskL.push(`static void *${tn}_run${k}(void *arg) {`, `    ${ctx} *c = (${ctx} *)arg;`, '    (void)c;');
      sendHere = false;
      ckOn = bound;
      selfOn = dynB(m);
      try {
        stmts(r.body, 1, taskL);
      } finally {
        ckOn = false;
        selfOn = false;
      }
      if (sendHere) taskL.push('jb_send_end_:', '    jb_trampoline();');
      taskL.push('    return NULL;', '}', '');
    });
    if (bound) {
      // 오브젝트 · 장면에 귀속되어 실행: 변수는 실행마다 따로, run 은 따로 도는 스레드
      D();
      taskL.push(
        `static void ${tn}_inst(const char *self, jb_tk *tk) {`,
        `    ${ctx} *c = calloc(1, sizeof *c);`,
        '    if (!c) exit(1);',
        '    tk->ctx = c;',
        '    const char *ps_ = jb_tself; jb_tk *pt_ = jb_ttk;',
        '    jb_tself = self; jb_ttk = tk;',
      );
      stmts(vars, 1, taskL);
      taskL.push('    jb_tself = ps_; jb_ttk = pt_;');
      runs.forEach((r, k) => taskL.push(`    jb_spawn_run(${tn}_run${k}, c, tk);`));
      taskL.push('}', '');
    }
    const heap = runs.length > 1 && !dynB(m); // run 이 여럿: 각각 스레드 (기다리지 않음 — sendto 로 넘어가도 쌓이지 않게) · 변수는 힙 (마지막 run 이 정리)
    if (heap) taskL.push(sig + ' {', `    ${ctx} *c = calloc(1, sizeof *c);`, '    if (!c) exit(1);');
    else
      taskL.push(
        sig + ' {',
        `    ${dynB(m) ? 'static ' : ''}${ctx} cv;${dynB(m) ? '   /* 실행 중 귀속되면 오브젝트가 이 변수들을 계속 씀 */' : ''}`,
        `    ${ctx} *c = &cv;`,
        '    memset(&cv, 0, sizeof cv);',
      );
    stmts(vars, 1, taskL);
    if (runs.length === 1) taskL.push(`    ${tn}_run0(c);`);
    else if (runs.length > 1) {
      used.runbg = true;
      used.thread = true;
      taskL.push(`    jb_rbox *bx = ${heap ? `jb_rbox_new(c, ${runs.length})` : 'NULL'};`, '    (void)bx;');
      runs.forEach((r, k) => taskL.push(`    jb_runbg(${tn}_run${k}, c, bx);`));
    }
    taskL.push('}', '');
  }
  if (used.dis) {
    // 귀속 표 · 부모 변수 찾기
    const boundTasks = [...prog.tasks].filter(([p, m]) => m.bound || m.sceneBound);
    taskL.push(
      'static void jb_inst_start(int task, const char *self, jb_tk *tk) {',
      '    switch (task) {',
      ...boundTasks.map(([p]) => `    case ${tidx.get(p)}: ${tname(p)}_inst(self, tk); break;`),
      '    default: (void)self; (void)tk; break;',
      '    }',
      '}',
    );
    taskL.push('static void jb_start_bound(jb_obj *o) {');
    for (const [id, paths] of prog.belongs)
      taskL.push(
        `    if (!strcmp(o->id, ${cstr(id)})) { ${paths.map(pp => `jb_bind(o, ${tidx.get(pp)});`).join(' ')} }`,
      );
    taskL.push('    (void)o;', '}', 'static void jb_start_scene(const char *name) {');
    for (const [nm, paths] of prog.sceneBelongs)
      taskL.push(
        `    if (!strcmp(name, ${cstr(nm)})) { ${paths.map(pp => `jb_bind_scene(${tidx.get(pp)});`).join(' ')} }`,
      );
    taskL.push('    (void)name;', '}', '');
  }
  const pvL = [];
  for (const [n, i] of pvUsed) {
    // 부모 → 그 부모 … 에 귀속된 파일에서 같은 이름 · 같은 형식의 변수
    const same = v =>
      v.k === 'var' &&
      !v.pub &&
      v.name === n &&
      v.ty === i.ty &&
      (v.ty !== 'matrix' || (v.dims[0] === i.dims[0] && v.dims[1] === i.dims[1]));
    const fieldOf = m => {
      if (m.ast.some(same)) return `v_${cid(n)}`;
      let rk = 0;
      for (const r of m.ast)
        if (r.k === 'run') {
          if (r.body.some(same)) return `r${rk}_v_${cid(n)}`;
          rk++;
        }
      return null;
    };
    const cases = [...prog.tasks].filter(([p, m]) => m.bound && fieldOf(m)).map(([p, m]) => [p, fieldOf(m)]);
    pvL.push(
      `static void *jb_pv_${cid(n)}(void) {`,
      '    void *r = NULL;',
      '    JB_LOCK();',
      '    jb_obj *o = jb_tself ? jb_find(jb_tself) : NULL;',
      '    for (int d = 0; o && o->parent[0] && !r && d < 256; d++) {',
      '        o = jb_find(o->parent);',
      '        if (!o) break;',
      '        for (int k = 0; k < o->ninst && !r; k++) switch (o->inst[k]->task) {',
      ...cases.map(
        ([p, f]) => `        case ${tidx.get(p)}: r = &((struct ${tname(p)}_ctx *)o->inst[k]->ctx)->${f}; break;`,
      ),
      '        default: break;',
      '        }',
      '    }',
      '    JB_UNLOCK();',
      `    if (!r) { fprintf(stderr, "can't find parent variable '%s' (no parent object has it)\\n", ${cstr(n)}); exit(1); }`,
      '    return r;',
      '}',
      '',
    );
  }
  const bodyText = [...globalsL, ...funcL, ...taskL].join('\n');
  const mainBase = baseOf(prog.mainPath).replace(/\.jb$/, '');
  const o = [];
  o.push(
    `/* Generated by Jawbreaker 1.2 — project "${prog.proj.name || '(이름 없음)'}", entry ${prog.mainPath} */`,
    `/* build:  gcc ${mainBase}.c -o ${mainBase}${used.thread ? ' -pthread' : ''}${used.math ? ' -lm' : ''}${used.dis ? ' $(sdl2-config --cflags --libs)' + (used.ttf ? ' -lSDL2_ttf' : '') + (used.img ? ' -lSDL2_image' : '') + (used.snd ? ' -lSDL2_mixer' : '') : ''} */`,
    ...(used.dis
      ? [
          `/* 화면(DisPlayer · colliders · Canvas · Magellan)은 SDL2${used.ttf ? ' + SDL2_ttf' : ''}${used.img ? ' + SDL2_image' : ''} 로 창을 띄웁니다 — 설치: apt install libsdl2-dev${used.ttf ? ' libsdl2-ttf-dev' : ''}${used.img ? ' libsdl2-image-dev' : ''} · brew install sdl2${used.ttf ? ' sdl2_ttf' : ''}${used.img ? ' sdl2_image' : ''} · Windows(MSYS2) pacman -S mingw-w64-x86_64-SDL2${used.ttf ? ' mingw-w64-x86_64-SDL2_ttf' : ''}${used.img ? ' mingw-w64-x86_64-SDL2_image' : ''} */`,
          ...(used.img
            ? ['/* 이미지는 프로젝트 안의 경로 그대로 읽으니, zip 으로 내보낸 프로젝트 폴더에서 실행하세요 */']
            : []),
          `/* 글자는 한글 글꼴을 자동으로 찾고, 못 찾으면 JB_FONT=글꼴.ttf 로 지정 · 창을 닫으면 프로그램도 끝 */`,
        ]
      : []),
    '',
    '#define _POSIX_C_SOURCE 200809L',
    '#include <stdio.h>',
    '#include <string.h>',
  );
  if (used.cat || used.dis || used.ltmp || used.lnest) o.push('#include <stdarg.h>');
  if (used.dis) o.push('#include <ctype.h>');
  if (
    used.exit ||
    used.idiv ||
    used.send ||
    used.setup ||
    used.ix ||
    used.math ||
    used.list ||
    used.dis ||
    used.key ||
    used.str ||
    used.json ||
    used.runbg
  )
    o.push('#include <stdlib.h>');
  if (used.thread) o.push('#include <pthread.h>');
  if (used.math || used.str || used.json) o.push('#include <math.h>');
  if ((used.rand || used.key || used.clock) && !used.wait) o.push('#include <time.h>');
  if (used.setup) o.push('#include <stdint.h>');
  if (used.wait) o.push('#include <time.h>', '#ifdef _WIN32', '#include <windows.h>', '#endif');
  o.push('');
  if (used.cat || used.set || used.list || used.dis || used.str || used.json || /JB_STR_MAX/.test(bodyText))
    o.push('#define JB_STR_MAX 256', '');
  if (used.spin)
    o.push(
      ...(used.dis
        ? [
            '#include <sched.h>',
            '/* 기다림 없는 반복이 화면 스레드를 막지 않게 가끔 양보 */',
            `static ${used.thread ? '__thread ' : ''}unsigned jb_spin_;`,
            '#define JB_SPIN() do { if ((++jb_spin_ & 255u) == 0) sched_yield(); } while (0)',
          ]
        : ['#define JB_SPIN() ((void)0)']),
      '',
    );
  if (used.clock)
    o.push(
      'static double jb_msnow(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }   /* loop for ms */',
    );
  if (used.wait)
    o.push(
      'static void jb_wait(int ms) {',
      '    if (ms < 0) ms = 0;',
      '#ifdef _WIN32',
      '    Sleep((DWORD)ms);',
      '#else',
      '    struct timespec ts;',
      '    ts.tv_sec = ms / 1000;',
      '    ts.tv_nsec = (long)(ms % 1000) * 1000000L;',
      '    nanosleep(&ts, NULL);',
      '#endif',
      '}',
    );
  if (used.send)
    o.push(
      'static int jb_depth = 0;',
      'static void jb_enter(void) {',
      used.thread
        ? '    if (__sync_add_and_fetch(&jb_depth, 1) > 32) { fprintf(stderr, "sendto: too deep\\n"); exit(1); }'
        : '    if (++jb_depth > 32) { fprintf(stderr, "sendto: too deep\\n"); exit(1); }',
      '}',
      used.thread
        ? 'static void jb_leave(void) { __sync_sub_and_fetch(&jb_depth, 1); }'
        : 'static void jb_leave(void) { jb_depth--; }',
    );
  if (used.ls) o.push('static void jb_log_s(const char *s) { printf("%s\\n", s); fflush(stdout); }');
  if (used.li) o.push('static void jb_log_i(int v) { printf("%d\\n", v); fflush(stdout); }');
  if (used.lf) o.push('static void jb_log_f(double v) { printf("%g\\n", v); fflush(stdout); }');
  if (used.set)
    o.push(
      'static void jb_set(char *dst, const char *src) {',
      '    if (dst == src) return;',
      '    strncpy(dst, src, JB_STR_MAX - 1);',
      "    dst[JB_STR_MAX - 1] = '\\0';",
      '}',
    );
  if (used.math)
    o.push(
      '#define JB_PI 3.14159265358979323846',
      '#define JB_D2R (JB_PI / 180.0)',
      '#define JB_R2D (180.0 / JB_PI)',
      'static inline int jb_mini(int a, int b) { return a < b ? a : b; }',
      'static inline int jb_maxi(int a, int b) { return a > b ? a : b; }',
      'static inline double jb_minf(double a, double b) { return a < b ? a : b; }',
      'static inline double jb_maxf(double a, double b) { return a > b ? a : b; }',
    );
  if (used.now)
    o.push(
      '#include <time.h>',
      '/* jaw.now… (지금 시각 · 이 컴퓨터의 시간대): 0 년 1 월 2 일 3 요일 (0 = 일) 4 시 5 분 6 초 7 밀리초 8 Unix 초 */',
      'static double jb_now(int k) {',
      '    struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);',
      '    time_t t = ts.tv_sec; struct tm *m = localtime(&t);',
      '    if (k == 8) return (double)ts.tv_sec + (double)(ts.tv_nsec / 1000000) / 1000.0;',
      '    if (k == 7) return (double)(ts.tv_nsec / 1000000);',
      '    if (!m) return 0;',
      '    switch (k) { case 0: return m->tm_year + 1900; case 1: return m->tm_mon + 1; case 2: return m->tm_mday; case 3: return m->tm_wday; case 4: return m->tm_hour; case 5: return m->tm_min; default: return m->tm_sec; }',
      '}',
    );
  if (used.rand)
    o.push('static double jb_rand(double a, double b) { return a + (b - a) * (rand() / ((double)RAND_MAX + 1.0)); }');
  if (used.fexist)
    o.push(
      'static int jb_fileExists(const char *p) {   /* jaw.fileExists: 실행한 폴더 기준 · 파일이나 폴더가 있으면 1 */',
      "    while (*p == '/') p++;",
      "    while (p[0] == '.' && p[1] == '/') p += 2;",
      '    if (!*p) return 0;',
      '    FILE *f = fopen(p, "rb");',
      '    if (!f) return 0;',
      '    fclose(f); return 1;',
      '}',
    );
  if (used.idiv)
    o.push(
      'static double jb_ddiv(double a, double b, int line) { if (b == 0) { fprintf(stderr, "%d: 0으로 나눌 수 없습니다\\n", line); exit(1); } return a / b; }',
      'static int jb_idiv(int a, int b, int line) {   /* 정수 나눗셈 — 인터프리터처럼 0 이면 오류 · 64비트로 계산해 32비트로 감쌈 */',
      '    if (b == 0) { fprintf(stderr, "line %d: division by zero\\n", line); exit(1); }',
      '    return (int)(unsigned)(long long)((long long)a / b);',
      '}',
      'static int jb_imod(int a, int b, int line) {',
      '    if (b == 0) { fprintf(stderr, "line %d: remainder of division by zero\\n", line); exit(1); }',
      '    return (int)(unsigned)(long long)((long long)a % b);',
      '}',
    );
  if (used.ix)
    o.push(
      'static int jb_ix(int i, int n) {',
      '    if (i < 1 || i > n) { fprintf(stderr, "matrix index %d out of range 1..%d\\n", i, n); exit(1); }',
      '    return i - 1;',
      '}',
    );
  if (used.mat)
    o.push(
      'static inline void jb_mcpy(double *d, const double *s, int n) { memmove(d, s, sizeof(double) * (size_t)n); }',
    );
  if (used.mstr)
    o.push(
      'static const char *jb_mstr(const double *m, int r, int c) {',
      `    static ${used.thread ? '__thread ' : ''}char buf[4][1024];`,
      `    static ${used.thread ? '__thread ' : ''}int k = 0;`,
      '    char *b = buf[k++ & 3];',
      '    size_t o = 0, cap = sizeof buf[0] - 2;',
      "    b[o++] = '[';",
      '    for (int i = 0; i < r; i++) {',
      '        for (int j = 0; j < c; j++) {',
      '            int w = snprintf(b + o, cap - o, "%s%g", j ? ", " : (i ? " | " : ""), m[i * c + j]);',
      '            if (w < 0 || o + (size_t)w >= cap) { o = cap; goto done; }',
      '            o += (size_t)w;',
      '        }',
      '    }',
      'done:',
      "    b[o++] = ']';",
      "    b[o] = '\\0';",
      '    return b;',
      '}',
    );
  if (used.list)
    o.push(
      'typedef struct jb_list jb_list;',
      'typedef struct { int s, r, c; double d; const char *p; double *m; jb_list *l; } jb_it;   /* 리스트 항목: s = 0 숫자 · 1 문자열 · 2 행렬 · 3 리스트 · 4 compound */',
      'struct jb_list { int n, cap; jb_it *a; };',
      ...(used.nolist ? ['static jb_list jb_nolist;   /* 오브젝트 변수 (C 에는 오브젝트가 없음) */'] : []),
      'static inline jb_it jb_dit(double d) { jb_it r = {0}; r.d = d; return r; }',
      'static inline jb_it jb_sit(const char *p) { jb_it r = {0}; r.s = 1; r.p = p; return r; }',
      'static inline jb_it jb_mit(const double *m, int rr, int cc) { jb_it r = {0}; r.s = 2; r.r = rr; r.c = cc; r.m = (double *)m; return r; }',
      'static inline jb_it jb_lit(const jb_list *l, int s) { jb_it r = {0}; r.s = s; r.l = (jb_list *)l; return r; }',
      'static inline void jb_lerr(int i, int n, int line) {',
      '    if (n < 1) fprintf(stderr, "line %d: list is empty\\n", line);',
      '    else fprintf(stderr, "line %d: list index %d out of range 1..%d\\n", line, i, n);',
      '    exit(1);',
      '}',
      'static inline void jb_ladd(jb_list *l, jb_it v);',
      'static inline void jb_lfree(jb_list *l);',
      'static inline jb_it jb_own(jb_it v) {   /* 넣을 때 복사 (compound 는 안쪽까지) */',
      '    if (v.s == 1) { size_t k = strlen(v.p) + 1; char *c = malloc(k); if (!c) exit(1); memcpy(c, v.p, k); v.p = c; }',
      '    else if (v.s == 2) { size_t k = sizeof(double) * (size_t)(v.r * v.c); double *c = malloc(k); if (!c) exit(1); memcpy(c, v.m, k); v.m = c; }',
      '    else if (v.s >= 3 && v.r == -1) v.r = 0;   /* 잠깐 만든 리스트 ([ … ] 안의 [ … ]): 복사 없이 옮김 */',
      '    else if (v.s >= 3) { jb_list *c = calloc(1, sizeof *c); if (!c) exit(1); for (int i = 0; i < v.l->n; i++) jb_ladd(c, v.l->a[i]); v.l = c; }',
      '    return v;',
      '}',
      'static inline void jb_ifree(jb_it v) {',
      '    if (v.s == 1) free((char *)v.p);',
      '    else if (v.s == 2) free(v.m);',
      '    else if (v.s >= 3) { jb_lfree(v.l); free(v.l); }',
      '}',
      'static inline void jb_lfree(jb_list *l) { for (int i = 0; i < l->n; i++) jb_ifree(l->a[i]); free(l->a); l->n = l->cap = 0; l->a = NULL; }',
      'static inline void jb_lgrow(jb_list *l) {',
      '    if (l->n < l->cap) return;',
      '    l->cap = l->cap ? l->cap * 2 : 8;',
      '    l->a = realloc(l->a, sizeof(jb_it) * (size_t)l->cap);',
      '    if (!l->a) { fprintf(stderr, "out of memory\\n"); exit(1); }',
      '}',
      'static inline void jb_ladd(jb_list *l, jb_it v) { v = jb_own(v); jb_lgrow(l); l->a[l->n++] = v; }',
      'static inline void jb_lins(jb_list *l, int i, jb_it v, int line) {',
      '    if (i < 1 || i > l->n + 1) jb_lerr(i, l->n + 1, line);',
      '    v = jb_own(v);',
      '    jb_lgrow(l);',
      '    memmove(l->a + i, l->a + i - 1, sizeof(jb_it) * (size_t)(l->n - i + 1));',
      '    l->a[i - 1] = v;',
      '    l->n++;',
      '}',
      'static inline void jb_ldel(jb_list *l, int i, int line) {',
      '    if (i < 1 || i > l->n) jb_lerr(i, l->n, line);',
      '    jb_ifree(l->a[i - 1]);',
      '    memmove(l->a + i - 1, l->a + i, sizeof(jb_it) * (size_t)(l->n - i));',
      '    l->n--;',
      '}',
      'static inline void jb_lclr(jb_list *l) { for (int i = 0; i < l->n; i++) jb_ifree(l->a[i]); l->n = 0; }',
      'static inline jb_it jb_lget(const jb_list *l, int i, int line) { if (i < 1 || i > l->n) jb_lerr(i, l->n, line); return l->a[i - 1]; }',
      'static inline void jb_lset(jb_list *l, int i, jb_it v, int line) {   /* 범위 밖에 넣으면 거기까지 늘림 · 사이의 빈 항목은 0 */\n    if (i < 1) { fprintf(stderr, \"line %d: a list index must be 1 or more (got %d)\\n\", line, i); exit(1); }\n    v = jb_own(v);\n    while (l->n < i) { jb_lgrow(l); l->a[l->n++] = jb_dit(0); }\n    jb_ifree(l->a[i - 1]); l->a[i - 1] = v;\n}',
      'static inline void jb_lmove(jb_list *d, jb_list *s) { jb_lfree(d); *d = *s; }',
      'static inline void jb_lcopy(jb_list *d, const jb_list *s) {',
      '    if (d == s) return;',
      '    jb_list t = {0, 0, NULL};',
      '    for (int i = 0; i < s->n; i++) jb_ladd(&t, s->a[i]);',
      '    jb_lmove(d, &t);',
      '}',
      'static inline int jb_ieq(jb_it a, jb_it b) {',
      '    if (a.s != b.s) return 0;',
      '    if (a.s == 0) return a.d == b.d;',
      '    if (a.s == 1) return strcmp(a.p, b.p) == 0;',
      '    if (a.s == 2) { if (a.r != b.r || a.c != b.c) return 0; for (int i = 0; i < a.r * a.c; i++) if (a.m[i] != b.m[i]) return 0; return 1; }',
      '    if (a.l->n != b.l->n) return 0;',
      '    for (int i = 0; i < a.l->n; i++) if (!jb_ieq(a.l->a[i], b.l->a[i])) return 0;',
      '    return 1;',
      '}',
      'static inline int jb_lfind(const jb_list *l, jb_it v) { for (int i = 0; i < l->n; i++) if (jb_ieq(l->a[i], v)) return i + 1; return 0; }',
      'static inline const char *jb_ikind(jb_it v) { static const char *K[] = {"a number", "a string", "a matrix", "a list", "a compound"}; return K[v.s]; }',
      'static inline void jb_ibad(int line, const char *want, jb_it v) { fprintf(stderr, "line %d: item is not %s (it is %s)\\n", line, want, jb_ikind(v)); exit(1); }',
      'static inline double jb_inum(jb_it v, int line) {',
      '    if (v.s == 1) { fprintf(stderr, "line %d: list item is not a number: \\"%s\\"\\n", line, v.p); exit(1); }',
      '    if (v.s) jb_ibad(line, "a number", v);',
      '    return v.d;',
      '}',
      'static inline const char *jb_istr(jb_it v, int line) {',
      '    if (!v.s) { fprintf(stderr, "line %d: list item is not a string: %g\\n", line, v.d); exit(1); }',
      '    if (v.s != 1) jb_ibad(line, "a string", v);',
      '    return v.p;',
      '}',
      'static inline jb_it jb_iscal(jb_it v, int line) { if (v.s >= 2) { fprintf(stderr, "line %d: a list holds only numbers and strings (got %s) - use a compound\\n", line, jb_ikind(v)); exit(1); } return v; }',
      'static inline const double *jb_imat(jb_it v, int r, int c, int line) {',
      '    if (v.s != 2) jb_ibad(line, "a matrix", v);',
      '    if (v.r != r || v.c != c) { fprintf(stderr, "line %d: matrix[%d, %d] is needed (the item is matrix[%d, %d])\\n", line, r, c, v.r, v.c); exit(1); }',
      '    return v.m;',
      '}',
      'static inline jb_list *jb_ilist(jb_it v, int s, int line) {',
      '    if (s ? v.s != s : v.s < 3) jb_ibad(line, s == 4 ? "a compound" : s == 3 ? "a list" : "a list or compound", v);',
      '    return v.l;',
      '}',
      'static inline void jb_lsetd(jb_it b, int i, jb_it v, int line) { jb_list *l = jb_ilist(b, 0, line); if (b.s == 3) jb_iscal(v, line); jb_lset(l, i, v, line); }',
      'static inline double *jb_imel(jb_it v, int i, int j, int line) {',
      '    if (v.s != 2) jb_ibad(line, "a matrix", v);',
      '    if (i < 1 || i > v.r || j < 1 || j > v.c) { fprintf(stderr, "line %d: [%d, %d] is outside the matrix[%d, %d]\\n", line, i, j, v.r, v.c); exit(1); }',
      '    return &v.m[(i - 1) * v.c + (j - 1)];',
      '}',
      'static inline void jb_sapp(char *b, size_t cap, size_t *o, const char *s) { size_t k = strlen(s); if (k > cap - 1 - *o) k = cap - 1 - *o; memcpy(b + *o, s, k); *o += k; b[*o] = 0; }',
      'static inline void jb_iapp(char *b, size_t cap, size_t *o, jb_it v, int q) {',
      '    char t[64];',
      '    if (v.s == 0) {',
      '        if (v.d == (double)(long long)v.d && v.d < 1e15 && v.d > -1e15) snprintf(t, sizeof t, "%lld", (long long)v.d);',
      '        else snprintf(t, sizeof t, "%g", v.d);',
      '        jb_sapp(b, cap, o, t);',
      '    }',
      '    else if (v.s == 1) { if (q) jb_sapp(b, cap, o, "\\""); jb_sapp(b, cap, o, v.p); if (q) jb_sapp(b, cap, o, "\\""); }',
      '    else if (v.s == 2) {',
      '        jb_sapp(b, cap, o, "[");',
      '        for (int i = 0; i < v.r; i++) for (int j = 0; j < v.c; j++) { snprintf(t, sizeof t, "%s%g", j ? ", " : (i ? " | " : ""), v.m[i * v.c + j]); jb_sapp(b, cap, o, t); }',
      '        jb_sapp(b, cap, o, "]");',
      '    }',
      '    else {',
      '        jb_sapp(b, cap, o, "[");',
      '        for (int i = 0; i < v.l->n; i++) { if (i) jb_sapp(b, cap, o, ", "); jb_iapp(b, cap, o, v.l->a[i], 1); }',
      '        jb_sapp(b, cap, o, "]");',
      '    }',
      '}',
      'static inline const char *jb_ifmt(jb_it v) {',
      `    static ${used.thread ? '__thread ' : ''} char buf[8][1024];`,
      `    static ${used.thread ? '__thread ' : ''} int k = 0;`,
      '    if (v.s == 1) return v.p;',
      '    char *b = buf[k++ & 7];',
      '    size_t o = 0;',
      '    b[0] = 0;',
      '    jb_iapp(b, sizeof buf[0], &o, v, 0);',
      '    return b;',
      '}',
      'static inline jb_it jb_iadd(jb_it a, jb_it b, int line) {',
      '    if (!a.s && !b.s) return jb_dit(a.d + b.d);',
      '    if (a.s != 1 && b.s != 1) { fprintf(stderr, "line %d: + does not work on matrix or list items (only joining with a string)\\n", line); exit(1); }',
      `    static ${used.thread ? '__thread ' : ''} char buf[8][JB_STR_MAX];`,
      `    static ${used.thread ? '__thread ' : ''} int k = 0;`,
      '    char *o = buf[k++ & 7];',
      '    snprintf(o, JB_STR_MAX, "%s%s", jb_ifmt(a), jb_ifmt(b));',
      '    return jb_sit(o);',
      '}',
      'static inline const char *jb_lfmt(const jb_list *l) { return jb_ifmt(jb_lit(l, 3)); }',
    );
  if (used.cat)
    o.push(
      'static const char *jb_cat(const char *fmt, ...) {',
      `    static ${used.thread ? '__thread ' : ''}char buf[8][JB_STR_MAX * 2];`,
      `    static ${used.thread ? '__thread ' : ''}int n = 0;`,
      '    char *b = buf[n++ & 7];',
      '    va_list ap;',
      '    va_start(ap, fmt);',
      '    vsnprintf(b, sizeof buf[0], fmt, ap);',
      '    va_end(ap);',
      '    return b;',
      '}',
    );
  if (used.lnest)
    o.push(
      'static jb_it jb_ltmpit(int s, int n, ...) {   /* [ … ] 안의 [ … ]: 새 리스트 (넣는 쪽이 가져감) */',
      '    jb_list *l = calloc(1, sizeof *l); if (!l) exit(1);',
      '    va_list ap; va_start(ap, n);',
      '    for (int i = 0; i < n; i++) jb_ladd(l, va_arg(ap, jb_it));',
      '    va_end(ap);',
      '    jb_it r = {0}; r.s = s; r.l = l; r.r = -1; return r;',
      '}',
    );
  if (used.ltmp)
    o.push(
      'static jb_list *jb_ltmp(int n, ...) {   /* [ … ] 를 함수에 바로 넘길 때 잠깐 쓰는 리스트 */',
      `    static ${used.thread ? '__thread ' : ''}jb_list t[8]; static ${used.thread ? '__thread ' : ''}int k = 0;`,
      '    jb_list *l = &t[k++ & 7]; jb_lfree(l);',
      '    va_list ap; va_start(ap, n);',
      '    for (int i = 0; i < n; i++) jb_ladd(l, va_arg(ap, jb_it));',
      '    va_end(ap); return l;',
      '}',
    );
  if (used.lring)
    o.push(
      'static jb_list *jb_lring(void) {   /* 리스트를 돌려주는 함수의 결과 자리 — 호출마다 다른 칸 (오래된 칸은 비우고 다시 씀) */',
      `    static ${used.thread ? '__thread ' : ''}jb_list t[256]; static ${used.thread ? '__thread ' : ''}int k = 0;`,
      '    jb_list *l = &t[k++ & 255]; jb_lfree(l); return l;',
      '}',
    );
  if (used.str)
    o.push(
      ..."/* \ubb38\uc790\uc5f4 \ud568\uc218 (\uae00\uc790 = UTF-8 \ud55c \uae00\uc790 \u00b7 \ubc88\ud638\ub294 1 \ubd80\ud130) */\nstatic char *jb_sbuf(void) { static JB_TL char b[16][JB_STR_MAX * 2]; static JB_TL int n = 0; return b[n++ & 15]; }\nstatic const char *jb_u8at(const char *s, int i) { while (*s && i > 0) { s++; while ((*s & 0xC0) == 0x80) s++; i--; } return s; }\nstatic int jb_strLen(const char *s) { int n = 0; for (; *s; s++) if ((*s & 0xC0) != 0x80) n++; return n; }\nstatic const char *jb_subStr(const char *s, int from, int cnt) {\n    char *b = jb_sbuf();\n    if (from < 1) { cnt += from - 1; from = 1; }\n    if (cnt <= 0) { b[0] = 0; return b; }\n    const char *p = jb_u8at(s, from - 1), *q = jb_u8at(p, cnt);\n    size_t k = (size_t)(q - p); if (k > JB_STR_MAX * 2 - 1) k = JB_STR_MAX * 2 - 1;\n    memcpy(b, p, k); b[k] = 0; return b;\n}\nstatic int jb_findStr(const char *s, const char *t) {\n    const char *p = strstr(s, t); if (!p) return 0;\n    int n = 1; for (const char *q = s; q < p; q++) if ((*q & 0xC0) != 0x80) n++;\n    return n;\n}\nstatic const char *jb_replaceStr(const char *s, const char *a, const char *r) {\n    char *b = jb_sbuf(); size_t o = 0, cap = JB_STR_MAX * 2 - 1, la = strlen(a), lr = strlen(r);\n    if (!la) { strncpy(b, s, cap); b[cap] = 0; return b; }\n    for (;;) {\n        const char *p = strstr(s, a); size_t k = p ? (size_t)(p - s) : strlen(s);\n        if (k > cap - o) k = cap - o;\n        memcpy(b + o, s, k); o += k;\n        if (!p) break;\n        k = lr > cap - o ? cap - o : lr; memcpy(b + o, r, k); o += k; s = p + la;\n    }\n    b[o] = 0; return b;\n}\nstatic const char *jb_caseStr(const char *s, int up) {\n    char *b = jb_sbuf(); size_t i = 0;\n    for (; s[i] && i < JB_STR_MAX * 2 - 1; i++) { char c = s[i]; b[i] = (char)(up ? (c >= 'a' && c <= 'z' ? c - 32 : c) : (c >= 'A' && c <= 'Z' ? c + 32 : c)); }\n    b[i] = 0; return b;\n}\nstatic int jb_isws(char c) { return c == ' ' || c == '\\t' || c == '\\n' || c == '\\r'; }\nstatic const char *jb_trimStr(const char *s) {\n    char *b = jb_sbuf(); while (jb_isws(*s)) s++;\n    size_t k = strlen(s); while (k && jb_isws(s[k - 1])) k--;\n    if (k > JB_STR_MAX * 2 - 1) k = JB_STR_MAX * 2 - 1;\n    memcpy(b, s, k); b[k] = 0; return b;\n}\nstatic double jb_strNum(const char *s) {\n    while (jb_isws(*s)) s++;\n    if (!*s) return 0;\n    char *e; double v = strtod(s, &e); while (jb_isws(*e)) e++;\n    return (*e || !isfinite(v)) ? 0 : v;\n}\nstatic int jb_toInt(const char *s) { double v = jb_strNum(s); return (v >= 2147483648.0 || v <= -2147483649.0) ? (int)(unsigned)(long long)v : (int)v; }\nstatic int jb_startsWith(const char *s, const char *t) { return strncmp(s, t, strlen(t)) == 0; }\nstatic int jb_endsWith(const char *s, const char *t) { size_t a = strlen(s), b = strlen(t); return b <= a && strcmp(s + a - b, t) == 0; }"
        .replace(/JB_TL /g, used.thread ? '__thread ' : '')
        .split('\n'),
    );
  if (used.split && used.list)
    o.push(
      ...'static void jb_lsplit(jb_list *l, const char *s, const char *sep) {   /* splitStr */\n    char t[JB_STR_MAX * 2];\n    if (!*sep) { while (*s) { const char *q = s + 1; while ((*q & 0xC0) == 0x80) q++; size_t k = (size_t)(q - s); memcpy(t, s, k); t[k] = 0; jb_ladd(l, jb_sit(t)); s = q; } return; }\n    size_t m = strlen(sep);\n    for (;;) {\n        const char *p = strstr(s, sep); size_t k = p ? (size_t)(p - s) : strlen(s);\n        if (k > sizeof t - 1) k = sizeof t - 1;\n        memcpy(t, s, k); t[k] = 0; jb_ladd(l, jb_sit(t));\n        if (!p) break;\n        s = p + m;\n    }\n}'.split(
        '\n',
      ),
    );
  if (used.json)
    o.push(
      ...(used.thread
        ? [
            'static pthread_mutex_t jb_jm = PTHREAD_MUTEX_INITIALIZER;',
            '#define JB_JL() pthread_mutex_lock(&jb_jm)',
            '#define JB_JU() pthread_mutex_unlock(&jb_jm)',
          ]
        : ['#define JB_JL() ((void)0)', '#define JB_JU() ((void)0)']),
      ..."/* JSON (jaw.setJson \u00b7 genJson) */\n#include <sys/stat.h>\n#ifdef _WIN32\n#include <direct.h>\n#define jb_mkdir(p) _mkdir(p)\n#else\n#define jb_mkdir(p) mkdir(p, 0755)\n#endif\ntypedef struct { char *b; size_t n, cap; } jb_sb;\nstatic inline void jb_sbput(jb_sb *s, const char *t, size_t k) {\n    if (s->n + k + 1 > s->cap) { s->cap = (s->n + k + 1) * 2; s->b = realloc(s->b, s->cap); if (!s->b) exit(1); }\n    memcpy(s->b + s->n, t, k); s->n += k; s->b[s->n] = 0;\n}\nstatic inline void jb_jnum(jb_sb *s, double v) {\n    char t[48];\n    if (!isfinite(v)) strcpy(t, \"null\");\n    else if (fabs(v) < 1e15 && v == (double)(long long)v) snprintf(t, sizeof t, \"%lld\", (long long)v);\n    else {\n        for (int p = 1; p <= 17; p++) { snprintf(t, sizeof t, \"%.*g\", p, v); if (strtod(t, NULL) == v) break; }\n        char *e = strchr(t, 'e');\n        if (e && (e[1] == '+' || e[1] == '-')) { char *q = e + 2; while (*q == '0' && q[1]) memmove(q, q + 1, strlen(q)); }\n    }\n    jb_sbput(s, t, strlen(t));\n}\nstatic inline void jb_jstr(jb_sb *s, const char *p) {\n    jb_sbput(s, \"\\\"\", 1);\n    for (; *p; p++) {\n        unsigned char c = (unsigned char)*p; char t[8];\n        if (c == '\"' || c == '\\\\') { t[0] = '\\\\'; t[1] = (char)c; jb_sbput(s, t, 2); }\n        else if (c == '\\n') jb_sbput(s, \"\\\\n\", 2);\n        else if (c == '\\r') jb_sbput(s, \"\\\\r\", 2);\n        else if (c == '\\t') jb_sbput(s, \"\\\\t\", 2);\n        else if (c == '\\b') jb_sbput(s, \"\\\\b\", 2);\n        else if (c == '\\f') jb_sbput(s, \"\\\\f\", 2);\n        else if (c < 0x20) { snprintf(t, sizeof t, \"\\\\u%04x\", c); jb_sbput(s, t, 6); }\n        else jb_sbput(s, p, 1);\n    }\n    jb_sbput(s, \"\\\"\", 1);\n}\nstatic inline void jb_jit(jb_sb *s, jb_it v) {\n    if (v.s == 0) jb_jnum(s, v.d);\n    else if (v.s == 1) jb_jstr(s, v.p);\n    else if (v.s == 2) {   /* \ud589\ub82c: \ud55c \uc904\uc774\uba74 [x, y] \u00b7 \uc5ec\ub7ec \uc904\uc774\uba74 [[\u2026], [\u2026]] */\n        if (v.r > 1) jb_sbput(s, \"[\", 1);\n        for (int i = 0; i < v.r; i++) {\n            if (i) jb_sbput(s, \",\", 1);\n            jb_sbput(s, \"[\", 1);\n            for (int j = 0; j < v.c; j++) { if (j) jb_sbput(s, \",\", 1); jb_jnum(s, v.m[i * v.c + j]); }\n            jb_sbput(s, \"]\", 1);\n        }\n        if (v.r > 1) jb_sbput(s, \"]\", 1);\n    }\n    else { jb_sbput(s, \"[\", 1); for (int i = 0; i < v.l->n; i++) { if (i) jb_sbput(s, \",\", 1); jb_jit(s, v.l->a[i]); } jb_sbput(s, \"]\", 1); }\n}\ntypedef struct { char id[128]; jb_it v; } jb_jsn;\nstatic jb_jsn *jb_js = NULL; static int jb_njs = 0, jb_jcap = 0;\nstatic inline jb_jsn *jb_jfind(const char *id) { for (int i = 0; i < jb_njs; i++) if (!strcmp(jb_js[i].id, id)) return &jb_js[i]; return NULL; }\nstatic inline void jb_setJson(const char *id, jb_it v, int line) {\n    if (!*id) { fprintf(stderr, \"line %d: the JSON id is empty\\n\", line); exit(1); }\n    v = jb_own(v);\n    JB_JL();\n    jb_jsn *j = jb_jfind(id);\n    if (j) jb_ifree(j->v);\n    else {\n        if (jb_njs == jb_jcap) { jb_jcap = jb_jcap ? jb_jcap * 2 : 8; jb_js = realloc(jb_js, sizeof *jb_js * (size_t)jb_jcap); if (!jb_js) exit(1); }\n        j = &jb_js[jb_njs++]; snprintf(j->id, sizeof j->id, \"%s\", id);\n    }\n    j->v = v;\n    JB_JU();\n}\nstatic inline void jb_genJson(const char *path, const char *id, int line) {\n    while (*path == '/') path++;\n    while (path[0] == '.' && path[1] == '/') path += 2;\n    size_t n = strlen(path);\n    if (n < 6 || strcmp(path + n - 5, \".json\") != 0) { fprintf(stderr, \"line %d: the genJson path must end with .json (got \\\"%s\\\")\\n\", line, path); exit(1); }\n    jb_sb s = {0};\n    JB_JL();\n    jb_jsn *j = jb_jfind(id);\n    if (!j) { fprintf(stderr, \"line %d: there is no JSON \\\"%s\\\" (use jaw.setJson first)\\n\", line, id); exit(1); }\n    jb_jit(&s, j->v);\n    JB_JU();\n    char d[1024]; snprintf(d, sizeof d, \"%s\", path);\n    for (char *q = d; *q; q++) if (*q == '/') { *q = 0; jb_mkdir(d); *q = '/'; }   /* \ud3f4\ub354\uac00 \uc5c6\uc73c\uba74 \ub9cc\ub4e6 */\n    FILE *f = fopen(path, \"w\");\n    if (!f) { fprintf(stderr, \"line %d: can't write \\\"%s\\\"\\n\", line, path); exit(1); }\n    fputs(s.b, f); fclose(f); free(s.b);\n}\nstatic inline void jb_jbad(const char *path, int line) { fprintf(stderr, \"line %d: \\\"%s\\\" is not valid JSON (only [ ] numbers strings true false null)\\n\", line, path); exit(1); }\nstatic inline const char *jb_jws(const char *p) { while (*p == ' ' || *p == '\\t' || *p == '\\n' || *p == '\\r') p++; return p; }\nstatic inline void jb_u8put(char **o, unsigned u) {\n    if (u < 0x80) *(*o)++ = (char)u;\n    else if (u < 0x800) { *(*o)++ = (char)(0xC0 | u >> 6); *(*o)++ = (char)(0x80 | (u & 63)); }\n    else if (u < 0x10000) { *(*o)++ = (char)(0xE0 | u >> 12); *(*o)++ = (char)(0x80 | (u >> 6 & 63)); *(*o)++ = (char)(0x80 | (u & 63)); }\n    else { *(*o)++ = (char)(0xF0 | u >> 18); *(*o)++ = (char)(0x80 | (u >> 12 & 63)); *(*o)++ = (char)(0x80 | (u >> 6 & 63)); *(*o)++ = (char)(0x80 | (u & 63)); }\n}\nstatic int jb_hex4(const char *s, unsigned *u) {   /* 16진수 4자리를 다 읽었을 때만 1 */\n    unsigned r = 0;\n    for (int i = 0; i < 4; i++) {\n        char c = s[i]; unsigned d;\n        if (c >= '0' && c <= '9') d = (unsigned)(c - '0');\n        else if (c >= 'a' && c <= 'f') d = (unsigned)(c - 'a' + 10);\n        else if (c >= 'A' && c <= 'F') d = (unsigned)(c - 'A' + 10);\n        else return 0;\n        r = r * 16 + d;\n    }\n    *u = r; return 1;\n}\nstatic inline const char *jb_jval(const char *p, jb_it *v, const char *path, int line) {   /* 값 하나 → v (배열은 compound) */\n    p = jb_jws(p); jb_it z = {0}; *v = z;\n    if (*p == '[') {\n        jb_list *l = calloc(1, sizeof *l); if (!l) exit(1);\n        v->s = 4; v->l = l; p = jb_jws(p + 1);\n        if (*p == ']') return p + 1;\n        for (;;) {\n            jb_it x; p = jb_jval(p, &x, path, line);\n            jb_lgrow(l); l->a[l->n++] = x;\n            p = jb_jws(p);\n            if (*p == ',') { p++; continue; }\n            if (*p == ']') return p + 1;\n            jb_jbad(path, line);\n        }\n    }\n    if (*p == '\"') {\n        const char *q = ++p; size_t n = 0;\n        while (*q && *q != '\"') { if (*q == '\\\\' && q[1]) q++; q++; n++; }\n        if (*q != '\"') jb_jbad(path, line);\n        char *b = malloc(n * 4 + 1), *o = b; if (!b) exit(1);\n        while (*p != '\"') {\n            if (*p != '\\\\') { *o++ = *p++; continue; }\n            p++;\n            switch (*p) {\n                case 'n': *o++ = '\\n'; break; case 't': *o++ = '\\t'; break; case 'r': *o++ = '\\r'; break;\n                case 'b': *o++ = '\\b'; break; case 'f': *o++ = '\\f'; break;\n                case 'u': {\n                    unsigned u = 0; if (!jb_hex4(p + 1, &u)) jb_jbad(path, line); p += 4;\n                    if (u >= 0xD800 && u < 0xDC00 && p[1] == '\\\\' && p[2] == 'u') { unsigned w = 0; if (jb_hex4(p + 3, &w) && w >= 0xDC00 && w < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (w - 0xDC00); p += 6; } }\n                    jb_u8put(&o, u); break;\n                }\n                default: *o++ = *p;\n            }\n            p++;\n        }\n        *o = 0; v->s = 1; v->p = b; return p + 1;\n    }\n    if (!strncmp(p, \"true\", 4)) { v->d = 1; return p + 4; }\n    if (!strncmp(p, \"false\", 5)) return p + 5;\n    if (!strncmp(p, \"null\", 4)) return p + 4;\n    char *e; v->d = strtod(p, &e); if (e == p) jb_jbad(path, line);\n    return e;\n}\nstatic inline void jb_loadJson(jb_list *l, const char *path, int line) {   /* jaw.loadJson: 파일 → compound (맨 바깥이 배열이 아니면 [값]) */\n    while (*path == '/') path++;\n    while (path[0] == '.' && path[1] == '/') path += 2;\n    FILE *f = fopen(path, \"rb\");\n    if (!f) { fprintf(stderr, \"line %d: can't read \\\"%s\\\"\\n\", line, path); exit(1); }\n    jb_sb s = {0}; char buf[4096]; size_t k;\n    while ((k = fread(buf, 1, sizeof buf, f)) > 0) jb_sbput(&s, buf, k);\n    fclose(f); if (!s.b) jb_sbput(&s, \"\", 0);\n    jb_it v; const char *p = jb_jval(s.b, &v, path, line);\n    if (*jb_jws(p)) jb_jbad(path, line);\n    if (v.s == 4) { *l = *v.l; free(v.l); }\n    else { jb_lgrow(l); l->a[l->n++] = v; }\n    free(s.b);\n}".split(
        '\n',
      ),
    );
  o.push('');
  if (used.key) o.push(...JB_KEY_C1, '');
  if (used.dis)
    o.push(
      ...(used.ttf ? ['#define JB_TTF'] : []),
      ...(used.img ? ['#define JB_IMG'] : []),
      ...(used.snd ? ['#define JB_SND'] : []),
      ...(used.key ? ['#define JB_KEYS'] : []),
      JB_DIS_C,
      '',
    );
  if (used.key) o.push(...(used.dis ? JB_KEY_DIS : JB_KEY_TERM), '');
  if (used.sendto)
    o.push(
      `static ${used.thread ? '__thread ' : ''}void (*jb_next_)(void) = NULL;   /* sendto 로 넘어갈 파일 */`,
      `static ${used.thread ? '__thread ' : ''}int jb_tramp_ = 0;`,
      'static void jb_trampoline(void) {   /* sendto 를 이어서 실행 — 바깥 하나만 돌아서 스택이 쌓이지 않음 */',
      '    if (jb_tramp_) return;',
      '    jb_tramp_ = 1;',
      '    while (jb_next_) { void (*f)(void) = jb_next_; jb_next_ = NULL; f(); }',
      '    jb_tramp_ = 0;',
      '}',
      '',
    );
  if (used.runbg)
    o.push(
      '/* run 이 여럿인 파일: run 마다 스레드 — 프로그램은 모든 run 이 끝나야 종료 */',
      'typedef struct { int n; void *p; } jb_rbox;',
      'static pthread_mutex_t jb_rm = PTHREAD_MUTEX_INITIALIZER;',
      'static pthread_cond_t jb_rc = PTHREAD_COND_INITIALIZER;',
      'static int jb_nruns = 0;',
      'static jb_rbox *jb_rbox_new(void *p, int n) { jb_rbox *b = malloc(sizeof *b); if (!b) exit(1); b->n = n; b->p = p; return b; }',
      'typedef struct { void *(*fn)(void *); void *arg; jb_rbox *bx; } jb_runw;',
      'static void *jb_runthunk(void *q) {',
      '    jb_runw w = *(jb_runw *)q; free(q);',
      `    w.fn(w.arg);${used.sendto ? ' jb_trampoline();' : ''}`,
      '    pthread_mutex_lock(&jb_rm);',
      '    if (w.bx && --w.bx->n == 0) { free(w.bx->p); free(w.bx); }',
      '    jb_nruns--; pthread_cond_broadcast(&jb_rc);',
      '    pthread_mutex_unlock(&jb_rm);',
      '    return NULL;',
      '}',
      'static void jb_runbg(void *(*fn)(void *), void *arg, jb_rbox *bx) {',
      '    jb_runw *w = malloc(sizeof *w); if (!w) exit(1); w->fn = fn; w->arg = arg; w->bx = bx;',
      '    pthread_mutex_lock(&jb_rm); jb_nruns++; pthread_mutex_unlock(&jb_rm);',
      '    pthread_t t; pthread_create(&t, NULL, jb_runthunk, w); pthread_detach(t);',
      '}',
      'static void jb_waitruns(void) { pthread_mutex_lock(&jb_rm); while (jb_nruns > 0) pthread_cond_wait(&jb_rc, &jb_rm); pthread_mutex_unlock(&jb_rm); }',
      '',
    );
  if (globalsL.length) o.push(...globalsL, '');
  o.push(...structL);
  if (pvL.length) o.push(...pvL);
  if (protoL.length) o.push(...protoL, '');
  if (taskProto.length) o.push(...taskProto, '');
  if (used.setup)
    o.push(
      `static void (*const jb_tasks[])(void) = { ${[...prog.tasks.keys()].map(tname).join(', ')} };`,
      '#define JB_MAX_SETUP 64',
      'typedef struct { pthread_t t; int task, done; } jb_bgt;',
      'static jb_bgt *jb_bg[JB_MAX_SETUP];',
      'static int jb_bg_n = 0;   /* 아직 끝나지 않은 setup 만 셈 */',
      'static pthread_mutex_t jb_bg_m = PTHREAD_MUTEX_INITIALIZER;',
      'static void *jb_thunk(void *a) {',
      '    jb_bgt *b = a; jb_tasks[b->task]();',
      '    pthread_mutex_lock(&jb_bg_m); b->done = 1; pthread_mutex_unlock(&jb_bg_m);   /* 끝남 — 다음 setup 때 jb_bg 에서 뺌 */',
      '    return NULL;',
      '}',
      'static void jb_setup(int i) {',
      '    pthread_mutex_lock(&jb_bg_m);',
      '    for (int k = 0; k < jb_bg_n; k++) if (jb_bg[k]->done) { pthread_join(jb_bg[k]->t, NULL); free(jb_bg[k]); jb_bg[k--] = jb_bg[--jb_bg_n]; }   /* 끝난 setup 빼기 */',
      '    if (jb_bg_n >= JB_MAX_SETUP) { fprintf(stderr, "setup: too many\\n"); exit(1); }',
      '    jb_bgt *b = calloc(1, sizeof *b); if (!b) exit(1);',
      '    b->task = i;',
      '    if (pthread_create(&b->t, NULL, jb_thunk, b) != 0) { fprintf(stderr, "setup: cannot start\\n"); exit(1); }',
      '    jb_bg[jb_bg_n++] = b;',
      '    pthread_mutex_unlock(&jb_bg_m);',
      '}',
      'static void jb_join_all(void) {   /* 남은 setup 을 모두 기다리고 jb_bg 에서 뺌 */',
      '    for (;;) {',
      '        pthread_mutex_lock(&jb_bg_m);',
      '        if (jb_bg_n == 0) { pthread_mutex_unlock(&jb_bg_m); break; }',
      '        jb_bgt *b = jb_bg[--jb_bg_n];',
      '        pthread_mutex_unlock(&jb_bg_m);',
      '        pthread_join(b->t, NULL); free(b);',
      '    }',
      '}',
      '',
    );
  // 끝날 때: run 을 먼저 기다린 뒤 setup 을 기다림 (서로 새로 띄울 수 있으니 둘 다 0 이 될 때까지)
  const finishL =
    used.setup && used.runbg
      ? [
          '    for (;;) {',
          '        jb_waitruns(); jb_join_all();',
          '        pthread_mutex_lock(&jb_rm); int r = jb_nruns; pthread_mutex_unlock(&jb_rm);',
          '        pthread_mutex_lock(&jb_bg_m); int b = jb_bg_n; pthread_mutex_unlock(&jb_bg_m);',
          '        if (!r && !b) break;',
          '    }',
        ]
      : used.runbg
        ? ['    jb_waitruns();']
        : used.setup
          ? ['    jb_join_all();']
          : [];
  if (funcL.length) o.push(...funcL);
  o.push(...taskL);
  const boundOnly = [...prog.tasks]
    .filter(([p, m]) => (m.bound || m.sceneBound) && p !== prog.mainPath)
    .map(([p]) => `    (void)${tname(p)};   /* 귀속된 파일 — 오브젝트 · 장면이 생길 때 따로 실행 */`);
  if (used.dis) {
    // 프로그램은 다른 스레드, 화면은 main 스레드
    o.push('static void jb_prog(void) {', `    ${tname(prog.mainPath)}();`, ...finishL, '}', '');
    o.push(
      'int main(void) {',
      ...(used.rand ? ['    srand((unsigned)time(NULL));'] : []),
      ...boundOnly,
      `    jb_title = ${cstr(prog.proj.name || 'Jawbreaker')};`,
      '    jb_dis_init();',
      ...initCalls,
      '    jb_dis_run(jb_prog);',
      '    return 0;',
      '}',
      '',
    );
  } else
    o.push(
      'int main(void) {',
      ...(used.rand ? ['    srand((unsigned)time(NULL));'] : []),
      ...boundOnly,
      ...initCalls,
      `    ${tname(prog.mainPath)}();`,
      ...finishL,
      '    return 0;',
      '}',
      '',
    );
  return o.join('\n');
}

/*CORE-END*/

