/* d18_plugins.c — 플러그인 읽기 · 켜기 · 알림
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 플러그인 (C 로 만든 DLL · %APPDATA%\JDH\plugins\*.dll) =================
 *   켜진 목록 = %APPDATA%\JDH\plugins.txt (한 줄에 DLL 이름) · 설정 창 「중요 설정」 에서 켬 · 다음에 열 때부터 불러옴
 *   격리 없음 (Dev. 와 같은 프로세스 · 권한) · Shift 를 누른 채 열거나 --no-plugins = 불러오지 않음 · 헤더 =
 *     sdk/jdh_plugin.h */
static int NOPLUG; /* SAFE = --safe (jdh safe) — 플러그인 없이 · 빨간 「안전 모드」 · 설정에서 지우기 · 전부 초기화 */

typedef struct {
    wchar_t *menu, *keys;
    UINT vk;
    int mods;
    JdhCmdFn fn;
    void *ud;
} PlCmd;

static PlCmd PLC[64];
static int NPLC;

typedef struct {
    JdhEvFn fn;
    void *ud;
} PlEv;

static PlEv PLE[64];
static int NPLE;

static void plDir(wchar_t *o) {
    wchar_t a[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH);
    o[0] = 0;
    if (!n || n >= MAX_PATH - 40) return;
    _snwprintf(o, MAX_PATH, L"%ls\\JDH\\plugins", a);
    o[MAX_PATH - 1] = 0;
}

static int plTrash(const wchar_t *path) { /* 휴지통으로 (파일 · 폴더) · 1 = 지움 */
    wchar_t from[MAX_PATH + 2];
    ZeroMemory(from, sizeof from);
    wcsncpy(from, path, MAX_PATH - 1); /* 끝에 NUL 두 개 */
    SHFILEOPSTRUCTW op;
    ZeroMemory(&op, sizeof op);
    op.wFunc = FO_DELETE;
    op.pFrom = from;
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    SHFileOperationW(&op);
    return GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES;
}

/* 다시 열 때 지울 플러그인 */
static void plRmPath(wchar_t *o) {
    wchar_t a[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH);
    o[0] = 0;
    if (!n || n >= MAX_PATH - 40) return;
    _snwprintf(o, MAX_PATH, L"%ls\\JDH\\plugins-remove.txt", a);
    o[MAX_PATH - 1] = 0;
}

static int plInList(const char *list, const wchar_t *name) { /* 한 줄 = 이름 하나 */
    if (!list) return 0;
    char nm[200];
    WideCharToMultiByte(CP_UTF8, 0, name, -1, nm, 200, NULL, NULL);
    size_t L = strlen(nm);
    if (!L) return 0;
    for (const char *q = list; (q = strstr(q, nm)); q += L)
        if ((q == list || q[-1] == '\n') && (q[L] == '\r' || q[L] == '\n' || !q[L])) return 1;
    return 0;
}

static void plPendSet(const wchar_t *name, int on) { /* 지울 목록에 넣음 (1) · 뺌 (0) */
    wchar_t rp[MAX_PATH];
    plRmPath(rp);
    if (!rp[0]) return;
    DWORD n = 0;
    char *b = readFileA(rp, &n), *o = calloc(1, (b ? n : 0) + 260);
    size_t L = 0;
    char nm[200];
    WideCharToMultiByte(CP_UTF8, 0, name, -1, nm, 200, NULL, NULL);
    if (!o) {
        free(b);
        return;
    }
    for (char *ln = b, *nx; ln && *ln; ln = nx) {
        nx = strchr(ln, '\n');
        if (nx) *nx++ = 0;
        size_t k = strlen(ln);
        while (k && (ln[k - 1] == '\r' || ln[k - 1] == ' ')) ln[--k] = 0;
        if (k && strcmp(ln, nm)) L += sprintf(o + L, "%s\n", ln);
    }
    if (on) L += sprintf(o + L, "%s\n", nm);
    free(b);
    if (L) writeFileA(rp, o, (DWORD)L);
    else DeleteFileW(rp);
    free(o);
}

static void plListPath(wchar_t *o) {
    wchar_t a[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH);
    o[0] = 0;
    if (!n || n >= MAX_PATH - 40) return;
    _snwprintf(o, MAX_PATH, L"%ls\\JDH\\plugins.txt", a);
    o[MAX_PATH - 1] = 0;
}

/* 위계: 부모 밑에 자식 (깊이 우선) — 불러오는 차례 · 「중요 설정」 목록 차례 · 부모가 없는 자식 = orphan (맨 위 ·
 * 불러오지 않음) */
static void plOrderAt(Plug *out, int *n, char *used, int k, int depth) {
    if (used[k] || depth > 8) return;
    used[k] = 1;
    PLG[k].depth = depth;
    out[(*n)++] = PLG[k];
    for (int i = 0; i < NPLG; i++)
        if (!used[i] && PLG[i].parent[0] && !_wcsicmp(PLG[i].parent, PLG[k].name))
            plOrderAt(out, n, used, i, depth + 1);
}

static void plOrder(void) {
    static Plug out[32];
    char used[32] = {0};
    int n = 0;
    for (int i = 0; i < NPLG; i++) {
        PLG[i].orphan = PLG[i].parent[0] && plFind(PLG[i].parent) < 0;
        PLG[i].depth = 0;
    }
    for (int i = 0; i < NPLG; i++)
        if (!PLG[i].parent[0] || PLG[i].orphan) plOrderAt(out, &n, used, i, 0);
    /* 부모가 돌고 도는 것 */
    for (int i = 0; i < NPLG; i++)
        if (!used[i]) {
            PLG[i].orphan = 1;
            plOrderAt(out, &n, used, i, 0);
        }
    memcpy(PLG, out, sizeof(Plug) * n);
    NPLG = n;
}

static void plScan(void) {
    /* 다시 읽어도 불러온 DLL (mod · stop) 은 그대로 (설정 창이 다시 읽음) */
    static struct {
        wchar_t name[64];
        HMODULE mod;
        void (*stop)(void);
    } keep[32];

    int nk = 0;
    for (int i = 0; i < NPLG && nk < 32; i++)
        if (PLG[i].mod) {
            wcscpy(keep[nk].name, PLG[i].name);
            keep[nk].mod = PLG[i].mod;
            keep[nk].stop = PLG[i].stop;
            nk++;
        }
    NPLG = 0;
    wchar_t d[MAX_PATH], pat[MAX_PATH], lp[MAX_PATH];
    plDir(d);
    if (!d[0]) return;
    char *list = NULL, *rml = NULL;
    DWORD ln = 0;
    plListPath(lp);
    if (lp[0]) list = readFileA(lp, &ln);
    plRmPath(lp);
    if (lp[0]) rml = readFileA(lp, &ln); /* 다시 열 때 지울 것 */
    _snwprintf(pat, MAX_PATH, L"%ls\\*", d);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pat, &f);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (NPLG >= 32 || f.cFileName[0] == L'.' || f.cFileName[0] == L'_') continue;
            Plug *p = &PLG[NPLG];
            ZeroMemory(p, sizeof *p);
            if (f.dwFileAttributes &
                FILE_ATTRIBUTE_DIRECTORY) { /* .jbp 로 설치한 폴더: plugin.json 의 id · name · dll */
                wchar_t jp[MAX_PATH];
                _snwprintf(jp, MAX_PATH, L"%ls\\%ls\\plugin.json", d, f.cFileName);
                jp[MAX_PATH - 1] = 0;
                DWORD jn = 0;
                char *js = readFileA(jp, &jn);
                if (!js) continue;
                /* 리눅스용 (.so) 만 든 것은 건너뜀 */
                JbpInfo in;
                char err[200];
                int bad = jbpInfoParse(js, &in, err, sizeof err);
                free(js);
                if (bad || !in.dll[0]) continue;
                wchar_t dll[256];
                MultiByteToWideChar(CP_UTF8, 0, in.dll, -1, dll, 256);
                for (wchar_t *q = dll; *q; q++)
                    if (*q == L'/') *q = L'\\';
                wcsncpy(p->name, f.cFileName, 63);
                MultiByteToWideChar(CP_UTF8, 0, in.name, -1, p->title, 128);
                p->title[127] = 0;
                MultiByteToWideChar(CP_UTF8, 0, in.parent, -1, p->parent, 64);
                p->parent[63] = 0; /* 위계: 부모 id */
                MultiByteToWideChar(CP_UTF8, 0, in.version, -1, p->ver, 32);
                p->ver[31] = 0;
                p->verBad = jbpVerFit(&in, JDH_VERSION); /* 지원 Dev. 판 (jdhMin · jdhMax · 0.9.5a) */
                if (in.jdhMin[0] || in.jdhMax[0]) {
                    _snwprintf(p->range, 56, L"%hs ~ %hs", in.jdhMin, in.jdhMax);
                    p->range[55] = 0;
                }
                _snwprintf(p->dir, MAX_PATH, L"%ls\\%ls", d, f.cFileName);
                p->dir[MAX_PATH - 1] = 0;
                _snwprintf(p->path, MAX_PATH, L"%ls\\%ls", p->dir, dll);
                p->path[MAX_PATH - 1] = 0;
            } else {
                size_t L = wcslen(f.cFileName);
                if (L < 5 || _wcsicmp(f.cFileName + L - 4, L".dll")) continue;
                wcsncpy(p->name, f.cFileName, 63);
                wcsncpy(p->title, f.cFileName, 127);
                _snwprintf(p->path, MAX_PATH, L"%ls\\%ls", d, f.cFileName);
                p->path[MAX_PATH - 1] = 0;
            }
            p->on = plInList(list, p->name);
            p->pendDel = plInList(rml, p->name);
            if (p->pendDel) p->on = 0;
            NPLG++;
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    free(list);
    free(rml);
    for (int i = 0; i < NPLG; i++)
        for (int j = 0; j < nk; j++)
            if (!_wcsicmp(PLG[i].name, keep[j].name)) {
                PLG[i].mod = keep[j].mod;
                PLG[i].stop = keep[j].stop;
            }
    plOrder();
}

static void plSaveList(void) {
    wchar_t lp[MAX_PATH];
    plListPath(lp);
    if (!lp[0]) return;
    char *b = calloc(1, 32 * 200 + 1);
    size_t L = 0;
    for (int i = 0; i < NPLG; i++)
        if (PLG[i].on) {
            char nm[200];
            WideCharToMultiByte(CP_UTF8, 0, PLG[i].name, -1, nm, 200, NULL, NULL);
            L += sprintf(b + L, "%s\n", nm);
        }
    writeFileA(lp, b, (DWORD)L);
    free(b);
}

static void plFireU(int ev, const wchar_t *arg);

/* + OS 공통 (UTF-8 · 0.10.1) */
static void plFire(int ev, const wchar_t *arg) {
    for (int i = 0; i < NPLE; i++) PLE[i].fn(ev, arg ? arg : L"", PLE[i].ud);
    plFireU(ev, arg ? arg : L"");
}

/* 단축키 글자 → 가상 키 + Ctrl(1) · Shift(2) · Alt(4) */
static int plKeys(const wchar_t *k, UINT *vk, int *mods) {
    *vk = 0;
    *mods = 0;
    if (!k || !*k) return 0;
    wchar_t b[64];
    wcsncpy(b, k, 63);
    b[63] = 0;
    for (wchar_t *t = b, *nx; t && *t; t = nx) {
        nx = wcschr(t, L'+');
        if (nx) *nx++ = 0;
        while (*t == L' ') t++;
        if (!_wcsicmp(t, L"Ctrl")) *mods |= 1;
        else if (!_wcsicmp(t, L"Shift")) *mods |= 2;
        else if (!_wcsicmp(t, L"Alt")) *mods |= 4;
        else if ((t[0] == L'F' || t[0] == L'f') && t[1] >= L'1' && t[1] <= L'9') {
            int n = _wtoi(t + 1);
            if (n >= 1 && n <= 24) *vk = VK_F1 + n - 1;
        } else if (!t[1] && ((t[0] >= L'A' && t[0] <= L'Z') || (t[0] >= L'0' && t[0] <= L'9'))) *vk = t[0];
        else if (!t[1] && t[0] >= L'a' && t[0] <= L'z') *vk = t[0] - 32;
        else return 0;
    }
    return *vk != 0;
}

static int plKeyHook(MSG *m);

static int plKeyMsg(MSG *m) { /* handleMsg 에서: 플러그인 단축키면 1 */
    if (!NPLC || (m->message != WM_KEYDOWN && m->message != WM_SYSKEYDOWN)) return 0;
    int mods = (GetKeyState(VK_CONTROL) < 0 ? 1 : 0) | (GetKeyState(VK_SHIFT) < 0 ? 2 : 0) |
               (GetKeyState(VK_MENU) < 0 ? 4 : 0);
    for (int i = 0; i < NPLC; i++)
        if (PLC[i].vk && PLC[i].vk == (UINT)m->wParam && PLC[i].mods == mods) {
            PLC[i].fn(PLC[i].ud);
            return 1;
        }
    return 0;
}

/* 도구 창: 왼쪽 도구 창 줄의 아이콘 · 누르면 프로젝트 창 자리에 */
static LRESULT CALLBACK PanelProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) {
        RECT r;
        GetClientRect(h, &r);
        HBRUSH b = CreateSolidBrush(TH.panel);
        FillRect((HDC)wp, &r, b);
        DeleteObject(b);
        return 1;
    }
    if (msg == WM_CTLCOLORSTATIC) {
        SetTextColor((HDC)wp, TH.text);
        SetBkColor((HDC)wp, TH.panel);
        static HBRUSH pb;
        if (pb) DeleteObject(pb);
        pb = CreateSolidBrush(TH.panel);
        return (LRESULT)pb;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* JdhHost 의 함수들 */
static void phLog(const wchar_t *t) { logLine(L"%ls", t ? t : L""); }

static void phStatus(const wchar_t *t) { status(L"%ls", t ? t : L""); }

static int phCommand(const wchar_t *menu, const wchar_t *keys, JdhCmdFn fn, void *ud) {
    if (NPLC >= 64 || !menu || !fn) return 0;
    PlCmd *c = &PLC[NPLC];
    c->menu = _wcsdup(menu);
    c->keys = keys && *keys ? _wcsdup(keys) : NULL;
    c->fn = fn;
    c->ud = ud;
    if (keys && *keys && !plKeys(keys, &c->vk, &c->mods))
        logLine(L"⚠ 플러그인 명령 '%ls' 의 단축키 '%ls' 을(를) 읽지 못했습니다", menu, keys);
    return ++NPLC;
}

static wchar_t *phText(void) {
    if (CURD < 0 || DOCS[CURD].kind) return NULL;
    int L;
    return editTextRE(&L);
}

static void phSetText(const wchar_t *t) {
    if (CURD < 0 || DOCS[CURD].ro || DOCS[CURD].kind) return;
    CHARRANGE a = {0, -1};
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&a);
    SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)(t ? t : L""));
}

static void phSel(int *a, int *b) {
    CHARRANGE cr = {0, 0};
    if (CURD >= 0) SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (a) *a = cr.cpMin;
    if (b) *b = cr.cpMax;
}

static void phSelect(int a, int b) {
    if (CURD < 0) return;
    CHARRANGE cr = {a, b};
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(hEdit, EM_SCROLLCARET, 0, 0);
}

static void phReplace(const wchar_t *t) {
    if (CURD < 0 || DOCS[CURD].ro || DOCS[CURD].kind) return;
    SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)(t ? t : L""));
}

static const wchar_t *phFile(void) { return CURD >= 0 && DOCS[CURD].kind != 3 ? DOCS[CURD].path : L""; }

static const wchar_t *phProject(void) { return PROJ; }

static int phOpen(const wchar_t *p) { return p && openFile(p, 0) >= 0; }

static AcItem *PLAC;
static int NPLAC;

static wchar_t *wdup0(const wchar_t *s) { return _wcsdup(s ? s : L""); }

static void phComplete(const wchar_t *lib, const wchar_t *label, const wchar_t *detail, const wchar_t *ins,
                       const wchar_t *doc) {
    if (!label || !*label) return;
    AcItem it;
    it.lib = wdup0(lib && *lib ? lib : L"jawbreaker");
    it.label = wdup0(label);
    it.kind = wdup0(L"func");
    it.detail = wdup0(detail);
    it.ins = wdup0(ins && *ins ? ins : label);
    it.doc = wdup0(doc);
    PLAC = realloc(PLAC, sizeof(AcItem) * (NPLAC + 1));
    PLAC[NPLAC++] = it;
    ACI = realloc(ACI, sizeof(AcItem) * (NACI + 1));
    ACI[NACI++] = it;
}

static void plAcAppend(void) {
    if (!NPLAC) return;
    ACI = realloc(ACI, sizeof(AcItem) * (NACI + NPLAC));
    memcpy(ACI + NACI, PLAC, sizeof(AcItem) * NPLAC);
    NACI += NPLAC;
}

static int PLDOCS;

static void phDoc(const wchar_t *title, const wchar_t *text) {
    if (!title || !*title) return;
    wchar_t d[MAX_PATH], p[MAX_PATH];
    plDir(d);
    if (!d[0]) return;
    _snwprintf(p, MAX_PATH, L"%ls\\_docs", d);
    p[MAX_PATH - 1] = 0;
    CreateDirectoryW(d, NULL);
    CreateDirectoryW(p, NULL);
    wchar_t nm[64];
    int k = 0;
    for (const wchar_t *s = title; *s && k < 60; s++) nm[k++] = wcschr(L"\\/:*?\"<>|", *s) ? L'_' : *s;
    nm[k] = 0;
    _snwprintf(p, MAX_PATH, L"%ls\\_docs\\%ls.jbl", d, nm);
    p[MAX_PATH - 1] = 0;
    DWORD n;
    char *b = wideToUtf8(text ? text : L"", &n);
    writeFileA(p, b, n);
    free(b);
    PLDOCS = 1;
}

static void plDocsAdd(void) { /* findDocs 에서: 플러그인이 넣은 설명서 쪽 */
    wchar_t d[MAX_PATH], pat[MAX_PATH];
    plDir(d);
    if (!d[0] || !NPLOAD) return;
    _snwprintf(pat, MAX_PATH, L"%ls\\_docs\\*.jbl", d);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pat, &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (NDOC < 32) {
            _snwprintf(DOCP[NDOC], MAX_PATH, L"%ls\\_docs\\%ls", d, f.cFileName);
            DOCP[NDOC][MAX_PATH - 1] = 0;
            NDOC++;
        }
    } while (FindNextFileW(h, &f));
    FindClose(h);
}

static HWND phPanel(const wchar_t *title, const wchar_t *icon) {
    if (NPLP >= 8) return NULL;
    static int reg;
    HINSTANCE hi = GetModuleHandleW(NULL);
    if (!reg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof wc);
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = PanelProc;
        wc.hInstance = hi;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = L"JBDevPanel";
        RegisterClassExW(&wc);
        reg = 1;
    }
    PlPanel *p = &PLP[NPLP];
    wcsncpy(p->title, title ? title : L"", 63);
    p->title[63] = 0;
    wcsncpy(p->icon, icon && *icon ? icon : L"◆", 7);
    p->icon[7] = 0;
    p->h = CreateWindowExW(0, L"JBDevPanel", p->title, WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, hMain, NULL, hi, NULL);
    NPLP++;
    return p->h;
}

/* 오른쪽 사이드바 (API II 덧붙임) — 창은 도구 창과 같은 JBDevPanel */
static HWND phSide(const wchar_t *title, const wchar_t *icon) {
    if (NPLS >= 8) return NULL;
    HINSTANCE hi = GetModuleHandleW(NULL);
    {
        WNDCLASSEXW wc;
        if (!GetClassInfoExW(hi, L"JBDevPanel", &wc)) {
            ZeroMemory(&wc, sizeof wc);
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = PanelProc;
            wc.hInstance = hi;
            wc.hCursor = LoadCursor(NULL, IDC_ARROW);
            wc.lpszClassName = L"JBDevPanel";
            RegisterClassExW(&wc);
        }
    }
    PlPanel *p = &PLS[NPLS];
    wcsncpy(p->title, title ? title : L"", 63);
    p->title[63] = 0;
    wcsncpy(p->icon, icon && *icon ? icon : L"\u25E7", 7);
    p->icon[7] = 0;
    p->h = CreateWindowExW(0, L"JBDevPanel", p->title, WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, hMain, NULL, hi, NULL);
    if (SIDEOPEN[0] && !wcscmp(SIDEOPEN, p->title)) SIDEON = NPLS; /* 지난번에 펼쳐 둔 것 */
    NPLS++;
    layout();
    return p->h;
}

static HWND phBelow(const wchar_t *title) { /* 폴더 트리 아래 창 — 창은 도구 창과 같은 JBDevPanel · 처음엔 숨김 */
    if (NPLW >= 4) return NULL;
    HINSTANCE hi = GetModuleHandleW(NULL);
    {
        WNDCLASSEXW wc;
        if (!GetClassInfoExW(hi, L"JBDevPanel", &wc)) {
            ZeroMemory(&wc, sizeof wc);
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = PanelProc;
            wc.hInstance = hi;
            wc.hCursor = LoadCursor(NULL, IDC_ARROW);
            wc.lpszClassName = L"JBDevPanel";
            RegisterClassExW(&wc);
        }
    }
    PlPanel *p = &PLW[NPLW];
    wcsncpy(p->title, title ? title : L"", 63);
    p->title[63] = 0;
    p->icon[0] = 0;
    p->h = CreateWindowExW(0, L"JBDevPanel", p->title, WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, hMain, NULL, hi, NULL);
    NPLW++;
    return p->h;
}

static void phBelowOn(HWND w, int on) {
    for (int k = 0; k < NPLW; k++)
        if (PLW[k].h == w) {
            int was = BELOWON;
            if (on) BELOWON = k;
            else if (BELOWON == k) BELOWON = -1;
            if (was != BELOWON) {
                layout();
                InvalidateRect(hMain, NULL, FALSE);
            }
        }
}

/* 아이콘은 플러그인 탭 (Emulator) 을 볼 때만 — 코드 탭에서는 안 보임 */
static int belowVis(void) { return BELOWON >= 0 && CURD >= 0 && CURD < NDOCS && DOCS[CURD].kind == 3; }

static void belowSync(void) { /* 아이콘이 사라지면 (코드 탭 · 실행 끝) 띄운 창도 닫고 폴더로 */
    if (BELOWSHOW && !belowVis()) {
        BELOWSHOW = 0;
        if (PANON < 0) EXPL = 1;
    }
}

static void phSideOn(HWND side, int on) {
    for (int k = 0; k < NPLS; k++)
        if (PLS[k].h == side) {
            int was = SIDEON;
            if (on) SIDEON = k;
            else if (SIDEON == k) SIDEON = -1;
            if (was != SIDEON) {
                layout();
                viewSync();
                InvalidateRect(hMain, NULL, FALSE);
            }
        }
}

static void phSideMax(HWND side, int on) {
    for (int k = 0; k < NPLS; k++)
        if (PLS[k].h == side) {
            if (on) SIDEON = k;
            SIDEMAX = on == 2 ? 2 : on != 0;
            layout();
            viewSync();
            InvalidateRect(hMain, NULL, TRUE);
        }
}

static int phSideShown(HWND side) {
    for (int k = 0; k < NPLS; k++)
        if (PLS[k].h == side) return SIDEON == k;
    return 0;
}

static void phOn(JdhEvFn fn, void *ud) {
    if (fn && NPLE < 64) {
        PLE[NPLE].fn = fn;
        PLE[NPLE].ud = ud;
        NPLE++;
    }
}

static void phFree(void *p) { free(p); }

static int phOption(const wchar_t *key, const wchar_t *label, int def) { /* 설정 「표시」 탭의 체크 상자 */
    PlOpt *o = poptFind(key ? key : L"", 1);
    if (!o) return def != 0;
    wcsncpy(o->label, label && *label ? label : key, 95);
    o->label[95] = 0;
    o->reg = 1;
    if (o->val < 0) o->val = def != 0;
    return o->val;
}

/* 언어: 플러그인의 글 = plugins\<id>\lang\<언어>.json ({"KEY": "글"} · UTF-8) — 언어마다 한 번 읽어 둠 · 지금 언어 →
 * en → ko → key */
typedef struct {
    wchar_t id[64];
    int lang, n;
    wchar_t **k, **v;
} PlTr;

static PlTr *PTRS;
static int NPTRS;

static wchar_t *jsStr(const char **pp) { /* "…" 하나 (\" \\ \/ \n \t \r \b \f \uXXXX) → 새 UTF-16 */
    const char *p = *pp;
    if (*p != '"') return NULL;
    p++;
    char *u = malloc(strlen(p) + 1), *o = u;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            p++;
            char c = *p++;
            if (c == 'n') *o++ = '\n';
            else if (c == 't') *o++ = '\t';
            else if (c == 'r') *o++ = '\r';
            else if (c == 'b') *o++ = '\b';
            else if (c == 'f') *o++ = '\f';
            else if (c == 'u') {
                unsigned cp = 0;
                for (int i = 0; i < 4 && *p; i++, p++)
                    cp = cp * 16 +
                         (unsigned)(isdigit((unsigned char)*p) ? *p - '0' : (tolower((unsigned char)*p) - 'a' + 10));
                if (cp >= 0xD800 && cp < 0xDC00 && p[0] == '\\' && p[1] == 'u') {
                    unsigned lo = 0;
                    p += 2;
                    for (int i = 0; i < 4 && *p; i++, p++)
                        lo = lo * 16 + (unsigned)(isdigit((unsigned char)*p) ? *p - '0'
                                                                             : (tolower((unsigned char)*p) - 'a' + 10));
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                if (cp < 0x80) *o++ = (char)cp;
                else if (cp < 0x800) {
                    *o++ = (char)(0xC0 | cp >> 6);
                    *o++ = (char)(0x80 | (cp & 63));
                } else if (cp < 0x10000) {
                    *o++ = (char)(0xE0 | cp >> 12);
                    *o++ = (char)(0x80 | (cp >> 6 & 63));
                    *o++ = (char)(0x80 | (cp & 63));
                } else {
                    *o++ = (char)(0xF0 | cp >> 18);
                    *o++ = (char)(0x80 | (cp >> 12 & 63));
                    *o++ = (char)(0x80 | (cp >> 6 & 63));
                    *o++ = (char)(0x80 | (cp & 63));
                }
            } else *o++ = c;
        } else *o++ = *p++;
    }
    *o = 0;
    if (*p == '"') p++;
    *pp = p;
    int m = MultiByteToWideChar(CP_UTF8, 0, u, -1, NULL, 0);
    wchar_t *w = malloc(sizeof(wchar_t) * (m > 0 ? m : 1));
    w[0] = 0;
    if (m > 0) MultiByteToWideChar(CP_UTF8, 0, u, -1, w, m);
    free(u);
    return w;
}

static PlTr *plTrGet(const wchar_t *id, int lang) {
    for (int i = 0; i < NPTRS; i++)
        if (PTRS[i].lang == lang && !wcscmp(PTRS[i].id, id)) return &PTRS[i];
    PTRS = realloc(PTRS, sizeof(PlTr) * (NPTRS + 1));
    PlTr *t = &PTRS[NPTRS++];
    memset(t, 0, sizeof *t);
    wcsncpy(t->id, id, 63);
    t->lang = lang;
    wchar_t d[MAX_PATH], p[MAX_PATH];
    plDir(d);
    if (!d[0]) return t;
    _snwprintf(p, MAX_PATH, L"%ls\\%ls\\lang\\%ls.json", d, id, LANGCODE[lang]);
    p[MAX_PATH - 1] = 0;
    DWORD n;
    char *b = readFileA(p, &n);
    if (!b) return t;
    const char *q = b;
    if ((unsigned char)q[0] == 0xEF && (unsigned char)q[1] == 0xBB && (unsigned char)q[2] == 0xBF) q += 3;
    while (*q && *q != '{') q++;
    if (*q) q++;
    for (;;) {
        while (*q && (isspace((unsigned char)*q) || *q == ',')) q++;
        if (*q != '"') break;
        wchar_t *k = jsStr(&q);
        while (*q && isspace((unsigned char)*q)) q++;
        if (*q != ':') {
            free(k);
            break;
        }
        q++;
        while (*q && isspace((unsigned char)*q)) q++;
        wchar_t *v = jsStr(&q);
        if (!v) {
            free(k);
            break;
        } /* 글이 아닌 값 (숫자 · 객체) 은 쓰지 않음 — 거기서 멈춤 */
        t->k = realloc(t->k, sizeof(wchar_t *) * (t->n + 1));
        t->v = realloc(t->v, sizeof(wchar_t *) * (t->n + 1));
        t->k[t->n] = k;
        t->v[t->n] = v;
        t->n++;
    }
    free(b);
    return t;
}

static const wchar_t *phLang(void) { return LANGCODE[LANG]; }

static int phSetting(const wchar_t *label, JdhCmdFn fn, void *ud) { /* 설정 「기능」 탭의 플러그인 설정 단추 */
    if (!fn || !label || NPLSET >= 16) return 0;
    PlSet *p = &PLSET[NPLSET++];
    wcsncpy(p->label, label, 63);
    p->label[63] = 0;
    p->fn = fn;
    p->ud = ud;
    return NPLSET;
}

static const wchar_t *phTr(const wchar_t *id, const wchar_t *key) {
    if (!id || !key || !*id || wcschr(id, L'\\') || wcschr(id, L'/') || wcsstr(id, L"..")) return key ? key : L"";
    int order[3] = {LANG, 1, 0};
    for (int o = 0; o < 3; o++) {
        PlTr *t = plTrGet(id, order[o]);
        for (int i = 0; i < t->n; i++)
            if (!wcscmp(t->k[i], key)) return t->v[i];
    }
    return key;
}

static int phOptGet(const wchar_t *key) {
    PlOpt *o = poptFind(key ? key : L"", 0);
    return o && o->val > 0;
}

static JdhColor phColor(int w) {
    switch (w) {
        case JDH_C_BG: return TH.bg;
        case JDH_C_PANEL: return TH.panel;
        case JDH_C_TEXT: return TH.text;
        case JDH_C_DIM: return TH.dim;
        case JDH_C_ACCENT: return TH.accent;
        case JDH_C_PANEL2: return TH.panel2;
        case JDH_C_DEEP: return TH.deep;
        case JDH_C_ACCENT2: return TH.accent2;
        case JDH_C_KEYWORD: return SY.pink;
        case JDH_C_TYPE: return SY.mint;
        case JDH_C_STRING: return SY.yellow;
        case JDH_C_NUMBER: return SY.violet;
        case JDH_C_COMMENT: return SY.com;
        case JDH_C_CODE: return SY.code;
        case JDH_C_ERROR: return SY.red;
        default: return TH.line;
    }
}
