function acVars(me, ext, idx) {
  const out = [];
  for (const x of me.vars)
    out.push(
      AC_I(
        x.name,
        x.pub ? 'pub' : 'var',
        (x.pub ? 'public ' : '') + x.ty,
        x.name,
        x.pub ? '프로젝트 전체 공유 변수' : '',
      ),
    );
  for (const f of me.funcs)
    for (const p of f.params) if (p.name) out.push(AC_I(p.name, 'param', p.ty, p.name, `${f.name}() 의 매개변수`));
  for (const f of Object.keys(files))
    if (/\.jb$/.test(f))
      for (const n of acSyms(f).runs) out.push(AC_I(n, 'func', '()', n + '();', 'run … loadedAtStart · ' + f));
  for (const f of Object.keys(files))
    if (f !== active)
      for (const x of acSyms(f).vars)
        if (x.pub) out.push(AC_I(x.name, 'pub', 'public ' + x.ty, x.name, '공유 변수 · ' + f + ' 에서 선언'));
  if (ext === 'jbl' && me.parent)
    for (const L of acChain(me.parent, idx))
      for (const x of L.sy.vars)
        if (!x.pub) out.push(AC_I(x.name, 'var', x.ty, x.name, `부모 라이브러리 ${L.id} 의 변수`));
  return out;
}
function acCompute() {
  const v = ta.value,
    pos = ta.selectionStart;
  if (pos !== ta.selectionEnd) return null;
  const ext = extOf(active);
  if (ext !== 'jb' && ext !== 'jbl') return null;
  const cx = acScan(v, pos);
  if (cx.comment) return null;
  const ls = v.lastIndexOf('\n', pos - 1) + 1,
    before = v.slice(ls, pos);
  let le = v.indexOf('\n', pos);
  if (le < 0) le = v.length;
  const after = v.slice(pos, le);
  const me = acSyms(active),
    idx = acLibIndex();
  const aliasLib = a => {
    const u = me.uses.find(x => x.alias === a);
    return u ? u.lib : null;
  };

  if (cx.inStr) {
    const toQuote = v.slice(ls, cx.strStart + 1),
      sb = v.slice(cx.strStart + 1, pos);
    if (ext === 'jb' && /\b(sendto|setup)\s*\(\s*"$/.test(toQuote)) {
      const items = Object.keys(files)
        .filter(f => f.endsWith('.jb'))
        .map(f => AC_I(f, 'file', f === active ? '현재 파일' : '', f, '.jb 코드 파일'));
      return { items, q: sb, from: cx.strStart + 1, to: pos, allowEmpty: true };
    }
    const open = acPctOpen(sb);
    if (open < 0) return null;
    const items = acVars(me, ext, idx);
    for (const u of me.uses) {
      if (u.lib === DIS_ID) {
        for (const n of DIS_VARS)
          items.push(AC_I(`${u.alias}.${n}`, 'var', 'int', '', 'DisPlayer · ' + DIS_DOCS[n][1]));
      }
      /*DEV-START*/ else if (jbxAcLibs().has(u.lib)) {
        const xl = jbxAcLibs().get(u.lib);
        for (const [k, ty] of Object.entries(xl.vals))
          items.push(AC_I(`${u.alias}.${k}`, 'var', ty, '', `${xl.id} · ${tr('값')}`));
      } /*DEV-END*/
      else if (u.lib === 'jawbreaker') {
        for (const [n, t] of JAW_VARS) items.push(AC_I(`${u.alias}.${n}`, 'var', t, '', JAW_VDOC[n]));
      } else
        for (const L of acChain(u.lib, idx))
          for (const x of L.sy.vars) items.push(AC_I(`${u.alias}.${x.name}`, 'var', x.ty, '', `${L.id} 의 변수`));
    }
    const close = after.startsWith('%') ? '' : '%';
    for (const it of items) it.insert = it.label + close;
    return { items, q: sb.slice(open + 1), from: cx.strStart + 1 + open + 1, to: pos, allowEmpty: true };
  }

  const wm = /[\p{L}\p{N}_]*$/u.exec(before)[0];
  if (wm && /^\p{N}/u.test(wm)) return null;
  const head = before.slice(0, before.length - wm.length),
    from = pos - wm.length;
  const R = (items, allowEmpty) => ({ items: items.map(acEx), q: wm, from, to: pos, allowEmpty: !!allowEmpty });
  // obj.  /  obj.id.
  const cm = new RegExp(`\\b(${AC_ID})\\.obj\\.(${AC_ID})\\.$`, 'u').exec(head);
  const sm = new RegExp(`\\b(${AC_ID})\\.(cam|spk)\\.(${AC_ID})\\.$`, 'u').exec(head);
  if (sm && aliasLib(sm[1]) === CAM_ID && sm[2] === 'cam')
    return R(
      [
        AC_I('setZoom', 'func', '(배율)', acCall('setZoom', [], after, '(1$0)'), 'SeongBin · 배율 (1 = 그대로)'),
        AC_I(
          'moveCamto',
          'func',
          '([x, y]) for ms',
          acCall('moveCamto', [], after, '([$0, 0]) for 500'),
          'SeongBin · ms 동안 옮기기',
        ),
        AC_I('follow', 'func', '("id")', acCall('follow', ['string'], after), 'SeongBin · 오브젝트 따라가기'),
        AC_I('followOut', 'func', '()', acCall('followOut', [], after), 'SeongBin · 따라가기 그만'),
      ],
      true,
    );
  if (sm && aliasLib(sm[1]) === SND_ID && sm[2] === 'spk')
    return R(
      [
        AC_I(
          'belongto',
          'func',
          '("오브젝트")',
          acCall('belongto', ['string'], after),
          'soundMaster · 스피커를 오브젝트에 귀속 (공간 음향)',
        ),
        AC_I(
          'belongtoScene',
          'func',
          '("장면")',
          acCall('belongtoScene', ['string'], after),
          'soundMaster · 그 장면에서만 들리게 ("*" = 모든 장면)',
        ),
      ],
      true,
    );
  const sp2 = new RegExp(`\\b(${AC_ID})\\.(cam|spk)\\.$`, 'u').exec(head);
  if (sp2 && ((aliasLib(sp2[1]) === CAM_ID && sp2[2] === 'cam') || (aliasLib(sp2[1]) === SND_ID && sp2[2] === 'spk'))) {
    const ids = new Set(),
      re = sp2[2] === 'cam' ? /setCam\s*\(\s*"([^"<>.]+)"/g : /setSpeaker\s*\(\s*"([^"]+)"/g;
    for (const f of Object.keys(files)) {
      if (isImg(f)) continue;
      const tx = f === active ? ta.value : files[f];
      for (const m of tx.matchAll(re)) ids.add(m[1]);
    }
    if (sp2[2] === 'cam') ids.add('default');
    return R(
      [...ids]
        .filter(i => new RegExp(`^${AC_ID}$`, 'u').test(i))
        .map(i => AC_I(i, 'module', sp2[2] === 'cam' ? '카메라' : '스피커', i + '.', '', { retrigger: true })),
      true,
    );
  }
  if (cm && aliasLib(cm[1]) === MAG_ID)
    return R(
      [
        AC_I(
          'applyAnime',
          'func',
          '("애니 id")',
          acCall('applyAnime', [], after, '("$0")'),
          `Magellan · ${cm[2]} 에 애니메이션 재생 (1 배속 · 한 번)`,
        ),
        AC_I(
          'runAnime',
          'func',
          '("애니 id", 배속)',
          acCall('runAnime', [], after, '("$0", 1.0)'),
          `Magellan · ${cm[2]} 에 애니메이션을 그 배속으로 재생 (한 번)`,
        ),
        AC_I(
          'breakAnime',
          'func',
          '()',
          acCall('breakAnime', [], after),
          `Magellan · ${cm[2]} 의 애니메이션 정지 (지금 프레임 그대로)`,
        ),
        AC_I(
          'animeFrame',
          'var',
          'int',
          'animeFrame',
          `Magellan · ${cm[2]} 에 지금 보이는 애니메이션 프레임 (1 부터 · 재생 중이 아니면 -1)`,
        ),
      ],
      true,
    );
  if (cm && aliasLib(cm[1]) === COL_ID)
    return R(
      [
        AC_I('isCollided', 'var', 'bit', 'isCollided', `colliders · ${cm[2]} 이(가) 다른 콜라이더와 부딪혔으면 1`),
        AC_I(
          'collidedObj',
          'var',
          'string',
          'collidedObj',
          `colliders · ${cm[2]} 이(가) 마지막으로 부딪힌 콜라이더 id`,
        ),
      ],
      true,
    );
  if (cm && aliasLib(cm[1]) === CAN_ID)
    return R(
      [
        AC_I('isMouseTouched', 'var', 'bit', 'isMouseTouched', `Canvas · 마우스(터치)가 ${cm[2]} 위에 있으면 1`),
        AC_I(
          'IsButtonClicked',
          'var',
          'bit',
          'IsButtonClicked',
          `Canvas · 버튼 ${cm[2]} 을(를) 눌렀다 떼면 1 (한 번만)`,
        ),
        AC_I('IsButtonPushed', 'var', 'bit', 'IsButtonPushed', `Canvas · 버튼 ${cm[2]} 을(를) 누르고 있는 동안 1`),
        AC_I(
          'IsButtonRelease',
          'var',
          'bit',
          'IsButtonRelease',
          `Canvas · 버튼 ${cm[2]} 에서 누른 것을 뗀 순간 1 (한 번만)`,
        ),
        AC_I('IsButtonRightClicked', 'var', 'bit', 'IsButtonRightClicked', `Canvas · 버튼 ${cm[2]} 을(를) 우클릭하면 1 (한 번만)`),
        AC_I('IsButtonRightPushed', 'var', 'bit', 'IsButtonRightPushed', `Canvas · 버튼 ${cm[2]} 을(를) 오른쪽 단추로 누르고 있는 동안 1`),
        AC_I('IsButtonRightRelease', 'var', 'bit', 'IsButtonRightRelease', `Canvas · 버튼 ${cm[2]} 에서 오른쪽 단추를 뗀 순간 1 (한 번만)`),
      ],
      true,
    );
  const om = new RegExp(`\\bobj\\.(${AC_ID})\\.$`, 'u').exec(head);
  if (om) {
    const bv = [],
      bl = acBelongs();
    for (const [f, set] of bl.ids)
      if (set.has(om[1]))
        for (const x of acSyms(f).vars)
          if (!x.pub && !bv.some(y => y.label === x.name))
            bv.push(AC_I(x.name, 'var', x.ty, x.name, `${f} 의 변수 (오브젝트 ${om[1]} 에 귀속)`));
    return R(
      [...bv, ...OBJ_AC.map(([n, d, doc]) => AC_I(n, 'var', d, n, `오브젝트 ${om[1]} 의 ${doc} — 읽고 바꿀 수 있음`))],
      true,
    );
  }
  if (/\bobj\.$/.test(head)) {
    const ids = new Set();
    for (const f of Object.keys(files)) {
      if (isImg(f)) continue;
      const tx = f === active ? ta.value : files[f];
      for (const m of tx.matchAll(
        /setObject\s*\([^"]*"([^"]+)"|setText\s*\([^"]*"(?:[^"\\]|\\.)*"\s*,\s*"([^"]+)"|BelongObj\s*\(\s*"([^"]+)"\s*\)/g,
      ))
        ids.add(m[1] || m[2] || m[3]);
    }
    for (const f of Object.keys(files)) {
      if (isImg(f)) continue;
      const tx = f === active ? ta.value : files[f];
      for (const m of tx.matchAll(
        /set(?:Collider|Colider|Trigger)\s*\(\s*\[[^\]]*\]\s*,\s*\[[^\]]*\]\s*,\s*"([^"<>]+)"/g,
      ))
        ids.add(m[1]);
    } // 콜라이더만 있는 오브젝트
    const items = [...ids]
      .filter(i => new RegExp(`^${AC_ID}$`, 'u').test(i))
      .map(i =>
        AC_I(i, 'module', '오브젝트', i + '.', `obj.${i}.Position / Scale / Color / Text`, { retrigger: true }),
      );
    for (const [n, d] of [
      ['Xscale', '지금 가로 크기'],
      ['Yscale', '지금 세로 크기'],
      ['Xpos', '지금 x 위치'],
      ['Ypos', '지금 y 위치'],
      ['Xvel', '지금 x 속도'],
      ['Yvel', '지금 y 속도'],
    ])
      items.push(AC_I(n, 'const', 'float', n, `바꾸는 오브젝트의 ${d} (setObjPos · setObjScale 안에서)`));
    const cpre = new RegExp(`\\b(${AC_ID})\\.obj\\.$`, 'u').exec(head);
    if (cpre && aliasLib(cpre[1]) === CAN_ID)
      return R(
        [
          AC_I(
            'setExistableScene',
            'func',
            '("장면", "id")',
            acCall('setExistableScene', [], after, '("$0", "id")'),
            'Canvas · 오브젝트가 있을 수 있는 장면 추가 ("*" = 모든 장면)',
          ),
          ...items.filter(i => i.kind === 'module'),
        ],
        true,
      );
    const me2 = acBelongs().ids.get(active);
    if (me2 && me2.size) {
      // 귀속된 파일: id 없이 = 자기 자신
      const who = [...me2].join(', ');
      for (const [n, d, doc] of OBJ_AC)
        if (!items.some(x => x.label === n)) items.push(AC_I(n, 'var', d, n, `자기 자신(${who}) 의 ${doc}`));
    }
    return R(items, true);
  }
  const mm = new RegExp(`(${AC_ID})\\.$`, 'u').exec(head);
  if (mm) {
    const lib = aliasLib(mm[1]);
    if (lib) return R(acMembers(lib, after, ext, idx), true);
    const isList =
      me.vars.some(v => v.name === mm[1] && isL(v.ty)) ||
      Object.keys(files).some(f => f !== active && acSyms(f).vars.some(v => v.pub && v.name === mm[1] && isL(v.ty)));
    if (!isList) return null;
    const semi = after.trim() === '' ? ';' : '';
    return R(
      [
        AC_I('add', 'func', '(값)', 'add($0)' + semi, '리스트 · 맨 뒤에 추가'),
        AC_I('insert', 'func', '(번호, 값)', 'insert($0)' + semi, '리스트 · 그 자리에 끼워 넣기'),
        AC_I('remove', 'func', '(번호)', 'remove($0)' + semi, '리스트 · 그 항목 빼기'),
        AC_I('clear', 'func', '()', 'clear()' + semi + '$0', '리스트 · 모두 비우기'),
        AC_I('length', 'var', 'int', 'length', '리스트 · 항목 개수'),
        AC_I('find', 'func', '(값) → int', 'find($0)', '리스트 · 값이 처음 나오는 번호 (없으면 0)'),
      ],
      true,
    );
  }
  if (head.endsWith('.')) return null;
  // Use …
  if (/^\s*[Uu]se\s+$/.test(head)) {
    const libs = [
      ['jawbreaker', 'jaw', '기본 라이브러리'],
      [ZER_ID, 'zer', '네트워크 · 서버 · 웹 API'],
      [STORE_ID, 'db', '저장 (서버 데이터)'],
      [PJ_ID, 'pj', '스크롤 페이지 (글 · 그림 · 단추 · 게임 칸)'],
      [DIS_ID, 'dis', '디스플레이 라이브러리'],
      [COL_ID, 'col', 'DisPlayer 하위 · 속도'],
      [CAN_ID, 'can', 'DisPlayer 하위 · 입력'],
      [MAG_ID, 'mag', 'DisPlayer 하위 · 이미지 · 소리 파일'],
      [SND_ID, 'sou', 'Magellan 하위 · 소리'],
      [CAM_ID, 'seo', 'Canvas 하위 · 카메라'],
      [OJE_ID, 'oje', '3D (DisPlayer 와 같이 못 씀)'],
      [YUN_ID, 'yun', 'obJector 하위 · 3D 카메라'],
      [BOX_ID, 'jook', 'obJector 하위 · 3D 충돌'],
      [WAK_ID, 'wak', 'DisPlayer · obJector 하위 · 말랑함'],
      [FLW_ID, 'fl', 'obJector 하위 · 액체'],
      [SFK_ID, 'sf', 'DisPlayer · obJector 하위 · 기체 · 연기'],
      ...[...idx.keys()].map(i => [i, i.slice(0, 1).toLowerCase(), idx.get(i).path]),
    ];
    /*DEV-START*/ for (const id of jbxAcLibs().keys())
      libs.push([id, id.slice(0, 3).toLowerCase(), tr('사용자 라이브러리')]); /*DEV-END*/
    return R(
      libs.map(([id, al, d]) => AC_I(id, 'module', d, after.trim() ? id : `${id} call \${${al}};`)),
      true,
    );
  }
  if (new RegExp(`^\\s*[Uu]se\\s+${AC_ID}\\s+$`, 'u').test(head))
    return R([AC_I('call', 'keyword', '별칭 지정', 'call ')], true);
  if (/^\s*[Uu]se\b/.test(head)) return null;
  // Lib 헤더
  if (/^\s*Lib\s+$/.test(head)) return R([AC_I('id', 'keyword', '라이브러리 id', 'id ')], true);
  if (new RegExp(`^\\s*Lib\\s+id\\s+${AC_ID}\\s+$`, 'u').test(head))
    return R([AC_I('parent', 'keyword', '부모 라이브러리', 'parent ', '', { retrigger: true })], true);
  if (/\bparent\s+$/.test(head))
    return R(
      [...idx.keys()].filter(i => i !== me.lib).map(i => AC_I(i, 'module', idx.get(i).path, i)),
      true,
    );
  if (/^\s*Lib\b/.test(head)) return null;
  {
    const m = /^\s*run\s((?:[^"{(]|"[^"]*"|\((?:[^")]|"[^"]*")*\))*)$/.exec(head); // run 과 { 사이: 꾸밈말 (이미 쓴 것 · 같이 못 쓰는 짝은 뺌)
    if (m && /\s$/.test(head)) {
      if (/\bcall\s+$/.test(head)) return null;
      const has = k => new RegExp('\\b' + k + '\\b').test(m[1].replace(/\([^)]*\)/g, ' '));
      return R(
        [
          ['belongClass', '("id", …)', 'belongClass("${1}") ', '클래스의 부품 run — jaw.runClass · hookClass 로 돎'],
          ['call', '이름', 'call ', 'run 에 이름을 붙임'],
          ['loadedAtStart', '', 'loadedAtStart ', '켜질 때 불러와 둠 — 이름(); · jaw.runLoaded("이름"); 으로 부름'],
          ['setCore', '(n)', 'setCore(${1}) ', 'n 번 코어에서 실행 (Lite 는 문법만)'],
          ['setMultiCore', '([a, b])', 'setMultiCore([${1}]) ', '고른 코어들에서 실행 (Lite 는 문법만)'],
          ['setVirtualCore', '(k)', 'setVirtualCore(${1}) ', '가상 코어 k 에 등록 (Lite 는 문법만)'],
        ]
          .filter(
            ([k]) =>
              !has(k) &&
              !(k === 'setCore' && has('setMultiCore')) &&
              !(k === 'setMultiCore' && has('setCore')) &&
              !(k === 'loadedAtStart' && /\b(?:belongClass|set(?:Multi|Virtual)?Core)\b/.test(m[1])) &&
              !(has('loadedAtStart') && k !== 'call'),
          )
          .map(([k, d, i, t]) => AC_I(k, 'keyword', d, i, t)),
        true,
      );
    }
  }
  // var …
  if (/\bvar\s+$/.test(head))
    return R(
      [AC_I('public', 'keyword', '프로젝트 전체 공유', 'public ', '', { retrigger: true }), ...acTypes(true)],
      true,
    );
  if (/\bvar\s+public\s+$/.test(head)) return R(acTypes(true), true);
  if (
    /\bvar\s+(public\s+)?(int|float|string|bit|list|compound|data|matrix\s*\[[^\]]*\]|\p{Lu}[\p{L}\p{N}_]*)\s+$/u.test(
      head,
    )
  )
    return R([AC_I('call', 'keyword', '이름 지정', 'call ')], true);
  if (/\b(call|func)\s+$/.test(head)) return null; // 새 이름을 짓는 자리
  // func 매개변수
  if (ext === 'jbl') {
    if (new RegExp(`\\bfunc\\s+${AC_ID}\\s*\\(([^)]*,)?\\s*$`, 'u').test(head)) return R(acTypes(false, true), true);
    if (new RegExp(`\\bfunc\\s+${AC_ID}\\s*\\([^)]*\\b(int|float|string|bit)\\s+$`, 'u').test(head)) return null;
  }
  if (cx.depth === 0) return R(TOP_SNIPS[ext].map(snipItem), false);
  // 블록 안 (문장 · 식)
  const midLine = /\S/.test(head.replace(/^\s*\}?\s*/, '')); // (0.9.10 · Dev. 0.9.9 와 같음) 줄 가운데 (식) 에는 문장 (if · loop · var) 을 내지 않음
  const items = [
    ...(midLine ? [] : STMT_SNIPS.map(snipItem)),
    AC_I('true', 'const', 'bit'),
    AC_I('false', 'const', 'bit'),
    ...acJawItems(ext, after),
  ];
  for (const u of me.uses)
    items.push(AC_I(u.alias, 'module', u.lib, u.alias + '.', '라이브러리 ' + u.lib, { retrigger: true }));
  items.push(
    AC_I('obj', 'keyword', '오브젝트', 'obj.', 'obj.id.Position / Scale / Color · obj.Xscale 등', { retrigger: true }),
  );
  items.push(...acVars(me, ext, idx));
  for (const t of acUserTypes())
    items.push(AC_I(t, 'func', 'Type', t + '($0)', '사용자 정의 타입 만들기 (필드 차례대로 · 덜 주면 기본값)'));
  if (ext === 'jbl') {
    const chain = [{ id: me.lib || '(이 파일)', path: active, sy: me }, ...(me.parent ? acChain(me.parent, idx) : [])];
    for (const L of chain)
      for (const f of L.sy.funcs)
        items.push(
          AC_I(
            f.name,
            'func',
            `(${f.params.map(p => p.ty + ' ' + p.name).join(', ')})`,
            acCall(
              f.name,
              f.params.map(p => p.ty),
              after,
            ),
            L.sy === me ? '이 라이브러리의 함수' : `부모 라이브러리 ${L.id} 의 함수`,
          ),
        );
  }
  return R(items, false);
}
function acScore(label, q) {
  // Dev. 와 같은 규칙: 앞이 맞는 것 먼저 · 그다음 안에 든 것 (글자를 건너뛰는 퍼지 매칭은 하지 않음)
  if (!q) return { s: 1, idx: [] };
  const L = label.toLowerCase(),
    Q = q.toLowerCase(),
    rng = (a, n) => [...Array(n).keys()].map(i => a + i);
  if (label.startsWith(q)) return { s: 5, idx: rng(0, q.length) };
  if (L.startsWith(Q)) return { s: 4, idx: rng(0, q.length) };
  const at = L.indexOf(Q);
  return at > 0 ? { s: 2, idx: rng(at, q.length) } : null;
}

/* ----- 팝업 ----- */
const AC = { open: false, items: [], sel: 0, from: 0, to: 0, q: '' };
let acBusy = false;
const acBox = document.createElement('div');
acBox.className = 'ac';
acBox.hidden = true;
acBox.innerHTML = '<div class="ac-list" role="listbox"></div><div class="ac-doc" hidden></div>';
ta.parentElement.appendChild(acBox);
const acList = acBox.firstChild,
  acDocEl = acBox.lastChild;
const acCtx = document.createElement('canvas').getContext('2d');

function acClose() {
  if (!AC.open) return;
  AC.open = false;
  acBox.hidden = true;
  acList.innerHTML = '';
}
function acUpdate(manual) {
  if (ta.readOnly || !projectOpen) {
    acClose();
    return;
  }
  let r;
  try {
    r = acCompute();
  } catch (e) {
    r = null;
    console.error('자동완성:', e);
  }
  if (!r || (!r.q && !manual && !r.allowEmpty)) {
    acClose();
    return;
  }
  const seen = new Set(),
    items = [];
  r.items
    .map(it => {
      const s = acScore(it.label, r.q);
      return s ? Object.assign(it, { score: s.s, idx: s.idx }) : null;
    })
    .filter(Boolean)
    .sort((a, b) => b.score - a.score || AC_KIND[a.kind][2] - AC_KIND[b.kind][2] || a.label.localeCompare(b.label))
    .forEach(it => {
      if (!seen.has(it.label)) {
        seen.add(it.label);
        items.push(it);
      }
    });
  if (!items.length || (!manual && items.length === 1 && items[0].label === r.q)) {
    acClose();
    return;
  }
  Object.assign(AC, { open: true, items: items.slice(0, 150), sel: 0, from: r.from, to: r.to, q: r.q });
  acBox.hidden = false;
  acRender();
  acPlace();
}
function acRender() {
  const frag = document.createDocumentFragment();
  AC.items.forEach((it, i) => {
    const k = AC_KIND[it.kind] || AC_KIND.keyword;
    const r = document.createElement('div');
    r.className = 'ac-row' + (i === AC.sel ? ' on' : '');
    r.dataset.i = i;
    r.setAttribute('role', 'option');
    const ic = document.createElement('span');
    ic.className = 'ac-ic';
    ic.textContent = k[0];
    ic.style.color = k[1];
    const lb = document.createElement('span');
    lb.className = 'ac-lb';
    const hs = new Set(it.idx);
    let h = '';
    [...it.label].forEach((ch, j) => {
      h += hs.has(j) ? `<b>${esc(ch)}</b>` : esc(ch);
    });
    lb.innerHTML = h;
    const dt = document.createElement('span');
    dt.className = 'ac-dt';
    dt.textContent = it.detail;
    r.append(ic, lb, dt);
    frag.appendChild(r);
  });
  acList.innerHTML = '';
  acList.appendChild(frag);
  acDoc();
}
function acDoc() {
  const it = AC.items[AC.sel];
  acDocEl.hidden = !(it && it.doc);
  if (it && it.doc) acDocEl.textContent = it.doc;
}
function acSelect(i) {
  const n = AC.items.length;
  if (!n) return;
  AC.sel = ((i % n) + n) % n;
  acList.querySelectorAll('.ac-row.on').forEach(r => r.classList.remove('on'));
  const r = acList.children[AC.sel];
  if (r) {
    r.classList.add('on');
    r.scrollIntoView({ block: 'nearest' });
  }
  acDoc();
  acPlace();
}
function acPlace() {
  if (!AC.open) return;
  const wrap = ta.parentElement,
    cs = getComputedStyle(ta),
    v = ta.value,
    pos = AC.from;
  const ls = v.lastIndexOf('\n', pos - 1) + 1;
  let line = 0;
  for (let i = 0; i < ls; i++) if (v.charCodeAt(i) === 10) line++;
  acCtx.font = `${cs.fontSize} ${cs.fontFamily}`;
  const x =
    parseFloat(cs.paddingLeft) + acCtx.measureText(v.slice(ls, pos).replace(/\t/g, '    ')).width - ta.scrollLeft;
  const y = parseFloat(cs.paddingTop) + line * LH - ta.scrollTop;
  const W = wrap.clientWidth,
    H = wrap.clientHeight;
  if (y < -LH || y > H) {
    acBox.style.visibility = 'hidden';
    return;
  }
  acBox.style.visibility = '';
  acList.style.maxHeight = '';
  let h = acBox.offsetHeight;
  const below = H - (y + LH) - 6,
    above = y - 6;
  let top;
  if (h <= below) top = y + LH + 2;
  else if (h <= above) top = y - h - 2;
  else {
    const room = Math.max(below, above),
      extra = h - acList.offsetHeight;
    acList.style.maxHeight = Math.max(48, room - extra) + 'px';
    h = acBox.offsetHeight;
    top = below >= above ? y + LH + 2 : y - h - 2;
  }
  const w = acBox.offsetWidth;
  acBox.style.left = Math.max(4, Math.min(x - 24, W - w - 4)) + 'px';
  acBox.style.top = Math.max(2, top) + 'px';
}
function acAccept(i) {
  const it = AC.items[i];
  if (!it) return;
  const v = ta.value,
    ls = v.lastIndexOf('\n', AC.from - 1) + 1,
    ind = /^[ \t]*/.exec(v.slice(ls))[0];
  let text = it.insert.replace(/\n/g, '\n' + ind),
    selA = -1,
    selB = -1,
    car = -1;
  const ph = /\$\{([^}]*)\}/.exec(text);
  if (ph) {
    selA = ph.index;
    selB = selA + ph[1].length;
    text = text.replace(ph[0], ph[1]);
  }
  const c0 = text.indexOf('$0');
  if (c0 >= 0) {
    text = text.replace('$0', '');
    if (selA < 0) car = c0;
    else if (c0 < selA) {
      selA -= 2;
      selB -= 2;
    }
  }
  const from = AC.from;
  acBusy = true;
  try {
    ta.setSelectionRange(from, AC.to);
    ins(text);
  } finally {
    acBusy = false;
  }
  if (selA >= 0) ta.setSelectionRange(from + selA, from + selB);
  else if (car >= 0) ta.setSelectionRange(from + car, from + car);
  acClose();
  if (it.retrigger) setTimeout(() => acUpdate(true), 0);
}
// 키보드 — true 를 돌려주면 에디터의 원래 키 처리를 건너뜀
function acKey(e) {
  if ((e.ctrlKey || e.metaKey) && (e.code === 'Space' || e.key === ' ')) {
    e.preventDefault();
    acUpdate(true);
    return true;
  }
  if (!AC.open || e.isComposing || e.keyCode === 229) return false;
  const stop = () => {
    e.preventDefault();
    e.stopPropagation();
    return true;
  };
  switch (e.key) {
    case 'ArrowDown':
      acSelect(AC.sel + 1);
      return stop();
    case 'ArrowUp':
      acSelect(AC.sel - 1);
      return stop();
    case 'PageDown':
      acSelect(Math.min(AC.items.length - 1, AC.sel + 8));
      return stop();
    case 'PageUp':
      acSelect(Math.max(0, AC.sel - 8));
      return stop();
    case 'Enter':
    case 'Tab': {
      if (e.shiftKey) {
        acClose();
        return false;
      }
      const it = AC.items[AC.sel];
      if (e.key === 'Enter' && it && it.label === AC.q && it.insert === it.label) {
        acClose();
        return false;
      } // 이미 다 친 단어면 줄바꿈
      acAccept(AC.sel);
      return stop();
    }
    case 'Escape':
      acClose();
      return stop();
    case 'ArrowLeft':
    case 'ArrowRight':
    case 'Home':
    case 'End':
      acClose();
      return false;
  }
  return false;
}
ta.addEventListener('input', e => {
  if (acBusy || ta.readOnly) return;
  const t = e.inputType || 'insertText';
  if (t === 'insertText' || t === 'insertCompositionText') acUpdate(false);
  else if (t.startsWith('delete')) {
    if (AC.open) acUpdate(false);
  } else acClose();
});
ta.addEventListener('mousedown', acClose);
ta.addEventListener('scroll', () => {
  if (AC.open) acPlace();
});
ta.addEventListener('blur', () =>
  setTimeout(() => {
    if (document.activeElement !== ta) acClose();
  }, 150),
);
addEventListener('resize', () => {
  if (AC.open) acPlace();
});
acBox.addEventListener('mousedown', e => e.preventDefault()); // 에디터 포커스 유지
acList.addEventListener('click', e => {
  const r = e.target.closest('.ac-row');
  if (r) acAccept(+r.dataset.i);
});
let acTouch = null;
acList.addEventListener(
  'touchstart',
  e => {
    const t = e.touches[0];
    acTouch = { x: t.clientX, y: t.clientY };
  },
  { passive: true },
);
acList.addEventListener('touchend', e => {
  const t = e.changedTouches[0],
    r = e.target.closest('.ac-row');
  if (acTouch && r && Math.abs(t.clientX - acTouch.x) < 8 && Math.abs(t.clientY - acTouch.y) < 8) {
    e.preventDefault();
    acAccept(+r.dataset.i);
  } // 탭 = 선택 (키보드 안 내려감)
  acTouch = null;
});

/* ----- tabs / path bar ----- */
function openFile(n, line) {
  if (!isDoc(n) && !isFileP(n)) return;
  if (!openTabs.includes(n)) openTabs.push(n);
  acClose();
  active = n;
  const iv = document.getElementById('imgview'),
    img = isImg(n) /*DEV-START*/ && !JBX_RE.test(n); /*DEV-END*/
  if (iv) {
    // 이미지 파일: 글자 대신 미리보기 (읽기 전용)
    iv.hidden = !img;
    if (img) {
      const im = document.getElementById('imgviewimg'),
        au = document.getElementById('audview'),
        cap = document.getElementById('imgcap'),
        snd = isAud(n),
        fnt = TTF_RE.test(n),
        fv = document.getElementById('fontview');
      im.hidden = snd || fnt;
      au.hidden = !snd;
      fv.hidden = !fnt;
      if (fnt) {
        // 글꼴 미리보기
        au.removeAttribute('src');
        cap.textContent = `${n} · dis.setFont("${n}");`;
        const fam = 'jbPrev' + ++fontPrevN;
        jbDataBuf(files[n] || '')
          .then(b => new FontFace(fam, b).load())
          .then(
            f => {
              document.fonts.add(f);
              fv.style.fontFamily = `"${fam}",sans-serif`;
            },
            () => {
              cap.textContent = `${n} · 글꼴을 읽지 못했습니다`;
            },
          );
      } else if (snd) {
        au.src = files[n] || '';
        cap.textContent = `${n} · mag.importFile("${n}") save as ("id");  →  sou.playSfx("스피커", "id", ms);`;
      } else {
        au.removeAttribute('src');
        im.onload = () => {
          cap.textContent = `${n} · ${im.naturalWidth} × ${im.naturalHeight} px · mag.importFile("${n}") save as ("id");`;
        };
        im.src = files[n] || '';
        cap.textContent = n;
      }
    } else {
      const au = document.getElementById('audview');
      if (au) {
        au.pause && au.pause();
      }
    }
  }
  ta.value = img ? '' : /*DEV-START*/ JBX_RE.test(n) ? jbxDocText(n) : /*DEV-END*/ getContent(n);
  ta.readOnly = isDoc(n) || isImg(n);
  errLine = line || 0;
  histSync(n); // (0.10.2) 열 때 검사하지 않음 (저장할 때만) 문법 검사 (JB 도 · 0.10.0)
  renderTabs();
  renderPath();
  render();
  ta.scrollTop = 0;
  ta.scrollLeft = 0;
  if (line) ta.scrollTop = Math.max(0, (line - 4) * LH);
  syncScroll();
  persist();
  if (!$('#explorer').hidden) renderExplorer();
}
function closeTab(n) {
  const i = openTabs.indexOf(n);
  if (i < 0) return;
  openTabs.splice(i, 1);
  if (n === active) {
    const next =
      openTabs[Math.min(i, openTabs.length - 1)] ||
      (isFileP('main.jb') ? 'main.jb' : Object.keys(files).find(isJbsRoot));
    if (next && !openTabs.includes(next)) openTabs.push(next);
    openFile(next);
  } else {
    renderTabs();
    persist();
  }
}
