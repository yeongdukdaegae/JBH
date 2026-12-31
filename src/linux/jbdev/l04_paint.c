/* l04_paint.c — 로그 · 탐색기 · 탭 · 상태 줄 그리기
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static const char *baseName(const char *p) {
    const char *s = p ? strrchr(p, '/') : NULL;
    return s ? s + 1 : p ? p : "";
}

static const char *relPath(const char *p) {
    size_t n = PROJDIR ? strlen(PROJDIR) : 0;
    return p && n && !strncmp(p, PROJDIR, n) && p[n] == '/' ? p + n + 1 : baseName(p);
}

/* 이름 (run call) 이 없는 최상위 run 줄 끝에 자동 id 를 흐리게 — 실행기 rt_run_id 와 같은 값 (Windows Dev. 와 같음) */
static int NRIDL, RIDL[512];
static char RIDT[512][24];
static unsigned RIDV = ~0u;
static const char *RIDP;

static const char *runIdAt(int l) {
    if (!PATH || !PROJDIR) return NULL;
    size_t pl = strlen(PATH);
    if (pl < 3 || strcmp(PATH + pl - 3, ".jb")) return NULL;
    if (RIDV != VER || RIDP != PATH) {
        RIDV = VER;
        RIDP = PATH;
        NRIDL = 0;
        const char *rel = relPath(PATH);
        int k = 0;
        for (int ln = 0; ln < B.nl && NRIDL < 512; ln++) {
            size_t s = B.ls[ln], e = lineEnd(ln);
            char t[256];
            size_t n = e - s < sizeof t - 1 ? e - s : sizeof t - 1;
            for (size_t i = 0; i < n; i++) t[i] = bat(s + i);
            t[n] = 0;
            if (n < 3 || strncmp(t, "run", 3) || isId((unsigned char)t[3])) continue;
            int named = 0;
            for (char *z = t + 3; *z && *z != '{'; z++)
                if (!strncmp(z, "call", 4) && !isId((unsigned char)z[-1]) && !isId((unsigned char)z[4])) {
                    named = 1;
                    break;
                }
            if (!named) {
                unsigned long long h = 0xcbf29ce484222325ULL;
                for (const unsigned char *c = (const unsigned char *)rel; *c; c++) {
                    h ^= *c == '\\' ? '/' : *c;
                    h *= 0x100000001b3ULL;
                }
                char ks[24];
                snprintf(ks, sizeof ks, "#%d", k);
                for (const unsigned char *c = (const unsigned char *)ks; *c; c++) {
                    h ^= *c;
                    h *= 0x100000001b3ULL;
                }
                RIDL[NRIDL] = ln;
                snprintf(RIDT[NRIDL], 24, "%04llx-%04llx-%04llx-%04llx", (h >> 48) & 0xffff, (h >> 32) & 0xffff,
                         (h >> 16) & 0xffff, h & 0xffff);
                NRIDL++;
            }
            k++;
        }
    }
    for (int i = 0; i < NRIDL; i++)
        if (RIDL[i] == l) return RIDT[i];
    return NULL;
}

/* ================= 디버그 로그 ================= */
typedef struct {
    char t[9];
    char *s;
    uint32_t col;
} LogLn;

static LogLn *LOGL;
static int NLOG, LOGCAP, LOGTOP = -1; /* LOGTOP = -1: 늘 끝을 봄 */
static void paintLog(void);

static void logAdd(const char *s, int n) {
    if (n < 0) n = (int)strlen(s);
    if (NLOG == 5000) {
        free(LOGL[0].s);
        memmove(LOGL, LOGL + 1, sizeof(LogLn) * (NLOG - 1));
        NLOG--;
    } /* 5000 줄까지 */
    if (NLOG == LOGCAP) {
        LOGCAP = LOGCAP ? LOGCAP * 2 : 256;
        LOGL = xrealloc(LOGL, sizeof(LogLn) * LOGCAP);
    }
    LogLn *l = &LOGL[NLOG++];
    time_t tt = time(NULL);
    struct tm tm;
    localtime_r(&tt, &tm);
    strftime(l->t, sizeof l->t, "%H:%M:%S", &tm);
    l->s = xmalloc((size_t)n + 1);
    memcpy(l->s, s, (size_t)n);
    l->s[n] = 0;
    l->col = !strncmp(l->s, "✖", 3)                                                                         ? SY.red
             : !strncmp(l->s, "⚠", 3)                                                                       ? SY.orange
             : l->s[0] == '[' || !strncmp(l->s, "▶", 3) || !strncmp(l->s, "■", 3) || !strncmp(l->s, "✔", 3) ? SY.mint
                                                                                                            : SY.code;
    if (win && LOGV) paintLog();
}

static void logf_(const char *fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    logAdd(b, n < (int)sizeof b ? n : (int)sizeof b - 1);
}

/* ================= 프로젝트 트리 ================= */
typedef struct {
    char *name, *path;
    int depth, dir, open, doc;
} TNode; /* doc = 내장 설명서 (읽기 전용) */

static TNode *TN;
static int NTN, TNCAP, TREETOP, TREESEL = -1;

static int tnCmp(const void *a, const void *b) {
    const TNode *x = a, *y = b;
    if (x->dir != y->dir) return y->dir - x->dir;
    return strcmp(x->name, y->name);
}

static void treeScan(const char *dir, int depth) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    int start = NTN;
    TNode *tmp = NULL;
    int nt = 0, ct = 0;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "build") || !strcmp(e->d_name, "node_modules") ||
            !strcmp(e->d_name, "__pycache__"))
            continue;
        char *p = xmalloc(strlen(dir) + strlen(e->d_name) + 2);
        sprintf(p, "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(p, &st)) {
            free(p);
            continue;
        }
        if (nt == ct) {
            ct = ct ? ct * 2 : 32;
            tmp = xrealloc(tmp, sizeof(TNode) * ct);
        }
        tmp[nt++] = (TNode){strdup(e->d_name), p, depth, S_ISDIR(st.st_mode), depth == 0, 0};
    }
    closedir(d);
    (void)start;
    qsort(tmp, (size_t)nt, sizeof(TNode), tnCmp);
    for (int i = 0; i < nt; i++) {
        if (NTN == TNCAP) {
            TNCAP = TNCAP ? TNCAP * 2 : 128;
            TN = xrealloc(TN, sizeof(TNode) * TNCAP);
        }
        TN[NTN++] = tmp[i];
        if (tmp[i].dir && depth < 12) treeScan(tmp[i].path, depth + 1);
    }
    free(tmp);
}

static int treeVisible(int *idx, int max) { /* 닫힌 폴더 안은 건너뜀 */
    int n = 0, hide = 1 << 30;
    for (int i = 0; i < NTN; i++) {
        if (TN[i].depth > hide) continue;
        hide = 1 << 30;
        if (n < max) idx[n] = i;
        n++;
        if (TN[i].dir && !TN[i].open) hide = TN[i].depth;
    }
    return n;
}

#define TREE_RH US(26)

/* ================= 그리기: 도구 막대 · 도구 창 줄 · 프로젝트 · 탭 · 실행 창 · 상태 줄 ================= */
static int RUNTAB; /* 지금 도는 게임이 끼워진 플러그인 탭 (cv 번호) — 코드를 직접 저장하거나 그 탭을 닫으면 게임도 끔 */
static void runStop(void);
static int plRunEmbed(void);
static int RUNPID;
static int RUNFD = -1; /* 실행 중인 게임 */

static void iconFolder(int x, int y, uint32_t c) {
    frameRect(x, y + US(3), US(16), US(11), c);
    fill(x, y + US(1), US(7), US(2), c);
}

static void paintToolbar(void) {
    if (!TBH) return;
    if (!fb || !win) return;
    fill(0, 0, W, TBH, TH.panel);
    fill(0, TBH - US(1), W, US(1), TH.line);
    /* 「플러그인」 = 플러그인 명령이 있을 때 */
    static const char *MENUS[] = {"파일", "편집", "보기", "설정", "플러그인"};
    int x = US(6), by = US(5), bh = US(30), nmenu = plHasCmds() ? 5 : 4;
    for (int i = 0; i < nmenu; i++) {
        int mw = textW(FT_UI, MENUS[i]) + US(20);
        if (HOVER == HB_MENU && HOVERARG == i) roundRect(x, by, mw, bh, US(6), TH.panel2);
        drawText(FT_UI, x + US(10), by, bh, MENUS[i], TH.text);
        hit(x, by, mw, bh, HB_MENU, i);
        x += mw + US(2);
    }
    /* 프로젝트 배지: [P] 이름 ⌄ */
    {
        const char *pn = PROJNAME ? PROJNAME : "JawBreaker";
        int pw2 = US(20) + US(14) + textW(FT_BOLD, pn) + US(30);
        if (pw2 > US(320)) pw2 = US(320);
        int px = x + US(10);
        if (HOVER == HB_PROJ) roundRect(px, by, pw2, bh, US(6), TH.panel2);
        roundRect(px + US(6), by + US(5), US(20), US(20), US(4), TH.deep);
        char ini[8] = {0};
        size_t q = 0;
        u8next(pn, strlen(pn), &q);
        memcpy(ini, pn, q);
        for (char *c = ini; *c; c++)
            if (*c >= 'a' && *c <= 'z') *c -= 32;
        drawText(FT_BOLD, px + US(6) + (US(20) - textW(FT_BOLD, ini)) / 2, by + US(5), US(20), ini, TH.text);
        int ex2 = drawText(FT_BOLD, px + US(34), by, bh, pn, TH.text);
        line(ex2 + US(8), by + US(13), ex2 + US(12), by + US(17), US(1), TH.dim);
        line(ex2 + US(12), by + US(17), ex2 + US(16), by + US(13), US(1), TH.dim);
        hit(px, by, pw2, bh, HB_PROJ, 0);
    }
    /* 오른쪽부터: 설정 · ■ · ✓ · ▶ · 🐞 · 셸 열기 (Windows 와 같은 차례) */
    int bx = W - US(8) - (wlCsd() ? 3 * WLBTNW : 0);
    if (WL) {
        int b0 = bx;
        wlPaintButtons(&b0, by, bh);
    }
    const int ord[4] = {HB_SET, HB_STOP, HB_CHECK, HB_RUN};
    for (int i = 0; i < 4; i++) {
        bx -= US(32);
        int id = ord[i], cx = bx + US(16), cy = by + US(15);
        if (HOVER == id) roundRect(bx, by, US(32), bh, US(6), TH.panel2);
        uint32_t c = TH.text;
        if (id == HB_SET) { /* 톱니바퀴: 고리 + 이 8 개 */
            int gR = US(9);
            for (int yy = -gR; yy <= gR; yy++)
                for (int xx = -gR; xx <= gR; xx++) {
                    double r = __builtin_sqrt((double)(xx * xx + yy * yy)) * 100.0 / UIS,
                           an = __builtin_atan2((double)yy, (double)xx);
                    int tooth = __builtin_cos(an * 8) > 0.3 && r <= 8.2;
                    if ((r >= 3 && r <= 6.2) || (tooth && r > 5.5)) fill(cx + xx, cy + yy, US(1), US(1), c);
                }
        } else if (id == HB_STOP) fill(cx - US(5), cy - US(5), US(10), US(10), RUNPID ? SY.red : TH.dim);
        else if (id == HB_CHECK) {
            line(cx - US(6), cy, cx - US(2), cy + US(4), US(2), c);
            line(cx - US(2), cy + US(4), cx + US(6), cy - US(5), US(2), c);
        } else triRight(cx - US(4), cy - US(7), US(15), RUNPID ? TH.dim : c);
        hit(bx, by, US(32), bh, id, 0);
        bx -= i == 0 ? US(14) : US(2);
    }
    /* 🐞 디버그 (몸 + 더듬이 + 다리) */
    bx -= US(32);
    {
        int cx = bx + US(16), cy = by + US(15);
        if (HOVER == HB_DEBUG) roundRect(bx, by, US(32), bh, US(6), TH.panel2);
        roundRect(cx - US(5), cy - US(4), US(10), US(11), US(4), TH.text);
        fill(cx, cy - US(3), US(1), US(10), TH.panel);
        line(cx - US(3), cy - US(6), cx - US(5), cy - US(8), US(1), TH.text);
        line(cx + US(3), cy - US(6), cx + US(5), cy - US(8), US(1), TH.text);
        for (int k = 0; k < 3; k++) {
            fill(cx - US(8), cy - US(2) + k * US(3), US(3), US(1), TH.text);
            fill(cx + US(6), cy - US(2) + k * US(3), US(3), US(1), TH.text);
        }
        hit(bx, by, US(32), bh, HB_DEBUG, 0);
    }
    bx -= US(2);
    {
        const char *t = "셸 열기";
        int sw = textW(FT_BOLD, t) + US(22);
        bx -= US(6) + sw;
        roundRect(bx, by, sw, bh, US(6), TH.deep);
        roundRect(bx + US(1), by + US(1), sw - US(2), bh - US(2), US(5), HOVER == HB_SHELL ? TH.panel2 : TH.panel);
        drawText(FT_BOLD, bx + US(11), by, bh, t, TH.text);
        hit(bx, by, sw, bh, HB_SHELL, 0);
    }
    plButtonsPaint(&bx, by, bh); /* 플러그인 단추 (button) */
    damage(0, 0, W, TBH);
}

static void paintStrip(void) {
    if (!STW) return;
    if (!fb || !win) return;
    fill(0, TBH, STW, H - TBH - SBH, TH.panel);
    fill(STW - US(1), TBH, US(1), H - TBH - SBH, TH.line);
    int s = US(28), ix = (STW - s) / 2;
    {
        int iy = TBH + US(6), on = EXPL && LEFTSEL < 0;
        if (on) roundRect(ix, iy, s, s, US(6), TH.accent2);
        iconFolder(ix + (s - US(16)) / 2, iy + (s - US(16)) / 2, on ? TH.text : TH.dim);
        hit(ix, iy, s, s, HB_STRIP_PROJ, 0);
    }
    cvStripIcons(); /* 플러그인 도구 창 (cvPanel) */
    {
        int iy = H - SBH - US(6) - s;
        if (LOGV) roundRect(ix, iy, s, s, US(6), TH.accent2);
        triRight(ix + US(10), iy + US(7), US(15), LOGV ? TH.text : TH.dim);
        hit(ix, iy, s, s, HB_STRIP_LOG, 0);
    }
    damage(0, TBH, STW, H - TBH - SBH);
}

static int jsonLike(const char *p) {
    const char *x = strrchr(p, '.');
    return x && (!strcmp(x, ".json") || !strcmp(x, ".jsonc") || !strcmp(x, ".json5") || !strcmp(x, ".yml") ||
                 !strcmp(x, ".yaml"));
}

static void paintTree(void) {
    if (!fb || !win || SIDEMAXL == 2) return;
    if (!PW_) return;
    if (LEFTSEL >= 0) {
        cvPaintPanel();
        return;
    } /* 플러그인 도구 창 */
    int x0 = STW, y0 = TBH, w = PW_, h = RT_ - TBH;
    fill(x0, y0, w, h, TH.panel);
    fill(x0 + w - US(1), y0, US(1), h, TH.line);
    drawText(FT_BOLD, x0 + US(12), y0, US(36), "프로젝트", TH.text);
    {
        int bx = x0 + w - US(6); /* 오른쪽부터: ⋯ · 휴지통 · 연필 · 폴더 · + (Windows 와 같은 차례 · 선으로 그림) */
        for (int i = 0; i < 5; i++) {
            bx -= US(28);
            int cx = bx + US(14), cy = y0 + US(18);
            uint32_t c = TH.dim;
            if (i == 0)
                for (int k = -1; k <= 1; k++) fill(cx + k * US(5) - US(1), cy, US(2), US(2), c);
            else if (i == 1) {
                fill(cx - US(6), cy - US(5), US(12), US(1), c);
                fill(cx - US(2), cy - US(7), US(4), US(1), c);
                frameRect(cx - US(4), cy - US(4), US(9), US(11), c);
                fill(cx - US(1), cy - US(2), US(1), US(7), c);
                fill(cx + US(2), cy - US(2), US(1), US(7), c);
            } else if (i == 2) {
                line(cx - US(5), cy + US(5), cx + US(4), cy - US(4), US(2), c);
                fill(cx - US(6), cy + US(5), US(3), US(2), c);
            } else if (i == 3) iconFolder(cx - US(8), cy - US(8), c);
            else {
                fill(cx - US(6), cy, US(13), US(1), c);
                fill(cx, cy - US(6), US(1), US(13), c);
            }
            static const int HB_[5] = {HB_TMORE, HB_TDEL, HB_TREN, HB_TDIR, HB_TFILE};
            hit(bx, y0 + US(4), US(28), US(28), HB_[i], 0);
            bx -= i == 0 || i == 2 ? US(6) : US(2);
        }
    }
    int ty = y0 + US(36), th = h - US(36);
    clip(x0, ty, w - US(1), th);
    static int vis[65536];
    int nv = treeVisible(vis, 65536);
    if (nv > 65536) nv = 65536;
    int maxTop = nv - th / TREE_RH;
    if (maxTop < 0) maxTop = 0;
    if (TREETOP > maxTop) TREETOP = maxTop;
    if (TREETOP < 0) TREETOP = 0;
    for (int r = 0; TREETOP + r < nv && r * TREE_RH < th; r++) {
        TNode *t = &TN[vis[TREETOP + r]];
        int y = ty + r * TREE_RH, ind = x0 + US(12) + t->depth * US(18);
        int sel = (!t->dir && t->path && PATH && !strcmp(t->path, PATH)) || vis[TREETOP + r] == TREESEL;
        if (sel) fill(x0, y, w - US(1), TREE_RH, TH.accent2);
        else if (HOVER == HB_TREE && HOVERARG == vis[TREETOP + r]) fill(x0, y, w - US(1), TREE_RH, TH.panel2);
        if (t->depth > 0) {
            int lx = ind - US(10);
            uint32_t lnc = mix(TH.dim, TH.text, 60);
            fill(lx, y, US(1), TREE_RH / 2, lnc);
            fill(lx, y + TREE_RH / 2, US(8), US(1), lnc);
            /* 아래에 같은 단계의 형제가 더 있으면 그 단계의 세로줄을 줄 끝까지 이음 (윗단계들도) */
            for (int k = TREETOP + r + 1, low = t->depth + 1; k < nv && low > 1; k++) {
                int d = TN[vis[k]].depth;
                if (d >= low) continue;
                low = d;
                if (d < 1) break;
                int ax = lx - (t->depth - d) * US(18);
                if (d == t->depth) fill(ax, y + TREE_RH / 2, US(1), TREE_RH - TREE_RH / 2, lnc);
                else fill(ax, y, US(1), TREE_RH, lnc);
            }
        }
        if (t->dir) {
            if (t->open) {
                line(ind - US(1), y + US(11), ind + US(3), y + US(15), US(1), TH.dim);
                line(ind + US(3), y + US(15), ind + US(7), y + US(11), US(1), TH.dim);
            } else {
                line(ind + US(1), y + US(9), ind + US(5), y + US(13), US(1), TH.dim);
                line(ind + US(5), y + US(13), ind + US(1), y + US(17), US(1), TH.dim);
            }
            iconFolder(ind + US(12), y + (TREE_RH - US(18)) / 2, TH.dim);
            {
                int mk = tmarkOf(t->path, 1);
                drawText(FT_UI, ind + US(34) + US(4) - US(4), y, TREE_RH, t->name, mk >= 0 ? TMK[mk].col : TH.text);
            }
        } else {
            int mk = tmarkOf(t->path, 0);
            drawText(FT_UI, ind + US(8), y, TREE_RH, t->doc ? "?" : jsonLike(t->path) ? "{}" : "<>", TH.dim);
            drawText(FT_UI, ind + US(8) + textW(FT_UI, "<>") + US(8), y, TREE_RH, t->name,
                     mk >= 0 ? TMK[mk].col : TH.text);
            if (mk >= 0 && TMK[mk].badge[0])
                drawText(FT_UI, x0 + w - US(14) - textW(FT_UI, TMK[mk].badge), y, TREE_RH, TMK[mk].badge, TMK[mk].col);
        }
        hit(x0, y, w - US(1), TREE_RH, HB_TREE, vis[TREETOP + r]);
    }
    noclip();
    damage(x0, y0, w, h);
}

static uint32_t extCol(const char *p, char *letter) { /* Windows 의 파일 형식 색 */
    const char *x = strrchr(p, '.');
    *letter = x && x[1] ? (char)(x[1] >= 'a' && x[1] <= 'z' ? x[1] - 32 : x[1]) : 'F';
    if (x && !strcmp(x, ".jb")) return RGB(207, 142, 109);
    if (x && !strcmp(x, ".jbl")) return RGB(84, 138, 247);
    if (x && !strcmp(x, ".jbs")) return RGB(230, 180, 80);
    if (x && !strcmp(x, ".jbx")) return RGB(181, 132, 224);
    if (jsonLike(p)) return RGB(214, 92, 212);
    if (x &&
        (!strcmp(x, ".png") || !strcmp(x, ".jpg") || !strcmp(x, ".wav") || !strcmp(x, ".ogg") || !strcmp(x, ".mp3")))
        return RGB(95, 184, 101);
    return TH.dim;
}

static int TABX0; /* 탭이 넘치면 왼쪽으로 밈 */

static void paintTabs(void) {
    if (!TABH) return;
    if (!fb || !win || SIDEMAXL) return;
    int x0 = EX, y0 = TBH, w = W - EX - plRightW();
    fill(x0, y0, w, TABH, TH.panel);
    fill(x0, y0 + TABH - US(1), w, US(1), TH.line);
    clip(x0, y0, w, TABH);
    int x = x0 - TABX0;
    for (int i = 0; i < NDOC; i++) {
        const char *p = i == CURD ? PATH : DOCS[i].path;
        int mod = i == CURD ? MODIFIED : DOCS[i].mod;
        const char *nm = baseName(p);
        int ib = US(16), tw = US(12) + ib + US(8) + textW(FT_UI, nm) + (mod ? US(12) : 0) + US(8) + US(16) + US(10);
        if (i == CURD) {
            fill(x, y0, tw, TABH - US(1), TH.bg);
            fill(x, y0 + TABH - US(3), tw, US(2), TH.accent);
        } else if (HOVER == HB_TAB && HOVERARG == i) fill(x, y0, tw, TABH - US(1), TH.panel2);
        char L;
        uint32_t c = extCol(p, &L);
        roundRect(x + US(12), y0 + (TABH - ib) / 2, ib, ib, US(3), c);
        const char *ls = jsonLike(p) ? "{}" : (const char[2]){L, 0};
        drawText(FT_BOLD, x + US(12) + (ib - textW(FT_BOLD, ls)) / 2, y0 + (TABH - ib) / 2, ib, ls, RGB(30, 31, 34));
        int tx = drawText(FT_UI, x + US(20) + ib, y0, TABH, nm, i == CURD ? TH.text : TH.dim);
        if (mod) {
            roundRect(tx + US(4), y0 + TABH / 2 - US(3), US(6), US(6), US(3), TH.dim);
            tx += US(12);
        }
        int cx = tx + US(8) + US(8), cy = y0 + TABH / 2;
        uint32_t xc = HOVER == HB_TABX && HOVERARG == i ? TH.text : TH.dim;
        line(cx - US(4), cy - US(4), cx + US(4), cy + US(4), US(1), xc);
        line(cx - US(4), cy + US(4), cx + US(4), cy - US(4), US(1), xc);
        hit(x, y0, tw, TABH, HB_TAB, i);
        hit(cx - US(8), cy - US(8), US(16), US(16), HB_TABX, i);
        x += tw;
    }
    noclip();
    damage(x0, y0, w, TABH);
}

static void paintLog(void) {
    if (!fb || !win || SIDEMAXL == 2) return;
    if (!LOGV) return;
    int x0 = STW, y0 = RT_, w = W - STW - plRightW(), lh = logH();
    fill(x0, y0, w, PHEAD, TH.panel);
    fill(x0, y0, w, US(1), TH.line);
    drawText(FT_BOLD, x0 + US(12), y0, PHEAD, "디버그 로그", TH.text);
    /* — 숨기기 · ⌫ 지우기 */
    {
        int bx = x0 + w - US(12) - US(24);
        line(bx + US(6), y0 + US(16), bx + US(18), y0 + US(16), US(1), TH.dim);
        hit(bx, y0 + US(4), US(24), US(24), HB_LOGHIDE, 0);
        bx -= US(30);
        line(bx + US(4), y0 + US(16), bx + US(8), y0 + US(11), US(1), TH.dim);
        line(bx + US(4), y0 + US(16), bx + US(8), y0 + US(21), US(1), TH.dim);
        fill(bx + US(8), y0 + US(11), US(12), US(1), TH.dim);
        fill(bx + US(8), y0 + US(21), US(12), US(1), TH.dim);
        fill(bx + US(20), y0 + US(11), US(1), US(11), TH.dim);
        line(bx + US(11), y0 + US(14), bx + US(16), y0 + US(19), US(1), TH.dim);
        line(bx + US(11), y0 + US(19), bx + US(16), y0 + US(14), US(1), TH.dim);
        hit(bx, y0 + US(4), US(24), US(24), HB_LOGCLR, 0);
    }
    if (DBGPAUSE) { /* 멈췄을 때 실행 창 머리: ▶ 계속 · ⤼ 다음 줄 · ↘ 들어가기 · ↗ 나가기 */
        static const char *L_[4] = {"▶ 계속", "⤼ 다음 줄", "↘ 들어가기", "↗ 나가기"};
        static const int ID_[4] = {HB_DCONT, HB_DOVER, HB_DINTO, HB_DOUT};
        int bx = x0 + US(12) + textW(FT_BOLD, "디버그 로그") + US(20);
        for (int k = 0; k < 4; k++) {
            int bw = textW(FT_UI, L_[k]) + US(18);
            roundRect(bx, y0 + US(4), bw, US(24), US(5), HOVER == ID_[k] ? TH.accent2 : TH.panel2);
            drawText(FT_UI, bx + US(9), y0 + US(4), US(24), L_[k], TH.text);
            hit(bx, y0 + US(4), bw, US(24), ID_[k], 0);
            bx += bw + US(6);
        }
    }
    int by = y0 + PHEAD;
    fill(x0, by, w, lh, TH.bg);
    clip(x0, by, w, lh);
    const int rh = US(18);
    int nr = lh / rh, top = LOGTOP < 0 ? NLOG - nr : LOGTOP;
    if (top < 0) top = 0;
    int tw = textW(FT_LOG, "00:00:00") + US(18);
    for (int r = 0; r < nr && top + r < NLOG; r++) {
        LogLn *l = &LOGL[top + r];
        int y = by + US(2) + r * rh;
        drawText(FT_LOG, x0 + US(12), y, rh, l->t, SY.ts);
        drawText(FT_LOG, x0 + US(12) + tw, y, rh, l->s, l->col);
    }
    noclip();
    damage(x0, y0, w, PHEAD + lh);
}

static void drawStatus(void) {
    if (!fb || !win || !SBH) return;
    int y = H - SBH;
    fill(0, y, W, SBH, TH.panel);
    fill(0, y, W, US(1), TH.line);
    char s[600];
    snprintf(s, sizeof s, "%s  ›  %s", PROJNAME ? PROJNAME : "", PATH ? relPath(PATH) : "새 파일");
    int ex = drawText(FT_UI, US(14), y, SBH, s, TH.dim);
    if (STATUSMSG[0]) drawText(FT_UI, ex + US(24), y, SBH, STATUSMSG, TH.text);
    else if (LINTLN > 0 && LINTVER == VER) {
        char m[600];
        snprintf(m, sizeof m, "✖ %d줄: %s", LINTLN, LINTMSG);
        drawText(FT_UI, ex + US(24), y, SBH, m, SY.red);
    } else if (errAt()) {
        char m[600];
        snprintf(m, sizeof m, "✖ %d줄: %s", ERRL, ERRM);
        drawText(FT_UI, ex + US(24), y, SBH, m, SY.red);
    }
    if (CVDOC) {
        damage(0, y, W, SBH);
        return;
    } /* 플러그인 탭: 줄 · 열 없음 */
    char r[128];
    snprintf(r, sizeof r, "줄 %d, 열 %d", lineOf(CUR) + 1, colOf(CUR) + 1);
    int x = W - US(14) - textW(FT_UI, "LF");
    drawText(FT_UI, x, y, SBH, "LF", TH.dim);
    x -= US(22) + textW(FT_UI, "UTF-8");
    drawText(FT_UI, x, y, SBH, "UTF-8", TH.dim);
    x -= US(22) + textW(FT_UI, r);
    drawText(FT_UI, x, y, SBH, r, TH.dim);
    /* 플러그인 칸 (Git 브랜치 등) */
    if (PLSLOT[0]) {
        x -= US(22) + textW(FT_UI, PLSLOT);
        drawText(FT_UI, x, y, SBH, PLSLOT, TH.text);
    }
    damage(0, y, W, SBH);
}

static void acPaint(void);
static void menuPaint(void);
static void inPaint(void);

static void overlays(void) {
    acPaint();
    menuPaint();
    inPaint();
}

static void paintWelcome(void);

static void paintAll(void) {
    if (!fb) return;
    if (WELCOME) {
        paintWelcome();
        overlays();
        return;
    }
    NHIT = 0;
    layout();
    paintToolbar();
    paintStrip();
    paintTree();
    paintTabs();
    paintLog();
    redrawEditor();
    paintRight();
    natSync();
}

static void title(void) {
    if (!fb || !win) return;
    char t[700];
    if (WELCOME || !PROJDIR) snprintf(t, sizeof t, "JawBreaker Dev. — (프로젝트 없음)");
    else
        snprintf(t, sizeof t, "%sJawBreaker Dev. — %s · %s", MODIFIED ? "● " : "", PROJNAME ? PROJNAME : "",
                 PATH ? baseName(PATH) : "새 파일");
    if (WL) {
        wlTitle(t);
        return;
    }
    XChangeProperty(dpy, win, aNetName, aUtf8, 8, PropModeReplace, (unsigned char *)t, (int)strlen(t));
    XStoreName(dpy, win, t);
}

static void openDocRO(const char *path0, int ro);

static void openDoc(const char *path0) { openDocRO(path0, 0); }

static void openDocRO(const char *path0, int ro) {
    /* 늘 절대 경로 (트리 · 검사 · 탭이 같은 글자로 비교) */
    char *rp = realpath(path0, NULL);
    const char *path = rp ? rp : path0;
    for (int i = 0; i < NDOC; i++)
        if ((i == CURD ? PATH : DOCS[i].path) && !strcmp(i == CURD ? PATH : DOCS[i].path, path)) {
            if (i != CURD) {
                docOut();
                docIn(i);
            }
            paintAll();
            title();
            free(rp);
            return;
        }
    {
        size_t pl = strlen(path);
        int bad = pl > 4 && !strcmp(path + pl - 4, ".jbx") ? 0 : notText(path);
        if (bad) {
            logf_(bad == 2 ? "✖ 너무 큰 파일이라 여기서 열 수 없습니다 (32 MB 까지): %s"
                           : "✖ 글자 파일이 아니라 여기서 열 수 없습니다: %s",
                  baseName(path));
            paintAll();
            free(rp);
            return;
        }
    }
    docOut();
    DOCS = xrealloc(DOCS, sizeof(Doc) * (NDOC + 1));
    memset(&DOCS[NDOC], 0, sizeof(Doc));
    CURD = NDOC++;
    memset(&B, 0, sizeof B);
    PATH = strdup(path);
    {
        size_t pl = strlen(path);
        if (pl > 4 && !strcmp(path + pl - 4, ".jbx")) {
            size_t jn = 0;
            char *t = jbxDoc(path, &jn);
            if (t) {
                bloadMem(t, jn);
                free(t);
                ro = 1;
            } else {
                bloadMem("", 0);
                ro = 1;
                logf_("✖ .jbx 를 읽지 못했습니다: %s", baseName(path));
            }
        } else bload(PATH);
    }
    CUR = 0;
    SEL = (size_t)-1;
    TOP = 0;
    WANTCOL = -1;
    UN = NULL;
    NUN = UNPOS = UNCAP = UNGROUP = 0;
    RO = ro;
    LINTLN = 0;
    CVDOC = 0;
    docOut();
    paintAll();
    title();
    if (!ro) plFire(JDH_EV_OPEN, PATH);
    free(rp);
}
