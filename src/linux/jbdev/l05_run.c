/* l05_run.c — 실행 · 디버거 · 문법 검사
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static char CLOSED[8][4096];
static int NCLOSED;

static void closeDoc(int i) {
    int mod = i == CURD ? MODIFIED : DOCS[i].mod;
    if (mod) {
        logf_("⚠ %s 에 저장하지 않은 바뀐 내용이 있어 닫지 않았습니다 (Ctrl+S 로 저장한 뒤 닫으십시오)",
              baseName(i == CURD ? PATH : DOCS[i].path));
        return;
    }
    docOut();
    Doc d = DOCS[i];
    if (RUNPID && RUNTAB && d.cv == RUNTAB) {
        RUNTAB = 0;
        runStop();
    }
    if (d.path && !d.ro) {
        if (NCLOSED == 8) {
            memmove(CLOSED, CLOSED + 1, sizeof CLOSED[0] * 7);
            NCLOSED--;
        }
        snprintf(CLOSED[NCLOSED++], sizeof CLOSED[0], "%s", d.path);
    }
    free(d.b.b);
    free(d.b.ls);
    free(d.path);
    for (int k = 0; k < d.nun; k++) free(d.un[k].t);
    free(d.un);
    memmove(DOCS + i, DOCS + i + 1, sizeof(Doc) * (NDOC - i - 1));
    NDOC--;
    if (!NDOC) {
        CURD = -1;
        CVDOC = 0;
        memset(&B, 0, sizeof B);
        PATH = NULL;
        bload("");
        MODIFIED = 0;
        CUR = 0;
        SEL = (size_t)-1;
        TOP = 0;
        UN = NULL;
        NUN = UNPOS = UNCAP = 0;
    } else {
        int n = CURD > i ? CURD - 1 : CURD == i ? (i < NDOC ? i : NDOC - 1) : CURD;
        CURD = -1;
        docIn(n);
    }
    paintAll();
    title();
}

/* ================= 실행 (▶ · ■ · ✓) — 게임을 띄우고 출력을 디버그 로그로 ================= */
static char RUNNER[4096];

static void runnerFind(const char *argv0) {
    const char *e = getenv("JBDEV_RUNNER");
    if (e && *e) {
        snprintf(RUNNER, sizeof RUNNER, "%s", e);
        return;
    }
    char self[3800];
    ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n > 0) {
        self[n] = 0;
        char *sl = strrchr(self, '/');
        if (sl) {
            *sl = 0;
            snprintf(RUNNER, sizeof RUNNER, "%s/jawbreaker", self);
            if (access(RUNNER, X_OK) == 0) return;
        }
    }
    (void)argv0;
    snprintf(RUNNER, sizeof RUNNER, "jawbreaker"); /* PATH 에서 */
}

static char RUNBUF[8192];
static int RUNBN;
static int WLSCALE = 1; /* Wayland 버퍼 배율 (정수 · 출력 배율 중 가장 큰 것) */

static void uiScaleDetect(void) { /* JBDEV_SCALE (1.5 · 150) > Wayland 출력 배율 > Xft.dpi / 96 > GDK_SCALE */
    double sc = 0;
    const char *e = getenv("JBDEV_SCALE");
    if (e && *e) {
        sc = atof(e);
        if (sc > 8) sc /= 100;
    }
    if (sc <= 0 && WL) sc = WLSCALE;
    if (sc <= 0 && !WL && dpy) {
        char *rm = XResourceManagerString(dpy);
        const char *k = rm ? strstr(rm, "Xft.dpi:") : NULL;
        if (k) {
            double d = atof(k + 8);
            if (d >= 48) sc = d / 96;
        }
    }
    if (sc <= 0) {
        const char *g = getenv("GDK_SCALE");
        if (g && *g) sc = atof(g);
    }
    if (sc < 0.5 || sc > 4) sc = 1;
    UIS = (int)(sc * 100 + 0.5);
    if (UIS < 100 && UIS > 90) UIS = 100;
}

static int RUNIN = -1; /* 디버거에 명령을 보내는 곳 */
static void runStartD(int check, int debug);
static const char *const *BUILDARG; /* NULL 이 아니면 runStart(1) 이 검사 대신 jdh build … */

static void runStart(int check) { runStartD(check, 0); }

static void runStartD(int check, int debug) {
    if (RUNPID) {
        logf_("⚠ 이미 실행 중입니다 — ■ 로 멈춘 뒤 다시 누르십시오");
        return;
    }
    /* 실행 전에 저장 */
    for (int i = 0; i < NDOC; i++) {
        int mod = i == CURD ? MODIFIED : DOCS[i].mod;
        if (mod) {
            if (i == CURD) bsave();
            else {
                docOut();
                int k = CURD;
                docIn(i);
                bsave();
                docOut();
                docIn(k);
            }
        }
    }
    if (!PROJDIR) {
        logf_("✖ 프로젝트 폴더가 없습니다");
        return;
    }
    /* 띄우기 전에 (플러그인이 이 실행의 runEnv 를 정함 — Windows Dev. 와 같은 차례) */
    RUNTAB = 0;
    if (!check) plFire(JDH_EV_RUN, PROJDIR);
    int pf[2], pi[2] = {-1, -1};
    if (pipe(pf)) return;
    if (debug && pipe(pi)) {
        close(pf[0]);
        close(pf[1]);
        return;
    }
    pid_t pid = fork();
    if (pid == 0) {
        if (debug) {
            dup2(pi[0], 0);
            close(pi[0]);
            close(pi[1]);
        } else {
            int nul = open("/dev/null", O_RDONLY);
            if (nul >= 0) dup2(nul, 0);
        }
        dup2(pf[1], 1);
        dup2(pf[1], 2);
        close(pf[0]);
        close(pf[1]);
        if (chdir(PROJDIR)) _exit(127);
        if (!check) plRunEnvApply(); /* runEnv (JDH_RUN_*) */
        if (BUILDARG) {
            execlp(JDHBIN[0] ? JDHBIN : "jdh", "jdh", "build", BUILDARG[0], BUILDARG[1], BUILDARG[2], (char *)NULL);
            fprintf(stderr, "✖ jdh 를 찾지 못했습니다\n");
            _exit(127);
        }
        if (check) execlp(RUNNER, RUNNER, "--no-box", "--check", ".", (char *)NULL);
        else if (debug) execlp(RUNNER, RUNNER, "--no-box", "--debug", ".", (char *)NULL);
        else {
            /* ▶ = jdh run (컴파일된 코드 · 실패하면 jdh 가 경고하고 해석 실행) · JBDEV_INTERP = 실행기 바로 */
            const char *jc = getenv("JDH_COMPILE");
            if (JDHBIN[0] && !getenv("JBDEV_INTERP")) {
                if (!jc) setenv("JDH_COMPILE", "1", 1);
                execlp(JDHBIN, JDHBIN, "run", ".", (char *)NULL);
            }
            execlp(RUNNER, RUNNER, "--no-box", ".", (char *)NULL);
        }
        fprintf(stderr, "✖ 실행기를 찾지 못했습니다: %s\n", RUNNER);
        _exit(127);
    }
    close(pf[1]);
    if (debug) close(pi[0]);
    if (pid < 0) {
        close(pf[0]);
        if (debug) close(pi[1]);
        return;
    }
    if (ERRL) {
        ERRL = 0;
        redrawEditor();
    }
    if (!check && CVDOC && plRunEmbed()) RUNTAB = CVDOC;
    RUNPID = pid;
    RUNFD = pf[0];
    fcntl(RUNFD, F_SETFL, O_NONBLOCK);
    RUNBN = 0;
    RUNIN = debug ? pi[1] : -1;
    if (debug) { /* 중단점을 보낸 뒤 go (프로젝트 기준 경로) */
        for (int i = 0; i < NBPS; i++) {
            char b[4200];
            int n = snprintf(b, sizeof b, "bp %s %d\n", relPath(BPS[i].path), BPS[i].line);
            if (write(RUNIN, b, (size_t)n) < 0) break;
        }
        if (write(RUNIN, "go\n", 3) < 0) {
        }
    }
    logf_(BUILDARG ? "▶ 콘솔로 변환: %s"
          : check  ? "✔ 검사: %s"
          : debug  ? "▶ 디버그: %s (중단점 %d 개)"
                   : "▶ 실행: %s",
          PROJNAME ? PROJNAME : PROJDIR, NBPS);
    paintToolbar();
}

static void openDoc(const char *path0);

static void dbgLine(const char *t, int n) { /* @@JBDBG 줄은 디버거 · 그 밖은 로그 */
    if (strncmp(t, "@@JBDBG ", 8)) {
        logAdd(t, n);
        return;
    }
    const char *c = t + 8;
    if (!strncmp(c, "pause ", 6)) {
        const char *tab = strchr(c + 6, '\t');
        if (!tab) return;
        char rel[4000];
        size_t rl = (size_t)(tab - c - 6);
        if (rl >= sizeof rel) rl = sizeof rel - 1;
        memcpy(rel, c + 6, rl);
        rel[rl] = 0;
        DBGLINE = atoi(tab + 1);
        DBGPAUSE = 1;
        snprintf(DBGPATH, sizeof DBGPATH, "%s/%s", PROJDIR, rel);
        char *rp = realpath(DBGPATH, NULL);
        if (rp) {
            snprintf(DBGPATH, sizeof DBGPATH, "%s", rp);
            free(rp);
        }
        logf_("⏸ 멈춤: %s:%d (F8 계속 · F10 다음 줄 · F11 들어가기 · Shift+F11 나가기)", rel, DBGLINE);
        openDoc(DBGPATH);
        if (DBGLINE >= 1 && DBGLINE <= B.nl) {
            CUR = B.ls[DBGLINE - 1];
            SEL = (size_t)-1;
            TOP = DBGLINE - 1 - rows() / 2;
            if (TOP < 0) TOP = 0;
        }
        paintAll();
        return;
    }
    if (!strncmp(c, "var ", 4)) {
        char b[700];
        const char *a = c + 4, *t1 = strchr(a, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
        if (!t2) return;
        snprintf(b, sizeof b, "   %.*s (%.*s) = %s", (int)(t1 - a), a, (int)(t2 - t1 - 1), t1 + 1, t2 + 1);
        logAdd(b, -1);
        return;
    }
    if (!strcmp(c, "resume")) {
        DBGPAUSE = 0;
        paintAll();
        return;
    }
}

static void dbgGo(const char *cmd) {
    if (RUNIN < 0 || !DBGPAUSE) return;
    char b[32];
    int n = snprintf(b, sizeof b, "%s\n", cmd);
    if (write(RUNIN, b, (size_t)n) < 0) {
    }
    DBGPAUSE = 0;
    paintAll();
}

static void bpToggle(int line) {
    if (!PATH || RO) return;
    int k = bpAt(PATH, line);
    if (k >= 0) {
        BPS[k] = BPS[--NBPS];
        if (RUNIN >= 0) {
            char b[4200];
            int n = snprintf(b, sizeof b, "unbp %s %d\n", relPath(PATH), line);
            if (write(RUNIN, b, (size_t)n) < 0) {
            }
        }
    } else {
        BPS = xrealloc(BPS, sizeof(BpE) * (NBPS + 1));
        snprintf(BPS[NBPS].path, sizeof BPS[NBPS].path, "%s", PATH);
        BPS[NBPS++].line = line;
        if (RUNIN >= 0) {
            char b[4200];
            int n = snprintf(b, sizeof b, "bp %s %d\n", relPath(PATH), line);
            if (write(RUNIN, b, (size_t)n) < 0) {
            }
        }
    }
    redrawEditor();
}

/* 실행 중 오류 "✖ 경로:줄  글" → 그 줄을 문법 오류와 같게 빨갛게 (첫 오류만) */
static int errAt(void) {
    if (!ERRL || !PATH || strcmp(PATH, ERRF)) return 0;
    if (!ERRSEEN) {
        ERRSEEN = 1;
        ERRV = VER;
    }
    return ERRV == VER ? ERRL : 0;
}

static void errLine(const char *t) {
    if (ERRL || strncmp(t, "✖ ", 4) || !PROJDIR) return;
    const char *q = t + 4, *c = q;
    for (; (c = strchr(c, ':')); c++) {
        const char *e = c + 1;
        while (*e >= '0' && *e <= '9') e++;
        if (e > c + 1 && (*e == ' ' || !*e)) break;
    }
    if (!c || c == q) return;
    char f[4400];
    snprintf(f, sizeof f, "%.*s", (int)(c - q), q);
    if (q[0] != '/') snprintf(f, sizeof f, "%s/%.*s", PROJDIR, (int)(c - q), q);
    char *rp = realpath(f, NULL);
    if (!rp) return;
    snprintf(ERRF, sizeof ERRF, "%s", rp);
    free(rp);
    ERRL = atoi(c + 1);
    ERRSEEN = 0;
    const char *m = c + 1;
    while (*m >= '0' && *m <= '9') m++;
    while (*m == ' ') m++;
    snprintf(ERRM, sizeof ERRM, "%s", m);
    if (errAt()) {
        redrawEditor();
        drawStatus();
    }
}

static void runRead(void) {
    for (;;) {
        ssize_t n = read(RUNFD, RUNBUF + RUNBN, sizeof RUNBUF - 1 - (size_t)RUNBN);
        if (n > 0) {
            RUNBN += (int)n;
            int st = 0;
            for (int i = 0; i < RUNBN; i++)
                if (RUNBUF[i] == '\n') {
                    int ln = i - st - (i > st && RUNBUF[i - 1] == '\r');
                    RUNBUF[st + ln] = 0;
                    dbgLine(RUNBUF + st, ln);
                    errLine(RUNBUF + st);
                    st = i + 1;
                }
            memmove(RUNBUF, RUNBUF + st, (size_t)(RUNBN - st));
            RUNBN -= st;
            if (RUNBN == (int)sizeof RUNBUF - 1) {
                logAdd(RUNBUF, RUNBN);
                RUNBN = 0;
            }
            continue;
        }
        if (n == 0) { /* 끝 */
            if (RUNBN) {
                RUNBUF[RUNBN] = 0;
                logAdd(RUNBUF, RUNBN);
                errLine(RUNBUF);
            }
            RUNBN = 0;
            close(RUNFD);
            RUNFD = -1;
            if (RUNIN >= 0) {
                close(RUNIN);
                RUNIN = -1;
            }
            if (DBGPAUSE) {
                DBGPAUSE = 0;
                redrawEditor();
            }
            int stt = 0;
            waitpid(RUNPID, &stt, 0);
            RUNPID = 0;
            logf_("■ 끝 (%s %d)", WIFSIGNALED(stt) ? "신호" : "코드",
                  WIFSIGNALED(stt) ? WTERMSIG(stt) : WEXITSTATUS(stt));
            paintToolbar();
            {
                char cd[16];
                snprintf(cd, sizeof cd, "%d", WIFSIGNALED(stt) ? -WTERMSIG(stt) : WEXITSTATUS(stt));
                plFire(JDH_EV_RUNEND, cd);
            }
        }
        return;
    }
}

/* 실시간 검사: 고친 뒤 0.7 초 쉬면 뒤에서 실행기 --check (JB_CHECK_SRC = 저장하지 않은 글) → 그 파일의 오류 줄 */
static int LINTPID, LINTFD = -1;
static char *LINTOUT;
static size_t LINTON;
static char *LINTPATH;
static unsigned LINTFORVER;
static double LINTSTART;

static void lintStart(void) {
    LINTDUE = 0;
    if (LINTPID || CURD < 0 || !PATH || !PROJDIR) return;
    /* 프로젝트 밖 파일은 검사하지 않음 */
    const char *rel = relPath(PATH);
    if (rel == baseName(PATH) && strncmp(PATH, PROJDIR, strlen(PROJDIR))) return;
    char d[4400];
    snprintf(d, sizeof d, "%s/build", PROJDIR);
    mkdir(d, 0755);
    snprintf(d, sizeof d, "%s/build/jdh", PROJDIR);
    mkdir(d, 0755);
    char tmp[4400];
    snprintf(tmp, sizeof tmp, "%s/build/jdh/live.jb", PROJDIR);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    fwrite(B.b, 1, B.gs, f);
    fwrite(B.b + B.ge, 1, B.cap - B.ge, f);
    fclose(f);
    char env[65536];
    size_t en = (size_t)snprintf(env, sizeof env, "%s|build/jdh/live.jb", rel);
    /* 저장하지 않은 다른 탭도 함께 — 거기에 새로 적은 선언도 알게 */
    int nm = 0;
    for (int i = 0; i < NDOC && nm < 24; i++) {
        const Doc *d = &DOCS[i];
        if (i == CURD || d->cv || d->ro || !d->mod || !d->path) continue;
        size_t pl = strlen(PROJDIR), l = strlen(d->path);
        if (strncmp(d->path, PROJDIR, pl) || d->path[pl] != '/') continue;
        if (!(l > 3 && !strcmp(d->path + l - 3, ".jb")) && !(l > 4 && !strcmp(d->path + l - 4, ".jbl"))) continue;
        if (en + l + 64 > sizeof env) break;
        snprintf(tmp, sizeof tmp, "%s/build/jdh/live-%d.jb", PROJDIR, ++nm);
        FILE *o = fopen(tmp, "wb");
        if (!o) continue;
        fwrite(d->b.b, 1, d->b.gs, o);
        fwrite(d->b.b + d->b.ge, 1, d->b.cap - d->b.ge, o);
        fclose(o);
        en += (size_t)snprintf(env + en, sizeof env - en, "|%s|build/jdh/live-%d.jb", relPath(d->path), nm);
    }
    int pf[2];
    if (pipe(pf)) return;
    pid_t pid = fork();
    if (pid == 0) {
        int nul = open("/dev/null", O_RDONLY);
        if (nul >= 0) dup2(nul, 0);
        dup2(pf[1], 1);
        dup2(pf[1], 2);
        close(pf[0]);
        close(pf[1]);
        if (chdir(PROJDIR)) _exit(127);
        setenv("JB_CHECK_SRC", env, 1);
        setenv("SDL_VIDEODRIVER", "dummy", 1);
        setenv("SDL_AUDIODRIVER", "dummy", 1);
        execlp(RUNNER, RUNNER, "--no-box", "--check", ".", (char *)NULL);
        _exit(127);
    }
    close(pf[1]);
    if (pid < 0) {
        close(pf[0]);
        return;
    }
    LINTPID = pid;
    LINTFD = pf[0];
    fcntl(LINTFD, F_SETFL, O_NONBLOCK);
    LINTON = 0;
    free(LINTPATH);
    LINTPATH = strdup(PATH);
    LINTFORVER = VER;
    LINTSTART = nowMs();
}

static void lintDone(int killed) {
    close(LINTFD);
    LINTFD = -1;
    int st = 0;
    waitpid(LINTPID, &st, 0);
    LINTPID = 0;
    if (killed || (WIFEXITED(st) && WEXITSTATUS(st) == 127)) return; /* 늦음 · 실행기 없음 → 바꾸지 않음 */
    LINTOUT = xrealloc(LINTOUT, LINTON + 1);
    LINTOUT[LINTON] = 0;
    const char *rel = relPath(LINTPATH);
    int ln = 0;
    char msg[512] = "";
    for (char *p = LINTOUT; p && *p;) { /* "✖ 경로:줄  글" — 이 파일의 첫 오류 */
        char *e = strchr(p, '\n');
        if (e) *e = 0;
        if (!strncmp(p, "✖ ", 4)) {
            char *q = p + 4, *c = strchr(q, ':');
            if (c) {
                size_t rl = (size_t)(c - q);
                int L = atoi(c + 1);
                if (L > 0 && rl == strlen(rel) && !strncmp(q, rel, rl)) {
                    char *m = c + 1;
                    while (*m >= '0' && *m <= '9') m++;
                    while (*m == ' ') m++;
                    ln = L;
                    snprintf(msg, sizeof msg, "%s", m);
                    break;
                }
            }
        }
        p = e ? e + 1 : NULL;
    }
    for (int i = 0; i < NDOC; i++) {
        const char *pp = i == CURD ? PATH : DOCS[i].path;
        if (!pp || strcmp(pp, LINTPATH)) continue;
        if (i == CURD) {
            LINTLN = ln;
            LINTVER = LINTFORVER;
            snprintf(LINTMSG, sizeof LINTMSG, "%s", msg);
            redrawEditor();
        } else {
            DOCS[i].lintLn = ln;
            DOCS[i].lintVer = LINTFORVER;
            snprintf(DOCS[i].lintMsg, sizeof DOCS[i].lintMsg, "%s", msg);
        }
    }
}

static void lintRead(void) {
    for (;;) {
        char tmp[4096];
        ssize_t n = read(LINTFD, tmp, sizeof tmp);
        if (n > 0) {
            if (LINTON + (size_t)n < (1 << 20)) {
                LINTOUT = xrealloc(LINTOUT, LINTON + (size_t)n + 1);
                memcpy(LINTOUT + LINTON, tmp, (size_t)n);
                LINTON += (size_t)n;
            }
            continue;
        }
        if (n == 0) lintDone(0);
        return;
    }
}

static int codeFile(const char *p) {
    static const char *X[] = {".jb", ".jbl", ".jbs", ".c", ".h", ".cpp", ".hpp", ".cs", ".js", ".mjs", ".py"};
    const char *e = strrchr(baseName(p), '.');
    if (e)
        for (size_t i = 0; i < sizeof X / sizeof *X; i++)
            if (!strcmp(e, X[i])) return 1;
    return 0;
}

static void runStop(void) {
    if (RUNPID) {
        if (RUNIN >= 0 && write(RUNIN, "stop\n", 5) < 0) {
        }
        kill(RUNPID, SIGTERM);
        logf_("■ 멈춤");
    }
}

/* ================= 자동완성 (Windows 와 같은 목록 · 같은 문맥) =================
 *   editor/native/ac-<언어>.txt: 라이브러리 \t 이름 \t 종류 \t 형태 \t 넣을 글 ($0 = 커서 · \n = 줄바꿈) \t 설명 —
 *     처음 쓸 때 읽음
 *   문맥: 줄 머리 = jawbreaker + @stmt (if · loop …) · 줄 가운데 = jawbreaker · 별칭. = 그 라이브러리 · Use ␣ =
 *     라이브러리 이름 · var ␣ = 형식 · 지금 파일의 var · func · Type 이름도 */
typedef struct {
    const char *lib, *label, *kind, *detail, *ins, *doc;
} AcItem;

static AcItem *ACI;
static int NACI, ACLOADED;
static char *ACBUF;
static AcItem ACD[600];
static int NACD;
static char ACDBUF[32768];
static int ACDN; /* 지금 파일에서 모은 이름 */
static int ACON, ACSEL, ACTOP, ACSH[400], NACSH;
static size_t ACSTART;
static char ACLIB[64];

static const struct {
    const char *k, *ic;
    uint32_t c;
    int rank;
} ACK[] = {{"var", "x", RGB(0x75, 0xbe, 0xff), 0},     {"param", "x", RGB(0x75, 0xbe, 0xff), 0},
           {"pub", "x", RGB(0x4d, 0xe2, 0xb4), 1},     {"func", "ƒ", RGB(0xb1, 0x80, 0xd7), 2},
           {"builtin", "ƒ", RGB(0xb1, 0x80, 0xd7), 2}, {"module", "{}", RGB(0xe2, 0xc0, 0x8d), 3},
           {"lib", "{}", RGB(0xe2, 0xc0, 0x8d), 3},    {"file", "◆", RGB(0xff, 0x5d, 0x8f), 3},
           {"type", "T", RGB(0xee, 0x9d, 0x28), 4},    {"keyword", "▤", RGB(0x9d, 0x9a, 0xb3), 4},
           {"const", "◇", RGB(0x6c, 0xb6, 0xff), 4},   {"snippet", "⬚", RGB(0x9d, 0x9a, 0xb3), 5}};

static int acKind(const char *k) {
    for (int i = 0; i < (int)(sizeof ACK / sizeof *ACK); i++)
        if (k && !strcmp(k, ACK[i].k)) return i;
    return 9;
}

static AcItem *acAt(int i) { return i < NACI ? &ACI[i] : &ACD[i - NACI]; }

static char NATDIR[4096];

static void natFind(
    void) { /* 설명서 · 자동완성 목록 (JBDEV_NATIVE · 실행 파일 옆 ../editor/native · 저장소 · /opt/jdh) */
    const char *e = getenv("JBDEV_NATIVE");
    if (e && *e) {
        snprintf(NATDIR, sizeof NATDIR, "%s", e);
        return;
    }
    char self[3800];
    ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n > 0) {
        self[n] = 0;
        char *sl = strrchr(self, '/');
        if (sl) *sl = 0;
    }
    const char *tries[] = {"%s/../editor/native", "%s/../../editor/native", "%s/editor/native", NULL};
    for (int i = 0; n > 0 && tries[i]; i++) {
        char t[4096];
        snprintf(t, sizeof t, tries[i], self);
        char f[4200];
        snprintf(f, sizeof f, "%s/ac-ko.txt", t);
        if (access(f, R_OK) == 0) {
            snprintf(NATDIR, sizeof NATDIR, "%s", t);
            return;
        }
    }
    snprintf(NATDIR, sizeof NATDIR, "/opt/jdh/editor/native");
}
