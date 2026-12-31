  function texDraw(c, o, sw, sh, ovCol) {
    // ovCol: dis.setObjOverlay — 이미지의 불투명한 곳을 그 색 한 가지로 칠한 그림을 그림
    const t = o.texture,
      img = t.ref.img,
      sx = Math.min(t.x1, t.x2),
      sy = Math.min(t.y1, t.y2),
      rw = Math.abs(t.x2 - t.x1),
      rh = Math.abs(t.y2 - t.y1);
    let src = img,
      ssx = sx,
      ssy = sy;
    if (ovCol) {
      const key = ovCol + '|' + sx + '|' + sy + '|' + rw + '|' + rh + '|' + t.path;
      if (t.ovKey !== key) {
        const cv = t.ovCache || document.createElement('canvas');
        cv.width = Math.max(1, Math.ceil(rw));
        cv.height = Math.max(1, Math.ceil(rh));
        const x = cv.getContext('2d');
        x.clearRect(0, 0, cv.width, cv.height);
        x.drawImage(img, sx, sy, rw, rh, 0, 0, rw, rh);
        x.globalCompositeOperation = 'source-in';
        x.fillStyle = ovCol;
        x.fillRect(0, 0, rw, rh); // 모양 (투명도) 은 그대로 · 색만 한 가지로
        x.globalCompositeOperation = 'source-over';
        t.ovCache = cv;
        t.ovKey = key;
        t.om = JBMEM.own(t.om, cv.width * cv.height * 4, t, freeOv);
      } else if (t.om) t.om.t = JBMEM.n;
      src = t.ovCache;
      ssx = 0;
      ssy = 0;
    } else if (o.color.toLowerCase() !== '#ffffff') {
      const key = o.color + '|' + sx + '|' + sy + '|' + rw + '|' + rh + '|' + t.path;
      if (t.cacheKey !== key) {
        const cv = t.cache || document.createElement('canvas');
        cv.width = Math.max(1, Math.ceil(rw));
        cv.height = Math.max(1, Math.ceil(rh));
        const x = cv.getContext('2d');
        x.clearRect(0, 0, cv.width, cv.height);
        x.drawImage(img, sx, sy, rw, rh, 0, 0, rw, rh);
        x.globalCompositeOperation = 'multiply';
        x.fillStyle = o.color;
        x.fillRect(0, 0, rw, rh);
        x.globalCompositeOperation = 'destination-in';
        x.drawImage(img, sx, sy, rw, rh, 0, 0, rw, rh); // 투명한 곳은 그대로 투명
        x.globalCompositeOperation = 'source-over';
        t.cache = cv;
        t.cacheKey = key;
        t.cm = JBMEM.own(t.cm, cv.width * cv.height * 4, t, freeTint);
      } else if (t.cm) t.cm.t = JBMEM.n;
      src = t.cache;
      ssx = 0;
      ssy = 0;
    }
    let fx = t.x2 < t.x1,
      fy = t.y2 < t.y1;
    if (o.texRot) {
      const R = rotSrc(
        o,
        src,
        ssx,
        ssy,
        rw,
        rh,
        fx,
        fy,
        ovCol ? 'o' + t.ovKey : src === img ? 'p' + t.path : 'c' + t.cacheKey,
        ovCol ? '__rotOv' : '__rot',
      );
      if (R) {
        src = R;
        ssx = 0;
        ssy = 0;
        fx = fy = false;
      }
    } // mag.rotateTexture
    const px = o.pos.d[0] + (o.nud ? (o.nud[0] * sw) / 2 : 0),
      py = o.pos.d[1] + (o.nud ? (o.nud[1] * sh) / 2 : 0); // 기준점 (setObjNudge)
    c.imageSmoothingEnabled = false; // 성능 우선: 늘 픽셀 그대로
    if (o.soft && o.soft.dim === 2 && (!o.soft.idle || o.soft.shaped)) {
      softTex(c, o, src, ssx, ssy, rw, rh, fx, fy, px, py, sw, sh);
      return;
    } // wakppuBall 말랑함
    if (o.kind === 'poly' && o.pts && o.pts.length >= 3) {
      polyTex(c, o, src, ssx, ssy, rw, rh, fx, fy, px, py, sw, sh);
      return;
    }
    c.save();
    c.translate(px, py);
    c.scale(fx ? -1 : 1, fy ? 1 : -1); // 화면은 위쪽이 + 라서 한 번 뒤집어야 이미지가 바로 섬
    if (o.kind === 'circle') {
      c.beginPath();
      c.ellipse(0, 0, sw / 2, sh / 2, 0, 0, Math.PI * 2);
      c.clip();
    }
    c.drawImage(src, ssx, ssy, rw, rh, -sw / 2, -sh / 2, sw, sh);
    c.restore();
  }
  // wakppuBall 2D 말랑함 (0.9.3c): 격자 (사각형 · 원 = 정사각 격자를 원으로 폄 · 다각형 = 부채꼴 삼각형마다 k × k) 의 마디를 soft_at 만큼 옮겨 그림 — 실행기 render.c 의 softDraw2 와 같은 격자
  //   색만 = 옮긴 둘레 하나를 칠함 (삼각형 사이 이음매 없음) · 텍스쳐 = 삼각형마다 아핀으로 (polyTex 와 같은 방법)
  function softGeo(o) {
    const sf = o.soft,
      key =
        o.kind +
        '|' +
        sf.n +
        '|' +
        (o.kind === 'poly'
          ? JSON.stringify(o.pts) + '|' + o.pbase + '|' + Math.sign(o.scale.d[0]) + Math.sign(o.scale.d[1])
          : '');
    if (o.__sg && o.__sg.key === key) return o.__sg;
    const V = [],
      T = [],
      B = [];
    let G = sf.n * 4;
    if (G < 8) G = 8;
    if (G > 32) G = 32;
    if (o.kind === 'poly' && o.pts && o.pts.length >= 3) {
      let k = sf.n * 2;
      if (k < 2) k = 2;
      const sx = o.scale.d[0] < 0 ? -1 : 1,
        sy = o.scale.d[1] < 0 ? -1 : 1,
        P = o.pts.map(q => [(q[0] / o.pbase[0]) * sx, (q[1] / o.pbase[1]) * sy]);
      for (let f = 1; f + 1 < P.length; f++) {
        const A = P[0],
          Bq = P[f],
          C = P[f + 1],
          base = V.length,
          SIX = (i, j) => base + i * (k + 1) - (i * (i - 1)) / 2 + j;
        for (let i = 0; i <= k; i++)
          for (let j = 0; j <= k - i; j++) {
            const a = i / k,
              b = j / k;
            V.push([A[0] + (Bq[0] - A[0]) * a + (C[0] - A[0]) * b, A[1] + (Bq[1] - A[1]) * a + (C[1] - A[1]) * b]);
          }
        for (let i = 0; i < k; i++)
          for (let j = 0; j < k - i; j++) {
            T.push(SIX(i, j), SIX(i + 1, j), SIX(i, j + 1));
            if (j < k - 1 - i) T.push(SIX(i + 1, j), SIX(i + 1, j + 1), SIX(i, j + 1));
          }
      }
      const BV = [];
      for (let i = 0; i < P.length; i++) {
        const a = P[i],
          b = P[(i + 1) % P.length];
        for (let t = 0; t < k; t++) BV.push([a[0] + ((b[0] - a[0]) * t) / k, a[1] + ((b[1] - a[1]) * t) / k]);
      }
      o.__sg = { key, V, T, BV };
      return o.__sg;
    }
    for (let j = 0; j <= G; j++)
      for (let i = 0; i <= G; i++) {
        if (o.kind === 'circle') {
          const x = (2 * i) / G - 1,
            y = 1 - (2 * j) / G;
          V.push([0.5 * x * Math.sqrt(1 - (y * y) / 2), 0.5 * y * Math.sqrt(1 - (x * x) / 2)]);
        } else V.push([i / G - 0.5, 0.5 - j / G]);
      }
    for (let j = 0; j < G; j++)
      for (let i = 0; i < G; i++) {
        const a = j * (G + 1) + i;
        T.push(a, a + 1, a + G + 2, a, a + G + 2, a + G + 1);
      }
    for (let i = 0; i < G; i++) B.push(i);
    for (let j = 0; j < G; j++) B.push(j * (G + 1) + G);
    for (let i = G; i > 0; i--) B.push(G * (G + 1) + i);
    for (let j = G; j > 0; j--) B.push(j * (G + 1));
    o.__sg = { key, V, T, BV: B.map(q => V[q]) };
    return o.__sg;
  }
  const SOFT_Q = [0, 0, 0],
    SOFT_D = [0, 0, 0];
  function softXY(sf, L, px, py, sw, sh) {
    SOFT_Q[0] = L[0] + 0.5;
    SOFT_Q[1] = L[1] + 0.5;
    softAt(sf, SOFT_Q, SOFT_D);
    return [px + (L[0] + SOFT_D[0]) * sw, py + (L[1] + SOFT_D[1]) * sh];
  }
  function softFill(c, o, px, py, sw, sh) {
    // 색만: 옮긴 둘레 (회전은 부르는 쪽 변환에)
    const sf = o.soft,
      g = softGeo(o);
    c.beginPath();
    g.BV.forEach((L, i) => {
      const p = softXY(sf, L, px, py, sw, sh);
      if (i) c.lineTo(p[0], p[1]);
      else c.moveTo(p[0], p[1]);
    });
    c.closePath();
    c.fill();
  }
  function softTex(c, o, src, sx, sy, rw, rh, fx, fy, px, py, sw, sh) {
    // 텍스쳐: 삼각형마다 (q = 격자 자리 0 ~ 1 → 그림 자리)
    const sf = o.soft,
      g = softGeo(o),
      P = g.V.map(L => {
        const p = softXY(sf, L, px, py, sw, sh);
        let tu = L[0] + 0.5,
          tv = 0.5 - L[1];
        if (fx) tu = 1 - tu;
        if (fy) tv = 1 - tv;
        return [p[0], p[1], sx + tu * rw, sy + tv * rh];
      });
    const m = c.getTransform(),
      ex = 0.6 / (Math.hypot(m.a, m.b) || 1);
    for (let t = 0; t < g.T.length; t += 3) {
      const Pa = P[g.T[t]],
        Pb = P[g.T[t + 1]],
        Pc = P[g.T[t + 2]],
        u0 = Pa[2],
        v0 = Pa[3],
        u1 = Pb[2],
        v1 = Pb[3],
        u2 = Pc[2],
        v2 = Pc[3],
        den = (u1 - u0) * (v2 - v0) - (u2 - u0) * (v1 - v0);
      if (Math.abs(den) < 1e-12) continue;
      const a = ((Pb[0] - Pa[0]) * (v2 - v0) - (Pc[0] - Pa[0]) * (v1 - v0)) / den,
        cc = ((Pc[0] - Pa[0]) * (u1 - u0) - (Pb[0] - Pa[0]) * (u2 - u0)) / den,
        b = ((Pb[1] - Pa[1]) * (v2 - v0) - (Pc[1] - Pa[1]) * (v1 - v0)) / den,
        dd = ((Pc[1] - Pa[1]) * (u1 - u0) - (Pb[1] - Pa[1]) * (u2 - u0)) / den;
      const ox = (Pa[0] + Pb[0] + Pc[0]) / 3,
        oy = (Pa[1] + Pb[1] + Pc[1]) / 3,
        gr = q => {
          const dx = q[0] - ox,
            dy = q[1] - oy,
            l = Math.hypot(dx, dy) || 1;
          return [q[0] + (dx / l) * ex, q[1] + (dy / l) * ex];
        };
      const GA = gr(Pa),
        GB = gr(Pb),
        GC = gr(Pc);
      c.save();
      c.beginPath();
      c.moveTo(GA[0], GA[1]);
      c.lineTo(GB[0], GB[1]);
      c.lineTo(GC[0], GC[1]);
      c.closePath();
      c.clip();
      c.transform(a, b, cc, dd, Pa[0] - a * u0 - cc * v0, Pa[1] - b * u0 - dd * v0);
      c.drawImage(src, 0, 0);
      c.restore();
    }
  }
  // mag.rotateTexture: 그 부분을 (뒤집기 먼저) 가운데를 축으로 돌린 같은 크기의 그림 (밖으로 나간 모서리는 잘림 · 빈 곳은 투명 · 픽셀 그대로) — 실행기 render.c 의 rotImg 와 같음
  function rotSrc(o, src, sx, sy, rw, rh, fx, fy, key, slot) {
    const k = key + '|' + sx + '|' + sy + '|' + rw + '|' + rh + '|' + fx + '|' + fy + '|' + o.texRot,
      R = o[slot];
    if (R && R.k === k) return R.cv;
    const W = Math.max(1, Math.ceil(rw)),
      H = Math.max(1, Math.ceil(rh));
    if (W > 8192 || H > 8192) return null;
    const cv = R ? R.cv : document.createElement('canvas');
    cv.width = W;
    cv.height = H;
    const x = cv.getContext('2d');
    x.imageSmoothingEnabled = false;
    x.clearRect(0, 0, W, H);
    x.translate(W / 2, H / 2);
    x.rotate(-o.texRot * D2R);
    x.scale(fx ? -1 : 1, fy ? -1 : 1);
    x.drawImage(src, sx, sy, rw, rh, -rw / 2, -rh / 2, rw, rh);
    o[slot] = { k, cv };
    return cv;
  }
  // 다각형 텍스쳐 (0.9.2): 꼭짓점 4개 = 그 모양으로 찌그러뜨림 (1번 = 그림 왼쪽 위 · 2번 오른쪽 위 · 3번 오른쪽 아래 · 4번 왼쪽 아래 · 볼록 = 원근 (사영) · 오목 · 꼬임 = 쌍선형) · 3개 = 그 모양으로 자름 (그림은 둘레 사각형에)
  //   실행기 render.c 의 polyTex 와 같음 — 칸 N×N (화면에서 가장 긴 변 32 픽셀마다 · 4 ~ 24) 의 삼각형마다 아핀으로
  function polyTex(c, o, src, sx, sy, rw, rh, fx, fy, px, py, sw, sh) {
    const kx = o.scale.d[0] / o.pbase[0],
      ky = o.scale.d[1] / o.pbase[1],
      P = o.pts.slice(0, 4).map(q => [px + q[0] * kx, py + q[1] * ky]);
    if (P.length === 3) {
      c.save();
      c.beginPath();
      P.forEach((q, i) => (i ? c.lineTo(q[0], q[1]) : c.moveTo(q[0], q[1])));
      c.closePath();
      c.clip();
      c.translate(px, py);
      c.scale(fx ? -1 : 1, fy ? 1 : -1);
      c.drawImage(src, sx, sy, rw, rh, -sw / 2, -sh / 2, sw, sh);
      c.restore();
      return;
    }
    let pos = 0,
      neg = 0;
    for (let i = 0; i < 4; i++) {
      const a = P[i],
        b = P[(i + 1) & 3],
        q = P[(i + 2) & 3],
        z = (b[0] - a[0]) * (q[1] - b[1]) - (b[1] - a[1]) * (q[0] - b[0]);
      if (z > 1e-12) pos++;
      else if (z < -1e-12) neg++;
    }
    let convex = !(pos && neg) && pos + neg >= 3;
    const [x0, y0] = P[0],
      [x1, y1] = P[1],
      [x2, y2] = P[2],
      [x3, y3] = P[3];
    let A = 0,
      B = 0,
      Cc = x0,
      D = 0,
      E = 0,
      F = y0,
      G = 0,
      H = 0;
    if (convex) {
      // 단위 사각형 → 사각형 사영 변환 (Heckbert)
      const dx1 = x1 - x2,
        dx2 = x3 - x2,
        dx3 = x0 - x1 + x2 - x3,
        dy1 = y1 - y2,
        dy2 = y3 - y2,
        dy3 = y0 - y1 + y2 - y3,
        den = dx1 * dy2 - dx2 * dy1;
      if (Math.abs(dx3) < 1e-9 && Math.abs(dy3) < 1e-9) {
        A = x1 - x0;
        B = x2 - x1;
        D = y1 - y0;
        E = y2 - y1;
      } else if (Math.abs(den) > 1e-12) {
        G = (dx3 * dy2 - dx2 * dy3) / den;
        H = (dx1 * dy3 - dx3 * dy1) / den;
        A = x1 - x0 + G * x1;
        B = x3 - x0 + H * x3;
        D = y1 - y0 + G * y1;
        E = y3 - y0 + H * y3;
      } else convex = false;
      if (convex && (1 + G <= 1e-6 || 1 + H <= 1e-6 || 1 + G + H <= 1e-6)) convex = false;
    }
    const m = c.getTransform(),
      sc = Math.hypot(m.a, m.b) || 1;
    let L = 0;
    for (let i = 0; i < 4; i++)
      L = Math.max(L, Math.hypot(P[(i + 1) & 3][0] - P[i][0], P[(i + 1) & 3][1] - P[i][1]) * sc);
    const N = Math.floor(Math.min(24, Math.max(4, L / 32))),
      grid = [],
      ex = 0.6 / sc;
    for (let j = 0; j <= N; j++)
      for (let i = 0; i <= N; i++) {
        const u = i / N,
          w = j / N;
        if (convex) {
          const q = G * u + H * w + 1;
          grid.push([(A * u + B * w + Cc) / q, (D * u + E * w + F) / q, u, w]);
        } else
          grid.push([
            (1 - w) * ((1 - u) * x0 + u * x1) + w * ((1 - u) * x3 + u * x2),
            (1 - w) * ((1 - u) * y0 + u * y1) + w * ((1 - u) * y3 + u * y2),
            u,
            w,
          ]);
      }
    const S = q => [sx + (fx ? 1 - q[2] : q[2]) * rw, sy + (fy ? 1 - q[3] : q[3]) * rh];
    const tri = (Pa, Pb, Pc) => {
      const [u0, v0] = S(Pa),
        [u1, v1] = S(Pb),
        [u2, v2] = S(Pc),
        den = (u1 - u0) * (v2 - v0) - (u2 - u0) * (v1 - v0);
      if (Math.abs(den) < 1e-12) return;
      const a = ((Pb[0] - Pa[0]) * (v2 - v0) - (Pc[0] - Pa[0]) * (v1 - v0)) / den,
        cc = ((Pc[0] - Pa[0]) * (u1 - u0) - (Pb[0] - Pa[0]) * (u2 - u0)) / den,
        b = ((Pb[1] - Pa[1]) * (v2 - v0) - (Pc[1] - Pa[1]) * (v1 - v0)) / den,
        dd = ((Pc[1] - Pa[1]) * (u1 - u0) - (Pb[1] - Pa[1]) * (u2 - u0)) / den;
      const ox = (Pa[0] + Pb[0] + Pc[0]) / 3,
        oy = (Pa[1] + Pb[1] + Pc[1]) / 3,
        gr = q => {
          const dx = q[0] - ox,
            dy = q[1] - oy,
            l = Math.hypot(dx, dy) || 1;
          return [q[0] + (dx / l) * ex, q[1] + (dy / l) * ex];
        }; // 이음매가 보이지 않게 조금 넓혀 자름
      const GA = gr(Pa),
        GB = gr(Pb),
        GC = gr(Pc);
      c.save();
      c.beginPath();
      c.moveTo(GA[0], GA[1]);
      c.lineTo(GB[0], GB[1]);
      c.lineTo(GC[0], GC[1]);
      c.closePath();
      c.clip();
      c.transform(a, b, cc, dd, Pa[0] - a * u0 - cc * v0, Pa[1] - b * u0 - dd * v0);
      c.drawImage(src, 0, 0);
      c.restore();
    };
    for (let j = 0; j < N; j++)
      for (let i = 0; i < N; i++) {
        const k = j * (N + 1) + i;
        tri(grid[k], grid[k + 1], grid[k + N + 2]);
        tri(grid[k], grid[k + N + 2], grid[k + N + 1]);
      }
  }
  function fitCanvas() {
    geo = null; // 크기가 바뀜 → 다시 잼
    if (el.hidden) return;
    const w = area.clientWidth,
      h = area.clientHeight,
      d = RES(),
      u = UN(),
      g = geom();
    last = [Math.round(w / u), Math.round(h / u)]; // 화면 크기 (단위) 는 영역 기준 그대로
    // 캔버스는 디스플레이 전체를 덮음 (위 막대 · 여백에서도 오브젝트가 보임)
    cv.style.left = -g.ox + 'px';
    cv.style.top = -g.oy + 'px';
    cv.style.right = 'auto';
    cv.style.bottom = 'auto';
    cv.style.width = g.EW + 'px';
    cv.style.height = g.EH + 'px';
    cv.width = Math.max(1, Math.round(g.EW * d));
    cv.height = Math.max(1, Math.round(g.EH * d));
    const c = C2();
    c.setTransform(d, 0, 0, -d, (g.ox + w / 2) * d, (g.oy + h / 2) * d); // (0,0) = 화면 가운데, y 는 위로
    sizeEl.textContent = `[${last[0]}, ${last[1]}]`; // 구석의 [screenX, screenY]
    paint();
  }
  addEventListener('resize', fitCanvas);
  function pjScroll() {
    geo = null;
  } // pj.viewingX · viewingY 는 pageView() 가 그때그때 잼   // 페이지를 스크롤하면 게임 칸 자리가 바뀜 (마우스 좌표)
  function pjAreaHome() {
    area.style.display = 'none';
    areaHome[0].insertBefore(area, areaHome[1]);
    geo = null;
  }
  function pjOff() {
    if (!pjOn) return;
    pjOn = false;
    el.classList.remove('pj');
    el.removeEventListener('scroll', pjScroll);
    if (area.parentNode !== areaHome[0]) areaHome[0].insertBefore(area, areaHome[1]);
    area.style.display = '';
    area.style.background = '';
    pjRoot.remove();
    pjRoot = pjCol = null;
    pjEls.clear();
    pjLast = 0;
    geo = null;
  }
  if (window.visualViewport) visualViewport.addEventListener('resize', fitCanvas);
  return {
    open() {
      el.hidden = false;
      fitCanvas();
      const a = document.activeElement;
      if (a && a.blur && a !== document.body) a.blur();
    },
    close() {
      el.hidden = true;
      killTicker();
      if (!keysLive) keyClear();
      ptrs[0].clear();
      ptrs[1].clear();
    },
    isOpen() {
      return !el.hidden;
    }, // 내부 틱이 화면이 닫혔는지 확인
    screenScale(on) {
      sizeEl.hidden = !on;
    },
    setResol(n) {
      if (resol !== n) {
        resol = n;
        geo = null;
      }
    },
    showColliders(on) {
      showCol = !!on;
    },
    // b: 0 왼쪽 · 터치 · 1 오른쪽 단추
    clicked(b = 0) {
      return !el.hidden && (pDown[b] > 0 || fN <= tapF[b] + 1) ? 1 : 0;
    },
    frameNo() {
      return fN;
    },
    mouse() {
      return [mx, my];
    },
    wheel() {
      return wheelSum;
    },
    touch(i) {
      if (i < 0) return fing.length;
      const id = fing[i];
      return id === undefined ? null : ptrs[0].get(id) || null;
    },
    pick3d(x, y) {
      // obJector: 화면 좌표 (가운데 0 · 위 +) → 가장 앞의 면 {face, model}
      const px = H3cx + x * H3d,
        py = H3cy - y * H3d;
      let best = null;
      for (const t of H3) {
        const [A, B, C] = t.p,
          d1 = (px - B[0]) * (A[1] - B[1]) - (A[0] - B[0]) * (py - B[1]),
          d2 = (px - C[0]) * (B[1] - C[1]) - (B[0] - C[0]) * (py - C[1]),
          d3 = (px - A[0]) * (C[1] - A[1]) - (C[0] - A[0]) * (py - A[1]);
        if ((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0)) continue;
        if (!best || t.d < best.d) best = t;
      }
      return best;
    },
    mouseIn() {
      return !el.hidden && mIn;
    },
    clicks(b = 0) {
      return el.hidden ? [] : clickLog[b];
    },
    key(n) {
      if (el.hidden && !keysLive) return 0;
      n = keyCanon(n);
      const t = keyTap.get(n);
      return keySet.has(n) || (t !== undefined && fN <= t + 1) ? 1 : 0;
    },
    keysOn(b) {
      keysLive = !!b;
      if (!b && el.hidden) keyClear();
    },
    pointers(b = 0) {
      return el.hidden ? [] : [...ptrs[b].values()];
    },
    ptrLog(b = 0) {
      return el.hidden ? [] : ptrLog[b];
    }, // 포인터 누름 · 움직임 · 뗌 기록
    ptrNow(b = 0) {
      return el.hidden ? [] : [...ptrs[b]].map(([id, q]) => [id, q[0], q[1]]);
    }, // 지금 누르고 있는 포인터 [id, x, y]
    size() {
      if (!el.hidden) {
        const g = geom();
        last = [Math.round(g.w / g.u), Math.round(g.h / g.u)];
      }
      return last;
    }, // 화면 단위
    color(h) {
      if (h !== bgNow) {
        bgNow = h;
        (pjOn ? area : el).style.background = h;
        if (!el.hidden) paint();
      }
      if (!logoEl.hidden) logoEl.hidden = true;
    }, // 같은 값이면 DOM 을 건드리지 않음 · 캔버스 배경도 다시 칠함   // 색을 바꾸면 로고는 사라짐
    setupObject() {
      el.dataset.objects = 'on';
    },
    measure(t, size) {
      mctx.font = TEXT_FONT(size / fontK().k);
      return mctx.measureText(String(t)).width;
    }, // 크기 = 글자 높이 → 글꼴 크기 = 크기 / k
    setFont(dataUrl) {
      // .ttf 를 읽어 글꼴로 등록 (다 읽으면 끝)
      const fam = 'jbFont' + ++fontN;
      return jbDataBuf(dataUrl)
        .then(b => new FontFace(fam, b).load())
        .then(f => {
          document.fonts.add(f);
          userFont = fam;
        });
    },
    loadImage(src) {
      return new Promise((res, rej) => {
        const im = new Image();
        im.onload = () => res({ img: im, w: im.naturalWidth, h: im.naturalHeight });
        im.onerror = () => rej(new Error('image'));
        im.src = src;
      });
    },
    draw(list, inFrame) {
      // 바뀐 것은 바로 그림 — 다음 프레임까지 기다리지 않음 (키 입력 → 화면 지연 1 프레임 줄임)
      objs = list;
      if (list.length && !logoEl.hidden) logoEl.hidden = true; // 이미 숨겼으면 매 프레임 건드리지 않음
      if (inFrame) return;
      const ft = frameT();
      if (paintedT === ft) {
        if (!rq) rq = requestAnimationFrame(frame);
        return;
      } // 이 프레임에 이미 그렸으면 다음 프레임에 (한 프레임에 한 번만)
      if (rq && rqT !== ft) return; // 이번 프레임 그리기가 아직 남아 있음
      paint();
    },
    pageView() {
      return pjOn
        ? [
            el.scrollLeft / Math.max(1, el.clientWidth),
            el.scrollTop / Math.max(1, el.clientHeight),
            Math.round(el.scrollLeft),
            Math.round(el.scrollTop),
          ]
        : [0, 0, 0, 0];
    }, // (0.10.0a) viewing (처음 0, 0 · 한 화면 = 1) · pcd (페이지 px)
    page(P, click, src) {
      // (0.10.0a) PageJaw — 위에서 아래로 쌓는 진짜 HTML 요소 (글 고르기 · 복사 · 브라우저 스크롤) · 게임 화면 = addCanvas 칸
      if (!pjOn) {
        pjOn = true;
        el.classList.add('pj');
        logoEl.hidden = true;
        sizeEl.hidden = true;
        pjRoot = document.createElement('div');
        pjRoot.className = 'pj-page';
        pjCol = document.createElement('div');
        pjCol.className = 'pj-col';
        pjRoot.appendChild(pjCol);
        el.appendChild(pjRoot);
        el.addEventListener('scroll', pjScroll, { passive: true });
        area.style.display = 'none';
        area.style.background = bgNow || '#000';
      }
      el.style.background = P.bg;
      pjRoot.style.color = P.fg;
      if (P.title) document.title = P.title;
      const keep = new Set();
      let hasCv = false;
      P.items.forEach((it, i) => {
        const key = it.id || '#' + i;
        keep.add(key);
        let e = pjEls.get(key);
        if (!e || +e.dataset.kind !== it.k) {
          if (e && e.contains(area)) pjAreaHome();
          if (e) e.remove();
          e = document.createElement(['h1', 'p', 'img', 'a', 'button', 'div', 'div'][it.k]);
          e.dataset.kind = it.k;
          e.className = 'pj-' + ['title', 'text', 'img', 'link', 'btn', 'space', 'cv'][it.k];
          if (it.k === 3) {
            e.target = '_blank';
            e.rel = 'noopener';
          }
          if (it.k === 4) {
            e.type = 'button';
            e.onclick = () => click(e.dataset.id);
          }
          if (it.k === 2) e.alt = '';
          pjEls.set(key, e);
        }
        e.dataset.id = it.id;
        if (it.k === 0 || it.k === 1) {
          e.textContent = it.text;
          e.style.color = it.color || '';
        } else if (it.k === 2) {
          const u = /^(https?:|data:|blob:)/i.test(it.url) ? it.url : src(it.url);
          if (e.getAttribute('src') !== u) e.src = u;
          e.style.width = it.w > 0 ? it.w + 'px' : '';
        } else if (it.k === 3) {
          e.textContent = it.text;
          e.href = it.url;
          e.style.color = it.color || '#0969da';
        } else if (it.k === 4) {
          e.textContent = it.text;
          e.style.background = it.color || '#2f81f7';
        } else if (it.k === 5) e.style.height = it.h + 'px';
        else if (it.k === 6) {
          hasCv = true;
          e.style.width = it.w + 'px';
          e.style.aspectRatio = it.w + ' / ' + it.h;
          if (area.parentNode !== e) {
            e.appendChild(area);
          }
          area.style.display = '';
          geo = null;
        }
        pjCol.appendChild(e);
      });
      for (const [k, e] of pjEls)
        if (!keep.has(k)) {
          if (e.contains(area)) pjAreaHome();
          e.remove();
          pjEls.delete(k);
        }
      if (!hasCv) area.style.display = 'none';
      fitCanvas();
      if (P.scrollSeq !== pjLast) {
        pjLast = P.scrollSeq;
        const t = pjEls.get(P.scrollId);
        if (t) t.scrollIntoView({ behavior: 'smooth', block: 'start' });
      }
    },
    setTicker(fn) {
      ticker = fn;
      if (!rq) {
        tickLast = performance.now();
        rq = requestAnimationFrame(frame);
      }
    },
    reset() {
      for (const x of INB.values()) x.el.remove();
      INB.clear();
      pjOff();
      /*DEV-START*/ if (typeof JBEXT !== 'undefined') JBEXT.kept = [];
      /*DEV-END*/ userFont = '';
      killTicker();
      showCol = false;
      pDown.fill(0);
      tapF.fill(-9);
      mx = 0;
      my = 0;
      mIn = false;
      sizeEl.hidden = false;
      el.hidden = true;
      el.style.background = '#000';
      bgNow = '#000';
      logoEl.hidden = false;
      geo = null;
      delete el.dataset.objects;
      last = [0, 0];
      objs = [];
      const c = C2();
      c.setTransform(1, 0, 0, 1, 0, 0);
      c.fillStyle = '#000';
      c.fillRect(0, 0, cv.width, cv.height);
    },
  };
})();
/*DISUI-END*/
$('#disx').onclick = () => {
  disUI.close();
  if (ctl) {
    ctl.stop = true;
  }
  sndStopAll();
}; // 화면을 닫으면 소리도 끔

function setRunning(r) {
  running = r;
  $('#run').disabled = r;
  $('#dbgrun').disabled = r;
  $('#stop').disabled = !r;
  if (!r && dbgUI.resume) dbgUI.resume('run');
  if (!r) {
    dbgUI.cur = null;
    $('#dbgbar').hidden = true;
  }
}
