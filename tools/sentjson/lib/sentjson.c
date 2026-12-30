/* 문장 JSON 추출기 (0.11.1) — 글 → 문장 → 어절 → JSON · 어절 · 문장을 나누는 규칙은 엔진의 NeuronPlus (nup.split) 와 같음
 *   이 파일 하나로 두 가지로 씀 (바깥 라이브러리 없음):
 *     JawBreaker:  Use c "lib/sentjson.c" call sj;   var string call j = sj.extract(글);
 *     명령줄:      cc -O2 -DSENTJSON_CLI -o sentjson sentjson.c   ·   sentjson [-c | -l | -j] [파일]
 *   꼴 (판 1):
 *     {"type":"jbsent","v":1,"text":원래 글,"sentences":[{"text":문장,"start":n,"len":n,"words":[
 *        {"i":1,"raw":"Amodei,","pre":"","word":"Amodei","post":",","start":n,"len":n,"script":"latin","case":"title"}, …]}, …]}
 *     raw = 어절 그대로 = pre + word + post · 부호뿐인 어절은 word 가 ""
 *     start · len = 글자 (유니코드) 수 · 1 부터 (JawBreaker 의 subStr 과 같음) · i = 문장 안의 차례 · 1 부터
 *     script = latin · hangul · kana · han · cyrillic · number · emoji · mixed · other · symbol (부호뿐)
 *     case   = lower · title · upper · mixed · none (대소문자가 없는 글자)
 *   어절 = 빈칸 사이. 빈칸이 없어도 끊는 곳은 둘뿐: 。！？ 뒤 · 낱말 사이의 — (--)
 *   언어마다 다른 일 (조사 떼기 · l'acteur 나누기) 은 하지 않음 — 이 JSON 을 받는 쪽의 몫 */
#ifndef SENTJSON_CLI
#include "jdh.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==== 공통: runtime/src/text/sent.c 와 글자까지 같아야 함 (tools/sentjson/test.py 가 봄) ==== */
typedef unsigned int U;
/* ---- UTF-8 → 코드 포인트 (틀린 바이트는 하나씩 U+FFFD) ---- */
static int sjDec(const unsigned char *p, U *o) {
    if (p[0] < 0x80) { *o = p[0]; return 1; }
    int n = p[0] >= 0xF0 && p[0] < 0xF5 ? 4 : p[0] >= 0xE0 && p[0] < 0xF0 ? 3 : p[0] >= 0xC2 && p[0] < 0xE0 ? 2 : 0;
    U c = n == 4 ? p[0] & 7 : n == 3 ? p[0] & 15 : p[0] & 31;
    for (int i = 1; i < n; i++) { if ((p[i] & 0xC0) != 0x80) { n = 0; break; } c = c << 6 | (p[i] & 0x3F); }
    if (!n || (n == 3 && (c < 0x800 || (c >= 0xD800 && c < 0xE000))) || (n == 4 && (c < 0x10000 || c > 0x10FFFF))) { *o = 0xFFFD; return 1; }
    *o = c; return n;
}
static int sjEnc(U c, char *e) {   /* 코드 포인트 → UTF-8 */
    if (c < 0x80) { e[0] = (char)c; return 1; }
    if (c < 0x800) { e[0] = (char)(0xC0 | c >> 6); e[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { e[0] = (char)(0xE0 | c >> 12); e[1] = (char)(0x80 | (c >> 6 & 63)); e[2] = (char)(0x80 | (c & 63)); return 3; }
    e[0] = (char)(0xF0 | c >> 18); e[1] = (char)(0x80 | (c >> 12 & 63)); e[2] = (char)(0x80 | (c >> 6 & 63)); e[3] = (char)(0x80 | (c & 63)); return 4;
}
/* ---- 글자의 종류 ---- */
#define IN(a, z) (c >= (a) && c <= (z))
static int sjSp(U c) { return c == ' ' || IN(9, 13) || c == 0x85 || c == 0xA0 || c == 0x1680 || IN(0x2000, 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000 || c == 0xFEFF || c == 0x200B; }
static int sjDig(U c) { return IN('0', '9') || IN(0xFF10, 0xFF19); }
static int sjEmoji(U c) { return IN(0x1F000, 0x1FAFF) || IN(0x2600, 0x27BF) || c == 0x2B50 || c == 0x2B55; }
static int sjJoin(U c) { return c == 0x200D || IN(0xFE00, 0xFE0F) || IN(0x300, 0x36F); }   /* 앞 글자에 붙는 것 */
static int sjHangul(U c) { return IN(0xAC00, 0xD7A3) || IN(0x1100, 0x11FF) || IN(0x3131, 0x318E) || IN(0xA960, 0xA97C) || IN(0xD7B0, 0xD7FB); }
static int sjPunct(U c) {
    if (c < 0x80) return c > ' ' && !IN('0', '9') && !IN('a', 'z') && !IN('A', 'Z');
    return (IN(0xA1, 0xBF) && c != 0xAA && c != 0xB5 && c != 0xBA) || c == 0xD7 || c == 0xF7 || IN(0x2010, 0x2027) || IN(0x2030, 0x205E) || IN(0x20A0, 0x20C0) || IN(0x2190, 0x25FF)
        || IN(0x3001, 0x3003) || IN(0x3008, 0x3020) || c == 0x30FB || IN(0xFF01, 0xFF0F) || IN(0xFF1A, 0xFF20) || IN(0xFF3B, 0xFF40) || IN(0xFF5B, 0xFF65) || IN(0xFE30, 0xFE6F);
}
static int sjLatin(U c) { return IN('a', 'z') || IN('A', 'Z') || c == 0xAA || c == 0xBA || (IN(0xC0, 0x24F) && c != 0xD7 && c != 0xF7) || IN(0x1E00, 0x1EFF) || IN(0xFF21, 0xFF3A) || IN(0xFF41, 0xFF5A); }
/* 1 = 큰 글자 · -1 = 작은 글자 · 0 = 없음 */
static int sjCase(U c) {
    if (IN('A', 'Z') || (IN(0xC0, 0xDE) && c != 0xD7) || IN(0x400, 0x42F) || IN(0x391, 0x3A9) || IN(0xFF21, 0xFF3A) || c == 0x178) return 1;
    if (IN('a', 'z') || (IN(0xDF, 0xFF) && c != 0xF7) || IN(0x430, 0x45F) || IN(0x3B1, 0x3C9) || IN(0xFF41, 0xFF5A)) return -1;
    if (IN(0x139, 0x148) || IN(0x179, 0x17E)) return c & 1 ? 1 : -1;
    if (IN(0x100, 0x17F) || IN(0x1E00, 0x1EFF) || IN(0x1F8, 0x21F)) return c & 1 ? -1 : 1;
    return 0;
}
static const char *sjScript(const U *w, int n) {
    int f = 0;   /* 1 라틴 2 한글 4 가나 8 한자 16 키릴 32 숫자 64 이모지 128 그 밖 */
    for (int i = 0; i < n; i++) {
        U c = w[i]; if (sjJoin(c)) continue;
        if (sjLatin(c)) f |= 1; else if (sjHangul(c)) f |= 2; else if (IN(0x3041, 0x30FF) || IN(0xFF66, 0xFF9F)) { if (c != 0x30FB) f |= 4; }
        else if (IN(0x4E00, 0x9FFF) || IN(0x3400, 0x4DBF) || IN(0xF900, 0xFAFF) || IN(0x20000, 0x3FFFF) || c == 0x3005) f |= 8;
        else if (IN(0x400, 0x52F)) f |= 16; else if (sjDig(c)) f |= 32; else if (sjEmoji(c)) f |= 64; else if (!sjPunct(c)) f |= 128;
    }
    if (!f) return "symbol";
    if (f & (1 | 2 | 4 | 8 | 16 | 128) && f & 32 && !(f & 64)) f &= ~32;   /* 글자에 섞인 숫자 (3개 · B2B) 는 글자 쪽으로 */
    if ((f & 12) == 12) f &= ~8;   /* 가나 + 한자 = 일본어 */
    return f == 1 ? "latin" : f == 2 ? "hangul" : f == 4 ? "kana" : f == 8 ? "han" : f == 16 ? "cyrillic" : f == 32 ? "number" : f == 64 ? "emoji" : f == 128 ? "other" : "mixed";
}
static const char *sjCaseOf(const U *w, int n) {
    int up = 0, lo = 0, first = 0, seen = 0;
    for (int i = 0; i < n; i++) { int k = sjCase(w[i]); if (!k) continue; if (!seen) { first = k; seen = 1; } if (k > 0) up++; else lo++; }
    return !seen ? "none" : !up ? "lower" : !lo ? (up == 1 ? "title" : "upper") : first > 0 && up == 1 ? "title" : "mixed";
}

/* ---- 어절 하나: [a, z) 안에서 낱말 [ws, we) 를 찾음 ---- */
typedef struct { int a, z, ws, we; } SjW;
static int sjAcro(const U *t, int a, int z) {   /* U.S. · J. — 글자마다 점 */
    if (z - a < 2 || (z - a) % 2) return 0;
    for (int i = a; i < z; i += 2) if (!sjLatin(t[i]) || t[i + 1] != '.') return 0;
    return z - a > 2 || sjCase(t[a]) > 0;
}
static SjW sjWord(const U *t, int a, int z) {
    SjW w = {a, z, a, z};
    while (w.ws < z && sjPunct(t[w.ws])) w.ws++;
    if (w.ws == z) { w.ws = w.we = a; return w; }   /* 부호뿐 → word "" · post 에 모두 */
    while (w.we > w.ws && sjPunct(t[w.we - 1])) w.we--;
    int e = w.we; while (e < z && (t[e] == '+' || t[e] == '#')) e++;   /* C++ · C# */
    if (e > w.we && sjLatin(t[w.we - 1]) && (e == z || t[e] != '(')) w.we = e;
    if (w.we < z && t[w.we] == '.' && sjAcro(t, w.ws, w.we + 1)) w.we++;
    return w;
}

/* ---- 문장의 끝인가 ---- */
static int sjIs(const U *t, int a, int z, const char *list) {   /* 작은 글자로 바꿔 " mr dr … " 안에 있나 */
    char k[24]; int n = 0; k[n++] = ' ';
    for (int i = a; i < z; i++) { U c = t[i]; if (n > 20 || c >= 0x80) return 0; k[n++] = (char)(IN('A', 'Z') ? c + 32 : c); }
    k[n++] = ' '; k[n] = 0; return strstr(list, k) != NULL;
}
static int sjClose(U c) { return c == '"' || c == '\'' || c == ')' || c == ']' || c == '}' || c == 0x2019 || c == 0x201D || c == 0xBB || c == 0x300D || c == 0x300F || c == 0x3011 || c == 0xFF09; }
static int sjWide(U c) { return c == 0x3002 || c == 0xFF01 || c == 0xFF1F || c == 0xFF61; }   /* 。！？｡ */
/* 점이 붙는 줄임말 — HARD: 뒤에 꼭 말이 이어짐 · SOFT: 문장 끝에도 옴 · NUM: 뒤가 숫자면 이어짐 */
#define SJ_HARD " mr mrs ms dr prof rev gen col capt lt sgt st mt vs e.g i.e e.g. i.e. cf fig figs vol eds approx dept univ messrs hon gov sen rep sr. sra srta mme mlle "
#define SJ_NUM " no nos p pp ch jan feb mar apr jun jul aug sep sept oct nov dec "
#define SJ_SOFT " etc inc ltd co cos corp bros jr sr ed ft oz lb lbs hr hrs min mins sec ave blvd rd ala ariz ark calif colo conn del fla ga ill ind kan ky la md mass mich minn miss mo mont neb nev okla ore pa tenn tex va vt wash wis wyo "
static int sjEnd(const U *t, const SjW *w, const SjW *nx, int first) {
    int e = w->z; while (e > w->a && sjClose(t[e - 1])) e--;
    if (e == w->a) return 0;
    U c = t[e - 1]; int nc = nx->we > nx->ws ? sjCase(t[nx->ws]) : 0;
    if (sjWide(c)) return 1;
    int quoted = e < w->z;                                             /* "Stop!" he said — 닫는 따옴표 뒤가 작은 글자면 이어짐 */
    if (c == '!' || c == '?' || c == 0x203C || c == 0x2047 || c == 0x2048 || c == 0x2049) return !(nc < 0 && quoted) && !(nc < 0 && sjIs(t, w->ws, w->we, " yahoo jeopardy "));
    if (c == 0x2026) return nc > 0;
    if (c != '.' || (nc < 0 && quoted)) return 0;
    if (e - w->a >= 2 && t[e - 2] == '.') return nc > 0;               /* ... */
    int n = w->we - w->ws, dig = n > 0; for (int i = w->ws; i < w->we; i++) if (!sjDig(t[i])) dig = 0;
    int nd = nx->we > nx->ws && sjDig(t[nx->ws]);
    if (dig && first && w->ws == w->a) return 0;                       /* 1. 첫째 */
    if (sjIs(t, w->ws, w->we, SJ_HARD)) return 0;
    if (nd && sjIs(t, w->ws, w->we, SJ_NUM)) return 0;                 /* No. 5 · Aug. 17 */
    if (n == 2 && t[w->we - 1] == '.') return 0;                       /* J. Smith */
    if (sjAcro(t, w->ws, w->we) || sjIs(t, w->ws, w->we, SJ_SOFT) || sjIs(t, w->ws, w->we, SJ_NUM))   /* 문장이 끝날 수도 — 뒤가 흔한 첫 낱말이거나 대소문자가 없는 글자일 때만 */
        return nx->we > nx->ws && ((nc == 0 && !nd && !sjPunct(t[nx->a])) || (nc > 0 && sjIs(t, nx->ws, nx->we, " the a an he she it they we you i but and in on at this that these those there his her its their our my if when while after as for so then what who how why where not no yes ")));
    return 1;   /* 뒤가 작은 글자로 시작해도 끝 (편하게 쓴 글: "it was good. my wife …") */
}

/* ---- 글 → 어절 · 문장 ---- */
static int sjWords(const U *t, int n, SjW *W) {   /* W 에는 n 칸이 있어야 함 → 어절 수 */
    int nw = 0;
    for (int i = 0; i < n; ) {
        if (sjSp(t[i])) { i++; continue; }
        int a = i; while (i < n && !sjSp(t[i])) i++;
        for (int s = a; s < i; ) {
            int e = s;
            while (e < i) {
                if (sjWide(t[e])) { while (e < i && (sjWide(t[e]) || sjClose(t[e]))) e++; break; }   /* 붙여 쓰는 말의 문장 끝 */
                if (e > s && e + 1 < i && !sjPunct(t[e - 1]) && (t[e] == 0x2014 || (t[e] == '-' && t[e + 1] == '-'))) {   /* 낱말—낱말 */
                    int q = e; while (q < i && (t[q] == 0x2014 || t[q] == '-')) q++;
                    if (q < i && !sjPunct(t[q])) { e = q; break; }
                    e = q; continue;
                }
                e++;
            }
            W[nw++] = sjWord(t, s, e); s = e;
        }
    }
    return nw;
}
static int sjLast(const U *t, const SjW *W, int k, int nw) {   /* 어절 k 에서 시작하는 문장의 마지막 어절 */
    int e = k;
    for (; e < nw - 1; e++) {
        int nl = 0; for (int i = W[e].z; i < W[e + 1].a; i++) if (t[i] == '\n' || (t[i] == '\r' && t[i + 1] != '\n') || t[i] == 0x2029) nl += t[i] == 0x2029 ? 2 : 1;
        if (nl >= 2 || sjEnd(t, &W[e], &W[e + 1], e == k)) break;   /* 빈 줄 = 문장 끝 */
    }
    return e;
}
/* ==== 공통 끝 ==== */

typedef struct { char *s; size_t n, cap; int bad; } SjBuf;
static void sjPut(SjBuf *b, const char *t, size_t n) {
    if (b->bad) return;
    if (b->n + n + 1 > b->cap) { size_t c = (b->n + n + 1) * 2; char *q = (char *)realloc(b->s, c); if (!q) { b->bad = 1; return; } b->s = q; b->cap = c; }
    memcpy(b->s + b->n, t, n); b->n += n; b->s[b->n] = 0;
}
static void sjS(SjBuf *b, const char *t) { sjPut(b, t, strlen(t)); }
static void sjI(SjBuf *b, long long v) { char t[32]; snprintf(t, sizeof t, "%lld", v); sjS(b, t); }

static void sjQ(SjBuf *b, const U *t, int n) {   /* "…" JSON 글자 */
    sjS(b, "\"");
    for (int i = 0; i < n; i++) {
        U c = t[i]; char e[12]; int k;
        if (c == '"' || c == '\\') { e[0] = '\\'; e[1] = (char)c; k = 2; }
        else if (c == '\n') { memcpy(e, "\\n", 2); k = 2; } else if (c == '\t') { memcpy(e, "\\t", 2); k = 2; } else if (c == '\r') { memcpy(e, "\\r", 2); k = 2; }
        else if (c < 0x20) k = snprintf(e, sizeof e, "\\u%04x", c);
        else k = sjEnc(c, e);
        sjPut(b, e, (size_t)k);
    }
    sjS(b, "\"");
}

#define SJ_SP(c) ((c) == '/' || (c) == ':' || (c) == ';' || (c) == '{' || (c) == '}' || (c) == '<')
static void sjJ(SjBuf *b, const char *key, const U *t, int n) {   /* JWST 칸 (docs/design/JWST.md): 특수 글자를 < ) 로 쌈 — 낱말에는 빈칸 · 줄바꿈이 없음 */
    char e[8]; sjS(b, key);
    for (int i = 0; i < n; ) {
        if (t[i] == '%') { sjS(b, "<%)"); i++; continue; }
        if (!SJ_SP(t[i])) { sjPut(b, e, (size_t)sjEnc(t[i++], e)); continue; }
        sjS(b, "<"); while (i < n && SJ_SP(t[i])) { e[0] = (char)t[i++]; sjPut(b, e, 1); } sjS(b, ")");
    }
}
static char *sjRun(const char *src, int pretty) {   /* 부른 쪽이 free · NULL = 메모리 부족 · pretty: 0 한 줄 JSON · 1 보기 좋은 JSON · 2 JWST */
    size_t L = strlen(src); U *t = (U *)malloc(sizeof(U) * (L + 1)); SjW *W = (SjW *)malloc(sizeof(SjW) * (L + 1)); SjBuf b = {0};
    if (!t || !W) { free(t); free(W); return NULL; }
    int n = 0, nw = 0; for (const unsigned char *p = (const unsigned char *)src; *p; ) p += sjDec(p, &t[n++]);
    nw = sjWords(t, n, W);
    const char *n1 = pretty ? "\n  " : "", *n2 = pretty ? "\n    " : "", *n3 = pretty ? "\n      " : "", *sp = pretty ? " " : "";
#define KEY(k) do { sjS(&b, "\"" k "\":"); sjS(&b, sp); } while (0)
#define SEP() do { sjS(&b, ","); sjS(&b, sp); } while (0)
    if (pretty == 2) sjS(&b, "data{");
    else { sjS(&b, "{"); sjS(&b, n1); KEY("type"); sjS(&b, "\"jbsent\""); SEP(); KEY("v"); sjS(&b, "1,"); sjS(&b, n1); KEY("text"); sjQ(&b, t, n); sjS(&b, ","); sjS(&b, n1); KEY("sentences"); sjS(&b, "["); }
    for (int k = 0, ns = 0; k < nw; ns++) {
        int e = sjLast(t, W, k, nw);
        if (pretty == 2) {   /* 문장 소켓 { 어절 소켓 { }}: w 낱말 · p 앞 부호 · e 뒤 부호 (있을 때만) */
            int one = k == e; if (ns) sjS(&b, ";\n");   /* 어절이 하나뿐인 문장은 { } 없이 (jaw.textJWST 와 같은 꼴) */
            for (int q = k; q <= e; q++) { SjW *w = &W[q]; sjJ(&b, q > k ? "}{w:" : one ? "w:" : "{{w:", t + w->ws, w->we - w->ws); if (w->ws > w->a) sjJ(&b, "/p:", t + w->a, w->ws - w->a); if (w->z > w->we) sjJ(&b, "/e:", t + w->we, w->z - w->we); }
            if (!one) sjS(&b, "}}");
            k = e + 1; continue;
        }
        int s0 = W[k].a, s1 = W[e].z;
        if (ns) sjS(&b, ","); sjS(&b, n2); sjS(&b, "{"); KEY("text"); sjQ(&b, t + s0, s1 - s0); SEP(); KEY("start"); sjI(&b, s0 + 1); SEP(); KEY("len"); sjI(&b, s1 - s0); SEP(); KEY("words"); sjS(&b, "[");
        for (int q = k; q <= e; q++) {
            SjW *w = &W[q];
            if (q > k) sjS(&b, ","); sjS(&b, n3); sjS(&b, "{"); KEY("i"); sjI(&b, q - k + 1); SEP(); KEY("raw"); sjQ(&b, t + w->a, w->z - w->a); SEP(); KEY("pre"); sjQ(&b, t + w->a, w->ws - w->a); SEP();
            KEY("word"); sjQ(&b, t + w->ws, w->we - w->ws); SEP(); KEY("post"); sjQ(&b, t + w->we, w->z - w->we); SEP(); KEY("start"); sjI(&b, w->a + 1); SEP(); KEY("len"); sjI(&b, w->z - w->a); SEP();
            KEY("script"); sjS(&b, "\""); sjS(&b, sjScript(t + w->ws, w->we - w->ws)); sjS(&b, "\""); SEP(); KEY("case"); sjS(&b, "\""); sjS(&b, sjCaseOf(t + w->ws, w->we - w->ws)); sjS(&b, "\"}");
        }
        sjS(&b, n2); sjS(&b, "]}"); k = e + 1;
    }
    if (pretty == 2) sjS(&b, "}"); else { if (nw) sjS(&b, n1); sjS(&b, "]"); if (pretty) sjS(&b, "\n"); sjS(&b, "}"); }
    free(t); free(W); if (b.bad) { free(b.s); return NULL; }
    return b.s;
}

#ifndef SENTJSON_CLI
static char *SJ_OUT;   /* 다음 부르기까지 남음 */
static const char *sjKeep(const char *text, int pretty) { free(SJ_OUT); SJ_OUT = sjRun(text ? text : "", pretty); return SJ_OUT ? SJ_OUT : pretty == 2 ? "data{}" : "{\"type\":\"jbsent\",\"v\":1,\"text\":\"\",\"sentences\":[]}"; }
JB_EXPORT const char *extract(const char *text) { return sjKeep(text, 0); }          /* 한 줄 JSON */
JB_EXPORT const char *extractPretty(const char *text) { return sjKeep(text, 1); }    /* 사람이 읽기 좋게 줄을 바꾼 JSON */
JB_EXPORT const char *extractJwst(const char *text) { return sjKeep(text, 2); }      /* JWST: 문장 소켓 안에 어절 소켓 하나씩 (w 낱말 · p 앞 부호 · e 뒤 부호) */
#else
int main(int ac, char **av) {
    int mode = 1; const char *path = NULL;   /* 1 = 보기 좋게 · 0 = 한 줄 (-c) · 2 = 입력 한 줄마다 JSON 한 줄 (-l · .jsonl) · 3 = JWST (-j) */
    for (int i = 1; i < ac; i++) {
        if (!strcmp(av[i], "-c")) mode = 0; else if (!strcmp(av[i], "-l")) mode = 2; else if (!strcmp(av[i], "-j")) mode = 3;
        else if (av[i][0] == '-' && av[i][1]) { fprintf(stderr, "쓰는 법: sentjson [-c | -l | -j] [파일]\n  (없음) 보기 좋은 JSON · -c 한 줄 JSON · -l 입력 한 줄마다 JSON 한 줄 (.jsonl) · -j JWST\n  파일이 없으면 표준 입력에서 읽음\n"); return 2; }
        else path = av[i];
    }
    FILE *f = path && strcmp(path, "-") ? fopen(path, "rb") : stdin; if (!f) { fprintf(stderr, "'%s' 을(를) 열 수 없습니다\n", path); return 1; }
    SjBuf in = {0}; char tmp[65536]; size_t g; while ((g = fread(tmp, 1, sizeof tmp, f)) > 0) { for (size_t i = 0; i < g; i++) if (!tmp[i]) tmp[i] = ' '; sjPut(&in, tmp, g); }
    if (f != stdin) fclose(f);
    if (in.bad) { fprintf(stderr, "메모리가 모자랍니다\n"); return 1; }
    char *p = in.s ? in.s : tmp; if (!in.s) tmp[0] = 0;
    while (1) {
        char *nl = mode == 2 ? strchr(p, '\n') : NULL; if (nl) *nl = 0;
        if (mode != 2 || p[strspn(p, " \t\r")]) { char *o = sjRun(p, mode == 3 ? 2 : mode == 1); if (!o) { fprintf(stderr, "메모리가 모자랍니다\n"); return 1; } puts(o); free(o); }
        if (!nl) break; p = nl + 1;
    }
    free(in.s); return 0;
}
#endif
