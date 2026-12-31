/* st_build.h — 코드와 프로젝트 → 노드
 * styler.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void buildCode(void) {
    stEnsure();
    NN = NR = NE = NLIB = NUE = NEXT_ = 0;
    HEAD[0] = NOTE[0] = 0;
    const wchar_t *path = hFileW();
    int lang = langOf(path);
    if (!path[0]) {
        wcscpy(NOTE, T(L"NO_TAB"));
        return;
    }
    {
        const wchar_t *b = wcsrchr(path, JP_SEP);
        wcsncpy(HEAD, b ? b + 1 : path, 159);
    }
    if (lang < 0) {
        wcscpy(NOTE, T(L"NO_KIND"));
        return;
    }
    wchar_t *t = hTextW();
    if (!t) return;
    wchar_t **L = lineBuf(t);
    int n = splitLines(t, L, LCAP);
    static wchar_t c[1024], name[64], sig[160], fl[96];
    int cur = -1, depth = 0, bodyDepth = 0, pyInd = -1, blockCom = 0;
    /* goTo(숫자) 가 가리키는 줄 — 흐름 줄이 아니어도 카드에 보임 (화살표 끝) */
    static unsigned char GT[20000];
    memset(GT, 0, n);
    if (lang == 0)
        for (int i = 0; i < n; i++) {
            codeOnly(L[i], c, 1024, 0);
            const wchar_t *g = callAt(c, L"goTo");
            if (g) {
                g = skipWs(g + 1);
                int v = 0;
                if (iswdigit(*g)) {
                    while (iswdigit(*g)) v = v * 10 + (*g++ - L'0');
                    if (v >= 1 && v <= n) GT[v - 1] = 1;
                }
            }
        }
    for (int i = 0; i < n; i++) {
        /* 여러 줄 주석은 건너뜀 (JB · C 계열) */
        const wchar_t *s = L[i];
        if (lang != 2) {
            if (blockCom) {
                const wchar_t *e = wcsstr(s, L"*/");
                if (!e) continue;
                s = e + 2;
                blockCom = 0;
            }
            const wchar_t *b = wcsstr(s, L"/*");
            if (b && !wcsstr(b, L"*/")) {
                static wchar_t cut[1024];
                int k = (int)(b - s);
                if (k > 1023) k = 1023;
                wcsncpy(cut, s, k);
                cut[k] = 0;
                s = cut;
                blockCom = 1;
            }
        }
        codeOnly(s, c, 1024, lang == 2);
        const wchar_t *p = skipWs(c);
        if (!*p) continue;
        if (lang == 0 && isUse(p) && NLIB < 24) { /* Use 라이브러리 call 별칭; · Use c "x.c" call 별칭; */
            const wchar_t *q = skipWs(p + 3);
            wchar_t lb[48];
            int k = 0;
            LIBP[NLIB][0] = 0;
            if (*q == L'"' || startsW(q, L"c") || startsW(q, L"cpp") || startsW(q, L"python")) {
                wchar_t qp[MAX_PATH];
                if (quoted(s, qp, MAX_PATH)) {
                    const wchar_t *bn = wcsrchr(qp, L'/');
                    wcsncpy(lb, bn ? bn + 1 : qp, 47);
                    lb[47] = 0;
                    wcscpy(LIBP[NLIB], qp);
                    k = 1;
                }
            }
            if (!k) {
                while (isId(q[k]) && k < 47) {
                    lb[k] = q[k];
                    k++;
                }
                lb[k] = 0;
            }
            if (k) {
                wcscpy(LIBS[NLIB], lb);
                LIBA[NLIB][0] = 0;
                const wchar_t *cl = wcsstr(c, L" call ");
                if (cl) {
                    cl = skipWs(cl + 6);
                    int m = 0;
                    while (isId(cl[m]) && m < 47) {
                        LIBA[NLIB][m] = cl[m];
                        m++;
                    }
                    LIBA[NLIB][m] = 0;
                }
                NLIB++;
            }
            continue;
        }
        if (lang == 0 && startsW(p, L"Lib") && !HEAD[0]) continue;
        int k = cur < 0 || lang == 2 || N[cur].kind == K_CLASS ? funcAt(c, name, sig, lang) : 0;
        if (k) {
            if (lang == 2 && cur >= 0 && indentOf(L[i]) > pyInd &&
                N[cur].kind == K_CLASS) { /* 클래스 안의 메서드 — 따로 카드 */
            }
            cur = nodeAdd(k - 1, i, name, sig);
            depth = 0;
            bodyDepth = 0;
            pyInd = indentOf(L[i]);
            if (lang != 2) {
                for (const wchar_t *q = c; *q; q++) {
                    if (*q == L'{') depth++;
                    else if (*q == L'}') depth--;
                }
                if (depth <= 0 && !wcschr(c, L'{')) depth = 0;
                bodyDepth = depth;
                if (!wcschr(c, L'{')) bodyDepth = -1;
            }
            continue;
        }
        if (cur < 0) continue;
        if (lang == 2) {
            int ind = indentOf(L[i]);
            if (ind <= pyInd) {
                N[cur].end = i - 1;
                cur = -1;
                i--;
                continue;
            }
            if (flowAt(c, fl, 2)) {
                static wchar_t cs[1024];
                KEEPSTR = 1;
                codeOnly(L[i], cs, 1024, 1);
                KEEPSTR = 0;
                flowAt(cs, fl, 2);
                rowAdd(cur, i, (ind - pyInd) / 4 - 1 < 0 ? 0 : (ind - pyInd) / 4 - 1, fl);
            }
            N[cur].end = i;
            continue;
        }
        if (bodyDepth < 0) {
            if (wcschr(c, L'{')) {
                bodyDepth = 0;
                depth = 0;
            } else continue;
        } /* 여는 { 가 다음 줄에 */
        int d0 = depth;
        int opens = 0, closes = 0;
        for (const wchar_t *q = c; *q; q++) {
            if (*q == L'{') opens++;
            else if (*q == L'}') closes++;
        }
        int lead = *p == L'}';
        if (flowAt(c, fl, lang)) {
            static wchar_t cs[1024];
            KEEPSTR = 1;
            codeOnly(s, cs, 1024, 0);
            KEEPSTR = 0;
            flowAt(cs, fl, lang);
            rowAdd(cur, i, (lead ? d0 - 1 : d0) - 1 < 0 ? 0 : (lead ? d0 - 1 : d0) - 1, fl);
        } else if (lang == 0 && GT[i]) {
            static wchar_t cs[1024];
            KEEPSTR = 1;
            codeOnly(s, cs, 1024, 0);
            KEEPSTR = 0;
            trimTo(fl, skipWs(cs), 90);
            size_t L2 = wcslen(fl);
            if (L2 && fl[L2 - 1] == L';') fl[L2 - 1] = 0;
            rowAdd(cur, i, (lead ? d0 - 1 : d0) - 1 < 0 ? 0 : (lead ? d0 - 1 : d0) - 1, fl);
        }
        depth += opens - closes;
        N[cur].end = i;
        if (depth <= 0 && (opens || closes)) {
            if (N[cur].kind == K_CLASS) {
            }
            cur = -1;
        }
    }
    if (cur >= 0) N[cur].end = n - 1;
    /* goTo 화살표: goTo(줄) · goTo("라벨") → 같은 카드 안의 그 줄 (goTo 는 지금 블록 · 바깥 블록으로만 감) */
    for (int a = 0; a < NN && lang == 0; a++)
        for (int k = 0; k < N[a].nrow; k++) {
            Row *r = &R[N[a].row0 + k];
            const wchar_t *g = callAt(r->txt, L"goTo");
            if (!g) continue;
            g = skipWs(g + 1);
            r->kind = 1;
            int to = -1;
            if (iswdigit(*g)) {
                int v = 0;
                while (iswdigit(*g)) v = v * 10 + (*g++ - L'0');
                to = v - 1;
            } else if (*g == L'"') {
                wchar_t nm[64];
                int m = 0;
                g++;
                while (*g && *g != L'"' && m < 63) nm[m++] = *g++;
                nm[m] = 0;
                for (int j = 0; j < N[a].nrow && to < 0; j++) {
                    const wchar_t *lb = callAt(R[N[a].row0 + j].txt, L"label");
                    if (lb) {
                        lb = skipWs(lb + 1);
                        if (*lb == L'"' && !wcsncmp(lb + 1, nm, m) && lb[1 + m] == L'"') to = R[N[a].row0 + j].line;
                    }
                }
            }
            for (int j = 0; j < N[a].nrow; j++)
                if (to >= 0 && R[N[a].row0 + j].line == to && j != k) {
                    r->tgt = j;
                    R[N[a].row0 + j].kind = 2;
                    break;
                }
        }
    /* 바깥 파일 화살표: setup("x.jb") · deBug · sendto · extends "파일" 줄 → 코드 안 경로에 밑줄 · 줄 끝에서 카드
     * 오른쪽 밖으로 · 경로를 누르면 그 파일을 엶 (프로젝트 폴더 기준 · 없으면 지금 파일의 폴더 기준) */
    if (lang == 0) {
        const wchar_t *pr = hProjW();
        wchar_t dir[MAX_PATH];
        wcsncpy(dir, path, MAX_PATH - 1);
        dir[MAX_PATH - 1] = 0;
        {
            wchar_t *b = wcsrchr(dir, JP_SEP);
            if (b) *b = 0;
        }
        static const wchar_t *XW[] = {L"setup", L"deBug", L"sendto", L"extends", NULL};
        for (int i = 0; i < NR && NEXT_ < MAXX; i++) {
            Row *r = &R[i];
            if (r->kind == 1) continue;
            for (int w = 0; XW[w]; w++) {
                const wchar_t *at = callAt(r->txt, XW[w]);
                wchar_t q[MAX_PATH];
                if (!at || !quoted(at, q, MAX_PATH) || !q[0]) continue;
                for (wchar_t *z = q; *z; z++)
                    if (*z == L'/' || *z == L'\\') *z = JP_SEP;
                wchar_t full[MAX_PATH] = L"", t2[MAX_PATH];
                const wchar_t *base[2] = {pr, dir};
                for (int bi = 0; bi < 2 && !full[0]; bi++) {
                    if (!base[bi] || !base[bi][0]) continue;
                    swprintf(t2, MAX_PATH, L"%ls" JP_SEPS L"%ls", base[bi], q);
                    t2[MAX_PATH - 1] = 0;
                    if (!wcsrchr(q, L'.')) wcsncat(t2, L".jb", MAX_PATH - 1 - wcslen(t2));
                    wchar_t g[MAX_PATH];
                    jpNorm(t2, g);
                    if (jpExists(g)) wcscpy(full, g);
                }
                int e = NEXT_++;
                wcscpy(EXTP[e], full);
                {
                    const wchar_t *bn = wcsrchr(q, JP_SEP);
                    wcsncpy(EXTN[e], bn ? bn + 1 : q, 63);
                    EXTN[e][63] = 0;
                }
                r->ext = e;
                if (!r->kind) r->kind = 3;
                break;
            }
        }
    }
    /* 부르기: 카드 몸에 다른 카드 이름( 가 있으면 */
    for (int a = 0; a < NN; a++)
        for (int i = N[a].line + 1; i <= N[a].end && i < n; i++) {
            codeOnly(L[i], c, 1024, lang == 2);
            for (int b = 0; b < NN; b++) {
                if (b == a || N[b].kind == K_RUN) continue;
                size_t ln = wcslen(N[b].name);
                for (const wchar_t *q = c; (q = wcsstr(q, N[b].name)); q += ln) {
                    if (q > c && (isId(q[-1]) || q[-1] == L'.')) continue;
                    const wchar_t *r = skipWs(q + ln);
                    if (*r != L'(') continue;
                    if (O_CALL) edgeAdd(a, b, 3);
                    break;
                }
            }
        }
    for (int a = 0; a < NN; a++) { /* 묶음: 카드 안 · 아니면 바로 윗줄 (다른 카드 밖일 때) */
        for (int i = N[a].line; i <= N[a].end && i < n && !N[a].grp[0]; i++) groupAt(L[i], N[a].grp);
        if (!N[a].grp[0] && N[a].line > 0 && (a == 0 || N[a - 1].end < N[a].line - 1))
            groupAt(L[N[a].line - 1], N[a].grp);
    }
    if (!O_SIG)
        for (int i = 0; i < NN; i++) N[i].sig[0] = 0;
    if (!O_LIB) NLIB = 0;
    int runs = 0, fns = 0;
    for (int i = 0; i < NN; i++) N[i].kind == K_RUN ? runs++ : fns++;
    if (!NN) wcscpy(NOTE, lang == 0 ? T(L"NO_RUNFUNC") : T(L"NO_FUNC"));
    swprintf(HEAD + wcslen(HEAD), 160 - wcslen(HEAD), lang == 0 ? T(L"HEAD_JB") : T(L"HEAD_C"), lang == 0 ? runs : fns,
             lang == 0 ? fns : n, n);
    free(t);
}

/* ---------------------------------------------------------------- 프로젝트 보기 */
static wchar_t ROOT[MAX_PATH];
static int RL;
#define readW jpReadW

static int scanOne(const wchar_t *nm, const wchar_t *full, int isDir, void *ud) {
    int lvl = (int)(intptr_t)ud;
    if (nm[0] == L'.') return 1;
    if (NN >= MAXN) return 0;
    if (isDir) {
        static const wchar_t *SKIP[] = {L"build", L"node_modules", L"__pycache__", L"ext",
                                        L"data",  L"site",         L"www",         NULL};
        int sk = 0;
        for (int i = 0; SKIP[i]; i++)
            if (!jpIcmp(nm, SKIP[i])) sk = 1;
        size_t L = wcslen(nm);
        if (L > 5 && !jpIcmp(nm + L - 5, L"_data")) sk = 1;
        if (!sk && lvl < 6) jpDirEach(full, scanOne, (void *)(intptr_t)(lvl + 1));
        return 1;
    }
    if (langOf(nm) < 0) return 1;
    int k = nodeAdd(K_FILE, 0, nm, NULL);
    if (k < 0) return 0;
    wcsncpy(N[k].path, full, MAX_PATH - 1);
    {
        const wchar_t *rel = full + RL + 1;
        const wchar_t *sl = wcsrchr(rel, JP_SEP);
        if (sl) {
            int m = (int)(sl - rel);
            if (m > 159) m = 159;
            wcsncpy(N[k].sig, rel, m);
            N[k].sig[m] = 0;
        }
    }
    return 1;
}

static void scanDir(const wchar_t *dir, int lvl) {
    if (lvl > 6 || NN >= MAXN) return;
    jpDirEach(dir, scanOne, (void *)(intptr_t)lvl);
}

/* base 폴더 기준 (없으면 프로젝트 맨 위) 의 상대 경로 → 상자 */
static int fileByRel(const wchar_t *base, const wchar_t *rel) {
    wchar_t want[MAX_PATH], tmp[MAX_PATH];
    swprintf(tmp, MAX_PATH, L"%ls" JP_SEPS L"%ls", base, rel);
    jpNorm(tmp, want);
    for (int i = 0; i < NN; i++)
        if (!jpIcmp(N[i].path, want)) return i;
    return -1;
}

static void dirOf(const wchar_t *p, wchar_t *o) {
    wcsncpy(o, p, MAX_PATH - 1);
    o[MAX_PATH - 1] = 0;
    wchar_t *s = wcsrchr(o, JP_SEP);
    if (s) *s = 0;
}

static void buildProject(void) {
    stEnsure();
    NN = NR = NE = NLIB = NUE = 0;
    HEAD[0] = NOTE[0] = 0;
    const wchar_t *pr = hProjW();
    if (!pr[0]) {
        wcscpy(NOTE, T(L"NO_PROJECT"));
        return;
    }
    wcsncpy(ROOT, pr, MAX_PATH - 1);
    RL = (int)wcslen(ROOT);
    while (RL && ROOT[RL - 1] == JP_SEP) ROOT[--RL] = 0;
    scanDir(ROOT, 0);
    if (!NN) {
        wcscpy(NOTE, T(L"NO_CODE"));
        return;
    }
    /* main (project.jbs) */
    int mainN = -1;
    {
        wchar_t jp[MAX_PATH];
        swprintf(jp, MAX_PATH, L"%ls" JP_SEPS L"project.jbs", ROOT);
        wchar_t *j = readW(jp);
        if (j) {
            wchar_t *m = wcsstr(j, L"main");
            while (m && !(m == j || m[-1] == L'\n')) m = wcsstr(m + 4, L"main");
            if (m) {
                const wchar_t *v = wcschr(m, L'=');
                if (v) {
                    v = skipWs(v + 1);
                    wchar_t mn[MAX_PATH];
                    int k = 0;
                    while (v[k] && v[k] != L'\r' && v[k] != L'\n' && k < MAX_PATH - 1) {
                        mn[k] = v[k];
                        k++;
                    }
                    while (k && mn[k - 1] == L' ') k--;
                    mn[k] = 0;
                    mainN = fileByRel(ROOT, mn);
                }
            }
            free(j);
        }
    }
    /* Lib id 표 (.jbl) */
    static wchar_t libId[MAXN][48];
    static wchar_t *vars[MAXN], *belong[MAXN]; /* 파일의 var 이름들 · BelongObj 한 id 들 (줄마다 하나 · \n 으로 이음) */
    for (int i = 0; i < NN; i++) {
        libId[i][0] = 0;
        free(vars[i]);
        free(belong[i]);
        vars[i] = belong[i] = NULL;
    }
    static wchar_t c[1024];
    for (int i = 0; i < NN; i++) {
        int lang = langOf(N[i].path);
        wchar_t *t = readW(N[i].path);
        if (!t) continue;
        wchar_t **L = lineBuf(t);
        int n = splitLines(t, L, LCAP);
        N[i].nlines = n;
        for (int k = 0; k < n; k++) {
            if (!N[i].grp[0]) groupAt(L[k], N[i].grp); /* 묶음 */
            codeOnly(L[k], c, 1024, lang == 2);
            const wchar_t *p = skipWs(c);
            wchar_t nm[64], sg[160];
            if (funcAt(c, nm, sg, lang)) N[i].nfn++;
            if (lang == 0 && startsW(p, L"Lib")) {
                const wchar_t *q = skipWs(p + 3);
                if (startsW(q, L"id")) {
                    q = skipWs(q + 2);
                    int m = 0;
                    while (isId(q[m]) && m < 47) {
                        libId[i][m] = q[m];
                        m++;
                    }
                    libId[i][m] = 0;
                }
            }
            if (lang == 0) {
                /* var 형식 call 이름 (= …) — 다른 파일이 obj.id.이름 으로 퍼올 수 있는 변수 */
                for (const wchar_t *v = c; (v = wcsstr(v, L"var")); v += 3) {
                    if (v > c && isId(v[-1])) continue;
                    if (isId(v[3])) continue;
                    const wchar_t *cl = wcsstr(v, L"call");
                    if (!cl) break;
                    cl = skipWs(cl + 4);
                    int m = 0;
                    while (isId(cl[m]) && m < 47) m++;
                    if (!m) continue;
                    size_t o = vars[i] ? wcslen(vars[i]) : 0;
                    wchar_t *nv = realloc(vars[i], sizeof(wchar_t) * (o + m + 3));
                    if (!nv) break;
                    vars[i] = nv;
                    if (!o) {
                        nv[0] = L'\n';
                        o = 1;
                    }
                    wcsncpy(nv + o, cl, m);
                    nv[o + m] = L'\n';
                    nv[o + m + 1] = 0;
                }
                /* BelongObj("id") · BelongScene 은 오브젝트가 아님 */
                const wchar_t *bo = wcsstr(L[k], L"BelongObj");
                wchar_t q[64];
                if (bo && quoted(bo, q, 64)) {
                    size_t o = belong[i] ? wcslen(belong[i]) : 0, m = wcslen(q);
                    wchar_t *nb = realloc(belong[i], sizeof(wchar_t) * (o + m + 3));
                    if (nb) {
                        belong[i] = nb;
                        if (!o) {
                            nb[0] = L'\n';
                            o = 1;
                        }
                        wcscpy(nb + o, q);
                        nb[o + m] = L'\n';
                        nb[o + m + 1] = 0;
                    }
                }
            }
        }
        free(t);
    }
    for (int i = 0; i < NN; i++) {
        int lang = langOf(N[i].path);
        wchar_t *t = readW(N[i].path);
        if (!t) continue;
        wchar_t dir[MAX_PATH];
        dirOf(N[i].path, dir);
        wchar_t **L = lineBuf(t);
        int n = splitLines(t, L, LCAP);
        for (int k = 0; k < n; k++) {
            codeOnly(L[k], c, 1024, lang == 2);
            const wchar_t *p = skipWs(c);
            wchar_t q[MAX_PATH];
            if (lang == 0) {
                if (isUse(p)) {
                    const wchar_t *u = skipWs(p + 3);
                    if (quoted(L[k], q, MAX_PATH)) {
                        int j = fileByRel(ROOT, q);
                        if (j < 0) j = fileByRel(dir, q);
                        edgeAdd(i, j, 0);
                    } else {
                        wchar_t id[48];
                        int m = 0;
                        while (isId(u[m]) && m < 47) {
                            id[m] = u[m];
                            m++;
                        }
                        id[m] = 0;
                        for (int j = 0; j < NN; j++)
                            if (libId[j][0] && !wcscmp(libId[j], id)) edgeAdd(i, j, 0);
                    }
                }
                static const wchar_t *JW[] = {
                    L"setup", L"deBug", L"sendto", L"extends",
                    NULL}; /* 앞의 jaw. 는 있어도 없어도 (setup("…") 도 JB 에서 됨) · sendto = 그 파일로 넘어감 */
                /* extends = 부모의 변수를 물려받음 */
                for (int w = 0; JW[w]; w++) {
                    const wchar_t *at = callAt(c, JW[w]) ? callAt(L[k], JW[w]) : NULL;
                    if (at && quoted(at, q, MAX_PATH)) {
                        int j = fileByRel(ROOT, q);
                        if (j < 0) j = fileByRel(dir, q);
                        edgeAdd(i, j, w == 3 ? 4 : 1);
                    }
                }
                /* obj.id.변수 — id 에 귀속된 파일이 그 이름의 var 를 가졌으면 변수를 퍼옴 */
                for (const wchar_t *o = c; (o = wcsstr(o, L"obj.")); o += 4) {
                    if (o > c && (isId(o[-1]) || o[-1] == L'.')) continue;
                    const wchar_t *a = o + 4;
                    int m = 0;
                    while (isId(a[m]) && m < 47) m++;
                    if (!m || a[m] != L'.') continue;
                    const wchar_t *b = a + m + 1;
                    int n2 = 0;
                    while (isId(b[n2]) && n2 < 47) n2++;
                    if (!n2) continue;
                    wchar_t idk[52], vk[52];
                    idk[0] = vk[0] = L'\n';
                    wcsncpy(idk + 1, a, m);
                    idk[m + 1] = L'\n';
                    idk[m + 2] = 0;
                    wcsncpy(vk + 1, b, n2);
                    vk[n2 + 1] = L'\n';
                    vk[n2 + 2] = 0;
                    for (int j = 0; j < NN; j++)
                        if (j != i && belong[j] && wcsstr(belong[j], idk) && vars[j] && wcsstr(vars[j], vk))
                            edgeAdd(i, j, 4);
                }
            } else if (lang == 2) {
                const wchar_t *mod = NULL;
                if (startsW(p, L"import")) mod = skipWs(p + 6);
                else if (startsW(p, L"from")) mod = skipWs(p + 4);
                if (mod) {
                    wchar_t m[MAX_PATH];
                    int a = 0;
                    while ((isId(mod[a]) || mod[a] == L'.') && a < 200) {
                        m[a] = mod[a] == L'.' ? JP_SEP : mod[a];
                        a++;
                    }
                    m[a] = 0;
                    if (a) {
                        wchar_t f[MAX_PATH];
                        const wchar_t *mm = m;
                        while (*mm == JP_SEP) mm++;
                        swprintf(f, MAX_PATH, L"%ls.py", mm);
                        int j = fileByRel(dir, f);
                        if (j < 0) j = fileByRel(ROOT, f);
                        if (j < 0) {
                            swprintf(f, MAX_PATH, L"lib" JP_SEPS L"%ls.py", mm);
                            j = fileByRel(ROOT, f);
                        }
                        edgeAdd(i, j, 2);
                    }
                }
            } else {
                if (*p == L'#' && wcsstr(p, L"include") && quoted(L[k], q, MAX_PATH)) edgeAdd(i, fileByRel(dir, q), 2);
                const wchar_t *rq = wcsstr(L[k], L"require("),
                              *im = startsW(p, L"import") || startsW(p, L"export") ? wcsstr(L[k], L"from") : NULL;
                const wchar_t *src = rq ? rq : im;
                if (src && quoted(src, q, MAX_PATH) && q[0] == L'.') {
                    int j = fileByRel(dir, q);
                    static const wchar_t *EX[] = {L".js", L".mjs", L".ts", JP_SEPS L"index.js", NULL};
                    for (int e = 0; j < 0 && EX[e]; e++) {
                        wchar_t qq[MAX_PATH];
                        swprintf(qq, MAX_PATH, L"%ls%ls", q, EX[e]);
                        j = fileByRel(dir, qq);
                    }
                    edgeAdd(i, j, 2);
                }
            }
        }
        free(t);
    }
    /* 라이브러리 (Lib id 가 있는 .jbl · Use 로 쓰인 파일) 는 계층에 넣지 않음 — 아래 「라이브러리」 칸에 화살표 없이
     * · 쓴 쪽 상자에는 Use 수 */
    for (int i = 0; i < NN; i++) N[i].lib = libId[i][0] != 0;
    for (int e = 0; e < NE; e++)
        if (E[e].kind == 0) {
            N[E[e].b].lib = 1;
            N[E[e].a].nuse++;
            if (NUE < MAXE) {
                UE[NUE].a = E[e].a;
                UE[NUE].b = E[e].b;
                NUE++;
            }
        }
    /* 변수 줄 (kind 4) 은 배치에는 쓰고 그리기 전에 뺌 (projVarOff) — 표시를 바꿔도 자리가 그대로 */
    {
        int m = 0;
        for (int e = 0; e < NE; e++)
            if (!N[E[e].a].lib && !N[E[e].b].lib && E[e].kind != 0) E[m++] = E[e];
        NE = m;
    }
    if (mainN >= 0 && N[mainN].lib) N[mainN].lib = 0;
    for (int e = 0; e < NE; e++) {
        N[E[e].a].nout++;
        N[E[e].b].nin++;
    }
    /* 단계: main → (없으면 들어오는 것이 없는 파일들) 에서 넓이 우선 */
    for (int i = 0; i < NN; i++) N[i].depth = -1;
    int Q[MAXN], qh = 0, qt = 0;
    if (mainN >= 0) {
        N[mainN].depth = 0;
        Q[qt++] = mainN;
    }
    for (int pass = 0; pass < 2; pass++) {
        while (qh < qt) {
            int a = Q[qh++];
            for (int e = 0; e < NE; e++)
                if (E[e].a == a && N[E[e].b].depth < 0) {
                    N[E[e].b].depth = N[a].depth + 1;
                    Q[qt++] = E[e].b;
                }
        }
        for (int i = 0; i < NN; i++)
            if (N[i].depth < 0 && !N[i].nin && N[i].nout) {
                N[i].depth = 0;
                Q[qt++] = i;
            }
    }
    for (int i = 0; i < NN; i++)
        if (N[i].depth < 0 && (N[i].nin || N[i].nout)) N[i].depth = 0; /* 서로만 도는 고리 */
    for (int i = 0; i < NN; i++)
        if (N[i].lib && i != mainN) N[i].depth = -2;
    /* 가장 긴 길로 다시: 부르는 파일보다 늘 한 단계 아래 (main → a → b 와 main → b 가 같이 있으면 b 는 a 밑) · 고리는
     * 30 단계에서 멈춤 */
    for (int it = 0; it < NN; it++) {
        int ch = 0;
        for (int e = 0; e < NE; e++) {
            int a = E[e].a, b = E[e].b;
            if (N[a].depth < 0 || b == mainN || N[a].depth + 1 > 30) continue;
            if (N[b].depth < N[a].depth + 1) {
                N[b].depth = N[a].depth + 1;
                ch = 1;
            }
        }
        if (!ch) break;
    }
    N[0].lane = mainN; /* (그리기에서 main 표시) */
    int lone = 0;
    for (int i = 0; i < NN; i++)
        if (N[i].depth == -1) lone++;
    {
        const wchar_t *b = wcsrchr(ROOT, JP_SEP);
        swprintf(HEAD, 160, T(L"HEAD_PROJ"), b ? b + 1 : ROOT, NN, NE, lone ? L"" : L"");
    }
    if (mainN < 0) wcscpy(NOTE, T(L"NO_MAIN"));
}
