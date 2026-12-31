function renderTabs() {
  tabsEl.innerHTML = '';
  const names = openTabs.map(baseOf);
  for (const n of openTabs) {
    const b = document.createElement('button');
    b.className =
      'tab' + (n === active ? ' on' : '') + (isDoc(n) ? ' ro' : '') + (!isDoc(n) && isModified(n) ? ' mod' : '');
    b.title = n;
    const dup = names.filter(x => x === baseOf(n)).length > 1 && dirOf(n);
    b.append(document.createTextNode(baseOf(n)));
    if (dup) {
      const d = document.createElement('span');
      d.className = 'dd';
      d.textContent = dirOf(n) + '/';
      b.prepend(d);
    }
    b.onclick = () => {
      if (n !== active) openFile(n);
    };
    const md = document.createElement('span');
    md.className = 'md';
    md.textContent = '●';
    md.title = '저장 안 됨';
    b.appendChild(md);
    const x = document.createElement('span');
    x.className = 'x';
    x.textContent = '×';
    x.onclick = ev => {
      ev.stopPropagation();
      closeTab(n);
    };
    b.appendChild(x);
    tabsEl.appendChild(b);
  }
  const p = document.createElement('button');
  p.className = 'tab';
  p.textContent = '＋';
  p.title = '새 파일 / 폴더 관리';
  p.onclick = () => openExplorer('newfile');
  tabsEl.appendChild(p);
  const on = tabsEl.querySelector('.tab.on');
  if (on) on.scrollIntoView({ block: 'nearest', inline: 'nearest' });
}
function renderPath() {
  const pb = $('#pathbar');
  const parts = isDoc(active) ? ['(내장)', active] : active.split('/');
  pb.innerHTML = '';
  const root = document.createElement('span');
  root.textContent = '📁 ';
  pb.appendChild(root);
  parts.forEach((s, i) => {
    const last = i === parts.length - 1;
    const e = document.createElement(last ? 'b' : 'span');
    e.textContent = s;
    pb.appendChild(e);
    if (!last) pb.appendChild(document.createTextNode(' / '));
  });
  if (isDoc(active)) {
    const r = document.createElement('span');
    r.className = 'ro';
    r.textContent = '읽기 전용';
    pb.appendChild(r);
  }
}
$('#pathbar').onclick = () => openExplorer();
$('#openex').onclick = () => openExplorer();

function download(name, text) {
  downloadBlob(name, new Blob([text], { type: 'text/plain;charset=utf-8' }));
}
// claude.ai 아티팩트 안에서는 저장 확인 창(downloads 기능)으로, 그 밖에서는 일반 다운로드로 저장
let dlCap;
const DL_EXT = /\.(txt|json|md|zip|html|csv|svg|pdf)$/i; // 아티팩트에서 저장할 수 있는 확장자
function getDl() {
  if (dlCap === undefined)
    dlCap =
      window.claude && typeof window.claude.use === 'function'
        ? window.claude.use('downloads').catch(() => null)
        : Promise.resolve(null);
  return dlCap;
}
async function downloadBlob(name, blob) {
  const dl = await getDl();
  if (dl) {
    const fn = DL_EXT.test(name) ? name : name + '.txt'; // .jb · .c 등은 .txt 를 붙여 저장
    try {
      await dl.save({ filename: fn, data: blob });
      toast('⬇ ' + fn + ' 저장');
    } catch (e) {
      if (!e || e.code !== 'declined') toast('저장하지 못했습니다' + (e && e.message ? ': ' + e.message : ''), true);
    }
    return;
  }
  try {
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = name;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(a.href), 1500);
  } catch (e) {
    addLog('다운로드 실패: ' + e.message, 'err');
  }
}
$('#savefile').onclick = () => download(baseOf(active), getContent(active));

/* ----- panel / log ----- */
/* 로그는 모아 두었다가 화면 갱신 때 한 번에 그림 (줄마다 레이아웃 계산 → 실행이 느려지는 문제 방지) */
const LOG_MAX = 2000;
let logQ = [],
  logRaf = 0,
  logTimer = 0;
let follow = true,
  touching = false,
  touchEndAt = 0,
  lastUserScroll = 0;
function addLog(text, cls) {
  cls = cls || 'out';
  logQ.push({
    text,
    cls,
    ts: ctl && cls === 'out' ? '+' + ((performance.now() - ctl.t0) / 1000).toFixed(3) + 's' : '',
  });
  if (logQ.length > LOG_MAX) logQ.splice(0, logQ.length - LOG_MAX);
  if (!logRaf) logRaf = requestAnimationFrame(flushLog);
}
function flushLog() {
  if (logRaf) {
    cancelAnimationFrame(logRaf);
    logRaf = 0;
  }
  if (logQ.length) {
    const frag = document.createDocumentFragment();
    for (const q of logQ) {
      const d = document.createElement('div');
      d.className = 'ln ' + q.cls;
      const ts = document.createElement('span');
      ts.className = 'ts';
      ts.textContent = q.ts;
      const tx = document.createElement('span');
      tx.className = 'tx';
      const sg = linkSegs(q.text);
      if (!sg) tx.textContent = q.text;
      else
        for (const g of sg) {
          // 링크 [[…]]: 그 색 · 밑줄 · 누르면 브라우저로
          if (!g.col) {
            tx.append(g.t);
            continue;
          }
          const a = document.createElement('a');
          a.className = 'jlink';
          a.textContent = g.t;
          a.style.color = g.col;
          if (g.url) {
            a.href = g.url;
            a.target = '_blank';
            a.rel = 'noopener';
            a.onclick = e => {
              e.preventDefault();
              linkOpen(g.url);
            };
          }
          tx.append(a);
        }
      d.append(ts, tx);
      frag.appendChild(d);
    }
    logQ = [];
    logEl.appendChild(frag);
    let over = logEl.childElementCount - LOG_MAX;
    while (over-- > 0) logEl.firstChild.remove();
  }
  stickBottom();
}
// 사용자가 로그를 만지거나 스크롤하는 중이면 자동으로 아래로 내리지 않음
function stickBottom() {
  if (!follow) return;
  const wait = touching ? 300 : 250 - (performance.now() - lastUserScroll);
  if (wait > 0) {
    clearTimeout(logTimer);
    logTimer = setTimeout(stickBottom, wait);
    return;
  }
  pbody.scrollTop = pbody.scrollHeight;
}
pbody.addEventListener(
  'scroll',
  () => {
    if (panelMode !== 'log') return; // C 코드 보기 스크롤은 무시
    const now = performance.now();
    if (touching || now - touchEndAt < 1500 || now - lastUserScroll < 200) lastUserScroll = now; // 손가락·관성·휠 스크롤
    follow = pbody.scrollHeight - pbody.scrollTop - pbody.clientHeight < 24;
  },
  { passive: true },
);
pbody.addEventListener(
  'touchstart',
  () => {
    touching = true;
    lastUserScroll = performance.now();
  },
  { passive: true },
);
const touchOff = () => {
  touching = false;
  touchEndAt = performance.now();
};
pbody.addEventListener('touchend', touchOff, { passive: true });
pbody.addEventListener('touchcancel', touchOff, { passive: true });
pbody.addEventListener(
  'wheel',
  () => {
    lastUserScroll = performance.now();
  },
  { passive: true },
);
pbody.addEventListener('pointerdown', e => {
  if (e.pointerType === 'mouse') lastUserScroll = performance.now();
});
function showPanel(m) {
  panelMode = m;
  document.querySelectorAll('.ptab').forEach(b => b.classList.toggle('on', b.dataset.p === m));
  logEl.hidden = m !== 'log';
  cview.hidden = m !== 'c';
  $('#pdl').hidden = m !== 'c';
  $('#pclear').hidden = m !== 'log';
  if (m === 'log') {
    follow = true;
    flushLog();
  }
}
document.querySelectorAll('.ptab').forEach(
  b =>
    (b.onclick = () => {
      setPanelOpen(true);
      showPanel(b.dataset.p);
    }),
);
// 디버그 로그 패널 접기 / 펴기 (상태는 기억)
const LSP = 'jawbreaker.panel.closed';
function setPanelOpen(open) {
  $('#panel').classList.toggle('collapsed', !open);
  const b = $('#ptoggle');
  b.textContent = open ? '▾ 닫기' : '▴ 열기';
  b.title = open ? '디버그 로그 닫기' : '디버그 로그 열기';
  try {
    localStorage.setItem(LSP, open ? '0' : '1');
  } catch (e) {}
  if (open && panelMode === 'log') {
    follow = true;
    flushLog();
  }
  render();
}
$('#ptoggle').onclick = () => setPanelOpen($('#panel').classList.contains('collapsed'));
try {
  if (localStorage.getItem(LSP) === '1') setPanelOpen(false);
} catch (e) {}
$('#pclear').onclick = () => {
  logQ = [];
  logEl.innerHTML = '';
  follow = true;
};
$('#pcopy').onclick = async () => {
  flushLog();
  const t =
    panelMode === 'log'
      ? [...logEl.querySelectorAll('.tx')].map(x => x.textContent).join('\n')
      : lastC || cview.textContent;
  try {
    await navigator.clipboard.writeText(t);
    addLog('복사됨', 'sys');
  } catch (e) {
    const r = document.createRange();
    r.selectNodeContents(panelMode === 'log' ? logEl : cview);
    const s = getSelection();
    s.removeAllRanges();
    s.addRange(r);
    addLog('복사 권한이 없어 선택만 해 두었습니다', 'sys');
  }
};
$('#pdl').onclick = () => {
  if (lastC) download(lastCName, lastC);
};
(function () {
  const grip = $('#grip'),
    panel = $('#panel');
  let drag = false;
  grip.addEventListener('pointerdown', e => {
    drag = true;
    grip.setPointerCapture(e.pointerId);
  });
  grip.addEventListener('pointermove', e => {
    if (!drag) return;
    const h = Math.max(90, Math.min(innerHeight * 0.75, innerHeight - e.clientY));
    panel.style.height = h + 'px';
  });
  grip.addEventListener('pointerup', () => {
    drag = false;
  });
})();

/* ----- run / compile ----- */
function pickMain() {
  if (active.endsWith('.jb') && isFileP(active)) return active;
  try {
    const pj = readProject(files);
    if (pj.main && isFileP(normPath(pj.main))) return normPath(pj.main);
  } catch (e) {}
  return isFileP('main.jb') ? 'main.jb' : null;
}
function handleErr(e) {
  if (e instanceof JBError) {
    addLog(`✖ ${e.file ? e.file + ':' + e.line : ''}  ${e.message}`, 'err');
    if (e.file && (isFileP(e.file) || isDoc(e.file))) openFile(e.file, e.line);
  } else addLog('내부 오류: ' + ((e && e.message) || e), 'err');
  setPanelOpen(true);
  showPanel('log');
}
