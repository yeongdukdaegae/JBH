/* st_scan.h — 상태 · 코드 줄 읽기
 * styler.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include "jdh_plugin.h"
#include "jdh_port.h"
#include <wchar.h>
#include <wctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef _WIN32
#include <malloc.h> /* _heapmin */
#endif

static const JdhHost *H;

/* 보이는 글 = lang/<언어>.json (uTr · UTF-8) → 안에서는 wchar_t (한 번 바꾼 것은 둠) */
static const wchar_t *T(const wchar_t *key) {
    static struct {
        const wchar_t *k;
        const char *u;
        wchar_t *w;
    } C_[96];

    static int n;
    char *ku = jpW2U(key);
    const char *u = jdhTrU(H, "styler", ku);
    for (int i = 0; i < n; i++)
        if (C_[i].k == key && C_[i].u == u) {
            free(ku);
            return C_[i].w;
        }
    wchar_t *w = jpU2W(u);
    free(ku);
    if (!w) return key;
    if (n < 96) {
        C_[n].k = key;
        C_[n].u = u;
        C_[n].w = w;
        n++;
    }
    return w;
} /* 보이는 글 = lang\<언어>.json */

/* 지금 탭 글 (free) */
static wchar_t *hTextW(void) {
    char *u = H->uText();
    if (!u) return NULL;
    wchar_t *w = jpU2W(u);
    H->free(u);
    return w;
}

static const wchar_t *hFileW(void) {
    static wchar_t *w;
    free(w);
    w = jpU2W(H->uFile());
    return w ? w : L"";
}

static const wchar_t *hProjW(void) {
    static wchar_t *w;
    free(w);
    w = jpU2W(H->uProject());
    return w ? w : L"";
}

static void hStatusW(const wchar_t *s) {
    char *u = jpW2U(s);
    H->uStatus(u);
    free(u);
}

static int hOpenW(const wchar_t *p) {
    char *u = jpW2U(p);
    int r = H->uOpen(u);
    free(u);
    return r;
}

static int SIDE, VWW, VHH, SCL = 100; /* 사이드바 cv 번호 · 그 크기 · 화면 배율 % */

typedef struct {
    int kind, px;
} Fnt; /* 글꼴 = 종류 (JDH_F_*) · 크기 (100 % 기준 px) — 확대하면 cvFont 로 그 크기 */

static Fnt FN = {JDH_F_UI, 13}, FB = {JDH_F_BOLD, 13}, FC = {JDH_F_CODE, 12}, FS = {JDH_F_UI, 12};
/* MODE 0 = 코드 · 1 = 프로젝트 · TOP = 스크롤 · CONTH = 그림 높이 */
static int MODE, TOP, CONTH, HOV = -1, SBDRAG = -1, SBY0; /* SBDRAG = 끌기 시작 때의 TOP (-1 = 끌지 않음) */
static unsigned long LASTSUM;
static int QUIET, DIRTY; /* QUIET = 글이 그대로인 타이머 번 수 (250 ms 마다) */
/* 0.9.5a: 좌우 스크롤 · 그림 폭 · 끌어 움직이기 · CENTER = 다음에 지을 때 main 으로 */
static int LEFT, CONTW, LAYW, SBDRAGH = -1, SBX0, PAN, PANX, PANY, PANL, PANT, CENTER = 1;
static float Z = 1.0f, VIS0, VIS1; /* 확대 배율 · 그릴 때 보이는 그림 y 범위 (그림 좌표) */
static RECT ZBTN;
static int SRCHL; /* 머리의 「100%」 */

static int S(int v) { return (v * SCL + (v >= 0 ? 50 : -50)) / 100; }

#define SBW S(10) /* 오른쪽 스크롤 막대 폭 */
/* 표시 설정 (설정 창 「표시」 탭 · host->option) */
static int O_FLOW = 1, O_CALL = 1, O_VAR = 1, O_LIB = 1, O_LONE = 1, O_SIG = 1;

static int opt(const char *k) { return H->uOptGet(k); }

static void optRead(void) {
    O_FLOW = opt("styler.flow");
    O_CALL = opt("styler.calls");
    O_VAR = opt("styler.vars");
    O_LIB = opt("styler.libs");
    O_LONE = opt("styler.lone");
    O_SIG = opt("styler.sig");
}

/* ---------------------------------------------------------------- 그림 재료 */
enum { K_RUN, K_FUNC, K_CLASS, K_FILE };

/* 카드 안의 한 줄 (if · loop · else …) */
typedef struct {
    wchar_t txt[96];
    int line, depth, kind, tgt, ext;
    RECT xr;
} Row;

/* ext = 바깥 파일 (setup · deBug · sendto · extends "파일") 의 EXTP 번호 · 없으면 -1 · xr = 코드 안 경로 (밑줄) 자리 (그림 좌표) */ /* tgt = goTo 가 가는 줄 (같은 카드의 줄 번호 · 없으면 -1) */

typedef struct {
    int kind, line, end, nrow, row0;
    wchar_t name[64], sig[160];
    int x, y, w, h, lane; /* 그린 자리 */
    wchar_t path[MAX_PATH];
    int depth, nin, nout, nfn, nlines, nuse, lib; /* 프로젝트 상자 */
    wchar_t grp[32]; /* //styler.group = 이름 */
} Node;

/* kind 0 = Use · 1 = setup · deBug · 2 = include · import · 3 = 부름 · 4 = 변수 퍼옴 (obj.id.변수 · extends) */
typedef struct {
    int a, b, kind;
} Edge;

#define MAXN 400
#define MAXR 3000
#define MAXE 1200
/* N · R · ALL = 처음 그릴 때 잡음 (전에는 정적 2.6 MB 가 Styler 를 켜기만 해도 개인 메모리로 잡힘) */
static Node *N;
static int NN;
static Row *R;
static int NR;
static Edge E[MAXE];
static int NE;
static wchar_t LIBS[24][48], LIBP[24][MAX_PATH];
static int NLIB;
static RECT CHIP[24]; /* 코드: Use 한 라이브러리 (LIBP = Use "경로" 의 경로) · 이름표 자리 */
static wchar_t HEAD[160], NOTE[200];
#define MAXX 64
static wchar_t EXTP[MAXX][MAX_PATH], EXTN[MAXX][64];
static int NEXT_; /* 코드: 바깥 파일로 가는 줄 (setup("x.jb") …) → 그 파일의 전체 경로 · 보일 이름 */
static int LSTART[20000], NLINE; /* 줄 → 글자 위치 (누르면 그 줄로) */
static wchar_t LIBA[24][48]; /* 코드: Use … call 별칭 (우클릭 강조) */

/* 프로젝트: Use 연결 (화살표는 안 그림 · 우클릭 강조에만) */
typedef struct {
    int a, b;
} UEdge;

static UEdge UE[MAXE];
static int NUE;
/* 표시 설정 (머리 줄 오른쪽 구석 「표시」 · 0.9.5a · 사용자): 검색 = 이름이 맞는 노드만 · 체크를 풀면 숨김 (이번 실행
 * 동안만) · 라이브러리 우클릭 = 그걸 쓰는 것만 강조 */
static wchar_t FILTER[64];
static wchar_t *HID[2][256];
static int NHID[2];

typedef struct {
    wchar_t key[MAX_PATH], label[160];
    int hidden;
} AllItem;

static AllItem *ALL;
static int NALL;
static int CAPN, CAPR,
    CAPALL; /* 쓰는 만큼만 늘림 (최대 MAXN · MAXR) — 전에는 처음 그릴 때 최대 크기를 다 잡아 ~1.5 MB */

static void *grow(void *p, int *cap, int need, int max, size_t sz) {
    if (need <= *cap) return p;
    int c = *cap ? *cap : 16;
    while (c < need) c *= 2;
    if (c > max) c = max;
    void *q = realloc(p, sz * c);
    if (!q) return p;
    *cap = c;
    return q;
}

static void stEnsure(void) {
    if (!N) N = grow(N, &CAPN, 32, MAXN, sizeof *N);
    if (!R) R = grow(R, &CAPR, 128, MAXR, sizeof *R);
    if (!ALL) ALL = grow(ALL, &CAPALL, 32, MAXN, sizeof *ALL);
}

/* 줄 나누기 버퍼 (여러 곳이 번갈아 씀 · 줄 수만큼 늘림) */
static wchar_t **LBUF;
static int LCAP;

/* 지금 보기의 모든 노드 (숨긴 것도) */
static wchar_t **lineBuf(const wchar_t *t) {
    int n = 1;
    for (const wchar_t *p = t; *p; p++)
        if (*p == L'\n') n++;
    if (n > 20000) n = 20000;
    LBUF = grow(LBUF, &LCAP, n, 20000, sizeof *LBUF);
    return LBUF;
}

/* 강조할 라이브러리 (프로젝트 = 경로 · 코드 = 별칭) · HLN = 1 쓰는 노드 · 2 그 라이브러리 */
static wchar_t LIBHL[MAX_PATH];
static int LIBHLM = -1, HLON;
static unsigned char HLN[MAXN];
static int OPTON, OPTTOP;
static RECT OPTBTN, OPTR, OPTFIELD, OPTALL; /* 「표시」 칸 (사이드바 안에 겹쳐 그림 · 0.10.1) */
/* 노드 우클릭 = 그 노드와 이어진 노드 밖은 투명도 0.8 (위치 그대로 · 0.10.1 · 보기마다 · 키 = ALL.key) */
static wchar_t FOC[2][MAX_PATH];
static wchar_t *NKEY[MAXN]; /* 보이는 노드 → ALL 키 */
static wchar_t SQ[64];
static RECT SRCHR;
static int FIND = -1; /* 머리 줄 검색 (누르면 uAsk) · 찾은 노드 */
static unsigned char REL[MAXN]; /* 마우스를 올린 노드와 이어진 노드 (연결 · Use) */

static int nodeAdd(int kind, int line, const wchar_t *name, const wchar_t *sig) {
    if (NN >= MAXN) return -1;
    N = grow(N, &CAPN, NN + 1, MAXN, sizeof *N);
    if (NN >= CAPN) return -1;
    Node *n = &N[NN];
    memset(n, 0, sizeof *n);
    n->kind = kind;
    n->line = line;
    n->end = line;
    n->row0 = NR;
    wcsncpy(n->name, name, 63);
    if (sig) wcsncpy(n->sig, sig, 159);
    return NN++;
}

static void rowAdd(int node, int line, int depth, const wchar_t *t) {
    if (!O_FLOW) return;
    if (node < 0 || NR >= MAXR || N[node].nrow >= 40) return;
    R = grow(R, &CAPR, NR + 1, MAXR, sizeof *R);
    if (NR >= CAPR) return;
    Row *r = &R[NR++];
    r->line = line;
    r->depth = depth;
    r->tgt = -1;
    r->kind = 0;
    r->ext = -1;
    memset(&r->xr, 0, sizeof r->xr);
    wcsncpy(r->txt, t, 95);
    r->txt[95] = 0;
    N[node].nrow++;
}

static void edgeAdd(int a, int b, int kind) {
    if (a < 0 || b < 0 || NE >= MAXE) return;
    for (int i = 0; i < NE; i++)
        if (E[i].a == a && E[i].b == b && E[i].kind == kind) return;
    E[NE].a = a;
    E[NE].b = b;
    E[NE].kind = kind;
    NE++;
}

/* ---------------------------------------------------------------- 글 다루기 */
static int isId(wchar_t c) { return iswalnum(c) || c == L'_' || c >= 0xAC00; }

static const wchar_t *skipWs(const wchar_t *p) {
    while (*p == L' ' || *p == L'\t') p++;
    return p;
}

static int startsW(const wchar_t *p, const wchar_t *w) {
    size_t n = wcslen(w);
    return !wcsncmp(p, w, n) && !isId(p[n]);
}

static int isUse(const wchar_t *p) { return startsW(p, L"Use") || startsW(p, L"use"); } /* JB 는 Use · use 둘 다 */

static const wchar_t *callAt(
    const wchar_t *s,
    const wchar_t *
        fn) { /* fn( — 앞에 jaw. 같은 별칭이 있든 없든 (setup("…") · jaw.setup("…")) · 다른 이름의 일부 (mySetup) 는 아님 */
    size_t n = wcslen(fn);
    for (const wchar_t *q = s; (q = wcsstr(q, fn)); q += n) {
        if (q > s && isId(q[-1])) continue;
        const wchar_t *r = q + n;
        while (*r == L' ' || *r == L'\t') r++;
        if (*r == L'(') return r;
    }
    return NULL;
}

/* 한 줄에서 주석 · 문자열을 지운 사본 (문자열 자리는 "" 로 남김 — 경로는 따로 읽음) */
static int KEEPSTR; /* 1 = 문자열 안의 글도 남김 (카드에 보일 줄) */

static void codeOnly(const wchar_t *s, wchar_t *o, int cap, int hashCom) {
    int q = 0, n = 0;
    for (; *s && n < cap - 1; s++) {
        if (q) {
            if (*s == L'\\' && s[1]) {
                if (KEEPSTR && n < cap - 2) {
                    o[n++] = *s;
                    o[n++] = s[1];
                }
                s++;
                continue;
            }
            if (*s == q) q = 0;
            if (KEEPSTR || !q) o[n++] = *s;
            continue;
        }
        if (*s == L'"' || *s == L'\'' || *s == L'`') {
            q = *s;
            o[n++] = *s;
            continue;
        }
        if (*s == L'/' && s[1] == L'/') break;
        if (hashCom && *s == L'#') break;
        o[n++] = *s;
    }
    o[n] = 0;
}

static int quoted(const wchar_t *s, wchar_t *o, int cap) { /* 줄의 첫 "…" (또는 '…') */
    const wchar_t *a = wcspbrk(s, L"\"'");
    if (!a) return 0;
    wchar_t q = *a++;
    const wchar_t *b = wcschr(a, q);
    if (!b) return 0;
    int n = (int)(b - a);
    if (n >= cap) n = cap - 1;
    wcsncpy(o, a, n);
    o[n] = 0;
    return n > 0;
}

/* 0 = JB · 1 = C 계열 (C · C++ · JS · TS) · 2 = Python · -1 = 모름 — 상호 운용은 C · C++ · Python (C# 은 0.10.1 부터
 * 뺌) */
static int langOf(const wchar_t *path) {
    const wchar_t *d = wcsrchr(path, L'.');
    if (!d) return -1;
    if (!jpIcmp(d, L".jb") || !jpIcmp(d, L".jbl")) return 0;
    if (!jpIcmp(d, L".py")) return 2;
    static const wchar_t *C[] = {L".c",  L".h",  L".cpp", L".hpp", L".cc", L".cxx",
                                 L".hh", L".js", L".mjs", L".cjs", L".ts", NULL};
    for (int i = 0; C[i]; i++)
        if (!jpIcmp(d, C[i])) return 1;
    return -1;
}

/* 글을 줄로 — buf 는 바뀜 (줄 끝이 0) · 줄 수 */
static int splitLines(wchar_t *buf, wchar_t **L, int cap) {
    int n = 0;
    wchar_t *p = buf;
    NLINE = 0;
    int pos = 0;
    while (*p && n < cap) {
        L[n] = p;
        if (NLINE < 20000) LSTART[NLINE++] = pos;
        while (*p && *p != L'\r' && *p != L'\n') {
            p++;
            pos++;
        }
        int crlf = p[0] == L'\r' && p[1] == L'\n';
        if (*p) {
            *p++ = 0;
            pos++;
        }
        if (crlf) p++; /* RichEdit 위치는 줄바꿈 = 한 글자 */
        n++;
    }
    return n;
}

static void trimTo(wchar_t *o, const wchar_t *s, int cap) {
    s = skipWs(s);
    int n = (int)wcslen(s);
    while (n && (s[n - 1] == L' ' || s[n - 1] == L'\t' || s[n - 1] == L'{')) n--;
    if (n >= cap) {
        n = cap - 2;
        wcsncpy(o, s, n);
        o[n] = 0x2026;
        o[n + 1] = 0;
    } else {
        wcsncpy(o, s, n);
        o[n] = 0;
    }
}

/* ---------------------------------------------------------------- 코드 보기 */
static int funcAt(const wchar_t *c, wchar_t *name, wchar_t *sig, int lang) {
    const wchar_t *p = skipWs(c);
    if (lang == 0) {
        if (startsW(p, L"func")) { /* func [형식] 이름(…) */
            const wchar_t *q = skipWs(p + 4), *par = wcschr(q, L'(');
            if (!par) return 0;
            const wchar_t *e = par;
            while (e > q && e[-1] == L' ') e--;
            const wchar_t *b = e;
            while (b > q && isId(b[-1])) b--;
            int n = (int)(e - b);
            if (!n || n > 63) return 0;
            wcsncpy(name, b, n);
            name[n] = 0;
            trimTo(sig, q, 160);
            return K_FUNC + 1;
        }
        if (startsW(p, L"run")) {
            const wchar_t *q = skipWs(p + 3);
            if (*q == L'{' || !*q) {
                wcscpy(name, L"run");
                sig[0] = 0;
                return K_RUN + 1;
            }
        }
        return 0;
    }
    if (lang == 2) {
        int cls = startsW(p, L"class");
        if (!cls && !startsW(p, L"def") && !(startsW(p, L"async") && startsW(skipWs(p + 5), L"def"))) return 0;
        const wchar_t *q = cls ? p + 5 : wcsstr(p, L"def") + 3;
        q = skipWs(q);
        int n = 0;
        while (isId(q[n]) && n < 63) n++;
        if (!n) return 0;
        wcsncpy(name, q, n);
        name[n] = 0;
        trimTo(sig, p, 160);
        {
            size_t L = wcslen(sig);
            if (L && sig[L - 1] == L':') sig[L - 1] = 0;
        }
        return cls ? K_CLASS + 1 : K_FUNC + 1;
    }
    /* C 계열: class / struct / interface 이름 { · function 이름( · 이름 = (…) => · 형식 이름(…) { */
    static const wchar_t *NOT[] = {L"if",    L"for",    L"while", L"switch", L"return", L"else",  L"do",
                                   L"catch", L"sizeof", L"new",   L"case",   L"using",  L"throw", NULL};
    for (int i = 0; NOT[i]; i++)
        if (startsW(p, NOT[i])) return 0;
    if (*p == L'#' || *p == L'}' || !*p) return 0;
    const wchar_t *cw = NULL;
    static const wchar_t *CK[] = {L"class", L"struct", L"interface", L"namespace", L"enum", NULL};
    for (const wchar_t *s = p; *s && !cw; s++) {
        if (s != p && isId(s[-1])) continue;
        for (int i = 0; CK[i]; i++)
            if (startsW(s, CK[i])) {
                cw = s + wcslen(CK[i]);
                break;
            }
    }
    if (cw && !wcschr(p, L'(') && !wcschr(p, L';')) {
        const wchar_t *q = skipWs(cw);
        int n = 0;
        while (isId(q[n]) && n < 63) n++;
        if (!n) return 0;
        wcsncpy(name, q, n);
        name[n] = 0;
        trimTo(sig, p, 160);
        return K_CLASS + 1;
    }
    const wchar_t *fw = wcsstr(p, L"function");
    if (fw && (fw == p || !isId(fw[-1])) && !isId(fw[8])) {
        const wchar_t *q = skipWs(fw + 8);
        if (*q == L'*') q = skipWs(q + 1);
        int n = 0;
        while (isId(q[n]) && n < 63) n++;
        if (!n) return 0;
        wcsncpy(name, q, n);
        name[n] = 0;
        trimTo(sig, p, 160);
        return K_FUNC + 1;
    }
    const wchar_t *ar = wcsstr(p, L"=>");
    if (ar) {
        const wchar_t *eq = wcschr(p, L'=');
        if (eq && eq < ar) {
            const wchar_t *e = eq;
            while (e > p && e[-1] == L' ') e--;
            const wchar_t *b = e;
            while (b > p && isId(b[-1])) b--;
            int n = (int)(e - b);
            if (n && n < 64) {
                wcsncpy(name, b, n);
                name[n] = 0;
                trimTo(sig, p, 160);
                return K_FUNC + 1;
            }
        }
        return 0;
    }
    const wchar_t *par = wcschr(p, L'(');
    if (!par || wcschr(p, L';') || wcschr(p, L'=')) return 0;
    const wchar_t *rp = wcsrchr(p, L')');
    if (!rp) return 0;
    const wchar_t *after = skipWs(rp + 1);
    while (startsW(after, L"const") || startsW(after, L"override") || startsW(after, L"noexcept") ||
           startsW(after, L"final")) {
        while (isId(*after)) after++;
        after = skipWs(after);
    }
    if (*after && *after != L'{' && *after != L':') return 0; /* 선언만 있는 줄 (…);) · 부르기는 아님 */
    const wchar_t *e = par;
    while (e > p && e[-1] == L' ') e--;
    const wchar_t *b = e;
    while (b > p && (isId(b[-1]) || b[-1] == L':' || b[-1] == L'~')) b--;
    int n = (int)(e - b);
    if (!n || n > 63) return 0;
    if (b == p && *after != L'{') return 0; /* 형식 없이 이름(…) 은 { 가 같은 줄에 있을 때만 (JS 클래스 메서드) */
    wcsncpy(name, b, n);
    name[n] = 0;
    trimTo(sig, p, 160);
    return K_FUNC + 1;
}

static int flowAt(const wchar_t *c, wchar_t *o, int lang) { /* 갈래 줄 → 보일 글 */
    const wchar_t *p = skipWs(c);
    if (*p == L'}') p = skipWs(p + 1);
    static const wchar_t *JB[] = {L"if", L"else", L"loop", L"while", NULL};
    static const wchar_t *CF[] = {L"if",     L"else", L"for",   L"foreach", L"while", L"do",
                                  L"switch", L"try",  L"catch", L"finally", NULL};
    static const wchar_t *PY[] = {L"if",     L"elif",    L"else", L"for",   L"while", L"try",
                                  L"except", L"finally", L"with", L"match", NULL};
    const wchar_t **K = lang == 0 ? JB : lang == 2 ? PY : CF;
    for (int i = 0; K[i]; i++)
        if (startsW(p, K[i])) {
            trimTo(o, p, 90);
            size_t L = wcslen(o);
            if (lang == 2 && L && o[L - 1] == L':') o[L - 1] = 0;
            return 1;
        }
    if (lang == 0) { /* JB: 갈래 말고도 흐름이 바뀌는 jaw 명령 */
        static const wchar_t *JW[] = {L"jaw.setup",     L"jaw.deBug", L"jaw.extends", L"jaw.goTo", L"sendtoScene",
                                      L"jaw.terminate", NULL};
        int gl = callAt(p, L"goTo") || callAt(p, L"label") || callAt(p, L"setup") || callAt(p, L"deBug") ||
                 callAt(p, L"extends") ||
                 callAt(p, L"sendto"); /* goTo(줄 · "라벨") · label("라벨") · setup("파일") … — 별칭 없이 써도 */
        for (int i = 0; JW[i] || gl; i++)
            if (gl || wcsstr(p, JW[i])) {
                trimTo(o, p, 90);
                size_t L = wcslen(o);
                if (L && o[L - 1] == L';') o[L - 1] = 0;
                return 1;
            }
    }
    return 0;
}

static int groupAt(const wchar_t *s, wchar_t *o) { /* //styler.group = 이름 · # styler.group = 이름 */
    const wchar_t *g = wcsstr(s, L"styler.group");
    if (!g) return 0;
    g = skipWs(g + 12);
    if (*g != L'=' && *g != L':') return 0;
    g = skipWs(g + 1);
    int m = 0;
    while ((isId(g[m]) || g[m] == L'-' || g[m] == L'.') && m < 31) {
        o[m] = g[m];
        m++;
    }
    o[m] = 0;
    return m > 0;
}

static int indentOf(const wchar_t *s) {
    int n = 0;
    for (; *s == L' ' || *s == L'\t'; s++) n += *s == L'\t' ? 4 : 1;
    return n;
}
