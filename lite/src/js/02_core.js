/* ===================== Jawbreaker core ===================== */
class JBError extends Error {
  constructor(m, line, file) {
    super(m);
    this.line = line;
    this.file = file;
  }
}
const STOP = { stop: true },
  TERM = { terminate: true };
// break() / return() 가 던지는 신호 — target 은 빠져나갈(되돌아갈) loop / if 노드
class JBJump {
  constructor(kind, target) {
    this.kind = kind;
    this.target = target;
  }
}
class JBSend {
  constructor(path) {
    this.path = path;
  }
} // sendto("경로") — 지금 run 을 끝내고 그 파일로 넘어감
class JBRet {
  constructor(v) {
    this.v = v;
  }
}
// 값 함수 (syncDepth > 0) 안의 returnVal(값): throw 대신 이 표지를 돌려줌 (V8 에서 throw 가 느림 · 뜻은 같음) — seq · block · runIf · runLoop 가 그대로 넘기고 callValue · callFn · jbCall 이 받음
const RETS = { v: undefined };
// goTo(줄); — 그 줄의 문장으로 넘어감. 지금 블록부터 바깥 블록 쪽으로 그 줄을 찾음 (못 찾고 빠져나가면 이 메시지가 오류로)
class JBGoto extends JBError {
  constructor(to, n) {
    super(
      `goTo(${to}): ${to}번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)`,
      n.line,
      n.file,
    );
    this.to = to;
  }
} // return(값); — 값을 돌려주는 함수에서 빠져나감
const DIS_ID = 'DisPlayer'; // 내장 디스플레이 라이브러리 id
const OJE_ID = 'obJector'; // 3D 내장 라이브러리 (0.9.2 · DisPlayer 의 형제 · 같이 못 씀 · 2D 는 UI 로만) — 실행기 check.c 의 OJE_FUNCS 와 같음
const OJE_FUNCS = {
  setFog: { params: ['any', 'mat13', 'float', 'color', 'float', 'float', 'int', 'int', 'string'] },
  setFogWind: { params: ['mat13'] },
  setCube: { params: ['mat13', 'mat13', 'string', 'color'] },
  setSphere: { params: ['mat13', 'mat13', 'string', 'color'] },
  setPlane: { params: ['mat13', 'mat13', 'string', 'color'] },
  setMesh: { params: ['mat13', 'mat13', 'string', 'compound', 'compound', 'color'] },
  setModel: { params: ['mat13', 'mat13', 'string', 'string'] },
  setCamera: { params: ['mat13', 'mat13'] },
  setFov: { params: ['float'] },
  orbitCamera: { params: ['float', 'float', 'float'] },
  orbitDrag: { params: ['bit'] },
  setLight: { params: ['mat13', 'float'] },
  setAmbient: { params: ['float'] },
  setObjLight: { params: ['string', 'float', 'color'] },
  setPoint: { params: ['string', 'mat13'] },
  setModelPos: { params: ['string', 'mat13'] },
  moveModel: { params: ['string', 'mat13', 'int'] },
  rotateModel: { params: ['string', 'mat13', 'int'] },
  setRotation: { params: ['string', 'mat13'] },
  setModelScale: { params: ['string', 'mat13'] },
  setRenderMode: { params: ['string'] },
  setRenderDistance: { params: ['int'] },
  moveEase: { params: ['string', 'mat13', 'int'] },
  setPanel: { params: ['any', 'any', 'string', 'color'] },
  setPolyPanel: { params: ['mat12', 'mat12', 'mat12', 'mat12', 'string', 'color'] },
};
let OJE_GEN = 0; // obJector: 실행마다 하나 (지난 실행의 프레임 반복이 새 실행의 화면을 건드리지 않게)
const OBJ_RE = /\.obj$/i; // 3D 모델 (obJector · mag.importFile)
const usesDisp = m => {
  const v = Object.values(m.uses);
  return v.includes(DIS_ID) || v.includes(OJE_ID);
}; // DisPlayer 또는 obJector (형제)
const DIS_FUNCS = {
  waitF: { params: ['int'] },
  setFog: { params: ['any', 'mat12', 'float', 'color', 'float', 'float', 'int', 'int', 'string'] },
  setFogTexture: { params: ['string', 'string'] },
  setFogRise: { params: ['string', 'float'] },
  setFogWind: { params: ['mat12'] },
  offFog: { params: ['string'] },
  clearFog: { params: [] },
  setVsync: { params: ['bit'] },
  setFullscreen: { params: ['bit'] },
  setDisplay: { params: [] },
  setDisplayColor: { params: ['string'] },
  setFont: { params: ['string'] },
  setupObject: { params: [] },
  setObject: { params: ['mat12', 'string', 'mat12', 'color'] },
  setObjScale: { params: ['string', 'mat12'] },
  setObjPos: { params: ['string', 'mat12'] },
  getVar: { params: ['string', 'string'] },
  moveObj: { params: ['string'] },
  moveEase: { params: ['string', 'mat12', 'int'] },
  setText: { params: ['mat12', 'string', 'string', 'float', 'bit', 'color'] },
  nudgeObj: { params: ['string', 'mat12', 'float', 'float'] },
  setTextNudge: { params: ['string', 'string'] },
  setObjNudge: { params: ['string', 'string'] },
  enableScreenScale: { params: [] },
  disableScreenScale: { params: [] },
  setResol: { params: ['int'] },
  setParent: { params: [] },
  setLink: { params: ['string', 'string'] },
  removeObj: { params: ['string'] },
  cloneObj: { params: ['string', 'string'] },
  escParent: { params: ['string'] },
  splitParent: { params: ['string'] },
  setObjLayer: { params: ['string', 'int'] },
  ascendObjLayer: { params: ['string', 'int'] },
  setTxtContent: { params: ['string', 'string'] },
  tagObj: { params: ['string', 'string'] },
  setObjCyl: { params: ['mat12', 'string', 'float', 'color'] },
  setObjFan: { params: ['mat12', 'string', 'float', 'float', 'float', 'color'] },
  setFanAngle: { params: ['string', 'float'] },
  setFanPivot: { params: ['string', 'float'] },
  setGraph: { params: ['mat12', 'mat12', 'string', 'mat12', 'list', 'float', 'mat12', 'color', 'color', 'color'] },
  setGraphGrid: { params: ['string', 'mat12'] },
  setGraphRatio: { params: ['string', 'list'] },
  setGraphLine: { params: ['string', 'float'] },
  setGraphHighlight: { params: ['string', 'mat12'] },
  setGraphColor: { params: ['string', 'color', 'color', 'color'] },
  setGraphText: { params: ['string', 'mat12', 'string'] },
  setGphCont: { params: ['string', 'any', 'mat12'] },
  setObjPlg: { params: ['mat12', 'mat12', 'mat12', 'mat12', 'string', 'color'] },
  setObjAlpha: { params: ['string', 'float'] },
  disableObj: { params: ['string'] },
  enableObj: { params: ['string'] },
  setObjColor: { params: ['string', 'color'] },
  setObjOverlay: { params: ['string', 'color', 'int'] },
  setGlow: { params: ['string', 'color', 'float'] },
  rotateObj: { params: ['string', 'float', 'int'] },
  setRenderLimit: { params: ['int'] },
  setTilemap: { params: ['mat12', 'string'] },
};
// 'for ms' 로 시간을 들여 바뀌는 명령 (moveObj 처럼 다 바뀌면 다음 줄)
const TWEEN_SET = new Set([
  'setObjPos',
  'setObjScale',
  'setObjAlpha',
  'setObjColor',
  'setObjOverlay',
  'setFanAngle',
  'setFanPivot',
]);
// id 란에 "<태그>" 를 쓸 수 있는 명령: 명령 → id 가 몇 번째 값인지
const TAG_ARG = {
  setTextNudge: 0,
  setObjNudge: 0,
  setObject: 1,
  setText: 2,
  setObjScale: 0,
  setObjPos: 0,
  moveObj: 0,
  moveEase: 0,
  nudgeObj: 0,
  removeObj: 0,
  escParent: 0,
  splitParent: 0,
  setObjLayer: 0,
  ascendObjLayer: 0,
  tagObj: 0,
  getVar: 0,
  setObjCyl: 1,
  setObjFan: 1,
  setFanAngle: 0,
  setFanPivot: 0,
  setGraph: 2,
  setGraphGrid: 0,
  setGraphRatio: 0,
  setGraphLine: 0,
  setGraphHighlight: 0,
  setGraphColor: 0,
  setGraphText: 0,
  setGphCont: 0,
  setObjAlpha: 0,
  setObjColor: 0,
  setObjOverlay: 0,
  setGlow: 0,
  rotateObj: 0,
  setObjTexture: 0,
  wearTexture: 0,
  rotateTexture: 0,
  applyAnime: 0,
  runAnime: 0,
  breakAnime: 0,
  setTxtContent: 0,
  disableObj: 0,
  enableObj: 0,
  setExistableScene: 1,
  setasButton: 0,
  setUi: 0,
  bindInput: 0,
  setLink: 0,
  setVelocity: 0,
  setVelocityX: 0,
  setVelocityY: 0,
  setAnchor: 0,
  setCollider: 2,
  setColider: 2,
  setTrigger: 2,
};
const hget = (o, k) => (Object.hasOwn(o, k) ? o[k] : undefined); // 이름표 객체 조회 — 'constructor' 같은 이름이 기본 속성으로 잡히지 않게
const isTagId = v => typeof v === 'string' && v.length > 2 && v[0] === '<' && v[v.length - 1] === '>';
// Canvas — DisPlayer 의 하위 내장 라이브러리 (입력)
const CAN_ID = 'Canvas';
// jaw.now… — 지금 시각 (이 컴퓨터의 시간대) · 읽을 때마다 새로 · nowDay = 요일 (0 일 · 1 월 … 6 토) · nowTime = 1970-01-01 UTC 부터의 초 (소수 = 밀리초)
const JAW_VARS = new Map([
  ['nowYear', 'int'],
  ['nowMonth', 'int'],
  ['nowDate', 'int'],
  ['nowDay', 'int'],
  ['nowHour', 'int'],
  ['nowMinute', 'int'],
  ['nowSecond', 'int'],
  ['nowMilli', 'int'],
  ['hasInputPermit', 'bit'],
  ['nowTime', 'float'],
  ['nowUtc', 'float'],
  ['inputText', 'string'],
  ['inputDone', 'bit'],
  ['Lang', 'string'],
  ['maxCore', 'int'],
  ['exFile', 'string'],
]);
// 시간대 (jaw.timeSetUtc · 프로그램 전체 · 실행마다 처음엔 이 컴퓨터의 시간대 = null) · 글자 입력 (jaw.textInput · inputText · inputDone · setInput) — C 엔진의 run.c · textin.c 와 같은 뜻
// jaw.setAlert — 브라우저 알림 (허락을 처음 한 번 물음) · 못 띄우면 화면 위에 잠깐 보임
const ALERTS = new Set();
let ALERT_T = 0,
  ALERT_N = 0;
function alertBusy() {
  const n = performance.now();
  if (n - ALERT_T > 1000) {
    ALERT_T = n;
    ALERT_N = 0;
  }
  return ++ALERT_N > 10;
}
function osAlert(t) {
  const N = window.Notification;
  const bar = () => {
    const e = document.createElement('div');
    e.textContent = t;
    e.className = 'jb-alert';
    e.setAttribute('role', 'status');
    e.style.cssText =
      'position:fixed;top:12px;left:50%;transform:translateX(-50%);max-width:min(90vw,480px);padding:10px 16px;border-radius:8px;background:#1e1f22;color:#dfe1e5;border:1px solid #43454a;font:14px/1.5 system-ui,sans-serif;white-space:pre-wrap;z-index:2147483000;box-shadow:0 4px 18px #0008';
    document.body.appendChild(e);
    setTimeout(() => e.remove(), 5000);
  };
  const show = () => {
    try {
      const n = new N(document.title || 'JawBreaker', { body: t });
      n.onclick = () => {
        window.focus();
        n.close();
      };
    } catch (_) {
      bar();
    }
  };
  if (!N || N.permission === 'denied') bar();
  else if (N.permission === 'granted') show();
  else
    try {
      Promise.resolve(N.requestPermission()).then(r => (r === 'granted' ? show : bar)(), bar);
    } catch (_) {
      bar();
    }
}
let JAW_UTC = null;
const TI = { on: false, text: '', done: 0, ta: null };
// (0.10.0) jaw.Lang — 게임을 켠 사람의 언어 (브라우저 언어) → ko · en · ja · zh-CN · zh-TW · 그 밖은 앞 부분 (fr · de …) · C 엔진 run.c 의 jaw_lang 과 같게
function jawLang() {
  const raw = String(
    (typeof navigator !== 'undefined' && (navigator.language || (navigator.languages || [])[0])) || 'en',
  );
  let p = (raw.split(/[-_.@]/)[0] || '').toLowerCase();
  if (!/^[a-z]+$/.test(p) || p === 'c' || p === 'posix') p = 'en';
  if (p === 'zh') return /TW|tw|HK|hk|MO|Hant/.test(raw) ? 'zh-TW' : 'zh-CN';
  return p;
}
const JAW_NOW_I = [
  'nowYear',
  'nowMonth',
  'nowDate',
  'nowDay',
  'nowHour',
  'nowMinute',
  'nowSecond',
  'nowMilli',
  'nowTime',
];
function jawNow(n) {
  if (n === 'nowUtc') return JAW_UTC !== null ? JAW_UTC : -new Date().getTimezoneOffset() / 60 || 0;
  if (n === 'inputText') return TI.text;
  if (n === 'inputDone') return TI.done;
  if (n === 'Lang') return jawLang();
  if (n === 'maxCore') return 1;
  if (n === 'exFile') return XF.name;
  if (n === 'hasInputPermit') return 0; // 브라우저 = 한 스레드
  if (JAW_UTC !== null && n !== 'nowTime' && n !== 'nowMilli') {
    const u = new Date(Date.now() + JAW_UTC * 3600000);
    switch (n) {
      case 'nowYear':
        return u.getUTCFullYear();
      case 'nowMonth':
        return u.getUTCMonth() + 1;
      case 'nowDate':
        return u.getUTCDate();
      case 'nowDay':
        return u.getUTCDay();
      case 'nowHour':
        return u.getUTCHours();
      case 'nowMinute':
        return u.getUTCMinutes();
      case 'nowSecond':
        return u.getUTCSeconds();
    }
  }
  const d = new Date();
  switch (n) {
    case 'nowYear':
      return d.getFullYear();
    case 'nowMonth':
      return d.getMonth() + 1;
    case 'nowDate':
      return d.getDate();
    case 'nowDay':
      return d.getDay();
    case 'nowHour':
      return d.getHours();
    case 'nowMinute':
      return d.getMinutes();
    case 'nowSecond':
      return d.getSeconds();
    case 'nowMilli':
      return d.getMilliseconds();
  }
  return d.getTime() / 1000;
}
const CAN_VARS = new Map([
  ['ScreenClicked', 'bit'],
  ['ScreenRightClicked', 'bit'],
  ['MouseX', 'float'],
  ['MouseY', 'float'],
  ['Wheel', 'float'],
  ['TouchCount', 'int'],
  ['Touch1X', 'float'],
  ['Touch1Y', 'float'],
  ['Touch2X', 'float'],
  ['Touch2Y', 'float'],
  ['SceneName', 'string'],
  ['FocusedInput', 'string'],
]); // 이름 → 형식
// Canvas 명령 (장면) — 'obj.이름' 은 can.obj.이름(...) 형태
const CAN_FUNCS = {
  setUi: { params: ['string'] },
  setInputBox: { params: ['mat12', 'mat12', 'string', 'string', 'color'] },
  setInputMode: { params: ['string', 'string'] },
  setInputMax: { params: ['string', 'int'] },
  setInputText: { params: ['string', 'string'] },
  focusInput: { params: ['string'] },
  setasButton: { params: ['string'] },
  bindInput: { params: ['string'] },
  setUpScene: { params: [] },
  nameScene: { params: ['string'] },
  setScene: { params: ['string'] },
  sendtoScene: { params: ['string'] },
  popupScene: { params: ['string'] },
  closeScene: { params: [] },
  'obj.setExistableScene': { params: ['string', 'string'] },
};
const NOSCENE = '장면 기능이 꺼져 있습니다 — 먼저 can.setUpScene(); 을 실행하세요';
// Magellan — DisPlayer 의 하위 내장 라이브러리 (이미지 · 텍스쳐)
const MAG_ID = 'Magellan';
const MAG_FUNCS = {
  importFile: { params: ['string'] },
  importFolder: { params: ['string'] },
  setObjTexture: { params: ['string', 'string', 'mat12', 'mat12'] },
  setasTexture: { params: ['string', 'mat12', 'mat12'] },
  wearTexture: { params: ['string', 'string'] },
  setasAnime: { params: ['list', 'int', 'string'] },
  'obj.applyAnime': { params: ['string', 'string'] },
  'obj.runAnime': { params: ['string', 'string', 'float'] },
  'obj.breakAnime': { params: ['string'] },
  rotateTexture: { params: ['string', 'float'] },
}; // mag.obj.id.runAnime(…)
const IMG_RE = /\.(png|jpe?g|gif|webp|bmp)$/i;
const AUD_RE = /\.(wav|mp3|ogg|m4a)$/i; // 소리 파일 (soundMaster)
// dis.setTextNudge 기준점: "center" · "left" · "right" · "top" · "bottom" · "top left" (= "topleft" · "left-top" …)
// → [nx, ny] : 글자 가운데 = 위치 + [nx × 폭/2, ny × 높이/2]  (left 면 위치가 왼쪽 끝 → 가운데는 오른쪽으로)
function parseNudge(v) {
  const t = String(v)
    .toLowerCase()
    .replace(/[\s\-_,]+/g, '');
  if (t === 'center' || t === 'middle' || t === 'centre') return [0, 0];
  const m = /^(top|bottom)?(left|right)?$/.exec(t) || /^(left|right)?(top|bottom)?$/.exec(t);
  if (!m || !t) return null;
  const w = m.slice(1).filter(Boolean);
  return [w.includes('left') ? 1 : w.includes('right') ? -1 : 0, w.includes('top') ? -1 : w.includes('bottom') ? 1 : 0];
}
const NUDGE_BAD = v =>
  `기준점은 "center" · "left" · "right" · "top" · "bottom" 또는 "top left" 처럼 둘을 합친 것입니다 (받은 값: "${v}")`;
// ease ("이름"): 이동의 빠르기 곡선 — 0 ~ 1 (시간) → 0 ~ 1 (간 거리)
//   linear 한결같이 · sin = 사인 0° ~ 90° (처음에 빠르고 끝에서 느려짐) · sinright = 0° ~ 45° (거의 한결같이, 끝에서 조금 느려짐) · sinleft = 45° ~ 90° (빠르게 나와서 끝에서 확 느려짐)
const EASE_S45 = Math.SQRT1_2;
const EASES = {
  linear: k => k,
  sin: k => Math.sin((k * Math.PI) / 2),
  sinright: k => Math.sin((k * Math.PI) / 4) / EASE_S45,
  sinleft: k => (Math.sin(Math.PI / 4 + (k * Math.PI) / 4) - EASE_S45) / (1 - EASE_S45),
};
const EASE_ID = { linear: 0, sin: 1, sinright: 2, sinleft: 3 };
// moveEase 종류 (0.9.3 · C 의 jb_ease 11 ~ 16): 0 이징 없음 (고른 빠르기) · 1 ease in-out · 2 ease in · 3 ease out (세제곱) · 4 sin in-out · 5 sin in · 6 sin out
const EASE_N = [
  null,
  k => (k < 0.5 ? 4 * k * k * k : 1 - Math.pow(-2 * k + 2, 3) / 2),
  k => k * k * k,
  k => 1 - Math.pow(1 - k, 3),
  k => (1 - Math.cos(k * Math.PI)) / 2,
  k => 1 - Math.cos((k * Math.PI) / 2),
  k => Math.sin((k * Math.PI) / 2),
];
const EASE_BAD = v => `ease 이름은 "linear" · "sin" · "sinleft" · "sinright" 중 하나입니다 (받은 값: "${v}")`;
const JBX_RE = /\.jbx$/i; // 사용자 라이브러리 (JDH 로 구운 것) — Lite 에서는 봉인: 프로젝트에 보존만 하고 읽지 않음
const TTF_RE = /\.(ttf|otf)$/i; // 글꼴 파일 (dis.setFont) — .ttf · .otf
const TL_RE = /\.tl$/i; // 타일맵 파일 (타일맵 에디터 · dis.setTilemap) — 텍스쳐가 안에 들어 있는 JSON 텍스트
// colliders — DisPlayer 의 하위 내장 라이브러리 (같은 파일에 Use DisPlayer 필요)
const COL_ID = 'colliders';
// soundMaster — Magellan 의 하위 내장 라이브러리 (스피커 · 효과음 · 공간 음향)
const SND_ID = 'soundMaster';
const SND_FUNCS = {
  setSpeaker: { params: ['string'] },
  playSfx: { params: ['string', 'string', 'int'] },
  setVol: { params: ['string', 'int'] },
  repeatingPlay: { params: ['string', 'string', 'int'] },
  repeatPart: { params: ['string', 'string', 'int', 'int'] },
  repatPart: { params: ['string', 'string', 'int', 'int'] },
  introPart: { params: ['string', 'string', 'int', 'int'] },
  break: { params: ['string'] },
  setFadein: { params: ['string', 'int'] },
  setFadeout: { params: ['string', 'int'] },
  'spk.belongto': { params: ['string', 'string'] },
  'spk.belongtoScene': { params: ['string', 'string'] },
}; // sou.spk.스피커.belongto("오브젝트")
// SeongBin — Canvas 의 하위 내장 라이브러리 (카메라)
const CAM_ID = 'SeongBin';
const PJ_ID = 'PageJaw'; // (0.10.0a) 스크롤 페이지 (Use PageJaw call pj;) — 위에서 아래로 쌓는 글 · 그림 · 단추 · 링크 · 게임 칸 (EXE 는 page.c)
const STORE_ID = 'Store'; // 저장 (Use Store call db;) — 실행은 target.mod 'store' · 브라우저 저장 공간 (EXE 는 store.c 의 data/이름.json)
const ZER_ID = 'Zerver'; // 네트워크 · 서버 · 웹 API (Use Zerver call zer;) — 실행은 jawbreaker 와 같은 길 (target.mod 'jawbreaker')
const CAM_FUNCS = {
  setUpCam: { params: [] },
  setCam: { params: ['string'] },
  setMainCamas: { params: ['string'] },
  'cam.setZoom': { params: ['string', 'float'] },
  'cam.moveCamto': { params: ['string', 'mat12'] },
  'cam.follow': { params: ['string', 'string'] },
  'cam.followOut': { params: ['string'] },
};
// YunMint — obJector 의 3D 카메라 (0.9.2 · SeongBin 대신 · 같은 이름 + rotateCam · lookAt · setFov · orbit) — 실행기 check.c 의 YUN_FUNCS 와 같음
const YUN_ID = 'YunMint';
const BOX_ID = 'jook'; // obJector 의 3D 충돌 (0.9.2 · colliders 의 3D 판 · 뉴턴 역학) — 실행기 check.c 의 BOX_FUNCS 와 같음
const BOX_FUNCS = {
  setVelocity: { params: ['string', 'mat13'] },
  setVelocityX: { params: ['string', 'float'] },
  setVelocityY: { params: ['string', 'float'] },
  setVelocityZ: { params: ['string', 'float'] },
  setAnchor: { params: ['string', 'bit'] },
  setBox: { params: ['mat13', 'mat13', 'string', 'float', 'bit'] },
  setBall: { params: ['mat13', 'float', 'string', 'float', 'bit'] },
  setTrigger: { params: ['mat13', 'mat13', 'string', 'bit'] },
  setGravity: { params: ['float'] },
  setMass: { params: ['string', 'float'] },
  setFriction: { params: ['string', 'float'] },
  push: { params: ['string', 'mat13'] },
  setBoxVisible: { params: ['bit'] },
  setMaterial: { params: ['string', 'float', 'float', 'float'] },
  'obj.setObjMaterialAs': { params: ['string', 'string'] },
  setObjMaterialAs: { params: ['string', 'string'] },
  setCenter: { params: ['string', 'mat13'] },
  setMassCenter: { params: ['string', 'mat13'] },
  setSpin: { params: ['string', 'mat13'] },
  enableColRot: { params: ['bit'] },
};
// wakppuBall — 말랑함 (0.9.3c · DisPlayer · obJector 하위 · 머티리얼 다섯째 칸) — 실행기 check.c 의 WAK_FUNCS2 · WAK_FUNCS3 과 같음
// Fluwery — 액체 (0.9.4 · obJector 하위 · PBF 입자) — 실행기 check.c 의 FLW_FUNCS 와 같음
const FLW_ID = 'Fluwery',
  FLW_FUNCS = {
    setLiquid: { params: ['mat13', 'mat13', 'string', 'color'] },
    pour: { params: ['string', 'mat13', 'mat13', 'float'] },
    stopPour: { params: ['string'] },
    setFluidMate: { params: ['string', 'float', 'float'] },
    setSpacing: { params: ['float'] },
  };
// SteamFunk — 기체 · 연기 (0.9.4 Lite · DisPlayer · obJector 하위 · 격자 stable fluids) — 실행기 check.c 의 SFK_FUNCS2 · SFK_FUNCS3 과 같음
const SFK_ID = 'SteamFunk';
const SFK_FUNCS2 = {
  setGas: { params: ['mat12', 'mat12', 'string', 'color'] },
  setCell: { params: ['float'] },
  emit: { params: ['string', 'mat12', 'mat12', 'float', 'float'] },
  stopEmit: { params: ['string'] },
  puff: { params: ['string', 'mat12', 'float', 'float'] },
  setGasFlow: { params: ['string', 'float', 'float', 'float'] },
  setWind: { params: ['string', 'mat12'] },
  setHotColor: { params: ['string', 'color'] },
  setPush: { params: ['string', 'float'] },
  setOpacity: { params: ['string', 'float'] },
};
const SFK_FUNCS3 = {
  setGas: { params: ['mat13', 'mat13', 'string', 'color'] },
  setCell: { params: ['float'] },
  emit: { params: ['string', 'mat13', 'mat13', 'float', 'float'] },
  stopEmit: { params: ['string'] },
  puff: { params: ['string', 'mat13', 'float', 'float'] },
  setGasFlow: { params: ['string', 'float', 'float', 'float'] },
  setWind: { params: ['string', 'mat13'] },
  setHotColor: { params: ['string', 'color'] },
  setPush: { params: ['string', 'float'] },
  setOpacity: { params: ['string', 'float'] },
};
const WAK_ID = 'wakppuBall',
  WAK_KEYS = new Set(['wsq', 'wsb', 'wpc', 'wdf']);
const WAK_FUNCS2 = {
  poke: { params: ['string', 'mat12', 'float'] },
  setDeformable: { params: ['string', 'bit'] },
  addBone: { params: ['string', 'mat12', 'float'] },
  moveBone: { params: ['string', 'int', 'mat12'] },
  clearBones: { params: ['string'] },
};
const WAK_FUNCS3 = {
  poke: { params: ['string', 'mat13', 'float'] },
  setSoftBody: { params: ['string', 'bit'] },
  setSquashable: { params: ['string', 'bit'] },
  setMembrane: { params: ['mat13', 'mat12', 'string', 'float', 'color'] },
  setAdvMate: { params: ['string', 'bit', 'list'] },
  setVunerable: { params: ['mat13', 'float', 'string'] },
  setVulnerable: { params: ['mat13', 'float', 'string'] },
  setSelfResist: { params: ['string', 'float'] },
  setDeformable: { params: ['string', 'bit'] },
  addBone: { params: ['string', 'mat13', 'float'] },
  moveBone: { params: ['string', 'int', 'mat13'] },
  clearBones: { params: ['string'] },
  setDebrisLife: { params: ['string', 'float'] },
  setDebrisCollide: { params: ['string', 'bit'] },
};
const YUN_FUNCS = {
  setUpCam: { params: [] },
  setCam: { params: ['string'] },
  setMainCamas: { params: ['string'] },
  'cam.setZoom': { params: ['string', 'float'] },
  'cam.moveCamto': { params: ['string', 'mat13'] },
  'cam.follow': { params: ['string', 'string'] },
  'cam.followOut': { params: ['string'] },
  'cam.rotateCam': { params: ['string', 'mat13'] },
  'cam.lookAt': { params: ['string', 'any'] },
  'cam.setFov': { params: ['string', 'float'] },
  'cam.orbit': { params: ['string', 'float', 'float', 'float'] },
};
const COL_FUNCS = {
  setVelocity: { params: ['string', 'mat12'] },
  setVelocityX: { params: ['string', 'float'] },
  setVelocityY: { params: ['string', 'float'] },
  setAnchor: { params: ['string', 'bit'] },
  setCollider: { params: ['mat12', 'mat12', 'string', 'float', 'bit'] },
  setColider: { params: ['mat12', 'mat12', 'string', 'float', 'bit'] }, // setColider = 같은 명령
  setColliderVisible: { params: ['bit'] },
  setGravity: { params: ['float'] },
  setTrigger: { params: ['mat12', 'mat12', 'string', 'bit'] },
  setLink: { params: ['string', 'string'] }, // col.setLink = dis.setLink
  setMaterial: { params: ['string', 'float', 'float', 'float'] },
  setObjMaterialAs: { params: ['string', 'string'] },
  'obj.setObjMaterialAs': { params: ['string', 'string'] }, // 머티리얼 (마찰 · 밀도 · 반발계수) — C 엔진과 같음
  setCenter: { params: ['string', 'mat12'] },
  setMassCenter: { params: ['string', 'mat12'] },
  setSpin: { params: ['string', 'float'] },
  setMass: { params: ['string', 'float'] },
  push: { params: ['string', 'mat12'] },
};
const GRAVITY = 980; // 중력 1 = 980 px/초² (아래쪽) — col.setGravity(f) 로 배율 지정
const OBJ_SET = new Set([
  'setObject',
  'setObjScale',
  'setObjPos',
  'moveObj',
  'moveEase',
  'setText',
  'setVelocity',
  'setVelocityX',
  'setVelocityY',
  'setObjCyl',
  'setObjFan',
  'setObjPlg',
]);
const OBJ_PROPS = {
  position: 'pos',
  pos: 'pos',
  coord: 'pos',
  scale: 'scale',
  color: 'color',
  text: 'text',
  velocity: 'vel',
  vel: 'vel',
  zpos: 'zpos',
  zscale: 'zscale',
  istrigged: 'istrig',
  istriggered: 'istrig',
  triggedid: 'trigid',
  triggeredid: 'trigid',
  iscollided: 'iscol',
  collidedobj: 'colid',
  angle: 'angle',
  zvel: 'zvel',
};
const STR_KEYS = new Set(['color', 'text', 'trigid', 'colid']); // trigid · colid 는 읽기 전용
// obj.id.Xpos · Ypos · Xscale · Yscale = Position / Scale 의 성분 (읽고 쓰는 float)
function objCompNode(N, line, id, prop) {
  const k = hget(OBJ_KEEP, prop.toLowerCase());
  if (!k) return null;
  const one = v => N('num', line, { v, isFloat: false, raw: String(v) });
  const base = N('objprop', line, { id, prop: { pos: 'Position', scale: 'Scale', vel: 'Velocity' }[k[0]], key: k[0] });
  return N('idx', line, { base, i: one(1), j: one(k[1] + 1) });
} // 문자열 속성
// 글자 폭 어림값 (화면이 없을 때) — 한글 등 전각 1칸, 나머지 0.55칸
const textWidthEst = (t, size) =>
  [...String(t)].reduce((w, ch) => w + (ch.codePointAt(0) >= 0x2e80 ? 1 : 0.55), 0) * size;
const OBJ_KEEP = {
  xscale: ['scale', 0],
  yscale: ['scale', 1],
  xpos: ['pos', 0],
  ypos: ['pos', 1],
  xvel: ['vel', 0],
  yvel: ['vel', 1],
};
const NOOBJ = '오브젝트 기능이 꺼져 있습니다 — 먼저 dis.setupObject(); 를 실행하세요';
const matNew = (r, c) => ({ r, c, d: new Array(r * c).fill(0) });
const matCopy = m => ({ r: m.r, c: m.c, d: m.d.slice() });
const dimsTxt = d => `matrix[${d[0]}, ${d[1]}]`;
// getVar 의 변수 이름: "coord" / "scale" / "color" / "scale[1, 2]"
function parseObjVar(v) {
  const m = /^\s*([A-Za-z]+)\s*(?:\[\s*(\d+)\s*,\s*(\d+)\s*\])?\s*$/.exec(String(v));
  if (!m) return null;
  const key = hget(OBJ_PROPS, m[1].toLowerCase());
  if (!key || key === 'iscol' || key === 'colid') return null;
  return { key, idx: m[2] ? [+m[2], +m[3]] : null };
}
const DIS_VARS = new Set(['displayX', 'displayY', 'idWidthmode']);
const HEX_RE = /^#?([0-9a-fA-F]{3}|[0-9a-fA-F]{6})$/;
const KEYWORDS = new Set([
  'Use',
  'use',
  'Lib',
  'call',
  'var',
  'public',
  'if',
  'else',
  'loop',
  'while',
  'run',
  'func',
  'true',
  'false',
  'as',
  'obj',
  'cam',
  'spk',
  'to',
  'for',
]);
const TYPES = new Set(['int', 'float', 'double', 'string', 'bit', 'matrix', 'list', 'compound', 'data']); // (0.10.1) double = float
const IDRE = '[\\p{L}_][\\p{L}\\p{N}_]*';
const INTRE = new RegExp('^%(' + IDRE + '(?:\\.' + IDRE + '){0,2})%', 'u');
const IDXRE = new RegExp('^%' + IDRE + '(?:\\.' + IDRE + ')?(?=\\[)', 'u'); // %이름[ … ]% 의 앞부분   // %이름% · %별칭.변수% · %obj.id.속성%

/* ---------- lexer ---------- */
/* 하이퍼링크 [[주소]] · [[주소|색]] (따옴표 밖) → 문자열 "\x1d주소\x1f#rrggbb\x1e" (C 의 lex.c lexLink 와 같은 규칙)
   주소꼴이 아니면 링크가 아님 (리스트 안의 리스트 [[1, 2]] 등은 그대로) */
const LINK_RE = /\x1d([^\x1d\x1e\x1f]*)\x1f(#[0-9a-f]{6})\x1e/g;
function urlish(u) {
  if (!u) return false;
  const k = u.indexOf('://');
  if (k >= 0) return k > 0;
  if (u.length > 4 && u.startsWith('www.')) return true;
  const e = u.search(/[\/?#:]|$/),
    h = u.slice(0, e);
  return /^[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)*\.[a-z]{2,}$/.test(h);
}
function hexCol(c) {
  const m = /^#?([0-9a-fA-F]{3}|[0-9a-fA-F]{6})$/.exec(c);
  if (!m) return null;
  let h = m[1].toLowerCase();
  if (h.length === 3) h = h[0] + h[0] + h[1] + h[1] + h[2] + h[2];
  return '#' + h;
}
function lexLink(src, i, file, line) {
  let j = i + 2;
  const n = src.length;
  while (j + 1 < n && !(src[j] === ']' && src[j + 1] === ']')) {
    const c = src[j];
    if (c <= ' ' || c === '"' || c === '[' || c === ']' || c === ',') return null;
    j++;
  }
  if (j + 1 >= n) return null;
  const body = src.slice(i + 2, j),
    b = body.indexOf('|'),
    u = b < 0 ? body : body.slice(0, b);
  if (!urlish(u)) return null;
  let col = '#ffd166';
  if (b >= 0) {
    col = hexCol(body.slice(b + 1));
    if (!col)
      throw new JBError(
        `링크의 색은 헥스코드여야 합니다 (예: [[www.example.com|#ff8800]]) — 받은 값: ${body.slice(b + 1)}`,
        line,
        file,
      );
  }
  return { s: '\x1d' + u + '\x1f' + col + '\x1e', e: j + 2 };
}
