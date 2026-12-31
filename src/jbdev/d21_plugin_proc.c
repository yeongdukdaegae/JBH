/* d21_plugin_proc.c — 플러그인 API: 프로그램 띄우기 · 플러그인 모두 켜기 / 끄기
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* uSpawn (OS 공통): 창 없이 실행 · 출력 모음 (뒤 스레드) · 끝나면 UI 스레드 (50 ms 타이머) 에서 fn */
typedef struct {
    volatile LONG used, done;
    HANDLE job, proc;
    char *out;
    DWORD n;
    int code;
    wchar_t cmd[4096], cwd[MAX_PATH];
    JdhSpawnFn fn;
    void *ud;
} WSp;

static WSp WSP[16];
static UINT_PTR WSPTM;

static DWORD WINAPI spThread(LPVOID a) {
    WSp *p = (WSp *)a;
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE rd = NULL, wr = NULL;
    p->code = -1;
    if (!CreatePipe(&rd, &wr, &sa, 0)) {
        p->done = 1;
        return 0;
    }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    ZeroMemory(&pi, sizeof pi);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    p->job = CreateJobObjectW(NULL, NULL);
    {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
        ZeroMemory(&li, sizeof li);
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(p->job, JobObjectExtendedLimitInformation, &li, sizeof li);
    }
    if (CreateProcessW(NULL, p->cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL,
                       p->cwd[0] ? p->cwd : NULL, &si, &pi)) {
        AssignProcessToJobObject(p->job, pi.hProcess);
        p->proc = pi.hProcess;
        ResumeThread(pi.hThread);
        CloseHandle(pi.hThread);
        CloseHandle(wr);
        wr = NULL;
        char b[4096];
        DWORD n;
        /* 프로그램이 끝나면 끝 — 그 프로그램이 띄운 것 (git 로그인 때의 브라우저 등) 이 출력 관을 물려받아 열어
         * 두어도 기다리지 않음 */
        for (;;) {
            int dead = WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0;
            DWORD av = 0;
            if (!PeekNamedPipe(rd, NULL, 0, NULL, &av, NULL)) {
                WaitForSingleObject(pi.hProcess, INFINITE);
                break;
            }
            if (!av) {
                if (dead) break;
                WaitForSingleObject(pi.hProcess, 20);
                continue;
            }
            if (!ReadFile(rd, b, av < sizeof b ? av : sizeof b, &n, NULL) || !n) {
                WaitForSingleObject(pi.hProcess, INFINITE);
                break;
            }
            if (p->n + n > 65536) {
                DWORD keep = 65536 - n;
                memmove(p->out, p->out + p->n - keep, keep);
                p->n = keep;
            }
            memcpy(p->out + p->n, b, n);
            p->n += n;
        }
        DWORD c = 1;
        GetExitCodeProcess(pi.hProcess, &c);
        p->code = (int)c;
        /* 스스로 끝남 — 남은 것 (브라우저) 은 같이 닫지 않음 */
        if (p->code != -2) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
            ZeroMemory(&li, sizeof li);
            SetInformationJobObject(p->job, JobObjectExtendedLimitInformation, &li, sizeof li);
        }
    }
    if (wr) CloseHandle(wr);
    CloseHandle(rd);
    p->out[p->n] = 0;
    p->done = 1;
    return 0;
}

static void CALLBACK spPoll(HWND h, UINT m, UINT_PTR id, DWORD t) {
    (void)h;
    (void)m;
    (void)id;
    (void)t;
    int any = 0;
    for (int i = 0; i < 16; i++) {
        WSp *p = &WSP[i];
        if (!p->used) continue;
        any = 1;
        if (!p->done) continue;
        if (p->proc) CloseHandle(p->proc);
        if (p->job) CloseHandle(p->job);
        JdhSpawnFn fn = p->fn;
        void *ud = p->ud;
        int code = p->code;
        char *o = p->out;
        p->out = NULL;
        p->proc = p->job = NULL;
        p->used = 0;
        if (fn) fn(code, o ? o : "", ud);
        free(o);
    }
    if (!any && WSPTM) {
        KillTimer(NULL, WSPTM);
        WSPTM = 0;
    }
}

static int uSpawnW(const char *const *argv, const char *cwd, JdhSpawnFn fn, void *ud) {
    if (!argv || !argv[0]) return 0;
    int k = -1;
    for (int i = 0; i < 16; i++)
        if (!WSP[i].used) {
            k = i;
            break;
        }
    if (k < 0) return 0;
    WSp *p = &WSP[k];
    ZeroMemory(p, sizeof *p);
    p->out = malloc(65536 + 1);
    if (!p->out) return 0;
    size_t L = 0;
    for (int a = 0; argv[a]; a++) {
        wchar_t *w = u8w(argv[a]);
        int q = !*w || wcspbrk(w, L" \t\"");
        L += (size_t)_snwprintf(p->cmd + L, 4095 - L, L"%ls%ls%ls%ls", a ? L" " : L"", q ? L"\"" : L"", w,
                                q ? L"\"" : L"");
        free(w);
        if (L >= 4000) break;
    }
    if (cwd && *cwd) {
        wchar_t *w = u8w(cwd);
        wcsncpy(p->cwd, w, MAX_PATH - 1);
        free(w);
    }
    AllowSetForegroundWindow(ASFW_ANY); /* 띄운 프로그램의 창 (git 로그인 등) 이 Dev. 뒤에 숨지 않게 */
    p->fn = fn;
    p->ud = ud;
    p->used = 1;
    HANDLE t = CreateThread(NULL, 0, spThread, p, 0, NULL);
    if (!t) {
        free(p->out);
        p->used = 0;
        return 0;
    }
    CloseHandle(t);
    if (!WSPTM) WSPTM = SetTimer(NULL, 0, 50, spPoll);
    return k + 1;
}

static void uSpawnKillW(int id) {
    if (id >= 1 && id <= 16 && WSP[id - 1].used && WSP[id - 1].job) TerminateJobObject(WSP[id - 1].job, (UINT)-2);
}

static const char *uJdhPathW(void) {
    static char u[MAX_PATH * 3];
    wchar_t p[MAX_PATH];
    _snwprintf(p, MAX_PATH, L"%ls\\jdh.exe", BINDIR);
    p[MAX_PATH - 1] = 0;
    if (!fileExists(p)) return "";
    WideCharToMultiByte(CP_UTF8, 0, p, -1, u, (int)sizeof u, NULL, NULL);
    return u;
}

/* uTreeMark · uStatusSlot · uOpenProject */
static void uTreeMarkW(const char *rel, JdhColor c, const char *badge) {
    if (!rel) {
        for (int i = 0; i < NTMK; i++) free(TMK[i].path);
        NTMK = 0;
        if (hTree) InvalidateRect(hTree, NULL, FALSE);
        return;
    }
    wchar_t *wr = u8w(rel);
    for (wchar_t *q = wr; *q; q++)
        if (*q == L'/') *q = L'\\';
    wchar_t full[MAX_PATH * 2];
    if (wr[0] && wr[1] == L':') _snwprintf(full, MAX_PATH * 2, L"%ls", wr);
    else _snwprintf(full, MAX_PATH * 2, L"%ls\\%ls", PROJ, wr);
    full[MAX_PATH * 2 - 1] = 0;
    free(wr);
    size_t L = wcslen(full);
    while (L > 3 && full[L - 1] == L'\\') full[--L] = 0;
    int k = -1;
    for (int i = 0; i < NTMK; i++)
        if (!_wcsicmp(TMK[i].path, full)) k = i;
    if (c == JDH_NOCOLOR) {
        if (k >= 0) {
            free(TMK[k].path);
            TMK[k] = TMK[--NTMK];
        }
    } else {
        if (k < 0) {
            TMK = realloc(TMK, sizeof(TMark) * (NTMK + 1));
            k = NTMK++;
            TMK[k].path = _wcsdup(full);
        }
        TMK[k].col = (COLORREF)c;
        wchar_t *wb = u8w(badge ? badge : "");
        wcsncpy(TMK[k].badge, wb, 7);
        TMK[k].badge[7] = 0;
        free(wb);
    }
    if (hTree) InvalidateRect(hTree, NULL, FALSE);
}

static void uStatusSlotW(const char *t) {
    wchar_t *w = u8w(t ? t : "");
    wcsncpy(PLSLOT, w, 159);
    PLSLOT[159] = 0;
    free(w);
    if (hPath) InvalidateRect(hPath, NULL, FALSE);
}

static int uOpenProjectW(const char *dir) {
    if (!dir || !*dir) return 0;
    wchar_t *w = u8w(dir);
    for (wchar_t *q = w; *q; q++)
        if (*q == L'/') *q = L'\\';
    DWORD a = GetFileAttributesW(w);
    int ok = a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) && openProject(w);
    free(w);
    return ok;
}

static const char *uConfigDirW(void) {
    static char u[MAX_PATH * 3];
    wchar_t a[MAX_PATH], p[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH);
    if (!n || n >= MAX_PATH - 8) return "";
    _snwprintf(p, MAX_PATH, L"%ls\\JDH", a);
    p[MAX_PATH - 1] = 0;
    CreateDirectoryW(p, NULL);
    WideCharToMultiByte(CP_UTF8, 0, p, -1, u, (int)sizeof u, NULL, NULL);
    return u;
}

/* JDH_PLMEM=파일: 플러그인마다 불러오기 · init 앞뒤 메모리 (CI 측정용) */
static void plMem(const wchar_t *name, const char *step) {
    static wchar_t f[MAX_PATH];
    static int got;
    if (!got) {
        got = 1;
        if (!GetEnvironmentVariableW(L"JDH_PLMEM", f, MAX_PATH)) f[0] = 0;
    }
    if (!f[0]) return;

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
    FILE *o = _wfopen(f, L"ab");
    if (!o) return;
    char nm[128];
    WideCharToMultiByte(CP_UTF8, 0, name, -1, nm, sizeof nm, NULL, NULL);
    nm[sizeof nm - 1] = 0;
    fprintf(o, "[plmem] %-10s %-6s private=%lu KB ws=%lu KB\n", nm, step, (unsigned long)(pm.PrivateUsage / 1024),
            (unsigned long)(pm.WorkingSetSize / 1024));
    fclose(o);
}

static void plLoadAll(void) {
    plApplyNew();
    plRemovePending();
    plBundled();
    plScan();
    plCrashPaths();
    plCrashApply();
    int any = 0;
    for (int i = 0; i < NPLG; i++) any |= PLG[i].on;
    if (!any) return;
    if (NOPLUG || GetKeyState(VK_SHIFT) < 0) {
        logLine(L"%ls", T(SAFE ? S_SAFE_HINT : S_PL_SAFE));
        if (SAFE) status(L"%ls", T(S_SAFE_HINT));
        return;
    }
    HOST.api = JDH_PLUGIN_API;
    HOST.version = JDH_VER_W;
    HOST.main = hMain;
    HOST.edit = hEdit;
    HOST.logView = hLog;
    HOST.tree = hTree;
    HOST.log = phLog;
    HOST.status = phStatus;
    HOST.command = phCommand;
    HOST.text = phText;
    HOST.setText = phSetText;
    HOST.selection = phSel;
    HOST.select = phSelect;
    HOST.replace = phReplace;
    HOST.file = phFile;
    HOST.project = phProject;
    HOST.open = phOpen;
    HOST.complete = phComplete;
    HOST.doc = phDoc;
    HOST.panel = phPanel;
    HOST.on = phOn;
    HOST.free = phFree;
    HOST.color = phColor;
    /* API 2 */
    HOST.theme = phTheme;
    HOST.view = phView;
    HOST.viewOn = phViewOn;
    HOST.hide = phHide;
    HOST.button = phButton;
    HOST.menuHide = phMenuHide;
    HOST.key = phKey;
    HOST.paint = phPaint;
    HOST.relayout = phRelayout;
    HOST.tabView = phTabView;
    HOST.tabOpen = phTabOpen;
    /* 실행 · 위계 */
    HOST.runEnv = phRunEnv;
    HOST.run = phRun;
    HOST.stop = phStop;
    HOST.running = phRunning;
    HOST.plugin = phPlugin;
    HOST.side = phSide;
    HOST.sideOn = phSideOn;
    HOST.sideShown = phSideShown; /* 오른쪽 사이드바 */
    HOST.option = phOption;
    HOST.optGet = phOptGet;
    HOST.sideMax = phSideMax;
    HOST.lang = phLang;
    HOST.tr = phTr;
    HOST.setting = phSetting;
    /* OS 공통 */
    HOST.uLog = uLogW;
    HOST.uStatus = uStatusW;
    HOST.uCommand = uCommandW;
    HOST.uButton = uButtonW;
    HOST.uText = uTextW;
    HOST.uSetText = uSetTextW;
    HOST.uSelection = uSelW;
    HOST.uSelect = uSelectW;
    HOST.uReplace = uReplaceW;
    HOST.uFile = uFileW;
    HOST.uProject = uProjectW;
    HOST.uOpen = uOpenW;
    HOST.uComplete = uCompleteW;
    HOST.uDoc = uDocW;
    HOST.uOn = uOnW;
    HOST.uLang = uLangW;
    HOST.uTr = uTrW;
    HOST.uOption = uOptionW;
    HOST.uOptGet = uOptGetW;
    HOST.uSetting = uSettingW;
    HOST.uRunEnv = uRunEnvW;
    HOST.uTheme = uThemeW;
    HOST.uPlugin = uPluginW;
    HOST.uSym = uSymW;
    HOST.cvPanel = cvPanelW;
    HOST.cvSide = cvSideW;
    HOST.cvTab = cvTabW;
    HOST.cvShow = cvShowW;
    HOST.cvRedraw = cvRedrawW;
    HOST.cvFill = cvFillW;
    HOST.cvFrame = cvFrameW;
    HOST.cvLine = cvLineW;
    HOST.cvText = cvTextDraw;
    HOST.cvTextW = cvTextW_;
    HOST.cvLineH = cvLineHW;
    HOST.cvPoly = cvPolyW;
    HOST.cvRound = cvRoundW;
    HOST.cvEllipse = cvEllipseW;
    HOST.cvAlpha = cvAlphaW;
    HOST.cvLineT = cvLineTW;
    HOST.cvClip = cvClipW;
    HOST.cvImage = cvImageW;
    HOST.cvScale = cvScaleW;
    HOST.uSpawn = uSpawnW;
    HOST.uSpawnKill = uSpawnKillW;
    HOST.uJdhPath = uJdhPathW;
    HOST.uTreeMark = uTreeMarkW;
    HOST.uStatusSlot = uStatusSlotW;
    HOST.uOpenProject = uOpenProjectW;
    HOST.uConfigDir = uConfigDirW;
    HOST.cvNative = cvNativeW;
    HOST.cvMax = cvMaxW;
    HOST.cvShown = cvShownW;
    HOST.cvFont = cvFontW;
    HOST.uTimer = uTimerW;
    HOST.uTimerStop = uTimerStopW;
    HOST.uMenu = uMenuW;
    HOST.uAsk = uAskW;
    HOST.uClipGet = uClipGetW;
    HOST.uClipSet = uClipSetW;
    HOST.uPickFile = uPickFileW;
    /* 표시 설정 · 사이드바 전체화면 */
    HOST.below = phBelow;
    HOST.belowOn = phBelowOn; /* 폴더 아래 창 */ /* 언어 파일 */
    plPrevFilter = SetUnhandledExceptionFilter(plCrashFilter); /* 플러그인이 멈추게 하면 다음에 열 때 끔 */
    for (int i = 0; i < NPLG; i++) {
        Plug *p = &PLG[i];
        if (!p->on) continue;
        if (p->verBad) {
            logLine(T(S_PL_SKIPVER), p->name, JDH_VER_W, p->range);
            continue;
        } /* 지원 Dev. 판 밖 */
        /* 위계: 부모가 먼저 (plOrder 차례) 불러와져야 */
        if (p->parent[0]) {
            int q = plFind(p->parent);
            if (q < 0 || !PLG[q].mod) {
                logLine(T(S_PL_NOPARENT), p->name, p->parent);
                continue;
            }
        }
        plMem(p->name, "before");
        plMarkName(PLLOAD_P, p->name, 0); /* 불러오는 중 — 여기서 멈추면 다음에 열 때 끔 */
        p->mod = LoadLibraryExW(p->path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH); /* 플러그인 폴더의 다른 DLL 도 찾음 */
        if (!p->mod) {
            DeleteFileW(PLLOAD_P);
            logLine(T(S_PL_FAIL), p->name, L"LoadLibrary");
            continue;
        }
        int (*init)(const JdhHost *) = (int (*)(const JdhHost *))(void *)GetProcAddress(p->mod, "jdh_plugin_init");
        if (!init) {
            DeleteFileW(PLLOAD_P);
            logLine(T(S_PL_FAIL), p->name, L"jdh_plugin_init");
            FreeLibrary(p->mod);
            p->mod = NULL;
            continue;
        }
        plMem(p->name, "loaded");
        int okInit = init(&HOST);
        DeleteFileW(PLLOAD_P);
        plMem(p->name, "init");
        if (!okInit) {
            logLine(T(S_PL_FAIL), p->name, L"init = 0");
            FreeLibrary(p->mod);
            p->mod = NULL;
            continue;
        }
        p->stop = (void (*)(void))(void *)GetProcAddress(p->mod, "jdh_plugin_stop");
        NPLOAD++;
        logLine(T(S_PL_LOADED), p->name);
    }
    if (PLDOCS) {
        findDocs();
        treeReload();
    }
    if (themeNow() >= 3) applyTheme(); /* 고른 플러그인 테마 (안전 모드 · 꺼짐이면 원래 테마 그대로) */
}

static void plStopAll(void) {
    plFire(JDH_EV_CLOSE, L"");
    for (int i = 0; i < NPLG; i++)
        if (PLG[i].mod && PLG[i].stop) PLG[i].stop();
}

/* 복구 설치: 플러그인을 모두 지우고 jdh update --repair 로 프로그램을 다시 깔고 Dev. 를 다시 엶 */
static int rpCmd(HWND d, int id, int code) {
    (void)d;
    (void)code;
    if (id == ID_D_FIRST + 40) {
        ShellExecuteW(NULL, L"open", L"https://github.com/yeongdukdaegae/jbh/issues", NULL, NULL, SW_SHOWNORMAL);
        return 0;
    }
    return id == IDOK || id == IDCANCEL;
}

static void plDelTree(const wchar_t *dir) {
    wchar_t pat[MAX_PATH];
    _snwprintf(pat, MAX_PATH, L"%ls\\*", dir);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pat, &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        wchar_t p[MAX_PATH];
        _snwprintf(p, MAX_PATH, L"%ls\\%ls", dir, f.cFileName);
        p[MAX_PATH - 1] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            plDelTree(p);
            RemoveDirectoryW(p);
        } else {
            SetFileAttributesW(p, FILE_ATTRIBUTE_NORMAL);
            DeleteFileW(p);
        }
    } while (FindNextFileW(h, &f));
    FindClose(h);
}
