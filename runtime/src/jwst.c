/* JWST — JaW data Saving Type (0.11.1): 글을 담는 데 맞춘 저장 형식 · jaw.setJWST · addJWST · loadJWST · genJWST · readJWST · removeJWST · packJWST · countJWST · nextJWST · placeJWST · hasJWST · textJWST · openJWST · closeJWST
 *   typeSet{ word = w = wd; n <int); }     // 없어도 됨 — 같은 이름 (줄임말) · 값의 형식 (기본 string)
 *   data{ w:ramen/l:ja; w:I/w:ate/w:it; }  // ; 항목 · / 칸 · : 이름과 값 · 주석 //
 *   { } = 소켓 (칸과 소켓을 담음 · 겹침) · 번호는 1 부터이고 지워도 바뀌지 않음 (결번): 7{…} = 7 번 · 끝의 9/ = 9 번까지 썼음 · #이름{…} · 7#이름{…} = id → 바로 가기 "문서/#이름"
 *   id 는 칸이기도 함: w:a/id:x · {w:a; id:x;} (따로 적은 id = 그 소켓의 id) 도 읽고, 저장은 #x{w:a} 로
 *   한 항목에 자료 여럿: 지금 자료에 이미 있는 이름이 다시 나오면 다음 자료 (문장 = 항목 · 어절 = 자료)
 *   <n) = 줄바꿈 · <;) </) <:) … = 그 글자 그대로 (안에 여러 글자도: <AC/DC)) · 글자 < 는 <<)
 *   %이름% = jaw 변수 (담을 때의 값) — 코드에 바로 쓴 글과 프로젝트 파일에서만
 *   빈칸과 엔터는 같음 · 값은 모두 글자로 담고 쓰임은 읽는 쪽이 정함 (적은 형식 → typeSet 의 형식 → 받는 변수의 형식) — 맞지 않으면 오류 · 규칙은 docs/design/JWST.md · JWST-socket.md */
#include "rt.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ---------- 문서 = 소켓의 나무 ---------- */
typedef struct { const char *name, **al; int nal, ty, used; unsigned mark; } JwF;   /* al = 줄임말 · ty 0 = 정하지 않음 (string) · used = 쓴 적 있나 · mark = 같은 자료에 나온 이름 찾기 */
typedef struct { int f; unsigned s; int nx; } JwV;                         /* 칸: f 이름 (-1 = 지운 자리) · s 글 (w->a 속의 자리) · nx 다음 칸 */
typedef struct { int *ch; int num, last, par, nch, v0, v1; } JwN;          /* 소켓: num 번호 · last 지금까지 쓴 끝 번호 (결번 포함) · ch 안의 소켓 (번호 차례) · v0 v1 첫 · 끝 칸 */
typedef struct { int n, nx; } JwE;
typedef struct { const char *id; JwF *f; int nf, idf; JwN *n; int nn, cn, fn; JwV *v; int nv, cv, fv; char *a; size_t an, ac, dead; int *hb, hm; JwE *he; int hn, hc, hf, cnt; struct JwO *op; int ro; } Jw;
/* n[0] = 문서 · fn fv hf = 지운 자리의 사슬 · a = 칸의 글 (\0 으로 끝남) · dead = 버린 글자 수 · hb he = id 찾기 (처음 쓸 때 만듦) · idf = id 칸의 이름 번호 · op = openJWST 로 연 파일 (소켓은 비어 있고 항목마다 따로 읽음) · ro = 그렇게 읽은 항목 (고칠 수 없음) */
static Jw **JW; static int NJW;
#define JW_DEEP 64

typedef struct { char *s; size_t n, cap; } JB_;
static void bp(JB_ *b, const char *t, size_t n) { if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2; b->s = jb_realloc(b->s, b->cap); } memcpy(b->s + b->n, t, n); b->n += n; b->s[b->n] = 0; }
static void bs(JB_ *b, const char *t) { bp(b, t, strlen(t)); }

typedef struct { int f; unsigned s; int row; } JwT;   /* 아직 소켓에 넣지 않은 칸 · row = 여기서 새 항목 */
typedef struct { const char *p; int line; Jw *w; Node *c; Env *env; int vars; char **vr; int nvr;   /* vars: 0 = 계산한 글 (변수 없음) · 1 = 바로 쓴 글 (\1번호\2 → vr) · 2 = 파일 (%이름% 으로 찾음) */
                 const char *src; JB_ b; int any, hasv; const char *tyw;   /* b = 읽은 글 · any = 글이 있나 · hasv = 변수가 들어감 · tyw = typeSet 의 <형식) */
                 JwT *t; int nt, ct, cont; const char *b0; struct JwO *o; long long oat; } JwP;   /* t = 모으는 중인 칸 · cont = 이어 붙일 소켓 (0 = 없음) · o oat = 연 파일의 항목 하나를 읽는 중 (그 항목의 자리) */
static int lineOf(JwP *P); static const char *varOf(struct JwO *o, const char *nm);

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
#define JE(P, ...) do { char *m_ = jb_fmt(__VA_ARGS__); RT((P)->c, "JWST%s%s%s %d번째 줄: %s", (P)->src ? " '" : "", (P)->src ? (P)->src : "", (P)->src ? "'" : "", lineOf(P), m_); } while (0)
static int isId(unsigned char c, int first) { return c == '_' || c >= 0x80 || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (!first && c >= '0' && c <= '9'); }
int jwst_pct(const char *p) {   /* p = '%' 자리 → %이름% 이면 이름의 길이 (아니면 0 = 보통 글자) */
    int n = 0; if (!isId((unsigned char)p[1], 1)) return 0; while (isId((unsigned char)p[1 + n], 0)) n++; return p[1 + n] == '%' ? n : 0;
}
static int isWs(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static char *varTxt(JwP *P, const char *nm) {   /* 변수의 값 → 글 */
    const char *in = jb_in(nm); Slot *s = env_get(P->env, in); if (!s) s = env_get(PUB, in);
    if (!s) JE(P, "변수 '%s' 이(가) 없습니다 (글자라면 <%%)%s%% 로 씁니다)", nm, nm);
    char *t = isRec(s->ty) || isFn(s->ty) ? NULL : toTxt(s->v);
    if (!t) JE(P, "변수 '%s' 의 값은 JWST 에 담을 수 없습니다 (%s)", nm, ty_name(s->ty));
    return t;
}
static void varIn(JwP *P, int n) {   /* 변수 자리 (n = %이름% 의 이름 길이 · 0 = \1번호\2) */
    if (!n) { int k = atoi(P->p + 1); if (k < 0 || k >= P->nvr) JE(P, "쓸 수 없는 글자입니다"); bs(&P->b, P->vr[k]); while (*P->p && *P->p != 2) P->p++; if (*P->p) P->p++; }
    else {
        const char *nm = jb_strndup(P->p + 1, n);
        if (!P->vars) JE(P, "%%%s%% — 변수는 코드에 바로 쓴 글이나 프로젝트의 파일에서만 넣을 수 있습니다 (글자라면 <%%)%s%% 로 씁니다)", nm, nm);
        const char *had = P->o ? varOf(P->o, nm) : NULL;   /* 연 파일 = 열 때의 값 */
        if (had) bs(&P->b, had); else { char *t = varTxt(P, nm); bs(&P->b, t); free(t); }
        free((char *)nm); P->p += n + 2;
    }
    P->hasv = P->any = 1;
}
/* 다음 멈춤 글자까지 (/ : ; { } · typeSet 에서는 = 도) — 앞뒤 빈칸은 버림 · 줄바꿈이 든 빈칸은 빈칸 하나 */
static int scan(JwP *P, int set) {
    P->b.n = 0; bp(&P->b, "", 0); P->any = P->hasv = 0; P->tyw = NULL; P->b0 = NULL;
    const char *ws = NULL; size_t wn = 0; int nl = 0;
    for (;;) {
        char c = *P->p;
        if (!c) return 0;
        if (c == '/' && P->p[1] == '/') { while (*P->p && *P->p != '\n') P->p++; nl = 1; ws = P->p; wn = 0; continue; }
        if (isWs(c)) { if (!ws) ws = P->p, wn = 0; wn++; if (c == '\n') { nl = 1; P->line++; } P->p++; continue; }
        if (c == '/' || c == ':' || c == ';' || c == '}' || (set && c == '=')) { P->p++; return c; }
        if (c == '{') { if (set) JE(P, "'{' 가 여기 올 수 없습니다 (글자라면 <{) 로 씁니다)"); P->p++; return c; }
        if (!P->b0) P->b0 = P->p;   /* 글이 시작하는 곳 */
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
/* ---------- 소켓 · 칸 ---------- */
#define PUSH(a, n, cap) do { if ((n) == (cap)) { (cap) = (cap) ? (cap) * 2 : 16; (a) = jb_realloc((a), sizeof(*(a)) * (cap)); } } while (0)
#define SV(w, i) ((w)->a + (w)->v[i].s)
static int fieldOf(Jw *w, const char *n) { for (int i = 0; i < w->nf; i++) { if (w->f[i].name == n) return i; for (int k = 0; k < w->f[i].nal; k++) if (w->f[i].al[k] == n) return i; } return -1; }
static void noHash(Jw *w) { free(w->hb); free(w->he); w->hb = NULL; w->he = NULL; w->hn = w->hc = w->hm = w->cnt = 0; w->hf = -1; }
static void idField(Jw *w) { int f = fieldOf(w, jb_in("id")); if (f != w->idf) { w->idf = f; noHash(w); } }
static int newField(Jw *w, const char *n) { w->f = jb_realloc(w->f, sizeof(JwF) * (w->nf + 1)); memset(&w->f[w->nf], 0, sizeof(JwF)); w->f[w->nf++].name = n; idField(w); return w->nf - 1; }
static void jwInit(Jw *w) { memset(w, 0, sizeof *w); w->fn = w->fv = w->hf = w->idf = -1; PUSH(w->n, w->nn, w->cn); memset(w->n, 0, sizeof(JwN)); w->n[0].par = w->n[0].v0 = w->n[0].v1 = -1; w->nn = 1; }
static unsigned putS(Jw *w, const char *s, size_t n) {   /* 글을 담고 그 자리 (글은 옮겨질 수 있으므로 늘 자리로 가리킴) */
    if (w->an + n + 1 > w->ac) { w->ac = (w->an + n + 1) * 2; if (w->ac < 256) w->ac = 256; w->a = jb_realloc(w->a, w->ac); }
    unsigned r = (unsigned)w->an; memcpy(w->a + w->an, s, n); w->a[w->an + n] = 0; w->an += n + 1; return r;
}
static unsigned hashS(const char *s) { unsigned h = 2166136261u; while (*s) h = (h ^ (unsigned char)*s++) * 16777619u; return h; }
static int cellOf(Jw *w, int k, int f) { if (f < 0) return -1; for (int i = w->n[k].v0; i >= 0; i = w->v[i].nx) if (w->v[i].f == f) return i; return -1; }
static void idPut(Jw *w, int k, const char *s) {
    if (w->cnt >= w->hm) { int m = w->hm ? w->hm * 2 : 64; int *b = jb_realloc(NULL, sizeof(int) * m); for (int i = 0; i < m; i++) b[i] = -1;
        for (int i = 0; i < w->hm; i++) for (int e = w->hb[i], x; e >= 0; e = x) { x = w->he[e].nx; int h = hashS(SV(w, cellOf(w, w->he[e].n, w->idf))) & (m - 1); w->he[e].nx = b[h]; b[h] = e; }
        free(w->hb); w->hb = b; w->hm = m; }
    int e = w->hf, h = hashS(s) & (w->hm - 1); if (e >= 0) w->hf = w->he[e].nx; else { PUSH(w->he, w->hn, w->hc); e = w->hn++; }
    w->he[e].n = k; w->he[e].nx = w->hb[h]; w->hb[h] = e; w->cnt++;
}
static void idCut(Jw *w, int k, const char *s) { for (int *p = &w->hb[hashS(s) & (w->hm - 1)]; *p >= 0; p = &w->he[*p].nx) if (w->he[*p].n == k) { int e = *p; *p = w->he[e].nx; w->he[e].nx = w->hf; w->hf = e; w->cnt--; return; } }
static int idFind(Jw *w, const char *s, int *many) {   /* → 소켓 (0 = 없음) · many = 둘 이상 */
    *many = 0; if (w->idf < 0) return 0;
    if (!w->hb) { int any = 0; for (int i = 0; i < w->nv; i++) if (w->v[i].f == w->idf) { any = 1; break; } if (!any) return 0;
        int *st = NULL, ns = 0, cs = 0; PUSH(st, ns, cs); st[ns++] = 0;
        while (ns) { int k = st[--ns], c = cellOf(w, k, w->idf); if (c >= 0) idPut(w, k, SV(w, c)); for (int i = 0; i < w->n[k].nch; i++) { PUSH(st, ns, cs); st[ns++] = w->n[k].ch[i]; } }
        free(st); if (!w->hb) return 0; }
    int r = 0; for (int e = w->hb[hashS(s) & (w->hm - 1)]; e >= 0; e = w->he[e].nx) if (!strcmp(SV(w, cellOf(w, w->he[e].n, w->idf)), s)) { if (r) { *many = 1; return r; } r = w->he[e].n; }
    return r;
}
static void putCell(Jw *w, int k, int f, unsigned s) {
    int i = w->fv; if (i >= 0) w->fv = w->v[i].nx; else { PUSH(w->v, w->nv, w->cv); i = w->nv++; }
    w->v[i].f = f; w->v[i].s = s; w->v[i].nx = -1;
    if (f == w->idf && w->n[k].v1 >= 0) { w->v[i].nx = w->n[k].v0; w->n[k].v0 = i; } else { if (w->n[k].v1 >= 0) w->v[w->n[k].v1].nx = i; else w->n[k].v0 = i; w->n[k].v1 = i; }
    if (f == w->idf && w->hb) idPut(w, k, w->a + s);
}
static void cutCell(Jw *w, int k, int c) {
    if (w->v[c].f == w->idf && w->hb) idCut(w, k, SV(w, c));
    int pv = -1; for (int i = w->n[k].v0; i != c; i = w->v[i].nx) pv = i;
    if (pv < 0) w->n[k].v0 = w->v[c].nx; else w->v[pv].nx = w->v[c].nx;
    if (w->n[k].v1 == c) w->n[k].v1 = pv;
    w->dead += strlen(SV(w, c)) + 1; w->v[c].f = -1; w->v[c].nx = w->fv; w->fv = c;
}
static int newKid(Jw *w, int par, int num) {   /* num 은 par 의 끝 번호보다 커야 함 */
    int k = w->fn; if (k >= 0) w->fn = w->n[k].par; else { PUSH(w->n, w->nn, w->cn); k = w->nn++; }
    JwN *n = &w->n[k], *p = &w->n[par]; memset(n, 0, sizeof *n); n->v0 = n->v1 = -1; n->num = num; n->par = par;
    if (!(p->nch & (p->nch - 1))) p->ch = jb_realloc(p->ch, sizeof(int) * (p->nch ? p->nch * 2 : 1));   /* 1 · 2 · 4 · 8 … 칸 */
    p->ch[p->nch++] = k; p->last = num; return k;
}
static void wipe(Jw *w, int k) {   /* 소켓을 비움 (소켓은 남음) */
    while (w->n[k].v0 >= 0) cutCell(w, k, w->n[k].v0);
    for (int i = 0; i < w->n[k].nch; i++) { int c = w->n[k].ch[i]; wipe(w, c); w->n[c].par = w->fn; w->fn = c; }
    free(w->n[k].ch); w->n[k].ch = NULL; w->n[k].nch = w->n[k].last = 0;
}
static int kidAt(Jw *w, int par, int num) {   /* 번호가 num 이상인 첫 소켓의 차례 (결번이 없으면 바로) */
    JwN *p = &w->n[par]; if (p->last == p->nch) return num > p->nch ? p->nch : num < 1 ? 0 : num - 1;
    int a = 0, b = p->nch; while (a < b) { int m = (a + b) / 2; if (w->n[p->ch[m]].num < num) a = m + 1; else b = m; } return a;
}
static void cutKid(Jw *w, int k) {   /* 소켓을 지움 → 결번 */
    int par = w->n[k].par, i = kidAt(w, par, w->n[k].num); wipe(w, k); JwN *p = &w->n[par];
    memmove(p->ch + i, p->ch + i + 1, sizeof(int) * (p->nch - i - 1)); p->nch--; w->n[k].par = w->fn; w->fn = k;
    if (!(p->nch & (p->nch - 1))) { if (p->nch) p->ch = jb_realloc(p->ch, sizeof(int) * p->nch); else { free(p->ch); p->ch = NULL; } }
}
static void squeeze(Jw *w) {   /* 버린 글이 절반을 넘으면 글을 모아 담음 */
    if (w->dead < 1 << 16 || w->dead < w->an / 2) return;
    char *o = w->a; w->a = NULL; w->an = w->ac = w->dead = 0; for (int i = 0; i < w->nv; i++) if (w->v[i].f >= 0) { const char *s = o + w->v[i].s; w->v[i].s = putS(w, s, strlen(s)); } free(o);
}
static int leaf(Jw *w, int k) { return k && !w->n[k].last && w->n[k].v0 >= 0; }   /* 칸만 있는 소켓: 안의 1 번 = 자기 자신 */
static int deep(Jw *w, int k) { int d = 0; while ((k = w->n[k].par) >= 0) d++; return d; }
static void opDrop(Jw *w);
static void drop(Jw *w) { if (w->op) opDrop(w); for (int i = 0; i < w->nf; i++) free(w->f[i].al); for (int i = 0; i < w->nn; i++) free(w->n[i].ch); free(w->f); free(w->n); free(w->v); free(w->a); free(w->hb); free(w->he); memset(w, 0, sizeof *w); }

/* ---------- 읽기 ---------- */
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
            idField(P->w);
            if (ty) {
                int t = jwst_type(ty, NULL); JwF *F = &P->w->f[f];
                if (!t) JE(P, "<%s) — 모르는 형식입니다 (string · int · float · bit · list · compound · matrix · comp · quatro · data)", ty);
                if (F->ty && F->ty != t) JE(P, "'%s' 은(는) 이미 %s 로 고정되어 있습니다", F->name, ty_name(F->ty));
                if (!F->ty && F->used) { F->ty = t; for (int i = 0; i < P->w->nv; i++) if (P->w->v[i].f == f) chkCell(P, F, SV(P->w, i)); }
                F->ty = t;
            }
        }
        if (st == '}') return;
    }
}
static int num9(const char *s) { size_t n = strlen(s); return n && n < 10 && strspn(s, "0123456789") == n ? atoi(s) : -1; }   /* 번호 (아니면 -1) */
static int data1(JwP *P, int a, int b) {   /* 칸 a … b 에서 이름이 다시 나오기 전까지 = 자료 하나 */
    static unsigned stamp; unsigned m = ++stamp; int i = a; for (; i < b; i++) { JwF *f = &P->w->f[P->t[i].f]; if (f->mark == m) break; f->mark = m; } return i;
}
static void putAll(JwP *P, int k, int a, int b) { for (int i = a; i < b; i++) putCell(P->w, k, P->t[i].f, P->t[i].s); }
static void kids(JwP *P, int k, int a, int b) { for (int e; a < b; a = e) { e = data1(P, a, b); putAll(P, newKid(P->w, k, P->w->n[k].last + 1), a, e); } }
static void row(JwP *P, int par, int a, int b) {   /* 항목 하나: 자료가 하나면 그 소켓의 칸 · 여럿이면 안의 소켓들 */
    int k = newKid(P->w, par, P->w->n[par].last + 1); if (data1(P, a, b) == b) putAll(P, k, a, b); else kids(P, k, a, b);
}
static void contRow(JwP *P, int it, int a, int b) {   /* addJWST("…", "/w:…"): 마지막 항목에 이어 붙임 */
    Jw *w = P->w; int cur = w->n[it].nch ? w->n[it].ch[w->n[it].nch - 1] : it;
    for (int i = a; i < b; i++) {
        if (cellOf(w, cur, P->t[i].f) >= 0) {
            if (!w->n[it].last) {   /* 칸만 있던 항목 → 그 칸들이 1 번 자료 */
                int c = cellOf(w, it, w->idf); if (c >= 0 && w->hb) idCut(w, it, SV(w, c));
                int k = newKid(w, it, 1); w->n[k].v0 = w->n[it].v0; w->n[k].v1 = w->n[it].v1; w->n[it].v0 = w->n[it].v1 = -1; if (c >= 0 && w->hb) idPut(w, k, SV(w, c));
            }
            cur = newKid(w, it, w->n[it].last + 1);
        }
        putCell(w, cur, P->t[i].f, P->t[i].s);
    }
}
static void nameIt(JwP *P, int k, const char *name) { Jw *w = P->w; if (w->idf < 0) newField(w, jb_in("id")); chkCell(P, &w->f[w->idf], name); w->f[w->idf].used = 1; putCell(w, k, w->idf, putS(w, name, strlen(name))); }   /* #이름 = id 칸 */
static int head(JwP *P, int num, char **name) {   /* scan 이 읽은 '{' 앞의 글 → 소켓의 번호 (num = 다음 번호) · 이름 (없으면 NULL) */
    size_t dg = P->any ? strspn(P->b0, "0123456789") : 0; *name = NULL; if (!P->any) return num;
    if (P->b0[dg] == '#') { *name = jb_strdup(P->b.s + dg + 1); P->b.s[dg] = 0; if (!**name) JE(P, "# 뒤에 이름이 없습니다 (예: #a{w:johnson})"); if (!dg) return num; }
    int k = P->hasv && !*name ? -1 : num9(P->b.s); if (k < 0) JE(P, "'{' 앞에는 번호나 #이름 이 옵니다 (예: 7{w:a} · #ramen{w:a} · 7#ramen{w:a}) — 글자라면 <{)");
    if (k < num) JE(P, "소켓 번호 %d 은(는) 앞 번호보다 커야 합니다 (여기서는 %d 이상)", k, num);
    return k;
}
/* 소켓 me 의 안쪽을 읽음 — bare: 글의 끝까지 (addJWST) · 아니면 } 까지 · top: 묶지 않은 칸도 항목마다 소켓 하나 (문서 바로 아래) */
static void body(JwP *P, int me, int bare, int top, int depth, int slash) {
    Jw *w = P->w; int l0 = P->line, base = P->nt, brk = 1, socks = 0, after = 0;
    for (;;) {
        int st = scan(P, 0), end = bare ? !st : st == '}';
        if (!bare && !st) JE(P, "'{' 를 닫는 '}' 가 없습니다 (%d번째 줄에서 엶)", l0);
        if (bare && st == '}') JE(P, "'}' 가 여기 올 수 없습니다 (글자라면 <}) 로 씁니다)");
        if (st == '{') {   /* 소켓 */
            char *name; int num = head(P, w->n[me].last + 1, &name);
            if (slash && (top || P->nt == base)) JE(P, "'/' 뒤에 '이름:값' 이 없습니다");
            if (depth >= JW_DEEP) JE(P, "소켓은 %d겹까지입니다", JW_DEEP);
            int k = newKid(w, me, num); if (name) { nameIt(P, k, name); free(name); }
            body(P, k, 0, 0, depth + 1, 0); socks = after = brk = 1; slash = 0; continue;
        }
        if (!P->any && (st == ';' || end)) { if (slash) JE(P, "'/' 뒤에 '이름:값' 이 없습니다"); if (end) break; brk = 1; after = 0; continue; }
        if (!P->any && st == '/' && after && !top) { after = 0; slash = 1; continue; }
        if (!P->any) JE(P, "이름이 비어 있습니다 ('이름:값' 꼴로 씁니다)");
        if (P->hasv) JE(P, "이름 자리에는 변수를 쓸 수 없습니다");
        if (st == '/' && num9(P->b.s) >= 0) {   /* 끝의 번호/ = 여기까지 썼음 */
            int k = num9(P->b.s), s2 = scan(P, 0); if (P->any || s2 != (bare ? 0 : '}')) JE(P, "번호 %d/ 는 맨 끝에만 적습니다 (그 번호까지 썼다는 뜻 · 소켓의 번호는 %d{…})", k, k);
            if (k <= w->n[me].last) JE(P, "끝 번호 %d/ 은(는) 이미 쓴 번호 %d 보다 커야 합니다", k, w->n[me].last);
            w->n[me].last = k; socks = 1; break;
        }
        if (st != ':') { char *t = jb_strdup(P->b.s); int c = cut(t); JE(P, "\"%s%s\" 뒤에 ':' 가 없습니다 — '이름:값' 꼴로 쓰고, 값 안의 / 와 ; 는 </) · <;) 로 씁니다", t, c ? "…" : ""); }
        const char *nm = jb_in(P->b.s); int f = fieldOf(w, nm); if (f < 0) f = newField(w, nm);
        st = scan(P, 0); end = bare ? !st : st == '}';
        if (st == ':' || st == '{') JE(P, "'%s' 의 값 안에 '%c' 가 있습니다 — 글자는 <%c) 로 씁니다%s", nm, st, st, st == '{' ? " (소켓은 칸 뒤에 / 나 ; 를 적고 엽니다)" : "");
        if (!bare && !st) JE(P, "'{' 를 닫는 '}' 가 없습니다 (%d번째 줄에서 엶)", l0);
        if (bare && st == '}') JE(P, "'}' 가 여기 올 수 없습니다 (글자라면 <}) 로 씁니다)");
        chkCell(P, &w->f[f], P->b.s); w->f[f].used = 1; if (w->an + P->b.n > 4000000000u) JE(P, "JWST 하나에 담는 글은 4 GB 까지입니다 — 나눠 담으십시오");
        PUSH(P->t, P->nt, P->ct); P->t[P->nt].f = f; P->t[P->nt].row = brk; P->t[P->nt++].s = putS(w, P->b.s, P->b.n);
        brk = st == ';'; slash = st == '/'; after = 0;
        if (top && (brk || end)) { if (P->cont) contRow(P, P->cont, base, P->nt); else row(P, me, base, P->nt); P->cont = 0; P->nt = base; }
        if (end) break;
    }
    if (!top && P->nt > base) {
        int n = P->nt, own = 0, m = base, rows = 0; JwT id = {0}; for (int i = base; i < n; i++) rows += P->t[i].row;
        if (!socks && rows > 1) {   /* 따로 적은 id:이름; = 이 소켓의 id */
            for (int i = base; i < n; i++) {
                if (P->t[i].f == w->idf && P->t[i].row && (i + 1 == n || P->t[i + 1].row)) { if (own++) JE(P, "한 소켓에 id 가 두 번 있습니다"); id = P->t[i]; rows--; }
                else P->t[m++] = P->t[i];
            }
            n = m;
        }
        if (socks || (rows == 1 && data1(P, base, n) == n)) {   /* 이 소켓의 칸 */
            int e = data1(P, base, n); if (e < n) JE(P, "'%s' 이(가) 한 소켓에 두 번 있습니다 (소켓과 함께 적은 칸은 모두 바깥 소켓의 칸)", w->f[P->t[e].f].name);
            if (own || cellOf(w, me, w->idf) >= 0) for (int i = base; i < n; i++) if (P->t[i].f == w->idf) JE(P, "한 소켓에 id 가 두 번 있습니다");
            putAll(P, me, base, n);
        } else if (!rows) ; else if (rows == 1) kids(P, me, base, n);
        else for (int i = base, j; i < n; i = j) { j = i + 1; while (j < n && !P->t[j].row) j++; row(P, me, i, j); }
        if (own) { if (cellOf(w, me, w->idf) >= 0) JE(P, "한 소켓에 id 가 두 번 있습니다"); putCell(w, me, id.f, id.s); }
    }
    P->nt = base;
}
static int isBlock(const char *p) { while (isWs(*p)) p++; if (!isId((unsigned char)*p, 1)) return 0; while (isId((unsigned char)*p, 0)) p++; while (isWs(*p)) p++; return *p == '{'; }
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
            if (set == !pass) { if (set) typeSet(P); else body(P, 0, 0, 1, 0, 0); continue; }
            int o = P->line, in = 1;   /* 이번 차례가 아닌 묶음은 건너뜀 */
            for (;; P->p++) {
                char c = *P->p; if (!c) { P->line = o; JE(P, "%s{ 을(를) 닫는 } 가 없습니다", set ? "typeSet" : "data"); }
                if (c == '\n') P->line++; else if (c == '/' && P->p[1] == '/') { while (P->p[1] && P->p[1] != '\n') P->p++; }
                else if (c == '<') { const char *e = P->p; while (*e && *e != ')' && *e != '\n') e++; if (*e == ')') P->p = e; }
                else if (c == '{') in++; else if (c == '}' && !--in) { P->p++; break; }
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
static void nl(JB_ *b, int n) { bs(b, "\n"); while (n-- > 0) bp(b, " ", 1); }
static void wrSock(JB_ *b, Jw *w, int k, JB_ *nm, int ind, int dep);
static void wrKid(JB_ *b, Jw *w, int c, JB_ *nm, int ind, int dep, int ex, int top) {   /* 소켓 하나 (번호 · #이름 · { }) · ex = 앞 소켓의 번호 · top = 맨 바깥 항목 */
    int num = w->n[c].num, id = cellOf(w, c, w->idf); char t[24]; if (id >= 0 && !*SV(w, id)) id = -1;   /* 빈 id 는 # 로 쓸 수 없어 칸으로 */
    if (top && num == ex + 1 && id < 0 && leaf(w, c)) { wrSock(b, w, c, nm, ind, dep + 1); if (ind) bp(b, ";", 1); return; }
    if (num != ex + 1) { snprintf(t, sizeof t, "%d", num); bs(b, t); } if (id >= 0) { bp(b, "#", 1); esc(b, SV(w, id), 0); } bp(b, "{", 1); wrSock(b, w, c, nm, ind, dep + 1); bp(b, "}", 1);
}
static void wrSock(JB_ *b, Jw *w, int k, JB_ *nm, int ind, int dep) {   /* 소켓의 안쪽: 칸 → 소켓들 → 끝 번호/ · 문서 바로 아래는 항목마다 한 줄 · ind = 들여 쓸 칸 수 (0 = 붙여 씀): 소켓마다 한 줄, 안에 소켓이 있으면 펼침 */
    JwN *n = &w->n[k]; int ex = 0, cs = 0, in = ind && (!k || n->nch) ? ind * dep : -1; char t[24];
    for (int i = n->v0; i >= 0; i = w->v[i].nx) { if (w->v[i].f == w->idf && *SV(w, i)) continue; if (cs++) bp(b, "/", 1); else if (in >= 0) nl(b, in); bp(b, nm[w->v[i].f].s, nm[w->v[i].f].n); esc(b, SV(w, i), 0); }
    if (cs && n->last) bp(b, "/", 1);
    for (int i = 0; i < n->nch; i++) { int c = n->ch[i]; if (in >= 0) nl(b, in); else if (!k && i) bs(b, ";\n"); wrKid(b, w, c, nm, ind, dep, ex, !k); ex = w->n[c].num; }
    if (n->last > ex) { if (in >= 0) nl(b, in); snprintf(t, sizeof t, "%s%d/", !k && n->nch && in < 0 ? ";\n" : "", n->last); bs(b, t); }
    if (in >= 0) nl(b, in - ind);
}
static JB_ *names(Jw *w) { JB_ *nm = jb_calloc(sizeof(JB_) * (w->nf + 1)); for (int i = 0; i < w->nf; i++) { esc(&nm[i], shortOf(&w->f[i]), 0); bs(&nm[i], ":"); } return nm; }
static char *sockTxt(Jw *w, int k, int ind) {   /* 소켓 하나 → "#이름{…}" (번호는 적지 않음 · addJWST 에 그대로 쓸 수 있음) */
    JB_ b = {0}, *nm = names(w); int id = cellOf(w, k, w->idf); bs(&b, ""); if (id >= 0 && *SV(w, id)) { bs(&b, "#"); esc(&b, SV(w, id), 0); }
    bs(&b, "{"); wrSock(&b, w, k, nm, ind, 1); bs(&b, "}"); for (int i = 0; i < w->nf; i++) free(nm[i].s); free(nm); return b.s;
}
static void wrHead(JB_ *b, Jw *w, int ind) {   /* typeSet{ … } */
    int set = 0;
    for (int i = 0; i < w->nf; i++) { JwF *f = &w->f[i]; if (!f->nal && (!f->ty || f->ty == TY_STRING)) continue;
        if (!set++) bs(b, "typeSet{"); if (ind) nl(b, ind); esc(b, f->name, 1); for (int k = 0; k < f->nal; k++) { bs(b, ind ? " = " : "="); esc(b, f->al[k], 1); }
        if (f->ty) { bs(b, "<"); bs(b, ty_name(f->ty)); bs(b, ")"); } bs(b, ";"); }
    if (set) bs(b, ind ? "\n}\n" : "}\n");
}
static char *write_(Jw *w, int ind) {
    JB_ b = {0}; bs(&b, ""); wrHead(&b, w, ind);
    JB_ *nm = names(w); bs(&b, "data{"); wrSock(&b, w, 0, nm, ind, 1); bs(&b, "}\n"); for (int i = 0; i < w->nf; i++) free(nm[i].s); free(nm); return b.s;
}

/* ---------- 담아 둔 것 · 자리 "문서/번호/번호/…/칸" · "문서/#id/…" ---------- */
static Jw *find(const char *id) { for (int i = 0; i < NJW; i++) if (!strcmp(JW[i]->id, id)) return JW[i]; return NULL; }
static Jw *slotFor(const char *id) { Jw *w = find(id); if (w) return w; w = jb_realloc(NULL, sizeof(Jw)); jwInit(w); w->id = jb_strdup(id); JW = jb_realloc(JW, sizeof(Jw *) * (NJW + 1)); JW[NJW++] = w; return w; }
static void swapIn(const char *id, Jw *nw) { Jw *w = slotFor(id); const char *k = w->id; drop(w); *w = *nw; w->id = k; }
static char *idArg(Node *a, Env *env) { char *id = evs(a, env); if (!*id) RT(a, "JWST id 가 비어 있습니다"); if (strchr(id, '/')) RT(a, "여기에는 문서의 id 만 씁니다 (받은 값: \"%s\" — / 는 문서 안의 자리를 가리킬 때 씀)", id); return id; }
/* ---------- openJWST: 파일을 담지 않고 맨 바깥 항목의 자리만 적어 둠 → 항목 하나씩 읽음 ----------
 *   한 번 훑으며 (64 KB 씩) 항목의 시작 · 길이 · 번호 · #이름 을 적고, 항목을 가리킬 때 그 항목만 위의 body 로 읽음 — 그래서 뜻은 loadJWST 와 같고, 항목 안쪽의 잘못은 읽을 때 오류
 *   %이름% 은 연 때의 값 (loadJWST 와 같음) · 최근에 읽은 항목 OPN 개만 남김 · 연 뒤에 파일이 바뀌면 오류 */
#define OPN 8
#ifndef RDN
#define RDN (1 << 16)   /* 한 번에 읽는 바이트 (시험은 아주 작게: -DRDN=7) */
#endif
#ifdef _WIN32
#define SEEK64(f, at, w) _fseeki64(f, at, w)
#define TELL64(f) _ftelli64(f)
#else
#define SEEK64(f, at, w) fseeko(f, (off_t)(at), w)
#define TELL64(f) ftello(f)
#endif
typedef struct JwO { char *path; FILE *f; const unsigned char *m; long long len, mt; int stale;   /* f = 디스크의 파일 · m = 이미 메모리에 있는 파일 (EXE · 웹 · 이번 실행에서 쓴 파일) */
    long long *at; unsigned *L; int *num; int n, ca, cL, cn, last;   /* 항목의 자리 · 길이 · 번호 (num NULL = 결번 없음: 차례 = 번호) */
    JB_ ids; struct { unsigned s; int it, nx; } *id; int nid, cid, *hb, hm;   /* 맨 바깥 항목의 이름 */
    char **vn, **vt; int nv, cv, cw;   /* %이름% 과 연 때의 값 */
    struct { Jw w; int it; unsigned tick; } c[OPN]; unsigned tick; } JwO;
static const char *varOf(JwO *o, const char *nm) { for (int i = 0; i < o->nv; i++) if (!strcmp(o->vn[i], nm)) return o->vt[i]; return NULL; }
static size_t srcRead(JwO *o, long long at, void *b, size_t n) {
    if (at >= o->len) return 0; if ((long long)n > o->len - at) n = (size_t)(o->len - at);
    if (o->m) { memcpy(b, o->m + at, n); return n; }
    return SEEK64(o->f, at, SEEK_SET) ? 0 : fread(b, 1, n, o->f);
}
static int lineOf(JwP *P) {   /* 오류를 알릴 때만: 항목의 자리까지 줄을 셈 */
    int r = P->line; if (!P->o) return r;
    char *b = jb_alloc(1 << 16); size_t g; for (long long at = 0; at < P->oat && (g = srcRead(P->o, at, b, P->oat - at < 1 << 16 ? (size_t)(P->oat - at) : 1 << 16)); at += g) for (size_t i = 0; i < g; i++) r += b[i] == '\n';
    free(b); return r;
}
static void miniWipe(Jw *m, int all) {   /* 읽어 둔 항목을 비움 (이름은 typeSet 것만 남음 · al 은 문서의 것) */
    for (int i = 0; i < m->nn; i++) free(m->n[i].ch); free(m->n); free(m->v); free(m->a); free(m->hb); free(m->he); if (all) free(m->f);
    JwF *f = all ? NULL : m->f; const char *id = m->id; memset(m, 0, sizeof *m); m->f = f; m->id = id;
}
static void opDrop(Jw *w) {
    JwO *o = w->op; w->op = NULL; for (int i = 0; i < OPN; i++) miniWipe(&o->c[i].w, 1); if (o->f) fclose(o->f);
    for (int i = 0; i < o->nv; i++) { free(o->vn[i]); free(o->vt[i]); } free(o->vn); free(o->vt); free(o->at); free(o->L); free(o->num); free(o->ids.s); free(o->id); free(o->hb); free(o->path); free(o);
}
void jwst_touched(const char *path) { for (int i = 0; i < NJW; i++) if (JW[i]->op && !strcmp(JW[i]->op->path, path)) { JwO *o = JW[i]->op; o->stale = 1; if (o->f) { fclose(o->f); o->f = NULL; } } }   /* 이 실행이 그 파일을 새로 씀 (u06_builtins.c) — Windows 는 열린 파일을 바꿀 수 없으므로 닫음 */
#ifdef JB_WASM
static long long mtimeOf(FILE *f) { (void)f; return 0; }   /* 웹: 파일은 모두 메모리에 있음 (fstat 은 wasm 판에 없는 기능을 부름) */
#else
static long long mtimeOf(FILE *f) { struct stat st; return fstat(fileno(f), &st) ? 0 : (long long)st.st_mtime * 4099 + (long long)st.st_size; }
#endif

typedef struct { JwO *o; long long off; size_t i, n; int line; unsigned char b[RDN]; } Rd;
static int rdFill(Rd *r) { r->off += r->n; r->i = 0; r->n = srcRead(r->o, r->off, r->b, sizeof r->b); return r->n > 0; }
static inline int pk(Rd *r) { return r->i < r->n || rdFill(r) ? r->b[r->i] : -1; }
static inline int nx(Rd *r) { int c = pk(r); if (c >= 0) { r->i++; if (c == '\n') r->line++; } return c; }
#define POS(r) ((r)->off + (long long)(r)->i)
static void toEol(Rd *r) { int c; while ((c = pk(r)) >= 0 && c != '\n') r->i++; }
static int gap(Rd *r, int semi) {   /* 빈칸 · 주석 (· ;) 을 건너뜀 → 다음 글자 (홑 / 는 읽고 '/' · 끝 -1) */
    for (;;) { int c = pk(r); if (c >= 0 && (isWs((char)c) || (semi && c == ';'))) { nx(r); continue; } if (c == '/') { nx(r); if (pk(r) == '/') { toEol(r); continue; } return '/'; } return c; }
}
static void idAdd(JwO *o, const char *s, int it) {
    if (o->nid >= o->hm) { int m = o->hm ? o->hm * 2 : 64; o->hb = jb_realloc(o->hb, sizeof(int) * m); for (int i = 0; i < m; i++) o->hb[i] = -1; for (int i = 0; i < o->nid; i++) { int h = hashS(o->ids.s + o->id[i].s) & (m - 1); o->id[i].nx = o->hb[h]; o->hb[h] = i; } o->hm = m; }
    PUSH(o->id, o->nid, o->cid); int h = hashS(s) & (o->hm - 1); o->id[o->nid].s = (unsigned)o->ids.n; o->id[o->nid].it = it; o->id[o->nid].nx = o->hb[h]; o->hb[h] = o->nid++; bp(&o->ids, s, strlen(s) + 1);
}
static int idAt(JwO *o, const char *s, int *many) { int r = -1; *many = 0; if (o->nid) for (int e = o->hb[hashS(s) & (o->hm - 1)]; e >= 0; e = o->id[e].nx) if (!strcmp(o->ids.s + o->id[e].s, s)) { if (r >= 0 && r != o->id[e].it) *many = 1; r = o->id[e].it; } return r; }
static int numAt(JwO *o, int it) { return o->num ? o->num[it] : it + 1; }
static int itFrom(JwO *o, int num) {   /* 번호가 num 이상인 첫 항목의 차례 (없으면 n) */
    if (!o->num) return num < 1 ? 0 : num > o->n ? o->n : num - 1;
    int a = 0, b = o->n; while (a < b) { int m = (a + b) / 2; if (o->num[m] < num) a = m + 1; else b = m; } return a;
}
static void itAdd(JwP *P, JwO *o, long long at, long long L, int num) {
    if (L > 4000000000LL) JE(P, "항목 하나가 4 GB 를 넘습니다");
    if (num != o->n + 1 && !o->num) { o->cn = o->ca > 16 ? o->ca : 16; o->num = jb_alloc(sizeof(int) * o->cn); for (int i = 0; i < o->n; i++) o->num[i] = i + 1; }
    int n = o->n; if (o->num) { PUSH(o->num, n, o->cn); o->num[n] = num; } PUSH(o->at, n, o->ca); PUSH(o->L, n, o->cL); o->at[n] = at; o->L[n] = (unsigned)L; o->n++; o->last = num;
}
static void lit(JwP *P, Rd *r, JB_ *b) {   /* '<' 뒤 → ')' 까지 */
    for (;;) { int c = pk(r); if (c < 0 || c == '\n') { P->line = r->line; JE(P, "'<' 를 닫는 ')' 가 없습니다 (글자 < 는 <<) 로 씁니다)"); } r->i++; if (b) { char k = (char)c; bp(b, &k, 1); } if (c == ')') return; }
}
static void pct(JwP *P, Rd *r, JwO *o, JB_ *b, JB_ *t) {   /* '%' 뒤: %이름% 이면 지금 값을 적어 둠 (이름이 아니면 읽은 글자는 보통 글자) */
    t->n = 0; if (!isId((unsigned char)(pk(r) < 0 ? 0 : pk(r)), 1)) return;
    int c; while ((c = pk(r)) >= 0 && isId((unsigned char)c, 0)) { char k = (char)c; bp(t, &k, 1); r->i++; }
    if (b) bs(b, t->s); if (c != '%') return;
    r->i++; if (b) bs(b, "%"); if (varOf(o, t->s)) return;
    P->line = r->line; char *v = varTxt(P, t->s); PUSH(o->vn, o->nv, o->cv); PUSH(o->vt, o->nv, o->cw); o->vn[o->nv] = jb_strdup(t->s); o->vt[o->nv++] = v;
}
static int isIdF(Jw *w, const char *s) { if (!strcmp(s, "id")) return 1; if (w->idf < 0) return 0; JwF *f = &w->f[w->idf]; if (!strcmp(f->name, s)) return 1; for (int i = 0; i < f->nal; i++) if (!strcmp(f->al[i], s)) return 1; return 0; }
static void dataIx(JwP *P, Rd *r, Jw *w, JwO *o, int **fl, int *nfl, int *cfl) {   /* data{ 의 안쪽: 맨 바깥 항목마다 자리를 적음 · fl = 칸으로 적은 id 가 있을 만한 항목 */
    static unsigned char SPC[256]; if (!SPC['<']) for (const char *q = "</%{}\n"; *q; q++) SPC[(unsigned char)*q] = 1;
    int l0 = r->line; JB_ hd = {0}, vt = {0};
#define OPEN_ERR do { P->line = l0; JE(P, "data{ 을(를) 닫는 } 가 없습니다"); } while (0)
    for (;;) {
        int c = gap(r, 1); if (c < 0) OPEN_ERR; P->line = r->line; if (c == '/') JE(P, "이름이 비어 있습니다 ('이름:값' 꼴로 씁니다)"); if (c == '}') { nx(r); break; }
        long long at = POS(r), end; int dep = 0, sep = 0, more = 0, sock = 0, idc = 0, done = 0, tn = 0, tw = 0, tb = 0, ln = r->line; char tok[64]; hd.n = 0; bs(&hd, "");   /* tok = 지금 낱말 (tw 뒤에 빈칸 · tb 이름일 수 없음) */
        while (!done) {
            if (dep > 1) { while (r->i < r->n && !SPC[r->b[r->i]]) r->i++; if (r->i >= r->n && pk(r) >= 0) continue; }   /* 깊은 곳은 괄호만 봄 */
            end = POS(r); c = nx(r); JB_ *h = !dep && !sep ? &hd : NULL; char k = (char)c;
            switch (c) {
            case -1: OPEN_ERR; break;
            case '<': tb = 1; more = 1; if (h) bs(h, "<"); lit(P, r, h); break;
            case '%': tb = 1; more = 1; if (h) bs(h, "%"); pct(P, r, o, h, &vt); break;
            case '/': if (pk(r) == '/') { toEol(r); if (tn) tw = 1; } else { if (!dep && !sep) sep = '/', more = 0; else more = 1; tn = tw = tb = 0; } break;
            case ';': if (!dep) done = 1; tn = tw = tb = 0; break;
            case '{': if (!dep) { if (sep) { P->line = r->line; JE(P, "여기에는 소켓을 열 수 없습니다 — 앞의 칸을 ; 로 끝내거나, 칸과 소켓을 { } 로 함께 묶습니다 (글자라면 <{) 로 씁니다)"); } sock = 1; } dep++; tn = tw = tb = 0; break;
            case '}': tn = tw = tb = 0; if (!dep) { r->i--; done = 1; } else if (!--dep) { end = POS(r); done = 1; } break;
            case ':': if (dep < 2 && tn && !tb) { tok[tn] = 0; if (isIdF(w, tok)) idc = 1; } if (!dep && !sep) sep = ':'; more = 1; tn = tw = tb = 0; break;
            default: if (isWs(k)) { if (tn) tw = 1; } else { more = 1; if (tw || tn == 63) tb = 1; else tok[tn++] = k; } if (h) bp(h, &k, 1);
            }
        }
        if (!sock && sep == '/' && !more) {   /* 끝의 번호/ */
            char *q = hd.s; size_t L = strlen(q); while (L && isWs(q[L - 1])) q[--L] = 0; int k = num9(q);
            if (k >= 0) { P->line = r->line; if (c != '}') JE(P, "번호 %d/ 는 맨 끝에만 적습니다 (그 번호까지 썼다는 뜻 · 소켓의 번호는 %d{…})", k, k); if (k <= o->last) JE(P, "끝 번호 %d/ 은(는) 이미 쓴 번호 %d 보다 커야 합니다", k, o->last); o->last = k; continue; }
        }
        int num = o->last + 1; char *name = NULL; for (char *q = hd.s; sock && *q; q++) if (!isWs(*q)) { bs(&hd, "{"); P->p = hd.s; P->line = ln; scan(P, 0); num = head(P, num, &name); break; }
        P->line = ln; itAdd(P, o, at, end - at, num); if (name) { idAdd(o, name, o->n - 1); free(name); } else if (idc) { PUSH(*fl, *nfl, *cfl); (*fl)[(*nfl)++] = o->n - 1; }
    }
    free(hd.s); free(vt.s);
}
static Jw *item(Jw *w, int it, Node *c) {   /* 항목 하나를 읽음 (최근 것은 그대로) → 그 항목만 든 문서 */
    JwO *o = w->op; int k = 0; if (o->stale) RT(c, "JWST '%s': 연 뒤에 '%s' 파일이 바뀌었습니다 — jaw.openJWST 로 다시 여십시오", w->id, o->path);
    for (int i = 0; i < OPN; i++) { if (o->c[i].it == it) { o->c[i].tick = ++o->tick; return &o->c[i].w; } if (o->c[i].tick < o->c[k].tick) k = i; }
    size_t L = o->L[it]; char *b = jb_alloc(L + 1); size_t g = srcRead(o, o->at[it], b, L); b[L] = 0;
    if (g != L || (o->f && mtimeOf(o->f) != o->mt)) { o->stale = 1; return item(w, it, c); }
    Jw *m = &o->c[k].w; o->c[k].it = -1; JwF *f = m->f; miniWipe(m, 0); jwInit(m); m->id = w->id; m->ro = 1; m->f = jb_realloc(f, sizeof(JwF) * (w->nf + 1)); if (w->nf) memcpy(m->f, w->f, sizeof(JwF) * w->nf); m->nf = w->nf; m->idf = w->idf; m->n[0].last = numAt(o, it) - 1;
    JwP P = {0}; P.line = 1; P.w = m; P.c = c; P.vars = 2; P.src = o->path; P.o = o; P.oat = o->at[it]; P.p = b;
    Value d = v_data((unsigned char *)b, L), s; if (memchr(b, 0, L) || !from_data(d, TY_STRING, NULL, &s)) JE(&P, "이 항목은 UTF-8 글이 아닙니다"); v_free(&d); v_free(&s);
    body(&P, 0, 1, 1, 0, 0); free(P.b.s); free(P.t); free(b); o->c[k].it = it; o->c[k].tick = ++o->tick; return m;
}
extern const unsigned char *jb_out_bytes(const char *path, size_t *len);
static JwO *srcOpen(const char *path, Node *c) {   /* 디스크의 파일은 FILE 로 (담지 않음) · 이미 메모리에 있으면 그것으로 */
    JwO *o = jb_calloc(sizeof(JwO)); o->path = jb_strdup(path); for (int i = 0; i < OPN; i++) o->c[i].it = -1;
    size_t bn; const unsigned char *b = jb_out_bytes(path, &bn); SrcFile *sf = b ? NULL : proj_file(path);
    if (sf && !sf->text) { char *full = jb_fmt("%s/%s", P.root, sf->path); o->f = fopen(full, "rb"); free(full); if (o->f) { SEEK64(o->f, 0, SEEK_END); o->len = TELL64(o->f); o->mt = mtimeOf(o->f); } }
    if (!o->f) { if (!b) b = rt_read_bytes(path, &bn); if (!b) RT(c->args.v[0], "프로젝트에 '%s' 파일이 없습니다", path); o->m = b; o->len = (long long)bn; }
    return o;
}
static Jw scanOpen(const char *path, const char *id, Node *c, Env *env) {   /* 파일을 훑어 항목의 자리만 적은 문서 (JW 에는 넣지 않음) */
    Jw nw; jwInit(&nw); JwO *o = nw.op = srcOpen(path, c); nw.id = id;
    JwP Q = {0}; Q.w = &nw; Q.c = c; Q.env = env; Q.vars = 2; Q.src = path; Rd *r = jb_alloc(sizeof(Rd)); int *fl = NULL, nfl = 0, cfl = 0;
    for (int pass = 0, again = 0; pass < 1 + again; pass++) {   /* typeSet 이 data 뒤에 있으면 (드묾) 이름을 안 뒤에 한 번 더 */
        r->o = o; r->off = 0; r->i = r->n = 0; r->line = 1; o->n = o->last = o->nid = nfl = 0; o->ids.n = 0; free(o->num); o->num = NULL; for (int i = 0; i < o->hm; i++) o->hb[i] = -1; int had = 0;
        char bom[3]; if (srcRead(o, 0, bom, 3) == 3 && !memcmp(bom, "\xEF\xBB\xBF", 3)) r->off = 3;
        for (;;) {
            int ch = gap(r, 0), n = 0; char nm[48]; if (ch < 0) break; Q.line = r->line;
            if (ch != '/' && isId((unsigned char)ch, 1)) while ((ch = pk(r)) >= 0 && isId((unsigned char)ch, 0)) { if (n < 47) nm[n++] = (char)ch; r->i++; }
            nm[n] = 0; while ((ch = pk(r)) >= 0 && isWs((char)ch)) nx(r);
            if (!n || ch != '{') JE(&Q, "data{ … } 나 typeSet{ … } 가 와야 합니다"); r->i++;
            if (!strcmp(nm, "data")) { had = 1; dataIx(&Q, r, &nw, o, &fl, &nfl, &cfl); continue; }
            if (strcmp(nm, "typeSet")) JE(&Q, "'%s{' — 묶음은 data 와 typeSet 뿐입니다", nm);
            int l0 = r->line, in = 1; JB_ t = {0};
            while (in) { ch = nx(r); if (ch < 0) { Q.line = l0; JE(&Q, "typeSet{ 을(를) 닫는 } 가 없습니다"); } char k = (char)ch; bp(&t, &k, 1); if (ch == '<') lit(&Q, r, &t); else if (ch == '/' && pk(r) == '/') { while ((ch = pk(r)) >= 0 && ch != '\n') { k = (char)ch; bp(&t, &k, 1); r->i++; } } else in += ch == '{' ? 1 : ch == '}' ? -1 : 0; }
            if (!pass) { Q.p = t.s; Q.line = l0; typeSet(&Q); again |= had; } free(t.s);
        }
    }
    free(r); free(Q.b.s); free(Q.t); Jw *w = &nw;
    for (int i = 0; i < nfl; i++) { Jw *m = item(w, fl[i], c); int x = cellOf(m, m->n[0].ch[0], m->idf); if (x >= 0) idAdd(o, SV(m, x), fl[i]); } free(fl);
    return nw;
}
static void open_(const char *path, const char *id, Node *c, Env *env) { Jw nw = scanOpen(path, id, c, env); swapIn(id, &nw); Jw *w = find(id); for (int i = 0; i < OPN; i++) w->op->c[i].w.id = w->id; }
static void noEdit(Node *a, Jw *w, const char *fn) { if (w && (w->op || w->ro)) RT(a, "%s: '%s' 은(는) openJWST 로 연 문서라 읽기만 합니다 — 고치려면 jaw.loadJWST 로 읽으십시오", fn, w->id); }
typedef struct { Jw *w; int n, cell, sock; const char *name; char *miss; } At;   /* n = 소켓 (0 = 문서) · cell = 칸 (-1 = 소켓) · sock = 마지막이 번호나 #id · name = 없는 칸의 이름 · miss = 없는 까닭 */
static At at(const char *path, Node *a) {
    At r = {0}; char *t = jb_strdup(path), *q = t, *z = strchr(q, '/'); if (z) *z++ = 0; r.cell = -1; r.sock = 1;
    r.w = find(q); if (!r.w) { r.miss = jb_fmt("JWST '%s' 이(가) 없습니다 (먼저 jaw.loadJWST · openJWST · setJWST · addJWST)", q); free(t); return r; }
    Jw *w = r.w; int d = 1;
    if (w->op && z) {   /* 연 문서: 첫 자리가 항목 */
        JwO *o = w->op; q = z; z = strchr(q, '/'); if (z) *z++ = 0; int num = num9(q), it = -1, many = 0;
        if (*q == '#') { it = idAt(o, q + 1, &many); if (many) RT(a, "id '%s' 인 항목이 둘 이상입니다 — 번호로 가리키십시오 (\"%s\")", q + 1, path); if (it < 0) r.miss = jb_fmt("id '%s' 인 항목이 없습니다 (openJWST 로 연 문서에서는 맨 바깥 항목의 id 만 바로 찾습니다)", q + 1); }
        else if (!num) RT(a, "JWST 의 번호는 1 부터입니다 (받은 자리: \"%s\")", path);
        else if (num < 0) RT(a, "JWST 의 자리는 \"문서/번호/…/칸\" 이나 \"문서/#id/…/칸\" 입니다 (받은 자리: \"%s\")", path);
        else { it = itFrom(o, num); if (it == o->n || numAt(o, it) != num) { it = -1; r.miss = jb_fmt("\"%s\" 에 %d번 소켓이 없습니다 (%s모두 %d개)", w->id, num, num <= o->last ? "지워진 번호 · " : "", o->n); } }
        if (it < 0) { free(t); return r; }
        r.w = w = item(w, it, a); r.n = w->n[0].ch[0]; d = 2;
    }
    for (; z; d++) {
        q = z; z = strchr(q, '/'); size_t at0 = q - t - 1; if (z) *z++ = 0; int num = num9(q), f = !z && *q != '#' ? fieldOf(w, jb_in(q)) : -1, c = r.n ? cellOf(w, r.n, f) : -1;
        if (c >= 0) { r.cell = c; r.sock = 0; break; }
        if (*q == '#') {
            int many; if (d != 1) RT(a, "#id 는 문서 이름 바로 뒤에 씁니다 (예: \"%s/%s\" · 받은 자리: \"%s\")", w->id, q, path);
            r.n = idFind(w, q + 1, &many); if (many) RT(a, "id '%s' 인 소켓이 둘 이상입니다 — 번호로 가리키십시오 (\"%s\")", q + 1, path);
            if (!r.n) { r.miss = jb_fmt("id '%s' 인 소켓이 없습니다", q + 1); break; }
        } else if (num >= 0) {
            if (!num) RT(a, "JWST 의 번호는 1 부터입니다 (받은 자리: \"%s\")", path);
            if (num == 1 && leaf(w, r.n)) continue;
            int i = kidAt(w, r.n, num); JwN *n = &w->n[r.n];
            if (i == n->nch || w->n[n->ch[i]].num != num) { r.miss = jb_fmt("\"%.*s\" 에 %d번 소켓이 없습니다 (%s모두 %d개)", (int)at0, path, num, num <= n->last ? "지워진 번호 · " : "", leaf(w, r.n) ? 1 : n->nch); break; }
            r.n = n->ch[i];
        } else if (!z && *q && r.n) {
            r.name = jb_in(q); r.sock = 0; r.miss = w->n[r.n].nch ? jb_fmt("'%s' 칸이 없습니다 (\"%s\" — 이 소켓 안에는 소켓 %d개가 있습니다: \"%.*s/번호/%s\")", q, path, w->n[r.n].nch, (int)at0, path, q) : jb_fmt("'%s' 칸이 없습니다 (\"%s\")", q, path);
        } else RT(a, "JWST 의 자리는 \"문서/번호/…/칸\" 이나 \"문서/#id/…/칸\" 입니다 (받은 자리: \"%s\")", path);
    }
    free(t); return r;
}
static Value sockV(Jw *w, int k) {   /* 소켓 → [["이름", 값], …, 안의 소켓, …] */
    Value l = v_list(1);
    for (int i = w->n[k].v0; i >= 0; i = w->v[i].nx) { JwF *f = &w->f[w->v[i].f]; Value p = v_list(1), v; if (toVal(SV(w, i), f->ty, NULL, f->ty == TY_INT, &v) <= 0) v = v_str(SV(w, i));
        if (v.k == V_BIG) { double x = big_dbl(v.u.bg); if (fabs(x) <= 9007199254740992.0) { v_free(&v); v = v_num(x); } }
        list_push(p.u.l, v_str(f->name)); list_push(p.u.l, v); list_push(l.u.l, p); }
    for (int i = 0; i < w->n[k].nch; i++) list_push(l.u.l, sockV(w, w->n[k].ch[i]));
    return l;
}
static void pack(Jw *w, int k) { for (int i = 0; i < w->n[k].nch; i++) { w->n[w->n[k].ch[i]].num = i + 1; pack(w, w->n[k].ch[i]); } w->n[k].last = w->n[k].nch; }
static char *rawTxt(const char *t, char **vr, int nv) {   /* 바로 쓴 글의 \1번호\2 를 값으로 (칸 하나의 값 — 특수 글자도 그대로) */
    JB_ b = {0}; bs(&b, ""); for (const char *p = t; *p; ) { if (*p == 1 && nv) { int k = atoi(p + 1); if (k >= 0 && k < nv) bs(&b, vr[k]); while (*p && *p != 2) p++; if (*p) p++; } else bp(&b, p++, 1); } return b.s;
}

static int indN(Node *a, Env *env) { double x = evn(a, env); if (!(x >= 0 && x <= 16)) RT(a, "들여 쓸 칸 수는 0 ~ 16 입니다 (0 = 붙여 씀 · 받은 값: %g)", x); return (int)x; }
static void gone(Jw *w) { int i = 0; while (JW[i] != w) i++; free((char *)w->id); drop(w); free(w); JW[i] = JW[--NJW]; }
#define WHOLE(a, r, path) do { if ((r).w->op && !(r).n) RT(a, "'%s' 은(는) openJWST 로 연 문서라 통째로 읽지 않습니다 — 항목을 하나씩 적으십시오 (예: \"%s/1\")", path, path); } while (0)
int jwst_stmt(Node *c, Env *env) {
    const char *n = c->name;
    if (!strcmp(n, "closeJWST")) {
        char *id = idArg(c->args.v[0], env); Jw *w = find(id); if (!w) RT(c, "JWST '%s' 이(가) 없습니다", id); if (!w->op) RT(c, "JWST '%s' 은(는) openJWST 로 연 문서가 아닙니다 (담아 둔 문서는 jaw.removeJWST)", id);
        gone(w); free(id); return S_OK;
    }
    if (!strcmp(n, "loadJWST") || !strcmp(n, "genJWST") || !strcmp(n, "openJWST")) {
        char *raw = evs(c->args.v[0], env), *id = idArg(c->args.v[1], env), *path = path_resolve(raw, c->file); size_t L = path ? strlen(path) : 0;
        if (L < 6 || strcmp(path + L - 5, ".jwst")) RT(c->args.v[0], "%s 의 경로는 이름.jwst 형태여야 합니다 (폴더/이름.jwst 가능 · 받은 값: \"%s\")", n, raw);
        if (*n == 'g') {
            Jw *w = find(id); if (!w) RT(c->args.v[1], "JWST '%s' 이(가) 없습니다 (먼저 jaw.setJWST 나 jaw.addJWST)", id); noEdit(c, w, n);
            char *t = write_(w, c->args.n > 2 ? indN(c->args.v[2], env) : 0); if (!rt_write_text(path, t)) RT(c->args.v[0], "'%s' 에는 쓸 수 없습니다", path);
            rt_sys("💾 %s ← JWST '%s'", path, id); free(t);
        } else if (*n == 'o') { open_(path, id, c, env); rt_sys("📖 %s → JWST '%s' (항목 %d개)", path, id, find(id)->op->n); }
        else {
            size_t bn; const unsigned char *b = rt_read_bytes(path, &bn); if (!b) RT(c->args.v[0], "프로젝트에 '%s' 파일이 없습니다", path);
            Value d = v_data(b, bn), s; if (!from_data(d, TY_STRING, NULL, &s)) RT(c->args.v[0], "'%s' 은(는) UTF-8 글이 아닙니다", path); v_free(&d);
            Jw nw; jwInit(&nw); JwP P = {0}; P.p = s.u.s; if (!strncmp(P.p, "\xEF\xBB\xBF", 3)) P.p += 3; P.line = 1; P.w = &nw; P.c = c; P.env = env; P.vars = 2; P.src = path; doc(&P); free(P.b.s); free(P.t); v_free(&s);
            swapIn(id, &nw); rt_sys("📂 %s → JWST '%s'", path, id);
        }
        free(raw); free(id); free(path); return S_OK;
    }
    if (!strcmp(n, "setJWST") || !strcmp(n, "addJWST")) {   /* c->jw = 1 + 글에 쓴 %변수% 수 (값은 셋째부터 · parse.c) · 0 = 계산한 글 */
        char *id = evs(c->args.v[0], env), *t = evs(c->args.v[1], env); JwP P = {0}; int nv = c->jw > 1 ? c->jw - 1 : 0, sub = strchr(id, '/') != NULL, k = 0; if (!*id) RT(c->args.v[0], "JWST id 가 비어 있습니다");
        P.p = t; P.line = 1; P.c = c->args.v[1]; P.env = env; P.vars = c->jw > 0; P.vr = jb_calloc(sizeof(char *) * (nv + 1)); P.nvr = nv;
        for (int i = 0; i < nv; i++) { Node *a = c->args.v[2 + i]; Value v = ev(a, env); P.vr[i] = toTxt(v); if (!P.vr[i]) RT(a, "JWST 에 담을 수 없는 값입니다 (inf · nan)"); v_free(&v); }
        At r = {0}; if (sub) { r = at(id, c->args.v[0]); if (r.miss && !(r.name && *n == 's')) RT(c, "%s(\"%s\"): %s", n, id, r.miss); noEdit(c, r.w, n); P.w = r.w; k = r.n; }
        if (*n == 's' && !sub) { Jw nw; jwInit(&nw); P.w = &nw; doc(&P); swapIn(id, &nw); }
        else if (*n == 's' && !r.sock) {   /* 칸 하나: 둘째 값이 그대로 값 */
            Jw *w = r.w; char *v = rawTxt(t, P.vr, nv); int f = r.cell >= 0 ? w->v[r.cell].f : fieldOf(w, r.name); if (f < 0) f = newField(w, r.name); chkCell(&P, &w->f[f], v); w->f[f].used = 1;
            if (r.cell >= 0) { int id1 = f == w->idf && w->hb; if (id1) idCut(w, k, SV(w, r.cell)); w->dead += strlen(SV(w, r.cell)) + 1; unsigned s = putS(w, v, strlen(v)); w->v[r.cell].s = s; if (id1) idPut(w, k, w->a + s); }
            else putCell(w, k, f, putS(w, v, strlen(v)));
            squeeze(w); free(v); free(r.miss);
        } else if (*n == 's') {
            Jw *w = r.w; int ci = k ? cellOf(w, k, w->idf) : -1; char *nm = ci >= 0 ? jb_strdup(SV(w, ci)) : NULL; wipe(w, k); body(&P, k, 1, 0, deep(w, k), 0);
            if (nm) { if (cellOf(w, k, w->idf) < 0) nameIt(&P, k, nm); free(nm); } squeeze(w); }   /* 소켓 하나의 안쪽을 새로 (이름은 남음) */
        else {
            if (!sub) { noEdit(c, find(id), n); P.w = slotFor(id); } else if (!r.sock) RT(c, "addJWST(\"%s\"): 칸이 아니라 소켓이나 문서에 더합니다 (칸은 jaw.setJWST)", id);
            const char *q = t; while (isWs(*q)) q++; JwN *N = &P.w->n[k];
            if (isBlock(q)) { if (sub) RT(c->args.v[1], "문서 안의 소켓에는 data{ } 없이 씁니다 (예: \"w:a/s:1\")"); doc(&P); }
            else if (q[0] == '/' && q[1] != '/') { P.p = q + 1; if (N->nch) P.cont = N->ch[N->nch - 1]; body(&P, k, 1, 1, deep(P.w, k), 1); } else body(&P, k, 1, 1, deep(P.w, k), 0);
            if (c->asName) { Slot *sl = slot_of(c->asInfo, c->asName, env, c); N = &P.w->n[k]; v_free(&sl->v); sl->v = v_num(N->nch ? P.w->n[N->ch[N->nch - 1]].num : 0); }
        }
        for (int i = 0; i < nv; i++) free(P.vr[i]); free(P.vr); free(P.b.s); free(P.t); free(id); free(t); return S_OK;
    }
    if (!strcmp(n, "removeJWST") || !strcmp(n, "packJWST")) {
        char *path = evs(c->args.v[0], env); At r = at(path, c->args.v[0]); if (r.miss) RT(c, "%s(\"%s\"): %s", n, path, r.miss); Jw *w = r.w; if (r.n || *n == 'p') noEdit(c, w, n);
        if (*n == 'p') { if (r.cell >= 0) RT(c, "packJWST(\"%s\"): 칸이 아니라 소켓이나 문서의 번호를 다시 매깁니다", path); pack(w, r.n); }
        else if (r.cell >= 0) { cutCell(w, r.n, r.cell); squeeze(w); }
        else if (r.n) { cutKid(w, r.n); squeeze(w); }
        else gone(w);
        free(path); return S_OK;
    }
    /* readJWST(자리[, 형식]) as 변수 */
    char *path = evs(c->args.v[0], env); At r = at(path, c->args.v[0]); if (r.miss) RT(c, "readJWST(\"%s\"): %s", path, r.miss);
    Slot *sl = slot_of(c->asInfo, c->asName, env, c); Value out; int dims[2] = {0, 0}, want = c->args.n > 1 ? jwst_type(c->args.v[1]->str, dims) : 0;
    if (r.cell < 0) {
        if (sl->ty != TY_COMPOUND || (want && want != TY_COMPOUND)) RT(c, "readJWST(\"%s\"): 칸 하나가 아니라 %s 입니다 — compound 변수로 받거나 \"%s/…/칸\" 처럼 칸까지 적습니다", path, r.n ? "소켓" : "문서 전체", path);
        WHOLE(c, r, path); out = sockV(r.w, r.n);
    } else {
        JwF *f = &r.w->f[r.w->v[r.cell].f]; const char *s = SV(r.w, r.cell); int ty = want ? want : f->ty ? f->ty : sl->ty;   /* 형식이 없는 칸 = 받는 변수가 정함 (같은 1 을 int · bit · string … 으로) */
        if (sl->ty != ty && !(sl->ty == TY_FLOAT && ty == TY_INT)) RT(c, "readJWST(\"%s\"): '%s' 은(는) %s 인데 변수 '%s' 은(는) %s 입니다 — 읽을 형식을 적으십시오 (예: jaw.readJWST(\"%s\", %s) as %s;)", path, f->name, ty_name(ty), c->asName, ty_name(sl->ty), path, ty_name(sl->ty), c->asName);
        if (ty == TY_MATRIX) for (int i = 0; i < 2; i++) if (!dims[i]) dims[i] = sl->dims[i];
        int ok = toVal(s, ty, dims, sl->inf, &out);
        if (ok <= 0) { char *t = jb_strdup(s); int k = cut(t); RT(c, ok ? "readJWST(\"%s\"): 값 \"%s%s\" 은(는) %s 의 범위를 넘습니다" : ty == TY_MATRIX && (dims[0] || dims[1]) ? "readJWST(\"%s\"): 값 \"%s%s\" 은(는) %s (정한 크기) 가 아닙니다" : "readJWST(\"%s\"): 값 \"%s%s\" 은(는) %s 이(가) 아닙니다", path, t, k ? "…" : "", ty_name(ty)); }
    }
    v_free(&sl->v); sl->v = out; free(path); return S_OK;
}
Value jwst_val(Node *e, Env *env) {   /* countJWST(자리) · hasJWST(자리) · textJWST(문서나 소켓) · placeJWST(자리) · nextJWST(자리, 번호) */
    char *path = evs(e->args.v[0], env); At r = at(path, e->args.v[0]); Value v; const char *n = e->name;
    if (*n == 'h') { v = v_num(!r.miss); free(r.miss); }
    else if (r.miss) { RT(e, "%s(\"%s\"): %s", n, path, r.miss); return v_num(0); }
    else if (*n == 't') { if (r.cell >= 0) RT(e, "textJWST 는 문서나 소켓에 씁니다 (받은 값: \"%s\" — 칸은 jaw.readJWST)", path); WHOLE(e, r, path); int ind = e->args.n > 1 ? indN(e->args.v[1], env) : 0; v = v_strown(r.n ? sockTxt(r.w, r.n, ind) : write_(r.w, ind)); }
    else if (*n == 'p') {
        JB_ b = {0}; int st[JW_DEEP + 2], ns = 0; char t[16]; bs(&b, r.w->id); for (int k = r.n; k && ns < JW_DEEP + 2; k = r.w->n[k].par) st[ns++] = k;
        while (ns) { snprintf(t, sizeof t, "/%d", r.w->n[st[--ns]].num); bs(&b, t); } if (r.cell >= 0) { bs(&b, "/"); bs(&b, r.w->f[r.w->v[r.cell].f].name); } v = v_strown(b.s);
    } else {
        if (r.cell >= 0) RT(e, "%s 는 문서나 소켓에 씁니다 (받은 값: \"%s\" — 칸)", n, path);
        JwN *N = &r.w->n[r.n]; int lf = leaf(r.w, r.n);   /* 칸만 있는 소켓 = 자기 자신 하나 */
        if (r.w->op && !r.n) { JwO *o = r.w->op; double x = *n == 'c' ? 0 : evn(e->args.v[1], env); if (*n == 'c') v = v_num(o->n); else { int i = x < 0 ? 0 : x >= o->last ? o->n : itFrom(o, (int)x + 1); v = v_num(i < o->n ? numAt(o, i) : 0); } }
        else if (*n == 'c') v = v_num(lf ? 1 : N->nch);
        else { double x = evn(e->args.v[1], env); if (lf) v = v_num(x < 1); else { int i = x < 0 ? 0 : x >= N->last ? N->nch : kidAt(r.w, r.n, (int)x + 1); v = v_num(i < N->nch ? r.w->n[N->ch[i]].num : 0); } }
    }
    free(path); return v;
}

/* ---------- NeuronPlus (nplus.c) 가 쓰는 것 — JwDoc = Jw · 칸의 이름은 jb_in 으로 만든 것 ---------- */
#define W_(d) ((Jw *)(d))
JwDoc *jwx_doc(Node *a, Env *env, char kind, const char *fn) {   /* 문서의 id → 문서 · kind: n 새로 (있으면 비움) · a 더하기 (없으면 만듦) · m 있어야 함 */
    char *id = idArg(a, env); Jw *w = find(id);
    if (kind == 'n') { Jw nw; jwInit(&nw); swapIn(id, &nw); w = find(id); }
    else if (w && w->op) RT(a, "%s: '%s' 은(는) openJWST 로 연 문서라 읽기만 합니다 — 큰 파일은 nup.markFile(\"파일.jwst\", \"새 파일.jwst\", \"lang, base\") 로 새 파일에 적습니다", fn, id);
    else if (!w && kind == 'm') RT(a, "%s: JWST '%s' 이(가) 없습니다 (먼저 nup.split 이나 jaw.loadJWST)", fn, id);
    else if (!w) w = slotFor(id);
    free(id); return (JwDoc *)w;
}
JwDoc *jwx_tmp(void) { Jw *w = jb_alloc(sizeof(Jw)); jwInit(w); w->id = "nup"; return (JwDoc *)w; }   /* 이름 없는 문서 (항목 하나를 만들어 쓰는 데) */
void jwx_reset(JwDoc *d, int last) { wipe(W_(d), 0); W_(d)->an = W_(d)->dead = 0; W_(d)->n[0].last = last; }
int jwx_nkids(JwDoc *d, int k) { return W_(d)->n[k].nch; }
int jwx_kid(JwDoc *d, int k, int i) { return W_(d)->n[k].ch[i]; }
int jwx_has(JwDoc *d, int k) { return W_(d)->n[k].v0 >= 0; }   /* 칸이 하나라도 있나 */
JwDoc *jwx_at(const char *path, Node *a, int *k, int *par) {   /* "문서/1/2/3" → 문서와 소켓 (openJWST 로 연 문서면 그 항목) · *par = 바깥 소켓 (0 = 문서) */
    At r = at(path, a); if (r.miss) RT(a, "\"%s\": %s", path, r.miss); if (r.cell >= 0 || !r.n) RT(a, "\"%s\" 은(는) 어절 소켓의 자리가 아닙니다 (예: \"문서/1/1/3\")", path);
    *k = r.n; *par = r.w->n[r.n].par; return (JwDoc *)r.w;
}
int jwx_add(JwDoc *d, int k) { return newKid(W_(d), k, W_(d)->n[k].last + 1); }
const char *jwx_get(JwDoc *d, int k, const char *name) { Jw *w = W_(d); int c = cellOf(w, k, fieldOf(w, name)); return c < 0 ? NULL : SV(w, c); }   /* 다음 jwx_put 까지만 쓸 수 있음 */
void jwx_put(JwDoc *d, int k, const char *name, const char *v, int front, Node *c) {   /* front = 소켓의 첫 칸으로 (문장의 l) */
    Jw *w = W_(d); int f = fieldOf(w, name), x = cellOf(w, k, f); if (f < 0) f = newField(w, name);
    if (w->f[f].ty && w->f[f].ty != TY_STRING) RT(c, "JWST '%s' 의 '%s' 칸은 typeSet 에서 %s 로 고정되어 있어 글자 (\"%s\") 를 적을 수 없습니다", w->id, w->f[f].name, ty_name(w->f[f].ty), v);
    if (w->an + strlen(v) > 4000000000u) RT(c, "JWST 하나에 담는 글은 4 GB 까지입니다 — 나눠 담으십시오");
    w->f[f].used = 1; unsigned s = putS(w, v, strlen(v)); if (x >= 0) { w->dead += strlen(SV(w, x)) + 1; w->v[x].s = s; return; }
    putCell(w, k, f, s); JwN *n = &w->n[k];
    if (front && n->v0 != n->v1) { int e = n->v1, p = n->v0; if (w->v[p].f == w->idf) { if (w->v[p].nx == e) return; } while (w->v[p].nx != e) p = w->v[p].nx; w->v[p].nx = -1; n->v1 = p; if (w->v[n->v0].f == w->idf) { w->v[e].nx = w->v[n->v0].nx; w->v[n->v0].nx = e; } else { w->v[e].nx = n->v0; n->v0 = e; } }
}
void jwx_cut(JwDoc *d, int k, const char *name) { Jw *w = W_(d); int c = cellOf(w, k, fieldOf(w, name)); if (c >= 0) cutCell(w, k, c); }
void jwx_done(JwDoc *d) { squeeze(W_(d)); }
/* 파일을 항목 하나씩 읽기 */
JwDoc *jwx_open(const char *path, Node *c, Env *env) { Jw *w = jb_alloc(sizeof(Jw)); *w = scanOpen(path, path, c, env); return (JwDoc *)w; }
int jwx_count(JwDoc *d) { return W_(d)->op->n; }
int jwx_last(JwDoc *d) { return W_(d)->op->last; }
JwDoc *jwx_item(JwDoc *d, int i, Node *c) { return (JwDoc *)item(W_(d), i, c); }
void jwx_free(JwDoc *d) { drop(W_(d)); free(d); }
/* 글자로 읽기 (CSV) */
void *jwx_src(const char *path, Node *c) { Rd *r = jb_calloc(sizeof(Rd)); r->o = srcOpen(path, c); r->line = 1; char b[3]; if (srcRead(r->o, 0, b, 3) == 3 && !memcmp(b, "\xEF\xBB\xBF", 3)) r->off = 3; return r; }
int jwx_getc(void *r) { return nx((Rd *)r); }
int jwx_line(void *r) { return ((Rd *)r)->line; }
int jwx_peek(void *r) { return pk((Rd *)r); }
void jwx_rewind(void *q) { Rd *r = q; char b[3]; r->i = r->n = 0; r->line = 1; r->off = srcRead(r->o, 0, b, 3) == 3 && !memcmp(b, "\xEF\xBB\xBF", 3) ? 3 : 0; }
void jwx_srcEnd(void *q) { Rd *r = q; Jw w; jwInit(&w); w.op = r->o; drop(&w); free(r); }
/* 항목 하나씩 쓰기: 디스크에 바로 (다 쓰면 이름을 바꿈) · 디스크에 쓸 수 없으면 (웹) 메모리에 모음 */
struct JwOut { OutF *f; JB_ b; int ex, any; };
#define FLUSH(o) do { if ((o)->f && (o)->b.n > 1 << 16) { rt_out_put((o)->f, (o)->b.s, (o)->b.n); (o)->b.n = 0; } } while (0)
JwOut *jwx_wopen(const char *path, JwDoc *like, Node *a) {
    JwOut *o = jb_calloc(sizeof *o); o->f = rt_out_open(path); if (!o->f) RT(a, "'%s' 에는 쓸 수 없습니다", path);
    bs(&o->b, ""); if (like) wrHead(&o->b, W_(like), 0); bs(&o->b, "data{"); return o;
}
void jwx_wput(JwOut *o, JwDoc *d) {   /* 문서의 맨 바깥 소켓들을 */
    Jw *w = W_(d); JB_ *nm = names(w);
    for (int i = 0; i < w->n[0].nch; i++) { int c = w->n[0].ch[i]; if (o->any++) bs(&o->b, ";\n"); wrKid(&o->b, w, c, nm, 0, 1, o->ex, 1); o->ex = w->n[c].num; }
    for (int i = 0; i < w->nf; i++) free(nm[i].s); free(nm); FLUSH(o);
}
int jwx_wend(JwOut *o, int last) {   /* 1 = 됨 · 0 = 끝까지 못 씀 (디스크가 가득 …) */
    char t[24]; if (last > o->ex) { snprintf(t, sizeof t, "%s%d/", o->any ? ";\n" : "", last); bs(&o->b, t); } bs(&o->b, "}\n");
    rt_out_put(o->f, o->b.s, o->b.n); int ok = rt_out_done(o->f); free(o->b.s); free(o); return ok;
}
