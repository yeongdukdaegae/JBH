function softComp(s, q) {
  if (!s.comp) return 0;
  let idx = 0,
    mul = 1;
  for (let a = 0; a < s.dim; a++) {
    const n = s.na[a];
    let g = q[a] * n;
    if (!(g > 0)) g = 0;
    if (g > n) g = n;
    idx += Math.round(g) * mul;
    mul *= n + 1;
  }
  return s.comp[idx];
}
// ps: 매개변수 개수 · r: 돌려주는 형식 (float / int / num=int끼리면 int / same=받은 형식) · c: C 코드 (%0 %1 = 인자)
const MATH = {
  sin: { n: 1, r: 'float', f: x => Math.sin(x * D2R), c: 'sin((%0) * JB_D2R)', d: '사인 (각도: 도)' },
  cos: { n: 1, r: 'float', f: x => Math.cos(x * D2R), c: 'cos((%0) * JB_D2R)', d: '코사인 (각도: 도)' },
  tan: { n: 1, r: 'float', f: x => Math.tan(x * D2R), c: 'tan((%0) * JB_D2R)', d: '탄젠트 (각도: 도)' },
  asin: { n: 1, r: 'float', f: x => Math.asin(x) * R2D, c: '(asin(%0) * JB_R2D)', d: '아크사인 → 도 (값은 -1 ~ 1)' },
  acos: { n: 1, r: 'float', f: x => Math.acos(x) * R2D, c: '(acos(%0) * JB_R2D)', d: '아크코사인 → 도 (값은 -1 ~ 1)' },
  atan: { n: 1, r: 'float', f: x => Math.atan(x) * R2D, c: '(atan(%0) * JB_R2D)', d: '아크탄젠트 → 도' },
  atan2: {
    n: 2,
    r: 'float',
    f: (y, x) => Math.atan2(y, x) * R2D,
    c: '(atan2(%0, %1) * JB_R2D)',
    d: 'atan2(y, x) → 도 (방향 각도)',
  },
  sinRad: { n: 1, r: 'float', f: Math.sin, c: 'sin(%0)', d: '사인 (각도: 라디안)' },
  cosRad: { n: 1, r: 'float', f: Math.cos, c: 'cos(%0)', d: '코사인 (각도: 라디안)' },
  tanRad: { n: 1, r: 'float', f: Math.tan, c: 'tan(%0)', d: '탄젠트 (각도: 라디안)' },
  asinRad: { n: 1, r: 'float', f: Math.asin, c: 'asin(%0)', d: '아크사인 → 라디안' },
  acosRad: { n: 1, r: 'float', f: Math.acos, c: 'acos(%0)', d: '아크코사인 → 라디안' },
  atanRad: { n: 1, r: 'float', f: Math.atan, c: 'atan(%0)', d: '아크탄젠트 → 라디안' },
  atan2Rad: { n: 2, r: 'float', f: Math.atan2, c: 'atan2(%0, %1)', d: 'atan2(y, x) → 라디안' },
  sqrt: { n: 1, r: 'float', f: Math.sqrt, c: 'sqrt(%0)', d: '제곱근 (0 이상)' },
  pow: { n: 2, r: 'float', f: Math.pow, c: 'pow(%0, %1)', d: 'pow(a, b) = a 의 b 제곱' },
  ln: { n: 1, r: 'float', f: Math.log, c: 'log(%0)', d: '자연로그 (0 보다 큰 값)' },
  log10: { n: 1, r: 'float', f: Math.log10, c: 'log10(%0)', d: '상용로그 (0 보다 큰 값)' },
  abs: { n: 1, r: 'same', f: Math.abs, d: '절댓값' },
  floor: { n: 1, r: 'int', f: Math.floor, c: '((int)floor(%0))', d: '내림 → int' },
  ceil: { n: 1, r: 'int', f: Math.ceil, c: '((int)ceil(%0))', d: '올림 → int' },
  round: { n: 1, r: 'int', f: Math.round, c: '((int)floor((%0) + 0.5))', d: '반올림 → int' },
  min: { n: 2, r: 'num', f: Math.min, d: '둘 중 작은 값' },
  max: { n: 2, r: 'num', f: Math.max, d: '둘 중 큰 값' },
  random: {
    n: 2,
    r: 'float',
    f: (a, b) => a + (b - a) * Math.random(),
    c: 'jb_rand(%0, %1)',
    d: 'random(a, b) = a 이상 b 미만의 무작위 실수',
  },
  pi: { n: 0, r: 'float', f: () => Math.PI, c: 'JB_PI', d: '원주율 3.14159…' },
  digits: {
    n: 1,
    r: 'int',
    f: x => {
      let v = Math.floor(Math.abs(x));
      if (!Number.isFinite(v)) return 0;
      let d = 1;
      while (v >= 10) {
        v = Math.floor(v / 10);
        d++;
      }
      return d;
    },
    c: '((int)(fabs(%0) < 10 ? 1 : floor(log10(floor(fabs(%0)) + 0.5)) + 1))',
    d: '자릿수 (정수 부분) → int',
  },
};
// 문자열 함수 — 식 안에서 (jaw.strLen(s) 도 가능) · 글자 번호는 1 부터 · 한글 · 이모지도 한 글자
// a: 값 형식 (s 문자열 · i 번호) · r: 돌려주는 형식 · c: C 코드
const u8 = s => Array.from(s);
const strWs = /^[ \t\n\r]+|[ \t\n\r]+$/g;
const strNum = s => {
  const t = s.replace(strWs, '');
  if (!t) return 0;
  const v = Number(t);
  return Number.isFinite(v) ? v : 0;
};
const subStr = (s, f, n) => {
  f = Math.trunc(f);
  n = Math.trunc(n);
  if (f < 1) {
    n += f - 1;
    f = 1;
  }
  if (n <= 0) return '';
  return u8(s)
    .slice(f - 1, f - 1 + n)
    .join('');
};
const STRF = {
  strLen: { a: ['s'], r: 'int', sig: '(s)', f: s => u8(s).length, c: 'jb_strLen(%0)', d: '글자 수' },
  subStr: {
    a: ['s', 'i', 'i'],
    r: 'string',
    sig: '(s, from, n)',
    f: subStr,
    c: 'jb_subStr(%0, (int)(%1), (int)(%2))',
    d: 'from 번째 글자부터 n 글자',
  },
  charAt: {
    a: ['s', 'i'],
    r: 'string',
    sig: '(s, n)',
    f: (s, i) => subStr(s, i, 1),
    c: 'jb_subStr(%0, (int)(%1), 1)',
    d: 'n 번째 글자 (없으면 "")',
  },
  findStr: {
    a: ['s', 's'],
    r: 'int',
    sig: '(s, t)',
    f: (s, t) => {
      const i = s.indexOf(t);
      return i < 0 ? 0 : u8(s.slice(0, i)).length + 1;
    },
    c: 'jb_findStr(%0, %1)',
    d: 't 가 처음 나오는 글자 번호 (없으면 0)',
  },
  replaceStr: {
    a: ['s', 's', 's'],
    r: 'string',
    sig: '(s, old, new)',
    f: (s, a, b) => (a === '' ? s : s.split(a).join(b)),
    c: 'jb_replaceStr(%0, %1, %2)',
    d: 'old 를 모두 new 로 바꿈',
  },
  upperStr: {
    a: ['s'],
    r: 'string',
    sig: '(s)',
    f: s => s.replace(/[a-z]+/g, x => x.toUpperCase()),
    c: 'jb_caseStr(%0, 1)',
    d: '영문을 대문자로',
  },
  lowerStr: {
    a: ['s'],
    r: 'string',
    sig: '(s)',
    f: s => s.replace(/[A-Z]+/g, x => x.toLowerCase()),
    c: 'jb_caseStr(%0, 0)',
    d: '영문을 소문자로',
  },
  trimStr: {
    a: ['s'],
    r: 'string',
    sig: '(s)',
    f: s => s.replace(strWs, ''),
    c: 'jb_trimStr(%0)',
    d: '앞뒤 공백 · 줄바꿈 제거',
  },
  startsWith: {
    a: ['s', 's'],
    r: 'bit',
    sig: '(s, t)',
    f: (s, t) => (s.startsWith(t) ? 1 : 0),
    c: 'jb_startsWith(%0, %1)',
    d: 's 가 t 로 시작하면 1',
  },
  endsWith: {
    a: ['s', 's'],
    r: 'bit',
    sig: '(s, t)',
    f: (s, t) => (s.endsWith(t) ? 1 : 0),
    c: 'jb_endsWith(%0, %1)',
    d: 's 가 t 로 끝나면 1',
  },
  toInt: {
    a: ['s'],
    r: 'int',
    sig: '(s)',
    f: s => Math.trunc(strNum(s)) | 0,
    c: 'jb_toInt(%0)',
    d: '문자열 → int (숫자가 아니면 0)',
  },
  toFloat: { a: ['s'], r: 'float', sig: '(s)', f: strNum, c: 'jb_strNum(%0)', d: '문자열 → float (숫자가 아니면 0)' },
  splitStr: {
    a: ['s', 's'],
    r: 'list',
    sig: '(s, sep)',
    f: (s, t) => ({ items: t === '' ? u8(s) : s.split(t) }),
    d: '구분자로 나눈 list — 리스트 변수에 바로 넣을 때만',
  },
  // 서버 · 데이터용 (EXE 의 builtins.c 와 같은 규칙) — C 변환은 아직 안 됨
  joinStr: {
    a: ['l', 's'],
    r: 'string',
    sig: '(list, sep)',
    f: (l, t) => l.items.map(fmtAny).join(t),
    d: '리스트 · compound 의 항목을 sep 로 이어 붙임',
  },
  toJson: { a: ['a'], r: 'string', sig: '(v)', f: v => jbJson(v), d: '값을 JSON 글자로 (genJson 과 같은 꼴)' },
  fromJson: {
    a: ['s'],
    r: 'compound',
    sig: '(s)',
    f: null,
    d: 'JSON 글자 → compound ({ } → [["이름", 값], …] · 맨 바깥이 배열이 아니면 [값])',
  },
  urlEncode: { a: ['s'], r: 'string', sig: '(s)', f: s => encodeURIComponent(s), d: '주소에 넣을 수 있게 (%XX)' },
  urlDecode: { a: ['s'], r: 'string', sig: '(s)', f: urlDec, d: '%XX · + 를 풂 (틀린 곳은 그대로)' },
  base64: { a: ['s'], r: 'string', sig: '(s)', f: s => b64OfBytes(new TextEncoder().encode(s)), d: 'UTF-8 → base64' },
  fromBase64: { a: ['s'], r: 'string', sig: '(s)', f: fromB64, d: 'base64 → 글자 (틀리거나 글자가 아니면 "")' },
  sha256Str: {
    a: ['s'],
    r: 'string',
    sig: '(s)',
    f: s => sha256Hex(new TextEncoder().encode(s)),
    d: 'SHA-256 (16진수 64글자)',
  },
  randomToken: { a: ['i'], r: 'string', sig: '(n)', f: randTok, d: '안전한 난수로 만든 16진수 n 글자 (1 ~ 1024)' },
  runId: {
    a: [],
    r: 'string',
    sig: '()',
    f: () => '',
    d: '지금 run 의 id (run call 이름 · 없으면 고정 16진수 xxxx-xxxx-xxxx-xxxx)',
  },
};
function urlDec(s) {
  // + → 빈칸 · %XX → 바이트 · 틀린 % 는 그대로 · 결과가 UTF-8 이 아니면 원래 글자
  const b = [];
  const e = new TextEncoder();
  for (let i = 0; i < s.length; i++) {
    const c = s[i];
    if (c === '+') {
      b.push(32);
      continue;
    }
    if (c === '%' && /^[0-9a-fA-F]{2}$/.test(s.slice(i + 1, i + 3))) {
      b.push(parseInt(s.slice(i + 1, i + 3), 16));
      i += 2;
      continue;
    }
    for (const x of e.encode(c)) b.push(x);
  }
  try {
    return new TextDecoder('utf-8', { fatal: true }).decode(new Uint8Array(b));
  } catch (_) {
    return s;
  }
}
function b64OfBytes(u) {
  let t = '';
  for (let i = 0; i < u.length; i += 0x8000) t += String.fromCharCode.apply(null, u.subarray(i, i + 0x8000));
  return btoa(t);
}
function fromB64(s) {
  s = s.replace(/[\r\n ]/g, '');
  if (!/^[A-Za-z0-9+/]*={0,2}$/.test(s) || s.length % 4 === 1) return '';
  let bin;
  try {
    bin = atob(s);
  } catch (_) {
    return '';
  }
  const u = Uint8Array.from(bin, c => c.charCodeAt(0));
  if (u.includes(0)) return '';
  try {
    return new TextDecoder('utf-8', { fatal: true }).decode(u);
  } catch (_) {
    return '';
  }
}
function randTok(n) {
  n = Math.trunc(n);
  if (!(n >= 1 && n <= 1024)) throw new Error('randomToken 의 글자 수는 1 ~ 1024 입니다');
  const u = new Uint8Array(Math.ceil(n / 2));
  crypto.getRandomValues(u);
  return [...u]
    .map(x => x.toString(16).padStart(2, '0'))
    .join('')
    .slice(0, n);
}
function sha256Hex(m) {
  // 바로 (crypto.subtle 은 기다려야 해서 직접)
  const K = [
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98,
    0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786,
    0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8,
    0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819,
    0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
    0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7,
    0xc67178f2,
  ];
  const H = [0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19];
  const L = m.length,
    n = ((L + 9 + 63) >> 6) << 6,
    b = new Uint8Array(n);
  b.set(m);
  b[L] = 0x80;
  const dv = new DataView(b.buffer);
  dv.setUint32(n - 4, (L * 8) >>> 0);
  dv.setUint32(n - 8, Math.floor(L / 0x20000000));
  const w = new Uint32Array(64),
    r = (x, k) => (x >>> k) | (x << (32 - k));
  for (let o = 0; o < n; o += 64) {
    for (let i = 0; i < 16; i++) w[i] = dv.getUint32(o + i * 4);
    for (let i = 16; i < 64; i++) {
      const s0 = r(w[i - 15], 7) ^ r(w[i - 15], 18) ^ (w[i - 15] >>> 3),
        s1 = r(w[i - 2], 17) ^ r(w[i - 2], 19) ^ (w[i - 2] >>> 10);
      w[i] = (w[i - 16] + s0 + w[i - 7] + s1) >>> 0;
    }
    let [a, bb, c, d, e, f, g, h] = H;
    for (let i = 0; i < 64; i++) {
      const t1 = (h + (r(e, 6) ^ r(e, 11) ^ r(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i]) >>> 0,
        t2 = ((r(a, 2) ^ r(a, 13) ^ r(a, 22)) + ((a & bb) ^ (a & c) ^ (bb & c))) >>> 0;
      h = g;
      g = f;
      f = e;
      e = (d + t1) >>> 0;
      d = c;
      c = bb;
      bb = a;
      a = (t1 + t2) >>> 0;
    }
    H[0] = (H[0] + a) >>> 0;
    H[1] = (H[1] + bb) >>> 0;
    H[2] = (H[2] + c) >>> 0;
    H[3] = (H[3] + d) >>> 0;
    H[4] = (H[4] + e) >>> 0;
    H[5] = (H[5] + f) >>> 0;
    H[6] = (H[6] + g) >>> 0;
    H[7] = (H[7] + h) >>> 0;
  }
  return H.map(x => x.toString(16).padStart(8, '0')).join('');
}
// 내보내는 파일의 난독화 (jaw.exportFile · jaw.openFile): UTF-8 바이트를 xorshift 키 흐름과 XOR → base64 → 뒤집기 · 앞에 "JBX1"
//   (암호가 아니라 그냥 읽거나 고치기 어렵게 하는 것) — openFile 은 "JBX1" 로 시작하면 풀고, 아니면 그대로 읽음
function jbKeyStream(n) {
  const k = new Uint8Array(n);
  let x = 0x6a62786b >>> 0;
  for (let i = 0; i < n; i++) {
    x ^= x << 13;
    x >>>= 0;
    x ^= x >>> 17;
    x ^= x << 5;
    x >>>= 0;
    k[i] = (x ^ (i * 131)) & 255;
  }
  return k;
}
function jbObf(t) {
  const b = new TextEncoder().encode(t),
    k = jbKeyStream(b.length);
  let bin = '';
  for (let i = 0; i < b.length; i++) bin += String.fromCharCode(b[i] ^ k[i]);
  return 'JBX1' + btoa(bin).split('').reverse().join('');
}
function jbDeobf(t) {
  t = String(t).trim();
  if (!t.startsWith('JBX1')) return t;
  const bin = atob(t.slice(4).split('').reverse().join('')),
    k = jbKeyStream(bin.length),
    b = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) b[i] = bin.charCodeAt(i) ^ k[i];
  return new TextDecoder().decode(b);
}
// JSON 글자로 (jaw.genJson) — 행렬은 한 줄이면 [x, y], 여러 줄이면 [[…], […]]
function jbJson(v) {
  if (isFnV(v)) throw new JBError('함수 값은 JSON · data · 저장 · 전송으로 바꿀 수 없습니다', 0, ''); // (0.10.1) 검사기가 먼저 막음
  if (isData(v)) return JSON.stringify(hexOf(dataBytes(v))); // data → 16진수 글자 (전부)
  if (typeof v === 'number') return Number.isFinite(v) ? JSON.stringify(v) : 'null';
  if (typeof v === 'string') return JSON.stringify(v);
  if (v.d) {
    const row = i =>
      '[' +
      v.d
        .slice(i * v.c, (i + 1) * v.c)
        .map(jbJson)
        .join(',') +
      ']';
    return v.r === 1 ? row(0) : '[' + Array.from({ length: v.r }, (_, i) => row(i)).join(',') + ']';
  }
  if (v.rec) {
    const R = RECS.get(v.rec);
    return '{' + R.f.map((f, i) => JSON.stringify(f.name) + ':' + jbJson(v.items[i])).join(',') + '}';
  } // (0.10.1) 타입 → JSON 객체
  return '[' + v.items.map(jbJson).join(',') + ']';
}
/*DATA-CORE*/
// ---- data 형식: 무엇이든 담는 바이트 (print 하면 16진수) — 실행기(EXE) value.c 의 data_* 와 같은 규칙 ----
//   넣을 때: 숫자 (int · float · bit) → 8바이트 실수 (big-endian) · 문자열 → UTF-8 · 행렬 · 리스트 · compound → JSON 글자의 UTF-8
//   꺼낼 때: 받는 변수의 형식으로 억지로 읽음 · 안 맞으면 DATA_SKIP (대입을 건너뜀)
//   카메라 · 마이크에 귀속된 data ({bytes:null, dev, snap}) 는 읽을 때마다 지금 순간의 바이트
//   바이트 (Uint8Array) 는 고치지 않고 나눠 씀 (복사 없음 · EXE 의 rc 와 같은 뜻) — 나눠 준 것은 __sh 표시 · setPart 는 표시가 없을 때만 그 자리에서 고침
const DATA_SKIP = Symbol('skip');
const isData = v => v !== null && typeof v === 'object' && v.bytes !== undefined;
const dataBytes = v => v.bytes;
const dataShare = b => {
  b.__sh = true;
  return { bytes: b };
};
const bytesOf = v => (isData(v) ? dataBytes(v) : toData(v).bytes); // 읽기만 할 때 (나눠 준 표시를 남기지 않음)
// 올바른 UTF-8 (0 바이트 없음) 이면 그 글자 · 아니면 null — fromData (문자열) · 파일로 쓸 때 (글자 파일인지)
const utf8Of = b => {
  if (b.includes(0)) return null;
  try {
    return new TextDecoder('utf-8', { fatal: true }).decode(b);
  } catch (e) {
    return null;
  }
};
// 프로젝트 파일 ↔ 바이트: 그림 · 소리 등은 data: 주소 · 글자 파일은 UTF-8
const IMG_MIME = {
  png: 'image/png',
  jpg: 'image/jpeg',
  jpeg: 'image/jpeg',
  gif: 'image/gif',
  webp: 'image/webp',
  bmp: 'image/bmp',
  wav: 'audio/wav',
  mp3: 'audio/mpeg',
  ogg: 'audio/ogg',
  m4a: 'audio/mp4',
  ttf: 'font/ttf',
  otf: 'font/otf',
};
function bytesToDataUrl(name, u8) {
  let b = '';
  for (let i = 0; i < u8.length; i += 0x8000) b += String.fromCharCode.apply(null, u8.subarray(i, i + 0x8000));
  return (
    'data:' +
    (hget(IMG_MIME, (/\.(\w+)$/.exec(name) || ['', ''])[1].toLowerCase()) || 'application/octet-stream') +
    ';base64,' +
    btoa(b)
  );
}
function dataUrlToBytes(d) {
  const m = /^data:[^;,]*;base64,(.*)$/.exec(d || '');
  if (!m) return new Uint8Array(0);
  const b = atob(m[1]),
    u = new Uint8Array(b.length);
  for (let i = 0; i < b.length; i++) u[i] = b.charCodeAt(i);
  return u;
}
const fileBytes = t => (/^data:[^;,]*;base64,/.test(t) ? dataUrlToBytes(t) : new TextEncoder().encode(t));
const bytesFile = (name, b) => {
  const t = utf8Of(b);
  return t !== null ? t : bytesToDataUrl(name, b);
};
// jaw.openExFile 로 연 바깥 파일 (이름 · 파일 핸들) · 종류 검사 — 실행기 u06 의 xfCheck 와 같은 규칙 · 같은 문구
const XF = { name: '', h: null };
function xfMagic(b) {
  const n = b.length,
    s = (o, t) => t.split('').every((ch, i) => b[o + i] === ch.charCodeAt(0));
  if (n >= 8 && b[0] === 0x89 && s(1, 'PNG')) return 'png';
  if (n >= 3 && b[0] === 0xff && b[1] === 0xd8 && b[2] === 0xff) return 'jpg';
  if (n >= 4 && s(0, 'GIF8')) return 'gif';
  if (n >= 2 && s(0, 'BM')) return 'bmp';
  if (n >= 12 && s(0, 'RIFF') && s(8, 'WEBP')) return 'webp';
  if (n >= 12 && s(0, 'RIFF') && s(8, 'WAVE')) return 'wav';
  if (n >= 3 && (s(0, 'ID3') || (b[0] === 0xff && (b[1] & 0xe0) === 0xe0))) return 'mp3';
  if (n >= 4 && s(0, 'OggS')) return 'ogg';
  if (n >= 4 && s(0, '%PDF')) return 'pdf';
  if (n >= 4 && s(0, 'PK') && b[2] === 3 && b[3] === 4) return 'zip';
  return '';
}
function xfWant(e) {
  e = String(e || '').toLowerCase();
  if (e === 'jpeg') return 'jpg';
  if (['png', 'jpg', 'gif', 'bmp', 'webp', 'wav', 'mp3', 'ogg', 'pdf', 'zip'].includes(e)) return e;
  if (['docx', 'xlsx', 'pptx', 'odt', 'ods', 'odp', 'epub'].includes(e)) return 'zip';
  return '';
}
function xfFit(exts, k) {
  const L = String(exts || '')
    .split(/[|\s]+/)
    .map(e => e.replace(/^[*.]+/, '').toLowerCase())
    .filter(Boolean);
  return L.find(e => xfWant(e) === k) || k;
}
function xfCheck(exts, name, b) {
  const m = /\.([^.\/\\]+)$/.exec(name),
    ext = m ? m[1].toLowerCase() : '',
    J = e => (e === 'jpeg' ? 'jpg' : e);
  const L = String(exts || '')
    .split(/[|\s]+/)
    .map(e => e.replace(/^[*.]+/, '').toLowerCase())
    .filter(Boolean);
  if (L.length && !L.some(e => J(e) === J(ext))) return `'${name}' 은(는) 고를 수 있는 종류 (${exts}) 가 아닙니다`;
  if (ext === 'json') {
    const t = new TextDecoder().decode(b);
    if (!/^\s*\{/.test(t)) {
      try {
        JSON.parse(t);
      } catch (e) {
        return `'${name}' 은(는) 올바른 JSON 이 아닙니다`;
      }
    }
    return null;
  }
  const want = xfWant(ext);
  if (want) {
    const k = xfMagic(b);
    if (k !== want)
      return k
        ? `'${name}' 은(는) 확장자는 ${ext} 이지만 내용은 ${k} 파일입니다`
        : `'${name}' 은(는) 확장자는 ${ext} 이지만 내용이 ${ext} 파일이 아닙니다`;
  }
  return null;
}
// jaw.overWriteFile 로 쓸 수 없는 프로젝트 경로 (코드 · 프로젝트 파일 · 사용자 라이브러리) — 실행기 run.c 와 같음
const noWritePath = p => !p || p.startsWith('ext/') || /\.(jb|jbl|jbs|jbx)$/i.test(p);
// 사용자 라이브러리 파일 (lib/ 의 .jbx · 예전 자리 ext/) — 코드 · 라이브러리가 읽지 못함
// C · C++ 하위 언어의 라이브러리 id: "src_" + 경로 (글자 · 숫자 말고는 _) — jdh 의 srcId · 실행기의 srcLibId 와 같게
function srcId(path) {
  return (
    'src_' +
    String(path)
      .replace(/^(\.\/)+/, '')
      .replace(/[^A-Za-z0-9]/g, '_')
  );
}
const jbxPathP = p => !p || p.startsWith('ext/') || /\.jbx$/i.test(p);
function toData(v) {
  if (isData(v)) return dataShare(v.bytes);
  if (typeof v === 'number') {
    const b = new Uint8Array(8);
    new DataView(b.buffer).setFloat64(0, v, false);
    return { bytes: b };
  }
  return { bytes: new TextEncoder().encode(typeof v === 'string' ? v : jbJson(v)) };
}
function fromData(v, ty, dims) {
  if (ty === 'data') return toData(v);
  const b = dataBytes(v);
  if (ty === 'int' || ty === 'float' || ty === 'bit')
    return b.length === 8 ? new DataView(b.buffer, b.byteOffset, 8).getFloat64(0, false) : DATA_SKIP;
  const s = utf8Of(b);
  if (s === null) return DATA_SKIP;
  if (ty === 'string') return s;
  // JSON: 맨 바깥이 [ ] 여야 함 · jsonToJb 로 바꾼 뒤 (true/false → 1/0 · null → 0 — 실행기의 json_parse 와 같음) 형식을 봄
  if (isRec(ty)) {
    try {
      const p = JSON.parse(s);
      if (!p || typeof p !== 'object' || Array.isArray(p)) return DATA_SKIP;
      const r = recFrom(jsonToJb(objPairs(p)), ty);
      return r === null ? DATA_SKIP : r;
    } catch (e) {
      return DATA_SKIP;
    }
  } // (0.10.1) 타입 = JSON 객체
  let j;
  try {
    const p = JSON.parse(s);
    if (!Array.isArray(p)) return DATA_SKIP;
    j = jsonToJb(p);
  } catch (e) {
    return DATA_SKIP;
  }
  const num = x => typeof x === 'number';
  if (ty === 'compound') return j;
  if (ty === 'list') return j.items.every(x => num(x) || typeof x === 'string') ? { items: j.items } : DATA_SKIP;
  if (ty === 'matrix' && dims) {
    // 한 줄 [x, y] · 여러 줄 [[…], […]] — 크기가 맞아야 함
    const [r, c] = dims,
      rows = r === 1 && j.items.every(num) ? [j.items] : j.items.map(w => w && w.items);
    if (rows.length !== r || !rows.every(w => Array.isArray(w) && w.length === c && w.every(num))) return DATA_SKIP;
    return { r, c, d: rows.flat() };
  }
  return DATA_SKIP;
}
const hexOf = b => Array.from(b, c => c.toString(16).padStart(2, '0')).join('');
const dataHex = v => {
  const b = dataBytes(v);
  return b.length <= 64 ? hexOf(b) : hexOf(b.subarray(0, 32)) + `… (${b.length} B)`;
}; // 길면 앞 32바이트만
const JSON_PATH = /^([\p{L}\p{N}_-]+\/)*[\p{L}\p{N}_-]+\.json$/u;
// JSON → compound (jaw.loadJson): 배열 → compound · 숫자 · 문자열 그대로 · true/false → 1/0 · null → 0 · 맨 바깥이 배열이 아니면 [값]
function tmEncode(v) {
  return typeof v === 'number' ? String(v) : jbJson(v);
} // (0.10.2) 전송 내용 (string 이 아니면 JSON 글자 · 실행기 json_of 와 같은 꼴)
function tmDecode(ty, txt, e) {
  // (0.10.2) jaw.TmCn("id", 형식) → 값
  if (ty === 'string') return txt;
  if (ty === 'int' || ty === 'float' || ty === 'bit') return Number(txt);
  let j;
  try {
    j = JSON.parse(txt);
  } catch (_) {
    throw new JBError(`TmCn: ${ty} 로 바꿀 수 없는 내용입니다`, (e && e.line) || 0, (e && e.file) || '');
  }
  const m = /^matrix\[(\d+), (\d+)\]$/.exec(ty);
  if (m) {
    const r = +m[1],
      c = +m[2],
      d = [];
    const bad = () => {
      throw new JBError(`TmCn: 내용이 ${ty} 모양이 아닙니다`, (e && e.line) || 0, (e && e.file) || '');
    };
    if (!Array.isArray(j)) bad();
    if (r === 1 && j.length === c && j.every(x => typeof x === 'number')) d.push(...j);
    else if (
      j.length === r &&
      j.every(row => Array.isArray(row) && row.length === c && row.every(x => typeof x === 'number'))
    )
      j.forEach(row => d.push(...row));
    else bad();
    return { r, c, d };
  }
  const v = jsonToJb(j);
  if (typeof v !== 'object')
    throw new JBError(`TmCn: ${ty} 로 바꿀 수 없는 내용입니다`, (e && e.line) || 0, (e && e.file) || '');
  v.comp = ty === 'compound';
  return v;
}
function jsonToJb(v) {
  if (Array.isArray(v)) return { items: v.map(jsonToJb), comp: true };
  if (typeof v === 'number' || typeof v === 'string') return v;
  if (typeof v === 'boolean') return v ? 1 : 0;
  if (v === null) return 0;
  throw new Error('obj');
}
// 돌아간 상자 (콜라이더 · 트리거는 오브젝트와 같이 돎 · 간격도 돎)
function obb(o, b) {
  const r = (o.angle || 0) * D2R,
    c = Math.cos(r),
    s = Math.sin(r);
  return {
    x: o.pos.d[0] + b.off[0] * c - b.off[1] * s,
    y: o.pos.d[1] + b.off[0] * s + b.off[1] * c,
    hx: Math.abs(b.size[0]) / 2,
    hy: Math.abs(b.size[1]) / 2,
    c,
    s,
  };
}
// 분리축 검사: 겹치면 [nx, ny, 깊이] (B → A 방향) · touch 면 경계에 닿아도 겹침
function satHit(A, B, touch) {
  const dx = A.x - B.x,
    dy = A.y - B.y;
  let best = Infinity,
    nx = 0,
    ny = 0,
    bq = 0,
    q = -1;
  for (const [lx, ly] of [
    [A.c, A.s],
    [-A.s, A.c],
    [B.c, B.s],
    [-B.s, B.c],
  ]) {
    q++;
    const ra = A.hx * Math.abs(A.c * lx + A.s * ly) + A.hy * Math.abs(-A.s * lx + A.c * ly);
    const rb = B.hx * Math.abs(B.c * lx + B.s * ly) + B.hy * Math.abs(-B.s * lx + B.c * ly);
    const d = dx * lx + dy * ly,
      ov = ra + rb - Math.abs(d);
    if (touch ? ov < 0 : ov <= 0) return null;
    if (q < 2 ? ov < best : ov < best * 0.95 - 0.01) {
      best = ov;
      bq = q;
      const sg = d < 0 ? -1 : 1;
      nx = lx * sg;
      ny = ly * sg;
    } // 거의 같으면 A 의 축 (기준 면이 단계마다 바뀌지 않게)
  }
  return [nx, ny, best, bq];
}
// (0.10.1) run 의 id — run call 이름 · 없으면 파일 경로 + 그 파일에서 몇 번째 run 인지로 만든 고정 16진수 xxxx-xxxx-xxxx-xxxx (실행기 run.c 의 rt_run_id 와 같은 값)
function runIdOf(r, m) {
  if (r.name) return r.name;
  if (r._rid) return r._rid;
  let k = 0;
  for (const x of m.ast) {
    if (x === r) break;
    if (x.k === 'run') k++;
  }
  let h = 0xcbf29ce484222325n;
  const PR = 0x100000001b3n,
    MK = 0xffffffffffffffffn;
  for (const b of new TextEncoder().encode(String(m.file || '').replace(/\\/g, '/') + '#' + k)) {
    h ^= BigInt(b);
    h = (h * PR) & MK;
  }
  const x = h.toString(16).padStart(16, '0');
  return (r._rid = x.slice(0, 4) + '-' + x.slice(4, 8) + '-' + x.slice(8, 12) + '-' + x.slice(12));
}
function runIdKnown(prog, full) {
  const s = String(full),
    d = s.indexOf('.'),
    id = d < 0 ? s : s.slice(0, d);
  for (const m of prog.tasks.values()) for (const r of m.ast) if (r.k === 'run' && runIdOf(r, m) === id) return true;
  return false;
}
const usesDis = mod => Object.values(mod.uses || {}).some(l => l === 'DisPlayer' || l === 'obJector');
const BUILTINS = {
  log: { params: ['any'] },
  print: { params: ['any'] },
  wait: { params: ['int'] },
  terminate: { params: [] },
  terminateThis: { params: [] },
  sendto: { params: ['string'] },
  break: { params: [] },
  return: { params: [] },
  goTo: { params: ['int'] },
  label: { params: ['string'] },
  setup: { params: ['string'] },
  extends: { params: ['string'] },
  deBug: { params: ['string'] },
  termDebug: { params: ['string'] },
  breakRun: { params: ['string'] },
  setFps: { params: ['int'] },
  setClass: { params: ['string'] },
  hookClass: { params: ['string'] },
  runClass: { params: ['string'] },
  runLoaded: { params: ['string'] },
  belongToClass: { params: ['string'] },
  transmittToOther: { params: ['string', 'string'] },
  freezeRun: { params: ['string'] },
  reviveRun: { params: ['string'] },
  throw: { params: ['string'] },
  keyClick: { params: ['string'] },
  keyPush: { params: ['string'] },
  keyRlse: { params: ['string'] }, // 키를 누른 것처럼 (isKeyInput 에 보임)
  setJson: { params: ['string', 'json'] },
  genJson: { params: ['string', 'string'] },
  loadJson: { params: ['string', 'string'] }, // JSON 으로 담아 두고 · 파일로 저장 · 파일에서 compound 로
  timeSetUtc: { params: ['float'] },
  copyText: { params: ['string'] },
  setAlert: { params: ['string'] },
  clearAlert: { params: [] },
  getInputPermit: { params: [] },
  compClick: { params: ['string'] },
  compHold: { params: ['string'] },
  compReleaseKey: { params: ['string'] },
  moveCs: { params: ['mat12'] },
  pasteText: { params: [] },
  textInput: { params: ['bit'] },
  setInput: { params: ['string'] }, // 시간대 · 클립보드 · 글자 입력 (C 엔진과 같음)
  copyFileData: { params: ['string'] }, // 프로젝트 파일의 바이트를 data 변수로 — jaw.copyFileData("경로") as ("변수");
  overWriteFile: { params: ['any', 'string'] }, // 값의 바이트로 프로젝트 파일을 덮어씀 (genJson 과 같은 곳)
  openExFile: { params: ['string', 'string'] },
  updateExFile: { params: ['any'] },
  saveExFile: { params: ['any', 'string'] }, // 바깥 파일 열기 (고르는 창 · 종류 검사) · 연 파일에 다시 저장
  exportFile: { params: ['string', 'string'] },
  openFile: { params: ['string'] }, // 파일을 난독화해서 내려받기 · 기기의 파일을 골라 그 경로로 (난독화된 것도 풀어서 · 고를 때까지 기다림)
};
// Zerver — 밖의 프로그램 · 서버와 주고받기 (JSON Lines · sdk/bridge) · 서버 열기 (EXE) · 웹 API (check.c 의 ZER_FUNCS 와 같음)
const STORE_FUNCS = {
  set: { params: ['string', 'string', 'any'] },
  get: { params: ['string', 'string'] },
  remove: { params: ['string', 'string'] },
  keys: { params: ['string'] },
  append: { params: ['string', 'any'] },
  items: { params: ['string'] },
  clear: { params: ['string'] },
  itemsRange: { params: ['string', 'int', 'int'] },
  keysRange: { params: ['string', 'int', 'int'] },
  itemAt: { params: ['string', 'int'] },
  update: { params: ['string', 'string', 'string', 'any'] },
  flush: { params: ['string'] },
};
const STORE_Q = { has: 2, count: 1, length: 1 };
const PJ_FUNCS = {
  addTitle: { params: ['string', 'string'] },
  addText: { params: ['string', 'string'] },
  addImage: { params: ['string', 'string', 'int'] },
  addLink: { params: ['string', 'string', 'string'] },
  addButton: { params: ['string', 'string'] },
  addSpace: { params: ['int'] },
  addCanvas: { params: ['string', 'mat12'] },
  setText: { params: ['string', 'string'] },
  setColor: { params: ['string', 'color'] },
  removeItem: { params: ['string'] },
  clearPage: { params: [] },
  setPageTitle: { params: ['string'] },
  setPageColor: { params: ['color', 'color'] },
  scrollTo: { params: ['string'] },
}; // Store 의 값 (식) → 인자 수
const ZER_Q = new Set(['peerOn', 'peerMsgs', 'clients', 'ping', 'stats', 'conns']); // Zerver 의 값 (식)
const ZER_FUNCS = {
  connect: { params: ['string', 'string'] },
  spawn: { params: ['string', 'string', 'json'] },
  emit: { params: ['string', 'string', 'any'] },
  ask: { params: ['string', 'string', 'json'] },
  receive: { params: ['string'] },
  disconnect: { params: ['string'] },
  reconnect: { params: ['string'] },
  receiveFor: { params: ['string', 'any'] },
  handle: { params: ['string', 'any', 'any'] },
  host: { params: ['string', 'int'] },
  start: { params: ['string'] },
  hostTls: { params: ['string', 'int', 'string', 'string'] },
  limit: { params: ['string', 'int', 'int'] },
  route: { params: ['string', 'string'] },
  serve: { params: ['string', 'string', 'string'] },
  cors: { params: ['string', 'string'] },
  every: { params: ['string', 'string', 'int'] },
  after: { params: ['string', 'string', 'int'] },
  stopTimer: { params: ['string', 'string'] },
  reply: { params: ['string', 'int', 'any'] },
  replyErr: { params: ['string', 'int', 'string'] },
  respond: { params: ['string', 'int', 'int', 'any'] },
  setHeader: { params: ['string', 'int', 'string', 'string'] },
  emitTo: { params: ['string', 'int', 'string', 'any'] },
  get: { params: ['string'] },
  request: { params: ['string', 'string', 'any', 'string'] },
};
const isL = t => t === 'list' || t === 'compound';
// 키 이름: 소문자 · 별칭 → 기본 이름 ("Space" " " → "space", "ArrowUp" → "up" …)
const KEY_AL = {
  ' ': 'space',
  spacebar: 'space',
  return: 'enter',
  escape: 'esc',
  control: 'ctrl',
  arrowup: 'up',
  arrowdown: 'down',
  arrowleft: 'left',
  arrowright: 'right',
  shiftleft: 'shift',
  shiftright: 'shift',
  controlleft: 'ctrl',
  controlright: 'ctrl',
  altleft: 'alt',
  altright: 'alt',
  metaleft: 'meta',
  metaright: 'meta',
  numpadenter: 'enter',
};
function keyCanon(n) {
  n = String(n).toLowerCase();
  return hget(KEY_AL, n) || n;
} // 리스트처럼 다루는 형식
function assignable(to, from) {
  if (isRec(to) || isRec(from) || isFn(to) || isFn(from)) return to === from; // (0.10.1) 타입 · 함수 형식은 같은 것끼리만 (같은 서명 = 같은 글자)
  if (
    to === 'matrix' ||
    from === 'matrix' ||
    to === 'list' ||
    from === 'list' ||
    to === 'compound' ||
    from === 'compound'
  )
    return to === from; // 행렬은 크기까지 따로 확인
  if (to === 'string') return from === 'string';
  if (from === 'string') return false;
  if (to === 'int') return from === 'int' || from === 'bit';
  if (to === 'bit') return from === 'bit' || from === 'int';
  return true; // float
}
function chainOf(prog, id) {
  const a = [];
  for (let m = prog.byId.get(id); m; m = m.parentId ? prog.byId.get(m.parentId) : null) a.push(m);
  return a;
}
function resolveFunc(prog, id, n) {
  for (const m of chainOf(prog, id)) {
    const f = m.funcs && m.funcs.get(n);
    if (f) return { mod: m.name, def: f };
  }
  return null;
}
function resolveVar(prog, id, n) {
  for (const m of chainOf(prog, id)) {
    const v = m.globals && m.globals.get(n);
    if (v) return v;
  }
  return null;
}
