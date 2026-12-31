// 링크가 든 글자 → 조각 [{t, url?, col?}] (url 은 누를 때 여는 주소 · 글자는 쓴 그대로)
function linkSegs(s) {
  s = String(s);
  if (s.indexOf('\x1d') < 0) return null;
  const out = [];
  let last = 0,
    m;
  LINK_RE.lastIndex = 0;
  while ((m = LINK_RE.exec(s))) {
    if (m.index > last) out.push({ t: s.slice(last, m.index) });
    out.push({ t: m[1], url: linkHref(m[1]), col: m[2] });
    last = LINK_RE.lastIndex;
  }
  if (last < s.length) out.push({ t: s.slice(last) });
  return out;
}
function linkPlain(s) {
  return String(s).indexOf('\x1d') < 0 ? s : String(s).replace(LINK_RE, '$1');
}
// 여는 주소: 방식이 없으면 https:// · http · https · mailto 만 엶 (file: · javascript: 등은 열지 않음)
function linkHref(u) {
  if (!/^[A-Za-z][A-Za-z0-9+.-]*:/.test(u)) u = 'https://' + u;
  return /^(https?:|mailto:)/i.test(u) ? u : null;
}
function linkOpen(u) {
  if (!u) return;
  try {
    window.open(u, '_blank', 'noopener');
  } catch (e) {}
}
/* 안드로이드 앱 (jdh build apk --editor) 안: 내려받기 링크를 앱의 저장 창으로 보냄 */
if (window.JBSave && !HTMLAnchorElement.prototype.__jbs) {
  const oc = HTMLAnchorElement.prototype.click;
  HTMLAnchorElement.prototype.__jbs = 1;
  HTMLAnchorElement.prototype.click = function () {
    const h = this.href || '',
      n = this.download;
    if (n !== undefined && n !== null && /^(blob|data):/.test(h)) {
      fetch(h)
        .then(r => r.arrayBuffer())
        .then(ab => {
          const u = new Uint8Array(ab);
          let t = '';
          for (let i = 0; i < u.length; i += 32768) t += String.fromCharCode.apply(null, u.subarray(i, i + 32768));
          window.JBSave.save(n || 'file', btoa(t));
        })
        .catch(() => {});
      return;
    }
    return oc.call(this);
  };
}
function lex(src, file) {
  const toks = [];
  let i = 0,
    line = 1;
  const n = src.length;
  const push = (t, v, l, raw) => toks.push({ t, v, line: l, raw });
  while (i < n) {
    const c = src[i];
    if (c === '\n') {
      line++;
      i++;
      continue;
    }
    if (/\s/.test(c)) {
      i++;
      continue;
    }
    if (c === '/' && src[i + 1] === '/') {
      while (i < n && src[i] !== '\n') i++;
      continue;
    }
    if (c === '/' && src[i + 1] === '*') {
      const st = line;
      i += 2;
      while (i < n && !(src[i] === '*' && src[i + 1] === '/')) {
        if (src[i] === '\n') line++;
        i++;
      }
      if (i >= n) throw new JBError('주석(/* */)이 닫히지 않았습니다', st, file);
      i += 2;
      continue;
    }
    if (/[0-9]/.test(c)) {
      let j = i;
      while (j < n && /[0-9]/.test(src[j])) j++;
      let isF = false;
      if (src[j] === '.' && j + 1 < n && /[0-9]/.test(src[j + 1])) {
        isF = true;
        j++;
        while (j < n && /[0-9]/.test(src[j])) j++;
      }
      push(isF ? 'float' : 'int', Number(src.slice(i, j)), line, src.slice(i, j));
      i = j;
      continue;
    }
    if (/[\p{L}_]/u.test(c)) {
      let j = i;
      while (j < n && /[\p{L}\p{N}_]/u.test(src[j])) j++;
      const w = src.slice(i, j);
      if (TYPES.has(w) && w !== 'data') {
        // (0.10.1) 형식 낱말은 이름 자리에서는 그냥 이름 — 바로 뒤가 ( · 바로 앞이 call 이면 여기서 · 식 · 문장 머리는 dblName (lex.c 와 같음 · data 는 빼냄)
        let k = j;
        while (k < n && (src[k] === ' ' || src[k] === '\t')) k++;
        const last = toks[toks.length - 1];
        if (src[k] === '(' || (last && last.t === 'kw' && last.v === 'call')) {
          push('id', w, line);
          i = j;
          continue;
        }
        push('type', w === 'double' ? 'float' : w, line, w);
        i = j;
        continue; // raw = 원래 글자
      }
      push(KEYWORDS.has(w) ? 'kw' : TYPES.has(w) ? 'type' : 'id', w === 'double' ? 'float' : w, line);
      i = j;
      continue;
    }
    if (c === '"') {
      let j = i + 1,
        s = '';
      while (j < n && src[j] !== '"') {
        if (src[j] === '\n') throw new JBError('문자열이 닫히지 않았습니다 (")', line, file);
        if (src[j] === '\\' && (src[j + 1] === '\n' || src[j + 1] === '\r'))
          throw new JBError('문자열이 닫히지 않았습니다 (")', line, file);
        if (src[j] === '\\') {
          const e = src[j + 1];
          s += e === 'n' ? '\n' : e === 't' ? '\t' : e === undefined ? '' : e;
          j += 2;
        } else s += src[j++];
      }
      if (j >= n) throw new JBError('문자열이 닫히지 않았습니다 (")', line, file);
      push('str', s, line);
      i = j + 1;
      continue;
    }
    if (c === '[' && src[i + 1] === '[') {
      const lk = lexLink(src, i, file, line);
      if (lk) {
        push('str', lk.s, line, 'link');
        i = lk.e;
        continue;
      }
    }
    const two = src.substr(i, 2);
    if (['==', '!=', '<=', '>=', '&&', '||', '+=', '-=', '*=', '/='].includes(two)) {
      push('op', two, line);
      i += 2;
      continue;
    } // += -= *= /= = 복합 대입 (0.10.0b)
    if ('+-*/%<>=!()[]{};,.|'.includes(c)) {
      push('op', c, line);
      i++;
      continue;
    }
    throw new JBError(`알 수 없는 문자입니다: ${c}`, line, file);
  }
  push('eof', '', line);
  return toks;
}

/* ---------- parser ---------- */
// kind: 'jb' (코드 파일) | 'jbl' (라이브러리 파일)
