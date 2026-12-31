/* l11_main.c — 마우스 · 창 이벤트 · main
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static size_t posAtXY(int px, int py) {
    int row = (py - EY) / LH, l = TOP + row;
    if (py < EY) l = TOP - 1;
    if (l >= B.nl) l = B.nl - 1;
    if (l < 0) l = 0;
    int col = (px - EX - gutW() - 4 + CW / 2) / CW;
    if (col < 0) col = 0;
    return posAtCol(l, col);
}

/* ================= 메모리 (이 프로세스만 쓰는 양) ================= */
static void memReport(const char *tag) {
    FILE *f = fopen("/proc/self/smaps_rollup", "r");
    if (!f) return;
    char ln[256];
    long rss = 0, pss = 0, pc = 0, pd = 0;
    while (fgets(ln, sizeof ln, f)) {
        long v;
        if (sscanf(ln, "Rss: %ld", &v) == 1) rss = v;
        else if (sscanf(ln, "Pss: %ld", &v) == 1) pss = v;
        else if (sscanf(ln, "Private_Clean: %ld", &v) == 1) pc = v;
        else if (sscanf(ln, "Private_Dirty: %ld", &v) == 1) pd = v;
    }
    fclose(f);
    printf("[mem] %s: 개인 %.2f MB (쓴 것 %.2f MB) · PSS %.2f MB · RSS %.2f MB\n", tag, (pc + pd) / 1024.0, pd / 1024.0,
           pss / 1024.0, rss / 1024.0);
}

/* ================= 시작 ================= */
static char *findMain(const char *arg) {
    struct stat st;
    if (!arg) return NULL;
    if (stat(arg, &st) == 0 && S_ISDIR(st.st_mode)) { /* 프로젝트 폴더: project.jbs 의 main = … (없으면 main.jb) */
        char p[4096];
        snprintf(p, sizeof p, "%s/project.jbs", arg);
        FILE *f = fopen(p, "r");
        char mn[1024] = "main.jb";
        if (f) {
            char ln[1024];
            while (fgets(ln, sizeof ln, f)) {
                char *e = strchr(ln, '=');
                if (!strncmp(ln, "main", 4) && e) {
                    e++;
                    while (*e == ' ') e++;
                    e[strcspn(e, "\r\n")] = 0;
                    if (*e) snprintf(mn, sizeof mn, "%s", e);
                }
            }
            fclose(f);
        }
        char *r = xmalloc(strlen(arg) + strlen(mn) + 2);
        sprintf(r, "%s/%s", arg, mn);
        return r;
    }
    return strdup(arg);
}

static void projOpen(const char *arg) {
    struct stat st;
    char *dir = NULL;
    if (arg && stat(arg, &st) == 0 && S_ISDIR(st.st_mode)) dir = realpath(arg, NULL);
    else if (arg) {
        char *rp = realpath(arg, NULL);
        if (rp) {
            char *sl = strrchr(rp, '/');
            if (sl) *sl = 0;
            dir = rp;
        }
    }
    if (!dir) {
        char cwd[4096];
        dir = strdup(getcwd(cwd, sizeof cwd) ? cwd : ".");
    }
    PROJDIR = dir;
    char p[4400];
    snprintf(p, sizeof p, "%s/project.jbs", dir);
    FILE *f = fopen(p, "r");
    if (f) {
        char ln[1024];
        while (fgets(ln, sizeof ln, f)) {
            char *e = strchr(ln, '=');
            if (!strncmp(ln, "name", 4) && e) {
                e++;
                while (*e == ' ') e++;
                e[strcspn(e, "\r\n")] = 0;
                if (*e) PROJNAME = strdup(e);
            }
        }
        fclose(f);
    }
    if (!PROJNAME) PROJNAME = strdup(baseName(dir));
    treeBuild();
    plFire(JDH_EV_PROJECT, PROJDIR);
}

static void treeBuild(
    void) { /* 프로젝트 + 맨 끝 「내장 설명서」 (Windows 와 같은 차례 · 프로젝트가 열려 있으면 접음) */
    NTN = 0;
    if (PROJDIR) treeScan(PROJDIR, 0);
    static const char *ORDER[] = {"jawbreaker.jbl",
                                  "Zerver.jbl",
                                  "Store.jbl",
                                  "Locmitt.jbl",
                                  "DisPlayer.jbl",
                                  "obJector.jbl",
                                  "colliders.jbl",
                                  "Canvas.jbl",
                                  "Magellan.jbl",
                                  "soundMaster.jbl",
                                  "mozzarella.jbl",
                                  "SeongBin.jbl",
                                  "YunMint.jbl",
                                  "jook.jbl",
                                  "Terra.jbl",
                                  "wakppuBall.jbl",
                                  "Fluwery.jbl",
                                  "SteamFunk.jbl",
                                  "GLManager.jbl",
                                  "KefRame.jbl",
                                  "PageJaw.jbl",
                                  "optix.jbl",
                                  NULL};
    char dir[4300];
    snprintf(dir, sizeof dir, "%s/docs/%s", NATDIR, LANGC);
    struct stat st;
    if (stat(dir, &st)) snprintf(dir, sizeof dir, "%s/docs/ko", NATDIR);
    int root = -1;
    for (int i = 0; ORDER[i]; i++) {
        char *p = xmalloc(strlen(dir) + strlen(ORDER[i]) + 2);
        sprintf(p, "%s/%s", dir, ORDER[i]);
        if (access(p, R_OK)) {
            free(p);
            continue;
        }
        if (NTN + 2 > TNCAP) {
            TNCAP = TNCAP ? TNCAP * 2 : 128;
            TN = xrealloc(TN, sizeof(TNode) * TNCAP);
        }
        if (root < 0) {
            root = NTN;
            TN[NTN++] = (TNode){strdup("내장 설명서"), NULL, 0, 1, PROJDIR == NULL, 1};
        }
        TN[NTN++] = (TNode){strdup(ORDER[i]), p, 1, 0, 0, 1};
    }
    plDocsTree(&root); /* 플러그인 설명서 (doc) */
}

#include "../jbdev_plug.c" /* 플러그인 (4단계) */

static void mouseDown(XButtonEvent *e, int *dragging, int *clicks, Time *lastClick, size_t *lastClickPos) {
    if (MENUON >= 0) { /* 열린 메뉴: 줄 = 명령 · 밖 = 닫기 (메뉴 단어를 다시 누르면 닫기만) */
        int k = menuItemAt(e->x, e->y);
        int was = MENUON, arg0 = 0, id0 = hitAt(e->x, e->y, &arg0);
        if (k >= 0) {
            if (!MI[k].off) {
                int c = MI[k].cmd;
                menuClose();
                cmdRun_(c);
            }
            return;
        }
        menuClose();
        if (id0 == HB_MENU && (arg0 == was || (arg0 == 4 && was == 6))) return;
        if (id0 == HB_SET && was == 3) return;
        if (id0 == HB_TMORE && was == 4) return;
    }
    if (INON) {
        int w = US(520), x = EX + (EW - w) / 2, y = EY + US(40);
        if (x < US(10)) x = US(10);
        if (!(e->x >= x && e->x < x + w && e->y >= y && e->y < y + US(96))) inClose();
        return;
    }
    int arg = 0, id = hitAt(e->x, e->y, &arg), b = e->button;
    if (WELCOME) {
        if (b != 1) return;
        switch (id) {
            case HB_WTAB:
                WTAB = arg;
                paintAll();
                return;
            case HB_WNEW: cmdRun_(C_NEWPROJ); return;
            case HB_WOPEN: cmdRun_(C_OPENDIR); return;
            case HB_WREC: {
                char d[4096];
                snprintf(d, sizeof d, "%s", RECENT[arg]);
                projSwitch(d);
                return;
            }
            case HB_SET: menuOpen(3, US(10), H - US(70) - US(300)); return;
        }
        return;
    }
    /* 플러그인 창 (cv*) */
    if (id == HB_NONE) {
        if (cvMouse(b == 4 || b == 5 ? JDH_IN_WHEEL : JDH_IN_DOWN, e->x, e->y, b, e->state)) return;
        KFOCUS = 0;
    } else if (b == 1 && plHit(id, arg)) return;
    if (b == 4 || b == 5) { /* 휠: 마우스가 있는 칸 */
        int d = b == 4 ? -3 : 3;
        if (PW_ && e->x >= STW && e->x < STW + PW_ && e->y >= TBH && e->y < RT_) {
            TREETOP += d;
            paintTree();
            return;
        }
        if (LOGV && e->y >= RT_ && e->y < H - SBH) {
            int nr = logH() / US(18), top = LOGTOP < 0 ? NLOG - nr : LOGTOP;
            top += d;
            if (top >= NLOG - nr) top = -1;
            else if (top < 0) top = 0;
            LOGTOP = top;
            paintLog();
            return;
        }
        TOP += d;
        if (TOP > B.nl - 1) TOP = B.nl - 1;
        if (TOP < 0) TOP = 0;
        redrawAll();
        return;
    }
    if (b == 2 && id == HB_TAB) {
        closeDoc(arg);
        return;
    }
    if (b != 1) return;
    switch (id) {
        case HB_RUN: runStart(0); return;
        case HB_CHECK: runStart(1); return;
        case HB_STOP: runStop(); return;
        case HB_STRIP_PROJ:
            if (LEFTSEL >= 0) {
                LEFTSEL = -1;
                EXPL = 1;
            } else EXPL = !EXPL;
            paintAll();
            return;
        case HB_STRIP_LOG:
        case HB_LOGHIDE:
            LOGV = !LOGV;
            paintAll();
            return;
        case HB_LOGCLR:
            for (int i = 0; i < NLOG; i++) free(LOGL[i].s);
            NLOG = 0;
            LOGTOP = -1;
            paintLog();
            return;
        case HB_TAB:
            if (arg != CURD) {
                docOut();
                docIn(arg);
                paintAll();
                title();
            }
            return;
        case HB_TABX: closeDoc(arg); return;
        case HB_TREE: {
            TNode *t = &TN[arg];
            TREESEL = arg;
            if (t->dir) {
                t->open = !t->open;
                paintTree();
            } else openDocRO(t->path, t->doc);
            return;
        }
        case HB_MENU: {
            int x = US(6);
            static const char *M[] = {"파일", "편집", "보기", "설정", "플러그인"};
            for (int k = 0; k < arg; k++) x += textW(FT_UI, M[k]) + US(22);
            menuOpen(arg == 4 ? 6 : arg, x, TBH - US(2));
            return;
        }
        case HB_SET: menuOpen(3, W - US(260), TBH - US(2)); return;
        case HB_TMORE: menuOpen(4, STW + PW_ - US(230), TBH + US(32)); return;
        case HB_TFILE: cmdRun_(C_NEWFILE); return;
        case HB_TDIR: cmdRun_(C_NEWDIR); return;
        case HB_TREN:
            if (TREESEL < 0 && PATH)
                for (int k = 0; k < NTN; k++)
                    if (TN[k].path && !strcmp(TN[k].path, PATH)) TREESEL = k;
            cmdRun_(C_RENAME);
            return;
        case HB_TDEL:
            if (TREESEL < 0 && PATH)
                for (int k = 0; k < NTN; k++)
                    if (TN[k].path && !strcmp(TN[k].path, PATH)) TREESEL = k;
            if (TREESEL >= 0 && !TN[TREESEL].doc) {
                inOpen(C_DELETE, "휴지통으로 보내겠습니까? (Enter = 지우기)", TN[TREESEL].name);
            }
            return;
        case HB_SHELL: shellOpen(); return;
        case HB_DEBUG: runStartD(0, 1); return;
        case HB_DCONT: dbgGo("run"); return;
        case HB_DOVER: dbgGo("over"); return;
        case HB_DINTO: dbgGo("into"); return;
        case HB_DOUT: dbgGo("out"); return;
        case HB_PROJ: {
            int x = US(6);
            static const char *M[] = {"파일", "편집", "보기", "설정", "플러그인"};
            for (int k = 0; k < (plHasCmds() ? 5 : 4); k++) x += textW(FT_UI, M[k]) + US(22);
            menuOpen(5, x + US(10), TBH - US(2));
            return;
        }
    }
    if (ACON) { /* 자동완성 목록: 줄을 누르면 넣음 · 밖을 누르면 닫음 */
        if (e->x >= ACX && e->x < ACX + AC_W && e->y >= ACY && e->y < ACY + ACH) {
            int r = (e->y - ACY - US(2)) / AC_RH;
            if (ACTOP + r < NACSH) {
                ACSEL = ACTOP + r;
                acAccept();
            }
            return;
        }
        acClose();
    }
    /* 줄 번호 칸 = 중단점 */
    if (e->x >= EX && e->x < EX + gutW() && e->y >= EY && e->y < EY + EH && CURD >= 0) {
        int l = TOP + (e->y - EY) / LH;
        if (l < B.nl) bpToggle(l + 1);
        return;
    }
    /* 누르기 = 커서 · Shift = 고르기 늘림 · 두 번 = 낱말 · 세 번 = 줄 */
    if (e->x >= EX && e->y >= EY && e->y < EY + EH && CURD >= 0) {
        size_t p = posAtXY(e->x, e->y);
        Time t = e->time;
        *clicks = t - *lastClick < 400 && p == *lastClickPos ? *clicks % 3 + 1 : 1;
        *lastClick = t;
        *lastClickPos = p;
        if (*clicks == 2) {
            SEL = wordLeft(nextChar(p));
            if (SEL > p) SEL = p;
            CUR = wordRight(p);
            ensureVisible();
            redrawAll();
        } else if (*clicks == 3) {
            int l = lineOf(p);
            SEL = B.ls[l];
            CUR = l + 1 < B.nl ? B.ls[l + 1] : blen();
            redrawAll();
        } else moveTo(p, 0, (e->state & ShiftMask) != 0);
        *dragging = 1;
    }
}

static void hoverAt(int x, int y) {
    if (MENUON >= 0) {
        int k = menuItemAt(x, y);
        if (k != MENUHOV) {
            MENUHOV = k;
            menuPaint();
        }
        return;
    }
    int arg = 0, id = hitAt(x, y, &arg);
    if (id == HOVER && arg == HOVERARG) return;
    int old = HOVER;
    HOVER = id;
    HOVERARG = arg;
    int area[2] = {old, id};
    if (WELCOME) {
        paintAll();
        return;
    }
    for (int k = 0; k < 2; k++) {
        int a = area[k];
        if (a >= HB_MENU && a <= HB_SET) paintToolbar();
        else if (a == HB_TAB || a == HB_TABX) paintTabs();
        else if (a == HB_TREE) paintTree();
        else if (a >= HB_DCONT && a <= HB_DOUT) paintLog();
        else if (a >= HB_CVSTRIP) plHover(a);
    }
}

/* 입력 처리 (X11 · Wayland 공용) */
static int MDRAG, MCLK;
static Time MLAST;
static size_t MLASTPOS = (size_t)-1;

static void evButtonPress(XButtonEvent *e) { mouseDown(e, &MDRAG, &MCLK, &MLAST, &MLASTPOS); }

static void evButtonRelease(XButtonEvent *e) {
    MDRAG = 0;
    cvMouse(JDH_IN_UP, e->x, e->y, (int)e->button, e->state);
}

static void evLeave(void) { hoverAt(-1, -1); }

static void evMotion(int x, int y, unsigned state) {
    if (MDRAG && MCLK == 1) {
        int my = y;
        if (my < EY) {
            if (TOP > 0) TOP--;
            my = EY;
        } else if (my >= EY + rows() * LH) {
            if (TOP + rows() < B.nl) TOP++;
            my = EY + rows() * LH - 1;
        }
        size_t p = posAtXY(x, my);
        if (p != CUR) {
            if (SEL == (size_t)-1) SEL = CUR;
            CUR = p;
            redrawAll();
        }
    } else {
        cvMouse(JDH_IN_MOVE, x, y, 0, state);
        hoverAt(x, y);
    }
}

static void evFocus(int in) {
    if (!in) {
        if (xic) XUnsetICFocus(xic);
        return;
    }
    if (xic) XSetICFocus(xic);
    /* 돌아옴 (1.5초에 한 번까지) */
    static double lastF;
    double nw = nowMs();
    if (nw - lastF > 1500) {
        lastF = nw;
        plFire(JDH_EV_FOCUS, "");
    }
}

static void evKey(KeySym ks, unsigned state, char *buf, int n) {
    if (INON) {
        inKeyCtl(ks, state, buf, n);
        return;
    }
    if (MENUON >= 0) {
        if (ks == XK_Escape) menuClose();
        return;
    }
    if (plKeyHit(ks, state) || cvKey(ks, state, buf, n)) return; /* 플러그인 단축키 · 플러그인 창 */
    if (CURD >= 0 || (state & ControlMask) || ks == XK_F7 || ks == XK_F5 || ks == XK_F8 || ks == XK_F10 || ks == XK_F11)
        key(ks, state, buf, n);
}

#include "../wl.inc"

int main(int argc, char **argv) {
    double t0 = nowMs();
    /* 안전 모드 (jdh safe) */
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--safe") || !strcmp(argv[i], "--no-plugins")) {
            NOPLUG = 1;
            for (int j = i; j < argc - 1; j++) argv[j] = argv[j + 1];
            argc--;
            i--;
        }
    setlocale(LC_ALL, "");
    XSetLocaleModifiers("");
    THEME_ = themeLoad();
    themeApply(THEME_);
    int self = argc > 1 && !strcmp(argv[1], "--selftest");
    const char *arg = argc > 1 + self ? argv[1 + self] : NULL;
    runnerFind(argv[0]);
    natFind();
    signal(SIGPIPE, SIG_IGN);
    {
        char self[3800];
        ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
        if (n > 0) {
            self[n] = 0;
            char *sl = strrchr(self, '/');
            if (sl) {
                *sl = 0;
                snprintf(JDHBIN, sizeof JDHBIN, "%s/jdh", self);
            }
        }
        if (!JDHBIN[0] || access(JDHBIN, X_OK)) {
            if (system("command -v jdh >/dev/null 2>&1") == 0) snprintf(JDHBIN, sizeof JDHBIN, "jdh");
            else JDHBIN[0] = 0;
        }
    }
    if (SETAS >= 0) AUTOSAVE = SETAS;
    {
        static const char *LC[5] = {"ko", "en", "ja", "zh-CN", "zh-TW"};
        for (int k = 0; k < 5; k++)
            if (!strcmp(SETLANG, LC[k])) LANGC = LC[k];
        const char *lg = getenv("JDH_LANG");
        if (lg && *lg) LANGC = lg;
    }
    THEME = THEME_;
    if (wlInit()) {
        WL = 1;
        win = 1;
    } /* Wayland 바로 (JBDEV_X11=1 이면 X11) */
    else {
        dpy = XOpenDisplay(NULL);
        if (!dpy) {
            fputs("화면에 연결하지 못했습니다 (WAYLAND_DISPLAY · DISPLAY)\n", stderr);
            return 1;
        }
        int scr = DefaultScreen(dpy);
        vis = DefaultVisual(dpy, scr);
        depth = DefaultDepth(dpy, scr);
        if (depth != 24 && depth != 32) {
            fputs("24 · 32 비트 화면만 됩니다\n", stderr);
            return 1;
        }
    }
    uiScaleDetect();
    LOGH = US(LOGH);
    WLBTNW = US(WLBTNW);
    fontsLoad();
    if (SETZOOM >= 60 && SETZOOM <= 300 && SETZOOM != 100) {
        ZOOM = SETZOOM;
        FONT_PX = US(14) * ZOOM / 100;
        slotSet(FT_CODE, &fMono, FONT_PX);
        LH = US(22) * ZOOM / 100;
        ASC = (LH - FS[FT_CODE].h) / 2 + FS[FT_CODE].asc;
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&fMono.info, 'M', &adv, &lsb);
        CW = (int)(adv * FS[FT_CODE].sc + 0.5f);
    }
    W = US(1280);
    H = US(800);
    if (!WL) {
        XSetWindowAttributes wa = {0};
        wa.background_pixel = TH.bg;
        wa.bit_gravity = NorthWestGravity;
        win = XCreateWindow(dpy, RootWindow(dpy, DefaultScreen(dpy)), 0, 0, (unsigned)W, (unsigned)H, 0, depth,
                            InputOutput, vis, CWBackPixel | CWBitGravity, &wa);
        aDelete = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
        aNetName = XInternAtom(dpy, "_NET_WM_NAME", False);
        aUtf8 = XInternAtom(dpy, "UTF8_STRING", False);
        XSetWMProtocols(dpy, win, &aDelete, 1);
        XClassHint ch = {"jbdev", "JawBreaker Dev."};
        XSetClassHint(dpy, win, &ch);
        gc = XCreateGC(dpy, win, 0, NULL);
        long mask = ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask | Button1MotionMask |
                    PointerMotionMask | LeaveWindowMask | StructureNotifyMask | FocusChangeMask;
        aClip = XInternAtom(dpy, "CLIPBOARD", False);
        aTargets = XInternAtom(dpy, "TARGETS", False);
        aJbClip = XInternAtom(dpy, "JBDEV_CLIP", False);
        aIncr = XInternAtom(dpy, "INCR", False);
        xim = XOpenIM(dpy, NULL, NULL, NULL);
        if (xim) {
            xic = XCreateIC(xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, win, XNFocusWindow,
                            win, NULL);
            if (xic) {
                long im = 0;
                XGetICValues(xic, XNFilterEvents, &im, NULL);
                mask |= im;
            }
        }
        XSelectInput(dpy, win, mask);
    }
    if (arg) {
        projOpen(arg);
        recentAdd(PROJDIR);
        char *m = findMain(arg);
        struct stat st;
        if (m && stat(m, &st) == 0) openDoc(m);
        else bload("");
        free(m);
    } else {
        WELCOME = 1;
        bload("");
    } /* 프로젝트 없이 열면 시작 창 (Windows 와 같음) */
    fbMake(W, H);
    title();
    PLSELF = self;
    plLoadAllL();
    if (PROJDIR && !WELCOME) plFire(JDH_EV_PROJECT, PROJDIR); /* 플러그인 (4단계) */
    if (!WL) XMapWindow(dpy, win);
    logf_("[jbdev] 리눅스판 · 프로젝트 %s · 실행기 %s", PROJDIR ? PROJDIR : "(없음)", RUNNER);
    double tFirst = 0;
    int fd = WL ? wlFd() : ConnectionNumber(dpy);
    int running = 1;
    if (self) { /* 자가 시험: 첫 그림 · 글 넣기 · 지우기 · 스크롤의 시간과 메모리 */
        if (WL)
            while (!WLREADY && wdRoundtrip(WD) >= 0) {
            }
        paintAll();
        flush();
        XSYNC();
        tFirst = nowMs() - t0;
        printf("[time] 시작 → 첫 화면 %.1f ms (%s · 공유 메모리 %s)\n", tFirst, WL ? "Wayland" : "X11",
               WL || useShm ? "씀" : "안 씀");
        printf("[plug] loaded=%d\n", NLPLOAD); /* 불러온 플러그인 수 (CI) */
        const char *shot = getenv("JBDEV_SHOT"); /* 첫 화면을 PPM 그림으로 (눈으로 확인용) */
        if (shot) {
            FILE *sf = fopen(shot, "wb");
            if (sf) {
                fprintf(sf, "P6\n%d %d\n255\n", W, H);
                for (int q = 0; q < W * H; q++) {
                    unsigned char px[3] = {(unsigned char)(fb[q] >> 16), (unsigned char)(fb[q] >> 8),
                                           (unsigned char)fb[q]};
                    fwrite(px, 1, 3, sf);
                }
                fclose(sf);
            }
        }
        memReport("첫 화면");
        double a = nowMs();
        const char *s = "var int call 점수 = 0; // 한글 시험\n";
        for (int k = 0; k < 200; k++) {
            typeText(s, strlen(s));
            flush();
        }
        XSYNC();
        printf("[time] 줄 넣기 200 번: 한 번에 %.3f ms\n", (nowMs() - a) / 200);
        a = nowMs();
        for (int k = 0; k < 500; k++) {
            typeText("x", 1);
            flush();
        }
        XSYNC();
        printf("[time] 글자 하나 넣기: 한 번에 %.3f ms\n", (nowMs() - a) / 500);
        a = nowMs();
        for (int k = 0; k < 500; k++) {
            key(XK_BackSpace, 0, NULL, 0);
            flush();
        }
        XSYNC();
        printf("[time] 글자 하나 지우기: 한 번에 %.3f ms\n", (nowMs() - a) / 500);
        a = nowMs();
        for (int k = 0; k < 100; k++) {
            key(k < 50 ? XK_Page_Down : XK_Page_Up, 0, NULL, 0);
            flush();
        }
        XSYNC();
        printf("[time] 한 화면 넘기기: 한 번에 %.3f ms\n", (nowMs() - a) / 100);
        a = nowMs();
        for (int k = 0; k < 50; k++) {
            paintAll();
            flush();
        }
        XSYNC();
        printf("[time] 창 전체 다시 그리기: 한 번에 %.3f ms\n", (nowMs() - a) / 50);
        { /* 글자 파일이면 무엇이든 열림 · 저장해도 줄 끝 · 머리표 그대로 · 글자가 아닌 것은 열지 않음 */

            const struct {
                const char *nm, *b;
                int n, open;
            } F[] = {{"note.log2", "a\r\nb\r\n", 6, 1},
                     {"noext", "k = 1\n", 6, 1},
                     {"bom.conf", "\xEF\xBB\xBFx\ny", 6, 1},
                     {"old.nfo", "\xE9 old\r\n", 7, 1},
                     {"bin.dat", "\x01\0\x02\0", 4, 0}};

            char dir[] = "/tmp/jbdev-textXXXXXX";
            int ok = mkdtemp(dir) != NULL;
            for (int q = 0; q < 5 && ok; q++) {
                char fp[80];
                snprintf(fp, sizeof fp, "%s/%s", dir, F[q].nm);
                FILE *f = fopen(fp, "wb");
                if (!f) {
                    ok = 0;
                    break;
                }
                fwrite(F[q].b, 1, (size_t)F[q].n, f);
                fclose(f);
                int nd = NDOC;
                openDoc(fp);
                int op = NDOC > nd;
                if (op != F[q].open) {
                    ok = 0;
                    printf("[text] %s open=%d\n", F[q].nm, op);
                }
                if (op) {
                    bsave();
                    char r[64];
                    f = fopen(fp, "rb");
                    size_t m = f ? fread(r, 1, sizeof r, f) : 0;
                    if (f) fclose(f);
                    if (m != (size_t)F[q].n || memcmp(r, F[q].b, m)) {
                        ok = 0;
                        printf("[text] %s save n=%zu\n", F[q].nm, m);
                    }
                    closeDoc(CURD);
                }
                unlink(fp);
            }
            rmdir(dir);
            printf("[text] anytext ok=%d\n", ok);
        }
        printf("[info] 줄 %d · 글자 그림 캐시 %d 개 · 트리 %d 개 · 칸 %d px · 줄 높이 %d px\n", B.nl, GCN, NTN, CW, LH);
        memReport("시험 끝");
        return 0;
    }
    while (running) {
        if (WL) {
            wdDispatchPending(WD);
            if (WLQUIT) running = 0;
        } else
            while (XPending(dpy)) {
                XEvent ev;
                XNextEvent(dpy, &ev);
                if (XFilterEvent(&ev, None)) continue;
                switch (ev.type) {
                    case Expose: damage(ev.xexpose.x, ev.xexpose.y, ev.xexpose.width, ev.xexpose.height); break;
                    case ConfigureNotify:
                        if (ev.xconfigure.width != W || ev.xconfigure.height != H) {
                            fbMake(ev.xconfigure.width, ev.xconfigure.height);
                            paintAll();
                        }
                        break;
                    case ClientMessage:
                        if ((Atom)ev.xclient.data.l[0] == aDelete) running = 0;
                        break;
                    case FocusIn:
                        if (ev.xfocus.mode == NotifyNormal) evFocus(1);
                        else if (xic) XSetICFocus(xic);
                        break;
                    case FocusOut: evFocus(0); break;
                    case ButtonPress: evButtonPress(&ev.xbutton); break;
                    case ButtonRelease: evButtonRelease(&ev.xbutton); break;
                    case LeaveNotify: evLeave(); break;
                    case MotionNotify:
                        while (XCheckTypedWindowEvent(dpy, win, MotionNotify, &ev)) {
                        } /* 쌓인 움직임은 마지막 것만 */
                        evMotion(ev.xmotion.x, ev.xmotion.y, ev.xmotion.state);
                        break;
                    case SelectionRequest: clipServe(&ev.xselectionrequest); break;
                    case SelectionNotify: clipPasteGot(&ev.xselection); break;
                    case SelectionClear: break;
                    case KeyPress: {
                        char buf[64];
                        KeySym ks = 0;
                        Status st = 0;
                        int n;
                        if (xic) n = Xutf8LookupString(xic, &ev.xkey, buf, sizeof buf - 1, &ks, &st);
                        else n = XLookupString(&ev.xkey, buf, sizeof buf - 1, &ks, NULL);
                        if (xic && st == XBufferOverflow) n = 0;
                        if (xic && st == XLookupChars) ks = 0;
                        if (getenv("JBDEV_KEYLOG"))
                            fprintf(stderr, "[key] ks=%s st=%x n=%d status=%d text=%.*s\n",
                                    ks ? XKeysymToString(ks) : "-", ev.xkey.state, n, (int)st, n > 0 ? n : 0, buf);
                        evKey(ks, ev.xkey.state, buf, n);
                        break;
                    }
                }
            }
        plTick();
        if (!tFirst) {
            paintAll();
            flush();
            tFirst = nowMs() - t0;
        }
        flush();
        /* 잠: 커서 깜박임 (0.53 초) 까지만 · 그 사이에 X 이벤트나 게임 출력이 오면 바로 깸 */
        if (LINTDUE && nowMs() >= LINTDUE && !LINTPID) lintStart();
        autosaveTick();
        if (LINTPID && nowMs() - LINTSTART > 10000) {
            kill(LINTPID, SIGKILL);
            lintDone(1);
        } /* 10 초 넘으면 버림 */
        double left = blinkAt + 530 - nowMs();
        if (LINTDUE && LINTDUE - nowMs() < left) left = LINTDUE - nowMs();
        if (ASAT && AUTOSAVE && ASAT - nowMs() < left) left = ASAT - nowMs();
        {
            double tl = plTimerLeft();
            if (tl < left) left = tl;
        }
        if (WL) {
            double tl = wlTimerLeft();
            if (tl < left) left = tl;
        }
        if (left < 0) left = 0;
        fd_set rs;
        FD_ZERO(&rs);
        FD_SET(fd, &rs);
        int mx = fd;
        if (RUNFD >= 0) {
            FD_SET(RUNFD, &rs);
            if (RUNFD > mx) mx = RUNFD;
        }
        if (LINTFD >= 0) {
            FD_SET(LINTFD, &rs);
            if (LINTFD > mx) mx = LINTFD;
        }
        plSpawnFds(&rs, &mx);
        if (plSpawnAny() && left > 50) left = 50;
        struct timeval tv = {(long)(left / 1000), (long)((long)left % 1000) * 1000};
        if (WL) {
            while (wdPrepareRead(WD) != 0) wdDispatchPending(WD);
            flush();
            wdFlush(WD);
        } else if (XPending(dpy)) continue;
        int r = select(mx + 1, &rs, NULL, NULL, &tv);
        if (WL) {
            if (r > 0 && FD_ISSET(fd, &rs)) wdReadEvents(WD);
            else wdCancelRead(WD);
            wlTimerRun();
        }
        if (r > 0 && RUNFD >= 0 && FD_ISSET(RUNFD, &rs)) runRead();
        if (r > 0 && LINTFD >= 0 && FD_ISSET(LINTFD, &rs)) lintRead();
        plSpawnRead(r > 0 ? &rs : NULL);
        plTimerRun();
        if (r == 0 && CURD >= 0 && !CVDOC && nowMs() - blinkAt >= 529) {
            BLINK = !BLINK;
            blinkAt = nowMs();
            redrawLines(lineOf(CUR), lineOf(CUR));
        }
    }
    plStopAllL();
    if (RUNPID) kill(RUNPID, SIGTERM);
    if (LINTPID) kill(LINTPID, SIGKILL);
    docOut();
    for (int i = 0; i < NDOC; i++)
        if (DOCS[i].mod) fprintf(stderr, "저장하지 않은 바뀐 내용이 있습니다: %s\n", DOCS[i].path);
    return 0;
}
