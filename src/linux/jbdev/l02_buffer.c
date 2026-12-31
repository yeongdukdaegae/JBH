/* l02_buffer.c — 글 버퍼 · 저장 · 테마 · 색 정하기
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 글 (gap buffer · 줄 머리 색인) ================= */
/* crlf · bom = 파일의 줄 끝 · 머리표 (저장할 때 그대로) */
typedef struct {
    char *b;
    size_t gs, ge, cap;
    size_t *ls;
    int nl, capl;
    int dirtyL;
    int crlf, bom;
} Buf;

static Buf B;
static char *PATH;
static int MODIFIED;
/* 고칠 때마다 +1 · 실시간 검사 할 때 (0 = 없음) */
static unsigned VER;
static double LINTDUE;
static int RO; /* RO = 읽기 전용 (내장 설명서) */
static int LINTLN;
static unsigned LINTVER;
static char LINTMSG[512];
/* 실행 중에 난 첫 오류의 줄 · 그때의 글 (VER) — 고치면 표시를 거둠 */
static char ERRF[4400], ERRM[512];
static int ERRL, ERRSEEN;
static unsigned ERRV;
static int errAt(void);

typedef struct {
    char path[4096];
    int line;
} BpE;

static BpE *BPS;
static int NBPS; /* 중단점 (절대 경로 · 줄) */
static int DBGPAUSE, DBGLINE;
static char DBGPATH[4096]; /* 디버거가 멈춘 곳 */

/* 지금 문서의 검사 오류 줄 (0 = 없음) · 그때 판 · 글 */
static int bpAt(const char *p, int line) {
    for (int i = 0; i < NBPS; i++)
        if (BPS[i].line == line && p && !strcmp(BPS[i].path, p)) return i;
    return -1;
}

static double nowMs(void);

static void edited(void) {
    VER++;
    if (!RO && PATH &&
        (strstr(PATH, ".jb") == PATH + strlen(PATH) - 3 || strstr(PATH, ".jbl") == PATH + strlen(PATH) - 4))
        LINTDUE = nowMs() + 700;
}

static size_t blen(void) { return B.cap - (B.ge - B.gs); }

static char bat(size_t i) { return i < B.gs ? B.b[i] : B.b[i + (B.ge - B.gs)]; }

static void gapTo(size_t p) {
    if (p < B.gs) {
        size_t n = B.gs - p;
        memmove(B.b + B.ge - n, B.b + p, n);
        B.gs -= n;
        B.ge -= n;
    } else if (p > B.gs) {
        size_t n = p - B.gs;
        memmove(B.b + B.gs, B.b + B.ge, n);
        B.gs += n;
        B.ge += n;
    }
}

static void gapNeed(size_t n) {
    if (B.ge - B.gs >= n) return;
    size_t len = blen(), nc = (B.cap + n) * 3 / 2 + 4096, tail = B.cap - B.ge;
    B.b = xrealloc(B.b, nc);
    memmove(B.b + nc - tail, B.b + B.ge, tail);
    B.ge = nc - tail;
    B.cap = nc;
    (void)len;
}

static void linesRebuild(void) {
    size_t n = blen();
    B.nl = 0;
    if (!B.capl) {
        B.capl = 1024;
        B.ls = xmalloc(sizeof(size_t) * B.capl);
    }
    B.ls[B.nl++] = 0;
    for (size_t i = 0; i < n; i++)
        if (bat(i) == '\n') {
            if (B.nl == B.capl) {
                B.capl *= 2;
                B.ls = xrealloc(B.ls, sizeof(size_t) * B.capl);
            }
            B.ls[B.nl++] = i + 1;
        }
    B.dirtyL = 0;
}

static int lineOf(size_t p) {
    int lo = 0, hi = B.nl - 1;
    while (lo < hi) {
        int m = (lo + hi + 1) / 2;
        if (B.ls[m] <= p) lo = m;
        else hi = m - 1;
    }
    return lo;
}

static size_t lineEnd(int l) { return l + 1 < B.nl ? B.ls[l + 1] - 1 : blen(); }

static void binsert(size_t p, const char *s, size_t n) {
    gapNeed(n);
    gapTo(p);
    memcpy(B.b + B.gs, s, n);
    B.gs += n;
    MODIFIED = 1;
    edited();
    if (memchr(s, '\n', n)) {
        linesRebuild();
        return;
    }
    int l = lineOf(p);
    for (int i = l + 1; i < B.nl; i++) B.ls[i] += n; /* 줄이 그대로면 뒤 줄 머리만 밈 */
}

static void bdelete(size_t p, size_t n) {
    if (p + n > blen()) {
        n = blen() - p;
    }
    if (!n) return;
    int nlIn = 0;
    for (size_t i = p; i < p + n; i++)
        if (bat(i) == '\n') {
            nlIn = 1;
            break;
        }
    gapTo(p);
    B.ge += n;
    MODIFIED = 1;
    edited();
    if (nlIn) {
        linesRebuild();
        return;
    }
    int l = lineOf(p);
    for (int i = l + 1; i < B.nl; i++) B.ls[i] -= n;
}

static void bload(const char *path) {
    FILE *f = fopen(path, "rb");
    size_t n = 0;
    char *d = NULL;
    if (f) {
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (sz > 0) {
            d = xmalloc((size_t)sz);
            n = fread(d, 1, (size_t)sz, f);
        }
        fclose(f);
    }
    /* BOM */
    size_t skip =
        n >= 3 && (unsigned char)d[0] == 0xEF && (unsigned char)d[1] == 0xBB && (unsigned char)d[2] == 0xBF ? 3 : 0;
    B.bom = skip == 3;
    {
        char *q = d ? memchr(d, '\n', n) : NULL;
        B.crlf = q && q > d && q[-1] == '\r';
    }
    if (B.crlf) {
        size_t o = skip;
        for (size_t i = skip; i < n; i++)
            if (!(d[i] == '\r' && i + 1 < n && d[i + 1] == '\n')) d[o++] = d[i];
        n = o;
    }
    B.cap = n - skip + 65536;
    B.b = xmalloc(B.cap);
    memcpy(B.b, d ? d + skip : "", n - skip);
    B.gs = n - skip;
    B.ge = B.cap;
    free(d);
    linesRebuild();
    MODIFIED = 0;
}

static int notText(const char *path) { /* 1 = 글자 파일이 아님 · 2 = 너무 큼 (32 MB 넘음) */
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode)) return 0;
    if (st.st_size > 32 << 20) return 2;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static unsigned char t[1 << 16];
    size_t n = fread(t, 1, sizeof t, f), odd = 0;
    fclose(f);
    for (size_t i = 0; i < n; i++) {
        if (!t[i]) return 1;
        if (t[i] < 32 && t[i] != '\n' && t[i] != '\r' && t[i] != '\t' && t[i] != 12 && t[i] != 27) odd++;
    }
    return odd > n / 20;
}

static void bloadMem(const char *d, size_t n) { /* 글을 바로 (파일이 아닌 것 · .jbx 설명서) */
    B.cap = n + 65536;
    B.b = xmalloc(B.cap);
    memcpy(B.b, d, n);
    B.gs = n;
    B.ge = B.cap;
    linesRebuild();
    MODIFIED = 0;
}

/* .jbx (사용자 라이브러리 묶음 "JBLX") → 읽기 전용 설명서 (Windows jbxDocA 와 같은 차례): 안내 한 줄 → doc/lore.md →
 * 나머지 doc/ (.md 는 그대로 · 그 밖은 ``` 안) → jdl.json (```json) */
static void jcat(char **o, size_t *n, size_t *cap, const char *s, size_t k) {
    if (*n + k + 1 > *cap) {
        *cap = (*n + k + 1) * 2;
        *o = xrealloc(*o, *cap);
    }
    memcpy(*o + *n, s, k);
    *n += k;
    (*o)[*n] = 0;
}

static char *jbxDoc(const char *path, size_t *outn) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long L = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (L < 8 || L > (64 << 20)) {
        fclose(f);
        return NULL;
    }
    char *b = xmalloc((size_t)L);
    size_t len = fread(b, 1, (size_t)L, f);
    fclose(f);
    const unsigned char *u = (const unsigned char *)b;
#define J32(q) ((uint32_t)(q)[0] | ((uint32_t)(q)[1] << 8) | ((uint32_t)(q)[2] << 16) | ((uint32_t)(q)[3] << 24))
#define CATS(s_) jcat(&out, &on, &cap, (s_), strlen(s_))
    if (len < 8 || memcmp(b, "JBLX", 4)) {
        free(b);
        return NULL;
    }
    uint32_t cnt = J32(u + 4);
    if (cnt > 4096) {
        free(b);
        return NULL;
    }
    char *out = NULL;
    size_t on = 0, cap = 0;
    char h[1200];
    int lore = 0;
    const char *bn = strrchr(path, '/');
    bn = bn ? bn + 1 : path;
    snprintf(h, sizeof h, "> %s — 사용자 라이브러리 설명서 (읽기 전용)\n", bn);
    CATS(h);
    for (int pass = 0; pass < 3; pass++) {
        size_t q = 8;
        for (uint32_t i = 0; i < cnt; i++) {
            if (q + 4 > len) goto bad;
            uint32_t nl = J32(u + q);
            if (nl > 1024 || q + 4 + nl + 4 > len) goto bad;
            const char *nm = b + q + 4;
            uint32_t sz = J32(u + q + 4 + nl);
            const char *d = b + q + 8 + nl;
            if (sz > len - (q + 8 + nl)) goto bad;
            q += 8 + nl + sz;
            int isJdl = nl == 8 && !memcmp(nm, "jdl.json", 8), isLore = nl == 11 && !memcmp(nm, "doc/lore.md", 11),
                isDoc = nl > 4 && !memcmp(nm, "doc/", 4);
            if (!(pass == 0 ? isLore : pass == 1 ? isDoc && !isLore : isJdl)) continue;
            int md = nl > 3 && !memcmp(nm + nl - 3, ".md", 3);
            if (pass == 0) {
                lore = 1;
                CATS("\n");
            } else {
                int sl = snprintf(h, sizeof h, "\n---\n\n## %.*s\n\n", (int)nl, nm);
                if (sl > 0) jcat(&out, &on, &cap, h, (size_t)sl);
                if (!md) CATS(isJdl ? "```json\n" : "```\n");
            }
            jcat(&out, &on, &cap, d, sz);
            if (sz && d[sz - 1] != '\n') CATS("\n");
            if (pass > 0 && !md) CATS("```\n");
        }
        if (pass == 0 && !lore) CATS("\n_(lore.md 없음)_\n");
    }
    free(b);
    *outn = on;
    return out;
bad:
    free(b);
    free(out);
    return NULL;
#undef CATS
#undef J32
}

static int bsave(void) {
    if (!PATH || RO) return 0;
    char *tmp = xmalloc(strlen(PATH) + 8);
    sprintf(tmp, "%s.tmp~", PATH);
    FILE *f = fopen(tmp, "wb");
    if (!f) {
        free(tmp);
        return 0;
    }
    int ok = !B.bom || fwrite("\xEF\xBB\xBF", 1, 3, f) == 3;
    if (!B.crlf) ok = ok && fwrite(B.b, 1, B.gs, f) == B.gs && fwrite(B.b + B.ge, 1, B.cap - B.ge, f) == B.cap - B.ge;
    else
        for (size_t i = 0; i < B.cap && ok; i++) {
            if (i == B.gs) i = B.ge;
            if (i >= B.cap) break;
            if (B.b[i] == '\n') ok = putc('\r', f) != EOF;
            ok = ok && putc((unsigned char)B.b[i], f) != EOF;
        }
    ok = (fflush(f) == 0) & ok;
    ok = (fsync(fileno(f)) == 0) & ok;
    ok = (fclose(f) == 0) & ok;
    if (ok && rename(tmp, PATH) != 0) ok = 0;
    if (!ok) {
        unlink(tmp);
    }
    free(tmp);
    if (ok) {
        MODIFIED = 0;
        plFire(JDH_EV_SAVE, PATH);
    }
    return ok;
}

/* ================= 코드 칸 ================= */
/* 색 — Windows Dev. (src/jbdev.c) 와 같은 값: 테마 0 기본 (흑백 회색) · 1 다크 · 2 라이트 · 글자 색은 다크 · 라이트 두 벌
 *   bg = 편집기 · panel = 도구 창 · 막대 · panel2 = 칸 · line = 나눔 줄 · dim = 흐린 글자 · accent2 = 고른 줄 */
typedef struct {
    uint32_t bg, panel, panel2, line, text, dim, accent, deep, accent2;
} Theme;

typedef struct {
    uint32_t mint, red, pink, yellow, violet, blue, orange, ts, com, code;
} SynCol;

#undef RGB /* jdh_plugin.h 의 RGB (COLORREF) 대신 화면 색 */
#define RGB(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
/* 더 어둡게 (바탕 14 → 7 · 칸 22 → 13) */
static const Theme TH_DARK = {RGB(7, 7, 8),       RGB(13, 13, 15),    RGB(26, 27, 30),
                              RGB(7, 7, 8),       RGB(214, 216, 221), RGB(112, 116, 124),
                              RGB(200, 202, 208), RGB(52, 54, 60),    RGB(38, 40, 44)};
static const Theme TH_LIGHT = {RGB(255, 255, 255), RGB(246, 247, 249), RGB(222, 224, 229),
                               RGB(235, 236, 240), RGB(28, 29, 33),    RGB(104, 108, 122),
                               RGB(40, 42, 48),    RGB(64, 66, 74),    RGB(214, 216, 222)};
static const Theme TH_MONO = {RGB(30, 31, 34),    RGB(43, 45, 48),    RGB(57, 59, 64),
                              RGB(30, 31, 34),    RGB(223, 225, 229), RGB(134, 138, 145),
                              RGB(206, 208, 214), RGB(78, 81, 87),    RGB(67, 69, 74)};
static const SynCol SY_DARK = {RGB(77, 226, 180),  RGB(255, 107, 107), RGB(255, 93, 143),  RGB(255, 209, 102),
                               RGB(182, 156, 255), RGB(108, 182, 255), RGB(255, 166, 107), RGB(93, 88, 121),
                               RGB(111, 106, 138), RGB(233, 230, 245)};
static const SynCol SY_LIGHT = {RGB(10, 135, 100),  RGB(214, 40, 40),  RGB(208, 36, 100), RGB(168, 104, 0),
                                RGB(104, 64, 214),  RGB(20, 110, 200), RGB(196, 96, 20),  RGB(150, 150, 168),
                                RGB(128, 128, 150), RGB(28, 29, 33)};
static Theme TH;
static SynCol SY;
static int THEME_;

static void themeApply(int t) {
    TH = t == 1 ? TH_DARK : t == 2 ? TH_LIGHT : TH_MONO;
    SY = t == 2 ? SY_LIGHT : SY_DARK;
}

static char SETLANG[16];
static int SETZOOM, SETAS = -1;

/* Windows 의 %APPDATA%\JDH\dev-settings.txt 와 같은 꼴: $XDG_CONFIG_HOME/JDH/dev-settings.txt 의 theme= (JBDEV_THEME
 * 가 먼저) */
static int themeLoad(void) {
    const char *e = getenv("JBDEV_THEME");
    if (e && *e) return atoi(e);
    char p[4096];
    const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
    if (x && *x) snprintf(p, sizeof p, "%s/jdh/dev-settings.txt", x);
    else if (h) snprintf(p, sizeof p, "%s/.config/jdh/dev-settings.txt", h);
    else return 0;
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    char ln[256];
    int t = 0;
    while (fgets(ln, sizeof ln, f)) {
        if (!strncmp(ln, "theme=", 6)) {
            t = atoi(ln + 6);
            if (t < 0 || t > 2) t = 0;
        } else if (!strncmp(ln, "lang=", 5)) {
            ln[strcspn(ln, "\r\n")] = 0;
            snprintf(SETLANG, sizeof SETLANG, "%s", ln + 5);
        } else if (!strncmp(ln, "zoom=", 5)) SETZOOM = atoi(ln + 5);
        else if (!strncmp(ln, "ptheme=", 7) || !strncmp(ln, "popt.", 5)) plSettingsRead(ln);
        else if (!strncmp(ln, "autosave=", 9)) SETAS = atoi(ln + 9);
    }
    fclose(f);
    return t;
}

/* Windows 와 같음: 키워드 분홍 (굵게) · 형식 민트 · 문자열 노랑 · 숫자 보라 · 주석 흐린 보라 (기울임) */
enum { K_TEXT, K_KW, K_TYPE, K_STR, K_NUM, K_COM, K_JKEY, K_JSTR, K_JNUM, K_JLIT, K_BR1, K_BR2, K_BR3 };

/* JSON (Windows jsonCol 과 같은 색): 키 · 문자열 값 · 숫자 · true/false/null · 괄호 깊이 3색 */
static uint32_t jsonKCol(int k) {
    static const uint32_t D[7] = {RGB(156, 220, 254), RGB(206, 145, 120), RGB(181, 206, 168), RGB(86, 156, 214),
                                  RGB(255, 215, 0),   RGB(218, 112, 214), RGB(23, 159, 255)};
    static const uint32_t Lt[7] = {RGB(4, 81, 165), RGB(163, 21, 21), RGB(9, 134, 88), RGB(0, 0, 255),
                                   RGB(4, 49, 250), RGB(49, 147, 49), RGB(123, 56, 20)};
    return (SY.code == SY_LIGHT.code ? Lt : D)[k - K_JKEY];
}

static uint32_t kindCol(int k) {
    if (k >= K_JKEY) return jsonKCol(k);
    return k == K_KW     ? SY.pink
           : k == K_TYPE ? SY.mint
           : k == K_STR  ? SY.yellow
           : k == K_NUM  ? SY.violet
           : k == K_COM  ? SY.com
                         : SY.code;
}

/* 커서 (바이트) · 고르기 다른 끝 · 원하는 칸 · 맨 위 줄 */
static size_t CUR, SEL = (size_t)-1;
static int WANTCOL = -1, TOP;

static int hasSelD(void) { return SEL != (size_t)-1 && SEL != CUR; }

static int isJson(void) {
    size_t n = PATH ? strlen(PATH) : 0;
    return n > 5 && (!strcmp(PATH + n - 5, ".json") || (n > 7 && !strcmp(PATH + n - 7, ".csproj")));
}

static int isMd(void) {
    size_t n = PATH ? strlen(PATH) : 0;
    return n > 3 && (!strcmp(PATH + n - 3, ".md") || (n > 4 && !strcmp(PATH + n - 4, ".jbx")));
}

static int isPlain(void) { /* 색 없이 보여 줄 파일 */
    if (!PATH || isJson() || isMd()) return 0;
    const char *b = strrchr(PATH, '/'), *x = strrchr(b ? b : PATH, '.');
    if (!x) return 1;
    static const char *E[] = {".jb", ".jbl", ".jbs", ".c",   ".h",   ".cpp", ".hpp", ".cc", ".cxx",
                              ".hh", ".cs",  ".js",  ".mjs", ".cjs", ".ts",  ".php", ".py", NULL};
    for (int i = 0; E[i]; i++)
        if (!strcasecmp(x, E[i])) return 0;
    return 1;
}

static int hasSel(void) { return hasSelD(); }

static int BLINK = 1;
static double blinkAt;

/* ================= 배치 (Windows Dev. layout() 과 같은 크기 · 화면 배율 1) ================= */
static unsigned char PHIDE[16]; /* JDH_PANE_* 숨김 (플러그인 hide · Emulator 전체화면 등) */
#define TBH_ US(40)
#define SBH_ US(26)
#define STW_ US(40)
#define TABH_ US(36)
#define PHEAD US(32)
#define PWID_ US(260)
#define TBH (PHIDE[JDH_PANE_TOOLBAR] ? 0 : TBH_)
#define SBH (PHIDE[JDH_PANE_STATUS] ? 0 : SBH_)
#define STW (PHIDE[JDH_PANE_STRIP] ? 0 : STW_)
#define TABH (PHIDE[JDH_PANE_TABS] ? 0 : TABH_)
static int WELCOME, WTAB; /* 시작 창 (프로젝트 없음) · 그 탭 (0 프로젝트 · 1 서버) */
static int EXPL = 1, LOGV = 1, LOGH = 220; /* 프로젝트 도구 창 · 실행 창 보임 · 실행 창 높이 */
static int EX, EY, EW, EH; /* 코드 칸 (줄 번호 포함) */
static int PW_, RT_; /* 프로젝트 창 너비 · 실행 창 머리 y */

static int logH(void) {
    if (!LOGV) return 0;
    int mx = H - TBH - SBH - TABH - PHEAD - 80, lh = LOGH;
    if (lh > mx) lh = mx;
    if (lh < 60) lh = 60;
    return lh;
}

static void layout(void) {
    PW_ = EXPL ? PWID_ : 0;
    RT_ = LOGV ? H - SBH - logH() - PHEAD : H - SBH;
    EX = STW + PW_;
    EY = TBH + TABH;
    EW = W - EX - plRightW();
    EH = RT_ - EY;
    if (EH < LH) EH = LH;
    if (EW < 50) EW = 50;
}

/* Windows GUTW = 52 */
static int gutW(void) {
    int d = 1;
    for (int n = B.nl; n >= 10; n /= 10) d++;
    int w = d * CW + US(20);
    return w < US(52) ? US(52) : w;
}
