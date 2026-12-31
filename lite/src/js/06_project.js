/* ---------- paths / project file (.jbs) ---------- */
function normPath(p) {
  const out = [];
  for (const s of String(p).replace(/\\/g, '/').split('/')) {
    if (!s || s === '.') continue;
    if (s === '..') {
      if (!out.length) return null;
      out.pop();
      continue;
    }
    out.push(s);
  }
  return out.join('/');
}
const dirOf = p => (p.includes('/') ? p.slice(0, p.lastIndexOf('/')) : '');
const baseOf = p => p.slice(p.lastIndexOf('/') + 1);
const isJbsRoot = f => /^[^/]+\.jbs$/.test(f);

// project.jbs 형식:  첫 줄 'jbs 1',  그 다음  '키 = 값'  (name, main)  — // 주석
function parseJbs(src, file) {
  if (src.charCodeAt(0) === 0xfeff) src = src.slice(1); // (0.10.2) BOM
  const out = { name: '', main: '', id: '', icon: '', hide_directory: '' };
  let ver = null; // id = 프로젝트 일련번호 (Dev. 의 Emulator 플러그인이 넣음 · 여기서는 안 씀)
  src.split('\n').forEach((raw, i) => {
    const line = raw.replace(/(^|\s)\/\/.*$/, '').trim();
    if (!line) return;
    const ln = i + 1; // 줄 처음이나 공백 뒤의 // 만 주석 (name = My//Game 은 그대로)
    if (ver === null) {
      const m = /^jbs\s+(\d+)$/.exec(line);
      if (!m) throw new JBError("프로젝트 파일의 첫 줄은 'jbs 1' 이어야 합니다", ln, file);
      ver = +m[1];
      if (ver !== 1) throw new JBError(`지원하지 않는 jbs 버전입니다: ${ver}`, ln, file);
      return;
    }
    const m = /^([A-Za-z_]+)\s*=\s*(.*)$/.exec(line);
    if (!m) throw new JBError("'키 = 값' 형식이어야 합니다 (예: main = main.jb)", ln, file);
    if (!Object.hasOwn(out, m[1]))
      throw new JBError(`알 수 없는 항목 '${m[1]}' (사용 가능: name, main, icon, hide_directory)`, ln, file);
    out[m[1]] = m[2].trim();
  });
  if (ver === null) throw new JBError("프로젝트 파일에 'jbs 1' 줄이 필요합니다", 1, file);
  return out;
}
function readProject(files) {
  const js = Object.keys(files).filter(isJbsRoot);
  if (!js.length)
    throw new JBError(
      '프로젝트 최상위에 .jbs 파일이 없습니다 (디렉토리임을 나타내는 프로젝트 파일이 필요합니다)',
      1,
      '',
    );
  if (js.length > 1) throw new JBError(`.jbs 파일이 여러 개입니다: ${js.join(', ')}`, 1, js[1]);
  return Object.assign(parseJbs(files[js[0]], js[0]), { file: js[0] });
}
function resolveTaskPath(raw, fromFile) {
  let p = String(raw).trim().replace(/\\/g, '/');
  const rel = p.startsWith('./') || p.startsWith('../');
  if (p.startsWith('/')) p = p.slice(1);
  return normPath((rel ? dirOf(fromFile) + '/' : '') + p);
}
function scanLibId(src, file) {
  try {
    const t = lex(src, file);
    if (t[0].t === 'kw' && t[0].v === 'Lib' && t[1].t === 'id' && t[1].v === 'id' && t[2].t === 'id') return t[2].v;
  } catch (e) {}
  return baseOf(file).replace(/\.jbl$/, '');
}

/* ---------- checker ---------- */
/* 수학 함수 — 값을 돌려주므로 식 안에서 씀. 각도는 기본 '도', 이름 끝에 Rad 를 붙이면 라디안 */
const D2R = Math.PI / 180,
  R2D = 180 / Math.PI;
// wakppuBall — 그리기 쪽 말랑함 (실행기 gfx.c 의 soft_at · soft_at_c · soft_comp 와 같음 · 실행 · 화면 모듈이 같이 씀)
const softSharp = (t, b) => {
  if (b >= 1) return t;
  const w = b < 1e-3 ? 1e-3 : b,
    r = (t - 0.5) / w + 0.5;
  return r < 0 ? 0 : r > 1 ? 1 : r;
};
const SOFT_I = [0, 0, 0],
  SOFT_T = [0, 0, 0];
function softCell(s, q) {
  for (let a = 0; a < 3; a++) {
    SOFT_I[a] = 0;
    SOFT_T[a] = 0;
  }
  for (let a = 0; a < s.dim; a++) {
    const n = s.na[a];
    let g = q[a] * n;
    if (!(g > 0)) g = 0;
    if (g > n) g = n;
    let k = Math.floor(g);
    if (k >= n) k = n - 1;
    SOFT_I[a] = k;
    SOFT_T[a] = softSharp(g - k, s.blend);
  }
}
function softAt(s, q, d) {
  // q = 정규화 자리 (0 ~ 1) → d = 마디 변위 (정규화)
  const N = s.n + 1,
    D = s.dim,
    corners = D === 3 ? 8 : 4;
  d[0] = d[1] = d[2] = 0;
  softCell(s, q);
  if (s.comp) {
    let bw = -1,
      want = -1;
    for (let c = 0; c < corners; c++) {
      let w = 1,
        idx = 0,
        mul = 1;
      for (let a = 0; a < D; a++) {
        const b = (c >> a) & 1;
        w *= b ? SOFT_T[a] : 1 - SOFT_T[a];
        idx += (SOFT_I[a] + b) * mul;
        mul *= s.na[a] + 1;
      }
      if (w > bw) {
        bw = w;
        want = s.comp[idx];
      }
    }
    softAtC(s, q, want, d);
    return;
  }
  for (let c = 0; c < corners; c++) {
    let w = 1,
      idx = 0,
      mul = 1;
    for (let a = 0; a < D; a++) {
      const b = (c >> a) & 1;
      w *= b ? SOFT_T[a] : 1 - SOFT_T[a];
      idx += (SOFT_I[a] + b) * mul;
      mul *= s.na[a] + 1;
    }
    if (w === 0) continue;
    for (let a = 0; a < D; a++) d[a] += w * s.u[idx * 3 + a];
  }
  if (s.nb) {
    // 사용자 뼈: 반지름 안의 꼭짓점이 뼈를 따라감 (가중치 (1 − 거리²)² · 겹치면 나눔)
    let bw = 0;
    const bd = [0, 0, 0];
    for (let b = 0; b < s.nb; b++) {
      let dd = 0;
      for (let a = 0; a < D; a++) {
        const e = (q[a] - s.bq[b][a]) / s.brad[b][a];
        dd += e * e;
      }
      if (dd >= 1) continue;
      const w = (1 - dd) * (1 - dd);
      bw += w;
      for (let a = 0; a < D; a++) bd[a] += w * s.bu[b][a];
    }
    bw = bw > 1 ? 1 / bw : 1;
    for (let a = 0; a < D; a++) d[a] += bd[a] * bw;
  }
}
function softAtC(s, q, want, d) {
  const n = s.n,
    N = n + 1,
    D = s.dim,
    corners = D === 3 ? 8 : 4;
  let ws = 0;
  d[0] = d[1] = d[2] = 0;
  softCell(s, q);
  for (let c = 0; c < corners; c++) {
    let w = 1,
      idx = 0,
      mul = 1;
    for (let a = 0; a < D; a++) {
      const b = (c >> a) & 1;
      w *= b ? SOFT_T[a] : 1 - SOFT_T[a];
      idx += (SOFT_I[a] + b) * mul;
      mul *= s.na[a] + 1;
    }
    if (s.comp && s.comp[idx] !== want) continue;
    if (w < 1e-9) w = 1e-9;
    ws += w;
    for (let a = 0; a < D; a++) d[a] += w * s.u[idx * 3 + a];
  }
  if (ws > 1e-12) {
    for (let a = 0; a < D; a++) d[a] /= ws;
    return;
  }
  if (!s.comp) return;
  let best = 1e30,
    bi = -1;
  for (let k = 0; k < s.nn; k++) {
    if (s.comp[k] !== want) continue;
    let x = k,
      dd = 0;
    for (let a = 0; a < D; a++) {
      const Na = s.na[a] + 1,
        e = (x % Na) / s.na[a] - q[a];
      dd += e * e;
      x = Math.floor(x / Na);
    }
    if (dd < best) {
      best = dd;
      bi = k;
    }
  }
  if (bi >= 0) for (let a = 0; a < D; a++) d[a] = s.u[bi * 3 + a];
}
