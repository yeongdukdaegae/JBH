/* em_run.h — 실행 시작과 끝 · 단추
 * emulator.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ▶ · 🐞 를 누른 순간 (JDH_EV_RUN) — 이 실행에만 들어갈 JDH_RUN_* */
static void onRun(void) {
    if (!H->uRunEnv || !projRoot()) return;
    H->cvShow(TAB, 1);
    char v[64], p[PN], q[PN];
    natPlace(0, 0, 0, 0, 0);
    NATSHOWN = 0;
    if (NATH) {
        snprintf(v, sizeof v, "%llu", (unsigned long long)NATH);
        H->uRunEnv("JDH_RUN_EMBED", v);
    }
    if (CT) {
        CT->pause = 0;
        CT->replaying = 0;
        CT->frames = 0;
        CT->magic = 0;
        CT->speed = SPEED;
    }
    H->uRunEnv("JDH_RUN_CTRL", CTLF);
    refStr(v, sizeof v);
    H->uRunEnv("JDH_RUN_REF", v);
    rp(p, "session");
    mkdirs(p);
    rp(p, "session/rec.txt");
    H->uRunEnv("JDH_RUN_REC", p);
    /* PageJaw 페이지 좌표 → LayerCake */
    {
        snprintf(q, sizeof q, "%s/build/jdh", proj());
        mkdirs(q);
        size_t L = strlen(q);
        snprintf(q + L, sizeof q - L, "/pcd.txt");
        rmFile(q);
        H->uRunEnv("JDH_RUN_PCD", q);
    }
    /* 게임 화면 우클릭 = 오버레이 (시범적 기능) */
    H->uRunEnv("JDH_RUN_EDIT", EXPON ? "1" : NULL);
    H->uRunEnv("JDH_RUN_PLAYPAUSE", NULL);
    MLSEEN = -1;
    if (SEEKGO) { /* 시점 슬라이더: 처음부터 그 시각까지 빨리 감고 멈춤 */
        SEEKGO = 0;
        rp(q, "session/seek.txt");
        H->uRunEnv("JDH_RUN_PLAY", q);
        snprintf(v, sizeof v, "%d", SEEKMS > 0 ? SEEKMS : 1);
        H->uRunEnv("JDH_RUN_PLAYTO", v);
        H->uRunEnv("JDH_RUN_PLAYPAUSE", "1");
        rp(q, "session/seekwork");
        H->uRunEnv("JDH_RUN_DATA", q);
        H->uRunEnv("JDH_RUN_SNAP", NULL);
        seedEnv();
        snprintf(WHEN, sizeof WHEN, T("TS_GOING"), SEEKMS / 1000.0);
    } else if (LOADPT) { /* 지점 불러오기 */
        double at = 0;
        ptInfo(LOADPT, &at, NULL, 0);
        ptPath(q, LOADPT, "inputs.txt");
        H->uRunEnv("JDH_RUN_PLAY", q);
        snprintf(v, sizeof v, "%.1f", at);
        H->uRunEnv("JDH_RUN_PLAYTO", at > 0 ? v : NULL);
        ptPath(q, LOADPT, "work");
        H->uRunEnv("JDH_RUN_DATA", q);
        H->uRunEnv("JDH_RUN_SNAP", NULL);
        seedEnv();
        snprintf(WHEN, sizeof WHEN, T("PT_REPLAY_N"), LOADPT);
        TLON = 0;
        TMAXMS = (int)at;
        NMT = 0;
        LOADPT = 0;
    } else { /* 새 실행 = 새 기록 (처음 파일 상태 · 난수 씨를 함께 남김 — 지점 저장에 씀) */
        writeA(p, "", 0);
        H->uRunEnv("JDH_RUN_PLAY", NULL);
        H->uRunEnv("JDH_RUN_PLAYTO", NULL);
        H->uRunEnv("JDH_RUN_DATA", NULL);
        rp(q, "session/base");
        delTree(q);
        H->uRunEnv("JDH_RUN_SNAP", q);
        char sb[32];
        int n = snprintf(sb, sizeof sb, "%llu", rnd64());
        rp(q, "session/seed.txt");
        writeA(q, sb, (size_t)n);
        H->uRunEnv("JDH_RUN_SEED", sb);
        snprintf(WHEN, sizeof WHEN, "%s", T("RUNNING_DOTS"));
        TLON = 0;
        TMAXMS = 0;
        NMT = 0;
    }
    tmKill(TM_RESHOT);
    RUNNING = 1;
    MSGT[0] = 0;
    redraw();
    if (OBJP) H->cvRedraw(OBJP);
}

static void edOff(void);
static int NOID;
static unsigned OHASH;
static void objClear(void);

static void onRunEnd(void) {
    RUNNING = 0;
    NATSHOWN = 0;
    natPlace(0, 0, 0, 0, 0);
    WHEN[0] = 0;
    if (!PENDSEEK && !SEEKGO) {
        objClear();
    }
    if (EDIT) {
        EDIT = 0;
        edOff();
    }
    FREEC = 0;
    redraw();
    if (OBJP) H->cvRedraw(OBJP);
}

/* ---- 그리기 도움 (누를 곳 표 · 단추 · 글) ---- */
typedef struct {
    int x, y, w, h, id;
} Hit;

typedef struct {
    Hit h[160];
    int n, hov, down;
} HitTab;

static HitTab HTAB, HOBJ;

static void hitAdd(HitTab *t, int x, int y, int w, int h, int id) {
    if (t->n < 160) t->h[t->n++] = (Hit){x, y, w, h, id};
}

static int hitAt(const HitTab *t, int x, int y) {
    for (int i = t->n - 1; i >= 0; i--) {
        const Hit *h = &t->h[i];
        if (x >= h->x && y >= h->y && x < h->x + h->w && y < h->y + h->h) return h->id;
    }
    return 0;
}

static const Hit *hitOf(const HitTab *t, int id) {
    for (int i = 0; i < t->n; i++)
        if (t->h[i].id == id) return &t->h[i];
    return NULL;
}

static JdhColor C(int k) { return H->color(k); }

static int LH = 18;

/* 한 줄 · 세로 가운데 · 넘치면 잘림 */
static void textIn(JdhCanvas *cv, int x, int y, int w, int h, const char *s, JdhColor col, int font, int center) {
    int tw = H->cvTextW(cv, s, font), lh = H->cvLineH(cv, font), tx = center && tw < w ? x + (w - tw) / 2 : x;
    H->cvClip(cv, x, y, w, h);
    H->cvText(cv, tx, y + (h - lh) / 2, s, col, font);
    H->cvClip(cv, 0, 0, -1, -1);
}

/* 여러 줄 (\n · 넘치면 낱말 · 글자에서 줄바꿈) → 끝 y */
static int wrapText(JdhCanvas *cv, int x, int y, int w, int maxy, const char *s, JdhColor col, int font) {
    int lh = H->cvLineH(cv, font);
    char line[1024];
    while (*s && y + lh <= maxy) {
        const char *e = s;
        int n = 0, lastSp = -1;
        const char *spAt = NULL;
        while (*e && *e != '\n') {
            int cl = 1;
            unsigned char c = (unsigned char)*e;
            if (c >= 0xF0) cl = 4;
            else if (c >= 0xE0) cl = 3;
            else if (c >= 0xC0) cl = 2;
            if (n + cl >= (int)sizeof line - 1) break;
            memcpy(line + n, e, (size_t)cl);
            line[n + cl] = 0;
            if (n && H->cvTextW(cv, line, font) > w) break;
            if (*e == ' ') {
                lastSp = n;
                spAt = e;
            }
            n += cl;
            e += cl;
        }
        if (*e && *e != '\n' && lastSp > 0) {
            n = lastSp;
            e = spAt + 1;
        }
        while (n && (line[n - 1] == '\r')) n--;
        line[n] = 0;
        H->cvText(cv, x, y, line, col, font);
        y += lh;
        s = e;
        if (*s == '\n') s++;
    }
    return y;
}

static void btn(JdhCanvas *cv, HitTab *t, int x, int y, int w, int h, int id, const char *label, int enabled, int on) {
    JdhColor fill = on ? C(JDH_C_ACCENT2) : (t->hov == id && enabled ? C(JDH_C_PANEL2) : C(JDH_C_PANEL));
    H->cvRound(cv, x, y, w, h, S(4), fill, C(JDH_C_LINE));
    textIn(cv, x + S(6), y, w - S(12), h, label, enabled ? C(JDH_C_TEXT) : C(JDH_C_DIM), JDH_F_UI, 1);
    if (enabled) hitAdd(t, x, y, w, h, id);
}

static void check(JdhCanvas *cv, HitTab *t, int x, int y, int w, int h, int id, const char *label, int on) {
    int b = S(14), by = y + (h - b) / 2;
    H->cvRound(cv, x, by, b, b, S(3), on ? C(JDH_C_ACCENT) : C(JDH_C_DEEP), C(JDH_C_LINE));
    if (on) {
        int xy[6] = {x + b * 2 / 9, by + b / 2, x + b * 4 / 9, by + b * 3 / 4, x + b * 7 / 9, by + b / 4};
        H->cvLineT(cv, xy[0], xy[1], xy[2], xy[3], S(2), C(JDH_C_BG));
        H->cvLineT(cv, xy[2], xy[3], xy[4], xy[5], S(2), C(JDH_C_BG));
    }
    textIn(cv, x + b + S(6), y, w - b - S(6), h, label, C(JDH_C_TEXT), JDH_F_UI, 0);
    hitAdd(t, x, y, w, h, id);
}

/* 글 칸 (누르면 입력 상자) */
static void field(JdhCanvas *cv, HitTab *t, int x, int y, int w, int h, int id, const char *val, int enabled) {
    H->cvFill(cv, x, y, w, h, enabled ? C(JDH_C_DEEP) : C(JDH_C_PANEL));
    H->cvFrame(cv, x, y, w, h, t->hov == id && enabled ? C(JDH_C_ACCENT) : C(JDH_C_LINE));
    textIn(cv, x + S(4), y, w - S(8), h, val, enabled ? C(JDH_C_TEXT) : C(JDH_C_DIM), JDH_F_UI, 0);
    if (enabled) hitAdd(t, x, y, w, h, id);
}

typedef struct {
    int min, max, pos, on;
} Sl;

static void slider(JdhCanvas *cv, HitTab *t, int x, int y, int w, int h, int id, const Sl *s, const double *ticks,
                   int nt) {
    int cy = y + h / 2, x0 = x + S(6), x1 = x + w - S(6);
    H->cvFill(cv, x0, cy - S(2), x1 - x0, S(4), C(JDH_C_DEEP));
    H->cvFrame(cv, x0, cy - S(2), x1 - x0, S(4), C(JDH_C_LINE));
    int rg = s->max - s->min;
    for (int i = 0; i < nt && rg > 0; i++) {
        int tx = x0 + (int)((ticks[i] - s->min) * (x1 - x0) / rg);
        if (tx >= x0 && tx <= x1) H->cvLine(cv, tx, cy + S(5), tx, cy + S(9), C(JDH_C_DIM));
    }
    int px = rg > 0 ? x0 + (int)((long long)(s->pos - s->min) * (x1 - x0) / rg) : x0, r = S(6);
    H->cvEllipse(cv, px - r, cy - r, r * 2, r * 2,
                 s->on ? (t->hov == id || t->down == id ? C(JDH_C_ACCENT) : C(JDH_C_TEXT)) : C(JDH_C_DIM), JDH_NOCOLOR);
    if (s->on) hitAdd(t, x, y, w, h, id);
}

static int slPos(const Hit *h, const Sl *s, int mx) {
    int x0 = h->x + S(6), x1 = h->x + h->w - S(6);
    if (x1 <= x0) return s->min;
    double f = (double)(mx - x0) / (x1 - x0);
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    return s->min + (int)lround(f * (s->max - s->min));
}

/* ---- 매크로 (「매크로」 탭 · 파일 = 프로젝트/emulator/macros/N.txt (예전 = 설정 폴더) · 편집은 Dev. 편집기) ---- */
#define NMAC 5
static int MSEL = 0, MRECING = -1, MRUNNING = -1, MIDLE;
static double MREC0;
static char MERR[400];
static char *MTEXT;
static int MSCR;

static void mredraw(void) { redraw(); }

static void macPath(char *o, int k) { pp(o, "macros/%d.txt", k + 1); }

static char *macLoad(int k) {
    if (!ROOT[0]) return NULL;
    char p[PN];
    macPath(p, k);
    return readA(p, NULL);
}

static void macName(int k, char *o, int on) {
    char *s = macLoad(k);
    snprintf(o, on, T("MAC_EMPTY_N"), k + 1);
    if (s && *s) {
        char *a = s;
        while (*a == ' ' || *a == '\t' || *a == '\r' || *a == '\n') a++;
        char nm[200] = "";
        if ((a[0] == '/' && a[1] == '/') || a[0] == '#') {
            a += a[0] == '#' ? 1 : 2;
            while (*a == ' ') a++;
            int i = 0;
            while (a[i] && a[i] != '\n' && a[i] != '\r' && i < 60) {
                nm[i] = a[i];
                i++;
            }
            nm[i] = 0;
        }
        snprintf(o, on, "%d.  %s", k + 1, nm[0] ? nm : "매크로");
    }
    free(s);
}
