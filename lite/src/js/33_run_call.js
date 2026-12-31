  function callFn(c, env) {
    const t = c.target;
    selfNow = env.self;
    if (c.fnv) return fnvRun(c, env, false); // (0.10.1) f(3); — 함수 형식 변수
    /*DEV-START*/ if (t.mod === '@ext') {
      const r = JBEXT.call(
        t.lib,
        t.name,
        c.args.map((x, i) => jbxArg(t.name, i, t.spec[i], ev(x, env), m => rt(m, x))),
        c,
      );
      return c.extRet ? r : undefined;
    } /*DEV-END*/ // 식 안이면 돌려준 값 · 문장이면 버림
    if (t.mod === 'store') return storeCall(t.name, c, env); // Use Store call db;
    if (t.mod === PJ_ID) return pjCall(t.name, c, env); // PageJaw (스크롤 페이지)
    if (t.mod === YUN_ID) return yunCall(c, env, t.name);
    if (t.mod === BOX_ID) return boxCall(c, env, t.name);
    if (t.mod === FLW_ID) return fluCall(c, env, t.name); // Fluwery (액체)
    if (t.mod === SFK_ID) return sfkCall(c, env, t.name); // SteamFunk (기체)
    if (t.mod === WAK_ID) return wakCall(c, env, t.name); // wakppuBall (말랑함)   // jook (obJector 의 3D 충돌)   // YunMint (obJector 의 3D 카메라)
    if (t.mod === '@belong') {
      // dis.BelongObj("id"): 아직 귀속되지 않은 실행이면 지금부터 이 파일 전체가 그 오브젝트에 귀속
      if (t.name !== 'BelongObj' || env.self !== null) return; // 이미 귀속된 실행 (오브젝트가 생길 때 시작된 것 등)
      if (!objOn) throw rt(NOOBJ, c);
      const o = objOf(c.args[0].v, c);
      let root = env;
      while (root.p) root = root.p;
      root.self = o.id;
      selfNow = o.id;
      if (!o.insts) o.insts = [];
      if (!o.insts.some(i => i.env === root))
        o.insts.push({ path: c.file, env: root, tk: { dead: false }, runEnvs: root.runEnvs || [], rt: true }); // rt = 실행 중 귀속 — 복제 (cloneObj) 하지 않음   // obj.id.변수 · 부모 변수
      io.sys && io.sys(`⊕ ${c.file} → obj.${o.id} (실행 중 귀속)`);
      return;
    }
    if (t.mod === 'jawbreaker') {
      switch (t.name) {
        case 'log':
        case 'print':
          io.log(fmtVal(ev(c.args[0], env), c.args[0].ty));
          return;
        case 'wait':
          return sleep(ev(c.args[0], env), env.tk, env);
        case 'keyClick':
        case 'keyPush':
        case 'keyRlse': {
          // 그 키를 누른 것처럼: 톡 · 누름 · 뗌
          const k = keyCanon(ev(c.args[0], env));
          if (!k) throw rt('키 이름이 비어 있습니다', c.args[0]);
          if (t.name === 'keyClick')
            vTap.set(k, fno()); // 1 프레임 동안
          else if (t.name === 'keyPush') vHeld.add(k);
          else {
            vHeld.delete(k);
            vTap.delete(k);
          }
          return;
        }
        case 'setJson': {
          // jaw.setJson("id", 값) — 그때의 복사본을 담아 둠
          const id = String(ev(c.args[0], env));
          if (!id) throw rt('JSON id 가 비어 있습니다', c.args[0]);
          jsons.set(id, deepCopy(ev(c.args[1], env)));
          return;
        }
        case 'genJson': {
          // jaw.genJson("경로.json", "id") — 담아 둔 값을 JSON 파일로
          const raw = String(ev(c.args[0], env)),
            id = String(ev(c.args[1], env)),
            path = resolveTaskPath(raw, c.file);
          if (!path || !JSON_PATH.test(path))
            throw rt(
              `genJson 의 경로는 이름.json 형태여야 합니다 (폴더/이름.json 가능 · 받은 값: "${raw}")`,
              c.args[0],
            );
          if (!jsons.has(id)) throw rt(`JSON '${id}' 이(가) 없습니다 (먼저 jaw.setJson("${id}", 값);)`, c.args[1]);
          const txt = jbJson(jsons.get(id));
          jsonOut.set(path, txt);
          if (io.writeFile) io.writeFile(path, txt);
          io.sys && io.sys(`💾 ${path} ← JSON '${id}'`);
          return;
        }
        case 'exportFile': {
          // jaw.exportFile("경로.json", "내려받을 파일 이름") — 그 파일을 난독화해서 기기로 내려받기
          const raw = String(ev(c.args[0], env)),
            name = String(ev(c.args[1], env)) || 'file.jbx',
            path = resolveTaskPath(raw, c.file);
          if (!path || !JSON_PATH.test(path))
            throw rt(`exportFile 의 경로는 이름.json 형태여야 합니다 (받은 값: "${raw}")`, c.args[0]);
          const txt = jsonOut.has(path) ? jsonOut.get(path) : prog.files[path];
          if (typeof txt !== 'string') throw rt(`프로젝트에 '${path}' 파일이 없습니다`, c.args[0]);
          if (typeof document !== 'undefined') {
            const u = URL.createObjectURL(new Blob([jbObf(txt)], { type: 'application/octet-stream' })),
              a = document.createElement('a');
            a.href = u;
            a.download = name;
            document.body.appendChild(a);
            a.click();
            a.remove();
            setTimeout(() => URL.revokeObjectURL(u), 10000);
          }
          io.sys && io.sys(`📤 ${path} → ${name} (난독화)`);
          return;
        }
        // ---- 밖의 프로그램 (백엔드) — JSON Lines 규약 · 실행기 (EXE) 의 run.c 와 같은 뜻 ----
        case 'reconnect':
        case 'connect':
          return (async () => {
            // zer.connect("이름", "ws://127.0.0.1:7000") — 기다리지 않음 (peerOn 으로 확인 · ask 는 열릴 때까지 기다림) · zer.reconnect("이름") = 같은 주소로 다시
            const nm = String(ev(c.args[0], env));
            let url;
            if (t.name === 'reconnect') {
              url = (peers.get(nm) || {}).url || peerLast.get(nm);
              if (!url)
                throw rt(
                  `'${nm}' 은(는) zer.connect 로 연 연결이 아닙니다 — 처음에는 zer.connect("${nm}", "ws://…") 로 접속하십시오`,
                  c,
                );
            } else url = String(ev(c.args[1], env));
            if (!/^wss?:\/\/[^\s]+$/.test(url))
              throw rt(`connect 의 주소는 ws:// 나 wss:// 로 시작합니다 (받은 값: "${url}")`, c.args[1]);
            peerClose(nm);
            if (io.askNet && !(await io.askNet(url))) throw rt(`'${url}' 에 접속하는 것을 허락하지 않았습니다`, c);
            const P = { st: 0, q: [], pend: new Map(), seq: 0, ws: null, send: null, url, rtt: -1, pingT: 0 };
            peers.set(nm, P);
            try {
              const w = new WebSocket(url);
              P.ws = w;
              w.onopen = () => {
                P.st = 1;
                if (P.pingT) peerPing(P);
              };
              w.onclose = () => {
                P.st = 2;
                if (P.pingT) {
                  clearInterval(P.pingT);
                  P.pingT = 0;
                }
                for (const x of P.pend.values()) x.rej(`백엔드 '${nm}' 와의 연결이 끊어졌습니다`);
                P.pend.clear();
              };
              w.onerror = () => {};
              w.onmessage = m => {
                if (typeof m.data === 'string') peerMsg(P, m.data);
              };
              P.send = t => w.send(t);
            } catch (x) {
              P.st = 2;
            }
            io.sys && io.sys(`⇄ ${nm} → ${url}`);
            return;
          })();
        case 'spawn':
          throw rt(
            'zer.spawn (프로그램 띄우기) 은 EXE 에서만 됩니다 — 웹에서는 zer.connect 로 따로 띄운 백엔드에 접속하십시오',
            c,
          );
        case 'emit': {
          // zer.emit("이름", "알림", 값)
          const P = peerOf(String(ev(c.args[0], env)), c);
          const name = String(ev(c.args[1], env)),
            v = ev(c.args[2], env);
          if (P.st !== 1)
            throw rt(`백엔드 '${String(ev(c.args[0], env))}' 에 아직 연결되지 않았습니다 (zer.peerOn 으로 확인)`, c);
          P.send(`{"t":"ev","name":${JSON.stringify(name)},"v":${jbJson(v)}}`);
          return;
        }
        case 'ask':
          return (async () => {
            // zer.ask("이름", "함수", [인자…]) as ("변수") — 답이 올 때까지 기다림 (10초)
            const nm = String(ev(c.args[0], env)),
              P = peerOf(nm, c),
              fn = String(ev(c.args[1], env)),
              a = ev(c.args[2], env);
            const t0 = performance.now();
            while (P.st === 0) {
              if (performance.now() - t0 > 10000) break;
              await sleep(16, env.tk, env);
            }
            if (P.st !== 1) throw rt(`백엔드 '${nm}' 에 연결하지 못했습니다`, c);
            const id = ++P.seq;
            let res, err;
            P.pend.set(id, {
              res: v => {
                res = { v };
              },
              rej: m => {
                err = m;
              },
            });
            P.send(
              `{"t":"call","id":${id},"fn":${JSON.stringify(fn)},"args":${typeof a === 'object' && a.items ? jbJson(a) : '[' + jbJson(a) + ']'}}`,
            );
            while (!res && err === undefined) {
              if (performance.now() - t0 > 10000) {
                P.pend.delete(id);
                throw rt(`백엔드 '${nm}' 이(가) 10초 안에 답하지 않았습니다 (${fn})`, c);
              }
              await sleep(8, env.tk, env);
            }
            if (err !== undefined) throw rt(`백엔드 '${nm}': ${err}`, c);
            slotOf(c.asInfo, c.asName, env, c).v = peerVal(res.v, c.asInfo, c);
            return;
          })();
        case 'receive':
          return (async () => {
            // zer.receive("이름") as ("compound 변수") — 다음 알림을 기다림 → [이름, 값]
            const nm = String(ev(c.args[0], env)),
              P = peerOf(nm, c);
            while (!P.q.length) {
              if (P.st === 2) throw rt(`백엔드 '${nm}' 와의 연결이 끊어졌습니다`, c);
              await sleep(8, env.tk, env);
            }
            const m = P.q.shift();
            slotOf(c.asInfo, c.asName, env, c).v = { items: [m.name, m.v], comp: true };
            return;
          })();
        case 'receiveFor':
          return (async () => {
            // zer.receiveFor("이름", "알림") as ("compound 변수") — 그 이름의 알림만 (나머지는 남겨 둠)
            const nm = String(ev(c.args[0], env)),
              kv = ev(c.args[1], env),
              keys = (typeof kv === 'object' && kv.items ? kv.items : [kv]).map(String),
              P = peerOf(nm, c);
            let i; // 키 하나 또는 [키, …]
            while ((i = P.q.findIndex(x => keys.includes(x.name))) < 0) {
              if (P.st === 2) throw rt(`백엔드 '${nm}' 와의 연결이 끊어졌습니다`, c);
              await sleep(8, env.tk, env);
            }
            const m = P.q.splice(i, 1)[0];
            slotOf(c.asInfo, c.asName, env, c).v = { items: [m.name, m.v], comp: true };
            return;
          })();
        case 'handle': {
          // (0.10.1) zer.handle("이름", 키, 함수) — 키에 맞는 알림을 받을 때마다 함수(m) · 웹에는 서버가 없어 클라이언트 알림만 (peer.c 의 handleThread 와 같음)
          const nm = String(ev(c.args[0], env)),
            kv = ev(c.args[1], env),
            f = ev(c.args[2], env);
          peerOf(nm, c);
          const keys = (typeof kv === 'object' && kv.items ? kv.items : [kv]).map(String);
          if (!keys.length)
            throw rt('zer.handle 의 키가 비었습니다 (예: "GET /api/score" · "chat" · ["open", "close"])', c.args[1]);
          const root = envRoot(env),
            henv = new Env(root);
          (root.runEnvs || (root.runEnvs = [])).push(henv);
          henv.dc = { n: 0 };
          const wantRet = fnSig(f.sig).ret === 'string',
            self = selfNow;
          const pr = (async () => {
            for (;;) {
              const P = peers.get(nm),
                i = P ? P.q.findIndex(x => keys.includes(x.name)) : -1; // 끊겨도 오류 없이 기다림 (reconnect 하면 이어서 받음)
              if (i >= 0) {
                const m = P.q.splice(i, 1)[0],
                  mv = { items: [m.name, m.v], comp: true };
                selfNow = self;
                if (wantRet)
                  fnInvoke(f, c, [mv], henv, true); // 돌려준 글자 = 답 · 클라이언트 알림에는 답할 곳이 없어 버림
                else {
                  const r = fnInvoke(f, c, [mv], henv, false);
                  if (r) await r;
                }
                continue;
              }
              await sleep(8, henv.tk, henv);
            }
          })().catch(e => {
            if (!halted) halted = e;
          });
          bg.add(pr);
          pr.finally(() => bg.delete(pr));
          return;
        }
        case 'disconnect': {
          peerClose(String(ev(c.args[0], env)));
          return;
        }
        case 'get':
        case 'request':
          return (async () => {
            // 웹 API: zer.get("주소") as ("v") · zer.request(방법, 주소, 본문, 머리) as ("v") — 30초 · 브라우저 규칙 (CORS · https 페이지에서 http 는 안 됨) · peer.c 와 같은 뜻
            const g = t.name === 'get',
              meth = g ? 'GET' : String(ev(c.args[0], env)),
              url = String(ev(c.args[g ? 0 : 1], env));
            if (!/^https?:\/\//.test(url))
              throw rt(`주소는 http:// 나 https:// 로 시작합니다 (받은 값: "${url}")`, c.args[g ? 0 : 1]);
            const opt = { method: meth, headers: {} };
            if (!g) {
              const b = ev(c.args[2], env),
                json = typeof b !== 'string';
              for (const ln of String(ev(c.args[3], env)).split('\n')) {
                const k = ln.indexOf(':');
                if (k > 0) opt.headers[ln.slice(0, k).trim()] = ln.slice(k + 1).trim();
              }
              if (json && !Object.keys(opt.headers).some(k => k.toLowerCase() === 'content-type'))
                opt.headers['Content-Type'] = 'application/json';
              if (meth !== 'GET' && meth !== 'HEAD') opt.body = json ? jbJson(b) : b;
            }
            if (io.askNet && !(await io.askNet(url))) throw rt(`'${url}' 에 접속하는 것을 허락하지 않았습니다`, c);
            const ac = new AbortController(),
              tm = setTimeout(() => ac.abort(), 30000);
            opt.signal = ac.signal;
            let r, txt;
            try {
              r = await fetch(url, opt);
              txt = await r.text();
            } catch (e) {
              throw rt(ac.signal.aborted ? `30초 안에 답이 오지 않았습니다: ${url}` : `접속하지 못했습니다: ${url}`, c);
            } finally {
              clearTimeout(tm);
            }
            const ty = c.asInfo.ty;
            let out;
            if (ty === 'string') out = txt;
            else if (ty === 'int') out = r.status;
            else {
              let v;
              try {
                v = jsonToJb(objPairs(JSON.parse(txt)));
              } catch (e) {
                v = txt;
              }
              out = { items: [r.status, v], comp: true };
            }
            slotOf(c.asInfo, c.asName, env, c).v = out;
            return;
          })();
        case 'host':
          throw rt(
            'zer.host (서버 열기) 은 EXE 에서만 됩니다 — 서버 프로젝트는 server.bat (jdh run) 으로 띄우고, 여기서는 zer.connect 로 접속하십시오',
            c,
          );
        case 'hostTls':
        case 'start':
        case 'limit':
        case 'route':
        case 'serve':
        case 'cors':
        case 'setHeader':
        case 'every':
        case 'after':
        case 'stopTimer':
          throw rt(
            `zer.${t.name} (서버) 은 EXE 에서만 됩니다 — 서버 프로젝트는 server.bat (jdh run) 으로 띄우십시오`,
            c,
          );
        case 'reply':
        case 'replyErr':
        case 'emitTo':
        case 'respond':
          throw rt(
            `'${String(ev(c.args[0], env))}' 서버가 없습니다 — zer.${t.name} 은 zer.host 로 연 서버에서 씁니다 (EXE 에서만)`,
            c,
          );
        case 'copyFileData': {
          // jaw.copyFileData("경로") as ("data 변수") — 프로젝트 파일의 바이트를 data 변수로 (이번 실행에서 쓴 것도)
          const raw = String(ev(c.args[0], env)),
            path = resolveTaskPath(raw, c.file),
            t = path && !jbxPathP(path) ? (jsonOut.has(path) ? jsonOut.get(path) : prog.files[path]) : undefined;
          if (typeof t !== 'string') throw rt(`프로젝트에 '${path || raw}' 파일이 없습니다`, c.args[0]);
          slotOf(c.asInfo, c.asName, env, c).v = { bytes: fileBytes(t) };
          return;
        }
        case 'overWriteFile': {
          // jaw.overWriteFile(값, "경로") — 값의 바이트로 프로젝트 파일을 덮어씀 (genJson 과 같은 곳)
          const b = bytesOf(ev(c.args[0], env)),
            raw = String(ev(c.args[1], env));
          const path = resolveTaskPath(raw, c.file);
          if (noWritePath(path))
            throw rt(
              `overWriteFile 로 쓸 수 없는 경로입니다 — 코드 (.jb · .jbl) · project.jbs · 라이브러리 (.jbx) 는 안 됨 (받은 값: "${raw}")`,
              c.args[1],
            );
          const t = bytesFile(path, b);
          jsonOut.set(path, t);
          if (io.writeFile) io.writeFile(path, t);
          io.sys && io.sys(`💾 ${path} ← ${b.length} B`);
          return;
        }
        case 'openExFile': {
          // jaw.openExFile("png|jpg") as ("v") — 바깥 파일 고르기 (Lite = 브라우저라 경로로는 못 엶) · 종류 검사
          const raw = String(ev(c.args[0], env)),
            isPath = raw[0] !== '*' && (/[\/\\]/.test(raw) || (raw.includes('.') && !raw.includes('|')));
          if (isPath)
            throw rt(
              `브라우저에서는 경로로 열 수 없습니다 — jaw.openExFile("png|jpg") 처럼 종류를 주면 고르는 창이 뜹니다 (받은 값: "${raw}")`,
              c.args[0],
            );
          if (typeof document === 'undefined') return;
          const exts = raw
            .split(/[|\s]+/)
            .map(e => e.replace(/^[*.]+/, '').toLowerCase())
            .filter(Boolean);
          return (async () => {
            let f = null,
              h = null;
            try {
              if (window.showOpenFilePicker) {
                try {
                  [h] = await window.showOpenFilePicker({
                    types: exts.length
                      ? [
                          {
                            description: exts.join(' · '),
                            accept: { 'application/octet-stream': exts.map(e => '.' + e) },
                          },
                        ]
                      : undefined,
                  });
                  f = await h.getFile();
                } catch (e) {
                  f = null;
                  h = null;
                }
              } else
                f = await new Promise(res => {
                  const inp = document.createElement('input');
                  inp.type = 'file';
                  if (exts.length) inp.accept = exts.map(e => '.' + e).join(',');
                  let done = false;
                  const fin = v => {
                    if (!done) {
                      done = true;
                      inp.remove();
                      res(v);
                    }
                  };
                  inp.addEventListener('change', () => fin((inp.files && inp.files[0]) || null));
                  inp.addEventListener('cancel', () => fin(null));
                  setTimeout(
                    () =>
                      window.addEventListener(
                        'focus',
                        () =>
                          setTimeout(() => {
                            if (!inp.files || !inp.files.length) fin(null);
                          }, 1000),
                        { once: true },
                      ),
                    300,
                  );
                  inp.style.display = 'none';
                  document.body.appendChild(inp);
                  inp.click();
                });
            } catch (e) {
              f = null;
            }
            if (!f) {
              XF.name = '';
              XF.h = null;
              io.sys && io.sys('📂 열기 취소');
              return;
            }
            const b = new Uint8Array(await f.arrayBuffer()),
              bad = xfCheck(raw, f.name, b);
            if (bad) throw rt(bad, c.args[0]);
            XF.name = f.name;
            XF.h = h;
            slotOf(c.asInfo, c.asName, env, c).v = c.asInfo.ty === 'data' ? { bytes: b } : new TextDecoder().decode(b);
            io.sys && io.sys(`📂 ${f.name} (${b.length} B)`);
          })();
        }
        case 'saveExFile': {
          // jaw.saveExFile(값, "png|jpg") — 저장 창 (지원하는 브라우저) · 아니면 내려받기 · 경로는 EXE 만
          const b = bytesOf(ev(c.args[0], env)),
            raw = String(ev(c.args[1], env));
          const isPath = raw[0] !== '*' && (/[\/\\]/.test(raw) || (raw.includes('.') && !raw.includes('|')));
          if (isPath)
            throw rt(
              `HTML · 브라우저에서는 경로로 저장할 수 없습니다 — jaw.saveExFile(값, "png") 처럼 종류를 주면 저장 창이 뜹니다 (받은 값: "${raw}")`,
              c.args[1],
            );
          const L = raw
              .split(/[|\s]+/)
              .map(e => e.replace(/^[*.]+/, '').toLowerCase())
              .filter(Boolean),
            nm0 = 'file' + (L.length ? '.' + L[0] : '');
          const k = xfMagic(b);
          if (k && L.length) {
            const bad = xfCheck(raw, 'file.' + xfFit(raw, k), b);
            if (bad) throw rt(bad, c.args[0]);
          }
          if (typeof window !== 'undefined' && window.showSaveFilePicker)
            return (async () => {
              let h;
              try {
                h = await window.showSaveFilePicker({
                  suggestedName: nm0,
                  types: L.length
                    ? [{ description: L.join(' · '), accept: { 'application/octet-stream': L.map(e => '.' + e) } }]
                    : undefined,
                });
              } catch (e) {
                io.sys && io.sys('💾 저장 취소');
                return;
              }
              const bad = xfCheck(raw, h.name, b);
              if (bad) throw rt(bad, c.args[0]);
              try {
                const w = await h.createWritable();
                await w.write(b);
                await w.close();
              } catch (e) {
                throw rt(`'${h.name}' 에 저장하지 못했습니다 (브라우저가 거절함)`, c);
              }
              XF.name = h.name;
              XF.h = h;
              io.sys && io.sys(`💾 ${h.name} ← ${b.length} B (새 파일)`);
            })();
          if (typeof document === 'undefined') return;
          const a = document.createElement('a');
          a.href = URL.createObjectURL(new Blob([b]));
          a.download = nm0;
          document.body.appendChild(a);
          a.click();
          a.remove();
          setTimeout(() => URL.revokeObjectURL(a.href), 5000);
          XF.name = nm0;
          XF.h = null;
          io.sys && io.sys(`💾 ${nm0} ← ${b.length} B (이 브라우저는 저장 창이 없어 내려받음)`);
          return;
        }
        case 'updateExFile': {
          // jaw.updateExFile(값) — openExFile 로 연 그 파일에 다시 씀 (지원하는 브라우저) · 아니면 같은 이름으로 내려받기
          if (!XF.name)
            throw rt(
              'jaw.openExFile 로 연 파일이 없습니다 (취소했거나 아직 열지 않음 · jaw.exFile 이 "" 이면 열린 파일 없음)',
              c,
            );
          const b = bytesOf(ev(c.args[0], env));
          if (XF.h && XF.h.createWritable)
            return (async () => {
              try {
                const w = await XF.h.createWritable();
                await w.write(b);
                await w.close();
                io.sys && io.sys(`💾 ${XF.name} ← ${b.length} B`);
              } catch (e) {
                throw rt(`'${XF.name}' 에 다시 저장하지 못했습니다 (브라우저가 거절함)`, c);
              }
            })();
          const a = document.createElement('a');
          a.href = URL.createObjectURL(new Blob([b]));
          a.download = XF.name;
          document.body.appendChild(a);
          a.click();
          a.remove();
          setTimeout(() => URL.revokeObjectURL(a.href), 5000);
          io.sys &&
            io.sys(`💾 ${XF.name} ← ${b.length} B (이 브라우저는 파일에 바로 쓰지 못해 같은 이름으로 내려받음)`);
          return;
        }
        case 'openFile': {
          // jaw.openFile("경로.json") — 기기의 파일을 고르게 하고 (고르거나 취소할 때까지 기다림) · 올바른 JSON 이면 그 경로에 씀 (genJson 과 같이 저장됨)
          const raw = String(ev(c.args[0], env)),
            path = resolveTaskPath(raw, c.file);
          if (!path || !JSON_PATH.test(path))
            throw rt(`openFile 의 경로는 이름.json 형태여야 합니다 (받은 값: "${raw}")`, c.args[0]);
          if (typeof document === 'undefined') return;
          return new Promise(res => {
            const inp = document.createElement('input');
            inp.type = 'file';
            let done = false;
            const fin = () => {
              if (!done) {
                done = true;
                inp.remove();
                res();
              }
            };
            inp.addEventListener('change', async () => {
              const f = inp.files && inp.files[0];
              if (f) {
                try {
                  const t = jbDeobf(await f.text());
                  JSON.parse(t);
                  jsonOut.set(path, t);
                  if (io.writeFile) io.writeFile(path, t);
                  io.sys && io.sys(`📥 ${f.name} → ${path}`);
                } catch (e) {
                  io.sys && io.sys(`📥 ${f.name}: 읽을 수 없는 파일 (JSON 이 아님)`);
                }
              }
              fin();
            });
            inp.addEventListener('cancel', fin);
            setTimeout(
              () =>
                window.addEventListener(
                  'focus',
                  () =>
                    setTimeout(() => {
                      if (!inp.files || !inp.files.length) fin();
                    }, 1000),
                  { once: true },
                ),
              300,
            ); // 취소 이벤트가 없는 브라우저: 창으로 돌아오면
            inp.style.display = 'none';
            document.body.appendChild(inp);
            inp.click();
          });
        }
        case 'loadJson': {
          // jaw.loadJson("경로.json", "변수") — JSON 파일을 compound 변수로
          const raw = String(ev(c.args[0], env)),
            path = resolveTaskPath(raw, c.file);
          if (!path || !JSON_PATH.test(path))
            throw rt(`loadJson 의 경로는 이름.json 형태여야 합니다 (받은 값: "${raw}")`, c.args[0]);
          const txt = jsonOut.has(path) ? jsonOut.get(path) : prog.files[path];
          if (typeof txt !== 'string') throw rt(`프로젝트에 '${path}' 파일이 없습니다`, c.args[0]);
          let v;
          try {
            v = JSON.parse(txt);
          } catch (e) {
            throw rt(`'${path}' 은(는) 올바른 JSON 이 아닙니다`, c.args[0]);
          }
          try {
            v = jsonToJb(v);
          } catch (e) {
            throw rt(
              `'${path}' 에 { } (객체)가 있습니다 — loadJson 은 [ ] · 숫자 · 문자열 · true/false · null 만 읽습니다`,
              c.args[0],
            );
          }
          if (!v || typeof v !== 'object') v = { items: [v], comp: true }; // 맨 바깥이 배열이 아니면 [값]
          slotOf(c.jinfo, c.jname, env, c).v = v;
          io.sys && io.sys(`📂 ${path} → ${c.jname}`);
          return;
        }
        case 'terminate':
          halted = halted || TERM;
          throw halted;
        case 'terminateThis':
          throw new JBSend(null); // 이 run{ } 하나만 끝 (sendto 와 같은 길 · 넘어갈 파일 없음 · run.c 의 S_DEAD)
        case 'sendto': // 이 run 은 여기서 끝 — 그 파일로 넘어감 (돌아오지 않음)
          io.sys && io.sys('→ sendto ' + c.taskPath);
          throw new JBSend(c.taskPath);
        case 'goTo':
          throw new JBGoto(ev(c.args[0], env) | 0, c); // 그 줄의 문장으로 — seq 가 받아서 넘어감
        case 'label':
          return; // 줄 라벨: 아무것도 하지 않음 (goTo("이름") 이 이 줄로)
        case 'break':
        case 'return':
          if (c.ret) throw new JBRet(co(ev(c.args[0], env), c.retTy)); // return(값);
          throw new JBJump(t.name, c.jump);
        case 'timeSetUtc': {
          const h = +ev(c.args[0], env);
          if (!(h >= -14 && h <= 14)) throw rt(`시차는 -14 ~ 14 시간입니다 (받은 값: ${fmtAny(h)})`, c.args[0]);
          JAW_UTC = h;
          return;
        }
        case 'setAlert': {
          // 운영체제 알림 — APK 는 실행기의 JBAlert · 브라우저는 Notification (예약은 열려 있는 동안만) · 못 띄우면 화면 위에 잠깐
          const ms = c.forExpr ? +ev(c.forExpr, env) : 0;
          if (!(ms >= 0)) throw rt('알림까지의 시간은 0 이상이어야 합니다', c.forExpr);
          const t = String(ev(c.args[0], env)).slice(0, 1000);
          if (alertBusy()) return;
          if (window.JBAlert) {
            try {
              window.JBAlert.show(t, ms);
              return;
            } catch (_) {}
          }
          if (ms > 0) {
            const id = setTimeout(
              () => {
                ALERTS.delete(id);
                osAlert(t);
              },
              Math.min(ms, 2147483647),
            );
            ALERTS.add(id);
          } else osAlert(t);
          return;
        }
        case 'getInputPermit':
          io.sys('⚠ 컴퓨터 입력 제어는 EXE 에서만 됩니다 (브라우저 · APK 는 다른 프로그램을 조작할 수 없음)');
          return;
        case 'compClick':
        case 'compHold':
        case 'compReleaseKey':
        case 'moveCs':
          throw rt(
            '컴퓨터 입력 제어를 허락받지 않았습니다 — EXE 에서만 됩니다 (먼저 jaw.hasInputPermit 이 1 인지 보세요)',
            c,
          );
        case 'clearAlert': {
          if (window.JBAlert) {
            try {
              window.JBAlert.clear();
            } catch (_) {}
          }
          for (const id of ALERTS) clearTimeout(id);
          ALERTS.clear();
          return;
        }
        case 'copyText': {
          // 클립보드에 글자 넣기 (안 되면 execCommand("copy"))
          const t = String(ev(c.args[0], env));
          const old = () => {
            try {
              const ta = document.createElement('textarea');
              ta.value = t;
              ta.style.cssText = 'position:fixed;left:-9999px;top:0;opacity:0';
              document.body.appendChild(ta);
              ta.select();
              document.execCommand('copy');
              ta.remove();
            } catch (_) {}
          };
          try {
            if (navigator.clipboard && navigator.clipboard.writeText)
              return navigator.clipboard.writeText(t).catch(old);
          } catch (_) {}
          old();
          return;
        }
        case 'pasteText': {
          // 클립보드의 글자 (비었거나 못 읽으면 "" · 최대 10 초)
          const put = v => {
            slotOf(c.asInfo, c.asName, env, c).v = typeof v === 'string' ? v : '';
          };
          let pr;
          try {
            pr = navigator.clipboard && navigator.clipboard.readText ? navigator.clipboard.readText() : null;
          } catch (_) {
            pr = null;
          }
          if (!pr) {
            put('');
            return;
          }
          return Promise.race([pr.catch(() => ''), new Promise(r => setTimeout(() => r(''), 10000))]).then(put);
        }
        case 'textInput': {
          // 기기의 입력기 (한글 등) 로 글자를 받음 — 숨은 글 상자 · 화면을 누르면 거기에 초점 (폰은 화상 키보드)
          const on = ev(c.args[0], env) !== 0;
          TI.on = on;
          if (on && !TI.ta && typeof document !== 'undefined') {
            const ta = document.createElement('textarea');
            TI.ta = ta;
            ta.setAttribute('autocomplete', 'off');
            ta.setAttribute('autocapitalize', 'off');
            ta.spellcheck = false;
            ta.style.cssText =
              'position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0;border:0;padding:0;resize:none;z-index:-1';
            ta.addEventListener('input', () => {
              if (!TI.on) return;
              if (TI.done) {
                ta.value = TI.text;
                return;
              }
              TI.text = ta.value.replace(/\r?\n/g, '');
            });
            ta.addEventListener('keydown', e => {
              if (e.key === 'Enter' && !e.isComposing) {
                e.preventDefault();
                if (TI.on) TI.done = 1;
              }
            });
            document.body.appendChild(ta);
            const foc = () => {
              if (TI.on) setTimeout(() => ta.focus({ preventScroll: true }), 0);
            };
            const cv = document.getElementById('discv') || document.querySelector('canvas');
            if (cv) {
              cv.addEventListener('mousedown', foc);
              cv.addEventListener('touchend', foc);
            }
          }
          if (TI.ta) {
            if (on) {
              TI.ta.value = TI.text;
              TI.ta.focus({ preventScroll: true });
            } else TI.ta.blur();
          }
          return;
        }
        case 'setInput': {
          const v = String(ev(c.args[0], env));
          TI.text = v;
          TI.done = 0;
          if (TI.ta) TI.ta.value = v;
          return;
        }
        case 'throw':
          throw rt(String(ev(c.args[0], env)), c); // throw("메시지"); — 일부러 오류
        case 'deBug': {
          if (bg.size >= 64) throw rt('setup 으로 동시에 실행 중인 파일이 너무 많습니다 (최대 64개)', c);
          io.sys && io.sys('⇉ deBug ' + c.taskPath + ' (' + c.saveAs.v + ')');
          const old = dbgs.get(c.saveAs.v);
          if (old) old.tk.dead = true;
          const d = {
            id: c.saveAs.v,
            tk: { dead: false, paused: false },
            running: 1,
            on: false,
            msg: '',
            file: '',
            line: 0,
          };
          dbgs.set(d.id, d);
          const pr = Promise.resolve()
            .then(() => runDebug(c.taskPath, d))
            .catch(e => {
              if (!halted) halted = e;
            });
          bg.add(pr);
          pr.finally(() => bg.delete(pr));
          return;
        }
        case 'transmittToOther': {
          // (0.10.2) jaw.transmittToOther("id", 값[, 형식]); — 다른 파일이 jaw.isTmed · jaw.TmCn 으로 받음 (string 이 아니면 JSON 글자로 둠)
          const id = String(ev(c.args[0], env));
          if (!id) throw rt('transmittToOther: 전송 id 가 비었습니다', c);
          const ty = c.args.length === 3 ? (c.args[2].v === 'double' ? 'float' : c.args[2].v) : 'string',
            v = ev(c.args[1], env);
          const m = ty === 'string' ? String(v) : tmEncode(v);
          if (!TMS.has(id) && TMS.size >= 65536)
            throw rt('transmittToOther: 전송 id 가 너무 많습니다 (65536 개까지)', c);
          TMS.set(id, { msg: m, ty, fresh: true });
          return;
        }
        case 'setFps': {
          // jaw.setFps(n) — 초당 프레임 (1 ~ 1000 · 기본 60) · 브라우저 화면은 모니터 주사율 그대로 · 프레임으로 세는 기다림 (waitF) 이 이것을 따름
          const v = Number(ev(c.args[0], env));
          if (!(v >= 1 && v <= 1000)) throw rt(`초당 프레임은 1 ~ 1000 입니다 (받은 값: ${v})`, c.args[0]);
          JFPS = Math.round(v);
          return;
        }
        case 'runLoaded': {
          // run call 이름 loadedAtStart { }
          const id = String(ev(c.args[0], env)),
            f = loadedRun(prog, id);
          if (!f)
            throw rt(
              `runLoaded: '${id.slice(0, 70)}' 라는 이름의 run 이 없습니다 (run call 이름 loadedAtStart { … })`,
              c,
            );
          return loadedCall(c, prog.tasks.get(f.file), f.def, env);
        }
        case 'setClass':
        case 'hookClass':
        case 'runClass': {
          // 클래스 (실행자)
          const id = String(ev(c.args[0], env)),
            nm = c.name;
          if (!id) throw rt(`${nm}: 클래스 id 가 비어 있습니다`, c);
          if (!clsKnown(id))
            throw rt(
              `${nm}: "${id.slice(0, 70)}" 클래스의 부품 run 이 없습니다 (run belongClass("${id.slice(0, 70)}") { } 또는 run 안 jaw.belongToClass("${id.slice(0, 70)}");)`,
              c,
            );
          if (nm === 'setClass') {
            clsStart(clsOf(id, null));
            return;
          }
          if (nm === 'runClass') return clsRunNow(id, env);
          const ob = rid(String(ev(c.toExpr, env)));
          if (!ob) throw rt('hookClass: 오브젝트 id 가 비어 있습니다', c);
          const k = clsOf(id, ob);
          if (objects.has(ob)) clsStart(k);
          return;
        }
        case 'belongToClass':
          return; // 검사 때 run 의 클래스 목록으로 바뀜
        case 'breakRun':
        case 'freezeRun':
        case 'reviveRun': {
          // (0.10.1) jaw.breakRun("id") 멈춤 · freezeRun 얼림 · reviveRun 되살림 ("id.오브젝트" = 그 오브젝트의 run)
          const id = String(ev(c.args[0], env));
          if (id.includes('.') && c.file && prog.tasks.get(c.file) && !usesDis(prog.tasks.get(c.file)))
            throw rt(`${c.name}: "run.오브젝트" 꼴은 Use DisPlayer (또는 obJector) 가 있는 파일에서만 씁니다`, c);
          if (runCtl(id, c.name === 'breakRun' ? 0 : c.name === 'freezeRun' ? 1 : 2) < 0)
            throw rt(
              `${c.name}: "${id.slice(0, 70)}" 라는 id 의 run 이 없습니다 (run call 이름 { } 또는 jaw.runId())`,
              c,
            );
          return;
        }
        case 'termDebug': {
          const id = String(ev(c.args[0], env)),
            d = dbgs.get(id);
          if (d) {
            d.tk.dead = true;
            dbgs.delete(id);
          }
          return;
        }
        case 'extends': {
          // jaw.extends("부모.jb"); — run{ } 맨 위 · 부모 파일의 run{ } 들도 이 파일 (이 오브젝트) 의 변수 위에서 시작 (변수 · 함수는 검사 · 시작 때 이미 물려받음)
          const pm = prog.tasks.get(c.taskPath),
            root = envRoot(env);
          for (const r of pm.ast) {
            if (r.k !== 'run' || r.cls) continue; // 클래스 부품 run 은 그 클래스가 시작될 때만
            const renv = runEnv(root, r, pm);
            if (root.runEnvs) root.runEnvs.push(renv);
            const pr = Promise.resolve()
              .then(() => runSeq(r.body, renv))
              .catch(e => (e instanceof JBSend ? sendLater(e.path) : Promise.reject(e)))
              .catch(e => {
                if (e !== renv.tk && !halted) halted = e;
              });
            bg.add(pr);
            pr.finally(() => bg.delete(pr));
          }
          return;
        }
        case 'setup': {
          {
            const sm = prog.tasks.get(c.taskPath);
            if (sm && sm.sceneBound) {
              io.sys && io.sys('⇉ setup ' + c.taskPath + ' — 장면에 귀속된 파일이라 그 장면이 열릴 때만 실행됩니다');
              return;
            }
          }
          if (bg.size >= 64) throw rt('setup 으로 동시에 실행 중인 파일이 너무 많습니다 (최대 64개)', c);
          io.sys && io.sys('⇉ setup ' + c.taskPath);
          const pr = Promise.resolve()
            .then(() => runTask(c.taskPath))
            .catch(e => {
              if (!halted) halted = e;
            }); // 기다리지 않고 다음 줄로
          bg.add(pr);
          pr.finally(() => bg.delete(pr));
          return;
        }
      }
    }
    if (t.mod === '@list') {
      // 리스트 명령
      const L = ev(c.lnode, env);
      switch (t.name) {
        case 'add':
          L.items.push(own(ev(c.args[0], env)));
          return;
        case 'insert': {
          const k = lix(ev(c.args[0], env), { items: L.items }, c, 1);
          L.items.splice(k, 0, own(ev(c.args[1], env)));
          return;
        }
        case 'remove':
          L.items.splice(lix(ev(c.args[0], env), L, c), 1);
          return;
        case 'clear':
          L.items.length = 0;
          return;
      }
    }
    if (t.mod === DIS_ID || t.mod === COL_ID || t.mod === MAG_ID || t.mod === CAN_ID) {
      const k = hget(TAG_ARG, t.name);
      if (k !== undefined && idOvNode !== c.args[k]) {
        const v = ev(c.args[k], env);
        if (isTagId(v)) return forTag(c, env, k, v);
        const pn = idOvNode,
          pv = idOv;
        idOvNode = c.args[k];
        idOv = rid(v); // 계산한 id 를 idArg 가 그대로 씀 (다시 계산하지 않음)
        try {
          return callFn(c, env);
        } finally {
          idOvNode = pn;
          idOv = pv;
        }
      }
    }
    if (t.mod === MAG_ID) {
      // 이미지 · 텍스쳐
      if (t.name === 'importFolder') {
        // 폴더 안 파일마다 importFile (이름 = 확장자를 뺀 파일 이름)
        for (const [nm, path] of c.folderFiles) {
          imgAlias.set(nm, path);
          if (AUD_RE.test(path)) sndBuf(path);
          else if (IMG_RE.test(path)) imgOf(path, c);
        }
        io.sys && io.sys(`📁 importFolder: ${c.folderFiles.length}개 — ${c.folderFiles.map(x => x[0]).join(', ')}`);
        return;
      }
      if (t.name === 'importFile') {
        // 경로에 이름만 붙임 (기다리지 않음) — 이후 그 이름이 곧 그 경로
        const id = String(ev(c.saveAs, env));
        if (!id) throw rt('이름(id)이 비어 있습니다', c.saveAs);
        imgAlias.set(id, c.imgPath);
        if (AUD_RE.test(c.imgPath)) sndBuf(c.imgPath);
        else if (IMG_RE.test(c.imgPath)) imgOf(c.imgPath, c); // 쓸 수 있게 미리 읽기 시작
        return;
      }
      if (t.name === 'setasTexture') {
        // 이미지의 [x1, y1]~[x2, y2] 를 텍스쳐로 — 이름은 save as
        const img = String(ev(c.args[0], env)),
          a = ev(c.args[1], env),
          b = ev(c.args[2], env),
          id = String(ev(c.saveAs, env));
        if (!id) throw rt('이름(id)이 비어 있습니다', c.saveAs);
        const path = imgAlias.get(img);
        if (!path || !IMG_RE.test(path))
          throw rt(
            `'${img}' 은(는) 이미지 이름이 아닙니다 (mag.importFile("경로") save as ("${img}"); 로 먼저 이름을 붙이세요)`,
            c.args[0],
          );
        const tx = imgOf(path, c),
          [x1, y1] = a.d,
          [x2, y2] = b.d;
        if (
          tx.w &&
          (Math.min(x1, x2) < 0 || Math.min(y1, y2) < 0 || Math.max(x1, x2) > tx.w || Math.max(y1, y2) > tx.h)
        )
          throw rt(
            `텍스쳐 범위 [${x1}, ${y1}] ~ [${x2}, ${y2}] 이(가) 이미지 크기 ${tx.w} × ${tx.h} 를 벗어났습니다`,
            c,
          );
        if (x1 === x2 || y1 === y2) throw rt('텍스쳐 범위의 가로나 세로가 0 입니다', c);
        texDefs.set(id, { img, path, x1, y1, x2, y2, n: c });
        return;
      }
      if (t.name === 'setasAnime') {
        // 텍스쳐들을 ms 간격으로 이어 애니메이션
        const L = ev(c.args[0], env),
          ms = +ev(c.args[1], env),
          id = String(ev(c.args[2], env));
        if (!id) throw rt('이름(id)이 비어 있습니다', c.args[2]);
        if (!L.items.length) throw rt('애니메이션에 넣을 텍스쳐가 없습니다 (리스트가 비어 있음)', c.args[0]);
        if (!(ms >= 1)) throw rt(`프레임마다 기다리는 시간은 1ms 이상이어야 합니다 (받은 값: ${ms})`, c.args[1]);
        for (const f of L.items) {
          if (typeof f !== 'string')
            throw rt(`애니메이션의 프레임은 텍스쳐 id 문자열입니다 (받은 값: ${fmtAny(f)})`, c.args[0]);
          if (!texDefs.has(f))
            throw rt(
              `텍스쳐 '${f}' 이(가) 없습니다 (mag.setasTexture("이미지", [x1, y1], [x2, y2]) save as ("${f}"); 로 먼저 만드세요)`,
              c.args[0],
            );
        }
        animes.set(id, { frames: L.items.slice(), ms });
        return;
      }
      if (t.name === 'rotateTexture') {
        // mag.rotateTexture("id", 각도); — 텍스쳐만 그 각도만큼 더 돌림 (시계 반대 방향 + · 오브젝트 · 모양은 그대로 · 밖으로 나간 모서리는 잘림 · 빈 곳은 투명)
        const o = objOf(idArg(c, 0, env), c);
        if (o.kind === 'text' || o.kind === 'none')
          throw rt(
            `'${o.id}' 은(는) ${o.kind === 'text' ? '글자' : '보이지 않는'} 오브젝트라 텍스쳐를 입힐 수 없습니다 (사각형 · 원 · 다각형만)`,
            c,
          );
        const a = +ev(c.args[1], env);
        if (!isFinite(a)) throw rt('각도가 수가 아닙니다', c.args[1]);
        let r = ((o.texRot || 0) + a) % 360;
        if (r < 0) r += 360;
        if (Math.abs(r) < 1e-9 || Math.abs(r - 360) < 1e-9) r = 0;
        if (r !== (o.texRot || 0)) {
          o.texRot = r;
          redraw();
        }
        return;
      }
      if (t.name === 'wearTexture' || t.name === 'applyAnime' || t.name === 'runAnime' || t.name === 'breakAnime') {
        const o = objOf(idArg(c, 0, env), c);
        if (o.kind === 'text' || o.kind === 'none')
          throw rt(
            `'${o.id}' 은(는) ${o.kind === 'text' ? '글자' : '보이지 않는'} 오브젝트라 텍스쳐를 입힐 수 없습니다 (사각형 · 원 · 다각형만)`,
            c,
          );
        if (t.name === 'breakAnime') {
          animeStop(o);
          return;
        } // 지금 프레임에서 멈춤 (그 텍스쳐 그대로)
        if (t.name === 'wearTexture') {
          // 텍스쳐 입히기 (애니메이션은 멈춤) · "" = 벗기기
          animeStop(o);
          const tid = String(ev(c.args[1], env));
          if (!tid) {
            if (o.texture) {
              texOff(o);
              delete o.texture;
              redraw();
            }
            return;
          }
          if (!texDefs.has(tid))
            throw rt(
              `텍스쳐 '${tid}' 이(가) 없습니다 (mag.setasTexture("이미지", [x1, y1], [x2, y2]) save as ("${tid}"); 로 먼저 만드세요)`,
              c.args[1],
            );
          showTex(o, tid, c);
          return;
        }
        const aid = String(ev(c.args[1], env)),
          sp = t.name === 'runAnime' ? +ev(c.args[2], env) : 1; // applyAnime = 1 배속
        if (!animes.has(aid))
          throw rt(
            `애니메이션 '${aid}' 이(가) 없습니다 (mag.setasAnime([...], ms, "${aid}"); 로 먼저 만드세요)`,
            c.args[1],
          );
        if (!(sp > 0)) throw rt(`배속은 0 보다 커야 합니다 (받은 값: ${sp})`, c.args[2]);
        if (o.an)
          o.an.next = { id: aid, sp }; // 재생 중이면 지금 것이 끝난 뒤 바뀜
        else animeStart(o, aid, sp, performance.now(), c);
        return;
      }
      // setObjTexture("id", "파일id", [x1, y1], [x2, y2]) — 이미지의 그 부분을 오브젝트에 입힘 (색은 #ffffff → 색 효과)
      const o = objOf(idArg(c, 0, env), c),
        tid = String(ev(c.args[1], env)),
        a = ev(c.args[2], env),
        b = ev(c.args[3], env);
      if (o.kind === 'text' || o.kind === 'none')
        throw rt(
          `'${o.id}' 은(는) ${o.kind === 'text' ? '글자' : '보이지 않는'} 오브젝트라 텍스쳐를 입힐 수 없습니다 (사각형 · 원 · 다각형만)`,
          c,
        );
      if (!tid) {
        if (o.texture) {
          texOff(o);
          delete o.texture;
          redraw();
        }
        return;
      } // "" = 텍스쳐 벗기기
      const path = imgAlias.get(tid);
      if (!path || !IMG_RE.test(path))
        throw rt(
          `'${tid}' 은(는) 이미지 이름이 아닙니다 (mag.importFile("경로") save as ("${tid}"); 로 먼저 이름을 붙이세요)`,
          c.args[1],
        );
      const tx = imgOf(path, c);
      const [x1, y1] = a.d,
        [x2, y2] = b.d;
      if (tx.w && (Math.min(x1, x2) < 0 || Math.min(y1, y2) < 0 || Math.max(x1, x2) > tx.w || Math.max(y1, y2) > tx.h))
        throw rt(`텍스쳐 범위 [${x1}, ${y1}] ~ [${x2}, ${y2}] 이(가) 이미지 크기 ${tx.w} × ${tx.h} 를 벗어났습니다`, c);
      if (x1 === x2 || y1 === y2) throw rt('텍스쳐 범위의 가로나 세로가 0 입니다', c);
      texOff(o);
      o.texture = { ref: tx, id: tid, path, x1, y1, x2, y2 };
      o.color = '#ffffff';
      redraw(); // 그림은 다 읽히면 나타남
      return;
    }
    if (t.mod === CAN_ID) {
      // 버튼 · 장면
      if (t.name === 'setInputBox') {
        // 입력칸 — UI 사각형 + o.inb (글자는 화면 쪽 숨지 않은 입력 요소가 받음)
        if (!objOn) throw rt(NOOBJ, c);
        const id = idArg(c, 2, env);
        if (!id) throw rt('입력칸 id 가 비어 있습니다', c.args[2]);
        const pos = matCopy(ev(c.args[0], env)),
          scale = matCopy(ev(c.args[1], env)),
          ph = String(ev(c.args[3], env)),
          color = parseColor(ev(c.args[4], env), c.args[4]);
        if (!(scale.d[0] > 0 && scale.d[1] > 0)) throw rt('입력칸 크기 [w, h] 는 0 보다 커야 합니다', c.args[1]);
        const old = objects.get(id);
        if (old && old.inb && old.kind === 'rect') {
          old.pos = pos;
          old.scale = scale;
          old.color = color;
          old.inb.ph = ph;
          redraw();
          return;
        }
        const no = keepRel(old, { id, kind: 'rect', pos, scale, color, vel: velNew(old) });
        no.inb = {
          text: '',
          ph,
          mode: 'text',
          max: 0,
          done: 0,
          foc: false,
          ord: ++inbOrd,
          size: 0,
          tcol: null,
          rev: 0,
        };
        camName(id, c);
        objects.set(id, no);
        uiTree(no);
        redraw();
        if (!old) born(no, c);
        return;
      }
      if (
        t.name === 'setInputMode' ||
        t.name === 'setInputMax' ||
        t.name === 'setInputText' ||
        (t.name === 'focusInput' && ev(c.args[0], env) !== '')
      ) {
        const id = idArg(c, 0, env),
          o = objects.get(id);
        if (!o) throw rt(`입력칸 '${id}' 이(가) 없습니다 (먼저 can.setInputBox(…, "${id}", …);)`, c.args[0]);
        if (!o.inb) throw rt(`'${id}' 은(는) 입력칸이 아닙니다 (먼저 can.setInputBox(…, "${id}", …);)`, c.args[0]);
        const b = o.inb;
        if (t.name === 'setInputMode') {
          const m = String(ev(c.args[1], env));
          if (!['text', 'number', 'password', 'multi'].includes(m))
            throw rt(
              `입력칸 종류는 "text" · "number" · "password" · "multi" 중 하나입니다 (받은 값: "${m}")`,
              c.args[1],
            );
          b.mode = m;
          b.rev++;
        } else if (t.name === 'setInputMax') {
          const n = +ev(c.args[1], env);
          if (!(n >= 0) || n !== Math.floor(n))
            throw rt(`최대 글자 수는 0 이상의 정수입니다 (받은 값: ${n})`, c.args[1]);
          b.max = n;
          if (n > 0) b.text = [...b.text].slice(0, n).join('');
          b.rev++;
        } else if (t.name === 'setInputText') {
          b.text = inbFilter(b, String(ev(c.args[1], env)));
          b.rev++;
        } else {
          for (const x of objects.values()) if (x.inb) x.inb.foc = false;
          b.foc = true;
          b.focReq = 1;
        }
        redraw();
        return;
      }
      if (t.name === 'focusInput') {
        for (const x of objects.values())
          if (x.inb && x.inb.foc) {
            x.inb.foc = false;
            x.inb.focReq = -1;
          }
        redraw();
        return;
      }
      if (t.name === 'bindInput') {
        // 버튼을 누르고 있는 동안 그 키를 누른 것으로 (jaw.isKeyInput) — 버튼이 아니면 버튼으로 만듦
        const o = objOf(idArg(c, 0, env), c),
          k = keyCanon(ev(c.toExpr, env));
        if (!o.btn) {
          o.btn = true;
          o.relSeen = o.relSeenR = performance.now();
          o.btnSeen = [o.relSeen, o.relSeen];
        }
        for (const set of keyBinds.values()) set.delete(o.id); // 버튼 하나에 키 하나 ("" = 풀기)
        if (k) {
          if (!keyBinds.has(k)) keyBinds.set(k, new Set());
          keyBinds.get(k).add(o.id);
        }
        return;
      }
      if (t.name === 'setUi') {
        // 카메라에 고정: 이후 위치 = 화면 좌표 (카메라 · 배율과 상관없이 · 맨 위에 그림 · 충돌 · 트리거 없음)
        uiTree(objOf(idArg(c, 0, env), c));
        redraw();
        return; // 자식(과 그 자식)도 같이 UI
      }
      if (t.name === 'setasButton') {
        // 이후 can.obj.id.IsButtonClicked 로 클릭 확인 (그 전의 클릭은 세지 않음)
        const o = objOf(idArg(c, 0, env), c);
        if (!o.btn) {
          o.btn = true;
          o.relSeen = o.relSeenR = performance.now();
          o.btnSeen = [o.relSeen, o.relSeen];
        }
        return;
      }
      if (t.name === 'setUpScene') {
        if (sceneOn) return;
        sceneOn = true;
        curScene = 0;
        sceneN = 0;
        sceneNameOf.set(0, '');
        for (const o of objects.values()) if (!o.scenes) o.scenes = new Set(o.spk ? ['*'] : [0]); // 이미 있는 오브젝트는 처음 장면에
        io.sys && io.sys('Canvas: 장면 기능 활성화');
        return;
      }
      if (!sceneOn) throw rt(NOSCENE, c);
      if (t.name === 'closeScene') {
        // 팝업 장면 닫기 → 멈춰 둔 장면이 그 상태에서 다시 시작
        if (!popStack.length)
          throw rt('열려 있는 팝업 장면이 없습니다 (can.popupScene("장면"); 으로 연 장면만 닫을 수 있습니다)', c);
        const f = popStack.pop();
        io.sys && io.sys('⧉ 팝업 장면 닫음 → ' + (sceneNameOf.get(f.scene) || '처음 장면'));
        popClose(f, true);
        redraw();
        physStart();
        return;
      }
      const nm = c.canObj ? null : String(ev(c.args[0], env));
      if (nm !== null && (!nm || nm === '*'))
        throw rt(`장면 이름이 올바르지 않습니다 (비어 있거나 '*'): "${nm}"`, c.args[0]);
      switch (t.name) {
        case 'nameScene': {
          // 지금 장면에 이름 붙이기
          const old = sceneNameOf.get(curScene);
          if (old === nm) return;
          if (sceneByName.has(nm)) throw rt(`장면 이름 '${nm}' 은(는) 이미 다른 장면이 쓰고 있습니다`, c.args[0]);
          leaveScene();
          if (old) sceneByName.delete(old);
          sceneByName.set(nm, curScene);
          sceneNameOf.set(curScene, nm);
          runSceneCode(nm);
          return;
        }
        case 'popupScene': {
          // 지금 장면을 멈춰 두고 그 장면을 엶 — can.closeScene(); 으로 닫으면 멈춘 그 상태에서 다시 시작 · 부른 코드는 닫힌 뒤 다음 줄
          if (!sceneByName.has(nm))
            throw rt(
              `장면 '${nm}' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)`,
              c.args[0],
            );
          const k = sceneByName.get(nm);
          if (k === curScene) throw rt(`장면 '${nm}' 은(는) 지금 장면입니다 — 다른 장면을 팝업으로 여세요`, c.args[0]);
          if (popStack.some(f => f.scene === k))
            throw rt(`장면 '${nm}' 은(는) 이미 팝업 아래에 멈춰 있습니다`, c.args[0]);
          const f = popOpen(k, nm);
          return popWait(() => f.closed, env.tk);
        }
        case 'setScene': {
          // 새 장면 만들기 (이동은 sendtoScene)
          if (sceneByName.has(nm)) throw rt(`장면 '${nm}' 은(는) 이미 있습니다`, c.args[0]);
          const k = ++sceneN;
          sceneByName.set(nm, k);
          sceneNameOf.set(k, nm);
          return;
        }
        case 'sendtoScene': {
          // 장면 이동: 그 장면에 있을 수 있는 오브젝트만 보이고 움직임
          if (!sceneByName.has(nm))
            throw rt(
              `장면 '${nm}' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)`,
              c.args[0],
            );
          const k = sceneByName.get(nm);
          if (k === curScene) return;
          popAll(); // 열려 있던 팝업과 멈춰 둔 장면은 버림
          leaveScene();
          curScene = k;
          camDefault();
          io.sys && io.sys('→ 장면 ' + nm);
          redraw();
          physStart();
          runSceneCode(nm);
          return;
        }
        case 'setExistableScene': {
          // can.obj.setExistableScene("장면", "id") — 여러 번 쓰면 여러 장면 · "*" = 모든 장면
          const sn = String(ev(c.args[0], env)),
            o = objOf(idArg(c, 1, env), c);
          if (!sn) throw rt('장면 이름이 비어 있습니다', c.args[0]);
          if (sn !== '*' && !sceneByName.has(sn))
            throw rt(
              `장면 '${sn}' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)`,
              c.args[0],
            );
          (o.scenes || (o.scenes = new Set([curScene]))).add(sn === '*' ? '*' : sceneByName.get(sn));
          redraw();
          physStart();
          return;
        }
      }
      return;
    }
    if (t.mod === SND_ID) {
      // soundMaster
      const sid = String(ev(c.args[0], env));
      if (!sid) throw rt('스피커 id 가 비어 있습니다', c.args[0]);
      if (t.name === 'setSpeaker') {
        // 스피커 = 보이지 않는 오브젝트 (id "spk.이름") · 만든 장면에 있음
        if (/[<>.]/.test(sid)) throw rt(`스피커 이름에는 < > . 를 쓸 수 없습니다: "${sid}"`, c.args[0]);
        if (snd.spk.has(sid) && objects.has('spk.' + sid)) return;
        const oid = 'spk.' + sid;
        if (!objects.has(oid)) {
          const o = {
            id: oid,
            kind: 'none',
            spk: true,
            pos: { r: 1, c: 2, d: [0, 0] },
            scale: { r: 1, c: 2, d: [0, 0] },
            color: '#000',
            vel: { r: 1, c: 2, d: [0, 0] },
          };
          objects.set(oid, o);
          born(o, c);
          if (sceneOn) o.scenes = new Set(['*']);
        } // 기본: 모든 장면
        if (!snd.spk.has(sid))
          snd.spk.set(sid, { id: sid, oid, v: 255, fin: 0, fout: 0, obj: null, voices: new Set(), gen: 0 });
        spatial();
        return;
      }
      const k = spkOf(sid, c.args[0]);
      switch (t.name) {
        case 'playSfx': {
          const pa = sndPath(String(ev(c.args[1], env)), c.args[1]),
            ms = +ev(c.args[2], env);
          sndPlay(k, pa, ms, -1);
          return;
        }
        case 'repeatingPlay': {
          const pa = sndPath(String(ev(c.args[1], env)), c.args[1]),
            n = ev(c.args[2], env) | 0;
          if (n < 0) throw rt(`반복 횟수는 0 (무한) 이상이어야 합니다 (받은 값: ${n})`, c.args[2]);
          sndPlay(k, pa, 0, n);
          return;
        }
        case 'repeatPart':
        case 'repatPart':
        case 'introPart': {
          // 시작 ms ~ 끝 ms 구간을 무한 반복 (introPart 는 처음부터 재생한 뒤) (끝이 음수면 소리 끝까지) — break 로 끔
          const pa = sndPath(String(ev(c.args[1], env)), c.args[1]),
            a = ev(c.args[2], env) | 0,
            e = ev(c.args[3], env) | 0;
          if (a < 0) throw rt(`시작 지점은 0 이상이어야 합니다 (받은 값: ${a})`, c.args[2]);
          if (e >= 0 && e <= a)
            throw rt(
              `끝 지점은 시작 지점보다 뒤여야 합니다 (받은 값: ${a} ~ ${e}) — 끝을 음수로 하면 소리 끝까지`,
              c.args[3],
            );
          sndPlay(k, pa, 0, 0, [a, e, t.name === 'introPart']);
          return;
        }
        case 'setVol': {
          // 0 ~ 255 · 페이드가 있으면 그 시간 동안 천천히
          const v = Math.max(0, Math.min(255, ev(c.args[1], env) | 0));
          if (v === k.v) return;
          const up = v > k.v;
          k.v = v;
          if (k.vol && snd.ctx) {
            const t0 = snd.ctx.currentTime,
              f = (up ? k.fin : k.fout) / 1000;
            k.vol.gain.cancelScheduledValues(t0);
            if (f > 0) {
              k.vol.gain.setValueAtTime(k.vol.gain.value, t0);
              k.vol.gain.linearRampToValueAtTime(v / 255, t0 + f);
            } else k.vol.gain.value = v / 255;
          }
          return;
        }
        case 'break':
          sndBreak(k, c.args.length > 1 && ev(c.args[1], env) !== 0);
          return; // 두 번째 값이 true 면 페이드 아웃 무시 (바로 끔)
        case 'setFadein':
        case 'setFadeout': {
          const ms = ev(c.args[1], env) | 0;
          if (ms < 0) throw rt(`페이드 시간은 0 이상이어야 합니다 (받은 값: ${ms})`, c.args[1]);
          if (t.name === 'setFadein') k.fin = ms;
          else k.fout = ms;
          return;
        }
        case 'belongtoScene': {
          // sou.spk.스피커.belongtoScene("장면") — 그 장면에서만 들림 ("*" = 모든 장면)
          if (!sceneOn) throw rt(NOSCENE, c);
          const sn = String(ev(c.args[1], env)),
            so = objects.get(k.oid);
          if (!sn) throw rt('장면 이름이 비어 있습니다', c.args[1]);
          if (sn !== '*' && !sceneByName.has(sn))
            throw rt(
              `장면 '${sn}' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)`,
              c.args[1],
            );
          if (so) so.scenes = new Set([sn === '*' ? '*' : sceneByName.get(sn)]);
          spatial();
          return;
        }
        case 'belongto': {
          // sou.spk.스피커.belongto("오브젝트") — 스피커가 그 오브젝트로 가서 자식이 됨 (따라감 · 꺼지면 같이 꺼짐) · "" = 풀기
          const tid = String(ev(c.args[1], env)),
            so = objects.get(k.oid);
          if (so && so.parent && kids.has(so.parent)) kids.get(so.parent).delete(so.id);
          if (so) delete so.parent;
          if (tid) {
            const g = objOf(tid, c.args[1]);
            if (g.spk || g.cam) throw rt(`스피커는 오브젝트에만 귀속됩니다 ('${g.id}')`, c.args[1]);
            if (so) {
              movePos(so, g.pos.d[0], g.pos.d[1]);
              so.parent = g.id;
              if (!kids.has(g.id)) kids.set(g.id, new Set());
              kids.get(g.id).add(so.id);
            }
          }
          k.obj = tid || null;
          spatial();
          return;
        }
      }
      return;
    }
    if (t.mod === CAM_ID) {
      // SeongBin
      if (t.name === 'setUpCam') {
        if (!camOn) {
          camOn = true;
          camDefault();
          io.sys && io.sys('SeongBin: 카메라 기능 활성화 (cam.default)');
          redraw();
        }
        return;
      }
      if (!camOn) throw rt('카메라 기능이 꺼져 있습니다 — 먼저 seo.setUpCam(); 을 실행하세요', c);
      if (!objOn) throw rt(NOOBJ, c);
      const nm = String(ev(c.args[0], env));
      if (!nm || /[<>.]/.test(nm))
        throw rt(`카메라 이름이 올바르지 않습니다 (비어 있거나 < > . 이 들어감): "${nm}"`, c.args[0]);
      const id = 'cam.' + nm;
      if (t.name === 'setCam') {
        // 카메라 = 보이지 않는 오브젝트 (지금 장면에 있음) · 장면의 첫 카메라가 메인
        if (objects.has(id)) throw rt(`카메라 '${nm}' 은(는) 이미 있습니다`, c.args[0]);
        const o = {
          id,
          kind: 'none',
          cam: true,
          zoom: 1,
          pos: { r: 1, c: 2, d: [0, 0] },
          scale: { r: 1, c: 2, d: [0, 0] },
          color: '#000',
          vel: { r: 1, c: 2, d: [0, 0] },
        };
        objects.set(id, o);
        camOrder.push(id);
        born(o, c);
        redraw();
        return;
      }
      const o = objects.get(id);
      if (!o || !o.cam) throw rt(`카메라 '${nm}' 이(가) 없습니다 (seo.setCam("${nm}"); 으로 먼저 만드세요)`, c.args[0]);
      switch (t.name) {
        case 'setMainCamas':
          camMain.set(sceneKey(), id);
          redraw();
          return;
        case 'setZoom': {
          const z = +ev(c.args[1], env);
          if (!(z > 0)) throw rt(`배율은 0 보다 커야 합니다 (받은 값: ${z})`, c.args[1]);
          if (o.zoom !== z) {
            o.zoom = z;
            redraw();
          }
          return;
        }
        case 'moveCamto': {
          // [x, y] 로 ms 동안 (끝날 때까지 기다림 · for 가 없으면 바로)
          let to;
          curObj = o;
          try {
            to = matCopy(ev(c.args[1], env));
          } finally {
            curObj = null;
          }
          const ms = c.forExpr ? ev(c.forExpr, env) : 0;
          if (ms < 0) throw rt(`이동 시간은 0 이상이어야 합니다 (받은 값: ${ms})`, c.forExpr);
          if (o.follow) delete o.follow; // 옮기면 따라가기는 풀림
          if (ms === 0) {
            setMat(o, 'pos', to);
            return;
          }
          return moveAnim(o, to, ms);
        }
        case 'follow': {
          const tid = String(ev(c.args[1], env)),
            g = objOf(tid, c.args[1]);
          if (g.cam) throw rt(`카메라는 다른 카메라를 따라갈 수 없습니다 ('${g.id}')`, c.args[1]);
          o.follow = g.id;
          physStart();
          redraw();
          return;
        }
        case 'followOut':
          delete o.follow;
          return;
      }
      return;
    }
    if (t.mod === COL_ID) {
      if (t.name === 'setLink') return setLink(c, env);
      if (t.name === 'setMaterial') return matSet(c, env);
      if (t.name === 'setObjMaterialAs') {
        const o = objOf(idArg(c, 0, env), c),
          m = matOf(c, env, 1);
        o.cFric = m.f;
        o.cFricSet = 1;
        o.cDens = m.d;
        o.cMassSet = 0;
        if (o.col) o.col.e = m.e;
        else o.colE = m.e;
        softAttach(o, m);
        return;
      }
      if (t.name === 'setCenter' || t.name === 'setMassCenter') {
        // 무게 중심 (콜라이더 가운데 기준 · 돌리기 전 좌표) — 정하면 회전 물리가 켜짐
        const o = objOf(idArg(c, 0, env), c);
        let v;
        curObj = o;
        try {
          v = ev(c.args[1], env);
        } finally {
          curObj = null;
        }
        if (!o.col) throw rt(`'${o.id}' 에 콜라이더가 없습니다 (col.setCollider 로 먼저 붙이십시오)`, c);
        o.cCom = [v.d[0], v.d[1]];
        o.cRot = 1;
        physKick(o);
        return;
      }
      if (t.name === 'setSpin') {
        const o = objOf(idArg(c, 0, env), c),
          w = +ev(c.args[1], env);
        if (!Number.isFinite(w)) throw rt('각속도가 수가 아닙니다', c.args[1]);
        o.angVel = w * D2R;
        physKick(o);
        return;
      }
      if (t.name === 'setMass') {
        const o = objOf(idArg(c, 0, env), c),
          m = +ev(c.args[1], env);
        if (!(m > 0) || !Number.isFinite(m)) throw rt(`질량은 0 보다 커야 합니다 (받은 값: ${fmtAny(m)})`, c.args[1]);
        o.cMass = m;
        o.cMassSet = 1;
        return;
      }
      if (t.name === 'push') {
        // 충격량 (질량 × 속도) — 무거우면 덜 움직임
        const o = objOf(idArg(c, 0, env), c);
        let J;
        curObj = o;
        try {
          J = ev(c.args[1], env);
        } finally {
          curObj = null;
        }
        if (o.anchored) return;
        const im = o.col ? colInvM(o, 1) : 1;
        o.vel = { r: 1, c: 2, d: [o.vel.d[0] + J.d[0] * im, o.vel.d[1] + J.d[1] * im] };
        physKick(o);
        return;
      }
      if (t.name === 'setVelocity') {
        const o = objOf(idArg(c, 0, env), c);
        let v;
        curObj = o;
        try {
          v = ev(c.args[1], env);
        } finally {
          curObj = null;
        } // 행렬 안의 obj.Xvel · obj.Yvel = 지금 속도
        o.vel = { r: 1, c: 2, d: [v.d[0], v.d[1]] };
        physKick(o);
      } else if (t.name === 'setVelocityX' || t.name === 'setVelocityY') {
        // 속도의 한 방향만 바꿈 (다른 방향은 그대로)
        const o = objOf(idArg(c, 0, env), c),
          k = t.name === 'setVelocityX' ? 0 : 1;
        let v;
        curObj = o;
        try {
          v = +ev(c.args[1], env);
        } finally {
          curObj = null;
        } // 값 안의 obj.Xvel · obj.Yvel = 지금 속도
        if (!Number.isFinite(v)) throw rt(`속도가 숫자가 아닙니다 (받은 값: ${v})`, c.args[1]);
        const d = o.vel.d.slice();
        d[k] = v;
        o.vel = { r: 1, c: 2, d };
        physKick(o);
      } else if (t.name === 'setAnchor') {
        // 묶어두기: true 면 속도를 0 으로 하고 속도로는 움직이지 않음
        const o = objOf(idArg(c, 0, env), c),
          on = ev(c.args[1], env) !== 0;
        o.anchored = on;
        if (on) o.vel = { r: 1, c: 2, d: [0, 0] };
        else physKick(o);
      } else if (t.name === 'setCollider' || t.name === 'setColider') {
        // ([x, y], [가로, 세로], "id", 탄성계수, 중력) — [x, y] 는 콜라이더 가운데의 화면 좌표 · id 오브젝트가 있으면 거기 붙음 (그 간격대로 따라감),
        // 없으면 보이지 않는 콜라이더 오브젝트를 그 위치에 만듦 (벽 · 바닥)
        if (!objOn) throw rt(NOOBJ, c);
        const pos = ev(c.args[0], env),
          size = ev(c.args[1], env),
          id = idArg(c, 2, env),
          e = +ev(c.args[3], env),
          grav = ev(c.args[4], env) !== 0;
        if (!id) throw rt('콜라이더 id 가 비어 있습니다', c.args[2]);
        if (!(e >= 0 && e <= 1)) throw rt(`탄성계수는 0 ~ 1 사이입니다 (받은 값: ${e})`, c.args[3]);
        let o = objects.get(id);
        if (o)
          o.col = { off: [pos.d[0] - o.pos.d[0], pos.d[1] - o.pos.d[1]], size: [size.d[0], size.d[1]], e, grav }; // [x, y] = 화면 좌표 → 오브젝트와의 간격으로 기억
        else {
          o = {
            id,
            kind: 'none',
            pos: matCopy(pos),
            scale: matCopy(size),
            color: '#000',
            vel: { r: 1, c: 2, d: [0, 0] },
            col: { off: [0, 0], size: [size.d[0], size.d[1]], e, grav },
          };
          camName(id, c);
          objects.set(id, o);
          born(o, c);
        }
        colOn = true;
        physKick(o);
        redraw();
      } else if (t.name === 'setGravity') {
        const f = +ev(c.args[0], env);
        if (!Number.isFinite(f)) throw rt(`중력 값이 숫자가 아닙니다 (받은 값: ${f})`, c.args[0]);
        gravScale = f;
        for (const o of objects.values())
          if (o.col && o.col.grav) {
            physStart();
            break;
          }
      } else if (t.name === 'setTrigger') {
        // ([x, y], [가로, 세로], "id", hold) — 충돌 없는 판정 영역. id 오브젝트가 있으면 붙고, 없으면 보이지 않는 트리거를 만듦
        if (!objOn) throw rt(NOOBJ, c);
        const pos = ev(c.args[0], env),
          size = ev(c.args[1], env),
          id = idArg(c, 2, env),
          hold = ev(c.args[3], env) !== 0;
        if (!id) throw rt('트리거 id 가 비어 있습니다', c.args[2]);
        let o = objects.get(id);
        if (o)
          o.trig = { off: [pos.d[0] - o.pos.d[0], pos.d[1] - o.pos.d[1]], size: [size.d[0], size.d[1]], hold }; // [x, y] = 화면 좌표
        else {
          o = {
            id,
            kind: 'none',
            pos: matCopy(pos),
            scale: matCopy(size),
            color: '#000',
            vel: { r: 1, c: 2, d: [0, 0] },
            trig: { off: [0, 0], size: [size.d[0], size.d[1]], hold },
          };
          camName(id, c);
          objects.set(id, o);
          o.nw = 1;
        }
        o.isTrig = 0;
        o.trigId = '';
        trigOn = true;
        checkTriggers();
        redraw();
        if (o.nw) {
          delete o.nw;
          born(o, c);
        }
      } else if (t.name === 'setColliderVisible') {
        if (io.dis && io.dis.showColliders) io.dis.showColliders(ev(c.args[0], env) !== 0);
        redraw();
      }
      return;
    }
    if (t.mod === DIS_ID) {
      if (c.oje && ojeOn) {
        const r = ojeCall(c, env, t.name);
        if (r !== OJE_NO) return r;
      }
      switch (t.name) {
        case 'setDisplay':
          disOn = true;
          if (io.dis) io.dis.open();
          return;
        case 'waitF':
          return waitFrames(ev(c.args[0], env), env.tk, env); // 화면 프레임 n 개만큼 기다림
        case 'setLink':
          return setLink(c, env);
        case 'escParent': {
          // 부모 상속 해제 — 이 오브젝트가 부모에게서 떨어짐 (위치는 그대로)
          const o = objOf(idArg(c, 0, env), c);
          if (o.parent) {
            if (kids.has(o.parent)) kids.get(o.parent).delete(o.id);
            delete o.parent;
          }
          return;
        }
        case 'splitParent': {
          // 부모의 가정해체 — 이 오브젝트의 자식을 모두 떼어냄 (자식 위치는 그대로)
          const o = objOf(idArg(c, 0, env), c);
          for (const k of kids.get(o.id) || []) {
            const ch = objects.get(k);
            if (ch && ch.parent === o.id) delete ch.parent;
          }
          kids.delete(o.id);
          return;
        }
        case 'setObjPlg': {
          // 다각형: 꼭짓점 3 · 4개 (세계 좌표) — 위치 = 꼭짓점을 감싸는 사각형의 가운데 · Scale = 그 크기
          if (!objOn) throw rt(NOOBJ, c);
          const nv = c.args.length - 2,
            id = idArg(c, nv, env);
          if (!id) throw rt('오브젝트 id 가 비어 있습니다', c.args[nv]);
          curObj = objects.get(id) || null;
          let vs, color;
          try {
            vs = c.args.slice(0, nv).map(a => ev(a, env).d.slice());
            color = parseColor(ev(c.args[nv + 1], env), c.args[nv + 1]);
          } finally {
            curObj = null;
          }
          const xs = vs.map(v => v[0]),
            ys = vs.map(v => v[1]),
            x0 = Math.min(...xs),
            x1 = Math.max(...xs),
            y0 = Math.min(...ys),
            y1 = Math.max(...ys);
          const cx = (x0 + x1) / 2,
            cy = (y0 + y1) / 2,
            w = x1 - x0,
            h = y1 - y0;
          const pos = { r: 1, c: 2, d: [cx, cy] },
            scale = { r: 1, c: 2, d: [w, h] },
            old = objects.get(id);
          const pts = vs.map(v => [v[0] - cx, v[1] - cy]);
          if (
            old &&
            old.kind === 'poly' &&
            old.color === color &&
            sameMat(old.pos, pos) &&
            sameMat(old.scale, scale) &&
            old.pts.length === pts.length &&
            old.pts.every((q, i) => q[0] === pts[i][0] && q[1] === pts[i][1])
          )
            return; // 같으면 그대로 (매 프레임 불러도 가벼움)
          const no = keepRel(old, {
            id,
            kind: 'poly',
            pos,
            scale,
            color,
            vel: velNew(old),
            pts: vs.map(v => [v[0] - cx, v[1] - cy]),
            pbase: [w || 1, h || 1],
          });
          camName(id, c);
          objects.set(id, no);
          redraw();
          if (!old) born(no, c);
          return;
        }
        case 'setObjFan':
        case 'setFanAngle':
        case 'setFanPivot': {
          // 부채꼴: ([x, y] = 꼭짓점, "id", 반지름, 벌어진 각 0 ~ 360, 가운데 방향 (0 = 오른쪽 · 90 = 위), 색)
          const fanPts = o => {
            const r = o.pbase[0] / 2,
              a = o.fan[1],
              c0 = ((o.fan[2] - a / 2) * Math.PI) / 180,
              k = Math.max(2, Math.ceil(a / 5)),
              p = [[0, 0]];
            for (let i = 0; i <= k; i++) {
              const t = c0 + (((a * Math.PI) / 180) * i) / k;
              p.push([r * Math.cos(t), r * Math.sin(t)]);
            }
            o.pts = p;
          };
          if (c.name !== 'setObjFan') {
            const o = objOf(idArg(c, 0, env), c),
              v = +ev(c.args[1], env);
            if (!o.fan) throw rt(`'${o.id}' 은(는) 부채꼴 (dis.setObjFan) 이 아닙니다`, c.args[0]);
            if (!isFinite(v)) throw rt('각도가 수가 아닙니다', c.args[1]);
            if (c.name === 'setFanAngle' && (v < 0 || v > 360))
              throw rt(`벌어진 각은 0 ~ 360 이어야 합니다 (받은 값: ${v})`, c.args[1]);
            let ez = 0;
            if (c.args.length >= 3) {
              ez = +ev(c.args[2], env);
              if (!(ez >= 0 && ez <= 6 && ez === Math.trunc(ez)))
                throw rt(`${c.name} 의 이징 종류는 0 ~ 6 입니다 (0 = 이징 없음 · 받은 값: ${fmtAny(ez)})`, c.args[2]);
            }
            const ms = tweenMs(c, env),
              pr = c.name === 'setFanAngle' ? 'fanA' : 'fanP';
            o.fanPts = fanPts;
            if (ms > 0) return tween(o, pr, [v], ms, EASE_N[ez]);
            const pw = tweens.get(o.id + '|' + pr);
            if (pw) {
              tweens.delete(o.id + '|' + pr);
              pw.res();
            }
            if (pr === 'fanA') o.fan[1] = v;
            else o.fan[2] = v;
            fanPts(o);
            redraw();
            return;
          }
          if (!objOn) throw rt(NOOBJ, c);
          const id = idArg(c, 1, env);
          if (!id) throw rt('오브젝트 id 가 비어 있습니다', c.args[1]);
          curObj = objects.get(id) || null;
          let pos, r, a, pv, color;
          try {
            pos = matCopy(ev(c.args[0], env));
            r = +ev(c.args[2], env);
            a = +ev(c.args[3], env);
            pv = +ev(c.args[4], env);
            color = parseColor(ev(c.args[5], env), c.args[5]);
          } finally {
            curObj = null;
          }
          if (!(r >= 0)) throw rt(`반지름은 0 이상이어야 합니다 (받은 값: ${r})`, c.args[2]);
          if (!(a >= 0 && a <= 360)) throw rt(`벌어진 각은 0 ~ 360 이어야 합니다 (받은 값: ${a})`, c.args[3]);
          if (!isFinite(pv)) throw rt('가운데 방향이 수가 아닙니다', c.args[4]);
          const scale = { r: 1, c: 2, d: [r * 2, r * 2] },
            old = objects.get(id);
          if (
            old &&
            old.fan &&
            old.color === color &&
            sameMat(old.pos, pos) &&
            old.fan[0] === r &&
            old.fan[1] === a &&
            old.fan[2] === pv
          )
            return;
          const no = keepRel(old, {
            id,
            kind: 'poly',
            pos,
            scale,
            color,
            vel: velNew(old),
            fan: [r, a, pv],
            pbase: [r > 0 ? r * 2 : 1, r > 0 ? r * 2 : 1],
          });
          fanPts(no);
          camName(id, c);
          objects.set(id, no);
          redraw();
          if (!old) born(no, c);
          return;
        }
        case 'setGraph':
        case 'setGraphGrid':
        case 'setGraphRatio':
        case 'setGraphLine':
        case 'setGraphHighlight':
        case 'setGraphColor':
        case 'setGraphText':
        case 'setGphCont': {
          // 표 (사각형 + 칸 · 칸 번호는 왼쪽 위부터 1)
          const grid = a => {
            const g = matCopy(ev(a, env)).d;
            if (!(g.length === 2 && g.every(v => v >= 1 && v <= 256 && v === Math.trunc(v))))
              throw rt(`칸 수 [가로, 세로] 는 1 ~ 256 의 정수입니다 (받은 값: [${g.join(', ')}])`, a);
            return g;
          };
          const ratio = (t, a) => {
            const L = ev(a, env),
              v = (Array.isArray(L) ? L : (L && L.d) || []).map(Number);
            if (!v.length) {
              t.rx = null;
              return;
            }
            if (v.length !== t.gx)
              throw rt(`칸 너비 비율은 가로 칸 수만큼 씁니다 (가로 ${t.gx}칸 · 받은 값 ${v.length}개)`, a);
            if (!v.every(x => x > 0)) throw rt('칸 너비 비율은 0 보다 커야 합니다', a);
            t.rx = v;
          };
          const resize = (t, gx, gy) => {
            const T = new Array(gx * gy).fill(null);
            for (let j = 0; j < Math.min(gy, t.gy || 0); j++)
              for (let i = 0; i < Math.min(gx, t.gx || 0); i++) T[j * gx + i] = t.txt[j * t.gx + i];
            t.txt = T;
            if (t.rx && t.rx.length !== gx) t.rx = null;
            t.gx = gx;
            t.gy = gy;
            if (t.hx > gx) t.hx = 0;
            if (t.hy > gy) t.hy = 0;
          };
          const hl = (t, a) => {
            const g = matCopy(ev(a, env)).d;
            if (!(
              g[0] >= 0 &&
              g[0] <= t.gx &&
              g[1] >= 0 &&
              g[1] <= t.gy &&
              g[0] === Math.trunc(g[0]) &&
              g[1] === Math.trunc(g[1])
            ))
              throw rt(`강조 [x, y] 는 0 ~ 칸 수의 정수입니다 (${t.gx} × ${t.gy} 칸 · 받은 값: [${g.join(', ')}])`, a);
            t.hx = g[0];
            t.hy = g[1];
          };
          const line = a => {
            const v = +ev(a, env);
            if (!(v >= 0)) throw rt(`선 굵기는 0 이상입니다 (받은 값: ${fmtAny(v)})`, a);
            return v;
          };
          if (c.name !== 'setGraph') {
            const o = objOf(idArg(c, 0, env), c),
              t = o.tbl;
            if (!t) throw rt(`'${o.id}' 은(는) 표가 아닙니다 (먼저 dis.setGraph(…, "${o.id}", …);)`, c.args[0]);
            if (c.name === 'setGraphGrid') {
              const g = grid(c.args[1]);
              resize(t, g[0], g[1]);
            } else if (c.name === 'setGraphRatio') ratio(t, c.args[1]);
            else if (c.name === 'setGraphLine') t.line = line(c.args[1]);
            else if (c.name === 'setGraphHighlight') hl(t, c.args[1]);
            else if (c.name === 'setGphCont') {
              let sx = 1,
                sy = 1; // 칸 수는 그대로 · 행렬 [1, 1] = 시작 칸 (기본 [1, 1]) · 넘치면 오류
              if (c.args.length >= 3) {
                const p = matCopy(ev(c.args[2], env)).d;
                if (!(
                  p[0] >= 1 &&
                  p[0] <= t.gx &&
                  p[1] >= 1 &&
                  p[1] <= t.gy &&
                  p[0] === Math.trunc(p[0]) &&
                  p[1] === Math.trunc(p[1])
                ))
                  throw rt(
                    `시작 칸 [가로, 세로] 는 1 ~ 칸 수의 정수입니다 (${t.gx} × ${t.gy} 칸 · 받은 값: [${p.join(', ')}])`,
                    c.args[2],
                  );
                sx = p[0];
                sy = p[1];
              }
              const v = ev(c.args[1], env);
              let r = 0,
                w = 0;
              if (v && v.d) {
                r = v.r;
                w = v.c;
              } else if (v && v.items && v.items.length) {
                r = v.items.length;
                v.items.forEach((it, y) => {
                  if (!it || !it.items)
                    throw rt(`표 내용은 행렬이나 줄 목록 [[…], […]] 입니다 (${y + 1}번째 줄이 목록이 아님)`, c.args[1]);
                  w = Math.max(w, it.items.length);
                });
              } else throw rt(`표 내용은 행렬이나 줄 목록 [[…], […]] 입니다 (받은 값: ${fmtAny(v)})`, c.args[1]);
              if (w < 1) throw rt('표 내용이 비어 있습니다', c.args[1]);
              if (sx + w - 1 > t.gx || sy + r - 1 > t.gy)
                throw rt(
                  `표 내용이 표보다 큽니다 (${r} 줄 × ${w} 열 · 시작 칸 [${sx}, ${sy}] 부터 남은 칸 ${t.gy - sy + 1} 줄 × ${t.gx - sx + 1} 열 · 표 ${t.gx} × ${t.gy} 칸)`,
                  c.args[1],
                );
              for (let y = 0; y < r; y++)
                for (let x = 0; x < w; x++) {
                  const q = v.d
                    ? fmtAny(v.d[y * w + x])
                    : x < v.items[y].items.length
                      ? fmtAny(v.items[y].items[x])
                      : '';
                  t.txt[(sy - 1 + y) * t.gx + sx - 1 + x] = q === '' ? null : q;
                }
            } else if (c.name === 'setGraphColor') {
              t.gcol = parseColor(ev(c.args[1], env), c.args[1]);
              o.color = parseColor(ev(c.args[2], env), c.args[2]);
              t.hcol = parseColor(ev(c.args[3], env), c.args[3]);
            } else {
              const g = matCopy(ev(c.args[1], env)).d;
              if (!(
                g[0] >= 1 &&
                g[0] <= t.gx &&
                g[1] >= 1 &&
                g[1] <= t.gy &&
                g[0] === Math.trunc(g[0]) &&
                g[1] === Math.trunc(g[1])
              ))
                throw rt(
                  `칸 [가로, 세로] 는 1 ~ 칸 수의 정수입니다 (${t.gx} × ${t.gy} 칸 · 받은 값: [${g.join(', ')}])`,
                  c.args[1],
                );
              const v = String(ev(c.args[2], env));
              t.txt[(g[1] - 1) * t.gx + g[0] - 1] = v === '' ? null : v;
            }
            redraw();
            return;
          }
          if (!objOn) throw rt(NOOBJ, c);
          const n = c.args.length,
            hr = n === 5 || n === 10,
            k = 4 + (hr ? 1 : 0);
          const id = idArg(c, 2, env);
          if (!id) throw rt('표 id 가 비어 있습니다', c.args[2]);
          const pos = matCopy(ev(c.args[0], env)),
            scale = matCopy(ev(c.args[1], env));
          if (!(scale.d[0] > 0 && scale.d[1] > 0)) throw rt('표 크기 [가로, 세로] 는 0 보다 커야 합니다', c.args[1]);
          const g = grid(c.args[3]),
            old = objects.get(id);
          let o = old && old.tbl ? old : null,
            isNew = !o;
          if (!o)
            o = keepRel(old, {
              id,
              kind: 'rect',
              pos,
              scale,
              color: '#1e1e1e',
              vel: velNew(old),
              tbl: { gx: 0, gy: 0, txt: [], rx: null, line: 2, hx: 0, hy: 0, gcol: '#8a8a8a', hcol: '#3a7bd5' },
            });
          else {
            o.pos = pos;
            o.scale = scale;
          }
          const t = o.tbl;
          resize(t, g[0], g[1]);
          if (hr) ratio(t, c.args[4]);
          if (n >= 9) {
            t.line = line(c.args[k]);
            hl(t, c.args[k + 1]);
            t.gcol = parseColor(ev(c.args[k + 2], env), c.args[k + 2]);
            o.color = parseColor(ev(c.args[k + 3], env), c.args[k + 3]);
            t.hcol = parseColor(ev(c.args[k + 4], env), c.args[k + 4]);
          }
          if (isNew) {
            camName(id, c);
            objects.set(id, o);
            redraw();
            if (!old) born(o, c);
          } else redraw();
          return;
        }
        case 'setObjCyl': {
          // 원 오브젝트: ([x, y], "id", 반지름, 색) — Scale = [지름, 지름] (Scale 을 바꾸면 타원)
          if (!objOn) throw rt(NOOBJ, c);
          const id = idArg(c, 1, env);
          if (!id) throw rt('오브젝트 id 가 비어 있습니다', c.args[1]);
          curObj = objects.get(id) || null;
          let pos, r, color;
          try {
            pos = matCopy(ev(c.args[0], env));
            r = +ev(c.args[2], env);
            color = parseColor(ev(c.args[3], env), c.args[3]);
          } finally {
            curObj = null;
          }
          if (!(r >= 0)) throw rt(`반지름은 0 이상이어야 합니다 (받은 값: ${r})`, c.args[2]);
          const scale = { r: 1, c: 2, d: [r * 2, r * 2] },
            old = objects.get(id);
          if (old && old.kind === 'circle' && old.color === color && sameMat(old.pos, pos) && sameMat(old.scale, scale))
            return;
          const no = keepRel(old, { id, kind: 'circle', pos, scale, color, vel: velNew(old) });
          camName(id, c);
          objects.set(id, no);
          redraw();
          if (!old) born(no, c);
          return;
        }
        case 'setObjAlpha': {
          // 투명도 0 (안 보임) ~ 255 (불투명) · 범위 밖은 0 · 255 로 맞춤 · for ms 면 천천히
          const aF = c.args[1].ty === 'float' && !c.args[1].anyInt,
            o = objOf(idArg(c, 0, env), c),
            a = Math.max(0, Math.min(255, Math.round(+ev(c.args[1], env) * (aF ? 255 : 1)) || 0)),
            ms = tweenMs(c, env); // (0.10.2) 소수 = 0 ~ 1
          if (ms > 0) return tween(o, 'alpha', [a], ms);
          if ((o.alpha == null ? 255 : o.alpha) !== a) {
            o.alpha = a;
            redraw();
          }
          return;
        }
        case 'setObjColor': {
          // 색 바꾸기 · for ms 면 천천히
          const o = objOf(idArg(c, 0, env), c),
            cl = parseColor(ev(c.args[1], env), c.args[1]),
            ms = tweenMs(c, env);
          if (ms > 0) return tween(o, 'color', hexRgb(cl), ms);
          colPut(o, cl);
          redraw();
          return;
        }
        case 'setObjOverlay': {
          // 오브젝트 모양 그대로 색을 덧씌움 — 투명도 0 (없음) ~ 255 (그 색으로 완전히 덮음) · for ms 면 천천히
          const o = objOf(idArg(c, 0, env), c),
            cl = parseColor(ev(c.args[1], env), c.args[1]),
            a = Math.max(0, Math.min(255, Math.round(+ev(c.args[2], env)) || 0)),
            ms = tweenMs(c, env);
          if (ms > 0) {
            if (!o.ov || !o.ov.a) o.ov = { color: cl, a: 0 };
            return tween(o, 'ov', [...hexRgb(cl), a], ms);
          }
          const pw = tweens.get(o.id + '|ov');
          if (pw) {
            tweens.delete(o.id + '|ov');
            pw.res();
          }
          if (!o.ov || o.ov.color !== cl || o.ov.a !== a) {
            o.ov = { color: cl, a };
            redraw();
          }
          return;
        }
        case 'setGlow': {
          // 빛 번짐: 오브젝트 모양 둘레로 그 색이 번짐 — 세기 = 완전히 투명해질 때까지의 거리 (화면 단위 픽셀 · 0 = 없앰)
          const o = objOf(idArg(c, 0, env), c),
            cl = parseColor(ev(c.args[1], env), c.args[1]),
            st = +ev(c.args[2], env);
          if (!(st >= 0)) throw rt(`빛 번짐 세기는 0 이상이어야 합니다 (받은 값: ${st})`, c.args[2]);
          const ng = st > 0 ? { color: cl, s: st } : null;
          if ((o.glow ? o.glow.color + '|' + o.glow.s : '') !== (ng ? ng.color + '|' + ng.s : '')) {
            o.glow = ng;
            redraw();
          }
          return;
        }
        case 'rotateObj': {
          // 지금 각도에서 a 도 더 (시계 반대 방향 +) — ms 동안 서서히 (시작하면 다음 줄)
          const o = objOf(idArg(c, 0, env), c),
            a = +ev(c.args[1], env) || 0,
            ms = +ev(c.args[2], env);
          if (!(ms >= 0)) throw rt(`돌리는 시간은 0 이상이어야 합니다 (받은 값: ${ms})`, c.args[2]);
          const p = tweens.get(o.id + '|angle'),
            to = (p ? p.to[0] : o.angle || 0) + a; // 돌고 있는 중이면 그 목표에서 더
          if (ms > 0) return tween(o, 'angle', [to], ms);
          if (p) {
            tweens.delete(o.id + '|angle');
            p.res();
          }
          if ((o.angle || 0) !== to) {
            setAng(o, to);
            redraw();
          }
          return;
        }
        case 'setRenderLimit': {
          const r = +ev(c.args[0], env);
          if (!(r >= 0)) throw rt(`그리기 반지름은 0 이상이어야 합니다 (받은 값: ${r}) — 0 = 제한 없음`, c.args[0]);
          renderLim = r;
          redraw();
          return;
        }
        case 'disableObj':
        case 'enableObj': {
          // 비활성 = 안 그리고 · 안 움직이고 · 충돌 · 트리거 없음 · 귀속된 코드는 쉼 (자식도 같이)
          const o = objOf(idArg(c, 0, env), c),
            off = t.name === 'disableObj';
          if (o.cam && off) throw rt(`카메라 '${o.id}' 는 비활성화할 수 없습니다`, c);
          if (!!o.off === off) return;
          o.off = off;
          if (off) offOn = true;
          redraw();
          if (!off) physStart();
          return;
        }
        case 'setTxtContent': {
          // 글자 오브젝트의 내용 바꾸기 (obj.id.Text = 값; 과 같음)
          const o = objOf(idArg(c, 0, env), c),
            v = String(ev(c.args[1], env));
          textOf(o, c);
          if (o.text !== v) {
            o.text = v;
            redraw();
          }
          return;
        }
        case 'setTilemap': {
          // dis.setTilemap([x, y], "타일맵 id 또는 경로.tl") — [x, y] = 맵의 [0, 0] 지점 (기본: 맵 가운데) · 레이어마다 한 장으로 그림 · 콜라이더 자동
          if (!objOn) throw rt(NOOBJ, c);
          const pos = ev(c.args[0], env),
            raw = String(ev(c.args[1], env));
          let path = imgAlias.get(raw);
          if (!path) {
            const n = resolveTaskPath(raw, c.file);
            if (n !== null && Object.hasOwn(prog.files, n)) path = n;
          }
          if (!path || !TL_RE.test(path))
            throw rt(
              `'${raw}' 은(는) 타일맵(.tl)이 아닙니다 (mag.importFile("경로.tl") save as ("${raw}"); 로 이름을 붙이거나 .tl 경로를 쓰세요)`,
              c.args[1],
            );
          return tilemapPlace(raw, path, pos.d[0], pos.d[1], c);
        }
        case 'setObjLayer': {
          // 그리는 순서 — 레이어가 클수록 위 (기본 0 · 같으면 만든 순서)
          const o = objOf(idArg(c, 0, env), c),
            n = ev(c.args[1], env) | 0;
          if ((o.layer || 0) !== n || !layerOn) {
            o.layer = n;
            layerOn = true;
            redraw();
          }
          return;
        }
        case 'ascendObjLayer': {
          // 오브젝트와 자식(과 그 자식) 의 레이어를 n 만큼 올림 (음수 = 내림)
          const o = objOf(idArg(c, 0, env), c),
            n = ev(c.args[1], env) | 0;
          const seen = new Set();
          const up = x => {
            if (seen.has(x.id)) return;
            seen.add(x.id);
            x.layer = (x.layer || 0) + n;
            const ks = kids.get(x.id);
            if (ks)
              for (const k of ks) {
                const m = objects.get(k);
                if (m) up(m);
              }
          };
          up(o);
          layerOn = true;
          redraw();
          return;
        }
        case 'tagObj': {
          // 태그 붙이기 — 이후 id 란에 "<태그>" 로 태그가 붙은 오브젝트를 모두 부름
          const o = objOf(idArg(c, 0, env), c),
            tg = String(ev(c.args[1], env));
          if (!tg || /[<>]/.test(tg))
            throw rt(`태그 이름은 비어 있거나 < > 가 들어갈 수 없습니다 — 받은 값: "${tg}"`, c.args[1]);
          (o.tags || (o.tags = new Set())).add(tg);
          return;
        }
        case 'removeObj': {
          // 오브젝트 지우기 — 자식은 남고 부모 관계만 풀림
          const o = objOf(idArg(c, 0, env), c);
          if (o.kind === 'f3d')
            throw rt(
              `'${o.id}' 은(는) 3D 모델의 면이라 따로 지울 수 없습니다 — 모델 ('${o.m3.owner}') 을 지우거나 투명도를 0 으로`,
              c,
            );
          if (o.kind === 'm3d')
            for (const fid of o.m3.fids) {
              if (kids.has(o.id)) kids.get(o.id).delete(fid);
              objects.delete(fid);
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
          for (const [key, w] of tweens)
            if (w.o === o) {
              tweens.delete(key);
              w.res();
            }
          if (o.parent && kids.has(o.parent)) kids.get(o.parent).delete(o.id);
          for (const k of kids.get(o.id) || []) {
            const ch = objects.get(k);
            if (ch) delete ch.parent;
          }
          kids.delete(o.id);
          objects.delete(o.id);
          unlinkAll(o.id); // 묶음(setLink)도 풀림
          if (o.insts) for (const i of o.insts) i.tk.dead = true; // 귀속된 코드도 멈춤
          clsObj(o.id, false); // 이 오브젝트에 후킹된 클래스도 멈춤 (다시 만들면 다시 시작)
          for (const t of objects.values())
            if (t.trigId === o.id) {
              if (!t.trig.hold) t.isTrig = 0;
              if (!t.trig.hold) t.trigId = '';
            }
          redraw();
          return;
        }
        case 'cloneObj': {
          // dis.cloneObj("원본", "새 id"); — 모양 · 위치 · 크기 · 색 · 글자 · 태그 · 충돌 · 부모를 복사하고 귀속 코드를 처음부터 (변수는 처음 값 · 자식 · 움직이는 중인 것은 복사하지 않음) — 실행기 gfx.c 와 같음
          if (!objOn) throw rt(NOOBJ, c);
          const s0 = objOf(idArg(c, 0, env), c);
          let id = c.args.length > 1 ? idArg(c, 1, env) : `${s0.clo || s0.id}.%count%`; // 새 id 를 안 적음 = 원본.1 · 원본.2 …
          if (!id) throw rt('새 오브젝트 id 가 비어 있습니다', c.args[1]);
          if (/^<.+>$/.test(id)) throw rt('새 id 에는 태그 ("<태그>") 를 쓸 수 없습니다', c.args[1]);
          if (c.args.length > 1) camName(id, c);
          if (s0.cam || s0.spk) throw rt(`카메라 · 스피커는 복제할 수 없습니다 ('${s0.id}')`, c);
          if (s0.kind === 'f3d')
            throw rt(
              `'${s0.id}' 은(는) 3D 모델의 면이라 복제할 수 없습니다 — 모델 ('${s0.m3.owner}') 을 복제하십시오`,
              c,
            );
          if (id.includes('%count%')) {
            const f = id;
            let n = cloneNo.get(f) || 0;
            do {
              n++;
              id = f.split('%count%').join(String(n));
            } while (objects.has(id));
            cloneNo.set(f, n);
          } // %count% = 그 꼴로 만든 순서 (이미 있는 id 는 건너뜀)
          if (objects.has(id))
            throw rt(
              `'${id}' 오브젝트가 이미 있습니다 — 복제는 새 id 로 만듭니다 ("${s0.id}.%count%" 처럼 적으면 번호가 붙음)`,
              c.args[1],
            );
          const o = {
            ...s0,
            id,
            clo: s0.clo || s0.id,
            pos: matCopy(s0.pos),
            scale: matCopy(s0.scale),
            vel: s0.vel ? matCopy(s0.vel) : { r: 1, c: 2, d: [0, 0] },
          };
          for (const k of Object.keys(o)) if (k.startsWith('_')) delete o[k]; // 그리기 캐시
          delete o.insts;
          delete o.an;
          delete o.bst;
          delete o.colN;
          delete o.colWith;
          o.isTrig = 0;
          o.trigId = '';
          if (s0.pts) o.pts = s0.pts.map(q => q.slice());
          if (s0.tbl) o.tbl = { ...s0.tbl, txt: s0.tbl.txt.slice(), rx: s0.tbl.rx ? s0.tbl.rx.slice() : null };
          if (s0.tags) o.tags = new Set(s0.tags);
          if (s0.scenes) o.scenes = new Set(s0.scenes);
          if (s0.col) o.col = { ...s0.col };
          if (s0.trig) o.trig = { ...s0.trig };
          o.soft = softDup(s0.soft); // wakppuBall 말랑함 (마디는 처음부터 · 소프트바디는 따라오지 않음)
          objects.set(id, o);
          if (o.parent) {
            if (!kids.has(o.parent)) kids.set(o.parent, new Set());
            kids.get(o.parent).add(id);
          }
          if (s0.kind === 'm3d') {
            o.m3 = { ...s0.m3, rot: s0.m3.rot.slice(), fids: s0.m3.fids.map((_, k) => `${id}_${k + 1}`) }; // 3D 모델: 면도 새 id 로 (색 · 투명도 · 텍스쳐 그대로)
            o.m3.fids.forEach((_, k) => {
              const sf = objects.get(s0.m3.fids[k]);
              const f = faceNew(o, k, sf ? sf.color : s0.color, null);
              if (sf) {
                f.texture = sf.texture;
                f.texRot = sf.texRot;
                f.alpha = sf.alpha;
                if (sf.tags) f.tags = new Set(sf.tags);
              }
            });
          }
          if (o.col) physKick(o);
          redraw();
          const made = [];
          for (const i of s0.insts || [])
            if (!i.rt) {
              const n = initInst(o, i.path);
              if (n) made.push(n);
            }
          for (const i of made) if (!i.tk.dead) startInst(o, i);
          return;
        }
        case 'enableScreenScale':
        case 'disableScreenScale':
          if (io.dis && io.dis.screenScale) io.dis.screenScale(t.name === 'enableScreenScale');
          return;
        case 'setResol': {
          // dis.setResol(짧은 쪽) — 화면의 짧은 쪽을 그 단위 수로 (0 = 기본 · 화면 픽셀 그대로) — 실행기 render.c 와 같음
          const n = Math.trunc(+ev(c.args[0], env));
          if (!(n === 0 || (n >= 16 && n <= 100000)))
            throw rt(`setResol 의 값은 0 (화면에 맞춤) 이나 16 ~ 100000 입니다 (받은 값: ${n})`, c.args[0]);
          if (io.dis && io.dis.setResol) io.dis.setResol(n);
          redraw();
          return;
        }
        case 'setParent': {
          // dis.setParent() ("자식") as ("부모");
          const ch = objOf(rid(String(ev(c.relChild, env))), c.relChild),
            pa = objOf(rid(String(ev(c.relParent, env))), c.relParent); // "" = 자기 자신
          if (ch === pa) throw rt(`오브젝트 '${ch.id}' 을(를) 자기 자신의 부모로 할 수 없습니다`, c);
          if (isAncestor(ch.id, pa.id))
            throw rt(`'${pa.id}' 은(는) 이미 '${ch.id}' 의 자식이라 부모로 할 수 없습니다 (순환)`, c);
          if (ch.parent && kids.has(ch.parent)) kids.get(ch.parent).delete(ch.id);
          ch.parent = pa.id;
          if (!kids.has(pa.id)) kids.set(pa.id, new Set());
          kids.get(pa.id).add(ch.id);
          if (pa.ui && !ch.ui) {
            uiTree(ch);
            redraw();
          } // UI 의 자식이 되면 자식도 UI
          return;
        }
        case 'setFont': {
          // 글꼴 바꾸기 — 다 읽으면 다음 줄 · 글자 오브젝트는 모두 새 글꼴로 다시 잼
          const v = String(ev(c.args[0], env));
          let path = c.fontPath || imgAlias.get(v);
          if (!path) {
            const n = resolveTaskPath(v, c.file);
            if (n !== null && Object.hasOwn(prog.files, n)) path = n;
          }
          if (!path)
            throw rt(
              `'${v}' 은(는) 글꼴 경로나 이름이 아닙니다 (프로젝트 안 .ttf 경로 · mag.importFile 로 붙인 이름)`,
              c.args[0],
            );
          if (!TTF_RE.test(path)) throw rt(`setFont 은 .ttf · .otf 글꼴 파일만 씁니다: ${path}`, c.args[0]);
          if (!io.dis || !io.dis.setFont) return;
          return io.dis.setFont(prog.files[path]).then(
            () => {
              for (const o of objects.values()) if (o.kind === 'text') o.fitT = null;
              redraw();
              ctl.last = performance.now();
            },
            () => {
              throw rt(`글꼴 '${path}' 을(를) 읽지 못했습니다 (손상되었거나 .ttf 가 아님)`, c.args[0]);
            },
          );
        }
        case 'setDisplayColor': {
          const h = ev(c.args[0], env);
          if (!HEX_RE.test(h)) throw rt(`색은 헥스코드여야 합니다 (예: "#1e90ff") — 받은 값: "${h}"`, c);
          if (io.dis) io.dis.color('#' + h.replace(/^#/, ''));
          return;
        }
        case 'setFog':
        case 'setFogTexture':
        case 'setFogRise':
        case 'setFogWind':
        case 'offFog':
        case 'clearFog':
          fogCmd(c, env, t.name);
          return;
        case 'setVsync':
          ev(c.args[0], env);
          return; // 브라우저는 늘 화면 주사율에 맞춤 (끌 수 없음)
        case 'setFullscreen': {
          // 1 = 게임 화면을 전체 화면으로 · 0 = 돌아옴 (브라우저가 누르기 같은 사용자 동작 없이는 막을 수 있음)
          const on = !!Number(ev(c.args[0], env));
          try {
            const d = globalThis.document;
            if (d) {
              if (on) {
                const el = d.querySelector('#stage canvas') || d.querySelector('canvas');
                if (el && !d.fullscreenElement && el.requestFullscreen) el.requestFullscreen().catch(() => {});
              } else if (d.fullscreenElement && d.exitFullscreen) d.exitFullscreen().catch(() => {});
            }
          } catch (e) {}
          return;
        }
        case 'setupObject':
          objOn = true;
          if (io.dis) io.dis.setupObject();
          io.sys && io.sys('DisPlayer: 오브젝트 기능 활성화');
          return;
        case 'setObject': {
          if (!objOn) throw rt(NOOBJ, c);
          const id = idArg(c, 1, env);
          if (!id) throw rt('오브젝트 id 가 비어 있습니다', c.args[1]);
          curObj = objects.get(id) || null;
          let pos, scale, color;
          try {
            pos = matCopy(ev(c.args[0], env));
            scale = matCopy(ev(c.args[2], env));
            color = parseColor(ev(c.args[3], env), c.args[3]);
          } finally {
            curObj = null;
          }
          const old = objects.get(id);
          if (old && old.kind === 'rect' && old.color === color && sameMat(old.pos, pos) && sameMat(old.scale, scale))
            return;
          const no = keepRel(old, { id, kind: 'rect', pos, scale, color, vel: velNew(old) });
          camName(id, c);
          objects.set(id, no);
          redraw();
          if (!old) born(no, c);
          return;
        }
        case 'setText': {
          // 글자 오브젝트: ([x, y], "글자 내용", "id", 크기, 테두리, 색)
          if (!objOn) throw rt(NOOBJ, c);
          const id = idArg(c, 2, env);
          if (!id) throw rt('글자 오브젝트 id 가 비어 있습니다', c.args[2]);
          const old = objects.get(id);
          if (old && old.inb) {
            // 입력칸: 글자 크기 · 테두리 · 색 + 내용
            const ps = matCopy(ev(c.args[0], env)),
              tx = String(ev(c.args[1], env)),
              sz = +ev(c.args[3], env),
              cl = parseColor(ev(c.args[5], env), c.args[5]);
            if (!(sz > 0)) throw rt(`폰트 크기는 0 보다 커야 합니다 (받은 값: ${sz})`, c.args[3]);
            old.pos = ps;
            old.inb.size = sz;
            old.inb.tcol = cl;
            old.inb.text = inbFilter(old.inb, tx);
            old.inb.rev++;
            redraw();
            return;
          }
          curObj = old || null;
          let pos, text, size, outline, color;
          try {
            pos = matCopy(ev(c.args[0], env));
            text = String(ev(c.args[1], env));
            size = +ev(c.args[3], env);
            outline = ev(c.args[4], env) !== 0;
            color = parseColor(ev(c.args[5], env), c.args[5]);
          } finally {
            curObj = null;
          }
          if (!(size > 0)) throw rt(`폰트 크기는 0 보다 커야 합니다 (받은 값: ${size})`, c.args[3]);
          if (
            old &&
            old.kind === 'text' &&
            old.text === text &&
            old.size === size &&
            old.outline === outline &&
            old.color === color &&
            sameMat(old.pos, pos)
          )
            return;
          const no = keepRel(old, {
            id,
            kind: 'text',
            text,
            size,
            outline,
            color,
            pos,
            scale: { r: 1, c: 2, d: [0, size] },
            vel: velNew(old),
          });
          camName(id, c);
          objects.set(id, no);
          redraw();
          if (!old) born(no, c);
          return;
        }
        case 'setTextNudge': {
          // 글자 오브젝트의 위치 기준점: 가운데 · 각 방향의 끝
          const o = objOf(idArg(c, 0, env), c),
            v = String(ev(c.args[1], env)),
            n = parseNudge(v);
          if (o.kind !== 'text')
            throw rt(
              `'${o.id}' 은(는) 글자 오브젝트가 아니라 기준점을 바꿀 수 없습니다 (dis.setText 로 만든 오브젝트만)`,
              c,
            );
          if (!n) throw rt(NUDGE_BAD(v), c.args[1]);
          if (o.nud && o.nud[0] === n[0] && o.nud[1] === n[1]) return;
          if (n[0] || n[1]) o.nud = n;
          else delete o.nud;
          if (o.col) physKick(o);
          redraw();
          return;
        }
        case 'setObjNudge': {
          // 오브젝트의 위치 기준점(피벗): 가운데 · 각 방향의 끝 — 크기가 바뀌어도 기준점은 그대로
          const o = objOf(idArg(c, 0, env), c),
            v = String(ev(c.args[1], env)),
            n = parseNudge(v);
          if (!n) throw rt(NUDGE_BAD(v), c.args[1]);
          if (o.nud && o.nud[0] === n[0] && o.nud[1] === n[1]) return;
          if (n[0] || n[1]) o.nud = n;
          else delete o.nud;
          if (o.col) physKick(o);
          redraw();
          return;
        }
        case 'nudgeObj': {
          // 화면 가장자리에 붙이기: [왼쪽?, 위?] — 1 이면 왼쪽/위, 0 이면 오른쪽/아래
          const o = objOf(idArg(c, 0, env), c),
            side = ev(c.args[1], env),
            gx = +ev(c.args[2], env),
            gy = +ev(c.args[3], env);
          if (!disOn || !io.dis) throw rt('화면이 없습니다 — 먼저 dis.setDisplay(); 를 실행하세요', c);
          if (o.kind === 'text') fitText(o);
          const [W, H] = io.dis.size(),
            w = Math.abs(o.scale.d[0]),
            h = Math.abs(o.scale.d[1]);
          const ox = nudX(o),
            oy = nudY(o); // setTextNudge · setObjNudge: 위치 = 기준점
          setMat(o, 'pos', {
            r: 1,
            c: 2,
            d: [
              (side.d[0] !== 0 ? -W / 2 + gx + w / 2 : W / 2 - gx - w / 2) - ox,
              (side.d[1] !== 0 ? H / 2 - gy - h / 2 : -H / 2 + gy + h / 2) - oy,
            ],
          });
          return; // (0,0) = 가운데
        }
        case 'setObjScale':
        case 'setObjPos': {
          const o = objOf(idArg(c, 0, env), c);
          curObj = o;
          let m;
          try {
            m = ev(c.args[1], env);
          } finally {
            curObj = null;
          }
          const ms = tweenMs(c, env);
          if (ms > 0)
            return t.name === 'setObjPos'
              ? moveAnim(o, matCopy(m), ms, true, easeOf(c, env))
              : tween(o, 'scale', [m.d[0], m.d[1]], ms);
          setMat(o, t.name === 'setObjPos' ? 'pos' : 'scale', m);
          return;
        }
        case 'moveObj': {
          // 지금 위치 → to 위치로 ms 동안 곧게 이동 (끝날 때까지 기다림)
          const o = objOf(idArg(c, 0, env), c);
          let to;
          curObj = o;
          try {
            to = matCopy(ev(c.toExpr, env));
          } finally {
            curObj = null;
          }
          const ms = c.forExpr ? ev(c.forExpr, env) : 0;
          if (ms < 0) throw rt(`이동 시간은 0 이상이어야 합니다 (받은 값: ${ms})`, c.forExpr);
          if (ms === 0) {
            if (!pathBlocked(o, to.d)) setMat(o, 'pos', to);
            return;
          } // 움직이는 쪽에 벽이 있으면 그대로
          return moveAnim(o, to, ms, false, easeOf(c, env));
        }
        case 'moveEase': {
          // dis.moveEase("id", [x, y], 종류) for ms; — 곡선을 골라 이동 (끝날 때까지 기다림 · for 가 없으면 1000ms)
          const o = objOf(idArg(c, 0, env), c);
          let to;
          curObj = o;
          try {
            to = matCopy(ev(c.args[1], env));
          } finally {
            curObj = null;
          }
          const ez = easeN(c, env),
            ms = easeMs(c, env);
          if (ms === 0) {
            if (!pathBlocked(o, to.d)) setMat(o, 'pos', to);
            return;
          }
          return moveAnim(o, to, ms, false, EASE_N[ez]);
        }
        case 'getVar': {
          const o = objOf(idArg(c, 0, env), c),
            nm = ev(c.args[1], env),
            pv = parseObjVar(nm);
          if (!pv) throw rt(`getVar 이름은 coord(position) · scale · color · text 중 하나입니다 — 받은 값: "${nm}"`, c);
          let val, ty;
          if (o.kind === 'text') fitText(o);
          if (pv.idx) {
            if (STR_KEYS.has(pv.key)) throw rt(`${pv.key} 에는 [행, 열] 성분이 없습니다`, c);
            const m = o[pv.key];
            val = m.d[ix(pv.idx[0], m.r, '행', c) * m.c + ix(pv.idx[1], m.c, '열', c)];
            ty = 'float';
          } else if (pv.key === 'color') {
            val = o.color;
            ty = 'string';
          } else if (pv.key === 'istrig') {
            val = trigOf(o, c).isTrig;
            ty = 'bit';
          } else if (pv.key === 'trigid') {
            val = trigOf(o, c).trigId;
            ty = 'string';
          } else if (pv.key === 'text') {
            val = textOf(o, c);
            ty = 'string';
          } else {
            val = o[pv.key];
            ty = 'matrix';
          }
          const sl = slotOf(c.asInfo, c.asName, env, c);
          if (ty === 'matrix' ? sl.ty !== 'matrix' || sl.v.r !== 1 || sl.v.c !== 2 : !assignable(sl.ty, ty))
            throw rt(`${ty === 'matrix' ? 'matrix[1, 2]' : ty} 값을 변수 '${c.asName}' 에 넣을 수 없습니다`, c);
          sl.v = co(val, sl.ty);
          return;
        }
      }
    }
    if (t.mod === '@meth') return methCall(c, env, false);
    if (c.cross) return loadedCall(c, prog.tasks.get(t.mod.slice(1)), t.def, env);
    const f = t.task ? { def: t.def, env: envRoot(env) } : fns.get(t.mod + '.' + t.name); // .jb 의 func 는 그 파일 (그 오브젝트) 의 변수 위에서
    const dc = dcOf(env);
    if (dc.n >= 200) throw rt('함수 호출이 너무 깊습니다 (무한 재귀?)', c);
    const fenv = new Env(f.env);
    fenv.dc = dc;
    f.def.params.forEach((p, i) => fenv.def(p.name, p.ty, dco(ev(c.args[i], env), p.ty, p.dims, dflt(p.ty, p.dims))));
    dc.n++;
    let r;
    try {
      r = seq(f.def.body, 0, fenv);
    } catch (e) {
      dc.n--;
      if (e instanceof JBRet) return;
      if (e instanceof JBGoto) throw new JBError(e.message, e.line, e.file);
      throw e;
    }
    if (r === RETS) {
      RETS.v = undefined;
      dc.n--;
      return;
    }
    if (r)
      return r
        .then(undefined, e => {
          if (e instanceof JBGoto) throw new JBError(e.message, e.line, e.file);
          if (!(e instanceof JBRet)) throw e;
        })
        .finally(() => {
          dc.n--;
        });
    dc.n--;
  }
