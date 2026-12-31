  const raf = f => {
    hubQ.push(f);
    hubKick();
  };
  const pub = new Map();
  for (const [n, i] of prog.publics) pub.set(n, { ty: i.ty, v: dflt(i.ty, i.dims) });
  // DisPlayer 오브젝트 (만든 순서대로 그림)
  let objOn = false,
    curObj = null,
    selfNow = null; // selfNow: 지금 실행 중인 명령의 귀속 오브젝트 id ("" id = 자기 자신)
  const objects = new Map();
  let layerOn = false; // setObjLayer 를 한 번이라도 쓰면 레이어 순서로 그림
  // 활성: disableObj 로 끄지 않았고, 지금 장면에 있을 수 있음 (부모가 꺼지면 자식도) — 꺼진 오브젝트는 안 그리고 · 안 움직이고 · 충돌 · 트리거 · 마우스 판정도 없음
  let offOn = false,
    sceneOn = false,
    curScene = 0,
    sceneN = 0,
    sceneInsts = [];
  const sceneByName = new Map(),
    sceneNameOf = new Map(); // 이름 → 번호 · 번호 → 이름
  function live(o) {
    if (!offOn && !sceneOn) return true;
    for (let x = o, n = 0; x && n < 1000; n++) {
      if (x.off) return false;
      if (sceneOn && x.scenes && !x.scenes.has('*') && !x.scenes.has(curScene)) return false;
      x = x.parent ? objects.get(x.parent) : null;
    }
    return true;
  }
  // 점 안개 (dis.setFog · oje.setFog) — 점 · 오브젝트에서 뿜는 안개 덩어리 · 바람 · 뜨고 가라앉음 (EXE 와 같은 식)
  const FOGE = new Map(),
    FOGP = [],
    FOG_W = [
      [0, 0, 0],
      [0, 0, 0],
    ],
    FOGP_MAX = 4096;
  let FOGN = 0;
  const fogFade = q => {
    const t = q.age / q.life;
    return t < 0.15 ? t / 0.15 : t > 0.6 ? Math.max(0, 1 - (t - 0.6) / 0.4) : 1;
  };
  function fogEmit(E) {
    let P = E.P;
    if (E.fol) {
      const o = objects.get(E.fol);
      if (!o) return;
      P = [o.pos.d[0], o.pos.d[1], o.m3 && o.m3.z != null ? o.m3.z : 0];
    }
    const sp = Math.hypot(E.d[0], E.d[1], E.d[2]),
      u = sp > 1e-9 ? E.d.map(v => v / sp) : [0, 1, 0],
      a = (E.ang * D2R) / 2,
      R = Math.random;
    let dir;
    if (E.dim === 3) {
      const ca = Math.cos(Math.min(Math.PI, a)),
        z = 1 - R() * (1 - ca),
        ph = R() * 2 * Math.PI,
        rr = Math.sqrt(Math.max(0, 1 - z * z));
      let t1 = Math.abs(u[1]) < 0.9 ? [-u[2], 0, u[0]] : [1, 0, 0];
      const l = Math.hypot(t1[0], t1[1], t1[2]);
      t1 = t1.map(v => v / l);
      const t2 = [u[1] * t1[2] - u[2] * t1[1], u[2] * t1[0] - u[0] * t1[2], u[0] * t1[1] - u[1] * t1[0]];
      dir = [0, 1, 2].map(k => u[k] * z + (t1[k] * Math.cos(ph) + t2[k] * Math.sin(ph)) * rr);
    } else {
      const b = Math.atan2(u[1], u[0]) + (R() * 2 - 1) * Math.min(Math.PI, a);
      dir = [Math.cos(b), Math.sin(b), 0];
    }
    const s = sp * (0.6 + 0.4 * R()),
      q = {
        p: [0, 1, 2].map(k => P[k] + dir[k] * E.rad * 0.2 * R()),
        v: dir.map(v => v * s),
        age: 0,
        life: (E.life / 1000) * (0.75 + 0.5 * R()),
        r0: E.rad * (0.7 + 0.6 * R()),
        a: E.str * 0.35,
        rs: E.rise,
        c: E.c,
        dim: E.dim,
        tex: E.tex,
        k: FOGN++,
      };
    if (FOGP.length < FOGP_MAX) FOGP.push(q);
    else FOGP[(R() * FOGP_MAX) | 0] = q;
  }
  function fogPush2(q) {
    // 2D: 충돌체 (바닥 · 벽) 를 뚫지 않고 면을 따라 흐름 (엔진과 같음)
    const r = q.r0 * (0.6 + (0.8 * q.age) / q.life),
      pad = r * 0.35;
    for (const o of objects.values()) {
      if (!o.col || !live(o) || o.ui) continue;
      const an = (o.angle || 0) * D2R,
        cs = Math.cos(an),
        sn = Math.sin(an),
        cx = o.pos.d[0] + o.col.off[0],
        cy = o.pos.d[1] + o.col.off[1],
        hx = Math.abs(o.col.size[0]) / 2 + pad,
        hy = Math.abs(o.col.size[1]) / 2 + pad,
        dx = q.p[0] - cx,
        dy = q.p[1] - cy;
      let lx = cs * dx + sn * dy,
        ly = -sn * dx + cs * dy;
      if (Math.abs(lx) >= hx || Math.abs(ly) >= hy) continue;
      let nx, ny;
      if (hx - Math.abs(lx) < hy - Math.abs(ly)) {
        lx = lx < 0 ? -hx : hx;
        nx = lx < 0 ? -1 : 1;
        ny = 0;
      } else {
        ly = ly < 0 ? -hy : hy;
        nx = 0;
        ny = ly < 0 ? -1 : 1;
      }
      q.p[0] = cx + cs * lx - sn * ly;
      q.p[1] = cy + sn * lx + cs * ly;
      const wx = cs * nx - sn * ny,
        wy = sn * nx + cs * ny,
        vn = q.v[0] * wx + q.v[1] * wy;
      if (vn < 0) {
        const tx = -wy,
          ty = wx,
          vt = q.v[0] * tx + q.v[1] * ty,
          sp = -vn * 0.5 * (vt >= 0 ? 1 : -1);
        q.v[0] = (vt + sp) * tx;
        q.v[1] = (vt + sp) * ty;
      }
    }
  }
  function fogStep(dt) {
    // 내부 틱마다 — 뿜기 · 바람 쪽으로 · 뜨고 가라앉음 · 꿈틀거림 · 수명
    if (dt > 0.1) dt = 0.1;
    for (const E of FOGE.values()) {
      E.acc += dt * 1000;
      let n = 0;
      while (E.acc >= E.gen && n < 64) {
        E.acc -= E.gen;
        fogEmit(E);
        n++;
      }
      if (E.acc > E.gen) E.acc = 0;
    }
    const kw = 1 - Math.exp(-0.8 * dt),
      t = performance.now() / 1000;
    let w = 0;
    for (let i = 0; i < FOGP.length; i++) {
      const q = FOGP[i];
      q.age += dt;
      if (q.age >= q.life) continue;
      const W = FOG_W[q.dim === 3 ? 1 : 0];
      for (let k = 0; k < 3; k++) q.v[k] += (W[k] - q.v[k]) * kw;
      q.v[1] += q.rs * dt;
      const wb = q.r0 * 0.25;
      q.v[0] += Math.sin(t * 0.9 + q.k * 1.7) * wb * dt;
      if (q.dim === 3) q.v[2] += Math.cos(t * 0.8 + q.k * 2.3) * wb * dt;
      else q.v[1] += Math.cos(t * 0.8 + q.k * 2.3) * wb * dt;
      for (let k = 0; k < 3; k++) q.p[k] += q.v[k] * dt;
      if (q.dim === 2) fogPush2(q);
      FOGP[w++] = q;
    }
    FOGP.length = w;
  }
  function fogCmd(c, env, n) {
    // dis. (2D) · oje. (3D) 안개 명령 — 처리하면 true
    const A = c.args,
      dim = c.oje ? 3 : 2;
    if (n === 'setFog') {
      const v = ev(A[0], env),
        E = { dim, P: [0, 0, 0], fol: null, d: [0, 0, 0], acc: 0, rise: 0, tex: null };
      if (typeof v === 'string') E.fol = objOf(v, A[0]).id;
      else if (v && v.r === 1 && v.c === dim) for (let k = 0; k < dim; k++) E.P[k] = +v.d[k];
      else
        throw rt(
          `자리에는 ${dim === 3 ? '[x, y, z]' : '[x, y]'} 나 오브젝트 id (문자열) 를 넣습니다 (받은 값: ${v && v.r ? `matrix[${v.r}, ${v.c}]` : typeof v === 'number' ? '숫자' : typeof v})`,
          A[0],
        );
      const d = ev(A[1], env);
      for (let k = 0; k < dim; k++) E.d[k] = +d.d[k];
      E.ang = +ev(A[2], env);
      E.c = hexRgb(parseColor(ev(A[3], env), A[3]));
      E.rad = +ev(A[4], env);
      E.str = +ev(A[5], env);
      E.gen = +ev(A[6], env);
      E.life = +ev(A[7], env);
      E.id = String(ev(A[8], env));
      if (!(E.ang >= 0 && E.ang <= 360)) throw rt(`퍼짐 각은 0 ~ 360 (도) 이어야 합니다 (받은 값 ${E.ang})`, A[2]);
      if (!(E.rad > 0)) throw rt(`반지름은 0 보다 커야 합니다 (받은 값 ${E.rad})`, A[4]);
      if (!(E.str >= 0 && E.str <= 1)) throw rt(`진하기는 0 ~ 1 이어야 합니다 (받은 값 ${E.str})`, A[5]);
      if (!(E.gen >= 5)) throw rt(`뿜는 간격은 5 ms 이상이어야 합니다 (받은 값 ${E.gen})`, A[6]);
      if (!(E.life >= 50)) throw rt(`수명은 50 ms 이상이어야 합니다 (받은 값 ${E.life})`, A[7]);
      const o = FOGE.get(E.id);
      if (o) {
        E.tex = o.tex;
        E.rise = o.rise;
        E.acc = o.acc;
      } else if (FOGE.size >= 64) throw rt('안개는 64 개까지 만들 수 있습니다 (offFog · clearFog 로 지우십시오)', c);
      FOGE.set(E.id, E);
      physStart();
      redraw();
      return true;
    }
    const fogOf = () => {
      const id = String(ev(A[0], env)),
        E = FOGE.get(id);
      if (!E) throw rt(`안개 '${id}' 이(가) 없습니다 (setFog 로 먼저 만드십시오)`, A[0]);
      return E;
    };
    if (n === 'setFogTexture') {
      const E = fogOf(),
        tid = String(ev(A[1], env));
      if (!tid) {
        E.tex = null;
        return true;
      }
      const d = texDefs.get(tid);
      if (!d) throw rt(`'${tid}' 은(는) 텍스쳐 이름이 아닙니다 (mag.setasTexture 로 만든 이름 · 기본은 "")`, A[1]);
      E.tex = { ref: imgOf(d.path, d.n), x1: d.x1, y1: d.y1, x2: d.x2, y2: d.y2 };
      redraw();
      return true;
    }
    if (n === 'setFogRise') {
      fogOf().rise = +ev(A[1], env);
      return true;
    }
    if (n === 'setFogWind') {
      const w = ev(A[0], env),
        W = FOG_W[dim === 3 ? 1 : 0];
      for (let k = 0; k < 3; k++) W[k] = k < dim ? +w.d[k] : 0;
      return true;
    }
    if (n === 'offFog') {
      FOGE.delete(String(ev(A[0], env)));
      return true;
    } // 그만 뿜음 · 나온 덩어리는 수명대로 흩어짐
    if (n === 'clearFog') {
      for (const [k, E] of [...FOGE]) if (E.dim === dim) FOGE.delete(k);
      let w = 0;
      for (const q of FOGP) if (q.dim !== dim) FOGP[w++] = q;
      FOGP.length = w;
      redraw();
      return true;
    }
    return false;
  }
  const drawList = () => {
    let a = [...objects.values()];
    if (offOn || sceneOn) a = a.filter(live);
    const k = camNow();
    if (renderLim > 0) {
      // dis.setRenderLimit: 메인 카메라 가운데에서 반지름 안 (조금이라도 걸치면 그림)
      const R = renderLim / (k ? k.z : 1),
        cx = k ? k.x : 0,
        cy = k ? k.y : 0;
      a = a.filter(o => {
        if (o.ui) return true;
        const dx = o.pos.d[0] - cx,
          dy = o.pos.d[1] - cy,
          r = R + Math.hypot(o.scale.d[0], o.scale.d[1]) / 2;
        return dx * dx + dy * dy <= r * r;
      });
    }
    if (layerOn) a.sort((x, y) => (x.layer || 0) - (y.layer || 0));
    a.cam = k;
    if (ojeOn) {
      a.c3 = CAM3;
      a.r3 = OJE_R;
      a.bw = BOX_VIS;
    }
    if (FOGP.length) a.fog = FOGP;
    return a;
  }; // 같은 레이어는 만든 순서
  let idOvNode = null,
    idOv = null; // "<태그>" 로 부를 때: 그 id 값 대신 쓸 오브젝트 id
  function objOf(id, n) {
    if (!objOn) throw rt(NOOBJ, n);
    if (id === '&') {
      if (selfNow === null)
        throw rt('"&" 는 후킹된 클래스 (jaw.hookClass) 나 귀속된 run 안에서만 붙은 오브젝트를 가리킵니다', n);
      id = selfNow;
    }
    if (id === '' && selfNow !== null) id = selfNow;
    const o = objects.get(id);
    if (!o) throw rt(`오브젝트 '${id}' 이(가) 없습니다 (dis.setObject 로 먼저 만드세요)`, n);
    return o;
  }
  function parseColor(v, n) {
    const six = h => '#' + (h.length === 3 ? h.replace(/./g, c => c + c) : h); // 3자리 → 6자리
    if (typeof v === 'string' && HEX_RE.test(v)) return six(v.replace(/^#/, ''));
    const raw = n && n.k === 'num' && !n.isFloat && n.raw != null ? n.raw : String(v); // 숫자 색은 쓴 그대로 (000000 · 001122)
    if (typeof v === 'number' && /^(\d{3}|\d{6})$/.test(raw)) return six(raw);
    throw rt(
      `색은 헥스코드여야 합니다 (예: "#ff8800" 또는 114514) — 받은 값: ${typeof v === 'string' ? '"' + v + '"' : v}`,
      n,
    );
  }
  function ix(v, n, w, node) {
    if (v < 1 || v > n) throw rt(`행렬의 ${w} 번호 ${v} 이(가) 범위(1~${n})를 벗어났습니다`, node);
    return v - 1;
  }
  // 글자 오브젝트: Scale = [글자 폭, 글자 크기] — 크기(Y)를 바꾸면 폰트 크기가 바뀌고 폭은 다시 잼
  const measure1 = (t, size) => (io.dis && io.dis.measure ? io.dis.measure(t, size) : textWidthEst(t, size));
  const measure = (t, size) => {
    t = String(t);
    return t.includes('\n') ? Math.max(...t.split('\n').map(l => measure1(l, size))) : measure1(t, size);
  }; // 여러 줄이면 가장 긴 줄
  const textH = o => Math.abs(o.scale.d[1]) * (1 + 1.2 * (String(o.text).split('\n').length - 1)); // 글자 높이: 크기 + 줄 간격 1.2 × (줄 수 - 1)
  const nudX = o => (o.nud ? (o.nud[0] * Math.abs(o.scale.d[0])) / 2 : 0),
    nudY = o => (o.nud ? (o.nud[1] * (o.kind === 'text' ? textH(o) : Math.abs(o.scale.d[1]))) / 2 : 0); // dis.setTextNudge · setObjNudge: 위치(기준점) → 가운데까지
  function fitText(o) {
    // 글자나 크기가 바뀐 때만 폭을 다시 잼
    const size = Math.abs(o.scale.d[1]) || o.size;
    if (o.fitT === o.text && o.fitS === size && o.scale.d[0] === o.fitW) return;
    o.size = size;
    o.fitT = o.text;
    o.fitS = size;
    o.fitW = o.scale.d[0] = measure(o.text, size);
    o.scale.d[1] = size;
  }
  let drawQ = false; // 같은 순간에 여러 번 바뀌어도 그리기 요청은 한 번
  const redraw = () => {
    if (drawQ) return;
    drawQ = true;
    queueMicrotask(() => {
      drawQ = false;
      checkTriggers();
      for (const o of objects.values()) if (o.kind === 'text') fitText(o);
      if (io.dis && io.dis.draw) {
        drawPend = true;
        hubKick();
      } // 그리기는 화면 프레임에 한 번
    });
  };
  // 움직임(colliders 속도 · moveObj): 화면 프레임마다 계산하고 같은 프레임에 그림 → 부드럽게.
  // 속도는 바꾸거나 묶어두기(col.setAnchor) 전까지 유지 — 프로그램이 끝나도 화면이 열려 있으면 계속 움직임
  // (✕ · 다음 실행 · ■ 정지 · terminate() · 오류에서 멈춤)
  let physT = null,
    physLast = 0;
  const anims = new Map(); // id → moveObj 진행 상태
  const imgAlias = new Map(); // mag.importFile: 이름 → 경로 (프로그램 전체 공유 · 파일을 복사하거나 따로 저장하지 않음)
  const imgCache = new Map(); // 경로 → {img, w, h} — 처음 쓰일 때 그 경로의 파일을 읽어 그림에 씀

  // ---- obJector (3D · 0.9.2) — 실행기 gfx.c (ojeCall) · oje.c (모델) 와 같은 뜻 · 그리기는 화면 쪽 paint 의 render3d
  //   모델 = kind 'm3d' (pos.d[0..1] + m3.z · scale.d[0..1] + m3.sz · m3.rot 도 · Z → X → Y) · 면 = kind 'f3d' 오브젝트 "id_k" (색 · 투명도 · 텍스쳐)
  const ojeOn = !!(prog && prog.oje),
    ojeGen = ++OJE_GEN;
  const OJE_R = { mode: 0, dist: 100 }; // oje.setRenderMode (0 all · 1 range · 2 watchable) · setRenderDistance (0 = 끝 없음)
  let CAM3 = {
    eye: [0, 2, 6],
    at: [0, 0, 0],
    fov: 50,
    light: [-0.4, 1, 0.6],
    amb: 0.35,
    orbit: true,
    drag: false,
    yaw: 30,
    pitch: 20,
    dist: 6.5,
    zoom: 1,
    roll: 0,
  };
  const camOrbitK = K => {
    const y = K.yaw * D2R,
      p = K.pitch * D2R,
      a = K.at;
    K.eye = [
      a[0] + K.dist * Math.cos(p) * Math.sin(y),
      a[1] + K.dist * Math.sin(p),
      a[2] + K.dist * Math.cos(p) * Math.cos(y),
    ];
  };
  const camFromEyeK = K => {
    const dx = K.eye[0] - K.at[0],
      dy = K.eye[1] - K.at[1],
      dz = K.eye[2] - K.at[2],
      d = Math.max(1e-9, Math.hypot(dx, dy, dz));
    K.dist = d;
    K.pitch = Math.asin(Math.max(-1, Math.min(1, dy / d))) * R2D;
    K.yaw = Math.atan2(dx, dz) * R2D;
  };
  const camOrbit = () => camOrbitK(CAM3),
    camFromEye = () => camFromEyeK(CAM3);
  const m3Cache = new Map();
  const mbNew = name => ({ name, v: [], p: [] });
  const mbPart = (m, color) => {
    m.p.push({ t: [], uv: [], color: color || '', tex: null });
    return m.p.length - 1;
  };
  function m3Cube() {
    if (m3Cache.has('@cube')) return m3Cache.get('@cube');
    const F = [
      [
        [-0.5, 0.5, -0.5],
        [0.5, 0.5, -0.5],
        [0.5, 0.5, 0.5],
        [-0.5, 0.5, 0.5],
      ],
      [
        [0.5, 0.5, 0.5],
        [0.5, 0.5, -0.5],
        [0.5, -0.5, -0.5],
        [0.5, -0.5, 0.5],
      ],
      [
        [0.5, 0.5, -0.5],
        [-0.5, 0.5, -0.5],
        [-0.5, -0.5, -0.5],
        [0.5, -0.5, -0.5],
      ],
      [
        [-0.5, 0.5, -0.5],
        [-0.5, 0.5, 0.5],
        [-0.5, -0.5, 0.5],
        [-0.5, -0.5, -0.5],
      ],
      [
        [-0.5, 0.5, 0.5],
        [0.5, 0.5, 0.5],
        [0.5, -0.5, 0.5],
        [-0.5, -0.5, 0.5],
      ],
      [
        [-0.5, -0.5, 0.5],
        [0.5, -0.5, 0.5],
        [0.5, -0.5, -0.5],
        [-0.5, -0.5, -0.5],
      ],
    ];
    const m = mbNew('cube');
    F.forEach((f, i) => {
      const b = i * 4;
      f.forEach(q => m.v.push(q));
      const P = mbPart(m);
      m.p[P].t.push([b, b + 3, b + 2], [b, b + 2, b + 1]);
      m.p[P].uv.push([0, 0, 0, 1, 1, 1], [0, 0, 1, 1, 1, 0]);
    });
    m3Cache.set('@cube', m);
    return m;
  }
