/* c1_expr.c — 식과 문장 → C
 * cgen.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include "../rt.h"
#include <stdarg.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

typedef double (*JbcFn)(const double *a);

typedef struct {
    const char *mod, *fn;
    JbcFn f;
} JbcEnt;

extern const char JBC_HASH[];
extern const int JBC_N;
extern const JbcEnt JBC_TAB[];
extern const int JBC_NB;
__thread int *JBC_DN; /* 지금 부르는 쪽의 함수 깊이 (dc->n) — 컴파일된 함수끼리 부를 때 씀 */

/* ---------- 컴파일된 코드가 부르는 실행기 쪽 ---------- */
void jbc_slice(void); /* run.c — slice() 와 같음 (8초 감시) */

void jbc_fail(const char *file, int line, const char *msg) { jb_fail(file, line, "%s", msg); }

/* run.c ev 의 isMath 와 같음 */
double jbc_math(const char *name, int n, double x0, double x1, int isInt, const char *file, int line) {
    double xs[2] = {x0, x1};
    double v = math_call(name, xs);
    if (!isfinite(v)) {
        char b[256] = "";
        for (int i = 0; i < n; i++) {
            char *s = fmt_float(xs[i]);
            if (i) strcat(b, ", ");
            strncat(b, s, 60);
            free(s);
        }
        jb_fail(file, line, "%s(%s) 은(는) 계산할 수 없습니다 (범위를 벗어난 값)", name, b);
    }
    if (!isInt) return v;
    if (v > -2147483649.0 && v < 2147483648.0) return (int32_t)v;
    double t = fmod(trunc(v), 4294967296.0);
    if (t < 0) t += 4294967296.0;
    return (int32_t)(uint32_t)t;
}

/* ---------- 글 버퍼 ---------- */
typedef struct {
    char *b;
    size_t n, cap;
} Buf;

static void bput(Buf *b, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (b->n + k + 1 > b->cap) {
        b->cap = (b->n + k + 1) * 2;
        b->b = jb_realloc(b->b, b->cap);
    }
    va_start(ap, fmt);
    vsnprintf(b->b + b->n, k + 1, fmt, ap);
    va_end(ap);
    b->n += k;
}

static void bstr(Buf *b, const char *s) { /* C 문자열 상수 */
    bput(b, "\"");
    for (const unsigned char *q = (const unsigned char *)(s ? s : ""); *q; q++) {
        if (*q == '"' || *q == '\\') bput(b, "\\%c", *q);
        else if (*q < 32 || *q >= 127) bput(b, "\\%03o", *q);
        else bput(b, "%c", *q);
    }
    bput(b, "\"");
}

/* ---------- 함수 모으기 ---------- */
typedef struct {
    Node *def;
    Module *m;
    int ok;
} Fn;

static Fn *FN;
static int NFN;

static int fnIdx(Node *d) {
    for (int i = 0; i < NFN; i++)
        if (FN[i].def == d) return i;
    return -1;
}

static void collect(void) {
    FN = NULL;
    NFN = 0;
    Module **ms[2] = {P.libs, P.tasks};
    int ns[2] = {P.nlibs, P.ntasks};
    for (int g = 0; g < 2; g++)
        for (int i = 0; i < ns[g]; i++) {
            Module *m = ms[g][i];
            for (int q = 0; q < m->nfuncs; q++) {
                Node *d = m->funcs[q];
                if (fnIdx(d) >= 0) continue; /* 물려받은 함수 — 한 번만 */
                FN = jb_realloc(FN, sizeof(Fn) * (NFN + 1));
                FN[NFN].def = d;
                FN[NFN].m = m;
                FN[NFN].ok = 1;
                NFN++;
            }
        }
}

/* ---------- 한 함수 만들기 ---------- */
/* (3단계) 숫자 상수 — printf 의 %a 는 C 라이브러리마다 모양이 달라 (mingw · wasi) 해시가 어긋날 수 있어 직접 씀: 정수
 * 가수 + 2 의 지수 (0x1fp+3) */
static void bnum(Buf *b, double x) {
    if (x == 0) {
        bput(b, signbit(x) ? "-0.0" : "0.0");
        return;
    }
    if (!isfinite(x)) {
        bput(b, isnan(x) ? "(0.0/0.0)" : x > 0 ? "(1.0/0.0)" : "(-1.0/0.0)");
        return;
    }
    int e;
    double m = frexp(fabs(x), &e);
    unsigned long long q = (unsigned long long)ldexp(m, 53);
    e -= 53;
    while (!(q & 1)) {
        q >>= 1;
        e++;
    }
    bput(b, "%s0x%llxp%+d", x < 0 ? "-" : "", q, e);
}

static inline int numT(int t) { return t == TY_INT || t == TY_FLOAT || t == TY_BIT; }

typedef struct {
    Node *n;
    int id;
} Lab;

typedef struct {
    Buf *b;
    int fail;
    Info **vi;
    int nv;
    Lab lab[256];
    int nlab;
    int labN, tmpN;
} G;

static int var(G *g, Info *in) {
    for (int i = 0; i < g->nv; i++)
        if (g->vi[i] == in) return i;
    return -1;
}

static int newVar(G *g, Info *in) {
    g->vi = jb_realloc(g->vi, sizeof(Info *) * (g->nv + 1));
    g->vi[g->nv] = in;
    return g->nv++;
}

/* 실패할 수 있는 식 (오류 · 깊이 · 감시) — 둘 다 그렇다면 왼쪽부터 계산하도록 임시 변수에 */
static int mayFail(Node *e) {
    if (!e) return 0;
    if (e->k == N_CALL) return 1;
    if (e->k == N_BIN && (e->op == '%' || (e->op == '/' && (e->ty == TY_INT || e->idv)))) return 1;
    return mayFail(e->a) || mayFail(e->b);
}

static void expr(G *g, Node *e);

static void coerce(G *g, int ty, Node *e) { /* dcoD 의 숫자 변환 */
    if (ty == TY_INT) {
        bput(g->b, "jbc_i32(");
        expr(g, e);
        bput(g->b, ")");
    } else if (ty == TY_BIT) {
        bput(g->b, "((");
        expr(g, e);
        bput(g->b, ") != 0)");
    } else expr(g, e);
}

static int chkInt(Node *e) { return e->chk == TY_INT && e->k == N_BIN && numT(e->ty); } /* 소수점 아래를 버림 */

static int numExpr(Node *e) { return e && numT(e->ty) && (!e->chk || chkInt(e)); }

static void bin(G *g, const char *fn, Node *e, int withPos) { /* fn(왼, 오[, 파일, 줄]) — 왼쪽부터 */
    if (mayFail(e->a) && mayFail(e->b)) {
        int t = g->tmpN++;
        bput(g->b, "({ double _x%d = ", t);
        expr(g, e->a);
        bput(g->b, "; double _y%d = ", t);
        expr(g, e->b);
        bput(g->b, "; %s(_x%d, _y%d", fn, t, t);
    } else {
        bput(g->b, "%s(", fn);
        expr(g, e->a);
        bput(g->b, ", ");
        expr(g, e->b);
    }
    if (withPos) {
        bput(g->b, ", ");
        bstr(g->b, e->file);
        bput(g->b, ", %d", e->line);
    }
    bput(g->b, mayFail(e->a) && mayFail(e->b) ? "); })" : ")");
}

static void expr(G *g, Node *e) {
    if (g->fail) return;
    if (chkInt(e)) {
        e->chk = 0;
        bput(g->b, "jbc_trunc(");
        expr(g, e);
        bput(g->b, ")");
        e->chk = TY_INT;
        return;
    }
    switch (e->k) {
        case N_NUM: bnum(g->b, e->num); return;
        case N_BOOL: bput(g->b, e->num ? "1.0" : "0.0"); return;
        case N_ID: {
            int v = e->chk ? -1 : var(g, e->info);
            if (v < 0) {
                g->fail = 1;
                return;
            }
            bput(g->b, "v%d", v);
            return;
        }
        case N_UN:
            if (!numExpr(e->a)) {
                g->fail = 1;
                return;
            }
            if (e->op == '!') {
                bput(g->b, "((");
                expr(g, e->a);
                bput(g->b, ") == 0 ? 1.0 : 0.0)");
                return;
            }
            if (e->op == '-') {
                bput(g->b, e->ty == TY_INT ? "jbc_i32(-(" : "(-(");
                expr(g, e->a);
                bput(g->b, "))");
                return;
            }
            g->fail = 1;
            return;
        case N_BIN: {
            if (e->ty == TY_ANY || !numExpr(e->a) || !numExpr(e->b)) {
                g->fail = 1;
                return;
            }
            int I = e->ty == TY_INT;
            switch (e->op) {
                case '&':
                    bput(g->b, "((");
                    expr(g, e->a);
                    bput(g->b, ") == 0 ? 0.0 : ((");
                    expr(g, e->b);
                    bput(g->b, ") != 0 ? 1.0 : 0.0))");
                    return;
                case '|':
                    bput(g->b, "((");
                    expr(g, e->a);
                    bput(g->b, ") != 0 ? 1.0 : ((");
                    expr(g, e->b);
                    bput(g->b, ") != 0 ? 1.0 : 0.0))");
                    return;
                case '+': bin(g, I ? "jbc_addi" : "jbc_add", e, 0); return;
                case '-': bin(g, I ? "jbc_subi" : "jbc_sub", e, 0); return;
                case '*': bin(g, I ? "jbc_muli" : "jbc_mul", e, 0); return;
                case '/':
                    if (I) bin(g, "jbc_divi", e, 1);
                    else if (e->idv) bin(g, "jbc_divz", e, 1);
                    else bin(g, "jbc_div", e, 0);
                    return;
                case '%': bin(g, "jbc_mod", e, 1); return;
                case '<': bin(g, "jbc_lt", e, 0); return;
                case '>': bin(g, "jbc_gt", e, 0); return;
                case 'l': bin(g, "jbc_le", e, 0); return;
                case 'g': bin(g, "jbc_ge", e, 0); return;
                case 'e': bin(g, "jbc_eq", e, 0); return;
                case 'n': bin(g, "jbc_ne", e, 0); return;
            }
            g->fail = 1;
            return;
        }
        case N_CALL:
            if (e->isMath) {
                if (e->args.n > 2) {
                    g->fail = 1;
                    return;
                }
                for (int i = 0; i < e->args.n; i++)
                    if (!numExpr(e->args.v[i])) {
                        g->fail = 1;
                        return;
                    }
                int t = g->tmpN++;
                bput(g->b, "({ ");
                for (int i = 0; i < e->args.n; i++) {
                    bput(g->b, "double _m%d_%d = ", t, i);
                    expr(g, e->args.v[i]);
                    bput(g->b, "; ");
                }
                bput(g->b, "jbc_math(");
                bstr(g->b, e->name);
                bput(g->b, ", %d", e->args.n);
                for (int i = 0; i < 2; i++) {
                    if (i < e->args.n) bput(g->b, ", _m%d_%d", t, i);
                    else bput(g->b, ", 0.0");
                }
                bput(g->b, ", %d, ", e->ty == TY_INT);
                bstr(g->b, e->file);
                bput(g->b, ", %d); })", e->line);
                return;
            }
            if (e->target == M_USER && e->tdef) {
                int k = fnIdx(e->tdef);
                Node *d = e->tdef;
                if (k < 0 || !FN[k].ok || e->args.n != d->nparams) {
                    g->fail = 1;
                    return;
                }
                for (int i = 0; i < e->args.n; i++)
                    if (!numExpr(e->args.v[i])) {
                        g->fail = 1;
                        return;
                    }
                int t = g->tmpN++;
                bput(g->b, "({ jbc_deep(");
                bstr(g->b, e->file);
                bput(g->b, ", %d); ", e->line);
                for (int i = 0; i < e->args.n; i++) {
                    bput(g->b, "double _a%d_%d = ", t, i);
                    expr(g, e->args.v[i]);
                    bput(g->b, "; ");
                }
                bput(g->b, "++*JBC_DN; double _r%d = jbc_f%d(", t, k);
                for (int i = 0; i < e->args.n; i++) bput(g->b, "%s_a%d_%d", i ? ", " : "", t, i);
                bput(g->b, "); --*JBC_DN; _r%d; })", t);
                return;
            }
            g->fail = 1;
            return;
    }
    g->fail = 1;
}

/* ---------- 문장 ---------- */
static int labOf(G *g, Node *n) {
    for (int i = g->nlab - 1; i >= 0; i--)
        if (g->lab[i].n == n) return g->lab[i].id;
    return -1;
}

static void stmts(G *g, NodeList *l, int ind);

static void pad(G *g, int ind) { bput(g->b, "%*s", ind * 4, ""); }

static void stmt(G *g, Node *s, int ind) {
    if (g->fail) return;
    switch (s->k) {
        case N_VAR: {
            if (s->pub || !numT(s->ty) || s->hasDims || !s->info || (s->expr && !numExpr(s->expr))) {
                g->fail = 1;
                return;
            }
            int v = var(g, s->info);
            if (v < 0) v = newVar(g, s->info);
            pad(g, ind);
            bput(g->b, "double v%d = ", v);
            if (s->expr) coerce(g, s->ty, s->expr);
            else bput(g->b, "0.0");
            bput(g->b, ";\n");
            return;
        }
        case N_ASSIGN: {
            int v = var(g, s->info);
            if (v < 0 || !numExpr(s->expr) || !numT(s->info->ty)) {
                g->fail = 1;
                return;
            }
            pad(g, ind);
            bput(g->b, "v%d = ", v);
            coerce(g, s->info->ty, s->expr);
            bput(g->b, ";\n");
            return;
        }
        case N_IF: {
            if (s->isTry) {
                g->fail = 1;
                return;
            }
            if (!numExpr(s->expr) || g->nlab >= 256) {
                g->fail = 1;
                return;
            }
            int L = g->labN++;
            g->lab[g->nlab].n = s;
            g->lab[g->nlab++].id = L;
            pad(g, ind);
            bput(g->b, "L%d_top: if ((", L);
            expr(g, s->expr);
            bput(g->b, ") != 0) {\n");
            stmts(g, &s->then, ind + 1);
            pad(g, ind);
            bput(g->b, "}");
            if (s->hasEls) {
                bput(g->b, " else {\n");
                if (s->elseIf) stmt(g, s->els.v[0], ind + 1);
                else stmts(g, &s->els, ind + 1);
                pad(g, ind);
                bput(g->b, "}");
            }
            bput(g->b, "\n");
            pad(g, ind);
            bput(g->b, "L%d_end: (void)0;\n", L);
            g->nlab--;
            return;
        }
        case N_LOOP: {
            if (s->ms || (s->expr && !numExpr(s->expr)) || (s->a && !numExpr(s->a)) || g->nlab >= 256) {
                g->fail = 1;
                return;
            }
            int L = g->labN++;
            g->lab[g->nlab].n = s;
            g->lab[g->nlab++].id = L;
            pad(g, ind);
            bput(g->b, "{\n");
            if (s->a) {
                pad(g, ind + 1);
                bput(g->b, "double c%d = floor(", L);
                expr(g, s->a);
                bput(g->b, "), k%d = 0;\n", L);
            }
            pad(g, ind + 1);
            bput(g->b, "for (;;) {\n");
            if (s->a) {
                pad(g, ind + 2);
                bput(g->b, "if (k%d++ >= c%d) break;\n", L, L);
            }
            if (s->expr) {
                pad(g, ind + 2);
                bput(g->b, "if ((");
                expr(g, s->expr);
                bput(g->b, ") == 0) break;\n");
            }
            pad(g, ind + 2);
            bput(g->b, "{\n");
            stmts(g, &s->body, ind + 3);
            pad(g, ind + 2);
            bput(g->b, "}\n");
            pad(g, ind + 2);
            bput(g->b, "L%d_cont: jbc_slice();\n", L);
            pad(g, ind + 1);
            bput(g->b, "}\n");
            pad(g, ind);
            bput(g->b, "}\n");
            pad(g, ind);
            bput(g->b, "L%d_end: (void)0;\n", L);
            g->nlab--;
            return;
        }
        case N_CALL:
            if (s->target == M_JAW && s->name && (!strcmp(s->name, "break") || !strcmp(s->name, "return"))) {
                if (s->ret) {
                    if (s->args.n != 1 || !numExpr(s->args.v[0]) || !numT(s->retTy)) {
                        g->fail = 1;
                        return;
                    }
                    pad(g, ind);
                    bput(g->b, "return ");
                    coerce(g, s->retTy, s->args.v[0]);
                    bput(g->b, ";\n");
                    return;
                }
                int L = labOf(g, s->jump);
                if (L < 0 || s->args.n) {
                    g->fail = 1;
                    return;
                }
                int isBreak = !strcmp(s->name, "break");
                pad(g, ind);
                if (isBreak) bput(g->b, "goto L%d_end;\n", L);
                else if (s->jump->k == N_LOOP) bput(g->b, "goto L%d_cont;\n", L);
                else bput(g->b, "{ jbc_slice(); goto L%d_top; }\n", L); /* if 의 return() = 그 if 를 다시 */
                return;
            }
            g->fail = 1;
            return;
    }
    g->fail = 1;
}

static void stmts(G *g, NodeList *l, int ind) {
    for (int i = 0; i < l->n && !g->fail; i++) stmt(g, l->v[i], ind);
}

/* 함수 하나 → C (안 되면 0) */
static int genFn(Buf *out, int k) {
    Node *d = FN[k].def;
    if (!numT(d->retTy) || d->nparams > 32) return 0;
    for (int i = 0; i < d->nparams; i++)
        if (!numT(d->params[i].ty) || !d->params[i].info) return 0;
    Buf b = {0};
    G g = {0};
    g.b = &b;
    bput(&b, "static double jbc_f%d(", k);
    for (int i = 0; i < d->nparams; i++) bput(&b, "%sdouble a%d", i ? ", " : "", i);
    bput(&b, d->nparams ? ") {   /* " : "void) {   /* ");
    bput(&b, "%s:%d %s */\n", d->file ? d->file : "", d->line, d->name);
    for (int i = 0; i < d->nparams; i++) {
        int v = newVar(&g, d->params[i].info);
        int ty = d->params[i].ty;
        bput(&b, "    double v%d = %s(a%d)%s;\n", v,
             ty == TY_INT   ? "jbc_i32"
             : ty == TY_BIT ? "("
                            : "",
             i, ty == TY_BIT ? " != 0)" : "");
    }
    stmts(&g, &d->body, 1);
    bput(&b, "    return 0.0;\n}\n");
    free(g.vi);
    if (g.fail) {
        free(b.b);
        return 0;
    }
    bput(out, "%s", b.b);
    free(b.b);
    return 1;
}

/* ================= 2단계: run{ } · 함수 몸통 =================
 *   몸통 하나 = C 함수 하나 (int jbc_bK(void *env) — seq(몸통, 0, env) 와 같은 신호를 돌려줌)
 *   if · loop · run · 숫자 var · 숫자 대입 은 C 로 · 나머지 문장 (명령 · 문자열 · 리스트 · 오브젝트 …) 은 실행기의
 *     exec 를 그 마디로 부름
 *   숫자 지역 변수는 C 변수로 올림 — 실행기로 넘기는 마디가 그 변수를 하나도 건드리지 않을 때만 (아니면 실행기의
 *     환경에 그대로)
 *   문장마다 실행기와 같은 문 (멈춤 · 일시 정지 · 귀속 오브젝트 차례) 과 신호 (C.sig) 확인 · break() · return() 은
 *     실행기의 C.jump 그대로 */
static Node **ND;
static int NND; /* 생성한 코드가 번호로 가리키는 마디 — --cgen 과 cgen_link 가 같은 차례로 만듦 */

Node *jbc_nd(int i) { return ND[i]; }

int jbc_exec(int i, void *env) { return exec(ND[i], env); }

double jbc_evn(int i, void *env) { return evn(ND[i], env); }

double jbc_okeep(int i, void *env, int k) {
    static struct {
        void *o;
        unsigned g;
    } *OK_;

    static int nOK;
    if (i >= nOK) {
        int n = i + 64;
        OK_ = realloc(OK_, sizeof *OK_ * (size_t)n);
        memset(OK_ + nOK, 0, sizeof *OK_ * (size_t)(n - nOK));
        nOK = n;
    }
    return gfx_okeep(ND[i]->a, env, k, &OK_[i].o, &OK_[i].g);
} /* obj.id.Xpos 직접 읽기 (JDH_NOCOKEEP=1 끔) */

int jbc_jump(int i) { return C.jump == ND[i]; }

int jbc_sig(int r) {
    if (r == S_OK && C.sig) {
        r = C.sig;
        C.sig = 0;
    }
    return r;
}

void *jbc_pslot(void *env, int i, int p) { return env_get(env, ND[i]->params[p].name); }

void *jbc_slot(int i, void *env) { return env_get(env, ND[i]->name); }

double jbc_ld(void *s) {
    Slot *q = s;
    return q->v.k == V_NUM ? q->v.u.n : 0;
}

/* (3단계) 숫자 변수 칸 — 숫자 형식 변수는 늘 숫자 */
double *jbc_gp(int i, void *env) {
    Node *n = ND[i];
    Slot *s = slot_of(n->info, n->name, env, n);
    if (s->v.k != V_NUM) {
        v_free(&s->v);
        s->v = v_num(0);
    }
    return &s->v.u.n;
}

void jbc_st(void *s, double x) {
    Slot *q = s;
    if (q->v.k == V_NUM) q->v.u.n = x;
}

typedef struct {
    NodeList *l;
    Module *m;
    Node *def;
    int ok;
} Bd;

static Bd *BD;
static int NBD;

typedef struct {
    Buf *b;
    int dry;
    Info **pv;
    int npv;
    char *sp;
    Node **dl;
    int ndl;
    int lab;
    Module *m;
    Info **gi;
    int ngi;
    int gto;
    char *dlf;
    Node **pn;
} G2;

/* (3단계) dlf[k] = 1: 그 넘김은 리스트 빠른 길이 실패했을 때만 (항목이 숫자가 아님 · 범위 밖) — 그 마디만 건드리는
 * 변수는 sp = 2 (평소엔 C 변수 · 넘길 때만 지금 환경에 칸을 만들어 씀) */
/* (3단계) gi = 파일 · public · (귀속 파일의) run 변수 가운데 숫자 — C 변수로 올리지 않고 칸을 가리키는 포인터 (gK) 로
 * 바로 읽고 씀 (값을 따로 들고 있지 않으므로 다른 run · 넘긴 마디와 늘 같음) */
static NodeList **NLS;
static int NNL; /* (3단계) goTo 가 찾을 문장 목록 — ND 처럼 번호로 */

NodeList *jbc_nl(int i) { return NLS[i]; }

/* sp[v] = 넘기는 마디가 건드리는 변수 — C 변수가 주인이고, 실행기 쪽 칸 (sv) 에 넘기기 전에 써 두고 돌아오면 다시 읽음 */

static int ndref(G2 *g, Node *n) {
    if (g->dry) return 0;
    ND = jb_realloc(ND, sizeof(Node *) * (NND + 1));
    ND[NND] = n;
    return NND++;
}

static int pidx(G2 *g, Info *in) {
    if (!in) return -1;
    for (int i = 0; i < g->npv; i++)
        if (g->pv[i] == in) return i;
    return -1;
}

static int candOk(Info *in, Module *m);

static int gvar(G2 *g, Node *e) { /* 포인터로 다룰 숫자 변수 (파일 · public · 귀속 run) — 아니면 -1 */
    Info *in = e ? e->info : NULL;
    if (!in || e->chk || !numT(in->ty) || in->hasDims || in->cap || in->capd || getenv("JDH_NOCGLOB")) return -1;
    if (!(in->kind == VK_GLOBAL || in->kind == VK_TVAR || in->kind == VK_PUBLIC ||
          (in->kind == VK_RVAR && !candOk(in, g->m))))
        return -1;
    for (int i = 0; i < g->ngi; i++)
        if (g->gi[i] == in) return i;
    g->gi = jb_realloc(g->gi, sizeof(Info *) * (g->ngi + 1));
    g->gi[g->ngi] = in;
    return g->ngi++;
}

static int nlref(G2 *g, NodeList *l) {
    if (g->dry) return 0;
    NLS = jb_realloc(NLS, sizeof(NodeList *) * (NNL + 1));
    NLS[NNL] = l;
    return NNL++;
}

static int DLF; /* 지금 넘기는 마디가 빠른 길의 예비인지 */

static void deleg(G2 *g, Node *n) {
    if (!g->dry) return;
    g->dl = jb_realloc(g->dl, sizeof(Node *) * (g->ndl + 1));
    g->dlf = jb_realloc(g->dlf, g->ndl + 1);
    g->dlf[g->ndl] = (char)DLF;
    g->dl[g->ndl++] = n;
}
