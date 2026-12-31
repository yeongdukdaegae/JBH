/* gd_data.h — 설명 자료 읽기 · 지금 줄의 명령 찾기
 * guide.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include "jdh_plugin.h"
#include "jdh_port.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#include <malloc.h> /* _heapmin */
#endif

static const JdhHost *H;
static int SIDE, SCL = 100;

static const char *T(const char *k) { return jdhTrU(H, "guide", k); }

static int S(int v) { return (v * SCL + 50) / 100; }

static JdhColor C(int k) { return H->color(k); }

/* ── 자료 ── */
typedef struct {
    char *lib, *name, *kind, *sig, *snip, *doc;
} Cmd; /* AC 안을 가리킴 */

static char *AC;
static Cmd *CM;
static int NCM;

typedef struct {
    char id[40], alias[64];
    int n, fold;
} Lib;

enum { MAXL = 32 };

static Lib LB[MAXL];
static int NLB;

/* 보일 명령 (라이브러리 · 묶음 · 이름 차례) · grp = 묶음 글자 (0 ~ 25 = A ~ Z · +32 = set 뒤의 글자 · 31 = 그 밖) */
typedef struct {
    int lib, cmd, used, grp;
} Item;

static Item *IT;
static int NIT, CAPIT;
static char *TXT;
static unsigned long TSUM;
static int CURPOS = -1;
static int CUR = -1; /* 커서 줄의 명령 (CM 번호) */
static int CURLIB = -1;
static int OPENC = -1; /* 펼친 명령 (CM 번호) */
static int USEDONLY, ISJB;
static char Q[96];
static int QF;
static char OPENED[MAXL][40];
static int NOPENED; /* 펼친 라이브러리 (처음엔 모두 접힘) */
static char GFOLD[256][48];
static int NGF; /* 접은 글자 묶음 「라이브러리/묶음 번호」 */
static int HEREOFF; /* 맨 위 「지금 줄」 칸을 접음 */
static char LANGLOAD[12];

static int isId(int c) { return c == '_' || isalnum((unsigned char)c) || (unsigned char)c >= 0x80; }

static char *slurp(const char *p, long *len) {
    char *b = NULL;
    FILE *f;
#ifdef _WIN32
    wchar_t *w = jpU2W(p);
    f = w ? _wfopen(w, L"rb") : NULL;
    free(w);
#else
    f = fopen(p, "rb");
#endif
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n >= 0 && n < (8 << 20) && (b = (char *)malloc((size_t)n + 1))) {
        n = (long)fread(b, 1, (size_t)n, f);
        b[n] = 0;
        if (len) *len = n;
    }
    fclose(f);
    return b;
}

/* 설명서 폴더 = jdh 실행 파일의 옆 (설치본 bin/ · 저장소) · JBDEV_NATIVE 가 있으면 그것 */
static char *natFile(const char *rel) {
    char p[4600];
    const char *e = getenv("JBDEV_NATIVE");
    if (e && *e) {
        snprintf(p, sizeof p, "%s/%s", e, rel);
        char *b = slurp(p, NULL);
        if (b) return b;
    }
    char d[4000];
    snprintf(d, sizeof d, "%s", H->uJdhPath() ? H->uJdhPath() : "");
    char *s = NULL;
    for (char *q = d; *q; q++)
        if (*q == '/' || *q == '\\') s = q;
    if (s) *s = 0;
    else return NULL;
    static const char *W[] = {"../editor/native", "editor/native", "../../editor/native"};
    for (int i = 0; i < 3; i++) {
        snprintf(p, sizeof p, "%s/%s/%s", d, W[i], rel);
        char *b = slurp(p, NULL);
        if (b) return b;
    }
    return NULL;
}

static char *natLang(const char *fmt) { /* 지금 언어 → en → ko */
    const char *L[3] = {H->uLang(), "en", "ko"};
    char r[200];
    for (int i = 0; i < 3; i++) {
        if (!L[i]) continue;
        snprintf(r, sizeof r, fmt, L[i]);
        char *b = natFile(r);
        if (b) return b;
    }
    return NULL;
}

static void dataFree(void) {
    free(AC);
    AC = NULL;
    free(CM);
    CM = NULL;
    NCM = 0;
    LANGLOAD[0] = 0;
}

static void dataLoad(void) {
    const char *lg = H->uLang();
    if (AC && !strcmp(LANGLOAD, lg)) return;
    dataFree();
    AC = natLang("ac-%s.txt");
    if (!AC) return;
    snprintf(LANGLOAD, sizeof LANGLOAD, "%s", lg);
    int cap = 0;
    for (char *ln = AC; ln && *ln;) {
        char *e = strchr(ln, '\n');
        if (e) {
            *e = 0;
            if (e > ln && e[-1] == '\r') e[-1] = 0;
        }
        char *f[6];
        int k = 0;
        static char nil[1];
        for (int i = 0; i < 6; i++) f[i] = nil;
        f[k++] = ln;
        for (char *q = ln; *q && k < 6; q++)
            if (*q == '\t') {
                *q = 0;
                f[k++] = q + 1;
            }
        if (k >= 6 && f[0][0] != '@' && f[1][0] && strcmp(f[2], "keyword")) {
            int dup = 0;
            for (int i = NCM - 1; i >= 0 && i >= NCM - 3; i--)
                if (!strcmp(CM[i].name, f[1]) && !strcmp(CM[i].lib, f[0]) && !strcmp(CM[i].sig, f[3])) {
                    dup = 1;
                    break;
                }
            if (!dup) {
                if (NCM == cap) {
                    cap = cap ? cap * 2 : 512;
                    Cmd *n = (Cmd *)realloc(CM, sizeof(Cmd) * cap);
                    if (!n) return;
                    CM = n;
                }
                char *d = f[5];
                size_t ll = strlen(f[0]); /* 앞의 「라이브러리 · 」 는 떼어 냄 */
                char *m = strstr(d, " \xC2\xB7 ");
                if (m && m - d <= 14 && ((size_t)(m - d) == ll ? !strncmp(d, f[0], ll) : !strncmp(d, "opx", 3)))
                    d = m + 4;
                CM[NCM++] = (Cmd){f[0], f[1], f[2], f[3], f[4], d};
            }
        }
        ln = e ? e + 1 : NULL;
    }
}

/* ── 글 만들기 ── */
static int typeAt(const char *p, int *nl) { /* 「type.name=예」 이면 type. 길이 · 이름 길이 */
    int i = 0;
    while (isalpha((unsigned char)p[i])) i++;
    if (!i || p[i] != '.') return 0;
    int j = i + 1;
    while (isId(p[j])) j++;
    if (j == i + 1 || p[j] != '=') return 0;
    *nl = j - i - 1;
    return i + 1;
}

static const char *skipVal(const char *p) { /* 예 값 하나를 건너뜀 (따옴표 · 괄호 짝) */
    if (*p == '"') {
        p++;
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) p++;
            p++;
        }
        return *p ? p + 1 : p;
    }
    if (*p == '[' || *p == '{') {
        int d = 0;
        for (; *p; p++) {
            if (*p == '"') {
                p = skipVal(p) - 1;
                continue;
            }
            if (*p == '[' || *p == '{') d++;
            else if (*p == ']' || *p == '}')
                if (!--d) return p + 1;
        }
        return p;
    }
    while (*p && *p != ',' && *p != ']' && *p != ')' && *p != ' ') p++;
    return p;
}

typedef struct {
    char *b;
    size_t n, cap;
} Sb;

static void sbn(Sb *s, const char *t, size_t k) {
    if (s->n + k + 1 > s->cap) k = s->cap > s->n + 1 ? s->cap - s->n - 1 : 0;
    memcpy(s->b + s->n, t, k);
    s->n += k;
    s->b[s->n] = 0;
}

static void sbs(Sb *s, const char *t) { sbn(s, t, strlen(t)); }

static int isFn(const Cmd *c) { return strcmp(c->kind, "var"); }

static void callText(const Cmd *c, const char *al, char *out, size_t cap, char *ret,
                     size_t rcap) { /* 별칭.이름(매개변수 이름, "글자 이름", …); · ret = 돌려주는 형식 */
    Sb s = {out, 0, cap};
    out[0] = 0;
    ret[0] = 0;
    if (al[0]) {
        sbs(&s, al);
        sbs(&s, ".");
    }
    if (!isFn(c)) {
        const char *q = c->snip[0] ? c->snip : c->name;
        for (; *q; q++) {
            if (*q == '$') {
                sbs(&s, "id");
                while (q[1] == '0') q++;
            } else sbn(&s, q, 1);
        }
        snprintf(ret, rcap, "%s", c->sig);
        return;
    }
    sbs(&s, c->name);
    const char *p = c->sig;
    if (*p != '(') {
        sbs(&s, "()");
    }
    while (*p) {
        int nl = 0, tl = typeAt(p, &nl);
        if (tl) {
            int col = !strncmp(p, "color.", 6), str = col || !strncmp(p, "string.", 7);
            if (str) sbs(&s, col ? "\"#" : "\"");
            sbn(&s, p + tl, (size_t)nl);
            if (str) sbs(&s, "\"");
            p = skipVal(p + tl + nl + 1);
            continue;
        }
        if (!strncmp(p, " \xE2\x86\x92 ", 5)) {
            snprintf(ret, rcap, "%s", p + 5);
            break;
        } /* → 형식 */
        sbn(&s, p, 1);
        p++;
    }
    size_t l = strlen(c->snip);
    if (l && c->snip[l - 1] == ';') sbs(&s, ";");
}

/* 예 (자동완성이 넣는 글 · $0 자리는 비움) */
static void exText(const Cmd *c, const char *al, char *out, size_t cap, int nl) {
    Sb s = {out, 0, cap};
    out[0] = 0;
    if (al[0]) {
        sbs(&s, al);
        sbs(&s, ".");
    }
    /* 매개변수마다 적힌 예 값으로 (… 이 있는 꼴은 자동완성 글로) */
    if (isFn(c) && c->sig[0] == '(' && !strstr(c->snip, "\\n") && !strstr(c->sig, "\xE2\x80\xA6")) {
        sbs(&s, c->name);
        for (const char *p = c->sig; *p;) {
            int nl2 = 0, tl = typeAt(p, &nl2);
            if (tl) {
                const char *v = p + tl + nl2 + 1, *e = skipVal(v);
                sbn(&s, v, (size_t)(e - v));
                p = e;
                continue;
            }
            if (!strncmp(p, " \xE2\x86\x92 ", 5)) break;
            sbn(&s, p, 1);
            p++;
        }
        size_t l = strlen(c->snip);
        if (l && c->snip[l - 1] == ';') sbs(&s, ";");
        return;
    }
    for (const char *q = c->snip[0] ? c->snip : c->name; *q; q++) {
        if (*q == '$' && q[1] == '0') {
            q++;
            if (q[1] == '0') {
                q++;
                sbs(&s, "0");
            } else if (q[1] == '"' && q > c->snip + 1 && q[-2] == '"') sbs(&s, "id");
        } else if (*q == '\\' && q[1] == 'n') {
            q++;
            sbs(&s, nl ? "\n" : " ");
        } else sbn(&s, q, 1);
    }
}

static void paramText(const Cmd *c, char *out, size_t cap) { /* posX float · id string */
    Sb s = {out, 0, cap};
    out[0] = 0;
    for (const char *p = c->sig; *p;) {
        int nl = 0, tl = typeAt(p, &nl);
        if (tl) {
            if (s.n) sbs(&s, " \xC2\xB7 ");
            sbn(&s, p + tl, (size_t)nl);
            sbs(&s, " (");
            sbn(&s, p, (size_t)tl - 1);
            sbs(&s, ")");
            p = skipVal(p + tl + nl + 1);
        } else p++;
    }
}

static char *DOCT;
static int DOCFOR = -1; /* 펼친 (또는 커서의) 명령의 설명서 글 */

/* docs/<언어>/<라이브러리>.jbl 에서 「.이름(」 으로 시작하는 줄과 그 아래 딸린 줄 (최대 3 곳 · 1.6 KB) */
static char *docText(int ci) {
    if (DOCFOR == ci && DOCT) return DOCT;
    free(DOCT);
    DOCT = (char *)calloc(1, 1700);
    DOCFOR = ci;
    if (!DOCT) return NULL;
    char rel[80];
    snprintf(rel, sizeof rel, "docs/%%s/%s.jbl", CM[ci].lib);
    char *d = natLang(rel);
    if (!d) return DOCT;
    Sb s = {DOCT, 0, 1700};
    int hits = 0, on = 0, base = 0;
    size_t nn = strlen(CM[ci].name);
    for (char *ln = d; ln && hits <= 3;) {
        char *e = strchr(ln, '\n');
        if (e) {
            *e = 0;
            if (e > ln && e[-1] == '\r') e[-1] = 0;
        }
        char *p = ln;
        if (p[0] == '/' && p[1] == '/') p += 2;
        else {
            on = 0;
            goto next;
        }
        {
            char *q = p;
            while (*q == ' ') q++;
            int ind = (int)(q - p);
            /* 줄 머리의 명령: [별칭.]이름( … · 값은 별칭.이름 뒤에 글자가 이어지지 않으면 */
            char *w = q, *dot = NULL;
            while (isId(*w) || *w == '.') {
                if (*w == '.') dot = w;
                w++;
            }
            char *nm = dot ? dot + 1 : q;
            int hit = (size_t)(w - nm) == nn && !strncmp(nm, CM[ci].name, nn) && (*w == '(' || !isFn(&CM[ci])) &&
                      (dot || *w == '(');
            if (hit) {
                if (++hits > 3) break;
                on = 1;
                base = ind;
                if (s.n) sbs(&s, "\n");
            } else if (on && (!*q || (ind <= base && *q != '\xC2') || !strncmp(q, "\xE2\x94\x80", 3))) on = 0;
            if (on) {
                if (!hit) {
                    sbs(&s, "\n");
                }
                int sp = 0;
                for (; *q; q++) {
                    if (*q == ' ') {
                        sp++;
                        continue;
                    }
                    if (sp) sbs(&s, sp > 1 ? "  " : " ");
                    sp = 0;
                    sbn(&s, q, 1);
                }
            }
        }
    next:
        ln = e ? e + 1 : NULL;
    }
    /* 자른 자리의 UTF-8 조각 */
    while (s.n && ((unsigned char)DOCT[s.n - 1] & 0xC0) == 0x80 && s.n >= 1690) DOCT[--s.n] = 0;
    if (s.n >= 1690 && (unsigned char)DOCT[s.n - 1] >= 0xC0) DOCT[--s.n] = 0;
    free(d);
    return DOCT;
}

/* ── 코드 읽기 ── */
static int ieqn(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
    return 1;
}

static int libOf(const char *al, size_t n) {
    for (int i = 0; i < NLB; i++)
        if (strlen(LB[i].alias) == n && !strncmp(LB[i].alias, al, n)) return i;
    return -1;
}

static int cmdOf(const char *lib, const char *nm, size_t n) {
    for (int i = 0; i < NCM; i++)
        if (!strcmp(CM[i].lib, lib) && strlen(CM[i].name) == n && !strncmp(CM[i].name, nm, n)) return i;
    return -1;
}

static void useScan(const char *t) { /* Use 라이브러리 call 별칭; (use 도 · call 이 없으면 이름 그대로) */
    NLB = 0;
    for (const char *ln = t; ln && *ln && NLB < MAXL;) {
        const char *e = strchr(ln, '\n'), *p = ln;
        while (*p == ' ' || *p == '\t') p++;
        if (ieqn(p, "use", 3) && (p[3] == ' ' || p[3] == '\t')) {
            p += 3;
            while (*p == ' ' || *p == '\t') p++;
            const char *a = p;
            while (isId(*p)) p++;
            size_t n = (size_t)(p - a);
            const char *real = NULL;
            for (int i = 0; i < NCM; i++)
                if (strlen(CM[i].lib) == n && ieqn(CM[i].lib, a, n)) {
                    real = CM[i].lib;
                    break;
                }
            while (*p == ' ' || *p == '\t') p++;
            if (real && *p != '"') { /* Use python "x.py" … 는 사용자 파일 */
                Lib *L = &LB[NLB];
                memset(L, 0, sizeof *L);
                snprintf(L->id, sizeof L->id, "%s", real);
                snprintf(L->alias, sizeof L->alias, "%s", real);
                if (!strncmp(p, "call", 4) && (p[4] == ' ' || p[4] == '\t')) {
                    p += 4;
                    while (*p == ' ' || *p == '\t') p++;
                    const char *b = p;
                    while (isId(*p)) p++;
                    if (p > b && (size_t)(p - b) < sizeof L->alias) {
                        memcpy(L->alias, b, (size_t)(p - b));
                        L->alias[p - b] = 0;
                    }
                }
                L->fold = 1;
                for (int i = 0; i < NOPENED; i++)
                    if (!strcmp(OPENED[i], L->id)) L->fold = 0;
                NLB++;
            }
        }
        ln = e ? e + 1 : NULL;
    }
}

/* 줄 (또는 글 전체) 에서 명령 하나씩: 다음 명령의 시작 · 라이브러리 · 명령 번호 (주석 · 글자 안은 건너뜀) */
static const char *nextCmd(const char *p, const char *end, int *lib, int *cmd, const char **start) {
    while (p < end) {
        if (*p == '/' && p + 1 < end && p[1] == '/') {
            while (p < end && *p != '\n') p++;
            continue;
        }
        if (*p == '"') {
            p++;
            while (p < end && *p != '"' && *p != '\n') {
                if (*p == '\\' && p + 1 < end) p++;
                p++;
            }
            p++;
            continue;
        }
        if (!isId(*p) || isdigit((unsigned char)*p)) {
            p++;
            continue;
        }
        const char *a = p;
        while (p < end && isId(*p)) p++;
        size_t an = (size_t)(p - a);
        int L = libOf(a, an);
        if (L >= 0 && p < end && *p == '.') {
            const char *b = ++p;
            while (p < end && isId(*p)) p++;
            int c = cmdOf(LB[L].id, b, (size_t)(p - b));
            if (c < 0)
                while (p < end && *p == '.') {
                    b = ++p;
                    while (p < end && isId(*p)) p++;
                    int k = cmdOf(LB[L].id, b, (size_t)(p - b));
                    if (k >= 0 && CM[k].snip[0] && strchr(CM[k].snip, '$') && !isFn(&CM[k])) {
                        c = k;
                        break;
                    }
                }
            if (c >= 0) {
                *lib = L;
                *cmd = c;
                *start = a;
                return p;
            }
            continue;
        }
        if (a == p || (p < end && *p == '(')) { /* 별칭 없이 쓴 jawbreaker 명령 (print( … )) */
            if (a > TXT && a[-1] == '.') continue;
            for (int i = 0; i < NLB; i++)
                if (!strcmp(LB[i].id, "jawbreaker")) {
                    int c = cmdOf("jawbreaker", a, an);
                    if (c >= 0) {
                        *lib = i;
                        *cmd = c;
                        *start = a;
                        return p;
                    }
                }
        } else if (p < end && *p == '.') {
            p++;
            while (p < end && (isId(*p) || *p == '.')) p++;
        }
    }
    return NULL;
}

static int hasI(const char *h, const char *n) {
    size_t k = strlen(n);
    if (!k) return 1;
    for (; *h; h++)
        if (ieqn(h, n, k)) return 1;
    return 0;
}

static int DIRTY = 1;

static void curFind(void) { /* 커서 줄의 명령: 커서 앞에서 시작한 마지막 것 · 없으면 그 줄의 첫 것 */
    int was = CUR;
    CUR = CURLIB = -1;
    if (TXT && CURPOS >= 0) {
        int n = (int)strlen(TXT), a = CURPOS > n ? n : CURPOS, b = a;
        while (a > 0 && TXT[a - 1] != '\n') a--;
        while (b < n && TXT[b] != '\n') b++;
        const char *p = TXT + a, *st;
        int L, c;
        while ((p = nextCmd(p, TXT + b, &L, &c, &st))) {
            if (CUR >= 0 && st - TXT > CURPOS) break;
            CUR = c;
            CURLIB = L;
        }
    }
    if (was != CUR) DIRTY = 1;
}

static int grpOf(const char *n) { /* setObjColor → 「set O」 · log → 「L」 */
    int st = !strncmp(n, "set", 3) && isupper((unsigned char)n[3]);
    int c = toupper((unsigned char)n[st ? 3 : 0]);
    return (c >= 'A' && c <= 'Z' ? c - 'A' : 31) + (st ? 32 : 0);
}

static void grpName(int g, char *o, size_t cap) {
    char l[3] = {(char)('A' + (g & 31)), 0, 0};
    if ((g & 31) == 31) l[0] = '#';
    snprintf(o, cap, "%s%s", g >= 32 ? "set " : "", l);
}

static void grpKey(int L, int g, char *o, size_t cap) { snprintf(o, cap, "%s/%d", LB[L].id, g); }

static int grpFold(int L, int g) {
    char k[48];
    grpKey(L, g, k, sizeof k);
    for (int i = 0; i < NGF; i++)
        if (!strcmp(GFOLD[i], k)) return 1;
    return 0;
}

static void grpSet(int L, int g, int on) {
    char k[48];
    grpKey(L, g, k, sizeof k);
    for (int i = 0; i < NGF; i++)
        if (!strcmp(GFOLD[i], k)) {
            if (!on) memmove(GFOLD[i], GFOLD[i + 1], sizeof GFOLD[0] * (size_t)(--NGF - i));
            return;
        }
    if (on && NGF < 255) snprintf(GFOLD[NGF++], sizeof GFOLD[0], "%s", k);
}

static int itCmp(const void *a, const void *b) { /* 라이브러리 → 묶음 (A ~ Z · 그 뒤 set A ~ Z) → 이름 */
    const Item *x = (const Item *)a, *y = (const Item *)b;
    if (x->lib != y->lib) return x->lib - y->lib;
    if (x->grp != y->grp) return x->grp - y->grp;
    const char *p = CM[x->cmd].name, *q = CM[y->cmd].name;
    for (; *p && *q; p++, q++) {
        int d = tolower((unsigned char)*p) - tolower((unsigned char)*q);
        if (d) return d;
    }
    return *p ? 1 : *q ? -1 : x->cmd - y->cmd;
}

static void itemsBuild(void) {
    NIT = 0;
    unsigned char *used = NCM ? (unsigned char *)calloc(1, (size_t)NCM) : NULL;
    if (!used) return;
    if (TXT) {
        const char *p = TXT, *end = TXT + strlen(TXT), *st;
        int L, c;
        while ((p = nextCmd(p, end, &L, &c, &st))) used[c] = 1;
    }
    for (int L = 0; L < NLB; L++) {
        LB[L].n = 0;
        for (int i = 0; i < NCM; i++) {
            if (strcmp(CM[i].lib, LB[L].id)) continue;
            if (USEDONLY && !used[i]) continue;
            if (Q[0] && !hasI(CM[i].name, Q) && !hasI(CM[i].doc, Q)) continue;
            LB[L].n++;
            if (LB[L].fold && !Q[0] && !USEDONLY) continue;
            if (NIT == CAPIT) {
                CAPIT = CAPIT ? CAPIT * 2 : 256;
                Item *n = (Item *)realloc(IT, sizeof(Item) * CAPIT);
                if (!n) {
                    free(used);
                    return;
                }
                IT = n;
            }
            IT[NIT++] = (Item){L, i, used[i], grpOf(CM[i].name)};
        }
    }
    free(used);
    if (NIT) qsort(IT, (size_t)NIT, sizeof(Item), itCmp);
    DIRTY = 1;
}
