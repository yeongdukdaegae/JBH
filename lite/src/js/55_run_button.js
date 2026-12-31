const LSR = 'jawbreaker.run.autosave'; // '1' = 묻지 않고 저장 후 실행
function runAutoSave() {
  try {
    return localStorage.getItem(LSR) === '1';
  } catch (e) {
    return false;
  }
}
/*DEV-START*/
// ---- 사용자 라이브러리 (.jbx): 신뢰 확인 · 불러오기 · 설명서 · 자동완성 — 에디터 전용 (내보낸 게임에는 없음) ----
//   신뢰는 .jbx 내용 (SHA-256) 마다 한 번 묻고 기억: 같은 파일이면 다시 묻지 않음 · 다시 구우면 (내용이 바뀌면) 다시 물음
//   files.read 허락도 이 창에서 고름 · 신뢰하지 않은 라이브러리를 쓰는 프로그램은 실행하지 않음
const JBX_TRUST_KEY = 'jawbreaker.jbx.trust';
const JBX_HASH = new Map(); // data: 주소 → SHA-256 (hex) · 계산할 수 없으면 null (늘 물음)
function jbxTrustAll() {
  try {
    return JSON.parse(localStorage.getItem(JBX_TRUST_KEY) || '{}') || {};
  } catch (e) {
    return {};
  }
}
function jbxTrustSet(h, v) {
  const a = jbxTrustAll();
  a[h] = v;
  try {
    localStorage.setItem(JBX_TRUST_KEY, JSON.stringify(a));
  } catch (e) {}
}
async function jbxHash(d) {
  if (JBX_HASH.has(d)) return JBX_HASH.get(d);
  let h = null;
  try {
    if (crypto && crypto.subtle) {
      const b = new Uint8Array(await crypto.subtle.digest('SHA-256', dataUrlToBytes(d)));
      h = [...b].map(x => x.toString(16).padStart(2, '0')).join('');
    }
  } catch (e) {
    h = null;
  }
  JBX_HASH.set(d, h);
  return h;
}
async function jbxHashAll() {
  for (const f of Object.keys(files)) if (/^(lib|ext)\/[^/]+\.jbx$/i.test(f)) await jbxHash(files[f]);
}
// 내보낸 게임에서 files.read 를 허락할 라이브러리 id (에디터에서 신뢰하며 허락한 것 · 해시를 아직 모르면 빼냄)
function jbxExportGrant(what) {
  // what: 'files' (files.read) · 'net' (network)
  const g = [],
    T = jbxTrustAll(),
    hasP = L =>
      what === 'net' ? L.perms.includes('network') : L.perms.includes('files.read') || L.perms.includes('files.write');
  for (const f of Object.keys(files))
    if (/^(lib|ext)\/[^/]+\.jbx$/i.test(f)) {
      try {
        const L = jbxRead(files[f], f),
          h = JBX_HASH.get(files[f]);
        if (h && T[h] && T[h][what || 'files'] && hasP(L)) g.push(L.id);
      } catch (e) {}
    }
  return g;
}
const JBX_PERM_TXT = {
  'draw': '· 화면에 그리기 (draw)',
  'objects.read': '· 오브젝트 읽기 — 위치 · 크기 · 속도 · 색 · 글자 (objects.read)',
  'objects.write': '· 오브젝트 바꾸기 — 위치 · 크기 · 속도 · 색 · 글자 (objects.write)',
  'files.read': '· 이 프로젝트의 파일 읽기 — 읽기만 (files.read)',
  'files.write': '· 이 프로젝트의 파일 쓰기 — 만들기 · 덮어쓰기 · 코드와 라이브러리는 못 씀 (files.write)',
  'store': '· 저장소 — Use Store 와 같은 저장 모음 읽고 쓰기 (store)',
  'network': '· 네트워크 — 인터넷의 어느 서버에든 접속 (network)',
  'server': '· 서버 — 이 PC 의 포트를 열고 HTTP · WebSocket 접속을 받음 · EXE 에서만 (server)',
};
const jbxDocOf = d => (!d ? '' : typeof d === 'string' ? d : d[LANG] || d.ko || d.en || '');
// 신뢰 확인 창 → {files: 0 | 1} · 취소하면 null
async function jbxConfirm(lib, replacing) {
  const L = [
    tr(
      '이 라이브러리의 C 코드는 격리 없이 내 코드와 같은 권한으로 실행됩니다. 믿을 수 있는 곳에서 받은 것만 허락하십시오.',
    ),
    '',
    `${lib.id} ${lib.version} — ${tr('명령어')} ${Object.keys(lib.cmds).length} · ${tr('값')} ${Object.keys(lib.vals).length}`,
    '',
    tr(lib.perms.length ? '쓰는 엔진 기능:' : '쓰는 엔진 기능 없음 (명령어 · 값만)'),
    ...lib.perms.map(p => tr(JBX_PERM_TXT[p] || p)),
    '',
    tr('웹 · HTML · APK · EXE 어디서나 격리 없이 실행됩니다.'),
  ];
  if (replacing) L.push('', tr('같은 이름의 라이브러리를 이것으로 바꿉니다.'));
  const fr = lib.perms.includes('files.read') || lib.perms.includes('files.write'),
    nw = lib.perms.includes('network'); // 파일 허락 = 읽기 · 쓰기 함께
  if (nw)
    L.push('', tr('네트워크를 허락하면 이 라이브러리가 읽은 것 (오브젝트 · 허락한 파일) 을 밖으로 보낼 수 있습니다.'));
  const B = (label, value, primary) => ({ label: tr(label), value, primary }),
    no = B('취소', null);
  const v = await ask(
    tr('라이브러리를 신뢰하겠습니까?'),
    L.join('\n'),
    fr && nw
      ? [
          B('신뢰 · 모두 허락', 'f1n1', true),
          B('신뢰 · 파일만 허락', 'f1n0'),
          B('신뢰 · 네트워크만 허락', 'f0n1'),
          B('신뢰 · 모두 막음', 'f0n0'),
          no,
        ]
      : fr
        ? [B('신뢰 · 파일 허락', 'f1n0', true), B('신뢰 · 파일은 막음', 'f0n0'), no]
        : nw
          ? [B('신뢰 · 네트워크 허락', 'f0n1', true), B('신뢰 · 네트워크는 막음', 'f0n0'), no]
          : [B('신뢰하고 쓰기', 'f0n0', true), no],
  );
  return v ? { files: v[1] === '1' ? 1 : 0, net: v[3] === '1' ? 1 : 0 } : null;
}
// 이 .jbx 를 신뢰하는지 (기억한 것이 없으면 물음) → {files} · null
async function jbxTrustOf(lib, dataUrl, replacing) {
  const h = await jbxHash(dataUrl),
    T = h ? jbxTrustAll()[h] : null;
  if (T) return T;
  const r = await jbxConfirm(lib, replacing);
  if (r && h) jbxTrustSet(h, { id: lib.id, version: lib.version, files: r.files, net: r.net });
  return r;
}
// 실행 전: 쓰는 라이브러리를 모두 신뢰하는지 → files.read 를 허락한 id (하나라도 신뢰하지 않으면 JBError)
async function jbxTrustRun(prog) {
  const g = new Set();
  g.net = new Set();
  if (!prog.exts) return g; // g = files.read 를 허락한 id · g.net = network 를 허락한 id
  for (const lib of prog.exts.values()) {
    if (lib.id.startsWith('src_')) {
      g.add(lib.id);
      g.net.add(lib.id);
      continue;
    } // 프로젝트의 C · C++ 소스를 구운 것 = 내 코드 (묻지 않음)
    const t = await jbxTrustOf(lib, files[lib.path]);
    if (!t) throw new JBError(`라이브러리 '${lib.id}' 을(를) 신뢰하지 않아 실행하지 않았습니다`, 1, lib.path);
    if (t.files && (lib.perms.includes('files.read') || lib.perms.includes('files.write'))) g.add(lib.id);
    if (t.net && lib.perms.includes('network')) g.net.add(lib.id);
  }
  return g;
}
// .jbx 하나를 프로젝트에 넣음: 읽어 보고 → 신뢰 확인 → lib/<id>.jbx (예전 자리 ext/ 의 같은 것은 뺌)
async function jbxImport(name, dataUrl) {
  let lib;
  try {
    lib = jbxRead(dataUrl, name);
  } catch (e) {
    addLog('✖ ' + (e.message || e), 'err');
    showPanel('log');
    return false;
  }
  const p = 'lib/' + lib.id + '.jbx',
    had = isFileP(p);
  if (!(had && files[p] === dataUrl)) {
    const t = await jbxTrustOf(lib, dataUrl, had);
    if (!t) {
      addLog(tr('라이브러리를 넣지 않았습니다 (신뢰하지 않음)') + ': ' + lib.id, 'sys');
      showPanel('log');
      return false;
    }
    files[p] = dataUrl;
    delete files['ext/' + lib.id + '.jbx'];
    dirs.add('lib');
    exs.openDirs.add('lib');
    persist();
    if (!$('#explorer').hidden) renderExplorer();
  }
  addLog(
    `✔ ${tr('라이브러리를 넣었습니다')}: ${p} (${lib.id} ${lib.version}) — Use ${lib.id} call ${lib.id.slice(0, 3).toLowerCase()};`,
    'sys',
  );
  showPanel('log');
  return true;
}
// lib/*.jbx 를 열면: 선언 (명령어 · 값 · 권한) 과 doc/ 의 설명서 (읽기 전용)
function jbxDocText(n) {
  // 마크다운: lore.md (설명서 본문 · jdh lib build 가 폴더의 lore.md 를 doc/lore.md 로 넣음) → doc/ 의 다른 장 → 명령어 · 값 · 권한 요약 (Dev. 의 .jbx 탭과 같은 꼴)
  let lib;
  try {
    lib = jbxRead(files[n], n);
  } catch (e) {
    return '> ' + (e.message || e) + '\n';
  }
  const al = tr('별칭'),
    nl = t => t.replace(/\r\n/g, '\n').replace(/\n$/, ''),
    o = [`> ${n.split('/').pop()} — ${tr('사용자 라이브러리 설명서 (읽기 전용)')}`, ''];
  const lore = lib.docs.find(d => d.name === 'lore.md');
  o.push(lore ? nl(lore.text) : `# ${lib.id} ${lib.version}`);
  for (const d of lib.docs)
    if (d !== lore) {
      const md = /\.md$/i.test(d.name);
      o.push('', '---', '', `## doc/${d.name}`, '', ...(md ? [nl(d.text)] : ['```', nl(d.text), '```']));
    }
  o.push('', '---', '', `## ${tr('명령어')}`, '', '```', `Use ${lib.id} call ${al};`);
  for (const [k, c] of Object.entries(lib.cmds)) {
    const d = jbxDocOf(c.doc);
    o.push(`${al}.${k}(${c.params.join(', ')});${d ? '   // ' + d : ''}`);
  }
  o.push('```', '', `## ${tr('값')}`, '');
  for (const [k, ty] of Object.entries(lib.vals)) o.push(`- \`${al}.${k}\` ${ty}`);
  if (!Object.keys(lib.vals).length) o.push(tr('없음'));
  o.push(
    '',
    `## ${tr('엔진 기능 (권한)')}`,
    '',
    ...(lib.perms.length ? lib.perms.map(p => '- ' + tr(JBX_PERM_TXT[p] || p).replace(/^·\s*/, '')) : [tr('없음')]),
  );
  return o.join('\n') + '\n';
}
// 자동완성: 프로젝트의 lib/*.jbx
function jbxAcLibs() {
  try {
    return jbxScan(files);
  } catch (e) {
    return new Map();
  }
}
function jbxAcMembers(id, after) {
  const lib = jbxAcLibs().get(id);
  if (!lib) return null;
  const out = [];
  for (const [k, c] of Object.entries(lib.cmds))
    out.push(
      AC_I(
        k,
        'func',
        `(${c.params.join(', ')})`,
        acCall(k, c.params, after),
        `${lib.id} · ${jbxDocOf(c.doc) || tr('명령어')}`,
      ),
    );
  for (const [k, ty] of Object.entries(lib.vals)) out.push(AC_I(k, 'var', ty, k, `${lib.id} · ${tr('값')} (${ty})`));
  return out;
}
/*DEV-END*/
/* ===== 디버거 (웹 판) — 줄 번호를 누르면 중단점 (파일마다) · 🐞 디버그 로 실행하면 그 줄에서 멈춤
 *   멈추면: 계속 (F8) · 다음 줄 (F10 · 함수 안으로 들어가지 않음) · 들어가기 (F11) · 나가기 (Shift+F11) · 변수 보기 · ■ 정지
 *   실행기 (execProgram) 는 io.dbg 가 있을 때만 문장마다 묻는다 (seq) · 값을 돌려주는 함수 안에서는 멈추지 않음 */
const BPS = new Map(); // 파일 → Set(줄)
const dbgUI = { cur: null, resume: null, band: null, painted: new Set() };
function bpToggle(file, line) {
  let s = BPS.get(file);
  if (!s) BPS.set(file, (s = new Set()));
  if (s.has(line)) s.delete(line);
  else s.add(line);
  dbgPaint();
}
function dbgPaint() {
  const want = new Set(BPS.get(active) || []),
    kids = gnums.children;
  for (const n of dbgUI.painted) if (kids[n - 1]) kids[n - 1].classList.remove('bp', 'dbgcur');
  dbgUI.painted = new Set();
  for (const n of want)
    if (kids[n - 1]) {
      kids[n - 1].classList.add('bp');
      dbgUI.painted.add(n);
    }
  const c = dbgUI.cur && dbgUI.cur.file === active ? dbgUI.cur.line : 0;
  if (c && kids[c - 1]) {
    kids[c - 1].classList.add('dbgcur');
    dbgUI.painted.add(c);
  }
  if (!dbgUI.band) {
    dbgUI.band = document.createElement('div');
    dbgUI.band.className = 'dbgband';
    hl.appendChild(dbgUI.band);
  }
  dbgUI.band.hidden = !c;
  if (c) dbgUI.band.style.top = `${10 + (c - 1) * LH}px`;
}
gnums.addEventListener('click', e => {
  const d = e.target.closest('#gnums div');
  if (!d || !active || isDoc(active) || !/\.(jb|jbl)$/.test(active)) return;
  bpToggle(active, [...gnums.children].indexOf(d) + 1);
});
function makeDbg() {
  // execProgram 에 넘기는 것 — 멈출지 (hit) · 멈춤 (pause → 사용자가 고를 때까지)
  const D = { mode: 'run', dc: null, depth: 0, skip: null };
  D.hit = (st, env) => {
    if (!st.line) return false;
    const b = BPS.get(st.file);
    if (b && b.has(st.line)) return true;
    const dc =
        env.dc ||
        (() => {
          for (let e = env; e; e = e.p) if (e.dc) return e.dc;
          return null;
        })(),
      n = dc ? dc.n : 0;
    if (D.mode === 'into') return true;
    if (D.mode === 'over') return dc === D.dc && n <= D.depth;
    if (D.mode === 'out') return dc === D.dc && n < D.depth;
    return false;
  };
  D.pause = (st, env, vars) =>
    new Promise(res => {
      const dc =
        env.dc ||
        (() => {
          for (let e = env; e; e = e.p) if (e.dc) return e.dc;
          return null;
        })();
      dbgUI.cur = { file: st.file, line: st.line };
      if (st.file && st.file !== active && isFileP(st.file)) openFile(st.file);
      $('#dbgat').textContent = tr('⏸ 멈춤') + `: ${st.file}:${st.line}`;
      $('#dbgvars').innerHTML = '';
      for (const [n, ty, v] of vars) {
        const r = document.createElement('div'),
          a = document.createElement('b'),
          t = document.createElement('i'),
          x = document.createElement('span');
        a.textContent = n;
        t.textContent = ty;
        x.textContent = v;
        r.append(a, t, x);
        $('#dbgvars').appendChild(r);
      }
      $('#dbgbar').hidden = false;
      setPanelOpen(true);
      showPanel('log');
      render();
      const y = 10 + (st.line - 1) * LH;
      if (ta.scrollTop > y || ta.scrollTop + ta.clientHeight < y + LH * 2) {
        ta.scrollTop = Math.max(0, y - ta.clientHeight / 3);
        syncScroll();
      }
      dbgUI.resume = mode => {
        D.mode = mode;
        D.dc = dc;
        D.depth = dc ? dc.n : 0;
        dbgUI.cur = null;
        dbgUI.resume = null;
        $('#dbgbar').hidden = true;
        render();
        res();
      };
    });
  return D;
}
function dbgGo(mode) {
  if (dbgUI.resume) dbgUI.resume(mode);
}
$('#dbgcont').onclick = () => dbgGo('run');
$('#dbgover').onclick = () => dbgGo('over');
$('#dbginto').onclick = () => dbgGo('into');
$('#dbgout').onclick = () => dbgGo('out');
document.addEventListener('keydown', e => {
  if (!dbgUI.resume) return;
  if (e.key === 'F8') {
    e.preventDefault();
    dbgGo('run');
  } else if (e.key === 'F10') {
    e.preventDefault();
    dbgGo('over');
  } else if (e.key === 'F11') {
    e.preventDefault();
    dbgGo(e.shiftKey ? 'out' : 'into');
  }
});
let runDebug = false;
async function doRun() {
  if (running) return;
  if (isDirty()) {
    if (runAutoSave()) flushSave();
    else {
      const v = await ask('저장하시겠습니까?', '저장하지 않은 변경이 있습니다. 실행하기 전에 저장하겠습니까?', [
        { label: '저장하고 실행', value: 'save', primary: true },
        { label: '저장하지 않고 실행', value: 'skip' },
        { label: '항상 저장하고 실행 (다시 묻지 않음)', value: 'always' },
        { label: '취소', value: null },
      ]);
      if (!v) return;
      if (v === 'always') {
        try {
          localStorage.setItem(LSR, '1');
        } catch (e) {}
      }
      if (v !== 'skip') flushSave();
    }
  }
  if (document.activeElement === ta) ta.blur();
  errLine = 0;
  render();
  showPanel('log');
  follow = true;
  if (isFileP('server.bat')) {
    addLog(
      '⇄ 서버는 웹 판에서 켤 수 없습니다 — 저장한 뒤 JawBreaker Dev. (Windows) 에서 server.bat 으로 띄우십시오',
      'sys',
    );
    return;
  } // 서버로 지정된 프로젝트
  const mainName = pickMain();
  if (!mainName) {
    addLog('✖ 실행할 .jb 파일이 없습니다 (.jb 파일을 열거나 project.jbs 에 main = 파일 을 지정하십시오)', 'err');
    return;
  }
  addLog(`▶ ${mainName} 실행`, 'sys');
  let prog;
  try {
    prog = buildProgram(files, mainName);
  } catch (e) {
    handleErr(e);
    return;
  }
  /*DEV-START*/ let extGrant;
  try {
    extGrant = await jbxTrustRun(prog);
  } catch (e) {
    handleErr(e);
    return;
  } /*DEV-END*/
  ctl = { stop: false, t0: performance.now(), last: performance.now() };
  setRunning(true);
  jsonWarned = false;
  try {
    disUI.reset();
    await execProgram(
      prog,
      {
        /*DEV-START*/ extGrant,
        extNet: extGrant.net,
        /*DEV-END*/ dbg: runDebug ? makeDbg() : undefined,
        log: t => addLog(t, 'out'),
        sys: t => addLog(t, 'sys'),
        dis: disUI,
        writeFile: (p, t) => {
          // jaw.genJson → 프로젝트 파일
          files[p] = t;
          for (let d = dirOf(p); d; d = dirOf(d)) dirs.add(d);
          if (active === p) {
            ta.value = t;
            render();
          }
          persist();
          renderExplorer();
          if (zipHandle) {
            jsonPend.set(p, t);
            writeZip(true, true);
          } // 연결된 zip 파일에 바로 넣음 (다른 수정은 💾 저장 때)
          else if (!jsonWarned) {
            jsonWarned = true;
            addLog(`💾 ${p} — 연결된 zip 이 없어 파일에는 아직 없습니다 (💾 저장하면 zip 에 들어감)`, 'sys');
          }
        },
      },
      ctl,
    );
    addLog(`■ 정상 종료 (${((performance.now() - ctl.t0) / 1000).toFixed(2)}s)`, 'sys');
  } catch (e) {
    if (e === STOP) addLog('■ 사용자가 중지함', 'sys');
    else if (e === TERM) addLog(`■ terminate() 로 종료 (${((performance.now() - ctl.t0) / 1000).toFixed(2)}s)`, 'sys');
    else handleErr(e);
  } finally {
    setRunning(false);
    ctl = null;
  }
}
function doCompile() {
  if (document.activeElement === ta) ta.blur();
  errLine = 0;
  render();
  const mainName = pickMain();
  if (!mainName) {
    addLog('✖ 변환할 .jb 파일이 없습니다', 'err');
    showPanel('log');
    return;
  }
  try {
    const prog = buildProgram(files, mainName);
    lastC = genC(prog);
    lastCName = baseOf(mainName).replace(/\.jb$/, '') + '.c';
    cview.textContent = lastC;
    showPanel('c');
    pbody.scrollTop = 0;
    const bm = /\/\* build:\s+(.*?) \*\//.exec(lastC),
      build = bm ? bm[1] : `gcc ${lastCName} -o out`;
    addLog(
      `✔ ${mainName} (+ 작업 ${prog.tasks.size}개, 라이브러리 ${prog.libs.length}개) → ${lastCName} (${lastC.split('\n').length}줄)  ·  ${build}`,
      'sys',
    );
    if (/\n#include <SDL\.h>/.test(lastC))
      addLog(
        `🪟 DisPlayer 화면은 실행하면 SDL2 창(팝업)으로 뜹니다${/#define JB_TTF/.test(lastC) ? ' · 글자는 SDL2_ttf' : ''}${/#define JB_IMG/.test(lastC) ? ' · 이미지는 SDL2_image (프로젝트 폴더에서 실행)' : ''} — 설치 방법은 C 코드 맨 위 주석`,
        'sys',
      );
  } catch (e) {
    handleErr(e);
  }
}
$('#run').onclick = () => {
  runDebug = false;
  doRun();
};
$('#dbgrun').onclick = () => {
  runDebug = true;
  doRun();
};
$('#stop').onclick = () => {
  if (ctl) ctl.stop = true;
  sndStopAll();
  if (dbgUI.resume) dbgUI.resume('run');
}; // 정지 = 소리도 바로 끔 · 디버거로 멈춰 있으면 풀고 멈춤   // 정지 = 소리도 바로 끔
$('#compile').onclick = doCompile;
document.addEventListener('keydown', e => {
  if ((e.ctrlKey || e.metaKey) && e.key === 'Enter' && projectOpen && $('#modal').hidden) {
    e.preventDefault();
    doRun();
  }
});

/* ----- viewport fit (mobile keyboard) ----- */
function fit() {
  const h = window.visualViewport ? window.visualViewport.height : innerHeight;
  const rs = getComputedStyle(document.documentElement); // 휴대폰 앱의 위·아래 안전 영역 여백 제외
  document.body.style.height =
    Math.max(200, h - (parseFloat(rs.paddingTop) || 0) - (parseFloat(rs.paddingBottom) || 0)) + 'px';
  if (window.visualViewport) window.scrollTo(0, 0);
}
if (window.visualViewport) {
  visualViewport.addEventListener('resize', fit);
  visualViewport.addEventListener('scroll', fit);
}
addEventListener('resize', () => {
  fit();
  render();
});
fit();

/* ===================== 파일 · 폴더 관리 (탐색기) ===================== */
const exs = { sel: '', selType: '', mode: null, openDirs: new Set(['lib']), confirm: false, t: null };
const exMsg = (t, ok) => {
  const m = $('#exmsg');
  m.textContent = t || '';
  m.classList.toggle('ok', !!ok);
};
function openExplorer(mode) {
  $('#explorer').hidden = false;
  if (!exs.sel || (!isFileP(exs.sel) && !isDirP(exs.sel))) {
    exs.sel = !isDoc(active) ? active : '';
    exs.selType = exs.sel ? 'file' : '';
  }
  for (let d = dirOf(exs.sel); d; d = dirOf(d)) exs.openDirs.add(d);
  renderExplorer();
  if (mode) startForm(mode);
}
function closeExplorer() {
  $('#explorer').hidden = true;
  cancelForm();
  exMsg('');
}
function childrenOf(dir) {
  const ds = [...allDirs()].filter(d => dirOf(d) === dir).sort((a, b) => a.localeCompare(b));
  const fs = Object.keys(files)
    .filter(f => dirOf(f) === dir)
    .sort((a, b) => a.localeCompare(b));
  return { ds, fs };
}
function renderExplorer() {
  const box = $('#tree');
  box.innerHTML = '';
  try {
    $('#projname').textContent = readProject(files).name || '';
  } catch (e) {
    $('#projname').textContent = '(.jbs 오류)';
  }
  function row(path, type, depth) {
    const r = document.createElement('div');
    r.className = 'tr' + (path === exs.sel ? ' sel' : '');
    r.style.paddingLeft = 12 + depth * 16 + 'px';
    const ic = document.createElement('span');
    const nm = document.createElement('span');
    nm.textContent = baseOf(path);
    if (type === 'dir') {
      ic.className = 'ic dir';
      ic.textContent = exs.openDirs.has(path) ? '▾' : '▸';
    } else {
      const e = extOf(path);
      ic.className = 'ic ' + e;
      const lm = LANG_OF[e];
      ic.textContent =
        e === 'jbs'
          ? '⚙'
          : e === 'jbl'
            ? '◇'
            : e === 'img'
              ? '▣'
              : e === 'tl'
                ? '▦'
                : e === 'json'
                  ? '{}'
                  : lm === 'js'
                    ? 'JS'
                    : lm === 'c'
                      ? e === 'h'
                        ? 'H'
                        : 'C'
                      : lm === 'cpp'
                        ? 'C+'
                        : lm === 'cs'
                          ? 'C#'
                          : lm === 'py'
                            ? 'PY'
                            : lm === 'bat'
                              ? '>_'
                              : lm === 'txt'
                                ? '≡'
                                : '◆';
      if (lm && lm !== 'json') ic.classList.add('code');
    }
    r.append(ic, nm);
    if (type === 'dir') {
      const fl = document.createElement('span');
      fl.style.color = 'var(--dim)';
      fl.textContent = '/';
      r.append(fl);
    }
    if (type === 'file' && path === active) {
      const c = document.createElement('span');
      c.className = 'cur';
      c.textContent = '열림';
      r.append(c);
    }
    r.onclick = () => {
      exs.sel = path;
      exs.selType = type;
      exs.confirm = false;
      resetDelBtn();
      if (type === 'dir') {
        if (exs.openDirs.has(path)) exs.openDirs.delete(path);
        else exs.openDirs.add(path);
        renderExplorer();
      } else openFile(path); // 파일을 누르면 바로 열림 (openFile 이 트리도 갱신)
      if (type === 'file') renderExplorer();
      exMsg('');
    };
    box.appendChild(r);
  }
  const rr = document.createElement('div');
  rr.className = 'tr' + (!exs.sel ? ' sel' : '');
  rr.innerHTML =
    '<span class="ic dir">⌂</span><span>프로젝트 최상위</span><span class="cur" style="color:var(--dim)">/</span>';
  rr.onclick = () => {
    exs.sel = '';
    exs.selType = '';
    exs.confirm = false;
    resetDelBtn();
    exMsg('');
    renderExplorer();
  };
  box.appendChild(rr);
  (function walk(dir, depth) {
    const { ds, fs } = childrenOf(dir);
    for (const d of ds) {
      row(d, 'dir', depth);
      if (exs.openDirs.has(d)) walk(d, depth + 1);
    }
    for (const f of fs) row(f, 'file', depth);
  })('', 0);
  [
    BUILTIN,
    ZER_DOC,
    STORE_DOC,
    PJ_DOC,
    DIS_DOC,
    COL_DOC,
    CAN_DOC,
    MAG_DOC,
    SND_DOC,
    CAM_DOC,
    OJE_DOC,
    YUN_DOC,
    BOX_DOC,
    WAK_DOC,
    FLW_DOC,
    SFK_DOC,
  ].forEach((doc, k) => {
    const v = document.createElement('div');
    v.className = 'tr' + (k === 0 ? ' virt' : '') + (active === doc ? ' sel' : '');
    v.innerHTML = `<span class="ic jbl">◇</span><span>${doc}</span><span class="cur" style="color:var(--dim)">내장 · 읽기 전용</span>`;
    v.onclick = () => {
      exs.sel = '';
      exs.selType = '';
      openFile(doc);
      renderExplorer();
    };
    box.appendChild(v);
  });
  updateWhere();
}
