/* text/write.c — 문장 만들기 (NeuronPP · Use NeuronPP call npp; · 0.11.1 · nplus.c 가 포함하는 조각) · 설계와 잰 값: docs/design/NeuronPP.md
 *   배우기: 글 → 문장 → 조각 (낱말 · 쉼표 · 마침표) → "앞의 N−1 조각 다음에 무엇이 왔나" 를 셈 (끼워 맞춘 크네저-나이)
 *   만들기: write · writeFrom = 문장 처음부터 확률대로 하나씩 · 읽은 문장 그대로는 버림
 *   compose (영어): 동사 하나 + 낱말 둘 → 주어 · 동사 (과거형) · 목적어 사이에 흔한 낱말 (기능어) 을 0 ~ 2 개 끼운 것 가운데 확률이 가장 높은 문장 (빔)
 *     점수 = λ · 낱말 모델 + (1 − λ) · 갈래 모델 — 갈래 = 앞뒤에 오는 흔한 낱말이 비슷한 낱말 묶음 (k-평균 · 스스로 만듦)
 *     (boy, ate) 처럼 글에 붙어 나온 적 없는 낱말 쌍도 "이름씨 갈래 다음 움직씨 갈래" 로 받쳐 줌
 *   조각 번호는 16 비트 · n-낱말 하나 = 64 비트 키 (오래된 조각이 높은 자리) → 정렬된 배열에서 이분 찾기 */
enum { T_BOS, T_EOS, T_U, T_UC, T_ING, T_ED, T_LY, T_S, T_NUM, T_NSH, WMAXV = 60000, WLEN = 64, BEAM = 10, RARE = 30, HELD = 500, MAXTOK = 40 };
static const char *SHAPE[T_NSH] = {"<s>", "</s>", "<u>", "<U>", "<u-ing>", "<u-ed>", "<u-ly>", "<u-s>", "<num>"};
#define LAM 0.5
#define PRD 0.1

/* ---------- 정렬 ---------- */
static void radix64(uint64_t *a, size_t n) {   /* 작은 것부터 · 모두 같은 자리는 건너뜀 */
    if (n < 2) return; uint64_t *b = jb_alloc(sizeof(uint64_t) * n), all = 0, any = ~(uint64_t)0; for (size_t i = 0; i < n; i++) { all |= a[i]; any &= a[i]; }
    uint64_t *s = a, *d = b;
    for (int sh = 0; sh < 64; sh += 8) {
        if (((all ^ any) >> sh & 255) == 0) continue; size_t cnt[257] = {0};
        for (size_t i = 0; i < n; i++) cnt[(s[i] >> sh & 255) + 1]++; for (int i = 0; i < 256; i++) cnt[i + 1] += cnt[i];
        for (size_t i = 0; i < n; i++) d[cnt[s[i] >> sh & 255]++] = s[i]; uint64_t *t = s; s = d; d = t;
    }
    if (s != a) memcpy(a, s, sizeof(uint64_t) * n); free(b);
}

/* ---------- 끼워 맞춘 크네저-나이 ---------- */
typedef struct { uint64_t *k; float *c; size_t n; uint64_t *hk; float *tot, *gam; size_t *at; size_t nh; double D[3]; } KnO;   /* 한 차수: 키 · 센 수 / 앞 조각마다 합 · 덜어 낸 몫 · 시작 자리 */
typedef struct { int N; KnO o[5]; double u; } Kn;   /* o[1 .. N] · 꼭대기 = 센 수, 아래 = 앞에 온 조각의 가짓수 */
static void knFree(Kn *k) { for (int i = 1; i <= 4; i++) { free(k->o[i].k); free(k->o[i].c); free(k->o[i].hk); free(k->o[i].tot); free(k->o[i].gam); free(k->o[i].at); } memset(k, 0, sizeof *k); }
static size_t runs(uint64_t *k, float **c, size_t n) {   /* 정렬된 키 → 서로 다른 키 + 몇 번 */
    size_t m = 0; float *o = jb_alloc(sizeof(float) * (n + 1));
    for (size_t i = 0; i < n; ) { size_t j = i; while (j < n && k[j] == k[i]) j++; k[m] = k[i]; o[m++] = (float)(j - i); i = j; }
    *c = o; return m;
}
static void knFromTop(Kn *k, int N, uint64_t *tk, float *tc, size_t n, int V) {   /* 꼭대기 차수 (정렬 · 서로 다름) 에서 나머지를 만듦 — tk · tc 는 모델이 가짐 */
    memset(k, 0, sizeof *k); k->N = N; k->u = 1.0 / (V + 2); k->o[N].k = tk; k->o[N].c = tc; k->o[N].n = n;
    for (int m = N - 1; m >= 1; m--) {
        KnO *u = &k->o[m + 1], *o = &k->o[m]; uint64_t mask = ((uint64_t)1 << (16 * m)) - 1; o->k = jb_alloc(sizeof(uint64_t) * (u->n + 1));
        for (size_t i = 0; i < u->n; i++) o->k[i] = u->k[i] & mask; radix64(o->k, u->n); o->n = runs(o->k, &o->c, u->n);
    }
    for (int m = 1; m <= N; m++) {
        KnO *o = &k->o[m]; double cc[5] = {0}; for (size_t i = 0; i < o->n; i++) if (o->c[i] <= 4) cc[(int)o->c[i]]++;
        double a = cc[1] + 1e-9, b = cc[2] + 1e-9, c3 = cc[3] + 1e-9, d = cc[4] + 1e-9, Y = a / (a + 2 * b); o->D[0] = 1 - 2 * Y * b / a; o->D[1] = 2 - 3 * Y * c3 / b; o->D[2] = 3 - 4 * Y * d / c3;
        for (int i = 0; i < 3; i++) { if (!(o->D[i] > 0)) o->D[i] = 0; if (o->D[i] > i + 1) o->D[i] = i + 1; }
        size_t nh = 0; for (size_t i = 0; i < o->n; i++) if (!i || o->k[i] >> 16 != o->k[i - 1] >> 16) nh++;
        o->hk = jb_alloc(sizeof(uint64_t) * (nh + 1)); o->tot = jb_alloc(sizeof(float) * (nh + 1)); o->gam = jb_alloc(sizeof(float) * (nh + 1)); o->at = jb_alloc(sizeof(size_t) * (nh + 2)); o->nh = nh; nh = 0;
        for (size_t i = 0; i < o->n; ) { size_t j = i; double t = 0, g = 0; while (j < o->n && o->k[j] >> 16 == o->k[i] >> 16) { t += o->c[j]; g += o->D[o->c[j] >= 3 ? 2 : (int)o->c[j] - 1]; j++; } o->hk[nh] = o->k[i] >> 16; o->tot[nh] = (float)t; o->gam[nh] = (float)g; o->at[nh++] = i; i = j; }
        o->at[nh] = o->n;
    }
}
static void knFromKeys(Kn *k, int N, uint64_t *keys, size_t n, int V) { radix64(keys, n); float *c; size_t m = runs(keys, &c, n); knFromTop(k, N, keys, c, m, V); }
static size_t knHist(const KnO *o, uint64_t hk) {   /* 앞 조각의 자리 · 없으면 (size_t)-1 */
    size_t a = 0, b = o->nh; while (a < b) { size_t m = (a + b) / 2; if (o->hk[m] < hk) a = m + 1; else b = m; }
    return a < o->nh && o->hk[a] == hk ? a : (size_t)-1;
}
static double knP(const Kn *k, const unsigned short *h, int nh, unsigned w) {   /* p(w | h) · h 의 끝이 바로 앞 조각 */
    double q = k->u;
    for (int m = 1; m <= k->N && m - 1 <= nh; m++) {
        const KnO *o = &k->o[m]; uint64_t hk = 0; for (int i = nh - (m - 1); i < nh; i++) hk = hk << 16 | h[i];
        size_t j = knHist(o, hk); if (j == (size_t)-1) break;
        size_t a = o->at[j], b = o->at[j + 1]; uint64_t key = hk << 16 | w; while (a < b) { size_t x = (a + b) / 2; if (o->k[x] < key) a = x + 1; else b = x; }
        double v = a < o->at[j + 1] && o->k[a] == key ? o->c[a] : 0, t = o->tot[j];
        q = (v > 0 ? (v - o->D[v >= 3 ? 2 : (int)v - 1] > 0 ? v - o->D[v >= 3 ? 2 : (int)v - 1] : 0) : 0) / t + o->gam[j] / t * q;
    }
    return q;
}

/* ---------- 모델 ---------- */
typedef struct { char *a, *b; } Like;
typedef struct {
    const char *name; int lang;
    unsigned *tok; size_t nt, ct; int ntext, nsent, nword; Voc all;      /* 읽은 글: 조각 번호 + 1 · 0 = 문장 끝 */
    int order, vocab, minLen, maxLen, copyOK, free_, wantGlue, tense; double wild, fill, vary; uint64_t rng; uint32_t recent[8]; int nrec;   /* vary · recent = 같은 낱말로도 다른 문장 (setVariety) */
    char **block; int nblock; char **link; int nlink; Like *like; int nlike;
    int trained, hasText, told;
    int V; Voc v; double *cnt; unsigned char *glueF, *blockF; int *glue; int ng;   /* 배운 것: 조각 · 몇 번 · 기능어 */
    Kn wm, cm; int K; short *cl; double *ccnt;                             /* 낱말 모델 · 갈래 모델 · 낱말의 갈래 (−1 = 기능어) */
    float *tc[3]; double *tcc[3]; int *csz;                                /* 앞 조각의 종류 (0 문장 처음 · 1 기능어 · 2 그 밖) 마다 센 수 — 낱말 · 갈래 / 갈래의 낱말 수 */
    uint32_t *copy; size_t ncopy;                                          /* 읽은 문장의 해시 (정렬) */
    unsigned short *held; size_t nheld; int nheldS; double ppl, known;     /* 가려 둔 문장 */
    int usedS; size_t usedT;
} Wm;
static Wm **WMS; static int NWM;
static Wm *wmFind(const char *s) { for (int i = 0; i < NWM; i++) if (!strcmp(WMS[i]->name, s)) return WMS[i]; return NULL; }
static Wm *wmArg(Node *c, int at, Env *env) {
    char *s = evs(c->args.v[at], env); Wm *m = wmFind(s); if (!m) RT(c->args.v[at], "%s: 글 모델 '%s' 이(가) 없습니다 (먼저 npp.setWriter(\"%s\", \"en\"); 이나 npp.importModel)", c->name, s, s); free(s); return m;
}
static Wm *wmReady(Node *c, Env *env) { Wm *m = wmArg(c, 0, env); if (!m->trained) RT(c, "%s: 모델 '%s' 은(는) 아직 배우지 않았습니다 (먼저 npp.train(\"%s\");)", c->name, m->name, m->name); return m; }
static void strsFree(char ***v, int *n) { for (int i = 0; i < *n; i++) free((*v)[i]); free(*v); *v = NULL; *n = 0; }
static void wmFreeTrained(Wm *m) {
    vocFree(&m->v); free(m->cnt); free(m->glueF); free(m->blockF); free(m->glue); knFree(&m->wm); knFree(&m->cm); free(m->cl); free(m->ccnt); free(m->copy); free(m->held); free(m->csz); for (int i = 0; i < 3; i++) { free(m->tc[i]); free(m->tcc[i]); m->tc[i] = NULL; m->tcc[i] = NULL; }
    m->csz = NULL; m->cnt = NULL; m->glueF = m->blockF = NULL; m->glue = NULL; m->cl = NULL; m->ccnt = NULL; m->copy = NULL; m->held = NULL; m->V = m->ng = m->K = m->trained = 0; m->ncopy = m->nheld = 0;
}
static void setLinks(Wm *m, const char *s) { strsFree(&m->link, &m->nlink); char *t = jb_strdup(s), *p = t; while (eachWord(p, &p)) { char *w = p; p = cutWord(p); if (*w) { m->link = jb_realloc(m->link, sizeof(char *) * (size_t)(m->nlink + 1)); m->link[m->nlink++] = jb_strdup(w); } } free(t); }
static Wm *wmNew(const char *name) {
    Wm *m = wmFind(name); const char *nm = jb_in(name);
    if (m) { wmFreeTrained(m); vocFree(&m->all); free(m->tok); strsFree(&m->block, &m->nblock); strsFree(&m->link, &m->nlink); for (int i = 0; i < m->nlike; i++) { free(m->like[i].a); free(m->like[i].b); } free(m->like); }
    else { m = jb_alloc(sizeof *m); WMS = jb_realloc(WMS, sizeof(Wm *) * (size_t)(NWM + 1)); WMS[NWM++] = m; }
    memset(m, 0, sizeof *m); m->name = nm; m->order = 2; m->vocab = 20000; m->minLen = 3; m->maxLen = 15; m->wantGlue = 100; m->wild = 1; m->fill = 0.6; m->hasText = 1;
    char *t = jb_rand_token(16); m->rng = strtoull(t, NULL, 16) | 1; free(t); setLinks(m, "and, but, so, because, when, while"); return m;
}
static double wRnd(Wm *m) { m->rng ^= m->rng >> 12; m->rng ^= m->rng << 25; m->rng ^= m->rng >> 27; return (double)((m->rng * 2685821657736338717ULL) >> 11) / 9007199254740992.0; }

/* ---------- 글 → 조각 ---------- */
static int isEndP(const char *s) { return (s[0] == '.' || s[0] == '!' || s[0] == '?') && !s[1]; }
static int isPunctTok(const char *s) { return s[0] && !s[1] && strchr(",.!?;:", s[0]); }
static int capStr(const char *s) { U c; sjDec((const unsigned char *)s, &c); return sjCase(c) > 0; }
static char *lowStr(const char *s) { int n; U *t = decode(s, &n); char *o = jb_alloc((size_t)n * 4 + 1); int m = 0; for (int i = 0; i < n; i++) m += sjEnc(lowU(t[i]), o + m); o[m] = 0; free(t); return o; }
static int shapeOf(const char *w) {
    size_t n = strlen(w); if (*w >= '0' && *w <= '9') return T_NUM; if (capStr(w)) return T_UC;
    if (n > 5 && !strcmp(w + n - 3, "ing")) return T_ING; if (n > 4 && !strcmp(w + n - 2, "ed")) return T_ED; if (n > 4 && !strcmp(w + n - 2, "ly")) return T_LY; if (n > 3 && w[n - 1] == 's') return T_S; return T_U;
}
typedef struct { char **v; int n, cap; } Toks;
static void tokAdd(Toks *T, const char *s, size_t n) { if (T->n == T->cap) { T->cap = T->cap ? T->cap * 2 : 32; T->v = jb_realloc(T->v, sizeof(char *) * (size_t)T->cap); } char *o = jb_alloc(n + 1); memcpy(o, s, n); o[n] = 0; T->v[T->n++] = o; }
static void toksFree(Toks *T) { for (int i = 0; i < T->n; i++) free(T->v[i]); free(T->v); T->v = NULL; T->n = T->cap = 0; }
static void eojToks(const char *w, const char *e, Toks *T) {   /* 어절 하나 → 낱말 (’ → ') + 뒤 부호의 첫 , . ! ? ; : */
    if (w && *w) { size_t n = strlen(w); char *o = jb_alloc(n + 1); size_t m = 0; for (size_t i = 0; i < n; ) { if ((unsigned char)w[i] == 0xE2 && (unsigned char)w[i + 1] == 0x80 && (unsigned char)w[i + 2] == 0x99) { o[m++] = '\''; i += 3; } else o[m++] = w[i++]; } if (m <= 60) tokAdd(T, o, m); else tokAdd(T, "<u>", 3); free(o); }
    if (e) { const char *p = strpbrk(e, ",.!?;:"); if (p) tokAdd(T, p, 1); }
}
static void textToks(const char *s, Toks *T) {   /* 글 하나를 문장으로 나누지 않고 조각으로 (writeFrom · isCopy · nextWords) */
    int n; U *t = decode(s, &n); SjW *W = jb_alloc(sizeof(SjW) * (size_t)(n + 1)); int nw = sjWords(t, n, W);
    for (int i = 0; i < nw; i++) {
        char *w = jb_alloc((size_t)(W[i].we - W[i].ws) * 4 + 1), *e = jb_alloc((size_t)(W[i].z - W[i].we) * 4 + 1); int a = 0, b = 0;
        for (int q = W[i].ws; q < W[i].we; q++) a += sjEnc(t[q], w + a); for (int q = W[i].we; q < W[i].z; q++) b += sjEnc(t[q], e + b); w[a] = e[b] = 0; eojToks(w, e, T); free(w); free(e);
    }
    free(W); free(t);
}
static void wTokPut(Wm *m, unsigned x) { if (m->nt == m->ct) { m->ct = m->ct ? m->ct * 2 : 1 << 16; m->tok = jb_realloc(m->tok, sizeof(unsigned) * m->ct); } m->tok[m->nt++] = x; }
static void wFeedItem(Wm *m, JwDoc *d, int k, Sents *S, Toks *T) {
    S->n = 0; findSents(d, k, S); int near = 0, any = 0;
    if (m->lang) for (int i = 0; i < S->n; i++) { S->v[i].l = sentLang(d, &S->v[i]); near |= S->v[i].l == m->lang; }
    for (int i = 0; i < S->n; i++) {
        Sent *s = &S->v[i]; if (m->lang && s->l != m->lang && !(near && (s->l == L_LAT || !s->l))) continue;
        int nw = nWords(d, s), low = 0, let = 0; T->n = 0; for (int q = 0; q < nw; q++) { int x = wordAt(d, s, q); eojToks(jwx_get(d, x, Fw), jwx_get(d, x, Fe), T); }
        for (int q = 0; q < T->n; q++) for (const unsigned char *p = (const unsigned char *)T->v[q]; *p; p++) { low |= *p >= 'a' && *p <= 'z'; let |= (*p >= 'A' && *p <= 'Z') || *p >= 0x80; }
        if (T->n >= 2 && T->n <= MAXTOK && (low || !let)) {   /* 너무 짧거나 긴 문장 · 큰 글자뿐인 문장은 읽지 않음 */
            for (int q = 0; q < T->n; q++) { int id = vocAdd(&m->all, T->v[q]); wTokPut(m, (unsigned)id + 1); m->nword += !isPunctTok(T->v[q]); }
            wTokPut(m, 0); m->nsent++; any = 1;
        }
        for (int q = 0; q < T->n; q++) free(T->v[q]);
    }
    T->n = 0; if (any) m->ntext++;
}
static void wAddTexts(Wm *m, Node *c, Env *env, int one) {
    char *s = evs(c->args.v[1], env); size_t n = strlen(s); int csv = !one && n > 4 && !strcmp(s + n - 4, ".csv"), t0 = m->ntext, s0 = m->nsent, w0 = m->nword; Sents S = {0}; Toks T = {0};
    if (!m->hasText) RT(c, "%s: 모델 '%s' 은(는) 파일에서 불러와 읽은 글이 없습니다 — 더 가르치려면 npp.setWriter 로 새로 만들어 글을 다시 넣으십시오", c->name, m->name);
    if (!one && csv != (c->args.n > 2)) RT(c->args.v[csv ? 1 : 2], csv ? "addTexts: CSV 는 글이 든 열을 셋째 값으로 적습니다 (예: npp.addTexts(\"%s\", \"%s\", \"text\");)" : "addTexts: 셋째 값 (열) 은 .csv 파일에만 씁니다", m->name, s);
    if (one) { JwDoc *d = jwx_tmp(); jwx_reset(d, 0); splitInto(d, s, c); wFeedItem(m, d, jwx_kid(d, 0, 0), &S, &T); jwx_free(d); }
    else if (csv) {
        char *in = pathArg(c, 1, env, 0); Value col = ev(c->args.v[2], env); void *src = jwx_src(in, c); Csv r = {0}; int sep = csvSep(src), f = csvCol(src, sep, &r, &col, in, c, 2); JwDoc *d = jwx_tmp();
        while (csvRow(src, sep, &r, c)) if (f < r.nf) { jwx_reset(d, 0); splitInto(d, r.s + r.at[f], c); wFeedItem(m, d, jwx_kid(d, 0, 0), &S, &T); }
        jwx_srcEnd(src); jwx_free(d); free(r.s); free(r.at); v_free(&col); free(in);
    } else if (isJw(s)) { char *p = pathArg(c, 1, env, 1); JwDoc *d = jwx_open(p, c, env); int k = jwx_count(d); for (int i = 0; i < k; i++) { JwDoc *t = jwx_item(d, i, c); wFeedItem(m, t, jwx_kid(t, 0, 0), &S, &T); } jwx_free(d); free(p); }
    else { JwDoc *d = jwx_doc(c->args.v[1], env, 'm', c->name); for (int i = 0; i < jwx_nkids(d, 0); i++) wFeedItem(m, d, jwx_kid(d, 0, i), &S, &T); }
    free(S.v); free(T.v);
    if (!one && m->nsent == s0) RT(c->args.v[1], "addTexts: '%s' 에 쓸 문장이 없습니다 (모델 '%s' 은(는) \"%s\" 문장만 읽습니다 · 조각이 2 ~ %d개인 문장만)", s, m->name, LNAME[m->lang], MAXTOK);
    if (!one) rt_sys("📖 %s → 글 모델 '%s' (글 %d개 · 문장 %d개 · 낱말 %d개)", s, m->name, m->ntext - t0, m->nsent - s0, m->nword - w0); free(s);
}

/* ---------- 읽은 문장의 해시 (베끼지 않기) — 첫 조각은 작은 글자로 ---------- */
static uint32_t hashTok(uint32_t h, const char *s, int first) {
    if (first) { char *l = lowStr(s); for (const char *p = l; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u; free(l); } else for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    return (h ^ 31) * 16777619u;
}
static int copyHas(const Wm *m, uint32_t h) { size_t a = 0, b = m->ncopy; while (a < b) { size_t x = (a + b) / 2; if (m->copy[x] < h) a = x + 1; else b = x; } return a < m->ncopy && m->copy[a] == h; }

/* ---------- 낱말의 갈래 (k-평균 · 드문드문한 줄) ---------- */
typedef struct { const size_t *rp; const unsigned short *ci; const float *vv; const float *xn; const float *C; const double *cn; int K, D; int *lab; float *d2; int one; } KmX;
static void kmAssign(void *cx, int a, int b) {   /* 점마다 가장 가까운 중심 (one ≥ 0: 그 중심까지의 거리로 d2 를 줄임) */
    KmX *x = cx;
    for (int i = a; i < b; i++) {
        if (x->one >= 0) { const float *c = x->C + (size_t)x->one * x->D; double dot = 0; for (size_t q = x->rp[i]; q < x->rp[i + 1]; q++) dot += x->vv[q] * c[x->ci[q]]; double d = x->xn[i] - 2 * dot + x->cn[x->one]; if (d < 0) d = 0; if (d < x->d2[i]) x->d2[i] = (float)d; continue; }
        int best = 0; double bd = 1e300;
        for (int k = 0; k < x->K; k++) { const float *c = x->C + (size_t)k * x->D; double dot = 0; for (size_t q = x->rp[i]; q < x->rp[i + 1]; q++) dot += x->vv[q] * c[x->ci[q]]; double d = x->cn[k] - 2 * dot; if (d < bd) { bd = d; best = k; } }
        x->lab[i] = best;
    }
}
static void classSums(Wm *m) {   /* ct → 갈래마다의 합 · 갈래의 낱말 수 */
    m->csz = jb_calloc(sizeof(int) * (size_t)(m->K + 1)); for (int t = 0; t < 3; t++) m->tcc[t] = jb_calloc(sizeof(double) * (size_t)(m->K + 1));
    for (int i = 0; i < m->V; i++) if (m->cl[i] >= 0) { m->csz[m->cl[i]]++; for (int t = 0; t < 3; t++) m->tcc[t][m->cl[i]] += m->tc[t][i]; }
}
static void classes(Wm *m, const unsigned short *seq, size_t ns) {   /* seq = 배운 문장들 (… EOS 로 끝남) */
    int V = m->V, T = V < 300 ? V : 300, np = 0, *pt = jb_alloc(sizeof(int) * (size_t)V), *col = jb_alloc(sizeof(int) * (size_t)V), *ord = jb_alloc(sizeof(int) * (size_t)V);
    m->cl = jb_alloc(sizeof(short) * (size_t)V); m->K = 0;
    for (int i = 0; i < V; i++) { pt[i] = i >= 2 && !m->glueF[i] && m->cnt[i] > 0 ? np++ : -1; m->cl[i] = -1; col[i] = -1; ord[i] = i; }
    int K = np / 8 < 200 ? np / 8 : 200; if (K < 2) { free(pt); free(col); free(ord); return; }
    for (int i = 1; i < V; i++) { int x = ord[i], j = i; while (j > 0 && m->cnt[ord[j - 1]] < m->cnt[x]) { ord[j] = ord[j - 1]; j--; } ord[j] = x; }   /* 조각은 이미 흔한 차례에 가까워 빠름 */
    for (int i = 0; i < T; i++) col[ord[i]] = i; free(ord);
    uint64_t *key = jb_alloc(sizeof(uint64_t) * (2 * ns + 2)); size_t nk = 0; unsigned a = T_BOS;
    for (size_t i = 0; i < ns; i++) { unsigned b = seq[i]; if (pt[a] >= 0 && col[b] >= 0) key[nk++] = (uint64_t)pt[a] << 16 | (unsigned)col[b]; if (pt[b] >= 0 && col[a] >= 0) key[nk++] = (uint64_t)pt[b] << 16 | (unsigned)(T + col[a]); a = b == T_EOS ? T_BOS : b; }
    radix64(key, nk); float *vv; size_t nz = runs(key, &vv, nk); size_t *rp = jb_calloc(sizeof(size_t) * (size_t)(np + 1)); unsigned short *ci = jb_alloc(sizeof(unsigned short) * (nz + 1));
    for (size_t i = 0; i < nz; i++) { rp[(key[i] >> 16) + 1]++; ci[i] = (unsigned short)(key[i] & 0xFFFF); } for (int i = 0; i < np; i++) rp[i + 1] += rp[i]; free(key);
    float *xn = jb_calloc(sizeof(float) * (size_t)np), *w = jb_alloc(sizeof(float) * (size_t)np); int D = 2 * T;
    for (int i = 0, p = 0; i < V; i++) if (pt[i] >= 0) {   /* 뒤: 그 낱말 수로 나눔 · 앞: 합으로 나눔 · 제곱근 */
        double sp = 0; for (size_t q = rp[p]; q < rp[p + 1]; q++) if (ci[q] >= T) sp += vv[q];
        for (size_t q = rp[p]; q < rp[p + 1]; q++) { vv[q] = (float)sqrt(ci[q] < T ? vv[q] / m->cnt[i] : vv[q] / sp); xn[p] += vv[q] * vv[q]; }
        w[p++] = (float)sqrt(m->cnt[i] + 1);
    }
    float *C = jb_calloc(sizeof(float) * (size_t)K * D), *d2 = jb_alloc(sizeof(float) * (size_t)np); double *cn = jb_calloc(sizeof(double) * (size_t)K); int *lab = jb_calloc(sizeof(int) * (size_t)np);
    KmX x = {rp, ci, vv, xn, C, cn, K, D, lab, d2, 0}; uint64_t r = 0x9E3779B97F4A7C15ULL;
    for (int i = 0; i < np; i++) d2[i] = 1e30f;
    for (int k = 0; k < K; k++) {   /* k-평균++: 첫 중심 = 가장 흔한 낱말 · 다음부터는 멀수록 잘 뽑힘 (씨앗은 늘 같음) */
        int pick = 0;
        if (k) { double tot = 0; for (int i = 0; i < np; i++) tot += (double)w[i] * d2[i]; r ^= r >> 12; r ^= r << 25; r ^= r >> 27; double z = (double)((r * 2685821657736338717ULL) >> 11) / 9007199254740992.0 * tot, acc = 0; pick = np - 1; for (int i = 0; i < np; i++) { acc += (double)w[i] * d2[i]; if (acc > z) { pick = i; break; } } }
        else { for (int i = 1; i < np; i++) if (w[i] > w[pick]) pick = i; }
        float *c = C + (size_t)k * D; for (size_t q = rp[pick]; q < rp[pick + 1]; q++) c[ci[q]] = vv[q]; cn[k] = xn[pick]; x.one = k; jb_pfor(np, kmAssign, &x, 2000);
    }
    double *sum = jb_alloc(sizeof(double) * (size_t)K * D), *ws = jb_alloc(sizeof(double) * (size_t)K); x.one = -1;
    for (int it = 0; it < 12; it++) {
        jb_pfor(np, kmAssign, &x, 500); memset(sum, 0, sizeof(double) * (size_t)K * D); memset(ws, 0, sizeof(double) * (size_t)K);
        for (int i = 0; i < np; i++) { double *s = sum + (size_t)lab[i] * D; for (size_t q = rp[i]; q < rp[i + 1]; q++) s[ci[q]] += (double)w[i] * vv[q]; ws[lab[i]] += w[i]; }
        for (int k = 0; k < K; k++) if (ws[k] > 0) { float *c = C + (size_t)k * D; double n2 = 0; for (int j = 0; j < D; j++) { c[j] = (float)(sum[(size_t)k * D + j] / ws[k]); n2 += (double)c[j] * c[j]; } cn[k] = n2; }
    }
    jb_pfor(np, kmAssign, &x, 500);
    m->K = K; m->ccnt = jb_calloc(sizeof(double) * (size_t)K); for (int i = 0; i < V; i++) if (pt[i] >= 0) { m->cl[i] = (short)lab[pt[i]]; m->ccnt[lab[pt[i]]] += m->cnt[i]; }
    for (int t = 0; t < 3; t++) m->tc[t] = jb_calloc(sizeof(float) * (size_t)V); a = T_BOS;
    for (size_t i = 0; i < ns; i++) { unsigned b = seq[i]; m->tc[a == T_BOS ? 0 : m->glueF[a] ? 1 : 2][b]++; a = b == T_EOS ? T_BOS : b; }
    classSums(m);
    free(pt); free(col); free(rp); free(ci); free(vv); free(xn); free(w); free(C); free(d2); free(cn); free(lab); free(sum); free(ws);
}
static unsigned clTok(const Wm *m, unsigned i) { return m->cl[i] < 0 ? i : (unsigned)(m->V + m->cl[i]); }

/* ---------- 배우기 ---------- */
static void applyBlock(Wm *m) {   /* 막은 낱말 → blockF · 끼울 기능어의 줄 (glueF 가운데 막지 않은 것) */
    int V = m->V; free(m->blockF); free(m->glue); m->blockF = jb_calloc((size_t)V); m->glue = jb_alloc(sizeof(int) * (size_t)(V + 1)); m->ng = 0;
    for (int i = 0; i < m->nblock; i++) { int id = vocAt(&m->v, m->block[i]); if (id >= T_NSH) m->blockF[id] = 1; char *l = lowStr(m->block[i]); id = vocAt(&m->v, l); if (id >= T_NSH) m->blockF[id] = 1; free(l); }
    for (int i = T_NSH; i < V; i++) if (m->glueF[i] && !m->blockF[i]) m->glue[m->ng++] = i;
}
static void pickGlue(Wm *m) {   /* 기능어 = 가장 흔한 조각 (조각 번호가 흔한 차례) */
    free(m->glueF); m->glueF = jb_calloc((size_t)m->V); for (int i = T_NSH, k = 0; i < m->V && k < m->wantGlue; i++, k++) m->glueF[i] = 1; applyBlock(m);
}
static double heldPpl(Wm *m) {
    double l = 0; size_t n = 0, kn = 0; unsigned short h[4]; int nh = m->wm.N - 1; for (int i = 0; i < nh; i++) h[i] = T_BOS;
    for (size_t i = 0; i < m->nheld; i++) { unsigned w = m->held[i]; l -= log(knP(&m->wm, h, nh, w)); n++; if (w == T_EOS) { for (int q = 0; q < nh; q++) h[q] = T_BOS; } else { kn += w >= T_NSH; for (int q = 0; q + 1 < nh; q++) h[q] = h[q + 1]; if (nh) h[nh - 1] = (unsigned short)w; } }
    m->known = n > (size_t)m->nheldS ? (double)kn / (double)(n - (size_t)m->nheldS) : 0; return n ? exp(l / (double)n) : 0;
}
static void wTrain(Wm *m, Node *c) {
    if (!m->hasText) RT(c, "train: 모델 '%s' 은(는) 파일에서 불러와 읽은 글이 없습니다 (불러온 모델은 만들기만 합니다)", m->name);
    if (!m->nsent) RT(c, "train: 읽힐 글이 없습니다 — npp.addTexts(\"%s\", \"글.csv\", \"열\"); 을 먼저 부르십시오", m->name);
    wmFreeTrained(m); int A = m->all.n, N = m->order + 1; double *nf = jb_calloc(sizeof(double) * (size_t)A), *C = jb_calloc(sizeof(double) * (size_t)A);
    for (size_t i = 0, st = 1; i < m->nt; i++) { if (!m->tok[i]) { st = 1; continue; } if (!st) nf[m->tok[i] - 1]++; st = 0; }
    unsigned *seq = jb_alloc(sizeof(unsigned) * (m->nt + 1));   /* 문장 첫 조각: 다른 자리에서 작은 글자가 더 흔하면 작은 글자로 */
    for (size_t i = 0, st = 1; i < m->nt; i++) {
        unsigned x = m->tok[i]; if (!x) { seq[i] = 0; st = 1; continue; }
        if (st) { const char *a = m->all.s[x - 1]; if (capStr(a) && strcmp(a, "I") && strncmp(a, "I'", 2)) { char *l = lowStr(a); int b = vocAt(&m->all, l); if (b >= 0 && nf[b] > nf[x - 1]) x = (unsigned)b + 1; free(l); } }
        seq[i] = x; st = 0;
    }
    /* 스무 문장마다 하나를 가려 둠 (HELD 개까지) — 나머지로 셈 */
    unsigned char *hold = jb_calloc((size_t)m->nsent + 1); int nh = 0; if (m->nsent >= 40) for (int s = 19; s < m->nsent && nh < HELD; s += 20) { hold[s] = 1; nh++; }
    { int s = 0; for (size_t i = 0; i < m->nt; i++) { if (!seq[i]) s++; else if (!hold[s]) C[seq[i] - 1]++; } }
    int *ord = jb_alloc(sizeof(int) * (size_t)A); uint64_t *sk = jb_alloc(sizeof(uint64_t) * (size_t)(A + 1)); for (int i = 0; i < A; i++) sk[i] = (uint64_t)(0xFFFFFFFFu - (unsigned)C[i]) << 32 | (unsigned)i; radix64(sk, (size_t)A); for (int i = 0; i < A; i++) ord[i] = (int)(sk[i] & 0xFFFFFFFFu); free(sk);
    int *id = jb_alloc(sizeof(int) * (size_t)A), V = T_NSH; for (int i = 0; i < T_NSH; i++) vocAdd(&m->v, SHAPE[i]);
    for (int i = 0; i < A; i++) id[i] = -1;
    for (int i = 0; i < A && V < T_NSH + m->vocab; i++) { int r = ord[i]; if (C[r] < 2) break; if (vocAt(&m->v, m->all.s[r]) >= 0) continue; id[r] = vocAdd(&m->v, m->all.s[r]); V++; }
    for (int i = 0; i < A; i++) if (id[i] < 0) id[i] = shapeOf(m->all.s[i]);
    free(ord); if (V - T_NSH < 20) { free(nf); free(C); free(seq); free(hold); free(id); vocFree(&m->v); RT(c, "train: 글이 너무 적습니다 — 두 번 넘게 나온 낱말이 %d개뿐입니다 (문장 %d개)", V - T_NSH, m->nsent); }
    m->V = V; m->cnt = jb_calloc(sizeof(double) * (size_t)V);
    /* 조각 번호의 줄 · n-낱말 키 · 가려 둔 줄 · 해시 */
    size_t cap = m->nt + 2; unsigned short *ids = jb_alloc(sizeof(unsigned short) * cap), *held = jb_alloc(sizeof(unsigned short) * cap); uint64_t *key = jb_alloc(sizeof(uint64_t) * cap), *hs = jb_alloc(sizeof(uint64_t) * ((size_t)m->nsent + 1));
    size_t ni = 0, nhd = 0, nk = 0, nhs = 0; uint64_t mask = N < 4 ? ((uint64_t)1 << (16 * N)) - 1 : ~(uint64_t)0, win = 0; uint32_t h = 2166136261u; int s = 0, first = 1; m->usedS = 0; m->usedT = 0;
    for (size_t i = 0; i < m->nt; i++) {
        unsigned x = seq[i]; unsigned w = x ? (unsigned)id[x - 1] : T_EOS;
        if (hold[s]) held[nhd++] = (unsigned short)w;
        else { ids[ni++] = (unsigned short)w; win = (win << 16 | w) & mask; key[nk++] = win; m->cnt[w]++; m->usedT++; if (x) h = hashTok(h, m->all.s[x - 1], first); else { hs[nhs++] = h; m->cnt[T_BOS]++; m->usedS++; } }
        first = 0; if (!x) { s++; win = 0; h = 2166136261u; first = 1; }
    }
    free(nf); free(C); free(seq); free(hold); free(id);
    knFromKeys(&m->wm, N, key, nk, V);
    radix64(hs, nhs); m->copy = jb_alloc(sizeof(uint32_t) * (nhs + 1)); m->ncopy = 0; for (size_t i = 0; i < nhs; i++) if (!i || (uint32_t)hs[i] != (uint32_t)hs[i - 1]) m->copy[m->ncopy++] = (uint32_t)hs[i]; free(hs);
    m->held = jb_realloc(held, sizeof(unsigned short) * (nhd + 1)); m->nheld = nhd; m->nheldS = nh;
    pickGlue(m); classes(m, ids, ni);
    if (m->K) {   /* 갈래 모델: 기능어는 그대로 · 나머지는 갈래 번호 (4-낱말) */
        uint64_t *ck = jb_alloc(sizeof(uint64_t) * (ni + 1)); uint64_t w4 = 0; for (size_t i = 0; i < ni; i++) { w4 = w4 << 16 | clTok(m, ids[i]); ck[i] = w4; if (ids[i] == T_EOS) w4 = 0; }
        knFromKeys(&m->cm, 4, ck, ni, V + m->K);
    }
    free(ids); m->trained = 1; m->ppl = nhd ? heldPpl(m) : 0;
    rt_sys("🧠 글 모델 '%s' — 문장 %d개 (가려 둔 %d개) · 조각 %d가지 · 이음 %d가지 · 갈래 %d개", m->name, m->usedS, nh, V - T_NSH, (int)m->wm.o[N].n, m->K);
    if (m->usedS < 1000) { printf("⚠ npp.train: 읽은 문장이 %d개뿐입니다 — 1,000개보다 적으면 만든 문장이 읽은 문장과 거의 같아집니다\n", m->usedS); fflush(stdout); }
}

/* ---------- 조각 줄 → 글 ---------- */
static char *outText(const Wm *m, const unsigned short *s, int n, char **sub) {   /* s[0 .. n) (BOS · EOS 없이) · sub[i] = 그 자리에 쓸 글 (없으면 NULL) */
    size_t cap = 16; for (int i = 0; i < n; i++) cap += strlen(sub && sub[i] ? sub[i] : m->v.s[s[i]]) + 1; char *o = jb_alloc(cap); size_t len = 0;
    for (int i = 0; i < n; i++) { const char *w = sub && sub[i] ? sub[i] : m->v.s[s[i]]; if (i && !isPunctTok(w)) o[len++] = ' '; size_t l = strlen(w); memcpy(o + len, w, l); len += l; }
    o[len] = 0; if (o[0] >= 'a' && o[0] <= 'z') o[0] = (char)(o[0] - 32); return o;
}
static uint32_t seqHash(const Wm *m, const unsigned short *s, int n, char **sub) { uint32_t h = 2166136261u; for (int i = 0; i < n; i++) h = hashTok(h, sub && sub[i] ? sub[i] : m->v.s[s[i]], !i); return h; }
static int tokId(const Wm *m, const char *w) { int i = vocAt(&m->v, w); return i >= T_NSH ? i : shapeOf(w); }
static int firstId(const Wm *m, const char *w) {   /* 문장 첫 낱말: 사전에 작은 글자로만 있으면 그것으로 (배울 때 그렇게 바꿨으므로) */
    int id = tokId(m, w); if (id < T_NSH) { char *l = lowStr(w); int q = vocAt(&m->v, l); if (q >= T_NSH && !capStr(m->v.s[q])) id = q; free(l); } return id;
}

/* ---------- 문장 만들기: 처음부터 확률대로 ---------- */
static void hist(const Wm *m, const unsigned short *s, int n, unsigned short *h) { int nh = m->wm.N - 1; for (int i = 0; i < nh; i++) { int q = n - nh + i; h[i] = q >= 0 ? s[q] : T_BOS; } }
typedef struct { int id; double p; } Cand;
static int byCand(const void *a, const void *b) { const Cand *x = a, *y = b; return x->p < y->p ? 1 : x->p > y->p ? -1 : x->id - y->id; }
static int nexts(const Wm *m, const unsigned short *s, int n, Cand **out) {   /* s 다음에 올 수 있는 조각 (바로 앞 조각 뒤에 본 것) 과 확률 */
    unsigned short h[4]; hist(m, s, n, h); int nh = m->wm.N - 1; const KnO *o = &m->wm.o[m->wm.N >= 2 ? 2 : 1]; size_t j = knHist(o, m->wm.N >= 2 ? (n ? s[n - 1] : T_BOS) : 0); if (j == (size_t)-1) { *out = NULL; return 0; }
    size_t a = o->at[j], b = o->at[j + 1]; Cand *C = jb_alloc(sizeof(Cand) * (b - a + 1)); int k = 0;
    for (size_t q = a; q < b; q++) { int w = (int)(o->k[q] & 0xFFFF); if (w == T_BOS || (w >= T_U && w < T_NSH) || (w >= T_NSH && m->blockF[w])) continue; C[k].id = w; C[k++].p = knP(&m->wm, h, nh, (unsigned)w); }
    *out = C; return k;
}
static char *wWrite(Wm *m, const char *from) {
    Toks P = {0}; if (from) textToks(from, &P); if (P.n > WLEN - 8) { toksFree(&P); return jb_strdup(""); }
    for (int tries = 0; tries < 60; tries++) {
        unsigned short s[WLEN]; char *sub[WLEN] = {0}; int n = 0, words = 0, ok = 0;
        for (int i = 0; i < P.n; i++) { int id = i ? tokId(m, P.v[i]) : firstId(m, P.v[i]); if (id < T_NSH || strcmp(m->v.s[id], P.v[i])) sub[n] = P.v[i]; s[n++] = (unsigned short)id; words += !isPunctTok(P.v[i]); }
        while (n < WLEN - 1) {
            Cand *C; int k = nexts(m, s, n, &C); double tot = 0;
            for (int i = 0; i < k; i++) { int w = C[i].id, isw = w != T_EOS && !isPunctTok(m->v.s[w]); if ((w == T_EOS && words < m->minLen) || (isw && words >= m->maxLen) || (!isw && w != T_EOS && (!n || isPunctTok(sub[n - 1] ? sub[n - 1] : m->v.s[s[n - 1]]) || (words >= m->maxLen && !isEndP(m->v.s[w]))))) C[i].p = 0; else if (m->wild != 1) C[i].p = pow(C[i].p, 1 / m->wild); tot += C[i].p; }
            if (tot <= 0) { free(C); break; }
            double z = wRnd(m) * tot, acc = 0; int w = -1; for (int i = 0; i < k; i++) if (C[i].p > 0) { w = C[i].id; acc += C[i].p; if (acc > z) break; } free(C);
            if (w == T_EOS) { ok = 1; break; } s[n++] = (unsigned short)w; words += !isPunctTok(m->v.s[w]);
        }
        if (ok && n > P.n && (m->copyOK || !copyHas(m, seqHash(m, s, n, sub)))) { char *o = outText(m, s, n, sub); toksFree(&P); return o; }
    }
    toksFree(&P); return jb_strdup("");
}

/* ---------- compose: 동사 + 낱말 둘 (영어) ---------- */
static const char IRR[] = "be was been|have had had|do did done|go went gone|say said said|get got gotten|make made made|know knew known|think thought thought|take took taken|see saw seen|come came come|give gave given|find found found|tell told told|"
    "become became become|leave left left|feel felt felt|put put put|bring brought brought|begin began begun|keep kept kept|hold held held|write wrote written|stand stood stood|hear heard heard|let let let|mean meant meant|set set set|meet met met|"
    "run ran run|pay paid paid|sit sat sat|speak spoke spoken|lie lay lain|lead led led|read read read|grow grew grown|lose lost lost|fall fell fallen|send sent sent|build built built|understand understood understood|draw drew drawn|break broke broken|"
    "spend spent spent|cut cut cut|rise rose risen|drive drove driven|buy bought bought|wear wore worn|choose chose chosen|seek sought sought|throw threw thrown|catch caught caught|deal dealt dealt|win won won|forget forgot forgotten|lay laid laid|"
    "sell sold sold|fight fought fought|bear bore born|teach taught taught|eat ate eaten|sing sang sung|strike struck struck|hang hung hung|shake shook shaken|ride rode ridden|feed fed fed|shoot shot shot|drink drank drunk|hit hit hit|arise arose arisen|"
    "fly flew flown|spread spread spread|sleep slept slept|cost cost cost|beat beat beaten|light lit lit|bind bound bound|forgive forgave forgiven|bite bit bitten|steal stole stolen|blow blew blown|swim swam swum|freeze froze frozen|shut shut shut|"
    "wake woke woken|hide hid hidden|ring rang rung|sweep swept swept|dig dug dug|stick stuck stuck|bend bent bent|swing swung swung|lend lent lent|shine shone shone|tear tore torn|hurt hurt hurt|quit quit quit|burst burst burst|slide slid slid|"
    "split split split|spin spun spun|wind wound wound|weep wept wept|shrink shrank shrunk|sink sank sunk|speed sped sped|stink stank stunk|swear swore sworn|bet bet bet|bleed bled bled|breed bred bred|cast cast cast|cling clung clung|creep crept crept|"
    "flee fled fled|fling flung flung|forbid forbade forbidden|grind ground ground|kneel knelt knelt|leap leapt leapt|mistake mistook mistaken|overcome overcame overcome|shed shed shed|slip slipped slipped|spit spat spat|spring sprang sprung|"
    "sting stung stung|stride strode stridden|strive strove striven|undo undid undone|upset upset upset|weave wove woven|withdraw withdrew withdrawn|wring wrung wrung|sew sewed sewn|show showed shown|prove proved proven|mow mowed mown|"
    "awake awoke awoken|bid bid bid|broadcast broadcast broadcast|rebuild rebuilt rebuilt|redo redid redone|retell retold retold|rewrite rewrote rewritten|undergo underwent undergone|overhear overheard overheard|oversleep overslept overslept|"
    "outgrow outgrew outgrown|foresee foresaw foreseen|mislead misled misled|misunderstand misunderstood misunderstood|overtake overtook overtaken|withstand withstood withstood|shoe shod shod|tread trod trodden|";
static int irrFind(const char *w, char out[3][24]) {   /* 불규칙 표에서 (어느 꼴이든) → 0 = 없음 */
    size_t n = strlen(w); if (!n || n > 20) return 0; static const char *BE[] = {"am", "is", "are", "were", "being", NULL}, *HV[] = {"has", "having", NULL}; const char *alt = NULL;
    for (int i = 0; BE[i]; i++) if (!strcmp(w, BE[i])) alt = "be"; for (int i = 0; HV[i]; i++) if (!strcmp(w, HV[i])) alt = "have"; if (alt) { w = alt; n = strlen(w); }
    for (const char *p = IRR; *p; ) {
        const char *e = strchr(p, '|'); int hit = 0, k = 0; const char *q = p; char f[3][24];
        while (q < e && k < 3) { const char *sp = q; while (sp < e && *sp != ' ') sp++; size_t l = (size_t)(sp - q); if (l > 23) l = 23; memcpy(f[k], q, l); f[k][l] = 0; if (l == n && !memcmp(q, w, n)) hit = 1; k++; q = sp < e ? sp + 1 : e; }
        if (hit && k == 3) { memcpy(out, f, sizeof f); return 1; } p = e + 1;
    }
    return 0;
}
static int isVow(char c) { return c && strchr("aeiou", c) != NULL; }
static int regForms(const char *v, int which, char out[2][40]) {   /* which: 1 = -s · 2 = 과거 · 3 = -ing → 후보 수 (자음을 겹친 것과 아닌 것) */
    size_t n = strlen(v); if (n < 2 || n > 30) return 0; char l = v[n - 1], p = v[n - 2]; int cy = l == 'y' && !isVow(p), dbl = !isVow(l) && !strchr("wxy", l) && isVow(p) && (n < 3 || !isVow(v[n - 3]) || (n >= 3 && v[n - 3] == 'u' && n >= 4 && v[n - 4] == 'q'));
    if (which == 1) { if (cy) snprintf(out[0], 40, "%.*sies", (int)n - 1, v); else if (l == 's' || l == 'x' || l == 'z' || l == 'o' || (l == 'h' && (p == 's' || p == 'c'))) snprintf(out[0], 40, "%ses", v); else snprintf(out[0], 40, "%ss", v); return 1; }
    if (which == 2) { if (l == 'e') { snprintf(out[0], 40, "%sd", v); return 1; } if (cy) { snprintf(out[0], 40, "%.*sied", (int)n - 1, v); return 1; } snprintf(out[0], 40, "%sed", v); if (dbl) { snprintf(out[1], 40, "%s%ced", v, l); return 2; } return 1; }
    if (l == 'e' && p == 'i') { snprintf(out[0], 40, "%.*sying", (int)n - 2, v); return 1; }
    if (l == 'e' && !strchr("eoy", p)) { snprintf(out[0], 40, "%.*sing", (int)n - 1, v); return 1; }
    snprintf(out[0], 40, "%sing", v); if (dbl) { snprintf(out[1], 40, "%s%cing", v, l); return 2; } return 1;
}
static int verbBase(const Wm *m, const char *w, char *base, size_t cap) {   /* 어느 꼴로 주어도 바탕꼴로 · 1 = 불규칙 */
    char f[3][24]; if (irrFind(w, f)) { snprintf(base, cap, "%s", f[0]); return 1; }
    size_t n = strlen(w); char c[6][40]; int nc = 0; snprintf(base, cap, "%s", w);
    if (n > 4 && !strcmp(w + n - 3, "ing")) { snprintf(c[nc++], 40, "%.*s", (int)n - 3, w); snprintf(c[nc++], 40, "%.*se", (int)n - 3, w); if (w[n - 4] == w[n - 5]) snprintf(c[nc++], 40, "%.*s", (int)n - 4, w); }
    else if (n > 3 && !strcmp(w + n - 2, "ed")) { snprintf(c[nc++], 40, "%.*s", (int)n - 2, w); snprintf(c[nc++], 40, "%.*s", (int)n - 1, w); if (n > 4 && w[n - 3] == w[n - 4]) snprintf(c[nc++], 40, "%.*s", (int)n - 3, w); if (n > 4 && w[n - 3] == 'i') snprintf(c[nc++], 40, "%.*sy", (int)n - 3, w); }
    else if (n > 3 && w[n - 1] == 's' && w[n - 2] != 's') { snprintf(c[nc++], 40, "%.*s", (int)n - 1, w); if (w[n - 2] == 'e') { snprintf(c[nc++], 40, "%.*s", (int)n - 2, w); if (n > 4 && w[n - 3] == 'i') snprintf(c[nc++], 40, "%.*sy", (int)n - 3, w); } }
    for (int i = 0; i < nc; i++) {
        if (strlen(c[i]) < 3) continue; if (irrFind(c[i], f) && !strcmp(f[0], c[i])) { snprintf(base, cap, "%s", c[i]); return 1; } if (vocAt(&m->v, c[i]) < T_NSH) continue;
        for (int wh = 1; wh <= 3; wh++) { char o[2][40]; int k = regForms(c[i], wh, o); for (int q = 0; q < k; q++) if (!strcmp(o[q], w)) { snprintf(base, cap, "%s", c[i]); return 0; } }
    }
    return 0;
}
static int edOnly(const Wm *m, const char *w) {   /* 바탕꼴은 글에 없고 -ed 꼴만 나온 동사 (fixed 만 있고 fix 는 없음) 로 볼 만한가 */
    size_t l = strlen(w); if (l < 5 || strcmp(w + l - 2, "ed") || w[l - 3] == 'e') return 0; for (size_t q = 0; q < l; q++) if (w[q] < 'a' || w[q] > 'z') return 0;
    return vocAt(&m->v, w) >= T_NSH;
}
static int verbForms(const Wm *m, const char *given, unsigned short *out) {   /* 시제에 맞는 꼴 가운데 글에 나온 것 → 수 (≤ 4) */
    char *lw = lowStr(given), base[48], f[3][24], o[2][40]; int irr = verbBase(m, lw, base, sizeof base), n = 0; free(lw); if (irr) irrFind(base, f);
#define ADD(s) do { int id_ = vocAt(&m->v, (s)); if (id_ >= T_NSH && n < 4) { int du_ = 0; for (int z_ = 0; z_ < n; z_++) du_ |= out[z_] == id_; if (!du_) out[n++] = (unsigned short)id_; } } while (0)
#define BEST(k_) do { int b_ = -1; for (int z_ = 0; z_ < (k_); z_++) { int id_ = vocAt(&m->v, o[z_]); if (id_ >= T_NSH && (b_ < 0 || m->cnt[id_] > m->cnt[b_])) b_ = id_; } if (b_ >= 0) ADD(m->v.s[b_]); } while (0)
    int be = !strcmp(base, "be");
    if (m->tense != 1) { if (be) { ADD("was"); ADD("were"); } else if (irr) ADD(f[1]); else { int k = regForms(base, 2, o); BEST(k); } }
    if (m->tense >= 1) { if (be) { ADD("is"); ADD("are"); } else { ADD(base); if (!strcmp(base, "have")) ADD("has"); else { int k = regForms(base, 1, o); BEST(k); } } }
    if (!n && m->tense != 1 && !irr && edOnly(m, base)) ADD(base);   /* 적은 그 과거 꼴만 글에 있음 */
#undef ADD
#undef BEST
    return n;
}
enum { SEG_KEY, SEG_LINK, SEG_END };
typedef struct { int kind, gap, mingap, nalt; unsigned short alt[8]; char *sub; } Seg;   /* mingap = 앞에 적어도 끼울 기능어 수 (셋째 낱말 앞의 전치사) */
typedef struct { double lp; unsigned short s[WLEN]; unsigned char kp[16]; short n, nk; } Bs;
static double mixP(const Wm *m, const unsigned short *s, int n, unsigned y) {   /* 낱말 모델과 갈래 모델을 섞은 확률 */
    unsigned short h[4]; hist(m, s, n, h); double q = knP(&m->wm, h, m->wm.N - 1, y); if (!m->K) return q;
    unsigned short hc[3]; for (int i = 0; i < 3; i++) { int z = n - 3 + i; hc[i] = (unsigned short)(z >= 0 ? clTok(m, s[z]) : T_BOS); }
    double pc = knP(&m->cm, hc, 3, clTok(m, y));
    if (m->cl[y] >= 0) { int k = m->cl[y], t = n < 2 ? 0 : m->glueF[s[n - 1]] ? 1 : 2; pc *= (m->tc[t][y] + PRD) / (m->tcc[t][k] + PRD * m->csz[k]); }   /* 갈래 안에서 그 낱말일 몫 — 앞이 기능어인지에 따라 따로 (airport 는 the 뒤에, pizza 는 아무 데나) */
    return LAM * q + (1 - LAM) * pc;
}
static int byBs(const void *a, const void *b) { const Bs *x = a, *y = b; if (x->lp != y->lp) return x->lp < y->lp ? 1 : -1; int n = x->n < y->n ? x->n : y->n; for (int i = 0; i < n; i++) if (x->s[i] != y->s[i]) return (int)x->s[i] - (int)y->s[i]; return x->n - y->n; }
typedef struct { Bs *v; int n, cap; } Bl;
static void blPush(Bl *L, const Wm *m, const Bs *b, unsigned y, int key) {
    if (b->n >= WLEN - 1) return; if (L->n == L->cap) { L->cap = L->cap ? L->cap * 2 : 256; L->v = jb_realloc(L->v, sizeof(Bs) * (size_t)L->cap); }
    Bs *o = &L->v[L->n++]; *o = *b; double p = mixP(m, b->s, b->n, y); o->lp += log(p > 1e-300 ? p : 1e-300); if (!key && m->fill != 0 && y >= T_NSH && m->glueF[y] && !isPunctTok(m->v.s[y])) o->lp += m->fill;   /* setFill: 끼운 기능어마다 덤 */ if (key && o->nk < 16) o->kp[o->nk++] = (unsigned char)o->n; o->s[o->n++] = (unsigned short)y;
}
static void blTop(Bl *L) { if (L->n) qsort(L->v, (size_t)L->n, sizeof(Bs), byBs); if (L->n > BEAM) L->n = BEAM; }
static int noFill(const char *w) {   /* 한 절 안의 낱말 사이에는 끼우지 않는 것: 절을 잇는 말 (… visited and castle 이 되지 않게) — 절 사이는 setLinks 가 따로 넣음 */
    static const char *N[] = { "and", "but", "or", "so", "because", "when", "while", "if", "which", "who", "then", "than", "as", NULL };
    for (int i = 0; N[i]; i++) if (!strcmp(w, N[i])) return 1; return 0;
}
static int chain(const Wm *m, const Seg *sg, int nsg, Bs *best, int top) {   /* 조각들을 차례로 · 사이에 기능어 → 좋은 차례로 top 개까지 (베낀 것은 뺌) */
    Bl B = {0}, done = {0}, cur = {0}, nxt = {0}; Bs z = {0}; z.s[0] = T_BOS; z.n = 1; blPush(&B, m, &z, 0, 0); B.v[0] = z; int cm = vocAt(&m->v, ",");
    static const char *EP[] = {".", "!", "?"};
    for (int g = 0; g < nsg && B.n; g++) {
        const Seg *S = &sg[g]; done.n = 0;
        if (S->kind == SEG_KEY) {
            cur.n = 0; for (int i = 0; i < B.n; i++) { if (cur.n == cur.cap) { cur.cap = cur.cap ? cur.cap * 2 : 64; cur.v = jb_realloc(cur.v, sizeof(Bs) * (size_t)cur.cap); } cur.v[cur.n++] = B.v[i]; }
            for (int step = 0; step <= S->gap && cur.n; step++) {
                nxt.n = 0;
                for (int i = 0; i < cur.n; i++) {
                    if (step >= S->mingap) for (int a = 0; a < S->nalt; a++) blPush(&done, m, &cur.v[i], S->alt[a], 1);
                    if (step < S->gap) for (int q = 0; q < m->ng; q++) { int y = m->glue[q]; if (!isPunctTok(m->v.s[y]) && !noFill(m->v.s[y])) blPush(&nxt, m, &cur.v[i], (unsigned)y, 0); }
                }
                blTop(&nxt); Bl t = cur; cur = nxt; nxt = t;
            }
        } else if (S->kind == SEG_LINK) {
            if (!S->nalt) for (int i = 0; i < B.n; i++) {   /* 이음말이 읽은 글에 없음 → 글자 그대로 넣고, 다음 절은 문장 처음처럼 이어 감 (점수는 모든 후보에 같으므로 더하지 않음) */
                if (B.v[i].n >= WLEN - 1 || B.v[i].nk >= 16) continue; if (done.n == done.cap) { done.cap = done.cap ? done.cap * 2 : 64; done.v = jb_realloc(done.v, sizeof(Bs) * (size_t)done.cap); }
                Bs *o = &done.v[done.n++]; *o = B.v[i]; o->kp[o->nk++] = (unsigned char)o->n; o->s[o->n++] = T_BOS;
            }
            for (int i = 0; i < B.n; i++) for (int a = 0; a < S->nalt; a++) { blPush(&done, m, &B.v[i], S->alt[a], 0); if (cm >= T_NSH) { Bl one = {0}; blPush(&one, m, &B.v[i], (unsigned)cm, 0); if (one.n) blPush(&done, m, &one.v[0], S->alt[a], 0); free(one.v); } }
        } else {
            int any = 0; for (int e = 0; e < 3; e++) { int id = vocAt(&m->v, EP[e]); if (id < T_NSH) continue; any = 1; for (int i = 0; i < B.n; i++) { Bl one = {0}; blPush(&one, m, &B.v[i], (unsigned)id, 0); if (one.n) blPush(&done, m, &one.v[0], T_EOS, 0); free(one.v); } }
            if (!any) for (int i = 0; i < B.n; i++) blPush(&done, m, &B.v[i], T_EOS, 0);
        }
        if (g < nsg - 1) blTop(&done); else if (done.n) qsort(done.v, (size_t)done.n, sizeof(Bs), byBs);
        Bl t = B; B = done; done = t;
    }
    int n = 0;
    for (int i = 0; i < B.n && n < top; i++) {
        Bs *b = &B.v[i]; char *sub[WLEN] = {0}; for (int g = 0, k = 0; g < nsg; g++) if (sg[g].kind == SEG_KEY || (sg[g].kind == SEG_LINK && !sg[g].nalt)) { if (k < b->nk && sg[g].sub) sub[b->kp[k] - 1] = sg[g].sub; k++; }
        if (!m->copyOK && copyHas(m, seqHash(m, b->s + 1, b->n - 2, sub))) continue; best[n++] = *b;
    }
    free(B.v); free(done.v); free(cur.v); free(nxt.v); return n;
}
static void keySeg(const Wm *m, const char *w, int gap, Seg *S) {   /* 낱말 → 조각 (드물거나 처음 보면 꼴로 · like 로 정한 낱말이 있으면 그 낱말처럼) */
    memset(S, 0, sizeof *S); S->kind = SEG_KEY; S->gap = gap; S->nalt = 1; int id = -1;
    for (int i = 0; i < m->nlike; i++) if (!strcmp(m->like[i].a, w)) { id = vocAt(&m->v, m->like[i].b); if (id < T_NSH) id = -1; else { S->alt[0] = (unsigned short)id; S->sub = jb_strdup(w); return; } }
    id = vocAt(&m->v, w); if (id >= T_NSH && m->cnt[id] >= RARE) { S->alt[0] = (unsigned short)id; return; }
    int sh = capStr(w) ? T_UC : shapeOf(w) == T_S ? T_S : T_U; S->alt[0] = (unsigned short)sh; S->sub = jb_strdup(w);
    if (m->cnt[sh] >= RARE) return;
    /* 읽은 글에 드문 낱말이 거의 없어 (작거나 지어낸 글) 꼴 조각이 어디에 오는지 모름 → 갈래마다 가장 흔한 낱말을 대신 세우고, 문장에 가장 잘 맞는 것의 자리에 넣음 */
    int cap = capStr(w) != 0, n = 0; unsigned char *seen = jb_calloc((size_t)m->K + 1);
    for (int pass = 0; pass < 2 && !n; pass++)   /* 큰 글자로 시작하는 낱말은 이름 자리부터 · 그런 낱말이 글에 없으면 가리지 않음 */
        for (int i = T_NSH; i < m->V && n < 8; i++) {   /* 번호 = 흔한 차례 */
            const char *x = m->v.s[i]; if (m->glueF[i] || m->blockF[i] || isPunctTok(x) || (!pass && (capStr(x) != 0) != cap)) continue;
            int k = m->cl[i] >= 0 ? m->cl[i] : m->K; if (m->K && seen[k]) continue; seen[k] = 1; S->alt[n++] = (unsigned short)i;
        }
    free(seen); if (n) S->nalt = n; else S->alt[0] = (unsigned short)sh;
}
/* ---------- 동사 고르기: compose 의 동사 자리에 "?" · composeWords ---------- */
#define VA 0.5     /* 흔한 동사 (said · got · took) 를 덜어 내는 세기: 점수 = 문장의 log 확률 − VA · log (그 동사가 글에 나온 몫) + VG · (동사를 봤을 때 뒤 낱말이 더 그럴듯해지는 정도) */
#define VG 2.0
#define VMIN 2e-5  /* 후보: 과거 꼴이 글 전체의 이 몫 넘게 (그리고 RARE 번 넘게) 나온 동사 — 드문 동사는 센 수가 적어 엉뚱한 것이 뽑힘 */
#define VTOP 12   /* 어림으로 추린 뒤 문장을 끝까지 만들어 볼 동사 수 */
typedef struct { unsigned short alt[4]; int n; double sc; } Vc;
static double lg(double p) { return log(p > 1e-300 ? p : 1e-300); }
static int byVc(const void *a, const void *b) { const Vc *x = a, *y = b; return x->sc != y->sc ? (x->sc < y->sc ? 1 : -1) : (int)x->alt[0] - (int)y->alt[0]; }
static int pastId(const Wm *m, const char *base, int irr) {   /* 바탕꼴 → 글에 나온 과거 꼴의 번호 (없으면 −1) */
    char f[3][24], o[2][40]; int best = -1;
    if (irr) { if (irrFind(base, f)) best = vocAt(&m->v, !strcmp(base, "be") ? "was" : f[1]); }
    else { int k = regForms(base, 2, o); for (int z = 0; z < k; z++) { int id = vocAt(&m->v, o[z]); if (id >= T_NSH && (best < T_NSH || m->cnt[id] > m->cnt[best])) best = id; } }
    return best >= T_NSH ? best : -1;
}
static int verbCands(const Wm *m, Vc **out) {   /* 읽은 글에 과거 꼴이 RARE 번 넘게 나온 동사 (be · have · do 는 뺌) → 시제에 맞는 꼴 */
    Vc *L = NULL; int n = 0, cap = 0; double tot = 0; for (int i = T_NSH; i < m->V; i++) tot += m->cnt[i];
    double minc = tot * VMIN; if (minc < RARE) minc = RARE;
    static const char *PR[] = {"i", "we", "he", "she", "they"}, *DT[] = {"the", "a", "my", "our", "some"}; unsigned short pr[5], dt[5]; int npr = 0, ndt = 0;
    for (int i = 0; i < 5; i++) { int id = vocAt(&m->v, PR[i]); if (id >= T_NSH) pr[npr++] = (unsigned short)id; id = vocAt(&m->v, DT[i]); if (id >= T_NSH) dt[ndt++] = (unsigned short)id; }
    for (int i = T_NSH; i < m->V; i++) {
        const char *w = m->v.s[i]; size_t l = strlen(w); if (m->blockF[i] || m->cnt[i] < minc || l < 2 || l > 22) continue;
        int okc = 1; for (size_t q = 0; q < l && okc; q++) okc = w[q] >= 'a' && w[q] <= 'z'; if (!okc) continue;
        char base[48], f[3][24]; int irr = verbBase(m, w, base, sizeof base);
        if (irr) { if (!irrFind(base, f) || strcmp(f[1], w)) continue; } else if (l < 4 || strcmp(w + l - 2, "ed") || (!strcmp(base, w) && !edOnly(m, w))) continue;
        if (!strcmp(base, "be") || !strcmp(base, "have") || !strcmp(base, "do")) continue;
        if (npr && ndt && m->wm.N >= 2) {   /* 꾸미는 말로 쓰이는 -ed 는 뺌 (the grilled · was disappointed · reasonably priced): 대명사 (i · we …) 뒤에 온 몫이 관사 뒤의 절반 · be 동사 뒤의 1/5 · 아무 데나 나온 몫보다 작으면 */
            double a = 0, d = 0; for (int q = 0; q < npr; q++) a += knP(&m->wm, &pr[q], 1, (unsigned)i); for (int q = 0; q < ndt; q++) d += knP(&m->wm, &dt[q], 1, (unsigned)i);
            static const char *BE[] = {"was", "were", "is", "are", "very"}; double bsum = 0; int nb = 0; for (int q = 0; q < 5; q++) { int id = vocAt(&m->v, BE[q]); if (id >= T_NSH) { unsigned short t = (unsigned short)id; bsum += knP(&m->wm, &t, 1, (unsigned)i); nb++; } }
            if (a / npr < 0.5 * d / ndt || (nb && a / npr < 0.2 * bsum / nb) || a / npr < m->cnt[i] / tot) continue;
        }
        if (n == cap) { cap = cap ? cap * 2 : 256; L = jb_realloc(L, sizeof(Vc) * (size_t)cap); }
        Vc *v = &L[n]; v->sc = 0; v->n = verbForms(m, strcmp(base, w) || irr ? base : w, v->alt); if (v->n) n++;
    }
    *out = L; return n;
}
static double lift(const Wm *m, const unsigned short *s, int n, int keep, unsigned y) {   /* 동사를 봤을 때 y 가 얼마나 더 그럴듯해지는지 (log 배수) — keep = 동사와 y 사이의 조각 수 (그것만 보고 낸 확률과 견줌) */
    unsigned short h[4]; hist(m, s, n, h); int nh = m->wm.N - 1; if (keep >= nh) return 0; return lg(knP(&m->wm, h, nh, y)) - lg(knP(&m->wm, h + nh - keep, keep, y));
}
static int pickVerbs(const Wm *m, const Seg *A, const Seg *B, Vc *top, int want) {   /* 두 낱말에 어울리는 동사를 어림 (사이에 기능어 0 ~ 1) → 좋은 차례로 want 개까지 */
    Vc *L; int n = verbCands(m, &L); if (!n) { free(L); return 0; }
    double tot = 0; for (int i = T_NSH; i < m->V; i++) tot += m->cnt[i]; if (tot < 1) tot = 1;
    for (int i = 0; i < n; i++) {
        double best = -1e300;
        for (int f = 0; f < L[i].n; f++) {
            unsigned short v = L[i].alt[f], s[5] = { T_BOS, 0, v, 0, 0 }; double s1 = -1e300; unsigned short xb = A->alt[0];
            for (int a = 0; a < A->nalt; a++) { s[1] = A->alt[a]; double p = lg(mixP(m, s, 2, v)); if (p > s1) { s1 = p; xb = A->alt[a]; } }
            s[1] = xb; double s2 = -1e300; for (int y = 0; y < B->nalt; y++) { double p = lg(mixP(m, s, 3, B->alt[y])) + VG * lift(m, s, 3, 0, B->alt[y]); if (p > s2) s2 = p; }
            for (int q = 0; q < m->ng; q++) {
                int g = m->glue[q]; if (isPunctTok(m->v.s[g]) || noFill(m->v.s[g])) continue; double pg = lg(mixP(m, s, 3, (unsigned)g)) + m->fill;
                s[3] = (unsigned short)g; for (int y = 0; y < B->nalt; y++) { double p = pg + lg(mixP(m, s, 4, B->alt[y])) + VG * lift(m, s, 4, 1, B->alt[y]); if (p > s2) s2 = p; }
            }
            double sc = s1 + s2 - VA * lg(m->cnt[v] / tot); if (sc > best) best = sc;
        }
        L[i].sc = best;
    }
    qsort(L, (size_t)n, sizeof(Vc), byVc); if (n > want) n = want; memcpy(top, L, sizeof(Vc) * (size_t)n); free(L); return n;
}
typedef struct { unsigned short v[VTOP]; double sc[VTOP]; int n, given; unsigned short alt[4]; int nalt; } VL;   /* 한 절의 동사: 고를 것 (좋은 차례 · 꼴 하나씩) 이나 받은 동사의 꼴들 */
static void verbList(const Wm *m, char **w, int nw, VL *L) {   /* 한 절 (낱말 2 ~ 3 개) 에 어울리는 동사 꼴들 — 점수가 좋은 차례 (같으면 어림 점수가 높던 것 먼저) */
    Seg s[6]; int n = 0; keySeg(m, w[0], 2, &s[n++]); Seg *V = &s[n++]; memset(V, 0, sizeof *V); V->kind = SEG_KEY; L->n = 0;
    for (int i = 1; i < nw; i++) { keySeg(m, w[i], 2, &s[n]); if (i > 1) s[n].mingap = 1; n++; } memset(&s[n], 0, sizeof s[n]); s[n++].kind = SEG_END;
    Vc top[VTOP]; int k = pickVerbs(m, &s[0], &s[2], top, VTOP); double tot = 0; for (int i = T_NSH; i < m->V; i++) tot += m->cnt[i]; if (tot < 1) tot = 1;
    for (int i = 0; i < k; i++) {
        memcpy(V->alt, top[i].alt, sizeof top[i].alt); V->nalt = top[i].n; Bs b; if (!chain(m, s, n, &b, 1) || b.nk < 2) continue;
        unsigned short v = b.s[b.kp[1]]; double lf = b.nk > 2 ? lift(m, b.s, b.kp[2], b.kp[2] - b.kp[1] - 1, b.s[b.kp[2]]) : 0, sc = b.lp + VG * lf - VA * lg(m->cnt[v] / tot);
        int at = L->n++; while (at > 0 && L->sc[at - 1] < sc) { L->v[at] = L->v[at - 1]; L->sc[at] = L->sc[at - 1]; at--; } L->v[at] = v; L->sc[at] = sc;
    }
    for (int g = 0; g < n; g++) free(s[g].sub);
}
typedef struct { const char *v; char *w[3]; int nw; } Cl;   /* 한 절: 동사 ("?" = 모델이 고름) · 낱말 2 ~ 3 개 (셋째 앞에는 전치사 같은 기능어가 적어도 하나) */
static void clWords(const Cl *c, int ord, char **w) { for (int i = 0; i < c->nw; i++) w[i] = c->w[i]; if (ord) { char *t = w[0]; w[0] = w[1]; w[1] = t; } }
static int clVerbs(Wm *m, const Cl *c, int ord, VL *L) {   /* 0 = 쓸 동사가 없음 (한 번 알림) */
    char *w[3]; clWords(c, ord, w); memset(L, 0, sizeof *L);
    if (!strcmp(c->v, "?")) { verbList(m, w, c->nw, L); if (L->n) return 1; if (!(m->told & 2)) { m->told |= 2; printf("⚠ npp.compose: 고를 동사가 없어 문장을 만들지 않았습니다 (읽은 글에 과거 꼴이 %d번 넘게 나온 동사 가운데 %s — 글을 더 읽히거나 동사를 적어 주세요)\n", RARE, m->tense == 1 ? "현재 꼴도 나온 것이 없음 · npp.setTense 를 \"past\" 로 하거나" : "쓸 만한 것이 없음"); fflush(stdout); } return 0; }
    L->given = 1; L->nalt = verbForms(m, c->v, L->alt); if (L->nalt) return 1;
    if (!(m->told & 1)) { m->told |= 1; printf("⚠ npp.compose: 동사 '%s' 의 %s 꼴이 읽은 글에 없어 문장을 만들지 않았습니다 (어떻게 쓰이는지 모르는 동사는 지어내지 않음)\n", c->v, m->tense == 1 ? "현재" : m->tense ? "과거 · 현재" : "과거"); fflush(stdout); } return 0;
}
static int clSegs(const Wm *m, const Cl *cl, int nc, int ord, const VL *vl, const int *pick, Seg *sg) {   /* 절들 → 조각 (동사는 vl 의 pick 번째) · 끝 조각까지 */
    int ns = 0;
    for (int k = 0; k < nc; k++) {
        char *w[3]; clWords(&cl[k], ord, w);
        if (k) { Seg *L = &sg[ns++]; memset(L, 0, sizeof *L); L->kind = SEG_LINK; for (int i = 0; i < m->nlink && L->nalt < 8; i++) { int id = vocAt(&m->v, m->link[i]); if (id >= T_NSH && !m->blockF[id]) L->alt[L->nalt++] = (unsigned short)id; } if (!L->nalt) { if (m->nlink) L->sub = jb_strdup(m->link[0]); else ns--; } }
        keySeg(m, w[0], 2, &sg[ns++]);
        Seg *V = &sg[ns++]; memset(V, 0, sizeof *V); V->kind = SEG_KEY; V->gap = 0;
        if (vl[k].given) { V->nalt = vl[k].nalt; memcpy(V->alt, vl[k].alt, sizeof vl[k].alt); } else { V->nalt = 1; V->alt[0] = vl[k].v[pick[k]]; }
        for (int i = 1; i < cl[k].nw; i++) { keySeg(m, w[i], 2, &sg[ns]); if (i > 1) sg[ns].mingap = 1; ns++; }
    }
    Seg *E = &sg[ns++]; memset(E, 0, sizeof *E); E->kind = SEG_END; return ns;
}
static char *bsText(const Wm *m, const Seg *sg, int ns, const Bs *b) { char *sub[WLEN] = {0}; for (int g = 0, k = 0; g < ns; g++) if (sg[g].kind == SEG_KEY || (sg[g].kind == SEG_LINK && !sg[g].nalt)) { if (k < b->nk && sg[g].sub) sub[b->kp[k] - 1] = sg[g].sub; k++; } return outText(m, b->s + 1, b->n - 2, sub); }
static char *composeCore(Wm *m, const Cl *cl, int nc, double *avg) {   /* 가장 그럴듯한 문장 · avg = 조각 하나의 평균 log 확률 (여러 풀이를 견줄 때) */
    int got = 0; char *res = NULL; Seg sg[28]; double bestLp = -1e300; static const int P0[4];
    for (int ord = 0; ord < (m->free_ ? 2 : 1); ord++) {
        VL vl[4]; int bad = 0; for (int k = 0; k < nc && !bad; k++) bad = !clVerbs(m, &cl[k], ord, &vl[k]); if (bad) continue;
        int ns = clSegs(m, cl, nc, ord, vl, P0, sg); Bs b;
        if (chain(m, sg, ns, &b, 1) && (!got || b.lp > bestLp)) { free(res); res = bsText(m, sg, ns, &b); bestLp = b.lp; got = 1; if (avg) *avg = b.lp / (b.n > 1 ? b.n - 1 : 1); }
        for (int g = 0; g < ns; g++) free(sg[g].sub);
    }
    return res ? res : jb_strdup("");
}
/* ---- setVariety: 같은 낱말로도 다른 문장 ----
   후보 = (고른 동사의 다른 것) × (사이에 끼우는 말의 다른 것). 가장 좋은 문장보다 점수 (log) 가 VGAP · vary (동사) / FGAP · vary (끼우는 말) 안쪽인 것만,
   끝 부호만 다른 것은 하나로. 바로 앞에 낸 문장 8 개는 빼고 (남는 것이 없으면 그대로) 점수가 좋을수록 자주 뽑음 */
#define VARN 24
#define VGAP 6.0
#define FGAP 1.5     /* 동사를 모델이 고를 때 */
#define FGAP0 4.0    /* 동사를 받았을 때 — 달라질 것이 끼우는 말뿐 */
#define VT 2.0
#define POOLN 96
typedef struct { char *t; double gap; uint32_t h; int ord; } Pc;
static int auxFill(const Wm *m, const Bs *b) {
    static const char *AX[] = {"was", "were", "is", "are", "be", "been", "am", "had", "has", "have", "did", "do", "does", "would", "could", "should", "will", "can", "that", "if", "not", NULL};
    for (int p = 1, k = 0; p < b->n - 1; p++) { if (k < b->nk && b->kp[k] == p) { k++; continue; } const char *t = m->v.s[b->s[p]]; for (int i = 0; AX[i]; i++) if (!strcmp(t, AX[i])) return 1; } return 0;
}
static uint32_t coreHash(const char *s) { size_t n = strlen(s); while (n && strchr(".!?", s[n - 1])) n--; uint32_t h = 2166136261u; for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 16777619u; return h ? h : 1; }
static char *composeVar(Wm *m, const Cl *cl, int nc) {
    if (m->vary <= 0) return composeCore(m, cl, nc, NULL);
    Pc pool[POOLN]; int np = 0; Seg sg[28]; double base[2] = {-1e300, -1e300}, vgapMax = VGAP * m->vary;
    for (int ord = 0; ord < (m->free_ ? 2 : 1); ord++) {
        VL vl[4]; int bad = 0, nq = 0, q = 0; for (int k = 0; k < nc && !bad; k++) { bad = !clVerbs(m, &cl[k], ord, &vl[k]); if (!bad && !vl[k].given) { nq++; q = k; } } if (bad) continue;
        int R = !nq ? 1 : nq == 1 ? vl[q].n : 10;
        for (int r = 0; r < R; r++) {
            int pick[4] = {0}; double vgap = 0;
            if (nq == 1) pick[q] = r;
            else if (r) for (int k = 0; k < nc; k++) if (!vl[k].given) {   /* 절이 여럿: 절마다 좋은 동사일수록 자주 */
                double w[VTOP], tot = 0; for (int i = 0; i < vl[k].n; i++) { double g = vl[k].sc[0] - vl[k].sc[i]; w[i] = g <= vgapMax ? exp(-g / (VT * m->vary)) : 0; tot += w[i]; }
                double x = wRnd(m) * tot; for (int i = 0; i < vl[k].n; i++) { if (w[i] > 0 && x < w[i]) { pick[k] = i; break; } x -= w[i]; }
            }
            for (int k = 0; k < nc; k++) if (!vl[k].given) vgap += vl[k].sc[0] - vl[k].sc[pick[k]];
            if (vgap > vgapMax) continue;
            int ns = clSegs(m, cl, nc, ord, vl, pick, sg); Bs top[VARN]; int n = chain(m, sg, ns, top, VARN);
            if (n && !r) base[ord] = top[0].lp; double fgapMax = (nq ? FGAP : FGAP0) * m->vary;
            for (int j = 0; j < n && np < POOLN; j++) {
                double fgap = top[0].lp - top[j].lp; if (fgap > fgapMax) break;
                if (j && auxFill(m, &top[j])) continue;   /* 낱말 사이에 was · would 같은 말을 끼운 것은 다른 문장으로 치지 않음 (… the steak was the kitchen) */
                char *t = bsText(m, sg, ns, &top[j]); uint32_t h = coreHash(t); int dup = 0; for (int i = 0; i < np; i++) dup |= pool[i].h == h;   /* 좋은 것이 먼저 오므로 끝 부호만 다른 것 · 같은 문장은 뒤의 것을 버림 */
                if (dup || !*t) { free(t); continue; } pool[np].t = t; pool[np].gap = vgap + fgap; pool[np].h = h; pool[np++].ord = ord;
            }
            for (int g = 0; g < ns; g++) free(sg[g].sub);
        }
    }
    if (!np) return jb_strdup("");
    double top = base[0] > base[1] ? base[0] : base[1], w[POOLN], tot = 0; int at = 0, old = -1;
    for (int i = 0; i < np; i++) {   /* 바로 앞에 낸 8 문장은 빼고 뽑음 · 모두 낸 것이면 가장 오래 전에 낸 것 (둘뿐이어도 번갈아 나오게) */
        pool[i].gap += top - base[pool[i].ord]; int age = 9; for (int z = 0; z < 8; z++) if (m->recent[z] == pool[i].h) { int a = (m->nrec - 1 - z) & 7; if (a < age) age = a; }
        w[i] = age == 9 ? exp(-pool[i].gap / (VT * m->vary)) : 0; tot += w[i]; if (age < 9 && (old < 0 || age > old || (age == old && pool[i].gap < pool[at].gap))) { old = age; at = i; }
    }
    if (tot > 0) { double x = wRnd(m) * tot; for (int i = 0; i < np; i++) { if (w[i] > 0) { at = i; if (x < w[i]) break; } x -= w[i]; } }
    char *res = pool[at].t; m->recent[m->nrec++ & 7] = pool[at].h; for (int i = 0; i < np; i++) if (i != at) free(pool[i].t); return res;
}
static char *wCompose(Wm *m, Node *e, Env *env) {
    int na = e->args.n - 1, nc = na / 3; char *arg[12]; if (na < 3 || na > 12 || na % 3) RT(e, "compose: 값은 모델 뒤에 (동사, 낱말, 낱말) 을 1 ~ 4 묶음 적습니다 (받은 값: %d개)", na); for (int i = 0; i < na; i++) { arg[i] = evs(e->args.v[i + 1], env); trimIn(arg[i]); if (!*arg[i]) RT(e->args.v[i + 1], "compose: %d번째 값이 비어 있습니다 (동사를 모델이 고르게 하려면 \"?\")", i + 2); }
    if (m->lang != L_EN) RT(e, "compose: 지금은 영어 모델에서만 됩니다 (모델 '%s' 의 말: \"%s\")", m->name, LNAME[m->lang]);
    Cl cl[4]; for (int k = 0; k < nc; k++) { cl[k].v = arg[3 * k]; cl[k].w[0] = arg[3 * k + 1]; cl[k].w[1] = arg[3 * k + 2]; cl[k].nw = 2; }
    char *res = composeVar(m, cl, nc); for (int i = 0; i < na; i++) free(arg[i]); return res;
}
static double verbness(const Wm *m, const char *w) {   /* 이 낱말을 동사로 볼 만한 정도 (0 = 아님) — 과거 · -ing 꼴이면 확실, 바탕꼴 · -s 꼴은 글에서 쓰인 자리로 */
    size_t l = strlen(w); if (l < 2 || l > 22) return 0; for (size_t q = 0; q < l; q++) if (w[q] < 'a' || w[q] > 'z') return 0;   /* 큰 글자로 시작 = 이름 */
    char base[48], f[3][24]; int irr = verbBase(m, w, base, sizeof base), pid = pastId(m, base, irr); if (pid < 0) return !irr && edOnly(m, w) ? 1e9 : 0;
    if (strcmp(base, w)) { if (irr) { irrFind(base, f); if (!strcmp(f[1], w) || !strcmp(f[2], w) || !strcmp(w, "was") || !strcmp(w, "were")) return 1e9; } if (!strcmp(m->v.s[pid], w) || (l > 4 && !strcmp(w + l - 3, "ing"))) return 1e9; }
    int wid = vocAt(&m->v, w); if (wid < T_NSH || m->wm.N < 2) return 0;   /* 바탕꼴 · -s 꼴 (cook · book · drinks): 글에서 주어 · to 뒤에 더 자주 왔으면 동사, 관사 뒤에 더 자주 왔으면 이름씨 */
    static const char *PR[] = {"i", "we", "they", "you", "to", "he", "she", "it"}, *DT[] = {"the", "a", "my", "our", "some"}; double a = 0, d = 0; int na = 0, nd = 0;
    for (int q = 0; q < 8; q++) { int id = vocAt(&m->v, PR[q]); if (id >= T_NSH) { unsigned short t = (unsigned short)id; a += knP(&m->wm, &t, 1, (unsigned)wid); na++; } }
    for (int q = 0; q < 5; q++) { int id = vocAt(&m->v, DT[q]); if (id >= T_NSH) { unsigned short t = (unsigned short)id; d += knP(&m->wm, &t, 1, (unsigned)wid); nd++; } }
    if (!na || !nd) return 0; a /= na; d /= nd; return a > d ? a / (d + 1e-12) : 0;
}
static char *wComposeWords(Wm *m, Node *e, Env *env) {   /* npp.composeWords("m", "chef, steak, kitchen") — 낱말 2 ~ 4 개 · 동사가 있으면 그것을, 없으면 어울리는 것을 골라 */
    if (m->lang != L_EN) RT(e, "composeWords: 지금은 영어 모델에서만 됩니다 (모델 '%s' 의 말: \"%s\")", m->name, LNAME[m->lang]);
    char *s = evs(e->args.v[1], env), *w[5]; int n = 0, comma = strchr(s, ',') != NULL;
    for (char *p = s; *p && n < 5; ) { while (*p && (*p == ',' || (unsigned char)*p <= ' ')) p++; if (!*p) break; char *q = p; while (*q && *q != ',' && (comma || (unsigned char)*q > ' ')) q++; char *nx = *q ? q + 1 : q; *q = 0; w[n] = jb_strdup(p); trimIn(w[n]); if (*w[n]) n++; else free(w[n]); p = nx; }
    if (n < 2 || n > 4) {   /* 사람이 친 글을 그대로 넘기는 일이 많으므로 멈추지 않고 "" (한 번만 알림) */
        if (!(m->told & 4)) { m->told |= 4; printf("⚠ npp.composeWords: 낱말은 2 ~ 4 개입니다 — 쉼표나 빈칸으로 나눔 (받은 낱말: %d개%s) → \"\"\n", n, n == 5 ? " 넘게" : ""); fflush(stdout); }
        for (int i = 0; i < n; i++) free(w[i]); free(s); return jb_strdup("");
    }
    double vn[5]; int sure = -1; for (int i = 0; i < n; i++) { vn[i] = verbness(m, w[i]); if (vn[i] >= 4.5 && (sure < 0 || vn[i] > vn[sure])) sure = i; }   /* 4.5 배 넘게 동사 자리에 왔으면 (eat · go · bring) 동사로 · 그 아래 (park · love · cook) 는 두 풀이를 견줌 */
    char *res = NULL; double best = -1e300; int bvi = -2;   /* 어느 풀이인지는 가장 그럴듯한 문장끼리 견줘 정하고, 다르게 만드는 것 (setVariety) 은 그 풀이 안에서 */
    for (int vi = -1; vi < n; vi++) {   /* 풀이마다 문장을 만들어 견줌: 동사를 모델이 고름 (vi = −1) · 이 낱말이 동사 — 과거 · -ing 꼴이 있으면 그것만 */
        if (sure >= 0 ? vi != sure : (vi >= 0 && vn[vi] <= 0)) continue; int rest = n - (vi >= 0); if (rest < 2 || rest > 3) continue;
        Cl c; c.v = vi >= 0 ? w[vi] : "?"; c.nw = 0; for (int i = 0; i < n; i++) if (i != vi) c.w[c.nw++] = w[i];
        double avg = -1e300; char *r = composeCore(m, &c, 1, &avg); if (*r && avg > best) { free(res); res = r; best = avg; bvi = vi; } else free(r);
    }
    if (m->vary > 0 && res) { Cl c; c.v = bvi >= 0 ? w[bvi] : "?"; c.nw = 0; for (int i = 0; i < n; i++) if (i != bvi) c.w[c.nw++] = w[i]; char *r = composeVar(m, &c, 1); if (*r) { free(res); res = r; } else free(r); }
    for (int i = 0; i < n; i++) free(w[i]); free(s); return res ? res : jb_strdup("");
}

/* ---------- 모델 파일 (.jbnpp) — 꼭대기 차수의 키 (차이를 가변 길이로) 와 센 수만 · 나머지는 불러올 때 다시 만듦 ---------- */
static void pwV(Pw *p, uint64_t v) { unsigned char b[10]; int n = 0; do { b[n] = (unsigned char)(v & 127); v >>= 7; if (v) b[n] |= 128; n++; } while (v); pwB(p, b, (size_t)n); }
static uint64_t prV(Pr *r) { uint64_t v = 0; for (int sh = 0; sh < 64; sh += 7) { if (r->p >= r->e) { r->bad = 1; return 0; } unsigned char c = *r->p++; v |= (uint64_t)(c & 127) << sh; if (!(c & 128)) return v; } r->bad = 1; return 0; }
static void pwKn(Pw *p, const Kn *k) { const KnO *o = &k->o[k->N]; pwV(p, o->n); uint64_t prev = 0; for (size_t i = 0; i < o->n; i++) { pwV(p, o->k[i] - prev); prev = o->k[i]; pwV(p, (uint64_t)o->c[i]); } }
static int prKn(Pr *r, Kn *k, int N, int V, int lim) {   /* lim = 쓸 수 있는 가장 큰 번호 + 1 */
    uint64_t n = prV(r); if (r->bad || n < 1 || n > (uint64_t)(r->e - r->p) / 2) { r->bad = 1; return 0; }
    uint64_t *key = jb_alloc(sizeof(uint64_t) * ((size_t)n + 1)), prev = 0; float *c = jb_alloc(sizeof(float) * ((size_t)n + 1));
    for (size_t i = 0; i < (size_t)n && !r->bad; i++) {
        uint64_t d = prV(r), v = prV(r); if ((i && !d) || d > ~(uint64_t)0 - prev || v < 1 || v > 16000000) { r->bad = 1; break; } prev += d; key[i] = prev; c[i] = (float)v;
        if (N < 4 && prev >> (16 * N)) r->bad = 1; for (int q = 0; q < N; q++) if ((int)(prev >> (16 * q) & 0xFFFF) >= lim) r->bad = 1;
    }
    if (r->bad) { free(key); free(c); return 0; } knFromTop(k, N, key, c, (size_t)n, V); return 1;
}
static void wExport(Wm *m, Node *c, Env *env) {
    char *raw = evs(c->args.v[1], env), *out = pathArg(c, 1, env, 0); size_t L = strlen(out); if (L < 7 || strcmp(out + L - 6, ".jbnpp")) RT(c->args.v[1], "exportModel: 이 경로는 이름.jbnpp 형태여야 합니다 (받은 값: \"%s\")", raw); free(raw);
    Pw p = {rt_out_open(out), {0}, 0}; if (!p.o) RT(c->args.v[1], "'%s' 에는 쓸 수 없습니다", out); pwB(&p, "JBNPP\0\1\n", 8);
    pwS(&p, LNAME[m->lang]); pwI(&p, (uint32_t)m->wm.N); pwI(&p, (uint32_t)m->V); pwI(&p, (uint32_t)m->K); pwI(&p, (uint32_t)m->usedS); pwI(&p, (uint32_t)m->ng);
    for (int i = T_NSH; i < m->V; i++) pwS(&p, m->v.s[i]); for (int i = 0; i < m->V; i++) { pwV(&p, (uint64_t)m->cnt[i]); if (m->K) { pwV(&p, (uint64_t)m->tc[0][i]); pwV(&p, (uint64_t)m->tc[1][i]); } unsigned char b[2] = {(unsigned char)((m->cl[i] + 1) & 255), (unsigned char)((m->cl[i] + 1) >> 8)}; pwB(&p, b, 2); }
    pwKn(&p, &m->wm); if (m->K) pwKn(&p, &m->cm);
    pwV(&p, m->ncopy); uint32_t prev = 0; for (size_t i = 0; i < m->ncopy; i++) { pwV(&p, m->copy[i] - prev); prev = m->copy[i]; } pwB(&p, "END.", 4);
    rt_out_put(p.o, (char *)p.b, (size_t)p.n); if (!rt_out_done(p.o)) RT(c->args.v[1], "exportModel: '%s' 을(를) 끝까지 쓰지 못했습니다 (디스크의 남은 자리를 보십시오)", out);
    rt_sys("💾 %s ← 글 모델 '%s' (조각 %d가지 · 이음 %d가지)", out, m->name, m->V - T_NSH, (int)m->wm.o[m->wm.N].n); free(out);
}
static void wImport(Node *c, Env *env) {
    char *path = pathArg(c, 0, env, 0), *name = evs(c->args.v[1], env); size_t n; const unsigned char *b = rt_read_bytes(path, &n); if (!b) RT(c->args.v[0], "프로젝트에 '%s' 파일이 없습니다", path); if (!*name) RT(c->args.v[1], "importModel: 모델의 이름이 비어 있습니다");
    if (n < 12 || memcmp(b, "JBNPP\0\1\n", 8)) RT(c->args.v[0], "importModel: '%s' 은(는) npp.exportModel 로 만든 파일이 아닙니다", path);
    Pr r = {b + 8, b + n, 0}; Wm *m = wmNew(name); char *l = prS(&r); m->lang = langCode(l); free(l); int N = prN(&r, 2, 4), V = prN(&r, T_NSH + 1, WMAXV + T_NSH), K = prN(&r, 0, 1000); m->usedS = prN(&r, 0, 2000000000); m->wantGlue = prN(&r, 0, 2000); m->order = N - 1; m->hasText = 0;
    for (int i = 0; i < T_NSH; i++) vocAdd(&m->v, SHAPE[i]); for (int i = T_NSH; i < V && !r.bad; i++) { char *s = prS(&r); if (!*s || vocAdd(&m->v, s) != i) r.bad = 1; free(s); }
    m->V = V; m->cnt = jb_calloc(sizeof(double) * (size_t)V); m->cl = jb_calloc(sizeof(short) * (size_t)V); m->ccnt = jb_calloc(sizeof(double) * (size_t)(K + 1));
    for (int t = 0; t < 3; t++) m->tc[t] = jb_calloc(sizeof(float) * (size_t)V);
    for (int i = 0; i < V && !r.bad; i++) { m->cnt[i] = (double)prV(&r); if (K) { double a0 = (double)prV(&r), a1 = (double)prV(&r); if (a0 + a1 > m->cnt[i]) { r.bad = 1; break; } m->tc[0][i] = (float)a0; m->tc[1][i] = (float)a1; m->tc[2][i] = (float)(m->cnt[i] - a0 - a1); } if (r.e - r.p < 2) { r.bad = 1; break; } int cl = (int)(r.p[0] | r.p[1] << 8) - 1; r.p += 2; if (cl >= K || m->cnt[i] > 4e9) { r.bad = 1; break; } m->cl[i] = (short)cl; if (cl >= 0) m->ccnt[cl] += m->cnt[i]; }
    if (!r.bad) for (int i = 0; i < V; i++) if (m->cl[i] >= 0 && !(m->ccnt[m->cl[i]] > 0)) r.bad = 1;
    if (!r.bad) prKn(&r, &m->wm, N, V, V); if (!r.bad && K) prKn(&r, &m->cm, 4, V + K, V + K); m->K = r.bad ? 0 : K; if (!r.bad && K) classSums(m);
    uint64_t nc = r.bad ? 0 : prV(&r); if (nc > (uint64_t)(r.e - r.p)) r.bad = 1; if (!r.bad) { m->copy = jb_alloc(sizeof(uint32_t) * ((size_t)nc + 1)); uint64_t prev = 0; for (size_t i = 0; i < (size_t)nc && !r.bad; i++) { uint64_t d = prV(&r); prev += d; if ((i && !d) || prev > 0xFFFFFFFFu) r.bad = 1; m->copy[i] = (uint32_t)prev; } m->ncopy = (size_t)nc; }
    if (r.bad || r.e - r.p != 4 || memcmp(r.p, "END.", 4)) { wmFreeTrained(m); RT(c->args.v[0], "importModel: '%s' 파일이 깨졌습니다", path); }
    pickGlue(m); if (K) { for (int i = T_NSH; i < V; i++) m->glueF[i] = m->cl[i] < 0; applyBlock(m); }   /* 기능어 = 갈래가 없는 조각 (배울 때의 것 그대로) */
    m->trained = 1; rt_sys("📂 %s → 글 모델 '%s' (조각 %d가지 · 이음 %d가지)", path, m->name, V - T_NSH, (int)m->wm.o[N].n); free(path); free(name);
}

/* ---------- 명령 · 값 ---------- */
static void wordList(char ***v, int *n, const char *s) { strsFree(v, n); char *t = jb_strdup(s), *p = t; while (eachWord(p, &p)) { char *w = p; p = cutWord(p); if (*w) { *v = jb_realloc(*v, sizeof(char *) * (size_t)(*n + 1)); (*v)[(*n)++] = jb_strdup(w); } } free(t); }
int npp_stmt(Node *c, Env *env, int *st) {
    const char *n = c->name; init(); *st = S_OK;
    if (!strcmp(n, "importModel")) { wImport(c, env); return 1; }
    if (!strcmp(n, "setWriter")) {
        char *s = evs(c->args.v[0], env), *l = evs(c->args.v[1], env); if (!*s) RT(c->args.v[0], "setWriter: 모델의 이름이 비어 있습니다");
        if (strcmp(l, "en")) RT(c->args.v[1], "setWriter: 지금은 영어 (\"en\") 만 됩니다 — 한국어와 다른 말은 다음 단계 (받은 값: \"%s\")", l);
        Wm *m = wmNew(s); m->lang = L_EN; free(s); free(l); return 1;
    }
    Wm *m = wmArg(c, 0, env);
    if (!strcmp(n, "addTexts")) { wAddTexts(m, c, env, 0); return 1; }
    if (!strcmp(n, "addText")) { wAddTexts(m, c, env, 1); return 1; }
    if (!strcmp(n, "train")) { wTrain(m, c); return 1; }
    if (!strcmp(n, "exportModel")) { if (!m->trained) RT(c, "exportModel: 모델 '%s' 은(는) 아직 배우지 않았습니다 (먼저 npp.train(\"%s\");)", m->name, m->name); wExport(m, c, env); return 1; }
    if (!strcmp(n, "setLength")) { double a = evn(c->args.v[1], env), b = evn(c->args.v[2], env); if (!(a >= 1 && b >= a && b <= 40)) RT(c->args.v[1], "setLength: 낱말 수는 1 ≤ 적어도 ≤ 많아도 ≤ 40 입니다 (받은 값: %g, %g)", a, b); m->minLen = (int)a; m->maxLen = (int)b; return 1; }
    if (!strcmp(n, "setBlock") || !strcmp(n, "setLinks")) { char *s = evs(c->args.v[1], env); if (n[3] == 'B') { wordList(&m->block, &m->nblock, s); if (m->trained) applyBlock(m); } else { wordList(&m->link, &m->nlink, s); if (!m->nlink) RT(c->args.v[1], "setLinks: 이음말이 없습니다 (예: \"and, but, so\")"); } free(s); return 1; }
    if (!strcmp(n, "like")) { char *a = evs(c->args.v[1], env), *b = evs(c->args.v[2], env); trimIn(a); trimIn(b); if (!*a || !*b) RT(c, "like: 낱말이 비어 있습니다 (예: npp.like(\"%s\", \"Assembly\", \"office\");)", m->name);
        for (int i = 0; i < m->nlike; i++) if (!strcmp(m->like[i].a, a)) { free(m->like[i].b); m->like[i].b = b; free(a); return 1; }
        m->like = jb_realloc(m->like, sizeof(Like) * (size_t)(m->nlike + 1)); m->like[m->nlike].a = a; m->like[m->nlike++].b = b; return 1; }
    if (!strcmp(n, "setTense")) { char *s = evs(c->args.v[1], env); int t = !strcmp(s, "past") ? 0 : !strcmp(s, "present") ? 1 : !strcmp(s, "any") ? 2 : -1; if (t < 0) RT(c->args.v[1], "setTense 의 둘째 값은 \"past\" (과거 · 기본) · \"present\" (현재) · \"any\" (모델이 고름) 입니다 (받은 값: \"%s\")", s); m->tense = t; free(s); return 1; }
    if (!strcmp(n, "writeDoc")) {
        if (!m->trained) RT(c, "writeDoc: 모델 '%s' 은(는) 아직 배우지 않았습니다 (먼저 npp.train(\"%s\");)", m->name, m->name); double k = evn(c->args.v[2], env); if (!(k >= 1 && k <= 100000)) RT(c->args.v[2], "writeDoc: 문장 수는 1 ~ 100000 입니다 (받은 값: %g)", k);
        JwDoc *d = jwx_doc(c->args.v[1], env, 'n', n); for (int i = 0; i < (int)k; i++) { char *s = wWrite(m, NULL); if (*s) splitInto(d, s, c); free(s); } return 1;
    }
    double x = evn(c->args.v[1], env);
    if (!strcmp(n, "setOrder")) { if (!(x >= 1 && x <= 3) || x != floor(x)) RT(c->args.v[1], "setOrder: 앞을 볼 조각 수는 1 ~ 3 입니다 (받은 값: %g)", x); m->order = (int)x; return 1; }
    if (!strcmp(n, "setVocab")) { if (!(x >= 100 && x <= WMAXV)) RT(c->args.v[1], "setVocab: 사전의 크기는 100 ~ %d 입니다 (받은 값: %g)", WMAXV, x); m->vocab = (int)x; return 1; }
    if (!strcmp(n, "setFill")) { if (!(x >= 0 && x <= 3)) RT(c->args.v[1], "setFill: 0 (확률만으로 · 짧게) ~ 3 (기능어를 많이) 입니다 — 기본 0.6 (받은 값: %g)", x); m->fill = x; return 1; }
    if (!strcmp(n, "setVariety")) { if (!(x >= 0 && x <= 1)) RT(c->args.v[1], "setVariety: 0 (늘 가장 그럴듯한 문장 · 기본) ~ 1 (많이 다르게) 입니다 (받은 값: %g)", x); m->vary = x; return 1; }
    if (!strcmp(n, "setWild")) { if (!(x >= 0.1 && x <= 3)) RT(c->args.v[1], "setWild: 0.1 (뻔하게) ~ 3 (엉뚱하게) 입니다 (받은 값: %g)", x); m->wild = x; return 1; }
    if (!strcmp(n, "setCopy")) { m->copyOK = x != 0; return 1; }
    if (!strcmp(n, "setFree")) { m->free_ = x != 0; return 1; }
    if (!strcmp(n, "setSeed")) { m->rng = ((uint64_t)(x < 0 ? -x : x) + 1) * 0x9E3779B97F4A7C15ULL | 1; for (int i = 0; i < 8; i++) wRnd(m); return 1; }
    if (!strcmp(n, "setGlue")) { if (!(x >= 0 && x <= 2000)) RT(c->args.v[1], "setGlue: 기능어의 수는 0 ~ 2000 입니다 (받은 값: %g)", x); if (m->trained) RT(c, "setGlue 는 npp.train 앞에 부릅니다 (낱말의 갈래를 기능어로 만듭니다)"); m->wantGlue = (int)x; return 1; }
    return 0;
}
Value npp_query(Node *e, Env *env) {
    const char *n = e->name; init(); Wm *m = wmReady(e, env);
    if (!strcmp(n, "write")) return v_strown(wWrite(m, NULL));
    if (!strcmp(n, "writeFrom")) { char *s = evs(e->args.v[1], env), *o = wWrite(m, s); free(s); return v_strown(o); }
    if (!strcmp(n, "compose")) return v_strown(wCompose(m, e, env));
    if (!strcmp(n, "composeWords")) return v_strown(wComposeWords(m, e, env));
    if (!strcmp(n, "isCopy")) { char *s = evs(e->args.v[1], env); Toks T = {0}; textToks(s, &T); uint32_t h = 2166136261u; for (int i = 0; i < T.n; i++) h = hashTok(h, T.v[i], !i); int r = T.n && copyHas(m, h); toksFree(&T); free(s); return v_num(r); }
    if (!strcmp(n, "nextWords")) {
        char *s = evs(e->args.v[1], env); double k = evn(e->args.v[2], env); Toks T = {0}; textToks(s, &T); unsigned short *q = jb_alloc(sizeof(unsigned short) * (size_t)(T.n + 1)); for (int i = 0; i < T.n; i++) q[i] = (unsigned short)(i ? tokId(m, T.v[i]) : firstId(m, T.v[i]));
        Cand *C; int nc = nexts(m, q, T.n, &C); if (nc) qsort(C, (size_t)nc, sizeof(Cand), byCand); Value l = v_list(0); for (int i = 0, got = 0; i < nc && got < k; i++) if (C[i].id != T_EOS) { list_push(l.u.l, v_str(m->v.s[C[i].id])); got++; }
        free(C); free(q); toksFree(&T); free(s); return l;
    }
    static const char *MN[] = {"perplexity", "known", "sentences", "tokens", "vocab", "classes"}; char *s = evs(e->args.v[1], env); int i = 0; while (i < 6 && strcmp(MN[i], s)) i++;
    if (i == 6) RT(e->args.v[1], "metric 의 둘째 값은 perplexity · known · sentences · tokens · vocab · classes 입니다 (받은 값: \"%s\")", s); free(s);
    if (i < 2 && !m->hasText) RT(e, "metric: 불러온 모델에는 가려 둔 문장이 없어 %s 을(를) 잴 수 없습니다", MN[i]);
    if (i < 2 && !m->nheld) RT(e, "metric: 문장이 40개보다 적어 가려 둔 문장이 없습니다 (%s 을(를) 잴 수 없음)", MN[i]);
    return v_num(i == 0 ? m->ppl : i == 1 ? m->known : i == 2 ? m->usedS : i == 3 ? (double)m->usedT : i == 4 ? m->V - T_NSH : m->K);
}
