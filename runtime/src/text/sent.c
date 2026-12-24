/* text/sent.c — 글 → 어절 → 문장 (0.11.1 · nplus.c 가 포함하는 조각 · 따로 컴파일하지 않음)
 * 말에 매이지 않는 규칙만. 도구 tools/sentjson 은 파일 하나로 써야 해서 아래 공통 부분을 그대로 가짐 — 고치면 두 곳을 함께 (tools/sentjson/test.py 가 같은지 봄) */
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
