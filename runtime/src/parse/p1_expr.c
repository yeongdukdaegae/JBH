/* p1_expr.c — 식
 * parse.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include "../jb.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>

typedef struct {
    Tok *toks;
    int n, p;
    const char *file;
    int isLib;
    int nast;
} PS;

static __thread PS *S;

void nl_push(NodeList *l, Node *n) {
    if (l->n == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 4;
        l->v = jb_realloc(l->v, sizeof(Node *) * l->cap);
    }
    l->v[l->n++] = n;
}

Node *node_new(int k, int line, const char *file) {
    Node *n = jb_calloc(sizeof(Node));
    n->k = k;
    n->line = line;
    n->file = file;
    return n;
}

static Tok *T(void) { return &S->toks[S->p < S->n ? S->p : S->n - 1]; }

static Tok *TK(int k) {
    int q = S->p + k;
    if (q >= S->n) q = S->n - 1;
    return &S->toks[q];
}

static int isOp(const char *v) { return T()->t == T_OP && !strcmp(T()->v, v); }

static int isKw(const char *v) { return T()->t == T_KW && !strcmp(T()->v, v); }

static int LW(const char *v) { return T()->t == T_ID && !strcmp(T()->v, v); }

static char dbuf[256];

static const char *desc(Tok *t) {
    if (t->t == T_EOF) return "파일 끝";
    if (t->t == T_STR) return "문자열";
    snprintf(dbuf, sizeof dbuf, "'%s'", t->t == T_INT || t->t == T_FLOAT ? t->raw : t->v);
    return dbuf;
}

#define E(...) jb_fail(S->file, T()->line, __VA_ARGS__)
#define EL(l, ...) jb_fail(S->file, (l), __VA_ARGS__)

static Node *N(int k, int line) { return node_new(k, line, S->file); }

/* 빠진 것이 다음 줄 토큰에서 드러나면 (예: 'var int call ' 뒤 빈 줄 · 다음 줄 run) 오류 줄은 앞 토큰의 줄 (빨간 줄이
 * 엉뚱한 줄에 가지 않게) */
static int missLine(void) {
    int cur = T()->line;
    if (S->p > 0 && S->toks[S->p - 1].line < cur) return S->toks[S->p - 1].line;
    return cur;
}

static Tok *opx(const char *v) {
    if (!isOp(v)) EL(missLine(), "'%s' 이(가) 필요합니다 (현재: %s)", v, desc(T()));
    return &S->toks[S->p++];
}

static void semi(void) {
    if (!isOp(";")) EL(S->toks[S->p > 0 ? S->p - 1 : 0].line, "문장 끝에 ';' 이(가) 필요합니다");
    S->p++;
}

static Tok *ident(const char *what) {
    /* 같은 줄에 예약어를 이름으로 적음 (int to = 3; 등) */
    if ((T()->t == T_KW || T()->t == T_TYPE) && S->p > 0 && S->toks[S->p - 1].line == T()->line &&
        !(TK(1)->t == T_ID && T()->t == T_TYPE))
        E("'%s' 은(는) 예약어라 이름으로 쓸 수 없습니다 — 다른 이름을 쓰세요", T()->raw[0] ? T()->raw : T()->v);
    if (T()->t != T_ID) EL(missLine(), "%s이(가) 필요합니다 (현재: %s)", what, desc(T()));
    return &S->toks[S->p++];
}

static Node *expr(void);
static Node *primary(void);
static Node *lambdaExpr(void);
static int isFnTy(void);
static void funcParams(Node *n);
static NodeList block(void);
static Node *condOr(void);

static Node *strN(const char *s, int line, int lit) {
    Node *n = N(N_STR, line);
    n->str = jb_strdup(s);
    n->lit = lit;
    return n;
}

static Node *numN(double v, int line) {
    Node *n = N(N_NUM, line);
    n->num = v;
    snprintf(n->raw, sizeof n->raw, "%g", v);
    return n;
}

static Node *binN(int op, Node *a, Node *b, int line) {
    Node *n = N(N_BIN, line);
    n->op = op;
    n->a = a;
    n->b = b;
    return n;
}

static Node *unN(int op, Node *e, int line) {
    Node *n = N(N_UN, line);
    n->op = op;
    n->a = e;
    return n;
}

/* 오브젝트 속성 이름 → 키 */
static int strieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return !*a && !*b;
}

int obj_prop_key(const char *p) {
    static const struct {
        const char *n;
        int k;
    } T_[] = {{"position", K_POS},
              {"pos", K_POS},
              {"coord", K_POS},
              {"scale", K_SCALE},
              {"color", K_COLOR},
              {"text", K_TEXT},
              {"velocity", K_VEL},
              {"vel", K_VEL},
              {"istrigged", K_ISTRIG},
              {"istriggered", K_ISTRIG},
              {"triggedid", K_TRIGID},
              {"triggeredid", K_TRIGID},
              {"iscollided", K_ISCOL},
              {"collidedobj", K_COLID},
              {"collidedobjid", K_COLOID},
              {"collidedpointx", K_COLPX},
              {"collidedpointy", K_COLPY},
              {"collidedpointz", K_COLPZ},
              {"zpos", K_ZPOS},
              {"zvel", K_ZVEL},
              {"zscale", K_ZSCALE},
              {"angle", K_ANGLE},
              {"anim", K_ANIM},
              {"animend", K_ANIMEND},
              {NULL, 0}};

    for (int i = 0; T_[i].n; i++)
        if (strieq(T_[i].n, p)) return T_[i].k;
    return 0;
}

static int keepOf(const char *p, int *k, int *i) { /* Xpos · Ypos · Xscale · Yscale · Xvel · Yvel */

    static const struct {
        const char *n;
        int k, i;
    } T_[] = {{"xscale", K_SCALE, 0}, {"yscale", K_SCALE, 1}, {"xpos", K_POS, 0}, {"ypos", K_POS, 1},
              {"xvel", K_VEL, 0},     {"yvel", K_VEL, 1},     {NULL, 0, 0}};

    for (int q = 0; T_[q].n; q++)
        if (strieq(T_[q].n, p)) {
            *k = T_[q].k;
            *i = T_[q].i;
            return 1;
        }
    return 0;
}

/* obj.id.Xpos → idx(objprop(Position), 1, 1 or 2) */
static Node *objComp(int line, const char *id, const char *prop) {
    int k, i;
    if (!keepOf(prop, &k, &i)) return NULL;
    Node *base = N(N_OBJPROP, line);
    base->id = id;
    base->key = k;
    base->prop = k == K_POS ? "Position" : k == K_SCALE ? "Scale" : "Velocity";
    Node *x = N(N_IDX, line);
    x->a = base;
    x->b = numN(1, line);
    x->c = numN(i + 1, line);
    return x;
}

/* collidedObjId.2 · collidedPointX.1 …: 닿은 상대 / 접점의 번호 (1 부터 · 가운데에 가까운 순) — 렉서는 "." 다음 수
 * 토큰을 줌 */
static int hitKey(const char *p) {
    int k = obj_prop_key(p);
    return k >= K_COLOID && k <= K_COLPZ;
}

static int idxNext(void) {
    return isOp(".") && S->p + 1 < S->n && (S->toks[S->p + 1].t == T_INT || S->toks[S->p + 1].t == T_FLOAT);
}

static Node *hitIdx(Node *x) {
    if (x->k != N_OBJPROP || x->key < K_COLOID || x->key > K_COLPZ || !idxNext()) return x;
    S->p++;
    Tok *t = &S->toks[S->p++];
    if (t->t != T_INT || t->num < 1 || t->num > 1e6)
        EL(t->line, "'%s.' 다음 번호는 1 이상의 정수입니다 (가운데에 가까운 순 · 받은 값: %s)", x->prop, t->raw);
    x->hitK = (int)t->num;
    return x;
}

static int isIdStart(unsigned char c) {
    return c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0x80;
}

static int isIdChar(unsigned char c) { return isIdStart(c) || (c >= '0' && c <= '9'); }

static int scanId(const char *s, int i) {
    if (!isIdStart((unsigned char)s[i])) return -1;
    while (isIdChar((unsigned char)s[i])) i++;
    return i;
}

/* "...%이름%..." → "" + 이름 + "..." */
static Node *strNode(Tok *t) {
    const char *s = t->v;
    if (!strchr(s, '%') || !strcmp(t->raw, "link"))
        return strN(s, t->line, 1); /* 링크 [[…]] 의 주소는 %…% 를 읽지 않음 */
    NodeList parts = {0};
    size_t cap = strlen(s) + 1, ln = 0;
    char *lit = jb_alloc(cap);
    lit[0] = 0;
#define FLUSH() \
    do { \
        if (ln) { \
            lit[ln] = 0; \
            nl_push(&parts, strN(lit, t->line, 0)); \
            ln = 0; \
        } \
    } while (0)
    int i = 0, L = (int)strlen(s);
    while (i < L) {
        char c = s[i];
        if (c == '%') {
            if (s[i + 1] == '%') {
                lit[ln++] = '%';
                i += 2;
                continue;
            }
            /* %a% · %a.b% · %a.b.c% */
            int segs[3][2], ns = 0, j = i + 1, okm = 0;
            for (;;) {
                int e = scanId(s, j);
                if (e < 0) break;
                segs[ns][0] = j;
                segs[ns][1] = e;
                ns++;
                j = e;
                if (s[j] == '%') {
                    okm = 1;
                    break;
                }
                if (s[j] == '.' && ns < 3) {
                    j++;
                    continue;
                }
                break;
            }
            if (!okm) { /* %리스트[번호]% 등 — 앞부분 이름(.이름) 다음 [ */
                int e0 = scanId(s, i + 1);
                if (e0 > 0) {
                    int jj = e0;
                    if (s[jj] == '.') {
                        int e1 = scanId(s, jj + 1);
                        if (e1 > 0) jj = e1;
                        else jj = -1;
                    }
                    if (jj > 0 && s[jj] == '[') {
                        int ok = 0;
                        while (s[jj] == '[') {
                            int d = 0, k = jj;
                            for (; k < L; k++) {
                                if (s[k] == '[') d++;
                                else if (s[k] == ']' && --d == 0) break;
                                else if (s[k] == '%' || s[k] == '"') break;
                            }
                            if (k >= L || s[k] != ']') break;
                            jj = k + 1;
                            ok = 1;
                        }
                        if (ok && s[jj] == '%') {
                            char *src = jb_strndup(s + i + 1, jj - i - 1);
                            int nt;
                            Tok *sub = jb_lex(src, S->file, &nt);
                            for (int q = 0; q < nt; q++) sub[q].line = t->line;
                            PS sv = *S;
                            S->toks = sub;
                            S->n = nt;
                            S->p = 0;
                            Node *e = primary();
                            if (T()->t != T_EOF) {
                                int l2 = t->line;
                                *S = sv;
                                EL(l2, "문자열 안의 %%%s%% 은(는) 변수[번호] 형태여야 합니다", src);
                            }
                            *S = sv;
                            FLUSH();
                            nl_push(&parts, e);
                            i = jj + 1;
                            free(src);
                            continue;
                        }
                    }
                }
            }
            if (okm) {
                const char *sg[3];
                for (int q = 0; q < ns; q++) sg[q] = jb_intern(s + segs[q][0], segs[q][1] - segs[q][0]);
                int isObj = !strcmp(sg[0], "obj") && ns > 1;
                const char *oid = isObj && ns == 3 ? sg[1] : NULL, *on = isObj ? sg[ns - 1] : NULL;
                Node *comp = isObj ? objComp(t->line, oid, on) : NULL;
                int key = isObj && !comp ? obj_prop_key(on) : 0;
                int ovar = isObj && !comp && !key && oid != NULL;
                if (!isObj || comp || key || ovar) {
                    FLUSH();
                    if (comp) nl_push(&parts, comp);
                    else if (key) {
                        Node *x = N(N_OBJPROP, t->line);
                        x->id = oid;
                        x->prop = on;
                        x->key = key;
                        nl_push(&parts, x);
                    } else if (ovar) {
                        Node *x = N(N_OBJVAR, t->line);
                        x->id = oid;
                        x->name = on;
                        nl_push(&parts, x);
                    } else if (ns == 2) {
                        Node *x = N(N_MEMBER, t->line);
                        x->lib = sg[0];
                        x->name = sg[1];
                        nl_push(&parts, x);
                    }
                    /* %jaw.pad.LX% */
                    else if (ns == 3 && pad_name(sg[1]) >= 0) {
                        Node *x = N(N_MEMBER, t->line);
                        x->lib = sg[0];
                        x->name = jb_intern_cat(jb_intern_cat(sg[1], "."), sg[2]);
                        nl_push(&parts, x);
                    } else if (ns == 3 && !strcmp(sg[2], "length")) { /* %zz.items.length% */
                        Node *x = N(N_MEMBER, t->line), *f = N(N_FIELD, t->line);
                        x->lib = sg[0];
                        x->name = sg[1];
                        f->a = x;
                        f->name = sg[2];
                        nl_push(&parts, f);
} else {
                        Node *x = N(N_ID, t->line);
                        x->name = sg[0];
                        nl_push(&parts, x);
                    } /* 편집기와 같이: 첫 이름 */
                    i = j + 1;
                    continue;
                }
            }
        }
        lit[ln++] = c;
        i++;
    }
    if (!parts.n) {
        lit[ln] = 0;
        Node *r = strN(lit, t->line, 1);
        free(lit);
        return r;
    }
    FLUSH();
    free(lit);
    Node *e = strN("", t->line, 0);
    for (int q = 0; q < parts.n; q++) e = binN('+', e, parts.v[q], t->line);
    e->lit = 1;
    free(parts.v);
    return e;
#undef FLUSH
}

static Node *withIdx(Node *base) {
    while (isOp("[")) {
        Tok *o = &S->toks[S->p++];
        Node *i = expr();
        if (isOp("]")) {
            S->p++;
            Node *x = N(N_IDX, o->line);
            x->a = base;
            x->b = i;
            base = x;
            continue;
        }
        if (!isOp(",")) E("행렬 성분은 [행, 열], 리스트 항목은 [번호] 로 씁니다 (예: m[1, 2] · list[3])");
        S->p++;
        Node *j = expr();
        opx("]");
        Node *x = N(N_IDX, o->line);
        x->a = base;
        x->b = i;
        x->c = j;
        base = x;
    }
    return base;
}

static Node *matLit(Tok *t) {
    Node *m = N(N_MAT, t->line);
    if (isOp("]")) {
        S->p++;
        m->empty = 1;
        m->nrows = 1;
        m->rowLen = jb_calloc(sizeof(int));
        return m;
    }
    int cap = 4;
    m->rowLen = jb_calloc(sizeof(int) * cap);
    m->nrows = 1;
    for (;;) {
        nl_push(&m->args, expr());
        m->rowLen[m->nrows - 1]++;
        if (isOp(",")) {
            S->p++;
            continue;
        }
        if (isOp("|")) {
            S->p++;
            if (m->nrows == cap) {
                cap *= 2;
                m->rowLen = jb_realloc(m->rowLen, sizeof(int) * cap);
            }
            m->rowLen[m->nrows++] = 0;
            continue;
        }
        break;
    }
    opx("]");
    for (int r = 1; r < m->nrows; r++)
        if (m->rowLen[r] != m->rowLen[0]) {
            char b[256] = "";
            for (int q = 0; q < m->nrows; q++) {
                char x[16];
                snprintf(x, sizeof x, "%s%d", q ? " / " : "", m->rowLen[q]);
                strcat(b, x);
            }
            EL(t->line, "행렬의 각 행은 성분 개수가 같아야 합니다 (%s)", b);
        }
    return m;
}

/* obj.id.Position · obj.Xscale · obj.id.변수 */
static Node *objRef(Tok *t) {
    opx(".");
    Tok *a = ident("오브젝트 id (또는 Xscale · Yscale · Xpos · Ypos)");
    /* obj.collidedObjId.2 (귀속된 파일) */
    if (hitKey(a->v) && idxNext()) {
        Node *x = N(N_OBJPROP, t->line);
        x->id = NULL;
        x->prop = a->v;
        x->key = obj_prop_key(a->v);
        return hitIdx(x);
    }
    if (isOp(".")) {
        S->p++;
        Tok *b = ident(
            "속성 이름 (Position, Scale, Velocity, Color, Text, Xpos, Ypos, Xscale, Yscale, Xvel, Yvel) 또는 귀속된 파일의 변수 이름");
        Node *comp = objComp(t->line, a->v, b->v);
        if (comp) return comp;
        int key = obj_prop_key(b->v);
        if (!key) {
            Node *x = N(N_OBJVAR, t->line);
            x->id = a->v;
            x->name = b->v;
            return x;
        }
        Node *x = N(N_OBJPROP, t->line);
        x->id = a->v;
        x->prop = b->v;
        x->key = key;
        return hitIdx(x);
    }
    int k, i;
    if (keepOf(a->v, &k, &i)) {
        Node *x = N(N_OBJKEEP, t->line);
        x->name = a->v;
        x->keepK = k;
        x->keepI = i;
        return x;
    }
    int key = obj_prop_key(a->v);
    if (key) {
        Node *x = N(N_OBJPROP, t->line);
        x->id = NULL;
        x->prop = a->v;
        x->key = key;
        return hitIdx(x);
    }
    EL(a->line,
       "'obj.%s' 을(를) 알 수 없습니다 — obj.id.Position 처럼 쓰거나, obj.Xscale · obj.Yscale · obj.Xpos · obj.Ypos · obj.Xvel · obj.Yvel 을 쓰세요",
       a->v);
    return NULL;
}

static void camFix(Node *x, const char *pre, const char *what, int line) {
    if (x->k == N_IDX) {
        camFix(x->a, pre, what, line);
        return;
    }
    if (x->k == N_OBJPROP || x->k == N_OBJVAR) {
        if (!x->id) EL(line, "%s는 %s.id.%s 처럼 id 를 써야 합니다", what, pre, x->prop ? x->prop : x->name);
        x->id = jb_in(jb_fmt("%s.%s", pre, x->id));
        return;
    }
    EL(line, "%s는 %s.id.Position · %s.id.Xpos 처럼 씁니다", what, pre, pre);
}

static Node *camRef(Tok *t) {
    Node *r = objRef(t);
    camFix(r, t->v, !strcmp(t->v, "cam") ? "카메라" : "스피커", t->line);
    return r;
}

static NodeList argsList(void) {
    NodeList a = {0};
    opx("(");
    if (!isOp(")")) {
        for (;;) {
            nl_push(&a, expr());
            if (isOp(",")) {
                S->p++;
                continue;
            }
            break;
        }
    }
    opx(")");
    return a;
}

static Node *callN(int line, const char *lib, const char *name) {
    Node *c = N(N_CALL, line);
    c->lib = lib;
    c->name = name;
    return c;
}

/* returnVal(값) = 값을 돌려주는 return(값) 의 새 이름 (return(값) 도 그대로) · 반복 처음으로 가는 return 은 이름 그대로 */
static Node *retVal(Node *c) {
    if (c->name && !strcmp(c->name, "returnVal")) {
        if (c->args.n == 0) {
            c->name = "__leave";
            return c;
        } /* returnVal; = 값 없는 함수에서 바로 빠져나감 */
        if (c->args.n != 1)
            E("returnVal 은 값 하나를 돌려줄 때 씁니다 (예: returnVal(x * 2);) — 값 없이 함수를 끝내려면 returnVal(); · 반복 처음으로 돌아가려면 return() 을 쓰세요");
        c->name = "return";
    }
    return c;
}

/* data.이름.명령어(…) — data 변수의 일부분 (getPart · setPart) */
static Node *dataRef(int k, Tok *t) {
    S->p++;
    opx(".");
    Tok *a = ident("data 변수 이름");
    opx(".");
    Tok *f = ident("명령어 이름 (getPart · setPart · f64 · i32 · u8 · size · setF64 · setI32 · setU8)");
    if (!isOp("(")) EL(f->line, "'data.%s.%s' 다음에는 ( ) 가 필요합니다", a->v, f->v);
    static const char *GET[] = {"getPart", "f64", "i32", "u8", "size", NULL},
                      *SET[] = {"setPart", "setF64", "setI32", "setU8", NULL};
    int g = -1, st = -1;
    for (int i = 0; GET[i]; i++)
        if (!strcmp(f->v, GET[i])) g = i;
    for (int i = 0; SET[i]; i++)
        if (!strcmp(f->v, SET[i])) st = i;
    if (g < 0 && st < 0)
        EL(f->line,
           "data 변수의 명령어는 getPart · setPart · f64 · i32 · u8 · size · setF64 · setI32 · setU8 입니다 (받은 이름: %s)",
           f->v);
    if (k == N_DPART && g < 0)
        EL(f->line, "%s 는 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 문장으로 씁니다 (data.이름.%s(…);)", f->v,
           f->v);
    if (k == N_DSET && st < 0)
        EL(f->line, "%s 는 값을 돌려주는 식이라 단독으로 쓸 수 없습니다 (예: var %s call v = data.이름.%s(…);)", f->v,
           !strcmp(f->v, "f64")       ? "float"
           : !strcmp(f->v, "getPart") ? "data"
                                      : "int",
           f->v);
    Node *n = N(k, t->line);
    n->name = a->v;
    n->str = (g > 0 || st > 0) ? f->v : NULL;
    n->args = argsList();
    return n;
}

/* 값.필드.필드[번호] … — 사용자 정의 타입의 필드 (검사기가 타입인지 봄) */
static Node *fieldChain(Node *x) {
    while (isOp(".") && TK(1)->t == T_ID) {
        S->p++;
        Tok *f = ident("필드 이름");
        if (isOp("(") && (!strcmp(f->v, "add") || !strcmp(f->v, "insert") || !strcmp(f->v, "remove") ||
                          !strcmp(f->v, "clear") || !strcmp(f->v, "find"))) { /* zz.items.add(5) · hero.bag.find(2) */
            Node *c = callN(f->line, NULL, f->v);
            c->a = (Node *)x;
            c->args = argsList();
            return c;
        }
        if (isOp("("))
            EL(f->line, "'.%s' 다음에 ( ) 를 쓸 수 없습니다 — 타입의 필드는 값이고, 함수는 %s(값) 처럼 부릅니다", f->v,
               f->v);
        Node *n = N(N_FIELD, f->line);
        n->a = x;
        n->name = f->v;
        x = withIdx(n);
    }
    return x;
}

static char *tyText1(const char *what);

/* 식 · 문장 머리에는 형식이 오지 않음 → 형식 낱말 = 이름 (lex.c 가 raw 를 남긴 것 · data 는 빼냄) */
static void dblName(Tok *t) {
    if (t->t == T_TYPE && t->raw[0]) {
        t->t = T_ID;
        t->v = jb_in(t->raw);
    }
}

/* 값 자리의 조건: [p] or [q] · ([p] and [q]) or [r] — 짝이 되는 괄호 뒤에 잇는 말이 오면 조건 (아니면 행렬 · 묶음) */
static int condVal(void) {
    int k = 0, d = 0;
    if (isOp("(") && !(TK(1)->t == T_OP && !strcmp(TK(1)->v, "[")) && !(TK(1)->t == T_ID && !strcmp(TK(1)->v, "not")))
        return 0;
    for (;; k++) {
        Tok *t = TK(k);
        if (t->t == T_EOF) return 0;
        if (t->t != T_OP) continue;
        if (!strcmp(t->v, "[") || !strcmp(t->v, "(") || !strcmp(t->v, "{")) d++;
        else if (!strcmp(t->v, "]") || !strcmp(t->v, ")") || !strcmp(t->v, "}")) {
            if (--d == 0) break;
        }
    }
    Tok *w = TK(k + 1), *n = TK(k + 2);
    if (!((w->t == T_ID && (!strcmp(w->v, "and") || !strcmp(w->v, "or") || !strcmp(w->v, "xor") ||
                            !strcmp(w->v, "nand") || !strcmp(w->v, "nor"))) ||
          (w->t == T_OP && (!strcmp(w->v, "&&") || !strcmp(w->v, "||")) && isOp("["))))
        return 0;
    return (n->t == T_OP && (!strcmp(n->v, "[") || !strcmp(n->v, "("))) || (n->t == T_ID && !strcmp(n->v, "not"));
}

static Node *primary(void) {
    Tok *t = T();
    if (t->t == T_TYPE && S->p > 0 && S->toks[S->p - 1].t == T_OP && !strcmp(S->toks[S->p - 1].v, ",") &&
        TK(1)->t == T_OP && (!strcmp(TK(1)->v, ")") || (!strcmp(t->v, "matrix") && !strcmp(TK(1)->v, "[")))) {
        Node *n = N(N_STR, t->line);
        n->str = tyText1("값의");
        n->tyLit = 1;
        return n; /* 마지막 값 자리의 형식 낱말 (jaw.transmittToOther("id", 값, int) · jaw.TmCn("id", matrix[1, 3])) — 다른 곳은 검사기가 막음 */
    }
    dblName(t);
    if (t->t == T_TYPE && !strcmp(t->v, "data") && TK(1)->t == T_OP && !strcmp(TK(1)->v, "."))
        return dataRef(N_DPART, t);
    if (t->t == T_INT || t->t == T_FLOAT) {
        S->p++;
        Node *n = N(N_NUM, t->line);
        n->num = t->num;
        n->isFloat = t->t == T_FLOAT;
        snprintf(n->raw, sizeof n->raw, "%s", t->raw);
        return n;
    }
    if (t->t == T_STR) {
        S->p++;
        return strNode(t);
    }
    if (t->t == T_KW && (!strcmp(t->v, "true") || !strcmp(t->v, "false"))) {
        S->p++;
        Node *n = N(N_BOOL, t->line);
        n->num = !strcmp(t->v, "true");
        return n;
    }
    if (LW("not") && TK(1)->t == T_OP && !strcmp(TK(1)->v, "[") && TK(1)->line == t->line) return condOr();
    if (t->t == T_OP && !strcmp(t->v, "(")) {
        if (condVal()) return condOr();
        S->p++;
        Node *e = expr();
        opx(")");
        return e;
    }
    if (isFnTy()) return lambdaExpr(); /* 익명 함수 */
    if (t->t == T_OP && !strcmp(t->v, "[")) {
        if (condVal()) return condOr();
        S->p++;
        return matLit(t);
    }
    if (t->t == T_KW && !strcmp(t->v, "obj")) {
        S->p++;
        Node *r = objRef(t);
        return r->k == N_OBJPROP || r->k == N_OBJVAR ? withIdx(r) : r;
    }
    if (t->t == T_KW && (!strcmp(t->v, "cam") || !strcmp(t->v, "spk"))) {
        S->p++;
        Node *r = camRef(t);
        return r->k == N_OBJPROP || r->k == N_OBJVAR ? withIdx(r) : r;
    }
    if (t->t == T_ID) {
        S->p++;
        if (isOp(".")) {
            S->p++;
            /* tra.cave.id.rooms · roomSizes · roomCount */
            if (T()->t == T_ID && !strcmp(T()->v, "cave") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".") &&
                TK(2)->t == T_ID && TK(3)->t == T_OP && !strcmp(TK(3)->v, ".") && TK(4)->t == T_ID) {
                S->p += 2;
                Tok *a = T();
                S->p += 2;
                Tok *f = T();
                S->p++;
                if (strcmp(f->v, "rooms") && strcmp(f->v, "roomSizes") && strcmp(f->v, "roomCount"))
                    EL(f->line, "'%s.cave.%s.' 다음에는 rooms · roomSizes · roomCount 를 씁니다 (받은 값: %s)", t->v,
                       a->v, f->v);
                Node *c = callN(t->line, t->v,
                                !strcmp(f->v, "rooms")       ? "cave.rooms"
                                : !strcmp(f->v, "roomSizes") ? "cave.roomSizes"
                                                             : "cave.roomCount");
                nl_push(&c->args, strN(a->v, a->line, 0));
                return c;
            }
            /* can.input.id.text · done (입력칸) */
            if (T()->t == T_ID && !strcmp(T()->v, "input") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".") &&
                TK(2)->t == T_ID && TK(3)->t == T_OP && !strcmp(TK(3)->v, ".") && TK(4)->t == T_ID) {
                S->p += 2;
                Tok *a = T();
                S->p += 2;
                Tok *f = T();
                S->p++;
                if (strcmp(f->v, "text") && strcmp(f->v, "done"))
                    EL(f->line, "'%s.input.%s.' 다음에는 text 나 done 을 씁니다 (받은 값: %s)", t->v, a->v, f->v);
                Node *c = callN(t->line, t->v, !strcmp(f->v, "text") ? "input.text" : "input.done");
                nl_push(&c->args, strN(a->v, a->line, 0));
                return c;
            }
            /* can.slider.id.value · held · done (슬라이더) */
            if (T()->t == T_ID && !strcmp(T()->v, "slider") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".") &&
                TK(2)->t == T_ID && TK(3)->t == T_OP && !strcmp(TK(3)->v, ".") && TK(4)->t == T_ID) {
                S->p += 2;
                Tok *a = T();
                S->p += 2;
                Tok *f = T();
                S->p++;
                if (strcmp(f->v, "value") && strcmp(f->v, "held") && strcmp(f->v, "done"))
                    EL(f->line, "'%s.slider.%s.' 다음에는 value · held · done 을 씁니다 (받은 값: %s)", t->v, a->v,
                       f->v);
                Node *c = callN(t->line, t->v,
                                !strcmp(f->v, "value")  ? "slider.value"
                                : !strcmp(f->v, "held") ? "slider.held"
                                                        : "slider.done");
                nl_push(&c->args, strN(a->v, a->line, 0));
                return c;
            }
            /* can.video.id.time · length · done (동영상) */
            if (T()->t == T_ID && !strcmp(T()->v, "video") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".") &&
                TK(2)->t == T_ID && TK(3)->t == T_OP && !strcmp(TK(3)->v, ".") && TK(4)->t == T_ID) {
                S->p += 2;
                Tok *a = T();
                S->p += 2;
                Tok *f = T();
                S->p++;
                if (strcmp(f->v, "time") && strcmp(f->v, "length") && strcmp(f->v, "done"))
                    EL(f->line, "'%s.video.%s.' 다음에는 time · length · done 을 씁니다 (받은 값: %s)", t->v, a->v,
                       f->v);
                Node *c = callN(t->line, t->v,
                                !strcmp(f->v, "time")     ? "video.time"
                                : !strcmp(f->v, "length") ? "video.length"
                                                          : "video.done");
                nl_push(&c->args, strN(a->v, a->line, 0));
                return c;
            }
            if (isKw("cam") || isKw("spk")) { /* seo.cam.id.setZoom(…) · sou.spk.id.belongto(…) */
                const char *sub = T()->v;
                S->p++;
                opx(".");
                Tok *a = ident(!strcmp(sub, "cam") ? "카메라 id" : "스피커 id");
                opx(".");
                Tok *f = ident("명령어 이름");
                if (!isOp("("))
                    EL(f->line, "'%s.%s.%s.%s' 다음에는 ( ) 가 필요합니다 (명령어 호출)", t->v, sub, a->v, f->v);
                Node *c = callN(t->line, t->v, f->v);
                c->sub = sub;
                nl_push(&c->args, strN(a->v, a->line, 0));
                NodeList r = argsList();
                for (int q = 0; q < r.n; q++) nl_push(&c->args, r.v[q]);
                return c;
            }
            if (isKw("obj")) { /* can.obj.id.isMouseTouched · col.obj.id.isCollided · mag.obj.id.runAnime(…) */
                S->p++;
                opx(".");
                Tok *a = ident("오브젝트 id");
                if (isOp("(")) {
                    Node *c = callN(t->line, t->v, a->v);
                    c->args = argsList();
                    c->canObj = 1;
                    return c;
                }
                const char *id = a->v, *prop;
                if (hitKey(id) && idxNext()) {
                    prop = id;
                    id = NULL;
                } /* col.obj.collidedObjId.2 (귀속된 파일) */
                else if (isOp(".")) {
                    S->p++;
                    prop = ident("속성 이름 (isMouseTouched · IsButtonClicked)")->v;
                } else {
                    prop = a->v;
                    id = NULL;
                }
                if (id && isOp("(")) {
                    Node *idn = strN(id, a->line, 0);
                    NodeList as = argsList();
                    Node *c = callN(t->line, t->v, prop);
                    c->canObj = 1;
                    c->objId = 1;
                    if (!strcmp(prop, "setExistableScene")) {
                        for (int q = 0; q < as.n; q++) nl_push(&c->args, as.v[q]);
                        nl_push(&c->args, idn);
                    } else {
                        nl_push(&c->args, idn);
                        for (int q = 0; q < as.n; q++) nl_push(&c->args, as.v[q]);
                    }
                    return c;
                }
                { /* jook.obj.id.angle.X · Y · Z (3D 모델 회전 · 도) · 귀속된 파일에서는 jook.obj.angle.X */
                    int ax = -1;
                    const char *aid = id;
                    if (id && strieq(prop, "angle") && isOp(".")) {
                        S->p++;
                        const char *w = ident("X · Y · Z")->v;
                        ax = strieq(w, "x") ? 0 : strieq(w, "y") ? 1 : strieq(w, "z") ? 2 : -2;
                        if (ax == -2)
                            EL(a->line, "'%s.obj.%s.angle.' 다음에는 X · Y · Z 를 씁니다 (받은 이름: %s)", t->v, id, w);
                    } else if (id && !strcmp(id, "angle") &&
                               (strieq(prop, "x") || strieq(prop, "y") || strieq(prop, "z"))) {
                        ax = strieq(prop, "x") ? 0 : strieq(prop, "y") ? 1 : 2;
                        aid = NULL;
                    }
                    if (ax >= 0) {
                        Node *x = N(N_OBJPROP, t->line);
                        x->id = aid;
                        x->prop = ax == 0 ? "angle.X" : ax == 1 ? "angle.Y" : "angle.Z";
                        x->key = K_ROTX + ax;
                        x->colLib = t->v;
                        return x;
                    }
                }
                /* wak.obj.id.squashable · softBody (bit · 읽고 쓰기) */
                if (strieq(prop, "squashable") || strieq(prop, "softbody")) {
                    Node *x = N(N_OBJPROP, t->line);
                    x->id = id;
                    x->prop = strieq(prop, "squashable") ? "squashable" : "softBody";
                    x->key = strieq(prop, "squashable") ? K_WSQ : K_WSB;
                    x->colLib = t->v;
                    return x;
                }
                /* wak.obj.id.deformable (bit · 읽고 쓰기 · 가변체) */
                if (strieq(prop, "deformable")) {
                    Node *x = N(N_OBJPROP, t->line);
                    x->id = id;
                    x->prop = "deformable";
                    x->key = K_WDF;
                    x->colLib = t->v;
                    return x;
                }
                /* wak.obj.id.pieces (int · 읽기 전용 · 갈라진 조각 수) */
                if (strieq(prop, "pieces")) {
                    Node *x = N(N_OBJPROP, t->line);
                    x->id = id;
                    x->prop = "pieces";
                    x->key = K_WPC;
                    x->colLib = t->v;
                    return x;
                }
                if (strieq(prop, "iscollided") || strieq(prop, "collidedobj")) {
                    Node *x = N(N_OBJPROP, t->line);
                    x->id = id;
                    x->prop = prop;
                    x->key = strieq(prop, "iscollided") ? K_ISCOL : K_COLID;
                    x->colLib = t->v;
                    return x;
                }
                /* col.obj.id.collidedObjId(.번호) · collidedPointX/Y/Z(.번호) */
                if (hitKey(prop)) {
                    Node *x = N(N_OBJPROP, t->line);
                    x->id = id;
                    x->prop = prop;
                    x->key = obj_prop_key(prop);
                    x->colLib = t->v;
                    return hitIdx(x);
                }
                if (strieq(prop, "animeframe")) {
                    Node *x = N(N_OBJPROP, t->line);
                    x->id = id;
                    x->prop = prop;
                    x->key = K_ANIFR;
                    x->colLib = t->v;
                    return x;
                }
                if (strieq(prop, "isbuttonpushed") || strieq(prop, "isbuttonrelease") ||
                    strieq(prop, "isbuttonreleased")) {
                    Node *x = N(N_CANOBJ, t->line);
                    x->lib = t->v;
                    x->id = id;
                    x->prop = prop;
                    x->btn = strieq(prop, "isbuttonpushed") ? 'p' : 'r';
                    return x;
                }
                /* 오른쪽 단추: IsButtonRightClicked · RightPushed · RightRelease */
                int rk = strieq(prop, "isbuttonrightclicked")   ? 'C'
                         : strieq(prop, "isbuttonrightpushed") ? 'P'
                         : strieq(prop, "isbuttonrightrelease") || strieq(prop, "isbuttonrightreleased") ? 'R'
                                                                                                         : 0;
                if (rk) {
                    Node *x = N(N_CANOBJ, t->line);
                    x->lib = t->v;
                    x->id = id;
                    x->prop = prop;
                    x->btn = rk;
                    return x;
                }
                /* jook.obj.id.isTouched — 마우스가 올라가 있음 · 손가락이 닿아 있음 */
                if (strieq(prop, "istouched")) {
                    Node *x = N(N_CANOBJ, t->line);
                    x->lib = t->v;
                    x->id = id;
                    x->prop = "isTouched";
                    x->btn = 't';
                    return x;
                }
                if (!strieq(prop, "ismousetouched") && !strieq(prop, "isbuttonclicked"))
                    EL(a->line, "'%s.obj.id.' 다음에는 isMouseTouched 나 IsButtonClicked 를 씁니다 (받은 이름: %s)",
                       t->v, prop);
                Node *x = N(N_CANOBJ, t->line);
                x->lib = t->v;
                x->id = id;
                x->prop = prop;
                x->btn = strieq(prop, "isbuttonclicked") ? 'c' : 0;
                return x;
            }
            /* kef.vec.벡터id.X · Y · Z (float · 읽기 전용) */
            if (T()->t == T_ID && !strcmp(T()->v, "vec") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".")) {
                S->p += 2;
                Tok *a = ident("벡터 id");
                opx(".");
                Tok *w = ident("X · Y · Z");
                if (!strieq(w->v, "x") && !strieq(w->v, "y") && !strieq(w->v, "z"))
                    EL(w->line, "'%s.vec.%s.' 다음에는 X · Y · Z 를 씁니다 (받은 이름: %s)", t->v, a->v, w->v);
                Node *c = callN(t->line, t->v, "vec.");
                nl_push(&c->args, strN(a->v, a->line, 0));
                nl_push(&c->args, strN(strieq(w->v, "x") ? "X" : strieq(w->v, "y") ? "Y" : "Z", w->line, 0));
                return c;
            }
            Tok *m = ident("명령어/변수 이름");
            if (isOp("(")) {
                Node *c = callN(t->line, t->v, m->v);
                c->args = argsList();
                return retVal(c);
            }
            Node *x = N(N_MEMBER, t->line);
            x->lib = t->v;
            x->name = m->v;
            return fieldChain(withIdx(x));
        }
        if (isOp("(")) {
            Node *c = callN(t->line, NULL, t->v);
            c->args = argsList();
            return fieldChain(retVal(c));
        }
        Node *x = N(N_ID, t->line);
        x->name = t->v;
        return fieldChain(withIdx(x));
    }
    E("값(식)이 필요합니다 (현재: %s)", desc(t));
    return NULL;
}

static Node *condUnit(void);
static int incOp(void);

static Node *unary(void) {
    /* not 을 값 계산에서도 — var bit b = not [x > 1]; · not done */
    if (T()->t == T_ID && !strcmp(T()->v, "not") && !getenv("JDH_OLDNOT")) {
        Tok *o = &S->toks[S->p++];
        Node *x = (T()->t == T_OP && (!strcmp(T()->v, "[") || !strcmp(T()->v, "("))) ? condUnit() : unary();
        return unN('!', x, o->line);
    }
    if (T()->t == T_OP && !strcmp(T()->v, "+") && incOp())
        E("++ · -- 는 값 안에서는 쓸 수 없습니다 — 따로 한 문장으로 쓰세요 (예: i++;)");
    if (T()->t == T_OP && (!strcmp(T()->v, "-") || !strcmp(T()->v, "!"))) {
        Tok *o = &S->toks[S->p++];
        return unN(o->v[0], unary(), o->line);
    }
    return primary();
}

static int NOTJ(const char *v) {
    return !strcmp(v, "and") || !strcmp(v, "or") || !strcmp(v, "xor") || !strcmp(v, "nand") || !strcmp(v, "nor") ||
           !strcmp(v, "not");
}
