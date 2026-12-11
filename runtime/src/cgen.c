/* cgen.c — 컴파일러 (docs/design/compiler.md) · 1단계: 값을 돌려주는 함수 (숫자만) 를 C 로 · 2단계: run{ } · 함수 몸통을 C 로 (아래 「2단계」)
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
extern const int JBC_NB;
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
static int vInt(G *g, int v) { return g->vi[v]->ty == TY_INT; }   /* int 변수 = C 의 int32_t */
static int newVar(G *g, Info *in) { g->vi = jb_realloc(g->vi, sizeof(Info*) * (g->nv + 1)); g->vi[g->nv] = in; return g->nv++; }
/* 실패할 수 있는 식 (오류 · 깊이 · 감시) — 둘 다 그렇다면 왼쪽부터 계산하도록 임시 변수에 */
static int mayFail(Node *e) {
    if (!e) return 0;
    if (e->k == N_CALL) return 1;
    if (e->k == N_BIN && (e->op == '%' || (e->op == '/' && e->ty == TY_INT))) return 1;
    return mayFail(e->a) || mayFail(e->b);
}
static void expr(G *g, Node *e);
static int iok1(G *g, Node *e);
static void ei(G *g, Node *e);
static void coerce(G *g, int ty, Node *e) {   /* dcoD 의 숫자 변환 */
    if (ty == TY_INT) { if (iok1(g, e)) ei(g, e); else { bput(g->b, "(int32_t)jbc_i32("); expr(g, e); bput(g->b, ")"); } }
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
/* 컴파일된 값 함수 부르기 — 깊이 (dn) 는 인자로 (실행기의 dc->n 과 같은 값 · 200 이면 오류) · 인자는 왼쪽부터 · 매개변수 형식으로 (int = int32_t) */
static void callT(G *g, Node *e, int k) {
    Node *d = e->tdef; int t = g->tmpN++;
    bput(g->b, "({ if (dn >= 200) jbc_fail("); bstr(g->b, e->file); bput(g->b, ", %d, \"함수 호출이 너무 깊습니다 (무한 재귀?)\"); ", e->line);
    for (int i = 0; i < e->args.n; i++) {
        int ty = d->params[i].ty;
        bput(g->b, "%s _a%d_%d = ", ty == TY_INT ? "int32_t" : "double", t, i);
        if (ty == TY_INT) coerce(g, TY_INT, e->args.v[i]);
        else if (ty == TY_BIT) { bput(g->b, "(("); expr(g, e->args.v[i]); bput(g->b, ") != 0)"); }
        else expr(g, e->args.v[i]);
        bput(g->b, "; ");
    }
    bput(g->b, "jbc_g%d(", k);
    for (int i = 0; i < e->args.n; i++) bput(g->b, "_a%d_%d, ", t, i);
    bput(g->b, "dn + 1); })");
}
static int iok1(G *g, Node *e) {   /* int 끼리 → int32_t 로 계산할 수 있나 */
    if (!e || e->ty != TY_INT || e->chk) return 0;
    switch (e->k) {
    case N_NUM: return 1;
    case N_ID: { int v = var(g, e->info); return v >= 0 && vInt(g, v); }
    case N_UN: return e->op == '-' && iok1(g, e->a);
    case N_BIN: return e->op && strchr("+-*/", e->op) && e->a->ty == TY_INT && e->b->ty == TY_INT && iok1(g, e->a) && iok1(g, e->b);
    case N_CALL: if (e->isMath || e->target != M_USER || !e->tdef || e->tdef->retTy != TY_INT) return 0;
        { int k = fnIdx(e->tdef); return k >= 0 && FN[k].ok && e->args.n == e->tdef->nparams; }
    }
    return 0;
}
static void ei(G *g, Node *e) {
    if (g->fail) return;
    switch (e->k) {
    case N_NUM: { double v = e->num; if (v == trunc(v) && v >= -2147483647.0 && v <= 2147483647.0) bput(g->b, "%d", (int)v); else bput(g->b, "(int32_t)jbc_i32(%a)", v); return; }
    case N_ID: bput(g->b, "v%d", var(g, e->info)); return;
    case N_UN: bput(g->b, "jbc_ineg("); ei(g, e->a); bput(g->b, ")"); return;
    case N_BIN: {
        const char *fn = e->op == '+' ? "jbc_iadd" : e->op == '-' ? "jbc_isub" : e->op == '*' ? "jbc_imul" : "jbc_idiv";
        int t = g->tmpN++;
        bput(g->b, "({ int32_t _p%d = ", t); ei(g, e->a); bput(g->b, "; int32_t _q%d = ", t); ei(g, e->b); bput(g->b, "; %s(_p%d, _q%d", fn, t, t);
        if (e->op == '/') { bput(g->b, ", "); bstr(g->b, e->file); bput(g->b, ", %d", e->line); }
        bput(g->b, "); })");
        return;
    }
    case N_CALL: callT(g, e, fnIdx(e->tdef)); return;
    }
    g->fail = 1;
}
static void expr(G *g, Node *e) {
    if (g->fail) return;
    switch (e->k) {
    case N_NUM: bput(g->b, "%a", e->num); return;
    case N_BOOL: bput(g->b, e->num ? "1.0" : "0.0"); return;
    case N_ID: { int v = e->chk ? -1 : var(g, e->info); if (v < 0) { g->fail = 1; return; } bput(g->b, vInt(g, v) ? "(double)v%d" : "v%d", v); return; }
    case N_UN:
        if (!numExpr(e->a)) { g->fail = 1; return; }
        if (iok1(g, e)) { bput(g->b, "(double)"); ei(g, e); return; }
        if (e->op == '!') { bput(g->b, "(("); expr(g, e->a); bput(g->b, ") == 0 ? 1.0 : 0.0)"); return; }
        if (e->op == '-') { bput(g->b, e->ty == TY_INT ? "jbc_i32(-(" : "(-("); expr(g, e->a); bput(g->b, "))"); return; }
        g->fail = 1; return;
    case N_BIN: {
        if (e->ty == TY_ANY || !numExpr(e->a) || !numExpr(e->b)) { g->fail = 1; return; }
        int I = e->ty == TY_INT;
        if (iok1(g, e)) { bput(g->b, "(double)"); ei(g, e); return; }
        if (strchr("<>lgen", e->op) && iok1(g, e->a) && iok1(g, e->b)) {   /* int 끼리 비교 */
            const char *o = e->op == '<' ? "<" : e->op == '>' ? ">" : e->op == 'l' ? "<=" : e->op == 'g' ? ">=" : e->op == 'e' ? "==" : "!=";
            int t = g->tmpN++;
            bput(g->b, "({ int32_t _p%d = ", t); ei(g, e->a); bput(g->b, "; int32_t _q%d = ", t); ei(g, e->b); bput(g->b, "; (double)(_p%d %s _q%d); })", t, o, t);
            return;
        }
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
            if (d->retTy == TY_INT) bput(g->b, "(double)");
            callT(g, e, k);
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
        pad(g, ind); bput(g->b, "%s v%d = ", vInt(g, v) ? "int32_t" : "double", v);
        if (s->expr) coerce(g, s->ty, s->expr); else bput(g->b, "0");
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
        pad(g, ind + 2); bput(g->b, "L%d_cont: JBC_SL();\n", L);
        pad(g, ind + 1); bput(g->b, "}\n");
        pad(g, ind); bput(g->b, "}\n");
        pad(g, ind); bput(g->b, "L%d_end: (void)0;\n", L);
        g->nlab--; return;
    }
    case N_CALL:
        if (s->target == M_JAW && s->name && (!strcmp(s->name, "break") || !strcmp(s->name, "return"))) {
            if (s->ret) {
                if (s->args.n != 1 || !numExpr(s->args.v[0]) || !numT(s->retTy)) { g->fail = 1; return; }
                pad(g, ind); bput(g->b, "return "); coerce(g, s->retTy, s->args.v[0]); bput(g->b, ";\n"); return;   /* 함수의 돌려주는 형식 (int = int32_t) */
            }
            int L = labOf(g, s->jump); if (L < 0 || s->args.n) { g->fail = 1; return; }
            int isBreak = !strcmp(s->name, "break");
            pad(g, ind);
            if (isBreak) bput(g->b, "goto L%d_end;\n", L);
            else if (s->jump->k == N_LOOP) bput(g->b, "goto L%d_cont;\n", L);
            else bput(g->b, "{ JBC_SL(); goto L%d_top; }\n", L);   /* if 의 return() = 그 if 를 다시 */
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
    bput(&b, "static %s jbc_g%d(", d->retTy == TY_INT ? "int32_t" : "double", k);
    for (int i = 0; i < d->nparams; i++) bput(&b, "%s v%d, ", d->params[i].ty == TY_INT ? "int32_t" : "double", i);
    bput(&b, "int dn) {   /* %s:%d %s — dn = 함수 깊이 (실행기의 dc->n) */\n", d->file ? d->file : "", d->line, d->name);
    for (int i = 0; i < d->nparams; i++) newVar(&g, d->params[i].info);   /* 매개변수 = v0 … (부르는 쪽이 형식에 맞춰 넘김) */
    bput(&b, "    (void)dn;\n");
    stmts(&g, &d->body, 1);
    bput(&b, "    return 0;\n}\n");
    free(g.vi);
    if (g.fail) { free(b.b); return 0; }
    bput(out, "%s", b.b); free(b.b); return 1;
}

/* ================= 2단계: run{ } · 함수 몸통 (docs/design/compiler.md 7장) =================
 *   몸통 하나 = C 함수 하나 (int jbc_bK(void *env) — seq(몸통, 0, env) 와 같은 신호를 돌려줌)
 *   if · loop · run · 숫자 var · 숫자 대입 은 C 로 · 나머지 문장 (명령 · 문자열 · 리스트 · 오브젝트 …) 은 실행기의 exec 를 그 마디로 부름
 *   숫자 지역 변수는 C 변수로 올림 — 실행기로 넘기는 마디가 그 변수를 하나도 건드리지 않을 때만 (아니면 실행기의 환경에 그대로)
 *   문장마다 실행기와 같은 문 (멈춤 · 일시 정지 · 귀속 오브젝트 차례) 과 신호 (C.sig) 확인 · break() · return() 은 실행기의 C.jump 그대로 */
static Node **ND; static int NND;   /* 생성한 코드가 번호로 가리키는 마디 — --cgen 과 cgen_link 가 같은 차례로 만듦 */
Node *jbc_nd(int i) { return ND[i]; }
int jbc_exec(int i, void *env) { return exec(ND[i], env); }
double jbc_evn(int i, void *env) { return evn(ND[i], env); }
int jbc_jump(int i) { return C.jump == ND[i]; }
int jbc_sig(int r) { if (r == S_OK && C.sig) { r = C.sig; C.sig = 0; } return r; }
void *jbc_pslot(void *env, int i, int p) { return env_get(env, ND[i]->params[p].name); }
void *jbc_slot(int i, void *env) { return env_get(env, ND[i]->name); }
double jbc_ld(void *s) { Slot *q = s; return q->v.k == V_NUM ? q->v.u.n : 0; }
void jbc_st(void *s, double x) { Slot *q = s; if (q->v.k == V_NUM) q->v.u.n = x; }

typedef struct { NodeList *l; Module *m; Node *def; int ok; } Bd;
static Bd *BD; static int NBD;
typedef struct { Buf *b; int dry; Info **pv; int npv; char *sp; Node **dl; int ndl; int lab, nde; } G2;   /* nde = 실행기로 넘긴 곳의 수 (문장 뒤 신호 확인이 필요한지) */
/* sp[v] = 넘기는 마디가 건드리는 변수 — C 변수가 주인이고, 실행기 쪽 칸 (sv) 에 넘기기 전에 써 두고 돌아오면 다시 읽음 */

static int ndref(G2 *g, Node *n) {
    if (g->dry) return 0;
    ND = jb_realloc(ND, sizeof(Node *) * (NND + 1)); ND[NND] = n; return NND++;
}
static int pidx(G2 *g, Info *in) { if (!in) return -1; for (int i = 0; i < g->npv; i++) if (g->pv[i] == in) return i; return -1; }
static void deleg(G2 *g, Node *n) { if (!g->dry) return; g->dl = jb_realloc(g->dl, sizeof(Node *) * (g->ndl + 1)); g->dl[g->ndl++] = n; }
static int refs(Node *n, Info *v);
static void spill(G2 *g, Node *n, int post, Info *skip) {   /* 넘기기 전: C → 칸 · 돌아온 뒤: 칸 → C */
    if (g->dry) return;
    for (int v = 0; v < g->npv; v++) if (g->sp[v] && g->pv[v] != skip && refs(n, g->pv[v]))
        bput(g->b, post ? "if (s%d) v%d = jbc_ld(s%d); " : "if (s%d) jbc_st(s%d, v%d); ", v, v, v);
}

/* 식을 C 로 만들 수 있나 (아니면 실행기의 evn) */
static int can2(G2 *g, Node *e) {
    if (!numExpr(e)) return 0;
    switch (e->k) {
    case N_NUM: case N_BOOL: return 1;
    case N_ID: return pidx(g, e->info) >= 0;
    case N_UN: return (e->op == '!' || e->op == '-') && numExpr(e->a);
    case N_BIN: if (e->ty == TY_ANY || !numExpr(e->a) || !numExpr(e->b)) return 0;
        return strchr("&|+-*/%<>lgen", e->op) != NULL;
    case N_CALL: if (!e->isMath || e->args.n > 2) return 0;
        for (int i = 0; i < e->args.n; i++) if (!numExpr(e->args.v[i])) return 0;
        return 1;
    }
    return 0;
}
static int may2(G2 *g, Node *e) {   /* 오류 · 부작용이 있을 수 있음 → 왼쪽부터 계산 */
    if (!can2(g, e)) return 1;
    switch (e->k) {
    case N_NUM: case N_BOOL: case N_ID: return 0;
    case N_UN: return may2(g, e->a);
    case N_BIN: if (e->op == '%' || (e->op == '/' && e->ty == TY_INT)) return 1; return may2(g, e->a) || may2(g, e->b);
    }
    return 1;
}
static void x2(G2 *g, Node *e, const char *E);
static int isI(G2 *g, int v) { return g->pv[v]->ty == TY_INT; }   /* int 로 올린 변수 = C 의 int32_t */
/* int 끼리의 식을 C 의 int32_t 로 (실행기의 i32(double 계산) 과 같은 값) — 아니면 0 */
static int intOk(G2 *g, Node *e) {
    if (!e || e->ty != TY_INT || !can2(g, e)) return 0;
    switch (e->k) {
    case N_NUM: return 1;
    case N_ID: return isI(g, pidx(g, e->info));
    case N_UN: return e->op == '-' && intOk(g, e->a);
    case N_BIN: return strchr("+-*/", e->op) && e->a->ty == TY_INT && e->b->ty == TY_INT && intOk(g, e->a) && intOk(g, e->b);
    }
    return 0;
}
static void xi(G2 *g, Node *e, const char *E) {   /* int32_t 식 (intOk 이 아니면 jbc_i32(double)) */
    if (!intOk(g, e)) { bput(g->b, "(int32_t)jbc_i32("); x2(g, e, E); bput(g->b, ")"); return; }
    switch (e->k) {
    case N_NUM: { double v = e->num; if (v == trunc(v) && v >= -2147483647.0 && v <= 2147483647.0) bput(g->b, "%d", (int)v); else bput(g->b, "(int32_t)jbc_i32(%a)", v); return; }
    case N_ID: bput(g->b, "v%d", pidx(g, e->info)); return;
    case N_UN: bput(g->b, "jbc_ineg("); xi(g, e->a, E); bput(g->b, ")"); return;
    case N_BIN: {
        const char *fn = e->op == '+' ? "jbc_iadd" : e->op == '-' ? "jbc_isub" : e->op == '*' ? "jbc_imul" : "jbc_idiv";
        int both = may2(g, e->a) && may2(g, e->b), t = g->lab++;
        if (both) { bput(g->b, "({ int32_t _p%d = ", t); xi(g, e->a, E); bput(g->b, "; int32_t _q%d = ", t); xi(g, e->b, E); bput(g->b, "; %s(_p%d, _q%d", fn, t, t); }
        else { bput(g->b, "%s(", fn); xi(g, e->a, E); bput(g->b, ", "); xi(g, e->b, E); }
        if (e->op == '/') { bput(g->b, ", "); bstr(g->b, e->file); bput(g->b, ", %d", e->line); }
        bput(g->b, both ? "); })" : ")");
        return;
    }
    }
}
static void bin2(G2 *g, const char *fn, Node *e, int withPos, const char *E) {
    int both = may2(g, e->a) && may2(g, e->b);
    if (both) {
        int t = g->lab++;
        bput(g->b, "({ double _x%d = ", t); x2(g, e->a, E); bput(g->b, "; double _y%d = ", t); x2(g, e->b, E);
        bput(g->b, "; %s(_x%d, _y%d", fn, t, t);
    } else { bput(g->b, "%s(", fn); x2(g, e->a, E); bput(g->b, ", "); x2(g, e->b, E); }
    if (withPos) { bput(g->b, ", "); bstr(g->b, e->file); bput(g->b, ", %d", e->line); }
    bput(g->b, both ? "); })" : ")");
}
static void x2(G2 *g, Node *e, const char *E) {
    if (!can2(g, e)) {
        deleg(g, e); int t = g->lab++;
        bput(g->b, "({ "); spill(g, e, 0, NULL); bput(g->b, "double _d%d = jbc_evn(%d, %s); dirty = 1; ", t, ndref(g, e), E); spill(g, e, 1, NULL); bput(g->b, "_d%d; })", t); g->nde++;
        return;
    }
    switch (e->k) {
    case N_NUM: bput(g->b, "%a", e->num); return;
    case N_BOOL: bput(g->b, e->num ? "1.0" : "0.0"); return;
    case N_ID: { int v = pidx(g, e->info); bput(g->b, isI(g, v) ? "(double)v%d" : "v%d", v); return; }
    case N_UN:
        if (intOk(g, e)) { bput(g->b, "(double)"); xi(g, e, E); return; }
        if (e->op == '!') { bput(g->b, "(("); x2(g, e->a, E); bput(g->b, ") == 0 ? 1.0 : 0.0)"); return; }
        bput(g->b, e->ty == TY_INT ? "jbc_i32(-(" : "(-("); x2(g, e->a, E); bput(g->b, "))"); return;
    case N_BIN: {
        int I = e->ty == TY_INT;
        if (intOk(g, e)) { bput(g->b, "(double)"); xi(g, e, E); return; }
        if (strchr("<>lgen", e->op) && intOk(g, e->a) && intOk(g, e->b)) {   /* int 끼리 비교 — 값이 정확하므로 같음 */
            const char *o = e->op == '<' ? "<" : e->op == '>' ? ">" : e->op == 'l' ? "<=" : e->op == 'g' ? ">=" : e->op == 'e' ? "==" : "!=";
            int both = may2(g, e->a) && may2(g, e->b), t = g->lab++;
            if (both) { bput(g->b, "({ int32_t _p%d = ", t); xi(g, e->a, E); bput(g->b, "; int32_t _q%d = ", t); xi(g, e->b, E); bput(g->b, "; (double)(_p%d %s _q%d); })", t, o, t); }
            else { bput(g->b, "(double)(("); xi(g, e->a, E); bput(g->b, ") %s (", o); xi(g, e->b, E); bput(g->b, "))"); }
            return;
        }
        switch (e->op) {
        case '&': bput(g->b, "(("); x2(g, e->a, E); bput(g->b, ") == 0 ? 0.0 : (("); x2(g, e->b, E); bput(g->b, ") != 0 ? 1.0 : 0.0))"); return;
        case '|': bput(g->b, "(("); x2(g, e->a, E); bput(g->b, ") != 0 ? 1.0 : (("); x2(g, e->b, E); bput(g->b, ") != 0 ? 1.0 : 0.0))"); return;
        case '+': bin2(g, I ? "jbc_addi" : "jbc_add", e, 0, E); return;
        case '-': bin2(g, I ? "jbc_subi" : "jbc_sub", e, 0, E); return;
        case '*': bin2(g, I ? "jbc_muli" : "jbc_mul", e, 0, E); return;
        case '/': if (I) bin2(g, "jbc_divi", e, 1, E); else bin2(g, "jbc_div", e, 0, E); return;
        case '%': bin2(g, "jbc_mod", e, 1, E); return;
        case '<': bin2(g, "jbc_lt", e, 0, E); return; case '>': bin2(g, "jbc_gt", e, 0, E); return;
        case 'l': bin2(g, "jbc_le", e, 0, E); return; case 'g': bin2(g, "jbc_ge", e, 0, E); return;
        case 'e': bin2(g, "jbc_eq", e, 0, E); return; case 'n': bin2(g, "jbc_ne", e, 0, E); return;
        }
        return;
    }
    case N_CALL: {
        int t = g->lab++;
        bput(g->b, "({ ");
        for (int i = 0; i < e->args.n; i++) { bput(g->b, "double _m%d_%d = ", t, i); x2(g, e->args.v[i], E); bput(g->b, "; "); }
        bput(g->b, "jbc_math("); bstr(g->b, e->name); bput(g->b, ", %d", e->args.n);
        for (int i = 0; i < 2; i++) { if (i < e->args.n) bput(g->b, ", _m%d_%d", t, i); else bput(g->b, ", 0.0"); }
        bput(g->b, ", %d, ", e->ty == TY_INT); bstr(g->b, e->file); bput(g->b, ", %d); })", e->line);
        return;
    }
    }
}
static void co2(G2 *g, int ty, Node *e, const char *E) {
    if (ty == TY_INT) { xi(g, e, E); return; }   /* 받는 쪽이 int 변수 (int32_t) */
    else if (ty == TY_BIT) { bput(g->b, "(("); x2(g, e, E); bput(g->b, ") != 0)"); }
    else x2(g, e, E);
}
/* 이 문장이 C 로만 도나 (실행기로 넘기는 문장이 없음 — 식은 넘겨도 됨: 변수를 만들지 않음) */
static int pure2(G2 *g, Node *s);
static int pureL(G2 *g, NodeList *l) { for (int i = 0; i < l->n; i++) if (!pure2(g, l->v[i])) return 0; return 1; }
static int pure2(G2 *g, Node *s) {
    switch (s->k) {
    case N_VAR: { int v = s->pub ? -1 : pidx(g, s->info); return v >= 0 && !g->sp[v]; }
    case N_ASSIGN: return pidx(g, s->info) >= 0 && numExpr(s->expr);
    case N_IF: return pureL(g, &s->then) && (!s->hasEls || (s->elseIf ? pure2(g, s->els.v[0]) : pureL(g, &s->els)));
    case N_LOOP: case N_RUN: return pureL(g, &s->body);
    }
    return 0;
}
static int hasVar(NodeList *l) { for (int i = 0; i < l->n; i++) if (l->v[i]->k == N_VAR && !l->v[i]->pub) return 1; return 0; }
static void st2(G2 *g, Node *s, const char *E, const char *H, int ind);
static void nullSp(G2 *g, NodeList *l) {
    for (int i = 0; i < l->n; i++) {
        Node *s = l->v[i]; int v = s->k == N_VAR && !s->pub ? pidx(g, s->info) : -1;
        if (v >= 0 && g->sp[v]) bput(g->b, " s%d = 0;", v);
        nullSp(g, &s->body); nullSp(g, &s->then); nullSp(g, &s->els);
    }
}
static void list2(G2 *g, NodeList *l, const char *E, const char *H, int ind, int root) {
    char E2[24], H2[24]; const char *Hp = H; int env = !root && hasVar(l) && !pureL(g, l), k = 0;
    if (env) {   /* block() 와 같게: var 가 있는 블록은 새 환경 */
        k = g->lab++; snprintf(E2, sizeof E2, "e%d", k); snprintf(H2, sizeof H2, "H%d", k);
        bput(g->b, "%*s{ void *e%d = jbc_take(%s);\n", ind * 4, "", k, E);
        E = E2; H = H2;
    }
    for (int i = 0; i < l->n; i++) {
        /* 문 (멈춤 · 일시 정지 · 오브젝트 차례) 은 다른 run 이 돌 수 있었던 뒤 (dirty: 실행기로 넘김 · 차례 넘김) 에만 — 그 사이에는 바뀌지 않음 (GIL) */
        bput(g->b, "%*sif (dirty) { dirty = 0; if ((r = jbc_gate(%s)) != 0) goto %s; }   /* %d */\n", ind * 4, "", E, H, l->v[i]->line);
        int d0 = g->nde;
        st2(g, l->v[i], E, H, ind);
        if (g->nde != d0) bput(g->b, "%*sif ((r = jbc_sig(r)) != 0) goto %s;\n", ind * 4, "", H);   /* C.sig 는 실행기로 넘긴 곳에서만 생김 */
    }
    if (env) {
        Buf z = {0}; Buf *ob = g->b; g->b = &z; bput(&z, " "); nullSp(g, l); g->b = ob;   /* 이 환경을 돌려주면 그 안의 칸은 없어짐 */
        bput(g->b, "%*sjbc_give(e%d);%s goto N%d;\n%*sH%d: jbc_give(e%d);%s goto %s;\n%*sN%d: ; }\n", ind * 4, "", k, z.b, k, ind * 4, "", k, k, z.b, Hp, ind * 4, "", k);
        free(z.b);
    }
}
static void st2(G2 *g, Node *s, const char *E, const char *H, int ind) {
    int I = ind * 4;
    switch (s->k) {
    case N_VAR: {
        int v = s->pub ? -1 : pidx(g, s->info); if (v < 0) break;
        if (g->sp[v]) {   /* 실행기가 칸을 만들고 (값 계산 포함) → C 로 읽음 */
            int i = ndref(g, s); deleg(g, s);
            bput(g->b, "%*s", I, ""); spill(g, s, 0, s->info);
            bput(g->b, "r = jbc_exec(%d, %s); dirty = 1; s%d = jbc_slot(%d, %s); v%d = jbc_ld(s%d); ", i, E, v, i, E, v, v); g->nde++; spill(g, s, 1, s->info); bput(g->b, "\n");
            return;
        }
        bput(g->b, "%*sv%d = ", I, "", v);
        if (s->expr) co2(g, s->ty, s->expr, E); else bput(g->b, "0.0");
        bput(g->b, "; r = 0;\n"); return;
    }
    case N_ASSIGN: {
        int v = pidx(g, s->info); if (v < 0 || !numExpr(s->expr)) break;
        bput(g->b, "%*sv%d = ", I, "", v); co2(g, s->info->ty, s->expr, E); bput(g->b, "; r = 0;\n"); return;
    }
    case N_IF: {   /* runIf 와 같음 */
        int L = g->lab++, i = ndref(g, s); char Hh[24]; snprintf(Hh, sizeof Hh, "L%d_h", L);
        bput(g->b, "%*sL%d_top: if ((", I, "", L); x2(g, s->expr, E); bput(g->b, ") != 0) {\n");
        list2(g, &s->then, E, Hh, ind + 1, 0);
        bput(g->b, "%*s}", I, "");
        if (s->hasEls) {
            bput(g->b, " else {\n");
            if (s->elseIf) st2(g, s->els.v[0], E, Hh, ind + 1); else list2(g, &s->els, E, Hh, ind + 1, 0);
            bput(g->b, "%*s}", I, "");
        }
        bput(g->b, "\n%*sgoto L%d_end;\n", I, "", L);
        bput(g->b, "%*sL%d_h: if ((r == %d || r == %d) && jbc_jump(%d)) { if (r == %d) goto L%d_end; JBC_SLD(); goto L%d_top; }\n", I, "", L, S_BREAK, S_CONT, i, S_BREAK, L, L);
        bput(g->b, "%*sgoto %s;\n%*sL%d_end: r = 0;\n", I, "", H, I, "", L);
        return;
    }
    case N_LOOP: {   /* runLoop 와 같음 */
        int L = g->lab++, i = ndref(g, s); char Hh[24]; snprintf(Hh, sizeof Hh, "L%d_h", L);
        bput(g->b, "%*s{ double t%d = -1, c%d = 0, k%d = 0; (void)t%d; (void)c%d; (void)k%d;\n", I, "", L, L, L, L, L, L);
        if (s->ms) { bput(g->b, "%*st%d = jbc_perf() + ", I + 4, "", L); x2(g, s->ms, E); bput(g->b, ";\n"); }
        if (s->a) { bput(g->b, "%*sc%d = floor(", I + 4, "", L); x2(g, s->a, E); bput(g->b, ");\n"); }
        bput(g->b, "%*sfor (;;) {\n", I + 4, "");
        if (s->a) bput(g->b, "%*sif (k%d++ >= c%d) break;\n", I + 8, "", L, L);
        if (s->ms) bput(g->b, "%*sif (jbc_perf() >= t%d) break;\n", I + 8, "", L);
        if (s->expr) { bput(g->b, "%*sif ((", I + 8, ""); x2(g, s->expr, E); bput(g->b, ") == 0) break;\n"); }
        list2(g, &s->body, E, Hh, ind + 2, 0);
        bput(g->b, "%*sgoto L%d_c;\n", I + 8, "", L);
        bput(g->b, "%*sL%d_h: if ((r == %d || r == %d) && jbc_jump(%d)) { if (r == %d) break; goto L%d_c; }\n", I + 8, "", L, S_BREAK, S_CONT, i, S_BREAK, L);
        bput(g->b, "%*sgoto %s;\n%*sL%d_c: JBC_SLD();\n", I + 8, "", H, I + 8, "", L);
        bput(g->b, "%*s}\n%*s}\n%*sr = 0;\n", I + 4, "", I, "", I, "");
        return;
    }
    case N_RUN:
        list2(g, &s->body, E, H, ind, 0);
        bput(g->b, "%*sr = 0;\n", I, "");
        return;
    }
    deleg(g, s);
    bput(g->b, "%*s", I, ""); spill(g, s, 0, NULL);
    bput(g->b, "r = jbc_exec(%d, %s); dirty = 1; ", ndref(g, s), E); spill(g, s, 1, NULL); bput(g->b, "\n"); g->nde++;
}

/* 실행기로 넘기는 마디가 이 변수를 건드리나 (조금이라도 의심되면 건드린다고 봄) */
static int refsD;
static int refs(Node *n, Info *v);
static int refsL(NodeList *l, Info *v) { for (int i = 0; i < l->n; i++) if (refs(l->v[i], v)) return 1; return 0; }
static int refs(Node *n, Info *v) {
    if (!n) return 0;
    if (refsD > 400) return 1;   /* 너무 깊음 = 건드린다고 봄 */
    if (n->info == v || n->asInfo == v || n->jinfo == v) return 1;
    if (n->k != N_CALL && n->name && !strcmp(n->name, v->name)) return 1;
    if ((n->asName && !strcmp(n->asName, v->name)) || (n->jname && !strcmp(n->jname, v->name))) return 1;
    refsD++; int r = 0;
    Node *ch[] = { n->a, n->b, n->c, n->expr, n->ms, n->relChild, n->relParent, n->saveAs, n->toExpr, n->forExpr, n->easeExpr, n->lnode };
    for (unsigned i = 0; i < sizeof ch / sizeof *ch && !r; i++) if (ch[i] && ch[i] != n && refs(ch[i], v)) r = 1;
    if (!r) r = refsL(&n->args, v) || refsL(&n->body, v) || refsL(&n->then, v) || refsL(&n->els, v);
    refsD--; return r;
}
/* goTo · label 이 있는 몸통은 실행기로 (줄 번호로 뛰는 것) */
static int hasGoto(NodeList *l);
static int goto1(Node *s) {
    if (s->k == N_CALL && s->target == M_JAW && s->name && (!strcmp(s->name, "goTo") || !strcmp(s->name, "label"))) return 1;
    return hasGoto(&s->body) || hasGoto(&s->then) || hasGoto(&s->els);
}
static int hasGoto(NodeList *l) { for (int i = 0; i < l->n; i++) if (goto1(l->v[i])) return 1; return 0; }
/* 올릴 수 있는 변수 후보: 이 몸통에서 선언한 숫자 var (+ 함수의 숫자 매개변수) */
static int candOk(Info *in, Module *m) {
    if (!in || in->hasDims || !numT(in->ty)) return 0;
    if (in->kind == VK_LOCAL) return 1;
    return in->kind == VK_RVAR && !m->isLib && !m->bound;   /* run{ } 바로 안의 var — 귀속 파일이면 다른 오브젝트가 obj.id.이름 으로 읽음 */
}
static void cands(G2 *g, NodeList *l, Module *m) {
    for (int i = 0; i < l->n; i++) {
        Node *s = l->v[i];
        if (s->k == N_VAR && !s->pub && !s->hasDims && candOk(s->info, m) && pidx(g, s->info) < 0) { g->pv = jb_realloc(g->pv, sizeof(Info *) * (g->npv + 1)); g->pv[g->npv++] = s->info; }
        cands(g, &s->body, m); cands(g, &s->then, m); cands(g, &s->els, m);
    }
}
static void body2(G2 *g, Bd *bd, int k) {
    Node *d = bd->def; int di = d ? ndref(g, d) : 0;
    bput(g->b, "static int jbc_b%d(void *e0) {   /* %s:%d %s */\n    int r = 0, dirty = 1;\n", k, d ? d->file : bd->m->file, d ? d->line : (bd->l->n ? bd->l->v[0]->line : 0), d ? d->name : "run");
    if (g->npv) {
        for (int i = 0; i < g->npv; i++) bput(g->b, "    %s v%d = 0;\n", isI(g, i) ? "int32_t" : "double", i);
        bput(g->b, "    void "); for (int i = 0; i < g->npv; i++) bput(g->b, "%s*s%d = 0", i ? ", " : "", i); bput(g->b, ";\n");
        for (int i = 0; i < g->npv; i++) bput(g->b, "    (void)s%d;\n", i);
    }
    if (d) for (int p = 0; p < d->nparams; p++) { int v = pidx(g, d->params[p].info); if (v >= 0) bput(g->b, "    s%d = jbc_pslot(e0, %d, %d); v%d = jbc_ld(s%d);\n", v, di, p, v, v); }
    list2(g, bd->l, "e0", "Hret", 1, 1);
    bput(g->b, "    return 0;\n  Hret: return r;\n}\n");
}
/* 몸통 하나 → C (올릴 변수를 정한 뒤) */
static void genBody(Buf *out, int k) {
    Bd *bd = &BD[k]; G2 g = {0};
    cands(&g, bd->l, bd->m);
    if (bd->def) for (int p = 0; p < bd->def->nparams; p++) { Info *in = bd->def->params[p].info; if (candOk(in, bd->m) && pidx(&g, in) < 0) { g.pv = jb_realloc(g.pv, sizeof(Info *) * (g.npv + 1)); g.pv[g.npv++] = in; } }
    g.sp = jb_calloc(g.npv + 1);
    for (int changed = 1; changed && g.npv; ) {   /* 넘기는 마디가 건드리는 변수 = sp — 더 바뀌지 않을 때까지 (sp 가 되면 그 var 도 넘기므로) */
        changed = 0; Buf t = {0}; g.b = &t; g.dry = 1; g.ndl = 0; g.lab = 0;
        body2(&g, bd, k); free(t.b);
        for (int i = 0; i < g.npv; i++) if (!g.sp[i]) {
            int hit = 0; for (int q = 0; q < g.ndl && !hit; q++) hit = refs(g.dl[q], g.pv[i]);
            if (hit) { g.sp[i] = 1; changed = 1; }
        }
    }
    g.b = out; g.dry = 0; g.lab = 0;
    body2(&g, bd, k);
    free(g.pv); free(g.dl); free(g.sp);
}
static void collectBodies(void) {
    BD = NULL; NBD = 0;
    #define ADDB(L_, M_, D_) do { NodeList *l_ = (L_); int dup_ = 0; for (int z = 0; z < NBD; z++) if (BD[z].l == l_) dup_ = 1; \
        if (!dup_ && l_->n && !hasGoto(l_)) { BD = jb_realloc(BD, sizeof(Bd) * (NBD + 1)); BD[NBD].l = l_; BD[NBD].m = (M_); BD[NBD].def = (D_); BD[NBD].ok = 1; NBD++; } } while (0)
    for (int k = 0; k < NFN; k++) if (!FN[k].ok) ADDB(&FN[k].def->body, FN[k].m, FN[k].def);
    Module **ms[2] = {P.libs, P.tasks}; int ns[2] = {P.nlibs, P.ntasks};
    for (int gi = 0; gi < 2; gi++) for (int i = 0; i < ns[gi]; i++) {
        Module *m = ms[gi][i];
        for (int q = 0; q < m->ast.n; q++) if (m->ast.v[q]->k == N_RUN) ADDB(&m->ast.v[q]->body, m, NULL);
    }
    #undef ADDB
}

static const char *HEAD =
    "/* 자동으로 만든 파일 — jawbreaker --cgen (runtime/src/cgen.c) · 고치지 마세요 */\n"
    "#include <math.h>\n#include <stdint.h>\n#pragma GCC diagnostic ignored \"-Wunused-label\"\n#pragma GCC diagnostic ignored \"-Wunused-function\"\n"
    "typedef double (*JbcFn)(const double *a);\n"
    "typedef struct { const char *mod, *fn; JbcFn f; } JbcEnt;\n"
    "extern __thread int *JBC_DN;\n"
    "void jbc_slice(void); void jbc_slice_now(void); void jbc_fail(const char *file, int line, const char *msg);\n"
    "static __thread unsigned jbc_ops;   /* 반복 수 — 128 번마다 8초 감시 · 차례 넘김 (실행기의 slice 와 같은 간격) */\n"
    "#define JBC_SL() do { if (!(++jbc_ops & 127u)) jbc_slice_now(); } while (0)\n"
    "#define JBC_SLD() do { if (!(++jbc_ops & 127u)) { jbc_slice_now(); dirty = 1; } } while (0)\n"
    "double jbc_math(const char *name, int n, double x0, double x1, int isInt, const char *file, int line);\n"
    "int jbc_gate(void *env); int jbc_sig(int r); int jbc_exec(int i, void *env); double jbc_evn(int i, void *env); int jbc_jump(int i);\n"
    "void *jbc_take(void *env); void jbc_give(void *env); double jbc_perf(void); void *jbc_pslot(void *env, int i, int p); void *jbc_slot(int i, void *env);\n"
    "double jbc_ld(void *s); void jbc_st(void *s, double x);\n"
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
    "static inline double jbc_mod(double x, double y, const char *f, int l) {\n"
    "    if (y == 0) jbc_fail(f, l, \"0으로 나눈 나머지는 구할 수 없습니다\");\n"
    "    if (x >= -9e15 && x <= 9e15 && y >= -9e15 && y <= 9e15) { long long a = (long long)x, b = (long long)y;   /* 정수끼리는 fmod 와 같은 값 (0 의 부호까지) 을 정수 나머지로 */\n"
    "        if ((double)a == x && (double)b == y) { long long q = a % b; return q ? (double)q : (x < 0 ? -0.0 : 0.0); } }\n"
    "    return fmod(x, y);\n"
    "}\n"
    "static inline int32_t jbc_iadd(int32_t x, int32_t y) { return (int32_t)((uint32_t)x + (uint32_t)y); }   /* = i32(x + y) (int 끼리) */\n"
    "static inline int32_t jbc_isub(int32_t x, int32_t y) { return (int32_t)((uint32_t)x - (uint32_t)y); }\n"
    "static inline int32_t jbc_imul(int32_t x, int32_t y) { return (int32_t)((uint32_t)x * (uint32_t)y); }\n"
    "static inline int32_t jbc_ineg(int32_t x) { return (int32_t)(0u - (uint32_t)x); }\n"
    "static inline int32_t jbc_idiv(int32_t x, int32_t y, const char *f, int l) { if (y == 0) jbc_fail(f, l, \"0으로 나눌 수 없습니다\"); return (int32_t)(uint32_t)((int64_t)x / y); }   /* = i32(trunc(x / y)) — 32비트 몫은 double 로도 정확 */\n"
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
        Node *d = FN[k].def; bput(&b, "static %s jbc_g%d(", d->retTy == TY_INT ? "int32_t" : "double", k);
        for (int i = 0; i < d->nparams; i++) bput(&b, "%s, ", d->params[i].ty == TY_INT ? "int32_t" : "double"); bput(&b, "int);\n");
    }
    for (int k = 0; k < NFN; k++) if (FN[k].ok) { genFn(&b, k); n++; }
    for (int k = 0; k < NFN; k++) if (FN[k].ok) {
        Node *d = FN[k].def; bput(&b, "static double jbc_w%d(const double *a) { (void)a; return (double)jbc_g%d(", k, k);   /* 실행기 (callValue) 에서: 인자는 이미 매개변수 형식으로 바뀜 (dcoD) · 깊이는 dc->n */
        for (int i = 0; i < d->nparams; i++) bput(&b, d->params[i].ty == TY_INT ? "(int32_t)a[%d], " : "a[%d], ", i); bput(&b, "*JBC_DN); }\n");
    }
    bput(&b, "const int JBC_N = %d;\nconst JbcEnt JBC_TAB[%d] = {\n", n, n ? n : 1);
    for (int k = 0; k < NFN; k++) if (FN[k].ok) { bput(&b, "    { "); bstr(&b, FN[k].m->name); bput(&b, ", "); bstr(&b, FN[k].def->name); bput(&b, ", jbc_w%d },\n", k); }
    bput(&b, "};\n");
    /* 2단계: run{ } · 함수 몸통 */
    free(ND); ND = NULL; NND = 0;
    collectBodies();
    for (int k = 0; k < NBD; k++) genBody(&b, k);
    bput(&b, "const int JBC_NB = %d;\nint jbc_body(int k, void *e) {\n    switch (k) {\n", NBD);
    for (int k = 0; k < NBD; k++) bput(&b, "    case %d: return jbc_b%d(e);\n", k, k);
    bput(&b, "    }\n    return 0;\n}\n");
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
    printf("컴파일: run{ } · 함수 몸통 %d 개를 C 로\n", NBD);
    for (int k = 0; k < NFN; k++) if (!FN[k].ok && getenv("JDH_CGEN_WHY")) printf("  실행기로: %s:%d %s\n", FN[k].def->file, FN[k].def->line, FN[k].def->name);
    free(t); return 0;
}
/* 시작할 때 — 컴파일된 코드가 지금 코드와 같으면 이어 붙임 */
void cgen_link(void) {
    const char *why = getenv("JDH_CGEN_WHY"); int say = why && *why && *why != '0';   /* 이어 붙였는지 알림 (시험 · 다른 OS 용으로 만든 것 확인) */
    if (JBC_N <= 0 && JBC_NB <= 0) { if (say) fprintf(stderr, "컴파일: 컴파일된 코드 없음 (실행기가 해석)\n"); return; }
    const char *ip = getenv("JDH_INTERP"); if (ip && *ip && *ip != '0') { if (say) fprintf(stderr, "컴파일: JDH_INTERP — 실행기가 해석\n"); return; }
    char *t = genAll(NULL); char h[17]; hashOf(t, h); free(t);
    if (strcmp(h, JBC_HASH)) { if (say) fprintf(stderr, "컴파일: 코드가 달라 쓰지 않음 (실행기가 해석)\n"); return; }   /* 코드가 바뀜 → 전부 실행기 */
    if (say) fprintf(stderr, "컴파일: 이어 붙임 (값 함수 %d · 몸통 %d%s)\n", JBC_N, RT_OPT.debug ? 0 : JBC_NB, RT_OPT.debug ? " · --debug 라 몸통은 실행기" : "");
    for (int i = 0; i < JBC_N; i++)
        for (int k = 0; k < NFN; k++)
            if (FN[k].ok && !strcmp(FN[k].m->name, JBC_TAB[i].mod) && !strcmp(FN[k].def->name, JBC_TAB[i].fn)) FN[k].def->cfn = (void *)JBC_TAB[i].f;
    if (RT_OPT.debug || JBC_NB != NBD) return;   /* 디버거 (--debug) 는 문장마다 멈춰야 하므로 몸통은 실행기가 */
    for (int k = 0; k < NBD; k++) BD[k].l->cb = k + 1;
}
