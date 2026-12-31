/* d17_welcome.c — 창 배치 · 최근 프로젝트 · 시작 창
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 창 — IntelliJ IDEA 식 배치 ================= */
/*   도구 막대 (☰ · 프로젝트 위젯 ⌄ · … · ▶ ✓ ■ · ⚙) · 왼쪽 도구 창 줄 (프로젝트 · 실행) · 프로젝트 도구 창 · 탭 · 줄
 *   번호 + 코드 칸 · 실행 창 · 상태 줄
 *   프로젝트가 없으면 시작 창 (최근 프로젝트 · 새 프로젝트 · 열기) */
#define TBH (HIDEP[JDH_PANE_TOOLBAR] ? 0 : SC(40))
#define SBH (HIDEP[JDH_PANE_STATUS] ? 0 : SC(26))
#define STW (HIDEP[JDH_PANE_STRIP] ? 0 : SC(40))
#define TABH (HIDEP[JDH_PANE_TABS] ? 0 : SC(36))
#define GUTW (HIDEP[JDH_PANE_GUTTER] ? 0 : SC(52 * (ZOOM > 100 ? ZOOM : 100) / 100))
#define PHEAD SC(32)
#define PWID ((EXPL || PANON >= 0 || BELOWSHOW) && !HIDEP[JDH_PANE_PROJECT] ? SC(260) : 0)
#define RSTW (NPLS && !HIDEP[JDH_PANE_RIGHT] ? SC(34) : 0) /* 오른쪽 도구 창 줄 (사이드바가 하나라도 있을 때만) */
#define SMAX (SIDEMAX && SIDEON >= 0 && RSTW)

static int sideMaxOn(void) { return SMAX; }

#define SFULL (SIDEMAX == 2 && SMAX) /* 0.9.6b: sideMax(side, 2) = 프로젝트 창 · 디버그 로그까지 덮음 (ModelList) */

static int sideW(int W) {
    if (!RSTW || SIDEON < 0) return 0;
    if (SIDEMAX == 2) return W - STW - RSTW;
    if (SIDEMAX) return W - STW - PWID - RSTW;
    int s = SC(SIDEW), mx = W - STW - PWID - RSTW - SC(240);
    if (s > mx) s = mx;
    if (s < SC(160)) s = SC(160);
    return s;
}

static int logH(int H) {
    if (!LOGV) return 0;
    int lh = SC(LOGH);
    int mx = H - TBH - SBH - TABH - PHEAD - SC(80);
    if (lh > mx) lh = mx;
    if (lh < SC(60)) lh = SC(60);
    return lh;
}

static int runTop(int H) { return LOGV ? H - SBH - logH(H) - PHEAD : H - SBH; }

static void editMargins(void) {
    RECT r;
    GetClientRect(hEdit, &r);
    r.left += SC(8);
    r.top += SC(4);
    SendMessageW(hEdit, EM_SETRECT, 0, (LPARAM)&r);
    RECT q;
    GetClientRect(hLog, &q);
    q.left += SC(10);
    q.top += SC(4);
    SendMessageW(hLog, EM_SETRECT, 0, (LPARAM)&q);
}

/* ----- 최근 프로젝트 (%APPDATA%\JDH\dev-recent.txt · 12개) ----- */
static wchar_t RECENT[12][MAX_PATH];
static int NRECENT;

static void recentLoad(void) {
    NRECENT = 0;
    wchar_t p[MAX_PATH];
    if (!appPath(L"dev-recent.txt", p)) return;
    DWORD n;
    char *b = readFileA(p, &n);
    if (!b) return;
    for (char *ln = strtok(b, "\r\n"); ln && NRECENT < 12; ln = strtok(NULL, "\r\n")) {
        if (!*ln) continue;
        MultiByteToWideChar(CP_UTF8, 0, ln, -1, RECENT[NRECENT], MAX_PATH);
        if (dirExists(RECENT[NRECENT])) NRECENT++;
    }
    free(b);
}

static void recentSave(void) {
    wchar_t p[MAX_PATH];
    if (!appPath(L"dev-recent.txt", p)) return;
    wchar_t *t = calloc(12 * (MAX_PATH + 2) + 1, sizeof(wchar_t));
    for (int i = 0; i < NRECENT; i++) {
        wcscat(t, RECENT[i]);
        wcscat(t, L"\r\n");
    }
    DWORD n;
    char *b = wideToUtf8(t, &n);
    writeFileA(p, b, n);
    free(b);
    free(t);
}

static void recentAdd(const wchar_t *dir) {
    recentLoad();
    int k = 0;
    for (; k < NRECENT; k++)
        if (!_wcsicmp(RECENT[k], dir)) break;
    if (k == NRECENT && NRECENT < 12) NRECENT++;
    if (k >= NRECENT) k = NRECENT - 1;
    for (int i = k; i > 0; i--) wcscpy(RECENT[i], RECENT[i - 1]);
    wcsncpy(RECENT[0], dir, MAX_PATH - 1);
    recentSave();
}

static void recentForget(int k) {
    if (k < 0 || k >= NRECENT) return;
    for (int i = k; i < NRECENT - 1; i++) wcscpy(RECENT[i], RECENT[i + 1]);
    NRECENT--;
    recentSave();
}

/* ----- 시작 창 (IntelliJ Welcome) ----- */
static int WHOVER = -1;
#define WSIDE SC(230)
static int WTAB; /* 시작 창 왼쪽 탭: 0 프로젝트 · 1 서버 (server.bat · server.sh 가 있는 폴더) */

static int isSrvDir(const wchar_t *d) {
    wchar_t p[MAX_PATH];
    _snwprintf(p, MAX_PATH, L"%ls\\server.bat", d);
    p[MAX_PATH - 1] = 0;
    if (fileExists(p)) return 1;
    _snwprintf(p, MAX_PATH, L"%ls\\server.sh", d);
    p[MAX_PATH - 1] = 0;
    return fileExists(p);
}

static int welVis(int *vis) {
    int n = 0;
    for (int i = 0; i < NRECENT; i++)
        if (isSrvDir(RECENT[i]) == (WTAB == 1)) vis[n++] = i;
    return n;
}

static int WHBTN = -1, WDRAG = -1; /* 마우스가 올라간 줄 단추 (0 ⠿ · 1 …) · 끌고 있는 줄 (보이는 순서) */

static int welBtnX(int x0, int rw, int b) { return x0 + rw - SC(64) + b * SC(34); }

static int welBtnAt(int W, int x, int y) { /* 그 점이 어느 줄 단추인지 (-1 = 아님) */
    int x0 = WSIDE + SC(24), rw = W - x0 - SC(24), top = SC(76);
    if (y < top) return -1;
    int yy = (y - top) % SC(56);
    if (yy < SC(12) || yy >= SC(40)) return -1;
    for (int b = 0; b < 2; b++) {
        int bx = welBtnX(x0, rw, b);
        if (x >= bx && x < bx + SC(28)) return b;
    }
    return -1;
}

static int welRow(int y) {
    int top = SC(76);
    if (y < top) return -1;
    int vis[12], nv = welVis(vis), k = (y - top) / SC(56);
    return k < nv ? vis[k] : -1;
}

/* 왼쪽 아래 줄 (아래에서 위로): Snacks Found. (링크) · ⚙ 설정 · ♪ 지금 재생 */
#define WEL_SNACK_Y(H) ((H) - SC(30))
#define WEL_SET_Y(H) ((H) - SC(66))
#define WEL_PLAY_Y(H) ((H) - SC(100))
static void showWelcome(int on);

static void welRename(int k) { /* 프로젝트 폴더 이름 바꾸기 (닫힌 프로젝트만) · 목록 경로도 바꿈 */
    if (PROJ[0] && !_wcsicmp(PROJ, RECENT[k])) {
        msgf(MB_ICONWARNING, L"%ls", T(S_PREN_OPEN));
        return;
    }
    wchar_t old[MAX_PATH], name[MAX_PATH] = L"", cur[MAX_PATH];
    wcscpy(old, RECENT[k]);
    wcsncpy(cur, baseName(old), MAX_PATH - 1);
    cur[MAX_PATH - 1] = 0;
    if (!inputBox(T(S_PRENAME), cur, name) || !name[0] || !wcscmp(name, baseName(old))) return;
    if (wcspbrk(name, L"\\/:*?\"<>|") || !wcscmp(name, L".") || !wcscmp(name, L"..")) {
        msgf(MB_ICONERROR, T(S_BADNAME), name);
        return;
    }
    wchar_t nw[MAX_PATH];
    wcscpy(nw, old);
    wchar_t *sl = wcsrchr(nw, L'\\');
    if (!sl) return;
    sl[1] = 0;
    if (wcslen(nw) + wcslen(name) >= MAX_PATH) return;
    wcscat(nw, name);
    if (!MoveFileW(old, nw)) {
        msgf(MB_ICONERROR, T(S_PREN_FAIL), name);
        return;
    }
    wcscpy(RECENT[k], nw);
    recentSave();
    InvalidateRect(hWel, NULL, FALSE);
}

static void welMore(HWND h, int k) { /* … 단추 메뉴: 이름 변경 · 에디터에서 지우기 */
    HMENU m = menuNew();
    menuAdd(m, ID_C_PRENAME, L"\x270E", T(S_PRENAME), NULL, 0);
    menuAdd(m, ID_C_FORGET, L"\x2715", T(S_RM_EDITOR), NULL, 0);
    POINT pt;
    GetCursorPos(&pt);
    int r2 = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTBUTTON, pt.x, pt.y, 0, hMain, NULL);
    DestroyMenu(m);
    if (r2 == ID_C_FORGET) {
        recentForget(k);
        WHOVER = -1;
        InvalidateRect(h, NULL, FALSE);
    } else if (r2 == ID_C_PRENAME) welRename(k);
}

static LRESULT CALLBACK WelProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC wdc = BeginPaint(h, &ps);
            RECT r;
            GetClientRect(h, &r);
            int W = r.right, H = r.bottom;
            HDC dc = CreateCompatibleDC(wdc);
            HBITMAP bm = CreateCompatibleBitmap(wdc, W, H);
            HGDIOBJ ob = SelectObject(dc, bm);
            fillRect(dc, 0, 0, WSIDE, H, TH.panel);
            fillRect(dc, WSIDE, 0, W - WSIDE, H, TH.bg);
            fillRect(dc, WSIDE, 0, 1, H, TH.line);
            /* 왼쪽: 로고 · 이름 · 버전 · 「프로젝트」 */
            {
                int cx = SC(20) + SC(16), cy = SC(36), rr = SC(14);
                HPEN p1 = CreatePen(PS_SOLID, SC(3), TH.deep);
                HGDIOBJ op = SelectObject(dc, p1), obr = SelectObject(dc, GetStockObject(NULL_BRUSH));
                Ellipse(dc, cx - rr, cy - rr, cx + rr, cy + rr);
                SelectObject(dc, op);
                DeleteObject(p1);
                HPEN p2 = CreatePen(PS_SOLID, SC(2), TH.accent);
                op = SelectObject(dc, p2);
                Arc(dc, cx - rr, cy - rr, cx + rr, cy + rr, cx + rr, cy - rr / 2, cx, cy - rr);
                SelectObject(dc, op);
                SelectObject(dc, obr);
                DeleteObject(p2);
            }
            textAt(dc, hFontBold, TH.text, SC(64), SC(20), WSIDE, SC(18), L"JawBreaker Dev.", DT_LEFT | DT_SINGLELINE);
            wchar_t v[48];
            _snwprintf(v, 48, L"1.7 · JDH %ls", JDH_VER_W);
            v[47] = 0;
            textAt(dc, hFontSmall, TH.dim, SC(64), SC(40), WSIDE, SC(16), v, DT_LEFT | DT_SINGLELINE);
            for (int k = 0; k < 2; k++) { /* 탭: 프로젝트 · 서버 */
                int ty = SC(80) + k * SC(34);
                if (WTAB == k) roundRect(dc, SC(10), ty, WSIDE - SC(20), SC(30), SC(6), TH.accent2, TH.accent2);
                textAt(dc, hFontUI, WTAB == k ? TH.text : TH.dim, SC(22), ty, WSIDE, SC(30),
                       T(k ? S_SERVERS : S_PROJECTS), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
            if (AMBOPEN && AMBPATH[0]) { /* ♪ 지금 재생 (누르면 멈춤 · 다시) */
                wchar_t nm[MAX_PATH];
                ambTitle(nm, MAX_PATH);
                textAt(dc, hFontUI, AMBPLAYING ? TH.text : TH.dim, SC(14), WEL_PLAY_Y(H), SC(28), SC(28),
                       AMBPLAYING ? L"♪" : L"❚❚", DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                textAt(dc, hFontSmall, AMBPLAYING ? TH.text : TH.dim, SC(44), WEL_PLAY_Y(H), WSIDE - SC(54), SC(28), nm,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
            textAt(dc, hFontIcon, TH.dim, SC(14), WEL_SET_Y(H), SC(28), SC(28), L"⚙",
                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            textAt(dc, hFontUI, TH.dim, SC(44), WEL_SET_Y(H), WSIDE, SC(28), T(S_SET_TITLE),
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            textAt(dc, hFontSmall, mix(TH.dim, TH.accent, 110), SC(44), WEL_SNACK_Y(H), WSIDE - SC(54), SC(22),
                   L"Snacks Found.", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            /* 오른쪽: 최근 프로젝트 (서버 탭 = 서버 프로젝트만) */
            int x0 = WSIDE + SC(24), top = SC(76), rw = W - x0 - SC(24), vis[12], nv = welVis(vis);
            if (!nv)
                textAt(dc, hFontUI, TH.dim, x0, top + SC(8), rw, SC(22), T(WTAB ? S_SRV_NONE : S_RECENT_NONE),
                       DT_LEFT | DT_SINGLELINE);
            for (int k = 0; k < nv; k++) {
                int i = vis[k], y = top + k * SC(56);
                if (i == WHOVER) roundRect(dc, x0 - SC(8), y, rw + SC(16), SC(52), SC(6), TH.accent2, TH.accent2);
                const wchar_t *nm = baseName(RECENT[i]);
                wchar_t ini[3] = {(wchar_t)towupper(nm[0]), nm[0] && nm[1] ? (wchar_t)towupper(nm[1]) : 0, 0};
                if (!projIconDraw(dc, RECENT[i], x0, y + SC(10),
                                  SC(32))) { /* 프로젝트 아이콘 (icon.png) · 없으면 머리글자 */
                    roundRect(dc, x0, y + SC(10), SC(32), SC(32), SC(6), TH.deep, TH.deep);
                    textAt(dc, hFontBold, TH.text, x0, y + SC(10), SC(32), SC(32), ini,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
                textAt(dc, hFontBold, TH.text, x0 + SC(44), y + SC(8), rw - SC(52) - SC(72), SC(20), nm,
                       DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
                textAt(dc, hFontSmall, TH.dim, x0 + SC(44), y + SC(28), rw - SC(52) - SC(72), SC(18), RECENT[i],
                       DT_LEFT | DT_SINGLELINE | DT_PATH_ELLIPSIS);
                /* 오른쪽: ⠿ 끌어서 옮기기 · … 메뉴 (이름 변경 · 에디터에서 지우기) */
                for (int b = 0; b < 2; b++) {
                    int bx = welBtnX(x0, rw, b), by = y + SC(12);
                    int on = i == WHOVER && WHBTN == b;
                    if (on || (WDRAG >= 0 && b == 0 && k == WDRAG))
                        roundRect(dc, bx, by, SC(28), SC(28), SC(6), TH.deep, TH.deep);
                    /* 글자 대신 직접 그림 — 글꼴 밑줄 위치와 상관없이 단추 한가운데 */
                    COLORREF fc = i == WHOVER || k == WDRAG ? TH.text : TH.dim;
                    int cx = bx + SC(14), cy = by + SC(14), d = SC(3) > 2 ? SC(3) : 2;
                    /* … 점 셋 (가로 · 가운데) */
                    if (b)
                        for (int q = -1; q <= 1; q++) fillRect(dc, cx + q * SC(6) - d / 2, cy - d / 2, d, d, fc);
                    /* ≡ 줄 셋 */
                    else
                        for (int q = -1; q <= 1; q++)
                            fillRect(dc, cx - SC(6), cy + q * SC(4) - (SC(2) > 1 ? SC(2) : 1) / 2, SC(12),
                                     SC(2) > 1 ? SC(2) : 1, fc);
                }
            }
            BitBlt(wdc, 0, 0, W, H, dc, 0, 0, SRCCOPY);
            SelectObject(dc, ob);
            DeleteObject(bm);
            DeleteDC(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_SIZE: {
            RECT r;
            GetClientRect(h, &r);
            MoveWindow(hBtn[B_WOPEN], r.right - SC(24) - SC(96), SC(24), SC(96), SC(30), TRUE);
            MoveWindow(hBtn[B_WNEW], r.right - SC(24) - SC(96) * 2 - SC(8) - SC(40), SC(24), SC(136), SC(30), TRUE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            RECT cr;
            GetClientRect(h, &cr);
            if (WDRAG >= 0) { /* 끌기: 마우스가 있는 자리로 줄을 옮김 (보이는 목록 안 · RECENT 순서를 바꿈) */
                int vis[12], nv = welVis(vis), t = (GET_Y_LPARAM(lp) - SC(76)) / SC(56);
                if (GET_Y_LPARAM(lp) < SC(76)) t = 0;
                if (t > nv - 1) t = nv - 1;
                if (t >= 0 && t != WDRAG) {
                    int a = vis[WDRAG], b = vis[t];
                    wchar_t tmp[MAX_PATH];
                    wcscpy(tmp, RECENT[a]);
                    if (a < b)
                        for (int i = a; i < b; i++) wcscpy(RECENT[i], RECENT[i + 1]);
                    else
                        for (int i = a; i > b; i--) wcscpy(RECENT[i], RECENT[i - 1]);
                    wcscpy(RECENT[b], tmp);
                    WDRAG = t;
                    WHOVER = b;
                    InvalidateRect(h, NULL, FALSE);
                }
                return 0;
            }
            int k = GET_X_LPARAM(lp) > WSIDE ? welRow(GET_Y_LPARAM(lp)) : -1,
                bt = k >= 0 ? welBtnAt(cr.right, GET_X_LPARAM(lp), GET_Y_LPARAM(lp)) : -1;
            if (k != WHOVER || bt != WHBTN) {
                WHOVER = k;
                WHBTN = bt;
                InvalidateRect(h, NULL, FALSE);
            }
            SetCursor(LoadCursorW(NULL, bt == 0 ? IDC_SIZENS : IDC_ARROW));
            TRACKMOUSEEVENT te = {sizeof te, TME_LEAVE, h, 0};
            TrackMouseEvent(&te);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (WHOVER >= 0 && WDRAG < 0) {
                WHOVER = -1;
                WHBTN = -1;
                InvalidateRect(h, NULL, FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            RECT cr;
            GetClientRect(h, &cr);
            int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
            if (x > WSIDE && welRow(y) >= 0 && welBtnAt(cr.right, x, y) == 0) {
                WDRAG = (y - SC(76)) / SC(56);
                SetCapture(h);
                SetCursor(LoadCursorW(NULL, IDC_SIZENS));
                InvalidateRect(h, NULL, FALSE);
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            if (WDRAG >= 0) {
                WDRAG = -1;
                recentSave();
                InvalidateRect(h, NULL, FALSE);
            }
            return 0;
        case WM_LBUTTONUP: {
            int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
            RECT r;
            GetClientRect(h, &r);
            if (x < WSIDE) {
                for (int k = 0; k < 2; k++)
                    if (y >= SC(80) + k * SC(34) && y < SC(110) + k * SC(34)) {
                        if (WTAB != k) {
                            WTAB = k;
                            WHOVER = -1;
                            InvalidateRect(h, NULL, FALSE);
                        }
                        return 0;
                    }
                if (y >= WEL_SNACK_Y(r.bottom) && y < WEL_SNACK_Y(r.bottom) + SC(22)) {
                    ShellExecuteW(hMain, L"open", SNACKS_URL, NULL, NULL, SW_SHOWNORMAL);
                    return 0;
                }
                if (y >= WEL_SET_Y(r.bottom) && y < WEL_SET_Y(r.bottom) + SC(28)) {
                    SendMessageW(hMain, WM_COMMAND, ID_C_SETTINGS, 0);
                    return 0;
                }
                if (AMBOPEN && y >= WEL_PLAY_Y(r.bottom) && y < WEL_PLAY_Y(r.bottom) + SC(28)) {
                    ambPauseToggle();
                    return 0;
                }
                return 0;
            }
            if (WDRAG >= 0) {
                ReleaseCapture();
                return 0;
            } /* 끌기 끝 (WM_CAPTURECHANGED 가 저장) */
            int k = x > WSIDE ? welRow(y) : -1;
            if (k < 0) return 0;
            int bt = welBtnAt(r.right, x, y);
            if (bt == 0) return 0;
            if (bt == 1) {
                welMore(h, k);
                return 0;
            }
            {
                wchar_t d[MAX_PATH];
                wcscpy(d, RECENT[k]);
                SendMessageW(hMain, WM_COMMAND, ID_R_FIRST + k, 0);
            }
            return 0;
        }
        case WM_RBUTTONUP: {
            int k = GET_X_LPARAM(lp) > WSIDE ? welRow(GET_Y_LPARAM(lp)) : -1;
            if (k < 0) return 0;
            HMENU m = menuNew();
            menuAdd(m, ID_C_PICON, L"◆", T(S_PICON), NULL, 0);
            menuAdd(m, ID_C_FORGET, L"✕", T(S_FORGET), NULL, 0);
            POINT pt;
            GetCursorPos(&pt);
            int r2 = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hMain, NULL);
            if (r2 == ID_C_FORGET) {
                recentForget(k);
                InvalidateRect(h, NULL, FALSE);
            } else if (r2 == ID_C_PICON) {
                wchar_t d[MAX_PATH];
                wcscpy(d, RECENT[k]);
                cmdProjIcon(d);
            }
            DestroyMenu(m);
            return 0;
        }
        case WM_COMMAND: SendMessageW(hMain, WM_COMMAND, wp, lp); return 0;
        case WM_DRAWITEM: drawBtn((DRAWITEMSTRUCT *)lp); return TRUE;
        case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void layout(void);

static BOOL CALLBACK kidShow(HWND k, LPARAM on) {
    if (GetParent(k) == hMain && k != hWel && k != hAc && (GetWindowLongPtrW(k, GWL_STYLE) & WS_CHILD))
        ShowWindow(k, on ? SW_SHOW : SW_HIDE);
    return TRUE;
}

static void showWelcome(int on) { /* 시작 창이 보이는 동안 편집기 쪽 컨트롤은 숨김 */
    recentLoad();
    WHOVER = -1;
    if (on) {
        EnumChildWindows(hMain, kidShow, 0);
        RECT r;
        GetClientRect(hMain, &r);
        MoveWindow(hWel, 0, 0, r.right, r.bottom, TRUE);
        ShowWindow(hWel, SW_SHOW);
        InvalidateRect(hWel, NULL, TRUE);
    } else {
        ShowWindow(hWel, SW_HIDE);
        EnumChildWindows(hMain, kidShow, 1);
        layout();
    }
}

static void layout(void) {
    belowSync(); /* */
    RECT r;
    GetClientRect(hMain, &r);
    int W = r.right, H = r.bottom, lh = logH(H), pw = PWID, rt = runTop(H);
    if (hWel && IsWindowVisible(hWel)) {
        MoveWindow(hWel, 0, 0, W, H, TRUE);
        return;
    }
    int by = (SC(40) - SC(30)) / 2;
    /* API 2: 도구 막대 숨김 */
    {
        int tb = !HIDEP[JDH_PANE_TOOLBAR];
        const int tbb[11] = {B_MFILE, B_MEDIT, B_MVIEW, B_MSET,  B_PROJ, B_SET,
                             B_STOP,  B_CHECK, B_RUN,   B_DEBUG, B_SHELL};
        /* SOLO: 프로젝트 · 실행 · 검사 · 셸 단추 없음 */
        for (int i = 0; i < 11; i++)
            ShowWindow(hBtn[tbb[i]], tb && !(SOLO && i >= 4 && tbb[i] != B_SET) ? SW_SHOW : SW_HIDE);
        for (int i = 0; i < NPLB; i++) ShowWindow(PLB[i].h, tb && !SOLO ? SW_SHOW : SW_HIDE);
    }
    ShowWindow(hBtn[B_MENU], SW_HIDE); /* 예전 ☰ → 메뉴 막대 (파일 · 편집 · 보기 · 설정 · 0.9.6) */
    int mx = SC(6);
    {
        HDC dc = GetDC(hMain);
        for (int i = B_MFILE; i <= B_MSET; i++) {
            wchar_t t[64];
            GetWindowTextW(hBtn[i], t, 64);
            int mw = textW(dc, hFontUI, t) + SC(20);
            MoveWindow(hBtn[i], mx, by, mw, SC(30), TRUE);
            mx += mw + SC(2);
        }
        ReleaseDC(hMain, dc);
    }
    {
        HDC dc = GetDC(hMain);
        wchar_t t[128];
        GetWindowTextW(hBtn[B_PROJ], t, 128);
        int pw2 = SC(20) + SC(14) + textW(dc, hFontBold, t) + SC(30);
        ReleaseDC(hMain, dc);
        if (pw2 > SC(320)) pw2 = SC(320);
        MoveWindow(hBtn[B_PROJ], mx + SC(10), by, pw2, SC(30), TRUE);
    }
    int bx = W - SC(8);
    const int ord[4] = {B_SET, B_STOP, B_CHECK, B_RUN};
    for (int i = 0; i < 4; i++) {
        bx -= SC(32);
        MoveWindow(hBtn[ord[i]], bx, by, SC(32), SC(30), TRUE);
        bx -= i == 0 ? SC(14) : SC(2);
    }
    bx -= SC(32);
    MoveWindow(hBtn[B_DEBUG], bx, by, SC(32), SC(30), TRUE);
    bx -= SC(2); /* ▶ 왼쪽: 🐞 디버그 */
    /* 그 왼쪽: 셸 열기 */
    {
        HDC dc = GetDC(hMain);
        wchar_t t[64];
        GetWindowTextW(hBtn[B_SHELL], t, 64);
        int sw = textW(dc, hFontBold, t) + SC(22);
        ReleaseDC(hMain, dc);
        bx -= SC(6) + sw;
        MoveWindow(hBtn[B_SHELL], bx, by, sw, SC(30), TRUE);
    }
    /* 플러그인 단추 (API 2) */
    for (int i = 0; i < NPLB; i++) {
        bx -= SC(4) + SC(32);
        MoveWindow(PLB[i].h, bx, by, SC(32), SC(30), TRUE);
    }
    int ex0 = EXPL && !HIDEP[JDH_PANE_PROJECT] && !SFULL && !SOLO;
    ShowWindow(hTree, ex0 ? SW_SHOW : SW_HIDE);
    {
        const int pb[5] = {B_MOREB, B_DELB, B_RENAMEB, B_ADDDIR, B_ADDFILE};
        for (int i = 0; i < 5; i++) ShowWindow(hBtn[pb[i]], ex0 ? SW_SHOW : SW_HIDE);
    }
    int pbot = rt; /* 프로젝트 창은 실행 창 위까지 */
    if (ex0) {
        /* 오른쪽부터: ⋯ · 🗑 · ✎ · 🗀 · + (웹 판 탐색기 단추 줄) */
        {
            const int pb[5] = {B_MOREB, B_DELB, B_RENAMEB, B_ADDDIR, B_ADDFILE};
            int x = STW + pw - SC(6);
            for (int i = 0; i < 5; i++) {
                x -= SC(28);
                MoveWindow(hBtn[pb[i]], x, TBH + SC(4), SC(28), SC(28), TRUE);
                x -= i == 0 || i == 2 ? SC(6) : SC(2);
            }
        }
        MoveWindow(hTree, STW, TBH + SC(36), pw - 1, pbot - TBH - SC(36), TRUE);
    }
    /* 폴더 아이콘 아래 창 = 프로젝트 자리 전체 */
    {
        int bs = BELOWSHOW && BELOWON >= 0 && !HIDEP[JDH_PANE_PROJECT] && !SFULL;
        for (int k = 0; k < NPLW; k++) {
            int on = bs && BELOWON == k;
            ShowWindow(PLW[k].h, on ? SW_SHOW : SW_HIDE);
            if (on) MoveWindow(PLW[k].h, STW, TBH + SC(36), pw - 1, pbot - TBH - SC(36), TRUE);
        }
    }
    /* 플러그인 도구 창 */
    for (int k = 0; k < NPLP; k++) {
        int on = PANON == k && !HIDEP[JDH_PANE_PROJECT] && !SFULL;
        ShowWindow(PLP[k].h, on ? SW_SHOW : SW_HIDE);
        if (on) MoveWindow(PLP[k].h, STW, TBH + SC(36), pw - 1, pbot - TBH - SC(36), TRUE);
    }
    int ex = STW + pw, sw = sideW(W), rsx = W - RSTW,
        ER = rsx - sw; /* ER = 편집기 오른쪽 끝 (사이드바 · 오른쪽 줄 왼쪽) */
    for (int k = 0; k < NPLS; k++) {
        int on = SIDEON == k && sw;
        ShowWindow(PLS[k].h, on ? SW_SHOW : SW_HIDE);
        if (on) MoveWindow(PLS[k].h, ER + 1, TBH + SC(36), sw - 1, (SFULL ? H - SBH : rt) - TBH - SC(36), TRUE);
    }
    ShowWindow(hTabs, TABH && !SMAX ? SW_SHOW : SW_HIDE);
    MoveWindow(hTabs, ex, TBH, ER > ex ? ER - ex : 1, TABH, TRUE);
    int ey = TBH + TABH, eh = rt - ey;
    MoveWindow(hGut, ex, ey, GUTW, eh, TRUE);
    MoveWindow(hEdit, ex + GUTW, ey, ER - ex - GUTW, eh, TRUE);
    MoveWindow(hView, ex, ey, ER - ex, eh, TRUE);
    for (int k = 0; k < NPLV; k++) MoveWindow(PLV[k].h, ex, ey, ER - ex, eh, TRUE); /* 코드 화면 교체 (API 2) */
    viewSync();
    ShowWindow(hLog, LOGV && !SFULL ? SW_SHOW : SW_HIDE);
    ShowWindow(hBtn[B_CLEAR], LOGV && !SFULL ? SW_SHOW : SW_HIDE);
    ShowWindow(hBtn[B_HIDE], LOGV && !SFULL ? SW_SHOW : SW_HIDE);
    dbgButtons();
    if (LOGV && !SFULL) {
        MoveWindow(hBtn[B_HIDE], rsx - SC(8) - SC(28), rt + SC(2), SC(28), SC(28), TRUE);
        MoveWindow(hBtn[B_CLEAR], rsx - SC(8) - SC(28) - SC(30), rt + SC(2), SC(28), SC(28), TRUE);
        {
            int dx =
                rsx - SC(8) - SC(28) - SC(30) - SC(12); /* 디버거로 멈췄을 때: 계속 · 다음 줄 · 들어가기 · 나가기 */
            for (int b = B_DOUT; b >= B_DCONT; b--) {
                HDC dc = GetDC(hMain);
                wchar_t t[64];
                GetWindowTextW(hBtn[b], t, 64);
                int bw = textW(dc, hFontBold, t) + SC(18);
                ReleaseDC(hMain, dc);
                dx -= bw + SC(4);
                MoveWindow(hBtn[b], dx, rt + SC(2), bw, SC(28), TRUE);
            }
        }
        MoveWindow(hLog, STW, H - SBH - lh, rsx - STW, lh, TRUE); /* (STW · SBH 는 API 2 hide 로 0 일 수 있음) */
    }
    ShowWindow(hPath, SBH ? SW_SHOW : SW_HIDE);
    MoveWindow(hPath, 0, H - SBH, W, SBH, TRUE);
    editMargins();
    InvalidateRect(hMain, NULL, FALSE);
}

/* 왼쪽 도구 창 줄의 아이콘 자리 */
/* 0 = 프로젝트 · 1 = 실행 창 · 2 + k = 플러그인 도구 창 k */
static RECT stripeIcon(int which, int H) {
    RECT r;
    r.left = SC(4);
    r.right = STW - SC(4);
    if (which == 0) {
        r.top = TBH + SC(6);
    } else if (which == 1) {
        r.top = H - SBH - SC(38);
    } else {
        r.top = TBH + SC(6) + (which - 1) * SC(36);
    }
    r.bottom = r.top + SC(32);
    return r;
}

/* 오른쪽 줄의 사이드바 아이콘 k */
static RECT sideIcon(int k, int W) {
    RECT r;
    r.left = W - RSTW + SC(4);
    r.right = W - SC(4);
    r.top = TBH + SC(6) + k * SC(34);
    r.bottom = r.top + SC(30);
    return r;
}

/* 사이드바 머리의 접기 단추 */
static RECT sideFold(int W) {
    RECT r;
    r.right = W - RSTW - SC(6);
    r.left = r.right - SC(28);
    r.top = TBH + SC(4);
    r.bottom = r.top + SC(28);
    return r;
}

/* 그 왼쪽: 전체화면 / 되돌리기 */
static RECT sideMaxR(int W) {
    RECT r = sideFold(W);
    r.right = r.left - SC(2);
    r.left = r.right - SC(28);
    return r;
}

static void plPaint(HDC dc, const RECT *r);
static void paintMain0(HDC dc);

/* 그림 아이콘 — 플러그인 아이콘이 "@이름" 이면 글자 대신 그림 (지금: @git = 주황 마름모 + 가지) · 모르는 이름 = 0 */
static int vecIcon(HDC dc, const wchar_t *ic, RECT r, int on) {
    if (!ic || wcscmp(ic, L"@git")) return 0;
    int w = r.right - r.left, h = r.bottom - r.top, sz = (w < h ? w : h) * 78 / 100, cx = r.left + w / 2,
        cy = r.top + h / 2, hs = sz / 2;
    COLORREF c = on ? RGB(240, 80, 50) : mix(TH.dim, RGB(240, 80, 50), 150), wc = on ? RGB(255, 255, 255) : TH.panel;
    POINT d[4] = {{cx, cy - hs}, {cx + hs, cy}, {cx, cy + hs}, {cx - hs, cy}};
    HBRUSH b = CreateSolidBrush(c);
    HPEN pn = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pn);
    Polygon(dc, d, 4);
    int t = sz / 9 < 2 ? 2 : sz / 9, dr = sz / 11 < 2 ? 2 : sz / 11;
    int ax = cx - sz * 12 / 100, ay = cy - sz * 20 / 100, bx = ax, by = cy + sz * 22 / 100, kx = cx + sz * 17 / 100,
        ky = cy - sz * 2 / 100;
    HPEN lp = CreatePen(PS_SOLID, t, wc);
    HBRUSH wb = CreateSolidBrush(wc);
    SelectObject(dc, lp);
    SelectObject(dc, wb);
    MoveToEx(dc, ax, ay - sz * 14 / 100, NULL);
    LineTo(dc, bx, by);
    MoveToEx(dc, ax, ay, NULL);
    LineTo(dc, kx, ky);
    SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, bx - dr, by - dr, bx + dr + 1, by + dr + 1);
    Ellipse(dc, kx - dr, ky - dr, kx + dr + 1, ky + dr + 1);
    Ellipse(dc, ax - dr, ay - dr, ax + dr + 1, ay + dr + 1);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(pn);
    DeleteObject(lp);
    DeleteObject(wb);
    return 1;
}

static void paintMain(HDC dc) {
    paintMain0(dc);
    RECT r;
    GetClientRect(hMain, &r);
    plPaint(dc, &r);
}

static void paintMain0(HDC dc) {
    RECT r;
    GetClientRect(hMain, &r);
    int W = r.right, H = r.bottom, pw = PWID, rt = runTop(H);
    /* 도구 막대 */
    fillRect(dc, 0, 0, W, TBH, TH.panel);
    fillRect(dc, 0, TBH - 1, W, 1, TH.line);
    if (SAFE && TBH) {
        int bw = textW(dc, hFontBold, T(S_SAFE_BADGE)) + SC(24), bh = SC(24);
        roundRect(dc, (W - bw) / 2, (TBH - bh) / 2, bw, bh, SC(6), RGB(0xc0, 0x30, 0x30), RGB(0xc0, 0x30, 0x30));
        textAt(dc, hFontBold, RGB(255, 255, 255), (W - bw) / 2, (TBH - bh) / 2, bw, bh, T(S_SAFE_BADGE),
               DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    /* 도구 창 줄 */
    fillRect(dc, 0, TBH, STW, H - TBH - SBH, TH.panel);
    fillRect(dc, STW - 1, TBH, 1, H - TBH - SBH, TH.line);
    if (STW)
        for (int k = 0; k < 2; k++) {
            RECT ic = stripeIcon(k, H);
            int on = k == 0 ? EXPL : LOGV;
            if (on)
                roundRect(dc, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, SC(6), TH.accent2, TH.accent2);
            textAt(dc, k == 0 ? hFontEmoji : hFontIcon, on ? TH.text : TH.dim, ic.left, ic.top, ic.right - ic.left,
                   ic.bottom - ic.top, k == 0 ? L"🗀" : L"▶", DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    if (STW)
        for (int k = 0; k < NPLP; k++) {
            RECT ic = stripeIcon(2 + k, H);
            int on = PANON == k; /* 플러그인 도구 창 */
            if (on)
                roundRect(dc, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, SC(6), TH.accent2, TH.accent2);
            if (!vecIcon(dc, PLP[k].icon, ic, on))
                textAt(dc, hFontEmoji, on ? TH.text : TH.dim, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top,
                       PLP[k].icon, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    /* 폴더 아래 창 아이콘 (Emulator 탭을 볼 때만) */
    if (STW && belowVis()) {
        RECT ic = stripeIcon(2 + NPLP, H);
        int on = BELOWSHOW;
        if (on) roundRect(dc, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, SC(6), TH.accent2, TH.accent2);
        textAt(dc, hFontIcon, on ? TH.text : TH.dim, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top,
               PLW[BELOWON].icon[0] ? PLW[BELOWON].icon : L"◇", DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    /* 프로젝트 도구 창 머리 */
    if (!pw) {
    } else if (EXPL) {
        fillRect(dc, STW, TBH, pw, rt - TBH, TH.panel);
        fillRect(dc, STW + pw - 1, TBH, 1, rt - TBH, TH.line);
        textAt(dc, hFontBold, TH.text, STW + SC(12), TBH, pw, SC(36), T(S_PROJECT),
               DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    } else if (BELOWSHOW && BELOWON >= 0) { /* 폴더 아래 창 머리 */
        fillRect(dc, STW, TBH, pw, rt - TBH, TH.panel);
        fillRect(dc, STW + pw - 1, TBH, 1, rt - TBH, TH.line);
        textAt(dc, hFontBold, TH.text, STW + SC(12), TBH, pw, SC(36), PLW[BELOWON].title,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    } else if (PANON >= 0) { /* 플러그인 도구 창 머리 */
        fillRect(dc, STW, TBH, pw, rt - TBH, TH.panel);
        fillRect(dc, STW + pw - 1, TBH, 1, rt - TBH, TH.line);
        textAt(dc, hFontBold, TH.text, STW + SC(12), TBH, pw, SC(36), PLP[PANON].title,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    /* 오른쪽 도구 창 줄 · 사이드바 머리 */
    if (RSTW) {
        int rsx = W - RSTW, sw = sideW(W);
        fillRect(dc, rsx, TBH, RSTW, H - TBH - SBH, TH.panel);
        fillRect(dc, rsx, TBH, 1, H - TBH - SBH, TH.line);
        for (int k = 0; k < NPLS; k++) {
            RECT ic = sideIcon(k, W);
            int on = SIDEON == k;
            if (on)
                roundRect(dc, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top, SC(6), TH.accent2, TH.accent2);
            textAt(dc, hFontIcon, on ? TH.text : TH.dim, ic.left, ic.top, ic.right - ic.left, ic.bottom - ic.top,
                   PLS[k].icon, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        if (sw) {
            int x0 = rsx - sw, sb = rt; /* 전체화면도 디버그 로그는 가리지 않음 */
            fillRect(dc, x0, TBH, sw, sb - TBH, TH.panel);
            fillRect(dc, x0, TBH, 1, sb - TBH, TH.line);
            fillRect(dc, x0, TBH + SC(36) - 1, sw, 1, TH.line);
            textAt(dc, hFontBold, TH.text, x0 + SC(12), TBH, sw - SC(78), SC(36), PLS[SIDEON].title,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            /* □ = 전체화면 · 겹친 □ = 되돌리기 (선으로 그림) */
            {
                RECT m = sideMaxR(W);
                int cx = (m.left + m.right) / 2, cy = (m.top + m.bottom) / 2, a = SC(5);
                HPEN pn = CreatePen(PS_SOLID, SC(1) > 1 ? SC(1) : 1, TH.dim);
                HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
                if (SMAX) {
                    Rectangle(dc, cx - a, cy - a + SC(3), cx + a - SC(3), cy + a + 1);
                    MoveToEx(dc, cx - a + SC(3), cy - a + SC(3), NULL);
                    LineTo(dc, cx - a + SC(3), cy - a);
                    LineTo(dc, cx + a, cy - a);
                    LineTo(dc, cx + a, cy + a - SC(3));
                    LineTo(dc, cx + a - SC(3), cy + a - SC(3));
                } else Rectangle(dc, cx - a, cy - a, cx + a + 1, cy + a + 1);
                SelectObject(dc, op);
                SelectObject(dc, ob);
                DeleteObject(pn);
            }
            /* — = 접기 (IntelliJ 의 Hide 와 같은 자리) */
            RECT f = sideFold(W);
            textAt(dc, hFontIcon, TH.dim, f.left, f.top, f.right - f.left, f.bottom - f.top, L"\u2014",
                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }
    /* 실행 창 머리 */
    if (LOGV) {
        fillRect(dc, STW, rt, W - RSTW - STW, PHEAD, TH.panel);
        fillRect(dc, STW, rt, W - RSTW - STW, 1, TH.line);
        textAt(dc, hFontBold, TH.text, STW + SC(12), rt, W, PHEAD, T(S_LOG), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
}

static void editColors(void) {
    SendMessageW(hEdit, EM_SETBKGNDCOLOR, 0, TH.bg);
    SendMessageW(hLog, EM_SETBKGNDCOLOR, 0, TH.bg);
    CHARFORMAT2W cf;
    ZeroMemory(&cf, sizeof cf);
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = CR_CODE;
    SendMessageW(hEdit, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
    SendMessageW(hLog, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
    SendMessageW(hTree, TVM_SETBKCOLOR, 0, TH.panel);
    SendMessageW(hTree, TVM_SETTEXTCOLOR, 0, TH.text);
    SendMessageW(hTree, TVM_SETLINECOLOR, 0, TH.panel2);
}

static void applyTheme(void) {
    themeSet(themeNow());
    editColors();
    recolor();
    {
        wchar_t t[8];
        _snwprintf(t, 8, L"%d", themeNow());
        t[7] = 0;
        plFire(JDH_EV_THEME, t);
    }
    darkTitle(hMain);
    darkScroll(hEdit);
    darkScroll(hLog);
    darkScroll(hAc);
    darkScroll(hTree);
    RedrawWindow(hMain, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

static void btnTexts(void) {
    SetWindowTextW(hBtn[B_SHELL], T(S_SHELL));
    SetWindowTextW(hBtn[B_DEBUG], L"🐞");
    SetWindowTextW(hBtn[B_DCONT], T(S_DCONT));
    SetWindowTextW(hBtn[B_DOVER], T(S_DOVER));
    SetWindowTextW(hBtn[B_DINTO], T(S_DINTO));
    SetWindowTextW(hBtn[B_DOUT], T(S_DOUT));
    SetWindowTextW(hBtn[B_RUN], L"▶");
    SetWindowTextW(hBtn[B_STOP], L"■");
    SetWindowTextW(hBtn[B_CHECK], L"✓");
    SetWindowTextW(hBtn[B_MENU], L"☰");
    SetWindowTextW(hBtn[B_SET], L"⚙");
    SetWindowTextW(hBtn[B_ADDFILE], L"+");
    SetWindowTextW(hBtn[B_ADDDIR], L"🗀");
    SetWindowTextW(hBtn[B_RENAMEB], L"✎");
    SetWindowTextW(hBtn[B_DELB], L"🗑");
    SetWindowTextW(hBtn[B_MOREB], L"⋯");
    projTips();
    SetWindowTextW(hBtn[B_CLEAR], L"⌫");
    SetWindowTextW(hBtn[B_HIDE], L"—");
    SetWindowTextW(hBtn[B_PROJ], PROJ[0] ? baseName(PROJ) : T(S_TITLE_NONE));
    SetWindowTextW(hBtn[B_WNEW], T(S_NEWP));
    SetWindowTextW(hBtn[B_WOPEN], T(S_OPENBTN));
    SetWindowTextW(hBtn[B_MFILE], T(S_MB_FILE));
    SetWindowTextW(hBtn[B_MEDIT], T(S_MB_EDIT));
    SetWindowTextW(hBtn[B_MVIEW], T(S_MB_VIEW));
    SetWindowTextW(hBtn[B_MSET], T(S_MB_SET));
}

static void applyLang(void) {
    if (CFG.lang >= 0) LANG = CFG.lang;
    uiLangApply();
    btnTexts();
    findDocs();
    NACI = 0;
    acLoad();
    treeReload();
    setTitle();
    layout();
    RedrawWindow(hMain, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
