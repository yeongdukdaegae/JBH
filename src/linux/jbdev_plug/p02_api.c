/* p02_api.c — API: 글자 · 설정 · 실행 · 파일
 * jbdev_plug.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 글자 번호 → 바이트 */
static size_t chPos(size_t ci) {
    size_t n = blen(), p = 0;
    while (ci && p < n) {
        p = nextChar(p);
        ci--;
    }
    return p;
}

static size_t posCh(size_t p) {
    size_t c = 0;
    for (size_t i = 0; i < p; i++)
        if (((unsigned char)bat(i) & 0xC0) != 0x80) c++;
    return c;
}

/* 글자 가운데면 그 글자 머리로 */
static size_t bytePos(int b) {
    size_t n = blen(), p = b < 0 ? 0 : (size_t)b;
    if (p > n) p = n;
    while (p > 0 && p < n && ((unsigned char)bat(p) & 0xC0) == 0x80) p--;
    return p;
}

static char *uTextL(void) {
    if (CURD < 0 || CVDOC) return NULL;
    return bcopy_(0, blen());
}

static void uSetTextL(const char *u) {
    if (CURD < 0 || CVDOC || RO || !u) return;
    size_t n = strlen(u);
    replaceRange(0, blen(), u, n, n < CUR ? n : CUR);
    redrawEdit(!MODIFIED);
}

static void uSelL(int *a, int *b) {
    size_t s = hasSel() ? selA() : CUR, e = hasSel() ? selB() : CUR;
    if (a) *a = (int)s;
    if (b) *b = (int)e;
}

static void selSet(size_t pa, size_t pb) {
    SEL = pa == pb ? (size_t)-1 : pa;
    CUR = pb;
    ensureVisible();
    redrawAll();
}

static void uSelectL(int a, int b) {
    if (CURD < 0 || CVDOC) return;
    selSet(bytePos(a), bytePos(b));
}

static void uReplaceL(const char *u) {
    if (CURD < 0 || CVDOC || RO || !u) return;
    size_t a = hasSel() ? selA() : CUR, b = hasSel() ? selB() : CUR, n = strlen(u);
    SEL = (size_t)-1;
    replaceRange(a, b, u, n, a + n);
    redrawEdit(!MODIFIED);
}

static const char *uFileL(void) { return CURD >= 0 && !CVDOC && PATH && !RO ? PATH : ""; }

static const char *uProjectL(void) { return PROJDIR ? PROJDIR : ""; }

static int uOpenL(const char *u) {
    struct stat st;
    int ok = u && stat(u, &st) == 0 && S_ISREG(st.st_mode);
    if (ok) openDoc(u);
    return ok;
}

static AcItem *PLAC;
static int NPLAC;

static void plAcAppend(void) {
    if (!NPLAC) return;
    ACI = xrealloc(ACI, sizeof(AcItem) * (size_t)(NACI + NPLAC));
    memcpy(ACI + NACI, PLAC, sizeof(AcItem) * (size_t)NPLAC);
    NACI += NPLAC;
}

static void uCompleteL(const char *lib, const char *label, const char *detail, const char *ins, const char *doc) {
    if (!label || !*label) return;
    PLAC = xrealloc(PLAC, sizeof(AcItem) * (size_t)(NPLAC + 1));
    AcItem a = {
        strdup(lib && *lib ? lib : "jawbreaker"), strdup(label),         "function", strdup(detail ? detail : ""),
        strdup(ins && *ins ? ins : label),        strdup(doc ? doc : "")};
    PLAC[NPLAC++] = a;
    if (ACLOADED) {
        ACI = xrealloc(ACI, sizeof(AcItem) * (size_t)(NACI + 1));
        ACI[NACI++] = a;
    }
}

static char PLDOC[32][4300];
static int NPLDOC;

/* 「내장 설명서」 맨 끝에 (읽기 전용) — ~/.config/jdh/plugin-docs/<제목>.jbl */
static void uDocL(const char *title, const char *text) {
    if (!title || !*title || NPLDOC >= 32) return;
    char t[200];
    snprintf(t, sizeof t, "%s", title);
    for (char *q = t; *q; q++)
        if (*q == '/') *q = '_';
    char d[4200];
    cfgPath(d, sizeof d, "plugin-docs");
    mkdir(d, 0755);
    snprintf(PLDOC[NPLDOC], sizeof PLDOC[0], "%s/%s.jbl", d, t);
    FILE *f = fopen(PLDOC[NPLDOC], "wb");
    if (f) {
        if (text) fwrite(text, 1, strlen(text), f);
        fclose(f);
        NPLDOC++;
    }
    if (PROJDIR || WELCOME) {
        treeBuild();
        paintTree();
    }
}

static void plDocsTree(int *root) {
    for (int i = 0; i < NPLDOC; i++) {
        if (NTN + 2 > TNCAP) {
            TNCAP = TNCAP ? TNCAP * 2 : 128;
            TN = xrealloc(TN, sizeof(TNode) * TNCAP);
        }
        if (*root < 0) {
            *root = NTN;
            TN[NTN++] = (TNode){strdup("내장 설명서"), NULL, 0, 1, PROJDIR == NULL, 1};
        }
        TN[NTN++] = (TNode){strdup(baseName(PLDOC[i])), strdup(PLDOC[i]), 1, 0, 0, 1};
    }
}

static void uOnL(JdhEvFnU fn, void *ud) {
    if (fn && NLPE < 64) LPE[NLPE++] = (LPlEv){NULL, fn, ud};
}

static void phOnL(JdhEvFn fn, void *ud) {
    if (fn && NLPE < 64) LPE[NLPE++] = (LPlEv){fn, NULL, ud};
}

static void phFreeL(void *p) { free(p); }

static JdhColor phColorL(int k) {
    uint32_t c;
    switch (k) {
        case JDH_C_BG: c = TH.bg; break;
        case JDH_C_PANEL: c = TH.panel; break;
        case JDH_C_TEXT: c = TH.text; break;
        case JDH_C_DIM: c = TH.dim; break;
        case JDH_C_ACCENT: c = TH.accent; break;
        case JDH_C_LINE: c = TH.line; break;
        case JDH_C_PANEL2: c = TH.panel2; break;
        case JDH_C_DEEP: c = TH.deep; break;
        case JDH_C_ACCENT2: c = TH.accent2; break;
        case JDH_C_KEYWORD: c = SY.pink; break;
        case JDH_C_TYPE: c = SY.mint; break;
        case JDH_C_STRING: c = SY.yellow; break;
        case JDH_C_NUMBER: c = SY.violet; break;
        case JDH_C_COMMENT: c = SY.com; break;
        case JDH_C_CODE: c = SY.code; break;
        case JDH_C_ERROR: c = SY.red; break;
        default: c = TH.text;
    }
    return (JdhColor)pxCr(c);
}

/* 플러그인 테마 (보기 메뉴의 테마 줄 · 고른 것은 dev-settings 의 ptheme=) */
typedef struct {
    char *name;
    int light;
    JdhColor ui[9], syn[10];
} LPTheme;

static LPTheme LPT[13];
static int NLPT;
static char SETPTHEME[128];

static void plThemeApply(int k) {
    PTHEME = k;
    if (k < 0 || k >= NLPT) {
        PTHEME = -1;
        themeApply(THEME);
        return;
    }
    /* Theme · SynCol 의 차례 = JdhTheme ui · syn 의 차례 */
    themeApply(LPT[k].light ? 2 : 0);
    uint32_t *ui = (uint32_t *)&TH, *sy = (uint32_t *)&SY;
    for (int i = 0; i < 9; i++)
        if (LPT[k].ui[i] != JDH_NOCOLOR) ui[i] = crPx(LPT[k].ui[i]);
    for (int i = 0; i < 10; i++)
        if (LPT[k].syn[i] != JDH_NOCOLOR) sy[i] = crPx(LPT[k].syn[i]);
}

static int uThemeL(const char *name, int light, const JdhColor ui[9], const JdhColor syn[10]) {
    if (!name || !ui || !syn || NLPT >= 13) return 0;
    LPTheme *p = &LPT[NLPT];
    p->name = strdup(name);
    p->light = light;
    memcpy(p->ui, ui, sizeof p->ui);
    memcpy(p->syn, syn, sizeof p->syn);
    if (SETPTHEME[0] && !strcmp(SETPTHEME, p->name)) plThemeApply(NLPT);
    return 3 + NLPT++;
}

static void clearAll_(void) {
    if (fb) {
        fill(0, 0, W, H, TH.bg);
        damage(0, 0, W, H);
    }
}

static void phHideL(int pane,
                    int hidden) { /* JDH_PANE_* 숨김 · 다시 보임 (프로젝트 · 로그는 숨기기 전 상태로 되돌림) */
    static int keepE = 1, keepL = 1;
    if (pane < 1 || pane >= 16) return;
    hidden = hidden != 0;
    if (PHIDE[pane] == hidden) return;
    PHIDE[pane] = (unsigned char)hidden;
    if (pane == JDH_PANE_PROJECT) {
        if (hidden) {
            keepE = EXPL;
            EXPL = 0;
        } else EXPL = keepE;
    } else if (pane == JDH_PANE_LOG) {
        if (hidden) {
            keepL = LOGV;
            LOGV = 0;
        } else LOGV = keepL;
    }
    clearAll_();
    paintAll();
    drawStatus();
}

typedef struct {
    char icon[16], *tip;
    JdhCmdFn fn;
    void *ud;
} LPBtn;

static LPBtn LPB[16];
static int NLPB;

static int uButtonL(const char *icon, const char *tip, JdhCmdFn fn, void *ud) {
    if (!fn || NLPB >= 16) return 0;
    snprintf(LPB[NLPB].icon, sizeof LPB[0].icon, "%s", icon && *icon ? icon : "◆");
    LPB[NLPB].tip = strdup(tip ? tip : "");
    LPB[NLPB].fn = fn;
    LPB[NLPB].ud = ud;
    NLPB++;
    paintToolbar();
    return NLPB;
}

static unsigned char MHIDE[64]; /* menuHide: JDH_M_* 를 숨긴 것 */

static int menuHidden(int cmd) {
    static const int MAP[][2] = {{JDH_M_NEWFILE, C_NEWFILE}, {JDH_M_NEWPROJECT, C_NEWPROJ},     {JDH_M_OPEN, C_OPENDIR},
                                 {JDH_M_SAVE, C_SAVE},       {JDH_M_CLOSEPROJECT, C_CLOSEPROJ}, {JDH_M_CHECK, C_CHECK},
                                 {JDH_M_EXPLORE, C_EXPLORE}};
    for (size_t i = 0; i < sizeof MAP / sizeof *MAP; i++)
        if (MAP[i][1] == cmd && MAP[i][0] < 64 && MHIDE[MAP[i][0]]) return 1;
    return 0;
}

static void phMenuHideL(int item, int hidden) {
    if (item > 0 && item < 64) MHIDE[item] = (unsigned char)(hidden != 0);
}

static void phRelayoutL(void) { paintAll(); }

static const char *uLangL(void) { return LANGC; }

typedef struct {
    char id[64], lang[3][8];
    char *js[3];
} LTr;

static LTr LTR[32];
static int NLTR;

typedef struct {
    char *k, *v;
    wchar_t *w;
} LTrS;

static LTrS *LTRS;
static int NLTRS;

/* plugins/<id>/lang/<언어>.json → en → ko → 키 그대로 · 한 번 찾은 것은 둠 (Dev. 가 닫힐 때까지 유효) */
static LTrS *trFind(const char *id, const char *key) {
    char ck[400];
    snprintf(ck, sizeof ck, "%s\x1f%s\x1f%s", id, LANGC, key);
    for (int i = 0; i < NLTRS; i++)
        if (!strcmp(LTRS[i].k, ck)) return &LTRS[i];
    int t = -1;
    for (int i = 0; i < NLTR; i++)
        if (!strcmp(LTR[i].id, id) && !strcmp(LTR[i].lang[0], LANGC)) t = i;
    if (t < 0 && NLTR < 32) {
        t = NLTR++;
        LTr *r = &LTR[t];
        memset(r, 0, sizeof *r);
        snprintf(r->id, sizeof r->id, "%s", id);
        const char *L3[3] = {LANGC, "en", "ko"};
        for (int j = 0; j < 3; j++) {
            snprintf(r->lang[j], sizeof r->lang[j], "%s", L3[j]);
            char p[4600];
            snprintf(p, sizeof p, "%s/%s/lang/%s.json", PLD, id, L3[j]);
            r->js[j] = slurp(p, NULL);
        }
    }
    char out[4096] = "";
    if (t >= 0)
        for (int j = 0; j < 3 && !out[0]; j++)
            if (LTR[t].js[j]) jbpStr(LTR[t].js[j], key, out, sizeof out);
    LTRS = xrealloc(LTRS, sizeof(LTrS) * (size_t)(NLTRS + 1));
    LTRS[NLTRS].k = strdup(ck);
    LTRS[NLTRS].v = strdup(out[0] ? out : key);
    LTRS[NLTRS].w = NULL;
    return &LTRS[NLTRS++];
}

static const char *uTrL(const char *id, const char *key) {
    if (!key) return "";
    if (!id) return key;
    return trFind(id, key)->v;
}

typedef struct {
    char *key, *label;
    int val;
} LPOpt;

static LPOpt LPO[32];
static int NLPO;

typedef struct {
    char *k;
    int v;
} SetOpt;

static SetOpt SOPT[64];
static int NSOPT; /* dev-settings 의 popt.<키>= (읽어 둔 것) */

static int uOptionL(const char *key, const char *label, int def) {
    if (!key || NLPO >= 32) return def;
    LPOpt *o = &LPO[NLPO];
    o->key = strdup(key);
    o->label = strdup(label ? label : key);
    o->val = def;
    for (int i = 0; i < NSOPT; i++)
        if (!strcmp(SOPT[i].k, o->key)) o->val = SOPT[i].v;
    NLPO++;
    return o->val;
}

static int uOptGetL(const char *k) {
    int v = 0;
    for (int i = 0; k && i < NLPO; i++)
        if (!strcmp(LPO[i].key, k)) v = LPO[i].val;
    return v;
}

typedef struct {
    char *label;
    JdhCmdFn fn;
    void *ud;
} LPSet;

static LPSet LPS[16];
static int NLPS;

static int uSettingL(const char *label, JdhCmdFn fn, void *ud) {
    if (!fn || NLPS >= 16) return 0;
    LPS[NLPS] = (LPSet){strdup(label ? label : ""), fn, ud};
    return ++NLPS;
}

static char *RENV[16][2];
static int NRENV;

static void uRunEnvL(const char *n, const char *value) {
    if (!n || strncmp(n, "JDH_RUN_", 8)) return;
    for (int i = 0; i < NRENV; i++)
        if (!strcmp(RENV[i][0], n)) {
            free(RENV[i][1]);
            RENV[i][1] = value && *value ? strdup(value) : NULL;
            return;
        }
    if (NRENV < 16 && value && *value) {
        RENV[NRENV][0] = strdup(n);
        RENV[NRENV][1] = strdup(value);
        NRENV++;
    }
}

static int plRunEmbed(void) {
    for (int i = 0; i < NRENV; i++)
        if (RENV[i][1] && !strcmp(RENV[i][0], "JDH_RUN_EMBED")) return 1;
    return 0;
}

/* fork 한 자식에서 */
static void plRunEnvApply(void) {
    for (int i = 0; i < NRENV; i++)
        if (RENV[i][1]) setenv(RENV[i][0], RENV[i][1], 1);
}

static int phRunL(void) {
    runStart(0);
    return RUNPID != 0;
}

static void phStopL(void) { runStop(); }

static int phRunningL(void) { return RUNPID != 0; }

static void *uPluginL(const char *id) {
    int k = id ? plFindL(id) : -1;
    return k >= 0 ? LPG[k].mod : NULL;
}

static void *uSymL(void *mod, const char *name) { return mod && name ? dlsym(mod, name) : NULL; }

/* 예전 (wchar_t) 칸 — 리눅스에서도 같은 헤더로 빌드한 API II 플러그인을 위해 (wchar_t = UTF-32) · UTF-8 로 바꿔 위
 * 칸을 부름 */
#define W2U_(w, body) \
    do { \
        char *u_ = w2u(w); \
        body; \
        free(u_); \
    } while (0)

static void phLogL(const wchar_t *t) { W2U_(t, uLogL(u_)); }

static void phStatusL(const wchar_t *t) { W2U_(t, uStatusL(u_)); }

static int phCommandL(const wchar_t *menu, const wchar_t *keys, JdhCmdFn fn, void *ud) {
    char *m = w2u(menu), *k = w2u(keys);
    int r = uCommandL(m, k, fn, ud);
    free(m);
    free(k);
    return r;
}

static wchar_t *phTextL(void) {
    char *t = uTextL();
    if (!t) return NULL;
    wchar_t *w = u2w(t);
    free(t);
    return w;
}

static void phSetTextL(const wchar_t *w) { W2U_(w, uSetTextL(u_)); }

/* 글자 번호 (wchar_t 한 칸 = 한 글자) */
static void phSelL(int *a, int *b) {
    size_t s = hasSel() ? selA() : CUR, e = hasSel() ? selB() : CUR;
    if (a) *a = (int)posCh(s);
    if (b) *b = (int)posCh(e);
}

static void phSelectL(int a, int b) {
    if (CURD < 0 || CVDOC) return;
    selSet(chPos((size_t)(a < 0 ? 0 : a)), chPos((size_t)(b < 0 ? 0 : b)));
}

static void phReplaceL(const wchar_t *w) { W2U_(w, uReplaceL(u_)); }

static wchar_t *WFILE, *WPROJ, *WLANG;

static const wchar_t *phFileL(void) {
    free(WFILE);
    WFILE = u2w(uFileL());
    return WFILE;
}

static const wchar_t *phProjectL(void) {
    free(WPROJ);
    WPROJ = u2w(uProjectL());
    return WPROJ;
}

static int phOpenL(const wchar_t *w) {
    char *u = w2u(w);
    int r = uOpenL(u);
    free(u);
    return r;
}

static void phCompleteL(const wchar_t *lib, const wchar_t *label, const wchar_t *detail, const wchar_t *ins,
                        const wchar_t *doc) {
    char *a = w2u(lib), *b = w2u(label), *c = w2u(detail), *d = w2u(ins), *e = w2u(doc);
    uCompleteL(a, b, c, d, e);
    free(a);
    free(b);
    free(c);
    free(d);
    free(e);
}

static void phDocL(const wchar_t *title, const wchar_t *text) {
    char *a = w2u(title), *b = w2u(text);
    uDocL(a, b);
    free(a);
    free(b);
}

static int phThemeL(const JdhTheme *t) {
    if (!t || !t->name) return 0;
    char *n = w2u(t->name);
    int r = uThemeL(n, t->light, t->ui, t->syn);
    free(n);
    return r;
}

static int phButtonL(const wchar_t *icon, const wchar_t *tip, JdhCmdFn fn, void *ud) {
    char *a = w2u(icon), *b = w2u(tip);
    int r = uButtonL(a, b, fn, ud);
    free(a);
    free(b);
    return r;
}

static const wchar_t *phLangL(void) {
    free(WLANG);
    WLANG = u2w(LANGC);
    return WLANG;
}

static const wchar_t *phTrL(const wchar_t *idw, const wchar_t *keyw) {
    if (!idw || !keyw) return keyw ? keyw : L"";
    char *id = w2u(idw), *key = w2u(keyw);
    LTrS *s = trFind(id, key);
    free(id);
    free(key);
    if (!s->w) s->w = u2w(s->v);
    return s->w;
}

static int phOptionL(const wchar_t *key, const wchar_t *label, int def) {
    char *a = w2u(key), *b = label ? w2u(label) : NULL;
    int r = uOptionL(a, b, def);
    free(a);
    free(b);
    return r;
}

static int phOptGetL(const wchar_t *key) {
    char *k = w2u(key);
    int v = uOptGetL(k);
    free(k);
    return v;
}

static int phSettingL(const wchar_t *label, JdhCmdFn fn, void *ud) {
    char *a = w2u(label);
    int r = uSettingL(a, fn, ud);
    free(a);
    return r;
}

static void phRunEnvL(const wchar_t *name, const wchar_t *value) {
    char *a = w2u(name), *b = value ? w2u(value) : NULL;
    uRunEnvL(a, b);
    free(a);
    free(b);
}

/* 리눅스: dlopen 핸들 → dlsym */
static HMODULE phPluginL(const wchar_t *idw) {
    char *id = w2u(idw);
    void *m = uPluginL(id);
    free(id);
    return m;
}

/* ---------- 어디서나 그리기 (cv*) ---------- */
struct JdhCanvas {
    int x, y, w, h;
};

enum { CV_PANEL, CV_SIDE, CV_TAB };

/* nat = cvNative 의 X 창 (게임 창을 끼울 곳) */
typedef struct {
    int kind, lw, lh, hover;
    char *title, icon[16];
    JdhDrawFn draw;
    JdhInputFn input;
    void *ud;
    Window nat;
    int nx, ny, nw, nh, nmapped;
} CvWin;

/* LEFTSEL = 왼쪽에 보이는 도구 창 (-1 = 프로젝트) · SIDESEL = 펼친 사이드바 · KFOCUS = 키를 받는 cv */
static CvWin CVW[32];
static int NCVW, SIDESEL = -1, KFOCUS, CVBUSY, CVPEND, CVHOVER;
#define RSTW_ US(40)
#define SIDEW_ US(320)
#define RSTW (PHIDE[JDH_PANE_RIGHT] ? 0 : RSTW_)

static int sideX0(void) { return SIDEMAXL == 2 ? STW : SIDEMAXL == 1 ? EX : W - RSTW - SIDEW_; }

static int sideH(void) { return (SIDEMAXL == 1 && LOGV ? RT_ : H - SBH) - TBH; }

static int plRightW(void) {
    if (PHIDE[JDH_PANE_RIGHT]) return 0;
    int any = 0;
    for (int i = 0; i < NCVW; i++) any |= CVW[i].kind == CV_SIDE;
    return any ? RSTW + (SIDESEL >= 0 ? SIDEW_ : 0) : 0;
}

static int cvAdd(int kind, const char *title, const char *icon, JdhDrawFn draw, JdhInputFn input, void *ud) {
    if (!draw || NCVW >= 32) return 0;
    CvWin *c = &CVW[NCVW];
    memset(c, 0, sizeof *c);
    c->kind = kind;
    c->title = strdup(title ? title : "");
    c->draw = draw;
    c->input = input;
    c->ud = ud;
    snprintf(c->icon, sizeof c->icon, "%s", icon && *icon ? icon : "◆");
    NCVW++;
    if (kind != CV_TAB) paintAll();
    return NCVW;
}

static int phCvPanel(const char *t, const char *i, JdhDrawFn d, JdhInputFn in, void *ud) {
    return cvAdd(CV_PANEL, t, i, d, in, ud);
}

static int phCvSide(const char *t, const char *i, JdhDrawFn d, JdhInputFn in, void *ud) {
    return cvAdd(CV_SIDE, t, i, d, in, ud);
}

static int phCvTab(const char *t, JdhDrawFn d, JdhInputFn in, void *ud) { return cvAdd(CV_TAB, t, NULL, d, in, ud); }

static void cvTabOpen(int id, int show) {
    for (int i = 0; i < NDOC; i++)
        if ((i == CURD ? CVDOC : DOCS[i].cv) == id) {
            if (show && i != CURD) {
                docOut();
                docIn(i);
            }
            paintAll();
            title();
            return;
        }
    int was = CURD;
    docOut();
    DOCS = xrealloc(DOCS, sizeof(Doc) * (NDOC + 1));
    memset(&DOCS[NDOC], 0, sizeof(Doc));
    Doc *d = &DOCS[NDOC];
    d->path = strdup(CVW[id - 1].title);
    d->ro = 1;
    d->cv = id;
    d->sel = (size_t)-1;
    d->wantcol = -1;
    d->b.b = NULL;
    {
        Buf keep = B;
        memset(&B, 0, sizeof B);
        bloadMem("", 0);
        d->b = B;
        B = keep;
    }
    NDOC++;
    if (show || was < 0) {
        CURD = -1;
        docIn(NDOC - 1);
    } else {
        CURD = -1;
        docIn(was);
    }
    paintAll();
    title();
}
