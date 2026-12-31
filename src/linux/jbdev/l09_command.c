/* l09_command.c — 명령 · 설정 파일 · 프로젝트
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void cmdRun_(int c) {
    if (plCmdRun(c)) return;
    switch (c) {
        case C_NEWFILE:
            inOpen(C_NEWFILE, "새 파일", ".jb");
            INCUR = 0;
            inPaint();
            return;
        case C_NEWDIR: inOpen(C_NEWDIR, "새 폴더", ""); return;
        case C_RENAME:
            if (TREESEL >= 0 && !TN[TREESEL].doc)
                inOpen(C_RENAME, "이름·이동 (/ 가 있으면 프로젝트 기준 경로로 옮김)", TN[TREESEL].name);
            return;
        case C_DELETE:
            if (TREESEL >= 0 && !TN[TREESEL].doc) {
                const char *pth = TN[TREESEL].path;
                for (int i = 0; i < NDOC; i++) {
                    const char *dp = i == CURD ? PATH : DOCS[i].path;
                    size_t pn = strlen(pth);
                    if (dp && !strncmp(dp, pth, pn) && (dp[pn] == 0 || dp[pn] == '/') &&
                        (i == CURD ? MODIFIED : DOCS[i].mod)) {
                        logf_("⚠ 저장하지 않은 탭이 있어 지우지 않았습니다: %s", baseName(dp));
                        return;
                    }
                }
                for (int i = NDOC - 1; i >= 0; i--) {
                    const char *dp = i == CURD ? PATH : DOCS[i].path;
                    size_t pn = strlen(pth);
                    if (dp && !strncmp(dp, pth, pn) && (dp[pn] == 0 || dp[pn] == '/')) closeDoc(i);
                }
                char keep[4096];
                snprintf(keep, sizeof keep, "%s", pth);
                trashPut(keep);
                treeReload();
                paintAll();
            }
            return;
        case C_REFRESH:
            treeReload();
            paintAll();
            return;
        case C_SAVE: key(XK_s, ControlMask, NULL, 0); return;
        case C_CLOSETAB:
            if (CURD >= 0) closeDoc(CURD);
            return;
        case C_REOPEN:
            if (NCLOSED) openDoc(CLOSED[--NCLOSED]);
            return;
        case C_CHECK: runStart(1); return;
        case C_CONSOLE: menuOpen(8, MENUX, MENUY); return;
        case C_CNDECK:
        case C_CNNRO:
        case C_CNPSW:
        case C_CNPXB:
        case C_CNPPS: {
            static const char *A[5][4] = {{"deck"},
                                          {"switch"},
                                          {"port", "--console", "switch"},
                                          {"port", "--console", "xbox"},
                                          {"port", "--console", "ps"}};
            BUILDARG = A[c - C_CNDECK];
            runStart(1);
            BUILDARG = NULL;
            return;
        }
        case C_EXPLORE: {
            const char *av[] = {"xdg-open", PROJDIR, NULL};
            spawnDetached(NULL, av);
            return;
        }
        case C_SHELL: shellOpen(); return;
        case C_NEWPROJ: inOpen(C_NEWPROJ, "새 프로젝트 폴더 (이름을 적으십시오 · ~/JawBreaker 아래)", ""); return;
        case C_OPENDIR: openFolderAsk(); return;
        case C_CLOSEPROJ: projClose(); return;
        case C_EXIT: {
            if (WL) {
                WLQUIT = 1;
                return;
            }
            XEvent ev = {0};
            ev.xclient.type = ClientMessage;
            ev.xclient.window = win;
            ev.xclient.format = 32;
            ev.xclient.data.l[0] = (long)aDelete;
            XSendEvent(dpy, win, False, 0, &ev);
            return;
        }
        case C_UNDO: undoRedo(0); return;
        case C_REDO: undoRedo(1); return;
        case C_CUT: key(XK_x, ControlMask, NULL, 0); return;
        case C_COPY: key(XK_c, ControlMask, NULL, 0); return;
        case C_PASTE: key(XK_v, ControlMask, NULL, 0); return;
        case C_SELALL: key(XK_a, ControlMask, NULL, 0); return;
        case C_FIND: inOpen(C_FIND, "찾기 (F3 = 다음)", FINDTXT); return;
        case C_FINDNEXT:
            snprintf(INTEXT, sizeof INTEXT, "%s", FINDTXT);
            findNext();
            return;
        case C_GOTO: {
            char t[64];
            snprintf(t, sizeof t, "%d", lineOf(CUR) + 1);
            inOpen(C_GOTO, "줄로 이동", t);
            snprintf(INHINT, sizeof INHINT, "줄 번호 (1 ~ %d)", B.nl);
            INHINT[0] = 0;
            return;
        }
        case C_DUP: {
            size_t a, b;
            lineRange(&a, &b);
            char *t = bcopy_(a, b);
            size_t n = b - a;
            int nl = n && t[n - 1] == '\n';
            char *o = xmalloc(2 * n + 2);
            size_t on = 0;
            memcpy(o, t, n);
            on = n;
            if (!nl) o[on++] = '\n';
            memcpy(o + on, t, n);
            on += n;
            replaceRange(a, b, o, on, CUR + n + (nl ? 0 : 1));
            free(t);
            free(o);
            return;
        }
        case C_DELLN: {
            size_t a, b;
            lineRange(&a, &b);
            if (b == blen() && a > 0 && b > a && bat(b - 1) != '\n') a--;
            replaceRange(a, b, "", 0, a);
            return;
        }
        case C_UP: moveLine(-1); return;
        case C_DOWN: moveLine(1); return;
        case C_COMMENT: eachLine(0); return;
        case C_INDENT: eachLine(1); return;
        case C_OUTDENT: eachLine(2); return;
        case C_ZIN: zoomSet(ZOOM + 10); return;
        case C_ZOUT: zoomSet(ZOOM - 10); return;
        case C_ZRESET: zoomSet(100); return;
        case C_TH0:
        case C_TH1:
        case C_TH2:
            THEME = c - C_TH0;
            PTHEME = -1;
            THEMEFIRE = 1;
            themeApply(THEME);
            settingsSave();
            if (!WL) {
                XSetWindowAttributes wa = {0};
                wa.background_pixel = TH.bg;
                XChangeWindowAttributes(dpy, win, CWBackPixel, &wa);
            }
            for (int i = 0; i < NLOG; i++) {
                const char *t = LOGL[i].s;
                LOGL[i].col = !strncmp(t, "✖", 3)   ? SY.red
                              : !strncmp(t, "⚠", 3) ? SY.orange
                              : t[0] == '[' || !strncmp(t, "▶", 3) || !strncmp(t, "■", 3) || !strncmp(t, "✔", 3)
                                  ? SY.mint
                                  : SY.code;
            }
            paintAll();
            return;
        case C_VPROJ:
            EXPL = !EXPL;
            paintAll();
            return;
        case C_VLOG:
            LOGV = !LOGV;
            paintAll();
            return;
    }
    if (c >= C_REC0 && c < C_REC0 + 12) {
        char d[4096];
        snprintf(d, sizeof d, "%s", RECENT[c - C_REC0]);
        projSwitch(d);
        return;
    }
    if (c >= C_AS0 && c < C_AS0 + 5) {
        static const int ASV[5] = {0, 1, 2, 5, 10};
        AUTOSAVE = ASV[c - C_AS0];
        ASAT = nowMs() + AUTOSAVE * 60000.0;
        settingsSave();
        logf_("[jbdev] 자동 저장: %s", AUTOSAVE ? "켬" : "끔");
        return;
    }
    if (c >= C_LANG0 && c < C_LANG0 + 5) {
        static const char *LC[5] = {"ko", "en", "ja", "zh-CN", "zh-TW"};
        LANGC = LC[c - C_LANG0];
        ACLOADED = 0;
        free(ACBUF);
        ACBUF = NULL;
        free(ACI);
        ACI = NULL;
        NACI = 0;
        settingsSave();
        treeReload();
        paintAll();
    }
}

/* ================= 시작 창 · 최근 프로젝트 · 자동 저장 (Windows 와 같은 모양 · 같은 파일 이름) ================= */
#ifndef JDH_VERSION
#define JDH_VERSION "0.10.1"
#endif
static void cfgPath(char *p, size_t n, const char *name) {
    const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
    if (x && *x) {
        mkdir(x, 0755);
        snprintf(p, n, "%s/jdh", x);
    } else if (h) {
        char d[4096];
        snprintf(d, sizeof d, "%s/.config", h);
        mkdir(d, 0755);
        snprintf(p, n, "%s/.config/jdh", h);
    } else snprintf(p, n, "/tmp");
    mkdir(p, 0755);
    size_t L = strlen(p);
    snprintf(p + L, n - L, "/%s", name);
}

static void recentLoad(
    void) { /* ~/.config/jdh/dev-recent.txt · 12 개 (Windows %APPDATA%\JDH\dev-recent.txt 와 같은 꼴) */
    NRECENT = 0;
    char p[4200];
    cfgPath(p, sizeof p, "dev-recent.txt");
    FILE *f = fopen(p, "r");
    if (!f) return;
    char ln[4096];
    while (NRECENT < 12 && fgets(ln, sizeof ln, f)) {
        ln[strcspn(ln, "\r\n")] = 0;
        struct stat st;
        if (*ln && stat(ln, &st) == 0 && S_ISDIR(st.st_mode)) snprintf(RECENT[NRECENT++], sizeof RECENT[0], "%s", ln);
    }
    fclose(f);
}

static void recentSave(void) {
    char p[4200];
    cfgPath(p, sizeof p, "dev-recent.txt");
    FILE *f = fopen(p, "w");
    if (!f) return;
    for (int i = 0; i < NRECENT; i++) fprintf(f, "%s\n", RECENT[i]);
    fclose(f);
}

static void recentAdd(const char *dir) {
    recentLoad();
    int k = 0;
    for (; k < NRECENT; k++)
        if (!strcmp(RECENT[k], dir)) break;
    if (k == NRECENT && NRECENT < 12) {
        NRECENT++;
    }
    if (k >= NRECENT) k = NRECENT - 1;
    for (int i = k; i > 0; i--) memcpy(RECENT[i], RECENT[i - 1], sizeof RECENT[0]);
    snprintf(RECENT[0], sizeof RECENT[0], "%s", dir);
    recentSave();
}

static int isServerProj(const char *dir) {
    char p[4200];
    snprintf(p, sizeof p, "%s/serverSettings.json", dir);
    return access(p, F_OK) == 0;
}

static void projNameOf(const char *dir, char *out, size_t n) {
    char p[4200];
    snprintf(p, sizeof p, "%s/project.jbs", dir);
    FILE *f = fopen(p, "r");
    out[0] = 0;
    if (f) {
        char ln[1024];
        while (fgets(ln, sizeof ln, f)) {
            char *e = strchr(ln, '=');
            if (!strncmp(ln, "name", 4) && e) {
                e++;
                while (*e == ' ') e++;
                e[strcspn(e, "\r\n")] = 0;
                snprintf(out, n, "%s", e);
            }
        }
        fclose(f);
    }
    if (!out[0]) snprintf(out, n, "%s", baseName(dir));
}

static void paintWelcome(void) { /* 왼쪽: 로고 · 판 · 프로젝트 / 서버 · 설정 — 오른쪽: 새 프로젝트 · 열기 · 최근 목록 */
    NHIT = 0;
    int sw = US(230);
    fill(0, 0, W, H, TH.bg);
    fill(0, 0, sw, H, TH.panel);
    int lR = US(12);
    for (int yy = -lR; yy <= lR; yy++)
        for (int xx = -lR; xx <= lR; xx++) {
            double r = __builtin_sqrt((double)(xx * xx + yy * yy)) * 100.0 / UIS;
            if (r >= 9.5 && r <= 12 && !(xx > 0 && yy < 0 && xx > -yy / 2))
                fill(US(42) + xx, US(40) + yy, US(1), US(1), TH.dim);
        }
    drawText(FT_BOLD, US(66), US(22), US(20), "JawBreaker Dev.", TH.text);
    drawText(FT_UI, US(66), US(40), US(18), "Linux · JDH " JDH_VERSION, TH.dim);
    static const char *TABS[2] = {"프로젝트", "서버"};
    for (int k = 0; k < 2; k++) {
        int y = US(80) + k * US(34);
        if (WTAB == k) roundRect(US(10), y, sw - US(20), US(30), US(5), TH.panel2);
        else if (HOVER == HB_WTAB && HOVERARG == k)
            roundRect(US(10), y, sw - US(20), US(30), US(5), mixT(TH.panel, TH.panel2, 128));
        drawText(FT_UI, US(22), y, US(30), TABS[k], WTAB == k ? TH.text : TH.dim);
        hit(US(10), y, sw - US(20), US(30), HB_WTAB, k);
    }
    {
        int y = H - US(70);
        int gR = US(6);
        for (int yy = -gR; yy <= gR; yy++)
            for (int xx = -gR; xx <= gR; xx++) {
                double r = __builtin_sqrt((double)(xx * xx + yy * yy)) * 100.0 / UIS,
                       an = __builtin_atan2((double)yy, (double)xx);
                if ((r >= 2.5 && r <= 4.5) || (__builtin_cos(an * 8) > 0.3 && r > 4 && r <= 6))
                    fill(US(28) + xx, y + US(11) + yy, US(1), US(1), TH.dim);
            }
        drawText(FT_UI, US(44), y, US(22), "설정", HOVER == HB_SET ? TH.text : TH.dim);
        hit(US(10), y, US(120), US(22), HB_SET, 0);
        drawText(FT_UI, US(44), H - US(36), US(20), "Snacks Found.", TH.dim);
    }
    static const char *BT[2] = {"새 프로젝트", "열기"};
    int bx = W - US(24);
    for (int k = 1; k >= 0; k--) {
        int bw = US(136), id = k ? HB_WOPEN : HB_WNEW;
        bx -= bw;
        roundRect(bx, US(24), bw, US(30), US(4), TH.deep);
        roundRect(bx + US(1), US(25), bw - US(2), US(28), US(3), HOVER == id ? TH.panel2 : TH.bg);
        drawText(FT_UI, bx + (bw - textW(FT_UI, BT[k])) / 2, US(24), US(30), BT[k], TH.text);
        hit(bx, US(24), bw, US(30), id, 0);
        bx -= US(8);
    }
    recentLoad();
    int y = US(84), nv = 0;
    for (int i = 0; i < NRECENT; i++) {
        if (isServerProj(RECENT[i]) != WTAB) continue;
        nv++;
        char nm[256];
        projNameOf(RECENT[i], nm, sizeof nm);
        if (HOVER == HB_WREC && HOVERARG == i)
            roundRect(sw + US(16), y - US(4), W - sw - US(40), US(52), US(5), TH.panel);
        roundRect(sw + US(24), y + US(4), US(32), US(32), US(4), TH.deep);
        char ini[8] = {0};
        size_t q = 0;
        u8next(nm, strlen(nm), &q);
        memcpy(ini, nm, q < 7 ? q : 7);
        for (char *c = ini; *c; c++)
            if (*c >= 'a' && *c <= 'z') *c -= 32;
        drawText(FT_BOLD, sw + US(24) + (US(32) - textW(FT_BOLD, ini)) / 2, y + US(4), US(32), ini, TH.text);
        drawText(FT_BOLD, sw + US(68), y + US(2), US(20), nm, TH.text);
        drawText(FT_UI, sw + US(68), y + US(22), US(18), RECENT[i], TH.dim);
        hit(sw + US(16), y - US(4), W - sw - US(40), US(52), HB_WREC, i);
        y += US(56);
    }
    if (!nv)
        drawText(FT_UI, sw + US(24), y, US(22),
                 WTAB ? "최근 서버 프로젝트가 없습니다 — 새 프로젝트에서 새 서버를 고르십시오."
                      : "최근 프로젝트가 없습니다 — 새 프로젝트를 만들거나 폴더를 여십시오.",
                 TH.dim);
    damage(0, 0, W, H);
}

static void projOpen(const char *arg);
static char *findMain(const char *arg);

static int anyModified(void) {
    for (int i = 0; i < NDOC; i++)
        if (i == CURD ? MODIFIED : DOCS[i].mod) return 1;
    return 0;
}

static void projReset(void) {
    while (NDOC) closeDoc(NDOC - 1);
    free(PROJDIR);
    PROJDIR = NULL;
    free(PROJNAME);
    PROJNAME = NULL;
    for (int i = 0; i < NTN; i++) {
        free(TN[i].name);
        free(TN[i].path);
    }
    NTN = 0;
    TREESEL = -1;
    NCLOSED = 0;
}

static void projClose(void) {
    if (anyModified()) {
        logf_("⚠ 저장하지 않은 탭이 있어 프로젝트를 닫지 않았습니다 (Ctrl+S 로 저장한 뒤 닫으십시오)");
        return;
    }
    projReset();
    WELCOME = 1;
    title();
    paintAll();
}

static void projSwitch(const char *dir) {
    if (anyModified()) {
        logf_("⚠ 저장하지 않은 탭이 있어 다른 프로젝트를 열지 않았습니다");
        return;
    }
    char d[4096];
    snprintf(d, sizeof d, "%s", dir);
    projReset();
    WELCOME = 0;
    projOpen(d);
    recentAdd(PROJDIR);
    char *m = findMain(PROJDIR);
    struct stat st;
    if (m && stat(m, &st) == 0) openDoc(m);
    free(m);
    logf_("[jbdev] 프로젝트 %s", PROJDIR);
    title();
    paintAll();
}

/* ~/JawBreaker/<이름> — jdh new project 가 있으면 그것 (같은 틀) · 없으면 project.jbs + main.jb */
static void newProject(const char *name) {
    const char *h = getenv("HOME");
    char base[4096];
    snprintf(base, sizeof base, "%s/JawBreaker", h ? h : "/tmp");
    mkdir(base, 0755);
    char dir[8300];
    snprintf(dir, sizeof dir, "%s/%s", base, name);
    if (access(dir, F_OK) == 0) {
        logf_("✖ 이미 있는 이름입니다: %s", dir);
        return;
    }
    int ok = 0;
    if (JDHBIN[0]) {
        pid_t pid = fork();
        if (pid == 0) {
            int nul = open("/dev/null", O_RDWR);
            if (nul >= 0) {
                dup2(nul, 0);
                dup2(nul, 1);
                dup2(nul, 2);
            }
            if (chdir(base)) _exit(1);
            execlp(JDHBIN, JDHBIN, "new", "project", name, (char *)NULL);
            _exit(127);
        }
        int st = 0;
        if (pid > 0) waitpid(pid, &st, 0);
        ok = pid > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0 && access(dir, F_OK) == 0;
    }
    if (!ok) {
        if (mkdir(dir, 0755) && errno != EEXIST) {
            logf_("✖ 폴더를 만들지 못했습니다: %s (%s)", dir, strerror(errno));
            return;
        }
        char pth[8400];
        snprintf(pth, sizeof pth, "%s/project.jbs", dir);
        FILE *f = fopen(pth, "w");
        if (f) {
            fprintf(f, "jbs 1\nname = %s\nmain = main.jb\n", name);
            fclose(f);
        }
        snprintf(pth, sizeof pth, "%s/main.jb", dir);
        f = fopen(pth, "w");
        if (f) {
            fprintf(f, "Use jawbreaker call jaw;\n\nrun{\n    print(\"Hello, %s\");\n}\n", name);
            fclose(f);
        }
    }
    projSwitch(dir);
}

static void openFolderAsk(void) { /* zenity 가 있으면 폴더 고르기 창 · 없으면 경로를 적음 */
    if (system("command -v zenity >/dev/null 2>&1") == 0) {
        FILE *pp = popen(
            "zenity --file-selection --directory --title='Jawbreaker 프로젝트 폴더를 고르십시오 (project.jbs 가 있는 곳)' 2>/dev/null",
            "r");
        if (pp) {
            char ln[4096] = "";
            if (fgets(ln, sizeof ln, pp)) ln[strcspn(ln, "\r\n")] = 0;
            pclose(pp);
            if (*ln) projSwitch(ln);
            return;
        }
    }
    inOpen(C_OPENDIR, "폴더 열기 — Jawbreaker 프로젝트 폴더 (project.jbs 가 있는 곳)", "~/");
}

static void autosaveTick(void) { /* 정한 분마다 · 고친 탭 중 검사 오류가 없는 것만 (Windows 와 같음) */
    if (!AUTOSAVE || CURD < 0) return;
    if (!ASAT) {
        ASAT = nowMs() + AUTOSAVE * 60000.0;
        return;
    }
    if (nowMs() < ASAT) return;
    ASAT = nowMs() + AUTOSAVE * 60000.0;
    int n = 0, k0 = CURD;
    docOut();
    for (int i = 0; i < NDOC; i++) {
        Doc *d = &DOCS[i];
        if (!d->mod || d->ro || (d->lintLn > 0 && d->lintVer == d->ver)) continue;
        docIn(i);
        if (bsave()) n++;
        docOut();
    }
    docIn(k0);
    if (n) {
        logf_("[jbdev] 자동 저장했습니다 (파일 %d개)", n);
        title();
        paintTabs();
        paintTree();
    }
}
