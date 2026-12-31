const patchNotes = () => PATCH_NOTES[LANG] || PATCH_NOTES.en;
async function openSettings() {
  const form = document.createElement('div');
  form.className = 'mform';
  const row = (label, el, hint) => {
    const d = document.createElement('div');
    d.className = 'mrow';
    const s = document.createElement('span');
    s.textContent = label;
    d.append(s, el);
    if (hint) d.appendChild(hint);
    form.appendChild(d);
    return el;
  };
  const seg = (opts, get, set) => {
    // 둘 중 하나 고르기 — 누르면 바로 적용
    const box = document.createElement('div');
    box.className = 'seg';
    const mark = () => {
      for (const b of box.children) b.classList.toggle('on', b.dataset.v === get());
    };
    for (const [v, t] of opts) {
      const b = document.createElement('button');
      b.type = 'button';
      b.dataset.v = v;
      b.textContent = t;
      b.onclick = () => {
        set(v);
        mark();
      };
      box.appendChild(b);
    }
    mark();
    return box;
  };
  const lsel = document.createElement('select');
  lsel.dataset.noi18n = '';
  for (const [v, t] of LANGS) {
    const o = document.createElement('option');
    o.value = v;
    o.textContent = t;
    lsel.appendChild(o);
  }
  lsel.value = LANG;
  lsel.onchange = () => setLang(lsel.value);
  row('언어', lsel);
  // 램 한도: [자동] · [직접 정함] + 슬라이더 (128 단위) + 숫자 칸 (쳐서 바꿈 · 칸을 떠나면 범위로 맞춤)
  const ramBox = document.createElement('div');
  ramBox.style.cssText = 'display:flex;flex-direction:column;gap:8px';
  const rng = document.createElement('input');
  rng.type = 'range';
  rng.min = RAM_MIN;
  rng.max = RAM_MAX;
  rng.step = 128;
  const num = document.createElement('input');
  num.type = 'number';
  num.min = RAM_MIN;
  num.max = RAM_MAX;
  num.step = 1;
  num.inputMode = 'numeric';
  const mb = document.createElement('span');
  mb.textContent = 'MB';
  mb.dataset.noi18n = '';
  const rr = document.createElement('div');
  rr.className = 'ramrow';
  rr.append(rng, num, mb);
  const range = document.createElement('div');
  range.className = 'mhint';
  range.dataset.noi18n = '';
  range.textContent = RAM_MIN + ' MB ~ ' + RAM_MAX + ' MB';
  let lastMb = ramGet() === 'auto' ? 1024 : ramGet();
  const ramShow = () => {
    const v = ramGet(),
      on = v !== 'auto';
    if (on) lastMb = v;
    rng.disabled = num.disabled = !on;
    rng.value = lastMb;
    if (document.activeElement !== num) num.value = lastMb;
  };
  const ramSeg = seg(
    [
      ['auto', '자동 (기기에 맞춤)'],
      ['set', '직접 정함'],
    ],
    () => (ramGet() === 'auto' ? 'auto' : 'set'),
    v => {
      ramSet(v === 'auto' ? 'auto' : lastMb);
      ramShow();
      showUse();
    },
  );
  rng.oninput = () => {
    ramSet(rng.value);
    ramShow();
    showUse();
  };
  num.oninput = () => {
    const v = +num.value;
    if (v >= RAM_MIN && v <= RAM_MAX) {
      ramSet(v);
      rng.value = v;
      lastMb = v;
      showUse();
    }
  };
  num.onchange = num.onblur = () => {
    ramSet(num.value);
    num.value = ramGet();
    ramShow();
    showUse();
  };
  ramBox.append(ramSeg, rr, range);
  const hint = document.createElement('div');
  hint.className = 'mhint';
  const use = document.createElement('div'),
    info = document.createElement('div');
  hint.append(use, info);
  info.textContent =
    '게임 실행 중 풀어 둔 이미지 · 소리 · 글자 그림이 쓰는 램의 상한입니다. 넘으면 오래 안 쓴 것부터 비우고, 다시 쓰일 때 다시 읽습니다. HTML · APK 로 내보낸 게임에도 들어갑니다 (EXE 제외).';
  let useT = '';
  const showUse = () => {
    // 지금 쓰는 양 / 한도 (바뀔 때만 고침)
    const st = JBMEM.stat(),
      t =
        `지금 사용 ${JBMEM.fmt(st.used)} / ${st.limit ? JBMEM.fmt(st.limit) : '무제한'}` +
        (st.cfg === 'auto' ? ' (자동)' : '');
    if (useT !== t) use.textContent = useT = t;
  };
  row('램 한도', ramBox, hint);
  ramShow();
  row('테마', seg(THEMES, uiGet, uiSet));
  const ver = document.createElement('div');
  ver.className = 'mver';
  ver.dataset.noi18n = '';
  ver.textContent = 'JawBreaker Lite v' + JB_VER;
  form.appendChild(ver);
  {
    const h = document.createElement('div');
    h.className = 'mrow';
    const t = document.createElement('span');
    t.textContent = '패치 노트';
    h.appendChild(t);
    form.appendChild(h);
    const pn = document.createElement('pre');
    pn.className = 'patch';
    pn.dataset.noi18n = '';
    pn.textContent = patchNotes();
    form.appendChild(pn);
  }
  showUse();
  const tm = setInterval(showUse, 500);
  try {
    await ask('⚙ 설정', '', [{ label: '닫기', value: null, primary: true }], form);
  } finally {
    clearInterval(tm);
  }
}

/* ===================== zip (외부 라이브러리 없음) ===================== */
const CRC_T = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    t[n] = c >>> 0;
  }
  return t;
})();
function crc32(u8) {
  let c = 0xffffffff;
  for (let i = 0; i < u8.length; i++) c = CRC_T[(c ^ u8[i]) & 255] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}
async function streamThrough(u8, ts) {
  return new Uint8Array(await new Response(new Blob([u8]).stream().pipeThrough(ts)).arrayBuffer());
}
async function deflateRaw(u8) {
  if (typeof CompressionStream === 'undefined') return null;
  try {
    return await streamThrough(u8, new CompressionStream('deflate-raw'));
  } catch (e) {
    return null;
  }
}
async function inflateRaw(u8) {
  if (typeof DecompressionStream === 'undefined')
    throw new Error('이 브라우저는 압축된 zip 을 풀 수 없습니다 (최신 브라우저에서 열어 주십시오)');
  return streamThrough(u8, new DecompressionStream('deflate-raw'));
}
// entries: [{name, data:Uint8Array}] — data 가 null 이면 폴더
async function makeZip(entries) {
  const enc = new TextEncoder(),
    parts = [],
    central = [];
  let off = 0;
  const d = new Date();
  const time = (d.getHours() << 11) | (d.getMinutes() << 5) | (d.getSeconds() >> 1);
  const date = ((d.getFullYear() - 1980) << 9) | ((d.getMonth() + 1) << 5) | d.getDate();
  for (const e of entries) {
    const nb = enc.encode(e.name),
      isDir = e.data == null,
      raw = isDir ? new Uint8Array(0) : e.data;
    const crc = isDir ? 0 : crc32(raw);
    let method = 0,
      comp = raw;
    if (!isDir && raw.length > 64) {
      const z = await deflateRaw(raw);
      if (z && z.length < raw.length) {
        method = 8;
        comp = z;
      }
    }
    const lh = new DataView(new ArrayBuffer(30));
    lh.setUint32(0, 0x04034b50, true);
    lh.setUint16(4, 20, true);
    lh.setUint16(6, 0x0800, true);
    lh.setUint16(8, method, true);
    lh.setUint16(10, time, true);
    lh.setUint16(12, date, true);
    lh.setUint32(14, crc, true);
    lh.setUint32(18, comp.length, true);
    lh.setUint32(22, raw.length, true);
    lh.setUint16(26, nb.length, true);
    lh.setUint16(28, 0, true);
    parts.push(lh.buffer, nb, comp);
    const ch = new DataView(new ArrayBuffer(46));
    ch.setUint32(0, 0x02014b50, true);
    ch.setUint16(4, 20, true);
    ch.setUint16(6, 20, true);
    ch.setUint16(8, 0x0800, true);
    ch.setUint16(10, method, true);
    ch.setUint16(12, time, true);
    ch.setUint16(14, date, true);
    ch.setUint32(16, crc, true);
    ch.setUint32(20, comp.length, true);
    ch.setUint32(24, raw.length, true);
    ch.setUint16(28, nb.length, true);
    ch.setUint32(38, isDir ? 0x10 : 0, true);
    ch.setUint32(42, off, true);
    central.push(ch.buffer, nb);
    off += 30 + nb.length + comp.length;
  }
  const cdSize = central.reduce((a, b) => a + b.byteLength, 0);
  const eo = new DataView(new ArrayBuffer(22));
  eo.setUint32(0, 0x06054b50, true);
  eo.setUint16(8, entries.length, true);
  eo.setUint16(10, entries.length, true);
  eo.setUint32(12, cdSize, true);
  eo.setUint32(16, off, true);
  return new Blob([...parts, ...central, eo.buffer], { type: 'application/zip' });
}
function decodeBytes(u8, utf8Only) {
  try {
    return new TextDecoder('utf-8', { fatal: true }).decode(u8);
  } catch (e) {
    if (!utf8Only) {
      try {
        return new TextDecoder('euc-kr').decode(u8);
      } catch (e2) {}
    }
    return new TextDecoder('utf-8').decode(u8);
  }
}
function decodeText(u8) {
  return decodeBytes(u8)
    .replace(/^\uFEFF/, '')
    .replace(/\r\n?/g, '\n');
}
const SRC_EXT = /\.(jb|jbl|jbs)$/i;
const IN_EXT = /\.(jb|jbl|jbs|json|tl|png|jpe?g|gif|webp|bmp|wav|mp3|ogg|m4a|ttf|otf|jbx)$/i; // 불러오는 파일 (소스 · JSON + 이미지 · 소리 · 글꼴)
async function readZip(buf) {
  const u8 = new Uint8Array(buf),
    dv = new DataView(buf);
  let eo = -1;
  for (let i = u8.length - 22; i >= Math.max(0, u8.length - 22 - 65535); i--) {
    if (dv.getUint32(i, true) === 0x06054b50) {
      eo = i;
      break;
    }
  }
  if (eo < 0) throw new Error('zip 파일이 아니거나 손상되었습니다');
  const cnt = dv.getUint16(eo + 10, true);
  let p = dv.getUint32(eo + 16, true);
  const out = [];
  for (let k = 0; k < cnt; k++) {
    if (p + 46 > u8.length || dv.getUint32(p, true) !== 0x02014b50) throw new Error('zip 목록이 손상되었습니다');
    const flag = dv.getUint16(p + 8, true),
      method = dv.getUint16(p + 10, true),
      csize = dv.getUint32(p + 20, true);
    const nlen = dv.getUint16(p + 28, true),
      xlen = dv.getUint16(p + 30, true),
      clen = dv.getUint16(p + 32, true),
      lo = dv.getUint32(p + 42, true);
    const name =
      flag & 0x800
        ? new TextDecoder('utf-8').decode(u8.subarray(p + 46, p + 46 + nlen))
        : decodeBytes(u8.subarray(p + 46, p + 46 + nlen));
    p += 46 + nlen + xlen + clen;
    if (name.endsWith('/')) {
      out.push({ name, dir: true });
      continue;
    }
    if (!IN_EXT.test(name)) {
      out.push({ name, other: true });
      continue;
    }
    if (flag & 1) {
      out.push({ name, bad: '암호가 걸려 있음' });
      continue;
    }
    try {
      // 항목마다 따로 — 하나가 깨져도 나머지는 계속 불러옴
      const ds = lo + 30 + dv.getUint16(lo + 26, true) + dv.getUint16(lo + 28, true);
      const comp = u8.subarray(ds, ds + csize);
      if (method === 0) out.push({ name, data: comp });
      else if (method === 8) out.push({ name, data: await inflateRaw(comp) });
      else out.push({ name, bad: `지원하지 않는 압축 방식(${method})` });
    } catch (e) {
      out.push({ name, bad: '압축을 풀지 못함' });
    }
  }
  return out;
}

/* ===================== 프로젝트 열기 · 만들기 · 내보내기 ===================== */
const $start = $('#start'),
  $modal = $('#modal');
function projName(f) {
  try {
    return readProject(f || files).name || '';
  } catch (e) {
    return '';
  }
}
function safeName(n) {
  return (n || '').replace(/[\\/:*?"<>|\x00-\x1f]+/g, '_').replace(/^[\s.]+|[\s.]+$/g, '') || 'jawbreaker-project';
}
function allDirsOf(f, d) {
  const s = new Set();
  const add = p => {
    for (let x = dirOf(p); x; x = dirOf(x)) s.add(x);
  };
  for (const k of Object.keys(f)) add(k);
  for (const x of d) {
    s.add(x);
    add(x);
  }
  return s;
}
// 팝업 선택 상자 — 선택한 버튼의 value (닫으면 null)
function ask(title, msg, btns, form) {
  return new Promise(res => {
    $('#m-title').textContent = title;
    $('#m-msg').textContent = msg || '';
    const mf = $('#m-form');
    mf.replaceChildren(...(form ? [form] : []));
    mf.hidden = !form;
    const box = $('#m-btns');
    box.innerHTML = '';
    const done = v => {
      $modal.hidden = true;
      document.removeEventListener('keydown', onKey, true);
      res(v);
    };
    const onKey = e => {
      if (e.key === 'Escape') {
        e.preventDefault();
        e.stopPropagation();
        done(null);
      }
    };
    for (const b of btns) {
      const el = document.createElement('button');
      el.type = 'button';
      el.className = 'btn' + (b.primary ? ' primary' : '');
      el.textContent = b.label;
      el.onclick = () => done(b.value);
      box.appendChild(el);
    }
    $modal.onclick = e => {
      if (e.target === $modal) done(null);
    };
    document.addEventListener('keydown', onKey, true);
    $modal.hidden = false;
    const first = box.querySelector('.primary') || box.firstChild;
    if (first) first.focus();
  });
}
async function zipBlob(f, d, name) {
  const nm = safeName(name),
    root = nm + '/';
  const ents = [{ name: root, data: null }];
  const enc = new TextEncoder();
  for (const x of [...allDirsOf(f, d)].sort()) ents.push({ name: root + x + '/', data: null });
  for (const k of Object.keys(f).sort())
    ents.push({ name: root + k, data: isImg(k) ? dataUrlToBytes(f[k]) : enc.encode(f[k]) });
  return makeZip(ents);
}
async function exportZip(f, d, name) {
  const nm = safeName(name);
  downloadBlob(nm + '.zip', await zipBlob(f, d, name));
  return nm + '.zip';
}
/* ----- 연결된 zip: 처음 만들 때 zip 을 받고, 저장할 때마다 그 zip 파일을 덮어씀 (다시 내려받지 않음) -----
   브라우저의 파일 시스템 접근(showSaveFilePicker)이 되는 곳(Chrome · Edge 에서 이 파일을 직접 연 경우)에서만.
   안 되는 곳(claude.ai 안 · Safari · Firefox · 휴대폰)에서는 처음 zip 만 내려받고, 이후 저장은 브라우저에만. */
const canLinkZip = () => typeof window.showSaveFilePicker === 'function';

function zipDb() {
  return new Promise((res, rej) => {
    if (typeof indexedDB === 'undefined') return rej(new Error('no idb'));
    const r = indexedDB.open('jawbreaker', 1);
    r.onupgradeneeded = () => r.result.createObjectStore('kv');
    r.onsuccess = () => res(r.result);
    r.onerror = () => rej(r.error);
  });
}
async function zipStore(h) {
  // 시작 화면 '계속하기' 로 같은 zip 을 다시 열 수 있게 파일 손잡이를 기억 (프로젝트 내용은 저장하지 않음)
  if (h) lastZip = h;
  try {
    const db = await zipDb();
    await new Promise(r => {
      const t = db.transaction('kv', 'readwrite');
      h ? t.objectStore('kv').put(h, 'zip') : t.objectStore('kv').delete('zip');
      t.oncomplete = t.onerror = r;
    });
  } catch (e) {}
}
async function zipRestore() {
  try {
    const db = await zipDb();
    lastZip = await new Promise(r => {
      const q = db.transaction('kv').objectStore('kv').get('zip');
      q.onsuccess = () => r(q.result || null);
      q.onerror = () => r(null);
    });
  } catch (e) {
    lastZip = null;
  }
  if (lastZip && typeof lastZip.getFile !== 'function') lastZip = null;
  updateZipUI();
  if (!projectOpen) contUI();
}
function updateZipUI() {
  const b = document.getElementById('ziplink-l');
  if (!b) return;
  if (zipHandle) b.textContent = `zip 연결됨: ${zipHandle.name} (누르면 해제)`;
  else if (canLinkZip()) b.textContent = '저장할 zip 연결 (저장할 때 덮어쓰기)';
  else b.textContent = '이 브라우저는 파일에 직접 저장하지 못합니다 (저장 = zip 내려받기)';
}
// 새 zip 파일을 고르고 지금 상태를 씀. 안 되는 곳에서는 initial 일 때 처음 상태 zip 을 내려받음
async function linkZip(initial) {
  const fallback = async why => {
    if (initial) {
      try {
        const snap = { f: Object.assign({}, files), d: [...dirs] };
        const fn = await exportZip(snap.f, snap.d, projName());
        savedFrom(snap);
        addLog(
          `📦 처음 상태를 ${fn} 로 내려받았습니다 — ${why} 이후 저장은 브라우저에만 됩니다 (☰ zip으로 내보내기로 다시 받을 수 있음)`,
          'sys',
        );
      } catch (e) {}
    } else addLog(`✖ zip 연결을 할 수 없습니다 — ${why}`, 'err');
  };
  if (!canLinkZip()) return fallback('이 브라우저(또는 claude.ai 안)에서는 zip 파일을 덮어쓸 수 없어');
  try {
    zipHandle = await window.showSaveFilePicker({
      suggestedName: safeName(projName()) + '.zip',
      types: [{ description: 'zip', accept: { 'application/zip': ['.zip'] } }],
    });
  } catch (e) {
    if (e && e.name === 'AbortError') {
      if (initial) addLog('📦 zip 연결을 건너뛰었습니다 — ☰ 메뉴의 "저장할 zip 연결" 로 나중에 할 수 있습니다', 'sys');
      return;
    }
    return fallback('파일 선택 창을 열 수 없어 (claude.ai 안에서는 막혀 있음)');
  }
  zipWarned = false;
  await zipStore(zipHandle);
  updateZipUI();
  const ok = await writeZip(true);
  if (ok) {
    addLog(
      `📦 ${zipHandle.name} 에 연결했습니다 — 저장(💾 · Ctrl+S)과 zip 내보내기가 이 파일을 바로 덮어씁니다`,
      'sys',
    );
    toast('💾 저장됨 · ' + zipHandle.name);
  }
}
async function unlinkZip() {
  zipHandle = null;
  updateZipUI();
  addLog('📦 zip 연결을 해제했습니다 — 다음 저장 때 저장할 zip 을 다시 고릅니다', 'sys');
}
// 저장할 때: 연결된 zip 을 지금 상태로 덮어씀 (여러 번 겹치면 한 번 더)
// jsonOnly: 실행 중 genJson 이 만든 파일만 zip 에 넣음 — 나머지는 마지막으로 저장한 상태 그대로 (저장 안 한 코드 수정은 넣지 않음)
const jsonPend = new Map();
let zipAgainFull = false,
  jsonWarned = false;
function writeZip(quiet, jsonOnly) {
  if (!zipHandle) return Promise.resolve(false);
  if (zipBusy) {
    zipAgain = true;
    if (!jsonOnly) zipAgainFull = true;
    return zipBusy.then(() => zipNext || Promise.resolve(false));
  }
  const h = zipHandle,
    wrote = new Map(jsonPend);
  let snap;
  if (jsonOnly) {
    if (!Object.keys(savedSnap.files).length) return Promise.resolve(false); // 아직 한 번도 저장하지 않은 프로젝트
    const f = Object.assign({}, savedSnap.files),
      d = new Set(savedSnap.dirs ? savedSnap.dirs.split('|') : []);
    for (const [p, t] of wrote) {
      f[p] = t;
      for (let x = dirOf(p); x; x = dirOf(x)) d.add(x);
    }
    snap = { f, d: [...d], n: projName(f) };
  } else snap = { f: Object.assign({}, files), d: [...dirs], n: projName() };
  zipBusy = (async () => {
    try {
      if (h.queryPermission && (await h.queryPermission({ mode: 'readwrite' })) !== 'granted') {
        if (!h.requestPermission || (await h.requestPermission({ mode: 'readwrite' })) !== 'granted')
          throw new Error('zip 파일에 쓸 권한이 없습니다');
      }
      const w = await h.createWritable();
      await w.write(await zipBlob(snap.f, snap.d, snap.n));
      await w.close();
      if (zipHandle === h) {
        // 파일이 갱신됨 → 저장됨
        if (jsonOnly) {
          for (const [p, t] of wrote) savedSnap.files[p] = t;
          savedSnap.dirs = [...snap.d].sort().join('|');
          updateDirtyUI();
        } else savedFrom(snap);
        for (const [p, t] of wrote) if (jsonPend.get(p) === t) jsonPend.delete(p);
      }
      if (!quiet) toast('💾 저장됨 · ' + h.name + ' 갱신');
      zipWarned = false;
      return true;
    } catch (e) {
      toast(`✖ ${h.name} 에 쓰지 못했습니다 (저장 안 됨)`, true);
      if (!zipWarned) {
        zipWarned = true;
        addLog(
          `✖ ${h.name} 을(를) 갱신하지 못했습니다: ${e.message || e} (저장 안 됨 · ☰ 의 zip 연결을 다시 해 보십시오)`,
          'err',
        );
      }
      return false;
    } finally {
      zipBusy = null;
      zipNext = null;
      if (zipAgain) {
        const full = zipAgainFull;
        zipAgain = false;
        zipAgainFull = false;
        zipNext = writeZip(quiet, !full);
      }
    }
  })();
  return zipBusy;
}
async function exportCurrent() {
  if (!isDoc(active) && !isImg(active) && Object.hasOwn(files, active)) files[active] = ta.value;
  if (zipHandle) {
    // 연결된 zip 을 직접 덮어씀
    const ok = await writeZip();
    addLog(
      ok
        ? `📦 ${zipHandle.name} 을(를) 덮어썼습니다 (파일 ${Object.keys(files).length}개)`
        : `✖ ${zipHandle && zipHandle.name} 에 쓰지 못했습니다 — 아래 오류 참고`,
      ok ? 'sys' : 'err',
    );
    showPanel('log');
    return;
  }
  if (canLinkZip()) {
    await linkZip(false);
    showPanel('log');
    return;
  } // 파일을 골라 직접 쓰고, 이후 저장도 그 파일에
  try {
    const fn = await exportZip(files, dirs, projName());
    addLog(
      `📦 ${fn} 내려받음 (파일 ${Object.keys(files).length}개) — 이 브라우저는 파일에 직접 쓸 수 없어 새 파일로 받습니다 (Chrome · Edge · Android Chrome 에서 HTML 파일을 직접 열면 바로 저장됨)`,
      'sys',
    );
  } catch (e) {
    addLog('내보내기 실패: ' + (e.message || e), 'err');
  }
  showPanel('log');
}
// 저장된 프로젝트를 덮어쓰기 전에 확인. true 면 진행
async function confirmReplace(what) {
  if (!projectOpen || !isDirty()) return true; // 파일에 다 저장돼 있으면 그냥 진행
  const nm = projName() || '(이름 없음)';
  const v = await ask(what, `지금 프로젝트 '${nm}' 에 저장되지 않은 변경이 있습니다.`, [
    { label: '저장하고 진행', value: 'save', primary: true },
    { label: '저장하지 않고 진행', value: 'go' },
    { label: '취소', value: null },
  ]);
  if (!v) return false;
  if (v === 'save' && !(await flushSave())) {
    await ask('저장 실패', '파일을 갱신하지 못해 진행하지 않습니다.', [{ label: '확인', value: null }]);
    return false;
  }
  return true;
}
// 새 프로젝트 상태를 적용하고 에디터 화면으로
function applyProject(f, d, first, fromFile) {
  if (ctl) ctl.stop = true;
  sndStopAll();
  try {
    hist.clear();
  } catch (e) {} // 다른 프로젝트 → 되돌리기 기록 새로
  zipHandle = null;
  zipWarned = false;
  zipAsked = false;
  updateZipUI(); // 다른 프로젝트 → zip 연결 새로
  files = f;
  dirs = new Set(d || []);
  dirs.add('lib');
  let main = null;
  try {
    const m = normPath(readProject(files).main || '');
    if (m && isFileP(m)) main = m;
  } catch (e) {}
  active =
    first && isFileP(first)
      ? first
      : main ||
        (isFileP('main.jb')
          ? 'main.jb'
          : Object.keys(files).find(k => k.endsWith('.jb')) || Object.keys(files).find(isJbsRoot));
  openTabs = [active];
  projectOpen = true;
  if (fromFile) takeSnap();
  else savedSnap = { files: {}, dirs: '' }; // 파일에서 연 상태는 저장됨 · 새로 만든 것은 파일에 쓰기 전까지 저장 안 됨
  enterEditor();
}
function enterEditor() {
  projectOpen = true;
  $start.hidden = true;
  closeMenu();
  if (!$('#explorer').hidden) closeExplorer();
  exs.sel = '';
  exs.selType = '';
  exs.openDirs = new Set(['lib']);
  lastC = '';
  cview.textContent = '// [C 변환] 버튼을 누르면 여기에 C 코드가 생성됩니다.';
  openFile(active);
  showPanel('log');
  addLog(
    `📂 프로젝트 '${projName() || '(이름 없음)'}' — ▶ 실행 / C 변환 · ☰ 새 파일 · 불러오기 · zip 내보내기 · 📁 파일·폴더 관리`,
    'sys',
  );
}
function newProjectFiles(name, withExample) {
  const nm =
    (name || '')
      .replace(/[\r\n]+/g, ' ')
      .replace(/\/\//g, '/')
      .trim() || tr('새 프로젝트');
  if (withExample) {
    const f = JSON.parse(JSON.stringify(DEFAULT_FILES));
    f['project.jbs'] = f['project.jbs'].replace(/^name = .*$/m, 'name = ' + nm);
    return { files: f, dirs: [...DEFAULT_DIRS] };
  }
  return {
    files: {
      'project.jbs': `${tr('// Jawbreaker 프로젝트 파일 — 이 파일이 있는 폴더가 프로젝트 최상위입니다.')}
jbs 1
name = ${nm}
main = main.jb
`,
      'main.jb': `${tr('// 코드는 run{ } 안에 써야 실행됩니다.')}
Use jawbreaker call jaw;

run{
    print("Hello, ${nm.replace(/["\\%]/g, '')}");
}
`,
    },
    dirs: ['lib'],
  };
}

/* 새 서버 프로젝트 (jdh new server 와 같은 파일 · 틀은 SDK 의 templates/server — editor/build.py 가 SRV_TPL 에 넣음)
 *   main = server.jb · server.js · server.py · server.php · server.bat (run.bat 없음) · serverSettings.json · jb 는 lib/zerkit.jbl · lib/ServerKit.jbx · www/ */
const SRV_TPL = /*__SRV_TPL__*/ {};
function newServerFiles(name, kind) {
  const nm =
      (name || '')
        .replace(/[\r\n]+/g, ' ')
        .replace(/\/\//g, '/')
        .trim() || tr('새 프로젝트'),
    T = SRV_TPL,
    code = kind === 'jb' ? 'server.jb' : kind === 'node' ? 'server.js' : kind === 'php' ? 'server.php' : 'server.py';
  if (!T[code]) throw new Error('서버 틀이 없습니다 (editor/build.py 로 다시 만드십시오)');
  const f = {
    'project.jbs': `${tr('// Jawbreaker 프로젝트 파일 — 이 파일이 있는 폴더가 프로젝트 최상위입니다.')}\njbs 1\nname = ${nm}\nmain = ${code}\n`,
    [code]: T[code],
    'server.bat': T['server-' + kind + '.bat'],
    'serverSettings.json': T['serverSettings.json'],
  };
  const dirs = ['lib'];
  if (kind === 'jb') {
    f['lib/zerkit.jbl'] = T['zerkit.jbl'];
    if (T['ServerKit.jbx.b64'])
      f['lib/ServerKit.jbx'] = bytesToDataUrl(
        'ServerKit.jbx',
        Uint8Array.from(atob(T['ServerKit.jbx.b64']), c => c.charCodeAt(0)),
      );
    dirs.push('www');
  } else {
    const bf = kind === 'node' ? 'jdh_bridge.js' : kind === 'php' ? 'jdh_bridge.php' : 'jdh_bridge.py';
    f[bf] = T[bf];
  }
  return { files: f, dirs };
}

/* ----- 불러오기 ----- */
// 선택·드롭된 파일들 → {entries:[{path,text}|{path,dir}], label, kind, ignored, bad}
async function collectEntries(list) {
  const entries = [],
    bad = [];
  let label = '',
    fromZip = false,
    fromDir = false,
    ignored = 0;
  for (const f of list) {
    const rel = (f.webkitRelativePath || f.name).replace(/\\/g, '/');
    if (f.webkitRelativePath) {
      fromDir = true;
      if (!label) label = rel.split('/')[0];
    }
    if (/\.zip$/i.test(f.name)) {
      fromZip = true;
      if (!label) label = f.name.replace(/\.zip$/i, '');
      for (const it of await readZip(await f.arrayBuffer())) {
        if (it.dir) entries.push({ path: it.name, dir: true });
        else if (it.data)
          entries.push({
            path: it.name,
            text: isImg(it.name) ? bytesToDataUrl(it.name, it.data) : decodeText(it.data),
          });
        else if (it.bad) bad.push(`${it.name} — ${it.bad}`);
        else ignored++;
      }
    } else if (SRC_EXT.test(f.name) || /\.(json|tl)$/i.test(f.name)) {
      entries.push({ path: rel, text: decodeText(new Uint8Array(await f.arrayBuffer())) });
    } else if (isImg(f.name)) {
      /*DEV-START*/ if (JBX_RE.test(f.name) && !f.webkitRelativePath) {
        entries.push({ path: 'lib/' + f.name, text: bytesToDataUrl(f.name, new Uint8Array(await f.arrayBuffer())) });
        continue;
      } /*DEV-END*/
      entries.push({ path: rel, text: bytesToDataUrl(f.name, new Uint8Array(await f.arrayBuffer())) });
    } else ignored++;
  }
  return { entries, label, fromZip, fromDir, ignored, bad };
}
function cleanEntryPath(e) {
  let p = e.path.replace(/\\/g, '/').replace(/^\/+/, '').replace(/\/+$/, '');
  if (/(^|\/)__MACOSX(\/|$)/.test(p) || /(^|\/)\._/.test(p)) return null;
  p = normPath(p);
  if (!p) return null;
  if (!e.dir) {
    const d = dirOf(p);
    p = (d ? d + '/' : '') + fixName(baseOf(p));
  } // 파일 이름의 공백 · 점 등 → _
  return e.dir ? p : p.replace(SRC_EXT, m => m.toLowerCase());
}
// 불러온 파일 목록 → 프로젝트 {files, dirs, skipped, createdJbs}
function buildImported(entries, label) {
  const clean = [];
  for (const e of entries) {
    const p = cleanEntryPath(e);
    if (p) clean.push(Object.assign({}, e, { path: p }));
  }
  const fe = clean.filter(e => !e.dir);
  if (!fe.some(e => SRC_EXT.test(e.path))) return { err: '불러올 .jb / .jbl / .jbs 파일이 없습니다' };
  // 프로젝트 최상위 = 가장 얕은 .jbs 가 있는 폴더 (없으면 공통 상위 폴더, lib 는 제외)
  const jbs = fe
    .filter(e => e.path.endsWith('.jbs'))
    .sort((a, b) => a.path.split('/').length - b.path.split('/').length);
  let root;
  if (jbs.length) root = dirOf(jbs[0].path);
  else {
    const src = fe.filter(e => SRC_EXT.test(e.path));
    let segs = dirOf(src[0].path).split('/').filter(Boolean);
    for (const e of src) {
      const s = dirOf(e.path).split('/').filter(Boolean);
      let i = 0;
      while (i < segs.length && i < s.length && segs[i] === s[i]) i++;
      segs = segs.slice(0, i);
    }
    const li = segs.indexOf('lib');
    if (li >= 0) segs = segs.slice(0, li);
    root = segs.join('/');
  }
  const pre = root ? root + '/' : '',
    nf = {},
    nd = new Set(['lib']),
    skipped = [];
  let jbsName = null;
  for (const e of clean) {
    if (pre && !e.path.startsWith(pre)) {
      if (!e.dir) skipped.push(`${e.path} — 프로젝트 폴더 밖`);
      continue;
    }
    const rel = e.path.slice(pre.length);
    if (!rel) continue;
    if (e.dir) {
      if (!pathRuleError(rel, true)) nd.add(rel);
      continue;
    }
    let why = pathRuleError(rel, false);
    if (!why && rel.endsWith('.jbs') && jbsName) why = `.jbs 파일은 하나만 둘 수 있습니다 (${jbsName})`;
    if (why) {
      skipped.push(`${rel} — ${why}`);
      continue;
    }
    if (rel.endsWith('.jbs')) jbsName = rel;
    nf[rel] = e.text;
  }
  if (!Object.keys(nf).length)
    return { err: '규칙에 맞는 파일이 없어 불러오지 못했습니다\n' + skipped.slice(0, 5).join('\n') };
  let createdJbs = false;
  if (!jbsName) {
    const jbFiles = Object.keys(nf).filter(k => k.endsWith('.jb'));
    const main =
      nf['main.jb'] !== undefined ? 'main.jb' : jbFiles.find(k => !k.includes('/')) || jbFiles[0] || 'main.jb';
    nf['project.jbs'] =
      `// 불러올 때 자동으로 만든 프로젝트 파일\njbs 1\nname = ${(label || '불러온 프로젝트').replace(/[\r\n]+/g, ' ')}\nmain = ${main}\n`;
    createdJbs = true;
  }
  return { files: nf, dirs: [...nd], skipped, createdJbs };
}
function importNotes(r, c) {
  const n = [];
  if (r.createdJbs) n.push('.jbs 파일이 없어서 project.jbs 를 새로 만들었습니다');
  if (r.skipped && r.skipped.length)
    n.push(
      `건너뛴 파일 ${r.skipped.length}개:\n  ` +
        r.skipped.slice(0, 8).join('\n  ') +
        (r.skipped.length > 8 ? '\n  …' : ''),
    );
  if (c.bad.length) n.push(`읽지 못한 파일 ${c.bad.length}개:\n  ` + c.bad.slice(0, 5).join('\n  '));
  if (c.ignored) n.push(`소스 · 이미지 파일이 아닌 항목 ${c.ignored}개는 무시했습니다`);
  return n;
}
// 프로젝트가 열린 상태에서 낱개 파일(.jb/.jbl) → 현재 프로젝트에 추가
// 파일 이름 고치기: 쓸 수 없는 글자(공백 · 점 · 괄호 …)는 _ 로 · 확장자는 소문자 ("Noto Sans KR.TTF" → "Noto_Sans_KR.ttf")
function fixName(n) {
  const i = n.lastIndexOf('.');
  if (i <= 0) return n;
  const stem =
    n
      .slice(0, i)
      .replace(/[^\p{L}\p{N}_-]+/gu, '_')
      .replace(/^_+|_+$/g, '') || 'file';
  return stem + '.' + n.slice(i + 1).toLowerCase();
}
async function addToProject(c) {
  const add = [],
    skipped = [],
    renamed = [],
    into = importDir;
  importDir = '';
  /*DEV-START*/ const jbxQ = []; /*DEV-END*/
  for (const e of c.entries) {
    if (e.dir) continue;
    /*DEV-START*/ if (JBX_RE.test(e.path)) {
      jbxQ.push(e);
      continue;
    } /*DEV-END*/
    const orig = baseOf(e.path);
    let p = fixName(orig.replace(SRC_EXT, m => m.toLowerCase()));
    if (p !== orig && p.toLowerCase() !== orig.toLowerCase()) renamed.push(`${orig} → ${p}`);
    if (into && !(p.endsWith('.jbl') && into.split('/')[0] !== 'lib'))
      p = into + '/' + p; // 선택한 폴더 안에 (.jbl 은 lib 안일 때만)
    else if (p.endsWith('.jbl')) p = 'lib/' + p;
    const why = pathRuleError(p, false);
    if (why) {
      skipped.push(`${p} — ${why}`);
      continue;
    }
    add.push({ p, text: e.text });
  }
  let list = add;
  const clash = add.filter(a => isFileP(a.p));
  if (clash.length) {
    const v = await ask('같은 이름의 파일이 있습니다', clash.map(a => a.p).join('\n'), [
      { label: '덮어쓰기', value: 'over', primary: true },
      { label: '겹치는 파일은 건너뛰기', value: 'skip' },
      { label: '취소', value: null },
    ]);
    if (!v) return;
    if (v === 'skip') {
      list = add.filter(a => !isFileP(a.p));
      clash.forEach(a => skipped.push(`${a.p} — 이미 있음`));
    }
  }
  for (const a of list) {
    files[a.p] = a.text;
    if (dirOf(a.p)) dirs.add(dirOf(a.p));
  }
  /*DEV-START*/ for (const e of jbxQ) await jbxImport(baseOf(e.path), e.text); /*DEV-END*/
  if (into) {
    for (let d = into; d; d = dirOf(d)) exs.openDirs.add(d);
  }
  persist();
  if (!$('#explorer').hidden) renderExplorer();
  if (list.length) {
    const cur = list.find(a => a.p === active);
    openFile(cur ? active : list[0].p);
  }
  addLog(
    `📂 파일 ${list.length}개를 프로젝트에 추가함${list.length ? ': ' + list.map(a => a.p).join(', ') : ''}`,
    'sys',
  );
  if (renamed.length) addLog(`✎ 쓸 수 없는 글자(공백 · 점 · 괄호 등)를 _ 로 바꿔 넣음: ${renamed.join(', ')}`, 'sys');
  for (const n of importNotes({ skipped }, c)) addLog(n, skipped.length ? 'err' : 'sys');
  showPanel('log');
}
function startMsg(t, ok) {
  const m = $('#st-msg');
  m.textContent = t || '';
  m.classList.toggle('ok', !!ok);
}
async function handleImport(list, ctx, handles) {
  if (!list || !list.length) return;
  const report = (t, err) => {
    if (ctx === 'start') startMsg(t, !err);
    else {
      addLog(t, err ? 'err' : 'sys');
      showPanel('log');
    }
  };
  let c;
  try {
    c = await collectEntries([...list]);
  } catch (e) {
    report('✖ ' + (e.message || e), true);
    return;
  }
  const hasJbs = c.entries.some(e => !e.dir && /\.jbs$/i.test(e.path));
  if (ctx === 'project' && !hasJbs && !c.fromZip && !c.fromDir) {
    if (!c.entries.length) {
      report('✖ 불러올 .jb / .jbl 파일(또는 이미지)이 없습니다', true);
      return;
    }
    return addToProject(c);
  }
  const r = buildImported(c.entries, c.label);
  if (r.err) {
    report('✖ ' + r.err, true);
    return;
  }
  if (!(await confirmReplace('프로젝트 불러오기'))) return;
  applyProject(r.files, r.dirs, null, true);
  addLog(`✔ 불러옴: ${c.label || '파일'} (파일 ${Object.keys(r.files).length}개)`, 'sys');
  if (handles && handles.length === 1 && c.fromZip && /\.zip$/i.test(handles[0].name)) {
    // 연 zip 에 바로 저장되게 연결
    zipHandle = handles[0];
    zipWarned = false;
    await zipStore(zipHandle);
    updateZipUI();
    addLog(
      `🔗 ${zipHandle.name} 에 연결했습니다 — 저장(💾 · Ctrl+S)과 zip 내보내기가 이 파일을 바로 덮어씁니다`,
      'sys',
    );
  }
  for (const n of importNotes(r, c)) addLog(n, r.skipped.length || c.bad.length ? 'err' : 'sys');
}
