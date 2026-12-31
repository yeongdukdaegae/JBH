/* j02_lib.c — 라이브러리 검사 · C → WebAssembly
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- 라이브러리 폴더 읽기 · 검사 ---------- */
typedef struct {
    char *name;
    unsigned char *data;
    size_t len;
} Ent;

typedef struct {
    char *dir, *id, *version;
    char **csrc;
    int ncsrc; /* native/ 의 C 파일 (폴더 기준 경로) */
    unsigned char *man;
    size_t manLen;
    JV *json;
    Ent *ents;
    int nents;
    int errors, warns;
    /* 선언의 requires.engine (없으면 -1) · 리스트 · 행렬 인자를 쓰면 needEng = 3 (엔진 1.3 부터) */
    int reqMa, reqMi, needEng;
} Lib;

static void lerr(Lib *L, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fputs("  ✖ ", stdout);
    vprintf(fmt, ap);
    putchar('\n');
    va_end(ap);
    L->errors++;
}

static void lwarn(Lib *L, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fputs("  ⚠ ", stdout);
    vprintf(fmt, ap);
    putchar('\n');
    va_end(ap);
    L->warns++;
}

static int inSet(const char *s, const char **set) {
    for (; *set; set++)
        if (!strcmp(s, *set)) return 1;
    return 0;
}

/* 인자 형식 — 하나짜리 (int · float · string · bit · color · mat12) · 리스트 "[int, string]" (정해진 개수) · "[int,
 *   ...]" (몇 개든 · 0개도)
 *   · 행렬 "matrix[2, 3]" (크기 자리에 ... 를 쓰면 아무 크기) — 에디터의 jbxPT 와 같은 규칙 */
/* PK_JSON = compound 인자 (엔진 1.8 · C 에는 JSON 글자) */
enum {
    PK_INT = 1,
    PK_FLOAT,
    PK_STRING,
    PK_BIT,
    PK_COLOR,
    PK_MAT12,
    PK_LIST,
    PK_MAT,
    PK_JSON,
    PK_ANY_,
    PK_BUF
}; /* PK_BUF = 공유 버퍼 "buffer" (C: void * · int 바이트 수) — 실행기의 JDH_T_BUF 와 같은 번호 */

typedef struct {
    int k, n, var, el[8], r, c;
} PTy;

#define PT_HELP \
    "int · float · string · bit · color · mat12 · compound (JSON 글자 · 엔진 1.8) · buffer (공유 버퍼 · void * · int 바이트 수 · 0.10.2) · [int, float] (리스트 · 항목은 int · float · string · bit 를 8개까지) · [int, ...] (몇 개든) · matrix[2, 3] (행렬 · 크기 자리에 ... 를 쓰면 아무 크기)"

static int ptCode(const char *t, size_t n) {
    static const char *nm[] = {"int", "float", "string", "bit", "color", "mat12"};
    for (int i = 0; i < 6; i++)
        if (strlen(nm[i]) == n && !strncmp(t, nm[i], n)) return i + 1;
    if (n == 8 && !strncmp(t, "compound", 8)) return PK_JSON;
    if (n == 6 && !strncmp(t, "buffer", 6)) return PK_BUF;
    return 0;
}

static const char *ptSkip(const char *p) {
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static int ptParse(const char *s, PTy *o) {
    memset(o, 0, sizeof *o);
    const char *p = ptSkip(s), *e = p + strlen(p);
    while (e > p && (e[-1] == ' ' || e[-1] == '\t')) e--;
    if (e == p) return 0;
    if (*p != '[' && strncmp(p, "matrix", 6)) {
        o->k = ptCode(p, (size_t)(e - p));
        return o->k != 0;
    }
    if (*p == 'm') { /* matrix[행, 열] */
        p = ptSkip(p + 6);
        if (*p != '[' || e[-1] != ']') return 0;
        p++;
        int d[2];
        for (int q = 0; q < 2; q++) {
            p = ptSkip(p);
            if (!strncmp(p, "...", 3)) {
                d[q] = 0;
                p += 3;
            } else {
                if (*p < '1' || *p > '9') return 0;
                long v = 0;
                while (*p >= '0' && *p <= '9') {
                    v = v * 10 + (*p++ - '0');
                    if (v > 100000) return 0;
                }
                d[q] = (int)v;
            }
            p = ptSkip(p);
            if (*p != (q ? ']' : ',')) return 0;
            p++;
        }
        if (ptSkip(p) != e) return 0;
        o->k = PK_MAT;
        o->r = d[0];
        o->c = d[1];
        return 1;
    }
    /* [형식, 형식] · [형식, ...] */
    if (e[-1] != ']') return 0;
    p++;
    e--;
    for (;;) {
        p = ptSkip(p);
        const char *q = p;
        while (q < e && *q != ',' && *q != ' ' && *q != '\t') q++;
        if (q - p == 3 && !strncmp(p, "...", 3)) {
            if (o->n != 1 || o->var) return 0; /* ... 는 [형식, ...] 꼴로만 */
            o->var = 1;
        } else {
            int c = ptCode(p, (size_t)(q - p));
            if (!c || c > PK_BIT || o->var || o->n >= 8) return 0;
            o->el[o->n++] = c;
        }
        p = ptSkip(q);
        if (p == e) break;
        if (*p != ',') return 0;
        p++;
    }
    if (!o->n) return 0;
    o->k = PK_LIST;
    return 1;
}

/* 이 인자가 C 에서 몇 칸인지 (EXE 의 JdhArg 칸 · wasm 의 인자) */
static int ptSlots(const PTy *t) {
    return t->k == PK_MAT12 || t->k == PK_BUF ? 2
           : t->k == PK_LIST                  ? (t->var ? 2 : t->n)
           : t->k == PK_MAT                   ? 1 + !t->r + !t->c
                                              : 1;
}

static const char *ptCty(int k) {
    return k == PK_FLOAT ? "double" : k == PK_STRING || k == PK_COLOR || k == PK_JSON ? "const char *" : "int";
}

/* C 의 인자 꼴 (안내 문구용) */
static char *ptProto(const PTy *t, char *b, size_t n) {
    if (t->k == PK_MAT12) snprintf(b, n, "double x, double y");
    else if (t->k == PK_BUF) snprintf(b, n, "void *buf, int bytes");
    else if (t->k == PK_LIST && t->var)
        snprintf(b, n, "%s, int n",
                 t->el[0] == PK_FLOAT    ? "const double *items"
                 : t->el[0] == PK_STRING ? "const char *const *items"
                                         : "const int *items");
    else if (t->k == PK_LIST) {
        b[0] = 0;
        for (int i = 0; i < t->n; i++) {
            size_t L = strlen(b);
            snprintf(b + L, n - L, "%s%s", i ? ", " : "", ptCty(t->el[i]));
        }
    } else if (t->k == PK_MAT)
        snprintf(b, n, "const double *m%s%s", t->r ? "" : ", int rows", t->c ? "" : ", int cols");
    else snprintf(b, n, "%s", ptCty(t->k));
    return b;
}

static const char *VT[] = {"int", "float", "string", "bit", "compound", NULL};
static const char *ctyOf(const char *t);
static const char *PERMS[] = {"draw",  "objects.read", "objects.write", "files.read", "files.write",
                              "store", "network",      "server",        NULL};
static const char *BUILTIN[] = {"jawbreaker", "Zerver",  "Store",      "Locmitt",     "DisPlayer",  "obJector",
                                "colliders",  "Canvas",  "Magellan",   "soundMaster", "mozzarella", "SeongBin",
                                "YunMint",    "jook",    "wakppuBall", "Fluwery",     "SteamFunk",  "GLManager",
                                "KefRame",    "PageJaw", "Terra",      "optix",       NULL};
static const char *HOSTKEYS[] = {"values", NULL};

/* 이름 규칙: 영문 · 숫자 · _ (첫 글자는 숫자 아님) · UTF-8 글자(한글 등)도 허용 */
static int okName(const char *s) {
    if (!*s || isdigit((unsigned char)*s)) return 0;
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (!(isalnum(c) || c == '_' || c >= 0x80)) return 0;
    }
    return 1;
}

static int okRelPath(const char *p) { return *p && p[0] != '/' && p[0] != '\\' && !strstr(p, "..") && !strchr(p, ':'); }

static void addEnt(Lib *L, const char *name, unsigned char *data, size_t len) {
    L->ents = realloc(L->ents, sizeof(Ent) * (L->nents + 1));
    L->ents[L->nents].name = xdup(name);
    L->ents[L->nents].data = data;
    L->ents[L->nents].len = len;
    L->nents++;
}

static int cmpStr(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static void addFolder(Lib *L, const char *sub) { /* doc/ · native/ 바로 아래 파일을 이름 순으로 */
    char *dir = fmtdup("%s/%s", L->dir, sub);
    DIR *d = opendir(dir);
    if (!d) {
        free(dir);
        return;
    }
    char **names = NULL;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        names = realloc(names, sizeof(char *) * (n + 1));
        names[n++] = xdup(e->d_name);
    }
    closedir(d);
    qsort(names, n, sizeof(char *), cmpStr);
    for (int i = 0; i < n; i++) {
        char *p = fmtdup("%s/%s", dir, names[i]);
        if (isFile(p)) {
            size_t len;
            unsigned char *b = readAll(p, &len);
            if (b) {
                char *nm = fmtdup("%s/%s", sub, names[i]);
                addEnt(L, nm, b, len);
                free(nm);
            }
        }
        free(p);
        free(names[i]);
    }
    free(names);
    free(dir);
}

static Lib *libLoad(const char *dir) {
    Lib *L = xalloc(sizeof *L);
    memset(L, 0, sizeof *L);
    L->reqMa = L->reqMi = -1;
    L->dir = xdup(dir);
    size_t dl = strlen(L->dir);
    while (dl > 1 && (L->dir[dl - 1] == '/' || L->dir[dl - 1] == '\\')) L->dir[--dl] = 0;
    char *mp = fmtdup("%s/jdl.json", L->dir);
    L->man = readAll(mp, &L->manLen);
    if (!L->man) die("%s 가 없습니다 — 라이브러리 폴더(jdl.json 이 있는 곳)에서 실행하거나 폴더를 적어 주세요", mp);
    const char *err;
    int line = 0;
    L->json = jparse((char *)L->man, &err, &line);
    if (!L->json) die("%s:%d  선언을 읽을 수 없습니다 — %s", mp, line, err);
    free(mp);
    return L;
}

static void libCheck(Lib *L) {
    JV *j = L->json;
    if (j->k != J_OBJ) {
        lerr(L, "jdl.json 은 { } 로 시작해야 합니다");
        return;
    }
    JV *ver = jget(j, "jdl");
    if (!ver || ver->k != J_NUM || ver->num != 1) lerr(L, "\"jdl\": 1 이 필요합니다 (선언 형식 번호)");
    const char *id = jgets(j, "id");
    if (!id) lerr(L, "\"id\" (라이브러리 이름) 가 필요합니다");
    else if (!okName(id)) lerr(L, "id '%s' 은(는) 쓸 수 없습니다 — 글자 · 숫자 · _ 만, 숫자로 시작하지 않게", id);
    else if (inSet(id, BUILTIN)) lerr(L, "id '%s' 은(는) 내장 라이브러리 이름이라 쓸 수 없습니다", id);
    else L->id = xdup(id);
    const char *v = jgets(j, "version");
    if (!v) lerr(L, "\"version\" 이 필요합니다 (예: \"1.0.0\")");
    else {
        int ok = *v != 0;
        for (const char *q = v; *q; q++)
            if (!(isalnum((unsigned char)*q) || *q == '.' || *q == '-' || *q == '_')) ok = 0;
        if (!ok) lerr(L, "version '%s' 에는 글자 · 숫자 · . - _ 만 씁니다", v);
        else L->version = xdup(v);
    }
    /* 권한 */
    JV *pm = jget(j, "permissions");
    if (pm) {
        if (pm->k != J_ARR) lerr(L, "\"permissions\" 는 [ ] 목록이어야 합니다");
        else
            for (int i = 0; i < pm->n; i++) {
                if (pm->items[i]->k == J_STR && !strcmp(pm->items[i]->str, "server") && L->needEng < 6) L->needEng = 6;
                if (pm->items[i]->k != J_STR || !inSet(pm->items[i]->str, PERMS))
                    lerr(
                        L,
                        "알 수 없는 권한입니다: %s (쓸 수 있는 것: draw · objects.read · objects.write · files.read · files.write · store · network · server)",
                        pm->items[i]->k == J_STR ? pm->items[i]->str : "(문자열 아님)");
            }
    }
    {
        const char *en = jgets(jget(j, "requires"), "engine");
        JV *enj = jget(jget(j, "requires"), "engine");
        if (enj && !en) lerr(L, "requires.engine 은 \">=1.2\" 꼴의 문자열이어야 합니다");
        if (en) {
            /* 에디터와 같은 규칙: 앞뒤 빈칸 · ">=" · 빈칸 · 주.부[.수] 만 */
            int ma = -1, mi = -1, pa = 0, okf = 0;
            const char *q = en;
            while (*q == ' ' || *q == '\t') q++;
            if (!strncmp(q, ">=", 2)) {
                q += 2;
                while (*q == ' ' || *q == '\t') q++;
                if (isdigit((unsigned char)*q)) {
                    ma = (int)strtol(q, (char **)&q, 10);
                    if (*q == '.' && isdigit((unsigned char)q[1])) {
                        mi = (int)strtol(q + 1, (char **)&q, 10);
                        if (*q == '.' && isdigit((unsigned char)q[1])) pa = (int)strtol(q + 1, (char **)&q, 10);
                        while (*q == ' ' || *q == '\t') q++;
                        okf = !*q;
                    }
                }
            }
            if (okf) {
                L->reqMa = ma;
                L->reqMi = mi;
            }
            if (!okf) lerr(L, "requires.engine 은 \">=1.2\" 꼴로 씁니다 (받은 값: %s)", en);
            else if (ma > JDH_ENGINE_MAJOR ||
                     (ma == JDH_ENGINE_MAJOR &&
                      (mi > JDH_ENGINE_MINOR || (mi == JDH_ENGINE_MINOR && pa > JDH_ENGINE_PATCH))))
                lerr(L, "requires.engine 이 이 JDH 의 엔진(%d.%d.%d)보다 높습니다: %s", JDH_ENGINE_MAJOR,
                     JDH_ENGINE_MINOR, JDH_ENGINE_PATCH, en);
        }
    }
    /* 필요한 내장 라이브러리 */
    JV *rq = jget(jget(j, "requires"), "libs");
    if (rq) {
        if (rq->k != J_ARR) lerr(L, "\"requires\".\"libs\" 는 [ ] 목록이어야 합니다");
        else
            for (int i = 0; i < rq->n; i++)
                if (rq->items[i]->k != J_STR || !inSet(rq->items[i]->str, BUILTIN))
                    lerr(L, "requires.libs 에는 내장 라이브러리 이름만 씁니다: %s",
                         rq->items[i]->k == J_STR ? rq->items[i]->str : "(문자열 아님)");
    }
    if (jget(j, "web"))
        lerr(L, "\"web\" (JS 구현) 은 더 이상 쓰지 않습니다 — 구현은 C 로 한 번만 쓰고 \"native\" 에 적습니다");
    /* C 구현 */
    JV *nt = jget(j, "native");
    if (!nt || nt->k != J_ARR || !nt->n)
        lerr(L, "\"native\" (C 구현 파일 목록) 가 필요합니다 (예: [\"native/%s.c\"])", L->id ? L->id : "lib");
    else
        for (int i = 0; i < nt->n; i++) {
            if (nt->items[i]->k != J_STR || !okRelPath(nt->items[i]->str)) {
                lerr(L, "native 경로가 올바르지 않습니다");
                continue;
            }
            const char *np = nt->items[i]->str;
            if (strncmp(np, "native/", 7) || strchr(np + 7, '/') || !(endsWith(np, ".c") || endsWith(np, ".cpp"))) {
                lerr(L, "C · C++ 파일은 native/ 폴더 바로 아래의 .c · .cpp 파일이어야 합니다: %s", np);
                continue;
            }
            char *fp = fmtdup("%s/%s", L->dir, np);
            if (!isFile(fp)) lerr(L, "C 구현 파일이 없습니다: %s", np);
            else {
                L->csrc = realloc(L->csrc, sizeof(char *) * (L->ncsrc + 1));
                L->csrc[L->ncsrc++] = xdup(np);
            }
            free(fp);
        }
    /* 명령어 */
    JV *cm = jget(j, "commands");
    int ncmd = 0;
    if (cm && cm->k != J_OBJ) lerr(L, "\"commands\" 는 { } 여야 합니다");
    else if (cm)
        for (int i = 0; i < cm->n; i++) {
            const char *name = cm->keys[i];
            JV *c = cm->items[i];
            ncmd++;
            if (!okName(name)) {
                lerr(L, "명령어 이름 '%s' 은(는) 쓸 수 없습니다", name);
                continue;
            }
            if (inSet(name, HOSTKEYS)) {
                lerr(L, "'%s' 은(는) 명령어 이름으로 쓸 수 없습니다 (값 목록에 쓰는 이름)", name);
                continue;
            }
            for (int k = 0; k < i; k++)
                if (!strcmp(cm->keys[k], name)) lerr(L, "명령어 '%s' 이(가) 두 번 선언되었습니다", name);
            if (c->k != J_OBJ) {
                lerr(L, "명령어 '%s' 의 선언은 { \"params\": [ … ] } 꼴이어야 합니다", name);
                continue;
            }
            JV *ps = jget(c, "params");
            if (!ps || ps->k != J_ARR) lerr(L, "명령어 '%s': \"params\" 목록이 필요합니다 (인자가 없으면 [])", name);
            else if (ps->n > 8) lerr(L, "명령어 '%s': 인자는 8개까지입니다 (받은 것: %d개)", name, ps->n);
            else {
                int slots = 0, coll = 0;
                PTy pt;
                for (int k = 0; k < ps->n; k++) {
                    if (ps->items[k]->k != J_STR || !ptParse(ps->items[k]->str, &pt)) {
                        lerr(L, "명령어 '%s' 의 %d번째 인자 형식 '%s' 은(는) 쓸 수 없습니다 (%s)", name, k + 1,
                             ps->items[k]->k == J_STR ? ps->items[k]->str : "?", PT_HELP);
                        continue;
                    }
                    slots += ptSlots(&pt);
                    if (pt.k == PK_LIST || pt.k == PK_MAT) coll = 1;
                    if (pt.k == PK_JSON && L->needEng < 8) L->needEng = 8;
                }
                if (slots > 64)
                    lerr(L,
                         "명령어 '%s': 인자가 C 에서 너무 많습니다 (리스트 항목을 모두 합쳐 64칸까지 · 받은 것: %d칸)",
                         name, slots);
                if (coll && L->needEng < 3) L->needEng = 3;
            }
            {
                JV *rv = jget(c, "returns"); /* 돌려주는 값 (엔진 1.8) — 식 안에서 별칭.명령어(…) 로 받음 */
                if (rv) {
                    if (rv->k != J_STR || !inSet(rv->str, VT))
                        lerr(L, "명령어 '%s': \"returns\" 는 int · float · string · bit · compound 중 하나입니다",
                             name);
                    else if (L->needEng < 8) L->needEng = 8;
                }
            }
        }
    /* 값 */
    JV *vs = jget(j, "values");
    int nval = 0;
    if (vs && vs->k != J_OBJ) lerr(L, "\"values\" 는 { \"이름\": \"형식\" } 꼴이어야 합니다");
    else if (vs)
        for (int i = 0; i < vs->n; i++) {
            const char *name = vs->keys[i];
            nval++;
            if (!okName(name)) {
                lerr(L, "값 이름 '%s' 은(는) 쓸 수 없습니다", name);
                continue;
            }
            if (vs->items[i]->k != J_STR || !inSet(vs->items[i]->str, VT))
                lerr(L, "값 '%s' 의 형식은 int · float · string · bit · compound 중 하나여야 합니다", name);
            else if (!strcmp(vs->items[i]->str, "compound") && L->needEng < 6) L->needEng = 6;
            if (cm && cm->k == J_OBJ && jget(cm, name)) lerr(L, "'%s' 이(가) 명령어와 값 양쪽에 선언되었습니다", name);
        }
    if (!ncmd && !nval) lwarn(L, "명령어도 값도 선언하지 않았습니다");
    if (L->needEng && (L->reqMa < 1 || (L->reqMa == 1 && L->reqMi < L->needEng)))
        lwarn(
            L,
            "%s 엔진 1.%d 부터 씁니다 — \"requires\": { \"engine\": \">=1.%d\" } 로 적어 두면 예전 에디터가 알기 쉬운 오류를 냅니다",
            L->needEng >= 8   ? "명령어의 \"returns\" 는"
            : L->needEng >= 6 ? "compound 값 · server 권한은"
                              : "리스트 · 행렬 인자는",
            L->needEng, L->needEng);
}

/* ---------- C → WebAssembly 컴파일 · 결과 검사 ---------- */
static char *EXEDIR = NULL; /* jdh 실행 파일이 있는 폴더 (찾지 못하면 NULL) */

static char *homeDir(void) { /* JDH 설치 폴더: JDH_HOME, 없으면 실행 파일의 위 폴더 */
    const char *h = getenv("JDH_HOME");
    if (h && *h && isDir(h)) return xdup(h);
    if (EXEDIR) {
        char *p = fmtdup("%s/..", EXEDIR);
        if (isDir(p)) return p;
        free(p);
    }
    return NULL;
}

static char *sdkDir(void) {
    const char *e = getenv("JDH_SDK");
    if (e && *e) return xdup(e);
    char *h = homeDir();
    if (h) {
        char *p = fmtdup("%s/sdk", h), *f = fmtdup("%s/jdh.h", p);
        int ok = isFile(f);
        free(f);
        if (ok) return p;
        free(p);
    }
    return NULL;
}

/* 컴파일러 명령 (따옴표까지 붙인 꼴): JDH_ZIG → 설치 폴더의 toolchain/zig → PATH 의 zig */
static char *zigCmd(void) {
    const char *e = getenv("JDH_ZIG");
    if (e && *e) return xdup(e);
    char *h = homeDir();
    if (h) {
#ifdef _WIN32
        char *p = fmtdup("%s\\toolchain\\zig\\zig.exe", h);
#else
        char *p = fmtdup("%s/toolchain/zig/zig", h);
#endif
        if (isFile(p)) {
            char *q = fmtdup("\"%s\"", p);
            free(p);
            return q;
        }
        free(p);
    }
    return xdup("zig");
}

static char *catf(char *a, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    size_t al = strlen(a);
    a = realloc(a, al + n + 1);
    va_start(ap, fmt);
    vsnprintf(a + al, n + 1, fmt, ap);
    va_end(ap);
    return a;
}

static int compileWasm(Lib *L, const char *out) {
    char *sdk = sdkDir();
    if (!sdk) {
        lerr(L, "jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
        return 0;
    }
    char *zig = zigCmd();
    /* C++ 가 있으면 zig c++ (libc++ · 예외 끔) */
    int cpp = 0;
    for (int i = 0; i < L->ncsrc; i++)
        if (endsWith(L->csrc[i], ".cpp")) cpp = 1;
    char *cmd =
        fmtdup("%s %s -target wasm32-wasi -mexec-model=reactor -O2 -s -Wall -Wno-unused-function%s -I\"%s\" -o \"%s\"",
               zig, cpp ? "c++" : "cc", cpp ? " -fno-exceptions" : "", sdk, out);
    for (int i = 0; i < L->ncsrc; i++) cmd = catf(cmd, " \"%s/%s\"", L->dir, L->csrc[i]);
#ifdef _WIN32
    char *full = fmtdup("\"%s\"", cmd); /* cmd.exe: 따옴표로 시작하는 명령은 통째로 한 번 더 감쌈 */
#else
    char *full = xdup(cmd);
#endif
    remove(out);
    fflush(stdout);
    int r = system(full);
    free(full);
    free(cmd);
    free(zig);
    free(sdk);
    if (r != 0 || !isFile(out)) {
        lerr(L, "C 구현을 컴파일하지 못했습니다 (위 메시지를 확인하세요 · 컴파일러가 없으면 JDH 를 다시 설치)");
        return 0;
    }
    return 1;
}

/* wasm 읽기: 내보낸 함수 이름 → 꼴 (인자 형식들 '>' 결과 형식들 · i = 32비트 정수, d = double, 그 밖은 ?) */
typedef struct {
    const unsigned char *p, *end;
    int bad;
} WR;

static uint32_t wleb(WR *r) {
    uint32_t v = 0;
    int sh = 0;
    for (;;) {
        if (r->p >= r->end) {
            r->bad = 1;
            return 0;
        }
        unsigned char b = *r->p++;
        v |= (uint32_t)(b & 0x7F) << sh;
        if (!(b & 0x80)) return v;
        sh += 7;
        if (sh > 35) {
            r->bad = 1;
            return 0;
        }
    }
}

static char wty(unsigned char t) { return t == 0x7F ? 'i' : t == 0x7C ? 'd' : t == 0x7E ? 'l' : t == 0x7D ? 'f' : '?'; }

typedef struct {
    char *name;
    char *sig;
} WExp;

static char **WIMP;
static int NWIMP; /* 마지막으로 읽은 wasm 이 엔진(jdh)에서 가져다 쓰는 함수 */
/* host 함수 → 필요한 권한 (NULL = 늘 쓸 수 있음) — 에디터의 JBX_HOST 와 같게 */
static const char *HOSTFN[][2] = {{"log", NULL},
                                  {"error", NULL},
                                  {"call", NULL},
                                  {"lang", NULL},
                                  {"tr", NULL},
                                  {"draw_clear", "draw"},
                                  {"draw_layer", "draw"},
                                  {"draw_rect", "draw"},
                                  {"draw_circle", "draw"},
                                  {"draw_line", "draw"},
                                  {"draw_text", "draw"},
                                  {"obj_exists", "objects.read"},
                                  {"obj_pos", "objects.read"},
                                  {"obj_scale", "objects.read"},
                                  {"obj_vel", "objects.read"},
                                  {"obj_color", "objects.read"},
                                  {"obj_text", "objects.read"},
                                  {"obj_set_pos", "objects.write"},
                                  {"obj_set_scale", "objects.write"},
                                  {"obj_set_vel", "objects.write"},
                                  {"obj_set_color", "objects.write"},
                                  {"obj_set_text", "objects.write"},
                                  {"file_size", "files.read"},
                                  {"file_read", "files.read"},
                                  {"file_write", "files.write"},
                                  {"store_set", "store"},
                                  {"store_get", "store"},
                                  {"store_remove", "store"},
                                  {"store_append", "store"},
                                  {"http_request", "network"},
                                  {"http_status", "network"},
                                  {"http_size", "network"},
                                  {"http_read", "network"},
                                  {"http_close", "network"},
                                  /* | = 둘 중 하나 (서버가 받은 WebSocket 도 같은 함수) */
                                  {"ws_open", "network"},
                                  {"ws_state", "network|server"},
                                  {"ws_send", "network|server"},
                                  {"ws_peek", "network|server"},
                                  {"ws_recv", "network|server"},
                                  {"ws_close", "network|server"},
                                  {"srv_listen", "server"},
                                  {"srv_listen_tls", "server"},
                                  {"srv_port", "server"},
                                  {"srv_limit", "server"},
                                  {"srv_close", "server"},
                                  {"srv_next", "server"},
                                  {"srv_ws", "server"},
                                  {"req_info", "server"},
                                  {"req_size", "server"},
                                  {"req_read", "server"},
                                  {"req_respond", "server"},
                                  /* JawHelper */
                                  {"jaw_setup", NULL},
                                  {"jaw_send", NULL},
                                  {"jaw_wait", NULL},
                                  {"jaw_var", NULL},
                                  {"jaw_house", NULL},
                                  {"jaw_cmd", NULL},
                                  {"jaw_use", NULL},
                                  {"jaw_transmit", NULL},
                                  {"jaw_tmed", NULL},
                                  {"jaw_tmty", NULL},
                                  {"jaw_tmcn", NULL},
                                  {NULL, NULL}};

/* 가져다 쓰는 host 함수가 모두 있는 것이고 그 권한이 선언에 있는지 — 문제마다 msg 를 부름 */
static int hostCheck(JV *perms, void (*msg)(void *, const char *, const char *), void *ud) {
    int bad = 0;
    for (int i = 0; i < NWIMP; i++) {
        int k = 0;
        while (HOSTFN[k][0] && strcmp(HOSTFN[k][0], WIMP[i])) k++;
        if (!HOSTFN[k][0]) {
            msg(ud, WIMP[i], NULL);
            bad++;
            continue;
        }
        const char *need = HOSTFN[k][1];
        if (!need) continue;
        int has = 0;
        if (perms && perms->k == J_ARR)
            for (int q = 0; q < perms->n; q++)
                if (perms->items[q]->k == J_STR) {
                    const char *pn = perms->items[q]->str;
                    size_t pl = strlen(pn);
                    for (const char *a = need; *a;) {
                        const char *b = strchr(a, '|');
                        size_t al = b ? (size_t)(b - a) : strlen(a);
                        if (al == pl && !strncmp(a, pn, al)) has = 1;
                        a += al + (b != NULL);
                    }
                }
        if (!has) {
            msg(ud, WIMP[i], need);
            bad++;
        }
    }
    return bad;
}

static WExp *wasmExports(const unsigned char *b, size_t len, int *count) {
    *count = 0;
    NWIMP = 0;
    if (len < 8 || memcmp(b, "\0asm", 4)) return NULL;
    char **types = NULL;
    int ntypes = 0;
    uint32_t *ftype = NULL;
    int nfunc = 0, nimp = 0;
    uint32_t *itype = NULL;
    WExp *ex = NULL;
    WR r = {b + 8, b + len, 0};
    while (r.p < r.end && !r.bad) {
        unsigned char id = *r.p++;
        uint32_t sz = wleb(&r);
        if (r.bad || (size_t)(r.end - r.p) < sz) break;
        WR s = {r.p, r.p + sz, 0};
        r.p += sz;
        if (id == 1) {
            uint32_t n = wleb(&s);
            for (uint32_t i = 0; i < n && !s.bad; i++) {
                if (s.p >= s.end || *s.p++ != 0x60) {
                    s.bad = 1;
                    break;
                }
                uint32_t np = wleb(&s);
                char *sig = xalloc(np + 40);
                uint32_t w = 0;
                for (uint32_t k = 0; k < np && s.p < s.end; k++) sig[w++] = wty(*s.p++);
                sig[w++] = '>';
                uint32_t nr = wleb(&s);
                for (uint32_t k = 0; k < nr && s.p < s.end && w < np + 38; k++) sig[w++] = wty(*s.p++);
                sig[w] = 0;
                types = realloc(types, sizeof(char *) * (ntypes + 1));
                types[ntypes++] = sig;
            }
        } else if (id == 2) {
            uint32_t n = wleb(&s);
            for (uint32_t i = 0; i < n && !s.bad; i++) {
                uint32_t a = wleb(&s);
                const unsigned char *mod = s.p;
                s.p += a;
                uint32_t c = wleb(&s);
                const unsigned char *fn = s.p;
                s.p += c;
                if (s.p >= s.end) {
                    s.bad = 1;
                    break;
                }
                unsigned char kind = *s.p++;
                if (kind == 0) {
                    uint32_t t = wleb(&s);
                    itype = realloc(itype, sizeof(uint32_t) * (nimp + 1));
                    itype[nimp++] = t;
                    if (a == 3 && !memcmp(mod, "jdh", 3) && c < 64) {
                        char nm[64];
                        memcpy(nm, fn, c);
                        nm[c] = 0;
                        WIMP = realloc(WIMP, sizeof(char *) * (NWIMP + 1));
                        WIMP[NWIMP++] = xdup(nm);
                    }
                } else if (kind == 1) {
                    s.p++;
                    uint32_t fl = wleb(&s);
                    wleb(&s);
                    if (fl & 1) wleb(&s);
                } else if (kind == 2) {
                    uint32_t fl = wleb(&s);
                    wleb(&s);
                    if (fl & 1) wleb(&s);
                } else if (kind == 3) {
                    s.p += 2;
                } else {
                    s.bad = 1;
                }
            }
        } else if (id == 3) {
            uint32_t n = wleb(&s);
            for (uint32_t i = 0; i < n && !s.bad; i++) {
                uint32_t t = wleb(&s);
                ftype = realloc(ftype, sizeof(uint32_t) * (nfunc + 1));
                ftype[nfunc++] = t;
            }
        } else if (id == 7) {
            uint32_t n = wleb(&s);
            for (uint32_t i = 0; i < n && !s.bad; i++) {
                uint32_t nl = wleb(&s);
                if ((size_t)(s.end - s.p) < nl + 1) {
                    s.bad = 1;
                    break;
                }
                char *name = xalloc(nl + 1);
                memcpy(name, s.p, nl);
                name[nl] = 0;
                s.p += nl;
                unsigned char kind = *s.p++;
                uint32_t idx = wleb(&s);
                if (kind != 0) {
                    free(name);
                    continue;
                }
                uint32_t t = idx < (uint32_t)nimp ? itype[idx]
                                                  : (idx - nimp < (uint32_t)nfunc ? ftype[idx - nimp] : 0xFFFFFFFFu);
                ex = realloc(ex, sizeof(WExp) * (*count + 1));
                ex[*count].name = name;
                ex[*count].sig = t < (uint32_t)ntypes ? types[t] : "?";
                (*count)++;
            }
        }
    }
    return ex;
}

static const char *expSig(WExp *ex, int n, const char *prefix, const char *name) {
    size_t pl = strlen(prefix);
    for (int i = 0; i < n; i++)
        if (!strncmp(ex[i].name, prefix, pl) && !strcmp(ex[i].name + pl, name)) return ex[i].sig;
    return NULL;
}

static void libHostMsg(void *ud, const char *fn, const char *perm) {
    Lib *L = ud;
    if (!perm) lerr(L, "jdh_%s 은(는) 엔진이 주는 함수가 아닙니다 (jdh.h 에 있는 것만 쓸 수 있습니다)", fn);
    else if (strchr(perm, '|'))
        lerr(L, "jdh_%s 을(를) 쓰려면 선언의 \"permissions\" 에 \"network\" 나 \"server\" 가 있어야 합니다", fn);
    else lerr(L, "jdh_%s 을(를) 쓰려면 선언의 \"permissions\" 에 \"%s\" 가 있어야 합니다", fn, perm);
}

/* 컴파일된 것이 선언과 맞는지: 명령어 · 값이 모두 있고 인자 형식이 같은지 */
static void checkWasm(Lib *L, const unsigned char *b, size_t len) {
    int n;
    WExp *ex = wasmExports(b, len, &n);
    if (!ex && !n) {
        lerr(L, "컴파일 결과를 읽을 수 없습니다");
        return;
    }
    JV *cm = jget(L->json, "commands"), *vs = jget(L->json, "values");
    if (cm && cm->k == J_OBJ)
        for (int i = 0; i < cm->n; i++) {
            const char *name = cm->keys[i];
            JV *ps = jget(cm->items[i], "params");
            if (!ps || ps->k != J_ARR) continue;
            char want[256];
            size_t w = 0;
            char proto[1024] = "";
            int okp = 1;
            for (int k = 0; k < ps->n && w < sizeof want - 12; k++) {
                PTy t;
                char pb[256];
                if (ps->items[k]->k != J_STR || !ptParse(ps->items[k]->str, &t)) {
                    okp = 0;
                    break;
                }
                /* wasm 인자: float → f64 (d) · 나머지 (int · bit · 글자 주소 · 리스트 주소 · 개수) → i32 (i) */
                if (t.k == PK_LIST && !t.var)
                    for (int q = 0; q < t.n && w < sizeof want - 12; q++) want[w++] = t.el[q] == PK_FLOAT ? 'd' : 'i';
                else if (t.k == PK_FLOAT || t.k == PK_MAT12)
                    for (int q = 0; q < ptSlots(&t); q++) want[w++] = 'd';
                else
                    for (int q = 0; q < ptSlots(&t); q++) want[w++] = 'i';
                ptProto(&t, pb, sizeof pb);
                if (strlen(proto) + strlen(pb) + 3 < sizeof proto) {
                    if (k) strcat(proto, ", ");
                    strcat(proto, pb);
                }
            }
            if (!okp) continue;
            JV *rv = jget(cm->items[i], "returns");
            const char *rt = rv && rv->k == J_STR ? rv->str : NULL;
            want[w++] = '>';
            if (rt) want[w++] = !strcmp(rt, "float") ? 'd' : 'i';
            want[w] = 0;
            if (!ps->n) strcpy(proto, "void");
            char how[1200];
            if (rt) snprintf(how, sizeof how, "JDH_FUNCTION(%s, %s, %s)", ctyOf(rt), name, proto);
            else snprintf(how, sizeof how, "JDH_COMMAND(%s, %s)", name, proto);
            const char *sig = expSig(ex, n, "jdh_cmd_", name);
            if (!sig) lerr(L, "명령어 '%s' 이(가) C 구현에 없습니다 — %s { … } 가 필요합니다", name, how);
            else if (strcmp(sig, want))
                lerr(L, "명령어 '%s' 의 인자 · 돌려주는 값이 선언과 다릅니다 — 선언대로라면 %s", name, how);
        }
    if (vs && vs->k == J_OBJ)
        for (int i = 0; i < vs->n; i++) {
            const char *name = vs->keys[i];
            if (vs->items[i]->k != J_STR) continue;
            const char *t = vs->items[i]->str, *want = !strcmp(t, "float") ? ">d" : ">i",
                       *ct = !strcmp(t, "float")                              ? "double"
                             : !strcmp(t, "string") || !strcmp(t, "compound") ? "const char *"
                                                                              : "int";
            const char *sig = expSig(ex, n, "jdh_val_", name);
            if (!sig)
                lerr(L, "값 '%s' 이(가) C 구현에 없습니다 — JDH_VALUE(%s, %s) { return …; } 가 필요합니다", name, ct,
                     name);
            else if (strcmp(sig, want))
                lerr(L, "값 '%s' 의 형식이 선언과 다릅니다 — 선언대로라면 JDH_VALUE(%s, %s)", name, ct, name);
        }
    /* 엔진 기능 (host 함수) 과 권한 */
    hostCheck(jget(L->json, "permissions"), libHostMsg, L);
    /* 선언에 없는데 구현에만 있는 것 */
    for (int i = 0; i < n; i++) {
        if (!strncmp(ex[i].name, "jdh_cmd_", 8) && !(cm && cm->k == J_OBJ && jget(cm, ex[i].name + 8)))
            lwarn(L, "C 구현의 명령어 '%s' 이(가) 선언(jdl.json)에 없습니다 — 코드에서 쓸 수 없습니다", ex[i].name + 8);
        if (!strncmp(ex[i].name, "jdh_val_", 8) && !(vs && vs->k == J_OBJ && jget(vs, ex[i].name + 8)))
            lwarn(L, "C 구현의 값 '%s' 이(가) 선언(jdl.json)에 없습니다 — 코드에서 쓸 수 없습니다", ex[i].name + 8);
    }
}

/* 선언 검사 → 컴파일 → 결과 검사 → 담을 파일 목록 */
static void libPrepare(Lib *L) {
    libCheck(L);
    if (L->errors) return;
    char *bd = fmtdup("%s/build", L->dir);
    mkdirs(bd);
    char *out = fmtdup("%s/lib.wasm", bd);
    if (compileWasm(L, out)) {
        size_t len;
        unsigned char *b = readAll(out, &len);
        if (!b) lerr(L, "컴파일 결과를 읽을 수 없습니다: %s", out);
        else {
            checkWasm(L, b, len);
            addEnt(L, "lib.wasm", b, len);
        }
    }
    for (int i = 0; i < L->ncsrc; i++) {
        char *fp = fmtdup("%s/%s", L->dir, L->csrc[i]);
        size_t len;
        unsigned char *b = readAll(fp, &len);
        if (b) addEnt(L, L->csrc[i], b, len);
        free(fp);
    }
    /* lore.md (라이브러리 폴더 바로 아래) = 설명서 한 장 → doc/lore.md 로 맨 앞에 · doc/ 폴더도 그대로 (doc/lore.md
     * 도 있으면 폴더의 lore.md 가 이김) */
    {
        char *lp = fmtdup("%s/lore.md", L->dir);
        size_t len;
        unsigned char *b = isFile(lp) ? readAll(lp, &len) : NULL;
        if (b) addEnt(L, "doc/lore.md", b, len);
        free(lp);
        int n0 = L->nents;
        addFolder(L, "doc");
        for (int i = n0; b && i < L->nents; i++)
            if (!strcmp(L->ents[i].name, "doc/lore.md")) {
                free(L->ents[i].name);
                free(L->ents[i].data);
                memmove(&L->ents[i], &L->ents[i + 1], sizeof(Ent) * (L->nents - i - 1));
                L->nents--;
                break;
            }
    }
    { /* lang/<언어>.json = 보이는 글 {"키": "글"} — jdh.h 의 jdh_tr · jdh_t 가 읽음 */
        int n0 = L->nents;
        addFolder(L, "lang");
        static const char *const CODES[] = {"lang/ko.json",    "lang/en.json",    "lang/ja.json",
                                            "lang/zh-CN.json", "lang/zh-TW.json", NULL};
        for (int i = n0; i < L->nents; i++) {
            int ok = 0;
            for (int c = 0; CODES[c]; c++)
                if (!strcmp(L->ents[i].name, CODES[c])) ok = 1;
            if (!ok) {
                lwarn(L, "%s: 언어 파일 이름은 ko · en · ja · zh-CN · zh-TW .json 중 하나입니다 — 쓰이지 않습니다",
                      L->ents[i].name);
                continue;
            }
            char *t = xalloc(L->ents[i].len + 1);
            memcpy(t, L->ents[i].data, L->ents[i].len);
            t[L->ents[i].len] = 0;
            const char *err;
            int line;
            JV *j = jparse(t, &err, &line);
            if (!j) lerr(L, "%s %d번째 줄: JSON 이 올바르지 않습니다 — %s", L->ents[i].name, line, err);
            else if (j->k != J_OBJ) lerr(L, "%s: 맨 바깥은 {\"키\": \"글\", …} 이어야 합니다", L->ents[i].name);
            else
                for (int q = 0; q < j->n; q++)
                    if (j->items[q]->k != J_STR) {
                        lerr(L, "%s: '%s' 의 값이 글자가 아닙니다 (\"…\" 로)", L->ents[i].name, j->keys[q]);
                        break;
                    }
            free(t);
        }
    }
    free(out);
    free(bd);
}
