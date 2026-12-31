/* y3_call.c — 부르기 · 값 바꾸기
 * py.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static int READY;

static void pyEnsure(void) {
    if (READY) return;
    char *why = NULL;
    if (!backendBoot(&why)) pyFail(why);
    READY = 1;
    /* 프로젝트의 .py 전부 (import 용) */
    for (int i = 0; i < P.nfiles; i++) {
        const char *p = P.files[i].path;
        size_t L = strlen(p);
        if (L < 3 || strcmp(p + L - 3, ".py") || !strncmp(p, "__python/", 9) || !strncmp(p, "lib/site/", 9)) continue;
        const char *t = proj_text(p);
        if (!t) continue;
        free(pyOp("src", p, t, ""));
    }
    for (int i = 0; i < NMODS; i++) {
        const char *p = MODS[i]->path, *s = strrchr(p, '/');
        char *dir = s ? jb_fmt("%.*s", (int)(s - p + 1), p) : jb_strdup("");
        free(pyOp("root", dir, "", ""));
        free(dir);
    }
    char *sd = siteDir();
    if (sd) {
        free(pyOp("path", sd, "", ""));
        free(sd);
    }
}

/* 실행이 시작될 때: 쓰는 .py 를 미리 불러 문법 오류 · 맨 위 코드 오류를 바로 알림 */
void py_start(void) {
    if (!USED) return;
    pyEnsure();
    for (int i = 0; i < NMODS; i++) {
        char *r = pyOp("load", MODS[i]->path, "", "");
        if (r[0] == 'e') { /* 끝의 " (파일:줄)" 을 오류 자리로 */
            char *m = r + 1, *o = strrchr(m, '(');
            int ln = 0;
            char file[512] = "";
            if (o && o > m && o[-1] == ' ' && r[strlen(r) - 1] == ')') {
                char *c = strrchr(o, ':');
                if (c && sscanf(c + 1, "%d", &ln) == 1 && c - o - 1 < (int)sizeof file) {
                    memcpy(file, o + 1, c - o - 1);
                    file[c - o - 1] = 0;
                    o[-1] = 0;
                }
            }
            jb_fail(*file ? file : MODS[i]->path, ln, "Python: %s", m);
        }
        free(r);
    }
}

/* 파이썬 파일을 흐름으로 (jaw.setup · sendto · setUpJaw · sendJaw · 시작 파일) — 파일 맨 위부터 · sendJaw 면 그 경로 */
const char *py_flow(const char *path) {
    pyEnsure();
    char *r = pyOp("flow", path, "", "");
    if (r[0] == 's') {
        const char *p = jb_in(r + 1);
        free(r);
        return p;
    }
    if (r[0] == 'e') {
        char *m = r + 1, *o = strrchr(m, '(');
        int ln = 0;
        char file[512] = "";
        if (o && o > m && o[-1] == ' ' && r[strlen(r) - 1] == ')') {
            char *c = strrchr(o, ':');
            if (c && sscanf(c + 1, "%d", &ln) == 1 && c - o - 1 < (int)sizeof file) {
                memcpy(file, o + 1, c - o - 1);
                file[c - o - 1] = 0;
                o[-1] = 0;
            }
        }
        jb_fail(*file ? file : path, ln, "Python: %s", m);
    }
    free(r);
    return NULL;
}

/* ── 인자 → JSON · 돌려받은 꼬리표 → JdhArg ── */
static void jstr(char **b, size_t *n, size_t *cap, const char *s) {
#define PUTC(c) \
    do { \
        if (*n + 8 >= *cap) { \
            *cap = *cap * 2 + 64; \
            *b = jb_realloc(*b, *cap); \
        } \
        (*b)[(*n)++] = (c); \
    } while (0)
    PUTC('"');
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p == '"' || *p == '\\') {
            PUTC('\\');
            PUTC(*p);
        } else if (*p < 0x20) {
            char h[8];
            snprintf(h, sizeof h, "\\u%04x", *p);
            for (char *q = h; *q; q++) PUTC(*q);
        } else PUTC(*p);
    }
    PUTC('"');
}

static void jraw(char **b, size_t *n, size_t *cap, const char *s) {
    for (; *s; s++) PUTC(*s);
}

#undef PUTC
extern const char *jdh__cur(void);
extern const JdhCmd *jdh__cmd(void);
extern int jdh__nargs(void);
extern void jdh__raw_fail(const char *text);

static char *argsJson(const JdhCmd *cm, const JdhArg *a, int na) {
    size_t n = 0, cap = 128;
    char *b = jb_alloc(cap);
    jraw(&b, &n, &cap, "[");
    for (int i = 0; i < na; i++) {
        if (i) jraw(&b, &n, &cap, ",");
        int t = i < cm->np ? cm->p[i].t : JDH_T_ANY;
        char nb[64];
        if (t == JDH_T_INT) {
            snprintf(nb, sizeof nb, "%d", a[i].i);
            jraw(&b, &n, &cap, nb);
        } else if (t == JDH_T_BIT) jraw(&b, &n, &cap, a[i].i ? "true" : "false");
        else if (t == JDH_T_FLOAT) {
            double d = a[i].d;
            if (!isfinite(d)) snprintf(nb, sizeof nb, "%s", d != d ? "NaN" : d > 0 ? "Infinity" : "-Infinity");
            else {
                snprintf(nb, sizeof nb, "%.17g", d);
                if (!strpbrk(nb, ".eE")) strcat(nb, ".0");
            }
            jraw(&b, &n, &cap, nb);
        } else if (t == JDH_T_STRING) jstr(&b, &n, &cap, a[i].s ? a[i].s : "");
        else jraw(&b, &n, &cap, a[i].s && *a[i].s ? a[i].s : "null"); /* ANY · COMPOUND = 이미 JSON */
    }
    jraw(&b, &n, &cap, "]");
    b[n] = 0;
    return b;
}

static char *LAST; /* 돌려준 글자 (다음 부름까지 · JB 의 GIL 이 지켜 줌) */

static const char *tyKo(char c) {
    return c == 'i'   ? "int"
           : c == 'f' ? "float"
           : c == 's' ? "str"
           : c == 'b' ? "bool"
           : c == 'n' ? "None"
           : c == 'd' ? "bytes"
                      : "list / dict";
}

static void toOut(const JdhCmd *cm, char *r, JdhArg *o) {
    if (r[0] == 'e') {
        char *t = jb_fmt("Python: %s", r + 1);
        free(r);
        jdh__raw_fail(t);
    }
    free(LAST);
    LAST = r;
    int rt = cm->rt;
    char k = r[0];
    const char *v = r + 1;
    if (!rt) return;
    if (rt == JDH_T_ANY) {
        o->s = r;
        return;
    }
    if (rt == JDH_T_STRING) {
        if (k == 's') o->s = v;
        else if (k == 'n') o->s = "";
        else goto bad;
        return;
    }
    if (rt == JDH_T_COMPOUND) {
        if (k == 'j') {
            o->s = v;
            return;
        }
        if (k == 'n') {
            o->s = "";
            return;
        }
        size_t n = 0, cap = 64;
        char *b = jb_alloc(cap);
        if (k == 's') jstr(&b, &n, &cap, v);
        else if (k == 'b') jraw(&b, &n, &cap, v[0] == '1' ? "true" : "false");
        else if (k == 'd') jstr(&b, &n, &cap, v);
        else jraw(&b, &n, &cap, v);
        b[n] = 0;
        free(LAST);
        LAST = b;
        o->s = b;
        return;
    }
    if (k == 'n') {
        o->i = 0;
        o->d = 0;
        return;
    }
    if (k != 'i' && k != 'f' && k != 'b') goto bad;
    double d = k == 'b' ? (v[0] == '1') : strtod(v, NULL);
    if (rt == JDH_T_FLOAT) o->d = d;
    else if (rt == JDH_T_BIT) o->i = d != 0;
    else o->i = d != d ? 0 : d >= 2147483647.0 ? 2147483647 : d <= -2147483648.0 ? (-2147483647 - 1) : (int)d;
    return;
bad:;
    char *t = jb_fmt("Python 함수 '%s' 은(는) %s 를 돌려준다고 적혀 있는데 %s 를 돌려주었습니다", cm->name,
                     rt == JDH_T_STRING     ? "str"
                     : rt == JDH_T_COMPOUND ? "list / dict"
                     : rt == JDH_T_FLOAT    ? "float"
                     : rt == JDH_T_BIT      ? "bool"
                                            : "int",
                     tyKo(k));
    jdh__raw_fail(t);
}

static void pyCall(const JdhArg *a, JdhArg *o) {
    pyEnsure();
    const JdhCmd *cm = jdh__cmd();
    const char *id = jdh__cur();
    char *aj = argsJson(cm, a, jdh__nargs());
    char *r = pyOp("call", id + 3, cm->name, aj);
    free(aj);
    toOut(cm, r, o);
}

static void pyInline(const JdhArg *a, JdhArg *o) {
    pyEnsure();
    const JdhCmd *cm = jdh__cmd();
    char *r;
    if (!strcmp(cm->name, "set")) {
        char *v = jb_fmt("[%s]", a[1].s && *a[1].s ? a[1].s : "null");
        r = pyOp("set", a[0].s, v, "");
        free(v);
    } else r = pyOp(cm->name, a[0].s, "", "");
    toOut(cm, r, o);
}
