/* JawBreaker Dev. 리눅스판 — 플러그인 (4단계)
 *   jbdev.c 가 #include 함 (같은 static 을 씀) · 헤더 = sdk/jdh_plugin.h (API II 에 덧붙인 cv* 로 Windows · 리눅스 같은 소스)
 *   폴더 = ~/.config/jdh/plugins (jdh plugin install 과 같은 곳)
 *     <id>/plugin.json + "so" (없으면 "dll" 의 .dll → .so) · 또는 낱개 *.so
 *   켜진 목록 = ~/.config/jdh/plugins.txt (한 줄에 id) — 설정 메뉴 「플러그인」 에서 켜고 끔 (다음에 열 때부터)
 *   지킴 (Windows 0.10.1 과 같음): 불러오는 중 · 그 뒤 플러그인 코드에서 멈추면 다음에 열 때 그 플러그인을 끔
 *   Win32 칸 (main · edit · panel · view · side · tabView …) 은 NULL — 플러그인은 cv* 로 그림 */
#include <dlfcn.h>
#include <link.h>
#include <execinfo.h>
#include <wchar.h>
#include <ucontext.h>

static uint32_t crPx(JdhColor c) { return (uint32_t)(((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF)); }   /* COLORREF (0x00BBGGRR) → 화면 (0x00RRGGBB) */
static JdhColor pxCr(uint32_t p) { return ((p & 0xFF) << 16) | (p & 0xFF00) | ((p >> 16) & 0xFF); }
static char *w2u(const wchar_t *w) {   /* wchar_t (리눅스 = UTF-32) → UTF-8 (새 글) */
    if (!w) return strdup("");
    size_t n = wcslen(w); char *o = xmalloc(n * 4 + 1), *q = o;
    for (size_t i = 0; i < n; i++) { uint32_t c = (uint32_t)w[i];
        if (c < 0x80) *q++ = (char)c; else if (c < 0x800) { *q++ = (char)(0xC0 | c >> 6); *q++ = (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { *q++ = (char)(0xE0 | c >> 12); *q++ = (char)(0x80 | ((c >> 6) & 63)); *q++ = (char)(0x80 | (c & 63)); }
        else { *q++ = (char)(0xF0 | c >> 18); *q++ = (char)(0x80 | ((c >> 12) & 63)); *q++ = (char)(0x80 | ((c >> 6) & 63)); *q++ = (char)(0x80 | (c & 63)); } }
    *q = 0; return o;
}
static wchar_t *u2wn(const char *s, size_t n) { wchar_t *o = xmalloc((n + 1) * sizeof(wchar_t)); size_t i = 0, k = 0; while (i < n) o[k++] = (wchar_t)u8next(s, n, &i); o[k] = 0; return o; }
static wchar_t *u2w(const char *s) { return u2wn(s ? s : "", s ? strlen(s) : 0); }
static char *slurp(const char *p, size_t *outn) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return NULL; } char *b = xmalloc((size_t)n + 1); n = (long)fread(b, 1, (size_t)n, f); fclose(f); b[n] = 0; if (outn) *outn = (size_t)n; return b;
}

/* ---------- 목록 · 불러오기 ---------- */
typedef struct { char id[64], title[128], parent[64], ver[32], range[56], path[4200]; int on, verBad, noLib, tried, crashOff; void *mod; void (*stop)(void); uintptr_t lo[8], hi[8]; int nr; } LPlug;
static LPlug LPG[32]; static int NLPG, NLPLOAD, NOPLUG, PLSELF;
static char PLD[4200], PLCRASHP[4200], PLLOADP[4200];
static int plInListL(const char *list, const char *nm) {
    if (!list) return 0; size_t L = strlen(nm); if (!L) return 0;
    for (const char *q = list; (q = strstr(q, nm)); q += L) if ((q == list || q[-1] == '\n') && (q[L] == '\r' || q[L] == '\n' || !q[L])) return 1;
    return 0;
}
/* 공식 플러그인 묶음 (설치본 bin/../plugins/<id>/) 을 플러그인 폴더에 풂 — Windows 의 plBundled 와 같음
 *   기록 plugins/_bundled.txt (한 줄 = id) · 처음 보는 것 = 넣음 (git 은 켬) · 이미 있는 것 = 새 판으로 바꿈 · 지운 것은 되살리지 않음 */
static int cpTree(const char *src, const char *dst) {
    struct stat st; if (stat(src, &st)) return 0;
    if (S_ISDIR(st.st_mode)) { mkdir(dst, 0755); DIR *d = opendir(src); struct dirent *e; if (!d) return 0;
        while ((e = readdir(d))) { if (e->d_name[0] == '.') continue; char a[4400], b[4400]; snprintf(a, sizeof a, "%s/%s", src, e->d_name); snprintf(b, sizeof b, "%s/%s", dst, e->d_name); cpTree(a, b); }
        closedir(d); return 1; }
    FILE *i = fopen(src, "rb"); if (!i) return 0; FILE *o = fopen(dst, "wb"); if (!o) { fclose(i); return 0; }
    char buf[65536]; size_t n; while ((n = fread(buf, 1, sizeof buf, i)) > 0) fwrite(buf, 1, n, o);
    fclose(i); fclose(o); chmod(dst, st.st_mode & 0777); return 1;
}
static void plBundledL(void) {
    char self[3800]; ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); if (n <= 0) return; self[n] = 0;
    char *sl = strrchr(self, '/'); if (!sl) return; *sl = 0;
    char bd[4000]; snprintf(bd, sizeof bd, "%s/../plugins", self); DIR *d = opendir(bd); if (!d) return;
    char pd[4200], rec[4300]; cfgPath(pd, sizeof pd, "plugins"); mkdir(pd, 0755); snprintf(rec, sizeof rec, "%s/_bundled.txt", pd);
    char *seenL = slurp(rec, NULL); struct dirent *e; FILE *rf = NULL;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char src[4400], dst[4400]; snprintf(src, sizeof src, "%s/%s", bd, e->d_name); snprintf(dst, sizeof dst, "%s/%s", pd, e->d_name);
        struct stat st; if (stat(src, &st) || !S_ISDIR(st.st_mode)) continue;
        int seen = plInListL(seenL, e->d_name), have = !stat(dst, &st);
        if (!seen) {
            if (!have) { cpTree(src, dst); logf_("[jbdev] 공식 플러그인을 넣었습니다: %s", e->d_name);
                if (!strcmp(e->d_name, "git") || !strcmp(e->d_name, "guide")) { char lp[4200]; cfgPath(lp, sizeof lp, "plugins.txt"); char *l = slurp(lp, NULL); if (!plInListL(l, e->d_name)) { FILE *f = fopen(lp, "a"); if (f) { fprintf(f, "%s\n", e->d_name); fclose(f); } } free(l); } }
            if (!rf) rf = fopen(rec, "a"); if (rf) fprintf(rf, "%s\n", e->d_name);
        } else if (have) cpTree(src, dst);   /* 새 판 */
    }
    if (rf) fclose(rf); closedir(d); free(seenL);
}
static int plFindL(const char *id) { for (int i = 0; i < NLPG; i++) if (!strcmp(LPG[i].id, id)) return i; return -1; }
static int lpCmp(const void *a, const void *b) { return strcmp(((const LPlug *)a)->id, ((const LPlug *)b)->id); }
static void plScanL(void) {
    NLPG = 0; cfgPath(PLD, sizeof PLD, "plugins"); mkdir(PLD, 0755);
    char lp[4200]; cfgPath(lp, sizeof lp, "plugins.txt"); char *list = slurp(lp, NULL);
    DIR *d = opendir(PLD); struct dirent *e;
    while (d && (e = readdir(d)) && NLPG < 32) {
        if (e->d_name[0] == '.' || e->d_name[0] == '_') continue;
        LPlug *p = &LPG[NLPG]; memset(p, 0, sizeof *p); char full[4400]; snprintf(full, sizeof full, "%s/%s", PLD, e->d_name); struct stat st; if (stat(full, &st)) continue;
        if (S_ISDIR(st.st_mode)) {   /* .jbp 로 설치한 폴더 */
            char jp[4500]; snprintf(jp, sizeof jp, "%s/plugin.json", full); char *js = slurp(jp, NULL); if (!js) continue;
            JbpInfo in; char err[300]; int bad = jbpInfoParse(js, &in, err, sizeof err); free(js); if (bad) continue;
            snprintf(p->id, sizeof p->id, "%s", e->d_name); snprintf(p->title, sizeof p->title, "%s", in.name); snprintf(p->parent, sizeof p->parent, "%s", in.parent); snprintf(p->ver, sizeof p->ver, "%s", in.version);
            if (in.jdhMin[0] || in.jdhMax[0]) snprintf(p->range, sizeof p->range, "%s ~ %s", in.jdhMin, in.jdhMax);
            p->verBad = jbpVerFit(&in, JDH_VERSION);
            char lib[300]; if (in.so[0]) snprintf(lib, sizeof lib, "%s", in.so); else { snprintf(lib, sizeof lib, "%s", in.dll); size_t L = strlen(lib); if (L > 4 && !strcasecmp(lib + L - 4, ".dll")) strcpy(lib + L - 4, ".so"); }
            snprintf(p->path, sizeof p->path, "%s/%s", full, lib); if (access(p->path, R_OK)) p->noLib = 1;   /* Windows 용 DLL 만 든 묶음 */
        } else {
            size_t L = strlen(e->d_name); if (L < 4 || strcmp(e->d_name + L - 3, ".so")) continue;
            snprintf(p->id, sizeof p->id, "%s", e->d_name); snprintf(p->title, sizeof p->title, "%s", e->d_name); snprintf(p->path, sizeof p->path, "%s", full);
        }
        p->on = plInListL(list, p->id); NLPG++;
    }
    if (d) closedir(d);
    free(list); qsort(LPG, (size_t)NLPG, sizeof *LPG, lpCmp);
}
static void plSaveListL(void) {
    char lp[4200]; cfgPath(lp, sizeof lp, "plugins.txt"); FILE *f = fopen(lp, "w"); if (!f) return;
    for (int i = 0; i < NLPG; i++) if (LPG[i].on) fprintf(f, "%s\n", LPG[i].id);
    fclose(f);
}
static void plCascadeOffL(void) {   /* 부모가 꺼지면 자식도 */
    for (int ch = 1, g = 0; ch && g < 8; g++) { ch = 0; for (int i = 0; i < NLPG; i++) if (LPG[i].on && LPG[i].parent[0]) { int q = plFindL(LPG[i].parent); if (q >= 0 && !LPG[q].on) { LPG[i].on = 0; ch = 1; } } }
}
/* 멈춤 지킴: 처리기 안에서는 힙 · 잠금 없이 (미리 만든 경로 · open · write) */
static int plOwnerL(uintptr_t a) { for (int i = 0; i < NLPG; i++) if (LPG[i].mod) for (int r = 0; r < LPG[i].nr; r++) if (a >= LPG[i].lo[r] && a < LPG[i].hi[r]) return i; return -1; }
static void plMarkL(const char *path, const char *id, int append) {
    int fd = open(path, O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC), 0644); if (fd < 0) return;
    if (write(fd, id, strlen(id)) < 0 || write(fd, "\n", 1) < 0) {} fsync(fd); close(fd);
}
static struct sigaction PLOLD[32]; static volatile sig_atomic_t PLCRASHED;
static void plSig(int sig, siginfo_t *si, void *ucv) {
    (void)si;
    if (!PLCRASHED) {
        PLCRASHED = 1; int who = -1; ucontext_t *uc = ucv; (void)uc;
#if defined(__x86_64__)
        who = plOwnerL((uintptr_t)uc->uc_mcontext.gregs[REG_RIP]);
#elif defined(__aarch64__)
        who = plOwnerL((uintptr_t)uc->uc_mcontext.pc);
#endif
        if (who < 0) { void *bt[64]; int n = backtrace(bt, 64); for (int k = 0; k < n && who < 0; k++) who = plOwnerL((uintptr_t)bt[k]); }
        if (who >= 0) plMarkL(PLCRASHP, LPG[who].id, 1);
        if (PLSELF) _exit(3);   /* 시험: 바로 끝 */
    }
    sigaction(sig, &PLOLD[sig], NULL); raise(sig);   /* 원래대로 (코어 · 끝) */
}
static void plSigInstall(void) {
    static char alt[65536]; stack_t ss = { .ss_sp = alt, .ss_size = sizeof alt, .ss_flags = 0 }; sigaltstack(&ss, NULL);   /* 스택 넘침에서도 */
    { void *bt[4]; backtrace(bt, 4); }   /* backtrace 가 쓰는 라이브러리를 미리 불러 둠 (처리기 안에서 malloc 하지 않게) */
    struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_sigaction = plSig; sa.sa_flags = SA_SIGINFO | SA_ONSTACK; sigemptyset(&sa.sa_mask);
    const int sigs[5] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT }; for (int k = 0; k < 5; k++) sigaction(sigs[k], &sa, &PLOLD[sigs[k]]);
}
static void plCrashApplyL(void) {   /* 지난번에 멈추게 한 플러그인을 끔 */
    const char *ps[2] = { PLCRASHP, PLLOADP }; char names[700] = ""; int off = 0;
    for (int j = 0; j < 2; j++) {
        char *b = slurp(ps[j], NULL); if (!b) continue;
        for (char *ln = b, *nx; ln && *ln; ln = nx) { nx = strchr(ln, '\n'); if (nx) *nx++ = 0; ln[strcspn(ln, "\r ")] = 0; int k = plFindL(ln); if (k < 0 || !LPG[k].on) continue;
            LPG[k].on = 0; LPG[k].crashOff = 1; off++; size_t L = strlen(names); snprintf(names + L, sizeof names - L, "%s%s", L ? ", " : "", LPG[k].title); }
        free(b); unlink(ps[j]);
    }
    if (!off) return;
    plCascadeOffL(); plSaveListL();
    if (PLSELF) printf("[selftest] plugin crash off=%s\n", names);
    logf_("⚠ 지난번에 Dev. 를 멈추게 한 플러그인을 껐습니다: %s (다시 켜려면 설정 → 플러그인)", names);
    snprintf(STATUSMSG, sizeof STATUSMSG, "⚠ 멈추게 한 플러그인을 껐습니다: %s", names);
}
typedef struct { uintptr_t base; LPlug *p; } PhdrQ;
static int phdrCb(struct dl_phdr_info *info, size_t sz, void *ud) {   /* 불러온 .so 의 주소 범위 (멈춘 곳이 그 플러그인인지) */
    (void)sz; PhdrQ *q = ud; if ((uintptr_t)info->dlpi_addr != q->base) return 0;
    for (int i = 0; i < info->dlpi_phnum && q->p->nr < 8; i++) if (info->dlpi_phdr[i].p_type == PT_LOAD) { uintptr_t lo = info->dlpi_addr + info->dlpi_phdr[i].p_vaddr; q->p->lo[q->p->nr] = lo; q->p->hi[q->p->nr++] = lo + info->dlpi_phdr[i].p_memsz; }
    return 1;
}

/* ---------- 호스트 (JdhHost) ---------- */
static JdhHost HOSTL;
typedef struct { char *menu, *keys; KeySym ks; int mods; JdhCmdFn fn; void *ud; } LPlCmd;
static LPlCmd LPC[64]; static int NLPC;
typedef struct { JdhEvFn fn; JdhEvFnU fu; void *ud; } LPlEv;
static LPlEv LPE[64]; static int NLPE;
static void plFire(int ev, const char *arg) {   /* OS 공통 (UTF-8) 은 그대로 · 예전 (wchar_t) 은 바꿔서 */
    if (!NLPE) return; wchar_t *w = NULL;
    for (int i = 0; i < NLPE; i++) { if (LPE[i].fu) LPE[i].fu(ev, arg ? arg : "", LPE[i].ud); else { if (!w) w = u2w(arg); LPE[i].fn(ev, w, LPE[i].ud); } }
    free(w);
}
/* OS 공통 칸 (UTF-8) — 리눅스 Dev. 는 원래 UTF-8 이라 그대로 · 예전 wchar_t 칸은 아래에서 바꿔 부름 */
static void uLogL(const char *t) { logf_("%s", t ? t : ""); }
static void uStatusL(const char *t) { snprintf(STATUSMSG, sizeof STATUSMSG, "%s", t ? t : ""); drawStatus(); }
static int plKeysL(const char *k, KeySym *ks, int *mods) {   /* "Ctrl+Shift+K" · "Alt+F9" · "F12" → 키 + Ctrl(1) Shift(2) Alt(4) */
    *ks = 0; *mods = 0; if (!k || !*k) return 0; char b[64]; snprintf(b, sizeof b, "%s", k);
    for (char *t = b, *nx; t && *t; t = nx) { nx = strchr(t, '+'); if (nx) *nx++ = 0; while (*t == ' ') t++;
        if (!strcasecmp(t, "Ctrl")) *mods |= 1; else if (!strcasecmp(t, "Shift")) *mods |= 2; else if (!strcasecmp(t, "Alt")) *mods |= 4;
        else if ((t[0] == 'F' || t[0] == 'f') && t[1] >= '1' && t[1] <= '9') { int n = atoi(t + 1); if (n >= 1 && n <= 24) *ks = XK_F1 + n - 1; }
        else if (t[0] && !t[1]) *ks = (KeySym)(unsigned char)(t[0] >= 'A' && t[0] <= 'Z' ? t[0] + 32 : t[0]);
        else *ks = XStringToKeysym(t); }
    return *ks != 0;
}
static int uCommandL(const char *menu, const char *keys, JdhCmdFn fn, void *ud) {
    if (!fn || NLPC >= 64) return 0; LPlCmd *c = &LPC[NLPC]; c->menu = strdup(menu ? menu : ""); c->keys = strdup(keys ? keys : ""); plKeysL(c->keys, &c->ks, &c->mods); c->fn = fn; c->ud = ud; return ++NLPC;
}
static int plKeyHit(KeySym ks, unsigned st) {   /* 플러그인 단축키면 1 (Dev. 보다 먼저) */
    if (!NLPC || !ks) return 0; KeySym lo = ks, up; XConvertCase(ks, &lo, &up);
    int m = ((st & ControlMask) ? 1 : 0) | ((st & ShiftMask) ? 2 : 0) | ((st & Mod1Mask) ? 4 : 0);
    for (int i = 0; i < NLPC; i++) if (LPC[i].ks && LPC[i].ks == lo && LPC[i].mods == m) { LPC[i].fn(LPC[i].ud); return 1; }
    return 0;
}
static size_t chPos(size_t ci) { size_t n = blen(), p = 0; while (ci && p < n) { p = nextChar(p); ci--; } return p; }   /* 글자 번호 → 바이트 */
static size_t posCh(size_t p) { size_t c = 0; for (size_t i = 0; i < p; i++) if (((unsigned char)bat(i) & 0xC0) != 0x80) c++; return c; }
static size_t bytePos(int b) { size_t n = blen(), p = b < 0 ? 0 : (size_t)b; if (p > n) p = n; while (p > 0 && p < n && ((unsigned char)bat(p) & 0xC0) == 0x80) p--; return p; }   /* 글자 가운데면 그 글자 머리로 */
static char *uTextL(void) { if (CURD < 0 || CVDOC) return NULL; return bcopy_(0, blen()); }
static void uSetTextL(const char *u) { if (CURD < 0 || CVDOC || RO || !u) return; size_t n = strlen(u); replaceRange(0, blen(), u, n, n < CUR ? n : CUR); redrawEdit(!MODIFIED); }
static void uSelL(int *a, int *b) { size_t s = hasSel() ? selA() : CUR, e = hasSel() ? selB() : CUR; if (a) *a = (int)s; if (b) *b = (int)e; }
static void selSet(size_t pa, size_t pb) { SEL = pa == pb ? (size_t)-1 : pa; CUR = pb; ensureVisible(); redrawAll(); }
static void uSelectL(int a, int b) { if (CURD < 0 || CVDOC) return; selSet(bytePos(a), bytePos(b)); }
static void uReplaceL(const char *u) { if (CURD < 0 || CVDOC || RO || !u) return; size_t a = hasSel() ? selA() : CUR, b = hasSel() ? selB() : CUR, n = strlen(u); SEL = (size_t)-1; replaceRange(a, b, u, n, a + n); redrawEdit(!MODIFIED); }
static const char *uFileL(void) { return CURD >= 0 && !CVDOC && PATH && !RO ? PATH : ""; }
static const char *uProjectL(void) { return PROJDIR ? PROJDIR : ""; }
static int uOpenL(const char *u) { struct stat st; int ok = u && stat(u, &st) == 0 && S_ISREG(st.st_mode); if (ok) openDoc(u); return ok; }
static AcItem *PLAC; static int NPLAC;
static void plAcAppend(void) { if (!NPLAC) return; ACI = xrealloc(ACI, sizeof(AcItem) * (size_t)(NACI + NPLAC)); memcpy(ACI + NACI, PLAC, sizeof(AcItem) * (size_t)NPLAC); NACI += NPLAC; }
static void uCompleteL(const char *lib, const char *label, const char *detail, const char *ins, const char *doc) {
    if (!label || !*label) return; PLAC = xrealloc(PLAC, sizeof(AcItem) * (size_t)(NPLAC + 1));
    AcItem a = { strdup(lib && *lib ? lib : "jawbreaker"), strdup(label), "function", strdup(detail ? detail : ""), strdup(ins && *ins ? ins : label), strdup(doc ? doc : "") }; PLAC[NPLAC++] = a;
    if (ACLOADED) { ACI = xrealloc(ACI, sizeof(AcItem) * (size_t)(NACI + 1)); ACI[NACI++] = a; }
}
static char PLDOC[32][4300]; static int NPLDOC;
static void uDocL(const char *title, const char *text) {   /* 「내장 설명서」 맨 끝에 (읽기 전용) — ~/.config/jdh/plugin-docs/<제목>.jbl */
    if (!title || !*title || NPLDOC >= 32) return; char t[200]; snprintf(t, sizeof t, "%s", title); for (char *q = t; *q; q++) if (*q == '/') *q = '_';
    char d[4200]; cfgPath(d, sizeof d, "plugin-docs"); mkdir(d, 0755); snprintf(PLDOC[NPLDOC], sizeof PLDOC[0], "%s/%s.jbl", d, t);
    FILE *f = fopen(PLDOC[NPLDOC], "wb"); if (f) { if (text) fwrite(text, 1, strlen(text), f); fclose(f); NPLDOC++; }
    if (PROJDIR || WELCOME) { treeBuild(); paintTree(); }
}
static void plDocsTree(int *root) {
    for (int i = 0; i < NPLDOC; i++) {
        if (NTN + 2 > TNCAP) { TNCAP = TNCAP ? TNCAP * 2 : 128; TN = xrealloc(TN, sizeof(TNode) * TNCAP); }
        if (*root < 0) { *root = NTN; TN[NTN++] = (TNode){ strdup("내장 설명서"), NULL, 0, 1, PROJDIR == NULL, 1 }; }
        TN[NTN++] = (TNode){ strdup(baseName(PLDOC[i])), strdup(PLDOC[i]), 1, 0, 0, 1 };
    }
}
static void uOnL(JdhEvFnU fn, void *ud) { if (fn && NLPE < 64) LPE[NLPE++] = (LPlEv){ NULL, fn, ud }; }
static void phOnL(JdhEvFn fn, void *ud) { if (fn && NLPE < 64) LPE[NLPE++] = (LPlEv){ fn, NULL, ud }; }
static void phFreeL(void *p) { free(p); }
static JdhColor phColorL(int k) {
    uint32_t c; switch (k) {
    case JDH_C_BG: c = TH.bg; break; case JDH_C_PANEL: c = TH.panel; break; case JDH_C_TEXT: c = TH.text; break; case JDH_C_DIM: c = TH.dim; break; case JDH_C_ACCENT: c = TH.accent; break; case JDH_C_LINE: c = TH.line; break;
    case JDH_C_PANEL2: c = TH.panel2; break; case JDH_C_DEEP: c = TH.deep; break; case JDH_C_ACCENT2: c = TH.accent2; break;
    case JDH_C_KEYWORD: c = SY.pink; break; case JDH_C_TYPE: c = SY.mint; break; case JDH_C_STRING: c = SY.yellow; break; case JDH_C_NUMBER: c = SY.violet; break; case JDH_C_COMMENT: c = SY.com; break; case JDH_C_CODE: c = SY.code; break; case JDH_C_ERROR: c = SY.red; break;
    default: c = TH.text; }
    return (JdhColor)pxCr(c);
}
/* 플러그인 테마 (보기 메뉴의 테마 줄 · 고른 것은 dev-settings 의 ptheme=) */
typedef struct { char *name; int light; JdhColor ui[9], syn[10]; } LPTheme;
static LPTheme LPT[13]; static int NLPT; static char SETPTHEME[128];
static void plThemeApply(int k) {
    PTHEME = k; if (k < 0 || k >= NLPT) { PTHEME = -1; themeApply(THEME); return; }
    themeApply(LPT[k].light ? 2 : 0); uint32_t *ui = (uint32_t *)&TH, *sy = (uint32_t *)&SY;   /* Theme · SynCol 의 차례 = JdhTheme ui · syn 의 차례 */
    for (int i = 0; i < 9; i++) if (LPT[k].ui[i] != JDH_NOCOLOR) ui[i] = crPx(LPT[k].ui[i]);
    for (int i = 0; i < 10; i++) if (LPT[k].syn[i] != JDH_NOCOLOR) sy[i] = crPx(LPT[k].syn[i]);
}
static int uThemeL(const char *name, int light, const JdhColor ui[9], const JdhColor syn[10]) {
    if (!name || !ui || !syn || NLPT >= 13) return 0; LPTheme *p = &LPT[NLPT]; p->name = strdup(name); p->light = light; memcpy(p->ui, ui, sizeof p->ui); memcpy(p->syn, syn, sizeof p->syn);
    if (SETPTHEME[0] && !strcmp(SETPTHEME, p->name)) plThemeApply(NLPT);
    return 3 + NLPT++;
}
static void clearAll_(void) { if (fb) { fill(0, 0, W, H, TH.bg); damage(0, 0, W, H); } }
static void phHideL(int pane, int hidden) {   /* JDH_PANE_* 숨김 · 다시 보임 (프로젝트 · 로그는 숨기기 전 상태로 되돌림) */
    static int keepE = 1, keepL = 1; if (pane < 1 || pane >= 16) return; hidden = hidden != 0; if (PHIDE[pane] == hidden) return; PHIDE[pane] = (unsigned char)hidden;
    if (pane == JDH_PANE_PROJECT) { if (hidden) { keepE = EXPL; EXPL = 0; } else EXPL = keepE; }
    else if (pane == JDH_PANE_LOG) { if (hidden) { keepL = LOGV; LOGV = 0; } else LOGV = keepL; }
    clearAll_(); paintAll(); drawStatus();
}
typedef struct { char icon[16], *tip; JdhCmdFn fn; void *ud; } LPBtn;
static LPBtn LPB[16]; static int NLPB;
static int uButtonL(const char *icon, const char *tip, JdhCmdFn fn, void *ud) {
    if (!fn || NLPB >= 16) return 0; snprintf(LPB[NLPB].icon, sizeof LPB[0].icon, "%s", icon && *icon ? icon : "◆"); LPB[NLPB].tip = strdup(tip ? tip : ""); LPB[NLPB].fn = fn; LPB[NLPB].ud = ud; NLPB++; paintToolbar(); return NLPB;
}
static unsigned char MHIDE[64];   /* menuHide: JDH_M_* 를 숨긴 것 */
static int menuHidden(int cmd) {
    static const int MAP[][2] = { { JDH_M_NEWFILE, C_NEWFILE }, { JDH_M_NEWPROJECT, C_NEWPROJ }, { JDH_M_OPEN, C_OPENDIR }, { JDH_M_SAVE, C_SAVE }, { JDH_M_CLOSEPROJECT, C_CLOSEPROJ }, { JDH_M_CHECK, C_CHECK }, { JDH_M_EXPLORE, C_EXPLORE } };
    for (size_t i = 0; i < sizeof MAP / sizeof *MAP; i++) if (MAP[i][1] == cmd && MAP[i][0] < 64 && MHIDE[MAP[i][0]]) return 1;
    return 0;
}
static void phMenuHideL(int item, int hidden) { if (item > 0 && item < 64) MHIDE[item] = (unsigned char)(hidden != 0); }
static void phRelayoutL(void) { paintAll(); }
static const char *uLangL(void) { return LANGC; }
typedef struct { char id[64], lang[3][8]; char *js[3]; } LTr;
static LTr LTR[32]; static int NLTR;
typedef struct { char *k, *v; wchar_t *w; } LTrS;
static LTrS *LTRS; static int NLTRS;
static LTrS *trFind(const char *id, const char *key) {   /* plugins/<id>/lang/<언어>.json → en → ko → 키 그대로 · 한 번 찾은 것은 둠 (Dev. 가 닫힐 때까지 유효) */
    char ck[400]; snprintf(ck, sizeof ck, "%s\x1f%s\x1f%s", id, LANGC, key);
    for (int i = 0; i < NLTRS; i++) if (!strcmp(LTRS[i].k, ck)) return &LTRS[i];
    int t = -1; for (int i = 0; i < NLTR; i++) if (!strcmp(LTR[i].id, id) && !strcmp(LTR[i].lang[0], LANGC)) t = i;
    if (t < 0 && NLTR < 32) { t = NLTR++; LTr *r = &LTR[t]; memset(r, 0, sizeof *r); snprintf(r->id, sizeof r->id, "%s", id); const char *L3[3] = { LANGC, "en", "ko" };
        for (int j = 0; j < 3; j++) { snprintf(r->lang[j], sizeof r->lang[j], "%s", L3[j]); char p[4600]; snprintf(p, sizeof p, "%s/%s/lang/%s.json", PLD, id, L3[j]); r->js[j] = slurp(p, NULL); } }
    char out[4096] = ""; if (t >= 0) for (int j = 0; j < 3 && !out[0]; j++) if (LTR[t].js[j]) jbpStr(LTR[t].js[j], key, out, sizeof out);
    LTRS = xrealloc(LTRS, sizeof(LTrS) * (size_t)(NLTRS + 1)); LTRS[NLTRS].k = strdup(ck); LTRS[NLTRS].v = strdup(out[0] ? out : key); LTRS[NLTRS].w = NULL; return &LTRS[NLTRS++];
}
static const char *uTrL(const char *id, const char *key) { if (!key) return ""; if (!id) return key; return trFind(id, key)->v; }
typedef struct { char *key, *label; int val; } LPOpt;
static LPOpt LPO[32]; static int NLPO;
typedef struct { char *k; int v; } SetOpt;
static SetOpt SOPT[64]; static int NSOPT;   /* dev-settings 의 popt.<키>= (읽어 둔 것) */
static int uOptionL(const char *key, const char *label, int def) {
    if (!key || NLPO >= 32) return def; LPOpt *o = &LPO[NLPO]; o->key = strdup(key); o->label = strdup(label ? label : key); o->val = def;
    for (int i = 0; i < NSOPT; i++) if (!strcmp(SOPT[i].k, o->key)) o->val = SOPT[i].v;
    NLPO++; return o->val;
}
static int uOptGetL(const char *k) { int v = 0; for (int i = 0; k && i < NLPO; i++) if (!strcmp(LPO[i].key, k)) v = LPO[i].val; return v; }
typedef struct { char *label; JdhCmdFn fn; void *ud; } LPSet;
static LPSet LPS[16]; static int NLPS;
static int uSettingL(const char *label, JdhCmdFn fn, void *ud) { if (!fn || NLPS >= 16) return 0; LPS[NLPS] = (LPSet){ strdup(label ? label : ""), fn, ud }; return ++NLPS; }
static char *RENV[16][2]; static int NRENV;
static void uRunEnvL(const char *n, const char *value) {
    if (!n || strncmp(n, "JDH_RUN_", 8)) return;
    for (int i = 0; i < NRENV; i++) if (!strcmp(RENV[i][0], n)) { free(RENV[i][1]); RENV[i][1] = value && *value ? strdup(value) : NULL; return; }
    if (NRENV < 16 && value && *value) { RENV[NRENV][0] = strdup(n); RENV[NRENV][1] = strdup(value); NRENV++; }
}
static int plRunEmbed(void) { for (int i = 0; i < NRENV; i++) if (RENV[i][1] && !strcmp(RENV[i][0], "JDH_RUN_EMBED")) return 1; return 0; }
static void plRunEnvApply(void) { for (int i = 0; i < NRENV; i++) if (RENV[i][1]) setenv(RENV[i][0], RENV[i][1], 1); }   /* fork 한 자식에서 */
static int phRunL(void) { runStart(0); return RUNPID != 0; }
static void phStopL(void) { runStop(); }
static int phRunningL(void) { return RUNPID != 0; }
static void *uPluginL(const char *id) { int k = id ? plFindL(id) : -1; return k >= 0 ? LPG[k].mod : NULL; }
static void *uSymL(void *mod, const char *name) { return mod && name ? dlsym(mod, name) : NULL; }
/* 예전 (wchar_t) 칸 — 리눅스에서도 같은 헤더로 빌드한 API II 플러그인을 위해 (wchar_t = UTF-32) · UTF-8 로 바꿔 위 칸을 부름 */
#define W2U_(w, body) do { char *u_ = w2u(w); body; free(u_); } while (0)
static void phLogL(const wchar_t *t) { W2U_(t, uLogL(u_)); }
static void phStatusL(const wchar_t *t) { W2U_(t, uStatusL(u_)); }
static int phCommandL(const wchar_t *menu, const wchar_t *keys, JdhCmdFn fn, void *ud) { char *m = w2u(menu), *k = w2u(keys); int r = uCommandL(m, k, fn, ud); free(m); free(k); return r; }
static wchar_t *phTextL(void) { char *t = uTextL(); if (!t) return NULL; wchar_t *w = u2w(t); free(t); return w; }
static void phSetTextL(const wchar_t *w) { W2U_(w, uSetTextL(u_)); }
static void phSelL(int *a, int *b) { size_t s = hasSel() ? selA() : CUR, e = hasSel() ? selB() : CUR; if (a) *a = (int)posCh(s); if (b) *b = (int)posCh(e); }   /* 글자 번호 (wchar_t 한 칸 = 한 글자) */
static void phSelectL(int a, int b) { if (CURD < 0 || CVDOC) return; selSet(chPos((size_t)(a < 0 ? 0 : a)), chPos((size_t)(b < 0 ? 0 : b))); }
static void phReplaceL(const wchar_t *w) { W2U_(w, uReplaceL(u_)); }
static wchar_t *WFILE, *WPROJ, *WLANG;
static const wchar_t *phFileL(void) { free(WFILE); WFILE = u2w(uFileL()); return WFILE; }
static const wchar_t *phProjectL(void) { free(WPROJ); WPROJ = u2w(uProjectL()); return WPROJ; }
static int phOpenL(const wchar_t *w) { char *u = w2u(w); int r = uOpenL(u); free(u); return r; }
static void phCompleteL(const wchar_t *lib, const wchar_t *label, const wchar_t *detail, const wchar_t *ins, const wchar_t *doc) {
    char *a = w2u(lib), *b = w2u(label), *c = w2u(detail), *d = w2u(ins), *e = w2u(doc); uCompleteL(a, b, c, d, e); free(a); free(b); free(c); free(d); free(e);
}
static void phDocL(const wchar_t *title, const wchar_t *text) { char *a = w2u(title), *b = w2u(text); uDocL(a, b); free(a); free(b); }
static int phThemeL(const JdhTheme *t) { if (!t || !t->name) return 0; char *n = w2u(t->name); int r = uThemeL(n, t->light, t->ui, t->syn); free(n); return r; }
static int phButtonL(const wchar_t *icon, const wchar_t *tip, JdhCmdFn fn, void *ud) { char *a = w2u(icon), *b = w2u(tip); int r = uButtonL(a, b, fn, ud); free(a); free(b); return r; }
static const wchar_t *phLangL(void) { free(WLANG); WLANG = u2w(LANGC); return WLANG; }
static const wchar_t *phTrL(const wchar_t *idw, const wchar_t *keyw) {
    if (!idw || !keyw) return keyw ? keyw : L""; char *id = w2u(idw), *key = w2u(keyw); LTrS *s = trFind(id, key); free(id); free(key);
    if (!s->w) s->w = u2w(s->v); return s->w;
}
static int phOptionL(const wchar_t *key, const wchar_t *label, int def) { char *a = w2u(key), *b = label ? w2u(label) : NULL; int r = uOptionL(a, b, def); free(a); free(b); return r; }
static int phOptGetL(const wchar_t *key) { char *k = w2u(key); int v = uOptGetL(k); free(k); return v; }
static int phSettingL(const wchar_t *label, JdhCmdFn fn, void *ud) { char *a = w2u(label); int r = uSettingL(a, fn, ud); free(a); return r; }
static void phRunEnvL(const wchar_t *name, const wchar_t *value) { char *a = w2u(name), *b = value ? w2u(value) : NULL; uRunEnvL(a, b); free(a); free(b); }
static HMODULE phPluginL(const wchar_t *idw) { char *id = w2u(idw); void *m = uPluginL(id); free(id); return m; }   /* 리눅스: dlopen 핸들 → dlsym */

/* ---------- 어디서나 그리기 (cv*) ---------- */
struct JdhCanvas { int x, y, w, h; };
enum { CV_PANEL, CV_SIDE, CV_TAB };
typedef struct { int kind, lw, lh, hover; char *title, icon[16]; JdhDrawFn draw; JdhInputFn input; void *ud; Window nat; int nx, ny, nw, nh, nmapped; } CvWin;   /* nat = cvNative 의 X 창 (게임 창을 끼울 곳) */
static CvWin CVW[32]; static int NCVW, SIDESEL = -1, KFOCUS, CVBUSY, CVPEND, CVHOVER;   /* LEFTSEL = 왼쪽에 보이는 도구 창 (-1 = 프로젝트) · SIDESEL = 펼친 사이드바 · KFOCUS = 키를 받는 cv */
#define RSTW_ US(40)
#define SIDEW_ US(320)
#define RSTW (PHIDE[JDH_PANE_RIGHT] ? 0 : RSTW_)
static int sideX0(void) { return SIDEMAXL == 2 ? STW : SIDEMAXL == 1 ? EX : W - RSTW - SIDEW_; }
static int sideH(void) { return (SIDEMAXL == 1 && LOGV ? RT_ : H - SBH) - TBH; }
static int plRightW(void) { if (PHIDE[JDH_PANE_RIGHT]) return 0; int any = 0; for (int i = 0; i < NCVW; i++) any |= CVW[i].kind == CV_SIDE; return any ? RSTW + (SIDESEL >= 0 ? SIDEW_ : 0) : 0; }
static int cvAdd(int kind, const char *title, const char *icon, JdhDrawFn draw, JdhInputFn input, void *ud) {
    if (!draw || NCVW >= 32) return 0; CvWin *c = &CVW[NCVW]; memset(c, 0, sizeof *c); c->kind = kind; c->title = strdup(title ? title : ""); c->draw = draw; c->input = input; c->ud = ud;
    snprintf(c->icon, sizeof c->icon, "%s", icon && *icon ? icon : "◆");
    NCVW++; if (kind != CV_TAB) paintAll(); return NCVW;
}
static int phCvPanel(const char *t, const char *i, JdhDrawFn d, JdhInputFn in, void *ud) { return cvAdd(CV_PANEL, t, i, d, in, ud); }
static int phCvSide(const char *t, const char *i, JdhDrawFn d, JdhInputFn in, void *ud) { return cvAdd(CV_SIDE, t, i, d, in, ud); }
static int phCvTab(const char *t, JdhDrawFn d, JdhInputFn in, void *ud) { return cvAdd(CV_TAB, t, NULL, d, in, ud); }
static void cvTabOpen(int id, int show) {
    for (int i = 0; i < NDOC; i++) if ((i == CURD ? CVDOC : DOCS[i].cv) == id) { if (show && i != CURD) { docOut(); docIn(i); } paintAll(); title(); return; }
    int was = CURD; docOut(); DOCS = xrealloc(DOCS, sizeof(Doc) * (NDOC + 1)); memset(&DOCS[NDOC], 0, sizeof(Doc));
    Doc *d = &DOCS[NDOC]; d->path = strdup(CVW[id - 1].title); d->ro = 1; d->cv = id; d->sel = (size_t)-1; d->wantcol = -1; d->b.b = NULL;
    { Buf keep = B; memset(&B, 0, sizeof B); bloadMem("", 0); d->b = B; B = keep; }
    NDOC++; if (show || was < 0) { CURD = -1; docIn(NDOC - 1); } else { CURD = -1; docIn(was); }
    paintAll(); title();
}
static void phCvShow(int id, int show) {
    if (id < 1 || id > NCVW) return; CvWin *c = &CVW[id - 1];
    if (c->kind == CV_TAB) { cvTabOpen(id, show); return; }
    if (c->kind == CV_PANEL) { if (show) { LEFTSEL = id - 1; EXPL = 1; } else if (LEFTSEL == id - 1) LEFTSEL = -1; }
    else { SIDESEL = show ? id - 1 : (SIDESEL == id - 1 ? -1 : SIDESEL); if (SIDESEL < 0) SIDEMAXL = 0; }
    paintAll();
}
static void cvPaintOne(int idx, int x, int y, int w, int h);
static void cvRepaint(int idx);
static int cvRect(int idx, int *x, int *y, int *w, int *h);
static void phCvMax(int id, int on) { if (id < 1 || id > NCVW || CVW[id - 1].kind != CV_SIDE) return; if (on) SIDESEL = id - 1; SIDEMAXL = on == 2 ? 2 : on ? 1 : 0; paintAll(); }
static void natSync(void) {   /* cvNative 창: 그 cv 가 보이면 그 자리 (cv 안 x y w h) 에 · 아니면 숨김 */
    for (int i = 0; i < NCVW; i++) { CvWin *c = &CVW[i]; if (!c->nat) continue; int x, y, w, h, show = cvRect(i, &x, &y, &w, &h) && c->nw > 0 && c->nh > 0;
        if (show) { int ww = c->nw < w - c->nx ? c->nw : w - c->nx, hh = c->nh < h - c->ny ? c->nh : h - c->ny; if (ww < 1 || hh < 1) show = 0; else { XMoveResizeWindow(dpy, c->nat, x + c->nx, y + c->ny, (unsigned)ww, (unsigned)hh); if (!c->nmapped) { XMapRaised(dpy, c->nat); c->nmapped = 1; } } }
        if (!show && c->nmapped) { XUnmapWindow(dpy, c->nat); c->nmapped = 0; } }
}
static uintptr_t phCvNative(int id, int x, int y, int w, int h) {
    if (id < 1 || id > NCVW || !dpy || !win) return 0; CvWin *c = &CVW[id - 1];
    if (!c->nat) { c->nat = XCreateSimpleWindow(dpy, win, 0, 0, 16, 16, 0, 0, 0); if (!c->nat) return 0; XSelectInput(dpy, c->nat, 0); }
    c->nx = x; c->ny = y; c->nw = w; c->nh = h; natSync(); XFlush(dpy); return (uintptr_t)c->nat;
}
typedef struct { pid_t pid; int fd, used, dead, st; char *out; size_t n, cap; JdhSpawnFn fn; void *ud; } LSp;
static LSp LSP[16];
static int uSpawnL(const char *const *argv, const char *cwd, JdhSpawnFn fn, void *ud) {
    if (!argv || !argv[0]) return 0; int k = -1; for (int i = 0; i < 16; i++) if (!LSP[i].used) { k = i; break; } if (k < 0) return 0;
    int pf[2]; if (pipe(pf)) return 0; pid_t pid = fork();
    if (pid == 0) { setpgid(0, 0); int nul = open("/dev/null", O_RDONLY); if (nul >= 0) dup2(nul, 0); dup2(pf[1], 1); dup2(pf[1], 2); close(pf[0]); close(pf[1]); if (cwd && *cwd && chdir(cwd)) _exit(127); execvp(argv[0], (char *const *)argv); _exit(127); }
    close(pf[1]); if (pid < 0) { close(pf[0]); return 0; }
    fcntl(pf[0], F_SETFL, O_NONBLOCK); LSP[k] = (LSp){ pid, pf[0], 1, 0, 0, NULL, 0, 0, fn, ud }; return k + 1;
}
static void uSpawnKillL(int id) { if (id >= 1 && id <= 16 && LSP[id - 1].used && LSP[id - 1].pid > 0) kill(-LSP[id - 1].pid, SIGKILL); }
static int plSpawnAny(void) { for (int i = 0; i < 16; i++) if (LSP[i].used) return 1; return 0; }
static void plSpawnFds(fd_set *rs, int *mx) { for (int i = 0; i < 16; i++) if (LSP[i].used) { FD_SET(LSP[i].fd, rs); if (LSP[i].fd > *mx) *mx = LSP[i].fd; } }
static void plSpawnRead(fd_set *rs) {   /* 출력을 모으고 · 끝나면 fn (UI 스레드) · 끝난 프로그램이 띄운 것 (브라우저 등) 이 출력 관을 열어 두어도 기다리지 않음 */
    for (int i = 0; i < 16; i++) { LSp *p = &LSP[i]; if (!p->used) continue; if (!p->dead && waitpid(p->pid, &p->st, WNOHANG) == p->pid) p->dead = 1; if (!p->dead && (!rs || !FD_ISSET(p->fd, rs))) continue; char b[4096]; ssize_t n;
        while ((n = read(p->fd, b, sizeof b)) > 0) { if (p->n + (size_t)n + 1 > p->cap) { p->cap = (p->n + (size_t)n + 1) * 2; if (p->cap > (1 << 17)) { size_t keep = 1 << 16; if (p->n > keep) { memmove(p->out, p->out + p->n - keep, keep); p->n = keep; } p->cap = keep + (size_t)n + 4096; } p->out = xrealloc(p->out, p->cap); } memcpy(p->out + p->n, b, (size_t)n); p->n += (size_t)n; }
        if (n == 0 || p->dead) { close(p->fd); if (!p->dead) waitpid(p->pid, &p->st, 0); int st = p->st, code = WIFEXITED(st) ? WEXITSTATUS(st) : -2; if (code == 127) code = -1;
            if (p->out) p->out[p->n] = 0; JdhSpawnFn fn = p->fn; void *ud = p->ud; char *o = p->out; memset(p, 0, sizeof *p); if (fn) fn(code, o ? o : "", ud); free(o); if (CVPEND) { CVPEND = 0; paintAll(); } } }
}
static const char *uJdhPathL(void) { return JDHBIN; }
/* uTreeMark · uStatusSlot · uOpenProject */
static void uTreeMarkL(const char *rel, JdhColor c, const char *badge) {
    if (!rel) { for (int i = 0; i < NTMK; i++) free(TMK[i].path); NTMK = 0; paintTree(); return; }
    char ab[4600]; if (rel[0] == '/') snprintf(ab, sizeof ab, "%s", rel); else snprintf(ab, sizeof ab, "%s/%s", PROJDIR ? PROJDIR : "", rel);
    char *abs = strdup(ab);
    size_t L = strlen(abs); while (L > 1 && abs[L - 1] == '/') abs[--L] = 0;
    int k = -1; for (int i = 0; i < NTMK; i++) if (!strcmp(TMK[i].path, abs)) k = i;
    if (c == JDH_NOCOLOR) { if (k >= 0) { free(TMK[k].path); TMK[k] = TMK[--NTMK]; } free(abs); paintTree(); return; }
    if (k < 0) { TMK = xrealloc(TMK, sizeof(TMark) * (NTMK + 1)); k = NTMK++; TMK[k].path = abs; } else free(abs);
    TMK[k].col = crPx(c); snprintf(TMK[k].badge, sizeof TMK[k].badge, "%s", badge ? badge : "");
    paintTree();
}
static void uStatusSlotL(const char *t) { snprintf(PLSLOT, sizeof PLSLOT, "%s", t ? t : ""); drawStatus(); }
static int uOpenProjectL(const char *dir) { if (!dir || !*dir) return 0; struct stat st; if (stat(dir, &st) || !S_ISDIR(st.st_mode)) return 0; projOpen(dir); return 1; }
static const char *uConfigDirL(void) { static char d[4200]; if (!d[0]) { cfgPath(d, sizeof d, "x"); char *sl = strrchr(d, '/'); if (sl) *sl = 0; } return d; }
static int phCvShown(int id) { int x, y, w, h; return id >= 1 && id <= NCVW && cvRect(id - 1, &x, &y, &w, &h); }
static void phCvRedraw(int id) { if (id < 1 || id > NCVW) return; if (CVBUSY) { CVPEND |= 1; return; } cvRepaint(id - 1); }
static void phCvFill(JdhCanvas *cv, int x, int y, int w, int h, JdhColor c) { if (!cv) return; fill(cv->x + x, cv->y + y, w, h, crPx(c)); }
static void phCvFrame(JdhCanvas *cv, int x, int y, int w, int h, JdhColor c) { if (!cv) return; frameRect(cv->x + x, cv->y + y, w, h, crPx(c)); }
static void phCvLine(JdhCanvas *cv, int x0, int y0, int x1, int y1, JdhColor c) { if (!cv) return; line(cv->x + x0, cv->y + y0, cv->x + x1, cv->y + y1, 1, crPx(c)); }
static int NCVF; static int CVF[28][2];   /* cvFont: (글꼴 · px) → 칸 FT_N + k */
static int cvFt(int f) { if (f >= 0x100 && f - 0x100 < NCVF) return FT_N + (f - 0x100); return f == JDH_F_BOLD ? FT_BOLD : f == JDH_F_CODE ? FT_LOG : FT_UI; }
static int phCvFont(int font, int px) {
    if (font >= 0x100) font = JDH_F_UI; if (px < 4) px = 4; if (px > 200) px = 200;
    for (int k = 0; k < NCVF; k++) if (CVF[k][0] == font && CVF[k][1] == px) return 0x100 + k;
    int reuse = NCVF >= 28, k = reuse ? 27 : NCVF++, base = cvFt(font); CVF[k][0] = font; CVF[k][1] = px;
    if (reuse) glyphsClear();   /* 칸을 다시 쓰면 그려 둔 글자를 버림 (드묾) */
    slotSet(FT_N + k, FS[base].f, px); return 0x100 + k;
}
static int phCvLineH(JdhCanvas *cv, int f) { (void)cv; return FS[cvFt(f)].h + 6; }
static int phCvText(JdhCanvas *cv, int x, int y, const char *s, JdhColor c, int f) { if (!cv || !s) return x; int e = drawText(cvFt(f), cv->x + x, cv->y + y, phCvLineH(cv, f), s, crPx(c)); return e - cv->x; }
static int phCvTextW(JdhCanvas *cv, const char *s, int f) { (void)cv; return s ? textW(cvFt(f), s) : 0; }
/* 그리기 더 · 타이머 · 메뉴 · 입력 · 클립보드 (OS 공통) */
static void cvClipTo(JdhCanvas *cv, int x, int y, int w, int h) {   /* 그 cv 안으로만 */
    int x0 = cv->x, y0 = cv->y, x1 = cv->x + cv->w, y1 = cv->y + cv->h;
    if (w >= 0) { if (cv->x + x > x0) x0 = cv->x + x; if (cv->y + y > y0) y0 = cv->y + y; if (cv->x + x + w < x1) x1 = cv->x + x + w; if (cv->y + y + h < y1) y1 = cv->y + y + h; }
    clip(x0, y0, x1 - x0 < 0 ? 0 : x1 - x0, y1 - y0 < 0 ? 0 : y1 - y0);
}
static void polyFill(const int *xy, int n, uint32_t c) {   /* 짝수-홀수 규칙 · 줄마다 */
    int ymin = 1 << 30, ymax = -(1 << 30); for (int i = 0; i < n; i++) { if (xy[2 * i + 1] < ymin) ymin = xy[2 * i + 1]; if (xy[2 * i + 1] > ymax) ymax = xy[2 * i + 1]; }
    if (ymin < CLY0) ymin = CLY0; if (ymax >= CLY1) ymax = CLY1 - 1;
    for (int y = ymin; y <= ymax; y++) {
        double yc = y + 0.5, xs[512]; int k = 0;
        for (int i = 0; i < n && k < 510; i++) { double ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * ((i + 1) % n)], by = xy[2 * ((i + 1) % n) + 1]; if ((ay <= yc && by > yc) || (by <= yc && ay > yc)) xs[k++] = ax + (yc - ay) * (bx - ax) / (by - ay); }
        for (int a = 1; a < k; a++) { double v = xs[a]; int b = a - 1; while (b >= 0 && xs[b] > v) { xs[b + 1] = xs[b]; b--; } xs[b + 1] = v; }
        for (int a = 0; a + 1 < k; a += 2) { int x0 = (int)(xs[a] + 0.5), x1 = (int)(xs[a + 1] + 0.5); if (x1 > x0) fill(x0, y, x1 - x0, 1, c); }
    }
}
static void phCvPoly(JdhCanvas *cv, const int *xy, int n, JdhColor f, JdhColor e) {
    if (!cv || !xy || n < 2) return; if (n > 256) n = 256; int p[512]; for (int i = 0; i < n; i++) { p[2 * i] = cv->x + xy[2 * i]; p[2 * i + 1] = cv->y + xy[2 * i + 1]; }
    if (n >= 3 && f != JDH_NOCOLOR) polyFill(p, n, crPx(f));
    if (e != JDH_NOCOLOR) for (int i = 0; i < (n == 2 ? 1 : n); i++) line(p[2 * i], p[2 * i + 1], p[2 * ((i + 1) % n)], p[2 * ((i + 1) % n) + 1], 1, crPx(e));
}
static void ellFill(int x, int y, int w, int h, uint32_t c) {
    if (w <= 0 || h <= 0) return; double rx = w / 2.0, ry = h / 2.0, cx = x + rx, cy = y + ry;
    for (int j = 0; j < h; j++) { double dy = (y + j + 0.5 - cy) / ry, d = 1 - dy * dy; if (d < 0) continue; double hw = rx * __builtin_sqrt(d); int x0 = (int)(cx - hw + 0.5), x1 = (int)(cx + hw + 0.5); if (x1 > x0) fill(x0, y + j, x1 - x0, 1, c); }
}
static void phCvEllipse(JdhCanvas *cv, int x, int y, int w, int h, JdhColor f, JdhColor e) {
    if (!cv) return; x += cv->x; y += cv->y;
    if (f != JDH_NOCOLOR) ellFill(x, y, w, h, crPx(f));
    if (e != JDH_NOCOLOR && w > 0 && h > 0) {   /* 테두리만 (안은 그대로) — 48 각 꺾은선 */
        double rx = (w - 1) / 2.0, ry = (h - 1) / 2.0, cx = x + rx, cy = y + ry; int px = (int)(cx + rx + .5), py = (int)(cy + .5);
        for (int i = 1; i <= 48; i++) { double a = i * 2 * M_PI / 48; int qx = (int)(cx + rx * cos(a) + .5), qy = (int)(cy + ry * sin(a) + .5); line(px, py, qx, qy, 1, crPx(e)); px = qx; py = qy; } }
}
static void phCvRound(JdhCanvas *cv, int x, int y, int w, int h, int r, JdhColor f, JdhColor e) {
    if (!cv || w <= 0 || h <= 0) return; x += cv->x; y += cv->y;
    if (e != JDH_NOCOLOR && f != JDH_NOCOLOR) { roundRect(x, y, w, h, r, crPx(e)); roundRect(x + 1, y + 1, w - 2, h - 2, r > 0 ? r - 1 : 0, crPx(f)); }
    else if (f != JDH_NOCOLOR) roundRect(x, y, w, h, r, crPx(f));
    else if (e != JDH_NOCOLOR) {   /* 테두리만: 곧은 변 + 모서리 꺾은선 */
        uint32_t c = crPx(e); if (r * 2 > w) r = w / 2; if (r * 2 > h) r = h / 2;
        fill(x + r, y, w - 2 * r, 1, c); fill(x + r, y + h - 1, w - 2 * r, 1, c); fill(x, y + r, 1, h - 2 * r, c); fill(x + w - 1, y + r, 1, h - 2 * r, c);
        for (int q = 0; q < 4 && r > 0; q++) { double cx = q & 1 ? x + w - 1 - r : x + r, cy = q & 2 ? y + h - 1 - r : y + r, a0 = (q == 0 ? 2 : q == 1 ? 3 : q == 2 ? 1 : 0) * M_PI / 2; int px = (int)(cx + r * cos(a0) + .5), py = (int)(cy + r * sin(a0) + .5);
            for (int i = 1; i <= 6; i++) { double a = a0 + i * (M_PI / 2) / 6; int qx = (int)(cx + r * cos(a) + .5), qy = (int)(cy + r * sin(a) + .5); line(px, py, qx, qy, 1, c); px = qx; py = qy; } } }
}
static void phCvAlpha(JdhCanvas *cv, int x, int y, int w, int h, JdhColor col, int a) {
    if (!cv || a <= 0) return; if (a > 255) a = 255; uint32_t c = crPx(col); int x0 = cv->x + x, y0 = cv->y + y, x1 = x0 + w, y1 = y0 + h;
    if (x0 < CLX0) x0 = CLX0; if (y0 < CLY0) y0 = CLY0; if (x1 > CLX1) x1 = CLX1; if (y1 > CLY1) y1 = CLY1; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
    for (int j = y0; j < y1; j++) { uint32_t *p = fb + (size_t)j * W; for (int i = x0; i < x1; i++) p[i] = mix(p[i], c, a); }
}
static void phCvLineT(JdhCanvas *cv, int x0, int y0, int x1, int y1, int wd, JdhColor c) { if (!cv) return; line(cv->x + x0, cv->y + y0, cv->x + x1, cv->y + y1, wd < 1 ? 1 : wd, crPx(c)); }
static void phCvClip(JdhCanvas *cv, int x, int y, int w, int h) { if (cv) cvClipTo(cv, x, y, w, h); }
static void phCvImage(JdhCanvas *cv, int x, int y, int w, int h, const uint32_t *px, int pw, int ph) {   /* 가까운 점으로 늘림 */
    if (!cv || !px || pw <= 0 || ph <= 0 || w <= 0 || h <= 0) return; int X0 = cv->x + x, Y0 = cv->y + y;
    for (int j = 0; j < h; j++) { int yy = Y0 + j; if (yy < CLY0 || yy >= CLY1 || yy < 0 || yy >= H) continue; const uint32_t *row = px + (size_t)(j * ph / h) * pw; uint32_t *d = fb + (size_t)yy * W;
        for (int i = 0; i < w; i++) { int xx = X0 + i; if (xx < CLX0 || xx >= CLX1 || xx < 0 || xx >= W) continue; d[xx] = row[i * pw / w] & 0xFFFFFF; } }
}
static int phCvScale(void) { return 100; }
typedef struct { int ms; double next; JdhCmdFn fn; void *ud; } LTm;
static LTm LTM[32]; static int NLTM;
static int uTimerL(int ms, JdhCmdFn fn, void *ud) {
    if (!fn) return 0; int k = -1; for (int i = 0; i < NLTM; i++) if (!LTM[i].fn) k = i; if (k < 0) { if (NLTM >= 32) return 0; k = NLTM++; }
    LTM[k] = (LTm){ ms < 10 ? 10 : ms, nowMs() + (ms < 10 ? 10 : ms), fn, ud }; return k + 1;
}
static void uTimerStopL(int id) { if (id >= 1 && id <= NLTM) LTM[id - 1].fn = NULL; }
static double plTimerLeft(void) { double m = 1e9, t = nowMs(); for (int i = 0; i < NLTM; i++) if (LTM[i].fn && LTM[i].next - t < m) m = LTM[i].next - t; return m < 0 ? 0 : m; }
static void plTimerRun(void) { double t = nowMs(); for (int i = 0; i < NLTM; i++) if (LTM[i].fn && t >= LTM[i].next) { LTM[i].next = t + LTM[i].ms; CVBUSY = 0; LTM[i].fn(LTM[i].ud); } if (CVPEND) { CVPEND = 0; paintAll(); } }
static int LASTMX = 200, LASTMY = 200;   /* 마우스 자리 (uMenu 를 띄울 곳) */
static char *PMITEM[40]; static int NPMI; static JdhPickFn PMFN; static void *PMUD; static int PMWAIT;
enum { C_PMENU0 = 650, C_PASK = 700 };
static void uMenuL(const char *items, JdhPickFn fn, void *ud) {
    if (!items || !fn) return; for (int i = 0; i < NPMI; i++) free(PMITEM[i]); NPMI = 0;
    char *all = strdup(items); for (char *ln = all, *nx; ln && NPMI < 40; ln = nx) { nx = strchr(ln, '\n'); if (nx) *nx++ = 0; PMITEM[NPMI++] = strdup(ln); } free(all);
    PMFN = fn; PMUD = ud; PMWAIT = 1; menuOpen(7, LASTMX, LASTMY);
}
static void plMenuPopup(void) { int k = 0; for (int i = 0; i < NPMI; i++) { if (!strcmp(PMITEM[i], "-")) msep(); else mi(PMITEM[i], "", C_PMENU0 + k++, 0, 0); } }
static JdhAskFn ASKFN; static void *ASKUD; static int ASKWAIT;
static void uAskL(const char *title, const char *init, JdhAskFn fn, void *ud) { if (!fn) return; ASKFN = fn; ASKUD = ud; ASKWAIT = 1; inOpen(C_PASK, title ? title : "", init ? init : ""); }
static void plAskDone(const char *t) { if (!ASKWAIT) return; ASKWAIT = 0; ASKFN(t, ASKUD); if (CVPEND) { CVPEND = 0; paintAll(); } }
static void plPopupTick(void) {   /* 메뉴 · 입력 상자를 고르지 않고 닫았으면 -1 · NULL */
    if (PMWAIT && MENUON != 7) { PMWAIT = 0; PMFN(-1, PMUD); }
    if (ASKWAIT && !INON) { ASKWAIT = 0; ASKFN(NULL, ASKUD); }
}
static char *uClipGetL(void) {   /* X 클립보드를 기다려 받음 (0.5 초까지) */
    if (WL) { size_t n = 0; return wlClipRead(&n); }
    if (XGetSelectionOwner(dpy, aClip) == win) return CLIPTXT ? strndup(CLIPTXT, CLIPN) : NULL;
    Atom prop = XInternAtom(dpy, "JBDEV_PLCLIP", False); XConvertSelection(dpy, aClip, aUtf8, prop, win, CurrentTime); XFlush(dpy);
    double end = nowMs() + 500; XEvent ev;
    while (nowMs() < end) { if (XCheckTypedWindowEvent(dpy, win, SelectionNotify, &ev)) {
            if (ev.xselection.property == None) return NULL;
            Atom ty; int fmt; unsigned long n, left; unsigned char *d = NULL; char *r = NULL;
            if (XGetWindowProperty(dpy, win, prop, 0, 1 << 24, True, AnyPropertyType, &ty, &fmt, &n, &left, &d) == Success && d) { r = strndup((char *)d, n); XFree(d); }
            return r; }
        usleep(5000); }
    return NULL;
}
static void uClipSetL(const char *t) { if (t) clipOwn(strdup(t), strlen(t)); }
static void uPickFileL(int save, const char *title, const char *pat, JdhAskFn fn, void *ud) {   /* zenity 가 있으면 파일 고르기 창 · 없으면 경로를 적는 칸 */
    if (!fn) return;
    if (system("command -v zenity >/dev/null 2>&1") == 0) {
        char cmd[2048], pp[512] = ""; size_t k = 0; for (const char *q = pat ? pat : ""; *q && k < sizeof pp - 2; q++) { if (*q == '\'' || *q == '"' || *q == '$' || *q == '`') continue; pp[k++] = *q == ';' ? ' ' : *q; } pp[k] = 0;
        char tt[256]; k = 0; for (const char *q = title ? title : ""; *q && k < sizeof tt - 1; q++) if (*q != '\'' && *q != '"' && *q != '$' && *q != '`') tt[k++] = *q; tt[k] = 0;
        snprintf(cmd, sizeof cmd, "zenity --file-selection %s --title='%s' %s%s%s 2>/dev/null", save ? "--save --confirm-overwrite" : "", tt, pp[0] ? "--file-filter='" : "", pp, pp[0] ? "'" : "");
        FILE *p = popen(cmd, "r"); char out[4096] = ""; if (p) { if (!fgets(out, sizeof out, p)) out[0] = 0; pclose(p); } out[strcspn(out, "\n")] = 0;
        fn(out[0] ? out : NULL, ud); if (CVPEND) { CVPEND = 0; paintAll(); } return;
    }
    uAskL(title ? title : (save ? "저장할 파일 경로" : "열 파일 경로"), PROJDIR ? PROJDIR : "", fn, ud);
}
static int cvSend(int idx, JdhInput *in) {   /* 플러그인에 입력 · 1 = 다시 그림 */
    CvWin *c = &CVW[idx]; if (!c->input) return 0; in->w = c->lw; in->h = c->lh; CVBUSY = 1; int r = c->input(in, c->ud); CVBUSY = 0; return r;
}
static void cvPaintOne(int idx, int x, int y, int w, int h) {
    CvWin *c = &CVW[idx]; if (w <= 0 || h <= 0) return;
    if (c->lw != w || c->lh != h) { c->lw = w; c->lh = h; JdhInput in = { 0 }; in.kind = JDH_IN_SIZE; cvSend(idx, &in); }
    struct JdhCanvas cv = { x, y, w, h }; int ox = CLX0, oy = CLY0, ox1 = CLX1, oy1 = CLY1;
    clip(x, y, w, h); fill(x, y, w, h, TH.panel); CVBUSY = 1; c->draw(&cv, w, h, c->ud); CVBUSY = 0; CLX0 = ox; CLY0 = oy; CLX1 = ox1; CLY1 = oy1; damage(x, y, w, h);
}
/* 자리: 도구 창 = 프로젝트 창 자리 (머리 아래) · 사이드바 = 오른쪽 줄 왼쪽 · 탭 = 코드 칸 자리 */
static int cvRect(int idx, int *x, int *y, int *w, int *h) {
    CvWin *c = &CVW[idx];
    if (c->kind == CV_PANEL) { if (LEFTSEL != idx || !PW_) return 0; *x = STW; *y = TBH + US(36); *w = PW_ - 1; *h = RT_ - TBH - US(36); return 1; }
    if (c->kind == CV_SIDE) { if (SIDESEL != idx) return 0; *x = sideX0() + 1; *y = TBH + US(36); *w = W - RSTW - sideX0() - 1; *h = sideH() - US(36); return 1; }
    if (CVDOC != idx + 1) return 0; *x = EX; *y = EY; *w = EW; *h = EH; return 1;
}
static void cvRepaint(int idx) { int x, y, w, h; if (cvRect(idx, &x, &y, &w, &h)) { cvPaintOne(idx, x, y, w, h); overlays(); } }
static void cvPaintPanel(void) {   /* paintTree 대신 (LEFTSEL 이 플러그인 도구 창일 때) */
    int x0 = STW, y0 = TBH, w = PW_, h = RT_ - TBH; CvWin *c = &CVW[LEFTSEL];
    fill(x0, y0, w, US(36), TH.panel); fill(x0 + w - US(1), y0, US(1), h, TH.line); drawText(FT_BOLD, x0 + US(12), y0, US(36), c->title, TH.text);
    cvPaintOne(LEFTSEL, x0, y0 + US(36), w - US(1), h - US(36)); damage(x0, y0, w, US(36));
}
enum { HB_CVSTRIP = 200, HB_CVRSTRIP, HB_PLBTN, HB_CVSIDEX };
static int vecIconL(const char *ic, int x, int y, int box, int on) {   /* "@git" = 주황 마름모 + 가지 (Windows Dev. 의 vecIcon 과 같은 모양) */
    if (!ic || strcmp(ic, "@git")) return 0;
    int sz = box * 78 / 100, cx = x + box / 2, cy = y + box / 2, hs = sz / 2;
    uint32_t c = on ? 0xF05032 : mixT(TH.dim, 0xF05032, 150), wc = on ? 0xFFFFFF : TH.panel;
    for (int j = -hs; j <= hs; j++) { int r = hs - abs(j); fill(cx - r, cy + j, 2 * r + 1, 1, c); }
    int t = sz / 9 < 2 ? 2 : sz / 9, dr = sz / 11 < 2 ? 2 : sz / 11;
    int ax = cx - sz * 12 / 100, ay = cy - sz * 20 / 100, by = cy + sz * 22 / 100, kx = cx + sz * 17 / 100, ky = cy - sz * 2 / 100;
    line(ax, ay - sz * 14 / 100, ax, by, t, wc); line(ax, ay, kx, ky, t, wc);
    int px[3] = { ax, ax, kx }, py[3] = { ay, by, ky };
    for (int q = 0; q < 3; q++) for (int j = -dr; j <= dr; j++) { int r = (int)__builtin_sqrt((double)(dr * dr - j * j)); fill(px[q] - r, py[q] + j, 2 * r + 1, 1, wc); }
    return 1;
}
static void cvStripIcons(void) {   /* 왼쪽 도구 창 줄: 폴더 아이콘 아래에 플러그인 도구 창 */
    int ix = US(6), s = US(28), iy = TBH + US(6) + US(34);
    for (int i = 0; i < NCVW; i++) if (CVW[i].kind == CV_PANEL) {
        int sel = EXPL && LEFTSEL == i; if (sel) roundRect(ix, iy, s, s, US(6), TH.accent2); else if (HOVER == HB_CVSTRIP && HOVERARG == i) roundRect(ix, iy, s, s, US(6), TH.panel2);
        if (!vecIconL(CVW[i].icon, ix, iy, s, sel)) drawText(FT_BOLD, ix + (s - textW(FT_BOLD, CVW[i].icon)) / 2, iy, s, CVW[i].icon, sel ? TH.text : TH.dim); hit(ix, iy, s, s, HB_CVSTRIP, i); iy += US(34);
    }
}
static void paintRight(void) {   /* 오른쪽 도구 창 줄 + 펼친 사이드바 */
    if (!fb || !win) return; int rw = plRightW(); if (!rw) return;
    int sx = W - RSTW, y0 = TBH, h = H - TBH - SBH; fill(sx, y0, RSTW, h, TH.panel); fill(sx, y0, US(1), h, TH.line);
    int iy = TBH + US(6); for (int i = 0; i < NCVW; i++) if (CVW[i].kind == CV_SIDE) {
        int sel = SIDESEL == i; if (sel) roundRect(sx + US(6), iy, US(28), US(28), US(6), TH.accent2); else if (HOVER == HB_CVRSTRIP && HOVERARG == i) roundRect(sx + US(6), iy, US(28), US(28), US(6), TH.panel2);
        drawText(FT_BOLD, sx + US(6) + (US(28) - textW(FT_BOLD, CVW[i].icon)) / 2, iy, US(28), CVW[i].icon, sel ? TH.text : TH.dim); hit(sx + US(6), iy, US(28), US(28), HB_CVRSTRIP, i); iy += US(34); }
    damage(sx, y0, RSTW, h);
    if (SIDESEL >= 0) {
        int x0 = sideX0(), sw = W - RSTW - x0, sh = sideH(); (void)rw; fill(x0, y0, sw, US(36), TH.panel); fill(x0, y0, US(1), sh, TH.line); drawText(FT_BOLD, x0 + US(12), y0, US(36), CVW[SIDESEL].title, TH.text);
        int bx = x0 + sw - US(32); line(bx + US(6), y0 + US(18), bx + US(18), y0 + US(18), US(1), TH.dim); hit(bx, y0 + US(6), US(24), US(24), HB_CVSIDEX, SIDESEL);   /* — 접기 */
        damage(x0, y0, sw, US(36)); cvPaintOne(SIDESEL, x0 + US(1), y0 + US(36), sw - US(1), sh - US(36));
    }
}
static void plButtonsPaint(int *bx, int by, int bh) {   /* 도구 막대 「셸 열기」 왼쪽 */
    for (int i = NLPB - 1; i >= 0; i--) { *bx -= US(34); if (HOVER == HB_PLBTN && HOVERARG == i) roundRect(*bx, by, US(32), bh, US(6), TH.panel2);
        drawText(FT_BOLD, *bx + (US(32) - textW(FT_BOLD, LPB[i].icon)) / 2, by, bh, LPB[i].icon, TH.text); hit(*bx, by, US(32), bh, HB_PLBTN, i); }
}
static int cvAt(int x, int y) {   /* 그 자리의 cv (번호 · 없으면 -1) */
    for (int i = 0; i < NCVW; i++) { int cx, cy, cw, ch; if (cvRect(i, &cx, &cy, &cw, &ch) && x >= cx && y >= cy && x < cx + cw && y < cy + ch) return i; }
    return -1;
}
static int cvMods(unsigned st) { return ((st & ShiftMask) ? JDH_MOD_SHIFT : 0) | ((st & ControlMask) ? JDH_MOD_CTRL : 0) | ((st & Mod1Mask) ? JDH_MOD_ALT : 0); }
static int cvMouse(int kind, int x, int y, int button, unsigned st) {   /* 마우스가 cv 위면 플러그인에 · 먹었으면 1 */
    LASTMX = x; LASTMY = y; int i = cvAt(x, y);
    if (kind == JDH_IN_MOVE && CVHOVER && CVHOVER - 1 != i) { JdhInput lv = { 0 }; lv.kind = JDH_IN_LEAVE; int o = CVHOVER - 1; CVHOVER = 0; if (cvSend(o, &lv)) cvRepaint(o); }
    if (i < 0) return 0;
    int cx, cy, cw, ch; cvRect(i, &cx, &cy, &cw, &ch);
    if (kind == JDH_IN_DOWN) KFOCUS = i + 1;
    if (kind == JDH_IN_MOVE) CVHOVER = i + 1;
    JdhInput in = { 0 }; in.kind = kind; in.x = x - cx; in.y = y - cy; in.button = button; in.mods = cvMods(st);
    if (kind == JDH_IN_WHEEL) { in.wheel = button == 4 ? 1 : -1; in.button = 0; }
    if (cvSend(i, &in)) cvRepaint(i);
    if (CVPEND) { CVPEND = 0; paintAll(); }
    return 1;
}
static int cvKey(KeySym ks, unsigned st, const char *txt, int tn) {   /* 키를 받는 cv 가 있으면 그쪽으로 (Ctrl 조합은 Dev. 가 먼저) */
    int idx = KFOCUS - 1; if (CVDOC && idx < 0) idx = CVDOC - 1;
    if (idx < 0 || idx >= NCVW) return 0;
    { int x, y, w, h; if (!cvRect(idx, &x, &y, &w, &h)) { KFOCUS = 0; return 0; } }
    if (st & (ControlMask | Mod1Mask)) {   /* Ctrl · Alt 조합: 글자 · 숫자 키만 · 플러그인이 JDH_EAT 를 돌려주면 Dev. 는 처리하지 않음 */
        KeySym lo = ks, up; XConvertCase(ks, &lo, &up); unsigned k = 0;
        if (up >= XK_A && up <= XK_Z) k = 'A' + (unsigned)(up - XK_A); else if (ks >= XK_0 && ks <= XK_9) k = '0' + (unsigned)(ks - XK_0); else if (ks == XK_Return || ks == XK_KP_Enter) k = JDH_K_ENTER;   /* Ctrl+Enter 도 */
        if (!k) return 0; JdhInput in = { 0 }; in.kind = JDH_IN_KEY; in.key = k; in.mods = cvMods(st);
        int r = cvSend(idx, &in); if (r & 1) cvRepaint(idx); if (CVPEND) { CVPEND = 0; paintAll(); } return (r & JDH_EAT) != 0;
    }
    static const struct { KeySym k; unsigned v; } KM[] = { { XK_Return, JDH_K_ENTER }, { XK_KP_Enter, JDH_K_ENTER }, { XK_Escape, JDH_K_ESC }, { XK_BackSpace, JDH_K_BACK }, { XK_Delete, JDH_K_DELETE }, { XK_Tab, JDH_K_TAB },
        { XK_Left, JDH_K_LEFT }, { XK_Right, JDH_K_RIGHT }, { XK_Up, JDH_K_UP }, { XK_Down, JDH_K_DOWN }, { XK_Home, JDH_K_HOME }, { XK_End, JDH_K_END }, { XK_Page_Up, JDH_K_PGUP }, { XK_Page_Down, JDH_K_PGDN } };
    JdhInput in = { 0 }; in.mods = cvMods(st); unsigned k = 0;
    for (size_t j = 0; j < sizeof KM / sizeof *KM; j++) if (KM[j].k == ks) k = KM[j].v;
    if (!k && ks >= XK_F1 && ks <= XK_F12) { if (ks == XK_F5 || ks == XK_F7 || ks == XK_F8) return 0; k = JDH_K_F1 + (unsigned)(ks - XK_F1); }
    char *w = NULL;
    if (k) { in.kind = JDH_IN_KEY; in.key = k; }
    else if (tn > 0 && (unsigned char)txt[0] >= 0x20) { in.kind = JDH_IN_CHAR; w = strndup(txt, (size_t)tn); in.text = w; }
    else return 0;
    int r = cvSend(idx, &in); free(w); if (r) cvRepaint(idx); if (CVPEND) { CVPEND = 0; paintAll(); }
    return 1;
}
/* 메뉴 · 설정: 「플러그인」 메뉴 (명령) · 설정 메뉴의 플러그인 켜기 · 표시 설정 · 플러그인 설정 단추 · 보기 메뉴의 플러그인 테마 */
enum { C_PL0 = 300, C_PLON0 = 400, C_OPT0 = 500, C_SETB0 = 550, C_PTH0 = 600, C_PTHOFF = 620 };
static void plMenuCmds(void) { for (int i = 0; i < NLPC; i++) mi(LPC[i].menu, LPC[i].keys, C_PL0 + i, 0, 0); }
static void plMenuSettings(void) {
    if (!NLPG && !NLPO && !NLPS) return;
    msep(); static char lab[32][200];
    for (int i = 0; i < NLPG; i++) { snprintf(lab[i], sizeof lab[i], "플러그인: %s%s%s", LPG[i].title, LPG[i].noLib ? " (리눅스용 .so 없음)" : LPG[i].verBad ? " (지원 안 함)" : "", LPG[i].crashOff ? " ⚠" : ""); mi(lab[i], "", C_PLON0 + i, LPG[i].on, LPG[i].noLib); }
    for (int i = 0; i < NLPO; i++) mi(LPO[i].label, "", C_OPT0 + i, LPO[i].val, 0);
    for (int i = 0; i < NLPS; i++) mi(LPS[i].label, "", C_SETB0 + i, 0, 0);
}
static void plMenuThemes(void) { for (int i = 0; i < NLPT; i++) mi(LPT[i].name, "", C_PTH0 + i, PTHEME == i, 0); }
static void plSettingsWrite(FILE *f) { if (PTHEME >= 0) fprintf(f, "ptheme=%s\n", LPT[PTHEME].name); for (int i = 0; i < NLPO; i++) fprintf(f, "popt.%s=%d\n", LPO[i].key, LPO[i].val); }
static void plSettingsRead(const char *ln) {   /* themeLoad 가 줄마다 부름 */
    if (!strncmp(ln, "ptheme=", 7)) { snprintf(SETPTHEME, sizeof SETPTHEME, "%s", ln + 7); SETPTHEME[strcspn(SETPTHEME, "\r\n")] = 0; }
    else if (!strncmp(ln, "popt.", 5) && NSOPT < 64) { const char *eq = strchr(ln, '='); if (eq) { SOPT[NSOPT].k = strndup(ln + 5, (size_t)(eq - ln - 5)); SOPT[NSOPT].v = atoi(eq + 1); NSOPT++; } }
}
static int plCmdRun(int c) {   /* 플러그인 명령이면 1 */
    if (c >= C_PMENU0 && c < C_PMENU0 + 40 && PMWAIT) { PMWAIT = 0; PMFN(c - C_PMENU0, PMUD); if (CVPEND) { CVPEND = 0; paintAll(); } return 1; }
    if (c >= C_PL0 && c < C_PL0 + NLPC) { LPC[c - C_PL0].fn(LPC[c - C_PL0].ud); return 1; }
    if (c >= C_PLON0 && c < C_PLON0 + NLPG) { LPlug *p = &LPG[c - C_PLON0]; p->on = !p->on; p->crashOff = 0; plCascadeOffL(); plSaveListL(); logf_("%s 플러그인 %s — 다음에 Dev. 를 열 때부터 %s", p->on ? "✔" : "■", p->title, p->on ? "불러옵니다" : "불러오지 않습니다"); return 1; }
    if (c >= C_OPT0 && c < C_OPT0 + NLPO) { LPOpt *o = &LPO[c - C_OPT0]; o->val = !o->val; settingsSave(); plFire(JDH_EV_OPTION, o->key); paintAll(); return 1; }
    if (c >= C_SETB0 && c < C_SETB0 + NLPS) { LPS[c - C_SETB0].fn(LPS[c - C_SETB0].ud); return 1; }
    if (c >= C_PTH0 && c < C_PTH0 + NLPT) { plThemeApply(c - C_PTH0); settingsSave(); char a[8]; snprintf(a, sizeof a, "%d", 3 + PTHEME); plFire(JDH_EV_THEME, a); glyphsClear(); paintAll(); return 1; }
    return 0;
}
static char TABFIRED[4300] = "\x01";
static int plHasCmds(void) { return NLPC > 0; }
static void cvPaintTabNow(void) { if (CVDOC < 1 || CVDOC > NCVW) return; cvPaintOne(CVDOC - 1, EX, EY, EW, EH); }
static int plHit(int id, int arg) {   /* mouseDown: 플러그인 칸이면 1 */
    switch (id) {
    case HB_CVSTRIP: if (LEFTSEL == arg && EXPL) EXPL = 0; else { LEFTSEL = arg; EXPL = 1; } paintAll(); return 1;
    case HB_CVRSTRIP: SIDESEL = SIDESEL == arg ? -1 : arg; SIDEMAXL = 0; paintAll(); return 1;
    case HB_CVSIDEX: SIDESEL = -1; SIDEMAXL = 0; paintAll(); return 1;
    case HB_PLBTN: if (arg >= 0 && arg < NLPB) LPB[arg].fn(LPB[arg].ud); return 1;
    }
    return 0;
}
static void plHover(int a) {   /* hoverAt: 그 칸을 다시 그림 */
    if (a == HB_CVSTRIP) paintStrip(); else if (a == HB_CVRSTRIP || a == HB_CVSIDEX) paintRight();
    else if (a == HB_PLBTN) { paintToolbar(); if (HOVER == HB_PLBTN && HOVERARG >= 0 && HOVERARG < NLPB) snprintf(STATUSMSG, sizeof STATUSMSG, "%s", LPB[HOVERARG].tip); else STATUSMSG[0] = 0; drawStatus(); }
}
static void plTick(void) {   /* 이벤트를 처리한 뒤: 보이는 탭이 바뀌었으면 JDH_EV_TAB · 테마 · 미뤄 둔 다시 그리기 */
    plPopupTick();
    if (THEMEFIRE) { THEMEFIRE = 0; char a[8]; snprintf(a, sizeof a, "%d", THEME); plFire(JDH_EV_THEME, a); }
    if (!NLPE && !CVPEND) return;
    const char *now = CURD >= 0 && PATH ? PATH : "";
    if (strcmp(now, TABFIRED)) { snprintf(TABFIRED, sizeof TABFIRED, "%s", now); plFire(JDH_EV_TAB, CVDOC ? "" : now); }
    if (CVPEND) { CVPEND = 0; paintAll(); }
}
static void plLoadAllL(void) {
    plBundledL(); plScanL(); cfgPath(PLCRASHP, sizeof PLCRASHP, "plugins-crash.txt"); cfgPath(PLLOADP, sizeof PLLOADP, "plugins-loading.txt"); plCrashApplyL();
    int any = 0; for (int i = 0; i < NLPG; i++) any |= LPG[i].on;
    if (!any) return;
    if (NOPLUG) { logf_("안전 모드 — 플러그인을 불러오지 않았습니다"); return; }
    JdhHost *h = &HOSTL; memset(h, 0, sizeof *h); static wchar_t ver[32]; swprintf(ver, 32, L"%s", JDH_VERSION);
    h->api = JDH_PLUGIN_API; h->version = ver;
    h->log = phLogL; h->status = phStatusL; h->command = phCommandL; h->text = phTextL; h->setText = phSetTextL; h->selection = phSelL; h->select = phSelectL; h->replace = phReplaceL;
    h->file = phFileL; h->project = phProjectL; h->open = phOpenL; h->complete = phCompleteL; h->doc = phDocL; h->on = phOnL; h->free = phFreeL; h->color = phColorL;
    h->theme = phThemeL; h->hide = phHideL; h->button = phButtonL; h->menuHide = phMenuHideL; h->relayout = phRelayoutL;
    h->runEnv = phRunEnvL; h->run = phRunL; h->stop = phStopL; h->running = phRunningL; h->plugin = phPluginL;
    h->option = phOptionL; h->optGet = phOptGetL; h->lang = phLangL; h->tr = phTrL; h->setting = phSettingL;
    h->uLog = uLogL; h->uStatus = uStatusL; h->uCommand = uCommandL; h->uButton = uButtonL; h->uText = uTextL; h->uSetText = uSetTextL; h->uSelection = uSelL; h->uSelect = uSelectL; h->uReplace = uReplaceL;
    h->uFile = uFileL; h->uProject = uProjectL; h->uOpen = uOpenL; h->uComplete = uCompleteL; h->uDoc = uDocL; h->uOn = uOnL; h->uLang = uLangL; h->uTr = uTrL;
    h->uOption = uOptionL; h->uOptGet = uOptGetL; h->uSetting = uSettingL; h->uRunEnv = uRunEnvL; h->uTheme = uThemeL; h->uPlugin = uPluginL; h->uSym = uSymL;
    h->cvPanel = phCvPanel; h->cvSide = phCvSide; h->cvTab = phCvTab; h->cvShow = phCvShow; h->cvRedraw = phCvRedraw;
    h->cvPoly = phCvPoly; h->cvRound = phCvRound; h->cvEllipse = phCvEllipse; h->cvAlpha = phCvAlpha; h->cvLineT = phCvLineT; h->cvClip = phCvClip; h->cvImage = phCvImage; h->cvScale = phCvScale; h->uSpawn = uSpawnL; h->uSpawnKill = uSpawnKillL; h->uJdhPath = uJdhPathL; h->uConfigDir = uConfigDirL; h->uTreeMark = uTreeMarkL; h->uStatusSlot = uStatusSlotL; h->uOpenProject = uOpenProjectL; h->cvNative = phCvNative; h->cvMax = phCvMax; h->cvShown = phCvShown; h->cvFont = phCvFont;
    h->uTimer = uTimerL; h->uTimerStop = uTimerStopL; h->uMenu = uMenuL; h->uAsk = uAskL; h->uClipGet = uClipGetL; h->uClipSet = uClipSetL; h->uPickFile = uPickFileL;
    h->cvFill = phCvFill; h->cvFrame = phCvFrame; h->cvLine = phCvLine; h->cvText = phCvText; h->cvTextW = phCvTextW; h->cvLineH = phCvLineH;
    /* Win32 칸 (main · edit · logView · tree · panel · view · viewOn · key · paint · tabView · tabOpen · side · sideOn · sideShown · sideMax · below · belowOn) = NULL */
    plSigInstall();
    for (int pass = 0; pass < 9; pass++) for (int i = 0; i < NLPG; i++) {   /* 부모가 먼저 (위계) */
        LPlug *p = &LPG[i]; if (!p->on || p->tried || p->mod) continue;
        if (p->noLib) { p->tried = 1; logf_("✖ 플러그인 %s: 리눅스용 .so 가 없습니다 (Windows 용 DLL 만 있음)", p->title); continue; }
        if (p->verBad) { p->tried = 1; logf_("✖ 플러그인 %s: 이 Dev. (%s) 를 지원하지 않습니다 (%s)", p->title, JDH_VERSION, p->range); continue; }
        if (p->parent[0]) { int q = plFindL(p->parent); if (q < 0 || (LPG[q].tried && !LPG[q].mod) || !LPG[q].on) { p->tried = 1; logf_("✖ 플러그인 %s: 부모 %s 를 불러오지 못했습니다", p->title, p->parent); continue; } if (!LPG[q].mod) continue; }
        p->tried = 1; plMarkL(PLLOADP, p->id, 0);   /* 불러오는 중 — 여기서 멈추면 다음에 열 때 끔 */
        p->mod = dlopen(p->path, RTLD_NOW | RTLD_LOCAL);
        if (!p->mod) { unlink(PLLOADP); logf_("✖ 플러그인 %s 를 불러오지 못했습니다: %s", p->title, dlerror()); continue; }
        { struct link_map *lm = NULL; if (dlinfo(p->mod, RTLD_DI_LINKMAP, &lm) == 0 && lm) { PhdrQ q = { (uintptr_t)lm->l_addr, p }; dl_iterate_phdr(phdrCb, &q); } }
        int (*init)(const JdhHost *) = (int (*)(const JdhHost *))dlsym(p->mod, "jdh_plugin_init");
        if (!init) { unlink(PLLOADP); logf_("✖ 플러그인 %s: jdh_plugin_init 이 없습니다", p->title); dlclose(p->mod); p->mod = NULL; p->nr = 0; continue; }
        int ok = init(h); unlink(PLLOADP);
        if (!ok) { logf_("✖ 플러그인 %s: init = 0", p->title); dlclose(p->mod); p->mod = NULL; p->nr = 0; continue; }
        p->stop = (void (*)(void))dlsym(p->mod, "jdh_plugin_stop"); NLPLOAD++; logf_("✔ 플러그인 %s 를 불러왔습니다", p->title);
    }
    if (NPLDOC) treeBuild();
}
static void plStopAllL(void) { plFire(JDH_EV_CLOSE, ""); for (int i = 0; i < NLPG; i++) if (LPG[i].mod && LPG[i].stop) LPG[i].stop(); }
