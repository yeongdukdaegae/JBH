function contUI() {
  const o = lastZip ? null : readLegacy();
  $('#st-cont').hidden = !lastZip && !o;
  if (lastZip) $('#st-cont-info').textContent = lastZip.name;
  else if (o)
    $('#st-cont-info').textContent = [
      projName(o.files) || '(이름 없음)',
      '예전 브라우저 저장본 · 파일로 저장하십시오',
    ].join(' · ');
}
$('#st-cont').onclick = async () => {
  if (lastZip) {
    const h = lastZip;
    try {
      if (
        h.queryPermission &&
        (await h.queryPermission({ mode: 'readwrite' })) !== 'granted' &&
        (!h.requestPermission || (await h.requestPermission({ mode: 'readwrite' })) !== 'granted')
      )
        throw new Error('파일을 열 권한이 없습니다');
      await handleImport([await h.getFile()], 'start', [h]);
    } catch (e) {
      startMsg('✖ ' + h.name + ' 을(를) 열지 못했습니다: ' + (e.message || e) + ' — 불러오기로 다시 여십시오');
    }
    return;
  }
  const o = readLegacy();
  if (!o) return;
  applyProject(o.files, o.dirs || []);
  dropLegacy(); // 브라우저에서 지우고, 저장하면 파일로
  addLog(
    '📦 예전 버전이 브라우저에 남긴 프로젝트를 꺼냈습니다 — 브라우저에서는 지웠으니 💾 저장으로 파일에 저장하십시오',
    'sys',
  );
};
$('#st-new').onclick = () => {
  $('#st-btns').hidden = true;
  $('#st-form').hidden = false;
  startMsg('');
  $('#st-name').value = '';
  $('#st-ex').checked = false;
  $('#st-kind').value = 'prog';
  $('#st-exl').hidden = false;
  $('#st-name').focus();
};
/*LITE-START*/ {
  const k = $('#st-kind');
  k.closest('label') ? (k.closest('label').hidden = true) : null;
  k.hidden = true;
  const l = document.querySelector('label[for="st-kind"]');
  if (l) l.hidden = true;
} /*LITE-END*/ // Lite: 새 서버 없음 (온라인 기능 없음)
$('#st-kind').onchange = () => {
  $('#st-exl').hidden = $('#st-kind').value !== 'prog';
}; // 서버에는 예제 선택이 없음
$('#st-cancel').onclick = () => {
  $('#st-form').hidden = true;
  $('#st-btns').hidden = false;
  startMsg('');
};
let making = false;
async function makeProject() {
  if (making) return;
  making = true;
  try {
    if (!(await confirmReplace('새 프로젝트 만들기'))) return;
    const k = $('#st-kind').value,
      p =
        k === 'prog'
          ? newProjectFiles($('#st-name').value, $('#st-ex').checked)
          : newServerFiles($('#st-name').value, k);
    applyProject(p.files, p.dirs);
    await linkZip(true); // 저장할 zip 을 고르고 처음 상태를 씀 (파일에 직접 못 쓰는 곳은 zip 을 내려받음)
  } catch (e) {
    startMsg('✖ 프로젝트를 만들지 못했습니다: ' + ((e && e.message) || e));
  } finally {
    making = false;
  }
}
$('#st-make').onclick = makeProject;
zipRestore();
$('#st-name').addEventListener('keydown', e => {
  if (e.key === 'Enter' && !e.isComposing) {
    e.preventDefault();
    makeProject();
  }
});
$('#st-open').onclick = () => pickImport('start');
$('#st-dir').onclick = () => pickImport('start', true);

// 끌어다 놓기 (시작 화면 · 에디터 모두)
let dragN = 0;
addEventListener('dragenter', e => {
  if (e.dataTransfer && [...e.dataTransfer.types].includes('Files')) {
    dragN++;
    $start.classList.add('drop');
  }
});
addEventListener('dragleave', () => {
  if (--dragN <= 0) {
    dragN = 0;
    $start.classList.remove('drop');
  }
});
addEventListener('dragover', e => {
  if (e.dataTransfer && [...e.dataTransfer.types].includes('Files')) e.preventDefault();
});
addEventListener('drop', e => {
  if (!e.dataTransfer || !e.dataTransfer.files.length) return;
  e.preventDefault();
  dragN = 0;
  $start.classList.remove('drop');
  if (!$modal.hidden) return;
  importDir = projectOpen && !$('#explorer').hidden && exs.selType === 'dir' ? exs.sel : ''; // 끌어다 놓아도 선택한 폴더 안에
  handleImport(e.dataTransfer.files, projectOpen ? 'project' : 'start');
});

/* ----- 프로젝트 메뉴 (☰) ----- */
const $menu = $('#menu');
function closeMenu() {
  $menu.hidden = true;
}
$('#menubtn').onclick = e => {
  e.stopPropagation();
  $menu.hidden = !$menu.hidden;
  $('#runask-l').textContent = runAutoSave()
    ? '실행 전 저장: 항상 저장 (누르면 묻기)'
    : '실행 전 저장: 묻기 (누르면 항상 저장)';
};
document.addEventListener('click', e => {
  if (!$menu.hidden && !$menu.contains(e.target)) closeMenu();
});
document.addEventListener('keydown', e => {
  if (e.key === 'Escape' && !$menu.hidden) closeMenu();
});
$menu.querySelectorAll('[data-m]').forEach(
  b =>
    (b.onclick = () => {
      closeMenu();
      switch (b.dataset.m) {
        case 'newfile':
          openExplorer('newfile');
          break;
        case 'import':
          pickImport('project');
          break;
        case 'importdir':
          pickImport('project', true);
          break;
        case 'export':
          exportCurrent();
          break;
        case 'ziplink':
          if (zipHandle) unlinkZip();
          else if (canLinkZip()) linkZip(false);
          else {
            addLog(
              '📦 이 브라우저는 파일에 직접 쓸 수 없어, 저장할 때마다 zip 을 새 파일로 내려받습니다 (Chrome · Edge · Android Chrome 에서 HTML 파일을 직접 열면 같은 zip 에 바로 저장됨)',
              'sys',
            );
            showPanel('log');
          }
          break;
        case 'html':
          exportHtml();
          break;
        case 'exe':
          exportExe();
          break;
        case 'apk':
          exportApk();
          break;
        case 'save':
          saveNow();
          break;
        case 'savefile':
          download(baseOf(active), getContent(active));
          break;
        case 'home':
          showStart();
          break;
        case 'settings':
          openSettings();
          break;
        case 'runask':
          try {
            runAutoSave() ? localStorage.removeItem(LSR) : localStorage.setItem(LSR, '1');
          } catch (e) {}
          toast(runAutoSave() ? '실행할 때 묻지 않고 저장합니다' : '실행할 때 저장할지 묻습니다');
          break;
      }
    }),
);
/*DEV-START*/ {
  // ☰ 메뉴 「라이브러리 불러오기 (.jbx)」 — 신뢰 확인을 거쳐 lib/ 에
  const b = document.createElement('button');
  b.id = 'm-importlib';
  b.innerHTML = '<span class="mi">🧩</span><span>라이브러리 불러오기 (.jbx)</span>';
  $menu.querySelector('[data-m="importdir"]').after(b);
  const inp = document.createElement('input');
  inp.type = 'file';
  inp.accept = '.jbx';
  inp.multiple = true;
  inp.hidden = true;
  inp.id = 'jbxin';
  document.body.appendChild(inp);
  b.onclick = () => {
    closeMenu();
    if (!projectOpen) return;
    inp.value = '';
    inp.click();
  };
  inp.onchange = async () => {
    for (const f of [...inp.files])
      await jbxImport(f.name, bytesToDataUrl(f.name, new Uint8Array(await f.arrayBuffer())));
  };
} /*DEV-END*/
document.querySelectorAll('[data-act]').forEach(
  b =>
    (b.onclick = () => {
      const a = b.dataset.act;
      if (a === 'import') pickImport('project');
      else if (a === 'html') exportHtml();
      else if (a === 'exe') exportExe();
      else if (a === 'apk') exportApk();
      else exportCurrent();
    }),
);
if (coarse) document.querySelectorAll('.menu .dironly').forEach(b => (b.hidden = true));

/* ----- init ----- */
applyLang();
JBMEM.set(ramCfg()); // 램 한도 (설정)
$('#st-set').onclick = openSettings;
showStart();
