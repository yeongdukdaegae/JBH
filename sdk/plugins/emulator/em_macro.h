/* em_macro.h — 매크로
 * emulator.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

typedef struct {
    char *o;
    size_t n, cap;
    double t;
    int err;
    char msg[200];
} Mc;

static void mcEmit(Mc *c, double t, int down, const char *key) {
    char b[200];
    int n = snprintf(b, sizeof b, "%.0f %c %s\n", t, down ? 'd' : 'u', key);
    if (c->n + n >= 8190) {
        c->err = 1;
        snprintf(c->msg, sizeof c->msg, "매크로가 너무 깁니다 (8 KB · repeat 를 줄이십시오)");
        return;
    }
    memcpy(c->o + c->n, b, n);
    c->n += n;
    c->o[c->n] = 0;
}

static int argNums(const char *a, double *v, int max) {
    int n = 0;
    while (*a && n < max) {
        while (*a == ' ' || *a == ',' || *a == '\t') a++;
        if (!*a || *a == ')') break;
        char *e;
        v[n] = strtod(a, &e);
        if (e == a) return -1;
        n++;
        a = e;
    }
    return n;
}

static int argStr(const char *a, char *o, int on) {
    while (*a == ' ') a++;
    char q = *a;
    if (q != '"' && q != '\'') return 0;
    a++;
    int i = 0;
    while (*a && *a != q && i < on - 1) o[i++] = *a++;
    o[i] = 0;
    return *a == q;
}

/* 한 줄 실행 (repeat 는 compile 이 처리) · 돌려줌 0 = 됨 */
static int mcLine(Mc *c, const char *ln, int lno) {
    char nm[32];
    int i = 0;
    const char *a = ln;
    while (*a == ' ' || *a == '\t') a++;
    if (!strncmp(a, "mac.", 4)) a += 4;
    while ((isalnum((unsigned char)a[i]) || a[i] == '_') && i < 31) {
        nm[i] = a[i];
        i++;
    }
    nm[i] = 0;
    const char *p = a + i;
    while (*p == ' ') p++;
    if (!nm[0] || *p != '(') goto bad;
    p++;
    char s[120];
    double v[4];
    int k;
    if (!strcmp(nm, "wait") || !strcmp(nm, "sleep")) {
        if (argNums(p, v, 1) != 1 || v[0] < 0) goto badarg;
        c->t += v[0];
        return 0;
    }
    if (!strcmp(nm, "key") || !strcmp(nm, "press") || !strcmp(nm, "tap")) {
        if (!argStr(p, s, sizeof s)) goto badarg;
        mcEmit(c, c->t, 1, s);
        mcEmit(c, c->t + 50, 0, s);
        c->t += 50;
        return 0;
    }
    if (!strcmp(nm, "keyDown") || !strcmp(nm, "key_down")) {
        if (!argStr(p, s, sizeof s)) goto badarg;
        mcEmit(c, c->t, 1, s);
        return 0;
    }
    if (!strcmp(nm, "keyUp") || !strcmp(nm, "key_up")) {
        if (!argStr(p, s, sizeof s)) goto badarg;
        mcEmit(c, c->t, 0, s);
        return 0;
    }
    if (!strcmp(nm, "text") || !strcmp(nm, "type")) {
        if (!argStr(p, s, sizeof s)) goto badarg;
        char k2[140];
        snprintf(k2, sizeof k2, "text@%s", s);
        mcEmit(c, c->t, 1, k2);
        return 0;
    }
    if (!strcmp(nm, "wheel") || !strcmp(nm, "scroll")) {
        if (argNums(p, v, 1) != 1) goto badarg;
        snprintf(s, sizeof s, "wheel@%g", v[0]);
        mcEmit(c, c->t, 1, s);
        return 0;
    }
    k = argNums(p, v, 2);
    if (!strcmp(nm, "move") || !strcmp(nm, "mouseMove") || !strcmp(nm, "mouse_move")) {
        if (k != 2) goto badarg;
        snprintf(s, sizeof s, "move@%g;%g", v[0], v[1]);
        mcEmit(c, c->t, 1, s);
        return 0;
    }
    if (!strcmp(nm, "click")) {
        if (k != 2) goto badarg;
        snprintf(s, sizeof s, "move@%g;%g", v[0], v[1]);
        mcEmit(c, c->t, 1, s);
        snprintf(s, sizeof s, "click@%g;%g", v[0], v[1]);
        mcEmit(c, c->t, 1, s);
        mcEmit(c, c->t + 50, 0, s);
        c->t += 50;
        return 0;
    }
    if (!strcmp(nm, "rightClick") || !strcmp(nm, "right_click")) {
        if (k != 2) goto badarg;
        snprintf(s, sizeof s, "move@%g;%g", v[0], v[1]);
        mcEmit(c, c->t, 1, s);
        snprintf(s, sizeof s, "rclick@%g;%g", v[0], v[1]);
        mcEmit(c, c->t, 1, s);
        mcEmit(c, c->t + 50, 0, s);
        c->t += 50;
        return 0;
    }
    if (!strcmp(nm, "rightDown") || !strcmp(nm, "right_down") || !strcmp(nm, "rightUp") || !strcmp(nm, "right_up")) {
        if (k != 2) goto badarg;
        snprintf(s, sizeof s, "rclick@%g;%g", v[0], v[1]);
        mcEmit(c, c->t, nm[strlen(nm) - 1] == 'n', s);
        return 0;
    }
    if (!strcmp(nm, "mouseDown") || !strcmp(nm, "mouse_down")) {
        if (k != 2) goto badarg;
        snprintf(s, sizeof s, "click@%g;%g", v[0], v[1]);
        mcEmit(c, c->t, 1, s);
        return 0;
    }
    if (!strcmp(nm, "mouseUp") || !strcmp(nm, "mouse_up")) {
        if (k != 2) goto badarg;
        snprintf(s, sizeof s, "click@%g;%g", v[0], v[1]);
        mcEmit(c, c->t, 0, s);
        return 0;
    }
bad:
    snprintf(
        c->msg, sizeof c->msg,
        "%d번째 줄: 입력 명령만 쓸 수 있습니다 (key · keyDown · keyUp · click · mouseDown · mouseUp · move · wheel · text · wait · repeat)",
        lno);
    c->err = 1;
    return 1;
badarg:
    snprintf(c->msg, sizeof c->msg, "%d번째 줄: %s 의 인자가 잘못되었습니다", lno, nm);
    c->err = 1;
    return 1;
}

/* 줄들 (JB: repeat(n) { … } · 파이썬: for _ in range(n): + 들여쓰기 · repeat(n): 도) — 주석 // · # · 끝의 ; 는 무시 */
typedef struct {
    char t[240];
    int ind, lno;
} McL;

/* L[i..] 중 들여쓰기 ind 이상 / } 전까지 · 돌려줌 = 다음 줄 */
static int mcBlock(Mc *c, McL *L, int n, int i, int ind, int depth) {
    while (i < n && !c->err) {
        char *t = L[i].t;
        if (!strcmp(t, "}")) return i; /* JB 블록 끝 */
        if (L[i].ind < ind) return i; /* 파이썬 블록 끝 */
        int cnt = -1;
        char *b = NULL;
        if (!strncmp(t, "repeat", 6) || !strncmp(t, "loop", 4)) {
            b = strchr(t, '(');
            if (b) cnt = atoi(b + 1);
        } else if (!strncmp(t, "for ", 4) && strstr(t, "range(")) {
            b = strstr(t, "range(") + 6;
            cnt = atoi(b);
        }
        if (cnt >= 0) {
            if (depth > 6) {
                snprintf(c->msg, sizeof c->msg, "%d번째 줄: repeat 가 너무 깊습니다", L[i].lno);
                c->err = 1;
                return n;
            }
            size_t tl = strlen(t);
            int jb = tl && t[tl - 1] == '{', py = tl && t[tl - 1] == ':';
            if (!jb && !py) {
                snprintf(c->msg, sizeof c->msg, "%d번째 줄: repeat(n) { 또는 for _ in range(n): 로 쓰십시오", L[i].lno);
                c->err = 1;
                return n;
            }
            int body = i + 1, end = body;
            for (int r = 0; r < (cnt > 10000 ? 10000 : cnt) && !c->err; r++)
                end = mcBlock(c, L, n, body, jb ? 0 : L[i].ind + 1, depth + 1);
            if (cnt == 0) {
                end = body;
                while (end < n && (jb ? strcmp(L[end].t, "}") != 0 : L[end].ind > L[i].ind)) end++;
            }
            if (jb) {
                if (end >= n || strcmp(L[end].t, "}")) {
                    snprintf(c->msg, sizeof c->msg, "%d번째 줄의 { 를 닫는 } 가 없습니다", L[i].lno);
                    c->err = 1;
                    return n;
                }
                end++;
            }
            i = end;
            continue;
        }
        mcLine(c, t, L[i].lno);
        i++;
    }
    return i;
}

static char *macCompile(const char *src, char *err, int en) {
    static McL *L;
    if (!L && !(L = malloc(600 * sizeof *L))) {
        snprintf(err, en, "out of memory");
        return NULL;
    }
    int n = 0, lno = 0;
    for (const char *p = src; p && *p && n < 600;) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        lno++;
        char t[240];
        if (len > 239) len = 239;
        memcpy(t, p, len);
        t[len] = 0;
        int ind = 0;
        char *a = t;
        while (*a == ' ' || *a == '\t') {
            ind += *a == '\t' ? 4 : 1;
            a++;
        }
        int inq = 0;
        for (char *q = a; *q; q++) {
            if (*q == '"' || *q == '\'') inq = !inq;
            if (!inq && ((*q == '/' && q[1] == '/') || *q == '#')) {
                *q = 0;
                break;
            }
        }
        size_t L2 = strlen(a);
        while (L2 && (a[L2 - 1] == ' ' || a[L2 - 1] == '\r' || a[L2 - 1] == '\t' || a[L2 - 1] == ';')) a[--L2] = 0;
        if (*a) {
            if (!strcmp(a, "{") && n) {
                strcat(L[n - 1].t, " {");
            } else {
                snprintf(L[n].t, sizeof L[n].t, "%s", a);
                L[n].ind = ind;
                L[n].lno = lno;
                n++;
            }
        }
        p = e ? e + 1 : NULL;
    }
    Mc c;
    memset(&c, 0, sizeof c);
    c.o = malloc(8192);
    c.o[0] = 0;
    int i = mcBlock(&c, L, n, 0, 0, 0);
    if (!c.err && i < n) {
        snprintf(c.msg, sizeof c.msg, "%d번째 줄: 짝이 없는 } 입니다", L[i].lno);
        c.err = 1;
    }
    if (c.err) {
        snprintf(err, en, "%s", c.msg);
        free(c.o);
        return NULL;
    }
    return c.o;
}

/* 녹화: 기록 파일에서 [MREC0, 지금] 의 줄을 JB 줄 코드로 */
static char *recToCode(double t0, double t1, int k) {
    char p[PN];
    rp(p, "session/rec.txt");
    char *s = readA(p, NULL);
    if (!s) return NULL;
    size_t cap = 65536, n = 0;
    char *o = malloc(cap);
    n += (size_t)snprintf(o, cap, "// 녹화 %d (게임 %.1f초 ~ %.1f초)\n", k + 1, t0 / 1000, t1 / 1000);
    double last = t0;
    char lastMove[64] = "";
    for (char *ln = s; ln && *ln;) {
        char *e = strchr(ln, '\n');
        if (e) *e = 0;
        double t = atof(ln);
        char *a = strchr(ln, ' ');
        char *key = a ? strchr(a + 1, ' ') : NULL;
        if (a && key && t >= t0 && t <= t1 && n < cap - 300) {
            int down = a[1] != 'u' && a[1] != 'U';
            key++;
            char line[220] = "";
            if (!strncmp(key, "move@", 5)) {
                double x = 0, y = 0;
                sscanf(key + 5, "%lf;%lf", &x, &y);
                char mv[64];
                snprintf(mv, sizeof mv, "%.0f;%.0f", x, y);
                if (!strcmp(mv, lastMove) || t - last < 30) goto next;
                snprintf(lastMove, sizeof lastMove, "%s", mv);
                snprintf(line, sizeof line, "move(%.0f, %.0f);", x, y);
            } else if (!strncmp(key, "click@", 6)) {
                double x = 0, y = 0;
                sscanf(key + 6, "%lf;%lf", &x, &y);
                snprintf(line, sizeof line, "%s(%.0f, %.0f);", down ? "mouseDown" : "mouseUp", x, y);
            } else if (!strncmp(key, "rclick@", 7)) {
                double x = 0, y = 0;
                sscanf(key + 7, "%lf;%lf", &x, &y);
                snprintf(line, sizeof line, "%s(%.0f, %.0f);", down ? "rightDown" : "rightUp", x, y);
            } else if (!strncmp(key, "wheel@", 6)) snprintf(line, sizeof line, "wheel(%s);", key + 6);
            else if (!strncmp(key, "text@", 5)) snprintf(line, sizeof line, "text(\"%s\");", key + 5);
            else snprintf(line, sizeof line, "%s(\"%s\");", down ? "keyDown" : "keyUp", key);
            if (t - last >= 1) n += (size_t)snprintf(o + n, cap - n, "wait(%.0f);\n", t - last);
            last = t;
            n += (size_t)snprintf(o + n, cap - n, "%s\n", line);
        }
    next:
        ln = e ? e + 1 : NULL;
    }
    free(s);
    return o;
}

static char *recToCode(double t0, double t1, int k);
static char *macCompile(const char *src, char *err, int en);

static void macShow(int k) {
    MSEL = k;
    free(MTEXT);
    MTEXT = macLoad(k);
    MSCR = 0;
    MERR[0] = 0;
    mredraw();
}

static int macCheck(void) {
    if (!MTEXT || !*MTEXT) {
        snprintf(MERR, sizeof MERR, "%s", T("MAC_EMPTY"));
        return 0;
    }
    char err[240];
    char *c = macCompile(MTEXT, err, sizeof err);
    if (!c) {
        snprintf(MERR, sizeof MERR, "%s", err);
        return 0;
    }
    free(c);
    snprintf(MERR, sizeof MERR, "%s", T("MAC_OK"));
    return 1;
}

static void macOpen(void) { /* 편집기 탭으로 (없으면 틀을 씀) — Ctrl+S 로 저장하면 이 탭에 반영 (JDH_EV_SAVE) */
    if (!projRoot()) {
        H->uStatus(T("OPEN_PROJECT"));
        return;
    }
    char p[PN];
    pp(p, "macros");
    mkdirs(p);
    macPath(p, MSEL);
    if (!exists(p)) {
        const char *t = T("MAC_TPL");
        size_t L = strlen(t);
        char *o = malloc(L + 2), *d = o;
        for (const char *q = t; *q; q++)
            if (*q != '\r') *d++ = *q;
        *d++ = '\n';
        *d = 0;
        writeA(p, o, (size_t)(d - o));
        free(o);
        macShow(MSEL);
    }
    if (H->uOpen) H->uOpen(p);
}

static void macRun(int k) {
    if (MRUNNING == k && live()) {
        CT->macroStop++;
        MRUNNING = -1;
        H->uStatus(T("MAC_STOPPED"));
        mredraw();
        return;
    }
    if (!live()) {
        snprintf(MERR, sizeof MERR, "%s", T("MAC_NEEDRUN"));
        mredraw();
        return;
    }
    char *s = macLoad(k);
    if (!s) {
        snprintf(MERR, sizeof MERR, "%s", T("MAC_EMPTY"));
        mredraw();
        return;
    }
    char err[240];
    char *c = macCompile(s, err, sizeof err);
    free(s);
    if (!c) {
        snprintf(MERR, sizeof MERR, "%s", err);
        mredraw();
        return;
    }
    size_t L = strlen(c);
    if (L > sizeof CT->macro - 1) L = sizeof CT->macro - 1;
    memcpy(CT->macro, c, L);
    CT->macro[L] = 0;
    free(c);
    __sync_synchronize();
    CT->macroSeq++;
    MRUNNING = k;
    MIDLE = 0;
    stf(T("MAC_RUN_N"), k + 1);
    if (NMT < 64) MTICK[NMT++] = CT->vt; /* 시점 슬라이더에 매크로 시작 눈금 */
    mredraw();
}

static void macRec(int k) {
    if (MRECING == k) { /* 녹화 끝 */
        double t1 = live() ? CT->vt : MREC0;
        MRECING = -1;
        char *code = recToCode(MREC0, t1, k);
        if (code) {
            char p[PN];
            pp(p, "macros");
            mkdirs(p);
            macPath(p, k);
            writeA(p, code, strlen(code));
            free(code);
        }
        macShow(k);
        snprintf(MERR, sizeof MERR, "%s", T("REC_SAVED"));
        mredraw();
        return;
    }
    if (!live()) {
        snprintf(MERR, sizeof MERR, "%s", T("REC_NEEDRUN"));
        mredraw();
        return;
    }
    MRECING = k;
    MREC0 = CT->vt;
    macShow(k);
    snprintf(MERR, sizeof MERR, "%s", T("RECORDING"));
    mredraw();
}

static void macIdle(void) { /* 매크로가 끝났으면 「중지」 → 「실행」 */
    int run = live() && CT->macroRun;
    if (MRUNNING >= 0 && !run && live()) {
        if (++MIDLE > 3) {
            MRUNNING = -1;
            MIDLE = 0;
            mredraw();
        }
    } else MIDLE = 0;
}

/* 왼쪽 칸 (실행 창 옆 · 「매크로」 단추로 켜고 끔): 줄마다 ▸ 펼치기 · 이름 (고르기) · ▶ 실행 / ■ 중지 · ● 녹화 — 명령
 * 줄과 명령어 도움말은 펼칠 때만 */
#define MW 240
/* MWV = 매크로 칸 너비 (경계 끌기) · MSPX = 끌기 시작 x 와 너비 차 */
static int MACON, MEXP[NMAC], MHELP, MPS, MPSMAX, MWV = MW, MSPX;

enum {
    W_MX = 100,
    W_MN = 110,
    W_MR = 120,
    W_MC = 130,
    W_MO = 140,
    W_MK = 150,
    W_MH = 160,
    W_MPANE = 161,
    W_MSPL = 162
};

static int BT_Y0 = -1,
           BT_Y1; /* 매크로 칸: 이 세로 범위를 넘는 단추는 그리지 않음 (단추 그리기는 자르기를 따르지 않음) */
static void btnTab(JdhCanvas *cv, int x, int y, int w, int h, int id, const char *label, int enabled, int on);

static void drawMacSide(JdhCanvas *cv, int x0, int y0, int pw, int ph) {
    HitTab *t = &HTAB;
    int n0 = t->n, bot = y0 + ph;
    H->cvFill(cv, x0, y0, pw, ph, C(JDH_C_PANEL));
    H->cvFrame(cv, x0, y0, pw, ph, C(JDH_C_LINE));
    hitAdd(t, x0, y0, pw, ph, W_MPANE);
    int x = x0 + S(8), cw = pw - S(16), y = y0 + S(8) - MPS, cl = H->cvLineH(cv, JDH_F_CODE);
    H->cvClip(cv, x0 + 1, y0 + 1, pw - 2, ph - 2);
    BT_Y0 = y0 + 1;
    BT_Y1 = bot - 1;
    H->cvText(cv, x, y + S(4), T("MAC_SIDE"), C(JDH_C_TEXT), JDH_F_BOLD);
    y += S(28);
    if (!projRoot()) {
        y = wrapText(cv, x, y, cw, bot, T("OPEN_PROJECT"), C(JDH_C_DIM), JDH_F_UI);
    } else
        for (int i = 0; i < NMAC; i++) {
            char nm[200];
            macName(i, nm, sizeof nm);
            int bw = S(34), nw = cw - S(26) - S(4) - 2 * (bw + S(4));
            btnTab(cv, x, y, S(26), S(28), W_MX + i, MEXP[i] ? "\xE2\x96\xBE" : "\xE2\x96\xB8", 1, MEXP[i]);
            btnTab(cv, x + S(30), y, nw, S(28), W_MN + i, nm, 1, i == MSEL);
            btnTab(cv, x + S(30) + nw + S(4), y, bw, S(28), W_MR + i, MRUNNING == i ? "\xE2\x96\xA0" : "\xE2\x96\xB6",
                   1, MRUNNING == i);
            btnTab(cv, x + S(30) + nw + S(8) + bw, y, bw, S(28), W_MC + i,
                   MRECING == i ? "\xE2\x96\xA0" : "\xE2\x97\x8F", 1, MRECING == i);
            y += S(32);
            if (MEXP[i]) { /* 펼침: 그 매크로의 명령 줄 (12 줄까지) + 편집기로 열기 · 검사 */
                char *src = macLoad(i);
                const char *q = src && *src ? src : T("MAC_EMPTY");
                int nl = 1;
                for (const char *e = q; *e; e++)
                    if (*e == '\n') nl++;
                if (nl > 12) nl = 12;
                int bh = nl * cl + S(8);
                H->cvFill(cv, x, y, cw, bh, C(JDH_C_DEEP));
                H->cvFrame(cv, x, y, cw, bh, C(JDH_C_LINE));
                int yy = y + S(4), top = y < y0 ? y0 : y, cb = y + bh > bot ? bot : y + bh;
                if (cb > top) H->cvClip(cv, x + 1, top, cw - 2, cb - top);
                for (int ln = 0; *q && ln < nl; ln++) {
                    const char *e = strchr(q, '\n');
                    size_t L = e ? (size_t)(e - q) : strlen(q);
                    char b[400];
                    if (L > 399) L = 399;
                    memcpy(b, q, L);
                    b[L] = 0;
                    if (L && b[L - 1] == '\r') b[L - 1] = 0;
                    H->cvText(cv, x + S(6), yy, b, src && *src ? C(JDH_C_CODE) : C(JDH_C_DIM), JDH_F_CODE);
                    yy += cl;
                    q = e ? e + 1 : q + L;
                }
                free(src);
                H->cvClip(cv, x0 + 1, y0 + 1, pw - 2, ph - 2);
                y += bh + S(4);
                btnTab(cv, x, y, cw * 3 / 5 - S(2), S(26), W_MO + i, T("MAC_OPEN"), 1, 0);
                btnTab(cv, x + cw * 3 / 5 + S(2), y, cw - cw * 3 / 5 - S(2), S(26), W_MK + i, T("MAC_CHECK"), 1, 0);
                y += S(32);
            }
        }
    if (MERR[0]) y = wrapText(cv, x, y + S(2), cw, y + S(2) + LH * 4, MERR, C(JDH_C_ACCENT), JDH_F_UI) + S(6);
    if (projRoot()) {
        char hb[120];
        snprintf(hb, sizeof hb, "%s  %s", MHELP ? "\xE2\x96\xBE" : "\xE2\x96\xB8", T("MAC_HELPT"));
        btnTab(cv, x, y, cw, S(26), W_MH, hb, 1, MHELP);
        y += S(32);
        if (MHELP) y = wrapText(cv, x, y, cw, y + LH * 60, T("MAC_HELP"), C(JDH_C_DIM), JDH_F_UI) + S(6);
    }
    H->cvClip(cv, 0, 0, -1, -1);
    BT_Y0 = -1;
    MPSMAX = y + MPS - bot + S(8);
    if (MPSMAX < 0) MPSMAX = 0;
    if (MPS > MPSMAX) MPS = MPSMAX;
    /* 칸 밖으로 넘긴 단추는 누를 수 없게 */
    int k = n0 + 1;
    for (int m = n0 + 1; m < t->n; m++) {
        Hit *h = &t->h[m];
        if (h->y < y0 || h->y + h->h > bot) continue;
        t->h[k++] = *h;
    }
    t->n = k;
}

static int macAct(int k) { /* 왼쪽 칸 단추 → 1 = 처리함 */
    if (k == W_MPANE) return 1;
    if (k >= W_MX && k < W_MX + NMAC) {
        MEXP[k - W_MX] ^= 1;
        return 1;
    }
    if (k >= W_MN && k < W_MN + NMAC) {
        macShow(k - W_MN);
        return 1;
    }
    if (k >= W_MR && k < W_MR + NMAC) {
        macRun(k - W_MR);
        return 1;
    }
    if (k >= W_MC && k < W_MC + NMAC) {
        macRec(k - W_MC);
        return 1;
    }
    if (k >= W_MO && k < W_MO + NMAC) {
        macShow(k - W_MO);
        macOpen();
        return 1;
    }
    if (k >= W_MK && k < W_MK + NMAC) {
        macShow(k - W_MK);
        macCheck();
        return 1;
    }
    if (k == W_MH) {
        MHELP ^= 1;
        return 1;
    }
    return 0;
}
