/* d19_plugin_api.c — 플러그인 API 2 · 안전 모드
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- API 2 ---- */
static int phTheme(const JdhTheme *t) {
    if (!t || !t->name || !*t->name || NPTH >= 16) return 0;
    PlTheme *p = &PTH[NPTH];
    wcsncpy(p->name, t->name, 31);
    p->name[31] = 0;
    p->light = t->light != 0;
    p->th = p->light ? TH_LIGHT : TH_MONO;
    p->sy = p->light ? SY_LIGHT : SY_DARK; /* JDH_NOCOLOR = 바탕 테마의 색 */
    COLORREF *u = (COLORREF *)&p->th, *y = (COLORREF *)&p->sy;
    for (int i = 0; i < 9; i++)
        if (t->ui[i] != JDH_NOCOLOR) u[i] = (COLORREF)(t->ui[i] & 0xFFFFFF);
    for (int i = 0; i < 10; i++)
        if (t->syn[i] != JDH_NOCOLOR) y[i] = (COLORREF)(t->syn[i] & 0xFFFFFF);
    return 3 + NPTH++;
}

static LRESULT CALLBACK PlViewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ERASEBKGND) {
        RECT r;
        GetClientRect(h, &r);
        HBRUSH b = CreateSolidBrush(TH.bg);
        FillRect((HDC)wp, &r, b);
        DeleteObject(b);
        return 1;
    }
    if (msg == WM_CTLCOLORSTATIC) {
        SetTextColor((HDC)wp, TH.text);
        SetBkColor((HDC)wp, TH.bg);
        static HBRUSH vb;
        if (vb) DeleteObject(vb);
        vb = CreateSolidBrush(TH.bg);
        return (LRESULT)vb;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static int plViewFor(int d) { /* 그 탭의 확장자를 맡은 켜진 view (없으면 -1) */
    if (d < 0 || d >= NDOCS || !NPLV) return -1;
    if (DOCS[d].kind == 3) return DOCS[d].pv > 0 ? DOCS[d].pv - 1 : -1; /* 플러그인 탭 */
    if (DOCS[d].kind) return -1;
    const wchar_t *dot = wcsrchr(DOCS[d].path, L'.'), *sl = wcsrchr(DOCS[d].path, L'\\');
    if (!dot || (sl && dot < sl)) return -1;
    size_t L = wcslen(dot);
    for (int k = 0; k < NPLV; k++) {
        if (!PLV[k].on || PLV[k].tab) continue;
        for (const wchar_t *e = PLV[k].exts; (e = wcsstr(e, dot));
             e += L) { /* L".jb;.jbl" — 정확히 그 항목만 (대소문자는 그대로) */
            if ((e == PLV[k].exts || e[-1] == L';' || e[-1] == L' ') && (!e[L] || e[L] == L';' || e[L] == L' '))
                return k;
        }
    }
    return -1;
}

static HWND phView(const wchar_t *exts) {
    if (!exts || !*exts || NPLV >= 8) return NULL;
    static int reg;
    HINSTANCE hi = GetModuleHandleW(NULL);
    if (!reg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof wc);
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = PlViewProc;
        wc.hInstance = hi;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.lpszClassName = L"JBDevPlView";
        RegisterClassExW(&wc);
        reg = 1;
    }
    PlView *v = &PLV[NPLV];
    wcsncpy(v->exts, exts, 127);
    v->exts[127] = 0;
    v->on = 1;
    v->h = CreateWindowExW(0, L"JBDevPlView", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, hMain, NULL, hi, NULL);
    NPLV++;
    layout();
    return v->h;
}

static HWND phTabView(const wchar_t *title) { /* 플러그인 탭 (API II) — 창은 view 와 같은 JBDevPlView */
    if (!title || !*title) return NULL;
    HWND h = phView(L"\x01");
    if (!h) return NULL; /* 확장자 목록 대신 표시 (tab = 1 이라 파일에는 안 맞음) */
    PlView *v = &PLV[NPLV - 1];
    v->tab = 1;
    wcsncpy(v->exts, title, 63);
    v->exts[63] = 0;
    for (wchar_t *q = v->exts; *q; q++)
        if (*q == L'\\') *q = L'/';
    return h;
}

static void phTabOpen(HWND h, int show) {
    int k = -1;
    for (int i = 0; i < NPLV; i++)
        if (PLV[i].h == h && PLV[i].tab) k = i;
    if (k < 0) return;
    for (int i = 0; i < NDOCS; i++)
        if (DOCS[i].kind == 3 && DOCS[i].pv == k + 1) {
            if (show && i != CURD) {
                docStash();
                docShow(i);
            }
            return;
        }
    if (NDOCS >= MAXDOC) return;
    memmove(DOCS + 1, DOCS, sizeof(Doc) * NDOCS);
    NDOCS++;
    if (CURD >= 0) CURD++; /* 맨 앞에 */
    Doc *d = &DOCS[0];
    ZeroMemory(d, sizeof *d);
    wcsncpy(d->path, PLV[k].exts, MAX_PATH - 1);
    d->ro = 1;
    d->kind = 3;
    d->pv = k + 1;
    tabsChanged();
    if (show || CURD < 0) {
        docStash();
        docShow(0);
    }
}

/* 실행 · 위계 — runEnv = ▶ · 🐞 실행에만 들어가는 JDH_RUN_* 환경 변수 (runEnvApply 가 그 순간에만 넣었다 뺌) */
static void cmdStop(void);

static int childRunning(void) { return childProc != NULL; }

static void phRunEnv(const wchar_t *name, const wchar_t *value) {
    if (!name || wcsncmp(name, L"JDH_RUN_", 8) || wcslen(name) >= 64) return; /* 컴파일러 설정 (ENVKEEP) 은 못 건드림 */
    int k = -1;
    for (int i = 0; i < NRENV; i++)
        if (!wcscmp(RENV[i].n, name)) k = i;
    if (!value || !value[0]) {
        if (k >= 0) RENV[k] = RENV[--NRENV];
        return;
    }
    if (k < 0) {
        if (NRENV >= 16) return;
        k = NRENV++;
        wcscpy(RENV[k].n, name);
    }
    wcsncpy(RENV[k].v, value, 1023);
    RENV[k].v[1023] = 0;
}

static int phRun(void) {
    if (childRunning() || !PROJ[0]) return 0;
    cmdRun();
    return childRunning();
}

static void phStop(void) { cmdStop(); }

static int phRunning(void) { return childRunning(); }

static HMODULE phPlugin(const wchar_t *id) {
    int k = id ? plFind(id) : -1;
    return k >= 0 ? PLG[k].mod : NULL;
}

static void phViewOn(HWND h, int on) {
    for (int k = 0; k < NPLV; k++)
        if (PLV[k].h == h) {
            PLV[k].on = on != 0;
            viewSync();
            if (!on && CURD >= 0) SetFocus(hEdit);
        }
}

static void phHide(int pane, int hidden) {
    if (pane < JDH_PANE_TOOLBAR || pane > JDH_PANE_RIGHT) return;
    HIDEP[pane] = hidden != 0;
    if (pane == JDH_PANE_LOG) LOGV = !hidden; /* 로그 · 프로젝트는 도구 창 줄 아이콘으로 다시 열 수도 있음 */
    if (pane == JDH_PANE_PROJECT && !hidden && !EXPL && PANON < 0) EXPL = 1;
    layout();
    RedrawWindow(hMain, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

static HWND hTip;

static int phButton(const wchar_t *icon, const wchar_t *tip, JdhCmdFn fn, void *ud) {
    if (NPLB >= 8 || !fn) return 0;
    PlBtn *b = &PLB[NPLB];
    wcsncpy(b->icon, icon && *icon ? icon : L"◆", 7);
    b->icon[7] = 0;
    wcsncpy(b->tip, tip ? tip : L"", 127);
    b->tip[127] = 0;
    b->fn = fn;
    b->ud = ud;
    b->h = mkBtn(hMain, ID_PLB_FIRST + NPLB, b->icon, BS_J_ICON);
    if (b->tip[0]) { /* 마우스를 올리면 풍선 도움말 */
        if (!hTip)
            hTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                   CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hMain, NULL,
                                   GetModuleHandleW(NULL), NULL);
        TOOLINFOW ti;
        ZeroMemory(&ti, sizeof ti);
        ti.cbSize = sizeof ti;
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = hMain;
        ti.uId = (UINT_PTR)b->h;
        ti.lpszText = b->tip;
        SendMessageW(hTip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
    NPLB++;
    layout();
    return NPLB;
}

static void projTips(void) { /* 프로젝트 창 머리 단추의 풍선 도움말 (언어가 바뀌면 다시) */
    if (!hTip)
        hTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                               CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hMain, NULL,
                               GetModuleHandleW(NULL), NULL);
    const int b[5] = {B_ADDFILE, B_ADDDIR, B_RENAMEB, B_DELB, B_MOREB};
    const int t[5] = {S_NEWFILE, S_NEWDIR, S_RENAME, S_DELETE, S_MORE};
    for (int i = 0; i < 5; i++) {
        TOOLINFOW ti;
        ZeroMemory(&ti, sizeof ti);
        ti.cbSize = sizeof ti;
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = hMain;
        ti.uId = (UINT_PTR)hBtn[b[i]];
        ti.lpszText = (wchar_t *)T(t[i]);
        SendMessageW(hTip, TTM_DELTOOLW, 0, (LPARAM)&ti);
        SendMessageW(hTip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
}

static void phMenuHide(int item, int hidden) {
    if (item >= 1 && item < 16) MHIDE[item] = hidden != 0;
}

typedef struct {
    JdhKeyFn fn;
    void *ud;
} PlKey;

static PlKey PLK[16];
static int NPLK;

typedef struct {
    JdhPaintFn fn;
    void *ud;
} PlPaint;

static PlPaint PLPT[16];
static int NPLPT;

static void phKey(JdhKeyFn fn, void *ud) {
    if (fn && NPLK < 16) {
        PLK[NPLK].fn = fn;
        PLK[NPLK].ud = ud;
        NPLK++;
    }
}

static void phPaint(JdhPaintFn fn, void *ud) {
    if (fn && NPLPT < 16) {
        PLPT[NPLPT].fn = fn;
        PLPT[NPLPT].ud = ud;
        NPLPT++;
        if (hMain) InvalidateRect(hMain, NULL, FALSE);
    }
}

static void phRelayout(void) { layout(); }

static int plKeyHook(MSG *m) { /* API 2 key: 1 = 플러그인이 먹음 */
    if (!NPLK || (m->message != WM_KEYDOWN && m->message != WM_SYSKEYDOWN && m->message != WM_CHAR)) return 0;
    for (int i = 0; i < NPLK; i++)
        if (PLK[i].fn(m->message, m->wParam, m->lParam, m->hwnd, PLK[i].ud)) return 1;
    return 0;
}

static void plPaint(HDC dc, const RECT *r) {
    for (int i = 0; i < NPLPT; i++) PLPT[i].fn(dc, r, PLPT[i].ud);
}

static JdhHost HOST;

static void plApplyNew(void) { /* 0.9.7a: 불러온 채로 설치한 새 판 (plugins\_new\<id>) 을 불러오기 전에 제자리로 */
    wchar_t d[MAX_PATH], nd[MAX_PATH], pat[MAX_PATH];
    plDir(d);
    if (!d[0]) return;
    _snwprintf(nd, MAX_PATH, L"%ls\\_new", d);
    nd[MAX_PATH - 1] = 0;
    if (GetFileAttributesW(nd) == INVALID_FILE_ATTRIBUTES) return;
    _snwprintf(pat, MAX_PATH, L"%ls\\*", nd);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pat, &f);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (f.cFileName[0] == L'.' || !(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            wchar_t src[MAX_PATH], dst[MAX_PATH];
            _snwprintf(src, MAX_PATH, L"%ls\\%ls", nd, f.cFileName);
            _snwprintf(dst, MAX_PATH, L"%ls\\%ls", d, f.cFileName);
            src[MAX_PATH - 1] = dst[MAX_PATH - 1] = 0;
            if (GetFileAttributesW(dst) != INVALID_FILE_ATTRIBUTES) {
                plDelTree(dst);
                RemoveDirectoryW(dst);
            }
            if (MoveFileW(src, dst)) logLine(L"🧩 %ls ✔ (new)", f.cFileName);
            else {
                plDelTree(src);
                RemoveDirectoryW(src);
            }
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    RemoveDirectoryW(nd);
}

static void plRemovePending(
    void) { /* 0.9.5a: 쓰던 중에 「제거」 한 플러그인을 불러오기 전에 지움 (휴지통 · 안전 모드도) */
    wchar_t rp[MAX_PATH], d[MAX_PATH];
    plRmPath(rp);
    plDir(d);
    if (!rp[0] || !d[0]) return;
    DWORD n = 0;
    char *b = readFileA(rp, &n);
    if (!b) return;
    for (char *ln = b, *nx; ln && *ln; ln = nx) {
        nx = strchr(ln, '\n');
        if (nx) *nx++ = 0;
        size_t L = strlen(ln);
        while (L && (ln[L - 1] == '\r' || ln[L - 1] == ' ')) ln[--L] = 0;
        if (!L || strstr(ln, "..") || strpbrk(ln, "\\/:")) continue; /* 플러그인 폴더 안의 이름만 */
        wchar_t w[64], q[MAX_PATH];
        MultiByteToWideChar(CP_UTF8, 0, ln, -1, w, 64);
        w[63] = 0;
        _snwprintf(q, MAX_PATH, L"%ls\\%ls", d, w);
        q[MAX_PATH - 1] = 0;
        if (GetFileAttributesW(q) != INVALID_FILE_ATTRIBUTES && plTrash(q)) logLine(T(S_PL_REMOVED), w);
    }
    free(b);
    DeleteFileW(rp);
    plScan();
    plSaveList(); /* 지운 것은 켜진 목록에서도 뺌 */
}

/* 0.9.9 공식 플러그인 (설치본 bin\..\plugins\*.jbp · 설치 파일 · jdh update 가 넣음) 을 플러그인 폴더에 풀어 둠 —
 *   켜지는 않음 (「플러그인 적용」 에서 켬)
 *   기록 plugins\_bundled.txt (한 줄 = "id crc") — 처음 보는 묶음 = 넣음 · 묶음이 바뀌면 (crc) 설치된 것이 그보다 새
 *     판이 아닐 때만 바꿈
 *   지운 공식 플러그인은 되살리지 않음 (기록에 있고 폴더가 없음) · 복구 설치는 플러그인 폴더째 지우므로 다시 들어옴 */
static void plBundled(void) {
    wchar_t pd[MAX_PATH], bd[MAX_PATH], pat[MAX_PATH], lp[MAX_PATH];
    plDir(pd);
    if (!pd[0] || !BINDIR[0]) return;
    _snwprintf(bd, MAX_PATH, L"%ls\\..\\plugins", BINDIR);
    bd[MAX_PATH - 1] = 0;
    if (!dirExists(bd)) return;
    _snwprintf(pat, MAX_PATH, L"%ls\\*.jbp", bd);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pat, &f);
    if (h == INVALID_HANDLE_VALUE) return;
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
    _snwprintf(lp, MAX_PATH, L"%ls\\_bundled.txt", pd);
    lp[MAX_PATH - 1] = 0;
    DWORD ln = 0;
    char *led = readFileA(lp, &ln);
    char out[4096];
    int on = 0;
    out[0] = 0;
    int changed = 0;
    do {
        wchar_t fp[MAX_PATH];
        _snwprintf(fp, MAX_PATH, L"%ls\\%ls", bd, f.cFileName);
        fp[MAX_PATH - 1] = 0;
        DWORD n = 0;
        char *z = readFileA(fp, &n);
        if (!z) continue;
        JbpInfo in;
        char err[200];
        if (jbpCheck((const uint8_t *)z, n, &in, JDH_PLUGIN_API, err, sizeof err)) {
            free(z);
            continue;
        }
        unsigned crc = jbpCrc((const uint8_t *)z, n);
        unsigned old = 0;
        int seen = 0; /* 기록에서 이 id */
        if (led) {
            size_t il = strlen(in.id);
            for (char *q = led; q && *q;) {
                if (!strncmp(q, in.id, il) && q[il] == ' ') {
                    seen = 1;
                    old = (unsigned)strtoul(q + il + 1, NULL, 16);
                    break;
                }
                q = strchr(q, '\n');
                if (q) q++;
            }
        }
        wchar_t wid[64];
        MultiByteToWideChar(CP_UTF8, 0, in.id, -1, wid, 64);
        wid[63] = 0;
        JbpDst ds;
        _snwprintf(ds.dir, MAX_PATH, L"%ls\\%ls", pd, wid);
        ds.dir[MAX_PATH - 1] = 0;
        int have = dirExists(ds.dir), put = 0;
        if (!seen || old != crc) {
            if (!have) put = !seen; /* 지운 것은 되살리지 않음 */
            else { /* 설치된 판이 더 새것이면 (사용자가 따로 받은 것) 그대로 */ wchar_t jp[MAX_PATH];
                _snwprintf(jp, MAX_PATH, L"%ls\\plugin.json", ds.dir);
                jp[MAX_PATH - 1] = 0;
                DWORD jn = 0;
                char *js = readFileA(jp, &jn);
                JbpInfo cur;
                char e2[200];
                put = !js || jbpInfoParse(js, &cur, e2, sizeof e2) || !cur.version[0] || !in.version[0] ||
                      jbpVerCmp(cur.version, in.version, 0) <= 0;
                free(js);
            }
        }
        if (put) {
            if (have) {
                plDelTree(ds.dir);
                RemoveDirectoryW(ds.dir);
            }
            CreateDirectoryW(ds.dir, NULL);
            if (jbpExtract((const uint8_t *)z, n, jbpPutWin, &ds, err, sizeof err)) {
                plDelTree(ds.dir);
                RemoveDirectoryW(ds.dir);
            } else if (!have) {
                wchar_t wn[128], wv[32];
                MultiByteToWideChar(CP_UTF8, 0, in.name, -1, wn, 128);
                wn[127] = 0;
                MultiByteToWideChar(CP_UTF8, 0, in.version, -1, wv, 32);
                wv[31] = 0;
                logLine(T(S_PL_BUNDLED), wn, wv);
            }
            /* Git · 명령어 가이드는 처음 넣을 때 켬 (켜진 목록에 폴더 이름) */
            if (put && !have && !seen && (!strcmp(in.id, "git") || !strcmp(in.id, "guide")) && dirExists(ds.dir)) {
                wchar_t lp2[MAX_PATH];
                plListPath(lp2);
                DWORD ln2 = 0;
                char *l2 = lp2[0] ? readFileA(lp2, &ln2) : NULL;
                if (lp2[0] && !plInList(l2, in.id[1] == 'i' ? L"git" : L"guide")) {
                    size_t L2 = l2 ? strlen(l2) : 0;
                    char *nb = malloc(L2 + 80);
                    if (nb) {
                        memcpy(nb, l2 ? l2 : "", L2);
                        if (L2 && nb[L2 - 1] != '\n') nb[L2++] = '\n';
                        int nl = snprintf(nb + L2, 72, "%s\n", in.id);
                        writeFileA(lp2, nb, (DWORD)(L2 + nl));
                        free(nb);
                    }
                }
                free(l2);
            }
        }
        if (!seen || old != crc) changed = 1;
        if (on < (int)sizeof out - 100) on += snprintf(out + on, sizeof out - on, "%s %08x\n", in.id, crc);
        free(z);
    } while (FindNextFileW(h, &f));
    FindClose(h);
    if (led) { /* 지금 묶음에 없는 id 의 기록은 그대로 둠 */
        for (char *q = led, *nx; q && *q; q = nx) {
            nx = strchr(q, '\n');
            if (nx) *nx++ = 0;
            char id[64];
            if (sscanf(q, "%63s", id) != 1) continue;
            char key[70];
            snprintf(key, sizeof key, "%s ", id);
            if (!strstr(out, key) && on < (int)sizeof out - 100) on += snprintf(out + on, sizeof out - on, "%s\n", q);
        }
        free(led);
    }
    if (changed) writeFileA(lp, out, (DWORD)on);
}

/* 플러그인이 Dev. 를 멈추게 하면 그 플러그인을 저절로 끔
 *   ① 멈춤 처리기 (SetUnhandledExceptionFilter): 멈춘 자리부터 호출 스택을 거슬러 올라가며 (x64 unwind 정보 · 64
 *     단까지) 처음 만나는 플러그인 DLL = 원인
 *      → %APPDATA%\JDH\plugins-crash.txt 에 그 id 를 덧붙임 (처리기 안에서는 힙 · 잠금을 쓰지 않음: 미리 만든 경로 ·
 *        스택 버퍼 · CreateFile 만)
 *      · Dev. 코드에서 멈췄어도 그 위에 플러그인이 부른 자리가 있으면 그 플러그인 (예: 플러그인이 잘못된 값으로 HOST
 *        함수를 부름)
 *      · 스택 어디에도 플러그인이 없으면 아무것도 끄지 않음 (Dev. 자체의 버그)
 *   ② 불러오기 지킴: LoadLibrary (DllMain) · jdh_plugin_init 을 부르기 전에 plugins-loading.txt 에 id → 끝나면 지움
 *      (처리기가 못 잡는 멈춤 · 끝없이 도는 init 을 작업 관리자로 끈 것도 다음에 앎)
 *   다음에 열 때 (plLoadAll · 안전 모드에서도): 두 파일의 id 를 끄고 (그 자식도) plugins.txt 에 저장 · 알림 · 두
 *     파일을 지움 — 다시 켜는 것은 「플러그인 적용」 */
static wchar_t PLCRASH_P[MAX_PATH], PLLOAD_P[MAX_PATH];
static LPTOP_LEVEL_EXCEPTION_FILTER plPrevFilter;

static void plCrashPaths(void) {
    wchar_t a[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH);
    PLCRASH_P[0] = PLLOAD_P[0] = 0;
    if (!n || n >= MAX_PATH - 40) return;
    _snwprintf(PLCRASH_P, MAX_PATH, L"%ls\\JDH\\plugins-crash.txt", a);
    PLCRASH_P[MAX_PATH - 1] = 0;
    _snwprintf(PLLOAD_P, MAX_PATH, L"%ls\\JDH\\plugins-loading.txt", a);
    PLLOAD_P[MAX_PATH - 1] = 0;
}

static int plOwnerOf(DWORD64 pc) { /* 그 주소가 든 DLL 이 불러온 플러그인이면 번호 · 아니면 -1 */
    HMODULE m = NULL;
    if (!pc ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)(ULONG_PTR)pc, &m) ||
        !m)
        return -1;
    for (int i = 0; i < NPLG; i++)
        if (PLG[i].mod == m) return i;
    return -1;
}

/* 한 줄 = id (UTF-8) · 처리기에서도 부름: 힙 없음 */
static void plMarkName(const wchar_t *path, const wchar_t *name, int append) {
    if (!path[0]) return;
    char u[200];
    int k = WideCharToMultiByte(CP_UTF8, 0, name, -1, u, 198, NULL, NULL);
    if (k <= 1) return;
    u[k - 1] = '\n';
    HANDLE f = CreateFileW(path, append ? FILE_APPEND_DATA : GENERIC_WRITE, 0, NULL,
                           append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD wr;
    WriteFile(f, u, (DWORD)k, &wr, NULL);
    FlushFileBuffers(f);
    CloseHandle(f);
}

static LONG WINAPI plCrashFilter(EXCEPTION_POINTERS *ep) {
    static volatile LONG once;
    if (!InterlockedExchange(&once, 1)) {
        int who = -1;
#ifdef _WIN64
        CONTEXT c = *ep->ContextRecord;
        NT_TIB *tib = (NT_TIB *)NtCurrentTeb();
        DWORD64 lo = (DWORD64)(ULONG_PTR)tib->StackLimit, hi = (DWORD64)(ULONG_PTR)tib->StackBase;
        for (int f = 0; f < 64 && c.Rip; f++) {
            if ((who = plOwnerOf(c.Rip)) >= 0) break;
            DWORD64 base = 0;
            PRUNTIME_FUNCTION fe = RtlLookupFunctionEntry(c.Rip, &base, NULL);
            if (fe) {
                PVOID hd = NULL;
                DWORD64 est = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, fe, &c, &hd, &est, NULL);
            }
            /* 잎 함수 (unwind 정보 없음): 돌아갈 주소 = 스택 맨 위 */
            else {
                if (c.Rsp < lo || c.Rsp + 8 > hi) break;
                c.Rip = *(DWORD64 *)(ULONG_PTR)c.Rsp;
                c.Rsp += 8;
            }
            if (c.Rsp < lo || c.Rsp > hi) break;
        }
#else
        who = plOwnerOf((DWORD64)(ULONG_PTR)ep->ExceptionRecord->ExceptionAddress); /* 32 비트: 멈춘 자리만 */
#endif
        if (who >= 0) plMarkName(PLCRASH_P, PLG[who].name, 1);
        if (SELFTEST) TerminateProcess(GetCurrentProcess(), 3); /* 시험: 오류 보고 창 없이 끝남 */
    }
    return plPrevFilter ? plPrevFilter(ep) : EXCEPTION_CONTINUE_SEARCH; /* 원래대로 (Windows 오류 보고) */
}

static void plCrashApply(void) { /* 지난번에 멈추게 한 플러그인을 끔 */
    const wchar_t *ps[2] = {PLCRASH_P, PLLOAD_P};
    wchar_t names[600];
    names[0] = 0;
    int off = 0;
    for (int j = 0; j < 2; j++) {
        if (!ps[j][0]) continue;
        DWORD n = 0;
        char *b = readFileA(ps[j], &n);
        if (!b) continue;
        for (char *ln = b, *nx; ln && *ln; ln = nx) {
            nx = strchr(ln, '\n');
            if (nx) *nx++ = 0;
            size_t L = strlen(ln);
            while (L && (ln[L - 1] == '\r' || ln[L - 1] == ' ')) ln[--L] = 0;
            if (!L) continue;
            wchar_t w[64];
            MultiByteToWideChar(CP_UTF8, 0, ln, -1, w, 64);
            w[63] = 0;
            int k = plFind(w);
            if (k < 0 || !PLG[k].on) continue;
            PLG[k].on = 0;
            off++;
            if (names[0]) wcsncat(names, L", ", 599 - wcslen(names));
            wcsncat(names, PLG[k].title[0] ? PLG[k].title : PLG[k].name, 599 - wcslen(names));
        }
        free(b);
        DeleteFileW(ps[j]);
    }
    if (!off) return;
    plCascadeOff();
    plSaveList(); /* 부모를 끄면 자식도 */
    if (SELFTEST) logLine(L"[selftest] plugin crash off=%ls", names);
    msgf(MB_ICONWARNING, T(S_PL_CRASHOFF), names);
}
