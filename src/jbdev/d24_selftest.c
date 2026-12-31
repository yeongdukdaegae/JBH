/* d24_selftest.c — 자체 시험 (--selftest · --memtest)
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* --selftest: 열기 → 검사 → 실행 → HTML 만들기 → 자동완성 → 설명서 → 끝 (차례대로 · 자식이 끝날 때마다 다음) */
static int stStep;

/* --memtest <프로젝트> <로그> <횟수>: 편집 · 자동완성 · 저장 · 설명서 탭 열고 닫기
   main 다시 열기를 되풀이하며 25 번마다 메모리 (개인 · 작업 집합) · GDI · USER · 핸들 수를 로그에 — 계속 늘면 누수,
     멈추면 캐시 */
static void memLog(int it) {
    typedef struct {
        DWORD cb, PageFaultCount;
        SIZE_T PeakWorkingSetSize, WorkingSetSize, a, b, c, d, PagefileUsage, PeakPagefileUsage, PrivateUsage;
    } PMCX;

    static BOOL(WINAPI * gpmi)(HANDLE, void *, DWORD);
    if (!gpmi) *(FARPROC *)&gpmi = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo");
    PMCX pm;
    ZeroMemory(&pm, sizeof pm);
    pm.cb = sizeof pm;
    if (gpmi) gpmi(GetCurrentProcess(), &pm, sizeof pm);
    DWORD hc = 0;
    GetProcessHandleCount(GetCurrentProcess(), &hc);
    logLine(L"[memtest] %d private=%lu KB ws=%lu KB gdi=%lu user=%lu handles=%lu docs=%d", it,
            (unsigned long)(pm.PrivateUsage / 1024), (unsigned long)(pm.WorkingSetSize / 1024),
            GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS), GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS),
            hc, NDOCS);
}

static void memTest(int n) {
    wchar_t mainp[MAX_PATH];
    _snwprintf(mainp, MAX_PATH, L"%ls\\main.jb", PROJ);
    mainp[MAX_PATH - 1] = 0;
    stPump(800);
    memLog(0);
    for (int it = 1; it <= n; it++) {
        int k = openFile(mainp, 0);
        if (k < 0) break;
        SetForegroundWindow(hMain);
        SetFocus(hEdit);
        int L = GetWindowTextLengthW(hEdit);
        CHARRANGE cr = {L, L};
        SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
        SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r");
        stPump(10);
        for (const wchar_t *c = L"jaw.wa"; *c; c++) {
            PostMessageW(hEdit, WM_CHAR, *c, 1);
            stPump(8);
        }
        stPump(40);
        acClose();
        for (const wchar_t *c = L"itS(1);"; *c; c++) {
            PostMessageW(hEdit, WM_CHAR, *c, 1);
            stPump(4);
        }
        stPump(30);
        if (it % 3 == 0) {
            CURD = k;
            saveDoc(k);
            stPump(30);
        }
        if (it % 5 == 0 && NDOC) {
            int d = openFile(DOCP[it % NDOC], 1);
            stPump(60);
            if (d >= 0 && d != k) closeDoc(d);
            stPump(30);
        }
        if (it % 10 == 0) {
            SendMessageW(hEdit, EM_UNDO, 0, 0);
            stPump(20);
        }
        if (it % 25 == 0) memLog(it);
    }
    stPump(500);
    memLog(-1);
    /* 실행 출력처럼 로그를 많이 쌓음 (로그 창 상한 40 만 글자) */
    for (int r = 0; r < 6; r++) {
        for (int q = 0; q < 1000; q++)
            logLine(L"출력 %d-%d  abcdefghijklmnopqrstuvwxyz 0123456789 abcdefghijklmnopqrstuvwxyz 0123456789", r, q);
        stPump(50);
        memLog(-10 - r);
    }
}

static void selftestNext(void) {
    wchar_t p[MAX_PATH + 8];
    if (SHOTSONLY && stStep < 4) stStep = 4;
    switch (stStep++) {
        case 0:
            logLine(L"[selftest] check");
            runJdhCmd(L"check", L"jdh check");
            return;
        case 1:
            logLine(L"[selftest] run");
            cmdRun();
            return;
        case 2:
            logLine(L"[selftest] html");
            cmdHtml();
            return;
        case 3:
            logLine(L"[selftest] apk");
            apkCfgLoad();
            if (AC.vcode < 1) AC.vcode = 1;
            apkStart();
            return;
        case 4: { /* 자동완성: 끝에 "jaw." 를 치고 목록을 띄움 */
            /* 실제 입력과 같은 길: 키 메시지를 보내고 메인 루프와 같은 handleMsg 로 처리 */
            SetForegroundWindow(hMain);
            SetFocus(hEdit);
            int L = GetWindowTextLengthW(hEdit);
            CHARRANGE cr = {L, L};
            SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
            {
                const wchar_t *keys = L"\rjaw.wa";
                for (const wchar_t *k = keys; *k; k++) {
                    PostMessageW(hEdit, WM_CHAR, *k, 1);
                    stPump(60);
                }
                stPump(200);
            }
            logLine(L"[selftest] ac items=%d first=%ls open=%d", nAcShown, nAcShown ? acAt(acShown[0])->label : L"-",
                    acOpen());
            _snwprintf(p, MAX_PATH + 8, L"%ls-ac.bmp", SELFOUT);
            p[MAX_PATH + 7] = 0;
            saveScreenOf(hMain, p);
            {
                PostMessageW(hEdit, WM_KEYDOWN, VK_RETURN, 1);
                stPump(150);
                int ln = (int)SendMessageW(hEdit, EM_LINEFROMCHAR, (WPARAM)-1, 0);
                wchar_t lt[128] = L"";
                *(WORD *)lt = 120;
                int n = (int)SendMessageW(hEdit, EM_GETLINE, ln, (LPARAM)lt);
                if (n > 0 && n < 128) lt[n] = 0;
                else lt[0] = 0;
                for (wchar_t *q = lt; *q; q++)
                    if (*q == L'\r' || *q == L'\n') *q = 0;
                logLine(L"[selftest] ac accept line=%ls open=%d", lt, acOpen());
            }
            acClose();
            /* Use 다음: 라이브러리 목록 (GLManager 가 빠졌던 것) */
            {
                int L3 = GetWindowTextLengthW(hEdit);
                CHARRANGE c3 = {L3, L3};
                SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c3);
                /* 줄 바꿈은 WM_CHAR '\r' 로는 안 들어감 (RichEdit 은 WM_KEYDOWN 에서) */
                SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r");
                stPump(30);
                for (const wchar_t *k = L"Use "; *k; k++) {
                    PostMessageW(hEdit, WM_CHAR, *k, 1);
                    stPump(60);
                }
                stPump(150);
                logLine(L"[selftest] ac use space items=%d open=%d", nAcShown, acOpen()); /* 띄어 쓰자마자 목록 */
                for (const wchar_t *k = L"GL"; *k; k++) {
                    PostMessageW(hEdit, WM_CHAR, *k, 1);
                    stPump(60);
                }
                stPump(150);
                logLine(L"[selftest] ac use items=%d first=%ls", nAcShown,
                        nAcShown && acOpen() ? acAt(acShown[0])->label : L"-");
                acClose();
                { /* 앞에 따라 제한: var ␣ = 형식 8 개 · 줄 가운데 = 문장 (if · var …) 없음 */
                    int L4 = GetWindowTextLengthW(hEdit);
                    CHARRANGE c4 = {L4, L4};
                    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c4);
                    SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r");
                    stPump(30);
                    for (const wchar_t *k = L"var "; *k; k++) {
                        PostMessageW(hEdit, WM_CHAR, *k, 1);
                        stPump(60);
                    }
                    stPump(150);
                    int nty = acOpen() ? nAcShown : 0;
                    acClose();
                    L4 = GetWindowTextLengthW(hEdit);
                    c4.cpMin = c4.cpMax = L4;
                    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c4);
                    SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r");
                    stPump(30);
                    for (const wchar_t *k = L"x = i"; *k; k++) {
                        PostMessageW(hEdit, WM_CHAR, *k, 1);
                        stPump(60);
                    }
                    stPump(150);
                    int nst = 0;
                    if (acOpen())
                        for (int i = 0; i < nAcShown; i++) nst += !wcscmp(acAt(acShown[i])->lib, L"@stmt");
                    acClose();
                    logLine(L"[selftest] ac ctx var=%d exprstmt=%d", nty, nst);
                    /* run 뒤 = 꾸밈말 8 개 · belongObj 를 쓴 뒤 = isCloned 등 5 개 */
                    int nr[2] = {0, 0};
                    static const wchar_t *RT[2] = {L"run ", L"run belongObj(\"a\") "};
                    for (int r = 0; r < 2; r++) {
                        L4 = GetWindowTextLengthW(hEdit);
                        c4.cpMin = c4.cpMax = L4;
                        SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c4);
                        SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r");
                        SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)RT[r]);
                        stPump(30);
                        PostMessageW(hEdit, WM_CHAR, L' ', 1);
                        stPump(210);
                        nr[r] = acOpen() ? nAcShown : 0;
                        acClose();
                    }
                    logLine(L"[selftest] ac run=%d after=%d", nr[0], nr[1]);
                }
                /* 소문자 use · 대소문자가 다른 라이브러리 (use objector) 도 별칭. 목록 · 파일 변수 (종류 var) · 블록 밖 =
           * run */
                {
                    SetWindowTextW(hEdit, L"use objector call oje;\rvar int call myScore = 0;\rrun{\r    \r}");
                    stPump(30);
                    int L5;
                    wchar_t *w5 = editTextRE(&L5);
                    wchar_t *hit = wcsstr(w5, L"run{\r    ");
                    int p5 = hit ? (int)(hit - w5) + 9 : L5;
                    free(w5);
                    CHARRANGE c5 = {p5, p5};
                    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c5);
                    for (const wchar_t *k = L"oje.s"; *k; k++) {
                        PostMessageW(hEdit, WM_CHAR, *k, 1);
                        stPump(60);
                    }
                    stPump(150);
                    int nlib = acOpen() ? nAcShown : 0;
                    _snwprintf(p, MAX_PATH + 8, L"%ls-ac2.bmp", SELFOUT);
                    p[MAX_PATH + 7] = 0;
                    saveScreenOf(hMain, p);
                    acClose();
                    SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"etup();\r    ");
                    stPump(30);
                    for (const wchar_t *k = L"myS"; *k; k++) {
                        PostMessageW(hEdit, WM_CHAR, *k, 1);
                        stPump(60);
                    }
                    stPump(150);
                    wchar_t fv[64] = L"-", fk[16] = L"-";
                    if (acOpen() && nAcShown) {
                        wcsncpy(fv, acAt(acShown[0])->label, 63);
                        fv[63] = 0;
                        wcsncpy(fk, acAt(acShown[0])->kind, 15);
                        fk[15] = 0;
                    }
                    acClose();
                    L5 = GetWindowTextLengthW(hEdit);
                    c5.cpMin = c5.cpMax = L5;
                    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c5);
                    SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)L"\r");
                    stPump(30);
                    PostMessageW(hEdit, WM_CHAR, L'r', 1);
                    stPump(150);
                    wchar_t ft[64] = L"-";
                    if (acOpen() && nAcShown) {
                        wcsncpy(ft, acAt(acShown[0])->label, 63);
                        ft[63] = 0;
                    }
                    acClose();
                    logLine(L"[selftest] ac file lib=%d var=%ls/%ls top=%ls", nlib, fv, fk, ft);
                }
            }
            SetWindowTextW(hEdit, L"");
            stPump(50);
            /* 자동 들여쓰기: Enter 는 WM_KEYDOWN (VK_RETURN) 으로 */
            {
                const wchar_t *keys = L"run{\rif [x]{\rprint(1);\r}\r}\rloop{}";
                for (const wchar_t *k = keys; *k; k++) {
                    if (*k == L'\r') {
                        acClose();
                        PostMessageW(hEdit, WM_KEYDOWN, VK_RETURN, 1);
                    } else PostMessageW(hEdit, WM_CHAR, *k, 1);
                    stPump(30);
                }
                acClose();
                PostMessageW(hEdit, WM_KEYDOWN, VK_LEFT, 1);
                stPump(30);
                PostMessageW(hEdit, WM_KEYDOWN, VK_RETURN, 1);
                stPump(30);
                PostMessageW(hEdit, WM_CHAR, L'x', 1);
                stPump(60);
                acClose();
                int L2;
                wchar_t *w = editTextRE(&L2);
                for (wchar_t *q = w; *q; q++)
                    if (*q == L'\r') *q = L'|';
                logLine(L"[selftest] indent %ls", w);
                free(w);
            }
            { /* 편집 메뉴: 줄 복제 → 아래로 → 주석 → 들여쓰기 → 줄 삭제 · 글자 크기 */
                SetWindowTextW(hEdit, L"a\rb\rc");
                CHARRANGE z = {0, 0};
                SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&z);
                edDup();
                edMove(1);
                edComment();
                edEachLine(1, NULL);
                int L3;
                wchar_t *w1 = editTextRE(&L3);
                for (wchar_t *q = w1; *q; q++)
                    if (*q == L'\r') *q = L'|';
                edDelLines();
                wchar_t *w2 = editTextRE(&L3);
                for (wchar_t *q = w2; *q; q++)
                    if (*q == L'\r') *q = L'|';
                int z0 = ZOOM;
                zoomSet(150);
                int z1 = ZOOM, g1 = GUTW;
                zoomSet(z0);
                logLine(L"[selftest] edit %ls del=%ls zoom=%d gut=%d", w1, w2, z1, g1 > SC(52));
                free(w1);
                free(w2);
            }
            SetWindowTextW(hEdit, DOCS[CURD].text ? DOCS[CURD].text : L"");
            recolor();
            DOCS[CURD].dirty = 0;
            { /* 실시간 검사: 세미콜론을 뺀 글 → 빨간 줄 · 저장 막힘 → 되돌리면 저장됨 */
                SetEnvironmentVariableW(L"JDH_LINTTEST", L"1");
                /* 원래 글 = 디스크의 파일 (DOCS 글은 실시간 검사 타이머가 앞 시험의 글로 덮을 수 있음) */
                int c = CURD;
                wchar_t *orig = NULL;
                {
                    DWORD fn0 = 0;
                    char *fb0 = readFileA(DOCS[c].path, &fn0);
                    if (fb0) {
                        orig = utf8ToEdit(fb0, (int)fn0);
                        free(fb0);
                    }
                }
                if (!orig) orig = _wcsdup(DOCS[c].text ? DOCS[c].text : L"");
                size_t on = wcslen(orig);
                wchar_t *bad = malloc((on + 64) * sizeof(wchar_t));
                _snwprintf(bad, on + 64, L"%ls\r\nvar int call zzLint = 1\r\n", orig);
                bad[on + 63] = 0;
                SetWindowTextW(hEdit, bad);
                recolor();
                DOCS[c].dirty = 1;
                DOCS[c].ver++;
                int pre = lintNow(c, 120000); /* 처음에는 실행기 (-live) 를 만드느라 오래 걸릴 수 있음 */
                int r1 = saveDoc(c);
                logLine(L"[selftest] lint pre=%d block=%d ln=%d msg=%ls", pre, !r1, DOCS[c].lintLn, DOCS[c].lintMsg);
                _snwprintf(p, MAX_PATH + 8, L"%ls-lint.bmp", SELFOUT);
                p[MAX_PATH + 7] = 0;
                saveScreenOf(hMain, p);
                SetWindowTextW(hEdit, orig);
                recolor();
                DOCS[c].dirty = 1;
                DOCS[c].ver++;
                int r2 = saveDoc(c);
                lintMark();
                logLine(L"[selftest] lint fixed save=%d ln=%d", r2, DOCS[c].lintLn);
                SetEnvironmentVariableW(L"JDH_LINTTEST", NULL);
                free(orig);
                free(bad);
            }
            /* 설명서 */
            if (NDOC) {
                int k = openFile(DOCP[0], 1);
                logLine(L"[selftest] doc %ls lines=%d ro=%d", baseName(DOCP[0]),
                        (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0), k >= 0 ? DOCS[k].ro : -1);
            }
            logLine(L"[selftest] tabs=%d", NDOCS);
            /* 그림 · 소리 보기: 프로젝트에서 처음 찾은 것 */
            for (int want = 1; want <= 2; want++)
                for (int i = 0; i < NTP; i++)
                    if (mediaKind(TPATHS[i]) == want) {
                        int k = openFile(TPATHS[i], 1);
                        MSG mm;
                        DWORD t0 = GetTickCount();
                        while (GetTickCount() - t0 < 400) {
                            while (PeekMessageW(&mm, NULL, 0, 0, PM_REMOVE)) {
                                TranslateMessage(&mm);
                                DispatchMessageW(&mm);
                            }
                            Sleep(20);
                        }
                        if (want == 1)
                            logLine(L"[selftest] img %ls ok=%d %dx%d", baseName(TPATHS[i]), MV.ok, MV.w, MV.h);
                        else
                            logLine(L"[selftest] audio %ls ok=%d len=%dms %ls", baseName(TPATHS[i]), MV.ok, MV.len,
                                    MV.err);
                        _snwprintf(p, MAX_PATH + 8, L"%ls-%ls.bmp", SELFOUT, want == 1 ? L"img" : L"aud");
                        p[MAX_PATH + 7] = 0;
                        saveShot(p);
                        if (k >= 0) closeDoc(k);
                        break;
                    }
            /* 사용자 라이브러리 .jbx → 읽기 전용 설명서 탭 (선언 + lore.md + doc/) */
            for (int i = 0; i < NTP; i++)
                if (extIs(TPATHS[i], L".jbx")) {
                    int k = openFile(TPATHS[i], 0);
                    stPump(200);
                    logLine(L"[selftest] jbx %ls tab=%d ro=%d lines=%d", baseName(TPATHS[i]), k,
                            k >= 0 ? DOCS[k].ro : -1, (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0));
                    _snwprintf(p, MAX_PATH + 8, L"%ls-jbx.bmp", SELFOUT);
                    p[MAX_PATH + 7] = 0;
                    saveShot(p);
                    if (k >= 0) closeDoc(k);
                    break;
                }
            /* 탐색기: 길게 눌러 끌어 옮기기 (실제 마우스 메시지) · ㄴ · 아이콘 그림 — _mv\sub\t.jb 를 _mv 로 */
            {
                wchar_t d1[MAX_PATH], d2[MAX_PATH], f1[MAX_PATH], f2[MAX_PATH];
                _snwprintf(d1, MAX_PATH, L"%ls\\_mv", PROJ);
                _snwprintf(d2, MAX_PATH, L"%ls\\sub", d1);
                _snwprintf(f1, MAX_PATH, L"%ls\\t.jb", d2);
                _snwprintf(f2, MAX_PATH, L"%ls\\t.jb", d1);
                CreateDirectoryW(d1, NULL);
                CreateDirectoryW(d2, NULL);
                writeFileA(f1, "", 0);
                treeOpenAlso(d1);
                treeOpenAlso(d2);
                treeReload();
                stPump(100);
                HTREEITEM src = NULL, dst = NULL;
                for (int pass = 0; pass < 2; pass++)
                    for (HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_ROOT, 0); it;
                         it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXTVISIBLE, (LPARAM)it)) {
                        int k = treeParam(it);
                        if (k < 0 || k >= NTP) continue;
                        if (!_wcsicmp(TPATHS[k], f1)) src = it;
                        if (!_wcsicmp(TPATHS[k], d1)) dst = it;
                    }
                _snwprintf(p, MAX_PATH + 8, L"%ls-tree.bmp", SELFOUT);
                p[MAX_PATH + 7] = 0;
                saveShot(p);
                /* 메뉴 막대: 파일 · 편집 · 보기 를 연 그림 (-mfile · -medit · -mview) */
                for (int mi = 0; mi < 3; mi++) {
                    MBSHOT = mi + 1;
                    SetTimer(NULL, 0, 500, mbarShotT);
                    mbarOpen(mi);
                    stPump(50);
                }
                int okm = 0;
                if (src && dst) {
                    RECT rs, rd;
                    *(HTREEITEM *)&rs = src;
                    SendMessageW(hTree, TVM_GETITEMRECT, FALSE, (LPARAM)&rs);
                    *(HTREEITEM *)&rd = dst;
                    SendMessageW(hTree, TVM_GETITEMRECT, FALSE, (LPARAM)&rd);
                    LPARAM ps = MAKELPARAM(SC(60), (rs.top + rs.bottom) / 2),
                           pd = MAKELPARAM(SC(60), (rd.top + rd.bottom) / 2);
                    PostMessageW(hTree, WM_LBUTTONDOWN, MK_LBUTTON, ps);
                    stPump(650);
                    int dragging = TD.drag;
                    PostMessageW(hTree, WM_MOUSEMOVE, MK_LBUTTON, pd);
                    stPump(60);
                    PostMessageW(hTree, WM_LBUTTONUP, 0, pd);
                    stPump(150);
                    okm = dragging && fileExists(f2) && !fileExists(f1);
                }
                logLine(L"[selftest] tree move ok=%d (src=%d dst=%d)", okm, src != NULL, dst != NULL);
                { /* 실행이 끝날 때처럼 목록을 다시 만들어도 옆 파일이 열리지 않음 · 누르면 열림 (이미 골라진 줄도) */
                    int n0 = NDOCS, c0 = CURD, okq, okk = 0;
                    HTREEITEM hit = NULL;
                    wchar_t fp[MAX_PATH];
                    _snwprintf(fp, MAX_PATH, L"%ls\\st_side.log2", PROJ);
                    fp[MAX_PATH - 1] = 0;
                    writeFileA(fp, "x", 1);
                    treeReload();
                    stPump(60);
                    for (int q = 0; q < 2; q++) {
                        hit = NULL;
                        for (HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_ROOT, 0); it;
                             it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)it)) {
                            int k = treeParam(it);
                            if (k >= 0 && k < NTP && !_wcsicmp(TPATHS[k], fp)) hit = it;
                        }
                        SendMessageW(hTree, TVM_SELECTITEM, TVGN_CARET, (LPARAM)hit);
                        if (!q) {
                            SetFocus(hTree);
                            treeReload();
                            stPump(120);
                            SetFocus(hEdit);
                            SetFocus(hTree);
                            stPump(60);
                        }
                    }
                    okq = hit && NDOCS == n0 && CURD == c0;
                    if (hit) {
                        RECT rs;
                        SendMessageW(hTree, TVM_ENSUREVISIBLE, 0, (LPARAM)hit);
                        *(HTREEITEM *)&rs = hit;
                        SendMessageW(hTree, TVM_GETITEMRECT, FALSE, (LPARAM)&rs);
                        LPARAM ps = MAKELPARAM(SC(60), (rs.top + rs.bottom) / 2);
                        PostMessageW(hTree, WM_LBUTTONDOWN, MK_LBUTTON, ps);
                        PostMessageW(hTree, WM_LBUTTONUP, 0, ps);
                        stPump(150);
                        okk = CURD >= 0 && !_wcsicmp(DOCS[CURD].path, fp);
                        if (okk) closeDoc(CURD);
                    }
                    int okt = 0, oke = 0;
                    hit = NULL;
                    for (HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_ROOT, 0); it;
                         it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)it)) {
                        int k = treeParam(it);
                        if (k >= 0 && k < NTP && !_wcsicmp(TPATHS[k], fp)) hit = it;
                    }
                    if (hit) { /* 글자로 이름 찾기 = 고르기만 · Enter = 열기 */
                        SendMessageW(hTree, TVM_SELECTITEM, TVGN_CARET, 0);
                        SetFocus(hTree);
                        n0 = NDOCS;
                        c0 = CURD;
                        for (const wchar_t *q = L"st_side"; *q; q++) SendMessageW(hTree, WM_CHAR, *q, 1);
                        stPump(80);
                        okt = NDOCS == n0 && CURD == c0 &&
                              (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_CARET, 0) == hit;
                        SendMessageW(hTree, TVM_SELECTITEM, TVGN_CARET, (LPARAM)hit);
                        SendMessageW(hTree, WM_KEYDOWN, VK_RETURN, 1);
                        stPump(80);
                        oke = CURD >= 0 && !_wcsicmp(DOCS[CURD].path, fp);
                        if (oke) closeDoc(CURD);
                    }
                    DeleteFileW(fp);
                    treeReload();
                    logLine(L"[selftest] tree quiet ok=%d click=%d type=%d enter=%d", okq, okk, okt, oke);
                }
                { /* 이름이 낯선 글자 파일: 열림 · 저장해도 글자 방식 · 줄 끝 그대로 · 글자가 아닌 것은 열지 않음 */

                    const struct {
                        const wchar_t *nm;
                        const char *b;
                        int n, open;
                    } F[] = {{L"st_note.log2", "a\r\nb\r\n", 6, 1},
                             {L"st_noext", "k = \xEA\xB0\x80\n", 8, 1},
                             {L"st_bom.conf", "\xEF\xBB\xBFx\ny", 6, 1},
                             {L"st_16.reg",
                              "\xFF\xFE"
                              "a\0\r\0\n\0",
                              8, 1},
                             {L"st_old.nfo", "\xE9 old\r\n", 7, 1},
                             {L"st_949.ini", "k=\xC7\xD1\xB1\xDB\r\n", 8, 1},
                             {L"st_bad.cfg", "\xFF\x81\n\xE9", 4, 1},
                             {L"st_bin.dat", "\x01\0\x02\0", 4, 0}};

                    int oke = 1;
                    wchar_t why[80] = L"";
                    for (int q = 0; q < 8; q++) {
                        wchar_t fp[MAX_PATH];
                        _snwprintf(fp, MAX_PATH, L"%ls\\%ls", PROJ, F[q].nm);
                        fp[MAX_PATH - 1] = 0;
                        writeFileA(fp, F[q].b, (DWORD)F[q].n);
                        int k = openFile(fp, 0);
                        if ((k >= 0) != F[q].open) {
                            oke = 0;
                            _snwprintf(why, 80, L"%ls open=%d", F[q].nm, k);
                        }
                        if (k >= 0) {
                            DOCS[k].dirty = 1;
                            saveDoc(k);
                            DWORD m = 0;
                            char *r = readFileA(fp, &m);
                            if (!r || m != (DWORD)F[q].n || memcmp(r, F[q].b, m)) {
                                oke = 0;
                                _snwprintf(why, 80, L"%ls save n=%lu enc=%d acp=%u b0=%02x", F[q].nm, (unsigned long)m,
                                           DOCS[k].enc, sysCp(), r && m ? (unsigned char)r[0] : 0);
                            }
                            free(r);
                            closeDoc(k);
                        }
                        DeleteFileW(fp);
                    }
                    logLine(L"[selftest] anytext ok=%d %ls", oke, why);
                }
                { /* 다른 언어 파일: 열림 · 그 언어로 칠함 (js 키워드 · 문자열 · 주석 · C 의 여러 줄 주석 · #include) */
                    const char *srcs[3] = {"const x = 'a'; // c\nfunction f() {}\n",
                                           "#include <stdio.h>\n/* a\nb */ int y;\n", "{\"a\": [1, true]}\n"};
                    const wchar_t *nm[3] = {L"st_lang.js", L"st_lang.c", L"st_lang.json"};
                    int okc = 1;
                    wchar_t why[160] = L"";
                    for (int q = 0; q < 3; q++) {
                        wchar_t fp[MAX_PATH];
                        _snwprintf(fp, MAX_PATH, L"%ls\\%ls", PROJ, nm[q]);
                        fp[MAX_PATH - 1] = 0;
                        writeFileA(fp, srcs[q], (DWORD)strlen(srcs[q]));
                        if (openFile(fp, 0) < 0) {
                            okc = 0;
                            wcscpy(why, L"open");
                            DeleteFileW(fp);
                            continue;
                        }
                        /* 글자 위치 → 색 (RichEdit 은 줄 끝이 한 칸): js = const (0 · 키워드) · 'a' (10 · 문자열) · // c
                   *   (15 · 주석) · function (20)
                   *   c = 셋째 줄만 칠해 봄 (앞 줄의 여는 표시를 훑어 앎 · blockBefore): b (24 · 여러 줄 주석) · int
                   *     (29 · 형식) → 모두 칠한 뒤 #include (0) · <stdio.h> (9 · 문자열) */
                        int at[3][4] = {{0, 10, 15, 20}, {24, 29, 0, 9}, {1, 6, 7, 10}},
                            want[3][4] = {{C_KW, C_STR, C_COM, C_KW},
                                          {C_COM, C_TYPE, C_KW, C_STR},
                                          {C_JKEY, C_BR2, C_JNUM, C_JLIT}}; /* json: "a" 키 · [ 둘째 깊이 · 1 · true */
                        if (q == 1) {
                            paintRange(0, -1, C_TEXT);
                            lkReset();
                            colorLines(2, 2);
                        } else colorLines(0, 10);
                        for (int k = 0; k < 4; k++) {
                            if (q == 1 && k == 2) colorLines(0, 10);
                            CHARRANGE cr = {at[q][k], at[q][k] + 1};
                            SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
                            CHARFORMAT2W cf;
                            ZeroMemory(&cf, sizeof cf);
                            cf.cbSize = sizeof cf;
                            cf.dwMask = CFM_COLOR;
                            SendMessageW(hEdit, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
                            if (cf.crTextColor != colOf(want[q][k])) {
                                okc = 0;
                                _snwprintf(why, 160, L"%ls@%d=%06lx", nm[q], at[q][k], (unsigned long)cf.crTextColor);
                            }
                        }
                        closeDoc(CURD);
                        DeleteFileW(fp);
                    }
                    logLine(L"[selftest] lang ok=%d %ls", okc, why);
                }
                { /* 로그 칸의 링크 [[…]]: 실행기가 찍는 꼴을 둘로 나눠 넣어도 (ESC 가 중간에서 끊김) 링크 하나 · 그 색 */
                    int n0 = NLK;
                    logAppend(L"[selftest] link \x1b]8;;https://www.yaju.com\x1b\\\x1b[38;2;255;0;0m\x1b[4mwww.ya");
                    logAppend(L"ju.com\x1b[24m\x1b[39m\x1b]8;;\x1b\\ end\r\n");
                    int okl = NLK == n0 + 1 && !wcscmp(LKS[NLK - 1].url, L"https://www.yaju.com") &&
                              LKS[NLK - 1].b - LKS[NLK - 1].a == 12;
                    wchar_t tx[64] = L"";
                    if (NLK > n0 && LKS[NLK - 1].b - LKS[NLK - 1].a < 60) {
                        TEXTRANGEW tr;
                        tr.chrg.cpMin = LKS[NLK - 1].a;
                        tr.chrg.cpMax = LKS[NLK - 1].b;
                        tr.lpstrText = tx;
                        SendMessageW(hLog, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
                        okl = okl && !wcscmp(tx, L"www.yaju.com");
                    }
                    logLine(L"[selftest] link ok=%d (n=%d len=%d text=%ls)", okl, NLK - n0,
                            NLK > n0 ? (int)(LKS[NLK - 1].b - LKS[NLK - 1].a) : -1, tx);
                }
                wchar_t from[MAX_PATH + 2];
                ZeroMemory(from, sizeof from);
                wcscpy(from, d1);
                SHFILEOPSTRUCTW op;
                ZeroMemory(&op, sizeof op);
                op.wFunc = FO_DELETE;
                op.pFrom = from;
                op.fFlags = FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
                SHFileOperationW(&op);
                treeReload();
            }
            {
                DlgCtx c1 = {0, 0, setCmd};
                sTab = 0;
                shotDialog(buildSettings(&c1), L"set");
                sTab = 1;
                shotDialog(buildSettings(&c1), L"set-func");
                sTab = 2;
                shotDialog(buildSettings(&c1), L"set-patch");
                sTab = 3;
                shotDialog(buildSettings(&c1), L"set-bug");
                sTab = 4;
                shotDialog(buildSettings(&c1), L"set-sound");
                sTab = 0;
                {
                    DlgCtx ci = {0, 0, impCmd};
                    shotDialog(buildImportant(&ci), L"imp");
                }
                {
                    JbpInfo ji;
                    char je[100];
                    jbpInfoParse(
                        "{\"id\":\"blocks\",\"name\":\"블록 편집기\",\"version\":\"1.0\",\"author\":\"JawBreaker\",\"description\":\"코드 칸을 스크래치처럼 "
                        "블록으로 바꿉니다 (예시)\",\"dll\":\"blocks.dll\"}",
                        &ji, je, sizeof je);
                    DlgCtx cj = {0, 0, jbpDlgCmd};
                    shotDialog(buildJbpInstall(&cj, &ji), L"jbp");
                }
                SAFE = 1;
                {
                    DlgCtx ci = {0, 0, impCmd};
                    shotDialog(buildImportant(&ci), L"imp-safe");
                }
                setTitle();
                InvalidateRect(hMain, NULL, FALSE);
                stPump(300);
                {
                    wchar_t sp[MAX_PATH + 16];
                    _snwprintf(sp, MAX_PATH + 16, L"%ls-safe.bmp", SELFOUT);
                    sp[MAX_PATH + 15] = 0;
                    saveShot(sp);
                }
                SAFE = 0;
                sTab = 0;
                setTitle();
                InvalidateRect(hMain, NULL, FALSE);
                DlgCtx c2 = {0, 0, apkCmd};
                shotDialog(buildApk(&c2), L"apk");
                DlgCtx c3 = {0, 0, nfCmd};
                shotDialog(buildNewFile(&c3, 0, NULL), L"newfile");
                DlgCtx c4 = {0, 0, pbDlgCmd};
                shotDialog(buildPort(&c4), L"port");
                pbDlg = NULL;
                DlgCtx c5 = {0, 0, paCmd};
                shotDialog(buildPlApply(&c5), L"plapply");
            }
            if (SHOTSONLY) shotPickFolder();
            {
                HMENU m = menuNew();
                menuAdd(m, 1, L"x", L"x", NULL, 0);
                DestroyMenu(m);
            }
            logLine(L"[selftest] theme=%d ram=%d lang=%ls", CFG.mono, CFG.ram, LANGCODE[LANG]);
            _snwprintf(p, MAX_PATH + 8, L"%ls.bmp", SELFOUT);
            p[MAX_PATH + 7] = 0;
            saveShot(p);
            /* 플러그인 탭 (API II tabView · shots.yml 이 Emulator 를 켬) */
            for (int i = 0; i < NDOCS; i++)
                if (DOCS[i].kind == 3) {
                    int keep = CURD;
                    docStash();
                    docShow(i);
                    stPump(1500);
                    _snwprintf(p, MAX_PATH + 8, L"%ls-emu.bmp", SELFOUT);
                    p[MAX_PATH + 7] = 0;
                    saveShot(p);
                    logLine(L"[selftest] plugin tab %ls", DOCS[i].path);
                    if (keep >= 0 && keep < NDOCS) {
                        docStash();
                        docShow(keep);
                    }
                    break;
                }
            /* Recorder 단추 → 녹화 메뉴 (팝업) 를 띄운 채 그림 */
            for (int i = 0; i < NPLB; i++)
                if (!wcscmp(PLB[i].tip, L"Recorder") && PLB[i].fn && PLB[i].h) {
                    RECT br;
                    GetWindowRect(PLB[i].h, &br);
                    SetCursorPos((br.left + br.right) / 2, br.bottom - 4);
                    SetForegroundWindow(hMain);
                    stPump(300);
                    _snwprintf(MENUSHOT, MAX_PATH + 16, L"%ls-recmenu.bmp", SELFOUT);
                    MENUSHOT[MAX_PATH + 15] = 0;
                    MSNEXT =
                        5; /* 녹화 · 매크로 · 해상도 · 화질 · fps → fps 하위 메뉴 (지금 값 ✓ 줄이 선택된 채 열려야 함) */
                    SetTimer(NULL, 0, 900, menuShotTimer);
                    PLB[i].fn(PLB[i].ud);
                    {
                        DWORD t0 = GetTickCount();
                        while (GetTickCount() - t0 < 2500 && GetFileAttributesW(MENUSHOT) == INVALID_FILE_ATTRIBUTES)
                            stPump(100);
                    }
                    logLine(L"[selftest] recorder menu shot=%d sub=%d", 1,
                            GetFileAttributesW(MENUSHOT) != INVALID_FILE_ATTRIBUTES);
                    break;
                }
            if (NPLS) { /* 오른쪽 사이드바 (shots.yml 이 Styler 를 켬) — 펼친 그림 · 「프로젝트」 로 바꾼 그림 */
                /* 패널 차례는 폴더 순서 (LayerCake 가 앞에 올 수 있음) — 이름으로 찾음 */
                int keepS = SIDEON, sk = 0;
                for (int k = 0; k < NPLS; k++)
                    if (!wcscmp(PLS[k].title, L"Styler")) sk = k;
                /* 코드 도식은 JB 파일로 */
                {
                    wchar_t mp[MAX_PATH];
                    _snwprintf(mp, MAX_PATH, L"%ls\\main.jb", PROJ);
                    mp[MAX_PATH - 1] = 0;
                    phOpen(mp);
                }
                SIDEON = sk;
                layout();
                stPump(800);
                _snwprintf(p, MAX_PATH + 8, L"%ls-styler.bmp", SELFOUT);
                p[MAX_PATH + 7] = 0;
                saveShot(p);
                /* OS 공통 Styler = 사이드바 창 자체에 그림 */
                HWND kid = GetWindow(PLS[sk].h, GW_CHILD);
                if (!kid) kid = PLS[sk].h;
                if (kid) {
                    LPARAM at = MAKELPARAM(SC(10) + SC(76) + SC(30), SC(20));
                    SendMessageW(kid, WM_LBUTTONDOWN, MK_LBUTTON, at);
                    SendMessageW(kid, WM_LBUTTONUP, 0, at);
                    stPump(800);
                    _snwprintf(p, MAX_PATH + 8, L"%ls-styler-proj.bmp", SELFOUT);
                    p[MAX_PATH + 7] = 0;
                    saveShot(p);
                }
                SIDEMAX = 1;
                layout();
                viewSync();
                stPump(600); /* 사이드바 전체화면 (편집기 · 탭 자리 · 로그는 그대로) */
                _snwprintf(p, MAX_PATH + 8, L"%ls-styler-max.bmp", SELFOUT);
                p[MAX_PATH + 7] = 0;
                saveShot(p);
                SIDEMAX = 0;
                layout();
                viewSync();
                logLine(L"[selftest] side panels=%d", NPLS);
                /* ModelList (shots.yml 이 켬) — 코드를 넣어 트리 · 칸 · 미리보기 · 전체화면 (로그까지 덮음) */
                {
                    int mk = -1;
                    for (int k = 0; k < NPLS; k++)
                        if (!wcscmp(PLS[k].title, L"ModelList")) mk = k;
                    typedef int (*MlIn)(const char *);
                    HMODULE mm = phPlugin(L"modellist");
                    MlIn in = mm ? (MlIn)(void *)GetProcAddress(mm, "modellist_code_in") : NULL;
                    if (mk >= 0 && in) {
                        int n = in(
                            "Use obJector call oje;\nUse jook call jook;\nrun{\n    oje.setCube([0, 1, 0], [2, 1, 2], \"base\", "
                            "\"#e08040\");\n    oje.setRotation(\"base\", [0, 30, 0]);\n    oje.setObjColor(\"base_1\", \"#4080e0\");\n"
                            "    oje.setSphere([0, 2.5, 0], [1, 1, 1], \"head\", \"#b69cff\");\n    jook.setBox([0, 1, 0], [2, 1, 2], "
                            "\"base\", 0.5, true);\n    jook.setBall([0, 2.5, 0], 0.5, \"head\", 0.5, true);\n"
                            "    oje.setMesh([2.2, 0.5, 0], [1, 1, 1], \"tri\", [[0, 0, 0], [1, 0, 0], [0, 1, 0]], [[1, 2, 3]], "
                            "\"#ffd166\");\n    jook.groupizeObj(\"base\", \"head\") as (\"bot\");\n}\n");
                        SIDEON = mk;
                        SIDEMAX = 0;
                        layout();
                        viewSync();
                        stPump(800);
                        _snwprintf(p, MAX_PATH + 8, L"%ls-modellist.bmp", SELFOUT);
                        p[MAX_PATH + 7] = 0;
                        saveShot(p);
                        typedef int (*MlTool)(int, const char *);
                        MlTool tl = (MlTool)(void *)GetProcAddress(mm, "modellist_tool");
                        if (HOST.sideMax) HOST.sideMax(PLS[mk].h, 2);
                        if (tl) tl(2, "bot");
                        stPump(800);
                        _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-full.bmp", SELFOUT);
                        p[MAX_PATH + 7] = 0;
                        saveShot(p);
                        if (tl) {
                            tl(3, "base");
                            stPump(500);
                            _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-pivot.bmp", SELFOUT);
                            p[MAX_PATH + 7] = 0;
                            saveShot(p);
                            tl(0, "bot");
                        }
                        /* 사람 모양 — 부분마다 피벗 (jook.setCenter) 을 관절 (어깨 · 팔꿈치 · 엉덩이 · 무릎 · 목 · 허리) 에
                   * 맞춤 · 피벗 도구로 묶음을 고르면 모든 관절 점이 보임 */
                        {
                            int nh = in(
                                "Use obJector call oje;\nUse jook call jook;\nrun{\n    oje.setCube([0, 2.9, 0], [1.2, 1.6, 0.6], "
                                "\"torso\", \"#4080e0\");\n    jook.setBox([0, 2.9, 0], [1.2, 1.6, 0.6], \"torso\", 0.5, "
                                "true);\n    jook.setCenter(\"torso\", [0, -0.8, 0]);\n    oje.setSphere([0, 4.15, 0], [0.8, 0.8, 0.8], "
                                "\"head\", \"#ffd1a6\");\n    jook.setBall([0, 4.15, 0], 0.4, \"head\", 0.5, "
                                "true);\n    jook.setCenter(\"head\", [0, -0.4, 0]);\n    oje.setCube([0.904, 3.127, 0], [0.3, 0.9, "
                                "0.3], \"arm_r\", \"#e08040\");\n    oje.setRotation(\"arm_r\", [0, 0, 20]);\n    jook.setBox([0.904, 3.127, "
                                "0], [0.3, 0.9, 0.3], \"arm_r\", 0.5, true);\n    jook.setCenter(\"arm_r\", [0, 0.45, "
                                "0]);\n    oje.setCube([1.444, 2.601, 0], [0.26, 0.8, 0.26], \"hand_r\", "
                                "\"#ffd1a6\");\n    oje.setRotation(\"hand_r\", [0, 0, 75]);\n    jook.setBox([1.444, 2.601, 0], [0.26, "
                                "0.8, 0.26], \"hand_r\", 0.5, true);\n    jook.setCenter(\"hand_r\", [0, 0.4, "
                                "0]);\n    oje.setCube([-0.866, 3.115, 0], [0.3, 0.9, 0.3], \"arm_l\", "
                                "\"#e08040\");\n    oje.setRotation(\"arm_l\", [0, 0, -15]);\n    jook.setBox([-0.866, 3.115, 0], [0.3, "
                                "0.9, 0.3], \"arm_l\", 0.5, true);\n    jook.setCenter(\"arm_l\", [0, 0.45, 0]);\n    oje.setCube([-1.052, "
                                "2.287, 0], [0.26, 0.8, 0.26], \"hand_l\", \"#ffd1a6\");\n    oje.setRotation(\"hand_l\", [0, 0, "
                                "-10]);\n    jook.setBox([-1.052, 2.287, 0], [0.26, 0.8, 0.26], \"hand_l\", 0.5, "
                                "true);\n    jook.setCenter(\"hand_l\", [0, 0.4, 0]);\n    oje.setCube([0.4, 1.605, 0], [0.38, 1, 0.38], "
                                "\"leg_r\", \"#3a4152\");\n    oje.setRotation(\"leg_r\", [0, 0, 8]);\n    jook.setBox([0.4, 1.605, 0], "
                                "[0.38, 1, 0.38], \"leg_r\", 0.5, true);\n    jook.setCenter(\"leg_r\", [0, 0.5, "
                                "0]);\n    oje.setCube([0.434, 0.611, 0], [0.34, 1, 0.34], \"shin_r\", "
                                "\"#3a4152\");\n    oje.setRotation(\"shin_r\", [0, 0, -4]);\n    jook.setBox([0.434, 0.611, 0], [0.34, 1, "
                                "0.34], \"shin_r\", 0.5, true);\n    jook.setCenter(\"shin_r\", [0, 0.5, 0]);\n    oje.setCube([-0.4, "
                                "1.605, 0], [0.38, 1, 0.38], \"leg_l\", \"#3a4152\");\n    oje.setRotation(\"leg_l\", [0, 0, "
                                "-8]);\n    jook.setBox([-0.4, 1.605, 0], [0.38, 1, 0.38], \"leg_l\", 0.5, "
                                "true);\n    jook.setCenter(\"leg_l\", [0, 0.5, 0]);\n    oje.setCube([-0.434, 0.611, 0], [0.34, 1, "
                                "0.34], \"shin_l\", \"#3a4152\");\n    oje.setRotation(\"shin_l\", [0, 0, 4]);\n    jook.setBox([-0.434, "
                                "0.611, 0], [0.34, 1, 0.34], \"shin_l\", 0.5, true);\n    jook.setCenter(\"shin_l\", [0, 0.5, "
                                "0]);\n    jook.groupizeObj(\"torso\", \"head\", \"arm_r\", \"hand_r\", \"arm_l\", \"hand_l\", \"leg_r\", \"shin_r\", "
                                "\"leg_l\", \"shin_l\") as (\"human\");\n}\n");
                            if (tl) tl(3, "human");
                            stPump(800);
                            _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-rig.bmp", SELFOUT);
                            p[MAX_PATH + 7] = 0;
                            saveShot(p);
                            logLine(L"[selftest] modellist rig nodes=%d full=%d", nh, SIDEMAX);
                            if (tl) tl(0, NULL);
                        }
                        /* (0.9.8 KefRame) 키프레임 · 초록 경로 (곡선 · 가운데 점) · 오른쪽 「키프레임」 칸 → 아래
                   * 애니메이팅 칸 (박학동 wave · 400 ms 자세) */
                        {
                            typedef int (*MlKef)(int, int, const char *, int);
                            MlKef kf = (MlKef)(void *)GetProcAddress(mm, "modellist_kef");
                            int nk = in(
                                "Use jawbreaker call jaw;\n"
                                "Use obJector call oje;\n"
                                "Use jook call jook;\n"
                                "Use wakppuBall call wak;\n"
                                "Use KefRame call kef;\n"
                                "run{\n"
                                "    oje.setDisplay();\n"
                                "    oje.setupObject();\n"
                                "    oje.setDisplayColor(\"#1b2230\");\n"
                                "    oje.setLight([-0.5, 1, 0.4], 0.9);\n"
                                "    oje.setCamera([3.5, 3.4, 9], [0, 2.4, 0]);\n"
                                "    oje.setPlane([0, 0, 0], [16, 0, 12], \"ground\", \"#3b4250\");\n"
                                "    jook.setMaterial(\"살\", 0.6, 1, 0.1, [3, 0.6, 0.5, 0.6]);\n"
                                "\n"
                                "    oje.setCube([0, 2.9, 0], [1.2, 1.6, 0.6], \"Torso\", \"#4080e0\");\n"
                                "    jook.setBox([0, 2.9, 0], [1.2, 1.6, 0.6], \"Torso\", 1, false);\n"
                                "    oje.setSphere([0, 4.15, 0], [0.8, 0.8, 0.8], \"Head\", \"#ffd1a6\");\n"
                                "    jook.setBall([0, 4.15, 0], 0.4, \"Head\", 0.5, false);\n"
                                "    oje.setCube([0.75, 3.2, 0], [0.3, 0.9, 0.3], \"Arm_R\", \"#e08040\");\n"
                                "    jook.setBox([0.75, 3.2, 0], [0.3, 0.9, 0.3], \"Arm_R\", 0.3, false);\n"
                                "    jook.setCenter(\"Arm_R\", [0, 0.45, 0]);\n"
                                "    oje.setCube([0.75, 2.35, 0], [0.28, 0.8, 0.28], \"Fore_R\", \"#e08040\");\n"
                                "    jook.setBox([0.75, 2.35, 0], [0.28, 0.8, 0.28], \"Fore_R\", 0.3, false);\n"
                                "    jook.setCenter(\"Fore_R\", [0, 0.4, 0]);\n"
                                "    oje.setCube([0.75, 1.75, 0], [0.26, 0.4, 0.26], \"Palm_R\", \"#ffd1a6\");\n"
                                "    jook.setBox([0.75, 1.75, 0], [0.26, 0.4, 0.26], \"Palm_R\", 0.1, false);\n"
                                "    oje.setCube([0.75, 1.48, 0.06], [0.22, 0.14, 0.1], \"Fingers_R\", \"#ffd1a6\");\n"
                                "    jook.setBox([0.75, 1.48, 0.06], [0.22, 0.14, 0.1], \"Fingers_R\", 0.05, false);\n"
                                "    jook.groupizeObj(\"Palm_R\", \"Fingers_R\") as (\"Hand_R\");\n"
                                "    oje.setCube([-0.3, 1.05, 0], [0.38, 1.3, 0.38], \"Leg_L\", \"#3a4152\");\n"
                                "    jook.setBox([-0.3, 1.05, 0], [0.38, 1.3, 0.38], \"Leg_L\", 0.5, false);\n"
                                "    jook.setCenter(\"Leg_L\", [0, 0.65, 0]);\n"
                                "    oje.setCube([0.3, 1.05, 0], [0.38, 1.3, 0.38], \"Leg_R\", \"#3a4152\");\n"
                                "    jook.setBox([0.3, 1.05, 0], [0.38, 1.3, 0.38], \"Leg_R\", 0.5, false);\n"
                                "    jook.setCenter(\"Leg_R\", [0, 0.65, 0]);\n"
                                "    jook.groupizeObj(\"Torso\", \"Head\", \"Arm_R\", \"Fore_R\", \"Hand_R\", \"Leg_L\", \"Leg_R\") as (\"ParkHakDong\");\n"
                                "    kef.setObjAnchored(\"ParkHakDong\");\n"
                                "\n"
                                "    kef.setBone(\"ParkHakDong.Arm_R\", \"ParkHakDong.Fore_R\", 1);\n"
                                "    kef.setBone(\"ParkHakDong.Fore_R\", \"ParkHakDong.Hand_R\");\n"
                                "    kef.setVector([0, 0, 1], \"front\");\n"
                                "    kef.setVectorOf(\"ParkHakDong.Torso\", \"up\", \"bodyUp\");\n"
                                "\n"
                                "    kef.setAnim(\"ParkHakDong\", \"wave\");\n"
                                "    kef.setPoint(\"w0\", \"wave\", 0);\n"
                                "    kef.setPoint(\"w1\", \"wave\", 400);\n"
                                "    kef.setPoint(\"w2\", \"wave\", 700);\n"
                                "    kef.setPoint(\"w3\", \"wave\", 1000);\n"
                                "    kef.setPointMovement(\"ParkHakDong.Arm_R\", [\"w0\", \"w1\"], 2, \"front\", 150, false, 1);\n"
                                "    kef.setPointMovement(\"ParkHakDong.Hand_R\", [\"w1\", \"w2\"], 2, \"bodyUp\", 30, false, 2);\n"
                                "    kef.setPointMovement(\"ParkHakDong.Hand_R\", [\"w2\", \"w3\"], 2, \"bodyUp\", -30, false, 2);\n"
                                "    kef.setPointMovement(\"ParkHakDong.Head\", [\"w0\", \"w1\"], 1, [0, 4.15, 0], [0.1, 4.25, 0], 1);\n"
                                "    kef.setAnimAnchor(\"ParkHakDong\", \"wave\", \"ParkHakDong.Fore_R\");\n"
                                "\n"
                                "    kef.setAnim(\"ParkHakDong\", \"step\");\n"
                                "    kef.setPoint(\"s0\", \"step\", 0);\n"
                                "    kef.setPoint(\"s1\", \"step\", 500);\n"
                                "    kef.setPointMovement(\"ParkHakDong.Leg_L\", [\"s0\", \"s1\"], 2, \"X\", 25, false, 3);\n"
                                "    kef.setPointMovement(\"ParkHakDong.Leg_R\", [\"s0\", \"s1\"], 2, \"X\", -25, false, 3);\n"
                                "    kef.setPose(\"ParkHakDong\", \"wave\", 400) as (\"handUp\");\n"
                                "\n"
                                "    oje.setPoint([-5, 0.6, 2], \"k1\");\n"
                                "    oje.setPoint([-3, 2.2, 2], \"k2\");\n"
                                "    oje.setPoint([-2, 3.4, 1], \"k3\");\n"
                                "    oje.setPoint([-1, 2.2, 0], \"k4\");\n"
                                "    oje.setPoint([-4, 0.6, -2], \"k5\");\n"
                                "    kef.setKeyFrame(\"k1\");\n"
                                "    kef.setKeyFrame(\"k2\");\n"
                                "    kef.setKeyFrame(\"k3\");\n"
                                "    kef.setKeyFrame(\"k4\");\n"
                                "    kef.setKeyFrame(\"k5\");\n"
                                "    kef.setCurve([\"k2\", \"k3\", \"k4\"], 1);\n"
                                "    kef.setMiddlePoint([\"k4\", \"k5\"], [-1.5, 0.6, -2], \"m\");\n"
                                "    oje.setSphere([-5, 0.6, 2], [0.5, 0.5, 0.5], \"drone\", \"#e05050\");\n"
                                "    kef.setObjKef([\"k1\", \"k2\", \"k3\", \"k4\", \"k5\"], \"drone\", \"air\");\n"
                                "    kef.moveasKef(\"drone\", \"air\", 4, 0);\n"
                                "\n"
                                "}\n"
                                "\n");
                            if (kf) kf(1, 0, NULL, -1);
                            if (tl) tl(0, NULL);
                            stPump(800);
                            _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-kef.bmp", SELFOUT);
                            p[MAX_PATH + 7] = 0;
                            saveShot(p);
                            if (kf) kf(0, 1, "wave", 400);
                            stPump(800);
                            _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-kef-anim.bmp", SELFOUT);
                            p[MAX_PATH + 7] = 0;
                            saveShot(p);
                            logLine(L"[selftest] modellist kef nodes=%d keyframes=%d", nk,
                                    kf ? kf(0, 0, NULL, -1) : -1);
                            /* 손가락 시뮬레이터 리깅 (shots.yml 이 examples/fingers/main.jb 를 fingers-rig.jb 로 둠 · 함수
                       * 펼치기) — 뼈 · 피벗 (관절) · 검지 접기 · 엄지 감싸기 */
                            {
                                wchar_t fp[MAX_PATH + 32];
                                _snwprintf(fp, MAX_PATH + 32, L"%ls\\fingers-rig.jb", PROJ);
                                fp[MAX_PATH + 31] = 0;
                                DWORD fl;
                                char *fs = readFileA(fp, &fl);
                                if (fs) {
                                    int nf = in(fs);
                                    free(fs);
                                    if (kf) kf(1, 0, NULL, -1);
                                    if (tl) tl(3, "Hand");
                                    stPump(800);
                                    _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-fingers.bmp", SELFOUT);
                                    p[MAX_PATH + 7] = 0;
                                    saveShot(p);
                                    if (tl) tl(0, NULL);
                                    if (kf) kf(1, 1, "foldI", 200);
                                    stPump(800);
                                    _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-fingers-anim.bmp", SELFOUT);
                                    p[MAX_PATH + 7] = 0;
                                    saveShot(p);
                                    if (kf) kf(0, 1, "thumbWrap", 300);
                                    stPump(800);
                                    _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-fingers-thumb.bmp", SELFOUT);
                                    p[MAX_PATH + 7] = 0;
                                    saveShot(p);
                                    /* 뼈 ↔ 노드 트리: 검지 첫마디 (I1) 를 X 60° 돌리면 뼈 자식 I2 · I3 가 관절 둘레로
                               * 따라옴 · 트리에 뼈 들여쓰기 · 복사 코드에 setBone */
                                    {
                                        typedef int (*MlSet)(const char *, int, double);
                                        MlSet st = (MlSet)(void *)GetProcAddress(mm, "modellist_set");
                                        typedef char *(*MlOut)(int);
                                        typedef void (*MlFree)(void *);
                                        MlOut co = (MlOut)(void *)GetProcAddress(mm, "modellist_code_out");
                                        MlFree cf = (MlFree)(void *)GetProcAddress(mm, "modellist_free");
                                        if (kf) kf(1, 0, NULL, -1);
                                        int si = st ? st("I1", 3, 60) : -2;
                                        stPump(800);
                                        _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-fingers-tree.bmp", SELFOUT);
                                        p[MAX_PATH + 7] = 0;
                                        saveShot(p);
                                        int nbone = 0;
                                        char *cs = co ? co(1) : NULL;
                                        if (cs) {
                                            for (const char *q = cs; (q = strstr(q, ".setBone(")); q++) nbone++;
                                            if (cf) cf(cs);
                                        }
                                        logLine(L"[selftest] modellist fingers set=%d setBone=%d", si, nbone);
                                    }
                                    /* 아래 칸 키프레임 편집: 새 애니메이션 → 키프레임 0 · 500 ms → 두 개 고른 채 I1 회전
                               * 무브먼트 → 끝 70° → 250 ms 자세 · 내보낸 코드에 setPointMovement */
                                    {
                                        typedef int (*MlAn)(int, const char *, double);
                                        MlAn an = (MlAn)(void *)GetProcAddress(mm, "modellist_anim");
                                        typedef char *(*MlOut)(int);
                                        typedef void (*MlFree)(void *);
                                        MlOut co = (MlOut)(void *)GetProcAddress(mm, "modellist_code_out");
                                        MlFree cf = (MlFree)(void *)GetProcAddress(mm, "modellist_free");
                                        int na = -9, nk = -9, nm = -9, nmv = 0;
                                        if (an) {
                                            na = an(0, "I1", 0);
                                            an(1, NULL, 0);
                                            nk = an(1, NULL, 500);
                                            nm = an(3, "I1", 2);
                                            an(12, NULL, 70);
                                            an(5, NULL, 250);
                                        }
                                        stPump(800);
                                        _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-anim-edit.bmp", SELFOUT);
                                        p[MAX_PATH + 7] = 0;
                                        saveShot(p);
                                        char *cs = co ? co(1) : NULL;
                                        if (cs) {
                                            for (const char *q = cs; (q = strstr(q, ".setPointMovement(")); q++) nmv++;
                                            if (cf) cf(cs);
                                        }
                                        logLine(L"[selftest] modellist anim edit anims=%d keys=%d moves=%d code=%d", na,
                                                nk, nm, nmv);
                                    }
                                    logLine(L"[selftest] modellist fingers nodes=%d keyframes=%d", nf,
                                            kf ? kf(0, 0, NULL, -1) : -1);
                                    if (kf) kf(0, 0, NULL, -1);
                                }
                            }
                        }
                        /* 부드러운 모델링: 도형 · 회전체 · 메타볼 · 직접 만든 면 · 면 곡선 · 다듬기 → 미리보기 · 만들기
                   * 목록 (네 칸) · 내보낸 코드 */
                        {
                            int ns = in(
                                "Use obJector call oje;\nrun{\n    oje.setupObject();\n"
                                "    oje.setShape([-2.4, 0, 0], [1, 1, 1], \"cyl\", \"cylinder\", 24, "
                                "\"#7fb3ff\");\n    oje.setShape([-1.2, 0, 0], [1, 1, 1], \"tor\", \"torus\", [24, 12, 0.35], \"#ff9f6e\");\n"
                                "    oje.setShape([0, 0, 0], [1, 1, 1], \"arc\", \"arch\", 16, \"#c8a07a\");\n    oje.setShape([1.2, 0, 0], "
                                "[1, 1, 1], \"stp\", \"stairs\", 5, \"#9ab0c8\");\n"
                                "    oje.setLathe([2.4, 0, 0], [1, 1, 1], \"vase\", [[0, -0.5], [0.3, -0.5], [0.45, -0.15], [0.2, "
                                "0.3], [0.28, 0.5], [0, 0.5]], 24, \"#6fb7c9\");\n"
                                "    oje.setBlob([-1.8, 0, 1.4], [1, 1, 1], \"blob\", [[-0.28, 0, 0, 0.35], [0.28, 0, 0, 0.35], [0, "
                                "0.3, 0, 0.25]], 32, \"#7fe0c0\");\n"
                                "    oje.setCube([0, 0, 1.4], [1, 1, 1], \"pillow\", \"#e07050\");\n    oje.setFaceCurve(\"pillow\", 1, "
                                "0.35, 6);\n    oje.setSmooth(\"pillow\", 0);\n"
                                "    oje.setSurface([1.8, 0, 1.4], [1, 1, 1], \"hex\", [[0.5, 0.5, 0], [0.25, 0.5, 0.433], [-0.25, "
                                "0.5, 0.433], [-0.5, 0.5, 0], [-0.25, 0.5, -0.433], [0.25, 0.5, -0.433], [0.5, -0.5, 0], [0.25, "
                                "-0.5, 0.433], [-0.25, -0.5, 0.433], [-0.5, -0.5, 0], [-0.25, -0.5, -0.433], [0.25, -0.5, -0.433]], "
                                "[[6, 5, 4, 3, 2, 1], [7, 8, 9, 10, 11, 12], [1, 2, 8, 7], [2, 3, 9, 8], [3, 4, 10, 9], [4, 5, 11, "
                                "10], [5, 6, 12, 11], [6, 1, 7, 12]], \"#ffd166\");\n"
                                "    oje.setFaceCurve(\"hex\", 1, 0.5, 2);\n}\n");
                            if (tl) tl(0, "pillow");
                            stPump(800);
                            _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-shapes.bmp", SELFOUT);
                            p[MAX_PATH + 7] = 0;
                            saveShot(p);
                            typedef int (*MlMenu)(int);
                            MlMenu mn = (MlMenu)(void *)GetProcAddress(mm, "modellist_menu");
                            if (mn) mn(1);
                            stPump(600);
                            _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-addmenu.bmp", SELFOUT);
                            p[MAX_PATH + 7] = 0;
                            saveShot(p);
                            if (mn) mn(0);
                            typedef char *(*MlOut)(int);
                            typedef void (*MlFree)(void *);
                            MlOut co = (MlOut)(void *)GetProcAddress(mm, "modellist_code_out");
                            MlFree cf = (MlFree)(void *)GetProcAddress(mm, "modellist_free");
                            int c1 = 0, c2 = 0, c3 = 0;
                            char *cs = co ? co(1) : NULL;
                            if (cs) {
                                const char *q;
                                for (q = cs; (q = strstr(q, ".setShape(")); q++) c1++;
                                for (q = cs; (q = strstr(q, ".setFaceCurve(")); q++) c2++;
                                for (q = cs; (q = strstr(q, ".setLathe(")); q++) c3++;
                                if (cf) cf(cs);
                            }
                            logLine(L"[selftest] modellist shapes nodes=%d setShape=%d setFaceCurve=%d setLathe=%d", ns,
                                    c1, c2, c3);
                            /* Blender 단축키: G X 2 Enter · Shift+D Z 1 · R Y 90 · Ctrl+Z · Ctrl+Shift+Z · H · Alt+H · 그림
                       * (옮기는 중 · F1 표) */
                            {
                                typedef int (*MlKey)(int, int);
                                typedef double (*MlVal)(const char *, int);
                                typedef int (*MlCnt)(void);
                                MlKey ky = (MlKey)(void *)GetProcAddress(mm, "modellist_key");
                                MlVal vl = (MlVal)(void *)GetProcAddress(mm, "modellist_val");
                                MlCnt cn = (MlCnt)(void *)GetProcAddress(mm, "modellist_count");
                                if (ky && vl && cn) {
                                    if (tl) tl(0, "pillow");
                                    double x0 = vl("pillow", 0), z0 = vl("pillow", 2);
                                    int n0 = cn();
                                    ky('G', 0);
                                    ky('X', 0);
                                    ky('2', 0);
                                    ky(VK_RETURN, 0);
                                    double gx = vl("pillow", 0) - x0;
                                    ky('D', 2);
                                    ky('Z', 0);
                                    ky('1', 0);
                                    ky(VK_RETURN, 0);
                                    int n1 = cn();
                                    double dz = vl("pillow1", 2) - z0;
                                    ky('R', 0);
                                    ky('Y', 0);
                                    ky('9', 0);
                                    ky('0', 0);
                                    ky(VK_RETURN, 0);
                                    double ry = vl("pillow1", 4);
                                    ky('Z', 1);
                                    double ru = vl("pillow1", 4);
                                    ky('Z', 3);
                                    double rr = vl("pillow1", 4);
                                    ky('H', 0);
                                    int nh = cn();
                                    ky('H', 4);
                                    int ns2 = cn();
                                    ky('G', 0);
                                    ky('X', 0);
                                    ky('1', 0);
                                    ky(VK_OEM_PERIOD, 0);
                                    ky('5', 0);
                                    stPump(500);
                                    _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-keys.bmp", SELFOUT);
                                    p[MAX_PATH + 7] = 0;
                                    saveShot(p);
                                    ky(VK_ESCAPE, 0);
                                    double esc = vl("pillow1", 0) - vl("pillow", 0);
                                    ky(VK_F1, 0);
                                    stPump(500);
                                    _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-help.bmp", SELFOUT);
                                    p[MAX_PATH + 7] = 0;
                                    saveShot(p);
                                    ky(VK_F1, 0);
                                    logLine(
                                        L"[selftest] modellist keys g=%.2f dup=%d dz=%.2f rot=%.1f undo=%.1f redo=%.1f hide=%d show=%d esc=%.2f",
                                        gx, (n1 % 1000) - (n0 % 1000), dz, ry, ru, rr, nh / 1000, ns2 / 1000, esc);
                                } else logLine(L"[selftest] modellist keys missing");
                            }
                        }
                        { /* 2D (DisPlayer · colliders 코드 → 2D 로 바뀜 · 전체화면 강제) */
                            int n2 = in(
                                "Use DisPlayer call dis;\nUse colliders call col;\nrun{\n    dis.setupObject();\n    dis.setObject([0, "
                                "-150], \"floor\", [600, 20], \"#3a4152\");\n    col.setCollider([0, -150], [600, 20], \"floor\", 0, "
                                "false);\n"
                                "    dis.setObject([-80, 20], \"plank\", [160, 30], \"#ffd166\");\n    col.setCollider([-80, 20], [160, "
                                "30], \"plank\", 0.3, true);\n    col.setCenter(\"plank\", [30, 0]);\n    dis.rotateObj(\"plank\", 20, 0);\n"
                                "    dis.setObjCyl([150, 60], \"ball\", 40, \"#4de2b4\");\n    dis.setObjPlg([-250, -100], [-150, -100], "
                                "[-200, -20], \"tri\", \"#ff5d8f\");\n}\n");
                            if (tl) tl(2, "plank");
                            stPump(800);
                            _snwprintf(p, MAX_PATH + 8, L"%ls-modellist-2d.bmp", SELFOUT);
                            p[MAX_PATH + 7] = 0;
                            saveShot(p);
                            logLine(L"[selftest] modellist 2d nodes=%d full=%d", n2, SIDEMAX);
                            typedef void (*MlDim)(int);
                            MlDim dm = (MlDim)(void *)GetProcAddress(mm, "modellist_dim");
                            if (dm) dm(0);
                            if (tl) tl(0, "bot");
                        }
                        logLine(L"[selftest] modellist nodes=%d full=%d log=%d", n, SIDEMAX,
                                IsWindowVisible(hLog) ? 1 : 0);
                        SIDEMAX = 0;
                        layout();
                        viewSync();
                    }
                }
                /* LayerCake (2D ModelList · shots.yml 이 켬) — 층 (setObjLayer) 이 코드로 왔다 갔다 하는지 */
                {
                    int lk = -1;
                    for (int k = 0; k < NPLS; k++)
                        if (!wcscmp(PLS[k].title, L"LayerCake")) lk = k;
                    typedef int (*LcIn)(const char *);
                    HMODULE lm = phPlugin(L"layercake");
                    LcIn lin = lm ? (LcIn)(void *)GetProcAddress(lm, "modellist_code_in") : NULL;
                    if (lk >= 0 && lin) {
                        int n = lin(
                            "Use DisPlayer call dis;\nrun{\n    dis.setupObject();\n    dis.setObject([0, -150], \"floor\", [600, "
                            "20], \"#3a4152\");\n    dis.setObject([-80, 20], \"back\", [260, 160], \"#4a90d9\");\n"
                            "    dis.setObject([-20, 0], \"front\", [160, 120], \"#ffd166\");\n    dis.setObjLayer(\"back\", "
                            "2);\n    dis.setObjCyl([150, 60], \"ball\", 40, \"#4de2b4\");\n}\n");
                        SIDEON = lk;
                        SIDEMAX = 0;
                        layout();
                        viewSync();
                        stPump(800);
                        typedef int (*LcTool)(int, const char *);
                        LcTool lt = (LcTool)(void *)GetProcAddress(lm, "modellist_tool");
                        if (lt) lt(0, "back");
                        stPump(600);
                        _snwprintf(p, MAX_PATH + 8, L"%ls-layercake.bmp", SELFOUT);
                        p[MAX_PATH + 7] = 0;
                        saveShot(p);
                        typedef char *(*LcOut)(int);
                        typedef void (*LcFree)(void *);
                        LcOut lo = (LcOut)(void *)GetProcAddress(lm, "modellist_code_out");
                        LcFree lf = (LcFree)(void *)GetProcAddress(lm, "modellist_free");
                        char *cs = lo ? lo(1) : NULL;
                        int lay = cs && strstr(cs, ".setObjLayer(\"back\", 2)") ? 1 : 0;
                        if (cs && lf) lf(cs);
                        logLine(L"[selftest] layercake nodes=%d layer=%d full=%d", n, lay, SIDEMAX);
                        if (lt) lt(0, NULL);
                        SIDEMAX = 0;
                        layout();
                        viewSync();
                    }
                }
                SIDEON = keepS;
                layout();
                stPump(100);
            }
            if (NPTH) { /* 플러그인 테마 (API 2 · shots.yml 이 forest 예제를 켬) — 주 창 + 설정 「표시」 탭 */
                wcscpy(PTSEL, PTH[0].name);
                applyTheme();
                stPump(300);
                _snwprintf(p, MAX_PATH + 8, L"%ls-ptheme.bmp", SELFOUT);
                p[MAX_PATH + 7] = 0;
                saveShot(p);
                {
                    DlgCtx cp = {0, 0, setCmd};
                    sTab = 0;
                    shotDialog(buildSettings(&cp), L"set-ptheme");
                }
                PTSEL[0] = 0;
                applyTheme();
            }
            {
                int keep = CFG.mono;
                const wchar_t *nm[3] = {NULL, L"dark", L"light"}; /* 테마 그림 (설정은 저장하지 않음) */
                for (int t = 1; t <= 2; t++) {
                    CFG.mono = t;
                    applyTheme();
                    MSG mm;
                    DWORD t0 = GetTickCount();
                    while (GetTickCount() - t0 < 300) {
                        while (PeekMessageW(&mm, NULL, 0, 0, PM_REMOVE)) {
                            TranslateMessage(&mm);
                            DispatchMessageW(&mm);
                        }
                        Sleep(20);
                    }
                    _snwprintf(p, MAX_PATH + 8, L"%ls-%ls.bmp", SELFOUT, nm[t]);
                    p[MAX_PATH + 7] = 0;
                    saveShot(p);
                    if (t == 2) {
                        DlgCtx c3 = {0, 0, setCmd};
                        sTab = 1;
                        shotDialog(buildSettings(&c3), L"set-light");
                        sTab = 0;
                    }
                }
                CFG.mono = keep;
                applyTheme();
            }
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
            return;
        }
    }
}
