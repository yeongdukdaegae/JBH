/* cgen.c — 컴파일러 1단계: 값을 돌려주는 함수 (숫자만) 를 C 로 (docs/design/compiler.md)
 *
 *   jawbreaker --cgen 나온파일.c <프로젝트>   : 검사한 뒤 컴파일할 수 있는 func 를 C 로 써서 냄
 *   그 파일을 cfn_none.c 대신 실행기와 함께 컴파일하면, 시작할 때 (cgen_link) 같은 코드인지 확인하고 이어 붙임
 *     — 코드가 한 글자라도 바뀌었으면 (해시가 다르면) 하나도 잇지 않고 전부 실행기가 해석 (낡은 C 를 돌리지 않음)
 *   JDH_INTERP=1 이면 잇지 않음 (실행기와 결과 비교 · 문제가 생겼을 때)
 *
 *   컴파일하는 것 (하나라도 아니면 그 함수는 실행기가 그대로 해석):
 *     func int · float · bit 이름(int · float · bit 매개변수 …) — 다른 것 (전역 · 오브젝트 · 명령어 · 문자열 · 리스트) 을 건드리지 않는 순수 계산
 *     문장: var (숫자) · 대입 (+= 포함) · if / else if / else · loop [조건] · loop [for (횟수)] · break() · return() · return(값)
 *     식: 숫자 · true / false · 변수 · + - * / % · 비교 · and / or / not · 수학 함수 (jaw.sqrt …) · 컴파일된 다른 함수
 *   결과는 실행기와 똑같음 — int 는 32비트로 감음 (i32) · bit 은 0/1 · 0으로 나누기 · 깊이 200 · 8초 감시 · 왼쪽부터 계산 */
#include "rt.h"
#include <stdarg.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

typedef double (*JbcFn)(const double *a);
typedef struct { const char *mod, *fn; JbcFn f; } JbcEnt;
extern const char JBC_HASH[]; extern const int JBC_N; extern const JbcEnt JBC_TAB[];
__thread int *JBC_DN;   /* 지금 부르는 쪽의 함수 깊이 (dc->n) — 컴파일된 함수끼리 부를 때 씀 */

/* ---------- 컴파일된 코드가 부르는 실행기 쪽 ---------- */
void jbc_slice(void);   /* run.c — slice() 와 같음 (8초 감시) */
void jbc_fail(const char *file, int line, const char *msg) { jb_fail(file, line, "%s", msg); }
double jbc_math(const char *name, int n, double x0, double x1, int isInt, const char *file, int line) {   /* run.c ev 의 isMath 와 같음 */
    double xs[2] = {x0, x1};
    double v = math_call(name, xs);
    if (!isfinite(v)) {
        char b[256] = ""; for (int i = 0; i < n; i++) { char *s = fmt_float(xs[i]); if (i) strcat(b, ", "); strncat(b, s, 60); free(s); }
        jb_fail(file, line, "%s(%s) 은(는) 계산할 수 없습니다 (범위를 벗어난 값)", name, b);
    }
    if (!isInt) return v;
    if (v > -2147483649.0 && v < 2147483648.0) return (int32_t)v;
    double t = fmod(trunc(v), 4294967296.0); if (t < 0) t += 4294967296.0; return (int32_t)(uint32_t)t;
}

/* ---------- 글 버퍼 ---------- */
typedef struct { char *b; size_t n, cap; } Buf;
static void bput(Buf *b, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); int k = vsnprintf(NULL, 0, fmt, ap); va_end(ap);
    if (b->n + k + 1 > b->cap) { b->cap = (b->n + k + 1) * 2; b->b = jb_realloc(b->b, b->cap); }
    va_start(ap, fmt); vsnprintf(b->b + b->n, k + 1, fmt, ap); va_end(ap); b->n += k;
}
static void bstr(Buf *b, const char *s) {   /* C 문자열 상수 */
    bput(b, "\"");
    for (const unsigned char *q = (const unsigned char *)(s ? s : ""); *q; q++) {
        if (*q == '"' || *q == '\\') bput(b, "\\%c", *q);
        else if (*q < 32 || *q >= 127) bput(b, "\\%03o", *q);
        else bput(b, "%c", *q);
    }
    bput(b, "\"");
}

/* ---------- 함수 모으기 ---------- */
typedef struct { Node *def; Module *m; int ok; } Fn;
static Fn *FN; static int NFN;
static int fnIdx(Node *d) { for (int i = 0; i < NFN; i++) if (FN[i].def == d) return i; return -1; }
static void collect(void) {
    FN = NULL; NFN = 0;
    Module **ms[2] = {P.libs, P.tasks}; int ns[2] = {P.nlibs, P.ntasks};
    for (int g = 0; g < 2; g++) for (int i = 0; i < ns[g]; i++) {
        Module *m = ms[g][i];
        for (int q = 0; q < m->nfuncs; q++) {
            Node *d = m->funcs[q]; if (fnIdx(d) >= 0) continue;   /* 물려받은 함수 — 한 번만 */
            FN = jb_realloc(FN, sizeof(Fn) * (NFN + 1)); FN[NFN].def = d; FN[NFN].m = m; FN[NFN].ok = 1; NFN++;
        }
    }
}

/* ---------- 한 함수 만들기 ---------- */
static inline int numT(int t) { return t == TY_INT || t == TY_FLOAT || t == TY_BIT; }
typedef struct { Node *n; int id; } Lab;
typedef struct { Buf *b; int fail; Info **vi; int nv; Lab lab[256]; int nlab; int labN, tmpN; } G;

static int var(G *g, Info *in) { for (int i = 0; i < g->nv; i++) if (g->vi[i] == in) return i; return -1; }
static int newVar(G *g, Info *in) { g->vi = jb_realloc(g->vi, sizeof(Info*) * (g->nv + 1)); g->vi[g->nv] = in; return g->nv++; }
/* 실패할 수 있는 식 (오류 · 깊이 · 감시) — 둘 다 그렇다면 왼쪽부터 계산하도록 임시 변수에 */
static int mayFail(Node *e) {
    if (!e) return 0;
    if (e->k == N_CALL) return 1;
    if (e->k == N_BIN && (e->op == '%' || (e->op == '/' && e->ty == TY_INT))) return 1;
    return mayFail(e->a) || mayFail(e->b);
}
static void expr(G *g, Node *e);
static void coerce(G *g, int ty, Node *e) {   /* dcoD 의 숫자 변환 */
    if (ty == TY_INT) { bput(g->b, "jbc_i32("); expr(g, e); bput(g->b, ")"); }
    else if (ty == TY_BIT) { bput(g->b, "(("); expr(g, e); bput(g->b, ") != 0)"); }
    else expr(g, e);
}
static int numExpr(Node *e) { return e && numT(e->ty) && !e->chk; }
static void bin(G *g, const char *fn, Node *e, int withPos) {   /* fn(왼, 오[, 파일, 줄]) — 왼쪽부터 */
    if (mayFail(e->a) && mayFail(e->b)) {
        int t = g->tmpN++;
        bput(g->b, "({ double _x%d = ", t); expr(g, e->a); bput(g->b, "; double _y%d = ", t); expr(g, e->b);
        bput(g->b, "; %s(_x%d, _y%d", fn, t, t);
    } else { bput(g->b, "%s(", fn); expr(g, e->a); bput(g->b, ", "); expr(g, e->b); }
    if (withPos) { bput(g->b, ", "); bstr(g->b, e->file); bput(g->b, ", %d", e->line); }
    bput(g->b, mayFail(e->a) && mayFail(e->b) ? "); })" : ")");
}
static void expr(G *g, Node *e) {
    if (g->fail) return;
    switch (e->k) {
    case N_NUM: bput(g->b, "%a", e->num); return;
    case N_BOOL: bput(g->b, e->num ? "1.0" : "0.0"); return;
    case N_ID: { int v = e->chk ? -1 : var(g, e->info); if (v < 0) { g->fail = 1; return; } bput(g->b, "v%d", v); return; }
    case N_UN:
        if (!numExpr(e->a)) { g->fail = 1; return; }
        if (e->op == '!') { bput(g->b, "(("); expr(g, e->a); bput(g->b, ") == 0 ? 1.0 : 0.0)"); return; }
        if (e->op == '-') { bput(g->b, e->ty == TY_INT ? "jbc_i32(-(" : "(-("); expr(g, e->a); bput(g->b, "))"); return; }
        g->fail = 1; return;
    case N_BIN: {
        if (e->ty == TY_ANY || !numExpr(e->a) || !numExpr(e->b)) { g->fail = 1; return; }
        int I = e->ty == TY_INT;
        switch (e->op) {
        case '&': bput(g->b, "(("); expr(g, e->a); bput(g->b, ") == 0 ? 0.0 : (("); expr(g, e->b); bput(g->b, ") != 0 ? 1.0 : 0.0))"); return;
        case '|': bput(g->b, "(("); expr(g, e->a); bput(g->b, ") != 0 ? 1.0 : (("); expr(g, e->b); bput(g->b, ") != 0 ? 1.0 : 0.0))"); return;
        case '+': bin(g, I ? "jbc_addi" : "jbc_add", e, 0); return;
        case '-': bin(g, I ? "jbc_subi" : "jbc_sub", e, 0); return;
        case '*': bin(g, I ? "jbc_muli" : "jbc_mul", e, 0); return;
        case '/': if (I) bin(g, "jbc_divi", e, 1); else bin(g, "jbc_div", e, 0); return;
        case '%': bin(g, "jbc_mod", e, 1); return;
        case '<': bin(g, "jbc_lt", e, 0); return; case '>': bin(g, "jbc_gt", e, 0); return;
        case 'l': bin(g, "jbc_le", e, 0); return; case 'g': bin(g, "jbc_ge", e, 0); return;
        case 'e': bin(g, "jbc_eq", e, 0); return; case 'n': bin(g, "jbc_ne", e, 0); return;
        }
        g->fail = 1; return;
    }
    case N_CALL:
        if (e->isMath) {
            if (e->args.n > 2) { g->fail = 1; return; }
            for (int i = 0; i < e->args.n; i++) if (!numExpr(e->args.v[i])) { g->fail = 1; return; }
            int t = g->tmpN++;
            bput(g->b, "({ ");
            for (int i = 0; i < e->args.n; i++) { bput(g->b, "double _m%d_%d = ", t, i); expr(g, e->args.v[i]); bput(g->b, "; "); }
            bput(g->b, "jbc_math("); bstr(g->b, e->name); bput(g->b, ", %d", e->args.n);
            for (int i = 0; i < 2; i++) { if (i < e->args.n) bput(g->b, ", _m%d_%d", t, i); else bput(g->b, ", 0.0"); }
            bput(g->b, ", %d, ", e->ty == TY_INT); bstr(g->b, e->file); bput(g->b, ", %d); })", e->line);
            return;
        }
        if (e->target == M_USER && e->tdef) {
            int k = fnIdx(e->tdef); Node *d = e->tdef;
            if (k < 0 || !FN[k].ok || e->args.n != d->nparams) { g->fail = 1; return; }
            for (int i = 0; i < e->args.n; i++) if (!numExpr(e->args.v[i])) { g->fail = 1; return; }
            int t = g->tmpN++;
            bput(g->b, "({ jbc_deep("); bstr(g->b, e->file); bput(g->b, ", %d); ", e->line);
            for (int i = 0; i < e->args.n; i++) { bput(g->b, "double _a%d_%d = ", t, i); expr(g, e->args.v[i]); bput(g->b, "; "); }
            bput(g->b, "++*JBC_DN; double _r%d = jbc_f%d(", t, k);
            for (int i = 0; i < e->args.n; i++) bput(g->b, "%s_a%d_%d", i ? ", " : "", t, i);
            bput(g->b, "); --*JBC_DN; _r%d; })", t);
            return;
        }
        g->fail = 1; return;
    }
    g->fail = 1;
}

/* ---------- 문장 ---------- */
static int labOf(G *g, Node *n) { for (int i = g->nlab - 1; i >= 0; i--) if (g->lab[i].n == n) return g->lab[i].id; return -1; }
static void stmts(G *g, NodeList *l, int ind);
static void pad(G *g, int ind) { bput(g->b, "%*s", ind * 4, ""); }
static void stmt(G *g, Node *s, int ind) {
    if (g->fail) return;
    switch (s->k) {
    case N_VAR: {
        if (s->pub || !numT(s->ty) || s->hasDims || !s->info || (s->expr && !numExpr(s->expr))) { g->fail = 1; return; }
        int v = var(g, s->info); if (v < 0) v = newVar(g, s->info);
        pad(g, ind); bput(g->b, "double v%d = ", v);
        if (s->expr) coerce(g, s->ty, s->expr); else bput(g->b, "0.0");
        bput(g->b, ";\n"); return;
    }
    case N_ASSIGN: {
        int v = var(g, s->info);
        if (v < 0 || !numExpr(s->expr) || !numT(s->info->ty)) { g->fail = 1; return; }
        pad(g, ind); bput(g->b, "v%d = ", v); coerce(g, s->info->ty, s->expr); bput(g->b, ";\n"); return;
    }
    case N_IF: {
        if (!numExpr(s->expr) || g->nlab >= 256) { g->fail = 1; return; }
        int L = g->labN++; g->lab[g->nlab].n = s; g->lab[g->nlab++].id = L;
        pad(g, ind); bput(g->b, "L%d_top: if ((", L); expr(g, s->expr); bput(g->b, ") != 0) {\n");
        stmts(g, &s->then, ind + 1);
        pad(g, ind); bput(g->b, "}");
        if (s->hasEls) {
            bput(g->b, " else {\n");
            if (s->elseIf) stmt(g, s->els.v[0], ind + 1); else stmts(g, &s->els, ind + 1);
            pad(g, ind); bput(g->b, "}");
        }
        bput(g->b, "\n"); pad(g, ind); bput(g->b, "L%d_end: (void)0;\n", L);
        g->nlab--; return;
    }
    case N_LOOP: {
        if (s->ms || (s->expr && !numExpr(s->expr)) || (s->a && !numExpr(s->a)) || g->nlab >= 256) { g->fail = 1; return; }
        int L = g->labN++; g->lab[g->nlab].n = s; g->lab[g->nlab++].id = L;
        pad(g, ind); bput(g->b, "{\n");
        if (s->a) { pad(g, ind + 1); bput(g->b, "double c%d = floor(", L); expr(g, s->a); bput(g->b, "), k%d = 0;\n", L); }
        pad(g, ind + 1); bput(g->b, "for (;;) {\n");
        if (s->a) { pad(g, ind + 2); bput(g->b, "if (k%d++ >= c%d) break;\n", L, L); }
        if (s->expr) { pad(g, ind + 2); bput(g->b, "if (("); expr(g, s->expr); bput(g->b, ") == 0) break;\n"); }
        pad(g, ind + 2); bput(g->b, "{\n"); stmts(g, &s->body, ind + 3); pad(g, ind + 2); bput(g->b, "}\n");
        pad(g, ind + 2); bput(g->b, "L%d_cont: jbc_slice();\n", L);
        pad(g, ind + 1); bput(g->b, "}\n");
        pad(g, ind); bput(g->b, "}\n");
        pad(g, ind); bput(g->b, "L%d_end: (void)0;\n", L);
        g->nlab--; return;
    }
    case N_CALL:
        if (s->target == M_JAW && s->name && (!strcmp(s->name, "break") || !strcmp(s->name, "return"))) {
            if (s->ret) {
                if (s->args.n != 1 || !numExpr(s->args.v[0]) || !numT(s->retTy)) { g->fail = 1; return; }
                pad(g, ind); bput(g->b, "return "); coerce(g, s->retTy, s->args.v[0]); bput(g->b, ";\n"); return;
            }
            int L = labOf(g, s->jump); if (L < 0 || s->args.n) { g->fail = 1; return; }
            int isBreak = !strcmp(s->name, "break");
            pad(g, ind);
            if (isBreak) bput(g->b, "goto L%d_end;\n", L);
            else if (s->jump->k == N_LOOP) bput(g->b, "goto L%d_cont;\n", L);
            else bput(g->b, "{ jbc_slice(); goto L%d_top; }\n", L);   /* if 의 return() = 그 if 를 다시 */
            return;
        }
        g->fail = 1; return;
    }
    g->fail = 1;
}
static void stmts(G *g, NodeList *l, int ind) { for (int i = 0; i < l->n && !g->fail; i++) stmt(g, l->v[i], ind); }

/* 함수 하나 → C (안 되면 0) */
static int genFn(Buf *out, int k) {
    Node *d = FN[k].def;
    if (!numT(d->retTy) || d->nparams > 32) return 0;
    for (int i = 0; i < d->nparams; i++) if (!numT(d->params[i].ty) || !d->params[i].info) return 0;
    Buf b = {0}; G g = {0}; g.b = &b;
    bput(&b, "static double jbc_f%d(", k);
    for (int i = 0; i < d->nparams; i++) bput(&b, "%sdouble a%d", i ? ", " : "", i);
    bput(&b, d->nparams ? ") {   /* " : "void) {   /* ");
    bput(&b, "%s:%d %s */\n", d->file ? d->file : "", d->line, d->name);
    for (int i = 0; i < d->nparams; i++) {
        int v = newVar(&g, d->params[i].info); int ty = d->params[i].ty;
        bput(&b, "    double v%d = %s(a%d)%s;\n", v, ty == TY_INT ? "jbc_i32" : ty == TY_BIT ? "(" : "", i, ty == TY_BIT ? " != 0)" : "");
    }
    stmts(&g, &d->body, 1);
    bput(&b, "    return 0.0;\n}\n");
    free(g.vi);
    if (g.fail) { free(b.b); return 0; }
    bput(out, "%s", b.b); free(b.b); return 1;
}

static const char *HEAD =
    "/* 자동으로 만든 파일 — jawbreaker --cgen (runtime/src/cgen.c) · 고치지 마세요 */\n"
    "#include <math.h>\n#include <stdint.h>\n#pragma GCC diagnostic ignored \"-Wunused-label\"\n#pragma GCC diagnostic ignored \"-Wunused-function\"\n"
    "typedef double (*JbcFn)(const double *a);\n"
    "typedef struct { const char *mod, *fn; JbcFn f; } JbcEnt;\n"
    "extern __thread int *JBC_DN;\n"
    "void jbc_slice(void); void jbc_fail(const char *file, int line, const char *msg);\n"
    "double jbc_math(const char *name, int n, double x0, double x1, int isInt, const char *file, int line);\n"
    "static inline double jbc_i32(double x) {\n"
    "    if (x > -2147483649.0 && x < 2147483648.0) return (int32_t)x;\n"
    "    if (!isfinite(x)) return 0; double t = fmod(trunc(x), 4294967296.0); if (t < 0) t += 4294967296.0; return (int32_t)(uint32_t)t;\n"
    "}\n"
    "static inline void jbc_deep(const char *f, int l) { if (*JBC_DN >= 200) jbc_fail(f, l, \"함수 호출이 너무 깊습니다 (무한 재귀?)\"); }\n"
    "static inline double jbc_add(double x, double y) { return x + y; }\n"
    "static inline double jbc_sub(double x, double y) { return x - y; }\n"
    "static inline double jbc_mul(double x, double y) { return x * y; }\n"
    "static inline double jbc_div(double x, double y) { return x / y; }\n"
    "static inline double jbc_addi(double x, double y) { return jbc_i32(x + y); }\n"
    "static inline double jbc_subi(double x, double y) { return jbc_i32(x - y); }\n"
    "static inline double jbc_muli(double x, double y) { return (double)(int32_t)((uint32_t)jbc_i32(x) * (uint32_t)jbc_i32(y)); }\n"
    "static inline double jbc_divi(double x, double y, const char *f, int l) { if (y == 0) jbc_fail(f, l, \"0으로 나눌 수 없습니다\"); return jbc_i32(trunc(x / y)); }\n"
    "static inline double jbc_mod(double x, double y, const char *f, int l) { if (y == 0) jbc_fail(f, l, \"0으로 나눈 나머지는 구할 수 없습니다\"); return fmod(x, y); }\n"
    "static inline double jbc_lt(double x, double y) { return x < y; }\n"
    "static inline double jbc_gt(double x, double y) { return x > y; }\n"
    "static inline double jbc_le(double x, double y) { return x <= y; }\n"
    "static inline double jbc_ge(double x, double y) { return x >= y; }\n"
    "static inline double jbc_eq(double x, double y) { return x == y; }\n"
    "static inline double jbc_ne(double x, double y) { return x != y; }\n";

/* 파일 전체 (해시 줄 빼고) — --cgen 과 cgen_link 가 똑같이 만듦 */
static char *genAll(int *count) {
    collect();
    /* 컴파일할 수 있는 것만 남을 때까지 (못 하는 함수를 부르는 함수도 못 함) */
    for (int changed = 1; changed; ) {
        changed = 0;
        for (int k = 0; k < NFN; k++) if (FN[k].ok) { Buf t = {0}; if (!genFn(&t, k)) { FN[k].ok = 0; changed = 1; } free(t.b); }
    }
    Buf b = {0}; int n = 0;
    bput(&b, "%s", HEAD);
    for (int k = 0; k < NFN; k++) if (FN[k].ok) {   /* 서로 부를 수 있게 먼저 선언 */
        Node *d = FN[k].def; bput(&b, "static double jbc_f%d(", k);
        for (int i = 0; i < d->nparams; i++) bput(&b, "%sdouble", i ? ", " : ""); bput(&b, d->nparams ? ");\n" : "void);\n");
    }
    for (int k = 0; k < NFN; k++) if (FN[k].ok) { genFn(&b, k); n++; }
    for (int k = 0; k < NFN; k++) if (FN[k].ok) {
        Node *d = FN[k].def; bput(&b, "static double jbc_w%d(const double *a) { (void)a; return jbc_f%d(", k, k);
        for (int i = 0; i < d->nparams; i++) bput(&b, "%sa[%d]", i ? ", " : "", i); bput(&b, "); }\n");
    }
    bput(&b, "const int JBC_N = %d;\nconst JbcEnt JBC_TAB[%d] = {\n", n, n ? n : 1);
    for (int k = 0; k < NFN; k++) if (FN[k].ok) { bput(&b, "    { "); bstr(&b, FN[k].m->name); bput(&b, ", "); bstr(&b, FN[k].def->name); bput(&b, ", jbc_w%d },\n", k); }
    bput(&b, "};\n");
    if (count) *count = n;
    return b.b;
}
static void hashOf(const char *s, char out[17]) {   /* FNV-1a 64 */
    unsigned long long h = 1469598103934665603ULL;
    for (const unsigned char *q = (const unsigned char *)s; *q; q++) { h ^= *q; h *= 1099511628211ULL; }
    snprintf(out, 17, "%016llx", h);
}

/* jawbreaker --cgen 나온파일.c — 검사가 끝난 뒤 (jb_build) */
int cgen_write(const char *path) {
    int n; char *t = genAll(&n); char h[17]; hashOf(t, h);
    FILE *f = fopen(path, "wb"); if (!f) { fprintf(stderr, "쓸 수 없습니다: %s\n", path); free(t); return 1; }
    fputs(t, f); fprintf(f, "const char JBC_HASH[] = \"%s\";\n", h); fclose(f);
    printf("컴파일: 값 함수 %d / %d 개를 C 로 (%s)\n", n, NFN, path);
    for (int k = 0; k < NFN; k++) if (!FN[k].ok && getenv("JDH_CGEN_WHY")) printf("  실행기로: %s:%d %s\n", FN[k].def->file, FN[k].def->line, FN[k].def->name);
    free(t); return 0;
}
/* 시작할 때 — 컴파일된 코드가 지금 코드와 같으면 이어 붙임 */
void cgen_link(void) {
    if (JBC_N <= 0) return;
    const char *ip = getenv("JDH_INTERP"); if (ip && *ip && *ip != '0') return;
    char *t = genAll(NULL); char h[17]; hashOf(t, h); free(t);
    if (strcmp(h, JBC_HASH)) return;   /* 코드가 바뀜 → 전부 실행기 */
    for (int i = 0; i < JBC_N; i++)
        for (int k = 0; k < NFN; k++)
            if (FN[k].ok && !strcmp(FN[k].m->name, JBC_TAB[i].mod) && !strcmp(FN[k].def->name, JBC_TAB[i].fn)) FN[k].def->cfn = (void *)JBC_TAB[i].f;
}
