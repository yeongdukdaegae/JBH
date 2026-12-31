/* p05_menu.c — 메뉴 · 입력 · 칸 그리기 · 플러그인 모두 켜기
 * jbdev_plug.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static int LASTMX = 200, LASTMY = 200; /* 마우스 자리 (uMenu 를 띄울 곳) */
static char *PMITEM[40];
static int NPMI;
static JdhPickFn PMFN;
static void *PMUD;
static int PMWAIT;

enum { C_PMENU0 = 650, C_PASK = 700 };

static void uMenuL(const char *items, JdhPickFn fn, void *ud) {
    if (!items || !fn) return;
    for (int i = 0; i < NPMI; i++) free(PMITEM[i]);
    NPMI = 0;
    char *all = strdup(items);
    for (char *ln = all, *nx; ln && NPMI < 40; ln = nx) {
        nx = strchr(ln, '\n');
        if (nx) *nx++ = 0;
        PMITEM[NPMI++] = strdup(ln);
    }
    free(all);
    PMFN = fn;
    PMUD = ud;
    PMWAIT = 1;
    menuOpen(7, LASTMX, LASTMY);
}

static void plMenuPopup(void) {
    int k = 0;
    for (int i = 0; i < NPMI; i++) {
        if (!strcmp(PMITEM[i], "-")) msep();
        else mi(PMITEM[i], "", C_PMENU0 + k++, 0, 0);
    }
}

static JdhAskFn ASKFN;
static void *ASKUD;
static int ASKWAIT;

static void uAskL(const char *title, const char *init, JdhAskFn fn, void *ud) {
    if (!fn) return;
    ASKFN = fn;
    ASKUD = ud;
    ASKWAIT = 1;
    inOpen(C_PASK, title ? title : "", init ? init : "");
}

static void plAskDone(const char *t) {
    if (!ASKWAIT) return;
    ASKWAIT = 0;
    ASKFN(t, ASKUD);
    if (CVPEND) {
        CVPEND = 0;
        paintAll();
    }
}

static void plPopupTick(void) { /* 메뉴 · 입력 상자를 고르지 않고 닫았으면 -1 · NULL */
    if (PMWAIT && MENUON != 7) {
        PMWAIT = 0;
        PMFN(-1, PMUD);
    }
    if (ASKWAIT && !INON) {
        ASKWAIT = 0;
        ASKFN(NULL, ASKUD);
    }
}

static char *uClipGetL(void) { /* X 클립보드를 기다려 받음 (0.5 초까지) */
    if (WL) {
        size_t n = 0;
        return wlClipRead(&n);
    }
    if (XGetSelectionOwner(dpy, aClip) == win) return CLIPTXT ? strndup(CLIPTXT, CLIPN) : NULL;
    Atom prop = XInternAtom(dpy, "JBDEV_PLCLIP", False);
    XConvertSelection(dpy, aClip, aUtf8, prop, win, CurrentTime);
    XFlush(dpy);
    double end = nowMs() + 500;
    XEvent ev;
    while (nowMs() < end) {
        if (XCheckTypedWindowEvent(dpy, win, SelectionNotify, &ev)) {
            if (ev.xselection.property == None) return NULL;
            Atom ty;
            int fmt;
            unsigned long n, left;
            unsigned char *d = NULL;
            char *r = NULL;
            if (XGetWindowProperty(dpy, win, prop, 0, 1 << 24, True, AnyPropertyType, &ty, &fmt, &n, &left, &d) ==
                    Success &&
                d) {
                r = strndup((char *)d, n);
                XFree(d);
            }
            return r;
        }
        usleep(5000);
    }
    return NULL;
}

static void uClipSetL(const char *t) {
    if (t) clipOwn(strdup(t), strlen(t));
}

/* zenity 가 있으면 파일 고르기 창 · 없으면 경로를 적는 칸 */
static void uPickFileL(int save, const char *title, const char *pat, JdhAskFn fn, void *ud) {
    if (!fn) return;
    if (system("command -v zenity >/dev/null 2>&1") == 0) {
        char cmd[2048], pp[512] = "";
        size_t k = 0;
        for (const char *q = pat ? pat : ""; *q && k < sizeof pp - 2; q++) {
            if (*q == '\'' || *q == '"' || *q == '$' || *q == '`') continue;
            pp[k++] = *q == ';' ? ' ' : *q;
        }
        pp[k] = 0;
        char tt[256];
        k = 0;
        for (const char *q = title ? title : ""; *q && k < sizeof tt - 1; q++)
            if (*q != '\'' && *q != '"' && *q != '$' && *q != '`') tt[k++] = *q;
        tt[k] = 0;
        snprintf(cmd, sizeof cmd, "zenity --file-selection %s --title='%s' %s%s%s 2>/dev/null",
                 save ? "--save --confirm-overwrite" : "", tt, pp[0] ? "--file-filter='" : "", pp, pp[0] ? "'" : "");
        FILE *p = popen(cmd, "r");
        char out[4096] = "";
        if (p) {
            if (!fgets(out, sizeof out, p)) out[0] = 0;
            pclose(p);
        }
        out[strcspn(out, "\n")] = 0;
        fn(out[0] ? out : NULL, ud);
        if (CVPEND) {
            CVPEND = 0;
            paintAll();
        }
        return;
    }
    uAskL(title ? title : (save ? "저장할 파일 경로" : "열 파일 경로"), PROJDIR ? PROJDIR : "", fn, ud);
}

static int cvSend(int idx, JdhInput *in) { /* 플러그인에 입력 · 1 = 다시 그림 */
    CvWin *c = &CVW[idx];
    if (!c->input) return 0;
    in->w = c->lw;
    in->h = c->lh;
    CVBUSY = 1;
    int r = c->input(in, c->ud);
    CVBUSY = 0;
    return r;
}

static void cvPaintOne(int idx, int x, int y, int w, int h) {
    CvWin *c = &CVW[idx];
    if (w <= 0 || h <= 0) return;
    if (c->lw != w || c->lh != h) {
        c->lw = w;
        c->lh = h;
        JdhInput in = {0};
        in.kind = JDH_IN_SIZE;
        cvSend(idx, &in);
    }
    struct JdhCanvas cv = {x, y, w, h};
    int ox = CLX0, oy = CLY0, ox1 = CLX1, oy1 = CLY1;
    clip(x, y, w, h);
    fill(x, y, w, h, TH.panel);
    CVBUSY = 1;
    c->draw(&cv, w, h, c->ud);
    CVBUSY = 0;
    CLX0 = ox;
    CLY0 = oy;
    CLX1 = ox1;
    CLY1 = oy1;
    damage(x, y, w, h);
}

/* 자리: 도구 창 = 프로젝트 창 자리 (머리 아래) · 사이드바 = 오른쪽 줄 왼쪽 · 탭 = 코드 칸 자리 */
static int cvRect(int idx, int *x, int *y, int *w, int *h) {
    CvWin *c = &CVW[idx];
    if (c->kind == CV_PANEL) {
        if (LEFTSEL != idx || !PW_) return 0;
        *x = STW;
        *y = TBH + US(36);
        *w = PW_ - 1;
        *h = RT_ - TBH - US(36);
        return 1;
    }
    if (c->kind == CV_SIDE) {
        if (SIDESEL != idx) return 0;
        *x = sideX0() + 1;
        *y = TBH + US(36);
        *w = W - RSTW - sideX0() - 1;
        *h = sideH() - US(36);
        return 1;
    }
    if (CVDOC != idx + 1) return 0;
    *x = EX;
    *y = EY;
    *w = EW;
    *h = EH;
    return 1;
}

static void cvRepaint(int idx) {
    int x, y, w, h;
    if (cvRect(idx, &x, &y, &w, &h)) {
        cvPaintOne(idx, x, y, w, h);
        overlays();
    }
}

static void cvPaintPanel(void) { /* paintTree 대신 (LEFTSEL 이 플러그인 도구 창일 때) */
    int x0 = STW, y0 = TBH, w = PW_, h = RT_ - TBH;
    CvWin *c = &CVW[LEFTSEL];
    fill(x0, y0, w, US(36), TH.panel);
    fill(x0 + w - US(1), y0, US(1), h, TH.line);
    drawText(FT_BOLD, x0 + US(12), y0, US(36), c->title, TH.text);
    cvPaintOne(LEFTSEL, x0, y0 + US(36), w - US(1), h - US(36));
    damage(x0, y0, w, US(36));
}

enum { HB_CVSTRIP = 200, HB_CVRSTRIP, HB_PLBTN, HB_CVSIDEX };

static int vecIconL(const char *ic, int x, int y, int box,
                    int on) { /* "@git" = 주황 마름모 + 가지 (Windows Dev. 의 vecIcon 과 같은 모양) */
    if (!ic || strcmp(ic, "@git")) return 0;
    int sz = box * 78 / 100, cx = x + box / 2, cy = y + box / 2, hs = sz / 2;
    uint32_t c = on ? 0xF05032 : mixT(TH.dim, 0xF05032, 150), wc = on ? 0xFFFFFF : TH.panel;
    for (int j = -hs; j <= hs; j++) {
        int r = hs - abs(j);
        fill(cx - r, cy + j, 2 * r + 1, 1, c);
    }
    int t = sz / 9 < 2 ? 2 : sz / 9, dr = sz / 11 < 2 ? 2 : sz / 11;
    int ax = cx - sz * 12 / 100, ay = cy - sz * 20 / 100, by = cy + sz * 22 / 100, kx = cx + sz * 17 / 100,
        ky = cy - sz * 2 / 100;
    line(ax, ay - sz * 14 / 100, ax, by, t, wc);
    line(ax, ay, kx, ky, t, wc);
    int px[3] = {ax, ax, kx}, py[3] = {ay, by, ky};
    for (int q = 0; q < 3; q++)
        for (int j = -dr; j <= dr; j++) {
            int r = (int)__builtin_sqrt((double)(dr * dr - j * j));
            fill(px[q] - r, py[q] + j, 2 * r + 1, 1, wc);
        }
    return 1;
}

static void cvStripIcons(void) { /* 왼쪽 도구 창 줄: 폴더 아이콘 아래에 플러그인 도구 창 */
    int ix = US(6), s = US(28), iy = TBH + US(6) + US(34);
    for (int i = 0; i < NCVW; i++)
        if (CVW[i].kind == CV_PANEL) {
            int sel = EXPL && LEFTSEL == i;
            if (sel) roundRect(ix, iy, s, s, US(6), TH.accent2);
            else if (HOVER == HB_CVSTRIP && HOVERARG == i) roundRect(ix, iy, s, s, US(6), TH.panel2);
            if (!vecIconL(CVW[i].icon, ix, iy, s, sel))
                drawText(FT_BOLD, ix + (s - textW(FT_BOLD, CVW[i].icon)) / 2, iy, s, CVW[i].icon,
                         sel ? TH.text : TH.dim);
            hit(ix, iy, s, s, HB_CVSTRIP, i);
            iy += US(34);
        }
}

static void paintRight(void) { /* 오른쪽 도구 창 줄 + 펼친 사이드바 */
    if (!fb || !win) return;
    int rw = plRightW();
    if (!rw) return;
    int sx = W - RSTW, y0 = TBH, h = H - TBH - SBH;
    fill(sx, y0, RSTW, h, TH.panel);
    fill(sx, y0, US(1), h, TH.line);
    int iy = TBH + US(6);
    for (int i = 0; i < NCVW; i++)
        if (CVW[i].kind == CV_SIDE) {
            int sel = SIDESEL == i;
            if (sel) roundRect(sx + US(6), iy, US(28), US(28), US(6), TH.accent2);
            else if (HOVER == HB_CVRSTRIP && HOVERARG == i) roundRect(sx + US(6), iy, US(28), US(28), US(6), TH.panel2);
            drawText(FT_BOLD, sx + US(6) + (US(28) - textW(FT_BOLD, CVW[i].icon)) / 2, iy, US(28), CVW[i].icon,
                     sel ? TH.text : TH.dim);
            hit(sx + US(6), iy, US(28), US(28), HB_CVRSTRIP, i);
            iy += US(34);
        }
    damage(sx, y0, RSTW, h);
    if (SIDESEL >= 0) {
        int x0 = sideX0(), sw = W - RSTW - x0, sh = sideH();
        (void)rw;
        fill(x0, y0, sw, US(36), TH.panel);
        fill(x0, y0, US(1), sh, TH.line);
        drawText(FT_BOLD, x0 + US(12), y0, US(36), CVW[SIDESEL].title, TH.text);
        /* — 접기 */
        int bx = x0 + sw - US(32);
        line(bx + US(6), y0 + US(18), bx + US(18), y0 + US(18), US(1), TH.dim);
        hit(bx, y0 + US(6), US(24), US(24), HB_CVSIDEX, SIDESEL);
        damage(x0, y0, sw, US(36));
        cvPaintOne(SIDESEL, x0 + US(1), y0 + US(36), sw - US(1), sh - US(36));
    }
}

static void plButtonsPaint(int *bx, int by, int bh) { /* 도구 막대 「셸 열기」 왼쪽 */
    for (int i = NLPB - 1; i >= 0; i--) {
        *bx -= US(34);
        if (HOVER == HB_PLBTN && HOVERARG == i) roundRect(*bx, by, US(32), bh, US(6), TH.panel2);
        drawText(FT_BOLD, *bx + (US(32) - textW(FT_BOLD, LPB[i].icon)) / 2, by, bh, LPB[i].icon, TH.text);
        hit(*bx, by, US(32), bh, HB_PLBTN, i);
    }
}

static int cvAt(int x, int y) { /* 그 자리의 cv (번호 · 없으면 -1) */
    for (int i = 0; i < NCVW; i++) {
        int cx, cy, cw, ch;
        if (cvRect(i, &cx, &cy, &cw, &ch) && x >= cx && y >= cy && x < cx + cw && y < cy + ch) return i;
    }
    return -1;
}

static int cvMods(unsigned st) {
    return ((st & ShiftMask) ? JDH_MOD_SHIFT : 0) | ((st & ControlMask) ? JDH_MOD_CTRL : 0) |
           ((st & Mod1Mask) ? JDH_MOD_ALT : 0);
}

static int cvMouse(int kind, int x, int y, int button, unsigned st) { /* 마우스가 cv 위면 플러그인에 · 먹었으면 1 */
    LASTMX = x;
    LASTMY = y;
    int i = cvAt(x, y);
    if (kind == JDH_IN_MOVE && CVHOVER && CVHOVER - 1 != i) {
        JdhInput lv = {0};
        lv.kind = JDH_IN_LEAVE;
        int o = CVHOVER - 1;
        CVHOVER = 0;
        if (cvSend(o, &lv)) cvRepaint(o);
    }
    if (i < 0) return 0;
    int cx, cy, cw, ch;
    cvRect(i, &cx, &cy, &cw, &ch);
    if (kind == JDH_IN_DOWN) KFOCUS = i + 1;
    if (kind == JDH_IN_MOVE) CVHOVER = i + 1;
    JdhInput in = {0};
    in.kind = kind;
    in.x = x - cx;
    in.y = y - cy;
    in.button = button;
    in.mods = cvMods(st);
    if (kind == JDH_IN_WHEEL) {
        in.wheel = button == 4 ? 1 : -1;
        in.button = 0;
    }
    if (cvSend(i, &in)) cvRepaint(i);
    if (CVPEND) {
        CVPEND = 0;
        paintAll();
    }
    return 1;
}

/* 키를 받는 cv 가 있으면 그쪽으로 (Ctrl 조합은 Dev. 가 먼저) */
static int cvKey(KeySym ks, unsigned st, const char *txt, int tn) {
    int idx = KFOCUS - 1;
    if (CVDOC && idx < 0) idx = CVDOC - 1;
    if (idx < 0 || idx >= NCVW) return 0;
    {
        int x, y, w, h;
        if (!cvRect(idx, &x, &y, &w, &h)) {
            KFOCUS = 0;
            return 0;
        }
    }
    /* Ctrl · Alt 조합: 글자 · 숫자 키만 · 플러그인이 JDH_EAT 를 돌려주면 Dev. 는 처리하지 않음 */
    if (st & (ControlMask | Mod1Mask)) {
        KeySym lo = ks, up;
        XConvertCase(ks, &lo, &up);
        unsigned k = 0;
        /* Ctrl+Enter 도 */
        if (up >= XK_A && up <= XK_Z) k = 'A' + (unsigned)(up - XK_A);
        else if (ks >= XK_0 && ks <= XK_9) k = '0' + (unsigned)(ks - XK_0);
        else if (ks == XK_Return || ks == XK_KP_Enter) k = JDH_K_ENTER;
        if (!k) return 0;
        JdhInput in = {0};
        in.kind = JDH_IN_KEY;
        in.key = k;
        in.mods = cvMods(st);
        int r = cvSend(idx, &in);
        if (r & 1) cvRepaint(idx);
        if (CVPEND) {
            CVPEND = 0;
            paintAll();
        }
        return (r & JDH_EAT) != 0;
    }

    static const struct {
        KeySym k;
        unsigned v;
    } KM[] = {{XK_Return, JDH_K_ENTER},  {XK_KP_Enter, JDH_K_ENTER}, {XK_Escape, JDH_K_ESC}, {XK_BackSpace, JDH_K_BACK},
              {XK_Delete, JDH_K_DELETE}, {XK_Tab, JDH_K_TAB},        {XK_Left, JDH_K_LEFT},  {XK_Right, JDH_K_RIGHT},
              {XK_Up, JDH_K_UP},         {XK_Down, JDH_K_DOWN},      {XK_Home, JDH_K_HOME},  {XK_End, JDH_K_END},
              {XK_Page_Up, JDH_K_PGUP},  {XK_Page_Down, JDH_K_PGDN}};

    JdhInput in = {0};
    in.mods = cvMods(st);
    unsigned k = 0;
    for (size_t j = 0; j < sizeof KM / sizeof *KM; j++)
        if (KM[j].k == ks) k = KM[j].v;
    if (!k && ks >= XK_F1 && ks <= XK_F12) {
        if (ks == XK_F5 || ks == XK_F7 || ks == XK_F8) return 0;
        k = JDH_K_F1 + (unsigned)(ks - XK_F1);
    }
    char *w = NULL;
    if (k) {
        in.kind = JDH_IN_KEY;
        in.key = k;
    } else if (tn > 0 && (unsigned char)txt[0] >= 0x20) {
        in.kind = JDH_IN_CHAR;
        w = strndup(txt, (size_t)tn);
        in.text = w;
    } else return 0;
    int r = cvSend(idx, &in);
    free(w);
    if (r) cvRepaint(idx);
    if (CVPEND) {
        CVPEND = 0;
        paintAll();
    }
    return 1;
}

/* 메뉴 · 설정: 「플러그인」 메뉴 (명령) · 설정 메뉴의 플러그인 켜기 · 표시 설정 · 플러그인 설정 단추 · 보기 메뉴의
 * 플러그인 테마 */
enum { C_PL0 = 300, C_PLON0 = 400, C_OPT0 = 500, C_SETB0 = 550, C_PTH0 = 600, C_PTHOFF = 620 };

static void plMenuCmds(void) {
    for (int i = 0; i < NLPC; i++) mi(LPC[i].menu, LPC[i].keys, C_PL0 + i, 0, 0);
}

static void plMenuSettings(void) {
    if (!NLPG && !NLPO && !NLPS) return;
    msep();
    static char lab[32][200];
    for (int i = 0; i < NLPG; i++) {
        snprintf(lab[i], sizeof lab[i], "플러그인: %s%s%s", LPG[i].title,
                 LPG[i].noLib    ? " (리눅스용 .so 없음)"
                 : LPG[i].verBad ? " (지원 안 함)"
                                 : "",
                 LPG[i].crashOff ? " ⚠" : "");
        mi(lab[i], "", C_PLON0 + i, LPG[i].on, LPG[i].noLib);
    }
    for (int i = 0; i < NLPO; i++) mi(LPO[i].label, "", C_OPT0 + i, LPO[i].val, 0);
    for (int i = 0; i < NLPS; i++) mi(LPS[i].label, "", C_SETB0 + i, 0, 0);
}

static void plMenuThemes(void) {
    for (int i = 0; i < NLPT; i++) mi(LPT[i].name, "", C_PTH0 + i, PTHEME == i, 0);
}

static void plSettingsWrite(FILE *f) {
    if (PTHEME >= 0) fprintf(f, "ptheme=%s\n", LPT[PTHEME].name);
    for (int i = 0; i < NLPO; i++) fprintf(f, "popt.%s=%d\n", LPO[i].key, LPO[i].val);
}

static void plSettingsRead(const char *ln) { /* themeLoad 가 줄마다 부름 */
    if (!strncmp(ln, "ptheme=", 7)) {
        snprintf(SETPTHEME, sizeof SETPTHEME, "%s", ln + 7);
        SETPTHEME[strcspn(SETPTHEME, "\r\n")] = 0;
    } else if (!strncmp(ln, "popt.", 5) && NSOPT < 64) {
        const char *eq = strchr(ln, '=');
        if (eq) {
            SOPT[NSOPT].k = strndup(ln + 5, (size_t)(eq - ln - 5));
            SOPT[NSOPT].v = atoi(eq + 1);
            NSOPT++;
        }
    }
}

static int plCmdRun(int c) { /* 플러그인 명령이면 1 */
    if (c >= C_PMENU0 && c < C_PMENU0 + 40 && PMWAIT) {
        PMWAIT = 0;
        PMFN(c - C_PMENU0, PMUD);
        if (CVPEND) {
            CVPEND = 0;
            paintAll();
        }
        return 1;
    }
    if (c >= C_PL0 && c < C_PL0 + NLPC) {
        LPC[c - C_PL0].fn(LPC[c - C_PL0].ud);
        return 1;
    }
    if (c >= C_PLON0 && c < C_PLON0 + NLPG) {
        LPlug *p = &LPG[c - C_PLON0];
        p->on = !p->on;
        p->crashOff = 0;
        plCascadeOffL();
        plSaveListL();
        logf_("%s 플러그인 %s — 다음에 Dev. 를 열 때부터 %s", p->on ? "✔" : "■", p->title,
              p->on ? "불러옵니다" : "불러오지 않습니다");
        return 1;
    }
    if (c >= C_OPT0 && c < C_OPT0 + NLPO) {
        LPOpt *o = &LPO[c - C_OPT0];
        o->val = !o->val;
        settingsSave();
        plFire(JDH_EV_OPTION, o->key);
        paintAll();
        return 1;
    }
    if (c >= C_SETB0 && c < C_SETB0 + NLPS) {
        LPS[c - C_SETB0].fn(LPS[c - C_SETB0].ud);
        return 1;
    }
    if (c >= C_PTH0 && c < C_PTH0 + NLPT) {
        plThemeApply(c - C_PTH0);
        settingsSave();
        char a[8];
        snprintf(a, sizeof a, "%d", 3 + PTHEME);
        plFire(JDH_EV_THEME, a);
        glyphsClear();
        paintAll();
        return 1;
    }
    return 0;
}

static char TABFIRED[4300] = "\x01";

static int plHasCmds(void) { return NLPC > 0; }

static void cvPaintTabNow(void) {
    if (CVDOC < 1 || CVDOC > NCVW) return;
    cvPaintOne(CVDOC - 1, EX, EY, EW, EH);
}

static int plHit(int id, int arg) { /* mouseDown: 플러그인 칸이면 1 */
    switch (id) {
        case HB_CVSTRIP:
            if (LEFTSEL == arg && EXPL) EXPL = 0;
            else {
                LEFTSEL = arg;
                EXPL = 1;
            }
            paintAll();
            return 1;
        case HB_CVRSTRIP:
            SIDESEL = SIDESEL == arg ? -1 : arg;
            SIDEMAXL = 0;
            paintAll();
            return 1;
        case HB_CVSIDEX:
            SIDESEL = -1;
            SIDEMAXL = 0;
            paintAll();
            return 1;
        case HB_PLBTN:
            if (arg >= 0 && arg < NLPB) LPB[arg].fn(LPB[arg].ud);
            return 1;
    }
    return 0;
}

static void plHover(int a) { /* hoverAt: 그 칸을 다시 그림 */
    if (a == HB_CVSTRIP) paintStrip();
    else if (a == HB_CVRSTRIP || a == HB_CVSIDEX) paintRight();
    else if (a == HB_PLBTN) {
        paintToolbar();
        if (HOVER == HB_PLBTN && HOVERARG >= 0 && HOVERARG < NLPB)
            snprintf(STATUSMSG, sizeof STATUSMSG, "%s", LPB[HOVERARG].tip);
        else STATUSMSG[0] = 0;
        drawStatus();
    }
}

static void plTick(void) { /* 이벤트를 처리한 뒤: 보이는 탭이 바뀌었으면 JDH_EV_TAB · 테마 · 미뤄 둔 다시 그리기 */
    plPopupTick();
    if (THEMEFIRE) {
        THEMEFIRE = 0;
        char a[8];
        snprintf(a, sizeof a, "%d", THEME);
        plFire(JDH_EV_THEME, a);
    }
    if (!NLPE && !CVPEND) return;
    const char *now = CURD >= 0 && PATH ? PATH : "";
    if (strcmp(now, TABFIRED)) {
        snprintf(TABFIRED, sizeof TABFIRED, "%s", now);
        plFire(JDH_EV_TAB, CVDOC ? "" : now);
    }
    if (CVPEND) {
        CVPEND = 0;
        paintAll();
    }
}

static void plLoadAllL(void) {
    plBundledL();
    plScanL();
    cfgPath(PLCRASHP, sizeof PLCRASHP, "plugins-crash.txt");
    cfgPath(PLLOADP, sizeof PLLOADP, "plugins-loading.txt");
    plCrashApplyL();
    int any = 0;
    for (int i = 0; i < NLPG; i++) any |= LPG[i].on;
    if (!any) return;
    if (NOPLUG) {
        logf_("안전 모드 — 플러그인을 불러오지 않았습니다");
        return;
    }
    JdhHost *h = &HOSTL;
    memset(h, 0, sizeof *h);
    static wchar_t ver[32];
    swprintf(ver, 32, L"%s", JDH_VERSION);
    h->api = JDH_PLUGIN_API;
    h->version = ver;
    h->log = phLogL;
    h->status = phStatusL;
    h->command = phCommandL;
    h->text = phTextL;
    h->setText = phSetTextL;
    h->selection = phSelL;
    h->select = phSelectL;
    h->replace = phReplaceL;
    h->file = phFileL;
    h->project = phProjectL;
    h->open = phOpenL;
    h->complete = phCompleteL;
    h->doc = phDocL;
    h->on = phOnL;
    h->free = phFreeL;
    h->color = phColorL;
    h->theme = phThemeL;
    h->hide = phHideL;
    h->button = phButtonL;
    h->menuHide = phMenuHideL;
    h->relayout = phRelayoutL;
    h->runEnv = phRunEnvL;
    h->run = phRunL;
    h->stop = phStopL;
    h->running = phRunningL;
    h->plugin = phPluginL;
    h->option = phOptionL;
    h->optGet = phOptGetL;
    h->lang = phLangL;
    h->tr = phTrL;
    h->setting = phSettingL;
    h->uLog = uLogL;
    h->uStatus = uStatusL;
    h->uCommand = uCommandL;
    h->uButton = uButtonL;
    h->uText = uTextL;
    h->uSetText = uSetTextL;
    h->uSelection = uSelL;
    h->uSelect = uSelectL;
    h->uReplace = uReplaceL;
    h->uFile = uFileL;
    h->uProject = uProjectL;
    h->uOpen = uOpenL;
    h->uComplete = uCompleteL;
    h->uDoc = uDocL;
    h->uOn = uOnL;
    h->uLang = uLangL;
    h->uTr = uTrL;
    h->uOption = uOptionL;
    h->uOptGet = uOptGetL;
    h->uSetting = uSettingL;
    h->uRunEnv = uRunEnvL;
    h->uTheme = uThemeL;
    h->uPlugin = uPluginL;
    h->uSym = uSymL;
    h->cvPanel = phCvPanel;
    h->cvSide = phCvSide;
    h->cvTab = phCvTab;
    h->cvShow = phCvShow;
    h->cvRedraw = phCvRedraw;
    h->cvPoly = phCvPoly;
    h->cvRound = phCvRound;
    h->cvEllipse = phCvEllipse;
    h->cvAlpha = phCvAlpha;
    h->cvLineT = phCvLineT;
    h->cvClip = phCvClip;
    h->cvImage = phCvImage;
    h->cvScale = phCvScale;
    h->uSpawn = uSpawnL;
    h->uSpawnKill = uSpawnKillL;
    h->uJdhPath = uJdhPathL;
    h->uConfigDir = uConfigDirL;
    h->uTreeMark = uTreeMarkL;
    h->uStatusSlot = uStatusSlotL;
    h->uOpenProject = uOpenProjectL;
    h->cvNative = phCvNative;
    h->cvMax = phCvMax;
    h->cvShown = phCvShown;
    h->cvFont = phCvFont;
    h->uTimer = uTimerL;
    h->uTimerStop = uTimerStopL;
    h->uMenu = uMenuL;
    h->uAsk = uAskL;
    h->uClipGet = uClipGetL;
    h->uClipSet = uClipSetL;
    h->uPickFile = uPickFileL;
    h->cvFill = phCvFill;
    h->cvFrame = phCvFrame;
    h->cvLine = phCvLine;
    h->cvText = phCvText;
    h->cvTextW = phCvTextW;
    h->cvLineH = phCvLineH;
    /* Win32 칸 (main · edit · logView · tree · panel · view · viewOn · key · paint · tabView · tabOpen · side ·
     * sideOn · sideShown · sideMax · below · belowOn) = NULL */
    plSigInstall();
    for (int pass = 0; pass < 9; pass++)
        for (int i = 0; i < NLPG; i++) { /* 부모가 먼저 (위계) */
            LPlug *p = &LPG[i];
            if (!p->on || p->tried || p->mod) continue;
            if (p->noLib) {
                p->tried = 1;
                logf_("✖ 플러그인 %s: 리눅스용 .so 가 없습니다 (Windows 용 DLL 만 있음)", p->title);
                continue;
            }
            if (p->verBad) {
                p->tried = 1;
                logf_("✖ 플러그인 %s: 이 Dev. (%s) 를 지원하지 않습니다 (%s)", p->title, JDH_VERSION, p->range);
                continue;
            }
            if (p->parent[0]) {
                int q = plFindL(p->parent);
                if (q < 0 || (LPG[q].tried && !LPG[q].mod) || !LPG[q].on) {
                    p->tried = 1;
                    logf_("✖ 플러그인 %s: 부모 %s 를 불러오지 못했습니다", p->title, p->parent);
                    continue;
                }
                if (!LPG[q].mod) continue;
            }
            p->tried = 1;
            plMarkL(PLLOADP, p->id, 0); /* 불러오는 중 — 여기서 멈추면 다음에 열 때 끔 */
            p->mod = dlopen(p->path, RTLD_NOW | RTLD_LOCAL);
            if (!p->mod) {
                unlink(PLLOADP);
                logf_("✖ 플러그인 %s 를 불러오지 못했습니다: %s", p->title, dlerror());
                continue;
            }
            {
                struct link_map *lm = NULL;
                if (dlinfo(p->mod, RTLD_DI_LINKMAP, &lm) == 0 && lm) {
                    PhdrQ q = {(uintptr_t)lm->l_addr, p};
                    dl_iterate_phdr(phdrCb, &q);
                }
            }
            int (*init)(const JdhHost *) = (int (*)(const JdhHost *))dlsym(p->mod, "jdh_plugin_init");
            if (!init) {
                unlink(PLLOADP);
                logf_("✖ 플러그인 %s: jdh_plugin_init 이 없습니다", p->title);
                dlclose(p->mod);
                p->mod = NULL;
                p->nr = 0;
                continue;
            }
            int ok = init(h);
            unlink(PLLOADP);
            if (!ok) {
                logf_("✖ 플러그인 %s: init = 0", p->title);
                dlclose(p->mod);
                p->mod = NULL;
                p->nr = 0;
                continue;
            }
            p->stop = (void (*)(void))dlsym(p->mod, "jdh_plugin_stop");
            NLPLOAD++;
            logf_("✔ 플러그인 %s 를 불러왔습니다", p->title);
        }
    if (NPLDOC) treeBuild();
}

static void plStopAllL(void) {
    plFire(JDH_EV_CLOSE, "");
    for (int i = 0; i < NLPG; i++)
        if (LPG[i].mod && LPG[i].stop) LPG[i].stop();
}
