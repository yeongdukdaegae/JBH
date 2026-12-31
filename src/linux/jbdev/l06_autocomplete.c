/* l06_autocomplete.c — 자동완성
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static const char *LANGC = "ko";

static void acLoad(void) {
    if (ACLOADED) {
        return;
    }
    ACLOADED = 1;
    char p[4200];
    snprintf(p, sizeof p, "%s/ac-%s.txt", NATDIR, LANGC);
    FILE *f = fopen(p, "rb");
    if (!f) {
        snprintf(p, sizeof p, "%s/ac-ko.txt", NATDIR);
        f = fopen(p, "rb");
    }
    if (!f) {
        logf_("⚠ 자동완성 목록을 찾지 못했습니다: %s", NATDIR);
        return;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    ACBUF = xmalloc((size_t)n + 1);
    n = (long)fread(ACBUF, 1, (size_t)n, f);
    fclose(f);
    ACBUF[n] = 0;
    int cap = 0;
    for (char *ln = ACBUF; ln && *ln;) {
        char *e = strchr(ln, '\n');
        if (e) *e = 0;
        if (e && e > ln && e[-1] == '\r') e[-1] = 0;
        char *fld[6] = {0};
        int k = 0;
        fld[k++] = ln;
        for (char *q = ln; *q && k < 6; q++)
            if (*q == '\t') {
                *q = 0;
                fld[k++] = q + 1;
            }
        if (k >= 3 && *fld[1]) {
            if (NACI == cap) {
                cap = cap ? cap * 2 : 512;
                ACI = xrealloc(ACI, sizeof(AcItem) * cap);
            }
            ACI[NACI++] =
                (AcItem){fld[0], fld[1], fld[2], k > 3 ? fld[3] : "", k > 4 ? fld[4] : "", k > 5 ? fld[5] : ""};
        }
        ln = e ? e + 1 : NULL;
    }
    plAcAppend(); /* 플러그인 자동완성 (complete) */
}

static const char *acdStr(const char *s, size_t n) {
    if (ACDN + (int)n + 1 > (int)sizeof ACDBUF) return "";
    char *d = ACDBUF + ACDN;
    memcpy(d, s, n);
    d[n] = 0;
    ACDN += (int)n + 1;
    return d;
}

/* 지금 파일: var … call 이름 · func … 이름( · Type 이름 · Use 라이브러리 call 별칭 (별칭 표는 ACALIAS) */
static void acScanDoc(void) {
    NACD = 0;
    ACDN = 0;
    static const char *TYPES[] = {"int", "float", "string", "bit", "list", "compound", "matrix", "data", NULL};
    for (int i = 0; TYPES[i]; i++) ACD[NACD++] = (AcItem){"@type", TYPES[i], "type", "", "", "형식"};
    static const char *TOPS[][3] = {/* 블록 밖 줄 처음 — @top = .jb · @topl = .jbl */
                                    {"@top", "Use", "Use $0"},
                                    {"@top", "var", "var $0"},
                                    {"@top", "var public", "var public $0"},
                                    {"@top", "run", "run{\\n    $0\\n}"},
                                    {"@top", "func", "func $0(){\\n    \\n}"},
                                    {"@top", "Type", "Type $0{\\n    var \\n}"},
                                    {"@topl", "Lib", "Lib id $0;"},
                                    {"@topl", "Use", "Use $0"},
                                    {"@topl", "var", "var $0"},
                                    {"@topl", "var public", "var public $0"},
                                    {"@topl", "func", "func $0(){\\n    \\n}"},
                                    {"@topl", "Type", "Type $0{\\n    var \\n}"}};
    for (size_t i = 0; i < sizeof TOPS / sizeof *TOPS; i++)
        ACD[NACD++] = (AcItem){TOPS[i][0], TOPS[i][1], "snippet", "", TOPS[i][2], ""};
    ACD[NACD++] = (AcItem){"@typeP", "public", "keyword", "", "public ", "여러 파일이 같이 쓰는 변수"};
    size_t n = blen();
    char *t = xmalloc(n + 1);
    for (size_t i = 0; i < n; i++) t[i] = bat(i);
    t[n] = 0;
    for (char *ln = t; ln && *ln && NACD < 590;) {
        char *e = strchr(ln, '\n');
        if (e) *e = 0;
        char *p = ln;
        while (*p == ' ' || *p == '\t') p++;
        char *c = strstr(p, " call ");
        if (!strncmp(p, "var ", 4) && c) {
            char *nm = c + 6;
            while (*nm == ' ') nm++;
            size_t k = 0;
            while (isId((unsigned char)nm[k])) k++;
            if (k) {
                char det[80];
                size_t dl = (size_t)(c - p - 4);
                if (dl > 70) dl = 70;
                memcpy(det, p + 4, dl);
                det[dl] = 0;
                ACD[NACD++] =
                    (AcItem){"@dyn", acdStr(nm, k),   strstr(p, "public") ? "pub" : "var", acdStr(det, strlen(det)),
                             "",     "이 파일의 변수"};
            }
        } else if (!strncmp(p, "func ", 5)) {
            char *par = strchr(p, '(');
            if (par) {
                char *q = par;
                while (q > p && q[-1] == ' ') q--;
                char *b0 = q;
                while (b0 > p && isId((unsigned char)b0[-1])) b0--;
                if (q > b0) {
                    char *pe = strchr(par, ')');
                    size_t pl = pe ? (size_t)(pe - par + 1) : 1;
                    if (pl > 70) pl = 70;
                    char nm[128];
                    size_t k = (size_t)(q - b0);
                    if (k > 120) k = 120;
                    memcpy(nm, b0, k);
                    nm[k] = 0;
                    char ins[160];
                    snprintf(ins, sizeof ins, "%s($0)", nm);
                    ACD[NACD++] = (AcItem){
                        "@dyn", acdStr(nm, k), "func", acdStr(par, pl), acdStr(ins, strlen(ins)), "이 파일의 함수"};
                }
            }
        }
        /* run call 이름 loadedAtStart { — 이름(); 으로 부름 */
        else if (!strncmp(p, "run ", 4) && c && strstr(p, "loadedAtStart")) {
            char *nm = c + 6;
            while (*nm == ' ') nm++;
            size_t k = 0;
            while (isId((unsigned char)nm[k])) k++;
            if (k && k < 100) {
                char ins[128];
                snprintf(ins, sizeof ins, "%.*s();", (int)k, nm);
                ACD[NACD++] =
                    (AcItem){"@dyn", acdStr(nm, k), "func", "()", acdStr(ins, strlen(ins)), "run … loadedAtStart"};
            }
        } else if (!strncmp(p, "Type ", 5)) {
            char *nm = p + 5;
            while (*nm == ' ') nm++;
            size_t k = 0;
            while (isId((unsigned char)nm[k])) k++;
            if (k) {
                ACD[NACD++] = (AcItem){"@type", acdStr(nm, k), "type", "", "", "사용자 정의 타입"};
                ACD[NACD++] = (AcItem){"@dyn", ACD[NACD - 1].label, "type", "(필드, …)", "", "사용자 정의 타입"};
            }
        }
        ln = e ? e + 1 : NULL;
    }
    free(t);
}

static int acAlias(const char *al, size_t an, char *lib, size_t ln) { /* Use 라이브러리 call 별칭; → 라이브러리 */
    size_t n = blen();
    for (int l = 0; l < B.nl; l++) {
        size_t s0 = B.ls[l], e = lineEnd(l);
        char t[256];
        size_t k = 0;
        for (size_t i = s0; i < e && k < 255; i++) t[k++] = bat(i);
        t[k] = 0;
        (void)n;
        char *p = t;
        while (*p == ' ') p++;
        if (strncmp(p, "Use ", 4)) continue;
        char lb[64], a2[64];
        if (sscanf(p + 4, "%63s call %63[^; ]", lb, a2) == 2 && strlen(a2) == an && !strncmp(a2, al, an)) {
            snprintf(lib, ln, "%s", lb);
            return 1;
        }
    }
    return 0;
}

/* run 과 { 사이 (꾸밈말 자리): 1 = 꾸밈말 목록 (@run) · 2 = run call 뒤 (이름을 지음) · 0 = 아님 (괄호 · 문자열 안 ·
 * { 뒤) · 이미 쓴 꾸밈말은 RUNHAS 에 */
static char RUNHAS[260];

static int acRunCtx(const char *p) {
    while (*p == ' ' || *p == '\t') p++;
    if (strncmp(p, "run", 3) || (p[3] != ' ' && p[3] != '\t')) return 0;
    int str = 0, d = 0, o = 0;
    char last = 0;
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
    return o >= 4 && !strncmp(RUNHAS + o - 4, "call", 4) && (o == 4 || !isId((unsigned char)RUNHAS[o - 5])) ? 2 : 1;
}

static int acRunHas(const char *k) {
    size_t n = strlen(k);
    for (const char *q = RUNHAS; (q = strstr(q, k)); q += n)
        if ((q == RUNHAS || !isId((unsigned char)q[-1])) && !isId((unsigned char)q[n])) return 1;
    return 0;
}

static int acRunOk(const char *k) { /* 같은 꾸밈말은 한 번 · 같이 못 쓰는 짝은 뺌 */
    static const char *X[][2] = {
        {"belongObj", "belongClass"},   {"isCloned", "belongClass"},       {"setCore", "setMultiCore"},
        {"loadedAtStart", "belongObj"}, {"loadedAtStart", "belongClass"},  {"loadedAtStart", "isCloned"},
        {"loadedAtStart", "setCore"},   {"loadedAtStart", "setMultiCore"}, {"loadedAtStart", "setVirtualCore"}};
    if (acRunHas(k)) return 0;
    for (int i = 0; i < (int)(sizeof X / sizeof *X); i++)
        for (int s = 0; s < 2; s++)
            if (!strcmp(k, X[i][s]) && acRunHas(X[i][!s])) return 0;
    return 1;
}

static int acWant(const AcItem *a) {
    const char *l = a->lib;
    if (!strcmp(ACLIB, "*")) return !strcmp(l, "jawbreaker") || !strcmp(l, "@stmt") || !strcmp(l, "@dyn");
    if (!strcmp(ACLIB, "@expr")) return !strcmp(l, "jawbreaker") || !strcmp(l, "@dyn");
    if (!strcmp(ACLIB, "@type")) return !strcmp(l, "@type") || !strcmp(l, "@typeP");
    if (!strcmp(ACLIB, "@run")) return !strcmp(l, "@run") && acRunOk(a->label);
    return !strcmp(l, ACLIB);
}

static int acCmp(const void *x, const void *y) {
    const AcItem *a = acAt(*(const int *)x), *b = acAt(*(const int *)y);
    int r =
        ACK[acKind(a->kind) < 12 ? acKind(a->kind) : 11].rank - ACK[acKind(b->kind) < 12 ? acKind(b->kind) : 11].rank;
    if (r) return r;
    r = strcasecmp(a->label, b->label);
    return r ? r : *(const int *)x - *(const int *)y;
}

static void acFill(const char *pre) { /* 그대로 앞 · 대소문자 무시 앞 · 가운데 — 차례로 */
    NACSH = 0;
    size_t pl = strlen(pre);
    for (int pass = 0; pass < 3; pass++) {
        int from = NACSH;
        for (int i = 0; i < NACI + NACD && NACSH < 400; i++) {
            AcItem *a = acAt(i);
            if (!acWant(a)) continue;
            int exact = pl && !strncmp(a->label, pre, pl), pref = !strncasecmp(a->label, pre, pl),
                in = !pref && pl && strcasestr(a->label, pre);
            if (pass == 0 ? !exact : pass == 1 ? !pref || exact : !in) continue;
            int dup = 0;
            for (int k = 0; k < NACSH; k++)
                if (!strcmp(acAt(ACSH[k])->label, a->label)) {
                    dup = 1;
                    break;
                }
            if (!dup) ACSH[NACSH++] = i;
        }
        qsort(ACSH + from, (size_t)(NACSH - from), sizeof(int), acCmp);
    }
}

static void acPaint(void);

static void acClose(void) {
    if (!ACON) return;
    ACON = 0;
    STATUSMSG[0] = 0;
    paintAll();
}

static void acPrefix(char *pre, size_t pn) {
    size_t n = CUR > ACSTART ? CUR - ACSTART : 0;
    if (n >= pn) n = pn - 1;
    for (size_t i = 0; i < n; i++) pre[i] = bat(ACSTART + i);
    pre[n] = 0;
}

static void acStatus(void) {
    if (!NACSH) return;
    AcItem *a = acAt(ACSH[ACSEL]);
    snprintf(STATUSMSG, sizeof STATUSMSG, "%s %s — %s", a->label, a->detail, a->doc);
}

static void acRefresh(void) {
    char pre[128];
    acPrefix(pre, sizeof pre);
    acFill(pre);
    if (!NACSH) {
        acClose();
        return;
    }
    ACSEL = 0;
    ACTOP = 0;
    acStatus();
    redrawEditor();
    acPaint();
}

static int acTop(void) { /* 커서가 블록 밖인지 */
    int d = 0, s = 0;
    for (size_t i = 0; i < CUR; i++) {
        char c = bat(i);
        if (s) {
            if (c == '\\') i++;
            else if (c == '"' || c == '\n') s = 0;
            continue;
        }
        if (c == '"') s = 1;
        else if (c == '/' && bat(i + 1) == '/') {
            while (i < CUR && bat(i) != '\n') i++;
        } else if (c == '{') d++;
        else if (c == '}' && d) d--;
    }
    return !d;
}

/* manual 2 = 띄어쓰기를 친 뒤 (run ␣ · Use ␣ · var ␣ 에서만) · 커서 앞 낱말 · 문맥을 보고 목록을 엶 (열렸으면 1) */
static int acOpen(int manual) {
    if (CURD < 0) return 0;
    acLoad();
    size_t ws = CUR;
    while (ws > 0 && isId((unsigned char)bat(ws - 1))) ws--;
    int l = lineOf(CUR);
    size_t ls = B.ls[l];
    if (!manual && CUR - ws < 1 && !(ws > ls && bat(ws - 1) == '.')) return 0;
    if (ws > ls && (bat(ws - 1) == ')' || bat(ws - 1) == ']' || bat(ws - 1) == '"'))
        return 0; /* ) ] " 바로 뒤에는 이름이 올 수 없음 */
    char lib[64] = "";
    if (ws > ls && bat(ws - 1) == '.') { /* 별칭. */
        size_t a = ws - 1;
        while (a > ls && isId((unsigned char)bat(a - 1))) a--;
        char al[64];
        size_t an = ws - 1 - a;
        if (!an || an > 60) return 0;
        for (size_t i = 0; i < an; i++) {
            al[i] = bat(a + i);
        }
        al[an] = 0;
        if (!acAlias(al, an, lib, sizeof lib)) {
            if (!strcmp(al, "jaw") || !strcmp(al, "jawbreaker")) snprintf(lib, sizeof lib, "jawbreaker");
            else return 0;
        }
    } else {
        char before[128];
        size_t k = 0;
        for (size_t i = ls; i < ws && k < 127; i++) before[k++] = bat(i);
        before[k] = 0;
        int rc = acRunCtx(before);
        if (rc == 2) return 0;
        char *b = before;
        while (*b == ' ' || *b == '\t') b++;
        size_t bl = strlen(b);
        while (bl && (b[bl - 1] == ' ' || b[bl - 1] == '\t')) b[--bl] = 0;
        if (rc) snprintf(lib, sizeof lib, "@run");
        else if (!*b) {
            const char *dp = DOCS[CURD].path;
            size_t dl = strlen(dp);
            int isLib = dl > 4 && !strcasecmp(dp + dl - 4, ".jbl");
            snprintf(lib, sizeof lib, "%s", !acTop() ? "*" : isLib ? "@topl" : "@top");
        } else if (!strcmp(b, "Use") || !strcmp(b, "use")) snprintf(lib, sizeof lib, "@lib");
        else if (!strcmp(b, "var") || !strcmp(b, "var public")) snprintf(lib, sizeof lib, "@type");
        else if (b[bl - 1] == '"' || strchr(b, '/') == b + bl - 1) return 0;
        else snprintf(lib, sizeof lib, "@expr");
        /* 문자열 · 주석 안이면 열지 않음 */
        int q = 0;
        for (size_t i = 0; i < bl; i++) {
            if (b[i] == '"') q = !q;
            if (!q && b[i] == '/' && b[i + 1] == '/') return 0;
        }
        if (q) return 0;
    }
    if (manual == 2 && strcmp(lib, "@run") && strcmp(lib, "@lib") && strcmp(lib, "@type")) return 0;
    acScanDoc();
    snprintf(ACLIB, sizeof ACLIB, "%s", lib);
    ACSTART = ws;
    ACON = 1;
    char pre[128];
    acPrefix(pre, sizeof pre);
    acFill(pre);
    if (!NACSH) {
        ACON = 0;
        return 0;
    }
    ACSEL = 0;
    ACTOP = 0;
    acStatus();
    drawStatus();
    acPaint();
    return 1;
}

#define AC_RH US(26)
#define AC_W US(500)

enum { AC_ROWS = 9 };

static int ACX, ACY, ACH;

static void acPaint(void) {
    if (!ACON || !fb) return;
    int row = lineOf(ACSTART) - TOP, n = NACSH < AC_ROWS ? NACSH : AC_ROWS;
    ACH = n * AC_RH + US(4);
    ACX = EX + gutW() + US(4) + colOf(ACSTART) * CW - US(26);
    ACY = EY + (row + 1) * LH + US(4);
    if (ACY + ACH > H - SBH) ACY = EY + row * LH - ACH - US(4); /* 아래에 자리가 없으면 위로 */
    if (ACX + AC_W > W) {
        ACX = W - AC_W;
    }
    if (ACX < 0) ACX = 0;
    if (ACSEL < ACTOP) {
        ACTOP = ACSEL;
    }
    if (ACSEL >= ACTOP + n) ACTOP = ACSEL - n + 1;
    fill(ACX, ACY, AC_W, ACH, TH.panel);
    frameRect(ACX, ACY, AC_W, ACH, TH.deep);
    clip(ACX + US(1), ACY + US(1), AC_W - US(2), ACH - US(2));
    for (int r = 0; r < n && ACTOP + r < NACSH; r++) {
        AcItem *a = acAt(ACSH[ACTOP + r]);
        int y = ACY + US(2) + r * AC_RH, k = acKind(a->kind);
        if (ACTOP + r == ACSEL) roundRect(ACX + US(3), y, AC_W - US(6), AC_RH, US(4), TH.accent2);
        const char *ic = k < 12 ? ACK[k].ic : "·";
        uint32_t ic_c = k < 12 ? ACK[k].c : TH.dim;
        drawText(FT_BOLD, ACX + US(10) + (US(18) - textW(FT_BOLD, ic)) / 2, y, AC_RH, ic, ic_c);
        int x = drawText(FT_UI, ACX + US(36), y, AC_RH, a->label, TH.text);
        drawText(FT_UI, x + US(8), y, AC_RH, a->detail, TH.dim);
    }
    noclip();
    damage(ACX, ACY, AC_W, ACH);
}

static void typeText(const char *s, size_t n);
static void key2(KeySym ks, unsigned st, const char *txt, int tn);

static void acAccept(void) {
    if (!ACON || !NACSH) {
        acClose();
        return;
    }
    AcItem *a = acAt(ACSH[ACSEL]);
    const char *src = a->ins && *a->ins ? a->ins : a->label;
    int l = lineOf(ACSTART);
    size_t ls = B.ls[l];
    char ind[64];
    int ni = 0;
    for (size_t i = ls; i < blen() && ni < 63 && (bat(i) == ' ' || bat(i) == '\t'); i++) ind[ni++] = bat(i);
    size_t sl = strlen(src);
    char *out = xmalloc(sl * (size_t)(ni + 2) + 2);
    size_t o = 0, caret = (size_t)-1;
    out[0] = 0;
    for (size_t i = 0; i < sl; i++) {
        if (src[i] == '$' && src[i + 1] == '0') {
            caret = o;
            i++;
            continue;
        }
        if (src[i] == '\\' && src[i + 1] == 'n') {
            out[o++] = '\n';
            for (int q = 0; q < ni; q++) out[o++] = ind[q];
            i++;
            continue;
        }
        out[o++] = src[i];
    }
    ACON = 0;
    STATUSMSG[0] = 0;
    UNGROUP++;
    SEL = ACSTART;
    typeText(out, o);
    UNGROUP++; /* 앞 낱말을 고른 것처럼 바꿈 */
    if (caret != (size_t)-1) {
        CUR = ACSTART + caret;
        WANTCOL = -1;
    }
    free(out);
    paintAll();
}

static int acKey(KeySym ks) { /* 목록이 열렸을 때 먹은 키면 1 */
    if (!ACON) return 0;
    switch (ks) {
        case XK_Up:
            ACSEL = ACSEL > 0 ? ACSEL - 1 : NACSH - 1;
            acStatus();
            drawStatus();
            acPaint();
            return 1;
        case XK_Down:
            ACSEL = ACSEL + 1 < NACSH ? ACSEL + 1 : 0;
            acStatus();
            drawStatus();
            acPaint();
            return 1;
        case XK_Page_Up:
            ACSEL = ACSEL > AC_ROWS ? ACSEL - AC_ROWS : 0;
            acStatus();
            drawStatus();
            acPaint();
            return 1;
        case XK_Page_Down:
            ACSEL = ACSEL + AC_ROWS < NACSH ? ACSEL + AC_ROWS : NACSH - 1;
            acStatus();
            drawStatus();
            acPaint();
            return 1;
        case XK_Return:
        case XK_KP_Enter:
        case XK_Tab: acAccept(); return 1;
        case XK_Escape: acClose(); return 1;
    }
    return 0;
}
