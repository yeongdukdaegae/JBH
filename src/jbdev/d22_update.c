/* d22_update.c — 업데이트 창 · 복구
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ----- 업데이트 창: 묻기 → 진행 막대 → 다시 열기 (실패하면 까닭 + 다시 시도) · 시작할 때 (주 창이 아직 없음) 와 복구
 * 설치가 씀 ----- */
#define WM_UPD_LINE (WM_APP + 60) /* jdh 가 찍은 한 줄 (lParam = char* · 받은 쪽이 free) */
#define WM_UPD_END (WM_APP + 61) /* jdh 가 끝남 (wParam = 종료 코드) */

enum { U_ASK, U_RUN, U_OK, U_FAIL };

enum { UT_CONN, UT_CHECK, UT_GET, UT_VERIFY, UT_APPLY, UT_DONE };

typedef struct {
    int mode, repair, stage, done, result, going, gen, nojdh;
    wchar_t ver[24], detail[300];
    unsigned long long cur, all;
    HANDLE proc, in;
    DWORD t0;
    HWND b1, b2, b3;
} UpdWin;

typedef struct {
    HWND h;
    HANDLE rd, proc;
    int gen;
} UpdRd;

static int UPDREP;
static wchar_t UPDSHOT[MAX_PATH]; /* 시험 (--updshot): 저절로 진행하며 단계마다 그림을 남김 */
static void uiBase(void);
static void saveShotOf(HWND hw, const wchar_t *path);

static void updShot(HWND h, const wchar_t *tag) {
    if (!UPDSHOT[0]) return;
    wchar_t p[MAX_PATH + 32];
    _snwprintf(p, MAX_PATH + 32, L"%ls-%ls.bmp", UPDSHOT, tag);
    p[MAX_PATH + 31] = 0;
    RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    saveShotOf(h, p);
}

static DWORD WINAPI updReader(LPVOID a) {
    UpdRd *r = a;
    char b[1024], ln[600];
    int n = 0;
    DWORD got;
    while (ReadFile(r->rd, b, sizeof b, &got, NULL) && got)
        for (DWORD i = 0; i < got; i++) {
            if (b[i] != '\n' && b[i] != '\r') {
                if (n < (int)sizeof ln - 1) ln[n++] = b[i];
                continue;
            }
            if (n) {
                ln[n] = 0;
                char *c = _strdup(ln);
                if (!PostMessageW(r->h, WM_UPD_LINE, (WPARAM)r->gen, (LPARAM)c)) free(c);
                n = 0;
            }
        }
    WaitForSingleObject(r->proc, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(r->proc, &code);
    PostMessageW(r->h, WM_UPD_END, (WPARAM)code, (LPARAM)r->gen);
    CloseHandle(r->rd);
    CloseHandle(r->proc);
    free(r);
    return 0;
}

static void updMode(HWND h, UpdWin *u, int mode) {
    u->mode = mode;
    if (mode == U_ASK) {
        SetWindowTextW(u->b1, T(S_UPD_GO));
        SetWindowTextW(u->b2, T(S_UPD_LATER));
        SetWindowTextW(u->b3, T(S_UPD_SKIP));
    } else if (mode == U_FAIL) {
        SetWindowTextW(u->b1, T(S_UPD_RETRY));
        SetWindowTextW(u->b2, T(u->repair ? S_UPD_CLOSE : S_UPD_OLD));
    } else SetWindowTextW(u->b2, T(S_CANCELB));
    ShowWindow(u->b1, mode == U_ASK || mode == U_FAIL ? SW_SHOW : SW_HIDE);
    ShowWindow(u->b3, mode == U_ASK ? SW_SHOW : SW_HIDE);
    ShowWindow(u->b2, mode == U_OK ? SW_HIDE : SW_SHOW);
    /* 취소 하나뿐이면 오른쪽 끝 */
    {
        RECT c, b;
        GetClientRect(h, &c);
        GetWindowRect(u->b2, &b);
        int w = b.right - b.left, by = c.bottom - SC(20) - (b.bottom - b.top), one = mode == U_RUN;
        SetWindowPos(u->b2, NULL, c.right - SC(24) - w - (one ? 0 : SC(118)), by, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    EnableWindow(u->b2, TRUE);
    SetFocus(mode == U_ASK || mode == U_FAIL ? u->b1 : h);
    InvalidateRect(h, NULL, TRUE);
}

static void updFail(HWND h, UpdWin *u) {
    KillTimer(h, 1);
    updMode(h, u, U_FAIL);
    updShot(h, L"fail");
    if (UPDSHOT[0]) SetTimer(h, 3, 700, NULL);
}

static void updStart(HWND h, UpdWin *u) {
    wchar_t exe[MAX_PATH], cmd[MAX_PATH + 64];
    HANDLE rd = NULL, wr = NULL, ir = NULL, iw = NULL;
    u->stage = UT_CONN;
    u->cur = u->all = 0;
    u->going = u->nojdh = 0;
    u->detail[0] = 0;
    u->gen++;
    u->t0 = GetTickCount();
    _snwprintf(exe, MAX_PATH, L"%ls\\jdh.exe", BINDIR);
    exe[MAX_PATH - 1] = 0;
    _snwprintf(cmd, MAX_PATH + 64, L"\"%ls\" update --yes --progress%ls", exe, u->repair ? L" --repair" : L"");
    cmd[MAX_PATH + 63] = 0;
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    ZeroMemory(&pi, sizeof pi);
    int ok = CreatePipe(&rd, &wr, &sa, 0) && CreatePipe(&ir, &iw, &sa, 0);
    if (ok) {
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(iw, HANDLE_FLAG_INHERIT, 0);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = si.hStdError = wr;
        si.hStdInput = ir;
        envGuard();
        ok = CreateProcessW(exe, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    }
    if (wr) CloseHandle(wr);
    if (ir) CloseHandle(ir);
    if (!ok) {
        if (rd) CloseHandle(rd);
        if (iw) CloseHandle(iw);
        u->nojdh = 1;
        updFail(h, u);
        return;
    }
    CloseHandle(pi.hThread);
    u->proc = pi.hProcess;
    u->in = iw;
    UpdRd *r = malloc(sizeof *r);
    r->h = h;
    r->rd = rd;
    r->gen = u->gen;
    DuplicateHandle(GetCurrentProcess(), pi.hProcess, GetCurrentProcess(), &r->proc, 0, FALSE, DUPLICATE_SAME_ACCESS);
    CloseHandle(CreateThread(NULL, 0, updReader, r, 0, NULL));
    updMode(h, u, U_RUN);
    SetTimer(h, 1, 30, NULL);
}

static void updDrop(UpdWin *u) {
    if (u->in) CloseHandle(u->in);
    if (u->proc) CloseHandle(u->proc);
    u->in = u->proc = NULL;
}

static void updCancel(UpdWin *u) { /* 바꾸기 (apply) 전에만: 받던 것을 버림 — 설치된 파일은 그대로 */
    u->gen++;
    TerminateProcess(u->proc, 1);
    WaitForSingleObject(u->proc, 3000);
    updDrop(u);
    wchar_t st[MAX_PATH];
    _snwprintf(st, MAX_PATH, L"%ls\\..\\.jdh-update", BINDIR);
    st[MAX_PATH - 1] = 0;
    if (dirExists(st)) {
        plDelTree(st);
        RemoveDirectoryW(st);
    }
}

static void updLine(HWND h, UpdWin *u, const char *l) {
    char st[16];
    unsigned long long a, b;
    if (sscanf(l, "@P %15s %llu %llu", st, &a, &b) == 3) {
        static const char *const N[] = {"", "check", "get", "verify", "apply", "done"};
        if (!strcmp(st, "ready")) {
            DWORD w;
            u->going = 1;
            EnableWindow(u->b2, FALSE);
            WriteFile(u->in, "go\n", 3, &w, NULL);
            return;
        }
        for (int i = 1; i < 6; i++)
            if (!strcmp(st, N[i])) {
                int was = u->stage;
                u->stage = i;
                u->cur = a;
                u->all = b;
                if (i == UT_GET && b && a * 2 >= b && was == UT_GET && UPDSHOT[0]) {
                    static int once;
                    if (!once) {
                        once = 1;
                        updShot(h, L"get");
                    }
                }
            }
        InvalidateRect(h, NULL, FALSE);
        /* ✖ 까닭 */
    } else if (!strncmp(l, "\xE2\x9C\x96 ", 4)) {
        MultiByteToWideChar(CP_UTF8, 0, l + 4, -1, u->detail, 299);
        u->detail[299] = 0;
    }
}

static void updPaint(HWND h, UpdWin *u) {
    PAINTSTRUCT ps;
    HDC wd = BeginPaint(h, &ps);
    RECT r;
    GetClientRect(h, &r);
    int W = r.right, H = r.bottom, M = SC(24), x = M + SC(44) + SC(16);
    HDC dc = CreateCompatibleDC(wd);
    HBITMAP bm = CreateCompatibleBitmap(wd, W, H);
    HGDIOBJ ob = SelectObject(dc, bm);
    fillRect(dc, 0, 0, W, H, TH.panel);
    static HICON ic;
    if (!ic) ic = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, SC(44), SC(44), 0);
    if (ic) DrawIconEx(dc, M, M, ic, SC(44), SC(44), 0, NULL, DI_NORMAL);
    int ti = u->mode == U_ASK    ? S_UPD_NEW
             : u->mode == U_FAIL ? (u->repair ? S_UPD_RFAIL : S_UPD_FAIL)
             : u->repair         ? S_UPD_RDOING
                                 : S_UPD_DOING;
    textAt(dc, hFontBrand, TH.text, x, M - SC(2), W - x - M, SC(26), T(ti),
           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    wchar_t v[80];
    if (u->ver[0]) _snwprintf(v, 80, L"%ls  →  %ls", JDH_VER_W, u->ver);
    else _snwprintf(v, 80, L"%ls", JDH_VER_W);
    v[79] = 0;
    textAt(dc, hFontUI, TH.dim, x, M + SC(24), W - x - M, SC(22), v, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    int y = M + SC(44) + SC(20), w = W - 2 * M;
    if (u->mode == U_ASK)
        textAt(dc, hFontUI, TH.text, M, y, w, SC(60), T(S_UPD_ASK), DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    else if (u->mode == U_FAIL) {
        int e = u->nojdh                ? S_NOJDH
                : u->stage == UT_APPLY  ? S_UPD_EBUSY
                : u->stage == UT_VERIFY ? S_UPD_EHASH
                                        : S_UPD_ENET,
            th = textH(hFontUI, w, T(e));
        textAt(dc, hFontUI, TH.text, M, y, w, th, T(e), DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        /* jdh 의 까닭은 한국어뿐 */
        if (LANG == L_KO && u->detail[0])
            textAt(dc, hFontSmall, TH.dim, M, y + th + SC(4), w, SC(68) - th, u->detail,
                   DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS | DT_EDITCONTROL);
    } else {
        static const int N[] = {S_UPD_CONN, S_UPD_CHK, S_UPD_GET, S_UPD_VERIFY, S_UPD_APPLY, S_UPD_OK};
        int known = u->stage != UT_CONN, by = y + SC(30), bh = SC(8);
        wchar_t t[80] = L"";
        double f = u->stage == UT_DONE || !u->all ? 1 : (double)u->cur / (double)u->all;
        if (f > 1) f = 1;
        textAt(dc, hFontUI, TH.text, M, y, w - SC(140), SC(22), T(N[u->stage]),
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (u->stage == UT_GET)
            _snwprintf(t, 80, L"%.1f / %.1f MB   %d%%", u->cur / 1048576.0, u->all / 1048576.0, (int)(f * 100));
        else if (known) _snwprintf(t, 80, L"%d%%", (int)(f * 100));
        textAt(dc, hFontUI, TH.dim, M, y, w, SC(22), t, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        roundRect(dc, M, by, w, bh, bh, TH.panel2, TH.panel2);
        if (known) {
            int fw = (int)(w * f);
            if (fw > 0) roundRect(dc, M, by, fw < bh ? bh : fw, bh, bh, TH.accent, TH.accent);
        }
        /* 아직 얼마인지 모름: 흐르는 막대 */
        else {
            int bw = w / 4, p = (int)((GetTickCount() - u->t0) / 4 % (DWORD)(w + bw)) - bw, l = p < 0 ? 0 : p,
                e = p + bw > w ? w : p + bw;
            if (e - l >= bh) roundRect(dc, M + l, by, e - l, bh, bh, TH.accent, TH.accent);
        }
    }
    BitBlt(wd, 0, 0, W, H, dc, 0, 0, SRCCOPY);
    SelectObject(dc, ob);
    DeleteObject(bm);
    DeleteDC(dc);
    EndPaint(h, &ps);
}

static LRESULT CALLBACK UpdProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    UpdWin *u = (UpdWin *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (!u) return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
        case WM_PAINT: updPaint(h, u); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_DRAWITEM: drawBtn((DRAWITEMSTRUCT *)lp); return TRUE;
        case WM_TIMER:
            if (wp == 3) {
                KillTimer(h, 3);
                u->done = 1;
                u->result = 0;
            } /* 시험 */
            else if (wp == 2) {
                KillTimer(h, 2);
                u->done = 1;
                u->result = 1;
            } else if (u->mode == U_RUN && u->stage == UT_CONN) InvalidateRect(h, NULL, FALSE);
            return 0;
        case WM_UPD_LINE: {
            char *l = (char *)lp;
            if ((int)wp == u->gen) updLine(h, u, l);
            free(l);
            return 0;
        }
        case WM_UPD_END:
            if ((int)lp != u->gen) return 0;
            updDrop(u);
            KillTimer(h, 1);
            if (wp) {
                updFail(h, u);
                return 0;
            }
            u->stage = UT_DONE;
            updMode(h, u, U_OK);
            updShot(h, L"done");
            SetTimer(h, 2, 700, NULL);
            return 0;
        case WM_CLOSE: wp = IDCANCEL; /* 아래로 이어짐 */
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDOK && (u->mode == U_ASK || u->mode == U_FAIL)) {
                updStart(h, u);
                return 0;
            }
            if (id == IDIGNORE && u->mode == U_ASK) {
                u->done = 1;
                u->result = 2;
                return 0;
            }
            if (id == IDCANCEL) {
                if (u->mode == U_OK || (u->mode == U_RUN && u->going)) return 0; /* 바꾸는 중에는 닫지 않음 */
                if (u->mode == U_RUN) {
                    KillTimer(h, 1);
                    updCancel(u);
                }
                u->done = 1;
                u->result = 0;
            }
            return 0;
        }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static int updWindow(const char *ver, int repair) {
    static int reg;
    HINSTANCE hi = GetModuleHandleW(NULL);
    UpdWin u;
    ZeroMemory(&u, sizeof u);
    u.repair = repair;
    uiBase();
    MultiByteToWideChar(CP_UTF8, 0, ver, -1, u.ver, 23);
    if (!reg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof wc);
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = UpdProc;
        wc.hInstance = hi;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
        wc.lpszClassName = L"JBDevUpdate";
        RegisterClassExW(&wc);
        reg = 1;
    }
    HWND own = GetActiveWindow();
    int ownOn = own && IsWindowEnabled(own);
    int W = SC(480), H = SC(214), M = SC(24), bh = SC(32), by = H - SC(20) - bh;
    DWORD sty = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    RECT rr = {0, 0, W, H}, r;
    AdjustWindowRectEx(&rr, sty, FALSE, 0);
    int ww = rr.right - rr.left, hh = rr.bottom - rr.top;
    if (own) GetWindowRect(own, &r);
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    HWND h = CreateWindowExW(own ? 0 : WS_EX_APPWINDOW, L"JBDevUpdate", T(repair ? S_REPAIR : S_UPD_T), sty,
                             r.left + (r.right - r.left - ww) / 2, r.top + (r.bottom - r.top - hh) / 2, ww, hh, own,
                             NULL, hi, NULL);
    if (!h) return 0;
    u.b3 = dlgButton(h, IDIGNORE, M, by, SC(150), bh, L"", BS_J_GHOST);
    u.b2 = dlgButton(h, IDCANCEL, W - M - SC(110) - SC(8) - SC(160), by, SC(160), bh, L"", BS_J_PLAIN);
    u.b1 = dlgButton(h, IDOK, W - M - SC(110), by, SC(110), bh, L"", BS_J_PRIMARY);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&u);
    darkTitle(h);
    if (ownOn) EnableWindow(own, FALSE);
    updMode(h, &u, U_ASK);
    if (repair) updStart(h, &u);
    ShowWindow(h, SW_SHOW);
    SetForegroundWindow(h);
    UpdateWindow(h);
    if (UPDSHOT[0] && !repair) {
        updShot(h, L"ask");
        PostMessageW(h, WM_COMMAND, IDOK, 0);
    }
    MSG m;
    while (!u.done && GetMessageW(&m, NULL, 0, 0))
        if (!IsDialogMessageW(h, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    updDrop(&u);
    if (ownOn) EnableWindow(own, TRUE);
    SetWindowLongPtrW(h, GWLP_USERDATA, 0);
    DestroyWindow(h);
    if (own) SetForegroundWindow(own);
    return u.result;
}

static int cmdRepair(void) { /* 설정 창에서: 1 = Dev. 를 닫고 다시 엶 */
    DlgCtx c = {0, 0, rpCmd};
    int W = SC(520), M = SC(20);
    HWND d = dlgNew(T(S_REPAIR), W, SC(260), &c);
    dlgLabel(d, M, SC(18), W - 2 * M, SC(26), T(S_REPAIR_WARN), 0);
    dlgLabel(d, M, SC(50), W - 2 * M, SC(110), T(S_REPAIR_MSG), 1);
    dlgButton(d, ID_D_FIRST + 40, M, SC(170), SC(120), SC(30), T(S_BUGREP), BS_J_PLAIN);
    dlgButton(d, IDCANCEL, W - M - SC(120) - SC(8) - SC(88), SC(170), SC(88), SC(30), T(S_CANCELB), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(120), SC(170), SC(120), SC(30), T(S_REPAIR_GO), BS_J_PRIMARY);
    dlgFit(d, SC(170) + SC(30) + SC(16));
    if (dlgRun(d, &c, NULL) != IDOK) return 0;
    if (updWindow("", 1) != 1) return 0; /* 취소 · 실패: 플러그인도 그대로 */
    wchar_t dir[MAX_PATH], lp[MAX_PATH];
    plDir(dir);
    plListPath(lp);
    if (dir[0]) plDelTree(dir);
    if (lp[0]) DeleteFileW(lp);
    return 1;
}

static void acLoad(void) {
    acLoad0();
    plAcAppend();
}

#define ID_PL_FIRST 800 /* ☰ 메뉴의 플러그인 명령 (800 ~ 863) */

/* ☰ 메뉴 */
static void mainMenu(void) {
    RECT br;
    GetWindowRect(hBtn[B_MENU], &br);
    HMENU m = menuNew();
    int p = PROJ[0] != 0, run = childProc != NULL;
#define MADD(k, id, ic, tx, ky, ck) \
    if (!MHIDE[k]) menuAdd(m, id, ic, tx, ky, ck) /* API 2 menuHide */
    MADD(JDH_M_NEWFILE, ID_C_NEWFILE, L"+", T(S_NEWFILE), NULL, 0);
    MADD(JDH_M_NEWPROJECT, ID_C_NEWP, L"", T(S_NEWP), NULL, 0);
    MADD(JDH_M_OPEN, ID_C_OPEN, L"", T(S_OPEN), L"Ctrl+O", 0);
    MADD(JDH_M_SAVE, ID_C_SAVE, L"", T(S_SAVE), L"Ctrl+S", 0);
    MADD(JDH_M_CLOSEPROJECT, ID_C_CLOSEP, L"", T(S_CLOSEPROJ), NULL, 0);
    if (!MHIDE[JDH_M_CHECK] || !MHIDE[JDH_M_HTML] || !MHIDE[JDH_M_EXE] || !MHIDE[JDH_M_APK] || !MHIDE[JDH_M_CONSOLE])
        menuSep(m);
    MADD(JDH_M_CHECK, ID_C_CHECK, L"✓", T(S_CHECK), L"F7", 0);
    MADD(JDH_M_HTML, ID_C_HTML, L"", T(S_M_HTML), NULL, 0);
    MADD(JDH_M_EXE, ID_C_EXE, L"", T(S_M_EXE), NULL, 0);
    MADD(JDH_M_APK, ID_C_APK, L"", T(S_M_APK), NULL, 0);
    MADD(JDH_M_CONSOLE, ID_C_CONSOLE, L"", T(S_M_CONSOLE), NULL, 0);
    if (!MHIDE[JDH_M_RUNASK] || !MHIDE[JDH_M_PORT] || !MHIDE[JDH_M_SETTINGS] || !MHIDE[JDH_M_EXPLORE]) menuSep(m);
    MADD(JDH_M_RUNASK, ID_C_RUNASK, L"", T(S_RUNASK), NULL, CFG.askRun);
    MADD(JDH_M_PORT, ID_C_PORT, L"", T(S_PB_MENU), NULL, 0);
    MADD(JDH_M_SETTINGS, ID_C_SETTINGS, L"⚙", T(S_SETTINGS), NULL, 0);
    MADD(JDH_M_EXPLORE, ID_C_EXPLORE, L"", T(S_EXPLORE), NULL, 0);
#undef MADD
    /* 플러그인 명령 */
    if (NPLC) {
        menuSep(m);
        for (int i = 0; i < NPLC; i++) menuAdd(m, ID_PL_FIRST + i, L"🧩", PLC[i].menu, PLC[i].keys, 0);
    }
    if (!p) {
        EnableMenuItem(m, ID_C_NEWFILE, MF_GRAYED);
        EnableMenuItem(m, ID_C_SAVE, MF_GRAYED);
        EnableMenuItem(m, ID_C_EXPLORE, MF_GRAYED);
        EnableMenuItem(m, ID_C_CLOSEP, MF_GRAYED);
    }
    if (!p || run) {
        EnableMenuItem(m, ID_C_CHECK, MF_GRAYED);
        EnableMenuItem(m, ID_C_HTML, MF_GRAYED);
        EnableMenuItem(m, ID_C_EXE, MF_GRAYED);
        EnableMenuItem(m, ID_C_APK, MF_GRAYED);
        EnableMenuItem(m, ID_C_CONSOLE, MF_GRAYED);
    }
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_TOPALIGN, br.left, br.bottom + SC(4), 0, hMain, NULL);
    DestroyMenu(m);
}

/* 프로젝트 위젯 ⌄: 최근 프로젝트 · 새 프로젝트 · 열기 · 닫기 */
static void projMenu(void) {
    RECT br;
    GetWindowRect(hBtn[B_PROJ], &br);
    recentLoad();
    HMENU m = menuNew();
    for (int i = 0; i < NRECENT && i < 10; i++)
        menuAdd(m, ID_R_FIRST + i, L"", baseName(RECENT[i]), NULL, PROJ[0] && !_wcsicmp(RECENT[i], PROJ));
    if (NRECENT) menuSep(m);
    menuAdd(m, ID_C_NEWP, L"+", T(S_NEWP), NULL, 0);
    menuAdd(m, ID_C_OPEN, L"", T(S_OPEN), L"Ctrl+O", 0);
    if (PROJ[0]) menuAdd(m, ID_C_CLOSEP, L"", T(S_CLOSEPROJ), NULL, 0);
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_TOPALIGN, br.left, br.bottom + SC(4), 0, hMain, NULL);
    DestroyMenu(m);
}
