/* Guide — 명령어 가이드 (JawBreaker Dev. 공식 플러그인 · OS 공통 칸 · 오른쪽 사이드바)
 *   지금 탭의 코드가 Use 한 공식 라이브러리의 명령을 「dis.setObjColor("id", "color");  — 설명」 꼴로 보여 줌 (별칭은 코드에 적은 것)
 *   사전식: 라이브러리 (처음엔 접힘) ▸ 글자 묶음 (A · B · set A …) ▸ 명령 이름 (가나다 순 · 한 줄) — 어느 것이든 누르면 펼치고 접음 · 「모두 펼치기 / 접기」
 *   명령을 펼치면 쓰는 꼴 · 설명 · 매개변수 형식 · 예 · 설명서의 글 · 「코드에 넣기」 = 커서 자리에 예를 넣음
 *   맨 위 칸 = 커서가 있는 줄의 명령 (자세히 · 머리를 누르면 접음)
 *   검색 = 사이드바를 누르고 그대로 침 (이름 · 설명) · 「쓴 것만」 = 지금 파일에 나오는 명령만
 *   자료 = editor/native/ac-<언어>.txt (자동완성 목록) 과 docs/<언어>/<라이브러리>.jbl (내장 설명서) — 따로 적어 둔 글이 없어 판이 바뀌면 같이 바뀜
 *   접혀 있으면 자료를 들고 있지 않음
 *   만들기: jdh plugin build sdk/plugins/guide --all → jdh plugin pack sdk/plugins/guide */
#include "jdh_plugin.h"
#include "jdh_port.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#include <malloc.h>   /* _heapmin */
#endif

static const JdhHost *H;
static int SIDE, SCL = 100;
static const char *T(const char *k) { return jdhTrU(H, "guide", k); }
static int S(int v) { return (v * SCL + 50) / 100; }
static JdhColor C(int k) { return H->color(k); }

/* ── 자료 ── */
typedef struct { char *lib, *name, *kind, *sig, *snip, *doc; } Cmd;   /* AC 안을 가리킴 */
static char *AC; static Cmd *CM; static int NCM;
typedef struct { char id[40], alias[64]; int n, fold; } Lib;
enum { MAXL = 32 };
static Lib LB[MAXL]; static int NLB;
typedef struct { int lib, cmd, used, grp; } Item;   /* 보일 명령 (라이브러리 · 묶음 · 이름 차례) · grp = 묶음 글자 (0 ~ 25 = A ~ Z · +32 = set 뒤의 글자 · 31 = 그 밖) */
static Item *IT; static int NIT, CAPIT;
static char *TXT; static unsigned long TSUM; static int CURPOS = -1;
static int CUR = -1;       /* 커서 줄의 명령 (CM 번호) */
static int CURLIB = -1;
static int OPENC = -1;     /* 펼친 명령 (CM 번호) */
static int USEDONLY, ISJB; static char Q[96]; static int QF;
static char OPENED[MAXL][40]; static int NOPENED;   /* 펼친 라이브러리 (처음엔 모두 접힘) */
static char GFOLD[256][48]; static int NGF;   /* 접은 글자 묶음 「라이브러리/묶음 번호」 */
static int HEREOFF;   /* 맨 위 「지금 줄」 칸을 접음 */
static char LANGLOAD[12];

static int isId(int c) { return c == '_' || isalnum((unsigned char)c) || (unsigned char)c >= 0x80; }
static char *slurp(const char *p, long *len) {
    char *b = NULL; FILE *f;
#ifdef _WIN32
    wchar_t *w = jpU2W(p); f = w ? _wfopen(w, L"rb") : NULL; free(w);
#else
    f = fopen(p, "rb");
#endif
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n >= 0 && n < (8 << 20) && (b = (char *)malloc((size_t)n + 1))) { n = (long)fread(b, 1, (size_t)n, f); b[n] = 0; if (len) *len = n; }
    fclose(f); return b;
}
static char *natFile(const char *rel) {   /* 설명서 폴더 = jdh 실행 파일의 옆 (설치본 bin/ · 저장소) · JBDEV_NATIVE 가 있으면 그것 */
    char p[4600]; const char *e = getenv("JBDEV_NATIVE"); if (e && *e) { snprintf(p, sizeof p, "%s/%s", e, rel); char *b = slurp(p, NULL); if (b) return b; }
    char d[4000]; snprintf(d, sizeof d, "%s", H->uJdhPath() ? H->uJdhPath() : ""); char *s = NULL; for (char *q = d; *q; q++) if (*q == '/' || *q == '\\') s = q; if (s) *s = 0; else return NULL;
    static const char *W[] = { "../editor/native", "editor/native", "../../editor/native" };
    for (int i = 0; i < 3; i++) { snprintf(p, sizeof p, "%s/%s/%s", d, W[i], rel); char *b = slurp(p, NULL); if (b) return b; }
    return NULL;
}
static char *natLang(const char *fmt) {   /* 지금 언어 → en → ko */
    const char *L[3] = { H->uLang(), "en", "ko" }; char r[200];
    for (int i = 0; i < 3; i++) { if (!L[i]) continue; snprintf(r, sizeof r, fmt, L[i]); char *b = natFile(r); if (b) return b; }
    return NULL;
}
static void dataFree(void) { free(AC); AC = NULL; free(CM); CM = NULL; NCM = 0; LANGLOAD[0] = 0; }
static void dataLoad(void) {
    const char *lg = H->uLang(); if (AC && !strcmp(LANGLOAD, lg)) return;
    dataFree(); AC = natLang("ac-%s.txt"); if (!AC) return; snprintf(LANGLOAD, sizeof LANGLOAD, "%s", lg);
    int cap = 0;
    for (char *ln = AC; ln && *ln;) {
        char *e = strchr(ln, '\n'); if (e) { *e = 0; if (e > ln && e[-1] == '\r') e[-1] = 0; }
        char *f[6]; int k = 0; static char nil[1]; for (int i = 0; i < 6; i++) f[i] = nil; f[k++] = ln;
        for (char *q = ln; *q && k < 6; q++) if (*q == '\t') { *q = 0; f[k++] = q + 1; }
        if (k >= 6 && f[0][0] != '@' && f[1][0] && strcmp(f[2], "keyword")) {
            int dup = 0; for (int i = NCM - 1; i >= 0 && i >= NCM - 3; i--) if (!strcmp(CM[i].name, f[1]) && !strcmp(CM[i].lib, f[0]) && !strcmp(CM[i].sig, f[3])) { dup = 1; break; }
            if (!dup) {
                if (NCM == cap) { cap = cap ? cap * 2 : 512; Cmd *n = (Cmd *)realloc(CM, sizeof(Cmd) * cap); if (!n) return; CM = n; }
                char *d = f[5]; size_t ll = strlen(f[0]);   /* 앞의 「라이브러리 · 」 는 떼어 냄 */
                char *m = strstr(d, " \xC2\xB7 "); if (m && m - d <= 14 && ((size_t)(m - d) == ll ? !strncmp(d, f[0], ll) : !strncmp(d, "opx", 3))) d = m + 4;
                CM[NCM++] = (Cmd){ f[0], f[1], f[2], f[3], f[4], d };
            }
        }
        ln = e ? e + 1 : NULL;
    }
}

/* ── 글 만들기 ── */
static int typeAt(const char *p, int *nl) {   /* 「type.name=예」 이면 type. 길이 · 이름 길이 */
    int i = 0; while (isalpha((unsigned char)p[i])) i++;
    if (!i || p[i] != '.') return 0; int j = i + 1; while (isId(p[j])) j++;
    if (j == i + 1 || p[j] != '=') return 0; *nl = j - i - 1; return i + 1;
}
static const char *skipVal(const char *p) {   /* 예 값 하나를 건너뜀 (따옴표 · 괄호 짝) */
    if (*p == '"') { p++; while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; } return *p ? p + 1 : p; }
    if (*p == '[' || *p == '{') { int d = 0; for (; *p; p++) { if (*p == '"') { p = skipVal(p) - 1; continue; } if (*p == '[' || *p == '{') d++; else if (*p == ']' || *p == '}') if (!--d) return p + 1; } return p; }
    while (*p && *p != ',' && *p != ']' && *p != ')' && *p != ' ') p++; return p;
}
typedef struct { char *b; size_t n, cap; } Sb;
static void sbn(Sb *s, const char *t, size_t k) { if (s->n + k + 1 > s->cap) k = s->cap > s->n + 1 ? s->cap - s->n - 1 : 0; memcpy(s->b + s->n, t, k); s->n += k; s->b[s->n] = 0; }
static void sbs(Sb *s, const char *t) { sbn(s, t, strlen(t)); }
static int isFn(const Cmd *c) { return strcmp(c->kind, "var"); }
static void callText(const Cmd *c, const char *al, char *out, size_t cap, char *ret, size_t rcap) {   /* 별칭.이름(매개변수 이름, "글자 이름", …); · ret = 돌려주는 형식 */
    Sb s = { out, 0, cap }; out[0] = 0; ret[0] = 0;
    if (al[0]) { sbs(&s, al); sbs(&s, "."); }
    if (!isFn(c)) { const char *q = c->snip[0] ? c->snip : c->name; for (; *q; q++) { if (*q == '$') { sbs(&s, "id"); while (q[1] == '0') q++; } else sbn(&s, q, 1); } snprintf(ret, rcap, "%s", c->sig); return; }
    sbs(&s, c->name);
    const char *p = c->sig; if (*p != '(') { sbs(&s, "()"); }
    while (*p) {
        int nl = 0, tl = typeAt(p, &nl);
        if (tl) { int col = !strncmp(p, "color.", 6), str = col || !strncmp(p, "string.", 7); if (str) sbs(&s, col ? "\"#" : "\""); sbn(&s, p + tl, (size_t)nl); if (str) sbs(&s, "\""); p = skipVal(p + tl + nl + 1); continue; }
        if (!strncmp(p, " \xE2\x86\x92 ", 5)) { snprintf(ret, rcap, "%s", p + 5); break; }   /* → 형식 */
        sbn(&s, p, 1); p++;
    }
    size_t l = strlen(c->snip); if (l && c->snip[l - 1] == ';') sbs(&s, ";");
}
static void exText(const Cmd *c, const char *al, char *out, size_t cap, int nl) {   /* 예 (자동완성이 넣는 글 · $0 자리는 비움) */
    Sb s = { out, 0, cap }; out[0] = 0; if (al[0]) { sbs(&s, al); sbs(&s, "."); }
    if (isFn(c) && c->sig[0] == '(' && !strstr(c->snip, "\\n") && !strstr(c->sig, "\xE2\x80\xA6")) {   /* 매개변수마다 적힌 예 값으로 (… 이 있는 꼴은 자동완성 글로) */
        sbs(&s, c->name);
        for (const char *p = c->sig; *p;) { int nl2 = 0, tl = typeAt(p, &nl2);
            if (tl) { const char *v = p + tl + nl2 + 1, *e = skipVal(v); sbn(&s, v, (size_t)(e - v)); p = e; continue; }
            if (!strncmp(p, " \xE2\x86\x92 ", 5)) break; sbn(&s, p, 1); p++; }
        size_t l = strlen(c->snip); if (l && c->snip[l - 1] == ';') sbs(&s, ";"); return; }
    for (const char *q = c->snip[0] ? c->snip : c->name; *q; q++) {
        if (*q == '$' && q[1] == '0') { q++; if (q[1] == '0') { q++; sbs(&s, "0"); } else if (q[1] == '"' && q > c->snip + 1 && q[-2] == '"') sbs(&s, "id"); }
        else if (*q == '\\' && q[1] == 'n') { q++; sbs(&s, nl ? "\n" : " "); }
        else sbn(&s, q, 1); }
}
static void paramText(const Cmd *c, char *out, size_t cap) {   /* posX float · id string */
    Sb s = { out, 0, cap }; out[0] = 0;
    for (const char *p = c->sig; *p;) { int nl = 0, tl = typeAt(p, &nl);
        if (tl) { if (s.n) sbs(&s, " \xC2\xB7 "); sbn(&s, p + tl, (size_t)nl); sbs(&s, " ("); sbn(&s, p, (size_t)tl - 1); sbs(&s, ")"); p = skipVal(p + tl + nl + 1); } else p++; }
}
static char *DOCT; static int DOCFOR = -1;   /* 펼친 (또는 커서의) 명령의 설명서 글 */
static char *docText(int ci) {   /* docs/<언어>/<라이브러리>.jbl 에서 「.이름(」 으로 시작하는 줄과 그 아래 딸린 줄 (최대 3 곳 · 1.6 KB) */
    if (DOCFOR == ci && DOCT) return DOCT;
    free(DOCT); DOCT = (char *)calloc(1, 1700); DOCFOR = ci; if (!DOCT) return NULL;
    char rel[80]; snprintf(rel, sizeof rel, "docs/%%s/%s.jbl", CM[ci].lib); char *d = natLang(rel); if (!d) return DOCT;
    Sb s = { DOCT, 0, 1700 }; int hits = 0, on = 0, base = 0; size_t nn = strlen(CM[ci].name);
    for (char *ln = d; ln && hits <= 3;) {
        char *e = strchr(ln, '\n'); if (e) { *e = 0; if (e > ln && e[-1] == '\r') e[-1] = 0; }
        char *p = ln; if (p[0] == '/' && p[1] == '/') p += 2; else { on = 0; goto next; }
        { char *q = p; while (*q == ' ') q++; int ind = (int)(q - p);
          /* 줄 머리의 명령: [별칭.]이름( … · 값은 별칭.이름 뒤에 글자가 이어지지 않으면 */
          char *w = q, *dot = NULL; while (isId(*w) || *w == '.') { if (*w == '.') dot = w; w++; }
          char *nm = dot ? dot + 1 : q; int hit = (size_t)(w - nm) == nn && !strncmp(nm, CM[ci].name, nn) && (*w == '(' || !isFn(&CM[ci])) && (dot || *w == '(');
          if (hit) { if (++hits > 3) break; on = 1; base = ind; if (s.n) sbs(&s, "\n"); }
          else if (on && (!*q || (ind <= base && *q != '\xC2') || !strncmp(q, "\xE2\x94\x80", 3))) on = 0;
          if (on) { if (!hit) { sbs(&s, "\n"); }
              int sp = 0; for (; *q; q++) { if (*q == ' ') { sp++; continue; } if (sp) sbs(&s, sp > 1 ? "  " : " "); sp = 0; sbn(&s, q, 1); } } }
    next: ln = e ? e + 1 : NULL;
    }
    while (s.n && ((unsigned char)DOCT[s.n - 1] & 0xC0) == 0x80 && s.n >= 1690) DOCT[--s.n] = 0;   /* 자른 자리의 UTF-8 조각 */
    if (s.n >= 1690 && (unsigned char)DOCT[s.n - 1] >= 0xC0) DOCT[--s.n] = 0;
    free(d); return DOCT;
}

/* ── 코드 읽기 ── */
static int ieqn(const char *a, const char *b, size_t n) { for (size_t i = 0; i < n; i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0; return 1; }
static int libOf(const char *al, size_t n) { for (int i = 0; i < NLB; i++) if (strlen(LB[i].alias) == n && !strncmp(LB[i].alias, al, n)) return i; return -1; }
static int cmdOf(const char *lib, const char *nm, size_t n) { for (int i = 0; i < NCM; i++) if (!strcmp(CM[i].lib, lib) && strlen(CM[i].name) == n && !strncmp(CM[i].name, nm, n)) return i; return -1; }
static void useScan(const char *t) {   /* Use 라이브러리 call 별칭; (use 도 · call 이 없으면 이름 그대로) */
    NLB = 0;
    for (const char *ln = t; ln && *ln && NLB < MAXL;) {
        const char *e = strchr(ln, '\n'), *p = ln; while (*p == ' ' || *p == '\t') p++;
        if (ieqn(p, "use", 3) && (p[3] == ' ' || p[3] == '\t')) {
            p += 3; while (*p == ' ' || *p == '\t') p++; const char *a = p; while (isId(*p)) p++; size_t n = (size_t)(p - a); const char *real = NULL;
            for (int i = 0; i < NCM; i++) if (strlen(CM[i].lib) == n && ieqn(CM[i].lib, a, n)) { real = CM[i].lib; break; }
            while (*p == ' ' || *p == '\t') p++;
            if (real && *p != '"') {   /* Use python "x.py" … 는 사용자 파일 */
                Lib *L = &LB[NLB]; memset(L, 0, sizeof *L); snprintf(L->id, sizeof L->id, "%s", real); snprintf(L->alias, sizeof L->alias, "%s", real);
                if (!strncmp(p, "call", 4) && (p[4] == ' ' || p[4] == '\t')) { p += 4; while (*p == ' ' || *p == '\t') p++; const char *b = p; while (isId(*p)) p++; if (p > b && (size_t)(p - b) < sizeof L->alias) { memcpy(L->alias, b, (size_t)(p - b)); L->alias[p - b] = 0; } }
                L->fold = 1; for (int i = 0; i < NOPENED; i++) if (!strcmp(OPENED[i], L->id)) L->fold = 0;
                NLB++; } }
        ln = e ? e + 1 : NULL;
    }
}
/* 줄 (또는 글 전체) 에서 명령 하나씩: 다음 명령의 시작 · 라이브러리 · 명령 번호 (주석 · 글자 안은 건너뜀) */
static const char *nextCmd(const char *p, const char *end, int *lib, int *cmd, const char **start) {
    while (p < end) {
        if (*p == '/' && p + 1 < end && p[1] == '/') { while (p < end && *p != '\n') p++; continue; }
        if (*p == '"') { p++; while (p < end && *p != '"' && *p != '\n') { if (*p == '\\' && p + 1 < end) p++; p++; } p++; continue; }
        if (!isId(*p) || isdigit((unsigned char)*p)) { p++; continue; }
        const char *a = p; while (p < end && isId(*p)) p++; size_t an = (size_t)(p - a); int L = libOf(a, an);
        if (L >= 0 && p < end && *p == '.') { const char *b = ++p; while (p < end && isId(*p)) p++;
            int c = cmdOf(LB[L].id, b, (size_t)(p - b)); 
            if (c < 0) while (p < end && *p == '.') { b = ++p; while (p < end && isId(*p)) p++; int k = cmdOf(LB[L].id, b, (size_t)(p - b)); if (k >= 0 && CM[k].snip[0] && strchr(CM[k].snip, '$') && !isFn(&CM[k])) { c = k; break; } }
            if (c >= 0) { *lib = L; *cmd = c; *start = a; return p; } continue; }
        if (a == p || (p < end && *p == '(')) {   /* 별칭 없이 쓴 jawbreaker 명령 (print( … )) */
            if (a > TXT && a[-1] == '.') continue;
            for (int i = 0; i < NLB; i++) if (!strcmp(LB[i].id, "jawbreaker")) { int c = cmdOf("jawbreaker", a, an); if (c >= 0) { *lib = i; *cmd = c; *start = a; return p; } } }
        else if (p < end && *p == '.') { p++; while (p < end && (isId(*p) || *p == '.')) p++; }
    }
    return NULL;
}
static int hasI(const char *h, const char *n) { size_t k = strlen(n); if (!k) return 1; for (; *h; h++) if (ieqn(h, n, k)) return 1; return 0; }
static int DIRTY = 1;
static void curFind(void) {   /* 커서 줄의 명령: 커서 앞에서 시작한 마지막 것 · 없으면 그 줄의 첫 것 */
    int was = CUR; CUR = CURLIB = -1; if (TXT && CURPOS >= 0) {
        int n = (int)strlen(TXT), a = CURPOS > n ? n : CURPOS, b = a; while (a > 0 && TXT[a - 1] != '\n') a--; while (b < n && TXT[b] != '\n') b++;
        const char *p = TXT + a, *st; int L, c;
        while ((p = nextCmd(p, TXT + b, &L, &c, &st))) { if (CUR >= 0 && st - TXT > CURPOS) break; CUR = c; CURLIB = L; } }
    if (was != CUR) DIRTY = 1;
}
static int grpOf(const char *n) {   /* setObjColor → 「set O」 · log → 「L」 */
    int st = !strncmp(n, "set", 3) && isupper((unsigned char)n[3]); int c = toupper((unsigned char)n[st ? 3 : 0]); return (c >= 'A' && c <= 'Z' ? c - 'A' : 31) + (st ? 32 : 0);
}
static void grpName(int g, char *o, size_t cap) { char l[3] = { (char)('A' + (g & 31)), 0, 0 }; if ((g & 31) == 31) l[0] = '#'; snprintf(o, cap, "%s%s", g >= 32 ? "set " : "", l); }
static void grpKey(int L, int g, char *o, size_t cap) { snprintf(o, cap, "%s/%d", LB[L].id, g); }
static int grpFold(int L, int g) { char k[48]; grpKey(L, g, k, sizeof k); for (int i = 0; i < NGF; i++) if (!strcmp(GFOLD[i], k)) return 1; return 0; }
static void grpSet(int L, int g, int on) { char k[48]; grpKey(L, g, k, sizeof k); for (int i = 0; i < NGF; i++) if (!strcmp(GFOLD[i], k)) { if (!on) memmove(GFOLD[i], GFOLD[i + 1], sizeof GFOLD[0] * (size_t)(--NGF - i)); return; } if (on && NGF < 255) snprintf(GFOLD[NGF++], sizeof GFOLD[0], "%s", k); }
static int itCmp(const void *a, const void *b) {   /* 라이브러리 → 묶음 (A ~ Z · 그 뒤 set A ~ Z) → 이름 */
    const Item *x = (const Item *)a, *y = (const Item *)b; if (x->lib != y->lib) return x->lib - y->lib; if (x->grp != y->grp) return x->grp - y->grp;
    const char *p = CM[x->cmd].name, *q = CM[y->cmd].name; for (; *p && *q; p++, q++) { int d = tolower((unsigned char)*p) - tolower((unsigned char)*q); if (d) return d; } return *p ? 1 : *q ? -1 : x->cmd - y->cmd;
}
static void itemsBuild(void) {
    NIT = 0; unsigned char *used = NCM ? (unsigned char *)calloc(1, (size_t)NCM) : NULL; if (!used) return;
    if (TXT) { const char *p = TXT, *end = TXT + strlen(TXT), *st; int L, c; while ((p = nextCmd(p, end, &L, &c, &st))) used[c] = 1; }
    for (int L = 0; L < NLB; L++) { LB[L].n = 0;
        for (int i = 0; i < NCM; i++) { if (strcmp(CM[i].lib, LB[L].id)) continue; if (USEDONLY && !used[i]) continue;
            if (Q[0] && !hasI(CM[i].name, Q) && !hasI(CM[i].doc, Q)) continue;
            LB[L].n++; if (LB[L].fold && !Q[0] && !USEDONLY) continue;
            if (NIT == CAPIT) { CAPIT = CAPIT ? CAPIT * 2 : 256; Item *n = (Item *)realloc(IT, sizeof(Item) * CAPIT); if (!n) { free(used); return; } IT = n; }
            IT[NIT++] = (Item){ L, i, used[i], grpOf(CM[i].name) }; } }
    free(used); if (NIT) qsort(IT, (size_t)NIT, sizeof(Item), itCmp); DIRTY = 1;
}
static void reload(void) {   /* 글 · 자료를 다시 읽음 */
    dataLoad(); free(TXT); TXT = NULL; const char *f = H->uFile(); size_t fl = f ? strlen(f) : 0;
    ISJB = fl > 3 && (ieqn(f + fl - 3, ".jb", 3) || (fl > 4 && ieqn(f + fl - 4, ".jbl", 4)));
    char *u = ISJB ? H->uText() : NULL; if (u) { size_t n = strlen(u); TXT = (char *)malloc(n + 1); if (TXT) memcpy(TXT, u, n + 1); H->free(u); }
    TSUM = 5381; for (const char *p = TXT; p && *p; p++) TSUM = TSUM * 33 ^ (unsigned char)*p;
    useScan(TXT ? TXT : ""); itemsBuild(); int a = 0, b = 0; H->uSelection(&a, &b); CURPOS = b; CUR = -2; curFind(); DIRTY = 1;
}

/* ── 배치 · 그리기 ── */
typedef struct { int kind, a, y, h, g; } Row;   /* 0 = 라이브러리 머리 (LB) · 1 = 명령 (IT) · 2 = 글자 묶음 머리 (a = LB · g = 묶음) */
static Row *RW; static int NRW, CAPRW; static int TOP, CONTH, HOV = -1, LASTW, LISTY, VIEWH;
static int DRAG = -1, DRAGY;
typedef struct { int x, y, w, h, act, arg; } Hit; static Hit HT[64]; static int NHT;
enum { A_SEARCH = 1, A_CLEAR, A_USED, A_INSERT, A_ALL, A_HERE };
static void hit(int x, int y, int w, int h, int act, int arg) { if (NHT < 64) HT[NHT++] = (Hit){ x, y, w, h, act, arg }; }
static int ulen(const char *p) { unsigned char c = (unsigned char)*p; int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; for (int i = 1; i < n; i++) if (!p[i]) return i; return n; }
/* 너비에 맞춰 줄을 바꿔 그림 (draw 0 = 높이만) · 빈칸 · 쉼표 뒤에서 바꿈 · 낱말 하나가 넘치면 글자에서 */
static int wrap(JdhCanvas *cv, int x, int y, int w, const char *s, JdhColor col, int font, int lh, int draw, int ind) {
    int y0 = y, first = 1; if (w < S(40)) w = S(40);
    while (*s) {
        const char *nl = strchr(s, '\n'); size_t left = nl ? (size_t)(nl - s) : strlen(s); if (!left) { s++; y += lh / 3; first = 1; continue; }
        int off = first ? 0 : ind; char b[1024]; size_t n = 0, brk = 0;
        while (n < left && n < 900) { size_t st = n; do n += (size_t)ulen(s + n); while (n < left && n < 900 && s[n] != ' ' && s[n - 1] != ',' && (unsigned char)s[n] < 0x80 && (unsigned char)s[n - 1] < 0x80);
            if (n > left) n = left; memcpy(b, s, n); b[n] = 0;
            if (H->cvTextW(cv, b, font) > w - off) { if (brk) { n = brk; break; } n = st ? st : 0; if (!n) { do n += (size_t)ulen(s + n); while (n < left && (memcpy(b, s, n), b[n] = 0, H->cvTextW(cv, b, font) <= w - off)); size_t k = n; while (k && ((unsigned char)s[k - 1] & 0xC0) == 0x80) k--; if (n > (size_t)ulen(s)) n = k ? k - 1 : n; } break; }
            brk = n; }
        if (n > left) n = left; memcpy(b, s, n); b[n] = 0; if (draw) H->cvText(cv, x + off, y, b, col, font); y += lh;
        s += n; if (*s == ' ' && n < left) s++; if (*s == '\n') { s++; first = 1; } else first = 0;
    }
    return y - y0;
}
static int LHU, LHC, LHS, FSM;
static int detail(JdhCanvas *cv, int x, int y, int w, int ci, const char *al, int draw) {   /* 매개변수 · 예 · 설명서 글 · 넣기 */
    int y0 = y; char b[1400]; JdhColor dm = C(JDH_C_DIM), tx = C(JDH_C_TEXT);
    paramText(&CM[ci], b, sizeof b); if (b[0]) { if (draw) H->cvText(cv, x, y, T("PARAM"), dm, FSM); y += LHS; y += wrap(cv, x + S(8), y, w - S(8), b, tx, FSM, LHS, draw, 0) + S(4); }
    exText(&CM[ci], al, b, sizeof b, 0); if (draw) H->cvText(cv, x, y, T("EXAMPLE"), dm, FSM); y += LHS; y += wrap(cv, x + S(8), y, w - S(8), b, tx, JDH_F_CODE, LHC, draw, S(12)) + S(4);
    { int bw = H->cvTextW(cv, T("INSERT"), JDH_F_UI) + S(20), bh = LHU + S(6); if (draw) { H->cvRound(cv, x, y, bw, bh, S(5), C(JDH_C_BG), C(JDH_C_LINE)); H->cvText(cv, x + S(10), y + S(3), T("INSERT"), tx, JDH_F_UI); hit(x, y, bw, bh, A_INSERT, ci); } y += bh + S(4); }
    char *d = docText(ci); if (d && *d) { if (draw) H->cvText(cv, x, y, T("MANUAL"), dm, FSM); y += LHS; y += wrap(cv, x + S(8), y, w - S(8), d, tx, FSM, LHS, draw, S(8)) + S(4); }
    return y - y0;
}
static int cmdRow(JdhCanvas *cv, int x, int y, int w, int ci, const char *al, int open, int used, int draw) {   /* 부르는 꼴 (코드 글꼴) + 아래에 설명 */
    char b[700], r[80], d[900]; int y0 = y; y += S(5);
    callText(&CM[ci], al, b, sizeof b, r, sizeof r);
    if (r[0]) { size_t n = strlen(b); snprintf(b + n, sizeof b - n, "  \xE2\x86\x92 %s", r); }
    y += wrap(cv, x, y, w, b, C(used ? JDH_C_ACCENT : JDH_C_TEXT), JDH_F_CODE, LHC, draw, S(16));
    snprintf(d, sizeof d, "\xE2\x80\x94 %s", CM[ci].doc[0] ? CM[ci].doc : CM[ci].name);
    y += wrap(cv, x, y, w, d, C(JDH_C_DIM), JDH_F_UI, LHU, draw, S(14));
    if (open) { y += S(4); y += detail(cv, x + S(6), y, w - S(6), ci, al, draw); }
    return y + S(5) - y0;
}
static int entRow(JdhCanvas *cv, int x, int y, int w, const Item *t, int draw) {   /* 사전의 한 항목: 접힘 = 「▸ 이름  설명 (넘치면 자름)」 · 펼침 = 「▾ 이름」 아래에 자세히 */
    int op = OPENC == t->cmd, h = (LHC > LHU ? LHC : LHU) + S(6);
    if (draw) { H->cvText(cv, x, y + S(3), op ? "\xE2\x96\xBE" : "\xE2\x96\xB8", C(JDH_C_DIM), FSM); int ex = H->cvText(cv, x + S(14), y + S(3), CM[t->cmd].name, C(JDH_C_TEXT), op ? JDH_F_BOLD : JDH_F_CODE);
        if (!op) { int cy = y + S(3), cx = ex + S(10); if (cx < x + w) { int y0 = cy < LISTY ? LISTY : cy, y1 = cy + LHU + S(2); if (y1 > LISTY + VIEWH) y1 = LISTY + VIEWH; if (y1 > y0) { H->cvClip(cv, cx, y0, x + w - cx, y1 - y0); H->cvText(cv, cx, cy, CM[t->cmd].doc, C(JDH_C_DIM), FSM); H->cvClip(cv, 0, LISTY, LASTW, VIEWH); } } } }
    if (op) h += cmdRow(cv, x + S(14), y + h - S(3), w - S(14), t->cmd, LB[t->lib].alias, 1, 0, draw);
    return h;
}
static void layout(JdhCanvas *cv, int w) {
    int y = 0; NRW = 0; int need = NIT * 2 + NLB + 1; if (need > CAPRW) { Row *n = (Row *)realloc(RW, sizeof(Row) * (size_t)need); if (!n) return; RW = n; CAPRW = need; }
    int k = 0, hh = LHU + S(10), gh = LHS + S(6), all = Q[0] || USEDONLY;
    for (int L = 0; L < NLB; L++) {
        if (all && !LB[L].n) { while (k < NIT && IT[k].lib == L) k++; continue; }
        RW[NRW++] = (Row){ 0, L, y, hh, 0 }; y += hh;
        for (int g = -1, gf = 0; k < NIT && IT[k].lib == L; k++) {
            if (IT[k].grp != g) { g = IT[k].grp; gf = !all && grpFold(L, g); RW[NRW++] = (Row){ 2, L, y, gh, g }; y += gh; }
            if (gf) continue; int h = entRow(cv, S(18), 0, w - S(18) - S(14), &IT[k], 0); RW[NRW++] = (Row){ 1, k, y, h, 0 }; y += h; } }
    CONTH = y; DIRTY = 0;
}
static void clampTop(void) { int m = CONTH - VIEWH; if (TOP > m) TOP = m; if (TOP < 0) TOP = 0; }
static void onDraw(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud; NHT = 0; JdhColor bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), ln = C(JDH_C_LINE), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM), ac = C(JDH_C_ACCENT);
    FSM = H->cvFont(JDH_F_UI, S(12)); LHU = H->cvLineH(cv, JDH_F_UI) + S(2); LHC = H->cvLineH(cv, JDH_F_CODE) + S(1); LHS = H->cvLineH(cv, FSM) + S(2);
    H->cvFill(cv, 0, 0, w, h, bg); int m = S(10), y = S(8);
    /* 머리: 검색 · 쓴 것만 */
    { const char *ul = T("USED"); int uw = H->cvTextW(cv, ul, JDH_F_UI) + S(18), fh = LHU + S(8), fw = w - 2 * m - uw - S(6);
      H->cvRound(cv, m, y, fw, fh, S(5), pn, QF ? ac : ln); H->cvClip(cv, m + S(4), y, fw - S(26), fh);
      int ex = H->cvText(cv, m + S(8), y + S(4), Q[0] ? Q : T("SEARCH"), Q[0] ? tx : dm, JDH_F_UI); if (QF) { int cx = Q[0] ? ex + 1 : m + S(7); H->cvFill(cv, cx, y + S(5), S(1) > 0 ? S(1) : 1, fh - S(10), tx); }
      H->cvClip(cv, 0, 0, -1, -1); hit(m, y, fw, fh, A_SEARCH, 0);
      if (Q[0]) { H->cvText(cv, m + fw - S(18), y + S(4), "\xC3\x97", dm, JDH_F_UI); NHT--; hit(m + fw - S(24), y, S(24), fh, A_CLEAR, 0); hit(m, y, fw - S(24), fh, A_SEARCH, 0); }
      H->cvRound(cv, w - m - uw, y, uw, fh, S(5), USEDONLY ? ac : pn, USEDONLY ? ac : ln); H->cvText(cv, w - m - uw + S(9), y + S(4), ul, USEDONLY ? bg : tx, JDH_F_UI); hit(w - m - uw, y, uw, fh, A_USED, 0);
      y += fh + S(6);
      if (ISJB && AC && NLB && !Q[0] && !USEDONLY) { int any = 0; for (int i = 0; i < NLB; i++) any |= !LB[i].fold; const char *al = T(any ? "FOLD_ALL" : "OPEN_ALL"); int aw = H->cvTextW(cv, al, FSM); H->cvText(cv, w - m - aw, y, al, dm, FSM); hit(w - m - aw - S(6), y - S(2), aw + S(12), LHS + S(4), A_ALL, any); y += LHS + S(4); } else y += S(2); }
    if (!ISJB || !AC || !NLB) { wrap(cv, m, y, w - 2 * m, T(!AC ? "NO_DATA" : !ISJB ? "NO_JB" : "NO_USE"), dm, JDH_F_UI, LHU, 1, 0); return; }
    /* 커서 줄의 명령 */
    if (CUR >= 0 && HEREOFF) { H->cvRound(cv, m, y, w - 2 * m, LHU + S(8), S(6), pn, ln); char b[200]; snprintf(b, sizeof b, "\xE2\x96\xB8 %s  %s.%s", T("HERE"), LB[CURLIB].alias, CM[CUR].name); H->cvText(cv, m + S(8), y + S(4), b, dm, JDH_F_UI); hit(m, y, w - 2 * m, LHU + S(8), A_HERE, 0); y += LHU + S(14); }
    else if (CUR >= 0) { int iw = w - 2 * m - S(16), ch = cmdRow(cv, 0, 0, iw, CUR, LB[CURLIB].alias, 1, 1, 0) + LHS + S(8), mx = h * 45 / 100; if (ch > mx) ch = mx;
        H->cvRound(cv, m, y, w - 2 * m, ch, S(7), pn, ac); { char b[80]; snprintf(b, sizeof b, "\xE2\x96\xBE %s", T("HERE")); H->cvText(cv, m + S(8), y + S(5), b, dm, FSM); } hit(m, y, w - 2 * m, LHS + S(5), A_HERE, 1);
        H->cvClip(cv, m, y, w - 2 * m, ch - S(3)); int n0 = NHT; cmdRow(cv, m + S(8), y + LHS + S(2), iw, CUR, LB[CURLIB].alias, 1, 1, 1); H->cvClip(cv, 0, 0, -1, -1);
        for (int i = n0; i < NHT; i++) if (HT[i].y + HT[i].h > y + ch) HT[i].w = 0;
        y += ch + S(8); }
    LISTY = y; VIEWH = h - y; if (DIRTY || w != LASTW) { LASTW = w; layout(cv, w); } clampTop();
    if (!NRW) { wrap(cv, m, y, w - 2 * m, T("NONE"), dm, JDH_F_UI, LHU, 1, 0); return; }
    H->cvClip(cv, 0, LISTY, w, VIEWH); int n0 = NHT;
    for (int i = 0; i < NRW; i++) { Row *r = &RW[i]; int ry = LISTY + r->y - TOP; if (ry + r->h < LISTY) continue; if (ry > h) break;
        if (r->kind == 0) { Lib *L = &LB[r->a]; char b[160]; H->cvFill(cv, 0, ry, w, r->h - S(2), pn);
            int fo = L->fold && !Q[0] && !USEDONLY; snprintf(b, sizeof b, "%s %s", fo ? "\xE2\x96\xB8" : "\xE2\x96\xBE", L->id); int ex = H->cvText(cv, m, ry + S(4), b, tx, JDH_F_BOLD);
            snprintf(b, sizeof b, "%s  \xC2\xB7  %d", L->alias, L->n); H->cvText(cv, ex + S(10), ry + S(4), b, dm, JDH_F_UI); continue; }
        if (r->kind == 2) { char g[12], b[24]; grpName(r->g, g, sizeof g); snprintf(b, sizeof b, "%s %s", !Q[0] && !USEDONLY && grpFold(r->a, r->g) ? "\xE2\x96\xB8" : "\xE2\x96\xBE", g); int ex = H->cvText(cv, S(10), ry + S(3), b, C(JDH_C_KEYWORD), FSM); H->cvFill(cv, ex + S(8), ry + r->h / 2, w - ex - S(22), 1, ln); continue; }
        Item *t = &IT[r->a]; if (HOV == i) H->cvFill(cv, 0, ry, w, r->h, C(JDH_C_PANEL));
        if (t->used) H->cvEllipse(cv, S(7), ry + S(3) + LHC / 2 - S(3), S(6), S(6), C(JDH_C_TYPE), JDH_NOCOLOR);   /* 이 파일에 쓴 명령 */
        if (t->cmd == CUR) H->cvFill(cv, 0, ry + S(2), S(3), r->h - S(4), ac);
        entRow(cv, S(18), ry, w - S(18) - S(14), t, 1); }
    H->cvClip(cv, 0, 0, -1, -1); for (int i = n0; i < NHT; i++) if (HT[i].y < LISTY) HT[i].w = 0;
    if (CONTH > VIEWH) { int th = VIEWH * VIEWH / CONTH; if (th < S(24)) th = S(24); H->cvRound(cv, w - S(8), LISTY + (int)((long long)(VIEWH - th) * TOP / (CONTH - VIEWH)), S(6), th, S(3), C(JDH_C_DIM), JDH_NOCOLOR); }
}
static int rowAt(int y) { if (y < LISTY) return -1; int p = y - LISTY + TOP; for (int i = 0; i < NRW; i++) if (p >= RW[i].y && p < RW[i].y + RW[i].h) return i; return -1; }
static void libOpen(const char *id, int on) { for (int i = 0; i < NOPENED; i++) if (!strcmp(OPENED[i], id)) { if (!on) { NOPENED--; memmove(OPENED[i], OPENED[i + 1], sizeof OPENED[0] * (size_t)(NOPENED - i)); } return; } if (on && NOPENED < MAXL) snprintf(OPENED[NOPENED++], sizeof OPENED[0], "%s", id); }
static void insertCmd(int ci) {   /* 커서 자리에 예를 넣음 (고른 글이 있으면 바꿈) */
    const char *al = NULL; for (int i = 0; i < NLB; i++) if (!strcmp(LB[i].id, CM[ci].lib)) { al = LB[i].alias; break; } if (!al) return;
    char b[900]; exText(&CM[ci], al, b, sizeof b, 1); H->uReplace(b); reload();
}
static void qChanged(void) { TOP = 0; itemsBuild(); }
static int onInput(const JdhInput *in, void *ud) {
    (void)ud; int x = in->x, y = in->y;
    switch (in->kind) {
    case JDH_IN_SIZE: DIRTY = 1; return 1;
    case JDH_IN_WHEEL: TOP -= in->wheel * S(60); clampTop(); return 1;
    case JDH_IN_LEAVE: if (HOV != -1) { HOV = -1; return 1; } return 0;
    case JDH_IN_UP: if (DRAG >= 0) { DRAG = -1; return 1; } return 0;
    case JDH_IN_MOVE:
        if (DRAG >= 0) { int th = VIEWH * VIEWH / (CONTH ? CONTH : 1); if (th < S(24)) th = S(24); if (VIEWH > th) TOP = DRAG + (int)((long long)(y - DRAGY) * (CONTH - VIEWH) / (VIEWH - th)); clampTop(); return 1; }
        { int k = rowAt(y); if (k >= 0 && RW[k].kind != 1) k = -1; if (k != HOV) { HOV = k; return 1; } return 0; }
    case JDH_IN_DOWN:
        if (in->button != 1) return 0; { int was = QF; QF = 0;
        for (int i = NHT - 1; i >= 0; i--) { Hit *t = &HT[i]; if (!t->w || x < t->x || y < t->y || x >= t->x + t->w || y >= t->y + t->h) continue;
            if (t->act == A_SEARCH) QF = 1; else if (t->act == A_CLEAR) { Q[0] = 0; QF = 1; qChanged(); } else if (t->act == A_USED) { USEDONLY = !USEDONLY; qChanged(); } else if (t->act == A_INSERT) insertCmd(t->arg);
            else if (t->act == A_HERE) HEREOFF = t->arg; else if (t->act == A_ALL) { for (int q = 0; q < NLB; q++) { LB[q].fold = t->arg; libOpen(LB[q].id, !t->arg); } NGF = 0; TOP = 0; itemsBuild(); }
            return 1; }
        if (y >= LISTY && x >= in->w - S(12) && CONTH > VIEWH) { DRAG = TOP; DRAGY = y; return 1; }
        int k = rowAt(y); if (k < 0) return was;
        if (RW[k].kind == 0) { Lib *L = &LB[RW[k].a]; L->fold = !L->fold; libOpen(L->id, !L->fold); itemsBuild(); } else if (RW[k].kind == 2) { grpSet(RW[k].a, RW[k].g, !grpFold(RW[k].a, RW[k].g)); DIRTY = 1; } else { int c = IT[RW[k].a].cmd; OPENC = OPENC == c ? -1 : c; DIRTY = 1; }
        return 1; }
    case JDH_IN_CHAR:
        if (!in->text || (in->mods & (JDH_MOD_CTRL | JDH_MOD_ALT))) return 0; if (strlen(Q) + strlen(in->text) < sizeof Q) { strcat(Q, in->text); QF = 1; qChanged(); } return 1;
    case JDH_IN_KEY:
        if (in->key == JDH_K_BACK) { size_t n = strlen(Q); if (!n) return 0; while (n && ((unsigned char)Q[n - 1] & 0xC0) == 0x80) n--; if (n) n--; Q[n] = 0; qChanged(); return 1; }
        if (in->key == JDH_K_ESC) { if (!Q[0] && !QF) return 0; Q[0] = 0; QF = 0; qChanged(); return 1; }
        if (in->key == JDH_K_HOME) TOP = 0; else if (in->key == JDH_K_END) TOP = CONTH; else if (in->key == JDH_K_UP) TOP -= S(40); else if (in->key == JDH_K_DOWN) TOP += S(40);
        else if (in->key == JDH_K_PGUP) TOP -= VIEWH * 9 / 10; else if (in->key == JDH_K_PGDN) TOP += VIEWH * 9 / 10; else return 0;
        clampTop(); return 1;
    }
    return 0;
}
static int WASSHOWN;
static void freeAll(void) {   /* 접으면 모두 놓음 */
    dataFree(); free(TXT); TXT = NULL; free(IT); IT = NULL; NIT = CAPIT = 0; free(RW); RW = NULL; NRW = CAPRW = 0; free(DOCT); DOCT = NULL; DOCFOR = CUR = CURLIB = OPENC = HOV = -1; NLB = 0;
#ifdef _WIN32
    _heapmin();
#endif
}
static void tick(void *ud) {   /* 300 ms: 커서 줄 · 고친 글을 따라감 */
    (void)ud; int sh = H->cvShown(SIDE);
    if (sh && !WASSHOWN) { WASSHOWN = 1; reload(); H->cvRedraw(SIDE); return; }
    if (!sh) { if (WASSHOWN) freeAll(); WASSHOWN = 0; return; }
    if (!ISJB) return;
    char *u = H->uText(); unsigned long s = 5381; for (const char *p = u; p && *p; p++) s = s * 33 ^ (unsigned char)*p; if (u) H->free(u);
    int a = 0, b = 0; H->uSelection(&a, &b);
    if (s != TSUM) { reload(); H->cvRedraw(SIDE); }
    else if (b != CURPOS) { CURPOS = b; int w = CUR; curFind(); if (w != CUR) H->cvRedraw(SIDE); }
}
static void onEvent(int ev, const char *arg, void *ud) {
    (void)arg; (void)ud; if (!H->cvShown(SIDE)) return;
    if (ev == JDH_EV_THEME) { DIRTY = 1; H->cvRedraw(SIDE); return; }
    if (ev == JDH_EV_TAB || ev == JDH_EV_OPEN || ev == JDH_EV_PROJECT) { TOP = 0; OPENC = -1; DOCFOR = -1; reload(); H->cvRedraw(SIDE); }
}
static void toggle(void *ud) { (void)ud; H->cvShow(SIDE, !H->cvShown(SIDE)); }
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    H = h; if (!JDH_HAS_PORTABLE(h)) return 0;
    SCL = h->cvScale(); if (SCL < 100) SCL = 100;
    SIDE = h->cvSide(T("TITLE"), "?", onDraw, onInput, NULL); if (!SIDE) return 0;
    h->uTimer(300, tick, NULL);
    h->uCommand(T("MENU"), "Ctrl+Shift+U", toggle, NULL);
    h->uOn(onEvent, NULL);
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) {}
