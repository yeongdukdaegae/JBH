/* p01_list.c — 플러그인 목록 · 켜기 · 알림
 * jbdev_plug.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include <dlfcn.h>
#include <link.h>
#include <execinfo.h>
#include <wchar.h>
#include <ucontext.h>

/* COLORREF (0x00BBGGRR) → 화면 (0x00RRGGBB) */
static uint32_t crPx(JdhColor c) { return (uint32_t)(((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF)); }

static JdhColor pxCr(uint32_t p) { return ((p & 0xFF) << 16) | (p & 0xFF00) | ((p >> 16) & 0xFF); }

static char *w2u(const wchar_t *w) { /* wchar_t (리눅스 = UTF-32) → UTF-8 (새 글) */
    if (!w) return strdup("");
    size_t n = wcslen(w);
    char *o = xmalloc(n * 4 + 1), *q = o;
    for (size_t i = 0; i < n; i++) {
        uint32_t c = (uint32_t)w[i];
        if (c < 0x80) *q++ = (char)c;
        else if (c < 0x800) {
            *q++ = (char)(0xC0 | c >> 6);
            *q++ = (char)(0x80 | (c & 63));
        } else if (c < 0x10000) {
            *q++ = (char)(0xE0 | c >> 12);
            *q++ = (char)(0x80 | ((c >> 6) & 63));
            *q++ = (char)(0x80 | (c & 63));
        } else {
            *q++ = (char)(0xF0 | c >> 18);
            *q++ = (char)(0x80 | ((c >> 12) & 63));
            *q++ = (char)(0x80 | ((c >> 6) & 63));
            *q++ = (char)(0x80 | (c & 63));
        }
    }
    *q = 0;
    return o;
}

static wchar_t *u2wn(const char *s, size_t n) {
    wchar_t *o = xmalloc((n + 1) * sizeof(wchar_t));
    size_t i = 0, k = 0;
    while (i < n) o[k++] = (wchar_t)u8next(s, n, &i);
    o[k] = 0;
    return o;
}

static wchar_t *u2w(const char *s) { return u2wn(s ? s : "", s ? strlen(s) : 0); }

static char *slurp(const char *p, size_t *outn) {
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) {
        fclose(f);
        return NULL;
    }
    char *b = xmalloc((size_t)n + 1);
    n = (long)fread(b, 1, (size_t)n, f);
    fclose(f);
    b[n] = 0;
    if (outn) *outn = (size_t)n;
    return b;
}

/* ---------- 목록 · 불러오기 ---------- */
typedef struct {
    char id[64], title[128], parent[64], ver[32], range[56], path[4200];
    int on, verBad, noLib, tried, crashOff;
    void *mod;
    void (*stop)(void);
    uintptr_t lo[8], hi[8];
    int nr;
} LPlug;

static LPlug LPG[32];
static int NLPG, NLPLOAD, NOPLUG, PLSELF;
static char PLD[4200], PLCRASHP[4200], PLLOADP[4200];

static int plInListL(const char *list, const char *nm) {
    if (!list) return 0;
    size_t L = strlen(nm);
    if (!L) return 0;
    for (const char *q = list; (q = strstr(q, nm)); q += L)
        if ((q == list || q[-1] == '\n') && (q[L] == '\r' || q[L] == '\n' || !q[L])) return 1;
    return 0;
}

/* 공식 플러그인 묶음 (설치본 bin/../plugins/<id>/) 을 플러그인 폴더에 풂 — Windows 의 plBundled 와 같음
 *   기록 plugins/_bundled.txt (한 줄 = id) · 처음 보는 것 = 넣음 (git 은 켬) · 이미 있는 것 = 새 판으로 바꿈 · 지운
 *     것은 되살리지 않음 */
static int cpTree(const char *src, const char *dst) {
    struct stat st;
    if (stat(src, &st)) return 0;
    if (S_ISDIR(st.st_mode)) {
        mkdir(dst, 0755);
        DIR *d = opendir(src);
        struct dirent *e;
        if (!d) return 0;
        while ((e = readdir(d))) {
            if (e->d_name[0] == '.') continue;
            char a[4400], b[4400];
            snprintf(a, sizeof a, "%s/%s", src, e->d_name);
            snprintf(b, sizeof b, "%s/%s", dst, e->d_name);
            cpTree(a, b);
        }
        closedir(d);
        return 1;
    }
    FILE *i = fopen(src, "rb");
    if (!i) return 0;
    FILE *o = fopen(dst, "wb");
    if (!o) {
        fclose(i);
        return 0;
    }
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, i)) > 0) fwrite(buf, 1, n, o);
    fclose(i);
    fclose(o);
    chmod(dst, st.st_mode & 0777);
    return 1;
}

static void plBundledL(void) {
    char self[3800];
    ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n <= 0) return;
    self[n] = 0;
    char *sl = strrchr(self, '/');
    if (!sl) return;
    *sl = 0;
    char bd[4000];
    snprintf(bd, sizeof bd, "%s/../plugins", self);
    DIR *d = opendir(bd);
    if (!d) return;
    char pd[4200], rec[4300];
    cfgPath(pd, sizeof pd, "plugins");
    mkdir(pd, 0755);
    snprintf(rec, sizeof rec, "%s/_bundled.txt", pd);
    char *seenL = slurp(rec, NULL);
    struct dirent *e;
    FILE *rf = NULL;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char src[4400], dst[4400];
        snprintf(src, sizeof src, "%s/%s", bd, e->d_name);
        snprintf(dst, sizeof dst, "%s/%s", pd, e->d_name);
        struct stat st;
        if (stat(src, &st) || !S_ISDIR(st.st_mode)) continue;
        int seen = plInListL(seenL, e->d_name), have = !stat(dst, &st);
        if (!seen) {
            if (!have) {
                cpTree(src, dst);
                logf_("[jbdev] 공식 플러그인을 넣었습니다: %s", e->d_name);
                if (!strcmp(e->d_name, "git") || !strcmp(e->d_name, "guide")) {
                    char lp[4200];
                    cfgPath(lp, sizeof lp, "plugins.txt");
                    char *l = slurp(lp, NULL);
                    if (!plInListL(l, e->d_name)) {
                        FILE *f = fopen(lp, "a");
                        if (f) {
                            fprintf(f, "%s\n", e->d_name);
                            fclose(f);
                        }
                    }
                    free(l);
                }
            }
            if (!rf) rf = fopen(rec, "a");
            if (rf) fprintf(rf, "%s\n", e->d_name);
        } else if (have) cpTree(src, dst); /* 새 판 */
    }
    if (rf) fclose(rf);
    closedir(d);
    free(seenL);
}

static int plFindL(const char *id) {
    for (int i = 0; i < NLPG; i++)
        if (!strcmp(LPG[i].id, id)) return i;
    return -1;
}

static int lpCmp(const void *a, const void *b) { return strcmp(((const LPlug *)a)->id, ((const LPlug *)b)->id); }

static void plScanL(void) {
    NLPG = 0;
    cfgPath(PLD, sizeof PLD, "plugins");
    mkdir(PLD, 0755);
    char lp[4200];
    cfgPath(lp, sizeof lp, "plugins.txt");
    char *list = slurp(lp, NULL);
    DIR *d = opendir(PLD);
    struct dirent *e;
    while (d && (e = readdir(d)) && NLPG < 32) {
        if (e->d_name[0] == '.' || e->d_name[0] == '_') continue;
        LPlug *p = &LPG[NLPG];
        memset(p, 0, sizeof *p);
        char full[4400];
        snprintf(full, sizeof full, "%s/%s", PLD, e->d_name);
        struct stat st;
        if (stat(full, &st)) continue;
        if (S_ISDIR(st.st_mode)) { /* .jbp 로 설치한 폴더 */
            char jp[4500];
            snprintf(jp, sizeof jp, "%s/plugin.json", full);
            char *js = slurp(jp, NULL);
            if (!js) continue;
            JbpInfo in;
            char err[300];
            int bad = jbpInfoParse(js, &in, err, sizeof err);
            free(js);
            if (bad) continue;
            snprintf(p->id, sizeof p->id, "%s", e->d_name);
            snprintf(p->title, sizeof p->title, "%s", in.name);
            snprintf(p->parent, sizeof p->parent, "%s", in.parent);
            snprintf(p->ver, sizeof p->ver, "%s", in.version);
            if (in.jdhMin[0] || in.jdhMax[0]) snprintf(p->range, sizeof p->range, "%s ~ %s", in.jdhMin, in.jdhMax);
            p->verBad = jbpVerFit(&in, JDH_VERSION);
            char lib[300];
            if (in.so[0]) snprintf(lib, sizeof lib, "%s", in.so);
            else {
                snprintf(lib, sizeof lib, "%s", in.dll);
                size_t L = strlen(lib);
                if (L > 4 && !strcasecmp(lib + L - 4, ".dll")) strcpy(lib + L - 4, ".so");
            }
            /* Windows 용 DLL 만 든 묶음 */
            snprintf(p->path, sizeof p->path, "%s/%s", full, lib);
            if (access(p->path, R_OK)) p->noLib = 1;
        } else {
            size_t L = strlen(e->d_name);
            if (L < 4 || strcmp(e->d_name + L - 3, ".so")) continue;
            snprintf(p->id, sizeof p->id, "%s", e->d_name);
            snprintf(p->title, sizeof p->title, "%s", e->d_name);
            snprintf(p->path, sizeof p->path, "%s", full);
        }
        p->on = plInListL(list, p->id);
        NLPG++;
    }
    if (d) closedir(d);
    free(list);
    qsort(LPG, (size_t)NLPG, sizeof *LPG, lpCmp);
}

static void plSaveListL(void) {
    char lp[4200];
    cfgPath(lp, sizeof lp, "plugins.txt");
    FILE *f = fopen(lp, "w");
    if (!f) return;
    for (int i = 0; i < NLPG; i++)
        if (LPG[i].on) fprintf(f, "%s\n", LPG[i].id);
    fclose(f);
}

static void plCascadeOffL(void) { /* 부모가 꺼지면 자식도 */
    for (int ch = 1, g = 0; ch && g < 8; g++) {
        ch = 0;
        for (int i = 0; i < NLPG; i++)
            if (LPG[i].on && LPG[i].parent[0]) {
                int q = plFindL(LPG[i].parent);
                if (q >= 0 && !LPG[q].on) {
                    LPG[i].on = 0;
                    ch = 1;
                }
            }
    }
}

/* 멈춤 지킴: 처리기 안에서는 힙 · 잠금 없이 (미리 만든 경로 · open · write) */
static int plOwnerL(uintptr_t a) {
    for (int i = 0; i < NLPG; i++)
        if (LPG[i].mod)
            for (int r = 0; r < LPG[i].nr; r++)
                if (a >= LPG[i].lo[r] && a < LPG[i].hi[r]) return i;
    return -1;
}

static void plMarkL(const char *path, const char *id, int append) {
    int fd = open(path, O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC), 0644);
    if (fd < 0) return;
    if (write(fd, id, strlen(id)) < 0 || write(fd, "\n", 1) < 0) {
    }
    fsync(fd);
    close(fd);
}
static struct sigaction PLOLD[32];
static volatile sig_atomic_t PLCRASHED;

static void plSig(int sig, siginfo_t *si, void *ucv) {
    (void)si;
    if (!PLCRASHED) {
        PLCRASHED = 1;
        int who = -1;
        ucontext_t *uc = ucv;
        (void)uc;
#if defined(__x86_64__)
        who = plOwnerL((uintptr_t)uc->uc_mcontext.gregs[REG_RIP]);
#elif defined(__aarch64__)
        who = plOwnerL((uintptr_t)uc->uc_mcontext.pc);
#endif
        if (who < 0) {
            void *bt[64];
            int n = backtrace(bt, 64);
            for (int k = 0; k < n && who < 0; k++) who = plOwnerL((uintptr_t)bt[k]);
        }
        if (who >= 0) plMarkL(PLCRASHP, LPG[who].id, 1);
        if (PLSELF) _exit(3); /* 시험: 바로 끝 */
    }
    sigaction(sig, &PLOLD[sig], NULL);
    raise(sig); /* 원래대로 (코어 · 끝) */
}

static void plSigInstall(void) {
    /* 스택 넘침에서도 */
    static char alt[65536];
    stack_t ss = {.ss_sp = alt, .ss_size = sizeof alt, .ss_flags = 0};
    sigaltstack(&ss, NULL);
    {
        void *bt[4];
        backtrace(bt, 4);
    } /* backtrace 가 쓰는 라이브러리를 미리 불러 둠 (처리기 안에서 malloc 하지 않게) */
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = plSig;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    const int sigs[5] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
    for (int k = 0; k < 5; k++) sigaction(sigs[k], &sa, &PLOLD[sigs[k]]);
}

static void plCrashApplyL(void) { /* 지난번에 멈추게 한 플러그인을 끔 */
    const char *ps[2] = {PLCRASHP, PLLOADP};
    char names[700] = "";
    int off = 0;
    for (int j = 0; j < 2; j++) {
        char *b = slurp(ps[j], NULL);
        if (!b) continue;
        for (char *ln = b, *nx; ln && *ln; ln = nx) {
            nx = strchr(ln, '\n');
            if (nx) *nx++ = 0;
            ln[strcspn(ln, "\r ")] = 0;
            int k = plFindL(ln);
            if (k < 0 || !LPG[k].on) continue;
            LPG[k].on = 0;
            LPG[k].crashOff = 1;
            off++;
            size_t L = strlen(names);
            snprintf(names + L, sizeof names - L, "%s%s", L ? ", " : "", LPG[k].title);
        }
        free(b);
        unlink(ps[j]);
    }
    if (!off) return;
    plCascadeOffL();
    plSaveListL();
    if (PLSELF) printf("[selftest] plugin crash off=%s\n", names);
    logf_("⚠ 지난번에 Dev. 를 멈추게 한 플러그인을 껐습니다: %s (다시 켜려면 설정 → 플러그인)", names);
    snprintf(STATUSMSG, sizeof STATUSMSG, "⚠ 멈추게 한 플러그인을 껐습니다: %s", names);
}

typedef struct {
    uintptr_t base;
    LPlug *p;
} PhdrQ;

/* 불러온 .so 의 주소 범위 (멈춘 곳이 그 플러그인인지) */
static int phdrCb(struct dl_phdr_info *info, size_t sz, void *ud) {
    (void)sz;
    PhdrQ *q = ud;
    if ((uintptr_t)info->dlpi_addr != q->base) return 0;
    for (int i = 0; i < info->dlpi_phnum && q->p->nr < 8; i++)
        if (info->dlpi_phdr[i].p_type == PT_LOAD) {
            uintptr_t lo = info->dlpi_addr + info->dlpi_phdr[i].p_vaddr;
            q->p->lo[q->p->nr] = lo;
            q->p->hi[q->p->nr++] = lo + info->dlpi_phdr[i].p_memsz;
        }
    return 1;
}

/* ---------- 호스트 (JdhHost) ---------- */
static JdhHost HOSTL;

typedef struct {
    char *menu, *keys;
    KeySym ks;
    int mods;
    JdhCmdFn fn;
    void *ud;
} LPlCmd;

static LPlCmd LPC[64];
static int NLPC;

typedef struct {
    JdhEvFn fn;
    JdhEvFnU fu;
    void *ud;
} LPlEv;

static LPlEv LPE[64];
static int NLPE;

static void plFire(int ev, const char *arg) { /* OS 공통 (UTF-8) 은 그대로 · 예전 (wchar_t) 은 바꿔서 */
    if (!NLPE) return;
    wchar_t *w = NULL;
    for (int i = 0; i < NLPE; i++) {
        if (LPE[i].fu) LPE[i].fu(ev, arg ? arg : "", LPE[i].ud);
        else {
            if (!w) w = u2w(arg);
            LPE[i].fn(ev, w, LPE[i].ud);
        }
    }
    free(w);
}

/* OS 공통 칸 (UTF-8) — 리눅스 Dev. 는 원래 UTF-8 이라 그대로 · 예전 wchar_t 칸은 아래에서 바꿔 부름 */
static void uLogL(const char *t) { logf_("%s", t ? t : ""); }

static void uStatusL(const char *t) {
    snprintf(STATUSMSG, sizeof STATUSMSG, "%s", t ? t : "");
    drawStatus();
}

static int plKeysL(const char *k, KeySym *ks,
                   int *mods) { /* "Ctrl+Shift+K" · "Alt+F9" · "F12" → 키 + Ctrl(1) Shift(2) Alt(4) */
    *ks = 0;
    *mods = 0;
    if (!k || !*k) return 0;
    char b[64];
    snprintf(b, sizeof b, "%s", k);
    for (char *t = b, *nx; t && *t; t = nx) {
        nx = strchr(t, '+');
        if (nx) *nx++ = 0;
        while (*t == ' ') t++;
        if (!strcasecmp(t, "Ctrl")) *mods |= 1;
        else if (!strcasecmp(t, "Shift")) *mods |= 2;
        else if (!strcasecmp(t, "Alt")) *mods |= 4;
        else if ((t[0] == 'F' || t[0] == 'f') && t[1] >= '1' && t[1] <= '9') {
            int n = atoi(t + 1);
            if (n >= 1 && n <= 24) *ks = XK_F1 + n - 1;
        } else if (t[0] && !t[1]) *ks = (KeySym)(unsigned char)(t[0] >= 'A' && t[0] <= 'Z' ? t[0] + 32 : t[0]);
        else *ks = XStringToKeysym(t);
    }
    return *ks != 0;
}

static int uCommandL(const char *menu, const char *keys, JdhCmdFn fn, void *ud) {
    if (!fn || NLPC >= 64) return 0;
    LPlCmd *c = &LPC[NLPC];
    c->menu = strdup(menu ? menu : "");
    c->keys = strdup(keys ? keys : "");
    plKeysL(c->keys, &c->ks, &c->mods);
    c->fn = fn;
    c->ud = ud;
    return ++NLPC;
}

static int plKeyHit(KeySym ks, unsigned st) { /* 플러그인 단축키면 1 (Dev. 보다 먼저) */
    if (!NLPC || !ks) return 0;
    KeySym lo = ks, up;
    XConvertCase(ks, &lo, &up);
    int m = ((st & ControlMask) ? 1 : 0) | ((st & ShiftMask) ? 2 : 0) | ((st & Mod1Mask) ? 4 : 0);
    for (int i = 0; i < NLPC; i++)
        if (LPC[i].ks && LPC[i].ks == lo && LPC[i].mods == m) {
            LPC[i].fn(LPC[i].ud);
            return 1;
        }
    return 0;
}
