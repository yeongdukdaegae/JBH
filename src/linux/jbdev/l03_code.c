/* l03_code.c — 코드 줄 그리기 · 커서 · 열린 파일
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static int rows(void) {
    int r = EH / LH;
    return r < 1 ? 1 : r;
}

/* 누를 수 있는 곳 (그릴 때 모음) */
enum {
    HB_NONE,
    HB_MENU,
    HB_PROJ,
    HB_SHELL,
    HB_DEBUG,
    HB_RUN,
    HB_CHECK,
    HB_STOP,
    HB_SET,
    HB_STRIP_PROJ,
    HB_STRIP_LOG,
    HB_TAB,
    HB_TABX,
    HB_LOGCLR,
    HB_LOGHIDE,
    HB_TREE,
    HB_TFILE,
    HB_TDIR,
    HB_TREN,
    HB_TDEL,
    HB_TMORE,
    HB_DCONT,
    HB_DOVER,
    HB_DINTO,
    HB_DOUT,
    HB_WTAB,
    HB_WNEW,
    HB_WOPEN,
    HB_WREC
};

typedef struct {
    int x, y, w, h, id, arg;
} Hit;

static Hit HITS[256];
static int NHIT;

static void hit(int x, int y, int w, int h, int id, int arg) {
    if (NHIT < 256) HITS[NHIT++] = (Hit){x, y, w, h, id, arg};
}

static int hitAt(int x, int y, int *arg) {
    for (int i = NHIT - 1; i >= 0; i--) {
        Hit *k = &HITS[i];
        if (x >= k->x && y >= k->y && x < k->x + k->w && y < k->y + k->h) {
            if (arg) *arg = k->arg;
            return k->id;
        }
    }
    return HB_NONE;
}

static int HOVER = -1, HOVERARG;

/* 둥근 사각형 · 선 (작은 반지름만 — 모서리 픽셀을 비움) */
static void roundRect(int x, int y, int w, int h, int r, uint32_t c) {
    for (int j = 0; j < h; j++) {
        int in = 0;
        if (j < r) in = r - (int)(0.5 + __builtin_sqrt((double)(r * r - (r - j - 0.5) * (r - j - 0.5))));
        else if (j >= h - r) {
            int q = j - (h - r);
            in = r - (int)(0.5 + __builtin_sqrt((double)(r * r - (q + 0.5) * (q + 0.5))));
        }
        fill(x + in, y + j, w - 2 * in, 1, c);
    }
}

static void frameRect(int x, int y, int w, int h, uint32_t c) {
    fill(x, y, w, 1, c);
    fill(x, y + h - 1, w, 1, c);
    fill(x, y, 1, h, c);
    fill(x + w - 1, y, 1, h, c);
}

static void line(int x0, int y0, int x1, int y1, int t, uint32_t c) {
    int n = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
    if (!n) n = 1;
    for (int i = 0; i <= n; i++) fill(x0 + (x1 - x0) * i / n - t / 2, y0 + (y1 - y0) * i / n - t / 2, t, t, c);
}

static void triRight(int x, int y, int s, uint32_t c) {
    for (int j = 0; j < s; j++) {
        int w = (j < s / 2 ? j : s - 1 - j) * 2 * 7 / 8 + 1;
        fill(x, y + j, w, 1, c);
    }
}

/* ================= 문서 (탭) ================= */
static int isId(int c) {
    return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80;
}

static int wordKind(const char *w, size_t n) {
    static const char *KW[] = {"Use",  "use",   "Lib", "call",   "var",  "public", "private", "if",  "else",
                               "loop", "while", "run", "func",   "true", "false",  "as",      "obj", "cam",
                               "spk",  "to",    "for", "parent", "id",   "Type",   "try",  "catch", NULL};
    static const char *TY[] = {"int", "float", "double", "string", "bit", "matrix", "list", "compound", "data", NULL};
    for (int i = 0; KW[i]; i++)
        if (strlen(KW[i]) == n && !memcmp(KW[i], w, n)) return K_KW;
    for (int i = 0; TY[i]; i++)
        if (strlen(TY[i]) == n && !memcmp(TY[i], w, n)) return K_TYPE;
    return K_TEXT;
}

static int inBlockAt(int l) { /* 이 줄이 블록 주석 안에서 시작하나 (위쪽을 훑음 · 보이는 줄마다 이어 씀) */
    if (isMd()) return 0;
    static int cacheL = -1, cacheV;
    static size_t cacheLen;
    if (cacheL >= 0 && l == cacheL && cacheLen == blen()) return cacheV;
    int in = 0;
    size_t e = B.ls[l];
    if (isJson()) { /* JSON: 이 줄 앞의 괄호 깊이 */
        for (size_t i = 0; i < e; i++) {
            char c = bat(i);
            if (c == '"') {
                i++;
                while (i < e && bat(i) != '"' && bat(i) != '\n') {
                    if (bat(i) == '\\') i++;
                    i++;
                }
            } else if (c == '/' && i + 1 < e && bat(i + 1) == '/') {
                while (i < e && bat(i) != '\n') i++;
            } else if (c == '{' || c == '[') in++;
            else if ((c == '}' || c == ']') && in > 0) in--;
        }
        cacheL = l;
        cacheV = in;
        cacheLen = blen();
        return in;
    }
    for (size_t i = 0; i + 1 < e; i++) {
        char c = bat(i);
        if (in) {
            if (c == '*' && bat(i + 1) == '/') {
                in = 0;
                i++;
            }
            continue;
        }
        if (c == '/' && bat(i + 1) == '/') {
            while (i < e && bat(i) != '\n') i++;
            continue;
        }
        if (c == '"') {
            i++;
            while (i < e && bat(i) != '"' && bat(i) != '\n') i++;
            continue;
        }
        if (c == '/' && bat(i + 1) == '*') {
            in = 1;
            i++;
        }
    }
    cacheL = l;
    cacheV = in;
    cacheLen = blen();
    return in;
}

static const char *runIdAt(int l); /* 아래 relPath 뒤 */

static void drawLine(int l, int row, int *blockIn) { /* Windows 처럼 줄 번호 칸도 편집기 바탕 · 현재 줄은 번호만 밝게 */
    int y = EY + row * LH, gw = gutW();
    int curL = lineOf(CUR);
    if (y >= EY + EH) return;
    clip(EX, EY, EW, EH);
    /* 실시간 검사 오류 줄 = 빨강 (Windows: 줄 번호 칸 mix(bg, red, 70)) */
    int err = LINTLN > 0 && LINTVER == VER ? l == LINTLN - 1 : l == errAt() - 1;
    /* 디버거가 멈춘 줄 = 노랑 (mix(bg, yellow, 90)) */
    int dl = DBGPAUSE && PATH && !strcmp(DBGPATH, PATH) && l == DBGLINE - 1;
    fill(EX, y, EW, LH, dl ? mixT(TH.bg, SY.yellow, 60) : err ? mixT(TH.bg, SY.red, 40) : TH.bg);
    if (err) fill(EX, y, gw, LH, mixT(TH.bg, SY.red, 70));
    if (dl) fill(EX, y, gw, LH, mixT(TH.bg, SY.yellow, 90));
    if (l < B.nl && bpAt(PATH, l + 1) >= 0) roundRect(EX + 4, y + LH / 2 - 5, 10, 10, 5, SY.red); /* 중단점 */
    if (l < B.nl) {
        char num[16];
        int nn = snprintf(num, sizeof num, "%d", l + 1);
        for (int i = 0; i < nn; i++)
            drawGlyph(EX + gw - 12 - (nn - i) * CW, y, (uint32_t)num[i],
                      err ? SY.red : mixT(TH.bg, TH.text, l == curL ? 170 : 80), 1, EX + gw, 0);
        size_t s = B.ls[l], e = lineEnd(l), n = e - s;
        static char *ln;
        static size_t lcap;
        if (n + 1 > lcap) {
            lcap = n + 256;
            ln = xrealloc(ln, lcap);
        }
        for (size_t i = 0; i < n; i++) {
            ln[i] = bat(s + i);
        }
        ln[n] = 0;
        int x = EX + gw + 4, in = *blockIn, X1 = EX + EW;
        size_t i = 0;
        size_t sa = 0, sb = 0;
        if (hasSelD()) {
            sa = SEL < CUR ? SEL : CUR;
            sb = SEL < CUR ? CUR : SEL;
        }
        int plain = isPlain();
        /* JSON — Windows jsonColor 와 같은 규칙 (키 = 같은 줄에서 뒤에 ':' 가 오는 문자열) · in = 괄호 깊이 */
        if (plain || isJson()) {
            static unsigned char *kk;
            static size_t kcap;
            if (n + 1 > kcap) {
                kcap = n + 256;
                kk = xrealloc(kk, kcap);
            }
            memset(kk, K_TEXT, n);
            for (size_t j = plain ? n : 0; j < n;) {
                char c = ln[j];
                if (c == '"') {
                    size_t q = j + 1;
                    while (q < n && ln[q] != '"') {
                        if (ln[q] == '\\' && q + 1 < n) q++;
                        q++;
                    }
                    if (q < n) q++;
                    size_t k2 = q;
                    while (k2 < n && (ln[k2] == ' ' || ln[k2] == '\t')) k2++;
                    memset(kk + j, k2 < n && ln[k2] == ':' ? K_JKEY : K_JSTR, q - j);
                    j = q;
                } else if (c == '/' && j + 1 < n && ln[j + 1] == '/') {
                    memset(kk + j, K_COM, n - j);
                    j = n;
                } else if (c == '{' || c == '[') {
                    kk[j++] = (unsigned char)(K_BR1 + in % 3);
                    in++;
                } else if (c == '}' || c == ']') {
                    if (in > 0) in--;
                    kk[j++] = (unsigned char)(K_BR1 + in % 3);
                } else if ((c >= '0' && c <= '9') || (c == '-' && j + 1 < n && ln[j + 1] >= '0' && ln[j + 1] <= '9')) {
                    size_t q = j + 1;
                    while (q < n && (isId((unsigned char)ln[q]) || ln[q] == '.' ||
                                     ((ln[q] == '+' || ln[q] == '-') && (ln[q - 1] == 'e' || ln[q - 1] == 'E'))))
                        q++;
                    memset(kk + j, K_JNUM, q - j);
                    j = q;
                } else if (isId((unsigned char)c)) {
                    size_t q = j;
                    while (q < n && isId((unsigned char)ln[q])) q++;
                    if ((q - j == 4 && (!memcmp(ln + j, "true", 4) || !memcmp(ln + j, "null", 4))) ||
                        (q - j == 5 && !memcmp(ln + j, "false", 5)))
                        memset(kk + j, K_JLIT, q - j);
                    j = q;
                } else j++;
            }
            while (i < n && x < X1) {
                size_t at = s + i;
                int k = kk[i];
                uint32_t cp = u8next(ln, n, &i);
                int cells = cp == '\t' ? 4 : wide(cp) ? 2 : 1;
                if (sa != sb && at >= sa && at < sb) fill(x, y, cells * CW, LH, TH.accent2);
                if (cp != ' ' && cp != '\t') drawGlyph(x, y, cp, kindCol(k), cells, X1, k == K_COM ? 2 : 0);
                x += cells * CW;
            }
            i = n;
        } else if (isMd()) { /* 마크다운 (.md · .jbx 설명서) — Windows mdColor 와 같은 규칙 */
            static unsigned char *kk;
            static size_t kcap;
            if (n + 1 > kcap) {
                kcap = n + 256;
                kk = xrealloc(kk, kcap);
            }
            memset(kk, K_TEXT, n);
            size_t b0 = 0;
            while (b0 < n && (ln[b0] == ' ' || ln[b0] == '\t')) b0++;
            if (b0 < n && ln[b0] == '#') memset(kk + b0, K_KW, n - b0);
            else if (n - b0 >= 3 && !strncmp(ln + b0, "```", 3)) memset(kk + b0, K_COM, n - b0);
            else if (b0 < n && ln[b0] == '>') memset(kk + b0, K_COM, n - b0);
            else {
                if (b0 + 1 < n && (ln[b0] == '-' || ln[b0] == '*' || ln[b0] == '+') && ln[b0 + 1] == ' ')
                    kk[b0] = K_NUM;
                else {
                    size_t d = b0;
                    while (d < n && ln[d] >= '0' && ln[d] <= '9') d++;
                    if (d > b0 && d + 1 < n && ln[d] == '.' && ln[d + 1] == ' ') memset(kk + b0, K_NUM, d + 1 - b0);
                }
                for (size_t j = b0; j < n; j++) {
                    if (ln[j] == '`') {
                        size_t q = j + 1;
                        while (q < n && ln[q] != '`') q++;
                        if (q < n) {
                            memset(kk + j, K_STR, q + 1 - j);
                            j = q;
                        }
                    } else if (ln[j] == '*' && j + 1 < n && ln[j + 1] == '*') {
                        size_t q = j + 2;
                        while (q + 1 < n && !(ln[q] == '*' && ln[q + 1] == '*')) q++;
                        if (q + 1 < n) {
                            memset(kk + j, K_TYPE, q + 2 - j);
                            j = q + 1;
                        }
                    }
                }
            }
            while (i < n && x < X1) {
                size_t at = s + i;
                int k = kk[i];
                uint32_t cp = u8next(ln, n, &i);
                int cells = cp == '\t' ? 4 : wide(cp) ? 2 : 1;
                if (sa != sb && at >= sa && at < sb) fill(x, y, cells * CW, LH, TH.accent2);
                if (cp != ' ' && cp != '\t')
                    drawGlyph(x, y, cp, kindCol(k), cells, X1, k == K_KW ? 1 : k == K_COM ? 2 : 0);
                x += cells * CW;
            }
            i = n;
        }
        while (i < n && x < X1) {
            int k = K_TEXT;
            size_t j = i;
            if (in) {
                while (j < n && !(ln[j] == '*' && j + 1 < n && ln[j + 1] == '/')) j++;
                if (j < n) {
                    j += 2;
                    in = 0;
                }
                k = K_COM;
            } else if (ln[i] == '/' && i + 1 < n && ln[i + 1] == '/') {
                j = n;
                k = K_COM;
            } else if (ln[i] == '/' && i + 1 < n && ln[i + 1] == '*') {
                j = i + 2;
                while (j < n && !(ln[j] == '*' && j + 1 < n && ln[j + 1] == '/')) j++;
                if (j < n) j += 2;
                else in = 1;
                k = K_COM;
            } else if (ln[i] == '"') {
                j = i + 1;
                while (j < n && ln[j] != '"') {
                    if (ln[j] == '\\' && j + 1 < n) j++;
                    j++;
                }
                if (j < n) j++;
                k = K_STR;
            } else if (ln[i] >= '0' && ln[i] <= '9') {
                while (j < n && (isId((unsigned char)ln[j]) || ln[j] == '.')) j++;
                k = K_NUM;
            } else if (isId((unsigned char)ln[i])) {
                while (j < n && isId((unsigned char)ln[j])) j++;
                k = wordKind(ln + i, j - i);
            } else j = i + 1;
            uint32_t col = kindCol(k);
            int style = k == K_KW ? 1 : k == K_COM ? 2 : 0;
            while (i < j && x < X1) {
                size_t at = s + i;
                uint32_t cp = u8next(ln, n, &i);
                int cells = cp == '\t' ? 4 : wide(cp) ? 2 : 1;
                if (sa != sb && at >= sa && at < sb) fill(x, y, cells * CW, LH, TH.accent2); /* 고른 곳 */
                if (cp != ' ' && cp != '\t') drawGlyph(x, y, cp, col, cells, X1, style);
                x += cells * CW;
            }
        }
        if (sa != sb && sa <= e && sb > e) fill(x, y, CW / 2, LH, TH.accent2); /* 줄바꿈까지 골랐음 */
        /* run 의 자동 id */
        {
            const char *rid = runIdAt(l);
            if (rid) {
                int rx = x + 3 * CW;
                for (const char *c = rid; *c && rx < X1; c++, rx += CW)
                    drawGlyph(rx, y, (uint32_t)(unsigned char)*c, mixT(TH.bg, TH.text, 70), 1, X1, 0);
            }
        }
        *blockIn = in;
    }
    noclip();
    damage(EX, y, EW, LH);
}

static int colOf(size_t p) { /* 줄 머리부터 칸 수 */
    int l = lineOf(p);
    size_t s = B.ls[l];
    int c = 0;
    char tmp[4];
    for (size_t i = s; i < p;) {
        size_t k = 0;
        tmp[0] = bat(i);
        unsigned char u = (unsigned char)tmp[0];
        int len = u < 0x80 ? 1 : u >= 0xF0 ? 4 : u >= 0xE0 ? 3 : u >= 0xC0 ? 2 : 1;
        for (int q = 1; q < len && i + q < blen(); q++) {
            tmp[q] = bat(i + q);
        }
        uint32_t cp = u8next(tmp, (size_t)len, &k);
        c += cp == '\t' ? 4 : wide(cp) ? 2 : 1;
        i += k ? k : 1;
    }
    return c;
}

static size_t posAtCol(int l, int col) {
    size_t s = B.ls[l], e = lineEnd(l);
    int c = 0;
    char tmp[4];
    for (size_t i = s; i < e;) {
        size_t k = 0;
        unsigned char u = (unsigned char)bat(i);
        int len = u < 0x80 ? 1 : u >= 0xF0 ? 4 : u >= 0xE0 ? 3 : u >= 0xC0 ? 2 : 1;
        for (int q = 0; q < len && i + q < blen(); q++) {
            tmp[q] = bat(i + q);
        }
        uint32_t cp = u8next(tmp, (size_t)len, &k);
        int w = cp == '\t' ? 4 : wide(cp) ? 2 : 1;
        if (c + w > col) {
            return (col - c) * 2 >= w ? i + k : i;
        }
        c += w;
        i += k ? k : 1;
    }
    return e;
}

static void drawCursor(void) {
    if (!fb || !win || CVDOC || SIDEMAXL) return;
    int l = lineOf(CUR), row = l - TOP;
    if (row < 0 || row >= rows() || !BLINK) return;
    int x = EX + gutW() + 4 + colOf(CUR) * CW, y = EY + row * LH;
    if (x >= EX + EW) return;
    clip(EX, EY, EW, EH);
    fill(x, y + 3, 2, LH - 6, TH.text);
    noclip();
    damage(x, y, 2, LH);
}

static void drawStatus(void);
static void overlays(void); /* 편집기를 다시 그린 뒤 그 위에 뜬 것 (자동완성 · 메뉴 · 입력 칸) 을 다시 */
static char STATUSMSG[600]; /* 상태 줄 가운데 (자동완성 설명 등 · 비면 검사 오류) */

static void redrawEditor(void) {
    if (!fb || !win) return;
    if (SIDEMAXL) {
        drawStatus();
        overlays();
        return;
    } /* 사이드바가 덮음 */
    if (CVDOC) {
        cvPaintTabNow();
        drawStatus();
        overlays();
        return;
    } /* 플러그인 탭 */
    int in = TOP < B.nl ? inBlockAt(TOP) : 0, r = rows();
    for (int k = 0; k < r; k++) drawLine(TOP + k, k, &in);
    int y = EY + r * LH;
    if (y < EY + EH) {
        fill(EX, y, EW, EY + EH - y, TH.bg);
        damage(EX, y, EW, EY + EH - y);
    }
    drawCursor();
    drawStatus();
    overlays();
}

static void redrawAll(void) { redrawEditor(); }

static void redrawLines(int a, int b) { /* 줄 a ~ b 만 (주석이 이어지면 끝까지) */
    if (!fb || !win || CVDOC || SIDEMAXL) return;
    if (a < TOP) {
        a = TOP;
    }
    int in = a < B.nl ? inBlockAt(a) : 0;
    for (int l = a; l < TOP + rows(); l++) {
        drawLine(l, l - TOP, &in);
        if (l >= b && !in) break;
    }
    drawCursor();
    drawStatus();
    overlays();
}

static int ensureVisible(void) { /* 화면을 옮겼으면 1 */
    int l = lineOf(CUR), r = rows();
    if (l < TOP) {
        TOP = l;
        return 1;
    }
    if (l >= TOP + r) {
        TOP = l - r + 1;
        return 1;
    }
    return 0;
}

/* 되돌리기 기록 · 문서 묶음 */
typedef struct {
    int ins;
    size_t pos, n;
    char *t;
    size_t curBefore, curAfter;
    int group;
} Undo;

static Undo *UN;
static int NUN, UNPOS, UNCAP, UNGROUP;
static double lastTypeAt;

/* cv = 플러그인 탭 (cvTab 번호) */
typedef struct {
    Buf b;
    char *path;
    int mod;
    size_t cur, sel;
    int top, wantcol;
    Undo *un;
    int nun, unpos, uncap, ungroup;
    unsigned ver;
    int lintLn;
    unsigned lintVer;
    char lintMsg[512];
    int ro, cv;
} Doc;

static Doc *DOCS;
static int NDOC, CURD = -1;
static char *PROJDIR, *PROJNAME;

static void docOut(void) {
    if (CURD < 0) return;
    Doc *d = &DOCS[CURD];
    d->b = B;
    d->path = PATH;
    d->mod = MODIFIED;
    d->cur = CUR;
    d->sel = SEL;
    d->top = TOP;
    d->wantcol = WANTCOL;
    d->un = UN;
    d->nun = NUN;
    d->unpos = UNPOS;
    d->uncap = UNCAP;
    d->ungroup = UNGROUP;
    d->ver = VER;
    d->lintLn = LINTLN;
    d->lintVer = LINTVER;
    memcpy(d->lintMsg, LINTMSG, sizeof LINTMSG);
    d->ro = RO;
    d->cv = CVDOC;
}

static void docIn(int i) {
    Doc *d = &DOCS[i];
    B = d->b;
    PATH = d->path;
    MODIFIED = d->mod;
    CUR = d->cur;
    SEL = d->sel;
    TOP = d->top;
    WANTCOL = d->wantcol;
    UN = d->un;
    NUN = d->nun;
    UNPOS = d->unpos;
    UNCAP = d->uncap;
    UNGROUP = d->ungroup;
    VER = d->ver;
    LINTLN = d->lintLn;
    LINTVER = d->lintVer;
    memcpy(LINTMSG, d->lintMsg, sizeof LINTMSG);
    RO = d->ro;
    CVDOC = d->cv;
    CURD = i;
    if (!CVDOC) LINTDUE = nowMs() + 300;
}
