/* p03_view.c — API: 칸 보이기 · 프로그램 띄우기
 * jbdev_plug.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void phCvShow(int id, int show) {
    if (id < 1 || id > NCVW) return;
    CvWin *c = &CVW[id - 1];
    if (c->kind == CV_TAB) {
        cvTabOpen(id, show);
        return;
    }
    if (c->kind == CV_PANEL) {
        if (show) {
            LEFTSEL = id - 1;
            EXPL = 1;
        } else if (LEFTSEL == id - 1) LEFTSEL = -1;
    } else {
        SIDESEL = show ? id - 1 : (SIDESEL == id - 1 ? -1 : SIDESEL);
        if (SIDESEL < 0) SIDEMAXL = 0;
    }
    paintAll();
}

static void cvPaintOne(int idx, int x, int y, int w, int h);
static void cvRepaint(int idx);
static int cvRect(int idx, int *x, int *y, int *w, int *h);

static void phCvMax(int id, int on) {
    if (id < 1 || id > NCVW || CVW[id - 1].kind != CV_SIDE) return;
    if (on) SIDESEL = id - 1;
    SIDEMAXL = on == 2 ? 2 : on ? 1 : 0;
    paintAll();
}

static void natSync(void) { /* cvNative 창: 그 cv 가 보이면 그 자리 (cv 안 x y w h) 에 · 아니면 숨김 */
    for (int i = 0; i < NCVW; i++) {
        CvWin *c = &CVW[i];
        if (!c->nat) continue;
        int x, y, w, h, show = cvRect(i, &x, &y, &w, &h) && c->nw > 0 && c->nh > 0;
        if (show) {
            int ww = c->nw < w - c->nx ? c->nw : w - c->nx, hh = c->nh < h - c->ny ? c->nh : h - c->ny;
            if (ww < 1 || hh < 1) show = 0;
            else {
                XMoveResizeWindow(dpy, c->nat, x + c->nx, y + c->ny, (unsigned)ww, (unsigned)hh);
                if (!c->nmapped) {
                    XMapRaised(dpy, c->nat);
                    c->nmapped = 1;
                }
            }
        }
        if (!show && c->nmapped) {
            XUnmapWindow(dpy, c->nat);
            c->nmapped = 0;
        }
    }
}

static uintptr_t phCvNative(int id, int x, int y, int w, int h) {
    if (id < 1 || id > NCVW || !dpy || !win) return 0;
    CvWin *c = &CVW[id - 1];
    if (!c->nat) {
        c->nat = XCreateSimpleWindow(dpy, win, 0, 0, 16, 16, 0, 0, 0);
        if (!c->nat) return 0;
        XSelectInput(dpy, c->nat, 0);
    }
    c->nx = x;
    c->ny = y;
    c->nw = w;
    c->nh = h;
    natSync();
    XFlush(dpy);
    return (uintptr_t)c->nat;
}

typedef struct {
    pid_t pid;
    int fd, used, dead, st;
    char *out;
    size_t n, cap;
    JdhSpawnFn fn;
    void *ud;
} LSp;

static LSp LSP[16];

static int uSpawnL(const char *const *argv, const char *cwd, JdhSpawnFn fn, void *ud) {
    if (!argv || !argv[0]) return 0;
    int k = -1;
    for (int i = 0; i < 16; i++)
        if (!LSP[i].used) {
            k = i;
            break;
        }
    if (k < 0) return 0;
    int pf[2];
    if (pipe(pf)) return 0;
    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0, 0);
        int nul = open("/dev/null", O_RDONLY);
        if (nul >= 0) dup2(nul, 0);
        dup2(pf[1], 1);
        dup2(pf[1], 2);
        close(pf[0]);
        close(pf[1]);
        if (cwd && *cwd && chdir(cwd)) _exit(127);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(pf[1]);
    if (pid < 0) {
        close(pf[0]);
        return 0;
    }
    fcntl(pf[0], F_SETFL, O_NONBLOCK);
    LSP[k] = (LSp){pid, pf[0], 1, 0, 0, NULL, 0, 0, fn, ud};
    return k + 1;
}

static void uSpawnKillL(int id) {
    if (id >= 1 && id <= 16 && LSP[id - 1].used && LSP[id - 1].pid > 0) kill(-LSP[id - 1].pid, SIGKILL);
}

static int plSpawnAny(void) {
    for (int i = 0; i < 16; i++)
        if (LSP[i].used) return 1;
    return 0;
}

static void plSpawnFds(fd_set *rs, int *mx) {
    for (int i = 0; i < 16; i++)
        if (LSP[i].used) {
            FD_SET(LSP[i].fd, rs);
            if (LSP[i].fd > *mx) *mx = LSP[i].fd;
        }
}

/* 출력을 모으고 · 끝나면 fn (UI 스레드) · 끝난 프로그램이 띄운 것 (브라우저 등) 이 출력 관을 열어 두어도 기다리지
 * 않음 */
static void plSpawnRead(fd_set *rs) {
    for (int i = 0; i < 16; i++) {
        LSp *p = &LSP[i];
        if (!p->used) continue;
        if (!p->dead && waitpid(p->pid, &p->st, WNOHANG) == p->pid) p->dead = 1;
        if (!p->dead && (!rs || !FD_ISSET(p->fd, rs))) continue;
        char b[4096];
        ssize_t n;
        while ((n = read(p->fd, b, sizeof b)) > 0) {
            if (p->n + (size_t)n + 1 > p->cap) {
                p->cap = (p->n + (size_t)n + 1) * 2;
                if (p->cap > (1 << 17)) {
                    size_t keep = 1 << 16;
                    if (p->n > keep) {
                        memmove(p->out, p->out + p->n - keep, keep);
                        p->n = keep;
                    }
                    p->cap = keep + (size_t)n + 4096;
                }
                p->out = xrealloc(p->out, p->cap);
            }
            memcpy(p->out + p->n, b, (size_t)n);
            p->n += (size_t)n;
        }
        if (n == 0 || p->dead) {
            close(p->fd);
            if (!p->dead) waitpid(p->pid, &p->st, 0);
            int st = p->st, code = WIFEXITED(st) ? WEXITSTATUS(st) : -2;
            if (code == 127) code = -1;
            if (p->out) p->out[p->n] = 0;
            JdhSpawnFn fn = p->fn;
            void *ud = p->ud;
            char *o = p->out;
            memset(p, 0, sizeof *p);
            if (fn) fn(code, o ? o : "", ud);
            free(o);
            if (CVPEND) {
                CVPEND = 0;
                paintAll();
            }
        }
    }
}

static const char *uJdhPathL(void) { return JDHBIN; }

/* uTreeMark · uStatusSlot · uOpenProject */
static void uTreeMarkL(const char *rel, JdhColor c, const char *badge) {
    if (!rel) {
        for (int i = 0; i < NTMK; i++) free(TMK[i].path);
        NTMK = 0;
        paintTree();
        return;
    }
    char ab[4600];
    if (rel[0] == '/') snprintf(ab, sizeof ab, "%s", rel);
    else snprintf(ab, sizeof ab, "%s/%s", PROJDIR ? PROJDIR : "", rel);
    char *abs = strdup(ab);
    size_t L = strlen(abs);
    while (L > 1 && abs[L - 1] == '/') abs[--L] = 0;
    int k = -1;
    for (int i = 0; i < NTMK; i++)
        if (!strcmp(TMK[i].path, abs)) k = i;
    if (c == JDH_NOCOLOR) {
        if (k >= 0) {
            free(TMK[k].path);
            TMK[k] = TMK[--NTMK];
        }
        free(abs);
        paintTree();
        return;
    }
    if (k < 0) {
        TMK = xrealloc(TMK, sizeof(TMark) * (NTMK + 1));
        k = NTMK++;
        TMK[k].path = abs;
    } else free(abs);
    TMK[k].col = crPx(c);
    snprintf(TMK[k].badge, sizeof TMK[k].badge, "%s", badge ? badge : "");
    paintTree();
}

static void uStatusSlotL(const char *t) {
    snprintf(PLSLOT, sizeof PLSLOT, "%s", t ? t : "");
    drawStatus();
}

static int uOpenProjectL(const char *dir) {
    if (!dir || !*dir) return 0;
    struct stat st;
    if (stat(dir, &st) || !S_ISDIR(st.st_mode)) return 0;
    projOpen(dir);
    return 1;
}

static const char *uConfigDirL(void) {
    static char d[4200];
    if (!d[0]) {
        cfgPath(d, sizeof d, "x");
        char *sl = strrchr(d, '/');
        if (sl) *sl = 0;
    }
    return d;
}

static int phCvShown(int id) {
    int x, y, w, h;
    return id >= 1 && id <= NCVW && cvRect(id - 1, &x, &y, &w, &h);
}

static void phCvRedraw(int id) {
    if (id < 1 || id > NCVW) return;
    if (CVBUSY) {
        CVPEND |= 1;
        return;
    }
    cvRepaint(id - 1);
}

static void phCvFill(JdhCanvas *cv, int x, int y, int w, int h, JdhColor c) {
    if (!cv) return;
    fill(cv->x + x, cv->y + y, w, h, crPx(c));
}

static void phCvFrame(JdhCanvas *cv, int x, int y, int w, int h, JdhColor c) {
    if (!cv) return;
    frameRect(cv->x + x, cv->y + y, w, h, crPx(c));
}

static void phCvLine(JdhCanvas *cv, int x0, int y0, int x1, int y1, JdhColor c) {
    if (!cv) return;
    line(cv->x + x0, cv->y + y0, cv->x + x1, cv->y + y1, 1, crPx(c));
}

static int NCVF;
static int CVF[28][2]; /* cvFont: (글꼴 · px) → 칸 FT_N + k */

static int cvFt(int f) {
    if (f >= 0x100 && f - 0x100 < NCVF) return FT_N + (f - 0x100);
    return f == JDH_F_BOLD ? FT_BOLD : f == JDH_F_CODE ? FT_LOG : FT_UI;
}

static int phCvFont(int font, int px) {
    if (font >= 0x100) font = JDH_F_UI;
    if (px < 4) px = 4;
    if (px > 200) px = 200;
    for (int k = 0; k < NCVF; k++)
        if (CVF[k][0] == font && CVF[k][1] == px) return 0x100 + k;
    int reuse = NCVF >= 28, k = reuse ? 27 : NCVF++, base = cvFt(font);
    CVF[k][0] = font;
    CVF[k][1] = px;
    if (reuse) glyphsClear(); /* 칸을 다시 쓰면 그려 둔 글자를 버림 (드묾) */
    slotSet(FT_N + k, FS[base].f, px);
    return 0x100 + k;
}

static int phCvLineH(JdhCanvas *cv, int f) {
    (void)cv;
    return FS[cvFt(f)].h + 6;
}

static int phCvText(JdhCanvas *cv, int x, int y, const char *s, JdhColor c, int f) {
    if (!cv || !s) return x;
    int e = drawText(cvFt(f), cv->x + x, cv->y + y, phCvLineH(cv, f), s, crPx(c));
    return e - cv->x;
}

static int phCvTextW(JdhCanvas *cv, const char *s, int f) {
    (void)cv;
    return s ? textW(cvFt(f), s) : 0;
}
