/* 렉서 — 편집기의 lex() 와 같은 규칙 */
#include "jb.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <ctype.h>

static const char *KW[] = {"Use",  "use",  "Lib",   "call", "var", "public", "if",  "else", "loop", "while", "run",
                           "func", "true", "false", "as",   "obj", "cam",    "spk", "to",   "for",  NULL};
/* double = float 와 같음 (읽을 때 float 로 바꿈) */
static const char *TY[] = {"int", "float", "double", "string", "bit", "matrix", "list", "compound", "data", NULL};

static int inset(const char **set, const char *s, size_t n) {
    for (int i = 0; set[i]; i++)
        if (strlen(set[i]) == n && !memcmp(set[i], s, n)) return 1;
    return 0;
}

static int idstart(unsigned char c) {
    return c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0x80;
}

static int idchar(unsigned char c) { return idstart(c) || (c >= '0' && c <= '9'); }

/* 하이퍼링크 [[주소]] · [[주소|색]] (따옴표 밖) → 문자열 "\x1d주소\x1f#rrggbb\x1e" (편집기 lexLink 와 같은 규칙)
   주소꼴이 아니면 링크가 아님 (리스트 안의 리스트 [[1, 2]] 등은 그대로) · 0 = 링크 아님 · 1 = 링크 (*end 에 끝 자리) */
static int urlish(const char *u, size_t n) {
    if (!n) return 0;
    for (size_t i = 0; i + 2 < n; i++)
        if (u[i] == ':' && u[i + 1] == '/' && u[i + 2] == '/') return i > 0;
    if (n > 4 && !memcmp(u, "www.", 4)) return 1;
    /* 이름.이름 … .tld (tld = 소문자 2자 이상) [:포트] [/ ? # …] */
    size_t e = 0;
    while (e < n && u[e] != '/' && u[e] != '?' && u[e] != '#' && u[e] != ':') e++;
    size_t dot = 0;
    int dots = 0;
    for (size_t i = 0; i < e; i++) {
        char c = u[i];
        if (c == '.') {
            if (i == 0 || u[i - 1] == '.') return 0;
            dots++;
            dot = i;
        } else if (!(isalnum((unsigned char)c) || c == '-')) return 0;
    }
    if (!dots || e - dot - 1 < 2) return 0;
    for (size_t i = dot + 1; i < e; i++)
        if (!(u[i] >= 'a' && u[i] <= 'z')) return 0;
    return 1;
}

int jb_hexcol(const char *c, size_t n, char out[8]) {
    if (n && c[0] == '#') {
        c++;
        n--;
    }
    if (n != 3 && n != 6) return 0;
    for (size_t i = 0; i < n; i++)
        if (!isxdigit((unsigned char)c[i])) return 0;
    if (n == 3) snprintf(out, 8, "#%c%c%c%c%c%c", c[0], c[0], c[1], c[1], c[2], c[2]);
    else snprintf(out, 8, "#%.6s", c);
    for (int i = 1; i < 7; i++) out[i] = (char)tolower((unsigned char)out[i]);
    return 1;
}

static char *lexLink(const char *src, size_t i, size_t len, const char *file, int line, size_t *end) {
    size_t j = i + 2;
    while (j + 1 < len && !(src[j] == ']' && src[j + 1] == ']')) {
        unsigned char c = (unsigned char)src[j];
        if (c <= ' ' || c == '"' || c == '[' || c == ']' || c == ',') return NULL;
        j++;
    }
    if (j + 1 >= len) return NULL;
    const char *u = src + i + 2;
    size_t n = j - (i + 2), un = n;
    const char *bar = memchr(u, '|', n);
    if (bar) un = (size_t)(bar - u);
    if (!urlish(u, un)) return NULL;
    char col[8] = "#ffd166";
    if (bar && !jb_hexcol(bar + 1, n - un - 1, col))
        jb_fail(file, line, "링크의 색은 헥스코드여야 합니다 (예: [[www.example.com|#ff8800]]) — 받은 값: %.*s",
                (int)(n - un - 1), bar + 1);
    *end = j + 2;
    return jb_fmt("\x1d%.*s\x1f%s\x1e", (int)un, u, col);
}

Tok *jb_lex(const char *src, const char *file, int *count) {
    int cap = 256, n = 0, line = 1;
    Tok *t = jb_alloc(sizeof(Tok) * cap);
    size_t i = 0, len = strlen(src);
#define PUSH(T_, V_, L_) \
    do { \
        if (n == cap) { \
            cap *= 2; \
            t = jb_realloc(t, sizeof(Tok) * cap); \
        } \
        memset(&t[n], 0, sizeof(Tok)); \
        t[n].t = (T_); \
        t[n].v = (V_); \
        t[n].line = (L_); \
        n++; \
    } while (0)
    while (i < len) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\n') {
            line++;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') {
            i++;
            continue;
        }
        if (c == 0xEF && (unsigned char)src[i + 1] == 0xBB && (unsigned char)src[i + 2] == 0xBF) {
            i += 3;
            continue;
        } /* BOM */
        if (c == '/' && src[i + 1] == '/') {
            while (i < len && src[i] != '\n') i++;
            continue;
        }
        if (c == '/' && src[i + 1] == '*') {
            int st = line;
            i += 2;
            while (i < len && !(src[i] == '*' && src[i + 1] == '/')) {
                if (src[i] == '\n') line++;
                i++;
            }
            if (i >= len) jb_fail(file, st, "주석(/* */)이 닫히지 않았습니다");
            i += 2;
            continue;
        }
        if (c >= '0' && c <= '9') {
            size_t j = i;
            int isF = 0;
            while (j < len && src[j] >= '0' && src[j] <= '9') j++;
            if (src[j] == '.' && j + 1 < len && src[j + 1] >= '0' && src[j + 1] <= '9') {
                isF = 1;
                j++;
                while (j < len && src[j] >= '0' && src[j] <= '9') j++;
            }
            char buf[64];
            size_t k = j - i < 63 ? j - i : 63;
            memcpy(buf, src + i, k);
            buf[k] = 0;
            PUSH(isF ? T_FLOAT : T_INT, NULL, line);
            t[n - 1].num = strtod(buf, NULL);
            snprintf(t[n - 1].raw, sizeof t[n - 1].raw, "%s", buf);
            i = j;
            continue;
        }
        if (idstart(c)) {
            size_t j = i;
            while (j < len && idchar((unsigned char)src[j])) j++;
            const char *w = jb_intern(src + i, j - i);
            if (inset(TY, src + i, j - i) &&
                !(j - i == 4 &&
                  !memcmp(src + i, "data",
                          4))) { /* 형식 낱말 (int · float · double … · 나중에 더할 것도) 은 이름 자리에서는 그냥 이름
                 — 바로 뒤가 ( (함수 이름 · 부르기) · 바로 앞이 call (변수 이름) 이면 여기서 이름 · 식 · 문장 머리는
                   parse.c typeName · 새 형식 낱말이 예전 코드의 함수 · 변수 이름을 깨지 않게 (data 는 data.이름
                   문법이 있어 빼냄) */
                size_t k = j;
                while (k < len && (src[k] == ' ' || src[k] == '\t')) k++;
                int asName = (k < len && src[k] == '(') || (n > 0 && t[n - 1].t == T_KW && !strcmp(t[n - 1].v, "call"));
                if (asName) {
                    PUSH(T_ID, w, line);
                    i = j;
                    continue;
                }
                /* double = float */
                PUSH(T_TYPE, j - i == 6 && !memcmp(src + i, "double", 6) ? jb_intern("float", 5) : w, line);
                /* raw = 원래 글자 */
                snprintf(t[n - 1].raw, sizeof t[n - 1].raw, "%.*s", (int)(j - i < 31 ? j - i : 31), src + i);
                i = j;
                continue;
            }
            PUSH(inset(KW, src + i, j - i) ? T_KW : inset(TY, src + i, j - i) ? T_TYPE : T_ID, w, line);
            i = j;
            continue;
        }
        if (c == '"') {
            size_t j = i + 1, sc = 64, sn = 0;
            char *s = jb_alloc(sc);
            while (j < len && src[j] != '"') {
                if (src[j] == '\n') jb_fail(file, line, "문자열이 닫히지 않았습니다 (\")");
                char ch;
                if (src[j] == '\\') {
                    if (src[j + 1] == '\n' || src[j + 1] == '\r')
                        jb_fail(file, line, "문자열이 닫히지 않았습니다 (\")");
                    char e = src[j + 1];
                    ch = e == 'n' ? '\n' : e == 't' ? '\t' : e;
                    j += 2;
                    if (!e) break;
                } else ch = src[j++];
                if (sn + 2 > sc) {
                    sc *= 2;
                    s = jb_realloc(s, sc);
                }
                s[sn++] = ch;
            }
            if (j >= len) jb_fail(file, line, "문자열이 닫히지 않았습니다 (\")");
            s[sn] = 0;
            PUSH(T_STR, s, line);
            i = j + 1;
            continue;
        }
        if (c == '[' && src[i + 1] == '[') {
            size_t e;
            char *lk = lexLink(src, i, len, file, line, &e);
            if (lk) {
                PUSH(T_STR, lk, line);
                snprintf(t[n - 1].raw, sizeof t[n - 1].raw, "link");
                i = e;
                continue;
            }
        }
        static const char *TWO[] = {"==", "!=", "<=", ">=", "&&", "||",
                                    "+=", "-=", "*=", "/=", NULL}; /* += -= *= /= = 복합 대입 */
        int two = 0;
        for (int q = 0; TWO[q]; q++)
            if (src[i] == TWO[q][0] && src[i + 1] == TWO[q][1]) {
                PUSH(T_OP, jb_intern(TWO[q], 2), line);
                i += 2;
                two = 1;
                break;
            }
        if (two) continue;
        if (strchr("+-*/%<>=!()[]{};,.|", c) && c) {
            PUSH(T_OP, jb_intern(src + i, 1), line);
            i++;
            continue;
        }
        {
            char ch[8] = {0};
            int k = 1;
            if (c >= 0x80) {
                while (k < 4 && ((unsigned char)src[i + k] & 0xC0) == 0x80) k++;
            }
            memcpy(ch, src + i, k);
            jb_fail(file, line, "알 수 없는 문자입니다: %s", ch);
        }
    }
    PUSH(T_EOF, jb_intern("", 0), line);
    *count = n;
    return t;
#undef PUSH
}
