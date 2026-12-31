/* d10_autocomplete.c — 자동완성
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 자동완성 (Ctrl+Space · 별칭 뒤 '.') ================= */
typedef struct {
    wchar_t *lib, *label, *kind, *detail, *ins, *doc;
} AcItem;

static AcItem *ACI;
static int NACI;
static int acShown[400], nAcShown, acStart; /* 보이는 항목 · 고칠 글자가 시작하는 위치 */
static wchar_t acLib[64];

static wchar_t *acField(wchar_t **p) { /* \t 로 나뉜 칸 하나 (\\n · \\t · \\\\ 를 풂) */
    wchar_t *s = *p, *o = s, *r = s;
    while (*r && *r != L'\t' && *r != L'\n') {
        if (*r == L'\\' && r[1]) {
            r++;
            *o++ = *r == L'n' ? L'\n' : *r == L't' ? L'\t' : *r;
            r++;
        } else *o++ = *r++;
    }
    wchar_t end = *r;
    *o = 0;
    *p = end ? r + 1 : r;
    if (end == L'\n') *p = r;
    return s;
}

static void acLoad0(void) {
    wchar_t p[MAX_PATH];
    _snwprintf(p, MAX_PATH, L"%ls\\ac-%ls.txt", NATDIR, LANGCODE[LANG]);
    p[MAX_PATH - 1] = 0;
    if (!fileExists(p)) {
        _snwprintf(p, MAX_PATH, L"%ls\\ac-ko.txt", NATDIR);
        p[MAX_PATH - 1] = 0;
    }
    DWORD n;
    char *b = readFileA(p, &n);
    if (!b) return;
    int m = MultiByteToWideChar(CP_UTF8, 0, b, (int)n, NULL, 0);
    wchar_t *w = malloc((m + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, b, (int)n, w, m);
    w[m] = 0;
    free(b);
    for (wchar_t *q = w; *q;) {
        wchar_t *ln = q;
        while (*q && *q != L'\n') q++;
        int last = !*q;
        *q = 0;
        if (!last) q++;
        if (!*ln) continue;
        wchar_t *c = ln;
        AcItem it;
        it.lib = acField(&c);
        it.label = acField(&c);
        it.kind = acField(&c);
        it.detail = acField(&c);
        it.ins = acField(&c);
        it.doc = acField(&c);
        {
            char lb[96], nm[96];
            WideCharToMultiByte(CP_UTF8, 0, it.lib, -1, lb, 96, NULL, NULL);
            WideCharToMultiByte(CP_UTF8, 0, it.label, -1, nm, 96, NULL, NULL);
            /* 「시범적 기능」 딱지 */
            if (jbExpIs(lb, nm)) {
                size_t dl = wcslen(it.detail) + wcslen(T(S_EXP_TAG)) + 8;
                wchar_t *d2 = malloc(dl * sizeof(wchar_t));
                _snwprintf(d2, dl, L"%ls  [%ls]", it.detail, T(S_EXP_TAG));
                d2[dl - 1] = 0;
                it.detail = d2;
            }
        }
        ACI = realloc(ACI, sizeof(AcItem) * (NACI + 1));
        ACI[NACI++] = it;
    }
    { /* 앞에 따라 나오는 것: var 뒤 = 형식 · Use 이름 / var 형식 뒤 = call */
        static const wchar_t *TY[8][2] = {{L"int", L"int "},   {L"float", L"float "},      {L"string", L"string "},
                                          {L"bit", L"bit "},   {L"list", L"list "},        {L"compound", L"compound "},
                                          {L"data", L"data "}, {L"matrix", L"matrix[$0] "}};
        static const wchar_t *TOP[][4] = {/* 블록 밖 줄 처음 (Lite 의 TOP_SNIPS) — @top = .jb · @topl = .jbl */
                                          {L"@top", L"Use", L"Use $0", L""},
                                          {L"@top", L"var", L"var $0", L""},
                                          {L"@top", L"var public", L"var public $0", L""},
                                          {L"@top", L"run", L"run{\n    $0\n}", L""},
                                          {L"@top", L"func", L"func $0(){\n    \n}", L""},
                                          {L"@top", L"Type", L"Type $0{\n    var \n}", L""},
                                          {L"@topl", L"Lib", L"Lib id $0;", L""},
                                          {L"@topl", L"Use", L"Use $0", L""},
                                          {L"@topl", L"var", L"var $0", L""},
                                          {L"@topl", L"var public", L"var public $0", L""},
                                          {L"@topl", L"func", L"func $0(){\n    \n}", L""},
                                          {L"@topl", L"Type", L"Type $0{\n    var \n}", L""}};
        int ntop = (int)(sizeof TOP / sizeof *TOP);
        ACI = realloc(ACI, sizeof(AcItem) * (NACI + 10 + ntop));
        for (int i = 0; i < 8; i++) {
            AcItem it = {L"@type", (wchar_t *)TY[i][0], L"type", L"", (wchar_t *)TY[i][1], L""};
            ACI[NACI++] = it;
        }
        AcItem pb = {L"@typeP", L"public", L"keyword", L"", L"public ", L""};
        ACI[NACI++] = pb;
        AcItem c = {L"@call", L"call", L"keyword", L"", L"call ", L""};
        ACI[NACI++] = c;
        for (int i = 0; i < ntop; i++) {
            AcItem it = {(wchar_t *)TOP[i][0], (wchar_t *)TOP[i][1], L"snippet", L"", (wchar_t *)TOP[i][2], L""};
            ACI[NACI++] = it;
        }
    }
}

static void acClose(void) {
    if (hAc && IsWindowVisible(hAc)) ShowWindow(hAc, SW_HIDE);
}

static int acOpen(void) { return hAc && IsWindowVisible(hAc); }

/* Lite 와 같은 규칙: 종류마다 아이콘 · 색 · 정렬 순위 (변수 → 공유 변수 → 함수 → 모듈 → 형식 · 키워드 · 상수 → 스니펫) */
static const struct {
    const wchar_t *k, *ic;
    COLORREF c;
    int rank;
} ACK[] = {{L"var", L"x", RGB(0x75, 0xbe, 0xff), 0},          {L"param", L"x", RGB(0x75, 0xbe, 0xff), 0},
           {L"pub", L"x", RGB(0x4d, 0xe2, 0xb4), 1},          {L"func", L"\x0192", RGB(0xb1, 0x80, 0xd7), 2},
           {L"builtin", L"\x0192", RGB(0xb1, 0x80, 0xd7), 2}, {L"module", L"{}", RGB(0xe2, 0xc0, 0x8d), 3},
           {L"lib", L"{}", RGB(0xe2, 0xc0, 0x8d), 3},         {L"file", L"\x25C6", RGB(0xff, 0x5d, 0x8f), 3},
           {L"type", L"T", RGB(0xee, 0x9d, 0x28), 4},         {L"keyword", L"\x25A4", RGB(0x9d, 0x9a, 0xb3), 4},
           {L"const", L"\x25C7", RGB(0x6c, 0xb6, 0xff), 4},   {L"snippet", L"\x2B1A", RGB(0x9d, 0x9a, 0xb3), 5}};

static int acKind(const wchar_t *k) {
    for (int i = 0; i < (int)(sizeof ACK / sizeof *ACK); i++)
        if (k && !wcscmp(k, ACK[i].k)) return i;
    return 9;
}

/* 지금 파일 · 프로젝트에서 모은 항목 (목록을 열 때마다 새로): lib "@dyn" = 블록 안 이름 · "@mem" = 점 뒤 멤버 */
static AcItem *ACD;
static int NACD, CAPD;

static AcItem *acAt(int i) { return i < NACI ? &ACI[i] : &ACD[i - NACI]; }

static void acDynReset(void) {
    for (int i = 0; i < NACD; i++) {
        free(ACD[i].label);
        free(ACD[i].detail);
        free(ACD[i].ins);
        free(ACD[i].doc);
    }
    NACD = 0;
}

static void acDyn(const wchar_t *lib, const wchar_t *label, const wchar_t *kind, const wchar_t *detail,
                  const wchar_t *ins, const wchar_t *doc) {
    if (!label || !*label || NACD >= 3000) return;
    for (int i = 0; i < NACD; i++)
        if (!wcscmp(ACD[i].lib, lib) && !wcscmp(ACD[i].label, label)) return;
    if (NACD == CAPD) {
        CAPD = CAPD ? CAPD * 2 : 64;
        ACD = realloc(ACD, sizeof(AcItem) * CAPD);
    }
    AcItem it = {(wchar_t *)lib,
                 _wcsdup(label),
                 (wchar_t *)kind,
                 _wcsdup(detail ? detail : L""),
                 _wcsdup(ins ? ins : label),
                 _wcsdup(doc ? doc : L"")};
    ACD[NACD++] = it;
}

static int acIsW(wchar_t c) { return iswalnum(c) || c == L'_'; }

/* 주석 → 빈칸 · (keepStr 가 0 이면) 문자열 안 → 빈칸 (따옴표는 남김) */
static wchar_t *acStrip(const wchar_t *w, int L, int keepStr) {
    wchar_t *t = malloc((L + 1) * sizeof(wchar_t));
    int lc = 0, bc = 0, st = 0;
    for (int i = 0; i < L; i++) {
        wchar_t c = w[i];
        t[i] = c;
        if (lc) {
            if (c == L'\r' || c == L'\n') lc = 0;
            else t[i] = L' ';
            continue;
        }
        if (bc) {
            if (c == L'*' && i + 1 < L && w[i + 1] == L'/') {
                t[i] = t[i + 1] = L' ';
                i++;
                bc = 0;
            } else if (c != L'\r' && c != L'\n') t[i] = L' ';
            continue;
        }
        if (st) {
            if (c == L'\\' && i + 1 < L && w[i + 1] != L'\r') {
                if (!keepStr) t[i] = L' ';
                t[i + 1] = keepStr ? w[i + 1] : L' ';
                i++;
                continue;
            }
            if (c == L'"' || c == L'\r' || c == L'\n') {
                st = 0;
                continue;
            }
            if (!keepStr) t[i] = L' ';
            continue;
        }
        if (c == L'/' && i + 1 < L && w[i + 1] == L'/') {
            lc = 1;
            t[i] = L' ';
            continue;
        }
        if (c == L'/' && i + 1 < L && w[i + 1] == L'*') {
            bc = 1;
            t[i] = L' ';
            continue;
        }
        if (c == L'"') st = 1;
    }
    t[L] = 0;
    return t;
}

/* 커서 앞까지: 블록 깊이 · 문자열 안 · 주석 안 */
static void acScanPos(const wchar_t *v, int pos, int *depth, int *inStr, int *com) {
    int d = 0, s = 0, lc = 0, bc = 0;
    for (int i = 0; i < pos; i++) {
        wchar_t c = v[i];
        if (lc) {
            if (c == L'\r' || c == L'\n') lc = 0;
            continue;
        }
        if (bc) {
            if (c == L'*' && v[i + 1] == L'/') {
                bc = 0;
                i++;
            }
            continue;
        }
        if (s) {
            if (c == L'\\') {
                i++;
                continue;
            }
            if (c == L'"' || c == L'\r' || c == L'\n') s = 0;
            continue;
        }
        if (c == L'/' && v[i + 1] == L'/') {
            lc = 1;
            i++;
            continue;
        }
        if (c == L'/' && v[i + 1] == L'*') {
            bc = 1;
            i++;
            continue;
        }
        if (c == L'"') {
            s = 1;
            continue;
        }
        if (c == L'{') d++;
        else if (c == L'}' && d > 0) d--;
    }
    *depth = d;
    *inStr = s;
    *com = lc || bc;
}

static int acWs(const wchar_t *t, int *i) {
    int a = *i;
    while (t[*i] == L' ' || t[*i] == L'\t' || t[*i] == L'\r' || t[*i] == L'\n') (*i)++;
    return *i - a;
}

static int acId(const wchar_t *t, int *i, wchar_t *out, int cap) {
    int a = *i;
    while (acIsW(t[*i])) (*i)++;
    int n = *i - a;
    if (out) {
        int m = n < cap - 1 ? n : cap - 1;
        wcsncpy(out, t + a, m);
        out[m] = 0;
    }
    return n;
}

static int acAtKw(const wchar_t *t, int i, const wchar_t *kw) {
    int n = (int)wcslen(kw);
    return (i == 0 || !acIsW(t[i - 1])) && !wcsncmp(t + i, kw, n) && !acIsW(t[i + n]);
}

/* 라이브러리 이름을 내장 목록의 표기로 (objector → obJector) — 엔진은 대소문자를 가림 · 검사가 고치라고 알려 줌 */
static void acCanonLib(wchar_t *lib) {
    for (int i = 0; i < NACI; i++)
        if (!wcscmp(ACI[i].lib, L"@lib") && !_wcsicmp(ACI[i].label, lib)) {
            wcsncpy(lib, ACI[i].label, 63);
            lib[63] = 0;
            return;
        }
}

/* 파일 하나의 이름들: mode 0 = 지금 파일 (Use 별칭 · 변수 · 함수 · 매개변수) · 1 = 다른 파일 (공유 변수만) · 2 =
 * 라이브러리 (wantLib 이면 함수 · 변수 → @mem) */
static void acSymsOf(const wchar_t *t, int mode, const wchar_t *fname, const wchar_t *wantLib) {
    static const wchar_t *TYS[] = {L"int", L"float", L"string", L"bit", L"list", L"compound", L"data", L"matrix"};
    const wchar_t *dst = mode == 2 ? L"@mem" : L"@dyn";
    if (mode == 2) { /* Lib id X 가 맞는지 (없으면 파일 이름) */
        int ok = 0, found = 0;
        for (int i = 0; t[i] && !found; i++)
            if (acAtKw(t, i, L"Lib")) {
                int j = i + 3;
                acWs(t, &j);
                if (acAtKw(t, j, L"id")) {
                    j += 2;
                    acWs(t, &j);
                    wchar_t id[64];
                    acId(t, &j, id, 64);
                    found = 1;
                    ok = !wcscmp(id, wantLib);
                }
            }
        if (!found) {
            wchar_t b[MAX_PATH];
            wcsncpy(b, baseName(fname), MAX_PATH - 1);
            b[MAX_PATH - 1] = 0;
            wchar_t *dot = wcsrchr(b, L'.');
            if (dot) *dot = 0;
            ok = !wcscmp(b, wantLib);
        }
        if (!ok) return;
    }
    for (int i = 0; t[i]; i++) {
        if (i && acIsW(t[i - 1])) continue;
        if (acAtKw(t, i, L"Type")) { /* 사용자 정의 타입 — 프로젝트 전체 · var ␣ 의 형식 목록에 */
            int j = i + 4;
            if (!acWs(t, &j)) continue;
            wchar_t nm[64];
            if (!acId(t, &j, nm, 64) || iswdigit(nm[0])) continue;
            acWs(t, &j);
            if (t[j] != L'{') continue;
            wchar_t ins[72];
            _snwprintf(ins, 72, L"%ls ", nm);
            ins[71] = 0;
            acDyn(L"@type", nm, L"type", L"Type", ins, L"");
            if (mode != 2) {
                wchar_t ci[72];
                _snwprintf(ci, 72, L"%ls($0)", nm);
                ci[71] = 0;
                acDyn(dst, nm, L"func", L"Type", ci, L"");
            }
        } else if (mode == 0 && (acAtKw(t, i, L"Use") || acAtKw(t, i, L"use"))) {
            int j = i + 3;
            if (!acWs(t, &j)) continue;
            wchar_t lib[64], al[64];
            if (!acId(t, &j, lib, 64)) continue;
            if (!acWs(t, &j) || !acAtKw(t, j, L"call")) continue;
            j += 4;
            acWs(t, &j);
            if (!acId(t, &j, al, 64)) continue;
            acCanonLib(lib);
            wchar_t ins[80];
            _snwprintf(ins, 80, L"%ls.", al);
            ins[79] = 0;
            acDyn(dst, al, L"module", lib, ins, lib);
        } else if (acAtKw(t, i, L"var")) {
            int j = i + 3, pub = 0;
            if (!acWs(t, &j)) continue;
            if (acAtKw(t, j, L"public")) {
                pub = 1;
                j += 6;
                acWs(t, &j);
            }
            /* Type 으로 만든 형식 (대문자로 시작) 도 */
            wchar_t ty[64];
            if (!acId(t, &j, ty, 48)) continue;
            int okt = iswupper(ty[0]) != 0;
            for (int q = 0; q < 8; q++) okt |= !wcscmp(ty, TYS[q]);
            if (!okt) continue;
            if (t[j] == L'[' || (!wcscmp(ty, L"matrix") && (acWs(t, &j), t[j] == L'['))) {
                int a = j;
                while (t[j] && t[j] != L']' && t[j] != L'\r') j++;
                if (t[j] == L']') {
                    j++;
                    int n = j - a;
                    if (n > 14) n = 14;
                    size_t tl = wcslen(ty);
                    wcsncpy(ty + tl, t + a, n);
                    ty[tl + n] = 0;
                }
            }
            if (!acWs(t, &j) || !acAtKw(t, j, L"call")) continue;
            j += 4;
            acWs(t, &j);
            wchar_t nm[64];
            if (!acId(t, &j, nm, 64) || iswdigit(nm[0])) continue;
            if (mode == 1 && !pub) continue;
            wchar_t det[96];
            _snwprintf(det, 96, L"%ls%ls", pub ? L"public " : L"", ty);
            det[95] = 0;
            acDyn(dst, nm, mode == 2 ? L"var" : pub ? L"pub" : L"var", det, nm, mode == 1 ? baseName(fname) : L"");
            /* run call 이름 loadedAtStart { — 어느 파일에서나 이름(); 으로 부름 */
        } else if (mode != 2 && acAtKw(t, i, L"run")) {
            int j = i + 3, ls = 0;
            wchar_t nm[64] = L"", w[64];
            for (;;) {
                acWs(t, &j);
                if (!acIsW(t[j]) || !acId(t, &j, w, 64)) break;
                if (!wcscmp(w, L"loadedAtStart")) ls = 1;
                else if (!wcscmp(w, L"call")) {
                    acWs(t, &j);
                    if (!acIsW(t[j]) || !acId(t, &j, nm, 64)) break;
                } else break;
            }
            if (ls && nm[0] && t[j] == L'{') {
                wchar_t ins[72];
                _snwprintf(ins, 72, L"%ls();", nm);
                ins[71] = 0;
                acDyn(dst, nm, L"func", L"()", ins, mode == 1 ? baseName(fname) : L"run loadedAtStart");
            }
        } else if (mode != 1 && acAtKw(t, i, L"func")) {
            int j = i + 4;
            if (!acWs(t, &j)) continue;
            wchar_t a1[64], nm[64];
            if (!acId(t, &j, a1, 64)) continue;
            int k = j;
            acWs(t, &k);
            if (acIsW(t[k])) {
                j = k;
                if (!acId(t, &j, nm, 64)) continue;
            } else wcscpy(nm, a1);
            acWs(t, &j);
            if (t[j] != L'(') continue;
            int ps = ++j;
            while (t[j] && t[j] != L')' && t[j] != L'{') j++;
            if (t[j] != L')') continue;
            wchar_t det[160];
            int pl = j - ps;
            if (pl > 150) pl = 150;
            det[0] = L'(';
            wcsncpy(det + 1, t + ps, pl);
            det[pl + 1] = L')';
            det[pl + 2] = 0;
            wchar_t ins[80];
            _snwprintf(ins, 80, L"%ls($0)", nm);
            ins[79] = 0;
            acDyn(dst, nm, L"func", det, ins, L"");
            if (mode == 0)
                for (int q = ps; q < j;) { /* 매개변수: "형식 이름" */
                    acWs(t, &q);
                    wchar_t pt[64], pn[64];
                    if (!acId(t, &q, pt, 64)) {
                        q++;
                        continue;
                    }
                    acWs(t, &q);
                    if (acId(t, &q, pn, 64)) acDyn(dst, pn, L"param", pt, pn, nm);
                    while (q < j && t[q] != L',') q++;
                    q++;
                }
        }
    }
}

static void acSymsFile(const wchar_t *path, int mode, const wchar_t *wantLib) {
    DWORD n;
    char *b = readFileA(path, &n);
    if (!b) return;
    int m = MultiByteToWideChar(CP_UTF8, 0, b, (int)n, NULL, 0);
    wchar_t *w = malloc((m + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, b, (int)n, w, m);
    w[m] = 0;
    free(b);
    wchar_t *t = acStrip(w, m, 0);
    acSymsOf(t, mode, path, wantLib);
    free(t);
    free(w);
}

/* 프로젝트의 다른 .jb · .jbl (깊이 3 까지): mode 1 = 공유 변수 · 2 = 라이브러리 멤버 */
static void acSymsDir(const wchar_t *dir, int depth, int mode, const wchar_t *wantLib) {
    wchar_t pat[MAX_PATH];
    _snwprintf(pat, MAX_PATH, L"%ls\\*", dir);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pat, &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (f.cFileName[0] == L'.') continue;
        wchar_t p[MAX_PATH];
        _snwprintf(p, MAX_PATH, L"%ls\\%ls", dir, f.cFileName);
        p[MAX_PATH - 1] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth < 3) acSymsDir(p, depth + 1, mode, wantLib);
            continue;
        }
        if (!extIs(p, mode == 2 ? L".jbl" : L".jb.jbl") || (CURD >= 0 && !_wcsicmp(p, DOCS[CURD].path))) continue;
        acSymsFile(p, mode, wantLib);
    } while (FindNextFileW(h, &f));
    FindClose(h);
}

/* 블록 안 이름 (@dyn): true · false · obj · 지금 파일의 별칭 · 변수 · 함수 · 매개변수 · 다른 파일의 공유 변수 */
static void acDynBlock(const wchar_t *w, int L) {
    acDyn(L"@dyn", L"true", L"const", L"bit", L"true", L"");
    acDyn(L"@dyn", L"false", L"const", L"bit", L"false", L"");
    acDyn(L"@dyn", L"obj", L"keyword", L"obj.id.Position", L"obj.", L"");
    wchar_t *t = acStrip(w, L, 0);
    acSymsOf(t, 0, CURD >= 0 ? DOCS[CURD].path : L"", NULL);
    free(t);
    if (PROJ[0]) acSymsDir(PROJ, 0, 1, NULL);
}

/* obj. 뒤: 프로젝트의 오브젝트 id (만드는 함수의 첫 문자열 · setText 는 둘째) */
static void acObjIdsOf(const wchar_t *w, int L) {
    static const wchar_t *FN[] = {L"setObject",  L"setObjCyl",   L"setObjPlg",  L"setText",     L"setCube",
                                  L"setSphere",  L"setCylinder", L"setPlane",   L"setModel",    L"setShape",
                                  L"setLathe",   L"setBlob",     L"setSurface", L"setCollider", L"setColider",
                                  L"setTrigger", L"BelongObj"};
    wchar_t *t = acStrip(w, L, 1);
    for (int i = 0; t[i]; i++) {
        if (!(i && t[i - 1] == L'.')) continue;
        for (int f = 0; f < (int)(sizeof FN / sizeof *FN); f++) {
            int n = (int)wcslen(FN[f]);
            if (wcsncmp(t + i, FN[f], n) || acIsW(t[i + n])) continue;
            int j = i + n;
            acWs(t, &j);
            if (t[j] != L'(') break;
            j++;
            int want = !wcscmp(FN[f], L"setText") ? 2 : 1, got = 0, dp = 0;
            for (; t[j] && t[j] != L'\r' && t[j] != L';'; j++) {
                if (t[j] == L'(' || t[j] == L'[') dp++;
                else if (t[j] == L')' || t[j] == L']') {
                    if (!dp--) break;
                } else if (t[j] == L'"') {
                    int a = ++j;
                    while (t[j] && t[j] != L'"' && t[j] != L'\r') {
                        if (t[j] == L'\\' && t[j + 1]) j++;
                        j++;
                    }
                    if (t[j] != L'"') break;
                    if (++got == want) {
                        wchar_t id[64];
                        int m = j - a;
                        int okid = m > 0 && m < 63;
                        for (int q = 0; okid && q < m; q++) okid = acIsW(t[a + q]);
                        if (okid && !iswdigit(t[a])) {
                            wcsncpy(id, t + a, m);
                            id[m] = 0;
                            wchar_t ins[72];
                            _snwprintf(ins, 72, L"%ls.", id);
                            ins[71] = 0;
                            acDyn(L"@mem", id, L"module", L"obj", ins, L"");
                        }
                        break;
                    }
                }
            }
            break;
        }
    }
    free(t);
}

static void acObjIdsDir(const wchar_t *dir, int depth) {
    wchar_t pat[MAX_PATH];
    _snwprintf(pat, MAX_PATH, L"%ls\\*", dir);
    pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pat, &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (f.cFileName[0] == L'.') continue;
        wchar_t p[MAX_PATH];
        _snwprintf(p, MAX_PATH, L"%ls\\%ls", dir, f.cFileName);
        p[MAX_PATH - 1] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth < 3) acObjIdsDir(p, depth + 1);
            continue;
        }
        if (!extIs(p, L".jb.jbl") || (CURD >= 0 && !_wcsicmp(p, DOCS[CURD].path))) continue;
        DWORD n;
        char *b = readFileA(p, &n);
        if (!b) continue;
        int m = MultiByteToWideChar(CP_UTF8, 0, b, (int)n, NULL, 0);
        wchar_t *w = malloc((m + 1) * sizeof(wchar_t));
        MultiByteToWideChar(CP_UTF8, 0, b, (int)n, w, m);
        w[m] = 0;
        free(b);
        acObjIdsOf(w, m);
        free(w);
    } while (FindNextFileW(h, &f));
    FindClose(h);
}

/* 지금 파일의 "Use 라이브러리 call 별칭;" (use 도) 에서 별칭 → 라이브러리 (내장 이름은 대소문자를 맞춰서) */
static int aliasLib(const wchar_t *alias, int an, wchar_t *lib) {
    int L;
    wchar_t *w = editTextRE(&L);
    wchar_t *t = acStrip(w, L, 0);
    free(w);
    int found = 0;
    for (int i = 0; t[i] && !found; i++) {
        if (!(acAtKw(t, i, L"Use") || acAtKw(t, i, L"use"))) continue;
        int j = i + 3;
        if (!acWs(t, &j)) continue;
        wchar_t lb[64], al[64];
        if (!acId(t, &j, lb, 64)) continue;
        if (!acWs(t, &j) || !acAtKw(t, j, L"call")) continue;
        j += 4;
        acWs(t, &j);
        int n = acId(t, &j, al, 64);
        if (n == an && !wcsncmp(al, alias, an)) {
            wcscpy(lib, lb);
            acCanonLib(lib);
            found = 1;
        }
    }
    free(t);
    return found;
}

static int acHasLib(const wchar_t *lib) {
    for (int i = 0; i < NACI; i++)
        if (!wcscmp(ACI[i].lib, lib)) return 1;
    return 0;
}

/* run 과 { 사이 (꾸밈말 자리): 1 = 꾸밈말 목록 (@run) · 2 = run call 뒤 (이름을 지음) · 0 = 아님 (괄호 · 문자열 안 ·
 * { 뒤) · 이미 쓴 꾸밈말은 RUNHAS 에 */
static wchar_t RUNHAS[260];

static int acRunCtx(const wchar_t *p) {
    while (*p == ' ' || *p == '\t') p++;
    if (wcsncmp(p, L"run", 3) || (p[3] != ' ' && p[3] != '\t')) return 0;
    int str = 0, d = 0, o = 0;
    wchar_t last = 0;
    for (p += 3; *p && o < 250; p++) {
        if (str) {
            if (*p == '"') str = 0;
            continue;
        }
        if (*p == '"') {
            str = 1;
            last = '"';
            continue;
        }
        if (*p == '{' || (*p == '/' && (p[1] == '/' || p[1] == '*'))) return 0;
        if (*p == '(') d++;
        else if (*p == ')') d--;
        else if (!d) RUNHAS[o++] = *p;
        if (*p == ')') RUNHAS[o++] = ' ';
        last = *p;
    }
    RUNHAS[o] = 0;
    if (str || d || (last != ' ' && last != '\t')) return 0;
    while (o && (RUNHAS[o - 1] == ' ' || RUNHAS[o - 1] == '\t')) o--;
    return o >= 4 && !wcsncmp(RUNHAS + o - 4, L"call", 4) && (o == 4 || !acIsW(RUNHAS[o - 5])) ? 2 : 1;
}

static int acRunHas(const wchar_t *k) {
    size_t n = wcslen(k);
    for (const wchar_t *q = RUNHAS; (q = wcsstr(q, k)); q += n)
        if ((q == RUNHAS || !acIsW(q[-1])) && !acIsW(q[n])) return 1;
    return 0;
}

static int acRunOk(const wchar_t *k) { /* 같은 꾸밈말은 한 번 · 같이 못 쓰는 짝은 뺌 */
    static const wchar_t *X[][2] = {
        {L"belongObj", L"belongClass"},   {L"isCloned", L"belongClass"},       {L"setCore", L"setMultiCore"},
        {L"loadedAtStart", L"belongObj"}, {L"loadedAtStart", L"belongClass"},  {L"loadedAtStart", L"isCloned"},
        {L"loadedAtStart", L"setCore"},   {L"loadedAtStart", L"setMultiCore"}, {L"loadedAtStart", L"setVirtualCore"}};
    if (acRunHas(k)) return 0;
    for (int i = 0; i < (int)(sizeof X / sizeof *X); i++)
        for (int s = 0; s < 2; s++)
            if (!wcscmp(k, X[i][s]) && acRunHas(X[i][!s])) return 0;
    return 1;
}

static int acWant(const AcItem *a) {
    const wchar_t *l = a->lib;
    if (!wcscmp(acLib, L"*")) return !wcscmp(l, L"jawbreaker") || !wcscmp(l, L"@stmt") || !wcscmp(l, L"@dyn");
    /* @expr = 줄 가운데 (식) — 문장 (if · var · Use …) 은 빼고 */
    if (!wcscmp(acLib, L"@expr")) return !wcscmp(l, L"jawbreaker") || !wcscmp(l, L"@dyn");
    /* var ␣ = public + 형식 · var public ␣ = 형식만 (@typeO) */
    if (!wcscmp(acLib, L"@type")) return !wcscmp(l, L"@type") || !wcscmp(l, L"@typeP");
    if (!wcscmp(acLib, L"@typeO")) return !wcscmp(l, L"@type");
    if (!wcscmp(acLib, L"@run")) return !wcscmp(l, L"@run") && acRunOk(a->label);
    return !wcscmp(l, acLib);
}

static int acRowCmp(const void *x, const void *y) {
    const AcItem *a = acAt(*(const int *)x), *b = acAt(*(const int *)y);
    int r = ACK[acKind(a->kind)].rank - ACK[acKind(b->kind)].rank;
    if (r) return r;
    r = _wcsicmp(a->label, b->label);
    return r ? r : *(const int *)x - *(const int *)y;
}

static void acFill(const wchar_t *prefix) {
    SendMessageW(hAc, LB_RESETCONTENT, 0, 0);
    nAcShown = 0;
    size_t pl = wcslen(prefix);
    /* 앞이 대소문자까지 맞는 것 (U → Use) · 앞이 맞는 것 · 안에 든 것 — 같은 단계 안에서는 종류 순위 · 이름 순 (Lite
     * 와 같음) */
    for (int pass = 0; pass < 3; pass++) {
        int from = nAcShown;
        for (int i = 0; i < NACI + NACD && nAcShown < 400; i++) {
            AcItem *a = acAt(i);
            if (!acWant(a)) continue;
            int exact = pl && !wcsncmp(a->label, prefix, pl), pre = !_wcsnicmp(a->label, prefix, pl),
                in = !pre && pl && wcsstr(a->label, prefix);
            if (pass == 0 ? !exact : pass == 1 ? !pre || exact : !in) continue;
            int dup = 0;
            for (int k = 0; k < nAcShown; k++)
                if (!wcscmp(acAt(acShown[k])->label, a->label)) dup = 1;
            if (dup) continue;
            acShown[nAcShown++] = i;
        }
        qsort(acShown + from, nAcShown - from, sizeof(int), acRowCmp);
    }
    for (int k = 0; k < nAcShown; k++) {
        AcItem *a = acAt(acShown[k]);
        wchar_t row[700];
        _snwprintf(row, 700, L"%ls\t%ls", a->label, a->detail);
        row[699] = 0;
        SendMessageW(hAc, LB_ADDSTRING, 0, (LPARAM)row);
    }
    if (!nAcShown) {
        acClose();
        return;
    }
    SendMessageW(hAc, LB_SETCURSEL, 0, 0);
    AcItem *a = acAt(acShown[0]);
    status(L"%ls %ls — %ls", a->label, a->detail, a->doc);
}

static void acShow(const wchar_t *lib, int start) {
    if (CURD < 0 || DOCS[CURD].ro) return;
    wcsncpy(acLib, lib, 63);
    acStart = start;
    CHARRANGE cr;
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    int L;
    wchar_t *w = editTextRE(&L);
    wchar_t pre[128] = L"";
    int n = cr.cpMax - start;
    if (n > 0 && n < 127 && start + n <= L) {
        wcsncpy(pre, w + start, n);
        pre[n] = 0;
    }
    free(w);
    acFill(pre);
    if (!nAcShown) return;
    POINTL pt;
    SendMessageW(hEdit, EM_POSFROMCHAR, (WPARAM)&pt, start);
    POINT p = {pt.x - SC(26), pt.y + SC(20)};
    ClientToScreen(hEdit, &p);
    SetWindowPos(hAc, HWND_TOPMOST, p.x, p.y + SC(4), SC(500), SC(26) * (nAcShown < 9 ? nAcShown : 9) + SC(4),
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

static void acRefilter(void) {
    if (!acOpen()) return;
    CHARRANGE cr;
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (cr.cpMax < acStart) {
        acClose();
        return;
    }
    int L;
    wchar_t *w = editTextRE(&L);
    wchar_t pre[128] = L"";
    int n = cr.cpMax - acStart;
    /* 친 글자를 다 지움 = 닫음 (전에는 모든 이름이 나옴) · 점 뒤 · Use ␣ · var ␣ 는 그대로 */
    if (!n && !(acStart > 0 && acStart <= L && w[acStart - 1] == L'.') && wcscmp(acLib, L"@lib") &&
        wcsncmp(acLib, L"@type", 5) && wcscmp(acLib, L"@call") && wcscmp(acLib, L"@run")) {
        free(w);
        acClose();
        return;
    }
    int okp = n >= 0 && n < 127;
    if (okp) {
        wcsncpy(pre, w + acStart, n);
        pre[n] = 0;
        for (int i = 0; i < n; i++)
            if (!(iswalnum(pre[i]) || pre[i] == L'_' || pre[i] == L' ')) okp = 0;
    }
    free(w);
    if (!okp) {
        acClose();
        return;
    }
    acFill(pre);
    if (!nAcShown) {
        acClose();
        return;
    }
    /* 줄어든 목록에 맞춤 */
    SetWindowPos(hAc, NULL, 0, 0, SC(500), SC(26) * (nAcShown < 9 ? nAcShown : 9) + SC(4),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void acManual(void);

static void acAccept(void) {
    int k = (int)SendMessageW(hAc, LB_GETCURSEL, 0, 0);
    if (k < 0 || k >= nAcShown) {
        acClose();
        return;
    }
    AcItem *a = acAt(acShown[k]);
    acClose();
    CHARRANGE cr;
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    /* 지금 줄의 들여쓰기 */
    int line = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, acStart),
        ls = (int)SendMessageW(hEdit, EM_LINEINDEX, line, 0);
    int L;
    wchar_t *w = editTextRE(&L);
    wchar_t ind[64];
    int ni = 0;
    for (int i = ls; i < L && ni < 63 && (w[i] == L' ' || w[i] == L'\t'); i++) ind[ni++] = w[i];
    ind[ni] = 0;
    free(w);
    const wchar_t *src = a->ins && a->ins[0] ? a->ins : a->label;
    size_t sl = wcslen(src);
    wchar_t *out = malloc((sl * (ni + 2) + 2) * sizeof(wchar_t));
    int o = 0, caret = -1;
    for (size_t i = 0; i < sl; i++) {
        if (src[i] == L'$' && src[i + 1] == L'0') {
            caret = o;
            i++;
            continue;
        }
        if (src[i] == L'\n') {
            out[o++] = L'\r';
            for (int q = 0; q < ni; q++) out[o++] = ind[q];
            continue;
        }
        out[o++] = src[i];
    }
    out[o] = 0;
    /* 이어서 목록: 별칭. · obj. · 오브젝트 id. · "Use " · "var " · "public " · 형식 뒤 (Lite 의 retrigger) */
    int retrig = (o > 0 && (out[o - 1] == L'.' || out[o - 1] == L' ') && caret < 0) ||
                 (caret == o && o > 0 && out[o - 1] == L' ');
    CHARRANGE rr = {acStart, cr.cpMax};
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&rr);
    SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)out);
    if (caret >= 0) {
        CHARRANGE c2 = {acStart + caret, acStart + caret};
        SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&c2);
    }
    free(out);
    if (retrig) acManual();
}

/* 앞에 쓴 것에 따라 목록을 제한: 줄 처음 = 문장 + 기본 · Use ␣ = 라이브러리 · Use 이름 ␣ = call · var ␣ = public +
 *   형식 · var 형식 ␣ = call
 *   call · func 뒤 (이름을 지음) = 없음 · 그 밖의 줄 가운데 = 기본 함수 + 파일의 이름 (@expr) · lib 이 "" 이면 띄우지 않음 */
static int acWord(const wchar_t **q) {
    const wchar_t *a = *q;
    while (iswalnum(**q) || **q == L'_') (*q)++;
    return (int)(*q - a);
}

static int acSp(const wchar_t **q) {
    const wchar_t *a = *q;
    while (**q == L' ' || **q == L'\t') (*q)++;
    return (int)(*q - a);
}

static void acCtx(const wchar_t *w, int ls, int s, wchar_t *lib) {
    wchar_t pre[256];
    int n = s - ls;
    if (n < 0) n = 0;
    if (n > 255) n = 255;
    wcsncpy(pre, w + ls, n);
    pre[n] = 0;
    const wchar_t *q = pre;
    acSp(&q);
    if (!*q) {
        wcscpy(lib, L"*");
        return;
    }
    if (*q == L'}') {
        q++;
        acSp(&q);
        if (!*q) {
            wcscpy(lib, L"*");
            return;
        }
    } /* } else … */
    /* run ␣ = belongObj · isCloned · belongClass · call · setCore … */
    {
        int rc = acRunCtx(q);
        if (rc) {
            wcscpy(lib, rc == 1 ? L"@run" : L"");
            return;
        }
    }
    const wchar_t *k = q;
    int kl = acWord(&q);
    if ((kl == 3 && !_wcsnicmp(k, L"Use", 3) && (k[0] == L'U' || k[0] == L'u') && k[1] == L's' && k[2] == L'e') ||
        (kl == 3 && !wcsncmp(k, L"var", 3))) {
        int isUse = k[0] != L'v', pub = 0;
        if (!acSp(&q)) {
            wcscpy(lib, L"@expr");
            return;
        }
        if (!*q) {
            wcscpy(lib, isUse ? L"@lib" : L"@type");
            return;
        }
        if (!isUse && !wcsncmp(q, L"public", 6) && (q[6] == L' ' || q[6] == L'\t')) {
            q += 6;
            acSp(&q);
            pub = 1;
            if (!*q) {
                wcscpy(lib, L"@typeO");
                return;
            }
        }
        (void)pub;
        if (*q == L'"') {
            q++;
            while (*q && *q != L'"') q++;
            if (*q) q++;
        } else if (!acWord(&q)) {
            wcscpy(lib, L"");
            return;
        } /* Use "파일" · Use c "x.c" */
        if (*q == L'[') {
            while (*q && *q != L']') q++;
            if (*q) q++;
        } /* matrix[2, 3] */
        if (isUse && *q == L' ') {
            const wchar_t *q2 = q;
            acSp(&q2);
            if (*q2 == L'"') {
                q = q2 + 1;
                while (*q && *q != L'"') q++;
                if (*q) q++;
            }
        } /* Use c "x.c" */
        if (!acSp(&q)) {
            wcscpy(lib, L"");
            return;
        } /* 아직 이름을 치는 중 */
        if (!*q) {
            wcscpy(lib, L"@call");
            return;
        }
        const wchar_t *c = q;
        int cl = acWord(&q);
        if (cl == 4 && !wcsncmp(c, L"call", 4) && acSp(&q) && !*q) {
            wcscpy(lib, L"");
            return;
        } /* call 뒤 = 이름 */
        if (!*q && !(cl == 4 && !wcsncmp(c, L"call", 4))) {
            wcscpy(lib, L"@call");
            return;
        }
        wcscpy(lib, isUse ? L"" : L"@expr");
        return;
    }
    /* func 이름 */
    if ((kl == 4 && !wcsncmp(k, L"func", 4)) && acSp(&q)) {
        const wchar_t *q2 = q;
        acWord(&q2);
        if (!*q2) {
            wcscpy(lib, L"");
            return;
        }
    }
    /* … save as / call 뒤 이름 */
    {
        int L2 = (int)wcslen(pre);
        while (L2 > 0 && (pre[L2 - 1] == L' ' || pre[L2 - 1] == L'\t')) L2--;
        if (L2 >= 4 && !wcsncmp(pre + L2 - 4, L"call", 4) &&
            (L2 == 4 || !(iswalnum(pre[L2 - 5]) || pre[L2 - 5] == L'_')) && L2 < (int)wcslen(pre)) {
            wcscpy(lib, L"");
            return;
        }
    }
    wcscpy(lib, L"@expr");
}

/* Ctrl+Space · 글자를 친 뒤: 지금 단어 (와 앞의 "별칭." · "obj." · "obj.id." · "리스트.") 를 보고 목록을 띄움 */
static void acManual(void) {
    if (CURD < 0 || langOf(DOCS[CURD].path) != LG_JB) return; /* 자동완성은 JB 파일만 */
    CHARRANGE cr;
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    int L;
    wchar_t *w = editTextRE(&L);
    int s = cr.cpMax;
    if (s > L) s = L;
    while (s > 0 && (iswalnum(w[s - 1]) || w[s - 1] == L'_')) s--;
    int depth, inStr, com;
    acScanPos(w, s, &depth, &inStr, &com);
    if (inStr || com || (s < cr.cpMax && iswdigit(w[s])) ||
        (s > 0 && (w[s - 1] == L')' || w[s - 1] == L']' || w[s - 1] == L'"'))) {
        free(w);
        return;
    } /* ) ] " 바로 뒤에는 이름이 올 수 없음 */
    wchar_t lib[64] = L"*";
    acDynReset();
    if (s > 0 && w[s - 1] == L'.') {
        int a = s - 1;
        while (a > 0 && (iswalnum(w[a - 1]) || w[a - 1] == L'_')) a--;
        int b = a > 0 && w[a - 1] == L'.' ? a - 1 : -1, b0 = b;
        if (b >= 0)
            while (b0 > 0 && (iswalnum(w[b0 - 1]) || w[b0 - 1] == L'_')) b0--;
        int isObj = s - 1 - a == 3 && !wcsncmp(w + a, L"obj", 3) && (a == 0 || w[a - 1] != L'.');
        int isObjId = b >= 0 && b - b0 == 3 && !wcsncmp(w + b0, L"obj", 3) && (b0 == 0 || w[b0 - 1] != L'.');
        if (isObj) { /* obj. = 오브젝트 id + 바꾸는 중인 오브젝트의 값 */
            acObjIdsOf(w, L);
            if (PROJ[0]) acObjIdsDir(PROJ, 0);
            static const wchar_t *XV[] = {L"Xscale", L"Yscale", L"Xpos", L"Ypos", L"Xvel", L"Yvel"};
            for (int i = 0; i < 6; i++) acDyn(L"@mem", XV[i], L"const", L"float", XV[i], L"");
            wcscpy(lib, L"@mem");
        } else if (isObjId) { /* obj.id. = 오브젝트 값 (Lite 의 OBJ_AC) */
            static const wchar_t *OP[][2] = {{L"Position", L"matrix[1, 2]"},
                                             {L"Scale", L"matrix[1, 2]"},
                                             {L"Color", L"string"},
                                             {L"Text", L"string"},
                                             {L"Xpos", L"float"},
                                             {L"Ypos", L"float"},
                                             {L"Xscale", L"float"},
                                             {L"Yscale", L"float"},
                                             {L"Velocity", L"matrix[1, 2]"},
                                             {L"Xvel", L"float"},
                                             {L"Yvel", L"float"},
                                             {L"IsTrigged", L"bit"},
                                             {L"TriggedId", L"string"}};
            for (int i = 0; i < (int)(sizeof OP / sizeof *OP); i++)
                acDyn(L"@mem", OP[i][0], L"var", OP[i][1], OP[i][0], L"");
            wcscpy(lib, L"@mem");
        } else if (aliasLib(w + a, s - 1 - a, lib)) { /* 별칭. = 그 라이브러리 (내장 · 프로젝트의 .jbl) */
            if (!acHasLib(lib)) {
                wchar_t want[64];
                wcscpy(want, lib);
                if (PROJ[0]) acSymsDir(PROJ, 0, 2, want);
                wcscpy(lib, NACD ? L"@mem" : L"");
            }
        } else { /* 리스트 변수. = add · insert · remove · clear · length · find */
            wchar_t nm[64];
            int nl = s - 1 - a;
            lib[0] = 0;
            if (nl > 0 && nl < 63) {
                wcsncpy(nm, w + a, nl);
                nm[nl] = 0;
                acDynBlock(w, L);
                int isList = 0;
                for (int i = 0; i < NACD; i++)
                    if (!wcscmp(ACD[i].label, nm) && wcsstr(ACD[i].detail, L"list")) isList = 1;
                acDynReset();
                if (isList) {
                    static const wchar_t *LM[][4] = {
                        {L"add", L"func", L"(x)", L"add($0)"},       {L"insert", L"func", L"(n, x)", L"insert($0)"},
                        {L"remove", L"func", L"(n)", L"remove($0)"}, {L"clear", L"func", L"()", L"clear()$0"},
                        {L"length", L"var", L"int", L"length"},      {L"find", L"func", L"(x) → int", L"find($0)"}};
                    for (int i = 0; i < 6; i++) acDyn(L"@mem", LM[i][0], LM[i][1], LM[i][2], LM[i][3], L"");
                    wcscpy(lib, L"@mem");
                }
            }
        }
    } else {
        int ls = s;
        while (ls > 0 && w[ls - 1] != L'\r') ls--;
        acCtx(w, ls, s, lib);
        /* 블록 밖 줄 처음 = Use · var · run (라이브러리: Lib · func) */
        if (!wcscmp(lib, L"*") && depth == 0) wcscpy(lib, extIs(DOCS[CURD].path, L".jbl") ? L"@topl" : L"@top");
        /* 형식 자리: 프로젝트의 Type 이름도 */
        else if (!wcscmp(lib, L"*") || !wcscmp(lib, L"@expr") || !wcscmp(lib, L"@type") || !wcscmp(lib, L"@typeO"))
            acDynBlock(w, L);
    }
    free(w);
    if (lib[0]) acShow(lib, s);
}

/* 글자를 친 뒤 */
static void acAfterChar(wchar_t ch) {
    if (CURD >= 0 && langOf(DOCS[CURD].path) != LG_JB) return; /* js · C · … 에서는 JB 목록을 내지 않음 */
    if (acOpen() && ch != L' ') {
        acRefilter();
        if (acOpen()) return;
    } /* 목록이 닫혔으면 (예: '.') 이 글자로 다시 봄 */
    if (ch == L' ') { /* 띄어쓰기는 앞을 먼저 봄 ("var" 목록의 "var public" 이 남아 형식 목록을 가리지 않게) */
        int wasOpen = acOpen(); /* "Use " 를 치자마자 라이브러리 목록 (예전: 첫 글자를 쳐야 나옴) */
        CHARRANGE cr;
        SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
        int ln = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax),
            ls = (int)SendMessageW(hEdit, EM_LINEINDEX, ln, 0), n = cr.cpMax - ls;
        if (n > 0 && n < 200 && CURD >= 0 && !DOCS[CURD].ro) {
            wchar_t t[208];
            TEXTRANGEW tr = {{ls, cr.cpMax}, t};
            int got = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
            t[got < 0 ? 0 : got] = 0;
            int inStr = 0;
            for (int i = 0; i < got; i++) {
                if (!inStr && t[i] == L'/' && t[i + 1] == L'/') return;
                if (t[i] == L'"' && (i == 0 || t[i - 1] != L'\\')) inStr = !inStr;
            }
            if (inStr) return;
            /* Use ␣ · var ␣ · 이름 ␣ 뒤 */
            wchar_t lib[64];
            acCtx(t, 0, got, lib);
            if (!wcscmp(lib, L"@lib") || !wcscmp(lib, L"@type") || !wcscmp(lib, L"@typeO") || !wcscmp(lib, L"@call") ||
                !wcscmp(lib, L"@run")) {
                acClose();
                acDynReset();
                if (lib[1] == L't') {
                    int L2;
                    wchar_t *w2 = editTextRE(&L2);
                    acDynBlock(w2, L2);
                    free(w2);
                }
                acShow(lib, cr.cpMax);
                return;
            }
        }
        if (wasOpen) acRefilter();
        return;
    }
    /* 단어를 치는 동안 · 점 뒤 (주석 · 문자열 · 숫자는 acManual 이 뺌) */
    if (iswalpha(ch) || ch == L'_' || ch == L'.') {
        acManual();
        return;
    }
}
