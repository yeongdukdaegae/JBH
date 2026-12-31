/* d20_plugin_view.c — 플러그인 API: 글자 · 칸 (cv*) 그리기
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= OS 공통 칸 (API II 에 덧붙임 · u* · cv*) — 리눅스 Dev. (src/linux/jbdev_plug.c) 와 같은 뜻
 *   글 = UTF-8 · 위치 = UTF-8 바이트 · 색 = JdhColor · 창 = 번호 (Dev. 의 JBDevPanel · JBDevPlView 를 서브클래싱해
 *     그리기 · 입력을 플러그인 함수로) */
static wchar_t *u8w(const char *s) { /* UTF-8 → wchar_t (새 글 · NULL = "") */
    if (!s) s = "";
    int m = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = malloc((size_t)(m > 0 ? m : 1) * sizeof(wchar_t));
    if (m > 0) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, m);
    else w[0] = 0;
    return w;
}

static char *w8u(const wchar_t *w) {
    DWORD n;
    return wideToUtf8(w ? w : L"", &n);
} /* wchar_t → UTF-8 (줄 끝 \n · 새 글) */

static int u16len8(const wchar_t *w, int i) {
    wchar_t c = w[i];
    if (c == L'\r' || c < 0x80) return 1;
    if (c < 0x800) return 2;
    if (c >= 0xD800 && c < 0xDC00) return 4;
    if (c >= 0xDC00 && c < 0xE000) return 0;
    return 3;
}

static int w16ToByte(const wchar_t *w, int idx) {
    int b = 0;
    for (int i = 0; i < idx && w[i]; i++) b += u16len8(w, i);
    return b;
}

static int byteToW16(const wchar_t *w, int b) {
    int i = 0, acc = 0;
    while (w[i] && acc < b) {
        acc += u16len8(w, i);
        i++;
        if (w[i] >= 0xDC00 && w[i] < 0xE000) i++;
    }
    return i;
}

#define U8W_(s, body) \
    do { \
        wchar_t *w_ = u8w(s); \
        body; \
        free(w_); \
    } while (0)

static void uLogW(const char *t) { U8W_(t, phLog(w_)); }

static void uStatusW(const char *t) { U8W_(t, phStatus(w_)); }

/* 메뉴 글 · 단축키는 Dev. 가 복사함 */
static int uCommandW(const char *m, const char *k, JdhCmdFn fn, void *ud) {
    wchar_t *a = u8w(m), *b = k && *k ? u8w(k) : NULL;
    int r = phCommand(a, b, fn, ud);
    free(a);
    free(b);
    return r;
}

static int uButtonW(const char *icon, const char *tip, JdhCmdFn fn, void *ud) {
    wchar_t *a = u8w(icon), *b = u8w(tip);
    int r = phButton(a, b, fn, ud);
    free(a);
    free(b);
    return r;
}

static char *uTextW(void) {
    wchar_t *w = phText();
    if (!w) return NULL;
    char *u = w8u(w);
    free(w);
    return u;
}

static void uSetTextW(const char *t) { U8W_(t, phSetText(w_)); }

static void uSelW(int *a, int *b) {
    int x = 0, y = 0;
    phSel(&x, &y);
    wchar_t *w = phText();
    if (!w) {
        if (a) *a = 0;
        if (b) *b = 0;
        return;
    }
    if (a) *a = w16ToByte(w, x);
    if (b) *b = w16ToByte(w, y);
    free(w);
}

static void uSelectW(int a, int b) {
    wchar_t *w = phText();
    if (!w) return;
    phSelect(byteToW16(w, a < 0 ? 0 : a), byteToW16(w, b < 0 ? 0 : b));
    free(w);
}

static void uReplaceW(const char *t) { U8W_(t, phReplace(w_)); }

static char U8FILE[MAX_PATH * 3], U8PROJ[MAX_PATH * 3];

static const char *uFileW(void) {
    WideCharToMultiByte(CP_UTF8, 0, phFile(), -1, U8FILE, (int)sizeof U8FILE, NULL, NULL);
    return U8FILE;
}

static const char *uProjectW(void) {
    WideCharToMultiByte(CP_UTF8, 0, phProject(), -1, U8PROJ, (int)sizeof U8PROJ, NULL, NULL);
    return U8PROJ;
}

static int uOpenW(const char *p) {
    wchar_t *w = u8w(p);
    int r = phOpen(w);
    free(w);
    return r;
}

static void uCompleteW(const char *lib, const char *label, const char *detail, const char *ins, const char *doc) {
    wchar_t *a = u8w(lib), *b = u8w(label), *c = u8w(detail), *d = u8w(ins), *e = u8w(doc);
    phComplete(a, b, c, d, e);
    free(a);
    free(b);
    free(c);
    free(d);
    free(e);
}

static void uDocW(const char *title, const char *text) {
    wchar_t *a = u8w(title), *b = u8w(text);
    phDoc(a, b);
    free(a);
    free(b);
}

typedef struct {
    JdhEvFnU fn;
    void *ud;
} PlEvU;

static PlEvU PLEU[64];
static int NPLEU;

static void uOnW(JdhEvFnU fn, void *ud) {
    if (fn && NPLEU < 64) {
        PLEU[NPLEU].fn = fn;
        PLEU[NPLEU].ud = ud;
        NPLEU++;
    }
}

static void plFireU(int ev, const wchar_t *arg) {
    if (!NPLEU) return;
    char *u = w8u(arg);
    for (int i = 0; i < NPLEU; i++) PLEU[i].fn(ev, u, PLEU[i].ud);
    free(u);
}

static const char *uLangW(void) {
    static char b[16];
    WideCharToMultiByte(CP_UTF8, 0, phLang(), -1, b, (int)sizeof b, NULL, NULL);
    return b;
}

typedef struct {
    const wchar_t *w;
    char *u;
} TrU8;

static TrU8 *TRU8;
static int NTRU8;

/* Dev. 의 글 (wchar_t · 닫힐 때까지 유효) → UTF-8 (한 번 바꾼 것은 둠) */
static const char *uTrW(const char *id, const char *key) {
    if (!key) return "";
    if (!id) return key;
    wchar_t *a = u8w(id), *b = u8w(key);
    const wchar_t *r = phTr(a, b);
    free(a);
    free(b);
    if (!r) return key;
    for (int i = 0; i < NTRU8; i++)
        if (TRU8[i].w == r) return TRU8[i].u;
    TrU8 *n = realloc(TRU8, sizeof(TrU8) * (NTRU8 + 1));
    if (!n) return key;
    TRU8 = n;
    TRU8[NTRU8].w = r;
    TRU8[NTRU8].u = w8u(r);
    return TRU8[NTRU8++].u;
}

static int uOptionW(const char *k, const char *l, int def) {
    wchar_t *a = u8w(k), *b = l ? u8w(l) : NULL;
    int r = phOption(a, b, def);
    free(a);
    free(b);
    return r;
}

static int uOptGetW(const char *k) {
    wchar_t *a = u8w(k);
    int r = phOptGet(a);
    free(a);
    return r;
}

static int uSettingW(const char *l, JdhCmdFn fn, void *ud) {
    wchar_t *a = u8w(l);
    int r = phSetting(a, fn, ud);
    free(a);
    return r;
}

static void uRunEnvW(const char *n, const char *v) {
    wchar_t *a = u8w(n), *b = v ? u8w(v) : NULL;
    phRunEnv(a, b);
    free(a);
    free(b);
}

static int uThemeW(const char *name, int light, const JdhColor ui[9], const JdhColor syn[10]) {
    if (!name || !ui || !syn) return 0;
    JdhTheme t;
    ZeroMemory(&t, sizeof t);
    wchar_t *n = u8w(name);
    t.name = n;
    t.light = light;
    memcpy(t.ui, ui, sizeof t.ui);
    memcpy(t.syn, syn, sizeof t.syn);
    int r = phTheme(&t);
    free(n);
    return r;
}

static void *uPluginW(const char *id) {
    wchar_t *a = u8w(id);
    HMODULE m = phPlugin(a);
    free(a);
    return (void *)m;
}

static void *uSymW(void *mod, const char *name) {
    return mod && name ? (void *)GetProcAddress((HMODULE)mod, name) : NULL;
}

/* 어디서나 그리기 (cv*) */
struct JdhCanvas {
    HDC dc;
};

/* kind 0 도구 창 · 1 사이드바 · 2 탭 */
typedef struct {
    HWND h, nat;
    WNDPROC old;
    int kind, track;
    wchar_t hi;
    JdhDrawFn draw;
    JdhInputFn input;
    void *ud;
} CvW; /* nat = cvNative 창 */

static CvW CVW[32];
static int NCVW;

static int cvFind(HWND h) {
    for (int i = 0; i < NCVW; i++)
        if (CVW[i].h == h) return i;
    return -1;
}

typedef struct {
    int font, px;
    HFONT h;
} CvF;

static CvF CVF[32];
static int NCVF; /* cvFont: (글꼴 · px) → HFONT */

static HFONT cvFont(int f) {
    if (f >= 0x100 && f - 0x100 < NCVF) return CVF[f - 0x100].h;
    return f == JDH_F_BOLD ? hFontBold : f == JDH_F_CODE ? hFontLog : hFontUI;
}

static int cvFontW(int font, int px) {
    if (font >= 0x100) font = JDH_F_UI;
    if (px < 4) px = 4;
    if (px > 200) px = 200;
    for (int k = 0; k < NCVF; k++)
        if (CVF[k].font == font && CVF[k].px == px) return 0x100 + k;
    int k = NCVF < 32 ? NCVF++ : 31;
    if (CVF[k].h) DeleteObject(CVF[k].h);
    LOGFONTW lf;
    ZeroMemory(&lf, sizeof lf);
    GetObjectW(cvFont(font), sizeof lf, &lf);
    lf.lfHeight = -px;
    lf.lfWidth = 0;
    CVF[k].font = font;
    CVF[k].px = px;
    CVF[k].h = CreateFontIndirectW(&lf);
    return 0x100 + k;
}

static HDC cvMeasureDC(void) {
    static HDC m;
    if (!m) m = CreateCompatibleDC(NULL);
    return m;
}

static int cvMods(void) {
    return (GetKeyState(VK_SHIFT) < 0 ? JDH_MOD_SHIFT : 0) | (GetKeyState(VK_CONTROL) < 0 ? JDH_MOD_CTRL : 0) |
           (GetKeyState(VK_MENU) < 0 ? JDH_MOD_ALT : 0);
}

static int cvSendW(int i, JdhInput *in) {
    CvW *c = &CVW[i];
    if (!c->input) return 0;
    RECT r;
    GetClientRect(c->h, &r);
    in->w = r.right;
    in->h = r.bottom;
    return c->input(in, c->ud);
}

static LRESULT CALLBACK CvProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    int i = cvFind(h);
    if (i < 0) return DefWindowProcW(h, msg, wp, lp);
    CvW *c = &CVW[i];
    JdhInput in;
    ZeroMemory(&in, sizeof in);
    in.mods = cvMods();
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT r;
            GetClientRect(h, &r);
            if (r.right > 0 && r.bottom > 0) { /* 두 겹 그리기 (깜박임 없음) */
                HDC m = CreateCompatibleDC(dc);
                HBITMAP bm = CreateCompatibleBitmap(dc, r.right, r.bottom);
                HGDIOBJ ob = SelectObject(m, bm);
                HBRUSH b = CreateSolidBrush(c->kind == 2 ? TH.bg : TH.panel);
                FillRect(m, &r, b);
                DeleteObject(b);
                SetBkMode(m, TRANSPARENT);
                struct JdhCanvas cv = {m};
                HGDIOBJ of = SelectObject(m, hFontUI);
                c->draw(&cv, r.right, r.bottom, c->ud);
                SelectObject(m, of);
                BitBlt(dc, 0, 0, r.right, r.bottom, m, 0, 0, SRCCOPY);
                SelectObject(m, ob);
                DeleteObject(bm);
                DeleteDC(m);
            }
            EndPaint(h, &ps);
            return 0;
        }
        case WM_SIZE:
            in.kind = JDH_IN_SIZE;
            cvSendW(i, &in);
            InvalidateRect(h, NULL, FALSE);
            break;
        case WM_LBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_MBUTTONUP:
        case WM_RBUTTONUP: {
            int down = msg == WM_LBUTTONDOWN || msg == WM_MBUTTONDOWN || msg == WM_RBUTTONDOWN;
            if (down) {
                SetFocus(h);
                SetCapture(h);
            } else ReleaseCapture();
            in.kind = down ? JDH_IN_DOWN : JDH_IN_UP;
            in.button = msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP   ? 1
                        : msg == WM_MBUTTONDOWN || msg == WM_MBUTTONUP ? 2
                                                                       : 3;
            in.x = (short)LOWORD(lp);
            in.y = (short)HIWORD(lp);
            if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (!c->track) {
                TRACKMOUSEEVENT t;
                t.cbSize = sizeof t;
                t.dwFlags = TME_LEAVE;
                t.hwndTrack = h;
                t.dwHoverTime = 0;
                TrackMouseEvent(&t);
                c->track = 1;
            }
            in.kind = JDH_IN_MOVE;
            in.x = (short)LOWORD(lp);
            in.y = (short)HIWORD(lp);
            if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE);
            return 0;
        case WM_MOUSELEAVE:
            c->track = 0;
            in.kind = JDH_IN_LEAVE;
            if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE);
            return 0;
        case WM_MOUSEWHEEL: {
            POINT p;
            p.x = (short)LOWORD(lp);
            p.y = (short)HIWORD(lp);
            ScreenToClient(h, &p);
            in.kind = JDH_IN_WHEEL;
            in.x = p.x;
            in.y = p.y;
            in.wheel = GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
            if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        case WM_GETDLGCODE: return DLGC_WANTALLKEYS | DLGC_WANTCHARS;
        case WM_DROPFILES: { /* 파일을 끌어 놓음 → JDH_IN_DROP (첫 파일) */
            HDROP d = (HDROP)wp;
            wchar_t p[MAX_PATH * 2];
            POINT pt = {0, 0};
            if (DragQueryFileW(d, 0, p, MAX_PATH * 2)) {
                DragQueryPoint(d, &pt);
                char *u = w8u(p);
                in.kind = JDH_IN_DROP;
                in.x = pt.x;
                in.y = pt.y;
                in.text = u;
                if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE);
                free(u);
            }
            DragFinish(d);
            return 0;
        }
        case WM_KEYDOWN: {
            static const struct {
                UINT vk;
                unsigned k;
            } KM[] = {{VK_RETURN, JDH_K_ENTER},  {VK_ESCAPE, JDH_K_ESC}, {VK_BACK, JDH_K_BACK},
                      {VK_DELETE, JDH_K_DELETE}, {VK_TAB, JDH_K_TAB},    {VK_LEFT, JDH_K_LEFT},
                      {VK_RIGHT, JDH_K_RIGHT},   {VK_UP, JDH_K_UP},      {VK_DOWN, JDH_K_DOWN},
                      {VK_HOME, JDH_K_HOME},     {VK_END, JDH_K_END},    {VK_PRIOR, JDH_K_PGUP},
                      {VK_NEXT, JDH_K_PGDN}};

            unsigned k = 0;
            for (size_t j = 0; j < sizeof KM / sizeof *KM; j++)
                if (KM[j].vk == wp) k = KM[j].k;
            if (!k && wp >= VK_F1 && wp <= VK_F12 && wp != VK_F5 && wp != VK_F7 && wp != VK_F8)
                k = JDH_K_F1 + (unsigned)(wp - VK_F1);
            if (!k || GetKeyState(VK_CONTROL) < 0) break;
            in.kind = JDH_IN_KEY;
            in.key = k;
            if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        case WM_CHAR: {
            wchar_t ch = (wchar_t)wp;
            if (ch < 0x20 || GetKeyState(VK_CONTROL) < 0) return 0;
            if (ch >= 0xD800 && ch < 0xDC00) {
                c->hi = ch;
                return 0;
            } /* 이모지 등: 두 칸 (surrogate) 을 모아 한 글자로 */
            wchar_t t[3] = {0};
            int n = 0;
            if (ch >= 0xDC00 && ch < 0xE000) {
                if (!c->hi) return 0;
                t[n++] = c->hi;
            }
            c->hi = 0;
            t[n++] = ch;
            char u[8] = {0};
            WideCharToMultiByte(CP_UTF8, 0, t, n, u, 7, NULL, NULL);
            in.kind = JDH_IN_CHAR;
            in.text = u;
            if (cvSendW(i, &in)) InvalidateRect(h, NULL, FALSE);
            return 0;
        }
    }
    return CallWindowProcW(c->old, h, msg, wp, lp);
}

static int cvMake(HWND h, int kind, JdhDrawFn d, JdhInputFn in, void *ud) {
    if (!h || !d || NCVW >= 32) return 0;
    CvW *c = &CVW[NCVW];
    ZeroMemory(c, sizeof *c);
    c->h = h;
    c->kind = kind;
    c->draw = d;
    c->input = in;
    c->ud = ud;
    c->old = (WNDPROC)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)CvProc);
    DragAcceptFiles(h, TRUE);
    return ++NCVW;
}

static int cvPanelW(const char *t, const char *i, JdhDrawFn d, JdhInputFn in, void *ud) {
    wchar_t *a = u8w(t), *b = u8w(i && *i ? i : "\xE2\x97\x86");
    int r = cvMake(phPanel(a, b), 0, d, in, ud);
    free(a);
    free(b);
    return r;
}

static int cvSideW(const char *t, const char *i, JdhDrawFn d, JdhInputFn in, void *ud) {
    wchar_t *a = u8w(t), *b = u8w(i && *i ? i : "\xE2\x97\xA7");
    int r = cvMake(phSide(a, b), 1, d, in, ud);
    free(a);
    free(b);
    return r;
}

static int cvTabW(const char *t, JdhDrawFn d, JdhInputFn in, void *ud) {
    wchar_t *a = u8w(t);
    int r = cvMake(phTabView(a), 2, d, in, ud);
    free(a);
    return r;
}

static void cvShowW(int id, int show) {
    if (id < 1 || id > NCVW) return;
    CvW *c = &CVW[id - 1];
    if (c->kind == 2) {
        phTabOpen(c->h, show);
        return;
    }
    if (c->kind == 1) {
        phSideOn(c->h, show);
        return;
    }
    for (int k = 0; k < NPLP; k++)
        if (PLP[k].h == c->h) {
            if (show) {
                PANON = k;
                EXPL = 0;
                BELOWSHOW = 0;
            } else if (PANON == k) {
                PANON = -1;
                EXPL = 1;
            }
            layout();
            InvalidateRect(hMain, NULL, FALSE);
        }
}

static void cvMaxW(int id, int on) {
    if (id >= 1 && id <= NCVW && CVW[id - 1].kind == 1) phSideMax(CVW[id - 1].h, on);
}

static int cvShownW(int id) {
    if (id < 1 || id > NCVW) return 0;
    CvW *c = &CVW[id - 1];
    if (c->kind == 1) return phSideShown(c->h);
    if (c->kind == 2) {
        int v = CURD >= 0 ? plViewFor(CURD) : -1;
        return v >= 0 && PLV[v].h == c->h;
    }
    for (int k = 0; k < NPLP; k++)
        if (PLP[k].h == c->h) return PANON == k && !EXPL;
    return 0;
}

static LRESULT CALLBACK CvNatProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_ERASEBKGND) {
        RECT r;
        GetClientRect(h, &r);
        FillRect((HDC)wp, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
        return 1;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static uintptr_t cvNativeW(int id, int x, int y, int w, int h) { /* 그 cv 창 안의 자식 창 (게임 창을 끼울 곳) */
    if (id < 1 || id > NCVW) return 0;
    CvW *c = &CVW[id - 1];
    if (!c->nat) {
        static int reg;
        HINSTANCE hi = GetModuleHandleW(NULL);
        if (!reg) {
            WNDCLASSEXW wc;
            ZeroMemory(&wc, sizeof wc);
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = CvNatProc;
            wc.hInstance = hi;
            wc.hCursor = LoadCursor(NULL, IDC_ARROW);
            wc.lpszClassName = L"JBDevCvNative";
            RegisterClassExW(&wc);
            reg = 1;
        }
        c->nat = CreateWindowExW(0, L"JBDevCvNative", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 10, 10,
                                 c->h, NULL, hi, NULL);
        if (!c->nat) return 0;
    }
    if (w > 0 && h > 0) {
        MoveWindow(c->nat, x, y, w, h, TRUE);
        ShowWindow(c->nat, SW_SHOWNA);
    } else ShowWindow(c->nat, SW_HIDE);
    return (uintptr_t)c->nat;
}

static void cvRedrawW(int id) {
    if (id >= 1 && id <= NCVW) InvalidateRect(CVW[id - 1].h, NULL, FALSE);
}

static void cvFillW(JdhCanvas *cv, int x, int y, int w, int h, JdhColor col) {
    if (!cv || w <= 0 || h <= 0) return;
    RECT r = {x, y, x + w, y + h};
    SetDCBrushColor(cv->dc, (COLORREF)col);
    FillRect(cv->dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}

static void cvFrameW(JdhCanvas *cv, int x, int y, int w, int h, JdhColor col) {
    if (!cv || w <= 0 || h <= 0) return;
    RECT r = {x, y, x + w, y + h};
    SetDCBrushColor(cv->dc, (COLORREF)col);
    FrameRect(cv->dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}

static void cvLineW(JdhCanvas *cv, int x0, int y0, int x1, int y1, JdhColor col) {
    if (!cv) return;
    HGDIOBJ op = SelectObject(cv->dc, GetStockObject(DC_PEN));
    SetDCPenColor(cv->dc, (COLORREF)col);
    MoveToEx(cv->dc, x0, y0, NULL);
    LineTo(cv->dc, x1, y1);
    SetPixel(cv->dc, x1, y1, (COLORREF)col);
    SelectObject(cv->dc, op);
}

static int cvLineHW(JdhCanvas *cv, int f) {
    HDC dc = cv ? cv->dc : cvMeasureDC();
    HGDIOBJ of = SelectObject(dc, cvFont(f));
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, of);
    return tm.tmHeight + SC(6);
}

static int cvTextW_(JdhCanvas *cv, const char *s, int f) {
    if (!s) return 0;
    HDC dc = cv ? cv->dc : cvMeasureDC();
    wchar_t *w = u8w(s);
    HGDIOBJ of = SelectObject(dc, cvFont(f));
    SIZE z = {0, 0};
    GetTextExtentPoint32W(dc, w, (int)wcslen(w), &z);
    SelectObject(dc, of);
    free(w);
    return z.cx;
}

static int cvTextDraw(JdhCanvas *cv, int x, int y, const char *s, JdhColor col, int f) {
    if (!cv || !s) return x;
    wchar_t *w = u8w(s);
    int n = (int)wcslen(w), lh = cvLineHW(cv, f);
    HGDIOBJ of = SelectObject(cv->dc, cvFont(f));
    TEXTMETRICW tm;
    GetTextMetricsW(cv->dc, &tm);
    SetTextColor(cv->dc, (COLORREF)col);
    SetBkMode(cv->dc, TRANSPARENT);
    TextOutW(cv->dc, x, y + (lh - tm.tmHeight) / 2, w, n);
    SIZE z = {0, 0};
    GetTextExtentPoint32W(cv->dc, w, n, &z);
    SelectObject(cv->dc, of);
    free(w);
    return x + z.cx;
}

/* 그리기 더 · 타이머 · 메뉴 · 입력 · 클립보드 (OS 공통) */
static HBRUSH cvBr(HDC dc, JdhColor c) {
    if (c == JDH_NOCOLOR) return (HBRUSH)GetStockObject(NULL_BRUSH);
    SetDCBrushColor(dc, (COLORREF)c);
    return (HBRUSH)GetStockObject(DC_BRUSH);
}

static HPEN cvPn(HDC dc, JdhColor c) {
    if (c == JDH_NOCOLOR) return (HPEN)GetStockObject(NULL_PEN);
    SetDCPenColor(dc, (COLORREF)c);
    return (HPEN)GetStockObject(DC_PEN);
}

static void cvPolyW(JdhCanvas *cv, const int *xy, int n, JdhColor fill, JdhColor edge) {
    if (!cv || !xy || n < 2) return;
    POINT pt[256];
    if (n > 256) n = 256;
    for (int i = 0; i < n; i++) {
        pt[i].x = xy[2 * i];
        pt[i].y = xy[2 * i + 1];
    }
    HGDIOBJ ob = SelectObject(cv->dc, cvBr(cv->dc, fill)), op = SelectObject(cv->dc, cvPn(cv->dc, edge));
    if (n == 2) {
        MoveToEx(cv->dc, pt[0].x, pt[0].y, NULL);
        LineTo(cv->dc, pt[1].x, pt[1].y);
    } else Polygon(cv->dc, pt, n);
    SelectObject(cv->dc, ob);
    SelectObject(cv->dc, op);
}

static void cvRoundW(JdhCanvas *cv, int x, int y, int w, int h, int r, JdhColor fill, JdhColor edge) {
    if (!cv) return;
    HGDIOBJ ob = SelectObject(cv->dc, cvBr(cv->dc, fill)),
            op = SelectObject(cv->dc, cvPn(cv->dc, edge == JDH_NOCOLOR ? fill : edge));
    RoundRect(cv->dc, x, y, x + w, y + h, r * 2, r * 2);
    SelectObject(cv->dc, ob);
    SelectObject(cv->dc, op);
}

static void cvEllipseW(JdhCanvas *cv, int x, int y, int w, int h, JdhColor fill, JdhColor edge) {
    if (!cv) return;
    HGDIOBJ ob = SelectObject(cv->dc, cvBr(cv->dc, fill)),
            op = SelectObject(cv->dc, cvPn(cv->dc, edge == JDH_NOCOLOR ? fill : edge));
    Ellipse(cv->dc, x, y, x + w, y + h);
    SelectObject(cv->dc, ob);
    SelectObject(cv->dc, op);
}

static void cvAlphaW(JdhCanvas *cv, int x, int y, int w, int h, JdhColor col, int a) {
    if (!cv || w <= 0 || h <= 0 || a <= 0) return;
    if (a >= 255) {
        cvFillW(cv, x, y, w, h, col);
        return;
    }
    static HDC m;
    static HBITMAP bm;
    if (!m) {
        m = CreateCompatibleDC(NULL);
        bm = CreateCompatibleBitmap(cv->dc, 1, 1);
        SelectObject(m, bm);
    }
    SetPixel(m, 0, 0, (COLORREF)col);
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)a, 0};
    GdiAlphaBlend(cv->dc, x, y, w, h, m, 0, 0, 1, 1, bf);
}

static void cvLineTW(JdhCanvas *cv, int x0, int y0, int x1, int y1, int wd, JdhColor col) {
    if (!cv) return;
    HPEN p = CreatePen(PS_SOLID, wd < 1 ? 1 : wd, (COLORREF)col);
    HGDIOBJ op = SelectObject(cv->dc, p);
    MoveToEx(cv->dc, x0, y0, NULL);
    LineTo(cv->dc, x1, y1);
    SelectObject(cv->dc, op);
    DeleteObject(p);
}

static void cvClipW(JdhCanvas *cv, int x, int y, int w, int h) {
    if (!cv) return;
    SelectClipRgn(cv->dc, NULL);
    if (w >= 0) IntersectClipRect(cv->dc, x, y, x + w, y + h);
}

static void cvImageW(JdhCanvas *cv, int x, int y, int w, int h, const uint32_t *px, int pw, int ph) {
    if (!cv || !px || pw <= 0 || ph <= 0) return;
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = pw;
    bi.bmiHeader.biHeight = -ph;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(cv->dc, COLORONCOLOR);
    StretchDIBits(cv->dc, x, y, w, h, 0, 0, pw, ph, px, &bi, DIB_RGB_COLORS, SRCCOPY);
}

static int cvScaleW(void) { return SC(100); }

typedef struct {
    UINT_PTR id;
    JdhCmdFn fn;
    void *ud;
} CvTm;

static CvTm CVTM[32];
static int NCVTM;

static void CALLBACK cvTimerProc(HWND h, UINT m, UINT_PTR id, DWORD t) {
    (void)h;
    (void)m;
    (void)t;
    for (int i = 0; i < NCVTM; i++)
        if (CVTM[i].id == id && CVTM[i].fn) {
            CVTM[i].fn(CVTM[i].ud);
            return;
        }
}

static int uTimerW(int ms, JdhCmdFn fn, void *ud) {
    if (!fn) return 0;
    int k = -1;
    for (int i = 0; i < NCVTM; i++)
        if (!CVTM[i].fn) k = i;
    if (k < 0) {
        if (NCVTM >= 32) return 0;
        k = NCVTM++;
    }
    CVTM[k].fn = fn;
    CVTM[k].ud = ud;
    CVTM[k].id = SetTimer(NULL, 0, (UINT)(ms < 10 ? 10 : ms), cvTimerProc);
    if (!CVTM[k].id) {
        CVTM[k].fn = NULL;
        return 0;
    }
    return k + 1;
}

static void uTimerStopW(int id) {
    if (id < 1 || id > NCVTM || !CVTM[id - 1].fn) return;
    KillTimer(NULL, CVTM[id - 1].id);
    CVTM[id - 1].fn = NULL;
}

static int UMSEL = -1; /* uMenu 가 열릴 때 미리 선택할 줄 (구분선 포함 위치) — WM_ENTERIDLE 에서 MN_SELECTITEM */
/* 하위 메뉴마다 체크된 줄 · 열린 하위 메뉴 (WM_INITMENUPOPUP) */
static HMENU UMSUBM[16];
static int UMSUBP[16], NUMSUB;
static HMENU UMPEND;

static void uMenuW(const char *items, JdhPickFn fn, void *ud) {
    /* 플러그인 메뉴도 Dev. 메뉴와 같은 어두운 그림 (menuNew · 테마 색) · 줄 앞 「✓ 」 = 체크 표시 · 「● 」「■ 」「▶
     *   」 = 아이콘 칸
     * 줄 앞의 탭 = 바로 위 줄의 하위 메뉴 (열린 메뉴 옆에 붙어 펼쳐짐 · 탭 수 = 깊이 ≤ 3) · 하위 메뉴를 가진 줄은
     *   고를 수 없고 번호도 안 셈 (번호 = 고를 수 있는 줄 순서) */
    if (!items || !fn) return;
    HMENU m = menuNew();
    int k = 0;
    wchar_t *all = u8w(items);
    UMSEL = -1;
    NUMSUB = 0;
    UMPEND = NULL;
    wchar_t *L[200];
    int nl = 0;
    for (wchar_t *ln = all, *nx; ln && nl < 200; ln = nx) {
        nx = wcschr(ln, L'\n');
        if (nx) *nx++ = 0;
        L[nl++] = ln;
    }
    HMENU stk[4] = {m, NULL, NULL, NULL};
    int posn[4] = {0, 0, 0, 0};
    for (int li = 0; li < nl; li++) {
        wchar_t *ln = L[li];
        int d = 0;
        while (*ln == L'\t' && d < 3) {
            ln++;
            d++;
        }
        while (d > 0 && !stk[d]) d--;
        int dn = 0;
        if (li + 1 < nl) {
            wchar_t *q = L[li + 1];
            while (*q == L'\t' && dn < 3) {
                q++;
                dn++;
            }
        }
        HMENU cur = stk[d];
        int pos = posn[d]++;
        for (int z = d + 1; z < 4; z++) stk[z] = NULL;
        if (!wcscmp(ln, L"-")) {
            menuSep(cur);
            continue;
        }
        int chk = 0;
        wchar_t ic[4] = {0};
        if (!wcsncmp(ln, L"✓ ", 2)) {
            chk = 1;
            ln += 2;
            if (d == 0) {
                if (UMSEL < 0) UMSEL = pos;
            } else {
                int f = 0;
                for (int z = 0; z < NUMSUB; z++)
                    if (UMSUBM[z] == cur) f = 1;
                if (!f && NUMSUB < 16) {
                    UMSUBM[NUMSUB] = cur;
                    UMSUBP[NUMSUB++] = pos;
                }
            }
        } else if ((ln[0] == L'●' || ln[0] == L'■' || ln[0] == L'▶') && ln[1] == L' ') {
            ic[0] = ln[0];
            ln += 2;
        }
        while (*ln == L' ') ln++;
        if (dn > d && d < 3 && NMIT < 96) { /* 하위 메뉴를 가진 줄 */
            HMENU sm = CreatePopupMenu();
            MENUINFO mi;
            ZeroMemory(&mi, sizeof mi);
            mi.cbSize = sizeof mi;
            mi.fMask = MIM_BACKGROUND;
            mi.hbrBack = brPanel;
            SetMenuInfo(sm, &mi);
            MItem *it = &MIT[NMIT++];
            ZeroMemory(it, sizeof *it);
            wcsncpy(it->icon, ic, 7);
            wcsncpy(it->text, ln, 159);
            it->sub = 1;
            AppendMenuW(cur, MF_OWNERDRAW | MF_POPUP, (UINT_PTR)sm, (LPCWSTR)it);
            stk[d + 1] = sm;
            posn[d + 1] = 0;
            continue;
        }
        ++k;
        if (NMIT < 96) menuAdd(cur, k, ic, ln, NULL, chk);
        else AppendMenuW(cur, MF_STRING, (UINT_PTR)k, ln);
    }
    free(all);
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(hMain);
    int r = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, hMain, NULL);
    UMSEL = -1;
    NUMSUB = 0;
    UMPEND = NULL;
    DestroyMenu(m);
    fn(r > 0 ? r - 1 : -1, ud);
}

static void uAskW(const char *title, const char *init, JdhAskFn fn, void *ud) {
    if (!fn) return;
    wchar_t *t = u8w(title), *i = u8w(init);
    static wchar_t out[MAX_PATH * 4];
    int ok = inputBox(t, i, out);
    free(t);
    free(i);
    if (ok) {
        char *u = w8u(out);
        fn(u, ud);
        free(u);
    } else fn(NULL, ud);
}

static char *uClipGetW(void) {
    if (!OpenClipboard(hMain)) return NULL;
    char *u = NULL;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t *w = (const wchar_t *)GlobalLock(h);
        if (w) {
            u = w8u(w);
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return u;
}

/* 누른 cv 창 (포커스) 에 Ctrl · Alt + 글자 · 숫자 → 플러그인 · JDH_EAT 면 Dev. 는 처리하지 않음 */
static int cvKeyFirst(MSG *m) {
    if (m->message != WM_KEYDOWN && m->message != WM_SYSKEYDOWN) return 0;
    int i = cvFind(m->hwnd);
    if (i < 0) return 0;
    if (GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_MENU) >= 0) return 0;
    /* + Enter (Ctrl+Enter = 커밋 등) */
    WPARAM k = m->wParam;
    if (!((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9') || k == VK_RETURN)) return 0;
    JdhInput in;
    ZeroMemory(&in, sizeof in);
    in.kind = JDH_IN_KEY;
    in.key = k == VK_RETURN ? JDH_K_ENTER : (unsigned)k;
    in.mods = cvMods();
    int r = cvSendW(i, &in);
    if (r & 1) InvalidateRect(CVW[i].h, NULL, FALSE);
    return (r & JDH_EAT) != 0;
}

static void uPickFileW(int save, const char *title, const char *pat, JdhAskFn fn, void *ud) {
    if (!fn) return;
    wchar_t file[MAX_PATH * 2] = L"", filt[600] = L"", *t = u8w(title), *p = u8w(pat && *pat ? pat : "*.*");
    {
        size_t L = 0;
        int n = swprintf(filt, 300, L"%ls", p);
        (void)n;
        L = wcslen(filt) + 1;
        wcsncpy(filt + L, p, 299);
        L += wcslen(p) + 1;
        filt[L] = 0;
    } /* "이름\0무늬\0\0" — 이름 = 무늬 */
    OPENFILENAMEW o;
    ZeroMemory(&o, sizeof o);
    o.lStructSize = sizeof o;
    o.hwndOwner = hMain;
    o.lpstrFilter = filt;
    o.lpstrFile = file;
    o.nMaxFile = MAX_PATH * 2;
    o.lpstrTitle = t;
    o.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    int ok = save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o);
    free(t);
    free(p);
    if (ok) {
        char *u = w8u(file);
        fn(u, ud);
        free(u);
    } else fn(NULL, ud);
}

static void uClipSetW(const char *t) {
    if (!t || !OpenClipboard(hMain)) return;
    wchar_t *w = u8w(t);
    size_t n = (wcslen(w) + 1) * sizeof(wchar_t);
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, n);
    if (g) {
        memcpy(GlobalLock(g), w, n);
        GlobalUnlock(g);
        EmptyClipboard();
        if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
    }
    CloseClipboard();
    free(w);
}
