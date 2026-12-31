/* src/pbgui.inc — PortBreaker.exe 창 (콘솔 창 대신 JawBreaker Dev. 와 같은 어두운 창)
 *   jdh.c 의 PB_STANDALONE (Windows) 에서만 포함 · 명령은 jdh port 와 같은 함수 (cmdPortCheck · cmdPortOpen …) 를 뒤
 *     스레드에서 돌리고,
 *   그 함수들이 찍는 글 (stdout · stderr) 을 파이프로 받아 아래 기록 칸에 붙임
 *   인자를 주면 (PortBreaker 25565 open …) 예전처럼 명령줄 — 부른 콘솔에 붙어서 글을 찍음 */
#include <commctrl.h>
#include <io.h>
#include <fcntl.h>

enum {
    PG_PORT = 100,
    PG_TCP,
    PG_UDP,
    PG_CHECK,
    PG_OPEN,
    PG_FOREVER,
    PG_CLOSE,
    PG_LIST,
    PG_FW,
    PG_ROUTER,
    PG_LOG,
    PG_CLEAR,
    PG_N
};

#define WM_PG_TEXT (WM_APP + 1)
#define WM_PG_DONE (WM_APP + 2)
static HWND pgWnd, pgPort, pgLog, pgBtn[PG_N];
static HFONT pgFont, pgBold, pgBrand, pgMono;
static HBRUSH pgBrBg, pgBrPanel, pgBrEdit;
static int pgUdp, pgBusy, pgHolding, pgDpi = 96, pgQuit;
static HANDLE pgPipeR;
static const COLORREF PG_BG = RGB(14, 14, 16), PG_PANEL = RGB(22, 23, 26), PG_LINE = RGB(36, 37, 41),
                      PG_TEXT = RGB(214, 216, 221), PG_DIM = RGB(118, 122, 130), PG_BTN = RGB(48, 50, 55),
                      PG_BTNH = RGB(62, 64, 70), PG_ACC = RGB(21, 59, 157), PG_ACCH = RGB(29, 74, 190),
                      PG_OK = RGB(77, 226, 180), PG_RED = RGB(255, 107, 107);

static int pgS(int v) { return MulDiv(v, pgDpi, 96); }

static HFONT pgMk(int px, int w, const wchar_t *face) {
    return CreateFontW(-pgS(px), 0, 0, 0, w, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
}

static void pgAppend(const wchar_t *w) { /* 기록 칸 끝에 붙임 (\n → \r\n) */
    size_t n = wcslen(w);
    wchar_t *o = malloc(sizeof(wchar_t) * (n * 2 + 1));
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        if (w[i] == L'\n' && (i == 0 || w[i - 1] != L'\r')) o[k++] = L'\r';
        o[k++] = w[i];
    }
    o[k] = 0;
    int len = GetWindowTextLengthW(pgLog);
    if (len > 200000) {
        SendMessageW(pgLog, EM_SETSEL, 0, len / 2);
        SendMessageW(pgLog, EM_REPLACESEL, FALSE, (LPARAM)L"");
        len = GetWindowTextLengthW(pgLog);
    }
    SendMessageW(pgLog, EM_SETSEL, len, len);
    SendMessageW(pgLog, EM_REPLACESEL, FALSE, (LPARAM)o);
    SendMessageW(pgLog, EM_SCROLLCARET, 0, 0);
    free(o);
}

static void pgAppendU8(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = malloc(sizeof(wchar_t) * (size_t)(n + 1));
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    pgAppend(w);
    free(w);
}

static DWORD WINAPI pgReader(LPVOID a) { /* 파이프 → 창 (글 조각 · UTF-8 이 끊기지 않게 줄 끝까지 모음) */
    (void)a;
    char buf[4096];
    DWORD got;
    char *acc = NULL;
    size_t an = 0;
    while (ReadFile(pgPipeR, buf, sizeof buf, &got, NULL) && got) {
        acc = realloc(acc, an + got + 1);
        memcpy(acc + an, buf, got);
        an += got;
        acc[an] = 0;
        size_t cut = an;
        while (cut > 0 && acc[cut - 1] != '\n') cut--; /* 줄 단위로 보냄 */
        if (!cut) continue;
        char *msg = malloc(cut + 1);
        memcpy(msg, acc, cut);
        msg[cut] = 0;
        memmove(acc, acc + cut, an - cut);
        an -= cut;
        PostMessageW(pgWnd, WM_PG_TEXT, 0, (LPARAM)msg);
    }
    free(acc);
    return 0;
}

static int pgPortNum(void) {
    wchar_t b[16];
    GetWindowTextW(pgPort, b, 16);
    int p = _wtoi(b);
    return p >= 1 && p <= 65535 ? p : 0;
}

static void pgFirewall(int port, const char *proto);

typedef struct {
    int op, port;
    char proto[4];
} PgJob;

static DWORD WINAPI pgWork(LPVOID a) {
    PgJob *j = a;
    switch (j->op) {
        case PG_CHECK: cmdPortCheck(j->port, j->proto); break;
        case PG_OPEN:
            PB_STOP = 0;
            cmdPortOpen(j->port, j->proto, 1, NULL);
            PB_STOP = 0;
            break;
        case PG_FOREVER: cmdPortOpen(j->port, j->proto, 2, NULL); break;
        case PG_CLOSE: cmdPortClose(j->port, j->proto); break;
        case PG_LIST: cmdPortList(); break;
        case PG_FW: pgFirewall(j->port, j->proto); break;
        case PG_ROUTER: {
            PbGw g;
            char gw[64] = "";
            if (pb_find(&g, gw, sizeof gw)) snprintf(gw, sizeof gw, "%s", g.gw);
            else {
                gw[0] = 0;
                pb_gateway(gw, sizeof gw);
            }
            if (!gw[0]) {
                fprintf(stderr, "✖ 공유기 주소를 모릅니다\n");
                break;
            }
            char url[96];
            snprintf(url, sizeof url, "http://%s/", gw);
            printf("공유기 관리 페이지: %s\n", url);
            ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
            break;
        }
        default: break;
    }
    fflush(stdout);
    fflush(stderr);
    PostMessageW(pgWnd, WM_PG_DONE, (WPARAM)j->op, 0);
    free(j);
    return 0;
}

static void pgFirewall(int port, const char *proto) { /* 관리자 권한이 필요 — 같은 exe 를 관리자로 (명령줄 모드) 띄움 */
    wchar_t me[MAX_PATH], args[64];
    GetModuleFileNameW(NULL, me, MAX_PATH);
    _snwprintf(args, 64, L"%d firewall %hs", port, strcmp(proto, "UDP") ? "" : "udp");
    SHELLEXECUTEINFOW se = {sizeof se};
    se.fMask = SEE_MASK_NOCLOSEPROCESS;
    se.lpVerb = L"runas";
    se.lpFile = me;
    se.lpParameters = args;
    se.nShow = SW_HIDE;
    if (ShellExecuteExW(&se) && se.hProcess) {
        WaitForSingleObject(se.hProcess, 20000);
        DWORD ec = 1;
        GetExitCodeProcess(se.hProcess, &ec);
        CloseHandle(se.hProcess);
        if (ec == 0) printf("✔ 방화벽 규칙 'PortBreaker %s %d' — 들어오는 연결 허용\n", proto, port);
        else printf("✖ 방화벽 규칙을 만들지 못했습니다 (코드 %lu)\n", (unsigned long)ec);
    } else printf("✖ 관리자 권한을 받지 못했습니다 — 방화벽 규칙은 관리자만 만들 수 있습니다\n");
    fflush(stdout);
}

static void pgEnable(void) {
    for (int i = PG_CHECK; i <= PG_ROUTER; i++)
        if (pgBtn[i]) EnableWindow(pgBtn[i], !pgBusy || (i == PG_OPEN && pgHolding));
    if (pgBtn[PG_OPEN]) SetWindowTextW(pgBtn[PG_OPEN], pgHolding ? L"멈추기" : L"열기");
    EnableWindow(pgPort, !pgBusy);
    EnableWindow(pgBtn[PG_TCP], !pgBusy);
    EnableWindow(pgBtn[PG_UDP], !pgBusy);
    InvalidateRect(pgWnd, NULL, FALSE);
}

static void pgRun(int op) {
    if (op == PG_OPEN && pgHolding) {
        PB_STOP = 1;
        pgAppend(L"… 포트를 닫는 중\n");
        return;
    }
    if (pgBusy) return;
    int port = pgPortNum();
    if (op != PG_LIST && op != PG_ROUTER && !port) {
        pgAppend(L"✖ 포트 번호는 1 ~ 65535 사이의 수를 넣으십시오\n");
        SetFocus(pgPort);
        return;
    }
    const char *proto = pgUdp ? "UDP" : "TCP";
    {
        wchar_t h[96];
        static const wchar_t *NM[PG_N] = {
            [PG_CHECK] = L"진단", [PG_OPEN] = L"열기",      [PG_FOREVER] = L"영구로 열기", [PG_CLOSE] = L"닫기",
            [PG_LIST] = L"목록",  [PG_FW] = L"방화벽 허용", [PG_ROUTER] = L"공유기 페이지"};
        if (op == PG_LIST || op == PG_ROUTER) _snwprintf(h, 96, L"\n── %ls ──\n", NM[op]);
        else _snwprintf(h, 96, L"\n── %ls · 포트 %d %hs ──\n", NM[op], port, proto);
        pgAppend(h);
    }
    PgJob *j = calloc(1, sizeof *j);
    j->op = op;
    j->port = port;
    snprintf(j->proto, sizeof j->proto, "%s", proto);
    pgBusy = 1;
    pgHolding = op == PG_OPEN;
    pgEnable();
    if (pgHolding)
        pgAppend(L"열어 두는 동안 이 창을 닫지 마십시오 — 「멈추기」를 누르거나 창을 닫으면 포트를 닫습니다\n");
    CloseHandle(CreateThread(NULL, 0, pgWork, j, 0, NULL));
}

static void pgDrawBtn(DRAWITEMSTRUCT *d) {
    int id = (int)d->CtlID;
    int sel = (id == PG_TCP && !pgUdp) || (id == PG_UDP && pgUdp);
    int prim = id == PG_OPEN, dis = d->itemState & ODS_DISABLED, down = d->itemState & ODS_SELECTED;
    POINT pt;
    GetCursorPos(&pt);
    ScreenToClient(d->hwndItem, &pt);
    int hot = PtInRect(&d->rcItem, pt) && !dis;
    COLORREF bg = prim          ? (pgHolding ? RGB(150, 52, 52)
                                   : hot     ? PG_ACCH
                                             : PG_ACC)
                  : sel         ? PG_ACC
                  : hot || down ? PG_BTNH
                                : PG_BTN;
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    HBRUSH bb = CreateSolidBrush(PG_PANEL);
    FillRect(dc, &r, bb);
    DeleteObject(bb);
    HBRUSH b = CreateSolidBrush(dis ? RGB(34, 35, 39) : bg);
    HPEN pn = CreatePen(PS_SOLID, 1, dis ? PG_LINE : bg);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pn);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, pgS(8), pgS(8));
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(pn);
    wchar_t t[64];
    GetWindowTextW(d->hwndItem, t, 64);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, dis ? PG_DIM : RGB(240, 241, 245));
    SelectObject(dc, prim || sel ? pgBold : pgFont);
    DrawTextW(dc, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void pgLayout(int w, int h) {
    int m = pgS(20), y = pgS(92), bh = pgS(32), gap = pgS(8);
    MoveWindow(pgPort, m + pgS(52), y + pgS(5), pgS(90), pgS(24), TRUE);
    MoveWindow(pgBtn[PG_TCP], m + pgS(156), y + pgS(2), pgS(56), pgS(28), TRUE);
    MoveWindow(pgBtn[PG_UDP], m + pgS(214), y + pgS(2), pgS(56), pgS(28), TRUE);
    y += pgS(48);
    static const int ord[] = {PG_CHECK, PG_OPEN, PG_FOREVER, PG_CLOSE, PG_LIST, PG_FW, PG_ROUTER};
    static const int bw[] = {64, 72, 96, 64, 64, 96, 108};
    int x = m;
    for (int i = 0; i < 7; i++) {
        int ww = pgS(bw[i]);
        if (x + ww > w - m && x > m) {
            x = m;
            y += bh + gap;
        }
        MoveWindow(pgBtn[ord[i]], x, y, ww, bh, TRUE);
        x += ww + gap;
    }
    y += bh + pgS(18);
    MoveWindow(pgLog, m + pgS(10), y + pgS(10), w - 2 * m - pgS(20), h - y - pgS(58), TRUE);
    MoveWindow(pgBtn[PG_CLEAR], w - m - pgS(64), h - pgS(38), pgS(64), pgS(26), TRUE);
    SetWindowLongPtrW(pgWnd, GWLP_USERDATA, y);
}

static LRESULT CALLBACK pgProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            pgWnd = hw;
            pgPort = CreateWindowExW(0, L"EDIT", L"25565", WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER, 0, 0, 10, 10,
                                     hw, (HMENU)PG_PORT, NULL, NULL);
            SendMessageW(pgPort, EM_LIMITTEXT, 5, 0);
            static const wchar_t *T[PG_N] = {[PG_TCP] = L"TCP",
                                             [PG_UDP] = L"UDP",
                                             [PG_CHECK] = L"진단",
                                             [PG_OPEN] = L"열기",
                                             [PG_FOREVER] = L"영구로 열기",
                                             [PG_CLOSE] = L"닫기",
                                             [PG_LIST] = L"목록",
                                             [PG_FW] = L"방화벽 허용",
                                             [PG_ROUTER] = L"공유기 페이지",
                                             [PG_CLEAR] = L"지우기"};
            for (int i = PG_TCP; i < PG_N; i++)
                if (T[i]) {
                    pgBtn[i] = CreateWindowExW(0, L"BUTTON", T[i], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10,
                                               hw, (HMENU)(INT_PTR)i, NULL, NULL);
                    SendMessageW(pgBtn[i], WM_SETFONT, (WPARAM)pgFont, 0);
                }
            pgLog = CreateWindowExW(0, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0,
                                    0, 10, 10, hw, (HMENU)PG_LOG, NULL, NULL);
            SendMessageW(pgPort, WM_SETFONT, (WPARAM)pgBold, 0);
            SendMessageW(pgLog, WM_SETFONT, (WPARAM)pgMono, 0);
            {
                HMODULE ux = LoadLibraryW(L"uxtheme.dll");
                if (ux) {
                    HRESULT(WINAPI * swt)(HWND, LPCWSTR, LPCWSTR) = (void *)GetProcAddress(ux, "SetWindowTheme");
                    if (swt) swt(pgLog, L"DarkMode_Explorer", NULL);
                }
            }
            /* 어두운 제목 줄 */
            {
                HMODULE dw = LoadLibraryW(L"dwmapi.dll");
                if (dw) {
                    HRESULT(WINAPI * sa)
                    (HWND, DWORD, LPCVOID, DWORD) = (void *)GetProcAddress(dw, "DwmSetWindowAttribute");
                    BOOL on = TRUE;
                    if (sa && sa(hw, 20, &on, sizeof on) != S_OK) sa(hw, 19, &on, sizeof on);
                }
            }
            pgAppendU8(
                "PortBreaker " JDH_VERSION
                " — 게임 · 마인크래프트 서버처럼 밖에서 들어와야 하는 포트를 공유기에 엽니다 (UPnP).\n"
                "예) 마인크래프트 자바판 25565 TCP · 베드락판 19132 UDP\n"
                "진단 = 이 PC · 공유기 · 인터넷 주소 · 방화벽을 확인 · 열기 = 이 창을 연 동안만 · 영구로 열기 = 닫기를 누를 때까지\n");
            return 0;
        }
        /* (창 크기를 바꾸면 전체를 다시 그림 — 예전 그림이 남던 것) */
        case WM_SIZE:
            pgLayout(LOWORD(lp), HIWORD(lp));
            InvalidateRect(hw, NULL, FALSE);
            return 0;
        case WM_GETMINMAXINFO: {
            MINMAXINFO *mi = (MINMAXINFO *)lp;
            mi->ptMinTrackSize.x = pgS(560);
            mi->ptMinTrackSize.y = pgS(420);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc0 = BeginPaint(hw, &ps);
            RECT rc;
            GetClientRect(hw, &rc);
            HDC dc = CreateCompatibleDC(dc0);
            HBITMAP bm = CreateCompatibleBitmap(dc0, rc.right, rc.bottom);
            HGDIOBJ obm = SelectObject(dc, bm);
            FillRect(dc, &rc, pgBrBg);
            SetBkMode(dc, TRANSPARENT);
            int m = pgS(20);
            /* 로고: 파란 고리 + 흰 점 */
            {
                HBRUSH ac = CreateSolidBrush(PG_ACC);
                HBRUSH wh = CreateSolidBrush(RGB(255, 255, 255));
                HPEN np = CreatePen(PS_NULL, 0, 0);
                HGDIOBJ op = SelectObject(dc, np);
                int cx = m + pgS(16), cy = pgS(36), R = pgS(15);
                SelectObject(dc, ac);
                Ellipse(dc, cx - R, cy - R, cx + R, cy + R);
                SelectObject(dc, pgBrBg);
                Ellipse(dc, cx - R + pgS(5), cy - R + pgS(5), cx + R - pgS(5), cy + R - pgS(5));
                SelectObject(dc, wh);
                Ellipse(dc, cx + pgS(6), cy - pgS(13), cx + pgS(13), cy - pgS(6));
                SelectObject(dc, op);
                DeleteObject(np);
                DeleteObject(ac);
                DeleteObject(wh);
            }
            SelectObject(dc, pgBrand);
            SetTextColor(dc, PG_TEXT);
            RECT t = {m + pgS(42), pgS(18), rc.right - m, pgS(42)};
            DrawTextW(dc, L"PortBreaker", -1, &t, DT_LEFT | DT_SINGLELINE);
            SelectObject(dc, pgFont);
            SetTextColor(dc, PG_DIM);
            RECT t2 = {m + pgS(42), pgS(42), rc.right - m, pgS(62)};
            DrawTextW(dc, L"공유기 포트 포워딩 (UPnP) · 방화벽 · 진단", -1, &t2, DT_LEFT | DT_SINGLELINE);
            {
                wchar_t v[48];
                _snwprintf(v, 48, L"%hs", JDH_VERSION);
                RECT tv = {0, pgS(22), rc.right - m, pgS(42)};
                DrawTextW(dc, v, -1, &tv, DT_RIGHT | DT_SINGLELINE);
            }
            {
                HPEN lp_ = CreatePen(PS_SOLID, 1, PG_LINE);
                HGDIOBJ op = SelectObject(dc, lp_);
                MoveToEx(dc, 0, pgS(76), NULL);
                LineTo(dc, rc.right, pgS(76));
                SelectObject(dc, op);
                DeleteObject(lp_);
            }
            int y = pgS(92);
            {
                HBRUSH pb = CreateSolidBrush(PG_PANEL);
                HPEN pp = CreatePen(PS_SOLID, 1, PG_LINE);
                HGDIOBJ ob = SelectObject(dc, pb), op = SelectObject(dc, pp);
                RoundRect(dc, m, y - pgS(4), rc.right - m, y + pgS(36), pgS(10), pgS(10));
                int ly = (int)GetWindowLongPtrW(hw, GWLP_USERDATA);
                RoundRect(dc, m, ly, rc.right - m, rc.bottom - pgS(48), pgS(10), pgS(10));
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(pb);
                DeleteObject(pp);
            }
            SelectObject(dc, pgBold);
            SetTextColor(dc, PG_TEXT);
            RECT tp = {m + pgS(12), y, m + pgS(52), y + pgS(32)};
            DrawTextW(dc, L"포트", -1, &tp, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, pgFont);
            SetTextColor(dc, PG_DIM);
            RECT th = {m + pgS(284), y, rc.right - m - pgS(10), y + pgS(32)};
            DrawTextW(dc, L"자바판 25565 TCP · 베드락판 19132 UDP", -1, &th,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            SetTextColor(dc, pgHolding ? PG_OK : PG_DIM);
            RECT ts = {m, rc.bottom - pgS(40), rc.right - m - pgS(80), rc.bottom - pgS(12)};
            DrawTextW(dc,
                      pgHolding ? L"● 포트를 열어 두는 중 — 이 창을 닫으면 닫힙니다"
                      : pgBusy  ? L"… 하는 중"
                                : L"준비됨",
                      -1, &ts, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            BitBlt(dc0, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
            SelectObject(dc, obm);
            DeleteObject(bm);
            DeleteDC(dc);
            EndPaint(hw, &ps);
            return 0;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            HWND c = (HWND)lp;
            SetTextColor(dc, PG_TEXT);
            if (c == pgPort) {
                SetBkColor(dc, RGB(30, 31, 35));
                return (LRESULT)pgBrEdit;
            }
            SetBkColor(dc, PG_PANEL);
            return (LRESULT)pgBrPanel;
        }
        case WM_DRAWITEM: pgDrawBtn((DRAWITEMSTRUCT *)lp); return TRUE;
        /* 단추 위에 올린 것이 바뀔 때만 그 두 단추를 다시 그림 (예전: 마우스를 움직일 때마다 모든 단추 → 깜빡임) */
        case WM_SETCURSOR: {
            static HWND hot;
            HWND h = (HWND)wp;
            int isB = 0;
            for (int i = PG_TCP; i < PG_N; i++)
                if (pgBtn[i] == h) isB = 1;
            if (!isB) h = NULL;
            if (h != hot) {
                if (hot) InvalidateRect(hot, NULL, FALSE);
                if (h) InvalidateRect(h, NULL, FALSE);
                hot = h;
            }
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == PG_TCP || id == PG_UDP) {
                pgUdp = id == PG_UDP;
                InvalidateRect(pgBtn[PG_TCP], NULL, FALSE);
                InvalidateRect(pgBtn[PG_UDP], NULL, FALSE);
                return 0;
            }
            if (id == PG_CLEAR) {
                SetWindowTextW(pgLog, L"");
                return 0;
            }
            if (id >= PG_CHECK && id <= PG_ROUTER) {
                pgRun(id);
                return 0;
            }
            break;
        }
        case WM_PG_TEXT: {
            char *s = (char *)lp;
            pgAppendU8(s);
            free(s);
            return 0;
        }
        case WM_PG_DONE:
            pgBusy = 0;
            pgHolding = 0;
            pgEnable();
            if (pgQuit) DestroyWindow(hw);
            return 0;
        case WM_CLOSE:
            if (pgHolding) {
                pgQuit = 1;
                PB_STOP = 1;
                pgAppend(L"… 포트를 닫고 끝냅니다\n");
                return 0;
            }
            DestroyWindow(hw);
            return 0;
        case WM_DPICHANGED: {
            RECT *r = (RECT *)lp;
            SetWindowPos(hw, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
            return 0;
        }
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

static int pbGui(void) {
    /* 함수들이 찍는 글 → 파이프 → 창 */
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE w;
    if (CreatePipe(&pgPipeR, &w, &sa, 0)) {
        int fd = _open_osfhandle((intptr_t)w, _O_WRONLY | _O_BINARY);
        if (!freopen("NUL", "w", stdout)) {
        }
        if (!freopen("NUL", "w", stderr)) {
        }
        if (fd >= 0) {
            _dup2(fd, _fileno(stdout));
            _dup2(fd, _fileno(stderr));
        }
        setvbuf(stdout, NULL, _IONBF, 0);
        setvbuf(stderr, NULL, _IONBF, 0);
        if (!freopen("NUL", "r", stdin)) {
        }
    }
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    UINT(WINAPI * gdfs)(void) = u32 ? (void *)GetProcAddress(u32, "GetDpiForSystem") : NULL;
    if (gdfs) pgDpi = (int)gdfs();
    pgFont = pgMk(13, FW_NORMAL, L"Segoe UI");
    pgBold = pgMk(13, FW_SEMIBOLD, L"Segoe UI");
    pgBrand = pgMk(18, FW_BOLD, L"Segoe UI");
    pgMono = pgMk(13, FW_NORMAL, L"Consolas");
    pgBrBg = CreateSolidBrush(PG_BG);
    pgBrPanel = CreateSolidBrush(PG_PANEL);
    pgBrEdit = CreateSolidBrush(RGB(30, 31, 35));
    WNDCLASSEXW wc = {sizeof wc};
    wc.lpfnWndProc = pgProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"PortBreakerWnd";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    wc.hbrBackground = NULL;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassExW(&wc);
    HWND hw = CreateWindowExW(0, wc.lpszClassName, L"PortBreaker", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                              CW_USEDEFAULT, pgS(720), pgS(560), NULL, NULL, wc.hInstance, NULL);
    if (!hw) return 1;
    CloseHandle(CreateThread(NULL, 0, pgReader, NULL, 0, NULL));
    ShowWindow(hw, SW_SHOWNORMAL);
    UpdateWindow(hw);
    if (getenv("PB_SHOTMAX"))
        ShowWindow(hw, SW_MAXIMIZE); /* CI: 최대화한 창 그림 (크기를 바꾼 뒤 예전 그림이 남던 버그 확인) */
    SetFocus(pgPort);
    SendMessageW(pgPort, EM_SETSEL, 0, -1);
    {
        const char *shot = getenv("PB_SHOT");
        if (shot && *shot) SetTimer(hw, 1, 2500, NULL);
    } /* CI 화면 찍기 */
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        /* PB_SHOT=파일.bmp : 창을 그림 파일로 저장하고 끝냄 */
        if (m.message == WM_TIMER && m.hwnd == hw && m.wParam == 1) {
            KillTimer(hw, 1);
            RECT rc;
            GetClientRect(hw, &rc);
            HDC dc = GetDC(hw), md = CreateCompatibleDC(dc);
            HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
            HGDIOBJ ob = SelectObject(md, bm);
            PrintWindow(hw, md, 1);
            SelectObject(md, ob);
            BITMAPINFOHEADER bi = {sizeof bi, rc.right, rc.bottom, 1, 24, BI_RGB};
            int stride = ((rc.right * 3 + 3) & ~3);
            unsigned char *px = malloc((size_t)stride * rc.bottom);
            GetDIBits(md, bm, 0, rc.bottom, px, (BITMAPINFO *)&bi, DIB_RGB_COLORS);
            FILE *f = _wfopen(L"pb-shot.bmp", L"wb");
            {
                const char *sp = getenv("PB_SHOT");
                if (sp && *sp) {
                    if (f) fclose(f);
                    f = fopen(sp, "wb");
                }
            }
            if (f) {
                BITMAPFILEHEADER fh = {0x4D42, (DWORD)(sizeof fh + sizeof bi + (size_t)stride * rc.bottom), 0, 0,
                                       sizeof fh + sizeof bi};
                fwrite(&fh, sizeof fh, 1, f);
                fwrite(&bi, sizeof bi, 1, f);
                fwrite(px, (size_t)stride, (size_t)rc.bottom, f);
                fclose(f);
            }
            free(px);
            DeleteObject(bm);
            DeleteDC(md);
            ReleaseDC(hw, dc);
            DestroyWindow(hw);
            continue;
        }
        if (m.message == WM_KEYDOWN && m.wParam == VK_RETURN && m.hwnd == pgPort) {
            pgRun(PG_CHECK);
            continue;
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
