  function hdrOf(h, name) {
    // peer.c 의 headerOf 와 같게: 대소문자 무시 · 여러 줄은 ", " (Cookie 는 "; ")
    const n = name.toLowerCase(),
      out = [];
    for (const ln of h.split('\n')) {
      const i = ln.indexOf(':');
      if (i === name.length && ln.slice(0, i).toLowerCase() === n)
        out.push(ln.slice(i + 1).replace(/^[ \t]+|[\r \t]+$/g, ''));
    }
    return out.join(n === 'cookie' ? '; ' : ', ');
  }
  function cookieOf(h, name) {
    for (const p of hdrOf(h, 'cookie').split(';')) {
      const q = p.replace(/^ +/, '');
      if (q.length > name.length && q[name.length] === '=' && q.startsWith(name))
        return q.slice(name.length + 1).replace(/ +$/, '');
    }
    return '';
  }
  function peerVal(v, info, c) {
    // 받은 값 → 받는 변수의 형식
    const ty = info.ty;
    if (isRec(ty)) {
      const r = recFrom(v, ty);
      if (r === null)
        throw rt(
          `답 ${jbJson(v)} 은(는) ${ty} 이(가) 아니라 변수 '${c.asName}' 에 넣을 수 없습니다 (필드 이름과 형식이 맞아야 함)`,
          c,
        );
      return r;
    } // (0.10.1)
    if (ty === 'compound') return typeof v === 'object' ? v : { items: [v], comp: true };
    if (ty === 'list') {
      if (typeof v !== 'object') return { items: [v] };
      if (v.items.some(x => typeof x === 'object'))
        throw rt(`답 ${jbJson(v)} 은(는) 안에 목록이 있어 list 변수에 넣을 수 없습니다 — compound 를 쓰십시오`, c);
      return { items: v.items.slice() };
    }
    if (ty === 'string') {
      if (typeof v !== 'string')
        throw rt(`답 ${jbJson(v)} 은(는) 문자열이 아니라 string 변수 '${c.asName}' 에 넣을 수 없습니다`, c);
      return v;
    }
    if (typeof v !== 'number')
      throw rt(
        `답 ${typeof v === 'string' ? JSON.stringify(v) : jbJson(v)} 은(는) 숫자가 아니라 ${ty} 변수 '${c.asName}' 에 넣을 수 없습니다`,
        c,
      );
    return ty === 'int' ? Math.trunc(v) | 0 : ty === 'bit' ? (v !== 0 ? 1 : 0) : v;
  }
  async function sleep(ms, tk, env) {
    let end = performance.now() + Math.max(0, ms | 0),
      last = performance.now();
    let waited = false; // 0 이하여도 최소 한 번은 setTimeout 으로 브라우저에 양보 (정지 버튼 · 화면이 계속 동작)
    for (;;) {
      if (halted) throw halted;
      if (ctl.stop) throw STOP;
      {
        const dk = tkDeadOf(tk);
        if (dk) throw dk;
      }
      {
        const now = performance.now();
        if (frozenEnv(tk, env)) end += now - last;
        last = now;
      } // 팝업 장면이 열려 멈춘 동안은 남은 시간이 줄지 않음
      const rem = end - performance.now();
      if (rem <= 0 && waited) break;
      await new Promise(r => setTimeout(r, Math.max(0, Math.min(rem, 50))));
      waited = true;
    }
    ctl.last = performance.now(); // 실제로 기다린 뒤에만 갱신
  }
  function ev(e, env) {
    switch (e.k) {
      case 'num':
      case 'str':
        return e.v;
      case 'bool':
        return e.v ? 1 : 0;
      case 'id':
        return slotOf(e.info, e.name, env, e).v;
      case 'fnref':
        if (e.fdef.caps && e.fdef.caps.length) return cloMake(e, env); // (0.10.1) 클로저
        return fnRef(e.fdef, e.fmod, e.flib, e.flib || e.fobj || !env ? null : envRoot(env), e.ty, e.fobj); // (0.10.1) 함수 이름 = 함수 값
      case 'dpart': {
        const b = dataBytes(slotOf(e.info, e.name, env, e).v),
          [s, t] = dRange(env, e.args, b.length);
        return { bytes: b.slice(s, t) };
      } // data.이름.getPart(시작, 끝)
      case 'mat': {
        if (e.asList) {
          const it = e.rows[0].map(x => own(ev(x, env)));
          return e.comp ? { items: it, comp: true } : { items: it };
        }
        if (e.dynMat) {
          const it = e.rows[0].map(x => own(ev(x, env)));
          if (it.some(v => typeof v !== 'number')) return { items: it, comp: true };
          return { r: 1, c: it.length, d: it };
        }
        const m = matNew(e.dims[0], e.dims[1]);
        let k = 0;
        for (const row of e.rows) for (const x of row) m.d[k++] = +ev(x, env);
        return m;
      }
      case 'idx': {
        if (e.j === null) {
          // 리스트 항목
          const L = ev(e.base, env);
          if (e.anyBase && !e.strKey && rowMat(L)) {
            const v = L.d[lix(ev(e.i, env), { items: L.d }, e)];
            return e.chk ? dynChk(v, e.chk, e) : v;
          } // 숫자만 든 줄 [1, 2, 3] 도 번호 하나로
          if (e.anyBase && (typeof L !== 'object' || !L.items))
            throw rt(`[번호] 는 리스트 · compound 에만 쓸 수 있습니다 (값: ${kindTxt(L)})`, e);
          if (e.strKey) {
            const k = String(ev(e.i, env)),
              p = keyOf(L, k);
            if (!p) throw rt(`"${k}" 이(가) 없습니다 — compound 에 ["${k}", 값] 짝이 없음`, e);
            return e.chk ? dynChk(p.items[1], e.chk, e) : p.items[1];
          }
          const v = L.items[lix(ev(e.i, env), L, e)];
          return e.chk ? dynChk(v, e.chk, e) : v;
        }
        const m = ev(e.base, env);
        if (e.anyBase && (typeof m !== 'object' || !m.d))
          throw rt(`[행, 열] 은 행렬에만 쓸 수 있습니다 (값: ${kindTxt(m)})`, e);
        return m.d[ix(ev(e.i, env), m.r, '행', e) * m.c + ix(ev(e.j, env), m.c, '열', e)];
      }
      case 'field':
        return ev(e.base, env).items[e.fld]; // (0.10.1) 값.필드
      case 'call': {
        // 수학 함수 · 값을 돌려주는 함수 · 리스트.find
        if (e.recCtor) {
          // (0.10.1) 타입이름(필드 값, …)
          if (e.strKey) {
            const c = ev(e.args[0], env),
              r = recFrom(c, e.recCtor);
            if (r === null)
              throw rt(
                `${e.recCtor}(…) — 이 값으로 ${e.recCtor} 을(를) 만들 수 없습니다 (값: ${kindTxt(c)} · 필드 이름과 형식이 맞는 [이름, 값] 짝이 필요)`,
                e,
              );
            return fnBind(r, env);
          }
          const R = RECS.get(e.recCtor),
            r = recNew(e.recCtor);
          e.args.forEach((a, i) => {
            r.items[i] = dco(ev(a, env), R.f[i].ty, R.f[i].dims, r.items[i]);
          });
          return fnBind(r, env);
        }
        /*DEV-START*/ if (e.extRet) return callFn(e, env); /*DEV-END*/ // 라이브러리 명령어의 돌려주는 값
        if (e.lfind) {
          const L = ev(e.lnode, env),
            x = ev(e.args[0], env);
          return (typeof x === 'object' || L.comp ? L.items.findIndex(y => deepEq(y, x)) : L.items.indexOf(x)) + 1;
        }
        if (e.canKey) return keyOn(ev(e.args[0], env));
        if (e.wakQ) return wakQuery(e, env);
        if (e.flQ) return fluCount(e, env);
        if (e.sfQ) return sfkQuery(e, env);
        if (e.pjQ) {
          const it = pjFind(String(ev(e.args[0], env)));
          if (it && it.clicks > 0) {
            it.clicks--;
            return 1;
          }
          return 0;
        }
        if (e.storeQ) {
          const k = storeCol(String(ev(e.args[0], env)), e);
          if (e.storeQ === 'has') return k.pairs.items.some(p => p.items[0] === String(ev(e.args[1], env))) ? 1 : 0;
          return e.storeQ === 'count' ? k.pairs.items.length : k.items.items.length;
        }
        if (e.hdrQ) {
          const h = String(ev(e.args[0], env)),
            k = String(ev(e.args[1], env));
          return e.hdrQ === 'getHeader' ? hdrOf(h, k) : cookieOf(h, k);
        }
        if (e.peerQ) {
          const P = peers.get(String(ev(e.args[0], env)));
          const q = e.peerQ; // 웹에는 서버가 없음: clients 0 · ping -1 · conns [] · stats = 연결 상태만
          if (q === 'peerOn') return P && P.st === 1 ? 1 : 0;
          if (q === 'peerMsgs') return P ? P.q.length : 0;
          if (q === 'clients') return 0;
          if (q === 'ping') {
            if (!P) return -1;
            if (!P.pingT) {
              P.pingT = setInterval(() => peerPing(P), 2000);
              peerPing(P);
            }
            return P.rtt;
          } // 클라이언트: 서버까지 (처음 물을 때 재기 시작 · 2초마다)
          const C = a => ({ items: a, comp: true });
          if (q === 'conns') return C([]);
          return C([C(['on', P && P.st === 1 ? 1 : 0]), C(['queued', P ? P.q.length : 0])]);
        }
        if (e.fileEx) {
          // 프로젝트 기준 (./ ../ 는 이 파일 기준) · 이번 실행에서 genJson 으로 만든 파일도 · 폴더면 안에 파일이 있을 때
          const path = resolveTaskPath(String(ev(e.args[0], env)), e.file);
          if (!path) return 0;
          if (jsonOut.has(path) || Object.hasOwn(prog.files, path)) return 1;
          const pre = path + '/';
          for (const k of jsonOut.keys()) if (k.startsWith(pre)) return 1;
          for (const k in prog.files) if (k.startsWith(pre)) return 1;
          return 0;
        }
        if (e.strf === 'fromJson') {
          const t = ev(e.args[0], env);
          let v;
          try {
            v = JSON.parse(t);
          } catch (_) {
            throw rt(`fromJson: JSON 이 아닙니다 (${JSON.stringify(String(t).slice(0, 40))})`, e);
          }
          v = jsonToJb(objPairs(v));
          return typeof v === 'object' ? v : { items: [v], comp: true };
        }
        if (e.strf === 'isTmed') {
          const m = TMS.get(String(ev(e.args[0], env)));
          return m && m.fresh ? 1 : 0;
        } // (0.10.2) 전송 받기
        if (e.strf === 'TmCn') {
          const id = String(ev(e.args[0], env)),
            m = TMS.get(id);
          if (e.args.length === 2) {
            const w = e.args[1].v === 'double' ? 'float' : e.args[1].v;
            if (!m) throw rt(`TmCn("${id.slice(0, 70)}"): 아직 온 것이 없습니다 (jaw.isTmed 로 먼저 확인)`, e);
            if (m.ty !== w) throw rt(`TmCn("${id.slice(0, 70)}"): ${m.ty} 로 왔습니다 (${w} 로 받으려 함)`, e);
            m.fresh = false;
            return tmDecode(w, m.msg, e);
          }
          if (!m) return '';
          m.fresh = false;
          return m.msg;
        }
        if (e.strf === 'runId') return runSelf(env); // (0.10.1) 지금 run 의 id
        if (e.strf === 'runState') {
          const id = String(ev(e.args[0], env));
          if (id.includes('.') && e.file && prog.tasks.get(e.file) && !usesDis(prog.tasks.get(e.file)))
            throw rt('runState: "run.오브젝트" 꼴은 Use DisPlayer (또는 obJector) 가 있는 파일에서만 씁니다', e);
          const r = runCtl(id, 3);
          if (r < 0) throw rt(`runState: "${id.slice(0, 70)}" 라는 id 의 run 이 없습니다`, e);
          return r;
        }
        if (e.strf === 'randomToken') {
          const n = Math.trunc(ev(e.args[0], env));
          if (!(n >= 1 && n <= 1024)) throw rt(`randomToken 의 글자 수는 1 ~ 1024 입니다 (받은 값: ${n})`, e);
          return randTok(n);
        }
        if (e.strf) return hget(STRF, e.strf).f(...e.args.map(a => ev(a, env)));
        if (e.fnv) return fnvRun(e, env, true); // (0.10.1) f(3) — 함수 형식 변수
        if (!e.math) return callValue(e, env);
        const xs = e.args.map(a => ev(a, env)),
          v = hget(MATH, e.math).f(...xs);
        if (!Number.isFinite(v))
          throw rt(
            `${e.math}(${xs.map(x => fmtVal(x, 'float')).join(', ')}) 은(는) 계산할 수 없습니다 (범위를 벗어난 값)`,
            e,
          );
        return e.ty === 'int' ? v | 0 : v;
      }
      case 'objprop': {
        const o = objT(e, env);
        if (o.kind === 'text') fitText(o);
        if (WAK_KEYS.has(e.key)) return wakObjVal(o, e.key, e);
        if (o.kind === 'm3d' || o.kind === 'f3d') {
          // jook 몸의 값
          const M = o.kind === 'f3d' ? objects.get(o.m3.owner) : o,
            m = M && M.m3;
          if (/^rot/.test(e.key)) return m ? m.rot[+e.key[3]] : 0;
          if (m && m.btrig && e.key === 'istrig') return m.bisTrig ? 1 : 0;
          if (m && m.btrig && e.key === 'trigid') return m.btrigId || '';
          if (o.kind === 'm3d') {
            if (e.key === 'iscol') return m.body && m.bcolN === boxN ? 1 : 0;
            if (e.key === 'colid') return m.body && m.bcolN === boxN ? m.bcolWith || '' : '';
            if (e.key === 'vel') return { r: 1, c: 2, d: [m.bvel ? m.bvel[0] : 0, m.bvel ? m.bvel[1] : 0] };
          }
        }
        if (e.key === 'istrig') return trigOf(o, e).isTrig;
        if (e.key === 'trigid') return trigOf(o, e).trigId;
        if (e.key === 'anifr') return o.an ? o.an.k + 1 : -1; // 지금 보이는 애니메이션 프레임 (1 부터) · 재생 중이 아니면 -1
        if (e.key === 'iscol') return o.col && o.colN === physN ? 1 : 0; // 콜라이더가 없으면 0 · ""
        if (e.key === 'colid') return (o.col && o.colWith) || '';
        if (e.key === 'zpos') return o.kind === 'm3d' ? o.m3.z : 0;
        if (e.key === 'zscale') return o.kind === 'm3d' ? o.m3.sz : 0;
        if (e.key === 'angle') return o.angle || 0; // 2D 각도 (도 · 반시계 +)
        if (e.key === 'zvel') return o.kind === 'm3d' && o.m3.bvel ? o.m3.bvel[2] : 0;
        return e.key === 'color' ? o.color : e.key === 'text' ? textOf(o, e) : o[e.key];
      }
      case 'objkeep': {
        const o = curObj || (env.self !== null ? selfObj(env, e) : null);
        if (!o)
          throw rt(
            prog.tasks.get(e.file) && prog.tasks.get(e.file).bound
              ? `obj.${e.name} 처럼 id 없이 쓰려면 이 실행이 오브젝트에 귀속되어 있어야 합니다 — 아직 귀속되지 않았습니다 (dis.BelongObj("id"); 줄을 먼저 실행하세요)`
              : `obj.${e.name} 은(는) 이미 있는 오브젝트를 바꿀 때만 쓸 수 있습니다`,
            e,
          );
        if (o.kind === 'text') fitText(o);
        return o[e.key[0]].d[e.key[1]];
      }
      case 'objvar':
        return ovSlot(e, env).v;
      case 'caninp': {
        // 입력칸 글자 · Enter (읽으면 0)
        const o = objects.get(e.id);
        if (!o || !o.inb) throw rt(`입력칸 '${e.id}' 이(가) 없습니다 (먼저 can.setInputBox(…, "${e.id}", …);)`, e);
        if (e.prop === 'done') {
          const d = o.inb.done;
          o.inb.done = 0;
          return d;
        }
        return o.inb.text;
      }
      case 'canobj': {
        // isMouseTouched: 마우스(터치)가 오브젝트 위에 있으면 1 · IsButtonClicked: 버튼을 눌렀다 뗐으면 1
        const o = e.id === null ? selfObj(env, e) : objOf(e.id, e);
        if (e.btn) {
          if (!o.btn) throw rt(`'${o.id}' 은(는) 버튼이 아닙니다 (먼저 can.setasButton("${o.id}");)`, e);
          if (!io.dis || !io.dis.clicks || !live(o)) return 0;
          if (o.kind === 'text') fitText(o);
          const now = performance.now(),
            rb = e.right ? 1 : 0; // 0 왼쪽 · 터치 · 1 오른쪽 단추
          if (e.btn === 'push') {
            // 누르고 있는 동안 1 (아주 짧게 눌러도 1 프레임은 1)
            if (io.dis.ptrLog) {
              // 누르고 있는 손가락이 버튼 위에 있으면 1 (밖에서 누르고 들어와도 · 나갔다 다시 들어와도 1)
              btnTrack(o, rb);
              for (const v of o.bst[rb].held.values()) if (v === true) return 1;
            } else if (io.dis.pointers)
              for (const q of io.dis.pointers(rb)) {
                const w = toW(q[0], q[1]);
                if (inObj(o, w[0], w[1])) return 1;
              }
            const fn = fno();
            for (const k of io.dis.clicks(rb)) {
              if (fn <= k.f + 1 && (k.df == null || k.f - k.df <= 1)) {
                const d = toW(k.dx, k.dy);
                if (inObj(o, d[0], d[1])) return 1;
              }
            } // 짧게 누른 것만 (꾹 누르다 뗀 뒤에는 0)
            return 0;
          }
          if (e.btn === 'rel') {
            // 버튼을 누르던 손가락을 뗐거나 버튼 밖으로 나간 순간 1 (한 번만)
            if (io.dis.ptrLog) {
              btnTrack(o, rb);
              const q = o.bst[rb].rel;
              while (q.length && now - q[0] > 500) q.shift(); // 0.5초 지나면 버림
              if (q.length) {
                q.shift();
                return 1;
              }
              return 0;
            }
            for (const k of io.dis.clicks(rb)) {
              if (k.t <= ((rb ? o.relSeenR : o.relSeen) || 0) || now - k.t > 500) continue;
              const d = toW(k.dx, k.dy);
              if (inObj(o, d[0], d[1])) {
                o[rb ? 'relSeenR' : 'relSeen'] = k.t;
                return 1;
              }
            }
            return 0;
          }
          for (const k of io.dis.clicks(rb)) {
            // 오래된 것부터 · 한 번 알린 클릭은 다시 알리지 않음 · 0.5초 지나면 버림
            if (k.t <= o.btnSeen[rb] || now - k.t > 500) continue;
            const d = toW(k.dx, k.dy),
              u = toW(k.ux, k.uy);
            if (inObj(o, d[0], d[1]) && inObj(o, u[0], u[1])) {
              o.btnSeen[rb] = k.t;
              return 1;
            }
          }
          return 0;
        }
        if (!io.dis || !io.dis.mouseIn || !io.dis.mouseIn() || !live(o)) return 0;
        if (o.kind === 'text') fitText(o);
        const m0 = io.dis.mouse(),
          m = toW(m0[0], m0[1]);
        return inObj(o, m[0], m[1]) ? 1 : 0;
      }
      case 'member':
        if (e.lnode) return ev(e.lnode, env).items.length;
        /*DEV-START*/ if (e.mod === '@ext') return JBEXT.val(e.ext, e.name, e.ty, e); /*DEV-END*/
        if (e.mod === 'jawbreaker') return jawNow(e.name);
        if (e.mod === BOX_ID) return JOOK_ROT ? 1 : 0;
        if (e.mod === PJ_ID) {
          const v = io.dis && io.dis.pageView ? io.dis.pageView() : [0, 0, 0, 0];
          return v[['viewingX', 'viewingY', 'pcdX', 'pcdY'].indexOf(e.name)];
        }
        if (e.mod === '@dbg') {
          const d = dbgs.get(e.lib);
          if (e.name === 'bugOn') return d && d.on ? 1 : 0;
          if (e.name === 'bugMsg') return d ? d.msg : '';
          if (e.name === 'bugLine') return d ? d.line : 0;
          if (e.name === 'bugFile') return d ? d.file : '';
          return d && d.running > 0 && !d.tk.dead ? 1 : 0;
        }
        if (e.mod === CAN_ID) {
          // can.ScreenClicked · can.MouseX · can.MouseY · can.SceneName
          if (e.name === 'SceneName') return sceneOn ? sceneNameOf.get(curScene) || '' : '';
          if (e.name === 'FocusedInput') {
            for (const o of objects.values()) if (o.inb && o.inb.foc && live(o)) return o.id;
            return '';
          }
          if (!io.dis) return 0;
          if (e.name === 'ScreenClicked') return io.dis.clicked ? io.dis.clicked() : 0;
          if (e.name === 'ScreenRightClicked') return io.dis.clicked ? io.dis.clicked(1) : 0;
          if (e.name === 'Wheel') return io.dis.wheel ? io.dis.wheel() : 0;
          if (e.name === 'TouchCount') return io.dis.touch ? io.dis.touch(-1) : 0;
          if (e.name.startsWith('Touch')) {
            const t = io.dis.touch ? io.dis.touch(+e.name[5] - 1) : null;
            if (!t) return 0;
            const w = toW(t[0], t[1]);
            return e.name[6] === 'X' ? w[0] : w[1];
          }
          const m0 = io.dis.mouse ? io.dis.mouse() : [0, 0],
            m = toW(m0[0], m0[1]);
          return e.name === 'MouseX' ? m[0] : m[1]; // 카메라가 있으면 세계 좌표
        }
        if (e.mod === DIS_ID) {
          if (!disOn || !io.dis) return 0;
          const z = io.dis.size();
          return e.name === 'idWidthmode' ? (z[0] >= z[1] ? 1 : 0) : e.name === 'displayX' ? z[0] : z[1];
        }
        if (e.info && e.info.kind === 'public') return pub.get(e.name).v;
        return envs.get(e.mod).m.get(e.name).v;
      case 'un': {
        const v = ev(e.e, env);
        return e.op === '!' ? (v === 0 ? 1 : 0) : e.ty === 'int' ? -v | 0 : -v;
      }
      case 'bin': {
        const op = e.op;
        if (e.ty === 'any') {
          // 리스트 항목 + : 문자열이 있으면 이어 붙이고, 아니면 더함
          const a = ev(e.l, env),
            b = ev(e.r, env);
          let v;
          if (typeof a === 'string' || typeof b === 'string') v = fmtVal(a, e.l.ty) + fmtVal(b, e.r.ty);
          else if (typeof a === 'object' || typeof b === 'object')
            throw rt(`행렬 · 리스트 항목에는 '+' 를 쓸 수 없습니다 (문자열과 이어 붙이기만 됨)`, e);
          else v = a + b;
          return e.chk ? dynChk(v, e.chk, e) : v;
        }
        if (op === '&&') return ev(e.l, env) !== 0 && ev(e.r, env) !== 0 ? 1 : 0;
        if (op === '||') return ev(e.l, env) !== 0 || ev(e.r, env) !== 0 ? 1 : 0;
        const a = ev(e.l, env),
          b = ev(e.r, env),
          isI = e.ty === 'int';
        switch (op) {
          case '+':
            return e.ty === 'string' ? fmtVal(a, e.l.ty) + fmtVal(b, e.r.ty) : isI ? (a + b) | 0 : e.trunc ? Math.trunc(a + b) : a + b;
          case '-':
            return isI ? (a - b) | 0 : e.trunc ? Math.trunc(a - b) : a - b;
          case '*':
            return isI ? Math.imul(a, b) : e.trunc ? Math.trunc(a * b) : a * b;
          case '/':
            if (isI) {
              if (b === 0) throw rt('0으로 나눌 수 없습니다', e);
              return Math.trunc(a / b) | 0;
            }
            if (e.idv && b === 0) throw rt('0으로 나눌 수 없습니다', e);
            return e.trunc ? Math.trunc(a / b) : a / b;
          case '%':
            if (b === 0) throw rt('0으로 나눈 나머지는 구할 수 없습니다', e);
            return e.trunc ? Math.trunc(a % b) : a % b;
          case '==':
            return a === b || (typeof a === 'object' && deepEq(a, b)) ? 1 : 0;
          case '!=':
            return a === b || (typeof a === 'object' && deepEq(a, b)) ? 0 : 1;
          case '<':
            return a < b ? 1 : 0;
          case '>':
            return a > b ? 1 : 0;
          case '<=':
            return a <= b ? 1 : 0;
          case '>=':
            return a >= b ? 1 : 0;
        }
      }
    }
  }
