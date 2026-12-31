/* run/u02_ext.c — 사용자 라이브러리 (JDH) C 구현 연결 · 호스트 함수
 * run.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- 사용자 라이브러리 (JDH) — 실행기와 함께 컴파일된 C 구현 ---------- */
#include "../jdh_native.h"
static const char *EXT_CUR = ""; /* 지금 불리고 있는 라이브러리 (jdh_log · jdh_error 가 누구 것인지) */
static Node *EXT_NODE = NULL;
static const JdhCmd *EXT_CMD;
static int EXT_NA; /* py.c 가 어떤 def 인지 · 인자 몇 개인지 알 때 */

const JdhCmd *jdh__cmd(void) { return EXT_CMD; }

int jdh__nargs(void) { return EXT_NA; }

void jdh__raw_fail(const char *text) {
    if (EXT_NODE) jb_fail(EXT_NODE->file, EXT_NODE->line, "%s", text);
    jb_fail("", 0, "%s", text);
}

/* 디버그 로그: print 와 같은 곳 (표준 출력) — 내보낸 EXE 는 창 프로그램이라 화면에는 안 보이고,  game.exe > log.txt
 * 처럼 받아야 보임 */
/* 링크 [[주소|색]] = "\x1d주소\x1f#rrggbb\x1e" (lex.c) — 여는 주소: 방식이 없으면 https:// · http · https · mailto 만 */
int RT_LINK_VT = 1;

char *jb_link_href(const char *u, size_t n) {
    size_t k = 0;
    while (k < n && (isalnum((unsigned char)u[k]) || u[k] == '+' || u[k] == '.' || u[k] == '-')) k++;
    int hasScheme = k > 0 && k < n && u[k] == ':' && isalpha((unsigned char)u[0]);
    if (!hasScheme) return jb_fmt("https://%.*s", (int)n, u);
    if ((k == 4 && !strncasecmp(u, "http", 4)) || (k == 5 && !strncasecmp(u, "https", 5)) ||
        (k == 6 && !strncasecmp(u, "mailto", 6)))
        return jb_fmt("%.*s", (int)n, u);
    return NULL;
}

/* 콘솔 · 로그 칸으로: ESC]8;;주소 ESC\ + 24비트 색 + 밑줄 + 글자 + 되돌림 (VT 가 없는 콘솔이면 주소만) */
char *jb_link_term(const char *s) {
    size_t cap = strlen(s) * 2 + 64, n = 0;
    char *o = jb_alloc(cap);
#define PUT(p_, l_) \
    do { \
        size_t L_ = (l_); \
        while (n + L_ + 1 > cap) { \
            cap *= 2; \
            o = jb_realloc(o, cap); \
        } \
        memcpy(o + n, (p_), L_); \
        n += L_; \
    } while (0)
    for (const char *p = s; *p;) {
        const char *a = strchr(p, 0x1d), *b = a ? strchr(a, 0x1f) : NULL, *e = b ? strchr(b, 0x1e) : NULL;
        if (!e) {
            PUT(p, strlen(p));
            break;
        }
        PUT(p, (size_t)(a - p));
        int uo = a[1] == 0x1c; /* 밑줄만 (주소 없음 · render.c 의 linkLine 과 같음) */
        const char *u = a + 1 + uo;
        size_t un = (size_t)(b - u);
        if (!RT_LINK_VT) PUT(u, un);
        else if (uo && e - b != 8) {
            PUT("\x1b[4m", 4);
            PUT(u, un);
            PUT("\x1b[24m", 5);
        } else {
            int r = 0xff, g = 0xd1, bl = 0x66;
            if (e - b == 8) {
                long v = strtol(b + 2, NULL, 16);
                r = v >> 16 & 255;
                g = v >> 8 & 255;
                bl = v & 255;
            }
            char *h = uo ? NULL : jb_link_href(u, un);
            char *x;
            if (h) {
                x = jb_fmt("\x1b]8;;%s\x1b\\", h);
                PUT(x, strlen(x));
                free(x);
            }
            x = jb_fmt("\x1b[38;2;%d;%d;%dm\x1b[4m", r, g, bl);
            PUT(x, strlen(x));
            free(x);
            PUT(u, un);
            PUT("\x1b[24m\x1b[39m", 10);
            if (h) {
                PUT("\x1b]8;;\x1b\\", 7);
                free(h);
            }
        }
        p = e + 1;
    }
    o[n] = 0;
    return o;
#undef PUT
}

void jdh_log(const char *text) {
    printf("[%s] %s\n", EXT_CUR, text ? text : "");
    fflush(stdout);
}

void jdh_error(const char *text) {
    if (EXT_NODE) jb_fail(EXT_NODE->file, EXT_NODE->line, "라이브러리 '%s': %s", EXT_CUR, text ? text : "");
    jb_fail("", 0, "라이브러리 '%s': %s", EXT_CUR, text ? text : "");
}

/* jaw.Lang — 게임을 켠 사람 (접속한 사람) 의 언어: JDH_LANG (Dev. 에서 띄우면 Dev. 의 언어 · HTML · APK = 브라우저
 *   언어) · 없으면 시스템 언어
 *   → ko · en · ja · zh-CN · zh-TW · 그 밖은 앞 부분 소문자 (fr · de …) · 모르면 en — Lite 의 jawLang 과 같게 */
#if !defined(JB_WASM)
void jb_sys_lang(char *out, int n);
#endif
const char *jaw_lang(void) {
    static char c[16];
    if (c[0]) return c;
    char raw[64] = "";
    const char *e = getenv("JDH_LANG");
    if (e && *e) snprintf(raw, sizeof raw, "%s", e);
#if !defined(JB_WASM)
    else jb_sys_lang(raw, sizeof raw);
#endif
    char p[16];
    int i = 0;
    for (; raw[i] && raw[i] != '-' && raw[i] != '_' && raw[i] != '.' && raw[i] != '@' && i < 15; i++)
        p[i] = (char)tolower((unsigned char)raw[i]);
    p[i] = 0;
    for (int k = 0; p[k]; k++)
        if (p[k] < 'a' || p[k] > 'z') {
            p[0] = 0;
            break;
        }
    if (!p[0] || !strcmp(p, "c") || !strcmp(p, "posix")) strcpy(p, "en");
    if (!strcmp(p, "zh"))
        snprintf(c, sizeof c, "%s",
                 strstr(raw, "TW") || strstr(raw, "tw") || strstr(raw, "HK") || strstr(raw, "hk") ||
                         strstr(raw, "MO") || strstr(raw, "Hant")
                     ? "zh-TW"
                     : "zh-CN");
    else snprintf(c, sizeof c, "%s", p);
    return c;
}

/* 보이는 글의 언어 (jdh.h 의 jdh_lang · jdh_tr) — JDH_LANG (Dev. · jdh · 웹은 브라우저 언어) · 없으면 Windows 언어 ·
 * 그 밖은 en */
static const char *jdh__langCode(void) {
    static char c[8];
    if (c[0]) return c;
    const char *e = getenv("JDH_LANG"), *r = "en";
    if (e && *e) {
        if (!strncmp(e, "ko", 2)) r = "ko";
        else if (!strncmp(e, "ja", 2)) r = "ja";
        else if (!strncmp(e, "zh", 2))
            r = (strstr(e, "TW") || strstr(e, "tw") || strstr(e, "HK") || strstr(e, "hk") || strstr(e, "Hant"))
                    ? "zh-TW"
                    : "zh-CN";
    }
#if !defined(JB_WASM)
    else
        r = jb_win_ui_lang(); /* Windows 표시 언어 · 리눅스 LANG */
#endif
    snprintf(c, sizeof c, "%s", r);
    return c;
}

static int jdh__out(const char *s, size_t n, char *out, int cap) {
    if (out && cap > 0) {
        size_t k = n < (size_t)cap - 1 ? n : (size_t)cap - 1;
        memcpy(out, s, k);
        out[k] = 0;
    }
    return (int)n;
}

int jdh_lang(char *out, int n) {
    const char *c = jdh__langCode();
    return jdh__out(c, strlen(c), out, n);
}

/* 평평한 JSON {"키": "글"} 에서 키의 글을 풀어 b 에 (\n \" \\ \uXXXX) — 없으면 -1 */
static int jdh__jsonGet(const char *j, const char *key, char **b) {
    size_t kl = strlen(key);
    const char *p = j;
    while ((p = strchr(p, '"'))) {
        const char *k = ++p;
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) p++;
            p++;
        }
        if (!*p) return -1;
        size_t n = (size_t)(p - k);
        p++;
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p != ':') continue; /* 값 쪽의 글자였음 */
        p++;
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p != '"') continue;
        const char *v = ++p;
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) p++;
            p++;
        }
        if (!*p) return -1;
        if (n != kl || memcmp(k, key, kl)) {
            p++;
            continue;
        }
        char *o = malloc((size_t)(p - v) * 3 + 1);
        size_t w = 0;
        for (const char *q = v; q < p; q++) {
            if (*q != '\\') {
                o[w++] = *q;
                continue;
            }
            q++;
            switch (*q) {
                case 'n': o[w++] = '\n'; break;
                case 't': o[w++] = '\t'; break;
                case 'r': o[w++] = '\r'; break;
                case 'b': o[w++] = '\b'; break;
                case 'f': o[w++] = '\f'; break;
                case 'u': {
                    unsigned u = 0;
                    int ok = 1;
                    for (int i = 1; i <= 4; i++) {
                        char h = q[i];
                        u <<= 4;
                        if (h >= '0' && h <= '9') u |= h - '0';
                        else if (h >= 'a' && h <= 'f') u |= h - 'a' + 10;
                        else if (h >= 'A' && h <= 'F') u |= h - 'A' + 10;
                        else ok = 0;
                    }
                    if (!ok) {
                        o[w++] = 'u';
                        break;
                    }
                    q += 4;
                    if (u >= 0xD800 && u < 0xDC00 && q[1] == '\\' && q[2] == 'u') {
                        unsigned l = (unsigned)strtoul((char[5]){q[3], q[4], q[5], q[6], 0}, NULL, 16);
                        if (l >= 0xDC00 && l < 0xE000) {
                            u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00);
                            q += 6;
                        }
                    }
                    if (u < 0x80) o[w++] = (char)u;
                    else if (u < 0x800) {
                        o[w++] = (char)(0xC0 | u >> 6);
                        o[w++] = (char)(0x80 | (u & 63));
                    } else if (u < 0x10000) {
                        o[w++] = (char)(0xE0 | u >> 12);
                        o[w++] = (char)(0x80 | (u >> 6 & 63));
                        o[w++] = (char)(0x80 | (u & 63));
                    } else {
                        o[w++] = (char)(0xF0 | u >> 18);
                        o[w++] = (char)(0x80 | (u >> 12 & 63));
                        o[w++] = (char)(0x80 | (u >> 6 & 63));
                        o[w++] = (char)(0x80 | (u & 63));
                    }
                    break;
                }
                default: o[w++] = *q;
            }
        }
        o[w] = 0;
        *b = o;
        return (int)w;
    }
    return -1;
}

int jdh_tr(const char *key, char *out, int n) {
    if (!key) key = "";
    const JdhLib *L = NULL;
    for (int i = 0; i < JDH_NLIBS; i++)
        if (!strcmp(JDH_LIBS[i].id, EXT_CUR)) {
            L = &JDH_LIBS[i];
            break;
        }
    if (L && L->lang) {
        const char *want[3] = {jdh__langCode(), "en", "ko"};
        for (int w = 0; w < 3; w++)
            for (int i = 0; L->lang[i] && L->lang[i + 1]; i += 2)
                if (!strcmp(L->lang[i], want[w])) {
                    char *v;
                    int k = jdh__jsonGet(L->lang[i + 1], key, &v);
                    if (k >= 0) {
                        int r = jdh__out(v, (size_t)k, out, n);
                        free(v);
                        return r;
                    }
                }
    }
    return jdh__out(key, strlen(key), out, n);
}

/* host 함수 쪽 (gfx.c · render.c) 에서: 지금 불리고 있는 라이브러리 · 그 라이브러리 이름으로 오류 */
const char *jdh__cur(void) { return EXT_CUR; }

void jdh__fail(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char b[600];
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    jdh_error(b);
}

/* 사용자 라이브러리 파일 (lib 폴더의 .jbx · 예전 자리 ext/) — 라이브러리 · 코드가 읽지 못함 */
static int jbxPath(const char *p) {
    size_t L = p ? strlen(p) : 0;
    return !p || !strncmp(p, "ext/", 4) || (L >= 4 && !strcasecmp(p + L - 4, ".jbx"));
}

/* "files.read": 이 프로젝트의 파일 (사용자 라이브러리 .jbx 와 프로젝트 밖은 안 됨) — 텍스트 파일은 에디터처럼 줄바꿈이 \n */
extern const unsigned char *proj_bytes(const char *path, size_t *len);
const unsigned char *jb_out_bytes(const char *path, size_t *len); /* u06 */

static const unsigned char *xfile(const char *path, size_t *len) {
    if (!path || !*path || path[0] == '/' || path[0] == '\\' || strstr(path, "..") || strchr(path, ':') ||
        jbxPath(path))
        return NULL;
    /* 이번 실행에서 쓴 파일 (files.write · genJson …) 먼저 */
    const unsigned char *w = jb_out_bytes(path, len);
    if (w) return w;
    return proj_bytes(path, len);
}

int jdh_file_size(const char *path) {
    size_t n;
    const unsigned char *b = xfile(path, &n);
    return b ? (int)(n > 0x7fffffff ? 0x7fffffff : n) : -1;
}

int jdh_file_read(const char *path, void *buf, int n) {
    size_t L;
    const unsigned char *b = xfile(path, &L);
    if (!b) return -1;
    if (n < 0) n = 0;
    size_t k = L < (size_t)n ? L : (size_t)n;
    if (k && buf) memcpy(buf, b, k);
    return (int)k;
}

/* "files.write": 이 프로젝트 안의 파일을 만들거나 덮어씀 — 코드 (.jb · .jbl) · project.jbs · 라이브러리 (.jbx) ·
 * 프로젝트 밖은 안 됨 */
extern int jb_write_proj(const char *raw, const char *from, const unsigned char *b, size_t n, char **outPath);

int jdh_file_write(const char *path, const void *buf, int n) {
    if (!path || !*path || path[0] == '/' || path[0] == '\\' || strstr(path, "..") || strchr(path, ':') ||
        jbxPath(path) || n < 0 || (n && !buf))
        return -1;
    return jb_write_proj(path, "/", (const unsigned char *)buf, (size_t)n, NULL) ? n : -1;
}

/* "store": Use Store 와 같은 저장 모음 (값은 JSON 글자) */
extern int store_x_set(const char *col, const char *key, const char *json),
    store_x_get(const char *col, const char *key, char *out, int n), store_x_remove(const char *col, const char *key),
    store_x_append(const char *col, const char *json);

int jdh_store_set(const char *col, const char *key, const char *json) { return store_x_set(col, key, json); }

int jdh_store_get(const char *col, const char *key, char *out, int n) { return store_x_get(col, key, out, n); }

int jdh_store_remove(const char *col, const char *key) { return store_x_remove(col, key); }

int jdh_store_append(const char *col, const char *json) { return store_x_append(col, json); }

/* 리스트 · 행렬 인자 — 에디터의 jbxArg 와 같은 검사 · 같은 문구 */
static const char *xtyName(int t) {
    return t == JDH_T_INT ? "int" : t == JDH_T_FLOAT ? "float" : t == JDH_T_STRING ? "string" : "bit";
}

/* 소수점 아래는 버림 */
static int xint(double x) {
    return x != x ? 0 : x >= 2147483647.0 ? 2147483647 : x <= -2147483648.0 ? (-2147483647 - 1) : (int)x;
}

static void xitem(Node *n, const char *cmd, int ai, int ii, int t, Value it, JdhArg *out, char **sOut) {
    if (t == JDH_T_STRING ? it.k != V_STR : it.k != V_NUM) {
        char *k = kind_txt(it);
        RT(n, "'%s' 의 %d번째 값의 %d번째 항목은 %s 형식이어야 합니다 (받은 값: %s)", cmd, ai + 1, ii + 1, xtyName(t),
           k);
    }
    if (t == JDH_T_STRING) *sOut = it.u.s;
    else if (t == JDH_T_FLOAT) out->d = it.u.n;
    else if (t == JDH_T_BIT) out->i = it.u.n != 0 && it.u.n == it.u.n;
    else out->i = xint(it.u.n);
}

/* 사용자 라이브러리 명령 부르기 — ret 이 있으면 돌려준 값을 넣음 */
static Value ext_ret(Node *c, const char *lib, const char *name, int ty, JdhArg o);

static void ext_invoke(Node *c, Env *env, Value *ret) {
    const JdhCmd *cm = c->ext;
    JdhArg a[JDH_MAXSLOT + 8];
    Value keep[8];
    int nk = 0;
    void *heap[8];
    int nh = 0;
    char *tmp[JDH_MAXSLOT + 8];
    int nt = 0, k = 0;
    static const JdhPT ANYPT = {JDH_T_ANY};
    int na = cm->py ? c->args.n : cm->np; /* 파이썬: 기본값 · *args 때문에 받은 개수만큼 */
    a[0].i = 0;
    for (int i = 0; i < na; i++) {
        const JdhPT *pt = i < cm->np ? &cm->p[i] : &ANYPT;
        Node *an = c->args.v[i];
        Value v = chkd(ev(an, env), an);
        switch (pt->t) {
            case JDH_T_ANY: { /* 파이썬의 아무 값 — JSON (int / float 는 검사 형식으로 · data = {"\u0001d": 16진수}) */
                char *j;
                if (v.k == V_NUM) {
                    int ty = an->chk ? an->chk : an->ty;
                    double d = v.u.n;
                    if (ty == TY_BIT) j = jb_strdup(d != 0 ? "true" : "false");
                    else if (ty == TY_FLOAT || d != d || d - floor(d) != 0 || fabs(d) > 9e15) {
                        j = isfinite(d) ? jb_fmt("%.17g", d)
                                        : jb_strdup(d != d  ? "NaN"
                                                    : d > 0 ? "Infinity"
                                                            : "-Infinity");
                        if (isfinite(d) && !strpbrk(j, ".eE")) {
                            char *x = jb_fmt("%s.0", j);
                            free(j);
                            j = x;
                        }
                    } else j = jb_fmt("%.0f", d);
                }
#ifndef JB_WASM
                /* 공유 버퍼 = 같은 메모리 (파이썬 memoryview · JS ArrayBuffer) */
                else if (v.k == V_DATA && v.u.dt->shared)
                    j = jb_fmt("{\"\\u0001m\":[%.0f,%d]}", (double)(uintptr_t)v.u.dt->b, (int)v.u.dt->n);
#endif
                else if (v.k == V_DATA) {
                    char *h = data_hex_all(v);
                    j = jb_fmt("{\"\\u0001d\":\"%s\"}", h);
                    free(h);
                } else j = json_of(v);
                v_free(&v);
                tmp[nt] = j;
                a[k++].s = tmp[nt++];
                break;
            }
            case JDH_T_INT:
                a[k++].i = v.k == V_NUM ? (int)v.u.n : 0;
                v_free(&v);
                break;
            case JDH_T_BIT:
                a[k++].i = v.k == V_NUM && v.u.n != 0;
                v_free(&v);
                break;
            case JDH_T_FLOAT:
                a[k++].d = v.k == V_NUM ? v.u.n : 0;
                v_free(&v);
                break;
            case JDH_T_MAT12:
                a[k].d = v.k == V_MAT ? v.u.m->d[0] : 0;
                a[k + 1].d = v.k == V_MAT ? v.u.m->d[1] : 0;
                k += 2;
                v_free(&v);
                break;
            case JDH_T_LIST: {
                if (v.k != V_LIST) {
                    char *kt = kind_txt(v);
                    RT(an, "'%s' 의 %d번째 값은 리스트여야 합니다 (받은 값: %s)", c->name, i + 1, kt);
                }
                List *L = v.u.l;
                if (!pt->var) {
                    if (L->n != pt->n)
                        RT(an, "'%s' 의 %d번째 값은 항목이 %d개인 리스트여야 합니다 (받은 것: %d개)", c->name, i + 1,
                           pt->n, L->n);
                    for (int q = 0; q < pt->n; q++) {
                        char *so = NULL;
                        xitem(an, c->name, i, q, pt->el[q], L->items[q], &a[k], &so);
                        if (so) a[k].s = so;
                        k++;
                    }
                } else {
                    int t = pt->el[0], n = L->n;
                    void *arr;
                    if (t == JDH_T_FLOAT) {
                        double *d = jb_alloc(sizeof(double) * (n ? n : 1));
                        for (int q = 0; q < n; q++) {
                            JdhArg o;
                            xitem(an, c->name, i, q, t, L->items[q], &o, NULL);
                            d[q] = o.d;
                        }
                        arr = d;
                    } else if (t == JDH_T_STRING) {
                        const char **ss = jb_alloc(sizeof(char *) * (n ? n : 1));
                        for (int q = 0; q < n; q++) {
                            char *so = NULL;
                            xitem(an, c->name, i, q, t, L->items[q], NULL, &so);
                            ss[q] = so;
                        }
                        arr = (void *)ss;
                    } else {
                        int *d = jb_alloc(sizeof(int) * (n ? n : 1));
                        for (int q = 0; q < n; q++) {
                            JdhArg o;
                            xitem(an, c->name, i, q, t, L->items[q], &o, NULL);
                            d[q] = o.i;
                        }
                        arr = d;
                    }
                    heap[nh++] = arr;
                    a[k++].p = arr;
                    a[k++].i = n;
                }
                keep[nk++] = v; /* 글자 항목은 리스트 안의 것을 그대로 넘기므로 명령이 끝날 때까지 둠 */
                break;
            }
            case JDH_T_MAT: {
                if (v.k != V_MAT) {
                    char *kt = kind_txt(v);
                    RT(an, "'%s' 의 %d번째 값은 행렬이어야 합니다 (받은 값: %s)", c->name, i + 1, kt);
                }
                Mat *m = v.u.m;
                if ((pt->r && m->r != pt->r) || (pt->c && m->c != pt->c)) {
                    char want[64];
                    snprintf(want, sizeof want, "matrix[%s%.0d, %s%.0d]", pt->r ? "" : "...", pt->r, pt->c ? "" : "...",
                             pt->c);
                    RT(an, "'%s' 의 %d번째 값은 %s 행렬이어야 합니다 (받은 값: matrix[%d, %d])", c->name, i + 1, want,
                       m->r, m->c);
                }
                a[k++].p = m->d;
                if (!pt->r) a[k++].i = m->r;
                if (!pt->c) a[k++].i = m->c;
                keep[nk++] = v;
                break;
            }
            case JDH_T_BUF: { /* 공유 버퍼 — C: 주소 · 바이트 수 (복사 없음) · 파이썬: memoryview (꼬리표 JSON 에 주소) */
                if (v.k != V_DATA || !v.u.dt->shared) {
                    char *kt = v.k == V_DATA ? jb_strdup("일반 data (복사본이라 고친 것이 안 보임)") : kind_txt(v);
                    RT(an, "'%s' 의 %d번째 값은 공유 버퍼 (jaw.share 로 만든 data) 여야 합니다 (받은 값: %s)", c->name,
                       i + 1, kt);
                }
                if (v.u.dt->n > 2147483647u) RT(an, "'%s' 의 %d번째 공유 버퍼가 2GB 를 넘습니다", c->name, i + 1);
#ifdef JB_WASM /* HTML · APK 의 Pyodide: 아직 복사 (bytes) */
                if (cm->py) {
                    char *h = data_hex_all(v);
                    tmp[nt] = jb_fmt("{\"\\u0001d\":\"%s\"}", h);
                    free(h);
                    a[k++].s = tmp[nt++];
                }
#else
                if (cm->py) {
                    tmp[nt] = jb_fmt("{\"\\u0001m\":[%.0f,%d]}", (double)(uintptr_t)v.u.dt->b, (int)v.u.dt->n);
                    a[k++].s = tmp[nt++];
                }
#endif
                else {
                    a[k].p = v.u.dt->b;
                    a[k + 1].i = (int)v.u.dt->n;
                    k += 2;
                }
                v_free(&v);
                break; /* 공유 버퍼는 안 지워지므로 주소가 계속 맞음 */
            }
            case JDH_T_COMPOUND: /* compound 인자 (엔진 1.8) — C 에는 JSON 글자 */
                if (v.k != V_LIST) {
                    char *kt = kind_txt(v);
                    RT(an, "'%s' 의 %d번째 값은 compound 여야 합니다 (받은 값: %s)", c->name, i + 1, kt);
                }
                tmp[nt] = json_of(v);
                a[k++].s = tmp[nt++];
                v_free(&v);
                break;
            default:
                if (v.k == V_STR) {
                    tmp[nt] = v.u.s;
                    a[k++].s = tmp[nt++];
                } else {
                    v_free(&v);
                    a[k++].s = "";
                }
        }
    }
    JdhArg o;
    memset(&o, 0, sizeof o);
    EXT_CUR = c->extLib;
    EXT_NODE = c;
    EXT_CMD = cm;
    EXT_NA = na;
    if (HOUSE) house_flush();
    cm->call(a, &o);
    if (HOUSE) house_load(); /* C · 파이썬이 고친 집 변수 */
    if (ret)
        *ret = ext_ret(c, c->extLib, cm->name, cm->rt, o); /* 인자를 풀기 전에 (받은 글자를 그대로 돌려줄 수 있음) */
    EXT_NODE = NULL;
    for (int i = 0; i < nt; i++) free(tmp[i]);
    for (int i = 0; i < nh; i++) free(heap[i]);
    for (int i = 0; i < nk; i++) v_free(&keep[i]);
}

static int ext_call(Node *c, Env *env) {
    ext_invoke(c, env, NULL);
    return S_OK;
}

static Value ext_value(Node *e) {
    const JdhVal *xv = e->ext;
    JdhArg o;
    memset(&o, 0, sizeof o);
    EXT_CUR = e->extLib;
    EXT_NODE = e;
    xv->get(&o);
    EXT_NODE = NULL;
    return ext_ret(e, e->extLib, xv->name, xv->ty, o);
}

/* 라이브러리가 돌려준 값 (값 · 명령어의 returns) → 엔진 값 */
static Value ext_ret(Node *e, const char *lib, const char *name, int ty, JdhArg o) {
    if (ty == JDH_T_ANY) { /* 파이썬이 돌려준 꼬리표 글자 (py.c) → 값 · 받는 쪽 형식은 chkd 가 봄 */
        const char *s = o.s ? o.s : "n", *v = s + 1;
        int w = e->chk;
        if (w && s[0] != 'n') { /* 받는 형식과 안 맞으면 파이썬 쪽 문구로 */
            int num = s[0] == 'i' || s[0] == 'f' || s[0] == 'b';
            int ok = w == TY_STRING                                  ? s[0] == 's'
                     : (w == TY_INT || w == TY_FLOAT || w == TY_BIT) ? num
                     : (w == TY_LIST || w == TY_COMPOUND)            ? 1
                     : w == TY_DATA                                  ? s[0] == 'd'
                                                                     : 1;
            if (!ok)
                RT(e, "파이썬 '%s' 이(가) %s 을(를) 돌려주어 %s 에 넣을 수 없습니다", name,
                   s[0] == 's'   ? "str"
                   : num         ? "숫자"
                   : s[0] == 'd' ? "bytes"
                                 : "list / dict",
                   ty_name(w));
        }
        switch (s[0]) {
            case 'i':
            case 'f': return v_num(strtod(v, NULL));
            case 'b': return v_num(v[0] == '1');
            case 's': return v_str(v);
            case 'd': {
                size_t n = strlen(v) / 2;
                unsigned char *b = jb_alloc(n ? n : 1);
                for (size_t q = 0; q < n; q++) {
                    unsigned x = 0;
                    sscanf(v + q * 2, "%2x", &x);
                    b[q] = (unsigned char)x;
                }
                return v_data_own(b, n);
            }
            case 'j': {
                Value r;
                int ok = json_parse(v, &r);
                if (ok <= 0) RT(e, "파이썬 '%s' 이(가) 돌려준 값을 읽지 못했습니다", name);
                if (r.k != V_LIST) {
                    Value l = v_list(1);
                    list_push(l.u.l, r);
                    r = l;
                }
                return r;
            }
            default:
                return dflt(e->chk ? e->chk : TY_INT,
                            e->hasChkDims ? e->chkDims : NULL); /* None = 받는 형식의 기본값 */
        }
    }
    if (ty == JDH_T_STRING) return v_str(o.s ? o.s : "");
    /* JSON → compound (jaw.loadJson 과 같은 규칙 · 빈 글자 = []) — 에디터의 JBEXT.val 과 같은 문구 */
    if (ty == JDH_T_COMPOUND) {
        const char *s = o.s ? o.s : "";
        const char *p = s;
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
        if (!*p) return v_list(1);
        Value v;
        int ok = json_parse(s, &v);
        if (ok == 0) RT(e, "라이브러리 '%s' 의 값 '%s' 이(가) 올바른 JSON 이 아닙니다", lib, name);
        if (ok < 0)
            RT(e,
               "라이브러리 '%s' 의 값 '%s' 에 { } (객체)가 있습니다 — compound 값은 [ ] · 숫자 · 문자열 · true/false · null 만 씁니다",
               lib, name);
        if (v.k != V_LIST) {
            Value l = v_list(1);
            list_push(l.u.l, v);
            v = l;
        }
        return v;
    }
    if (ty == JDH_T_FLOAT) return v_num(o.d);
    return v_num(ty == JDH_T_BIT ? (o.i != 0) : o.i);
}

void py_start(void);
void js_start(void);

static void ext_init_all(void) {
    py_start();
    js_start();
    for (int i = 0; i < JDH_NLIBS; i++)
        if (JDH_LIBS[i].init) {
            EXT_CUR = JDH_LIBS[i].id;
            JDH_LIBS[i].init();
        }
}

static void ext_frame_all(double now) {
    static double last = -1;
    double dt = last < 0 ? 0 : now - last;
    last = now;
    for (int i = 0; i < JDH_NLIBS; i++)
        if (JDH_LIBS[i].frame) {
            EXT_CUR = JDH_LIBS[i].id;
            JDH_LIBS[i].frame(dt);
        }
}

static void ext_stop_all(void) {
    for (int i = 0; i < JDH_NLIBS; i++)
        if (JDH_LIBS[i].stop) {
            EXT_CUR = JDH_LIBS[i].id;
            JDH_LIBS[i].stop();
        }
}

/* compound["이름"]: 항목 중 [이름, 값] 짝 (첫 칸이 그 글자인 목록) 의 값 자리 · 없으면 NULL — 서버가 보낸 { } 는 이
 * 꼴로 옴 */
