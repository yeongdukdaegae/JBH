/* ModelList — 코드를 읽기 전에 같은 파일의 함수 (func) 를 펼침
 *   func seg(string id, float x, …){ … }  →  run 안의 seg("I1", 0.72, …); 줄을 그 몸통으로 바꾸고
 *   인자 · var … = 값 을 줄마다 넣어 셈 (수 + - * / % · 괄호 · 글 + 글 / 수) → .명령( … ) 의 인자를 값으로 바꿈
 *   · 줄 맨 앞에서 부른 것만 (식 안의 함수 값 · 라이브러리 함수 · 메서드는 그대로) · if / loop 은 한 번만 (반복 ·
 *     조건은 따지지 않음)
 *   · 셀 수 없는 인자 (oje.displayX 같은 실행 중 값) 는 글 그대로 둠 · 함수 안에서 함수 = 16 겹까지
 *   Windows 와 상관없는 C (리눅스에서도 따로 빌드해 시험할 수 있음) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct {
    char *s;
    size_t n, cap;
} FxB;

static void fxPut(FxB *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) {
        size_t c = b->cap ? b->cap : 1024;
        while (c < b->n + n + 1) c *= 2;
        char *t = realloc(b->s, c);
        if (!t) return;
        b->s = t;
        b->cap = c;
    }
    memcpy(b->s + b->n, s, n);
    b->n += n;
    b->s[b->n] = 0;
}

static void fxPuts(FxB *b, const char *s) { fxPut(b, s, strlen(s)); }

typedef struct {
    int str;
    double num;
    char s[200];
} FxV;

typedef struct {
    char name[64];
    FxV v;
} FxVar;

typedef struct {
    FxVar *v;
    int n;
} FxEnv;

typedef struct {
    char name[64];
    char par[16][64];
    int np;
    char *body;
} FxFn;

static FxFn *FXF;
static int NFXF;

static const FxV *fxGet(const FxEnv *e, const char *n, size_t L) {
    for (int i = e->n - 1; i >= 0; i--)
        if (strlen(e->v[i].name) == L && !strncmp(e->v[i].name, n, L)) return &e->v[i].v;
    return NULL;
}

static void fxSet(FxEnv *e, const char *n, const FxV *v) {
    for (int i = e->n - 1; i >= 0; i--)
        if (!strcmp(e->v[i].name, n)) {
            e->v[i].v = *v;
            return;
        }
    FxVar *t = realloc(e->v, sizeof(FxVar) * (e->n + 1));
    if (!t) return;
    e->v = t;
    snprintf(e->v[e->n].name, 64, "%s", n);
    e->v[e->n].v = *v;
    e->n++;
}

static void fxNumStr(double d, char *o, size_t cap) {
    if (d == (long long)d && d > -1e15 && d < 1e15) snprintf(o, cap, "%lld", (long long)d);
    else snprintf(o, cap, "%.10g", d);
}

/* ---- 식 셈: 실패하면 0 ---- */
typedef struct {
    const char *p, *e;
    const FxEnv *env;
    int bad, used;
} FxP;

static void fxWs(FxP *P) {
    while (P->p < P->e && isspace((unsigned char)*P->p)) P->p++;
}

static FxV fxExpr(FxP *P);

static FxV fxAtom(FxP *P) {
    FxV v = {0};
    fxWs(P);
    if (P->p >= P->e) {
        P->bad = 1;
        return v;
    }
    char c = *P->p;
    if (c == '(') {
        P->p++;
        v = fxExpr(P);
        fxWs(P);
        if (P->p < P->e && *P->p == ')') P->p++;
        else P->bad = 1;
        return v;
    }
    if (c == '-') {
        P->p++;
        v = fxAtom(P);
        if (v.str) P->bad = 1;
        v.num = -v.num;
        P->used = 1;
        return v;
    }
    if (c == '"') {
        P->p++;
        int k = 0;
        while (P->p < P->e && *P->p != '"') {
            if (k < 199) v.s[k++] = *P->p;
            P->p++;
        }
        v.s[k] = 0;
        if (P->p < P->e) P->p++;
        else P->bad = 1;
        v.str = 1;
        return v;
    }
    if (isdigit((unsigned char)c) || c == '.') {
        char *q;
        v.num = strtod(P->p, &q);
        if (q == P->p) P->bad = 1;
        P->p = q;
        return v;
    }
    if (isalpha((unsigned char)c) || c == '_' || (unsigned char)c >= 0x80) {
        const char *s = P->p;
        while (P->p < P->e && (isalnum((unsigned char)*P->p) || *P->p == '_' || (unsigned char)*P->p >= 0x80)) P->p++;
        /* oje.displayX · 함수 값 · 목록 칸 = 실행 중에만 */
        if (P->p < P->e && (*P->p == '.' || *P->p == '(' || *P->p == '[')) {
            P->bad = 1;
            return v;
        }
        const FxV *g = fxGet(P->env, s, (size_t)(P->p - s));
        if (!g) {
            P->bad = 1;
            return v;
        }
        P->used = 1;
        return *g;
    }
    P->bad = 1;
    return v;
}

static FxV fxTerm(FxP *P) {
    FxV a = fxAtom(P);
    for (;;) {
        fxWs(P);
        if (P->bad || P->p >= P->e) return a;
        char op = *P->p;
        if (op != '*' && op != '/' && op != '%') return a;
        P->p++;
        FxV b = fxAtom(P);
        if (a.str || b.str) {
            P->bad = 1;
            return a;
        }
        P->used = 1;
        if (op == '*') a.num *= b.num;
        else if (b.num == 0) {
            P->bad = 1;
            return a;
        } else if (op == '/') a.num /= b.num;
        else a.num = a.num - b.num * (double)(long long)(a.num / b.num);
    }
}

static FxV fxExpr(FxP *P) {
    FxV a = fxTerm(P);
    for (;;) {
        fxWs(P);
        if (P->bad || P->p >= P->e) return a;
        char op = *P->p;
        if (op != '+' && op != '-') return a;
        P->p++;
        FxV b = fxTerm(P);
        if (P->bad) return a;
        P->used = 1;
        if (op == '+' && (a.str || b.str)) {
            char x[200], y[200];
            if (a.str) snprintf(x, 200, "%s", a.s);
            else fxNumStr(a.num, x, 200);
            if (b.str) snprintf(y, 200, "%s", b.s);
            else fxNumStr(b.num, y, 200);
            snprintf(a.s, 200, "%s%s", x, y);
            a.str = 1;
        } else if (a.str || b.str) {
            P->bad = 1;
            return a;
        } else a.num = op == '+' ? a.num + b.num : a.num - b.num;
    }
}

/* s..e 를 셈 → 성공하면 o 에 코드 모양으로 · used = 변수 · 셈을 썼는지 (안 썼으면 원래 글 그대로 둠) */
static int fxEval(const char *s, const char *e, const FxEnv *env, FxV *out, int *used) {
    FxP P = {s, e, env, 0, 0};
    FxV v = fxExpr(&P);
    fxWs(&P);
    if (P.bad || P.p != P.e) return 0;
    *out = v;
    if (used) *used = P.used;
    return 1;
}

static void fxRender(const FxV *v, FxB *b) {
    char t[220];
    if (v->str) {
        fxPuts(b, "\"");
        fxPuts(b, v->s);
        fxPuts(b, "\"");
    } else {
        fxNumStr(v->num, t, sizeof t);
        fxPuts(b, t);
    }
}

/* 인자 하나 (s..e) 를 바꿔 b 에 · [a, b, …] 이면 칸마다 */
static const char *fxArgEnd(const char *p, const char *e) { /* 이 깊이의 , 또는 ) ] 앞 */
    int d = 0, q = 0;
    for (; p < e; p++) {
        char c = *p;
        if (q) {
            if (c == '"') q = 0;
            continue;
        }
        if (c == '"') q = 1;
        else if (c == '(' || c == '[' || c == '{') d++;
        else if (c == ')' || c == ']' || c == '}') {
            if (!d) return p;
            d--;
        } else if (c == ',' && !d) return p;
    }
    return e;
}

static void fxArg(const char *s, const char *e, const FxEnv *env, FxB *b) {
    const char *a = s;
    while (a < e && isspace((unsigned char)*a)) a++;
    const char *z = e;
    while (z > a && isspace((unsigned char)z[-1])) z--;
    fxPut(b, s, (size_t)(a - s));
    if (a < z && *a == '[' && z[-1] == ']') {
        fxPuts(b, "[");
        const char *p = a + 1;
        for (;;) {
            const char *q = fxArgEnd(p, z - 1);
            fxArg(p, q, env, b);
            if (q >= z - 1 || *q != ',') break;
            fxPuts(b, ",");
            p = q + 1;
        }
        fxPuts(b, "]");
    } else {
        FxV v;
        int used = 0;
        if (a < z && fxEval(a, z, env, &v, &used) && used) fxRender(&v, b);
        else fxPut(b, a, (size_t)(z - a));
    }
    fxPut(b, z, (size_t)(e - z));
}

/* 줄 하나: .명령( … ) 마다 인자를 셈해 바꿈 */
static void fxLine(const char *s, const char *e, const FxEnv *env, FxB *b) {
    const char *p = s;
    int q = 0;
    while (p < e) {
        if (q) {
            if (*p == '"') q = 0;
            fxPut(b, p, 1);
            p++;
            continue;
        }
        if (*p == '"') {
            q = 1;
            fxPut(b, p, 1);
            p++;
            continue;
        }
        if (*p == '.' && p + 1 < e && (isalpha((unsigned char)p[1]) || p[1] == '_')) {
            const char *n = p + 1;
            while (n < e && (isalnum((unsigned char)*n) || *n == '_')) n++;
            if (n < e && *n == '(') {
                fxPut(b, p, (size_t)(n + 1 - p));
                const char *a = n + 1;
                for (;;) {
                    const char *z = fxArgEnd(a, e);
                    fxArg(a, z, env, b);
                    if (z >= e) {
                        p = e;
                        break;
                    }
                    fxPut(b, z, 1);
                    if (*z != ',') {
                        p = z + 1;
                        break;
                    }
                    a = z + 1;
                }
                continue;
            }
            fxPut(b, p, (size_t)(n - p));
            p = n;
            continue;
        }
        fxPut(b, p, 1);
        p++;
    }
}

static int fxIdent(const char *p, const char *e, char *o) {
    int k = 0;
    if (p >= e || !(isalpha((unsigned char)*p) || *p == '_')) return 0;
    while (p < e && (isalnum((unsigned char)*p) || *p == '_')) {
        if (k < 63) o[k++] = *p;
        p++;
    }
    o[k] = 0;
    return k;
}

static const char *fxSkipWs(const char *p, const char *e) {
    while (p < e && isspace((unsigned char)*p)) p++;
    return p;
}

static void fxRun(const char *src, FxEnv *env, FxB *out, int depth) {
    for (const char *ln = src; *ln;) {
        const char *nl = strchr(ln, '\n'), *e = nl ? nl : ln + strlen(ln);
        const char *p = fxSkipWs(ln, e);
        char id[64];
        /* var 형 call 이름 = 식; → 셈되면 기억 */
        if (!strncmp(p, "var ", 4)) {
            const char *c = strstr(p, " call ");
            if (c && c < e) {
                const char *n = fxSkipWs(c + 6, e);
                char nm[64];
                int L = fxIdent(n, e, nm);
                const char *eq = L ? fxSkipWs(n + L, e) : NULL;
                if (eq && eq < e && *eq == '=') {
                    const char *x = eq + 1, *z = e;
                    while (z > x && (isspace((unsigned char)z[-1]) || z[-1] == ';')) z--;
                    FxV v;
                    int used;
                    if (fxEval(x, z, env, &v, &used)) fxSet(env, nm, &v);
                }
            }
        }
        /* 이름(인자…); — 같은 파일의 함수면 몸통으로 */
        int L = fxIdent(p, e, id);
        const char *op = L ? fxSkipWs(p + L, e) : NULL;
        int done = 0;
        if (L && op < e && *op == '(' && depth < 16)
            for (int f = 0; f < NFXF; f++)
                if (!strcmp(FXF[f].name, id)) {
                    FxEnv loc = {0};
                    for (int i = 0; i < env->n; i++) fxSet(&loc, env->v[i].name, &env->v[i].v);
                    const char *a = op + 1;
                    for (int k = 0;; k++) {
                        const char *z = fxArgEnd(a, e);
                        const char *as = fxSkipWs(a, z), *ae = z;
                        while (ae > as && isspace((unsigned char)ae[-1])) ae--;
                        if (k < FXF[f].np && ae > as) {
                            FxV v;
                            int used;
                            if (fxEval(as, ae, env, &v, &used)) fxSet(&loc, FXF[f].par[k], &v);
                        }
                        if (z >= e || *z != ',') break;
                        a = z + 1;
                    }
                    fxRun(FXF[f].body, &loc, out, depth + 1);
                    free(loc.v);
                    fxPuts(out, "\n");
                    done = 1;
                    break;
                }
        if (!done) {
            fxLine(ln, e, env, out);
            fxPuts(out, "\n");
        }
        if (!nl) break;
        ln = nl + 1;
    }
}

/* src → 함수를 펼친 새 글 (free) · 함수가 없으면 NULL */
static char *fnExpand(const char *src) {
    for (int i = 0; i < NFXF; i++) free(FXF[i].body);
    free(FXF);
    FXF = NULL;
    NFXF = 0;
    size_t n = strlen(src);
    char *t = malloc(n + 1);
    if (!t) return NULL;
    memcpy(t, src, n + 1);
    /* // 주석 지움 */
    {
        int q = 0;
        for (char *p = t; *p; p++) {
            if (*p == '\n') q = 0;
            else if (q) {
                if (*p == '"') q = 0;
            } else if (*p == '"') q = 1;
            else if (p[0] == '/' && p[1] == '/') {
                while (*p && *p != '\n') *p++ = ' ';
                if (!*p) break;
            }
        }
    }
    for (char *p = t; (p = strstr(p, "func"));) {
        if ((p > t && (isalnum((unsigned char)p[-1]) || p[-1] == '_' || p[-1] == '.')) ||
            !isspace((unsigned char)p[4])) {
            p += 4;
            continue;
        }
        char *e = t + n, a[64], b[64];
        const char *q = fxSkipWs(p + 4, e);
        int L1 = fxIdent(q, e, a);
        if (!L1) {
            p += 4;
            continue;
        }
        const char *r = fxSkipWs(q + L1, e);
        const char *nm = a;
        int L2 = fxIdent(r, e, b);
        if (L2) {
            nm = b;
            r = fxSkipWs(r + L2, e);
        }
        if (r >= e || *r != '(') {
            p += 4;
            continue;
        }
        const char *pe = strchr(r, ')');
        if (!pe) break;
        const char *br = fxSkipWs(pe + 1, e);
        if (br >= e || *br != '{') {
            p += 4;
            continue;
        }
        int d = 0, qq = 0;
        const char *z = br;
        for (; z < e; z++) {
            if (qq) {
                if (*z == '"') qq = 0;
                continue;
            }
            if (*z == '"') qq = 1;
            else if (*z == '{') d++;
            else if (*z == '}' && !--d) break;
        }
        if (z >= e) break;
        FxFn *nf = realloc(FXF, sizeof(FxFn) * (NFXF + 1));
        if (!nf) break;
        FXF = nf;
        FxFn *F = &FXF[NFXF++];
        memset(F, 0, sizeof *F);
        snprintf(F->name, 64, "%s", nm);
        for (const char *s = r + 1; s < pe && F->np < 16;) {
            const char *c = s;
            while (c < pe && *c != ',') c++;
            const char *w = c;
            while (w > s && isspace((unsigned char)w[-1])) w--;
            const char *v = w;
            while (v > s && (isalnum((unsigned char)v[-1]) || v[-1] == '_')) v--;
            if (w > v) {
                snprintf(F->par[F->np], 64, "%.*s", (int)(w - v), v);
                F->np++;
            }
            s = c + 1;
        }
        size_t bl = (size_t)(z - br - 1);
        F->body = malloc(bl + 1);
        memcpy(F->body, br + 1, bl);
        F->body[bl] = 0;
        for (char *k = p; k <= (char *)z; k++)
            if (*k != '\n') *k = ' '; /* 정의는 지움 (줄 수는 그대로) */
        p = (char *)z + 1;
    }
    if (!NFXF) {
        free(t);
        return NULL;
    }
    FxB out = {0};
    FxEnv env = {0};
    fxRun(t, &env, &out, 0);
    free(env.v);
    free(t);
    return out.s;
}
