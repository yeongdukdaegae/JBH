/* d15_settings.c — 설정 창
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= ☰ → 설정 (웹 판과 같은 항목: 언어 · 램 한도 · UI) ================= */
static void applyLang(void);
static void applyTheme(void);
static int sTab;
static HWND sTabB[5];
static HWND sDsync[5], sAuto[5], sAmbName, sAmbPlay, sAmbVol, sProjVol, sAmbVolL, sProjVolL; /* 자동 저장 · 사운드 탭 */
static const int AUTOSAVE_OPT[5] = {0, 1, 2, 5, 10};
static const int DIRSYNC_OPT[5] = {0, 1, 3, 10, 30};
static HWND sLang, sTheme[3], sRamSeg[2], sRamSl, sRamVal, sSepCon, sMajor, sExp;
static int sReopen, sRamTyping, sRestart;

/* 슬라이더 (직접 그림): 값 = 1 ~ 64 (× 128 MB) · 끌거나 ← → 로 · 바뀌면 부모에 WM_COMMAND (코드 1) */
static int slVal(HWND h) { return (int)GetWindowLongPtrW(h, GWLP_USERDATA); }

/* 범위 (기본 1 ~ 64 · 볼륨 0 ~ 100) */
static int slMin(HWND h) {
    HANDLE v = GetPropW(h, L"slmin1");
    return v ? (int)(INT_PTR)v - 1 : 1;
}

static int slMax(HWND h) {
    HANDLE v = GetPropW(h, L"slmax");
    return v ? (int)(INT_PTR)v : 64;
}

static void slSet(HWND h, int v, int notify) {
    if (v < slMin(h)) v = slMin(h);
    if (v > slMax(h)) v = slMax(h);
    if (v == slVal(h)) return;
    SetWindowLongPtrW(h, GWLP_USERDATA, v);
    InvalidateRect(h, NULL, FALSE);
    if (notify) SendMessageW(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), 1), (LPARAM)h);
}

static LRESULT CALLBACK SliderProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    RECT r;
    GetClientRect(h, &r);
    int pad = SC(8), W = r.right - 2 * pad;
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC wdc = BeginPaint(h, &ps);
            HDC dc = CreateCompatibleDC(wdc);
            HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom);
            HGDIOBJ ob = SelectObject(dc, bm);
            int on = IsWindowEnabled(h), v = slVal(h), cy = r.bottom / 2, lo = slMin(h),
                span = slMax(h) - lo > 0 ? slMax(h) - lo : 1, x = pad + (int)((long long)W * (v - lo) / span);
            fillRect(dc, 0, 0, r.right, r.bottom, TH.panel);
            roundRect(dc, pad, cy - SC(2), W, SC(4), SC(4), TH.panel2, TH.panel2);
            if (on) roundRect(dc, pad, cy - SC(2), x - pad, SC(4), SC(4), TH.accent, TH.accent);
            roundRect(dc, x - SC(7), cy - SC(7), SC(14), SC(14), SC(14), on ? TH.text : TH.panel2,
                      on ? TH.text : mix(TH.panel, TH.text, 80));
            if (GetFocus() == h) {
                RECT f = {1, 1, r.right - 1, r.bottom - 1};
                DrawFocusRect(dc, &f);
            }
            BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
            SelectObject(dc, ob);
            DeleteObject(bm);
            DeleteDC(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_LBUTTONDOWN: SetFocus(h); SetCapture(h); /* 이어서 */
        case WM_MOUSEMOVE:
            if (msg == WM_MOUSEMOVE && GetCapture() != h) return 0;
            {
                int x = GET_X_LPARAM(lp) - pad, lo = slMin(h), span = slMax(h) - lo;
                slSet(h, lo + (int)(((long long)x * span + W / 2) / (W > 0 ? W : 1)), 1);
            }
            return 0;
        case WM_LBUTTONUP:
            if (GetCapture() == h) ReleaseCapture();
            return 0;
        case WM_GETDLGCODE: return DLGC_WANTARROWS;
        case WM_KEYDOWN:
            if (wp == VK_LEFT || wp == VK_DOWN) slSet(h, slVal(h) - 1, 1);
            else if (wp == VK_RIGHT || wp == VK_UP) slSet(h, slVal(h) + 1, 1);
            else if (wp == VK_HOME) slSet(h, slMin(h), 1);
            else if (wp == VK_END) slSet(h, slMax(h), 1);
            return 0;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
        case WM_ENABLE: InvalidateRect(h, NULL, FALSE); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void ramShow(void) { /* 램 한도 칸: 자동이면 슬라이더 · 숫자 칸을 끔 */
    int custom = CFG.ram != 0, mb = custom ? CFG.ram : slVal(sRamSl) * 128;
    SetWindowLongPtrW(sRamSeg[0], GWLP_USERDATA, custom ? BS_J_SEGOFF : BS_J_SEGON);
    SetWindowLongPtrW(sRamSeg[1], GWLP_USERDATA, custom ? BS_J_SEGON : BS_J_SEGOFF);
    EnableWindow(sRamSl, custom);
    EnableWindow(sRamVal, custom);
    if (!sRamTyping) {
        wchar_t t[16];
        _snwprintf(t, 16, L"%d", mb);
        t[15] = 0;
        sRamTyping = 1;
        SetWindowTextW(sRamVal, t);
        sRamTyping = 0;
    }
    InvalidateRect(sRamSeg[0], NULL, FALSE);
    InvalidateRect(sRamSeg[1], NULL, FALSE);
}

/* 숫자 칸: 치는 동안 128 ~ 8192 안이면 바로 반영 (슬라이더도 옮김) · 칸을 떠나거나 닫을 때 범위로 맞춤 */
static void ramTyped(int final) {
    if (!CFG.ram) return;
    wchar_t t[16];
    GetWindowTextW(sRamVal, t, 16);
    int v = _wtoi(t);
    if (final) {
        if (v < 128) v = 128;
        if (v > 8192) v = 8192;
    } else if (v < 128 || v > 8192) return;
    CFG.ram = v;
    cfgSave();
    slSet(sRamSl, (v + 64) / 128, 0);
    if (final) ramShow();
}

/* 설정 탭: 표시 · 기능 · 패치 노트 — 칸마다 "jbtab" 속성 (1 + 탭 번호 · 0 = 늘 보임) */
static void tabMark(HWND d, int t) {
    for (HWND k = GetWindow(d, GW_CHILD); k; k = GetWindow(k, GW_HWNDNEXT))
        if (!GetPropW(k, L"jbtab")) SetPropW(k, L"jbtab", (HANDLE)(INT_PTR)(t + 1));
}

static void setTab(HWND d, int t) {
    sTab = t;
    for (HWND k = GetWindow(d, GW_CHILD); k; k = GetWindow(k, GW_HWNDNEXT)) {
        int m = (int)(INT_PTR)GetPropW(k, L"jbtab");
        if (m > 0 && m < 9) ShowWindow(k, m == t + 1 ? SW_SHOWNA : SW_HIDE);
    }
    static const int TABPOS[5] = {0, 1, 3, 4, 2}; /* 탭 번호 → 단추 자리 (사운드 = 셋째 단추) */
    for (int i = 0; i < 5; i++)
        if (sTabB[i]) {
            SetWindowLongPtrW(sTabB[i], GWLP_USERDATA, i == TABPOS[t < 0 || t > 4 ? 0 : t] ? BS_J_SEGON : BS_J_SEGOFF);
            InvalidateRect(sTabB[i], NULL, FALSE);
        }
}

/* 버그 제보 탭: 환경 정보 (판 · Windows · 언어 · 테마 · 배율 · 플러그인) — 경로 · 프로젝트 이름은 넣지 않음 */
static void bugInfo(wchar_t *o, int n) {
    DWORD ma = 0, mi = 0, bu = 0;
    {
        typedef LONG(WINAPI * RGV)(OSVERSIONINFOW *);
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        RGV f = nt ? (RGV)(void *)GetProcAddress(nt, "RtlGetVersion") : NULL;
        OSVERSIONINFOW vi;
        ZeroMemory(&vi, sizeof vi);
        vi.dwOSVersionInfoSize = sizeof vi;
        if (f && !f(&vi)) {
            ma = vi.dwMajorVersion;
            mi = vi.dwMinorVersion;
            bu = vi.dwBuildNumber;
        }
    }
    static const wchar_t *tn[3] = {L"default", L"dark", L"light"};
    int th = themeNow();
    wchar_t pl[600] = L"";
    for (int i = 0; i < NPLG; i++)
        if (PLG[i].on) {
            if (pl[0]) wcsncat(pl, L", ", 599 - wcslen(pl));
            wcsncat(pl, PLG[i].name, 599 - wcslen(pl));
            if (!PLG[i].mod) wcsncat(pl, L" (not loaded)", 599 - wcslen(pl));
        }
    _snwprintf(
        o, n,
        L"JawBreaker Dev. %ls (JDH %ls · engine 1.9.3)\r\nWindows %lu.%lu.%lu (%ls)\r\nUI: %ls · theme %ls · scale %d%%\r\nplugins: %ls%ls",
        JDH_VER_W, JDH_VER_W, ma, mi, bu, sizeof(void *) == 8 ? L"x64" : L"x86", LANGCODE[LANG],
        th < 3 ? tn[th] : PTSEL, DPI * 100 / 96, pl[0] ? pl : L"-", SAFE ? L" · safe mode" : L"");
    o[n - 1] = 0;
}

static void bugCopy(HWND d) {
    wchar_t t[1200];
    bugInfo(t, 1200);
    size_t b = (wcslen(t) + 1) * sizeof(wchar_t);
    if (!OpenClipboard(d)) return;
    EmptyClipboard();
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, b);
    if (g) {
        memcpy(GlobalLock(g), t, b);
        GlobalUnlock(g);
        if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
    }
    CloseClipboard();
    status(L"%ls", T(S_BUG_COPIED));
}

static void bugOpen(void) { /* 새 이슈 창: 본문 = 적을 칸 + 환경 정보 (UTF-8 퍼센트 인코딩) */
    wchar_t t[1200], body[1600];
    bugInfo(t, 1200);
    _snwprintf(
        body, 1600,
        L"### 무엇을 했나요 / What I did\n\n\n### 기대한 것 / Expected\n\n\n### 실제로 일어난 것 / What happened\n\n\n### 환경 / Environment\n```\n%ls\n```\n",
        t);
    body[1599] = 0;
    for (wchar_t *q = body; *q; q++)
        if (*q == L'\r') *q = L' ';
    char u8[6000];
    WideCharToMultiByte(CP_UTF8, 0, body, -1, u8, sizeof u8, NULL, NULL);
    u8[sizeof u8 - 1] = 0;
    static char url[20000];
    int k = snprintf(url, sizeof url, "https://github.com/yeongdukdaegae/jbh/issues/new?body=");
    for (unsigned char *c = (unsigned char *)u8; *c && k < (int)sizeof url - 4; c++) {
        if (isalnum(*c) || strchr("-_.~", *c)) url[k++] = (char)*c;
        else k += snprintf(url + k, 4, "%%%02X", *c);
    }
    url[k] = 0;
    ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
}

static HWND sFont;
static void codeFontApply(int face);

static void fontComboFill(void) { /* 기본 고정폭 글꼴 + 가져온 글꼴 (fonts 폴더) + 지금 글꼴 */
    if (!sFont) return;
    SendMessageW(sFont, CB_RESETCONTENT, 0, 0);
    const wchar_t *base[] = {L"Consolas", L"Cascadia Mono", L"Courier New", L"Lucida Console"};
    for (int i = 0; i < 4; i++) SendMessageW(sFont, CB_ADDSTRING, 0, (LPARAM)base[i]);
    wchar_t d[MAX_PATH], q[MAX_PATH];
    if (appPath(L"fonts", d)) {
        _snwprintf(q, MAX_PATH, L"%ls\\*", d);
        q[MAX_PATH - 1] = 0;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(q, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                wchar_t p[MAX_PATH], fam[LF_FACESIZE];
                _snwprintf(p, MAX_PATH, L"%ls\\%ls", d, fd.cFileName);
                p[MAX_PATH - 1] = 0;
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fontFamily(p, fam) &&
                    SendMessageW(sFont, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)fam) == CB_ERR)
                    SendMessageW(sFont, CB_ADDSTRING, 0, (LPARAM)fam);
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    LRESULT k = SendMessageW(sFont, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)CODEFACE);
    if (k == CB_ERR) k = SendMessageW(sFont, CB_ADDSTRING, 0, (LPARAM)CODEFACE);
    SendMessageW(sFont, CB_SETCURSEL, k, 0);
}

static void fontUse(const wchar_t *fam) {
    codeFaceSet(fam);
    cfgSave();
    codeFontApply(1);
    recolor();
    status(T(S_FONT_SET), CODEFACE);
}

static int fontImport(HWND d) { /* 글꼴 파일 고르기 → fonts 폴더로 복사 → 이 프로세스에 등록 → 편집기에 적용 */
    wchar_t f[MAX_PATH];
    OPENFILENAMEW o;
    ZeroMemory(&o, sizeof o);
    f[0] = 0;
    o.lStructSize = sizeof o;
    o.hwndOwner = d;
    o.lpstrFile = f;
    o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"Font (*.ttf; *.otf; *.ttc)\0*.ttf;*.otf;*.ttc\0\0";
    o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&o)) return 0;
    wchar_t fam[LF_FACESIZE];
    if (!fontFamily(f, fam)) {
        MessageBoxW(d, T(S_FONT_BAD), L"JawBreaker Dev.", MB_ICONWARNING);
        return 0;
    }
    wchar_t dir[MAX_PATH], dst[MAX_PATH];
    if (!appPath(L"fonts", dir)) return 0;
    CreateDirectoryW(dir, NULL);
    const wchar_t *nm = wcsrchr(f, L'\\');
    nm = nm ? nm + 1 : f;
    _snwprintf(dst, MAX_PATH, L"%ls\\%ls", dir, nm);
    dst[MAX_PATH - 1] = 0;
    if (_wcsicmp(f, dst)) CopyFileW(f, dst, FALSE);
    AddFontResourceExW(dst, FR_PRIVATE, 0);
    fontUse(fam);
    fontComboFill();
    return 0;
}

static int setCmd(HWND d, int id, int code) {
    if (id == ID_D_FIRST + 160 && code == CBN_SELCHANGE) {
        int k = (int)SendMessageW(sFont, CB_GETCURSEL, 0, 0);
        wchar_t fam[LF_FACESIZE];
        if (k >= 0 && SendMessageW(sFont, CB_GETLBTEXTLEN, k, 0) < LF_FACESIZE) {
            SendMessageW(sFont, CB_GETLBTEXT, k, (LPARAM)fam);
            if (wcscmp(fam, CODEFACE)) fontUse(fam);
        }
        return 0;
    }
    if (id == ID_D_FIRST + 161) return fontImport(d);
    if (id == ID_D_FIRST && code == CBN_SELCHANGE) {
        int k = (int)SendMessageW(sLang, CB_GETCURSEL, 0, 0);
        if (k >= 0 && k < 5 && k != LANG) {
            CFG.lang = k;
            cfgSave();
            applyLang();
            sReopen = 1;
            return 1;
        }
        return 0;
    }
    if (id >= ID_D_FIRST + 2 && id <= ID_D_FIRST + 4) { /* 테마 */
        int t = id - ID_D_FIRST - 2;
        if (t == themeNow()) return 0;
        CFG.mono = t;
        PTSEL[0] = 0;
        cfgSave();
        applyTheme();
        sReopen = 1;
        return 1; /* 창도 새 색으로 다시 엶 */
    }
    if (id >= ID_D_FIRST + 80 && id < ID_D_FIRST + 80 + NPOPT) { /* 플러그인 표시 설정 */
        PlOpt *o = &POPT[id - ID_D_FIRST - 80];
        o->val = !o->val;
        cfgSave();
        HWND b = GetDlgItem(d, id);
        if (b) {
            SetWindowLongPtrW(b, GWLP_USERDATA, o->val ? BS_J_CHKON : BS_J_CHKOFF);
            InvalidateRect(b, NULL, FALSE);
        }
        plFire(JDH_EV_OPTION, o->key);
        return 0;
    }
    if (id >= ID_D_FIRST + 60 && id < ID_D_FIRST + 60 + NPTH) { /* 플러그인 테마 (API 2 theme) */
        int k = id - ID_D_FIRST - 60;
        if (themeNow() == 3 + k) return 0;
        wcscpy(PTSEL, PTH[k].name);
        cfgSave();
        applyTheme();
        sReopen = 1;
        return 1;
    }
    if (id == ID_D_FIRST + 5 || id == ID_D_FIRST + 6) {
        CFG.ram = id == ID_D_FIRST + 5 ? 0 : slVal(sRamSl) * 128;
        cfgSave();
        ramShow();
        return 0;
    }
    if (id == ID_D_FIRST + 7 && code == 1) {
        CFG.ram = slVal(sRamSl) * 128;
        cfgSave();
        ramShow();
        return 0;
    }
    if (id == ID_D_FIRST + 8 && !sRamTyping) {
        if (code == EN_CHANGE) {
            sRamTyping = 1;
            ramTyped(0);
            sRamTyping = 0;
        } else if (code == EN_KILLFOCUS) ramTyped(1);
        return 0;
    }
    if (id == ID_D_FIRST + 45) {
        UPD_MAJOR = !UPD_MAJOR;
        cfgSave();
        SetWindowLongPtrW(sMajor, GWLP_USERDATA, UPD_MAJOR ? BS_J_CHKON : BS_J_CHKOFF);
        InvalidateRect(sMajor, NULL, FALSE);
        return 0;
    }
    if (id == ID_D_FIRST + 9) {
        CFG.sepCon = !CFG.sepCon;
        cfgSave();
        SetWindowLongPtrW(sSepCon, GWLP_USERDATA, CFG.sepCon ? BS_J_CHKON : BS_J_CHKOFF);
        InvalidateRect(sSepCon, NULL, FALSE);
        return 0;
    }
    if (id == ID_D_FIRST + 30) {
        wchar_t dir[MAX_PATH];
        plDir(dir);
        if (dir[0]) {
            wchar_t up[MAX_PATH];
            wcscpy(up, dir);
            wchar_t *sl = wcsrchr(up, L'\\');
            if (sl) {
                *sl = 0;
                CreateDirectoryW(up, NULL);
            }
            CreateDirectoryW(dir, NULL);
            ShellExecuteW(NULL, L"explore", dir, NULL, NULL, SW_SHOWNORMAL);
        }
        return 0;
    }
    if (id == ID_D_FIRST + 31) {
        if (cmdRepair()) {
            sRestart = 1;
            return 1;
        }
        return 0;
    }
    /* 시범적 기능 (저장 및 재시작에서 기억) */
    if (id == ID_D_FIRST + 46) {
        EXP_SET = !EXP_SET;
        SetWindowLongPtrW(sExp, GWLP_USERDATA, EXP_SET ? BS_J_CHKON : BS_J_CHKOFF);
        InvalidateRect(sExp, NULL, FALSE);
        return 0;
    }
    /* 저장 및 재시작 (파일은 askSaveAll · 안전 모드도 풀림) */
    if (id == ID_D_FIRST + 39) {
        plSaveList();
        cfgSave();
        sRestart = 1;
        return 1;
    }
    if (id == ID_D_FIRST + 32) {
        cmdPlApply(d);
        return sRestart;
    } /* 적용 창의 「저장 및 재시작」 */
    /* 플러그인 설정 단추 (host->setting) */
    if (id >= ID_D_FIRST + 120 && id < ID_D_FIRST + 120 + NPLSET) {
        PlSet *ps = &PLSET[id - ID_D_FIRST - 120];
        if (ps->fn) ps->fn(ps->ud);
        return 0;
    }
    if (id == ID_D_FIRST + 37) {
        cmdImportant(d);
        return sRestart;
    }
    if (SAFE && id == ID_D_FIRST + 36) { /* 안전 모드: 전부 초기화 */
        if (MessageBoxW(d, T(S_PL_RESET_ASK), L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONWARNING) != IDOK) return 0;
        wchar_t dir[MAX_PATH], lp[MAX_PATH];
        plDir(dir);
        plListPath(lp);
        if (dir[0]) plTrash(dir);
        if (lp[0]) DeleteFileW(lp);
        sReopen = 1;
        return 1;
    }
    if (id >= ID_D_FIRST + 170 && id <= ID_D_FIRST + 174) { /* 폴더 새로고침 간격 */
        DIRSYNC = DIRSYNC_OPT[id - ID_D_FIRST - 170];
        cfgSave();
        dirsyncArm();
        for (int i = 0; i < 5; i++)
            if (sDsync[i]) {
                SetWindowLongPtrW(sDsync[i], GWLP_USERDATA, DIRSYNC == DIRSYNC_OPT[i] ? BS_J_SEGON : BS_J_SEGOFF);
                InvalidateRect(sDsync[i], NULL, FALSE);
            }
        return 0;
    }
    if (id >= ID_D_FIRST + 140 && id <= ID_D_FIRST + 144) { /* 자동 저장 간격 */
        AUTOSAVE = AUTOSAVE_OPT[id - ID_D_FIRST - 140];
        cfgSave();
        autosaveArm();
        for (int i = 0; i < 5; i++)
            if (sAuto[i]) {
                SetWindowLongPtrW(sAuto[i], GWLP_USERDATA, AUTOSAVE == AUTOSAVE_OPT[i] ? BS_J_SEGON : BS_J_SEGOFF);
                InvalidateRect(sAuto[i], NULL, FALSE);
            }
        return 0;
    }
    if (id == ID_D_FIRST + 150) { /* 앰비언트 파일 고르기 → 바로 틂 */
        wchar_t f[MAX_PATH] = L"";
        OPENFILENAMEW of;
        ZeroMemory(&of, sizeof of);
        of.lStructSize = sizeof of;
        of.hwndOwner = d;
        of.lpstrFilter = L"mp3 · wav · wma · m4a\0*.mp3;*.wav;*.wma;*.m4a;*.aac\0*.*\0*.*\0";
        of.lpstrFile = f;
        of.nMaxFile = MAX_PATH;
        of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&of)) return 0;
        wcsncpy(AMBPATH, f, MAX_PATH - 1);
        AMBPATH[MAX_PATH - 1] = 0;
        AMBON = ambPlay();
        if (!AMBON) msgf(MB_ICONWARNING, T(S_AMB_FAIL), f);
        cfgSave();
        sReopen = 1;
        return 1;
    }
    if (id == ID_D_FIRST + 151) {
        if (AMBPLAYING || AMBPAUSED) {
            ambClose();
            AMBON = 0;
        } else {
            AMBON = ambPlay();
            if (!AMBON && AMBPATH[0]) msgf(MB_ICONWARNING, T(S_AMB_FAIL), AMBPATH);
        }
        cfgSave();
        sReopen = 1;
        return 1;
    }
    if (id == ID_D_FIRST + 152) {
        ambClose();
        AMBON = 0;
        AMBPATH[0] = 0;
        cfgSave();
        sReopen = 1;
        return 1;
    }
    if ((id == ID_D_FIRST + 153 || id == ID_D_FIRST + 154) && code == 1) { /* 볼륨 (끄는 동안 바로) */
        int k = id - ID_D_FIRST - 153, v = slVal(k ? sProjVol : sAmbVol);
        wchar_t t[16];
        _snwprintf(t, 16, L"%d%%", v);
        t[15] = 0;
        SetWindowTextW(k ? sProjVolL : sAmbVolL, t);
        if (k) {
            PROJVOL = v;
            projVolEnv();
        } else {
            AMBVOL = v;
            ambVolApply();
        }
        cfgSave();
        return 0;
    }
    if (id == ID_D_FIRST + 47) {
        setTab(d, 4);
        return 0;
    } /* 사운드 탭 */
    if (id >= ID_D_FIRST + 33 && id <= ID_D_FIRST + 35) {
        setTab(d, id - ID_D_FIRST - 33);
        return 0;
    }
    if (id == ID_D_FIRST + 41) {
        setTab(d, 3);
        return 0;
    } /* 버그 제보 탭 */
    if (id == ID_D_FIRST + 42) {
        bugOpen();
        return 0;
    }
    if (id == ID_D_FIRST + 43) {
        bugCopy(d);
        return 0;
    }
    if (id == IDOK) ramTyped(1);
    return id == IDOK;
}

/* .jbp 설치 (중요 설정의 단추 · 창에 끌어다 놓기): 확인 → 정보 + 긴 경고 창 → plugins\<id>\ 에 풂 · 1 = 설치함 */
static int dlgRunOver(HWND owner, HWND d, DlgCtx *c) { /* 다른 창 위에 띄우는 dlgRun */
    EnableWindow(owner, FALSE);
    ShowWindow(d, SW_SHOW);
    MSG m;
    while (!c->done && GetMessageW(&m, NULL, 0, 0)) {
        if (m.message == WM_KEYDOWN && m.wParam == VK_ESCAPE) {
            c->result = IDCANCEL;
            break;
        }
        if (!IsDialogMessageW(d, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    EnableWindow(owner, TRUE);
    DestroyWindow(d);
    SetForegroundWindow(owner);
    return c->result;
}

static int jbpDlgCmd(HWND d, int id, int code) {
    (void)d;
    (void)code;
    return id == IDOK || id == IDCANCEL;
}

static HWND buildJbpInstall(DlgCtx *c, const JbpInfo *in) {
    int W = SC(560), M = SC(20), y = SC(18), fw = W - 2 * M;
    wchar_t t[1200], a[600];
    HWND d = dlgNew(T(S_JBP_TITLE), W, SC(500), c);
    MultiByteToWideChar(CP_UTF8, 0, in->name, -1, a, 300);
    _snwprintf(t, 1200, L"%ls   %hs", a, in->version);
    t[1199] = 0;
    {
        HWND h = dlgLabel(d, M, y, fw, SC(24), t, 0);
        SendMessageW(h, WM_SETFONT, (WPARAM)hFontBold, TRUE);
    }
    y += SC(28);
    {
        wchar_t au[200] = L"";
        MultiByteToWideChar(CP_UTF8, 0, in->author, -1, au, 200);
        _snwprintf(t, 1200, L"id %hs%ls%ls%ls", in->id, au[0] ? L"  ·  " : L"", au[0] ? T(S_JBP_BY) : L"",
                   au[0] ? L" " : L"");
        t[1199] = 0;
        wcsncat(t, au, 1199 - wcslen(t));
        dlgLabel(d, M, y, fw, SC(20), t, 1);
        y += SC(24);
    }
    if (in->desc[0]) {
        MultiByteToWideChar(CP_UTF8, 0, in->desc, -1, a, 600);
        a[599] = 0;
        dlgLabel(d, M, y, fw, SC(40), a, 0);
        y += SC(46);
    }
    /* 지원 Dev. 판 밖 */
    if (jbpVerFit(in, JDH_VERSION)) {
        wchar_t r[64];
        _snwprintf(r, 64, L"%hs ~ %hs", in->jdhMin, in->jdhMax);
        r[63] = 0;
        _snwprintf(t, 1200, T(S_JBP_VERBAD), JDH_VER_W, r);
        t[1199] = 0;
        dlgLabel(d, M, y, fw, SC(40), t, 2);
        y += SC(44);
    }
    y += SC(6);
    dlgLabel(d, M, y, fw, SC(22), T(S_JBP_WARN_H), 2);
    y += SC(28);
    dlgLabel(d, M, y, fw, SC(190), T(S_JBP_WARN), 0);
    y += SC(196);
    dlgButton(d, IDCANCEL, W - M - SC(170) - SC(8) - SC(88), y, SC(88), SC(30), T(S_CANCELB), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(170), y, SC(170), SC(30), T(S_JBP_GO), BS_J_PRIMARY);
    y += SC(30) + SC(16);
    dlgFit(d, y);
    return d;
}

typedef struct {
    wchar_t dir[MAX_PATH];
} JbpDst;

static int jbpPutWin(void *ud, const char *rel, const uint8_t *data, size_t len) {
    JbpDst *ds = ud;
    wchar_t r[MAX_PATH], p[MAX_PATH];
    MultiByteToWideChar(CP_UTF8, 0, rel, -1, r, MAX_PATH);
    r[MAX_PATH - 1] = 0;
    _snwprintf(p, MAX_PATH, L"%ls\\%ls", ds->dir, r);
    p[MAX_PATH - 1] = 0;
    /* 중간 폴더 */
    for (wchar_t *q = p + wcslen(ds->dir) + 1; *q; q++)
        if (*q == L'/') {
            *q = 0;
            CreateDirectoryW(p, NULL);
            *q = L'\\';
        }
    if (!data) {
        CreateDirectoryW(p, NULL);
        return 0;
    }
    return !writeFileA(p, (const char *)data, (DWORD)len);
}

static void plDelTree(const wchar_t *dir);

static int plInstallJbp(HWND owner, const wchar_t *file) {
    DWORD n = 0;
    char *z = readFileA(file, &n);
    char err[400];
    wchar_t m[800];
    JbpInfo in;
    if (!z || jbpCheck((const uint8_t *)z, n, &in, JDH_PLUGIN_API, err, sizeof err)) {
        if (!z) snprintf(err, sizeof err, "%s", "-");
        wchar_t we[400];
        MultiByteToWideChar(CP_UTF8, 0, err, -1, we, 400);
        we[399] = 0;
        _snwprintf(m, 800, T(S_JBP_BAD), we);
        m[799] = 0;
        MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONERROR);
        free(z);
        return 0;
    }
    wchar_t wid[64];
    MultiByteToWideChar(CP_UTF8, 0, in.id, -1, wid, 64);
    wid[63] = 0;
    /* 불러온 것 = DLL 이 잠겨 있음 → _new 에 받아 두고 다시 열 때 바꿈 */
    plScan();
    for (int i = 0; i < NPLG; i++)
        if (PLG[i].pendDel && !PLG[i].mod && !_wcsicmp(PLG[i].name, wid))
            plPendSet(wid, 0); /* 지울 예정이던 것을 다시 설치 = 지우지 않음 */
    int busy = 0;
    wchar_t btitle[128] = L"";
    for (int i = 0; i < NPLG; i++)
        if (PLG[i].mod && !_wcsicmp(PLG[i].name, wid)) {
            busy = 1;
            wcsncpy(btitle, PLG[i].title, 127);
        }
    DlgCtx c = {0, 0, jbpDlgCmd};
    if (dlgRunOver(owner, buildJbpInstall(&c, &in), &c) != IDOK) {
        free(z);
        return 0;
    }
    JbpDst ds;
    wchar_t pd[MAX_PATH];
    plDir(pd);
    if (!pd[0]) {
        free(z);
        return 0;
    }
    {
        wchar_t up[MAX_PATH];
        wcscpy(up, pd);
        wchar_t *sl = wcsrchr(up, L'\\');
        if (sl) {
            *sl = 0;
            CreateDirectoryW(up, NULL);
        }
        CreateDirectoryW(pd, NULL);
    }
    if (busy) {
        wchar_t nd[MAX_PATH];
        _snwprintf(nd, MAX_PATH, L"%ls\\_new", pd);
        nd[MAX_PATH - 1] = 0;
        CreateDirectoryW(nd, NULL);
        _snwprintf(ds.dir, MAX_PATH, L"%ls\\_new\\%ls", pd, wid);
    } else _snwprintf(ds.dir, MAX_PATH, L"%ls\\%ls", pd, wid);
    ds.dir[MAX_PATH - 1] = 0;
    /* 같은 id = 새 판으로 */
    if (GetFileAttributesW(ds.dir) != INVALID_FILE_ATTRIBUTES) {
        plDelTree(ds.dir);
        RemoveDirectoryW(ds.dir);
    }
    CreateDirectoryW(ds.dir, NULL);
    if (jbpExtract((const uint8_t *)z, n, jbpPutWin, &ds, err, sizeof err)) {
        wchar_t we[400];
        MultiByteToWideChar(CP_UTF8, 0, err, -1, we, 400);
        we[399] = 0;
        _snwprintf(m, 800, T(S_JBP_BAD), we);
        m[799] = 0;
        MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONERROR);
        free(z);
        return 0;
    }
    free(z);
    wchar_t wn[128];
    MultiByteToWideChar(CP_UTF8, 0, in.name, -1, wn, 128);
    wn[127] = 0;
    /* 2 = 지금 다시 엶 */
    if (busy) {
        _snwprintf(m, 800, T(S_JBP_BUSY), btitle[0] ? btitle : wn);
        m[799] = 0;
        status(L"%ls", m);
        return MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONQUESTION | MB_YESNO) == IDYES ? 2 : 1;
    }
    _snwprintf(m, 800, T(S_JBP_DONE), wn);
    m[799] = 0;
    MessageBoxW(owner, m, L"JawBreaker Dev.", MB_ICONINFORMATION);
    status(L"%ls", m);
    return 1;
}

static int jbpPick(HWND owner, wchar_t *f) { /* .jbp 파일 고르기 */
    OPENFILENAMEW o;
    ZeroMemory(&o, sizeof o);
    f[0] = 0;
    o.lStructSize = sizeof o;
    o.hwndOwner = owner;
    o.lpstrFile = f;
    o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"JawBreaker plugin (*.jbp)\0*.jbp\0\0";
    o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&o);
}

/* 중요 설정 (설정 → 기능 → 「중요 설정」 단추): 플러그인 켜기 · 끄기 · 적용 · 폴더 · 복구 설치 · 안전 모드면 지우기 ·
 * 전부 초기화 */
static int impReopen;

static int impCmd(HWND d, int id, int code) {
    if (id == IDOK) return 1;
    if (id == ID_D_FIRST + 38) {
        wchar_t f[MAX_PATH];
        int r = jbpPick(d, f) ? plInstallJbp(d, f) : 0;
        if (r == 2) {
            plSaveList();
            cfgSave();
            sRestart = 1;
            return 1;
        }
        if (r) {
            impReopen = 1;
            return 1;
        }
        return 0;
    }
    sReopen = 0;
    int r = setCmd(d, id, code);
    if (r && sReopen) {
        impReopen = 1;
        sReopen = 0;
        return 1;
    } /* 지우기 · 초기화 뒤: 목록을 다시 그림 */
    return r && sRestart;
}

static HWND buildImportant(DlgCtx *c) {
    int W = SC(520), M = SC(20), LW = SC(110), y = SC(20), fw = W - 2 * M - LW;
    HWND d = dlgNew(T(S_IMPORTANT), W, SC(400), c);
    plScan();
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_PL), 0); /* 0.9.5a: 켜기 · 끄기 · 제거는 「플러그인 적용」 창으로 옮김 */
    {
        int on = 0;
        for (int i = 0; i < NPLG; i++) on += PLG[i].on;
        wchar_t t[160];
        if (NPLG) _snwprintf(t, 160, T(S_PL_COUNT), NPLG, on);
        else wcsncpy(t, T(S_PL_NONE), 159);
        t[159] = 0;
        y += dlgLabelFit(d, M + LW, y + SC(6), fw, SC(20), t, 1) + SC(12);
        wchar_t ga[96];
        _snwprintf(ga, 96, L"%ls  ›", T(S_PLAPPLY));
        ga[95] = 0;
        dlgButton(d, ID_D_FIRST + 32, M + LW, y, SC(200), SC(30), ga, BS_J_PRIMARY);
        y += SC(38);
    }
    dlgButton(d, ID_D_FIRST + 38, M + LW, y + SC(4), SC(200), SC(30), T(S_JBP_INSTALL), BS_J_PLAIN);
    y += SC(46);
    /* 시범적 기능 — 하나로 모두 (작은 판 = 0.9.5a 같은 끝 글자 판의 새 기능 · 사용자) */
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_EXP), 0);
    sExp = dlgButton(d, ID_D_FIRST + 46, M + LW, y, fw, SC(28), T(S_EXP_ON), EXP_SET ? BS_J_CHKON : BS_J_CHKOFF);
    y += SC(32);
    y += dlgLabelFit(d, M + LW, y, fw, SC(20), T(S_EXP_NOTE), 1) + SC(8);
    dlgButton(d, ID_D_FIRST + 30, M + LW, y, SC(150), SC(30), T(S_PL_DIR), BS_J_PLAIN);
    dlgButton(d, ID_D_FIRST + 31, M + LW + SC(158), y, SC(150), SC(30), T(S_REPAIR), BS_J_PLAIN);
    y += SC(30) + SC(8);
    if (SAFE) {
        dlgButton(d, ID_D_FIRST + 36, M + LW, y, SC(150), SC(30), T(S_PL_RESET), BS_J_PLAIN);
        y += SC(30) + SC(8);
    }
    y += dlgLabelFit(d, M, y + SC(4), W - 2 * M, SC(20), T(S_PL_RESTARTED), 1) + SC(12);
    /* 플러그인은 다시 열어야 적용됨 */
    {
        HDC dc = GetDC(d);
        int rw = textW(dc, hFontBold, T(S_PL_SAVERESTART)) + SC(28);
        ReleaseDC(d, dc);
        dlgButton(d, ID_D_FIRST + 39, W - M - SC(88) - SC(8) - rw, y, rw, SC(30), T(S_PL_SAVERESTART), BS_J_PRIMARY);
    }
    dlgButton(d, IDOK, W - M - SC(88), y, SC(88), SC(30), T(S_CLOSE), BS_J_PLAIN);
    y += SC(30) + SC(16);
    dlgFit(d, y);
    return d;
}

static void cmdImportant(HWND owner) { /* 설정 창 위에 띄움 */
    do {
        impReopen = 0;
        DlgCtx c = {0, 0, impCmd};
        HWND d = buildImportant(&c);
        EnableWindow(owner, FALSE);
        ShowWindow(d, SW_SHOW);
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
    } while (impReopen && !sRestart);
    if (!sRestart) EXP_SET = EXP_ON; /* 저장 및 재시작을 누르지 않고 닫으면 고른 것을 버림 */
}

static HWND buildSettings(DlgCtx *c) { /* IntelliJ 식: 이름은 왼쪽 · 칸은 오른쪽 · 단추는 오른쪽 아래 */
    /* 0.9.3: 520 → 760 (사용자 요청 · 창 키움) */
    int W = SC(760), M = SC(24), LW = SC(140), y = SC(20), fw = W - 2 * M - LW;
    HWND d = dlgNew(T(S_SET_TITLE), W, SC(680), c);
    { /* 탭: 표시 · 기능 · 패치 노트 · 버그 제보 */
        /* 사운드 탭 = 셋째 · sTab 번호: 0 표시 · 1 기능 · 2 패치 노트 · 3 버그 · 4 사운드 */
        const int tn[5] = {S_TAB_VIEW, S_TAB_FUNC, S_TAB_SOUND, S_PATCH, S_TAB_BUG}, ti[5] = {33, 34, 47, 35, 41};
        int bw = SC(124);
        for (int i = 0; i < 5; i++) {
            sTabB[i] = dlgButton(d, ID_D_FIRST + ti[i], M + i * (bw + SC(4)), y, bw, SC(30), T(tn[i]), BS_J_SEGOFF);
            SetPropW(sTabB[i], L"jbtab", (HANDLE)(INT_PTR)9);
        }
        y += SC(30) + SC(22);
    }
    int y0 = y, yEnd;
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_LANG), 0);
    sLang = dlgCombo(d, ID_D_FIRST, M + LW, y, fw);
    for (int i = 0; i < 5; i++) SendMessageW(sLang, CB_ADDSTRING, 0, (LPARAM)LANGNAME[i]);
    SendMessageW(sLang, CB_SETCURSEL, LANG, 0);
    y += SC(44);
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_UI), 0);
    {
        const int ts[3] = {S_UI_COLOR, S_UI_MONO, S_UI_LIGHT};
        int bw = SC(96);
        for (int i = 0; i < 3; i++)
            sTheme[i] = dlgButton(d, ID_D_FIRST + 2 + i, M + LW + i * (bw + SC(4)), y, bw, SC(30), T(ts[i]),
                                  themeNow() == i ? BS_J_SEGON : BS_J_SEGOFF);
        for (int k = 0; k < NPTH; k++) { /* 플러그인이 넣은 테마 (API 2) — 한 줄에 셋씩 아래로 */
            if (k % 3 == 0) y += SC(34);
            dlgButton(d, ID_D_FIRST + 60 + k, M + LW + (k % 3) * (bw + SC(4)), y, bw, SC(30), PTH[k].name,
                      themeNow() == 3 + k ? BS_J_SEGON : BS_J_SEGOFF);
        }
    }
    y += SC(44);
    {
        int first = 1; /* 플러그인 표시 설정 (host->option) — 이름 = 플러그인이 준 글 */
        for (int k = 0; k < NPOPT; k++) {
            if (!POPT[k].reg) continue;
            if (first) {
                dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_PLOPT), 0);
                first = 0;
            }
            dlgButton(d, ID_D_FIRST + 80 + k, M + LW, y, fw, SC(30), POPT[k].label,
                      POPT[k].val ? BS_J_CHKON : BS_J_CHKOFF);
            y += SC(34);
        }
        if (!first) y += SC(10);
    }
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_FONT), 0); /* 편집기 글꼴 · 가져오기 */
    {
        int iw = SC(150);
        sFont = dlgCombo(d, ID_D_FIRST + 160, M + LW, y, fw - iw - SC(8));
        fontComboFill();
        dlgButton(d, ID_D_FIRST + 161, M + LW + fw - iw, y, iw, SC(30), T(S_FONT_IMPORT), BS_J_PLAIN);
        y += SC(44);
    }
    tabMark(d, 0);
    yEnd = y;
    y = y0; /* ── 기능 ── */
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_RUN), 0);
    sSepCon = dlgButton(d, ID_D_FIRST + 9, M + LW, y, fw, SC(30), T(S_SEPCON), CFG.sepCon ? BS_J_CHKON : BS_J_CHKOFF);
    y += SC(44);
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_UPD), 0);
    sMajor = dlgButton(d, ID_D_FIRST + 45, M + LW, y, fw, SC(30), T(S_MAJORUPD), UPD_MAJOR ? BS_J_CHKON : BS_J_CHKOFF);
    y += SC(44);
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_AUTOSAVE), 0); /* 자동 저장: 끔 · 1 · 2 (기본) · 5 · 10 분 */
    {
        int bw = SC(86);
        for (int i = 0; i < 5; i++) {
            wchar_t t[32];
            if (AUTOSAVE_OPT[i]) _snwprintf(t, 32, T(S_AS_MIN), AUTOSAVE_OPT[i]);
            else wcsncpy(t, T(S_AS_OFF), 31);
            t[31] = 0;
            sAuto[i] = dlgButton(d, ID_D_FIRST + 140 + i, M + LW + i * (bw + SC(4)), y, bw, SC(30), t,
                                 AUTOSAVE == AUTOSAVE_OPT[i] ? BS_J_SEGON : BS_J_SEGOFF);
        }
    }
    y += SC(34);
    y += dlgLabelFit(d, M + LW, y, fw, SC(18), T(S_AS_HINT), 1) + SC(14);
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_DIRSYNC), 0); /* 폴더 새로고침: 끔 · 1 · 3 (기본) · 10 · 30 초 */
    {
        int bw = SC(86);
        for (int i = 0; i < 5; i++) {
            wchar_t t[32];
            if (DIRSYNC_OPT[i]) _snwprintf(t, 32, T(S_DS_SEC), DIRSYNC_OPT[i]);
            else wcsncpy(t, T(S_AS_OFF), 31);
            t[31] = 0;
            sDsync[i] = dlgButton(d, ID_D_FIRST + 170 + i, M + LW + i * (bw + SC(4)), y, bw, SC(30), t,
                                  DIRSYNC == DIRSYNC_OPT[i] ? BS_J_SEGON : BS_J_SEGOFF);
        }
    }
    y += SC(34);
    y += dlgLabelFit(d, M + LW, y, fw, SC(18), T(S_DS_HINT), 1) + SC(14);
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_RAM), 0);
    {
        int bw = SC(150);
        sRamSeg[0] = dlgButton(d, ID_D_FIRST + 5, M + LW, y, bw, SC(30), T(S_RAM_AUTO), BS_J_SEGOFF);
        sRamSeg[1] = dlgButton(d, ID_D_FIRST + 6, M + LW + bw + SC(4), y, SC(110), SC(30), T(S_RAM_SET), BS_J_SEGOFF);
    }
    y += SC(38);
    {
        static int reg;
        HINSTANCE hi = GetModuleHandleW(NULL);
        if (!reg) {
            WNDCLASSEXW wc;
            ZeroMemory(&wc, sizeof wc);
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = SliderProc;
            wc.hInstance = hi;
            wc.hCursor = LoadCursor(NULL, IDC_HAND);
            wc.lpszClassName = L"JBDevSlider";
            RegisterClassExW(&wc);
            reg = 1;
        }
        sRamSl = CreateWindowExW(0, L"JBDevSlider", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, M + LW, y, fw - SC(130),
                                 SC(28), d, (HMENU)(INT_PTR)(ID_D_FIRST + 7), hi, NULL);
        SetWindowLongPtrW(sRamSl, GWLP_USERDATA, CFG.ram ? CFG.ram / 128 : 8);
        sRamVal = dlgEdit(d, ID_D_FIRST + 8, M + LW + fw - SC(118), y - SC(1), SC(80), L"");
        SetWindowLongPtrW(sRamVal, GWL_STYLE, GetWindowLongPtrW(sRamVal, GWL_STYLE) | ES_NUMBER | ES_RIGHT);
        SendMessageW(sRamVal, EM_SETLIMITTEXT, 4, 0);
        dlgLabel(d, M + LW + fw - SC(32), y + SC(5), SC(32), SC(20), L"MB", 1);
    }
    ramShow();
    y += SC(36);
    {
        wchar_t h[64];
        _snwprintf(h, 64, L"128 MB ~ 8192 MB");
        h[63] = 0;
        dlgLabel(d, M + LW, y, fw, SC(18), h, 1);
        y += SC(22);
    }
    y += dlgLabelFit(d, M + LW, y, fw, SC(66), T(S_RAM_HINT), 1) + SC(14);
    if (NPLSET) { /* 플러그인 설정 단추 (host->setting · 0.9.5a) — 한 줄에 둘씩 */
        dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_SET_PLSET), 0);
        int bw = (fw - SC(8)) / 2;
        for (int k = 0; k < NPLSET; k++) {
            if (k && k % 2 == 0) y += SC(36);
            dlgButton(d, ID_D_FIRST + 120 + k, M + LW + (k % 2) * (bw + SC(8)), y, bw, SC(30), PLSET[k].label,
                      BS_J_PLAIN);
        }
        y += SC(44);
    }
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_IMPORTANT), 0); /* 중요 설정 = 따로 창 (단추로 들어감) */
    dlgButton(d, ID_D_FIRST + 37, M + LW, y, SC(150), SC(30), T(S_PLAPPLY_GO), BS_J_PLAIN);
    y += SC(30) + SC(20);
    tabMark(d, 1);
    if (y > yEnd) yEnd = y;
    y = y0; /* ── 사운드 ── */
    dlgLabel(d, M, y + SC(6), LW, SC(20), T(S_AMB), 0);
    {
        wchar_t nm[MAX_PATH];
        if (AMBPATH[0]) ambTitle(nm, MAX_PATH);
        else wcscpy(nm, T(S_AMB_NONE));
        sAmbName = dlgLabel(d, M + LW, y + SC(6), fw, SC(20), nm, AMBPATH[0] ? 0 : 1);
        y += SC(32);
        dlgButton(d, ID_D_FIRST + 150, M + LW, y, SC(130), SC(30), T(S_AMB_PICK), BS_J_PLAIN);
        sAmbPlay = dlgButton(d, ID_D_FIRST + 151, M + LW + SC(138), y, SC(100), SC(30),
                             T(AMBPLAYING ? S_AMB_STOP : S_AMB_PLAY), AMBPLAYING ? BS_J_PRIMARY : BS_J_PLAIN);
        dlgButton(d, ID_D_FIRST + 152, M + LW + SC(246), y, SC(100), SC(30), T(S_AMB_CLEAR), BS_J_PLAIN);
        y += SC(38);
        y += dlgLabelFit(d, M + LW, y, fw, SC(18), T(S_AMB_HINT), 1) + SC(18);
    }
    { /* 볼륨 슬라이더 둘 (0 ~ 100) */
        const int lab[2] = {S_VOL_AMB, S_VOL_PROJ};
        HINSTANCE hi = GetModuleHandleW(NULL);
        for (int k = 0; k < 2; k++) {
            dlgLabel(d, M, y + SC(4), LW, SC(20), T(lab[k]), 0);
            HWND sl = CreateWindowExW(0, L"JBDevSlider", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, M + LW, y,
                                      fw - SC(60), SC(28), d, (HMENU)(INT_PTR)(ID_D_FIRST + 153 + k), hi, NULL);
            SetPropW(sl, L"slmin1", (HANDLE)(INT_PTR)1);
            SetPropW(sl, L"slmax", (HANDLE)(INT_PTR)100);
            SetWindowLongPtrW(sl, GWLP_USERDATA, k ? PROJVOL : AMBVOL);
            wchar_t v[16];
            _snwprintf(v, 16, L"%d%%", k ? PROJVOL : AMBVOL);
            v[15] = 0;
            HWND vl = dlgLabel(d, M + LW + fw - SC(52), y + SC(4), SC(52), SC(20), v, 1);
            if (k) {
                sProjVol = sl;
                sProjVolL = vl;
            } else {
                sAmbVol = sl;
                sAmbVolL = vl;
            }
            y += SC(40);
        }
        y += dlgLabelFit(d, M + LW, y, fw, SC(18), T(S_VOL_HINT), 1) + SC(14);
    }
    tabMark(d, 4);
    if (y > yEnd) yEnd = y;
    y = y0; /* ── 패치 노트 ── */
    /* 패치 노트 (0.8.9 부터) — NATDIR\\patchnotes-<언어>.txt (원본 = 이 파일 · 버전마다 맨 위에 덧붙임) · 읽기 전용 ·
     * 스크롤 */
    {
        int ph = yEnd - SC(20) - y0;
        if (ph < SC(460)) ph = SC(460);
        wchar_t pp[MAX_PATH];
        _snwprintf(pp, MAX_PATH, L"%ls\\patchnotes-%ls.txt", NATDIR, LANGCODE[LANG]);
        pp[MAX_PATH - 1] = 0;
        if (!fileExists(pp)) {
            _snwprintf(pp, MAX_PATH, L"%ls\\patchnotes-ko.txt", NATDIR);
            pp[MAX_PATH - 1] = 0;
        }
        DWORD n = 0;
        char *b = NATDIR[0] ? readFileA(pp, &n) : NULL;
        wchar_t *w = b ? utf8ToEdit(b, (int)n) : _wcsdup(L"-");
        free(b);
        HWND e = CreateWindowExW(
            0, L"EDIT", w,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
            M, y, W - 2 * M, ph, d, (HMENU)(INT_PTR)(ID_D_FIRST + 10), GetModuleHandleW(NULL), NULL);
        SendMessageW(e, WM_SETFONT, (WPARAM)hFontUI, TRUE);
        SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(SC(8), SC(8)));
        darkScroll(e);
        free(w);
        y += ph + SC(20);
    }
    tabMark(d, 2);
    if (y > yEnd) yEnd = y;
    y = y0; /* ── 버그 제보 ── */
    {
        y += dlgLabelFit(d, M, y, W - 2 * M, SC(60), T(S_BUG_HINT), 1) + SC(12);
        dlgLabel(d, M, y, W - 2 * M, SC(20), T(S_BUG_INFO), 0);
        y += SC(26);
        wchar_t info[1200];
        bugInfo(info, 1200);
        HWND e = CreateWindowExW(
            0, L"EDIT", info,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, M, y,
            W - 2 * M, SC(110), d, (HMENU)(INT_PTR)(ID_D_FIRST + 44), GetModuleHandleW(NULL), NULL);
        SendMessageW(e, WM_SETFONT, (WPARAM)hFontUI, TRUE);
        SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(SC(8), SC(8)));
        y += SC(110) + SC(16);
        dlgButton(d, ID_D_FIRST + 42, M, y, SC(190), SC(30), T(S_BUG_OPEN), BS_J_PRIMARY);
        dlgButton(d, ID_D_FIRST + 43, M + SC(198), y, SC(150), SC(30), T(S_BUG_COPY), BS_J_PLAIN);
        y += SC(30) + SC(20);
    }
    tabMark(d, 3);
    if (y > yEnd) yEnd = y;
    y = yEnd;
    wchar_t v[96];
    _snwprintf(v, 96, T(S_VERSION), L"1.7", JDH_VER_W);
    v[95] = 0;
    dlgLabel(d, M, y + SC(8), W - 2 * M - SC(100), SC(18), v, 1);
    dlgButton(d, IDOK, W - M - SC(88), y, SC(88), SC(30), T(S_CLOSE), BS_J_PRIMARY);
    y += SC(30) + SC(16);
    tabMark(d, 8);
    setTab(d, sTab); /* 아래 줄 (버전 · 닫기) 은 늘 보임 */
    dlgFit(d, y);
    return d;
}

/* 복구 설치 · 저장 및 재시작 · 쓰던 플러그인 새 판 뒤: 새 jbdev.exe 로 다시 엶 (--safe 없이) */
static void devRestart(void) {
    wchar_t exe[MAX_PATH];
    static wchar_t again[MAX_PATH + 32];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    _snwprintf(again, MAX_PATH + 32, L"\"%ls\" --no-update", exe);
    again[MAX_PATH + 31] = 0;
    STARTUPINFOW s2;
    PROCESS_INFORMATION p2;
    ZeroMemory(&s2, sizeof s2);
    s2.cb = sizeof s2;
    ZeroMemory(&p2, sizeof p2);
    if (askSaveAll() && CreateProcessW(exe, again, NULL, NULL, FALSE, 0, NULL, NULL, &s2, &p2)) {
        CloseHandle(p2.hThread);
        CloseHandle(p2.hProcess);
        DestroyWindow(hMain);
    }
}

static void cmdSettings(void) {
    sRestart = 0;
    do {
        sReopen = 0;
        DlgCtx c = {0, 0, setCmd};
        HWND d = buildSettings(&c);
        dlgRun(d, &c, NULL);
    } while (sReopen && !sRestart);
    if (sRestart) devRestart();
}
