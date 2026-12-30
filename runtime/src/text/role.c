/* text/role.c — 주어 · 동사 · 목적어 뽑기 (영어 · 0.11.1 · nplus.c 가 포함하는 조각 · 따로 컴파일하지 않음) · 설계와 잰 값: docs/design/NeuronPlus-svo.md
 *   값 nup.subject(글[, 절]) · verb · object · clauseCount(글) · part(글, "이름"[, 절])      명령 nup.addVerbs("zap, …"); · nup.addAdjectives("cursed, …");
 *   배우지 않음 — 닫힌 낱말 표 + 동사 표 (불규칙은 write.c 의 IRR · 규칙 꼴은 regForms) + 자리 규칙. 뜻은 보지 않고, 영어가 아니면 절 0 개.
 *   차례: 낱말 쪼개기 (don't → do + n't) → 낱말마다 갈래 (두 번 훑음: 닫힌 낱말 · 열린 낱말은 앞 낱말을 보고) → 절 나누기 → 절마다 동사 무리 · 주어 (앞의 가장 가까운 덩이) · 목적어 (바로 뒤 덩이)
 *   규칙을 고치면 답이 바뀜 — tests/fixtures/nup-role.jb 와 설계 문서의 잰 값을 함께 볼 것 */
enum { RF_DET = 1, RF_PSUB = 2, RF_POBJ = 4, RF_PIND = 8, RF_PREP = 16, RF_PART = 32, RF_BE = 64, RF_HAVE = 128, RF_DO = 256, RF_MODAL = 512, RF_NEG = 1024, RF_CONJ = 2048, RF_ADV = 4096, RF_TIME = 8192, RF_WH = 16384, RF_ADJ = 32768, RF_SAY = 65536 };
#define RF_AUX (RF_BE | RF_HAVE | RF_DO | RF_MODAL)
enum { RK_BASE = 1, RK_S = 2, RK_PAST = 4, RK_PP = 8, RK_ED = 16, RK_ING = 32 };
static const struct { unsigned f; const char *w; } RSETS[] = {
    {RF_DET, "the a an this that these those my your his her its our their some any no every each all both another"}, {RF_PSUB, "i you he she it we they who"}, {RF_POBJ, "me him us them"},
    {RF_PIND, "everyone someone anyone nobody everybody somebody something anything nothing everything this that these those there mine yours ours theirs one"},
    {RF_PREP, "in on at to for with from of by about into onto over under after before during through between against without near around behind across along inside outside toward towards upon than as like until till per via"},
    {RF_PART, "up out off down back away over"}, {RF_BE, "am is are was were be been being 'm 're"}, {RF_HAVE, "have has had 've"}, {RF_DO, "do does did"}, {RF_MODAL, "will would can could shall should may might must 'll 'd wo ca"}, {RF_NEG, "not n't never"},
    {RF_CONJ, "and but or so because when while if although though since unless until then"},
    {RF_ADV, "very really just also too still always often sometimes usually already again here now soon quite almost only even ever well so never finally actually definitely probably maybe however later today yesterday tomorrow together please there then away once twice"},
    {RF_TIME, "morning night day days week weeks month months year years time minute minutes hour hours weekend evening afternoon"}, {RF_WH, "what who whom where when why how which"},
    {RF_SAY, "guess hope think thought know knew say said believe believed feel felt wish bet mean meant heard hear told tell realize realized sure glad afraid suppose assume understand understood notice noticed"},
    {RF_ADJ, "good great bad new old big small little long short hot cold warm fresh nice best worst better worse red blue green black white clean dirty rude friendly delicious amazing awesome terrible horrible tasty slow fast quick cheap expensive free happy sad angry hungry full empty busy quiet loud late early ready sure wrong right same different other first last next whole own many much few more most several such young beautiful wonderful excellent perfect fine poor rich dry wet sweet sour salty spicy bland huge tiny tall high low open closed real true false easy hard simple local main only extra special favorite entire single double large medium"}};
static const char RVERBS[] =   /* 규칙 동사 (불규칙은 IRR) — 차례대로 넣음: 한 꼴이 두 동사의 것이면 먼저 넣은 쪽이 바탕꼴 */
    "accept add admit agree allow answer appear apply arrive ask attack avoid bake believe belong borrow bother call care carry cause change charge check clean clear climb close collect complain "
    "consider contain continue cook copy count cover create cross cry dance decide deliver describe destroy die discover discuss dress drop enjoy enter escape exist expect explain fail fill "
    "finish fix follow force greet guess handle happen hate help hope hunt hurry imagine include invite join jump kick kill kiss knock laugh learn like listen live look love manage marry matter "
    "mention miss move need notice offer open order own paint park pass pick plan play point pour prefer prepare press pretend promise protect pull push raise reach receive recommend refuse "
    "remember remove repair repeat replace reply return rush save search seem serve share shout smell smile sound start stay stop study suggest suppose talk taste thank touch travel treat trust "
    "try turn use visit wait walk want warn wash watch water wish wonder work worry defend unlock lock grab guard heal equip craft trade explore burn fry dream spell boil seat rent hire book "
    "refund cancel apologize ignore";
typedef struct { char *w, *base; unsigned f; unsigned char k; } Rw;
static Rw *RW; static int RWcap, RWn, roleGen;   /* roleGen: 표가 바뀐 횟수 (addVerbs · addAdjectives) → 담아 둔 결과를 버림 */
static Rw *rwAt(const char *w, int make) {
    if (!RWcap) { RWcap = 8192; RW = jb_alloc(sizeof(Rw) * (size_t)RWcap); memset(RW, 0, sizeof(Rw) * (size_t)RWcap); }
    unsigned h = 2166136261u; for (const char *p = w; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    for (unsigned i = h & (unsigned)(RWcap - 1); ; i = (i + 1) & (unsigned)(RWcap - 1)) {
        if (!RW[i].w) {
            if (!make) return NULL;
            if (RWn * 2 >= RWcap) {   /* 반이 차면 두 배로 */
                Rw *o = RW; int oc = RWcap; RWcap *= 2; RW = jb_alloc(sizeof(Rw) * (size_t)RWcap); memset(RW, 0, sizeof(Rw) * (size_t)RWcap);
                for (int q = 0; q < oc; q++) if (o[q].w) { unsigned g = 2166136261u; for (const char *p = o[q].w; *p; p++) g = (g ^ (unsigned char)*p) * 16777619u; unsigned z = g & (unsigned)(RWcap - 1); while (RW[z].w) z = (z + 1) & (unsigned)(RWcap - 1); RW[z] = o[q]; }
                free(o); return rwAt(w, 1);
            }
            RW[i].w = jb_strdup(w); RWn++; return &RW[i];
        }
        if (!strcmp(RW[i].w, w)) return &RW[i];
    }
}
static unsigned rF(const char *w) { Rw *e = rwAt(w, 0); return e ? e->f : 0; }
static unsigned rK(const char *w) { Rw *e = rwAt(w, 0); return e ? e->k : 0; }   /* 0 = 동사 표에 없음 */
static void rForm(const char *f, const char *b, int k) { Rw *e = rwAt(f, 1); if (!e->k) e->base = jb_strdup(b); e->k |= (unsigned char)k; }
static void rVerb(const char *b, int irr) {
    char o[2][40]; rForm(b, b, RK_BASE); if (!strcmp(b, "be")) return;
    for (int wh = 1; wh <= 3; wh++) { if (wh == 2 && irr) continue; int n = regForms(b, wh, o); for (int i = 0; i < n; i++) rForm(o[i], b, wh == 1 ? RK_S : wh == 2 ? RK_ED : RK_ING); }
}
static int inS(const char *w, const char *list) {   /* 빈칸으로 나눈 목록에 있나 */
    size_t n = strlen(w); if (!n) return 0;
    for (const char *p = list; *p; ) { const char *e = strchr(p, ' '); size_t l = e ? (size_t)(e - p) : strlen(p); if (l == n && !memcmp(p, w, n)) return 1; if (!e) break; p = e + 1; }
    return 0;
}
static void roleInit(void) {
    if (RWn) return;
    for (size_t s = 0; s < sizeof RSETS / sizeof *RSETS; s++)
        for (const char *p = RSETS[s].w; *p; ) { const char *e = strchr(p, ' '); size_t l = e ? (size_t)(e - p) : strlen(p); char b[40]; snprintf(b, sizeof b, "%.*s", (int)l, p); rwAt(b, 1)->f |= RSETS[s].f; if (!e) break; p = e + 1; }
    for (const char *p = IRR; *p; ) {   /* 과거 · 과거분사를 먼저 (lay 는 lie 의 과거가 먼저) */
        const char *e = strchr(p, '|'); char f[3][24]; int k = 0; const char *q = p;
        while (q < e && k < 3) { const char *sp = q; while (sp < e && *sp != ' ') sp++; snprintf(f[k++], 24, "%.*s", (int)(sp - q), q); q = sp < e ? sp + 1 : e; }
        if (k == 3) { rForm(f[1], f[0], RK_PAST); rForm(f[2], f[0], RK_PP); } p = e + 1;
    }
    for (const char *p = IRR; *p; ) { const char *e = strchr(p, '|'), *sp = p; while (sp < e && *sp != ' ') sp++; char b[24]; snprintf(b, sizeof b, "%.*s", (int)(sp - p), p); rVerb(b, 1); p = e + 1; }
    for (const char *p = RVERBS; *p; ) { const char *e = strchr(p, ' '); size_t l = e ? (size_t)(e - p) : strlen(p); char b[40], ir[3][24]; snprintf(b, sizeof b, "%.*s", (int)l, p); if (!(irrFind(b, ir) && !strcmp(ir[0], b))) rVerb(b, 0); if (!e) break; p = e + 1; }
    rForm("is", "be", RK_S); rForm("are", "be", RK_BASE); rForm("am", "be", RK_BASE); rForm("were", "be", RK_PAST); rForm("being", "be", RK_ING); rForm("has", "have", RK_S); rForm("does", "do", RK_S);
}

/* ---------- 낱말 쪼개기 ---------- */
enum { G_NONE, G_PUNCT, G_S, G_NEG, G_AUX, G_CONJ, G_WH, G_DET, G_PRON, G_TO, G_PREP, G_ADV, G_NUM, G_REL, G_VERB, G_VINF, G_VING, G_ADJ, G_NOUN, G_NAME, G_PART };
#define GB(g) (1u << (g))
#define inG(g, m) ((GB(g) & (m)) != 0)
typedef struct { char *w, *l; int g; } RTk;
typedef struct { int a, b, h, p; } RNp;   /* [a, b) · 머리 · 앞의 전치사 자리 (없으면 -1) */
typedef struct { int has; RNp x; } ROn;
typedef struct { ROn subj, obj, iobj, comp, agent, xobj; int verb, particle, xverb, compw, neg, passive, type, you, there, sub, that, inh, naux, npp, *aux; RNp *pp; } RCl;   /* type: 0 평서 · 1 물음 · 2 명령 · 3 있음 (there is) */
typedef struct { RTk *T; int n, cap; } RTks;
static int rWordCh(U c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0x1FFF && c != 0xD7 && c != 0xF7) || (c >= 0x2070 && c <= 0x2FFF) || (c >= 0x3040 && c <= 0xFEFF) || c >= 0xFF66; }
static int rAl(U c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static void tkPush(RTks *K, const char *w, const char *l) { if (K->n == K->cap) { K->cap = K->cap ? K->cap * 2 : 32; K->T = jb_realloc(K->T, sizeof(RTk) * (size_t)K->cap); } K->T[K->n].w = jb_strdup(w); K->T[K->n].l = jb_strdup(l); K->T[K->n++].g = G_NONE; }
static int rEnds(const char *s, const char *suf) { size_t n = strlen(s), m = strlen(suf); return n >= m && !strcmp(s + n - m, suf); }
static int rLen(const char *s) { int n = 0; for (; *s; s++) n += ((unsigned char)*s & 0xC0) != 0x80; return n; }   /* 글자 수 */
static void rToks(const char *s, RTks *K) {
    int n; U *t = decode(s, &n); for (int i = 0; i < n; i++) if (t[i] == 0x2019 || t[i] == 0x2018) t[i] = '\'';
    for (int i = 0; i < n; ) {
        if (!rWordCh(t[i])) { if (t[i] < 0x80 && t[i] && strchr(".,!?;:", (int)t[i])) { char p[2] = {(char)t[i], 0}; tkPush(K, p, p); } i++; continue; }
        int a = i; while (i < n && rWordCh(t[i])) i++;
        if (i + 1 < n && t[i] == '\'' && rAl(t[i + 1])) { i++; while (i < n && rAl(t[i])) i++; }
        size_t cap = (size_t)(i - a) * 4 + 8; char *w = jb_alloc(cap), *l = jb_alloc(cap); int m = 0; for (int q = a; q < i; q++) m += sjEnc(t[q], w + m); w[m] = 0;
        for (int q = 0; q <= m; q++) l[q] = w[q] >= 'A' && w[q] <= 'Z' ? (char)(w[q] + 32) : w[q];
        size_t ln = (size_t)m; int done = 0;
        if (ln > 3 && !strcmp(l + ln - 3, "n't")) {
            l[ln - 3] = 0;
            if (inS(l, "do does did is are was were have has had wo ca would could should must ai")) { const char *mp = !strcmp(l, "ca") ? "can" : !strcmp(l, "wo") ? "will" : !strcmp(l, "ai") ? "is" : NULL; w[ln - 3] = 0; tkPush(K, mp ? mp : w, mp ? mp : l); tkPush(K, "n't", "n't"); done = 1; }
            else l[ln - 3] = 'n';
        }
        static const char *CT[] = {"'m", "'re", "'ve", "'ll", "'d", "'s"};
        for (int c = 0; c < 6 && !done; c++) { size_t cl = strlen(CT[c]); if (ln > cl && !strcmp(l + ln - cl, CT[c])) { w[ln - cl] = 0; l[ln - cl] = 0; tkPush(K, w, l); tkPush(K, CT[c], CT[c]); done = 1; } }
        if (!done) tkPush(K, w, l);
        free(w); free(l);
    }
    free(t);
}

/* ---------- 낱말마다 갈래 ---------- */
static int rCl(const RTk *T, int i) { int j = i - 1; while (j >= 0 && T[j].g != G_CONJ && T[j].g != G_PUNCT) j--; return j + 1; }   /* 이 절이 시작한 자리 */
static int rPend(const RTk *T, int i) { for (int j = i - 1; j >= 0 && T[j].g != G_CONJ && T[j].g != G_PUNCT; j--) { if (T[j].g == G_VERB) return 0; if (T[j].g == G_AUX) return 1; } return 0; }   /* 앞의 조동사 뒤에 아직 동사가 없음 (did the waiter bring) */
static int rAnyG(const RTk *T, int a, int b, unsigned m) { for (int j = a; j < b; j++) if (inG(T[j].g, m)) return 1; return 0; }
static int rFirstG(const RTk *T, int a, int b, unsigned m) { for (int j = a; j < b; j++) if (inG(T[j].g, m)) return j; return -1; }
#define RVA (GB(G_VERB) | GB(G_AUX))
static int rRelish(const RTk *T, int i) {   /* 이 절의 앞쪽에 관계절이 열렸나 (that · who · 이름씨 + 주격 대명사) */
    int a = rCl(T, i); for (int j = a; j < i; j++) if (T[j].g == G_REL || (T[j].g == G_WH && j > a) || (T[j].g == G_PRON && (rF(T[j].l) & RF_PSUB) && j > a && inG(T[j - 1].g, GB(G_NOUN) | GB(G_NAME)))) return 1;
    return 0;
}
#define VERY "very so too quite really pretty extremely"
static void rTag(RTk *T, int n) {
    for (int i = 0; i < n; i++) {   /* 첫 훑기: 닫힌 낱말 */
        const char *l = T[i].l, *w = T[i].w, *nl = i + 1 < n ? T[i + 1].l : "", *pl = i ? T[i - 1].l : ""; unsigned f = rF(l), nf = rF(nl); int pg = i ? T[i - 1].g : G_NONE, g = G_NONE;
        if (l[0] && !l[1] && strchr(".,!?;:", l[0])) g = G_PUNCT;
        else if (!strcmp(l, "'s")) {   /* 's: let's = us · it's / 뒤가 형용사 · 관사 · -ing = is · 나머지는 "의" */
            if (!strcmp(pl, "let")) { free(T[i].l); T[i].l = jb_strdup("us"); g = G_PRON; }
            else if (inS(pl, "it that there he she here what who where how this everything everyone nothing") || (nf & (RF_ADJ | RF_ADV | RF_NEG)) || inS(nl, "a an the been going not no worth like just in on at") || (rEnds(nl, "ing") && rLen(nl) > 4)) { free(T[i].l); T[i].l = jb_strdup("is"); g = G_AUX; }
            else g = G_S;
        }
        else if (f & RF_NEG) g = G_NEG;
        else if (f & RF_AUX) g = G_AUX;
        else if (inS(l, "when where while") && (!i || pg == G_PUNCT || pg == G_CONJ) && strcmp(T[n - 1].l, "?") && !(i + 1 < n && (nf & RF_AUX))) g = G_CONJ;
        else if ((f & RF_WH) && (!i || pg == G_PUNCT || pg == G_CONJ || (i == 1 && T[0].g == G_ADV))) g = G_WH;
        else if ((f & RF_DET) && !inS(l, "that this these those her no all both some any his")) g = G_DET;
        else if ((f & RF_PSUB) || ((f & RF_PIND) && !inS(l, "this that these those there one"))) g = G_PRON;
        else if (f & RF_POBJ) g = G_PRON;
        else if (!strcmp(l, "to")) g = G_TO;
        else if (inS(l, "as after before since until till once") && i + 1 < n && (nf & RF_PSUB) && strcmp(nl, "who")) g = G_CONJ;   /* as I explained */
        else if ((f & RF_PREP) && strcmp(l, "like")) g = G_PREP;
        else if (f & RF_PART) g = G_PREP;
        else if (!strcmp(l, "so") && i + 1 < n && ((nf & (RF_ADJ | RF_ADV)) || inS(nl, "much many"))) g = G_ADV;
        else if (f & RF_CONJ) g = G_CONJ;
        else if ((f & RF_ADV) || (rEnds(l, "ly") && rLen(l) > 4 && w[0] >= 'a' && w[0] <= 'z' && !inS(l, "family belly jelly assembly supply reply fly italy july bully ally monopoly butterfly lily rally apply") && !(i && pg == G_DET))) g = G_ADV;
        else if ((l[0] && strspn(l, "0123456789") == strlen(l)) || inS(l, "one two three four five six seven eight nine ten")) g = G_NUM;
        T[i].g = g;
    }
    for (int i = 0; i < n; i++) {   /* 둘째 훑기: 열린 낱말 — 앞 낱말의 갈래로 */
        if (T[i].g) continue;
        const char *l = T[i].l, *w = T[i].w, *pl = i ? T[i - 1].l : "", *nxt = i + 1 < n ? T[i + 1].l : ""; int prev = i ? T[i - 1].g : G_NONE, has = i + 1 < n, ng = has ? T[i + 1].g : -1, g; unsigned nf = rF(nxt), k = rK(l);
#define NGIN(m) (ng >= 0 && inG(ng, m))
        if (inS(l, "that this these those her his no all both some any")) {   /* 뒤에 이름씨가 오면 한정사, 아니면 대명사 (that 은 절을 잇기도) */
            int nxo = (has && ng == G_NONE && !rK(nxt)) || (has && (nf & RF_ADJ));
            if (!strcmp(l, "that") && (prev == G_NONE || prev == G_PUNCT)) g = nxo ? G_DET : G_PRON;
            else if (!strcmp(l, "that")) g = nxo && inG(prev, RVA | GB(G_PREP) | GB(G_TO)) ? G_DET : G_REL;
            else g = has && (ng == G_NONE || ng == G_NUM) && !(rK(nxt) && !inG(prev, RVA | GB(G_PREP) | GB(G_TO)) && inS(l, "this these those")) ? G_DET : G_PRON;
            T[i].g = g; continue;
        }
        if (!strcmp(l, "like")) {
            int noverb = !rAnyG(T, rCl(T, i), i, RVA);
            T[i].g = inG(prev, GB(G_NEG) | GB(G_PRON) | GB(G_WH) | GB(G_REL)) || rPend(T, i) || (inG(prev, GB(G_NOUN) | GB(G_NAME) | GB(G_ADV)) && noverb) ? G_VERB : prev == G_TO ? G_VINF : G_PREP; continue;
        }
        int isadj = (rF(l) & RF_ADJ) || (rLen(l) > 5 && (rEnds(l, "ous") || rEnds(l, "ful") || rEnds(l, "less") || rEnds(l, "able") || rEnds(l, "ible") || rEnds(l, "ive") || rEnds(l, "ish")));
        if (k) {   /* 동사 표에 있는 꼴 */
            if (prev == G_TO && (k & RK_BASE)) g = G_VINF;
            else if (inG(prev, GB(G_DET) | GB(G_S) | GB(G_NUM) | GB(G_ADJ))) g = (k & (RK_ED | RK_PP | RK_ING | RK_PAST)) && has && ng == G_NONE && !rK(nxt) ? G_ADJ : G_NOUN;
            else if (prev == G_PREP) g = k & RK_ING ? G_VING : G_NOUN;
            else if (prev == G_ADV && inS(pl, VERY) && i >= 2 && (rF(T[i - 2].l) & RF_BE) && (k & (RK_ED | RK_PP))) g = G_ADJ;
            else if (inG(prev, GB(G_AUX) | GB(G_NEG) | GB(G_PRON) | GB(G_WH) | GB(G_REL)) || (prev == G_ADV && i >= 2 && inG(T[i - 2].g, GB(G_AUX) | GB(G_NEG) | GB(G_PRON) | GB(G_NOUN) | GB(G_NAME)))) g = G_VERB;
            else if (inG(prev, GB(G_NOUN) | GB(G_NAME))) {
                int before = rAnyG(T, rCl(T, i), i, RVA);
                if (rPend(T, i)) g = G_VERB;
                else if (before && rRelish(T, i) && k != RK_ING && has && (NGIN(GB(G_DET) | GB(G_PRON) | GB(G_NUM) | GB(G_AUX) | GB(G_NEG)) || (nf & (RF_DET | RF_ADJ)))) g = G_VERB;
                else if (before) g = k & (RK_ED | RK_PP) ? G_ADJ : k & RK_ING ? G_VING : G_NOUN;
                else if (!(k & ~(unsigned)(RK_BASE | RK_S))) {   /* 이름씨 뒤의 바탕꼴 · -s: 뒤에 다른 동사가 있으면 이름씨 겹침 (the pizza order was wrong) */
                    int later = 0; for (int j = i + 1; j < n && !later; j++) if (T[j].g != G_CONJ && T[j].g != G_PUNCT && ((rF(T[j].l) & RF_AUX) || (rK(T[j].l) & (RK_PAST | RK_ED)))) later = 1;
                    g = later && !(nf & (RF_DET | RF_POBJ | RF_PREP)) ? G_NOUN : G_VERB;
                }
                else g = k == RK_ING ? G_VING : G_VERB;
            }
            else if (prev == G_NONE || inG(prev, GB(G_PUNCT) | GB(G_CONJ) | GB(G_ADV))) g = k == RK_S && (prev == G_NONE || prev == G_PUNCT) ? G_NOUN : (k & RK_BASE) || prev == G_CONJ || !(k & RK_ING) ? G_VERB : G_VING;
            else if (prev == G_VERB && rRelish(T, i) && !(k & RK_ING) && has && (NGIN(GB(G_DET) | GB(G_PRON) | GB(G_NUM)) || (nf & (RF_DET | RF_ADJ)))) g = G_VERB;
            else if (inG(prev, GB(G_VERB) | GB(G_VINF) | GB(G_VING))) g = k & RK_ING ? G_VING : k & (RK_BASE | RK_S) ? G_NOUN : G_VERB;
            else g = G_VERB;
            T[i].g = g; continue;
        }
        if (isadj) { T[i].g = G_ADJ; continue; }
        int low = w[0] && strspn(w, "abcdefghijklmnopqrstuvwxyz") == strlen(w), c0 = rCl(T, i), ed = rEnds(l, "ed");   /* 표에 없는 낱말 */
        if (low && ed && inS(pl, "get gets got getting feel feels felt seem seems seemed look looks looked become became")) { T[i].g = G_ADJ; continue; }
        if (low && rPend(T, i) && (prev == G_NEG || (prev == G_AUX && (rF(pl) & (RF_MODAL | RF_DO)) && rAnyG(T, c0, i, GB(G_PRON) | GB(G_NOUN) | GB(G_NAME))) || (prev == G_ADV && i >= 2 && inG(T[i - 2].g, GB(G_NEG) | GB(G_AUX)) && !(rF(T[i - 2].l) & RF_BE)))) {
            int be = 0; for (int j = c0; j < i; j++) be |= (rF(T[j].l) & RF_BE) != 0;
            if (!be) { T[i].g = G_VERB; continue; }   /* can't guarantee */
        }
        if (low && prev == G_TO && has && ((nf & (RF_DET | RF_POBJ)) || inS(nxt, "it you"))) g = G_VINF;
        else if (low && prev == G_PRON && (rF(pl) & RF_PSUB) && strcmp(pl, "who") && !rAnyG(T, c0, i, RVA)) g = G_VERB;   /* I spit it */
        else if (ed && prev == G_ADV && inS(pl, VERY) && i >= 2 && (rF(T[i - 2].l) & RF_BE)) g = G_ADJ;
        else if (w[0] >= 'A' && w[0] <= 'Z' && i && prev != G_PUNCT) g = G_NAME;
        else if (rLen(l) > 3 && ed && ((inG(prev, GB(G_NOUN) | GB(G_NAME) | GB(G_PRON) | GB(G_REL)) && !rAnyG(T, c0, i, RVA)) || (inG(prev, GB(G_NEG) | GB(G_ADV) | GB(G_AUX)) && (rPend(T, i) || !rAnyG(T, c0, i, GB(G_VERB))) && i >= 2))) g = G_VERB;   /* the mechanic overcharged me */
        else g = G_NOUN;
        T[i].g = g;
#undef NGIN
    }
}

/* ---------- 이름씨 덩이 ---------- */
#define NOUNISH (GB(G_NOUN) | GB(G_NAME) | GB(G_PRON) | GB(G_NUM))
static int rNps(const RTk *T, int a, int b, RNp *out) {   /* [a, b) 의 덩이들 → 수 (out 은 b - a 칸이면 넉넉함) */
    int no = 0;
    for (int i = a; i < b; ) {
        int t = T[i].g;
        if (!(inG(t, GB(G_DET) | GB(G_NUM) | GB(G_ADJ) | GB(G_NOUN) | GB(G_NAME) | GB(G_PRON)) || (t == G_WH && inS(T[i].l, "what who whom which")))) { i++; continue; }
        int j = i, ti = t;
        if (t == G_PRON || t == G_WH) j = i + 1;
        if (t == G_WH && inS(T[i].l, "what which") && j < b && inG(T[j].g, GB(G_NOUN) | GB(G_ADJ) | GB(G_NAME))) ti = G_DET;   /* what food · which door */
        if (ti != G_PRON && ti != G_WH) {
            j = i;
            while (j < b && (inG(T[j].g, GB(G_DET) | GB(G_NUM) | GB(G_ADJ) | GB(G_NOUN) | GB(G_NAME) | GB(G_S) | GB(G_WH)) || (T[j].g == G_ADV && j + 1 < b && T[j + 1].g == G_ADJ))) {
                if (j > i && T[j].g == G_DET && inG(T[j - 1].g, GB(G_NOUN) | GB(G_NAME))) break;   /* 이름씨 뒤의 한정사는 새 덩이 (the violin | every morning) */
                j++;
            }
        }
        int h = j - 1; while (h > i && !inG(T[h].g, NOUNISH)) h--;
        if (!inG(T[h].g, NOUNISH | GB(G_WH))) { i = j; continue; }
        int p = i - 1; while (p >= a && T[p].g == G_ADV) p--;
        out[no].a = i; out[no].b = j; out[no].h = h; out[no].p = p >= a && (T[p].g == G_PREP || T[p].g == G_TO) ? p : -1; no++; i = j;
    }
    return no;
}

/* ---------- 절 하나 ---------- */
static int rClause(RTk *T, int n, int a, int b, const ROn *inherit, RCl *r) {   /* [a, b) → 1 · 동사가 없으면 0 */
    int v0 = rFirstG(T, a, b, RVA); if (v0 < 0) return 0;
    RNp *N = jb_alloc(sizeof(RNp) * (size_t)(n + 1)); int nn;
    {   /* 관계절은 건너뜀: the steak (that the chef cooked) was cold · the bottles (they sell) cost … */
        int rel = -1; for (int i = a; i <= v0 && rel < 0; i++) if (T[i].g == G_REL || (T[i].g == G_WH && i > a && inG(T[i - 1].g, GB(G_NOUN) | GB(G_NAME)))) rel = i;
        if (rel < 0 && v0 - 1 > a && T[v0 - 1].g == G_PRON && (rF(T[v0 - 1].l) & RF_PSUB) && inG(T[v0 - 2].g, GB(G_NOUN) | GB(G_NAME))) rel = v0 - 1;
        if (rel >= 0) {
            int j = v0; while (j < b && inG(T[j].g, GB(G_AUX) | GB(G_NEG) | GB(G_ADV))) j++; if (j < b && T[j].g == G_VERB) j++;
            int nx = rFirstG(T, j, b, RVA);
            if (nx >= 0) { ROn pre = {0}; nn = rNps(T, a, rel, N); for (int i = 0; i < nn && !pre.has; i++) if (N[i].p < 0) { pre.has = 1; pre.x = N[i]; } free(N); int ok = rClause(T, n, nx, b, pre.has ? &pre : NULL, r); if (ok) r->inh = 0; return ok; }
        }
    }
    memset(r, 0, sizeof *r); r->particle = r->xverb = r->compw = -1;
    int first = v0, q = 0, later = -1, main_, vend, ng = 0, inv = 0, qthere = 0, qm = b < n && !strcmp(T[b].l, "?"), *grp = jb_alloc(sizeof(int) * (size_t)(b - a + 2));
    if (T[first].g == G_AUX && !(a < first && inS(T[a].l, "there here")) && first + 1 < b && inG(T[first + 1].g, GB(G_DET) | GB(G_PRON) | GB(G_NOUN) | GB(G_NAME) | GB(G_ADJ) | GB(G_NEG) | GB(G_NUM))) {   /* 물음: 조동사가 맨 앞 (또는 물음말 바로 뒤) 이고 뒤에 주어 */
        q = 1; for (int k = a; k < first; k++) if (!(inG(T[k].g, GB(G_WH) | GB(G_ADV) | GB(G_CONJ)) || (inG(T[k].g, GB(G_NOUN) | GB(G_ADJ)) && T[a].g == G_WH))) q = 0;
    }
    if (q) {
        for (int i = first + 1; i < b && later < 0; i++) if (T[i].g == G_VERB) later = i;
        if (later < 0 && (rF(T[first].l) & RF_MODAL)) later = rFirstG(T, first + 1, b, RVA);   /* can I have … */
        nn = rNps(T, first + 1, later >= 0 ? later : b, N); int got = 0;
        if (later < 0 && !qm && first == a && inS(T[first].l, "have do") && !(rF(T[first + 1].l) & RF_PSUB)) q = 0;   /* Have a seat. · Do the dishes. = 명령 */
        else {
            for (int i = 0; i < nn && !got; i++) if (N[i].p < 0) { r->subj.has = 1; r->subj.x = N[i]; got = 1; }
            if (!got) q = 0; else if (later < 0 && !qm && a < first && T[a].g != G_WH) inv = 1;   /* Now is the time. = 차례만 바뀐 평서문 */
        }
    }
    if (q) { grp[ng++] = first; if (later >= 0) { grp[ng++] = later; main_ = later; } else main_ = first; vend = main_ + 1; }
    else {
        int i = first; ng = 0;
        while (i < b && inG(T[i].g, GB(G_AUX) | GB(G_NEG) | GB(G_ADV) | GB(G_VERB))) { grp[ng++] = i; if (T[i].g == G_VERB) break; i++; }
        while (ng && inG(T[grp[ng - 1]].g, GB(G_ADV) | GB(G_NEG))) ng--;
        main_ = -1; for (int k = 0; k < ng; k++) if (T[grp[k]].g == G_VERB) main_ = grp[k]; if (main_ < 0) for (int k = 0; k < ng; k++) if (T[grp[k]].g == G_AUX) main_ = grp[k];
        vend = main_ + 1;
        nn = rNps(T, a, first, N); int q0 = -1; for (int i = 0; i < nn; i++) if (N[i].p < 0) q0 = i;
        if (q0 >= 0) {   /* 동사에 가장 가까운 덩이 · and 로 묶였으면 그 묶음의 첫째 (my friend and I) */
            for (;;) { int pv = -1; for (int i = 0; i < q0; i++) if (N[i].p < 0) pv = i; if (pv < 0 || N[q0].a - N[pv].b != 1 || strcmp(T[N[pv].b].l, "and")) break; q0 = pv; }
            r->subj.has = 1; r->subj.x = N[q0];
        }
        if (T[a].g == G_VING) { r->subj.has = 1; r->subj.x.a = a; r->subj.x.b = a + 1; r->subj.x.h = a; r->subj.x.p = -1; }   /* Cooking the steak took an hour */
        if (a < first && inS(T[a].l, "there here") && (rF(T[main_].l) & RF_BE)) {   /* there is X · here is X → X 가 주어 */
            nn = rNps(T, vend, b, N); for (int i = 0; i < nn; i++) if (N[i].p < 0) { r->subj.has = 1; r->subj.x = N[i]; r->type = 3; r->there = 1; break; }
        } else if (first == a && main_ == first && (rF(T[main_].l) & RF_BE) && vend < b && !strcmp(T[vend].l, "there")) {   /* Is there X? */
            nn = rNps(T, vend + 1, b, N); for (int i = 0; i < nn; i++) if (N[i].p < 0) { r->subj.has = 1; r->subj.x = N[i]; r->there = 1; qthere = 1; break; }
        }
    }
    r->neg = rAnyG(T, a, vend, GB(G_NEG)) || (q && first + 1 < b && T[first + 1].g == G_NEG) || (vend < b && T[vend].g == G_NEG);
    int bes = 0; r->aux = jb_alloc(sizeof(int) * (size_t)(ng + 1));
    for (int z = 0; z < (q ? 1 : ng); z++) { int k = q ? first : grp[z]; if (T[k].g == G_AUX && k != main_) r->aux[r->naux++] = k; if ((rF(T[k].l) & RF_BE) && k != main_) bes = 1; }
    r->verb = main_; const char *ml = T[main_].l; unsigned f = rK(ml);
    if (bes && (((f & (RK_PP | RK_ED | RK_PAST)) && !(f & RK_ING)) || (!f && rEnds(ml, "ed")))) r->passive = 1;   /* 표에 없는 동사도 be + -ed 면 수동 */
    int k = vend;
    if (k < b && (rF(T[k].l) & RF_PART) && inG(T[k].g, GB(G_PREP) | GB(G_ADV)) && !inS(ml, "go goes went gone going come came comes walk walked run ran drive drove move moved fall fell get got") && k + 1 < b && inG(T[k + 1].g, GB(G_DET) | GB(G_PRON) | GB(G_NOUN) | GB(G_NAME) | GB(G_ADJ) | GB(G_NUM))) { r->particle = k; T[k].g = G_PART; k++; }   /* pick up the phone */
    if (q && main_ == first && r->subj.has) { r->subj.x.b = r->subj.x.h + 1; if (r->subj.x.b > k) k = r->subj.x.b; }   /* Is he a doctor? · Is the soup cold? — 주어는 머리 낱말까지 · 그 뒤가 보어 */
    nn = rNps(T, k, b, N);
    RNp *fr = jb_alloc(sizeof(RNp) * (size_t)(nn + 1)); int nf = 0; r->pp = jb_alloc(sizeof(RNp) * (size_t)(nn + 1)); r->npp = 0;
    Rw *me = rwAt(ml, 0); const char *vb0 = me && me->k ? me->base : ml;
    for (int i = 0; i < nn; i++) {
        if (N[i].p >= 0) { r->pp[r->npp++] = N[i]; continue; }
        const char *h = T[N[i].h].l, *f0 = T[N[i].a].l;   /* 때를 나타내는 덩이 (every morning · a few times) 는 목적어가 아님 */
        if (inS(h, "bit lot while times today tonight tomorrow yesterday") || ((rF(h) & RF_TIME) && (inS(f0, "every last next this that all each one few several many some") || T[N[i].a].g == G_NUM) && !inS(vb0, "take spend wait last cost waste need have enjoy love hate"))) continue;
        fr[nf++] = N[i];
    }
    int x0 = -1; for (int i = k; i < b && x0 < 0; i++) if (T[i].g == G_VINF || (T[i].g == G_VING && i == k)) x0 = i;
    ROn xkeep = {0}; for (int i = 0; i < nf && !xkeep.has; i++) if (x0 >= 0 && fr[i].a > x0) { xkeep.has = 1; xkeep.x = fr[i]; }
    int kk = k; while (kk < b && inG(T[kk].g, GB(G_ADV) | GB(G_NEG))) kk++;
    if (nf && fr[0].a != kk && T[a].g != G_WH) nf = 0;   /* 목적어는 동사 바로 뒤 */
    if (x0 >= 0) {   /* want to eat pizza → 딸린 동사와 그 목적어 */
        r->xverb = x0; int m = 0; for (int i = 0; i < nf; i++) { if (fr[i].a > x0) { if (!r->xobj.has) { r->xobj.has = 1; r->xobj.x = fr[i]; } } else if (fr[i].a < x0) fr[m++] = fr[i]; }
        nf = m; if (!r->xobj.has) r->xobj = xkeep;
    }
    int isbe = (rF(ml) & RF_BE) != 0, copula = isbe || (inS(ml, "get gets got seem seems seemed become became becomes look looks looked taste tastes tasted smell smells smelled sound sounds sounded feel feels felt") && !nf);
    if (r->passive) {
        int ag = -1; for (int i = 0; i < r->npp; i++) if (!strcmp(T[r->pp[i].p].l, "by")) ag = i;
        if (ag >= 0) { r->agent.has = 1; r->agent.x = r->pp[ag]; for (int i = ag; i + 1 < r->npp; i++) r->pp[i] = r->pp[i + 1]; r->npp--; }
        if (nf) { r->obj.has = 1; r->obj.x = fr[0]; }
    } else if (isbe) {
        if (r->there) { }
        else if (nf) { r->comp.has = 1; r->comp.x = fr[0]; }
        else r->compw = rFirstG(T, k, b, GB(G_ADJ) | GB(G_VERB));
    } else {
        if (nf >= 2 && fr[0].b == fr[1].a) { r->iobj.has = 1; r->iobj.x = fr[0]; r->obj.has = 1; r->obj.x = fr[1]; }   /* brought us wine */
        else if (nf) { r->obj.has = 1; r->obj.x = fr[0]; }
        else if (copula) r->compw = rFirstG(T, k, b, GB(G_ADJ));
    }
    if (q && T[a].g == G_WH && inS(T[a].l, "what whom who which") && !r->obj.has && !r->passive && !isbe) { nn = rNps(T, a, first, N); if (nn) { r->obj.has = 1; r->obj.x = N[0]; } }   /* What did the chef cook? */
    if ((b < n && !strcmp(T[b].l, "?")) || (q && !inv) || qthere || T[a].g == G_WH) r->type = 1;
    if (!r->subj.has) {
        if (inherit) { r->subj = *inherit; r->inh = 1; }
        else {
            int lead = 1; for (int z = a; z < first; z++) if (!inG(T[z].g, GB(G_ADV) | GB(G_NEG) | GB(G_AUX))) lead = 0;
            if (lead && ((rK(T[first].l) & RK_BASE) || inS(T[a].l, "do please")) && (main_ == first || inS(T[a].l, "do please")) && r->type != 1) { r->type = 2; r->you = 1; }   /* 주어 없이 바탕꼴로 시작 = 명령 */
        }
    }
    free(fr); free(N); free(grp); return 1;
}

/* ---------- 문장 → 절들 ---------- */
typedef struct { char *text; RTks K; RCl *cl; int ncl, gen; } Rp;
static Rp RP;
static void rpFree(void) { for (int i = 0; i < RP.K.n; i++) { free(RP.K.T[i].w); free(RP.K.T[i].l); } free(RP.K.T); for (int i = 0; i < RP.ncl; i++) { free(RP.cl[i].pp); free(RP.cl[i].aux); } free(RP.cl); free(RP.text); memset(&RP, 0, sizeof RP); }
#define SUBS "when if because while although though since unless until"
static Rp *roleParse(const char *s) {   /* 같은 글을 이어서 물으면 (subject · verb · object …) 한 번만 계산 */
    roleInit(); if (RP.text && RP.gen == roleGen && !strcmp(RP.text, s)) return &RP;
    rpFree(); RP.text = jb_strdup(s); RP.gen = roleGen; rToks(s, &RP.K); RTk *T = RP.K.T; int n = RP.K.n; if (!n) return &RP;
    rTag(T, n);
    int *cuts = jb_alloc(sizeof(int) * (size_t)(2 * n + 4)), nc = 0; char *thatc = jb_alloc((size_t)n + 2); memset(thatc, 0, (size_t)n + 2); cuts[nc++] = 0;
    for (int i = 1; i < n; i++) {   /* 마침표 · 이음말 (앞뒤에 동사가 있을 때) · 이음말로 시작한 절 뒤의 쉼표 */
        int last = cuts[nc - 1];
        if (T[i].g == G_PUNCT && strchr(".!?;", T[i].l[0])) cuts[nc++] = i + 1;
        else if (T[i].g == G_CONJ || (T[i].g == G_PUNCT && T[i].l[0] == ',' && i + 1 < n && inG(T[i + 1].g, GB(G_CONJ) | GB(G_DET) | GB(G_PRON) | GB(G_NAME) | GB(G_VERB) | GB(G_NOUN) | GB(G_ADJ) | GB(G_AUX)) && (T[last].g == G_CONJ || (last + 1 < n && T[last + 1].g == G_CONJ)))) {
            if (rAnyG(T, i + 1, n, RVA) && rAnyG(T, last, i, RVA)) cuts[nc++] = i;
        }
    }
    for (int i = 1; i < n - 1; i++) {   /* 절을 목적어로 받는 동사: I think (that) the soup was cold */
        int p = i - 1; if (!(rF(T[p].l) & RF_SAY)) continue;
        if (T[i].g == G_REL) { cuts[nc++] = i; thatc[i] = 1; continue; }
        if (inG(T[p].g, GB(G_VERB) | GB(G_ADJ) | GB(G_VINF)) && ((T[i].g == G_PRON && (rF(T[i].l) & RF_PSUB) && strcmp(T[i].l, "who")) || T[i].g == G_DET || inS(T[i].l, "there this that"))) {
            int j = i + 1; while (j < n && !inG(T[j].g, GB(G_CONJ) | GB(G_PUNCT) | RVA)) j++;
            if (j < n && inG(T[j].g, RVA)) { cuts[nc++] = i; thatc[i] = 1; }
        }
    }
    for (int i = 1; i < nc; i++) { int v = cuts[i], j = i - 1; while (j >= 0 && cuts[j] > v) { cuts[j + 1] = cuts[j]; j--; } cuts[j + 1] = v; }   /* 차례대로 · 겹친 것은 하나로 */
    int m = 0; for (int i = 0; i < nc; i++) if (!m || cuts[m - 1] != cuts[i]) cuts[m++] = cuts[i]; nc = m; cuts[nc] = n;
    RP.cl = jb_alloc(sizeof(RCl) * (size_t)(nc + 1)); int prev = -1;
    for (int z = 0; z < nc; z++) {
        int a = cuts[z], b = cuts[z + 1], e = b; if (a >= b) continue;
        while (e > a && T[e - 1].g == G_PUNCT) e--; int s0 = a; while (s0 < e && inG(T[s0].g, GB(G_CONJ) | GB(G_PUNCT) | GB(G_REL))) s0++; if (s0 >= e) continue;
        const ROn *inh = prev >= 0 && s0 > a && !RP.cl[prev].sub && !thatc[a] && RP.cl[prev].subj.has ? &RP.cl[prev].subj : NULL;   /* and called the manager → 앞 절의 주어 */
        RCl *r = &RP.cl[RP.ncl]; if (!rClause(T, n, s0, e, inh, r)) continue;
        if (s0 > a && (inS(T[a].l, SUBS) || inS(T[s0 - 1].l, SUBS))) r->sub = 1;
        if (b < n + 1 && thatc[b]) r->that = 1;
        prev = RP.ncl++;
    }
    free(cuts); free(thatc); return &RP;
}

/* ---------- 값으로 ---------- */
typedef struct { char *s; size_t n, cap; } Rb;
static void rbPut(Rb *b, const char *s) { size_t l = strlen(s); if (b->n + l + 1 > b->cap) { b->cap = (b->n + l + 1) * 2 + 32; b->s = jb_realloc(b->s, b->cap); } memcpy(b->s + b->n, s, l + 1); b->n += l; }
static const char *rHead(const RTk *T, const ROn *o) { return o->has ? T[o->x.h].w : ""; }
static void rPhrase(const RTk *T, const ROn *o, Rb *b) {   /* 덩이 통째 (the red door · the chef's knife) */
    if (!o->has) return; for (int i = o->x.a; i < o->x.b; i++) { if (i > o->x.a && !inS(T[i].w, "'s n't 'm 're 've 'll 'd")) rbPut(b, " "); rbPut(b, T[i].w); }
}
static const char *RNAMES[] = {"subject", "verb", "object", "base", "type", "neg", "passive", "doer", "target", "to", "is", "verb2", "object2", "aux", "subjectAll", "objectAll", "says"};
enum { RN = 17 };
static void rPart(const Rp *P, const RCl *r, int which, Rb *b) {
    const RTk *T = P->K.T; const char *ml = T[r->verb].l;
    switch (which) {
    case 0: rbPut(b, r->you ? "(you)" : rHead(T, &r->subj)); break;
    case 1: rbPut(b, T[r->verb].w); if (r->particle >= 0) { rbPut(b, " "); rbPut(b, T[r->particle].w); } break;
    case 2: rbPut(b, rHead(T, &r->obj)); break;
    case 3: { Rw *e = rwAt(ml, 0); rbPut(b, e && e->k ? e->base : !strcmp(ml, "'m") || !strcmp(ml, "'re") ? "be" : !strcmp(ml, "'ve") ? "have" : !strcmp(ml, "'ll") ? "will" : !strcmp(ml, "'d") ? "would" : ml); break; }
    case 4: rbPut(b, r->type == 1 ? "question" : r->type == 2 ? "command" : r->type == 3 ? "exists" : "statement"); break;
    case 5: rbPut(b, r->neg ? "1" : "0"); break;
    case 6: rbPut(b, r->passive ? "1" : "0"); break;
    case 7: if (r->passive) rbPut(b, rHead(T, &r->agent)); else rPart(P, r, 0, b); break;   /* 실제로 한 이 */
    case 8: rPart(P, r, r->passive ? 0 : 2, b); break;   /* 당한 것 */
    case 9: if (r->iobj.has) rbPut(b, rHead(T, &r->iobj)); else for (int i = 0; i < r->npp; i++) if (!strcmp(T[r->pp[i].p].l, "to")) { rbPut(b, T[r->pp[i].h].w); break; } break;
    case 10: rbPut(b, r->comp.has ? rHead(T, &r->comp) : r->compw >= 0 ? T[r->compw].w : ""); break;
    case 11: if (r->xverb >= 0) rbPut(b, T[r->xverb].w); break;
    case 12: rbPut(b, rHead(T, &r->xobj)); break;
    case 13: for (int i = 0; i < r->naux; i++) { if (i) rbPut(b, " "); rbPut(b, T[r->aux[i]].l); } break;
    case 14: if (r->you) rbPut(b, "(you)"); else rPhrase(T, &r->subj, b); break;
    case 15: rPhrase(T, &r->obj, b); break;
    case 16: rbPut(b, r->that ? "1" : "0"); break;
    }
}
static int role_query(Node *e, Env *env, Value *out) {   /* nup.subject · verb · object · clauseCount · part → 1 (아니면 0) */
    const char *n = e->name; int w = !strcmp(n, "subject") ? 0 : !strcmp(n, "verb") ? 1 : !strcmp(n, "object") ? 2 : !strcmp(n, "clauseCount") ? -2 : !strcmp(n, "part") ? -3 : -1; if (w == -1) return 0;
    char *s = evs(e->args.v[0], env), *nm = NULL; Rp *P = roleParse(s); free(s);
    if (w == -2) { *out = v_num(P->ncl); return 1; }
    int ci = w == -3 ? 2 : 1, c = 1, all = 0, pp = 0;
    if (w == -3) {
        nm = evs(e->args.v[1], env); w = 0; while (w < RN && strcmp(RNAMES[w], nm)) w++;
        if (w == RN) { if (!strcmp(nm, "all")) all = 1; else if ((rF(nm) & RF_PREP) || !strcmp(nm, "like")) pp = 1; else RT(e->args.v[1], "part 의 이름은 subject · verb · object · base · type · neg · passive · doer · target · to · is · verb2 · object2 · aux · subjectAll · objectAll · says · all 이나 전치사 (in · with · on …) 입니다 (받은 값: \"%s\")", nm); }
    }
    if (e->args.n > ci) { double x = evn(e->args.v[ci], env); if (!(x >= 1) || x != floor(x)) RT(e->args.v[ci], "%s 의 절 번호는 1 부터인 정수입니다 (받은 값: %g)", n, x); c = x > 1000000 ? 1000000 : (int)x; }
    Rb b = {0}; rbPut(&b, "");
    if (c <= P->ncl) {
        const RCl *r = &P->cl[c - 1]; const RTk *T = P->K.T;
        if (pp) { for (int i = 0; i < r->npp; i++) if (!strcmp(T[r->pp[i].p].l, nm)) { rbPut(&b, T[r->pp[i].h].w); break; } }
        else if (all) {   /* 모두 한 줄로: subject=chef|verb=burned|…|in=kitchen */
            for (int i = 0; i < RN; i++) { if (i) rbPut(&b, "|"); rbPut(&b, RNAMES[i]); rbPut(&b, "="); rPart(P, r, i, &b); }
            for (int i = 0; i < r->npp; i++) { int dup = 0; for (int j = 0; j < i; j++) dup |= !strcmp(T[r->pp[j].p].l, T[r->pp[i].p].l); if (dup) continue; rbPut(&b, "|"); rbPut(&b, T[r->pp[i].p].l); rbPut(&b, "="); rbPut(&b, T[r->pp[i].h].w); }
        }
        else rPart(P, r, w, &b);
    }
    free(nm); *out = v_strown(b.s); return 1;
}
static int role_stmt(Node *c, Env *env) {   /* nup.addVerbs("zap, teleport"); · nup.addAdjectives("cursed"); → 1 (아니면 0) */
    const char *n = c->name; int vb = !strcmp(n, "addVerbs"); if (!vb && strcmp(n, "addAdjectives")) return 0;
    roleInit(); char *s = evs(c->args.v[0], env); int got = 0;
    for (char *p = s; *p; ) {
        while (*p == ' ' || *p == ',' || *p == '\t' || *p == '\n' || *p == '\r') p++; if (!*p) break;
        char *e = p; while (*e && !strchr(" ,\t\n\r", *e)) e++; char sv = *e; *e = 0;
        for (char *q = p; *q; q++) { if (*q >= 'A' && *q <= 'Z') *q = (char)(*q + 32); if (*q < 'a' || *q > 'z') RT(c->args.v[0], "%s 의 낱말은 영어 글자 (a ~ z) 만으로 적습니다 — 쉼표로 나눔 (받은 낱말: \"%s\")", n, p); }
        if (strlen(p) < 2 || strlen(p) > 30) RT(c->args.v[0], "%s 의 낱말은 2 ~ 30 글자입니다 (받은 낱말: \"%s\")", n, p);
        if (vb) { char ir[3][24]; if (!(irrFind(p, ir) && !strcmp(ir[0], p))) rVerb(p, 0); } else rwAt(p, 1)->f |= RF_ADJ;
        got++; *e = sv; p = e;
    }
    if (!got) RT(c->args.v[0], "%s 에 낱말이 없습니다 (예: \"%s\")", n, vb ? "zap, teleport" : "cursed, haunted");
    free(s); roleGen++; return 1;
}
