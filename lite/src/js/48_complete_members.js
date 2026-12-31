function acSigSplit(d) {
  if (!d || d[0] !== '(') return null;
  let k = 0;
  for (let i = 0; i < d.length; i++) {
    if (d[i] === '(') k++;
    else if (d[i] === ')' && --k === 0) return [d.slice(1, i), d.slice(i + 1)];
  }
  return null;
}
function acSigArgs(s) {
  if (!s.trim()) return 0;
  let k = 0,
    n = 1;
  for (const c of s) {
    if ('[({'.includes(c)) k++;
    else if ('])}'.includes(c)) k--;
    else if (c === ',' && !k) n++;
  }
  return n;
}
function acTyped(lib, items) {
  // (0.10.2) 매개변수 도움말 = 형식.이름 (float.posX · int.type …) — Dev. 와 같은 표 (AC_TSIG)
  const m = AC_TSIG[lib];
  if (!m || !Array.isArray(items)) return items;
  return items.map(it => {
    if (!it || (it.kind !== 'func' && it.kind !== 'builtin')) return it;
    const v = m[it.label];
    if (!v) return it;
    const pp = acSigSplit(it.detail || '');
    let pick = v[0];
    if (v.length > 1 && pp) {
      const n = acSigArgs(pp[0]);
      pick = v.find(x => acSigArgs(x.slice(1, -1)) === n) || v[0];
    }
    return Object.assign({}, it, { detail: pick + (pp ? pp[1] : '') });
  });
}
function acMembers(lib, after, ext, idx) {
  return acTyped(lib, acMembers0(lib, after, ext, idx));
}
function acMembers0(lib, after, ext, idx) {
  /*DEV-START*/ {
    const x = jbxAcMembers(lib, after);
    if (x) return x;
  } /*DEV-END*/
  if (lib === 'jawbreaker') return acJawItems(ext, after);
  const STORE_DOCS = {
    'set': ['("모음", "키", 값)', 'Store · 키에 값을 넣음 (있으면 바꿈)'],
    'get': ['("모음", "키") as ("변수")', 'Store · 꺼냄 (없으면 기본값)'],
    'remove': ['("모음", "키")', 'Store · 키를 지움'],
    'keys': ['("모음") as ("compound 변수")', 'Store · 키 목록'],
    'append': ['("모음", 값)', 'Store · 맨 뒤에 쌓음'],
    'items': ['("모음") as ("compound 변수")', 'Store · 쌓인 것 모두'],
    'clear': ['("모음")', 'Store · 모음을 모두 지움'],
    'itemsRange': ['("모음", 시작, 개수) as ("compound 변수")', 'Store · 쌓인 것의 일부 (1 부터 · 음수 = 뒤에서)'],
    'keysRange': ['("모음", 시작, 개수) as ("compound 변수")', 'Store · 키 목록의 일부 (1 부터 · 음수 = 뒤에서)'],
    'itemAt': ['("모음", 번호) as ("변수")', 'Store · 쌓인 것 하나 (-1 = 마지막 · 없으면 기본값)'],
    'update': ['("모음", "키", "이름", 값)', 'Store · [[이름, 값], …] 값의 한 칸만 바꿈'],
    'flush': ['("모음")', 'Store · 디스크까지 확실히 씀 (EXE)'],
  };
  const PJ_DOCS = {
    'addTitle': ['("id", "제목")', '큰 제목 블록'],
    'addText': ['("id", "글")', '문단 블록'],
    'addImage': ['("id", "그림.png", 너비)', '그림 블록 (너비 px · 0 = 원래 크기)'],
    'addLink': ['("id", "글", "주소")', '링크 블록 (누르면 브라우저)'],
    'addButton': ['("id", "글")', '단추 블록 (pj.isClicked 로 확인)'],
    'addSpace': ['(높이)', '빈 칸 (px)'],
    'addCanvas': ['("id", [너비, 높이])', '게임 화면 칸 (페이지에 하나)'],
    'setText': ['("id", "글")', '블록의 글을 바꿈'],
    'setColor': ['("id", "#색")', '글자색 (단추는 바탕색)'],
    'removeItem': ['("id")', '블록을 뺌'],
    'clearPage': ['()', '모두 지움'],
    'setPageTitle': ['("탭 제목")', '창 · 탭 제목'],
    'setPageColor': ['("#배경", "#글자")', '페이지 바탕 · 글자색'],
    'scrollTo': ['("id")', '그 블록이 보이게 스크롤'],
  };
  if (lib === PJ_ID)
    return [
      ...Object.keys(PJ_FUNCS).map(n =>
        AC_I(n, 'builtin', PJ_DOCS[n][0], acCall(n, PJ_FUNCS[n].params, after), 'PageJaw · ' + PJ_DOCS[n][1]),
      ),
      AC_I('isClicked', 'func', '("id") → bit', 'isClicked("$0")', 'PageJaw · 단추가 눌렸으면 1'),
      AC_I('viewingX', 'var', 'float', 'viewingX', 'PageJaw · 지금 보는 자리 X (한 화면 = 1)'),
      AC_I('viewingY', 'var', 'float', 'viewingY', 'PageJaw · 지금 보는 자리 Y (한 화면 = 1)'),
      AC_I('pcdX', 'var', 'int', 'pcdX', 'PageJaw · 페이지 좌표 X (px)'),
      AC_I('pcdY', 'var', 'int', 'pcdY', 'PageJaw · 페이지 좌표 Y (px)'),
    ];
  if (lib === STORE_ID)
    return [
      AC_I('has', 'func', '("모음", "키") → bit', 'has("$0", "")', 'Store · 키가 있으면 1'),
      AC_I('count', 'func', '("모음") → int', 'count("$0")', 'Store · 키 수'),
      AC_I('length', 'func', '("모음") → int', 'length("$0")', 'Store · 쌓인 수'),
      ...Object.keys(STORE_FUNCS).map(n =>
        AC_I(n, 'builtin', STORE_DOCS[n][0], acCall(n, STORE_FUNCS[n].params, after), STORE_DOCS[n][1]),
      ),
    ];
  if (lib === ZER_ID)
    return [
      AC_I('peerOn', 'func', '("이름") → bit', 'peerOn("$0")', 'Zerver · 백엔드에 연결되어 있으면 1'),
      AC_I('peerMsgs', 'func', '("이름") → int', 'peerMsgs("$0")', 'Zerver · 쌓인 (아직 receive 하지 않은) 알림 수'),
      AC_I('clients', 'func', '("이름") → int', 'clients("$0")', 'Zerver · 서버: 지금 접속 수'),
      AC_I(
        'ping',
        'func',
        '("이름"[, 연결번호]) → int',
        'ping("$0")',
        'Zerver · 서버: 핑 ms (평균 · 그 접속 · -1 = 모름)',
      ),
      AC_I(
        'stats',
        'func',
        '("이름") → compound',
        'stats("$0")',
        'Zerver · 서버 데이터 [["이름", 값], …] (dis 로 모니터)',
      ),
      AC_I(
        'getHeader',
        'func',
        '(머리, "이름") → string',
        'getHeader($0)',
        'Zerver · 받은 HTTP 머리 (m[4][3]) 에서 그 값 (없으면 "")',
      ),
      AC_I(
        'getCookie',
        'func',
        '(머리, "이름") → string',
        'getCookie($0)',
        'Zerver · 받은 HTTP 머리 (m[4][3]) 의 쿠키 값 (없으면 "")',
      ),
      AC_I('conns', 'func', '("이름") → compound', 'conns("$0")', 'Zerver · 서버: [[연결번호, "보낸 곳", 핑], …]'),
      ...Object.keys(ZER_FUNCS).map(n =>
        AC_I(n, 'builtin', JAW_DOC[n][0], acCall(n, ZER_FUNCS[n].params, after), 'Zerver · ' + JAW_DOC[n][1]),
      ),
    ];
  if (lib === SND_ID)
    return [
      AC_I('setSpeaker', 'func', '("id")', acCall('setSpeaker', ['string'], after), 'soundMaster · 스피커 만들기'),
      AC_I(
        'playSfx',
        'func',
        '("스피커", "소리", ms)',
        acCall('playSfx', [], after, '("$0", "", 0)'),
        'soundMaster · 한 번 재생 (ms 까지 · 0 = 끝까지)',
      ),
      AC_I(
        'repeatPart',
        'func',
        '("스피커", "소리", 시작 ms, 끝 ms)',
        acCall('repeatPart', [], after, '("$0", "", 0, -1)'),
        'soundMaster · 시작 ~ 끝 구간 무한 반복 (끝 음수 = 소리 끝까지)',
      ),
      AC_I(
        'introPart',
        'func',
        '("스피커", "소리", 시작 ms, 끝 ms)',
        acCall('introPart', [], after, '("$0", "", 0, -1)'),
        'soundMaster · 처음부터 재생한 뒤 시작 ~ 끝 구간 무한 반복',
      ),
      AC_I(
        'repeatingPlay',
        'func',
        '("스피커", "소리", 횟수)',
        acCall('repeatingPlay', [], after, '("$0", "", 0)'),
        'soundMaster · 반복 재생 (0 = 무한)',
      ),
      AC_I('setVol', 'func', '("스피커", 0~255)', acCall('setVol', [], after, '("$0", 255)'), 'soundMaster · 볼륨'),
      AC_I(
        'break',
        'func',
        '("스피커")',
        acCall('break', ['string'], after),
        'soundMaster · 스피커 소리 끄기 (페이드 아웃)',
      ),
      AC_I(
        'break',
        'func',
        '("스피커", true)',
        acCall('break', ['string', 'bit'], after),
        'soundMaster · 스피커 소리 바로 끄기 (페이드 무시)',
      ),
      AC_I(
        'setFadein',
        'func',
        '("스피커", ms)',
        acCall('setFadein', [], after, '("$0", 300)'),
        'soundMaster · 켜질 때 페이드',
      ),
      AC_I(
        'setFadeout',
        'func',
        '("스피커", ms)',
        acCall('setFadeout', [], after, '("$0", 300)'),
        'soundMaster · 꺼질 때 페이드',
      ),
      AC_I('spk', 'keyword', '스피커', 'spk.', 'sou.spk.스피커.belongto("오브젝트") — 공간 음향', { retrigger: true }),
    ];
  if (lib === CAM_ID)
    return [
      AC_I('setUpCam', 'func', '()', acCall('setUpCam', [], after), 'SeongBin · 카메라 기능 켜기'),
      AC_I(
        'setCam',
        'func',
        '("이름")',
        acCall('setCam', ['string'], after),
        'SeongBin · 카메라 만들기 (id "cam.이름")',
      ),
      AC_I(
        'setMainCamas',
        'func',
        '("이름")',
        acCall('setMainCamas', ['string'], after),
        'SeongBin · 지금 장면의 메인 카메라',
      ),
      AC_I('cam', 'keyword', '카메라', 'cam.', 'seo.cam.이름.setZoom / moveCamto / follow / followOut', {
        retrigger: true,
      }),
    ];
  if (lib === MAG_ID)
    return [
      AC_I(
        'importFolder',
        'func',
        '("경로")',
        acCall('importFolder', ['string'], after),
        'Magellan · 폴더 안 파일에 모두 이름 붙이기 (이름 = 확장자를 뺀 파일 이름)',
      ),
      AC_I(
        'importFile',
        'func',
        '("경로") save as ("id")',
        acCall('importFile', [], after, '("$0") save as ("")'),
        'Magellan · 경로에 짧은 이름 붙이기 (프로그램 전체 공유 · 복사하지 않음)',
      ),
      AC_I(
        'setasTexture',
        'func',
        '("이미지 이름", [x1, y1], [x2, y2]) save as ("id")',
        acCall('setasTexture', [], after, '("$0", [0, 0], [32, 32]) save as ("")'),
        'Magellan · 이미지의 그 부분을 텍스쳐로 (텍스쳐 id)',
      ),
      AC_I(
        'wearTexture',
        'func',
        '("오브젝트 id", "텍스쳐 id")',
        acCall('wearTexture', [], after, '("$0", "")'),
        'Magellan · 오브젝트에 텍스쳐 입히기 ("" = 벗기기)',
      ),
      AC_I(
        'setasAnime',
        'func',
        '(["텍스쳐", …], ms, "id")',
        acCall('setasAnime', [], after, '(["$0"], 100, "")'),
        'Magellan · 텍스쳐들을 ms 간격으로 이어 애니메이션',
      ),
      AC_I(
        'obj',
        'keyword',
        '오브젝트',
        'obj.',
        'mag.obj.id.runAnime("애니", 배속) · applyAnime · breakAnime · animeFrame',
        { retrigger: true },
      ),
      AC_I(
        'setObjTexture',
        'func',
        '("id", "이미지 이름", [x1, y1], [x2, y2])',
        acCall('setObjTexture', [], after, '("$0", "", [0, 0], [32, 32])'),
        'Magellan · 오브젝트에 이미지의 그 부분을 바로 입힘 (예전 방식)',
      ),
    ];
  if (lib === CAN_ID)
    return [
      AC_I('ScreenClicked', 'var', 'bit', 'ScreenClicked', 'Canvas · 화면을 누르고 있으면 1'),
      AC_I('ScreenRightClicked', 'var', 'bit', 'ScreenRightClicked', 'Canvas · 오른쪽 단추를 누르고 있으면 1'),
      AC_I(
        'setUi',
        'func',
        '("id")',
        acCall('setUi', ['string'], after),
        'Canvas · 오브젝트를 카메라에 고정 (UI · 위치 = 화면 좌표)',
      ),
      AC_I(
        'bindInput',
        'func',
        '("버튼 id") to ("키")',
        acCall('bindInput', [], after, '("$0") to ("")'),
        'Canvas · 버튼을 누르는 동안 그 키를 누른 것으로 (jaw.isKeyInput)',
      ),
      AC_I(
        'setasButton',
        'func',
        '("id")',
        acCall('setasButton', ['string'], after),
        'Canvas · 오브젝트를 버튼으로 (can.obj.id.IsButtonClicked)',
      ),
      AC_I(
        'setInputBox',
        'func',
        '([x, y], [w, h], "id", "안내 글", 색)',
        acCall('setInputBox', [], after, '([$0], [300, 40], "id", "", "#ffffff")'),
        'Canvas · 화면에 글자 입력칸을 만듦',
      ),
      AC_I(
        'setInputMode',
        'func',
        '("id", "text")',
        acCall('setInputMode', [], after, '("$0", "text")'),
        'Canvas · 입력칸 종류 (text · number · password · multi)',
      ),
      AC_I(
        'setInputMax',
        'func',
        '("id", n)',
        acCall('setInputMax', [], after, '("$0", 10)'),
        'Canvas · 입력칸 글자 수 최대 (0 = 없음)',
      ),
      AC_I(
        'setInputText',
        'func',
        '("id", "글")',
        acCall('setInputText', [], after, '("$0", "")'),
        'Canvas · 입력칸 내용을 바꿈',
      ),
      AC_I('focusInput', 'func', '("id")', acCall('focusInput', ['string'], after), 'Canvas · 입력칸을 고름 ("" = 풂)'),
      AC_I('FocusedInput', 'var', 'string', 'FocusedInput', 'Canvas · 지금 고른 입력칸 id'),
      AC_I('setUpScene', 'func', '()', acCall('setUpScene', [], after), 'Canvas · 장면 기능 켜기'),
      AC_I('nameScene', 'func', '("이름")', acCall('nameScene', ['string'], after), 'Canvas · 지금 장면에 이름 붙이기'),
      AC_I('setScene', 'func', '("이름")', acCall('setScene', ['string'], after), 'Canvas · 새 장면 만들기'),
      AC_I(
        'popupScene',
        'func',
        '("이름")',
        acCall('popupScene', ['string'], after),
        'Canvas · 지금 장면을 멈춰 두고 그 장면을 엶 (closeScene 으로 닫음)',
      ),
      AC_I('closeScene', 'func', '()', acCall('closeScene', [], after), 'Canvas · 팝업 장면 닫기 → 멈춘 장면이 이어서'),
      AC_I('sendtoScene', 'func', '("이름")', acCall('sendtoScene', ['string'], after), 'Canvas · 그 장면으로 이동'),
      AC_I('SceneName', 'var', 'string', 'SceneName', 'Canvas · 지금 장면 이름'),
      AC_I(
        'BelongScene',
        'func',
        '("장면")',
        acCall('BelongScene', [], after, '("$0")'),
        'Canvas · run{ } 안 · 이 파일 전체를 장면에 귀속 (그 장면에 들어오면 실행)',
      ),
      AC_I('obj', 'keyword', '오브젝트', 'obj.', 'can.obj.id.isMouseTouched — 마우스가 오브젝트 위에 있으면 1', {
        retrigger: true,
      }),
      AC_I('MouseX', 'var', 'float', 'MouseX', 'Canvas · 마우스(터치) x 위치 — 가운데 0, 오른쪽 +'),
      AC_I('MouseY', 'var', 'float', 'MouseY', 'Canvas · 마우스(터치) y 위치 — 가운데 0, 위쪽 +'),
      AC_I('Wheel', 'var', 'float', 'Wheel', 'Canvas · 휠 · 터치패드 누적값 (한 칸 위 +1)'),
      AC_I('TouchCount', 'var', 'int', 'TouchCount', 'Canvas · 화면에 닿은 손가락 수'),
      AC_I('Touch1X', 'var', 'float', 'Touch1X', 'Canvas · 첫째 손가락 x'),
      AC_I('Touch1Y', 'var', 'float', 'Touch1Y', 'Canvas · 첫째 손가락 y'),
      AC_I('Touch2X', 'var', 'float', 'Touch2X', 'Canvas · 둘째 손가락 x'),
      AC_I('Touch2Y', 'var', 'float', 'Touch2Y', 'Canvas · 둘째 손가락 y'),
    ];
  if (lib === COL_ID)
    return [
      AC_I(
        'setVelocity',
        'func',
        '("id", [x, y])',
        acCall('setVelocity', [], after, '("$0", [0, 0])'),
        'colliders · 속도 벡터 (px/초, 위쪽 +) · [0, 0] 이면 멈춤',
      ),
      AC_I(
        'setVelocityX',
        'func',
        '("id", 속도)',
        acCall('setVelocityX', [], after, '("$0", 0)'),
        'colliders · 가로 속도만 (세로는 그대로)',
      ),
      AC_I(
        'setVelocityY',
        'func',
        '("id", 속도)',
        acCall('setVelocityY', [], after, '("$0", 0)'),
        'colliders · 세로 속도만 (가로는 그대로 · 위쪽 +)',
      ),
      AC_I(
        'setAnchor',
        'func',
        '("id", bit)',
        acCall('setAnchor', [], after, '("$0", true)'),
        'colliders · 묶어두기 (true) / 풀기 (false)',
      ),
      AC_I(
        'setCollider',
        'func',
        '([x, y], [가로, 세로], "id", 탄성, 중력)',
        acCall('setCollider', [], after, '([0, 0], [$0, ], "id", 0.5, true)'),
        'colliders · 콜라이더 만들기 (id 오브젝트가 있으면 붙음)',
      ),
      AC_I(
        'setTrigger',
        'func',
        '([x, y], [가로, 세로], "id", hold)',
        acCall('setTrigger', [], after, '([0, 0], [$0, ], "id", false)'),
        'colliders · 충돌 없는 판정 영역 → obj.id.IsTrigged · TriggedId',
      ),
      AC_I(
        'setGravity',
        'func',
        '(f)',
        acCall('setGravity', [], after, '($0)'),
        'colliders · 중력 배율 (1 = 980 px/초², 0 = 무중력, 음수 = 위쪽)',
      ),
      AC_I(
        'setColliderVisible',
        'func',
        '(bit)',
        acCall('setColliderVisible', [], after, '(true$0)'),
        'colliders · 콜라이더 테두리 보이기 (기본: 안 보임)',
      ),
      AC_I(
        'setLink',
        'func',
        '("id1", "id2")',
        acCall('setLink', [], after, '("$0", "")'),
        'colliders · 두 오브젝트를 묶음 (dis.setLink 와 같음) — 같이 움직임',
      ),
      AC_I(
        'obj',
        'keyword',
        '오브젝트',
        'obj.',
        'col.obj.id.isCollided · collidedObj · setObjMaterialAs — 부딪힘 알림 · 머티리얼',
        { retrigger: true },
      ),
      ...acSpec(COL_FUNCS, after, 'colliders', [
        'setMaterial',
        'setObjMaterialAs',
        'setCenter',
        'setMassCenter',
        'setMass',
        'push',
        'setSpin',
      ]),
    ];
  if (lib === OJE_ID)
    return [
      ...acSpec(OJE_FUNCS, after, 'obJector').map(x =>
        x.label === 'setPanel'
          ? AC_I(
              'setPanel',
              'func',
              '([x, y, z], [x, y, z], "…", "#색")',
              acCall('setPanel', [], after, '([$0, 0, 0], [2, 2, 0], "", "#ffffff")'),
              'obJector · 판 (두 점 = 마주 보는 꼭짓점 · 앞 id_1 = 1점 왼아래 · 2점 오른위로 보이는 쪽)',
            )
          : x,
      ),
      AC_I(
        'rotateObj',
        'func',
        '("id", "축", 각도, 종류) for ms',
        acCall('rotateObj', [], after, '("$0", "y", 90, 3) for 500'),
        'obJector · 3D 모델을 축 하나로 각도만큼 더 돌림 (종류 0 ~ 6 = moveEase 와 같음 · 기다리지 않음 · for 를 빼면 1000ms)',
      ),
      ...acSpec(DIS_FUNCS, after, 'obJector (2D = UI)').filter(x => !Object.hasOwn(OJE_FUNCS, x.label)),
    ];
  if (lib === YUN_ID)
    return [
      ...acSpec(YUN_FUNCS, after, 'YunMint'),
      AC_I(
        'cam',
        'keyword',
        '카메라',
        'cam.',
        'yun.cam.이름.setZoom / moveCamto / rotateCam / lookAt / follow / followOut / setFov / orbit',
        { retrigger: true },
      ),
    ];
  if (lib === FLW_ID)
    return [
      ...acSpec(FLW_FUNCS, after, 'Fluwery'),
      AC_I('count', 'func', '("id") → int', 'count("$0")', 'Fluwery · 그 액체의 입자 수'),
    ];
  if (lib === SFK_ID)
    return [
      ...acSpec(SFK_FUNCS3, after, 'SteamFunk'),
      AC_I(
        'density',
        'func',
        '("id", 자리) → float',
        'density("$0", [0, 0, 0])',
        'SteamFunk · 그 자리의 연기 짙기 (상자 밖 0)',
      ),
      AC_I('total', 'func', '("id") → float', 'total("$0")', 'SteamFunk · 연기 전체 양 (없으면 0)'),
    ];
  if (lib === WAK_ID)
    return [
      ...acSpec(WAK_FUNCS3, after, 'wakppuBall'),
      AC_I(
        'getVunerable',
        'func',
        '([x, y, z], "id") → float',
        'getVunerable([$0], "")',
        'wakppuBall · 그 격자 점의 취약점 Force (아니면 0)',
      ),
      AC_I(
        'obj',
        'keyword',
        '오브젝트',
        'obj.',
        'wak.obj.id.softBody · squashable · deformable (bit · 읽기 · 쓰기) · pieces (int · 읽기 전용)',
        { retrigger: true },
      ),
    ];
  if (lib === BOX_ID)
    return [
      ...acSpec(BOX_FUNCS, after, 'jook'),
      AC_I('isColRotEnabled', 'var', 'bit', 'isColRotEnabled', 'jook · 회전 물리가 켜졌으면 1'),
      AC_I(
        'obj',
        'keyword',
        '오브젝트',
        'obj.',
        'jook.obj.id.isCollided · collidedObj · angle.X / Y / Z · setObjMaterialAs',
        { retrigger: true },
      ),
    ];
  if (lib === DIS_ID) {
    const out = [
      AC_I(
        'BelongObj',
        'func',
        '("id")',
        acCall('BelongObj', [], after, '("$0")'),
        'DisPlayer · run{ } 안 · 이 파일 전체를 오브젝트에 귀속 (그 오브젝트가 생기면 실행)',
      ),
    ];
    out.push(
      ...Object.keys(DIS_FUNCS).map(n => {
        const D = DIS_DOCS[n] || ['()', ''];
        return AC_I(n, 'func', D[0], acCall(n, DIS_FUNCS[n].params, after, DIS_INS[n] || null), 'DisPlayer · ' + D[1]);
      }),
    );
    for (const n of DIS_VARS) out.push(AC_I(n, 'var', DIS_DOCS[n][0], n, 'DisPlayer · ' + DIS_DOCS[n][1]));
    return out;
  }
  const out = [];
  for (const L of acChain(lib, idx)) {
    const from = L.id === lib ? L.id : `${L.id} (부모)`;
    for (const f of L.sy.funcs)
      out.push(
        AC_I(
          f.name,
          'func',
          `(${f.params.map(p => p.ty + ' ' + p.name).join(', ')})${f.ret ? ' → ' + f.ret : ''}`,
          acCall(
            f.name,
            f.params.map(p => p.ty),
            after,
          ),
          from + ' · ' + L.path,
        ),
      );
    for (const x of L.sy.vars)
      out.push(AC_I(x.name, x.pub ? 'pub' : 'var', (x.pub ? 'public ' : '') + x.ty, x.name, from + ' 의 변수'));
  }
  return out;
}
