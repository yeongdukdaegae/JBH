/* j19_lock.c — jdh lock · jdh verify
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- jdh lock · jdh verify: 검수가 끝난 프로젝트를 잠금 ----------
 *   jdh.lock = "lock 1" · "jdh <판>" · "python <판>" · "package <이름> <판> <라이선스>" (탭으로 나눔) · "file
 *     <sha256> <경로>"
 *   글자 파일은 줄 끝 (CRLF) 을 LF 로 보고 셈 (git 이 바꿔도 같음) · 다르면 jdh run · build 를 거절 */
static int lockCode(const char *n) {
    static const char *E[] = {".jb",  ".jbl",  ".jbs", ".jbx", ".py",     ".pyc", ".pyw",  ".pyd",
                              ".pth", ".node", ".js",  ".mjs", ".cjs",    ".ts",  ".c",    ".h",
                              ".cpp", ".hpp",  ".cc",  ".cs",  ".csproj", ".php", ".bat",  ".cmd",
                              ".sh",  ".ps1",  ".dll", ".so",  ".dylib",  ".exe", ".wasm", NULL};
    /* .PY 도 */
    size_t L = strlen(n), k = L > 15 ? L - 15 : 0;
    char t[16];
    int j = 0;
    for (; k < L; k++) t[j++] = (char)tolower((unsigned char)n[k]);
    t[j] = 0;
    for (int i = 0; E[i]; i++)
        if (endsWith(t, E[i])) return 1;
    return strstr(n, ".so.") != NULL;
}

static int lockSrc(const char *n) {
    static const char *E[] = {".c", ".h", ".cpp", ".hpp", ".cc", ".cs", NULL};
    for (int i = 0; E[i]; i++)
        if (endsWith(n, E[i])) return 1;
    return 0;
}

/* only: 0 = 모든 파일 · 1 = 코드만 (점으로 시작하는 것) · 2 = C · C# 소스만 (build/ · _data/ = 게임에 안 묶이지만 Use
 * c 의 경로로는 읽힘) */
static void lockScan(const char *root, const char *rel, const char *name, PList *pl, int only) {
    char *dir = *rel ? fmtdup("%s/%s", root, rel) : xdup(root);
    DIR *d = opendir(dir);
    if (!d) {
        free(dir);
        return;
    }
    struct dirent *e;
    while ((e = readdir(d))) {
        /* __pycache__ 는 잠긴 채로 돌 때 읽지 않음 (PYSRV) */
        const char *n = e->d_name;
        if (!strcmp(n, ".") || !strcmp(n, "..") || !strcmp(n, ".git") || !strcmp(n, "__pycache__")) continue;
        char *r2 = *rel ? fmtdup("%s/%s", rel, n) : xdup(n), *f2 = fmtdup("%s/%s", root, r2);
        int skip = 0, on = only ? only : n[0] == '.';
        if (!strcmp(r2, "build/jdh")) skip = 1; /* 캐시 — 잠긴 채로 돌 때 비우고 다시 만듦 (lockGate) */
        if (!*rel) { /* 만든 것: build/ · <이름>_data/ · 내보낸 게임 */
            size_t L = strlen(name);
            if (!strcmp(n, "jdh.lock")) skip = 1;
            else if ((!strcmp(n, "build") || endsWith(n, "_data")) && isDir(f2)) on = nonJbMain(root, NULL) ? 1 : 2;
            else if (!strncmp(n, name, L)) {
                const char *x = n + L;
                skip = !strcmp(x, ".exe") || !strcmp(x, ".apk") || !strcmp(x, ".html") || !strcmp(x, "-mac.zip") ||
                       !strcmp(x, ".app") || (!*x && isElf(f2));
            }
        }
        /* 에디터가 남기는 기록 */
        if (!skip && (!strncmp(r2, "emulator/", 9) || !strncmp(r2, "recordings/", 11)) && !isDir(f2) && !lockCode(n))
            skip = 1;
        if (!isDir(f2) && ((on == 1 && !lockCode(n)) || (on == 2 && !lockSrc(n)))) skip = 1;
        if (skip) free(r2);
        else if (isDir(f2)) {
            lockScan(root, r2, name, pl, on);
            free(r2);
        } else if (isFile(f2)) {
            pl->path = realloc(pl->path, sizeof(char *) * (pl->n + 1));
            pl->path[pl->n++] = r2;
        } else free(r2);
        free(f2);
    }
    closedir(d);
    free(dir);
}

static void lockHash(const char *path, char out[65]) {
    size_t n = 0;
    unsigned char *b = readAll(path, &n);
    if (!b) {
        strcpy(out, "-");
        return;
    }
    if (!memchr(b, 0, n)) {
        size_t o = 0;
        for (size_t i = 0; i < n; i++)
            if (!(b[i] == '\r' && i + 1 < n && b[i + 1] == '\n')) b[o++] = b[i];
        n = o;
    }
    shaMem(b, n, out);
    free(b);
}

static char *pyBundleVer(void) { /* 같이 넣는 파이썬의 판 (tools/pybundle.py 의 VERSION) */
    char *sdk = sdkDir();
    if (!sdk) return NULL;
    const char *W[] = {"python-unix/common/VERSION", "python/VERSION", NULL};
    for (int i = 0; W[i]; i++) {
        char *p = fmtdup("%s/%s", sdk, W[i]);
        char *t = (char *)readAll(p, NULL);
        free(p);
        if (t) {
            t[strcspn(t, "\r\n")] = 0;
            return t;
        }
    }
    return NULL;
}

typedef struct {
    char *name, *ver, *lic;
} PyPkg;

static int cmpPkg(const void *a, const void *b) { return strcmp(((const PyPkg *)a)->name, ((const PyPkg *)b)->name); }

/* lib/site 의 꾸러미 이름 · 판 · 라이선스 (dist-info/METADATA) */
static PyPkg *pyPkgs(const PList *pl, const char *pd, int *cnt) {
    PyPkg *v = NULL;
    int n = 0;
    for (int i = 0; i < pl->n; i++) {
        if (strncmp(pl->path[i], "lib/site/", 9) || !endsWith(pl->path[i], ".dist-info/METADATA")) continue;
        char *fp = fmtdup("%s/%s", pd, pl->path[i]);
        char *t = (char *)readAll(fp, NULL);
        free(fp);
        if (!t) continue;
        char *nm = NULL, *vr = NULL, *le = NULL, *lc = NULL, *cl = NULL;
        for (char *q = t; *q && *q != '\n' && *q != '\r';) {
            size_t L = strcspn(q, "\r\n");
            char *ln = fmtdup("%.*s", (int)L, q);
            for (char *z = ln; *z; z++)
                if (*z == '\t') *z = ' ';
            if (!nm && !strncmp(ln, "Name: ", 6)) nm = xdup(ln + 6);
            else if (!vr && !strncmp(ln, "Version: ", 9)) vr = xdup(ln + 9);
            else if (!le && !strncmp(ln, "License-Expression: ", 20)) le = xdup(ln + 20);
            else if (!lc && !strncmp(ln, "License: ", 9)) lc = xdup(ln + 9);
            else if (!strncmp(ln, "Classifier: License :: ", 23)) {
                char *k = ln + 23, *z;
                while ((z = strstr(k, " :: "))) k = z + 4;
                char *c2 = cl ? fmtdup("%s, %s", cl, k) : xdup(k);
                free(cl);
                cl = c2;
            }
            free(ln);
            q += L;
            if (*q == '\r') q++;
            if (*q == '\n') q++;
        }
        free(t);
        v = realloc(v, sizeof *v * (n + 1));
        v[n].name = nm ? nm : xdup("?");
        v[n].ver = vr ? vr : xdup("?");
        v[n].lic = le                            ? le
                   : cl && lc && strlen(lc) > 60 ? cl
                   : cl && lc                    ? fmtdup("%s (%s)", lc, cl)
                   : cl                          ? cl
                   : lc                          ? lc
                                                 : xdup("?");
        if (strlen(v[n].lic) > 160) v[n].lic[160] = 0;
        n++;
    }
    if (n) qsort(v, n, sizeof *v, cmpPkg);
    *cnt = n;
    return v;
}

static int isCopyleft(const char *l) { return strstr(l, "GPL") || strstr(l, "General Public License"); }

static int cmdLock(const char *projArg) {
    const char *pd = projDir(projArg);
    PList pl = {NULL, 0};
    lockScan(pd, "", projName(pd), &pl, 0);
    qsort(pl.path, pl.n, sizeof(char *), cmpStr);
    Sb o = {0};
    int py = 0, js = 0;
    for (int i = 0; i < pl.n; i++)
        if (endsWith(pl.path[i], ".py")) py = 1;
        else if (endsWith(pl.path[i], ".js")) js = 1;
    (void)js;
    py |= codeUsesPython(pd);
    sbStr(
        &o,
        "# JDH 잠금 파일 — 검수가 끝난 상태의 기록 (jdh lock 으로 만듦 · 손으로 고치지 않음)\nlock 1\njdh " JDH_VERSION
        "\n");
    char *pv = py ? pyBundleVer() : NULL;
    if (pv) {
        sbStr(&o, "python ");
        sbStr(&o, pv);
        sbStr(&o, "\n");
    }
    int np;
    PyPkg *pk = pyPkgs(&pl, pd, &np);
    for (int i = 0; i < np; i++) {
        char *l = fmtdup("package\t%s\t%s\t%s\n", pk[i].name, pk[i].ver, pk[i].lic);
        sbStr(&o, l);
        free(l);
    }
    for (int i = 0; i < pl.n; i++) {
        char *fp = fmtdup("%s/%s", pd, pl.path[i]), h[65];
        lockHash(fp, h);
        char *l = fmtdup("file %s %s\n", h, pl.path[i]);
        sbStr(&o, l);
        free(l);
        free(fp);
    }
    char *lp = fmtdup("%s/jdh.lock", pd);
    writeAll(lp, o.s, o.n);
    char h[65];
    lockHash(lp, h);
    printf("✔ 잠갔습니다: %s — 파일 %d개 · JDH " JDH_VERSION "%s%s\n", lp, pl.n, pv ? " · 파이썬 " : "", pv ? pv : "");
    for (int i = 0; i < np; i++) printf("  꾸러미 %s %s — %s\n", pk[i].name, pk[i].ver, pk[i].lic);
    for (int i = 0; i < np; i++)
        if (isCopyleft(pk[i].lic))
            printf(
                "⚠ %s: GPL 계열 라이선스입니다 — 게임에 넣어 배포하면 코드 공개 등의 조건이 붙을 수 있으니 확인하십시오\n",
                pk[i].name);
    printf(
        "  이 잠금의 해시 (검수자가 따로 적어 둠): %s\n  바뀐 것 확인 = jdh verify · 다시 검수했으면 = jdh lock · 풀기 = jdh.lock 을 지움\n",
        h);
    return 0;
}

/* 잠금과 다른 것의 수 (jdh.lock 이 없으면 -1) · show = 화면에 */
static int lockDiff(const char *pd, int show) {
    char *lp = fmtdup("%s/jdh.lock", pd);
    char *t = (char *)readAll(lp, NULL);
    free(lp);
    if (!t) return -1;
    int bad = 0, note = 0, okv = 0;
    PList pl = {NULL, 0};
    lockScan(pd, "", projName(pd), &pl, 0);
    qsort(pl.path, pl.n, sizeof(char *), cmpStr);
    char *seen = calloc(pl.n + 1, 1);
#define BAD(...) \
    do { \
        if (++bad <= (show ? 200 : 12)) { \
            printf("  ✖ " __VA_ARGS__); \
            printf("\n"); \
        } \
    } while (0)
    for (char *ln = strtok(t, "\r\n"); ln; ln = strtok(NULL, "\r\n")) {
        if (*ln == '#') continue;
        if (!strcmp(ln, "lock 1")) okv = 1;
        else if (!strncmp(ln, "jdh ", 4)) {
            if (strcmp(ln + 4, JDH_VERSION)) BAD("JDH 판이 다릅니다: 검수한 판 %s · 지금 " JDH_VERSION, ln + 4);
        } else if (!strncmp(ln, "python ", 7)) {
            char *pv = pyBundleVer();
            if (pv && strcmp(ln + 7, pv)) BAD("파이썬 판이 다릅니다: 검수한 판 %s · 지금 %s", ln + 7, pv);
        } else if (!strncmp(ln, "file ", 5) && strlen(ln) > 70) {
            const char *rel = ln + 70;
            char want[65], h[65];
            memcpy(want, ln + 5, 64);
            want[64] = 0;
            char **at = pl.n ? bsearch(&rel, pl.path, pl.n, sizeof(char *), cmpStr) : NULL;
            if (!at) {
                BAD("없어짐: %s", rel);
                continue;
            }
            seen[at - pl.path] = 1;
            char *fp = fmtdup("%s/%s", pd, rel);
            lockHash(fp, h);
            free(fp);
            if (strcmp(h, want)) BAD("바뀜: %s", rel);
        }
    }
    if (!okv) BAD("jdh.lock 을 읽을 수 없습니다 (이 JDH 가 모르는 꼴)");
    for (int i = 0; i < pl.n; i++)
        if (!seen[i]) {
            if (lockCode(pl.path[i]) || !strncmp(pl.path[i], "lib/site/", 9))
                BAD("검수하지 않은 코드 파일: %s", pl.path[i]);
            else if (show) {
                printf("  · 새 데이터 파일 (막지 않음): %s\n", pl.path[i]);
                note++;
            }
        }
#undef BAD
    if (bad > (show ? 200 : 12)) printf("  … 모두 %d개\n", bad);
    (void)note;
    free(seen);
    free(t);
    return bad;
}

static int cmdVerify(const char *projArg) {
    const char *pd = projDir(projArg);
    int r = lockDiff(pd, 1);
    if (r < 0) {
        printf("✖ 잠그지 않은 프로젝트입니다 (jdh.lock 없음) — 검수가 끝나면 jdh lock\n");
        return 1;
    }
    char *lp = fmtdup("%s/jdh.lock", pd), h[65];
    lockHash(lp, h);
    free(lp);
    if (r) {
        printf("✖ 검수한 것과 다릅니다 (%d개)\n", r);
        return 1;
    }
    printf("✔ 검수한 그대로입니다\n  이 잠금의 해시: %s\n", h);
    return 0;
}

/* jdh run · build 앞에서: 잠긴 프로젝트면 검수한 그대로일 때만 */
static int codeUsesPad(const char *pd) { /* 게임패드 명령을 쓰는지 (넉넉하게) */
    PList pl = {NULL, 0};
    projScan(pd, "", &pl);
    int r = 0;
    for (int i = 0; i < pl.n; i++) {
        if (!r && (endsWith(pl.path[i], ".jb") || endsWith(pl.path[i], ".jbl"))) {
            char *fp = fmtdup("%s/%s", pd, pl.path[i]), *t = (char *)readAll(fp, NULL);
            if (t && (strstr(t, "isPadInput") || strstr(t, ".pad.") || strstr(t, ".pad2."))) r = 1;
            free(t);
            free(fp);
        }
        free(pl.path[i]);
    }
    free(pl.path);
    return r;
}

#include "../jdh_console.c"

static void lockGate(const char *projArg) {
    char *lp = fmtdup("%s/jdh.lock", projArg ? projArg : ".");
    int on = isFile(lp);
    free(lp);
    if (!on) return;
    LOCKED = 1;
    if (lockDiff(projDir(projArg), 0))
        die("잠긴 프로젝트인데 검수한 것과 다릅니다 — 다시 검수했으면 jdh lock 으로 새로 잠그십시오 (자세히 = jdh verify)");
    /* 컴파일해 둔 것 (build/jdh: .jbx · 실행기 · cfn.c …) 은 검수에 없음 → 비우고 검수한 소스로 다시 만듦 · run/ 은
     * 저장한 데이터가 있어 그대로 (실행 파일은 어차피 새로 씀) */
    char *bd = fmtdup("%s/build/jdh", projDir(projArg));
    DIR *d = opendir(bd);
    struct dirent *e;
    if (!d) {
        free(bd);
        return;
    }
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || !strcmp(e->d_name, "run")) continue;
        char *p = fmtdup("%s/%s", bd, e->d_name);
        if (isLink(p)) unLink(p);
        else if (isDir(p)) rmTree(p);
        else remove(p);
        if (isDir(p) || isFile(p))
            die("잠긴 프로젝트의 컴파일 캐시를 비우지 못했습니다: %s — 이 게임이 켜져 있으면 끄고 다시 해 주십시오", p);
        free(p);
    }
    closedir(d);
    free(bd);
}
