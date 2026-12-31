/* ---------- runtime ---------- */
function fmtFloat(x) {
  if (!isFinite(x)) return isNaN(x) ? 'nan' : x < 0 ? '-inf' : 'inf';
  if (x === 0) return Object.is(x, -0) ? '-0' : '0';
  const [m, ex] = x.toExponential(5).split('e');
  const X = parseInt(ex, 10);
  const strip = s => (s.includes('.') ? s.replace(/0+$/, '').replace(/\.$/, '') : s);
  if (X < -4 || X >= 6) {
    const a = Math.abs(X);
    return strip(m) + 'e' + (X < 0 ? '-' : '+') + (a < 10 ? '0' + a : a);
  }
  return strip(x.toFixed(5 - X));
}
function fmtMat(m) {
  const rows = [];
  for (let i = 0; i < m.r; i++)
    rows.push(
      m.d
        .slice(i * m.c, (i + 1) * m.c)
        .map(fmtFloat)
        .join(', '),
    );
  return '[' + rows.join(' | ') + ']';
}
// 리스트 항목(any): 숫자 또는 문자열 — 정수면 정수로, 아니면 float 처럼 보여줌
// compound 항목은 행렬 · 리스트 · compound 일 수도 있음 (리스트 안의 문자열은 "따옴표")
const fmtItem = v => (typeof v === 'string' ? '"' + v + '"' : fmtAny(v));
const fmtRec = v => {
  const R = RECS.get(v.rec);
  return R.name + '{' + R.f.map((f, i) => f.name + ': ' + fmtItem(v.items[i])).join(', ') + '}';
}; // (0.10.1) Monster{name: "slime", hp: 30}
const fmtAny = v =>
  isFnV(v)
    ? fmtFn(v)
    : typeof v === 'string'
      ? v
      : isData(v)
        ? dataHex(v)
        : typeof v === 'object'
          ? v.d
            ? fmtMat(v)
            : v.rec
              ? fmtRec(v)
              : '[' + v.items.map(fmtItem).join(', ') + ']'
          : Number.isInteger(v) && Math.abs(v) < 1e15
            ? String(v)
            : fmtFloat(v);
const fmtList = fmtAny;
const fmtVal = (v, ty) =>
  isFnV(v)
    ? fmtFn(v)
    : isData(v)
      ? dataHex(v)
      : ty === 'string'
        ? v
        : ty === 'float'
          ? fmtFloat(v)
          : ty === 'matrix'
            ? fmtMat(v)
            : ty === 'any' || isL(ty) || isRec(ty)
              ? fmtAny(v)
              : String(v);
// 값 복사 (compound 는 안쪽까지) · 비교 (안쪽까지)
const deepCopy = v =>
  typeof v !== 'object' || v.fnv
    ? v
    : isData(v)
      ? toData(v)
      : v.d
        ? matCopy(v)
        : v.rec
          ? { items: v.items.map(deepCopy), rec: v.rec }
          : v.comp
            ? { items: v.items.map(deepCopy), comp: true }
            : { items: v.items.slice() };
function deepEq(a, b) {
  if (a === b) return true;
  if (typeof a !== 'object' || typeof b !== 'object') return false;
  if (isFnV(a) || isFnV(b)) return false; // (0.10.1) 함수 값: 같은 함수 · 같은 자리 = 같은 값 (===)
  if (a.d) {
    if (!b.d || a.r !== b.r || a.c !== b.c) return false;
    for (let i = 0; i < a.d.length; i++) if (a.d[i] !== b.d[i]) return false;
    return true;
  }
  if (!b.items || !a.comp !== !b.comp || (a.rec || null) !== (b.rec || null) || a.items.length !== b.items.length)
    return false;
  for (let i = 0; i < a.items.length; i++) if (!deepEq(a.items[i], b.items[i])) return false;
  return true;
}
// compound["이름"]: 항목 중 [이름, 값] 짝 (첫 칸이 그 글자인 목록) — 서버가 보낸 { } 는 이 꼴로 옴 (C 의 keyOf 와 같음)
const keyOf = (L, k) => {
  for (const it of L.items)
    if (it && typeof it === 'object' && it.items && it.items.length >= 2 && it.items[0] === k) return it;
  return null;
};
// 받은 JSON 의 { } → [["이름", 값], …] (peer.c 의 objPairs 와 같음)
const objPairs = x =>
  Array.isArray(x)
    ? x.map(objPairs)
    : x && typeof x === 'object'
      ? Object.entries(x).map(([k, v]) => [k, objPairs(v)])
      : x;
const kindTxt = v =>
  isFnV(v)
    ? fmtFn(v)
    : typeof v === 'string'
      ? `"${v}"`
      : isData(v)
        ? 'data'
        : typeof v !== 'object'
          ? fmtAny(v)
          : v.d
            ? dimsTxt([v.r, v.c])
            : v.rec
              ? v.rec
              : v.comp
                ? 'compound'
                : '리스트';
// ---- (0.10.1) 사용자 정의 타입: RECS = 이름 → {name, file, line, f:[{name, ty, dims, def, dv}]} · 값 = {items:[필드 (선언한 차례)], rec:이름} — 실행기 value.c 의 rec_* 와 같음 ----
let RECS = new Map();
const isRec = t => typeof t === 'string' && RECS.has(t);
// ---- (0.10.1) 함수 형식 = 글자 "func(int, matrix[1, 2], Vec) float" (같은 서명 = 같은 글자) · 함수 값 = {fnv:1, def, mod, env, sig} (def · env 마다 하나 → === 로 비교) — 실행기 value.c 의 fn_sig · fn_ref 와 같음 ----
const isFn = t => typeof t === 'string' && t.startsWith('func(');
const FN_SIGS = new Map();
function fnSig(t) {
  // 글자 → {pt:[형식], pd:[크기], ret, rd}
  let S = FN_SIGS.get(t);
  if (S) return S;
  let i = 0;
  const one = () => {
    while (t[i] === ' ') i++;
    let w = '';
    while (i < t.length && /[\w\u0080-\uffff]/.test(t[i])) w += t[i++];
    if (w === 'func' && t[i] === '(') {
      i++;
      const pt = [],
        pd = [];
      while (t[i] === ' ') i++;
      if (t[i] !== ')')
        for (;;) {
          const x = one();
          pt.push(x.t);
          pd.push(x.d);
          while (t[i] === ' ') i++;
          if (t[i] === ',') {
            i++;
            continue;
          }
          break;
        }
      if (t[i] === ')') i++;
      while (t[i] === ' ') i++;
      let ret = null,
        rd = null;
      if (i < t.length && t[i] !== ',' && t[i] !== ')') {
        const x = one();
        ret = x.t;
        rd = x.d;
      }
      const txt =
        'func(' +
        pt.map((q, k) => (q === 'matrix' ? `matrix[${pd[k][0]}, ${pd[k][1]}]` : q)).join(', ') +
        ')' +
        (ret ? ' ' + (ret === 'matrix' ? `matrix[${rd[0]}, ${rd[1]}]` : ret) : '');
      return { t: txt, d: null, sig: { pt, pd, ret, rd } };
    }
    if (w === 'matrix' && t[i] === '[') {
      const m = /^\[(\d+), *(\d+)\]/.exec(t.slice(i));
      i += m[0].length;
      return { t: 'matrix', d: [+m[1], +m[2]] };
    }
    return { t: w, d: null };
  };
  S = one().sig;
  FN_SIGS.set(t, S);
  return S;
}
const fnNames = t => {
  const out = [];
  const S = fnSig(t);
  for (const q of [...S.pt, S.ret])
    if (q) {
      if (isFn(q)) out.push(...fnNames(q));
      else out.push(q);
    }
  return out;
}; // 서명 안의 형식 이름 (검사용)
const defSig = d =>
  'func(' +
  d.params.map(q => (q.ty === 'matrix' ? `matrix[${q.dims[0]}, ${q.dims[1]}]` : q.ty)).join(', ') +
  ')' +
  (d.retTy ? ' ' + (d.retTy === 'matrix' ? `matrix[${d.retDims[0]}, ${d.retDims[1]}]` : d.retTy) : '');
const tyHasFn = t => {
  if (isFn(t)) return true;
  if (!isRec(t)) return false;
  return RECS.get(t).f.some(f => f.ty !== t && tyHasFn(f.ty));
};
const FN_REFS = new Map(); // def → Map(env → 값)
function fnRef(def, mod, lib, env, sig, obj) {
  // lib: 라이브러리 함수 (그 라이브러리 변수 위에서 돎) · env: .jb 함수를 만든 자리의 파일 (오브젝트) 변수 (null = 아직 안 정함 → 부르는 자리) · obj: 오브젝트의 메서드 (hero.heal) 의 오브젝트 id
  let m = FN_REFS.get(def);
  if (!m) FN_REFS.set(def, (m = new Map()));
  const key = obj ? '@' + obj : env;
  let v = m.get(key);
  if (!v) m.set(key, (v = { fnv: 1, def, mod, lib, env, sig, obj: obj || null }));
  return v;
}
const isFnV = v => v !== null && typeof v === 'object' && v.fnv === 1;
const fmtFn = v =>
  v.obj
    ? `<func ${v.obj}.${v.def.name}${v.sig.slice(4)}>`
    : v.def.name
      ? `<func ${v.def.name}${v.sig.slice(4)}>`
      : `<func${v.sig.slice(4)}>`; // 메서드 값 · 익명 함수
const recNew = t => ({ items: RECS.get(t).f.map(f => deepCopy(f.dv)), rec: t });
function recFieldFrom(x, f) {
  // JSON · compound 에서 온 값 → 필드 형식 (안 맞으면 null)
  const t = f.ty,
    num = typeof x === 'number',
    lst = x !== null && typeof x === 'object' && !!x.items && !x.d;
  if (isRec(t)) return recFrom(x, t);
  if (t === 'int' || t === 'float' || t === 'bit')
    return num ? (t === 'int' ? Math.trunc(x) : t === 'bit' ? (x !== 0 ? 1 : 0) : x) : null;
  if (t === 'string') return typeof x === 'string' ? x : null;
  if (t === 'compound') return lst ? { items: deepCopy(x).items, comp: true } : null;
  if (t === 'list')
    return lst && x.items.every(y => typeof y === 'number' || typeof y === 'string')
      ? { items: x.items.slice() }
      : null;
  if (t === 'matrix') {
    const [r, c] = f.dims;
    if (x && x.d) return x.r === r && x.c === c ? matCopy(x) : null;
    if (!lst) return null;
    const rows =
      r === 1 && x.items.length === c && x.items.every(y => typeof y === 'number')
        ? [x.items]
        : x.items.map(w => w && w.items);
    if (
      rows.length !== r ||
      !rows.every(w => Array.isArray(w) && w.length === c && w.every(y => typeof y === 'number'))
    )
      return null;
    return { r, c, d: rows.flat() };
  }
  return null;
}
function recFrom(v, t) {
  // 같은 타입 · compound 의 [이름, 값] 짝 (fromJson · Store) → 타입 (없는 필드는 기본값 · 안 맞으면 null)
  if (!v || typeof v !== 'object' || !v.items || v.d) return null;
  if (v.rec) return v.rec === t ? deepCopy(v) : null;
  const out = [];
  for (const f of RECS.get(t).f) {
    const p = v.items.find(
      it => it && typeof it === 'object' && it.items && it.items.length === 2 && it.items[0] === f.name,
    );
    if (!p) {
      out.push(deepCopy(f.dv));
      continue;
    }
    const x = recFieldFrom(p.items[1], f);
    if (x === null) return null;
    out.push(x);
  }
  return { items: out, rec: t };
}
class Env {
  // self: 귀속된 오브젝트 id — 바깥 환경까지 찾아봄 (실행 중에 귀속되면 같은 파일의 모든 run 에 바로 보임) · tk: 귀속 실행 (지우면 멈춤)
  constructor(p) {
    this.p = p;
    this.m = new Map();
    this._s = undefined;
    this.tk = p ? p.tk : null;
    this.id = ++Env.N;
  } // id: 변수 자리 캐시 (slotOf) 가 같은 환경인지
  get self() {
    for (let e = this; e; e = e.p) if (e._s !== undefined) return e._s;
    return null;
  }
  set self(v) {
    this._s = v;
  }
  get(n) {
    for (let e = this; e; e = e.p) {
      const s = e.m.get(n);
      if (s) return s;
    }
    return null;
  }
  def(n, ty, v) {
    const o = this.m.get(n);
    if (o) {
      o.ty = ty;
      o.v = v;
    } else this.m.set(n, { ty, v });
  } // 다시 선언하면 같은 자리 (C 의 env_def 와 같음)
}
Env.N = 0;
/*DEV-START*/
// ---- 사용자 라이브러리 (.jbx · JDH 로 구운 것) — JawBreaker Dev. 전용 ----
//   파일: "JBLX" u32 개수 · (u32 경로 길이 · 경로 · u32 크기 · 내용)…  →  jdl.json (선언) · lib.wasm (C 구현을 웹용으로 컴파일한 것) · native/… (C 소스) · doc/…
//   라이브러리는 C 로 한 번만 씀: 웹(에디터 · HTML · APK)에서는 lib.wasm 을, EXE 에서는 C 소스를 실행기와 함께 컴파일해서 씀
//   lib.wasm 은 권한을 뺀 프레임 안의 워커에서 실행 (에디터 페이지 · 저장 공간 · 프로젝트 파일에 닿지 못함) — 엔진과는 메시지로만
const JBX_PT = new Set(['int', 'float', 'string', 'bit', 'color', 'mat12', 'compound']),
  JBX_VT = new Set(['int', 'float', 'string', 'bit', 'compound']);
const JBX_PERMS = new Set([
  'draw',
  'objects.read',
  'objects.write',
  'files.read',
  'files.write',
  'store',
  'network',
  'server',
]);
// 인자 형식 → {k, n, el, var, r, c} (못 쓰는 것이면 null) — jdh 의 ptParse 와 같은 규칙
//   하나짜리 (int · float · string · bit · color · mat12) · 리스트 "[int, string]" (항목 수가 정해짐 · 8개까지) · "[int, ...]" (몇 개든 · 0개도)
//   · 행렬 "matrix[2, 3]" (크기 자리에 ... 를 쓰면 아무 크기)
const JBX_PT_HELP =
  'int · float · string · bit · color · mat12 · compound · [int, float] · [int, ...] · matrix[2, 3] · matrix[..., ...]';
const JBX_EL = new Set(['int', 'float', 'string', 'bit']);
function jbxPT(s) {
  if (typeof s !== 'string') return null;
  s = s.replace(/^[ \t]+|[ \t]+$/g, '');
  if (JBX_PT.has(s)) return { k: s };
  let m = /^matrix[ \t]*\[[ \t]*(\.\.\.|[1-9][0-9]*)[ \t]*,[ \t]*(\.\.\.|[1-9][0-9]*)[ \t]*\]$/.exec(s);
  if (m) {
    const d = x => (x === '...' ? 0 : +x),
      r = d(m[1]),
      c = d(m[2]);
    return r > 100000 || c > 100000 ? null : { k: 'matrix', r, c };
  }
  m = /^\[(.*)\]$/.exec(s);
  if (!m) return null;
  const p = m[1].split(',').map(x => x.replace(/^[ \t]+|[ \t]+$/g, ''));
  if (p.length === 2 && p[1] === '...') return JBX_EL.has(p[0]) ? { k: 'list', n: 1, el: [p[0]], var: true } : null;
  if (p.length > 8 || p.some(x => !JBX_EL.has(x))) return null;
  return { k: 'list', n: p.length, el: p, var: false };
}
const jbxSlots = t =>
  t.k === 'mat12' ? 2 : t.k === 'list' ? (t.var ? 2 : t.n) : t.k === 'matrix' ? 1 + !t.r + !t.c : 1; // C 에서 몇 칸인지
const jbxMatTxt = t => `matrix[${t.r || '...'}, ${t.c || '...'}]`;
const jbxInt = x => (x !== x ? 0 : x >= 2147483647 ? 2147483647 : x <= -2147483648 ? -2147483648 : Math.trunc(x)); // 소수점 아래는 버림 (실행기의 xint 와 같게)
// 리스트 · 행렬 인자를 검사해서 워커로 보낼 꼴로 — 실행기(EXE) run.c 의 ext_call 과 같은 검사 · 같은 문구
function jbxArg(cmd, i, t, v, err) {
  if (t.k === 'compound') {
    if (!v || typeof v !== 'object' || !v.items)
      throw err(`'${cmd}' 의 ${i + 1}번째 값은 compound 여야 합니다 (받은 값: ${kindTxt(v)})`);
    return v;
  } // 엔진 1.8 · C 에는 JSON 글자
  if (t.k === 'mat12') return v && v.d ? [v.d[0], v.d[1]] : [0, 0];
  if (t.k === 'list') {
    if (!v || typeof v !== 'object' || !v.items)
      throw err(`'${cmd}' 의 ${i + 1}번째 값은 리스트여야 합니다 (받은 값: ${kindTxt(v)})`);
    const L = v.items;
    if (!t.var && L.length !== t.n)
      throw err(`'${cmd}' 의 ${i + 1}번째 값은 항목이 ${t.n}개인 리스트여야 합니다 (받은 것: ${L.length}개)`);
    const o = new Array(L.length);
    for (let q = 0; q < L.length; q++) {
      const e = t.var ? t.el[0] : t.el[q],
        x = L[q];
      if (e === 'string' ? typeof x !== 'string' : typeof x !== 'number')
        throw err(`'${cmd}' 의 ${i + 1}번째 값의 ${q + 1}번째 항목은 ${e} 형식이어야 합니다 (받은 값: ${kindTxt(x)})`);
      o[q] = e === 'int' ? jbxInt(x) : e === 'bit' ? (x !== 0 && x === x ? 1 : 0) : x;
    }
    return o;
  }
  if (t.k === 'matrix') {
    if (!v || typeof v !== 'object' || !v.d)
      throw err(`'${cmd}' 의 ${i + 1}번째 값은 행렬이어야 합니다 (받은 값: ${kindTxt(v)})`);
    if ((t.r && v.r !== t.r) || (t.c && v.c !== t.c))
      throw err(`'${cmd}' 의 ${i + 1}번째 값은 ${jbxMatTxt(t)} 행렬이어야 합니다 (받은 값: matrix[${v.r}, ${v.c}])`);
    return { r: v.r, c: v.c, d: Array.from(v.d) };
  }
  return v;
}
