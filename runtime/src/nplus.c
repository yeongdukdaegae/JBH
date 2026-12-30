/* NeuronPlus — 언어 분석 (0.11.1 · Use NeuronPlus call nup;) · 설계와 잰 값: docs/design/NeuronPlus-lang.md
 *   글을 JWST 소켓 (항목 → 문장 → 어절) 으로 나누고, 단계마다 칸을 하나씩 더함:
 *     어절 w 낱말 · p 앞 부호 · e 뒤 부호 (있을 때만) · b 바탕꼴 (w 와 다를 때만) · l 말 (문장과 다를 때만)      문장 l 말 (모르면 적지 않음)
 *   nup.split("t", 글) · addSplit · splitFile(csv, 열, 새 파일) · mark("t", "lang, base"[, "again"]) · markFile(파일, 새 파일, 단계[, "again"]) · addWord("고양이, …") · 식 nup.lang(글)
 *   주어 · 동사 · 목적어 (nup.subject · verb · object · part · clauseCount · addVerbs · addAdjectives) 는 text/role.c
 *   낱말의 종류를 배우는 명령 (setWordModel · loadWords · addTexts · train · markKind …) 은 text/kind.c
 *   이미 있는 칸은 그대로 두고 (이어서 할 수 있음) "again" 이면 l · b 를 다시 적음 · 모르는 칸은 건드리지 않음
 *   ...File 은 항목 하나씩 읽고 써서 파일의 크기와 관계없이 메모리가 일정함 */
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "text/sent.c"
static int role_query(Node *e, Env *env, Value *out);   /* text/role.c — 주어 · 동사 · 목적어 (맨 끝에서 포함: write.c 의 동사 표를 씀) */
static int role_stmt(Node *c, Env *env);
#include "text/lang.c"
#include "text/ko.c"

static const char *Fw, *Fp, *Fe, *Fl, *Fb, *Fx;   /* 칸의 이름 (nup.setNames 로 바꿈) · x = 되묻는 파일의 보기 문장 */
static void init(void) { if (Fw) return; langInit(); Fp = jb_in("p"); Fe = jb_in("e"); Fl = jb_in("l"); Fb = jb_in("b"); Fx = jb_in("x"); Fw = jb_in("w"); }
static U *decode(const char *s, int *n) { U *t = jb_alloc(sizeof(U) * (strlen(s) + 1)); *n = 0; for (const unsigned char *p = (const unsigned char *)s; *p; ) p += sjDec(p, &t[(*n)++]); return t; }

/* ---------- 나누기 ---------- */
static void putU(JwDoc *d, int k, const char *f, const U *t, int n, Node *c) {
    char b[256], *o = n < 60 ? b : jb_alloc((size_t)n * 4 + 1); int m = 0; for (int i = 0; i < n; i++) m += sjEnc(t[i], o + m); o[m] = 0;
    jwx_put(d, k, f, o, 0, c); if (o != b) free(o);
}
static void splitInto(JwDoc *d, const char *s, Node *c) {   /* 글 → 항목 하나 (글이 없으면 빈 항목 {}) */
    int n, item = jwx_add(d, 0); U *t = decode(s, &n); SjW *W = jb_alloc(sizeof(SjW) * (size_t)(n + 1)); int nw = sjWords(t, n, W);
    for (int k = 0, e; k < nw; k = e + 1) {
        e = sjLast(t, W, k, nw); int st = jwx_add(d, item);
        for (int q = k; q <= e; q++) {
            SjW *w = &W[q]; int x = jwx_add(d, st); putU(d, x, Fw, t + w->ws, w->we - w->ws, c);
            if (w->ws > w->a) putU(d, x, Fp, t + w->a, w->ws - w->a, c); if (w->z > w->we) putU(d, x, Fe, t + w->we, w->z - w->we, c);
        }
    }
    free(W); free(t);
}

/* ---------- 칸 더하기 ---------- */
enum { DO_LANG = 1, DO_BASE = 2, AGAIN = 4 };
const char *nup_steps(const char *s, int *on) {   /* "lang, base" → 비트 · 모르는 단계면 그 낱말 (검사기도 씀) */
    static char bad[48]; *on = 0;
    for (;;) {
        while (*s == ' ' || *s == ',' || *s == '\n' || *s == '\t' || *s == '\r') s++;
        if (!*s) break;
        size_t n = strcspn(s, " ,\n\t\r"); if (n == 4 && !strncmp(s, "lang", 4)) *on |= DO_LANG; else if (n == 4 && !strncmp(s, "base", 4)) *on |= DO_BASE; else { snprintf(bad, sizeof bad, "%.*s", (int)(n > 40 ? 40 : n), s); return bad; }
        s += n;
    }
    bad[0] = 0; return *on ? NULL : bad;
}
typedef struct { int k, self, l; } Sent;   /* k = 문장 소켓 · self = 어절 하나가 곧 문장 (묶지 않은 어절) · l = 말 */
typedef struct { Sent *v; int n, cap; } Sents;
static void sentAdd(Sents *S, int k, int self) { if (S->n == S->cap) { S->cap = S->cap ? S->cap * 2 : 32; S->v = jb_realloc(S->v, sizeof(Sent) * (size_t)S->cap); } S->v[S->n].k = k; S->v[S->n].self = self; S->v[S->n++].l = L_NO; }
static void findSents(JwDoc *d, int k, Sents *S) {   /* 어절 (w 칸) 을 담은 소켓 = 문장 — 세 겹이 아닌 문서도 됨 */
    if (jwx_get(d, k, Fw)) { sentAdd(S, k, 1); return; }
    int n = jwx_nkids(d, k), any = 0; for (int i = 0; i < n && !any; i++) any = jwx_get(d, jwx_kid(d, k, i), Fw) != NULL;
    if (any) sentAdd(S, k, 0);
    for (int i = 0; i < n; i++) { int c = jwx_kid(d, k, i); if (!any || !jwx_get(d, c, Fw)) findSents(d, c, S); }
}
static int nWords(JwDoc *d, const Sent *s) { return s->self ? 1 : jwx_nkids(d, s->k); }
static int wordAt(JwDoc *d, const Sent *s, int i) { return s->self ? s->k : jwx_kid(d, s->k, i); }   /* w 칸이 없을 수도 있음 */
static int langCode(const char *s) { if (s && *s) for (int i = 1; i < L_N; i++) if (!strcmp(LNAME[i], s)) return i; return L_NO; }

typedef struct { int cnt[L_N], let[L_N], first[L_N], n; LangS lat; } Vote;
static int voteAdd(Vote *v, const U *w, int n) {
    int let, g = wordLang(w, n, &let); if (!g) return g;
    if (!v->cnt[g]) v->first[g] = v->n; v->cnt[g]++; v->let[g] += let; v->n++; if (g == L_LAT) langAdd(&v->lat, w, n); return g;
}
static void voteJoin(Vote *v, int a, int b) { if (!v->cnt[a] || !v->cnt[b]) return; v->cnt[a] += v->cnt[b]; v->let[a] += v->let[b]; if (v->first[b] < v->first[a]) v->first[a] = v->first[b]; v->cnt[b] = 0; }
static int voteBest(Vote *v) {   /* 어절이 많은 말 → 글자가 많은 말 → 먼저 나온 말 */
    voteJoin(v, L_JA, L_ZH); voteJoin(v, L_UK, L_RU); voteJoin(v, L_FA, L_AR);
    int b = L_NO; for (int g = 1; g < L_N; g++) if (v->cnt[g] && (!b || v->cnt[g] > v->cnt[b] || (v->cnt[g] == v->cnt[b] && (v->let[g] > v->let[b] || (v->let[g] == v->let[b] && v->first[g] < v->first[b]))))) b = g;
    return b == L_LAT ? langBest(&v->lat) : b;
}
static int sameAs(int g, int s) { return g == s || (g == L_ZH && (s == L_KO || s == L_JA)) || (g == L_RU && s == L_UK) || (g == L_AR && s == L_FA) || (g == L_LAT); }   /* 어절에 따로 적지 않음 (라틴 글자 낱말 하나로는 어느 말인지 못 믿음) */
static void doLang(JwDoc *d, Sents *S, int again, Node *c) {
    int one = 0, mix = 0; unsigned char *todo = jb_calloc((size_t)S->n + 1);
    for (int i = 0; i < S->n; i++) {
        Sent *s = &S->v[i]; int nw = nWords(d, s); const char *had = again ? NULL : jwx_get(d, s->k, Fl);
        if (had) s->l = langCode(had);
        else {
            Vote v = {{0}}; unsigned char *g = jb_calloc((size_t)nw + 1); todo[i] = 1;
            for (int q = 0; q < nw; q++) { int x = wordAt(d, s, q), n; const char *w = jwx_get(d, x, Fw); if (!w) continue; if (again) { U *t = decode(w, &n); g[q] = (unsigned char)voteAdd(&v, t, n); free(t); jwx_cut(d, x, Fl); } else { U *t = decode(w, &n); g[q] = (unsigned char)voteAdd(&v, t, n); free(t); } }
            if (again && !s->self) jwx_cut(d, s->k, Fl);
            s->l = voteBest(&v);
            if (!s->self) for (int q = 0; q < nw; q++) if (g[q] && !sameAs(g[q], s->l)) { int x = wordAt(d, s, q); if (!jwx_get(d, x, Fl)) jwx_put(d, x, Fl, LNAME[g[q]], 0, c); }
            free(g);
        }
        if (s->l >= L_EN && s->l < L_LAT) { if (one && one != s->l) mix = 1; one = s->l; }
    }
    for (int i = 0; i < S->n; i++) {   /* 짧거나 애매한 문장: 같은 항목의 다른 라틴 글자 문장이 모두 한 말이면 그 말 */
        Sent *s = &S->v[i]; if (!todo[i]) continue; if (s->l == L_LAT && one && !mix) s->l = one;
        if (*LNAME[s->l]) jwx_put(d, s->k, Fl, LNAME[s->l], !s->self, c);
    }
    free(todo);
}
static void doBase(JwDoc *d, Sents *S, int again, Node *c) {
    size_t cap = 256; char *o = jb_alloc(cap);
    for (int i = 0; i < S->n; i++) {
        Sent *s = &S->v[i]; int l = langCode(jwx_get(d, s->k, Fl)), nw = nWords(d, s);
        for (int q = 0; q < nw; q++) {
            int x = wordAt(d, s, q); if (again) jwx_cut(d, x, Fb); else if (jwx_get(d, x, Fb)) continue;
            const char *w = jwx_get(d, x, Fw); if (!w) continue; size_t n = strlen(w); if (n + 8 > cap) { cap = n * 2 + 8; o = jb_realloc(o, cap); }
            if (baseOf(w, l, o, cap)) jwx_put(d, x, Fb, o, 0, c);
        }
    }
    free(o);
}
static void markItem(JwDoc *d, int k, int on, Sents *S, Node *c) { S->n = 0; findSents(d, k, S); if (on & DO_LANG) doLang(d, S, on & AGAIN, c); if (on & DO_BASE) doBase(d, S, on & AGAIN, c); }
static int stepsArg(Node *c, int at, Env *env) {
    char *s = evs(c->args.v[at], env); int on; const char *bad = nup_steps(s, &on);
    if (bad) RT(c->args.v[at], *bad ? "%s: 단계 \"%s\" 을(를) 모릅니다 (쓸 수 있는 단계: lang · base)" : "%s: 단계가 비어 있습니다%s (예: \"lang, base\")", c->name, bad);
    free(s); if (c->args.n > at + 1) { s = evs(c->args.v[at + 1], env); if (strcmp(s, "again")) RT(c->args.v[at + 1], "%s 의 끝 값은 \"again\" 뿐입니다 (받은 값: \"%s\")", c->name, s); on |= AGAIN; free(s); }
    return on;
}

/* ---------- 파일 ---------- */
static char *pathArg(Node *c, int i, Env *env, int jw) {
    char *raw = evs(c->args.v[i], env), *p = path_resolve(raw, c->file); size_t n = p ? strlen(p) : 0;
    if (!p || !n) RT(c->args.v[i], "%s: 경로 \"%s\" 을(를) 쓸 수 없습니다", c->name, raw);
    if (jw && (n < 6 || strcmp(p + n - 5, ".jwst"))) RT(c->args.v[i], "%s: 이 경로는 이름.jwst 형태여야 합니다 (받은 값: \"%s\")", c->name, raw);
    free(raw); return p;
}
typedef struct { char *s; size_t n, cap; size_t *at; int nf, cf; } Csv;   /* 한 줄의 칸들 (\0 으로 끝남) */
static void csvCh(Csv *r, int ch) { if (r->n + 1 >= r->cap) { r->cap = r->cap ? r->cap * 2 : 1024; r->s = jb_realloc(r->s, r->cap); } r->s[r->n++] = (char)ch; }
static void csvField(Csv *r) { if (r->nf == r->cf) { r->cf = r->cf ? r->cf * 2 : 16; r->at = jb_realloc(r->at, sizeof(size_t) * (size_t)r->cf); } r->at[r->nf++] = r->n; }
static int csvRow(void *in, int sep, Csv *r, Node *c) {   /* 1 = 한 줄 읽음 (빈 줄은 건너뜀) · 0 = 끝 · " 는 칸의 첫 글자일 때만 묶음 (그 안의 "" = ") */
    for (;;) {
        r->n = 0; r->nf = 0; int ch = jwx_getc(in), any = 0; if (ch < 0) return 0;
        for (csvField(r); ; ch = jwx_getc(in)) {
            if (ch == '"' && r->n == r->at[r->nf - 1]) {
                int l0 = jwx_line(in); any = 1;
                for (;;) { ch = jwx_getc(in); if (ch < 0) RT(c->args.v[0], "%s: %d번째 줄에서 연 따옴표 (\") 가 닫히지 않았습니다", c->name, l0); if (ch == '"') { if (jwx_peek(in) == '"') jwx_getc(in); else break; } csvCh(r, ch ? ch : ' '); }
                ch = jwx_getc(in);
            }
            if (ch < 0 || ch == '\n' || ch == '\r') { if (ch == '\r' && jwx_peek(in) == '\n') jwx_getc(in); break; }
            if (ch == sep) { csvCh(r, 0); csvField(r); any = 1; continue; }
            csvCh(r, ch ? ch : ' '); any = 1;
        }
        csvCh(r, 0); if (any) return 1;
    }
}
static int csvSep(void *in) {   /* 첫 줄에서 , ; 탭 중 가장 많은 것 (Neuron 의 loadCsv 와 같음) */
    int q = 0, c, n[3] = {0}; while ((c = jwx_getc(in)) >= 0 && (q || (c != '\n' && c != '\r'))) { if (c == '"') q = !q; else if (!q) { n[0] += c == ','; n[1] += c == ';'; n[2] += c == '\t'; } }
    jwx_rewind(in); return n[2] > n[0] && n[2] >= n[1] ? '\t' : n[1] > n[0] ? ';' : ',';
}
static int csvCol(void *src, int sep, Csv *r, const Value *col, const char *in, Node *c, int at) {   /* 열의 자리 (0 부터) · 이름이면 머리줄을 읽고, 번호면 첫 줄도 글 */
    if (col->k != V_STR && !(col->k == V_NUM && col->u.n >= 1 && col->u.n == (int)col->u.n)) RT(c->args.v[at], "%s 의 열은 머리줄의 이름 (글자) 이나 열 번호 (1 부터) 입니다", c->name);
    if (col->k == V_NUM) return (int)col->u.n - 1; int f = -1;
    if (!csvRow(src, sep, r, c)) RT(c, "%s: '%s' 이(가) 비어 있습니다", c->name, in);
    for (int i = 0; i < r->nf && f < 0; i++) { char *h = r->s + r->at[i]; while (*h == ' ') h++; size_t n = strlen(h); while (n && h[n - 1] == ' ') n--; if (n == strlen(col->u.s) && !strncmp(h, col->u.s, n)) f = i; }
    if (f < 0) RT(c->args.v[at], "%s: 머리줄에 '%s' 열이 없습니다 (첫 줄의 열: %d개 — 첫 열 '%.60s')", c->name, col->u.s, r->nf, r->s + r->at[0]);
    return f;
}
static void splitFile(Node *c, Env *env) {
    char *in = pathArg(c, 0, env, 0), *out = pathArg(c, 2, env, 1); if (!strcmp(in, out)) RT(c->args.v[2], "splitFile: 읽는 파일과 다른 이름으로 씁니다");
    Value col = ev(c->args.v[1], env); void *src = jwx_src(in, c); int sep = csvSep(src), items = 0, miss = 0; Csv r = {0}; int f = csvCol(src, sep, &r, &col, in, c, 1);
    JwOut *o = jwx_wopen(out, NULL, c->args.v[2]); JwDoc *d = jwx_tmp();
    while (csvRow(src, sep, &r, c)) {
        jwx_reset(d, items++); if (f >= r.nf) miss++;
        splitInto(d, f < r.nf ? r.s + r.at[f] : "", c); jwx_wput(o, d);
    }
    if (!jwx_wend(o, items)) RT(c->args.v[2], "splitFile: '%s' 을(를) 끝까지 쓰지 못했습니다 (디스크의 남은 자리를 보십시오)", out);
    if (miss) { printf("⚠ nup.splitFile: %d줄은 그 열이 없어 빈 항목으로 둠\n", miss); fflush(stdout); }
    rt_sys("💾 %s ← %s (항목 %d개)", out, in, items); jwx_srcEnd(src); jwx_free(d); free(r.s); free(r.at); v_free(&col); free(in); free(out);
}
static int anyCell(JwDoc *d, int k) { if (jwx_has(d, k)) return 1; for (int i = 0; i < jwx_nkids(d, k); i++) if (anyCell(d, jwx_kid(d, k, i))) return 1; return 0; }
static void markFile(Node *c, Env *env) {
    char *in = pathArg(c, 0, env, 1), *out = pathArg(c, 1, env, 1); int on = stepsArg(c, 2, env); if (!strcmp(in, out)) RT(c->args.v[1], "markFile: 읽는 파일과 다른 이름으로 씁니다 (쓰는 동안 읽고 있어야 함)");
    JwDoc *d = jwx_open(in, c, env); JwOut *o = jwx_wopen(out, d, c->args.v[1]); Sents S = {0}; int n = jwx_count(d), any = 0, cell = 0;
    for (int i = 0; i < n; i++) { JwDoc *m = jwx_item(d, i, c); markItem(m, jwx_kid(m, 0, 0), on, &S, c); any |= S.n; if (!any && !cell) cell = anyCell(m, 0); jwx_wput(o, m); }
    if (!any && cell) { printf("⚠ nup.markFile: %s 에 낱말 칸 '%s' 이(가) 하나도 없어 그대로 옮겼습니다 (다른 이름으로 적었으면 nup.setNames 를 먼저)\n", in, Fw); fflush(stdout); }
    if (!jwx_wend(o, jwx_last(d))) RT(c->args.v[1], "markFile: '%s' 을(를) 끝까지 쓰지 못했습니다 (디스크의 남은 자리를 보십시오)", out);
    rt_sys("💾 %s ← %s (항목 %d개)", out, in, n); jwx_free(d); free(S.v); free(in); free(out);
}

#include "text/kind.c"

int nup_stmt(Node *c, Env *env, int *st) {
    const char *n = c->name; init(); *st = S_OK;
    if (!strcmp(n, "split") || !strcmp(n, "addSplit")) {
        char *t = evs(c->args.v[1], env); JwDoc *d = jwx_doc(c->args.v[0], env, *n == 's' ? 'n' : 'a', n); splitInto(d, t, c); free(t); return 1;
    }
    if (!strcmp(n, "mark")) {
        JwDoc *d = jwx_doc(c->args.v[0], env, 'm', n); int on = stepsArg(c, 1, env); Sents S = {0}; int any = 0;
        for (int i = 0; i < jwx_nkids(d, 0); i++) { markItem(d, jwx_kid(d, 0, i), on, &S, c); any |= S.n; }
        if (!any && anyCell(d, 0)) RT(c, "mark: 이 문서에는 낱말 칸 '%s' 이(가) 없습니다 — 다른 이름으로 적었으면 nup.setNames(\"word=이름\"); 을 먼저 부르십시오", Fw);
        jwx_done(d); free(S.v); return 1;
    }
    if (!strcmp(n, "splitFile")) { splitFile(c, env); return 1; }
    if (!strcmp(n, "markFile")) { markFile(c, env); return 1; }
    if (!strcmp(n, "addWord")) { char *s = evs(c->args.v[0], env); if (!addWords(s)) RT(c->args.v[0], "addWord 에 낱말이 없습니다 (예: \"고양이, 떡볶이\")"); free(s); return 1; }
    if (role_stmt(c, env)) return 1;
    return kind_stmt(c, env);
}
Value nup_query(Node *e, Env *env) {   /* nup.lang(글) → "en" · "ko" … · 모르면 "" (글 전체를 문장 하나로 봄) · 나머지 값은 text/kind.c */
    init(); Value rv; if (role_query(e, env, &rv)) return rv; if (strcmp(e->name, "lang")) return kind_query(e, env); char *s = evs(e->args.v[0], env); int n; U *t = decode(s, &n); SjW *W = jb_alloc(sizeof(SjW) * (size_t)(n + 1)); int nw = sjWords(t, n, W); Vote v = {{0}};
    for (int i = 0; i < nw; i++) voteAdd(&v, t + W[i].ws, W[i].we - W[i].ws);
    int b = voteBest(&v); free(W); free(t); free(s); return v_str(LNAME[b]);
}
#include "text/write.c"
#include "text/role.c"
