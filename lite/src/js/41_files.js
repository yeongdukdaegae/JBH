// It depends on DisPlayer: the same file needs Use DisPlayer,
// and it works on objects created after dis.setupObject().
//
// ── Use ────────────────────────────────
//   Use DisPlayer call dis;
//   Use colliders call col;
//
// ── Commands ───────────────────────────
//   col.setVelocity("id", [x, y]);   velocity vector (px per second, right and up are +)
//                                    · inside the matrix, obj.Xvel · obj.Yvel = that object's current velocity
//                                      (e.g. col.setVelocity("ball", [obj.Xvel, obj.Yvel - 10]);)
//   col.setVelocityX("id", speed);   change only the horizontal velocity (vertical stays) · col.setVelocityY("id", speed) only the vertical
//                                      (e.g. col.setVelocityX("p", 120);  col.setVelocityY("p", obj.Yvel + 300);)
//
// ── Velocity properties (read and write like variables) ──
//   obj.id.Velocity   matrix[1, 2]     obj.id.Xvel · obj.id.Yvel   float
//                                    (obj.ball.Yvel = 0;  getVar("ball", "velocity") works too)
//                                    · the velocity stays until you change it or anchor the object
//                                      (it keeps moving after the program ends while the display is open · ✕ stops it)
//                                    · [0, 0] stops it · motion follows the display's frames, so it is smooth
//                                    · while moveObj is moving it, moveObj sets the position
//   col.setAnchor("id", true);       anchor — sets the velocity to 0 and velocity no longer moves it
//   col.setAnchor("id", false);      release — setVelocity moves it again
//   col.setLink("id1", "id2");      same as dis.setLink — e.g. tie a collider and a picture together
//
// ── Colliders (box collisions) ─────────
//   col.setCollider([x, y], [width, height], "id", bounciness, gravity);
//                                    · [x, y] is the collider's center in screen coordinates (same as objects)
//                                    · if object id exists the collider attaches to it — afterwards it follows the object at that gap
//                                      (to match the object exactly, pass the object's position · in a bound file [obj.Xpos, obj.Ypos])
//                                    · otherwise an invisible collider (wall · floor) is made at [x, y] — it isn't pushed while it stands still
//                                    · bounciness 0 – 1 (0 = no bounce, 1 = full bounce) · the larger of the two is used
//                                    · gravity true = speeds up downward (980 px/s² by default · change it with col.setGravity)
//                                    · anchored objects (setAnchor true) become fixed walls and floors
//                                    · setColider is the same command
//   col.setColliderVisible(true);    show collider outlines (hidden by default)
//   col.setGravity(f);               gravity scale — 1 = 980 px/s² (default), 0.5 = half, 0 = none, negative = upward
//
// ── Mass · materials · center of mass (rotation physics · 0.9.2) ──
//   col.setMaterial("material", friction, density, restitution);
//                                    makes a material (same name = replace) · friction ≥ 0 · density > 0 · restitution 0 ~ 1
//   col.obj.id.setObjMaterialAs("material");
//                                    applies it to that collider — copies friction · density · restitution (= setCollider's elasticity)
//                                    · when id is a variable or a tag: col.setObjMaterialAs(id, "material"); · calling setCollider again resets the elasticity, so apply the material after it
//   col.setMass("id", mass);         mass (default = density × width × height ÷ 10000 — 100 × 100 with density 1 = mass 1 · density defaults to 1)
//   col.push("id", [x, y]);          impulse (mass × velocity) — velocity changes by impulse / mass (heavy things move less)
//   col.setCenter("id", [x, y]);     center of mass (from the collider center · unrotated coordinates) — turns on rotation physics for that object
//                                    · setMassCenter is the same command
//                                    · it spins when hit on a corner and tips over when its center of mass leaves its support · [0, 0] = center (uniform body)
//   col.setSpin("id", degrees);      angular velocity (deg/s · counterclockwise +) — only objects with rotation physics turn
//   obj.id.Angle                     rotation angle (deg · counterclockwise + · read-only)
//   · collisions push apart by inverse mass and apply an impulse (momentum is conserved) — same size and density behaves as before · anchored objects · invisible walls have infinite mass
//   · friction uses the geometric mean √(a × b) · a collider without a material has friction 0 (slides as before)
//   · colliders without setCenter do not rotate (as before)
//
// ── Collision info (read-only) ─────────
//   col.obj.id.isCollided            bit — 1 if it hit another collider in the last frame (also while pressed against it), else 0
//   col.obj.id.collidedObj           string — id of the collider (object) it last hit · written the moment it hits ("" until then)
//                                    · 0 · "" without a collider · in a bound file col.obj.isCollided = the object itself
//                                    · obj.id.isCollided works too · linked (setLink) and parent/child objects never collide
//                                    · two still (anchored) colliders don't count as hitting
//   e.g. if [col.obj.ball.isCollided && col.obj.ball.collidedObj == "floor"] { … }
//
// ── Triggers (areas with no collision) ──
//   col.setTrigger([x, y], [width, height], "id", hold);
//                                    · [x, y] = the trigger's center in screen coordinates · attaches to object id if it exists (follows it at that gap), otherwise makes an invisible trigger
//                                    · when another object touches its edge or inside,
//                                      obj.id.IsTrigged = 1 (bit) · obj.id.TriggedId = that object's id (string)
//                                    · hold false: 1 only while touching, 0 once it leaves
//                                      hold true: stays 1 after a touch until you set obj.id.IsTrigged = 0;
//                                    · touching uses the other object's collider if it has one, otherwise its size
//                                    · with setColliderVisible(true) triggers show as yellow dashed boxes
//
// ── Example ────────────────────────────
//   Use jawbreaker call jaw;
//   Use DisPlayer call dis;
//   Use colliders call col;
//   run{
//       dis.setDisplay();
//       dis.setupObject();
//       dis.setObject([60, 100], "ball", [40, 40], "#4de2b4");
//       col.setVelocity("ball", [120, 60]);   // 120 right and 60 up per second
//       jaw.wait(2000);
//       col.setVelocity("ball", [0, 0]);      // stop
//   }
//
// · C conversion runs the same physics (see the C conversion note in DisPlayer.jbl).`;
const DEFAULT_FILES = {
  'project.jbs': `// Jawbreaker 프로젝트 파일 — 이 파일이 있는 폴더가 프로젝트 최상위입니다.
// 첫 줄은 항상 'jbs 1'. 아래는 '키 = 값' (name, main).
jbs 1
name = Jawbreaker 예제
main = main.jb
`,
  'main.jb': `// 코드는 run{ } 안에 써야 실행됩니다.
Use jawbreaker call jaw;
Use greet call g;

var string call beers = "맥주 99병";
var int call count = 3;
var float call pi = 3.14;

run{
    print("Hello, World");
    print("오늘의 메뉴: %beers%");       // %변수명% → 변수 값
    print("count=%count%, pi=%pi%, 100%% 완료");
    jaw.log("jaw.log 도 같은 디버그 로그");

    g.hello("Jawbreaker");               // greet(부모: base) 라이브러리
    print("부모 변수 mark = %g.mark%");
    jaw.wait(300);

    if [count == 3]{
        print("count는 3");
    }
    else if [count == 4]{
        print("count는 4");
    }
    else{
        print("count를 모르겠음");
    }

    var int call i = 0;
    loop [i < 3]{                        // while 대신 loop
        print("i = %i%");
        jaw.wait(200);
        i = i + 1;
    }

    jaw.sendto("tools/countdown.jb");    // 프로젝트 안의 .jb 파일 실행
    print("sendto 끝, 돌아옴");
    jaw.terminate();                     // 진행 중인 작업 전체 종료
    print("이 줄은 실행되지 않음");
}

// run{ } 은 여러 개 쓸 수 있고, 모두 동시에 실행됩니다 (파일 최상위 var 는 공유)
run{
    var int call t = 0;
    loop [t < 3]{
        print("[동시 실행] 틱 %t%  (count=%count%)");
        jaw.wait(250);
        t = t + 1;
    }
}
`,
  'lib/base.jbl': `Lib id base;
Use jawbreaker call jaw;

var string call mark = "★";

func shout(string text){
    print("%mark% %text% %mark%");
}
`,
  'lib/greet.jbl': `// id 는 greet, 부모 라이브러리는 base.
// 부모의 함수(shout)와 변수(mark)를 그대로 쓸 수 있습니다.
Lib id greet parent base;

var string call prefix = "[greet]";

func hello(string who){
    shout("안녕, %who%!");
    print("%prefix% 부모의 mark = %mark%");
}
`,
  'tools/countdown.jb': `Use jawbreaker call jaw;

var int call n = 3;

run{
    loop [n > 0]{
        print("카운트다운 %n%");
        jaw.wait(200);
        n = n - 1;
    }
    print("발사!");
}
`,
};
const DEFAULT_DIRS = ['lib', 'tools'];

let files = {},
  dirs = new Set(),
  openTabs = [],
  active = 'main.jb';
const LS2 = 'jawbreaker.project.v2';
function resetProject() {
  files = JSON.parse(JSON.stringify(DEFAULT_FILES));
  dirs = new Set(DEFAULT_DIRS);
  openTabs = ['main.jb'];
  active = 'main.jb';
}
// 프로젝트는 브라우저에 저장하지 않음 — 저장 = zip 파일 갱신. 예전 버전이 브라우저에 남긴 프로젝트는 한 번 꺼내 쓸 수 있게만 읽음
function readLegacy() {
  try {
    const o = JSON.parse(localStorage.getItem(LS2) || 'null');
    if (o && o.v === 2 && o.files && typeof o.files === 'object' && Object.keys(o.files).some(isJbsRoot)) return o;
  } catch (e) {}
  return null;
}
function dropLegacy() {
  try {
    localStorage.removeItem(LS2);
  } catch (e) {}
}
let saveT = null;
let projectOpen = false; // 시작 화면에서는 저장하지 않음 (빈 상태로 덮어쓰기 방지)
let zipHandle = null,
  zipBusy = null,
  zipNext = null,
  zipAgain = false,
  zipWarned = false,
  zipAsked = false; // zipAsked: 이 프로젝트에서 저장할 zip 을 고르라고 이미 물었음   // 연결된 zip (아래 '연결된 zip' 참고)
// 저장: 연결된 zip 파일을 갱신 (연결이 없으면 저장할 zip 을 고름 · 파일에 직접 못 쓰는 브라우저는 zip 을 내려받음)
// 파일이 실제로 갱신됐을 때만 '저장됨' — 결과는 Promise<boolean>
function jbLintAll() {
  // 저장 전: 고친 .jb · .jbl 중 오류가 있는 첫 파일 → {path,line,msg} | null
  for (const f of Object.keys(files)) {
    if (!/\.jbl?$/.test(f) || !isModified(f) || isDoc(f)) continue;
    const r = jbLint(f, files[f]);
    if (r) return Object.assign({ path: f }, r);
  }
  return null;
}
async function flushSave() {
  clearTimeout(saveT);
  if (!projectOpen) return false;
  LINT_BLOCKED = false;
  {
    const bad = jbLintAll();
    if (bad) {
      // (0.10.0) 문법 오류가 있으면 저장하지 않음
      LINT_BLOCKED = true;
      addLog(`✖ 저장하지 않았습니다 — 문법 오류: ${bad.path}:${bad.line}  ${bad.msg}`, 'err');
      toast(`저장하지 않았습니다 — ${bad.path} ${bad.line}줄: ${bad.msg}`, true);
      if (bad.path === active) {
        errLine = bad.line;
        render();
      } else openFile(bad.path, bad.line);
      return false;
    }
  }
  /*DEV-START*/ if (NATIVE && nativeDir) return nativeSave(); /*DEV-END*/
  if (zipHandle) return writeZip();
  if (canLinkZip()) {
    await linkZip(false);
    return !!zipHandle && !isDirty();
  }
  try {
    const snap = { f: Object.assign({}, files), d: [...dirs] };
    await exportZip(snap.f, snap.d, projName());
    savedFrom(snap);
    return true;
  } catch (e) {
    // 내려받은 파일 = 저장
    addLog('✖ zip 을 내려받지 못했습니다: ' + (e.message || e), 'err');
    return false;
  }
}
// 저장은 💾 · Ctrl+S · 실행할 때 '저장' 을 고른 경우에만. 마지막으로 저장한 상태와 비교해 바뀐 파일을 표시
let savedSnap = { files: {}, dirs: '' };
const dirsKey = () => [...dirs].sort().join('|');
function takeSnap() {
  savedSnap = { files: Object.assign({}, files), dirs: dirsKey() };
}
function savedFrom(snap) {
  savedSnap = { files: snap.f, dirs: [...snap.d].sort().join('|') };
  updateDirtyUI();
} // 파일에 쓴 그 상태가 '저장된 상태'
const isModified = f => files[f] !== savedSnap.files[f];
function isDirty() {
  if (!projectOpen) return false;
  const a = Object.keys(files),
    b = Object.keys(savedSnap.files);
  if (a.length !== b.length || dirsKey() !== savedSnap.dirs) return true;
  for (const f of a) if (files[f] !== savedSnap.files[f]) return true;
  return false;
}
let dirtyT = null;
function persist() {
  // 내용이나 파일 구조가 바뀜 → 표시만 갱신 (저장은 하지 않음)
  if (dirtyT) return;
  dirtyT = requestAnimationFrame(() => {
    dirtyT = null;
    updateDirtyUI();
  });
}
function updateDirtyUI() {
  if (typeof tabsEl === 'undefined') return;
  for (const b of tabsEl.querySelectorAll('.tab[title]')) b.classList.toggle('mod', isModified(b.title));
  const d = isDirty(),
    sb = document.getElementById('savenow');
  if (sb) {
    sb.classList.toggle('dirty', d);
    sb.title = d ? '저장 안 된 변경이 있습니다 — 중간 저장 (Ctrl+S)' : '중간 저장 (Ctrl+S)';
  }
}
if (typeof addEventListener === 'function')
  addEventListener('beforeunload', e => {
    if (isDirty()) {
      e.preventDefault();
      e.returnValue = '';
    }
  });

const DIR_RE = /^[\p{L}\p{N}_-]+$/u,
  FILE_RE = {
    test: n =>
      /^[\p{L}\p{N}_-]+\.(jb|jbl|jbs|json|tl|js|mjs|cjs|ts|c|cpp|cc|cxx|h|hpp|hh|cs|py|bat|cmd|txt|md|csv)$/u.test(n) ||
      /^[\p{L}\p{N}_-]+\.(png|jpe?g|gif|webp|bmp|wav|mp3|ogg|m4a|ttf|otf|jbx)$/iu.test(n),
  };
// 이미지 파일 (Magellan 텍스쳐): 프로젝트에는 data URL 문자열로 들어 있음
const IMG_EXT = /\.(png|jpe?g|gif|webp|bmp|wav|mp3|ogg|m4a|ttf|otf|jbx)$/i; // 그림 · 소리 · 글꼴 (프로젝트에 data URL 로 들어 있는 파일)
const isImg = p => IMG_EXT.test(p || '');
const isAud = p => AUD_RE.test(p || '');
let fontPrevN = 0;
function allDirs() {
  const s = new Set();
  const add = p => {
    for (let d = dirOf(p); d; d = dirOf(d)) s.add(d);
  };
  for (const f of Object.keys(files)) add(f);
  for (const d of dirs) {
    s.add(d);
    add(d);
  }
  return s;
}
const isFileP = p => Object.prototype.hasOwnProperty.call(files, p);
const isDirP = p => allDirs().has(p);
const extOf = p => {
  if (isImg(p)) return 'img';
  const m = /\.(jb|jbl|jbs|json|tl|js|mjs|cjs|ts|c|cpp|cc|cxx|h|hpp|hh|cs|py|bat|cmd|txt|md|csv)$/.exec(p);
  return m ? m[1] : '';
};
// 다른 언어 (js · Node · C · C++ · C# · Python · 배치) 의 색칠 갈래 — 에디터에서 고치기만 (게임에는 JB 만 · 서버 코드는 server.bat 이 돌림)
const LANG_OF = {
  js: 'js',
  mjs: 'js',
  cjs: 'js',
  ts: 'js',
  c: 'c',
  h: 'c',
  cpp: 'cpp',
  cc: 'cpp',
  cxx: 'cpp',
  hpp: 'cpp',
  hh: 'cpp',
  cs: 'cs',
  py: 'py',
  bat: 'bat',
  cmd: 'bat',
  json: 'json',
  txt: 'txt',
  md: 'txt',
  csv: 'txt',
};
const hlModeOf = p => (p && LANG_OF[extOf(p)]) || 'jb';
const realExt = p => (/\.([^./]+)$/.exec(p || '') || [])[1] || ''; // 실제 확장자 (png · tl …)

// 경로 규칙 검사. 문제가 있으면 메시지 문자열, 없으면 null
function pathError(n, isD, self) {
  const e = pathRuleError(n, isD);
  if (e) return e;
  if (!isD && extOf(n) === 'jbs') {
    const other = Object.keys(files).find(f => isJbsRoot(f) && f !== self);
    if (other) return `.jbs 파일은 하나만 둘 수 있습니다 (${other})`;
  }
  return null;
}
// 파일 목록과 무관한 경로 규칙만 검사
function pathRuleError(n, isD) {
  if (!n) return '경로를 입력하십시오';
  const segs = n.split('/'),
    name = segs[segs.length - 1];
  for (const s of isD ? segs : segs.slice(0, -1))
    if (!DIR_RE.test(s)) return `폴더 이름은 글자·숫자·_·- 만 쓸 수 있습니다: ${s}`;
  if (!isD) {
    if (!FILE_RE.test(name))
      return '파일 이름은 글자·숫자·_·- 와 확장자 하나 (.jb · .jbl · .jbs · .json · .tl · 이미지 · 소리 · 글꼴 .ttf · .otf · 코드 .js · .c · .cpp · .h · .cs · .py · .bat · .txt · .md) 로 씁니다';
    const ext = extOf(name);
    if (ext === 'jbs') {
      if (segs.length > 1) return '.jbs 프로젝트 파일은 프로젝트 최상위에만 둘 수 있습니다';
    }
    if (JBX_RE.test(name) && !((segs[0] === 'lib' || segs[0] === 'ext') && segs.length === 2))
      return '.jbx 라이브러리 파일은 lib/ 폴더 안에 바로 두어야 합니다';
    if (!JBX_RE.test(name) && segs[0] === 'ext' && segs.length > 1)
      return 'ext/ 폴더에는 .jbx 라이브러리 파일만 둘 수 있습니다';
    if (ext === 'jbl' && segs[0] !== 'lib') return '.jbl 라이브러리 파일은 lib/ 폴더 안에 있어야 합니다';
    if ((ext === 'jb' || ext === 'img') && segs[0] === 'lib')
      return 'lib/ 폴더에는 라이브러리 파일 (.jbl · .jbx) 만 둘 수 있습니다';
  }
  return null;
}
function templateFor(path) {
  const ext = extOf(path),
    base = baseOf(path).replace(/\.\w+$/, '');
  if (ext === 'jbl') return `Lib id ${base};\nUse jawbreaker call jaw;\n\n`;
  if (ext === 'jb') return `Use jawbreaker call jaw;\n\nrun{\n    print("${base}");\n}\n`;
  if (ext === 'jbs') return 'jbs 1\nname = \nmain = main.jb\n';
  return ''; // js · C · Python 등은 빈 파일
}
// 반환: {err} 또는 {ok:true}
function fsCreate(n, isD) {
  const e = pathError(n, isD);
  if (e) return { err: e };
  if (!isD && isImg(n)) return { err: '이미지 파일은 새로 만들 수 없습니다 — 불러오기(또는 끌어다 놓기)로 추가하세요' };
  if (isFileP(n) || isDirP(n)) return { err: `이미 같은 이름이 있습니다: ${n}` };
  if (!isD && isDirP(dirOf(n)) === false && dirOf(n)) dirs.add(dirOf(n));
  if (isD) dirs.add(n);
  else files[n] = templateFor(n);
  persist();
  return { ok: true };
}
// 반환: {err} 또는 {map:Map(옛 경로→새 경로)}
function fsMove(from, to) {
  const map = new Map();
  if (from === to) return { map };
  if (isFileP(from)) {
    if (isJbsRoot(from)) return { err: '프로젝트 파일(.jbs)은 이름을 바꾸거나 옮길 수 없습니다' };
    const e = pathError(to, false, from);
    if (e) return { err: e };
    if (isFileP(to) || isDirP(to)) return { err: `이미 같은 이름이 있습니다: ${to}` };
    files[to] = files[from];
    delete files[from];
    map.set(from, to);
    if (dirOf(to)) dirs.add(dirOf(to));
  } else if (isDirP(from)) {
    if (from === 'lib') return { err: 'lib 폴더는 이름을 바꾸거나 옮길 수 없습니다' };
    if (to === from || to.startsWith(from + '/')) return { err: '폴더를 자기 자신 안으로 옮길 수 없습니다' };
    let e = pathError(to, true);
    if (e) return { err: e };
    if (isFileP(to) || isDirP(to)) return { err: `이미 같은 이름이 있습니다: ${to}` };
    const mv = Object.keys(files).filter(f => f.startsWith(from + '/'));
    for (const f of mv) {
      const nf = to + f.slice(from.length);
      e = pathError(nf, false, f);
      if (e) return { err: `${f} → ${nf}: ${e}` };
    }
    for (const f of mv) {
      const nf = to + f.slice(from.length);
      files[nf] = files[f];
      delete files[f];
      map.set(f, nf);
    }
    for (const d of [...dirs])
      if (d === from || d.startsWith(from + '/')) {
        dirs.delete(d);
        dirs.add(to + d.slice(from.length));
      }
    dirs.add(to);
  } else return { err: '대상을 찾을 수 없습니다' };
  try {
    for (const [a, b] of map) {
      const h = hist.get(a);
      hist.delete(a);
      hist.delete(b);
      if (h) hist.set(b, h);
    }
  } catch (e) {} // 되돌리기 기록도 같이 옮김
  persist();
  return { map };
}
// 반환: {err} 또는 {removed:[삭제된 파일 경로]}
function fsDelete(p) {
  if (isFileP(p)) {
    if (isJbsRoot(p)) return { err: '프로젝트 파일(.jbs)은 지울 수 없습니다' };
    delete files[p];
    try {
      hist.delete(p);
    } catch (e) {}
    persist();
    return { removed: [p] };
  }
  if (isDirP(p)) {
    if (p === 'lib') return { err: 'lib 폴더는 지울 수 없습니다' };
    const rm = Object.keys(files).filter(f => f.startsWith(p + '/'));
    for (const f of rm) {
      delete files[f];
      try {
        hist.delete(f);
      } catch (e) {}
    }
    for (const d of [...dirs]) if (d === p || d.startsWith(p + '/')) dirs.delete(d);
    persist();
    return { removed: rm };
  }
  return { err: '대상을 찾을 수 없습니다' };
}

