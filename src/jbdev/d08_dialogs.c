/* d08_dialogs.c — 단추 · 메뉴 · 작은 창 · 새 파일 · 이름 바꾸기 · 지우기
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 단추 · 메뉴 · 창 (어두운 모양 · 직접 그림) ================= */
/* 단추 모양 (GWLP_USERDATA): 0 보통 · 1 주 (그라데이션) · 2 글자만 · 3 고르기 (꺼짐) · 4 고르기 (켜짐) */
/* CHK = 체크박스 (네모 + 글자 · 누르면 바뀜) */
enum {
    BS_J_PLAIN,
    BS_J_PRIMARY,
    BS_J_GHOST,
    BS_J_SEGOFF,
    BS_J_SEGON,
    BS_J_ICON,
    BS_J_WIDGET,
    BS_J_CHKOFF,
    BS_J_CHKON,
    BS_J_MBAR
}; /* MBAR = 메뉴 막대 (파일 · 편집 · 보기 · 설정) */

#define BS_J_ONBG 0x100 /* 편집기 색 바탕 위 (시작 창 오른쪽) */
static int mbarIsOpen(HWND b);

static void drawBtn(DRAWITEMSTRUCT *d) {
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    int w = r.right - r.left, h = r.bottom - r.top;
    int sv = (int)GetWindowLongPtrW(d->hwndItem, GWLP_USERDATA), st = sv & 0xff,
        dis = (d->itemState & ODS_DISABLED) != 0, dn = (d->itemState & ODS_SELECTED) != 0;
    COLORREF under = (sv & BS_J_ONBG) ? TH.bg : TH.panel;
    fillRect(dc, 0, 0, w, h, under);
    int rad = SC(6);
    if (st == BS_J_PRIMARY) roundRect(dc, 0, 0, w, h, rad, dn ? TH.accent2 : TH.deep, dn ? TH.accent2 : TH.deep);
    else if (st == BS_J_PLAIN || st == BS_J_SEGOFF) roundRect(dc, 0, 0, w, h, rad, dn ? TH.accent2 : under, TH.deep);
    else if (st == BS_J_SEGON) roundRect(dc, 0, 0, w, h, rad, TH.accent2, TH.accent);
    else if (st == BS_J_MBAR) {
        if (dn || mbarIsOpen(d->hwndItem)) roundRect(dc, 0, 0, w, h, rad, TH.accent2, TH.accent2);
    } else if (dn) roundRect(dc, 0, 0, w, h, rad, TH.accent2, TH.accent2);
    wchar_t t[160];
    GetWindowTextW(d->hwndItem, t, 160);
    COLORREF tc = st == BS_J_GHOST ? TH.dim : TH.text;
    if (st == BS_J_PRIMARY) tc = RGB(255, 255, 255);
    if (dis) tc = mix(TH.panel, TH.text, 80);
    if (st == BS_J_CHKOFF || st == BS_J_CHKON) { /* 체크박스: 왼쪽 네모 (켜면 강조색 + ✓) · 글자는 왼쪽 맞춤 */
        int bx = SC(2), bs = SC(16), by = (h - bs) / 2;
        roundRect(dc, bx, by, bs, bs, SC(4), st == BS_J_CHKON ? TH.accent : under,
                  st == BS_J_CHKON ? TH.accent : TH.deep);
        if (st == BS_J_CHKON) {
            POINT ck[] = {{bx + SC(4), by + SC(8)}, {bx + SC(7), by + SC(11)}, {bx + SC(12), by + SC(5)}};
            HPEN pn = CreatePen(PS_SOLID, SC(2), RGB(255, 255, 255));
            HGDIOBJ op = SelectObject(dc, pn);
            Polyline(dc, ck, 3);
            SelectObject(dc, op);
            DeleteObject(pn);
        }
        textAt(dc, hFontUI, tc, bx + bs + SC(8), 0, w - bs - SC(10), h, t,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (d->itemState & ODS_FOCUS) {
            RECT f = {bx + bs + SC(4), SC(2), w - SC(1), h - SC(2)};
            DrawFocusRect(dc, &f);
        }
    } else if (st == BS_J_ICON) textAt(dc, hFontIcon, tc, 0, 0, w, h, t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    else if (st == BS_J_WIDGET) { /* 프로젝트 위젯: 머리글자 네모 · 이름 · ⌄ */ int sq = SC(20), y0 = (h - sq) / 2;
        if (!projIconDraw(dc, PROJ, SC(6), y0, sq)) { /* 프로젝트 아이콘 · 없으면 머리글자 */
            roundRect(dc, SC(6), y0, sq, sq, SC(5), TH.accent2, TH.accent2);
            wchar_t ini[3] = {t[0] ? (wchar_t)towupper(t[0]) : L'?', t[0] && t[1] ? (wchar_t)towupper(t[1]) : 0, 0};
            textAt(dc, hFontSmall, TH.text, SC(6), y0, sq, sq, ini, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        textAt(dc, hFontBold, tc, SC(6) + sq + SC(8), 0, w - sq - SC(34), h, t,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        textAt(dc, hFontSmall, TH.dim, 0, 0, w - SC(8), h, L"⌄", DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    } else textAt(dc, hFontUI, tc, 0, 0, w, h, t, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static HWND mkBtn(HWND parent, int id, const wchar_t *text, int style) {
    HWND b = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 10, 10,
                             parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SetWindowLongPtrW(b, GWLP_USERDATA, style);
    SendMessageW(b, WM_SETFONT, (WPARAM)hFontBold, TRUE);
    return b;
}

/* 메뉴 (☰ · 탐색기 오른쪽 단추) — 어두운 바탕 · 아이콘 · 단축키 */
typedef struct {
    wchar_t icon[8], text[160], hint[24];
    int check, sep, sub;
} MItem;

static MItem MIT[96];
static int NMIT;

static void menuAdd(HMENU m, int id, const wchar_t *icon, const wchar_t *text, const wchar_t *hint, int check) {
    if (NMIT >= 96) return;
    MItem *it = &MIT[NMIT++];
    ZeroMemory(it, sizeof *it);
    wcsncpy(it->icon, icon ? icon : L"", 7);
    wcsncpy(it->text, text, 159);
    wcsncpy(it->hint, hint ? hint : L"", 23);
    it->check = check;
    AppendMenuW(m, MF_OWNERDRAW, id, (LPCWSTR)it);
}

static void menuSep(HMENU m) {
    if (NMIT >= 96) return;
    MItem *it = &MIT[NMIT++];
    ZeroMemory(it, sizeof *it);
    it->sep = 1;
    AppendMenuW(m, MF_OWNERDRAW | MF_DISABLED, 0, (LPCWSTR)it);
}

static HMENU menuNew(void) {
    NMIT = 0;
    HMENU m = CreatePopupMenu();
    MENUINFO mi;
    ZeroMemory(&mi, sizeof mi);
    mi.cbSize = sizeof mi;
    mi.fMask = MIM_BACKGROUND;
    mi.hbrBack = brPanel;
    SetMenuInfo(m, &mi);
    return m;
}

static void menuMeasure(MEASUREITEMSTRUCT *m) {
    MItem *it = (MItem *)m->itemData;
    if (!it) return;
    if (it->sep) {
        m->itemWidth = SC(10);
        m->itemHeight = SC(11);
        return;
    }
    HDC dc = GetDC(hMain);
    int w = textW(dc, hFontUI, it->text) + (it->hint[0] ? textW(dc, hFontSmall, it->hint) + SC(24) : 0);
    ReleaseDC(hMain, dc);
    m->itemWidth = SC(40) + w + SC(20);
    if ((int)m->itemWidth < SC(220)) m->itemWidth = SC(220);
    m->itemHeight = SC(28);
}

static void menuDraw(DRAWITEMSTRUCT *d) {
    MItem *it = (MItem *)d->itemData;
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    int w = r.right - r.left, h = r.bottom - r.top;
    fillRect(dc, r.left, r.top, w, h, TH.panel);
    if (!it) return;
    if (it->sep) {
        fillRect(dc, r.left + SC(8), r.top + h / 2, w - SC(16), 1, TH.panel2);
        return;
    }
    if (d->itemState & ODS_SELECTED)
        roundRect(dc, r.left + SC(4), r.top + SC(1), w - SC(8), h - SC(2), SC(6), TH.accent2, TH.accent2);
    int dis = (d->itemState & (ODS_GRAYED | ODS_DISABLED)) != 0;
    textAt(dc, hFontIcon, dis ? mix(TH.panel, TH.text, 80) : TH.dim, r.left + SC(8), r.top, SC(24), h, it->icon,
           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    textAt(dc, hFontUI, dis ? mix(TH.panel, TH.text, 80) : TH.text, r.left + SC(40), r.top, w - SC(52), h, it->text,
           DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (it->hint[0])
        textAt(dc, hFontSmall, TH.dim, r.left, r.top, w - SC(12), h, it->hint, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    if (it->check) { /* 아이콘 칸이 비면 왼쪽에, 아니면 단축키 왼쪽에 (겹치지 않게) */
        if (!it->icon[0])
            textAt(dc, hFontBold, TH.accent, r.left + SC(8), r.top, SC(24), h, L"✓",
                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        else {
            int hw = 0;
            if (it->hint[0]) {
                hw = textW(dc, hFontSmall, it->hint) + SC(10);
            }
            textAt(dc, hFontBold, TH.accent, r.left, r.top, w - SC(12) - hw, h, L"✓",
                   DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
    }
    if (it->sub) { /* 하위 메뉴 화살표: 우리 색으로 그리고 시스템 (검은) 화살표는 가림 */
        textAt(dc, hFontBold, dis ? mix(TH.panel, TH.text, 80) : TH.dim, r.left, r.top, w - SC(12), h, L"\u203a",
               DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom);
    }
}

/* ----- 작은 창 (설정 · APK · 이름 입력) ----- */
typedef struct {
    int done, result;
    int (*onCmd)(HWND d, int id, int code);
} DlgCtx;

static LRESULT CALLBACK DlgProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    DlgCtx *c = (DlgCtx *)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (msg) {
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            LONG_PTR k = GetWindowLongPtrW((HWND)lp, GWLP_USERDATA);
            SetBkColor(dc, TH.panel);
            SetTextColor(dc, k == 1 ? TH.dim : k == 2 ? CR_RED : k == 3 ? CR_MINT : TH.text);
            return (LRESULT)brPanel;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC dc = (HDC)wp;
            SetBkColor(dc, TH.bg);
            SetTextColor(dc, TH.text);
            return (LRESULT)brBg;
        }
        case WM_DRAWITEM:
            if (((DRAWITEMSTRUCT *)lp)->CtlType == ODT_BUTTON) {
                drawBtn((DRAWITEMSTRUCT *)lp);
                return TRUE;
            }
            break;
        case WM_ERASEBKGND: {
            RECT r;
            GetClientRect(h, &r);
            FillRect((HDC)wp, &r, brPanel);
            return 1;
        }
        case WM_COMMAND:
            if (c && c->onCmd && c->onCmd(h, LOWORD(wp), HIWORD(wp))) {
                c->done = 1;
                c->result = LOWORD(wp);
                return 0;
            }
            if (c && LOWORD(wp) == IDCANCEL) {
                c->done = 1;
                c->result = IDCANCEL;
            }
            return 0;
        case WM_CLOSE:
            if (c) {
                c->done = 1;
                c->result = IDCANCEL;
            }
            return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static HWND dlgNew(const wchar_t *title, int w, int h, DlgCtx *c) {
    static int reg;
    HINSTANCE hi = GetModuleHandleW(NULL);
    if (!reg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof wc);
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = DlgProc;
        wc.hInstance = hi;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = L"JBDevDlg";
        RegisterClassExW(&wc);
        reg = 1;
    }
    RECT rr = {0, 0, w, h};
    AdjustWindowRectEx(&rr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
    int ww = rr.right - rr.left, hh = rr.bottom - rr.top;
    RECT r;
    GetWindowRect(hMain, &r);
    HWND d = CreateWindowExW(WS_EX_DLGMODALFRAME, L"JBDevDlg", title,
                             WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, r.left + (r.right - r.left - ww) / 2,
                             r.top + (r.bottom - r.top - hh) / 3, ww, hh, hMain, NULL, hi, NULL);
    SetWindowLongPtrW(d, GWLP_USERDATA, (LONG_PTR)c);
    darkTitle(d);
    return d;
}

/* kind: 0 글자 · 1 흐림 · 2 빨강 · 3 민트 */
static HWND dlgLabel(HWND d, int x, int y, int w, int h, const wchar_t *t, int kind) {
    HWND s = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE | SS_NOPREFIX, x, y, w, h, d, NULL,
                             GetModuleHandleW(NULL), NULL);
    SetWindowLongPtrW(s, GWLP_USERDATA, kind);
    SendMessageW(s, WM_SETFONT, (WPARAM)(kind == 1 ? hFontSmall : hFontUI), TRUE);
    return s;
}

static int textH(HFONT f, int w, const wchar_t *t) { /* 너비 w 에서 줄바꿈한 글의 높이 (잘리지 않게 칸 높이를 정함) */
    HDC dc = GetDC(hMain);
    HGDIOBJ o = SelectObject(dc, f);
    RECT r = {0, 0, w, 0};
    DrawTextW(dc, t, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, o);
    ReleaseDC(hMain, dc);
    return r.bottom + SC(2);
}

/* 글 높이에 맞춘 이름표 · 돌려줌 = 높이 */
static int dlgLabelFit(HWND d, int x, int y, int w, int minH, const wchar_t *t, int kind) {
    int h = textH(kind == 1 ? hFontSmall : hFontUI, w, t);
    if (h < minH) h = minH;
    dlgLabel(d, x, y, w, h, t, kind);
    return h;
}

static HWND dlgEdit(HWND d, int id, int x, int y, int w, const wchar_t *t) {
    HWND e = CreateWindowExW(0, L"EDIT", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, x, y, w,
                             SC(30), d, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(e, WM_SETFONT, (WPARAM)hFontUI, TRUE);
    SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(SC(8), SC(8)));
    return e;
}

static HWND dlgCombo(HWND d, int id, int x, int y, int w) {
    HWND c = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, x,
                             y, w, SC(260), d, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)hFontUI, TRUE);
    {
        typedef HRESULT(WINAPI * SetTheme)(HWND, LPCWSTR, LPCWSTR);
        HMODULE m = LoadLibraryW(L"uxtheme.dll");
        SetTheme f = m ? (SetTheme)(void *)GetProcAddress(m, "SetWindowTheme") : NULL;
        if (f) f(c, themeLight() ? L"CFD" : L"DarkMode_CFD", NULL);
    }
    return c;
}

static HWND dlgButton(HWND d, int id, int x, int y, int w, int h, const wchar_t *t, int style) {
    HWND b = mkBtn(d, id, t, style);
    MoveWindow(b, x, y, w, h, FALSE);
    return b;
}

static void dlgFit(HWND d, int ch) { /* 안쪽 높이 = ch */
    RECT cr, wr;
    GetClientRect(d, &cr);
    GetWindowRect(d, &wr);
    SetWindowPos(d, NULL, 0, 0, wr.right - wr.left, (wr.bottom - wr.top) - cr.bottom + ch,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static int dlgRun(HWND d, DlgCtx *c, HWND focus) {
    EnableWindow(hMain, FALSE);
    ShowWindow(d, SW_SHOW);
    if (focus) SetFocus(focus);
    MSG m;
    while (!c->done && GetMessageW(&m, NULL, 0, 0)) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) {
            c->done = 1;
            c->result = IDCANCEL;
            break;
        }
        if (!IsDialogMessageW(d, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    EnableWindow(hMain, TRUE);
    DestroyWindow(d);
    SetForegroundWindow(hMain);
    return c->result;
}

/* ----- 이름 입력 ----- */
static wchar_t *inBuf;

static int inCmd(HWND d, int id, int code) {
    (void)code;
    if (id == IDOK) {
        GetDlgItemTextW(d, ID_IN_EDIT, inBuf, MAX_PATH);
        return 1;
    }
    return 0;
}

static int inputBox(const wchar_t *title, const wchar_t *init, wchar_t *out) {
    DlgCtx c = {0, 0, inCmd};
    int W = SC(440), M = SC(20), LW = SC(64);
    HWND d = dlgNew(title, W, SC(120), &c);
    dlgLabel(d, M, SC(24), LW, SC(20), T(S_NAME), 0);
    HWND ed = dlgEdit(d, ID_IN_EDIT, M + LW, SC(18), W - 2 * M - LW, init);
    dlgButton(d, IDCANCEL, W - M - SC(88) * 2 - SC(8), SC(66), SC(88), SC(30), T(S_CANCELB), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(88), SC(66), SC(88), SC(30), T(S_OKB), BS_J_PRIMARY);
    dlgFit(d, SC(66) + SC(30) + SC(16));
    SendMessageW(ed, EM_SETSEL, 0, -1);
    const wchar_t *dot = wcsrchr(init, L'.');
    if (dot && dot != init) SendMessageW(ed, EM_SETSEL, 0, dot - init);
    inBuf = out;
    out[0] = 0;
    return dlgRun(d, &c, ed) == IDOK && out[0];
}

/* ----- 새 파일 (이름 + 유형) — 유형을 고르면 이름 칸의 확장자가 바뀜 · 확장자 없이 쓰면 고른 유형의 확장자 (웹 판
 * #extype 과 같은 목록) ----- */
static const struct {
    const wchar_t *ext;
    int tr;
    const wchar_t *name;
} FTYPE[] = {{L".jb", -1, L"JawBreaker"}, {L".jbl", S_FT_LIB, NULL},   {L".c", -1, L"C"},
             {L".cpp", -1, L"C++"},       {L".h", S_FT_HDR, NULL},     {L".cs", -1, L"C#"},
             {L".js", -1, L"JavaScript"}, {L".ts", -1, L"TypeScript"}, {L".py", -1, L"Python"},
             {L".php", -1, L"PHP"},       {L".json", -1, L"JSON"},     {L".txt", S_FT_TXT, NULL},
             {L".md", -1, L"Markdown"},   {L".bat", S_FT_BAT, NULL}};

#define NFTYPE ((int)(sizeof FTYPE / sizeof *FTYPE))
static int nfType;

static void nfSetExt(HWND d) {
    wchar_t b[MAX_PATH];
    GetDlgItemTextW(d, ID_IN_EDIT, b, MAX_PATH);
    int k = (int)SendDlgItemMessageW(d, ID_IN_TYPE, CB_GETCURSEL, 0, 0);
    if (k < 0 || k >= NFTYPE) return;
    wchar_t *dot = wcsrchr(b, L'.');
    if (dot && dot != b) *dot = 0;
    if (!b[0]) wcscpy(b, L"new");
    if (wcslen(b) + wcslen(FTYPE[k].ext) < MAX_PATH) wcscat(b, FTYPE[k].ext);
    SetDlgItemTextW(d, ID_IN_EDIT, b);
    dot = wcsrchr(b, L'.');
    SendDlgItemMessageW(d, ID_IN_EDIT, EM_SETSEL, 0, dot ? dot - b : -1);
}

static int nfCmd(HWND d, int id, int code) {
    if (id == ID_IN_TYPE && code == CBN_SELCHANGE) {
        nfSetExt(d);
        SetFocus(GetDlgItem(d, ID_IN_EDIT));
        return 0;
    }
    if (id == IDOK) {
        GetDlgItemTextW(d, ID_IN_EDIT, inBuf, MAX_PATH);
        nfType = (int)SendDlgItemMessageW(d, ID_IN_TYPE, CB_GETCURSEL, 0, 0);
        return 1;
    }
    return 0;
}

static HWND buildNewFile(DlgCtx *c, int def, HWND *edOut) {
    int W = SC(440), M = SC(20), LW = SC(64);
    HWND d = dlgNew(T(S_NEWFILE), W, SC(160), c);
    wchar_t init[64];
    _snwprintf(init, 64, L"new%ls", FTYPE[def].ext);
    init[63] = 0;
    dlgLabel(d, M, SC(24), LW, SC(20), T(S_NAME), 0);
    HWND ed = dlgEdit(d, ID_IN_EDIT, M + LW, SC(18), W - 2 * M - LW, init);
    dlgLabel(d, M, SC(66), LW, SC(20), T(S_FTYPE), 0);
    HWND cb = dlgCombo(d, ID_IN_TYPE, M + LW, SC(60), W - 2 * M - LW);
    for (int i = 0; i < NFTYPE; i++) {
        wchar_t t[128];
        _snwprintf(t, 128, L"%ls (%ls)", FTYPE[i].tr >= 0 ? T(FTYPE[i].tr) : FTYPE[i].name, FTYPE[i].ext);
        t[127] = 0;
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)t);
    }
    SendMessageW(cb, CB_SETCURSEL, def, 0);
    dlgButton(d, IDCANCEL, W - M - SC(88) * 2 - SC(8), SC(108), SC(88), SC(30), T(S_CANCELB), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(88), SC(108), SC(88), SC(30), T(S_OKB), BS_J_PRIMARY);
    dlgFit(d, SC(108) + SC(30) + SC(16));
    SendMessageW(ed, EM_SETSEL, 0, 3);
    if (edOut) *edOut = ed;
    return d;
}

static int newFileBox(int def, wchar_t *out) {
    DlgCtx c = {0, 0, nfCmd};
    HWND ed = NULL;
    HWND d = buildNewFile(&c, def, &ed);
    inBuf = out;
    out[0] = 0;
    nfType = def;
    return dlgRun(d, &c, ed) == IDOK && out[0];
}

static int okName(const wchar_t *n) {
    if (!n[0] || !wcscmp(n, L".") || !wcscmp(n, L"..")) return 0;
    for (const wchar_t *c = n; *c; c++)
        if (wcschr(L"\\/:*?\"<>|", *c)) return 0;
    return 1;
}

/* ================= 탐색기 메뉴 (새 파일 · 새 폴더 · 이름 바꾸기 · 지우기) ================= */
static wchar_t MENUPATH[MAX_PATH]; /* 오른쪽 단추로 누른 항목 ("" = 프로젝트 최상위) */

static void menuDir(wchar_t *dir) {
    if (!MENUPATH[0]) wcscpy(dir, PROJ);
    else if (dirExists(MENUPATH)) wcscpy(dir, MENUPATH);
    else {
        wcscpy(dir, MENUPATH);
        wchar_t *s = wcsrchr(dir, L'\\');
        if (s) *s = 0;
    }
}

static void cmdNewFile(int folder) {
    if (!PROJ[0]) return;
    wchar_t dir[MAX_PATH], name[MAX_PATH] = L"", full[MAX_PATH];
    menuDir(dir);
    if (folder) {
        if (!inputBox(T(S_NEWDIR), L"", name)) return;
    } else {
        size_t dl = wcslen(dir);
        int inLib = dl >= 4 && !_wcsicmp(dir + dl - 4, L"\\lib");
        if (!newFileBox(inLib ? 1 : 0, name)) return;
        /* 확장자 없이 쓰면 고른 유형 */
        if (!wcschr(name, L'.') && nfType >= 0 && nfType < NFTYPE &&
            wcslen(name) + wcslen(FTYPE[nfType].ext) < MAX_PATH)
            wcscat(name, FTYPE[nfType].ext);
    }
    if (!okName(name)) {
        msgf(MB_ICONWARNING, T(S_BADNAME), name);
        return;
    }
    _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, name);
    full[MAX_PATH - 1] = 0;
    if (fileExists(full) || dirExists(full)) {
        msgf(MB_ICONWARNING, T(S_EXISTS), name);
        return;
    }
    int ok;
    if (folder) ok = CreateDirectoryW(full, NULL);
    else {
        const char *t = "";
        const wchar_t *x = wcsrchr(name, L'.');
        char lt[300] = "";
        if (x && !_wcsicmp(x, L".jb")) t = "Use jawbreaker call jaw;\n\nrun{\n    \n}\n";
        /* 웹 판 templateFor 와 같음 */
        else if (x && !_wcsicmp(x, L".jbl")) {
            char b8[200];
            int n8 = WideCharToMultiByte(CP_UTF8, 0, name, (int)(x - name), b8, sizeof b8 - 1, NULL, NULL);
            b8[n8 > 0 ? n8 : 0] = 0;
            _snprintf(lt, sizeof lt, "Lib id %s;\nUse jawbreaker call jaw;\n\n", b8);
            t = lt;
        }
        ok = writeFileA(full, t, (DWORD)strlen(t));
    }
    if (!ok) {
        msgf(MB_ICONERROR, T(S_FAILFILE), full);
        return;
    }
    treeOpenAlso(dir);
    treeReload();
    if (!folder) openFile(full, 0); /* 만든 것이 보이게 그 폴더를 펼침 */
}

/* 파일 · 폴더 옮기기 (이름·이동 · 끌어 놓기 같이 씀) — 열린 탭의 경로도 바꿈 · to 의 폴더가 없으면 만듦 */
static int movePath(const wchar_t *from, const wchar_t *to) {
    if (!wcscmp(from, to)) return 0;
    size_t L = wcslen(from);
    if (!_wcsnicmp(to, from, L) && to[L] == L'\\') {
        msgf(MB_ICONWARNING, T(S_MOVEIN), baseName(from));
        return 0;
    }
    if (_wcsicmp(from, to) && (fileExists(to) || dirExists(to))) {
        msgf(MB_ICONWARNING, T(S_EXISTS), baseName(to));
        return 0;
    }
    wchar_t dir[MAX_PATH];
    wcscpy(dir, to);
    {
        wchar_t *q = wcsrchr(dir, L'\\');
        if (q) *q = 0;
    }
    for (wchar_t *q = dir + wcslen(PROJ) + 1; *q; q++)
        if (*q == L'\\') {
            *q = 0;
            CreateDirectoryW(dir, NULL);
            *q = L'\\';
        }
    CreateDirectoryW(dir, NULL);
    if (!MoveFileW(from, to)) {
        msgf(MB_ICONERROR, T(S_FAILFILE), from);
        return 0;
    }
    for (int i = 0; i < NDOCS; i++)
        if (!_wcsnicmp(DOCS[i].path, from, L) && (DOCS[i].path[L] == 0 || DOCS[i].path[L] == L'\\')) {
            wchar_t np[MAX_PATH];
            _snwprintf(np, MAX_PATH, L"%ls%ls", to, DOCS[i].path + L);
            np[MAX_PATH - 1] = 0;
            wcscpy(DOCS[i].path, np);
            tabLabel(i);
        }
    treeOpenAlso(dir);
    treeReload();
    setTitle();
    status(T(S_MOVED), to + wcslen(PROJ) + 1);
    return 1;
}

/* 이름·이동 (웹 판처럼): 프로젝트 안의 경로를 통째로 고침 — 이름만 바꾸거나 "tools/new.jb" 처럼 다른 폴더로 */
static void cmdRename(void) {
    if (!MENUPATH[0] || !PROJ[0]) return;
    size_t PL = wcslen(PROJ);
    if (_wcsnicmp(MENUPATH, PROJ, PL) || MENUPATH[PL] != L'\\') return;
    wchar_t rel[MAX_PATH], name[MAX_PATH] = L"", full[MAX_PATH];
    wcscpy(rel, MENUPATH + PL + 1);
    for (wchar_t *q = rel; *q; q++)
        if (*q == L'\\') *q = L'/';
    if (!inputBox(T(S_RENAME), rel, name)) return;
    wchar_t *n = name;
    while (*n == L' ' || *n == L'/' || *n == L'\\') n++;
    size_t nl = wcslen(n);
    while (nl && (n[nl - 1] == L' ' || n[nl - 1] == L'/' || n[nl - 1] == L'\\')) n[--nl] = 0;
    if (!nl) return;
    _snwprintf(full, MAX_PATH, L"%ls", PROJ);
    full[MAX_PATH - 1] = 0;
    for (wchar_t *seg = n; seg && *seg;) { /* 칸마다 이름 검사 · . 은 건너뜀 · .. 은 거부 */
        wchar_t *e = seg;
        while (*e && *e != L'/' && *e != L'\\') e++;
        wchar_t c = *e;
        *e = 0;
        if (!wcscmp(seg, L"..")) {
            msgf(MB_ICONWARNING, L"%ls", T(S_MOVEOUT));
            return;
        }
        if (wcscmp(seg, L".") && *seg) {
            if (!okName(seg)) {
                msgf(MB_ICONWARNING, T(S_BADNAME), seg);
                return;
            }
            size_t fl = wcslen(full);
            if (fl + wcslen(seg) + 2 >= MAX_PATH) return;
            full[fl] = L'\\';
            wcscpy(full + fl + 1, seg);
        }
        if (!c) break;
        seg = e + 1;
    }
    if (wcslen(full) <= PL) return;
    movePath(MENUPATH, full);
}

static void cmdDelete(void) {
    if (!MENUPATH[0]) return;
    wchar_t m[MAX_PATH + 64];
    _snwprintf(m, MAX_PATH + 64, T(S_ASKDEL), baseName(MENUPATH));
    m[MAX_PATH + 63] = 0;
    if (MessageBoxW(hMain, m, L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    size_t L = wcslen(MENUPATH);
    for (int i = NDOCS - 1; i >= 0; i--)
        if (!_wcsnicmp(DOCS[i].path, MENUPATH, L) && (DOCS[i].path[L] == 0 || DOCS[i].path[L] == L'\\')) {
            DOCS[i].dirty = 0;
            closeDoc(i);
        }
    wchar_t from[MAX_PATH + 2];
    ZeroMemory(from, sizeof from);
    wcscpy(from, MENUPATH); /* 두 번 0 으로 끝남 */
    SHFILEOPSTRUCTW op;
    ZeroMemory(&op, sizeof op);
    op.hwnd = hMain;
    op.wFunc = FO_DELETE;
    op.pFrom = from;
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;
    if (SHFileOperationW(&op)) msgf(MB_ICONERROR, T(S_FAILFILE), MENUPATH);
    treeReload();
}

static void treeMenu(void) {
    POINT pt;
    GetCursorPos(&pt);
    POINT cp = pt;
    ScreenToClient(hTree, &cp);
    TVHITTESTINFO ht = {cp, 0, NULL};
    HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_HITTEST, 0, (LPARAM)&ht);
    MENUPATH[0] = 0;
    if (it) {
        TVITEMW tv;
        tv.mask = TVIF_PARAM;
        tv.hItem = it;
        SendMessageW(hTree, TVM_GETITEMW, 0, (LPARAM)&tv);
        if (tv.lParam < 0) return; /* 내장 설명서 */
        if (tv.lParam < NTP) wcscpy(MENUPATH, TPATHS[tv.lParam]);
    }
    if (!PROJ[0]) return;
    HMENU m = menuNew();
    menuAdd(m, ID_M_NEWFILE, L"📄", T(S_NEWFILE), NULL, 0);
    menuAdd(m, ID_M_NEWDIR, L"📁", T(S_NEWDIR), NULL, 0);
    if (MENUPATH[0]) {
        menuSep(m);
        menuAdd(m, ID_M_RENAME, L"✎", T(S_RENAME), NULL, 0);
        menuAdd(m, ID_M_DELETE, L"🗑", T(S_DELETE), NULL, 0);
    }
    menuSep(m);
    menuAdd(m, ID_M_EXPLORE, L"🔎", T(S_EXPLORE), NULL, 0);
    TrackPopupMenu(m, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hMain, NULL);
    DestroyMenu(m);
}

/* 프로젝트 창 머리 단추 (웹 판 탐색기 단추와 같은 일 · 0.9.3a): 고른 항목 = 목록에서 선택된 줄 */
static int selPath(void) { /* MENUPATH = 선택된 파일 · 폴더 (없으면 "" · 0) */
    MENUPATH[0] = 0;
    HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_CARET, 0);
    if (!it) return 0;
    TVITEMW tv;
    tv.mask = TVIF_PARAM;
    tv.hItem = it;
    SendMessageW(hTree, TVM_GETITEMW, 0, (LPARAM)&tv);
    if (tv.lParam < 0 || tv.lParam >= NTP) return 0;
    wcscpy(MENUPATH, TPATHS[tv.lParam]);
    return 1;
}

/* 새 파일 · 불러오기: 선택된 폴더 안 (파일이 선택돼 있으면 최상위 · 웹 판 importDir 와 같음) */
static void selDir(void) {
    if (!selPath() || !dirExists(MENUPATH)) MENUPATH[0] = 0;
}

/* 불러오기: 고른 파일들을 선택된 폴더 (없으면 최상위) 에 복사 · .jbx 는 lib/ 로 */
static void cmdImport(void) {
    if (!PROJ[0]) return;
    selDir();
    wchar_t dir[MAX_PATH];
    menuDir(dir);
    static wchar_t *buf;
    if (!buf && !(buf = malloc(32768 * sizeof *buf))) return;
    buf[0] = 0; /* 처음 불러올 때 잡음 */
    OPENFILENAMEW o;
    ZeroMemory(&o, sizeof o);
    o.lStructSize = sizeof o;
    o.hwndOwner = hMain;
    o.lpstrFile = buf;
    o.nMaxFile = 32768;
    o.lpstrFilter = L"*.*\0*.*\0\0";
    o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    if (!GetOpenFileNameW(&o)) return;
    const wchar_t *first = buf, *p = buf + wcslen(buf) + 1;
    int multi = *p != 0, n = 0;
    for (const wchar_t *f = multi ? p : first; *f; f += wcslen(f) + 1) {
        wchar_t src[MAX_PATH], dst[MAX_PATH], to[MAX_PATH];
        if (multi) _snwprintf(src, MAX_PATH, L"%ls\\%ls", first, f);
        else wcsncpy(src, f, MAX_PATH);
        src[MAX_PATH - 1] = 0;
        const wchar_t *nm = baseName(src), *x = wcsrchr(nm, L'.');
        if (x && !_wcsicmp(x, L".jbx")) {
            _snwprintf(to, MAX_PATH, L"%ls\\lib", PROJ);
            to[MAX_PATH - 1] = 0;
            CreateDirectoryW(to, NULL);
        } else wcscpy(to, dir);
        _snwprintf(dst, MAX_PATH, L"%ls\\%ls", to, nm);
        dst[MAX_PATH - 1] = 0;
        if (!_wcsicmp(src, dst)) continue;
        if (fileExists(dst)) {
            wchar_t m[MAX_PATH + 80];
            _snwprintf(m, MAX_PATH + 80, T(S_OVERWRITE), nm);
            m[MAX_PATH + 79] = 0;
            if (MessageBoxW(hMain, m, L"JawBreaker Dev.", MB_YESNO | MB_ICONQUESTION) != IDYES) continue;
        }
        if (CopyFileW(src, dst, FALSE)) {
            n++;
            treeOpenAlso(to);
        } else msgf(MB_ICONERROR, T(S_FAILFILE), src);
        if (!multi) break;
    }
    treeReload();
    if (n) status(T(S_IMPORTED), n);
}

/* zip 내보내기: 프로젝트 폴더 전체 (최상위 build · 점으로 시작하는 이름 빼고) · 압축 없음 · 이름 UTF-8 */
static int zipWalk(JbpOut *z, const wchar_t *dir, const wchar_t *rel, int depth) {
    if (depth > 32) return 1;
    wchar_t pat[MAX_PATH];
    _snwprintf(pat, MAX_PATH, L"%ls\\*", dir);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 1;
    int ok = 1;
    do {
        if (fd.cFileName[0] == L'.') continue;
        if (!rel[0] && !_wcsicmp(fd.cFileName, L"build")) continue;
        wchar_t full[MAX_PATH], r2[MAX_PATH];
        _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
        full[MAX_PATH - 1] = 0;
        if (rel[0]) _snwprintf(r2, MAX_PATH, L"%ls/%ls", rel, fd.cFileName);
        else wcsncpy(r2, fd.cFileName, MAX_PATH);
        r2[MAX_PATH - 1] = 0;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) ok &= zipWalk(z, full, r2, depth + 1);
            continue;
        }
        if (fd.nFileSizeHigh || fd.nFileSizeLow > 256u * 1024 * 1024) {
            ok = 0;
            continue;
        }
        DWORD n;
        char *b = readFileA(full, &n);
        if (!b) {
            ok = 0;
            continue;
        }
        char nm[1024];
        int k = WideCharToMultiByte(CP_UTF8, 0, r2, -1, nm, sizeof nm, NULL, NULL);
        if (k > 0) jbpAdd(z, nm, (const uint8_t *)b, n);
        else ok = 0;
        free(b);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}

static void cmdZip(void) {
    if (!PROJ[0]) return;
    if (!askSaveAll()) return;
    wchar_t f[MAX_PATH];
    _snwprintf(f, MAX_PATH, L"%ls.zip", baseName(PROJ));
    f[MAX_PATH - 1] = 0;
    OPENFILENAMEW o;
    ZeroMemory(&o, sizeof o);
    o.lStructSize = sizeof o;
    o.hwndOwner = hMain;
    o.lpstrFile = f;
    o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"zip (*.zip)\0*.zip\0\0";
    o.lpstrDefExt = L"zip";
    o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&o)) return;
    JbpOut z;
    ZeroMemory(&z, sizeof z);
    int ok = zipWalk(&z, PROJ, L"", 0);
    size_t len;
    uint8_t *b = jbpEnd(&z, &len);
    if (len > 0xFFFFFFF0u || !writeFileA(f, (const char *)b, (DWORD)len)) {
        free(b);
        msgf(MB_ICONERROR, T(S_ZIPFAIL), f);
        return;
    }
    free(b);
    status(T(ok ? S_ZIPPED : S_ZIPPART), f);
}

/* ⋯ : 불러오기 · zip · HTML · EXE · APK · 탐색기에서 열기 (웹 판 탐색기 단추 줄) */
static void moreMenu(void) {
    if (!PROJ[0]) return;
    RECT r;
    GetWindowRect(hBtn[B_MOREB], &r);
    int run = childProc != NULL;
    HMENU m = menuNew();
    menuAdd(m, ID_M_IMPORT, L"⤓", T(S_IMPORT), NULL, 0);
    menuAdd(m, ID_M_ZIP, L"⇪", T(S_ZIP), NULL, 0);
    menuSep(m);
    menuAdd(m, ID_C_HTML, L"", T(S_M_HTML), NULL, 0);
    menuAdd(m, ID_C_EXE, L"", T(S_M_EXE), NULL, 0);
    menuAdd(m, ID_C_APK, L"", T(S_M_APK), NULL, 0);
    menuAdd(m, ID_C_CONSOLE, L"", T(S_M_CONSOLE), NULL, 0);
    menuSep(m);
    menuAdd(m, ID_C_EXPLORE, L"🔎", T(S_EXPLORE), NULL, 0);
    if (run) {
        EnableMenuItem(m, ID_C_HTML, MF_GRAYED);
        EnableMenuItem(m, ID_C_EXE, MF_GRAYED);
        EnableMenuItem(m, ID_C_APK, MF_GRAYED);
        EnableMenuItem(m, ID_C_CONSOLE, MF_GRAYED);
    }
    TrackPopupMenu(m, TPM_RIGHTALIGN, r.right, r.bottom, 0, hMain, NULL);
    DestroyMenu(m);
}
