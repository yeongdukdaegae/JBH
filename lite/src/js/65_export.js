/*JBEXPORT-END*/
/* ----- EXE · APK 변환 ----- */
const EXE_NOT = /\.(webp|m4a)$/i; // C 판 실행기가 읽지 못하는 형식
function exeRuntime() {
  const t = $('#jbrt-win');
  return t ? t.textContent.trim() : '';
}
function apkTpl() {
  try {
    return JSON.parse($('#jbapk-tpl').textContent);
  } catch (e) {
    return null;
  }
}
// 내보내기 전 확인 (main · 오류) — 성공하면 {pj, main}
function exportCheck(what) {
  let pj;
  try {
    pj = readProject(files);
  } catch (e) {
    handleErr(e);
    return null;
  }
  const main = normPath(pj.main || '') || 'main.jb';
  if (!isFileP(main)) {
    addLog(`✖ 실행할 main 파일이 없습니다: ${main} (project.jbs 의 main = 을 확인하십시오)`, 'err');
    setPanelOpen(true);
    showPanel('log');
    return null;
  }
  try {
    buildProgram(files, main);
  } catch (e) {
    addLog(`✖ 오류가 있어 ${what} 로 내보내지 않았습니다`, 'err');
    handleErr(e);
    return null;
  }
  return { pj, main };
}
let exporting = false;
// 변환 창의 입력 칸
function mkForm() {
  const form = document.createElement('div');
  form.className = 'mform';
  const row = (label, el) => {
    const l = document.createElement('label');
    const s = document.createElement('span');
    s.textContent = label;
    l.append(s, el);
    form.appendChild(l);
    return el;
  };
  const inp = (v, ph) => {
    const e = document.createElement('input');
    e.value = v;
    e.placeholder = ph || '';
    e.autocomplete = 'off';
    e.spellcheck = false;
    e.setAttribute('autocapitalize', 'off');
    return e;
  };
  const sel = (opts, v) => {
    const e = document.createElement('select');
    for (const [val, t] of opts) {
      const o = document.createElement('option');
      o.value = val;
      o.textContent = t;
      e.appendChild(o);
    }
    e.value = v;
    if (e.selectedIndex < 0) e.selectedIndex = 0;
    return e;
  };
  const err = document.createElement('div');
  err.className = 'merr';
  return { form, row, inp, sel, err };
}
// 아이콘으로 쓸 수 있는 프로젝트 그림 · 고르기 칸
const ICON_EXT = /\.(png|jpe?g|gif|webp|bmp)$/i;
function iconSel(F, cur) {
  const imgs = Object.keys(files)
    .filter(f => ICON_EXT.test(f))
    .sort();
  return F.row(
    '아이콘 (프로젝트의 그림)',
    F.sel(
      [['', '기본 아이콘'], ...imgs.map(p => [p, p])],
      cur && imgs.includes(cur) ? cur : imgs.find(p => /(^|\/)icon\.(png|jpe?g|webp|gif|bmp)$/i.test(p)) || '',
    ),
  );
}
// 그림을 s×s 정사각형에 비율 유지로 (작은 그림 = 도트 그대로 키움 · 큰 그림 = 부드럽게 줄임) → RGBA
async function iconBitmap(path) {
  return createImageBitmap(new Blob([dataUrlToBytes(files[path])]));
}
function iconRender(bmp, s) {
  let cur = bmp,
    cw = bmp.width,
    ch = bmp.height;
  const sc = Math.min(s / cw, s / ch),
    tw = Math.max(1, Math.round(cw * sc)),
    th = Math.max(1, Math.round(ch * sc));
  while (cw / 2 >= tw && ch / 2 >= th) {
    const c = document.createElement('canvas');
    c.width = Math.ceil(cw / 2);
    c.height = Math.ceil(ch / 2);
    const x = c.getContext('2d');
    x.imageSmoothingQuality = 'high';
    x.drawImage(cur, 0, 0, c.width, c.height);
    cur = c;
    cw = c.width;
    ch = c.height;
  }
  const c = document.createElement('canvas');
  c.width = c.height = s;
  const x = c.getContext('2d');
  x.imageSmoothingEnabled = sc < 1;
  x.imageSmoothingQuality = 'high';
  x.drawImage(cur, Math.floor((s - tw) / 2), Math.floor((s - th) / 2), tw, th);
  return c;
}
const exeCfgKey = n => 'jawbreaker.exe.cfg.' + (n || '');
/*DEV-START*/
/* ----- 맥 Dev. (tools/mac/devapp · WKWebView 셸): 진짜 폴더 열기 · 저장 · jdh 명령 (실행 파일 내보내기) -----
   셸이 window.webkit.messageHandlers.jdh 를 줌 → op: open (폴더 고르기) · save (파일 쓰기) · jdh (명령 · 출력은 jdhNativeLog 로) */
const NATIVE = (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.jdh) || null;
let nativeDir = null;
window.jdhNativeOpen = async (dir, label, list) => {
  // list = [{path,b64} | {path,dir:true}]
  const entries = [];
  for (const it of list) {
    if (it.dir) {
      entries.push({ path: it.path, dir: true });
      continue;
    }
    const data = Uint8Array.from(atob(it.b64), c => c.charCodeAt(0));
    if (isImg(it.path) || JBX_RE.test(it.path))
      entries.push({ path: it.path, text: bytesToDataUrl(baseOf(it.path), data) });
    else if (SRC_EXT.test(it.path) || /\.(json|tl|txt|md|js|py|php|bat|sh|html|css|c|h|cpp|cs)$/i.test(it.path))
      entries.push({ path: it.path, text: decodeText(data) });
  }
  const r = buildImported(entries, label);
  if (r.err) {
    addLog('✖ ' + r.err, 'err');
    showPanel('log');
    return;
  }
  if (projectOpen && !(await confirmReplace('폴더 열기'))) return;
  applyProject(r.files, r.dirs, null, true);
  nativeDir = dir;
  takeSnap();
  updateDirtyUI();
  addLog(`📂 폴더를 열었습니다: ${dir} — 저장(💾 · ⌘S)이 이 폴더에 바로 씁니다`, 'sys');
};
window.jdhNativeLog = (t, kind) => {
  addLog(t, kind || 'sys');
  showPanel('log');
};
window.jdhNativeSaved = (ok, msg) => {
  if (ok) toast('💾 저장됨');
  else addLog('✖ 저장하지 못했습니다: ' + msg, 'err');
};
function nativeSave() {
  const snap = { f: Object.assign({}, files), d: [...dirs] };
  NATIVE.postMessage({ op: 'save', dir: nativeDir, files: snap.f, dirs: snap.d });
  savedFrom(snap);
  return Promise.resolve(true);
}
async function nativeExport() {
  if (isDirty() && !(await flushSave())) return;
  const F = mkForm();
  const t = F.row(
    '대상',
    F.sel(
      [
        ['mac', '맥 앱 (Apple 칩 + 인텔)'],
        ['mac-arm64', '맥 앱 (Apple 칩만)'],
        ['windows', 'Windows EXE'],
        ['linux', '리눅스 (x64)'],
      ],
      'mac',
    ),
  );
  const v = await ask(
    '📦 실행 파일로 내보내기',
    'jdh build exe 로 만듭니다. 결과는 프로젝트 폴더에 생깁니다.',
    [
      { label: '내보내기', value: 'ok', primary: true },
      { label: '취소', value: null },
    ],
    F.form,
  );
  if (!v) return;
  NATIVE.postMessage({ op: 'jdh', dir: nativeDir, args: ['build', 'exe', '.', '--target', t.value] });
  addLog(`⏳ jdh build exe --target ${t.value} — 처음에는 1분쯤 걸릴 수 있습니다`, 'sys');
  showPanel('log');
}
/*DEV-END*/
async function exportExe() {
  if (exporting) return;
  /*DEV-START*/ if (NATIVE && nativeDir) {
    nativeExport();
    return;
  } /*DEV-END*/
  /*DEV-START*/ if (Object.keys(files).some(f => /^(lib|ext)\/[^/]+\.jbx$/i.test(f))) {
    addLog(
      '✖ 사용자 라이브러리가 들어 있는 프로젝트의 EXE 는 명령 창에서 만듭니다:  jdh build exe <프로젝트 폴더>',
      'err',
    );
    setPanelOpen(true);
    showPanel('log');
    return;
  } /*DEV-END*/
  const c = exportCheck('EXE');
  if (!c) return;
  const rt = exeRuntime();
  if (!rt) {
    addLog('✖ 이 편집기에는 Windows 실행기가 들어 있지 않습니다', 'err');
    return;
  }
  const pname = c.pj.name || '';
  let cfg = {};
  try {
    cfg = JSON.parse(localStorage.getItem(exeCfgKey(pname)) || '{}') || {};
  } catch (e) {}
  const F = mkForm();
  const fName = F.row('이름 (파일 이름 · 창 제목)', F.inp(cfg.name || safeName(pname)));
  const fIcon = iconSel(F, cfg.icon);
  F.form.appendChild(F.err);
  for (;;) {
    const v = await ask(
      '🪟 EXE로 변환 (Windows)',
      'Windows 10 · 11 (64비트) 에서 설치 없이 바로 실행되는 파일 하나를 만듭니다.\n저장하는 파일은 exe 옆 「이름_data」 폴더에 생깁니다.',
      [
        { label: 'EXE 만들기', value: 'ok', primary: true },
        { label: '취소', value: null },
      ],
      F.form,
    );
    if (!v) return;
    const nm = fName.value
      .replace(/[\r\n]+/g, ' ')
      .trim()
      .replace(/\.exe$/i, '')
      .trim();
    if (!nm || safeName(nm) !== nm) {
      F.err.textContent = '✖ 이름에 \\ / : * ? " < > | 는 쓸 수 없고, 앞뒤의 . 이나 빈칸도 안 됩니다';
      continue;
    }
    cfg = { name: nm, icon: fIcon.value };
    F.err.textContent = '';
    break;
  }
  exporting = true;
  toast('🪟 EXE 만드는 중…');
  try {
    // 창 제목 = 이름 (묶음 안의 .jbs 의 name 줄만 바꿈 · 프로젝트는 그대로)
    const pf = { ...files };
    if (c.pj.file && typeof pf[c.pj.file] === 'string') {
      const t = pf[c.pj.file];
      pf[c.pj.file] = /^[ \t]*name[ \t]*=.*$/m.test(t)
        ? t.replace(/^[ \t]*name[ \t]*=.*$/m, 'name = ' + cfg.name)
        : t.replace(
            /^([ \t]*jbs[ \t]+\d+[ \t]*)(\r?\n|$)/m,
            (m, a, b) => a + (b || '\n') + 'name = ' + cfg.name + '\n',
          );
    }
    const bin = await JBX.exe(rt, pf);
    if (cfg.icon && files[cfg.icon]) {
      const bmp = await iconBitmap(cfg.icon);
      const n = JBX.exeIcon(bin, s => iconRender(bmp, s).getContext('2d').getImageData(0, 0, s, s).data);
      if (!n) addLog('⚠ 실행기에서 아이콘 자리를 찾지 못해 기본 아이콘으로 만들었습니다', 'sys');
    }
    try {
      localStorage.setItem(exeCfgKey(pname), JSON.stringify(cfg));
    } catch (e) {}
    const fn = cfg.name + '.exe';
    await downloadBlob(fn, new Blob([bin], { type: 'application/vnd.microsoft.portable-executable' }));
    const bad = Object.keys(files).filter(f => EXE_NOT.test(f));
    addLog(
      `🪟 ${fn} 내보냄 (${(bin.length / 1048576).toFixed(1)} MB) — Windows 10 · 11 (64비트) 에서 바로 실행 · 저장하는 파일은 exe 옆 ${cfg.name}_data 폴더에`,
      'sys',
    );
    if (bad.length)
      addLog(
        `⚠ EXE 실행기는 webp · m4a 를 읽지 못합니다: ${bad.join(', ')} — png · ogg · mp3 · wav 로 바꾸십시오`,
        'sys',
      );
    toast('🪟 ' + fn + ' 내보냄');
  } catch (e) {
    addLog('✖ EXE 를 만들지 못했습니다: ' + ((e && e.message) || e), 'err');
  } finally {
    exporting = false;
  }
}
// 서명 키 (이 브라우저에 저장)
const LSK = 'jawbreaker.apk.key';
function apkKeyGet() {
  try {
    const k = JSON.parse(localStorage.getItem(LSK) || 'null');
    return k && k.pkcs8 && k.cert ? k : null;
  } catch (e) {
    return null;
  }
}
function apkKeySet(k) {
  try {
    localStorage.setItem(LSK, JSON.stringify(k));
    return true;
  } catch (e) {
    return false;
  }
}
async function apkKeyCheck(k) {
  if (!k || typeof k.pkcs8 !== 'string' || typeof k.cert !== 'string') throw new Error('키 파일 형식이 아닙니다');
  await crypto.subtle.importKey('pkcs8', JBX.b64(k.pkcs8), { name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-256' }, false, [
    'sign',
  ]);
  JBX.spkiOf(JBX.b64(k.cert));
  return { pkcs8: k.pkcs8, cert: k.cert, made: k.made || 0 };
}
function apkKeyExport() {
  const k = apkKeyGet();
  if (!k) {
    toast('저장된 서명 키가 없습니다', true);
    return;
  }
  downloadBlob(
    'jawbreaker-apk-key.json',
    new Blob(
      [
        JSON.stringify(
          {
            ...k,
            note: 'Jawbreaker APK 서명 키 — 잃어버리면 이미 설치된 앱을 업데이트할 수 없습니다. 남에게 주지 마세요.',
          },
          null,
          1,
        ),
      ],
      { type: 'application/json' },
    ),
  );
}
function apkKeyImport(after) {
  const inp = document.createElement('input');
  inp.type = 'file';
  inp.accept = '.json,application/json';
  inp.onchange = async () => {
    const f = inp.files[0];
    if (!f) return;
    try {
      const k = await apkKeyCheck(JSON.parse(await f.text()));
      if (!apkKeySet(k)) throw new Error('이 브라우저에 저장할 수 없습니다');
      toast('🔑 서명 키를 가져왔습니다');
      after && after();
    } catch (e) {
      toast('키를 가져오지 못했습니다: ' + ((e && e.message) || e), true);
    }
  };
  inp.click();
}
const apkCfgKey = n => 'jawbreaker.apk.cfg.' + (n || '');
function apkPkgOf(name) {
  const s = String(name || '')
    .toLowerCase()
    .normalize('NFKD')
    .replace(/[^a-z0-9]+/g, '');
  if (/^[a-z]/.test(s)) return 'com.jawbreaker.' + s.slice(0, 30);
  let h = 0;
  for (const ch of String(name || '')) h = (h * 31 + ch.codePointAt(0)) >>> 0;
  return 'com.jawbreaker.game' + h.toString(36);
}
const PKG_RE = /^[a-zA-Z][a-zA-Z0-9_]*(\.[a-zA-Z][a-zA-Z0-9_]*)+$/;
// APK 의 INTERNET 권한 · ws:// 허용: 네트워크를 허락한 사용자 라이브러리가 있거나 코드가 zer.connect 를 쓸 때 (jdh.c 의 codeConnects 와 같음)
function apkNet() {
  /*DEV-START*/ if (jbxExportGrant('net').length > 0) return true; /*DEV-END*/
  for (const n in files)
    if (/\.jbl?$/.test(n) && typeof files[n] === 'string' && /[\p{L}\p{N}_]\.connect[ \t]*\(/u.test(files[n]))
      return true;
  return false;
}
async function exportApk() {
  /*DEV-START*/ await jbxHashAll(); /*DEV-END*/
  if (exporting) return;
  const c = exportCheck('APK');
  if (!c) return;
  const tpl = apkTpl();
  if (!tpl) {
    addLog('✖ 이 편집기에는 Android 실행기가 들어 있지 않습니다', 'err');
    return;
  }
  const name = c.pj.name || 'Jawbreaker';
  let cfg = {};
  try {
    cfg = JSON.parse(localStorage.getItem(apkCfgKey(name)) || '{}') || {};
  } catch (e) {}
  const F = mkForm(),
    { form, row, inp, sel, err } = F;
  const fLabel = row('앱 이름', inp(cfg.label || name));
  const fPkg = row('패키지 이름', inp(cfg.pkg || apkPkgOf(name), 'com.example.game'));
  const fCode = row('버전 번호 (업데이트마다 더 큰 수)', inp(String(cfg.versionCode ? cfg.versionCode + 1 : 1)));
  fCode.inputMode = 'numeric';
  const fVer = row('버전 이름', inp(cfg.versionName || '1.0'));
  const fOri = row(
    '화면 방향',
    sel(
      [
        ['auto', '자동 회전'],
        ['landscape', '가로'],
        ['portrait', '세로'],
      ],
      cfg.orientation || 'auto',
    ),
  );
  const fIcon = iconSel(F, cfg.icon);
  const keyRow = document.createElement('div');
  keyRow.className = 'mkey';
  const keyInfo = () => {
    const k = apkKeyGet();
    keyRow.replaceChildren();
    const s = document.createElement('span');
    s.textContent = k
      ? '🔑 서명 키: 이 브라우저에 저장됨' + (k.made ? ' (' + new Date(k.made).toLocaleDateString(LOCALE()) + ')' : '')
      : '🔑 서명 키: 없음 — 처음 만들 때 새로 만듭니다';
    const b1 = document.createElement('button');
    b1.type = 'button';
    b1.className = 'btn';
    b1.textContent = '키 내보내기';
    b1.disabled = !k;
    b1.onclick = apkKeyExport;
    const b2 = document.createElement('button');
    b2.type = 'button';
    b2.className = 'btn';
    b2.textContent = '키 가져오기';
    b2.onclick = () => apkKeyImport(keyInfo);
    keyRow.append(s, b1, b2);
  };
  keyInfo();
  form.appendChild(keyRow);
  form.appendChild(err);
  for (;;) {
    const v = await ask(
      '🤖 APK로 변환 (Android)',
      'Android 7.0 이상 · 설치할 때 "출처를 알 수 없는 앱" 허용이 필요합니다.\n같은 앱을 업데이트하려면 같은 패키지 이름 · 같은 서명 키 · 더 큰 버전 번호로 만드십시오.',
      [
        { label: 'APK 만들기', value: 'ok', primary: true },
        { label: '취소', value: null },
      ],
      form,
    );
    if (!v) return;
    const o = {
      label: fLabel.value.trim() || name,
      pkg: fPkg.value.trim(),
      versionCode: Math.floor(Number(fCode.value)),
      versionName: fVer.value.trim() || '1.0',
      orientation: fOri.value,
      icon: fIcon.value,
    };
    if (!PKG_RE.test(o.pkg)) {
      err.textContent = '✖ 패키지 이름은 영문 · 숫자 · _ 로 된 두 마디 이상 (예: com.example.game)';
      continue;
    }
    if (!(o.versionCode >= 1 && o.versionCode <= 2100000000)) {
      err.textContent = '✖ 버전 번호는 1 이상의 정수';
      continue;
    }
    err.textContent = '';
    cfg = o;
    break;
  }
  exporting = true;
  toast('🤖 APK 만드는 중…');
  try {
    let key = apkKeyGet();
    if (!key) {
      key = { ...(await JBX.keyNew('Jawbreaker')), made: Date.now() };
      if (apkKeySet(key))
        addLog(
          '🔑 새 APK 서명 키를 만들어 이 브라우저에 저장했습니다 — ☰ → APK 변환 → 키 내보내기로 백업해 두십시오 (잃어버리면 설치된 앱을 업데이트할 수 없음)',
          'sys',
        );
      else
        addLog(
          '⚠ 서명 키를 이 브라우저에 저장하지 못했습니다 — 다음 APK 는 다른 키로 서명되어 업데이트로 설치되지 않습니다',
          'sys',
        );
    }
    const g = gameHtml(c.pj, c.main);
    let icon = null;
    if (cfg.icon && files[cfg.icon]) {
      const cv = iconRender(await iconBitmap(cfg.icon), 192);
      icon = new Uint8Array(await (await new Promise(r => cv.toBlob(r, 'image/png'))).arrayBuffer());
    }
    const bin = await JBX.apk({
      tpl,
      html: g,
      icon,
      label: cfg.label,
      pkg: cfg.pkg,
      versionCode: cfg.versionCode,
      versionName: cfg.versionName,
      orientation: cfg.orientation,
      key,
      net: apkNet(),
    });
    try {
      localStorage.setItem(apkCfgKey(name), JSON.stringify(cfg));
    } catch (e) {}
    const fn = safeName(c.pj.name) + '.apk';
    await downloadBlob(fn, new Blob([bin], { type: 'application/vnd.android.package-archive' }));
    addLog(
      `🤖 ${fn} 내보냄 (${(bin.length / 1048576).toFixed(1)} MB · ${cfg.pkg} · 버전 ${cfg.versionName} (${cfg.versionCode})) — 휴대폰으로 옮겨 열면 설치됩니다`,
      'sys',
    );
    toast('🤖 ' + fn + ' 내보냄');
  } catch (e) {
    addLog('✖ APK 를 만들지 못했습니다: ' + ((e && e.message) || e), 'err');
  } finally {
    exporting = false;
  }
}

/* ----- 시작 화면 ----- */
function ago(t) {
  if (!t) return '';
  const s = (Date.now() - t) / 1000;
  if (s < 60) return '방금 저장';
  if (s < 3600) return `${Math.floor(s / 60)}분 전 저장`;
  if (s < 86400) return `${Math.floor(s / 3600)}시간 전 저장`;
  return new Date(t).toLocaleDateString(LOCALE()) + ' 저장';
}
async function showStart() {
  if (projectOpen && isDirty()) {
    const v = await ask('저장하시겠습니까?', '저장하지 않은 변경이 있습니다.', [
      { label: '저장하고 시작 화면으로', value: 'save', primary: true },
      { label: '저장하지 않음', value: 'skip' },
      { label: '취소', value: null },
    ]);
    if (!v) return;
    if (v === 'save' && !(await flushSave())) return;
  }
  if (ctl) ctl.stop = true;
  sndStopAll();
  disUI.close();
  projectOpen = false;
  closeMenu();
  if (!$('#explorer').hidden) closeExplorer();
  contUI();
  $('#st-form').hidden = true;
  $('#st-btns').hidden = false;
  startMsg('');
  $start.hidden = false;
  ($('#st-cont').hidden ? $('#st-new') : $('#st-cont')).focus();
}
// 계속하기: 마지막으로 연결했던 zip 파일을 다시 열어 그 파일에 계속 저장 · 없으면 예전 버전이 브라우저에 남긴 프로젝트를 한 번 꺼냄
let lastZip = null;
