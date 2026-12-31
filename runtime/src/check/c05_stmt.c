/* check/c05_stmt.c — 문장 · 몸통 · 람다 검사 · jb_check
 * check.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
static void capRO(Node *at, Info *i) { /* 값으로 붙잡은 바깥 변수는 읽기만 */
    if (i && i->cap == 1)
        E(at,
          "바깥 변수 '%s' 는 이 익명 함수에 값으로 복사되어 읽기만 합니다 — 바꾸려면 ref(%s) 로 붙잡습니다 (예: func() int ref(%s) { … })",
          i->name, i->name, i->name);
}

static void capROroot(Node *x) {
    Node *r = x;
    while (r && (r->k == N_FIELD || r->k == N_IDX)) r = r->a;
    if (r && r->k == N_ID) capRO(x, r->info);
}

static void fieldRoot(Node *x) {
    Node *r = x;
    while (r->k == N_FIELD || r->k == N_IDX) r = r->a;
    if (r->k != N_ID)
        E(x, "필드에 넣으려면 맨 앞이 변수여야 합니다 (함수가 돌려준 값 · 리스트 항목은 먼저 변수에 받습니다)");
    for (Node *q = x; q != r; q = q->a)
        if (q->k == N_IDX && q->a->ty == TY_ANY)
            E(x,
              "리스트 · compound 항목의 필드에는 바로 넣을 수 없습니다 — 'var 타입이름 call x = 항목;' 으로 받아 고친 뒤 다시 넣습니다");
}

static void constOnly(Node *e) { /* 타입 필드의 기본값: 숫자 · 글자 · bit · [ ] · 계산 · 다른 타입 만들기 */
    if (!e) return;
    switch (e->k) {
        case N_NUM:
        case N_STR:
        case N_BOOL: return;
        case N_BIN:
            constOnly(e->a);
            constOnly(e->b);
            return;
        case N_UN: constOnly(e->a); return;
        case N_MAT:
            for (int i = 0; i < e->args.n; i++) constOnly(e->args.v[i]);
            return;
        case N_CALL:
            if (!e->lib && rec_find(e->name)) {
                for (int i = 0; i < e->args.n; i++) constOnly(e->args.v[i]);
                return;
            }
            break;
        case N_ID: {
            Node *d;
            if (fnByName(e->name, &d)) return;
            break;
        } /* 함수 형식 필드의 기본값 = 함수 이름 */
        case N_MEMBER: {
            const char *al = mod_use(M, e->lib);
            Node *d;
            if (al && !is_builtin_lib(al) && resolveFunc(al, e->name, &d)) return;
            break;
        }
    }
    E(e,
      "타입 필드의 기본값에는 숫자 · 글자 · bit · [ ] · 계산 · 다른 타입 만들기 · 함수 이름 (함수 형식 필드) 만 씁니다 (변수 · 명령어는 run{ } 안에서 넣습니다)");
}

static void body(NodeList *l, InfoMap **sc, int ns, CS *cs, int ncs);

static void stmt(Node *s, InfoMap **sc, int ns, CS *cs, int ncs, Node *chainHead) {
    switch (s->k) {
        case N_USE:
        case N_LIB: return;
        case N_VAR: {
            if (s->tyName && !s->ty) E(s, "타입 '%s' 이(가) 없습니다 (Type %s{ … } 로 만듭니다)", s->tyName, s->tyName);
            if (s->house) { /* 크기가 정해진 숫자 형식만 (버퍼 안 자리가 고정) */
                if (M->isLib || runK < 0 || curFn)
                    E(s,
                      "house 변수 '%s' 은(는) run{ } 안에서만 선언할 수 있습니다 (func · 익명 함수 · 라이브러리 안에서는 못 씀)",
                      s->name);
                if (!(s->ty == TY_INT || s->ty == TY_FLOAT || s->ty == TY_BIT ||
                      (s->ty == TY_MATRIX && s->hasDims && s->dims[0] > 0 && s->dims[1] > 0)))
                    E(s,
                      "house 변수는 int · float · bit · matrix[행, 열] (크기를 적은 것) 만 됩니다 — '%s' 은(는) %s (글자 · 리스트처럼 크기가 바뀌는 값은 버퍼에 자리를 고정할 수 없습니다)",
                      s->name, ty_name(s->ty));
            }
            if (s->priv && curFn && curFn->atStart)
                s->priv = 0; /* loadedAtStart 안의 private = 이번 한 번만 있는 보통 변수 */
            if (s->priv && (M->isLib || runK < 0 || curFn))
                E(s,
                  "private 변수 '%s' 은(는) run{ } 안에서만 선언할 수 있습니다 (func · 익명 함수 · 라이브러리 안에서는 못 씀)",
                  s->name);
            InfoMap *cur = sc[ns - 1];
            Info *old_ = im_get(cur, s->name);
            if (old_ && !(old_->inh && ns == 1)) E(s, "'%s' 은(는) 이미 같은 범위에 선언되어 있습니다", s->name);
            if (old_ && !dimsEq(old_, s->ty, s->dims))
                E(s,
                  "'%s' 은(는) 부모 파일 (jaw.extends) 에서 %s 형식으로 물려받은 변수입니다 — 다시 선언하려면 같은 형식으로 씁니다",
                  s->name, ty_name(old_->ty));
            if (isFn(s->ty)) { /* 함수 형식 변수: 선언할 때 함수를 넣음 (빈 함수 값이 없게) */
                if (s->pub)
                    E(s,
                      "함수 형식은 public 변수로 쓸 수 없습니다 (public 은 선언할 때 값을 넣을 수 없어서) — 파일 변수로 쓰거나 함수에 매개변수로 넘깁니다");
                if (!s->expr)
                    E(s, "함수 형식 변수 '%s' 은(는) 선언할 때 함수를 넣습니다 (예: var %s call %s = 함수이름;)",
                      s->name, ty_name(s->ty), s->name);
                fnClash(s, s->name, s->ty);
            }
            if (s->pub) {
                s->info = publicOf(s->name);
                im_set(cur, s->info);
                return;
            }
            if (s->expr) {
                if (isL(s->ty) && s->expr->k == N_MAT) {
                    s->expr->asList = 1;
                    s->expr->comp = s->ty == TY_COMPOUND;
                }
                if (s->ty == TY_LIST && s->expr->k == N_CALL) s->expr->splitOK = 1;
                int t = ex(s->expr, sc, ns);
                if (s->ty == TY_DATA) noFn(s->expr, t, "data");
                if (s->ty == TY_DATA || t == TY_DATA) {
                } /* data ↔ 무엇이든 (실행할 때 바꿈 · 안 맞으면 건너뜀) */
                else if (s->ty == TY_MATRIX) {
                    char w[128];
                    snprintf(w, sizeof w, "행렬 변수 '%s'", s->name);
                    needMat(s->expr, t, s->dims, w);
                } else if (!fit(s->expr, t, s->ty))
                    E(s, "%s 값을 %s 변수 '%s' 에 넣을 수 없습니다", tyTxt(t, s->expr), ty_name(s->ty), s->name);
            }
            Info *i = info_new(s->name, s->ty, s->hasDims ? s->dims : NULL);
            i->kind = ns == 1                               ? (M->isLib ? VK_GLOBAL : VK_TVAR)
                      : (!M->isLib && runK >= 0 && ns == 2) ? VK_RVAR
                                                            : VK_LOCAL;
            i->mod = M->name;
            i->runK = runK;
            i->file = M->file;
            i->line = s->line;
            if (s->house) i->capd = 1; /* 버퍼 안 변수 — 컴파일러가 C 변수로 올리지 않음 */
            s->info = i;
            im_set(cur, i);
            return;
        }
        case N_DSET: { /* data.이름.setPart(시작, 끝, 값); */
            curLine = s->line;
            dataVar(s, sc, ns);
            if (s->str) { /* data.이름.setF64(번호, 값) · setI32 · setU8 */
                if (s->args.n != 2)
                    E(s, "'%s' 은(는) 값 2개 (번호, 값) 가 필요합니다 (받은 값: %d개)", s->str, s->args.n);
                idxInt(s->args.v[0], ex(s->args.v[0], sc, ns), s->str, 0);
                int t = ex(s->args.v[1], sc, ns), w = !strcmp(s->str, "setF64") ? TY_FLOAT : TY_INT;
                if (!fit(s->args.v[1], t, w))
                    E(s->args.v[1], "'%s' 의 둘째 값은 %s 입니다 (받은 형식: %s)", s->str,
                      w == TY_FLOAT ? "float" : "int", tyTxt(t, s->args.v[1]));
                return;
            }
            if (s->args.n != 3) E(s, "'setPart' 은(는) 값 3개가 필요합니다 (받은 값: %d개)", s->args.n);
            for (int i = 0; i < 2; i++) idxInt(s->args.v[i], ex(s->args.v[i], sc, ns), "setPart", i);
            ex(s->args.v[2], sc, ns);
            return;
        }
        case N_ASSIGN: {
            curLine = s->line;
            Info *i = look(s->name, sc, ns);
            if (!i) undecl(s->line, s->name);
            if (!i) E(s, "변수 '%s' 이(가) 선언되지 않았습니다 (var 로 먼저 만드세요)", s->name);
            capRO(s, i);
            if (i->param && i->ty == TY_STRING) E(s, "string 매개변수 '%s' 의 값은 바꿀 수 없습니다", s->name);
            if (isL(i->ty) && s->expr->k == N_MAT) {
                s->expr->asList = 1;
                s->expr->comp = i->ty == TY_COMPOUND;
            }
            if (i->ty == TY_LIST && s->expr->k == N_CALL) s->expr->splitOK = 1;
            int t = ex(s->expr, sc, ns);
            if (i->ty == TY_DATA) noFn(s->expr, t, "data");
            if (i->ty == TY_DATA || t == TY_DATA) {
            } /* data ↔ 무엇이든 */
            else if (i->ty == TY_MATRIX) {
                char w[128];
                snprintf(w, sizeof w, "행렬 변수 '%s'", s->name);
                needMat(s->expr, t, i->dims, w);
            } else if (!fit(s->expr, t, i->ty))
                E(s, "%s 값을 %s 변수 '%s' 에 넣을 수 없습니다", tyTxt(t, s->expr), ty_name(i->ty), s->name);
            s->info = i;
            s->ty = i->ty;
            return;
        }
        case N_EASSIGN: {
            int bt = ex(s->a, sc, ns);
            capROroot(s->a);
            if (s->a->k == N_FIELD) fieldRoot(s->a);
            if (bt == TY_ANY && s->c) {
                idxCheck(s, sc, ns, NULL);
                int t = ex(s->expr, sc, ns);
                if (!isNumA(s->expr, t, 0))
                    E(s->expr, "행렬 성분에는 숫자(float)만 넣을 수 있습니다 (받은 형식: %s)", tyTxt(t, s->expr));
                s->anyMat = 1;
                return;
            }
            if (isL(bt) || bt == TY_ANY) {
                if (s->c) E(s, "리스트 항목은 [번호] 하나로 씁니다 (예: list[2] = 값;)");
                int it = ex(s->b, sc, ns);
                if (it == TY_STRING && (bt == TY_COMPOUND || bt == TY_ANY))
                    s->strKey = 1; /* c["이름"] = 값; — 있으면 바꾸고 없으면 [이름, 값] 을 덧붙임 */
                else if (it == TY_STRING) E(s->b, "이름으로 넣기 (\"이름\") 는 compound 에만 씁니다 — list 는 [번호]");
                else if (it == TY_ANY) s->b->chk = TY_INT;
                else if (it == TY_FLOAT && s->b->anyInt) toInt(s->b);
                else if (it != TY_INT && it != TY_BIT)
                    E(s->b, "리스트 번호는 int 여야 합니다 (받은 형식: %s)", tyTxt(it, s->b));
                if (bt == TY_COMPOUND || bt == TY_ANY) compMark(s->expr, sc, ns);
                int vt = ex(s->expr, sc, ns);
                if (bt == TY_ANY) s->anyBase = 1;
                else itemOk(s->expr, vt, bt == TY_COMPOUND);
                s->isList = 1;
                return;
            }
            if (bt == TY_MATRIX && !s->c) E(s, "행렬 성분은 [행, 열] 두 번호로 씁니다 (예: m[1, 2] = 값;)");
            if (bt != TY_MATRIX)
                E(s, "[행, 열] 은 행렬에만 쓸 수 있습니다 ('%s' 은(는) %s)",
                  s->a->name   ? s->a->name
                  : s->a->prop ? s->a->prop
                               : "?",
                  ty_name(bt));
            idxCheck(s, sc, ns, s->a->hasDims ? s->a->dims : NULL);
            int t = ex(s->expr, sc, ns);
            if (!isNumA(s->expr, t, 0))
                E(s->expr, "행렬 성분에는 숫자(float)만 넣을 수 있습니다 (받은 형식: %s)", tyTxt(t, s->expr));
            return;
        }
        case N_FASSIGN: { /* 값.필드 = 식; */
            curLine = s->line;
            int t = ex(s->a, sc, ns);
            if (s->a->k != N_FIELD) E(s, "'=' 앞에는 변수 · 필드가 옵니다 (예: hero.hp = 10;)");
            fieldRoot(s->a);
            capROroot(s->a);
            if (isL(t) && s->expr->k == N_MAT) {
                s->expr->asList = 1;
                s->expr->comp = t == TY_COMPOUND;
            }
            int vt = ex(s->expr, sc, ns);
            char w[160];
            snprintf(w, sizeof w, "필드 '%s'", s->a->name);
            if (t == TY_MATRIX) needMat(s->expr, vt, s->a->dims, w);
            else if (!fit(s->expr, vt, t)) E(s, "%s 값을 %s %s 에 넣을 수 없습니다", tyTxt(vt, s->expr), ty_name(t), w);
            s->ty = t;
            return;
        }
        case N_TYPE: { /* 필드의 기본값: 상수 · 다른 타입 만들기만 (변수 · 함수 없이) */
            for (int q = 0; q < s->fields.n; q++) {
                Node *f = s->fields.v[q];
                if (!f->expr) continue;
                constOnly(f->expr);
                if (isL(f->ty) && f->expr->k == N_MAT) {
                    f->expr->asList = 1;
                    f->expr->comp = f->ty == TY_COMPOUND;
                }
                InfoMap *none = im_new();
                InfoMap *sc1[1] = {none};
                int t = ex(f->expr, sc1, 1);
                char w[160];
                snprintf(w, sizeof w, "%s 의 필드 %s", s->name, f->name);
                if (f->ty == TY_MATRIX) needMat(f->expr, t, f->dims, w);
                else if (!fit(f->expr, t, f->ty))
                    E(f, "%s 값을 %s %s 의 기본값으로 쓸 수 없습니다", tyTxt(t, f->expr), ty_name(f->ty), w);
            }
            return;
        }
        case N_OASSIGN: {
            Node *tg = s->a;
            if (tg->k == N_OBJPROP && tg->key >= K_ANIM && tg->id) animVar(tg);
            if (tg->k == N_OBJVAR) {
                int i = ex(tg, sc, ns);
                if (isL(i) && s->expr->k == N_MAT) {
                    s->expr->asList = 1;
                    s->expr->comp = i == TY_COMPOUND;
                }
                if (i == TY_LIST && s->expr->k == N_CALL) s->expr->splitOK = 1;
                int t = ex(s->expr, sc, ns);
                char w[160];
                snprintf(w, sizeof w, "obj.%s.%s", tg->id, tg->name);
                if (i == TY_MATRIX) needMat(s->expr, t, tg->dims, w);
                else if (!fit(s->expr, t, i))
                    E(s, "%s 값을 %s 변수 obj.%s.%s 에 넣을 수 없습니다", tyTxt(t, s->expr), ty_name(i), tg->id,
                      tg->name);
                return;
            }
            ex(tg, sc, ns);
            int t = ex(s->expr, sc, ns);
            char on[160];
            if (tg->id) snprintf(on, sizeof on, "obj.%s.%s", tg->id, tg->prop);
            else snprintf(on, sizeof on, "obj.%s", tg->prop);
            if (tg->key == K_TRIGID || tg->key == K_ISCOL || tg->key == K_COLID || tg->key == K_ANGLE ||
                tg->key == K_WPC || tg->key == K_ANIM || tg->key == K_ANIMEND ||
                (tg->key >= K_COLOID && tg->key <= K_COLPZ))
                E(s, "%s 은(는) 읽기 전용입니다", on);
            if (tg->key == K_ZPOS || tg->key == K_ZSCALE || tg->key == K_ZVEL ||
                (tg->key >= K_ROTX && tg->key <= K_ROTZ)) {
                if (!fit(s->expr, t, TY_FLOAT))
                    E(s->expr, "%s 에는 수를 넣습니다 (받은 형식: %s)", on, tyTxt(t, s->expr));
                return;
            }
            if (tg->key == K_ISTRIG || tg->key == K_WSQ || tg->key == K_WSB || tg->key == K_WDF) {
                if (!fit(s->expr, t, TY_BIT))
                    E(s->expr, "%s 에는 bit(0 · 1)를 넣습니다 (받은 형식: %s)", on, tyTxt(t, s->expr));
            } else if (tg->key == K_COLOR) colorCheck(s->expr, t, on);
            else if (tg->key == K_TEXT) {
                if (!fit(s->expr, t, TY_STRING)) E(s->expr, "%s 에는 문자열이 필요합니다 (숫자는 \"\" + 값 으로)", on);
            } else {
                int d[2] = {1, 2};
                needMat(s->expr, t, d, on);
            }
            return;
        }
        case N_IF: {
            if (s->isTry) { /* 안의 break · continue 는 바깥 것 그대로 */
                InfoMap **st = jb_alloc(sizeof(InfoMap *) * (ns + 1));
                memcpy(st, sc, sizeof(InfoMap *) * ns);
                ex(s->expr, sc, ns);
                st[ns] = im_new();
                body(&s->then, st, ns + 1, cs, ncs);
                st[ns] = im_new();
                if (s->name) {
                    Info *i = info_new(s->name, TY_STRING, NULL);
                    i->kind = VK_LOCAL;
                    i->mod = M->name;
                    i->runK = runK;
                    im_set(st[ns], i);
                }
                body(&s->els, st, ns + 1, cs, ncs);
                free(st);
                return;
            }
            Node *head = chainHead ? chainHead : s;
            int t = ex(s->expr, sc, ns);
            if (t == TY_ANY) s->expr->chk = TY_FLOAT;
            if (t == TY_STRING || t == TY_MATRIX || isL(t))
                E(s->expr, "조건에는 %s을 쓸 수 없습니다", t == TY_STRING ? "문자열" : isL(t) ? "리스트" : "행렬");
            CS *ncs2 = jb_alloc(sizeof(CS) * (ncs + 1));
            if (ncs) memcpy(ncs2, cs, sizeof(CS) * ncs);
            ncs2[ncs].kind = 0;
            ncs2[ncs].node = head;
            InfoMap **sc2 = jb_alloc(sizeof(InfoMap *) * (ns + 1));
            memcpy(sc2, sc, sizeof(InfoMap *) * ns);
            sc2[ns] = im_new();
            body(&s->then, sc2, ns + 1, ncs2, ncs + 1);
            if (s->hasEls) {
                if (s->elseIf) stmt(s->els.v[0], sc, ns, cs, ncs, head);
                else {
                    sc2[ns] = im_new();
                    body(&s->els, sc2, ns + 1, ncs2, ncs + 1);
                }
            }
            free(ncs2);
            free(sc2);
            return;
        }
        case N_LOOP: {
            if (s->a) { /* loop [for (횟수)] */
                int t = ex(s->a, sc, ns);
                if (t == TY_ANY) s->a->chk = TY_INT;
                else if (!isNum(t))
                    E(s->a, "loop [for (횟수)] 의 횟수는 숫자여야 합니다 (받은 형식: %s)", tyTxt(t, s->a));
            }
            if (s->ms) {
                int t = ex(s->ms, sc, ns);
                if (t == TY_ANY) s->ms->chk = TY_INT;
                else if (!isNum(t)) E(s->ms, "loop for 의 시간(ms)은 숫자여야 합니다 (받은 형식: %s)", tyTxt(t, s->ms));
            }
            if (s->expr) {
                int t = ex(s->expr, sc, ns);
                if (t == TY_ANY) s->expr->chk = TY_FLOAT;
                if (t == TY_STRING || t == TY_MATRIX || isL(t))
                    E(s->expr, "조건에는 %s을 쓸 수 없습니다", t == TY_STRING ? "문자열" : isL(t) ? "리스트" : "행렬");
            }
            CS *ncs2 = jb_alloc(sizeof(CS) * (ncs + 1));
            if (ncs) memcpy(ncs2, cs, sizeof(CS) * ncs);
            ncs2[ncs].kind = 1;
            ncs2[ncs].node = s;
            InfoMap **sc2 = jb_alloc(sizeof(InfoMap *) * (ns + 1));
            memcpy(sc2, sc, sizeof(InfoMap *) * ns);
            sc2[ns] = im_new();
            body(&s->body, sc2, ns + 1, ncs2, ncs + 1);
            free(ncs2);
            free(sc2);
            return;
        }
        case N_RUN: {
            runK = runN++;
            InfoMap **sc2 = jb_alloc(sizeof(InfoMap *) * (ns + 1));
            memcpy(sc2, sc, sizeof(InfoMap *) * ns);
            sc2[ns] = im_new();
            body(&s->body, sc2, ns + 1, NULL, 0);
            free(sc2);
            runK = -1;
            return;
        }
        case N_CALL:
            call(s, sc, ns, cs, ncs);
            if (s->asInfo && ty_has_fn(s->asInfo->ty))
                EL(s->asLine ? s->asLine : s->line,
                   "함수 값 (또는 함수 필드가 있는 타입) 은 as 로 받을 수 없습니다 — 저장 · 전송 · 파일에서 오는 값은 데이터라서");
            return;
    }
}

static void body(NodeList *l, InfoMap **sc, int ns, CS *cs, int ncs) {
    for (int i = 0; i < l->n; i++) stmt(l->v[i], sc, ns, cs, ncs, NULL);
}

/* 익명 함수: 매개변수 + 파일 변수만 보고 검사 (바깥 run · 함수의 변수는 못 씀 — 클로저 없음) → 함수 값 (N_FNREF) */
static void recTy(const char *file, int line, const char *nm, int *ty);
static void recWalk(NodeList *l, const char *file);

static void lambdaCheck(Node *e, InfoMap **sc, int ns) {
    Node *f = e->a;
    if (f->tyName && !f->retTy) recTy(M->file, f->line, f->tyName, &f->retTy);
    for (int q = 0; q < f->nparams; q++)
        if (f->params[q].tyName && !f->params[q].ty) recTy(M->file, f->line, f->params[q].tyName, &f->params[q].ty);
    recWalk(&f->body, M->file);
    InfoMap *fs = im_new();
    for (int q = 0; q < f->nparams; q++) {
        Param *p = &f->params[q];
        if (im_get(fs, p->name)) E(e, "매개변수 '%s' 이(가) 중복되었습니다", p->name);
        fnClash(e, p->name, p->ty);
        Info *in = info_new(p->name, p->ty, p->ty == TY_MATRIX ? p->dims : NULL);
        in->kind = VK_LOCAL;
        in->mod = M->name;
        in->param = 1;
        p->info = in;
        im_set(fs, in);
    }
    Node *pFn = curFn;
    int pRun = runK, pObj = objCtx;
    LamCtx L;
    memset(&L, 0, sizeof L);
    L.f = f;
    L.caps = im_new();
    L.parent = LAM;
    /* 바깥 범위 (파일 변수 sc[0] 은 빼고 — 원래 함께 씀) */
    L.outer = jb_alloc(sizeof(InfoMap *) * (ns + 1));
    for (int i = 1; i < ns; i++) L.outer[L.nouter++] = sc[i];
    f->ncap = 0;
    LamCtx *pL = LAM;
    LAM = &L;
    curLine = f->line;
    for (int q = 0; q < f->nref; q++) { /* ref(이름): 바깥 (run · 함수) 의 변수여야 함 */
        if (im_get(fs, f->refN[q])) E(e, "ref(%s): 매개변수는 ref 로 붙잡지 않습니다", f->refN[q]);
        if (!lamCap(&L, f->refN[q])) {
            if (ns > 0 && im_get(sc[0], f->refN[q]))
                E(e, "ref(%s): 파일 변수 (맨 위 var) 는 원래 함께 씀 — ref 가 필요 없습니다", f->refN[q]);
            E(e, "ref(%s): 바깥 (run · 함수) 에 그런 변수가 없습니다", f->refN[q]);
        }
    }
    curFn = f;
    runK = -1;
    objCtx = 0;
    InfoMap *sc2[2] = {sc[0], fs};
    body(&f->body, sc2, 2, NULL, 0);
    LAM = pL;
    curFn = pFn;
    runK = pRun;
    objCtx = pObj;
    free(L.outer);
    fnRefNode(e, M, f);
}

void jb_check(Module *mod) {
    M = mod;
    runK = -1;
    runN = 0;
    curFn = NULL;
    objCtx = 0;
    mod->globals = im_new();
    int runs = 0;
    for (int i = 0; i < mod->ast.n; i++) {
        Node *s = mod->ast.v[i];
        if (s->k == N_FUNC && !mod->funcsDone) {
            if (mod_func(mod, s->name)) E(s, "함수 '%s' 이(가) 중복 정의되었습니다", s->name);
            mod->funcs = jb_realloc(mod->funcs, sizeof(Node *) * (mod->nfuncs + 1));
            mod->funcs[mod->nfuncs++] = s;
        } else if (s->k == N_RUN) runs++;
        if (s->k == N_FUNC && s->atStart) runs++;
    }
    mod->funcsDone = 1;
    if (!mod->isLib && runs == 0 && !mod->bound && !mod->sceneBound)
        jb_fail(mod->file, 1, "run{ } 블록이 없습니다 — 실행할 코드는 run{ ... } 안에 써야 합니다");
    InfoMap *gs = mod->globals;
    /* jaw.extends: 부모 파일의 변수를 물려받음 (내가 같은 형식으로 다시 선언하면 내 값) */
    if (mod->ext && mod->ext->globals)
        for (int i = 0; i < mod->ext->globals->n; i++) {
            Info *pi = mod->ext->globals->v[i];
            Info *c = info_new(pi->name, pi->ty, pi->hasDims ? pi->dims : NULL);
            c->kind = pi->kind;
            c->mod = pi->mod;
            c->runK = -1;
            c->file = pi->file;
            c->line = pi->line;
            c->inh = 1;
            im_set(gs, c);
        }
    for (int i = 0; i < mod->ast.n; i++) {
        Node *s = mod->ast.v[i];
        if (s->k == N_FUNC) {
            InfoMap *fs = im_new();
            for (int q = 0; q < s->nparams; q++) {
                Param *p = &s->params[q];
                if (im_get(fs, p->name)) E(s, "매개변수 '%s' 이(가) 중복되었습니다", p->name);
                fnClash(s, p->name, p->ty);
                Info *in = info_new(p->name, p->ty, p->ty == TY_MATRIX ? p->dims : NULL);
                in->kind = VK_LOCAL;
                in->mod = mod->name;
                in->param = 1;
                p->info = in;
                im_set(fs, in);
            }
            curFn = s;
            InfoMap *sc[2] = {gs, fs};
            body(&s->body, sc, 2, NULL, 0);
            curFn = NULL;
        } else {
            InfoMap *sc[1] = {gs};
            stmt(s, sc, 1, NULL, 0, NULL);
        }
    }
}
