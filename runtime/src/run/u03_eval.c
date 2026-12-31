/* run/u03_eval.c — 식 계산 (ev · ev_ref)
 * run.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
static Value *keyOf(List *L, const char *k) {
    for (int i = 0; i < L->n; i++) {
        Value *it = &L->items[i];
        if (it->k == V_LIST && it->u.l->n >= 2 && it->u.l->items[0].k == V_STR && !strcmp(it->u.l->items[0].u.s, k))
            return &it->u.l->items[1];
    }
    return NULL;
}

static Value *keyNeed(List *L, const char *k, Node *n) {
    Value *v = keyOf(L, k);
    if (!v) RT(n, "\"%s\" 이(가) 없습니다 — compound 에 [\"%s\", 값] 짝이 없음", k, k);
    return v;
}

static int lix(double i, List *L, Node *n, int extra) {
    int len = L->n + extra;
    if (!len) RT(n, "리스트가 비어 있습니다");
    if (!(i >= 1 && i <= len)) {
        char *s = fmt_any(v_num(i));
        RT(n, "리스트 번호 %s 이(가) 범위(1~%d)를 벗어났습니다", s, len);
    }
    return (int)i - 1;
}

#define ROWMAT(L) \
    ((L)->k == V_MAT && (L)->u.m->r == 1) /* 숫자만 든 줄 [1, 2, 3] 은 행렬로 들어 있음 → 번호 하나로도 읽고 씀 */

static int rmix(double i, Mat *m, Node *n) {
    if (!(i >= 1 && i <= m->c)) {
        char *s = fmt_any(v_num(i));
        RT(n, "리스트 번호 %s 이(가) 범위(1~%d)를 벗어났습니다", s, m->c);
    }
    return (int)i - 1;
}

static int ix(double v, int n, const char *w, Node *node) {
    if (!(v >= 1 && v <= n)) {
        char *s = fmt_any(v_num(v));
        RT(node, "행렬의 %s 번호 %s 이(가) 범위(1~%d)를 벗어났습니다", w, s, n);
    }
    return (int)v - 1;
}

static inline int numTy(int t) { return t == TY_INT || t == TY_FLOAT || t == TY_BIT; }

double evn(Node *e, Env *env);

/* 식의 글자 모양 (fmt_val(chkd(ev(n))) 와 같음) — 글자 그대로 · 글자 변수는 복사 없이 (borrow = 1) · *own = 지울 것
 * (없으면 NULL) */
static const char *sView(Node *n, Env *env, char **own, int borrow) {
    *own = NULL;
    if (!n->chk && n->k == N_STR) return n->str;
    if (!n->chk && borrow && n->k == N_ID && n->ty == TY_STRING) {
        Value *r = ev_ref(n, env);
        if (r && r->k == V_STR) return r->u.s;
    }
    if (!n->chk && numTy(n->ty)) {
        double x = evn(n, env);
        return *own = fmt_val(v_num(x), n->ty);
    }
    Value v = chkd(ev(n, env), n);
    *own = fmt_val(v, n->ty);
    v_free(&v);
    return *own;
}

static double binNum(Node *e, double x, double y);

/* 숫자 식은 값을 만들지 않고 바로 (변수는 복사 없이 읽음) — 결과는 ev 와 같음 */
double evn(Node *e, Env *env) {
    switch (e->k) {
        case N_NUM: return e->num;
        case N_ID:
            if (!e->chk) {
                Slot *s = slot_of(e->info, e->name, env, e);
                if (s->v.k == V_NUM) return s->v.u.n;
            }
            break;
        case N_BIN:
            if (e->ty != TY_ANY && e->op != '&' && e->op != '|' && numTy(e->a->ty) && numTy(e->b->ty) && !e->a->chk &&
                !e->b->chk && !e->chk) {
                double x = evn(e->a, env), y = evn(e->b, env);
                return binNum(e, x, y);
            }
            break;
    }
    Value v = ev(e, env);
    double r = v.k == V_NUM ? v.u.n : (v_free(&v), NAN);
    return r;
}

char *evs(Node *e, Env *env) {
    Value v = ev(e, env);
    if (v.k == V_STR) return v.u.s;
    char *s = fmt_any(v);
    v_free(&v);
    return s;
}

static Env *envRoot(Env *e) {
    while (e->p) e = e->p;
    return e;
}

static Value callValue(Node *c, Env *env);

/* 함수 값: 라이브러리 함수는 그 라이브러리 변수 위 · .jb 의 함수는 값을 만든 자리의 파일 (오브젝트) 변수 위 (직접
 * 부른 것과 같음) */
/* 클로저 = 붙잡은 칸 (그 위 = 파일 · 라이브러리) */
static Env *fnEnv(const FnRef *R, Env *caller) {
    return R->rc > 0 ? (Env *)R->env : R->mod->isLib ? lib_env(R->mod->name) : R->env ? (Env *)R->env : envRoot(caller);
}

/* 클로저 만들기: 붙잡은 칸 = 새 환경 (위 = 파일 · 라이브러리) · 값 복사는 제 칸 · ref 는 바깥 칸을 그대로 (그 환경을
 * 붙잡아 둠) */
static Slot *slotWhere(Env *e, const char *n, Env **owner) {
    for (; e; e = e->p)
        for (int i = e->n - 1; i >= 0; i--)
            if (e->s[i]->name == n) {
                *owner = e;
                return e->s[i];
            }
    return NULL;
}

static void cloFree(FnRef *r);

static Value cloMake(Node *e, Env *env) {
    JB_CLO_FREE = cloFree;
    Node *f = e->tdef;
    Env *base = e->tmod->isLib ? lib_env(e->tmod->name) : envRoot(env);
    Env *ce = env_new(base);
    ce->tk = NULL;
    for (int i = 0; i < f->ncap; i++)
        if (!f->capRef[i]) {
            Env *ow;
            Slot *s = slotWhere(env, f->capN[i], &ow);
            if (!s) RT(e, "익명 함수가 붙잡을 바깥 변수 '%s' 를 찾지 못했습니다", f->capN[i]);
            env_def(ce, f->capN[i], s->ty, s->dims, v_copy(s->v));
        }
    int np = 0;
    void **pins = NULL;
    for (int i = 0; i < f->ncap; i++)
        if (f->capRef[i]) {
            Env *ow;
            Slot *s = slotWhere(env, f->capN[i], &ow);
            if (!s) RT(e, "익명 함수가 ref 로 붙잡을 바깥 변수 '%s' 를 찾지 못했습니다", f->capN[i]);
            if (ce->n == ce->cap) {
                ce->cap = ce->cap ? ce->cap * 2 : 8;
                ce->s = jb_realloc(ce->s, sizeof(Slot *) * ce->cap);
            }
            ce->s[ce->n++] = s;
            s->pins++;
            (void)ow; /* 바깥 칸을 함께 씀 (ce->nalloc 밖 = 이 환경의 것이 아님) */
            pins = jb_realloc(pins, sizeof(void *) * (np + 1));
            pins[np++] = s;
        }
    Value v;
    v.k = V_FN;
    v.u.n = fn_clo(f, e->tmod, ce, e->ty, pins, np);
    return v;
}

static void cloFree(FnRef *r) { /* fn_release 가 rc 0 에서 부름 */
    Env *ce = r->env;
    if (ce) {
        for (int i = 0; i < ce->nalloc && i < ce->n; i++) v_free(&ce->s[i]->v);
        for (int i = 0; i < ce->nalloc; i++) free(ce->s[i]);
        free(ce->s);
        free(ce);
    }
    /* 마지막 클로저가 놓으면 그 칸도 */
    for (int i = 0; i < r->npins; i++) {
        Slot *s = r->pins[i];
        if (--s->pins == 0 && s->orphan) {
            v_free(&s->v);
            free(s);
        }
    }
    free(r->pins);
}

static void fnBind(Value *v, Env *env) { /* 타입 필드의 기본값 (환경 없이 만든 .jb 함수 값) → 이 자리의 파일 */
    if (!env) return;
    if (v->k == V_FN) {
        int i = (int)v->u.n;
        if (i >= 0 && !JB_FNS[i].env && !JB_FNS[i].obj && !JB_FNS[i].mod->isLib) {
            Node *d = JB_FNS[i].def;
            Module *m = JB_FNS[i].mod;
            int sg = JB_FNS[i].sig;
            v->u.n = fn_ref(d, m, envRoot(env), sg, NULL);
        }
        return;
    }
    if (v->k == V_LIST && v->u.l->rec)
        for (int q = 0; q < v->u.l->n; q++) fnBind(&v->u.l->items[q], env);
}

static int fnvRun(Node *c, Env *env, Value *out);
static int methCall(Node *c, Env *env, Value *out);
static int loadedCall(Node *c, Module *m, Node *def, Env *env);

/* 복사하지 않고 읽기 — 변수 · 라이브러리 변수 · obj.id.변수 · 리스트 항목 */
Value *ev_ref(Node *e, Env *env) {
    switch (e->k) {
        case N_ID: return &slot_of(e->info, e->name, env, e)->v;
        case N_OBJVAR: return &gfx_ovslot(e, env)->v;
        case N_MEMBER:
            if (e->lnode || e->target == M_CAN || e->target == M_DIS || e->target == M_EXT || e->target == M_JAW)
                return NULL;
            if (e->info && e->info->kind == VK_PUBLIC) return &env_get(PUB, e->name)->v;
            {
                Env *le = lib_env(e->info->mod);
                Slot *s = le ? env_own(le, e->name) : NULL;
                return s ? &s->v : NULL;
            }
        case N_FIELD: {
            Value *L = ev_ref(e->a, env);
            return L ? &L->u.l->items[e->fld] : NULL;
        } /* */
        case N_IDX:
            if (!e->c) {
                Value *L = ev_ref(e->a, env);
                if (!L) return NULL;
                if (e->anyBase && ROWMAT(L) && !e->strKey) return NULL;
                if (e->anyBase && L->k != V_LIST) {
                    char *k = kind_txt(*L);
                    RT(e, "[번호] 는 리스트 · compound 에만 쓸 수 있습니다 (값: %s)", k);
                }
                if (e->chk) return NULL; /* 확인이 필요하면 복사본으로 */
                if (e->strKey) {
                    char *k = evs(e->b, env);
                    L = ev_ref(e->a, env);
                    Value *r = keyNeed(L->u.l, k, e);
                    free(k);
                    return r;
                }
                double i = evn(e->b, env);
                L = ev_ref(e->a, env);
                return &L->u.l->items[lix(i, L->u.l, e, 0)];
            }
            return NULL;
    }
    return NULL;
}

Value *ev_refw(Node *e, Env *env) { /* 쓰기용 ev_ref: 지나가는 리스트마다 l_mut (나눠 쓰면 이 변수 것만 복사) */
    switch (e->k) {
        case N_FIELD: {
            Value *L = ev_refw(e->a, env);
            if (!L) return NULL;
            l_mut(L);
            return &L->u.l->items[e->fld];
        }
        case N_IDX:
            if (!e->c) {
                Value *L = ev_refw(e->a, env);
                if (!L) return NULL;
                if (e->anyBase && ROWMAT(L) && !e->strKey) return NULL;
                if (e->anyBase && L->k != V_LIST) {
                    char *k = kind_txt(*L);
                    RT(e, "[번호] 는 리스트 · compound 에만 쓸 수 있습니다 (값: %s)", k);
                }
                if (e->chk) return NULL;
                if (e->strKey) {
                    char *k = evs(e->b, env);
                    L = ev_refw(e->a, env);
                    l_mut(L);
                    Value *r = keyNeed(L->u.l, k, e);
                    free(k);
                    return r;
                }
                double i = evn(e->b, env);
                L = ev_refw(e->a, env);
                l_mut(L);
                return &L->u.l->items[lix(i, L->u.l, e, 0)];
            }
            return NULL;
        default: return ev_ref(e, env);
    }
}

/* 숫자 두 개의 계산 — ev 의 N_BIN 아래쪽과 같은 규칙 (== · != 는 v_eq 의 숫자 비교와 같음) */
static double binNum(Node *e, double x, double y) {
    int isI = e->ty == TY_INT;
    switch (e->op) {
        case '+': return isI ? i32(x + y) : x + y;
        case '-': return isI ? i32(x - y) : x - y;
        case '*': return isI ? (double)(int32_t)((uint32_t)i32(x) * (uint32_t)i32(y)) : x * y;
        case '/':
            if (isI) {
                if (y == 0) RT(e, "0으로 나눌 수 없습니다");
                return i32(trunc(x / y));
            }
            return x / y;
        case '%':
            if (y == 0) RT(e, "0으로 나눈 나머지는 구할 수 없습니다");
            return fmod(x, y);
        case '<': return x < y;
        case '>': return x > y;
        case 'l': return x <= y;
        case 'g': return x >= y;
        case 'e': return x == y;
        case 'n': return x != y;
    }
    return 0;
}

/* (0.10.2) 전송 */
static char *tmTyNorm(const char *ty, const char *who);
static Value tmDecode(Node *e, const char *ty, const char *txt);

Value ev(Node *e, Env *env) {
    switch (e->k) {
        case N_NUM: return v_num(e->num);
        case N_STR: return v_str(e->str);
        case N_BOOL: return v_num(e->num ? 1 : 0);
        case N_ID: return v_copy(slot_of(e->info, e->name, env, e)->v);
        case N_DPART: { /* data.이름.getPart(시작, 끝) */
            Slot *sl = slot_of(e->info, e->name, env, e);
            if (e->str) { /* f64 · i32 · u8 · size — 번호 = 몇 번째 값 (바이트 = 번호 × 크기 · 그 기계의 바이트 차례) */
                Data *d = sl->v.u.dt;
                if (d == HOUSE) house_flush(); /* 집 버퍼를 직접 읽음: 고친 집 변수를 먼저 씀 */
                if (!strcmp(e->str, "size")) return v_num((double)d->n);
                int w = e->str[0] == 'f' ? 8 : e->str[0] == 'i' ? 4 : 1;
                double ix = dIdx(e->args.v[0], env);
                if (ix < 0 || (ix + 1) * w > (double)d->n)
                    RT(e, "data.%s.%s(%.0f): 번호가 범위 밖입니다 (0 ~ %zu)", e->name, e->str, ix,
                       d->n / w ? d->n / w - 1 : 0);
                size_t o = (size_t)ix * w;
                if (w == 8) {
                    double x;
                    memcpy(&x, d->b + o, 8);
                    return v_num(x);
                }
                if (w == 4) {
                    int32_t x;
                    memcpy(&x, d->b + o, 4);
                    return v_num(x);
                }
                return v_num(d->b[o]);
            }
            size_t n;
            int own;
            unsigned char *b = data_bytes(sl->v, &n, &own);
            size_t s0, e0;
            dRange(e, env, n, &s0, &e0);
            Value r = v_data(b + s0, e0 - s0);
            if (own) free(b);
            return r;
        }
        case N_MAT: {
            if (e->asList) {
                Value l = v_list(e->comp);
                for (int i = 0; i < e->args.n; i++) list_push(l.u.l, v_own(ev(e->args.v[i], env)));
                return l;
            }
            Value m = v_mat(e->dims[0], e->dims[1]);
            if (e->dynMat) { /* 항목의 형식을 이제 앎: 모두 숫자 = 행렬 · 하나라도 아니면 compound */
                Value l = v_list(1);
                int num = 1;
                for (int i = 0; i < e->args.n; i++) {
                    Value x = ev(e->args.v[i], env);
                    if (x.k != V_NUM) num = 0;
                    list_push(l.u.l, v_own(x));
                }
                if (!num) {
                    v_free(&m);
                    return l;
                }
                for (int i = 0; i < e->args.n; i++) m.u.m->d[i] = l.u.l->items[i].u.n;
                v_free(&l);
                return m;
            }
            for (int i = 0; i < e->args.n; i++) {
                Value x = chkd(ev(e->args.v[i], env), e->args.v[i]);
                m.u.m->d[i] = x.k == V_NUM ? x.u.n : NAN;
                v_free(&x);
            }
            return m;
        }
        case N_IDX: {
            if (!e->c) {
                Value tmp;
                int own = 0;
                Value *L = ev_ref(e->a, env);
                if (!L) {
                    tmp = ev(e->a, env);
                    L = &tmp;
                    own = 1;
                }
                if (e->anyBase && ROWMAT(L) && !e->strKey) {
                    double i = evn(e->b, env);
                    if (!own) L = ev_ref(e->a, env);
                    double x = L->u.m->d[rmix(i, L->u.m, e)];
                    if (own) v_free(&tmp);
                    return chkd(v_num(x), e);
                }
                if (e->anyBase && L->k != V_LIST) {
                    char *k = kind_txt(*L);
                    RT(e, "[번호] 는 리스트 · compound 에만 쓸 수 있습니다 (값: %s)", k);
                }
                if (e->strKey) {
                    char *k = evs(e->b, env);
                    if (!own) L = ev_ref(e->a, env);
                    Value v = v_copy(*keyNeed(L->u.l, k, e));
                    free(k);
                    if (own) v_free(&tmp);
                    return chkd(v, e);
                }
                double i = evn(e->b, env);
                if (!own) {
                    L = ev_ref(e->a, env);
                }
                Value v = v_copy(L->u.l->items[lix(i, L->u.l, e, 0)]);
                if (own) v_free(&tmp);
                return chkd(v, e);
            }
            Value tmp;
            int own = 0;
            Value *m = NULL;
            int r = 0, cc = 0;
            double *d = NULL;
            if (e->a->k == N_OBJPROP) d = gfx_objmat(e->a, env, &r, &cc);
            else {
                m = ev_ref(e->a, env);
                if (!m) {
                    tmp = ev(e->a, env);
                    m = &tmp;
                    own = 1;
                }
                if (e->anyBase && m->k != V_MAT) {
                    char *k = kind_txt(*m);
                    RT(e, "[행, 열] 은 행렬에만 쓸 수 있습니다 (값: %s)", k);
                }
                d = m->u.m->d;
                r = m->u.m->r;
                cc = m->u.m->c;
            }
            double vi = evn(e->b, env), vj = evn(e->c, env);
            if (e->a->k == N_OBJPROP) d = gfx_objmat(e->a, env, &r, &cc);
            else if (!own) {
                m = ev_ref(e->a, env);
                d = m->u.m->d;
            }
            double v = d[ix(vi, r, "행", e) * cc + ix(vj, cc, "열", e)];
            if (own) v_free(&tmp);
            return v_num(v);
        }
        case N_FNREF: {
            if (e->tdef && e->tdef->ncap) return cloMake(e, env); /* 클로저 */
            /* 함수 이름 = 함수 값 */
            Value v;
            v.k = V_FN;
            v.u.n = fn_ref(e->tdef, e->tmod, e->tmod->isLib || e->fnObj || !env ? NULL : envRoot(env), e->ty, e->fnObj);
            return v;
        }
        case N_FIELD: { /* 값.필드 */
            Value *L = ev_ref(e->a, env);
            if (L) return v_copy(L->u.l->items[e->fld]);
            Value t = ev(e->a, env), r;
            if (t.u.l->rc > 0) r = v_copy(t.u.l->items[e->fld]);
            else {
                r = t.u.l->items[e->fld];
                t.u.l->items[e->fld] = v_num(0);
            }
            v_free(&t);
            return r;
        }
        case N_CALL: {
            if (e->recCtor) { /* 타입이름(필드 값, …) */
                if (e->strKey) { /* 타입이름(compound) — [이름, 값] 짝을 이름으로 */
                    Value c = ev(e->args.v[0], env), r;
                    if (!rec_from(c, e->recCtor, &r)) {
                        char *k = kind_txt(c);
                        RT(e,
                           "%s(…) — 이 값으로 %s 을(를) 만들 수 없습니다 (값: %s · 필드 이름과 형식이 맞는 [이름, 값] 짝이 필요)",
                           ty_name(e->recCtor), ty_name(e->recCtor), k);
                    }
                    v_free(&c);
                    fnBind(&r, env);
                    return r;
                }
                RecType *R = &JB_RECS[e->recCtor - TY_REC];
                Value r = rec_new(e->recCtor);
                for (int i = 0; i < e->args.n; i++) {
                    Value x = dcoD(chkd(ev(e->args.v[i], env), e->args.v[i]), R->f[i].ty, R->f[i].dims);
                    v_free(&r.u.l->items[i]);
                    r.u.l->items[i] = x;
                }
                fnBind(&r, env);
                return r;
            }
            /* 라이브러리 명령어의 돌려주는 값 */
            if (e->target == M_EXT) {
                Value r = v_num(0);
                ext_invoke(e, env, &r);
                return r;
            }
            if (e->lfind) {
                Value *L = ev_ref(e->lnode, env);
                Value x = ev(e->args.v[0], env);
                int r = 0;
                for (int i = 0; i < L->u.l->n; i++) {
                    Value y = L->u.l->items[i];
                    if (x.k == V_MAT || x.k == V_LIST || L->u.l->comp) {
                        if (v_eq(y, x)) {
                            r = i + 1;
                            break;
                        }
                    } else if (y.k == x.k && (x.k == V_NUM ? y.u.n == x.u.n : !strcmp(y.u.s, x.u.s))) {
                        r = i + 1;
                        break;
                    }
                }
                v_free(&x);
                return v_num(r);
            }
            if (e->canKey) {
                char *k = evs(e->args.v[0], env);
                int r = key_on(k);
                free(k);
                return v_num(r);
            }
            if (e->padQ) { /* jaw.isPadInput */
                char *k = evs(e->args.v[0], env);
                int b = pad_btn(k);
                double p = e->args.n > 1 ? evn(e->args.v[1], env) : 1;
                if (b < 0)
                    RT(e,
                       "게임패드에 버튼 '%s' 이(가) 없습니다 — a b x y lb rb lt rt up down left right start back ls rs 가운데 하나",
                       k);
                free(k);
                if (!(p >= 1 && p <= 4)) RT(e, "패드 번호는 1 ~ 4 입니다");
                return v_num(pad_down(b, (int)p));
            }
            if (e->storeQ) return store_query(e, env);
            if (e->pageQ) return page_query(e, env);
            if (e->peerQ) return peer_query(e, env);
            if (e->wakQ) return wak_query(e, env);
            if (e->flQ) return flu_query(e, env);
            if (e->traQ) return ter_query(e, env);
            if (e->inQ) return gfx_inb_query(e, env); /* can.input.id.text · done */
            if (e->sfQ) return sfk_query(e, env);
            if (e->kefQ) return kef_query(e, env);
            if (e->fileEx) {
                char *raw = evs(e->args.v[0], env);
                char *path = path_resolve(raw, e->file);
                free(raw);
                extern int rt_file_exists(const char *path);
                int r = path ? rt_file_exists(path) : 0;
                free(path);
                return v_num(r);
            }
            /* JSON 글자 → compound ({ } → 짝 · 맨 바깥이 배열이 아니면 [값]) */
            if (e->isStrf && !strcmp(e->name, "fromJson")) {
                char *t = evs(e->args.v[0], env);
                char *o = jb_obj_pairs(t);
                Value v;
                int ok = json_parse(o ? o : t, &v) > 0;
                free(o);
                if (!ok) {
                    char sh[48];
                    snprintf(sh, sizeof sh, "%.40s", t);
                    RT(e, "fromJson: JSON 이 아닙니다 (\"%s\")", sh);
                }
                free(t);
                if (v.k != V_LIST) {
                    Value l = v_list(1);
                    list_push(l.u.l, v);
                    v = l;
                }
                l_mut(&v);
                v.u.l->comp = 1;
                return v;
            }
            if (e->isStrf && !strcmp(e->name, "share")) { /* 공유 버퍼 — 0 으로 채운 고정 크기 · 16바이트 맞춤 */
                double n = evn(e->args.v[0], env);
                if (!(n >= 1 && n <= 1073741824))
                    RT(e, "share 의 크기는 1 ~ 1073741824 바이트 (1GB) 입니다 (받은 값: %.0f)", n);
                Value v = v_data_own(jb_calloc((size_t)n), (size_t)n);
                v.u.dt->shared = 1;
                return v;
            }
            if (e->isStrf && (!strcmp(e->name, "isTmed") || !strcmp(e->name, "TmCn"))) { /* 전송 받기 */
                char *id = evs(e->args.v[0], env);
                if (e->name[0] == 'i') {
                    Value v = v_num(jdh_jaw_tmed(id));
                    free(id);
                    return v;
                }
                if (e->args.n == 2) {
                    const char *ty = e->args.v[1]->str;
                    char *w = tmTyNorm(ty, "TmCn"), sh[80];
                    const char *have = jdh_jaw_tmty(id);
                    snprintf(sh, sizeof sh, "%.70s", id);
                    if (!*have) {
                        free(id);
                        free(w);
                        RT(e, "TmCn(\"%s\"): 아직 온 것이 없습니다 (jaw.isTmed 로 먼저 확인)", sh);
                    }
                    if (strcmp(have, w)) {
                        char hv[40];
                        snprintf(hv, sizeof hv, "%s", have);
                        free(id);
                        RT(e, "TmCn(\"%s\"): %s 로 왔습니다 (%s 로 받으려 함)", sh, hv, w);
                    }
                    const char *txt = jdh_jaw_tmcn(id, w);
                    free(id);
                    Value v = tmDecode(e, w, txt);
                    free(w);
                    return v;
                }
                Value v = v_str(jdh_jaw_tmcn(id, NULL));
                free(id);
                return v;
            }
            if (e->isStrf && !strcmp(e->name, "runId")) return v_str(rt_run_self(env)); /* 지금 run 의 id */
            if (e->isStrf &&
                !strcmp(
                    e->name,
                    "runState")) { /* jaw.runState("id" · "id.오브젝트") — 0 돎 · 1 얼림 · 2 끝남 (끊김 · 끝까지 감 · 아직 시작 안 함) */
                char *id = evs(e->args.v[0], env);
                if (strchr(id, '.') && !runDisOk(e->file)) {
                    free(id);
                    RT(e, "runState: \"run.오브젝트\" 꼴은 Use DisPlayer (또는 obJector) 가 있는 파일에서만 씁니다");
                }
                int r = rt_run_ctl(id, 3);
                if (r < 0) {
                    char sh[80];
                    snprintf(sh, sizeof sh, "%.70s", id);
                    free(id);
                    RT(e, "runState: \"%s\" 라는 id 의 run 이 없습니다", sh);
                }
                free(id);
                return v_num(r);
            }
            if (e->isStrf && !strcmp(e->name, "randomToken")) {
                double n = evn(e->args.v[0], env);
                if (!(n >= 1 && n <= 1024)) RT(e, "randomToken 의 글자 수는 1 ~ 1024 입니다 (받은 값: %d)", (int)n);
                return v_strown(jb_rand_token((int)n));
            }
            if (e->isStrf) {
                Value a[3];
                for (int i = 0; i < e->args.n; i++) a[i] = chkd(ev(e->args.v[i], env), e->args.v[i]);
                Value r = strf_call(e->name, a);
                for (int i = 0; i < e->args.n; i++) v_free(&a[i]);
                return r;
            }
            if (e->target == M_FNV) {
                Value out;
                fnvRun(e, env, &out);
                return out;
            }
            if (!e->isMath) return callValue(e, env);
            double xs[2] = {0, 0};
            for (int i = 0; i < e->args.n; i++) xs[i] = evn(e->args.v[i], env);
            double v = math_call(e->name, xs);
            if (!isfinite(v)) {
                char b[256] = "";
                for (int i = 0; i < e->args.n; i++) {
                    char *s = fmt_float(xs[i]);
                    if (i) strcat(b, ", ");
                    strncat(b, s, 60);
                    free(s);
                }
                RT(e, "%s(%s) 은(는) 계산할 수 없습니다 (범위를 벗어난 값)", e->name, b);
            }
            return v_num(e->ty == TY_INT ? i32(v) : v);
        }
        case N_OBJPROP:
        case N_OBJKEEP:
        case N_CANOBJ: return gfx_value(e, env);
        case N_OBJVAR: return v_copy(gfx_ovslot(e, env)->v);
        case N_MEMBER:
            if (e->lnode) return v_num(ev_ref(e->lnode, env)->u.l->n);
            if (e->target == M_CAN || e->target == M_DIS) return gfx_value(e, env);
            if (e->target == M_EXT) return ext_value(e);
            if (e->target == M_JAW && e->key >= 200) return lm_value(e->key - 200); /* lm.on … (locmitt.c) */
            if (e->target == M_JAW && e->key >= 100) return rt_debug_value(jb_in(e->lib), e->key - 100);
            if (e->target == M_JAW && e->key == 10) return v_strown(ti_text()); /* jaw.inputText */
            if (e->target == M_JAW && e->key == 11) return v_num(ti_done()); /* jaw.inputDone */
            /* pj.viewingX · viewingY · pcdX · pcdY */
            if (e->target == M_JAW && e->key >= 14 && e->key <= 17) return v_num(pg_view(e->key - 14));
            if (e->target == M_JAW && e->key == 13) return v_str(jaw_lang()); /* jaw.Lang */
            /* jaw.pad.LX … on · jaw.pad2 … pad4 */
            if (e->target == M_JAW && e->key >= 30 && e->key < 58) return v_num(pad_value(e->key - 30));
            /* jaw.hasInputPermit */
            if (e->target == M_JAW && e->key == 21) {
                extern int comp_permit(void);
                return v_num(comp_permit());
            }
            /* jaw.exFile */
            if (e->target == M_JAW && e->key == 20) {
                extern const char *jb_exfile(void);
                return v_str(jb_exfile());
            }
            if (e->target == M_JAW && e->key == 19) return v_num(OPX_SHADER); /* opx.isShader */
            /* jaw.maxCore */
            if (e->target == M_JAW && e->key == 18) {
                extern int jb_max_core(void);
                return v_num(jb_max_core());
            }
            /* jook.isColRotEnabled */
            if (e->target == M_JAW && e->key == 12) {
                extern int gfx_jook_rot(void);
                return v_num(gfx_jook_rot());
            }
            if (e->target == M_JAW) return v_num(jaw_now(e->key));
            if (e->info && e->info->kind == VK_PUBLIC) return v_copy(env_get(PUB, e->name)->v);
            {
                Env *le = lib_env(e->info->mod);
                Slot *s = le ? env_own(le, e->name) : NULL;
                if (!s) RT(e, "라이브러리 변수 '%s' 이(가) 아직 없습니다", e->name);
                return v_copy(s->v);
            }
        case N_UN: {
            Value v = chkd(ev(e->a, env), e->a);
            double x = v.k == V_NUM ? v.u.n : NAN;
            v_free(&v);
            if (e->op == '!') return v_num(x == 0 ? 1 : 0);
            return v_num(e->ty == TY_INT ? i32(-x) : -x);
        }
        case N_BIN: {
            int op = e->op;
            if (e->ty == TY_ANY) {
                Value a = chkd(ev(e->a, env), e->a), b = chkd(ev(e->b, env), e->b), v;
                if (a.k == V_STR || b.k == V_STR) {
                    char *x = fmt_val(a, e->a->ty), *y = fmt_val(b, e->b->ty);
                    v = v_strown(jb_fmt("%s%s", x, y));
                    free(x);
                    free(y);
                } else if (a.k != V_NUM || b.k != V_NUM)
                    RT(e, "행렬 · 리스트 항목에는 '+' 를 쓸 수 없습니다 (문자열과 이어 붙이기만 됨)");
                else v = v_num(a.u.n + b.u.n);
                v_free(&a);
                v_free(&b);
                return chkd(v, e);
            }
            if (op == '&') {
                double a = evn(e->a, env);
                if (a == 0) return v_num(0);
                return v_num(evn(e->b, env) != 0);
            }
            if (op == '|') {
                double a = evn(e->a, env);
                if (a != 0) return v_num(1);
                return v_num(evn(e->b, env) != 0);
            }
            /* 숫자끼리: 복사 없이 */
            if (numTy(e->a->ty) && numTy(e->b->ty) && !e->a->chk && !e->b->chk) {
                double x = evn(e->a, env), y = evn(e->b, env);
                return v_num(binNum(e, x, y));
            }
            /* 글자: 변수 · 글자 그대로는 복사 없이 */
            if ((op == '+' && e->ty == TY_STRING) ||
                ((op == 'e' || op == 'n') && e->a->ty == TY_STRING && e->b->ty == TY_STRING)) {
                /* 오른쪽이 왼쪽 변수를 바꿀 수 없을 때만 왼쪽을 빌려 씀 */
                char *oa, *ob;
                int safe = e->b->k == N_STR || e->b->k == N_NUM || e->b->k == N_ID;
                const char *x = sView(e->a, env, &oa, safe), *y = sView(e->b, env, &ob, 1);
                Value r;
                if (op == '+') {
                    size_t lx = strlen(x), ly = strlen(y);
                    char *t = jb_alloc(lx + ly + 1);
                    memcpy(t, x, lx);
                    memcpy(t + lx, y, ly + 1);
                    r = v_strown(t);
                } else {
                    int q = !strcmp(x, y);
                    r = v_num(op == 'e' ? q : !q);
                }
                free(oa);
                free(ob);
                return r;
            }
            Value a = chkd(ev(e->a, env), e->a), b = chkd(ev(e->b, env), e->b);
            int isI = e->ty == TY_INT;
            Value r;
            if (op == '+' && e->ty == TY_STRING) {
                char *x = fmt_val(a, e->a->ty), *y = fmt_val(b, e->b->ty);
                size_t lx = strlen(x), ly = strlen(y);
                char *s = jb_alloc(lx + ly + 1);
                memcpy(s, x, lx);
                memcpy(s + lx, y, ly + 1);
                free(x);
                free(y);
                v_free(&a);
                v_free(&b);
                return v_strown(s);
            }
            if (op == 'e' || op == 'n') {
                int q = v_eq(a, b);
                v_free(&a);
                v_free(&b);
                return v_num(op == 'e' ? q : !q);
            }
            double x = a.k == V_NUM ? a.u.n : NAN, y = b.k == V_NUM ? b.u.n : NAN;
            if (a.k == V_STR && b.k == V_STR && (op == '<' || op == '>' || op == 'l' || op == 'g')) {
                int c = strcmp(a.u.s, b.u.s);
                v_free(&a);
                v_free(&b);
                return v_num(op == '<' ? c < 0 : op == '>' ? c > 0 : op == 'l' ? c <= 0 : c >= 0);
            }
            v_free(&a);
            v_free(&b);
            switch (op) {
                case '+': r = v_num(isI ? i32(x + y) : x + y); break;
                case '-': r = v_num(isI ? i32(x - y) : x - y); break;
                case '*': r = v_num(isI ? (double)(int32_t)((uint32_t)i32(x) * (uint32_t)i32(y)) : x * y); break;
                case '/':
                    if (isI) {
                        if (y == 0) RT(e, "0으로 나눌 수 없습니다");
                        r = v_num(i32(trunc(x / y)));
                    } else r = v_num(x / y);
                    break;
                case '%':
                    if (y == 0) RT(e, "0으로 나눈 나머지는 구할 수 없습니다");
                    r = v_num(fmod(x, y));
                    break;
                case '<': r = v_num(x < y); break;
                case '>': r = v_num(x > y); break;
                case 'l': r = v_num(x <= y); break;
                case 'g': r = v_num(x >= y); break;
                default: r = v_num(0);
            }
            return r;
        }
    }
    RT(e, "계산할 수 없는 식입니다");
    return v_num(0);
}
