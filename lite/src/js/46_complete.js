const AC_I = (label, kind, detail, insert, doc, extra) =>
  Object.assign({ label, kind, detail: detail || '', insert: insert == null ? label : insert, doc: doc || '' }, extra);

const STMT_SNIPS = [
  ['if', 'if [$0]{\n    \n}', '조건문'],
  ['else', 'else{\n    $0\n}', '그 밖의 경우'],
  ['else if', 'else if [$0]{\n    \n}', '다른 조건'],
  ['loop', 'loop [$0]{\n    \n}', '조건이 참인 동안 반복'],
  ['loop{}', 'loop{\n    $0\n}', '무한 반복 (break 로 탈출)'],
  ['loop for', 'loop [for ($0)]{\n    \n}', '정해진 횟수만큼 반복'],
  ['try', 'try {\n    $0\n} catch (e) {\n    \n}', '오류를 잡아 계속하기'],
  ['catch', 'catch (e) {\n    $0\n}', '오류가 났을 때'],
  ['var', 'var $0', '변수 선언', 1],
];
const TOP_SNIPS = {
  jb: [
    ['Use', 'Use $0', '라이브러리 사용', 1],
    ['Use jawbreaker', 'Use jawbreaker call ${jaw};', '기본 라이브러리'],
    ['Use Zerver', 'Use Zerver call ${zer};', '네트워크 · 서버 · 웹 API'],
    ['Use DisPlayer', 'Use DisPlayer call ${dis};', '디스플레이 라이브러리'],
    ['Use colliders', 'Use colliders call ${col};', 'DisPlayer 하위 · 속도'],
    ['Use Canvas', 'Use Canvas call ${can};', 'DisPlayer 하위 · 입력'],
    ['Use Magellan', 'Use Magellan call ${mag};', 'DisPlayer 하위 · 이미지'],
    ['var', 'var $0', '파일 변수', 1],
    ['var public', 'var public $0', '프로젝트 전체 공유 변수', 1],
    ['run', 'run{\n    $0\n}', '실행 블록'],
    ['Type', 'Type $0{\n    var \n}', '사용자 정의 타입 (필드 묶음)'],
  ],
  jbl: [
    ['Lib', 'Lib id $0;', '라이브러리 헤더'],
    ['Use', 'Use $0', '라이브러리 사용', 1],
    ['Use jawbreaker', 'Use jawbreaker call ${jaw};', '기본 라이브러리'],
    ['Use Zerver', 'Use Zerver call ${zer};', '네트워크 · 서버 · 웹 API'],
    ['var', 'var $0', '라이브러리 변수', 1],
    ['var public', 'var public $0', '프로젝트 전체 공유 변수', 1],
    ['func', 'func $0(){\n    \n}', '함수 정의'],
    ['Type', 'Type $0{\n    var \n}', '사용자 정의 타입 (필드 묶음)'],
  ],
};
const snipItem = s => AC_I(s[0], 'snippet', s[2], s[1], '', { retrigger: !!s[3] });

// 주석·문자열을 지운 텍스트 (기호 추출용)
function acStrip(t) {
  return t.replace(/\/\/[^\n]*|\/\*[\s\S]*?(?:\*\/|$)|"(?:[^"\\\n]|\\.)*"?/g, m =>
    m[0] === '"' ? '""' : m.replace(/[^\n]/g, ' '),
  );
}
const AC_SYMS = new Map(); // 파일마다 글자가 같으면 다시 읽지 않음
function acSyms(path) {
  const raw = isImg(path) ? '' : path === active ? ta.value : files[path] || '';
  const c = AC_SYMS.get(path);
  if (c && c.raw === raw) return c.o;
  const o = acSymsOf(raw);
  AC_SYMS.set(path, { raw, o });
  return o;
}
function acCanonLib(id) {
  // (0.9.10) 대소문자만 틀린 기본 라이브러리 (use objector) 도 별칭. 목록 — 실행은 검사가 고치라고 알려 줌 (Dev. 와 같음)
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
  ].find(x => x.toLowerCase() === id.toLowerCase());
  return bi || id;
}
function acSymsOf(raw) {
  const t = acStrip(raw);
  const o = { uses: [], vars: [], funcs: [], runs: [], types: [], lib: null, parent: null };
  for (const m of t.matchAll(new RegExp(`\\bType\\s+(${AC_ID})\\s*\\{`, 'gu'))) o.types.push(m[1]); // (0.10.1) 사용자 정의 타입 — 프로젝트 전체
  for (const m of t.matchAll(new RegExp(`\\b[Uu]se\\s+(${AC_ID})\\s+call\\s+(${AC_ID})`, 'gu')))
    o.uses.push({ lib: acCanonLib(m[1]), alias: m[2] });
  for (const m of t.matchAll(
    new RegExp(
      `\\bvar\\s+(public\\s+)?(int|float|string|bit|list|compound|matrix\\s*\\[[^\\]]*\\]|\\p{Lu}[\\p{L}\\p{N}_]*)\\s+call\\s+(${AC_ID})`,
      'gu',
    ),
  ))
    o.vars.push({ name: m[3], ty: m[2], pub: !!m[1] });
  for (const m of t.matchAll(new RegExp(`\\bfunc\\s+(?:(int|float|string|bit)\\s+)?(${AC_ID})\\s*\\(([^)]*)\\)`, 'gu')))
    o.funcs.push({
      name: m[2],
      ret: m[1] || null,
      params: m[3]
        .split(',')
        .map(x => x.trim())
        .filter(Boolean)
        .map(x => {
          const [ty, n] = x.split(/\s+/);
          return { ty, name: n || '' };
        }),
    });
  for (const m of t.matchAll(/\brun\b([^{};]*)\{/g))
    if (/\bloadedAtStart\b/.test(m[1])) {
      const n = new RegExp(`\\bcall\\s+(${AC_ID})`, 'u').exec(m[1]);
      if (n) o.runs.push(n[1]);
    } // run call 이름 loadedAtStart — 어느 파일에서나 이름();
  const h = new RegExp(`\\bLib\\s+id\\s+(${AC_ID})(?:\\s+parent\\s+(${AC_ID}))?`, 'u').exec(t);
  if (h) {
    o.lib = h[1];
    o.parent = h[2] || null;
  }
  return o;
}
// run{ } 안의 dis.BelongObj("id") → 파일마다 귀속된 오브젝트 id
function acBelongs() {
  const ids = new Map();
  for (const f of Object.keys(files)) {
    if (!f.endsWith('.jb')) continue;
    const t = (f === active ? ta.value : files[f]).replace(/\/\/[^\n]*|\/\*[\s\S]*?(?:\*\/|$)/g, '');
    for (const m of t.matchAll(/\.BelongObj\s*\(\s*"([^"<>]+)"\s*\)/g)) {
      if (!ids.has(f)) ids.set(f, new Set());
      ids.get(f).add(m[1]);
    }
  }
  return { ids };
}
function acLibIndex() {
  const m = new Map();
  for (const f of Object.keys(files))
    if (/^lib\/.+\.jbl$/.test(f)) {
      const sy = acSyms(f),
        id = sy.lib || baseOf(f).replace(/\.jbl$/, '');
      if (!m.has(id)) m.set(id, { path: f, sy });
    }
  return m;
}
function acChain(id, idx) {
  const out = [],
    seen = new Set();
  for (let x = id; x && !seen.has(x) && idx.has(x); x = idx.get(x).sy.parent) {
    seen.add(x);
    out.push(Object.assign({ id: x }, idx.get(x)));
  }
  return out;
}
// 커서 앞까지 훑어서: 블록 깊이, 문자열 안인지, 주석 안인지
function acScan(v, pos) {
  let i = 0,
    depth = 0,
    inStr = false,
    strStart = 0,
    lc = false,
    bc = false;
  while (i < pos) {
    const c = v[i];
    if (lc) {
      if (c === '\n') lc = false;
      i++;
      continue;
    }
    if (bc) {
      if (c === '*' && v[i + 1] === '/') {
        bc = false;
        i += 2;
        continue;
      }
      i++;
      continue;
    }
    if (inStr) {
      if (c === '\\') {
        i += 2;
        continue;
      }
      if (c === '"' || c === '\n') inStr = false;
      i++;
      continue;
    }
    if (c === '/' && v[i + 1] === '/') {
      lc = true;
      i += 2;
      continue;
    }
    if (c === '/' && v[i + 1] === '*') {
      bc = true;
      i += 2;
      continue;
    }
    if (c === '"') {
      inStr = true;
      strStart = i;
      i++;
      continue;
    }
    if (c === '{') depth++;
    else if (c === '}') depth = Math.max(0, depth - 1);
    i++;
  }
  return { depth, inStr: inStr && i <= pos, strStart, comment: lc || bc };
}
// 문자열 안에서 닫히지 않은 %… 의 위치 (없으면 -1)
function acPctOpen(sb) {
  for (let i = 0; i < sb.length;) {
    if (sb[i] !== '%') {
      i++;
      continue;
    }
    if (sb[i + 1] === '%') {
      i += 2;
      continue;
    }
    const m = INTRE.exec(sb.slice(i));
    if (m) {
      i += m[0].length;
      continue;
    }
    if (new RegExp(`^%(?:${AC_ID}(?:\\.(?:${AC_ID})?)?)?$`, 'u').test(sb.slice(i))) return i;
    i++;
  }
  return -1;
}
const OBJ_AC = [
  ['Position', 'matrix[1, 2]', '위치 [x, y]'],
  ['Scale', 'matrix[1, 2]', '크기 [가로, 세로]'],
  ['Color', 'string', '색 (헥스)'],
  ['Text', 'string', '표시하는 글자 (setText 로 만든 오브젝트)'],
  ['Xpos', 'float', 'x 좌표 (Position[1, 1])'],
  ['Ypos', 'float', 'y 좌표 (Position[1, 2])'],
  ['Xscale', 'float', '가로 크기 (Scale[1, 1])'],
  ['Yscale', 'float', '세로 크기 (Scale[1, 2])'],
  ['Velocity', 'matrix[1, 2]', '속도 [x, y] (px/초)'],
  ['Xvel', 'float', 'x 속도 (Velocity[1, 1])'],
  ['Yvel', 'float', 'y 속도 (Velocity[1, 2])'],
  ['IsTrigged', 'bit', '트리거에 닿았으면 1 (col.setTrigger)'],
  ['TriggedId', 'string', '트리거에 닿은 오브젝트 id (읽기 전용)'],
  ['isCollided', 'bit', '콜라이더가 다른 콜라이더와 부딪혔으면 1 (읽기 전용)'],
  ['collidedObj', 'string', '마지막으로 부딪힌 콜라이더 id (읽기 전용)'],
];
function acCall(name, ptys, after, special) {
  if (after.startsWith('(')) return name;
  const semi = after.trim() === '' ? ';' : '';
  if (special) return name + special + semi;
  if (!ptys.length) return name + '()' + semi + '$0';
  if (ptys.length === 1 && ptys[0] === 'string') return name + '("$0")' + semi;
  return name + '($0)' + semi;
}
// ---- 자동완성: 괄호 안에 값이 필요한 명령은 모두 예문으로 넣음 (내장 · 사용자 라이브러리 · 함수 모두) ----
// 설명 "(…)" 의 각 자리 + 이미 있던 기본값으로 예문을 만들고, 첫 값은 선택된 채로 (바로 덮어씀)
function acSplit(t) {
  // 맨 바깥 쉼표로 나눔 ("" · [] · () 안은 그대로)
  const out = [];
  let d = 0,
    q = false,
    cur = '';
  for (const ch of t) {
    if (q) {
      cur += ch;
      if (ch === '"') q = false;
      continue;
    }
    if (ch === '"') {
      q = true;
      cur += ch;
      continue;
    }
    if ('([{'.includes(ch)) d++;
    else if (')]}'.includes(ch)) d--;
    if (ch === ',' && d === 0) {
      out.push(cur.trim());
      cur = '';
      continue;
    }
    cur += ch;
  }
  if (cur.trim() || out.length) out.push(cur.trim());
  return out;
}
function acParen(t, i) {
  // t[i] === '(' → 짝 ')' 의 위치
  let d = 0,
    q = false;
  for (let k = i; k < t.length; k++) {
    const ch = t[k];
    if (q) {
      if (ch === '"') q = false;
      continue;
    }
    if (ch === '"') {
      q = true;
      continue;
    }
    if (ch === '(') d++;
    else if (ch === ')' && --d === 0) return k;
  }
  return -1;
}
const acOk = v =>
  !!v && !/^"#?"$/.test(v.trim()) && !/""|\[\s*\]|\[\s*,|,\s*\]|,\s*,|…|\.\.\./.test(v) && !/^\s*$/.test(v);
function acGuess(d) {
  // 설명 한 자리 → 예시 값
  let t = (d || '').trim();
  if (/^"[^"]+"$/.test(t)) return t === '"키"' ? '"space"' : t;
  if (/^\[.*\]$/.test(t)) {
    if (/^\[\s*"/.test(t)) {
      const m = /"[^"]+"/.exec(t);
      return m ? '[' + m[0] + ']' : '[""]';
    }
    if (/가로|세로|크기|\bw\b|\bh\b/.test(t)) return '[32, 32]';
    if (/왼쪽|위|left|up/.test(t)) return '[true, true]';
    return '[0, 0]';
  }
  if (/^(true|false|-?\d+(\.\d+)?)$/.test(t)) return t;
  let ty = '',
    nm = t;
  {
    const m = /^(int|float|string|bit|matrix|list|compound|color|mat12)\s+(.+)$/.exec(t);
    if (m) {
      ty = m[1];
      nm = m[2].trim();
    }
  }
  if (/\bms\b|밀리초/.test(nm)) return '500';
  if (/0\s*~\s*255/.test(nm)) return '255';
  if (/프레임/.test(nm)) return '1';
  if (/횟수|count/.test(nm)) return '3';
  if (/배율|배속|zoom|speed/i.test(nm)) return '1.0';
  if (ty === 'color' || /^색$|헥스|색깔|color/i.test(nm)) return '"#ffffff"';
  if (ty === 'bit' || /^(bit|hold|중력|테두리|bool)$/i.test(nm)) return 'true';
  if (/탄성/.test(nm)) return '0.5';
  if (ty === 'mat12' || /^\[?x, ?y\]?$/.test(nm)) return '[0, 0]';
  if (ty === 'string') {
    if (/경로/.test(nm)) return '"파일.jb"';
    if (/^키$|key/i.test(nm)) return '"space"';
    return '"' + nm.replace(/"/g, '') + '"';
  }
  if (/^키$/.test(nm)) return '"space"';
  if (ty === 'float') return '1.0';
  if (ty === 'int') return '0';
  if (ty === 'matrix') return '[0, 0]';
  if (ty === 'list' || ty === 'compound') return '[1, 2]';
  if (nm === 'sep') return '","';
  if (/^(s|t|문자열|값|text|old|new)$/.test(nm))
    return '"' + ({ s: 'Hello', t: 'l', old: 'l', new: 'L' }[nm] || 'Hello') + '"';
  if (/^(x|a|b|n|i|from|f|int|float)$|간격|번호|시작|끝|각도|레이어|투명도|크기/.test(nm))
    return /끝/.test(nm) ? '-1' : /f$|float/.test(nm) ? '1.0' : '0';
  if (/id|이름|장면|스피커|소리|텍스쳐|오브젝트|태그/.test(nm)) return '"' + nm + '"';
  return '0';
}
function acGroups(t) {
  // 맨 바깥 ( … ) 묶음들의 [시작, 끝]
  const out = [];
  let q = false;
  for (let k = 0; k < t.length; k++) {
    const ch = t[k];
    if (q) {
      if (ch === '"') q = false;
      continue;
    }
    if (ch === '"') {
      q = true;
      continue;
    }
    if (ch === '(') {
      const e = acParen(t, k);
      if (e < 0) break;
      out.push([k, e]);
      k = e;
    }
  }
  return out;
}
function acEx(it) {
  if (!it || (it.kind !== 'func' && it.kind !== 'builtin')) return it;
  const ins = it.insert,
    L = it.label,
    det = (it.detail || '').split(' → ')[0];
  if (typeof ins !== 'string' || ins.includes('${') || !ins.startsWith(L + '(') || !det.startsWith('(')) return it;
  const GI = acGroups(ins),
    GD = acGroups(det);
  if (!GI.length || !GD.length) return it;
  const n = GI.length === GD.length ? GI.length : 1; // as ("…") · to ("…") 처럼 괄호가 여러 개면 각각
  let out = '',
    last = 0,
    first = true,
    any = false;
  for (let g = 0; g < n; g++) {
    const [is, ie] = GI[g],
      [ds, de] = GD[g];
    const D = acSplit(det.slice(ds + 1, de));
    out += ins.slice(last, is + 1);
    last = ie;
    if (!D.length) {
      out += ins.slice(is + 1, ie).replace(/\$0/g, '');
      continue;
    }
    const Sraw = ins.slice(is + 1, ie).replace(/\$0/g, '');
    const S = Sraw.trim() && Sraw.trim() !== '""' ? acSplit(Sraw) : [];
    const vals = D.map((d, i) => {
      const sv = S.length === D.length ? S[i] : '';
      if (acOk(sv)) return sv;
      if (sv && sv.includes('""')) {
        const qs = d.match(/"[^"]+"/g) || [];
        if (qs.length) {
          let k = 0;
          const r = sv.replace(/""/g, () => qs[Math.min(k++, qs.length - 1)]);
          if (acOk(r)) return r;
        }
      }
      return acGuess(d);
    });
    if (first) {
      const v0 = vals[0];
      vals[0] = /^"[^"]*"$/.test(v0) ? '"${' + v0.slice(1, -1) + '}"' : '${' + v0 + '}';
      first = false;
    }
    out += vals.join(', ');
    any = true;
  }
  if (!any) return it;
  out += ins.slice(last).replace('$0', '');
  return Object.assign({}, it, { insert: out });
}
const acUserTypes = () => [
  ...new Set(
    Object.keys(files)
      .filter(f => /\.jbl?$/.test(f))
      .flatMap(f => acSyms(f).types),
  ),
]; // (0.10.1) 프로젝트의 Type 이름
const acTypes = (retrigger, noMat) => [
  ...acUserTypes().map(t => AC_I(t, 'type', 'Type', t + ' ', '', { retrigger })),
  ...['int', 'float', 'string', 'bit'].map(t => AC_I(t, 'type', TYPE_DOC[t], t + ' ', '', { retrigger })),
  ...(noMat
    ? []
    : [
        AC_I('matrix', 'type', '[행, 열]', 'matrix[${1}, 2] ', TYPE_DOC.matrix),
        AC_I('list', 'type', '[번호]', 'list ', TYPE_DOC.list),
        AC_I('compound', 'type', '[번호]', 'compound ', TYPE_DOC.compound),
      ]),
];
const JAW_VDOC = {
  Lang: 'jawbreaker · 게임을 켠 사람의 언어 (ko · en · ja · zh-CN · zh-TW · 그 밖은 fr · de …)',
  nowUtc: 'jawbreaker · 지금 쓰는 시차 (시간 · 처음은 이 컴퓨터의 시간대 · jaw.timeSetUtc 로 바꿈)',
  inputText: 'jawbreaker · 입력 중인 글자 (jaw.textInput(1) 뒤 · 조합 중인 글자 포함)',
  inputDone: 'jawbreaker · Enter 를 눌렀으면 1 (jaw.setInput 으로 다시 받음)',
  nowYear: 'jawbreaker · 지금 연도 (2026 꼴)',
  nowMonth: 'jawbreaker · 지금 월 (1 ~ 12)',
  nowDate: 'jawbreaker · 오늘 날짜 (1 ~ 31)',
  nowDay: 'jawbreaker · 요일 (0 일 · 1 월 … 6 토)',
  nowHour: 'jawbreaker · 지금 시 (0 ~ 23)',
  nowMinute: 'jawbreaker · 지금 분 (0 ~ 59)',
  nowSecond: 'jawbreaker · 지금 초 (0 ~ 59)',
  nowMilli: 'jawbreaker · 지금 밀리초 (0 ~ 999)',
  nowTime: 'jawbreaker · 1970-01-01 UTC 부터의 초 (소수 = 밀리초)',
};
// 수학 함수 — 식 안에서 쓰므로 ; 없이 넣음
const acMath = () => [
  ...Object.keys(MATH).map(n =>
    AC_I(n, 'func', MATH[n].n === 0 ? '()' : MATH[n].n === 2 ? '(a, b)' : '(x)', n + '($0)', MATH[n].d),
  ),
  ...Object.keys(STRF).map(n => AC_I(n, 'func', STRF[n].sig + ' → ' + STRF[n].r, n + '($0)', STRF[n].d)),
];
function acJawItems(ext, after) {
  return [
    ...acMath(),
    ...[...JAW_VARS].map(([n, t]) => AC_I(n, 'var', t, n, JAW_VDOC[n])),
    AC_I(
      'isKeyInput',
      'func',
      '("키") → bit',
      'isKeyInput("$0")',
      'jawbreaker · 그 키를 누르고 있으면 1 ("a", "space", "up" …)',
    ),
    AC_I(
      'fileExists',
      'func',
      '("경로") → bit',
      'fileExists("$0")',
      'jawbreaker · 프로젝트에 그 파일(폴더)이 있으면 1',
    ),
    ...Object.keys(BUILTINS)
      .filter(n => ext === 'jb' || (n !== 'sendto' && n !== 'setup'))
      .map(n =>
        AC_I(
          n,
          'builtin',
          (JAW_DOC[n] || ['()'])[0],
          acCall(n, BUILTINS[n].params, after),
          'jawbreaker · ' + (JAW_DOC[n] || ['', n])[1],
          { retrigger: n === 'sendto' || n === 'setup' },
        ),
      ),
  ];
}
// 명령어 표 (params) 로 자동완성 항목 — only 가 있으면 그 이름만 · 'obj.' · 'cam.' 은 빼고 (keyword 로)
function acSpec(F, after, from, only) {
  const P = {
    string: '"…"',
    int: 'int',
    float: 'f',
    bit: 'bit',
    color: '"#색"',
    mat12: '[x, y]',
    mat13: '[x, y, z]',
    any: '값',
    json: '[…]',
    list: 'list',
    compound: 'compound',
  };
  return Object.keys(F)
    .filter(n => !n.includes('.') && (!only || only.includes(n)))
    .map(n =>
      AC_I(n, 'func', '(' + F[n].params.map(t => P[t] || t).join(', ') + ')', acCall(n, F[n].params, after), from),
    );
}
