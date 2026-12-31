// 새 파일/폴더가 만들어질 위치: 폴더를 선택했으면 그 안, 아니면 최상위
function createBase() {
  return exs.selType === 'dir' ? exs.sel : '';
}
function updateWhere() {
  const w = $('#exwhere');
  if (exs.mode === 'newfile' || exs.mode === 'newdir') {
    const b = createBase();
    w.hidden = false;
    w.innerHTML =
      '만들 위치: <b>' + (b ? esc(b) + '/' : '최상위 (/)') + '</b> — 이름만 쓰면 이 위치, 앞에 / 를 붙이면 최상위 기준';
  } else w.hidden = true;
}
// 새 파일의 유형 — 고르면 이름 칸의 확장자가 바뀜 · 확장자 없이 쓰면 고른 유형 (네이티브 jbdev 의 FTYPE 과 같은 목록)
const FTYPES = [
  ['.jb', 'JawBreaker'],
  ['.jbl', 'JawBreaker 라이브러리'],
  ['.c', 'C'],
  ['.cpp', 'C++'],
  ['.h', 'C · C++ 헤더'],
  ['.cs', 'C#'],
  ['.js', 'JavaScript'],
  ['.ts', 'TypeScript'],
  ['.py', 'Python'],
  ['.json', 'JSON'],
  ['.txt', '텍스트'],
  ['.md', 'Markdown'],
  ['.bat', '배치 파일'],
];
function typeSel(def) {
  const sel = $('#extype');
  sel.replaceChildren(
    ...FTYPES.map(([x, n], i) => {
      const o = document.createElement('option');
      o.value = x;
      o.textContent = `${tr(n)} (${x})`;
      if (i === def) o.selected = true;
      return o;
    }),
  );
  sel.onchange = () => {
    const inp = $('#exin');
    const v = inp.value.trim();
    if (v && /\.[A-Za-z0-9]+$/.test(baseOf(v))) inp.value = v.replace(/\.[A-Za-z0-9]+$/, sel.value);
    inp.focus();
  };
}
function startForm(mode) {
  exs.mode = mode;
  exs.confirm = false;
  resetDelBtn();
  exMsg('');
  const f = $('#exform'),
    inp = $('#exin');
  $('#extype').hidden = mode !== 'newfile';
  if (mode === 'newfile') typeSel(createBase().split('/')[0] === 'lib' ? 1 : 0);
  if (mode === 'newfile' || mode === 'newdir') {
    inp.value = '';
    inp.placeholder = mode === 'newfile' ? '이름.jb  (lib 안에서는 .jbl)' : '폴더 이름';
  } else if (mode === 'move') {
    if (!exs.sel) {
      exMsg('이름·이동할 파일이나 폴더를 먼저 선택하십시오');
      exs.mode = null;
      return;
    }
    if (exs.sel === 'lib' || (isJbsRoot(exs.sel) && false)) {
      exMsg('lib 폴더는 이름을 바꾸거나 옮길 수 없습니다');
      exs.mode = null;
      return;
    }
    inp.value = exs.sel;
    inp.placeholder = '새 경로 (예: tools/new.jb)';
  }
  f.hidden = false;
  updateWhere();
  inp.focus();
  inp.setSelectionRange(inp.value.length, inp.value.length);
}
function cancelForm() {
  exs.mode = null;
  $('#exform').hidden = true;
  $('#exwhere').hidden = true;
}
function resetDelBtn() {
  clearTimeout(exs.t);
  $('#exdel').textContent = '삭제';
  $('#exdel').classList.remove('primary');
}
function afterMove(map) {
  for (const [a, b] of map) {
    const i = openTabs.indexOf(a);
    if (i >= 0) openTabs[i] = b;
    if (active === a) active = b;
    if (exs.sel === a) exs.sel = b;
  }
}
function submitExForm() {
  const mode = exs.mode;
  if (!mode) return;
  const raw = $('#exin').value.trim();
  if (!raw) {
    exMsg('이름을 입력하십시오');
    return;
  }
  const isNew = mode === 'newfile' || mode === 'newdir';
  const base = isNew && !/^[\/\\]/.test(raw) ? createBase() : '';
  const n = normPath((base ? base + '/' : '') + raw);
  if (n === null) {
    exMsg('프로젝트 폴더 밖으로 나갈 수 없습니다 (..)');
    return;
  }
  if (mode === 'newdir') {
    const r = fsCreate(n, true);
    if (r.err) {
      exMsg(r.err);
      return;
    }
    exs.openDirs.add(n);
    for (let d = dirOf(n); d; d = dirOf(d)) exs.openDirs.add(d);
    exs.sel = n;
    exs.selType = 'dir';
    cancelForm();
    renderExplorer();
    exMsg(`폴더 만듦: ${n}/`, true);
  } else if (mode === 'newfile') {
    let p = n;
    if (!/\.[A-Za-z0-9]+$/.test(baseOf(p))) p += $('#extype').value || (p.split('/')[0] === 'lib' ? '.jbl' : '.jb'); // 확장자를 쓰지 않았을 때만 — 고른 유형
    const r = fsCreate(p, false);
    if (r.err) {
      exMsg(r.err);
      return;
    }
    for (let d = dirOf(p); d; d = dirOf(d)) exs.openDirs.add(d);
    cancelForm();
    openFile(p);
    renderExplorer();
    exMsg(`파일 만듦: ${p}`, true); // 선택은 그대로 → 같은 위치에 연속 생성
  } else if (mode === 'move') {
    const from = exs.sel,
      isD = exs.selType === 'dir';
    let to = n;
    if (!isD && !realExt(to)) to += '.' + realExt(from); // 확장자를 안 쓰면 원래 확장자 그대로
    const r = fsMove(from, to);
    if (r.err) {
      exMsg(r.err);
      return;
    }
    afterMove(r.map);
    if (isD) {
      exs.sel = to;
      for (let d = dirOf(to); d; d = dirOf(d)) exs.openDirs.add(d);
      exs.openDirs.add(to);
    }
    cancelForm();
    renderTabs();
    renderPath();
    renderExplorer();
    persist();
    exMsg(`${from} → ${to}`, true);
  }
}
$('#exok').onclick = submitExForm;
$('#excancel').onclick = cancelForm;
$('#exin').addEventListener('keydown', e => {
  if (e.key === 'Escape') {
    e.stopPropagation();
    cancelForm();
  } else if (e.key === 'Enter' && !e.isComposing) {
    e.preventDefault();
    submitExForm();
  }
});
document.querySelectorAll('[data-ex]').forEach(
  b =>
    (b.onclick = () => {
      const m = b.dataset.ex;
      if (m !== 'del') {
        startForm(m);
        return;
      }
      cancelForm();
      if (!exs.sel) {
        exMsg('삭제할 파일이나 폴더를 먼저 선택하십시오');
        return;
      }
      if (!exs.confirm) {
        exs.confirm = true;
        b.textContent = '정말 삭제?';
        b.classList.add('primary');
        exMsg(
          `'${exs.sel}' ${exs.selType === 'dir' ? '폴더와 안의 모든 파일을' : '파일을'} 지웁니다. 한 번 더 누르면 삭제`,
        );
        exs.t = setTimeout(() => {
          exs.confirm = false;
          resetDelBtn();
          exMsg('');
        }, 3000);
        return;
      }
      const target = exs.sel;
      const r = fsDelete(target);
      exs.confirm = false;
      resetDelBtn();
      if (r.err) {
        exMsg(r.err);
        return;
      }
      for (const f of r.removed) closeTabSilent(f);
      exs.sel = '';
      exs.selType = '';
      if (!isFileP(active) && !isDoc(active)) openFile(openTabs[0] || Object.keys(files).find(isJbsRoot));
      renderTabs();
      renderPath();
      renderExplorer();
      exMsg(`삭제됨: ${target}`, true);
    }),
);
function closeTabSilent(f) {
  const i = openTabs.indexOf(f);
  if (i >= 0) openTabs.splice(i, 1);
  if (active === f) {
    const nx = openTabs.find(isFileP) || Object.keys(files).find(isJbsRoot);
    if (nx) openFile(nx);
    else {
      active = nx;
      ta.value = '';
      render();
    }
  } // 다음 탭은 openFile 로 (이미지 미리보기 · 읽기 전용도 맞게)
}
$('#exclose').onclick = closeExplorer;
$('#exback').onclick = closeExplorer;
document.addEventListener('keydown', e => {
  if (e.key === 'Escape' && $('#modal').hidden && !$('#explorer').hidden && !exs.mode) closeExplorer();
});

