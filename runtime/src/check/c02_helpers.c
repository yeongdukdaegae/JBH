/* check/c02_helpers.c — 검사기 도우미 (함수 찾기 · 형식 맞추기 · 인자 · 색 · 별칭)
 * check.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- 검사기 ---------- */
typedef struct {
    int kind;
    Node *node;
} CS; /* 0 if · 1 loop */

static void call(Node *c, InfoMap **sc, int ns, CS *cs, int ncs);
static __thread Module *M;
static __thread int curLine, objCtx, runK, runN;
static __thread Node *curFn;
#define E(n, ...) jb_fail(M->file, (n)->line, __VA_ARGS__)
#include "../exp.h"
/* .jb 의 func — 이 파일 → jaw.extends 부모 → … 차례로 (내 것이 먼저) */
static int dimsEq(Info *a, int ty, const int *d);

static Module *taskFunc(Module *m, const char *n, Node **def) {
    for (int k = 0; m && k < 64; m = m->ext, k++) {
        Node *f = mod_func(m, n);
        if (f) {
            *def = f;
            return m;
        }
    }
    return NULL;
}

static int sigEq(Node *a, Node *b) {
    if (a->nparams != b->nparams || a->retTy != b->retTy) return 0;
    if (a->retTy == TY_MATRIX && (a->retDims[0] != b->retDims[0] || a->retDims[1] != b->retDims[1])) return 0;
    for (int i = 0; i < a->nparams; i++) {
        Param *x = &a->params[i], *y = &b->params[i];
        if (x->ty != y->ty || (x->ty == TY_MATRIX && (x->dims[0] != y->dims[0] || x->dims[1] != y->dims[1]))) return 0;
    }
    return 1;
}

/* 오브젝트의 메서드 — hero.iceTea() 는 hero 에 귀속된 파일들 (없으면 귀속된 모든 파일 · 복제 · 실행 중 귀속),
 * <태그>.iceTea() 는 귀속된 모든 파일 — 같은 이름은 형식이 같아야 함 */
static Module *methodFn(Node *c, Node **def) {
    Belong *b = NULL;
    if (!c->tagCall)
        for (int i = 0; i < P.nbelongs; i++)
            if (!strcmp(P.belongs[i].id, c->lib)) b = &P.belongs[i];
    Module *first = NULL;
    Node *fd = NULL;
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i];
        if (b) {
            int in = 0;
            for (int k = 0; k < b->n; k++)
                if (!strcmp(b->files[k], m->file)) in = 1;
            if (!in) continue;
        } else if (!m->bound) continue;
        Node *d = NULL;
        Module *o = taskFunc(m, c->name, &d);
        if (!o) continue;
        if (!first) {
            first = o;
            fd = d;
            continue;
        }
        if (d != fd && !sigEq(d, fd))
            E(c,
              "메서드 '%s' 의 형식이 파일마다 다릅니다 (%s:%d 와 %s:%d) — 같은 이름으로 부르려면 매개변수 · 돌려주는 형식을 같게 씁니다",
              c->name, fd->file, fd->line, d->file, d->line);
    }
    *def = fd;
    return first;
}

static void methErr(Node *c) {
    if (c->tagCall)
        E(c,
          "태그 '%s' 로 부를 메서드 '%s' 이(가) 귀속된 파일 어디에도 없습니다 (귀속된 .jb 파일에 func %s(…){ } 를 씁니다)",
          c->lib, c->name, c->name);
    E(c,
      "'%s' 은(는) 라이브러리 별칭이 아니고, 함수 '%s' 이(가) 있는 오브젝트 (귀속된 파일) "
      "도 아닙니다 — 라이브러리면 파일 위쪽에 'Use 라이브러리id call %s;' · 오브젝트의 메서드면 그 오브젝트에 귀속된 .jb 파일에 func %s(…){ } 를 씁니다",
      c->lib, c->name, c->lib, c->name);
}

#define EL(l, ...) jb_fail(M->file, (l), __VA_ARGS__)

/* 클로저: 익명 함수를 검사하는 동안 — 바깥 (run · 함수 · 바깥 익명 함수) 의 변수를 쓰면 붙잡음 (값 복사 · ref 면 함께 씀) */
typedef struct LamCtx {
    Node *f;
    InfoMap **outer;
    int nouter;
    InfoMap *caps;
    struct LamCtx *parent;
} LamCtx;

static __thread LamCtx *LAM;
static void capRO(Node *at, Info *i);

static Info *lamCap(LamCtx *L, const char *n) {
    Info *c = im_get(L->caps, n);
    if (c) return c;
    Info *o = NULL;
    for (int i = L->nouter - 1; i >= 0 && !o; i--) o = im_get(L->outer[i], n);
    if (!o && L->parent) o = lamCap(L->parent, n);
    if (!o) return NULL;
    int isRef = 0;
    for (int q = 0; q < L->f->nref; q++)
        if (!strcmp(L->f->refN[q], n)) isRef = 1;
    if (isRef && o->cap == 1)
        jb_fail(
            M->file, curLine,
            "바깥 익명 함수가 값으로 복사한 변수 '%s' 는 ref 로 붙잡을 수 없습니다 — 바깥 익명 함수에서도 ref(%s) 로 붙잡습니다",
            n, n);
    if (isRef && o->param && o->ty == TY_STRING)
        jb_fail(M->file, curLine,
                "string 매개변수 '%s' 는 바꿀 수 없어 ref 로 붙잡을 수 없습니다 (값으로 붙잡으면 읽을 수 있습니다)", n);
    o->capd = 1;
    c = info_new(o->name, o->ty, o->hasDims ? o->dims : NULL);
    c->kind = VK_LOCAL;
    c->mod = M->name;
    c->cap = isRef ? 2 : 1;
    c->file = o->file;
    c->line = o->line;
    c->used = 1;
    im_set(L->caps, c);
    Node *f = L->f;
    f->capN = jb_realloc(f->capN, sizeof(char *) * (f->ncap + 1));
    f->capRef = jb_realloc(f->capRef, f->ncap + 1);
    f->capN[f->ncap] = o->name;
    f->capRef[f->ncap] = (char)isRef;
    f->ncap++;
    return c;
}

static Info *look(const char *n, InfoMap **sc, int ns) {
    for (int i = ns - 1; i >= (LAM ? 1 : 0); i--) {
        Info *v = im_get(sc[i], n);
        if (v) return v;
    }
    /* 익명 함수 안: 매개변수 · 안쪽 → 바깥 (붙잡음) → 파일 변수 */
    if (LAM) {
        Info *c = lamCap(LAM, n);
        if (c) return c;
        Info *v = ns > 0 ? im_get(sc[0], n) : NULL;
        if (v) return v;
    }
    Info *v = M->isLib && M->parentId ? resolveVar(M->parentId, n) : NULL;
    Info *pv = v ? v : publicOf(n);
    if (pv) return pv;
    if (M->bound) {
        Info *i = parentVarOf(n);
        if (i && i->clash)
            jb_fail(M->file, curLine, "부모 변수 '%s' 의 형식이 파일마다 달라 정할 수 없습니다 (%s · %s)", n, i->file,
                    i->clash);
        if (i) {
            i->used = 1;
            return i;
        }
    }
    return NULL;
}

static int ex(Node *e, InfoMap **sc, int ns);

static const char *tyTxt(int t, Node *e) {
    static __thread char b[4][64];
    static __thread int k;
    if (t == TY_MATRIX && e && e->hasDims) {
        k = (k + 1) & 3;
        snprintf(b[k], 64, "matrix[%d, %d]", e->dims[0], e->dims[1]);
        return b[k];
    }
    return ty_name(t);
}

static int isNumA(Node *e, int t, int w) {
    if (t == TY_ANY) {
        e->chk = w ? w : TY_FLOAT;
        return 1;
    }
    return isNum(t);
}

/* float 자리에 들어가는 정수 계산은 소수로 — var float g = 64 / 128; 이 0 이 아니라 0.5 (int 자리는 예전처럼 정수 나눗셈) */
static void promoteF(Node *e) {
    if (!e || (e->ty != TY_INT && !(e->ty == TY_FLOAT && e->anyInt))) return;
    if (e->k == N_BIN && strchr("+-*/%", e->op)) {
        e->ty = TY_FLOAT;
        promoteF(e->a);
        promoteF(e->b);
    } else if (e->k == N_UN && e->op == '-') {
        e->ty = TY_FLOAT;
        promoteF(e->a);
    }
}

static int fit(Node *e, int t, int to);

static int hasDiv(Node *e) {
    if (!e) return 0;
    if (e->k == N_BIN) return e->idv || hasDiv(e->a) || hasDiv(e->b);
    if (e->k == N_UN) return hasDiv(e->a);
    if (e->k == N_CALL && e->isMath)
        for (int i = 0; i < e->args.n; i++)
            if (hasDiv(e->args.v[i])) return 1;
    return 0;
}

/* 정수 자리 (int 변수 · 번호 · 횟수) 에 들어가는 정수 계산: 소수가 된 결과의 소수점 아래를 버림 */
static void toInt(Node *e) {
    if (!e || e->ty != TY_FLOAT || !e->anyInt || e->chk || !hasDiv(e)) return;
    if (e->k == N_BIN && (e->op == '+' || e->op == '-' || (e->op == '/' && e->idv))) e->ty = TY_INT;
    else if (e->k == N_BIN) e->chk = TY_INT;
    else if ((e->k == N_UN && e->op == '-') || (e->k == N_CALL && e->isMath)) e->ty = TY_INT;
}

static int tyLitTy(Node *a, int *d, const char *who) { /* 전송 형식 */
    if (!a || a->k != N_STR || !a->tyLit)
        E(a, "%s 의 마지막 값은 형식입니다 (int · float · bit · string · matrix[행, 열] · list · compound)", who);
    a->tyOk = 1;
    const char *s = a->str;
    if (!strcmp(s, "int")) return TY_INT;
    if (!strcmp(s, "float") || !strcmp(s, "double")) return TY_FLOAT;
    if (!strcmp(s, "bit")) return TY_BIT;
    if (!strcmp(s, "string")) return TY_STRING;
    if (!strcmp(s, "list")) return TY_LIST;
    if (!strcmp(s, "compound")) return TY_COMPOUND;
    if (!strncmp(s, "matrix[", 7) && sscanf(s + 7, "%d, %d", &d[0], &d[1]) == 2) return TY_MATRIX;
    E(a,
      "%s 로 보낼 수 있는 형식은 int · float · bit · string · matrix[행, 열] · list · compound 입니다 (받은 형식: %s)",
      who, s);
    return 0;
}

static int fit(Node *e, int t, int to) {
    if (t == TY_ANY) {
        if (to == TY_MATRIX) return 0;
        e->chk = to;
        return 1;
    }
    if (to == TY_FLOAT && (t == TY_INT || t == TY_FLOAT) && e) promoteF(e);
    if (to == TY_INT && t == TY_FLOAT && e && e->anyInt) {
        toInt(e);
        return 1;
    }
    return assignable(to, t);
}

static Info *listOf(const char *n, InfoMap **sc, int ns) {
    if (mod_use(M, n)) return NULL;
    Info *i = look(n, sc, ns);
    return i && isL(i->ty) ? i : NULL;
}

static Node *lnode(const char *name, Info *info, int line) {
    Node *n = node_new(N_ID, line, M->file);
    n->name = name;
    n->info = info;
    n->ty = info->ty;
    return n;
}

static Module *userFn(Node *c, Node **def) {
    if (!c->lib) return M->isLib ? resolveFunc(M->name, c->name, def) : taskFunc(M, c->name, def);
    const char *al = mod_use(M, c->lib);
    if (!al || is_builtin_lib(al)) return NULL;
    return resolveFunc(al, c->name, def);
}

/* 함수 값: 이름 있는 func 만 (이 파일 · jaw.extends 부모 · 라이브러리면 부모 라이브러리까지) */
static Module *fnByName(const char *n, Node **def) {
    return M->isLib ? resolveFunc(M->name, n, def) : taskFunc(M, n, def);
}

static int defSig(Node *d) {
    int pt[64], pd[64][2];
    int np = d->nparams < 64 ? d->nparams : 64;
    for (int i = 0; i < np; i++) {
        pt[i] = d->params[i].ty;
        pd[i][0] = d->params[i].dims[0];
        pd[i][1] = d->params[i].dims[1];
    }
    return fn_sig(np, pt, (const int(*)[2])pd, d->retTy, d->retDims);
}

static int fnRefNode(Node *e, Module *m, Node *d) {
    e->k = N_FNREF;
    e->tmod = m;
    e->tdef = d;
    return e->ty = defSig(d);
}

/* 함수 형식 변수 · 매개변수는 함수와 이름이 같으면 안 됨 (n(…) 이 무엇을 부르는지 헷갈림) */
static void fnClash(Node *at, const char *n, int ty) {
    Node *d;
    if (isFn(ty) && fnByName(n, &d))
        E(at,
          "함수 형식 변수 '%s' 은(는) 함수 '%s' (%s:%d) 와 이름이 같습니다 — %s(…) 가 무엇을 부르는지 헷갈려서 다른 이름을 씁니다",
          n, n, d->file, d->line, n);
}

static __thread int zerH; /* 지금 검사하는 명령이 zer.handle */

static void noFn(Node *a, int t, const char *where) {
    if (!ty_has_fn(t)) return;
    if (isFn(t))
        E(a,
          "함수 값은 %s 에 넣을 수 없습니다 — 함수는 데이터가 아니라 코드를 가리키는 값이라 저장 · 전송 · 변환하지 않습니다",
          where);
    E(a,
      "함수 필드가 있는 타입 %s 은(는) %s 에 넣을 수 없습니다 — 함수는 데이터가 아니라 코드를 가리키는 값이라 저장 · 전송 · 변환하지 않습니다",
      ty_name(t), where);
}

static void needMat(Node *e, int t, const int *dims, const char *what) {
    if (t == TY_ANY) {
        e->chk = TY_MATRIX;
        e->chkDims[0] = dims[0];
        e->chkDims[1] = dims[1];
        e->hasChkDims = 1;
        e->dims[0] = dims[0];
        e->dims[1] = dims[1];
        e->hasDims = 1;
        return;
    }
    if (t != TY_MATRIX || !e->hasDims || e->dims[0] != dims[0] || e->dims[1] != dims[1])
        E(e, "%s 에는 matrix[%d, %d] 행렬이 필요합니다 (받은 값: %s)", what, dims[0], dims[1], tyTxt(t, e));
}

static void fnArgs(Node *c, Node *def, InfoMap **sc, int ns) {
    if (c->args.n != def->nparams)
        E(c, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", c->name, def->nparams, c->args.n);
    for (int i = 0; i < c->args.n; i++) {
        Node *a = c->args.v[i];
        Param *pp = &def->params[i];
        int pt = pp->ty;
        if (isL(pt) && a->k == N_MAT) {
            a->asList = 1;
            a->comp = pt == TY_COMPOUND;
        }
        int t = ex(a, sc, ns);
        if (pt == TY_DATA) noFn(a, t, "data");
        if (pt == TY_DATA || t == TY_DATA) continue; /* 함수의 data 매개변수 ↔ 무엇이든 */
        if (pt == TY_MATRIX) {
            char w[128];
            snprintf(w, sizeof w, "'%s' 의 %d번째 값", c->name, i + 1);
            needMat(a, t, pp->dims, w);
            continue;
        }
        if (!fit(a, t, pt))
            E(a, "'%s' 의 %d번째 값은 %s 형식이어야 합니다 (받은 형식: %s)", c->name, i + 1, ty_name(pt), tyTxt(t, a));
    }
}

/* 함수 형식 변수로 부를 때의 값: 서명의 형식대로 */
static void fnvArgs(Node *c, FnSig *S, InfoMap **sc, int ns) {
    if (c->args.n != S->np)
        E(c, "'%s' (%s) 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", c->name, S->txt, S->np, c->args.n);
    for (int i = 0; i < c->args.n; i++) {
        Node *a = c->args.v[i];
        int pt = S->pt[i];
        if (isL(pt) && a->k == N_MAT) {
            a->asList = 1;
            a->comp = pt == TY_COMPOUND;
        }
        int t = ex(a, sc, ns);
        if (pt == TY_DATA) noFn(a, t, "data");
        if (pt == TY_DATA || t == TY_DATA) continue;
        if (pt == TY_MATRIX) {
            char w[128];
            snprintf(w, sizeof w, "'%s' 의 %d번째 값", c->name, i + 1);
            needMat(a, t, S->pd[i], w);
            continue;
        }
        if (!fit(a, t, pt))
            E(a, "'%s' 의 %d번째 값은 %s 형식이어야 합니다 (받은 형식: %s)", c->name, i + 1, ty_name(pt), tyTxt(t, a));
    }
}

static void fnFieldCall(Node *c, InfoMap **sc, int ns) { /* b.onClick(…) — 타입 값의 함수 필드는 먼저 변수에 받음 */
    if (!c->lib || mod_use(M, c->lib)) return;
    Info *v = look(c->lib, sc, ns);
    if (!v || !isRec(v->ty)) return;
    int k = rec_field(v->ty, c->name);
    if (k >= 0 && isFn(JB_RECS[v->ty - TY_REC].f[k].ty))
        E(c, "함수 필드 '%s.%s' 은(는) 먼저 변수에 받아서 부릅니다 — var %s call f = %s.%s; f(…);", c->lib, c->name,
          JB_SIGS[JB_RECS[v->ty - TY_REC].f[k].ty - TY_FN].txt, c->lib, c->name);
    E(c, "'%s' 은(는) %s 값이라 '.%s(…)' 로 부를 수 없습니다 (타입 값의 필드는 %s.%s 로 읽음)", c->lib, ty_name(v->ty),
      c->name, c->lib, c->name);
}

static int wantComp(Node *x, InfoMap **sc, int ns);

static int strish(Node *y, InfoMap **sc, int ns) {
    if (y->k == N_STR) return 1;
    if (y->k == N_BIN && y->op == '+') return strish(y->a, sc, ns) || strish(y->b, sc, ns);
    if (y->k == N_MAT) return wantComp(y, sc, ns);
    if (y->k == N_ID) {
        Info *i = look(y->name, sc, ns);
        return i && (i->ty == TY_STRING || isL(i->ty) || i->ty == TY_MATRIX);
    }
    if (y->k == N_CALL) {
        const char *sig;
        int r;
        return strf_n(y->name, &sig, &r) >= 0 && r == TY_STRING;
    }
    return 0;
}

static int wantComp(Node *x, InfoMap **sc, int ns) {
    if (x->k != N_MAT) return 0;
    if (x->empty) return 1;
    if (x->nrows != 1) return 0;
    for (int i = 0; i < x->args.n; i++)
        if (strish(x->args.v[i], sc, ns)) return 1;
    return 0;
}

static void compMark(Node *x, InfoMap **sc, int ns) {
    if (wantComp(x, sc, ns)) {
        x->asList = 1;
        x->comp = 1;
    } else if (x->k == N_MAT && x->nrows == 1 && !x->empty) x->dynMat = 1;
}

/* l 안에서 이름이 n 인 var (public 말고) — line 앞의 것 중 가장 가까운 것, 없으면 뒤의 첫 것 */
static void varIn(NodeList *l, const char *n, int line, Node **best) {
    for (int i = 0; i < l->n; i++) {
        Node *s = l->v[i];
        if (!s) continue;
        if (s->k == N_VAR && !s->pub && s->name && !strcmp(s->name, n)) {
            Node *b = *best;
            if (!b || (s->line <= line ? b->line > line || s->line > b->line : b->line > line && s->line < b->line))
                *best = s;
        }
        varIn(&s->body, n, line, best);
        varIn(&s->then, n, line, best);
        varIn(&s->els, n, line, best);
    }
}

/* 불러오지 않은 파일 중 오류가 있어 var public 을 모으지 못한 것 */
static struct {
    const char *f;
    int lib;
} *BADF;

static int nBADF;

static void badAdd(const char *f, int lib) {
    BADF = jb_realloc(BADF, sizeof *BADF * (size_t)(nBADF + 1));
    BADF[nBADF].f = f;
    BADF[nBADF++].lib = lib;
}

static int idCh(int c) { return c == '_' || c >= 128 || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

/* 글 t 에 public … call 이름 이 있는가 (문법이 틀린 파일이라 글자로만) */
static int pubText(const char *t, const char *n) {
    size_t nl = strlen(n);
    for (const char *p = t; (p = strstr(p, "public")) != NULL; p += 6) {
        const char *e = p + strcspn(p, ";{}"), *c = strstr(p, "call");
        if (!c || c > e) continue;
        for (c += 4; *c == ' ' || *c == '\t' || *c == '\r' || *c == '\n'; c++) {}
        if (!strncmp(c, n, nl) && !idCh((unsigned char)c[nl])) return 1;
    }
    return 0;
}

static NodeList parseFile(const char *path, int isLib);

/* 보이지 않는 변수: 같은 이름의 선언이 어디에 있는지 찾아 까닭을 알림 (없으면 돌아옴 → 보통 문구) */
static void undecl(int line, const char *n) {
    Node *b = NULL, *top = NULL;
    int rk = 0;
    for (int i = 0; i < M->ast.n; i++) { /* 지금 검사하는 run · 함수 */
        Node *s = M->ast.v[i];
        if (s->k == N_RUN && rk++ == runK) top = s;
        if (s == curFn) top = s;
    }
    if (top) {
        varIn(&top->body, n, line, &b);
        if (b && b->line <= line)
            jb_fail(M->file, line,
                    "변수 '%s' 은(는) %d번째 줄의 { } 안에서 만들어 그 { } 밖에서는 쓸 수 없습니다 — 밖에서도 쓰려면 그 { } 보다 앞에서 만드세요",
                    n, b->line);
        if (b)
            jb_fail(M->file, line,
                    "변수 '%s' 은(는) 더 아래인 %d번째 줄에서 만들어 아직 쓸 수 없습니다 — 그 줄을 여기보다 위로 옮기세요", n,
                    b->line);
    }
    for (int i = 0; i < M->ast.n; i++) {
        Node *s = M->ast.v[i];
        if (s->k == N_VAR && !s->pub && s->name && !strcmp(s->name, n) && s->line > line)
            jb_fail(M->file, line,
                    "변수 '%s' 은(는) 더 아래인 %d번째 줄에서 만들어 아직 쓸 수 없습니다 — 그 줄을 여기보다 위로 옮기세요", n,
                    s->line);
    }
    /* 선언이 있는 파일에 오류가 있음 → 그 오류를 보여 줌 */
    for (int i = 0; i < nBADF; i++) {
        const SrcFile *f = proj_file(BADF[i].f);
        if (f && f->text && pubText(f->text, n)) (void)parseFile(BADF[i].f, BADF[i].lib);
    }
    varIn(&M->ast, n, line, &b);
    if (b)
        jb_fail(M->file, line,
                "변수 '%s' 은(는) %d번째 줄의 다른 run{ } 이나 함수 안에서 만들어 여기서는 쓸 수 없습니다 — 함께 쓰려면 파일 맨 위 (run{ } 밖) 에서 만드세요",
                n, b->line);
    for (int t = 0; t < P.ntasks; t++) {
        Module *m = P.tasks[t];
        for (int i = 0; m != M && i < m->ast.n; i++) {
            Node *s = m->ast.v[i];
            if (s->k == N_VAR && !s->pub && s->name && !strcmp(s->name, n))
                jb_fail(M->file, line,
                        "변수 '%s' 은(는) 다른 파일 %s 의 %d번째 줄에서 만들어 그 파일에서만 쓸 수 있습니다 — 함께 쓰려면 두 파일 모두 var public 으로 선언하세요",
                        n, m->file, s->line);
        }
    }
}

/* data.이름.… 의 이름: 선언된 data 변수 · 번호 인자: int */
static void dataVar(Node *e, InfoMap **sc, int ns) {
    Info *i = look(e->name, sc, ns);
    if (!i) undecl(e->line, e->name);
    if (!i) E(e, "변수 '%s' 이(가) 선언되지 않았습니다 (var data call %s; 로 먼저 만드세요)", e->name, e->name);
    if (i->ty != TY_DATA)
        E(e, "getPart · setPart 는 data 변수에만 쓸 수 있습니다 ('%s' 은(는) %s)", e->name, ty_name(i->ty));
    e->info = i;
}

static void fieldRoot(Node *x);
static void capROroot(Node *x);

/* zz.items.find(값) · hero.bag.add(값): 앞의 식 (n->a) 이 리스트인지 → 그 형식 */
static int listExpr(Node *n, InfoMap **sc, int ns) {
    int t = ex(n->a, sc, ns);
    if (!isL(t) || (n->a->k != N_MEMBER && n->a->k != N_FIELD))
        E(n, "'.%s(...)' 은(는) 리스트 · compound 에만 씁니다 (받은 형식: %s)", n->name, tyTxt(t, n->a));
    return t;
}

static void idxInt(Node *a, int t, const char *nm, int i) {
    if (t == TY_ANY) {
        a->chk = TY_INT;
        return;
    }
    if (t == TY_INT || t == TY_BIT || (t == TY_FLOAT && a->anyInt)) {
        toInt(a);
        return;
    }
    E(a, "'%s' 의 %d번째 값은 바이트 번호 (int) 입니다 (받은 형식: %s)", nm, i + 1, ty_name(t));
}

static void itemOk(Node *a, int t, int comp) {
    if (t == TY_DATA) E(a, "data 는 리스트 · compound 에 넣을 수 없습니다 — 다른 형식으로 바꿔서 넣으세요");
    noFn(a, t, "리스트 · compound");
    if (comp) return;
    if (t == TY_ANY) {
        a->chk = -1;
        return;
    } /* -1 = scalar */
    if (t == TY_MATRIX || isL(t) || isRec(t))
        E(a,
          "리스트 항목에는 숫자나 문자열만 넣을 수 있습니다 (받은 형식: %s) — 행렬 · 리스트까지 넣으려면 compound 를 쓰세요",
          tyTxt(t, a));
}

static void idxCheck(Node *e, InfoMap **sc, int ns, const int *dims) {
    Node *xs[2] = {e->b, e->c};
    const char *w[2] = {"행", "열"};
    for (int q = 0; q < 2; q++) {
        Node *x = xs[q];
        int n = dims ? dims[q] : 0;
        int t = ex(x, sc, ns);
        if (t == TY_ANY) {
            x->chk = TY_INT;
            continue;
        }
        if (t == TY_FLOAT && x->anyInt) {
            toInt(x);
            continue;
        }
        if (t != TY_INT && t != TY_BIT) E(x, "행렬의 %s 번호는 int 여야 합니다 (받은 형식: %s)", w[q], ty_name(t));
        if (n && x->k == N_NUM && (x->num < 1 || x->num > n))
            E(x, "행렬의 %s 번호 %s 이(가) 범위(1~%d)를 벗어났습니다", w[q], x->raw, n);
    }
}

static void colorCheck(Node *a, int t, const char *what) {
    if (t == TY_ANY) {
        a->chk = TY_STRING;
        return;
    }
    if (t != TY_STRING && t != TY_INT && t != TY_BIT)
        E(a, "%s 은(는) 헥스코드여야 합니다 (예: \"#ff8800\" 또는 114514)", what);
    if (a->k == N_STR && !HEX_ok(a->str))
        E(a, "색은 헥스코드여야 합니다 (예: \"#1e90ff\", \"#fff\") — 받은 값: \"%s\"", a->str);
    if (a->k == N_NUM) {
        const char *r = a->raw;
        size_t L = strlen(r);
        int dig = 1;
        for (size_t i = 0; i < L; i++)
            if (!isdigit((unsigned char)r[i])) dig = 0;
        if (!(dig && (L == 3 || L == 6)))
            E(a, "숫자로 쓴 색은 3자리나 6자리여야 합니다 (예: 114514 → #114514) — 받은 값: %s", r);
    }
}

/* 리스트 · 행렬 인자 (검사 때 알 수 있는 것만 · 나머지는 실행 때 run.c 의 ext_call) — 에디터와 같은 문구 */
static void ext_arg(Node *c, int i, Node *a, int t, const JdhPT *pt) {
    if (pt->t == JDH_T_LIST) {
        if (t != TY_ANY && !isL(t))
            E(a, "'%s' 의 %d번째 값은 리스트여야 합니다 (받은 형식: %s)", c->name, i + 1, tyTxt(t, a));
        if (!pt->var && a->k == N_MAT && a->asList && a->args.n != pt->n)
            E(a, "'%s' 의 %d번째 값은 항목이 %d개인 리스트여야 합니다 (받은 것: %d개)", c->name, i + 1, pt->n,
              a->args.n);
        return;
    }
    if (t != TY_ANY && t != TY_MATRIX)
        E(a, "'%s' 의 %d번째 값은 행렬이어야 합니다 (받은 형식: %s)", c->name, i + 1, tyTxt(t, a));
    if (t == TY_MATRIX && a->hasDims && ((pt->r && a->dims[0] != pt->r) || (pt->c && a->dims[1] != pt->c))) {
        char want[64];
        snprintf(want, sizeof want, "matrix[%s%.0d, %s%.0d]", pt->r ? "" : "...", pt->r, pt->c ? "" : "...", pt->c);
        E(a, "'%s' 의 %d번째 값은 %s 행렬이어야 합니다 (받은 값: matrix[%d, %d])", c->name, i + 1, want, a->dims[0],
          a->dims[1]);
    }
}

static void aliasErr(const char *name, Node *n) {
    E(n, "'%s' 은(는) 라이브러리 별칭이 아닙니다 (파일 위쪽에 'Use 라이브러리id call %s' 이 필요합니다)", name, name);
}

static const Spec MAT5 = {"setMaterial", 5, {S_, F_, F_, F_, L_}};
/* 다섯째 칸 = wakppuBall 말랑함 [분할, 블렌딩, 강성, 감쇠] */
static const Spec RWIND2 = {"setWind", 6, {M12, M12, M12, F_, I_, B_}},
                  RWIND3 = {"setWind",
                            6,
                            {M13, M13, M13, F_, I_, B_}}; /* 구역 바람: 지점1, 지점2, 방향, 강도, 지속 ms, 통과 */
static const Spec OPX_BM1[] = {{"setBlendMode", 1, {I_}}, {NULL}}; /* 값 1개 = 전체 */
/* DisPlayer 만 = [x, y] · obJector 와 함께 쓰는 파일 = 실행할 때 장면을 보고 */
static const Spec OPX_L2[2][2] = {{{"setLight", 3, {M12, F_, C_}}, {"setLight", 5, {M12, F_, C_, A_, F_}}},
                                  {{"setLight", 3, {A_, F_, C_}}, {"setLight", 5, {A_, F_, C_, A_, F_}}}};
static const Spec OPX_S2[2][2] = {
    {{"setSpark", 6, {M12, C_, F_, F_, I_, I_}}, {"setSpark", 8, {M12, A_, F_, C_, F_, F_, I_, I_}}},
    {{"setSpark", 6, {A_, C_, F_, F_, I_, I_}}, {"setSpark", 8, {A_, A_, F_, C_, F_, F_, I_, I_}}}};
static const Spec OPX_ENV0 = {"setEnvMap", 0, {0}};
/* optix */
static const Spec OPX_FUNCS[] = {{"setObjAfI", 5, {S_, B_, F_, F_, I_}},
                                 {"setEnvMap", 1, {S_}},
                                 {"setReflectZone", 3, {M13, M13, S_}},
                                 {"offReflectZone", 1, {S_}},
                                 {"setLight", 3, {M13, F_, C_}},
                                 {"clearLights", 0, {0}},
                                 {"setRayTrace", 1, {B_}},
                                 {"setPixeLight", 1, {B_}},
                                 {"setShadowLevel", 1, {I_}},
                                 {"setLightShadow", 1, {B_}},
                                 {"setRealTransp", 2, {S_, B_}},
                                 {"setRealTransRate", 1, {F_}},
                                 {"setObjRefract", 2, {S_, F_}},
                                 {"setRefraction", 2, {B_, S_}},
                                 {"setBlendMode", 2, {I_, S_}},
                                 {"setBlentMode", 2, {I_, S_}},
                                 {"setShader", 1, {B_}},
                                 {"setObjMetal", 3, {S_, F_, C_}},
                                 {"setSpark", 6, {M13, C_, F_, F_, I_, I_}},
                                 {"setObjBlend", 2, {S_, B_}},
                                 {"setObjGlow", 3, {S_, F_, B_}},
                                 {"setBloom", 1, {B_}},
                                 {"setQuality", 1, {I_}},
                                 {"setHDR", 1, {B_}},
                                 {"setExposure", 1, {F_}},
                                 {"setToneMap", 1, {I_}},
                                 {"setMaterial", 3, {S_, F_, F_}},
                                 {"setMaterialMap", 3, {S_, S_, S_}},
                                 {"setAO", 1, {B_}},
                                 {"setGodRay", 1, {F_}},
                                 {"setWaterRay", 1, {F_}},
                                 {"setIndirect", 1, {F_}},
                                 {"setLaser", 6, {S_, M13, A_, F_, C_, F_}},
                                 {"offLaser", 1, {S_}},
                                 {"setAirFog", 2, {F_, C_}},
                                 {"setShadow", 1, {B_}},
                                 {NULL}};
static const Spec OPX_SPOT = {"setLight", 5, {M13, F_, C_, A_, F_}};
static const Spec OPX_SPARK8 = {
    "setSpark",
    8,
    {M13, A_, F_, C_, F_, F_, I_,
     I_}}; /* 방향 있는 불꽃: [x, y, z], [dx, dy, dz] 또는 "모델 id", 원뿔 각, 색, … (빛과 같음) */
/* 해 · 달: 그림 없이 3개 · 비우면 없앰 */
static const Spec TRA_SKY[4] = {
    {"setSun", 3, {F_, F_, F_}}, {"setSun", 0, {0}}, {"setMoon", 3, {F_, F_, F_}}, {"setMoon", 0, {0}}};
static const Spec TRA_SET5 = {"setTerrain", 5, {M13, M13, S_, S_, F_}}; /* 칸 크기 = 그림 픽셀 하나가 덮는 세계 단위 */
static const Spec TRA_CLOUD0 = {"setCloud", 0, {0}}; /* 비우면 없앰 */
static const Spec TRA_FUNCS[] = {{"setQuality", 1, {I_}},
                                 {"setWaterPattern", 4, {S_, F_, F_, F_}},
                                 {"setSea", 4, {S_, F_, C_, F_}},
                                 {"setLake", 5, {S_, M12, F_, C_, F_}},
                                 {"setWave", 5, {S_, F_, A_, F_, F_}},
                                 {"setSplash", 1, {B_}},
                                 {"AutoMipMap", 1, {B_}},
                                 {"setLakeAuto", 1, {B_}},
                                 {"refillLake", 1, {S_}},
                                 {"setLakeLevel", 2, {S_, F_}},
                                 {"setTerrainWater", 2, {F_, F_}},
                                 {"setCloud", 4, {S_, F_, A_, F_}},
                                 {"setUltCloud", 1, {B_}},
                                 {"setWorld", 6, {S_, M12, F_, F_, S_, F_}},
                                 {"setWorldNoise", 6, {S_, F_, F_, I_, F_, F_}},
                                 {"setSun", 4, {F_, F_, F_, S_}},
                                 {"setMoon", 4, {F_, F_, F_, S_}},
                                 {"setTerrainLimit", 1, {I_}},
                                 {"setSquareMode", 1, {B_}},
                                 {"setTerrain", 4, {M13, M13, S_, S_}},
                                 {"setTerrainNoise", 6, {M13, M13, S_, M12, I_, F_}},
                                 {"setTerrainFlat", 4, {M13, M13, S_, M12}},
                                 {"raise", 4, {S_, M12, F_, F_}},
                                 {"flatten", 4, {S_, M12, F_, F_}},
                                 {"smooth", 4, {S_, M12, F_, F_}},
                                 {"setHeight", 3, {S_, M12, F_}},
                                 {"addLayer", 4, {S_, I_, S_, F_}},
                                 {"setLayerRule", 4, {S_, I_, M12, M12}},
                                 {"setCliffTexture", 3, {S_, S_, F_}},
                                 {"setPoliageMipmap", 3, {S_, I_, S_}},
                                 {"setPoliage", 5, {S_, S_, M12, I_, F_}},
                                 {"setPoliagePoint", 4, {M12, F_, F_, S_}},
                                 {"setSplatMap", 2, {S_, S_}},
                                 {"paint", 5, {S_, I_, M12, F_, F_}},
                                 {"setTerrainColor", 2, {S_, C_}},
                                 {"addScatter", 5, {S_, S_, S_, I_, I_}},
                                 {"setScatterRule", 5, {S_, S_, M12, M12, M12}},
                                 {"setScatterCollider", 3, {S_, S_, I_}},
                                 {"plant", 3, {S_, S_, M12}},
                                 {"clearScatter", 2, {S_, S_}},
                                 /* Terra (3D 만) */
                                 {"addGrass", 5, {S_, I_, S_, F_, M12}},
                                 {"setGrassWind", 3, {S_, M12, F_}},
                                 {"setGrassRange", 2, {S_, F_}},
                                 {"clearArea", 3, {S_, M12, F_}},
                                 {"polyBrush", 6, {S_, S_, S_, M12, F_, S_}},
                                 {"addCave", 3, {S_, S_, F_}},
                                 {"caveTunnel", 4, {S_, CP, F_, F_}},
                                 {"caveRoom", 4, {S_, M13, M13, F_}},
                                 {"caveSystem", 6, {S_, M13, M13, I_, M12, M12}},
                                 {"addRockCave", 4, {S_, M13, M13, F_}},
                                 {"caveSpikes", 4, {S_, I_, I_, M12}},
                                 {"saveCave", 4, {S_, S_, M13, M13}},
                                 {"dropCave", 3, {S_, M13, M13}},
                                 {"cavePiece", 5, {S_, S_, M13, M13, F_}},
                                 {"caveCarve", 4, {S_, S_, S_, F_}},
                                 {"setCaveTexture", 4, {S_, S_, S_, F_}},
                                 {"loadCave", 2, {S_, S_}},
                                 {"setGrassColor", 3, {S_, I_, C_}},
                                 {"setGrassHeight", 3, {S_, I_, M12}},
                                 {"tintGrass", 5, {S_, M12, F_, C_, F_}},
                                 {"scaleGrass", 4, {S_, M12, F_, F_}},
                                 {NULL}};
/* Fluwery (3D 만) */
static const Spec FLW_FUNCS[] = {
    {"setLiquid", 4, {M13, M13, S_, C_}}, {"pour", 4, {S_, M13, M13, F_}}, {"stopPour", 1, {S_}},
    {"setFluidMate", 3, {S_, F_, F_}},    {"setSpacing", 1, {F_}},         {"setMode", 2, {S_, S_}},
    {"setAutoSimplify", 1, {F_}},         {"setClarity", 2, {S_, F_}},     {NULL}};
static const Spec GLM_FUNCS[] = {{"setGL", 0, {0}}, {NULL}}; /* GLManager */
static const Spec FLW_AUTO2 = {
    "setAutoSimplify", 2, {S_, F_}}; /* fl.setAutoSimplify("id", 거리) = 그 액체만 (값 1개 = 모든 액체) */
static const Spec SFK_FUNCS2[] = {{"setGas", 4, {M12, M12, S_, C_}},
                                  {"setCell", 1, {F_}},
                                  {"emit", 5, {S_, M12, M12, F_, F_}},
                                  {"stopEmit", 1, {S_}},
                                  {"puff", 4, {S_, M12, F_, F_}},
                                  {"setGasFlow", 4, {S_, F_, F_, F_}},
                                  {"setWind", 2, {S_, M12}},
                                  {"setHotColor", 2, {S_, C_}},
                                  {"setPush", 2, {S_, F_}},
                                  {"setOpacity", 2, {S_, F_}},
                                  {NULL}};
/* SteamFunk: 2D (DisPlayer · [x, y] 화소) · 3D (obJector · [x, y, z]) */
static const Spec SFK_FUNCS3[] = {{"setGas", 4, {M13, M13, S_, C_}},
                                  {"setCell", 1, {F_}},
                                  {"emit", 5, {S_, M13, M13, F_, F_}},
                                  {"stopEmit", 1, {S_}},
                                  {"puff", 4, {S_, M13, F_, F_}},
                                  {"setGasFlow", 4, {S_, F_, F_, F_}},
                                  {"setWind", 2, {S_, M13}},
                                  {"setHotColor", 2, {S_, C_}},
                                  {"setPush", 2, {S_, F_}},
                                  {"setOpacity", 2, {S_, F_}},
                                  {NULL}};
/* 가변체 (리깅) 는 2D · 3D 모두 */
static const Spec WAK_FUNCS2[] = {{"poke", 3, {S_, M12, F_}},    {"setDeformable", 2, {S_, B_}},
                                  {"addBone", 3, {S_, M12, F_}}, {"moveBone", 3, {S_, I_, M12}},
                                  {"clearBones", 1, {S_}},       {NULL}};
/* 3단계 (소프트바디 · 고무막) 는 3D 만 */
static const Spec WAK_FUNCS3[] = {{"poke", 3, {S_, M13, F_}},
                                  {"setDeformable", 2, {S_, B_}},
                                  {"addBone", 3, {S_, M13, F_}},
                                  {"moveBone", 3, {S_, I_, M13}},
                                  {"clearBones", 1, {S_}},
                                  {"setSoftBody", 2, {S_, B_}},
                                  {"setSquashable", 2, {S_, B_}},
                                  {"setMembrane", 5, {M13, M12, S_, F_, C_}},
                                  {"setAdvMate", 3, {S_, B_, L_}},
                                  {"setVunerable", 3, {M13, F_, S_}},
                                  {"setVulnerable", 3, {M13, F_, S_}},
                                  {"setSelfResist", 2, {S_, F_}},
                                  {"setDebrisLife", 2, {S_, F_}},
                                  {"setDebrisCollide", 2, {S_, B_}},
                                  {NULL}};
/* KefRame (키프레임 · 애니메이션 · 뼈 · wakppuBall 하위): 경로 키프레임 (포인트 → 키프레임 → 경로) · 시간 동기
 *   애니메이션 (ms) · 뼈 · 포즈 · 벡터
 *   2D = [x, y] · 3D = [x, y, z] · 값의 개수가 바뀌는 명령 (outObjKef · setBone · stopAnim · moveasKef ·
 *     setPointMovement) 은 아래 argCheck 에서 */
static const Spec KEF_FUNCS3[] = {{"setKeyFrame", 1, {S_}},
                                  {"setObjKef", 3, {L_, S_, S_}},
                                  {"outObjKef", 1, {S_}},
                                  {"setObjAnchored", 1, {S_}},
                                  {"outObjAnchored", 1, {S_}},
                                  {"setMiddlePoint", 3, {L_, M13, S_}},
                                  {"setCurve", 2, {L_, F_}},
                                  {"telePortObj", 2, {S_, S_}},
                                  {"moveasKef", 4, {S_, S_, F_, I_}},
                                  {"setAnim", 2, {S_, S_}},
                                  {"setPoint", 3, {S_, S_, I_}},
                                  {"setPointMovement", 6, {S_, L_, I_, M13, M13, I_}},
                                  {"playAnim", 2, {S_, S_}},
                                  {"stopAnim", 1, {S_}},
                                  {"setSpeed", 2, {F_, S_}},
                                  {"copyAnimTo", 2, {S_, S_}},
                                  {"setPose", 3, {S_, S_, I_}},
                                  {"loadPose", 2, {S_, S_}},
                                  {"setAnimAnchor", 3, {S_, S_, S_}},
                                  {"setClearMotion", 1, {S_}},
                                  {"offClearMotion", 1, {S_}},
                                  {"setBone", 3, {S_, S_, F_}},
                                  {"setVector", 2, {M13, S_}},
                                  {"setVectorBy", 2, {L_, S_}},
                                  {"setVectorOf", 3, {S_, S_, S_}},
                                  {"outVector", 1, {S_}},
                                  {NULL}};
static const Spec KEF_FUNCS2[] = {{"setKeyFrame", 1, {S_}},
                                  {"setObjKef", 3, {L_, S_, S_}},
                                  {"outObjKef", 1, {S_}},
                                  {"setObjAnchored", 1, {S_}},
                                  {"outObjAnchored", 1, {S_}},
                                  {"setMiddlePoint", 3, {L_, M12, S_}},
                                  {"setCurve", 2, {L_, F_}},
                                  {"telePortObj", 2, {S_, S_}},
                                  {"moveasKef", 4, {S_, S_, F_, I_}},
                                  {"setAnim", 2, {S_, S_}},
                                  {"setPoint", 3, {S_, S_, I_}},
                                  {"setPointMovement", 6, {S_, L_, I_, M12, M12, I_}},
                                  {"playAnim", 2, {S_, S_}},
                                  {"stopAnim", 1, {S_}},
                                  {"setSpeed", 2, {F_, S_}},
                                  {"copyAnimTo", 2, {S_, S_}},
                                  {"setPose", 3, {S_, S_, I_}},
                                  {"loadPose", 2, {S_, S_}},
                                  {"setAnimAnchor", 3, {S_, S_, S_}},
                                  {"setClearMotion", 1, {S_}},
                                  {"offClearMotion", 1, {S_}},
                                  {"setBone", 3, {S_, S_, F_}},
                                  {"setVector", 2, {M12, S_}},
                                  {"setVectorBy", 2, {L_, S_}},
                                  {"setVectorOf", 3, {S_, S_, S_}},
                                  {"outVector", 1, {S_}},
                                  {NULL}};

/* DisPlayer 또는 obJector (형제) */
static int usesDisp(Module *m) { return mod_uses_lib(m, DIS_ID) || mod_uses_lib(m, OJE_ID); }

static void needDis(Node *e, const char *what) {
    if (!usesDisp(M)) E(e, "%s", what);
}

static const Spec *matSpec(Node *c, const Spec *sp) {
    if (!sp || strcmp(c->name, "setMaterial") || c->args.n != 5) return sp;
    if (!mod_uses_lib(M, WAK_ID))
        E(c,
          "setMaterial 의 다섯째 칸 [분할, 블렌딩, 강성, 감쇠] 은 wakppuBall 이 있어야 씁니다 — 이 파일 위쪽에 'Use wakppuBall call wak;' 을 쓰십시오");
    return &MAT5;
}

static void lambdaCheck(Node *e, InfoMap **sc, int ns);
