let importCtx = 'start';
let importDir = ''; // 파일 · 폴더 관리에서 폴더를 선택한 채 불러오면 그 폴더 안에
function pickImport(ctx, dir) {
  /*DEV-START*/ if (NATIVE && (ctx === 'start' || dir)) {
    NATIVE.postMessage({ op: 'open' });
    return;
  } /*DEV-END*/
  importCtx = ctx;
  importDir = ctx === 'project' && !$('#explorer').hidden && exs.selType === 'dir' ? exs.sel : '';
  if (!dir && typeof window.showOpenFilePicker === 'function') {
    // 되는 곳: 파일을 직접 열어서 (zip 이면 그 zip 에 바로 저장)
    window.showOpenFilePicker({ multiple: true }).then(
      async hs => {
        const fs = await Promise.all(hs.map(h => h.getFile()));
        handleImport(fs, ctx, hs);
      },
      e => {
        if (e && e.name === 'AbortError') return;
        const el = $('#filein');
        el.value = '';
        el.click(); // 파일 창을 못 열면 예전 방식
      },
    );
    return;
  }
  const el = dir ? $('#dirin') : $('#filein');
  el.value = '';
  el.click();
}
$('#filein').addEventListener('change', e => handleImport(e.target.files, importCtx));
$('#dirin').addEventListener('change', e => handleImport(e.target.files, importCtx));

/* ----- 알림 · 중간 저장 · HTML 내보내기 ----- */
let toastT = null;
function toast(t, err) {
  const el = $('#toast');
  el.textContent = t;
  el.classList.toggle('err', !!err);
  el.classList.add('on');
  clearTimeout(toastT);
  toastT = setTimeout(() => el.classList.remove('on'), 1800);
}
async function saveNow() {
  if (!projectOpen) return;
  if (!isDoc(active) && !isImg(active) && Object.hasOwn(files, active)) files[active] = ta.value;
  const ok = await flushSave(); // 성공 알림은 파일을 쓴 쪽에서 · 실패하면 저장 안 됨 표시가 남음
  if (!ok && isDirty() && !LINT_BLOCKED) toast('저장되지 않았습니다 — 파일을 갱신하지 못했습니다', true);
}
$('#savenow').onclick = saveNow;
document.addEventListener('keydown', e => {
  if ((e.ctrlKey || e.metaKey) && !e.shiftKey && !e.altKey && (e.key === 's' || e.key === 'S' || e.code === 'KeyS')) {
    e.preventDefault();
    if (projectOpen && $('#modal').hidden) saveNow();
  }
});
function codeBetween(a, b) {
  const src = [...document.scripts].map(x => x.textContent).find(t => t.includes(a)) || '';
  const i = src.indexOf(a),
    j = src.indexOf(b);
  return i < 0 || j < 0 ? '' : src.slice(i, j + b.length);
}
const noClose = t => t.replace(/<\/(script)/gi, '<\\/$1');
// 내보낸 실행 파일용 번역: 한국어가 아닐 때만 지금 언어의 사전을 넣음 (한국어면 아무것도 넣지 않음)
function i18nRunner() {
  if (LANG === 'ko') return 'const tr=s=>s;';
  return [
    'const LANG=' + JSON.stringify(LANG) + ';',
    'const HAS_KO=/[\\uac00-\\ud7a3]/;',
    'let I18N_EXACT=null,I18N_PAT=null;',
    'const I18N_RUN=' + JSON.stringify(i18nPairs()) + ';',
    'const i18nPairs=()=>I18N_RUN;',
    i18nBuild.toString(),
    tr.toString(),
  ].join('\n');
}
async function exportHtml() {
  /*DEV-START*/ await jbxHashAll(); /*DEV-END*/
  let pj, main;
  try {
    pj = readProject(files);
  } catch (e) {
    handleErr(e);
    return;
  }
  main = normPath(pj.main || '') || 'main.jb';
  if (!isFileP(main)) {
    addLog(`✖ 실행할 main 파일이 없습니다: ${main} (project.jbs 의 main = 을 확인하십시오)`, 'err');
    setPanelOpen(true);
    showPanel('log');
    return;
  }
  // 내보내기 전에 오류가 없는지 확인
  try {
    buildProgram(files, main);
  } catch (e) {
    addLog('✖ 오류가 있어 HTML 로 내보내지 않았습니다', 'err');
    handleErr(e);
    return;
  }
  const html = gameHtml(pj, main);
  const fn = safeName(pj.name) + '.html';
  downloadBlob(fn, new Blob([html], { type: 'text/html;charset=utf-8' }));
  const usesDis = /\b[Uu]se\s+DisPlayer\b/.test(
    Object.keys(files)
      .map(f => files[f])
      .join('\n'),
  );
  addLog(
    `🌐 ${fn} 내보냄 — 열면 ${main} 이(가) 바로 실행됩니다 (${usesDis ? '게임 화면만 · 디버그 로그 · 닫기 버튼 없음' : '화면을 쓰지 않아 아무것도 보이지 않음 — print 는 브라우저 콘솔로'})`,
    'sys',
  );
  toast('🌐 ' + fn + ' 내보냄');
}
// 게임 HTML 한 파일 (HTML 내보내기 · APK 의 assets/index.html)
const SRV_SIDE = /(^|\/)(node_modules|__pycache__)\/|\.(js|mjs|cjs|ts|py|pyc|bat|cmd)$/i;
function gameHtml(pj, main) {
  const core = codeBetween('/*CORE-START*/', '/*CORE-END*/');
  const disCode = codeBetween('/*DISUI-START*/', '/*DISUI-END*/');
  const disCss = ([...document.querySelectorAll('style')]
    .map(x => x.textContent)
    .join('\n')
    .match(/\/\*DISCSS-START\*\/[\s\S]*?\/\*DISCSS-END\*\//) || [''])[0];
  const disEl = $('#display').cloneNode(true);
  disEl.hidden = true;
  disEl.removeAttribute('style');
  delete disEl.dataset.objects;
  disEl.querySelector('#dislogo').hidden = false;
  disEl.querySelector('.dis-top').remove(); // 닫기(✕) 줄 없음 — 화면 전체가 게임
  const tpl = $('#runtpl').innerHTML;
  const runjs = $('#runjs').textContent.replace('/*__DISUI__*/', disCode);
  const gf = {};
  for (const k in files) if (!SRV_SIDE.test(k)) gf[k] = files[k]; // 서버 쪽 (server.js · .py · .bat) 은 게임에 넣지 않음 (jdh 의 srvSide 와 같음)
  const data = { name: pj.name || '', main, files: gf };
  /*DEV-START*/ {
    const g = jbxExportGrant('files');
    if (g.length) data.extGrant = g;
    const n = jbxExportGrant('net');
    if (n.length) data.extNet = n;
  } // files.read: 에디터에서 허락한 라이브러리는 내보낸 게임에서도 허락 (만든 사람이 고른 것)/*DEV-END*/
  const html =
    '<!doctype html>\n<html lang="ko">\n<head>\n<meta charset="utf-8">\n' +
    '<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">\n' +
    '<title>' +
    esc(pj.name || 'Jawbreaker') +
    '</title>\n<!-- Jawbreaker 1.2 에서 내보낸 실행 파일 -->\n' +
    '<style>\n' +
    disCss +
    '\n</style>\n</head>\n<body>\n' +
    tpl +
    '\n' +
    disEl.outerHTML +
    '\n<script>\n' +
    noClose(core) +
    '\nconst PROJECT=' +
    JSON.stringify(data).replace(/</g, '\\u003c') +
    ';\nJBMEM.set(' +
    JSON.stringify(ramCfg()) +
    ');   // 램 한도 (설정)\n' +
    noClose(i18nRunner()) +
    '\n' +
    noClose(runjs) +
    '\n<\/script>\n</body>\n</html>\n';
  return html;
}
/*JBEXPORT-START*/
/* ===================== EXE · APK 변환 (외부 도구 없이 브라우저에서) =====================
   EXE: Jawbreaker C 판 실행기 (Windows x64 · SDL2 정적 링크 · 한 파일) 끝에 프로젝트 파일을 붙임 → 실행하면 그 프로젝트를 바로 실행
        묶음: "JBPK" u32 개수 · (u32 경로 길이 · 경로 · u32 크기 · 내용)… · u64 묶음 시작 위치 · "JBPAYLD1"
   APK: WebView 실행기 (classes.dex · resources.arsc · 아이콘) + HTML 내보내기와 같은 게임 파일 (assets/index.html)
        AndroidManifest.xml 은 여기서 바이너리 XML 로 만들고 · zip (resources.arsc 는 압축 없이 4 바이트 정렬) · APK 서명 v2 (RSA 2048 · SHA-256)
        서명 키는 이 브라우저에 저장 (같은 키로 서명해야 기기에 설치된 앱 위에 업데이트로 설치됨) — 키 파일로 내보내고 가져올 수 있음 */
