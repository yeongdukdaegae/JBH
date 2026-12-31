/* d23_shots.c — 창 그림 찍기 (시험)
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 창 그림을 BMP 로 (시험용) */
static void saveShotOf(HWND hw, const wchar_t *path) {
    RECT r;
    GetWindowRect(hw, &r);
    int w = r.right - r.left, h = r.bottom - r.top;
    HDC sc = GetDC(NULL), mdc = CreateCompatibleDC(sc);
    HBITMAP bm = CreateCompatibleBitmap(sc, w, h);
    HGDIOBJ old = SelectObject(mdc, bm);
    if (!PrintWindow(hw, mdc, 2)) BitBlt(mdc, 0, 0, w, h, sc, r.left, r.top, SRCCOPY);
    BITMAPINFOHEADER bi;
    ZeroMemory(&bi, sizeof bi);
    bi.biSize = sizeof bi;
    bi.biWidth = w;
    bi.biHeight = h;
    bi.biPlanes = 1;
    bi.biBitCount = 24;
    bi.biCompression = BI_RGB;
    DWORD row = ((w * 3 + 3) & ~3), sz = row * h;
    char *px = malloc(sz);
    GetDIBits(mdc, bm, 0, h, px, (BITMAPINFO *)&bi, DIB_RGB_COLORS);
    BITMAPFILEHEADER fh;
    ZeroMemory(&fh, sizeof fh);
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof fh + sizeof bi;
    fh.bfSize = fh.bfOffBits + sz;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD wr;
        WriteFile(f, &fh, sizeof fh, &wr, NULL);
        WriteFile(f, &bi, sizeof bi, &wr, NULL);
        WriteFile(f, px, sz, &wr, NULL);
        CloseHandle(f);
    }
    free(px);
    SelectObject(mdc, old);
    DeleteObject(bm);
    DeleteDC(mdc);
    ReleaseDC(NULL, sc);
}

static void saveShot(const wchar_t *path) { saveShotOf(hMain, path); }

/* CI: 플러그인 단추의 팝업 메뉴 (uMenu = TrackPopupMenu) 까지 — 화면에서 바로 (창 + 오른쪽 · 아래 여유) · 메뉴 안의
 * 타이머에서 찍고 EndMenu */
/* MSNEXT > 0: 찍은 뒤 키로 n 번째 줄을 골라 하위 메뉴를 열고 한 번 더 찍음 (-recsub) */
static wchar_t MENUSHOT[MAX_PATH + 16];
static int MSNEXT;

static void CALLBACK menuShotTimer(HWND hw, UINT m, UINT_PTR id, DWORD t) {
    (void)hw;
    (void)m;
    (void)t;
    KillTimer(NULL, id);
    RECT r;
    GetWindowRect(hMain, &r);
    r.right += 120;
    r.bottom += 40;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    if (r.right > sw) r.right = sw;
    if (r.bottom > sh) r.bottom = sh;
    if (r.left < 0) r.left = 0;
    if (r.top < 0) r.top = 0;
    int w = r.right - r.left, h = r.bottom - r.top;
    HDC sc = GetDC(NULL), mdc = CreateCompatibleDC(sc);
    HBITMAP bm = CreateCompatibleBitmap(sc, w, h);
    HGDIOBJ old = SelectObject(mdc, bm);
    BitBlt(mdc, 0, 0, w, h, sc, r.left, r.top, SRCCOPY);
    BITMAPINFOHEADER bi;
    ZeroMemory(&bi, sizeof bi);
    bi.biSize = sizeof bi;
    bi.biWidth = w;
    bi.biHeight = h;
    bi.biPlanes = 1;
    bi.biBitCount = 24;
    bi.biCompression = BI_RGB;
    DWORD row = ((w * 3 + 3) & ~3), sz = row * h;
    char *px = malloc(sz);
    GetDIBits(mdc, bm, 0, h, px, (BITMAPINFO *)&bi, DIB_RGB_COLORS);
    BITMAPFILEHEADER fh;
    ZeroMemory(&fh, sizeof fh);
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof fh + sizeof bi;
    fh.bfSize = fh.bfOffBits + sz;
    HANDLE f = CreateFileW(MENUSHOT, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD wr;
        WriteFile(f, &fh, sizeof fh, &wr, NULL);
        WriteFile(f, &bi, sizeof bi, &wr, NULL);
        WriteFile(f, px, sz, &wr, NULL);
        CloseHandle(f);
    }
    free(px);
    SelectObject(mdc, old);
    DeleteObject(bm);
    DeleteDC(mdc);
    ReleaseDC(NULL, sc);
    if (MSNEXT > 0) { /* 아래 화살표 n 번 + → (SendInput) → 옆에 붙은 하위 메뉴가 펼쳐짐 → 0.9 초 뒤 찍음 */
        int n = MSNEXT;
        MSNEXT = 0;
        INPUT in[40];
        int k = 0;
        ZeroMemory(in, sizeof in);
        for (int i = 0; i < n && k < 36; i++) {
            in[k].type = INPUT_KEYBOARD;
            in[k++].ki.wVk = VK_DOWN;
            in[k].type = INPUT_KEYBOARD;
            in[k].ki.wVk = VK_DOWN;
            in[k++].ki.dwFlags = KEYEVENTF_KEYUP;
        }
        /* → = 옆에 붙은 하위 메뉴 펼침 */
        in[k].type = INPUT_KEYBOARD;
        in[k++].ki.wVk = VK_RIGHT;
        in[k].type = INPUT_KEYBOARD;
        in[k].ki.wVk = VK_RIGHT;
        in[k++].ki.dwFlags = KEYEVENTF_KEYUP;
        size_t L = wcslen(MENUSHOT);
        if (L > 12 && !wcscmp(MENUSHOT + L - 12, L"-recmenu.bmp")) wcscpy(MENUSHOT + L - 12, L"-recsub.bmp");
        SetTimer(NULL, 0, 900, menuShotTimer);
        SendInput((UINT)k, in, sizeof(INPUT));
        return;
    }
    EndMenu();
}

/* 시험용: 창을 띄워 그림만 남기고 닫음 (설정 · APK) */
static void shotDialog(HWND d, const wchar_t *suffix) {
    ShowWindow(d, SW_SHOWNOACTIVATE);
    UpdateWindow(d);
    MSG m;
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < 600) {
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        Sleep(20);
    }
    wchar_t p[MAX_PATH + 16];
    _snwprintf(p, MAX_PATH + 16, L"%ls-%ls.bmp", SELFOUT, suffix);
    p[MAX_PATH + 15] = 0;
    saveShotOf(d, p);
    DestroyWindow(d);
}

/* 시험용: n ms 동안 메시지를 메인 루프와 같게 처리 */
static void handleMsg(MSG *m);

static void stPump(int ms) {
    MSG mm;
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < (DWORD)ms) {
        while (PeekMessageW(&mm, NULL, 0, 0, PM_REMOVE)) handleMsg(&mm);
        Sleep(10);
    }
}

/* 화면에서 바로 떠 옴 (자동완성 목록 같은 따로 뜬 창까지 같이) */
static void saveScreenOf(HWND hw, const wchar_t *path) {
    RECT r;
    GetWindowRect(hw, &r);
    int w = r.right - r.left, h = r.bottom - r.top;
    HDC sc = GetDC(NULL), mdc = CreateCompatibleDC(sc);
    HBITMAP bm = CreateCompatibleBitmap(sc, w, h);
    HGDIOBJ old = SelectObject(mdc, bm);
    BitBlt(mdc, 0, 0, w, h, sc, r.left, r.top, SRCCOPY);
    BITMAPINFOHEADER bi;
    ZeroMemory(&bi, sizeof bi);
    bi.biSize = sizeof bi;
    bi.biWidth = w;
    bi.biHeight = h;
    bi.biPlanes = 1;
    bi.biBitCount = 24;
    bi.biCompression = BI_RGB;
    DWORD row = ((w * 3 + 3) & ~3), sz = row * h;
    char *px = malloc(sz);
    GetDIBits(mdc, bm, 0, h, px, (BITMAPINFO *)&bi, DIB_RGB_COLORS);
    BITMAPFILEHEADER fh;
    ZeroMemory(&fh, sizeof fh);
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof fh + sizeof bi;
    fh.bfSize = fh.bfOffBits + sz;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD wr;
        WriteFile(f, &fh, sizeof fh, &wr, NULL);
        WriteFile(f, &bi, sizeof bi, &wr, NULL);
        WriteFile(f, px, sz, &wr, NULL);
        CloseHandle(f);
    }
    free(px);
    SelectObject(mdc, old);
    DeleteObject(bm);
    DeleteDC(mdc);
    ReleaseDC(NULL, sc);
}

/* --emushot (CI): Emulator 플러그인 — 미리보기를 찍을 때까지 → 그림 · ▶ → 게임 창이 탭에 끼워질 때까지 → 그림 ·
 * Alt+Space (일시 정지) → 그림 · ■ */
static int logHas(const wchar_t *s) {
    int n = GetWindowTextLengthW(hLog);
    wchar_t *b = malloc((n + 1) * sizeof(wchar_t));
    GetWindowTextW(hLog, b, n + 1);
    int r = wcsstr(b, s) != NULL;
    free(b);
    return r;
}

static void emuShotSave(const wchar_t *nm) {
    wchar_t p[MAX_PATH + 24];
    SetForegroundWindow(hMain);
    stPump(300);
    /* 화면에서 (다른 프로세스의 게임 창까지) */
    _snwprintf(p, MAX_PATH + 24, L"%ls-%ls.bmp", SELFOUT, nm);
    p[MAX_PATH + 23] = 0;
    saveScreenOf(hMain, p);
    _snwprintf(p, MAX_PATH + 24, L"%ls-%ls-pw.bmp", SELFOUT, nm);
    p[MAX_PATH + 23] = 0;
    saveShot(p);
}

static BOOL CALLBACK emuFindCls(HWND h, LPARAM lp) {
    wchar_t c[32];
    GetClassNameW(h, c, 32);
    if (!wcscmp(c, ((const wchar_t **)lp)[0]) && IsWindowVisible(h)) {
        ((HWND *)lp)[1] = h;
        return FALSE;
    }
    return TRUE;
}

/* Emulator = OS 공통 칸 (cv 그림) — 단추가 Win32 창이 아니라 플러그인의 emulator_ui 로 누름 */
static int emuUi(const char *cmd, char *rep, int cap) {
    typedef int (*EUi)(const char *, char *, int);
    HMODULE em = phPlugin(L"emulator");
    EUi f = em ? (EUi)(void *)GetProcAddress(em, "emulator_ui") : NULL;
    return f ? f(cmd, rep, cap) : 0;
}

static int emuClick(const wchar_t *text) { /* 플러그인 탭의 단추를 글로 찾아 누름 */
    char u[200], c[220];
    WideCharToMultiByte(CP_UTF8, 0, text, -1, u, sizeof u, NULL, NULL);
    u[sizeof u - 1] = 0;
    snprintf(c, sizeof c, "click %s", u);
    return emuUi(c, NULL, 0);
}

static void emuShot(void) {
    logLine(L"[emushot] plugins loaded=%d", NPLOAD);
    ShowWindow(hMain, SW_SHOWNORMAL);
    SetForegroundWindow(hMain);
    /* 미리보기는 Emulator 탭을 처음 볼 때 찍음 → 먼저 탭을 띄움 */
    for (int i = 0; i < NDOCS; i++)
        if (DOCS[i].kind == 3) {
            if (i != CURD) {
                docStash();
                docShow(i);
            }
            break;
        }
    DWORD t0 = GetTickCount();
    while (!logHas(L"[Emulator] 미리보기") && GetTickCount() - t0 < 300000) stPump(500);
    logLine(L"[emushot] preview=%d (%lu ms)", logHas(L"[Emulator] 미리보기를 찍었습니다"), GetTickCount() - t0);
    stPump(1200);
    emuShotSave(L"preview");
    cmdRun();
    t0 = GetTickCount();
    while (!logHas(L"[Emulator] 게임 화면") && GetTickCount() - t0 < 240000) {
        stPump(500);
        if (!childProc && GetTickCount() - t0 > 5000) break;
    }
    logLine(L"[emushot] run screen=%d running=%d (%lu ms)", logHas(L"[Emulator] 게임 화면"), childProc != NULL,
            GetTickCount() - t0);
    stPump(2500);
    emuShotSave(L"run");
    /* 층 목록 · 장면 보기: 멈춤 → 오브젝트 창 (오브젝트 / 캔버스 층) → 장면 1 (멈춘 장면) → 다시 지금 장면 */
    if (GetEnvironmentVariableW(L"JDH_EMULAY", NULL, 0)) {
        {
            MSG m;
            ZeroMemory(&m, sizeof m);
            m.hwnd = hMain;
            m.message = WM_SYSKEYDOWN;
            m.wParam = VK_SPACE;
            m.lParam = 0x20000001;
            handleMsg(&m);
        }
        stPump(1500);
        int sh = emuUi("objects", NULL, 0);
        stPump(1500);
        emuShotSave(L"layers");
        int s1 = emuUi("scene 1", NULL, 0);
        stPump(1500);
        emuShotSave(L"scene");
        int s0 = emuUi("scene 0", NULL, 0);
        stPump(1200);
        emuShotSave(L"scene0");
        logLine(L"[emushot] layers pane=%d scene1=%d scene0=%d", sh, s1, s0);
        goto emuEnd;
    }
    /* 오브젝트 도구 창 (왼쪽 도구 창 줄 — cvPanel) */
    {
        int sh = emuUi("objects", NULL, 0);
        stPump(1200);
        emuShotSave(L"objects");
        logLine(L"[emushot] objpane shown=%d", sh);
    }
    /* Emulator 전체화면 · 게임 화면만 모니터 가득 (머리 단추도 숨김) */
    {
        RECT w0;
        GetWindowRect(hMain, &w0);
        int fb = emuClick(L"전체화면");
        stPump(1500);
        int hid = HIDEP[JDH_PANE_PROJECT] && HIDEP[JDH_PANE_LOG] && HIDEP[JDH_PANE_TABS], mx = 0;
        {
            RECT wr;
            GetWindowRect(hMain, &wr);
            MONITORINFO mi;
            mi.cbSize = sizeof mi;
            GetMonitorInfoW(MonitorFromWindow(hMain, MONITOR_DEFAULTTONEAREST), &mi);
            mx = wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top && wr.right >= mi.rcMonitor.right &&
                 wr.bottom >= mi.rcMonitor.bottom;
        }
        emuShotSave(L"full");
        int fe = emuUi("full", NULL, 0) == 0;
        stPump(800);
        RECT w1;
        GetWindowRect(hMain, &w1);
        logLine(L"[emushot] full btn=%d hidden=%d max=%d end=%d back=%d", fb, hid, mx, fe,
                !HIDEP[JDH_PANE_PROJECT] && !HIDEP[JDH_PANE_LOG] && w1.right - w1.left == w0.right - w0.left);
    }
    /* Alt+Space (Dev. 쪽 포커스 · 플러그인 키 훅) */
    {
        MSG m;
        ZeroMemory(&m, sizeof m);
        m.hwnd = hMain;
        m.message = WM_SYSKEYDOWN;
        m.wParam = VK_SPACE;
        m.lParam = 0x20000001;
        handleMsg(&m);
    }
    stPump(1500);
    emuShotSave(L"pause");
    /* 지점 저장 (멈춘 채 · 시각이 일시 정지 때와 같아야) → 계속 → 1.5초 뒤 지점 저장 (시각이 늘어야) — CI 가 로그의
     * 시각을 비교 */
    logLine(L"[emushot] savept1=%d", emuClick(L"지점 저장"));
    stPump(800);
    {
        MSG m;
        ZeroMemory(&m, sizeof m);
        m.hwnd = hMain;
        m.message = WM_SYSKEYDOWN;
        m.wParam = VK_SPACE;
        m.lParam = 0x20000001;
        handleMsg(&m);
    }
    stPump(1500);
    logLine(L"[emushot] savept2=%d", emuClick(L"지점 저장"));
    stPump(800);
    /* 실행 중에 지점 1 불러오기 (메뉴 항목과 같은 명령) → 앞 실행을 멈추고 다시 실행 → 지점에 도착한 뒤에도 계속 돎 */
    {
        int lb = emuUi("loadpt 1", NULL, 0); /* 지점 불러오기 메뉴의 「지점 1」 과 같음 */
        t0 = GetTickCount();
        while (!logHas(L"지점에 도착했습니다") && GetTickCount() - t0 < 60000) stPump(300);
        int arr = logHas(L"지점에 도착했습니다");
        stPump(1500);
        logLine(L"[emushot] loadpt btn=%d arrive=%d running=%d fail=%d (%lu ms)", lb, arr, childProc != NULL,
                logHas(L"[Emulator] 실행을 시작하지 못했습니다"), GetTickCount() - t0);
        emuShotSave(L"loadpt");
    }
    /* 편집: 「편집」 → 게임 창의 민트 상자 (0, 40) 를 누름 → 오른쪽 칸에 고른 것 · 손잡이 → 그림 · 「편집 끝」 */
    {
        int eb = emuClick(L"편집");
        stPump(1200);
        void *g[2] = {(void *)L"SDL_app", NULL};
        EnumChildWindows(hMain, emuFindCls, (LPARAM)g);
        if (g[1]) {
            RECT r;
            GetClientRect((HWND)g[1], &r);
            int mn = r.right < r.bottom ? r.right : r.bottom, x = r.right / 2, y = r.bottom / 2 - 40 * mn / 360;
            PostMessageW((HWND)g[1], WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
            stPump(100);
            PostMessageW((HWND)g[1], WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
            stPump(100);
            PostMessageW((HWND)g[1], WM_LBUTTONUP, 0, MAKELPARAM(x, y));
        }
        stPump(1200);
        char sl[700] = "";
        emuUi("sel", sl, sizeof sl);
        logLine(L"[emushot] edit btn=%d game=%d sel=%d", eb, g[1] != NULL, strstr(sl, "mint") != NULL);
        emuShotSave(L"edit");
        logLine(L"[emushot] editoff=%d", emuClick(L"편집 끝"));
        stPump(500);
    }
    /* 게임 화면 우클릭 = 오버레이 — 진짜 마우스 (SendInput) · 먼저 편집기에 포커스 (게임 창을 활성화하는 첫 클릭이
     * 버려지던 것) → 민트 상자 우클릭 → 빈 곳 우클릭 = 닫기 */
    {
        typedef int (*ECtl)(const char *, char *, int);
        HMODULE em = phPlugin(L"emulator");
        ECtl ec = em ? (ECtl)(void *)GetProcAddress(em, "emulator_ctl") : NULL;
        void *g[2] = {(void *)L"SDL_app", NULL};
        EnumChildWindows(hMain, emuFindCls, (LPARAM)g);
        char st[256] = "-", st2[256] = "-";
        if (g[1] && ec) {
            RECT r;
            GetClientRect((HWND)g[1], &r);
            int mn = r.right < r.bottom ? r.right : r.bottom;
            POINT a = {r.right / 2, r.bottom / 2 - 40 * mn / 360}, b = {6, 6};
            ClientToScreen((HWND)g[1], &a);
            ClientToScreen((HWND)g[1], &b);
            for (int k = 0; k < 2; k++) {
                SetForegroundWindow(hMain);
                SetFocus(hEdit);
                stPump(300);
                SetCursorPos(k ? b.x : a.x, k ? b.y : a.y);
                stPump(150);
                INPUT in[2];
                memset(in, 0, sizeof in);
                in[0].type = in[1].type = INPUT_MOUSE;
                in[0].mi.dwFlags = MOUSEEVENTF_RIGHTDOWN;
                in[1].mi.dwFlags = MOUSEEVENTF_RIGHTUP;
                SendInput(1, &in[0], sizeof(INPUT));
                stPump(80);
                SendInput(1, &in[1], sizeof(INPUT));
                stPump(1200);
                if (!k) {
                    ec("state", st, sizeof st);
                    emuShotSave(L"ovl");
                } else ec("state", st2, sizeof st2);
            }
            for (char *q = st; *q; q++)
                if (*q == '\t') *q = ' ';
            for (char *q = st2; *q; q++)
                if (*q == '\t') *q = ' ';
        }
        logLine(L"[emushot] rclick game=%d state=%hs close=%hs", g[1] != NULL, st, st2);
    }
    { /* JDH_EMUSEL=id: 전체화면 + 편집 + 피벗 도구로 그 오브젝트 (묶음이면 부분 관절 점) 를 고른 그림 */
        wchar_t sel[64];
        DWORD sl = GetEnvironmentVariableW(L"JDH_EMUSEL", sel, 64);
        typedef int (*ECtl)(const char *, char *, int);
        HMODULE em = phPlugin(L"emulator");
        ECtl ec = em ? (ECtl)(void *)GetProcAddress(em, "emulator_ctl") : NULL;
        if (sl && sl < 64 && ec) {
            char u[64], c[96], r[512];
            WideCharToMultiByte(CP_UTF8, 0, sel, -1, u, 64, NULL, NULL);
            u[63] = 0;
            int eb = emuClick(L"편집");
            stPump(1200);
            int t = ec("tool pivot", r, sizeof r);
            snprintf(c, sizeof c, "sel %s", u);
            int sc = ec(c, r, sizeof r) && !strncmp(r, "ok", 2);
            stPump(1500);
            emuShotSave(L"rig-ed"); /* 에디터 전체 (코드 · 에뮬 탭 · 오른쪽 칸) */
            int fb = emuClick(L"전체화면");
            stPump(1500);
            ec(c, r, sizeof r);
            stPump(800);
            emuShotSave(L"rig");
            logLine(L"[emushot] rig full=%d edit=%d tool=%d sel=%d", fb, eb, t, sc);
            emuClick(L"편집 끝");
            stPump(500);
            { /* 「카메라 벗어나기」 → 왼쪽 끌기로 돌리고 휠로 멀리 → 게임 카메라 = 카메라 아이콘 → 「카메라 맞추기」 */
                int cf = emuClick(L"카메라 벗어나기");
                stPump(800);
                int m1 = ec("mouse down 300 300", r, sizeof r);
                for (int k = 1; k <= 6; k++) {
                    snprintf(c, sizeof c, "mouse move %d 300", 300 + k * 30);
                    ec(c, r, sizeof r);
                    stPump(30);
                }
                ec("mouse up 480 300", r, sizeof r);
                ec("mouse wheel -6", r, sizeof r);
                stPump(1200);
                char st[256] = "";
                ec("state", st, sizeof st);
                emuShotSave(L"camfree");
                int cb = emuClick(L"카메라 맞추기");
                stPump(800);
                char st2[256] = "";
                ec("state", st2, sizeof st2);
                logLine(L"[emushot] camfree btn=%d mouse=%d fit=%d state=%hs back=%hs", cf, m1, cb, st, st2);
            }
            emuClick(L"화면 복귀");
            stPump(800);
        }
    }
emuEnd:
    cmdStop();
    stPump(1500);
    wchar_t p[MAX_PATH + 8];
    int Lg = GetWindowTextLengthW(hLog);
    wchar_t *w = malloc((Lg + 1) * sizeof(wchar_t));
    GetWindowTextW(hLog, w, Lg + 1);
    DWORD m;
    char *b = wideToUtf8(w, &m);
    _snwprintf(p, MAX_PATH + 8, L"%ls.log", SELFOUT);
    p[MAX_PATH + 7] = 0;
    writeFileA(p, b, m);
    free(w);
    free(b);
    for (int i = 0; i < NDOCS; i++) DOCS[i].dirty = 0;
    DestroyWindow(hMain);
}
