/* Styler — 코드 · 프로젝트 도식 (JawBreaker Dev. 공식 플러그인 · OS 공통 칸 (0.10.1) · 오른쪽 사이드바)
 *   0.10.1: OS 공통 칸 (u* · cv* · UTF-8) 과 sdk/jdh_port.h 만 써서 다시 짬 — 같은 소스가 Windows · 리눅스 Dev. 에서 돎 (제작자 예제)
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
 *   만들기: jdh plugin build sdk/plugins/styler --all → jdh plugin pack sdk/plugins/styler
 */
#include "jdh_plugin.h"
#include "jdh_port.h"
#include <wchar.h>
#include <wctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static const JdhHost *H;
static const wchar_t *T(const wchar_t *key) {   /* 보이는 글 = lang/<언어>.json (uTr · UTF-8) → 안에서는 wchar_t (한 번 바꾼 것은 둠) */
    static struct { const wchar_t *k; const char *u; wchar_t *w; } C_[96]; static int n;
    char *ku = jpW2U(key); const char *u = jdhTrU(H, "styler", ku);
    for (int i = 0; i < n; i++) if (C_[i].k == key && C_[i].u == u) { free(ku); return C_[i].w; }
    wchar_t *w = jpU2W(u); free(ku); if (!w) return key; if (n < 96) { C_[n].k = key; C_[n].u = u; C_[n].w = w; n++; } return w;
}   /* 보이는 글 = lang\<언어>.json (0.9.5) */
static wchar_t *hTextW(void) { char *u = H->uText(); if (!u) return NULL; wchar_t *w = jpU2W(u); H->free(u); return w; }   /* 지금 탭 글 (free) */
static const wchar_t *hFileW(void) { static wchar_t *w; free(w); w = jpU2W(H->uFile()); return w ? w : L""; }
static const wchar_t *hProjW(void) { static wchar_t *w; free(w); w = jpU2W(H->uProject()); return w ? w : L""; }
static void hStatusW(const wchar_t *s) { char *u = jpW2U(s); H->uStatus(u); free(u); }
static int hOpenW(const wchar_t *p) { char *u = jpW2U(p); int r = H->uOpen(u); free(u); return r; }
static int SIDE, VWW, VHH, SCL = 100;   /* 사이드바 cv 번호 · 그 크기 · 화면 배율 % */
typedef struct { int kind, px; } Fnt;   /* 글꼴 = 종류 (JDH_F_*) · 크기 (100 % 기준 px) — 확대하면 cvFont 로 그 크기 */
static Fnt FN = { JDH_F_UI, 13 }, FB = { JDH_F_BOLD, 13 }, FC = { JDH_F_CODE, 12 }, FS = { JDH_F_UI, 12 };
static int MODE, TOP, CONTH, HOV = -1, SBDRAG = -1, SBY0;   /* SBDRAG = 끌기 시작 때의 TOP (-1 = 끌지 않음) */   /* MODE 0 = 코드 · 1 = 프로젝트 · TOP = 스크롤 · CONTH = 그림 높이 */
static unsigned long LASTSUM; static int QUIET, DIRTY;   /* QUIET = 글이 그대로인 타이머 번 수 (250 ms 마다) */
static int LEFT, CONTW, LAYW, SBDRAGH = -1, SBX0, PAN, PANX, PANY, PANL, PANT, CENTER = 1;   /* 0.9.5a: 좌우 스크롤 · 그림 폭 · 끌어 움직이기 · CENTER = 다음에 지을 때 main 으로 */
static float Z = 1.0f, VIS0, VIS1;   /* 확대 배율 · 그릴 때 보이는 그림 y 범위 (그림 좌표) */
static RECT ZBTN; static int SRCHL;                    /* 머리의 「100%」 */
static int S(int v) { return (v * SCL + (v >= 0 ? 50 : -50)) / 100; }
#define SBW S(10)   /* 오른쪽 스크롤 막대 폭 */
/* 표시 설정 (설정 창 「표시」 탭 · host->option) */
static int O_FLOW = 1, O_CALL = 1, O_VAR = 1, O_LIB = 1, O_LONE = 1, O_SIG = 1;
static int opt(const char *k) { return H->uOptGet(k); }
static void optRead(void) { O_FLOW = opt("styler.flow"); O_CALL = opt("styler.calls"); O_VAR = opt("styler.vars"); O_LIB = opt("styler.libs"); O_LONE = opt("styler.lone"); O_SIG = opt("styler.sig"); }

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
static int OPTON, OPTTOP; static RECT OPTBTN, OPTR, OPTFIELD, OPTALL;   /* 「표시」 칸 (사이드바 안에 겹쳐 그림 · 0.10.1) */
static wchar_t FOC[2][MAX_PATH];   /* 노드 우클릭 = 그 노드와 이어진 노드 밖은 투명도 0.8 (위치 그대로 · 0.10.1 · 보기마다 · 키 = ALL.key) */
static wchar_t *NKEY[MAXN];   /* 보이는 노드 → ALL 키 */
static wchar_t SQ[64]; static RECT SRCHR; static int FIND = -1;   /* 머리 줄 검색 (누르면 uAsk) · 찾은 노드 */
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
    Row *r = &R[NR++]; r->line = line; r->depth = depth; r->tgt = -1; r->kind = 0; r->ext = -1; memset(&r->xr, 0, sizeof r->xr); wcsncpy(r->txt, t, 95); r->txt[95] = 0; N[node].nrow++;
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
static int langOf(const wchar_t *path) {   /* 0 = JB · 1 = C 계열 (C · C++ · JS · TS) · 2 = Python · -1 = 모름 — 상호 운용은 C · C++ · Python (C# 은 0.10.1 부터 뺌) */
    const wchar_t *d = wcsrchr(path, L'.'); if (!d) return -1;
    if (!jpIcmp(d, L".jb") || !jpIcmp(d, L".jbl")) return 0;
    if (!jpIcmp(d, L".py")) return 2;
    static const wchar_t *C[] = {L".c", L".h", L".cpp", L".hpp", L".cc", L".cxx", L".hh", L".js", L".mjs", L".cjs", L".ts", NULL};
    for (int i = 0; C[i]; i++) if (!jpIcmp(d, C[i])) return 1;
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
    const wchar_t *path = hFileW(); int lang = langOf(path);
    if (!path[0]) { wcscpy(NOTE, T(L"NO_TAB")); return; }
    { const wchar_t *b = wcsrchr(path, JP_SEP); wcsncpy(HEAD, b ? b + 1 : path, 159); }
    if (lang < 0) { wcscpy(NOTE, T(L"NO_KIND")); return; }
    wchar_t *t = hTextW(); if (!t) return;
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
            if (*q == L'"' || startsW(q, L"c") || startsW(q, L"cpp") || startsW(q, L"python")) { wchar_t qp[MAX_PATH]; if (quoted(s, qp, MAX_PATH)) { const wchar_t *bn = wcsrchr(qp, L'/'); wcsncpy(lb, bn ? bn + 1 : qp, 47); lb[47] = 0; wcscpy(LIBP[NLIB], qp); k = 1; } }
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
    if (lang == 0) { const wchar_t *pr = hProjW(); wchar_t dir[MAX_PATH]; wcsncpy(dir, path, MAX_PATH - 1); dir[MAX_PATH - 1] = 0; { wchar_t *b = wcsrchr(dir, JP_SEP); if (b) *b = 0; }
        static const wchar_t *XW[] = {L"setup", L"deBug", L"sendto", L"extends", NULL};
        for (int i = 0; i < NR && NEXT_ < MAXX; i++) { Row *r = &R[i]; if (r->kind == 1) continue;
            for (int w = 0; XW[w]; w++) { const wchar_t *at = callAt(r->txt, XW[w]); wchar_t q[MAX_PATH]; if (!at || !quoted(at, q, MAX_PATH) || !q[0]) continue;
                for (wchar_t *z = q; *z; z++) if (*z == L'/' || *z == L'\\') *z = JP_SEP;
                wchar_t full[MAX_PATH] = L"", t2[MAX_PATH]; const wchar_t *base[2] = {pr, dir};
                for (int bi = 0; bi < 2 && !full[0]; bi++) { if (!base[bi] || !base[bi][0]) continue; swprintf(t2, MAX_PATH, L"%ls" JP_SEPS L"%ls", base[bi], q); t2[MAX_PATH - 1] = 0;
                    if (!wcsrchr(q, L'.')) wcsncat(t2, L".jb", MAX_PATH - 1 - wcslen(t2));
                    wchar_t g[MAX_PATH]; jpNorm(t2, g); if (jpExists(g)) wcscpy(full, g); }
                int e = NEXT_++; wcscpy(EXTP[e], full); { const wchar_t *bn = wcsrchr(q, JP_SEP); wcsncpy(EXTN[e], bn ? bn + 1 : q, 63); EXTN[e][63] = 0; }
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
    swprintf(HEAD + wcslen(HEAD), 160 - wcslen(HEAD), lang == 0 ? T(L"HEAD_JB") : T(L"HEAD_C"), lang == 0 ? runs : fns, lang == 0 ? fns : n, n);
    free(t);
}

/* ---------------------------------------------------------------- 프로젝트 보기 */
static wchar_t ROOT[MAX_PATH]; static int RL;
#define readW jpReadW
static int scanOne(const wchar_t *nm, const wchar_t *full, int isDir, void *ud) {
    int lvl = (int)(intptr_t)ud; if (nm[0] == L'.') return 1; if (NN >= MAXN) return 0;
    if (isDir) {
        static const wchar_t *SKIP[] = {L"build", L"node_modules", L"__pycache__", L"ext", L"data", L"site", L"www", NULL}; int sk = 0;
        for (int i = 0; SKIP[i]; i++) if (!jpIcmp(nm, SKIP[i])) sk = 1; size_t L = wcslen(nm); if (L > 5 && !jpIcmp(nm + L - 5, L"_data")) sk = 1;
        if (!sk && lvl < 6) jpDirEach(full, scanOne, (void *)(intptr_t)(lvl + 1)); return 1;
    }
    if (langOf(nm) < 0) return 1;
    int k = nodeAdd(K_FILE, 0, nm, NULL); if (k < 0) return 0;
    wcsncpy(N[k].path, full, MAX_PATH - 1);
    { const wchar_t *rel = full + RL + 1; const wchar_t *sl = wcsrchr(rel, JP_SEP); if (sl) { int m = (int)(sl - rel); if (m > 159) m = 159; wcsncpy(N[k].sig, rel, m); N[k].sig[m] = 0; } }
    return 1;
}
static void scanDir(const wchar_t *dir, int lvl) { if (lvl > 6 || NN >= MAXN) return; jpDirEach(dir, scanOne, (void *)(intptr_t)lvl); }
static int fileByRel(const wchar_t *base, const wchar_t *rel) {   /* base 폴더 기준 (없으면 프로젝트 맨 위) 의 상대 경로 → 상자 */
    wchar_t want[MAX_PATH], tmp[MAX_PATH]; swprintf(tmp, MAX_PATH, L"%ls" JP_SEPS L"%ls", base, rel); jpNorm(tmp, want);
    for (int i = 0; i < NN; i++) if (!jpIcmp(N[i].path, want)) return i;
    return -1;
}
static void dirOf(const wchar_t *p, wchar_t *o) { wcsncpy(o, p, MAX_PATH - 1); o[MAX_PATH - 1] = 0; wchar_t *s = wcsrchr(o, JP_SEP); if (s) *s = 0; }
static void buildProject(void) {
    stEnsure();
    NN = NR = NE = NLIB = NUE = 0; HEAD[0] = NOTE[0] = 0;
    const wchar_t *pr = hProjW(); if (!pr[0]) { wcscpy(NOTE, T(L"NO_PROJECT")); return; }
    wcsncpy(ROOT, pr, MAX_PATH - 1); RL = (int)wcslen(ROOT); while (RL && ROOT[RL - 1] == JP_SEP) ROOT[--RL] = 0;
    scanDir(ROOT, 0);
    if (!NN) { wcscpy(NOTE, T(L"NO_CODE")); return; }
    /* main (project.jbs) */
    int mainN = -1; { wchar_t jp[MAX_PATH]; swprintf(jp, MAX_PATH, L"%ls" JP_SEPS L"project.jbs", ROOT); wchar_t *j = readW(jp);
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
                if (mod) { wchar_t m[MAX_PATH]; int a = 0; while ((isId(mod[a]) || mod[a] == L'.') && a < 200) { m[a] = mod[a] == L'.' ? JP_SEP : mod[a]; a++; } m[a] = 0;
                    if (a) { wchar_t f[MAX_PATH]; const wchar_t *mm = m; while (*mm == JP_SEP) mm++; swprintf(f, MAX_PATH, L"%ls.py", mm); int j = fileByRel(dir, f); if (j < 0) j = fileByRel(ROOT, f); if (j < 0) { swprintf(f, MAX_PATH, L"lib" JP_SEPS L"%ls.py", mm); j = fileByRel(ROOT, f); } edgeAdd(i, j, 2); } }
            } else {
                if (*p == L'#' && wcsstr(p, L"include") && quoted(L[k], q, MAX_PATH)) edgeAdd(i, fileByRel(dir, q), 2);
                const wchar_t *rq = wcsstr(L[k], L"require("), *im = startsW(p, L"import") || startsW(p, L"export") ? wcsstr(L[k], L"from") : NULL;
                const wchar_t *src = rq ? rq : im;
                if (src && quoted(src, q, MAX_PATH) && q[0] == L'.') { int j = fileByRel(dir, q); static const wchar_t *EX[] = {L".js", L".mjs", L".ts", JP_SEPS L"index.js", NULL};
                    for (int e = 0; j < 0 && EX[e]; e++) { wchar_t qq[MAX_PATH]; swprintf(qq, MAX_PATH, L"%ls%ls", q, EX[e]); j = fileByRel(dir, qq); } edgeAdd(i, j, 2); }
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
    { const wchar_t *b = wcsrchr(ROOT, JP_SEP); swprintf(HEAD, 160, T(L"HEAD_PROJ"), b ? b + 1 : ROOT, NN, NE, lone ? L"" : L""); }
    if (mainN < 0) wcscpy(NOTE, T(L"NO_MAIN"));
}

/* ---------------------------------------------------------------- 배치 */
static int MAINN = -1;
static int tw(Fnt f, const wchar_t *s);
static void placeCode(int W) {
    int x = S(12), y = S(8), w = W - S(12) - S(34);   /* 오른쪽 34 = 부르기 줄 자리 */
    if (NLIB) {   /* Use 한 라이브러리: 작은 이름표 줄 */
        int cx = x; y += S(18);
        for (int i = 0; i < NLIB; i++) { int bw = tw(FS, LIBS[i]) + S(14); if (cx + bw > x + w && cx > x) { cx = x; y += S(24); } cx += bw + S(6); }
        y += S(30);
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
static int grpCmp(int a, int b) { int c = wcscmp(N[a].grp, N[b].grp); if (c) return c; return jpIcmp(N[a].name, N[b].name); }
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
      /* (0.10.1 · 사용자: 멀리 떨어진 상자로 화면을 가로지르는 긴 줄) 다듬기 → (0.10.2 · 사용자: 줄이 다른 상자를 지나가고 서로 얽힘)
         상자마다 이어진 줄의 값 = 길이 + 지나가는 다른 상자 × 2.5 + 다른 줄과 엇갈림 × 1.2 — 더 작은 빈 칸이 있으면 옮김 (몇 번 되풀이 · main 은 그대로) */
      { static int UA[MAXR], UB[MAXR]; int nu = 0;   /* 겹친 줄 (부르기 · setup · 변수 …) 은 한 번만 */
        for (int e = 0; e < NE; e++) { int a = E[e].a, b = E[e].b; if (a == b || a < 0 || b < 0 || !PS[a] || !PS[b]) continue; if (a > b) { int t = a; a = b; b = t; }
            int dup = 0; for (int q = 0; q < nu; q++) if (UA[q] == a && UB[q] == b) { dup = 1; break; } if (!dup && nu < MAXR) { UA[nu] = a; UB[nu] = b; nu++; } }
        static short OCC[160][160]; for (int yy = 0; yy < 160; yy++) for (int xx = 0; xx < 160; xx++) OCC[yy][xx] = -1;
        #define OCCAT(X, Y) ((X) + 80 >= 0 && (X) + 80 < 160 && (Y) + 80 >= 0 && (Y) + 80 < 160 ? OCC[(Y) + 80][(X) + 80] : -1)
        for (int k = 0; k < nk; k++) { int i = ord[k]; if (PX[i] + 80 >= 0 && PX[i] + 80 < 160 && PY[i] + 80 >= 0 && PY[i] + 80 < 160) OCC[PY[i] + 80][PX[i] + 80] = (short)i; }
        double sxk = (double)cw / chh, hx = bw * 0.5 / cw + 0.04, hy = bh * 0.5 / chh + 0.04;   /* 상자 반 너비 · 높이 (칸 단위) */
        for (int it = 0; it < 10; it++) { int moved = 0;
          for (int k = 0; k < nk; k++) { int i = ord[k]; if (i == ctr) continue; double sx = 0, sy = 0; int nn = 0;
            for (int q = 0; q < nu; q++) { int o = UA[q] == i ? UB[q] : UB[q] == i ? UA[q] : -1; if (o < 0) continue; sx += PX[o]; sy += PY[o]; nn++; }
            if (!nn) continue;
            double cost[1]; int fx = PX[i], fy = PY[i]; double best = 1e18;
            for (int pass = 0; pass < 2; pass++) {
              int bx = pass ? (int)floor(sx / nn + 0.5) : PX[i], by = pass ? (int)floor(sy / nn + 0.5) : PY[i];
              for (int r = 0; r < (pass ? 6 : 3); r++) for (int yy = by - r; yy <= by + r; yy++) for (int xx = bx - r; xx <= bx + r; xx++) {
                if (abs(xx - bx) != r && abs(yy - by) != r) continue;
                int oc = OCCAT(xx, yy); if (oc >= 0 && oc != i) continue; if (xx + 80 < 0 || xx + 80 >= 160 || yy + 80 < 0 || yy + 80 >= 160) continue;
                double c = 0;
                for (int q = 0; q < nu; q++) { int o = UA[q] == i ? UB[q] : UB[q] == i ? UA[q] : -1; if (o < 0) continue;
                    double ax = xx, ay = yy, ox = PX[o], oy = PY[o], ddx = (ax - ox) * sxk, ddy = ay - oy; c += sqrt(ddx * ddx + ddy * ddy);
                    int x0 = (int)fmin(ax, ox), x1 = (int)fmax(ax, ox), y0 = (int)fmin(ay, oy), y1 = (int)fmax(ay, oy);   /* 지나가는 상자 */
                    for (int cy_ = y0; cy_ <= y1; cy_++) for (int cx_ = x0; cx_ <= x1; cx_++) { int b = OCCAT(cx_, cy_); if (b < 0 || b == i || b == o) continue;
                        double t0 = 0, t1 = 1, dxs = ox - ax, dys = oy - ay, p[4] = {-dxs, dxs, -dys, dys}, qv[4] = {ax - (cx_ - hx), (cx_ + hx) - ax, ay - (cy_ - hy), (cy_ + hy) - ay}; int hit = 1;
                        for (int e = 0; e < 4 && hit; e++) { if (fabs(p[e]) < 1e-12) { if (qv[e] < 0) hit = 0; } else { double t = qv[e] / p[e]; if (p[e] < 0) { if (t > t0) t0 = t; } else { if (t < t1) t1 = t; } if (t0 > t1) hit = 0; } }
                        if (hit) c += 2.5; }
                    for (int w = 0; w < nu; w++) { int a2 = UA[w], b2 = UB[w]; if (a2 == i || b2 == i || a2 == o || b2 == o) continue;   /* 엇갈림 */
                        double px1 = PX[a2], py1 = PY[a2], px2 = PX[b2], py2 = PY[b2];
                        double d1 = (ox - ax) * (py1 - ay) - (oy - ay) * (px1 - ax), d2 = (ox - ax) * (py2 - ay) - (oy - ay) * (px2 - ax), d3 = (px2 - px1) * (ay - py1) - (py2 - py1) * (ax - px1), d4 = (px2 - px1) * (oy - py1) - (py2 - py1) * (ox - px1);
                        if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0))) c += 1.2; } }
                if (xx == PX[i] && yy == PY[i]) c -= 0.3;   /* 그대로 있기를 조금 더 좋아함 (흔들림 없게) */
                if (c < best) { best = c; fx = xx; fy = yy; } } }
            (void)cost;
            if (fx != PX[i] || fy != PY[i]) { if (OCCAT(PX[i], PY[i]) == i) OCC[PY[i] + 80][PX[i] + 80] = -1; OCC[fy + 80][fx + 80] = (short)i; gx[k] = fx; gy[k] = fy; PX[i] = fx; PY[i] = fy; moved++; } }
          if (!moved) break; }
        #undef OCCAT
      }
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

/* ---------------------------------------------------------------- 그리기 (OS 공통 cv* · 0.10.1) */
#ifndef GetRValue
#define GetRValue(c) ((int)((c) & 255))
#define GetGValue(c) ((int)(((c) >> 8) & 255))
#define GetBValue(c) ((int)(((c) >> 16) & 255))
#endif
typedef JdhColor Col;
static JdhCanvas *CV;                     /* 그리는 중인 대상 (그리기 함수 안에서만) */
static double DZ = 1; static int DOX, DOY; /* 지금 변환: 화면 = 그림 × DZ + (DOX, DOY) — 확대 · 축소 · 스크롤 */
static int X_(double x) { return (int)floor(x * DZ + DOX + 0.5); }
static int Y_(double y) { return (int)floor(y * DZ + DOY + 0.5); }
static int L_(double v) { int r = (int)floor(v * DZ + 0.5); return r; }
static int fid(Fnt f) { int px = (int)(S(f.px) * DZ + 0.5); if (px < 5) px = 5; return H->cvFont(f.kind, px); }
static int tw(Fnt f, const wchar_t *s) { char *u = jpW2U(s); int w = u ? H->cvTextW(CV, u, H->cvFont(f.kind, S(f.px))) : 0; free(u); return w; }   /* 100 % 크기의 글 너비 */
enum { TL = 0, TC = 1, TR = 2, TV = 4, TE = 8, TWB = 16 };   /* 글 놓기: 가운데 · 오른쪽 · 세로 가운데 · 넘치면 … · 줄 바꿈 */
static int hasSurr(const wchar_t *s) { (void)s; return 0; }
static void text(Fnt f, Col c, double x, double y, double w, double h, const wchar_t *s, int fl) {
    if (!s || !*s) return; int id = fid(f), X = X_(x), Y = Y_(y), Wd = L_(w), Ht = L_(h), lh = H->cvLineH(CV, id); (void)hasSurr;
    if (fl & TWB) {   /* 낱말 단위 줄 바꿈 */
        char *u = jpW2U(s); if (!u) return; int yy = Y; char *p = u;
        while (*p && yy < Y + Ht) { char *best = NULL, *q = p; char save;
            for (;;) { char *sp = strchr(q, ' '); char *end = sp ? sp : q + strlen(q); save = *end; *end = 0; int ww = H->cvTextW(CV, p, id); *end = save; if (ww <= Wd || !best) best = end; if (ww > Wd || !sp) break; q = sp + 1; }
            save = *best; *best = 0; H->cvText(CV, X, yy, p, c, id); *best = save; yy += lh; p = best; while (*p == ' ') p++; }
        free(u); return; }
    char *u = jpW2U(s); if (!u) return; int ww = H->cvTextW(CV, u, id);
    if ((fl & TE) && ww > Wd) {   /* 넘치면 줄이고 … */
        size_t n = strlen(u); char *b = malloc(n + 4); if (!b) { free(u); return; }
        size_t lo = 0, hi = n; while (lo < hi) { size_t m = (lo + hi + 1) / 2; while (m > 0 && ((unsigned char)u[m] & 0xC0) == 0x80) m--; memcpy(b, u, m); memcpy(b + m, "\xE2\x80\xA6", 4); if (H->cvTextW(CV, b, id) <= Wd) { if (m == lo) break; lo = m; } else { if (m == 0) break; hi = m - 1; while (hi > 0 && ((unsigned char)u[hi] & 0xC0) == 0x80) hi--; } }
        memcpy(b, u, lo); memcpy(b + lo, "\xE2\x80\xA6", 4); free(u); u = b; ww = H->cvTextW(CV, u, id); }
    int tx = fl & TC ? X + (Wd - ww) / 2 : fl & TR ? X + Wd - ww : X, ty = fl & TV ? Y + (Ht - lh) / 2 : Y;
    H->cvText(CV, tx, ty, u, c, id); free(u);
}
static Col C(int w) { return H->color(w); }
static Col mixC(Col a, Col b, int pct) { return RGB((GetRValue(a) * (100 - pct) + GetRValue(b) * pct) / 100, (GetGValue(a) * (100 - pct) + GetGValue(b) * pct) / 100, (GetBValue(a) * (100 - pct) + GetBValue(b) * pct) / 100); }
static void box(double x, double y, double w, double h, Col fill, Col ln, int r) { H->cvRound(CV, X_(x), Y_(y), L_(w), L_(h), L_(r) / 2, fill, ln); }
static void fillR(double x, double y, double w, double h, Col c) { H->cvFill(CV, X_(x), Y_(y), L_(w), L_(h), c); }
enum { LS_SOLID, LS_DASH, LS_DOT };
static void line(double x1, double y1, double x2, double y2, Col c, int style, int wd) {
    int a = X_(x1), b = Y_(y1), e = X_(x2), f = Y_(y2), w = L_(wd); if (w < 1) w = 1;
    if (style == LS_SOLID) { if (w == 1) H->cvLine(CV, a, b, e, f, c); else H->cvLineT(CV, a, b, e, f, w, c); return; }
    double dx = e - a, dy = f - b, L = sqrt(dx * dx + dy * dy); if (L < 1) return; double on = style == LS_DASH ? S(6) : S(1) + 1, off = style == LS_DASH ? S(4) : S(2);
    for (double t = 0; t < L; t += on + off) { double t2 = t + on > L ? L : t + on; H->cvLineT(CV, (int)(a + dx * t / L), (int)(b + dy * t / L), (int)(a + dx * t2 / L), (int)(b + dy * t2 / L), w, c); }
}
static void tri(double x0, double y0, double x1, double y1, double x2, double y2, Col c) { int p[6] = { X_(x0), Y_(y0), X_(x1), Y_(y1), X_(x2), Y_(y2) }; H->cvPoly(CV, p, 3, c, c); }
static void arrowHead(double x, double y, int dir, Col c) {   /* dir 0 = 아래 · 1 = 왼쪽 · 2 = 오른쪽 */
    double a = S(4);
    if (dir == 0) tri(x - a, y - a - 1, x + a, y - a - 1, x, y, c); else if (dir == 1) tri(x + a + 1, y - a, x + a + 1, y + a, x, y, c); else tri(x - a - 1, y - a, x - a - 1, y + a, x, y, c);
}
static void arrowAt(double x, double y, double ux, double uy, Col c) { double a = S(4); tri(x - ux * a * 2 - uy * a, y - uy * a * 2 + ux * a, x - ux * a * 2 + uy * a, y - uy * a * 2 - ux * a, x, y, c); }
static int contH(void) { return (int)(CONTH * Z); }   /* 화면 픽셀로 본 그림 크기 (확대 배율 곱) */
static int contW(void) { return (int)(CONTW * Z); }
static int viewW(void) { return VWW - SBW; }
static int viewH(void) { return VHH - S(64) - (contW() > VWW - SBW ? SBW : 0); }
static void rset(RECT *r, int l, int t, int rr, int b) { r->left = l; r->top = t; r->right = rr; r->bottom = b; }
static int inR(const RECT *r, int x, int y) { return x >= r->left && x < r->right && y >= r->top && y < r->bottom; }
static int sbRects(RECT *track, RECT *thumb) {   /* 세로 스크롤 막대의 홈 · 손잡이 (창 좌표) · 넘치지 않으면 0 */
    int top = S(64), vis = viewH(), ch = contH(); if (vis <= 0 || ch <= vis) return 0;
    rset(track, VWW - SBW, top, VWW, top + vis);
    int th = (int)((long long)vis * vis / ch); if (th < S(24)) th = S(24); int span = vis - th, mx = ch - vis, ty = top + (mx > 0 ? (int)((long long)span * TOP / mx) : 0);
    rset(thumb, VWW - SBW, ty, VWW, ty + th); return 1;
}
static int sbRectsH(RECT *track, RECT *thumb) {   /* 가로 스크롤 막대 (그림이 옆으로 넘칠 때) */
    int vis = viewW(), cw = contW(); if (vis <= 0 || cw <= vis) return 0;
    rset(track, 0, VHH - SBW, vis, VHH);
    int t = (int)((long long)vis * vis / cw); if (t < S(24)) t = S(24); int span = vis - t, mx = cw - vis, tx = mx > 0 ? (int)((long long)span * LEFT / mx) : 0;
    rset(thumb, tx, VHH - SBW, tx + t, VHH); return 1;
}
static void relCompute(void) {
    memset(REL, 0, sizeof REL); if (HOV < 0) return;
    for (int e = 0; e < NE; e++) { if (E[e].a == HOV) REL[E[e].b] = 1; else if (E[e].b == HOV) REL[E[e].a] = 1; }
    if (MODE == 1) for (int e = 0; e < NUE; e++) { if (UE[e].a == HOV) REL[UE[e].b] = 1; else if (UE[e].b == HOV) REL[UE[e].a] = 1; }
}
static void boxExit(const Node *n, double dx, double dy, double *ox, double *oy) {   /* 상자 가운데에서 (dx, dy) 쪽으로 나가는 테두리 점 */
    double hw = n->w / 2.0 + S(3), hh = n->h / 2.0 + S(3), t = 1e9;
    if (dx != 0) { double k = hw / fabs(dx); if (k < t) t = k; } if (dy != 0) { double k = hh / fabs(dy); if (k < t) t = k; } if (t > 1e8) t = 0;
    *ox = n->x + n->w / 2.0 + dx * t; *oy = n->y + n->h / 2.0 + dy * t;
}
static void drawGroups(void) {   /* //styler.group = 이름 — 같은 이름의 노드를 사각형으로 */
    static const int pal[5] = {JDH_C_ACCENT, JDH_C_TYPE, JDH_C_STRING, JDH_C_NUMBER, JDH_C_KEYWORD};
    Col bg = C(JDH_C_BG); int ng = 0;
    for (int i = 0; i < NN; i++) {
        if (!N[i].grp[0] || N[i].y < -50000) continue; int first = 1; for (int j = 0; j < i; j++) if (N[j].y > -50000 && !wcscmp(N[j].grp, N[i].grp)) { first = 0; break; } if (!first) continue;
        int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
        for (int j = i; j < NN; j++) if (N[j].y > -50000 && !wcscmp(N[j].grp, N[i].grp)) { if (N[j].x < x0) x0 = N[j].x; if (N[j].y < y0) y0 = N[j].y; if (N[j].x + N[j].w > x1) x1 = N[j].x + N[j].w; if (N[j].y + N[j].h > y1) y1 = N[j].y + N[j].h; }
        Col c = C(pal[ng++ % 5]); int pd = S(8), top = S(18);
        if (y1 + pd < VIS0 || y0 - pd - top > VIS1) continue;
        double gx = x0 - pd, gy = y0 - pd - top, gw = x1 - x0 + 2 * pd, gh = y1 - y0 + 2 * pd + top;
        box(gx, gy, gw, gh, mixC(bg, c, 7), JDH_NOCOLOR, S(10));
        Col dc = mixC(bg, c, 70); line(gx, gy, gx + gw, gy, dc, LS_DASH, 1); line(gx, gy + gh, gx + gw, gy + gh, dc, LS_DASH, 1); line(gx, gy, gx, gy + gh, dc, LS_DASH, 1); line(gx + gw, gy, gx + gw, gy + gh, dc, LS_DASH, 1);
        text(FS, c, gx + S(8), gy, gw - S(16), top, N[i].grp, TV | TE);
    }
}
static unsigned char FON[MAXN]; static int FOCI = -1;   /* 노드 우클릭: 위치는 그대로 · 그 노드와 바로 이어진 노드 밖은 흐리게 (FON = 1 이어짐) */
static int focOff(int i) { return FOCI >= 0 && !FON[i]; }
static int focEdgeOff(int a, int b) { return FOCI >= 0 && a != FOCI && b != FOCI; }
static void focDim(int y0) {   /* 이어지지 않은 상자 위에 바탕색을 90 % 로 덮음 (0.10.2 · 사용자: 「투명도 0.9」) */
    if (FOCI < 0) return;
    for (int i = 0; i < NN; i++) { if (!focOff(i)) continue; Node *n = &N[i]; int y = n->y + y0; if (n->y < -50000 || y > VIS1 || y + n->h < VIS0) continue;
        H->cvAlpha(CV, X_(n->x - 1), Y_(y - 1), L_(n->w + 2), L_(n->h + 2), C(JDH_C_BG), 230); }
}
static int related(int e) { return HOV >= 0 && (E[e].a == HOV || E[e].b == HOV); }   /* HOV = 상자 · -1 = 없음 · -2 - i = Use 이름표 i */
/* (0.10.2 · 사용자: 「우클릭하면 그 노드 화살표 강조 · 다른 노드에 안 가려지게」) pass 0 = 상자 밑 (우클릭한 노드의 줄은 건너뜀) · pass 1 = 흐리게 덮은 뒤 그 줄만 강조색 · 굵게 맨 위로 */
static int focEdge(int e) { return FOCI >= 0 && (E[e].a == FOCI || E[e].b == FOCI); }
static void codeEdges(int W, int y0, int pass) {
    Col bg = C(JDH_C_BG), dm = C(JDH_C_DIM); int laneX0 = W - S(30);
    for (int e = 0; e < NE; e++) {
        if (focEdge(e) != pass) continue;
        Node *a = &N[E[e].a], *b = &N[E[e].b]; int lx = laneX0 + (e % 5) * S(5);
        Col c = related(e) || pass ? C(JDH_C_KEYWORD) : mixC(bg, dm, 55); int wd = related(e) || pass ? S(2) : 1;
        if (!pass && HLON && !related(e) && !(HLN[E[e].a] && HLN[E[e].b])) c = mixC(bg, dm, 22);
        if (focEdgeOff(E[e].a, E[e].b)) c = mixC(bg, c, 20);
        int ya = a->y + y0 + S(15) + (e % 3) * S(4), yb = b->y + y0 + S(15);
        line(a->x + a->w, ya, lx, ya, c, LS_SOLID, wd); line(lx, ya, lx, yb, c, LS_SOLID, wd); line(lx, yb, b->x + b->w + S(5), yb, c, LS_SOLID, wd); arrowHead(b->x + b->w + 1, yb, 1, c);
    }
}
static void projEdges(int y0, int pass) {
    Col bg = C(JDH_C_BG), dm = C(JDH_C_DIM);
    for (int e = 0; e < NE; e++) {
        if (focEdge(e) != pass) continue;
        Node *a = &N[E[e].a], *b = &N[E[e].b]; if (a->y < -50000 || b->y < -50000) continue; int rel = related(e) || pass;
        Col c = rel ? C(JDH_C_ACCENT) : mixC(bg, dm, 50); int wd = rel ? S(2) : 1;
        if (E[e].kind == 4) { c = rel ? C(JDH_C_STRING) : mixC(bg, C(JDH_C_STRING), 70); }   /* 변수를 퍼옴 = 노랑 */
        if (HLON && !rel) { c = mixC(bg, dm, 22); wd = 1; }   /* 라이브러리 강조 중: 나머지 줄은 흐리게 */
        if (focEdgeOff(E[e].a, E[e].b)) c = mixC(bg, c, 20);
        int st = E[e].kind == 1 ? LS_DASH : E[e].kind == 2 ? LS_DOT : LS_SOLID;
        double ax = a->x + a->w / 2.0, ay = a->y + a->h / 2.0 + y0, bx = b->x + b->w / 2.0, by = b->y + b->h / 2.0 + y0, dx = bx - ax, dy = by - ay, L = sqrt(dx * dx + dy * dy); if (L < 1) continue;
        dx /= L; dy /= L; double x1, y1, x2, y2; boxExit(a, dx, dy, &x1, &y1); boxExit(b, -dx, -dy, &x2, &y2); y1 += y0; y2 += y0;
        if ((x2 - x1) * dx + (y2 - y1) * dy <= 0) continue;   /* 상자가 겹침 */
        line((int)x1, (int)y1, (int)(x2 - dx * S(6)), (int)(y2 - dy * S(6)), c, st, wd); arrowAt(x2, y2, dx, dy, c);
    }
}
static void drawCode(int W) {
    Col bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM), ln = C(JDH_C_LINE);
    int y0 = -TOP;
    if (NLIB) {
        text(FS, dm, S(12), S(8) + y0, W, S(16), L"Use", TL);
        int cx = S(12), cy = S(26) + y0, x = S(12), w = W - S(12) - S(34);
                for (int i = 0; i < NLIB; i++) {
            int bw = tw(FS, LIBS[i]) + S(14); if (cx + bw > x + w && cx > x) { cx = x; cy += S(24); }
            int hv = HOV == -2 - i || (LIBHLM == 0 && !jpIcmp(LIBHL, LIBA[i][0] ? LIBA[i] : LIBS[i])); rset(&CHIP[i], cx, cy - y0, cx + bw, cy - y0 + S(20));
            box(cx, cy, bw, S(20), hv ? mixC(pn, C(JDH_C_ACCENT), 15) : pn, hv ? C(JDH_C_ACCENT) : ln, S(4)); text(FS, C(JDH_C_TYPE), cx, cy, bw, S(20), LIBS[i], TC | TV); cx += bw + S(6);
        }
    }
    drawGroups();
    /* 부르기 줄: 오른쪽 가장자리에서 카드끼리 (부르는 쪽 → 불리는 쪽) */
    codeEdges(W, y0, 0);
    for (int i = 0; i < NN; i++) {
        Node *n = &N[i]; int y = n->y + y0; if (y > VIS1 || y + n->h < VIS0) continue;
        int hov = HOV == i || FIND == i, rel = REL[i], dim = HLON && !HLN[i], hl = HLON && HLN[i];
        Col ctx = dim ? mixC(bg, tx, 35) : tx, cdm = dim ? mixC(bg, dm, 40) : dm;
        box(n->x, y, n->w, n->h, hl || rel ? mixC(pn, C(JDH_C_ACCENT), hl ? 16 : 9) : dim ? mixC(bg, pn, 50) : pn, hov || rel || hl ? C(JDH_C_ACCENT) : ln, S(6));
        /* 머리: 종류 · 이름 · 줄 번호 */
        const wchar_t *tag = n->kind == K_RUN ? L"run" : n->kind == K_CLASS ? L"class" : L"func";
        Col tc = n->kind == K_RUN ? C(JDH_C_KEYWORD) : n->kind == K_CLASS ? C(JDH_C_TYPE) : C(JDH_C_NUMBER); if (dim) tc = mixC(bg, tc, 35);
        { fillR(n->x + 1, y + S(6), (n->x + S(4)) - (n->x + 1), (y + S(24)) - (y + S(6)), tc); }
        text(FC, tc, n->x + S(12), y + S(6), S(44), S(18), tag, TV);
        wchar_t ln_[24]; swprintf(ln_, 24, L"%d", n->line + 1);
        text(FS, cdm, n->x, y + S(6), n->w - S(10), S(18), ln_, TR | TV);
        if (n->kind != K_RUN) text(FB, ctx, n->x + S(12) + S(40), y + S(6), n->w - S(100), S(18), n->name, TV | TE);
        else { wchar_t t[48]; swprintf(t, 48, T(L"LINES"), n->end - n->line + 1); text(FS, cdm, n->x + S(12) + S(40), y + S(6), n->w - S(100), S(18), t, TV); }
        int ry = y + S(28);
        if (n->sig[0]) { text(FC, cdm, n->x + S(12), ry - S(2), n->w - S(20), S(18), n->sig, TV | TE); ry += S(18); }
        if (n->nrow) { line(n->x + S(8), ry, n->x + n->w - S(8), ry, ln, LS_SOLID, 1); ry += S(4); }
        int gres = 0; for (int k = 0; k < n->nrow; k++) if (R[n->row0 + k].kind == 1 && R[n->row0 + k].tgt >= 0 && gres < S(16) + S(5) * 4) gres = gres ? gres + S(5) : S(16);   /* goTo 화살표 자리 (오른쪽 안) */
        for (int k = 0; k < n->nrow; k++) {
            Row *r = &R[n->row0 + k]; int ix = n->x + S(14) + r->depth * S(14);
            for (int d = 0; d < r->depth && d < 10; d++) line(n->x + S(18) + d * S(14), ry, n->x + S(18) + d * S(14), ry + S(19), mixC(pn, cdm, 40), LS_SOLID, 1);   /* 들여쓰기 안내선 */
            Col kc = ctx; if (!wcsncmp(r->txt, L"jaw.", 4) || wcsstr(r->txt, L"Scene")) kc = C(JDH_C_TYPE); else kc = C(JDH_C_KEYWORD); if (dim) kc = mixC(bg, kc, 35);
            /* 첫 낱말만 색 · 나머지는 흐리게 */
            int kw = 0; while (r->txt[kw] && (isId(r->txt[kw]) || r->txt[kw] == L'.')) kw++;
            wchar_t a[96]; wcsncpy(a, r->txt, kw); a[kw] = 0;
            struct { int cx; } z = { tw(FC, a) };
            text(FC, kc, ix, ry, n->w, S(19), a, TV);
            int tx0 = ix + z.cx, txMax = n->x + n->w - S(10) - gres; const wchar_t *rest = r->txt + kw;
            const wchar_t *q0 = r->ext >= 0 ? wcschr(rest, L'"') : NULL, *q1 = q0 ? wcschr(q0 + 1, L'"') : NULL;
            if (q0 && q1 && q1 > q0 + 1) {   /* 바깥 파일 (setup · deBug · sendto · extends "파일"): 코드 안의 경로에 밑줄 · 강조 + 줄 끝에서 카드 밖으로 점선 화살표 · 경로를 누르면 그 파일 */
                int ok = EXTP[r->ext][0] != 0, hv = HOV == -100000 - (int)(r - R); Col xc = ok ? C(JDH_C_STRING) : C(JDH_C_DIM); if (dim) xc = mixC(bg, xc, 40); if (hv) xc = C(JDH_C_ACCENT);
                int la = (int)(q0 + 1 - rest), lb = (int)(q1 - q0 - 1); struct { int cx; } za, zb, zc; { wchar_t t_[MAX_PATH]; int k_ = la < MAX_PATH - 1 ? la : MAX_PATH - 1; wcsncpy(t_, rest, k_); t_[k_] = 0; za.cx = tw(FC, t_); k_ = lb < MAX_PATH - 1 ? lb : MAX_PATH - 1; wcsncpy(t_, q0 + 1, k_); t_[k_] = 0; zb.cx = tw(FC, t_); zc.cx = tw(FC, rest); }
                text(FC, cdm, tx0, ry, txMax - tx0, S(19), rest, TV | TE);
                int px = tx0 + za.cx, pw = zb.cx; if (px + pw > txMax) pw = txMax - px;
                if (pw > 0) { fillR(px - S(1), ry + S(2), (px + pw + S(1)) - (px - S(1)), (ry + S(17)) - (ry + S(2)), hv ? mixC(pn, xc, 24) : mixC(pn, xc, 10));
                    wchar_t pb[MAX_PATH]; wcsncpy(pb, q0 + 1, lb); pb[lb] = 0; text(FC, xc, px, ry, pw, S(19), pb, TV | TE);
                    line(px, ry + S(16), px + pw, ry + S(16), xc, LS_SOLID, hv ? S(2) : 1);
                    rset(&r->xr, px - S(1), ry + S(2) - y0, px + pw + S(1), ry + S(17) - y0); }
                int ex = tx0 + zc.cx + S(6), ya = ry + S(10); if (ex > txMax) ex = txMax;
                line(ex, ya, n->x + n->w + S(14), ya, xc, LS_DASH, 1); arrowHead(n->x + n->w + S(18), ya, 2, xc);
            } else text(FC, cdm, tx0, ry, txMax - tx0, S(19), rest, TV | TE);
            ry += S(19);
        }
        /* goTo 화살표: 카드 오른쪽 안에서 돌아 대상 줄로 (여럿이면 한 칸씩 안으로) · 오른쪽 바깥은 부르기 줄 자리 */
        int ry0 = y + S(28) + (n->sig[0] ? S(18) : 0) + S(4), lane = 0;
        for (int k = 0; k < n->nrow; k++) {
            Row *r = &R[n->row0 + k]; if (r->kind != 1 || r->tgt < 0) continue;
            Col gc = dim ? mixC(bg, C(JDH_C_ACCENT), 40) : C(JDH_C_ACCENT); int xr = n->x + n->w - S(7) - lane * S(5), xs = n->x + n->w - S(8) - gres, ya = ry0 + k * S(19) + S(9), yb = ry0 + r->tgt * S(19) + S(9), pw = S(1) < 1 ? 1 : S(1);
            line(xs, ya, xr, ya, gc, LS_SOLID, pw); line(xr, ya, xr, yb, gc, LS_SOLID, pw); line(xr, yb, xs + S(5), yb, gc, LS_SOLID, pw);
            arrowHead(xs, yb, 1, gc); if (lane < 4) lane++;
        }
    }
    focDim(y0); codeEdges(W, y0, 1);
}
static void drawProject(int W) {
    Col bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM), ln = C(JDH_C_LINE);
    int y0 = -TOP;
    drawGroups();
    /* 연결 먼저 (상자 밑으로) — 사방 배치 (0.9.5a): 상자 테두리에서 테두리로 곧게 · 끝에 화살 */
    projEdges(y0, 0);
    int heads[2] = {0, 0};
    for (int i = 0; i < NN; i++) {   /* 칸 머리: 그 칸의 첫 상자 (가장 위 · 왼쪽) 위에 */
        Node *n = &N[i]; if (n->depth >= 0 || n->y < -1000) continue; int s2 = n->depth == -2 ? 0 : 1;
        if (!heads[s2] || n->y < N[heads[s2] - 1].y) heads[s2] = i + 1; }
    for (int s2 = 0; s2 < 2; s2++) if (heads[s2]) { int y = N[heads[s2] - 1].y + y0; const wchar_t *t = s2 ? T(L"LONE") : T(L"LIBS");
        struct { int cx; } z = { tw(FS, t) };
        text(FS, dm, S(12), y - S(24), W, S(18), t, TV); line(S(20) + z.cx, y - S(15), W - S(12), y - S(15), ln, LS_SOLID, 1); }
    for (int i = 0; i < NN; i++) {
        Node *n = &N[i]; int y = n->y + y0; if (n->y < -50000 || y > VIS1 || y + n->h < VIS0) continue;
        int hov = HOV == i || FIND == i, mn = i == MAINN, rel = REL[i], dim = HLON && !HLN[i], hl = HLON && HLN[i];
        Col ntx = dim ? mixC(bg, tx, 35) : tx, ndm = dim ? mixC(bg, dm, 40) : dm;
        box(n->x, y, n->w, n->h, hov || rel || hl ? mixC(pn, C(JDH_C_ACCENT), hov ? 12 : hl == 2 || HLN[i] == 2 ? 22 : 9) : dim ? mixC(bg, pn, 50) : pn, hov || mn || rel || hl ? C(JDH_C_ACCENT) : ln, S(6));
        int lang = langOf(n->name); Col tc = lang == 0 ? (wcsstr(n->name, L".jbl") ? C(JDH_C_TYPE) : C(JDH_C_KEYWORD)) : lang == 2 ? C(JDH_C_STRING) : C(JDH_C_NUMBER); if (dim) tc = mixC(bg, tc, 35);
        { fillR(n->x + 1, y + S(8), (n->x + S(4)) - (n->x + 1), (y + n->h - S(8)) - (y + S(8)), tc); }
        text(FB, ntx, n->x + S(12), y + S(6), n->w - S(18), S(20), n->name, TV | TE);
        wchar_t us[24] = L""; if (n->nuse && O_LIB) swprintf(us, 24, L"  Use %d", n->nuse);
        wchar_t info[200]; swprintf(info, 200, T(L"INFO"), n->sig[0] ? n->sig : L"", n->sig[0] ? L"  " : L"", n->nlines, us, mn ? L"  main" : L"");
        text(FS, ndm, n->x + S(12), y + S(26), n->w - S(18), S(18), info, TV | TE);
    }
    focDim(y0); projEdges(y0, 1);
}
static void drawOpt(int W, int Hh);
static void paintView(JdhCanvas *cv, int W, int Hh) {
    CV = cv; DZ = 1; DOX = DOY = 0;
    Col bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM), ln = C(JDH_C_LINE);
    fillR(0, 0, W, Hh, bg);
    int barH = S(64);
    /* 그림 (머리 줄 밑) — 확대 · 축소 · 좌우 이동은 변환으로 (그리는 코드는 그림 좌표 그대로) */
    H->cvClip(CV, 0, barH, W, Hh - barH);
    if (NOTE[0] && !NN) { DOY = barH; text(FN, dm, S(16), S(16), W - S(32), S(80), NOTE, TWB); DOY = 0; }
    else {
        int st = TOP; DZ = Z; DOX = -LEFT; DOY = barH - st;
        VIS0 = st / Z - S(20); VIS1 = (st + Hh) / Z + S(20); TOP = 0;
        if (MODE == 0) drawCode(LAYW); else drawProject(CONTW);
        TOP = st; DZ = 1; DOX = DOY = 0;
    }
    H->cvClip(CV, 0, 0, -1, -1);
    {   /* 스크롤 막대 (그림이 넘칠 때만) — 홈을 누르면 그 자리로 · 손잡이를 끌기 */
        RECT tr, th; if (sbRects(&tr, &th)) { fillR(tr.left, tr.top, tr.right - tr.left, tr.bottom - tr.top, mixC(bg, pn, 50));
            box(th.left + S(2), th.top, th.right - th.left - S(4), th.bottom - th.top, SBDRAG >= 0 ? dm : mixC(bg, dm, 55), SBDRAG >= 0 ? dm : mixC(bg, dm, 55), S(6)); }
        if (sbRectsH(&tr, &th)) { fillR(tr.left, tr.top, tr.right - tr.left, tr.bottom - tr.top, mixC(bg, pn, 50));
            box(th.left, th.top + S(2), th.right - th.left, th.bottom - th.top - S(4), SBDRAGH >= 0 ? dm : mixC(bg, dm, 55), SBDRAGH >= 0 ? dm : mixC(bg, dm, 55), S(6)); } }
    /* 머리 줄: 「코드 | 프로젝트」 + 파일 이름 · 셈 */
    fillR(0, 0, W, barH, pn); line(0, barH - 1, W, barH - 1, ln, LS_SOLID, 1);
    int sx = S(10), sw = S(76), sy = S(8), sh = S(24);
    box(sx, sy, sw * 2, sh, bg, ln, S(5));
    box(sx + MODE * sw + S(2), sy + S(2), sw - S(4), sh - S(4), C(JDH_C_ACCENT2), C(JDH_C_ACCENT2), S(4));
    text(FN, MODE == 0 ? tx : dm, sx, sy, sw, sh, T(L"TAB_CODE"), TC | TV);
    text(FN, MODE == 1 ? tx : dm, sx + sw, sy, sw, sh, T(L"TAB_PROJECT"), TC | TV);
    int srchL;
    {   /* 오른쪽 구석 「표시」: 검색 · 숨기기 칸 (걸러 낸 것이 있으면 강조색) */
        const wchar_t *vt = T(L"VIEW"); int bw = tw(FN, vt) + S(20), act = FILTER[0] || NHID[MODE] || HLON || FOC[MODE][0];
        rset(&OPTBTN, W - S(10) - bw, sy, W - S(10), sy + sh);
        box(OPTBTN.left, sy, bw, sh, act || OPTON ? mixC(pn, C(JDH_C_ACCENT), 18) : bg, act || OPTON ? C(JDH_C_ACCENT) : ln, S(5));
        text(FN, act ? tx : dm, OPTBTN.left, sy, bw, sh, vt, TC | TV);
        wchar_t zt[16]; swprintf(zt, 16, L"%d%%", (int)(Z * 100 + 0.5f)); int zw = S(50);   /* 확대 배율 · 누르면 100% + main 으로 */
        rset(&ZBTN, OPTBTN.left - S(6) - zw, sy, OPTBTN.left - S(6), sy + sh);
        box(ZBTN.left, sy, zw, sh, bg, ln, S(5)); text(FS, Z != 1.0f ? tx : dm, ZBTN.left, sy, zw, sh, zt, TC | TV);
        /* 검색 칸 = 「100%」 왼쪽 (좁으면 줄이고 · 너무 좁으면 숨김) · 누르면 입력 상자 · 같은 글로 다시 = 다음 */
        int r0 = ZBTN.left - S(6), l0 = sx + sw * 2 + S(10), ww = r0 - l0; if (ww > S(170)) ww = S(170);
        if (ww >= S(70)) { rset(&SRCHR, r0 - ww, sy, r0, sy + sh); box(r0 - ww, sy, ww, sh, bg, FIND >= 0 ? C(JDH_C_ACCENT) : ln, S(5));
            text(FS, SQ[0] ? tx : dm, r0 - ww + S(8), sy, ww - S(14), sh, SQ[0] ? SQ : T(L"FIND"), TV | TE); srchL = r0 - ww; }
        else { rset(&SRCHR, 0, 0, 0, 0); srchL = r0; }
    }
    { wchar_t hd[260]; wcsncpy(hd, HEAD, 259); hd[259] = 0;
      if (NALL > NN) { wchar_t f[80]; swprintf(f, 80, T(L"SHOWN"), NN, NALL); f[79] = 0; wcsncat(hd, f, 259 - wcslen(hd)); }
      text(FS, dm, S(12), S(36), W - S(24), S(22), hd, TV | TE); }
    if (MODE == 1 && NN) {   /* 선 모양 = 연결 종류 (작게) */
        int lx = sx + sw * 2 + S(12); if (lx + S(190) < srchL - S(8)) {
            line(lx, sy + sh / 2, lx + S(14), sy + sh / 2, mixC(bg, C(JDH_C_STRING), 70), LS_SOLID, 2); text(FS, dm, lx + S(18), sy, S(30), sh, T(L"LEG_VAR"), TV);
            line(lx + S(52), sy + sh / 2, lx + S(66), sy + sh / 2, mixC(bg, dm, 60), LS_DASH, 1); text(FS, dm, lx + S(70), sy, S(44), sh, L"setup", TV);
            line(lx + S(112), sy + sh / 2, lx + S(126), sy + sh / 2, mixC(bg, dm, 60), LS_DOT, 1); text(FS, dm, lx + S(130), sy, S(60), sh, L"import", TV); }
    }
    if (NOTE[0] && NN) text(FS, dm, S(12), Hh - S(22), W - S(24), S(20), NOTE, TV | TE);
    if (OPTON) drawOpt(W, Hh);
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
    my -= S(64); float cx = (mx + LEFT) / Z, cy = (my + TOP) / Z; Z = nz; LEFT = (int)(cx * Z) - mx; TOP = (int)(cy * Z) - my; clampTop();
}
static int hidIs(const wchar_t *k) { for (int i = 0; i < NHID[MODE]; i++) if (!wcscmp(HID[MODE][i], k)) return 1; return 0; }
static void hidSet(const wchar_t *k, int on) {
    for (int i = 0; i < NHID[MODE]; i++) if (!wcscmp(HID[MODE][i], k)) { if (!on) { free(HID[MODE][i]); HID[MODE][i] = HID[MODE][--NHID[MODE]]; } return; }
    if (on && NHID[MODE] < 256) { wchar_t *d = jpWdup(k); if (d) HID[MODE][NHID[MODE]++] = d; }
}
static int hasI(const wchar_t *s, const wchar_t *w) { size_t n = wcslen(w); if (!n) return 1; for (; *s; s++) if (!jpNicmp(s, w, n)) return 1; return 0; }
static void applyFilter(void) {   /* 지은 그림에서 숨긴 노드 · 검색에 안 맞는 노드를 뺌 (ALL 에는 모두 남김 — 표시 칸 목록) */
    static int map[MAXN]; int m = 0, runk = 0, mainN = MODE == 1 && NN ? N[0].lane : -1;
    NALL = 0;
    for (int i = 0; i < NN; i++) {
        AllItem *a = &ALL[NALL++];
        if (MODE == 1) { wcsncpy(a->key, N[i].path, MAX_PATH - 1); a->key[MAX_PATH - 1] = 0; if (N[i].sig[0]) swprintf(a->label, 160, L"%ls" JP_SEPS L"%ls", N[i].sig, N[i].name); else wcsncpy(a->label, N[i].name, 159); }
        else { if (N[i].kind == K_RUN) { swprintf(a->key, MAX_PATH, L"%ls|run#%d", hFileW(), runk++); swprintf(a->label, 160, L"run  (%d)", N[i].line + 1); }
               else { swprintf(a->key, MAX_PATH, L"%ls|%d:%ls", hFileW(), N[i].kind, N[i].name); swprintf(a->label, 160, L"%ls %ls", N[i].kind == K_CLASS ? L"class" : L"func", N[i].name); }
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
        int keep = !a->hidden && hasI(a->label, FILTER);   /* 우클릭은 거르지 않음 — 흐리게만 (focDim) */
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
    if (MODE == 1) { int L = -1; for (int i = 0; i < NN; i++) if (!jpIcmp(N[i].path, LIBHL)) L = i; if (L < 0) return;
        HLON = 1; HLN[L] = 2; for (int e = 0; e < NUE; e++) if (UE[e].b == L) HLN[UE[e].a] = 1; return; }
    wchar_t *t = hTextW(); if (!t) return; static wchar_t **Ls; if (!Ls) Ls = malloc(20000 * sizeof *Ls); int n = splitLines(t, Ls, 20000); size_t al = wcslen(LIBHL); static wchar_t c[1024]; int py = langOf(hFileW()) == 2;
    HLON = 1;
    for (int i = 0; i < NN; i++) for (int k = N[i].line; k <= N[i].end && k < n && !HLN[i]; k++) { codeOnly(Ls[k], c, 1024, py);
        for (const wchar_t *q = c; (q = wcsstr(q, LIBHL)); q += al) if ((q == c || (!isId(q[-1]) && q[-1] != L'.')) && q[al] == L'.') { HLN[i] = 1; break; } }
    free(t);
}
static int INDRAW;
static void redraw(void) { if (!INDRAW) H->cvRedraw(SIDE); }
static void rebuild(void) {
    if (!VWW) return;
    HOV = -1; FIND = -1; memset(REL, 0, sizeof REL);
    optRead();
    if (MODE == 0) { buildCode(); applyFilter(); placeCode(VWW - SBW); } else { buildProject(); applyFilter(); placeProject(VWW - SBW); }
    hlCompute();
    if (CENTER) { CENTER = 0; centerMain(); } else clampTop(); redraw();
}
static unsigned long textSum(void) {
    char *t = H->uText(); unsigned long h = 5381; if (t) { for (const unsigned char *p = (const unsigned char *)t; *p; p++) h = h * 33 + *p; H->free(t); }
    for (const unsigned char *p = (const unsigned char *)H->uFile(); *p; p++) h = h * 33 + *p; return h;
}
static int hitNode(int x0, int y0) { int x = (int)((x0 + LEFT) / Z), y = (int)((y0 - S(64) + TOP) / Z);   /* 창 좌표 → 그림 좌표 */
    if (MODE == 0) for (int i = 0; i < NLIB; i++) if (inR(&CHIP[i], x, y)) return -2 - i;   /* Use 이름표 */
    if (MODE == 0) for (int i = 0; i < NR; i++) if (R[i].ext >= 0 && inR(&R[i].xr, x, y)) return -100000 - i;   /* 바깥 파일 경로 (밑줄) */
    for (int i = 0; i < NN; i++) if (N[i].y > -50000 && x >= N[i].x && x < N[i].x + N[i].w && y >= N[i].y && y < N[i].y + N[i].h) return i; return -1; }
static void goLine(int ln) {   /* 지금 글에서 그 줄의 처음으로 (글이 바뀌었을 수 있어 UTF-8 글에서 다시 셈 · 위치 = 바이트) */
    char *t = H->uText(); if (!t || ln < 0) { if (t) H->free(t); return; }
    int b = 0, l = 0; for (; t[b] && l < ln; b++) if (t[b] == '\n') l++;
    H->free(t); H->uSelect(b, b);
}
static int libFind(const wchar_t *nm, const wchar_t *full, int isDir, void *ud) {   /* 프로젝트에서 Lib id <id> 인 .jbl 찾기 */
    wchar_t **st = ud; const wchar_t *id = st[0]; wchar_t *out = st[1]; if (out[0]) return 0; if (nm[0] == L'.') return 1;
    if (isDir) { if (jpIcmp(nm, L"build") && jpIcmp(nm, L"node_modules")) jpDirEach(full, libFind, ud); return !out[0]; }
    size_t L = wcslen(nm); if (L < 4 || jpIcmp(nm + L - 4, L".jbl")) return 1;
    wchar_t *t = jpReadW(full); if (!t) return 1; static wchar_t **Ls; if (!Ls) Ls = malloc(20000 * sizeof *Ls); int n = splitLines(t, Ls, 20000); static wchar_t c[1024];
    for (int k = 0; k < n && !out[0]; k++) { codeOnly(Ls[k], c, 1024, 0); const wchar_t *p = skipWs(c); if (!startsW(p, L"Lib")) continue; p = skipWs(p + 3); if (!startsW(p, L"id")) continue; p = skipWs(p + 2);
        size_t m = wcslen(id); if (!wcsncmp(p, id, m) && !isId(p[m])) wcscpy(out, full); }
    free(t); return !out[0];
}
static void libOpen(int i) {   /* Use 이름표 → 그 라이브러리 파일 (프로젝트 안의 .jbl · Use c / python 의 파일) · 내장 라이브러리는 상태 줄에 알림 */
    const wchar_t *pr = hProjW(); if (!pr[0]) return; wchar_t out[MAX_PATH] = L"";
    if (LIBP[i][0]) { wchar_t t[MAX_PATH]; swprintf(t, MAX_PATH, L"%ls" JP_SEPS L"%ls", pr, LIBP[i]); jpNorm(t, out); }
    else { const wchar_t *st[2] = { LIBS[i], out }; jpDirEach(pr, libFind, (void *)st); }
    if (out[0] && jpExists(out)) hOpenW(out);
    else { wchar_t m[160]; swprintf(m, 160, T(L"BUILTIN"), LIBS[i]); hStatusW(m); }
}
static void extOpen(int ri) {   /* 바깥 파일 경로 (밑줄) → 그 파일을 엶 · 없는 파일은 상태 줄에 알림 */
    if (ri < 0 || ri >= NR || R[ri].ext < 0) return; int e = R[ri].ext;
    if (EXTP[e][0]) { hOpenW(EXTP[e]); return; }
    wchar_t m[200]; swprintf(m, 200, T(L"NO_FILE"), EXTN[e]); m[199] = 0; hStatusW(m);
}
static void showAll(void) {   /* 숨김 · 이름 거르기 · 우클릭 (관련 노드만 · 라이브러리 강조) 을 모두 풂 */
    for (int i = 0; i < NHID[MODE]; i++) free(HID[MODE][i]); NHID[MODE] = 0; FILTER[0] = 0; FOC[MODE][0] = 0;
    if (LIBHLM == MODE) { LIBHL[0] = 0; LIBHLM = -1; }
    rebuild(); hStatusW(T(L"SHOWN_ALL"));
}
static void findNode(int next) {   /* 머리 줄 검색: 이름에 글이 들어 있는 노드를 가운데로 (next = 다음 것) */
    int n = NN;
    if (!SQ[0]) { FIND = -1; redraw(); return; }
    for (int t = 0; t < n; t++) { int i = (FIND >= 0 && next ? FIND + 1 + t : t) % n;
        if (N[i].y > -50000 && hasI(N[i].name, SQ)) {
            FIND = i; LEFT = (int)((N[i].x + N[i].w / 2) * Z) - viewW() / 2; TOP = (int)((N[i].y + N[i].h / 2) * Z) - viewH() / 2; clampTop(); redraw(); return; } }
    FIND = -1; redraw();
    { wchar_t m[200]; swprintf(m, 200, T(NALL > NN ? L"FIND_NONE_HID" : L"FIND_NONE"), SQ); m[199] = 0; hStatusW(m); }
}
static void askFind(const char *t, void *ud) { (void)ud; if (!t) return; wchar_t *w = jpU2W(t); int same = w && !wcscmp(w, SQ); if (w) { wcsncpy(SQ, w, 63); SQ[63] = 0; free(w); } findNode(same); }
static void askFilter(const char *t, void *ud) { (void)ud; if (!t) return; wchar_t *w = jpU2W(t); if (w) { wcsncpy(FILTER, w, 63); FILTER[63] = 0; free(w); } CENTER = 1; OPTTOP = 0; rebuild(); }
/* ---------------------------------------------------------------- 표시 칸 (검색 · 숨기기 · 사이드바 안에 겹쳐 그림) */
static int optRowH(void) { return S(24); }
static void drawOpt(int W, int Hh) {
    int w = S(320), x = W - w - S(8), y = S(64) + S(4), h = Hh - y - S(8); if (x < S(4)) { x = S(4); w = W - S(12); } if (h > S(460)) h = S(460);
    rset(&OPTR, x, y, x + w, y + h);
    Col bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), ln = C(JDH_C_LINE), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM);
    box(x, y, w, h, pn, C(JDH_C_ACCENT), S(8));
    text(FB, tx, x + S(12), y + S(6), w - S(24), S(22), T(MODE == 0 ? L"VIEW_TITLE_CODE" : L"VIEW_TITLE_PROJ"), TV | TE);
    int m = S(10), fy = y + S(32); rset(&OPTFIELD, x + m, fy, x + w - m, fy + S(26));
    box(x + m, fy, w - 2 * m, S(26), bg, ln, S(5)); text(FN, FILTER[0] ? tx : dm, x + m + S(8), fy, w - 2 * m - S(16), S(26), FILTER[0] ? FILTER : T(L"SEARCH"), TV | TE);
    int ly = fy + S(34), hintH = S(34), bh = S(28), lh = h - (ly - y) - bh - hintH - S(14), rh = optRowH(), rows = lh / rh; if (rows < 1) rows = 1;
    int k = 0, shown = 0;
    H->cvClip(CV, x + m, ly, w - 2 * m, rows * rh);
    for (int i = 0; i < NALL; i++) { if (!hasI(ALL[i].label, FILTER)) continue; if (k++ < OPTTOP) continue; if (shown >= rows) break;
        int ry = ly + shown * rh, on = !ALL[i].hidden, bx = x + m + S(6), by = ry + (rh - S(14)) / 2;
        box(bx, by, S(14), S(14), on ? C(JDH_C_ACCENT) : bg, on ? C(JDH_C_ACCENT) : dm, S(3));
        if (on) { line(bx + S(3), by + S(7), bx + S(6), by + S(10), bg, LS_SOLID, 2); line(bx + S(6), by + S(10), bx + S(11), by + S(4), bg, LS_SOLID, 2); }
        text(FN, on ? tx : dm, bx + S(22), ry, w - 2 * m - S(34), rh, ALL[i].label, TV | TE); shown++; }
    H->cvClip(CV, 0, 0, -1, -1);
    int by = ly + rows * rh + S(6); rset(&OPTALL, x + m, by, x + m + S(120), by + bh);
    box(x + m, by, S(120), bh, bg, ln, S(5)); text(FN, tx, x + m, by, S(120), bh, T(L"SHOW_ALL"), TC | TV);
    text(FS, dm, x + m, by + bh + S(4), w - 2 * m, hintH, T(L"VIEW_HINT"), TWB);
}
static int optClick(int x, int y) {   /* 표시 칸 안을 누름 → 1 */
    if (!inR(&OPTR, x, y)) return 0;
    if (inR(&OPTFIELD, x, y)) { char *u = jpW2U(FILTER); char *tt = jpW2U(T(L"SEARCH")); H->uAsk(tt, u, askFilter, NULL); free(u); free(tt); return 1; }
    if (inR(&OPTALL, x, y)) { showAll(); return 1; }
    int ly = OPTFIELD.bottom + S(8), rh = optRowH(); if (y < ly || y >= OPTALL.top - S(6)) return 1;
    int want = OPTTOP + (y - ly) / rh, k = 0;
    for (int i = 0; i < NALL; i++) { if (!hasI(ALL[i].label, FILTER)) continue; if (k++ == want) { hidSet(ALL[i].key, !ALL[i].hidden); rebuild(); break; } }
    return 1;
}
/* ---------------------------------------------------------------- 그리기 · 입력 (Dev. 가 부름) */
static void onDraw(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud; INDRAW = 1;
    if (w != VWW || h != VHH) { VWW = w; VHH = h; CV = cv; rebuild(); }
    paintView(cv, w, h); CV = NULL; INDRAW = 0;
}
static int onInput(const JdhInput *in, void *ud) {
    (void)ud; int x = in->x, y = in->y;
    switch (in->kind) {
    case JDH_IN_SIZE: VWW = in->w; VHH = in->h; rebuild(); return 1;
    case JDH_IN_WHEEL:   /* 휠 = 위아래 · Shift = 좌우 · Ctrl = 확대 · 축소 */
        if (OPTON && inR(&OPTR, x, y)) { OPTTOP -= in->wheel * 3; if (OPTTOP < 0) OPTTOP = 0; return 1; }
        if (in->mods & JDH_MOD_CTRL) { zoomAt(in->wheel > 0 ? Z * 1.15f : Z / 1.15f, x, y < S(64) ? S(64) : y); return 1; }
        if (in->mods & JDH_MOD_SHIFT) LEFT -= in->wheel * S(60); else TOP -= in->wheel * S(60);
        clampTop(); return 1;
    case JDH_IN_MOVE:
        if (SBDRAG >= 0) { RECT tr, th; if (sbRects(&tr, &th)) { int span = (tr.bottom - tr.top) - (th.bottom - th.top), vis = tr.bottom - tr.top; if (span > 0) { TOP = SBDRAG + (int)((long long)(y - SBY0) * (contH() - vis) / span); clampTop(); } } return 1; }
        if (SBDRAGH >= 0) { RECT tr, th; if (sbRectsH(&tr, &th)) { int span = (tr.right - tr.left) - (th.right - th.left), vis = tr.right - tr.left; if (span > 0) { LEFT = SBDRAGH + (int)((long long)(x - SBX0) * (contW() - vis) / span); clampTop(); } } return 1; }
        if (PAN) { LEFT = PANL - (x - PANX); TOP = PANT - (y - PANY); clampTop(); return 1; }   /* 빈 곳을 끌어 움직임 */
        { int k = y >= S(64) && !(OPTON && inR(&OPTR, x, y)) && FOCI < 0 ? hitNode(x, y) : -1; if (k != HOV) { HOV = k; relCompute(); return 1; } }
        return 0;
    case JDH_IN_LEAVE: if (HOV != -1) { HOV = -1; relCompute(); return 1; } return 0;
    case JDH_IN_UP: if (SBDRAG >= 0 || SBDRAGH >= 0 || PAN) { SBDRAG = SBDRAGH = -1; PAN = 0; return 1; } return 0;
    case JDH_IN_DOWN:
        if (in->button == 2) { PAN = 1; PANX = x; PANY = y; PANL = LEFT; PANT = TOP; return 0; }
        if (in->button == 3) {   /* 노드 우클릭 = 그 노드와 이어진 노드만 진하게 · 라이브러리 우클릭 = 그걸 쓰는 것만 강조 · 다시 (또는 빈 곳) = 풀기 */
            if (y < S(64)) return 0; int k = hitNode(x, y); wchar_t key[MAX_PATH] = L"", nm[64] = L"";
            if (k >= 0 && !(MODE == 1 && N[k].depth == -2) && NKEY[k]) {
                wchar_t nmk[64]; wcsncpy(nmk, N[k].name, 63); nmk[63] = 0;
                if (wcscmp(FOC[MODE], NKEY[k])) { wcsncpy(FOC[MODE], NKEY[k], MAX_PATH - 1); FOC[MODE][MAX_PATH - 1] = 0; wchar_t m[200]; swprintf(m, 200, T(L"FOC_ON"), nmk); m[199] = 0; hStatusW(m); }
                else { FOC[MODE][0] = 0; hStatusW(T(L"FOC_OFF")); }
                rebuild(); return 1; }
            if (k == -1 && FOC[MODE][0]) { FOC[MODE][0] = 0; hStatusW(T(L"FOC_OFF")); rebuild(); }
            if (k <= -100000) return 1;
            if (MODE == 0 && k <= -2) { int c = -2 - k; wcscpy(key, LIBA[c][0] ? LIBA[c] : LIBS[c]); wcscpy(nm, LIBS[c]); }
            else if (MODE == 1 && k >= 0 && N[k].depth == -2) { wcsncpy(key, N[k].path, MAX_PATH - 1); wcscpy(nm, N[k].name); }
            if (key[0] && !(LIBHLM == MODE && !jpIcmp(LIBHL, key))) { wcscpy(LIBHL, key); LIBHLM = MODE; wchar_t m[200]; swprintf(m, 200, T(L"HL_ON"), nm); m[199] = 0; hStatusW(m); }
            else if (LIBHL[0]) { LIBHL[0] = 0; LIBHLM = -1; hStatusW(T(L"HL_OFF")); }
            hlCompute(); return 1; }
        if (in->button != 1) return 0;
        if (inR(&OPTBTN, x, y)) { OPTON = !OPTON; OPTTOP = 0; return 1; }
        if (OPTON && optClick(x, y)) return 1;
        if (inR(&ZBTN, x, y)) { Z = 1.0f; centerMain(); return 1; }
        if (inR(&SRCHR, x, y)) { char *u = jpW2U(SQ), *tt = jpW2U(T(L"FIND")); H->uAsk(tt, u, askFind, NULL); free(u); free(tt); return 0; }
        if (y >= S(8) && y < S(32) && x >= S(10) && x < S(10) + S(152)) { int m = x < S(10) + S(76) ? 0 : 1; if (m != MODE) { MODE = m; TOP = LEFT = 0; CENTER = 1; OPTTOP = 0; rebuild(); } return 1; }
        if (y < S(64)) return 0;
        { RECT tr, th; if (sbRects(&tr, &th) && x >= tr.left) {   /* 스크롤 막대: 손잡이 = 끌기 · 홈 = 누른 자리가 손잡이 가운데가 되게 바로 */
            if (y < th.top || y >= th.bottom) { int vis = tr.bottom - tr.top, tl = th.bottom - th.top, span = vis - tl; if (span > 0) TOP = (int)((long long)(y - tr.top - tl / 2) * (contH() - vis) / span); clampTop(); }
            SBDRAG = TOP; SBY0 = y; return 1; } }
        { RECT tr, th; if (sbRectsH(&tr, &th) && y >= tr.top && x < tr.right) {   /* 가로 스크롤 막대 */
            if (x < th.left || x >= th.right) { int vis = tr.right - tr.left, tl = th.right - th.left, span = vis - tl; if (span > 0) LEFT = (int)((long long)(x - tl / 2) * (contW() - vis) / span); clampTop(); }
            SBDRAGH = LEFT; SBX0 = x; return 1; } }
        { int k = hitNode(x, y); if (k <= -100000) { extOpen(-100000 - k); return 0; } if (k <= -2) { libOpen(-2 - k); return 0; } if (k < 0) { PAN = 1; PANX = x; PANY = y; PANL = LEFT; PANT = TOP; return 0; }
          if (MODE == 1) { hOpenW(N[k].path); return 0; }
          /* 코드: 카드 안의 줄을 누르면 그 줄 · 머리면 카드 첫 줄 */
          int yy = (int)((y - S(64) + TOP) / Z), ln = N[k].line, ry = N[k].y + S(28) + (N[k].sig[0] ? S(18) : 0) + (N[k].nrow ? S(4) : 0);
          if (yy >= ry) { int r = (yy - ry) / S(19); if (r >= 0 && r < N[k].nrow) ln = R[N[k].row0 + r].line; }
          goLine(ln); return 0; }
    case JDH_IN_KEY:
        if (in->key == JDH_K_ESC && OPTON) { OPTON = 0; return 1; }
        if (in->key == JDH_K_LEFT || in->key == JDH_K_RIGHT) { LEFT += (in->key == JDH_K_RIGHT ? 1 : -1) * S(60); clampTop(); return 1; }
        if (in->key == JDH_K_HOME) { centerMain(); return 1; }
        if (in->key == JDH_K_END) TOP = contH(); else if (in->key == JDH_K_PGUP || in->key == JDH_K_UP) TOP -= in->key == JDH_K_UP ? S(60) : S(300); else if (in->key == JDH_K_PGDN || in->key == JDH_K_DOWN) TOP += in->key == JDH_K_DOWN ? S(60) : S(300);
        else if (in->key == JDH_K_F1 + 4) { rebuild(); return 1; } else return 0;
        clampTop(); return 1;
    case JDH_IN_CHAR:   /* + − = 가운데 기준 확대 · 축소 · 0 = 100% · / = 검색 */
        if (!in->text) return 0;
        if (!strcmp(in->text, "+") || !strcmp(in->text, "=") || !strcmp(in->text, "-")) { zoomAt(in->text[0] != '-' ? Z * 1.15f : Z / 1.15f, viewW() / 2, S(64) + viewH() / 2); return 1; }
        if (!strcmp(in->text, "0")) { Z = 1.0f; centerMain(); return 1; }
        if (!strcmp(in->text, "/")) { char *u = jpW2U(SQ), *tt = jpW2U(T(L"FIND")); H->uAsk(tt, u, askFind, NULL); free(u); free(tt); return 0; }
        return 0;
    }
    return 0;
}
static int WASSHOWN;
static void tick(void *ud) {   /* 250 ms 마다: 펼쳐진 것을 알아챔 · 고친 뒤 0.7 초 쉬면 다시 그림 (코드 보기) */
    (void)ud; int sh = H->cvShown(SIDE);
    if (sh && !WASSHOWN) { WASSHOWN = 1; LASTSUM = textSum(); rebuild(); return; }
    WASSHOWN = sh; if (!sh || MODE != 0) return;
    unsigned long s = textSum(); if (s != LASTSUM) { LASTSUM = s; QUIET = 0; DIRTY = 1; } else if (DIRTY && ++QUIET >= 3) { DIRTY = 0; rebuild(); }
}
static void onEvent(int ev, const char *arg, void *ud) {
    (void)ud;
    if (ev == JDH_EV_THEME) { redraw(); return; }
    if (ev == JDH_EV_OPTION) { if (!strncmp(arg, "styler.", 7)) rebuild(); return; }
    if (!H->cvShown(SIDE)) return;
    if (ev == JDH_EV_TAB || ev == JDH_EV_OPEN) { if (MODE == 0) { TOP = LEFT = 0; LASTSUM = textSum(); rebuild(); } else redraw(); }
    else if (ev == JDH_EV_SAVE || ev == JDH_EV_PROJECT) { if (ev == JDH_EV_PROJECT) CENTER = 1; rebuild(); }
}
static void toggle(void *ud) { (void)ud; H->cvShow(SIDE, !H->cvShown(SIDE)); }
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    H = h;
    if (!JDH_HAS_PORTABLE(h)) return 0;   /* OS 공통 칸 (0.10.1) */
    SCL = h->cvScale(); if (SCL < 100) SCL = 100;
    SIDE = h->cvSide("Styler", "\xE2\x96\xA4", onDraw, onInput, NULL); if (!SIDE) return 0;   /* ▤ */
    h->uTimer(250, tick, NULL);
    h->uCommand(jdhTrU(h, "styler", "MENU"), "Ctrl+Shift+Y", toggle, NULL);
    h->uOption("styler.flow", jdhTrU(h, "styler", "OPT_FLOW"), 1);   /* 설정 「표시」 탭 → 「플러그인」 */
    h->uOption("styler.calls", jdhTrU(h, "styler", "OPT_CALLS"), 1);
    h->uOption("styler.vars", jdhTrU(h, "styler", "OPT_VARS"), 1);
    h->uOption("styler.libs", jdhTrU(h, "styler", "OPT_LIBS"), 1);
    h->uOption("styler.lone", jdhTrU(h, "styler", "OPT_LONE"), 1);
    h->uOption("styler.sig", jdhTrU(h, "styler", "OPT_SIG"), 1);
    optRead();
    h->uOn(onEvent, NULL);
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) {}
