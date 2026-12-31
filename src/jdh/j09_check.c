/* j09_check.c — 다른 언어 파일의 문법 검사 (jdh check)
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- 다른 언어 파일의 문법 검사 (jdh check) — 오류는 "✖ 파일:줄  메시지" (JawBreaker Dev. 가 두 번 누르면 그 줄로)
 *   C · C++ = JDH 의 zig (cc -fsyntax-only · sdk 의 jdh.h 를 찾음) · js = node --check · py = python 의 ast · php =
 *     php -l · json = jdh 의 읽개
 *   C# · 검사기 (node · python) 가 없을 때 = 괄호 · 따옴표 짝 (brCheck — 웹 판 에디터의 brCheck 와 같은 규칙) */
static int haveCmd(const char *name) {
#ifdef _WIN32
    char *c = fmtdup("where %s >nul 2>nul", name);
#else
    char *c = fmtdup("command -v %s >/dev/null 2>&1", name);
#endif
    int r = system(c);
    free(c);
    return r == 0;
}

static char *capture(const char *pd, const char *cmd, int *code) { /* 명령의 출력 (표준 출력 + 오류) */
    {
        char *d = fmtdup("%s/build/jdh", pd);
        mkdirs(d);
        free(d);
    }

    char *tmp = fmtdup("%s/build/jdh/check-out.txt", pd);
    char *full = fmtdup("%s > \"%s\" 2>&1", cmd, tmp);
    int r = run(full);
    free(full);
    size_t n;
    char *o = (char *)readAll(tmp, &n);
    remove(tmp);
    free(tmp);
    if (code) *code = r;
    return o ? o : xdup("");
}

/* 괄호 ( [ { 와 따옴표의 짝 — lang 'c' = C · C++ · C# · JS (// 와 슬래시-별 주석 · ' " ` 문자열) · 'p' = Python (#
 * 주석 · 세 따옴표) · 돌려줌 = 문제 줄 (0 = 없음) */
static int brCheck(const char *t, char lang, char *msg, size_t mn) {
    char st[512];
    int sl[512], sp = 0, ln = 1;
    for (const char *p = t; *p; p++) {
        if (*p == '\n') {
            ln++;
            continue;
        }
        if (lang == 'c' && p[0] == '/' && p[1] == '/') {
            while (p[1] && p[1] != '\n') p++;
            continue;
        }
        if (lang == 'c' && p[0] == '/' && p[1] == '*') {
            int l0 = ln;
            p += 2;
            while (*p && !(p[0] == '*' && p[1] == '/')) {
                if (*p == '\n') ln++;
                p++;
            }
            if (!*p) {
                snprintf(msg, mn, "여러 줄 주석이 닫히지 않았습니다");
                return l0;
            }
            p++;
            continue;
        }
        if (lang == 'p' && *p == '#') {
            while (p[1] && p[1] != '\n') p++;
            continue;
        }
        if (lang == 'p' && (p[0] == '\'' || p[0] == '"') && p[1] == p[0] && p[2] == p[0]) {
            char q = *p;
            int l0 = ln;
            p += 3;
            while (*p && !(p[0] == q && p[1] == q && p[2] == q)) {
                if (*p == '\n') ln++;
                p++;
            }
            if (!*p) {
                snprintf(msg, mn, "%c%c%c 문자열이 닫히지 않았습니다", q, q, q);
                return l0;
            }
            p += 2;
            continue;
        }
        if (*p == '"' || *p == '\'' || (*p == '`' && lang == 'c')) {
            char q = *p;
            int l0 = ln;
            p++;
            while (*p && *p != q) {
                if (*p == '\\' && p[1]) p++;
                else if (*p == '\n') {
                    if (q != '`') {
                        snprintf(msg, mn, "%c 문자열이 그 줄에서 닫히지 않았습니다", q);
                        return l0;
                    }
                    ln++;
                }
                p++;
            }
            if (!*p) {
                snprintf(msg, mn, "%c 문자열이 닫히지 않았습니다", q);
                return l0;
            }
            continue;
        }
        if (*p == '(' || *p == '[' || *p == '{') {
            if (sp < 512) {
                st[sp] = *p;
                sl[sp] = ln;
            }
            sp++;
            continue;
        }
        if (*p == ')' || *p == ']' || *p == '}') {
            char want = *p == ')' ? '(' : *p == ']' ? '[' : '{';
            if (!sp) {
                snprintf(msg, mn, "'%c' 에 맞는 여는 괄호가 없습니다", *p);
                return ln;
            }
            sp--;
            if (sp < 512 && st[sp] != want) {
                snprintf(msg, mn, "'%c' 가 %d 줄의 '%c' 와 짝이 맞지 않습니다", *p, sl[sp], st[sp]);
                return ln;
            }
        }
    }
    if (sp) {
        int k = sp > 512 ? 511 : sp - 1;
        snprintf(msg, mn, "'%c' 가 닫히지 않았습니다", st[k]);
        return sl[k];
    }
    return 0;
}

static const char *PYCHK = /* python 검사 (build/jdh/pychk.py) — 문법 오류면 "JBLINE 줄 글" */
    "import ast, sys\n"
    "try:\n"
    "    ast.parse(open(sys.argv[1], encoding='utf-8-sig').read(), sys.argv[1])\n"
    "except SyntaxError as e:\n"
    "    print('JBLINE', e.lineno or 1, e.msg); sys.exit(1)\n";

static int chkOne(const char *pd, const char *rel, const char *sdk, int *skipped) {
    char *fp = fmtdup("%s/%s", pd, rel);
    size_t n;
    char *t = (char *)readAll(fp, &n);
    if (!t) {
        free(fp);
        return 0;
    }
    int bad = 0, ln = 0;
    char msg[512] = "";
    int isC = endsWith(rel, ".c") || endsWith(rel, ".h"), isCpp = endsWith(rel, ".cpp") || endsWith(rel, ".cc") ||
                                                                  endsWith(rel, ".cxx") || endsWith(rel, ".hpp") ||
                                                                  endsWith(rel, ".hh");
    int isJs = endsWith(rel, ".js") || endsWith(rel, ".mjs") || endsWith(rel, ".cjs"), isPy = endsWith(rel, ".py");
    if (endsWith(rel, ".json")) {
        const char *err = NULL;
        JV *j = jparse(t, &err, &ln);
        if (!j) {
            snprintf(msg, sizeof msg, "JSON: %s", err);
            bad = 1;
        }
    } else if (isC || isCpp) {
        char *zig = zigCmd();
        int code;
        const char *xl = endsWith(rel, ".h") ? " -x c" : endsWith(rel, ".hpp") || endsWith(rel, ".hh") ? " -x c++" : "";
        /* -fsyntax-only 은 zig 가 오류 없이도 실패를 알려서, 목적 파일까지 컴파일함 */
        char *ob = fmtdup("%s/build/jdh/syntax.o", pd);
        {
            char *d = fmtdup("%s/build/jdh", pd);
            mkdirs(d);
            free(d);
        }
        char *cmd = fmtdup("%s %s -c -w%s -I\"%s\" -I\"%s/lib\" -o \"%s\" \"%s\"", zig, isCpp ? "c++" : "cc", xl, sdk,
                           pd, ob, fp);
        char *o = capture(pd, cmd, &code);
        free(cmd);
        free(zig);
        remove(ob);
        free(ob);
        if (code) {
            for (char *l = o; *l && !bad;) { /* 경로:줄:열: error: 글 */
                char *e = strchr(l, '\n');
                if (e) *e = 0;
                char *er = strstr(l, ": error: ");
                if (er) {
                    char *q = er - 1;
                    while (q > l && *q != ':') q--; /* :열 */
                    char *q2 = q - 1;
                    while (q2 > l && *q2 != ':') q2--; /* :줄 */
                    ln = q2 > l ? atoi(q2 + 1) : 0;
                    snprintf(msg, sizeof msg, "%s", er + 9);
                    bad = 1;
                }
                if (!e) break;
                l = e + 1;
            }
            if (!bad) {
                char *f = o;
                while (*f == '\n' || *f == '\r') f++;
                snprintf(msg, sizeof msg, "C 컴파일러: %.300s",
                         *f ? f : "알 수 없는 오류 (zig 가 있는지 확인하십시오)");
                ln = 1;
                bad = 1;
            }
        }
        free(o);
    } else if (isJs || isPy) {
        const char *tool = NULL;
        if (isJs) tool = haveCmd("node") ? "node" : NULL;
#ifdef _WIN32
        else tool = haveCmd("py") ? "py -3" : haveCmd("python") ? "python" : NULL;
#else
        else tool = haveCmd("python3") ? "python3" : haveCmd("python") ? "python" : NULL;
#endif
        if (!tool) {
            (*skipped)++;
            ln = brCheck(t, isPy ? 'p' : 'c', msg, sizeof msg);
            bad = ln > 0;
        } else {
            char *cmd;
            if (isJs) cmd = fmtdup("node --check \"%s\"", fp);
            else {
                char *sc = fmtdup("%s/build/jdh/pychk.py", pd);
                {
                    char *d = fmtdup("%s/build/jdh", pd);
                    mkdirs(d);
                    free(d);
                }
                writeAll(sc, PYCHK, strlen(PYCHK));
                cmd = fmtdup("%s \"%s\" \"%s\"", tool, sc, fp);
                free(sc);
            }
            int code;
            char *o = capture(pd, cmd, &code);
            free(cmd);
            if (code) {
                bad = 1;
                ln = 1;
                if (isPy) {
                    char *q = strstr(o, "JBLINE ");
                    if (q) {
                        ln = atoi(q + 7);
                        char *m = strchr(q + 7, ' ');
                        if (m) {
                            char *e = strchr(m, '\n');
                            if (e) *e = 0;
                            snprintf(msg, sizeof msg, "%s", m + 1);
                        }
                    } else snprintf(msg, sizeof msg, "python: %.300s", o);
                } else { /* node --check: 첫 줄 = 경로:줄 · 아래 SyntaxError: 글 */
                    char *e = strchr(o, '\n');
                    if (e) {
                        *e = 0;
                        char *c = strrchr(o, ':');
                        if (c) ln = atoi(c + 1);
                        *e = '\n';
                    }
                    char *se = strstr(o, "SyntaxError: ");
                    if (!se) se = strstr(o, "Error: ");
                    if (se) {
                        char *e2 = strchr(se, '\n');
                        if (e2) *e2 = 0;
                        snprintf(msg, sizeof msg, "%s", se);
                    } else snprintf(msg, sizeof msg, "node: %.300s", o);
                    if (ln <= 0) ln = 1;
                }
            }
            free(o);
        }
    } else if (endsWith(
                   rel,
                   ".php")) { /* php -l: "PHP Parse error:  글 in 경로 on line 줄" (php 가 없으면 괄호 · 따옴표 짝) */
        if (!haveCmd("php")) {
            (*skipped)++;
            ln = brCheck(t, 'c', msg, sizeof msg);
            bad = ln > 0;
        } else {
            char *cmd = fmtdup("php -n -l \"%s\"", fp);
            int code;
            char *o = capture(pd, cmd, &code);
            free(cmd);
            if (code) {
                bad = 1;
                ln = 1;
                char *pe = strstr(o, "error: ");
                char *on = strstr(o, " on line ");
                if (on) ln = atoi(on + 9);
                if (pe) {
                    pe += 7;
                    while (*pe == ' ') pe++;
                    char *in = strstr(pe, " in ");
                    if (in && (!on || in < on)) *in = 0;
                    else {
                        char *e = strchr(pe, '\n');
                        if (e) *e = 0;
                    }
                    snprintf(msg, sizeof msg, "%s", pe);
                } else snprintf(msg, sizeof msg, "php: %.300s", o);
                if (ln <= 0) ln = 1;
            }
            free(o);
        }
    } else if (endsWith(rel, ".cs")) {
        (*skipped)++;
        ln = brCheck(t, 'c', msg, sizeof msg);
        bad = ln > 0;
    }
    if (bad) {
        for (char *q = msg; *q; q++)
            if (*q == '\r' || *q == '\n') *q = ' ';
        printf("✖ %s:%d  %s\n", rel, ln > 0 ? ln : 1, msg);
        fflush(stdout);
    }
    free(t);
    free(fp);
    return bad;
}

/* 검사할 파일 (build · ext · _data · node_modules · __pycache__ · 숨긴 것 빼고) */
static void allScan(const char *root, const char *rel, PList *pl) {
    char *dir = *rel ? fmtdup("%s/%s", root, rel) : xdup(root);
    DIR *d = opendir(dir);
    if (!d) {
        free(dir);
        return;
    }
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char *r2 = *rel ? fmtdup("%s/%s", rel, e->d_name) : xdup(e->d_name), *f2 = fmtdup("%s/%s", root, r2);
        if (isDir(f2)) {
            if ((!*rel && (!strcmp(e->d_name, "build") || !strcmp(e->d_name, "ext") || endsWith(e->d_name, "_data"))) ||
                !strcmp(e->d_name, "node_modules") || !strcmp(e->d_name, "__pycache__"))
                free(r2);
            else {
                allScan(root, r2, pl);
                free(r2);
            }
        } else {
            pl->path = realloc(pl->path, sizeof(char *) * (pl->n + 1));
            pl->path[pl->n++] = r2;
        }
        free(f2);
    }
    closedir(d);
    free(dir);
}

static int chkExt(const char *r) {
    static const char *X[] = {".json", ".c",   ".h",   ".cpp", ".cc",  ".cxx", ".hpp", ".hh",
                              ".js",   ".mjs", ".cjs", ".py",  ".php", ".cs",  NULL};
    for (int i = 0; X[i]; i++)
        if (endsWith(r, X[i])) return 1;
    return 0;
}

static int chkFiles(const char *pd, const char *only) { /* 돌려줌: 오류가 난 파일 수 */
    char *sdk = sdkDir();
    if (!sdk) sdk = xdup(".");
    PList pl = {NULL, 0};
    if (only) {
        pl.path = malloc(sizeof(char *));
        pl.path[0] = xdup(only);
        pl.n = 1;
    } else allScan(pd, "", &pl);
    if (pl.n > 1) qsort(pl.path, pl.n, sizeof(char *), cmpStr);
    int bad = 0, nchk = 0, skipped = 0;
    for (int i = 0; i < pl.n; i++)
        if (chkExt(pl.path[i])) {
            nchk++;
            bad += chkOne(pd, pl.path[i], sdk, &skipped);
        }
    if (nchk)
        printf("%s 다른 언어 파일 %d개 검사 · %s%s\n", bad ? "✖" : "✔", nchk, bad ? "오류가 있습니다" : "문제 없음",
               skipped ? " (C# · 검사기 (node · python · php) 가 없는 것은 괄호 · 따옴표 짝만)" : "");
    else if (only) printf("검사할 수 없는 파일입니다: %s\n", only);
    return bad;
}

/* jdh check [프로젝트] [파일] — 실행하지 않고 검사만 (JB = jdh run 과 같은 실행기 · 다른 언어 = 위 검사 · 오류는 "✖
 *   파일:줄  메시지")
 *   파일을 주면 그 파일만 (프로젝트 기준 경로 · .jb · .jbl 이면 프로젝트의 JB 검사) */
/* 프로젝트의 모든 .jb (build · _data · 숨긴 것 빼고) 를 하나씩 시작 파일로 보고 검사 — main 에서 닿지 않는 파일의 오류도 나옴 */
static int chkAllJb(const char *pd, const char *base) {
    PList pl = {NULL, 0};
    allScan(pd, "", &pl);
    if (pl.n > 1) qsort(pl.path, pl.n, sizeof(char *), cmpStr);
    int bad = 0, n = 0;
    for (int i = 0; i < pl.n; i++) {
        if (!endsWith(pl.path[i], ".jb")) continue;
        char *cmd = fmtdup("%s\"%s\" --no-box --main \"%s\" --check \"%s\"", hostRuns() ? "" : "wine ", base,
                           pl.path[i], pd);
        n++;
        if (run(cmd)) bad++;
        free(cmd);
    }
    printf("%s JB 파일 %d개 검사 · %s\n", bad ? "✖" : "✔", n, bad ? "오류가 있습니다" : "문제 없음");
    if (bad) printf("  오류가 있는 파일: %d개\n", bad);
    return bad;
}

static int cmdCheck(const char *projArg, const char *only, int all) {
    const char *pd = projDir(projArg);
    if (only && endsWith(only, ".jb")) { /* 프로젝트 안의 그 파일 */
        char *f = fmtdup("%s/%s", pd, only);
        if (!isFile(f)) die("검사할 파일이 없습니다: %s", f);
        free(f);
    }
    if (only && !(endsWith(only, ".jb") || endsWith(only, ".jbl") || endsWith(only, ".jbs")))
        return chkFiles(pd, only) ? 1 : 0;
    int fb = only ? 0 : chkFiles(pd, NULL);
    {
        const char *nj = nonJbMain(pd, NULL);
        if (nj) {
            printf("JB 검사 없음: main 이 JB 코드가 아닙니다 (%s · node · python · php 서버)\n", nj);
            return fb ? 1 : 0;
        }
    }
    char *bd = fmtdup("%s/build/jdh/run", pd);
    mkdirs(bd);
    const char *live =
        getenv("JB_CHECK_SRC"); /* Dev. 의 실시간 검사 — 실행 중인 게임의 EXE 와 겹치지 않게 따로 (-live) */
    char *base = fmtdup("%s/build/jdh/run-base%s", pd, EXT()),
         *out = fmtdup("%s/%s%s%s", bd, projName(pd), live && *live ? "-live" : "", EXT());
    /* 컴파일해 둔 cfn.c 가 있으면 같은 run-base 를 씀 (jdh run --compile 과 번갈아 다시 컴파일하지 않게 · 검사는
     * 함수를 돌리지 않음) */
    {
        char *cf = cfnFile(pd);
        if (cfnHas(cf)) CFN_PATH = cf;
    }
    char *cmd;
    /* 저장할 때마다: 프로젝트를 통째로 넣은 EXE 를 새로 만들지 않고 실행기에 폴더를 줌 (큰 프로젝트 · 새 EXE 를
     * 살피는 백신 때문에 느렸음) */
    if (live && *live) {
        const char *nw = getenv("JB_CHECK_NOWAIT");
        BASE_ONLY = nw && *nw ? 2 : 1;
        if (cmdBuildExe(pd, out, 1, base) == 3) {
            printf("검사 미룸: 실행기를 먼저 만들어야 합니다\n");
            return 3;
        }
        cmd = fmtdup("%s\"%s\" --no-box --check \"%s\"", hostRuns() ? "" : "wine ", base, pd);
    } else {
        cmdBuildExe(pd, out, 1, base);
        if (all) return chkAllJb(pd, base) || fb ? 1 : 0;
        char *mo = only && endsWith(only, ".jb") ? fmtdup(" --main \"%s\"", only) : xdup("");
        cmd = fmtdup("%s\"%s\" --no-box%s --check", hostRuns() ? "" : "wine ", out, mo);
        free(mo);
    }
    int r = run(cmd);
    return r ? r : fb ? 1 : 0;
}

/* 만들기 전 검사 (jdh build …): 오류가 있는 코드로는 만들지 않음 — 오류 줄은 실행기가 보임 */
static void buildCheck(const char *projArg) {
    const char *pd = projDir(projArg);
    if (!hostRuns() || nonJbMain(pd, NULL)) return;
    int sv = TARGET;
    TARGET = thisTarget();
    char *cf = cfnFile(pd), *base = fmtdup("%s/build/jdh/run-base%s", pd, EXT()), *rd = fmtdup("%s/build/jdh/run", pd);
    mkdirs(rd);
    char *out = fmtdup("%s/%s%s", rd, projName(pd), EXT());
    CFN_PATH = cfnHas(cf) ? cf : NULL;
    BASE_ONLY = 1;
    cmdBuildExe(pd, out, 1, base);
    BASE_ONLY = 0;
    CFN_PATH = NULL;
    TARGET = sv;
    char *cmd = fmtdup("\"%s\" --no-box --check \"%s\"", base, pd);
    int r = run(cmd);
    if (r) die("코드에 오류가 있어 만들지 않았습니다 — 위의 오류를 고친 뒤 다시 만드십시오");
    free(cmd);
    free(out);
    free(rd);
    free(base);
}

/* jdh build html [프로젝트] [-o 파일] [--lang ko|en|ja|zh-CN|zh-TW] — 브라우저에서 따로 여는 HTML 하나 (웹 판 실행기
 *   · 사용자 라이브러리 포함)
 *   틀: SDK 의 html/game-<언어>.html (editor/native/ 에 둔 것 · 나중에 C 엔진 wasm 으로 바꿈) — /\*__JB_PROJECT__*\/
 *     자리에 프로젝트 JSON · __JB_TITLE__ 자리에 이름
 *   라이브러리의 권한 (files.read · network) 은 선언한 대로 허락해 넣음 (만드는 사람이 그 프로젝트의 주인) */
typedef struct {
    char *s;
    size_t n, cap;
} Sb; /* 이어 붙이는 버퍼 */

static void sbPut(Sb *b, const char *t, size_t n) {
    if (b->n + n + 1 > b->cap) {
        b->cap = (b->n + n + 1) * 2;
        b->s = realloc(b->s, b->cap);
        if (!b->s) die("메모리가 부족합니다");
    }
    memcpy(b->s + b->n, t, n);
    b->n += n;
    b->s[b->n] = 0;
}

static void sbStr(Sb *b, const char *t) { sbPut(b, t, strlen(t)); }

static void jsonStr(Sb *o, const char *s, size_t n) {
    sbPut(o, "\"", 1);
    size_t run0 = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        char e[8];
        int el = 0;
        if (c == '"' || c == '\\') {
            e[0] = '\\';
            e[1] = (char)c;
            el = 2;
        } else if (c == '\n') {
            memcpy(e, "\\n", 2);
            el = 2;
        } else if (c == '\t') {
            memcpy(e, "\\t", 2);
            el = 2;
        } else if (c < 0x20 || c == '<') {
            snprintf(e, sizeof e, "\\u%04x", c);
            el = 6;
        }
        if (el) {
            sbPut(o, s + run0, i - run0);
            sbPut(o, e, (size_t)el);
            run0 = i + 1;
        }
    }
    sbPut(o, s + run0, n - run0);
    sbPut(o, "\"", 1);
}

static int utf8Text(const unsigned char *b, size_t n) { /* 올바른 UTF-8 · 0 바이트 없음 */
    for (size_t i = 0; i < n;) {
        unsigned c = b[i];
        if (!c) return 0;
        int k = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        if (k < 0 || (k && i + k >= n)) return 0;
        for (int q = 1; q <= k; q++)
            if ((b[i + q] & 0xC0) != 0x80) return 0;
        i += k + 1;
    }
    return 1;
}

static const char *mimeOf(const char *p) {
    const char *x = strrchr(p, '.');
    if (!x) return "application/octet-stream";
    static const char *M[][2] = {{".png", "image/png"}, {".jpg", "image/jpeg"},  {".jpeg", "image/jpeg"},
                                 {".gif", "image/gif"}, {".webp", "image/webp"}, {".bmp", "image/bmp"},
                                 {".wav", "audio/wav"}, {".mp3", "audio/mpeg"},  {".ogg", "audio/ogg"},
                                 {".m4a", "audio/mp4"}, {".ttf", "font/ttf"},    {".otf", "font/otf"},
                                 {NULL, NULL}};
    for (int i = 0; M[i][0]; i++)
        if (!strcasecmp(x, M[i][0])) return M[i][1];
    return "application/octet-stream";
}

/* 언제나 base64 로 (글자처럼 보여도 \r\n 을 바꾸면 안 됨) — 그림 · 소리 · 글꼴 · .jbx · 3D 모델의 바이너리 (.glb ·
 * glTF 의 .bin · STL · PLY) */
static int binExt(const char *p) {
    const char *m = mimeOf(p);
    if (strcmp(m, "application/octet-stream") || endsWith(p, ".jbx")) return 1;
    const char *x = strrchr(p, '.');
    return x && (!strcasecmp(x, ".glb") || !strcasecmp(x, ".bin") || !strcasecmp(x, ".stl") || !strcasecmp(x, ".hdr") ||
                 !strcasecmp(x, ".ply"));
}

static char *b64(const unsigned char *b, size_t n) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char *o = xalloc((n + 2) / 3 * 4 + 1), *w = o;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = b[i] << 16 | (i + 1 < n ? b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
        *w++ = T[v >> 18 & 63];
        *w++ = T[v >> 12 & 63];
        *w++ = i + 1 < n ? T[v >> 6 & 63] : '=';
        *w++ = i + 2 < n ? T[v & 63] : '=';
    }
    *w = 0;
    return o;
}
