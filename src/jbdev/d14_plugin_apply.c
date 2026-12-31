/* d14_plugin_apply.c — 설정의 플러그인 적용 화면
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 설정 → 「플러그인 적용」 (0.9.3 격자 · 0.9.5a: 켜기 · 끄기 · 제거가 여기로) =================
 *   칸 = 플러그인 폴더의 플러그인 (PLG · 위계 차례) · 누르면 켜짐 ↔ 꺼짐 (오른쪽 클릭 · 화살표 = 고르기만) · 켜진 칸
 *     = 강조 테두리
 *   「제거」 = 고른 칸: 불러온 것은 다시 열 때 지움 (plugins-remove.txt) · 아니면 바로 휴지통 · 「저장 및 재시작」 =
 *     바로 적용 */
static int paSel = -1, paTop;
static int sRestart; /* paTop = 위로 넘긴 픽셀 */

/* 부모를 끄면 자식도 */
static void plCascadeOff(void) {
    for (int ch = 1, g = 0; ch && g < 8; g++) {
        ch = 0;
        for (int i = 0; i < NPLG; i++)
            if (PLG[i].on && PLG[i].parent[0]) {
                int q = plFind(PLG[i].parent);
                if (q < 0 || !PLG[q].on) {
                    PLG[i].on = 0;
                    ch = 1;
                }
            }
    }
}

static void plRangeText(const Plug *p, wchar_t *o, int n) {
    if (p->range[0]) wcsncpy(o, p->range, n - 1);
    else wcsncpy(o, T(S_PL_ANYVER), n - 1);
    o[n - 1] = 0;
}

static int plToggle(HWND owner, int k) { /* 켜기 · 끄기 (다음에 열 때부터) · 1 = 바뀜 */
    if (k < 0 || k >= NPLG) return 0;
    Plug *p = &PLG[k];
    wchar_t m[1400], r[64];
    if (!p->on && p->pendDel) {
        _snwprintf(m, 1400, T(S_PL_PENDING), p->title);
        m[1399] = 0;
        MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONWARNING);
        return 0;
    }
    if (!p->on && p->verBad) {
        plRangeText(p, r, 64);
        _snwprintf(m, 1400, T(S_PL_VERBAD), p->title, JDH_VER_W, r);
        m[1399] = 0;
        MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONWARNING);
        return 0;
    }
    if (!p->on) {
        _snwprintf(m, 1024, T(S_PL_WARN), p->title);
        m[1023] = 0;
        for (int q = p->parent[0] ? plFind(p->parent) : -1, g = 0; q >= 0 && g < 8;
             q = PLG[q].parent[0] ? plFind(PLG[q].parent) : -1, g++)
            if (!PLG[q].on) {
                wchar_t a[300];
                _snwprintf(a, 300, T(S_PL_WITHPARENT), PLG[q].title);
                a[299] = 0;
                wcscat(m, L"\n\n");
                wcsncat(m, a, 1399 - wcslen(m));
            }
        if (MessageBoxW(owner, m, L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONWARNING) != IDOK) return 0;
    }
    p->on = !p->on;
    /* 자식을 켜면 부모도 */
    if (p->on)
        for (int q = p->parent[0] ? plFind(p->parent) : -1, g = 0; q >= 0 && g < 8;
             q = PLG[q].parent[0] ? plFind(PLG[q].parent) : -1, g++)
            PLG[q].on = 1;
    else plCascadeOff();
    plSaveList();
    status(L"%ls", T(S_PL_RESTART));
    return 1;
}

static int plRemove(HWND owner, int k) { /* 「제거」 · 지울 예정이면 「제거 취소」 · 1 = 바뀜 */
    if (k < 0 || k >= NPLG) return 0;
    Plug *p = &PLG[k];
    wchar_t m[600];
    if (p->pendDel) {
        plPendSet(p->name, 0);
        p->pendDel = 0;
        status(T(S_PL_UNREMOVED), p->title);
        return 1;
    }
    _snwprintf(m, 600, T(S_PL_DEL_ASK), p->title);
    m[599] = 0;
    if (MessageBoxW(owner, m, L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONWARNING) != IDOK) return 0;
    if (p->mod) { /* 지금 쓰는 중 (DLL 이 잠김) → 다시 열 때 */
        plPendSet(p->name, 1);
        p->pendDel = 1;
        p->on = 0;
        plCascadeOff();
        plSaveList();
        _snwprintf(m, 600, T(S_PL_DEL_LATER), p->title);
        m[599] = 0;
        MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONINFORMATION);
        status(L"%ls", m);
        return 1;
    }
    if (!plTrash(p->dir[0] ? p->dir : p->path)) {
        _snwprintf(m, 600, T(S_PL_DEL_FAIL), p->title);
        m[599] = 0;
        MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONERROR);
        return 0;
    }
    p->on = 0;
    plCascadeOff();
    plSaveList();
    logLine(T(S_PL_REMOVED), p->name);
    plScan();
    return 1;
}

static int paCell(HWND h) {
    RECT r;
    GetClientRect(h, &r);
    return r.right / 4;
}

static void paScroll(HWND h, int top) {
    RECT r;
    GetClientRect(h, &r);
    int cell = paCell(h), rows = (NPLG + 3) / 4, total = rows * cell, max = total - r.bottom;
    if (max < 0) max = 0;
    if (top < 0) top = 0;
    if (top > max) top = max;
    paTop = top;
    SCROLLINFO si = {sizeof si,
                     SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL,
                     0,
                     total > 0 ? total - 1 : 0,
                     (UINT)r.bottom,
                     paTop,
                     0};
    SetScrollInfo(h, SB_VERT, &si, TRUE);
    InvalidateRect(h, NULL, FALSE);
}

static void paIcon(HDC dc, int cx, int cy, int s, COLORREF c) { /* 퍼즐 조각 (선 그림 · 다른 아이콘처럼 한 색) */
    HPEN pn = CreatePen(PS_SOLID, SC(2), c);
    HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    int h = s / 2, k = s / 6;
    MoveToEx(dc, cx - h, cy - h, NULL);
    LineTo(dc, cx - k, cy - h);
    Arc(dc, cx - k, cy - h - k, cx + k, cy - h + k, cx + k, cy - h, cx - k, cy - h);
    MoveToEx(dc, cx + k, cy - h, NULL);
    LineTo(dc, cx + h, cy - h);
    LineTo(dc, cx + h, cy - k);
    Arc(dc, cx + h - k, cy - k, cx + h + k, cy + k, cx + h, cy + k, cx + h, cy - k);
    MoveToEx(dc, cx + h, cy + k, NULL);
    LineTo(dc, cx + h, cy + h);
    LineTo(dc, cx - h, cy + h);
    LineTo(dc, cx - h, cy - h);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(pn);
}

static void paRefresh(HWND d) { /* 고른 칸의 정보 · 「제거」 단추 글 */
    if (paSel >= NPLG) paSel = NPLG - 1;
    HWND g = GetDlgItem(d, ID_D_FIRST + 40), inf = GetDlgItem(d, ID_D_FIRST + 44), rm = GetDlgItem(d, ID_D_FIRST + 41);
    if (g) InvalidateRect(g, NULL, FALSE);
    wchar_t t[600] = L"";
    if (paSel >= 0) {
        const Plug *p = &PLG[paSel];
        wchar_t r[64], a[160];
        plRangeText(p, r, 64);
        _snwprintf(t, 600, L"%ls  ·  id %ls", p->title, p->name);
        t[599] = 0;
        if (p->ver[0]) {
            _snwprintf(a, 160, L"  ·  v%ls", p->ver);
            a[159] = 0;
            wcsncat(t, a, 599 - wcslen(t));
        }
        _snwprintf(a, 160, T(S_PL_SUPPORT), r);
        a[159] = 0;
        wcsncat(t, L"  ·  ", 599 - wcslen(t));
        wcsncat(t, a, 599 - wcslen(t));
        if (p->parent[0]) {
            _snwprintf(a, 160, T(S_PL_PARENTOF), p->parent);
            a[159] = 0;
            wcsncat(t, L"  ·  ", 599 - wcslen(t));
            wcsncat(t, a, 599 - wcslen(t));
        }
    }
    if (inf) {
        SetWindowTextW(inf, t);
        SetWindowLongPtrW(inf, GWLP_USERDATA, paSel >= 0 && PLG[paSel].verBad ? 2 : 1);
        InvalidateRect(inf, NULL, TRUE);
    }
    if (rm) {
        SetWindowTextW(rm, T(paSel >= 0 && PLG[paSel].pendDel ? S_PL_UNREMOVE : S_PL_REMOVE));
        EnableWindow(rm, paSel >= 0);
        InvalidateRect(rm, NULL, TRUE);
    }
}

static LRESULT CALLBACK PaGridProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC wdc = BeginPaint(h, &ps);
            RECT r;
            GetClientRect(h, &r);
            HDC dc = CreateCompatibleDC(wdc);
            HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom);
            HGDIOBJ ob = SelectObject(dc, bm);
            fillRect(dc, 0, 0, r.right, r.bottom, TH.bg);
            int cell = paCell(h), pad = SC(6);
            if (!NPLG)
                textAt(dc, hFontUI, TH.dim, SC(16), 0, r.right - SC(32), r.bottom, T(S_PL_NONE),
                       DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            for (int i = 0; i < NPLG; i++) {
                const Plug *p = &PLG[i];
                int x = (i % 4) * cell, y = (i / 4) * cell - paTop;
                if (y + cell < 0 || y > r.bottom) continue;
                int sel = i == paSel, off = p->verBad || p->pendDel;
                COLORREF edge = p->on ? TH.accent : sel ? TH.text : TH.line;
                roundRect(dc, x + pad, y + pad, cell - 2 * pad, cell - 2 * pad, SC(8), sel ? TH.panel2 : TH.panel,
                          edge);
                /* 켜짐 = 두꺼운 강조 테두리 */
                if (p->on)
                    roundRect(dc, x + pad + 1, y + pad + 1, cell - 2 * pad - 2, cell - 2 * pad - 2, SC(8),
                              sel ? TH.panel2 : TH.panel, edge);
                paIcon(dc, x + cell / 2, y + cell / 2 - SC(14), cell / 3, off ? TH.line : p->on ? TH.accent : TH.dim);
                if (p->ver[0]) {
                    wchar_t v[40];
                    _snwprintf(v, 40, L"v%ls", p->ver);
                    v[39] = 0;
                    textAt(dc, hFontSmall, TH.dim, x + pad + SC(6), y + pad + SC(4), cell - 2 * pad - SC(12), SC(16), v,
                           DT_RIGHT | DT_SINGLELINE | DT_END_ELLIPSIS);
                }
                wchar_t nm[160];
                _snwprintf(nm, 160, L"%ls%ls", p->depth ? L"ㄴ " : L"", p->title);
                nm[159] = 0;
                textAt(dc, hFontUI, off ? TH.dim : TH.text, x + pad + SC(4), y + cell - pad - SC(46),
                       cell - 2 * pad - SC(8), SC(20), nm, DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                int tg = p->pendDel  ? S_PL_TAG_DEL
                         : p->verBad ? S_PL_TAG_BAD
                         : p->orphan ? S_PL_TAG_ORPHAN
                         : p->on     ? S_PL_TAG_ON
                                     : S_PL_TAG_OFF;
                textAt(dc, hFontSmall,
                       off || p->orphan ? CR_RED
                       : p->on          ? TH.accent
                                        : TH.dim,
                       x + pad, y + cell - pad - SC(24), cell - 2 * pad, SC(18), T(tg),
                       DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
            BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
            SelectObject(dc, ob);
            DeleteObject(bm);
            DeleteDC(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_SIZE: paScroll(h, paTop); return 0;
        case WM_VSCROLL: {
            RECT r;
            GetClientRect(h, &r);
            int cell = paCell(h), t = paTop;
            SCROLLINFO si = {sizeof si, SIF_TRACKPOS};
            GetScrollInfo(h, SB_VERT, &si);
            switch (LOWORD(wp)) {
                case SB_LINEUP: t -= cell / 4; break;
                case SB_LINEDOWN: t += cell / 4; break;
                case SB_PAGEUP: t -= r.bottom; break;
                case SB_PAGEDOWN: t += r.bottom; break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION: t = si.nTrackPos; break;
                case SB_TOP: t = 0; break;
                case SB_BOTTOM: t = 1 << 28; break;
            }
            paScroll(h, t);
            return 0;
        }
        case WM_MOUSEWHEEL: paScroll(h, paTop - GET_WHEEL_DELTA_WPARAM(wp) * paCell(h) / 2 / WHEEL_DELTA); return 0;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN: { /* 왼쪽 = 고르고 켜기 · 끄기 · 오른쪽 = 고르기만 */
            SetFocus(h);
            int cell = paCell(h), x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp) + paTop, k = (y / cell) * 4 + x / cell;
            paSel = x / cell < 4 && k >= 0 && k < NPLG ? k : -1;
            if (paSel >= 0 && msg == WM_LBUTTONDOWN) plToggle(GetParent(h), paSel);
            paRefresh(GetParent(h));
            return 0;
        }
        case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS;
        case WM_KEYDOWN: {
            if (wp == VK_SPACE) {
                if (paSel >= 0) {
                    plToggle(GetParent(h), paSel);
                    paRefresh(GetParent(h));
                }
                return 0;
            }
            if (wp == VK_DELETE) {
                SendMessageW(GetParent(h), WM_COMMAND, ID_D_FIRST + 41, 0);
                return 0;
            }
            int k = paSel < 0 ? 0 : paSel;
            if (paSel < 0)
                ;
            else if (wp == VK_LEFT) k--;
            else if (wp == VK_RIGHT) k++;
            else if (wp == VK_UP) k -= 4;
            else if (wp == VK_DOWN) k += 4;
            else return 0;
            if (k < 0 || k >= NPLG) return 0;
            paSel = k;
            {
                RECT r;
                GetClientRect(h, &r);
                int cell = paCell(h), y = (k / 4) * cell;
                if (y < paTop) paScroll(h, y);
                else if (y + cell > paTop + r.bottom) paScroll(h, y + cell - r.bottom);
            }
            paRefresh(GetParent(h));
            return 0;
        }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static int paCmd(HWND d, int id, int code) {
    (void)code;
    if (id == ID_D_FIRST + 41) {
        if (plRemove(d, paSel)) {
            HWND g = GetDlgItem(d, ID_D_FIRST + 40);
            if (g) paScroll(g, paTop);
            paRefresh(d);
        }
        return 0;
    }
    if (id == ID_D_FIRST + 42) {
        plSaveList();
        cfgSave();
        sRestart = 1;
        return 1;
    } /* 저장 및 재시작 */
    return id == IDOK;
}

static HWND buildPlApply(DlgCtx *c) {
    int W = SC(520), M = SC(20), y = SC(16), gw = W - 2 * M, sb = GetSystemMetrics(SM_CXVSCROLL);
    HWND d = dlgNew(T(S_PLAPPLY), W, SC(640), c);
    y += dlgLabelFit(d, M, y, gw, SC(36), T(S_PLAPPLY_HINT), 1) + SC(4);
    plScan();
    paSel = -1;
    paTop = 0;
    static int reg;
    HINSTANCE hi = GetModuleHandleW(NULL);
    if (!reg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof wc);
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = PaGridProc;
        wc.hInstance = hi;
        wc.hCursor = LoadCursor(NULL, IDC_HAND);
        wc.lpszClassName = L"JBDevPlGrid";
        RegisterClassExW(&wc);
        reg = 1;
    }
    int cell = (gw - sb) / 4, gh = cell * 4; /* 한 화면 = 4 × 4 · 넘치면 스크롤 */
    HWND g = CreateWindowExW(0, L"JBDevPlGrid", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_BORDER, M, y,
                             gw, gh + 2, d, (HMENU)(INT_PTR)(ID_D_FIRST + 40), hi, NULL);
    darkScroll(g);
    paScroll(g, 0);
    y += gh + 2 + SC(8);
    {
        HWND inf = dlgLabel(d, M, y, gw, SC(36), L"", 1);
        SetWindowLongPtrW(inf, GWLP_ID, ID_D_FIRST + 44);
    }
    y += SC(42);
    HWND rm = dlgButton(d, ID_D_FIRST + 41, M, y, SC(110), SC(30), T(S_PL_REMOVE), BS_J_PLAIN);
    {
        HDC dc = GetDC(d);
        int rw = textW(dc, hFontBold, T(S_PL_SAVERESTART)) + SC(28);
        ReleaseDC(d, dc);
        dlgButton(d, ID_D_FIRST + 42, W - M - SC(88) - SC(8) - rw, y, rw, SC(30), T(S_PL_SAVERESTART), BS_J_PRIMARY);
    }
    dlgButton(d, IDOK, W - M - SC(88), y, SC(88), SC(30), T(S_CLOSE), BS_J_PLAIN);
    y += SC(30) + SC(16);
    EnableWindow(rm, FALSE);
    dlgFit(d, y);
    return d;
}

/* 설정 · 중요 설정 창 위에 띄움 · 닫으면 그 창으로 돌아감 (저장 및 재시작 = sRestart) */
static void cmdPlApply(HWND owner) {
    DlgCtx c = {0, 0, paCmd};
    HWND d = buildPlApply(&c);
    EnableWindow(owner, FALSE);
    ShowWindow(d, SW_SHOW);
    SetFocus(GetDlgItem(d, ID_D_FIRST + 40));
    MSG m;
    while (!c.done && GetMessageW(&m, NULL, 0, 0)) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) break;
        if (!IsDialogMessageW(d, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    EnableWindow(owner, TRUE);
    DestroyWindow(d);
    SetForegroundWindow(owner);
}
