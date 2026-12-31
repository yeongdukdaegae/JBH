/* d02_theme.c — 모양 (색 · 그리기 도구 · 설정 파일 · 로그 칸)
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 모양 — 웹 판 에디터와 같은 색 (컬러 · 흑백) ================= */
typedef struct {
    COLORREF bg, panel, panel2, line, text, dim, accent, deep, accent2;
} Theme;
#if 0
static const Theme TH_COLOR_UNUSED = {RGB(0, 0, 12), RGB(1, 1, 20), RGB(3, 3, 30), RGB(11, 11, 56), RGB(233, 230, 245), RGB(140, 135, 166), RGB(92, 104, 255), RGB(0, 0, 159), RGB(42, 52, 224)};
#endif
/* IntelliJ IDEA (New UI · Dark) 의 회색 계열 — bg = 편집기 · panel = 도구 창 · 막대 · panel2 = 칸 · 강조 · line =
 * 나눔 줄 · deep = 테두리 · 주 단추 · accent2 = 고른 줄 */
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
static Theme TH;
static int themeNow(void);
static int themeLight(void);

/* 글자 색 (구문 · 로그): 어두운 테마 = 원래 JawBreaker 색 · 라이트 = 흰 바탕에서 읽히는 짙은 색 */
typedef struct {
    COLORREF mint, red, pink, yellow, violet, blue, orange, ts, com, code;
} SynCol;

static const SynCol SY_DARK = {RGB(77, 226, 180),  RGB(255, 107, 107), RGB(255, 93, 143),  RGB(255, 209, 102),
                               RGB(182, 156, 255), RGB(108, 182, 255), RGB(255, 166, 107), RGB(93, 88, 121),
                               RGB(111, 106, 138), RGB(233, 230, 245)};
static const SynCol SY_LIGHT = {RGB(10, 135, 100),  RGB(214, 40, 40),  RGB(208, 36, 100), RGB(168, 104, 0),
                                RGB(104, 64, 214),  RGB(20, 110, 200), RGB(196, 96, 20),  RGB(150, 150, 168),
                                RGB(128, 128, 150), RGB(28, 29, 33)};
static SynCol SY;

typedef struct {
    wchar_t name[32];
    int light;
    Theme th;
    SynCol sy;
} PlTheme; /* API 2 theme() */

static PlTheme PTH[16];
static int NPTH;
#define CR_MINT SY.mint
#define CR_RED SY.red
#define CR_PINK SY.pink
#define CR_YELLOW SY.yellow
#define CR_VIOLET SY.violet
#define CR_BLUE SY.blue
#define CR_ORANGE SY.orange
#define CR_TS SY.ts
#define CR_COM SY.com
#define CR_CODE SY.code /* 코드 · 로그의 보통 글자 */
static HBRUSH brBg, brPanel, brPanel2;

static COLORREF mix(COLORREF a, COLORREF b, int t) { /* a 에서 b 쪽으로 t/256 */
    return RGB((GetRValue(a) * (256 - t) + GetRValue(b) * t) >> 8, (GetGValue(a) * (256 - t) + GetGValue(b) * t) >> 8,
               (GetBValue(a) * (256 - t) + GetBValue(b) * t) >> 8);
}

/* 설정 (☰ → 설정): 언어 · 램 한도 · UI · 실행 전 저장 묻기 — %APPDATA%\JDH\dev-settings.txt */
static const wchar_t *LANGNAME[5] = {L"한국어", L"English", L"日本語", L"简体中文", L"繁體中文"};

static int appPath(const wchar_t *name, wchar_t *out) {
    wchar_t app[MAX_PATH];
    DWORD an = GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH);
    if (!an || an >= MAX_PATH - 60) return 0;
    _snwprintf(out, MAX_PATH, L"%ls\\JDH", app);
    CreateDirectoryW(out, NULL);
    _snwprintf(out, MAX_PATH, L"%ls\\JDH\\%ls", app, name);
    out[MAX_PATH - 1] = 0;
    return 1;
}

/* 편집기 · 로그 글꼴 (설정 → 표시 → 편집기 글꼴) — BSTR 꼴 (앞에 바이트 수 · TOM SetName 에 그대로) · 가져온 글꼴 =
 * %APPDATA%\\JDH\\fonts */
static struct {
    UINT32 n;
    wchar_t s[LF_FACESIZE];
} CODEF_B = {16, L"Consolas"};

#define CODEFACE CODEF_B.s

static void codeFaceSet(const wchar_t *f) {
    if (!f || !*f) f = L"Consolas";
    wcsncpy(CODEF_B.s, f, LF_FACESIZE - 1);
    CODEF_B.s[LF_FACESIZE - 1] = 0;
    CODEF_B.n = (UINT32)(wcslen(CODEF_B.s) * 2);
}

static int appPath(const wchar_t *name, wchar_t *out);

/* 글꼴 파일의 이름 (name 표 · nameID 1 · Windows 판 영어 먼저) — .ttf · .otf · .ttc (첫 글꼴) */
static int fontFamily(const wchar_t *path, wchar_t *out) {
    out[0] = 0;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD sz = GetFileSize(f, NULL), n = 0;
    if (sz < 12 || sz > (64u << 20)) {
        CloseHandle(f);
        return 0;
    }
    unsigned char *b = malloc(sz);
    if (!b) {
        CloseHandle(f);
        return 0;
    }
    ReadFile(f, b, sz, &n, NULL);
    CloseHandle(f);
    if (n != sz) {
        free(b);
        return 0;
    }
#define U16(o) ((unsigned)b[o] << 8 | b[(o) + 1])
#define U32(o) ((unsigned)b[o] << 24 | (unsigned)b[(o) + 1] << 16 | (unsigned)b[(o) + 2] << 8 | b[(o) + 3])
    unsigned base = 0;
    if (!memcmp(b, "ttcf", 4) && sz >= 16) base = U32(12);
    int ok = 0;
    if (base + 12 <= sz) {
        unsigned nt = U16(base + 4);
        for (unsigned t = 0; t < nt && base + 12 + t * 16 + 16 <= sz; t++) {
            unsigned e = base + 12 + t * 16;
            if (memcmp(b + e, "name", 4)) continue;
            unsigned o = U32(e + 8);
            if (o + 6 > sz) break;
            unsigned cnt = U16(o + 2), so = o + U16(o + 4);
            int best = -1;
            for (unsigned r = 0; r < cnt && o + 6 + r * 12 + 12 <= sz; r++) {
                unsigned q = o + 6 + r * 12;
                if (U16(q + 6) != 1) continue;
                int sc = U16(q) == 3 ? (U16(q + 4) == 0x409 ? 3 : 2) : U16(q) == 1 ? 1 : 0;
                if (sc <= best) continue;
                unsigned L = U16(q + 8), s0 = so + U16(q + 10);
                if (s0 + L > sz) continue;
                int k = 0;
                if (U16(q) == 3) {
                    for (unsigned i = 0; i + 1 < L && k < LF_FACESIZE - 1; i += 2) out[k++] = (wchar_t)U16(s0 + i);
                } else
                    for (unsigned i = 0; i < L && k < LF_FACESIZE - 1; i++) out[k++] = b[s0 + i];
                out[k] = 0;
                if (k) {
                    best = sc;
                    ok = 1;
                }
            }
            break;
        }
    }
#undef U16
#undef U32
    free(b);
    return ok;
}

static void fontsLoadAll(void) { /* 가져온 글꼴을 이 프로세스에만 (FR_PRIVATE · Windows 에 설치하지 않음) */
    wchar_t d[MAX_PATH], q[MAX_PATH];
    if (!appPath(L"fonts", d)) return;
    CreateDirectoryW(d, NULL);
    _snwprintf(q, MAX_PATH, L"%ls\\*", d);
    q[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(q, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const wchar_t *x = wcsrchr(fd.cFileName, L'.');
        if (!x || (_wcsicmp(x, L".ttf") && _wcsicmp(x, L".otf") && _wcsicmp(x, L".ttc"))) continue;
        wchar_t p[MAX_PATH];
        _snwprintf(p, MAX_PATH, L"%ls\\%ls", d, fd.cFileName);
        p[MAX_PATH - 1] = 0;
        AddFontResourceExW(p, FR_PRIVATE, 0);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void cfgLoad(void) {
    wchar_t p[MAX_PATH];
    if (!appPath(L"dev-settings.txt", p)) return;
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    static char b[8192];
    DWORD n = 0;
    ReadFile(f, b, sizeof b - 1, &n, NULL);
    CloseHandle(f);
    b[n] = 0;
    for (char *ln = strtok(b, "\r\n"); ln; ln = strtok(NULL, "\r\n")) {
        char *eq = strchr(ln, '=');
        if (!eq) continue;
        *eq++ = 0;
        if (!strcmp(ln, "lang")) {
            for (int i = 0; i < 5; i++) {
                char c[8];
                WideCharToMultiByte(CP_UTF8, 0, LANGCODE[i], -1, c, 8, NULL, NULL);
                if (!strcmp(eq, c)) CFG.lang = i;
            }
        }
        /* MB (0 = 자동 · 예전의 0 = 무제한 → 8192) */
        else if (!strcmp(ln, "ram")) {
            int v = atoi(eq);
            CFG.ram = !strcmp(eq, "auto") ? 0 : v <= 0 ? 8192 : v < 128 ? 128 : v > 8192 ? 8192 : v / 128 * 128;
        } else if (!strcmp(ln, "theme")) {
            int v = atoi(eq);
            CFG.mono = v >= 0 && v <= 2 ? v : 0;
        } else if (!strcmp(ln, "zoom")) {
            int v = atoi(eq);
            ZOOM = v < 50 ? 50 : v > 300 ? 300 : v;
        } else if (!strcmp(ln, "runask")) CFG.askRun = atoi(eq) != 0;
        else if (!strcmp(ln, "sepcon")) CFG.sepCon = atoi(eq) != 0;
        else if (!strcmp(ln, "majoronly")) UPD_MAJOR = atoi(eq) != 0;
        else if (!strcmp(ln, "glnote")) GLNOTE = atoi(eq) != 0;
        else if (!strcmp(ln, "autosave")) {
            int v = atoi(eq);
            AUTOSAVE = v < 0 ? 0 : v > 60 ? 60 : v;
        } else if (!strcmp(ln, "dirsync")) {
            int v = atoi(eq);
            DIRSYNC = v < 0 ? 0 : v > 600 ? 600 : v;
        } else if (!strcmp(ln, "ambient")) {
            MultiByteToWideChar(CP_UTF8, 0, eq, -1, AMBPATH, MAX_PATH);
            AMBPATH[MAX_PATH - 1] = 0;
        } else if (!strcmp(ln, "ambon")) AMBON = atoi(eq) != 0;
        else if (!strcmp(ln, "ambvol")) {
            int v = atoi(eq);
            AMBVOL = v < 0 ? 0 : v > 100 ? 100 : v;
        } else if (!strcmp(ln, "projvol")) {
            int v = atoi(eq);
            PROJVOL = v < 0 ? 0 : v > 100 ? 100 : v;
        } else if (!strcmp(ln, "experimental")) EXP_ON = EXP_SET = atoi(eq) != 0;
        else if (!strcmp(ln, "codefont")) {
            wchar_t f[LF_FACESIZE];
            MultiByteToWideChar(CP_UTF8, 0, eq, -1, f, LF_FACESIZE);
            f[LF_FACESIZE - 1] = 0;
            codeFaceSet(f);
        } else if (!strcmp(ln, "ptheme")) {
            MultiByteToWideChar(CP_UTF8, 0, eq, -1, PTSEL, 32);
            PTSEL[31] = 0;
        } else if (!strcmp(ln, "sidew")) {
            int v = atoi(eq);
            SIDEW = v < 220 ? 220 : v > 1200 ? 1200 : v;
        } else if (!strcmp(ln, "sideopen")) {
            MultiByteToWideChar(CP_UTF8, 0, eq, -1, SIDEOPEN, 64);
            SIDEOPEN[63] = 0;
        } else if (!strcmp(ln, "popt")) {
            char *c = strrchr(eq, ':');
            if (c) {
                *c = 0;
                wchar_t k[48];
                MultiByteToWideChar(CP_UTF8, 0, eq, -1, k, 48);
                k[47] = 0;
                PlOpt *o = poptFind(k, 1);
                if (o) o->val = atoi(c + 1) != 0;
            }
        }
    }
}

static void cfgSave(void) {
    wchar_t p[MAX_PATH];
    if (!appPath(L"dev-settings.txt", p)) return;
    static char b[8192];
    char lc[8] = "", rv[16], pt[100] = "", so[200] = "";
    WideCharToMultiByte(CP_UTF8, 0, PTSEL, -1, pt, 100, NULL, NULL);
    if (SIDEON >= 0 && SIDEON < NPLS) WideCharToMultiByte(CP_UTF8, 0, PLS[SIDEON].title, -1, so, 200, NULL, NULL);
    else if (!NPLS)
        WideCharToMultiByte(CP_UTF8, 0, SIDEOPEN, -1, so, 200, NULL,
                            NULL); /* 플러그인이 안 불렸으면 (안전 모드 등) 예전 값을 그대로 */
    if (CFG.lang >= 0) WideCharToMultiByte(CP_UTF8, 0, LANGCODE[CFG.lang], -1, lc, 8, NULL, NULL);
    if (CFG.ram) snprintf(rv, sizeof rv, "%d", CFG.ram);
    else strcpy(rv, "auto");
    int n = snprintf(
        b, sizeof b,
        "lang=%s\r\nram=%s\r\nrunask=%d\r\ntheme=%d\r\nsepcon=%d\r\nmajoronly=%d\r\nexperimental=%d\r\nptheme=%s\r\nsidew=%d\r"
        "\nsideopen=%s\r\nzoom=%d\r\nglnote=%d\r\n",
        lc, rv, CFG.askRun, CFG.mono, CFG.sepCon, UPD_MAJOR, EXP_SET, pt, SIDEW, so, ZOOM, GLNOTE);
    {
        char ap[MAX_PATH * 3] = "";
        WideCharToMultiByte(CP_UTF8, 0, AMBPATH, -1, ap, sizeof ap, NULL, NULL);
        ap[sizeof ap - 1] = 0;
        n += snprintf(b + n, sizeof b - n,
                      "autosave=%d\r\ndirsync=%d\r\nambient=%s\r\nambon=%d\r\nambvol=%d\r\nprojvol=%d\r\n", AUTOSAVE,
                      DIRSYNC, ap, AMBON, AMBVOL, PROJVOL);
    }
    {
        char cf[LF_FACESIZE * 3];
        WideCharToMultiByte(CP_UTF8, 0, CODEFACE, -1, cf, sizeof cf, NULL, NULL);
        cf[sizeof cf - 1] = 0;
        n += snprintf(b + n, sizeof b - n, "codefont=%s\r\n", cf);
    }
    for (int i = 0; i < NPOPT && n < (int)sizeof b - 200; i++)
        if (POPT[i].val >= 0) {
            char k[160];
            WideCharToMultiByte(CP_UTF8, 0, POPT[i].key, -1, k, 160, NULL, NULL);
            n += snprintf(b + n, sizeof b - n, "popt=%s:%d\r\n", k, POPT[i].val);
        }
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w;
    WriteFile(f, b, (DWORD)n, &w, NULL);
    CloseHandle(f);
}

/* 지금 테마 번호: 고른 플러그인 테마가 불러와져 있으면 3 + k · 아니면 CFG.mono (안전 모드 · 꺼진 플러그인 = 원래 테마) */
static int themeNow(void) {
    if (PTSEL[0])
        for (int k = 0; k < NPTH; k++)
            if (!wcscmp(PTH[k].name, PTSEL)) return 3 + k;
    return CFG.mono;
}

static int themeLight(void) {
    int t = themeNow();
    return t == 2 || (t >= 3 && PTH[t - 3].light);
}

static void themeSet(int t) { /* 0 기본 (IntelliJ 회색) · 1 더 어두운 다크 · 2 라이트 · 3 + k = 플러그인 테마 */
    if (t >= 3 && t - 3 < NPTH) {
        TH = PTH[t - 3].th;
        SY = PTH[t - 3].sy;
    } else {
        TH = t == 1 ? TH_DARK : t == 2 ? TH_LIGHT : TH_MONO;
        SY = t == 2 ? SY_LIGHT : SY_DARK;
    }
    if (brBg) {
        DeleteObject(brBg);
        DeleteObject(brPanel);
        DeleteObject(brPanel2);
    }
    brBg = CreateSolidBrush(TH.bg);
    brPanel = CreateSolidBrush(TH.panel);
    brPanel2 = CreateSolidBrush(TH.panel2);
}

/* 창 제목 줄도 어둡게 (Windows 10 1809+ · 없으면 그대로) */
static void darkTitle(HWND h) {
    typedef HRESULT(WINAPI * DwmSet)(HWND, DWORD, LPCVOID, DWORD);
    static DwmSet f;
    static int tried;
    if (!tried) {
        HMODULE m = LoadLibraryW(L"dwmapi.dll");
        if (m) f = (DwmSet)(void *)GetProcAddress(m, "DwmSetWindowAttribute");
        tried = 1;
    }
    BOOL on = !themeLight();
    if (f && f(h, 20, &on, sizeof on) != S_OK) f(h, 19, &on, sizeof on);
}

static void darkScroll(HWND h) { /* 어두운 스크롤 막대 (Windows 10+) */
    typedef HRESULT(WINAPI * SetTheme)(HWND, LPCWSTR, LPCWSTR);
    static SetTheme f;
    static int tried;
    if (!tried) {
        HMODULE m = LoadLibraryW(L"uxtheme.dll");
        if (m) f = (SetTheme)(void *)GetProcAddress(m, "SetWindowTheme");
        tried = 1;
    }
    if (f) f(h, themeLight() ? L"Explorer" : L"DarkMode_Explorer", NULL);
}

static void fillRect(HDC dc, int x, int y, int w, int h, COLORREF c) {
    RECT r = {x, y, x + w, y + h};
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

static void roundRect(HDC dc, int x, int y, int w, int h, int rad, COLORREF fill, COLORREF edge) {
    HBRUSH b = CreateSolidBrush(fill);
    HPEN pn = CreatePen(PS_SOLID, 1, edge);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pn);
    RoundRect(dc, x, y, x + w, y + h, rad, rad);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(pn);
}

static void textAt(HDC dc, HFONT f, COLORREF c, int x, int y, int w, int h, const wchar_t *t, UINT fmt) {
    HGDIOBJ o = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    RECT r = {x, y, x + w, y + h};
    DrawTextW(dc, t, -1, &r, fmt | DT_NOPREFIX);
    SelectObject(dc, o);
}

static int textW(HDC dc, HFONT f, const wchar_t *t) {
    HGDIOBJ o = SelectObject(dc, f);
    SIZE z;
    GetTextExtentPoint32W(dc, t, (int)wcslen(t), &z);
    SelectObject(dc, o);
    return z.cx;
}

static void status(const wchar_t *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(STATUS, 512, fmt, ap);
    va_end(ap);
    STATUS[511] = 0;
    if (hPath) InvalidateRect(hPath, NULL, FALSE);
}

/* 로그 칸 — 웹 판처럼 줄마다 시각 (흐리게) · 색 (✖ = 빨강 · 편집기 알림 = 민트 · 프로그램 출력 = 글자색) */
static int LOGBOL = 1;
static COLORREF LOGCOL;
/* 링크 [[주소|색]]: 실행기가 터미널 링크 (ESC]8;;주소 ESC\\ · ESC[38;2;r;g;bm) 로 찍음 → 그 색 · 밑줄 · 누르면
 * 브라우저 (EN_LINK) */
static COLORREF LOGLC;
static int LOGLCON;
static wchar_t *LOGURL;

typedef struct {
    LONG a, b;
    wchar_t *url;
} LogLk;

static LogLk *LKS;
static int NLK, CAPLK;

static void logPut(const wchar_t *t, int n, COLORREF c) {
    if (n <= 0) return;
    /* 글자 자리 (줄바꿈 = 1) — GetWindowTextLength 는 \r\n 을 2 로 셈 */
    GETTEXTLENGTHEX gl = {GTL_NUMCHARS | GTL_PRECISE, 1200};
    int L = (int)SendMessageW(hLog, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    SendMessageW(hLog, EM_SETSEL, L, L);
    CHARFORMAT2W cf;
    ZeroMemory(&cf, sizeof cf);
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE | CFM_BOLD | CFM_ITALIC | CFM_LINK | CFM_UNDERLINE;
    cf.crTextColor = LOGLCON ? LOGLC : c;
    if (LOGURL) cf.dwEffects = CFE_LINK | CFE_UNDERLINE;
    else if (LOGLCON) cf.dwEffects = CFE_UNDERLINE;
    /* 나뉘어 온 같은 링크는 하나로 */
    if (LOGURL && NLK && LKS[NLK - 1].b == L && !wcscmp(LKS[NLK - 1].url, LOGURL)) LKS[NLK - 1].b = L + n;
    else if (LOGURL) {
        if (NLK == CAPLK) {
            CAPLK = CAPLK ? CAPLK * 2 : 16;
            LKS = realloc(LKS, sizeof(LogLk) * CAPLK);
        }
        LKS[NLK].a = L;
        LKS[NLK].b = L + n;
        LKS[NLK].url = _wcsdup(LOGURL);
        NLK++;
    }
    /* 줄마다 글꼴 · 크기를 다시 정함 (이모지 뒤에 글꼴이 바뀌지 않게) */
    wcscpy(cf.szFaceName, CODEFACE);
    cf.yHeight = 13 * 15;
    SendMessageW(hLog, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    wchar_t *b = malloc((n + 1) * sizeof(wchar_t));
    memcpy(b, t, n * sizeof(wchar_t));
    b[n] = 0;
    SendMessageW(hLog, EM_REPLACESEL, FALSE, (LPARAM)b);
    free(b);
}

static void logSeg(const wchar_t *t, int n) {
    int i = 0, st = 0;
    while (i < n) {
        if (t[i] != 27) {
            i++;
            continue;
        }
        logPut(t + st, i - st, LOGCOL);
        if (i + 1 < n && t[i + 1] == L']') { /* OSC: ESC ] … (ESC \\ 또는 BEL) */
            int j = i + 2;
            while (j < n && t[j] != 7 && !(t[j] == 27 && j + 1 < n && t[j + 1] == L'\\')) j++;
            if (j - (i + 2) >= 3 && t[i + 2] == L'8' && t[i + 3] == L';') {
                int k = i + 4;
                while (k < j && t[k] != L';') k++;
                free(LOGURL);
                LOGURL = NULL;
                if (k < j && j - k - 1 > 0) {
                    LOGURL = malloc((j - k) * sizeof(wchar_t));
                    memcpy(LOGURL, t + k + 1, (j - k - 1) * sizeof(wchar_t));
                    LOGURL[j - k - 1] = 0;
                }
            }
            i = j >= n ? n : j + (t[j] == 7 ? 1 : 2);
        } else if (i + 1 < n && t[i + 1] == L'[') { /* CSI: 색만 (38;2;r;g;b · 39) */
            int j = i + 2;
            while (j < n && !(t[j] >= 0x40 && t[j] <= 0x7e)) j++;
            if (j < n && t[j] == L'm') {
                int r, g, b;
                if (swscanf(t + i + 2, L"38;2;%d;%d;%d", &r, &g, &b) == 3) {
                    LOGLC = RGB(r, g, b);
                    LOGLCON = 1;
                } else if (j - i - 2 == 2 && t[i + 2] == L'3' && t[i + 3] == L'9') LOGLCON = 0;
                /* ESC[m · ESC[0m = 모두 되돌림 (ESC[4m 밑줄 등은 무시) */
                else if (j - i - 2 == 0 || (j - i - 2 == 1 && t[i + 2] == L'0')) {
                    LOGLCON = 0;
                    free(LOGURL);
                    LOGURL = NULL;
                }
            }
            i = j >= n ? n : j + 1;
        } else i++;
        st = i;
    }
    logPut(t + st, n - st, LOGCOL);
}

static COLORREF logKind(const wchar_t *t) {
    while (*t == L' ') t++;
    if (*t == L'✖') return CR_RED;
    if (*t == L'⚠') return CR_ORANGE;
    static const wchar_t *SYS[] = {L"▶", L"■", L"✔", L"⧉", L"🔑", L"🤖", L"🪟", L"🌐", L"[selftest]", L"  ", NULL};
    for (int i = 0; SYS[i]; i++)
        if (!wcsncmp(t, SYS[i], wcslen(SYS[i])) && i < 9) return CR_MINT;
    return CR_CODE;
}

static void logAppend(const wchar_t *t) {
    /* --emushot · --memtest: 로그를 파일에도 바로 (CI 가 멈췄을 때 어디까지 갔는지 보려고) */
    if ((EMUSHOT || MEMTEST) && SELFOUT[0]) {
        wchar_t lp[MAX_PATH + 16];
        _snwprintf(lp, MAX_PATH + 16, L"%ls.live.log", SELFOUT);
        lp[MAX_PATH + 15] = 0;
        HANDLE f = CreateFileW(lp, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            int m = WideCharToMultiByte(CP_UTF8, 0, t, -1, NULL, 0, NULL, NULL);
            char *u = malloc(m + 1);
            if (u) {
                WideCharToMultiByte(CP_UTF8, 0, t, -1, u, m, NULL, NULL);
                DWORD wr;
                WriteFile(f, u, (DWORD)strlen(u), &wr, NULL);
                free(u);
            }
            CloseHandle(f);
        }
    }
    /* 글자 자리 (링크 범위와 같은 단위) */
    GETTEXTLENGTHEX gl0 = {GTL_NUMCHARS | GTL_PRECISE, 1200};
    int n = (int)SendMessageW(hLog, EM_GETTEXTLENGTHEX, (WPARAM)&gl0, 0);
    if (n > 200000) {
        SendMessageW(hLog, EM_SETSEL, 0, n / 2); /* 40 만 → 20 만 글자 (memtest: 로그 6000 줄에 개인 메모리 +1.3 MB) */
        SendMessageW(hLog, EM_REPLACESEL, FALSE, (LPARAM)L"");
        int k = 0;
        for (int i = 0; i < NLK; i++) {
            if (LKS[i].a < n / 2) {
                free(LKS[i].url);
                continue;
            }
            LKS[i].a -= n / 2;
            LKS[i].b -= n / 2;
            LKS[k++] = LKS[i];
        }
        NLK = k;
    }
    static wchar_t *carry;
    wchar_t *joined = NULL; /* 나뉘어 온 ESC 줄: 끝까지 온 뒤에 */
    if (carry) {
        size_t a = wcslen(carry), b = wcslen(t);
        joined = malloc((a + b + 1) * sizeof(wchar_t));
        memcpy(joined, carry, a * sizeof(wchar_t));
        memcpy(joined + a, t, (b + 1) * sizeof(wchar_t));
        free(carry);
        carry = NULL;
        t = joined;
    }
    {
        const wchar_t *x = wcsrchr(t, 27);
        if (x) {
            int done = 0;
            if (x[1] == L'[') {
                for (const wchar_t *q = x + 2; *q; q++)
                    if (*q >= 0x40 && *q <= 0x7e) {
                        done = 1;
                        break;
                    }
            } else if (x[1] == L'\\') done = 1;
            else if (x[1] == L']') {
                for (const wchar_t *q = x + 2; *q; q++)
                    if (*q == 7) {
                        done = 1;
                        break;
                    }
            } else if (x[1]) done = 1;
            if (!done) {
                carry = _wcsdup(x);
                ((wchar_t *)x)[0] = 0;
            }
        }
    }
    while (*t) {
        const wchar_t *e = t;
        while (*e && *e != L'\r' && *e != L'\n') e++;
        if (LOGBOL && (e > t || *e)) {
            SYSTEMTIME st;
            GetLocalTime(&st);
            wchar_t ts[16];
            _snwprintf(ts, 16, L"%02d:%02d:%02d  ", st.wHour, st.wMinute, st.wSecond);
            ts[15] = 0;
            logPut(ts, (int)wcslen(ts), CR_TS);
            LOGCOL = logKind(t);
            LOGBOL = 0;
        }
        logSeg(t, (int)(e - t));
        if (*e) {
            int k = (e[0] == L'\r' && e[1] == L'\n') ? 2 : 1;
            logPut(L"\r", 1, LOGCOL);
            LOGBOL = 1;
            e += k;
        }
        t = e;
    }
    free(joined);
    SendMessageW(hLog, WM_VSCROLL, SB_BOTTOM, 0);
}

static void logLine(const wchar_t *fmt, ...) {
    wchar_t b[2048];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(b, 2046, fmt, ap);
    va_end(ap);
    b[2045] = 0;
    wcscat(b, L"\r\n");
    logAppend(b);
}

static const wchar_t *baseName(const wchar_t *p) {
    const wchar_t *s = wcsrchr(p, L'\\');
    return s ? s + 1 : p;
}

static void msgf(UINT icon, const wchar_t *fmt, const wchar_t *arg) {
    wchar_t m[MAX_PATH + 160];
    _snwprintf(m, MAX_PATH + 160, fmt, arg);
    m[MAX_PATH + 159] = 0;
    if (SELFTEST) logLine(L"%ls", m);
    else MessageBoxW(hMain, m, L"JawBreaker Dev.", MB_OK | icon);
}
