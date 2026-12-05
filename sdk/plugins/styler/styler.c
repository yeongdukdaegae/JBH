/* Styler — 코드 · 프로젝트 도식 (JawBreaker Dev. 플러그인 · API II + 오른쪽 사이드바)
 *
 *   오른쪽 도구 창 줄의 아이콘을 누르면 편집기 오른쪽에 펼쳐짐 · 다시 누르거나 머리의 — 로 접음 · Ctrl+Shift+Y
 *   「코드」     지금 탭의 파일: run / func (C · JS · Python 은 함수 · 클래스) 를 카드로 · 안의 if / loop 갈래를 들여 써서 · 서로 부르는 것은 오른쪽 줄로 이음
 *   「프로젝트」 프로젝트의 코드 파일과 그 사이의 연결 (Use · use · setup · deBug · sendto · extends — jaw. 없이도 · Use c / python 의 파일 · #include · import)
 *                main 에서 몇 단계인지로 줄을 나눔 · 아무것도 잇지 않은 파일은 맨 아래에 따로
 *                변수를 퍼오는 연결 (obj.id.변수 · jaw.extends) 은 다른 색 화살표 · 라이브러리 (Use) 는 화살표 없이 아래 「라이브러리」 칸에
 *   카드 · 줄을 누르면 그 자리가 편집기 가운데로 · 파일 상자를 누르면 그 파일을 엶 · Use 이름표를 누르면 그 라이브러리 파일 · 휠 · 오른쪽 스크롤 막대 (누르면 그 자리 · 끌기)
 *   설정 창 「표시」 탭의 「플러그인」 줄 = 무엇을 보일지 · 사이드바 머리의 □ = 전체화면 (편집기 · 디버그 로그 자리까지)
 *   글을 고치면 잠깐 쉰 뒤 (0.7 초) 다시 그림 · 저장 · 탭 바꿈 · 프로젝트 열기 때도
 *
 *   만들기: jdh plugin build sdk/plugins/styler → jdh plugin pack sdk/plugins/styler
 */
#include "jdh_plugin.h"
#include <richedit.h>
#include <wchar.h>
#include <wctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const JdhHost *H;
static const wchar_t *T(const wchar_t *key) { return jdhTr(H, L"styler", key, key); }   /* 보이는 글 = lang\<언어>.json (0.9.5) */
static HWND SIDE, VW;
static WNDPROC OLDSIDE;
static HFONT FN, FB, FC, FS;
static int DPI = 96, MODE, TOP, CONTH, HOV = -1, SBDRAG = -1, SBY0;   /* SBDRAG = 끌기 시작 때의 TOP (-1 = 끌지 않음) */   /* MODE 0 = 코드 · 1 = 프로젝트 · TOP = 스크롤 · CONTH = 그림 높이 */
static unsigned long LASTSUM; static DWORD LASTEDIT; static int DIRTY;
static int S(int v) { return MulDiv(v, DPI, 96); }
#define SBW S(10)   /* 오른쪽 스크롤 막대 폭 */
/* 표시 설정 (설정 창 「표시」 탭 · host->option) */
static int O_FLOW = 1, O_CALL = 1, O_VAR = 1, O_LIB = 1, O_LONE = 1, O_SIG = 1;
static int opt(const wchar_t *k) { return H->optGet ? H->optGet(k) : 1; }
static void optRead(void) { if (!H->optGet) return; O_FLOW = opt(L"styler.flow"); O_CALL = opt(L"styler.calls"); O_VAR = opt(L"styler.vars"); O_LIB = opt(L"styler.libs"); O_LONE = opt(L"styler.lone"); O_SIG = opt(L"styler.sig"); }

/* ---------------------------------------------------------------- 그림 재료 */
enum { K_RUN, K_FUNC, K_CLASS, K_FILE };
typedef struct { wchar_t txt[96]; int line, depth, kind; } Row;            /* 카드 안의 한 줄 (if · loop · else …) */
typedef struct {
    int kind, line, end, nrow, row0; wchar_t name[64], sig[160];
    int x, y, w, h, lane;                                                   /* 그린 자리 */
    wchar_t path[MAX_PATH]; int depth, nin, nout, nfn, nlines, nuse, lib;              /* 프로젝트 상자 */
} Node;
typedef struct { int a, b, kind; } Edge;                                  /* kind 0 = Use · 1 = setup · deBug · 2 = include · import · 3 = 부름 · 4 = 변수 퍼옴 (obj.id.변수 · extends) */
#define MAXN 400
#define MAXR 3000
#define MAXE 1200
static Node N[MAXN]; static int NN;
static Row R[MAXR]; static int NR;
static Edge E[MAXE]; static int NE;
static wchar_t LIBS[24][48], LIBP[24][MAX_PATH]; static int NLIB; static RECT CHIP[24];   /* 코드: Use 한 라이브러리 (LIBP = Use "경로" 의 경로) · 이름표 자리 */
static wchar_t HEAD[160], NOTE[200];
static int LSTART[20000], NLINE;                                          /* 줄 → 글자 위치 (누르면 그 줄로) */

static int nodeAdd(int kind, int line, const wchar_t *name, const wchar_t *sig) {
    if (NN >= MAXN) return -1; Node *n = &N[NN]; memset(n, 0, sizeof *n);
    n->kind = kind; n->line = line; n->end = line; n->row0 = NR;
    wcsncpy(n->name, name, 63); if (sig) wcsncpy(n->sig, sig, 159);
    return NN++;
}
static void rowAdd(int node, int line, int depth, const wchar_t *t) {
    if (!O_FLOW) return;
    if (node < 0 || NR >= MAXR || N[node].nrow >= 40) return;
    Row *r = &R[NR++]; r->line = line; r->depth = depth; wcsncpy(r->txt, t, 95); r->txt[95] = 0; N[node].nrow++;
}
static void edgeAdd(int a, int b, int kind) {
    if (a < 0 || b < 0 || NE >= MAXE) return;
    for (int i = 0; i < NE; i++) if (E[i].a == a && E[i].b == b && E[i].kind == kind) return;
    E[NE].a = a; E[NE].b = b; E[NE].kind = kind; NE++;
}

/* ---------------------------------------------------------------- 글 다루기 */
static int isId(wchar_t c) { return iswalnum(c) || c == L'_' || c >= 0xAC00; }
static const wchar_t *skipWs(const wchar_t *p) { while (*p == L' ' || *p == L'\t') p++; return p; }
static int startsW(const wchar_t *p, const wchar_t *w) { size_t n = wcslen(w); return !wcsncmp(p, w, n) && !isId(p[n]); }
static int isUse(const wchar_t *p) { return startsW(p, L"Use") || startsW(p, L"use"); }   /* JB 는 Use · use 둘 다 */
static const wchar_t *callAt(const wchar_t *s, const wchar_t *fn) {   /* fn( — 앞에 jaw. 같은 별칭이 있든 없든 (setup("…") · jaw.setup("…")) · 다른 이름의 일부 (mySetup) 는 아님 */
    size_t n = wcslen(fn);
    for (const wchar_t *q = s; (q = wcsstr(q, fn)); q += n) { if (q > s && isId(q[-1])) continue; const wchar_t *r = q + n; while (*r == L' ' || *r == L'\t') r++; if (*r == L'(') return r; }
    return NULL;
}
/* 한 줄에서 주석 · 문자열을 지운 사본 (문자열 자리는 "" 로 남김 — 경로는 따로 읽음) */
static int KEEPSTR;   /* 1 = 문자열 안의 글도 남김 (카드에 보일 줄) */
static void codeOnly(const wchar_t *s, wchar_t *o, int cap, int hashCom) {
    int q = 0, n = 0;
    for (; *s && n < cap - 1; s++) {
        if (q) { if (*s == L'\\' && s[1]) { if (KEEPSTR && n < cap - 2) { o[n++] = *s; o[n++] = s[1]; } s++; continue; } if (*s == q) q = 0; if (KEEPSTR || !q) o[n++] = *s; continue; }
        if (*s == L'"' || *s == L'\'' || *s == L'`') { q = *s; o[n++] = *s; continue; }
        if (*s == L'/' && s[1] == L'/') break;
        if (hashCom && *s == L'#') break;
        o[n++] = *s;
    }
    o[n] = 0;
}
static int quoted(const wchar_t *s, wchar_t *o, int cap) {   /* 줄의 첫 "…" (또는 '…') */
    const wchar_t *a = wcspbrk(s, L"\"'"); if (!a) return 0; wchar_t q = *a++; const wchar_t *b = wcschr(a, q); if (!b) return 0;
    int n = (int)(b - a); if (n >= cap) n = cap - 1; wcsncpy(o, a, n); o[n] = 0; return n > 0;
}
static int langOf(const wchar_t *path) {   /* 0 = JB · 1 = C 계열 (C · C++ · C# · JS · TS) · 2 = Python · -1 = 모름 */
    const wchar_t *d = wcsrchr(path, L'.'); if (!d) return -1;
    if (!_wcsicmp(d, L".jb") || !_wcsicmp(d, L".jbl")) return 0;
    if (!_wcsicmp(d, L".py")) return 2;
    static const wchar_t *C[] = {L".c", L".h", L".cpp", L".hpp", L".cc", L".cxx", L".hh", L".cs", L".js", L".mjs", L".cjs", L".ts", NULL};
    for (int i = 0; C[i]; i++) if (!_wcsicmp(d, C[i])) return 1;
    return -1;
}
/* 글을 줄로 — buf 는 바뀜 (줄 끝이 0) · 줄 수 */
static int splitLines(wchar_t *buf, wchar_t **L, int cap) {
    int n = 0; wchar_t *p = buf; NLINE = 0;
    int pos = 0;
    while (*p && n < cap) {
        L[n] = p; if (NLINE < 20000) LSTART[NLINE++] = pos;
        while (*p && *p != L'\r' && *p != L'\n') { p++; pos++; }
        int crlf = p[0] == L'\r' && p[1] == L'\n';
        if (*p) { *p++ = 0; pos++; } if (crlf) p++;   /* RichEdit 위치는 줄바꿈 = 한 글자 */
        n++;
    }
    return n;
}
static void trimTo(wchar_t *o, const wchar_t *s, int cap) {
    s = skipWs(s); int n = (int)wcslen(s); while (n && (s[n - 1] == L' ' || s[n - 1] == L'\t' || s[n - 1] == L'{')) n--;
    if (n >= cap) { n = cap - 2; wcsncpy(o, s, n); o[n] = 0x2026; o[n + 1] = 0; } else { wcsncpy(o, s, n); o[n] = 0; }
}

/* ---------------------------------------------------------------- 코드 보기 */
static int funcAt(const wchar_t *c, wchar_t *name, wchar_t *sig, int lang) {
    const wchar_t *p = skipWs(c);
    if (lang == 0) {
        if (startsW(p, L"func")) {   /* func [형식] 이름(…) */
            const wchar_t *q = skipWs(p + 4), *par = wcschr(q, L'('); if (!par) return 0;
            const wchar_t *e = par; while (e > q && e[-1] == L' ') e--; const wchar_t *b = e; while (b > q && isId(b[-1])) b--;
            int n = (int)(e - b); if (!n || n > 63) return 0; wcsncpy(name, b, n); name[n] = 0; trimTo(sig, q, 160); return K_FUNC + 1;
        }
        if (startsW(p, L"run")) { const wchar_t *q = skipWs(p + 3); if (*q == L'{' || !*q) { wcscpy(name, L"run"); sig[0] = 0; return K_RUN + 1; } }
        return 0;
    }
    if (lang == 2) {
        int cls = startsW(p, L"class"); if (!cls && !startsW(p, L"def") && !(startsW(p, L"async") && startsW(skipWs(p + 5), L"def"))) return 0;
        const wchar_t *q = cls ? p + 5 : wcsstr(p, L"def") + 3; q = skipWs(q); int n = 0; while (isId(q[n]) && n < 63) n++; if (!n) return 0;
        wcsncpy(name, q, n); name[n] = 0; trimTo(sig, p, 160); { size_t L = wcslen(sig); if (L && sig[L - 1] == L':') sig[L - 1] = 0; } return cls ? K_CLASS + 1 : K_FUNC + 1;
    }
    /* C 계열: class / struct / interface 이름 { · function 이름( · 이름 = (…) => · 형식 이름(…) { */
    static const wchar_t *NOT[] = {L"if", L"for", L"while", L"switch", L"return", L"else", L"do", L"catch", L"sizeof", L"new", L"case", L"using", L"throw", NULL};
    for (int i = 0; NOT[i]; i++) if (startsW(p, NOT[i])) return 0;
    if (*p == L'#' || *p == L'}' || !*p) return 0;
    const wchar_t *cw = NULL; static const wchar_t *CK[] = {L"class", L"struct", L"interface", L"namespace", L"enum", NULL};
    for (const wchar_t *s = p; *s && !cw; s++) { if (s != p && isId(s[-1])) continue; for (int i = 0; CK[i]; i++) if (startsW(s, CK[i])) { cw = s + wcslen(CK[i]); break; } }
    if (cw && !wcschr(p, L'(') && !wcschr(p, L';')) { const wchar_t *q = skipWs(cw); int n = 0; while (isId(q[n]) && n < 63) n++; if (!n) return 0; wcsncpy(name, q, n); name[n] = 0; trimTo(sig, p, 160); return K_CLASS + 1; }
    const wchar_t *fw = wcsstr(p, L"function");
    if (fw && (fw == p || !isId(fw[-1])) && !isId(fw[8])) { const wchar_t *q = skipWs(fw + 8); if (*q == L'*') q = skipWs(q + 1); int n = 0; while (isId(q[n]) && n < 63) n++; if (!n) return 0; wcsncpy(name, q, n); name[n] = 0; trimTo(sig, p, 160); return K_FUNC + 1; }
    const wchar_t *ar = wcsstr(p, L"=>");
    if (ar) { const wchar_t *eq = wcschr(p, L'='); if (eq && eq < ar) { const wchar_t *e = eq; while (e > p && e[-1] == L' ') e--; const wchar_t *b = e; while (b > p && isId(b[-1])) b--; int n = (int)(e - b); if (n && n < 64) { wcsncpy(name, b, n); name[n] = 0; trimTo(sig, p, 160); return K_FUNC + 1; } } return 0; }
    const wchar_t *par = wcschr(p, L'('); if (!par || wcschr(p, L';') || wcschr(p, L'=')) return 0;
    const wchar_t *rp = wcsrchr(p, L')'); if (!rp) return 0; const wchar_t *after = skipWs(rp + 1);
    while (startsW(after, L"const") || startsW(after, L"override") || startsW(after, L"noexcept") || startsW(after, L"final")) { while (isId(*after)) after++; after = skipWs(after); }
    if (*after && *after != L'{' && *after != L':') return 0;   /* 선언만 있는 줄 (…);) · 부르기는 아님 */
    const wchar_t *e = par; while (e > p && e[-1] == L' ') e--; const wchar_t *b = e; while (b > p && (isId(b[-1]) || b[-1] == L':' || b[-1] == L'~')) b--;
    int n = (int)(e - b); if (!n || n > 63) return 0;
    if (b == p && *after != L'{') return 0;   /* 형식 없이 이름(…) 은 { 가 같은 줄에 있을 때만 (JS 클래스 메서드) */ wcsncpy(name, b, n); name[n] = 0; trimTo(sig, p, 160); return K_FUNC + 1;
}
static int flowAt(const wchar_t *c, wchar_t *o, int lang) {   /* 갈래 줄 → 보일 글 */
    const wchar_t *p = skipWs(c); if (*p == L'}') p = skipWs(p + 1);
    static const wchar_t *JB[] = {L"if", L"else", L"loop", L"while", NULL};
    static const wchar_t *CF[] = {L"if", L"else", L"for", L"foreach", L"while", L"do", L"switch", L"try", L"catch", L"finally", NULL};
    static const wchar_t *PY[] = {L"if", L"elif", L"else", L"for", L"while", L"try", L"except", L"finally", L"with", L"match", NULL};
    const wchar_t **K = lang == 0 ? JB : lang == 2 ? PY : CF;
    for (int i = 0; K[i]; i++) if (startsW(p, K[i])) { trimTo(o, p, 90); size_t L = wcslen(o); if (lang == 2 && L && o[L - 1] == L':') o[L - 1] = 0; return 1; }
    if (lang == 0) {   /* JB: 갈래 말고도 흐름이 바뀌는 jaw 명령 */
        static const wchar_t *JW[] = {L"jaw.setup", L"jaw.deBug", L"jaw.extends", L"jaw.goTo", L"sendtoScene", L"jaw.terminate", NULL};
        for (int i = 0; JW[i]; i++) if (wcsstr(p, JW[i])) { trimTo(o, p, 90); size_t L = wcslen(o); if (L && o[L - 1] == L';') o[L - 1] = 0; return 1; }
    }
    return 0;
}
static int indentOf(const wchar_t *s) { int n = 0; for (; *s == L' ' || *s == L'\t'; s++) n += *s == L'\t' ? 4 : 1; return n; }

static void buildCode(void) {
    NN = NR = NE = NLIB = 0; HEAD[0] = NOTE[0] = 0;
    const wchar_t *path = H->file(); int lang = langOf(path);
    if (!path[0]) { wcscpy(NOTE, T(L"NO_TAB")); return; }
    { const wchar_t *b = wcsrchr(path, L'\\'); wcsncpy(HEAD, b ? b + 1 : path, 159); }
    if (lang < 0) { wcscpy(NOTE, T(L"NO_KIND")); return; }
    wchar_t *t = H->text(); if (!t) return;
    static wchar_t *L[20000]; int n = splitLines(t, L, 20000);
    static wchar_t c[1024], name[64], sig[160], fl[96];
    int cur = -1, depth = 0, bodyDepth = 0, pyInd = -1, blockCom = 0;
    for (int i = 0; i < n; i++) {
        /* 여러 줄 주석은 건너뜀 (JB · C 계열) */
        const wchar_t *s = L[i];
        if (lang != 2) {
            if (blockCom) { const wchar_t *e = wcsstr(s, L"*/"); if (!e) continue; s = e + 2; blockCom = 0; }
            const wchar_t *b = wcsstr(s, L"/*"); if (b && !wcsstr(b, L"*/")) { static wchar_t cut[1024]; int k = (int)(b - s); if (k > 1023) k = 1023; wcsncpy(cut, s, k); cut[k] = 0; s = cut; blockCom = 1; }
        }
        codeOnly(s, c, 1024, lang == 2);
        const wchar_t *p = skipWs(c); if (!*p) continue;
        if (lang == 0 && isUse(p) && NLIB < 24) {   /* Use 라이브러리 call 별칭; · Use c "x.c" call 별칭; */
            const wchar_t *q = skipWs(p + 3); wchar_t lb[48]; int k = 0; LIBP[NLIB][0] = 0;
            if (*q == L'"' || startsW(q, L"c") || startsW(q, L"cpp") || startsW(q, L"cs") || startsW(q, L"python")) { wchar_t qp[MAX_PATH]; if (quoted(s, qp, MAX_PATH)) { const wchar_t *bn = wcsrchr(qp, L'/'); wcsncpy(lb, bn ? bn + 1 : qp, 47); lb[47] = 0; wcscpy(LIBP[NLIB], qp); k = 1; } }
            if (!k) { while (isId(q[k]) && k < 47) { lb[k] = q[k]; k++; } lb[k] = 0; }
            if (k) wcscpy(LIBS[NLIB++], lb);
            continue;
        }
        if (lang == 0 && startsW(p, L"Lib") && !HEAD[0]) continue;
        int k = cur < 0 || lang == 2 || N[cur].kind == K_CLASS ? funcAt(c, name, sig, lang) : 0;
        if (k) {
            if (lang == 2 && cur >= 0 && indentOf(L[i]) > pyInd && N[cur].kind == K_CLASS) { /* 클래스 안의 메서드 — 따로 카드 */ }
            cur = nodeAdd(k - 1, i, name, sig); depth = 0; bodyDepth = 0; pyInd = indentOf(L[i]);
            if (lang != 2) { for (const wchar_t *q = c; *q; q++) { if (*q == L'{') depth++; else if (*q == L'}') depth--; } if (depth <= 0 && !wcschr(c, L'{')) depth = 0; bodyDepth = depth; if (!wcschr(c, L'{')) bodyDepth = -1; }
            continue;
        }
        if (cur < 0) continue;
        if (lang == 2) {
            int ind = indentOf(L[i]); if (ind <= pyInd) { N[cur].end = i - 1; cur = -1; i--; continue; }
            if (flowAt(c, fl, 2)) { static wchar_t cs[1024]; KEEPSTR = 1; codeOnly(L[i], cs, 1024, 1); KEEPSTR = 0; flowAt(cs, fl, 2); rowAdd(cur, i, (ind - pyInd) / 4 - 1 < 0 ? 0 : (ind - pyInd) / 4 - 1, fl); }
            N[cur].end = i; continue;
        }
        if (bodyDepth < 0) { if (wcschr(c, L'{')) { bodyDepth = 0; depth = 0; } else continue; }   /* 여는 { 가 다음 줄에 */
        int d0 = depth;
        int opens = 0, closes = 0; for (const wchar_t *q = c; *q; q++) { if (*q == L'{') opens++; else if (*q == L'}') closes++; }
        int lead = *p == L'}';
        if (flowAt(c, fl, lang)) { static wchar_t cs[1024]; KEEPSTR = 1; codeOnly(s, cs, 1024, 0); KEEPSTR = 0; flowAt(cs, fl, lang); rowAdd(cur, i, (lead ? d0 - 1 : d0) - 1 < 0 ? 0 : (lead ? d0 - 1 : d0) - 1, fl); }
        depth += opens - closes; N[cur].end = i;
        if (depth <= 0 && (opens || closes)) { if (N[cur].kind == K_CLASS) {} cur = -1; }
    }
    if (cur >= 0) N[cur].end = n - 1;
    /* 부르기: 카드 몸에 다른 카드 이름( 가 있으면 */
    for (int a = 0; a < NN; a++) for (int i = N[a].line + 1; i <= N[a].end && i < n; i++) {
        codeOnly(L[i], c, 1024, lang == 2);
        for (int b = 0; b < NN; b++) {
            if (b == a || N[b].kind == K_RUN) continue; size_t ln = wcslen(N[b].name);
            for (const wchar_t *q = c; (q = wcsstr(q, N[b].name)); q += ln) {
                if (q > c && (isId(q[-1]) || q[-1] == L'.')) continue; const wchar_t *r = skipWs(q + ln); if (*r != L'(') continue;
                if (O_CALL) edgeAdd(a, b, 3); break;
            }
        }
    }
    if (!O_SIG) for (int i = 0; i < NN; i++) N[i].sig[0] = 0;
    if (!O_LIB) NLIB = 0;
    int runs = 0, fns = 0; for (int i = 0; i < NN; i++) N[i].kind == K_RUN ? runs++ : fns++;
    if (!NN) wcscpy(NOTE, lang == 0 ? T(L"NO_RUNFUNC") : T(L"NO_FUNC"));
    _snwprintf(HEAD + wcslen(HEAD), 160 - wcslen(HEAD), lang == 0 ? T(L"HEAD_JB") : T(L"HEAD_C"), lang == 0 ? runs : fns, lang == 0 ? fns : n, n);
    H->free(t);
}

/* ---------------------------------------------------------------- 프로젝트 보기 */
static wchar_t ROOT[MAX_PATH]; static int RL;
static wchar_t *readW(const wchar_t *p) {
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); if (f == INVALID_HANDLE_VALUE) return NULL;
    DWORD sz = GetFileSize(f, NULL), rd = 0; if (sz > 1 << 20) sz = 1 << 20; char *b = malloc(sz + 1); if (!b) { CloseHandle(f); return NULL; }
    ReadFile(f, b, sz, &rd, NULL); CloseHandle(f); b[rd] = 0; int off = rd >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB ? 3 : 0;
    int n = MultiByteToWideChar(CP_UTF8, 0, b + off, (int)rd - off, NULL, 0); wchar_t *w = malloc(sizeof(wchar_t) * (n + 1)); if (w) { MultiByteToWideChar(CP_UTF8, 0, b + off, (int)rd - off, w, n); w[n] = 0; }
    free(b); return w;
}
static void scanDir(const wchar_t *dir, int lvl) {
    if (lvl > 6 || NN >= MAXN) return;
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f); if (h == INVALID_HANDLE_VALUE) return;
    do {
        const wchar_t *nm = f.cFileName; if (nm[0] == L'.') continue;
        wchar_t full[MAX_PATH]; _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, nm); full[MAX_PATH - 1] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            static const wchar_t *SKIP[] = {L"build", L"node_modules", L"__pycache__", L"ext", L"data", L"site", L"www", NULL}; int sk = 0;
            for (int i = 0; SKIP[i]; i++) if (!_wcsicmp(nm, SKIP[i])) sk = 1; size_t L = wcslen(nm); if (L > 5 && !_wcsicmp(nm + L - 5, L"_data")) sk = 1;
            if (!sk) scanDir(full, lvl + 1); continue;
        }
        if (langOf(nm) < 0) continue;
        int k = nodeAdd(K_FILE, 0, nm, NULL); if (k < 0) break;
        wcsncpy(N[k].path, full, MAX_PATH - 1);
        { const wchar_t *rel = full + RL + 1; const wchar_t *sl = wcsrchr(rel, L'\\'); if (sl) { int m = (int)(sl - rel); if (m > 159) m = 159; wcsncpy(N[k].sig, rel, m); N[k].sig[m] = 0; } }
    } while (FindNextFileW(h, &f));
    FindClose(h);
}
static int fileByRel(const wchar_t *base, const wchar_t *rel) {   /* base 폴더 기준 (없으면 프로젝트 맨 위) 의 상대 경로 → 상자 */
    wchar_t want[MAX_PATH], tmp[MAX_PATH]; _snwprintf(tmp, MAX_PATH, L"%ls\\%ls", base, rel); tmp[MAX_PATH - 1] = 0;
    for (wchar_t *q = tmp; *q; q++) if (*q == L'/') *q = L'\\';
    if (!GetFullPathNameW(tmp, MAX_PATH, want, NULL)) return -1;
    for (int i = 0; i < NN; i++) if (!_wcsicmp(N[i].path, want)) return i;
    return -1;
}
static void dirOf(const wchar_t *p, wchar_t *o) { wcsncpy(o, p, MAX_PATH - 1); o[MAX_PATH - 1] = 0; wchar_t *s = wcsrchr(o, L'\\'); if (s) *s = 0; }
static void buildProject(void) {
    NN = NR = NE = NLIB = 0; HEAD[0] = NOTE[0] = 0;
    const wchar_t *pr = H->project(); if (!pr[0]) { wcscpy(NOTE, T(L"NO_PROJECT")); return; }
    wcsncpy(ROOT, pr, MAX_PATH - 1); RL = (int)wcslen(ROOT); while (RL && ROOT[RL - 1] == L'\\') ROOT[--RL] = 0;
    scanDir(ROOT, 0);
    if (!NN) { wcscpy(NOTE, T(L"NO_CODE")); return; }
    /* main (project.jbs) */
    int mainN = -1; { wchar_t jp[MAX_PATH]; _snwprintf(jp, MAX_PATH, L"%ls\\project.jbs", ROOT); wchar_t *j = readW(jp);
      if (j) { wchar_t *m = wcsstr(j, L"main"); while (m && !(m == j || m[-1] == L'\n')) m = wcsstr(m + 4, L"main");
               if (m) { const wchar_t *v = wcschr(m, L'='); if (v) { v = skipWs(v + 1); wchar_t mn[MAX_PATH]; int k = 0; while (v[k] && v[k] != L'\r' && v[k] != L'\n' && k < MAX_PATH - 1) { mn[k] = v[k]; k++; } while (k && mn[k - 1] == L' ') k--; mn[k] = 0; mainN = fileByRel(ROOT, mn); } }
               free(j); } }
    /* Lib id 표 (.jbl) */
    static wchar_t libId[MAXN][48];
    static wchar_t *vars[MAXN], *belong[MAXN];   /* 파일의 var 이름들 · BelongObj 한 id 들 (줄마다 하나 · \n 으로 이음) */
    for (int i = 0; i < NN; i++) { libId[i][0] = 0; free(vars[i]); free(belong[i]); vars[i] = belong[i] = NULL; }
    static wchar_t c[1024];
    for (int i = 0; i < NN; i++) {
        int lang = langOf(N[i].path); wchar_t *t = readW(N[i].path); if (!t) continue;
        static wchar_t *L[20000]; int n = splitLines(t, L, 20000); N[i].nlines = n;
        for (int k = 0; k < n; k++) {
            codeOnly(L[k], c, 1024, lang == 2); const wchar_t *p = skipWs(c);
            wchar_t nm[64], sg[160]; if (funcAt(c, nm, sg, lang)) N[i].nfn++;
            if (lang == 0 && startsW(p, L"Lib")) { const wchar_t *q = skipWs(p + 3); if (startsW(q, L"id")) { q = skipWs(q + 2); int m = 0; while (isId(q[m]) && m < 47) { libId[i][m] = q[m]; m++; } libId[i][m] = 0; } }
            if (lang == 0) {
                /* var 형식 call 이름 (= …) — 다른 파일이 obj.id.이름 으로 퍼올 수 있는 변수 */
                for (const wchar_t *v = c; (v = wcsstr(v, L"var")); v += 3) { if (v > c && isId(v[-1])) continue; if (isId(v[3])) continue;
                    const wchar_t *cl = wcsstr(v, L"call"); if (!cl) break; cl = skipWs(cl + 4); int m = 0; while (isId(cl[m]) && m < 47) m++; if (!m) continue;
                    size_t o = vars[i] ? wcslen(vars[i]) : 0; wchar_t *nv = realloc(vars[i], sizeof(wchar_t) * (o + m + 3)); if (!nv) break; vars[i] = nv;
                    if (!o) { nv[0] = L'\n'; o = 1; } wcsncpy(nv + o, cl, m); nv[o + m] = L'\n'; nv[o + m + 1] = 0; }
                /* BelongObj("id") · BelongScene 은 오브젝트가 아님 */
                const wchar_t *bo = wcsstr(L[k], L"BelongObj"); wchar_t q[64];
                if (bo && quoted(bo, q, 64)) { size_t o = belong[i] ? wcslen(belong[i]) : 0, m = wcslen(q); wchar_t *nb = realloc(belong[i], sizeof(wchar_t) * (o + m + 3));
                    if (nb) { belong[i] = nb; if (!o) { nb[0] = L'\n'; o = 1; } wcscpy(nb + o, q); nb[o + m] = L'\n'; nb[o + m + 1] = 0; } }
            }
        }
        free(t);
    }
    for (int i = 0; i < NN; i++) {
        int lang = langOf(N[i].path); wchar_t *t = readW(N[i].path); if (!t) continue;
        wchar_t dir[MAX_PATH]; dirOf(N[i].path, dir);
        static wchar_t *L[20000]; int n = splitLines(t, L, 20000);
        for (int k = 0; k < n; k++) {
            codeOnly(L[k], c, 1024, lang == 2); const wchar_t *p = skipWs(c); wchar_t q[MAX_PATH];
            if (lang == 0) {
                if (isUse(p)) {
                    const wchar_t *u = skipWs(p + 3);
                    if (quoted(L[k], q, MAX_PATH)) { int j = fileByRel(ROOT, q); if (j < 0) j = fileByRel(dir, q); edgeAdd(i, j, 0); }
                    else { wchar_t id[48]; int m = 0; while (isId(u[m]) && m < 47) { id[m] = u[m]; m++; } id[m] = 0; for (int j = 0; j < NN; j++) if (libId[j][0] && !wcscmp(libId[j], id)) edgeAdd(i, j, 0); }
                }
                static const wchar_t *JW[] = {L"setup", L"deBug", L"sendto", L"extends", NULL};   /* 앞의 jaw. 는 있어도 없어도 (setup("…") 도 JB 에서 됨) · sendto = 그 파일로 넘어감 */
                for (int w = 0; JW[w]; w++) { const wchar_t *at = callAt(c, JW[w]) ? callAt(L[k], JW[w]) : NULL; if (at && quoted(at, q, MAX_PATH)) { int j = fileByRel(ROOT, q); if (j < 0) j = fileByRel(dir, q); edgeAdd(i, j, w == 3 ? 4 : 1); } }   /* extends = 부모의 변수를 물려받음 */
                /* obj.id.변수 — id 에 귀속된 파일이 그 이름의 var 를 가졌으면 변수를 퍼옴 */
                for (const wchar_t *o = c; (o = wcsstr(o, L"obj.")); o += 4) {
                    if (o > c && (isId(o[-1]) || o[-1] == L'.')) continue;
                    const wchar_t *a = o + 4; int m = 0; while (isId(a[m]) && m < 47) m++; if (!m || a[m] != L'.') continue;
                    const wchar_t *b = a + m + 1; int n2 = 0; while (isId(b[n2]) && n2 < 47) n2++; if (!n2) continue;
                    wchar_t idk[52], vk[52]; idk[0] = vk[0] = L'\n'; wcsncpy(idk + 1, a, m); idk[m + 1] = L'\n'; idk[m + 2] = 0; wcsncpy(vk + 1, b, n2); vk[n2 + 1] = L'\n'; vk[n2 + 2] = 0;
                    for (int j = 0; j < NN; j++) if (j != i && belong[j] && wcsstr(belong[j], idk) && vars[j] && wcsstr(vars[j], vk)) edgeAdd(i, j, 4);
                }
            } else if (lang == 2) {
                const wchar_t *mod = NULL; if (startsW(p, L"import")) mod = skipWs(p + 6); else if (startsW(p, L"from")) mod = skipWs(p + 4);
                if (mod) { wchar_t m[MAX_PATH]; int a = 0; while ((isId(mod[a]) || mod[a] == L'.') && a < 200) { m[a] = mod[a] == L'.' ? L'\\' : mod[a]; a++; } m[a] = 0;
                    if (a) { wchar_t f[MAX_PATH]; const wchar_t *mm = m; while (*mm == L'\\') mm++; _snwprintf(f, MAX_PATH, L"%ls.py", mm); int j = fileByRel(dir, f); if (j < 0) j = fileByRel(ROOT, f); if (j < 0) { _snwprintf(f, MAX_PATH, L"lib\\%ls.py", mm); j = fileByRel(ROOT, f); } edgeAdd(i, j, 2); } }
            } else {
                if (*p == L'#' && wcsstr(p, L"include") && quoted(L[k], q, MAX_PATH)) edgeAdd(i, fileByRel(dir, q), 2);
                const wchar_t *rq = wcsstr(L[k], L"require("), *im = startsW(p, L"import") || startsW(p, L"export") ? wcsstr(L[k], L"from") : NULL;
                const wchar_t *src = rq ? rq : im;
                if (src && quoted(src, q, MAX_PATH) && q[0] == L'.') { int j = fileByRel(dir, q); static const wchar_t *EX[] = {L".js", L".mjs", L".ts", L"\\index.js", NULL};
                    for (int e = 0; j < 0 && EX[e]; e++) { wchar_t qq[MAX_PATH]; _snwprintf(qq, MAX_PATH, L"%ls%ls", q, EX[e]); j = fileByRel(dir, qq); } edgeAdd(i, j, 2); }
            }
        }
        free(t);
    }
    /* 라이브러리 (Lib id 가 있는 .jbl · Use 로 쓰인 파일) 는 계층에 넣지 않음 — 아래 「라이브러리」 칸에 화살표 없이 · 쓴 쪽 상자에는 Use 수 */
    for (int i = 0; i < NN; i++) N[i].lib = libId[i][0] != 0;
    for (int e = 0; e < NE; e++) if (E[e].kind == 0) { N[E[e].b].lib = 1; N[E[e].a].nuse++; }
    { int m = 0; for (int e = 0; e < NE; e++) if (!N[E[e].a].lib && !N[E[e].b].lib && E[e].kind != 0 && (O_VAR || E[e].kind != 4)) E[m++] = E[e]; NE = m; }
    if (mainN >= 0 && N[mainN].lib) N[mainN].lib = 0;
    for (int e = 0; e < NE; e++) { N[E[e].a].nout++; N[E[e].b].nin++; }
    /* 단계: main → (없으면 들어오는 것이 없는 파일들) 에서 넓이 우선 */
    for (int i = 0; i < NN; i++) N[i].depth = -1;
    int Q[MAXN], qh = 0, qt = 0;
    if (mainN >= 0) { N[mainN].depth = 0; Q[qt++] = mainN; }
    for (int pass = 0; pass < 2; pass++) {
        while (qh < qt) { int a = Q[qh++]; for (int e = 0; e < NE; e++) if (E[e].a == a && N[E[e].b].depth < 0) { N[E[e].b].depth = N[a].depth + 1; Q[qt++] = E[e].b; } }
        for (int i = 0; i < NN; i++) if (N[i].depth < 0 && !N[i].nin && N[i].nout) { N[i].depth = 0; Q[qt++] = i; }
    }
    for (int i = 0; i < NN; i++) if (N[i].depth < 0 && (N[i].nin || N[i].nout)) N[i].depth = 0;   /* 서로만 도는 고리 */
    for (int i = 0; i < NN; i++) if (N[i].lib && i != mainN) N[i].depth = -2;
    /* 가장 긴 길로 다시: 부르는 파일보다 늘 한 단계 아래 (main → a → b 와 main → b 가 같이 있으면 b 는 a 밑) · 고리는 30 단계에서 멈춤 */
    for (int it = 0; it < NN; it++) { int ch = 0;
        for (int e = 0; e < NE; e++) { int a = E[e].a, b = E[e].b; if (N[a].depth < 0 || b == mainN || N[a].depth + 1 > 30) continue; if (N[b].depth < N[a].depth + 1) { N[b].depth = N[a].depth + 1; ch = 1; } }
        if (!ch) break; }
    N[0].lane = mainN;   /* (그리기에서 main 표시) */
    int lone = 0; for (int i = 0; i < NN; i++) if (N[i].depth == -1) lone++;
    { const wchar_t *b = wcsrchr(ROOT, L'\\'); _snwprintf(HEAD, 160, T(L"HEAD_PROJ"), b ? b + 1 : ROOT, NN, NE, lone ? L"" : L""); }
    if (mainN < 0) wcscpy(NOTE, T(L"NO_MAIN"));
}

/* ---------------------------------------------------------------- 배치 */
static int MAINN = -1;
static void placeCode(HDC dc, int W) {
    int x = S(12), y = S(8), w = W - S(12) - S(34);   /* 오른쪽 34 = 부르기 줄 자리 */
    if (NLIB) {   /* Use 한 라이브러리: 작은 이름표 줄 */
        int cx = x; y += S(18);
        HGDIOBJ o = SelectObject(dc, FS);
        for (int i = 0; i < NLIB; i++) { SIZE z; GetTextExtentPoint32W(dc, LIBS[i], (int)wcslen(LIBS[i]), &z); int bw = z.cx + S(14); if (cx + bw > x + w && cx > x) { cx = x; y += S(24); } cx += bw + S(6); }
        SelectObject(dc, o); y += S(30);
    }
    for (int i = 0; i < NN; i++) {
        Node *n = &N[i]; n->x = x; n->y = y; n->w = w;
        int hh = S(30) + (n->sig[0] ? S(18) : 0) + n->nrow * S(19) + (n->nrow ? S(6) : 0);
        n->h = hh; y += hh + S(12);
    }
    CONTH = y + S(10);
}
static void placeProject(int W) {
    int maxD = -1; for (int i = 0; i < NN; i++) if (N[i].depth > maxD) maxD = N[i].depth;
    MAINN = N[0].lane;
    int bw = S(150), gap = S(12), x0 = S(22), y = S(14), avail = W - S(34) - S(18);   /* 왼쪽 22 = 단계를 건너뛰는 줄 · 오른쪽 18 = 되돌아가는 줄 */   /* 오른쪽 18 = 되돌아가는 줄 자리 */
    int per = (avail + gap) / (bw + gap); if (per < 1) per = 1;
    if (per == 1) bw = avail;
    for (int i = 0; i < NN; i++) N[i].y = -100000;   /* 안 보이는 상자 (「연결 없음」 을 끈 때) */
    for (int d = 0; d <= maxD + 2; d++) {
        int want = d <= maxD ? d : d == maxD + 1 ? -2 : -1, cnt = 0;   /* 단계들 → 라이브러리 → 연결 없음 */
        if ((want == -1 && !O_LONE) || (want == -2 && !O_LIB)) continue;
        static int ids[MAXN]; for (int i = 0; i < NN; i++) if (N[i].depth == want) ids[cnt++] = i;
        if (!cnt) continue;
        for (int a = 1; a < cnt; a++) for (int b = a; b > 0 && _wcsicmp(N[ids[b - 1]].name, N[ids[b]].name) > 0; b--) { int t = ids[b]; ids[b] = ids[b - 1]; ids[b - 1] = t; }
        if (want < 0) y += S(24);   /* 「라이브러리」 · 「연결 없음」 머리 */
        for (int k = 0; k < cnt; k++) {
            int col = k % per; if (k && !col) y += S(52) + gap;
            int rowN = cnt - (k / per) * per; if (rowN > per) rowN = per;
            int rw = rowN * bw + (rowN - 1) * gap, sx = x0 + (avail - rw) / 2;
            Node *n = &N[ids[k]]; n->x = sx + col * (bw + gap); n->y = y; n->w = bw; n->h = S(52);
        }
        y += S(52) + S(34);
    }
    CONTH = y;
}

/* ---------------------------------------------------------------- 그리기 */
static int sbRects(RECT *track, RECT *thumb) {   /* 스크롤 막대의 홈 · 손잡이 (창 좌표) · 넘치지 않으면 0 */
    RECT r; GetClientRect(VW, &r); int top = S(64), vis = r.bottom - top; if (vis <= 0 || CONTH <= vis) return 0;
    SetRect(track, r.right - SBW, top, r.right, r.bottom);
    int th = vis * vis / CONTH; if (th < S(24)) th = S(24); int span = vis - th, mx = CONTH - vis, ty = top + (mx > 0 ? (int)((long long)span * TOP / mx) : 0);
    SetRect(thumb, r.right - SBW, ty, r.right, ty + th); return 1;
}
static COLORREF C(int w) { return (COLORREF)H->color(w); }
static COLORREF mixC(COLORREF a, COLORREF b, int pct) { return RGB((GetRValue(a) * (100 - pct) + GetRValue(b) * pct) / 100, (GetGValue(a) * (100 - pct) + GetGValue(b) * pct) / 100, (GetBValue(a) * (100 - pct) + GetBValue(b) * pct) / 100); }
static void box(HDC dc, int x, int y, int w, int h, COLORREF fill, COLORREF line, int r) {
    HBRUSH b = CreateSolidBrush(fill); HPEN p = CreatePen(PS_SOLID, 1, line); HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, x, y, x + w, y + h, r, r); SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(p);
}
static void text(HDC dc, HFONT f, COLORREF c, int x, int y, int w, int h, const wchar_t *s, UINT fl) {
    HGDIOBJ o = SelectObject(dc, f); SetTextColor(dc, c); SetBkMode(dc, TRANSPARENT); RECT r = {x, y, x + w, y + h}; DrawTextW(dc, s, -1, &r, fl | DT_NOPREFIX); SelectObject(dc, o);
}
static void line(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int style, int wd) {
    LOGBRUSH lb = {BS_SOLID, c, 0}; HPEN p = ExtCreatePen(PS_GEOMETRIC | style | PS_ENDCAP_FLAT, wd, &lb, 0, NULL); HGDIOBJ o = SelectObject(dc, p);
    MoveToEx(dc, x1, y1, NULL); LineTo(dc, x2, y2); SelectObject(dc, o); DeleteObject(p);
}
static void curve(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int style, int wd) {
    LOGBRUSH lb = {BS_SOLID, c, 0}; HPEN p = ExtCreatePen(PS_GEOMETRIC | style | PS_ENDCAP_FLAT, wd, &lb, 0, NULL); HGDIOBJ o = SelectObject(dc, p);
    int my = (y1 + y2) / 2; POINT pt[4] = {{x1, y1}, {x1, my}, {x2, my}, {x2, y2}}; PolyBezier(dc, pt, 4); SelectObject(dc, o); DeleteObject(p);
}
static void arrowHead(HDC dc, int x, int y, int dir, COLORREF c) {   /* dir 0 = 아래 · 1 = 왼쪽 · 2 = 오른쪽 */
    POINT p[3]; int a = S(4);
    if (dir == 0) { p[0].x = x - a; p[0].y = y - a - 1; p[1].x = x + a; p[1].y = y - a - 1; p[2].x = x; p[2].y = y; }
    else if (dir == 1) { p[0].x = x + a + 1; p[0].y = y - a; p[1].x = x + a + 1; p[1].y = y + a; p[2].x = x; p[2].y = y; }
    else { p[0].x = x - a - 1; p[0].y = y - a; p[1].x = x - a - 1; p[1].y = y + a; p[2].x = x; p[2].y = y; }   /* 2 = 오른쪽 */
    HBRUSH b = CreateSolidBrush(c); HPEN pn = CreatePen(PS_SOLID, 1, c); HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pn); Polygon(dc, p, 3); SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(pn);
}
static int related(int e) { return HOV >= 0 && (E[e].a == HOV || E[e].b == HOV); }   /* HOV = 상자 · -1 = 없음 · -2 - i = Use 이름표 i */

static void drawCode(HDC dc, int W) {
    COLORREF bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM), ln = C(JDH_C_LINE);
    int y0 = -TOP;
    if (NLIB) {
        text(dc, FS, dm, S(12), S(8) + y0, W, S(16), L"Use", DT_LEFT | DT_SINGLELINE);
        int cx = S(12), cy = S(26) + y0, x = S(12), w = W - S(12) - S(34);
        HGDIOBJ o = SelectObject(dc, FS);
        for (int i = 0; i < NLIB; i++) {
            SIZE z; GetTextExtentPoint32W(dc, LIBS[i], (int)wcslen(LIBS[i]), &z); int bw = z.cx + S(14); if (cx + bw > x + w && cx > x) { cx = x; cy += S(24); }
            int hv = HOV == -2 - i; SetRect(&CHIP[i], cx, cy - y0, cx + bw, cy - y0 + S(20));
            box(dc, cx, cy, bw, S(20), hv ? mixC(pn, C(JDH_C_ACCENT), 15) : pn, hv ? C(JDH_C_ACCENT) : ln, S(4)); text(dc, FS, C(JDH_C_TYPE), cx, cy, bw, S(20), LIBS[i], DT_CENTER | DT_VCENTER | DT_SINGLELINE); cx += bw + S(6);
        }
        SelectObject(dc, o);
    }
    /* 부르기 줄: 오른쪽 가장자리에서 카드끼리 (부르는 쪽 → 불리는 쪽) */
    int laneX0 = W - S(30);
    for (int e = 0; e < NE; e++) {
        Node *a = &N[E[e].a], *b = &N[E[e].b]; int lx = laneX0 + (e % 5) * S(5);
        COLORREF c = related(e) ? C(JDH_C_KEYWORD) : mixC(bg, dm, 55); int wd = related(e) ? S(2) : 1;
        int ya = a->y + y0 + S(15) + (e % 3) * S(4), yb = b->y + y0 + S(15);
        line(dc, a->x + a->w, ya, lx, ya, c, PS_SOLID, wd); line(dc, lx, ya, lx, yb, c, PS_SOLID, wd); line(dc, lx, yb, b->x + b->w + S(5), yb, c, PS_SOLID, wd); arrowHead(dc, b->x + b->w + 1, yb, 1, c);
    }
    for (int i = 0; i < NN; i++) {
        Node *n = &N[i]; int y = n->y + y0; if (y > S(4000) || y + n->h < 0) continue;
        int hov = HOV == i;
        box(dc, n->x, y, n->w, n->h, pn, hov ? C(JDH_C_ACCENT) : ln, S(6));
        /* 머리: 종류 · 이름 · 줄 번호 */
        const wchar_t *tag = n->kind == K_RUN ? L"run" : n->kind == K_CLASS ? L"class" : L"func";
        COLORREF tc = n->kind == K_RUN ? C(JDH_C_KEYWORD) : n->kind == K_CLASS ? C(JDH_C_TYPE) : C(JDH_C_NUMBER);
        { HBRUSH b = CreateSolidBrush(tc); RECT r = {n->x + 1, y + S(6), n->x + S(4), y + S(24)}; FillRect(dc, &r, b); DeleteObject(b); }
        text(dc, FC, tc, n->x + S(12), y + S(6), S(44), S(18), tag, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        wchar_t ln_[24]; _snwprintf(ln_, 24, L"%d", n->line + 1);
        text(dc, FS, dm, n->x, y + S(6), n->w - S(10), S(18), ln_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        if (n->kind != K_RUN) text(dc, FB, tx, n->x + S(12) + S(40), y + S(6), n->w - S(100), S(18), n->name, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        else { wchar_t t[48]; _snwprintf(t, 48, T(L"LINES"), n->end - n->line + 1); text(dc, FS, dm, n->x + S(12) + S(40), y + S(6), n->w - S(100), S(18), t, DT_LEFT | DT_VCENTER | DT_SINGLELINE); }
        int ry = y + S(28);
        if (n->sig[0]) { text(dc, FC, dm, n->x + S(12), ry - S(2), n->w - S(20), S(18), n->sig, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); ry += S(18); }
        if (n->nrow) { line(dc, n->x + S(8), ry, n->x + n->w - S(8), ry, ln, PS_SOLID, 1); ry += S(4); }
        for (int k = 0; k < n->nrow; k++) {
            Row *r = &R[n->row0 + k]; int ix = n->x + S(14) + r->depth * S(14);
            for (int d = 0; d < r->depth && d < 10; d++) line(dc, n->x + S(18) + d * S(14), ry, n->x + S(18) + d * S(14), ry + S(19), mixC(pn, dm, 40), PS_SOLID, 1);   /* 들여쓰기 안내선 */
            COLORREF kc = tx; if (!wcsncmp(r->txt, L"jaw.", 4) || wcsstr(r->txt, L"Scene")) kc = C(JDH_C_TYPE); else kc = C(JDH_C_KEYWORD);
            /* 첫 낱말만 색 · 나머지는 흐리게 */
            int kw = 0; while (r->txt[kw] && (isId(r->txt[kw]) || r->txt[kw] == L'.')) kw++;
            wchar_t a[96]; wcsncpy(a, r->txt, kw); a[kw] = 0;
            HGDIOBJ o = SelectObject(dc, FC); SIZE z; GetTextExtentPoint32W(dc, a, kw, &z); SelectObject(dc, o);
            text(dc, FC, kc, ix, ry, n->w, S(19), a, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            text(dc, FC, dm, ix + z.cx, ry, n->x + n->w - S(10) - ix - z.cx, S(19), r->txt + kw, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            ry += S(19);
        }
    }
}
static void drawProject(HDC dc, int W) {
    COLORREF bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM), ln = C(JDH_C_LINE);
    int y0 = -TOP;
    /* 연결 먼저 (상자 밑으로) */
    for (int e = 0; e < NE; e++) {
        Node *a = &N[E[e].a], *b = &N[E[e].b]; int rel = related(e);
        COLORREF c = rel ? C(JDH_C_ACCENT) : mixC(bg, dm, 50); int wd = rel ? S(2) : 1;
        if (E[e].kind == 4) { c = rel ? C(JDH_C_STRING) : mixC(bg, C(JDH_C_STRING), 70); }   /* 변수를 퍼옴 = 노랑 */
        int st = E[e].kind == 1 ? PS_DASH : E[e].kind == 2 ? PS_DOT : PS_SOLID;
        if (b->y > a->y + a->h + S(40)) {   /* 두 단계 넘게 내려감: 사이의 상자를 피해 왼쪽 가장자리로 */
            int lx = S(6) + (e % 3) * S(3), y1 = a->y + a->h / 2 + y0 + (e % 3) * S(3), y2 = b->y + b->h / 2 + y0;
            line(dc, a->x, y1, lx, y1, c, st, wd); line(dc, lx, y1, lx, y2, c, st, wd); line(dc, lx, y2, b->x - S(5), y2, c, st, wd); arrowHead(dc, b->x - 1, y2, 2, c);
        }
        else if (b->y > a->y) { int x1 = a->x + a->w / 2, y1 = a->y + a->h + y0, x2 = b->x + b->w / 2, y2 = b->y + y0 - S(1); curve(dc, x1, y1, x2, y2 - S(5), c, st, wd); arrowHead(dc, x2, y2, 0, c); }
        else if (b->y == a->y && abs(b->x - a->x) <= a->w + S(16)) {   /* 같은 줄 바로 옆: 곧게 */
            int y1 = a->y + a->h / 2 + y0, x1 = b->x > a->x ? a->x + a->w : a->x, x2 = b->x > a->x ? b->x - S(1) : b->x + b->w + S(1);
            line(dc, x1, y1, x2 + (b->x > a->x ? -S(5) : S(5)), y1, c, st, wd); { POINT p[3]; int s = S(4), d = b->x > a->x ? -1 : 1; p[0].x = x2 + d * (s + 1); p[0].y = y1 - s; p[1].x = x2 + d * (s + 1); p[1].y = y1 + s; p[2].x = x2; p[2].y = y1;
              HBRUSH br = CreateSolidBrush(c); HPEN pn2 = CreatePen(PS_SOLID, 1, c); HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pn2); Polygon(dc, p, 3); SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(br); DeleteObject(pn2); }
        }
        else {   /* 같은 줄 · 위로 되돌아감: 오른쪽 가장자리로 */
            int rx = W - S(14) + (e % 3) * S(3), y1 = a->y + a->h / 2 + y0, y2 = b->y + b->h / 2 + y0;
            line(dc, a->x + a->w, y1, rx, y1, c, st, wd); line(dc, rx, y1, rx, y2, c, st, wd); line(dc, rx, y2, b->x + b->w + S(5), y2, c, st, wd); arrowHead(dc, b->x + b->w + 1, y2, 1, c);
        }
    }
    int heads[2] = {0, 0};
    for (int i = 0; i < NN; i++) {   /* 칸 머리: 그 칸의 첫 상자 (가장 위 · 왼쪽) 위에 */
        Node *n = &N[i]; if (n->depth >= 0 || n->y < -1000) continue; int s2 = n->depth == -2 ? 0 : 1;
        if (!heads[s2] || n->y < N[heads[s2] - 1].y) heads[s2] = i + 1; }
    for (int s2 = 0; s2 < 2; s2++) if (heads[s2]) { int y = N[heads[s2] - 1].y + y0; const wchar_t *t = s2 ? T(L"LONE") : T(L"LIBS");
        HGDIOBJ o = SelectObject(dc, FS); SIZE z; GetTextExtentPoint32W(dc, t, (int)wcslen(t), &z); SelectObject(dc, o);
        text(dc, FS, dm, S(12), y - S(24), W, S(18), t, DT_LEFT | DT_VCENTER | DT_SINGLELINE); line(dc, S(20) + z.cx, y - S(15), W - S(12), y - S(15), ln, PS_SOLID, 1); }
    for (int i = 0; i < NN; i++) {
        Node *n = &N[i]; int y = n->y + y0; if (y > S(6000) || y + n->h < 0) continue;
        int hov = HOV == i, mn = i == MAINN;
        box(dc, n->x, y, n->w, n->h, hov ? mixC(pn, C(JDH_C_ACCENT), 12) : pn, hov || mn ? C(JDH_C_ACCENT) : ln, S(6));
        int lang = langOf(n->name); COLORREF tc = lang == 0 ? (wcsstr(n->name, L".jbl") ? C(JDH_C_TYPE) : C(JDH_C_KEYWORD)) : lang == 2 ? C(JDH_C_STRING) : C(JDH_C_NUMBER);
        { HBRUSH b = CreateSolidBrush(tc); RECT r = {n->x + 1, y + S(8), n->x + S(4), y + n->h - S(8)}; FillRect(dc, &r, b); DeleteObject(b); }
        text(dc, FB, tx, n->x + S(12), y + S(6), n->w - S(18), S(20), n->name, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        wchar_t us[24] = L""; if (n->nuse && O_LIB) _snwprintf(us, 24, L"  Use %d", n->nuse);
        wchar_t info[200]; _snwprintf(info, 200, T(L"INFO"), n->sig[0] ? n->sig : L"", n->sig[0] ? L"  " : L"", n->nlines, us, mn ? L"  main" : L"");
        text(dc, FS, dm, n->x + S(12), y + S(26), n->w - S(18), S(18), info, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}
static void paintView(HDC dc0) {
    RECT r; GetClientRect(VW, &r); int W = r.right, Hh = r.bottom;
    HDC dc = CreateCompatibleDC(dc0); HBITMAP bm = CreateCompatibleBitmap(dc0, W > 0 ? W : 1, Hh > 0 ? Hh : 1); HGDIOBJ ob = SelectObject(dc, bm);
    COLORREF bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM), ln = C(JDH_C_LINE);
    { HBRUSH b = CreateSolidBrush(bg); FillRect(dc, &r, b); DeleteObject(b); }
    int barH = S(64);
    /* 그림 (머리 줄 밑) */
    HRGN clip = CreateRectRgn(0, barH, W, Hh); SelectClipRgn(dc, clip);
    SetViewportOrgEx(dc, 0, barH, NULL);
    if (NOTE[0] && !NN) text(dc, FN, dm, S(16), S(16), W - S(32), S(80), NOTE, DT_LEFT | DT_WORDBREAK);
    else if (MODE == 0) drawCode(dc, W - SBW); else drawProject(dc, W - SBW);
    SetViewportOrgEx(dc, 0, 0, NULL); SelectClipRgn(dc, NULL); DeleteObject(clip);
    {   /* 스크롤 막대 (그림이 넘칠 때만) — 홈을 누르면 그 자리로 · 손잡이를 끌기 */
        RECT tr, th; if (sbRects(&tr, &th)) { HBRUSH b = CreateSolidBrush(mixC(bg, pn, 50)); FillRect(dc, &tr, b); DeleteObject(b);
            box(dc, th.left + S(2), th.top, th.right - th.left - S(4), th.bottom - th.top, SBDRAG >= 0 ? dm : mixC(bg, dm, 55), SBDRAG >= 0 ? dm : mixC(bg, dm, 55), S(6)); } }
    /* 머리 줄: 「코드 | 프로젝트」 + 파일 이름 · 셈 */
    { HBRUSH b = CreateSolidBrush(pn); RECT hr = {0, 0, W, barH}; FillRect(dc, &hr, b); DeleteObject(b); }
    line(dc, 0, barH - 1, W, barH - 1, ln, PS_SOLID, 1);
    int sx = S(10), sw = S(76), sy = S(8), sh = S(24);
    box(dc, sx, sy, sw * 2, sh, bg, ln, S(5));
    box(dc, sx + MODE * sw + S(2), sy + S(2), sw - S(4), sh - S(4), C(JDH_C_ACCENT2), C(JDH_C_ACCENT2), S(4));
    text(dc, FN, MODE == 0 ? tx : dm, sx, sy, sw, sh, T(L"TAB_CODE"), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, FN, MODE == 1 ? tx : dm, sx + sw, sy, sw, sh, T(L"TAB_PROJECT"), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, FS, dm, S(12), S(36), W - S(24), S(22), HEAD, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (MODE == 1 && NN) {   /* 선 모양 = 연결 종류 (작게) */
        int lx = sx + sw * 2 + S(12); if (lx + S(190) < W) {
            line(dc, lx, sy + sh / 2, lx + S(14), sy + sh / 2, mixC(bg, C(JDH_C_STRING), 70), PS_SOLID, 2); text(dc, FS, dm, lx + S(18), sy, S(30), sh, T(L"LEG_VAR"), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            line(dc, lx + S(52), sy + sh / 2, lx + S(66), sy + sh / 2, mixC(bg, dm, 60), PS_DASH, 1); text(dc, FS, dm, lx + S(70), sy, S(44), sh, L"setup", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            line(dc, lx + S(112), sy + sh / 2, lx + S(126), sy + sh / 2, mixC(bg, dm, 60), PS_DOT, 1); text(dc, FS, dm, lx + S(130), sy, S(60), sh, L"import", DT_LEFT | DT_VCENTER | DT_SINGLELINE); }
    }
    if (NOTE[0] && NN) text(dc, FS, dm, S(12), Hh - S(22), W - S(24), S(20), NOTE, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    BitBlt(dc0, 0, 0, W, Hh, dc, 0, 0, SRCCOPY);
    SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc);
}

/* ---------------------------------------------------------------- 다시 짓기 · 입력 */
static void clampTop(void) { RECT r; GetClientRect(VW, &r); int vis = r.bottom - S(64), mx = CONTH - vis; if (mx < 0) mx = 0; if (TOP > mx) TOP = mx; if (TOP < 0) TOP = 0; }
static void rebuild(void) {
    if (!VW) return;
    HDC dc = GetDC(VW); RECT r; GetClientRect(VW, &r);
    HOV = -1;
    optRead();
    if (MODE == 0) { buildCode(); placeCode(dc, r.right - SBW); } else { buildProject(); placeProject(r.right - SBW); }
    ReleaseDC(VW, dc); clampTop(); InvalidateRect(VW, NULL, FALSE);
}
static unsigned long textSum(void) { wchar_t *t = H->text(); if (!t) return 0; unsigned long h = 5381; for (wchar_t *p = t; *p; p++) h = h * 33 + *p; H->free(t); return h ^ (unsigned long)(uintptr_t)H->file(); }
static int hitNode(int x, int y) { y += TOP - S(64);
    if (MODE == 0) for (int i = 0; i < NLIB; i++) if (x >= CHIP[i].left && x < CHIP[i].right && y >= CHIP[i].top && y < CHIP[i].bottom) return -2 - i;   /* Use 이름표 */
    for (int i = 0; i < NN; i++) if (x >= N[i].x && x < N[i].x + N[i].w && y >= N[i].y && y < N[i].y + N[i].h) return i; return -1; }
static void goLine(int ln) {   /* 지금 글에서 그 줄의 처음으로 (도식을 지은 뒤 글이 바뀌었을 수 있어 줄 위치만 다시 셈) */
    wchar_t *t = H->text(); if (!t) return; static wchar_t *L[20000]; splitLines(t, L, 20000); H->free(t);
    if (ln < 0 || !NLINE) return; if (ln >= NLINE) ln = NLINE - 1;
    int p = LSTART[ln];
    /* 그 줄이 편집기 가운데에 오게 바로 옮김 (순간이동) — 먼저 굴리고 고름 (고를 때 줄 번호 칸도 다시 그려짐) */
    HWND ed = H->edit; RECT er; GetClientRect(ed, &er);
    int first = (int)SendMessageW(ed, EM_GETFIRSTVISIBLELINE, 0, 0), want = (int)SendMessageW(ed, EM_EXLINEFROMCHAR, 0, p);
    int i0 = (int)SendMessageW(ed, EM_LINEINDEX, first, 0), i1 = (int)SendMessageW(ed, EM_LINEINDEX, first + 1, 0), lh = 0;
    if (i0 >= 0 && i1 > i0) { POINTL a, b; SendMessageW(ed, EM_POSFROMCHAR, (WPARAM)&a, i0); SendMessageW(ed, EM_POSFROMCHAR, (WPARAM)&b, i1); lh = b.y - a.y; }
    if (lh <= 0) { TEXTMETRICW tm; HDC d = GetDC(ed); HGDIOBJ o = SelectObject(d, (HFONT)SendMessageW(ed, WM_GETFONT, 0, 0)); GetTextMetricsW(d, &tm); SelectObject(d, o); ReleaseDC(ed, d); lh = tm.tmHeight > 0 ? tm.tmHeight : 16; }
    int vis = er.bottom / lh, top = want - vis / 2; if (top < 0) top = 0;
    SendMessageW(ed, EM_LINESCROLL, 0, top - first);
    H->select(p, p); SetFocus(ed);
}
static void libOpenRec(const wchar_t *dir, const wchar_t *id, wchar_t *out, int lvl) {   /* 프로젝트에서 Lib id <id> 인 .jbl 찾기 */
    if (out[0] || lvl > 5) return; wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW(pat, &f); if (h == INVALID_HANDLE_VALUE) return;
    do { if (f.cFileName[0] == L'.') continue; wchar_t full[MAX_PATH]; _snwprintf(full, MAX_PATH, L"%ls\\%ls", dir, f.cFileName); full[MAX_PATH - 1] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (_wcsicmp(f.cFileName, L"build") && _wcsicmp(f.cFileName, L"node_modules")) libOpenRec(full, id, out, lvl + 1); continue; }
        size_t L = wcslen(f.cFileName); if (L < 4 || _wcsicmp(f.cFileName + L - 4, L".jbl")) continue;
        wchar_t *t = readW(full); if (!t) continue; static wchar_t *Ls[20000]; int n = splitLines(t, Ls, 20000); static wchar_t c[1024];
        for (int k = 0; k < n && !out[0]; k++) { codeOnly(Ls[k], c, 1024, 0); const wchar_t *p = skipWs(c); if (!startsW(p, L"Lib")) continue; p = skipWs(p + 3); if (!startsW(p, L"id")) continue; p = skipWs(p + 2);
            size_t m = wcslen(id); if (!wcsncmp(p, id, m) && !isId(p[m])) wcscpy(out, full); }
        free(t);
    } while (!out[0] && FindNextFileW(h, &f));
    FindClose(h);
}
static void libOpen(int i) {   /* Use 이름표 → 그 라이브러리 파일 (프로젝트 안의 .jbl · Use c / python 의 파일) · 내장 라이브러리는 상태 줄에 알림 */
    const wchar_t *pr = H->project(); if (!pr[0]) return; wchar_t out[MAX_PATH] = L"";
    if (LIBP[i][0]) { wchar_t t[MAX_PATH]; _snwprintf(t, MAX_PATH, L"%ls\\%ls", pr, LIBP[i]); t[MAX_PATH - 1] = 0; for (wchar_t *q = t; *q; q++) if (*q == L'/') *q = L'\\'; GetFullPathNameW(t, MAX_PATH, out, NULL); }
    else libOpenRec(pr, LIBS[i], out, 0);
    if (out[0] && GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES) H->open(out);
    else { wchar_t m[160]; _snwprintf(m, 160, T(L"BUILTIN"), LIBS[i]); H->status(m); }
}
static LRESULT CALLBACK ViewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); paintView(dc); EndPaint(h, &ps); return 0; }
    case WM_SIZE: rebuild(); return 0;
    case WM_MOUSEWHEEL: TOP -= GET_WHEEL_DELTA_WPARAM(wp) * S(60) / WHEEL_DELTA; clampTop(); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_MOUSEMOVE: { int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (SBDRAG >= 0) { RECT tr, th; if (sbRects(&tr, &th)) { int span = (tr.bottom - tr.top) - (th.bottom - th.top), vis = tr.bottom - tr.top; if (span > 0) { TOP = SBDRAG + (int)((long long)(y - SBY0) * (CONTH - vis) / span); clampTop(); InvalidateRect(h, NULL, FALSE); } } return 0; }
        int k = y >= S(64) ? hitNode(x, y) : -1;
        if (k != HOV) { HOV = k; InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); return 0; }
    case WM_MOUSELEAVE: if (HOV >= 0) { HOV = -1; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_SETCURSOR: { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); if (p.y >= S(64) && hitNode(p.x, p.y) != -1) { SetCursor(LoadCursor(NULL, IDC_HAND)); return TRUE; } break; }
    case WM_LBUTTONDOWN: { int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        SetFocus(h);
        if (y >= S(8) && y < S(32) && x >= S(10) && x < S(10) + S(152)) { int m = x < S(10) + S(76) ? 0 : 1; if (m != MODE) { MODE = m; TOP = 0; rebuild(); } return 0; }
        if (y < S(64)) return 0;
        { RECT tr, th; if (sbRects(&tr, &th) && x >= tr.left) {   /* 스크롤 막대: 손잡이 = 끌기 · 홈 = 누른 자리가 손잡이 가운데가 되게 바로 */
            if (y < th.top || y >= th.bottom) { int vis = tr.bottom - tr.top, tl = th.bottom - th.top, span = vis - tl; if (span > 0) TOP = (int)((long long)(y - tr.top - tl / 2) * (CONTH - vis) / span); clampTop(); }
            SBDRAG = TOP; SBY0 = y; SetCapture(h); InvalidateRect(h, NULL, FALSE); return 0; } }
        int k = hitNode(x, y); if (k <= -2) { libOpen(-2 - k); return 0; } if (k < 0) return 0;
        if (MODE == 1) { H->open(N[k].path); return 0; }
        /* 코드: 카드 안의 줄을 누르면 그 줄 · 머리면 카드 첫 줄 */
        int yy = y + TOP - S(64), ln = N[k].line, ry = N[k].y + S(28) + (N[k].sig[0] ? S(18) : 0) + (N[k].nrow ? S(4) : 0);
        if (yy >= ry) { int r = (yy - ry) / S(19); if (r >= 0 && r < N[k].nrow) ln = R[N[k].row0 + r].line; }
        goLine(ln); return 0; }
    case WM_LBUTTONUP: if (SBDRAG >= 0) { SBDRAG = -1; ReleaseCapture(); InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_CAPTURECHANGED: if (SBDRAG >= 0) { SBDRAG = -1; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_KEYDOWN: if (wp == VK_HOME) TOP = 0; else if (wp == VK_END) TOP = CONTH; else if (wp == VK_PRIOR) TOP -= S(300); else if (wp == VK_NEXT) TOP += S(300); else if (wp == VK_F5) { rebuild(); return 0; } else break; clampTop(); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_TIMER:   /* 고친 뒤 0.7 초 쉬면 다시 그림 (코드 보기 · 펼쳐져 있을 때만) */
        if (MODE != 0 || !IsWindowVisible(h)) return 0;
        { unsigned long s = textSum(); if (s != LASTSUM) { LASTSUM = s; LASTEDIT = GetTickCount(); DIRTY = 1; } else if (DIRTY && GetTickCount() - LASTEDIT >= 700) { DIRTY = 0; rebuild(); } }
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static LRESULT CALLBACK SideProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {   /* 사이드바 창: 크기를 안의 그림 창에 맞춤 */
    if (msg == WM_SIZE && VW) { MoveWindow(VW, 0, 0, LOWORD(lp), HIWORD(lp), TRUE); return 0; }
    if (msg == WM_SHOWWINDOW && wp && VW) { LASTSUM = textSum(); rebuild(); }
    return CallWindowProcW(OLDSIDE, h, msg, wp, lp);
}
static void onEvent(int ev, const wchar_t *arg, void *ud) {
    (void)ud;
    if (ev == JDH_EV_THEME) { InvalidateRect(VW, NULL, FALSE); return; }
    if (ev == JDH_EV_OPTION) { if (!wcsncmp(arg, L"styler.", 7)) rebuild(); return; }
    if (!SIDE || !H->sideShown(SIDE)) return;
    if (ev == JDH_EV_TAB || ev == JDH_EV_OPEN) { if (MODE == 0) { TOP = 0; LASTSUM = textSum(); rebuild(); } else InvalidateRect(VW, NULL, FALSE); }
    else if (ev == JDH_EV_SAVE || ev == JDH_EV_PROJECT) { if (ev == JDH_EV_PROJECT) TOP = 0; rebuild(); }
}
static void toggle(void *ud) { (void)ud; if (SIDE) H->sideOn(SIDE, !H->sideShown(SIDE)); }

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (h->api < 2 || !h->side) { if (h->log) h->log(T(L"NO_SIDE")); return 0; }
    H = h;
    { HDC d = GetDC(NULL); DPI = GetDeviceCaps(d, LOGPIXELSY); ReleaseDC(NULL, d); if (DPI < 96) DPI = 96; }
    FN = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FB = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FS = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FC = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
    SIDE = h->side(L"Styler", L"▤"); if (!SIDE) return 0;   /* ▤ */
    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = ViewProc; wc.hInstance = GetModuleHandleW(NULL); wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"JBStylerView"; wc.style = CS_DBLCLKS; RegisterClassExW(&wc);
    VW = CreateWindowExW(0, L"JBStylerView", L"", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, SIDE, NULL, wc.hInstance, NULL);
    OLDSIDE = (WNDPROC)SetWindowLongPtrW(SIDE, GWLP_WNDPROC, (LONG_PTR)SideProc);
    { RECT r; GetClientRect(SIDE, &r); MoveWindow(VW, 0, 0, r.right, r.bottom, TRUE); }
    SetTimer(VW, 1, 250, NULL);
    h->command(T(L"MENU"), L"Ctrl+Shift+Y", toggle, NULL);
    if (h->option) {   /* 설정 창 「표시」 탭 → 「플러그인」 */
        h->option(L"styler.flow", T(L"OPT_FLOW"), 1);
        h->option(L"styler.calls", T(L"OPT_CALLS"), 1);
        h->option(L"styler.vars", T(L"OPT_VARS"), 1);
        h->option(L"styler.libs", T(L"OPT_LIBS"), 1);
        h->option(L"styler.lone", T(L"OPT_LONE"), 1);
        h->option(L"styler.sig", T(L"OPT_SIG"), 1);
        optRead();
    }
    h->on(onEvent, NULL);
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) { DeleteObject(FN); DeleteObject(FB); DeleteObject(FS); DeleteObject(FC); }
