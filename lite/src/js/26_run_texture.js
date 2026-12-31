  function imgLoad(e, path, n) {
    // 읽기 (처음 쓰일 때 · 램 한도로 비운 뒤 다시 쓰일 때)
    e.ld = true;
    io.dis.loadImage(prog.files[path]).then(
      t => {
        e.ld = false;
        e.img = t.img;
        e.w = t.w;
        e.h = t.h;
        e.mem = JBMEM.add(t.w * t.h * 4, () => {
          e.img = null;
          e.mem = null;
        }); // 비우면 img 만 없앰 (크기는 남김) → 다시 그릴 때 again()
        redraw();
      },
      () => {
        e.ld = false;
        e.bad = true;
        if (!halted) halted = rt(`이미지 '${path}' 을(를) 읽지 못했습니다 (손상되었거나 지원하지 않는 형식)`, n);
      },
    );
  }
  function imgOf(path, n) {
    let e = imgCache.get(path);
    if (!e) {
      e = { img: null, w: 0, h: 0, mem: null, ld: false, bad: false, again: null };
      imgCache.set(path, e);
      if (io.dis && io.dis.loadImage) {
        e.again = () => {
          if (!e.ld && !e.bad && !e.img) imgLoad(e, path, n);
        };
        imgLoad(e, path, n);
      }
    }
    return e;
  }
  // ---- 타일맵 (.tl) ----
  // 레이어마다 한 장의 이미지로 미리 그려 오브젝트 하나로 (타일마다 오브젝트를 만들지 않음 — 가벼움)
  // 콜라이더: 보이는 레이어의 콜라이더 타일을 붙어 있는 것끼리 사각형으로 합쳐 보이지 않는 벽으로 (오르기 블럭 칸은 막지 않음)
  const tlCache = new Map(),
    tlPlaced = new Map(); // 경로 → 읽은 타일맵 · 타일맵 id → 만든 오브젝트 id 들
  const tlFree = r => {
    if (r.img) {
      r.img.width = r.img.height = 1;
      r.img = null;
    }
    r.mem = null;
  }; // 램 한도: 레이어 그림을 비움 (다시 보이면 again() 으로 다시 그림)
  function tlRead(path, n) {
    let t = tlCache.get(path);
    if (t) return t;
    let j;
    try {
      j = JSON.parse(prog.files[path]);
    } catch (e) {
      throw rt(`'${path}' 은(는) 올바른 타일맵 파일이 아닙니다 (JSON 이 아님)`, n);
    }
    if (!j || j.format !== 'jawbreaker-tilemap' || !Array.isArray(j.layers) || !Array.isArray(j.textures))
      throw rt(`'${path}' 은(는) 타일맵 에디터의 .tl 파일이 아닙니다`, n);
    const w = j.width | 0,
      h = j.height | 0,
      ts = +j.tileSize;
    if (!(w > 0 && h > 0 && ts > 0)) throw rt(`'${path}' 의 크기가 올바르지 않습니다`, n);
    const tex = j.textures.map(x => ({
      data: typeof x.data === 'string' ? x.data : null,
      col: !!x.collider,
      climb: !!x.climb,
      name: String(x.name || ''),
    }));
    const layers = j.layers.map((l, i) => {
      if (!Array.isArray(l.tiles) || l.tiles.length !== w * h)
        throw rt(`'${path}' 레이어 ${i} 의 칸 수가 ${w}×${h} 와 다릅니다`, n);
      return {
        visible: l.visible !== false,
        tiles: l.tiles.map(v => (Number.isInteger(v) && v >= 0 && v < tex.length ? v : -1)),
      };
    });
    const miss = tex.filter(x => !x.data).map(x => x.name);
    if (miss.length)
      io.sys &&
        io.sys(
          `⚠ ${path}: 이미지가 없는 텍스쳐 ${miss.length}개 (${miss.slice(0, 4).join(', ')}) — 타일맵 에디터에서 다시 저장하세요`,
        );
    const z =
      Array.isArray(j.zero) &&
      Number.isInteger(j.zero[0]) &&
      Number.isInteger(j.zero[1]) &&
      j.zero[0] >= 0 &&
      j.zero[1] >= 0 &&
      j.zero[0] < w &&
      j.zero[1] < h
        ? j.zero
        : null; // 에디터에서 정한 [0, 0] 칸
    t = { w, h, ts, tex, layers, zero: z, imgs: null };
    tlCache.set(path, t);
    return t;
  }
  function tlImages(t) {
    // 텍스쳐 이미지 (한 번만 읽음)
    if (!t.imgs)
      t.imgs = Promise.all(
        t.tex.map(x =>
          x.data && io.dis && io.dis.loadImage
            ? io.dis.loadImage(x.data).then(
                r => r.img,
                () => null,
              )
            : Promise.resolve(null),
        ),
      ).then(a => {
        let b = 0;
        for (const im of a) if (im) b += (im.naturalWidth || 0) * (im.naturalHeight || 0) * 4;
        if (b) JBMEM.add(b, null);
        return a;
      }); // 램 한도: 타일 텍스쳐는 세기만 (레이어를 다시 그릴 때 씀)
    return t.imgs;
  }
  function tlSolid(t) {
    // 막힌 칸 → 합친 사각형 [칸 x, 칸 y, 가로 칸 수, 세로 칸 수]
    const { w, h } = t,
      solid = new Uint8Array(w * h),
      climb = new Uint8Array(w * h);
    for (const l of t.layers) {
      if (!l.visible) continue;
      for (let i = 0; i < w * h; i++) {
        const v = l.tiles[i];
        if (v < 0) continue;
        if (t.tex[v].climb) climb[i] = 1;
        else if (t.tex[v].col) solid[i] = 1;
      }
    }
    for (let i = 0; i < w * h; i++) if (climb[i]) solid[i] = 0;
    const runs = [],
      out = [];
    for (let y = 0; y < h; y++) {
      const r = [];
      for (let x = 0; x < w;) {
        if (!solid[y * w + x]) {
          x++;
          continue;
        }
        let e = x;
        while (e < w && solid[y * w + e]) e++;
        r.push([x, e - x]);
        x = e;
      }
      runs.push(r);
    }
    const open = new Map(); // "x,길이" → 아래로 이어지는 사각형
    for (let y = 0; y <= h; y++) {
      const cur = new Set(y < h ? runs[y].map(r => r[0] + ',' + r[1]) : []);
      for (const [k, b] of open)
        if (!cur.has(k)) {
          out.push(b);
          open.delete(k);
        }
      if (y < h)
        for (const [x, len] of runs[y]) {
          const k = x + ',' + len;
          if (open.has(k)) open.get(k)[3]++;
          else open.set(k, [x, y, len, 1]);
        }
    }
    return out;
  }
  function tilemapPlace(id, path, x, y, n) {
    // [x, y] 에 맵의 [0, 0] 지점 (에디터에서 정한 칸의 가운데 · 없으면 맵 가운데)
    const t = tlRead(path, n),
      W = t.w * t.ts,
      H = t.h * t.ts;
    const cx = t.zero ? x - ((t.zero[0] + 0.5) * t.ts - W / 2) : x,
      cy = t.zero ? y - (H / 2 - (t.zero[1] + 0.5) * t.ts) : y; // 맵 가운데의 위치
    for (const oid of tlPlaced.get(id) || []) {
      const o = objects.get(oid);
      if (o) {
        if (o.texture && o.texture.ref) JBMEM.drop(o.texture.ref.mem);
        objects.delete(oid);
        unlinkAll(oid);
      }
    } // 같은 id 로 다시 깔면 예전 것은 지움
    const made = [];
    t.layers.forEach((l, li) => {
      if (!l.visible) return;
      const oid = `${id}.layer${li}`,
        o = {
          id: oid,
          kind: 'rect',
          pos: { r: 1, c: 2, d: [cx, cy] },
          scale: { r: 1, c: 2, d: [W, H] },
          color: '#ffffff',
          alpha: 0,
          vel: { r: 1, c: 2, d: [0, 0] },
          layer: -1000 + li,
        }; // 이미지가 준비될 때까지 안 보임
      objects.set(oid, o);
      born(o, n);
      made.push(oid);
    });
    for (const [x, y, cw, ch] of tlSolid(t)) {
      const oid = `${id}.col${made.length}`,
        size = [cw * t.ts, ch * t.ts],
        px = cx - W / 2 + (x + cw / 2) * t.ts,
        py = cy + H / 2 - (y + ch / 2) * t.ts;
      const o = {
        id: oid,
        kind: 'none',
        pos: { r: 1, c: 2, d: [px, py] },
        scale: { r: 1, c: 2, d: size.slice() },
        color: '#000',
        vel: { r: 1, c: 2, d: [0, 0] },
        col: { off: [0, 0], size, e: 0, grav: false },
      };
      objects.set(oid, o);
      born(o, n);
      made.push(oid);
      colOn = true;
    }
    tlPlaced.set(id, made);
    layerOn = true;
    const nCol = made.filter(x => x.includes('.col')).length;
    io.sys &&
      io.sys(
        `🗺 타일맵 '${id}' (${t.w} × ${t.h} 칸 · 타일 ${t.ts}) — 레이어 ${made.length - nCol}장 · 콜라이더 ${nCol}개`,
      );
    if (colOn) physStart();
    redraw();
    if (!io.dis || !io.dis.loadImage || typeof document === 'undefined') return;
    return tlImages(t).then(imgs => {
      // 레이어 이미지를 그린 뒤 다음 줄 (깜빡이지 않게)
      t.layers.forEach((l, li) => {
        const o = objects.get(`${id}.layer${li}`);
        if (!o || !l.visible) return;
        const ref = { img: null, w: Math.max(1, Math.round(W)), h: Math.max(1, Math.round(H)), mem: null, again: null };
        ref.again = () => {
          // 레이어 한 장을 그림 (처음 · 램 한도로 비운 뒤 다시 보일 때)
          if (ref.img) return;
          const cv = document.createElement('canvas');
          cv.width = ref.w;
          cv.height = ref.h;
          const x = cv.getContext('2d');
          x.imageSmoothingEnabled = false;
          for (let i = 0; i < l.tiles.length; i++) {
            const v = l.tiles[i];
            if (v < 0 || !imgs[v]) continue;
            x.drawImage(imgs[v], (i % t.w) * t.ts, Math.floor(i / t.w) * t.ts, t.ts, t.ts);
          }
          ref.img = cv;
          ref.mem = JBMEM.add(ref.w * ref.h * 4, tlFree, { owner: ref });
        };
        ref.again();
        o.texture = { ref, x1: 0, y1: 0, x2: ref.w, y2: ref.h, path: 'tilemap:' + path + '#' + li };
        o.alpha = 255;
      });
      redraw();
    });
  }
  const jsons = new Map(); // jaw.setJson: id → 값 (복사본)
  // Magellan: 텍스쳐 id → 이미지의 부분 · 애니메이션 id → {frames, ms} · 애니메이션 재생 중인 오브젝트
  const texDefs = new Map(),
    animes = new Map(),
    animObjs = new Set();
  // getPart · setPart 의 구간: 0 부터 · 끝은 빠짐 · 범위 밖은 잘라 냄 (끝 < 시작 이면 빈 구간)
  const dRange = (env, a, n) => {
    let s = Math.trunc(+ev(a[0], env)) || 0,
      e = Math.trunc(+ev(a[1], env)) || 0;
    s = Math.max(0, Math.min(n, s));
    e = Math.max(s, Math.min(n, e));
    return [s, e];
  };
  const texOff = o => {
    const t = o.texture;
    if (t) {
      JBMEM.drop(t.cm);
      JBMEM.drop(t.om);
    }
  }; // 램 한도: 벗는 텍스쳐에 딸린 색 그림은 더 세지 않음
  function showTex(o, tid, n) {
    // 텍스쳐 입히기 (처음 입힐 때만 색을 #ffffff 로)
    const d = texDefs.get(tid);
    if (!o.texture) o.color = '#ffffff';
    texOff(o);
    o.texture = { ref: imgOf(d.path, n || d.n), id: d.img, path: d.path, x1: d.x1, y1: d.y1, x2: d.x2, y2: d.y2 };
    redraw();
  }
  function animeStart(o, aid, sp, t0, n) {
    const A = animes.get(aid);
    o.an = { id: aid, frames: A.frames, dur: A.ms / sp, start: t0, k: 0, next: null, n };
    showTex(o, A.frames[0], n);
    animObjs.add(o);
    physStart();
  }
  function animeStop(o) {
    if (o.an) {
      o.an = null;
      animObjs.delete(o);
    }
  }
  function animeStep(now) {
    // 프레임마다: 지금 프레임의 텍스쳐 · 끝나면 다음 애니메이션 (없으면 마지막 프레임에서 멈춤)
    for (const o of animObjs) {
      if (objects.get(o.id) !== o || !o.an) {
        animObjs.delete(o);
        continue;
      }
      if (popStack.length && !live(o)) continue; // 팝업 장면 때문에 멈춤
      const A = o.an,
        k = Math.floor((now - A.start) / A.dur);
      if (k >= A.frames.length) {
        if (A.next) animeStart(o, A.next.id, A.next.sp, A.start + A.dur * A.frames.length, A.n);
        else {
          o.an = null;
          animObjs.delete(o);
        }
        continue;
      }
      if (k !== A.k && k >= 0) {
        A.k = k;
        showTex(o, A.frames[k], A.n);
      }
    }
  }
  const jsonOut = new Map(); // 이번 실행에서 genJson 으로 쓴 파일 (loadJson 이 먼저 봄)
  let renderLim = 0; // dis.setRenderLimit: 메인 카메라 가운데에서 이 반지름(화면 픽셀) 안만 그림 · 0 = 제한 없음
  let physN = 1; // 물리 틱 번호 — 이번 틱에 부딪힌 콜라이더는 colN = physN (isCollided)
  const tweens = new Map(); // "id|속성" → for 로 바뀌는 중 (scale · alpha · color)
  const hexRgb = h => {
    let x = String(h).replace(/^#/, '');
    if (x.length === 3) x = x.replace(/./g, c => c + c);
    const n = parseInt(x, 16);
    return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
  }; // "#f00" → "#ff0000" 로 펼쳐서
  const rgbHex = a =>
    '#' +
    a
      .map(v =>
        Math.max(0, Math.min(255, Math.round(v)))
          .toString(16)
          .padStart(2, '0'),
      )
      .join('');
  // 색 바꾸기 — 3D 모델이면 모든 면도 같이 (면 하나는 "id_번호" 로)
  function colPut(o, cl) {
    o.color = cl;
    if (o.kind !== 'm3d') return;
    for (const id of o.m3.fids) {
      const f = objects.get(id);
      if (f && f.kind === 'f3d') f.color = cl;
    }
  }
  function tween(o, prop, to, ms, ease) {
    // 지금 값 → to 로 ms 동안 (끝나면 다음 줄) · ease = 이징 함수 (없으면 고른 빠르기)
    const key = o.id + '|' + prop,
      prev = tweens.get(key);
    if (prev) prev.res();
    const from =
      prop === 'fanA'
        ? [o.fan[1]]
        : prop === 'fanP'
          ? [o.fan[2]]
          : prop === 'scale'
            ? o.scale.d.slice()
            : prop === 'alpha'
              ? [o.alpha == null ? 255 : o.alpha]
              : prop === 'angle'
                ? [o.angle || 0]
                : prop === 'ov'
                  ? [...hexRgb(o.ov.color), o.ov.a]
                  : hexRgb(o.color);
    return new Promise((res, rej) => {
      // 바뀌기 시작하면 (첫 프레임) 다음 줄 · 끝은 기다리지 않음
      let done = false;
      const go = () => {
        if (done) return;
        done = true;
        ctl.last = performance.now();
        res();
      };
      tweens.set(key, {
        o,
        prop,
        from,
        to,
        ease,
        start: performance.now(),
        ms,
        res: go,
        first: go,
        rej: e => {
          if (!done) {
            done = true;
            rej(e);
          }
        },
      });
      physStart();
    });
  }
  function tweenStep(now) {
    for (const [key, w] of tweens) {
      if (objects.get(w.o.id) !== w.o) {
        tweens.delete(key);
        w.res();
        continue;
      } // 지워졌으면 끝
      if (popStack.length && !live(w.o)) continue; // 팝업 장면 때문에 멈춤
      const k = Math.min(1, (now - w.start) / w.ms),
        ke = w.ease && k < 1 ? w.ease(k) : k,
        v = w.from.map((f, i) => f + (w.to[i] - f) * ke);
      if (w.prop === 'fanA' || w.prop === 'fanP') {
        if (w.prop === 'fanA') w.o.fan[1] = Math.max(0, Math.min(360, v[0]));
        else w.o.fan[2] = v[0];
        w.o.fanPts(w.o);
      } else if (w.prop === 'scale') {
        w.o.scale.d[0] = v[0];
        w.o.scale.d[1] = v[1];
      } else if (w.prop === 'alpha') w.o.alpha = Math.round(v[0]);
      else if (w.prop === 'angle') setAng(w.o, v[0]);
      else if (w.prop === 'ov')
        w.o.ov = { color: rgbHex(v.slice(0, 3)), a: Math.max(0, Math.min(255, Math.round(v[3]))) };
      else colPut(w.o, rgbHex(v));
      if (w.first) {
        const f = w.first;
        w.first = null;
        f();
      }
      if (k >= 1) {
        tweens.delete(key);
        w.res();
      }
    }
  }
  const easeOf = (c, env) => {
    if (!c.easeExpr) return null;
    const v = String(ev(c.easeExpr, env)),
      f = EASES[v.toLowerCase()];
    if (!f) throw rt(EASE_BAD(v), c.easeExpr);
    return f;
  };
  const easeN = (c, env) => {
    const e = +ev(c.args[2], env);
    if (!(e >= 0 && e <= 6 && e === Math.trunc(e)))
      throw rt(`moveEase 의 이징 종류는 0 ~ 6 입니다 (0 = 이징 없음 · 받은 값: ${fmtAny(e)})`, c.args[2]);
    return e;
  };
  const easeMs = (c, env) => {
    const ms = c.forExpr ? +ev(c.forExpr, env) : 1000;
    if (!(ms >= 0)) throw rt(`이동 시간은 0 이상이어야 합니다 (받은 값: ${fmtAny(ms)})`, c.forExpr);
    return ms;
  };
  const tweenMs = (c, env) => {
    if (!c.forExpr) return 0;
    const ms = ev(c.forExpr, env);
    if (ms < 0) throw rt(`바뀌는 시간은 0 이상이어야 합니다 (받은 값: ${ms})`, c.forExpr);
    return ms;
  };
  // 부모-자식: 부모가 움직인 만큼 자식(과 그 자식)도 같이 움직임. 자식은 따로도 움직일 수 있음
  const kids = new Map(); // 부모 id → 자식 id Set
  const cloneNo = new Map(); // cloneObj 의 새 id 꼴 → 마지막 번호 (%count%)
  const links = new Map(); // dis.setLink: id → 묶인 오브젝트 id 들 (양쪽 다) — 부모 · 자식과 상관없이 같이 움직임
  function shiftKids(id, dx, dy, seen) {
    const ks = kids.get(id),
      fw = links.get(id);
    if ((!ks && !fw) || (dx === 0 && dy === 0)) return;
    seen = seen || new Set([id]);
    const mv = k => {
      if (seen.has(k)) return;
      seen.add(k);
      const c = objects.get(k);
      if (!c) return;
      c.pos.d[0] += dx;
      c.pos.d[1] += dy;
      shiftKids(k, dx, dy, seen);
    };
    if (ks) for (const k of ks) mv(k);
    if (fw) for (const k of fw) mv(k);
  }
  function unlinkAll(id) {
    const L = links.get(id);
    if (!L) return;
    for (const k of L) {
      const o = links.get(k);
      if (o) {
        o.delete(id);
        if (!o.size) links.delete(k);
      }
    }
    links.delete(id);
  }
  function setLink(c, env) {
    // dis.setLink("id1", "id2") — 묶인 것끼리는 이어서 다 같이 (a-b, b-c → a b c)
    const a = objOf(idArg(c, 0, env), c),
      bid = String(ev(c.args[1], env));
    if (!bid) {
      unlinkAll(a.id);
      return;
    } // "" = a 를 묶음에서 뺌
    const b = objOf(bid, c.args[1]);
    if (a === b) throw rt(`오브젝트를 자기 자신과 묶을 수는 없습니다 ('${a.id}')`, c);
    for (const [x, y] of [
      [a.id, b.id],
      [b.id, a.id],
    ]) {
      if (!links.has(x)) links.set(x, new Set());
      links.get(x).add(y);
    }
  }
  // o 를 da 도 더 돌림 — 같이 움직이는 것(자식 · setLink 묶음과 그 자식 …)도 한 덩어리로 같이 돎
  // 피벗: setLink 로 묶여 있으면 묶음 오브젝트들 피벗(위치)의 가운데, 아니면 o 의 위치 (자식은 부모 피벗을 축으로)
  function rotGroup(o, da) {
    if (!da) return;
    let px = o.pos.d[0],
      py = o.pos.d[1];
    if (links.has(o.id)) {
      const g = new Set([o.id]),
        st = [o.id];
      while (st.length) {
        const L = links.get(st.pop());
        if (L)
          for (const x of L)
            if (!g.has(x) && objects.has(x)) {
              g.add(x);
              st.push(x);
            }
      }
      px = 0;
      py = 0;
      for (const k of g) {
        const m = objects.get(k);
        px += m.pos.d[0];
        py += m.pos.d[1];
      }
      px /= g.size;
      py /= g.size;
    }
    const seen = new Set([o.id]),
      all = [o];
    const walk = id => {
      for (const S of [kids.get(id), links.get(id)])
        if (S)
          for (const k of S)
            if (!seen.has(k)) {
              seen.add(k);
              const m = objects.get(k);
              if (m) {
                all.push(m);
                walk(k);
              }
            }
    };
    walk(o.id);
    const r = da * D2R,
      c = Math.cos(r),
      sn = Math.sin(r);
    for (const m of all) {
      const x = m.pos.d[0] - px,
        y = m.pos.d[1] - py;
      m.pos.d[0] = px + x * c - y * sn;
      m.pos.d[1] = py + x * sn + y * c;
      m.angle = (m.angle || 0) + da;
    }
  }
  function setAng(o, a) {
    rotGroup(o, a - (o.angle || 0));
    o.angle = a;
  }
  let inbOrd = 0; // 입력칸 만든 순서 (Tab)
  function inbFilter(b, t) {
    // 입력칸 종류 · 최대 길이에 맞춤 (number = 숫자 · - · . · multi 가 아니면 줄바꿈 → 칸)
    t = t.replace(/\r/g, '');
    if (b.mode === 'number') t = t.replace(/[^0-9.\-]/g, '');
    else if (b.mode !== 'multi') t = t.replace(/[\n\t]/g, ' ');
    if (b.max > 0) t = [...t].slice(0, b.max).join('');
    return t;
  }
  function uiTree(o) {
    o.ui = true;
    const ks = kids.get(o.id);
    if (ks)
      for (const k of ks) {
        const c = objects.get(k);
        if (c && !c.ui) uiTree(c);
      }
  } // can.setUi: 자식도 같이
  function movePos(o, x, y) {
    const dx = x - o.pos.d[0],
      dy = y - o.pos.d[1];
    o.pos.d[0] = x;
    o.pos.d[1] = y;
    shiftKids(o.id, dx, dy);
  }
  const isAncestor = (a, b) => {
    for (let x = objects.get(b), n = 0; x && x.parent && n < 1000; x = objects.get(x.parent), n++)
      if (x.parent === a) return true;
    return false;
  };
  // 콜라이더(AABB) 충돌: 묶인(setAnchor) 오브젝트는 움직이지 않는 벽·바닥
  // 충돌하면 밀려나는 물체인가: 묶어둔(setAnchor) 것 · moveObj 로 옮기는 중인 것 · 멈춰 있는 보이지 않는 콜라이더(벽 · 바닥)는 안 밀림
  const pushable = o =>
    !o.anchored && !anims.has(o.id) && !(o.kind === 'none' && o.vel.d[0] === 0 && o.vel.d[1] === 0 && !o.col.grav);
  function animBlock(o) {
    const a = anims.get(o.id);
    if (!a) return;
    anims.delete(o.id);
    a.res();
    if (a.first) {
      const f = a.first;
      a.first = null;
      f();
    }
  } // moveObj 이동을 부딪힌 자리에서 끝냄
  // 콜라이더(AABB) 충돌 — x 로 정렬해 겹칠 수 있는 짝만 검사 (오브젝트가 많아도 빠름)
  // 질량 = 밀도 × 넓이 ÷ 10000 (100 × 100 · 밀도 1 = 1) · setMass 가 이김 · 움직이지 않는 것 = 질량 무한 (0) — C 엔진의 colInvM 과 같음
  const colInvM = (o, d) => {
    if (!d) return 0;
    const m = o.cMassSet ? o.cMass : ((o.cDens > 0 ? o.cDens : 1) * Math.abs(o.col.size[0] * o.col.size[1])) / 10000;
    return m > 1e-12 ? 1 / m : 1e12;
  };
  const colInvI = (o, im) => {
    // 관성 모멘트의 역수 · 회전 물리가 꺼져 있으면 0
    if (!o.cRot || im <= 0 || im >= 1e12) return 0;
    const m = 1 / im,
      w = o.col.size[0],
      h = o.col.size[1],
      cc = o.cCom || [0, 0],
      I = (m * (w * w + h * h)) / 12 + m * (cc[0] * cc[0] + cc[1] * cc[1]);
    return I > 1e-12 ? 1 / I : 0;
  };
  function colCom(o) {
    const r = (o.angle || 0) * D2R,
      c = Math.cos(r),
      s = Math.sin(r),
      cc = o.cCom || [0, 0],
      lx = o.col.off[0] + cc[0],
      ly = o.col.off[1] + cc[1];
    return [o.pos.d[0] + lx * c - ly * s, o.pos.d[1] + lx * s + ly * c];
  }
  function clipSeg(v, tx, ty, off) {
    const d0 = tx * v[0][0] + ty * v[0][1] - off,
      d1 = tx * v[1][0] + ty * v[1][1] - off;
    if (d0 > 0 && d1 > 0) return false;
    if (d0 > 0 || d1 > 0) {
      const k = d0 / (d0 - d1),
        p = [v[0][0] + (v[1][0] - v[0][0]) * k, v[0][1] + (v[1][1] - v[0][1]) * k];
      if (d0 > 0) v[0] = p;
      else v[1] = p;
    }
    return true;
  }
  // 상자 · 상자 접점 (Box2D-lite 방식 · 최대 2) — C 엔진의 obbContacts 와 같음
  function obbContacts(A, B, nx, ny, q, pts, dep) {
    const R = q < 2 ? A : B,
      I = q < 2 ? B : A,
      fx = q < 2 ? -nx : nx,
      fy = q < 2 ? -ny : ny;
    const ux = R.c,
      uy = R.s,
      vx = -R.s,
      vy = R.c;
    let hf, ht, tx, ty;
    if (Math.abs(fx * ux + fy * uy) > Math.abs(fx * vx + fy * vy)) {
      hf = R.hx;
      ht = R.hy;
      tx = vx;
      ty = vy;
    } else {
      hf = R.hy;
      ht = R.hx;
      tx = ux;
      ty = uy;
    }
    const front = fx * R.x + fy * R.y + hf,
      tc = tx * R.x + ty * R.y;
    const iux = I.c,
      iuy = I.s,
      ivx = -I.s,
      ivy = I.c,
      a1 = fx * iux + fy * iuy,
      a2 = fx * ivx + fy * ivy;
    let e;
    if (Math.abs(a1) > Math.abs(a2)) {
      const sg = a1 > 0 ? -1 : 1,
        cx = I.x + sg * iux * I.hx,
        cy = I.y + sg * iuy * I.hx;
      e = [
        [cx + ivx * I.hy, cy + ivy * I.hy],
        [cx - ivx * I.hy, cy - ivy * I.hy],
      ];
    } else {
      const sg = a2 > 0 ? -1 : 1,
        cx = I.x + sg * ivx * I.hy,
        cy = I.y + sg * ivy * I.hy;
      e = [
        [cx + iux * I.hx, cy + iuy * I.hx],
        [cx - iux * I.hx, cy - iuy * I.hx],
      ];
    }
    if (!clipSeg(e, tx, ty, tc + ht) || !clipSeg(e, -tx, -ty, -(tc - ht))) return 0;
    let n = 0;
    for (let k = 0; k < 2; k++) {
      const sp = fx * e[k][0] + fy * e[k][1] - front;
      if (sp < 0) {
        pts[n] = [e[k][0], e[k][1]];
        dep[n] = -sp;
        n++;
      }
    }
    return n;
  }
