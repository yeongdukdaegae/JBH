function jsonErr(t) {
  // JSON 을 읽어 봄 → {at, msg} | null (어디서 틀렸는지 — 브라우저의 JSON.parse 문구에는 위치가 없을 수 있음)
  let i = 0;
  const ws = () => {
      while (i < t.length && ' \t\r\n'.includes(t[i])) i++;
    },
    bad = m => {
      throw { at: i, msg: m };
    };
  const str = () => {
    i++;
    while (i < t.length && t[i] !== '"') {
      if (t[i] === '\n') bad('문자열이 그 줄에서 닫히지 않았습니다');
      if (t[i] === '\\') i++;
      i++;
    }
    if (i >= t.length) bad('문자열이 닫히지 않았습니다');
    i++;
  };
  const val = () => {
    ws();
    const c = t[i];
    if (c === '{') {
      i++;
      ws();
      if (t[i] === '}') {
        i++;
        return;
      }
      for (;;) {
        ws();
        if (t[i] !== '"') bad('이름 (따옴표 글자) 이 필요합니다');
        str();
        ws();
        if (t[i] !== ':') bad("':' 이 필요합니다");
        i++;
        val();
        ws();
        if (t[i] === ',') {
          i++;
          continue;
        }
        if (t[i] === '}') {
          i++;
          return;
        }
        bad("',' 나 '}' 가 필요합니다");
      }
    }
    if (c === '[') {
      i++;
      ws();
      if (t[i] === ']') {
        i++;
        return;
      }
      for (;;) {
        val();
        ws();
        if (t[i] === ',') {
          i++;
          continue;
        }
        if (t[i] === ']') {
          i++;
          return;
        }
        bad("',' 나 ']' 가 필요합니다");
      }
    }
    if (c === '"') return str();
    const m = /^(-?(0|[1-9]\d*)(\.\d+)?([eE][+-]?\d+)?|true|false|null)/.exec(t.slice(i, i + 400));
    if (m) {
      i += m[0].length;
      return;
    }
    bad(i >= t.length ? '값이 필요한데 파일이 끝났습니다' : '값이 필요합니다');
  };
  try {
    val();
    ws();
    if (i < t.length) bad('값 뒤에 남는 글자가 있습니다');
    return null;
  } catch (e) {
    if (e && e.msg) return e;
    throw e;
  }
}
function langCheck(path, text) {
  // 다른 언어 파일 → {line,msg} | null (검사하지 않는 파일도 null)
  const m = hlModeOf(path);
  if (m === 'json') {
    const t2 = text.replace(/^\uFEFF/, ''),
      e = jsonErr(t2);
    return e && { line: t2.slice(0, e.at).split('\n').length, msg: 'JSON: ' + e.msg };
  }
  if (m === 'js') return /\.ts$/i.test(path) ? brCheck(text, 'c') : jsSyntax(text); // TypeScript 는 타입 표기가 있어 괄호 짝만
  if (m === 'c' || m === 'cpp' || m === 'cs') return brCheck(text, 'c');
  if (m === 'py') return brCheck(text, 'p');
  return null;
}
const LINT_LAST = new Map();
let lintT = 0,
  LINT_BLOCKED = false;
// (0.10.0) JB 실시간 검사 (사용자: 「세미콜론 같은 문제는 걸고 넘어져 · 오류 난 줄은 빨갛게 · 저장을 아예 막아」) — 고치는 글로 그 파일을 실행할 때와 같게 검사
//   .jb = 그 파일을 main 으로 (pickMain 이 연 파일을 실행하는 것과 같음) · .jbl = 문법만 · 다른 파일 (라이브러리 등) 의 오류는 그 파일 것이 아님
function jbLint(path, text) {
  const f2 = Object.assign({}, files);
  f2[path] = text;
  try {
    if (/\.jbl$/.test(path)) parse(lex(text, path), path, 'jbl');
    else buildProgram(f2, path);
    return null;
  } catch (e) {
    if (e instanceof JBError && e.file === path) return { line: e.line || 1, msg: e.message };
    return null;
  }
}
function lintNow() {
  if (!active || isDoc(active) || !Object.hasOwn(files, active)) return;
  const r = hlModeOf(active) === 'jb' ? jbLint(active, ta.value) : langCheck(active, ta.value),
    key = r ? r.line + ' ' + r.msg : '';
  errLine = r ? r.line : 0;
  render();
  if (LINT_LAST.get(active) === key) return;
  const had = LINT_LAST.has(active) && LINT_LAST.get(active);
  LINT_LAST.set(active, key);
  if (r) addLog(`✖ ${active}:${r.line}  ${r.msg}`, 'err');
  else if (had) addLog(`✔ ${active} — 문법 문제 없음`, 'sys');
}
function onInput() {
  histRec();
  if (!isDoc(active) && !isImg(active) && Object.hasOwn(files, active)) {
    files[active] = ta.value;
    persist();
  }
  errLine = 0;
  render();
  // (0.10.2) 빨간 줄 검사는 저장할 때만 (flushSave · 전에는 타이핑 0.7 초 뒤)
}
ta.addEventListener('input', onInput);
ta.addEventListener('beforeinput', e => {
  // 메뉴 · 휴대폰의 되돌리기도 같은 기록으로
  if (e.inputType === 'historyUndo') {
    e.preventDefault();
    undo();
  } else if (e.inputType === 'historyRedo') {
    e.preventDefault();
    redo();
  }
});
$('#undo').onclick = () => undo();
$('#redo').onclick = () => redo();
for (const b of [$('#undo'), $('#redo')]) b.addEventListener('mousedown', e => e.preventDefault()); // 편집기 커서를 그대로 둠
ta.addEventListener('keydown', e => {
  if (ta.readOnly) return;
  if ((e.ctrlKey || e.metaKey) && !e.altKey && !e.isComposing) {
    // 되돌리기 · 다시 하기 (브라우저 기본 대신 파일마다의 기록)
    const k = e.key.toLowerCase();
    if (k === 'z') {
      e.preventDefault();
      e.shiftKey ? redo() : undo();
      return;
    }
    if (k === 'y') {
      e.preventDefault();
      redo();
      return;
    }
  }
  if (acKey(e)) return;
  if (e.key === 'Tab') {
    e.preventDefault();
    ins('    ');
  } else if (e.key === 'Enter' && !e.isComposing && !e.shiftKey) {
    // 자동 들여쓰기: 윗줄을 따라감 · '{' 로 끝나면 한 단계 더 · '{|}' 사이면 세 줄로 벌림
    const s = ta.selectionStart,
      v = ta.value,
      ls = v.lastIndexOf('\n', s - 1) + 1;
    const line = v.slice(ls, s),
      ind = line.match(/^[ \t]*/)[0];
    const open = /\{\s*$/.test(line),
      extra = open ? '    ' : '';
    e.preventDefault();
    if (open && ta.selectionEnd === s && /^[ \t]*\}/.test(v.slice(s))) {
      const rest = v.slice(s).match(/^[ \t]*/)[0].length; // '}' 앞의 빈칸은 지우고 다시 맞춤
      ta.setSelectionRange(s, s + rest);
      ins('\n' + ind + extra + '\n' + ind);
      const c = s + 1 + ind.length + extra.length;
      ta.setSelectionRange(c, c);
    } else ins('\n' + ind + extra);
  } else if (
    e.key === '}' &&
    !e.isComposing &&
    !e.ctrlKey &&
    !e.metaKey &&
    !e.altKey &&
    ta.selectionStart === ta.selectionEnd
  ) {
    // 줄 첫머리의 '}' 는 한 단계 내어씀
    const s = ta.selectionStart,
      v = ta.value,
      ls = v.lastIndexOf('\n', s - 1) + 1,
      before = v.slice(ls, s);
    if (before.length && /^[ \t]+$/.test(before)) {
      const cut = before.endsWith('\t') ? 1 : Math.min(4, before.length - before.trimEnd().length);
      e.preventDefault();
      ta.setSelectionRange(s - cut, s);
      ins('}');
    }
  }
});
function ins(t) {
  ta.focus();
  if (!document.execCommand('insertText', false, t)) {
    ta.setRangeText(t, ta.selectionStart, ta.selectionEnd, 'end');
    onInput();
  }
}
