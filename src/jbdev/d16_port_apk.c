/* d16_port_apk.c — 포트 열기 창 · APK 변환 창 · 정지 · 콘솔 메뉴
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= ☰ → 포트 열기 (PortBreaker · jdh port) =================
 *   진단 · 목록 · 방화벽 · 공유기 페이지 = jdh port … 를 창 없이 돌려 결과를 칸에 (뒤 스레드 → ID_PB_DONE)
 *   포트 열기 = jdh port open <포트> --hold 를 자식으로 둠 (표준 입력 파이프) — 포트 닫기 · Dev. 를 닫으면 파이프가
 *     닫혀 공유기에서 지움
 *   영구 = --forever (Dev. 를 닫아도 남음 · 포트 닫기로 지움) */
enum {
    ID_PB_PORT = 650,
    ID_PB_PROTO,
    ID_PB_KEEP,
    ID_PB_CHECK,
    ID_PB_OPEN,
    ID_PB_CLOSE,
    ID_PB_LIST,
    ID_PB_FW,
    ID_PB_ROUTER,
    ID_PB_OUT,
    ID_PB_DONE,
    ID_PB_HELD
};

typedef struct {
    HANDLE proc, in;
    int port, udp;
} PbHold;

static PbHold PBH[8];
/* pbOp: 1 = 공유기 페이지 (끝나면 브라우저로) */
static HWND pbDlg, pbOut, pbHeldL, pbKeepB;
static int pbKeep, pbBusy, pbOp;
static wchar_t *pbText; /* 뒤 스레드가 만든 결과 (ID_PB_DONE 에서 칸으로 · 받은 쪽이 free) */
static CRITICAL_SECTION pbCs;
static int pbCsInit;

typedef struct {
    wchar_t cmd[MAX_PATH * 2];
    int hold, slot;
} PbJob;

static void pbPost(char *buf, DWORD n) {
    wchar_t *w = utf8ToEdit(buf ? buf : "", buf ? (int)n : 0);
    EnterCriticalSection(&pbCs);
    free(pbText);
    pbText = w;
    LeaveCriticalSection(&pbCs);
    if (pbDlg) PostMessageW(pbDlg, WM_COMMAND, ID_PB_DONE, 0);
}

static DWORD WINAPI pbThread(LPVOID a) {
    PbJob *j = a;
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE rd, wr, inR = NULL, inW = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 0)) {
        if (j->hold) PBH[j->slot].proc = NULL;
        free(j);
        pbPost(NULL, 0);
        return 0;
    }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    if (j->hold && CreatePipe(&inR, &inW, &sa, 0)) SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = inR ? inR : nul;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof pi);
    envGuard();
    BOOL ok = CreateProcessW(NULL, j->cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, PROJ[0] ? PROJ : NULL, &si, &pi);
    CloseHandle(wr);
    if (inR) CloseHandle(inR);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) {
        static char e[] = "✖ jdh.exe 를 띄우지 못했습니다";
        CloseHandle(rd);
        if (inW) CloseHandle(inW);
        if (j->hold) PBH[j->slot].proc = NULL;
        free(j);
        pbPost(e, (DWORD)strlen(e));
        return 0;
    }
    CloseHandle(pi.hThread);
    if (j->hold) {
        PBH[j->slot].proc = pi.hProcess;
        PBH[j->slot].in = inW;
    }
    size_t cap = 4096, len = 0;
    char *buf = malloc(cap);
    int posted = 0;
    DWORD got;
    while (ReadFile(rd, buf + len, (DWORD)(cap - len - 1), &got, NULL) && got) {
        len += got;
        buf[len] = 0;
        if (cap - len < 1024 && cap < (1u << 20)) {
            cap *= 2;
            buf = realloc(buf, cap);
        }
        if (j->hold && !posted && strstr(buf, "\xec\x97\xb4\xec\x96\xb4 \xeb\x91\x90\xeb\x8a\x94 \xec\xa4\x91")) {
            posted = 1;
            pbPost(buf, (DWORD)len);
        } /* "열어 두는 중" = 열림 */
        if (cap - len < 2) len = 0; /* 너무 길면 버림 (열어 둔 동안) */
    }
    buf[len] = 0;
    CloseHandle(rd);
    if (!j->hold) {
        WaitForSingleObject(pi.hProcess, 5000);
        CloseHandle(pi.hProcess);
        pbPost(buf, (DWORD)len);
    } else { /* 끝남 (포트 닫기 · 실패) — 자리를 비움 */
        EnterCriticalSection(&pbCs);
        if (PBH[j->slot].proc == pi.hProcess) {
            if (PBH[j->slot].in) CloseHandle(PBH[j->slot].in);
            PBH[j->slot].proc = PBH[j->slot].in = NULL;
        }
        LeaveCriticalSection(&pbCs);
        CloseHandle(pi.hProcess);
        pbPost(buf, (DWORD)len);
    }
    free(buf);
    free(j);
    return 0;
}

static int pbPortOf(int *udp) {
    wchar_t b[16];
    GetDlgItemTextW(pbDlg, ID_PB_PORT, b, 16);
    int p = _wtoi(b);
    *udp = (int)SendDlgItemMessageW(pbDlg, ID_PB_PROTO, CB_GETCURSEL, 0, 0) == 1;
    return p >= 1 && p <= 65535 ? p : 0;
}

static void pbHeldShow(void) {
    wchar_t t[256] = L"";
    int n = 0;
    for (int i = 0; i < 8; i++)
        if (PBH[i].proc) {
            size_t L = wcslen(t);
            _snwprintf(t + L, 256 - L, L"%ls%ls %d", n++ ? L" · " : L"", PBH[i].udp ? L"UDP" : L"TCP", PBH[i].port);
            t[255] = 0;
        }
    wchar_t m[400];
    if (n) _snwprintf(m, 400, T(S_PB_HELD), t);
    else wcscpy(m, T(S_PB_NONE));
    m[399] = 0;
    if (pbHeldL) SetWindowTextW(pbHeldL, m);
}

static void pbRun(const wchar_t *args, int hold, int port, int udp) {
    if (pbBusy) return;
    wchar_t jdh[MAX_PATH];
    if (!jdhPath(jdh)) return;
    PbJob *j = calloc(1, sizeof *j);
    _snwprintf(j->cmd, MAX_PATH * 2, L"\"%ls\" port %ls", jdh, args);
    j->cmd[MAX_PATH * 2 - 1] = 0;
    j->hold = hold;
    if (hold) {
        j->slot = -1;
        for (int i = 0; i < 8; i++)
            if (!PBH[i].proc) {
                j->slot = i;
                break;
            }
        if (j->slot < 0) {
            free(j);
            return;
        }
        PBH[j->slot].port = port;
        PBH[j->slot].udp = udp;
        PBH[j->slot].proc = INVALID_HANDLE_VALUE;
    }
    pbBusy = 1;
    SetWindowTextW(pbOut, T(S_PB_BUSY));
    HANDLE th = CreateThread(NULL, 0, pbThread, j, 0, NULL);
    if (th) CloseHandle(th);
    else {
        if (hold) PBH[j->slot].proc = NULL;
        pbBusy = 0;
        free(j);
    }
}

static int pbCmd(HWND d, int id, int code) {
    (void)code;
    int udp = 0, port = pbPortOf(&udp);
    wchar_t a[96];
    const wchar_t *pr = udp ? L" udp" : L"";
    if (id == ID_PB_DONE) {
        EnterCriticalSection(&pbCs);
        wchar_t *w = pbText;
        pbText = NULL;
        LeaveCriticalSection(&pbCs);
        pbBusy = 0;
        if (w) {
            SetWindowTextW(pbOut, w);
            if (pbOp == 1) {
                wchar_t *u = wcsstr(w, L"http://");
                if (u) {
                    wchar_t url[128];
                    int k = 0;
                    while (u[k] && u[k] > L' ' && k < 127) {
                        url[k] = u[k];
                        k++;
                    }
                    url[k] = 0;
                    ShellExecuteW(hMain, L"open", url, NULL, NULL, SW_SHOWNORMAL);
                }
            }
            free(w);
        }
        pbOp = 0;
        pbHeldShow();
        return 0;
    }
    if (id == ID_PB_KEEP) {
        pbKeep = !pbKeep;
        SetWindowLongPtrW(pbKeepB, GWLP_USERDATA, pbKeep ? BS_J_CHKON : BS_J_CHKOFF);
        InvalidateRect(pbKeepB, NULL, FALSE);
        return 0;
    }
    if (id >= ID_PB_CHECK && id <= ID_PB_FW && id != ID_PB_LIST && !port) {
        SetWindowTextW(pbOut, L"✖ 1 ~ 65535");
        return 0;
    }
    if (id == ID_PB_CHECK) {
        _snwprintf(a, 96, L"%d%ls", port, pr);
        pbRun(a, 0, 0, 0);
    } else if (id == ID_PB_LIST) pbRun(L"list", 0, 0, 0);
    else if (id == ID_PB_FW) {
        _snwprintf(a, 96, L"firewall %d%ls", port, pr);
        pbRun(a, 0, 0, 0);
    } else if (id == ID_PB_ROUTER) {
        pbOp = 1;
        pbRun(L"router", 0, 0, 0);
    } else if (id == ID_PB_OPEN) {
        /* 이미 열어 둠 */
        for (int i = 0; i < 8; i++)
            if (PBH[i].proc && PBH[i].port == port && PBH[i].udp == udp) return 0;
        _snwprintf(a, 96, L"open %d%ls %ls", port, pr, pbKeep ? L"--forever" : L"--hold");
        pbRun(a, !pbKeep, port, udp);
    } else if (id == ID_PB_CLOSE) {
        /* 열어 둔 것: 파이프를 닫으면 jdh 가 지우고 끝남 → 스레드가 결과를 보냄 */
        for (int i = 0; i < 8; i++)
            if (PBH[i].proc && PBH[i].proc != INVALID_HANDLE_VALUE && PBH[i].port == port && PBH[i].udp == udp) {
                EnterCriticalSection(&pbCs);
                if (PBH[i].in) {
                    CloseHandle(PBH[i].in);
                    PBH[i].in = NULL;
                }
                LeaveCriticalSection(&pbCs);
                pbBusy = 1;
                SetWindowTextW(pbOut, T(S_PB_BUSY));
                return 0;
            }
        _snwprintf(a, 96, L"close %d%ls", port, pr);
        pbRun(a, 0, 0, 0);
    }
    (void)d;
    return 0;
}

static int pbDefPort(void) { /* 프로젝트의 serverSettings.json 의 "port" (없으면 7000) */
    int port = 7000;
    if (!PROJ[0]) return port;
    wchar_t f[MAX_PATH];
    _snwprintf(f, MAX_PATH, L"%ls\\serverSettings.json", PROJ);
    f[MAX_PATH - 1] = 0;
    DWORD n = 0;
    char *b = readFileA(f, &n);
    if (!b) return port;
    char *q = strstr(b, "\"port\"");
    if (q) {
        q = strchr(q, ':');
        if (q) {
            int p = atoi(q + 1);
            if (p >= 1 && p <= 65535) port = p;
        }
    }
    free(b);
    return port;
}

static HWND buildPort(DlgCtx *c) {
    if (!pbCsInit) {
        InitializeCriticalSection(&pbCs);
        pbCsInit = 1;
    }
    int W = SC(640), M = SC(20), y = SC(18);
    HWND d = dlgNew(T(S_PB_TITLE), W, SC(560), c);
    pbDlg = d;
    dlgLabel(d, M, y + SC(6), SC(56), SC(20), T(S_PB_PORT), 0);
    wchar_t ps[16];
    _snwprintf(ps, 16, L"%d", pbDefPort());
    dlgEdit(d, ID_PB_PORT, M + SC(56), y, SC(96), ps);
    HWND cb = dlgCombo(d, ID_PB_PROTO, M + SC(164), y, SC(88));
    SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"TCP");
    SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"UDP");
    SendMessageW(cb, CB_SETCURSEL, 0, 0);
    pbKeepB = dlgButton(d, ID_PB_KEEP, M + SC(266), y, W - 2 * M - SC(266), SC(30), T(S_PB_KEEP),
                        pbKeep ? BS_J_CHKON : BS_J_CHKOFF);
    y += SC(44);
    {
        static const int ids[6] = {ID_PB_CHECK, ID_PB_OPEN, ID_PB_CLOSE, ID_PB_LIST, ID_PB_FW, ID_PB_ROUTER},
                         tr[6] = {S_PB_CHECK, S_PB_OPEN, S_PB_CLOSE, S_PB_LIST, S_PB_FW, S_PB_ROUTER};
        int bw = (W - 2 * M - SC(6) * 5) / 6;
        for (int i = 0; i < 6; i++)
            dlgButton(d, ids[i], M + i * (bw + SC(6)), y, bw, SC(30), T(tr[i]), i == 1 ? BS_J_PRIMARY : BS_J_PLAIN);
    }
    y += SC(42);
    pbHeldL = dlgLabel(d, M, y, W - 2 * M, SC(20), L"", 3);
    pbHeldShow();
    y += SC(26);
    pbOut = CreateWindowExW(0, L"EDIT", T(S_PB_HINT),
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE |
                                ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
                            M, y, W - 2 * M, SC(330), d, (HMENU)(INT_PTR)ID_PB_OUT, GetModuleHandleW(NULL), NULL);
    SendMessageW(pbOut, WM_SETFONT, (WPARAM)hFontLog, TRUE);
    SendMessageW(pbOut, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(SC(8), SC(8)));
    darkScroll(pbOut);
    y += SC(330) + SC(14);
    dlgLabel(d, M, y + SC(6), W - 2 * M - SC(110), SC(20), L"serverSettings.json: \"upnp\": true", 1);
    dlgButton(d, IDOK, W - M - SC(88), y, SC(88), SC(30), T(S_CLOSE), BS_J_PLAIN);
    y += SC(30) + SC(16);
    dlgFit(d, y);
    return d;
}

static int pbDlgCmd(HWND d, int id, int code) {
    if (id == IDOK) return 1;
    return pbCmd(d, id, code);
}

static void cmdPort(void) {
    DlgCtx c = {0, 0, pbDlgCmd};
    HWND d = buildPort(&c);
    PostMessageW(d, WM_COMMAND, ID_PB_CHECK, 0); /* 열자마자 진단 */
    dlgRun(d, &c, NULL);
    pbDlg = pbOut = pbHeldL = pbKeepB = NULL;
}

static const wchar_t *ramArg(void) {
    static wchar_t a[24];
    if (!CFG.ram) return L"";
    _snwprintf(a, 24, L" --ram %d", CFG.ram);
    a[23] = 0;
    return a;
}

static void cmdHtml(void) {
    wchar_t a[96];
    _snwprintf(a, 96, L"build html --lang %ls%ls", LANGCODE[LANG], ramArg());
    a[95] = 0;
    runJdhCmd(a, L"jdh build html");
}

/* ================= ☰ → APK 로 변환 (웹 판 exportApk 와 같은 칸 · jdh build apk) ================= */
typedef struct {
    wchar_t label[128], pkg[128], vname[32], ori[16], icon[MAX_PATH];
    long vcode;
    int aab;
} ApkCfg;

static ApkCfg AC;

static void apkCfgPath(wchar_t *out) {
    wchar_t n[MAX_PATH];
    _snwprintf(n, MAX_PATH, L"apk-%ls.cfg", baseName(PROJ));
    n[MAX_PATH - 1] = 0;
    if (!appPath(n, out)) out[0] = 0;
}

static void projName(wchar_t *out) { /* project.jbs 의 name (없으면 폴더 이름) */
    wcsncpy(out, baseName(PROJ), 127);
    out[127] = 0;
    wchar_t jbs[MAX_PATH];
    _snwprintf(jbs, MAX_PATH, L"%ls\\project.jbs", PROJ);
    jbs[MAX_PATH - 1] = 0;
    DWORD n;
    char *b = readFileA(jbs, &n);
    if (!b) return;
    for (char *ln = strtok(b, "\r\n"); ln; ln = strtok(NULL, "\r\n")) {
        char *q = ln;
        while (*q == ' ' || *q == '\t') q++;
        if (!strncmp(q, "name", 4) && (q[4] == ' ' || q[4] == '=' || q[4] == '\t')) {
            char *e = strchr(q, '=');
            if (e) {
                e++;
                while (*e == ' ' || *e == '\t') e++;
                char *z = e + strlen(e);
                while (z > e && (z[-1] == ' ' || z[-1] == '\t')) *--z = 0;
                if (*e) MultiByteToWideChar(CP_UTF8, 0, e, -1, out, 128);
            }
        }
    }
    free(b);
}

static void apkPkgOf(const wchar_t *name, wchar_t *out) { /* 웹 판 apkPkgOf 와 같은 규칙 */
    wchar_t s[40];
    int n = 0;
    for (const wchar_t *p = name; *p && n < 30; p++) {
        wchar_t c = *p;
        if (c >= L'A' && c <= L'Z') c += 32;
        if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9')) s[n++] = c;
    }
    s[n] = 0;
    if (n && s[0] >= L'a' && s[0] <= L'z') {
        _snwprintf(out, 128, L"com.jawbreaker.%ls", s);
        return;
    }
    unsigned h = 0;
    for (const wchar_t *p = name; *p; p++) {
        unsigned cp = *p;
        if (cp >= 0xD800 && cp < 0xDC00 && p[1] >= 0xDC00 && p[1] < 0xE000) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (p[1] - 0xDC00);
            p++;
        }
        h = h * 31 + cp;
    }
    wchar_t b36[16];
    int k = 0;
    do {
        int dd = h % 36;
        b36[k++] = (wchar_t)(dd < 10 ? L'0' + dd : L'a' + dd - 10);
        h /= 36;
    } while (h);
    b36[k] = 0;
    for (int i = 0; i < k / 2; i++) {
        wchar_t t = b36[i];
        b36[i] = b36[k - 1 - i];
        b36[k - 1 - i] = t;
    }
    _snwprintf(out, 128, L"com.jawbreaker.game%ls", b36);
}

static void apkCfgLoad(void) {
    wchar_t nm[128];
    projName(nm);
    ZeroMemory(&AC, sizeof AC);
    wcscpy(AC.label, nm);
    apkPkgOf(nm, AC.pkg);
    wcscpy(AC.vname, L"1.0");
    wcscpy(AC.ori, L"auto");
    AC.vcode = 0;
    wchar_t p[MAX_PATH];
    apkCfgPath(p);
    if (!p[0]) return;
    DWORD n;
    char *b = readFileA(p, &n);
    if (!b) return;
    for (char *ln = strtok(b, "\r\n"); ln; ln = strtok(NULL, "\r\n")) {
        char *eq = strchr(ln, '=');
        if (!eq) continue;
        *eq++ = 0;
        wchar_t v[MAX_PATH];
        MultiByteToWideChar(CP_UTF8, 0, eq, -1, v, MAX_PATH);
        if (!strcmp(ln, "label")) wcsncpy(AC.label, v, 127);
        else if (!strcmp(ln, "pkg")) wcsncpy(AC.pkg, v, 127);
        else if (!strcmp(ln, "vname")) wcsncpy(AC.vname, v, 31);
        else if (!strcmp(ln, "ori")) wcsncpy(AC.ori, v, 15);
        else if (!strcmp(ln, "icon")) wcsncpy(AC.icon, v, MAX_PATH - 1);
        else if (!strcmp(ln, "vcode")) AC.vcode = atol(eq);
        else if (!strcmp(ln, "aab")) AC.aab = atol(eq) != 0;
    }
    free(b);
}

static void apkCfgSave(void) {
    wchar_t p[MAX_PATH];
    apkCfgPath(p);
    if (!p[0]) return;
    wchar_t t[2048];
    _snwprintf(t, 2048, L"label=%ls\r\npkg=%ls\r\nvcode=%ld\r\nvname=%ls\r\nori=%ls\r\nicon=%ls\r\naab=%d\r\n",
               AC.label, AC.pkg, AC.vcode, AC.vname, AC.ori, AC.icon, AC.aab);
    t[2047] = 0;
    DWORD n;
    char *b = wideToUtf8(t, &n);
    writeFileA(p, b, n);
    free(b);
}

static int pkgOk(const wchar_t *p) {
    int parts = 0;
    for (;;) {
        if (!((*p >= L'a' && *p <= L'z') || (*p >= L'A' && *p <= L'Z'))) return 0;
        while ((*p >= L'a' && *p <= L'z') || (*p >= L'A' && *p <= L'Z') || (*p >= L'0' && *p <= L'9') || *p == L'_')
            p++;
        parts++;
        if (!*p) break;
        if (*p != L'.') return 0;
        p++;
    }
    return parts >= 2;
}

static void keyPath(wchar_t *out) {
    DWORD n = GetEnvironmentVariableW(L"JDH_APK_KEY", out, MAX_PATH);
    if (n && n < MAX_PATH) return;
    if (!appPath(L"apk-key.json", out)) out[0] = 0;
}

static void keyInfo(wchar_t *out, int n) { /* 서명 키가 있는지 · 만든 날 */
    wchar_t p[MAX_PATH];
    keyPath(p);
    DWORD len;
    char *b = p[0] ? readFileA(p, &len) : NULL;
    if (!b) {
        wcsncpy(out, T(S_KEY_NONE), n - 1);
        out[n - 1] = 0;
        return;
    }
    wchar_t day[32] = L"-";
    char *m = strstr(b, "\"made\"");
    if (m && (m = strchr(m, ':'))) {
        double ms = atof(m + 1);
        if (ms > 0) {
            ULONGLONG ft = (ULONGLONG)(ms * 10000.0) + 116444736000000000ULL;
            FILETIME f = {(DWORD)ft, (DWORD)(ft >> 32)}, lf;
            SYSTEMTIME st;
            FileTimeToLocalFileTime(&f, &lf);
            FileTimeToSystemTime(&lf, &st);
            _snwprintf(day, 32, L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
        }
    }
    free(b);
    _snwprintf(out, n, T(S_KEY_HAVE), day);
    out[n - 1] = 0;
}

static wchar_t ICONS[64][MAX_PATH];
static int NICON;

static void findPngs(const wchar_t *dir, const wchar_t *rel, int depth) {
    if (depth > 6 || NICON >= 64) return;
    wchar_t pat[MAX_PATH];
    _snwprintf(pat, MAX_PATH, L"%ls\\*", dir);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.') continue;
        wchar_t full[MAX_PATH], r2[MAX_PATH];
        _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
        _snwprintf(r2, MAX_PATH, L"%ls%ls%ls", rel, rel[0] ? L"/" : L"", fd.cFileName);
        full[MAX_PATH - 1] = r2[MAX_PATH - 1] = 0;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!(depth == 0 && (!_wcsicmp(fd.cFileName, L"build") || !_wcsicmp(fd.cFileName, L"ext"))))
                findPngs(full, r2, depth + 1);
        } else {
            size_t L = wcslen(fd.cFileName);
            if (L > 4 && !_wcsicmp(fd.cFileName + L - 4, L".png") && NICON < 64) wcscpy(ICONS[NICON++], r2);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static HWND aLabel, aPkg, aCode, aVer, aOri, aIcon, aKind, aKey, aErr;

static void apkStart(void) { /* AC 대로 jdh build apk */
    wchar_t lab[128];
    wcscpy(lab, AC.label);
    for (wchar_t *q = lab; *q; q++)
        if (*q == L'"') *q = L'\'';
    wchar_t a[1600];
    _snwprintf(
        a, 1600,
        L"build %ls --label \"%ls\" --pkg %ls --version-code %ld --version-name \"%ls\" --orientation %ls%ls%ls%ls --lang %ls%ls",
        AC.aab ? L"aab" : L"apk", lab, AC.pkg, AC.vcode, AC.vname, AC.ori, AC.icon[0] ? L" --icon \"" : L"", AC.icon,
        AC.icon[0] ? L"\"" : L"", LANGCODE[LANG], ramArg());
    a[1599] = 0;
    runJdhCmd(a, AC.aab ? L"jdh build aab" : L"jdh build apk");
}

static int apkCmd(HWND d, int id, int code) {
    (void)code;
    if (id == ID_D_FIRST + 10 || id == ID_D_FIRST + 11) { /* 키 내보내기 · 가져오기 */
        wchar_t kp[MAX_PATH];
        keyPath(kp);
        wchar_t f[MAX_PATH] = L"jawbreaker-apk-key.json";
        OPENFILENAMEW o;
        ZeroMemory(&o, sizeof o);
        o.lStructSize = sizeof o;
        o.hwndOwner = d;
        o.lpstrFile = f;
        o.nMaxFile = MAX_PATH;
        o.lpstrFilter = L"JSON\0*.json\0\0";
        if (id == ID_D_FIRST + 10) {
            o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
            o.lpstrDefExt = L"json";
            if (GetSaveFileNameW(&o)) {
                if (CopyFileW(kp, f, FALSE)) {
                    wchar_t m[MAX_PATH + 64];
                    _snwprintf(m, MAX_PATH + 64, T(S_KEY_SAVED), f);
                    m[MAX_PATH + 63] = 0;
                    SetWindowLongPtrW(aErr, GWLP_USERDATA, 3);
                    SetWindowTextW(aErr, m);
                } else {
                    SetWindowLongPtrW(aErr, GWLP_USERDATA, 2);
                    SetWindowTextW(aErr, T(S_KEY_FAIL));
                }
            }
        } else {
            f[0] = 0;
            o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
            if (GetOpenFileNameW(&o)) {
                wchar_t args[MAX_PATH + 32];
                _snwprintf(args, MAX_PATH + 32, L"apk-key import \"%ls\"", f);
                args[MAX_PATH + 31] = 0;
                DWORD rc = 1;
                char out[512];
                int ok = runJdh(BINDIR, args, 0, 20000, out, sizeof out, &rc) && rc == 0;
                SetWindowLongPtrW(aErr, GWLP_USERDATA, ok ? 3 : 2);
                SetWindowTextW(aErr, ok ? T(S_KEY_DONE) : T(S_KEY_FAIL));
                wchar_t ki[160];
                keyInfo(ki, 160);
                SetWindowTextW(aKey, ki);
            }
        }
        InvalidateRect(aErr, NULL, TRUE);
        return 0;
    }
    if (id != IDOK) return 0;
    ApkCfg n = AC;
    wchar_t t[64];
    GetWindowTextW(aLabel, n.label, 128);
    GetWindowTextW(aPkg, n.pkg, 128);
    GetWindowTextW(aVer, n.vname, 32);
    GetWindowTextW(aCode, t, 64);
    wchar_t *e;
    n.vcode = wcstol(t, &e, 10);
    if (*e) n.vcode = -1;
    static const wchar_t *ORI[3] = {L"auto", L"landscape", L"portrait"};
    int oi = (int)SendMessageW(aOri, CB_GETCURSEL, 0, 0);
    wcscpy(n.ori, ORI[oi >= 0 && oi < 3 ? oi : 0]);
    n.aab = SendMessageW(aKind, CB_GETCURSEL, 0, 0) == 1;
    int ii = (int)SendMessageW(aIcon, CB_GETCURSEL, 0, 0);
    n.icon[0] = 0;
    if (ii > 0 && ii <= NICON) wcscpy(n.icon, ICONS[ii - 1]);
    if (!n.label[0]) projName(n.label);
    if (!n.vname[0]) wcscpy(n.vname, L"1.0");
    if (!pkgOk(n.pkg)) {
        SetWindowLongPtrW(aErr, GWLP_USERDATA, 2);
        SetWindowTextW(aErr, T(S_APK_BADPKG));
        InvalidateRect(aErr, NULL, TRUE);
        return 0;
    }
    if (!(n.vcode >= 1 && n.vcode <= 2100000000)) {
        SetWindowLongPtrW(aErr, GWLP_USERDATA, 2);
        SetWindowTextW(aErr, T(S_APK_BADVC));
        InvalidateRect(aErr, NULL, TRUE);
        return 0;
    }
    AC = n;
    return 1;
}

static HWND buildApk(DlgCtx *c) { /* IntelliJ 식 양식 */
    apkCfgLoad();
    NICON = 0;
    findPngs(PROJ, L"", 0);
    int W = SC(560), M = SC(20), LW = SC(170), y = SC(16), fw = W - 2 * M - LW;
    HWND d = dlgNew(T(S_APK_TITLE), W, SC(560), c);
    y += dlgLabelFit(d, M, y, W - 2 * M, SC(40), T(S_APK_DESC), 1) + SC(12);
#define ROWL(txt) dlgLabel(d, M, y + SC(6), LW - SC(8), SC(32), txt, 0)
    ROWL(T(S_APK_KIND));
    aKind = dlgCombo(d, ID_D_FIRST + 7, M + LW, y, fw);
    SendMessageW(aKind, CB_ADDSTRING, 0, (LPARAM)T(S_KIND_APK));
    SendMessageW(aKind, CB_ADDSTRING, 0, (LPARAM)T(S_KIND_AAB));
    SendMessageW(aKind, CB_SETCURSEL, AC.aab, 0);
    y += SC(38);
    ROWL(T(S_APK_LABEL));
    aLabel = dlgEdit(d, ID_D_FIRST + 1, M + LW, y, fw, AC.label);
    y += SC(38);
    ROWL(T(S_APK_PKG));
    aPkg = dlgEdit(d, ID_D_FIRST + 2, M + LW, y, fw, AC.pkg);
    y += SC(38);
    wchar_t vc[24];
    _snwprintf(vc, 24, L"%ld", AC.vcode + 1);
    vc[23] = 0;
    ROWL(T(S_APK_VCODE));
    aCode = dlgEdit(d, ID_D_FIRST + 3, M + LW, y, SC(120), vc);
    y += SC(38);
    ROWL(T(S_APK_VNAME));
    aVer = dlgEdit(d, ID_D_FIRST + 4, M + LW, y, SC(120), AC.vname);
    y += SC(38);
    ROWL(T(S_APK_ORI));
    aOri = dlgCombo(d, ID_D_FIRST + 5, M + LW, y, SC(200));
    SendMessageW(aOri, CB_ADDSTRING, 0, (LPARAM)T(S_ORI_AUTO));
    SendMessageW(aOri, CB_ADDSTRING, 0, (LPARAM)T(S_ORI_LAND));
    SendMessageW(aOri, CB_ADDSTRING, 0, (LPARAM)T(S_ORI_PORT));
    SendMessageW(aOri, CB_SETCURSEL, !wcscmp(AC.ori, L"landscape") ? 1 : !wcscmp(AC.ori, L"portrait") ? 2 : 0, 0);
    y += SC(38);
    ROWL(T(S_APK_ICON));
    aIcon = dlgCombo(d, ID_D_FIRST + 6, M + LW, y, fw);
    SendMessageW(aIcon, CB_ADDSTRING, 0, (LPARAM)T(S_ICON_DEF));
    int sel = 0;
    for (int i = 0; i < NICON; i++) {
        SendMessageW(aIcon, CB_ADDSTRING, 0, (LPARAM)ICONS[i]);
        if (!_wcsicmp(ICONS[i], AC.icon) || (!AC.icon[0] && !sel && !_wcsicmp(baseName(ICONS[i]), L"icon.png")))
            sel = i + 1;
    }
    SendMessageW(aIcon, CB_SETCURSEL, sel, 0);
    y += SC(44);
#undef ROWL
    wchar_t ki[160];
    keyInfo(ki, 160);
    aKey = dlgLabel(d, M, y + SC(6), W - 2 * M - SC(260), SC(20), ki, 1);
    dlgButton(d, ID_D_FIRST + 10, W - M - SC(252), y, SC(122), SC(30), T(S_KEY_EXPORT), BS_J_PLAIN);
    dlgButton(d, ID_D_FIRST + 11, W - M - SC(122), y, SC(122), SC(30), T(S_KEY_IMPORT), BS_J_PLAIN);
    y += SC(42);
    aErr = dlgLabel(d, M, y, W - 2 * M, SC(34), L"", 2);
    y += SC(38);
    dlgButton(d, IDCANCEL, W - M - SC(88) * 2 - SC(8), y, SC(88), SC(30), T(S_CANCELB), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(88), y, SC(88), SC(30), T(S_OKAPK), BS_J_PRIMARY);
    y += SC(30) + SC(16);
    dlgFit(d, y);
    return d;
}

static void cmdApk(void) {
    if (!PROJ[0]) {
        status(L"%ls", T(S_NOPROJ));
        return;
    }
    if (childProc) {
        status(L"%ls", T(S_BUSY));
        return;
    }
    DlgCtx c = {0, 0, apkCmd};
    HWND d = buildApk(&c);
    if (dlgRun(d, &c, aLabel) != IDOK) return;
    apkCfgSave();
    apkStart();
}

static void cmdStop(void) {
    if (!childProc) return;
    if (DBGON) dbgSend("stop");
    if (childJob) TerminateJobObject(childJob, 1);
    else TerminateProcess(childProc, 1);
    logLine(L"%ls", T(S_STOPPED));
}

/* 새 프로젝트: kind 0 = 새 프로그램 (jdh new project · run.bat) · 1 ~ 4 = 새 서버 JawBreaker · Node.js · Python · PHP
 * (jdh new server · server.bat · serverSettings.json) */
static void cmdNewProject(int kind) {
    static const wchar_t *SK[5] = {L"", L"jb", L"node", L"python", L"php"};
    if (kind < 0 || kind > 4) kind = 0;
    wchar_t file[MAX_PATH];
    wcscpy(file, kind ? L"MyServer" : L"MyProgram");
    OPENFILENAMEW o;
    ZeroMemory(&o, sizeof o);
    o.lStructSize = sizeof o;
    o.hwndOwner = hMain;
    o.lpstrFile = file;
    o.nMaxFile = MAX_PATH;
    o.lpstrTitle = T(kind ? S_NEWPKIND : S_NEWNAME);
    o.lpstrFilter = L"Jawbreaker\0*.\0\0";
    o.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
    if (!GetSaveFileNameW(&o)) return;
    if (dirExists(file) || fileExists(file)) {
        msgf(MB_ICONWARNING, T(S_EXISTS), file);
        return;
    }
    wchar_t jdh[MAX_PATH], cmd[MAX_PATH * 3];
    if (!jdhPath(jdh)) return;
    if (kind) _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" new server \"%ls\" %ls", jdh, file, SK[kind]);
    else _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\" new project \"%ls\"", jdh, file);
    cmd[MAX_PATH * 3 - 1] = 0;
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof pi);
    envGuard();
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        logLine(T(S_FAILRUN), cmd);
        return;
    }
    WaitForSingleObject(pi.hProcess, 30000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    openProject(file);
}

/* 새 프로젝트 고르기 (마우스 자리에): 새 프로그램 · 새 서버 (JawBreaker · Node.js · Python · PHP) */
static void newProjMenu(void) {
    HMENU m = menuNew();
    static wchar_t sv[4][96];
    const wchar_t *kn[4] = {L"JawBreaker", L"Node.js", L"Python", L"PHP"};
    int ids[4] = {ID_C_SRVJB, ID_C_SRVNODE, ID_C_SRVPY, ID_C_SRVPHP};
    menuAdd(m, ID_C_NEWPROG, L"▶", T(S_NEWPROG), NULL, 0);
    menuSep(m);
    for (int q = 0; q < 4; q++) {
        _snwprintf(sv[q], 96, T(S_NEWSRV), kn[q]);
        sv[q][95] = 0;
        menuAdd(m, ids[q], L"⇄", sv[q], NULL, 0);
    }
    POINT pt;
    GetCursorPos(&pt);
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, hMain, NULL);
    DestroyMenu(m);
}

/* 콘솔로 변환: 스팀 덱 · 스위치 홈브루 · 정식 이식용 소스 (jdh build deck · switch · port) */
static void consoleMenu(void) {
    if (!PROJ[0]) {
        status(L"%ls", T(S_NOPROJ));
        return;
    }
    HMENU m = menuNew();
    menuAdd(m, ID_C_CNDECK, L"", T(S_CN_DECK), NULL, 0);
    menuAdd(m, ID_C_CNNRO, L"", T(S_CN_NRO), NULL, 0);
    menuSep(m);
    menuAdd(m, ID_C_CNPSW, L"", T(S_CN_PSW), NULL, 0);
    menuAdd(m, ID_C_CNPXB, L"", T(S_CN_PXB), NULL, 0);
    menuAdd(m, ID_C_CNPPS, L"", T(S_CN_PPS), NULL, 0);
    POINT pt;
    GetCursorPos(&pt);
    TrackPopupMenu(m, TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, hMain, NULL);
    DestroyMenu(m);
}

/* 로그 칸의 "✖ 파일:줄" 을 두 번 누르면 그 파일 · 그 줄로 */
static int logJump(int line) {
    wchar_t buf[2048];
    *(WORD *)buf = 2040;
    int n = (int)SendMessageW(hLog, EM_GETLINE, line, (LPARAM)buf);
    if (n <= 0) return 0;
    buf[n] = 0;
    wchar_t full[MAX_PATH];
    int ln;
    if (!parseErr(buf, full, &ln)) return 0;
    if (openFile(full, 0) < 0) return 0;
    gotoLine(ln);
    return 1;
}
