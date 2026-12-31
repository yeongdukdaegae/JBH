function abbrExpand(toks) {
  // (0.10.2) 준말 — 'Use 라이브러리 call 별칭' 의 '별칭.준말' 을 원래 이름으로 (C 엔진 parse.c 와 같음)
  const al = {};
  for (let i = 0; i + 3 < toks.length; i++) {
    const t = toks[i];
    if (t.t !== 'kw' || (t.v !== 'Use' && t.v !== 'use') || toks[i + 1].t !== 'id') continue;
    for (let k = i + 2; k < toks.length && k < i + 5; k++)
      if (toks[k].t === 'kw' && toks[k].v === 'call' && toks[k + 1] && toks[k + 1].t === 'id') {
        const L = Object.keys(JB_ABBR).find(x => x.toLowerCase() === toks[i + 1].v.toLowerCase());
        if (L) al[toks[k + 1].v] = JB_ABBR[L];
        break;
      }
  }
  if (!Object.keys(al).length) return;
  for (let i = 0; i + 2 < toks.length; i++) {
    const t = toks[i],
      d = toks[i + 1],
      n = toks[i + 2];
    if (
      t.t !== 'id' ||
      d.t !== 'op' ||
      d.v !== '.' ||
      n.t !== 'id' ||
      (i > 0 && toks[i - 1].t === 'op' && toks[i - 1].v === '.')
    )
      continue;
    const tb = al[t.v];
    if (tb && Object.prototype.hasOwnProperty.call(tb, n.v)) n.v = tb[n.v];
  }
}
function parse(toks, file, kind) {
  abbrExpand(toks);
  let p = 0;
  const ast = [];
  const T = () => toks[p];
  const isOp = v => T().t === 'op' && T().v === v;
  const isKw = v => T().t === 'kw' && T().v === v;
  const E = (m, line) => new JBError(m, line ?? T().line, file);
  const desc = t => (t.t === 'eof' ? '파일 끝' : t.t === 'str' ? '문자열' : `'${t.v}'`);
  const N = (k, line, o) => Object.assign({ k, line, file }, o);
  const missLine = () => (p > 0 && toks[p - 1].line < T().line ? toks[p - 1].line : T().line); // (0.10.2) 빠진 것이 다음 줄에서 드러나면 앞 토큰의 줄
  function opx(v) {
    if (!isOp(v)) throw E(`'${v}' 이(가) 필요합니다 (현재: ${desc(T())})`, missLine());
    return toks[p++];
  }
  function semi() {
    if (!isOp(';')) throw E(`문장 끝에 ';' 이(가) 필요합니다`, toks[p - 1].line);
    p++;
  }
  function ident(what) {
    // 같은 줄에 예약어를 이름으로 적음 (int to = 3; 등)
    if (
      (T().t === 'kw' || T().t === 'type') &&
      p > 0 &&
      toks[p - 1].line === T().line &&
      !(toks[p + 1].t === 'id' && T().t === 'type')
    )
      throw E(`'${T().raw || T().v}' 은(는) 예약어라 이름으로 쓸 수 없습니다 — 다른 이름을 쓰세요`);
    if (T().t !== 'id') throw E(`${what}이(가) 필요합니다 (현재: ${desc(T())})`, missLine());
    return toks[p++];
  }

  // "...%이름%..." → "" + 이름 + "..." (%% 는 % 글자)
  function strNode(t) {
    const s = t.v;
    if (!s.includes('%') || t.raw === 'link') return N('str', t.line, { v: s, lit: true }); // 링크 [[…]] 의 주소는 %…% 를 읽지 않음
    const parts = [];
    let lit = '',
      i = 0;
    const flush = () => {
      if (lit) {
        parts.push(N('str', t.line, { v: lit }));
        lit = '';
      }
    };
    while (i < s.length) {
      const c = s[i];
      if (c === '%') {
        if (s[i + 1] === '%') {
          lit += '%';
          i += 2;
          continue;
        }
        let m = INTRE.exec(s.slice(i));
        if (!m) {
          // %리스트[번호]% · %행렬[행, 열]% · %c[1][2]% · %별칭.변수[i]% — 대괄호 안은 식
          const mi = IDXRE.exec(s.slice(i));
          if (mi) {
            let j = i + mi[0].length,
              ok = false;
            while (s[j] === '[') {
              let d = 0,
                k = j;
              for (; k < s.length; k++) {
                if (s[k] === '[') d++;
                else if (s[k] === ']' && --d === 0) break;
                else if (s[k] === '%' || s[k] === '"') break;
              }
              if (s[k] !== ']') break;
              j = k + 1;
              ok = true;
            }
            if (ok && s[j] === '%') {
              const src = s.slice(i + 1, j);
              let sub;
              try {
                sub = lex(src, file);
              } catch (e) {
                throw E(`문자열 안의 %${src}% 을(를) 읽을 수 없습니다 — ${e.message}`, t.line);
              }
              for (const q of sub) q.line = t.line;
              const sv = toks,
                sp = p;
              toks = sub;
              p = 0;
              let e;
              try {
                e = primary();
                if (T().t !== 'eof') throw E(`문자열 안의 %${src}% 은(는) 변수[번호] 형태여야 합니다`, t.line);
              } finally {
                toks = sv;
                p = sp;
              }
              flush();
              parts.push(e);
              i = j + 1;
              continue;
            }
          }
        }
        const seg = m ? m[1].split('.') : null;
        const isObj = seg && seg[0] === 'obj' && seg.length > 1,
          oid = isObj && seg.length === 3 ? seg[1] : null,
          on = isObj ? seg[seg.length - 1] : null;
        const comp = isObj ? objCompNode(N, t.line, oid, on) : null;
        const key = isObj && !comp ? hget(OBJ_PROPS, on.toLowerCase()) : null;
        const ovar = isObj && !comp && !key && oid !== null;
        if (m && (!isObj || comp || key || ovar)) {
          flush();
          if (comp) parts.push(comp);
          else if (key) parts.push(N('objprop', t.line, { id: oid, prop: on, key }));
          else if (ovar) parts.push(N('objvar', t.line, { id: oid, name: on }));
          else if (seg.length === 3 && seg[2] === 'length')
            parts.push(
              N('field', t.line, { base: N('member', t.line, { lib: seg[0], name: seg[1] }), name: 'length' }),
            );
          else if (seg.length === 2) parts.push(N('member', t.line, { lib: seg[0], name: seg[1] }));
          else parts.push(N('id', t.line, { name: seg[0] }));
          i += m[0].length;
          continue;
        }
      }
      lit += c;
      i++;
    }
    if (!parts.length) return N('str', t.line, { v: lit, lit: true });
    flush();
    let e = N('str', t.line, { v: '' });
    for (const q of parts) e = N('bin', t.line, { op: '+', l: e, r: q });
    e.lit = true;
    return e;
  }
  // 뒤에 [i, j] 가 오면 행렬 성분
  function withIdx(base) {
    // 이어 쓸 수 있음: c[3][1] · c[2][1, 2]
    while (isOp('[')) {
      const o = toks[p++];
      const i = expr();
      if (isOp(']')) {
        p++;
        base = N('idx', o.line, { base, i, j: null });
        continue;
      }
      if (!isOp(',')) throw E('행렬 성분은 [행, 열], 리스트 항목은 [번호] 로 씁니다 (예: m[1, 2] · list[3])');
      p++;
      const j = expr();
      opx(']');
      base = N('idx', o.line, { base, i, j });
    }
    return base;
  }
  // [1, 2, 3 | 4, 5, 6]  — ',' 는 다음 열, '|' 는 다음 행
  function matLit(t) {
    if (isOp(']')) {
      p++;
      return N('mat', t.line, { rows: [[]], empty: true });
    } // [] = 빈 리스트 · compound (행렬로는 못 씀)
    const rows = [[]];
    for (;;) {
      rows[rows.length - 1].push(expr());
      if (isOp(',')) {
        p++;
        continue;
      }
      if (isOp('|')) {
        p++;
        rows.push([]);
        continue;
      }
      break;
    }
    opx(']');
    if (rows.some(r => r.length !== rows[0].length))
      throw E(`행렬의 각 행은 성분 개수가 같아야 합니다 (${rows.map(r => r.length).join(' / ')})`, t.line);
    return N('mat', t.line, { rows });
  }
  // obj.id.Position / obj.id.Scale / obj.id.Color   ·   obj.Xscale 같은 '지금 값'
  function objRef(t) {
    opx('.');
    const a = ident('오브젝트 id (또는 Xscale · Yscale · Xpos · Ypos)');
    if (isOp('.')) {
      p++;
      const b = ident(
        '속성 이름 (Position, Scale, Velocity, Color, Text, Xpos, Ypos, Xscale, Yscale, Xvel, Yvel) 또는 귀속된 파일의 변수 이름',
      );
      const comp = objCompNode(N, t.line, a.v, b.v);
      if (comp) return comp;
      const key = hget(OBJ_PROPS, b.v.toLowerCase());
      if (!key) return N('objvar', t.line, { id: a.v, name: b.v }); // dis.BelongObj 로 귀속된 파일의 변수
      return N('objprop', t.line, { id: a.v, prop: b.v, key });
    }
    const k = hget(OBJ_KEEP, a.v.toLowerCase());
    if (k) return N('objkeep', t.line, { name: a.v, key: k });
    const key = hget(OBJ_PROPS, a.v.toLowerCase());
    if (key) return N('objprop', t.line, { id: null, prop: a.v, key }); // 귀속된 파일에서: 자기 자신
    throw E(
      `'obj.${a.v}' 을(를) 알 수 없습니다 — obj.id.Position 처럼 쓰거나, obj.Xscale · obj.Yscale · obj.Xpos · obj.Ypos · obj.Xvel · obj.Yvel 을 쓰세요`,
      a.line,
    );
  }
  // cam.id.속성 = 카메라 오브젝트 (id "cam.id") — obj.id.속성 과 같음
  // cam.id.속성 · spk.id.속성 = 카메라 · 스피커 오브젝트 (id "cam.id" · "spk.id") — obj.id.속성 과 같음
  function camRef(t) {
    const r = objRef(t),
      pre = t.v,
      what = pre === 'cam' ? '카메라' : '스피커';
    const fix = x => {
      if (x.k === 'idx') return fix(x.base);
      if (x.k === 'objprop' || x.k === 'objvar') {
        if (x.id === null) throw E(`${what}는 ${pre}.id.${x.prop || x.name} 처럼 id 를 써야 합니다`, t.line);
        x.id = pre + '.' + x.id;
        return;
      }
      throw E(`${what}는 ${pre}.id.Position · ${pre}.id.Xpos 처럼 씁니다`, t.line);
    };
    fix(r);
    return r;
  }
  function args() {
    opx('(');
    const a = [];
    if (!isOp(')')) {
      for (;;) {
        a.push(expr());
        if (isOp(',')) {
          p++;
          continue;
        }
        break;
      }
    }
    opx(')');
    return a;
  }
  // data.이름.명령어(…) — data 변수의 일부분 (getPart · setPart)
  // (0.10.1 · 사용자) returnVal(값) = 값을 돌려주는 return(값) 의 새 이름 (return(값) 도 그대로) · 반복 처음으로는 return()
  function retVal(c) {
    if (c.name === 'returnVal') {
      if (c.args.length === 0) {
        c.name = 'return';
        c.leave = true;
        c.args = [N('num', c.line, { v: 0, isFloat: false, raw: '0' })];
        return c;
      } // (0.10.2) returnVal(); = 값 없는 함수를 바로 끝냄
      if (c.args.length !== 1)
        throw E(
          'returnVal 은 값 하나를 돌려줄 때 씁니다 (예: returnVal(x * 2);) — 값 없이 함수를 끝내려면 returnVal(); · 반복 처음으로 돌아가려면 return() 을 쓰세요',
          c.line,
        );
      c.name = 'return';
    }
    return c;
  }
  function dataRef() {
    p++;
    opx('.');
    const a = ident('data 변수 이름');
    opx('.');
    const f = ident('명령어 이름 (getPart · setPart)');
    if (!isOp('(')) throw E(`'data.${a.v}.${f.v}' 다음에는 ( ) 가 필요합니다`, f.line);
    return { a, f, args: args() };
  }
  // (0.10.1) 값.필드.필드[번호] … — 사용자 정의 타입의 필드 (검사기가 타입인지 봄)
  function fieldChain(x) {
    while (isOp('.') && toks[p + 1].t === 'id') {
      p++;
      const f = ident('필드 이름');
      if (isOp('(') && ['add', 'insert', 'remove', 'clear', 'find'].includes(f.v))
        return N('call', f.line, { lib: null, name: f.v, of: x, args: args() }); // zz.items.find(5) · hero.bag.add(2);
      if (isOp('('))
        throw E(
          `'.${f.v}' 다음에 ( ) 를 쓸 수 없습니다 — 타입의 필드는 값이고, 함수는 ${f.v}(값) 처럼 부릅니다`,
          f.line,
        );
      x = withIdx(N('field', f.line, { base: x, name: f.v }));
    }
    return x;
  }
  function dblName(t) {
    if (t.t === 'type' && t.raw) {
      t.t = 'id';
      t.v = t.raw;
    }
  } // (0.10.1) 식 · 문장 머리에는 형식이 오지 않음 → double = 이름 (parse.c 와 같음)
  // 값 자리의 조건: [p] or [q] · ([p] and [q]) or [r] — 짝이 되는 괄호 뒤에 잇는 말이 오면 조건 (parse.c 의 condVal 과 같음)
  function condVal() {
    const op = (t, ...v) => !!t && t.t === 'op' && v.includes(t.v);
    const n1 = toks[p + 1];
    if (isOp('(') && !op(n1, '[') && !(n1.t === 'id' && n1.v === 'not')) return false;
    let k = p,
      d = 0;
    for (; ; k++) {
      const t = toks[k];
      if (!t || t.t === 'eof') return false;
      if (op(t, '[', '(', '{')) d++;
      else if (op(t, ']', ')', '}') && --d === 0) break;
    }
    const w = toks[k + 1],
      n = toks[k + 2];
    if (!w || !n) return false;
    if (
      !(w.t === 'id' && ['and', 'or', 'xor', 'nand', 'nor'].includes(w.v)) &&
      !(op(w, '&&', '||') && isOp('['))
    )
      return false;
    return op(n, '[', '(') || (n.t === 'id' && n.v === 'not');
  }
  function primary() {
    const t = T();
    if (
      t.t === 'type' &&
      p > 0 &&
      toks[p - 1].t === 'op' &&
      toks[p - 1].v === ',' &&
      toks[p + 1].t === 'op' &&
      (toks[p + 1].v === ')' || (t.v === 'matrix' && toks[p + 1].v === '['))
    ) {
      const line = t.line;
      return N('str', line, { v: tyText1('값의'), tyLit: true });
    } // (0.10.2) 마지막 값 자리의 형식 낱말 (parse.c 와 같음)
    dblName(t);
    if (t.t === 'int' || t.t === 'float') {
      p++;
      return N('num', t.line, { v: t.v, isFloat: t.t === 'float', raw: t.raw });
    }
    if (t.t === 'str') {
      p++;
      return strNode(t);
    }
    if (t.t === 'kw' && (t.v === 'true' || t.v === 'false')) {
      p++;
      return N('bool', t.line, { v: t.v === 'true' });
    }
    if (LW('not') && toks[p + 1].t === 'op' && toks[p + 1].v === '[' && toks[p + 1].line === t.line) return condOr();
    if (t.t === 'op' && t.v === '(') {
      if (condVal()) return condOr();
      p++;
      const e = expr();
      opx(')');
      return e;
    }
    if (isFnTy()) return lambdaExpr(); // (0.10.1) 익명 함수
    if (t.t === 'op' && t.v === '[') {
      if (condVal()) return condOr();
      p++;
      return matLit(t);
    }
    if (t.t === 'kw' && t.v === 'obj') {
      p++;
      const r = objRef(t);
      return r.k === 'objprop' || r.k === 'objvar' ? withIdx(r) : r;
    } // Xpos 등은 이미 성분(idx)
    if (t.t === 'kw' && (t.v === 'cam' || t.v === 'spk')) {
      p++;
      const r = camRef(t);
      return r.k === 'objprop' || r.k === 'objvar' ? withIdx(r) : r;
    } // cam.id.Xpos
    if (t.t === 'type' && t.v === 'data' && toks[p + 1].t === 'op' && toks[p + 1].v === '.') {
      const d = dataRef(); // data.이름.getPart(시작, 끝)
      if (d.f.v !== 'getPart')
        throw E(
          d.f.v === 'setPart'
            ? 'setPart 는 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 문장으로 씁니다 (data.이름.setPart(시작, 끝, 값);)'
            : `data 변수의 명령어는 getPart · setPart 입니다 (받은 이름: ${d.f.v})`,
          d.f.line,
        );
      return N('dpart', t.line, { name: d.a.v, args: d.args });
    }
    if (t.t === 'id') {
      p++;
      if (isOp('.')) {
        p++;
        if (isKw('cam') || isKw('spk')) {
          // seo.cam.id.setZoom(…) · sou.spk.id.belongto(…)
          const sub = T().v;
          p++;
          opx('.');
          const a = ident(sub === 'cam' ? '카메라 id' : '스피커 id');
          opx('.');
          const f = ident('명령어 이름');
          if (!isOp('(')) throw E(`'${t.v}.${sub}.${a.v}.${f.v}' 다음에는 ( ) 가 필요합니다 (명령어 호출)`, f.line);
          return N('call', t.line, { lib: t.v, name: f.v, args: [N('str', a.line, { v: a.v }), ...args()], sub });
        }
        if (T().t === 'id' && T().v === 'input' && toks[p + 1] && toks[p + 1].t === 'op' && toks[p + 1].v === '.') {
          // can.input.id.text · done (입력칸)
          p++;
          opx('.');
          const a = ident('입력칸 id');
          opx('.');
          const f = ident('text · done').v;
          if (f !== 'text' && f !== 'done')
            throw E(`'${t.v}.input.${a.v}.' 다음에는 text 나 done 을 씁니다 (받은 이름: ${f})`, a.line);
          return N('caninp', t.line, { lib: t.v, id: a.v, prop: f });
        }
        if (isKw('obj')) {
          // can.obj.id.isMouseTouched (귀속된 파일에서는 can.obj.isMouseTouched = 자기 자신)
          p++;
          opx('.');
          const a = ident('오브젝트 id');
          if (isOp('(')) return N('call', t.line, { lib: t.v, name: a.v, args: args(), canObj: true }); // can.obj.setExistableScene(...)
          let id = a.v,
            prop;
          if (isOp('.')) {
            p++;
            prop = ident('속성 이름 (isMouseTouched · IsButtonClicked)').v;
          } else {
            prop = a.v;
            id = null;
          }
          if (id !== null && isOp('(')) {
            const idn = N('str', a.line, { v: id }),
              as = args();
            return N('call', t.line, {
              lib: t.v,
              name: prop,
              args: prop === 'setExistableScene' ? [...as, idn] : [idn, ...as],
              canObj: true,
              objId: true,
            }); // setExistableScene 은 ("장면", "id") 순서
          } // col.obj.id.setColliderof(...)
          {
            // jook.obj.id.angle.X · Y · Z (3D 모델 회전 · 도) · 귀속된 파일에서는 jook.obj.angle.X
            let ax = -1,
              aid = id;
            if (id !== null && prop.toLowerCase() === 'angle' && isOp('.')) {
              p++;
              const w = ident('X · Y · Z').v.toLowerCase();
              ax = w === 'x' ? 0 : w === 'y' ? 1 : w === 'z' ? 2 : -2;
              if (ax === -2)
                throw E(`'${t.v}.obj.${id}.angle.' 다음에는 X · Y · Z 를 씁니다 (받은 이름: ${w})`, a.line);
            } else if (id === 'angle' && /^[xyz]$/i.test(prop)) {
              ax = 'xyz'.indexOf(prop.toLowerCase());
              aid = null;
            }
            if (ax >= 0)
              return N('objprop', t.line, { id: aid, prop: 'angle.' + 'XYZ'[ax], key: 'rot' + ax, colLib: t.v });
          }
          const pl = prop.toLowerCase();
          if (pl === 'squashable' || pl === 'softbody')
            return N('objprop', t.line, {
              id,
              prop: pl === 'squashable' ? 'squashable' : 'softBody',
              key: pl === 'squashable' ? 'wsq' : 'wsb',
              colLib: t.v,
            }); // wak.obj.id.squashable · softBody (bit · 읽고 쓰기)
          if (pl === 'deformable') return N('objprop', t.line, { id, prop: 'deformable', key: 'wdf', colLib: t.v }); // wak.obj.id.deformable (bit · 읽고 쓰기)
          if (pl === 'pieces') return N('objprop', t.line, { id, prop: 'pieces', key: 'wpc', colLib: t.v }); // wak.obj.id.pieces (int · 읽기 전용)
          if (pl === 'iscollided' || pl === 'collidedobj')
            return N('objprop', t.line, { id, prop, key: pl === 'iscollided' ? 'iscol' : 'colid', colLib: t.v });
          if (pl === 'animeframe') return N('objprop', t.line, { id, prop, key: 'anifr', colLib: t.v }); // mag.obj.id.animeFrame   // col.obj.id.isCollided · collidedObj
          if (pl === 'isbuttonpushed' || pl === 'isbuttonrelease' || pl === 'isbuttonreleased')
            return N('canobj', t.line, { lib: t.v, id, prop, btn: pl === 'isbuttonpushed' ? 'push' : 'rel' }); // 누르는 중 · 뗀 순간
          const rk = { isbuttonrightclicked: 'click', isbuttonrightpushed: 'push' }[pl] || (/^isbuttonrightreleased?$/.test(pl) && 'rel');
          if (rk) return N('canobj', t.line, { lib: t.v, id, prop, btn: rk, right: 1 }); // 오른쪽 단추
          if (pl !== 'ismousetouched' && pl !== 'isbuttonclicked')
            throw E(
              `'${t.v}.obj.id.' 다음에는 isMouseTouched 나 IsButtonClicked 를 씁니다 (받은 이름: ${prop})`,
              a.line,
            );
          return N('canobj', t.line, { lib: t.v, id, prop, btn: pl === 'isbuttonclicked' ? 'click' : false });
        }
        const m = ident('명령어/변수 이름');
        if (isOp('(')) return retVal(N('call', t.line, { lib: t.v, name: m.v, args: args() }));
        return fieldChain(withIdx(N('member', t.line, { lib: t.v, name: m.v })));
      }
      if (isOp('(')) return fieldChain(retVal(N('call', t.line, { lib: null, name: t.v, args: args() })));
      return fieldChain(withIdx(N('id', t.line, { name: t.v })));
    }
    throw E(`값(식)이 필요합니다 (현재: ${desc(t)})`);
  }
  function unary() {
    if (T().t === 'id' && T().v === 'not') {
      const o = toks[p++];
      const x = isOp('[') || isOp('(') ? condUnit() : unary();
      return N('un', o.line, { op: '!', e: x });
    } // (0.10.2) 값 계산의 not — var bit b = not [x > 1];
    if (isOp('+') && incOp()) throw E('++ · -- 는 값 안에서는 쓸 수 없습니다 — 따로 한 문장으로 쓰세요 (예: i++;)');
    if (T().t === 'op' && (T().v === '-' || T().v === '!')) {
      const o = toks[p++];
      return N('un', o.line, { op: o.v, e: unary() });
    }
    return primary();
  }
  // 문자열 붙여 쓰기: "Wild " keidex[n] " appeared!"  = "Wild " + keidex[n] + " appeared!"
  //   문자열 바로 뒤에 값, 또는 값 바로 뒤에 문자열이 오면 + 로 이어 붙임 (띄어쓰기는 따옴표 안에)
  const NOTJ = new Set(['and', 'or', 'xor', 'nand', 'nor', 'not']);
  const termStart = () => {
    const t = T();
    if (t.t === 'str' || t.t === 'int' || t.t === 'float') return true;
    if (t.t === 'op') return t.v === '(';
    if (t.t === 'kw') return ['obj', 'cam', 'spk', 'true', 'false'].includes(t.v);
    return t.t === 'id' && !NOTJ.has(t.v);
  };
  const LV = [['||'], ['&&'], ['==', '!='], ['<', '>', '<=', '>='], ['+', '-'], ['*', '/', '%']];
  function bin(l) {
    if (l >= LV.length) return unary();
    let a = bin(l + 1),
      lastLit = !!a.lit;
    for (;;) {
      if (T().t === 'op' && LV[l].includes(T().v)) {
        const o = toks[p++];
        if (
          LV[l][0] === '+' &&
          T().t === 'op' &&
          T().v === o.v &&
          toks[p + 1].t === 'op' &&
          [')', ';', ',', ']', '}'].includes(toks[p + 1].v)
        )
          throw E('++ · -- 는 값 안에서는 쓸 수 없습니다 — 따로 한 문장으로 쓰세요 (예: i++;)');
        const b = bin(l + 1);
        a = N('bin', o.line, { op: o.v, l: a, r: b });
        lastLit = !!b.lit;
        continue;
      }
      if (LV[l][0] === '+' && (T().t === 'str' || (lastLit && termStart()))) {
        // 붙여 쓴 문자열 → +
        const ln = T().line,
          b = bin(l + 1);
        a = N('bin', ln, { op: '+', l: a, r: b });
        lastLit = !!b.lit;
        continue;
      }
      return a;
    }
  }
  const expr = () => bin(0);
  // 조건: [a] and [b] or not [c] … — 대괄호 조건 여러 개를 and · or · xor · nand · nor · not (&& · || 도) 로 이음
  //   우선순위: not > and · nand > xor > or · nor  ·  ( ) 로 묶기: ([a] or [b]) and [c]
  const LW = w => T().t === 'id' && T().v === w;
  function condUnit() {
    if (LW('not')) {
      const o = toks[p++];
      return N('un', o.line, { op: '!', e: condUnit() });
    }
    if (
      isOp('(') &&
      ((toks[p + 1].t === 'op' && toks[p + 1].v === '[') ||
        (toks[p + 1].t === 'id' &&
          toks[p + 1].v === 'not' &&
          toks[p + 2].t === 'op' &&
          (toks[p + 2].v === '[' || toks[p + 2].v === '(')))
    ) {
      p++;
      const e = condOr();
      opx(')');
      return e;
    }
    let close;
    if (isOp('[')) close = ']';
    else if (isOp('(')) close = ')';
    else throw E(`조건은 [ ] 안에 써야 합니다 (현재: ${desc(T())})`);
    p++;
    const e = inJoin(0);
    opx(close);
    return e;
  }
  function inJoin(lv) {
    // (0.10.2) [ ] 안에서도 and · or · xor · nand · nor · not — if [a and b]{ } = if [a] and [b]{ }
    if (lv === 3) {
      if (LW('not')) {
        const o = toks[p++];
        return N('un', o.line, { op: '!', e: inJoin(3) });
      }
      return expr();
    }
    let a = inJoin(lv + 1);
    for (;;) {
      const t = T();
      if (t.t !== 'id') return a;
      const w = t.v;
      const ok = lv === 0 ? w === 'or' || w === 'nor' : lv === 1 ? w === 'xor' : w === 'and' || w === 'nand';
      if (!ok) return a;
      p++;
      const b = inJoin(lv + 1),
        nb = x => N('un', t.line, { op: '!', e: N('un', t.line, { op: '!', e: x }) });
      if (lv === 1) a = N('bin', t.line, { op: '!=', l: nb(a), r: nb(b) });
      else {
        a = N('bin', t.line, { op: lv === 2 ? '&&' : '||', l: a, r: b });
        if (w[0] === 'n') a = N('un', t.line, { op: '!', e: a });
      }
    }
  }
  const bool = e => N('un', e.line, { op: '!', e: N('un', e.line, { op: '!', e }) }); // 참/거짓 (0 · 1)
  function condJoin(next, words) {
    let a = next();
    for (;;) {
      const t = T();
      let w = null;
      if (t.t === 'id' && words.includes(t.v)) w = t.v;
      else if (t.t === 'op' && t.v === '&&' && words.includes('and')) w = 'and';
      else if (t.t === 'op' && t.v === '||' && words.includes('or')) w = 'or';
      if (!w) return a;
      p++;
      if (!(isOp('[') || isOp('(') || LW('not')))
        throw E(`'${t.v}' 다음에는 [조건] 이 와야 합니다 (예: if [a > 1] ${w} [b < 2]{ })`);
      const b = next();
      if (w === 'and' || w === 'nand') {
        a = N('bin', t.line, { op: '&&', l: a, r: b });
        if (w === 'nand') a = N('un', t.line, { op: '!', e: a });
      } else if (w === 'or' || w === 'nor') {
        a = N('bin', t.line, { op: '||', l: a, r: b });
        if (w === 'nor') a = N('un', t.line, { op: '!', e: a });
      } else a = N('bin', t.line, { op: '!=', l: bool(a), r: bool(b) }); // xor: 둘 중 하나만 참
    }
  }
  const condAnd = () => condJoin(condUnit, ['and', 'nand']);
  const condXor = () => condJoin(condAnd, ['xor']);
  const condOr = () => condJoin(condXor, ['or', 'nor']);
  const cond = condOr;
  function block() {
    opx('{');
    const b = [];
    while (!isOp('}')) {
      if (T().t === 'eof') throw E(`'}' 이(가) 필요합니다 — 블록이 닫히지 않았습니다`, toks[p - 1].line);
      b.push(stmt());
    }
    p++;
    return b;
  }
  // (0.10.1) 함수 형식 func(형식, …) 돌려주는형식 → 글자 "func(int, matrix[1, 2], Vec) float" (실행기 parse.c 의 fnTyText 와 같음)
  const isFnTy = () => isKw('func') && toks[p + 1].t === 'op' && toks[p + 1].v === '(';
  function fnMDims() {
    if (!isOp('[')) throw E('행렬은 크기를 정해야 합니다 (예: matrix[2, 3])');
    p++;
    const d = [];
    for (const w of ['행', '열']) {
      const x = T();
      if (x.t !== 'int' || x.v < 1) throw E(`행렬의 ${w} 개수는 1 이상의 정수여야 합니다 (예: matrix[2, 3])`);
      p++;
      d.push(x.v);
      if (w === '행') opx(',');
    }
    opx(']');
    return d;
  }
  function tyText1(what) {
    if (isFnTy()) return fnTyText();
    if (T().t === 'type') {
      const v = toks[p++].v;
      if (v === 'matrix') {
        const d = fnMDims();
        return `matrix[${d[0]}, ${d[1]}]`;
      }
      return v;
    }
    if (T().t === 'id') return toks[p++].v;
    throw E(
      `${what} 형식이 필요합니다 (int · float · string · bit · matrix[행, 열] · list · compound · data · 타입 이름 · func(…)) (현재: ${desc(T())})`,
    );
  }
  function fnTyText() {
    p++;
    opx('(');
    const ps = [];
    if (!isOp(')'))
      for (;;) {
        ps.push(tyText1('매개변수'));
        if (T().t === 'id' && toks[p + 1].t === 'op' && (toks[p + 1].v === ',' || toks[p + 1].v === ')'))
          throw E('함수 형식에는 매개변수 이름을 쓰지 않습니다 — 형식만 (예: func(int, float) float)');
        if (isOp(',')) {
          p++;
          continue;
        }
        break;
      }
    opx(')');
    let b = 'func(' + ps.join(', ') + ')';
    const ret =
      T().t === 'type' ||
      isFnTy() ||
      (T().t === 'id' && (toks[p + 1].t === 'id' || (toks[p + 1].t === 'kw' && toks[p + 1].v === 'call')));
    if (ret) b += ' ' + tyText1('돌려주는');
    return b;
  }
  function shortDeclAt() {
    // (0.10.2) int a; · int a = 1; · public int a; · matrix[2, 2] m; — var · call 생략
    let k = 0;
    if (isKw('public')) k = 1;
    const a = toks[p + k];
    if (!a || a.t !== 'type') return false;
    const b = toks[p + k + 1];
    if (b && b.t === 'id') {
      const c = toks[p + k + 2];
      return !!c && c.t === 'op' && (c.v === '=' || c.v === ';');
    }
    return a.v === 'matrix' && !!b && b.t === 'op' && b.v === '[';
  }
  function varDecl(atTop, sh) {
    const t = sh ? T() : toks[p++];
    let pub = false,
      priv = false;
    if (isKw('public')) {
      if (!atTop) throw E('public 변수는 파일 최상위에서만 선언할 수 있습니다 (run{ } · func 밖)');
      p++;
      pub = true;
    } else if (
      T().t === 'id' &&
      T().v === 'private' &&
      toks[p + 1] &&
      (toks[p + 1].t === 'type' ||
        (toks[p + 1].t === 'id' && toks[p + 2] && toks[p + 2].t === 'kw' && toks[p + 2].v === 'call') ||
        (toks[p + 1].t === 'kw' && toks[p + 1].v === 'func'))
    ) {
      // (0.10.1) var private 형식 call 이름
      if (atTop) throw E('private 변수는 run{ } 안에서만 선언할 수 있습니다 (파일 최상위 · func 안에서는 못 씀)');
      p++;
      priv = true;
    }
    let ty;
    if (isFnTy())
      ty = fnTyText(); // (0.10.1) var func(int) int call f = dbl;
    else if (T().t === 'id' && toks[p + 1].t === 'kw' && toks[p + 1].v === 'call')
      ty = toks[p++].v; // (0.10.1) var 타입이름 call 이름;
    else if (T().t !== 'type')
      throw E(
        `변수 형식(int, float, string, bit, matrix, list, compound · Type 으로 만든 타입)이 필요합니다 (현재: ${desc(T())})`,
      );
    else ty = toks[p++].v;
    let dims = null;
    if (ty === 'matrix') {
      if (!isOp('[')) throw E('행렬은 크기를 정해야 합니다 (예: var matrix[2, 3] call 이름;)');
      p++;
      dims = [];
      for (const w of ['행', '열']) {
        const d = T();
        if (d.t !== 'int' || d.v < 1) throw E(`행렬의 ${w} 개수는 1 이상의 정수여야 합니다 (예: matrix[2, 3])`);
        p++;
        dims.push(d.v);
        if (w === '행') opx(',');
      }
      opx(']');
      if (dims[0] * dims[1] > 100000) throw E('행렬이 너무 큽니다 (성분 100000개까지)');
    }
    if (!sh) {
      if (!isKw('call'))
        throw E(`'call' 이(가) 필요합니다 (예: var ${ty === 'matrix' ? dimsTxt(dims) : ty} call 이름;)`);
      p++;
    }
    const nm = ident('변수 이름');
    let init = null;
    if (isOp('=')) {
      if (pub) throw E(`public 변수는 선언할 때 값을 넣을 수 없습니다 — run{ } 안에서 '${nm.v} = 값;' 으로 넣으세요`);
      p++;
      init = expr();
    }
    semi();
    return N('var', t.line, { ty, name: nm.v, init, pub, priv, dims });
  }
  // try { … } catch { … } · catch (e) { … } — e = 오류 글 (string)
  function tryStmt() {
    const t = toks[p++];
    const body = block();
    let name = null;
    if (!LW('catch'))
      throw E('try { } 다음에는 catch { } 가 필요합니다 (예: try { … } catch (e) { print(e); })', missLine());
    p++;
    if (isOp('(')) {
      p++;
      name = ident('오류 글을 받을 이름').v;
      opx(')');
    }
    return N('if', t.line, { isTry: true, cond: N('num', t.line, { v: 1 }), then: body, else: block(), name });
  }
  function ifStmt() {
    const t = toks[p++];
    const c = cond();
    const th = block();
    let el = null,
      elseIf = false;
    if (isKw('else')) {
      p++;
      if (isKw('if')) {
        el = [ifStmt()];
        elseIf = true;
      } else el = block();
    }
    return N('if', t.line, { cond: c, then: th, else: el, elseIf });
  }
  function loopStmt() {
    const t = toks[p++];
    let rep = null,
      c = null;
    if (isOp('[') && toks[p + 1].t === 'kw' && toks[p + 1].v === 'for') {
      // (0.10.0b) loop [for (횟수)]{ } — 횟수만큼 되풀이
      p += 2;
      if (!isOp('(')) throw E('loop [for (횟수)]{ } 처럼 횟수를 ( ) 안에 씁니다 (예: loop [for (10)]{ })');
      p++;
      rep = expr();
      opx(')');
      opx(']');
      if (T().t === 'id' && ['and', 'or', 'xor', 'nand', 'nor'].includes(T().v))
        throw E('loop [for (횟수)] 는 다른 조건과 이을 수 없습니다 — 조건은 안에서 if [ ]{ break(); } 로 쓰세요');
    } else c = isOp('[') || isOp('(') ? cond() : null; // 조건 없으면 무한 반복
    if (isKw('for')) {
      // loop for ms{ } · loop [조건] for ms{ } — ms 밀리초 동안 반복
      p++;
      if (isOp('{'))
        throw E('loop for 다음에는 반복할 시간(ms)을 씁니다 (예: loop for 1000{ } · loop [hp > 0] for 3000{ })');
      const ms = expr();
      return N('loop', t.line, { cond: c, rep, ms, body: block() });
    }
    return N('loop', t.line, { cond: c, rep, body: block() });
  }
  // 복합 대입 (0.10.0b): 왼쪽 += 식;  →  왼쪽 = 왼쪽 + (식);  (-= *= /= 도) — 왼쪽을 식으로 한 번 더 읽어 새 마디로
  const incOp = () => {
    const a = T(),
      b = toks[p + 1];
    return a.t === 'op' && b && b.t === 'op' && a.v === b.v && (a.v === '+' || a.v === '-') ? a.v : null;
  }; // 이름++ · 이름--
  const cmpOp = () => (incOp() || (T().t === 'op' && ['+=', '-=', '*=', '/='].includes(T().v)) ? T().v[0] : null);
  function cmpVal(start, line) {
    // p = 연산자 자리 · start = 왼쪽의 첫 토큰
    const at = p,
      op = cmpOp(),
      inc = incOp();
    p = start;
    const cur = primary();
    if (p !== at)
      throw E(
        '복합 대입 (+= -= *= /= ++ --) 의 왼쪽은 변수 · 리스트 항목 · 행렬 성분 · 오브젝트 속성이어야 합니다',
        line,
      );
    if (inc) {
      p = at + 2;
      semi();
      return N('bin', line, { op, l: cur, r: N('num', line, { v: 1, isFloat: false, raw: '1' }), inc: true });
    }
    p = at + 1;
    const e = expr();
    semi();
    return N('bin', line, { op, l: cur, r: e });
  }
  function incFront() {
    // ++이름;  →  이름++;  (토큰 두 개를 ';' 앞으로)
    let e = p + 2,
      d = 0;
    for (; e < toks.length; e++) {
      const q = toks[e];
      if (q.t !== 'op') continue;
      if (q.v === '(' || q.v === '[') d++;
      else if (q.v === ')' || q.v === ']') d--;
      else if (q.v === ';' || q.v === '{' || q.v === '}') break;
    }
    if (e >= toks.length || toks[e].v !== ';' || d || toks[e].line !== toks[p].line)
      throw E("문장 끝에 ';' 이(가) 필요합니다", toks[p].line);
    const ab = toks.splice(p, 2);
    toks.splice(e - 2, 0, ...ab);
  }
  function stmt() {
    if (incOp()) incFront();
    const t = T();
    if ((t.t === 'type' || (t.t === 'kw' && t.v === 'public')) && shortDeclAt()) return varDecl(false, true);
    if (toks[p + 1] && toks[p + 1].t === 'op') dblName(t); // 문장 머리: double = 3; 은 이름 · int x 같은 실수는 원래 안내 그대로 (parse.c 와 같음)
    if (t.t === 'kw') {
      switch (t.v) {
        case 'var':
          return varDecl(false);
        case 'if':
          return ifStmt();
        case 'loop':
          return loopStmt();
        case 'while':
          throw E("while 은 loop 로 바뀌었습니다 — 'loop [조건]{ }' 형태로 쓰세요");
        case 'obj':
        case 'cam':
        case 'spk': {
          const start = p;
          p++;
          const r0 = t.v === 'obj' ? objRef(t) : camRef(t);
          const r = r0.k === 'objkeep' ? objCompNode(N, t.line, null, r0.name) : r0.k === 'idx' ? r0 : withIdx(r0); // obj.Xpos = 값; → 자기 자신
          let e;
          if (cmpOp()) e = cmpVal(start, t.line);
          else {
            if (!isOp('='))
              throw E("obj.id.속성 은 '= 값;' (또는 += -= *= /= ++ --) 으로 값을 넣을 때 문장으로 쓸 수 있습니다");
            p++;
            e = expr();
            semi();
          }
          return r.k === 'idx'
            ? N('eassign', t.line, { target: r.base, i: r.i, j: r.j, expr: e })
            : N('oassign', t.line, { target: r, expr: e });
        }
        case 'Use':
        case 'use':
        case 'Lib':
        case 'func':
        case 'run':
          throw E(`'${t.v}' 은(는) 블록 안에서 쓸 수 없습니다 (파일 최상위에만 쓸 수 있습니다)`);
        case 'else':
          throw E(
            'else 앞에 짝이 되는 if 가 없습니다 — 바로 위 if 에 이미 else 가 있거나, 위쪽 if 의 { } 가 닫히지 않았는지 확인하세요 (} 하나 빠짐)',
          );
      }
      throw E(`여기서는 '${t.v}' 을(를) 쓸 수 없습니다`);
    }
    if (t.t === 'type' && t.v === 'data' && toks[p + 1].t === 'op' && toks[p + 1].v === '.') {
      const d = dataRef(); // data.이름.setPart(시작, 끝, 값);
      if (d.f.v !== 'setPart')
        throw E(
          d.f.v === 'getPart'
            ? 'getPart 는 값을 돌려주는 식이라 단독으로 쓸 수 없습니다 (예: var data call p = data.이름.getPart(0, 4);)'
            : `data 변수의 명령어는 getPart · setPart 입니다 (받은 이름: ${d.f.v})`,
          d.f.line,
        );
      semi();
      return N('dset', t.line, { name: d.a.v, args: d.args });
    }
    if (
      t.t === 'type' &&
      (toks[p + 1].t === 'kw' || toks[p + 1].t === 'type') &&
      toks[p + 1].line === t.line &&
      toks[p + 2].t === 'op' &&
      (toks[p + 2].v === '=' || toks[p + 2].v === ';')
    )
      throw E(
        `'${toks[p + 1].raw || toks[p + 1].v}' 은(는) 예약어라 이름으로 쓸 수 없습니다 — 다른 이름을 쓰세요`,
      );
    if (t.t === 'type')
      throw E(`변수는 '${t.v} 이름;' · '${t.v} 이름 = 값;' (또는 'var ${t.v} call 이름;') 형태로 만듭니다`);
    if (
      t.t === 'op' &&
      t.v === '<' &&
      toks[p + 1].t === 'id' &&
      toks[p + 2].t === 'op' &&
      toks[p + 2].v === '>' &&
      toks[p + 3].t === 'op' &&
      toks[p + 3].v === '.'
    ) {
      // <태그>.메서드(…); — 그 태그가 붙은 오브젝트마다
      const tg = toks[p + 1];
      p += 4;
      const m = ident('메서드 이름');
      if (!isOp('(')) throw E(`'<${tg.v}>.${m.v}' 다음에는 ( ) 가 필요합니다 (예: <${tg.v}>.${m.v}();)`, m.line);
      const c = N('call', t.line, { lib: '<' + tg.v + '>', name: m.v, args: args(), tagCall: true });
      semi();
      return c;
    }
    if (t.t === 'id') {
      const n = toks[p + 1],
        start = p;
      if (n.t === 'op' && n.v === '{' && t.v === 'try') return tryStmt();
      if (n.t === 'op' && n.v === '{' && t.v === 'catch') throw E('catch 앞에 짝이 되는 try { } 가 없습니다');
      if (n.t === 'op' && n.v === '=') {
        p += 2;
        const e = expr();
        semi();
        return N('assign', t.line, { name: t.v, expr: e });
      }
      p++;
      const cp = cmpOp();
      p--;
      if (cp) {
        p++;
        return N('assign', t.line, { name: t.v, expr: cmpVal(start, t.line) });
      } // 이름 += 값;
      if (n.t === 'op' && n.v === '[') {
        p++;
        const r = withIdx(N('id', t.line, { name: t.v }));
        if (isOp('.')) {
          // 리스트[번호].필드 = 값; — 검사기가 막음 (항목의 타입을 모름)
          const f = fieldChain(r);
          if (!isOp('=')) throw E("값만 단독으로 쓸 수 없습니다 — 필드에 넣으려면 '= 값;' 을 씁니다");
          p++;
          const e = expr();
          semi();
          return N('fassign', t.line, { target: f, expr: e });
        }
        if (cmpOp()) return N('eassign', t.line, { target: r.base, i: r.i, j: r.j, expr: cmpVal(start, t.line) });
        if (!isOp('=')) throw E("행렬 성분은 '이름[행, 열] = 값;', 리스트 항목은 '이름[번호] = 값;' 으로 넣습니다");
        p++;
        const e = expr();
        semi();
        return N('eassign', t.line, { target: r.base, i: r.i, j: r.j, expr: e });
      }
      if (n.t === 'op' && (n.v === '(' || n.v === '.')) {
        const c = primary();
        if (c.k === 'objprop' && /^(rot|wsq|wsb|wpc|wdf)/.test(c.key) && cmpOp())
          return N('oassign', t.line, { target: c, expr: cmpVal(start, t.line) }); // jook.obj.id.angle.X += 각도;
        if (cmpOp())
          throw E(
            '복합 대입 (+= -= *= /= ++ --) 의 왼쪽은 변수 · 리스트 항목 · 행렬 성분 · 오브젝트 속성이어야 합니다',
            t.line,
          );
        if (c.k === 'objprop' && /^(rot|wsq|wsb|wpc|wdf)/.test(c.key) && isOp('=')) {
          p++;
          const e = expr();
          semi();
          return N('oassign', t.line, { target: c, expr: e });
        } // jook.obj.id.angle.X = 각도;
        if ((c.k === 'member' || c.k === 'field') && isOp('=')) {
          p++;
          const e = expr();
          semi();
          return N('fassign', t.line, { target: c, expr: e });
        } // (0.10.1) 값.필드 = 식;
        if (c.k === 'idx' && (c.base.k === 'member' || c.base.k === 'field') && isOp('=')) {
          p++;
          const e = expr();
          semi();
          return N('eassign', t.line, { target: c.base, i: c.i, j: c.j, expr: e });
        } // 값.필드[번호] = 식;
        if (c.k !== 'call')
          throw E('값만 단독으로 쓸 수 없습니다 — 명령어 호출이어야 합니다 (예: jaw.log("hi");)', t.line);
        if (c.name === 'setParent' && isOp('(')) {
          // dis.setParent() ("자식") as ("부모");
          p++;
          const ch = expr();
          opx(')');
          if (!isKw('as')) throw E('\'as\' 가 필요합니다 (예: dis.setParent() ("자식") as ("부모");)');
          p++;
          opx('(');
          const pa = expr();
          opx(')');
          c.relChild = ch;
          c.relParent = pa;
        } else if (c.name === 'setParent' && isKw('obj')) {
          // 예전 형태: dis.setParent() obj.자식 as obj.부모; (그대로 됨)
          p++;
          opx('.');
          const ch = ident('자식 오브젝트 id');
          if (!isKw('as')) throw E('\'as\' 가 필요합니다 (예: dis.setParent() ("자식") as ("부모");)');
          p++;
          if (!isKw('obj')) throw E("'as' 다음에는 obj.부모id 를 씁니다 (예: dis.setParent() obj.자식 as obj.부모;)");
          p++;
          opx('.');
          const pa = ident('부모 오브젝트 id');
          c.relChild = N('str', ch.line, { v: ch.v });
          c.relParent = N('str', pa.line, { v: pa.v });
        }
        if (T().t === 'id' && T().v === 'save') {
          // mag.importFile("경로") save as ("id");
          p++;
          if (!isKw('as'))
            throw E('\'save\' 다음에는 \'as\' 가 필요합니다 (예: mag.importFile("img/a.png") save as ("hero");)');
          p++;
          c.saveAs = expr();
        }
        if (isKw('to')) {
          p++;
          c.toExpr = expr();
          if (isKw('for')) {
            p++;
            c.forExpr = expr();
          }
        } else if (isKw('for')) {
          p++;
          c.forExpr = expr();
        } // dis.setObjAlpha("id", 0) for 500;
        if (T().t === 'id' && T().v === 'ease') {
          p++;
          c.easeExpr = expr();
        } // dis.moveObj("id") to [x, y] for 500 ease ("sinleft");
        if (isKw('as')) {
          p++; // dis.getVar(…) as 변수;  ·  jaw.copyFileData(…) as ("data 변수");
          if (isOp('(')) {
            p++;
            const t = T();
            if (t.t !== 'str')
              throw E(
                'as ( ) 안에는 받을 data 변수 이름을 "따옴표" 로 씁니다 (예: jaw.copyFileData("doc/a.txt") as ("doc");)',
              );
            p++;
            opx(')');
            c.asName = t.v;
            c.asQ = true;
            c.asLine = t.line;
          } else {
            c.asName = ident('받을 변수 이름').v;
            c.asLine = toks[p - 1].line;
          }
        }
        semi();
        return c;
      }
    }
    throw E(`알 수 없는 문장입니다: ${desc(t)}`);
  }
  function useStmt() {
    const t = toks[p++];
    const lib = ident('라이브러리 id');
    let id = lib.v;
    // C · C++ 하위 언어 (엔진 1.8): Use c "lib/x.c" call al;  → 라이브러리 id = srcId(경로) — jdh · 실행기와 같게
    if ((lib.v === 'c' || lib.v === 'cpp' || lib.v === 'cs') && toks[p] && toks[p].t === 'str') {
      const x = toks[p++].v;
      if (lib.v === 'cs')
        throw E(
          'Use cs (C# 하위 언어) 는 EXE 에서만 씁니다 — 웹 · HTML · APK 에서는 C# 을 백엔드로 (zer.connect · sdk/bridge/JdhBridge.cs)',
        );
      if (lib.v === 'cpp' ? !/.\.cpp$/.test(x) : !/.\.c$/.test(x))
        throw E(`Use ${lib.v} 에는 ${lib.v === 'cpp' ? '.cpp' : '.c'} 파일을 적습니다 (받은 것: "${x}")`);
      id = srcId(x);
    }
    if (lib.v === 'python')
      throw E(
        'Use python (Python 하위 언어) 은 JawBreaker Dev. 로 만든 EXE 에서만 씁니다 — 웹 · HTML · APK 에서는 Python 을 백엔드로 (zer.connect · sdk/bridge/jdh_bridge.py)',
      );
    if (!isKw('call')) throw E(`'call' 이(가) 필요합니다 (예: Use ${lib.v} call 이름)`);
    p++;
    const al = ident('별칭 이름');
    if (isOp(';')) p++;
    return N('use', t.line, { lib: id, alias: al.v });
  }
  function libHeader() {
    const t = toks[p++];
    if (ast.length) throw E('Lib 헤더는 파일 맨 위(첫 문장)에 있어야 합니다', t.line);
    if (!(T().t === 'id' && T().v === 'id'))
      throw E("'Lib id 이름;' 형태로 써야 합니다 (예: Lib id greet parent base;)");
    p++;
    const id = ident('라이브러리 id');
    let parent = null;
    if (T().t === 'id' && T().v === 'parent') {
      p++;
      parent = ident('부모 라이브러리 id').v;
    }
    semi();
    return N('lib', t.line, { id: id.v, parent });
  }
  function funcDef() {
    const t = toks[p++];
    let retTy = null,
      retDims = null; // func 형식 이름(...) → 값을 돌려주는 함수 (int float string bit matrix[r, c] list compound)
    const mDims = () => {
      // matrix[행, 열]
      if (!isOp('[')) throw E('행렬은 크기를 정해야 합니다 (예: matrix[2, 3])');
      p++;
      const d = [];
      for (const w of ['행', '열']) {
        const x = T();
        if (x.t !== 'int' || x.v < 1) throw E(`행렬의 ${w} 개수는 1 이상의 정수여야 합니다 (예: matrix[2, 3])`);
        p++;
        d.push(x.v);
        if (w === '행') opx(',');
      }
      opx(']');
      return d;
    };
    if (T().t === 'type') {
      retTy = toks[p++].v;
      if (retTy === 'matrix') retDims = mDims();
    } else if (isFnTy())
      retTy = fnTyText(); // (0.10.1) func func(int) int 이름(…) — 함수를 돌려주는 함수
    else if (T().t === 'id' && toks[p + 1].t === 'id') retTy = toks[p++].v; // (0.10.1) func 타입이름 이름(…)
    const nm = ident('함수 이름');
    opx('(');
    const params = funcParams();
    return N('func', t.line, { name: nm.v, params, retTy, retDims, body: block() });
  }
  // (0.10.1) 익명 함수 (식): func(int x, string s) int { … } — 돌려주는 형식은 ) 뒤 (없으면 값을 돌려주지 않음) — 실행기 parse.c 의 lambdaExpr 와 같음
  function lambdaExpr() {
    const t = toks[p++];
    opx('(');
    const params = funcParams();
    let retTy = null,
      retDims = null;
    if (T().t === 'type') {
      retTy = toks[p++].v;
      if (retTy === 'matrix') retDims = fnMDims();
    } else if (isFnTy()) retTy = fnTyText();
    else if (T().t === 'id' && !(T().v === 'ref' && toks[p + 1] && toks[p + 1].t === 'op' && toks[p + 1].v === '('))
      retTy = toks[p++].v;
    const refN = [];
    if (T().t === 'id' && T().v === 'ref' && toks[p + 1] && toks[p + 1].t === 'op' && toks[p + 1].v === '(') {
      // (0.10.1) ref(a, b) — 바깥 변수를 함께 씀
      p += 2;
      for (;;) {
        if (T().t !== 'id') throw E('ref( ) 안에는 바깥 변수 이름을 씁니다 (예: ref(count))');
        if (refN.includes(T().v)) throw E(`ref 에 '${T().v}' 이(가) 두 번 있습니다`);
        refN.push(toks[p++].v);
        if (isOp(',')) {
          p++;
          continue;
        }
        opx(')');
        break;
      }
    }
    if (!isOp('{'))
      throw E(`익명 함수는 func(형식 이름, …) 돌려주는형식 [ref(바깥 변수, …)] { … } 로 씁니다 (현재: ${desc(T())})`);
    const f = N('func', t.line, { name: '', params, retTy, retDims, refN, body: block() });
    return N('lambda', t.line, { fn: f });
  }
  function funcParams() {
    const mDims = fnMDims;
    const params = [];
    if (!isOp(')')) {
      for (;;) {
        if (isFnTy()) {
          const ty = fnTyText(),
            pn = ident('매개변수 이름');
          params.push({ ty, name: pn.v, dims: null });
          if (isOp(',')) {
            p++;
            continue;
          }
          break;
        } // (0.10.1) func(float) float g
        if (T().t === 'id' && toks[p + 1].t === 'id') {
          const ty = toks[p++].v,
            pn = ident('매개변수 이름');
          params.push({ ty, name: pn.v, dims: null });
          if (isOp(',')) {
            p++;
            continue;
          }
          break;
        } // (0.10.1) 타입이름 매개변수
        if (T().t !== 'type') throw E(`매개변수 형식이 필요합니다 (현재: ${desc(T())})`);
        const ty = toks[p++].v,
          dims = ty === 'matrix' ? mDims() : null;
        const pn = ident('매개변수 이름');
        params.push({ ty, name: pn.v, dims });
        if (isOp(',')) {
          p++;
          continue;
        }
        break;
      }
    }
    opx(')');
    return params;
  }
  // (0.10.1) Type 이름{ var 형식 call 필드 (= 기본값); … } — 프로젝트 전체에서 쓰는 타입
  function typeDef() {
    const t = toks[p++],
      nm = ident('타입 이름 (예: Type Monster{ … })');
    if (!isOp('{')) throw E(`타입 이름 다음에는 { 필드 } 가 옵니다 (예: Type ${nm.v}{ var int call hp = 100; })`);
    p++;
    const fields = [];
    while (!isOp('}')) {
      if (T().t === 'eof') throw E(`'}' 이(가) 필요합니다 — Type ${nm.v}{ … } 이(가) 닫히지 않았습니다`, t.line);
      if (!isKw('var'))
        throw E(
          `타입 안에는 필드만 씁니다 — 'var 형식 call 이름;' 또는 'var 형식 call 이름 = 기본값;' (현재: ${desc(T())})`,
        );
      fields.push(varDecl(false));
    }
    p++;
    if (isOp(';')) p++;
    return N('type', t.line, { name: nm.v, fields });
  }
  function top() {
    const t = T();
    if (t.t === 'id' && t.v === 'Type' && toks[p + 1].t === 'id') return typeDef();
    if ((t.t === 'type' || (t.t === 'kw' && t.v === 'public')) && shortDeclAt()) return varDecl(true, true);
    if (
      t.t === 'id' &&
      toks[p + 1].t === 'op' &&
      toks[p + 1].v === '.' &&
      toks[p + 2].t === 'id' &&
      (toks[p + 2].v === 'BelongObj' || toks[p + 2].v === 'BelongScene')
    ) {
      const sc = toks[p + 2].v === 'BelongScene';
      throw E(
        `${toks[p + 2].v} 는 이제 경로 없이 run{ } 안에 씁니다 — 귀속시킬 파일의 run{ } 안에 ${t.v}.${toks[p + 2].v}("${sc ? '장면' : 'id'}"); (그 파일 전체가 귀속됨)`,
      );
    }
    if (
      kind === 'jb' &&
      t.t === 'id' &&
      toks[p + 1].t === 'op' &&
      toks[p + 1].v === '.' &&
      toks[p + 2].t === 'id' &&
      (toks[p + 2].v === 'setMaxCore' ||
        toks[p + 2].v === 'setCoreShare' ||
        toks[p + 2].v === 'setMC' ||
        toks[p + 2].v === 'setCS') &&
      toks[p + 3].t === 'op' &&
      toks[p + 3].v === '('
    ) {
      // jaw.setMaxCore(n); · jaw.setCoreShare([…]); — 파일 최상위 (Use 와 run 사이) · Lite (브라우저) 는 한 스레드라 문법만 받음
      const st = stmt();
      return N('nop', st.line || t.line, {});
    }
    if (t.t === 'kw') {
      switch (t.v) {
        case 'Use':
        case 'use':
          return useStmt();
        case 'var':
          return varDecl(true);
        case 'Lib':
          if (kind !== 'jbl') throw E('Lib 헤더는 라이브러리(.jbl) 파일에서만 쓸 수 있습니다');
          return libHeader();
        case 'run':
          if (kind !== 'jb') throw E('run{ } 은 코드 파일(.jb) 에서만 쓸 수 있습니다');
          p++;
          {
            let nm = null;
            const callNm = () => {
              if (T().t === 'kw' && T().v === 'call') {
                if (nm) throw E('run 의 이름 (call) 은 한 번만 씁니다');
                p++;
                if (T().t !== 'id') throw E('run call 뒤에는 이름이 필요합니다 (예: run call mover { … })');
                nm = T().v;
                p++;
              }
            }; // (0.10.1) run call 이름 { } — jaw.breakRun · freezeRun · reviveRun · runState
            let cls = null,
              core = false,
              ls = false;
            for (;;) {
              // 꾸밈말은 아무 순서 — call 이름 · setCore/setMultiCore/setVirtualCore (Lite 는 한 스레드라 문법만 받음) · belongClass("a", "b") (클래스 부품)
              if (T().t === 'kw' && T().v === 'call') {
                callNm();
                continue;
              }
              if (T().t === 'id' && T().v === 'loadedAtStart') {
                if (ls) throw E('run 의 loadedAtStart 는 한 번만 씁니다');
                ls = true;
                p++;
                continue;
              } // 스스로 돌지 않고 이름(); · jaw.runLoaded("이름") 으로 부름
              if (
                T().t === 'id' &&
                (T().v === 'setCore' || T().v === 'setMultiCore' || T().v === 'setVirtualCore') &&
                toks[p + 1] &&
                toks[p + 1].t === 'op' &&
                toks[p + 1].v === '('
              ) {
                if (core) throw E('run 의 코어 지정은 한 번만 씁니다');
                core = true;
                p++;
                opx('(');
                expr();
                opx(')');
                continue;
              }
              if (
                T().t === 'id' &&
                T().v === 'belongClass' &&
                toks[p + 1] &&
                toks[p + 1].t === 'op' &&
                toks[p + 1].v === '('
              ) {
                if (cls) throw E('run 의 belongClass 는 한 번만 씁니다 — 클래스가 여럿이면 belongClass("a", "b")');
                p++;
                opx('(');
                cls = [];
                for (;;) {
                  if (T().t !== 'str')
                    throw E(
                      'belongClass 에는 클래스 id 를 따옴표 문자열로 씁니다 (예: run belongClass("ai", "hp") { … })',
                    );
                  const v = T().v;
                  if (!v) throw E('belongClass 의 클래스 id 가 비어 있습니다');
                  if (cls.includes(v)) throw E(`belongClass 에 같은 클래스 '${v}' 가 두 번 있습니다`);
                  cls.push(v);
                  p++;
                  if (T().t === 'op' && T().v === ',') {
                    p++;
                    continue;
                  }
                  break;
                }
                opx(')');
                continue;
              }
              break;
            }
            if (ls) {
              if (!nm)
                throw E('loadedAtStart 를 쓴 run 에는 부를 이름이 필요합니다 (예: run call hit loadedAtStart { … })');
              if (cls || core)
                throw E(
                  'loadedAtStart 는 belongObj · belongClass · isCloned · setCore 와 함께 쓸 수 없습니다 — 부른 run 안에서 그대로 돕니다',
                );
              return N('func', t.line, { name: nm, params: [], retTy: null, body: block(), atStart: true }); // 매개변수 · 반환값이 없는 func 와 같음
            }
            return N('run', t.line, { body: block(), name: nm, cls });
          }
        case 'func':
          return funcDef(); // .jb 의 func = 그 파일 안에서 부름 · 귀속된 오브젝트의 메서드 (hero.iceTea())
      }
    }
    throw E(
      kind === 'jb'
        ? '코드는 run{ ... } 안에 써야 실행됩니다 (파일 최상위에는 Use, var, func, Type, run 만 쓸 수 있습니다)'
        : '라이브러리 최상위에는 Lib, Use, var, func, Type 만 쓸 수 있습니다',
    );
  }
  while (T().t !== 'eof') ast.push(top());
  return ast;
}

