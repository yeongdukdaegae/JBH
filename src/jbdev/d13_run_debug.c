/* d13_run_debug.c — 실행 · 디버거
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 실행 (run.bat · jdh) — 출력은 로그 칸으로 ================= */
static DWORD WINAPI readerThread(LPVOID arg) {
    HANDLE rd = (HANDLE)arg;
    char buf[4096];
    char carry[8];
    int nc = 0;
    DWORD got;
    while (ReadFile(rd, buf, sizeof buf - 8, &got, NULL) && got) {
        /* UTF-8 이 조각 사이에서 끊기면 남은 바이트를 다음에 붙임 */
        char *all = malloc(got + nc + 1);
        memcpy(all, carry, nc);
        memcpy(all + nc, buf, got);
        int n = got + nc;
        nc = 0;
        int cut = n;
        for (int k = 1; k <= 3 && k <= n; k++) {
            unsigned char c = (unsigned char)all[n - k];
            if ((c & 0xC0) == 0x80) continue;
            if (c >= 0xC0) {
                int need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
                if (need > k) cut = n - k;
            }
            break;
        }
        nc = n - cut;
        memcpy(carry, all + cut, nc);
        int m = MultiByteToWideChar(CP_UTF8, 0, all, cut, NULL, 0);
        wchar_t *w = malloc((m * 2 + 1) * sizeof(wchar_t)), *t = malloc((m + 1) * sizeof(wchar_t));
        MultiByteToWideChar(CP_UTF8, 0, all, cut, t, m);
        free(all);
        int o = 0;
        for (int i = 0; i < m; i++) {
            if (t[i] == L'\r') continue;
            if (t[i] == L'\n') w[o++] = L'\r';
            w[o++] = t[i];
        }
        w[o] = 0;
        free(t);
        PostMessageW(hMain, WM_APP_OUT, 0, (LPARAM)w);
    }
    CloseHandle(rd);
    DWORD code = 1;
    if (childProc) {
        WaitForSingleObject(childProc, INFINITE);
        GetExitCodeProcess(childProc, &code);
    }
    PostMessageW(hMain, WM_APP_END, code, 0);
    return 0;
}

/* 프로젝트 폴더에서 명령을 띄움 (창 없이 · 출력은 파이프) — 자식까지 같이 끄려고 작업 개체 (Job) 에 넣음 */
static HANDLE hChildIn; /* 디버그 실행일 때 자식의 표준 입력 (명령을 씀) */
static int DBGON; /* 디버그 실행 중 */
static int startChildEx(const wchar_t *cmdline, const wchar_t *label, int withIn);

static int startChild(const wchar_t *cmdline, const wchar_t *label) { return startChildEx(cmdline, label, 0); }

/* 실행 때 PATH 앞에 bin 을 붙이는 버퍼 (32768 · 30000 글자) — 처음 실행할 때 잡음 (늘 들고 있던 375 KB) */
static int epBufs(wchar_t **e, wchar_t **o) {
    static wchar_t *E, *O;
    if (!E) E = malloc(32768 * sizeof *E);
    if (!O) O = malloc(30000 * sizeof *O);
    *e = E;
    *o = O;
    return E && O;
}

static int startChildEx(const wchar_t *cmdline, const wchar_t *label, int withIn) {
    if (childProc) {
        status(L"%ls", T(S_BUSY));
        return 0;
    }
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE rd, wr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return 0;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = INVALID_HANDLE_VALUE, inR = NULL;
    if (withIn) {
        HANDLE inW;
        if (!CreatePipe(&inR, &inW, &sa, 0)) {
            CloseHandle(rd);
            CloseHandle(wr);
            return 0;
        }
        SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
        hChildIn = inW;
        nul = inR;
    } else nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = nul;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof pi);
    /* 자식이 jdh 를 찾도록 PATH 앞에 bin 폴더 · 언어 */
    wchar_t *envPath, *old;
    if (!epBufs(&envPath, &old)) return 0;
    DWORD on = GetEnvironmentVariableW(L"PATH", old, 30000);
    if (on >= 30000) on = 0;
    old[on] = 0;
    _snwprintf(envPath, 32768, L"%ls;%ls", BINDIR, old);
    envPath[32767] = 0;
    SetEnvironmentVariableW(L"PATH", envPath);
    SetEnvironmentVariableW(L"JDH_NOPAUSE",
                            L"1"); /* run.bat 이 끝에 키를 기다리지 않게 (두 번 눌러 연 창에서만 기다림) */
    wchar_t *cl = _wcsdup(cmdline);
    envGuard();
    BOOL ok = CreateProcessW(NULL, cl, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, PROJ, &si, &pi);
    free(cl);
    SetEnvironmentVariableW(L"PATH", old);
    SetEnvironmentVariableW(L"JDH_NOPAUSE", NULL);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) {
        CloseHandle(rd);
        if (hChildIn) {
            CloseHandle(hChildIn);
            hChildIn = NULL;
        }
        logLine(T(S_FAILRUN), cmdline);
        return 0;
    }
    childJob = CreateJobObjectW(NULL, NULL);
    if (childJob) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
        ZeroMemory(&li, sizeof li);
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(childJob, JobObjectExtendedLimitInformation, &li, sizeof li);
        AssignProcessToJobObject(childJob, pi.hProcess);
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    childProc = pi.hProcess;
    childStart = GetTickCount();
    errClear();
    logLine(T(S_RUNNING), label);
    enableButtons();
    HANDLE th = CreateThread(NULL, 0, readerThread, rd, 0, NULL);
    if (th) CloseHandle(th);
    return 1;
}

/* 따로 창 (설정 「실행 콘솔을 따로 창으로」): 새 콘솔 창으로 띄움 · 출력은 그 창에 (로그 칸에는 시작 · 끝만) · 끝나면
 * 그 창이 키를 기다림 (JDH_NOPAUSE 없음) · ■ 는 Job 으로 끔 */
static DWORD WINAPI waitThread(LPVOID arg) {
    HANDLE p = (HANDLE)arg;
    WaitForSingleObject(p, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(p, &code);
    PostMessageW(hMain, WM_APP_END, code, 0);
    return 0;
}

static int startConsole(const wchar_t *cmdline, const wchar_t *label) {
    if (childProc) {
        status(L"%ls", T(S_BUSY));
        return 0;
    }
    wchar_t *envPath, *old;
    if (!epBufs(&envPath, &old)) return 0;
    DWORD on = GetEnvironmentVariableW(L"PATH", old, 30000);
    if (on >= 30000) on = 0;
    old[on] = 0;
    _snwprintf(envPath, 32768, L"%ls;%ls", BINDIR, old);
    envPath[32767] = 0;
    SetEnvironmentVariableW(L"PATH", envPath);
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof pi);
    wchar_t *cl = _wcsdup(cmdline);
    envGuard();
    BOOL ok = CreateProcessW(NULL, cl, NULL, NULL, FALSE, CREATE_NEW_CONSOLE | CREATE_SUSPENDED, NULL, PROJ, &si, &pi);
    free(cl);
    SetEnvironmentVariableW(L"PATH", old);
    if (!ok) {
        logLine(T(S_FAILRUN), cmdline);
        return 0;
    }
    childJob = CreateJobObjectW(NULL, NULL);
    if (childJob) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
        ZeroMemory(&li, sizeof li);
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(childJob, JobObjectExtendedLimitInformation, &li, sizeof li);
        AssignProcessToJobObject(childJob, pi.hProcess);
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    childProc = pi.hProcess;
    childStart = GetTickCount();
    errClear();
    logLine(T(S_CONSOLE), label);
    enableButtons();
    HANDLE th = CreateThread(NULL, 0, waitThread, pi.hProcess, 0, NULL);
    if (th) CloseHandle(th);
    return 1;
}

/* ================= 디버거 (실행기 --debug · 웹 판의 디버거와 같은 규칙) =================
 *   줄 번호 칸을 누르면 중단점 (.jb · .jbl · 빨간 점) · 🐞 = jdh run --debug (표준 입력으로 "bp 파일 줄" … "go") ·
 *     멈추면 실행기가 "@@JBDBG pause 파일\t줄" · "var 이름\t형식\t값" · "wait"
 *   → 그 파일 · 줄로 가서 노란 띠 · 변수는 로그 칸 · 실행 창 머리에 ▶ 계속 (F8) · ⤼ 다음 줄 (F10) · ↘ 들어가기 (F11)
 *     · ↗ 나가기 (Shift+F11) · ■ 정지 */
typedef struct {
    wchar_t path[MAX_PATH];
    int line;
} BpN;

static BpN BPN[256];
static int NBPN;
static int DBGPAUSE, DBGLINE;
static wchar_t DBGPATH[MAX_PATH];

static void relOf(const wchar_t *full, char *out, int n) { /* 프로젝트 기준 경로 (/ 로 · UTF-8) */
    size_t L = wcslen(PROJ);
    const wchar_t *r = !_wcsnicmp(full, PROJ, L) && full[L] == L'\\' ? full + L + 1 : full;
    WideCharToMultiByte(CP_UTF8, 0, r, -1, out, n, NULL, NULL);
    for (char *q = out; *q; q++)
        if (*q == '\\') *q = '/';
}

static void dbgSend(const char *line) {
    if (!hChildIn) return;
    DWORD w;
    WriteFile(hChildIn, line, (DWORD)strlen(line), &w, NULL);
    WriteFile(hChildIn, "\n", 1, &w, NULL);
}

static void dbgSendBp(const wchar_t *path, int line, int on) {
    char r[MAX_PATH * 3], b[MAX_PATH * 3 + 32];
    relOf(path, r, sizeof r);
    snprintf(b, sizeof b, "%s %s %d", on ? "bp" : "unbp", r, line);
    dbgSend(b);
}

static int bpAt(const wchar_t *path, int line) {
    for (int i = 0; i < NBPN; i++)
        if (BPN[i].line == line && !_wcsicmp(BPN[i].path, path)) return i;
    return -1;
}

static void bpToggle(const wchar_t *path, int line) {
    int k = bpAt(path, line);
    if (k >= 0) {
        BPN[k] = BPN[--NBPN];
        if (DBGON) dbgSendBp(path, line, 0);
    } else if (NBPN < 256) {
        wcsncpy(BPN[NBPN].path, path, MAX_PATH - 1);
        BPN[NBPN].line = line;
        NBPN++;
        if (DBGON) dbgSendBp(path, line, 1);
    }
    if (hGut) InvalidateRect(hGut, NULL, FALSE);
}

static void dbgButtons(void) {
    for (int b = B_DCONT; b <= B_DOUT; b++) {
        ShowWindow(hBtn[b], DBGON && LOGV && SIDEMAX != 2 ? SW_SHOW : SW_HIDE);
        EnableWindow(hBtn[b], DBGPAUSE);
    }
}

static void dbgGo(const char *cmd) {
    if (!DBGON || !DBGPAUSE) return;
    DBGPAUSE = 0;
    DBGLINE = 0;
    dbgButtons();
    if (hGut) InvalidateRect(hGut, NULL, FALSE);
    dbgSend(cmd);
}

static void cmdDebug(void) {
    if (!prep()) return;
    wchar_t jdh[MAX_PATH], cmd[MAX_PATH * 3];
    if (!jdhPath(jdh)) return;
    _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" run \"%ls\" --debug", jdh, PROJ);
    cmd[MAX_PATH * 3 - 1] = 0;
    DBGPAUSE = 0;
    DBGLINE = 0;
    plFire(JDH_EV_RUN, PROJ);
    runEnvApply(1);
    int ok = startChildEx(cmd, L"jdh run --debug", 1);
    runEnvApply(0);
    if (!ok) return;
    DBGON = 1;
    dbgButtons();
    for (int i = 0; i < NBPN; i++) dbgSendBp(BPN[i].path, BPN[i].line, 1);
    dbgSend("go");
}

static void gotoLine(int ln);

/* 실행기가 보낸 한 줄 (@@JBDBG …) */
static void dbgLine(const wchar_t *l) {
    if (!wcsncmp(l, L"pause ", 6)) {
        wchar_t f[MAX_PATH];
        const wchar_t *tab = wcschr(l + 6, L'\t');
        if (!tab) return;
        size_t n = tab - (l + 6);
        if (n >= MAX_PATH - 1) n = MAX_PATH - 2;
        wcsncpy(f, l + 6, n);
        f[n] = 0;
        for (wchar_t *q = f; *q; q++)
            if (*q == L'/') *q = L'\\';
        _snwprintf(DBGPATH, MAX_PATH, L"%ls\\%ls", PROJ, f);
        DBGPATH[MAX_PATH - 1] = 0;
        DBGLINE = _wtoi(tab + 1);
        logLine(T(S_PAUSED), f, DBGLINE);
        if (openFile(DBGPATH, 0) >= 0) gotoLine(DBGLINE);
        if (hGut) InvalidateRect(hGut, NULL, FALSE);
    } else if (!wcsncmp(l, L"var ", 4)) {
        wchar_t nm[256] = L"", ty[64] = L"";
        const wchar_t *a = l + 4, *t1 = wcschr(a, L'\t'), *t2 = t1 ? wcschr(t1 + 1, L'\t') : NULL;
        if (!t1 || !t2) return;
        size_t n1 = t1 - a;
        if (n1 > 255) n1 = 255;
        wcsncpy(nm, a, n1);
        nm[n1] = 0;
        size_t n2 = t2 - t1 - 1;
        if (n2 > 63) n2 = 63;
        wcsncpy(ty, t1 + 1, n2);
        ty[n2] = 0;
        logLine(L"    %ls (%ls) = %ls", nm, ty, t2 + 1);
    } else if (!wcscmp(l, L"wait")) {
        DBGPAUSE = 1;
        dbgButtons();
        SetForegroundWindow(hMain);
    }
}

/* 디버그 실행의 출력: 줄로 모아 @@JBDBG 줄은 디버거로 · 나머지는 로그 칸으로 (보통 실행은 받은 대로 바로) */
static wchar_t *DBGCARRY;

static void dbgOut(wchar_t *w) {
    size_t cl = DBGCARRY ? wcslen(DBGCARRY) : 0, wl = wcslen(w);
    wchar_t *all = malloc((cl + wl + 1) * sizeof(wchar_t));
    if (cl) memcpy(all, DBGCARRY, cl * sizeof(wchar_t));
    memcpy(all + cl, w, (wl + 1) * sizeof(wchar_t));
    free(DBGCARRY);
    DBGCARRY = NULL;
    wchar_t *p = all;
    for (;;) {
        wchar_t *e = wcschr(p, L'\n');
        if (!e) break;
        wchar_t keep = e[1];
        e[1] = 0;
        if (!wcsncmp(p, L"@@JBDBG ", 8)) {
            wchar_t *z = e;
            while (z > p && (*z == L'\n' || *z == L'\r')) *z-- = 0;
            dbgLine(p + 8);
        } else logAppend(p);
        e[1] = keep;
        p = e + 1;
    }
    if (*p) {
        if (!wcsncmp(p, L"@@JBDBG", wcslen(p) < 7 ? wcslen(p) : 7)) DBGCARRY = _wcsdup(p);
        else logAppend(p);
    }
    free(all);
}

/* 셸 열기: 프로젝트 폴더에서 새 콘솔 창 (cmd) — PATH 앞에 JDH 의 bin (jdh 를 바로 씀) · 창 제목에 프로젝트 이름 ·
 * 끝내는 것은 그 창 (■ 와 상관없음) */
static void cmdShell(void) {
    if (!PROJ[0]) {
        status(L"%ls", T(S_NOPROJ));
        return;
    }
    wchar_t cmdexe[MAX_PATH], cmd[MAX_PATH * 2];
    GetSystemDirectoryW(cmdexe, MAX_PATH);
    wcscat(cmdexe, L"\\cmd.exe");
    _snwprintf(cmd, MAX_PATH * 2, L"\"%ls\" /k \"title JawBreaker Shell - %ls & chcp 65001 >nul\"", cmdexe,
               baseName(PROJ));
    cmd[MAX_PATH * 2 - 1] = 0;
    wchar_t *envPath, *old;
    if (!epBufs(&envPath, &old)) return;
    DWORD on = GetEnvironmentVariableW(L"PATH", old, 30000);
    if (on >= 30000) on = 0;
    old[on] = 0;
    _snwprintf(envPath, 32768, L"%ls;%ls", BINDIR, old);
    envPath[32767] = 0;
    SetEnvironmentVariableW(L"PATH", envPath);
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof pi);
    envGuard();
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, PROJ, &si, &pi);
    SetEnvironmentVariableW(L"PATH", old);
    if (!ok) {
        logLine(T(S_FAILRUN), L"cmd.exe");
        return;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

static int anyDirtyDoc(void) {
    if (CURD >= 0) docStash();
    for (int i = 0; i < NDOCS; i++)
        if (DOCS[i].dirty) return 1;
    return 0;
}

static int jdhPath(wchar_t *out) {
    _snwprintf(out, MAX_PATH, L"%ls\\jdh.exe", BINDIR);
    out[MAX_PATH - 1] = 0;
    if (!fileExists(out)) {
        logLine(L"%ls", T(S_NOJDH));
        return 0;
    }
    return 1;
}

static int prep(void) {
    if (!PROJ[0]) {
        status(L"%ls", T(S_NOPROJ));
        return 0;
    }
    acClose();
    return saveAll();
}

static void runJdhCmd(const wchar_t *args, const wchar_t *label) {
    if (!prep()) return;
    wchar_t jdh[MAX_PATH], cmd[MAX_PATH * 3];
    if (!jdhPath(jdh)) return;
    _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" %ls \"%ls\"", jdh, args, PROJ);
    cmd[MAX_PATH * 3 - 1] = 0;
    startChild(cmd, label);
}

static void cmdRun0(void);
/* ▶ 실행 = 컴파일된 코드 (jdh run 이 JDH_COMPILE 을 봄 · 사용자가 JDH_COMPILE 을 정해 두었으면 그대로) */
static int RUNCOMP;

static void cmdRun(void) {
    cmdRun0();
    runEnvApply(0);
    if (RUNCOMP) {
        SetEnvironmentVariableW(L"JDH_COMPILE", NULL);
        RUNCOMP = 0;
    }
}

static void cmdRun0(void) {
    if (CFG.askRun && anyDirtyDoc() && !SELFTEST &&
        MessageBoxW(hMain, T(S_ASKRUN), L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
        return;
    if (!prep()) return;
    int was = childProc != NULL;
    plFire(JDH_EV_RUN, PROJ);
    if (!was) {
        RUNTAB[0] = 0;
        for (int i = 0; i < NRENV; i++)
            if (!wcscmp(RENV[i].n, L"JDH_RUN_EMBED") && CURD >= 0 && DOCS[CURD].kind) wcscpy(RUNTAB, DOCS[CURD].path);
    }
    runEnvApply(1); /* 플러그인의 JDH_RUN_* (Emulator 등) — cmdRun 이 끝에 뺌 */
    {
        wchar_t jc[8];
        if (!GetEnvironmentVariableW(L"JDH_COMPILE", jc, 8)) {
            SetEnvironmentVariableW(L"JDH_COMPILE", L"1");
            RUNCOMP = 1;
        }
    }
    wchar_t bat[MAX_PATH], cmd[MAX_PATH * 3], cmdexe[MAX_PATH];
    /* 서버로 지정된 프로젝트 = server.bat · 그 밖은 run.bat */
    _snwprintf(bat, MAX_PATH, L"%ls\\server.bat", PROJ);
    bat[MAX_PATH - 1] = 0;
    if (!fileExists(bat)) {
        _snwprintf(bat, MAX_PATH, L"%ls\\run.bat", PROJ);
        bat[MAX_PATH - 1] = 0;
    }
    if (!fileExists(bat)) {
        /* run.bat 이 없는 예전 프로젝트: jdh run 뒤에 pause (창이 바로 닫히지 않게) */
        wchar_t emb0[8];
        if (CFG.sepCon && !SELFTEST && !GetEnvironmentVariableW(L"JDH_RUN_EMBED", emb0, 8)) {
            wchar_t jdh[MAX_PATH];
            if (!jdhPath(jdh)) return;
            GetSystemDirectoryW(cmdexe, MAX_PATH);
            wcscat(cmdexe, L"\\cmd.exe");
            _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" /c \"\"%ls\" run \"%ls\" & pause\"", cmdexe, jdh, PROJ);
            cmd[MAX_PATH * 3 - 1] = 0;
            startConsole(cmd, L"jdh run");
            return;
        }
        runJdhCmd(L"run", L"jdh run");
        return;
    }
    GetSystemDirectoryW(cmdexe, MAX_PATH);
    wcscat(cmdexe, L"\\cmd.exe");
    _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" /c \"\"%ls\"\"", cmdexe, bat);
    cmd[MAX_PATH * 3 - 1] = 0;
    /* Emulator 탭에 끼우는 실행은 콘솔 창 없이 (로그 칸) — 따로 창이면 콘솔이 앞으로 나와 탭 화면이 위로 밀리고 ·
     * 끝난 뒤 키를 기다리는 콘솔이 실행마다 쌓였음 */
    {
        wchar_t emb[8];
        int embed = GetEnvironmentVariableW(L"JDH_RUN_EMBED", emb, 8) > 0;
        if (CFG.sepCon && !SELFTEST && !embed) startConsole(cmd, baseName(bat));
        else startChild(cmd, baseName(bat));
    }
}
