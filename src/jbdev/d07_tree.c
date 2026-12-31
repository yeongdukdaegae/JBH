/* d07_tree.c — 탐색기 (목록 · 프로젝트 열기)
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 탐색기 ================= */
/* 다시 읽을 때 펼친 폴더를 그대로 (처음 = 최상위 폴더만 펼침) */
static wchar_t **TOPEN;
static int NTOPEN, TKEEP;

static int treeWantOpen(const wchar_t *full, int depth) {
    if (!TKEEP) return depth == 0;
    for (int i = 0; i < NTOPEN; i++)
        if (!_wcsicmp(TOPEN[i], full)) return 1;
    return 0;
}

static void treeSaveOpen(HTREEITEM it) {
    for (; it; it = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)it)) {
        TVITEMW tv;
        tv.mask = TVIF_PARAM | TVIF_STATE;
        tv.stateMask = TVIS_EXPANDED;
        tv.hItem = it;
        SendMessageW(hTree, TVM_GETITEMW, 0, (LPARAM)&tv);
        if (tv.lParam >= 0 && tv.lParam < NTP && (tv.state & TVIS_EXPANDED)) {
            TOPEN = realloc(TOPEN, sizeof(wchar_t *) * (NTOPEN + 1));
            TOPEN[NTOPEN++] = _wcsdup(TPATHS[tv.lParam]);
        }
        treeSaveOpen((HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_CHILD, (LPARAM)it));
    }
}

static void treeOpenAlso(const wchar_t *dir) {
    TOPEN = realloc(TOPEN, sizeof(wchar_t *) * (NTOPEN + 1));
    TOPEN[NTOPEN++] = _wcsdup(dir);
}

static void treeAdd(HTREEITEM parent, const wchar_t *dir, int depth) {
    if (depth > 12) return;
    wchar_t pat[MAX_PATH];
    _snwprintf(pat, MAX_PATH, L"%ls\\*", dir);
    pat[MAX_PATH - 1] = 0;
    for (int pass = 0; pass < 2; pass++) { /* 폴더 먼저 */
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) return;
        do {
            if (fd.cFileName[0] == L'.') continue;
            int isd = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (isd != (pass == 0)) continue;
            if (isd && depth == 0 && !_wcsicmp(fd.cFileName, L"build")) continue; /* 만들어진 파일 */
            wchar_t full[MAX_PATH];
            _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
            full[MAX_PATH - 1] = 0;
            TPATHS = realloc(TPATHS, sizeof(wchar_t *) * (NTP + 1));
            TPATHS[NTP] = _wcsdup(full);
            TISDIR = realloc(TISDIR, NTP + 1);
            TISDIR[NTP] = (char)isd;
            TVINSERTSTRUCTW ti;
            ZeroMemory(&ti, sizeof ti);
            ti.hParent = parent;
            ti.hInsertAfter = TVI_LAST;
            ti.item.mask = TVIF_TEXT | TVIF_PARAM;
            ti.item.pszText = fd.cFileName;
            ti.item.lParam = NTP++;
            HTREEITEM it = (HTREEITEM)SendMessageW(hTree, TVM_INSERTITEMW, 0, (LPARAM)&ti);
            if (isd) {
                treeAdd(it, full, depth + 1);
                if (treeWantOpen(full, depth)) SendMessageW(hTree, TVM_EXPAND, TVE_EXPAND, (LPARAM)it);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}

static void findDocs(void) { /* 내장 설명서: NATDIR\docs\<언어>\*.jbl (없으면 ko) */
    NDOC = 0;
    wchar_t dir[MAX_PATH], pat[MAX_PATH];
    _snwprintf(dir, MAX_PATH, L"%ls\\docs\\%ls", NATDIR, LANGCODE[LANG]);
    dir[MAX_PATH - 1] = 0;
    if (!dirExists(dir)) {
        _snwprintf(dir, MAX_PATH, L"%ls\\docs\\ko", NATDIR);
        dir[MAX_PATH - 1] = 0;
    }
    static const wchar_t *ORDER[] = {L"jawbreaker.jbl",
                                     L"Zerver.jbl",
                                     L"Store.jbl",
                                     L"Locmitt.jbl",
                                     L"DisPlayer.jbl",
                                     L"obJector.jbl",
                                     L"colliders.jbl",
                                     L"Canvas.jbl",
                                     L"Magellan.jbl",
                                     L"soundMaster.jbl",
                                     L"mozzarella.jbl",
                                     L"SeongBin.jbl",
                                     L"YunMint.jbl",
                                     L"jook.jbl",
                                     L"Terra.jbl",
                                     L"wakppuBall.jbl",
                                     L"Fluwery.jbl",
                                     L"SteamFunk.jbl",
                                     L"GLManager.jbl",
                                     L"KefRame.jbl",
                                     L"PageJaw.jbl",
                                     L"optix.jbl",
                                     NULL};
    for (int i = 0; ORDER[i] && NDOC < 32; i++) {
        _snwprintf(pat, MAX_PATH, L"%ls\\%ls", dir, ORDER[i]);
        pat[MAX_PATH - 1] = 0;
        if (fileExists(pat)) wcscpy(DOCP[NDOC++], pat);
    }
    plDocsAdd(); /* 플러그인이 넣은 쪽 */
}

static void treeReload(void) {
    SendMessageW(hTree, WM_SETREDRAW, FALSE, 0);
    TKEEP = NTP > 0 && PROJ[0] && !_wcsnicmp(TPATHS[0], PROJ, wcslen(PROJ)); /* 같은 프로젝트를 다시 읽음 */
    if (TKEEP) treeSaveOpen((HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_ROOT, 0));
    SendMessageW(hTree, TVM_SELECTITEM, TVGN_CARET, 0); /* 고른 줄을 먼저 풂 (지우는 동안 옆 줄로 옮겨 가지 않게) */
    SendMessageW(hTree, TVM_DELETEITEM, 0, (LPARAM)TVI_ROOT);
    for (int i = 0; i < NTP; i++) free(TPATHS[i]);
    free(TPATHS);
    TPATHS = NULL;
    free(TISDIR);
    TISDIR = NULL;
    NTP = 0;
    if (PROJ[0]) treeAdd(TVI_ROOT, PROJ, 0);
    for (int i = 0; i < NTOPEN; i++) free(TOPEN[i]);
    free(TOPEN);
    TOPEN = NULL;
    NTOPEN = 0;
    TKEEP = 0;
    if (NDOC) {
        TVINSERTSTRUCTW ti;
        ZeroMemory(&ti, sizeof ti);
        ti.hParent = TVI_ROOT;
        ti.hInsertAfter = TVI_LAST;
        ti.item.mask = TVIF_TEXT | TVIF_PARAM;
        ti.item.pszText = (wchar_t *)T(S_DOCS);
        ti.item.lParam = LP_DOCROOT;
        HTREEITEM r = (HTREEITEM)SendMessageW(hTree, TVM_INSERTITEMW, 0, (LPARAM)&ti);
        for (int i = 0; i < NDOC; i++) {
            ti.hParent = r;
            ti.item.pszText = (wchar_t *)baseName(DOCP[i]);
            ti.item.lParam = -(i + 1);
            SendMessageW(hTree, TVM_INSERTITEMW, 0, (LPARAM)&ti);
        }
        if (!PROJ[0]) SendMessageW(hTree, TVM_EXPAND, TVE_EXPAND, (LPARAM)r);
    }
    SendMessageW(hTree, WM_SETREDRAW, TRUE, 0);
    DSSIG = dsSig(); /* 폴더 새로고침이 방금 읽은 것을 다시 읽지 않게 */
}

static void rememberProj(void) {
    wchar_t app[MAX_PATH], p[MAX_PATH];
    DWORD an = GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH);
    if (!an || an >= MAX_PATH - 40) return;
    _snwprintf(p, MAX_PATH, L"%ls\\JDH", app);
    CreateDirectoryW(p, NULL);
    _snwprintf(p, MAX_PATH, L"%ls\\JDH\\dev-last.txt", app);
    p[MAX_PATH - 1] = 0;
    char u8[MAX_PATH * 4];
    int n = WideCharToMultiByte(CP_UTF8, 0, PROJ, -1, u8, sizeof u8, NULL, NULL);
    if (n > 0) writeFileA(p, u8, (DWORD)n - 1);
}

static void enableButtons(void) {
    int run = childProc != NULL, p = PROJ[0] != 0;
    EnableWindow(hBtn[B_CHECK], p && !run);
    EnableWindow(hBtn[B_RUN], p && !run);
    EnableWindow(hBtn[B_DEBUG], p && !run);
    EnableWindow(hBtn[B_STOP], run);
    EnableWindow(hBtn[B_SHELL], p);
    EnableWindow(hBtn[B_ADDFILE], p);
    EnableWindow(hBtn[B_ADDDIR], p);
    EnableWindow(hBtn[B_RENAMEB], p);
    EnableWindow(hBtn[B_DELB], p);
    EnableWindow(hBtn[B_MOREB], p);
}

static int openProject(const wchar_t *dir) {
    wchar_t full[MAX_PATH], jbs[MAX_PATH];
    if (!GetFullPathNameW(dir, MAX_PATH, full, NULL)) return 0;
    size_t L = wcslen(full);
    while (L > 3 && full[L - 1] == L'\\') full[--L] = 0;
    _snwprintf(jbs, MAX_PATH, L"%ls\\project.jbs", full);
    jbs[MAX_PATH - 1] = 0;
    if (!fileExists(jbs)) {
        msgf(MB_ICONWARNING, L"%ls", T(S_NOTPROJ));
        return 0;
    }
    if (!askSaveAll()) return 0;
    closeAll();
    /* 프로젝트를 열면 순정 편집기 모드는 끝 (왼쪽 줄 · 로그 다시) */
    if (SOLO) {
        SOLO = 0;
        EXPL = 1;
        LOGV = 1;
        HIDEP[JDH_PANE_STRIP] = 0;
    }
    wcscpy(PROJ, full);
    treeReload();
    rememberProj();
    recentAdd(PROJ);
    btnTexts();
    showWelcome(0);
    layout();
    /* main 파일: project.jbs 의 "main = …" (없으면 main.jb) */
    wchar_t mainp[MAX_PATH];
    _snwprintf(mainp, MAX_PATH, L"%ls\\main.jb", PROJ);
    mainp[MAX_PATH - 1] = 0;
    DWORD n;
    char *b = readFileA(jbs, &n);
    if (b) {
        for (char *ln = b; ln && *ln;) {
            char *nx = strchr(ln, '\n');
            if (nx) *nx = 0;
            char *q = ln;
            while (*q == ' ' || *q == '\t') q++;
            if (!strncmp(q, "main", 4)) {
                q += 4;
                while (*q == ' ' || *q == '\t') q++;
                if (*q == '=') {
                    q++;
                    while (*q == ' ' || *q == '\t') q++;
                    char *e = q + strlen(q);
                    while (e > q && (e[-1] == '\r' || e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
                    wchar_t wm[MAX_PATH];
                    int m = MultiByteToWideChar(CP_UTF8, 0, q, -1, wm, MAX_PATH);
                    if (m > 1) {
                        for (wchar_t *c = wm; *c; c++)
                            if (*c == L'/') *c = L'\\';
                        _snwprintf(mainp, MAX_PATH, L"%ls\\%ls", PROJ, wm);
                        mainp[MAX_PATH - 1] = 0;
                    }
                }
            }
            ln = nx ? nx + 1 : NULL;
        }
        free(b);
    }
    if (fileExists(mainp)) openFile(mainp, 0);
    plFire(JDH_EV_PROJECT, PROJ);
    setTitle();
    enableButtons();
    return 1;
}

static void closeProject(void) {
    if (!PROJ[0] || !askSaveAll()) return;
    closeAll();
    PROJ[0] = 0;
    treeReload();
    btnTexts();
    setTitle();
    enableButtons();
    showWelcome(1);
}

/* 폴더 고르기 = Windows 11 파일 탐색기 모양 (IFileOpenDialog · FOS_PICKFOLDERS) · 안 되면 예전 트리 창 */
static const GUID JB_CLSID_FileOpenDialog = {
    0xDC1C5A9C, 0xE88A, 0x4DDE, {0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7}};
static const GUID JB_IID_IFileOpenDialog = {
    0xD57C7288, 0xD4AD, 0x4768, {0xBE, 0x02, 0x9D, 0x96, 0x95, 0x32, 0xD9, 0x60}};
static const GUID JB_IID_IShellItem = {0x43826D1E, 0xE718, 0x42EE, {0xBC, 0x55, 0xA1, 0xE2, 0x61, 0xC3, 0x7B, 0xFE}};

static int pickFolder(wchar_t *out, int n) { /* 1 = 골랐음 · 0 = 취소 · -1 = 이 창을 못 씀 */
    IFileOpenDialog *d = NULL;
    uiLangApply();
    if (FAILED(CoCreateInstance(&JB_CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &JB_IID_IFileOpenDialog,
                                (void **)&d)) ||
        !d)
        return -1;
    int r = 0;
    DWORD fo = 0;
    d->lpVtbl->GetOptions(d, &fo);
    d->lpVtbl->SetOptions(d, fo | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    d->lpVtbl->SetTitle(d, T(S_PICKDIR));
    /* 창 이름 · 단추 · 칸 이름 = JDH 의 언어 (Windows 의 언어가 달라도) */
    d->lpVtbl->SetOkButtonLabel(d, T(S_PICKOK));
    d->lpVtbl->SetFileNameLabel(d, T(S_PICKLBL));
    if (PROJ[0]) { /* 지금 프로젝트의 위 폴더에서 시작 */
        wchar_t up[MAX_PATH];
        wcsncpy(up, PROJ, MAX_PATH - 1);
        up[MAX_PATH - 1] = 0;
        wchar_t *sl = wcsrchr(up, L'\\');
        if (sl) *sl = 0;
        IShellItem *si = NULL;
        if (SUCCEEDED(SHCreateItemFromParsingName(up, NULL, &JB_IID_IShellItem, (void **)&si)) && si) {
            d->lpVtbl->SetFolder(d, si);
            si->lpVtbl->Release(si);
        }
    }
    if (SUCCEEDED(d->lpVtbl->Show(d, hMain))) {
        IShellItem *it = NULL;
        if (SUCCEEDED(d->lpVtbl->GetResult(d, &it)) && it) {
            PWSTR p = NULL;
            if (SUCCEEDED(it->lpVtbl->GetDisplayName(it, SIGDN_FILESYSPATH, &p)) && p) {
                wcsncpy(out, p, n - 1);
                out[n - 1] = 0;
                r = 1;
                CoTaskMemFree(p);
            }
            it->lpVtbl->Release(it);
        }
    }
    d->lpVtbl->Release(d);
    return r;
}

/* 시험용 (--shots): 폴더 열기 창이 뜨면 화면에서 그림을 떠 「-open」 으로 남기고 취소로 닫음 (창은 모달이라 타이머로) */
static int PF_TICK, PF_SEEN;
static HWND PF_DLG;
static void saveScreenOf(HWND hw, const wchar_t *path);

static BOOL CALLBACK pfFind(HWND w, LPARAM lp) {
    wchar_t c[32];
    GetClassNameW(w, c, 32);
    if (!wcscmp(c, L"#32770") && IsWindowVisible(w)) {
        *(HWND *)lp = w;
        return FALSE;
    }
    return TRUE;
}

static void CALLBACK pfTimer(HWND h, UINT msg, UINT_PTR id, DWORD t) {
    (void)h;
    (void)msg;
    (void)t;
    HWND d = NULL;
    EnumThreadWindows(GetCurrentThreadId(), pfFind, (LPARAM)&d);
    PF_TICK++;
    if (d) {
        PF_DLG = d;
        if (++PF_SEEN == 6) {
            SetForegroundWindow(d);
            return;
        }
    }
    if (d && PF_SEEN >= 8) { /* 다 그려질 때까지 4초쯤 기다린 뒤 */
        wchar_t p[MAX_PATH + 24];
        _snwprintf(p, MAX_PATH + 24, L"%ls-open-%ls.bmp", SELFOUT, LANGCODE[LANG]);
        p[MAX_PATH + 23] = 0;
        saveScreenOf(d, p);
        KillTimer(NULL, id);
        PostMessageW(d, WM_COMMAND, IDCANCEL, 0);
        return;
    }
    if (PF_TICK > 60) {
        KillTimer(NULL, id);
        if (PF_DLG) PostMessageW(PF_DLG, WM_COMMAND, IDCANCEL, 0);
    }
}

static void shotPickFolder(void) { /* 5 개 언어 모두 (창 이름 · 단추 · 칸 이름) */
    int keep = LANG;
    for (int l = 0; l < 5; l++) {
        LANG = l;
        PF_TICK = PF_SEEN = 0;
        PF_DLG = NULL;
        SetTimer(NULL, 0, 500, pfTimer);
        wchar_t fp[MAX_PATH];
        int k = pickFolder(fp, MAX_PATH);
        logLine(L"[selftest] open %ls dialog=%d seen=%d", LANGCODE[l], k, PF_SEEN);
    }
    LANG = keep;
}

static void cmdOpen(void) {
    wchar_t fp[MAX_PATH];
    int k = pickFolder(fp, MAX_PATH);
    if (k == 1) {
        openProject(fp);
        return;
    }
    if (k == 0) return;
    BROWSEINFOW bi;
    ZeroMemory(&bi, sizeof bi);
    bi.hwndOwner = hMain;
    bi.lpszTitle = T(S_PICKDIR);
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pl = SHBrowseForFolderW(&bi);
    if (!pl) return;
    wchar_t p[MAX_PATH];
    if (SHGetPathFromIDListW(pl, p)) openProject(p);
    CoTaskMemFree(pl);
}
