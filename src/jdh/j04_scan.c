/* j04_scan.c — 프로젝트 훑기 · 이름 · 파일 복사
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- jdh build exe — 프로젝트를 Windows 실행 파일로 (사용자 라이브러리의 C 구현을 실행기와 함께 컴파일) ---------- */
typedef struct {
    char *name;
    const unsigned char *data;
    size_t len;
} JEnt;

static JEnt *jbxEntries(const char *path, int *count) {
    size_t len;
    unsigned char *b = readAll(path, &len);
    *count = 0;
    if (!b) die("파일을 열 수 없습니다: %s", path);
    if (len < 8 || memcmp(b, "JBLX", 4))
        die("%s 은(는) .jbx 파일이 아니거나 예전 형식입니다 — jdh lib build 로 다시 구워 주세요", path);
    uint32_t n = get32(b + 4);
    size_t p = 8;
    JEnt *e = xalloc(sizeof(JEnt) * (n + 1));
    for (uint32_t k = 0; k < n; k++) {
        if (p + 4 > len) die("%s 이(가) 손상되었습니다", path);
        uint32_t nl = get32(b + p);
        p += 4;
        if (p + nl + 4 > len) die("%s 이(가) 손상되었습니다", path);
        e[k].name = xalloc(nl + 1);
        memcpy(e[k].name, b + p, nl);
        e[k].name[nl] = 0;
        p += nl;
        uint32_t sz = get32(b + p);
        p += 4;
        if (p + sz > len) die("%s 이(가) 손상되었습니다", path);
        e[k].data = b + p;
        e[k].len = sz;
        p += sz;
    }
    *count = (int)n;
    return e;
}

static JEnt *jent(JEnt *e, int n, const char *name) {
    for (int i = 0; i < n; i++)
        if (!strcmp(e[i].name, name)) return &e[i];
    return NULL;
}

static int run(const char *cmd) {
#ifdef _WIN32
    char *full = fmtdup("\"%s%s\"", cmd, ERR_OUT ? " 2>&1" : "");
#else
    char *full = fmtdup("%s%s", cmd, ERR_OUT ? " 2>&1" : "");
#endif
    fflush(stdout);
    int r = system(full);
    free(full);
#ifndef _WIN32
    if (r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#endif
    return r;
}

static const char *ctyOf(const char *t) {
    return !strcmp(t, "float")                                                     ? "double"
           : !strcmp(t, "string") || !strcmp(t, "color") || !strcmp(t, "compound") ? "const char *"
                                                                                   : "int";
}

static int tcode(const char *t) {
    return !strcmp(t, "int")        ? 1
           : !strcmp(t, "float")    ? 2
           : !strcmp(t, "string")   ? 3
           : !strcmp(t, "bit")      ? 4
           : !strcmp(t, "color")    ? 5
           : !strcmp(t, "mat12")    ? 6
           : !strcmp(t, "compound") ? 9
                                    : 0;
}

static const char *slotOf(int k) {
    return k == PK_FLOAT ? "d" : k == PK_STRING || k == PK_COLOR || k == PK_JSON ? "s" : "i";
}

static char *cstrLit(const char *s) { /* C 문자열 상수 (따옴표 포함) */
    char *o = xalloc(strlen(s) * 4 + 3), *w = o;
    *w++ = '"';
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            *w++ = '\\';
            *w++ = (char)c;
        } else if (c < 32) {
            w += sprintf(w, "\\%03o", c);
        } else *w++ = (char)c;
    }
    *w++ = '"';
    *w = 0;
    return o;
}

/* 프로젝트 파일을 실행 파일 끝에 붙임: "JBPK" u32 개수 · (u32 경로 길이 · 경로 · u32 크기 · 내용)… · u64 시작 위치 ·
 * "JBPAYLD1" */
typedef struct {
    char **path;
    int n;
} PList;

/* 게임에 넣지 않는 파일: 같은 프로젝트의 서버 쪽 (server.js · server.py · 도우미 · .bat) — 게임 (EXE · HTML · APK) 은
 * JB 만 돌림 */
static int
    KEEP_SRV; /* node · python · php 서버 EXE: 서버 쪽 파일도 넣음 (실행기가 풀어서 node · python · php 로 돌림) */
static int KEEP_PY; /* Use python: .py 는 게임 코드 (실행기 안의 파이썬이 돌림) */
static char *
    PY_BUNDLE; /* build exe: SDK 의 python/ (Windows) · python-unix/ (리눅스 · 맥) 를 "__python/…" 로 같이 붙임 (실행기가 처음 실행 때 <EXE 이름>_data/python 에 풂) */
static const char *PY_SUB[4]; /* 그 가운데 넣을 폴더 (python-unix: common + 대상 CPU) · 없으면 전부 */
/* JS 하위 언어: Use js · 흐름 .js · 그 파일들이 import 하는 .js — 이것만 게임에 들어감 */
static int KEEP_JS;
static PList JS_MODS;
static int codeUsesJs(const char *pd);
static void jsModules(const char *pd, PList *out);

static int jsIsMod(const char *rel) {
    for (int i = 0; i < JS_MODS.n; i++)
        if (!strcmp(JS_MODS.path[i], rel)) return 1;
    return 0;
}

/* Use python 의 모듈 (Use 한 .py + 그 파일들이 import 하는 프로젝트 .py) — 이것만 게임에 들어감 · 서버 쪽 .py 는 따로
 * */
static PList PY_MODS;

static int pyIsMod(const char *rel) {
    for (int i = 0; i < PY_MODS.n; i++)
        if (!strcmp(PY_MODS.path[i], rel)) return 1;
    return 0;
}

static int srvSide(const char *n, const char *rel) {
    if (KEEP_SRV) return endsWith(n, ".bat") || endsWith(n, ".cmd") || endsWith(n, ".sh") || endsWith(n, ".pyc");
    /* lib/site/ = pip 꾸러미 (sys.path) · 통째로 */
    if (KEEP_PY && !strncmp(rel, "lib/site/", 9)) return endsWith(n, ".pyc");
    if (KEEP_PY && endsWith(n, ".py")) return !pyIsMod(rel);
    if (KEEP_JS && (endsWith(n, ".js") || endsWith(n, ".mjs"))) return !jsIsMod(rel);
    static const char *X[] = {".js", ".mjs", ".cjs", ".ts", ".py", ".pyc", ".php", ".bat", ".cmd", ".sh", NULL};
    for (int i = 0; X[i]; i++)
        if (endsWith(n, X[i])) return 1;
    return 0;
}

/* 리눅스 실행 파일 (확장자 없음 · 만든 게임 자신 · 예전에 만든 것) — .exe 처럼 넣지 않음 */
static int isElf(const char *f) {
    FILE *h = fopen(f, "rb");
    if (!h) return 0;
    char m[4] = {0};
    size_t n = fread(m, 1, 4, h);
    fclose(h);
    return n == 4 && !memcmp(m,
                             "\x7f"
                             "ELF",
                             4);
}

/* zer.serve 로 내보내는 폴더 (예: public) — 그 안의 .js · .mjs · .ts 는 서버 쪽 스크립트가 아니라 브라우저가 받을
 * 파일이라 EXE 에 넣음 */
static void allScan(const char *root, const char *rel, PList *pl);
static char **SERVE_DIRS;
static int NSERVE;

static void serveDirsOf(const char *t) {
    for (const char *p = t; (p = strstr(p, "serve(")); p += 6) {
        if (p > t && (isalnum((unsigned char)p[-1]) || p[-1] == '_')) continue;
        const char *q = p + 6;
        char *arg[3] = {0};
        int k = 0;
        while (k < 3) {
            while (*q == ' ' || *q == '\t') q++;
            if (*q != '"') break;
            const char *e = strchr(q + 1, '"');
            if (!e) break;
            arg[k++] = fmtdup("%.*s", (int)(e - q - 1), q + 1);
            q = e + 1;
            while (*q == ' ' || *q == '\t') q++;
            if (k < 3 && *q++ != ',') break;
        }
        if (k == 3) {
            char *d = arg[2];
            size_t L = strlen(d);
            while (L && d[L - 1] == '/') d[--L] = 0;
            if (*d && d[0] != '/' && !strchr(d, ':') && !strstr(d, "..")) {
                SERVE_DIRS = realloc(SERVE_DIRS, sizeof(char *) * (NSERVE + 1));
                SERVE_DIRS[NSERVE++] = xdup(d);
            }
        }
        for (int i = 0; i < k; i++) free(arg[i]);
    }
}

static int inServeDir(const char *rel) {
    for (int i = 0; i < NSERVE; i++) {
        size_t L = strlen(SERVE_DIRS[i]);
        if (!strncmp(rel, SERVE_DIRS[i], L) && rel[L] == '/') return 1;
    }
    return 0;
}

static void projScan(const char *root, const char *rel, PList *pl) {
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
                !strcmp(e->d_name, "node_modules") || !strcmp(e->d_name, "__pycache__")) {
                free(r2);
                free(f2);
                continue;
            }
            projScan(root, r2, pl);
            free(r2);
        } else if (isFile(f2) && !endsWith(e->d_name, ".exe") && !endsWith(e->d_name, ".zip") &&
                   !endsWith(e->d_name, ".apk") && !endsWith(e->d_name, ".aab") && !endsWith(e->d_name, ".nro") &&
                   !endsWith(e->d_name, ".jbx") && (inServeDir(r2) || !srvSide(e->d_name, r2)) &&
                   !(isElf(f2) && strncmp(r2, "lib/site/", 9))) {
            pl->path = realloc(pl->path, sizeof(char *) * (pl->n + 1));
            pl->path[pl->n++] = r2;
        } else free(r2);
        free(f2);
    }
    closedir(d);
    free(dir);
}

static void rawScan(const char *root, const char *rel, PList *pl) { /* 폴더 전부 (파이썬 묶음 · python.exe 는 뺌) */
    char *dir = *rel ? fmtdup("%s/%s", root, rel) : xdup(root);
    DIR *d = opendir(dir);
    if (!d) {
        free(dir);
        return;
    }
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || !strcmp(e->d_name, "__pycache__")) continue;
        char *r2 = *rel ? fmtdup("%s/%s", rel, e->d_name) : xdup(e->d_name), *f2 = fmtdup("%s/%s", root, r2);
        if (isDir(f2)) {
            rawScan(root, r2, pl);
            free(r2);
        } else if (isFile(f2) && strcmp(e->d_name, "python.exe") && strcmp(e->d_name, "pythonw.exe") &&
                   !endsWith(e->d_name, ".pyc")) {
            pl->path = realloc(pl->path, sizeof(char *) * (pl->n + 1));
            pl->path[pl->n++] = r2;
        } else free(r2);
        free(f2);
    }
    closedir(d);
    free(dir);
}

static void put64(FILE *f, uint64_t v) {
    for (int i = 0; i < 8; i++) fputc((int)((v >> (8 * i)) & 255), f);
}

static void appendPayload(const char *exe, const char *root) {
    PList pl = {NULL, 0};
    {
        PList js = {NULL, 0};
        allScan(root, "", &js); /* zer.serve 폴더 먼저 찾음 */
        for (int i = 0; i < js.n; i++) {
            if (endsWith(js.path[i], ".jb") || endsWith(js.path[i], ".jbl")) {
                char *fp = fmtdup("%s/%s", root, js.path[i]);
                char *t = (char *)readAll(fp, NULL);
                if (t) {
                    serveDirsOf(t);
                    free(t);
                }
                free(fp);
            }
            free(js.path[i]);
        }
        free(js.path);
    }
    projScan(root, "", &pl);
    int nproj = pl.n;
    if (PY_BUNDLE) {
        PList py = {NULL, 0};
        if (!PY_SUB[0]) rawScan(PY_BUNDLE, "", &py);
        for (int k = 0; k < 4 && PY_SUB[k]; k++) rawScan(PY_BUNDLE, PY_SUB[k], &py);
        for (int i = 0; i < py.n; i++) {
            pl.path = realloc(pl.path, sizeof(char *) * (pl.n + 1));
            pl.path[pl.n++] = fmtdup("__python/%s", py.path[i]);
            free(py.path[i]);
        }
        free(py.path);
    }
    qsort(pl.path, pl.n, sizeof(char *), cmpStr);
    FILE *f = fopen(exe, "ab");
    if (!f) die("실행 파일에 프로젝트를 붙일 수 없습니다: %s", exe);
    fseek(f, 0, SEEK_END);
    long start = ftell(f);
    fwrite("JBPK", 1, 4, f);
    put32(f, (uint32_t)pl.n);
    for (int i = 0; i < pl.n; i++) {
        char *fp = !strncmp(pl.path[i], "__python/", 9) ? fmtdup("%s/%s", PY_BUNDLE, pl.path[i] + 9)
                                                        : fmtdup("%s/%s", root, pl.path[i]);
        size_t len;
        unsigned char *b = readAll(fp, &len);
        if (!b) die("파일을 읽을 수 없습니다: %s", fp);
        size_t nl = strlen(pl.path[i]);
        put32(f, (uint32_t)nl);
        fwrite(pl.path[i], 1, nl, f);
        put32(f, (uint32_t)len);
        fwrite(b, 1, len, f);
        free(b);
        free(fp);
    }
    put64(f, (uint64_t)start);
    fwrite("JBPAYLD1", 1, 8, f);
    if (fclose(f)) die("실행 파일을 쓰다가 실패했습니다: %s", exe);
    printf("  프로젝트 파일 %d개를 넣었습니다\n", nproj);
    if (pl.n > nproj)
        printf("  파이썬 (%d개 파일) 을 같이 넣었습니다 — 처음 실행할 때 <EXE 이름>_data/python 에 풉니다\n",
               pl.n - nproj);
}

static char *projName(const char *pd) {
    char *p = fmtdup("%s/project.jbs", pd);
    unsigned char *t = readAll(p, NULL);
    free(p);
    char *name = NULL;
    for (char *ln = strtok((char *)t, "\n"); ln; ln = strtok(NULL, "\n")) {
        while (*ln == ' ' || *ln == '\t') ln++;
        if (!strncmp(ln, "name", 4)) {
            char *eq = strchr(ln, '=');
            if (eq) {
                eq++;
                while (*eq == ' ' || *eq == '\t') eq++;
                size_t L = strlen(eq);
                while (L && (eq[L - 1] == '\r' || eq[L - 1] == ' ' || eq[L - 1] == '\t')) eq[--L] = 0;
                if (L) name = xdup(eq);
            }
        }
    }
    if (!name) name = xdup("game");
    for (char *q = name; *q; q++)
        if (strchr("\\/:*?\"<>|", *q)) *q = '_';
    return name;
}

static void exeHostMsg(void *ud, const char *fn, const char *perm) {
    if (!perm) fprintf(stderr, "  ✖ %s: jdh_%s 은(는) 엔진이 주는 함수가 아닙니다\n", (const char *)ud, fn);
    else
        fprintf(stderr, "  ✖ %s: jdh_%s 은(는) \"%s\" 권한이 필요합니다\n", (const char *)ud, fn,
                strchr(perm, '|') ? "network\" 나 \"server" : perm);
}

/* console: 콘솔 창 프로그램으로 (print 가 그 창에 보임 · jdh run) · base: 실행기 (프로젝트를 붙이기 전) 를 여기에 두고
 *   다음에 같은 라이브러리 · 같은 SDK 면 다시 컴파일하지 않고 프로젝트만 붙임 (key 파일로 비교) */
static void copyFile(const char *from, const char *to) {
    size_t n;
    unsigned char *b = readAll(from, &n);
    writeAll(to, b, n);
    free(b);
}

/* ---------- C · C++ 하위 언어 (엔진 1.8): 코드의  Use c "lib/x.c" call al;  ·  Use cpp "lib/x.cpp" call al;
 *   소스의 JB_EXPORT 함수 선언을 읽어 라이브러리 꼴 (jdl.json · 감싸는 jb_wrap.c) 을 만들고 .jbx 로 구움 → 다른
 *     라이브러리와 같은 길
 *   id = "src_" + 경로 (글자 · 숫자 말고는 _) — 에디터 · 실행기의 srcId 와 같게 ---------- */
static char **SRCMAP;
static int NSRCMAP; /* build html: 프로젝트 경로 "lib/<id>.jbx" → 실제로 구운 파일 */

static char *srcId(const char *path) {
    char *id = fmtdup("src_%s", path);
    for (char *q = id + 4; *q; q++)
        if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9'))) *q = '_';
    return id;
}

typedef struct {
    char *id, *path, *jbx;
    int cs;
} SrcLib;

static char **CSDLL;
static int NCSDLL; /* C# 하위 언어: 실행 파일 옆에 둘 DLL */

static char *cStrip(const char *t) { /* 주석 · 글자 상수를 빈칸으로 (줄 수는 그대로) */
    char *o = xdup(t);
    size_t n = strlen(o);
    for (size_t i = 0; i < n; i++) {
        if (o[i] == '/' && o[i + 1] == '/') {
            while (i < n && o[i] != '\n') o[i++] = ' ';
        } else if (o[i] == '/' && o[i + 1] == '*') {
            o[i++] = ' ';
            o[i++] = ' ';
            while (i < n && !(o[i] == '*' && o[i + 1] == '/')) {
                if (o[i] != '\n') o[i] = ' ';
                i++;
            }
            if (i < n) {
                o[i++] = ' ';
                o[i] = ' ';
            }
        } else if (o[i] == '"' || o[i] == '\'') {
            char q = o[i++];
            while (i < n && o[i] != q && o[i] != '\n') {
                if (o[i] == '\\' && i + 1 < n) o[i++] = ' ';
                o[i++] = ' ';
            }
        }
    }
    return o;
}

static void squash(char *t) { /* 빈칸 정리: 앞뒤 · 여러 개 → 하나 · '*' 앞뒤 빈칸 없앰 */
    char *w = t;
    int sp = 0;
    for (char *r = t; *r; r++) {
        if (isspace((unsigned char)*r)) {
            sp = 1;
            continue;
        }
        if (sp && w > t && *r != '*' && w[-1] != '*') *w++ = ' ';
        sp = 0;
        *w++ = *r;
    }
    *w = 0;
}

/* C 형식 → jdl 형식 ("" = void) · 0 = 쓸 수 없음 */
static const char *cType(char *t, int ret) {
    squash(t);
    if (!strcmp(t, "int")) return "int";
    if (!strcmp(t, "bool") || !strcmp(t, "_Bool")) return "bit";
    if (!strcmp(t, "double")) return "float";
    if (!strcmp(t, "const char*") || !strcmp(t, "char const*") || !strcmp(t, "const char *")) return "string";
    if (!strcmp(t, "jb_json")) return "compound";
    /* JSON 글자 ↔ compound (jdh.h) */
    if (!ret && !strcmp(t, "jb_buf")) return "buffer"; /* 공유 버퍼 (jaw.share) — 복사 없이 같은 메모리 */
    if (!ret && !strcmp(t, "jb_ints")) return "@int"; /* 뒤에 int 개수 → [int, ...] */
    if (!ret && !strcmp(t, "jb_floats")) return "@float";
    if (!ret && !strcmp(t, "jb_strs")) return "@string";
    if (!ret && !strcmp(t, "jb_matrix")) return "@matrix"; /* 뒤에 int 행 · int 열 → matrix[..., ...] */
    if (ret && !strcmp(t, "void")) return "";
    return NULL;
}
