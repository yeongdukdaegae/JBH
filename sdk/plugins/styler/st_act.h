/* st_act.h — 옮기기 · 찾기 · 표시 설정
 * styler.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------------------------------------------------------------- 다시 짓기 · 입력 */
static void clampTop(void) { /* 세로 · 가로 (그림이 창보다 작으면: 프로젝트 = 가운데 · 코드 = 왼쪽 위) */
    int vh = viewH(), vw = viewW(), ch = contH(), cw = contW();
    if (ch <= vh) TOP = MODE == 1 ? -(vh - ch) / 2 : 0;
    else {
        if (TOP > ch - vh) TOP = ch - vh;
        if (TOP < 0) TOP = 0;
    }
    if (cw <= vw) LEFT = MODE == 1 ? -(vw - cw) / 2 : 0;
    else {
        if (LEFT > cw - vw) LEFT = cw - vw;
        if (LEFT < 0) LEFT = 0;
    }
}

static void centerMain(void) { /* main (프로젝트) 을 가운데로 · 코드는 맨 위 */
    if (MODE == 1 && MAINN >= 0 && MAINN < NN && N[MAINN].y > -50000) {
        LEFT = (int)((N[MAINN].x + N[MAINN].w / 2) * Z) - viewW() / 2;
        TOP = (int)((N[MAINN].y + N[MAINN].h / 2) * Z) - viewH() / 2;
    } else {
        LEFT = 0;
        TOP = 0;
    }
    clampTop();
}

static void zoomAt(float nz, int mx, int my) { /* 마우스 자리 (창 좌표 · 그림 칸 안) 가 그대로 있게 */
    if (nz < 0.25f) nz = 0.25f;
    if (nz > 3.0f) nz = 3.0f;
    if (nz == Z) return;
    my -= S(64);
    float cx = (mx + LEFT) / Z, cy = (my + TOP) / Z;
    Z = nz;
    LEFT = (int)(cx * Z) - mx;
    TOP = (int)(cy * Z) - my;
    clampTop();
}

static int hidIs(const wchar_t *k) {
    for (int i = 0; i < NHID[MODE]; i++)
        if (!wcscmp(HID[MODE][i], k)) return 1;
    return 0;
}

static void hidSet(const wchar_t *k, int on) {
    for (int i = 0; i < NHID[MODE]; i++)
        if (!wcscmp(HID[MODE][i], k)) {
            if (!on) {
                free(HID[MODE][i]);
                HID[MODE][i] = HID[MODE][--NHID[MODE]];
            }
            return;
        }
    if (on && NHID[MODE] < 256) {
        wchar_t *d = jpWdup(k);
        if (d) HID[MODE][NHID[MODE]++] = d;
    }
}

static int hasI(const wchar_t *s, const wchar_t *w) {
    size_t n = wcslen(w);
    if (!n) return 1;
    for (; *s; s++)
        if (!jpNicmp(s, w, n)) return 1;
    return 0;
}

static void applyFilter(
    void) { /* 지은 그림에서 숨긴 노드 · 검색에 안 맞는 노드를 뺌 (ALL 에는 모두 남김 — 표시 칸 목록) */
    static int map[MAXN];
    int m = 0, runk = 0, mainN = MODE == 1 && NN ? N[0].lane : -1;
    NALL = 0;
    ALL = grow(ALL, &CAPALL, NN, MAXN, sizeof *ALL);
    for (int i = 0; i < NN && i < CAPALL; i++) {
        AllItem *a = &ALL[NALL++];
        if (MODE == 1) {
            wcsncpy(a->key, N[i].path, MAX_PATH - 1);
            a->key[MAX_PATH - 1] = 0;
            if (N[i].sig[0]) swprintf(a->label, 160, L"%ls" JP_SEPS L"%ls", N[i].sig, N[i].name);
            else wcsncpy(a->label, N[i].name, 159);
        } else {
            if (N[i].kind == K_RUN) {
                swprintf(a->key, MAX_PATH, L"%ls|run#%d", hFileW(), runk++);
                swprintf(a->label, 160, L"run  (%d)", N[i].line + 1);
            } else {
                swprintf(a->key, MAX_PATH, L"%ls|%d:%ls", hFileW(), N[i].kind, N[i].name);
                swprintf(a->label, 160, L"%ls %ls", N[i].kind == K_CLASS ? L"class" : L"func", N[i].name);
            }
            a->key[MAX_PATH - 1] = 0;
        }
        a->label[159] = 0;
        a->hidden = hidIs(a->key);
    }
    static unsigned char fr[MAXN];
    int fi = -1; /* 우클릭한 노드 + 바로 이어진 노드 (연결 · Use) */
    if (FOC[MODE][0])
        for (int i = 0; i < NN; i++)
            if (!wcscmp(ALL[i].key, FOC[MODE])) {
                fi = i;
                break;
            }
    if (fi >= 0) {
        memset(fr, 0, NN);
        fr[fi] = 1;
        for (int e = 0; e < NE; e++) {
            if (E[e].a == fi) fr[E[e].b] = 1;
            else if (E[e].b == fi) fr[E[e].a] = 1;
        }
        for (int e = 0; e < NUE; e++) {
            if (UE[e].a == fi) fr[UE[e].b] = 1;
            else if (UE[e].b == fi) fr[UE[e].a] = 1;
        }
    }
    for (int i = 0; i < NN; i++) {
        AllItem *a = &ALL[i];
        int keep = !a->hidden && hasI(a->label, FILTER); /* 우클릭은 거르지 않음 — 흐리게만 (focDim) */
        if (keep) NKEY[m] = a->key;
        map[i] = keep ? m : -1;
        if (keep) {
            if (m != i) N[m] = N[i];
            m++;
        }
    }
    FOCI = fi >= 0 ? map[fi] : -1;
    if (FOCI >= 0)
        for (int i = 0; i < NN; i++)
            if (map[i] >= 0) FON[map[i]] = fr[i];
    if (m == NN) return;
    int k = 0;
    for (int e = 0; e < NE; e++) {
        int a = map[E[e].a], b = map[E[e].b];
        if (a >= 0 && b >= 0) {
            E[k] = E[e];
            E[k].a = a;
            E[k].b = b;
            k++;
        }
    }
    NE = k;
    k = 0;
    for (int e = 0; e < NUE; e++) {
        int a = map[UE[e].a], b = map[UE[e].b];
        if (a >= 0 && b >= 0) {
            UE[k].a = a;
            UE[k].b = b;
            k++;
        }
    }
    NUE = k;
    NN = m;
    if (MODE == 1 && NN) N[0].lane = mainN >= 0 ? map[mainN] : -1;
}

static void hlCompute(void) { /* 우클릭한 라이브러리를 쓰는 노드 */
    memset(HLN, 0, sizeof HLN);
    HLON = 0;
    if (!LIBHL[0] || LIBHLM != MODE) return;
    if (MODE == 1) {
        int L = -1;
        for (int i = 0; i < NN; i++)
            if (!jpIcmp(N[i].path, LIBHL)) L = i;
        if (L < 0) return;
        HLON = 1;
        HLN[L] = 2;
        for (int e = 0; e < NUE; e++)
            if (UE[e].b == L) HLN[UE[e].a] = 1;
        return;
    }
    wchar_t *t = hTextW();
    if (!t) return;
    wchar_t **Ls = lineBuf(t);
    int n = splitLines(t, Ls, LCAP);
    size_t al = wcslen(LIBHL);
    static wchar_t c[1024];
    int py = langOf(hFileW()) == 2;
    HLON = 1;
    for (int i = 0; i < NN; i++)
        for (int k = N[i].line; k <= N[i].end && k < n && !HLN[i]; k++) {
            codeOnly(Ls[k], c, 1024, py);
            for (const wchar_t *q = c; (q = wcsstr(q, LIBHL)); q += al)
                if ((q == c || (!isId(q[-1]) && q[-1] != L'.')) && q[al] == L'.') {
                    HLN[i] = 1;
                    break;
                }
        }
    free(t);
}

static int INDRAW;

static void redraw(void) {
    if (!INDRAW) H->cvRedraw(SIDE);
}

static void rebuild(void) {
    if (!VWW) return;
    HOV = -1;
    FIND = -1;
    memset(REL, 0, sizeof REL);
    optRead();
    /* 숨김 · 검색 · 변수 줄과 상관없이 전부로 배치한 뒤 거름 */
    if (MODE == 0) {
        buildCode();
        applyFilter();
        placeCode(VWW - SBW);
    } else {
        buildProject();
        placeProject(VWW - SBW);
        applyFilter();
        MAINN = NN ? N[0].lane : -1;
        if (!O_VAR) {
            int m = 0;
            for (int e = 0; e < NE; e++)
                if (E[e].kind != 4) E[m++] = E[e];
            NE = m;
        }
    }
    hlCompute();
    if (CENTER) {
        CENTER = 0;
        centerMain();
    } else clampTop();
    redraw();
}

static unsigned long textSum(void) {
    char *t = H->uText();
    unsigned long h = 5381;
    if (t) {
        for (const unsigned char *p = (const unsigned char *)t; *p; p++) h = h * 33 + *p;
        H->free(t);
    }
    for (const unsigned char *p = (const unsigned char *)H->uFile(); *p; p++) h = h * 33 + *p;
    return h;
}

/* 창 좌표 → 그림 좌표 */
static int hitNode(int x0, int y0) {
    int x = (int)((x0 + LEFT) / Z), y = (int)((y0 - S(64) + TOP) / Z);
    if (MODE == 0)
        for (int i = 0; i < NLIB; i++)
            if (inR(&CHIP[i], x, y)) return -2 - i; /* Use 이름표 */
    /* 바깥 파일 경로 (밑줄) */
    if (MODE == 0)
        for (int i = 0; i < NR; i++)
            if (R[i].ext >= 0 && inR(&R[i].xr, x, y)) return -100000 - i;
    for (int i = 0; i < NN; i++)
        if (N[i].y > -50000 && x >= N[i].x && x < N[i].x + N[i].w && y >= N[i].y && y < N[i].y + N[i].h) return i;
    return -1;
}

static void goLine(
    int ln) { /* 지금 글에서 그 줄의 처음으로 (글이 바뀌었을 수 있어 UTF-8 글에서 다시 셈 · 위치 = 바이트) */
    char *t = H->uText();
    if (!t || ln < 0) {
        if (t) H->free(t);
        return;
    }
    int b = 0, l = 0;
    for (; t[b] && l < ln; b++)
        if (t[b] == '\n') l++;
    H->free(t);
    H->uSelect(b, b);
}

/* 프로젝트에서 Lib id <id> 인 .jbl 찾기 */
static int libFind(const wchar_t *nm, const wchar_t *full, int isDir, void *ud) {
    wchar_t **st = ud;
    const wchar_t *id = st[0];
    wchar_t *out = st[1];
    if (out[0]) return 0;
    if (nm[0] == L'.') return 1;
    if (isDir) {
        if (jpIcmp(nm, L"build") && jpIcmp(nm, L"node_modules")) jpDirEach(full, libFind, ud);
        return !out[0];
    }
    size_t L = wcslen(nm);
    if (L < 4 || jpIcmp(nm + L - 4, L".jbl")) return 1;
    wchar_t *t = jpReadW(full);
    if (!t) return 1;
    wchar_t **Ls = lineBuf(t);
    int n = splitLines(t, Ls, LCAP);
    static wchar_t c[1024];
    for (int k = 0; k < n && !out[0]; k++) {
        codeOnly(Ls[k], c, 1024, 0);
        const wchar_t *p = skipWs(c);
        if (!startsW(p, L"Lib")) continue;
        p = skipWs(p + 3);
        if (!startsW(p, L"id")) continue;
        p = skipWs(p + 2);
        size_t m = wcslen(id);
        if (!wcsncmp(p, id, m) && !isId(p[m])) wcscpy(out, full);
    }
    free(t);
    return !out[0];
}

/* Use 이름표 → 그 라이브러리 파일 (프로젝트 안의 .jbl · Use c / python 의 파일) · 내장 라이브러리는 상태 줄에 알림 */
static void libOpen(int i) {
    const wchar_t *pr = hProjW();
    if (!pr[0]) return;
    wchar_t out[MAX_PATH] = L"";
    if (LIBP[i][0]) {
        wchar_t t[MAX_PATH];
        swprintf(t, MAX_PATH, L"%ls" JP_SEPS L"%ls", pr, LIBP[i]);
        jpNorm(t, out);
    } else {
        const wchar_t *st[2] = {LIBS[i], out};
        jpDirEach(pr, libFind, (void *)st);
    }
    if (out[0] && jpExists(out)) hOpenW(out);
    else {
        wchar_t m[160];
        swprintf(m, 160, T(L"BUILTIN"), LIBS[i]);
        hStatusW(m);
    }
}

static void extOpen(int ri) { /* 바깥 파일 경로 (밑줄) → 그 파일을 엶 · 없는 파일은 상태 줄에 알림 */
    if (ri < 0 || ri >= NR || R[ri].ext < 0) return;
    int e = R[ri].ext;
    if (EXTP[e][0]) {
        hOpenW(EXTP[e]);
        return;
    }
    wchar_t m[200];
    swprintf(m, 200, T(L"NO_FILE"), EXTN[e]);
    m[199] = 0;
    hStatusW(m);
}

static void showAll(void) { /* 숨김 · 이름 거르기 · 우클릭 (관련 노드만 · 라이브러리 강조) 을 모두 풂 */
    for (int i = 0; i < NHID[MODE]; i++) free(HID[MODE][i]);
    NHID[MODE] = 0;
    FILTER[0] = 0;
    FOC[MODE][0] = 0;
    if (LIBHLM == MODE) {
        LIBHL[0] = 0;
        LIBHLM = -1;
    }
    rebuild();
    hStatusW(T(L"SHOWN_ALL"));
}

static void findNode(int next) { /* 머리 줄 검색: 이름에 글이 들어 있는 노드를 가운데로 (next = 다음 것) */
    int n = NN;
    if (!SQ[0]) {
        FIND = -1;
        redraw();
        return;
    }
    for (int t = 0; t < n; t++) {
        int i = (FIND >= 0 && next ? FIND + 1 + t : t) % n;
        if (N[i].y > -50000 && hasI(N[i].name, SQ)) {
            FIND = i;
            LEFT = (int)((N[i].x + N[i].w / 2) * Z) - viewW() / 2;
            TOP = (int)((N[i].y + N[i].h / 2) * Z) - viewH() / 2;
            clampTop();
            redraw();
            return;
        }
    }
    FIND = -1;
    redraw();
    {
        wchar_t m[200];
        swprintf(m, 200, T(NALL > NN ? L"FIND_NONE_HID" : L"FIND_NONE"), SQ);
        m[199] = 0;
        hStatusW(m);
    }
}

static void askFind(const char *t, void *ud) {
    (void)ud;
    if (!t) return;
    wchar_t *w = jpU2W(t);
    int same = w && !wcscmp(w, SQ);
    if (w) {
        wcsncpy(SQ, w, 63);
        SQ[63] = 0;
        free(w);
    }
    findNode(same);
}

static void askFilter(const char *t, void *ud) {
    (void)ud;
    if (!t) return;
    wchar_t *w = jpU2W(t);
    if (w) {
        wcsncpy(FILTER, w, 63);
        FILTER[63] = 0;
        free(w);
    }
    CENTER = 1;
    OPTTOP = 0;
    rebuild();
}

/* ---------------------------------------------------------------- 표시 칸 (검색 · 숨기기 · 사이드바 안에 겹쳐 그림) */
static int optRowH(void) { return S(24); }

static void drawOpt(int W, int Hh) {
    int w = S(320), x = W - w - S(8), y = S(64) + S(4), h = Hh - y - S(8);
    if (x < S(4)) {
        x = S(4);
        w = W - S(12);
    }
    if (h > S(460)) h = S(460);
    rset(&OPTR, x, y, x + w, y + h);
    Col bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), ln = C(JDH_C_LINE), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM);
    box(x, y, w, h, pn, C(JDH_C_ACCENT), S(8));
    text(FB, tx, x + S(12), y + S(6), w - S(24), S(22), T(MODE == 0 ? L"VIEW_TITLE_CODE" : L"VIEW_TITLE_PROJ"),
         TV | TE);
    int m = S(10), fy = y + S(32);
    rset(&OPTFIELD, x + m, fy, x + w - m, fy + S(26));
    box(x + m, fy, w - 2 * m, S(26), bg, ln, S(5));
    text(FN, FILTER[0] ? tx : dm, x + m + S(8), fy, w - 2 * m - S(16), S(26), FILTER[0] ? FILTER : T(L"SEARCH"),
         TV | TE);
    int ly = fy + S(34), hintH = S(34), bh = S(28), lh = h - (ly - y) - bh - hintH - S(14), rh = optRowH(),
        rows = lh / rh;
    if (rows < 1) rows = 1;
    int k = 0, shown = 0;
    H->cvClip(CV, x + m, ly, w - 2 * m, rows * rh);
    for (int i = 0; i < NALL; i++) {
        if (!hasI(ALL[i].label, FILTER)) continue;
        if (k++ < OPTTOP) continue;
        if (shown >= rows) break;
        int ry = ly + shown * rh, on = !ALL[i].hidden, bx = x + m + S(6), by = ry + (rh - S(14)) / 2;
        box(bx, by, S(14), S(14), on ? C(JDH_C_ACCENT) : bg, on ? C(JDH_C_ACCENT) : dm, S(3));
        if (on) {
            line(bx + S(3), by + S(7), bx + S(6), by + S(10), bg, LS_SOLID, 2);
            line(bx + S(6), by + S(10), bx + S(11), by + S(4), bg, LS_SOLID, 2);
        }
        text(FN, on ? tx : dm, bx + S(22), ry, w - 2 * m - S(34), rh, ALL[i].label, TV | TE);
        shown++;
    }
    H->cvClip(CV, 0, 0, -1, -1);
    int by = ly + rows * rh + S(6);
    rset(&OPTALL, x + m, by, x + m + S(120), by + bh);
    box(x + m, by, S(120), bh, bg, ln, S(5));
    text(FN, tx, x + m, by, S(120), bh, T(L"SHOW_ALL"), TC | TV);
    text(FS, dm, x + m, by + bh + S(4), w - 2 * m, hintH, T(L"VIEW_HINT"), TWB);
}

static int optClick(int x, int y) { /* 표시 칸 안을 누름 → 1 */
    if (!inR(&OPTR, x, y)) return 0;
    if (inR(&OPTFIELD, x, y)) {
        char *u = jpW2U(FILTER);
        char *tt = jpW2U(T(L"SEARCH"));
        H->uAsk(tt, u, askFilter, NULL);
        free(u);
        free(tt);
        return 1;
    }
    if (inR(&OPTALL, x, y)) {
        showAll();
        return 1;
    }
    int ly = OPTFIELD.bottom + S(8), rh = optRowH();
    if (y < ly || y >= OPTALL.top - S(6)) return 1;
    int want = OPTTOP + (y - ly) / rh, k = 0;
    for (int i = 0; i < NALL; i++) {
        if (!hasI(ALL[i].label, FILTER)) continue;
        if (k++ == want) {
            hidSet(ALL[i].key, !ALL[i].hidden);
            rebuild();
            break;
        }
    }
    return 1;
}

/* ---------------------------------------------------------------- 그리기 · 입력 (Dev. 가 부름) */
static void onDraw(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud;
    INDRAW = 1;
    if (w != VWW || h != VHH) {
        VWW = w;
        VHH = h;
        CV = cv;
        rebuild();
    }
    paintView(cv, w, h);
    CV = NULL;
    INDRAW = 0;
}
