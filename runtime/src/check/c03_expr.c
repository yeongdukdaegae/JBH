/* check/c03_expr.c — 식 검사 (ex)
 * check.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
static int ex(Node *e, InfoMap **sc, int ns) {
    switch (e->k) {
        case N_FNREF: return e->ty; /* 다시 검사할 때 */
        case N_LAMBDA: lambdaCheck(e, sc, ns); return e->ty;
        case N_NUM:
            if (!e->isFloat && e->num > 2147483647) E(e, "int 범위(최대 2147483647)를 넘는 숫자입니다");
            return e->ty = e->isFloat ? TY_FLOAT : TY_INT;
        case N_STR:
            if (e->tyLit && !e->tyOk)
                E(e,
                  "형식 '%s' 은(는) 값 자리에 쓸 수 없습니다 — jaw.transmittToOther(\"id\", 값, 형식) · jaw.TmCn(\"id\", 형식) 의 마지막 값에만 씁니다",
                  e->str);
            return e->ty = TY_STRING;
        case N_BOOL: return e->ty = TY_BIT;
        case N_DPART: { /* data.이름.getPart(시작, 끝) → data (0 부터 · 끝은 빠짐) */
            dataVar(e, sc, ns);
            if (e->str) { /* data.이름.f64(번호) · i32 · u8 · size — 몇 번째 값 (바이트 = 번호 × 크기) */
                int sz = !strcmp(e->str, "size");
                if (e->args.n != (sz ? 0 : 1))
                    E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->str, sz ? 0 : 1, e->args.n);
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
                Node *fd;
                Module *fm = fnByName(e->name, &fd);
                if (fm) return fnRefNode(e, fm, fd); /* 함수 이름 = 함수 값 */
                if (mod_use(M, e->name))
                    E(e, "'%s' 은(는) 라이브러리 별칭입니다 — '%s.명령어' 형태로 쓰세요", e->name, e->name);
                undecl(e->line, e->name);
                E(e, "변수 '%s' 이(가) 선언되지 않았습니다 (var 형식 call %s; 으로 먼저 만드세요)", e->name, e->name);
            }
            e->info = i;
            if (i->hasDims) {
                e->dims[0] = i->dims[0];
                e->dims[1] = i->dims[1];
                e->hasDims = 1;
            }
            return e->ty = i->ty;
        }
        case N_MAT: {
            /* [[x, y], …] 안의 [[…]] = 행렬 목록 (리스트) */
            if (!e->asList && !e->empty && e->nrows == 1)
                for (int q = 0; q < e->args.n; q++)
                    if (e->args.v[q]->k == N_MAT && !e->args.v[q]->empty) {
                        e->asList = 1;
                        e->comp = 1;
                        break;
                    }
            if (!e->asList && !e->empty && wantComp(e, sc, ns)) {
                e->asList = 1;
                e->comp = 1;
            } /* 글자 · 목록이 섞인 [ ] 는 어디서나 compound ("x" + ["a", 1] …) */
            if (e->asList) {
                if (e->nrows != 1) E(e, "리스트는 [a, b, c] 처럼 한 줄로 씁니다 ('|' 는 쓸 수 없음)");
                for (int q = 0; q < e->args.n; q++) {
                    Node *x = e->args.v[q];
                    if (e->comp) compMark(x, sc, ns);
                    itemOk(x, ex(x, sc, ns), e->comp);
                }
                return e->ty = e->comp ? TY_COMPOUND : TY_LIST;
            }
            if (e->empty) E(e, "빈 행렬은 쓸 수 없습니다");
            if (e->nrows == 1) { /* 숫자가 아닌 항목이 하나라도 있으면 compound */
                int *tt = jb_alloc(sizeof(int) * (size_t)(e->args.n + 1)), other = 0, any = 0;
                for (int q = 0; q < e->args.n; q++) {
                    tt[q] = ex(e->args.v[q], sc, ns);
                    if (tt[q] == TY_ANY) any = 1;
                    else if (!isNum(tt[q])) other = 1;
                }
                if (other) {
                    e->asList = 1;
                    e->comp = 1;
                    for (int q = 0; q < e->args.n; q++) itemOk(e->args.v[q], tt[q], 1);
                    free(tt);
                    return e->ty = TY_COMPOUND;
                }
                if (!any) e->dynMat = 0;
                if (!e->dynMat)
                    for (int q = 0; q < e->args.n; q++) isNumA(e->args.v[q], tt[q], 0);
                free(tt);
            } else
                for (int q = 0; q < e->args.n; q++) {
                    Node *x = e->args.v[q];
                    int t = ex(x, sc, ns);
                    if (!isNumA(x, t, 0)) E(x, "행렬에는 숫자(float)만 넣을 수 있습니다 (받은 형식: %s)", tyTxt(t, x));
                }
            e->dims[0] = e->nrows;
            e->dims[1] = e->rowLen[0];
            e->hasDims = 1;
            return e->ty = TY_MATRIX;
        }
        case N_IDX: {
            int t = ex(e->a, sc, ns);
            if (t == TY_ANY && e->c) {
                idxCheck(e, sc, ns, NULL);
                e->anyBase = 1;
                return e->ty = TY_FLOAT;
            }
            if (isL(t) || t == TY_ANY) {
                if (e->c) E(e, "리스트 항목은 [번호] 하나로 씁니다 (예: list[2])");
                if (t == TY_ANY) e->anyBase = 1;
                int it = ex(e->b, sc, ns);
                if (it == TY_STRING && (t == TY_COMPOUND || t == TY_ANY)) {
                    e->strKey = 1;
                    return e->ty = TY_ANY;
                } /* c["이름"] — [이름, 값] 짝 */
                if (it == TY_STRING) E(e->b, "이름으로 꺼내기 (\"이름\") 는 compound 에만 씁니다 — list 는 [번호]");
                if (it == TY_ANY) e->b->chk = TY_INT;
                else if (it == TY_FLOAT && e->b->anyInt) toInt(e->b);
                else if (it != TY_INT && it != TY_BIT)
                    E(e->b, "리스트 번호는 int 여야 합니다 (받은 형식: %s)", tyTxt(it, e->b));
                return e->ty = TY_ANY;
            }
            if (t != TY_MATRIX) E(e, "[행, 열] 은 행렬에만 쓸 수 있습니다 (받은 형식: %s)", ty_name(t));
            if (!e->c) E(e, "행렬 성분은 [행, 열] 두 번호로 씁니다 (예: m[1, 2])");
            idxCheck(e, sc, ns, e->a->hasDims ? e->a->dims : NULL);
            return e->ty = TY_FLOAT;
        }
        case N_OBJPROP:
            /* 귀속된 파일에 같은 이름의 변수가 있으면 그 변수 */
            if (e->key >= K_ANIM && e->id && animVar(e)) return ex(e, sc, ns);
            if (e->colLib) {
                const char *al = mod_use(M, e->colLib);
                if (!al) aliasErr(e->colLib, e);
                if (e->key == K_ANIFR) {
                    if (strcmp(al, MAG_ID))
                        E(e, "'%s.obj.….%s' 는 Magellan 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop,
                          e->colLib, al);
                } else if (e->key == K_WSQ || e->key == K_WSB || e->key == K_WPC || e->key == K_WDF) {
                    if (strcmp(al, WAK_ID))
                        E(e, "'%s.obj.….%s' 는 wakppuBall 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop,
                          e->colLib, al);
                } else if ((e->key >= K_ROTX && e->key <= K_ROTZ) || e->key == K_COLPZ) {
                    if (strcmp(al, BOX_ID))
                        E(e, "'%s.obj.….%s' 는 jook 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop,
                          e->colLib, al);
                } else if (strcmp(al, COL_ID) && strcmp(al, BOX_ID))
                    E(e, "'%s.obj.….%s' 는 colliders · jook 라이브러리 값입니다 ('%s' 은(는) %s)", e->colLib, e->prop,
                      e->colLib, al);
            }
            if (!e->id && !M->bound)
                E(e,
                  "obj.%s 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 obj.id.%s)",
                  e->prop, e->prop);
            if (STR_KEY(e->key)) return e->ty = TY_STRING;
            if (e->key == K_ISTRIG || e->key == K_ISCOL || e->key == K_WSQ || e->key == K_WSB || e->key == K_WDF ||
                e->key == K_ANIMEND)
                return e->ty = TY_BIT;
            if (e->key == K_ANIFR || e->key == K_WPC) return e->ty = TY_INT;
            /* obJector 의 3D 모델 · 돌아간 각도 (읽기 전용) */
            if (e->key == K_ZPOS || e->key == K_ZSCALE || e->key == K_ZVEL || (e->key >= K_ANGLE && e->key <= K_ROTZ) ||
                (e->key >= K_COLPX && e->key <= K_COLPZ))
                return e->ty = TY_FLOAT; /* collidedPointX/Y/Z = 접점 (가운데 기준) */
            e->dims[0] = 1;
            e->dims[1] = 2;
            e->hasDims = 1;
            return e->ty = TY_MATRIX;
        case N_OBJKEEP:
            if (!objCtx && !M->bound)
                E(e,
                  "obj.%s 은(는) dis.setObjPos / setObjScale / setObject / col.setVelocity 의 값 안이나, dis.BelongObj 로 오브젝트에 귀속된 파일에서만 쓸 수 있습니다",
                  e->name);
            return e->ty = TY_FLOAT;
        case N_OBJVAR: {
            int nv;
            Info **vm = objVarsOf(e->id, &nv);
            Info *i = NULL;
            for (int q = 0; q < nv; q++)
                if (vm[q]->name == e->name) i = vm[q];
            if (!i) {
                if (vm) {
                    char b[1024] = "";
                    for (int q = 0; q < nv; q++) {
                        if (q) strncat(b, ", ", sizeof b - strlen(b) - 1);
                        strncat(b, vm[q]->name, sizeof b - strlen(b) - 1);
                    }
                    E(e, "오브젝트 '%s' 에 귀속된 파일에 변수 '%s' 이(가) 없습니다 (있는 변수: %s)", e->id, e->name,
                      nv ? b : "없음");
                }
                /* 귀속 선언이 없는 id (dis.cloneObj 로 만든 것 · 실행 중 귀속) — 귀속된 파일들의 같은 이름 변수 (형식이
             * 하나일 때) */
                Info *pv = parentVarOf(e->name);
                if (pv && !pv->clash) {
                    e->info = pv;
                    if (pv->hasDims) {
                        e->dims[0] = pv->dims[0];
                        e->dims[1] = pv->dims[1];
                        e->hasDims = 1;
                    }
                    return e->ty = pv->ty;
                }
                if (pv)
                    E(e,
                      "귀속된 파일들에서 변수 '%s' 의 형식이 서로 달라 오브젝트 '%s' 의 것을 정할 수 없습니다 — 그 오브젝트에 귀속 선언 (dis.BelongObj(\"%s\")) 이 있는 파일을 씁니다",
                      e->name, e->id, e->id);
                E(e,
                  "'%s' 은(는) 오브젝트 속성이 아닙니다 (Position, Scale, Velocity, Color, Text, Xpos, Ypos, Xscale, Yscale, Xvel, "
                  "Yvel, IsTrigged, TriggedId) — 귀속된 파일의 변수라면 dis.BelongObj 로 '%s' 에 파일을 귀속시키세요",
                  e->name, e->id);
            }
            e->info = i;
            if (i->hasDims) {
                e->dims[0] = i->dims[0];
                e->dims[1] = i->dims[1];
                e->hasDims = 1;
            }
            return e->ty = i->ty;
        }
        case N_CANOBJ: {
            const char *al = mod_use(M, e->lib);
            if (!al) aliasErr(e->lib, e);
            if (e->btn >= 'A' && e->btn <= 'Z') P.rmb = 1;
            if (e->btn == 't') { /* jook.obj.id.isTouched */
                if (strcmp(al, BOX_ID))
                    E(e, "'%s.obj.….isTouched' 는 jook 라이브러리 값입니다 ('%s' 은(는) %s)", e->lib, e->lib, al);
                if (jbExpBlocked(al, "isTouched"))
                    E(e,
                      "'%s.obj.….isTouched' 은(는) 시범적 기능입니다 — 설정 「중요 설정」 에서 「시범적 기능」 을 켜고 저장 및 재시작하거나, 이 줄을 지우십시오",
                      e->lib);
                if (!mod_uses_lib(M, OJE_ID))
                    E(e, "jook 은 obJector 의 3D 충돌이라 이 파일에 'Use obJector call 별칭;' 도 필요합니다");
                if (!e->id && !M->bound)
                    E(e,
                      "%s.obj.isTouched 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.isTouched)",
                      e->lib, e->lib);
                return e->ty = TY_BIT;
            }
            if (strcmp(al, CAN_ID))
                E(e, "'%s.obj.….isMouseTouched' 는 Canvas 라이브러리 값입니다 ('%s' 은(는) %s)", e->lib, e->lib, al);
            needDis(
                e,
                "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            if (!e->id && !M->bound)
                E(e,
                  "%s.obj.isMouseTouched 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.isMouseTouched)",
                  e->lib, e->lib);
            return e->ty = TY_BIT;
        }
        case N_MEMBER: {
            if (!mod_use(M, e->lib)) { /* 변수.필드 — 그 변수가 Type 으로 만든 값이면 */
                Info *vi = look(e->lib, sc, ns);
                if (vi && isRec(vi->ty)) {
                    Node *b = node_new(N_ID, e->line, e->file);
                    b->name = e->lib;
                    e->k = N_FIELD;
                    e->a = b;
                    e->lib = NULL;
                    return ex(e, sc, ns);
                }
                if (vi && !isL(vi->ty) && !dbg_has_id(e->lib))
                    E(e, "'%s.%s' — '.필드' 는 Type 으로 만든 값에만 씁니다 ('%s' 은(는) %s)", e->lib, e->name, e->lib,
                      tyTxt(vi->ty, NULL));
            }
            Info *li = listOf(e->lib, sc, ns);
            if (li) {
                if (strcmp(e->name, "length"))
                    E(e, "리스트 '%s' 에서 읽을 수 있는 값은 %s.length (항목 개수) 와 %s.find(값) 입니다", e->lib,
                      e->lib, e->lib);
                e->lnode = lnode(e->lib, li, e->line);
                return e->ty = TY_INT;
            }
            const char *al = mod_use(M, e->lib);
            if (al && e->name && jbExpBlocked(al, e->name))
                E(e,
                  "'%s.%s' 은(는) 시범적 기능입니다 — 설정 「중요 설정」 에서 「시범적 기능」 을 켜고 저장 및 재시작하거나, 이 줄을 지우십시오",
                  e->lib, e->name);
            if (!al &&
                dbg_has_id(
                    e->lib)) { /* jaw.deBug(…) save as ("id") 의 값: id.bugOn · bugMsg · bugLine · bugFile · running */
                static const char *DV[] = {"bugOn", "bugMsg", "bugLine", "bugFile", "running"};
                int k = -1;
                for (int q = 0; q < 5; q++)
                    if (!strcmp(e->name, DV[q])) k = q;
                if (k < 0)
                    E(e, "디버그 '%s' 의 값은 %s.bugOn · bugMsg · bugLine · bugFile · running 입니다 (받은 이름: %s)",
                      e->lib, e->lib, e->name);
                e->target = M_JAW;
                e->key = 100 + k;
                return e->ty = k == 1 || k == 3 ? TY_STRING : k == 2 ? TY_INT : TY_BIT;
            }
            /* hero.heal = 오브젝트의 메서드 값 */
            if (!al && !look(e->lib, sc, ns)) {
                Node *d = NULL;
                Module *o = methodFn(e, &d);
                if (o) {
                    fnRefNode(e, o, d);
                    e->fnObj = e->lib;
                    return e->ty;
                }
            }
            if (!al) aliasErr(e->lib, e);
            if (!strcmp(al, OPX_ID)) { /* opx.isShader = 사실적 빛 켜짐 (opx.setShader) */
                if (!strcmp(e->name, "isShader")) {
                    e->target = M_JAW;
                    e->key = 19;
                    return e->ty = TY_BIT;
                }
                E(e, "optix 에 값 '%s' 이(가) 없습니다 (사용 가능: isShader · 명령어는 %s.%s(...) 로 호출)", e->name,
                  e->lib, e->name);
            }
            if (!strcmp(al, "jawbreaker")) { /* jaw.nowYear … (지금 시각) — 편집기의 JAW_VARS 와 같게 */
                int k = jaw_now_key(e->name);
                /* jaw.textInput 의 글자 (textin.c) */
                if (!strcmp(e->name, "inputText")) {
                    e->target = M_JAW;
                    e->key = 10;
                    return e->ty = TY_STRING;
                }
                if (!strcmp(e->name, "inputDone")) {
                    e->target = M_JAW;
                    e->key = 11;
                    return e->ty = TY_BIT;
                }
                if (!strcmp(e->name, "Lang")) {
                    e->target = M_JAW;
                    e->key = 13;
                    return e->ty = TY_STRING;
                }
                if (pad_name(e->name) >= 0) { /* jaw.pad.LX … · jaw.pad2.LX … (게임패드 · pad.c) */
                    const char *dot = strchr(e->name, '.');
                    int a = dot ? pad_axis(dot + 1) : -1;
                    if (a < 0)
                        E(e,
                          "%s.%.4s. 다음에는 LX · LY · RX · RY (스틱 -1 ~ 1) · LT · RT (방아쇠 0 ~ 1) · on (연결됨) 을 씁니다%s%s",
                          e->lib, pad_name(e->name) ? e->name : "pad", dot ? " — 받은 이름: " : "", dot ? dot + 1 : "");
                    P.pad = 1;
                    e->target = M_JAW;
                    e->key = 30 + pad_name(e->name) * 7 + a;
                    return e->ty = a == 6 ? TY_BIT : TY_FLOAT;
                }
                /* jaw.getInputPermit 에서 허락받음 */
                if (!strcmp(e->name, "hasInputPermit")) {
                    e->target = M_JAW;
                    e->key = 21;
                    return e->ty = TY_BIT;
                }
                if (!strcmp(e->name, "exFile")) {
                    e->target = M_JAW;
                    e->key = 20;
                    return e->ty = TY_STRING;
                } /* jaw.openExFile 로 연 파일 ("" = 없음) */
                /* 게임을 켠 사람의 언어 (run.c jaw_lang) */
                if (!strcmp(e->name, "maxCore")) {
                    e->target = M_JAW;
                    e->key = 18;
                    return e->ty = TY_INT;
                } /* 지금 쓰는 코어 수 (jaw.setMaxCore) */
                if (k < 0)
                    E(e,
                      "jawbreaker 에 값 '%s' 이(가) 없습니다 (사용 가능: %s, inputText, inputDone, Lang, maxCore, exFile, pad.LX … · 명령어는 %s.%s(...) 로 호출)",
                      e->name, JAW_NOW_LIST, e->lib, e->name);
                e->target = M_JAW;
                e->key = k;
                return e->ty = k == 8 || k == 9 ? TY_FLOAT : TY_INT;
            }
            if (!strcmp(al, LM_ID)) { /* lm.on · isHost · me · count · msgs · serial · peers */
                int k = lm_value_key(e->name);
                if (k < 0)
                    E(e, "Locmitt 에 값 '%s' 이(가) 없습니다 (사용 가능: %s · 명령어는 %s.%s(...) 로 호출)", e->name,
                      LM_VAL_LIST, e->lib, e->name);
                e->target = M_JAW;
                e->key = 200 + k;
                return e->ty = k <= 1 ? TY_BIT : k == 5 || k == 8 || k == 9 ? TY_STRING : k == 6 ? TY_COMPOUND : TY_INT;
            }
            if (!strcmp(al, PJ_ID)) { /* pj.viewingX · viewingY — 지금 보는 자리 (처음 0, 0 · 한 화면 = 1) */
                /* pcdX · pcdY = 페이지 좌표 (정수 px · 페이지 맨 위 · 왼쪽 = 0) */
                int pc = !strcmp(e->name, "pcdX") ? 16 : !strcmp(e->name, "pcdY") ? 17 : 0;
                if (pc) {
                    e->target = M_JAW;
                    e->key = pc;
                    return e->ty = TY_INT;
                }
                if (strcmp(e->name, "viewingX") && strcmp(e->name, "viewingY"))
                    E(e,
                      "PageJaw 에 값 '%s' 이(가) 없습니다 (사용 가능: viewingX, viewingY, pcdX, pcdY · 단추는 %s.isClicked(\"id\"))",
                      e->name, e->lib);
                e->target = M_JAW;
                e->key = e->name[7] == 'X' ? 14 : 15;
                return e->ty = TY_FLOAT;
            }
            if (!strcmp(al, COL_ID))
                E(e, "colliders 라이브러리에는 변수가 없습니다 (명령어는 %s.%s(...) 로 호출)", e->lib, e->name);
            if (!strcmp(al, MAG_ID))
                E(e, "Magellan 라이브러리에는 변수가 없습니다 (명령어는 %s.%s(...) 로 호출)", e->lib, e->name);
            /* jook 회전 물리가 켜졌는지 */
            if (!strcmp(al, BOX_ID) && !strcmp(e->name, "isColRotEnabled")) {
                e->target = M_JAW;
                e->key = 12;
                return e->ty = TY_BIT;
            }
            if (!strcmp(al, SND_ID) || !strcmp(al, MOZ_ID) || !strcmp(al, CAM_ID) || !strcmp(al, YUN_ID) ||
                !strcmp(al, BOX_ID))
                E(e, "라이브러리 '%s' (부모 포함) 에 변수 '%s' 이(가) 없습니다", al, e->name);
            if (!strcmp(al, CAN_ID)) {
                needDis(
                    e,
                    "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
                const char *n = e->name;
                int t = !strcmp(n, "ScreenClicked") || !strcmp(n, "ScreenRightClicked") || !strcmp(n, "MouseLocked") ? TY_BIT
                        : !strcmp(n, "MoveX") || !strcmp(n, "MoveY")             ? TY_FLOAT
                        : !strcmp(n, "MouseX") || !strcmp(n, "MouseY") || !strcmp(n, "Wheel") ||
                                !strcmp(n, "Touch1X") || !strcmp(n, "Touch1Y") || !strcmp(n, "Touch2X") ||
                                !strcmp(n, "Touch2Y")
                            ? TY_FLOAT
                        : !strcmp(n, "TouchCount")                                                          ? TY_INT
                        : !strcmp(n, "SceneName") || !strcmp(n, "TouchedObj") || !strcmp(n, "FocusedInput") ? TY_STRING
                                                                                                            : 0;
                if (!t)
                    E(e,
                      "Canvas 에 변수 '%s' 이(가) 없습니다 (사용 가능: ScreenClicked, ScreenRightClicked, MouseX, MouseY, MoveX, MoveY, MouseLocked, Wheel, "
                      "TouchCount, Touch1X, Touch1Y, Touch2X, Touch2Y, SceneName, TouchedObj, "
                      "FocusedInput · 입력칸은 %s.input.id.text · done · 슬라이더는 %s.slider.id.value · held · done)",
                      e->name, e->lib, e->lib);
                if (!strcmp(n, "ScreenRightClicked")) P.rmb = 1;
                e->target = M_CAN;
                return e->ty = t;
            }
            if (!strcmp(al, OJE_ID)) { /* 메인 카메라 읽기 값 (oje 만) */
                static const char *CN[] = {"CamYaw", "CamPitch", "CamDist", "CamX",   "CamY",
                                           "CamZ",   "CamAtX",   "CamAtY",  "CamAtZ", "CamZoom"};
                for (int q = 0; q < 10; q++)
                    if (!strcmp(e->name, CN[q])) {
                        e->target = M_DIS;
                        e->key = 100 + q;
                        return e->ty = TY_FLOAT;
                    }
                if (strcmp(e->name, "displayX") && strcmp(e->name, "displayY") && strcmp(e->name, "idWidthmode"))
                    E(e,
                      "obJector 에 변수 '%s' 이(가) 없습니다 (사용 가능: displayX, displayY, idWidthmode, CamYaw, CamPitch, CamDist, "
                      "CamX, CamY, CamZ, CamAtX, CamAtY, CamAtZ, CamZoom)",
                      e->name);
            }
            if (!strcmp(al, DIS_ID) || !strcmp(al, OJE_ID)) {
                if (strcmp(e->name, "displayX") && strcmp(e->name, "displayY") && strcmp(e->name, "idWidthmode"))
                    E(e, "DisPlayer 에 변수 '%s' 이(가) 없습니다 (사용 가능: displayX, displayY, idWidthmode)",
                      e->name);
                e->target = M_DIS;
                return e->ty = !strcmp(e->name, "idWidthmode") ? TY_BIT : TY_INT;
            }
            {
                const JdhLib *xl = ext_find(al);
                if (xl) {
                    for (int q = 0; q < xl->nvals; q++)
                        if (!strcmp(xl->vals[q].name, e->name)) {
                            e->target = M_EXT;
                            e->ext = &xl->vals[q];
                            e->extLib = xl->id;
                            return e->ty = ext_ty(xl->vals[q].ty);
                        }
                    E(e, "라이브러리 '%s' 에 값 '%s' 이(가) 없습니다", xl->id, e->name);
                }
            }
            Info *i = resolveVar(al, e->name);
            /* g.add = 라이브러리 함수 값 */
            if (!i) {
                Node *fd;
                Module *fm = resolveFunc(al, e->name, &fd);
                if (fm) return fnRefNode(e, fm, fd);
            }
            if (!i) E(e, "라이브러리 '%s' (부모 포함) 에 변수 '%s' 이(가) 없습니다", al, e->name);
            e->target = M_USER;
            e->info = i;
            if (i->hasDims) {
                e->dims[0] = i->dims[0];
                e->dims[1] = i->dims[1];
                e->hasDims = 1;
            }
            return e->ty = i->ty;
        }
        case N_FIELD: { /* 값.필드 */
            curLine = e->line;
            /* jaw.pad.LX */
            if (e->a->k == N_MEMBER && pad_name(e->a->name) >= 0 && !strchr(e->a->name, '.') && mod_use(M, e->a->lib) &&
                !strcmp(mod_use(M, e->a->lib), "jawbreaker")) {
                e->k = N_MEMBER;
                e->lib = e->a->lib;
                e->name = jb_intern_cat(jb_intern_cat(e->a->name, "."), e->name);
                return ex(e, sc, ns);
            }
            int t = ex(e->a, sc, ns);
            if (isL(t) && (e->a->k == N_MEMBER || e->a->k == N_FIELD)) { /* zz.items.length · hero.bag.length */
                if (strcmp(e->name, "length"))
                    E(e, "리스트에서 읽을 수 있는 값은 .length (항목 개수) 와 .find(값) 입니다 (받은 값: .%s)", e->name);
                e->k = N_MEMBER;
                e->lnode = e->a;
                e->a = NULL;
                return e->ty = TY_INT;
            }
            if (t == TY_ANY)
                E(e,
                  "'.%s' — 리스트 · compound 항목의 타입은 실행해야 알 수 있습니다 — 먼저 'var 타입이름 call x = 항목;' 으로 받고 x.%s 를 씁니다",
                  e->name, e->name);
            if (!isRec(t))
                E(e, "'.%s' 은(는) Type 으로 만든 값의 필드에만 씁니다 (받은 형식: %s)", e->name, tyTxt(t, e->a));
            int k = rec_field(t, e->name);
            RecType *R = &JB_RECS[t - TY_REC];
            if (k < 0) {
                char b[512] = "";
                for (int q = 0; q < R->nf && strlen(b) < 400; q++) {
                    if (q) strcat(b, ", ");
                    strcat(b, R->f[q].name);
                }
                E(e, "타입 %s 에는 필드 '%s' 이(가) 없습니다 (필드: %s)", R->name, e->name, b);
            }
            RecField *f = &R->f[k];
            e->fld = k;
            if (f->hasDims) {
                e->dims[0] = f->dims[0];
                e->dims[1] = f->dims[1];
                e->hasDims = 1;
            }
            return e->ty = f->ty;
        }
        case N_CALL: {
            {
                Info *fv = e->lib ? NULL : look(e->name, sc, ns);
                if (fv && isFn(fv->ty)) { /* 함수 형식 변수로 부르기 — f(3) */
                    FnSig *S = &JB_SIGS[fv->ty - TY_FN];
                    if (!S->ret)
                        E(e,
                          "'%s' 은(는) 값을 돌려주지 않는 함수 (%s) 라 식 안에서 쓸 수 없습니다 — 문장으로 %s(…); 처럼 부릅니다",
                          e->name, S->txt, e->name);
                    fnvArgs(e, S, sc, ns);
                    e->target = M_FNV;
                    e->info = fv;
                    if (S->ret == TY_MATRIX) {
                        e->dims[0] = S->rd[0];
                        e->dims[1] = S->rd[1];
                        e->hasDims = 1;
                    }
                    return e->ty = S->ret;
                }
                fnFieldCall(e, sc, ns);
            }
            /* 타입이름(필드 값, …) — 앞에서부터 · 빠진 필드는 기본값 · 타입이름(compound) = 이름으로 */
            if (!e->lib && rec_find(e->name)) {
                int r = rec_find(e->name);
                RecType *R = &JB_RECS[r - TY_REC];
                e->recCtor = r;
                if (e->args.n > R->nf) E(e, "타입 %s 의 필드는 %d개입니다 (받은 값: %d개)", R->name, R->nf, e->args.n);
                if (e->args.n == 1 && R->nf && !isL(R->f[0].ty) && e->args.v[0]->k != N_MAT) {
                    int t = ex(e->args.v[0], sc, ns);
                    /* compound 의 [이름, 값] 짝 (fromJson · Store) → 이름으로 */
                    if (t == TY_COMPOUND || t == TY_ANY) {
                        e->strKey = 1;
                        return e->ty = r;
                    }
                }
                for (int q = 0; q < e->args.n; q++) {
                    Node *a = e->args.v[q];
                    RecField *f = &R->f[q];
                    if (isL(f->ty) && a->k == N_MAT) {
                        a->asList = 1;
                        a->comp = f->ty == TY_COMPOUND;
                    }
                    int t = ex(a, sc, ns);
                    if (f->ty == TY_DATA || t == TY_DATA) E(a, "타입의 필드에는 data 를 쓸 수 없습니다");
                    char w[160];
                    snprintf(w, sizeof w, "%s 의 필드 %s", R->name, f->name);
                    if (f->ty == TY_MATRIX) needMat(a, t, f->dims, w);
                    else if (!fit(a, t, f->ty))
                        E(a, "%s 은(는) %s 형식입니다 (받은 형식: %s)", w, ty_name(f->ty), tyTxt(t, a));
                }
                return e->ty = r;
            }
            int mn = math_n(e->name);
            if (e->a) { /* zz.items.find(값) */
                int lt = listExpr(e, sc, ns);
                if (strcmp(e->name, "find"))
                    E(e, "'.%s(...)' 은(는) 값을 돌려주지 않습니다 — 식 안에서는 .find(값) 과 .length 를 씁니다", e->name);
                if (e->args.n != 1) E(e, "'find' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->args.n);
                int ft = ex(e->args.v[0], sc, ns);
                if (ft != TY_ANY) itemOk(e->args.v[0], ft, lt == TY_COMPOUND);
                e->lnode = e->a;
                e->a = NULL;
                e->lfind = 1;
                return e->ty = TY_INT;
            }
            Info *li = e->lib ? listOf(e->lib, sc, ns) : NULL;
            if (li) {
                if (strcmp(e->name, "find"))
                    E(e, "'%s.%s(...)' 은(는) 값을 돌려주지 않습니다 — 식 안에서는 %s.find(값) 과 %s.length 를 씁니다",
                      e->lib, e->name, e->lib, e->lib);
                if (e->args.n != 1) E(e, "'find' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->args.n);
                int ft = ex(e->args.v[0], sc, ns);
                if (ft != TY_ANY) itemOk(e->args.v[0], ft, li->ty == TY_COMPOUND);
                e->lnode = lnode(e->lib, li, e->line);
                e->lfind = 1;
                return e->ty = TY_INT;
            }
            if (e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), CAN_ID) && !strcmp(e->name, "isKeyInput"))
                E(e,
                  "isKeyInput 은 jawbreaker 로 옮겼습니다 — jaw.isKeyInput(\"키\") 로 쓰세요 (Use jawbreaker call jaw;)");
            Node *ufd = NULL;
            Module *uf = userFn(e, &ufd);
            int jaw = e->lib ? (mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), "jawbreaker")) : !uf;
            if (!strcmp(e->name, "isKeyInput") && jaw) {
                if (e->args.n != 1) E(e, "'isKeyInput' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->args.n);
                int kt = ex(e->args.v[0], sc, ns);
                if (!fit(e->args.v[0], kt, TY_STRING))
                    E(e->args.v[0],
                      "isKeyInput 에는 키 이름(문자열)을 넣습니다 (예: \"a\", \"space\", \"up\") — 받은 형식: %s",
                      tyTxt(kt, e->args.v[0]));
                e->canKey = 1;
                return e->ty = TY_BIT;
            }
            if (!strcmp(e->name, "isPadInput") && jaw) { /* jaw.isPadInput("a"(, 패드 번호)) */
                if (e->args.n != 1 && e->args.n != 2)
                    E(e,
                      "'isPadInput' 은(는) 값 1개나 2개가 필요합니다 — isPadInput(\"a\") · 둘째 패드는 isPadInput(\"a\", 2) (받은 값: %d개)",
                      e->args.n);
                Node *b = e->args.v[0];
                int bt = ex(b, sc, ns);
                if (!fit(b, bt, TY_STRING))
                    E(b, "isPadInput 에는 버튼 이름(문자열)을 넣습니다 (예: \"a\", \"start\") — 받은 형식: %s",
                      tyTxt(bt, b));
                if (b->k == N_STR && pad_btn(b->str) < 0)
                    E(b,
                      "게임패드에 버튼 '%s' 이(가) 없습니다 — a b x y lb rb lt rt up down left right start back ls rs 가운데 하나",
                      b->str);
                if (e->args.n == 2) {
                    Node *q = e->args.v[1];
                    int qt = ex(q, sc, ns);
                    if (!fit(q, qt, TY_INT)) E(q, "패드 번호는 1 ~ 4 의 정수입니다 — 받은 형식: %s", tyTxt(qt, q));
                    if (q->k == N_NUM && (q->num < 1 || q->num > 4)) E(q, "패드 번호는 1 ~ 4 입니다");
                }
                P.pad = 1;
                e->padQ = 1;
                return e->ty = TY_BIT;
            }
            if (!strcmp(e->name, "fileExists") && jaw) {
                if (e->args.n != 1) E(e, "'fileExists' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->args.n);
                int pt = ex(e->args.v[0], sc, ns);
                if (!fit(e->args.v[0], pt, TY_STRING))
                    E(e->args.v[0], "fileExists 에는 경로(문자열)를 넣습니다 (예: \"save/s.json\") — 받은 형식: %s",
                      tyTxt(pt, e->args.v[0]));
                e->fileEx = 1;
                return e->ty = TY_BIT;
            }
            int zer = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), ZER_ID);
            if ((!strcmp(e->name, "peerOn") || !strcmp(e->name, "peerMsgs")) && jaw)
                E(e,
                  "'%s' 은(는) Zerver 로 옮겼습니다 — 파일 위쪽에 'Use Zerver call zer;' 을 쓰고 zer.%s(…) 로 쓰십시오",
                  e->name, e->name);
            int pjv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), PJ_ID);
            if (pjv && !strcmp(e->name, "isClicked")) { /* pj.isClicked("id") → bit (읽으면 지움) */
                if (e->args.n != 1)
                    E(e, "'isClicked' 은(는) 값 1개 (\"단추 id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
                int pt = ex(e->args.v[0], sc, ns);
                if (!fit(e->args.v[0], pt, TY_STRING))
                    E(e->args.v[0], "isClicked 에는 단추 id (문자열) 를 넣습니다 — 받은 형식: %s",
                      tyTxt(pt, e->args.v[0]));
                e->pageQ = 1;
                return e->ty = TY_BIT;
            }
            int sto = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), STORE_ID);
            if (sto && (!strcmp(e->name, "has") || !strcmp(e->name, "count") ||
                        !strcmp(e->name, "length"))) { /* db.has("모음", "키") · db.count("모음") · db.length("모음") */
                int want = !strcmp(e->name, "has") ? 2 : 1;
                if (e->args.n != want)
                    E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->name, want, e->args.n);
                for (int i = 0; i < want; i++) {
                    int pt = ex(e->args.v[i], sc, ns);
                    if (!fit(e->args.v[i], pt, TY_STRING))
                        E(e->args.v[i], "%s 의 %d번째 값은 문자열 (모음 · 키 이름) 입니다 — 받은 형식: %s", e->name,
                          i + 1, tyTxt(pt, e->args.v[i]));
                }
                e->storeQ = 1;
                return e->ty = !strcmp(e->name, "has") ? TY_BIT : TY_INT;
            }
            int wakv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), WAK_ID);
            if (wakv && (!strcmp(e->name, "getVunerable") ||
                         !strcmp(e->name, "getVulnerable"))) { /* wak.getVunerable([x, y, z], "id") → int */
                if (!mod_uses_lib(M, OJE_ID)) E(e, "getVunerable 은 3D (obJector) 에서만 씁니다");
                if (e->args.n != 2)
                    E(e, "'%s' 은(는) 값 2개 ([x, y, z], \"id\") 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
                int p0 = ex(e->args.v[0], sc, ns), p1 = ex(e->args.v[1], sc, ns);
                if (p0 != TY_ANY && p0 != TY_MAT13 && p0 != TY_MATRIX)
                    E(e->args.v[0], "%s 의 첫째 값은 격자 점 [x, y, z] 입니다 — 받은 형식: %s", e->name,
                      tyTxt(p0, e->args.v[0]));
                if (!fit(e->args.v[1], p1, TY_STRING))
                    E(e->args.v[1], "%s 의 둘째 값은 id (문자열) 입니다 — 받은 형식: %s", e->name,
                      tyTxt(p1, e->args.v[1]));
                e->wakQ = 1;
                return e->ty = TY_FLOAT;
            }
            int kefv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), KEF_ID);
            if (e->name && !strcmp(e->name, "vec.")) { /* kef.vec.id.X → float */
                if (!kefv) E(e, "'%s.vec.….%s' 는 KefRame 라이브러리 값입니다", e->lib, e->args.v[1]->str);
                e->kefQ = 2;
                return e->ty = TY_FLOAT;
            }
            if (kefv &&
                !strcmp(
                    e->name,
                    "event")) { /* kef.event("id") → string: 쌓인 이벤트 (도착한 포인트 · 키프레임 id) 를 하나 꺼냄 · 없으면 "" */
                if (e->args.n != 1)
                    E(e, "'event' 은(는) 값 1개 (\"오브젝트 id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
                int p0 = ex(e->args.v[0], sc, ns);
                if (!fit(e->args.v[0], p0, TY_STRING))
                    E(e->args.v[0], "event 의 값은 오브젝트 id (문자열) 입니다 — 받은 형식: %s",
                      tyTxt(p0, e->args.v[0]));
                e->kefQ = 1;
                return e->ty = TY_STRING;
            }
            int sfv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), SFK_ID);
            if (sfv && (!strcmp(e->name, "density") ||
                        !strcmp(e->name, "total"))) { /* sf.density("id", 자리) → float · sf.total("id") → float */
                int den = !strcmp(e->name, "density"), want = den ? 2 : 1;
                if (e->args.n != want)
                    E(e,
                      den ? "'density' 은(는) 값 2개 (\"id\", 자리) 가 필요합니다 (받은 값: %d개)"
                          : "'total' 은(는) 값 1개 (\"id\") 가 필요합니다 (받은 값: %d개)",
                      e->args.n);
                int p0 = ex(e->args.v[0], sc, ns);
                if (!fit(e->args.v[0], p0, TY_STRING))
                    E(e->args.v[0], "%s 의 첫째 값은 기체 id (문자열) 입니다 — 받은 형식: %s", e->name,
                      tyTxt(p0, e->args.v[0]));
                if (den) {
                    int o3 = mod_uses_lib(M, OJE_ID), p1 = ex(e->args.v[1], sc, ns), w = o3 ? TY_MAT13 : TY_MAT12;
                    if (p1 != TY_ANY && p1 != w && p1 != TY_MATRIX)
                        E(e->args.v[1], "density 의 둘째 값은 자리 %s 입니다 — 받은 형식: %s",
                          o3 ? "[x, y, z]" : "[x, y]", tyTxt(p1, e->args.v[1]));
                }
                e->sfQ = 1;
                return e->ty = TY_FLOAT;
            }
            int trv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), TRA_ID);
            /* 값 (heightAt · count …) 도 */
            if ((trv || (e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), FLW_ID))) &&
                (!mod_uses_lib(M, OJE_ID) || !mod_uses_lib(M, BOX_ID)))
                E(e, "%s", trv ? TRA_NEED : FLW_NEED);
            if (trv && !strcmp(e->name, "scatterCount")) { /* tra.scatterCount("id", "종류") → 심은 수 */
                if (e->args.n != 2)
                    E(e, "'scatterCount' 은(는) 값 2개 (\"id\", \"종류\") 가 필요합니다 (받은 값: %d개)", e->args.n);
                for (int a = 0; a < 2; a++) {
                    int pa = ex(e->args.v[a], sc, ns);
                    if (!fit(e->args.v[a], pa, TY_STRING))
                        E(e->args.v[a], "scatterCount 의 값은 문자열 (지형 id · 종류) 입니다 — 받은 형식: %s",
                          tyTxt(pa, e->args.v[a]));
                }
                e->traQ = 1;
                return e->ty = TY_INT;
            }
            /* can.input.id.text → string · done → bit */
            if (e->name && !strncmp(e->name, "input.", 6) && e->args.n == 1 && e->args.v[0]->k == N_STR) {
                if (!e->lib || !mod_use(M, e->lib) || strcmp(mod_use(M, e->lib), CAN_ID))
                    E(e, "'%s.input.…' 은(는) Canvas 의 입력칸 값입니다 (Use Canvas call %s;)", e->lib ? e->lib : "?",
                      e->lib ? e->lib : "can");
                needDis(
                    e,
                    "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
                e->inQ = 1;
                return e->ty = !strcmp(e->name, "input.done") ? TY_BIT : TY_STRING;
            }
            /* can.slider.id.value → float · held · done → bit */
            if (e->name && !strncmp(e->name, "slider.", 7) && e->args.n == 1 && e->args.v[0]->k == N_STR) {
                if (!e->lib || !mod_use(M, e->lib) || strcmp(mod_use(M, e->lib), CAN_ID))
                    E(e, "'%s.slider.…' 은(는) Canvas 의 슬라이더 값입니다 (Use Canvas call %s;)",
                      e->lib ? e->lib : "?", e->lib ? e->lib : "can");
                needDis(
                    e,
                    "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
                e->inQ = 1;
                return e->ty = !strcmp(e->name, "slider.value") ? TY_FLOAT : TY_BIT;
            }
            /* can.video.id.time · length → int · done → bit */
            if (e->name && !strncmp(e->name, "video.", 6) && e->args.n == 1 && e->args.v[0]->k == N_STR) {
                const char *vl = e->lib ? mod_use(M, e->lib) : NULL;
                if (!vl || (strcmp(vl, CAN_ID) && strcmp(vl, DIS_ID) && strcmp(vl, OJE_ID)))
                    E(e, "'%s.video.…' 은(는) Canvas · DisPlayer · obJector 의 동영상 값입니다", e->lib ? e->lib : "?");
                if (!strcmp(vl, CAN_ID))
                    needDis(
                        e,
                        "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
                e->inQ = 1;
                return e->ty = !strcmp(e->name, "video.done") ? TY_BIT : TY_INT;
            }
            /* tra.cave.id.rooms → [[x, y, z], …] · roomSizes → [[rx, ry, rz], …] · roomCount → int */
            if (e->name && !strncmp(e->name, "cave.", 5)) {
                if (!trv)
                    E(e, "'%s.cave.…' 은(는) Terra 의 것입니다 (Use Terra call %s;)", e->lib ? e->lib : "?",
                      e->lib ? e->lib : "tra");
                e->traQ = 1;
                return e->ty = !strcmp(e->name, "cave.roomCount") ? TY_INT : TY_LIST;
            }
            if (e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), OJE_ID) &&
                !strcmp(e->name, "isIKReached")) { /* oje.isIKReached("id", "뼈") → bit (IK 가 목표에 닿음) */
                if (e->args.n != 2)
                    E(e, "'isIKReached' 은(는) 값 2개 (\"id\", \"뼈\") 가 필요합니다 (받은 값: %d개)", e->args.n);
                for (int q = 0; q < 2; q++) {
                    int p = ex(e->args.v[q], sc, ns);
                    if (!fit(e->args.v[q], p, TY_STRING))
                        E(e->args.v[q], "isIKReached 의 값은 문자열입니다 (\"id\", \"뼈\") — 받은 형식: %s",
                          tyTxt(p, e->args.v[q]));
                }
                e->traQ = 1;
                return e->ty = TY_BIT;
            }
            if (trv && !strcmp(e->name, "caveAt")) { /* tra.caveAt("동굴", [x, y, z]) → 1 = 동굴 (파낸 공기) 안 */
                if (e->args.n != 2)
                    E(e, "'caveAt' 은(는) 값 2개 (\"동굴\", [x, y, z]) 가 필요합니다 (받은 값: %d개)", e->args.n);
                int p0 = ex(e->args.v[0], sc, ns);
                if (!fit(e->args.v[0], p0, TY_STRING))
                    E(e->args.v[0], "caveAt 의 첫째 값은 동굴 id (문자열) 입니다 — 받은 형식: %s",
                      tyTxt(p0, e->args.v[0]));
                int p1 = ex(e->args.v[1], sc, ns);
                if (p1 != TY_ANY && p1 != TY_MAT13 && p1 != TY_MATRIX)
                    E(e->args.v[1], "caveAt 의 둘째 값은 자리 [x, y, z] 입니다 — 받은 형식: %s",
                      tyTxt(p1, e->args.v[1]));
                e->traQ = 1;
                return e->ty = TY_INT;
            }
            if (trv && (!strcmp(e->name, "heightAt") || !strcmp(e->name, "slopeAt") ||
                        !strcmp(e->name, "waveAt"))) { /* tra.heightAt("id", [x, z]) → 세계 y · slopeAt → 경사 (도) */
                if (e->args.n != 2)
                    E(e, "'%s' 은(는) 값 2개 (\"id\", [x, z]) 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
                int p0 = ex(e->args.v[0], sc, ns);
                if (!fit(e->args.v[0], p0, TY_STRING))
                    E(e->args.v[0], "%s 의 첫째 값은 지형 id (문자열) 입니다 — 받은 형식: %s", e->name,
                      tyTxt(p0, e->args.v[0]));
                int p1 = ex(e->args.v[1], sc, ns);
                if (p1 != TY_ANY && p1 != TY_MAT12 && p1 != TY_MATRIX)
                    E(e->args.v[1], "%s 의 둘째 값은 자리 [x, z] 입니다 — 받은 형식: %s", e->name,
                      tyTxt(p1, e->args.v[1]));
                e->traQ = 1;
                return e->ty = TY_FLOAT;
            }
            int flv = e->lib && mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), FLW_ID);
            if ((flv || trv) &&
                !strcmp(e->name, "isColSoaked")) { /* tra. · fl.isColSoaked("id") → bit (jook 몸이 그 물에 닿아 있음) */
                if (e->args.n != 1)
                    E(e, "'isColSoaked' 은(는) 값 1개 (jook 몸의 \"id\") 가 필요합니다 (받은 값: %d개)", e->args.n);
                int p0 = ex(e->args.v[0], sc, ns);
                if (!fit(e->args.v[0], p0, TY_STRING))
                    E(e->args.v[0], "isColSoaked 의 값은 jook 몸의 id (문자열) 입니다 — 받은 형식: %s",
                      tyTxt(p0, e->args.v[0]));
                if (flv) e->flQ = 1;
                else e->traQ = 1;
                return e->ty = TY_BIT;
            }
            if (flv &&
                (!strcmp(e->name, "count") ||
                 !strcmp(e->name,
                         "mode"))) { /* fl.count("id") → int (액체 입자 수) · fl.mode("id") → string (지금 쓰는 방식) */
                if (e->args.n != 1)
                    E(e, "'%s' 은(는) 값 1개 (\"id\") 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
                int p0 = ex(e->args.v[0], sc, ns);
                if (!fit(e->args.v[0], p0, TY_STRING))
                    E(e->args.v[0], "%s 의 값은 액체 id (문자열) 입니다 — 받은 형식: %s", e->name,
                      tyTxt(p0, e->args.v[0]));
                e->flQ = 1;
                return e->ty = !strcmp(e->name, "mode") ? TY_STRING : TY_INT;
            }
            int zq = !strcmp(e->name, "peerOn") || !strcmp(e->name, "peerMsgs") || !strcmp(e->name, "clients") ||
                     !strcmp(e->name, "ping") || !strcmp(e->name, "stats") || !strcmp(e->name, "conns") ||
                     !strcmp(e->name, "bans") || !strcmp(e->name, "idOf");
            if (zq &&
                zer) { /* zer.peerOn("p") · zer.peerMsgs("p") · 서버 데이터 zer.clients · ping("srv"[, 연결번호]) · stats · conns */
                int ping = !strcmp(e->name, "ping");
                if (ping && e->args.n != 1 && e->args.n != 2)
                    E(e, "'ping' 은(는) 값 1개 (평균) 나 2개 (\"이름\", 연결번호) 가 필요합니다 (받은 값: %d개)",
                      e->args.n);
                int idq = !strcmp(e->name, "idOf");
                if (idq && e->args.n != 2)
                    E(e, "'idOf' 은(는) 값 2개 (\"서버 이름\", 연결번호) 가 필요합니다 (받은 값: %d개)", e->args.n);
                if (!ping && !idq && e->args.n != 1)
                    E(e, "'%s' 은(는) 값 1개가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
                int pt = ex(e->args.v[0], sc, ns);
                if (!fit(e->args.v[0], pt, TY_STRING))
                    E(e->args.v[0], "%s 에는 연결 이름(문자열)을 넣습니다 (예: \"p\") — 받은 형식: %s", e->name,
                      tyTxt(pt, e->args.v[0]));
                if (e->args.n == 2) {
                    int p2 = ex(e->args.v[1], sc, ns);
                    if (!fit(e->args.v[1], p2, TY_INT))
                        E(e->args.v[1], "%s 의 둘째 값은 연결번호 (int · receive 로 받은 m[2]) 입니다 — 받은 형식: %s",
                          e->name, tyTxt(p2, e->args.v[1]));
                }
                e->peerQ = 1;
                return e->ty = !strcmp(e->name, "peerOn") ? TY_BIT
                               : idq                      ? TY_STRING
                               : (!strcmp(e->name, "stats") || !strcmp(e->name, "conns") || !strcmp(e->name, "bans"))
                                   ? TY_COMPOUND
                                   : TY_INT;
            }
            if (zer &&
                (!strcmp(e->name, "getHeader") ||
                 !strcmp(e->name,
                         "getCookie"))) { /* zer.getHeader(m[4][3], "이름") · zer.getCookie(m[4][3], "이름") → string */
                if (e->args.n != 2)
                    E(e, "'%s' 은(는) 값 2개 (머리 글자 m[4][3], \"이름\") 가 필요합니다 (받은 값: %d개)", e->name,
                      e->args.n);
                for (int i = 0; i < 2; i++) {
                    int t = ex(e->args.v[i], sc, ns);
                    if (!fit(e->args.v[i], t, TY_STRING))
                        E(e->args.v[i], "%s 의 %s 값은 문자열입니다 — 받은 형식: %s", e->name, i ? "둘째" : "첫째",
                          tyTxt(t, e->args.v[i]));
                }
                e->peerQ = 1;
                return e->ty = TY_STRING;
            }
            if (jaw && !strcmp(e->name, "share")) { /* jaw.share(바이트 수) → 공유 버퍼 data */
                if (e->args.n != 1) E(e, "'share' 은(는) 값 1개 (바이트 수) 가 필요합니다 (받은 값: %d개)", e->args.n);
                idxInt(e->args.v[0], ex(e->args.v[0], sc, ns), "share", 0);
                if (e->args.v[0]->k == N_NUM && !(e->args.v[0]->num >= 1 && e->args.v[0]->num <= 1073741824))
                    E(e->args.v[0], "share 의 크기는 1 ~ 1073741824 바이트 (1GB) 입니다");
                e->isStrf = 1;
                return e->ty = TY_DATA;
            }
            if (jaw &&
                (!strcmp(e->name, "isTmed") ||
                 !strcmp(
                     e->name,
                     "TmCn"))) { /* 전송 받기: jaw.isTmed("id") → bit (새로 온 것이 있음) · jaw.TmCn("id"[, 형식]) → 그 형식 (빼면 string · 가장 최근 내용 · 읽음으로 표시) */
                if (e->name[0] == 'T' && e->args.n == 2) {
                    int t = ex(e->args.v[0], sc, ns);
                    if (!fit(e->args.v[0], t, TY_STRING))
                        E(e->args.v[0], "TmCn 의 첫 값은 문자열 (전송 id) 입니다 — 받은 형식: %s",
                          tyTxt(t, e->args.v[0]));
                    int d[2] = {0, 0};
                    int w = tyLitTy(e->args.v[1], d, "TmCn");
                    if (w == TY_MATRIX) {
                        e->dims[0] = d[0];
                        e->dims[1] = d[1];
                        e->hasDims = 1;
                    }
                    e->isStrf = 1;
                    return e->ty = w;
                }
                if (e->args.n != 1)
                    E(e, "'%s' 은(는) 값 1개 (\"전송 id\") 가 필요합니다 (받은 값: %d개)", e->name, e->args.n);
                {
                    int t = ex(e->args.v[0], sc, ns);
                    if (!fit(e->args.v[0], t, TY_STRING))
                        E(e->args.v[0], "%s 의 값은 문자열 (전송 id) 입니다 — 받은 형식: %s", e->name,
                          tyTxt(t, e->args.v[0]));
                }
                e->isStrf = 1;
                return e->ty = e->name[0] == 'i' ? TY_BIT : TY_STRING;
            }
            if (jaw && !strcmp(e->name, "runState")) { /* jaw.runState("id" · "id.오브젝트") → int */
                if (e->args.n != 1)
                    E(e,
                      "'runState' 은(는) 값 1개 (\"id\" · 오브젝트 코드는 \"id.오브젝트 id\") 가 필요합니다 (받은 값: %d개)",
                      e->args.n);
                {
                    int t = ex(e->args.v[0], sc, ns);
                    if (!fit(e->args.v[0], t, TY_STRING))
                        E(e->args.v[0], "runState 의 값은 문자열입니다 — 받은 형식: %s", tyTxt(t, e->args.v[0]));
                }
                if (e->args.v[0]->k == N_STR && e->args.v[0]->str) {
                    char id[160];
                    snprintf(id, sizeof id, "%s", e->args.v[0]->str);
                    {
                        char *d = strchr(id, '.');
                        if (d) {
                            *d = 0;
                            if (!usesDis(M))
                                E(e->args.v[0],
                                  "\"run.오브젝트\" 꼴은 오브젝트 코드의 run 을 고릅니다 — 이 파일에 Use DisPlayer (또는 obJector) 가 있어야 합니다");
                        }
                    }
                    int ok = 0;
                    for (int i = 0; i < P.ntasks && !ok; i++) {
                        Module *tm = P.tasks[i];
                        for (int j = 0; j < tm->ast.n && !ok; j++)
                            if (tm->ast.v[j]->k == N_RUN && !strcmp(rt_run_id(tm->ast.v[j], tm), id)) ok = 1;
                    }
                    if (!ok)
                        E(e->args.v[0],
                          "\"%s\" 라는 id 의 run 이 없습니다 — run call 이름 { } 으로 이름을 붙이거나 jaw.runId() 로 자동 id 를 보십시오",
                          id);
                }
                e->isStrf = 1;
                return e->ty = TY_INT;
            }
            const char *sig;
            int sr;
            int sn = strf_n(e->name, &sig, &sr);
            if (sn >= 0 && jaw) {
                if (e->args.n != sn) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->name, sn, e->args.n);
                for (int i = 0; i < e->args.n; i++) {
                    Node *a = e->args.v[i];
                    if ((sig[i] == 'a' || sig[i] == 'l') && a->k == N_MAT && a->nrows == 1) {
                        if (sig[i] == 'l') {
                            a->asList = 1;
                            a->comp = 1;
                        } else compMark(a, sc, ns);
                    }
                    int t = ex(a, sc, ns);
                    if (sig[i] == 's') {
                        if (!fit(a, t, TY_STRING))
                            E(a, "'%s' 의 %d번째 값은 문자열이어야 합니다 (받은 형식: %s)", e->name, i + 1,
                              tyTxt(t, a));
                    } else if (sig[i] == 'l') {
                        if (!isL(t))
                            E(a, "'%s' 의 %d번째 값은 리스트나 compound 여야 합니다 (받은 형식: %s)", e->name, i + 1,
                              tyTxt(t, a));
                    } else if (sig[i] == 'a') {
                        char w0[96];
                        snprintf(w0, sizeof w0, "'%s'", e->name);
                        noFn(a, t, w0);
                    } else if (!isNumA(a, t, 0))
                        E(a, "'%s' 의 %d번째 값은 숫자(번호)여야 합니다 (받은 형식: %s)", e->name, i + 1, tyTxt(t, a));
                }
                if (!strcmp(e->name, "splitStr") && !e->splitOK)
                    E(e,
                      "splitStr 은 리스트 변수에 바로 넣을 때만 씁니다 (예: var list call a = splitStr(s, \",\"); 또는 a = splitStr(s, \",\");)");
                e->isStrf = 1;
                return e->ty = sr;
            }
            if (mn >= 0 && (!e->lib || (mod_use(M, e->lib) && !strcmp(mod_use(M, e->lib), "jawbreaker"))) &&
                !(!e->lib && uf)) {
                if (e->args.n != mn) E(e, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", e->name, mn, e->args.n);
                int anyF = 0, t0 = TY_INT, ai = 1;
                for (int i = 0; i < e->args.n; i++) {
                    Node *a = e->args.v[i];
                    int t = ex(a, sc, ns);
                    if (!isNumA(a, t, 0))
                        E(a, "'%s' 에는 숫자만 넣을 수 있습니다 (받은 형식: %s)", e->name, tyTxt(t, a));
                    if (t == TY_ANY || (t == TY_FLOAT && !a->anyInt)) ai = 0;
                    if (t == TY_ANY) t = TY_FLOAT;
                    if (t == TY_FLOAT) anyF = 1;
                    if (!i) t0 = t;
                }
                e->isMath = 1;
                const char *r = math_r(e->name);
                if (ai && (!strcmp(r, "same") || !strcmp(r, "num"))) e->anyInt = 1;
                if (!strcmp(r, "same")) return e->ty = t0 == TY_FLOAT ? TY_FLOAT : TY_INT;
                if (!strcmp(r, "num")) return e->ty = anyF ? TY_FLOAT : TY_INT;
                return e->ty = !strcmp(r, "int") ? TY_INT : TY_FLOAT;
            }
            if (uf) {
                if (ufd->atStart)
                    E(e,
                      "run '%s' (loadedAtStart) 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 값은 var public 변수로 주고받습니다",
                      e->name);
                if (!ufd->retTy)
                    E(e,
                      "함수 '%s' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 'func 형식 %s(...)' 로 만들고 returnVal(값); 으로 돌려주세요",
                      e->name, e->name);
                fnArgs(e, ufd, sc, ns);
                e->target = M_USER;
                e->tmod = uf;
                e->tdef = ufd;
                if (ufd->retTy == TY_MATRIX) {
                    e->dims[0] = ufd->retDims[0];
                    e->dims[1] = ufd->retDims[1];
                    e->hasDims = 1;
                }
                return e->ty = ufd->retTy;
            }
            if (e->lib && !mod_use(M, e->lib)) { /* 오브젝트의 메서드 — 값을 돌려주는 것: hero.getHp() */
                Node *d = NULL;
                Module *o = methodFn(e, &d);
                if (!o) methErr(e);
                if (!d->retTy)
                    E(e,
                      "메서드 '%s' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 'func 형식 %s(...)' 로 만들고 returnVal(값); 으로 돌려줍니다",
                      e->name, e->name);
                fnArgs(e, d, sc, ns);
                e->target = M_METH;
                e->tmod = o;
                e->tdef = d;
                if (d->retTy == TY_MATRIX) {
                    e->dims[0] = d->retDims[0];
                    e->dims[1] = d->retDims[1];
                    e->hasDims = 1;
                }
                return e->ty = d->retTy;
            }
            if (e->lib && ext_find(mod_use(M, e->lib))) { /* 라이브러리 명령어: "returns" 가 있으면 값을 돌려줌 */
                const JdhLib *xl = ext_find(mod_use(M, e->lib));
                const JdhCmd *xc = NULL;
                for (int q = 0; q < xl->ncmds; q++)
                    if (!strcmp(xl->cmds[q].name, e->name)) xc = &xl->cmds[q];
                if (xc && !xc->rt && xc->py)
                    E(e,
                      "'%s.%s(...)' 은(는) 파이썬에서 -> None 이라 값을 돌려주지 않습니다 (식 안에서 쓰려면 돌려주는 형식을 적거나 지웁니다)",
                      e->lib, e->name);
                if (xc && !xc->rt)
                    E(e,
                      "'%s.%s(...)' 은(는) 값을 돌려주지 않는 명령어라 식 안에서 쓸 수 없습니다 (돌려주려면 선언에 \"returns\" 를 적습니다)",
                      e->lib, e->name);
                call(e, sc, ns, NULL, 0);
                return e->ty = ext_ty(xc->rt);
            }
            {
                Node *d;
                if (!e->lib && loaded_run(e->name, &d))
                    E(e,
                      "run '%s' (loadedAtStart) 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 값은 var public 변수로 주고받습니다",
                      e->name);
            }
            E(e,
              "'%s' 은(는) 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 (식 안에서는 수학 함수와 'func 형식 이름(...)' 로 만든 함수만 쓸 수 있음)",
              e->name);
            return 0;
        }
        case N_UN: {
            int t = ex(e->a, sc, ns);
            if (t == TY_ANY || e->a->anyInt) e->anyInt = 1;
            if (t == TY_ANY) {
                e->a->chk = TY_FLOAT;
                t = TY_FLOAT;
            }
            const char *o = e->op == '!' ? "!" : "-";
            if (isL(t)) E(e, "리스트에는 '%s' 를 쓸 수 없습니다", o);
            if (t == TY_STRING) E(e, "문자열에는 '%s' 를 쓸 수 없습니다", o);
            if (t == TY_MATRIX) E(e, "행렬에는 '%s' 를 쓸 수 없습니다", o);
            if (t == TY_DATA)
                E(e,
                  "data 에는 '%s' 를 쓸 수 없습니다 — 다른 형식의 변수에 옮겨서 쓰세요 (문자열과 + 로 이어 붙이면 16진수)",
                  o);
            return e->ty = e->op == '!' ? TY_BIT : (t == TY_FLOAT ? TY_FLOAT : TY_INT);
        }
        case N_BIN: {
            int a = ex(e->a, sc, ns), b = ex(e->b, sc, ns);
            if (e->tagCall) { /* 이름++ · 이름-- : 수만 */
                if (a != TY_INT && a != TY_FLOAT && a != TY_ANY)
                    E(e, "'%c%c' 는 int · float 에만 쓸 수 있습니다", e->op, e->op);
                /* 리스트 항목: 글자에 이어 붙지 않게 뺄셈으로 */
                if (a == TY_ANY && e->op == '+') {
                    e->op = '-';
                    e->b->num = -1;
                    snprintf(e->b->raw, sizeof e->b->raw, "-1");
                }
            }
            int op = e->op;
            const char *os = op == 'l'   ? "<="
                             : op == 'g' ? ">="
                             : op == 'e' ? "=="
                             : op == 'n' ? "!="
                             : op == '&' ? "&&"
                             : op == '|' ? "||"
                                         : NULL;
            char ob[3] = {(char)op, 0, 0};
            if (!os) os = ob;
            if (a == TY_DATA || b == TY_DATA) { /* data 는 계산하지 않음 — 문자열과 + 로 이으면 16진수 글자 */
                if (op == '+' && (a == TY_STRING || b == TY_STRING)) return e->ty = TY_STRING;
                E(e,
                  "data 에는 '%s' 를 쓸 수 없습니다 — 다른 형식의 변수에 옮겨서 쓰세요 (문자열과 + 로 이어 붙이면 16진수)",
                  os);
            }
            if (isRec(a) || isRec(b) || isFn(a) ||
                isFn(b)) { /* 타입 · 함수 값: == · != (같은 형식끼리) 와 문자열 + 만 */
                if (op == '+' && (a == TY_STRING || b == TY_STRING)) return e->ty = TY_STRING;
                if ((op == 'e' || op == 'n') && (a == b || a == TY_ANY || b == TY_ANY)) return e->ty = TY_BIT;
                if (op == 'e' || op == 'n')
                    E(e, "%s 와 %s 는 비교할 수 없습니다 (같은 형식끼리만)", ty_name(a), ty_name(b));
                E(e, "%s 에는 '%s' 를 쓸 수 없습니다 (== · != 와 문자열과 + 로 이어 붙이기만 됨)",
                  ty_name(isRec(a) || isFn(a) ? a : b), os);
            }
            if ((isL(a) || isL(b)) && !(op == '+' && (a == TY_STRING || b == TY_STRING)) &&
                !((op == 'e' || op == 'n') && (a == TY_ANY || b == TY_ANY)))
                E(e,
                  "리스트에는 '%s' 를 쓸 수 없습니다 (항목 list[번호] 는 계산할 수 있고, 문자열과 + 로 이어 붙일 수는 있음)",
                  os);
            if (a == TY_ANY || b == TY_ANY) {
                if (op == '+') {
                    if (a == TY_STRING || b == TY_STRING) return e->ty = TY_STRING;
                    if (a == TY_MATRIX || b == TY_MATRIX) E(e, "행렬에는 '+' 를 쓸 수 없습니다");
                    return e->ty = TY_ANY;
                }
                if (op == 'e' || op == 'n') return e->ty = TY_BIT;
                int w = op == '%' ? TY_INT : TY_FLOAT;
                if ((a == TY_ANY || a == TY_INT || a == TY_BIT) && (b == TY_ANY || b == TY_INT || b == TY_BIT))
                    e->anyInt = 1;
                if (a == TY_ANY) {
                    e->a->chk = w;
                    a = w;
                }
                if (b == TY_ANY) {
                    e->b->chk = w;
                    b = w;
                }
            }
            if ((a == TY_MATRIX || b == TY_MATRIX) && !(op == '+' && (a == TY_STRING || b == TY_STRING)))
                E(e,
                  "행렬에는 '%s' 를 쓸 수 없습니다 (성분 m[행, 열] 은 계산할 수 있고, 문자열과 + 로 이어 붙일 수는 있음)",
                  os);
#define INTISH(x, t) ((t) != TY_FLOAT || (x)->anyInt)
            if (op == '+') {
                if (a == TY_STRING || b == TY_STRING) return e->ty = TY_STRING;
                if (INTISH(e->a, a) && INTISH(e->b, b)) e->anyInt = 1;
                return e->ty = (a == TY_FLOAT || b == TY_FLOAT) ? TY_FLOAT : TY_INT;
            }
            if (op == '-' || op == '*' || op == '/') {
                if (a == TY_STRING || b == TY_STRING)
                    E(e, "문자열에는 '%s' 를 쓸 수 없습니다 (문자열 연결은 + 만 가능)", os);
                if (INTISH(e->a, a) && INTISH(e->b, b)) {
                    e->anyInt = 1;
                    if (op == '/') {
                        e->idv = 1;
                        return e->ty = TY_FLOAT;
                    }
                }
                return e->ty = (a == TY_FLOAT || b == TY_FLOAT) ? TY_FLOAT : TY_INT;
            }
            if (op == '%') {
                if (a == TY_STRING || b == TY_STRING) E(e, "문자열에는 '%%' 를 쓸 수 없습니다");
                if (INTISH(e->a, a) && INTISH(e->b, b)) e->anyInt = 1;
                return e->ty = (a == TY_FLOAT || b == TY_FLOAT) ? TY_FLOAT : TY_INT;
            }
            if (op == 'e' || op == 'n') {
                if ((a == TY_STRING) != (b == TY_STRING))
                    E(e, "문자열과 숫자는 비교할 수 없습니다 (%s %s %s)", ty_name(a), os, ty_name(b));
                return e->ty = TY_BIT;
            }
            if (a == TY_STRING || b == TY_STRING) E(e, "문자열에는 '%s' 를 쓸 수 없습니다", os);
            return e->ty = TY_BIT;
        }
    }
    return 0;
}

/* goTo 가 닿을 수 있는 블록들: 지금 블록 → 바깥 블록 (run · func 몸통까지) */
typedef struct {
    NodeList *v[256];
    int n;
} LS;
