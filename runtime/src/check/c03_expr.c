/* check/c03_expr.c — 식 검사 (ex)
 * check.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* 식 안의 x = 가로축 값 (float · 이 식만의 변수) — gph.setFuncDisplayed · avM.isContinuous */
static int ex(Node *e, InfoMap **sc, int ns);
static int exX(Node *a, InfoMap **sc, int ns) {
    InfoMap **s2 = jb_alloc(sizeof(InfoMap *) * (size_t)(ns + 1)); memcpy(s2, sc, sizeof(InfoMap *) * (size_t)ns); s2[ns] = im_new();
    Info *xi = info_new(jb_in("x"), TY_FLOAT, NULL); xi->kind = VK_LOCAL; xi->mod = M->name; xi->file = M->file; xi->line = a->line; xi->used = 1; xi->capd = 1; xi->symX = 1; im_set(s2[ns], xi);
    int t = ex(a, s2, ns + 1); free(s2); return t;
}
static int exZ(Node *a, InfoMap **sc, int ns) {   /* 도메인 컬러링의 z = 평면의 복소수 (comp · 이 식만의 변수) */
    InfoMap **s2 = jb_alloc(sizeof(InfoMap *) * (size_t)(ns + 1)); memcpy(s2, sc, sizeof(InfoMap *) * (size_t)ns); s2[ns] = im_new();
    Info *zi = info_new(jb_in("z"), TY_COMP, NULL); zi->kind = VK_LOCAL; zi->mod = M->name; zi->file = M->file; zi->line = a->line; zi->used = 1; zi->capd = 1; im_set(s2[ns], zi);
    int t = ex(a, s2, ns + 1); free(s2); return t;
}
static void chkPathNode(Node *p, InfoMap **sc, int ns, const char *pu) {   /* z = 경로 하나 (circle · arc · [점] · 리스트) — itg · avM.countZeros · gph.setPath */
    int isC = p->k == N_CALL && !p->lib && !strcmp(p->name, "circle"), isA = p->k == N_CALL && !p->lib && !strcmp(p->name, "arc");
    if (isC || isA) {
        int lo = isC ? 2 : 4, hi = isC ? 3 : 4;
        if (p->args.n < lo || p->args.n > hi) E(p, "%s", isC ? "circle 은 (중심, 반지름) 또는 (중심, 반지름, 방향) 입니다 — 방향 1 = 반시계 (기본) · -1 = 시계" : "arc 는 (중심, 반지름, 시작각, 끝각) 입니다 — 각도는 도 · 끝각 < 시작각 이면 시계 방향");
        for (int i = 0; i < p->args.n; i++) {
            Node *a = p->args.v[i]; if (a->argKey) E(a, "%s 의 값에는 이름을 붙이지 않습니다", p->name);
            int ta = ex(a, sc, ns);
            if (i == 0 ? (ta != TY_COMP && !isNumA(a, ta, 0)) : !isNumA(a, ta, 0)) E(a, "%s 의 %d번째 값은 %s입니다 (받은 형식: %s)", p->name, i + 1, i == 0 ? "중심 (숫자나 복소수) " : i == 1 ? "반지름 (숫자) " : isC ? "방향 (1 · -1) " : "각도 (도 · 숫자) ", tyTxt(ta, a));
        }
        p->ty = TY_ANY;
    } else if (p->k == N_MAT) {
        p->asList = 1;
        if (p->args.n < 2) E(p, "꺾은선은 점이 2 개 이상입니다 — z = [0, 1, 1 + 1i]");
        for (int i = 0; i < p->args.n; i++) { Node *a = p->args.v[i]; int ta = ex(a, sc, ns); if (ta != TY_COMP && !isNumA(a, ta, 0)) E(a, "꺾은선의 점은 숫자나 복소수입니다 (받은 형식: %s)", tyTxt(ta, a)); }
    } else {
        int tp = ex(p, sc, ns);
        if (tp != TY_LIST) E(p, "경로는 %s 입니다 (받은 형식: %s)", pu, tyTxt(tp, p));
    }
}
static int exVars(Node *a, const char **nm, int n, InfoMap **sc, int ns);
static int isInfN(Node *a) { return (a->k == N_ID && !strcmp(a->name, "inf")) || (a->k == N_UN && a->op == '-' && a->a->k == N_ID && !strcmp(a->a->name, "inf")); }
static int chkCurve(NodeList *A, int iz, InfoMap **sc, int ns, const char *who) {   /* z = g(t), t = t0, t1 (A->v[iz] · iz+1 · iz+2) — 곡선이면 1 */
    if (A->n < iz + 3 || !A->v[iz + 1]->argKey) return 0;
    Node *g = A->v[iz], *tA = A->v[iz + 1], *tB = A->v[iz + 2];
    if (!strcmp(tA->argKey, "z")) E(tA, "%s 의 곡선 변수는 z 가 아닌 이름입니다 — z = g(t), t = 0, 2 * pi()", who);
    if (tB->argKey) E(tB, "%s 의 곡선 구간 끝에는 이름을 붙이지 않습니다 — z = g(t), t = 0, 2 * pi()", who);
    const char *nm[1] = {jb_in(tA->argKey)}; int tg = exVars(g, nm, 1, sc, ns);
    if (tg != TY_COMP && !isNumA(g, tg, 0)) E(g, "곡선 z = g(%s) 는 %s 로 계산하는 복소수 식입니다 (받은 형식: %s)", tA->argKey, tA->argKey, tyTxt(tg, g));
    for (int i = 1; i < 3; i++) { Node *a = A->v[iz + i]; int ta = ex(a, sc, ns); if (!isNumA(a, ta, 0)) E(a, "곡선의 %s 구간은 숫자입니다 (받은 형식: %s)", tA->argKey, tyTxt(ta, a)); }
    return 1;
}
static void chkZPath(Node *e, InfoMap **sc, int ns, const char *pu) {   /* itg 의 z = 경로 — 직선 (셋째 값) 또는 경로 하나 */
    Node *p = e->args.v[1];
    if (e->args.n == 3) {
        if (p->k == N_CALL && !p->lib && (!strcmp(p->name, "circle") || !strcmp(p->name, "arc"))) E(p, "%s(…) 는 그것만으로 경로입니다 — itg(f(z), z = %s(…)) (셋째 값 없이)", p->name, p->name);
        for (int i = 1; i < 3; i++) { Node *a = e->args.v[i]; int ta = ex(a, sc, ns); if (ta != TY_COMP && !isNumA(a, ta, 0)) E(a, "직선 경로의 끝은 숫자나 복소수입니다 (받은 형식: %s)", tyTxt(ta, a)); }
        return;
    }
    if (p->k != N_CALL && p->k != N_MAT) { int tp = ex(p, sc, ns); if (tp != TY_LIST) E(p, "경로는 %s 입니다 — 점 하나만 주면 직선의 끝 (셋째 값) 이 필요합니다 (받은 형식: %s)", pu, tyTxt(tp, p)); return; }
    chkPathNode(p, sc, ns, pu);
}
static int exVars(Node *a, const char **nm, int n, InfoMap **sc, int ns) {   /* 그 식만의 float 변수들 (ode 의 t · y · 상태 변수) */
    InfoMap **s2 = jb_alloc(sizeof(InfoMap *) * (size_t)(ns + 1)); memcpy(s2, sc, sizeof(InfoMap *) * (size_t)ns); s2[ns] = im_new();
    for (int i = 0; i < n; i++) { Info *xi = info_new(jb_in(nm[i]), TY_FLOAT, NULL); xi->kind = VK_LOCAL; xi->mod = M->name; xi->file = M->file; xi->line = a->line; xi->used = 1; xi->capd = 1; xi->symX = 1; im_set(s2[ns], xi); }
    int t = ex(a, s2, ns + 1); free(s2); return t;
}
static int ex(Node *e, InfoMap **sc, int ns) {
    switch (e->k) {
    case N_FNREF: return e->ty;   /* 다시 검사할 때 */
    case N_LAMBDA: lambdaCheck(e, sc, ns); return e->ty;
    case N_NUM:
        if (e->cpx) return e->ty = TY_COMP;   /* 3i — 허수 */
        if (!e->isFloat && e->num > 2147483647) { BIGLIT++; e->big = 2; }   /* 큰 정수 글자: jaw.setInfinite 변수의 식에만 (검사가 끝난 뒤 bigMark 가 확인) */
        return e->ty = e->isFloat ? TY_FLOAT : TY_INT;
    case N_STR: if (e->tyLit && !e->tyOk) E(e, "형식 '%s' 은(는) 값 자리에 쓸 수 없습니다 — jaw.transmittToOther(\"id\", 값, 형식) · jaw.TmCn(\"id\", 형식) 의 마지막 값에만 씁니다", e->str); return e->ty = TY_STRING;
    case N_BOOL: return e->ty = TY_BIT;
    case N_DPART: {   /* data.이름.getPart(시작, 끝) → data (0 부터 · 끝은 빠짐) */
        dataVar(e, sc, ns);
        if (e->str) {   /* data.이름.f64(번호) · i32 · u8 · size — 몇 번째 값 (바이트 = 번호 × 크기) */
            int sz = !strcmp(e->str, "size");
            if (e->args.n != (sz ? 0 : 1)) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->str, sz ? 0 : 1, e->args.n);
            if (!sz) idxInt(e->args.v[0], ex(e->args.v[0], sc, ns), e->str, 0);
            return e->ty = !strcmp(e->str, "f64") ? TY_FLOAT : TY_INT;
        }
        if (e->args.n != 2) E(e, "'getPart' 은(는) 값 2개가 필요합니다 (받은 값: %d개)", e->args.n);
        for (int i = 0; i < 2; i++) idxInt(e->args.v[i], ex(e->args.v[i], sc, ns), "getPart", i);
        return e->ty = TY_DATA;
    }
    case N_ID: {
        curLine = e->line;
        Info *i = look(e->name, sc, ns);
        if (!i) {
            Node *fd; Module *fm = fnByName(e->name, &fd); if (fm) return fnRefNode(e, fm, fd);   /* 함수 이름 = 함수 값 */
            if (mod_use(M, e->name)) E(e, "'%s' 은(는) 라이브러리 별칭입니다 — '%s.명령어' 형태로 쓰세요", e->name, e->name);
            E(e, "변수 '%s' 이(가) 선언되지 않았습니다 (var 형식 call %s; 으로 먼저 만드세요)", e->name, e->name);
        }
        if (i->ty == TY_DYN) E(e, "dynFunc '%s' 은(는) 값이 아니라 %s(…) 로 부릅니다 (값 없이 %s() = 지금 매개변수 그대로)", e->name, e->name, e->name);
        e->info = i; if (i->hasDims) { e->dims[0] = i->dims[0]; e->dims[1] = i->dims[1]; e->hasDims = 1; }
        return e->ty = i->ty;
    }
    case N_MAT: {
        if (!e->asList && !e->empty && e->nrows == 1) for (int q = 0; q < e->args.n; q++) if (e->args.v[q]->k == N_MAT && !e->args.v[q]->empty) { e->asList = 1; e->comp = 1; break; }   /* [[x, y], …] 안의 [[…]] = 행렬 목록 (리스트) */
        if (e->asList) {
            if (e->nrows != 1) E(e, "리스트는 [a, b, c] 처럼 한 줄로 씁니다 ('|' 는 쓸 수 없음)");
            for (int q = 0; q < e->args.n; q++) { Node *x = e->args.v[q]; if (e->comp) compMark(x, sc, ns); itemOk(x, ex(x, sc, ns), e->comp); }
            return e->ty = e->comp ? TY_COMPOUND : TY_LIST;
        }
        if (e->empty) E(e, "빈 행렬은 쓸 수 없습니다");
        for (int q = 0; q < e->args.n; q++) {
            Node *x = e->args.v[q]; int t = ex(x, sc, ns);
            if (t == TY_COMP && e->nrows == 1) {   /* [1, 2i, 3] — 복소수가 든 한 줄은 리스트 (행렬은 실수만) */
                e->asList = 1;
                for (int r = 0; r < e->args.n; r++) { Node *y = e->args.v[r]; itemOk(y, r <= q ? y->ty : ex(y, sc, ns), 0); }
                return e->ty = TY_LIST;
            }
            if (!isNumA(x, t, 0)) E(x, t == TY_COMP ? "행렬에는 실수만 넣을 수 있습니다 (받은 형식: %s) — 복소수는 한 줄 리스트 [1, 2i] 로" : "행렬에는 숫자(float)만 넣을 수 있습니다 (받은 형식: %s)", tyTxt(t, x));
        }
        e->dims[0] = e->nrows; e->dims[1] = e->rowLen[0]; e->hasDims = 1;
        return e->ty = TY_MATRIX;
    }
    case N_IDX: {
        int t = ex(e->a, sc, ns);
        if (t == TY_ANY && e->c) { idxCheck(e, sc, ns, NULL); e->anyBase = 1; return e->ty = TY_FLOAT; }
        if (isL(t) || t == TY_ANY) {
            if (e->c) E(e, "리스트 항목은 [번호] 하나로 씁니다 (예: list[2])");
            if (t == TY_ANY) e->anyBase = 1;
            int it = ex(e->b, sc, ns);
            if (it == TY_STRING && (t == TY_COMPOUND || t == TY_ANY)) { e->strKey = 1; return e->ty = TY_ANY; }   /* c["이름"] — [이름, 값] 짝 */
            if (it == TY_STRING) E(e->b, "이름으로 꺼내기 (\"이름\") 는 compound 에만 씁니다 — list 는 [번호]");
            if (it == TY_ANY) e->b->chk = TY_INT;
            else if (it != TY_INT && it != TY_BIT && !(it == TY_FLOAT && e->b->anyInt)) E(e->b, "리스트 번호는 int 여야 합니다 (받은 형식: %s)", tyTxt(it, e->b));
            return e->ty = TY_ANY;
        }
        if (t != TY_MATRIX) E(e, "[행, 열] 은 행렬에만 쓸 수 있습니다 (받은 형식: %s)", ty_name(t));
        if (!e->c) E(e, "행렬 성분은 [행, 열] 두 번호로 씁니다 (예: m[0, 1] · 번호는 0 부터)");
        idxCheck(e, sc, ns, e->a->hasDims ? e->a->dims : NULL); return e->ty = TY_FLOAT;
    }
    case N_OBJPROP:
        if (e->key >= K_ANIM && e->id && animVar(e)) return ex(e, sc, ns);   /* 귀속된 파일에 같은 이름의 변수가 있으면 그 변수 */
        if (e->colLib) {
            const char *al = mod_use(M, e->colLib); if (!al) aliasErr(e->colLib, e);
            if (e->key == K_ANIFR) { if (strcmp(al, MAG_ID)) E(e, "'%s.obj.….%s' 는 Magellan 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop, e->colLib, al); }
            else if (e->key == K_WSQ || e->key == K_WSB || e->key == K_WPC || e->key == K_WDF) { if (strcmp(al, WAK_ID)) E(e, "'%s.obj.….%s' 는 wakppuBall 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop, e->colLib, al); }
            else if ((e->key >= K_ROTX && e->key <= K_ROTZ) || e->key == K_COLPZ) { if (strcmp(al, BOX_ID)) E(e, "'%s.obj.….%s' 는 jook 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop, e->colLib, al); }
            else if (strcmp(al, COL_ID) && strcmp(al, BOX_ID)) E(e, "'%s.obj.….%s' 는 colliders · jook 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop, e->colLib, al);
        }
        if (!e->id && !M->bound) E(e, "obj.%s 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 obj.id.%s)", e->prop, e->prop);
        if (STR_KEY(e->key)) return e->ty = TY_STRING;
        if (e->key == K_ISTRIG || e->key == K_ISCOL || e->key == K_WSQ || e->key == K_WSB || e->key == K_WDF || e->key == K_ANIMEND) return e->ty = TY_BIT;
        if (e->key == K_ANIFR || e->key == K_WPC) return e->ty = TY_INT;
        if (e->key == K_ZPOS || e->key == K_ZSCALE || e->key == K_ZVEL || (e->key >= K_ANGLE && e->key <= K_ROTZ) || (e->key >= K_COLPX && e->key <= K_COLPZ)) return e->ty = TY_FLOAT;   /* collidedPointX/Y/Z = 접점 (가운데 기준) */   /* obJector 의 3D 모델 · 돌아간 각도 (읽기 전용) */
        e->dims[0] = 1; e->dims[1] = 2; e->hasDims = 1; return e->ty = TY_MATRIX;
    case N_OBJKEEP:
        if (!objCtx && !M->bound) E(e, "obj.%s 은(는) dis.setObjPos / setObjScale / setObject / col.setVelocity 의 값 안이나, dis.BelongObj 로 오브젝트에 귀속된 파일에서만 쓸 수 있습니다", e->name);
        return e->ty = TY_FLOAT;
    case N_OBJVAR: {
        int nv; Info **vm = objVarsOf(e->id, &nv); Info *i = NULL;
        for (int q = 0; q < nv; q++) if (vm[q]->name == e->name) i = vm[q];
        if (!i) {
            if (vm) {
                char b[1024] = ""; for (int q = 0; q < nv; q++) { if (q) strncat(b, ", ", sizeof b - strlen(b) - 1); strncat(b, vm[q]->name, sizeof b - strlen(b) - 1); }
                E(e, "오브젝트 '%s' 에 귀속된 파일에 변수 '%s' 이(가) 없습니다 (있는 변수: %s)", e->id, e->name, nv ? b : "없음");
            }
            Info *pv = parentVarOf(e->name);   /* 귀속 선언이 없는 id (dis.cloneObj 로 만든 것 · 실행 중 귀속) — 귀속된 파일들의 같은 이름 변수 (형식이 하나일 때) */
            if (pv && !pv->clash) { e->info = pv; if (pv->hasDims) { e->dims[0] = pv->dims[0]; e->dims[1] = pv->dims[1]; e->hasDims = 1; } return e->ty = pv->ty; }
            if (pv) E(e, "귀속된 파일들에서 변수 '%s' 의 형식이 서로 달라 오브젝트 '%s' 의 것을 정할 수 없습니다 — 그 오브젝트에 귀속 선언 (dis.BelongObj(\"%s\")) 이 있는 파일을 씁니다", e->name, e->id, e->id);
            E(e, "'%s' 은(는) 오브젝트 속성이 아닙니다 (Position, Scale, Velocity, Color, Text, Xpos, Ypos, Xscale, Yscale, Xvel, Yvel, IsTrigged, TriggedId) — 귀속된 파일의 변수라면 dis.BelongObj 로 '%s' 에 파일을 귀속시키세요", e->name, e->id);
        }
        e->info = i; if (i->hasDims) { e->dims[0] = i->dims[0]; e->dims[1] = i->dims[1]; e->hasDims = 1; }
        return e->ty = i->ty;
    }
    case N_CANOBJ: {
        const char *al = mod_use(M, e->lib); if (!al) aliasErr(e->lib, e);
        if (e->btn == 't') {   /* jook.obj.id.isTouched */
            if (strcmp(al, BOX_ID)) E(e, "'%s.obj.….isTouched' 는 jook 라이브러리 값입니다 ('%s' 은(는) %s)", e->lib, e->lib, al);
            if (jbExpBlocked(al, "isTouched")) E(e, "'%s.obj.….isTouched' 은(는) 시범적 기능입니다 — 설정 「중요 설정」 에서 「시범적 기능」 을 켜고 저장 및 재시작하거나, 이 줄을 지우십시오", e->lib);
            if (!mod_uses_lib(M, OJE_ID)) E(e, "jook 은 obJector 의 3D 충돌이라 이 파일에 'Use obJector call 별칭;' 도 필요합니다");
            if (!e->id && !M->bound) E(e, "%s.obj.isTouched 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.isTouched)", e->lib, e->lib);
            return e->ty = TY_BIT;
        }
        if (strcmp(al, CAN_ID)) E(e, "'%s.obj.….isMouseTouched' 는 Canvas 라이브러리 값입니다 ('%s' 은(는) %s)", e->lib, e->lib, al);
        needDis(e, "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
        if (!e->id && !M->bound) E(e, "%s.obj.isMouseTouched 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.isMouseTouched)", e->lib, e->lib);
        return e->ty = TY_BIT;
    }
    case N_MEMBER: {
        if (!mod_use(M, e->lib)) {   /* 변수.필드 — 그 변수가 Type 으로 만든 값이면 */
            Info *vi = look(e->lib, sc, ns);
            if (vi && isRec(vi->ty)) { Node *b = node_new(N_ID, e->line, e->file); b->name = e->lib; e->k = N_FIELD; e->a = b; e->lib = NULL; return ex(e, sc, ns); }
            if (vi && vi->ty == TY_COMP) { Node *b = node_new(N_ID, e->line, e->file); b->name = e->lib; e->k = N_FIELD; e->a = b; e->lib = NULL; return ex(e, sc, ns); }   /* z.rl · z.im */
            if (vi && !isL(vi->ty) && !dbg_has_id(e->lib)) E(e, "'%s.%s' — '.필드' 는 Type 으로 만든 값에만 씁니다 ('%s' 은(는) %s)", e->lib, e->name, e->lib, tyTxt(vi->ty, NULL));
        }
        Info *li = listOf(e->lib, sc, ns);
        if (li) {
            if (strcmp(e->name, "length")) E(e, "리스트 '%s' 에서 읽을 수 있는 값은 %s.length (항목 개수) 와 %s.find(값) 입니다", e->lib, e->lib, e->lib);
            e->lnode = lnode(e->lib, li, e->line); return e->ty = TY_INT;
        }
        const char *al = mod_use(M, e->lib);
        if (al && e->name && jbExpBlocked(al, e->name)) E(e, "'%s.%s' 은(는) 시범적 기능입니다 — 설정 「중요 설정」 에서 「시범적 기능」 을 켜고 저장 및 재시작하거나, 이 줄을 지우십시오", e->lib, e->name);
        if (!al && dbg_has_id(e->lib)) {   /* jaw.deBug(…) save as ("id") 의 값: id.bugOn · bugMsg · bugLine · bugFile · running */
            static const char *DV[] = {"bugOn", "bugMsg", "bugLine", "bugFile", "running"}; int k = -1;
            for (int q = 0; q < 5; q++) if (!strcmp(e->name, DV[q])) k = q;
            if (k < 0) E(e, "디버그 '%s' 의 값은 %s.bugOn · bugMsg · bugLine · bugFile · running 입니다 (받은 이름: %s)", e->lib, e->lib, e->name);
            e->target = M_JAW; e->key = 100 + k; return e->ty = k == 1 || k == 3 ? TY_STRING : k == 2 ? TY_INT : TY_BIT;
        }
        if (!al && !look(e->lib, sc, ns)) { Node *d = NULL; Module *o = methodFn(e, &d); if (o) { fnRefNode(e, o, d); e->fnObj = e->lib; return e->ty; } }   /* hero.heal = 오브젝트의 메서드 값 */
        if (!al) aliasErr(e->lib, e);
        if (!strcmp(al, OPX_ID)) {   /* opx.isShader = 사실적 빛 켜짐 (opx.setShader) */
            if (!strcmp(e->name, "isShader")) { e->target = M_JAW; e->key = 19; return e->ty = TY_BIT; }
            E(e, "optix 에 값 '%s' 이(가) 없습니다 (사용 가능: isShader · 명령어는 %s.%s(...) 로 호출)", e->name, e->lib, e->name);
        }
        if (!strcmp(al, "jawbreaker")) {   /* jaw.nowYear … (지금 시각) — 편집기의 JAW_VARS 와 같게 */
            int k = jaw_now_key(e->name);
            if (!strcmp(e->name, "inputText")) { e->target = M_JAW; e->key = 10; return e->ty = TY_STRING; }   /* jaw.textInput 의 글자 (textin.c) */
            if (!strcmp(e->name, "inputDone")) { e->target = M_JAW; e->key = 11; return e->ty = TY_BIT; }
            if (!strcmp(e->name, "Lang")) { e->target = M_JAW; e->key = 13; return e->ty = TY_STRING; }
            if (pad_name(e->name) >= 0) {   /* jaw.pad.LX … · jaw.pad2.LX … (게임패드 · pad.c) */
                const char *dot = strchr(e->name, '.'); int a = dot ? pad_axis(dot + 1) : -1;
                if (a < 0) E(e, "%s.%.4s. 다음에는 LX · LY · RX · RY (스틱 -1 ~ 1) · LT · RT (방아쇠 0 ~ 1) · on (연결됨) 을 씁니다%s%s", e->lib, pad_name(e->name) ? e->name : "pad", dot ? " — 받은 이름: " : "", dot ? dot + 1 : "");
                P.pad = 1; e->target = M_JAW; e->key = 30 + pad_name(e->name) * 7 + a; return e->ty = a == 6 ? TY_BIT : TY_FLOAT;
            }
            if (!strcmp(e->name, "hasInputPermit")) { e->target = M_JAW; e->key = 21; return e->ty = TY_BIT; }   /* jaw.getInputPermit 에서 허락받음 */
            if (!strcmp(e->name, "exFile")) { e->target = M_JAW; e->key = 20; return e->ty = TY_STRING; }   /* jaw.openExFile 로 연 파일 ("" = 없음) */
            if (!strcmp(e->name, "maxCore")) { e->target = M_JAW; e->key = 18; return e->ty = TY_INT; }   /* 지금 쓰는 코어 수 (jaw.setMaxCore) */   /* 게임을 켠 사람의 언어 (run.c jaw_lang) */
            if (k < 0) E(e, "jawbreaker 에 값 '%s' 이(가) 없습니다 (사용 가능: %s, inputText, inputDone, Lang, maxCore, exFile, pad.LX … · 명령어는 %s.%s(...) 로 호출)", e->name, JAW_NOW_LIST, e->lib, e->name);
            e->target = M_JAW; e->key = k; return e->ty = k == 8 || k == 9 ? TY_FLOAT : TY_INT;
        }
        if (!strcmp(al, LM_ID)) {   /* lm.on · isHost · me · count · msgs · serial · peers */
            int k = lm_value_key(e->name);
            if (k < 0) E(e, "Locmitt 에 값 '%s' 이(가) 없습니다 (사용 가능: %s · 명령어는 %s.%s(...) 로 호출)", e->name, LM_VAL_LIST, e->lib, e->name);
            e->target = M_JAW; e->key = 200 + k; return e->ty = k <= 1 ? TY_BIT : k == 5 || k == 8 || k == 9 ? TY_STRING : k == 6 ? TY_COMPOUND : TY_INT;
        }
        if (!strcmp(al, PJ_ID)) {   /* pj.viewingX · viewingY — 지금 보는 자리 (처음 0, 0 · 한 화면 = 1) */
            int pc = !strcmp(e->name, "pcdX") ? 16 : !strcmp(e->name, "pcdY") ? 17 : 0;   /* pcdX · pcdY = 페이지 좌표 (정수 px · 페이지 맨 위 · 왼쪽 = 0) */
            if (pc) { e->target = M_JAW; e->key = pc; return e->ty = TY_INT; }
            if (strcmp(e->name, "viewingX") && strcmp(e->name, "viewingY")) E(e, "PageJaw 에 값 '%s' 이(가) 없습니다 (사용 가능: viewingX, viewingY, pcdX, pcdY · 단추는 %s.isClicked(\"id\"))", e->name, e->lib);
            e->target = M_JAW; e->key = e->name[7] == 'X' ? 14 : 15; return e->ty = TY_FLOAT;
        }
        if (!strcmp(al, COL_ID)) E(e, "colliders 라이브러리에는 변수가 없습니다 (명령어는 %s.%s(...) 로 호출)", e->lib, e->name);
        if (!strcmp(al, MAG_ID)) E(e, "Magellan 라이브러리에는 변수가 없습니다 (명령어는 %s.%s(...) 로 호출)", e->lib, e->name);
        if (!strcmp(al, BOX_ID) && !strcmp(e->name, "isColRotEnabled")) { e->target = M_JAW; e->key = 12; return e->ty = TY_BIT; }   /* jook 회전 물리가 켜졌는지 */
        if (!strcmp(al, SND_ID) || !strcmp(al, CAM_ID) || !strcmp(al, YUN_ID) || !strcmp(al, BOX_ID)) E(e, "라이브러리 '%s' (부모 포함) 에 변수 '%s' 이(가) 없습니다", al, e->name);
        if (!strcmp(al, CAN_ID)) {
            needDis(e, "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            const char *n = e->name;
            int t = !strcmp(n, "ScreenClicked") ? TY_BIT : !strcmp(n, "MouseX") || !strcmp(n, "MouseY") || !strcmp(n, "Wheel") || !strcmp(n, "Touch1X") || !strcmp(n, "Touch1Y") || !strcmp(n, "Touch2X") || !strcmp(n, "Touch2Y") ? TY_FLOAT : !strcmp(n, "TouchCount") ? TY_INT : !strcmp(n, "SceneName") || !strcmp(n, "TouchedObj") || !strcmp(n, "FocusedInput") ? TY_STRING : 0;
            if (!t) E(e, "Canvas 에 변수 '%s' 이(가) 없습니다 (사용 가능: ScreenClicked, MouseX, MouseY, Wheel, TouchCount, Touch1X, Touch1Y, Touch2X, Touch2Y, SceneName, TouchedObj, FocusedInput · 입력칸은 %s.input.id.text · done)", e->name, e->lib);
            e->target = M_CAN; return e->ty = t;
        }
        if (!strcmp(al, OJE_ID)) {   /* 메인 카메라 읽기 값 (oje 만) */
            static const char *CN[] = {"CamYaw", "CamPitch", "CamDist", "CamX", "CamY", "CamZ", "CamAtX", "CamAtY", "CamAtZ", "CamZoom"};
            for (int q = 0; q < 10; q++) if (!strcmp(e->name, CN[q])) { e->target = M_DIS; e->key = 100 + q; return e->ty = TY_FLOAT; }
            if (strcmp(e->name, "displayX") && strcmp(e->name, "displayY") && strcmp(e->name, "idWidthmode")) E(e, "obJector 에 변수 '%s' 이(가) 없습니다 (사용 가능: displayX, displayY, idWidthmode, CamYaw, CamPitch, CamDist, CamX, CamY, CamZ, CamAtX, CamAtY, CamAtZ, CamZoom)", e->name);
        }
        if (!strcmp(al, DIS_ID) || !strcmp(al, OJE_ID)) {
            if (strcmp(e->name, "displayX") && strcmp(e->name, "displayY") && strcmp(e->name, "idWidthmode")) E(e, "DisPlayer 에 변수 '%s' 이(가) 없습니다 (사용 가능: displayX, displayY, idWidthmode)", e->name);
            e->target = M_DIS; return e->ty = !strcmp(e->name, "idWidthmode") ? TY_BIT : TY_INT;
        }
        { const JdhLib *xl = ext_find(al);
          if (xl) {
            for (int q = 0; q < xl->nvals; q++) if (!strcmp(xl->vals[q].name, e->name)) { e->target = M_EXT; e->ext = &xl->vals[q]; e->extLib = xl->id; return e->ty = ext_ty(xl->vals[q].ty); }
            E(e, "라이브러리 '%s' 에 값 '%s' 이(가) 없습니다", xl->id, e->name);
          } }
        Info *i = resolveVar(al, e->name);
        if (!i) { Node *fd; Module *fm = resolveFunc(al, e->name, &fd); if (fm) return fnRefNode(e, fm, fd); }   /* g.add = 라이브러리 함수 값 */
        if (!i) E(e, "라이브러리 '%s' (부모 포함) 에 변수 '%s' 이(가) 없습니다", al, e->name);
        e->target = M_USER; e->info = i; if (i->hasDims) { e->dims[0] = i->dims[0]; e->dims[1] = i->dims[1]; e->hasDims = 1; }
        return e->ty = i->ty;
    }
    case N_FIELD: {   /* 값.필드 */
        curLine = e->line;
        if (e->a->k == N_MEMBER && pad_name(e->a->name) >= 0 && !strchr(e->a->name, '.') && mod_use(M, e->a->lib) && !strcmp(mod_use(M, e->a->lib), "jawbreaker")) { e->k = N_MEMBER; e->lib = e->a->lib; e->name = jb_intern_cat(jb_intern_cat(e->a->name, "."), e->name); return ex(e, sc, ns); }   /* jaw.pad.LX */
        int t = ex(e->a, sc, ns);
        if (t == TY_COMP) {   /* 복소수의 실수부 · 허수부 (double) */
            e->cpx = !strcmp(e->name, "rl") ? 1 : !strcmp(e->name, "im") ? 2 : 0;
            if (!e->cpx) E(e, "복소수에는 '.%s' 이(가) 없습니다 (.rl = 실수부 · .im = 허수부)", e->name);
            e->fld = e->cpx - 1; return e->ty = TY_FLOAT;
        }
        if (t == TY_ANY) E(e, "'.%s' — 리스트 · compound 항목의 타입은 실행해야 알 수 있습니다 — 먼저 'var 타입이름 call x = 항목;' 으로 받고 x.%s 를 씁니다", e->name, e->name);
        if (!isRec(t)) E(e, "'.%s' 은(는) Type 으로 만든 값의 필드에만 씁니다 (받은 형식: %s)", e->name, tyTxt(t, e->a));
        int k = rec_field(t, e->name); RecType *R = &JB_RECS[t - TY_REC];
        if (k < 0) {
            char b[512] = ""; for (int q = 0; q < R->nf && strlen(b) < 400; q++) { if (q) strcat(b, ", "); strcat(b, R->f[q].name); }
            E(e, "타입 %s 에는 필드 '%s' 이(가) 없습니다 (필드: %s)", R->name, e->name, b);
        }
        RecField *f = &R->f[k]; e->fld = k;
        if (f->hasDims) { e->dims[0] = f->dims[0]; e->dims[1] = f->dims[1]; e->hasDims = 1; }
        return e->ty = f->ty;
    }
    case N_CALL: {
        { Info *fv = e->lib ? NULL : look(e->name, sc, ns);
          if (fv && fv->ty == TY_DYN) { dynArgs(e, fv, sc, ns); e->target = M_DYN; e->info = fv; return e->ty = TY_FLOAT; }   /* dynFunc f(1, 2) */
          if (fv && isFn(fv->ty)) {   /* 함수 형식 변수로 부르기 — f(3) */
              FnSig *S = &JB_SIGS[fv->ty - TY_FN];
              if (!S->ret) E(e, "'%s' 은(는) 값을 돌려주지 않는 함수 (%s) 라 식 안에서 쓸 수 없습니다 — 문장으로 %s(…); 처럼 부릅니다", e->name, S->txt, e->name);
              fnvArgs(e, S, sc, ns); e->target = M_FNV; e->info = fv;
              if (S->ret == TY_MATRIX) { e->dims[0] = S->rd[0]; e->dims[1] = S->rd[1]; e->hasDims = 1; }
              return e->ty = S->ret;
          }
          fnFieldCall(e, sc, ns); }
        if (!e->lib && rec_find(e->name)) {   /* 타입이름(필드 값, …) — 앞에서부터 · 빠진 필드는 기본값 · 타입이름(compound) = 이름으로 */
            int r = rec_find(e->name); RecType *R = &JB_RECS[r - TY_REC]; e->recCtor = r;
            if (e->args.n > R->nf) E(e, "타입 %s 의 필드는 %d개입니다 (받은 값: %d개)", R->name, R->nf, e->args.n);
            if (e->args.n == 1 && R->nf && !isL(R->f[0].ty) && e->args.v[0]->k != N_MAT) {
                int t = ex(e->args.v[0], sc, ns);
                if (t == TY_COMPOUND || t == TY_ANY) { e->strKey = 1; return e->ty = r; }   /* compound 의 [이름, 값] 짝 (fromJson · Store) → 이름으로 */
            }
            for (int q = 0; q < e->args.n; q++) {
                Node *a = e->args.v[q]; RecField *f = &R->f[q];
                if (isL(f->ty) && a->k == N_MAT) { a->asList = 1; a->comp = f->ty == TY_COMPOUND; }
                int t = ex(a, sc, ns);
                if (f->ty == TY_DATA || t == TY_DATA) E(a, "타입의 필드에는 data 를 쓸 수 없습니다");
                char w[160]; snprintf(w, sizeof w, "%s 의 필드 %s", R->name, f->name);
                if (f->ty == TY_MATRIX) needMat(a, t, f->dims, w);
                else if (!fit(a, t, f->ty)) E(a, "%s 은(는) %s 형식입니다 (받은 형식: %s)", w, ty_name(f->ty), tyTxt(t, a));
            }
            return e->ty = r;
        }
        int mn = math_n(e->name);
        Info *li = e->lib ? listOf(e->lib, sc, ns) : NULL;
        if (li) {
            if (strcmp(e->name, "find")) E(e, "'%s.%s(...)' 은(는) 값을 돌려주지 않습니다 — 식 안에서는 %s.find(값) 과 %s.length 를 씁니다", e->lib, e->name, e->lib, e->lib);
            if (e->args.n != 1) E(e, "'find' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->args.n);
            int ft = ex(e->args.v[0], sc, ns); if (ft != TY_ANY) itemOk(e->args.v[0], ft, li->ty == TY_COMPOUND);
            e->lnode = lnode(e->lib, li, e->line); e->lfind = 1; return e->ty = TY_INT;
        }
        if (e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), CAN_ID) && !strcmp(e->name, "isKeyInput"))
            E(e, "isKeyInput 은 jawbreaker 로 옮겼습니다 — jaw.isKeyInput(\"키\") 로 쓰세요 (Use jawbreaker call jaw;)");
        Node *ufd = NULL; Module *uf = userFn(e, &ufd);
        int jaw = e->lib ? (mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), "jawbreaker")) : !uf;
        if (!strcmp(e->name, "isKeyInput") && jaw) {
            if (e->args.n != 1) E(e, "'isKeyInput' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->args.n);
            int kt = ex(e->args.v[0], sc, ns);
            if (!fit(e->args.v[0], kt, TY_STRING)) E(e->args.v[0], "isKeyInput 에는 키 이름(문자열)을 넣습니다 (예: \"a\", \"space\", \"up\") — 받은 형식: %s", tyTxt(kt, e->args.v[0]));
            e->canKey = 1; return e->ty = TY_BIT;
        }
        if (!strcmp(e->name, "isPadInput") && jaw) {   /* jaw.isPadInput("a"(, 패드 번호)) */
            if (e->args.n != 1 && e->args.n != 2) E(e, "'isPadInput' 은(는) 값 1개나 2개가 필요합니다 — isPadInput(\"a\") · 둘째 패드는 isPadInput(\"a\", 2) (받은 값: %d개)", e->args.n);
            Node *b = e->args.v[0]; int bt = ex(b, sc, ns);
            if (!fit(b, bt, TY_STRING)) E(b, "isPadInput 에는 버튼 이름(문자열)을 넣습니다 (예: \"a\", \"start\") — 받은 형식: %s", tyTxt(bt, b));
            if (b->k == N_STR && pad_btn(b->str) < 0) E(b, "게임패드에 버튼 '%s' 이(가) 없습니다 — a b x y lb rb lt rt up down left right start back ls rs 가운데 하나", b->str);
            if (e->args.n == 2) { Node *q = e->args.v[1]; int qt = ex(q, sc, ns); if (!fit(q, qt, TY_INT)) E(q, "패드 번호는 1 ~ 4 의 정수입니다 — 받은 형식: %s", tyTxt(qt, q)); if (q->k == N_NUM && (q->num < 1 || q->num > 4)) E(q, "패드 번호는 1 ~ 4 입니다"); }
            P.pad = 1; e->padQ = 1; return e->ty = TY_BIT;
        }
        if (!strcmp(e->name, "fileExists") && jaw) {
            if (e->args.n != 1) E(e, "'fileExists' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->args.n);
            int pt = ex(e->args.v[0], sc, ns);
            if (!fit(e->args.v[0], pt, TY_STRING)) E(e->args.v[0], "fileExists 에는 경로(문자열)를 넣습니다 (예: \"save/s.json\") — 받은 형식: %s", tyTxt(pt, e->args.v[0]));
            e->fileEx = 1; return e->ty = TY_BIT;
        }
        int zer = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), ZER_ID);
        if ((!strcmp(e->name, "peerOn") || !strcmp(e->name, "peerMsgs")) && jaw) E(e, "'%s' 은(는) Zerver 로 옮겼습니다 — 파일 위쪽에 'Use Zerver call zer;' 을 쓰고 zer.%s(…) 로 쓰십시오", e->name, e->name);
        int pjv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), PJ_ID);
        if (pjv && !strcmp(e->name, "isClicked")) {   /* pj.isClicked("id") → bit (읽으면 지움) */
            if (e->args.n != 1) E(e, "'isClicked' 은(는) 값 1개 (\"단추 id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            int pt = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], pt, TY_STRING)) E(e->args.v[0], "isClicked 에는 단추 id (문자열) 를 넣습니다 — 받은 형식: %s", tyTxt(pt, e->args.v[0]));
            e->pageQ = 1; return e->ty = TY_BIT;
        }
        int sto = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), STORE_ID);
        if (sto && (!strcmp(e->name, "has") || !strcmp(e->name, "count") || !strcmp(e->name, "length"))) {   /* db.has("모음", "키") · db.count("모음") · db.length("모음") */
            int want = !strcmp(e->name, "has") ? 2 : 1;
            if (e->args.n != want) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->name, want, e->args.n);
            for (int i = 0; i < want; i++) { int pt = ex(e->args.v[i], sc, ns); if (!fit(e->args.v[i], pt, TY_STRING)) E(e->args.v[i], "%s 의 %d번째 값은 문자열 (모음 · 키 이름) 입니다 — 받은 형식: %s", e->name, i + 1, tyTxt(pt, e->args.v[i])); }
            e->storeQ = 1; return e->ty = !strcmp(e->name, "has") ? TY_BIT : TY_INT;
        }
        int nnv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), NN_ID);
        if (nnv && (!strcmp(e->name, "loss") || !strcmp(e->name, "valLoss") || !strcmp(e->name, "accuracy") || !strcmp(e->name, "metric") || !strcmp(e->name, "classify") || !strcmp(e->name, "dataCount") || !strcmp(e->name, "epochCount") || !strcmp(e->name, "isStopped") || !strcmp(e->name, "coef"))) {   /* nn.loss("m") · nn.metric("m", "r2", "val") · nn.classify("m", 입력) … */
            int met = !strcmp(e->name, "metric") || !strcmp(e->name, "coef"), cf = !strcmp(e->name, "coef"), want = met ? 3 : !strcmp(e->name, "classify") ? 2 : 1;
            if (e->args.n != want) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)%s", e->name, want, e->args.n, met ? (cf ? " — nn.coef(\"회귀\", \"항\", \"p\")" : " — nn.metric(\"모델\", \"r2\", \"val\")") : "");
            int pt = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], pt, TY_STRING)) E(e->args.v[0], "%s 의 첫 값은 모델 이름 (문자열) 입니다 — 받은 형식: %s", e->name, tyTxt(pt, e->args.v[0]));
            if (met) for (int i = 1; i < 3; i++) { int t2 = ex(e->args.v[i], sc, ns); if (!fit(e->args.v[i], t2, TY_STRING)) E(e->args.v[i], "%s 의 %d번째 값은 문자열입니다 (%s) — 받은 형식: %s", e->name, i + 1, cf ? (i == 1 ? "항 이름: intercept · temp · temp^2 · temp*pressure" : "coef · se · t · p · lo · hi") : i == 1 ? "loss · mse · rmse · mae · r2 · accuracy" : "train · val · all", tyTxt(t2, e->args.v[i])); }
            if (want == 2) ex(e->args.v[1], sc, ns);   /* 입력: 숫자 · list · 행렬 (실행 때 수를 맞춤) */
            e->nnQ = 1; return e->ty = (!strcmp(e->name, "loss") || !strcmp(e->name, "valLoss") || !strcmp(e->name, "accuracy") || met) ? TY_FLOAT : !strcmp(e->name, "isStopped") ? TY_BIT : TY_INT;
        }
        if (e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), NPP_ID)) {   /* npp.write("모델") → string · npp.compose("모델", 동사, 낱말, 낱말 [, 동사, 낱말, 낱말 …]) */
            static const struct { const char *n; int na, ty; const char *how; } PV[] = {{"write", 1, TY_STRING, "\"모델\""}, {"writeFrom", 2, TY_STRING, "\"모델\", \"글\""}, {"compose", 4, TY_STRING, "\"모델\", \"동사\", \"낱말\", \"낱말\""},
                {"nextWords", 3, TY_LIST, "\"모델\", \"글\", 5"}, {"isCopy", 2, TY_BIT, "\"모델\", \"글\""}, {"metric", 2, TY_FLOAT, "\"모델\", \"perplexity\""}, {"composeWords", 2, TY_STRING, "\"모델\", \"낱말, 낱말, 낱말\""}};
            int q = 0; while (q < 7 && strcmp(PV[q].n, e->name)) q++;
            if (q == 7) E(e, "NeuronPP 에 '%s' 값이 없습니다 (값: %s · 명령: %s)", e->name, NPP_VAL_LIST, specList(NPP_FUNCS, "npp.", 0));
            int cmp = q == 2, okN = cmp ? (e->args.n >= 4 && e->args.n <= 13 && (e->args.n - 1) % 3 == 0) : e->args.n == PV[q].na;
            if (!okN) { if (cmp) E(e, "'compose' 는 모델 뒤에 (동사, 낱말, 낱말) 을 1 ~ 4 묶음 적습니다 (동사 \"?\" = 모델이 고름) — npp.compose(%s) (받은 값: %d개)", PV[q].how, e->args.n); E(e, "'%s' 은(는) 값 %d개가 필요합니다 — npp.%s(%s) (받은 값: %d개)", e->name, PV[q].na, e->name, PV[q].how, e->args.n); }
            for (int i = 0; i < e->args.n; i++) { Node *a = e->args.v[i]; int pt = ex(a, sc, ns), w = PV[q].ty == TY_LIST && i == PV[q].na - 1 ? TY_INT : TY_STRING; if (!fit(a, pt, w)) E(a, "npp.%s 의 %d번째 값은 %s 입니다 — npp.%s(%s) (받은 형식: %s)", e->name, i + 1, ty_name(w), e->name, PV[q].how, tyTxt(pt, a)); }
            e->nppQ = 1; return e->ty = PV[q].ty;
        }
        if (e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), NUP_ID)) {   /* nup.lang("글") → string · nup.kind("모델", "t/1/1/3") … (i = 마지막 값이 int) */
            static const struct { const char *n; int na, ty; const char *how; } NV[] = {{"lang", 1, TY_STRING, "\"글\""}, {"kind", 2, TY_STRING, "\"모델\", \"문서/항목/문장/어절\""}, {"kindOf", 2, TY_STRING, "\"모델\", \"낱말\""}, {"explain", 2, TY_STRING, "\"모델\", \"문서/항목/문장/어절\""},
                {"metric", 2, TY_FLOAT, "\"모델\", \"accuracy\""}, {"nearWords", 3, TY_LIST, "\"모델\", \"낱말\", 5"}, {"mixedWords", 2, TY_LIST, "\"모델\", 5"}};
            static const struct { const char *n; int na; const char *how; } RV[] = {{"subject", 1, "\"글\""}, {"verb", 1, "\"글\""}, {"object", 1, "\"글\""}, {"part", 2, "\"글\", \"이름\""}, {"clauseCount", 1, "\"글\""}};   /* 주어 · 동사 · 목적어 (text/role.c) — 끝에 절 번호 (int) 를 더 적을 수 있음 */
            int rq = 0; while (rq < 5 && strcmp(RV[rq].n, e->name)) rq++;
            if (rq < 5) {
                int opt = rq != 4;
                if (e->args.n != RV[rq].na && !(opt && e->args.n == RV[rq].na + 1)) E(e, "'%s' 은(는) 값 %d개%s 필요합니다 — nup.%s(%s)%s (받은 값: %d개)", e->name, RV[rq].na, opt ? " (끝에 절 번호를 더 적어도 됨) 가" : "가", e->name, RV[rq].how, opt ? " · 둘째 절은 끝에 2" : "", e->args.n);
                for (int i = 0; i < e->args.n; i++) { Node *a = e->args.v[i]; int pt = ex(a, sc, ns), w = i < RV[rq].na ? TY_STRING : TY_INT; if (!fit(a, pt, w)) E(a, "nup.%s 의 %d번째 값은 %s 입니다 — nup.%s(%s%s) (받은 형식: %s)", e->name, i + 1, ty_name(w), e->name, RV[rq].how, i < RV[rq].na ? "" : ", 2", tyTxt(pt, a)); }
                e->nupQ = 1; return e->ty = rq == 4 ? TY_INT : TY_STRING;
            }
            int q = 0; while (q < 7 && strcmp(NV[q].n, e->name)) q++;
            if (q == 7) E(e, "NeuronPlus 에 '%s' 값이 없습니다 (값: %s · 명령: %s)", e->name, NUP_VAL_LIST, specList(NUP_FUNCS, "nup.", 0));
            if (e->args.n != NV[q].na) E(e, "'%s' 은(는) 값 %d개가 필요합니다 — nup.%s(%s) (받은 값: %d개)", e->name, NV[q].na, e->name, NV[q].how, e->args.n);
            for (int i = 0; i < NV[q].na; i++) { Node *a = e->args.v[i]; int pt = ex(a, sc, ns), w = NV[q].ty == TY_LIST && i == NV[q].na - 1 ? TY_INT : TY_STRING; if (!fit(a, pt, w)) E(a, "nup.%s 의 %d번째 값은 %s 입니다 — nup.%s(%s) (받은 형식: %s)", e->name, i + 1, ty_name(w), e->name, NV[q].how, tyTxt(pt, a)); }
            e->nupQ = 1; return e->ty = NV[q].ty;
        }
        int advv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), ADV_ID);
        if (advv && (!strcmp(e->name, "formula") || !strcmp(e->name, "coefs"))) {   /* avM.formula(식) → string · avM.coefs(식) → list (x 의 다항식) */
            if (e->args.n != 1) E(e, "%s 는 식 하나를 넣습니다 — avM.%s(dfc(f(x))) (받은 값: %d개)", e->name, e->name, e->args.n);
            int t0 = exX(e->args.v[0], sc, ns); if (!isNumA(e->args.v[0], t0, 0)) E(e->args.v[0], "%s 에는 x 로 계산하는 숫자 식을 넣습니다 (받은 형식: %s)", e->name, tyTxt(t0, e->args.v[0]));
            e->avmQ = 1; return e->ty = e->name[0] == 'f' ? TY_STRING : TY_LIST;
        }
        if (advv && (!strcmp(e->name, "residue") || !strcmp(e->name, "countZeros"))) {   /* avM.residue(f(z), z = p) → comp · avM.countZeros(f(z), z = 닫힌 경로) → int */
            int rs = e->name[0] == 'r';
            const char *u = rs ? "avM.residue(1 / (z * z + 1), z = 1i)" : "avM.countZeros(z ** 5 - z - 1, z = circle(0, 1))";
            if (e->args.n != 2 && !(!rs && e->args.n == 4 && e->args.v[2]->argKey)) E(e, "%s 은(는) 값 2개입니다 — %s%s (받은 값: %d개)", e->name, u, rs ? "" : " · 닫힌 곡선은 z = g(t), t = 0, 2 * pi()", e->args.n);
            if (e->args.v[0]->argKey) E(e->args.v[0], "'%s=' 은(는) 둘째 값 (z = …) 에만 씁니다 — %s", e->args.v[0]->argKey, u);
            if (!e->args.v[1]->argKey || strcmp(e->args.v[1]->argKey, "z")) E(e->args.v[1], "%s 의 둘째 값은 z = %s 입니다 — %s", e->name, rs ? "점" : "닫힌 경로", u);
            int t = exZ(e->args.v[0], sc, ns); if (t != TY_COMP && !isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "%s 에는 z (복소수) 로 계산하는 식을 넣습니다 (받은 형식: %s)", e->name, tyTxt(t, e->args.v[0]));
            Node *p = e->args.v[1];
            if (!rs && e->args.n == 4) { chkCurve(&e->args, 1, sc, ns, "countZeros"); e->avmQ = 1; return e->ty = TY_INT; }
            if (rs && p->k == N_CALL && !p->lib && (!strcmp(p->name, "circle") || !strcmp(p->name, "arc"))) E(p, "residue 의 z = 에는 점 하나를 넣습니다 (유수를 구할 극) — 경로를 따라 적분하려면 itg(f(z), z = %s(…))", p->name);
            if (rs) { int tp = ex(p, sc, ns); if (tp != TY_COMP && !isNumA(p, tp, 0)) E(p, "residue 의 z = 에는 점 (숫자나 복소수) 을 넣습니다 (받은 형식: %s)", tyTxt(tp, p)); e->avmQ = 1; return e->ty = TY_COMP; }
            if (!(p->k == N_CALL && !p->lib && (!strcmp(p->name, "circle") || !strcmp(p->name, "arc"))) && p->k != N_MAT) { int tp = ex(p, sc, ns); if (tp != TY_LIST) E(p, "countZeros 의 경로는 닫힌 경로입니다 — z = circle(중심, 반지름) · z = arc(중심, 반지름, 0, 360) · z = [처음, …, 처음] (받은 형식: %s)", tyTxt(tp, p)); }
            else chkZPath(e, sc, ns, "z = circle(중심, 반지름) · z = arc(중심, 반지름, 0, 360) · z = [처음, …, 처음]");
            e->avmQ = 1; return e->ty = TY_INT;
        }
        if (advv && !strcmp(e->name, "isContinuous")) {   /* avM.isContinuous(axisY=f(x, a), x0) → bit */
            if (e->args.n != 2) E(e, "isContinuous 는 값 2개입니다 — avM.isContinuous(axisY=f(x, a), 0) (식 안의 x 를 x0 로 가까이 보냄 · 받은 값: %d개)", e->args.n);
            Node *a0 = e->args.v[0];
            if (a0->argKey && strcmp(a0->argKey, "axisY")) E(a0, "isContinuous 의 이름 붙은 값은 axisY= 입니다 (받은 이름: %s)", a0->argKey);
            int t0 = exX(a0, sc, ns); if (!isNumA(a0, t0, 0) && t0 != TY_COMP) E(a0, "isContinuous 의 첫 값은 x 로 계산하는 숫자 식입니다 (예: axisY=f(x, a)) — 받은 형식: %s", tyTxt(t0, a0));
            if (e->args.v[1]->argKey) E(e->args.v[1], "isContinuous 의 둘째 값 (x0) 에는 이름을 붙이지 않습니다");
            int t1 = ex(e->args.v[1], sc, ns); if (!isNumA(e->args.v[1], t1, 0)) E(e->args.v[1], "isContinuous 의 둘째 값은 x0 (숫자) 입니다 — 받은 형식: %s", tyTxt(t1, e->args.v[1]));
            e->avmQ = 1; return e->ty = TY_BIT;
        }
        int gphv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), GPH_ID);
        if (gphv) {   /* gph.hasVector · vectorCount · zoom · funcCount (advmath.c) */
            static const struct { const char *n; int na; int ty; } GQ[] = {{"hasVector",2,TY_BIT},{"vectorCount",1,TY_INT},{"zoom",1,TY_FLOAT},{"funcCount",1,TY_INT},{"domainColorAt",2,TY_STRING},{"pathCount",1,TY_INT},{NULL}};
            int q = 0; while (GQ[q].n && strcmp(GQ[q].n, e->name)) q++;
            if (!mod_uses_lib(M, ADV_ID)) E(e, "Graphite 는 advMath 의 하위 기능입니다 — 같은 파일 위쪽에 Use advMath call avM; 도 쓰십시오");
            if (!GQ[q].n) E(e, "Graphite 에 '%s' 값이 없습니다%s (값: %s · 명령: %s)", e->name, strcmp(e->name, "isContinuous") ? "" : " — 계산 값은 advMath 에 있습니다 (avM.…)", GPH_VAL_LIST, specList(GPH_FUNCS, "gph.", 0));
            if (e->args.n != GQ[q].na) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->name, GQ[q].na, e->args.n);
            for (int i = 0; i < GQ[q].na; i++) { Node *a = e->args.v[i]; int t = ex(a, sc, ns);
                if (i == 1 && GQ[q].ty == TY_STRING) { if (t != TY_COMP && !isNumA(a, t, 0)) E(a, "domainColorAt 의 둘째 값은 평면의 점 (복소수) 입니다 (예: 1 + 2i) — 받은 형식: %s", tyTxt(t, a)); continue; }
                if (!fit(a, t, TY_STRING)) E(a, "%s 의 %d번째 값은 %s (문자열) 입니다 — 받은 형식: %s", e->name, i + 1, i ? "벡터 id" : "복소평면 아이디", tyTxt(t, a)); }
            e->avmQ = 1; return e->ty = GQ[q].ty;
        }
        if (advv) {   /* avM.point("A") · dist · angle · fieldAt · roots · conj · exp … (advmath.c) */
            static const struct { const char *n; int na; const char *sig; int ty; } AQ[] = {
                {"point",2,"ps",TY_COMP},{"hasPoint",2,"ps",TY_BIT},{"pointCount",1,"p",TY_INT},{"dist",3,"pss",TY_FLOAT},{"angle",2,"ps",TY_FLOAT},
                {"fieldAt",3,"pnn",TY_COMP},{"fieldCount",3,"pnn",TY_INT},{"fieldZ",3,"pnn",TY_COMP},{"fieldWidth",1,"p",TY_INT},{"fieldHeight",1,"p",TY_INT},
                {"roots",1,"l",TY_LIST},{"conj",1,"c",TY_COMP},{"arg",1,"c",TY_FLOAT},{"exp",1,"c",TY_COMP},{"log",1,"c",TY_COMP},{"sqrt",1,"c",TY_COMP},{"polar",2,"nn",TY_COMP},{NULL}};
            int q = 0; while (AQ[q].n && strcmp(AQ[q].n, e->name)) q++;
            if (!AQ[q].n) { int gv = !strcmp(e->name, "hasVector") || !strcmp(e->name, "vectorCount") || !strcmp(e->name, "zoom") || !strcmp(e->name, "funcCount");
                E(e, "advMath 에 '%s' 값이 없습니다%s (값: %s · 명령: %s)", e->name, gv ? " — 그래프 시각화 값은 Graphite 로 옮겼습니다: Use Graphite call gph; 를 쓰고 gph.… 로" : "", ADV_VAL_LIST, specList(ADV_FUNCS, "avM.", 0)); }
            if (e->args.n != AQ[q].na) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->name, AQ[q].na, e->args.n);
            for (int i = 0; i < AQ[q].na; i++) {
                Node *a = e->args.v[i]; int t = ex(a, sc, ns); char k = AQ[q].sig[i];
                if (k == 'p' && !fit(a, t, TY_STRING)) E(a, "%s 의 첫 값은 복소평면 아이디 (문자열) 입니다 — avM.setCompCoord(\"p\"); 로 만든 이름 (받은 형식: %s)", e->name, tyTxt(t, a));
                if (k == 's' && !fit(a, t, TY_STRING)) E(a, "%s 의 %d번째 값은 점 이름 (문자열) 입니다 — 받은 형식: %s", e->name, i + 1, tyTxt(t, a));
                if (k == 'n' && !isNumA(a, t, 0)) E(a, "%s 의 %d번째 값은 숫자입니다 — 받은 형식: %s", e->name, i + 1, tyTxt(t, a));
                if (k == 'c' && t != TY_COMP && !isNumA(a, t, 0)) E(a, "%s 에는 복소수 (comp) 나 숫자를 넣습니다 — 받은 형식: %s", e->name, tyTxt(t, a));
                if (k == 'l' && t != TY_LIST && t != TY_MATRIX) E(a, "roots 에는 계수 리스트 (높은 차수부터) 를 넣습니다 — 예: avM.roots([1, 0, 1]) (받은 형식: %s)", tyTxt(t, a));
            }
            e->avmQ = 1; return e->ty = AQ[q].ty;
        }
        int wakv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), WAK_ID);
        if (wakv && (!strcmp(e->name, "getVunerable") || !strcmp(e->name, "getVulnerable"))) {   /* wak.getVunerable([x, y, z], "id") → int */
            if (!mod_uses_lib(M, OJE_ID)) E(e, "getVunerable 은 3D (obJector) 에서만 씁니다");
            if (e->args.n != 2) E(e, "'%s' 은(는) 값 2개 ([x, y, z], \"id\") 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            int p0 = ex(e->args.v[0], sc, ns), p1 = ex(e->args.v[1], sc, ns);
            if (p0 != TY_ANY && p0 != TY_MAT13 && p0 != TY_MATRIX) E(e->args.v[0], "%s 의 첫째 값은 격자 점 [x, y, z] 입니다 — 받은 형식: %s", e->name, tyTxt(p0, e->args.v[0]));
            if (!fit(e->args.v[1], p1, TY_STRING)) E(e->args.v[1], "%s 의 둘째 값은 id (문자열) 입니다 — 받은 형식: %s", e->name, tyTxt(p1, e->args.v[1]));
            e->wakQ = 1; return e->ty = TY_FLOAT;
        }
        int kefv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), KEF_ID);
        if (e->name && !strcmp(e->name, "vec.")) {   /* kef.vec.id.X → float */
            if (!kefv) E(e, "'%s.vec.….%s' 는 KefRame 라이브러리 값입니다", e->lib, e->args.v[1]->str);
            e->kefQ = 2; return e->ty = TY_FLOAT;
        }
        if (kefv && !strcmp(e->name, "event")) {   /* kef.event("id") → string: 쌓인 이벤트 (도착한 포인트 · 키프레임 id) 를 하나 꺼냄 · 없으면 "" */
            if (e->args.n != 1) E(e, "'event' 은(는) 값 1개 (\"오브젝트 id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            int p0 = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], p0, TY_STRING)) E(e->args.v[0], "event 의 값은 오브젝트 id (문자열) 입니다 — 받은 형식: %s", tyTxt(p0, e->args.v[0]));
            e->kefQ = 1; return e->ty = TY_STRING;
        }
        int sfv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), SFK_ID);
        if (sfv && (!strcmp(e->name, "density") || !strcmp(e->name, "total"))) {   /* sf.density("id", 자리) → float · sf.total("id") → float */
            int den = !strcmp(e->name, "density"), want = den ? 2 : 1;
            if (e->args.n != want) E(e, den ? "'density' 은(는) 값 2개 (\"id\", 자리) 가 필요합니다 (받은 값: %d개)" : "'total' 은(는) 값 1개 (\"id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            int p0 = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], p0, TY_STRING)) E(e->args.v[0], "%s 의 첫째 값은 기체 id (문자열) 입니다 — 받은 형식: %s", e->name, tyTxt(p0, e->args.v[0]));
            if (den) { int o3 = mod_uses_lib(M, OJE_ID), p1 = ex(e->args.v[1], sc, ns), w = o3 ? TY_MAT13 : TY_MAT12;
                if (p1 != TY_ANY && p1 != w && p1 != TY_MATRIX) E(e->args.v[1], "density 의 둘째 값은 자리 %s 입니다 — 받은 형식: %s", o3 ? "[x, y, z]" : "[x, y]", tyTxt(p1, e->args.v[1])); }
            e->sfQ = 1; return e->ty = TY_FLOAT;
        }
        int trv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), TRA_ID);
        if ((trv || (e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), FLW_ID))) && (!mod_uses_lib(M, OJE_ID) || !mod_uses_lib(M, BOX_ID))) E(e, "%s", trv ? TRA_NEED : FLW_NEED);   /* 값 (heightAt · count …) 도 */
        if (trv && !strcmp(e->name, "scatterCount")) {   /* tra.scatterCount("id", "종류") → 심은 수 */
            if (e->args.n != 2) E(e, "'scatterCount' 은(는) 값 2개 (\"id\", \"종류\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            for (int a = 0; a < 2; a++) { int pa = ex(e->args.v[a], sc, ns); if (!fit(e->args.v[a], pa, TY_STRING)) E(e->args.v[a], "scatterCount 의 값은 문자열 (지형 id · 종류) 입니다 — 받은 형식: %s", tyTxt(pa, e->args.v[a])); }
            e->traQ = 1; return e->ty = TY_INT;
        }
        if (e->name && !strncmp(e->name, "input.", 6) && e->args.n == 1 && e->args.v[0]->k == N_STR) {   /* can.input.id.text → string · done → bit */
            if (!e->lib || !mod_use(M, e->lib) || strcmp(mod_use(M, e->lib), CAN_ID)) E(e, "'%s.input.…' 은(는) Canvas 의 입력칸 값입니다 (Use Canvas call %s;)", e->lib ? e->lib : "?", e->lib ? e->lib : "can");
            needDis(e, "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            e->inQ = 1; return e->ty = !strcmp(e->name, "input.done") ? TY_BIT : TY_STRING;
        }
        if (e->name && !strncmp(e->name, "video.", 6) && e->args.n == 1 && e->args.v[0]->k == N_STR) {   /* can.video.id.time · length → int · done → bit */
            const char *vl = e->lib ? mod_use(M, e->lib) : NULL;
            if (!vl || (strcmp(vl, CAN_ID) && strcmp(vl, DIS_ID) && strcmp(vl, OJE_ID))) E(e, "'%s.video.…' 은(는) Canvas · DisPlayer · obJector 의 동영상 값입니다", e->lib ? e->lib : "?");
            if (!strcmp(vl, CAN_ID)) needDis(e, "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            e->inQ = 1; return e->ty = !strcmp(e->name, "video.done") ? TY_BIT : TY_INT;
        }
        if (e->name && !strncmp(e->name, "cave.", 5)) {   /* tra.cave.id.rooms → [[x, y, z], …] · roomSizes → [[rx, ry, rz], …] · roomCount → int */
            if (!trv) E(e, "'%s.cave.…' 은(는) Terra 의 것입니다 (Use Terra call %s;)", e->lib ? e->lib : "?", e->lib ? e->lib : "tra");
            e->traQ = 1; return e->ty = !strcmp(e->name, "cave.roomCount") ? TY_INT : TY_LIST;
        }
        if (e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), OJE_ID) && !strcmp(e->name, "isIKReached")) {   /* oje.isIKReached("id", "뼈") → bit (IK 가 목표에 닿음) */
            if (e->args.n != 2) E(e, "'isIKReached' 은(는) 값 2개 (\"id\", \"뼈\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            for (int q = 0; q < 2; q++) { int p = ex(e->args.v[q], sc, ns); if (!fit(e->args.v[q], p, TY_STRING)) E(e->args.v[q], "isIKReached 의 값은 문자열입니다 (\"id\", \"뼈\") — 받은 형식: %s", tyTxt(p, e->args.v[q])); }
            e->traQ = 1; return e->ty = TY_BIT;
        }
        if (trv && !strcmp(e->name, "caveAt")) {   /* tra.caveAt("동굴", [x, y, z]) → 1 = 동굴 (파낸 공기) 안 */
            if (e->args.n != 2) E(e, "'caveAt' 은(는) 값 2개 (\"동굴\", [x, y, z]) 가 필요합니다 (받은 값: %d개)", e->args.n);
            int p0 = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], p0, TY_STRING)) E(e->args.v[0], "caveAt 의 첫째 값은 동굴 id (문자열) 입니다 — 받은 형식: %s", tyTxt(p0, e->args.v[0]));
            int p1 = ex(e->args.v[1], sc, ns); if (p1 != TY_ANY && p1 != TY_MAT13 && p1 != TY_MATRIX) E(e->args.v[1], "caveAt 의 둘째 값은 자리 [x, y, z] 입니다 — 받은 형식: %s", tyTxt(p1, e->args.v[1]));
            e->traQ = 1; return e->ty = TY_INT;
        }
        if (trv && (!strcmp(e->name, "heightAt") || !strcmp(e->name, "slopeAt") || !strcmp(e->name, "waveAt"))) {   /* tra.heightAt("id", [x, z]) → 세계 y · slopeAt → 경사 (도) */
            if (e->args.n != 2) E(e, "'%s' 은(는) 값 2개 (\"id\", [x, z]) 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            int p0 = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], p0, TY_STRING)) E(e->args.v[0], "%s 의 첫째 값은 지형 id (문자열) 입니다 — 받은 형식: %s", e->name, tyTxt(p0, e->args.v[0]));
            int p1 = ex(e->args.v[1], sc, ns); if (p1 != TY_ANY && p1 != TY_MAT12 && p1 != TY_MATRIX) E(e->args.v[1], "%s 의 둘째 값은 자리 [x, z] 입니다 — 받은 형식: %s", e->name, tyTxt(p1, e->args.v[1]));
            e->traQ = 1; return e->ty = TY_FLOAT;
        }
        int flv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), FLW_ID);
        if ((flv || trv) && !strcmp(e->name, "isColSoaked")) {   /* tra. · fl.isColSoaked("id") → bit (jook 몸이 그 물에 닿아 있음) */
            if (e->args.n != 1) E(e, "'isColSoaked' 은(는) 값 1개 (jook 몸의 \"id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            int p0 = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], p0, TY_STRING)) E(e->args.v[0], "isColSoaked 의 값은 jook 몸의 id (문자열) 입니다 — 받은 형식: %s", tyTxt(p0, e->args.v[0]));
            if (flv) e->flQ = 1; else e->traQ = 1; return e->ty = TY_BIT;
        }
        if (flv && (!strcmp(e->name, "count") || !strcmp(e->name, "mode"))) {   /* fl.count("id") → int (액체 입자 수) · fl.mode("id") → string (지금 쓰는 방식) */
            if (e->args.n != 1) E(e, "'%s' 은(는) 값 1개 (\"id\") 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            int p0 = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], p0, TY_STRING)) E(e->args.v[0], "%s 의 값은 액체 id (문자열) 입니다 — 받은 형식: %s", e->name, tyTxt(p0, e->args.v[0]));
            e->flQ = 1; return e->ty = !strcmp(e->name, "mode") ? TY_STRING : TY_INT;
        }
        int zq = !strcmp(e->name, "peerOn") || !strcmp(e->name, "peerMsgs") || !strcmp(e->name, "clients") || !strcmp(e->name, "ping") || !strcmp(e->name, "stats") || !strcmp(e->name, "conns") || !strcmp(e->name, "bans") || !strcmp(e->name, "idOf");
        if (zq && zer) {   /* zer.peerOn("p") · zer.peerMsgs("p") · 서버 데이터 zer.clients · ping("srv"[, 연결번호]) · stats · conns */
            int ping = !strcmp(e->name, "ping");
            if (ping && e->args.n != 1 && e->args.n != 2) E(e, "'ping' 은(는) 값 1개 (평균) 나 2개 (\"이름\", 연결번호) 가 필요합니다 (받은 값: %d개)", e->args.n);
            int idq = !strcmp(e->name, "idOf");
            if (idq && e->args.n != 2) E(e, "'idOf' 은(는) 값 2개 (\"서버 이름\", 연결번호) 가 필요합니다 (받은 값: %d개)", e->args.n);
            if (!ping && !idq && e->args.n != 1) E(e, "'%s' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            int pt = ex(e->args.v[0], sc, ns);
            if (!fit(e->args.v[0], pt, TY_STRING)) E(e->args.v[0], "%s 에는 연결 이름(문자열)을 넣습니다 (예: \"p\") — 받은 형식: %s", e->name, tyTxt(pt, e->args.v[0]));
            if (e->args.n == 2) { int p2 = ex(e->args.v[1], sc, ns); if (!fit(e->args.v[1], p2, TY_INT)) E(e->args.v[1], "%s 의 둘째 값은 연결번호 (int · receive 로 받은 m[2]) 입니다 — 받은 형식: %s", e->name, tyTxt(p2, e->args.v[1])); }
            e->peerQ = 1; return e->ty = !strcmp(e->name, "peerOn") ? TY_BIT : idq ? TY_STRING : (!strcmp(e->name, "stats") || !strcmp(e->name, "conns") || !strcmp(e->name, "bans")) ? TY_COMPOUND : TY_INT;
        }
        if (zer && (!strcmp(e->name, "getHeader") || !strcmp(e->name, "getCookie"))) {   /* zer.getHeader(m[4][3], "이름") · zer.getCookie(m[4][3], "이름") → string */
            if (e->args.n != 2) E(e, "'%s' 은(는) 값 2개 (머리 글자 m[4][3], \"이름\") 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            for (int i = 0; i < 2; i++) { int t = ex(e->args.v[i], sc, ns); if (!fit(e->args.v[i], t, TY_STRING)) E(e->args.v[i], "%s 의 %s 값은 문자열입니다 — 받은 형식: %s", e->name, i ? "둘째" : "첫째", tyTxt(t, e->args.v[i])); }
            e->peerQ = 1; return e->ty = TY_STRING;
        }
        if (jaw && !strcmp(e->name, "share")) {   /* jaw.share(바이트 수) → 공유 버퍼 data */
            if (e->args.n != 1) E(e, "'share' 은(는) 값 1개 (바이트 수) 가 필요합니다 (받은 값: %d개)", e->args.n);
            idxInt(e->args.v[0], ex(e->args.v[0], sc, ns), "share", 0);
            if (e->args.v[0]->k == N_NUM && !(e->args.v[0]->num >= 1 && e->args.v[0]->num <= 1073741824)) E(e->args.v[0], "share 의 크기는 1 ~ 1073741824 바이트 (1GB) 입니다");
            e->isStrf = 1; return e->ty = TY_DATA;
        }
        if (jaw && (!strcmp(e->name, "isTmed") || !strcmp(e->name, "TmCn"))) {   /* 전송 받기: jaw.isTmed("id") → bit (새로 온 것이 있음) · jaw.TmCn("id"[, 형식]) → 그 형식 (빼면 string · 가장 최근 내용 · 읽음으로 표시) */
            if (e->name[0] == 'T' && e->args.n == 2) {
                int t = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], t, TY_STRING)) E(e->args.v[0], "TmCn 의 첫 값은 문자열 (전송 id) 입니다 — 받은 형식: %s", tyTxt(t, e->args.v[0]));
                int d[2] = {0, 0}; int w = tyLitTy(e->args.v[1], d, "TmCn");
                if (w == TY_MATRIX) { e->dims[0] = d[0]; e->dims[1] = d[1]; e->hasDims = 1; }
                e->isStrf = 1; return e->ty = w;
            }
            if (e->args.n != 1) E(e, "'%s' 은(는) 값 1개 (\"전송 id\") 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
            { int t = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], t, TY_STRING)) E(e->args.v[0], "%s 의 값은 문자열 (전송 id) 입니다 — 받은 형식: %s", e->name, tyTxt(t, e->args.v[0])); }
            e->isStrf = 1; return e->ty = e->name[0] == 'i' ? TY_BIT : TY_STRING;
        }
        if (jaw && !strcmp(e->name, "runState")) {   /* jaw.runState("id" · "id.오브젝트") → int */
            if (e->args.n != 1) E(e, "'runState' 은(는) 값 1개 (\"id\" · 오브젝트 코드는 \"id.오브젝트 id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
            { int t = ex(e->args.v[0], sc, ns); if (!fit(e->args.v[0], t, TY_STRING)) E(e->args.v[0], "runState 의 값은 문자열입니다 — 받은 형식: %s", tyTxt(t, e->args.v[0])); }
            if (e->args.v[0]->k == N_STR && e->args.v[0]->str) { char id[160]; snprintf(id, sizeof id, "%s", e->args.v[0]->str); { char *d = strchr(id, '.'); if (d) { *d = 0; if (!usesDis(M)) E(e->args.v[0], "\"run.오브젝트\" 꼴은 오브젝트 코드의 run 을 고릅니다 — 이 파일에 Use DisPlayer (또는 obJector) 가 있어야 합니다"); } } int ok = 0;
                for (int i = 0; i < P.ntasks && !ok; i++) { Module *tm = P.tasks[i]; for (int j = 0; j < tm->ast.n && !ok; j++) if (tm->ast.v[j]->k == N_RUN && !strcmp(rt_run_id(tm->ast.v[j], tm), id)) ok = 1; }
                if (!ok) E(e->args.v[0], "\"%s\" 라는 id 의 run 이 없습니다 — run call 이름 { } 으로 이름을 붙이거나 jaw.runId() 로 자동 id 를 보십시오", id); }
            e->isStrf = 1; return e->ty = TY_INT;
        }
        const char *sig; int sr; int sn = strf_n(e->name, &sig, &sr);
        if (sn >= 0 && jaw) {
            if (e->args.n == 1 && !strcmp(e->name, "textJWST")) sn = 1;   /* 들여 쓸 칸 수는 빼도 됨 */
            if (e->args.n != sn) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->name, sn, e->args.n);
            for (int i = 0; i < e->args.n; i++) {
                Node *a = e->args.v[i]; int t = ex(a, sc, ns);
                if (sig[i] == 's') { if (!fit(a, t, TY_STRING)) E(a, "'%s' 의 %d번째 값은 문자열이어야 합니다 (받은 형식: %s)", e->name, i + 1, tyTxt(t, a)); }
                else if (sig[i] == 'l') { if (!isL(t)) E(a, "'%s' 의 %d번째 값은 리스트나 compound 여야 합니다 (받은 형식: %s)", e->name, i + 1, tyTxt(t, a)); }
                else if (sig[i] == 'a') { char w0[96]; snprintf(w0, sizeof w0, "'%s'", e->name); noFn(a, t, w0); }
                else if (!isNumA(a, t, 0)) E(a, "'%s' 의 %d번째 값은 숫자(번호)여야 합니다 (받은 형식: %s)", e->name, i + 1, tyTxt(t, a));
            }
            if (!strcmp(e->name, "splitStr") && !e->splitOK) E(e, "splitStr 은 리스트 변수에 바로 넣을 때만 씁니다 (예: var list call a = splitStr(s, \",\"); 또는 a = splitStr(s, \",\");)");
            e->isStrf = 1; return e->ty = sr;
        }
        if (!e->lib && !uf && (!strcmp(e->name, "taylor") || !strcmp(e->name, "tagn") || !strcmp(e->name, "tagnVal"))) {   /* taylor(f(x), x = c, n) · tagn(f(x), x = c) 접선 · tagnVal(f(x)[, x = c]) 접선 기울기 (0.11.1 · advmath.c) */
            int isT = e->name[1] == 'a' && e->name[2] == 'y', isV = !strcmp(e->name, "tagnVal");
            const char *use = isT ? "taylor(f(x), x = 0, 5)" : isV ? "tagnVal(f(x)) · tagnVal(f(x), x = 1)" : "tagn(f(x), x = 1)";
            int lo = isT ? 3 : isV ? 1 : 2, hi = isT ? 3 : 2;
            if (e->args.n < lo || e->args.n > hi) E(e, "'%s' 은(는) %s 처럼 씁니다 (받은 값: %d개)", e->name, use, e->args.n);
            for (int i = 0; i < e->args.n; i++) if (e->args.v[i]->argKey && i != 1) E(e->args.v[i], "'%s=' 은(는) %s 의 둘째 값에만 씁니다 — %s", e->args.v[i]->argKey, e->name, use);
            if (e->args.n > 1 && (!e->args.v[1]->argKey || strcmp(e->args.v[1]->argKey, "x"))) E(e->args.v[1], "%s 의 둘째 값은 x = 점 입니다 — %s (받은 것: %s)", e->name, use, e->args.v[1]->argKey ? e->args.v[1]->argKey : "이름 없음");
            int needX = !(isV && e->args.n == 2);   /* 값 = 지금 x 에서 (tagnVal(f, x = c) 는 그 점의 기울기라 x 가 없어도 됨) */
            if (needX && !look(jb_in("x"), sc, ns)) E(e, "%s 의 값은 지금 x 에서 계산합니다 — x 가 있는 곳 (axisY= · var dynFunc call p(float x) = %s(…) · 매개변수 x · var float call x) 에서 씁니다 (식으로 보려면 avM.formula(%s(…))%s)", e->name, e->name, e->name, isV ? " · 한 점의 기울기는 tagnVal(f(x), x = 1)" : "");
            int t = exX(e->args.v[0], sc, ns); if (!isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "%s 에는 x 로 계산하는 숫자 식을 넣습니다 (받은 형식: %s)", e->name, tyTxt(t, e->args.v[0]));
            if (e->args.n > 1) { int ta = ex(e->args.v[1], sc, ns); if (!isNumA(e->args.v[1], ta, 0)) E(e->args.v[1], "%s 의 점 (x = c) 은 숫자입니다 (받은 형식: %s)", e->name, tyTxt(ta, e->args.v[1])); }
            if (isT) { int tn = ex(e->args.v[2], sc, ns); if (tn != TY_INT && tn != TY_ANY && tn != TY_BIT) E(e->args.v[2], "taylor 의 셋째 값은 차수 (int · 0 ~ 20) 입니다 (받은 형식: %s)", tyTxt(tn, e->args.v[2])); }
            e->symQ = isT ? 4 : isV ? 5 : 6; return e->ty = TY_FLOAT;
        }
        if (!e->lib && !uf && (!strcmp(e->name, "ode") || !strcmp(e->name, "odeSystem"))) {   /* ode(f(t, y), t = t0, t1, y = y0) → y(t1) · odeSystem([식…], 이름 = 처음값 …, t = t0, t1, 칸) → [[t, y1, …], …] (0.11.1 · advmath.c) */
            if (e->name[3] == 0) {
                const char *use = "ode(-0.5 * y, t = 0, 4, y = 10)";
                if (e->args.n != 4) E(e, "ode 는 %s 처럼 씁니다 — 기울기 식 (t · y 로) · t = 시작 · 끝 · y = 처음 값 (받은 값: %d개)", use, e->args.n);
                for (int i = 0; i < 4; i++) { const char *k = e->args.v[i]->argKey, *want = i == 1 ? "t" : i == 3 ? "y" : NULL;
                    if ((want && (!k || strcmp(k, want))) || (!want && k)) E(e->args.v[i], "ode 의 %d번째 값은 %s 입니다 — %s", i + 1, i == 0 ? "기울기 식 dy/dt" : i == 1 ? "t = 시작 시간" : i == 2 ? "끝 시간" : "y = 처음 값", use); }
                const char *nm[2] = {"t", "y"};
                int t = exVars(e->args.v[0], nm, 2, sc, ns); if (!isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "ode 의 기울기 식은 t · y 로 계산하는 숫자 식입니다 (받은 형식: %s)", tyTxt(t, e->args.v[0]));
                for (int i = 1; i < 4; i++) { int ta = ex(e->args.v[i], sc, ns); if (!isNumA(e->args.v[i], ta, 0)) E(e->args.v[i], "ode 의 시간 · 처음 값은 숫자입니다 (받은 형식: %s)", tyTxt(ta, e->args.v[i])); }
                e->symQ = 7; return e->ty = TY_FLOAT;
            }
            const char *use = "odeSystem([w, -9.8 * sinRad(th)], th = 0.5, w = 0, t = 0, 10, 200)";
            Node *L = e->args.n ? e->args.v[0] : NULL;
            if (!L || L->k != N_MAT || L->argKey || L->nrows != 1 || L->empty) E(L ? L : e, "odeSystem 의 첫 값은 기울기 식들의 리스트입니다 — %s (변수마다 d변수/dt 를 같은 차례로)", use);
            int n = L->args.n;
            if (n > 32) E(L, "odeSystem 의 변수는 32 개까지입니다");
            if (e->args.n != n + 4) E(e, "odeSystem 은 식 %d 개에 변수 %d 개 (이름 = 처음 값) · t = 시작 · 끝 · 칸 수 가 필요합니다 — %s (받은 값: %d개)", n, n, use, e->args.n);
            const char *nm[33]; nm[0] = "t";
            for (int i = 0; i < n; i++) {
                Node *a = e->args.v[1 + i]; const char *k = a->argKey;
                if (!k || !strcmp(k, "t")) E(a, "odeSystem 의 %d번째 값은 변수 = 처음 값 입니다 (식 %d 개에 같은 차례로) — %s", i + 2, n, use);
                for (int j = 1; j <= i; j++) if (!strcmp(nm[j], k)) E(a, "odeSystem 의 변수 '%s' 이(가) 두 번 나옵니다", k);
                nm[1 + i] = k;
                int ta = ex(a, sc, ns); if (!isNumA(a, ta, 0)) E(a, "'%s' 의 처음 값은 숫자입니다 (받은 형식: %s)", k, tyTxt(ta, a));
            }
            Node *t0 = e->args.v[1 + n];
            if (!t0->argKey || strcmp(t0->argKey, "t")) E(t0, "odeSystem 의 변수 다음은 t = 시작 시간 입니다 — %s", use);
            for (int i = n + 1; i < n + 4; i++) { Node *a = e->args.v[i]; if (i > n + 1 && a->argKey) E(a, "'%s=' 은(는) 여기 쓰지 않습니다 — t = 시작 · 끝 · 칸 수", a->argKey); int ta = ex(a, sc, ns); if (!isNumA(a, ta, 0)) E(a, "odeSystem 의 시간 · 칸 수는 숫자입니다 (받은 형식: %s)", tyTxt(ta, a)); }
            for (int i = 0; i < n; i++) { Node *x = L->args.v[i]; int t = exVars(x, nm, n + 1, sc, ns); if (!isNumA(x, t, 0)) E(x, "odeSystem 의 %d번째 기울기 식은 숫자 식입니다 (받은 형식: %s)", i + 1, tyTxt(t, x)); }
            L->ty = TY_LIST; L->asList = 1;
            e->symQ = 8; return e->ty = TY_LIST;
        }
        if (!e->lib && !uf && !strcmp(e->name, "area")) {   /* area(f(x), x = a, b) · area(f(x), g(x), x = a, b) · area(f(x), g(x)) 넓이 (0.11.1 · advmath.c) */
            const char *use = "area(sinRad(x), x = 0, 2 * pi()) · area(x * x, x + 2, x = -1, 2) · area(x * x, x + 2)";
            int n = e->args.n, ki = n == 3 ? 1 : n == 4 ? 2 : -1;
            if (n < 2 || n > 4) E(e, "area 는 %s 처럼 씁니다 (받은 값: %d개)", use, n);
            for (int i = 0; i < n; i++) if (e->args.v[i]->argKey && i != ki) E(e->args.v[i], "'%s=' 은(는) 구간의 아래 끝에만 씁니다 — %s", e->args.v[i]->argKey, use);
            if (ki >= 0 && (!e->args.v[ki]->argKey || strcmp(e->args.v[ki]->argKey, "x"))) E(e->args.v[ki], "area 의 %d번째 값은 x = 아래 끝 입니다 — %s (받은 것: %s)", ki + 1, use, e->args.v[ki]->argKey ? e->args.v[ki]->argKey : "이름 없음");
            int nf = n == 3 ? 1 : 2;
            for (int i = 0; i < nf; i++) { int t = exX(e->args.v[i], sc, ns); if (!isNumA(e->args.v[i], t, 0)) E(e->args.v[i], "area 에는 x 로 계산하는 숫자 식을 넣습니다 (받은 형식: %s)", tyTxt(t, e->args.v[i])); }
            for (int i = nf; i < n; i++) {
                Node *a = e->args.v[i];
                int isInf = (a->k == N_ID && !strcmp(a->name, "inf")) || (a->k == N_UN && a->op == '-' && a->a->k == N_ID && !strcmp(a->a->name, "inf"));
                if (isInf && !look(jb_in("inf"), sc, ns)) continue;
                int ta = ex(a, sc, ns); if (!isNumA(a, ta, 0)) E(a, "area 의 구간 끝은 숫자 · inf · -inf 입니다 (받은 형식: %s)", tyTxt(ta, a));
            }
            e->symQ = 10; return e->ty = TY_FLOAT;
        }
        if (!e->lib && !uf && (!strcmp(e->name, "sum") || !strcmp(e->name, "prod"))) {   /* sum(f, n = a, b) · prod(f, n = a, b) (b 에 inf · 복소수 항도 · 0.11.1) */
            char use[96]; snprintf(use, sizeof use, "%s(1 / n ** 2, n = 1, 10) · %s(…, n = 1, inf)", e->name, e->name);
            if (e->args.n != 3) E(e, "%s 은(는) 식 · 번호 = 처음 · 끝 을 넣습니다 — %s (받은 값: %d개)", e->name, use, e->args.n);
            for (int i = 0; i < 3; i++) if (!!e->args.v[i]->argKey != (i == 1)) E(e->args.v[i], "%s 의 %d번째 값은 %s 입니다 — %s", e->name, i + 1, i == 0 ? "식" : i == 1 ? "번호 = 처음" : "끝 (이름 없이)", use);
            for (int i = 1; i < 3; i++) { Node *a = e->args.v[i]; if (i == 2 && isInfN(a) && a->k == N_ID && !look(jb_in("inf"), sc, ns)) continue; int ta = ex(a, sc, ns); if (!isNumA(a, ta, 0)) E(a, "%s 의 처음 · 끝은 정수입니다 (끝에는 inf 도 · 받은 형식: %s)", e->name, tyTxt(ta, a)); }
            const char *nm[1] = {e->args.v[1]->argKey}; int t = exVars(e->args.v[0], nm, 1, sc, ns);
            if (t != TY_COMP && !isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "%s 에는 숫자 (또는 복소수) 식을 넣습니다 (받은 형식: %s)", e->name, tyTxt(t, e->args.v[0]));
            promoteF(e->args.v[0]); e->symQ = e->name[0] == 's' ? 16 : 17; return e->ty = t == TY_COMP ? TY_COMP : TY_FLOAT;
        }
        if (!e->lib && !uf && !strcmp(e->name, "grad")) {   /* grad(f, x, y, …) → [∂f/∂x, ∂f/∂y, …] (0.11.1) */
            if (e->args.n < 2 || e->args.n > 9) E(e, "grad 는 식과 변수들을 넣습니다 — grad(x * x * y, x, y) (받은 값: %d개)", e->args.n);
            for (int i = 0; i < e->args.n; i++) { Node *a = e->args.v[i]; if (a->argKey) E(a, "'%s=' 은(는) grad 에서 쓰지 않습니다 — grad(x * x * y, x, y)", a->argKey); int t = ex(a, sc, ns);
                if (i && (a->k != N_ID || (t != TY_FLOAT && t != TY_QUATRO))) E(a, "grad 의 %d번째 값은 미분할 변수 이름 (float · double · quatro) 입니다 (받은 형식: %s)", i + 1, tyTxt(t, a));
                if (!i && !isNumA(a, t, 0)) E(a, "grad 에는 숫자 식을 넣습니다 (받은 형식: %s)", tyTxt(t, a)); }
            e->symQ = 14; return e->ty = TY_LIST;
        }
        if (!e->lib && !uf && !strcmp(e->name, "itg")) {   /* itg(f(x), x = a, b) 정적분 (0.11.1 · advmath.c) */
            const char *use = "itg(x * x, x = 0, 3)";
            if (e->args.n >= 2 && e->args.v[1]->argKey && !strcmp(e->args.v[1]->argKey, "z")) {   /* 복소 경로 적분 itg(f(z), z = 경로) → comp */
                const char *pu = "itg(f(z), z = 0, 1 + 1i) (직선) · z = [점, …] (꺾은선) · z = circle(중심, 반지름) · z = arc(중심, 반지름, 시작각, 끝각)";
                if (e->args.v[0]->argKey) E(e->args.v[0], "'%s=' 은(는) itg 의 둘째 값에만 씁니다 — %s", e->args.v[0]->argKey, pu);
                if (e->args.n == 4 && e->args.v[2]->argKey) {   /* 아무 곡선 z = g(t), t = t0, t1 */
                    int t = exZ(e->args.v[0], sc, ns); if (t != TY_COMP && !isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "경로 적분에는 z (복소수) 로 계산하는 식을 넣습니다 (받은 형식: %s)", tyTxt(t, e->args.v[0]));
                    chkCurve(&e->args, 1, sc, ns, "itg");
                    e->symQ = 13; return e->ty = TY_COMP;
                }
                if (e->args.n > 3) E(e, "경로 적분은 %s · z = g(t), t = t0, t1 (아무 곡선) 꼴입니다 (받은 값: %d개)", pu, e->args.n);
                if (e->args.n == 3 && e->args.v[2]->argKey) E(e->args.v[2], "곡선은 z = g(%s), %s = 시작, 끝 (구간 끝 값까지 4개) · 직선은 itg(f(z), z = 0, 1 + 1i) (셋째 값에 이름 없이)", e->args.v[2]->argKey, e->args.v[2]->argKey);
                int t = exZ(e->args.v[0], sc, ns); if (t != TY_COMP && !isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "경로 적분에는 z (복소수) 로 계산하는 식을 넣습니다 (받은 형식: %s)", tyTxt(t, e->args.v[0]));
                chkZPath(e, sc, ns, pu);
                e->symQ = 13; return e->ty = TY_COMP;
            }
            int multi = e->args.n == 5 || e->args.n == 7 || (e->args.n == 3 && e->args.v[1]->argKey && strcmp(e->args.v[1]->argKey, "x"));
            if (multi) {   /* 다중 적분 itg(f, x = a, b, y = c, d[, z = …]) · 다른 이름의 변수 하나 itg(f, y = a, b) */
                const char *mu = "itg(x * y, x = 0, 1, y = 0, x) (바깥 변수부터 · 안쪽 끝에는 바깥 변수를 써도 됨)"; const char *nm[3]; int nd = (e->args.n - 1) / 2;
                for (int i = 0; i < e->args.n; i++) { Node *a = e->args.v[i]; int want = i & 1; if (!!a->argKey != want) E(a, "다중 적분의 %d번째 값은 %s 입니다 — %s", i + 1, i == 0 ? "식" : want ? "변수 = 아래 끝" : "위 끝 (이름 없이)", mu); }
                for (int k = 0; k < nd; k++) {
                    nm[k] = e->args.v[1 + 2 * k]->argKey; for (int j = 0; j < k; j++) if (!strcmp(nm[j], nm[k])) E(e->args.v[1 + 2 * k], "변수 '%s' 이(가) 두 번 나옵니다 — %s", nm[k], mu);
                    for (int i = 1 + 2 * k; i <= 2 + 2 * k; i++) { Node *a = e->args.v[i]; if (isInfN(a) && !look(jb_in("inf"), sc, ns)) continue; int ta = exVars(a, nm, k, sc, ns); if (!isNumA(a, ta, 0)) E(a, "itg 의 구간 끝은 숫자 · inf · -inf 입니다 (받은 형식: %s)", tyTxt(ta, a)); }
                }
                int t = exVars(e->args.v[0], nm, nd, sc, ns); if (!isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "다중 적분에는 숫자 식을 넣습니다 (받은 형식: %s)", tyTxt(t, e->args.v[0]));
                promoteF(e->args.v[0]); e->symQ = 15; return e->ty = TY_FLOAT;
            }
            if (e->args.n <= 2) {   /* 부정적분 itg(f(x)) · 아래 끝만 itg(f(x), x = a) = ∫[a, x] — 값은 지금 x 에서 (dfc 처럼) */
                if (e->args.v[0]->argKey) E(e->args.v[0], "'%s=' 은(는) itg 의 둘째 값에만 씁니다 — itg(f(x)) · itg(f(x), x = 0)", e->args.v[0]->argKey);
                if (e->args.n == 2 && (!e->args.v[1]->argKey || strcmp(e->args.v[1]->argKey, "x"))) E(e->args.v[1], "itg 의 둘째 값은 x = 아래 끝 입니다 — itg(f(x), x = 0) (받은 것: %s)", e->args.v[1]->argKey ? e->args.v[1]->argKey : "이름 없음");
                if (!look(jb_in("x"), sc, ns)) E(e, "itg(f(x)) 의 값은 부정적분 F 를 지금 x 에서 계산합니다 — x 가 있는 곳 (var dynFunc call F(float x) = itg(…) · axisY= · 매개변수 x · var float call x) 에서 씁니다 (식으로 보려면 avM.formula(itg(…)) · 정적분은 %s)", use);
                int t = exX(e->args.v[0], sc, ns); if (!isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "itg 에는 x 로 계산하는 숫자 식을 넣습니다 (받은 형식: %s)", tyTxt(t, e->args.v[0]));
                if (e->args.n == 2) { Node *a = e->args.v[1]; int isInf = (a->k == N_ID && !strcmp(a->name, "inf")) || (a->k == N_UN && a->op == '-' && a->a->k == N_ID && !strcmp(a->a->name, "inf")); if (isInf && !look(jb_in("inf"), sc, ns)) E(a, "itg(f(x), x = a) 의 아래 끝은 숫자입니다 (inf 는 정적분 itg(f(x), x = a, b) 에서)"); int ta = ex(a, sc, ns); if (!isNumA(a, ta, 0)) E(a, "itg 의 아래 끝은 숫자입니다 (받은 형식: %s)", tyTxt(ta, a)); }
                e->symQ = e->args.n == 1 ? 11 : 12; return e->ty = TY_FLOAT;
            }
            if (e->args.n > 3) E(e, "itg 는 %s 처럼 식 · x = 아래 끝 · 위 끝 을 넣습니다 (받은 값: %d개)", use, e->args.n);
            for (int i = 0; i < 3; i++) if (e->args.v[i]->argKey && i != 1) E(e->args.v[i], "'%s=' 은(는) itg 의 둘째 값에만 씁니다 — %s", e->args.v[i]->argKey, use);
            if (!e->args.v[1]->argKey || strcmp(e->args.v[1]->argKey, "x")) E(e->args.v[1], "itg 의 둘째 값은 x = 아래 끝 입니다 — %s (받은 것: %s)", use, e->args.v[1]->argKey ? e->args.v[1]->argKey : "이름 없음");
            int t = exX(e->args.v[0], sc, ns); if (!isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "itg 에는 x 로 계산하는 숫자 식을 넣습니다 (받은 형식: %s)", tyTxt(t, e->args.v[0]));
            for (int i = 1; i < 3; i++) {
                Node *a = e->args.v[i];
                int isInf = (a->k == N_ID && !strcmp(a->name, "inf")) || (a->k == N_UN && a->op == '-' && a->a->k == N_ID && !strcmp(a->a->name, "inf"));
                if (isInf && !look(jb_in("inf"), sc, ns)) continue;
                int ta = ex(a, sc, ns); if (!isNumA(a, ta, 0)) E(a, "itg 의 구간 끝은 숫자 · inf · -inf 입니다 (받은 형식: %s)", tyTxt(ta, a));
            }
            e->symQ = 9; return e->ty = TY_FLOAT;
        }
        if (!e->lib && !uf && (!strcmp(e->name, "minimize") || !strcmp(e->name, "maximize") || !strcmp(e->name, "critPoints"))) {   /* minimize(f(x), x = 시작값) · minimize(f(x), x = a, b) → 그 x · critPoints(f(x), x = a, b) → [[x, f, 종류], …] (0.11.1) */
            int cr = e->name[0] == 'c'; char use[128]; if (cr) snprintf(use, sizeof use, "critPoints(f(x), x = -3, 3)"); else snprintf(use, sizeof use, "%s(f(x), x = 1) · %s(f(x), x = 0, 4)", e->name, e->name);
            int nk = 0; for (int i = 0; i < e->args.n; i++) nk += e->args.v[i]->argKey != NULL;
            if (nk > 1) E(e, "%s 은(는) 아직 변수 하나만 받습니다 — %s", e->name, use);
            if (e->args.n < 2 + cr || e->args.n > 3) E(e, "%s 은(는) 식과 변수의 %s 을(를) 넣습니다 — %s (받은 값: %d개)", e->name, cr ? "구간" : "시작값 (또는 구간)", use, e->args.n);
            for (int i = 0; i < e->args.n; i++) if (!!e->args.v[i]->argKey != (i == 1)) E(e->args.v[i], "%s 의 %d번째 값은 %s 입니다 — %s", e->name, i + 1, i == 0 ? "식 (이름 없이)" : i == 1 ? "변수 = 값" : "구간의 끝 (이름 없이)", use);
            for (int i = 1; i < e->args.n; i++) { Node *a = e->args.v[i]; if (isInfN(a) && !look(jb_in("inf"), sc, ns)) E(a, "%s 의 구간에는 inf 를 쓰지 않습니다 — 시작값 하나로 내려가거나 (x = 1) 넓은 구간을 넣습니다", e->name);
                int ta = ex(a, sc, ns); if (!isNumA(a, ta, 0)) E(a, "%s 의 시작값 · 구간은 숫자입니다 (받은 형식: %s)", e->name, tyTxt(ta, a)); }
            const char *nm[1] = {e->args.v[1]->argKey}; int t = exVars(e->args.v[0], nm, 1, sc, ns);
            if (!isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "%s 에는 %s 로 계산하는 숫자 식을 넣습니다 (받은 형식: %s)", e->name, nm[0], tyTxt(t, e->args.v[0]));
            promoteF(e->args.v[0]); e->symQ = cr ? 20 : e->name[1] == 'i' ? 18 : 19; return e->ty = cr ? TY_LIST : TY_FLOAT;
        }
        if (!e->lib && !uf && !strcmp(e->name, "solve")) {   /* solve(f(x), x = 시작값) · solve(f(x), x = a, b) → f(x) = 0 인 x (0.11.1 · advmath.c) */
            if (e->args.n < 2 || e->args.n > 3) E(e, "solve 는 식과 x 의 시작값 (또는 구간) 을 넣습니다 — solve(f(x), x = 1) · solve(f(x), x = 0, 2) (받은 값: %d개)", e->args.n);
            for (int i = 0; i < e->args.n; i++) if (e->args.v[i]->argKey && i != 1) E(e->args.v[i], "'%s=' 은(는) solve 의 둘째 값에만 씁니다 — solve(f(x), x = 1) · solve(f(x), x = 0, 2)", e->args.v[i]->argKey);
            if (!e->args.v[1]->argKey || strcmp(e->args.v[1]->argKey, "x")) E(e->args.v[1], "solve 의 둘째 값은 x = 시작값 입니다 — solve(f(x), x = 1) (받은 것: %s)", e->args.v[1]->argKey ? e->args.v[1]->argKey : "이름 없음");
            int t = exX(e->args.v[0], sc, ns); if (!isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "solve 에는 x 로 계산하는 숫자 식을 넣습니다 (f(x) = 0 인 x 를 찾음 · 받은 형식: %s)", tyTxt(t, e->args.v[0]));
            for (int i = 1; i < e->args.n; i++) { int ta = ex(e->args.v[i], sc, ns); if (!isNumA(e->args.v[i], ta, 0)) E(e->args.v[i], "solve 의 시작값 · 구간은 숫자입니다 (받은 형식: %s)", tyTxt(ta, e->args.v[i])); }
            e->symQ = 3; return e->ty = TY_FLOAT;
        }
        if (!e->lib && !uf && (!strcmp(e->name, "dfc") || !strcmp(e->name, "lim"))) {   /* dfc(식, 차수?) · lim(식, x = c, c2?) → float (0.11.1 · advmath.c) */
            int isD = e->name[0] == 'd';
            for (int i = 0; i < e->args.n; i++) if (e->args.v[i]->argKey && !(!isD && i == 1)) E(e->args.v[i], "'%s=' 은(는) %s", e->args.v[i]->argKey, isD ? "dfc 에서 쓰지 않습니다 — dfc(f(x)) · dfc(f(x), 2)" : "lim 의 둘째 값에만 씁니다 — lim(f(x), x = 0) · lim(f(x), x = inf, -inf)");
            if (isD) {
                if (e->args.n >= 2 && e->args.n <= 3 && e->args.v[1]->k == N_ID) {   /* 편미분 dfc(f, y[, 차수]) — 둘째 값이 float 변수 이름 */
                    int tv = ex(e->args.v[1], sc, ns);
                    if (tv == TY_FLOAT || tv == TY_QUATRO) {
                        int t = ex(e->args.v[0], sc, ns); if (!isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "dfc 에는 숫자 식을 넣습니다 (받은 형식: %s)", tyTxt(t, e->args.v[0]));
                        if (e->args.n > 2) { int t2 = ex(e->args.v[2], sc, ns); if (t2 != TY_INT && t2 != TY_ANY) E(e->args.v[2], "dfc(f, %s, 차수) 의 차수는 int (1 ~ 10) 입니다 (받은 형식: %s)", e->args.v[1]->name, tyTxt(t2, e->args.v[2])); }
                        e->symQ = 1; e->symV = 1; return e->ty = TY_FLOAT;
                    }
                }
                if (e->args.n < 1 || e->args.n > 2) E(e, "dfc 는 식 하나 (와 차수) 를 넣습니다 — dfc(f(x)) · dfc(f(x, a), 2) · 편미분 dfc(f(x, y), y) (받은 값: %d개)", e->args.n);
                Info *xi = look(jb_in("x"), sc, ns);
                if (!xi) E(e, "dfc 는 x 에 대해 미분한 값을 지금 x 에서 계산합니다 — x 가 있는 곳 (gph.setFuncDisplayed 의 axisY= · var dynFunc call d(float x) = dfc(…) · 매개변수 x · var float call x) 에서 씁니다 (식으로 보려면 avM.formula(dfc(…)))");
                int t = ex(e->args.v[0], sc, ns); if (!isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "dfc 에는 x 로 계산하는 숫자 식을 넣습니다 (받은 형식: %s)", tyTxt(t, e->args.v[0]));
                if (e->args.n > 1) { int t2 = ex(e->args.v[1], sc, ns); if (t2 != TY_INT && t2 != TY_ANY) E(e->args.v[1], "dfc 의 둘째 값은 차수 (int · 1 ~ 10) 입니다 (받은 형식: %s)", tyTxt(t2, e->args.v[1])); }
                e->symQ = 1; return e->ty = TY_FLOAT;
            }
            if (e->args.n < 2 || e->args.n > 3) E(e, "lim 은 식과 x 가 다가갈 곳을 넣습니다 — lim(f(x), x = 0) · lim(f(x), x = inf) · lim(f(x), x = inf, -inf) (받은 값: %d개)", e->args.n);
            if (!e->args.v[1]->argKey || strcmp(e->args.v[1]->argKey, "x")) E(e->args.v[1], "lim 의 둘째 값은 x = 다가갈 곳 입니다 — lim(f(x), x = 0) (받은 것: %s)", e->args.v[1]->argKey ? e->args.v[1]->argKey : "이름 없음");
            int t = exX(e->args.v[0], sc, ns); if (!isNumA(e->args.v[0], t, 0)) E(e->args.v[0], "lim 에는 x 로 계산하는 숫자 식을 넣습니다 (받은 형식: %s)", tyTxt(t, e->args.v[0]));
            for (int i = 1; i < e->args.n; i++) {
                Node *a = e->args.v[i];
                int isInf = (a->k == N_ID && !strcmp(a->name, "inf")) || (a->k == N_UN && a->op == '-' && a->a->k == N_ID && !strcmp(a->a->name, "inf"));
                if (isInf && !look(jb_in("inf"), sc, ns)) continue;   /* inf · -inf = 끝없이 */
                int ta = ex(a, sc, ns); if (!isNumA(a, ta, 0)) E(a, "lim 의 다가갈 곳은 숫자 · inf · -inf 입니다 (받은 형식: %s)", tyTxt(ta, a));
            }
            e->symQ = 2; return e->ty = TY_FLOAT;
        }
        { int mf = !strcmp(e->name, "revMatrix") ? 1 : !strcmp(e->name, "determinant") ? 2 : !strcmp(e->name, "eigenValues") ? 3 : !strcmp(e->name, "eigenVector") ? 4 : !strcmp(e->name, "isSymmetric") ? 5 : !strcmp(e->name, "compEigenValues") ? 6 : !strcmp(e->name, "compEigenVector") ? 7 : !strcmp(e->name, "luOf") ? 8 : !strcmp(e->name, "qrOf") ? 9 : !strcmp(e->name, "svdOf") ? 10 : !strcmp(e->name, "rank") ? 11 : !strcmp(e->name, "cond") ? 12 : !strcmp(e->name, "pinv") ? 13 : 0;   /* 역행렬 · 행렬식 · 고윳값 · 고유벡터 · 대칭인지 (0.11.1) */
          if (mf && (!e->lib || (mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), "jawbreaker"))) && !(!e->lib && uf)) {
            if (e->args.n != (mf == 7 ? 2 : 1)) E(e, mf == 7 ? "'%s' 은(는) 행렬과 번호를 넣습니다 — compEigenVector(m, k) (k = compEigenValues(m) 의 번호 · 1 부터 · 받은 값: %d개)" : "'%s' 은(는) 행렬 하나를 넣습니다 (받은 값: %d개)", e->name, e->args.n);
            if (mf == 7) { int tk = ex(e->args.v[1], sc, ns); if (!isNumA(e->args.v[1], tk, 0)) E(e->args.v[1], "compEigenVector 의 두 번째 값은 번호 (1 부터) 입니다 — 받은 형식: %s", tyTxt(tk, e->args.v[1])); }
            Node *a = e->args.v[0]; int t = ex(a, sc, ns);
            if (t != TY_MATRIX) E(a, "'%s' 에는 행렬을 넣습니다 (받은 형식: %s)", e->name, tyTxt(t, a));
            int r = mdim(a, 0), c = mdim(a, 1);
            if (r && c && r != c && mf <= 8) E(a, "'%s' 은(는) 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", e->name, r, c);
            if (mf == 9 && r && c && r < c) E(a, "qrOf 는 행이 열보다 적지 않은 행렬만 됩니다 (받은 값: matrix[%d, %d] — 넓은 행렬은 svdOf)", r, c);
            e->matF = mf;
            if (mf >= 8 && mf <= 10) return e->ty = TY_COMPOUND;   /* [["L", 행렬], …] — d["L"] 로 꺼냄 */
            if (mf == 11) return e->ty = TY_INT;
            if (mf == 12) return e->ty = TY_FLOAT;
            if (mf == 13) { e->dims[0] = c; e->dims[1] = r; e->hasDims = 1; return e->ty = TY_MATRIX; }
            if (mf == 2) return e->ty = TY_FLOAT;
            if (mf == 5) return e->ty = TY_BIT;
            if (mf == 6 || mf == 7) return e->ty = TY_LIST;   /* comp 리스트 */
            if (mf == 3) { e->dims[0] = 1; e->dims[1] = r ? r : c; e->hasDims = 1; return e->ty = TY_MATRIX; }
            e->dims[0] = r ? r : c; e->dims[1] = c ? c : r; e->hasDims = 1; return e->ty = TY_MATRIX;
          } }
        if (mn >= 0 && (!e->lib || (mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), "jawbreaker"))) && !(!e->lib && uf)) {
            if (e->args.n != mn) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->name, mn, e->args.n);
            int anyF = 0, t0 = TY_INT, anyQ = 0;
            int t1 = e->args.n == 1 ? ex(e->args.v[0], sc, ns) : 0;   /* 한 번만 검사 (겹친 식에서 두 배씩 늘지 않게) */
            if (!strcmp(e->name, "abs") && t1 == TY_COMP) { e->cpx = 1; return e->ty = TY_FLOAT; }   /* abs(z) = 복소수의 크기 */
            if (e->args.n == 1) {   /* sin(z) … — 복소수를 받는 함수 (0.11.1) */
                static const char *CF[] = {"sin","cos","tan","sinRad","cosRad","tanRad","sinh","cosh","tanh","ln","sqrt",NULL}; int cf = 0; for (int i = 0; CF[i]; i++) if (!strcmp(CF[i], e->name)) cf = 1;
                if (t1 == TY_COMP) { if (cf) { e->cpx = 1; return e->ty = TY_COMP; } E(e->args.v[0], "'%s' 은(는) 복소수를 받지 않습니다 — 복소수를 받는 것: sin · cos · tan · sinRad · cosRad · tanRad · sinh · cosh · tanh · ln · sqrt · abs", e->name); }
            }
            for (int i = 0; i < e->args.n; i++) {
                Node *a = e->args.v[i]; int t = e->args.n == 1 ? t1 : ex(a, sc, ns);
                if (t == TY_QUATRO) { anyQ = 1; anyF = 1; if (!i) t0 = TY_FLOAT; continue; }
                if (!isNumA(a, t, 0)) E(a, "'%s' 에는 숫자만 넣을 수 있습니다 (받은 형식: %s)", e->name, tyTxt(t, a));
                if (t == TY_ANY) t = TY_FLOAT;
                if (t == TY_FLOAT) anyF = 1;
                if (!i) t0 = t;
            }
            e->isMath = 1;
            const char *r = math_r(e->name);
            if (anyQ && qMathOk(e->name)) {   /* quatro 가 들어가면 256 비트로 (floor · ceil · round 는 int) */
                e->qd = 1; for (int i = 0; i < e->args.n; i++) qPromote(e->args.v[i]);
                return e->ty = !strcmp(r, "int") ? TY_INT : TY_QUATRO;
            }
            if (!strcmp(r, "same")) return e->ty = t0 == TY_FLOAT ? TY_FLOAT : TY_INT;
            if (!strcmp(r, "num")) return e->ty = anyF ? TY_FLOAT : TY_INT;
            return e->ty = !strcmp(r, "int") ? TY_INT : TY_FLOAT;
        }
        if (uf) {
            if (!ufd->retTy) E(e, "함수 '%s' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 'func 형식 %s(...)' 로 만들고 returnVal(값); 으로 돌려주세요", e->name, e->name);
            fnArgs(e, ufd, sc, ns);
            e->target = M_USER; e->tmod = uf; e->tdef = ufd;
            if (ufd->retTy == TY_MATRIX) { e->dims[0] = ufd->retDims[0]; e->dims[1] = ufd->retDims[1]; e->hasDims = 1; }
            return e->ty = ufd->retTy;
        }
        if (e->lib && !mod_use(M, e->lib)) {   /* 오브젝트의 메서드 — 값을 돌려주는 것: hero.getHp() */
            Node *d = NULL; Module *o = methodFn(e, &d); if (!o) methErr(e);
            if (!d->retTy) E(e, "메서드 '%s' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 'func 형식 %s(...)' 로 만들고 returnVal(값); 으로 돌려줍니다", e->name, e->name);
            fnArgs(e, d, sc, ns);
            e->target = M_METH; e->tmod = o; e->tdef = d;
            if (d->retTy == TY_MATRIX) { e->dims[0] = d->retDims[0]; e->dims[1] = d->retDims[1]; e->hasDims = 1; }
            return e->ty = d->retTy;
        }
        if (e->lib && ext_find(mod_use(M, e->lib))) {   /* 라이브러리 명령어: "returns" 가 있으면 값을 돌려줌 */
            const JdhLib *xl = ext_find(mod_use(M, e->lib)); const JdhCmd *xc = NULL;
            for (int q = 0; q < xl->ncmds; q++) if (!strcmp(xl->cmds[q].name, e->name)) xc = &xl->cmds[q];
            if (xc && !xc->rt && xc->py) E(e, "'%s.%s(...)' 은(는) 파이썬에서 -> None 이라 값을 돌려주지 않습니다 (식 안에서 쓰려면 돌려주는 형식을 적거나 지웁니다)", e->lib, e->name);
            if (xc && !xc->rt) E(e, "'%s.%s(...)' 은(는) 값을 돌려주지 않는 명령어라 식 안에서 쓸 수 없습니다 (돌려주려면 선언에 \"returns\" 를 적습니다)", e->lib, e->name);
            call(e, sc, ns, NULL, 0);
            return e->ty = ext_ty(xc->rt);
        }
        E(e, "'%s' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 (식 안에서는 수학 함수와 'func 형식 이름(...)' 로 만든 함수만 쓸 수 있음)", e->name);
        return 0;
    }
    case N_UN: {
        int t = ex(e->a, sc, ns);
        if (t == TY_ANY || e->a->anyInt) e->anyInt = 1;
        if (t == TY_ANY) { e->a->chk = TY_FLOAT; t = TY_FLOAT; }
        const char *o = e->op == '!' ? "!" : e->op == '^' ? "^" : "-";
        if (isL(t)) E(e, "리스트에는 '%s' 를 쓸 수 없습니다", o);
        if (t == TY_STRING) E(e, "문자열에는 '%s' 를 쓸 수 없습니다", o);
        if (e->op == '^') {   /* ^m = 전치 */
            if (t != TY_MATRIX) E(e, "'^' 는 행렬의 전치입니다 (^m) — 거듭제곱은 ** (받은 형식: %s)", tyTxt(t, e->a));
            e->dims[0] = mdim(e->a, 1); e->dims[1] = mdim(e->a, 0); e->hasDims = 1; return e->ty = TY_MATRIX;
        }
        if (t == TY_COMP) { if (e->op != '-') E(e, "복소수에는 '%s' 를 쓸 수 없습니다 (-z 만 됨)", o); return e->ty = TY_COMP; }   /* -z */
        if (t == TY_QUATRO) { if (e->op != '-') E(e, "quatro 에는 '%s' 를 쓸 수 없습니다 (-q 만 됨)", o); e->qd = 1; return e->ty = TY_QUATRO; }   /* -q */
        if (t == TY_MATRIX && e->op == '-') { e->dims[0] = mdim(e->a, 0); e->dims[1] = mdim(e->a, 1); e->hasDims = 1; return e->ty = TY_MATRIX; }   /* -m */
        if (t == TY_MATRIX) E(e, "행렬에는 '%s' 를 쓸 수 없습니다", o);
        if (t == TY_DATA) E(e, "data 에는 '%s' 를 쓸 수 없습니다 — 다른 형식의 변수에 옮겨서 쓰세요 (문자열과 + 로 이어 붙이면 16진수)", o);
        return e->ty = e->op == '!' ? TY_BIT : (t == TY_FLOAT ? TY_FLOAT : TY_INT);
    }
    case N_BIN: {
        int a = ex(e->a, sc, ns), b = ex(e->b, sc, ns);
        if (e->tagCall) {   /* 이름++ · 이름-- : 수만 */
            if (a != TY_INT && a != TY_FLOAT && a != TY_ANY) E(e, "'%c%c' 는 int · float 에만 쓸 수 있습니다", e->op, e->op);
            if (a == TY_ANY && e->op == '+') { e->op = '-'; e->b->num = -1; snprintf(e->b->raw, sizeof e->b->raw, "-1"); }   /* 리스트 항목: 글자에 이어 붙지 않게 뺄셈으로 */
        }
        int op = e->op;
        const char *os = op == 'l' ? "<=" : op == 'g' ? ">=" : op == 'e' ? "==" : op == 'n' ? "!=" : op == '&' ? "&&" : op == '|' ? "||" : NULL;
        char ob[3] = {(char)op, 0, 0}; if (!os) os = ob;
        if (a == TY_DATA || b == TY_DATA) {   /* data 는 계산하지 않음 — 문자열과 + 로 이으면 16진수 글자 */
            if (op == '+' && (a == TY_STRING || b == TY_STRING)) return e->ty = TY_STRING;
            E(e, "data 에는 '%s' 를 쓸 수 없습니다 — 다른 형식의 변수에 옮겨서 쓰세요 (문자열과 + 로 이어 붙이면 16진수)", os);
        }
        if (isRec(a) || isRec(b) || isFn(a) || isFn(b)) {   /* 타입 · 함수 값: == · != (같은 형식끼리) 와 문자열 + 만 */
            if (op == '+' && (a == TY_STRING || b == TY_STRING)) return e->ty = TY_STRING;
            if ((op == 'e' || op == 'n') && (a == b || a == TY_ANY || b == TY_ANY)) return e->ty = TY_BIT;
            if (op == 'e' || op == 'n') E(e, "%s 와 %s 는 비교할 수 없습니다 (같은 형식끼리만)", ty_name(a), ty_name(b));
            E(e, "%s 에는 '%s' 를 쓸 수 없습니다 (== · != 와 문자열과 + 로 이어 붙이기만 됨)", ty_name(isRec(a) || isFn(a) ? a : b), os);
        }
        if (a == TY_COMP || b == TY_COMP) {   /* 복소수 (0.11.1): + - * / ** · == != · 숫자와 섞으면 허수부 0 */
            if (op == '+' && (a == TY_STRING || b == TY_STRING)) return e->ty = TY_STRING;
            int o = a == TY_COMP ? b : a; Node *on = a == TY_COMP ? e->b : e->a;
            if (o == TY_ANY) { on->chk = TY_FLOAT; o = TY_FLOAT; }
            if (o == TY_INT) promoteF(on);   /* z + x / 2 — 복소수와 섞이는 정수 계산도 소수로 */
            if (o != TY_COMP && o != TY_INT && o != TY_FLOAT && o != TY_BIT && o != TY_QUATRO) E(e, "복소수와 %s 는 '%s' 로 계산할 수 없습니다 (복소수 · 숫자끼리만)", tyTxt(o, on), os);
            if (op == 'e' || op == 'n') return e->ty = TY_BIT;
            if (op == '+' || op == '-' || op == '*' || op == '/' || op == 'P') return e->ty = TY_COMP;
            E(e, "복소수에는 '%s' 를 쓸 수 없습니다 (+ - * / ** == != 만 · 크기 비교는 abs(z) 로)", os);
        }
        if (a == TY_QUATRO || b == TY_QUATRO) {   /* quatro (0.11.1): + - * / % ** · 비교 — 숫자와 섞으면 그 숫자도 256 비트로 */
            if (op == '+' && (a == TY_STRING || b == TY_STRING)) return e->ty = TY_STRING;
            int o = a == TY_QUATRO ? b : a; Node *on = a == TY_QUATRO ? e->b : e->a;
            if (o == TY_ANY) { on->chk = TY_FLOAT; o = TY_FLOAT; }
            if (o == TY_MATRIX) return matBinCk(e, a == TY_QUATRO ? TY_FLOAT : a, b == TY_QUATRO ? TY_FLOAT : b, op, os);   /* 행렬 * quatro · 행렬 / quatro (setQuatroMode 면 256 비트) */
            if (o != TY_QUATRO && o != TY_INT && o != TY_FLOAT && o != TY_BIT) E(e, "quatro 와 %s 는 '%s' 로 계산할 수 없습니다 (quatro · 숫자끼리만)", tyTxt(o, on), os);
            if (op == '&' || op == '|') E(e, "quatro 에는 '%s' 를 쓸 수 없습니다 (비교한 결과 bit 끼리만)", os);
            qPromote(e->a); qPromote(e->b); e->qd = 1;
            if (op == 'e' || op == 'n' || op == '<' || op == '>' || op == 'l' || op == 'g') return e->ty = TY_BIT;
            if (op == '+' || op == '-' || op == '*' || op == '/' || op == '%' || op == 'P') return e->ty = TY_QUATRO;
            E(e, "quatro 에는 '%s' 를 쓸 수 없습니다 (+ - * / %% ** · 비교만)", os);
        }
        if ((isL(a) || isL(b)) && !(op == '+' && (a == TY_STRING || b == TY_STRING)) && !((op == 'e' || op == 'n') && (a == TY_ANY || b == TY_ANY)))
            E(e, "리스트에는 '%s' 를 쓸 수 없습니다 (항목 list[번호] 는 계산할 수 있고, 문자열과 + 로 이어 붙일 수는 있음)", os);
        if (a == TY_ANY || b == TY_ANY) {
            if (op == '+') {
                if (a == TY_STRING || b == TY_STRING) return e->ty = TY_STRING;
                if (a == TY_MATRIX || b == TY_MATRIX) E(e, "리스트 · compound 항목과 행렬은 바로 더할 수 없습니다 — 항목을 먼저 행렬 변수에 받습니다 (예: var matrix[0, 0] call t = c[1];)");
                return e->ty = TY_ANY;
            }
            if (op == 'e' || op == 'n') return e->ty = TY_BIT;
            int w = op == '%' ? TY_INT : TY_FLOAT;
            if ((a == TY_ANY || a == TY_INT || a == TY_BIT) && (b == TY_ANY || b == TY_INT || b == TY_BIT)) e->anyInt = 1;
            if (a == TY_ANY) { e->a->chk = w; a = w; }
            if (b == TY_ANY) { e->b->chk = w; b = w; }
        }
        if ((a == TY_MATRIX || b == TY_MATRIX) && !(op == '+' && (a == TY_STRING || b == TY_STRING))) return matBinCk(e, a, b, op, os);
        if (op == '@') E(e, "'@*' 는 행렬끼리 성분을 곱합니다 (숫자끼리는 *)");
        if (op == '\\') E(e, "'\\' 는 연립방정식 A \\ b 입니다 — A · b 가 행렬일 때 (A x = b 의 x · 숫자끼리는 /)");
        if (op == 'P') {   /* 숫자 ** 숫자 = 거듭제곱 (pow 와 같음) */
            if (a == TY_STRING || b == TY_STRING) E(e, "문자열에는 '**' 를 쓸 수 없습니다");
            return e->ty = TY_FLOAT;
        }
#define INTISH(x, t) ((t) != TY_FLOAT || (x)->anyInt)
        if (op == '+') {
            if (a == TY_STRING || b == TY_STRING) return e->ty = TY_STRING;
            if (INTISH(e->a, a) && INTISH(e->b, b)) e->anyInt = 1;
            return e->ty = (a == TY_FLOAT || b == TY_FLOAT) ? TY_FLOAT : TY_INT;
        }
        if (op == '-' || op == '*' || op == '/') {
            if (a == TY_STRING || b == TY_STRING) E(e, "문자열에는 '%s' 를 쓸 수 없습니다 (문자열 연결은 + 만 가능)", os);
            if (INTISH(e->a, a) && INTISH(e->b, b)) e->anyInt = 1;
            return e->ty = (a == TY_FLOAT || b == TY_FLOAT) ? TY_FLOAT : TY_INT;
        }
        if (op == '%') {
            if (a == TY_STRING || b == TY_STRING) E(e, "문자열에는 '%%' 를 쓸 수 없습니다");
            if (INTISH(e->a, a) && INTISH(e->b, b)) e->anyInt = 1;
            return e->ty = (a == TY_FLOAT || b == TY_FLOAT) ? TY_FLOAT : TY_INT;
        }
        if (op == 'e' || op == 'n') {
            if ((a == TY_STRING) != (b == TY_STRING)) E(e, "문자열과 숫자는 비교할 수 없습니다 (%s %s %s)", ty_name(a), os, ty_name(b));
            return e->ty = TY_BIT;
        }
        if (a == TY_STRING || b == TY_STRING) E(e, "문자열에는 '%s' 를 쓸 수 없습니다", os);
        return e->ty = TY_BIT;
    }
    }
    return 0;
}

/* goTo 가 닿을 수 있는 블록들: 지금 블록 → 바깥 블록 (run · func 몸통까지) */
typedef struct { NodeList *v[256]; int n; } LS;
