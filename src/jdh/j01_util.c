/* j01_util.c — 작은 도구 · JSON 읽기
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include "../../win/version.h" /* JDH_VERSION ("0.8.7a" 꼴 · 끝 글자 = 같은 번호의 고친 판) · 설치 프로그램 · exe 버전 정보도 여기서 */
#define JDH_ENGINE_MAJOR 1
#define JDH_ENGINE_MINOR 9 /* 이 JDH 와 짝인 엔진 버전 (에디터의 JB_VER = 주.부.수) */
#define JDH_ENGINE_PATCH 3
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/wait.h>
#include <fcntl.h>
#endif
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#define MKDIR(p) mkdir(p, 0755)
#endif

/* ---------- 작은 도구 ---------- */
static int DIE_PAUSE = 0; /* 오류로 끝날 때 Enter 를 기다림 (jbdev 가 띄운 창이 바로 닫히지 않게) */

static int ERR_OUT; /* 1 = 오류도 표준 출력으로 (jdh build — 출력만 받아 보는 곳에서도 까닭이 보이게) */

static void die(const char *fmt, ...) {
    FILE *o = ERR_OUT ? stdout : stderr;
    va_list ap;
    va_start(ap, fmt);
    fputs("✖ ", o);
    vfprintf(o, fmt, ap);
    fputc('\n', o);
    fflush(o);
    va_end(ap);
    if (DIE_PAUSE) {
        fputs("Enter 를 누르면 닫힙니다…", stderr);
        fflush(stderr);
        getchar();
    }
    exit(1);
}

static void *xalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) die("메모리가 부족합니다");
    return p;
}

static char *xdup(const char *s) {
    size_t n = strlen(s);
    char *r = xalloc(n + 1);
    memcpy(r, s, n + 1);
    return r;
}

static char *fmtdup(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    char *r = xalloc(n + 1);
    va_start(ap, fmt);
    vsnprintf(r, n + 1, fmt, ap);
    va_end(ap);
    return r;
}

static int isDir(const char *p) {
    struct stat st;
    return !stat(p, &st) && S_ISDIR(st.st_mode);
}

static int isFile(const char *p) {
    struct stat st;
    return !stat(p, &st) && S_ISREG(st.st_mode);
}

static unsigned char *readAll(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = xalloc(n + 1);
    size_t r = fread(b, 1, n, f);
    fclose(f);
    b[r] = 0;
    if (len) *len = r;
    return b;
}

static void writeAll(const char *path, const void *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) die("파일을 쓸 수 없습니다: %s", path);
    if (len && fwrite(data, 1, len, f) != len) die("파일을 쓰다가 실패했습니다: %s", path);
    fclose(f);
}

static void mkdirs(const char *path) { /* 중간 폴더까지 */
    char *p = xdup(path);
    for (char *q = p + 1; *q; q++)
        if (*q == '/' || *q == '\\') {
            char c = *q;
            *q = 0;
            MKDIR(p);
            *q = c;
        }
    MKDIR(p);
    free(p);
}

static const char *baseName(const char *p) {
    const char *a = strrchr(p, '/'), *b = strrchr(p, '\\');
    const char *s = a > b ? a : b;
    return s ? s + 1 : p;
}

static int endsWith(const char *s, const char *t) {
    size_t a = strlen(s), b = strlen(t);
    return a >= b && !strcmp(s + a - b, t);
}

/* ---------- JSON (읽기만) ---------- */
enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ };

typedef struct JV {
    int k;
    double num;
    char *str;
    struct JV **items;
    char **keys;
    int n;
} JV;

typedef struct {
    const char *s;
    const char *err;
} JP;

static void jws(JP *p) {
    while (*p->s == ' ' || *p->s == '\t' || *p->s == '\n' || *p->s == '\r') p->s++;
}

static JV *jnew(int k) {
    JV *v = xalloc(sizeof *v);
    memset(v, 0, sizeof *v);
    v->k = k;
    return v;
}

static void utf8put(char **w, unsigned c) {
    if (c < 0x80) *(*w)++ = (char)c;
    else if (c < 0x800) {
        *(*w)++ = (char)(0xC0 | (c >> 6));
        *(*w)++ = (char)(0x80 | (c & 63));
    } else if (c < 0x10000) {
        *(*w)++ = (char)(0xE0 | (c >> 12));
        *(*w)++ = (char)(0x80 | ((c >> 6) & 63));
        *(*w)++ = (char)(0x80 | (c & 63));
    } else {
        *(*w)++ = (char)(0xF0 | (c >> 18));
        *(*w)++ = (char)(0x80 | ((c >> 12) & 63));
        *(*w)++ = (char)(0x80 | ((c >> 6) & 63));
        *(*w)++ = (char)(0x80 | (c & 63));
    }
}

static char *jstr(JP *p) {
    if (*p->s != '"') {
        p->err = "문자열이 필요합니다";
        return NULL;
    }
    p->s++;
    char *out = xalloc(strlen(p->s) + 1), *w = out;
    while (*p->s && *p->s != '"') {
        if (*p->s == '\\') {
            p->s++;
            switch (*p->s) {
                case 'n': *w++ = '\n'; break;
                case 't': *w++ = '\t'; break;
                case 'r': *w++ = '\r'; break;
                case 'b': *w++ = '\b'; break;
                case 'f': *w++ = '\f'; break;
                case 'u': {
                    unsigned c = 0;
                    for (int i = 1; i <= 4; i++) {
                        if (!isxdigit((unsigned char)p->s[i])) {
                            p->err = "\\u 뒤에는 16진수 4자리가 옵니다";
                            free(out);
                            return NULL;
                        }
                        char h[2] = {p->s[i], 0};
                        c = c * 16 + (unsigned)strtol(h, NULL, 16);
                    }
                    p->s += 4;
                    if (c >= 0xD800 && c < 0xDC00 && p->s[1] == '\\' && p->s[2] == 'u') {
                        unsigned d = 0;
                        int okh = 1;
                        for (int i = 3; i <= 6; i++) {
                            if (!isxdigit((unsigned char)p->s[i])) {
                                okh = 0;
                                break;
                            }
                            char h[2] = {p->s[i], 0};
                            d = d * 16 + (unsigned)strtol(h, NULL, 16);
                        }
                        if (okh && d >= 0xDC00 && d < 0xE000) {
                            c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
                            p->s += 6;
                        }
                    }
                    utf8put(&w, c);
                    break;
                }
                case 0:
                    p->err = "문자열이 끝나지 않았습니다";
                    free(out);
                    return NULL;
                default: *w++ = *p->s;
            }
            p->s++;
        } else *w++ = *p->s++;
    }
    if (*p->s != '"') {
        p->err = "문자열이 끝나지 않았습니다";
        free(out);
        return NULL;
    }
    p->s++;
    *w = 0;
    return out;
}

static JV *jval(JP *p, int depth) {
    if (depth > 64) {
        p->err = "너무 깊게 겹쳐 있습니다";
        return NULL;
    }
    jws(p);
    if (*p->s == '"') {
        char *s = jstr(p);
        if (!s) return NULL;
        JV *v = jnew(J_STR);
        v->str = s;
        return v;
    }
    if (*p->s == '{' || *p->s == '[') {
        int obj = *p->s == '{';
        JV *v = jnew(obj ? J_OBJ : J_ARR);
        p->s++;
        jws(p);
        if (*p->s == (obj ? '}' : ']')) {
            p->s++;
            return v;
        }
        for (;;) {
            char *key = NULL;
            if (obj) {
                jws(p);
                key = jstr(p);
                if (!key) return NULL;
                jws(p);
                if (*p->s != ':') {
                    p->err = "':' 이 필요합니다";
                    return NULL;
                }
                p->s++;
            }
            JV *it = jval(p, depth + 1);
            if (!it) return NULL;
            v->items = realloc(v->items, sizeof(JV *) * (v->n + 1));
            v->keys = realloc(v->keys, sizeof(char *) * (v->n + 1));
            v->items[v->n] = it;
            v->keys[v->n] = key;
            v->n++;
            jws(p);
            if (*p->s == ',') {
                p->s++;
                continue;
            }
            if (*p->s == (obj ? '}' : ']')) {
                p->s++;
                return v;
            }
            p->err = obj ? "',' 나 '}' 이 필요합니다" : "',' 나 ']' 이 필요합니다";
            return NULL;
        }
    }
    if (!strncmp(p->s, "true", 4)) {
        p->s += 4;
        JV *v = jnew(J_BOOL);
        v->num = 1;
        return v;
    }
    if (!strncmp(p->s, "false", 5)) {
        p->s += 5;
        return jnew(J_BOOL);
    }
    if (!strncmp(p->s, "null", 4)) {
        p->s += 4;
        return jnew(J_NULL);
    }
    char *end;
    double d = strtod(p->s, &end);
    if (end == p->s) {
        p->err = "값이 필요합니다";
        return NULL;
    }
    p->s = end;
    JV *v = jnew(J_NUM);
    v->num = d;
    return v;
}

static JV *jparse(const char *text, const char **err, int *line) {
    JP p = {text, NULL};
    /* BOM */
    if ((unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) p.s += 3;
    JV *v = jval(&p, 0);
    if (v) {
        jws(&p);
        if (*p.s) {
            p.err = "선언 뒤에 남는 글자가 있습니다";
            v = NULL;
        }
    }
    if (!v) {
        *err = p.err ? p.err : "읽을 수 없습니다";
        int ln = 1;
        for (const char *q = text; q < p.s; q++)
            if (*q == '\n') ln++;
        *line = ln;
    }
    return v;
}

static JV *jget(JV *o, const char *key) {
    if (!o || o->k != J_OBJ) return NULL;
    for (int i = 0; i < o->n; i++)
        if (!strcmp(o->keys[i], key)) return o->items[i];
    return NULL;
}

static const char *jgets(JV *o, const char *key) {
    JV *v = jget(o, key);
    return v && v->k == J_STR ? v->str : NULL;
}
