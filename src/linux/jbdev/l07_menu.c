/* l07_menu.c — 메뉴 · 입력 창
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 메뉴 · 입력 칸 · 명령 (Windows 와 같은 차례 · 같은 이름) ================= */
enum {
    C_NONE,
    C_NEWFILE,
    C_NEWDIR,
    C_SAVE,
    C_CLOSETAB,
    C_REOPEN,
    C_CLOSEPROJ,
    C_CHECK,
    C_EXPLORE,
    C_EXIT,
    C_UNDO,
    C_REDO,
    C_CUT,
    C_COPY,
    C_PASTE,
    C_SELALL,
    C_FIND,
    C_FINDNEXT,
    C_GOTO,
    C_DUP,
    C_DELLN,
    C_UP,
    C_DOWN,
    C_COMMENT,
    C_INDENT,
    C_OUTDENT,
    C_ZIN,
    C_ZOUT,
    C_ZRESET,
    C_TH0,
    C_TH1,
    C_TH2,
    C_VPROJ,
    C_VLOG,
    C_RENAME,
    C_DELETE,
    C_REFRESH,
    C_SHELL,
    C_NEWPROJ,
    C_OPENDIR,
    C_CONSOLE,
    C_CNDECK,
    C_CNNRO,
    C_CNPSW,
    C_CNPXB,
    C_CNPPS,
    C_REC0 = 100,
    C_AS0 = 150,
    C_LANG0 = 200
};

static void newProject(const char *name);
static void openFolderAsk(void);
static void projClose(void);
static void projSwitch(const char *dir);
static void recentLoad(void);
static void settingsSave(void);
static int NRECENT, AUTOSAVE = 2;
static char RECENT[12][4096];
static double ASAT;

typedef struct {
    const char *label, *keys;
    int cmd, check, off, sep;
} MItem;

static MItem MI[96];
static int NMI, MENUON = -1, MENUX, MENUY, MENUW, MENUHOV = -1;
#define MENU_RH US(28)

static void mi(const char *l, const char *k, int cmd, int check, int off) {
    if (menuHidden(cmd)) return;
    if (NMI < 96) MI[NMI++] = (MItem){l, k, cmd, check, off, 0};
}

static void msep(void) {
    if (NMI < 96) MI[NMI++] = (MItem){"", "", 0, 0, 1, 1};
}

static int THEME, ZOOM = 100;

static void menuBuild(int i) {
    NMI = 0;
    int p = PROJDIR != NULL, doc = CURD >= 0;
    if (i == 0) { /* 파일 */
        mi("새 파일", "Ctrl+N", C_NEWFILE, 0, !p);
        mi("새 프로젝트", "Ctrl+Shift+N", C_NEWPROJ, 0, 0);
        mi("폴더 열기", "Ctrl+O", C_OPENDIR, 0, 0);
        mi("새 폴더", "", C_NEWDIR, 0, !p);
        msep();
        mi("저장", "Ctrl+S", C_SAVE, 0, !doc || RO);
        mi("탭 닫기", "Ctrl+W", C_CLOSETAB, 0, !doc);
        mi("닫은 탭 다시 열기", "Ctrl+Shift+T", C_REOPEN, 0, !NCLOSED);
        mi("프로젝트 닫기", "", C_CLOSEPROJ, 0, !p);
        msep();
        mi("검사", "F7", C_CHECK, 0, !p || RUNPID);
        mi("콘솔로 변환 …", "", C_CONSOLE, 0, !p || RUNPID);
        msep();
        mi("탐색기에서 열기", "", C_EXPLORE, 0, !p);
        mi("셸 열기", "", C_SHELL, 0, !p);
        msep();
        mi("끝내기", "Alt+F4", C_EXIT, 0, 0);
    } else if (i == 1) { /* 편집 */
        mi("되돌리기", "Ctrl+Z", C_UNDO, 0, !doc || RO || UNPOS <= 0);
        mi("다시 실행", "Ctrl+Y", C_REDO, 0, !doc || RO || UNPOS >= NUN);
        msep();
        mi("잘라내기", "Ctrl+X", C_CUT, 0, !doc || RO);
        mi("복사", "Ctrl+C", C_COPY, 0, !doc);
        mi("붙여넣기", "Ctrl+V", C_PASTE, 0, !doc || RO);
        mi("모두 선택", "Ctrl+A", C_SELALL, 0, !doc);
        msep();
        mi("찾기", "Ctrl+F", C_FIND, 0, !doc);
        mi("줄로 이동", "Ctrl+G", C_GOTO, 0, !doc);
        msep();
        mi("줄 복제", "Ctrl+D", C_DUP, 0, !doc || RO);
        mi("줄 삭제", "Ctrl+Shift+K", C_DELLN, 0, !doc || RO);
        mi("줄 위로", "Alt+↑", C_UP, 0, !doc || RO);
        mi("줄 아래로", "Alt+↓", C_DOWN, 0, !doc || RO);
        mi("주석 켜기/끄기", "Ctrl+/", C_COMMENT, 0, !doc || RO);
        mi("들여쓰기", "Tab", C_INDENT, 0, !doc || RO);
        mi("내어쓰기", "Shift+Tab", C_OUTDENT, 0, !doc || RO);
    } else if (i == 2) { /* 보기 */
        mi("글자 크게", "Ctrl+=", C_ZIN, 0, 0);
        mi("글자 작게", "Ctrl+-", C_ZOUT, 0, 0);
        mi("원래 크기", "Ctrl+0", C_ZRESET, 0, ZOOM == 100);
        msep();
        mi("기본 테마", "", C_TH0, THEME == 0, 0);
        mi("다크 테마", "", C_TH1, THEME == 1, 0);
        mi("라이트 테마", "", C_TH2, THEME == 2, 0);
        plMenuThemes();
        msep();
        mi("프로젝트 창", "Alt+1", C_VPROJ, EXPL, 0);
        mi("디버그 로그", "Alt+4", C_VLOG, LOGV, 0);
    } else if (i == 3) { /* 설정 (리눅스판: 언어 · 테마) */
        static const char *LN[5] = {"한국어", "English", "日本語", "简体中文", "繁體中文"},
                          *LC[5] = {"ko", "en", "ja", "zh-CN", "zh-TW"};
        for (int k = 0; k < 5; k++) mi(LN[k], "", C_LANG0 + k, !strcmp(LANGC, LC[k]), 0);
        msep();
        mi("기본 테마", "", C_TH0, THEME == 0, 0);
        mi("다크 테마", "", C_TH1, THEME == 1, 0);
        mi("라이트 테마", "", C_TH2, THEME == 2, 0);
        msep();
        static const char *AS[5] = {"자동 저장 끔", "자동 저장 1 분", "자동 저장 2 분", "자동 저장 5 분",
                                    "자동 저장 10 분"};
        static const int ASV[5] = {0, 1, 2, 5, 10};
        for (int k = 0; k < 5; k++) mi(AS[k], "", C_AS0 + k, AUTOSAVE == ASV[k], 0);
        plMenuSettings(); /* 플러그인 켜기 · 표시 설정 · 플러그인 설정 단추 */
    } else if (i == 8) { /* 콘솔로 변환 (jdh build deck · switch · port) */
        mi("스팀 덱 (.zip)", "", C_CNDECK, 0, !p || RUNPID);
        mi("닌텐도 스위치 홈브루 (.nro) — 개조한 본체용 · 판매 불가", "", C_CNNRO, 0, !p || RUNPID);
        msep();
        mi("정식 이식용 소스 — 닌텐도 스위치 · 스위치 2", "", C_CNPSW, 0, !p || RUNPID);
        mi("정식 이식용 소스 — 엑스박스", "", C_CNPXB, 0, !p || RUNPID);
        mi("정식 이식용 소스 — 플레이스테이션", "", C_CNPPS, 0, !p || RUNPID);
    } else if (i == 6) { /* 플러그인 명령 */
        plMenuCmds();
    } else if (i == 7) { /* 플러그인이 띄운 작은 메뉴 (uMenu) */
        plMenuPopup();
    } else if (i == 5) { /* 프로젝트 배지: 최근 프로젝트 · 새 프로젝트 · 폴더 열기 · 닫기 */
        recentLoad();
        for (int k = 0; k < NRECENT && k < 8; k++)
            mi(RECENT[k], "", C_REC0 + k, PROJDIR && !strcmp(PROJDIR, RECENT[k]), 0);
        if (NRECENT) msep();
        mi("새 프로젝트", "Ctrl+Shift+N", C_NEWPROJ, 0, 0);
        mi("폴더 열기", "Ctrl+O", C_OPENDIR, 0, 0);
        mi("프로젝트 닫기", "", C_CLOSEPROJ, 0, !p);
    } else { /* 프로젝트 창 ⋯ */
        mi("새 파일", "", C_NEWFILE, 0, !p);
        mi("새 폴더", "", C_NEWDIR, 0, !p);
        mi("이름·이동", "", C_RENAME, 0, TREESEL < 0);
        mi("지우기 (휴지통)", "", C_DELETE, 0, TREESEL < 0);
        msep();
        mi("새로 고침", "", C_REFRESH, 0, !p);
        mi("탐색기에서 열기", "", C_EXPLORE, 0, !p);
    }
}

static void menuPaint(void) {
    if (MENUON < 0 || !fb) return;
    int h = US(8);
    for (int k = 0; k < NMI; k++) h += MI[k].sep ? US(9) : MENU_RH;
    MENUW = 0;
    for (int k = 0; k < NMI; k++) {
        int w = US(40) + textW(FT_UI, MI[k].label) + US(40) + textW(FT_UI, MI[k].keys) + US(16);
        if (w > MENUW) MENUW = w;
    }
    if (MENUW < US(220)) MENUW = US(220);
    if (MENUX + MENUW > W) MENUX = W - MENUW - US(4);
    fill(MENUX, MENUY, MENUW, h, TH.panel);
    frameRect(MENUX, MENUY, MENUW, h, TH.deep);
    int y = MENUY + US(4);
    for (int k = 0; k < NMI; k++) {
        MItem *m = &MI[k];
        if (m->sep) {
            fill(MENUX + US(10), y + US(4), MENUW - US(20), US(1), TH.line == TH.bg ? TH.panel2 : TH.line);
            y += US(9);
            continue;
        }
        if (k == MENUHOV && !m->off) roundRect(MENUX + US(4), y, MENUW - US(8), MENU_RH, US(4), TH.accent2);
        uint32_t c = m->off ? TH.dim : TH.text;
        if (m->check) {
            line(MENUX + US(14), y + US(14), MENUX + US(18), y + US(18), US(2), c);
            line(MENUX + US(18), y + US(18), MENUX + US(25), y + US(10), US(2), c);
        }
        drawText(FT_UI, MENUX + US(36), y, MENU_RH, m->label, c);
        if (*m->keys) drawText(FT_UI, MENUX + MENUW - US(14) - textW(FT_UI, m->keys), y, MENU_RH, m->keys, TH.dim);
        y += MENU_RH;
    }
    damage(MENUX, MENUY, MENUW, h);
}

static int menuItemAt(int x, int y) {
    if (MENUON < 0 || x < MENUX || x >= MENUX + MENUW) return -1;
    int yy = MENUY + US(4);
    for (int k = 0; k < NMI; k++) {
        int hh = MI[k].sep ? US(9) : MENU_RH;
        if (y >= yy && y < yy + hh) return MI[k].sep ? -1 : k;
        yy += hh;
    }
    return -1;
}

static void menuOpen(int i, int x, int y) {
    MENUON = i;
    MENUX = x;
    MENUY = y;
    MENUHOV = -1;
    menuBuild(i);
    paintAll();
}

static void menuClose(void) {
    if (MENUON < 0) return;
    MENUON = -1;
    paintAll();
}

/* 입력 칸 (가운데 위 · Enter = 확인 · Esc = 취소) — 새 파일 · 새 폴더 · 이름 · 찾기 · 줄 */
/* INALL = 전부 고름 (치면 바뀜) */
static int INON, INCMD, INALL;
static char INTITLE[256], INTEXT[1024], INHINT[512];
static size_t INCUR;

static void inPaint(void) {
    if (!INON || !fb) return;
    int w = US(520), h = US(96), x = EX + (EW - w) / 2, y = EY + US(40);
    if (x < US(10)) x = US(10);
    fill(x - US(1), y - US(1), w + US(2), h + US(2), TH.deep);
    fill(x, y, w, h, TH.panel);
    drawText(FT_BOLD, x + US(16), y + US(8), US(24), INTITLE, TH.text);
    roundRect(x + US(14), y + US(38), w - US(28), US(30), US(5), TH.accent);
    roundRect(x + US(15), y + US(39), w - US(30), US(28), US(4), TH.bg);
    clip(x + US(20), y + US(38), w - US(40), US(30));
    if (INALL && INTEXT[0]) fill(x + US(23), y + US(44), textW(FT_UI, INTEXT) + US(2), US(18), TH.accent2);
    int ex = drawText(FT_UI, x + US(24), y + US(38), US(30), INTEXT, TH.text);
    {
        char t[1024];
        memcpy(t, INTEXT, INCUR);
        t[INCUR] = 0;
        int cx = x + US(24) + textW(FT_UI, t);
        fill(cx, y + US(44), US(2), US(18), TH.text);
        (void)ex;
    }
    noclip();
    drawText(FT_UI, x + US(16), y + US(70), US(22), INHINT[0] ? INHINT : "Enter = 확인 · Esc = 취소",
             INHINT[0] ? SY.red : TH.dim);
    damage(x - US(1), y - US(1), w + US(2), h + US(2));
}

static void inOpen(int cmd, const char *title, const char *init) {
    INALL = 0;
    INON = 1;
    INCMD = cmd;
    snprintf(INTITLE, sizeof INTITLE, "%s", title);
    snprintf(INTEXT, sizeof INTEXT, "%s", init ? init : "");
    INCUR = strlen(INTEXT);
    INHINT[0] = 0;
    paintAll();
}

static void inClose(void) {
    INON = 0;
    paintAll();
}

static void cmdRun_(int c);
static void treeReload(void);
static void treeBuild(void);
static void key(KeySym ks, unsigned st, const char *txt, int tn);
static void undoRedo(int redo);
static char *bcopy_(size_t a, size_t b);
static void edIns(size_t p, const char *t, size_t n, size_t cb);
static void edDel(size_t p, size_t n, size_t cb);

static const char *treeDirSel(void) { /* 새 파일 · 새 폴더를 만들 곳: 고른 폴더 · 고른 파일의 폴더 · 아니면 프로젝트 */
    static char d[4096];
    if (TREESEL >= 0 && TREESEL < NTN && !TN[TREESEL].doc) {
        snprintf(d, sizeof d, "%s", TN[TREESEL].path);
        if (!TN[TREESEL].dir) {
            char *sl = strrchr(d, '/');
            if (sl) *sl = 0;
        }
        return d;
    }
    return PROJDIR;
}

static int nameOk(const char *n) {
    return *n && !strchr(n, '\\') && strcmp(n, ".") && strcmp(n, "..") && !strstr(n, "../") && n[0] != '/';
}

static void trashPut(const char *path) { /* freedesktop 휴지통 (~/.local/share/Trash) — 되살리기 정보도 씀 */
    const char *h = getenv("HOME");
    if (!h) {
        logf_("✖ HOME 이 없어 휴지통을 쓸 수 없습니다");
        return;
    }
    char base[4096], files[4200], info[4200];
    const char *xd = getenv("XDG_DATA_HOME");
    if (xd && *xd) snprintf(base, sizeof base, "%s/Trash", xd);
    else snprintf(base, sizeof base, "%s/.local/share/Trash", h);
    snprintf(files, sizeof files, "%s/files", base);
    snprintf(info, sizeof info, "%s/info", base);
    char mk[4300];
    snprintf(mk, sizeof mk, "%s/.local", h);
    mkdir(mk, 0700);
    snprintf(mk, sizeof mk, "%s/.local/share", h);
    mkdir(mk, 0700);
    mkdir(base, 0700);
    mkdir(files, 0700);
    mkdir(info, 0700);
    const char *bn = baseName(path);
    char dst[8600], inf[8700];
    int k = 0;
    do {
        if (k) snprintf(dst, sizeof dst, "%s/%s.%d", files, bn, k);
        else snprintf(dst, sizeof dst, "%s/%s", files, bn);
        k++;
    } while (access(dst, F_OK) == 0 && k < 1000);
    snprintf(inf, sizeof inf, "%s/%s.trashinfo", info, baseName(dst));
    if (rename(path, dst)) {
        logf_("✖ 휴지통으로 보내지 못했습니다: %s (%s)", relPath(path), strerror(errno));
        return;
    }
    FILE *f = fopen(inf, "w");
    if (f) {
        time_t t = time(NULL);
        struct tm tm;
        localtime_r(&t, &tm);
        char ts[32];
        strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%S", &tm);
        fprintf(f, "[Trash Info]\nPath=%s\nDeletionDate=%s\n", path, ts);
        fclose(f);
    }
    logf_("[jbdev] 휴지통으로: %s", relPath(path));
}

static void spawnDetached(const char *dir, const char *const *argv) {
    pid_t p = fork();
    if (p == 0) {
        setsid();
        if (fork() == 0) {
            int nul = open("/dev/null", O_RDWR);
            if (nul >= 0) {
                dup2(nul, 0);
                dup2(nul, 1);
                dup2(nul, 2);
            }
            if (dir && chdir(dir)) _exit(127);
            execvp(argv[0], (char *const *)argv);
            _exit(127);
        }
        _exit(0);
    }
    if (p > 0) waitpid(p, NULL, 0);
}

static void shellOpen(
    void) { /* 프로젝트 폴더에서 터미널 — $TERMINAL · x-terminal-emulator · GNOME · KDE · xfce · xterm */
    const char *t = getenv("TERMINAL");
    const char *cands[] = {t,       "x-terminal-emulator", "gnome-terminal", "konsole", "xfce4-terminal",
                           "kitty", "alacritty",           "xterm",          NULL};
    for (int i = 0; i < 8; i++) {
        if (!cands[i] || !*cands[i]) continue;
        char w[512];
        snprintf(w, sizeof w, "command -v %s >/dev/null 2>&1", cands[i]);
        if (system(w) == 0) {
            const char *av[] = {cands[i], NULL};
            spawnDetached(PROJDIR, av);
            logf_("[jbdev] 셸 열기: %s", cands[i]);
            return;
        }
    }
    logf_("✖ 터미널 프로그램을 찾지 못했습니다 (TERMINAL 환경 변수로 정할 수 있습니다)");
}

static void settingsSave(
    void) { /* ~/.config/jdh/dev-settings.txt — 다른 줄은 그대로 · theme= · lang= · zoom= 만 바꿈 */
    char d[4096], p[4200];
    const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
    if (x && *x) {
        mkdir(x, 0755);
        snprintf(d, sizeof d, "%s/jdh", x);
    } else if (h) {
        snprintf(d, sizeof d, "%s/.config", h);
        mkdir(d, 0755);
        snprintf(d, sizeof d, "%s/.config/jdh", h);
    } else return;
    mkdir(d, 0755);
    snprintf(p, sizeof p, "%s/dev-settings.txt", d);
    char *keep = NULL;
    size_t kn = 0;
    FILE *f = fopen(p, "r");
    if (f) {
        char ln[1024];
        while (fgets(ln, sizeof ln, f)) {
            if (!strncmp(ln, "theme=", 6) || !strncmp(ln, "lang=", 5) || !strncmp(ln, "zoom=", 5) ||
                !strncmp(ln, "autosave=", 9) || !strncmp(ln, "ptheme=", 7) || !strncmp(ln, "popt.", 5))
                continue;
            size_t l = strlen(ln);
            keep = xrealloc(keep, kn + l + 1);
            memcpy(keep + kn, ln, l);
            kn += l;
        }
        fclose(f);
    }
    f = fopen(p, "w");
    if (!f) {
        free(keep);
        return;
    }
    if (kn) fwrite(keep, 1, kn, f);
    fprintf(f, "theme=%d\nlang=%s\nzoom=%d\nautosave=%d\n", THEME, LANGC, ZOOM, AUTOSAVE);
    plSettingsWrite(f);
    fclose(f);
    free(keep);
}

static void glyphsClear(void) {
    for (int i = 0; i < GCCAP; i++)
        if (GC_[i].key && GC_[i].px) stbtt_FreeBitmap(GC_[i].px, NULL);
    free(GC_);
    GC_ = NULL;
    GCN = GCCAP = 0;
}

static void zoomSet(int z) { /* 코드 글자 크기 % (60 ~ 300) · 줄 높이도 같이 */
    if (z < 60) z = 60;
    if (z > 300) z = 300;
    ZOOM = z;
    FONT_PX = US(14) * z / 100;
    slotSet(FT_CODE, &fMono, FONT_PX);
    LH = US(22) * z / 100;
    ASC = (LH - FS[FT_CODE].h) / 2 + FS[FT_CODE].asc;
    int adv, lsb;
    stbtt_GetCodepointHMetrics(&fMono.info, 'M', &adv, &lsb);
    CW = (int)(adv * FS[FT_CODE].sc + 0.5f);
    if (CW < 1) CW = 1;
    glyphsClear();
    settingsSave();
    paintAll();
}

static void lineRange(size_t *a, size_t *b) { /* 고른 줄들 (없으면 지금 줄) — [줄 머리, 다음 줄 머리) */
    size_t s0 = hasSelD() ? (SEL < CUR ? SEL : CUR) : CUR, s1 = hasSelD() ? (SEL < CUR ? CUR : SEL) : CUR;
    int la = lineOf(s0), lb = lineOf(s1);
    if (hasSelD() && lb > la && s1 == B.ls[lb]) lb--;
    *a = B.ls[la];
    *b = lb + 1 < B.nl ? B.ls[lb + 1] : blen();
}
