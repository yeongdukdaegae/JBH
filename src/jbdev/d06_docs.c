/* d06_docs.c — 탭 · 열기 · 저장 · 자동 저장 · 음악 · 프로젝트 아이콘
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 탭 · 열기 · 저장 ================= */
static void setTitle(void) {
    wchar_t t[MAX_PATH * 2];
    if (SOLO)
        _snwprintf(t, MAX_PATH * 2, L"%ls%ls — JawBreaker Dev.", CURD >= 0 && DOCS[CURD].dirty ? L"● " : L"",
                   CURD >= 0 ? baseName(DOCS[CURD].path) : L"");
    else if (!PROJ[0]) _snwprintf(t, MAX_PATH * 2, L"JawBreaker Dev. — %ls", T(S_TITLE_NONE));
    else
        _snwprintf(t, MAX_PATH * 2, L"JawBreaker Dev. — %ls%ls%ls", baseName(PROJ), CURD >= 0 ? L" · " : L"",
                   CURD >= 0 ? baseName(DOCS[CURD].path) : L"");
    if (SAFE) {
        size_t L = wcslen(t);
        _snwprintf(t + L, MAX_PATH * 2 - L, L"  [%ls]", T(S_SAFE_BADGE));
    }
    t[MAX_PATH * 2 - 1] = 0;
    SetWindowTextW(hMain, t);
}

static void tabsChanged(void) {
    if (hTabs) InvalidateRect(hTabs, NULL, FALSE);
    if (hPath) InvalidateRect(hPath, NULL, FALSE);
    if (hGut) InvalidateRect(hGut, NULL, FALSE);
}

static void tabLabel(int i) {
    (void)i;
    tabsChanged();
}

/* 지금 탭의 글자 · 선택 · 스크롤을 DOCS 에 기억 */
static void docStash(void) {
    if (CURD < 0 || DOCS[CURD].kind) return;
    Doc *d = &DOCS[CURD];
    free(d->text);
    d->text = editText();
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&d->sel);
    SendMessageW(hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&d->scroll);
}

static void docShow(int i) {
    CURD = i;
    tabsChanged();
    plFire(JDH_EV_TAB, i >= 0 ? DOCS[i].path : L""); /* API 2: view() 창이 다시 읽음 */
    if (i < 0 || !ISMEDIA(DOCS[i])) mediaClose();
    viewSync();
    if (BELOWON >= 0) {
        layout();
        InvalidateRect(hMain, NULL, FALSE);
    } /* 폴더 아래 창 아이콘: 플러그인 탭에서만 */
    /* 플러그인 탭 */
    if (i >= 0 && DOCS[i].kind == 3) {
        setTitle();
        status(L"");
        if (DOCS[i].pv > 0) SetFocus(PLV[DOCS[i].pv - 1].h);
        return;
    }
    if (i >= 0 && DOCS[i].kind) { /* 그림 · 소리 */
        if (_wcsicmp(MV.path, DOCS[i].path)) mediaOpen(DOCS[i].path, DOCS[i].kind);
        setTitle();
        status(L"");
        SetFocus(hView);
        return;
    }
    COLORING = 1;
    if (i < 0) {
        SetWindowTextW(hEdit, L"");
        SendMessageW(hEdit, EM_SETREADONLY, TRUE, 0);
        COLORING = 0;
        setTitle();
        return;
    }
    Doc *d = &DOCS[i];
    SetWindowTextW(hEdit, d->text ? d->text : L"");
    SendMessageW(hEdit, EM_SETREADONLY, d->ro, 0);
    {
        CHARRANGE all = {0, -1};
        SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&all);
        PARAFORMAT2 pf;
        ZeroMemory(&pf, sizeof pf);
        pf.cbSize = sizeof pf;
        pf.dwMask = PFM_LINESPACING;
        pf.bLineSpacingRule = 4;
        pf.dyLineSpacing = 330 * ZOOM / 100;
        SendMessageW(hEdit, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
    }
    SendMessageW(hEdit, EM_EMPTYUNDOBUFFER, 0, 0);
    COLORING = 0;
    recolor();
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&d->sel);
    SendMessageW(hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&d->scroll);
    setTitle();
    status(L"");
    lintShown(i); /* 오류 줄 다시 칠함 · 검사 전이면 검사 */
    SetFocus(hEdit);
}

/* 탭의 글 → 파일의 바이트 (열 때의 글자 방식 · 줄 끝 그대로) */
static char *docBytes(Doc *d, DWORD *n) {
    if (d->enc == EN_U8 && !d->crlf) return wideToUtf8(d->text, n);
    size_t L = wcslen(d->text);
    wchar_t *w = malloc((L * 2 + 1) * sizeof(wchar_t));
    int o = 0;
    for (size_t i = 0; i < L; i++) {
        wchar_t c = d->text[i];
        if (c == L'\r' || c == L'\n') {
            if (c == L'\r' && d->text[i + 1] == L'\n') i++;
            if (d->crlf) w[o++] = L'\r';
            w[o++] = L'\n';
        } else w[o++] = c;
    }
    w[o] = 0;
    char *b;
    if (d->enc == EN_ANSI) {
        BOOL lost = FALSE;
        int m = WideCharToMultiByte(sysCp(), WC_NO_BEST_FIT_CHARS, w, o, NULL, 0, NULL, &lost);
        if (!lost) {
            b = malloc(m + 1);
            WideCharToMultiByte(sysCp(), WC_NO_BEST_FIT_CHARS, w, o, b, m, NULL, NULL);
            *n = (DWORD)m;
            free(w);
            return b;
        }
        d->enc = EN_U8;
        logLine(T(S_ENC_UTF8), baseName(d->path)); /* 옛 방식에 없는 글자가 들어옴 → UTF-8 로 */
    }
    if (d->enc == EN_RAW) {
        int lost = 0;
        for (int i = 0; i < o; i++) lost |= w[i] > 255;
        if (!lost) {
            b = malloc(o + 1);
            for (int i = 0; i < o; i++) b[i] = (char)w[i];
            *n = (DWORD)o;
            free(w);
            return b;
        }
        d->enc = EN_U8;
        logLine(T(S_ENC_UTF8), baseName(d->path));
    }
    if (d->enc == EN_16L || d->enc == EN_16B) {
        b = malloc(o * 2 + 3);
        int k = 0;
        for (int i = -1; i < o; i++) {
            unsigned v = i < 0 ? 0xFEFF : w[i];
            char x = (char)(v & 255), y = (char)(v >> 8);
            b[k++] = d->enc == EN_16L ? x : y;
            b[k++] = d->enc == EN_16L ? y : x;
        }
        *n = (DWORD)k;
        free(w);
        return b;
    }
    int m = WideCharToMultiByte(CP_UTF8, 0, w, o, NULL, 0, NULL, NULL), h = d->enc == EN_BOM ? 3 : 0;
    b = malloc(m + h + 1);
    if (h) memcpy(b, "\xEF\xBB\xBF", 3);
    WideCharToMultiByte(CP_UTF8, 0, w, o, b + h, m, NULL, NULL);
    *n = (DWORD)(m + h);
    free(w);
    return b;
}

static int saveDoc(int i) {
    if (i < 0 || DOCS[i].ro || !DOCS[i].dirty) return 1;
    int late = 0;
    if (i == CURD) docStash();
    if (lintable(i)) { /* JB 문법 오류가 있으면 저장하지 않음 */
        int ln = lintNow(i, LINT_SAVE_MS);
        if (ln > 0) {
            logLine(T(S_LINT_BLOCK), baseName(DOCS[i].path), ln, DOCS[i].lintMsg);
            status(T(S_LINT_BLOCK), baseName(DOCS[i].path), ln, DOCS[i].lintMsg);
            MessageBeep(MB_ICONERROR);
            return 0;
        }
        if (ln < 0) {
            logLine(T(S_LINT_SLOW), baseName(DOCS[i].path));
            late = 1;
        }
    }
    DWORD n;
    char *b = docBytes(&DOCS[i], &n);
    int ok = writeFileA(DOCS[i].path, b, n);
    free(b);
    if (ok) {
        DOCS[i].dirty = 0;
        tabLabel(i);
        status(T(S_SAVED), baseName(DOCS[i].path));
        plFire(JDH_EV_SAVE, DOCS[i].path);
        if (late) lintStart(i);
    }
    /* glm.setGL 이 든 파일을 처음 저장할 때 한 번만 안내 */
    if (ok && !GLNOTE && wcsstr(DOCS[i].text, L"setGL(") && wcsstr(DOCS[i].text, L"GLManager")) {
        GLNOTE = 1;
        cfgSave();
        if (SELFTEST) logLine(L"[selftest] glnote");
        else MessageBoxW(hMain, T(S_GLNOTE), L"JawBreaker Dev. — GLManager", MB_OK | MB_ICONINFORMATION);
    }
    /* 예전: GLManager 안내 if 의 else 로 붙어 저장할 때마다 실패 창이 뜸 */
    if (!ok) msgf(MB_ICONERROR, T(S_FAILFILE), DOCS[i].path);
    return ok;
}

static int saveAll(void) {
    for (int i = 0; i < NDOCS; i++)
        if (!saveDoc(i)) return 0;
    return 1;
}

/* 지금 도는 게임이 끼워진 플러그인 탭 (Emulator) — 코드를 직접 저장하거나 그 탭을 닫으면 게임도 끔 · 따로 뜬 창 ·
 * 서버 · 자동 저장은 그대로 */
static wchar_t RUNTAB[MAX_PATH];
static void cmdStop(void);

static void saveUser(int one) { /* one = 그 파일만 · -1 = 모두 */
    int code = 0;
    for (int i = one < 0 ? 0 : one; i < NDOCS && (one < 0 || i == one); i++) {
        int k = langOf(DOCS[i].path),
            was = DOCS[i].dirty && !DOCS[i].kind &&
                  (k == LG_JB || k == LG_C || k == LG_CPP || k == LG_CS || k == LG_JS || k == LG_PY),
            ok = saveDoc(i);
        if (was && !DOCS[i].dirty) code = 1;
        if (!ok) break; /* 문법 오류로 저장을 막은 파일 */
    }
    if (code && RUNTAB[0]) cmdStop();
    tabsChanged();
}

/* 고친 것이 있으면 저장할지 물음 — 0 = 취소 */
static int askSaveDoc(int i) {
    if (i < 0 || !DOCS[i].dirty) return 1;
    if (SELFTEST) return saveDoc(i);
    wchar_t m[MAX_PATH + 64];
    _snwprintf(m, MAX_PATH + 64, T(S_ASKSAVE), baseName(DOCS[i].path));
    m[MAX_PATH + 63] = 0;
    int r = MessageBoxW(hMain, m, L"JawBreaker Dev.", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDCANCEL) return 0;
    if (r == IDYES) return saveDoc(i);
    DOCS[i].dirty = 0;
    return 1;
}

static int askSaveAll(void) {
    if (CURD >= 0) docStash();
    for (int i = 0; i < NDOCS; i++)
        if (!askSaveDoc(i)) return 0;
    return 1;
}

/* ================= 자동 저장 · 앰비언트 음악 · 볼륨 · 프로젝트 아이콘 ================= */
#define TIMER_AUTOSAVE 7
#define SNACKS_URL L"https://yeongdukdaegae.github.io/JBH/"
/* 폴더 새로고침: 정한 초마다 프로젝트 폴더의 이름 · 크기 · 시각을 훑어 바뀌었을 때만 파일 목록을 다시 읽음 (깜빡임 없음) */
#define TIMER_DIRSYNC 9
static unsigned long long DSSIG;
static int DSN;

static void dsWalk(const wchar_t *dir, int depth, unsigned long long *h) {
    if (depth > 12 || DSN > 20000) return;
    wchar_t pat[MAX_PATH];
    _snwprintf(pat, MAX_PATH, L"%ls\\*", dir);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.') continue;
        int isd = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (isd && depth == 0 && !_wcsicmp(fd.cFileName, L"build")) continue;
        DSN++;
        for (const wchar_t *c = fd.cFileName; *c; c++) *h = (*h ^ (unsigned)*c) * 1099511628211ull;
        *h = (*h ^ (unsigned)depth ^ ((unsigned long long)isd << 8)) * 1099511628211ull;
        if (isd) {
            wchar_t full[MAX_PATH];
            _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
            full[MAX_PATH - 1] = 0;
            dsWalk(full, depth + 1, h);
            *h = (*h ^ 0x2Fu) * 1099511628211ull;
        }
    } while (FindNextFileW(f, &fd));
    FindClose(f);
}

static unsigned long long dsSig(void) {
    unsigned long long h = 1469598103934665603ull;
    DSN = 0;
    if (PROJ[0]) dsWalk(PROJ, 0, &h);
    return h;
}

static void dirsyncArm(void) {
    if (!hMain) return;
    KillTimer(hMain, TIMER_DIRSYNC);
    DSSIG = dsSig();
    if (DIRSYNC > 0) SetTimer(hMain, TIMER_DIRSYNC, (UINT)DIRSYNC * 1000u, NULL);
}

static void dirsyncTick(void) {
    if (!PROJ[0] || SOLO) return;
    unsigned long long s = dsSig();
    if (s != DSSIG) {
        DSSIG = s;
        treeReload();
    }
}

static void autosaveArm(void) {
    if (!hMain) return;
    KillTimer(hMain, TIMER_AUTOSAVE);
    if (AUTOSAVE > 0) SetTimer(hMain, TIMER_AUTOSAVE, (UINT)AUTOSAVE * 60000u, NULL);
}

static int ASPEND;
static int autosaveNow(void);

static int autosaveNow(void) { /* 고친 글 파일만 조용히 저장 (실패해도 창 없이 · 다음 차례에 다시) */
    int n = 0;
    for (int i = 0; i < NDOCS; i++) {
        if (DOCS[i].ro || DOCS[i].kind || !DOCS[i].dirty) continue;
        if (i == CURD) {
            if (COMPOSING) continue;
            docStash();
        }
        /* 아직 검사 전 = 뒤에서 검사 → 끝나면 (lintDone) 다시 자동 저장 */
        if (lintable(i) && DOCS[i].lintVer != DOCS[i].ver) {
            if (i == CURD) {
                ASPEND = 1;
                lintStart(i);
            }
            continue;
        }
        /* 검사를 통과한 글만 (오류 · 아직 검사 전 = 건너뜀 · 멈추지 않게 기다리지 않음) */
        if (lintable(i) && DOCS[i].lintLn > 0) continue;
        DWORD len;
        char *b = docBytes(&DOCS[i], &len);
        int ok = writeFileA(DOCS[i].path, b, len);
        free(b);
        if (ok) {
            DOCS[i].dirty = 0;
            tabLabel(i);
            plFire(JDH_EV_SAVE, DOCS[i].path);
            n++;
        }
    }
    if (n) status(T(S_AUTOSAVED), n);
    return n;
}

/* 프로젝트 볼륨 = Dev. 에서 띄우는 게임 (▶ · Emulator) 의 소리 크기 — 자식에게 JB_MASTER_VOL (0 ~ 100) 로 넘김
 * (실행기 audio.c) */
static void projVolEnv(void) {
    if (PROJVOL >= 100) SetEnvironmentVariableW(L"JB_MASTER_VOL", NULL);
    else {
        wchar_t v[8];
        _snwprintf(v, 8, L"%d", PROJVOL < 0 ? 0 : PROJVOL);
        v[7] = 0;
        SetEnvironmentVariableW(L"JB_MASTER_VOL", v);
    }
}

/* 앰비언트 음악: MCI (mpegvideo = mp3 · wav · …) · 끝나면 MM_MCINOTIFY 로 처음부터 다시 */
static void ambClose(void) {
    if (AMBOPEN) {
        mciSendStringW(L"close jbamb", NULL, 0, NULL);
        AMBOPEN = 0;
    }
    AMBPLAYING = AMBPAUSED = 0;
    if (hWel) InvalidateRect(hWel, NULL, FALSE);
}

static void ambVolApply(void) {
    if (!AMBOPEN) return;
    wchar_t c[64];
    _snwprintf(c, 64, L"setaudio jbamb volume to %d", AMBVOL * 10);
    c[63] = 0;
    mciSendStringW(c, NULL, 0, NULL);
}

static int ambPlay(void) {
    ambClose();
    if (!AMBPATH[0] || !fileExists(AMBPATH)) return 0;
    wchar_t c[MAX_PATH + 64];
    _snwprintf(c, MAX_PATH + 64, L"open \"%ls\" type mpegvideo alias jbamb", AMBPATH);
    c[MAX_PATH + 63] = 0;
    if (mciSendStringW(c, NULL, 0, NULL)) {
        _snwprintf(c, MAX_PATH + 64, L"open \"%ls\" alias jbamb", AMBPATH);
        c[MAX_PATH + 63] = 0;
        if (mciSendStringW(c, NULL, 0, NULL)) return 0;
    }
    AMBOPEN = 1;
    ambVolApply();
    if (mciSendStringW(L"play jbamb from 0 notify", NULL, 0, hMain)) {
        ambClose();
        return 0;
    }
    AMBPLAYING = 1;
    if (hWel) InvalidateRect(hWel, NULL, FALSE);
    return 1;
}

static void ambNotify(WPARAM wp, LPARAM lp) { /* 한 번 다 틀었으면 처음부터 (반복) */
    if (wp == MCI_NOTIFY_SUCCESSFUL && AMBOPEN && AMBPLAYING && (MCIDEVICEID)lp == mciGetDeviceIDW(L"jbamb"))
        mciSendStringW(L"play jbamb from 0 notify", NULL, 0, hMain);
}

static void ambPauseToggle(void) { /* 시작 창의 「지금 재생」 을 누르면 잠깐 멈춤 · 다시 */
    if (!AMBOPEN) {
        if (AMBON) ambPlay();
        return;
    }
    if (AMBPLAYING) {
        mciSendStringW(L"pause jbamb", NULL, 0, NULL);
        AMBPLAYING = 0;
        AMBPAUSED = 1;
    } else {
        mciSendStringW(L"resume jbamb", NULL, 0, NULL);
        AMBPLAYING = 1;
        AMBPAUSED = 0;
    }
    if (hWel) InvalidateRect(hWel, NULL, FALSE);
}

static void ambTitle(wchar_t *o, int n) {
    wcsncpy(o, baseName(AMBPATH), n - 1);
    o[n - 1] = 0;
    wchar_t *d = wcsrchr(o, L'.');
    if (d && d != o) *d = 0;
}

/* 그림 (WIC) → sz × sz 정사각형 (비율 유지 · 가운데 · 투명 여백) BGRA · pm = 알파를 미리 곱함 (그리기용) */
static const GUID G_WICF = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
static const GUID G_IWICF = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
static const GUID G_BGRA = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0f}};
static const GUID G_PBGRA = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x10}};
static const GUID G_PNG = {0x1b7cfaf4, 0x713f, 0x473c, {0xbb, 0xcd, 0x61, 0x37, 0x42, 0x5f, 0xae, 0xaf}};

static unsigned char *wicSquare(const wchar_t *p, int sz, int pm) {
    IWICImagingFactory *f = NULL;
    IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *fr = NULL;
    IWICBitmapScaler *sc = NULL;
    IWICFormatConverter *cv = NULL;
    unsigned char *out = NULL;
    if (FAILED(CoCreateInstance(&G_WICF, NULL, CLSCTX_INPROC_SERVER, &G_IWICF, (void **)&f)) || !f) return NULL;
    UINT W = 0, H = 0;
    if (SUCCEEDED(
            f->lpVtbl->CreateDecoderFromFilename(f, p, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        dec && SUCCEEDED(dec->lpVtbl->GetFrame(dec, 0, &fr)) && fr && SUCCEEDED(fr->lpVtbl->GetSize(fr, &W, &H)) && W &&
        H && W <= 16384 && H <= 16384) {
        int sw = W >= H ? sz : (int)((UINT64)W * sz / H), sh = W >= H ? (int)((UINT64)H * sz / W) : sz;
        if (sw < 1) sw = 1;
        if (sh < 1) sh = 1;
        if (SUCCEEDED(f->lpVtbl->CreateBitmapScaler(f, &sc)) && sc &&
            SUCCEEDED(sc->lpVtbl->Initialize(sc, (IWICBitmapSource *)fr, (UINT)sw, (UINT)sh,
                                             WICBitmapInterpolationModeFant)) &&
            SUCCEEDED(f->lpVtbl->CreateFormatConverter(f, &cv)) && cv &&
            SUCCEEDED(cv->lpVtbl->Initialize(cv, (IWICBitmapSource *)sc, pm ? &G_PBGRA : &G_BGRA,
                                             WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom))) {
            unsigned char *tmp = malloc((size_t)sw * sh * 4);
            if (tmp && SUCCEEDED(cv->lpVtbl->CopyPixels(cv, NULL, (UINT)sw * 4, (UINT)(sw * sh * 4), tmp))) {
                out = calloc((size_t)sz * sz, 4);
                int ox = (sz - sw) / 2, oy = (sz - sh) / 2;
                if (out)
                    for (int y = 0; y < sh; y++)
                        memcpy(out + ((size_t)(oy + y) * sz + ox) * 4, tmp + (size_t)y * sw * 4, (size_t)sw * 4);
            }
            free(tmp);
        }
    }
    if (cv) cv->lpVtbl->Release(cv);
    if (sc) sc->lpVtbl->Release(sc);
    if (fr) fr->lpVtbl->Release(fr);
    if (dec) dec->lpVtbl->Release(dec);
    f->lpVtbl->Release(f);
    return out;
}

static int wicSavePng(const wchar_t *path, const unsigned char *px, int w, int h) {
    IWICImagingFactory *f = NULL;
    IWICStream *st = NULL;
    IWICBitmapEncoder *enc = NULL;
    IWICBitmapFrameEncode *fe = NULL;
    IPropertyBag2 *pb = NULL;
    int ok = 0;
    if (FAILED(CoCreateInstance(&G_WICF, NULL, CLSCTX_INPROC_SERVER, &G_IWICF, (void **)&f)) || !f) return 0;
    WICPixelFormatGUID pf = G_BGRA;
    if (SUCCEEDED(f->lpVtbl->CreateStream(f, &st)) && st &&
        SUCCEEDED(st->lpVtbl->InitializeFromFilename(st, path, GENERIC_WRITE)) &&
        SUCCEEDED(f->lpVtbl->CreateEncoder(f, &G_PNG, NULL, &enc)) && enc &&
        SUCCEEDED(enc->lpVtbl->Initialize(enc, (IStream *)st, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(enc->lpVtbl->CreateNewFrame(enc, &fe, &pb)) && fe && SUCCEEDED(fe->lpVtbl->Initialize(fe, pb)) &&
        SUCCEEDED(fe->lpVtbl->SetSize(fe, (UINT)w, (UINT)h)) && SUCCEEDED(fe->lpVtbl->SetPixelFormat(fe, &pf)) &&
        !memcmp(&pf, &G_BGRA, sizeof pf) &&
        SUCCEEDED(fe->lpVtbl->WritePixels(fe, (UINT)h, (UINT)w * 4, (UINT)(w * h * 4), (BYTE *)px)) &&
        SUCCEEDED(fe->lpVtbl->Commit(fe)) && SUCCEEDED(enc->lpVtbl->Commit(enc)))
        ok = 1;
    if (pb) pb->lpVtbl->Release(pb);
    if (fe) fe->lpVtbl->Release(fe);
    if (enc) enc->lpVtbl->Release(enc);
    if (st) st->lpVtbl->Release(st);
    f->lpVtbl->Release(f);
    return ok;
}

/* .ico: 크기마다 32bpp DIB (+ AND 가면 0) — 윈도우 탐색기 · EXE 리소스 (jdh build exe 가 프로젝트의 icon.ico 를 씀) */
static int icoSave(const wchar_t *path, unsigned char *const *im, const int *sz, int n) {
    size_t tot = 6 + 16 * (size_t)n;
    for (int i = 0; i < n; i++) tot += 40 + (size_t)sz[i] * sz[i] * 4 + (size_t)((sz[i] + 31) / 32 * 4) * sz[i];
    unsigned char *b = calloc(1, tot);
    if (!b) return 0;
    b[2] = 1;
    b[4] = (unsigned char)n;
    size_t off = 6 + 16 * (size_t)n;
    for (int i = 0; i < n; i++) {
        int s = sz[i];
        size_t mask = (size_t)((s + 31) / 32 * 4) * s, bytes = 40 + (size_t)s * s * 4 + mask;
        unsigned char *e = b + 6 + 16 * i;
        e[0] = e[1] = (unsigned char)(s >= 256 ? 0 : s);
        e[4] = 1;
        e[6] = 32;
        memcpy(e + 8, &(DWORD){(DWORD)bytes}, 4);
        memcpy(e + 12, &(DWORD){(DWORD)off}, 4);
        BITMAPINFOHEADER bh;
        ZeroMemory(&bh, sizeof bh);
        bh.biSize = 40;
        bh.biWidth = s;
        bh.biHeight = s * 2;
        bh.biPlanes = 1;
        bh.biBitCount = 32;
        bh.biSizeImage = (DWORD)(bytes - 40);
        memcpy(b + off, &bh, 40);
        /* 아래에서 위로 */
        for (int y = 0; y < s; y++)
            memcpy(b + off + 40 + (size_t)y * s * 4, im[i] + (size_t)(s - 1 - y) * s * 4, (size_t)s * 4);
        off += bytes;
    }
    int ok = writeFileA(path, (const char *)b, (DWORD)tot);
    free(b);
    return ok;
}

/* 그리기용 캐시: 프로젝트 폴더의 icon.png (없으면 icon.ico) → sz × sz DIB (미리 곱한 알파) */
typedef struct {
    wchar_t dir[MAX_PATH];
    int sz;
    FILETIME mt;
    HBITMAP bm;
} IcoC;

static IcoC ICC[16];
static int ICCNEXT;

static HBITMAP projIconBm(const wchar_t *dir, int sz) {
    wchar_t p[MAX_PATH];
    WIN32_FILE_ATTRIBUTE_DATA fa;
    int got = 0;
    for (int k = 0; k < 2 && !got; k++) {
        _snwprintf(p, MAX_PATH, k ? L"%ls\\icon.ico" : L"%ls\\icon.png", dir);
        p[MAX_PATH - 1] = 0;
        got = GetFileAttributesExW(p, GetFileExInfoStandard, &fa) && !(fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    }
    if (!got) return NULL;
    for (int i = 0; i < 16; i++)
        if (ICC[i].bm && ICC[i].sz == sz && !_wcsicmp(ICC[i].dir, dir)) {
            if (!CompareFileTime(&ICC[i].mt, &fa.ftLastWriteTime)) return ICC[i].bm;
            DeleteObject(ICC[i].bm);
            ICC[i].bm = NULL;
        }
    unsigned char *px = wicSquare(p, sz, 1);
    if (!px) return NULL;
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = sz;
    bi.bmiHeader.biHeight = -sz;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void *bits = NULL;
    HBITMAP bm = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (bm && bits) memcpy(bits, px, (size_t)sz * sz * 4);
    free(px);
    if (!bm) return NULL;
    IcoC *c = &ICC[ICCNEXT];
    ICCNEXT = (ICCNEXT + 1) % 16;
    if (c->bm) DeleteObject(c->bm);
    wcsncpy(c->dir, dir, MAX_PATH - 1);
    c->dir[MAX_PATH - 1] = 0;
    c->sz = sz;
    c->mt = fa.ftLastWriteTime;
    c->bm = bm;
    return bm;
}

static int projIconDraw(HDC dc, const wchar_t *dir, int x, int y, int sz) { /* 1 = 그림 · 0 = 없음 (머리글자로) */
    if (!dir || !dir[0]) return 0;
    HBITMAP bm = projIconBm(dir, sz);
    if (!bm) return 0;
    HDC m = CreateCompatibleDC(dc);
    HGDIOBJ o = SelectObject(m, bm);
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    GdiAlphaBlend(dc, x, y, sz, sz, m, 0, 0, sz, sz, bf);
    SelectObject(m, o);
    DeleteDC(m);
    return 1;
}

/* 아이콘 바꾸기: 고른 그림 → 프로젝트의 icon.png (256 · APK · HTML 파비콘 · Dev. 표시) + icon.ico (256 · 48 · 32 · 16
 * · EXE) */
static int projIconMake(const wchar_t *dir, const wchar_t *src) {
    static const int SZ[4] = {256, 48, 32, 16};
    unsigned char *im[4] = {0};
    int ok = 1;
    for (int i = 0; i < 4; i++)
        if (!(im[i] = wicSquare(src, SZ[i], 0))) ok = 0;
    wchar_t p[MAX_PATH];
    if (ok) {
        _snwprintf(p, MAX_PATH, L"%ls\\icon.png", dir);
        p[MAX_PATH - 1] = 0;
        ok = wicSavePng(p, im[0], 256, 256);
    }
    if (ok) {
        _snwprintf(p, MAX_PATH, L"%ls\\icon.ico", dir);
        p[MAX_PATH - 1] = 0;
        ok = icoSave(p, im, SZ, 4);
    }
    for (int i = 0; i < 4; i++) free(im[i]);
    return ok;
}

static void cmdProjIcon(const wchar_t *dir) {
    if (!dir || !dir[0]) return;
    wchar_t f[MAX_PATH] = L"", flt[160];
    _snwprintf(flt, 160, L"%ls%lc*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.ico%lc", T(S_PICON_PICK), 0, 0);
    flt[159] = 0;
    OPENFILENAMEW of;
    ZeroMemory(&of, sizeof of);
    of.lStructSize = sizeof of;
    of.hwndOwner = hMain;
    of.lpstrFilter = flt;
    of.lpstrFile = f;
    of.nMaxFile = MAX_PATH;
    of.lpstrInitialDir = dir;
    of.lpstrTitle = T(S_PICON);
    of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&of)) return;
    if (projIconMake(dir, f)) {
        logLine(L"%ls", T(S_PICON_SET));
        status(L"%ls", T(S_PICON_SET));
        if (PROJ[0] && !_wcsicmp(dir, PROJ)) treeReload();
    } else msgf(MB_ICONERROR, T(S_PICON_FAIL), f);
    InvalidateRect(hMain, NULL, TRUE);
    if (hWel) InvalidateRect(hWel, NULL, FALSE);
}

/* 닫은 탭 (파일 → 닫은 탭 다시 열기 · Ctrl+Shift+T) */
static wchar_t CLOSED[16][MAX_PATH];
static int NCLOSED;

static void closedPush(int i) {
    if (DOCS[i].kind == 3 || DOCS[i].ro) return;
    if (NCLOSED == 16) {
        memmove(CLOSED, CLOSED + 1, sizeof CLOSED[0] * 15);
        NCLOSED--;
    }
    wcscpy(CLOSED[NCLOSED++], DOCS[i].path);
}

static void closeDoc(int i) {
    if (i < 0 || i >= NDOCS) return;
    if (i == CURD) docStash();
    if (!askSaveDoc(i)) return;
    if (RUNTAB[0] && !_wcsicmp(DOCS[i].path, RUNTAB)) cmdStop(); /* 실행 창을 닫음 = 게임도 끔 */
    closedPush(i);
    free(DOCS[i].text);
    memmove(DOCS + i, DOCS + i + 1, sizeof(Doc) * (NDOCS - i - 1));
    NDOCS--;
    int nx = CURD == i ? (i < NDOCS ? i : NDOCS - 1) : CURD > i ? CURD - 1 : CURD;
    CURD = -1;
    docShow(nx);
}

static void closeAll(void) {
    if (RUNTAB[0]) cmdStop();
    for (int i = 0; i < NDOCS; i++) free(DOCS[i].text);
    NDOCS = 0;
    CURD = -1;
    docShow(-1);
}

static int findDoc(const wchar_t *p) {
    for (int i = 0; i < NDOCS; i++)
        if (!_wcsicmp(DOCS[i].path, p)) return i;
    return -1;
}

static int openFile0(const wchar_t *p, int ro);

/* .jbx (사용자 라이브러리 묶음 "JBLX") → 읽기 전용 설명서 (마크다운): 안내 한 줄 → lore.md (설명서 본문 · jdh lib
 *   build 가 폴더의 lore.md 를 doc/lore.md 로 넣음)
   → doc/ 의 다른 장 (.md 는 그대로 · 그 밖은 ``` 안에) → 맨 끝에 선언 jdl.json (```json) */
static void jbxCat(char **o, size_t *n, size_t *cap, const char *s, size_t k) {
    if (*n + k + 1 > *cap) {
        *cap = (*n + k + 1) * 2;
        *o = realloc(*o, *cap);
    }
    memcpy(*o + *n, s, k);
    *n += k;
    (*o)[*n] = 0;
}

static char *jbxDocA(const wchar_t *path, const char *b, DWORD len) {
    const unsigned char *u = (const unsigned char *)b;
    if (len < 8 || memcmp(b, "JBLX", 4)) return NULL;
#define JBX32(q) ((DWORD)(q)[0] | ((DWORD)(q)[1] << 8) | ((DWORD)(q)[2] << 16) | ((DWORD)(q)[3] << 24))
#define CATS(s_) jbxCat(&out, &on, &cap, (s_), strlen(s_))
    DWORD cnt = JBX32(u + 4);
    if (cnt > 4096) return NULL;
    char *out = NULL;
    size_t on = 0, cap = 0;
    char h[MAX_PATH * 3 + 128];
    int lore = 0;
    wchar_t hw[MAX_PATH + 96];
    _snwprintf(hw, MAX_PATH + 96, T(S_JBXDOC), baseName(path));
    hw[MAX_PATH + 95] = 0;
    WideCharToMultiByte(CP_UTF8, 0, hw, -1, h, sizeof h, NULL, NULL);
    CATS(h);
    CATS("\n");
    for (int pass = 0; pass < 3; pass++) { /* 0 = doc/lore.md · 1 = 나머지 doc/ · 2 = jdl.json */
        DWORD q = 8;
        for (DWORD i = 0; i < cnt; i++) {
            if (q + 4 > len) return free(out), NULL;
            DWORD nl = JBX32(u + q);
            if (nl > 1024 || q + 4 + nl + 4 > len) return free(out), NULL;
            const char *nm = b + q + 4;
            DWORD sz = JBX32(u + q + 4 + nl);
            const char *d = b + q + 8 + nl;
            if (sz > len - (q + 8 + nl)) return free(out), NULL;
            q += 8 + nl + sz;
            int isJdl = nl == 8 && !memcmp(nm, "jdl.json", 8), isLore = nl == 11 && !memcmp(nm, "doc/lore.md", 11),
                isDoc = nl > 4 && !memcmp(nm, "doc/", 4);
            if (!(pass == 0 ? isLore : pass == 1 ? isDoc && !isLore : isJdl)) continue;
            int md = nl > 3 && !memcmp(nm + nl - 3, ".md", 3);
            if (pass == 0) {
                lore = 1;
                CATS("\n");
            } else {
                int sl = _snprintf(h, sizeof h, "\n---\n\n## %.*s\n\n", (int)nl, nm);
                if (sl > 0) jbxCat(&out, &on, &cap, h, (size_t)sl);
                if (!md) CATS(isJdl ? "```json\n" : "```\n");
            }
            jbxCat(&out, &on, &cap, d, sz);
            if (sz && d[sz - 1] != '\n') CATS("\n");
            if (pass > 0 && !md) CATS("```\n");
        }
        if (pass == 0 && !lore) CATS("\n_(lore.md 없음)_\n");
    }
#undef CATS
#undef JBX32
    return out;
}

/* 새 탭이면 플러그인에 알림 */
static int openFile(const wchar_t *p, int ro) {
    int n0 = NDOCS;
    int k = openFile0(p, ro);
    if (k >= 0 && NDOCS > n0) plFire(JDH_EV_OPEN, p);
    return k;
}

static int openFile0(const wchar_t *p, int ro) {
    int k = findDoc(p);
    if (k >= 0) {
        if (k != CURD) {
            docStash();
            docShow(k);
        }
        return k;
    }
    int kind = mediaKind(p);
    char *b = NULL;
    DWORD n = 0;
    int enc = EN_U8;
    if (!kind) { /* 이름이 아니라 내용으로: 글자 파일이면 무엇이든 */
        WIN32_FILE_ATTRIBUTE_DATA fa;
        int big =
            GetFileAttributesExW(p, GetFileExInfoStandard, &fa) && (fa.nFileSizeHigh || fa.nFileSizeLow > 32u << 20);
        if (!big) {
            b = readFileA(p, &n);
            if (!b) {
                msgf(MB_ICONERROR, T(S_FAILFILE), p);
                return -1;
            }
            if (!extIs(p, L".jbx")) enc = fileEnc((unsigned char *)b, n);
        }
        if (big || enc < 0) {
            free(b);
            wchar_t m[MAX_PATH + 96];
            _snwprintf(m, MAX_PATH + 96, T(big ? S_TOOBIG : S_BINARY), baseName(p));
            m[MAX_PATH + 95] = 0;
            status(L"%ls", m);
            return -1;
        }
    }
    if (NDOCS >= MAXDOC) closeDoc(0);
    if (kind) { /* 그림 · 소리: 글자 없이 읽기 전용 탭 */
        docStash();
        Doc *d = &DOCS[NDOCS];
        ZeroMemory(d, sizeof *d);
        wcsncpy(d->path, p, MAX_PATH - 1);
        d->ro = 1;
        d->kind = kind;
        NDOCS++;
        tabLabel(NDOCS - 1);
        docShow(NDOCS - 1);
        return NDOCS - 1;
    }
    if (extIs(p, L".jbx")) {
        char *t = jbxDocA(p, b, n);
        free(b);
        if (!t) {
            msgf(MB_ICONERROR, T(S_FAILFILE), p);
            return -1;
        }
        b = t;
        n = (DWORD)strlen(t);
        ro = 1;
    }
    docStash();
    Doc *d = &DOCS[NDOCS];
    ZeroMemory(d, sizeof *d);
    wcsncpy(d->path, p, MAX_PATH - 1);
    d->text = fileToEdit(b, n, enc);
    d->enc = (char)enc;
    d->crlf = (char)fileCrlf(b, n, enc);
    d->ro = ro;
    free(b);
    NDOCS++;
    tabLabel(NDOCS - 1);
    docShow(NDOCS - 1);
    return NDOCS - 1;
}

static void gotoLine(int line) { /* 1 부터 */
    int c = (int)SendMessageW(hEdit, EM_LINEINDEX, line > 0 ? line - 1 : 0, 0);
    if (c < 0) return;
    int e = c + (int)SendMessageW(hEdit, EM_LINELENGTH, c, 0);
    CHARRANGE cr = {c, e};
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(hEdit, EM_SCROLLCARET, 0, 0);
    SetFocus(hEdit);
}
