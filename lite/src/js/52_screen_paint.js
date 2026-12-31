  function paint() {
    {
      const ft = frameT();
      if (ft !== paintedT) {
        paintedT = ft;
        paintN = 0;
      }
    }
    linkHits = [];
    JBMEM.frame(); // 램 한도: 프레임 번호 · 넘쳤으면 오래 안 쓴 것부터 비움
    const g = geom(),
      u = g.u,
      c = C2(),
      w = g.w / u,
      h = g.h / u,
      d = RES() * u,
      k = objs.cam; // 화면 단위: w · h = 화면 단위 크기 · d = 화면 단위 1 의 실제 픽셀
    const CX = (g.ox + g.w / 2) * RES(),
      CY = (g.oy + g.h / 2) * RES(); // 화면 가운데 (캔버스 픽셀) — 캔버스가 패딩까지 덮으므로 영역만큼 옮김
    c.setTransform(1, 0, 0, 1, 0, 0);
    c.globalAlpha = 1;
    c.fillStyle = bgNow || '#000';
    c.fillRect(0, 0, cv.width, cv.height); // 불투명 캔버스: 배경색으로 칠함
    {
      const z = k ? k.z : 1;
      c.setTransform(d * z, 0, 0, -d * z, CX - (k ? k.x : 0) * z * d, CY + (k ? k.y : 0) * z * d);
    } // (0,0) = 화면 가운데 · 카메라가 있으면 그 위치 · 배율
    // 성능 우선: 화면 밖 오브젝트는 건너뜀 · 색 · 투명도는 바뀔 때만 설정
    let curA = -1,
      curF = null;
    const setA = a => {
      if (a !== curA) {
        curA = a;
        c.globalAlpha = a;
      }
    };
    const setF = f => {
      if (f !== curF) {
        curF = f;
        c.fillStyle = f;
      }
    };
    let vx = 0,
      vy = 0,
      vw = Infinity,
      vh = Infinity; // 지금 그리는 좌표계에서 보이는 범위 (가운데 · 반폭 · 반높이)
    const view = ui => {
      const z = ui || !k ? 1 : k.z;
      vx = ui || !k ? 0 : k.x;
      vy = ui || !k ? 0 : k.y; // 패딩까지 보이는 범위
      vw = Math.max(g.ox + g.w / 2, g.EW - g.ox - g.w / 2) / u / z;
      vh = Math.max(g.oy + g.h / 2, g.EH - g.oy - g.h / 2) / u / z;
    };
    // SteamFunk 2D 기체: 칸 하나 = 화소 하나인 그림 (투명도 = 1 − e^(−밀도 × 짙기) · 색 = 기본색 ↔ 뜨거운 색 (온도)) 을 상자 크기로 늘려 (부드럽게) 그림 — 실행기 render.c 의 gasDraw2
    const gasDraw2 = (o, al) => {
      const g = o.gas,
        W = g.nx,
        H = g.ny;
      if (!g.cv2 || g.cv2.width !== W || g.cv2.height !== H) {
        g.cv2 = document.createElement('canvas');
        g.cv2.width = W;
        g.cv2.height = H;
        g.img2 = g.cv2.getContext('2d').createImageData(W, H);
        g.dirty = 1;
      }
      if (g.dirty) {
        const c0 = hexRgb(g.color),
          c1 = g.hasHot ? hexRgb(g.hot) : c0,
          px = g.img2.data,
          D = g.d,
          T = g.T,
          op = g.opac,
          hot = g.hasHot;
        for (let i = 0, q = 0; i < W * H; i++, q += 4) {
          // 줄 0 = 아래 (화면 변환이 y 를 뒤집으므로 그대로 놓으면 바로 섬)
          const d = D[i],
            t = T[i],
            h = hot ? Math.min(1, t * 1.2) : 0;
          let a = d > 0 ? 1 - Math.exp(-d * op) : 0;
          if (hot && t > 0.05) a = Math.min(1, a + 0.35 * Math.min(1, t)); // 뜨거운 곳은 연기가 옅어도 보임 (불꽃)
          px[q] = c0[0] + (c1[0] - c0[0]) * h;
          px[q + 1] = c0[1] + (c1[1] - c0[1]) * h;
          px[q + 2] = c0[2] + (c1[2] - c0[2]) * h;
          px[q + 3] = (a > 1 ? 1 : a) * 255 + 0.5;
        }
        g.cv2.getContext('2d').putImageData(g.img2, 0, 0);
        g.dirty = 0;
      }
      setA(al);
      const sm = c.imageSmoothingEnabled;
      c.imageSmoothingEnabled = true;
      c.drawImage(g.cv2, g.lo[0], g.lo[1], W * g.cs, H * g.cs);
      c.imageSmoothingEnabled = sm;
    };
    const tblDraw = (o, px, py, sw, sh, rot, al) => {
      // 표: 칸 바탕 → 강조 칸 → 선 → 칸 글 (위 = 1 행)
      const t = o.tbl,
        gx = t.gx,
        gy = t.gy,
        R = t.rx && t.rx.length === gx ? t.rx : null,
        sum = R ? R.reduce((a, b) => a + b, 0) : gx,
        cx = [-sw / 2];
      for (let i = 0; i < gx; i++) cx.push(cx[i] + (sw * (R ? R[i] : 1)) / sum);
      const ch = sh / gy,
        top = sh / 2,
        isH = (i, j) => (t.hx || t.hy) && (!t.hx || t.hx === i + 1) && (!t.hy || t.hy === j + 1);
      c.save();
      c.translate(px, py);
      if (rot) c.rotate(rot);
      c.globalAlpha = al;
      c.fillStyle = o.color;
      c.fillRect(-sw / 2, -sh / 2, sw, sh);
      c.fillStyle = t.hcol;
      for (let j = 0; j < gy; j++)
        for (let i = 0; i < gx; i++) if (isH(i, j)) c.fillRect(cx[i], top - ch * (j + 1), cx[i + 1] - cx[i], ch);
      if (t.line > 0) {
        const lw = t.line;
        c.fillStyle = t.gcol;
        for (let i = 0; i <= gx; i++) c.fillRect(cx[i] - lw / 2, -sh / 2 - lw / 2, lw, sh + lw);
        for (let j = 0; j <= gy; j++) c.fillRect(-sw / 2 - lw / 2, top - ch * j - lw / 2, sw + lw, lw);
      }
      const sc = o.ui ? d : d * (k ? k.z : 1);
      for (let j = 0; j < gy; j++)
        for (let i = 0; i < gx; i++) {
          const s = t.txt[j * gx + i];
          if (!s) continue;
          const rgb = hexRgb(isH(i, j) ? t.hcol : o.color),
            tc = (0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2]) / 255 > 0.55 ? '#1b1b1b' : '#ffffff';
          const w = cx[i + 1] - cx[i],
            room = (w - t.line) * 0.92;
          let sz = Math.min(ch * 0.5, w * 0.8);
          if (sz <= 0) continue;
          const key = '__t' + (j * gx + i),
            q = o[key] || (o[key] = {});
          q.text = s;
          q.size = sz;
          q.color = tc;
          q.outline = 0;
          q.mono = 1;
          let ti = textImg(q, sc);
          if (!ti) continue;
          if (ti.w > room && room > 0) {
            q.size = (sz * room) / ti.w;
            ti = textImg(q, sc);
            if (!ti) continue;
          }
          c.drawImage(ti.cv, (cx[i] + cx[i + 1]) / 2 - ti.w / 2, top - ch * (j + 0.5) - ti.h / 2, ti.w, ti.h);
        }
      c.restore();
      curF = null;
      curA = -1;
    };
    const drawO = o => {
      // 위치 = 오브젝트 가운데, (0,0) = 화면 가운데
      if (o.gas) {
        if (o.gas.dim === 2 && o.kind === 'none' && o.alpha !== 0) gasDraw2(o, o.alpha == null ? 1 : o.alpha / 255);
        return;
      } // SteamFunk 2D 기체
      if (o.kind === 'none' || o.kind === 'm3d' || o.kind === 'f3d' || o.alpha === 0) return; // 콜라이더만 있는 오브젝트 · 안 보임
      let px = o.pos.d[0],
        py = o.pos.d[1];
      const sw = Math.abs(o.scale.d[0]),
        sh = Math.abs(o.scale.d[1]);
      if (o.nud) {
        px += (o.nud[0] * sw) / 2;
        py += (o.nud[1] * (o.kind === 'text' ? sh * (1 + 1.2 * (String(o.text).split('\n').length - 1)) : sh)) / 2;
      } // dis.setTextNudge · setObjNudge: 위치가 끝이면 가운데는 옆으로
      {
        let ex = sw / 2,
          ey =
            (o.kind === 'text' ? (Math.abs(o.size) || sh) * (1 + 1.2 * (String(o.text).split('\n').length - 1)) : sh) /
            2; // 화면 밖이면 그리지 않음
        if (o.kind === 'text') {
          ex += Math.abs(o.size) * 0.4;
          ey += Math.abs(o.size) * 0.4;
        }
        if (o.angle || o.kind === 'poly') {
          const r = Math.hypot(ex, ey);
          ex = r;
          ey = r;
        }
        if (Math.abs(px - vx) - ex > vw || Math.abs(py - vy) - ey > vh) return;
      }
      const al = o.alpha == null ? 1 : o.alpha / 255; // setObjAlpha
      const rot = o.angle ? o.angle * D2R : 0; // dis.rotateObj (시계 반대 방향 +)
      const ov = o.ov && o.ov.a > 0 ? o.ov : null,
        oa = ov ? (al * ov.a) / 255 : 0; // dis.setObjOverlay: 같은 모양 위에 그 색을 한 번 더 (투명도 = 오브젝트 투명도 × 오버레이 투명도)
      if (o.glow && o.glow.s > 0) glowO(o, px, py, sw, sh, rot, al); // dis.setGlow: 모양 둘레의 빛 번짐 (본체보다 먼저 = 아래에)
      const soft = o.soft && o.soft.dim === 2 && (!o.soft.idle || o.soft.shaped) && o.kind !== 'text'; // wakppuBall 말랑함 (움직이는 동안만)
      if (o.tbl && o.kind === 'rect') {
        tblDraw(o, px, py, sw, sh, rot, al);
        return;
      } // 표
      if (!rot && !soft && o.kind === 'rect' && !(o.texture && o.texture.ref)) {
        setA(al);
        setF(o.color);
        c.fillRect(px - sw / 2, py - sh / 2, sw, sh);
        if (ov) {
          setA(oa);
          setF(ov.color);
          c.fillRect(px - sw / 2, py - sh / 2, sw, sh);
        }
        return;
      } // 가장 흔한 경우: 바로 (색 · 투명도는 바뀔 때만 설정)
      setA(al);
      if (o.kind === 'text') {
        const tc = textImg(o, o.ui ? d : d * (k ? k.z : 1));
        if (!tc) return;
        let tv = null;
        if (ov) {
          const o2 = o.__ov || (o.__ov = {});
          o2.text = o.text;
          o2.size = o.size;
          o2.color = ov.color;
          o2.outline = o.outline;
          o2.mono = 1;
          tv = textImg(o2, o.ui ? d : d * (k ? k.z : 1));
        } // 오버레이 색으로 그린 같은 글자
        if (tc.links)
          linkHits.push({
            m: c.getTransform(),
            x: rot ? -tc.w / 2 : px - tc.w / 2,
            y: rot ? tc.h / 2 : py + tc.h / 2,
            s: tc.cv.width / tc.w,
            links: tc.links,
            rot,
            px,
            py,
          }); // 링크 [[…]]: 누를 자리
        if (!rot) {
          c.drawImage(tc.cv, px - tc.w / 2, py - tc.h / 2, tc.w, tc.h);
          if (tv) {
            setA(oa);
            c.drawImage(tv.cv, px - tv.w / 2, py - tv.h / 2, tv.w, tv.h);
          }
          return;
        } // 돌리지 않은 글자: 변환 없이 바로
        c.save();
        c.translate(px, py);
        c.rotate(rot);
        c.drawImage(tc.cv, -tc.w / 2, -tc.h / 2, tc.w, tc.h);
        if (tv) {
          c.globalAlpha = oa;
          c.drawImage(tv.cv, -tv.w / 2, -tv.h / 2, tv.w, tv.h);
        }
        c.restore();
        curF = null;
        curA = -1;
        return;
      }
      if (rot) {
        c.save();
        c.translate(px, py);
        c.rotate(rot);
        c.translate(-px, -py);
      }
      if (o.texture && o.texture.ref) {
        const R = o.texture.ref;
        if (!R.img && R.again) R.again(); // 램 한도로 비운 그림: 다시 읽음 (읽히면 나타남)
        if (R.img) {
          if (R.mem) R.mem.t = JBMEM.n;
          texDraw(c, o, sw, sh);
          if (ov) {
            c.globalAlpha = oa;
            texDraw(c, o, sw, sh, ov.color);
          }
        }
      } else
        for (let pv = 0; pv < (ov ? 2 : 1); pv++) {
          if (pv) {
            setA(oa);
            setF(ov.color);
          } else setF(o.color);
          if (soft) softFill(c, o, px, py, sw, sh);
          else if (o.kind === 'circle') {
            c.beginPath();
            c.ellipse(px, py, sw / 2, sh / 2, 0, 0, Math.PI * 2);
            c.fill();
          } else if (o.kind === 'poly') {
            // 꼭짓점 (Scale 이 바뀌면 그 비율로)
            const fx = o.scale.d[0] / o.pbase[0],
              fy = o.scale.d[1] / o.pbase[1];
            c.beginPath();
            o.pts.forEach((q, i) => {
              const x = px + q[0] * fx,
                y = py + q[1] * fy;
              if (i) c.lineTo(x, y);
              else c.moveTo(x, y);
            });
            c.closePath();
            c.fill();
          } else c.fillRect(px - sw / 2, py - sh / 2, sw, sh);
        }
      if (rot) c.restore();
      if (rot || (o.texture && o.texture.ref)) {
        curF = null;
        curA = -1;
      } // save · restore 뒤에는 다시 설정
    };
    // dis.setGlow: 모양을 멀리 옮겨 그리고 그림자만 제자리에 (그림자 흐림 = 빛 번짐) — 세기 s = 완전히 투명해질 때까지의 거리 (흐림 σ ≈ s / 3) · 두 번 겹쳐 진하게
    const glowO = (o, px, py, sw, sh, rot, al) => {
      const sc = o.ui ? d : d * (k ? k.z : 1),
        T = 200000 / sc,
        B = Math.min(600, (o.glow.s * sc * 2) / 3);
      c.save();
      c.globalAlpha = al;
      c.shadowColor = o.glow.color;
      c.shadowBlur = B;
      c.shadowOffsetX = -T * sc;
      c.shadowOffsetY = 0;
      c.fillStyle = '#ffffff';
      c.translate(T, 0);
      if (rot) {
        c.translate(px, py);
        c.rotate(rot);
        c.translate(-px, -py);
      }
      for (let gp = 0; gp < 2; gp++) {
        if (o.kind === 'text') {
          const tc = textImg(o, sc);
          if (tc) c.drawImage(tc.cv, px - tc.w / 2, py - tc.h / 2, tc.w, tc.h);
        } else if (o.texture && o.texture.ref) {
          if (o.texture.ref.img) texDraw(c, o, sw, sh);
        } else if (o.kind === 'circle') {
          c.beginPath();
          c.ellipse(px, py, sw / 2, sh / 2, 0, 0, Math.PI * 2);
          c.fill();
        } else if (o.kind === 'poly') {
          const fx = o.scale.d[0] / o.pbase[0],
            fy = o.scale.d[1] / o.pbase[1];
          c.beginPath();
          o.pts.forEach((q, i) => {
            const x = px + q[0] * fx,
              y = py + q[1] * fy;
            if (i) c.lineTo(x, y);
            else c.moveTo(x, y);
          });
          c.closePath();
          c.fill();
        } else c.fillRect(px - sw / 2, py - sh / 2, sw, sh);
      }
      c.restore();
      curF = null;
      curA = -1;
    };
    view(false);
    if (objs.c3) {
      render3d(c, objs, CX, CY, g.h * RES(), d);
      curF = null;
      curA = -1;
    } // obJector: 3D 장면 (2D 는 모두 UI 라 그 위에)
    /*DEV-START*/ // 사용자 라이브러리의 그리기 층 (draw) — 실행기(EXE) 의 render.c (xdraw · xpaint · rd_paint) 와 같은 모양 · 같은 순서
    //   놓이는 곳 (it.lw): 0 = 자체 (오브젝트 위 · UI 아래) · 1 = 오브젝트 (레이어 it.ln 이하인 오브젝트 위) · 2 = UI (화면에 고정 · UI 오브젝트 위)
    const xdraw = (it, sc) => {
      c.globalAlpha = 1;
      c.fillStyle = it.color;
      if (it.k === 1) c.fillRect(it.x - Math.abs(it.w) / 2, it.y - Math.abs(it.h) / 2, Math.abs(it.w), Math.abs(it.h));
      else if (it.k === 2) {
        c.beginPath();
        c.ellipse(it.x, it.y, Math.abs(it.w) / 2, Math.abs(it.h) / 2, 0, 0, Math.PI * 2);
        c.fill();
      } else if (it.k === 3) {
        const dx = it.x2 - it.x,
          dy = it.y2 - it.y,
          L = Math.hypot(dx, dy),
          hw = Math.abs(it.w) / 2;
        if (L > 0 && hw > 0) {
          const nx = (-dy / L) * hw,
            ny = (dx / L) * hw;
          c.beginPath();
          c.moveTo(it.x + nx, it.y + ny);
          c.lineTo(it.x2 + nx, it.y2 + ny);
          c.lineTo(it.x2 - nx, it.y2 - ny);
          c.lineTo(it.x - nx, it.y - ny);
          c.closePath();
          c.fill();
        }
      } else if (it.k === 4 && it.text) {
        const tc = textImg(it, sc);
        if (tc) c.drawImage(tc.cv, it.x - tc.w / 2, it.y - tc.h / 2, tc.w, tc.h);
      }
      curF = null;
      curA = -1;
    };
    const xl = typeof JBEXT !== 'undefined' ? JBEXT.layers() : [],
      xw = [[], [], []];
    for (const lay of xl) for (const it of lay) xw[it.lw || 0].push(it);
    const xo = xw[1]
      .map((it, i) => [it, i])
      .sort((a, b) => a[0].ln - b[0].ln || a[1] - b[1])
      .map(a => a[0]);
    let xi = 0;
    const xsc = d * (k ? k.z : 1); /*DEV-END*/
    for (const o of objs)
      if (!o.ui) {
        /*DEV-START*/ while (xi < xo.length && xo[xi].ln < (o.layer || 0)) xdraw(xo[xi++], xsc); /*DEV-END*/
        drawO(o);
      }
    /*DEV-START*/ while (xi < xo.length) xdraw(xo[xi++], xsc);
    for (const it of xw[0]) xdraw(it, xsc); /*DEV-END*/
    if (objs.fog && !objs.c3) {
      for (const q of objs.fog)
        if (q.dim === 2)
          fogPuff(c, q, q.p[0], q.p[1], q.r0 * (0.6 + (0.8 * q.age) / q.life), fogFade(q) * q.a, q.k * 2.399963);
      curF = null;
      curA = -1;
    } // 점 안개 (2D): 오브젝트 위 · UI 아래
    if (objs.some(o => o.ui) /*DEV-START*/ || xw[2].length /*DEV-END*/) {
      // can.setUi: 카메라에 고정 — 위치 = 화면 좌표 (배율 1) · 맨 위
      c.setTransform(d, 0, 0, -d, CX, CY);
      view(true);
      for (const o of objs) if (o.ui) drawO(o);
      /*DEV-START*/ for (const it of xw[2]) xdraw(it, d); /*DEV-END*/
      inbPlace(CX, CY, d);
      {
        const z = k ? k.z : 1;
        c.setTransform(d * z, 0, 0, -d * z, CX - (k ? k.x : 0) * z * d, CY + (k ? k.y : 0) * z * d);
      }
    }
    c.globalAlpha = 1;
    if (showCol) {
      // 콜라이더 테두리
      c.save();
      c.strokeStyle = '#4de2b4';
      c.lineWidth = 1.5;
      c.setLineDash([5, 4]);
      const oRect = (o, b) => {
        // 돌아간 오브젝트면 테두리도 (간격째) 돎
        const w = Math.abs(b.size[0]),
          h = Math.abs(b.size[1]);
        if (!o.angle) {
          c.strokeRect(o.pos.d[0] + b.off[0] - w / 2, o.pos.d[1] + b.off[1] - h / 2, w, h);
          return;
        }
        c.save();
        c.translate(o.pos.d[0], o.pos.d[1]);
        c.rotate(o.angle * D2R);
        c.strokeRect(b.off[0] - w / 2, b.off[1] - h / 2, w, h);
        c.restore();
      };
      for (const o of objs) if (o.col && !o.ui) oRect(o, o.col);
      for (const o of objs)
        if (o.trig && !o.ui) {
          // 트리거: 노란 점선 (닿아 있으면 진하게)
          c.strokeStyle = o.isTrig ? '#ffd166' : 'rgba(255,209,102,.6)';
          c.lineWidth = o.isTrig ? 2.5 : 1.5;
          oRect(o, o.trig);
        }
      c.restore();
    }
    JBMEM.end();
  }
  // 글자 이미지 캐시: 글자를 매 프레임 fillText 하지 않고, 바뀔 때만 작은 캔버스에 그려 두고 drawImage (모바일에서 글자가 가장 무거움)
  function textImg(o, s) {
    // s: 화면 단위 1 의 실제 픽셀 (배율 포함)
    const sz = Math.abs(o.size) || 0;
    if (!sz || !s) return null;
    const key =
      o.text + '\u0001' + sz + '\u0001' + o.color + '\u0001' + (o.outline ? 1 : 0) + '\u0001' + userFont + '\u0001' + s;
    let t = o.__ti;
    if (t && t.key === key) {
      if (t.m) t.m.t = JBMEM.n;
      return t;
    }
    if (!t) t = o.__ti = { cv: document.createElement('canvas'), key: '' };
    // 크기 = 실제 글자 높이: 글자 높이 hp 픽셀 · 글꼴 크기 px = hp / k · 줄 간격 = 글자 높이 × 1.2
    const fk = fontK(),
      ls = String(o.text).split('\n'),
      hp = sz * s,
      px = hp / fk.k,
      lh = hp * 1.2,
      ol = o.outline ? Math.max(2, sz / 8) * s : 0,
      n = ls.length;
    const bl = (hp * (fk.asc - fk.desc)) / 2; // 줄 가운데 → 기준선 (기준 글자 H · 가 ~ g · y 의 가운데가 줄 가운데에 오게)
    const x = t.cv.getContext('2d');
    x.font = TEXT_FONT(px);
    x.textAlign = 'center';
    x.textBaseline = 'alphabetic';
    // 글자 실제 모양으로 크기를 잼 (글꼴에 따라 기준보다 위 · 아래로 넘침) — 가운데가 그대로 맞게 위아래 · 좌우 같은 여유
    let hw = 1,
      ext = hp / 2;
    const lsP = ls.map(linkPlain); // 링크 [[…]] 는 보이는 글자 (주소) 로 잼
    for (const l of lsP) {
      const m = x.measureText(l);
      hw = Math.max(hw, m.width / 2, m.actualBoundingBoxLeft || 0, m.actualBoundingBoxRight || 0);
      ext = Math.max(ext, (m.actualBoundingBoxAscent || 0) - bl, (m.actualBoundingBoxDescent || 0) + bl);
    }
    const padY = ext + ol + 2,
      W = Math.max(1, Math.ceil(hw * 2 + ol * 2 + 4)),
      H = Math.max(1, Math.ceil(lh * (n - 1) + padY * 2));
    if (W * H > 16e6) return null; // 너무 큰 글자는 그리지 않음
    t.cv.width = W;
    t.cv.height = H;
    x.setTransform(1, 0, 0, -1, 0, H); // 위아래를 뒤집어 저장 → 화면(위쪽 +)에 그대로 drawImage 하면 바로 섬 (save · restore 없이)
    x.font = TEXT_FONT(px);
    x.textAlign = 'center';
    x.textBaseline = 'alphabetic';
    const y0 = H / 2 - ((n - 1) * lh) / 2 + bl; // 첫 줄 기준선
    t.links = null;
    const sgs = ls.map(linkSegs);
    if (ol) {
      x.lineJoin = 'round';
      x.lineWidth = ol;
      x.strokeStyle = lum(o.color) > 0.55 ? '#000' : '#fff';
      ls.forEach((l, i) => {
        if (!sgs[i]) {
          x.strokeText(l, W / 2, y0 + i * lh);
          return;
        }
        x.textAlign = 'left';
        let cx = W / 2 - x.measureText(lsP[i]).width / 2;
        for (const g of sgs[i]) {
          x.strokeText(g.t, cx, y0 + i * lh);
          cx += x.measureText(g.t).width;
        }
        x.textAlign = 'center';
      });
    }
    x.fillStyle = o.color;
    ls.forEach((l, i) => {
      if (!sgs[i]) {
        x.fillText(l, W / 2, y0 + i * lh);
        return;
      }
      // 링크가 든 줄: 조각마다 그 색 · 링크는 밑줄 · 누를 자리 (글자 그림 픽셀 · 위에서 아래) 를 기억 (paint 가 화면 자리로 바꿔 둠)
      x.textAlign = 'left';
      let cx = W / 2 - x.measureText(lsP[i]).width / 2;
      const y = y0 + i * lh;
      for (const g of sgs[i]) {
        const gw = x.measureText(g.t).width;
        x.fillStyle = g.col && !o.mono ? g.col : o.color;
        x.fillText(g.t, cx, y);
        if (g.col) {
          x.fillRect(cx, y + hp * 0.1, gw, Math.max(1, hp * 0.07));
          if (g.url)
            (t.links || (t.links = [])).push({ x0: cx, x1: cx + gw, y0: y - hp * 1.0, y1: y + hp * 0.3, url: g.url });
        }
        cx += gw;
      }
      x.textAlign = 'center';
      x.fillStyle = o.color;
    });
    t.key = key;
    t.w = W / s;
    t.h = H / s;
    t.m = JBMEM.own(t.m, W * H * 4, t, freeTxt);
    return t;
  }
  // 램 한도: 글자 그림 · 색을 입힌 그림 · 오버레이 그림을 비움 (다시 그릴 때 다시 만듦)
  const freeTxt = t => {
    t.cv.width = t.cv.height = 1;
    t.key = '';
    t.m = null;
  };
  const freeTint = t => {
    t.cache = null;
    t.cacheKey = null;
    t.cm = null;
  };
  const freeOv = t => {
    t.ovCache = null;
    t.ovKey = null;
    t.om = null;
  };
  // 텍스쳐: 이미지의 [x1, y1]~[x2, y2] 를 오브젝트 크기로 · 원은 원 밖(네 모서리)을 잘라냄 · 색은 곱하기 (#ffffff = 그대로)
  // x2 < x1 이면 좌우, y2 < y1 이면 위아래가 뒤집힘

  // ---- obJector (3D · 0.9.2) 그리기 — 실행기 render.c 의 render3d 와 같은 방식 (투영 · 뒷면 감추기 · 가까운 면 자르기 · 잘게 나눠 깊이 정렬 · 평면 음영)
  //   텍스쳐 삼각형 = 삼각형으로 자르고 (clip) 아핀 변환으로 그림 + 색 · 밝기는 multiply 로 · 누르기용으로 앞면 삼각형을 기억 (pick3d)
  let H3 = [],
    H3d = 1,
    H3cx = 0,
    H3cy = 0;
  function triDist2(p, a, b, c) {
    // 점 p 에서 삼각형 abc 까지 거리의 제곱 (Ericson · 실행기 render.c 와 같음)
    const ab = v3sub(b, a),
      ac = v3sub(c, a),
      ap = v3sub(p, a),
      d1 = v3dot(ab, ap),
      d2 = v3dot(ac, ap);
    let q;
    if (d1 <= 0 && d2 <= 0) q = a;
    else {
      const bp = v3sub(p, b),
        d3 = v3dot(ab, bp),
        d4 = v3dot(ac, bp);
      if (d3 >= 0 && d4 <= d3) q = b;
      else {
        const vc = d1 * d4 - d3 * d2;
        if (vc <= 0 && d1 >= 0 && d3 <= 0) {
          const v = d1 / (d1 - d3);
          q = a.map((x, i) => x + v * ab[i]);
        } else {
          const cp = v3sub(p, c),
            d5 = v3dot(ab, cp),
            d6 = v3dot(ac, cp);
          if (d6 >= 0 && d5 <= d6) q = c;
          else {
            const vb = d5 * d2 - d1 * d6;
            if (vb <= 0 && d2 >= 0 && d6 <= 0) {
              const w = d2 / (d2 - d6);
              q = a.map((x, i) => x + w * ac[i]);
            } else {
              const va = d3 * d6 - d5 * d4;
              if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
                const w = (d4 - d3) / (d4 - d3 + (d5 - d6));
                q = b.map((x, i) => x + w * (c[i] - x));
              } else {
                const den = 1 / (va + vb + vc),
                  v = vb * den,
                  w = vc * den;
                q = a.map((x, i) => x + ab[i] * v + ac[i] * w);
              }
            }
          }
        }
      }
    }
    const d = v3sub(p, q);
    return v3dot(d, d);
  }
