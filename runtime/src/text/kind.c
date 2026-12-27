/* text/kind.c — 낱말의 종류를 배움 (0.11.1 · nplus.c 가 포함하는 조각) · 설계와 잰 값: docs/design/NeuronPlus-lang.md 10 절
 *   사용자가 주는 것: 종류마다 보기 낱말 (loadWords · addWords) + 읽힐 글 (addTexts). 문장에 답을 달 필요는 없음
 *   배우기: ① 글에서 낱말마다 앞뒤 낱말을 셈 → PPMI → 차원 줄이기 (무작위 부분공간 반복) = 낱말의 숫자 줄 (비슷하게 쓰이면 비슷한 줄)
 *          ② 보기 낱말이 나온 문장마다 [낱말의 줄 · 앞 · 뒤 낱말들의 줄 · 꼴] → 로지스틱 (종류 여럿 · L-BFGS)
 *             같은 문장을 낱말의 줄을 지우고 한 번 더 넣음 = 처음 보는 낱말을 만나는 연습
 *          ③ 문장 없이 물을 때 (kindOf · askWords) 쓰는 로지스틱은 낱말의 줄만으로 따로
 *   난수는 자체 xorshift (setSeed · 기본 1) · 여러 코어로 나눠도 줄마다 따로 셈하므로 결과가 같음 */
#include <math.h>
enum { SH = 9, PERW = 50, KEEPW = 400, MAXV = 20000, MAXEX = 6000 };

typedef struct { char *w; int k; double n; } LW;                       /* 보기 낱말 · 종류 · 무게 */
typedef struct { char **s; int *cnt, *low; int n, cap; int *h; int hc; } Voc;   /* 글에 나온 모든 낱말 (작은 글자) */
typedef struct {
    const char *name, *cell, *cellp; int lang;
    char **kind; int nk;                                               /* 종류의 이름 ("-" = 어느 것도 아님) */
    LW *lw; int nlw, clw; char **cx; int ncx;                          /* cx = 둘레만 보는 낱말 */
    int ctx, size, minc; double sure; uint64_t seed;
    unsigned *tok; size_t nt, ct; int ntext, nsent, nword; Voc all;    /* 글: (낱말 번호 << 1 | 큰 글자) + 2 · 0 = 문장 끝 · 1 = 항목 끝 */
    int vecOK, trained;                                                /* 숫자 줄이 지금의 글 · 설정과 맞나 · 배웠나 */
    int dim, V, tk; float *X; unsigned char *vf; Voc v; char **tkind;  /* 배운 것: 낱말 V 개 × dim (큰 줄부터 흔한 차례) · vf 1 = 작은 글자로도 쓰임 · tk = 배운 종류 수 */
    float *W, *W2;                                                     /* 종류 × (칸 + 1) · 문장으로 / 낱말만으로 */
    int cvOK; double m[6]; char **mix; double *mixp; int nmix;         /* metric 의 값 (물을 때 한 번 셈) */
} Nm;
enum { M_KNOWN, M_UNSEEN, M_WORD, M_ANS, M_SURE, M_FOUND };
static Nm **NMS; static int NNM;
static const char *Fx;   /* 되묻는 파일의 보기 문장 칸 */

/* ---------- 작은 것들 ---------- */
static uint64_t kRng; static double kRnd(void) { kRng ^= kRng >> 12; kRng ^= kRng << 25; kRng ^= kRng >> 27; return (double)((kRng * 2685821657736338717ULL) >> 11) / 9007199254740992.0; }
static double kGauss(void) { double u = kRnd(), v = kRnd(); if (u < 1e-300) u = 1e-300; return sqrt(-2 * log(u)) * cos(6.283185307179586 * v); }
static void kShuf(int *v, int n) { for (int i = n - 1; i > 0; i--) { int j = (int)(kRnd() * (i + 1)); if (j > i) j = i; int t = v[i]; v[i] = v[j]; v[j] = t; } }
static unsigned kHash(const char *s) { unsigned h = 2166136261u; while (*s) h = (h ^ (unsigned char)*s++) * 16777619u; return h ^ h >> 15; }
static int vocAt(const Voc *v, const char *s) { if (!v->hc) return -1; for (unsigned h = kHash(s) & (unsigned)(v->hc - 1); v->h[h]; h = (h + 1) & (unsigned)(v->hc - 1)) if (!strcmp(v->s[v->h[h] - 1], s)) return v->h[h] - 1; return -1; }
static int vocAdd(Voc *v, const char *s) {
    int i = vocAt(v, s); if (i >= 0) return i;
    if (v->n == v->cap) { v->cap = v->cap ? v->cap * 2 : 1024; v->s = jb_realloc(v->s, sizeof(char *) * (size_t)v->cap); v->cnt = jb_realloc(v->cnt, sizeof(int) * (size_t)v->cap); v->low = jb_realloc(v->low, sizeof(int) * (size_t)v->cap); }
    v->s[v->n] = jb_strdup(s); v->cnt[v->n] = v->low[v->n] = 0; v->n++;
    if (v->n * 2 > v->hc) { v->hc = v->hc ? v->hc * 2 : 4096; free(v->h); v->h = jb_calloc(sizeof(int) * (size_t)v->hc); for (int k = 0; k < v->n; k++) { unsigned h = kHash(v->s[k]) & (unsigned)(v->hc - 1); while (v->h[h]) h = (h + 1) & (unsigned)(v->hc - 1); v->h[h] = k + 1; } }
    else { unsigned h = kHash(s) & (unsigned)(v->hc - 1); while (v->h[h]) h = (h + 1) & (unsigned)(v->hc - 1); v->h[h] = v->n; }
    return v->n - 1;
}
static void vocFree(Voc *v) { for (int i = 0; i < v->n; i++) free(v->s[i]); free(v->s); free(v->cnt); free(v->low); free(v->h); memset(v, 0, sizeof *v); }
/* 견줄 꼴: 작은 글자 · ’ → ' · 글자가 하나도 없으면 (숫자 · 부호) NULL · *cap = 큰 글자로 시작 · *g = 글자 종류 */
static char *keyOf(const char *w, int *cap, int *g) {
    int n, let; U *t = decode(w, &n); *g = wordLang(t, n, &let); if (cap) *cap = n && sjCase(t[0]) > 0; char *o = NULL;
    if (*g) { o = jb_alloc((size_t)n * 4 + 1); int m = 0; for (int i = 0; i < n; i++) m += sjEnc(t[i] == 0x2019 ? '\'' : lowU(t[i]), o + m); o[m] = 0; }
    free(t); return o;
}
static Nm *nmFind(const char *s) { for (int i = 0; i < NNM; i++) if (!strcmp(NMS[i]->name, s)) return NMS[i]; return NULL; }
static Nm *nmArg(Node *c, int at, Env *env) {
    char *s = evs(c->args.v[at], env); Nm *m = nmFind(s); if (!m) RT(c->args.v[at], "%s: 낱말 모델 '%s' 이(가) 없습니다 (먼저 nup.setWordModel(\"%s\", \"en\"); 이나 nup.importModel)", c->name, s, s); free(s); return m;
}
static Nm *nmReady(Node *c, Env *env) { Nm *m = nmArg(c, 0, env); if (!m->trained) RT(c, "%s: 모델 '%s' 은(는) 아직 배우지 않았습니다 (먼저 nup.train(\"%s\");)", c->name, m->name, m->name); return m; }
static void freeTrained(Nm *m) { free(m->X); free(m->vf); vocFree(&m->v); m->X = NULL; m->vf = NULL; m->V = 0; m->vecOK = 0; }
static void freeW(Nm *m) {
    free(m->W); free(m->W2); m->W = m->W2 = NULL; for (int i = 0; i < m->tk; i++) free(m->tkind[i]); free(m->tkind); m->tkind = NULL; m->tk = 0; m->trained = m->cvOK = 0;
    for (int i = 0; i < m->nmix; i++) free(m->mix[i]); free(m->mix); free(m->mixp); m->mix = NULL; m->mixp = NULL; m->nmix = 0;
}
static Nm *nmNew(const char *name) {
    Nm *m = nmFind(name); const char *nm = jb_in(name);
    if (m) { freeW(m); freeTrained(m); vocFree(&m->all); free(m->tok); for (int i = 0; i < m->nk; i++) free(m->kind[i]); free(m->kind); for (int i = 0; i < m->nlw; i++) free(m->lw[i].w); free(m->lw); for (int i = 0; i < m->ncx; i++) free(m->cx[i]); free(m->cx); }
    else { m = jb_alloc(sizeof *m); NMS = jb_realloc(NMS, sizeof(Nm *) * (size_t)(NNM + 1)); NMS[NNM++] = m; }
    memset(m, 0, sizeof *m); m->name = nm; m->cell = jb_in("k"); m->cellp = jb_in("kp"); m->ctx = 4; m->size = 32; m->minc = 5; m->sure = 0.6; m->seed = 1; return m;
}
static int kindAdd(Nm *m, const char *s) { for (int i = 0; i < m->nk; i++) if (!strcmp(m->kind[i], s)) return i; m->kind = jb_realloc(m->kind, sizeof(char *) * (size_t)(m->nk + 1)); m->kind[m->nk] = jb_strdup(s); return m->nk++; }
static int isNone(const char *s) { return !strcmp(s, "-"); }

/* ---------- 보기 낱말 ---------- */
static int wordAdd(Nm *m, const char *w, const char *kind, double n) {   /* 1 = 넣음 · 0 = 글자가 없는 낱말 */
    int g; char *k = keyOf(w, NULL, &g); if (!k) return 0; int q = kindAdd(m, kind);
    for (int i = 0; i < m->nlw; i++) if (m->lw[i].k == q && !strcmp(m->lw[i].w, k)) { m->lw[i].n = n; free(k); return 1; }
    if (m->nlw == m->clw) { m->clw = m->clw ? m->clw * 2 : 64; m->lw = jb_realloc(m->lw, sizeof(LW) * (size_t)m->clw); }
    m->lw[m->nlw].w = k; m->lw[m->nlw].k = q; m->lw[m->nlw++].n = n; return 1;
}
static int listed(const Nm *m, const char *key, int *two) {   /* 목록에서 종류 번호 · 없으면 -1 · 두 종류에 있으면 *two = 1 */
    int k = -1; *two = 0; for (int i = 0; i < m->nlw; i++) if (!strcmp(m->lw[i].w, key)) { if (k >= 0 && k != m->lw[i].k) *two = 1; k = m->lw[i].k; } return k;
}
static int inCx(const Nm *m, const char *key) { for (int i = 0; i < m->ncx; i++) if (!strcmp(m->cx[i], key)) return 1; return 0; }
static void trimIn(char *s) { char *p = s; while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; memmove(s, p, strlen(p) + 1); size_t n = strlen(s); while (n && strchr(" \t\r\n", s[n - 1])) s[--n] = 0; }
typedef struct { int got, bad, open; } LoadN;
static void takeWords(Nm *m, JwDoc *d, int k, const char *kind, LoadN *r, Node *c) {   /* 이름이 있고 낱말 칸이 없는 소켓 = 종류 · 낱말 소켓의 종류 칸이 먼저 */
    static const char *Fid, *Fn; if (!Fid) { Fid = jb_in("id"); Fn = jb_in("n"); }
    const char *w = jwx_get(d, k, Fb); if (!w || !*w) w = jwx_get(d, k, Fw);
    if (w) {
        const char *own = jwx_get(d, k, m->cell), *ns = jwx_get(d, k, Fn); if (own) kind = own;
        char *kn = kind ? jb_strdup(kind) : NULL; if (kn) trimIn(kn); double n = 1;
        if (ns) { char *e; n = strtod(ns, &e); if (e == ns || *e || !(n > 0 && n <= 1000)) RT(c, "%s: 낱말 '%s' 의 무게 n 은 0 보다 크고 1000 이하인 숫자입니다 (받은 값: \"%s\")", c->name, w, ns); }
        if (!kn || !*kn) r->open++; else if (wordAdd(m, w, kn, n)) r->got++; else r->bad++;
        free(kn); return;
    }
    const char *id = jwx_get(d, k, Fid); char *mine = id && k ? jb_strdup(id) : NULL;
    for (int i = 0; i < jwx_nkids(d, k); i++) takeWords(m, d, jwx_kid(d, k, i), mine ? mine : kind, r, c);
    free(mine);
}
static int isJw(const char *s) { size_t n = strlen(s); return n > 5 && !strcmp(s + n - 5, ".jwst"); }
static void loadWords(Nm *m, Node *c, Env *env) {
    char *s = evs(c->args.v[1], env); LoadN r = {0};
    if (isJw(s)) { char *p = pathArg(c, 1, env, 1); JwDoc *d = jwx_open(p, c, env); int n = jwx_count(d); for (int i = 0; i < n; i++) { JwDoc *t = jwx_item(d, i, c); takeWords(m, t, jwx_kid(t, 0, 0), NULL, &r, c); } jwx_free(d); free(p); }
    else takeWords(m, jwx_doc(c->args.v[1], env, 'm', c->name), 0, NULL, &r, c);
    if (!r.got && !r.open) RT(c->args.v[1], "loadWords: '%s' 에 보기 낱말이 없습니다 — data{ #음식{ {%s:sushi} {%s:ramen} } } 처럼 #이름 이 종류입니다 (칸 이름을 바꿨으면 nup.setNames 를 먼저)", s, Fw, Fw);
    if (!r.got) { printf("⚠ nup.loadWords: '%s' 의 낱말 %d개는 모두 종류 (%s) 가 비어 있어 넣은 것이 없습니다\n", s, r.open, m->cell); fflush(stdout); }
    m->cvOK = 0; rt_sys("📚 %s → 모델 '%s' (보기 낱말 %d개%s)", s, m->name, r.got, r.open ? jb_fmt(" · 종류가 빈 낱말 %d개는 건너뜀", r.open) : ""); free(s);
}
static int eachWord(char *s, char **next) { while (*s == ' ' || *s == ',' || *s == '\n' || *s == '\t' || *s == '\r') s++; *next = s; return *s != 0; }   /* "a, b" 를 하나씩 */
static char *cutWord(char *s) { char *e = strchr(s, ','); if (e) *e++ = 0; trimIn(s); return e ? e : s + strlen(s); }

/* ---------- 읽힐 글 ---------- */
static void tokPut(Nm *m, unsigned x) { if (m->nt == m->ct) { m->ct = m->ct ? m->ct * 2 : 1 << 16; m->tok = jb_realloc(m->tok, sizeof(unsigned) * m->ct); } m->tok[m->nt++] = x; }
static int sentLang(JwDoc *d, const Sent *s) {   /* 적힌 l · 없으면 가림 */
    const char *had = jwx_get(d, s->k, Fl); if (had) return langCode(had);
    Vote v = {{0}}; int nw = nWords(d, s); for (int q = 0; q < nw; q++) { const char *w = jwx_get(d, wordAt(d, s, q), Fw); if (w) { int n; U *t = decode(w, &n); voteAdd(&v, t, n); free(t); } }
    return voteBest(&v);
}
static char *wordKey(JwDoc *d, int x, int l, int *cap) {   /* b → 규칙으로 뗀 바탕꼴 → w (작은 글자) · 없으면 NULL */
    const char *w = jwx_get(d, x, Fw), *b = jwx_get(d, x, Fb); if (!w) return NULL; int g; char o[256]; if (!b && baseOf(w, l, o, sizeof o)) b = o; return keyOf(b && *b ? b : w, cap, &g);
}
static int langOK(const Nm *m, int l, int near) { return !m->lang || l == m->lang || (near && m->lang < L_LAT && (l == L_LAT || !l)); }   /* near = 같은 항목에 그 말의 문장이 있음 → 짧은 문장도 그 말로 */
static void feedItem(Nm *m, JwDoc *d, int k, Sents *S) {
    S->n = 0; findSents(d, k, S); int near = 0, any = 0;
    if (m->lang) for (int i = 0; i < S->n; i++) { S->v[i].l = sentLang(d, &S->v[i]); near |= S->v[i].l == m->lang; }
    for (int i = 0; i < S->n; i++) {
        Sent *s = &S->v[i]; if (!langOK(m, s->l, near)) continue; int nw = nWords(d, s), had = 0;
        for (int q = 0; q < nw; q++) {
            int cap; char *w = wordKey(d, wordAt(d, s, q), m->lang ? m->lang : s->l, &cap); if (!w) continue;
            int id = vocAdd(&m->all, w); free(w); m->all.cnt[id]++; m->all.low[id] += !cap; tokPut(m, ((unsigned)id << 1 | (unsigned)cap) + 2); had = 1; m->nword++;
        }
        if (had) { tokPut(m, 0); m->nsent++; any = 1; }
    }
    if (any) { tokPut(m, 1); m->ntext++; }
}
static void addTexts(Nm *m, Node *c, Env *env) {
    char *s = evs(c->args.v[1], env); size_t n = strlen(s); int csv = n > 4 && !strcmp(s + n - 4, ".csv"), t0 = m->ntext, s0 = m->nsent, w0 = m->nword; Sents S = {0};
    if (csv != (c->args.n > 2)) RT(c->args.v[csv ? 1 : 2], csv ? "addTexts: CSV 는 글이 든 열을 셋째 값으로 적습니다 (예: nup.addTexts(\"%s\", \"%s\", \"text\");)" : "addTexts: 셋째 값 (열) 은 .csv 파일에만 씁니다", m->name, s);
    if (csv) {
        char *in = pathArg(c, 1, env, 0); Value col = ev(c->args.v[2], env); void *src = jwx_src(in, c); Csv r = {0}; int sep = csvSep(src), f = csvCol(src, sep, &r, &col, in, c, 2); JwDoc *d = jwx_tmp();
        while (csvRow(src, sep, &r, c)) if (f < r.nf) { jwx_reset(d, 0); splitInto(d, r.s + r.at[f], c); feedItem(m, d, jwx_kid(d, 0, 0), &S); }
        jwx_srcEnd(src); jwx_free(d); free(r.s); free(r.at); v_free(&col); free(in);
    } else if (isJw(s)) { char *p = pathArg(c, 1, env, 1); JwDoc *d = jwx_open(p, c, env); int k = jwx_count(d); for (int i = 0; i < k; i++) { JwDoc *t = jwx_item(d, i, c); feedItem(m, t, jwx_kid(t, 0, 0), &S); } jwx_free(d); free(p); }
    else { JwDoc *d = jwx_doc(c->args.v[1], env, 'm', c->name); for (int i = 0; i < jwx_nkids(d, 0); i++) feedItem(m, d, jwx_kid(d, 0, i), &S); }
    free(S.v); m->vecOK = 0;
    if (m->nsent == s0) RT(c->args.v[1], "addTexts: '%s' 에 쓸 문장이 없습니다%s", s, m->lang ? jb_fmt(" (모델 '%s' 은(는) \"%s\" 문장만 읽습니다 — 다른 말이면 setWordModel 의 둘째 값을 바꾸십시오)", m->name, LNAME[m->lang]) : "");
    rt_sys("📖 %s → 모델 '%s' (글 %d개 · 문장 %d개 · 낱말 %d개)", s, m->name, m->ntext - t0, m->nsent - s0, m->nword - w0); free(s);
}

/* ---------- 낱말의 숫자 줄: 둘레 세기 → PPMI → 큰 방향 몇 개 ---------- */
typedef struct { int *j; float *v; int n; } Row;
typedef struct { const int *seq; const size_t *at; const int *pos; int V, ctx, L; Row *R; double *rs, *lr, *lc; const float *Q; float *Y; int tr; } CoX;
static void coRows(void *cx, int a, int b) {   /* 낱말마다 둘레 낱말의 수 */
    CoX *x = cx; float *acc = jb_calloc(sizeof(float) * (size_t)x->V); int *hit = jb_alloc(sizeof(int) * (size_t)x->V);
    for (int i = a; i < b; i++) {
        int nh = 0; double s = 0;
        for (size_t p = x->at[i]; p < x->at[i + 1]; p++) for (int o = -x->ctx; o <= x->ctx; o++) { int j = o ? x->seq[x->pos[p] + o] : -1; if (j < 0) continue; if (!acc[j]) hit[nh++] = j; acc[j] += 1; s += 1; }
        Row *r = &x->R[i]; r->n = nh; r->j = jb_alloc(sizeof(int) * (size_t)(nh + 1)); r->v = jb_alloc(sizeof(float) * (size_t)(nh + 1)); x->rs[i] = s;
        for (int q = 0; q < nh; q++) { r->j[q] = hit[q]; r->v[q] = acc[hit[q]]; acc[hit[q]] = 0; }
    }
    free(acc); free(hit);
}
static void coLog(void *cx, int a, int b) {   /* 수 → log (n Σc / (r c)) · 어느 쪽으로도 0 이하인 것은 버림 (0.75 제곱이라 두 방향의 값이 다름) */
    CoX *x = cx; for (int i = a; i < b; i++) { Row *r = &x->R[i]; int n = 0; for (int q = 0; q < r->n; q++) { int j = r->j[q]; double v = log(r->v[q]) - x->lr[i] - x->lc[j], u = v + x->lr[i] - x->lc[i] - x->lr[j] + x->lc[j]; if (v > 0 || u > 0) { r->j[n] = j; r->v[n++] = (float)v; } } r->n = n; }
}
static void coMul(void *cx, int a, int b) {   /* Y = P Q (tr 0) · Pᵀ Q (tr 1) — 줄마다 따로라 나눠 셈해도 같음 */
    CoX *x = cx; int L = x->L;
    for (int i = a; i < b; i++) {
        float *y = x->Y + (size_t)i * L; memset(y, 0, sizeof(float) * (size_t)L); const Row *r = &x->R[i];
        for (int q = 0; q < r->n; q++) { int j = r->j[q]; float v = r->v[q]; if (x->tr) v += (float)(x->lr[i] - x->lc[i] - x->lr[j] + x->lc[j]); if (v <= 0) continue; const float *z = x->Q + (size_t)j * L; for (int l = 0; l < L; l++) y[l] += v * z[l]; }
    }
}
static void ortho(float *Y, int n, int L) {   /* 그람-슈미트 두 번 */
    for (int pass = 0; pass < 2; pass++) for (int a = 0; a < L; a++) {
        for (int b = 0; b < a; b++) { double s = 0; for (int i = 0; i < n; i++) s += (double)Y[(size_t)i * L + a] * Y[(size_t)i * L + b]; for (int i = 0; i < n; i++) Y[(size_t)i * L + a] -= (float)(s * Y[(size_t)i * L + b]); }
        double s = 0; for (int i = 0; i < n; i++) s += (double)Y[(size_t)i * L + a] * Y[(size_t)i * L + a]; s = s > 1e-20 ? 1 / sqrt(s) : 0; for (int i = 0; i < n; i++) Y[(size_t)i * L + a] = (float)(Y[(size_t)i * L + a] * s);
    }
}
static void jacobi(double *A, double *E, int n) {   /* 대칭 행렬의 고윳값 (A 의 대각) · 고유벡터 (E 의 열) */
    for (int i = 0; i < n * n; i++) E[i] = i % (n + 1) == 0;
    for (int sw = 0; sw < 60; sw++) {
        double off = 0, dg = 0; for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) if (i != j) off += A[i * n + j] * A[i * n + j]; else dg += A[i * n + i] * A[i * n + i];
        if (off <= 1e-22 * dg) break;
        for (int p = 0; p < n; p++) for (int q = p + 1; q < n; q++) {
            double apq = A[p * n + q]; if (apq == 0) continue; double th = (A[q * n + q] - A[p * n + p]) / (2 * apq), t = (th >= 0 ? 1 : -1) / (fabs(th) + sqrt(th * th + 1)), c = 1 / sqrt(t * t + 1), s = t * c;
            for (int k = 0; k < n; k++) { double x = A[k * n + p], y = A[k * n + q]; A[k * n + p] = c * x - s * y; A[k * n + q] = s * x + c * y; }
            for (int k = 0; k < n; k++) { double x = A[p * n + k], y = A[q * n + k]; A[p * n + k] = c * x - s * y; A[q * n + k] = s * x + c * y; }
            for (int k = 0; k < n; k++) { double x = E[k * n + p], y = E[k * n + q]; E[k * n + p] = c * x - s * y; E[k * n + q] = s * x + c * y; }
        }
    }
}
static const Voc *SV; static int byCnt(const void *a, const void *b) { int x = *(const int *)a, y = *(const int *)b; return SV->cnt[x] != SV->cnt[y] ? (SV->cnt[x] > SV->cnt[y] ? -1 : 1) : strcmp(SV->s[x], SV->s[y]); }
static int byDesc(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x > y ? -1 : x < y; }
static void vectors(Nm *m, Node *c) {
    freeTrained(m); Voc *A = &m->all; int *o = jb_alloc(sizeof(int) * (size_t)(A->n + 1)), V = 0; for (int i = 0; i < A->n; i++) if (A->cnt[i] >= m->minc) o[V++] = i;
    SV = A; qsort(o, (size_t)V, sizeof(int), byCnt); if (V > MAXV) V = MAXV;
    int dim = m->size, L = dim + 10; if (V < L + 2) RT(c, "train: 글이 너무 적습니다 — %d번 넘게 나온 낱말이 %d개뿐입니다 (숫자 줄 %d칸에는 %d개보다 많아야 함 · 글을 더 넣거나 nup.setMinCount · setSize 를 줄이십시오)", m->minc, V, dim, L + 1);
    int *mp = jb_alloc(sizeof(int) * (size_t)(A->n + 1)); for (int i = 0; i < A->n; i++) mp[i] = -1;
    for (int i = 0; i < V; i++) { mp[o[i]] = i; int k = vocAdd(&m->v, A->s[o[i]]); m->v.cnt[k] = A->cnt[o[i]]; m->v.low[k] = A->low[o[i]]; }
    m->V = V; m->dim = dim; m->vf = jb_calloc((size_t)V); for (int i = 0; i < V; i++) m->vf[i] = m->v.low[i] > 0.3 * m->v.cnt[i] && m->v.cnt[i] > 3;
    /* 글을 낱말 번호의 줄로: 항목 사이는 창이 넘지 못하게 -1 을 끼움 */
    int ctx = m->ctx; size_t ni = 0, ns = 0, np = 0; for (size_t i = 0; i < m->nt; i++) ni += m->tok[i] == 1;
    int *seq = jb_alloc(sizeof(int) * (m->nt + (ni + 2) * (size_t)ctx)); for (int k = 0; k < ctx; k++) seq[ns++] = -1;
    for (size_t i = 0; i < m->nt; i++) { unsigned t = m->tok[i]; if (t == 1) for (int k = 0; k < ctx; k++) seq[ns++] = -1; else if (t) { int j = mp[(t - 2) >> 1]; seq[ns++] = j; np += j >= 0; } }
    size_t *at = jb_calloc(sizeof(size_t) * (size_t)(V + 2)); int *pos = jb_alloc(sizeof(int) * (np + 1));
    for (size_t i = 0; i < ns; i++) if (seq[i] >= 0) at[seq[i] + 2]++; for (int i = 0; i < V; i++) at[i + 2] += at[i + 1]; for (size_t i = 0; i < ns; i++) if (seq[i] >= 0) pos[at[seq[i] + 1]++] = (int)i;
    CoX x = {seq, at, pos, V, ctx, L, jb_calloc(sizeof(Row) * (size_t)V), jb_alloc(sizeof(double) * (size_t)V), jb_alloc(sizeof(double) * (size_t)V), jb_alloc(sizeof(double) * (size_t)V), NULL, NULL, 0};
    jb_pfor(V, coRows, &x, 64); double sc = 0; for (int i = 0; i < V; i++) { double r = x.rs[i] > 0 ? x.rs[i] : 1; x.rs[i] = r; sc += pow(r, 0.75); } for (int i = 0; i < V; i++) { x.lr[i] = log(x.rs[i]); x.lc[i] = 0.75 * x.lr[i] - log(sc); }
    jb_pfor(V, coLog, &x, 64); free(seq); free(at); free(pos);
    float *Q = jb_alloc(sizeof(float) * (size_t)V * L), *Y = jb_alloc(sizeof(float) * (size_t)V * L); kRng = m->seed * 0x9E3779B97F4A7C15ULL | 1; for (int i = 0; i < 8; i++) kRnd(); for (size_t i = 0; i < (size_t)V * L; i++) Q[i] = (float)kGauss();
    for (int it = 0; it < 6; it++) { x.tr = 1; x.Q = Q; x.Y = Y; jb_pfor(V, coMul, &x, 64); ortho(Y, V, L); x.tr = 0; x.Q = Y; x.Y = Q; jb_pfor(V, coMul, &x, 64); ortho(Q, V, L); }
    x.tr = 1; x.Q = Q; x.Y = Y; jb_pfor(V, coMul, &x, 64);   /* B = Pᵀ Q → BᵀB 의 고유벡터로 큰 방향부터 */
    double *G = jb_calloc(sizeof(double) * (size_t)(L * L)), *E = jb_alloc(sizeof(double) * (size_t)(L * L)); for (int i = 0; i < V; i++) for (int a = 0; a < L; a++) for (int b = a; b < L; b++) G[a * L + b] += (double)Y[(size_t)i * L + a] * Y[(size_t)i * L + b];
    for (int a = 0; a < L; a++) for (int b = 0; b < a; b++) G[a * L + b] = G[b * L + a]; jacobi(G, E, L);
    double *ev2 = jb_alloc(sizeof(double) * 2 * (size_t)L); for (int a = 0; a < L; a++) { ev2[2 * a] = G[a * L + a] > 0 ? G[a * L + a] : 0; ev2[2 * a + 1] = a; } qsort(ev2, (size_t)L, sizeof(double) * 2, byDesc);
    m->X = jb_alloc(sizeof(float) * (size_t)V * dim); double mx = 1e-12;
    for (int i = 0; i < V; i++) {
        double s = 0, t[256]; for (int a = 0; a < dim; a++) { int e = (int)ev2[2 * a + 1]; double u = 0; for (int l = 0; l < L; l++) u += Q[(size_t)i * L + l] * E[l * L + e]; t[a] = u * sqrt(sqrt(ev2[2 * a])); s += t[a] * t[a]; }
        s = s > 1e-18 ? 1 / sqrt(s) : 0; for (int a = 0; a < dim; a++) { float v = (float)(t[a] * s); m->X[(size_t)i * dim + a] = v; if (fabs(v) > mx) mx = fabs(v); }
    }
    float q = (float)(mx / 127); for (size_t i = 0; i < (size_t)V * dim; i++) m->X[i] = (float)(int)lrint(m->X[i] / q) * q;   /* 8 비트로 — 내보낸 모델과 같은 값을 쓰게 */
    for (int i = 0; i < V; i++) { free(x.R[i].j); free(x.R[i].v); } free(x.R); free(x.rs); free(x.lr); free(x.lc); free(Q); free(Y); free(G); free(E); free(ev2); free(o); free(mp); m->vecOK = 1;
}

/* ---------- 문장 속 낱말 하나 → 칸들 ---------- */
typedef struct { int *ix, *id; unsigned char *cap; int n, c; } Ctx;   /* ix = 숫자 줄의 번호 (-1 = 모름) · id = 같은 낱말인지 견줄 번호 */
static void ctxPut(Ctx *t, int ix, int id, int cap) { if (t->n == t->c) { t->c = t->c ? t->c * 2 : 64; t->ix = jb_realloc(t->ix, sizeof(int) * (size_t)t->c); t->id = jb_realloc(t->id, sizeof(int) * (size_t)t->c); t->cap = jb_realloc(t->cap, (size_t)t->c); } t->ix[t->n] = ix; t->id[t->n] = id; t->cap[t->n++] = (unsigned char)cap; }
static void ctxCaps(Ctx *t, int lang) { int k = 0; for (int i = 0; i < t->n; i++) k += t->cap[i]; if (lang == L_DE || (t->n >= 4 && k * 5 > t->n * 3)) memset(t->cap, 0, (size_t)t->n); }   /* 독일어 · 제목처럼 거의 다 큰 글자면 신호가 아님 */
static void ctxFree(Ctx *t) { free(t->ix); free(t->id); free(t->cap); }
#define NF(m) (5 * (m)->dim + SH)
static int stopN(const Nm *m) { return m->V / 10 < 60 ? m->V / 10 : 60; }   /* 가장 흔한 말 (the · of …) 의 수 */
static double gate(const Nm *m, int ix, int d) { return (ix < stopN(m) ? 0.3 : 1) / (1 + 0.25 * d); }
/* o = [2 × 낱말의 줄 | 1.5 × 앞 낱말들 | 1.5 × 뒤 낱말들 | 0.5 × 바로 앞 | 0.5 × 바로 뒤 | 0.7 × 꼴] · own 0 = 처음 보는 낱말로 침 */
static void feat(const Nm *m, const Ctx *t, int i, int own, float *o) {
    int D = m->dim, me = own ? t->ix[i] : -1; memset(o, 0, sizeof(float) * (size_t)NF(m)); if (me >= 0) for (int a = 0; a < D; a++) o[a] = 2 * m->X[(size_t)me * D + a];
    for (int s = 0; s < 2; s++) {
        double g = 0; float *v = o + D * (1 + s); int st = s ? 1 : -1;
        for (int d = 0, q = i + st; d < m->ctx + 2 && q >= 0 && q < t->n; d++, q += st) { int x = t->ix[q]; if (x < 0 || t->id[q] == t->id[i]) continue; double w = gate(m, x, d); g += w; for (int a = 0; a < D; a++) v[a] += (float)(w * m->X[(size_t)x * D + a]); }
        if (g > 0) for (int a = 0; a < D; a++) v[a] = (float)(v[a] * 1.5 / g);
        int q = i + st; if (q >= 0 && q < t->n && t->ix[q] >= 0) for (int a = 0; a < D; a++) o[D * (3 + s) + a] = 0.5f * m->X[(size_t)t->ix[q] * D + a];
    }
    float *h = o + 5 * D; int L = i > 0, R = i + 1 < t->n, cap = t->cap[i];
    h[0] = cap && L; h[1] = cap && !L; h[2] = !cap; h[3] = me >= 0 && m->vf[me]; h[4] = me < 0; h[5] = L && t->cap[i - 1]; h[6] = R && t->cap[i + 1]; h[7] = !L; h[8] = !R; for (int a = 0; a < SH; a++) h[a] *= 0.7f;
}

/* ---------- 로지스틱 (종류 여럿 · 종류마다 같은 몫 · L2) — L-BFGS ---------- */
typedef struct { const float *X; const int *y; const double *w; int n, f, K; double lam; } Lr;
static double lrF(const Lr *r, const double *th, double *g) {
    int K = r->K, F = r->f; double s = 0, z[64]; memset(g, 0, sizeof(double) * (size_t)K * (F + 1));
    for (int i = 0; i < r->n; i++) {
        if (!(r->w[i] > 0)) continue; const float *x = r->X + (size_t)i * F; double mx = -1e300, t = 0;
        for (int k = 0; k < K; k++) { const double *a = th + (size_t)k * (F + 1); double u = a[F]; for (int j = 0; j < F; j++) u += a[j] * x[j]; z[k] = u; if (u > mx) mx = u; }
        for (int k = 0; k < K; k++) t += z[k] = exp(z[k] - mx);
        s -= r->w[i] * log(z[r->y[i]] / t + 1e-300);
        for (int k = 0; k < K; k++) { double e = r->w[i] * (z[k] / t - (k == r->y[i])), *a = g + (size_t)k * (F + 1); for (int j = 0; j < F; j++) a[j] += e * x[j]; a[F] += e; }
    }
    for (int k = 0; k < K; k++) for (int j = 0; j < F; j++) { size_t q = (size_t)k * (F + 1) + j; s += 0.5 * r->lam * th[q] * th[q]; g[q] += r->lam * th[q]; }
    return s;
}
static double dotN(const double *a, const double *b, int n) { double s = 0; for (int i = 0; i < n; i++) s += a[i] * b[i]; return s; }
static void lrFit(const Lr *r, float *out) {
    enum { MM = 8 }; int P = r->K * (r->f + 1), nh = 0; double *b = jb_calloc(sizeof(double) * (size_t)P * (2 * MM + 5)), *th = b, *g = b + P, *d = b + 2 * P, *t2 = b + 3 * P, *g2 = b + 4 * P, *S = b + 5 * P, *Y = S + MM * P, rho[MM], al[MM];
    double f = lrF(r, th, g), sw = 0; for (int i = 0; i < r->n; i++) sw += r->w[i];
    for (int it = 0; it < 150; it++) {
        double mg = 0; for (int i = 0; i < P; i++) if (fabs(g[i]) > mg) mg = fabs(g[i]); if (mg < 1e-4 * sw) break;
        for (int i = 0; i < P; i++) d[i] = -g[i]; int h0 = nh > MM ? nh - MM : 0;
        for (int k = nh - 1; k >= h0; k--) { double *s = S + (k % MM) * P, *y = Y + (k % MM) * P; al[k % MM] = rho[k % MM] * dotN(s, d, P); for (int i = 0; i < P; i++) d[i] -= al[k % MM] * y[i]; }
        double sc = nh ? 1 / (rho[(nh - 1) % MM] * dotN(Y + ((nh - 1) % MM) * P, Y + ((nh - 1) % MM) * P, P)) : 1 / sqrt(dotN(g, g, P)); for (int i = 0; i < P; i++) d[i] *= sc;
        for (int k = h0; k < nh; k++) { double *s = S + (k % MM) * P, *y = Y + (k % MM) * P, be = rho[k % MM] * dotN(y, d, P); for (int i = 0; i < P; i++) d[i] += (al[k % MM] - be) * s[i]; }
        double gd = dotN(g, d, P), st = 1, f2 = f; int ok = 0; if (!(gd < 0)) break;
        for (int q = 0; q < 30 && !ok; q++, st *= ok ? 1 : 0.5) { for (int i = 0; i < P; i++) t2[i] = th[i] + st * d[i]; f2 = lrF(r, t2, g2); ok = f2 <= f + 1e-4 * st * gd; }
        if (!ok) break; double *s = S + (nh % MM) * P, *y = Y + (nh % MM) * P; for (int i = 0; i < P; i++) { s[i] = t2[i] - th[i]; y[i] = g2[i] - g[i]; }
        double sy = dotN(s, y, P); if (sy > 1e-12) { rho[nh % MM] = 1 / sy; nh++; } memcpy(th, t2, sizeof(double) * (size_t)P); memcpy(g, g2, sizeof(double) * (size_t)P); double df = f - f2; f = f2; if (df < 1e-8 * fabs(f)) break;
    }
    for (int i = 0; i < P; i++) out[i] = (float)th[i]; free(b);
}
static void lrProb(const float *W, int K, int F, const float *x, double *p) { double mx = -1e300, t = 0; for (int k = 0; k < K; k++) { const float *a = W + (size_t)k * (F + 1); double u = a[F]; for (int j = 0; j < F; j++) u += (double)a[j] * x[j]; p[k] = u; if (u > mx) mx = u; } for (int k = 0; k < K; k++) t += p[k] = exp(p[k] - mx); for (int k = 0; k < K; k++) p[k] /= t; }
static int argmax(const double *p, int n) { int b = 0; for (int i = 1; i < n; i++) if (p[i] > p[b]) b = i; return b; }
static void balance(double *w, const int *y, int n, int K) { double c[64] = {0}, t = 0; int k1 = 0; for (int i = 0; i < n; i++) c[y[i]] += w[i], t += w[i]; for (int k = 0; k < K; k++) k1 += c[k] > 0; for (int i = 0; i < n; i++) if (w[i] > 0) w[i] *= t / (k1 * c[y[i]]); }

/* ---------- 배울 예 ---------- */
typedef struct { float *F1, *F0, *O; int *y, *g, n; double *w; int *lx, *ly, nl; double *lwn; int *fold; } Ex;   /* 문장: F1 아는 낱말 · F0 처음 보는 낱말로 침 · g = 목록의 번호 · lx = 목록 낱말의 숫자 줄 번호 */
static void examples(Nm *m, Ex *e, int tell) {
    memset(e, 0, sizeof *e); int nl = m->nlw, F = NF(m); e->nl = nl; e->lx = jb_alloc(sizeof(int) * (size_t)(nl + 1)); e->ly = jb_alloc(sizeof(int) * (size_t)(nl + 1)); e->lwn = jb_alloc(sizeof(double) * (size_t)(nl + 1)); e->fold = jb_calloc(sizeof(int) * (size_t)(nl + 1));
    int *head = jb_alloc(sizeof(int) * (size_t)(m->all.n + 1)), *next = jb_alloc(sizeof(int) * (size_t)(nl + 1)), *cnt = jb_calloc(sizeof(int) * (size_t)(nl + 1)); for (int i = 0; i < m->all.n; i++) head[i] = -1;
    int miss = 0; char *ms = jb_strdup("");
    for (int i = 0; i < nl; i++) { LW *l = &m->lw[i]; e->ly[i] = l->k; e->lwn[i] = l->n; int a = vocAt(&m->all, l->w); e->lx[i] = vocAt(&m->v, l->w); next[i] = -1; if (e->lx[i] < 0) { if (miss++ < 12) { char *t = jb_fmt("%s%s%s", ms, *ms ? ", " : "", l->w); free(ms); ms = t; } continue; } next[i] = head[a]; head[a] = i; }
    if (miss && tell) { printf("⚠ nup.train: 글에 %d번보다 적게 나와 배우지 못한 보기 낱말 %d개 (%s%s) — 목록의 답으로만 씀\n", m->minc, miss, ms, miss > 12 ? " …" : ""); fflush(stdout); } free(ms);
    /* 낱말마다 나온 자리를 앞에서 KEEPW 개까지 모아 그 가운데 몇 개를 고름 */
    size_t *spot = jb_alloc(sizeof(size_t) * KEEPW * (size_t)(nl + 1));
    for (size_t i = 0; i < m->nt; i++) { unsigned t = m->tok[i]; if (t < 2) continue; for (int l = head[(t - 2) >> 1]; l >= 0; l = next[l]) if (cnt[l] < KEEPW) spot[(size_t)l * KEEPW + cnt[l]++] = i; }
    int per = PERW, found = 0; for (int l = 0; l < nl; l++) found += cnt[l] > 0; if (found * per > MAXEX) per = MAXEX / found; if (per < 4) per = 4;
    int cap = found * per + 1, pick[KEEPW]; e->F1 = jb_alloc(sizeof(float) * (size_t)cap * F); e->F0 = jb_alloc(sizeof(float) * (size_t)cap * F); e->y = jb_alloc(sizeof(int) * (size_t)cap); e->g = jb_alloc(sizeof(int) * (size_t)cap); e->w = jb_alloc(sizeof(double) * (size_t)cap); Ctx t = {0};
    kRng = m->seed * 0xD1342543DE82EF95ULL | 1; for (int i = 0; i < 8; i++) kRnd();
    for (int l = 0; l < nl; l++) {
        for (int i = 0; i < cnt[l]; i++) pick[i] = i; kShuf(pick, cnt[l]); int own = !inCx(m, m->lw[l].w);
        for (int q = 0; q < cnt[l] && q < per; q++) {
            size_t p = spot[(size_t)l * KEEPW + pick[q]], a = p; while (a && m->tok[a - 1] >= 2) a--; t.n = 0; int i = (int)(p - a);
            for (size_t z = a; m->tok[z] >= 2; z++) { int id = (int)((m->tok[z] - 2) >> 1); ctxPut(&t, vocAt(&m->v, m->all.s[id]), id, (m->tok[z] - 2) & 1); }
            ctxCaps(&t, m->lang); int n = e->n++; feat(m, &t, i, own, e->F1 + (size_t)n * F); feat(m, &t, i, 0, e->F0 + (size_t)n * F); e->y[n] = m->lw[l].k; e->g[n] = l; e->w[n] = m->lw[l].n;
        }
    }
    int *ord = jb_alloc(sizeof(int) * (size_t)(nl + 1)); for (int k = 0; k < m->nk; k++) { int n = 0; for (int l = 0; l < nl; l++) if (m->lw[l].k == k && e->lx[l] >= 0) ord[n++] = l; kShuf(ord, n); for (int i = 0; i < n; i++) e->fold[ord[i]] = i % 5; }   /* 종류마다 다섯으로 나눔 */
    free(ord); free(head); free(next); free(cnt); free(spot); ctxFree(&t);
}
static void exFree(Ex *e) { free(e->F1); free(e->F0); free(e->y); free(e->g); free(e->w); free(e->lx); free(e->ly); free(e->lwn); free(e->fold); }
static void fitSent(const Nm *m, const Ex *e, int skip, float *W) {   /* skip = 뺄 겹 (-1 = 모두) */
    int F = NF(m), n = 0; float *X = jb_alloc(sizeof(float) * (size_t)(2 * e->n + 1) * F); int *y = jb_alloc(sizeof(int) * (size_t)(2 * e->n + 1)); double *w = jb_alloc(sizeof(double) * (size_t)(2 * e->n + 1));
    for (int z = 0; z < 2; z++) for (int i = 0; i < e->n; i++) if (e->fold[e->g[i]] != skip) { memcpy(X + (size_t)n * F, (z ? e->F0 : e->F1) + (size_t)i * F, sizeof(float) * (size_t)F); y[n] = e->y[i]; w[n++] = e->w[i]; }
    balance(w, y, n, m->nk); Lr r = {X, y, w, n, F, m->nk, 1}; lrFit(&r, W); free(X); free(y); free(w);
}
static void fitWord(const Nm *m, const Ex *e, int skip, float *W) {
    int D = m->dim, n = 0; float *X = jb_alloc(sizeof(float) * (size_t)(e->nl + 1) * D); int *y = jb_alloc(sizeof(int) * (size_t)(e->nl + 1)); double *w = jb_alloc(sizeof(double) * (size_t)(e->nl + 1));
    for (int i = 0; i < e->nl; i++) if (e->lx[i] >= 0 && e->fold[i] != skip) { memcpy(X + (size_t)n * D, m->X + (size_t)e->lx[i] * D, sizeof(float) * (size_t)D); y[n] = e->ly[i]; w[n++] = e->lwn[i]; }
    balance(w, y, n, m->nk); Lr r = {X, y, w, n, D, m->nk, 0.1}; lrFit(&r, W); free(X); free(y); free(w);
}
static void train(Nm *m, Node *c) {
    if (!m->nt) RT(c, "train: 읽힐 글이 없습니다 — nup.addTexts(\"%s\", \"글.jwst\"); 를 먼저 부르십시오 (목록은 답일 뿐이고, 목록에 없는 낱말은 글에서 쓰인 자리를 봐야 압니다)", m->name);
    int *have = jb_calloc(sizeof(int) * (size_t)(m->nk + 1)), use = 0; for (int i = 0; i < m->nlw; i++) if (m->all.n && vocAt(&m->all, m->lw[i].w) >= 0 && m->all.cnt[vocAt(&m->all, m->lw[i].w)] >= m->minc) have[m->lw[i].k]++;
    for (int i = 0; i < m->nk; i++) use += have[i] > 0;
    if (m->nk < 2) RT(c, "train: 종류가 %d개입니다 — 둘 이상이어야 가릴 수 있습니다 (nup.loadWords 나 addWords)", m->nk);
    if (m->nk > 64) RT(c, "train: 종류는 64개까지입니다 (받은 것: %d개)", m->nk);
    for (int i = 0; i < m->nk; i++) if (!have[i]) RT(c, "train: 종류 '%s' 의 보기 낱말이 글에 %d번 넘게 나오지 않습니다 — 그 낱말이 나오는 글을 nup.addTexts 로 더 넣거나 보기를 바꾸십시오", m->kind[i], m->minc - 1);
    freeW(m); if (!m->vecOK) vectors(m, c); Ex e; examples(m, &e, 1); int F = NF(m); m->tk = m->nk; m->tkind = jb_alloc(sizeof(char *) * (size_t)m->nk); for (int i = 0; i < m->nk; i++) m->tkind[i] = jb_strdup(m->kind[i]);
    m->W = jb_alloc(sizeof(float) * (size_t)m->nk * (F + 1)); m->W2 = jb_alloc(sizeof(float) * (size_t)m->nk * (m->dim + 1)); fitSent(m, &e, -1, m->W); fitWord(m, &e, -1, m->W2); m->trained = 1;
    int *sn = jb_calloc(sizeof(int) * (size_t)(m->nk + 1)), mx = 0; for (int i = 0; i < e.n; i++) sn[e.y[i]]++; for (int i = 0; i < m->nk; i++) if (sn[i] > mx) mx = sn[i];
    for (int i = 0; i < m->nk; i++) { if (have[i] < 5) printf("⚠ nup.train: 종류 '%s' 의 보기 낱말이 %d개뿐입니다 (열 개쯤 있으면 훨씬 잘 맞음)\n", m->kind[i], have[i]); if (sn[i] * 5 < mx) printf("⚠ nup.train: 종류 '%s' 이(가) 나온 문장이 적습니다 (%d개 · 가장 많은 종류 %d개) — 이 종류가 나오는 글을 더 넣으십시오\n", m->kind[i], sn[i], mx); }
    if (m->nword < 200000) printf("⚠ nup.train: 글이 적습니다 (낱말 %d개) — 처음 보는 낱말까지 가리려면 20만 개 넘게 있어야 합니다\n", m->nword); fflush(stdout);
    rt_sys("🧠 모델 '%s' 배움 — 낱말 %d개의 숫자 줄 (%d칸) · 종류 %d개 · 예문 %d개", m->name, m->V, m->dim, m->nk, e.n); free(sn); free(have); exFree(&e); (void)use;
}
/* 가려 놓고 맞혀 보기: 보기 낱말을 다섯으로 나눠 한 겹씩 빼고 배운 뒤 뺀 낱말을 맞힘 */
typedef struct { const Nm *m; const Ex *e; float *W[5], *W2[5]; } CvX;
static void cvFold(void *cx, int a, int b) { CvX *x = cx; for (int i = a; i < b; i++) { fitSent(x->m, x->e, i, x->W[i]); fitWord(x->m, x->e, i, x->W2[i]); } }
static void crossVal(Nm *m, Node *c) {
    if (m->cvOK) return; if (!m->nt || !m->vecOK) RT(c, "metric: 모델 '%s' 에 읽힌 글이 없어 셈할 수 없습니다 (importModel 로 불러온 모델이거나 글을 더한 뒤 train 하지 않음)", m->name);
    Ex e; examples(m, &e, 0); int F = NF(m), D = m->dim, K = m->nk; CvX x = {m, &e, {0}, {0}}; for (int i = 0; i < 5; i++) { x.W[i] = jb_alloc(sizeof(float) * (size_t)K * (F + 1)); x.W2[i] = jb_alloc(sizeof(float) * (size_t)K * (D + 1)); }
    jb_pfor(5, cvFold, &x, 1); double p[64]; int ok1 = 0, ok0 = 0, okw = 0, an = 0, as = 0, nw = 0, *bad = jb_calloc(sizeof(int) * (size_t)(m->nlw + 1)), *tot = jb_calloc(sizeof(int) * (size_t)(m->nlw + 1));
    for (int i = 0; i < e.n; i++) {
        const float *W = x.W[e.fold[e.g[i]]]; lrProb(W, K, F, e.F1 + (size_t)i * F, p); int b = argmax(p, K); ok1 += b == e.y[i]; if (p[b] >= m->sure) { an++; as += b == e.y[i]; }
        lrProb(W, K, F, e.F0 + (size_t)i * F, p); b = argmax(p, K); ok0 += b == e.y[i]; tot[e.g[i]]++; bad[e.g[i]] += b != e.y[i] && p[b] >= m->sure;
    }
    for (int i = 0; i < e.nl; i++) if (e.lx[i] >= 0) { lrProb(x.W2[e.fold[i]], K, D, m->X + (size_t)e.lx[i] * D, p); nw++; okw += argmax(p, K) == e.ly[i]; }
    int n = e.n ? e.n : 1; m->m[M_KNOWN] = (double)ok1 / n; m->m[M_UNSEEN] = (double)ok0 / n; m->m[M_WORD] = nw ? (double)okw / nw : 0; m->m[M_ANS] = (double)an / n; m->m[M_SURE] = an ? (double)as / an : 0; m->m[M_FOUND] = nw;
    for (;;) { int b = -1; double bv = 0.3; for (int i = 0; i < m->nlw; i++) if (tot[i] >= 5 && (double)bad[i] / tot[i] >= bv) { bv = (double)bad[i] / tot[i] + 1e-9; b = i; } if (b < 0) break; m->mix = jb_realloc(m->mix, sizeof(char *) * (size_t)(m->nmix + 1)); m->mixp = jb_realloc(m->mixp, sizeof(double) * (size_t)(m->nmix + 1)); m->mix[m->nmix] = jb_strdup(m->lw[b].w); m->mixp[m->nmix++] = (double)bad[b] / tot[b]; tot[b] = 0; }
    for (int i = 0; i < 5; i++) { free(x.W[i]); free(x.W2[i]); } free(bad); free(tot); exFree(&e); m->cvOK = 1;
}

/* ---------- 묻기 ---------- */
/* 문장의 i 번째 낱말 → 종류 (배운 종류의 번호 · -1 = 모름) · *pr = 확률 · 목록에 한 종류로 적힌 낱말은 그 답 그대로 */
static const char *ask1(const Nm *m, const Ctx *t, int i, const char *key, double *pr) {
    int two, l = listed(m, key, &two), cx = inCx(m, key); if (l >= 0 && !two && !cx) { *pr = 1; return m->kind[l]; }
    float f[5 * 256 + SH]; double p[64]; feat(m, t, i, !cx, f); lrProb(m->W, m->tk, NF(m), f, p); int b = argmax(p, m->tk); *pr = p[b]; return p[b] >= m->sure ? m->tkind[b] : "";
}
static void readSent(const Nm *m, JwDoc *d, const Sent *s, int l, Ctx *t, char ***key, int **sock) {   /* 문장 → Ctx (글자가 있는 어절만) */
    int nw = nWords(d, s); t->n = 0; *key = jb_alloc(sizeof(char *) * (size_t)(nw + 1)); *sock = jb_alloc(sizeof(int) * (size_t)(nw + 1));
    for (int q = 0; q < nw; q++) { int cap, x = wordAt(d, s, q); char *w = wordKey(d, x, m->lang ? m->lang : l, &cap); if (!w) continue; int id = t->n; for (int z = 0; z < t->n; z++) if (!strcmp((*key)[z], w)) { id = t->id[z]; break; } (*key)[t->n] = w; (*sock)[t->n] = x; ctxPut(t, vocAt(&m->v, w), id, cap); }
    ctxCaps(t, m->lang);
}
static void sentEnd(Ctx *t, char **key, int *sock) { for (int i = 0; i < t->n; i++) free(key[i]); free(key); free(sock); }
static void markKind(Nm *m, Node *c, Env *env) {
    for (int i = 0; i < NNM; i++) if (NMS[i] != m && NMS[i]->cell == m->cell) RT(c, "markKind: 모델 '%s' 과(와) '%s' 이(가) 같은 칸 '%s' 에 적습니다 — nup.setCell(\"%s\", \"다른 이름\"); 으로 나누십시오", m->name, NMS[i]->name, m->cell, m->name);
    JwDoc *d = jwx_doc(c->args.v[1], env, 'm', c->name); Sents S = {0}; Ctx t = {0}; char **want = NULL; int nq = 0, put = 0;
    if (c->args.n > 2) { char *s = evs(c->args.v[2], env), *p = s; while (eachWord(p, &p)) { char *w = p, *k; int g; p = cutWord(p); k = keyOf(w, NULL, &g); if (k) { want = jb_realloc(want, sizeof(char *) * (size_t)(nq + 1)); want[nq++] = k; } } free(s); if (!nq) RT(c->args.v[2], "markKind 의 셋째 값에 낱말이 없습니다 (예: \"ramen, trailer\")"); }
    else { int none = 0; for (int i = 0; i < m->tk; i++) none |= isNone(m->tkind[i]); if (!none) { static int told; if (!told++) { printf("⚠ nup.markKind: 모든 어절을 보는데 \"어느 종류도 아님\" (종류 -) 의 보기가 없습니다 — 종류에 들지 않는 낱말도 가까운 종류로 적힐 수 있음\n"); fflush(stdout); } } }
    for (int i = 0; i < jwx_nkids(d, 0); i++) {
        S.n = 0; findSents(d, jwx_kid(d, 0, i), &S); int near = 0; for (int q = 0; q < S.n; q++) { S.v[q].l = sentLang(d, &S.v[q]); near |= S.v[q].l == m->lang; }
        for (int q = 0; q < S.n; q++) {
            if (!langOK(m, S.v[q].l, near)) continue; char **key; int *sock; readSent(m, d, &S.v[q], S.v[q].l, &t, &key, &sock);
            for (int z = 0; z < t.n; z++) {
                int two; if (nq) { int hit = 0; for (int w = 0; w < nq && !hit; w++) hit = !strcmp(want[w], key[z]); if (!hit) { int cp, g; char *w0 = keyOf(jwx_get(d, sock[z], Fw), &cp, &g); for (int w = 0; w < nq && !hit && w0; w++) hit = !strcmp(want[w], w0); free(w0); } if (!hit) continue; }
                else if (t.ix[z] >= 0 && t.ix[z] < stopN(m) && listed(m, key[z], &two) < 0) continue;   /* 가장 흔한 말 (the · of …) */
                const char *had = jwx_get(d, sock[z], m->cell), *hp = jwx_get(d, sock[z], m->cellp); if (had && *had && !hp) continue;   /* 확률이 없는 답 = 사람이 단 것 */
                double p; const char *k = ask1(m, &t, z, key[z], &p);
                if (*k && !isNone(k)) { char b[16]; snprintf(b, sizeof b, "%.2f", p); jwx_put(d, sock[z], m->cell, k, 0, c); jwx_put(d, sock[z], m->cellp, b, 0, c); put++; } else if (hp) { jwx_cut(d, sock[z], m->cell); jwx_cut(d, sock[z], m->cellp); }
            }
            sentEnd(&t, key, sock);
        }
    }
    jwx_done(d); ctxFree(&t); free(S.v); for (int i = 0; i < nq; i++) free(want[i]); free(want); (void)put;
}
typedef struct { double v; int i; } Rk; static int byRk(const void *a, const void *b) { const Rk *x = a, *y = b; return x->v != y->v ? (x->v > y->v ? -1 : 1) : x->i - y->i; }
static double cosX(const Nm *m, int a, int b) { double s = 0, x = 0, y = 0; const float *p = m->X + (size_t)a * m->dim, *q = m->X + (size_t)b * m->dim; for (int i = 0; i < m->dim; i++) { s += (double)p[i] * q[i]; x += (double)p[i] * p[i]; y += (double)q[i] * q[i]; } return x > 0 && y > 0 ? s / sqrt(x * y) : 0; }
static char *sampleOf(const Nm *m, int id) {   /* 그 낱말이 나온 문장 하나 (4 ~ 14 낱말인 첫 문장 · 없으면 첫 문장) */
    char *best = jb_strdup(""); int bn = 0; size_t a = 0;
    for (size_t i = 0; i < m->nt; i++) {
        if (m->tok[i] >= 2) continue; int n = (int)(i - a), hit = 0; for (size_t z = a; z < i; z++) hit |= (int)((m->tok[z] - 2) >> 1) == id;
        if (hit && (!bn || (n >= 4 && n <= 14))) {
            size_t len = 1; for (size_t z = a; z < i; z++) len += strlen(m->all.s[(m->tok[z] - 2) >> 1]) + 1; char *o = jb_alloc(len), *q = o; if (len < 400 || !bn) { for (size_t z = a; z < i; z++) { const char *w = m->all.s[(m->tok[z] - 2) >> 1]; if (q != o) *q++ = ' '; size_t k = strlen(w); memcpy(q, w, k); if (((m->tok[z] - 2) & 1) && *q >= 'a' && *q <= 'z') *q -= 32; q += k; } *q = 0; free(best); best = o; bn = 1; } else free(o);
            if (n >= 4 && n <= 14) return best;
        }
        a = i + 1;
    }
    return best;
}
static void askWords(Nm *m, Node *c, Env *env) {   /* 종류의 보기와 가까운데 (닮음) 어느 종류인지 헷갈리는 낱말부터 */
    char *out = pathArg(c, 1, env, 1); double x = evn(c->args.v[2], env); if (!(x >= 1 && x <= 10000 && x == (int)x)) RT(c->args.v[2], "askWords 의 셋째 값은 되물을 낱말 수입니다 (1 ~ 10000 · 받은 값: %g)", x);
    if (!m->nt || !m->vecOK) RT(c, "askWords: 모델 '%s' 에 읽힌 글이 없습니다 (importModel 로 불러온 모델에서는 되물을 수 없음)", m->name);
    int n = (int)x, nr = 0, nl = 0, *lx = jb_alloc(sizeof(int) * (size_t)(m->nlw + 1)); Rk *R = jb_alloc(sizeof(Rk) * (size_t)(m->V + 1)); double p[64]; for (int i = 0; i < m->nlw; i++) { int v = vocAt(&m->v, m->lw[i].w); if (v >= 0) lx[nl++] = v; }
    for (int i = stopN(m); i < m->V; i++) {
        int two; const char *w = m->v.s[i]; if (listed(m, w, &two) >= 0 || inCx(m, w) || strlen(w) < 3 || m->v.cnt[i] < 2 * m->minc) continue; double near = 0; for (int q = 0; q < nl; q++) { double s = cosX(m, i, lx[q]); if (s > near) near = s; }
        lrProb(m->W2, m->tk, m->dim, m->X + (size_t)i * m->dim, p); int b = argmax(p, m->tk); double pb = p[b]; p[b] = -1; double p2 = p[argmax(p, m->tk)]; R[nr].i = i; R[nr++].v = near * near * near * (1 - (pb - p2));
    }
    qsort(R, (size_t)nr, sizeof(Rk), byRk); if (n > nr) n = nr; JwOut *o = jwx_wopen(out, NULL, c->args.v[1]); JwDoc *d = jwx_tmp();
    for (int i = 0; i < n; i++) { const char *w = m->v.s[R[i].i]; jwx_reset(d, i); int k = jwx_add(d, 0); jwx_put(d, k, Fw, w, 0, c); jwx_put(d, k, m->cell, "", 0, c); char *s = sampleOf(m, vocAt(&m->all, w)); jwx_put(d, k, Fx, s, 0, c); free(s); jwx_wput(o, d); }
    if (!jwx_wend(o, n)) RT(c->args.v[1], "askWords: '%s' 을(를) 끝까지 쓰지 못했습니다 (디스크의 남은 자리를 보십시오)", out);
    rt_sys("❓ %s ← 헷갈리는 낱말 %d개 ('%s:' 뒤에 종류를 적고 nup.loadWords 로 다시 줌 · 어느 것도 아니면 -)", out, n, m->cell); jwx_free(d); free(R); free(lx); free(out);
}
static void saveWords(Nm *m, Node *c, Env *env) {
    char *out = pathArg(c, 1, env, 1); JwOut *o = jwx_wopen(out, NULL, c->args.v[1]); JwDoc *d = jwx_tmp(); int put = 0;
    for (int k = 0; k < m->nk; k++) { int it = 0; for (int i = 0; i < m->nlw; i++) if (m->lw[i].k == k) { if (!it) { jwx_reset(d, put++); it = jwx_add(d, 0); jwx_put(d, it, jb_in("id"), m->kind[k], 1, c); } int w = jwx_add(d, it); jwx_put(d, w, Fw, m->lw[i].w, 0, c); if (m->lw[i].n != 1) { char b[32]; snprintf(b, sizeof b, "%g", m->lw[i].n); jwx_put(d, w, jb_in("n"), b, 0, c); } } if (it) jwx_wput(o, d); }
    if (!jwx_wend(o, put)) RT(c->args.v[1], "saveWords: '%s' 을(를) 끝까지 쓰지 못했습니다", out); rt_sys("💾 %s ← 모델 '%s' 의 보기 낱말 %d개", out, m->name, m->nlw); jwx_free(d); free(out);
}

/* ---------- 모델 파일 (.jbnup) — 숫자는 작은 끝부터 · 낱말의 줄은 8 비트 ---------- */
typedef struct { OutF *o; unsigned char b[4096]; int n; } Pw;
static void pwB(Pw *p, const void *s, size_t n) { const unsigned char *q = s; while (n--) { p->b[p->n++] = *q++; if (p->n == (int)sizeof p->b) { rt_out_put(p->o, (char *)p->b, (size_t)p->n); p->n = 0; } } }
static void pwI(Pw *p, uint32_t v) { unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)}; pwB(p, b, 4); }
static void pwF(Pw *p, float f) { uint32_t v; memcpy(&v, &f, 4); pwI(p, v); }
static void pwS(Pw *p, const char *s) { size_t n = strlen(s); pwI(p, (uint32_t)n); pwB(p, s, n); }
static void exportModel(Nm *m, Node *c, Env *env) {
    char *raw = evs(c->args.v[1], env), *out = pathArg(c, 1, env, 0); size_t L = strlen(out); if (L < 7 || strcmp(out + L - 6, ".jbnup")) RT(c->args.v[1], "exportModel: 이 경로는 이름.jbnup 형태여야 합니다 (받은 값: \"%s\")", raw); free(raw);
    Pw p = {rt_out_open(out), {0}, 0}; if (!p.o) RT(c->args.v[1], "'%s' 에는 쓸 수 없습니다", out); int F = NF(m); pwB(&p, "JBNUP\0\1\n", 8);
    pwS(&p, LNAME[m->lang]); pwS(&p, m->cell); pwI(&p, (uint32_t)m->ctx); pwI(&p, (uint32_t)m->dim); pwI(&p, (uint32_t)m->V); pwI(&p, (uint32_t)m->tk); pwF(&p, (float)m->sure); for (int i = 0; i < m->tk; i++) pwS(&p, m->tkind[i]);
    pwI(&p, (uint32_t)m->nk); for (int i = 0; i < m->nk; i++) pwS(&p, m->kind[i]); pwI(&p, (uint32_t)m->nlw); for (int i = 0; i < m->nlw; i++) { pwS(&p, m->lw[i].w); pwI(&p, (uint32_t)m->lw[i].k); } pwI(&p, (uint32_t)m->ncx); for (int i = 0; i < m->ncx; i++) pwS(&p, m->cx[i]);
    double mx = 1e-12; for (size_t i = 0; i < (size_t)m->V * m->dim; i++) if (fabs(m->X[i]) > mx) mx = fabs(m->X[i]); float q = (float)(mx / 127); pwF(&p, q);
    for (int i = 0; i < m->V; i++) { pwS(&p, m->v.s[i]); pwB(&p, &m->vf[i], 1); for (int a = 0; a < m->dim; a++) { signed char v = (signed char)lrint(m->X[(size_t)i * m->dim + a] / q); pwB(&p, &v, 1); } }
    for (int i = 0; i < m->tk * (F + 1); i++) pwF(&p, m->W[i]); for (int i = 0; i < m->tk * (m->dim + 1); i++) pwF(&p, m->W2[i]); pwB(&p, "END.", 4);
    rt_out_put(p.o, (char *)p.b, (size_t)p.n); if (!rt_out_done(p.o)) RT(c->args.v[1], "exportModel: '%s' 을(를) 끝까지 쓰지 못했습니다 (디스크의 남은 자리를 보십시오)", out);
    rt_sys("💾 %s ← 모델 '%s' (낱말 %d개 · 종류 %d개)", out, m->name, m->V, m->tk); free(out);
}
typedef struct { const unsigned char *p, *e; int bad; } Pr;
static uint32_t prI(Pr *r) { if (r->e - r->p < 4) { r->bad = 1; return 0; } uint32_t v = (uint32_t)r->p[0] | (uint32_t)r->p[1] << 8 | (uint32_t)r->p[2] << 16 | (uint32_t)r->p[3] << 24; r->p += 4; return v; }
static float prF(Pr *r) { uint32_t v = prI(r); float f; memcpy(&f, &v, 4); if (!(f > -1e30f && f < 1e30f)) { r->bad = 1; return 0; } return f; }
static char *prS(Pr *r) { uint32_t n = prI(r); if (r->bad || n > 4096 || (size_t)(r->e - r->p) < n) { r->bad = 1; return jb_strdup(""); } char *s = jb_alloc(n + 1); memcpy(s, r->p, n); s[n] = 0; r->p += n; return s; }
static int prN(Pr *r, int lo, int hi) { uint32_t v = prI(r); if (v < (uint32_t)lo || v > (uint32_t)hi) { r->bad = 1; return lo; } return (int)v; }
static void importModel(Node *c, Env *env) {
    char *path = pathArg(c, 0, env, 0), *name = evs(c->args.v[1], env); size_t n; const unsigned char *b = rt_read_bytes(path, &n); if (!b) RT(c->args.v[0], "프로젝트에 '%s' 파일이 없습니다", path); if (!*name) RT(c->args.v[1], "importModel: 모델의 이름이 비어 있습니다");
    if (n < 12 || memcmp(b, "JBNUP\0\1\n", 8)) RT(c->args.v[0], "importModel: '%s' 은(는) nup.exportModel 로 만든 파일이 아닙니다", path);
    Pr r = {b + 8, b + n, 0}; Nm *m = nmNew(name); char *l = prS(&r), *cell = prS(&r); m->lang = langCode(l); m->cell = jb_in(cell); char *cp = jb_fmt("%sp", cell); m->cellp = jb_in(cp); free(l); free(cell); free(cp);
    m->ctx = prN(&r, 1, 10); m->dim = m->size = prN(&r, 4, 200); int V = prN(&r, 1, MAXV), tk = prN(&r, 2, 64); m->sure = prF(&r); m->tkind = jb_calloc(sizeof(char *) * (size_t)tk); m->tk = tk; for (int i = 0; i < tk; i++) m->tkind[i] = prS(&r);
    int nk = prN(&r, 0, 100000); for (int i = 0; i < nk && !r.bad; i++) { char *s = prS(&r); kindAdd(m, s); free(s); } int nl = prN(&r, 0, 10000000); for (int i = 0; i < nl && !r.bad; i++) { char *s = prS(&r); int k = prN(&r, 0, m->nk ? m->nk - 1 : 0); if (!r.bad && m->nk) wordAdd(m, s, m->kind[k], 1); free(s); }
    int ncx = prN(&r, 0, 1000000); for (int i = 0; i < ncx && !r.bad; i++) { m->cx = jb_realloc(m->cx, sizeof(char *) * (size_t)(m->ncx + 1)); m->cx[m->ncx++] = prS(&r); } float q = prF(&r); int D = m->dim, F = NF(m);
    m->X = jb_calloc(sizeof(float) * (size_t)V * D); m->vf = jb_calloc((size_t)V); for (int i = 0; i < V && !r.bad; i++) { char *s = prS(&r); if (vocAdd(&m->v, s) != i) r.bad = 1; free(s); if (r.bad || r.e - r.p < D + 1) { r.bad = 1; break; } m->vf[i] = *r.p++; for (int a = 0; a < D; a++) m->X[(size_t)i * D + a] = (float)(signed char)*r.p++ * q; } m->V = V;
    m->W = jb_alloc(sizeof(float) * (size_t)tk * (F + 1)); m->W2 = jb_alloc(sizeof(float) * (size_t)tk * (D + 1)); for (int i = 0; i < tk * (F + 1); i++) m->W[i] = prF(&r); for (int i = 0; i < tk * (D + 1); i++) m->W2[i] = prF(&r);
    if (r.bad || r.e - r.p != 4 || memcmp(r.p, "END.", 4)) RT(c->args.v[0], "importModel: '%s' 파일이 깨졌습니다", path); m->trained = 1; rt_sys("📂 %s → 모델 '%s' (낱말 %d개 · 종류 %d개)", path, m->name, V, tk); free(path); free(name);
}

/* ---------- 이름 정하기 ---------- */
static const struct { const char *k; const char **f; } NAMES[] = {{"word", &Fw}, {"before", &Fp}, {"after", &Fe}, {"lang", &Fl}, {"base", &Fb}, {"example", &Fx}};
char *nup_names(const char *s, const char **out) {   /* "word=단어, lang=말" → out[6] (바꾸지 않는 것은 NULL) · 잘못이면 까닭 (검사기도 씀) */
    char *t = jb_strdup(s), *p = t; int any = 0; for (int i = 0; i < 6; i++) if (out) out[i] = NULL;
    while (eachWord(p, &p)) {
        char *w = p, *e; p = cutWord(p); e = strchr(w, '='); if (!e) { char *r = jb_fmt("'%s' — word=단어 처럼 = 로 적습니다", w); free(t); return r; }
        *e++ = 0; trimIn(w); trimIn(e); int i = 0; while (i < 6 && strcmp(NAMES[i].k, w)) i++; if (i == 6) { char *r = jb_fmt("'%s' 은(는) 모르는 칸입니다 (word 낱말 · before 앞 부호 · after 뒤 부호 · lang 말 · base 바탕꼴 · example 보기 문장)", w); free(t); return r; }
        if (!*e || strpbrk(e, "/;:{}#<>%=\\ \t") || !strcmp(e, "id") || (*e >= '0' && *e <= '9')) { char *r = jb_fmt("칸 이름 '%s' 은(는) 쓸 수 없습니다 (빈칸 · / ; : { } # < > %% = 없이 · 숫자로 시작하지 않고 · id 가 아니게)", e); free(t); return r; }
        if (out) out[i] = jb_in(e); any = 1;
    }
    free(t); return any ? NULL : jb_strdup("바꿀 이름이 없습니다 (예: \"word=단어, lang=말, base=바탕\")");
}
static void setNames(Node *c, Env *env) {
    char *s = evs(c->args.v[0], env); const char *o[6]; char *bad = nup_names(s, o); if (bad) RT(c->args.v[0], "setNames: %s", bad); for (int i = 0; i < 6; i++) if (!o[i]) o[i] = *NAMES[i].f;
    for (int i = 0; i < 6; i++) { for (int j = 0; j < i; j++) if (o[i] == o[j]) RT(c->args.v[0], "setNames: '%s' 을(를) 두 칸 (%s · %s) 에 쓸 수 없습니다", o[i], NAMES[j].k, NAMES[i].k); for (int q = 0; q < NNM; q++) if (NMS[q]->cell == o[i] || NMS[q]->cellp == o[i]) RT(c->args.v[0], "setNames: '%s' 은(는) 모델 '%s' 의 결과를 적는 칸입니다", o[i], NMS[q]->name); }
    for (int i = 0; i < 6; i++) *NAMES[i].f = o[i]; free(s);
}
static void setCell(Nm *m, Node *c, Env *env) {
    char *s = evs(c->args.v[1], env), *t = jb_fmt("word=%s", s), *bad = nup_names(t, NULL), *p = jb_fmt("%sp", s); if (bad) RT(c->args.v[1], "setCell: %s", bad); const char *a = jb_in(s), *b = jb_in(p);
    for (int i = 0; i < 6; i++) if (*NAMES[i].f == a || *NAMES[i].f == b) RT(c->args.v[1], "setCell: '%s' 은(는) %s 칸의 이름입니다", *NAMES[i].f, NAMES[i].k);
    for (int i = 0; i < NNM; i++) if (NMS[i] != m && (NMS[i]->cell == a || NMS[i]->cell == b || NMS[i]->cellp == a)) RT(c->args.v[1], "setCell: '%s' 칸은 모델 '%s' 이(가) 씁니다 — 모델마다 다른 칸에 적습니다", s, NMS[i]->name);
    m->cell = a; m->cellp = b; free(s); free(t); free(p);
}

static int kind_stmt(Node *c, Env *env) {
    const char *n = c->name;
    if (!strcmp(n, "setNames")) { setNames(c, env); return 1; }
    if (!strcmp(n, "importModel")) { importModel(c, env); return 1; }
    if (!strcmp(n, "setWordModel")) {
        char *s = evs(c->args.v[0], env), *l = evs(c->args.v[1], env); if (!*s) RT(c->args.v[0], "setWordModel: 모델의 이름이 비어 있습니다"); int g = langCode(l); if (*l && !g) RT(c->args.v[1], "setWordModel: 말 \"%s\" 을(를) 모릅니다 (en · fr · es · it · de · pt · ko · ja · zh · ru · uk · el · ar · fa · he · th · hi · \"\" = 가리지 않음)", l);
        nmNew(s)->lang = g; free(s); free(l); return 1;
    }
    int set = !strcmp(n, "setContext") ? 1 : !strcmp(n, "setSize") ? 2 : !strcmp(n, "setMinCount") ? 3 : !strcmp(n, "setSure") ? 4 : !strcmp(n, "setSeed") ? 5 : 0;
    if (set) {
        static const struct { double lo, hi; const char *w; } RG[] = {{0, 0, ""}, {1, 10, "둘레 낱말 수는 1 ~ 10"}, {4, 200, "숫자 줄의 칸 수는 4 ~ 200"}, {1, 1000, "가장 적은 횟수는 1 ~ 1000"}, {0, 1, "자신의 문턱은 0 ~ 1"}, {0, 1e9, "씨앗은 0 이상"}};
        Nm *m = nmArg(c, 0, env); double x = evn(c->args.v[1], env); if (!(x >= RG[set].lo && x <= RG[set].hi) || (set != 4 && x != floor(x))) RT(c->args.v[1], "%s: %s%s입니다 (받은 값: %g)", n, RG[set].w, set == 4 ? " " : "인 정수", x);
        if (set == 4) { m->sure = x; m->cvOK = 0; return 1; } if (set == 1) m->ctx = (int)x; else if (set == 2) m->size = (int)x; else if (set == 3) m->minc = (int)x; else m->seed = (uint64_t)x + 1;
        if (m->nt || !m->trained) { m->vecOK = 0; m->trained = m->cvOK = 0; } else RT(c, "%s: 불러온 모델 '%s' 은(는) 다시 배울 수 없어 바꿀 수 없습니다 (setSure 만 됨)", n, m->name); return 1;
    }
    if (!strcmp(n, "loadWords")) { loadWords(nmArg(c, 0, env), c, env); return 1; }
    if (!strcmp(n, "addWords")) {
        Nm *m = nmArg(c, 0, env); char *k = evs(c->args.v[1], env), *s = evs(c->args.v[2], env), *p = s; int got = 0; trimIn(k); if (!*k) RT(c->args.v[1], "addWords: 종류가 비어 있습니다 (어느 종류도 아니면 \"-\")");
        while (eachWord(p, &p)) { char *w = p; p = cutWord(p); got += wordAdd(m, w, k, 1); } if (!got) RT(c->args.v[2], "addWords 에 낱말이 없습니다 (예: \"noodles, sushi\")"); m->cvOK = 0; free(k); free(s); return 1;
    }
    if (!strcmp(n, "dropWords") || !strcmp(n, "contextOnly")) {
        Nm *m = nmArg(c, 0, env); char *s = evs(c->args.v[1], env), *p = s; int got = 0;
        while (eachWord(p, &p)) {
            char *w = p; int g; p = cutWord(p); char *k = keyOf(w, NULL, &g); if (!k) continue; got++;
            if (*n == 'c') { if (!inCx(m, k)) { m->cx = jb_realloc(m->cx, sizeof(char *) * (size_t)(m->ncx + 1)); m->cx[m->ncx++] = k; k = NULL; } }
            else { int hit = 0; for (int i = 0; i < m->nlw; ) if (!strcmp(m->lw[i].w, k)) { free(m->lw[i].w); memmove(&m->lw[i], &m->lw[i + 1], sizeof(LW) * (size_t)(m->nlw - i - 1)); m->nlw--; hit = 1; } else i++; if (!hit) RT(c->args.v[1], "dropWords: 모델 '%s' 의 목록에 '%s' 이(가) 없습니다", m->name, w); }
            free(k);
        }
        if (!got) RT(c->args.v[1], "%s 에 낱말이 없습니다 (예: \"trailer\")", n); m->cvOK = 0; free(s);
        if (*n == 'd') for (int k = 0; k < m->nk; ) { int u = 0; for (int i = 0; i < m->nlw; i++) u |= m->lw[i].k == k; if (u) { k++; continue; } free(m->kind[k]); memmove(&m->kind[k], &m->kind[k + 1], sizeof(char *) * (size_t)(m->nk - k - 1)); m->nk--; for (int i = 0; i < m->nlw; i++) m->lw[i].k -= m->lw[i].k > k; }
        return 1;
    }
    if (!strcmp(n, "addTexts")) { addTexts(nmArg(c, 0, env), c, env); return 1; }
    if (!strcmp(n, "setCell")) { setCell(nmArg(c, 0, env), c, env); return 1; }
    if (!strcmp(n, "saveWords")) { saveWords(nmArg(c, 0, env), c, env); return 1; }
    if (!strcmp(n, "train")) { train(nmArg(c, 0, env), c); return 1; }
    if (!strcmp(n, "askWords")) { askWords(nmReady(c, env), c, env); return 1; }
    if (!strcmp(n, "markKind")) { markKind(nmReady(c, env), c, env); return 1; }
    if (!strcmp(n, "exportModel")) { exportModel(nmReady(c, env), c, env); return 1; }
    return 0;
}
static Value kind_query(Node *e, Env *env) {   /* kind · kindOf · metric · nearWords · mixedWords · explain */
    const char *n = e->name; Nm *m = nmReady(e, env);
    if (!strcmp(n, "metric")) {
        static const char *NM_[] = {"accuracy", "unseen", "word", "answered", "sure", "found", "texts", "sentences", "words", "vocab"}; char *s = evs(e->args.v[1], env); int i = 0; while (i < 10 && strcmp(NM_[i], s)) i++;
        if (i == 10) RT(e->args.v[1], "metric 의 둘째 값은 accuracy · unseen · word · answered · sure · found · texts · sentences · words · vocab 입니다 (받은 값: \"%s\")", s); free(s);
        if (i < 6) { crossVal(m, e); return v_num(m->m[i]); } return v_num(i == 6 ? m->ntext : i == 7 ? m->nsent : i == 8 ? m->nword : m->V);
    }
    if (!strcmp(n, "mixedWords")) { double x = evn(e->args.v[1], env); crossVal(m, e); Value l = v_list(0); for (int i = 0; i < m->nmix && i < x; i++) list_push(l.u.l, v_str(m->mix[i])); return l; }
    if (!strcmp(n, "kindOf") || !strcmp(n, "nearWords")) {
        char *s = evs(e->args.v[1], env), b[256]; int g, two; trimIn(s); char *k = keyOf(baseOf(s, m->lang, b, sizeof b) ? b : s, NULL, &g); if (!k) RT(e->args.v[1], "%s 에 낱말이 없습니다 (받은 값: \"%s\")", n, s); int v = vocAt(&m->v, k); Value r;
        if (*n == 'n') { double x = evn(e->args.v[2], env); r = v_list(0); if (v >= 0) { Rk *R = jb_alloc(sizeof(Rk) * (size_t)m->V); int q = 0; for (int i = 0; i < m->V; i++) if (i != v) { R[q].i = i; R[q++].v = cosX(m, v, i); } qsort(R, (size_t)q, sizeof(Rk), byRk); for (int i = 0; i < q && i < x; i++) list_push(r.u.l, v_str(m->v.s[R[i].i])); free(R); } }
        else { int l = listed(m, k, &two); if (l >= 0 && !two) r = v_str(isNone(m->kind[l]) ? "" : m->kind[l]); else if (v < 0) r = v_str(""); else { double p[64]; lrProb(m->W2, m->tk, m->dim, m->X + (size_t)v * m->dim, p); int q = argmax(p, m->tk); r = v_str(p[q] >= m->sure && !isNone(m->tkind[q]) ? m->tkind[q] : ""); } }
        free(s); free(k); return r;
    }
    /* kind(모델, 자리) · explain(모델, 자리) */
    char *path = evs(e->args.v[1], env); int k, par; JwDoc *d = jwx_at(path, e->args.v[1], &k, &par); if (!jwx_get(d, k, Fw)) RT(e->args.v[1], "%s 의 자리는 어절 소켓입니다 — \"문서/항목/문장/어절\" (받은 값: \"%s\" · 이 소켓에는 '%s' 칸이 없습니다)", n, path, Fw);
    Sent s = {par ? par : k, !par, 0}; Ctx t = {0}; char **key; int *sock, at = -1; s.l = sentLang(d, &s); readSent(m, d, &s, s.l, &t, &key, &sock); for (int i = 0; i < t.n; i++) if (sock[i] == k) at = i;
    Value r; double p = 0; const char *kd = at < 0 ? "" : ask1(m, &t, at, key[at], &p);
    if (!strcmp(n, "kind")) r = v_str(isNone(kd) ? "" : kd);
    else if (at < 0) r = v_str("");
    else {   /* 로짓 차 (첫째 − 둘째) 를 낱말마다 나눠 가진 몫으로 */
        int F = NF(m), D = m->dim, two, cx = inCx(m, key[at]), li = listed(m, key[at], &two); float *f = jb_alloc(sizeof(float) * (size_t)F); double q[64]; feat(m, &t, at, !cx, f); lrProb(m->W, m->tk, F, f, q); int a = argmax(q, m->tk); double pa = q[a]; q[a] = -1; int b = argmax(q, m->tk);
        const float *A = m->W + (size_t)a * (F + 1), *B = m->W + (size_t)b * (F + 1); Rk *R = jb_alloc(sizeof(Rk) * (size_t)(t.n + 1)); int nr = 0; double own = 0, sh = 0; for (int i = 0; i < D; i++) own += f[i] * (A[i] - B[i]); for (int i = 5 * D; i < F; i++) sh += f[i] * (A[i] - B[i]);
        for (int sd = 0; sd < 2; sd++) {
            int st = sd ? 1 : -1; double g = 0; for (int dd = 0, z = at + st; dd < m->ctx + 2 && z >= 0 && z < t.n; dd++, z += st) if (t.ix[z] >= 0 && t.id[z] != t.id[at]) g += gate(m, t.ix[z], dd);
            for (int dd = 0, z = at + st; dd < m->ctx + 2 && z >= 0 && z < t.n; dd++, z += st) { if (t.ix[z] < 0) continue; double v = 0; const float *x = m->X + (size_t)t.ix[z] * D; if (t.id[z] != t.id[at]) { int o = D * (1 + sd); for (int i = 0; i < D; i++) v += 1.5 / g * gate(m, t.ix[z], dd) * x[i] * (A[o + i] - B[o + i]); } if (!dd) { int o = D * (3 + sd); for (int i = 0; i < D; i++) v += 0.5 * x[i] * (A[o + i] - B[o + i]); } R[nr].i = z; R[nr++].v = v; }
        }
        R[nr].i = -1; R[nr++].v = own; R = jb_realloc(R, sizeof(Rk) * (size_t)(nr + 1)); R[nr].i = -2; R[nr++].v = sh; qsort(R, (size_t)nr, sizeof(Rk), byRk);
        char *o = li >= 0 && !two && !cx ? jb_fmt("%s (목록)", m->kind[li]) : jb_fmt("%s %.2f · %s %.2f", m->tkind[a], pa, m->tkind[b], q[b]);
        for (int i = 0, w = 0; i < nr && w < 6; i++) { if (fabs(R[i].v) < 0.05) continue; char *z = jb_fmt("%s%s%s %+.1f", o, w++ ? " · " : " ← ", R[i].i == -1 ? "(낱말)" : R[i].i == -2 ? "(꼴)" : key[R[i].i], R[i].v); free(o); o = z; }
        r = v_strown(o); free(f); free(R);
    }
    sentEnd(&t, key, sock); ctxFree(&t); free(path); return r;
}
