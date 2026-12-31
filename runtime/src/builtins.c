/* 수학 · 문자열 함수 (편집기의 MATH · STRF) · 키 이름 · ease · 기준점 · 파일 종류 */
#define _CRT_RAND_S /* rand_s (안전한 난수 · Windows) */
#include "jb.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <stdint.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define D2R (M_PI / 180.0)
#define R2D (180.0 / M_PI)

static const struct {
    const char *n;
    int a;
    const char *r;
} MATH[] = {{"sin", 1, "float"},     {"cos", 1, "float"},      {"tan", 1, "float"},     {"asin", 1, "float"},
            {"acos", 1, "float"},    {"atan", 1, "float"},     {"atan2", 2, "float"},   {"sinRad", 1, "float"},
            {"cosRad", 1, "float"},  {"tanRad", 1, "float"},   {"asinRad", 1, "float"}, {"acosRad", 1, "float"},
            {"atanRad", 1, "float"}, {"atan2Rad", 2, "float"}, {"sqrt", 1, "float"},    {"pow", 2, "float"},
            {"ln", 1, "float"},      {"log10", 1, "float"},    {"abs", 1, "same"},      {"floor", 1, "int"},
            {"ceil", 1, "int"},      {"round", 1, "int"},      {"min", 2, "num"},       {"max", 2, "num"},
            {"random", 2, "float"},  {"pi", 0, "float"},       {"digits", 1, "int"},    {NULL, 0, NULL}};

/* random(a, b) 의 [0, 1) — xorshift64* · 씨는 처음 쓸 때 안전한 난수 (jb_rand_token) 로 (예전: time(NULL) + rand() —
 * 같은 초에 켠 프로그램이 같은 수열 · Windows 는 32768 가지뿐) */
char *jb_rand_token(int n);

static double jb_rand01(void) {
    static unsigned long long st;
#ifndef JB_WASM
    if (!st) {
        unsigned long long emu_seed(void);
        st = emu_seed();
    } /* Emulator 지점 재생 = 같은 씨 (JDH_RUN_SEED) */
#endif
    if (!st) {
        char *t = jb_rand_token(16);
        st = strtoull(t, NULL, 16) ^ 0x9E3779B97F4A7C15ULL;
        free(t);
        if (!st) st = 88172645463325252ULL;
    }
    st ^= st >> 12;
    st ^= st << 25;
    st ^= st >> 27;
    return (double)((st * 2685821657736338717ULL) >> 11) / 9007199254740992.0;
}

static int mi(const char *n) {
    for (int i = 0; MATH[i].n; i++)
        if (!strcmp(MATH[i].n, n)) return i;
    return -1;
}

int math_n(const char *n) {
    int i = mi(n);
    return i < 0 ? -1 : MATH[i].a;
}

const char *math_r(const char *n) {
    int i = mi(n);
    return i < 0 ? "float" : MATH[i].r;
}

static double js_round(double x) { return floor(x + 0.5); }

double math_call(const char *n, double *x) {
    switch (mi(n)) {
        case 0: return sin(x[0] * D2R);
        case 1: return cos(x[0] * D2R);
        case 2: return tan(x[0] * D2R);
        case 3: return asin(x[0]) * R2D;
        case 4: return acos(x[0]) * R2D;
        case 5: return atan(x[0]) * R2D;
        case 6: return atan2(x[0], x[1]) * R2D;
        case 7: return sin(x[0]);
        case 8: return cos(x[0]);
        case 9: return tan(x[0]);
        case 10: return asin(x[0]);
        case 11: return acos(x[0]);
        case 12: return atan(x[0]);
        case 13: return atan2(x[0], x[1]);
        case 14: return sqrt(x[0]);
        case 15: return pow(x[0], x[1]);
        case 16: return log(x[0]);
        case 17: return log10(x[0]);
        case 18: return fabs(x[0]);
        case 19: return floor(x[0]);
        case 20: return ceil(x[0]);
        case 21: return js_round(x[0]);
        case 22: return isnan(x[0]) || isnan(x[1]) ? NAN : x[0] < x[1] ? x[0] : x[1];
        case 23: return isnan(x[0]) || isnan(x[1]) ? NAN : x[0] > x[1] ? x[0] : x[1];
        case 24: return x[0] + (x[1] - x[0]) * jb_rand01();
        case 25: return M_PI;
        case 26: { /* digits(x) — 정수 부분의 자릿수 (부호 · 소수는 빼고 · 0 = 1) */
            double v = fabs(x[0]);
            if (!isfinite(v)) return 0;
            v = floor(v);
            int d = 1;
            while (v >= 10) {
                v = floor(v / 10);
                d++;
            }
            return d;
        }
    }
    return 0;
}

/* ---------- 문자열 (UTF-8 글자 단위) ---------- */
static const struct {
    const char *n;
    const char *a;
    int r;
} STRF[] = {{"strLen", "s", TY_INT},
            {"subStr", "sii", TY_STRING},
            {"charAt", "si", TY_STRING},
            {"findStr", "ss", TY_INT},
            {"replaceStr", "sss", TY_STRING},
            {"upperStr", "s", TY_STRING},
            {"lowerStr", "s", TY_STRING},
            {"trimStr", "s", TY_STRING},
            {"startsWith", "ss", TY_BIT},
            {"endsWith", "ss", TY_BIT},
            {"toInt", "s", TY_INT},
            {"toFloat", "s", TY_FLOAT},
            {"splitStr", "ss", TY_LIST},
            /* 서버 · 데이터용 (편집기의 STRF 와 같은 규칙) · 13 ~ */
            {"joinStr", "ls", TY_STRING},
            {"toJson", "a", TY_STRING},
            {"fromJson", "s", TY_COMPOUND},
            {"urlEncode", "s", TY_STRING},
            {"urlDecode", "s", TY_STRING},
            {"base64", "s", TY_STRING},
            {"fromBase64", "s", TY_STRING},
            {"sha256Str", "s", TY_STRING},
            {"randomToken", "i", TY_STRING},
            {"runId", "", TY_STRING},
            {NULL, NULL, 0}};

static int si(const char *n) {
    for (int i = 0; STRF[i].n; i++)
        if (!strcmp(STRF[i].n, n)) return i;
    return -1;
}

int strf_n(const char *n, const char **sig, int *rty) {
    int i = si(n);
    if (i < 0) return -1;
    *sig = STRF[i].a;
    *rty = STRF[i].r;
    return (int)strlen(STRF[i].a);
}

/* JS 문자열은 UTF-16 — Array.from 은 코드 포인트. 글자 = 코드 포인트 */
static int u8len(const char *s) { /* 글자 수 (UTF-8 이어지는 바이트 10xxxxxx 를 뺌) — 8 바이트씩 */
    size_t L = strlen(s), i = 0, c = 0;
    for (; i + 8 <= L; i += 8) {
        unsigned long long w;
        memcpy(&w, s + i, 8);
        c += (size_t)__builtin_popcountll(w & ~(w << 1) & 0x8080808080808080ULL);
    }
    for (; i < L; i++)
        if (((unsigned char)s[i] & 0xC0) == 0x80) c++;
    return (int)(L - c);
}

static const char *u8at(const char *s, long k) {
    while (*s && k > 0) {
        s++;
        while (((unsigned char)*s & 0xC0) == 0x80) s++;
        k--;
    }
    return s;
}

static char *substr8(const char *s, double f0, double n0) {
    long f = (long)trunc(f0), n = (long)trunc(n0);
    if (f < 1) {
        n += f - 1;
        f = 1;
    }
    if (n <= 0) return jb_strdup("");
    const char *a = u8at(s, f - 1), *b = u8at(a, n);
    return jb_strndup(a, b - a);
}

static int isws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

static char *trim(const char *s) {
    while (isws(*s)) s++;
    size_t L = strlen(s);
    while (L && isws(s[L - 1])) L--;
    return jb_strndup(s, L);
}

static double strnum(const char *s) { /* JS Number(trim(s)) — 숫자가 아니면 0 */
    char *t = trim(s);
    double v = 0;
    if (*t) {
        char *e;
        const char *p = t;
        if ((p[0] == '0') && (p[1] == 'x' || p[1] == 'X')) v = (double)strtoll(p + 2, &e, 16);
        else if (!strcmp(p, "Infinity") || !strcmp(p, "+Infinity")) v = INFINITY;
        else if (!strcmp(p, "-Infinity")) v = -INFINITY;
        else {
            v = strtod(p, &e);
            if (*e || isalpha((unsigned char)p[0]) || (p[0] && strchr("+-", p[0]) && isalpha((unsigned char)p[1])))
                v = NAN;
        }
        if (!isfinite(v)) v = 0;
    }
    free(t);
    return v;
}

static int utf8ok(const unsigned char *b,
                  size_t n) { /* 올바른 UTF-8 · 0 바이트 없음 (웹의 TextDecoder fatal 과 같게) */
    for (size_t i = 0; i < n;) {
        unsigned c = b[i];
        if (!c) return 0;
        int k = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
        if (k < 0 || i + k >= n + (k == 0)) {
            if (k) return 0;
        }
        if (k == 1 && c < 0xC2) return 0;
        unsigned cp = k == 0 ? c : k == 1 ? c & 31 : k == 2 ? c & 15 : c & 7;
        for (int j = 1; j <= k; j++) {
            if (i + j >= n || (b[i + j] & 0xC0) != 0x80) return 0;
            cp = cp << 6 | (b[i + j] & 63);
        }
        if ((k == 2 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) || (k == 3 && (cp < 0x10000 || cp > 0x10FFFF)))
            return 0;
        i += k + 1;
    }
    return 1;
}

static char *urlEnc(const char *s) { /* encodeURIComponent 와 같음 */
    size_t L = strlen(s);
    char *o = jb_alloc(L * 3 + 1), *w = o;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (isalnum(*p) || strchr("-_.!~*'()", *p)) *w++ = (char)*p;
        else w += sprintf(w, "%%%02X", *p);
    }
    *w = 0;
    return o;
}

static char *urlDec(const char *s) { /* + → 빈칸 · %XX · 틀린 % 는 그대로 · 결과가 UTF-8 이 아니면 원래 글자 */
    size_t L = strlen(s);
    char *o = jb_alloc(L + 1);
    size_t n = 0;
    for (size_t i = 0; i < L; i++) {
        if (s[i] == '+') {
            o[n++] = ' ';
            continue;
        }
        if (s[i] == '%' && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
            char h[3] = {s[i + 1], s[i + 2], 0};
            o[n++] = (char)strtol(h, NULL, 16);
            i += 2;
            continue;
        }
        o[n++] = s[i];
    }
    o[n] = 0;
    if (!utf8ok((unsigned char *)o, n)) {
        free(o);
        return jb_strdup(s);
    }
    return o;
}

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static char *b64enc(const unsigned char *b, size_t n) {
    char *o = jb_alloc((n + 2) / 3 * 4 + 1), *w = o;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = b[i] << 16 | (i + 1 < n ? b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
        *w++ = B64[v >> 18 & 63];
        *w++ = B64[v >> 12 & 63];
        *w++ = i + 1 < n ? B64[v >> 6 & 63] : '=';
        *w++ = i + 2 < n ? B64[v & 63] : '=';
    }
    *w = 0;
    return o;
}

static char *b64dec(const char *s) { /* 틀리거나 글자가 아니면 "" (웹의 fromB64 와 같게) */
    size_t L = strlen(s);
    char *t = jb_alloc(L + 1);
    size_t m = 0;
    for (size_t i = 0; i < L; i++)
        if (s[i] != '\r' && s[i] != '\n' && s[i] != ' ') t[m++] = s[i];
    t[m] = 0;
    size_t pad = 0;
    while (pad < m && pad < 2 && t[m - 1 - pad] == '=') pad++;
    for (size_t i = 0; i < m - pad; i++)
        if (!strchr(B64, t[i]) || !t[i]) {
            free(t);
            return jb_strdup("");
        }
    for (size_t i = m - pad; i < m; i++)
        if (t[i] != '=') {
            free(t);
            return jb_strdup("");
        }
    if (m % 4 == 1) {
        free(t);
        return jb_strdup("");
    }
    unsigned char *o = jb_alloc(m / 4 * 3 + 4);
    size_t n = 0;
    unsigned acc = 0;
    int bits = 0;
    for (size_t i = 0; i < m - pad; i++) {
        acc = acc << 6 | (unsigned)(strchr(B64, t[i]) - B64);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            o[n++] = (unsigned char)(acc >> bits & 255);
        }
    }
    free(t);
    o[n] = 0;
    if (!utf8ok(o, n)) {
        free(o);
        return jb_strdup("");
    }
    return (char *)o;
}

static void sha256raw(const unsigned char *m, size_t L, uint32_t H[8]);

/* Locmitt 의 짧은 코드 */
void jb_sha256(const void *m, size_t L, unsigned char out[32]) {
    uint32_t H[8];
    sha256raw((const unsigned char *)m, L, H);
    for (int i = 0; i < 8; i++) {
        out[i * 4] = (unsigned char)(H[i] >> 24);
        out[i * 4 + 1] = (unsigned char)(H[i] >> 16);
        out[i * 4 + 2] = (unsigned char)(H[i] >> 8);
        out[i * 4 + 3] = (unsigned char)H[i];
    }
}

static char *sha256hex(const unsigned char *m, size_t L) {
    uint32_t H[8];
    sha256raw(m, L, H);
    char *out = jb_alloc(65);
    for (int i = 0; i < 8; i++) sprintf(out + i * 8, "%08x", H[i]);
    return out;
}

static void sha256raw(const unsigned char *m, size_t L, uint32_t H0[8]) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t H[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    size_t n = ((L + 9 + 63) / 64) * 64;
    unsigned char *b = calloc(n, 1);
    memcpy(b, m, L);
    b[L] = 0x80;
    uint64_t bitsL = (uint64_t)L * 8;
    for (int i = 0; i < 8; i++) b[n - 1 - i] = (unsigned char)(bitsL >> (8 * i));
#define ROR(x, k) (((x) >> (k)) | ((x) << (32 - (k))))
    for (size_t o = 0; o < n; o += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t)b[o + i * 4] << 24 | b[o + i * 4 + 1] << 16 | b[o + i * 4 + 2] << 8 | b[o + i * 4 + 3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3),
                     s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = H[0], bb = H[1], c = H[2], d = H[3], e = H[4], f = H[5], g = H[6], h = H[7];
        for (int i = 0; i < 64; i++) {
            uint32_t t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i],
                     t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & bb) ^ (a & c) ^ (bb & c));
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = bb;
            bb = a;
            a = t1 + t2;
        }
        H[0] += a;
        H[1] += bb;
        H[2] += c;
        H[3] += d;
        H[4] += e;
        H[5] += f;
        H[6] += g;
        H[7] += h;
    }
#undef ROR
    free(b);
    memcpy(H0, H, sizeof H);
}

/* 안전한 난수 (Windows rand_s · 그 밖 /dev/urandom) → 16진수 n 글자 · n 은 run.c 가 1 ~ 1024 로 검사 */
char *jb_rand_token(int n) {
    int nb = (n + 1) / 2;
    unsigned char *b = jb_alloc((size_t)nb + 1);
    int ok = 0;
#ifdef _WIN32
    ok = 1;
    for (int i = 0; i < nb; i += 4) {
        unsigned v = 0;
        if (rand_s(&v)) {
            ok = 0;
            break;
        }
        for (int k = 0; k < 4 && i + k < nb; k++) b[i + k] = (unsigned char)(v >> (8 * k));
    }
#else
    FILE *f = fopen("/dev/urandom", "rb");
    if (f) {
        ok = fread(b, 1, (size_t)nb, f) == (size_t)nb;
        fclose(f);
    }
#endif
    if (!ok)
        for (int i = 0; i < nb; i++) b[i] = (unsigned char)(rand() & 255);
    char *o = jb_alloc((size_t)nb * 2 + 1);
    for (int i = 0; i < nb; i++) sprintf(o + i * 2, "%02x", b[i]);
    o[n] = 0;
    free(b);
    return o;
}

static int32_t toi32(double x) {
    if (!isfinite(x)) return 0;
    double t = fmod(trunc(x), 4294967296.0);
    if (t < 0) t += 4294967296.0;
    return (int32_t)(uint32_t)t;
}

Value strf_call(const char *n, Value *a) {
    const char *s0 = a[0].k == V_STR ? a[0].u.s : "";
    switch (si(n)) {
        case 0: return v_num(u8len(s0));
        case 1: return v_strown(substr8(s0, a[1].u.n, a[2].u.n));
        case 2: return v_strown(substr8(s0, a[1].u.n, 1));
        case 3: {
            const char *p = strstr(s0, a[1].u.s);
            if (!p) return v_num(0);
            int k = 0;
            for (const char *q = s0; q < p; q++)
                if (((unsigned char)*q & 0xC0) != 0x80) k++;
            return v_num(k + 1);
        }
        case 4: {
            const char *o = a[1].u.s, *nw = a[2].u.s;
            if (!*o) return v_str(s0);
            size_t lo = strlen(o), ln = strlen(nw), cap = strlen(s0) + 1, len = 0;
            char *r = jb_alloc(cap);
            for (const char *p = s0; *p;) {
                if (!strncmp(p, o, lo)) {
                    if (len + ln + 1 > cap) {
                        cap = (len + ln + 1) * 2;
                        r = jb_realloc(r, cap);
                    }
                    memcpy(r + len, nw, ln);
                    len += ln;
                    p += lo;
                } else {
                    if (len + 2 > cap) {
                        cap *= 2;
                        r = jb_realloc(r, cap);
                    }
                    r[len++] = *p++;
                }
            }
            r[len] = 0;
            return v_strown(r);
        }
        case 5:
        case 6: {
            char *r = jb_strdup(s0);
            for (char *p = r; *p; p++)
                if ((unsigned char)*p < 0x80) *p = si(n) == 5 ? (char)toupper(*p) : (char)tolower(*p);
            return v_strown(r);
        }
        case 7: return v_strown(trim(s0));
        case 8: return v_num(!strncmp(s0, a[1].u.s, strlen(a[1].u.s)));
        case 9: {
            size_t lh = strlen(s0), lt = strlen(a[1].u.s);
            return v_num(lt <= lh && !strcmp(s0 + lh - lt, a[1].u.s));
        }
        case 10: return v_num(toi32(trunc(strnum(s0))));
        case 11: return v_num(strnum(s0));
        case 12: {
            const char *sep = a[1].u.s;
            Value l = v_list(0);
            if (!*sep) {
                for (const char *p = s0; *p;) {
                    const char *q = u8at(p, 1);
                    list_push(l.u.l, v_strown(jb_strndup(p, q - p)));
                    p = q;
                }
            } else {
                size_t ls = strlen(sep);
                const char *p = s0;
                for (;;) {
                    const char *q = strstr(p, sep);
                    if (!q) {
                        list_push(l.u.l, v_str(p));
                        break;
                    }
                    list_push(l.u.l, v_strown(jb_strndup(p, q - p)));
                    p = q + ls;
                }
            }
            return l;
        }
        case 13: { /* joinStr(리스트, sep) */
            Value L = a[0];
            size_t cap = 64, len = 0;
            char *r = jb_alloc(cap);
            r[0] = 0;
            const char *sep = a[1].k == V_STR ? a[1].u.s : "";
            if (L.k == V_LIST)
                for (int i = 0; i < L.u.l->n; i++) {
                    char *t = fmt_any(L.u.l->items[i]);
                    size_t need = len + strlen(t) + strlen(sep) + 1;
                    if (need > cap) {
                        cap = need * 2;
                        r = jb_realloc(r, cap);
                    }
                    if (i) {
                        strcpy(r + len, sep);
                        len += strlen(sep);
                    }
                    strcpy(r + len, t);
                    len += strlen(t);
                    free(t);
                }
            return v_strown(r);
        }
        case 14: return v_strown(json_of(a[0]));
        case 16: return v_strown(urlEnc(s0));
        case 17: return v_strown(urlDec(s0));
        case 18: return v_strown(b64enc((const unsigned char *)s0, strlen(s0)));
        case 19: return v_strown(b64dec(s0));
        case 20: return v_strown(sha256hex((const unsigned char *)s0, strlen(s0)));
    }
    return v_num(0);
}

/* ---------- 키 이름 ---------- */
const char *key_canon(const char *n, char *buf, size_t bn) {
    size_t i = 0;
    for (; n[i] && i + 1 < bn; i++) buf[i] = (char)tolower((unsigned char)n[i]);
    buf[i] = 0;
    static const char *AL[][2] = {{" ", "space"},
                                  {"spacebar", "space"},
                                  {"return", "enter"},
                                  {"escape", "esc"},
                                  {"control", "ctrl"},
                                  {"arrowup", "up"},
                                  {"arrowdown", "down"},
                                  {"arrowleft", "left"},
                                  {"arrowright", "right"},
                                  {"shiftleft", "shift"},
                                  {"shiftright", "shift"},
                                  {"controlleft", "ctrl"},
                                  {"controlright", "ctrl"},
                                  {"altleft", "alt"},
                                  {"altright", "alt"},
                                  {"metaleft", "meta"},
                                  {"metaright", "meta"},
                                  {"numpadenter", "enter"},
                                  {NULL, NULL}};
    for (int k = 0; AL[k][0]; k++)
        if (!strcmp(buf, AL[k][0])) {
            snprintf(buf, bn, "%s", AL[k][1]);
            break;
        }
    return buf;
}

/* ---------- ease · 기준점 ---------- */
int jb_ease_id(const char *v) {
    char b[32];
    size_t i = 0;
    for (; v[i] && i < 31; i++) b[i] = (char)tolower((unsigned char)v[i]);
    b[i] = 0;
    if (!strcmp(b, "linear")) return 0;
    if (!strcmp(b, "sin")) return 1;
    if (!strcmp(b, "sinright")) return 2;
    if (!strcmp(b, "sinleft")) return 3;
    return -1;
}

int jb_ease_ok(const char *v) { return jb_ease_id(v) >= 0; }

double jb_ease(int id, double k) {
    const double S45 = sqrt(0.5);
    switch (id) {
        case 1: return sin(k * M_PI / 2);
        case 2: return sin(k * M_PI / 4) / S45;
        case 3: return (sin(M_PI / 4 + k * M_PI / 4) - S45) / (1 - S45);
        /* moveEase 종류 1 ~ 6 (+10) */
        case 11: return k < 0.5 ? 4 * k * k * k : 1 - pow(-2 * k + 2, 3) / 2; /* ease in-out (cubic) */
        case 12: return k * k * k; /* ease in */
        case 13: return 1 - pow(1 - k, 3); /* ease out */
        case 14: return (1 - cos(k * M_PI)) / 2; /* sin in-out */
        case 15: return 1 - cos(k * M_PI / 2); /* sin in */
        case 16: return sin(k * M_PI / 2); /* sin out */
    }
    return k;
}

int jb_parse_nudge(const char *v, int *nx, int *ny) {
    char t[64];
    int n = 0;
    for (const char *p = v; *p && n < 63; p++) {
        char c = (char)tolower((unsigned char)*p);
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '-' || c == '_' || c == ',') continue;
        t[n++] = c;
    }
    t[n] = 0;
    if (!strcmp(t, "center") || !strcmp(t, "middle") || !strcmp(t, "centre")) {
        *nx = *ny = 0;
        return 1;
    }
    if (!n) return 0;
    const char *A[] = {"top", "bottom"}, *B[] = {"left", "right"};
    int v1 = -1, h1 = -1;
    /* (top|bottom)?(left|right)? 또는 (left|right)?(top|bottom)? */
    for (int order = 0; order < 2; order++) {
        const char *p = t;
        int vv = -1, hh = -1;
        for (int step = 0; step < 2; step++) {
            int vert = (order == 0) ? step == 0 : step == 1;
            const char **set = vert ? A : B;
            for (int q = 0; q < 2; q++)
                if (!strncmp(p, set[q], strlen(set[q]))) {
                    if (vert) vv = q;
                    else hh = q;
                    p += strlen(set[q]);
                    break;
                }
        }
        if (!*p) {
            v1 = vv;
            h1 = hh;
            goto ok;
        }
    }
    return 0;
ok:
    *nx = h1 == 0 ? 1 : h1 == 1 ? -1 : 0;
    *ny = v1 == 0 ? -1 : v1 == 1 ? 1 : 0;
    return 1;
}

/* ---------- 파일 종류 ---------- */
static int extIn(const char *p, const char *const *ex) {
    const char *d = strrchr(p, '.');
    if (!d) return 0;
    char e[16];
    size_t i = 0;
    for (d++; *d && i < 15; d++) e[i++] = (char)tolower((unsigned char)*d);
    e[i] = 0;
    for (; *ex; ex++)
        if (!strcmp(e, *ex)) return 1;
    return 0;
}

int jb_is_img(const char *p) {
    static const char *const X[] = {"png", "jpg", "jpeg", "gif", "webp", "bmp", NULL};
    return extIn(p, X);
}

int jb_is_vid(const char *p) {
    static const char *const X[] = {"mp4", "m4v", "mov", "webm", "mkv", "avi", "wmv", "mpg", "mpeg", "ogv", NULL};
    return extIn(p, X);
}

int jb_is_aud(const char *p) {
    static const char *const X[] = {"wav", "mp3", "ogg", "m4a", NULL};
    return extIn(p, X);
}

int jb_is_ttf(const char *p) {
    static const char *const X[] = {"ttf", "otf", NULL};
    return extIn(p, X);
}

/* 3D 모델 (obJector · m3_load) */
int jb_is_obj(const char *p) {
    static const char *const X[] = {"obj", "gltf", "glb", "stl", "ply", NULL};
    return extIn(p, X);
}

int jb_is_tl(const char *p) {
    static const char *const X[] = {"tl", NULL};
    return extIn(p, X);
}

#include "check/c07_filehead.c"
