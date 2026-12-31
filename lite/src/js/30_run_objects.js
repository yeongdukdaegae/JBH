  // 버튼: 누르고 있는 손가락이 버튼 위에 있으면 누름 (어디서 눌렀든 · 다시 들어와도) — 누른 채 밖으로 나가는 순간 · 버튼 위에서 떼는 순간 뗀 것으로 기록 (o.bst.rel)
  //   held: 포인터 id → true (버튼 위) / false (버튼 밖)
  function btnTrack(o, b) {
    if (!o.bst) o.bst = [0, 1].map(() => ({ s: 0, held: new Map(), rel: [] }));
    const st = o.bst[b], // b: 0 왼쪽 · 터치 · 1 오른쪽 단추
      lv = live(o);
    const inside = (x, y) => {
      if (!lv) return false;
      const w = toW(x, y);
      return inObj(o, w[0], w[1]);
    };
    const L = io.dis.ptrLog(b);
    let i0 = L.length;
    while (i0 > 0 && L[i0 - 1].s > st.s) i0--; // 아직 안 본 기록부터 (처음부터 다 훑지 않음)
    for (let i = i0; i < L.length; i++) {
      const ev = L[i];
      st.s = ev.s;
      if (ev.t <= o.relSeen) continue; // setasButton 전의 기록
      const was = st.held.get(ev.id) || false,
        now = inside(ev.x, ev.y);
      if (ev.k === 'd') st.held.set(ev.id, now);
      else if (ev.k === 'm') {
        if (was && !now) st.rel.push(ev.t);
        st.held.set(ev.id, now);
      } else {
        if (was) st.rel.push(ev.t);
        st.held.delete(ev.id);
      }
    }
    const cur = new Set(); // 손가락은 그대로인데 버튼이 움직이거나 꺼져서 밖이 된 경우
    for (const [id, x, y] of io.dis.ptrNow(b)) {
      cur.add(id);
      const now = inside(x, y);
      if (st.held.get(id) && !now) st.rel.push(performance.now());
      st.held.set(id, now);
    }
    for (const id of [...st.held.keys()]) if (!cur.has(id)) st.held.delete(id);
  }
  // 귀속 (dis.BelongObj) — 오브젝트가 생길 때 귀속된 파일을 그 오브젝트 기준으로 실행
  const rid = v => {
    if (v === '&') {
      if (selfNow === null)
        throw rt('"&" 는 후킹된 클래스 (jaw.hookClass) 나 귀속된 run 안에서만 붙은 오브젝트를 가리킵니다');
      return selfNow;
    }
    return v === '' && selfNow !== null ? selfNow : v;
  }; // id 란이 비어 있으면 (또는 "&") 자기 자신   // id 란이 비어 있으면 자기 자신
  const idArg = (c, k, env) => (idOvNode === c.args[k] ? idOv : rid(ev(c.args[k], env)));
  // id 란에 "<태그>" → 그 태그가 붙은 오브젝트마다 같은 명령 (만든 순서) · 기다리는 명령은 모두 끝날 때까지
  function forTag(c, env, k, v) {
    if (!objOn) throw rt(NOOBJ, c);
    if (c.target.name === 'getVar') throw rt(`getVar 는 오브젝트 하나만 읽습니다 — 태그 ${v} 는 쓸 수 없습니다`, c);
    const tag = v.slice(1, -1),
      list = [...objects.values()].filter(o => o.tags && o.tags.has(tag)),
      ps = [];
    const pn = idOvNode,
      pv = idOv;
    try {
      for (const o of list) {
        if (objects.get(o.id) !== o) continue; // 앞에서 지워졌으면 건너뜀
        idOvNode = c.args[k];
        idOv = o.id;
        const r = callFn(c, env);
        if (r) ps.push(r);
      }
    } finally {
      idOvNode = pn;
      idOv = pv;
    }
    if (ps.length) return Promise.all(ps).then(() => {});
  }
  // ---- soundMaster ----
  const snd = { ctx: null, bufs: new Map(), spk: new Map(), timer: null };
  function actx() {
    if (!snd.ctx) {
      const AC = globalThis.AudioContext || globalThis.webkitAudioContext;
      if (!AC) return null;
      try {
        snd.ctx = new AC();
      } catch (e) {
        return null;
      }
    }
    if (snd.ctx.state === 'suspended') snd.ctx.resume().catch(() => {});
    return snd.ctx;
  }
  // 디코드한 긴 소리 (20 초 이상 · 배경 음악) 는 모두 합쳐 SND_CAP 초까지만 메모리에 둠 — 넘으면 가장 오래 안 쓴 것부터 버림 (재생 중인 것은 남김 · 다시 쓰면 그때 다시 디코드)
  const SND_LONG = 20,
    SND_CAP = 300;
  function sndTrim(keep) {
    let tot = 0;
    for (const x of snd.bufs.values()) if (x.buf && x.buf.duration >= SND_LONG) tot += x.buf.duration;
    if (tot <= SND_CAP) return;
    for (const [pth, x] of snd.bufs) {
      if (tot <= SND_CAP) break;
      if (pth === keep || !x.buf || x.buf.duration < SND_LONG || x.live > 0) continue;
      tot -= x.buf.duration;
      snd.bufs.delete(pth);
      JBMEM.drop(x.mem);
      x.mem = null;
    }
  }
  function sndBuf(path) {
    // 경로 → 디코드한 소리 (처음 쓸 때 읽음)
    let e = snd.bufs.get(path);
    if (e) {
      snd.bufs.delete(path);
      snd.bufs.set(path, e);
      if (e.mem) e.mem.t = JBMEM.n;
      return e;
    } // 최근에 쓴 것을 맨 뒤로 (sndTrim 이 앞에서부터 버림)
    e = { buf: null, p: null, live: 0, mem: null };
    snd.bufs.set(path, e);
    const c = actx(),
      data = prog.files[path];
    if (c && data)
      e.p = jbDataBuf(data)
        .then(a => c.decodeAudioData(a))
        .then(
          b => {
            e.buf = b;
            sndTrim(path);
            // 램 한도: 풀린 소리 크기를 셈 — 넘으면 재생 중이 아닌 것부터 버림 (다시 쓰면 그때 다시 디코드)
            if (snd.bufs.get(path) === e)
              e.mem = JBMEM.add(
                b.length * b.numberOfChannels * 4,
                () => {
                  if (snd.bufs.get(path) === e) snd.bufs.delete(path);
                  e.mem = null;
                },
                { pin: () => e.live > 0 },
              );
            return b;
          },
          () => {
            if (!halted)
              halted = new JBError(
                `소리 파일 '${path}' 을(를) 읽지 못했습니다 (손상되었거나 이 브라우저가 지원하지 않는 형식)`,
                0,
                '',
              );
            return null;
          },
        );
    else e.p = Promise.resolve(null);
    return e;
  }
  function spkOf(id, n) {
    const k = snd.spk.get(id);
    if (!k) throw rt(`스피커 '${id}' 이(가) 없습니다 (sou.setSpeaker("${id}"); 로 먼저 만드세요)`, n);
    return k;
  }
  function sndPath(fid, n) {
    const path = imgAlias.get(fid);
    if (!path || !AUD_RE.test(path))
      throw rt(
        `'${fid}' 은(는) 소리 이름이 아닙니다 (mag.importFile("소리.wav") save as ("${fid}"); 로 먼저 이름을 붙이세요)`,
        n,
      );
    return path;
  }
  function spkNodes(k) {
    // 스피커: 볼륨 → 공간(거리 · 좌우) → 출력
    if (k.vol) return true;
    const c = actx();
    if (!c) return false;
    k.vol = c.createGain();
    k.space = c.createGain();
    k.pan = c.createStereoPanner ? c.createStereoPanner() : null;
    k.vol.gain.value = k.v / 255;
    k.vol.connect(k.space);
    if (k.pan) {
      k.space.connect(k.pan);
      k.pan.connect(c.destination);
    } else k.space.connect(c.destination);
    spatial();
    return true;
  }
  // 소리 하나 재생: ms 동안 (0 이하 = 끝까지) · loops 번 (0 = 무한) · 페이드 인/아웃
  function sndPlay(k, path, ms, loops, part) {
    // part = [시작 ms, 끝 ms (음수 = 끝까지)] → 그 구간만 무한 반복
    if (!spkNodes(k)) return;
    const e = sndBuf(path),
      gen = k.gen;
    const go = b => {
      if (!b || halted || ctl.stop || k.gen !== gen) return;
      const c = snd.ctx,
        src = c.createBufferSource(),
        g = c.createGain(),
        t0 = c.currentTime;
      src.buffer = b;
      src.connect(g);
      g.connect(k.vol);
      let len = loops > 0 || loops === -1 ? (loops === -1 ? b.duration : b.duration * loops) : Infinity,
        off = 0; // -1 = 한 번 (playSfx)
      if (part) {
        // sou.repeatPart: 시작 ~ 끝 구간 반복
        const a = part[0] / 1000,
          e = part[1] < 0 ? b.duration : Math.min(b.duration, part[1] / 1000);
        if (a >= e) return;
        src.loop = true;
        src.loopStart = a;
        src.loopEnd = e;
        off = part[2] ? 0 : a;
        len = Infinity; // introPart: 처음부터 재생한 뒤 그 구간 반복
      } else if (loops !== -1) {
        src.loop = true;
      }
      if (ms > 0) len = Math.min(len, ms / 1000);
      const fi = k.fin / 1000,
        fo = k.fout / 1000;
      if (fi > 0) {
        g.gain.setValueAtTime(0, t0);
        g.gain.linearRampToValueAtTime(1, t0 + Math.min(fi, len === Infinity ? fi : len));
      }
      if (len !== Infinity) {
        if (fo > 0 && len > fo) {
          g.gain.setValueAtTime(1, t0 + Math.max(fi, len - fo));
          g.gain.linearRampToValueAtTime(0, t0 + len);
        }
        src.start(t0);
        src.stop(t0 + len);
      } else src.start(t0, off);
      const v = { src, g, k };
      k.voices.add(v);
      SND_LIVE.add(v);
      e.live++;
      src.onended = () => {
        k.voices.delete(v);
        SND_LIVE.delete(v);
        e.live--;
      };
    };
    if (e.buf) go(e.buf);
    else e.p.then(go);
  }
  function sndBreak(k, noFade) {
    // 스피커의 소리를 모두 끔 — 페이드 아웃을 따름
    k.gen++;
    const c = snd.ctx;
    for (const v of k.voices) {
      try {
        if (!noFade && k.fout > 0 && c) {
          const t = c.currentTime;
          v.g.gain.cancelScheduledValues(t);
          v.g.gain.setValueAtTime(v.g.gain.value, t);
          v.g.gain.linearRampToValueAtTime(0, t + k.fout / 1000);
          v.src.stop(t + k.fout / 1000);
        } else v.src.stop();
      } catch (e) {}
    }
  }
  // 공간 음향: 오브젝트에 귀속된 스피커 — 화면(카메라) 가운데에서 멀수록 작게, 좌우로 나뉨 · 오브젝트가 없거나 꺼지면 바로 무음 (페이드 없음)
  function spatial() {
    let any = false;
    const cam = camNow(),
      z = cam ? cam.z : 1,
      cx = cam ? cam.x : 0,
      cy = cam ? cam.y : 0;
    const sz = io.dis && io.dis.size ? io.dis.size() : [800, 600],
      hw = Math.max(1, (sz[0] || 800) / 2 / z);
    for (const k of snd.spk.values()) {
      if (!k.space) continue;
      let g = 1,
        pn = 0;
      any = true;
      const so = objects.get(k.oid);
      if (!so || !live(so) || (k.obj && !objects.has(k.obj)))
        g = 0; // 스피커가 지워졌거나 · 꺼졌거나 · 지금 장면에 없거나 · 귀속된 오브젝트가 없으면 무음 (페이드 없음)
      else if (k.obj && ojeOn) {
        // obJector: 3D — 듣는 곳 = 3D 카메라 · 거리 (단위 4 마다 반) · 좌우 = 카메라 오른쪽
        let t = objects.get(k.obj);
        if (t && t.kind === 'f3d') t = objects.get(t.m3.owner);
        const P = [t ? t.pos.d[0] : so.pos.d[0], t ? t.pos.d[1] : so.pos.d[1], t && t.kind === 'm3d' ? t.m3.z : 0],
          d = P.map((v, i) => v - CAM3.eye[i]),
          f = CAM3.at.map((v, i) => v - CAM3.eye[i]),
          r = [-f[2], 0, f[0]],
          rl = Math.hypot(r[0], r[2]),
          dl = Math.hypot(...d),
          D = dl / 4;
        g = 1 / (1 + D * D);
        pn = rl > 1e-9 && dl > 1e-9 ? Math.max(-1, Math.min(1, (d[0] * r[0] + d[2] * r[2]) / rl / dl)) : 0;
      } else if (k.obj) {
        const dx = so.pos.d[0] - cx,
          dy = so.pos.d[1] - cy,
          d = Math.hypot(dx, dy) / hw;
        g = 1 / (1 + d * d);
        pn = Math.max(-1, Math.min(1, dx / hw));
      } // 공간 음향
      if (k.space.gain.value !== g) k.space.gain.value = g;
      if (k.pan && k.pan.pan.value !== pn) k.pan.pan.value = pn;
    }
    if (any && !snd.timer)
      snd.timer = setInterval(() => {
        if (halted || ctl.stop) {
          clearInterval(snd.timer);
          snd.timer = null;
          return;
        }
        spatial();
      }, 33);
    if (!any && snd.timer) {
      clearInterval(snd.timer);
      snd.timer = null;
    }
  }
  // ---- SeongBin: 카메라 ----
  let camOn = false;
  const camMain = new Map(),
    camOrder = []; // 장면 → 메인 카메라 id · 만든 순서
  const sceneKey = () => (sceneOn ? curScene : 0);
  function camNow() {
    // 지금 장면에서 쓰는 카메라 {x, y, z} — setMainCamas 로 고른 것, 없으면 cam.default
    if (!camOn) return null;
    let o = objects.get(camMain.get(sceneKey()));
    if (!o || !live(o)) o = objects.get('cam.default');
    return o ? { x: o.pos.d[0], y: o.pos.d[1], z: o.zoom || 1 } : null;
  }
  function camDefault() {
    // 장면에 들어갈 때마다 새 cam.default (가운데 [0, 0] · 배율 1 · 모든 장면에 있음)
    if (!camOn) return;
    let o = objects.get('cam.default');
    if (!o) {
      o = {
        id: 'cam.default',
        kind: 'none',
        cam: true,
        zoom: 1,
        pos: { r: 1, c: 2, d: [0, 0] },
        scale: { r: 1, c: 2, d: [0, 0] },
        color: '#000',
        vel: { r: 1, c: 2, d: [0, 0] },
      };
      objects.set(o.id, o);
      camOrder.unshift(o.id);
    }
    const a = anims.get(o.id);
    if (a) {
      anims.delete(o.id);
      a.res();
      if (a.first) {
        const f = a.first;
        a.first = null;
        f();
      }
    }
    o.zoom = 1;
    delete o.follow;
    o.scenes = new Set(['*']);
    movePos(o, 0, 0);
  }
  const toW = (x, y) => {
    const c = camNow();
    return c ? [c.x + x / c.z, c.y + y / c.z] : [x, y];
  }; // 화면 좌표 → 세계 좌표
  function camFollow() {
    // 오브젝트를 따라가는 카메라: 매 프레임 그 오브젝트 가운데로
    let any = false;
    for (const id of camOrder) {
      const k = objects.get(id);
      if (!k || !k.follow) continue;
      any = true;
      const t = objects.get(k.follow);
      if (t && (k.pos.d[0] !== t.pos.d[0] || k.pos.d[1] !== t.pos.d[1])) movePos(k, t.pos.d[0], t.pos.d[1]);
    }
    return any;
  }
  // 키 입력: 실제 키 · jaw.keyPush/keyClick (가상) · can.bindInput 으로 키에 묶인 버튼을 누르고 있음
  const fno = () => (io.dis && io.dis.frameNo ? io.dis.frameNo() : Math.floor(performance.now() / (1000 / 60))); // 화면 프레임 번호 (화면이 없으면 60fps 로 어림)
  const vHeld = new Set(),
    vTap = new Map(),
    keyBinds = new Map(); // keyBinds: 키 → 버튼 id 들
  function keyOn(n) {
    n = keyCanon(n);
    const now = performance.now();
    if (vHeld.has(n) || (vTap.has(n) && fno() <= vTap.get(n) + 1)) return 1;
    if (io.dis && io.dis.key && io.dis.key(n)) return 1;
    const bs = keyBinds.get(n);
    if (bs && io.dis && io.dis.pointers)
      for (const id of bs) {
        const o = objects.get(id);
        if (!o || !live(o)) continue;
        if (o.kind === 'text') fitText(o);
        for (const q of io.dis.pointers()) {
          const w = toW(q[0], q[1]);
          if (inObj(o, w[0], w[1])) return 1;
        }
        {
          const fn = fno();
          for (const k of io.dis.clicks()) {
            if (fn > k.f + 1) continue;
            const w = toW(k.dx, k.dy);
            if (inObj(o, w[0], w[1])) return 1;
          }
        } // 아주 짧게 톡 눌러도 1 프레임
      }
    return 0;
  }
  function camName(id, n) {
    if (/^cam\./.test(id))
      throw rt(
        `'cam.' 으로 시작하는 이름은 카메라 전용입니다 ('${id}') — 카메라는 seo.setCam("이름"); 으로 만드세요`,
        n,
      );
    if (/^spk\./.test(id))
      throw rt(
        `'spk.' 으로 시작하는 이름은 스피커 전용입니다 ('${id}') — 스피커는 sou.setSpeaker("이름"); 으로 만드세요`,
        n,
      );
  }
  function inObj(o, x, y) {
    // 화면 좌표가 오브젝트 안 (원은 타원)
    if (o.kind === 'm3d' || o.kind === 'f3d') {
      const k = camNow();
      if (k) {
        x = (x - k.x) * k.z;
        y = (y - k.y) * k.z;
      }
      const h = io.dis && io.dis.pick3d ? io.dis.pick3d(x, y) : null;
      return !!h && (h.face === o.id || h.model === o.id);
    } // 3D: 가장 앞의 면 (그린 삼각형 · 화면 좌표)
    if (o.ui) {
      const k = camNow();
      if (k) {
        x = (x - k.x) * k.z;
        y = (y - k.y) * k.z;
      }
    } // UI: 세계 좌표 → 화면 좌표
    let dx = x - o.pos.d[0],
      dy = y - o.pos.d[1];
    const hw = Math.abs(o.scale.d[0]) / 2,
      hh = (o.kind === 'text' ? textH(o) : Math.abs(o.scale.d[1])) / 2;
    dx -= nudX(o);
    dy -= nudY(o); // 기준점이 끝이면 가운데는 옆으로
    if (o.angle) {
      const r = o.angle * D2R,
        c = Math.cos(r),
        s = Math.sin(r),
        rx = dx * c + dy * s;
      dy = -dx * s + dy * c;
      dx = rx;
    } // 돌아간 오브젝트: 점을 거꾸로 돌림
    if (o.kind === 'circle') return hw > 0 && hh > 0 && (dx * dx) / (hw * hw) + (dy * dy) / (hh * hh) <= 1;
    if (o.kind === 'poly') {
      // 다각형 안 (짝홀 규칙)
      const fx = o.scale.d[0] / o.pbase[0],
        fy = o.scale.d[1] / o.pbase[1],
        P = o.pts.map(q => [q[0] * fx, q[1] * fy]);
      let inn = false;
      for (let i = 0, j = P.length - 1; i < P.length; j = i++) {
        const a = P[i],
          b = P[j];
        if (a[1] > dy !== b[1] > dy && dx < ((b[0] - a[0]) * (dy - a[1])) / (b[1] - a[1]) + a[0]) inn = !inn;
      }
      return inn;
    }
    return Math.abs(dx) <= hw && Math.abs(dy) <= hh;
  }
  function selfObj(env, n) {
    if (env.self === null)
      throw rt(
        'id 없는 obj.속성 은 오브젝트에 귀속되어 실행될 때만 쓸 수 있습니다 — 아직 귀속되지 않았습니다 (dis.BelongObj("id"); 줄을 먼저 실행하세요)',
        n,
      );
    return objOf(env.self, n);
  }
  const objT = (tg, env) => (tg.id === null ? selfObj(env, tg) : objOf(tg.id, tg));
  function instSlot(o, name) {
    // 오브젝트에 귀속된 실행들에서 변수 찾기: 파일 최상위 → run{ } 바로 안
    if (!o.insts) return null;
    for (const i of o.insts) {
      const sl = i.env.m.get(name);
      if (sl) return sl;
      if (i.runEnvs)
        for (const r of i.runEnvs) {
          const s2 = r.m.get(name);
          if (s2 && !s2.priv) return s2;
        } // (0.10.1) private 은 obj.id 로 못 찾음
    }
    return null;
  }
  function ovSlot(e, env) {
    // obj.id.변수
    const o = objOf(e.id, e);
    const sl = instSlot(o, e.name);
    if (sl) return sl;
    throw rt(
      `오브젝트 '${o.id}' 에 변수 '${e.name}' 이(가) 아직 없습니다 (귀속된 파일이 실행되지 않았거나, run{ } 안의 그 var 줄까지 아직 오지 않았습니다)`,
      e,
    );
  }
  function adopt(o) {
    // 귀속된 코드에서 새로 만든 오브젝트 = 그 오브젝트의 자식
    if (selfNow === null || selfNow === o.id || o.parent || !objects.has(selfNow)) return;
    o.parent = selfNow;
    if (!kids.has(selfNow)) kids.set(selfNow, new Set());
    kids.get(selfNow).add(o.id);
  }
  let spawnDepth = 0;
  function born(o, n) {
    // 새 오브젝트: 부모 정하고 귀속된 파일 실행
    if (ojeOn && o.kind !== 'm3d' && o.kind !== 'f3d') o.ui = true; // obJector: 2D 는 UI 로만
    if (sceneOn && !o.scenes) o.scenes = new Set([curScene]); // 기본: 만든 장면에만 있음
    adopt(o);
    if (CLS.size) clsObj(o.id, true); // jaw.hookClass 로 이 id 에 걸어 둔 클래스 시작
    const L = prog.belongs.get(o.id);
    if (!L) return;
    if (spawnDepth >= 64) throw rt('귀속된 파일이 오브젝트를 너무 깊게 연달아 만들고 있습니다', n);
    spawnDepth++;
    try {
      // 귀속된 파일들의 최상위 var 를 먼저 모두 만든 뒤 run{ } 시작 (파일 순서와 상관없이 서로의 변수를 읽음)
      const made = [];
      for (const path of L) {
        const i = initInst(o, path);
        if (i) made.push(i);
      }
      for (const i of made) if (!i.tk.dead) startInst(o, i);
    } finally {
      spawnDepth--;
    }
  }
  function modVars(m, env) {
    if (m.ext) modVars(prog.tasks.get(m.ext), env);
    for (const s of m.ast) if (s.k === 'var') exec(s, env);
  } // 파일 최상위 var — jaw.extends 부모부터 (내가 같은 이름을 다시 선언하면 같은 자리에 내 값)
  function initInst(o, path) {
    // 오브젝트에 귀속된 실행 하나: 최상위 var
    if (!o.insts) o.insts = [];
    if (o.insts.some(i => i.path === path)) return null; // 같은 파일은 한 번만
    const tk = { dead: false },
      env = new Env(null);
    env.self = o.id;
    env.tk = tk;
    const inst = { path, env, tk, runEnvs: [] };
    o.insts.push(inst);
    io.sys && io.sys(`⊕ ${path} → obj.${o.id}`);
    const prev = selfNow;
    try {
      selfNow = o.id;
      modVars(prog.tasks.get(path), env);
    } catch (e) {
      if (e !== tk) {
        if (!halted) halted = e;
        throw e;
      }
    } finally {
      selfNow = prev;
    }
    return inst;
  }
  // sendto 로 넘어가기: 넘기기 전에 정지 확인 → setTimeout(0) 뒤 (서로 계속 넘어가도 탭이 멈추지 않음)
  function sendLater(path) {
    if (path == null) return null; // terminateThis: 넘어갈 곳 없이 그 run 만 끝
    if (halted) return Promise.reject(halted);
    if (ctl.stop) return Promise.reject(STOP);
    return new Promise(r => setTimeout(r, 0)).then(() => {
      if (halted) throw halted;
      if (ctl.stop) throw STOP;
      return runTask(path);
    });
  }
  function startInst(o, inst) {
    // run{ } 들을 시작
    const m = prog.tasks.get(inst.path),
      tk = inst.tk,
      env = inst.env;
    const prev = selfNow;
    try {
      for (const r of m.ast) {
        if (r.k !== 'run' || r.cls) continue; // 클래스 부품 run 은 그 클래스가 시작될 때만
        const renv = runEnv(env, r, m);
        inst.runEnvs.push(renv); // run{ } 바로 안의 var 도 obj.id.변수 로 보임 · run 마다 제 tk (jaw.breakRun …)
        renv.dc = { n: 0 }; // 함수 호출 깊이 — run 마다 따로
        let pr0;
        try {
          pr0 = runSeq(r.body, renv);
        } catch (e) {
          if (!(e instanceof JBSend)) throw e;
          pr0 = sendLater(e.path);
        } // 귀속된 파일의 sendto
        if (pr0) {
          const pr = pr0
            .catch(e => (e instanceof JBSend ? sendLater(e.path) : Promise.reject(e)))
            .catch(e => {
              if (e !== tk && !halted) halted = e;
            });
          bg.add(pr);
          pr.finally(() => bg.delete(pr));
        }
      }
    } catch (e) {
      if (e !== tk) {
        if (!halted) halted = e;
        throw e;
      }
    } finally {
      selfNow = prev;
    }
  }
  /* 클래스 (실행자) — 위치 · 형태 없는 오브젝트 (고스트) · 장면에 매이지 않음 (실행기 run.c 와 같음)
   *   run belongClass("a", "b"){ } (또는 run 안 jaw.belongToClass("a");) = 그 클래스의 부품
   *   jaw.setClass("a") = 지금 시작 (이름당 하나) · jaw.hookClass("a") to ("obj") = 오브젝트마다 따로 하나 (파일 변수도 따로) · 그 오브젝트가 있을 때만
   *   jaw.runClass("a") = 부품 run 들을 함수처럼 지금 한 번씩 차례로 (파일 변수는 이번 한 번만) */
  const CLS = new Map();
  const clsHas = (r, id) => r.k === 'run' && !!r.cls && r.cls.includes(id);
  const clsKnown = id => {
    for (const m of prog.tasks.values()) if (m.ast.some(r => clsHas(r, id))) return true;
    return false;
  };
  function clsOf(id, hook) {
    const key = id + '\u0000' + (hook ?? '');
    let k = CLS.get(key);
    if (!k) {
      k = { id, hook, tk: null };
      CLS.set(key, k);
    }
    return k;
  }
  const clsLive = k => !!k.tk && !tkDeadOf(k.tk);
  function clsStop(k) {
    if (k.tk) {
      k.tk.dead = true;
      io.sys && io.sys(k.hook != null ? `⊖ 클래스 ${k.id} · ${k.hook}` : `⊖ 클래스 ${k.id}`);
    }
    k.tk = null;
  }
  function clsStart(k) {
    if (clsLive(k)) return;
    const tk = { dead: false };
    k.tk = tk;
    io.sys && io.sys(k.hook != null ? `⊕ 클래스 ${k.id} · ${k.hook}` : `⊕ 클래스 ${k.id}`);
    const prev = selfNow;
    try {
      for (const m of prog.tasks.values()) {
        if (!m.ast.some(r => clsHas(r, k.id))) continue;
        const env = new Env(null);
        env.tk = tk;
        env.runEnvs = [];
        env.self = k.hook ?? null; // 파일 변수 = 클래스마다 따로 · 후킹 = 그 오브젝트가 자기 자신 (obj. · "&" · "" id)
        selfNow = k.hook ?? null;
        modVars(m, env);
        for (const r of m.ast) {
          if (!clsHas(r, k.id)) continue;
          const renv = runEnv(env, r, m);
          env.runEnvs.push(renv);
          renv.dc = { n: 0 };
          let pr0;
          try {
            pr0 = runSeq(r.body, renv);
          } catch (e) {
            if (!(e instanceof JBSend)) throw e;
            pr0 = sendLater(e.path);
          }
          if (pr0) {
            const pr = pr0
              .catch(e => (e instanceof JBSend ? sendLater(e.path) : Promise.reject(e)))
              .catch(e => {
                if (e !== tk && !halted) halted = e;
              });
            bg.add(pr);
            pr.finally(() => bg.delete(pr));
          }
        }
      }
    } catch (e) {
      if (e !== tk) {
        if (!halted) halted = e;
        throw e;
      }
    } finally {
      selfNow = prev;
    }
  }
  function clsObj(id, alive) {
    for (const k of CLS.values())
      if (k.hook === id) {
        if (alive) clsStart(k);
        else clsStop(k);
      }
  } // 오브젝트가 생김 · 지워짐 → 그 오브젝트에 후킹된 클래스
  function clsRunNow(id, env) {
    // jaw.runClass — 부품 run 들을 이 run 안에서 차례로
    const parts = [];
    for (const m of prog.tasks.values()) for (const r of m.ast) if (clsHas(r, id)) parts.push([m, r]);
    let i = 0,
      menv = null,
      mcur = null;
    const step = () => {
      for (; i < parts.length;) {
        const [m, r] = parts[i++];
        if (m !== mcur) {
          mcur = m;
          menv = new Env(null);
          menv.tk = env.tk;
          menv.runEnvs = [];
          const prev = selfNow;
          try {
            selfNow = null;
            modVars(m, menv);
          } finally {
            selfNow = prev;
          }
        }
        const renv = runEnv(menv, r, m);
        renv.dc = { n: 0 };
        const p = runSeq(r.body, renv);
        if (p && p.then)
          return p.then(() => {
            if (tkDeadOf(env.tk)) return;
            return step();
          });
        if (tkDeadOf(env.tk)) return;
      }
    };
    return step();
  }
  // 장면에 귀속된 파일 (can.BelongScene): 그 장면에 들어오면 실행, 나가면 멈춤
  function runSceneCode(name) {
    const L = name && prog.sceneBelongs.get(name);
    if (!L) return;
    for (const path of L) {
      const m = prog.tasks.get(path),
        tk = { dead: false },
        env = new Env(null);
      env.tk = tk;
      sceneInsts.push(tk);
      io.sys && io.sys(`⊕ ${path} → 장면 ${name}`);
      const prev = selfNow;
      try {
        modVars(m, env);
        for (const r of m.ast) {
          if (r.k !== 'run' || r.cls) continue; // 클래스 부품 run 은 그 클래스가 시작될 때만
          const pr0 = runSeq(r.body, runEnv(env, r, m));
          if (pr0) {
            const pr = pr0.catch(e => {
              if (e !== tk && !halted) halted = e;
            });
            bg.add(pr);
            pr.finally(() => bg.delete(pr));
          }
        }
      } catch (e) {
        if (e !== tk) {
          if (!halted) halted = e;
          throw e;
        }
      } finally {
        selfNow = prev;
      }
      if (tk.dead) break; // 장면 코드가 바로 다른 장면으로 보냄
    }
  }
