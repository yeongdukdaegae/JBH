/* JWST — JaW data Saving Type (0.11.1): 글을 담는 데 맞춘 저장 형식 · jaw.setJWST · addJWST · loadJWST · genJWST · readJWST · countJWST · hasJWST · textJWST
 *   typeSet{ word = w = wd; n <int); }     // 없어도 됨 — 같은 이름 (줄임말) · 값의 형식 (기본 string)
 *   data{ w:ramen/l:ja; w:I/w:ate/w:it; }  // ; 항목 · / 칸 · : 이름과 값 · 주석 //
 *   한 항목에 자료 여럿: 지금 자료에 이미 있는 이름이 다시 나오면 다음 자료 (문장 = 항목 · 어절 = 자료)
 *   <n) = 줄바꿈 · <;) </) <:) … = 그 글자 그대로 (안에 여러 글자도: <AC/DC)) · 글자 < 는 <<)
 *   %이름% = jaw 변수 (담을 때의 값) — 코드에 바로 쓴 글과 프로젝트 파일에서만
 *   빈칸과 엔터는 같음 · 값은 모두 글자로 담고 쓰임은 읽는 쪽이 정함 (적은 형식 → typeSet 의 형식 → 받는 변수의 형식) — 맞지 않으면 오류 · 규칙은 docs/design/JWST.md */
#include "rt.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *name, **al; int nal, ty, used; } JwF;   /* al = 줄임말 · ty 0 = 정하지 않음 (string) · used = 칸 수 */
typedef struct { int f; char *s; } JwV;
typedef struct { const char *id; JwF *f; int nf; JwV *v; int nv, cv, *d, nd, cd, *it, ni, ci; } Jw;   /* d[k] = 자료 k 의 첫 칸 · it[k] = 항목 k 의 첫 자료 */
static Jw **JW; static int NJW;

typedef struct { char *s; size_t n, cap; } JB_;
static void bp(JB_ *b, const char *t, size_t n) { if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2; b->s = jb_realloc(b->s, b->cap); } memcpy(b->s + b->n, t, n); b->n += n; b->s[b->n] = 0; }
static void bs(JB_ *b, const char *t) { bp(b, t, strlen(t)); }

typedef struct { const char *p; int line; Jw *w; Node *c; Env *env; int vars; char **vr; int nvr;   /* vars: 0 = 계산한 글 (변수 없음) · 1 = 바로 쓴 글 (\1번호\2 → vr) · 2 = 파일 (%이름% 으로 찾음) */
                 const char *src; JB_ b; int any, hasv; const char *tyw; } JwP;   /* b = 읽은 글 · any = 글이 있나 · hasv = 변수가 들어감 · tyw = typeSet 의 <형식) */

/* ---------- 형식 ---------- */
static const struct { const char *n; int ty; } TYS[] = {{"string", TY_STRING}, {"int", TY_INT}, {"float", TY_FLOAT}, {"double", TY_FLOAT}, {"bit", TY_BIT}, {"list", TY_LIST}, {"compound", TY_COMPOUND},
    {"matrix", TY_MATRIX}, {"comp", TY_COMP}, {"quatro", TY_QUATRO}, {"data", TY_DATA}};
int jwst_type(const char *s, int *dims) {   /* 형식 낱말 → TY_ (없으면 0) */
    int d[2] = {0, 0};
    if (!strncmp(s, "matrix[", 7)) { char e = 0; if (sscanf(s + 7, "%d , %d %c", &d[0], &d[1], &e) != 3 || e != ']' || d[0] < 0 || d[1] < 0) return 0; if (dims) { dims[0] = d[0]; dims[1] = d[1]; } return TY_MATRIX; }
    for (unsigned i = 0; i < sizeof TYS / sizeof *TYS; i++) if (!strcmp(TYS[i].n, s)) return TYS[i].ty;
    return 0;
}
static int numEnd(const char *s, double *x) {   /* 십진 실수 하나의 길이 (0 = 아님) — strtod 의 0x · inf · nan 은 받지 않음 */
    int i = 0, d = 0; if (s[i] == '+' || s[i] == '-') i++;
    while (s[i] >= '0' && s[i] <= '9') { i++; d++; }
    if (s[i] == '.') { i++; while (s[i] >= '0' && s[i] <= '9') { i++; d++; } }
    if (!d) return 0;
    if (s[i] == 'e' || s[i] == 'E') { int j = i + 1; if (s[j] == '+' || s[j] == '-') j++; if (s[j] >= '0' && s[j] <= '9') { while (s[j] >= '0' && s[j] <= '9') j++; i = j; } }
    char *t = jb_strndup(s, i); *x = strtod(t, NULL); free(t); return i;
}
/* 글 → 형식의 값 · 1 = 됨 · 0 = 맞지 않음 · -1 = int 범위 밖 */
static int toVal(const char *s, int ty, const int *dims, int inf, Value *out) {
    double x, y; int n;
    switch (ty) {
    case 0: case TY_STRING: *out = v_str(s); return 1;
    case TY_BIT: if (!strcmp(s, "0") || !strcmp(s, "false")) { *out = v_num(0); return 1; } if (!strcmp(s, "1") || !strcmp(s, "true")) { *out = v_num(1); return 1; } return 0;
    case TY_INT: {
        const char *q = s; if (*q == '+' || *q == '-') q++; if (!*q) return 0; for (const char *z = q; *z; z++) if (*z < '0' || *z > '9') return 0;
        if (inf) { int ok; *out = v_bigs(*s == '+' ? s + 1 : s, &ok); return ok; }
        x = strtod(s, NULL); if (x < -2147483648.0 || x > 2147483647.0) return -1; *out = v_num(x == 0 ? 0 : x); return 1; }
    case TY_FLOAT: n = numEnd(s, &x); if (!n || s[n] || !isfinite(x)) return 0; *out = v_num(x); return 1;
    case TY_QUATRO: { n = numEnd(s, &x); if (!n || s[n]) return 0; int ok; Q256 q = q_parse(s, &ok); if (!ok) return 0; *out = v_qd(q); return 1; }
    case TY_COMP: {   /* 3 · 3+4i · -2i · i */
        x = y = 0; const char *q = s; n = numEnd(q, &x);
        if (n && !q[n]) { *out = v_cpx(x, 0); return 1; }
        if (n && q[n] == 'i' && !q[n + 1]) { *out = v_cpx(0, x); return 1; }
        q += n; if (*q != '+' && *q != '-' && (n || *q != 'i')) return 0;
        n = numEnd(q, &y); if (!n) { y = *q == '-' ? -1 : 1; if (*q != 'i') q++; } else q += n;
        if (strcmp(q, "i")) return 0; *out = v_cpx(x, y); return 1; }
    case TY_DATA: {
        size_t L = strlen(s); if (L % 2 || strspn(s, "0123456789abcdefABCDEF") != L) return 0;
        unsigned char *b = jb_alloc(L / 2 + 1); for (size_t i = 0; i < L; i += 2) { unsigned v; sscanf(s + i, "%2x", &v); b[i / 2] = (unsigned char)v; } *out = v_data_own(b, L / 2); return 1; }
    case TY_LIST: case TY_COMPOUND: { Value d = v_data((const unsigned char *)s, strlen(s)); int ok = from_data(d, ty, NULL, out); v_free(&d); if (ok && ty == TY_COMPOUND) out->u.l->comp = 1; return ok; }
    case TY_MATRIX: {   /* 크기는 글에서 — 정해진 쪽은 맞아야 함 */
        Value d = v_data((const unsigned char *)s, strlen(s)), l; int k[2], ok = from_data(d, TY_COMPOUND, NULL, &l);
        if (ok) { List *L = l.u.l; int one = L->n && L->items[0].k == V_NUM; k[0] = one ? 1 : L->n; k[1] = one ? L->n : L->n && L->items[0].k == V_LIST ? L->items[0].u.l->n : 0; v_free(&l);
            ok = !(dims && ((dims[0] && dims[0] != k[0]) || (dims[1] && dims[1] != k[1]))) && from_data(d, TY_MATRIX, k, out); }
        v_free(&d); return ok; }
    }
    return 0;
}
static char *numTxt(double x) { return json_of(v_num(x)); }
/* 값 → 글 (NULL = 담을 수 없음) */
static char *toTxt(Value v) {
    switch (v.k) {
    case V_STR: return jb_strdup(v.u.s);
    case V_NUM: return isfinite(v.u.n) ? numTxt(v.u.n) : NULL;
    case V_BIG: return big_str(v.u.bg);
    case V_QD: { Q256 q = *(Q256 *)v.u.qd; return q.c >= 2 ? NULL : q_fmt(q, 73); }
    case V_CPX: { if (!isfinite(v.u.cx[0]) || !isfinite(v.u.cx[1])) return NULL; char *a = numTxt(v.u.cx[0]), *b = numTxt(v.u.cx[1]), *r = jb_fmt("%s%s%si", a, *b == '-' ? "" : "+", b); free(a); free(b); return r; }
    case V_DATA: return data_hex_all(v);
    case V_MAT: case V_LIST: return json_of(v);
    }
    return NULL;
}

/* ---------- 읽기 ---------- */
#define JE(P, ...) do { char *m_ = jb_fmt(__VA_ARGS__); RT((P)->c, "JWST%s%s%s %d번째 줄: %s", (P)->src ? " '" : "", (P)->src ? (P)->src : "", (P)->src ? "'" : "", (P)->line, m_); } while (0)
static int isId(unsigned char c, int first) { return c == '_' || c >= 0x80 || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (!first && c >= '0' && c <= '9'); }
int jwst_pct(const char *p) {   /* p = '%' 자리 → %이름% 이면 이름의 길이 (아니면 0 = 보통 글자) */
    int n = 0; if (!isId((unsigned char)p[1], 1)) return 0; while (isId((unsigned char)p[1 + n], 0)) n++; return p[1 + n] == '%' ? n : 0;
}
static int isWs(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static void varIn(JwP *P, int n) {   /* 변수 자리 (n = %이름% 의 이름 길이 · 0 = \1번호\2) */
    if (!n) { int k = atoi(P->p + 1); if (k < 0 || k >= P->nvr) JE(P, "쓸 수 없는 글자입니다"); bs(&P->b, P->vr[k]); while (*P->p && *P->p != 2) P->p++; if (*P->p) P->p++; }
    else {
        const char *nm = jb_strndup(P->p + 1, n);
        if (!P->vars) JE(P, "%%%s%% — 변수는 코드에 바로 쓴 글이나 프로젝트의 파일에서만 넣을 수 있습니다 (글자라면 <%%)%s%% 로 씁니다)", nm, nm);
        const char *in = jb_in(nm); Slot *s = env_get(P->env, in); if (!s) s = env_get(PUB, in);
        if (!s) JE(P, "변수 '%s' 이(가) 없습니다 (글자라면 <%%)%s%% 로 씁니다)", nm, nm);
        char *t = isRec(s->ty) || isFn(s->ty) ? NULL : toTxt(s->v);
        if (!t) JE(P, "변수 '%s' 의 값은 JWST 에 담을 수 없습니다 (%s)", nm, ty_name(s->ty));
        bs(&P->b, t); free(t); P->p += n + 2;
    }
    P->hasv = P->any = 1;
}
/* 다음 멈춤 글자까지 (/ : ; } · typeSet 에서는 = 도) — 앞뒤 빈칸은 버림 · 줄바꿈이 든 빈칸은 빈칸 하나 */
static int scan(JwP *P, int set) {
    P->b.n = 0; bp(&P->b, "", 0); P->any = P->hasv = 0; P->tyw = NULL;
    const char *ws = NULL; size_t wn = 0; int nl = 0;
    for (;;) {
        char c = *P->p;
        if (!c) return 0;
        if (c == '/' && P->p[1] == '/') { while (*P->p && *P->p != '\n') P->p++; nl = 1; ws = P->p; wn = 0; continue; }
        if (isWs(c)) { if (!ws) ws = P->p, wn = 0; wn++; if (c == '\n') { nl = 1; P->line++; } P->p++; continue; }
        if (c == '/' || c == ':' || c == ';' || c == '}' || (set && c == '=')) { P->p++; return c; }
        if (c == '{') JE(P, "'{' 가 여기 올 수 없습니다 (글자라면 <{) 로 씁니다)");
        if (set && c == '<') ws = NULL;
        else if (set && P->tyw) JE(P, "<%s) 뒤에 글자가 있습니다 — 형식은 이름 바로 뒤에 적습니다 (예: count = c <int);)", P->tyw);
        if (ws) { if (P->any) { if (nl) bs(&P->b, " "); else bp(&P->b, ws, wn); } ws = NULL; nl = 0; }
        if (c == '<') {
            const char *e = P->p + 1; while (*e && *e != ')' && *e != '\n') e++;
            size_t L = e - P->p - 1; if (*e != ')') JE(P, "'<' 를 닫는 ')' 가 없습니다 (글자 < 는 <<) 로 씁니다)");
            if (set) { if (P->tyw) JE(P, "typeSet 의 형식은 하나만 적습니다"); P->tyw = jb_strndup(P->p + 1, L); P->p = e + 1; continue; }
            if (L == 1 && P->p[1] == 'n') bs(&P->b, "\n");
            else {
                int ok = 0, sp = L > 0; for (size_t i = 0; i < L; i++) { if (strchr("/:;{}<%=", P->p[1 + i])) ok = 1; if (!isWs(P->p[1 + i])) sp = 0; }
                if (!ok && !sp) JE(P, "<%.*s) — < ) 안에는 n (줄바꿈) 이나 / : ; { } < %% 가 든 글을 씁니다 (글자 < 는 <<) 로)", (int)(L > 40 ? 40 : L), P->p + 1);
                bp(&P->b, P->p + 1, L);
            }
            P->p = e + 1; P->any = 1; continue;
        }
        if (c == 1 && P->vars == 1) { if (set) JE(P, "typeSet 에는 변수를 쓸 수 없습니다"); varIn(P, 0); continue; }
        if (c == '%' && !set && P->vars != 1) { int n = jwst_pct(P->p); if (n) { varIn(P, n); continue; } }
        bp(&P->b, P->p, 1); P->p++; P->any = 1;
    }
}
static int fieldOf(Jw *w, const char *n) { for (int i = 0; i < w->nf; i++) { if (w->f[i].name == n) return i; for (int k = 0; k < w->f[i].nal; k++) if (w->f[i].al[k] == n) return i; } return -1; }
static int newField(Jw *w, const char *n) { w->f = jb_realloc(w->f, sizeof(JwF) * (w->nf + 1)); memset(&w->f[w->nf], 0, sizeof(JwF)); w->f[w->nf].name = n; return w->nf++; }
static int cut(char *s) { size_t n = strlen(s); int r = n > 60; if (r) { n = 60; while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--; s[n] = 0; } return r; }
static void chkCell(JwP *P, JwF *f, const char *s) {
    if (!f->ty || f->ty == TY_STRING) return;
    Value v; int r = toVal(s, f->ty, NULL, f->ty == TY_INT, &v); if (r > 0) { v_free(&v); return; }
    char *t = jb_strdup(s); int c = cut(t); JE(P, "'%s' 은(는) %s 로 고정한 칸인데 값이 \"%s%s\" 입니다", f->name, ty_name(f->ty), t, c ? "…" : "");
}
static void typeSet(JwP *P) {
    int l0 = P->line;
    for (;;) {
        const char *nm[32]; int n = 0, st; const char *ty = NULL;
        for (;;) {
            st = scan(P, 1); if (P->tyw) { if (ty) JE(P, "typeSet 의 형식은 하나만 적습니다"); ty = P->tyw; }
            if (st == '/' || st == ':') JE(P, "typeSet 은 '이름 = 줄임말 = 줄임말 <형식);' 꼴입니다 ('%c' 는 쓸 수 없음)", st);
            if (P->any) { if (n == 32) JE(P, "한 이름의 줄임말은 31개까지입니다"); nm[n++] = jb_in(P->b.s); } else if (st == '=' || n) JE(P, "typeSet 에 빈 이름이 있습니다");
            if (st != '=') break;
        }
        if (!st) JE(P, "typeSet{ 을(를) 닫는 } 가 없습니다 (%d번째 줄에서 엶)", l0);
        if (ty && !n) JE(P, "형식 <%s) 앞에 이름이 없습니다", ty);
        if (n) {
            int f = -1; for (int i = 0; i < n; i++) { int g = fieldOf(P->w, nm[i]); if (g >= 0) { if (f >= 0 && g != f) JE(P, "'%s' 은(는) 이미 다른 이름으로 쓰이고 있습니다", nm[i]); f = g; } }
            if (f < 0) f = newField(P->w, nm[0]);
            for (int i = 0; i < n; i++) if (fieldOf(P->w, nm[i]) < 0) { JwF *F = &P->w->f[f]; F->al = jb_realloc(F->al, sizeof(char *) * (F->nal + 1)); F->al[F->nal++] = nm[i]; }
            if (ty) {
                int t = jwst_type(ty, NULL); JwF *F = &P->w->f[f];
                if (!t) JE(P, "<%s) — 모르는 형식입니다 (string · int · float · bit · list · compound · matrix · comp · quatro · data)", ty);
                if (F->ty && F->ty != t) JE(P, "'%s' 은(는) 이미 %s 로 고정되어 있습니다", F->name, ty_name(F->ty));
                if (!F->ty && F->used) { F->ty = t; for (int i = 0; i < P->w->nv; i++) if (P->w->v[i].f == f) chkCell(P, F, P->w->v[i].s); }
                F->ty = t;
            }
        }
        if (st == '}') return;
    }
}
#define PUSH(a, n, cap) do { if ((n) == (cap)) { (cap) = (cap) ? (cap) * 2 : 16; (a) = jb_realloc((a), sizeof(*(a)) * (cap)); } } while (0)
static void cell(JwP *P, int f, int item) {
    Jw *w = P->w; int nd = item || !w->ni;
    if (nd) { PUSH(w->it, w->ni, w->ci); w->it[w->ni++] = w->nd; }
    else for (int i = w->d[w->nd - 1]; i < w->nv; i++) if (w->v[i].f == f) { nd = 1; break; }   /* 이름이 다시 나옴 → 다음 자료 */
    if (nd) { PUSH(w->d, w->nd, w->cd); w->d[w->nd++] = w->nv; }
    JwF *F = &w->f[f];
    chkCell(P, F, P->b.s); F->used++;
    PUSH(w->v, w->nv, w->cv); w->v[w->nv].f = f; w->v[w->nv++].s = jb_strndup(P->b.s, P->b.n);
}
static void items(JwP *P, int bare, int cont) {   /* bare = data{ } 없이 항목만 (addJWST) · cont = 마지막 항목에 이어 붙임 */
    int l0 = P->line, item = !cont, slash = cont;
    for (;;) {
        int st = scan(P, 0), end = bare ? !st : st == '}';
        if (!bare && !st) JE(P, "data{ 을(를) 닫는 } 가 없습니다 (%d번째 줄에서 엶)", l0);
        if (bare && st == '}') JE(P, "'}' 가 여기 올 수 없습니다 (글자라면 <}) 로 씁니다)");
        if (!P->any && (st == ';' || end)) { if (slash) JE(P, "'/' 뒤에 '이름:값' 이 없습니다"); if (end) return; item = 1; continue; }
        if (!P->any) JE(P, "이름이 비어 있습니다 ('이름:값' 꼴로 씁니다)");
        if (P->hasv) JE(P, "이름 자리에는 변수를 쓸 수 없습니다");
        if (st != ':') { char *t = jb_strdup(P->b.s); int c = cut(t); JE(P, "\"%s%s\" 뒤에 ':' 가 없습니다 — '이름:값' 꼴로 쓰고, 값 안의 / 와 ; 는 </) · <;) 로 씁니다", t, c ? "…" : ""); }
        const char *nm = jb_in(P->b.s); int f = fieldOf(P->w, nm); if (f < 0) f = newField(P->w, nm);
        st = scan(P, 0); end = bare ? !st : st == '}';
        if (st == ':') JE(P, "'%s' 의 값 안에 ':' 가 있습니다 — 글자는 <:) 로 씁니다", nm);
        if (!bare && !st) JE(P, "data{ 을(를) 닫는 } 가 없습니다 (%d번째 줄에서 엶)", l0);
        if (bare && st == '}') JE(P, "'}' 가 여기 올 수 없습니다 (글자라면 <}) 로 씁니다)");
        cell(P, f, item); item = st == ';'; slash = st == '/';
        if (end) return;
    }
}
static int isBlock(const char *p) { while (isWs(*p)) p++; const char *q = p; while (isId((unsigned char)*q, 0)) q++; const char *z = q; while (isWs(*z)) z++; return q > p && *z == '{'; }
static void doc(JwP *P) {   /* typeSet 을 모두 먼저 (data 뒤에 있어도 됨) → data */
    const char *p0 = P->p; int l0 = P->line;
    for (int pass = 0; pass < 2; pass++) {
        P->p = p0; P->line = l0;
        for (;;) {
            for (;;) { if (isWs(*P->p)) { if (*P->p == '\n') P->line++; P->p++; } else if (P->p[0] == '/' && P->p[1] == '/') while (*P->p && *P->p != '\n') P->p++; else break; }
            if (!*P->p) break;
            if (!isBlock(P->p)) JE(P, "data{ … } 나 typeSet{ … } 가 와야 합니다");
            const char *q = P->p; while (isId((unsigned char)*q, 0)) q++; size_t L = q - P->p; int set = L == 7 && !strncmp(P->p, "typeSet", 7);
            if (!set && !(L == 4 && !strncmp(P->p, "data", 4))) JE(P, "'%.*s{' — 묶음은 data 와 typeSet 뿐입니다", (int)(L > 40 ? 40 : L), P->p);
            while (*q != '{') if (*q++ == '\n') P->line++;
            P->p = q + 1;
            if (set == !pass) { if (set) typeSet(P); else items(P, 0, 0); continue; }
            int o = P->line;   /* 이번 차례가 아닌 묶음은 건너뜀 */
            for (;; P->p++) {
                char c = *P->p; if (!c) { P->line = o; JE(P, "%s{ 을(를) 닫는 } 가 없습니다", set ? "typeSet" : "data"); }
                if (c == '\n') P->line++; else if (c == '/' && P->p[1] == '/') { while (P->p[1] && P->p[1] != '\n') P->p++; }
                else if (c == '<') { const char *e = P->p; while (*e && *e != ')' && *e != '\n') e++; if (*e == ')') P->p = e; }
                else if (c == '}') { P->p++; break; }
            }
        }
    }
}

/* ---------- 쓰기 ---------- */
static void esc(JB_ *b, const char *s, int set) {
    size_t n = strlen(s);
    for (size_t i = 0; i < n; ) {
        char c = s[i];
        if (c == '\n') { bs(b, "<n)"); i++; }
        else if (c == '\r' || ((c == ' ' || c == '\t') && (i == 0 || i == n - 1))) { bs(b, "<"); bp(b, &c, 1); bs(b, ")"); i++; }
        else if (strchr("/:;{}<", c) || (set && c == '=')) { size_t k = i; while (k < n && strchr("/:;{}<", s[k])) k++; if (k == i) k++; bs(b, "<"); bp(b, s + i, k - i); bs(b, ")"); i = k; }
        else if (c == '%' && jwst_pct(s + i)) { bs(b, "<%)"); i++; }
        else { size_t k = i + 1; while (k < n && !strchr("/:;{}<%=\n\r \t", s[k])) k++; bp(b, s + i, k - i); i = k; }
    }
}
static const char *shortOf(JwF *f) { const char *r = f->name; for (int i = 0; i < f->nal; i++) if (strlen(f->al[i]) < strlen(r)) r = f->al[i]; return r; }
static char *write_(Jw *w) {
    JB_ b = {0}; int set = 0; bs(&b, "");
    for (int i = 0; i < w->nf; i++) { JwF *f = &w->f[i]; if (!f->nal && (!f->ty || f->ty == TY_STRING)) continue;
        if (!set++) bs(&b, "typeSet{"); esc(&b, f->name, 1); for (int k = 0; k < f->nal; k++) { bs(&b, "="); esc(&b, f->al[k], 1); }
        if (f->ty) { bs(&b, "<"); bs(&b, ty_name(f->ty)); bs(&b, ")"); } bs(&b, ";"); }
    if (set) bs(&b, "}\n");
    JB_ *nm = jb_calloc(sizeof(JB_) * (w->nf + 1)); for (int i = 0; i < w->nf; i++) { esc(&nm[i], shortOf(&w->f[i]), 0); bs(&nm[i], ":"); }
    bs(&b, "data{");
    for (int i = 0; i < w->ni; i++) {
        int v0 = w->d[w->it[i]], v1 = i + 1 < w->ni ? w->d[w->it[i + 1]] : w->nv; if (i) bs(&b, ";\n");
        for (int k = v0; k < v1; k++) { if (k > v0) bs(&b, "/"); bp(&b, nm[w->v[k].f].s, nm[w->v[k].f].n); esc(&b, w->v[k].s, 0); }
    }
    bs(&b, "}\n"); for (int i = 0; i < w->nf; i++) free(nm[i].s); free(nm); return b.s;
}

/* ---------- 담아 둔 것 · 자리 "id/항목/자료/이름" ---------- */
static Jw *find(const char *id) { for (int i = 0; i < NJW; i++) if (!strcmp(JW[i]->id, id)) return JW[i]; return NULL; }
static void drop(Jw *w) { for (int i = 0; i < w->nf; i++) free(w->f[i].al); for (int i = 0; i < w->nv; i++) free(w->v[i].s); free(w->f); free(w->v); free(w->d); free(w->it); memset(w, 0, sizeof *w); }
static Jw *slotFor(const char *id) { Jw *w = find(id); if (w) return w; w = jb_calloc(sizeof(Jw)); w->id = jb_strdup(id); JW = jb_realloc(JW, sizeof(Jw *) * (NJW + 1)); JW[NJW++] = w; return w; }
static char *idArg(Node *a, Env *env) { char *id = evs(a, env); if (!*id) RT(a, "JWST id 가 비어 있습니다"); if (strchr(id, '/')) RT(a, "JWST id 에는 / 를 쓸 수 없습니다 (받은 값: \"%s\" — / 는 readJWST 에서 항목을 가리킬 때 씀)", id); return id; }
typedef struct { Jw *w; int lv, item, dat, v0, v1, cell; char *miss; } At;   /* lv: 0 = 전체 · 1 = 항목 · 2 = 자료 · 3 = 칸 · miss = 없는 까닭 */
static At at(const char *path, Node *a) {
    At r = {0}; char *t = jb_strdup(path), *pt[8]; int n = 0; for (char *q = t; q && n < 8; ) { pt[n++] = q; q = strchr(q, '/'); if (q) *q++ = 0; }
    r.cell = -1; r.w = find(pt[0]); if (!r.w) { r.miss = jb_fmt("JWST '%s' 이(가) 없습니다 (먼저 jaw.loadJWST · setJWST · addJWST)", pt[0]); free(t); return r; }
    int idx[2] = {0, 0}, ni = 0; const char *name = NULL;
    for (int i = 1; i < n; i++) {
        int num = *pt[i] && strspn(pt[i], "0123456789") == strlen(pt[i]) && strlen(pt[i]) < 10;
        if (ni < 2 && num && !name && !(ni == 1 && i == n - 1 && fieldOf(r.w, jb_in(pt[i])) >= 0)) { idx[ni++] = atoi(pt[i]); if (!idx[ni - 1]) RT(a, "JWST 의 번호는 1 부터입니다 (받은 자리: \"%s\")", path); }
        else if (i == n - 1 && ni) name = pt[i];
        else RT(a, "JWST 의 자리는 \"id\" · \"id/항목\" · \"id/항목/자료\" · \"id/항목/이름\" · \"id/항목/자료/이름\" 입니다 (받은 자리: \"%s\")", path);
    }
    Jw *w = r.w; if (!ni) { r.v1 = w->nv; free(t); return r; }
    if (idx[0] > w->ni) { r.miss = jb_fmt("항목 %d 이(가) 없습니다 (모두 %d개)", idx[0], w->ni); free(t); return r; }
    int d0 = w->it[idx[0] - 1], d1 = idx[0] < w->ni ? w->it[idx[0]] : w->nd; r.lv = 1; r.item = idx[0] - 1;
    if (ni == 2) { if (idx[1] > d1 - d0) { r.miss = jb_fmt("항목 %d 에 자료 %d 이(가) 없습니다 (모두 %d개)", idx[0], idx[1], d1 - d0); free(t); return r; } d0 += idx[1] - 1; d1 = d0 + 1; r.lv = 2; }
    r.dat = d0; r.v0 = w->d[d0]; r.v1 = d1 < w->nd ? w->d[d1] : w->nv;
    if (name) {
        int f = fieldOf(w, jb_in(name)); if (f >= 0) for (int i = r.v0; i < r.v1 && r.cell < 0; i++) if (w->v[i].f == f) r.cell = i;
        if (r.cell < 0) { r.miss = jb_fmt("'%s' 칸이 없습니다 (\"%s\")", name, path); free(t); return r; } r.lv = 3;
    }
    free(t); return r;
}
static Value datum(Jw *w, int k) {   /* 자료 → [["이름", 값], …] */
    Value l = v_list(1); int e = k + 1 < w->nd ? w->d[k + 1] : w->nv;
    for (int i = w->d[k]; i < e; i++) { JwF *f = &w->f[w->v[i].f]; Value p = v_list(1), v; if (toVal(w->v[i].s, f->ty, NULL, f->ty == TY_INT, &v) <= 0) v = v_str(w->v[i].s);
        if (v.k == V_BIG) { double x = big_dbl(v.u.bg); if (fabs(x) <= 9007199254740992.0) { v_free(&v); v = v_num(x); } }
        list_push(p.u.l, v_str(f->name)); list_push(p.u.l, v); list_push(l.u.l, p); }
    return l;
}
static Value item(Jw *w, int k) { Value l = v_list(1); int e = k + 1 < w->ni ? w->it[k + 1] : w->nd; for (int i = w->it[k]; i < e; i++) list_push(l.u.l, datum(w, i)); return l; }

int jwst_stmt(Node *c, Env *env) {
    const char *n = c->name;
    if (!strcmp(n, "loadJWST") || !strcmp(n, "genJWST")) {
        char *raw = evs(c->args.v[0], env), *id = idArg(c->args.v[1], env), *path = path_resolve(raw, c->file); size_t L = path ? strlen(path) : 0;
        if (L < 6 || strcmp(path + L - 5, ".jwst")) RT(c->args.v[0], "%s 의 경로는 이름.jwst 형태여야 합니다 (폴더/이름.jwst 가능 · 받은 값: \"%s\")", n, raw);
        if (*n == 'g') {
            Jw *w = find(id); if (!w) RT(c->args.v[1], "JWST '%s' 이(가) 없습니다 (먼저 jaw.setJWST 나 jaw.addJWST)", id);
            char *t = write_(w); if (!rt_write_text(path, t)) RT(c->args.v[0], "'%s' 에는 쓸 수 없습니다", path);
            rt_sys("💾 %s ← JWST '%s'", path, id); free(t);
        } else {
            size_t bn; const unsigned char *b = rt_read_bytes(path, &bn); if (!b) RT(c->args.v[0], "프로젝트에 '%s' 파일이 없습니다", path);
            Value d = v_data(b, bn), s; if (!from_data(d, TY_STRING, NULL, &s)) RT(c->args.v[0], "'%s' 은(는) UTF-8 글이 아닙니다", path); v_free(&d);
            Jw nw = {0}; JwP P = {0}; P.p = s.u.s; if (!strncmp(P.p, "\xEF\xBB\xBF", 3)) P.p += 3; P.line = 1; P.w = &nw; P.c = c; P.env = env; P.vars = 2; P.src = path; doc(&P); free(P.b.s); v_free(&s);
            Jw *w = slotFor(id); const char *k = w->id; drop(w); *w = nw; w->id = k; rt_sys("📂 %s → JWST '%s'", path, id);
        }
        free(raw); free(id); free(path); return S_OK;
    }
    if (!strcmp(n, "setJWST") || !strcmp(n, "addJWST")) {   /* c->jw = 1 + 글에 쓴 %변수% 수 (값은 셋째부터 · parse.c) · 0 = 계산한 글 */
        char *id = idArg(c->args.v[0], env), *t = evs(c->args.v[1], env); JwP P = {0}; int nv = c->jw > 1 ? c->jw - 1 : 0;
        P.p = t; P.line = 1; P.c = c->args.v[1]; P.env = env; P.vars = c->jw > 0; P.vr = jb_calloc(sizeof(char *) * (nv + 1)); P.nvr = nv;
        for (int i = 0; i < nv; i++) { Node *a = c->args.v[2 + i]; Value v = ev(a, env); P.vr[i] = toTxt(v); if (!P.vr[i]) RT(a, "JWST 에 담을 수 없는 값입니다 (inf · nan)"); v_free(&v); }
        if (*n == 's') { Jw nw = {0}; P.w = &nw; doc(&P); Jw *w = slotFor(id); const char *k = w->id; drop(w); *w = nw; w->id = k; }
        else { P.w = slotFor(id); const char *q = t; while (isWs(*q)) q++;
            if (isBlock(q)) doc(&P); else if (q[0] == '/' && q[1] != '/') { P.p = q + 1; items(&P, 1, P.w->ni > 0); } else items(&P, 1, 0); }
        for (int i = 0; i < nv; i++) free(P.vr[i]); free(P.vr); free(P.b.s); free(id); free(t); return S_OK;
    }
    /* readJWST(자리[, 형식]) as 변수 */
    char *path = evs(c->args.v[0], env); At r = at(path, c->args.v[0]); if (r.miss) RT(c, "readJWST(\"%s\"): %s", path, r.miss);
    Slot *sl = slot_of(c->asInfo, c->asName, env, c); Value out; int dims[2] = {0, 0}, want = c->args.n > 1 ? jwst_type(c->args.v[1]->str, dims) : 0;
    if (r.lv < 3) {
        if (sl->ty != TY_COMPOUND || (want && want != TY_COMPOUND)) RT(c, "readJWST(\"%s\"): 칸 하나가 아니라 %s 입니다 — compound 변수로 받거나 \"%s/…/이름\" 처럼 칸까지 적습니다", path, r.lv == 2 ? "자료" : r.lv ? "항목" : "문서 전체", path);
        if (r.lv == 2) out = datum(r.w, r.dat); else if (r.lv) out = item(r.w, r.item); else { out = v_list(1); for (int i = 0; i < r.w->ni; i++) list_push(out.u.l, item(r.w, i)); }
    } else {
        JwF *f = &r.w->f[r.w->v[r.cell].f]; const char *s = r.w->v[r.cell].s; int ty = want ? want : f->ty ? f->ty : sl->ty;   /* 형식이 없는 칸 = 받는 변수가 정함 (같은 1 을 int · bit · string … 으로) */
        if (sl->ty != ty && !(sl->ty == TY_FLOAT && ty == TY_INT)) RT(c, "readJWST(\"%s\"): '%s' 은(는) %s 인데 변수 '%s' 은(는) %s 입니다 — 읽을 형식을 적으십시오 (예: jaw.readJWST(\"%s\", %s) as %s;)", path, f->name, ty_name(ty), c->asName, ty_name(sl->ty), path, ty_name(sl->ty), c->asName);
        if (ty == TY_MATRIX) for (int i = 0; i < 2; i++) if (!dims[i]) dims[i] = sl->dims[i];
        int ok = toVal(s, ty, dims, sl->inf, &out);
        if (ok <= 0) { char *t = jb_strdup(s); int k = cut(t); RT(c, ok ? "readJWST(\"%s\"): 값 \"%s%s\" 은(는) %s 의 범위를 넘습니다" : ty == TY_MATRIX && (dims[0] || dims[1]) ? "readJWST(\"%s\"): 값 \"%s%s\" 은(는) %s (정한 크기) 가 아닙니다" : "readJWST(\"%s\"): 값 \"%s%s\" 은(는) %s 이(가) 아닙니다", path, t, k ? "…" : "", ty_name(ty)); }
    }
    v_free(&sl->v); sl->v = out; free(path); return S_OK;
}
Value jwst_val(Node *e, Env *env) {   /* countJWST(자리) · hasJWST(자리) · textJWST(id) */
    char *path = evs(e->args.v[0], env); At r = at(path, e->args.v[0]); Value v;
    if (*e->name == 'h') { v = v_num(!r.miss); free(r.miss); }
    else if (r.miss) { RT(e, "%s(\"%s\"): %s", e->name, path, r.miss); return v_num(0); }
    else if (*e->name == 't') { if (r.lv) RT(e, "textJWST 에는 id 만 씁니다 (받은 값: \"%s\")", path); v = v_strown(write_(r.w)); }
    else { if (r.lv > 1) RT(e, "countJWST 는 \"id\" (항목 수) 나 \"id/항목\" (자료 수) 를 셉니다 (받은 값: \"%s\")", path); v = v_num(!r.lv ? r.w->ni : (r.item + 1 < r.w->ni ? r.w->it[r.item + 1] : r.w->nd) - r.w->it[r.item]); }
    free(path); return v;
}
