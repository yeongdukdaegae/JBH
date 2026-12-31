/* d27_main.c — 창 만들기 · 메시지 고리 · 아이콘 등록 · WinMain
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static HWND mkChild(const wchar_t *cls, WNDPROC proc, int id, HINSTANCE hi) {
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = proc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);
    return CreateWindowExW(0, cls, L"", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, hMain, (HMENU)(INT_PTR)id, hi, NULL);
}

static HFONT mkFont(int px, int weight, const wchar_t *face) {
    return CreateFontW(-SC(px), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
}

static void uiBase(void) { /* 화면 배율 · 테마 · 글꼴 (한 번) — 주 창보다 먼저 뜨는 업데이트 창도 씀 */
    static int once;
    if (once) return;
    once = 1;
    {
        HDC dc = GetDC(NULL);
        DPI = GetDeviceCaps(dc, LOGPIXELSY);
        ReleaseDC(NULL, dc);
        if (DPI < 96) DPI = 96;
    }
    themeSet(themeNow());
    /* 글꼴: 화면 글자 = Segoe UI (한글은 맑은 고딕으로 이어짐) · 코드 = Consolas (웹 판 --fs 14px · 줄 22px) */
    hFontUI = mkFont(13, FW_NORMAL, L"Segoe UI");
    hFontBold = mkFont(13, FW_SEMIBOLD, L"Segoe UI");
    hFontBrand = mkFont(17, FW_BOLD, L"Segoe UI");
    hFontSmall = mkFont(11, FW_NORMAL, L"Segoe UI");
    hFontEmoji = mkFont(15, FW_NORMAL, L"Segoe UI Emoji");
    hFontCode = mkFont(14 * ZOOM / 100, FW_NORMAL, CODEFACE);
    hFontLog = mkFont(13, FW_NORMAL, CODEFACE);
    hFontPath = mkFont(13, FW_NORMAL, L"Segoe UI");
    hFontIcon = mkFont(15, FW_NORMAL, L"Segoe UI Symbol");
    hFontTitle = mkFont(15, FW_SEMIBOLD, L"Segoe UI");
}

static void createUI(HINSTANCE hi) {
    LoadLibraryW(L"Msftedit.dll");
    uiBase();
    INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_TREEVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&ic);
    WM_FINDMSG = RegisterWindowMessageW(FINDMSGSTRINGW);
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"JawBreakerDev";
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    RegisterClassExW(&wc);
    hMain = CreateWindowExW(0, L"JawBreakerDev", L"JawBreaker Dev.", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                            CW_USEDEFAULT, CW_USEDEFAULT, SC(1280), SC(820), NULL, NULL, hi, NULL);
    DragAcceptFiles(hMain, TRUE); /* .jbp 끌어다 놓기 = 플러그인 설치 · 다른 파일 = 프로젝트로 복사 */
    AddClipboardFormatListener(hMain); /* 편집 → 클립보드 기록 */
    darkTitle(hMain);
    {
        WNDCLASSEXW wc2;
        ZeroMemory(&wc2, sizeof wc2);
        wc2.cbSize = sizeof wc2;
        wc2.lpfnWndProc = WelProc;
        wc2.hInstance = hi;
        wc2.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc2.lpszClassName = L"JBDevWelcome";
        RegisterClassExW(&wc2);
        hWel =
            CreateWindowExW(0, L"JBDevWelcome", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, hMain, NULL, hi, NULL);
    }
    for (int i = 0; i < B_N; i++) {
        int st = i == B_PROJ                                       ? BS_J_WIDGET
                 : (i == B_WNEW || i == B_WOPEN)                   ? (BS_J_PLAIN | BS_J_ONBG)
                 : (i == B_SHELL || (i >= B_DCONT && i <= B_DOUT)) ? BS_J_PLAIN
                 : (i >= B_MFILE && i <= B_MSET)                   ? BS_J_MBAR
                                                                   : BS_J_ICON;
        hBtn[i] = mkBtn(i == B_WNEW || i == B_WOPEN ? hWel : hMain, ID_BTN + i, L"", st);
    }
    btnTexts();
    hTree = CreateWindowExW(0, WC_TREEVIEWW, L"",
                            WS_CHILD | WS_VISIBLE | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS |
                                TVS_FULLROWSELECT | TVS_TRACKSELECT,
                            0, 0, 10, 10, hMain, (HMENU)ID_TREE, hi, NULL);
    SendMessageW(hTree, WM_SETFONT, (WPARAM)hFontUI, TRUE);
    SendMessageW(hTree, TVM_SETITEMHEIGHT, SC(26), 0);
    SendMessageW(hTree, TVM_SETINDENT, SC(16), 0);
    darkScroll(hTree);
    SetWindowSubclass(hTree, treeSub, 2, 0);
    hTabs = mkChild(L"JBDevTabs", TabsProc, ID_TAB, hi);
    hPath = mkChild(L"JBDevPath", PathProc, ID_PATH, hi);
    hGut = mkChild(L"JBDevGutter", GutProc, ID_GUT, hi);
    hView = mkChild(L"JBDevView", ViewProc, 4321, hi);
    ShowWindow(hView, SW_HIDE);
    hEdit = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
                            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL |
                                ES_AUTOHSCROLL | ES_NOHIDESEL | ES_WANTRETURN,
                            0, 0, 10, 10, hMain, (HMENU)ID_EDIT, hi, NULL);
    /* 색칠하려면 서식 있는 글 (붙여 넣기는 글자만) */
    SendMessageW(hEdit, EM_SETTEXTMODE, TM_RICHTEXT | TM_MULTILEVELUNDO | TM_MULTICODEPAGE, 0);
    SendMessageW(hEdit, WM_SETFONT, (WPARAM)hFontCode, TRUE);
    SendMessageW(hEdit, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SCROLL | ENM_UPDATE | ENM_SELCHANGE | ENM_DROPFILES);
    SendMessageW(hEdit, EM_EXLIMITTEXT, 0, 64 * 1024 * 1024);
    {
        PARAFORMAT2 pf;
        ZeroMemory(&pf, sizeof pf);
        pf.cbSize = sizeof pf;
        pf.dwMask = PFM_TABSTOPS | PFM_LINESPACING;
        pf.cTabCount = 32;
        for (int i = 0; i < 32; i++) pf.rgxTabs[i] = (i + 1) * 4 * 120;
        pf.bLineSpacingRule = 4;
        pf.dyLineSpacing = 330 * ZOOM / 100;
        SendMessageW(hEdit, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
    }
    SendMessageW(hEdit, EM_SETREADONLY, TRUE, 0);
    darkScroll(hEdit);
    tomInit();
    hLog = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
                           WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY, 0, 0, 10,
                           10, hMain, (HMENU)ID_LOG, hi, NULL);
    SendMessageW(hLog, WM_SETFONT, (WPARAM)hFontLog, TRUE);
    SendMessageW(hLog, EM_EXLIMITTEXT, 0, 16 * 1024 * 1024);
    SendMessageW(hLog, EM_SETEVENTMASK, 0, ENM_LINK);
    darkScroll(hLog);
    hAc = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"LISTBOX", L"",
                          WS_POPUP | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS, 0, 0,
                          10, 10, hMain, NULL, hi, NULL);
    SetWindowLongPtrW(hAc, GWLP_ID, ID_AC);
    SendMessageW(hAc, WM_SETFONT, (WPARAM)hFontCode, TRUE);
    darkScroll(hAc);
    editColors();
    enableButtons();
    layout();
    setTitle();
    status(L"%ls", T(S_NOPROJ));
}

/* 설명서 · 자동완성 목록이 있는 곳: 설치본 = bin\..\editor\native · 개발 중 = 저장소의 editor\native */
static void findNatDir(void) {
    const wchar_t *cand[] = {L"%ls\\..\\editor\\native", L"%ls\\editor\\native", L"%ls\\..\\..\\editor\\native", NULL};
    for (int i = 0; cand[i]; i++) {
        wchar_t p[MAX_PATH], f[MAX_PATH];
        _snwprintf(p, MAX_PATH, cand[i], BINDIR);
        p[MAX_PATH - 1] = 0;
        if (dirExists(p) && GetFullPathNameW(p, MAX_PATH, f, NULL)) {
            wcscpy(NATDIR, f);
            return;
        }
    }
    NATDIR[0] = 0;
}

/* 휠 스크롤: RichEdit 의 부드러운 스크롤 (관성처럼 미끄러짐) 을 쓰지 않고 그 자리에서 줄 단위로 바로 옮김
 *   delta > 0 = 위 (세로) · 왼쪽 (Shift+휠) · hw = 가로 휠 (delta > 0 = 오른쪽) */
static void wheelScroll(HWND h, int horiz, int delta, int hw) {
    static int acc[2][2];
    int *a = &acc[h == hLog][horiz ? 1 : 0];
    if ((*a > 0 && delta < 0) || (*a < 0 && delta > 0)) *a = 0; /* 방향이 바뀌면 남은 양은 버림 */
    *a += delta;
    UINT per = 3;
    SystemParametersInfoW(horiz ? SPI_GETWHEELSCROLLCHARS : SPI_GETWHEELSCROLLLINES, 0, &per, 0);
    if (per == WHEEL_PAGESCROLL || per > 100) per = 20;
    if (!per) return;
    int n = *a * (int)per / WHEEL_DELTA;
    if (!n) return; /* 터치패드의 작은 delta 는 모아서 */
    *a -= n * WHEEL_DELTA / (int)per;
    if (horiz) SendMessageW(h, EM_LINESCROLL, (WPARAM)(hw ? n : -n), 0);
    else SendMessageW(h, EM_LINESCROLL, 0, (LPARAM)-n);
    if (h == hEdit && hGut) InvalidateRect(hGut, NULL, FALSE);
}

/* 자동 들여쓰기 (웹 판과 같음): Enter = 윗줄의 들여쓰기를 따라감 · '{' 로 끝나면 빈칸 4개 더 · '{|}' 사이면 세 줄로
 *   벌리고 가운데에 커서
 *   줄 첫머리 (앞이 빈칸뿐) 에서 '}' 를 치면 빈칸 4개 (또는 탭 하나) 를 지움 · 모두 되돌리기 (Ctrl+Z) 로 한 번에 되돌림 */
static wchar_t *lineBefore(int *ls, int *pos) { /* 커서가 있는 줄의 처음부터 커서까지 */
    CHARRANGE cr;
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (cr.cpMin != cr.cpMax) return NULL;
    int ln = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax);
    *ls = (int)SendMessageW(hEdit, EM_LINEINDEX, ln, 0);
    *pos = cr.cpMax;
    int n = *pos - *ls;
    if (n < 0 || n > 4000) return NULL;
    wchar_t *t = malloc((n + 1) * sizeof(wchar_t));
    TEXTRANGEW tr = {{*ls, *pos}, t};
    int got = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
    t[got > 0 ? got : 0] = 0;
    return t;
}

static int autoIndentEnter(void) {
    if (CURD < 0 || DOCS[CURD].ro || DOCS[CURD].kind) return 0;
    int ls, pos;
    wchar_t *t = lineBefore(&ls, &pos);
    if (!t) return 0;
    int ni = 0;
    while (t[ni] == L' ' || t[ni] == L'\t') ni++;
    int e = (int)wcslen(t);
    while (e > 0 && (t[e - 1] == L' ' || t[e - 1] == L'\t')) e--;
    int open = e > 0 && t[e - 1] == L'{';
    wchar_t after[64] = L"";
    {
        TEXTRANGEW tr = {{pos, pos + 63}, after};
        int g = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
        after[g > 0 ? g : 0] = 0;
    }
    int sp = 0;
    while (after[sp] == L' ' || after[sp] == L'\t') sp++;
    int closeNext = open && after[sp] == L'}';
    wchar_t *ins = malloc((2 * ni + 16) * sizeof(wchar_t));
    int o = 0;
    ins[o++] = L'\r';
    for (int i = 0; i < ni; i++) ins[o++] = t[i];
    if (open)
        for (int i = 0; i < 4; i++) ins[o++] = L' ';
    int caret = o;
    if (closeNext) {
        ins[o++] = L'\r';
        for (int i = 0; i < ni; i++) ins[o++] = t[i];
    }
    ins[o] = 0;
    /* '}' 앞 빈칸은 지우고 다시 맞춤 */
    if (closeNext && sp) {
        CHARRANGE r = {pos, pos + sp};
        SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&r);
    }
    SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)ins);
    if (closeNext) {
        CHARRANGE c = {pos + caret, pos + caret};
        SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c);
    }
    SendMessageW(hEdit, EM_SCROLLCARET, 0, 0);
    free(ins);
    free(t);
    return 1;
}

static int autoDedent(void) {
    if (CURD < 0 || DOCS[CURD].ro || DOCS[CURD].kind) return 0;
    int ls, pos;
    wchar_t *t = lineBefore(&ls, &pos);
    if (!t) return 0;
    int n = (int)wcslen(t), ok = n > 0;
    for (int i = 0; i < n; i++)
        if (t[i] != L' ' && t[i] != L'\t') ok = 0;
    int cut = 0;
    if (ok) {
        if (t[n - 1] == L'\t') cut = 1;
        else
            while (cut < 4 && cut < n && t[n - 1 - cut] == L' ') cut++;
    }
    free(t);
    if (!ok || !cut) return 0;
    CHARRANGE r = {pos - cut, pos};
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&r);
    SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"}");
    acClose();
    return 1;
}

/* 메시지 하나 처리 (메인 루프 · 시험의 키 입력이 같은 길을 탐) */
static void handleMsg(MSG *m) {
    if (hFind && IsDialogMessageW(hFind, m)) return;
    if (plKeyHook(m)) return; /* 플러그인 키 훅 (API 2) */
    if (plKeyMsg(m)) return; /* 플러그인 단축키 */
    if (cvKeyFirst(m)) return; /* OS 공통 창이 Ctrl · Alt 조합을 먹음 (JDH_EAT) */
    if (m->message == WM_KEYDOWN) {
        int ctrl = GetKeyState(VK_CONTROL) < 0;
        if (acOpen() && m->hwnd == hEdit) {
            int k = (int)SendMessageW(hAc, LB_GETCURSEL, 0, 0);
            if (m->wParam == VK_DOWN) {
                SendMessageW(hAc, LB_SETCURSEL, k + 1 < nAcShown ? k + 1 : k, 0);
                SendMessageW(hMain, WM_COMMAND, MAKEWPARAM(ID_AC, LBN_SELCHANGE), 0);
                return;
            }
            if (m->wParam == VK_UP) {
                SendMessageW(hAc, LB_SETCURSEL, k > 0 ? k - 1 : 0, 0);
                SendMessageW(hMain, WM_COMMAND, MAKEWPARAM(ID_AC, LBN_SELCHANGE), 0);
                return;
            }
            if (m->wParam == VK_RETURN || m->wParam == VK_TAB) {
                acAccept();
                return;
            }
            if (m->wParam == VK_ESCAPE) {
                acClose();
                return;
            }
            /* 자리를 옮기면 닫음 */
            if (m->wParam == VK_LEFT || m->wParam == VK_RIGHT || m->wParam == VK_HOME || m->wParam == VK_END ||
                m->wParam == VK_PRIOR || m->wParam == VK_NEXT)
                acClose();
        }
        if (m->wParam == VK_F5) {
            cmdRun();
            return;
        }
        if (DBGPAUSE && m->wParam == VK_F8) {
            dbgGo("run");
            return;
        }
        if (DBGPAUSE && m->wParam == VK_F10) {
            dbgGo("over");
            return;
        }
        if (DBGPAUSE && m->wParam == VK_F11) {
            dbgGo(GetKeyState(VK_SHIFT) < 0 ? "out" : "into");
            return;
        }
        if (m->wParam == VK_F7) {
            runJdhCmd(L"check", L"jdh check");
            return;
        }
        if (m->wParam == VK_F11 && !DBGPAUSE) {
            fullToggle();
            return;
        } /* 보기 → 전체 화면 */
        { /* 메뉴 막대의 단축키 */
            int sh = GetKeyState(VK_SHIFT) < 0, ed = m->hwnd == hEdit;
            if (ctrl && !sh && m->wParam == 'N') {
                if (PROJ[0]) {
                    MENUPATH[0] = 0;
                    cmdNewFile(0);
                    edFocus();
                }
                return;
            }
            if (ctrl && sh && m->wParam == 'N') {
                newProjMenu();
                return;
            }
            if (ctrl && sh && m->wParam == 'T') {
                reopenClosed();
                return;
            }
            if (ctrl && sh && m->wParam == 'V') {
                cmdClip();
                return;
            }
            if (ctrl && !sh && m->wParam == 'G') {
                cmdGoto();
                return;
            }
            if (ctrl && (m->wParam == VK_OEM_PLUS || m->wParam == VK_ADD)) {
                zoomSet(ZOOM + 10);
                return;
            }
            if (ctrl && (m->wParam == VK_OEM_MINUS || m->wParam == VK_SUBTRACT)) {
                zoomSet(ZOOM - 10);
                return;
            }
            if (ctrl && (m->wParam == '0' || m->wParam == VK_NUMPAD0)) {
                zoomSet(100);
                return;
            }
            if (ed && ctrl && !sh && m->wParam == 'D') {
                edDup();
                return;
            }
            if (ed && ctrl && sh && m->wParam == 'K') {
                edDelLines();
                return;
            }
            if (ed && ctrl && (m->wParam == VK_OEM_2 || m->wParam == VK_DIVIDE)) {
                edComment();
                return;
            }
            if (ed && !ctrl && m->wParam == VK_TAB) { /* Shift+Tab = 내어쓰기 · 여러 줄을 고른 Tab = 들여쓰기 */
                if (sh) {
                    edEachLine(2, NULL);
                    return;
                }
                CHARRANGE cr;
                SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
                if (cr.cpMax > cr.cpMin && edLine(cr.cpMin) != edLine(cr.cpMax)) {
                    edEachLine(1, NULL);
                    return;
                }
            }
        }
        if (ctrl && m->wParam == 'S') {
            saveUser(-1);
            return;
        }
        if (ctrl && m->wParam == 'O') {
            cmdOpen();
            return;
        }
        if (ctrl && m->wParam == 'F') {
            cmdFind(0);
            return;
        }
        if (ctrl && m->wParam == 'H') {
            cmdFind(1);
            return;
        }
        if (ctrl && m->wParam == 'W') {
            closeDoc(CURD);
            return;
        }
        if (ctrl && m->wParam == VK_SPACE && m->hwnd == hEdit) {
            acManual();
            return;
        }
        if (m->wParam == VK_F3 && frWhat[0]) {
            findNext(GetKeyState(VK_SHIFT) < 0 ? 0 : FR_DOWN);
            return;
        }
        if (ctrl && m->wParam == VK_TAB && NDOCS > 1) {
            int nx = (CURD + (GetKeyState(VK_SHIFT) < 0 ? NDOCS - 1 : 1)) % NDOCS;
            docStash();
            docShow(nx);
            return;
        }
        /* 탭 = 빈칸 4개 */
        if (m->wParam == VK_TAB && m->hwnd == hEdit && !ctrl) {
            SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"    ");
            return;
        }
        /* 자동 들여쓰기 */
        if (m->wParam == VK_RETURN && m->hwnd == hEdit && !ctrl && GetKeyState(VK_SHIFT) >= 0 && autoIndentEnter())
            return;
    }
    /* Alt+F · E · V = 메뉴 · Alt+↑↓ = 줄 옮기기 · Alt+1 · 4 = 프로젝트 창 · 로그 */
    if (m->message == WM_SYSKEYDOWN && !(m->lParam & (1 << 30))) {
        WPARAM k = m->wParam;
        if (k == 'F' || k == 'E' || k == 'V') {
            if (!HIDEP[JDH_PANE_TOOLBAR] && IsWindowVisible(hBtn[B_MFILE])) mbarOpen(k == 'F' ? 0 : k == 'E' ? 1 : 2);
            return;
        }
        if (k == 'S') {
            if (CURD >= 0) saveUser(CURD);
            return;
        } /* 지금 파일만 저장 (Ctrl+S = 모두) */
        if (k == '1') {
            mbarCmd(ID_V_PROJ);
            return;
        }
        if (k == '4') {
            mbarCmd(ID_V_LOG);
            return;
        }
    }
    if (m->message == WM_SYSKEYDOWN && m->hwnd == hEdit && (m->wParam == VK_UP || m->wParam == VK_DOWN)) {
        edMove(m->wParam == VK_UP ? -1 : 1);
        return;
    }
    if (m->message == WM_SYSCHAR && m->hwnd == hEdit) return; /* Alt+글자의 삑 소리 없음 */
    /* Ctrl+휠 = 글자 크기 (RichEdit 자체 확대 대신) */
    if (m->message == WM_MOUSEWHEEL && m->hwnd == hEdit && (GET_KEYSTATE_WPARAM(m->wParam) & MK_CONTROL)) {
        zoomSet(ZOOM + (GET_WHEEL_DELTA_WPARAM(m->wParam) > 0 ? 10 : -10));
        return;
    }
    /* Insert = 덮어쓰기 모드 켜기 — 쓰지 않음 (중간에 친 글자가 뒤 글자를 지우던 것) */
    if (m->message == WM_KEYDOWN && m->hwnd == hEdit && m->wParam == VK_INSERT && GetKeyState(VK_SHIFT) >= 0 &&
        GetKeyState(VK_CONTROL) >= 0)
        return;
    if (m->message == WM_CHAR && m->hwnd == hEdit &&
        TDOC) { /* 어떤 길로든 덮어쓰기 모드가 켜져 있으면 끔 (끼워 넣기만) */
        ITextSelection *ts = NULL;
        if (TDOC->lpVtbl->GetSelection(TDOC, &ts) == S_OK && ts) {
            long fl = 0;
            if (ts->lpVtbl->GetFlags(ts, &fl) == S_OK && (fl & tomSelOvertype))
                ts->lpVtbl->SetFlags(ts, fl & ~tomSelOvertype);
            ts->lpVtbl->Release(ts);
        }
    }
    if (m->message == WM_CHAR && m->hwnd == hEdit && m->wParam == L' ' && GetKeyState(VK_CONTROL) < 0) return;
    /* Ctrl+Space 의 빈칸은 넣지 않음 */
    if (m->message == WM_CHAR && m->hwnd == hEdit && m->wParam == L'}' && autoDedent())
        return; /* 줄 첫머리의 '}' 는 한 단계 내어씀 */
    /* 붙여 넣기는 글자만 */
    if (m->message == WM_KEYDOWN && m->hwnd == hEdit &&
        ((GetKeyState(VK_CONTROL) < 0 && m->wParam == 'V') || (GetKeyState(VK_SHIFT) < 0 && m->wParam == VK_INSERT))) {
        SendMessageW(hEdit, EM_PASTESPECIAL, CF_UNICODETEXT, 0);
        return;
    }
    if ((m->message == WM_LBUTTONDOWN || m->message == WM_MOUSEWHEEL) && m->hwnd != hAc) acClose();
    if ((m->message == WM_MOUSEWHEEL || m->message == WM_MOUSEHWHEEL) && (m->hwnd == hEdit || m->hwnd == hLog) &&
        !(GET_KEYSTATE_WPARAM(m->wParam) & MK_CONTROL)) {
        int hw = m->message == WM_MOUSEHWHEEL, sh = !hw && (GET_KEYSTATE_WPARAM(m->wParam) & MK_SHIFT);
        wheelScroll(m->hwnd, hw || sh, GET_WHEEL_DELTA_WPARAM(m->wParam), hw);
        return;
    }
    TranslateMessage(m);
    DispatchMessageW(m);
    if (m->message == WM_LBUTTONDOWN && m->hwnd == hEdit) acClose();
    if (m->message == WM_CHAR && m->hwnd == hEdit) acAfterChar((wchar_t)m->wParam);
    if (m->message == WM_KEYDOWN && m->hwnd == hEdit && (m->wParam == VK_BACK || m->wParam == VK_DELETE)) acRefilter();
    if (m->message == WM_LBUTTONDBLCLK && m->hwnd == hLog) {
        CHARRANGE cr;
        SendMessageW(hLog, EM_EXGETSEL, 0, (LPARAM)&cr);
        logJump((int)SendMessageW(hLog, EM_EXLINEFROMCHAR, 0, cr.cpMin));
    }
}

/* 탐색기의 파일 아이콘 등록 (installer/jdh.iss 의 [Registry] 와 같은 내용): 업데이트는 파일만 바꾸고 설치 프로그램을
 *   거치지 않으므로, 나중 버전에서 생긴 종류 (js · json · yml · txt …) 가 등록되지 않던 것을 Dev. 가 켜질 때 채움
 *   .jb · .jbl · .jbs 는 늘 · 나머지는 다른 프로그램이 기본으로 잡고 있지 않을 때만 · 이미 같으면 쓰지 않음 */
/* HKCU\Software\Classes\<sub> — 바꿨으면 1 */
static int regStr(const wchar_t *sub, const wchar_t *name, const wchar_t *val) {
    wchar_t p[200], cur[MAX_PATH * 2 + 32] = L"";
    DWORD sz = sizeof cur - sizeof(wchar_t), ty = 0;
    HKEY k;
    _snwprintf(p, 200, L"Software\\Classes\\%ls", sub);
    p[199] = 0;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, p, 0, NULL, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, NULL, &k, NULL)) return 0;
    int ch = RegQueryValueExW(k, name, NULL, &ty, (BYTE *)cur, &sz) || ty != REG_SZ || wcscmp(cur, val);
    if (ch) RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)val, (DWORD)((wcslen(val) + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
    return ch;
}

/* 다른 프로그램이 잡고 있나 (지워진 프로그램의 남은 이름은 세지 않음) */
static int regOwned(HKEY root, const wchar_t *sub, const wchar_t *name) {
    HKEY k, q;
    wchar_t v[260] = L"", u[340];
    DWORD sz = sizeof v - sizeof(wchar_t);
    if (RegOpenKeyExW(root, sub, 0, KEY_QUERY_VALUE, &k)) return 0;
    if (RegQueryValueExW(k, name, NULL, NULL, (BYTE *)v, &sz)) v[0] = 0;
    RegCloseKey(k);
    if (!v[0] || !wcsncmp(v, L"JawBreaker.", 11) ||
        (RegOpenKeyExW(HKEY_CLASSES_ROOT, v, 0, KEY_QUERY_VALUE, &q) &&
         (_snwprintf(u, 340, L"Software\\Classes\\%ls", v),
          RegOpenKeyExW(HKEY_CURRENT_USER, u, 0, KEY_QUERY_VALUE, &q))))
        return 0;
    RegCloseKey(q);
    return 1;
}

static void regIcons(const wchar_t *root) { /* root = 설치 폴더 */

    static const struct {
        const wchar_t *id, *desc, *ico, *ext;
        int own;
    } T_[] = {{L"JawBreaker.Jb", L"JawBreaker 코드", L"jb", L".jb.jbl", 1},
              {L"JawBreaker.Jbs", L"JawBreaker 프로젝트", L"jbs", L".jbs", 1},
              {L"JawBreaker.C", L"C 코드", L"c", L".c.h", 0},
              {L"JawBreaker.Cpp", L"C++ 코드", L"cpp", L".cpp.cc.cxx.hpp", 0},
              {L"JawBreaker.Js", L"JavaScript 코드", L"js", L".js.mjs", 0},
              {L"JawBreaker.Json", L"JSON · YAML 파일", L"json", L".json.yml.yaml", 0},
              {L"JawBreaker.Text", L"글 파일", L"file", L".txt.md.log.csv.ini.cfg.xml", 0}};

    int ch = 0;
    wchar_t s[200], v[MAX_PATH * 2 + 32];
    for (int i = 0; i < (int)(sizeof T_ / sizeof T_[0]); i++) {
        _snwprintf(v, MAX_PATH * 2, L"%ls\\bin\\icons\\%ls.ico", root, T_[i].ico);
        if (GetFileAttributesW(v) == INVALID_FILE_ATTRIBUTES) continue;
        ch |= regStr(T_[i].id, NULL, T_[i].desc);
        _snwprintf(s, 200, L"%ls\\DefaultIcon", T_[i].id);
        ch |= regStr(s, NULL, v);
        _snwprintf(s, 200, L"%ls\\shell\\open\\command", T_[i].id);
        _snwprintf(v, MAX_PATH * 2, L"\"%ls\\bin\\jbdev.exe\" \"%%1\"", root);
        ch |= regStr(s, NULL, v);
        for (const wchar_t *e = T_[i].ext; e;) {
            const wchar_t *n = wcschr(e + 1, L'.');
            wchar_t x[16];
            size_t L = n ? (size_t)(n - e) : wcslen(e);
            wcsncpy(x, e, L);
            x[L] = 0;
            e = n;
            _snwprintf(s, 200, L"%ls\\OpenWithProgids", x);
            ch |= regStr(s, T_[i].id, L"");
            _snwprintf(s, 200, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\%ls\\UserChoice", x);
            if (T_[i].own ||
                (!regOwned(HKEY_CLASSES_ROOT, x, NULL) && !regOwned(HKEY_CURRENT_USER, s, L"ProgId") &&
                 (_snwprintf(s, 200, L"Software\\Classes\\%ls", x), !regOwned(HKEY_CURRENT_USER, s, NULL))))
                ch |= regStr(x, NULL, T_[i].id);
        }
    }
    if (ch) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL); /* 탐색기가 바로 다시 그리게 */
}

/* Windows 「앱」 목록의 버전 · 이름을 지금 것으로 (jdh update 로 올리면 설치 때 적힌 값이 남아 있으므로 · 설치
 * 프로그램이 만든 열쇠가 있을 때만) */
static void regSync(void) {
    HKEY k;
    if (RegOpenKeyExW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{6B1E6C0E-5E0B-4B1B-9C0E-4A44483D4831}_is1", 0,
            KEY_QUERY_VALUE | KEY_SET_VALUE, &k))
        return;
    wchar_t nm[64];
    _snwprintf(nm, 64, L"%ls", JDH_WIDEN(JDH_PRODUCT));
    nm[63] = 0; /* 이름만 (버전은 DisplayVersion 칸) */
    const wchar_t *names[2] = {L"DisplayVersion", L"DisplayName"}, *vals[2] = {JDH_VER_W, nm};
    for (int i = 0; i < 2; i++) {
        wchar_t cur[128] = L"";
        DWORD sz = sizeof cur, ty = 0;
        if (RegQueryValueExW(k, names[i], NULL, &ty, (BYTE *)cur, &sz) || wcscmp(cur, vals[i]))
            RegSetValueExW(k, names[i], 0, REG_SZ, (const BYTE *)vals[i],
                           (DWORD)((wcslen(vals[i]) + 1) * sizeof(wchar_t)));
    }
    /* 설치된 바로 그 Dev. 일 때만 (다른 폴더에 풀어 쓰는 것이 설치본의 아이콘을 가로채지 않게) */
    wchar_t root[MAX_PATH] = L"";
    DWORD rs = sizeof root - sizeof(wchar_t);
    if (RegQueryValueExW(k, L"InstallLocation", NULL, NULL, (BYTE *)root, &rs)) root[0] = 0;
    size_t rl = wcslen(root);
    while (rl && root[rl - 1] == L'\\') root[--rl] = 0;
    if (rl && !_wcsnicmp(BINDIR, root, rl) && !_wcsicmp(BINDIR + rl, L"\\bin")) regIcons(root);
    RegCloseKey(k);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cl, int show) {
    (void)hp;
    (void)cl;
    cfgLoad();
    fontsLoadAll();
    pickLang();
    uiLangApply();
    projVolEnv(); /* 프로젝트 볼륨 → Dev. 가 띄우는 게임 (JB_MASTER_VOL) */
    /* 실행 · 검사 · 빌드 (jdh · 실행기) 가 물려받음 */
    {
        wchar_t ev[8];
        if (!GetEnvironmentVariableW(L"JDH_EXPERIMENTAL", ev, 8))
            SetEnvironmentVariableW(L"JDH_EXPERIMENTAL", EXP_ON ? L"1" : L"0");
        else EXP_ON = EXP_SET = ev[0] == L'1';
    }
    wchar_t exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) {
        fail(L"프로그램 위치를 알 수 없습니다.");
        return 1;
    }
    wcscpy(BINDIR, exe);
    {
        wchar_t *sl = wcsrchr(BINDIR, L'\\');
        if (sl) *sl = 0;
    }
    if (!SELFTEST) regSync();
    findNatDir();
    int argc = 0;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const wchar_t *openArg = NULL;
    int noUpdate = 0;
    for (int i = 1; i < argc; i++) {
        if (!wcscmp(argv[i], L"--no-update")) noUpdate = 1;
        else if (!wcscmp(argv[i], L"--no-plugins")) NOPLUG = 1;
        else if (!wcscmp(argv[i], L"--safe")) NOPLUG = SAFE = 1;
        else if (!wcscmp(argv[i], L"--shots") && i + 2 < argc) {
            SELFTEST = SHOTSONLY = 1;
            noUpdate = 1;
            openArg = argv[i + 1];
            wcsncpy(SELFOUT, argv[i + 2], MAX_PATH - 1);
            i += 2;
        } else if (!wcscmp(argv[i], L"--emushot") && i + 2 < argc) {
            SELFTEST = EMUSHOT = 1;
            noUpdate = 1;
            openArg = argv[i + 1];
            wcsncpy(SELFOUT, argv[i + 2], MAX_PATH - 1);
            i += 2;
        }
        /* 시험: 업데이트 창이 저절로 진행 · 끝나면 닫음 (0 = 바꿨음) */
        else if (!wcscmp(argv[i], L"--updshot") && i + 1 < argc) {
            wcsncpy(UPDSHOT, argv[++i], MAX_PATH - 1);
            if (i + 1 < argc && !wcscmp(argv[i + 1], L"repair")) {
                i++;
                UPDREP = 1;
            }
        }
        /* 시험: 파일 하나 열기 그림 */
        else if (!wcscmp(argv[i], L"--soloshot") && i + 2 < argc) {
            SOLOSHOT = 1;
            noUpdate = 1;
            openArg = argv[i + 1];
            wcsncpy(SELFOUT, argv[i + 2], MAX_PATH - 1);
            i += 2;
        } else if (!wcscmp(argv[i], L"--memtest") && i + 3 < argc) {
            SELFTEST = 1;
            noUpdate = 1;
            openArg = argv[i + 1];
            wcsncpy(SELFOUT, argv[i + 2], MAX_PATH - 1);
            MEMTEST = _wtoi(argv[i + 3]);
            i += 3;
        } else if (!wcscmp(argv[i], L"--selftest") && i + 2 < argc) {
            SELFTEST = 1;
            noUpdate = 1;
            openArg = argv[i + 1];
            wcsncpy(SELFOUT, argv[i + 2], MAX_PATH - 1);
            i += 2;
        } else openArg = argv[i];
    }
    if (UPDSHOT[0]) return (UPDREP ? updWindow("", 1) == 1 : checkUpdate(BINDIR)) ? 0 : 1;
    /* 새 버전 확인 — 업데이트했으면 (이 파일도 바뀌었을 수 있으니) 새 jbdev.exe 로 다시 시작 */
    if (!noUpdate && checkUpdate(BINDIR)) {
        static wchar_t again[MAX_PATH + 32];
        _snwprintf(again, MAX_PATH + 32, L"\"%ls\" --no-update", exe);
        again[MAX_PATH + 31] = 0;
        STARTUPINFOW s2;
        PROCESS_INFORMATION p2;
        ZeroMemory(&s2, sizeof s2);
        s2.cb = sizeof s2;
        ZeroMemory(&p2, sizeof p2);
        if (CreateProcessW(exe, again, NULL, NULL, FALSE, 0, NULL, NULL, &s2, &p2)) {
            CloseHandle(p2.hThread);
            CloseHandle(p2.hProcess);
            return 0;
        }
    }
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (NATDIR[0]) {
        findDocs();
        acLoad();
    }
    createUI(hi);
    ShowWindow(hMain, SELFTEST ? SW_SHOWNORMAL : show);
    UpdateWindow(hMain);
    treeReload();
    envSnap(); /* 컴파일러 환경 변수 (플러그인이 바꿔도 자식을 띄울 때 되돌림) */
    {
        int pre = 0;
        for (int i = 1; i < argc; i++)
            if (argv[i][0] != L'-') {
                DWORD fa = GetFileAttributesW(argv[i]);
                if (fa != INVALID_FILE_ATTRIBUTES && !(fa & FILE_ATTRIBUTE_DIRECTORY)) pre = 1;
            }
        if (!pre || SELFTEST) plLoadAll();
    } /* 플러그인 (설정 창에서 켠 것) · 파일 하나만 연 순정 편집기는 플러그인 없이 */
    /* 자동 저장 · 앰비언트 음악 */
    if (!SELFTEST) {
        autosaveArm();
        dirsyncArm();
    }
    if (AMBON && !SELFTEST) {
        if (!ambPlay()) AMBON = 0;
    }
    if (envGuard()) logLine(L"⚠ 플러그인이 컴파일러 설정 (%ls) 을 바꾸려 해 되돌렸습니다", ENVBAD);
    if (SELFTEST && openArg) { /* 시험: 시작 창 그림 (최근 목록에 이 프로젝트) */
        wchar_t full[MAX_PATH];
        if (GetFullPathNameW(openArg, MAX_PATH, full, NULL)) recentAdd(full);
        showWelcome(1);
        MSG pm;
        DWORD t0 = GetTickCount();
        while (GetTickCount() - t0 < 500) {
            while (PeekMessageW(&pm, NULL, 0, 0, PM_REMOVE)) {
                TranslateMessage(&pm);
                DispatchMessageW(&pm);
            }
            Sleep(20);
        }
        wchar_t sp[MAX_PATH + 16];
        _snwprintf(sp, MAX_PATH + 16, L"%ls-welcome.bmp", SELFOUT);
        sp[MAX_PATH + 15] = 0;
        saveShot(sp);
    }
    /* 파일 하나 = 순정 편집기 (프로젝트 없이) */
    if (openArg && !SELFTEST) {
        DWORD fa = GetFileAttributesW(openArg);
        if (fa != INVALID_FILE_ATTRIBUTES && !(fa & FILE_ATTRIBUTE_DIRECTORY)) SOLO = 1;
    }
    if (SOLO) {
        wchar_t full[MAX_PATH];
        if (!GetFullPathNameW(openArg, MAX_PATH, full, NULL)) wcsncpy(full, openArg, MAX_PATH - 1);
        EXPL = 0;
        LOGV = 0;
        HIDEP[JDH_PANE_STRIP] = 1;
        showWelcome(0);
        if (openFile(full, 0) < 0) {
            DestroyWindow(hMain);
            return 1;
        }
        layout();
        setTitle();
        enableButtons();
        if (SOLOSHOT) {
            stPump(900);
            wchar_t sp[MAX_PATH + 16];
            _snwprintf(sp, MAX_PATH + 16, L"%ls.bmp", SELFOUT);
            sp[MAX_PATH + 15] = 0;
            saveShot(sp);
            DestroyWindow(hMain);
            return 0;
        }
    }
    /* 0.9.5a: 지난 프로젝트를 다시 열지 않고 늘 시작 창부터 — 프로젝트를 주고 열었을 때 (jdh open · 더블클릭 · 시험)
     * 만 바로 엶 */
    else if (openArg)
        openProject(openArg);
    if (!PROJ[0] && !SOLO) showWelcome(1);
    if (EMUSHOT) {
        if (!PROJ[0]) {
            DestroyWindow(hMain);
            return 2;
        }
        emuShot();
        return 0;
    }
    if (MEMTEST) {
        if (!PROJ[0]) {
            DestroyWindow(hMain);
            return 2;
        }
        memTest(MEMTEST);
        DestroyWindow(hMain);
        plStopAll();
        return 0;
    }
    if (SELFTEST) {
        if (!PROJ[0]) {
            DestroyWindow(hMain);
            return 2;
        }
        logLine(L"[selftest] natdir=%ls docs=%d ac=%d", NATDIR, NDOC, NACI);
        logLine(L"[selftest] plugins loaded=%d cmds=%d panels=%d", NPLOAD, NPLC, NPLP);
        logLine(L"[selftest] cv windows=%d", NCVW);
        selftestNext();
    }
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0)) handleMsg(&m);
    plStopAll();
    ambClose();
    LocalFree(argv);
    return 0;
}
