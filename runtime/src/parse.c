/* 파서 — 편집기의 parse() 를 그대로 옮김 */
#include "jb.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>

typedef struct { Tok *toks; int n, p; const char *file; int isLib; int nast; } PS;
static __thread PS *S;

void nl_push(NodeList *l, Node *n) {
    if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 4; l->v = jb_realloc(l->v, sizeof(Node*) * l->cap); }
    l->v[l->n++] = n;
}
Node *node_new(int k, int line, const char *file) { Node *n = jb_calloc(sizeof(Node)); n->k = k; n->line = line; n->file = file; return n; }

static Tok *T(void) { return &S->toks[S->p < S->n ? S->p : S->n - 1]; }
static Tok *TK(int k) { int q = S->p + k; if (q >= S->n) q = S->n - 1; return &S->toks[q]; }
static int isOp(const char *v) { return T()->t == T_OP && !strcmp(T()->v, v); }
static int isKw(const char *v) { return T()->t == T_KW && !strcmp(T()->v, v); }
static int LW(const char *v) { return T()->t == T_ID && !strcmp(T()->v, v); }
static char dbuf[256];
static const char *desc(Tok *t) {
    if (t->t == T_EOF) return "파일 끝";
    if (t->t == T_STR) return "문자열";
    snprintf(dbuf, sizeof dbuf, "'%s'", t->t == T_INT || t->t == T_FLOAT || t->t == T_IMAG ? t->raw : t->v); return dbuf;
}
#define E(...) jb_fail(S->file, T()->line, __VA_ARGS__)
#define EL(l, ...) jb_fail(S->file, (l), __VA_ARGS__)
static Node *N(int k, int line) { return node_new(k, line, S->file); }
/* 빠진 것이 다음 줄 토큰에서 드러나면 (예: 'var int call ' 뒤 빈 줄 · 다음 줄 run) 오류 줄은 앞 토큰의 줄 (빨간 줄이 엉뚱한 줄에 가지 않게) */
static int missLine(void) { int cur = T()->line; if (S->p > 0 && S->toks[S->p - 1].line < cur) return S->toks[S->p - 1].line; return cur; }
static Tok *opx(const char *v) { if (!isOp(v)) EL(missLine(), "'%s' 이(가) 필요합니다 (현재: %s)", v, desc(T())); return &S->toks[S->p++]; }
static void semi(void) { if (!isOp(";")) EL(S->toks[S->p > 0 ? S->p - 1 : 0].line, "문장 끝에 ';' 이(가) 필요합니다"); S->p++; }
static Tok *ident(const char *what) { if (T()->t != T_ID) EL(missLine(), "%s이(가) 필요합니다 (현재: %s)", what, desc(T())); return &S->toks[S->p++]; }

static Node *expr(void);
static Node *primary(void);
static Node *lambdaExpr(void);
static int isFnTy(void);
static void funcParams(Node *n);
static NodeList block(void);
static Node *condOr(void);

static Node *strN(const char *s, int line, int lit) { Node *n = N(N_STR, line); n->str = jb_strdup(s); n->lit = lit; return n; }
static Node *numN(double v, int line) { Node *n = N(N_NUM, line); n->num = v; snprintf(n->raw, sizeof n->raw, "%g", v); return n; }
static Node *binN(int op, Node *a, Node *b, int line) { Node *n = N(N_BIN, line); n->op = op; n->a = a; n->b = b; return n; }
static Node *unN(int op, Node *e, int line) { Node *n = N(N_UN, line); n->op = op; n->a = e; return n; }

/* 오브젝트 속성 이름 → 키 */
static int strieq(const char *a, const char *b) { for (; *a && *b; a++, b++) if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0; return !*a && !*b; }
int obj_prop_key(const char *p) {
    static const struct { const char *n; int k; } T_[] = {
        {"position",K_POS},{"pos",K_POS},{"coord",K_POS},{"scale",K_SCALE},{"color",K_COLOR},{"text",K_TEXT},{"velocity",K_VEL},{"vel",K_VEL},
        {"istrigged",K_ISTRIG},{"istriggered",K_ISTRIG},{"triggedid",K_TRIGID},{"triggeredid",K_TRIGID},{"iscollided",K_ISCOL},{"collidedobj",K_COLID},{"collidedobjid",K_COLOID},{"collidedpointx",K_COLPX},{"collidedpointy",K_COLPY},{"collidedpointz",K_COLPZ},{"zpos",K_ZPOS},{"zvel",K_ZVEL},{"zscale",K_ZSCALE},{"angle",K_ANGLE},{"anim",K_ANIM},{"animend",K_ANIMEND},{NULL,0}};
    for (int i = 0; T_[i].n; i++) if (strieq(T_[i].n, p)) return T_[i].k;
    return 0;
}
static int keepOf(const char *p, int *k, int *i) {   /* Xpos · Ypos · Xscale · Yscale · Xvel · Yvel */
    static const struct { const char *n; int k, i; } T_[] = {{"xscale",K_SCALE,0},{"yscale",K_SCALE,1},{"xpos",K_POS,0},{"ypos",K_POS,1},{"xvel",K_VEL,0},{"yvel",K_VEL,1},{NULL,0,0}};
    for (int q = 0; T_[q].n; q++) if (strieq(T_[q].n, p)) { *k = T_[q].k; *i = T_[q].i; return 1; }
    return 0;
}
/* obj.id.Xpos → idx(objprop(Position), 0, 0 or 1) — 행렬 번호는 0 부터 */
static Node *objComp(int line, const char *id, const char *prop) {
    int k, i; if (!keepOf(prop, &k, &i)) return NULL;
    Node *base = N(N_OBJPROP, line); base->id = id; base->key = k;
    base->prop = k == K_POS ? "Position" : k == K_SCALE ? "Scale" : "Velocity";
    Node *x = N(N_IDX, line); x->a = base; x->b = numN(0, line); x->c = numN(i, line);
    return x;
}

/* collidedObjId.2 · collidedPointX.1 …: 닿은 상대 / 접점의 번호 (1 부터 · 가운데에 가까운 순) — 렉서는 "." 다음 수 토큰을 줌 */
static int hitKey(const char *p) { int k = obj_prop_key(p); return k >= K_COLOID && k <= K_COLPZ; }
static int idxNext(void) { return isOp(".") && S->p + 1 < S->n && (S->toks[S->p + 1].t == T_INT || S->toks[S->p + 1].t == T_FLOAT); }
static Node *hitIdx(Node *x) {
    if (x->k != N_OBJPROP || x->key < K_COLOID || x->key > K_COLPZ || !idxNext()) return x;
    S->p++; Tok *t = &S->toks[S->p++];
    if (t->t != T_INT || t->num < 1 || t->num > 1e6) EL(t->line, "'%s.' 다음 번호는 1 이상의 정수입니다 (가운데에 가까운 순 · 받은 값: %s)", x->prop, t->raw);
    x->hitK = (int)t->num; return x;
}
static int isIdStart(unsigned char c) { return c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0x80; }
static int isIdChar(unsigned char c) { return isIdStart(c) || (c >= '0' && c <= '9'); }
static int scanId(const char *s, int i) { if (!isIdStart((unsigned char)s[i])) return -1; while (isIdChar((unsigned char)s[i])) i++; return i; }

/* "...%이름%..." → "" + 이름 + "..." */
static Node *strNode(Tok *t) {
    const char *s = t->v;
    if (!strchr(s, '%') || !strcmp(t->raw, "link")) return strN(s, t->line, 1);   /* 링크 [[…]] 의 주소는 %…% 를 읽지 않음 */
    NodeList parts = {0};
    size_t cap = strlen(s) + 1, ln = 0; char *lit = jb_alloc(cap); lit[0] = 0;
#define FLUSH() do { if (ln) { lit[ln] = 0; nl_push(&parts, strN(lit, t->line, 0)); ln = 0; } } while (0)
    int i = 0, L = (int)strlen(s);
    while (i < L) {
        char c = s[i];
        if (c == '%') {
            if (s[i+1] == '%') { lit[ln++] = '%'; i += 2; continue; }
            /* %a% · %a.b% · %a.b.c% */
            int segs[3][2], ns = 0, j = i + 1, okm = 0;
            for (;;) {
                int e = scanId(s, j); if (e < 0) break;
                segs[ns][0] = j; segs[ns][1] = e; ns++; j = e;
                if (s[j] == '%') { okm = 1; break; }
                if (s[j] == '.' && ns < 3) { j++; continue; }
                break;
            }
            if (!okm) {   /* %리스트[번호]% 등 — 앞부분 이름(.이름) 다음 [ */
                int e0 = scanId(s, i + 1);
                if (e0 > 0) {
                    int jj = e0;
                    if (s[jj] == '.') { int e1 = scanId(s, jj + 1); if (e1 > 0) jj = e1; else jj = -1; }
                    if (jj > 0 && s[jj] == '[') {
                        int ok = 0;
                        while (s[jj] == '[') {
                            int d = 0, k = jj;
                            for (; k < L; k++) { if (s[k] == '[') d++; else if (s[k] == ']' && --d == 0) break; else if (s[k] == '%' || s[k] == '"') break; }
                            if (k >= L || s[k] != ']') break;
                            jj = k + 1; ok = 1;
                        }
                        if (ok && s[jj] == '%') {
                            char *src = jb_strndup(s + i + 1, jj - i - 1);
                            int nt; Tok *sub = jb_lex(src, S->file, &nt);
                            for (int q = 0; q < nt; q++) sub[q].line = t->line;
                            PS sv = *S; S->toks = sub; S->n = nt; S->p = 0;
                            Node *e = primary();
                            if (T()->t != T_EOF) { int l2 = t->line; *S = sv; EL(l2, "문자열 안의 %%%s%% 은(는) 변수[번호] 형태여야 합니다", src); }
                            *S = sv;
                            FLUSH(); nl_push(&parts, e); i = jj + 1; free(src); continue;
                        }
                    }
                }
            }
            if (okm) {
                const char *sg[3]; for (int q = 0; q < ns; q++) sg[q] = jb_intern(s + segs[q][0], segs[q][1] - segs[q][0]);
                int isObj = !strcmp(sg[0], "obj") && ns > 1;
                const char *oid = isObj && ns == 3 ? sg[1] : NULL, *on = isObj ? sg[ns - 1] : NULL;
                Node *comp = isObj ? objComp(t->line, oid, on) : NULL;
                int key = isObj && !comp ? obj_prop_key(on) : 0;
                int ovar = isObj && !comp && !key && oid != NULL;
                if (!isObj || comp || key || ovar) {
                    FLUSH();
                    if (comp) nl_push(&parts, comp);
                    else if (key) { Node *x = N(N_OBJPROP, t->line); x->id = oid; x->prop = on; x->key = key; nl_push(&parts, x); }
                    else if (ovar) { Node *x = N(N_OBJVAR, t->line); x->id = oid; x->name = on; nl_push(&parts, x); }
                    else if (ns == 2) { Node *x = N(N_MEMBER, t->line); x->lib = sg[0]; x->name = sg[1]; nl_push(&parts, x); }
                    else if (ns == 3 && pad_name(sg[1]) >= 0) { Node *x = N(N_MEMBER, t->line); x->lib = sg[0]; x->name = jb_intern_cat(jb_intern_cat(sg[1], "."), sg[2]); nl_push(&parts, x); }   /* %jaw.pad.LX% */
                    else { Node *x = N(N_ID, t->line); x->name = sg[0]; nl_push(&parts, x); }   /* 편집기와 같이: 첫 이름 */
                    i = j + 1; continue;
                }
            }
        }
        lit[ln++] = c; i++;
    }
    if (!parts.n) { lit[ln] = 0; Node *r = strN(lit, t->line, 1); free(lit); return r; }
    FLUSH(); free(lit);
    Node *e = strN("", t->line, 0);
    for (int q = 0; q < parts.n; q++) e = binN('+', e, parts.v[q], t->line);
    e->lit = 1; free(parts.v);
    return e;
#undef FLUSH
}
static Node *withIdx(Node *base) {
    while (isOp("[")) {
        Tok *o = &S->toks[S->p++]; Node *i = expr();
        if (isOp("]")) { S->p++; Node *x = N(N_IDX, o->line); x->a = base; x->b = i; base = x; continue; }
        if (!isOp(",")) E("행렬 성분은 [행, 열] (0 부터), 리스트 항목은 [번호] (1 부터) 로 씁니다 (예: m[0, 1] · list[3])");
        S->p++; Node *j = expr(); opx("]");
        Node *x = N(N_IDX, o->line); x->a = base; x->b = i; x->c = j; base = x;
    }
    return base;
}
static Node *matLit(Tok *t) {
    Node *m = N(N_MAT, t->line);
    if (isOp("]")) { S->p++; m->empty = 1; m->nrows = 1; m->rowLen = jb_calloc(sizeof(int)); return m; }
    int cap = 4; m->rowLen = jb_calloc(sizeof(int) * cap); m->nrows = 1;
    for (;;) {
        nl_push(&m->args, expr()); m->rowLen[m->nrows - 1]++;
        if (isOp(",")) { S->p++; continue; }
        if (isOp("|")) { S->p++; if (m->nrows == cap) { cap *= 2; m->rowLen = jb_realloc(m->rowLen, sizeof(int) * cap); } m->rowLen[m->nrows++] = 0; continue; }
        break;
    }
    opx("]");
    for (int r = 1; r < m->nrows; r++) if (m->rowLen[r] != m->rowLen[0]) {
        char b[256] = ""; for (int q = 0; q < m->nrows; q++) { char x[16]; snprintf(x, sizeof x, "%s%d", q ? " / " : "", m->rowLen[q]); strcat(b, x); }
        EL(t->line, "행렬의 각 행은 성분 개수가 같아야 합니다 (%s)", b);
    }
    return m;
}
/* obj.id.Position · obj.Xscale · obj.id.변수 */
static Node *objRef(Tok *t) {
    opx("."); Tok *a = ident("오브젝트 id (또는 Xscale · Yscale · Xpos · Ypos)");
    if (hitKey(a->v) && idxNext()) { Node *x = N(N_OBJPROP, t->line); x->id = NULL; x->prop = a->v; x->key = obj_prop_key(a->v); return hitIdx(x); }   /* obj.collidedObjId.2 (귀속된 파일) */
    if (isOp(".")) {
        S->p++; Tok *b = ident("속성 이름 (Position, Scale, Velocity, Color, Text, Xpos, Ypos, Xscale, Yscale, Xvel, Yvel) 또는 귀속된 파일의 변수 이름");
        Node *comp = objComp(t->line, a->v, b->v); if (comp) return comp;
        int key = obj_prop_key(b->v);
        if (!key) { Node *x = N(N_OBJVAR, t->line); x->id = a->v; x->name = b->v; return x; }
        Node *x = N(N_OBJPROP, t->line); x->id = a->v; x->prop = b->v; x->key = key; return hitIdx(x);
    }
    int k, i;
    if (keepOf(a->v, &k, &i)) { Node *x = N(N_OBJKEEP, t->line); x->name = a->v; x->keepK = k; x->keepI = i; return x; }
    int key = obj_prop_key(a->v);
    if (key) { Node *x = N(N_OBJPROP, t->line); x->id = NULL; x->prop = a->v; x->key = key; return hitIdx(x); }
    EL(a->line, "'obj.%s' 을(를) 알 수 없습니다 — obj.id.Position 처럼 쓰거나, obj.Xscale · obj.Yscale · obj.Xpos · obj.Ypos · obj.Xvel · obj.Yvel 을 쓰세요", a->v);
    return NULL;
}
static void camFix(Node *x, const char *pre, const char *what, int line) {
    if (x->k == N_IDX) { camFix(x->a, pre, what, line); return; }
    if (x->k == N_OBJPROP || x->k == N_OBJVAR) {
        if (!x->id) EL(line, "%s는 %s.id.%s 처럼 id 를 써야 합니다", what, pre, x->prop ? x->prop : x->name);
        x->id = jb_in(jb_fmt("%s.%s", pre, x->id)); return;
    }
    EL(line, "%s는 %s.id.Position · %s.id.Xpos 처럼 씁니다", what, pre, pre);
}
static Node *camRef(Tok *t) { Node *r = objRef(t); camFix(r, t->v, !strcmp(t->v, "cam") ? "카메라" : "스피커", t->line); return r; }
static const char *argsFor;   /* 지금 값을 읽는 명령 이름 (이름 붙은 값 axisY=식 을 받는지 봄 · argsList 가 읽고 지움) */
static NodeList argsList(void) {
    const char *fn = argsFor; argsFor = NULL;
    NodeList a = {0}; opx("(");
    if (!isOp(")")) { for (;;) {
        if (T()->t == T_ID && TK(1)->t == T_OP && !strcmp(TK(1)->v, "=")) {   /* axisY=식 — gph.setFuncDisplayed · avM.isContinuous 만 */
            Tok *k = T();
            if (!fn || (strcmp(fn, "setFuncDisplayed") && strcmp(fn, "setDomainColor") && strcmp(fn, "isContinuous") && strcmp(fn, "lim") && strcmp(fn, "solve") && strcmp(fn, "taylor") && strcmp(fn, "tagn") && strcmp(fn, "tagnVal") && strcmp(fn, "ode") && strcmp(fn, "odeSystem") && strcmp(fn, "itg") && strcmp(fn, "sum") && strcmp(fn, "prod") && strcmp(fn, "minimize") && strcmp(fn, "maximize") && strcmp(fn, "critPoints") && strcmp(fn, "area") && strcmp(fn, "residue") && strcmp(fn, "countZeros") && strcmp(fn, "setPath"))) EL(k->line, "'%s=' 처럼 이름 붙은 값은 gph.setFuncDisplayed · gph.setDomainColor · avM.isContinuous · lim · solve · minimize · maximize · critPoints · taylor · tagn · tagnVal · ode · odeSystem · itg · area · avM.residue · avM.countZeros · gph.setPath 에서만 씁니다 (값 안에서 비교는 '==')", k->v);
            S->p += 2; Node *e = expr(); e->argKey = k->v; nl_push(&a, e);
        } else nl_push(&a, expr());
        if (isOp(",")) { S->p++; continue; } break; } }
    opx(")"); return a;
}
/* setJWST · addJWST 에 바로 쓴 글: "…%변수%…" 는 글을 더하는 식 (strNode) → 변수 자리에 \1번호\2 를 두고 값은 셋째부터 붙임 (특수 글자는 실행할 때 jwst.c 가 싸 줌) */
static char *jwParts(Node *c, Node *e) {
    if (e->k == N_STR) return jb_strdup(e->str);
    if (e->k != N_BIN || e->op != '+') { nl_push(&c->args, e); return jb_fmt("\1%d\2", c->jw++ - 1); }
    char *a = jwParts(c, e->a), *b = jwParts(c, e->b), *r = jb_fmt("%s%s", a, b); free(a); free(b); return r;
}
static void jwVars(Node *c) {
    if ((strcmp(c->name, "setJWST") && strcmp(c->name, "addJWST")) || c->args.n != 2) return;
    Node *t = c->args.v[1]; if (!t->lit || (t->k != N_STR && t->k != N_BIN)) return;
    c->jw = 1; char *s = jwParts(c, t); c->args.v[1] = strN(s, t->line, 1); free(s);
}
static Node *callN(int line, const char *lib, const char *name) { Node *c = N(N_CALL, line); c->lib = lib; c->name = name; return c; }
/* returnVal(값) = 값을 돌려주는 return(값) 의 새 이름 (return(값) 도 그대로) · 반복 처음으로 가는 return 은 이름 그대로 */
static Node *retVal(Node *c) {
    if (c->name && !strcmp(c->name, "returnVal")) {
        if (c->args.n == 0) { c->name = "__leave"; return c; }   /* returnVal; = 값 없는 함수에서 바로 빠져나감 */
        if (c->args.n != 1) E("returnVal 은 값 하나를 돌려줄 때 씁니다 (예: returnVal(x * 2);) — 값 없이 함수를 끝내려면 returnVal(); · 반복 처음으로 돌아가려면 return() 을 쓰세요");
        c->name = "return"; }
    return c;
}
/* data.이름.명령어(…) — data 변수의 일부분 (getPart · setPart) */
static Node *dataRef(int k, Tok *t) {
    S->p++; opx("."); Tok *a = ident("data 변수 이름"); opx("."); Tok *f = ident("명령어 이름 (getPart · setPart · f64 · i32 · u8 · size · setF64 · setI32 · setU8)");
    if (!isOp("(")) EL(f->line, "'data.%s.%s' 다음에는 ( ) 가 필요합니다", a->v, f->v);
    static const char *GET[] = {"getPart", "f64", "i32", "u8", "size", NULL}, *SET[] = {"setPart", "setF64", "setI32", "setU8", NULL};
    int g = -1, st = -1; for (int i = 0; GET[i]; i++) if (!strcmp(f->v, GET[i])) g = i; for (int i = 0; SET[i]; i++) if (!strcmp(f->v, SET[i])) st = i;
    if (g < 0 && st < 0) EL(f->line, "data 변수의 명령어는 getPart · setPart · f64 · i32 · u8 · size · setF64 · setI32 · setU8 입니다 (받은 이름: %s)", f->v);
    if (k == N_DPART && g < 0) EL(f->line, "%s 는 값을 돌려주지 않아서 식 안에서 쓸 수 없습니다 — 문장으로 씁니다 (data.이름.%s(…);)", f->v, f->v);
    if (k == N_DSET && st < 0) EL(f->line, "%s 는 값을 돌려주는 식이라 단독으로 쓸 수 없습니다 (예: var %s call v = data.이름.%s(…);)", f->v, !strcmp(f->v, "f64") ? "float" : !strcmp(f->v, "getPart") ? "data" : "int", f->v);
    Node *n = N(k, t->line); n->name = a->v; n->str = (g > 0 || st > 0) ? f->v : NULL; n->args = argsList(); return n;
}
/* 값.필드.필드[번호] … — 사용자 정의 타입의 필드 (검사기가 타입인지 봄) */
static Node *fieldChain(Node *x) {
    while (isOp(".") && TK(1)->t == T_ID) {
        S->p++; Tok *f = ident("필드 이름");
        if (isOp("(")) EL(f->line, "'.%s' 다음에 ( ) 를 쓸 수 없습니다 — 타입의 필드는 값이고, 함수는 %s(값) 처럼 부릅니다", f->v, f->v);
        Node *n = N(N_FIELD, f->line); n->a = x; n->name = f->v; x = withIdx(n);
    }
    return x;
}
static char *tyText1(const char *what);
static void dblName(Tok *t) { if (t->t == T_TYPE && t->raw[0]) { t->t = T_ID; t->v = jb_in(t->raw); } }   /* 식 · 문장 머리에는 형식이 오지 않음 → 형식 낱말 = 이름 (lex.c 가 raw 를 남긴 것 · data 는 빼냄) */
static Node *primary(void) {
    Tok *t = T();
    if (t->t == T_TYPE && S->p > 0 && S->toks[S->p - 1].t == T_OP && !strcmp(S->toks[S->p - 1].v, ",") && TK(1)->t == T_OP && (!strcmp(TK(1)->v, ")") || (!strcmp(t->v, "matrix") && !strcmp(TK(1)->v, "[")))) {
        Node *n = N(N_STR, t->line); n->str = tyText1("값의"); n->tyLit = 1; return n;   /* 마지막 값 자리의 형식 낱말 (jaw.transmittToOther("id", 값, int) · jaw.TmCn("id", matrix[1, 3])) — 다른 곳은 검사기가 막음 */
    }
    dblName(t);
    if (t->t == T_TYPE && !strcmp(t->v, "data") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".")) return dataRef(N_DPART, t);
    if (t->t == T_INT || t->t == T_FLOAT || t->t == T_IMAG) { S->p++; Node *n = N(N_NUM, t->line); n->num = t->num; n->isFloat = t->t != T_INT; n->cpx = t->t == T_IMAG; n->str = (char *)t->v; snprintf(n->raw, sizeof n->raw, "%s", t->raw); return n; }
    if (t->t == T_STR) { S->p++; return strNode(t); }
    if (t->t == T_KW && (!strcmp(t->v, "true") || !strcmp(t->v, "false"))) { S->p++; Node *n = N(N_BOOL, t->line); n->num = !strcmp(t->v, "true"); return n; }
    if (t->t == T_OP && !strcmp(t->v, "(")) { S->p++; Node *e = expr(); opx(")"); return withIdx(e); }   /* (a + b)[0, 1] — 계산 결과에서 바로 성분 */
    if (isFnTy()) return lambdaExpr();   /* 익명 함수 */
    if (t->t == T_OP && !strcmp(t->v, "[")) { S->p++; return matLit(t); }
    if (t->t == T_KW && !strcmp(t->v, "obj")) { S->p++; Node *r = objRef(t); return r->k == N_OBJPROP || r->k == N_OBJVAR ? withIdx(r) : r; }
    if (t->t == T_KW && (!strcmp(t->v, "cam") || !strcmp(t->v, "spk"))) { S->p++; Node *r = camRef(t); return r->k == N_OBJPROP || r->k == N_OBJVAR ? withIdx(r) : r; }
    if (t->t == T_ID) {
        S->p++;
        if (isOp(".")) {
            S->p++;
            if (T()->t == T_ID && !strcmp(T()->v, "cave") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".") && TK(2)->t == T_ID && TK(3)->t == T_OP && !strcmp(TK(3)->v, ".") && TK(4)->t == T_ID) {   /* tra.cave.id.rooms · roomSizes · roomCount */
                S->p += 2; Tok *a = T(); S->p += 2; Tok *f = T(); S->p++;
                if (strcmp(f->v, "rooms") && strcmp(f->v, "roomSizes") && strcmp(f->v, "roomCount")) EL(f->line, "'%s.cave.%s.' 다음에는 rooms · roomSizes · roomCount 를 씁니다 (받은 값: %s)", t->v, a->v, f->v);
                Node *c = callN(t->line, t->v, !strcmp(f->v, "rooms") ? "cave.rooms" : !strcmp(f->v, "roomSizes") ? "cave.roomSizes" : "cave.roomCount");
                nl_push(&c->args, strN(a->v, a->line, 0)); return c;
            }
            if (T()->t == T_ID && !strcmp(T()->v, "input") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".") && TK(2)->t == T_ID && TK(3)->t == T_OP && !strcmp(TK(3)->v, ".") && TK(4)->t == T_ID) {   /* can.input.id.text · done (입력칸) */
                S->p += 2; Tok *a = T(); S->p += 2; Tok *f = T(); S->p++;
                if (strcmp(f->v, "text") && strcmp(f->v, "done")) EL(f->line, "'%s.input.%s.' 다음에는 text 나 done 을 씁니다 (받은 값: %s)", t->v, a->v, f->v);
                Node *c = callN(t->line, t->v, !strcmp(f->v, "text") ? "input.text" : "input.done");
                nl_push(&c->args, strN(a->v, a->line, 0)); return c;
            }
            if (T()->t == T_ID && !strcmp(T()->v, "video") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".") && TK(2)->t == T_ID && TK(3)->t == T_OP && !strcmp(TK(3)->v, ".") && TK(4)->t == T_ID) {   /* can.video.id.time · length · done (동영상) */
                S->p += 2; Tok *a = T(); S->p += 2; Tok *f = T(); S->p++;
                if (strcmp(f->v, "time") && strcmp(f->v, "length") && strcmp(f->v, "done")) EL(f->line, "'%s.video.%s.' 다음에는 time · length · done 을 씁니다 (받은 값: %s)", t->v, a->v, f->v);
                Node *c = callN(t->line, t->v, !strcmp(f->v, "time") ? "video.time" : !strcmp(f->v, "length") ? "video.length" : "video.done");
                nl_push(&c->args, strN(a->v, a->line, 0)); return c;
            }
            if (isKw("cam") || isKw("spk")) {   /* seo.cam.id.setZoom(…) · sou.spk.id.belongto(…) */
                const char *sub = T()->v; S->p++; opx(".");
                Tok *a = ident(!strcmp(sub, "cam") ? "카메라 id" : "스피커 id"); opx(".");
                Tok *f = ident("명령어 이름");
                if (!isOp("(")) EL(f->line, "'%s.%s.%s.%s' 다음에는 ( ) 가 필요합니다 (명령어 호출)", t->v, sub, a->v, f->v);
                Node *c = callN(t->line, t->v, f->v); c->sub = sub;
                nl_push(&c->args, strN(a->v, a->line, 0));
                NodeList r = argsList(); for (int q = 0; q < r.n; q++) nl_push(&c->args, r.v[q]);
                return c;
            }
            if (isKw("obj")) {   /* can.obj.id.isMouseTouched · col.obj.id.isCollided · mag.obj.id.runAnime(…) */
                S->p++; opx("."); Tok *a = ident("오브젝트 id");
                if (isOp("(")) { Node *c = callN(t->line, t->v, a->v); c->args = argsList(); c->canObj = 1; return c; }
                const char *id = a->v, *prop;
                if (hitKey(id) && idxNext()) { prop = id; id = NULL; }   /* col.obj.collidedObjId.2 (귀속된 파일) */
                else if (isOp(".")) { S->p++; prop = ident("속성 이름 (isMouseTouched · IsButtonClicked)")->v; } else { prop = a->v; id = NULL; }
                if (id && isOp("(")) {
                    Node *idn = strN(id, a->line, 0); NodeList as = argsList();
                    Node *c = callN(t->line, t->v, prop); c->canObj = 1; c->objId = 1;
                    if (!strcmp(prop, "setExistableScene")) { for (int q = 0; q < as.n; q++) nl_push(&c->args, as.v[q]); nl_push(&c->args, idn); }
                    else { nl_push(&c->args, idn); for (int q = 0; q < as.n; q++) nl_push(&c->args, as.v[q]); }
                    return c;
                }
                {   /* jook.obj.id.angle.X · Y · Z (3D 모델 회전 · 도) · 귀속된 파일에서는 jook.obj.angle.X */
                    int ax = -1; const char *aid = id;
                    if (id && strieq(prop, "angle") && isOp(".")) { S->p++; const char *w = ident("X · Y · Z")->v; ax = strieq(w, "x") ? 0 : strieq(w, "y") ? 1 : strieq(w, "z") ? 2 : -2; if (ax == -2) EL(a->line, "'%s.obj.%s.angle.' 다음에는 X · Y · Z 를 씁니다 (받은 이름: %s)", t->v, id, w); }
                    else if (id && !strcmp(id, "angle") && (strieq(prop, "x") || strieq(prop, "y") || strieq(prop, "z"))) { ax = strieq(prop, "x") ? 0 : strieq(prop, "y") ? 1 : 2; aid = NULL; }
                    if (ax >= 0) { Node *x = N(N_OBJPROP, t->line); x->id = aid; x->prop = ax == 0 ? "angle.X" : ax == 1 ? "angle.Y" : "angle.Z"; x->key = K_ROTX + ax; x->colLib = t->v; return x; }
                }
                if (strieq(prop, "squashable") || strieq(prop, "softbody")) { Node *x = N(N_OBJPROP, t->line); x->id = id; x->prop = strieq(prop, "squashable") ? "squashable" : "softBody"; x->key = strieq(prop, "squashable") ? K_WSQ : K_WSB; x->colLib = t->v; return x; }   /* wak.obj.id.squashable · softBody (bit · 읽고 쓰기) */
                if (strieq(prop, "deformable")) { Node *x = N(N_OBJPROP, t->line); x->id = id; x->prop = "deformable"; x->key = K_WDF; x->colLib = t->v; return x; }   /* wak.obj.id.deformable (bit · 읽고 쓰기 · 가변체) */
                if (strieq(prop, "pieces")) { Node *x = N(N_OBJPROP, t->line); x->id = id; x->prop = "pieces"; x->key = K_WPC; x->colLib = t->v; return x; }   /* wak.obj.id.pieces (int · 읽기 전용 · 갈라진 조각 수) */
                if (strieq(prop, "iscollided") || strieq(prop, "collidedobj")) { Node *x = N(N_OBJPROP, t->line); x->id = id; x->prop = prop; x->key = strieq(prop, "iscollided") ? K_ISCOL : K_COLID; x->colLib = t->v; return x; }
                if (hitKey(prop)) { Node *x = N(N_OBJPROP, t->line); x->id = id; x->prop = prop; x->key = obj_prop_key(prop); x->colLib = t->v; return hitIdx(x); }   /* col.obj.id.collidedObjId(.번호) · collidedPointX/Y/Z(.번호) */
                if (strieq(prop, "animeframe")) { Node *x = N(N_OBJPROP, t->line); x->id = id; x->prop = prop; x->key = K_ANIFR; x->colLib = t->v; return x; }
                if (strieq(prop, "isbuttonpushed") || strieq(prop, "isbuttonrelease") || strieq(prop, "isbuttonreleased")) {
                    Node *x = N(N_CANOBJ, t->line); x->lib = t->v; x->id = id; x->prop = prop; x->btn = strieq(prop, "isbuttonpushed") ? 'p' : 'r'; return x;
                }
                if (strieq(prop, "istouched")) { Node *x = N(N_CANOBJ, t->line); x->lib = t->v; x->id = id; x->prop = "isTouched"; x->btn = 't'; return x; }   /* jook.obj.id.isTouched — 마우스가 올라가 있음 · 손가락이 닿아 있음 */
                if (!strieq(prop, "ismousetouched") && !strieq(prop, "isbuttonclicked")) EL(a->line, "'%s.obj.id.' 다음에는 isMouseTouched 나 IsButtonClicked 를 씁니다 (받은 이름: %s)", t->v, prop);
                Node *x = N(N_CANOBJ, t->line); x->lib = t->v; x->id = id; x->prop = prop; x->btn = strieq(prop, "isbuttonclicked") ? 'c' : 0; return x;
            }
            if (T()->t == T_ID && !strcmp(T()->v, "vec") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".")) {   /* kef.vec.벡터id.X · Y · Z (float · 읽기 전용) */
                S->p += 2; Tok *a = ident("벡터 id"); opx("."); Tok *w = ident("X · Y · Z");
                if (!strieq(w->v, "x") && !strieq(w->v, "y") && !strieq(w->v, "z")) EL(w->line, "'%s.vec.%s.' 다음에는 X · Y · Z 를 씁니다 (받은 이름: %s)", t->v, a->v, w->v);
                Node *c = callN(t->line, t->v, "vec."); nl_push(&c->args, strN(a->v, a->line, 0)); nl_push(&c->args, strN(strieq(w->v, "x") ? "X" : strieq(w->v, "y") ? "Y" : "Z", w->line, 0)); return c;
            }
            Tok *m = ident("명령어/변수 이름");
            if (isOp("(")) { Node *c = callN(t->line, t->v, m->v); argsFor = m->v; c->args = argsList(); jwVars(c); return withIdx(retVal(c)); }
            Node *x = N(N_MEMBER, t->line); x->lib = t->v; x->name = m->v; return fieldChain(withIdx(x));
        }
        if (isOp("(")) { Node *c = callN(t->line, NULL, t->v); argsFor = t->v; c->args = argsList(); return fieldChain(withIdx(retVal(c))); }   /* revMatrix(m)[0, 1] */
        Node *x = N(N_ID, t->line); x->name = t->v; return fieldChain(withIdx(x));
    }
    E("값(식)이 필요합니다 (현재: %s)", desc(t));
    return NULL;
}
static Node *condUnit(void);
static int incOp(void);
static Node *unary(void) {
    if (T()->t == T_ID && !strcmp(T()->v, "not") && !getenv("JDH_OLDNOT")) {   /* not 을 값 계산에서도 — var bit b = not [x > 1]; · not done */
        Tok *o = &S->toks[S->p++];
        Node *x = (T()->t == T_OP && (!strcmp(T()->v, "[") || !strcmp(T()->v, "("))) ? condUnit() : unary();
        return unN('!', x, o->line);
    }
    if (T()->t == T_OP && !strcmp(T()->v, "+") && incOp()) E("++ · -- 는 값 안에서는 쓸 수 없습니다 — 따로 한 문장으로 쓰세요 (예: i++;)");
    if (T()->t == T_OP && (!strcmp(T()->v, "-") || !strcmp(T()->v, "!") || !strcmp(T()->v, "^"))) { Tok *o = &S->toks[S->p++]; return unN(o->v[0], unary(), o->line); }   /* ^m = 전치 (행렬) */
    Node *b = primary();
    if (isOp("**")) { Tok *o = &S->toks[S->p++]; return binN('P', b, unary(), o->line); }   /* a ** k — 거듭제곱 (오른쪽부터 · -a ** 2 = -(a ** 2)) */
    return b;
}
static int NOTJ(const char *v) { return !strcmp(v,"and")||!strcmp(v,"or")||!strcmp(v,"xor")||!strcmp(v,"nand")||!strcmp(v,"nor")||!strcmp(v,"not"); }
static int termStart(void) {
    Tok *t = T();
    if (t->t == T_STR || t->t == T_INT || t->t == T_FLOAT || t->t == T_IMAG) return 1;
    if (t->t == T_OP) return !strcmp(t->v, "(");
    if (t->t == T_KW) return !strcmp(t->v,"obj")||!strcmp(t->v,"cam")||!strcmp(t->v,"spk")||!strcmp(t->v,"true")||!strcmp(t->v,"false");
    return t->t == T_ID && !NOTJ(t->v);
}
static const char *LV[6][5] = {{"||"},{"&&"},{"==","!="},{"<",">","<=",">="},{"+","-"},{"*","/","%","@*","\\"}};
static int opCode(const char *v) {
    if (!strcmp(v,"<=")) return 'l'; if (!strcmp(v,">=")) return 'g'; if (!strcmp(v,"==")) return 'e'; if (!strcmp(v,"!=")) return 'n';
    if (!strcmp(v,"&&")) return '&'; if (!strcmp(v,"||")) return '|';
    if (!strcmp(v,"**")) return 'P'; if (!strcmp(v,"@*")) return '@';   /* 거듭제곱 · 성분끼리 곱 (행렬) */
    return v[0];
}
static int inLv(int l, const char *v) { for (int q = 0; q < 5 && LV[l][q]; q++) if (!strcmp(LV[l][q], v)) return 1; return 0; }
static Node *binL(int l) {
    if (l >= 6) return unary();
    Node *a = binL(l + 1); int lastLit = a->lit;
    for (;;) {
        if (T()->t == T_OP && inLv(l, T()->v)) {
            Tok *o = &S->toks[S->p++];
            if (l == 4 && T()->t == T_OP && !strcmp(T()->v, o->v) && TK(1)->t == T_OP && strchr(");,]}", TK(1)->v[0])) E("++ · -- 는 값 안에서는 쓸 수 없습니다 — 따로 한 문장으로 쓰세요 (예: i++;)");
            Node *b = binL(l + 1);
            a = binN(opCode(o->v), a, b, o->line); lastLit = b->lit; continue;
        }
        if (l == 4 && (T()->t == T_STR || (lastLit && termStart()))) {
            int ln = T()->line; Node *b = binL(l + 1);
            a = binN('+', a, b, ln); lastLit = b->lit; continue;
        }
        return a;
    }
}
static Node *expr(void) { return binL(0); }
/* [ ] 안에서도 and · or · xor · nand · nor · not — if [a and b]{ } = if [a] and [b]{ } */
static Node *inJoin(int lv) {
    if (lv == 3) { if (LW("not")) { Tok *o = &S->toks[S->p++]; return unN('!', inJoin(3), o->line); } return expr(); }
    Node *a = inJoin(lv + 1);
    for (;;) {
        Tok *t = T(); if (t->t != T_ID) return a;
        const char *w = t->v; int ok = lv == 0 ? (!strcmp(w, "or") || !strcmp(w, "nor")) : lv == 1 ? !strcmp(w, "xor") : (!strcmp(w, "and") || !strcmp(w, "nand"));
        if (!ok) return a;
        S->p++; Node *b = inJoin(lv + 1);
        if (lv == 2) { a = binN('&', a, b, t->line); if (w[0] == 'n') a = unN('!', a, t->line); }
        else if (lv == 0) { a = binN('|', a, b, t->line); if (w[0] == 'n') a = unN('!', a, t->line); }
        else a = binN('n', unN('!', unN('!', a, t->line), t->line), unN('!', unN('!', b, t->line), t->line), t->line);
    }
}
static Node *inOr(void) { return getenv("JDH_OLDNOT") ? expr() : inJoin(0); }
static Node *condUnit(void) {
    if (LW("not")) { Tok *o = &S->toks[S->p++]; return unN('!', condUnit(), o->line); }
    if (isOp("(") && ((TK(1)->t == T_OP && !strcmp(TK(1)->v, "[")) ||
        (TK(1)->t == T_ID && !strcmp(TK(1)->v, "not") && TK(2)->t == T_OP && (!strcmp(TK(2)->v, "[") || !strcmp(TK(2)->v, "("))))) {
        S->p++; Node *e = condOr(); opx(")"); return e;
    }
    const char *close;
    if (isOp("[")) close = "]"; else if (isOp("(")) close = ")";
    else { E("조건은 [ ] 안에 써야 합니다 (현재: %s)", desc(T())); return NULL; }
    S->p++; Node *e = inOr(); opx(close); return e;
}
static Node *boolN(Node *e) { return unN('!', unN('!', e, e->line), e->line); }
static Node *condJoin(Node *(*next)(void), const char **words) {
    Node *a = next();
    for (;;) {
        Tok *t = T(); const char *w = NULL;
        int has_and = 0, has_or = 0;
        for (int q = 0; words[q]; q++) { if (!strcmp(words[q], "and")) has_and = 1; if (!strcmp(words[q], "or")) has_or = 1; }
        if (t->t == T_ID) for (int q = 0; words[q]; q++) if (!strcmp(words[q], t->v)) w = words[q];
        if (!w && t->t == T_OP && !strcmp(t->v, "&&") && has_and) w = "and";
        if (!w && t->t == T_OP && !strcmp(t->v, "||") && has_or) w = "or";
        if (!w) return a;
        S->p++;
        if (!(isOp("[") || isOp("(") || LW("not"))) E("'%s' 다음에는 [조건] 이 와야 합니다 (예: if [a > 1] %s [b < 2]{ })", t->v, w);
        Node *b = next();
        if (!strcmp(w, "and") || !strcmp(w, "nand")) { a = binN('&', a, b, t->line); if (!strcmp(w, "nand")) a = unN('!', a, t->line); }
        else if (!strcmp(w, "or") || !strcmp(w, "nor")) { a = binN('|', a, b, t->line); if (!strcmp(w, "nor")) a = unN('!', a, t->line); }
        else a = binN('n', boolN(a), boolN(b), t->line);
    }
}
static const char *W_AND[] = {"and","nand",NULL}, *W_XOR[] = {"xor",NULL}, *W_OR[] = {"or","nor",NULL};
static Node *condAnd(void) { return condJoin(condUnit, W_AND); }
static Node *condXor(void) { return condJoin(condAnd, W_XOR); }
static Node *condOr(void) { return condJoin(condXor, W_OR); }

static Node *stmt(void);
static NodeList block(void) {
    opx("{"); NodeList b = {0};
    while (!isOp("}")) {
        if (T()->t == T_EOF) EL(S->toks[S->p > 0 ? S->p - 1 : 0].line, "'}' 이(가) 필요합니다 — 블록이 닫히지 않았습니다");
        nl_push(&b, stmt());
    }
    S->p++; return b;
}
static int tyOf(const char *v) {
    if (!strcmp(v,"int")) return TY_INT; if (!strcmp(v,"float")) return TY_FLOAT; if (!strcmp(v,"string")) return TY_STRING;
    if (!strcmp(v,"bit")) return TY_BIT; if (!strcmp(v,"matrix")) return TY_MATRIX; if (!strcmp(v,"list")) return TY_LIST;
    if (!strcmp(v,"data")) return TY_DATA; if (!strcmp(v,"comp")) return TY_COMP; if (!strcmp(v,"quatro")) return TY_QUATRO;
    return TY_COMPOUND;
}
static void mDims(int *d, int isVar) {
    if (!isOp("[")) E(isVar ? "행렬은 크기를 정해야 합니다 (예: var matrix[2, 3] call 이름;)" : "행렬은 크기를 정해야 합니다 (예: matrix[2, 3])");
    S->p++;
    for (int k = 0; k < 2; k++) {
        Tok *x = T();
        if (x->t != T_INT || x->num < 0) E("행렬의 %s 개수는 0 이상의 정수여야 합니다 (예: matrix[2, 3] · 0 = 실행 중에 정함)", k ? "열" : "행");
        S->p++; d[k] = (int)x->num; if (!k) opx(",");
    }
    opx("]");
}
/* 함수 형식 func(형식, …) 돌려주는형식 → 글자 "func(int, matrix[1, 2], Vec) float" (검사기가 번호로) */
static int isFnTy(void) { return isKw("func") && TK(1)->t == T_OP && !strcmp(TK(1)->v, "("); }
static char *fnTyText(void);
static char *tyText1(const char *what) {   /* 형식 하나 (함수 형식 안) */
    if (isFnTy()) return fnTyText();
    if (T()->t == T_TYPE) {
        const char *v = S->toks[S->p++].v;
        if (!strcmp(v, "matrix")) { int d[2]; mDims(d, 0); return jb_fmt("matrix[%d, %d]", d[0], d[1]); }
        return jb_strdup(v);
    }
    if (T()->t == T_ID) return jb_strdup(S->toks[S->p++].v);
    E("%s 형식이 필요합니다 (int · float · string · bit · matrix[행, 열] · list · compound · data · 타입 이름 · func(…)) (현재: %s)", what, desc(T()));
    return NULL;
}
static char *fnTyText(void) {
    S->p++; opx("(");
    size_t cap = 64, n = 0; char *b = jb_alloc(cap); b[0] = 0;
#define FTPUT(x) do { const char *_x = (x); size_t _l = strlen(_x); if (n + _l + 1 > cap) { cap = (n + _l + 1) * 2; b = jb_realloc(b, cap); } memcpy(b + n, _x, _l + 1); n += _l; } while (0)
    FTPUT("func(");
    if (!isOp(")")) for (int k = 0;; k++) {
        char *t = tyText1("매개변수"); if (k) FTPUT(", "); FTPUT(t); free(t);
        if (T()->t == T_ID && (TK(1)->t == T_OP && (!strcmp(TK(1)->v, ",") || !strcmp(TK(1)->v, ")")))) E("함수 형식에는 매개변수 이름을 쓰지 않습니다 — 형식만 (예: func(int, float) float)");
        if (isOp(",")) { S->p++; continue; }
        break;
    }
    opx(")"); FTPUT(")");
    /* 돌려주는 형식 (없으면 값을 돌려주지 않는 함수) — 다음이 이름 · call 이면 없음 */
    int ret = T()->t == T_TYPE || isFnTy() || (T()->t == T_ID && (TK(1)->t == T_ID || (TK(1)->t == T_KW && !strcmp(TK(1)->v, "call"))));
    if (ret) { char *t = tyText1("돌려주는"); FTPUT(" "); FTPUT(t); free(t); }
#undef FTPUT
    return b;
}
static Node *varDeclX(int atTop, int sh);
static Node *varDecl(int atTop) { return varDeclX(atTop, 0); }
/* 짧은 선언: int a; · int a = 5; · matrix[2, 2] m; · public int a; (파일 최상위) — var 형식 call 이름 과 같음 */
static int shortDeclAt(void) {
    int k = 0; if (isKw("public")) k = 1;
    Tok *a = TK(k); if (a->t != T_TYPE) return 0;
    Tok *b = TK(k + 1); if (b->t == T_ID) { Tok *c = TK(k + 2); return c->t == T_OP && (!strcmp(c->v, "=") || !strcmp(c->v, ";")); }
    return !strcmp(a->v, "matrix") && b->t == T_OP && !strcmp(b->v, "[");
}
static Node *varDeclX(int atTop, int sh) {
    Tok *t = sh ? T() : &S->toks[S->p++]; int pub = 0, priv = 0;
    if (LW("private") && TK(1)->t == T_KW && !strcmp(TK(1)->v, "func") && !(TK(2)->t == T_OP && !strcmp(TK(2)->v, "("))) E("var private func … 는 run{ } 바로 아래에만 씁니다 (그 run 만 쓰는 함수 · if · loop · 파일 최상위에는 못 씀)");   /* run 전용 함수 — run 몸통에서 따로 읽음 · var private 형식 call 이름 (변수) 은 아래 */
    if (isKw("public")) { if (!atTop) E("public 변수는 파일 최상위에서만 선언할 수 있습니다 (run{ } · func 밖)"); S->p++; pub = 1; }
    else if (LW("private") && (TK(1)->t == T_TYPE || (TK(1)->t == T_ID && TK(2)->t == T_KW && !strcmp(TK(2)->v, "call")) || (TK(1)->t == T_KW && !strcmp(TK(1)->v, "func")))) {   /* var private 형식 call 이름 */
        if (atTop) E("private 변수는 run{ } 안에서만 선언할 수 있습니다 (파일 최상위 · func 안에서는 못 씀)"); S->p++; priv = 1; }
    int house = 0;
    if (!pub && !priv && LW("house") && (TK(1)->t == T_TYPE)) { if (atTop) E("house 변수는 run{ } 안에서만 선언할 수 있습니다 (파일 최상위 · func 안에서는 못 씀)"); S->p++; house = 1; }   /* var house 형식 call 이름 */
    Node *n = N(N_VAR, t->line); n->pub = pub; n->priv = priv; n->house = house;
    if (isFnTy()) { n->tyName = fnTyText(); n->ty = TY_NONE; }   /* var func(int) int call f = dbl; */
    else if (T()->t == T_ID && !strcmp(T()->v, "dynFunc") && TK(1)->t == T_KW && !strcmp(TK(1)->v, "call")) {   /* var dynFunc call f(float a, int b) (= 식); — 동적 함수 */
        if (pub || priv || house) E("dynFunc 에는 public · private · house 를 붙일 수 없습니다");
        if (sh) E("dynFunc 는 var dynFunc call 이름(형식 매개변수, …); 로 선언합니다");
        S->p += 2; Tok *nm = ident("dynFunc 이름"); n->name = nm->v; n->ty = TY_DYN; n->dyn = 1;
        if (!isOp("(")) E("dynFunc 는 이름 뒤에 매개변수를 씁니다 (예: var dynFunc call %s(float a, float b);)", nm->v);
        S->p++;
        if (!isOp(")")) for (;;) {
            Tok *pt = T();
            if (pt->t != T_TYPE || !(!strcmp(pt->v, "int") || !strcmp(pt->v, "float") || !strcmp(pt->v, "bit")))
                E("dynFunc 의 매개변수는 int · float · double · bit 입니다 (현재: %s)", desc(pt));
            S->p++; Tok *pn = ident("매개변수 이름");
            n->params = jb_realloc(n->params, sizeof(Param) * (n->nparams + 1));
            Param *P0 = &n->params[n->nparams++]; memset(P0, 0, sizeof *P0); P0->ty = tyOf(pt->v); P0->name = pn->v;
            if (n->nparams > 32) E("dynFunc 의 매개변수는 32개까지입니다");
            if (isOp(",")) { S->p++; continue; }
            break;
        }
        opx(")");
        if (isOp("=")) { S->p++; n->expr = expr(); }
        semi(); return n;
    }
    else if (T()->t == T_ID && TK(1)->t == T_KW && !strcmp(TK(1)->v, "call")) { n->tyName = T()->v; n->ty = TY_NONE; S->p++; }   /* var 타입이름 call 이름; */
    else if (T()->t != T_TYPE) E("변수 형식(int, float, string, bit, matrix, list, compound · Type 으로 만든 타입)이 필요합니다 (현재: %s)", desc(T()));
    else n->ty = tyOf(S->toks[S->p++].v);
    if (n->ty == TY_MATRIX) { mDims(n->dims, 1); n->hasDims = 1; if ((long)n->dims[0] * n->dims[1] > 100000) E("행렬이 너무 큽니다 (성분 100000개까지)"); }
    if (!sh) {
    if (!isKw("call")) {
        if (n->ty == TY_MATRIX) E("'call' 이(가) 필요합니다 (예: var matrix[%d, %d] call 이름;)", n->dims[0], n->dims[1]);
        E("'call' 이(가) 필요합니다 (예: var %s call 이름;)", n->tyName ? n->tyName : ty_name(n->ty));
    }
    S->p++; }
    Tok *nm = ident("변수 이름"); n->name = nm->v;
    if (isOp("=")) {
        if (pub) E("public 변수는 선언할 때 값을 넣을 수 없습니다 — run{ } 안에서 '%s = 값;' 으로 넣으세요", nm->v);
        S->p++; n->expr = expr();
    }
    semi(); return n;
}
static Node *ifStmt(void) {
    Tok *t = &S->toks[S->p++]; Node *n = N(N_IF, t->line);
    n->expr = condOr(); n->then = block();
    if (isKw("else")) {
        S->p++; n->hasEls = 1;
        if (isKw("if")) { nl_push(&n->els, ifStmt()); n->elseIf = 1; }
        else n->els = block();
    }
    return n;
}
static Node *loopStmt(void) {
    Tok *t = &S->toks[S->p++]; Node *n = N(N_LOOP, t->line);
    if (isOp("[") && TK(1)->t == T_KW && !strcmp(TK(1)->v, "for")) {   /* loop [for (횟수)]{ } — 횟수만큼 되풀이 (n->a) */
        S->p += 2;
        if (!isOp("(")) E("loop [for (횟수)]{ } 처럼 횟수를 ( ) 안에 씁니다 (예: loop [for (10)]{ })");
        S->p++; n->a = expr(); opx(")"); opx("]");
        if (LW("and") || LW("or") || LW("xor") || LW("nand") || LW("nor")) E("loop [for (횟수)] 는 다른 조건과 이을 수 없습니다 — 조건은 안에서 if [ ]{ break(); } 로 쓰세요");
    } else
    n->expr = (isOp("[") || isOp("(")) ? condOr() : NULL;
    if (isKw("for")) {
        S->p++;
        if (isOp("{")) E("loop for 다음에는 반복할 시간(ms)을 씁니다 (예: loop for 1000{ } · loop [hp > 0] for 3000{ })");
        n->ms = expr();
    }
    n->body = block();
    return n;
}
/* 복합 대입: 왼쪽 += 식;  →  왼쪽 = 왼쪽 + (식);  (-= *= /= 도) — 왼쪽을 식으로 한 번 더 읽어 새 마디로 */
static int incOp(void) { Tok *a = T(), *b = TK(1); return a->t == T_OP && b->t == T_OP && !strcmp(a->v, b->v) && (!strcmp(a->v, "+") || !strcmp(a->v, "-")) ? a->v[0] : 0; }   /* 이름++ · 이름-- */
static int cmpOp(void) { Tok *t = T(); if (incOp()) return incOp(); if (t->t != T_OP || strlen(t->v) != 2 || t->v[1] != '=') return 0; char c = t->v[0]; return c == '+' || c == '-' || c == '*' || c == '/' ? c : 0; }
static Node *cmpVal(int start, int line) {   /* S->p = 연산자 자리 · start = 왼쪽의 첫 토큰 */
    int at = S->p, op = cmpOp(), inc = incOp();
    S->p = start; Node *cur = primary();
    if (S->p != at) EL(line, "복합 대입 (+= -= *= /= ++ --) 의 왼쪽은 변수 · 리스트 항목 · 행렬 성분 · 오브젝트 속성이어야 합니다");
    if (inc) { S->p = at + 2; semi(); Node *r = binN(op, cur, numN(1, line), line); r->tagCall = 1; return r; }
    S->p = at + 1; Node *e = expr(); semi();
    return binN(op, cur, e, line);
}
static void incFront(void) {   /* ++이름;  →  이름++;  (토큰 두 개를 ';' 앞으로) */
    int p = S->p, e = p + 2, d = 0; Tok a = S->toks[p], b = S->toks[p + 1];
    for (; e < S->n; e++) { Tok *q = &S->toks[e]; if (q->t != T_OP) continue; char c = q->v[0]; if (c == '(' || c == '[') d++; else if (c == ')' || c == ']') d--; else if (c == ';' || c == '{' || c == '}') break; }
    if (e >= S->n || S->toks[e].v[0] != ';' || d || S->toks[e].line != a.line) EL(a.line, "문장 끝에 ';' 이(가) 필요합니다");
    memmove(&S->toks[p], &S->toks[p + 2], sizeof(Tok) * (size_t)(e - p - 2)); S->toks[e - 2] = a; S->toks[e - 1] = b;
}
static Node *stmt(void) {
    if (incOp()) incFront();
    Tok *t = T(); if (t->t == T_TYPE && shortDeclAt()) return varDeclX(0, 1);   /* int a = 5; · matrix[2, 2] m; */
    if (TK(1)->t == T_OP) dblName(t);   /* 문장 머리: double = 3; · double(…); 은 이름 · int x 같은 실수는 원래 안내 그대로 */
    if (t->t == T_KW) {
        if (!strcmp(t->v, "var")) return varDecl(0);
        if (!strcmp(t->v, "public") && shortDeclAt()) return varDeclX(0, 1);   /* 안에서는 varDeclX 가 public 을 막음 */
        if (!strcmp(t->v, "if")) return ifStmt();
        if (!strcmp(t->v, "loop")) return loopStmt();
        if (!strcmp(t->v, "while")) E("while 은 loop 로 바뀌었습니다 — 'loop [조건]{ }' 형태로 쓰세요");
        if (!strcmp(t->v, "obj") || !strcmp(t->v, "cam") || !strcmp(t->v, "spk")) {
            int start = S->p;
            S->p++; Node *r0 = !strcmp(t->v, "obj") ? objRef(t) : camRef(t);
            Node *r = r0->k == N_OBJKEEP ? objComp(t->line, NULL, r0->name) : r0->k == N_IDX ? r0 : withIdx(r0);
            Node *e;
            if (cmpOp()) e = cmpVal(start, t->line);
            else {
                if (!isOp("=")) E("obj.id.속성 은 '= 값;' (또는 += -= *= /= ++ --) 으로 값을 넣을 때 문장으로 쓸 수 있습니다");
                S->p++; e = expr(); semi();
            }
            if (r->k == N_IDX) { Node *n = N(N_EASSIGN, t->line); n->a = r->a; n->b = r->b; n->c = r->c; n->expr = e; return n; }
            Node *n = N(N_OASSIGN, t->line); n->a = r; n->expr = e; return n;
        }
        if (!strcmp(t->v,"Use")||!strcmp(t->v,"use")||!strcmp(t->v,"Lib")||!strcmp(t->v,"func")||!strcmp(t->v,"run"))
            E("'%s' 은(는) 블록 안에서 쓸 수 없습니다 (파일 최상위에만 쓸 수 있습니다)", t->v);
        if (!strcmp(t->v, "else")) E("else 앞에 짝이 되는 if 가 없습니다 — 바로 위 if 에 이미 else 가 있거나, 위쪽 if 의 { } 가 닫히지 않았는지 확인하세요 (} 하나 빠짐)");
        E("여기서는 '%s' 을(를) 쓸 수 없습니다", t->v);
    }
    if (t->t == T_TYPE && !strcmp(t->v, "data") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".")) { Node *n = dataRef(N_DSET, t); semi(); return n; }
    if (t->t == T_OP && !strcmp(t->v, "<") && TK(1)->t == T_ID && TK(2)->t == T_OP && !strcmp(TK(2)->v, ">") && TK(3)->t == T_OP && !strcmp(TK(3)->v, ".")) {   /* <태그>.메서드(…); — 그 태그가 붙은 오브젝트마다 */
        Tok *tg = TK(1); S->p += 4; Tok *m = ident("메서드 이름");
        if (!isOp("(")) EL(m->line, "'<%s>.%s' 다음에는 ( ) 가 필요합니다 (예: <%s>.%s();)", tg->v, m->v, tg->v, m->v);
        Node *c = callN(t->line, jb_in(jb_fmt("<%s>", tg->v)), m->v); c->args = argsList(); c->tagCall = 1; semi(); return c;
    }
    if (t->t == T_TYPE && shortDeclAt()) return varDeclX(0, 1);   /* int a = 5; */
    if (t->t == T_TYPE) E("변수는 '%s 이름;' · '%s 이름 = 값;' (또는 'var %s call 이름;') 형태로 만듭니다", t->v, t->v, t->v);
    if (t->t == T_ID) {
        Tok *nx = TK(1);
        int start = S->p;
        if (nx->t == T_OP && !strcmp(nx->v, "=")) { S->p += 2; Node *n = N(N_ASSIGN, t->line); n->name = t->v; n->expr = expr(); semi(); return n; }
        S->p++; int cp = cmpOp(); S->p--;
        if (cp) {   /* 이름 += 값; · 이름++; */
            S->p++; Node *n = N(N_ASSIGN, t->line); n->name = t->v; n->expr = cmpVal(start, t->line); return n;
        }
        if (nx->t == T_OP && !strcmp(nx->v, "[")) {
            S->p++; Node *b = N(N_ID, t->line); b->name = t->v; Node *r = withIdx(b);
            if (isOp(".")) {   /* 리스트[번호].필드 = 값; — 검사기가 막음 (항목의 타입을 모름) */
                r = fieldChain(r);
                if (!isOp("=")) E("값만 단독으로 쓸 수 없습니다 — 필드에 넣으려면 '= 값;' 을 씁니다");
                S->p++; Node *n = N(N_FASSIGN, t->line); n->a = r; n->expr = expr(); semi(); return n;
            }
            Node *n = N(N_EASSIGN, t->line); n->a = r->a; n->b = r->b; n->c = r->c;
            if (cmpOp()) { n->expr = cmpVal(start, t->line); return n; }
            if (!isOp("=")) E("행렬 성분은 '이름[행, 열] = 값;', 리스트 항목은 '이름[번호] = 값;' 으로 넣습니다");
            S->p++; n->expr = expr(); semi();
            return n;
        }
        if (nx->t == T_OP && (!strcmp(nx->v, "(") || !strcmp(nx->v, "."))) {
            Node *c = primary();
            if (c->k == N_OBJPROP && c->key >= K_ROTX && cmpOp()) { Node *e = cmpVal(start, t->line); Node *n = N(N_OASSIGN, t->line); n->a = c; n->expr = e; return n; }   /* jook.obj.id.angle.X += 각도; */
            if (c->k == N_OBJPROP && c->key >= K_ROTX && isOp("=")) { S->p++; Node *e = expr(); semi(); Node *n = N(N_OASSIGN, t->line); n->a = c; n->expr = e; return n; }   /* jook.obj.id.angle.X = 각도; · wak.obj.id.squashable = bit; */
            if ((c->k == N_MEMBER || c->k == N_FIELD) && isOp("=")) { S->p++; Node *n = N(N_FASSIGN, t->line); n->a = c; n->expr = expr(); semi(); return n; }   /* 값.필드 = 식; */
            if (c->k == N_IDX && (c->a->k == N_MEMBER || c->a->k == N_FIELD) && isOp("=")) { S->p++; Node *n = N(N_EASSIGN, t->line); n->a = c->a; n->b = c->b; n->c = c->c; n->expr = expr(); semi(); return n; }   /* 값.필드[번호] = 식; */
            if (cmpOp()) EL(t->line, "복합 대입 (+= -= *= /= ++ --) 의 왼쪽은 변수 · 리스트 항목 · 행렬 성분 · 오브젝트 속성이어야 합니다");
            if (c->k != N_CALL) EL(t->line, "값만 단독으로 쓸 수 없습니다 — 명령어 호출이어야 합니다 (예: jaw.log(\"hi\");)");
            if (!strcmp(c->name, "setParent") && isOp("(")) {
                S->p++; Node *ch = expr(); opx(")");
                if (!isKw("as")) E("'as' 가 필요합니다 (예: dis.setParent() (\"자식\") as (\"부모\");)");
                S->p++; opx("("); Node *pa = expr(); opx(")");
                c->relChild = ch; c->relParent = pa;
            } else if (!strcmp(c->name, "setParent") && isKw("obj")) {
                S->p++; opx("."); Tok *ch = ident("자식 오브젝트 id");
                if (!isKw("as")) E("'as' 가 필요합니다 (예: dis.setParent() (\"자식\") as (\"부모\");)");
                S->p++;
                if (!isKw("obj")) E("'as' 다음에는 obj.부모id 를 씁니다 (예: dis.setParent() obj.자식 as obj.부모;)");
                S->p++; opx("."); Tok *pa = ident("부모 오브젝트 id");
                c->relChild = strN(ch->v, ch->line, 0); c->relParent = strN(pa->v, pa->line, 0);
            }
            if ((!strcmp(c->name, "setParentOf") || !strcmp(c->name, "setChildOf")) && c->args.n == 1) {   /* setParentOf("부모") as ("자식") · setChildOf("자식") as ("부모") */
                if (!isKw("as")) E("'as' 가 필요합니다 (예: oje.setParentOf(\"부모\") as (\"자식\");)");
                S->p++; opx("("); Node *o2 = expr(); opx(")");
                if (c->name[3] == 'P') { c->relParent = c->args.v[0]; c->relChild = o2; } else { c->relChild = c->args.v[0]; c->relParent = o2; }
            }
            if (!strcmp(c->name, "setBoneChild") && c->args.n == 2) {   /* setBoneChild("id", "뼈") as ("물체") */
                if (!isKw("as")) E("'as' 가 필요합니다 (예: oje.setBoneChild(\"hero\", \"Hand_R\") as (\"sword\");)");
                S->p++; opx("("); Node *o2 = expr(); opx(")"); c->relParent = c->args.v[0]; c->relChild = o2;
            }
            if (LW("save")) {
                S->p++; if (!isKw("as")) E("'save' 다음에는 'as' 가 필요합니다 (예: mag.importFile(\"img/a.png\") save as (\"hero\");)");
                S->p++; c->saveAs = expr();
            }
            if (isKw("to")) { S->p++; c->toExpr = expr(); if (isKw("for")) { S->p++; c->forExpr = expr(); } }
            else if (isKw("for")) { S->p++; c->forExpr = expr(); }
            if (LW("ease")) { S->p++; c->easeExpr = expr(); }
            if (isKw("as")) {   /* dis.getVar(…) as 변수;  ·  jaw.copyFileData(…) as ("data 변수"); */
                S->p++;
                if (isOp("(")) {
                    S->p++; Tok *t = T(); if (t->t != T_STR) E("as ( ) 안에는 받을 data 변수 이름을 \"따옴표\" 로 씁니다 (예: jaw.copyFileData(\"doc/a.txt\") as (\"doc\");)");
                    S->p++; opx(")"); c->asName = t->v; c->asQ = 1; c->asLine = t->line;
                } else { c->asName = ident("받을 변수 이름")->v; c->asLine = S->toks[S->p - 1].line; }
            }
            semi(); return c;
        }
    }
    E("알 수 없는 문장입니다: %s", desc(t));
    return NULL;
}
/* C · C++ 하위 언어 (엔진 1.8): Use c "lib/x.c" call al;  → 라이브러리 id = "src_" + 경로 (글자 · 숫자 말고는 _) — jdh · 에디터의 srcId 와 같게 */
static const char *srcLibId(const char *path) {
    while (path[0] == '.' && path[1] == '/') path += 2;
    char *id = jb_fmt("src_%s", path);
    for (char *q = id + 4; *q; q++) if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9'))) *q = '_';
    return jb_in(id);
}
static Node *useStmt(void) {
    Tok *t = &S->toks[S->p++]; Tok *lib = ident("라이브러리 id");
    const char *libId = lib->v;
    if ((!strcmp(lib->v, "c") || !strcmp(lib->v, "cpp") || !strcmp(lib->v, "cs")) && T()->t == T_STR) {
        Tok *ps = &S->toks[S->p++]; const char *x = ps->v; size_t L = strlen(x);
        int cpp = !strcmp(lib->v, "cpp"), cs = !strcmp(lib->v, "cs");
        if (cs ? !(L > 3 && !strcmp(x + L - 3, ".cs")) : cpp ? !(L > 4 && !strcmp(x + L - 4, ".cpp")) : !(L > 2 && !strcmp(x + L - 2, ".c"))) E("Use %s 에는 %s 파일을 적습니다 (받은 것: \"%s\")", lib->v, cs ? ".cs" : cpp ? ".cpp" : ".c", x);
        libId = srcLibId(x);
    } else if (!strcmp(lib->v, "js") && T()->t == T_STR) {   /* Use js "lib/x.js" call al; — JS 파일의 function 을 명령어로 (js.c · QuickJS) */
        Tok *ps = &S->toks[S->p++]; const char *x = ps->v; size_t L = strlen(x);
        if (!((L > 3 && !strcmp(x + L - 3, ".js")) || (L > 4 && !strcmp(x + L - 4, ".mjs")))) E("Use js 에는 .js 파일을 적습니다 (받은 것: \"%s\")", x);
        while (x[0] == '.' && x[1] == '/') x += 2;
        char *id = jb_fmt("js:%s", x); libId = jb_in(id); free(id);
    } else if (!strcmp(lib->v, "python") && T()->t == T_STR) {   /* Use python "lib/x.py" call al; — 파이썬 파일의 def 를 명령어로 (py.c) */
        Tok *ps = &S->toks[S->p++]; const char *x = ps->v; size_t L = strlen(x);
        if (!(L > 3 && !strcmp(x + L - 3, ".py"))) E("Use python 에는 .py 파일을 적습니다 (받은 것: \"%s\")", x);
        while (x[0] == '.' && x[1] == '/') x += 2;
        char *id = jb_fmt("py:%s", x); libId = jb_in(id); free(id);
    }
    if (!isKw("call")) E("'call' 이(가) 필요합니다 (예: Use %s call 이름)", lib->v);
    S->p++; Tok *al = ident("별칭 이름");
    if (isOp(";")) S->p++;
    Node *n = N(N_USE, t->line); n->libId = libId; n->alias = al->v; return n;
}
static Node *libHeader(void) {
    Tok *t = &S->toks[S->p++];
    if (S->nast) EL(t->line, "Lib 헤더는 파일 맨 위(첫 문장)에 있어야 합니다");
    if (!LW("id")) E("'Lib id 이름;' 형태로 써야 합니다 (예: Lib id greet parent base;)");
    S->p++; Tok *id = ident("라이브러리 id");
    Node *n = N(N_LIB, t->line); n->libId = id->v;
    if (LW("parent")) { S->p++; n->parent = ident("부모 라이브러리 id")->v; }
    semi(); return n;
}
static Node *funcDef(void) {
    Tok *t = &S->toks[S->p++];
    Node *n = N(N_FUNC, t->line);
    if (T()->t == T_TYPE) { n->retTy = tyOf(S->toks[S->p++].v); if (n->retTy == TY_MATRIX) mDims(n->retDims, 0); }
    else if (isFnTy()) n->tyName = fnTyText();   /* func func(int) int 이름(…) — 함수를 돌려주는 함수 */
    else if (T()->t == T_ID && TK(1)->t == T_ID) n->tyName = S->toks[S->p++].v;   /* func 타입이름 이름(…) */
    n->name = ident("함수 이름")->v; opx("(");
    funcParams(n);
    n->body = block();
    return n;
}
/* 익명 함수 (식): func(int x, string s) int { … } — 돌려주는 형식은 ) 뒤 (없으면 값을 돌려주지 않음) */
static Node *lambdaExpr(void) {
    Tok *t = &S->toks[S->p++]; opx("(");
    Node *f = N(N_FUNC, t->line); f->name = "";
    funcParams(f);
#define REFCL (T()->t == T_ID && !strcmp(T()->v, "ref") && TK(1)->t == T_OP && !strcmp(TK(1)->v, "("))
    if (T()->t == T_TYPE) { f->retTy = tyOf(S->toks[S->p++].v); if (f->retTy == TY_MATRIX) mDims(f->retDims, 0); }
    else if (isFnTy()) f->tyName = fnTyText();
    else if (T()->t == T_ID && !REFCL) f->tyName = S->toks[S->p++].v;
    if (REFCL) {   /* ref(a, b) — 바깥 변수를 함께 씀 (붙잡은 쪽에서 바꾸면 바깥도 바뀜) */
        S->p += 2;
        for (;;) {
            if (T()->t != T_ID) E("ref( ) 안에는 바깥 변수 이름을 씁니다 (예: ref(count))");
            for (int q = 0; q < f->nref; q++) if (!strcmp(f->refN[q], T()->v)) E("ref 에 '%s' 이(가) 두 번 있습니다", T()->v);
            f->refN = jb_realloc(f->refN, sizeof(char *) * (f->nref + 1)); f->refN[f->nref++] = T()->v; S->p++;
            if (isOp(",")) { S->p++; continue; }
            opx(")"); break;
        }
    }
#undef REFCL
    if (!isOp("{")) E("익명 함수는 func(형식 이름, …) 돌려주는형식 [ref(바깥 변수, …)] { … } 로 씁니다 (현재: %s)", desc(T()));
    f->body = block();
    Node *n = N(N_LAMBDA, t->line); n->a = f;
    return n;
}
static void funcParams(Node *n) {
    int cap = 4; n->params = jb_calloc(sizeof(Param) * cap);
    if (!isOp(")")) {
        for (;;) {
            Param pm; memset(&pm, 0, sizeof pm);
            if (isFnTy()) pm.tyName = fnTyText();   /* func(float) float g */
            else if (T()->t == T_ID && TK(1)->t == T_ID) pm.tyName = S->toks[S->p++].v;   /* 타입이름 매개변수 */
            else if (T()->t != T_TYPE) E("매개변수 형식이 필요합니다 (현재: %s)", desc(T()));
            else { pm.ty = tyOf(S->toks[S->p++].v); if (pm.ty == TY_MATRIX) mDims(pm.dims, 0); }
            pm.name = ident("매개변수 이름")->v;
            if (n->nparams == cap) { cap *= 2; n->params = jb_realloc(n->params, sizeof(Param) * cap); }
            n->params[n->nparams++] = pm;
            if (isOp(",")) { S->p++; continue; }
            break;
        }
    }
    opx(")");
}
/* Type 이름{ var 형식 call 필드 (= 기본값); … } — 프로젝트 전체에서 쓰는 타입 */
static Node *typeDef(void) {
    Tok *t = &S->toks[S->p++]; Tok *nm = ident("타입 이름 (예: Type Monster{ … })");
    Node *n = N(N_TYPE, t->line); n->name = nm->v;
    if (!isOp("{")) E("타입 이름 다음에는 { 필드 } 가 옵니다 (예: Type %s{ var int call hp = 100; })", nm->v);
    S->p++;
    while (!isOp("}")) {
        if (T()->t == T_EOF) EL(t->line, "'}' 이(가) 필요합니다 — Type %s{ … } 이(가) 닫히지 않았습니다", nm->v);
        if (!isKw("var")) E("타입 안에는 필드만 씁니다 — 'var 형식 call 이름;' 또는 'var 형식 call 이름 = 기본값;' (현재: %s)", desc(T()));
        nl_push(&n->fields, varDecl(0));
    }
    S->p++; if (isOp(";")) S->p++;
    return n;
}
static NodeList PRIV;   /* run 전용 함수 — run 뒤에 파일 함수로 붙임 */
static void privRename(Node *x, const char **on, const char **nn, int k) {
    if (!x) return;
    if ((x->k == N_CALL && !x->lib) || (x->k == N_FNREF && !x->fnObj) || x->k == N_ID) for (int r = 0; r < k; r++) if (x->name == on[r]) { x->name = nn[r]; break; }
    privRename(x->a, on, nn, k); privRename(x->b, on, nn, k); privRename(x->c, on, nn, k); privRename(x->expr, on, nn, k); privRename(x->ms, on, nn, k);
    privRename(x->relChild, on, nn, k); privRename(x->relParent, on, nn, k); privRename(x->saveAs, on, nn, k); privRename(x->toExpr, on, nn, k); privRename(x->forExpr, on, nn, k); privRename(x->easeExpr, on, nn, k);
    for (int q = 0; q < x->args.n; q++) privRename(x->args.v[q], on, nn, k);
    for (int q = 0; q < x->body.n; q++) privRename(x->body.v[q], on, nn, k);
    for (int q = 0; q < x->then.n; q++) privRename(x->then.v[q], on, nn, k);
    for (int q = 0; q < x->els.n; q++) privRename(x->els.v[q], on, nn, k);
}
static Node *top(void) {
    Tok *t = T();
    if (t->t == T_ID && !strcmp(t->v, "Type") && TK(1)->t == T_ID) return typeDef();
    if (t->t == T_TYPE && shortDeclAt()) return varDeclX(1, 1);   /* 파일 최상위 int a = 5; */
    if (t->t == T_ID && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".") && TK(2)->t == T_ID && (!strcmp(TK(2)->v, "BelongObj") || !strcmp(TK(2)->v, "BelongScene"))) {
        int sc = !strcmp(TK(2)->v, "BelongScene");
        E("%s 는 이제 경로 없이 run{ } 안에 씁니다 — 귀속시킬 파일의 run{ } 안에 %s.%s(\"%s\"); (그 파일 전체가 귀속됨)", TK(2)->v, t->v, TK(2)->v, sc ? "장면" : "id");
    }
    if (!S->isLib && t->t == T_ID && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".") && TK(2)->t == T_ID && (!strcmp(TK(2)->v, "setMaxCore") || !strcmp(TK(2)->v, "setCoreShare"))) return stmt();   /* jaw.setMaxCore(n); 은 변수 자리 (Use 와 run 사이) 에 씀 */
    if (t->t == T_KW) {
        if (!strcmp(t->v, "Use") || !strcmp(t->v, "use")) return useStmt();
        if (!strcmp(t->v, "var")) return varDecl(1);
        if (!strcmp(t->v, "public") && shortDeclAt()) return varDeclX(1, 1);
        if (!strcmp(t->v, "Lib")) { if (!S->isLib) E("Lib 헤더는 라이브러리(.jbl) 파일에서만 쓸 수 있습니다"); return libHeader(); }
        if (!strcmp(t->v, "run")) { if (S->isLib) E("run{ } 은 코드 파일(.jb) 에서만 쓸 수 있습니다"); S->p++; Node *n = N(N_RUN, t->line);
            /* run 과 { 사이 수식어를 아무 순서로 여러 개:
             *   call 이름 · setCore(n) / setMultiCore([…]) (둘 중 하나) · setVirtualCore(k) · belongObj("id") · isCloned — 같은 것을 두 번 쓰면 오류
             *   코어 수식어 → 몸통 맨 앞에 숨은 명령 (__runCore · __runCores · __runVCore) · belongObj → n->str (이 run 하나만 그 오브젝트에 귀속 · 오브젝트마다 따로 실행) */
            NodeList hid = {0}; int hasCore = 0, hasV = 0;
            for (;;) {
                if (T()->t == T_KW && !strcmp(T()->v, "call")) { if (n->name) E("run 의 이름 (call) 은 한 번만 씁니다"); S->p++; if (T()->t != T_ID) E("run call 뒤에는 이름이 필요합니다 (예: run call mover { … })"); n->name = T()->v; S->p++; continue; }
                if (LW("belongClass") && TK(1)->t == T_OP && !strcmp(TK(1)->v, "(")) {   /* belongClass("a", "b") — 이 run 을 클래스(실행자) 의 부품으로 · 여러 클래스 가능 · n->str = "" 표시 + 이름은 n->args */
                    if (n->str && *n->str) E("run 하나에 belongObj 와 belongClass 를 함께 쓸 수 없습니다");
                    if (n->str) E("run 의 belongClass 는 한 번만 씁니다 — 클래스가 여럿이면 belongClass(\"a\", \"b\")");
                    S->p++; opx("(");
                    for (;;) { if (T()->t != T_STR) E("belongClass 에는 클래스 id 를 따옴표 문자열로 씁니다 (예: run belongClass(\"ai\", \"hp\") { … })");
                        if (!*T()->v) E("belongClass 의 클래스 id 가 비어 있습니다");
                        for (int q = 0; q < n->args.n; q++) if (!strcmp(n->args.v[q]->str, T()->v)) E("belongClass 에 같은 클래스 '%s' 가 두 번 있습니다", T()->v);
                        nl_push(&n->args, strN(T()->v, T()->line, 0)); S->p++; if (isOp(",")) { S->p++; continue; } break; }
                    opx(")"); n->str = (char *)""; continue;
                }
                if (LW("isCloned") && (TK(1)->t == T_OP ? !strcmp(TK(1)->v, "{") : TK(1)->t == T_ID || TK(1)->t == T_KW)) {   /* isCloned — 복제본에서만 도는 run */
                    if (n->clo) E("run 의 isCloned 는 한 번만 씁니다"); n->clo = 1; S->p++; continue; }
                if ((LW("setCore") || LW("setMultiCore") || LW("setVirtualCore") || LW("belongObj")) && TK(1)->t == T_OP && !strcmp(TK(1)->v, "(")) {
                    if (LW("belongObj")) { if (n->str && !*n->str) E("run 하나에 belongObj 와 belongClass 를 함께 쓸 수 없습니다"); if (n->str) E("run 의 belongObj 는 한 번만 씁니다"); S->p++; opx("("); if (T()->t != T_STR) E("belongObj 에는 오브젝트 id 를 따옴표 문자열 하나로 씁니다 (예: run belongObj(\"hero\") { … })");
                        if (!*T()->v) E("belongObj 의 id 가 비어 있습니다"); if (strchr(T()->v, '<')) E("belongObj 에는 태그(\"<태그>\")가 아니라 오브젝트 id 를 씁니다");
                        n->str = (char *)T()->v; S->p++; opx(")"); continue; }
                    int isV = LW("setVirtualCore");
                    if (isV) { if (hasV) E("run 의 setVirtualCore 는 한 번만 씁니다"); hasV = 1; } else { if (hasCore) E("코어 수식어 (setCore · setMultiCore) 는 run 하나에 하나만 씁니다"); hasCore = 1; }
                    const char *cm = LW("setCore") ? "__runCore" : isV ? "__runVCore" : "__runCores"; int cl = T()->line; S->p++; opx("("); Node *ca = expr(); opx(")");
                    Node *c = callN(cl, NULL, cm); nl_push(&c->args, ca); nl_push(&hid, c); continue;
                }
                break;
            }
            if (n->clo && n->str && !*n->str) E("run 하나에 isCloned 와 belongClass 를 함께 쓸 수 없습니다 (복제본은 오브젝트에만 있습니다)");
            /* run 몸통 바로 아래 var private func … = 이 run 안에서만 부르는 함수
             *   → 파일 함수로 올리되 이름을 '이름@줄' 로 바꾸고, 이 run (과 그 함수들) 안의 부르기만 그 이름으로 바꿈 (다른 run · 파일에서는 안 보임) */
            opx("{"); NodeList b = {0}, pf = {0};
            while (!isOp("}")) {
                if (T()->t == T_EOF) EL(S->toks[S->p > 0 ? S->p - 1 : 0].line, "'}' 이(가) 필요합니다 — 블록이 닫히지 않았습니다");
                if (isKw("var") && TK(1)->t == T_ID && !strcmp(TK(1)->v, "private") && TK(2)->t == T_KW && !strcmp(TK(2)->v, "func") && !(TK(3)->t == T_OP && !strcmp(TK(3)->v, "("))) {   /* var private func 이름(…) = run 전용 함수 · var private func(…) 형식 call 이름 = private 변수 (stmt) */
                    S->p += 2; Node *f = funcDef(); nl_push(&pf, f); continue;
                }
                nl_push(&b, stmt());
            }
            S->p++; n->body = b;
            if (pf.n) {
                const char *on[64], *nn[64]; int k = 0;
                for (int q = 0; q < pf.n && k < 64; q++) { Node *f = pf.v[q]; for (int r = 0; r < k; r++) if (on[r] == f->name) EL(f->line, "run 전용 함수 '%s' 이(가) 이 run 에 두 번 있습니다", f->name);
                    char buf[256]; snprintf(buf, sizeof buf, "%s@%d", f->name, f->line); on[k] = f->name; nn[k] = jb_in(buf); f->name = nn[k]; k++; }
                for (int q = 0; q < n->body.n; q++) privRename(n->body.v[q], on, nn, k);
                for (int q = 0; q < pf.n; q++) { Node *f = pf.v[q]; for (int r = 0; r < f->body.n; r++) privRename(f->body.v[r], on, nn, k); f->pub = 0; nl_push(&PRIV, f); }
            }
            for (int q = hid.n - 1; q >= 0; q--) { nl_push(&n->body, NULL); memmove(n->body.v + 1, n->body.v, sizeof(Node *) * (n->body.n - 1)); n->body.v[0] = hid.v[q]; }
            return n; }
        if (!strcmp(t->v, "func")) return funcDef();   /* .jb 의 func = 그 파일 안에서 부름 · 귀속된 오브젝트의 메서드 (hero.iceTea()) */
    }
    if (!S->isLib) E("코드는 run{ ... } 안에 써야 실행됩니다 (파일 최상위에는 Use, var, func, Type, run 만 쓸 수 있습니다)");
    E("라이브러리 최상위에는 Lib, Use, var, func, Type 만 쓸 수 있습니다");
    return NULL;
}
#include "abbr.h"
/* 준말: 'Use 라이브러리 call 별칭;' 을 모아 두고 '별칭.준말' 토큰을 원래 이름으로 바꿈 (검사 · 실행 · 식 안 값 함수 모두 같은 이름을 봄) */
static void abbrExpand(Tok *t, int n) {
    const char *al[32], *lb[32]; int na = 0;
    for (int i = 0; i + 3 < n && na < 32; i++) {
        if (t[i].t != T_KW || (strcmp(t[i].v, "Use") && strcmp(t[i].v, "use")) || t[i + 1].t != T_ID) continue;
        for (int k = i + 2; k < n && k < i + 5; k++) if (t[k].t == T_KW && !strcmp(t[k].v, "call") && k + 1 < n && t[k + 1].t == T_ID) { lb[na] = t[i + 1].v; al[na++] = t[k + 1].v; break; }
    }
    if (!na) return;
    for (int i = 0; i + 2 < n; i++) {
        if (t[i].t != T_ID || t[i + 1].t != T_OP || strcmp(t[i + 1].v, ".") || t[i + 2].t != T_ID || (i > 0 && t[i - 1].t == T_OP && !strcmp(t[i - 1].v, "."))) continue;
        for (int a = 0; a < na; a++) if (!strcmp(al[a], t[i].v)) {
            for (int r = 0; JB_ABBR[r][0]; r++) if (!strcasecmp(JB_ABBR[r][0], lb[a]) && !strcmp(JB_ABBR[r][1], t[i + 2].v)) { t[i + 2].v = JB_ABBR[r][2]; break; }
            break;
        }
    }
}
NodeList jb_parse(Tok *toks, int ntok, const char *file, int isLib) {
    if (!getenv("JDH_NOABBR")) abbrExpand(toks, ntok);
    PS st = {toks, ntok, 0, file, isLib, 0}; PS *prev = S; S = &st;
    NodeList ast = {0};
    while (T()->t != T_EOF) { nl_push(&ast, top()); st.nast++; for (int q = 0; q < PRIV.n; q++) nl_push(&ast, PRIV.v[q]); PRIV.n = 0; }
    S = prev;
    return ast;
}
