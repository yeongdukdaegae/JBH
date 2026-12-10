/* Styler — 코드 · 프로젝트 도식 (JawBreaker Dev. 플러그인 · API II + 오른쪽 사이드바)
 *
 *   오른쪽 도구 창 줄의 아이콘을 누르면 편집기 오른쪽에 펼쳐짐 · 다시 누르거나 머리의 — 로 접음 · Ctrl+Shift+Y
 *   「코드」     지금 탭의 파일: run / func (C · JS · Python 은 함수 · 클래스) 를 카드로 · 안의 if / loop 갈래를 들여 써서 · 서로 부르는 것은 오른쪽 줄로 이음
 *   「프로젝트」 프로젝트의 코드 파일과 그 사이의 연결 (Use · use · setup · deBug · sendto · extends — jaw. 없이도 · Use c / python 의 파일 · #include · import)
 *                main 에서 몇 단계인지로 줄을 나눔 · 아무것도 잇지 않은 파일은 맨 아래에 따로
 *                변수를 퍼오는 연결 (obj.id.변수 · jaw.extends) 은 다른 색 화살표 · 라이브러리 (Use) 는 화살표 없이 아래 「라이브러리」 칸에
 *   카드 · 줄을 누르면 그 자리가 편집기 가운데로 · 파일 상자를 누르면 그 파일을 엶 · Use 이름표를 누르면 그 라이브러리 파일 · 휠 · 오른쪽 스크롤 막대 (누르면 그 자리 · 끌기)
 *   설정 창 「표시」 탭의 「플러그인」 줄 = 무엇을 보일지 · 사이드바 머리의 □ = 전체화면 (편집기 · 디버그 로그 자리까지)
 *   머리 줄 오른쪽 구석 「표시」 = 검색 (이름이 맞는 노드만) · 체크를 풀어 숨기기 (이번 실행 동안만) · 「모두 보이기」
 *   마우스를 올리면 그 노드와 이어진 노드도 강조 · 라이브러리를 우클릭하면 그걸 쓰는 것만 강조 (다시 우클릭하면 풂)
 *   묶음 (0.9.5a · 사용자): 코드에 //styler.group = 이름 (파이썬 # styler.group = 이름) 이 있으면 같은 이름끼리 사각형으로 둘러 보임
 *                코드 보기 = 그 run · func 안 (또는 바로 윗줄) · 프로젝트 보기 = 그 파일 어디든 · 같은 묶음은 붙여 놓음
 *   프로젝트 보기는 main 을 가운데에 두고 사방으로 뻗음 (단계 = 고리 · 부모 쪽으로) · 라이브러리 · 연결 없음은 그 아래 줄
 *   휠 = 위아래 · Shift+휠 = 좌우 · Ctrl+휠 (또는 + −) = 확대 · 축소 (마우스 자리 기준) · 빈 곳을 끌면 움직임 · 머리의 「100%」 / Home = main 으로 되돌림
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
#include <math.h>

static const JdhHost *H;
static const wchar_t *T(const wchar_t *key) { return jdhTr(H, L"styler", key, key); }   /* 보이는 글 = lang\<언어>.json (0.9.5) */
static HWND SIDE, VW;
static WNDPROC OLDSIDE;
static HFONT FN, FB, FC, FS;
static int DPI = 96, MODE, TOP, CONTH, HOV = -1, SBDRAG = -1, SBY0;   /* SBDRAG = 끌기 시작 때의 TOP (-1 = 끌지 않음) */   /* MODE 0 = 코드 · 1 = 프로젝트 · TOP = 스크롤 · CONTH = 그림 높이 */
static unsigned long LASTSUM; static DWORD LASTEDIT; static int DIRTY;
static int LEFT, CONTW, LAYW, SBDRAGH = -1, SBX0, PAN, PANX, PANY, PANL, PANT, CENTER = 1;   /* 0.9.5a: 좌우 스크롤 · 그림 폭 · 끌어 움직이기 · CENTER = 다음에 지을 때 main 으로 */
static float Z = 1.0f, VIS0, VIS1;   /* 확대 배율 · 그릴 때 보이는 그림 y 범위 (그림 좌표) */
static RECT ZBTN; static int SRCHL;                    /* 머리의 「100%」 */
static int S(int v) { return MulDiv(v, DPI, 96); }
#define SBW S(10)   /* 오른쪽 스크롤 막대 폭 */
/* 표시 설정 (설정 창 「표시」 탭 · host->option) */
static int O_FLOW = 1, O_CALL = 1, O_VAR = 1, O_LIB = 1, O_LONE = 1, O_SIG = 1;
static int opt(const wchar_t *k) { return H->optGet ? H->optGet(k) : 1; }
static void optRead(void) { if (!H->optGet) return; O_FLOW = opt(L"styler.flow"); O_CALL = opt(L"styler.calls"); O_VAR = opt(L"styler.vars"); O_LIB = opt(L"styler.libs"); O_LONE = opt(L"styler.lone"); O_SIG = opt(L"styler.sig"); }

/* ---------------------------------------------------------------- 그림 재료 */
enum { K_RUN, K_FUNC, K_CLASS, K_FILE };
typedef struct { wchar_t txt[96]; int line, depth, kind, tgt, ext; RECT xr; } Row;   /* ext = 바깥 파일 (setup · deBug · sendto · extends "파일") 의 EXTP 번호 · 없으면 -1 · xr = 코드 안 경로 (밑줄) 자리 (그림 좌표) */   /* tgt = goTo 가 가는 줄 (같은 카드의 줄 번호 · 없으면 -1) */            /* 카드 안의 한 줄 (if · loop · else …) */
typedef struct {
    int kind, line, end, nrow, row0; wchar_t name[64], sig[160];
    int x, y, w, h, lane;                                                   /* 그린 자리 */
    wchar_t path[MAX_PATH]; int depth, nin, nout, nfn, nlines, nuse, lib;              /* 프로젝트 상자 */
    wchar_t grp[32];                                                        /* //styler.group = 이름 (0.9.5a) */
} Node;
typedef struct { int a, b, kind; } Edge;                                  /* kind 0 = Use · 1 = setup · deBug · 2 = include · import · 3 = 부름 · 4 = 변수 퍼옴 (obj.id.변수 · extends) */
#define MAXN 400
#define MAXR 3000
#define MAXE 1200
static Node *N; static int NN;   /* (0.10.1) N · R · ALL = 처음 그릴 때 잡음 (전에는 정적 2.6 MB 가 Styler 를 켜기만 해도 개인 메모리로 잡힘) */
static Row *R; static int NR;
static Edge E[MAXE]; static int NE;
static wchar_t LIBS[24][48], LIBP[24][MAX_PATH]; static int NLIB; static RECT CHIP[24];   /* 코드: Use 한 라이브러리 (LIBP = Use "경로" 의 경로) · 이름표 자리 */
static wchar_t HEAD[160], NOTE[200];
#define MAXX 64
static wchar_t EXTP[MAXX][MAX_PATH], EXTN[MAXX][64]; static int NEXT_;   /* 코드: 바깥 파일로 가는 줄 (setup("x.jb") …) → 그 파일의 전체 경로 · 보일 이름 */
static int LSTART[20000], NLINE;                                          /* 줄 → 글자 위치 (누르면 그 줄로) */
static wchar_t LIBA[24][48];                                              /* 코드: Use … call 별칭 (우클릭 강조) */
typedef struct { int a, b; } UEdge; static UEdge UE[MAXE]; static int NUE;  /* 프로젝트: Use 연결 (화살표는 안 그림 · 우클릭 강조에만) */
/* 표시 설정 (머리 줄 오른쪽 구석 「표시」 · 0.9.5a · 사용자): 검색 = 이름이 맞는 노드만 · 체크를 풀면 숨김 (이번 실행 동안만) · 라이브러리 우클릭 = 그걸 쓰는 것만 강조 */
static wchar_t FILTER[64];
static wchar_t *HID[2][256]; static int NHID[2];
typedef struct { wchar_t key[MAX_PATH], label[160]; int hidden; } AllItem; static AllItem *ALL; static int NALL;
static void stEnsure(void) { if (!N) N = calloc(MAXN, sizeof *N); if (!R) R = calloc(MAXR, sizeof *R); if (!ALL) ALL = calloc(MAXN, sizeof *ALL); }   /* 지금 보기의 모든 노드 (숨긴 것도) */
static wchar_t LIBHL[MAX_PATH]; static int LIBHLM = -1, HLON; static unsigned char HLN[MAXN];   /* 강조할 라이브러리 (프로젝트 = 경로 · 코드 = 별칭) · HLN = 1 쓰는 노드 · 2 그 라이브러리 */
static HWND OPTW, OPTE, OPTL, OPTB; static RECT OPTBTN; static HBRUSH OPTBR;
static wchar_t FOC[2][MAX_PATH];   /* 노드 우클릭 = 그 노드와 이어진 노드 밖은 투명도 0.8 (위치 그대로 · 0.10.1 · 보기마다 · 키 = ALL.key) */
static wchar_t *NKEY[MAXN];   /* 보이는 노드 → ALL 키 */
static HWND SRCH; static WNDPROC OLDSRCH; static int FIND = -1; static HBRUSH SRCHBR;   /* 머리 줄 검색 창 · 찾은 노드 */
static unsigned char REL[MAXN];   /* 마우스를 올린 노드와 이어진 노드 (연결 · Use) */

static int nodeAdd(int kind, int line, const wchar_t *name, const wchar_t *sig) {
    if (NN >= MAXN) return -1; Node *n = &N[NN]; memset(n, 0, sizeof *n);
    n->kind = kind; n->line = line; n->end = line; n->row0 = NR;
    wcsncpy(n->name, name, 63); if (sig) wcsncpy(n->sig, sig, 159);
    return NN++;
}
static void rowAdd(int node, int line, int depth, const wchar_t *t) {
    if (!O_FLOW) return;
    if (node < 0 || NR >= MAXR || N[node].nrow >= 40) return;
    Row *r = &R[NR++]; r->line = line; r->depth = depth; r->tgt = -1; r->kind = 0; r->ext = -1; SetRectEmpty(&r->xr); wcsncpy(r->txt, t, 95); r->txt[95] = 0; N[node].nrow++;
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
        int gl = callAt(p, L"goTo") || callAt(p, L"label") || callAt(p, L"setup") || callAt(p, L"deBug") || callAt(p, L"extends") || callAt(p, L"sendto");   /* goTo(줄 · "라벨") · label("라벨") · setup("파일") … — 별칭 없이 써도 */
        for (int i = 0; JW[i] || gl; i++) if (gl || wcsstr(p, JW[i])) { trimTo(o, p, 90); size_t L = wcslen(o); if (L && o[L - 1] == L';') o[L - 1] = 0; return 1; }
    }
    return 0;
}
static int groupAt(const wchar_t *s, wchar_t *o) {   /* //styler.group = 이름 · # styler.group = 이름 (0.9.5a) */
    const wchar_t *g = wcsstr(s, L"styler.group"); if (!g) return 0;
    g = skipWs(g + 12); if (*g != L'=' && *g != L':') return 0; g = skipWs(g + 1);
    int m = 0; while ((isId(g[m]) || g[m] == L'-' || g[m] == L'.') && m < 31) { o[m] = g[m]; m++; } o[m] = 0; return m > 0;
}
static int indentOf(const wchar_t *s) { int n = 0; for (; *s == L' ' || *s == L'\t'; s++) n += *s == L'\t' ? 4 : 1; return n; }

static void buildCode(void) {
    stEnsure();
    NN = NR = NE = NLIB = NUE = NEXT_ = 0; HEAD[0] = NOTE[0] = 0;
    const wchar_t *path = H->file(); int lang = langOf(path);
    if (!path[0]) { wcscpy(NOTE, T(L"NO_TAB")); return; }
    { const wchar_t *b = wcsrchr(path, L'\\'); wcsncpy(HEAD, b ? b + 1 : path, 159); }
    if (lang < 0) { wcscpy(NOTE, T(L"NO_KIND")); return; }
    wchar_t *t = H->text(); if (!t) return;
    static wchar_t **L; if (!L) L = malloc(20000 * sizeof *L); int n = splitLines(t, L, 20000);
    static wchar_t c[1024], name[64], sig[160], fl[96];
    int cur = -1, depth = 0, bodyDepth = 0, pyInd = -1, blockCom = 0;
    static unsigned char GT[20000]; memset(GT, 0, n);   /* goTo(숫자) 가 가리키는 줄 — 흐름 줄이 아니어도 카드에 보임 (화살표 끝) */
    if (lang == 0) for (int i = 0; i < n; i++) { codeOnly(L[i], c, 1024, 0); const wchar_t *g = callAt(c, L"goTo"); if (g) { g = skipWs(g + 1); int v = 0; if (iswdigit(*g)) { while (iswdigit(*g)) v = v * 10 + (*g++ - L'0'); if (v >= 1 && v <= n) GT[v - 1] = 1; } } }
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
            if (k) { wcscpy(LIBS[NLIB], lb); LIBA[NLIB][0] = 0;
                const wchar_t *cl = wcsstr(c, L" call "); if (cl) { cl = skipWs(cl + 6); int m = 0; while (isId(cl[m]) && m < 47) { LIBA[NLIB][m] = cl[m]; m++; } LIBA[NLIB][m] = 0; }
                NLIB++; }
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
        else if (lang == 0 && GT[i]) { static wchar_t cs[1024]; KEEPSTR = 1; codeOnly(s, cs, 1024, 0); KEEPSTR = 0; trimTo(fl, skipWs(cs), 90); size_t L2 = wcslen(fl); if (L2 && fl[L2 - 1] == L';') fl[L2 - 1] = 0; rowAdd(cur, i, (lead ? d0 - 1 : d0) - 1 < 0 ? 0 : (lead ? d0 - 1 : d0) - 1, fl); }
        depth += opens - closes; N[cur].end = i;
        if (depth <= 0 && (opens || closes)) { if (N[cur].kind == K_CLASS) {} cur = -1; }
    }
    if (cur >= 0) N[cur].end = n - 1;
    /* goTo 화살표: goTo(줄) · goTo("라벨") → 같은 카드 안의 그 줄 (goTo 는 지금 블록 · 바깥 블록으로만 감) */
    for (int a = 0; a < NN && lang == 0; a++) for (int k = 0; k < N[a].nrow; k++) {
        Row *r = &R[N[a].row0 + k]; const wchar_t *g = callAt(r->txt, L"goTo"); if (!g) continue; g = skipWs(g + 1); r->kind = 1; int to = -1;
        if (iswdigit(*g)) { int v = 0; while (iswdigit(*g)) v = v * 10 + (*g++ - L'0'); to = v - 1; }
        else if (*g == L'"') { wchar_t nm[64]; int m = 0; g++; while (*g && *g != L'"' && m < 63) nm[m++] = *g++; nm[m] = 0;
            for (int j = 0; j < N[a].nrow && to < 0; j++) { const wchar_t *lb = callAt(R[N[a].row0 + j].txt, L"label"); if (lb) { lb = skipWs(lb + 1); if (*lb == L'"' && !wcsncmp(lb + 1, nm, m) && lb[1 + m] == L'"') to = R[N[a].row0 + j].line; } } }
        for (int j = 0; j < N[a].nrow; j++) if (to >= 0 && R[N[a].row0 + j].line == to && j != k) { r->tgt = j; R[N[a].row0 + j].kind = 2; break; }
    }
    /* 바깥 파일 화살표 (사용자): setup("x.jb") · deBug · sendto · extends "파일" 줄 → 코드 안 경로에 밑줄 · 줄 끝에서 카드 오른쪽 밖으로 · 경로를 누르면 그 파일을 엶 (프로젝트 폴더 기준 · 없으면 지금 파일의 폴더 기준) */
    if (lang == 0) { const wchar_t *pr = H->project(); wchar_t dir[MAX_PATH]; wcsncpy(dir, path, MAX_PATH - 1); dir[MAX_PATH - 1] = 0; { wchar_t *b = wcsrchr(dir, L'\\'); if (b) *b = 0; }
        static const wchar_t *XW[] = {L"setup", L"deBug", L"sendto", L"extends", NULL};
        for (int i = 0; i < NR && NEXT_ < MAXX; i++) { Row *r = &R[i]; if (r->kind == 1) continue;
            for (int w = 0; XW[w]; w++) { const wchar_t *at = callAt(r->txt, XW[w]); wchar_t q[MAX_PATH]; if (!at || !quoted(at, q, MAX_PATH) || !q[0]) continue;
                for (wchar_t *z = q; *z; z++) if (*z == L'/') *z = L'\\';
                wchar_t full[MAX_PATH] = L"", t2[MAX_PATH]; const wchar_t *base[2] = {pr, dir};
                for (int bi = 0; bi < 2 && !full[0]; bi++) { if (!base[bi] || !base[bi][0]) continue; _snwprintf(t2, MAX_PATH, L"%ls\\%ls", base[bi], q); t2[MAX_PATH - 1] = 0;
                    if (!wcsrchr(q, L'.')) wcsncat(t2, L".jb", MAX_PATH - 1 - wcslen(t2));
                    wchar_t g[MAX_PATH]; if (GetFullPathNameW(t2, MAX_PATH, g, NULL) && GetFileAttributesW(g) != INVALID_FILE_ATTRIBUTES) wcscpy(full, g); }
                int e = NEXT_++; wcscpy(EXTP[e], full); { const wchar_t *bn = wcsrchr(q, L'\\'); wcsncpy(EXTN[e], bn ? bn + 1 : q, 63); EXTN[e][63] = 0; }
                r->ext = e; if (!r->kind) r->kind = 3; break; }
        }
    }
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
    for (int a = 0; a < NN; a++) {   /* 묶음: 카드 안 · 아니면 바로 윗줄 (다른 카드 밖일 때) */
        for (int i = N[a].line; i <= N[a].end && i < n && !N[a].grp[0]; i++) groupAt(L[i], N[a].grp);
        if (!N[a].grp[0] && N[a].line > 0 && (a == 0 || N[a - 1].end < N[a].line - 1)) groupAt(L[N[a].line - 1], N[a].grp);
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
    stEnsure();
    NN = NR = NE = NLIB = NUE = 0; HEAD[0] = NOTE[0] = 0;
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
        static wchar_t **L; if (!L) L = malloc(20000 * sizeof *L); int n = splitLines(t, L, 20000); N[i].nlines = n;
        for (int k = 0; k < n; k++) {
            if (!N[i].grp[0]) groupAt(L[k], N[i].grp);   /* 묶음 (0.9.5a) */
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
        static wchar_t **L; if (!L) L = malloc(20000 * sizeof *L); int n = splitLines(t, L, 20000);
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
    for (int e = 0; e < NE; e++) if (E[e].kind == 0) { N[E[e].b].lib = 1; N[E[e].a].nuse++; if (NUE < MAXE) { UE[NUE].a = E[e].a; UE[NUE].b = E[e].b; NUE++; } }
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
    static char done[MAXN]; memset(done, 0, sizeof done);
    for (int i0 = 0; i0 < NN; i0++) for (int i = i0; i < NN; i++) {   /* 같은 묶음은 처음 나온 자리에 이어 붙임 (0.9.5a) */
        if (done[i] || (i != i0 && (!N[i0].grp[0] || wcscmp(N[i].grp, N[i0].grp)))) continue;
        int gs = N[i].grp[0] && i == i0;
        Node *n = &N[i]; done[i] = 1; if (gs) y += S(20);   /* 묶음 이름 자리 */
        n->x = x; n->y = y; n->w = w;
        int hh = S(30) + (n->sig[0] ? S(18) : 0) + n->nrow * S(19) + (n->nrow ? S(6) : 0);
        n->h = hh; y += hh + S(12);
        int last = 1; if (N[i0].grp[0]) for (int j = i + 1; j < NN; j++) if (!done[j] && !wcscmp(N[j].grp, N[i0].grp)) { last = 0; break; }
        if (N[i0].grp[0] && last) y += S(12);
    }
    LAYW = W; CONTW = W; CONTH = y + S(10);
}
static int grpCmp(int a, int b) { int c = wcscmp(N[a].grp, N[b].grp); if (c) return c; return _wcsicmp(N[a].name, N[b].name); }
static void placeProject(int W) {   /* 0.9.5a (사용자): main 을 가운데에 두고 사방으로 · 단계 = 고리 · 자식은 부모 쪽 부채꼴 안 · 같은 묶음은 이웃으로 */
    (void)W; MAINN = N[0].lane;
    int bw = S(150), bh = S(52), gap = S(14);
    static int par[MAXN], wt[MAXN], ord[MAXN]; static double a0[MAXN], a1[MAXN], cx[MAXN], cy[MAXN];
    for (int i = 0; i < NN; i++) { N[i].y = -100000; N[i].x = 0; N[i].w = bw; N[i].h = bh; par[i] = -2; wt[i] = 0; }
    int maxD = 0; for (int i = 0; i < NN; i++) if (N[i].depth > maxD) maxD = N[i].depth;
    int ctr = MAINN >= 0 && MAINN < NN && N[MAINN].depth >= 0 ? MAINN : -1;   /* 가운데 (main · 없으면 빈 가운데) */
    for (int i = 0; i < NN; i++) {   /* 부모 = 한 단계 위에서 이 파일을 부르는 것 (없으면 더 위 · 가운데) */
        if (N[i].depth < 0 || i == ctr) continue; int best = -1, bd = -1;
        for (int e = 0; e < NE; e++) if (E[e].b == i) { int q = E[e].a; if (q == i || N[q].depth < 0 || N[q].depth >= N[i].depth) continue; if (N[q].depth > bd || (N[q].depth == bd && q == ctr)) { bd = N[q].depth; best = q; } }
        par[i] = best >= 0 ? best : ctr;   /* -1 = 빈 가운데 */
    }
    if (ctr >= 0) par[ctr] = -3;
    /* 무게 = 잎 수 (깊은 것부터) */
    for (int d = maxD; d >= 0; d--) for (int i = 0; i < NN; i++) if (N[i].depth == d && par[i] != -2) { if (!wt[i]) wt[i] = 1; if (par[i] >= 0) wt[par[i]] += wt[i]; }
    /* 고리 반지름 (0.9.6a · 너무 멀리 퍼지던 것): 한 단계씩만 띄우고, 그 단계의 상자 수가 한 바퀴에 들어갈 만큼만 키움 */
    static int perD[64]; memset(perD, 0, sizeof perD); for (int i = 0; i < NN; i++) if (N[i].depth >= 1 && par[i] != -2) perD[N[i].depth < 63 ? N[i].depth : 63]++;
    static double rad[64]; rad[0] = 0;
    for (int d = 1; d < 64; d++) { double need = perD[d] * (double)((bw + bh) / 2 + gap) / (6.2832 * 0.83), r = rad[d - 1] + S(175); if (r < need) r = need; rad[d] = r; }
    /* 부모 차례로 (얕은 것부터) 자식에게 부채꼴을 나눠 줌 */
    for (int pass = -1; pass <= maxD; pass++) {
        for (int pi = -1; pi < NN; pi++) {
            int pnode = pass < 0 ? -1 : pi; if (pass < 0 && pi != -1) continue; if (pass >= 0 && (pi < 0 || N[pi].depth != pass || par[pi] == -2)) continue;
            double s0, s1; int want = pnode;
            if (pnode < 0) { if (ctr >= 0) continue; s0 = -1.5708; s1 = s0 + 6.2832; } else { s0 = a0[pnode]; s1 = a1[pnode]; }
            int nk = 0, tw = 0; for (int i = 0; i < NN; i++) if (par[i] == want && i != ctr && N[i].depth >= 0) { ord[nk++] = i; tw += wt[i]; }
            if (!nk) continue;
            for (int x = 1; x < nk; x++) for (int y = x; y > 0 && grpCmp(ord[y - 1], ord[y]) > 0; y--) { int t = ord[y]; ord[y] = ord[y - 1]; ord[y - 1] = t; }
            double at = s0;
            for (int k = 0; k < nk; k++) { int i = ord[k]; double span = (s1 - s0) * wt[i] / (tw ? tw : 1);
                a0[i] = at; a1[i] = at + span; at += span;
                int d = N[i].depth < 63 ? N[i].depth : 63; if (d < 1) d = 1; double m = (a0[i] + a1[i]) / 2;
                cx[i] = rad[d] * cos(m); cy[i] = rad[d] * sin(m) * 0.62; }   /* 상자가 옆으로 길어 위아래는 조금 좁게 */
        }
    }
    /* 격자에 맞춤 (0.9.6a): 칸 = 상자 + 틈 · 가운데부터 얕은 단계 차례로 바라는 자리에서 가장 가까운 빈 칸 (겹치지 않고 촘촘히) */
    { int cw = bw + gap, chh = bh + gap * 2, nk = 0; static int gx[MAXN], gy[MAXN];
      for (int d = 0; d <= maxD; d++) for (int i = 0; i < NN; i++) if (N[i].depth == d && par[i] != -2) ord[nk++] = i;
      static int PX[MAXN], PY[MAXN], PS[MAXN]; for (int i = 0; i < NN; i++) PS[i] = 0;
      for (int k = 0; k < nk; k++) { int i = ord[k]; double tx = 0, ty = 0;
          /* (0.10.1 · 사용자: 「오른쪽 끝으로 가려는 것 없애고 일정 간격만 두고 모여 있게」) 바라는 자리 = 부모 칸 바로 옆 (부채꼴 방향으로 한 칸) — 고리 반지름으로 멀리 보내지 않음 */
          if (i != ctr) { double m = (a0[i] + a1[i]) / 2; int q = par[i]; double bx0 = q >= 0 && PS[q] ? PX[q] : 0, by0 = q >= 0 && PS[q] ? PY[q] : 0;
              tx = bx0 + cos(m) * 1.0; ty = by0 + sin(m) * 1.0; }
          int bx = (int)floor(tx + 0.5), by = (int)floor(ty + 0.5), fx = bx, fy = by; double bd = 1e18;
          for (int r = 0; r < 64 && bd > (r - 1) * (double)(r - 1); r++)
              for (int yy = by - r; yy <= by + r; yy++) for (int xx = bx - r; xx <= bx + r; xx++) {
                  if (abs(xx - bx) != r && abs(yy - by) != r) continue; int used = 0; for (int q = 0; q < k; q++) if (gx[q] == xx && gy[q] == yy) { used = 1; break; } if (used) continue;
                  double ddx = (xx - tx) * cw / (double)chh, ddy = yy - ty, dd = ddx * ddx + ddy * ddy; if (dd < bd) { bd = dd; fx = xx; fy = yy; } }
          gx[k] = fx; gy[k] = fy; PX[i] = fx; PY[i] = fy; PS[i] = 1; N[i].x = fx * cw - bw / 2; N[i].y = fy * chh - bh / 2; }
      /* (0.10.1 · 사용자: 멀리 떨어진 상자로 화면을 가로지르는 긴 줄) 다듬기: 부모만이 아니라 이어진 모든 상자 (부르기 · setup · 변수 …) 와의 거리 합이 줄면
         그 이웃들 가운데에 가장 가까운 빈 칸으로 옮김 — 몇 번 되풀이 · main 은 그대로 */
      for (int it = 0; it < 6; it++) { int moved = 0;
          for (int k = 0; k < nk; k++) { int i = ord[k]; if (i == ctr) continue; double sx = 0, sy = 0; int nn = 0;
              for (int e = 0; e < NE; e++) { int o = E[e].a == i ? E[e].b : E[e].b == i ? E[e].a : -1; if (o < 0 || o == i || !PS[o]) continue; sx += PX[o]; sy += PY[o]; nn++; }
              if (!nn) continue;
              double tx = sx / nn, ty = sy / nn;
              #define EDGESUM(X, Y) ({ double t_ = 0; for (int e = 0; e < NE; e++) { int o = E[e].a == i ? E[e].b : E[e].b == i ? E[e].a : -1; if (o < 0 || o == i || !PS[o]) continue; double ddx = ((X) - PX[o]) * (double)cw / chh, ddy = (Y) - PY[o]; t_ += sqrt(ddx * ddx + ddy * ddy); } t_; })
              double cur = EDGESUM(PX[i], PY[i]);
              int bx = (int)floor(tx + 0.5), by = (int)floor(ty + 0.5), fx = PX[i], fy = PY[i]; double best = cur - 0.5;
              for (int r = 0; r < 12; r++) for (int yy = by - r; yy <= by + r; yy++) for (int xx = bx - r; xx <= bx + r; xx++) {
                  if (abs(xx - bx) != r && abs(yy - by) != r) continue; int used = 0; for (int q = 0; q < nk; q++) if (gx[q] == xx && gy[q] == yy) { used = 1; break; } if (used) continue;
                  double c = EDGESUM(xx, yy); if (c < best) { best = c; fx = xx; fy = yy; } }
              #undef EDGESUM
              if (fx != PX[i] || fy != PY[i]) { gx[k] = fx; gy[k] = fy; PX[i] = fx; PY[i] = fy; moved++; } }
          if (!moved) break; }
      for (int k = 0; k < nk; k++) { int i = ord[k]; N[i].x = PX[i] * cw - bw / 2; N[i].y = PY[i] * chh - bh / 2; } }
    int minX = 0, maxX = 0, maxY = 0, any = 0;
    for (int i = 0; i < NN; i++) if (N[i].y > -50000) { if (!any || N[i].x < minX) minX = N[i].x; if (!any || N[i].x + bw > maxX) maxX = N[i].x + bw; if (!any || N[i].y + bh > maxY) maxY = N[i].y + bh; any = 1; }
    if (!any) { minX = -S(300); maxX = S(300); maxY = 0; }
    /* 라이브러리 · 연결 없음 = 그림 아래 줄 (가운데 맞춤) */
    int y = maxY + S(60), rowW = maxX - minX; if (rowW < S(600)) rowW = S(600);
    int per = (rowW + gap) / (bw + gap); if (per < 1) per = 1;
    for (int pass = 0; pass < 2; pass++) {
        int want = pass ? -1 : -2, cnt = 0; if ((want == -1 && !O_LONE) || (want == -2 && !O_LIB)) continue;
        for (int i = 0; i < NN; i++) if (N[i].depth == want && i != ctr) ord[cnt++] = i; if (!cnt) continue;
        for (int x = 1; x < cnt; x++) for (int q = x; q > 0 && grpCmp(ord[q - 1], ord[q]) > 0; q--) { int t = ord[q]; ord[q] = ord[q - 1]; ord[q - 1] = t; }
        y += S(24);
        for (int k = 0; k < cnt; k++) { int col = k % per; if (k && !col) y += bh + gap;
            int rowN = cnt - (k / per) * per; if (rowN > per) rowN = per; int rw = rowN * bw + (rowN - 1) * gap, sx = (minX + maxX) / 2 - rw / 2;
            Node *n = &N[ord[k]]; n->x = sx + col * (bw + gap); n->y = y; }
        y += bh + S(40);
    }
    /* 왼쪽 위가 (여백, 여백) 이 되게 옮김 */
    int mnx = 1 << 30, mny = 1 << 30, mxx = -(1 << 30), mxy = -(1 << 30);
    for (int i = 0; i < NN; i++) if (N[i].y > -50000) { if (N[i].x < mnx) mnx = N[i].x; if (N[i].y < mny) mny = N[i].y; if (N[i].x + N[i].w > mxx) mxx = N[i].x + N[i].w; if (N[i].y + N[i].h > mxy) mxy = N[i].y + N[i].h; }
    if (mnx > mxx) { mnx = mny = 0; mxx = mxy = S(100); }
    int m = S(40), dx = m - mnx, dy = m - mny;
    for (int i = 0; i < NN; i++) if (N[i].y > -50000) { N[i].x += dx; N[i].y += dy; }
    CONTW = mxx - mnx + 2 * m; CONTH = mxy - mny + 2 * m; LAYW = CONTW;
}

/* ---------------------------------------------------------------- 그리기 */
static int contH(void) { return (int)(CONTH * Z); }   /* 화면 픽셀로 본 그림 크기 (확대 배율 곱) */
static int contW(void) { return (int)(CONTW * Z); }
static int viewW(void) { RECT r; GetClientRect(VW, &r); return r.right - SBW; }
static int viewH(void) { RECT r; GetClientRect(VW, &r); return r.bottom - S(64) - (contW() > r.right - SBW ? SBW : 0); }
static int sbRects(RECT *track, RECT *thumb) {   /* 세로 스크롤 막대의 홈 · 손잡이 (창 좌표) · 넘치지 않으면 0 */
    RECT r; GetClientRect(VW, &r); int top = S(64), vis = viewH(), ch = contH(); if (vis <= 0 || ch <= vis) return 0;
    SetRect(track, r.right - SBW, top, r.right, top + vis);
    int th = (int)((long long)vis * vis / ch); if (th < S(24)) th = S(24); int span = vis - th, mx = ch - vis, ty = top + (mx > 0 ? (int)((long long)span * TOP / mx) : 0);
    SetRect(thumb, r.right - SBW, ty, r.right, ty + th); return 1;
}
static int sbRectsH(RECT *track, RECT *thumb) {   /* 가로 스크롤 막대 (그림이 옆으로 넘칠 때 · 0.9.5a) */
    RECT r; GetClientRect(VW, &r); int vis = viewW(), cw = contW(); if (vis <= 0 || cw <= vis) return 0;
    SetRect(track, 0, r.bottom - SBW, vis, r.bottom);
    int tw = (int)((long long)vis * vis / cw); if (tw < S(24)) tw = S(24); int span = vis - tw, mx = cw - vis, tx = mx > 0 ? (int)((long long)span * LEFT / mx) : 0;
    SetRect(thumb, tx, r.bottom - SBW, tx + tw, r.bottom); return 1;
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
static void arrowHead(HDC dc, int x, int y, int dir, COLORREF c) {   /* dir 0 = 아래 · 1 = 왼쪽 · 2 = 오른쪽 */
    POINT p[3]; int a = S(4);
    if (dir == 0) { p[0].x = x - a; p[0].y = y - a - 1; p[1].x = x + a; p[1].y = y - a - 1; p[2].x = x; p[2].y = y; }
    else if (dir == 1) { p[0].x = x + a + 1; p[0].y = y - a; p[1].x = x + a + 1; p[1].y = y + a; p[2].x = x; p[2].y = y; }
    else { p[0].x = x - a - 1; p[0].y = y - a; p[1].x = x - a - 1; p[1].y = y + a; p[2].x = x; p[2].y = y; }   /* 2 = 오른쪽 */
    HBRUSH b = CreateSolidBrush(c); HPEN pn = CreatePen(PS_SOLID, 1, c); HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pn); Polygon(dc, p, 3); SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(pn);
}
static void relCompute(void) {
    memset(REL, 0, sizeof REL); if (HOV < 0) return;
    for (int e = 0; e < NE; e++) { if (E[e].a == HOV) REL[E[e].b] = 1; else if (E[e].b == HOV) REL[E[e].a] = 1; }
    if (MODE == 1) for (int e = 0; e < NUE; e++) { if (UE[e].a == HOV) REL[UE[e].b] = 1; else if (UE[e].b == HOV) REL[UE[e].a] = 1; }
}
static void arrowAt(HDC dc, double x, double y, double ux, double uy, COLORREF c) {   /* (x, y) 가 끝 · (ux, uy) = 가는 쪽 단위 벡터 */
    double a = S(4); POINT p[3] = {{(int)(x - ux * a * 2 - uy * a), (int)(y - uy * a * 2 + ux * a)}, {(int)(x - ux * a * 2 + uy * a), (int)(y - uy * a * 2 - ux * a)}, {(int)x, (int)y}};
    HBRUSH b = CreateSolidBrush(c); HPEN pn = CreatePen(PS_SOLID, 1, c); HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pn); Polygon(dc, p, 3); SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(pn);
}
static void boxExit(const Node *n, double dx, double dy, double *ox, double *oy) {   /* 상자 가운데에서 (dx, dy) 쪽으로 나가는 테두리 점 */
    double hw = n->w / 2.0 + S(3), hh = n->h / 2.0 + S(3), t = 1e9;
    if (dx != 0) { double k = hw / fabs(dx); if (k < t) t = k; } if (dy != 0) { double k = hh / fabs(dy); if (k < t) t = k; } if (t > 1e8) t = 0;
    *ox = n->x + n->w / 2.0 + dx * t; *oy = n->y + n->h / 2.0 + dy * t;
}
static void drawGroups(HDC dc) {   /* //styler.group = 이름 — 같은 이름의 노드를 사각형으로 (0.9.5a) */
    static const int pal[5] = {JDH_C_ACCENT, JDH_C_TYPE, JDH_C_STRING, JDH_C_NUMBER, JDH_C_KEYWORD};
    COLORREF bg = C(JDH_C_BG); int ng = 0;
    for (int i = 0; i < NN; i++) {
        if (!N[i].grp[0] || N[i].y < -50000) continue; int first = 1; for (int j = 0; j < i; j++) if (N[j].y > -50000 && !wcscmp(N[j].grp, N[i].grp)) { first = 0; break; } if (!first) continue;
        int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
        for (int j = i; j < NN; j++) if (N[j].y > -50000 && !wcscmp(N[j].grp, N[i].grp)) { if (N[j].x < x0) x0 = N[j].x; if (N[j].y < y0) y0 = N[j].y; if (N[j].x + N[j].w > x1) x1 = N[j].x + N[j].w; if (N[j].y + N[j].h > y1) y1 = N[j].y + N[j].h; }
        COLORREF c = C(pal[ng++ % 5]); int pd = S(8), top = S(18);
        if (y1 + pd < VIS0 || y0 - pd - top > VIS1) continue;
        HBRUSH b = CreateSolidBrush(mixC(bg, c, 7)); LOGBRUSH lb = {BS_SOLID, mixC(bg, c, 70), 0}; HPEN pn = ExtCreatePen(PS_GEOMETRIC | PS_DASH, S(1) > 1 ? S(1) : 1, &lb, 0, NULL);
        HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pn); RoundRect(dc, x0 - pd, y0 - pd - top, x1 + pd, y1 + pd, S(10), S(10)); SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b); DeleteObject(pn);
        text(dc, FS, c, x0 - pd + S(8), y0 - pd - top, x1 - x0 + 2 * pd - S(16), top, N[i].grp, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}
static unsigned char FON[MAXN]; static int FOCI = -1;   /* (0.10.1) 노드 우클릭: 위치는 그대로 · 그 노드와 바로 이어진 노드 밖은 투명도 0.8 (FON = 1 이어짐) */
static int focOff(int i) { return FOCI >= 0 && !FON[i]; }
static int focEdgeOff(int a, int b) { return FOCI >= 0 && a != FOCI && b != FOCI; }
static void focDim(HDC dc, int y0) {   /* 이어지지 않은 상자 위에 바탕색을 80 % 로 덮음 (gdi32 GdiAlphaBlend) */
    if (FOCI < 0) return;
    HDC m = CreateCompatibleDC(dc); HBITMAP b = CreateCompatibleBitmap(dc, 1, 1); HGDIOBJ ob = SelectObject(m, b); SetPixel(m, 0, 0, C(JDH_C_BG));
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 204, 0};
    for (int i = 0; i < NN; i++) { if (!focOff(i)) continue; Node *n = &N[i]; int y = n->y + y0; if (n->y < -50000 || y > VIS1 || y + n->h < VIS0) continue;
        GdiAlphaBlend(dc, n->x - 1, y - 1, n->w + 2, n->h + 2, m, 0, 0, 1, 1, bf); }
    SelectObject(m, ob); DeleteObject(b); DeleteDC(m);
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
            int hv = HOV == -2 - i || (LIBHLM == 0 && !_wcsicmp(LIBHL, LIBA[i][0] ? LIBA[i] : LIBS[i])); SetRect(&CHIP[i], cx, cy - y0, cx + bw, cy - y0 + S(20));
            box(dc, cx, cy, bw, S(20), hv ? mixC(pn, C(JDH_C_ACCENT), 15) : pn, hv ? C(JDH_C_ACCENT) : ln, S(4)); text(dc, FS, C(JDH_C_TYPE), cx, cy, bw, S(20), LIBS[i], DT_CENTER | DT_VCENTER | DT_SINGLELINE); cx += bw + S(6);
        }
        SelectObject(dc, o);
    }
    drawGroups(dc);
    /* 부르기 줄: 오른쪽 가장자리에서 카드끼리 (부르는 쪽 → 불리는 쪽) */
    int laneX0 = W - S(30);
    for (int e = 0; e < NE; e++) {
        Node *a = &N[E[e].a], *b = &N[E[e].b]; int lx = laneX0 + (e % 5) * S(5);
        COLORREF c = related(e) ? C(JDH_C_KEYWORD) : mixC(bg, dm, 55); int wd = related(e) ? S(2) : 1;
        if (HLON && !related(e) && !(HLN[E[e].a] && HLN[E[e].b])) c = mixC(bg, dm, 22);
        if (focEdgeOff(E[e].a, E[e].b)) c = mixC(bg, c, 20);
        int ya = a->y + y0 + S(15) + (e % 3) * S(4), yb = b->y + y0 + S(15);
        line(dc, a->x + a->w, ya, lx, ya, c, PS_SOLID, wd); line(dc, lx, ya, lx, yb, c, PS_SOLID, wd); line(dc, lx, yb, b->x + b->w + S(5), yb, c, PS_SOLID, wd); arrowHead(dc, b->x + b->w + 1, yb, 1, c);
    }
    for (int i = 0; i < NN; i++) {
        Node *n = &N[i]; int y = n->y + y0; if (y > VIS1 || y + n->h < VIS0) continue;
        int hov = HOV == i || FIND == i, rel = REL[i], dim = HLON && !HLN[i], hl = HLON && HLN[i];
        COLORREF ctx = dim ? mixC(bg, tx, 35) : tx, cdm = dim ? mixC(bg, dm, 40) : dm;
        box(dc, n->x, y, n->w, n->h, hl || rel ? mixC(pn, C(JDH_C_ACCENT), hl ? 16 : 9) : dim ? mixC(bg, pn, 50) : pn, hov || rel || hl ? C(JDH_C_ACCENT) : ln, S(6));
        /* 머리: 종류 · 이름 · 줄 번호 */
        const wchar_t *tag = n->kind == K_RUN ? L"run" : n->kind == K_CLASS ? L"class" : L"func";
        COLORREF tc = n->kind == K_RUN ? C(JDH_C_KEYWORD) : n->kind == K_CLASS ? C(JDH_C_TYPE) : C(JDH_C_NUMBER); if (dim) tc = mixC(bg, tc, 35);
        { HBRUSH b = CreateSolidBrush(tc); RECT r = {n->x + 1, y + S(6), n->x + S(4), y + S(24)}; FillRect(dc, &r, b); DeleteObject(b); }
        text(dc, FC, tc, n->x + S(12), y + S(6), S(44), S(18), tag, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        wchar_t ln_[24]; _snwprintf(ln_, 24, L"%d", n->line + 1);
        text(dc, FS, cdm, n->x, y + S(6), n->w - S(10), S(18), ln_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        if (n->kind != K_RUN) text(dc, FB, ctx, n->x + S(12) + S(40), y + S(6), n->w - S(100), S(18), n->name, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        else { wchar_t t[48]; _snwprintf(t, 48, T(L"LINES"), n->end - n->line + 1); text(dc, FS, cdm, n->x + S(12) + S(40), y + S(6), n->w - S(100), S(18), t, DT_LEFT | DT_VCENTER | DT_SINGLELINE); }
        int ry = y + S(28);
        if (n->sig[0]) { text(dc, FC, cdm, n->x + S(12), ry - S(2), n->w - S(20), S(18), n->sig, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); ry += S(18); }
        if (n->nrow) { line(dc, n->x + S(8), ry, n->x + n->w - S(8), ry, ln, PS_SOLID, 1); ry += S(4); }
        int gres = 0; for (int k = 0; k < n->nrow; k++) if (R[n->row0 + k].kind == 1 && R[n->row0 + k].tgt >= 0 && gres < S(16) + S(5) * 4) gres = gres ? gres + S(5) : S(16);   /* goTo 화살표 자리 (오른쪽 안) */
        for (int k = 0; k < n->nrow; k++) {
            Row *r = &R[n->row0 + k]; int ix = n->x + S(14) + r->depth * S(14);
            for (int d = 0; d < r->depth && d < 10; d++) line(dc, n->x + S(18) + d * S(14), ry, n->x + S(18) + d * S(14), ry + S(19), mixC(pn, cdm, 40), PS_SOLID, 1);   /* 들여쓰기 안내선 */
            COLORREF kc = ctx; if (!wcsncmp(r->txt, L"jaw.", 4) || wcsstr(r->txt, L"Scene")) kc = C(JDH_C_TYPE); else kc = C(JDH_C_KEYWORD); if (dim) kc = mixC(bg, kc, 35);
            /* 첫 낱말만 색 · 나머지는 흐리게 */
            int kw = 0; while (r->txt[kw] && (isId(r->txt[kw]) || r->txt[kw] == L'.')) kw++;
            wchar_t a[96]; wcsncpy(a, r->txt, kw); a[kw] = 0;
            HGDIOBJ o = SelectObject(dc, FC); SIZE z; GetTextExtentPoint32W(dc, a, kw, &z); SelectObject(dc, o);
            text(dc, FC, kc, ix, ry, n->w, S(19), a, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            int tx0 = ix + z.cx, txMax = n->x + n->w - S(10) - gres; const wchar_t *rest = r->txt + kw;
            const wchar_t *q0 = r->ext >= 0 ? wcschr(rest, L'"') : NULL, *q1 = q0 ? wcschr(q0 + 1, L'"') : NULL;
            if (q0 && q1 && q1 > q0 + 1) {   /* 바깥 파일 (setup · deBug · sendto · extends "파일"): 코드 안의 경로에 밑줄 · 강조 + 줄 끝에서 카드 밖으로 점선 화살표 · 경로를 누르면 그 파일 */
                int ok = EXTP[r->ext][0] != 0, hv = HOV == -100000 - (int)(r - R); COLORREF xc = ok ? C(JDH_C_STRING) : C(JDH_C_DIM); if (dim) xc = mixC(bg, xc, 40); if (hv) xc = C(JDH_C_ACCENT);
                HGDIOBJ o2 = SelectObject(dc, FC); SIZE za, zb, zc; int la = (int)(q0 + 1 - rest), lb = (int)(q1 - q0 - 1);
                GetTextExtentPoint32W(dc, rest, la, &za); GetTextExtentPoint32W(dc, q0 + 1, lb, &zb); GetTextExtentPoint32W(dc, rest, (int)wcslen(rest), &zc); SelectObject(dc, o2);
                text(dc, FC, cdm, tx0, ry, txMax - tx0, S(19), rest, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                int px = tx0 + za.cx, pw = zb.cx; if (px + pw > txMax) pw = txMax - px;
                if (pw > 0) { RECT cr = {px - S(1), ry + S(2), px + pw + S(1), ry + S(17)}; HBRUSH hb = CreateSolidBrush(hv ? mixC(pn, xc, 24) : mixC(pn, xc, 10)); FillRect(dc, &cr, hb); DeleteObject(hb);
                    wchar_t pb[MAX_PATH]; wcsncpy(pb, q0 + 1, lb); pb[lb] = 0; text(dc, FC, xc, px, ry, pw, S(19), pb, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    line(dc, px, ry + S(16), px + pw, ry + S(16), xc, PS_SOLID, hv ? S(2) : 1);
                    SetRect(&r->xr, px - S(1), ry + S(2) - y0, px + pw + S(1), ry + S(17) - y0); }
                int ex = tx0 + zc.cx + S(6), ya = ry + S(10); if (ex > txMax) ex = txMax;
                line(dc, ex, ya, n->x + n->w + S(14), ya, xc, PS_DASH, 1); arrowHead(dc, n->x + n->w + S(18), ya, 2, xc);
            } else text(dc, FC, cdm, tx0, ry, txMax - tx0, S(19), rest, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            ry += S(19);
        }
        /* goTo 화살표: 카드 오른쪽 안에서 돌아 대상 줄로 (여럿이면 한 칸씩 안으로) · 오른쪽 바깥은 부르기 줄 자리 */
        int ry0 = y + S(28) + (n->sig[0] ? S(18) : 0) + S(4), lane = 0;
        for (int k = 0; k < n->nrow; k++) {
            Row *r = &R[n->row0 + k]; if (r->kind != 1 || r->tgt < 0) continue;
            COLORREF gc = dim ? mixC(bg, C(JDH_C_ACCENT), 40) : C(JDH_C_ACCENT); int xr = n->x + n->w - S(7) - lane * S(5), xs = n->x + n->w - S(8) - gres, ya = ry0 + k * S(19) + S(9), yb = ry0 + r->tgt * S(19) + S(9), pw = S(1) < 1 ? 1 : S(1);
            line(dc, xs, ya, xr, ya, gc, PS_SOLID, pw); line(dc, xr, ya, xr, yb, gc, PS_SOLID, pw); line(dc, xr, yb, xs + S(5), yb, gc, PS_SOLID, pw);
            arrowHead(dc, xs, yb, 1, gc); if (lane < 4) lane++;
        }
    }
    focDim(dc, y0);
}
static void drawProject(HDC dc, int W) {
    COLORREF bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM), ln = C(JDH_C_LINE);
    int y0 = -TOP;
    drawGroups(dc);
    /* 연결 먼저 (상자 밑으로) — 사방 배치 (0.9.5a): 상자 테두리에서 테두리로 곧게 · 끝에 화살 */
    for (int e = 0; e < NE; e++) {
        Node *a = &N[E[e].a], *b = &N[E[e].b]; if (a->y < -50000 || b->y < -50000) continue; int rel = related(e);
        COLORREF c = rel ? C(JDH_C_ACCENT) : mixC(bg, dm, 50); int wd = rel ? S(2) : 1;
        if (E[e].kind == 4) { c = rel ? C(JDH_C_STRING) : mixC(bg, C(JDH_C_STRING), 70); }   /* 변수를 퍼옴 = 노랑 */
        if (HLON && !rel) { c = mixC(bg, dm, 22); wd = 1; }   /* 라이브러리 강조 중: 나머지 줄은 흐리게 */
        if (focEdgeOff(E[e].a, E[e].b)) c = mixC(bg, c, 20);
        int st = E[e].kind == 1 ? PS_DASH : E[e].kind == 2 ? PS_DOT : PS_SOLID;
        double ax = a->x + a->w / 2.0, ay = a->y + a->h / 2.0 + y0, bx = b->x + b->w / 2.0, by = b->y + b->h / 2.0 + y0, dx = bx - ax, dy = by - ay, L = sqrt(dx * dx + dy * dy); if (L < 1) continue;
        dx /= L; dy /= L; double x1, y1, x2, y2; boxExit(a, dx, dy, &x1, &y1); boxExit(b, -dx, -dy, &x2, &y2); y1 += y0; y2 += y0;
        if ((x2 - x1) * dx + (y2 - y1) * dy <= 0) continue;   /* 상자가 겹침 */
        line(dc, (int)x1, (int)y1, (int)(x2 - dx * S(6)), (int)(y2 - dy * S(6)), c, st, wd); arrowAt(dc, x2, y2, dx, dy, c);
    }
    int heads[2] = {0, 0};
    for (int i = 0; i < NN; i++) {   /* 칸 머리: 그 칸의 첫 상자 (가장 위 · 왼쪽) 위에 */
        Node *n = &N[i]; if (n->depth >= 0 || n->y < -1000) continue; int s2 = n->depth == -2 ? 0 : 1;
        if (!heads[s2] || n->y < N[heads[s2] - 1].y) heads[s2] = i + 1; }
    for (int s2 = 0; s2 < 2; s2++) if (heads[s2]) { int y = N[heads[s2] - 1].y + y0; const wchar_t *t = s2 ? T(L"LONE") : T(L"LIBS");
        HGDIOBJ o = SelectObject(dc, FS); SIZE z; GetTextExtentPoint32W(dc, t, (int)wcslen(t), &z); SelectObject(dc, o);
        text(dc, FS, dm, S(12), y - S(24), W, S(18), t, DT_LEFT | DT_VCENTER | DT_SINGLELINE); line(dc, S(20) + z.cx, y - S(15), W - S(12), y - S(15), ln, PS_SOLID, 1); }
    for (int i = 0; i < NN; i++) {
        Node *n = &N[i]; int y = n->y + y0; if (n->y < -50000 || y > VIS1 || y + n->h < VIS0) continue;
        int hov = HOV == i || FIND == i, mn = i == MAINN, rel = REL[i], dim = HLON && !HLN[i], hl = HLON && HLN[i];
        COLORREF ntx = dim ? mixC(bg, tx, 35) : tx, ndm = dim ? mixC(bg, dm, 40) : dm;
        box(dc, n->x, y, n->w, n->h, hov || rel || hl ? mixC(pn, C(JDH_C_ACCENT), hov ? 12 : hl == 2 || HLN[i] == 2 ? 22 : 9) : dim ? mixC(bg, pn, 50) : pn, hov || mn || rel || hl ? C(JDH_C_ACCENT) : ln, S(6));
        int lang = langOf(n->name); COLORREF tc = lang == 0 ? (wcsstr(n->name, L".jbl") ? C(JDH_C_TYPE) : C(JDH_C_KEYWORD)) : lang == 2 ? C(JDH_C_STRING) : C(JDH_C_NUMBER); if (dim) tc = mixC(bg, tc, 35);
        { HBRUSH b = CreateSolidBrush(tc); RECT r = {n->x + 1, y + S(8), n->x + S(4), y + n->h - S(8)}; FillRect(dc, &r, b); DeleteObject(b); }
        text(dc, FB, ntx, n->x + S(12), y + S(6), n->w - S(18), S(20), n->name, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        wchar_t us[24] = L""; if (n->nuse && O_LIB) _snwprintf(us, 24, L"  Use %d", n->nuse);
        wchar_t info[200]; _snwprintf(info, 200, T(L"INFO"), n->sig[0] ? n->sig : L"", n->sig[0] ? L"  " : L"", n->nlines, us, mn ? L"  main" : L"");
        text(dc, FS, ndm, n->x + S(12), y + S(26), n->w - S(18), S(18), info, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    focDim(dc, y0);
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
    else {   /* 확대 · 축소 · 좌우 이동 = 세계 변환 (그리는 코드는 그림 좌표 그대로) */
        int st = TOP; SetGraphicsMode(dc, GM_ADVANCED); XFORM xf = {Z, 0, 0, Z, (FLOAT)-LEFT, (FLOAT)-TOP}; SetWorldTransform(dc, &xf);
        VIS0 = st / Z - S(20); VIS1 = (st + Hh) / Z + S(20); TOP = 0;
        if (MODE == 0) drawCode(dc, LAYW); else drawProject(dc, CONTW);
        TOP = st; ModifyWorldTransform(dc, NULL, MWT_IDENTITY); SetGraphicsMode(dc, GM_COMPATIBLE);
    }
    SetViewportOrgEx(dc, 0, 0, NULL); SelectClipRgn(dc, NULL); DeleteObject(clip);
    {   /* 스크롤 막대 (그림이 넘칠 때만) — 홈을 누르면 그 자리로 · 손잡이를 끌기 */
        RECT tr, th; if (sbRects(&tr, &th)) { HBRUSH b = CreateSolidBrush(mixC(bg, pn, 50)); FillRect(dc, &tr, b); DeleteObject(b);
            box(dc, th.left + S(2), th.top, th.right - th.left - S(4), th.bottom - th.top, SBDRAG >= 0 ? dm : mixC(bg, dm, 55), SBDRAG >= 0 ? dm : mixC(bg, dm, 55), S(6)); }
        if (sbRectsH(&tr, &th)) { HBRUSH b = CreateSolidBrush(mixC(bg, pn, 50)); FillRect(dc, &tr, b); DeleteObject(b);
            box(dc, th.left, th.top + S(2), th.right - th.left, th.bottom - th.top - S(4), SBDRAGH >= 0 ? dm : mixC(bg, dm, 55), SBDRAGH >= 0 ? dm : mixC(bg, dm, 55), S(6)); } }
    /* 머리 줄: 「코드 | 프로젝트」 + 파일 이름 · 셈 */
    { HBRUSH b = CreateSolidBrush(pn); RECT hr = {0, 0, W, barH}; FillRect(dc, &hr, b); DeleteObject(b); }
    line(dc, 0, barH - 1, W, barH - 1, ln, PS_SOLID, 1);
    int sx = S(10), sw = S(76), sy = S(8), sh = S(24);
    box(dc, sx, sy, sw * 2, sh, bg, ln, S(5));
    box(dc, sx + MODE * sw + S(2), sy + S(2), sw - S(4), sh - S(4), C(JDH_C_ACCENT2), C(JDH_C_ACCENT2), S(4));
    text(dc, FN, MODE == 0 ? tx : dm, sx, sy, sw, sh, T(L"TAB_CODE"), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, FN, MODE == 1 ? tx : dm, sx + sw, sy, sw, sh, T(L"TAB_PROJECT"), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    {   /* 오른쪽 구석 「표시」: 검색 · 숨기기 창 (걸러 낸 것이 있으면 강조색) */
        const wchar_t *vt = T(L"VIEW"); HGDIOBJ o = SelectObject(dc, FN); SIZE z; GetTextExtentPoint32W(dc, vt, (int)wcslen(vt), &z); SelectObject(dc, o);
        int bw = z.cx + S(20), act = FILTER[0] || NHID[MODE] || HLON || FOC[MODE][0]; SetRect(&OPTBTN, W - S(10) - bw, sy, W - S(10), sy + sh);
        box(dc, OPTBTN.left, sy, bw, sh, act ? mixC(pn, C(JDH_C_ACCENT), 18) : bg, act ? C(JDH_C_ACCENT) : ln, S(5));
        text(dc, FN, act ? tx : dm, OPTBTN.left, sy, bw, sh, vt, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        wchar_t zt[16]; _snwprintf(zt, 16, L"%d%%", (int)(Z * 100 + 0.5f)); int zw = S(50);   /* 확대 배율 · 누르면 100% + main 으로 */
        SetRect(&ZBTN, OPTBTN.left - S(6) - zw, sy, OPTBTN.left - S(6), sy + sh);
        box(dc, ZBTN.left, sy, zw, sh, bg, ln, S(5)); text(dc, FS, Z != 1.0f ? tx : dm, ZBTN.left, sy, zw, sh, zt, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (SRCH) {   /* 검색 창 = 「100%」 왼쪽 (좁으면 줄이고 · 너무 좁으면 숨김) */
            int r0 = ZBTN.left - S(6), l0 = sx + sw * 2 + S(10), ww = r0 - l0; if (ww > S(170)) ww = S(170);
            if (ww >= S(70)) box(dc, r0 - ww, sy, ww, sh, bg, GetFocus() == SRCH ? C(JDH_C_ACCENT) : ln, S(5));
            RECT er; GetWindowRect(SRCH, &er); MapWindowPoints(NULL, VW, (POINT *)&er, 2);
            int ex = r0 - ww + S(8), ey = sy + (sh - S(17)) / 2, ew = ww - S(14), eh = S(17), show = ww >= S(70);
            if (er.left != ex || er.top != ey || er.right - er.left != ew || er.bottom - er.top != eh) MoveWindow(SRCH, ex, ey, ew, eh, FALSE);
            if (!show != !IsWindowVisible(SRCH)) ShowWindow(SRCH, show ? SW_SHOWNA : SW_HIDE);
            SRCHL = show ? r0 - ww : r0;
        }
    }
    { wchar_t hd[260]; wcsncpy(hd, HEAD, 259); hd[259] = 0;
      if (NALL > NN) { wchar_t f[80]; _snwprintf(f, 80, T(L"SHOWN"), NN, NALL); f[79] = 0; wcsncat(hd, f, 259 - wcslen(hd)); }
      text(dc, FS, dm, S(12), S(36), W - S(24), S(22), hd, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); }
    if (MODE == 1 && NN) {   /* 선 모양 = 연결 종류 (작게) */
        int lx = sx + sw * 2 + S(12); if (lx + S(190) < (SRCH ? SRCHL : ZBTN.left) - S(8)) {
            line(dc, lx, sy + sh / 2, lx + S(14), sy + sh / 2, mixC(bg, C(JDH_C_STRING), 70), PS_SOLID, 2); text(dc, FS, dm, lx + S(18), sy, S(30), sh, T(L"LEG_VAR"), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            line(dc, lx + S(52), sy + sh / 2, lx + S(66), sy + sh / 2, mixC(bg, dm, 60), PS_DASH, 1); text(dc, FS, dm, lx + S(70), sy, S(44), sh, L"setup", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            line(dc, lx + S(112), sy + sh / 2, lx + S(126), sy + sh / 2, mixC(bg, dm, 60), PS_DOT, 1); text(dc, FS, dm, lx + S(130), sy, S(60), sh, L"import", DT_LEFT | DT_VCENTER | DT_SINGLELINE); }
    }
    if (NOTE[0] && NN) text(dc, FS, dm, S(12), Hh - S(22), W - S(24), S(20), NOTE, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    BitBlt(dc0, 0, 0, W, Hh, dc, 0, 0, SRCCOPY);
    SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc);
}

/* ---------------------------------------------------------------- 다시 짓기 · 입력 */
static void clampTop(void) {   /* 세로 · 가로 (그림이 창보다 작으면: 프로젝트 = 가운데 · 코드 = 왼쪽 위) */
    int vh = viewH(), vw = viewW(), ch = contH(), cw = contW();
    if (ch <= vh) TOP = MODE == 1 ? -(vh - ch) / 2 : 0; else { if (TOP > ch - vh) TOP = ch - vh; if (TOP < 0) TOP = 0; }
    if (cw <= vw) LEFT = MODE == 1 ? -(vw - cw) / 2 : 0; else { if (LEFT > cw - vw) LEFT = cw - vw; if (LEFT < 0) LEFT = 0; }
}
static void centerMain(void) {   /* main (프로젝트) 을 가운데로 · 코드는 맨 위 */
    if (MODE == 1 && MAINN >= 0 && MAINN < NN && N[MAINN].y > -50000) { LEFT = (int)((N[MAINN].x + N[MAINN].w / 2) * Z) - viewW() / 2; TOP = (int)((N[MAINN].y + N[MAINN].h / 2) * Z) - viewH() / 2; }
    else { LEFT = 0; TOP = 0; }
    clampTop();
}
static void zoomAt(float nz, int mx, int my) {   /* 마우스 자리 (창 좌표 · 그림 칸 안) 가 그대로 있게 */
    if (nz < 0.25f) nz = 0.25f; if (nz > 3.0f) nz = 3.0f; if (nz == Z) return;
    my -= S(64); float cx = (mx + LEFT) / Z, cy = (my + TOP) / Z; Z = nz; LEFT = (int)(cx * Z) - mx; TOP = (int)(cy * Z) - my; clampTop(); InvalidateRect(VW, NULL, FALSE);
}
static int hidIs(const wchar_t *k) { for (int i = 0; i < NHID[MODE]; i++) if (!wcscmp(HID[MODE][i], k)) return 1; return 0; }
static void hidSet(const wchar_t *k, int on) {
    for (int i = 0; i < NHID[MODE]; i++) if (!wcscmp(HID[MODE][i], k)) { if (!on) { free(HID[MODE][i]); HID[MODE][i] = HID[MODE][--NHID[MODE]]; } return; }
    if (on && NHID[MODE] < 256) { wchar_t *d = _wcsdup(k); if (d) HID[MODE][NHID[MODE]++] = d; }
}
static int hasI(const wchar_t *s, const wchar_t *w) { size_t n = wcslen(w); if (!n) return 1; for (; *s; s++) if (!_wcsnicmp(s, w, n)) return 1; return 0; }
static void applyFilter(void) {   /* 지은 그림에서 숨긴 노드 · 검색에 안 맞는 노드를 뺌 (ALL 에는 모두 남김 — 표시 설정 목록) */
    static int map[MAXN]; int m = 0, runk = 0, mainN = MODE == 1 && NN ? N[0].lane : -1;
    NALL = 0;
    for (int i = 0; i < NN; i++) {
        AllItem *a = &ALL[NALL++];
        if (MODE == 1) { wcsncpy(a->key, N[i].path, MAX_PATH - 1); a->key[MAX_PATH - 1] = 0; if (N[i].sig[0]) _snwprintf(a->label, 160, L"%ls\\%ls", N[i].sig, N[i].name); else wcsncpy(a->label, N[i].name, 159); }
        else { if (N[i].kind == K_RUN) { _snwprintf(a->key, MAX_PATH, L"%ls|run#%d", H->file(), runk++); _snwprintf(a->label, 160, L"run  (%d)", N[i].line + 1); }
               else { _snwprintf(a->key, MAX_PATH, L"%ls|%d:%ls", H->file(), N[i].kind, N[i].name); _snwprintf(a->label, 160, L"%ls %ls", N[i].kind == K_CLASS ? L"class" : L"func", N[i].name); }
               a->key[MAX_PATH - 1] = 0; }
        a->label[159] = 0; a->hidden = hidIs(a->key);
    }
    static unsigned char fr[MAXN]; int fi = -1;   /* 우클릭한 노드 + 바로 이어진 노드 (연결 · Use) */
    if (FOC[MODE][0]) for (int i = 0; i < NN; i++) if (!wcscmp(ALL[i].key, FOC[MODE])) { fi = i; break; }
    if (fi >= 0) { memset(fr, 0, NN); fr[fi] = 1;
        for (int e = 0; e < NE; e++) { if (E[e].a == fi) fr[E[e].b] = 1; else if (E[e].b == fi) fr[E[e].a] = 1; }
        for (int e = 0; e < NUE; e++) { if (UE[e].a == fi) fr[UE[e].b] = 1; else if (UE[e].b == fi) fr[UE[e].a] = 1; } }
    for (int i = 0; i < NN; i++) {
        AllItem *a = &ALL[i];
        int keep = !a->hidden && hasI(a->label, FILTER);   /* (0.10.1) 우클릭은 거르지 않음 — 흐리게만 (focDim) */
        if (keep) NKEY[m] = a->key;
        map[i] = keep ? m : -1; if (keep) { if (m != i) N[m] = N[i]; m++; }
    }
    FOCI = fi >= 0 ? map[fi] : -1; if (FOCI >= 0) for (int i = 0; i < NN; i++) if (map[i] >= 0) FON[map[i]] = fr[i];
    if (m == NN) return;
    int k = 0; for (int e = 0; e < NE; e++) { int a = map[E[e].a], b = map[E[e].b]; if (a >= 0 && b >= 0) { E[k] = E[e]; E[k].a = a; E[k].b = b; k++; } } NE = k;
    k = 0; for (int e = 0; e < NUE; e++) { int a = map[UE[e].a], b = map[UE[e].b]; if (a >= 0 && b >= 0) { UE[k].a = a; UE[k].b = b; k++; } } NUE = k;
    NN = m; if (MODE == 1 && NN) N[0].lane = mainN >= 0 ? map[mainN] : -1;
}
static void hlCompute(void) {   /* 우클릭한 라이브러리를 쓰는 노드 */
    memset(HLN, 0, sizeof HLN); HLON = 0; if (!LIBHL[0] || LIBHLM != MODE) return;
    if (MODE == 1) { int L = -1; for (int i = 0; i < NN; i++) if (!_wcsicmp(N[i].path, LIBHL)) L = i; if (L < 0) return;
        HLON = 1; HLN[L] = 2; for (int e = 0; e < NUE; e++) if (UE[e].b == L) HLN[UE[e].a] = 1; return; }
    wchar_t *t = H->text(); if (!t) return; static wchar_t **Ls; if (!Ls) Ls = malloc(20000 * sizeof *Ls); int n = splitLines(t, Ls, 20000); size_t al = wcslen(LIBHL); static wchar_t c[1024]; int py = langOf(H->file()) == 2;
    HLON = 1;
    for (int i = 0; i < NN; i++) for (int k = N[i].line; k <= N[i].end && k < n && !HLN[i]; k++) { codeOnly(Ls[k], c, 1024, py);
        for (const wchar_t *q = c; (q = wcsstr(q, LIBHL)); q += al) if ((q == c || (!isId(q[-1]) && q[-1] != L'.')) && q[al] == L'.') { HLN[i] = 1; break; } }
    H->free(t);
}
static void optFill(void);
static void rebuild(void) {
    if (!VW) return;
    HDC dc = GetDC(VW); RECT r; GetClientRect(VW, &r);
    HOV = -1; FIND = -1; memset(REL, 0, sizeof REL);
    optRead();
    if (MODE == 0) { buildCode(); applyFilter(); placeCode(dc, r.right - SBW); } else { buildProject(); applyFilter(); placeProject(r.right - SBW); }
    hlCompute();
    ReleaseDC(VW, dc); if (CENTER) { CENTER = 0; centerMain(); } else clampTop(); InvalidateRect(VW, NULL, FALSE); optFill();
}
static unsigned long textSum(void) { wchar_t *t = H->text(); if (!t) return 0; unsigned long h = 5381; for (wchar_t *p = t; *p; p++) h = h * 33 + *p; H->free(t); return h ^ (unsigned long)(uintptr_t)H->file(); }
static int hitNode(int x0, int y0) { int x = (int)((x0 + LEFT) / Z), y = (int)((y0 - S(64) + TOP) / Z);   /* 창 좌표 → 그림 좌표 */
    if (MODE == 0) for (int i = 0; i < NLIB; i++) if (x >= CHIP[i].left && x < CHIP[i].right && y >= CHIP[i].top && y < CHIP[i].bottom) return -2 - i;   /* Use 이름표 */
    if (MODE == 0) for (int i = 0; i < NR; i++) if (R[i].ext >= 0 && x >= R[i].xr.left && x < R[i].xr.right && y >= R[i].xr.top && y < R[i].xr.bottom) return -100000 - i;   /* 바깥 파일 경로 (밑줄) */
    for (int i = 0; i < NN; i++) if (N[i].y > -50000 && x >= N[i].x && x < N[i].x + N[i].w && y >= N[i].y && y < N[i].y + N[i].h) return i; return -1; }
static void goLine(int ln) {   /* 지금 글에서 그 줄의 처음으로 (도식을 지은 뒤 글이 바뀌었을 수 있어 줄 위치만 다시 셈) */
    wchar_t *t = H->text(); if (!t) return; static wchar_t **L; if (!L) L = malloc(20000 * sizeof *L); splitLines(t, L, 20000); H->free(t);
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
        wchar_t *t = readW(full); if (!t) continue; static wchar_t **Ls; if (!Ls) Ls = malloc(20000 * sizeof *Ls); int n = splitLines(t, Ls, 20000); static wchar_t c[1024];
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
static void extOpen(int ri) {   /* 바깥 파일 경로 (밑줄) → 그 파일을 엶 (도식은 그 파일의 코드 보기로 바뀜) · 없는 파일은 상태 줄에 알림 */
    if (ri < 0 || ri >= NR || R[ri].ext < 0) return; int e = R[ri].ext;
    if (EXTP[e][0]) { H->open(EXTP[e]); return; }
    wchar_t m[200]; _snwprintf(m, 200, T(L"NO_FILE"), EXTN[e]); m[199] = 0; H->status(m);
}
/* ---------------------------------------------------------------- 모두 표시 · 검색 (0.9.6a) */
static void showAll(void) {   /* 숨김 · 이름 거르기 · 우클릭 (관련 노드만 · 라이브러리 강조) 을 모두 풂 */
    for (int i = 0; i < NHID[MODE]; i++) free(HID[MODE][i]); NHID[MODE] = 0; FILTER[0] = 0; FOC[MODE][0] = 0;
    if (LIBHLM == MODE) { LIBHL[0] = 0; LIBHLM = -1; }
    if (OPTE) SetWindowTextW(OPTE, L""); rebuild(); H->status(T(L"SHOWN_ALL"));
}
static void findNode(int next) {   /* 머리 줄 검색: 이름에 글이 들어 있는 노드를 가운데로 (next = 다음 것) */
    wchar_t q[64]; GetWindowTextW(SRCH, q, 64); int n = NN;
    if (!q[0]) { FIND = -1; InvalidateRect(VW, NULL, FALSE); return; }
    for (int t = 0; t < n; t++) { int i = (FIND >= 0 && next ? FIND + 1 + t : t) % n;
        if (N[i].y > -50000 && hasI(N[i].name, q)) {
            FIND = i; LEFT = (int)((N[i].x + N[i].w / 2) * Z) - viewW() / 2; TOP = (int)((N[i].y + N[i].h / 2) * Z) - viewH() / 2; clampTop();
            InvalidateRect(VW, NULL, FALSE); return; } }
    FIND = -1; InvalidateRect(VW, NULL, FALSE);
    { wchar_t m[200]; _snwprintf(m, 200, T(NALL > NN ? L"FIND_NONE_HID" : L"FIND_NONE"), q); m[199] = 0; H->status(m); }
}
static LRESULT CALLBACK SrchProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {   /* Enter = 다음 · Esc = 지움 */
    if (msg == WM_KEYDOWN && wp == VK_RETURN) { findNode(1); return 0; }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { SetWindowTextW(h, L""); SetFocus(VW); return 0; }
    if (msg == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) InvalidateRect(VW, NULL, FALSE);
    return CallWindowProcW(OLDSRCH, h, msg, wp, lp);
}
/* ---------------------------------------------------------------- 표시 설정 창 (검색 · 숨기기) */
enum { OPT_EDIT = 101, OPT_LIST, OPT_ALL };
static void optFill(void) {   /* 목록 = 지금 보기의 모든 노드 중 검색에 맞는 것 · 체크 = 보임 */
    if (!OPTL || !IsWindowVisible(OPTW)) return;
    int top = (int)SendMessageW(OPTL, LB_GETTOPINDEX, 0, 0);
    SendMessageW(OPTL, WM_SETREDRAW, FALSE, 0); SendMessageW(OPTL, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < NALL; i++) if (hasI(ALL[i].label, FILTER)) { int k = (int)SendMessageW(OPTL, LB_ADDSTRING, 0, (LPARAM)ALL[i].label); if (k >= 0) SendMessageW(OPTL, LB_SETITEMDATA, k, i); }
    SendMessageW(OPTL, LB_SETTOPINDEX, top, 0); SendMessageW(OPTL, WM_SETREDRAW, TRUE, 0); InvalidateRect(OPTL, NULL, TRUE);
    SetWindowTextW(OPTW, T(MODE == 0 ? L"VIEW_TITLE_CODE" : L"VIEW_TITLE_PROJ"));
}
static void optLayout(HWND h) {
    RECT r; GetClientRect(h, &r); int m = S(10), eh = S(26), bh = S(28), hh = S(34);
    MoveWindow(OPTE, m, m, r.right - 2 * m, eh, TRUE);
    MoveWindow(OPTL, m, m + eh + S(8), r.right - 2 * m, r.bottom - (m + eh + S(8)) - bh - hh - S(12), TRUE);
    MoveWindow(OPTB, m, r.bottom - bh - hh - S(4), S(120), bh, TRUE);
    InvalidateRect(h, NULL, TRUE);
}
static LRESULT CALLBACK OptProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CLOSE: ShowWindow(h, SW_HIDE); return 0;
    case WM_SIZE: optLayout(h); return 0;
    case WM_ERASEBKGND: { RECT r; GetClientRect(h, &r); HBRUSH b = CreateSolidBrush(C(JDH_C_PANEL)); FillRect((HDC)wp, &r, b); DeleteObject(b);
        int bh = S(34); text((HDC)wp, FS, C(JDH_C_DIM), S(10), r.bottom - bh, r.right - S(20), bh, T(L"VIEW_HINT"), DT_LEFT | DT_WORDBREAK); return 1; }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: case WM_CTLCOLORSTATIC:
        if (OPTBR) DeleteObject(OPTBR); OPTBR = CreateSolidBrush(C(JDH_C_BG)); SetTextColor((HDC)wp, C(JDH_C_TEXT)); SetBkColor((HDC)wp, C(JDH_C_BG)); return (LRESULT)OPTBR;
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT *)lp)->itemHeight = S(24); return TRUE;
    case WM_DRAWITEM: { DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)lp; if (d->CtlID == OPT_ALL) {
            int dn = (d->itemState & ODS_SELECTED) != 0; box(d->hDC, d->rcItem.left, d->rcItem.top, d->rcItem.right - d->rcItem.left, d->rcItem.bottom - d->rcItem.top, dn ? C(JDH_C_PANEL2) : C(JDH_C_BG), C(JDH_C_LINE), S(5));
            text(d->hDC, FN, C(JDH_C_TEXT), d->rcItem.left, d->rcItem.top, d->rcItem.right - d->rcItem.left, d->rcItem.bottom - d->rcItem.top, T(L"SHOW_ALL"), DT_CENTER | DT_VCENTER | DT_SINGLELINE); return TRUE; }
        if ((int)d->itemID < 0) return TRUE;
        int ai = (int)SendMessageW(OPTL, LB_GETITEMDATA, d->itemID, 0); if (ai < 0 || ai >= NALL) return TRUE;
        RECT r = d->rcItem; HBRUSH b = CreateSolidBrush(C(JDH_C_BG)); FillRect(d->hDC, &r, b); DeleteObject(b);
        int on = !ALL[ai].hidden, bx = r.left + S(6), by = r.top + (r.bottom - r.top - S(14)) / 2;
        box(d->hDC, bx, by, S(14), S(14), on ? C(JDH_C_ACCENT) : C(JDH_C_BG), on ? C(JDH_C_ACCENT) : C(JDH_C_DIM), S(3));
        if (on) { line(d->hDC, bx + S(3), by + S(7), bx + S(6), by + S(10), C(JDH_C_BG), PS_SOLID, S(2)); line(d->hDC, bx + S(6), by + S(10), bx + S(11), by + S(4), C(JDH_C_BG), PS_SOLID, S(2)); }
        text(d->hDC, FN, on ? C(JDH_C_TEXT) : C(JDH_C_DIM), bx + S(22), r.top, r.right - bx - S(26), r.bottom - r.top, ALL[ai].label, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return TRUE; }
    case WM_COMMAND:
        if (LOWORD(wp) == OPT_EDIT && HIWORD(wp) == EN_CHANGE) { GetWindowTextW(OPTE, FILTER, 64); CENTER = 1; rebuild(); return 0; }
        if (LOWORD(wp) == OPT_ALL) { showAll(); return 0; }
        if (LOWORD(wp) == OPT_LIST && HIWORD(wp) == LBN_SELCHANGE) {   /* 한 번 누르면 보임 ↔ 숨김 (고름은 바로 풀어 같은 줄도 다시 누를 수 있게) */
            int k = (int)SendMessageW(OPTL, LB_GETCURSEL, 0, 0); SendMessageW(OPTL, LB_SETCURSEL, (WPARAM)-1, 0); if (k < 0) return 0;
            int ai = (int)SendMessageW(OPTL, LB_GETITEMDATA, k, 0); if (ai < 0 || ai >= NALL) return 0;
            hidSet(ALL[ai].key, !ALL[ai].hidden); rebuild(); return 0; }
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static void optOpen(void) {
    if (OPTW && IsWindowVisible(OPTW)) { ShowWindow(OPTW, SW_HIDE); return; }
    HINSTANCE hi = GetModuleHandleW(NULL);
    if (!OPTW) {
        WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = OptProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"JBStylerOpt"; RegisterClassExW(&wc);
        OPTW = CreateWindowExW(WS_EX_TOOLWINDOW, L"JBStylerOpt", T(L"VIEW_TITLE_CODE"), WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN, 0, 0, S(320), S(460), GetAncestor(SIDE, GA_ROOT), NULL, hi, NULL);
        OPTE = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10, OPTW, (HMENU)(INT_PTR)OPT_EDIT, hi, NULL);
        OPTL = CreateWindowExW(0, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT, 0, 0, 10, 10, OPTW, (HMENU)(INT_PTR)OPT_LIST, hi, NULL);
        OPTB = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 10, 10, OPTW, (HMENU)(INT_PTR)OPT_ALL, hi, NULL);
        SendMessageW(OPTE, WM_SETFONT, (WPARAM)FN, TRUE); SendMessageW(OPTL, WM_SETFONT, (WPARAM)FN, TRUE);
        SendMessageW(OPTE, 0x1501 /* EM_SETCUEBANNER */, TRUE, (LPARAM)T(L"SEARCH"));
        optLayout(OPTW);
    }
    RECT vr; GetWindowRect(VW, &vr); int w = S(320), x = vr.right - w - S(8); if (x < vr.left) x = vr.left;
    SetWindowPos(OPTW, HWND_TOP, x, vr.top + S(40), w, S(460), SWP_SHOWWINDOW);
    SetWindowTextW(OPTE, FILTER); optFill(); SetFocus(OPTE);
}
static LRESULT CALLBACK ViewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); paintView(dc); EndPaint(h, &ps); return 0; }
    case WM_CTLCOLOREDIT: if (SRCHBR) DeleteObject(SRCHBR); SRCHBR = CreateSolidBrush(C(JDH_C_BG)); SetTextColor((HDC)wp, C(JDH_C_TEXT)); SetBkColor((HDC)wp, C(JDH_C_BG)); return (LRESULT)SRCHBR;
    case WM_COMMAND: if ((HWND)lp == SRCH && HIWORD(wp) == EN_CHANGE) { FIND = -1; findNode(0); return 0; } break;
    case WM_SIZE: rebuild(); return 0;
    case WM_MOUSEWHEEL: { int dl = GET_WHEEL_DELTA_WPARAM(wp);   /* 휠 = 위아래 · Shift = 좌우 · Ctrl = 확대 · 축소 */
        if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) { POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)}; ScreenToClient(h, &p); if (p.y < S(64)) p.y = S(64); zoomAt(dl > 0 ? Z * 1.15f : Z / 1.15f, p.x, p.y); return 0; }
        if (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT) LEFT -= dl * S(60) / WHEEL_DELTA; else TOP -= dl * S(60) / WHEEL_DELTA;
        clampTop(); InvalidateRect(h, NULL, FALSE); return 0; }
    case WM_MOUSEHWHEEL: LEFT += GET_WHEEL_DELTA_WPARAM(wp) * S(60) / WHEEL_DELTA; clampTop(); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_MOUSEMOVE: { int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (SBDRAG >= 0) { RECT tr, th; if (sbRects(&tr, &th)) { int span = (tr.bottom - tr.top) - (th.bottom - th.top), vis = tr.bottom - tr.top; if (span > 0) { TOP = SBDRAG + (int)((long long)(y - SBY0) * (contH() - vis) / span); clampTop(); InvalidateRect(h, NULL, FALSE); } } return 0; }
        if (SBDRAGH >= 0) { RECT tr, th; if (sbRectsH(&tr, &th)) { int span = (tr.right - tr.left) - (th.right - th.left), vis = tr.right - tr.left; if (span > 0) { LEFT = SBDRAGH + (int)((long long)(x - SBX0) * (contW() - vis) / span); clampTop(); InvalidateRect(h, NULL, FALSE); } } return 0; }
        if (PAN) { LEFT = PANL - (x - PANX); TOP = PANT - (y - PANY); clampTop(); InvalidateRect(h, NULL, FALSE); return 0; }   /* 빈 곳을 끌어 움직임 */
        int k = y >= S(64) ? hitNode(x, y) : -1;
        if (k != HOV) { HOV = k; relCompute(); InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); return 0; }
    case WM_MOUSELEAVE: if (HOV != -1) { HOV = -1; relCompute(); InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_SETCURSOR: { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); if (p.y >= S(64) && hitNode(p.x, p.y) != -1) { SetCursor(LoadCursor(NULL, IDC_HAND)); return TRUE; } break; }
    case WM_LBUTTONDOWN: { int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        SetFocus(h);
        { POINT pt = {x, y}; if (PtInRect(&OPTBTN, pt)) { optOpen(); return 0; } if (PtInRect(&ZBTN, pt)) { Z = 1.0f; centerMain(); InvalidateRect(h, NULL, FALSE); return 0; } }
        if (y >= S(8) && y < S(32) && x >= S(10) && x < S(10) + S(152)) { int m = x < S(10) + S(76) ? 0 : 1; if (m != MODE) { MODE = m; TOP = LEFT = 0; CENTER = 1; rebuild(); } return 0; }
        if (y < S(64)) return 0;
        { RECT tr, th; if (sbRects(&tr, &th) && x >= tr.left) {   /* 스크롤 막대: 손잡이 = 끌기 · 홈 = 누른 자리가 손잡이 가운데가 되게 바로 */
            if (y < th.top || y >= th.bottom) { int vis = tr.bottom - tr.top, tl = th.bottom - th.top, span = vis - tl; if (span > 0) TOP = (int)((long long)(y - tr.top - tl / 2) * (contH() - vis) / span); clampTop(); }
            SBDRAG = TOP; SBY0 = y; SetCapture(h); InvalidateRect(h, NULL, FALSE); return 0; } }
        { RECT tr, th; if (sbRectsH(&tr, &th) && y >= tr.top && x < tr.right) {   /* 가로 스크롤 막대 */
            if (x < th.left || x >= th.right) { int vis = tr.right - tr.left, tl = th.right - th.left, span = vis - tl; if (span > 0) LEFT = (int)((long long)(x - tl / 2) * (contW() - vis) / span); clampTop(); }
            SBDRAGH = LEFT; SBX0 = x; SetCapture(h); InvalidateRect(h, NULL, FALSE); return 0; } }
        int k = hitNode(x, y); if (k <= -100000) { extOpen(-100000 - k); return 0; } if (k <= -2) { libOpen(-2 - k); return 0; } if (k < 0) { PAN = 1; PANX = x; PANY = y; PANL = LEFT; PANT = TOP; SetCapture(h); SetCursor(LoadCursor(NULL, IDC_SIZEALL)); return 0; }
        if (MODE == 1) { H->open(N[k].path); return 0; }
        /* 코드: 카드 안의 줄을 누르면 그 줄 · 머리면 카드 첫 줄 */
        int yy = (int)((y - S(64) + TOP) / Z), ln = N[k].line, ry = N[k].y + S(28) + (N[k].sig[0] ? S(18) : 0) + (N[k].nrow ? S(4) : 0);
        if (yy >= ry) { int r = (yy - ry) / S(19); if (r >= 0 && r < N[k].nrow) ln = R[N[k].row0 + r].line; }
        goLine(ln); return 0; }
    case WM_RBUTTONDOWN: { int x = (short)LOWORD(lp), y = (short)HIWORD(lp); if (y < S(64)) return 0;   /* 라이브러리 우클릭 = 그걸 쓰는 것만 강조 · 다시 (또는 빈 곳) = 풀기 */
        int k = hitNode(x, y); wchar_t key[MAX_PATH] = L"", nm[64] = L"";
        if (k >= 0 && !(MODE == 1 && N[k].depth == -2) && NKEY[k]) {   /* 0.9.6a: 노드 우클릭 = 그 노드와 이어진 노드만 · 그 노드를 다시 우클릭 (또는 빈 곳) = 모두 */
            wchar_t nmk[64]; wcsncpy(nmk, N[k].name, 63); nmk[63] = 0;
            if (wcscmp(FOC[MODE], NKEY[k])) { wcsncpy(FOC[MODE], NKEY[k], MAX_PATH - 1); FOC[MODE][MAX_PATH - 1] = 0; wchar_t m[200]; _snwprintf(m, 200, T(L"FOC_ON"), nmk); m[199] = 0; H->status(m); }
            else { FOC[MODE][0] = 0; H->status(T(L"FOC_OFF")); }
            rebuild(); return 0; }
        if (k == -1 && FOC[MODE][0]) { FOC[MODE][0] = 0; H->status(T(L"FOC_OFF")); rebuild(); }
        if (k <= -100000) return 0;
        if (MODE == 0 && k <= -2) { int c = -2 - k; wcscpy(key, LIBA[c][0] ? LIBA[c] : LIBS[c]); wcscpy(nm, LIBS[c]); }
        else if (MODE == 1 && k >= 0 && N[k].depth == -2) { wcscpy(key, N[k].path); wcscpy(nm, N[k].name); }
        if (key[0] && !(LIBHLM == MODE && !_wcsicmp(LIBHL, key))) { wcscpy(LIBHL, key); LIBHLM = MODE; wchar_t m[200]; _snwprintf(m, 200, T(L"HL_ON"), nm); m[199] = 0; H->status(m); }
        else if (LIBHL[0]) { LIBHL[0] = 0; LIBHLM = -1; H->status(T(L"HL_OFF")); }
        hlCompute(); InvalidateRect(h, NULL, FALSE); return 0; }
    case WM_MBUTTONDOWN: { SetFocus(h); PAN = 1; PANX = (short)LOWORD(lp); PANY = (short)HIWORD(lp); PANL = LEFT; PANT = TOP; SetCapture(h); return 0; }
    case WM_LBUTTONUP: case WM_MBUTTONUP: if (SBDRAG >= 0 || SBDRAGH >= 0 || PAN) { SBDRAG = SBDRAGH = -1; PAN = 0; ReleaseCapture(); InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_CAPTURECHANGED: if (SBDRAG >= 0 || SBDRAGH >= 0 || PAN) { SBDRAG = SBDRAGH = -1; PAN = 0; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_KEYDOWN:
        if (wp == 'F' && (GetKeyState(VK_CONTROL) & 0x8000) && SRCH && IsWindowVisible(SRCH)) { SetFocus(SRCH); SendMessageW(SRCH, EM_SETSEL, 0, -1); return 0; }   /* Ctrl+F = 검색 창 */
        if (wp == VK_OEM_PLUS || wp == VK_ADD || wp == VK_OEM_MINUS || wp == VK_SUBTRACT || wp == '0' || wp == VK_NUMPAD0) {   /* + − = 가운데 기준 확대 · 축소 · 0 = 100% */
            RECT r; GetClientRect(h, &r); int up = wp == VK_OEM_PLUS || wp == VK_ADD; if (wp == '0' || wp == VK_NUMPAD0) { Z = 1.0f; centerMain(); InvalidateRect(h, NULL, FALSE); return 0; }
            zoomAt(up ? Z * 1.15f : Z / 1.15f, viewW() / 2, S(64) + viewH() / 2); return 0; }
        if (wp == VK_LEFT || wp == VK_RIGHT) { LEFT += (wp == VK_RIGHT ? 1 : -1) * S(60); clampTop(); InvalidateRect(h, NULL, FALSE); return 0; }
        if (wp == VK_HOME) { centerMain(); InvalidateRect(h, NULL, FALSE); return 0; } else if (wp == VK_END) TOP = contH(); else if (wp == VK_PRIOR) TOP -= S(300); else if (wp == VK_NEXT) TOP += S(300); else if (wp == VK_F5) { rebuild(); return 0; } else break; clampTop(); InvalidateRect(h, NULL, FALSE); return 0;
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
    if (ev == JDH_EV_THEME) { InvalidateRect(VW, NULL, FALSE); if (OPTW) RedrawWindow(OPTW, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN); return; }
    if (ev == JDH_EV_OPTION) { if (!wcsncmp(arg, L"styler.", 7)) rebuild(); return; }
    if (!SIDE || !H->sideShown(SIDE)) return;
    if (ev == JDH_EV_TAB || ev == JDH_EV_OPEN) { if (MODE == 0) { TOP = LEFT = 0; LASTSUM = textSum(); rebuild(); } else InvalidateRect(VW, NULL, FALSE); }
    else if (ev == JDH_EV_SAVE || ev == JDH_EV_PROJECT) { if (ev == JDH_EV_PROJECT) CENTER = 1; rebuild(); }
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
    VW = CreateWindowExW(0, L"JBStylerView", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 10, 10, SIDE, NULL, wc.hInstance, NULL);
    SRCH = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, VW, NULL, wc.hInstance, NULL);
    if (SRCH) { SendMessageW(SRCH, WM_SETFONT, (WPARAM)FS, FALSE); SendMessageW(SRCH, 0x1501 /* EM_SETCUEBANNER */, TRUE, (LPARAM)T(L"FIND"));
        OLDSRCH = (WNDPROC)SetWindowLongPtrW(SRCH, GWLP_WNDPROC, (LONG_PTR)SrchProc); }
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
JDH_PLUGIN void jdh_plugin_stop(void) { if (OPTW) DestroyWindow(OPTW); if (OPTBR) DeleteObject(OPTBR); DeleteObject(FN); DeleteObject(FB); DeleteObject(FS); DeleteObject(FC); }
