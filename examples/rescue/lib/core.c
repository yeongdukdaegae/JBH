/* core.c — Rescue 의 C 엔진: 바이트 분석 · 복호화 · 약한 키 찾기
 *   · 원본 파일은 읽기 전용으로만 엶 · 쓰는 파일은 늘 새로 만듦 (이미 있으면 실패 · "wbx")
 *   · JB_EXPORT 함수는 글자 · 숫자만 주고받음 → JAW (lib/core.jbl) 와 명령줄 (lib/native.py 의 ctypes) 이 같은 파일을 씀
 *   · 여기에는 "암호화" 함수가 없음 (블록 암호는 푸는 쪽만 · 흐름 암호는 원래 앞뒤가 같음)
 */
#include "jdh.h"
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

typedef unsigned char u8;
typedef uint32_t u32;
typedef uint64_t u64;

/* ── 파일 (UTF-8 경로 · 2 GB 넘는 파일) ── */
static FILE *fopen8(const char *path, const char *mode) {
#ifdef _WIN32
    wchar_t w[4096], m[8]; int i;
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 4096)) return NULL;
    for (i = 0; mode[i] && i < 7; i++) m[i] = (wchar_t)mode[i];
    m[i] = 0;
    return _wfopen(w, m);
#else
    return fopen(path, mode);
#endif
}
static int seek8(FILE *f, double off) {
#ifdef _WIN32
    return _fseeki64(f, (long long)off, SEEK_SET);
#else
    return fseeko(f, (off_t)off, SEEK_SET);
#endif
}
static void remove8(const char *path) {
#ifdef _WIN32
    wchar_t w[4096];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 4096)) _wremove(w);
#else
    remove(path);
#endif
}

/* ── 돌려줄 글자 (다음 호출까지 유효 · 엔진이 바로 복사) ── */
#if defined(_MSC_VER)
#define TLS __declspec(thread)      /* 명령줄 판은 씨앗 찾기를 여러 스레드로 나눠 부름 → 작업 자리는 스레드마다 따로 */
#else
#define TLS __thread
#endif
static TLS char *g_out; static TLS size_t g_len, g_cap;
static void o_reset(void) { g_len = 0; if (g_out) g_out[0] = 0; }
static void o_add(const char *fmt, ...) {
    va_list ap; int n;
    va_start(ap, fmt); n = vsnprintf(NULL, 0, fmt, ap); va_end(ap);
    if (n < 0) return;
    if (g_len + (size_t)n + 1 > g_cap) {
        size_t c = (g_len + (size_t)n + 1) * 2 + 256; char *p = realloc(g_out, c);
        if (!p) return;
        g_out = p; g_cap = c;
    }
    va_start(ap, fmt); vsnprintf(g_out + g_len, g_cap - g_len, fmt, ap); va_end(ap);
    g_len += (size_t)n;
}
static const char *o_done(void) { return g_out ? g_out : ""; }
static const char *o_err(const char *m) { o_reset(); o_add("{\"error\":\"%s\"}", m); return o_done(); }
static void o_hex(const u8 *b, int n) { int i; for (i = 0; i < n; i++) o_add("%02x", b[i]); }
static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static int unhex(const char *s, u8 *out, int max) {   /* 바이트 수 · 틀리면 -1 */
    int n = 0;
    while (s[0] && s[1]) {
        int a = hexv(s[0]), b = hexv(s[1]);
        if (a < 0 || b < 0 || n >= max) return -1;
        out[n++] = (u8)(a << 4 | b); s += 2;
    }
    return *s ? -1 : n;
}

/* ── 1. 칸 분석 ──
 *   Z 모두 0 · C 한 값으로 덮임 · T 글 · R 난수 같음 (암호화 · 난수 덮어쓰기 · 잘 눌린 압축) · H 치우친 고엔트로피 (압축) · D 구조 있는 자료 · S 너무 짧음 */
static char classify(const u8 *b, int n, double *ent) {
    u32 c[256]; int i, ctrl = 0; double h = 0, sq = 0, chi, x;
    memset(c, 0, sizeof c); *ent = 0;
    if (n <= 0) return 'S';
    for (i = 0; i < n; i++) c[b[i]]++;
    if (c[b[0]] == (u32)n) return b[0] ? 'C' : 'Z';
    for (i = 0; i < 256; i++) if (c[i]) {
        x = (double)c[i]; h -= x / n * log2(x / n); sq += x * x;
        if ((i < 32 && i != 9 && i != 10 && i != 12 && i != 13) || i == 127) ctrl += (int)c[i];
    }
    *ent = h;
    if (n < 128) return 'S';
    if (!ctrl) return 'T';
    chi = sq * 256.0 / n - n;                       /* 자유도 255 → 평균 255 · 표준편차 약 22.6 */
    if (n >= 256 && chi > 153 && chi < 357) return 'R';
    if (h > (n >= 2048 ? 7.4 : 7.1)) return 'H';
    return 'D';
}
/* off 부터 len 바이트를 unit 바이트 칸으로 → {"rle":"R12Z3","ent":평균 엔트로피,"units":15} */
JB_EXPORT const char *rc_scan(const char *path, double off, double len, int unit) {
    FILE *f; u8 *b; double sum = 0, e; long units = 0, run = 0; char last = 0;
    if (unit < 256 || unit > 1 << 20) return o_err("unit");
    if (!(f = fopen8(path, "rb"))) return o_err("open");
    if (!(b = malloc((size_t)unit))) { fclose(f); return o_err("memory"); }
    o_reset(); o_add("{\"rle\":\"");
    if (!seek8(f, off)) while (len > 0) {
        size_t want = len < unit ? (size_t)len : (size_t)unit, got = fread(b, 1, want, f); char k;
        if (!got) break;
        k = classify(b, (int)got, &e); sum += e; units++; len -= (double)got;
        if (k == last) run++;
        else { if (last) o_add("%c%ld", last, run); last = k; run = 1; }
        if (got < want) break;
    }
    if (last) o_add("%c%ld", last, run);
    o_add("\",\"ent\":%.4f,\"units\":%ld}", units ? sum / units : 0, units);
    free(b); fclose(f);
    return o_done();
}

/* 바이트 값마다의 개수 → {"n":읽은 바이트,"h":[256 개]} */
JB_EXPORT const char *rc_hist(const char *path, double off, double len) {
    static TLS u8 b[65536]; double c[256] = {0}, n = 0; FILE *f; int i;
    if (!(f = fopen8(path, "rb"))) return o_err("open");
    if (!seek8(f, off)) while (len > 0) {
        size_t want = len < sizeof b ? (size_t)len : sizeof b, got = fread(b, 1, want, f), k;
        for (k = 0; k < got; k++) c[b[k]]++;
        n += (double)got; len -= (double)got;
        if (got < want) break;
    }
    fclose(f);
    o_reset(); o_add("{\"n\":%.0f,\"h\":[", n);
    for (i = 0; i < 256; i++) o_add(i ? ",%.0f" : "%.0f", c[i]);
    o_add("]}");
    return o_done();
}

/* 파일을 parts 칸으로 나눈 곡선 → {"n":[읽은 바이트 …],"ent":[엔트로피 …],"chi":[카이제곱 …]} · 칸마다 앞 256 KB 까지만 읽음 */
JB_EXPORT const char *rc_curve(const char *path, double size, int parts) {
    enum { MAXP = 256, CAP = 1 << 18 };
    static TLS double pn[MAXP], pe[MAXP], pc[MAXP]; FILE *f; u8 *b; int i, k;
    if (parts < 1 || parts > MAXP) return o_err("parts");
    if (!(f = fopen8(path, "rb"))) return o_err("open");
    if (!(b = malloc(CAP))) { fclose(f); return o_err("memory"); }
    for (i = 0; i < parts; i++) {
        double a = floor(size * i / parts), z = floor(size * (i + 1) / parts), h = 0, sq = 0; u32 c[256] = {0}; size_t n, j;
        n = z - a > CAP ? CAP : (size_t)(z - a);
        n = seek8(f, a) ? 0 : fread(b, 1, n, f);
        for (j = 0; j < n; j++) c[b[j]]++;
        for (k = 0; k < 256; k++) if (c[k]) { double x = (double)c[k]; h -= x / n * log2(x / n); sq += x * x; }
        pn[i] = (double)n; pe[i] = h; pc[i] = n ? sq * 256.0 / n - n : 0;
    }
    free(b); fclose(f);
    o_reset();
    o_add("{\"n\":["); for (i = 0; i < parts; i++) o_add(i ? ",%.0f" : "%.0f", pn[i]);
    o_add("],\"ent\":["); for (i = 0; i < parts; i++) o_add(i ? ",%.4f" : "%.4f", pe[i]);
    o_add("],\"chi\":["); for (i = 0; i < parts; i++) o_add(i ? ",%.1f" : "%.1f", pc[i]);
    o_add("]}");
    return o_done();
}

/* 같은 16바이트 블록이 되풀이되는지 (ECB 의 흔적) → {"blocks":n,"dup":m} · 한 값으로만 된 블록은 빼고 셈 */
static int cmp16(const void *a, const void *b) { return memcmp(a, b, 16); }
JB_EXPORT const char *rc_dup16(const char *path, double off, double len) {
    FILE *f; u8 *b; size_t n, i, k = 0, dup = 0;
    if (len > 8 * 1024 * 1024) len = 8 * 1024 * 1024;
    if (len < 32) { o_reset(); o_add("{\"blocks\":0,\"dup\":0}"); return o_done(); }
    if (!(f = fopen8(path, "rb"))) return o_err("open");
    if (!(b = malloc((size_t)len))) { fclose(f); return o_err("memory"); }
    n = seek8(f, off) ? 0 : fread(b, 1, (size_t)len, f) / 16; fclose(f);
    for (i = 0; i < n; i++) {
        int j; for (j = 1; j < 16 && b[i * 16 + j] == b[i * 16]; j++) {}
        if (j < 16) { if (k != i) memcpy(b + k * 16, b + i * 16, 16); k++; }
    }
    qsort(b, k, 16, cmp16);
    for (i = 1; i < k; i++) if (!memcmp(b + i * 16, b + (i - 1) * 16, 16)) dup++;
    free(b); o_reset(); o_add("{\"blocks\":%lu,\"dup\":%lu}", (unsigned long)k, (unsigned long)dup);
    return o_done();
}

/* ── 2. 되풀이 XOR ──
 *   b[i] == b[i + p] 인 비율은 p 가 열쇠 길이의 배수일 때 튐 → {"rates":[p=1 …]} */
JB_EXPORT const char *rc_xor_period(const char *path, double off, double len, int maxp) {
    FILE *f; u8 *b; size_t n, i; int p;
    if (len > 65536) len = 65536;
    if (maxp < 1 || maxp > 4096) return o_err("maxp");
    if (!(f = fopen8(path, "rb"))) return o_err("open");
    if (!(b = malloc((size_t)(len > 1 ? len : 1)))) { fclose(f); return o_err("memory"); }
    n = seek8(f, off) || len < 1 ? 0 : fread(b, 1, (size_t)len, f); fclose(f);
    o_reset(); o_add("{\"n\":%lu,\"rates\":[", (unsigned long)n);
    for (p = 1; p <= maxp && (size_t)p * 4 <= n; p++) {
        u32 hit = 0; for (i = 0; i + (size_t)p < n; i++) hit += b[i] == b[i + p];
        o_add(p > 1 ? ",%.5f" : "%.5f", (double)hit / (double)(n - (size_t)p));
    }
    o_add("]}"); free(b);
    return o_done();
}
/* 열쇠 자리마다 가장 많은 바이트가 원래 plain (보통 00 이나 빈칸) 이었다고 보고 열쇠를 만듦 · 자리 = 파일 위치 % period */
JB_EXPORT const char *rc_xor_key(const char *path, double off, double len, int period, int plain) {
    FILE *f; u32 (*h)[256]; u8 b[65536]; size_t got, i; u64 pos = (u64)off; int j, k;
    if (period < 1 || period > 4096) return o_err("period");
    if (!(f = fopen8(path, "rb"))) return o_err("open");
    if (!(h = calloc((size_t)period, sizeof *h))) { fclose(f); return o_err("memory"); }
    if (!seek8(f, off)) while (len > 0 && (got = fread(b, 1, len < sizeof b ? (size_t)len : sizeof b, f)) > 0) {
        for (i = 0; i < got; i++, pos++) h[pos % (u64)period][b[i]]++;
        len -= (double)got;
    }
    fclose(f); o_reset();
    for (j = 0; j < period; j++) {
        int best = 0; for (k = 1; k < 256; k++) if (h[j][k] > h[j][best]) best = k;
        o_add("%02x", (best ^ plain) & 255);
    }
    free(h);
    return o_done();
}

/* period 바이트마다 앞 width 바이트만 같은 흐름과 XOR 된 꼴 (Black Basta 의 공개된 약점: 64 / 192)
 *   잠기지 않은 자리의 바이트 분포를 본으로, 자리마다 가장 그럴듯한 열쇠를 고름 → {"key":"…","gain":[1 등과 2 등의 차 (로그 가능도) …]} */
JB_EXPORT const char *rc_weave(const char *path, double off, double len, int width, int period) {
    FILE *f; u32 (*h)[256]; static TLS u8 b[65536]; double lp[256], pl[256] = {0}, all = 0; size_t got, i; u64 pos = 0; int j, k, v;
    if (width < 1 || width >= period || width > 256 || period > 4096) return o_err("args");
    if (!(f = fopen8(path, "rb"))) return o_err("open");
    if (!(h = calloc((size_t)width, sizeof *h))) { fclose(f); return o_err("memory"); }
    if (!seek8(f, off)) while (len > 0 && (got = fread(b, 1, len < sizeof b ? (size_t)len : sizeof b, f)) > 0) {
        for (i = 0; i < got; i++, pos++) { int q = (int)(pos % (u64)period); if (q < width) h[q][b[i]]++; else { pl[b[i]]++; all++; } }
        len -= (double)got;
    }
    fclose(f);
    for (v = 0; v < 256; v++) lp[v] = log((pl[v] + 0.5) / (all + 128));
    o_reset(); o_add("{\"key\":\"");
    {   double gain[256];
        for (j = 0; j < width; j++) {
            double a = -1e300, z = -1e300; int best = 0;
            for (k = 0; k < 256; k++) {
                double s = 0; for (v = 0; v < 256; v++) if (h[j][v]) s += h[j][v] * lp[v ^ k];
                if (s > a) { z = a; a = s; best = k; } else if (s > z) z = s;
            }
            gain[j] = a - z; o_add("%02x", best);
        }
        o_add("\",\"gain\":["); for (j = 0; j < width; j++) o_add(j ? ",%.1f" : "%.1f", gain[j]);
    }
    o_add("]}"); free(h);
    return o_done();
}

/* ── 3. 암호 (AES · ChaCha20 · Salsa20 · RC4 · XOR) ── */
static u8 SB[256], IS[256]; static u32 TE[256], TD[256]; static int g_tab;
static u8 xt(u8 a) { return (u8)(a << 1 ^ (a & 0x80 ? 0x1b : 0)); }
static u32 rol(u32 v, int n) { return v << n | v >> (32 - n); }
static u32 ror(u32 v, int n) { return v >> n | v << (32 - n); }
static u32 be32(const u8 *p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static u32 le32(const u8 *p) { return (u32)p[3] << 24 | (u32)p[2] << 16 | (u32)p[1] << 8 | p[0]; }
static void pbe32(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static void ple32(u8 *p, u32 v) { p[3] = (u8)(v >> 24); p[2] = (u8)(v >> 16); p[1] = (u8)(v >> 8); p[0] = (u8)v; }
static void aes_tables(void) {
    u8 p = 1, q = 1; int i;
    if (g_tab) return;
    do {   /* p 는 3 의 거듭제곱 · q 는 그 역원 */
        u8 x;
        p = (u8)(p ^ xt(p));
        q ^= (u8)(q << 1); q ^= (u8)(q << 2); q ^= (u8)(q << 4); if (q & 0x80) q ^= 0x09;
        x = (u8)(q ^ (u8)(q << 1 | q >> 7) ^ (u8)(q << 2 | q >> 6) ^ (u8)(q << 3 | q >> 5) ^ (u8)(q << 4 | q >> 4) ^ 0x63);
        SB[p] = x; IS[x] = p;
    } while (p != 1);
    SB[0] = 0x63; IS[0x63] = 0;
    for (i = 0; i < 256; i++) {
        u8 s = SB[i], s2 = xt(s), v = IS[i], v2 = xt(v), v4 = xt(v2), v8 = xt(v4);
        TE[i] = (u32)s2 << 24 | (u32)s << 16 | (u32)s << 8 | (u8)(s2 ^ s);
        TD[i] = (u32)(u8)(v8 ^ v4 ^ v2) << 24 | (u32)(u8)(v8 ^ v) << 16 | (u32)(u8)(v8 ^ v4 ^ v) << 8 | (u8)(v8 ^ v2 ^ v);
    }
    g_tab = 1;
}
static u32 subw(u32 w) { return (u32)SB[w >> 24] << 24 | (u32)SB[w >> 16 & 255] << 16 | (u32)SB[w >> 8 & 255] << 8 | SB[w & 255]; }
typedef struct { u32 e[60], d[60]; int r; } Aes;
static void aes_key(Aes *a, const u8 *k, int kn, int dec) {
    int nk = kn / 4, n, i; u32 rc = 1;
    aes_tables(); a->r = nk + 6; n = 4 * (a->r + 1);
    for (i = 0; i < nk; i++) a->e[i] = be32(k + 4 * i);
    for (; i < n; i++) {
        u32 t = a->e[i - 1];
        if (i % nk == 0) { t = subw(rol(t, 8)) ^ rc << 24; rc = xt((u8)rc); }
        else if (nk > 6 && i % nk == 4) t = subw(t);
        a->e[i] = a->e[i - nk] ^ t;
    }
    if (!dec) return;
    for (i = 0; i < n; i++) {   /* 거꾸로 푸는 열쇠 */
        u32 w = a->e[4 * (a->r - i / 4) + i % 4];
        if (i >= 4 && i < n - 4) w = TD[SB[w >> 24]] ^ ror(TD[SB[w >> 16 & 255]], 8) ^ ror(TD[SB[w >> 8 & 255]], 16) ^ ror(TD[SB[w & 255]], 24);
        a->d[i] = w;
    }
}
static void aes_enc(const Aes *a, const u8 *in, u8 *out) {   /* CTR · CFB · OFB 의 흐름을 만드는 데만 씀 */
    u32 s[4], t[4]; int i, r; const u32 *k = a->e;
    for (i = 0; i < 4; i++) s[i] = be32(in + 4 * i) ^ k[i];
    for (r = 1; r < a->r; r++) {
        k += 4;
        for (i = 0; i < 4; i++) t[i] = TE[s[i] >> 24] ^ ror(TE[s[(i + 1) & 3] >> 16 & 255], 8) ^ ror(TE[s[(i + 2) & 3] >> 8 & 255], 16) ^ ror(TE[s[(i + 3) & 3] & 255], 24) ^ k[i];
        memcpy(s, t, sizeof s);
    }
    k += 4;
    for (i = 0; i < 4; i++) pbe32(out + 4 * i, ((u32)SB[s[i] >> 24] << 24 | (u32)SB[s[(i + 1) & 3] >> 16 & 255] << 16 | (u32)SB[s[(i + 2) & 3] >> 8 & 255] << 8 | SB[s[(i + 3) & 3] & 255]) ^ k[i]);
}
static void aes_dec(const Aes *a, const u8 *in, u8 *out) {
    u32 s[4], t[4]; int i, r; const u32 *k = a->d;
    for (i = 0; i < 4; i++) s[i] = be32(in + 4 * i) ^ k[i];
    for (r = 1; r < a->r; r++) {
        k += 4;
        for (i = 0; i < 4; i++) t[i] = TD[s[i] >> 24] ^ ror(TD[s[(i + 3) & 3] >> 16 & 255], 8) ^ ror(TD[s[(i + 2) & 3] >> 8 & 255], 16) ^ ror(TD[s[(i + 1) & 3] & 255], 24) ^ k[i];
        memcpy(s, t, sizeof s);
    }
    k += 4;
    for (i = 0; i < 4; i++) pbe32(out + 4 * i, ((u32)IS[s[i] >> 24] << 24 | (u32)IS[s[(i + 3) & 3] >> 16 & 255] << 16 | (u32)IS[s[(i + 2) & 3] >> 8 & 255] << 8 | IS[s[(i + 1) & 3] & 255]) ^ k[i]);
}
/* ChaCha20 · Salsa20 (20 라운드) 한 블록 */
#define CQ(a, b, c, d) x[a] += x[b]; x[d] = rol(x[d] ^ x[a], 16); x[c] += x[d]; x[b] = rol(x[b] ^ x[c], 12); x[a] += x[b]; x[d] = rol(x[d] ^ x[a], 8); x[c] += x[d]; x[b] = rol(x[b] ^ x[c], 7);
#define SQ(a, b, c, d) x[b] ^= rol(x[a] + x[d], 7); x[c] ^= rol(x[b] + x[a], 9); x[d] ^= rol(x[c] + x[b], 13); x[a] ^= rol(x[d] + x[c], 18);
static void cc_block(const u32 *s, int salsa, u8 *out) {
    u32 x[16]; int i; memcpy(x, s, sizeof x);
    for (i = 0; i < 10; i++) {
        if (salsa) { SQ(0, 4, 8, 12) SQ(5, 9, 13, 1) SQ(10, 14, 2, 6) SQ(15, 3, 7, 11) SQ(0, 1, 2, 3) SQ(5, 6, 7, 4) SQ(10, 11, 8, 9) SQ(15, 12, 13, 14) }
        else { CQ(0, 4, 8, 12) CQ(1, 5, 9, 13) CQ(2, 6, 10, 14) CQ(3, 7, 11, 15) CQ(0, 5, 10, 15) CQ(1, 6, 11, 12) CQ(2, 7, 8, 13) CQ(3, 4, 9, 14) }
    }
    for (i = 0; i < 16; i++) ple32(out + 4 * i, x[i] + s[i]);
}

enum { A_ECB, A_CBC, A_CFB, A_OFB, A_CTR, A_CHACHA, A_SALSA, A_RC4, A_XOR };
typedef struct {
    int alg; Aes a; u8 iv0[16], iv[16]; u32 st[16]; int base1, le;   /* base1: ChaCha20 의 세는 수가 1 부터 · le: CTR 의 세는 수가 앞 바이트부터 (LibTomCrypt) */
    u8 key[4096]; int kn; u8 S[256]; u8 ri, rj; u64 pos; u8 ks[64]; u64 ksn;
} Ctx;
static void ctx_restart(Ctx *c) {
    int i; u8 j = 0;
    memcpy(c->iv, c->iv0, 16); c->pos = 0; c->ksn = ~(u64)0;
    if (c->alg == A_RC4) {
        for (i = 0; i < 256; i++) c->S[i] = (u8)i;
        for (i = 0; i < 256; i++) { u8 t = c->S[i]; j = (u8)(j + t + c->key[i % c->kn]); c->S[i] = c->S[j]; c->S[j] = t; }
        c->ri = c->rj = 0;
    }
}
static int ctx_init(Ctx *c, const char *alg, const u8 *key, int kn, const u8 *iv, int ivn) {
    static const char *N[] = {"aes-ecb", "aes-cbc", "aes-cfb", "aes-ofb", "aes-ctr", "chacha20", "salsa20", "rc4", "xor"};
    int i; memset(c, 0, sizeof *c); c->alg = -1;
    if (!strcmp(alg, "chacha20-1")) { alg = "chacha20"; c->base1 = 1; }
    if (!strcmp(alg, "aes-ctr-le")) { alg = "aes-ctr"; c->le = 1; }
    for (i = 0; i < 9; i++) if (!strcmp(alg, N[i])) c->alg = i;
    if (c->alg < 0 || kn < 1 || kn > (int)sizeof c->key || ivn < 0 || ivn > 16) return 0;
    memcpy(c->key, key, (size_t)kn); c->kn = kn;
    if (c->alg <= A_CTR) {
        if (kn != 16 && kn != 24 && kn != 32) return 0;
        aes_key(&c->a, key, kn, c->alg == A_ECB || c->alg == A_CBC);
        memcpy(c->iv0, iv, (size_t)ivn);
    } else if (c->alg == A_CHACHA || c->alg == A_SALSA) {
        const u8 *k2 = kn == 32 ? key + 16 : key; u8 nn[16] = {0};
        const char *s = kn == 32 ? "expand 32-byte k" : "expand 16-byte k"; const u8 *sg = (const u8 *)s;
        if (kn != 16 && kn != 32) return 0;
        memcpy(nn, iv, (size_t)ivn);
        if (c->alg == A_CHACHA) {
            for (i = 0; i < 4; i++) { c->st[i] = le32(sg + 4 * i); c->st[4 + i] = le32(key + 4 * i); c->st[8 + i] = le32(k2 + 4 * i); }
            if (ivn == 12) { c->st[13] = le32(nn); c->st[14] = le32(nn + 4); c->st[15] = le32(nn + 8); }          /* IETF */
            else if (ivn == 16) for (i = 0; i < 4; i++) c->st[12 + i] = le32(nn + 4 * i);                         /* 세는 수까지 든 16바이트 */
            else { c->st[14] = le32(nn); c->st[15] = le32(nn + 4); }                                              /* 처음 꼴 (8바이트) */
        } else {
            for (i = 0; i < 4; i++) { c->st[5 * i] = le32(sg + 4 * i); c->st[1 + i] = le32(key + 4 * i); c->st[11 + i] = le32(k2 + 4 * i); }
            c->st[6] = le32(nn); c->st[7] = le32(nn + 4);
            if (ivn == 16) { c->st[8] = le32(nn + 8); c->st[9] = le32(nn + 12); }
        }
    }
    ctx_restart(c);
    return 1;
}
/* n 바이트를 제자리에서 풂 · 블록 암호는 16 의 배수가 아닌 끝 조각을 그대로 둠 */
static void ctx_run(Ctx *c, u8 *b, size_t n) {
    size_t i; int j; u8 t[16], p[16];
    if (c->alg == A_ECB || c->alg == A_CBC) {
        for (i = 0; i + 16 <= n; i += 16) {
            memcpy(t, b + i, 16); aes_dec(&c->a, t, p);
            if (c->alg == A_CBC) { for (j = 0; j < 16; j++) p[j] ^= c->iv[j]; memcpy(c->iv, t, 16); }
            memcpy(b + i, p, 16);
        }
    } else if (c->alg == A_CFB || c->alg == A_OFB) {
        for (i = 0; i < n; i++, c->pos++) {
            int k = (int)(c->pos & 15); u8 in = b[i];
            if (!k) { aes_enc(&c->a, c->iv, c->ks); if (c->alg == A_OFB) memcpy(c->iv, c->ks, 16); }
            b[i] = in ^ c->ks[k]; if (c->alg == A_CFB) c->iv[k] = in;
        }
    } else if (c->alg == A_RC4) {
        for (i = 0; i < n; i++) { u8 a, d; a = c->S[++c->ri]; c->rj = (u8)(c->rj + a); d = c->S[c->rj]; c->S[c->ri] = d; c->S[c->rj] = a; b[i] ^= c->S[(u8)(a + d)]; }
    } else if (c->alg == A_XOR) {
        for (i = 0; i < n; i++, c->pos++) b[i] ^= c->key[c->pos % (u64)c->kn];
    } else {
        u64 bs = c->alg == A_CTR ? 16 : 64;
        for (i = 0; i < n; i++, c->pos++) {
            u64 q = c->pos / bs;
            if (q != c->ksn) {
                if (c->alg == A_CTR) {
                    u64 add = q; memcpy(t, c->iv0, 16);
                    for (j = 0; j < 16 && add; j++) { u8 *z = t + (c->le ? j : 15 - j); add += *z; *z = (u8)add; add >>= 8; }
                    aes_enc(&c->a, t, c->ks);
                } else {
                    u32 s[16]; int lo = c->alg == A_CHACHA ? 12 : 8; u64 v; memcpy(s, c->st, sizeof s);
                    v = (u64)s[lo] + q + (u64)c->base1; s[lo] = (u32)v;
                    if (s[lo + 1] == 0 || c->alg == A_SALSA) s[lo + 1] += (u32)(v >> 32);
                    cc_block(s, c->alg == A_SALSA, c->ks);
                }
                c->ksn = q;
            }
            b[i] ^= c->ks[c->pos % bs];
        }
    }
}
/* 짧은 조각 (16진수) 을 풀어 봄 — 열쇠가 맞는지 머리글로 확인할 때 */
JB_EXPORT const char *rc_try(const char *alg, const char *key, const char *iv, const char *data) {
    static TLS Ctx c; u8 k[4096], v[16], d[4096]; int kn = unhex(key, k, sizeof k), vn = unhex(iv, v, 16), n = unhex(data, d, sizeof d);
    if (kn < 1 || vn < 0 || n < 0 || !ctx_init(&c, alg, k, kn, v, vn)) return "";
    ctx_run(&c, d, (size_t)n); o_reset(); o_hex(d, n);
    return o_done();
}
/* pool 의 자리마다 ivn 바이트를 IV 로 넣어 보고 머리글이 맞는 자리들 → [자리, …] (꼬리에 숨은 IV 찾기) */
JB_EXPORT const char *rc_ivscan(const char *alg, const char *key, const char *pool, int ivn, const char *data, const char *mask, const char *val) {
    static TLS Ctx c; u8 k[4096], p[4096], d0[64], d[64], m[64], w[64]; int i, j, hits = 0;
    int kn = unhex(key, k, sizeof k), pn = unhex(pool, p, sizeof p), n = unhex(data, d0, 64), mn = unhex(mask, m, 64), wn = unhex(val, w, 64);
    o_reset(); o_add("[");
    if (kn > 0 && ivn >= 0 && ivn <= 16 && n >= mn && mn == wn && mn > 0) for (i = 0; i + ivn <= pn && hits < 16; i++) {
        if (!ctx_init(&c, alg, k, kn, p + i, ivn)) break;
        memcpy(d, d0, sizeof d); ctx_run(&c, d, (size_t)n);
        for (j = 0; j < mn && !((d[j] ^ w[j]) & m[j]); j++) {}
        if (j == mn) o_add(hits++ ? ",%d" : "%d", i);
    }
    o_add("]");
    return o_done();
}
/* "가:나:다" → 가 · 나 를 옮기고 다 를 돌려줌 (JAW 가 부르는 C 함수는 인자 8 개까지라 묶어서 받음) · 틀리면 NULL */
static const char *cut3(const char *s, char *a, size_t an, char *b, size_t bn) {
    const char *p = strchr(s, ':'), *q = p ? strchr(p + 1, ':') : NULL;
    if (!q || (size_t)(p - s) >= an || (size_t)(q - p - 1) >= bn) return NULL;
    memcpy(a, s, (size_t)(p - s)); a[p - s] = 0;
    memcpy(b, p + 1, (size_t)(q - p - 1)); b[q - p - 1] = 0;
    return q + 1;
}
/* cipher = "알고리즘:키:IV" · in 의 [start, start + size) 를 out 으로 옮기며 ranges ("시작:길이,…" · in 기준 · 오름차순) 만 풂
 *   cont = 1: 흐름이 구간 사이에 이어짐 · 0: 구간마다 처음부터 · 돌려주는 값 "" = 됨 · 아니면 이유 */
JB_EXPORT const char *rc_decrypt(const char *in, const char *out, const char *cipher, const char *ranges, double start, double size, int cont) {
    static TLS Ctx c; static TLS u8 b[1 << 20]; static TLS char key[8200]; char alg[16]; u8 k[4096], v[16]; FILE *f, *g; double pos = start, end = start + size;
    const char *iv = cut3(cipher, alg, sizeof alg, key, sizeof key), *r = ranges, *err = "";
    int kn = iv ? unhex(key, k, sizeof k) : -1, vn = iv ? unhex(iv, v, 16) : -1;
    if (kn < 1 || vn < 0 || !ctx_init(&c, alg, k, kn, v, vn)) return "key";
    if (!(f = fopen8(in, "rb"))) return "open";
    if (!(g = fopen8(out, "wbx"))) { fclose(f); return "exists"; }
    if (seek8(f, start)) err = "seek";
    while (!*err && pos < end) {
        double rs = end, re = end; int inr; char *q;
        if (*r) { rs = strtod(r, &q); re = *q == ':' ? rs + strtod(q + 1, &q) : rs; if (re > end) re = end; if (rs > end) rs = end; }
        if (*r && pos >= re) { r = strchr(r, ','); r = r ? r + 1 : ""; if (!cont) ctx_restart(&c); continue; }
        inr = pos >= rs;
        {
            double left = (inr ? re : rs) - pos; size_t want = left < sizeof b ? (size_t)left : sizeof b, got = fread(b, 1, want, f);
            if (got != want) { err = "read"; break; }
            if (inr) ctx_run(&c, b, got);
            if (fwrite(b, 1, got, g) != got) { err = "write"; break; }
            pos += (double)got;
        }
    }
    fclose(f); if (fclose(g) && !*err) err = "write";
    if (*err) remove8(out);   /* 방금 우리가 만든 파일만 */
    return err;
}

/* ── 4. 시각으로 만든 약한 키 ──
 *   srand(time) 뒤 rand() 로 키를 만든 경우 시각 범위를 모두 해 봄 (Linux.Encoder.1 이 이 꼴)
 *   gen: "glibc" · "msvc"   how: "byte" (rand() & 255) · "word" (rand() 4바이트 그대로) · 그 밖 = 글자표 (표[rand() % 길이])
 *   rng = "gen:ivmode:how" · cipher = "알고리즘:키 길이:IV 길이"
 *   ivmode: "after" 키 다음에 만듦 · "before" 키보다 먼저 · "given" = iv 그대로 */
typedef struct { int ms; u32 x; u32 r[31]; int f, b; } Rng;
static void rng_seed(Rng *g, u32 seed, int ms) {
    int i; int64_t w;
    g->ms = ms; g->x = seed;
    if (ms) return;
    w = (int32_t)(seed ? seed : 1); g->r[0] = (u32)w;
    for (i = 1; i < 31; i++) { w = 16807 * w % 2147483647; if (w < 0) w += 2147483647; g->r[i] = (u32)w; }
    g->f = 3; g->b = 0;
    for (i = 0; i < 310; i++) { g->r[g->f] += g->r[g->b]; if (++g->f == 31) g->f = 0; if (++g->b == 31) g->b = 0; }
}
static u32 rng_next(Rng *g) {
    u32 v;
    if (g->ms) { g->x = g->x * 214013u + 2531011u; return g->x >> 16 & 0x7fff; }
    v = g->r[g->f] += g->r[g->b]; if (++g->f == 31) g->f = 0; if (++g->b == 31) g->b = 0;
    return v >> 1;
}
static void rng_fill(Rng *g, u8 *o, int n, const char *how, int hn) {
    int i;
    if (hn == -1) for (i = 0; i < n; i++) o[i] = (u8)rng_next(g);
    else if (hn == -2) for (i = 0; i < n; i += 4) { u8 t[4]; ple32(t, rng_next(g)); memcpy(o + i, t, (size_t)(n - i < 4 ? n - i : 4)); }
    else for (i = 0; i < n; i++) o[i] = (u8)how[rng_next(g) % (u32)hn];
}
JB_EXPORT const char *rc_seed(const char *rng, const char *cipher, const char *iv, const char *data, const char *mask, const char *val, double t0, double t1) {
    static TLS Ctx c; u8 v[16] = {0}, k[32], d0[64], d[64], m[64], w[64]; char gen[8], ivmode[8], alg[16], kl[8]; Rng g; int j, hits = 0;
    const char *how = cut3(rng, gen, sizeof gen, ivmode, sizeof ivmode), *vl = cut3(cipher, alg, sizeof alg, kl, sizeof kl);
    int ms = how && !strcmp(gen, "msvc"), after = how && !strcmp(ivmode, "after"), before = how && !strcmp(ivmode, "before");
    int kn = vl ? atoi(kl) : 0, ivn = vl ? atoi(vl) : -1, hn = !how ? 0 : !strcmp(how, "byte") ? -1 : !strcmp(how, "word") ? -2 : (int)strlen(how);
    int n = unhex(data, d0, 64), mn = unhex(mask, m, 64), wn = unhex(val, w, 64); double t;
    if (!hn || kn > 32 || kn < 1 || ivn < 0 || ivn > 16 || n < mn || mn != wn || mn < 1 || t0 < 0 || t1 > 4294967295.0) return o_err("args");
    if (!after && !before && unhex(iv, v, 16) != ivn) return o_err("iv");
    o_reset(); o_add("{\"hits\":[");
    for (t = t0; t <= t1 && hits < 16; t += 1) {
        rng_seed(&g, (u32)t, ms);
        if (before) rng_fill(&g, v, ivn, how, hn);
        rng_fill(&g, k, kn, how, hn);
        if (after) rng_fill(&g, v, ivn, how, hn);
        if (!ctx_init(&c, alg, k, kn, v, ivn)) break;
        memcpy(d, d0, sizeof d); ctx_run(&c, d, (size_t)n);
        for (j = 0; j < mn && !((d[j] ^ w[j]) & m[j]); j++) {}
        if (j < mn) continue;
        o_add("%s[%.0f,\"", hits++ ? "," : "", t); o_hex(k, kn); o_add("\",\""); o_hex(v, ivn); o_add("\"]");
    }
    o_add("]}");
    return o_done();
}

/* 시각마다 만들어질 IV 가 헤더 · 꼬리 (pool) 어딘가에 그대로 적혀 있는지 → {"hits":[[시각, IV 가 난수열의 몇째 바이트, pool 의 몇째 바이트, "난수열 64 바이트"] …]}
 *   16 바이트가 통째로 같으면 우연일 수 없음 → 원래 형식을 몰라도 됨 (Linux.Encoder 처럼 IV 를 파일에 적어 두는 것) */
JB_EXPORT const char *rc_ivhunt(const char *rng, const char *pool, double t0, double t1) {
    static TLS u8 p[8192], seen[8192]; u8 r[64]; Rng g; int n = unhex(pool, p, sizeof p), i, o, hits = 0, ms = !strncmp(rng, "msvc", 4), how = strstr(rng, "word") ? -2 : -1; double t;
    if (n < 16 || t0 < 0 || t1 > 4294967295.0) return o_err("args");
    memset(seen, 0, sizeof seen);
    for (i = 0; i + 16 <= n; i++) { u32 k = (u32)p[i] << 8 | p[i + 1]; seen[k >> 3] |= (u8)(1 << (k & 7)); }
    o_reset(); o_add("{\"hits\":[");
    for (t = t0; t <= t1 && hits < 16; t += 1) {
        rng_seed(&g, (u32)t, ms); rng_fill(&g, r, 64, "", how);
        for (o = 0; o <= 48; o += 16) {
            u32 k = (u32)r[o] << 8 | r[o + 1];
            if (!(seen[k >> 3] >> (k & 7) & 1)) continue;
            for (i = 0; i + 16 <= n; i++) if (!memcmp(p + i, r + o, 16)) {
                o_add("%s[%.0f,%d,%d,\"", hits++ ? "," : "", t, o, i); o_hex(r, 64); o_add("\"]"); break;
            }
        }
    }
    o_add("]}");
    return o_done();
}

/* 시각 씨앗 rand() 40 바이트 → LibTomCrypt 의 ChaCha20 난수기 (스레드마다 하나) → 파일마다 80 바이트 중 앞 48 = AES-256 키 + IV (Rhysida 의 공개된 약점)
 *   data = 암호문 앞 64 바이트 · mask 가 비면 글인지로 가림 → {"hits":[[시각, 스레드, 몇째 파일, 세는 수 0 큰 끝 · 1 작은 끝 · -1 모름, "키", "IV"] …]} */
static int texty(const Ctx *c0, const u8 *d0, int n) {
    static TLS Ctx c; u8 d[64]; int i;
    c = *c0; memcpy(d, d0, (size_t)n); ctx_run(&c, d, (size_t)n);
    for (i = 0; i < n; i++) if ((d[i] < 32 && d[i] != 9 && d[i] != 10 && d[i] != 13) || d[i] == 127) return 0;
    for (i = 0; i < n;) {                                            /* UTF-8 로 읽히는지 (끝에서 잘린 글자는 봐줌) */
        int k = d[i] < 0x80 ? 0 : d[i] >= 0xc2 && d[i] < 0xe0 ? 1 : (d[i] & 0xf0) == 0xe0 ? 2 : d[i] >= 0xf0 && d[i] < 0xf5 ? 3 : -1;
        if (k < 0) break;
        for (i++; k > 0 && i < n && (d[i] & 0xc0) == 0x80; k--) i++;
        if (k && i < n) { k = -1; }
        if (k < 0) { i = -1; break; }
    }
    if (i >= n) return 1;
    for (i = 0; i < n; i++) if (d[i] >= 128) { if (d[i] == 128 || d[i] == 255 || (i + 1 < n && d[i + 1] < 0x41)) return 0; i++; }      /* CP949: 두 바이트씩 */
    return 1;
}
JB_EXPORT const char *rc_ltc(const char *rng, const char *data, const char *mask, const char *val, double t0, double t1, int threads, int files) {
    static TLS Ctx c; static TLS u8 sd[40 * 256]; u8 d[64], m[64], w[64], ks[64 * 3], e[16]; Rng g; int hits = 0, th, k, j, le, ms = !strcmp(rng, "msvc");
    int n = unhex(data, d, 64), mn = unhex(mask, m, 64), wn = unhex(val, w, 64); double t;
    if (n < 16 || mn != wn || mn < 0 || threads < 1 || threads > 256 || files < 1 || files > 1 << 20 || t0 < 0 || t1 > 4294967295.0 || (!mn && n < 48)) return o_err("args");
    if (mn > 16) mn = 16;
    o_reset(); o_add("{\"hits\":[");
    for (t = t1; t >= t0 && hits < 16; t -= 1) {                       /* 파일 시각에서 거꾸로 */
        rng_seed(&g, (u32)t, ms); rng_fill(&g, sd, 40 * threads, "", -1);
        for (th = 0; th < threads && hits < 16; th++) {
            u32 st[16]; static const char sg[] = "expand 32-byte k"; u64 have = ~(u64)0; const u8 *s = sd + 40 * th;
            for (j = 0; j < 4; j++) st[j] = le32((const u8 *)sg + 4 * j);
            for (j = 0; j < 8; j++) st[4 + j] = le32(s + 4 * j);
            st[13] = 0; st[14] = le32(s + 32); st[15] = le32(s + 36);
            for (k = 0; k < files; k++) {
                u64 at = (u64)80 * (u64)k, b = at / 64; const u8 *key; int o = (int)(at % 64), ok;
                if (b != have) for (j = 0; j < 2; j++) { st[12] = (u32)(b + (u64)j); cc_block(st, 0, ks + 64 * j); }
                have = b; key = ks + o;                                  /* o 는 16 의 배수 · 48 바이트가 두 블록 안에 듦 */
                aes_key(&c.a, key, 32, 0); aes_enc(&c.a, key + 32, e);
                if (mn) {
                    for (j = 0; j < mn && !((d[j] ^ e[j] ^ w[j]) & m[j]); j++) {}
                    if (j < mn) continue;
                    o_add("%s[%.0f,%d,%d,-1,\"", hits++ ? "," : "", t, th, k); o_hex(key, 32); o_add("\",\""); o_hex(key + 32, 16); o_add("\"]");
                } else {
                    for (j = 0; j < 16; j++) { u8 x = d[j] ^ e[j]; if ((x < 32 && x != 9 && x != 10 && x != 13) || x == 127) break; }
                    if (j < 16) continue;
                    for (le = 0; le < 2; le++) {
                        ctx_init(&c, le ? "aes-ctr-le" : "aes-ctr", key, 32, key + 32, 16); ok = texty(&c, d, n);
                        if (!ok || hits >= 16) continue;
                        o_add("%s[%.0f,%d,%d,%d,\"", hits++ ? "," : "", t, th, k, le); o_hex(key, 32); o_add("\",\""); o_hex(key + 32, 16); o_add("\"]");
                    }
                }
            }
        }
    }
    o_add("]}");
    return o_done();
}

/* ── 5. 메모리 덤프에서 AES 키 찾기 ── 키를 펼친 표 (176 · 240 바이트) 는 규칙이 있어 난수와 구별됨 */
static int sched_ok(const u8 *p, int kn, int bo) {   /* bo = 1: 워드가 리틀 엔디언으로 놓인 표 */
    int nk = kn / 4, n = 4 * (nk + 7), i; u32 w[60], rc = 1;
    for (i = 0; i < n; i++) {
        u32 t;
        w[i] = bo ? le32(p + 4 * i) : be32(p + 4 * i);
        if (i < nk) continue;
        t = w[i - 1];
        if (i % nk == 0) { t = subw(rol(t, 8)) ^ rc << 24; rc = xt((u8)rc); } else if (nk > 6 && i % nk == 4) t = subw(t);
        if (w[i] != (w[i - nk] ^ t)) return 0;
    }
    return 1;
}
JB_EXPORT const char *rc_keyfind(const char *path, double off, double len) {   /* len 은 64 MB 까지 · 구간이 240 바이트 겹치게 부를 것 */
    FILE *f; u8 *b; size_t n, i; int hits = 0, bo, z, kn;
    if (len > 67108864.0) len = 67108864.0;
    if (len < 176) return "[]";
    aes_tables();
    if (!(f = fopen8(path, "rb"))) return "[]";
    if (!(b = malloc((size_t)len))) { fclose(f); return "[]"; }
    n = seek8(f, off) ? 0 : fread(b, 1, (size_t)len, f); fclose(f);
    o_reset(); o_add("[");
    for (i = 0; i + 176 <= n && hits < 64; i += 4) for (kn = 16; kn <= 32; kn += 16) {
        if (i + (size_t)(kn == 16 ? 176 : 240) > n) continue;
        for (bo = 0; bo < 2; bo++) {
            if (!sched_ok(b + i, kn, bo)) continue;
            o_add(hits++ ? ",\"" : "\"");
            for (z = 0; z < kn; z++) o_add("%02x", b[i + (size_t)(bo ? (z & ~3) + 3 - (z & 3) : z)]);
            o_add("\""); break;
        }
    }
    o_add("]"); free(b);
    return o_done();
}

/* ── 6. 메모리 덤프에서 RSA 소수 찾기 ── 재부팅 전 메모리에 남은 개인키의 소수 p (n 의 절반 길이) 를 n 으로 나눠 봄
 *   WannaCry 에 쓰인 Windows CryptoAPI 는 개인키를 만든 뒤 소수를 지우지 않음 (wanakiwi 가 쓴 약점) */
static int divides(const u32 *u, int m, const u32 *v, int n) {   /* u (m 자리) 가 v (n 자리 · 맨 위 비트 1) 로 나누어떨어지는지 — Knuth 알고리즘 D */
    u32 un[132]; int i, j;
    memcpy(un, u, 4 * (size_t)m); un[m] = 0;
    for (j = m - n; j >= 0; j--) {
        u64 num = (u64)un[j + n] << 32 | un[j + n - 1], qh = num / v[n - 1], rh = num - qh * v[n - 1];
        long long t, k = 0;
        while (qh >> 32 || qh * v[n - 2] > (rh << 32 | un[j + n - 2])) { qh--; rh += v[n - 1]; if (rh >> 32) break; }
        for (i = 0; i < n; i++) {
            u64 p = qh * v[i];
            t = (long long)un[i + j] - k - (long long)(p & 0xffffffffu); un[i + j] = (u32)t;
            k = (long long)(p >> 32) - (t >> 32);
        }
        t = (long long)un[j + n] - k; un[j + n] = (u32)t;
        if (t < 0) {        /* 한 번 더 뺀 것 → 되돌림 */
            u64 c = 0;
            for (i = 0; i < n; i++) { u64 s = (u64)un[i + j] + v[i] + c; un[i + j] = (u32)s; c = s >> 32; }
            un[j + n] += (u32)c;
        }
    }
    for (i = 0; i < n; i++) if (un[i]) return 0;
    return 1;
}
/* n = 16 진수 (큰 자리 먼저) · 4 바이트마다 놓인 자리에서 리틀 · 빅 엔디언 둘 다 → [{"at":자리,"be":0|1,"p":"16 진수"}…] */
JB_EXPORT const char *rc_primefind(const char *path, double off, double len, const char *nhex) {
    static const u32 SMALL[4][10] = {{111546435u, 3, 5, 7, 11, 13, 17, 19, 23}, {58642669u, 29, 31, 37, 41, 43}, {600662303u, 47, 53, 59, 61, 67}, {33984931u, 71, 73, 79, 83}};      /* [묶음 곱, 소수…] */
    u8 nb[512], *b; u32 nu[128], v[64]; FILE *f; size_t got, i; int nn, k, m, nl, z, be, hits = 0, s;
    if ((nn = unhex(nhex, nb, sizeof nb)) < 64 || nn % 8) return o_err("modulus");
    k = nn / 2; m = nn / 4; nl = k / 4;
    for (z = 0; z < m; z++) nu[z] = be32(nb + nn - 4 - 4 * z);
    if (len > 67108864.0) len = 67108864.0;
    if (len < k) return "[]";
    if (!(f = fopen8(path, "rb"))) return o_err("open");
    if (!(b = malloc((size_t)len))) { fclose(f); return o_err("memory"); }
    got = seek8(f, off) ? 0 : fread(b, 1, (size_t)len, f); fclose(f);
    o_reset(); o_add("[");
    for (i = 0; i + (size_t)k <= got && hits < 16; i += 4) for (be = 0; be < 2; be++) {
        const u8 *p = b + i;
        if (!((be ? p[0] : p[k - 1]) & 0x80) || !((be ? p[k - 1] : p[0]) & 1)) continue;      /* 소수는 홀수 · 절반 길이를 꽉 채움 */
        for (z = nl - 1; z >= 0; z--) {          /* 짝 q 도 절반 길이이므로 p > n / 2^(8k) — n 의 위 절반보다 커야 함 (대개 맨 위 자리에서 갈림) */
            v[z] = be ? be32(p + k - 4 - 4 * z) : le32(p + 4 * z);
            if (v[z] != nu[nl + z]) break;
        }
        if (z >= 0 && v[z] < nu[nl + z]) continue;
        for (z--; z >= 0; z--) v[z] = be ? be32(p + k - 4 - 4 * z) : le32(p + 4 * z);
        for (s = 0; s < 4; s++) {               /* 작은 소수로 나누어떨어지면 소수가 아님 — 몇 개씩 묶어 한 번에 나머지를 구함 */
            u64 r = 0; const u32 *q = SMALL[s];
            for (z = nl - 1; z >= 0; z--) r = (r << 32 | v[z]) % q[0];
            for (z = 1; q[z] && r % q[z]; z++) ;
            if (q[z]) break;
        }
        if (s < 4 || !divides(nu, m, v, nl)) continue;
        o_add("%s{\"at\":%.0f,\"be\":%d,\"p\":\"", hits++ ? "," : "", off + (double)i, be);
        for (z = 0; z < k; z++) o_add("%02x", p[be ? z : k - 1 - z]);
        o_add("\"}");
    }
    o_add("]"); free(b);
    return o_done();
}

/* ── 7. 절전 파일 (hiberfil.sys) 풀기 ── 키 찾기용: 풀린 페이지를 나온 차례로 이어 붙임 (원래 물리 주소 차례가 아님)
 *   XP ~ 7: "\x81\x81xpress" 블록 (머리 0x20 · 압축 크기 = (9 ~ 11 째 24 비트 >> 2) + 1 · 8 바이트 맞춤 · LZ77)
 *   8 ~ 11: 압축 묶음 (머리 4 바이트 + 페이지 표 + 자료 · LZ77 / LZ77+Huffman) — 머리 꼴은 공개 분석 기억에 따름 (확인 못 함)
 *           그래서 머리를 몰라도 되게: Huffman 묶음 앞의 256 바이트 부호 길이 표는 꽉 찬 부호 (크래프트 합 1) → 밀며 찾아 풂 */
static long xp_lz77(const u8 *in, long n, u8 *out, long cap, long *used) {     /* MS-XCA 평범한 LZ77 → 풀린 길이 · 틀리면 -1 */
    long ip = 0, op = 0, half = 0; u32 flags = 0; int fc = 0;
    for (;;) {
        if (!fc) { if (ip + 4 > n) break; flags = le32(in + ip); ip += 4; fc = 32; }
        fc--;
        if (!(flags >> fc & 1)) {
            if (ip >= n || op >= cap) break;
            out[op++] = in[ip++];
        } else {
            u32 m, len, off;
            if (ip >= n) break;
            if (ip + 2 > n) return -1;
            m = (u32)in[ip] | (u32)in[ip + 1] << 8; ip += 2;
            len = m & 7; off = (m >> 3) + 1;
            if (len == 7) {
                if (!half) { if (ip >= n) return -1; half = ip; len = in[ip++] & 15; }
                else { len = in[half] >> 4; half = 0; }
                if (len == 15) {
                    if (ip >= n) return -1;
                    len = in[ip++];
                    if (len == 255) {
                        if (ip + 2 > n) return -1;
                        len = (u32)in[ip] | (u32)in[ip + 1] << 8; ip += 2;
                        if (!len) { if (ip + 4 > n) return -1; len = le32(in + ip); ip += 4; }
                        if (len < 22) return -1;
                        len -= 22;
                    }
                    len += 15;
                }
                len += 7;
            }
            len += 3;
            if ((long)off > op || op + (long)len > cap) return -1;
            while (len--) { out[op] = out[op - off]; op++; }
        }
    }
    if (used) *used = ip;
    return op;
}
static int HW[256];                     /* 바이트 하나 (부호 길이 둘) 의 크래프트 몫 · 2^-15 단위 */
static void hw_init(void) { int b; if (HW[0x11]) return; for (b = 0; b < 256; b++) HW[b] = ((b & 15) ? 1 << (15 - (b & 15)) : 0) + ((b >> 4) ? 1 << (15 - (b >> 4)) : 0); }
typedef struct { unsigned short dec[32768]; u8 len[512]; } Huff;
static int huff_build(Huff *h, const u8 *t) {           /* 256 바이트 표 → 꽉 찬 부호면 1 */
    int i, l, k = 0, sum = 0; u32 code = 0;
    for (i = 0; i < 256; i++) { h->len[2 * i] = t[i] & 15; h->len[2 * i + 1] = t[i] >> 4; sum += HW[t[i]]; }
    if (sum != 32768) return 0;
    for (l = 1; l <= 15; l++) {                         /* 정준 부호: 길이 · 기호 차례로 번호를 매기고 길이가 늘 때마다 한 칸 밂 */
        for (i = 0; i < 512; i++) if (h->len[i] == l) {
            u32 a = code << (15 - l), z = a + (1u << (15 - l));
            if (z > 32768) return 0;
            for (; a < z; a++) h->dec[a] = (unsigned short)i;
            code++; k++;
        }
        code <<= 1;
    }
    return k >= 2;
}
/* LZ77+Huffman 한 덩이 (표 + 비트) → 풀린 길이 (out[op0..]) · 틀리면 -1 (그때까지 푼 길이는 *good)
 *   carve = 1: 머리를 몰라 끝을 모를 때 — 페이지 경계에서 끝 표시 (기호 256) 가 나오면 멈춤 */
static long xp_huff(Huff *h, const u8 *in, long n, u8 *out, long op0, long cap, long *used, long *good, int carve) {
    long ip = 260, op = op0; u32 nb; int bits = 32;
    if (good) *good = 0;
    if (n < 260 || !huff_build(h, in)) return -1;
    nb = (u32)(in[256] | in[257] << 8) << 16 | (u32)(in[258] | in[259] << 8);
#define SKIP(k) do { nb <<= (k); bits -= (k); if (bits < 16) { u32 w = ip + 1 < n ? (u32)(in[ip] | in[ip + 1] << 8) : 0; ip += 2; nb |= w << (16 - bits); bits += 16; } } while (0)
    while (op < cap) {
        int s = h->dec[nb >> 17], l = h->len[s];
        if (good) *good = op - op0;
        if (carve && s == 256 && op > op0 && (op - op0) % 4096 == 0) break;
        SKIP(l);
        if (ip > n + 4) return -1;
        if (s < 256) { out[op++] = (u8)s; continue; }
        {
            int ob = (s - 256) >> 4; long len = (s - 256) & 15, off = (1L << ob) + (ob ? (long)(nb >> (32 - ob)) : 0);
            if (len == 15) {
                if (ip >= n) return -1;
                len = in[ip++] + 15;
                if (len == 270) { if (ip + 2 > n) return -1; len = in[ip] | in[ip + 1] << 8; ip += 2; }
            }
            if (ob) SKIP(ob);
            len += 3;
            if (off > op - op0 || op + len > cap + 65536) return -1;
            if (op + len > cap) len = cap - op;
            while (len--) { out[op] = out[op - off]; op++; }
        }
    }
#undef SKIP
    if (used) *used = ip;
    return op - op0;
}
/* 덤프 [off, off + len) 에서 시작하는 블록 · 묶음을 풀어 out 에 덧붙임 → {"next":다음 자리,"xp":n,"sets":n,"huff":n,"raw":n,"bytes":n} */
JB_EXPORT const char *rc_hib_unpack(const char *path, const char *outp, double off, double len) {
    static TLS Huff h; static TLS u8 pg[65536 + 4096];
    const long MARGIN = 4 + 16 * 8 + 65536 + 64;
    FILE *f, *g; u8 *b; long n, got, pos, end, ks = 0, xp = 0, sets = 0, hu = 0, raw = 0; double bytes = 0;
    hw_init();
    if (len > 67108864.0) len = 67108864.0;
    n = (long)len + MARGIN;
    if (!(f = fopen8(path, "rb"))) return o_err("open");
    if (!(b = calloc((size_t)n, 1))) { fclose(f); return o_err("memory"); }
    got = seek8(f, off) ? 0 : (long)fread(b, 1, (size_t)n, f); fclose(f);
    if (!(g = fopen8(outp, "ab"))) { free(b); return o_err("out"); }
    end = got < (long)len ? got : (long)len;
    for (pos = 0; pos < end;) {
        int done = 0;
        if (pos + 32 <= got && b[pos] == 0x81 && !memcmp(b + pos, "\x81\x81xpress", 8)) {         /* XP ~ 7 */
            long cs = (long)((b[pos + 9] | b[pos + 10] << 8 | (u32)b[pos + 11] << 16) >> 2) + 1, r;
            if (pos + 32 + cs <= got) {
                if (cs == 65536) { memcpy(pg, b + pos + 32, 65536); r = 65536; raw++; } else r = xp_lz77(b + pos + 32, cs, pg, 65536, NULL);
                if (r >= 4096) { fwrite(pg, 1, (size_t)(r / 4096 * 4096), g); bytes += r / 4096 * 4096; xp++; pos += 32 + ((cs + 7) & ~7L); done = 1; }
            }
        }
        if (!done && pos + 4 <= got) {                                                      /* 8 ~ 11 압축 묶음 */
            u32 hd = le32(b + pos); int nd = (int)(hd & 0xff), ds; long cs = (long)(hd >> 8 & 0x3fffff);
            if (nd >= 1 && nd <= 16 && cs >= 16 && cs <= 65536) for (ds = 8; ds >= 4 && !done; ds -= 4) {
                long pages = 0, d0 = pos + 4 + (long)nd * ds, want, r = -1, u = 0; int i;
                for (i = 0; i < nd; i++) pages += (long)(b[pos + 4 + i * ds] & 15) + 1;
                want = pages * 4096;
                if (pages > 16 || d0 + cs > got) continue;
                if (cs == want) { memcpy(pg, b + d0, (size_t)want); r = want; u = cs; }
                if (r != want) { r = xp_huff(&h, b + d0, cs, pg, 0, want, &u, NULL, 0); if (r != want || u > cs + 4 || u < cs - 8) r = -1; }
                if (r != want) { r = xp_lz77(b + d0, cs, pg, want, &u); if (r != want || u < cs - 8) r = -1; }
                if (r == want) {
                    fwrite(pg, 1, (size_t)want, g); bytes += want; sets++; raw += cs == want;
                    pos = d0 + cs; done = 1;
                }
            }
        }
        if (!done && pos + 260 <= got) {                                                    /* 머리를 몰라도: 꽉 찬 Huffman 표 */
            if (pos == 0 || ks < 0) { int i; ks = 0; for (i = 0; i < 256; i++) ks += HW[b[pos + i]]; }
            if (ks == 32768) {
                long u = 0, ok = 0, r = xp_huff(&h, b + pos, got - pos < 65536 + 4096 ? got - pos : 65536 + 4096, pg, 0, 65536, &u, &ok, 1);
                if (r < 0) { r = ok; u = 260 + r / 8; }          /* 뒤가 깨졌으면 그 앞까지 (자리는 넉넉히 덜 건너뜀) */
                if (r >= 4096) { fwrite(pg, 1, (size_t)(r / 4096 * 4096), g); bytes += r / 4096 * 4096; hu++; pos += u; done = 1; }
            }
        }
        if (done) { ks = -1; continue; }
        if (pos + 256 < got && ks >= 0) ks += HW[b[pos + 256]] - HW[b[pos]];
        pos++;
    }
    fclose(g); free(b);
    o_reset(); o_add("{\"next\":%.0f,\"xp\":%ld,\"sets\":%ld,\"huff\":%ld,\"raw\":%ld,\"bytes\":%.0f}", off + (double)pos, xp, sets, hu, raw, bytes);
    return o_done();
}

/* ── 8. 타원 곡선 키 쌍 찾기 (X25519) ── 개인키는 32 바이트 난수라 생김새로는 모름 → 후보마다 공개키 (k · 9) 를 계산해
 *   그 공개키가 같은 메모리에 있으면 '방금 만든 키 쌍' (RSA 의 p × q = n 대조와 같은 생각)
 *   후보 (앞이나 뒤 16 바이트가 난수가 아닌 곳에 홀로 놓인 32 바이트만): ① 다듬어진 꼴 (첫 바이트 & 7 = 0 · 끝 바이트 = 01xxxxxx — OpenSSL · Babuk 처럼 저장 전에 다듬음) 4 바이트마다
 *         ② 다듬지 않은 난수 (libsodium 처럼) 16 바이트 맞춤 자리마다 — 둘 다 바이트가 고르게 퍼진 것만
 *   체 (field) 는 2^255 - 19 · 51 비트 다섯 자리 (unsigned __int128) — RFC 7748 몽고메리 사다리 */
#if defined(__SIZEOF_INT128__)
typedef unsigned __int128 u128;
#define M51 ((u64)0x7ffffffffffffULL)
static u64 ld64(const u8 *p) { u64 v = 0; int i; for (i = 7; i >= 0; i--) v = v << 8 | p[i]; return v; }
static void st64(u8 *p, u64 v) { int i; for (i = 0; i < 8; i++) { p[i] = (u8)v; v >>= 8; } }
static void fe_load(u64 h[5], const u8 *s) {
    u64 a = ld64(s), b = ld64(s + 8), c = ld64(s + 16), d = ld64(s + 24);
    h[0] = a & M51; h[1] = (a >> 51 | b << 13) & M51; h[2] = (b >> 38 | c << 26) & M51; h[3] = (c >> 25 | d << 39) & M51; h[4] = (d >> 12) & M51;
}
static void fe_carry(u64 h[5]) {
    h[1] += h[0] >> 51; h[0] &= M51; h[2] += h[1] >> 51; h[1] &= M51; h[3] += h[2] >> 51; h[2] &= M51;
    h[4] += h[3] >> 51; h[3] &= M51; h[0] += 19 * (h[4] >> 51); h[4] &= M51;
}
static void fe_store(u8 *s, const u64 in[5]) {
    u64 h[5], q; memcpy(h, in, sizeof h); fe_carry(h); fe_carry(h);
    q = (h[0] + 19) >> 51; q = (h[1] + q) >> 51; q = (h[2] + q) >> 51; q = (h[3] + q) >> 51; q = (h[4] + q) >> 51;   /* h >= p 이면 1 */
    h[0] += 19 * q; h[1] += h[0] >> 51; h[0] &= M51; h[2] += h[1] >> 51; h[1] &= M51; h[3] += h[2] >> 51; h[2] &= M51; h[4] += h[3] >> 51; h[3] &= M51; h[4] &= M51;
    st64(s, h[0] | h[1] << 51); st64(s + 8, h[1] >> 13 | h[2] << 38); st64(s + 16, h[2] >> 26 | h[3] << 25); st64(s + 24, h[3] >> 39 | h[4] << 12);
}
static void fe_add(u64 r[5], const u64 a[5], const u64 b[5]) { int i; for (i = 0; i < 5; i++) r[i] = a[i] + b[i]; }
static void fe_sub(u64 r[5], const u64 a[5], const u64 b[5]) {      /* a + 2p - b (자리가 음수가 되지 않게) */
    r[0] = a[0] + 0xfffffffffffdaULL - b[0]; r[1] = a[1] + 0xffffffffffffeULL - b[1]; r[2] = a[2] + 0xffffffffffffeULL - b[2];
    r[3] = a[3] + 0xffffffffffffeULL - b[3]; r[4] = a[4] + 0xffffffffffffeULL - b[4]; fe_carry(r);
}
static void fe_mul(u64 r[5], const u64 a[5], const u64 b[5]) {
    u64 b1 = 19 * b[1], b2 = 19 * b[2], b3 = 19 * b[3], b4 = 19 * b[4], c;
    u128 t0 = (u128)a[0] * b[0] + (u128)a[1] * b4 + (u128)a[2] * b3 + (u128)a[3] * b2 + (u128)a[4] * b1;
    u128 t1 = (u128)a[0] * b[1] + (u128)a[1] * b[0] + (u128)a[2] * b4 + (u128)a[3] * b3 + (u128)a[4] * b2;
    u128 t2 = (u128)a[0] * b[2] + (u128)a[1] * b[1] + (u128)a[2] * b[0] + (u128)a[3] * b4 + (u128)a[4] * b3;
    u128 t3 = (u128)a[0] * b[3] + (u128)a[1] * b[2] + (u128)a[2] * b[1] + (u128)a[3] * b[0] + (u128)a[4] * b4;
    u128 t4 = (u128)a[0] * b[4] + (u128)a[1] * b[3] + (u128)a[2] * b[2] + (u128)a[3] * b[1] + (u128)a[4] * b[0];
    t1 += (u64)(t0 >> 51); r[0] = (u64)t0 & M51; t2 += (u64)(t1 >> 51); r[1] = (u64)t1 & M51;
    t3 += (u64)(t2 >> 51); r[2] = (u64)t2 & M51; t4 += (u64)(t3 >> 51); r[3] = (u64)t3 & M51;
    c = (u64)(t4 >> 51); r[4] = (u64)t4 & M51; r[0] += 19 * c; r[1] += r[0] >> 51; r[0] &= M51;
}
static void fe_sq(u64 r[5], const u64 a[5]) { fe_mul(r, a, a); }
static void fe_sqn(u64 r[5], const u64 a[5], int n) { fe_sq(r, a); while (--n > 0) fe_sq(r, r); }
static void fe_small(u64 r[5], const u64 a[5], u64 k) {
    u128 t[5]; int i; u64 c = 0;
    for (i = 0; i < 5; i++) { t[i] = (u128)a[i] * k + c; r[i] = (u64)t[i] & M51; c = (u64)(t[i] >> 51); }
    r[0] += 19 * c; r[1] += r[0] >> 51; r[0] &= M51;
}
static void fe_inv(u64 o[5], const u64 z[5]) {        /* z^(p-2) — ref10 의 덧셈 사슬 */
    u64 z2[5], z9[5], z11[5], a[5], b[5], c[5], t[5];
    fe_sq(z2, z); fe_sqn(t, z2, 2); fe_mul(z9, t, z); fe_mul(z11, z9, z2); fe_sq(t, z11); fe_mul(a, t, z9);   /* a = z^(2^5-1) */
    fe_sqn(t, a, 5); fe_mul(b, t, a);                 /* 2^10 - 1 */
    fe_sqn(t, b, 10); fe_mul(c, t, b);                /* 2^20 - 1 */
    fe_sqn(t, c, 20); fe_mul(t, t, c);                /* 2^40 - 1 */
    fe_sqn(t, t, 10); fe_mul(a, t, b);                /* 2^50 - 1 */
    fe_sqn(t, a, 50); fe_mul(b, t, a);                /* 2^100 - 1 */
    fe_sqn(t, b, 100); fe_mul(t, t, b);               /* 2^200 - 1 */
    fe_sqn(t, t, 50); fe_mul(t, t, a);                /* 2^250 - 1 */
    fe_sqn(t, t, 5); fe_mul(o, t, z11);               /* 2^255 - 21 */
}
static void cswap(u64 a[5], u64 b[5], u64 bit) { u64 m = (u64)0 - bit, x; int i; for (i = 0; i < 5; i++) { x = m & (a[i] ^ b[i]); a[i] ^= x; b[i] ^= x; } }
static void x25519(u8 out[32], const u8 scalar[32], const u8 point[32]) {
    u8 k[32]; u64 x1[5], x2[5] = {1}, z2[5] = {0}, x3[5], z3[5] = {1}, A[5], AA[5], B[5], BB[5], E[5], C[5], D[5], DA[5], CB[5], t[5];
    u64 swap = 0, bit; int i;
    memcpy(k, scalar, 32); k[0] &= 248; k[31] &= 127; k[31] |= 64;
    fe_load(x1, point); memcpy(x3, x1, sizeof x3);
    for (i = 254; i >= 0; i--) {
        bit = (k[i >> 3] >> (i & 7)) & 1; swap ^= bit; cswap(x2, x3, swap); cswap(z2, z3, swap); swap = bit;
        fe_add(A, x2, z2); fe_sq(AA, A); fe_sub(B, x2, z2); fe_sq(BB, B); fe_sub(E, AA, BB);
        fe_add(C, x3, z3); fe_sub(D, x3, z3); fe_mul(DA, D, A); fe_mul(CB, C, B);
        fe_add(t, DA, CB); fe_sq(x3, t); fe_sub(t, DA, CB); fe_sq(t, t); fe_mul(z3, x1, t);
        fe_mul(x2, AA, BB); fe_small(t, E, 121665); fe_add(t, AA, t); fe_mul(z2, E, t);
    }
    cswap(x2, x3, swap); cswap(z2, z3, swap);
    fe_inv(t, z2); fe_mul(x2, x2, t); fe_store(out, x2);
}
static int spread32(const u8 *p, int need) {          /* 서로 다른 바이트가 need 개 이상 · 0 은 둘까지 (포인터 · 글이 아님) */
    u32 seen[8] = {0}; int i, d = 0, z = 0;
    for (i = 0; i < 32; i++) { if (!p[i]) z++; if (!(seen[p[i] >> 5] >> (p[i] & 31) & 1)) { seen[p[i] >> 5] |= 1u << (p[i] & 31); d++; } }
    return d >= need && z <= 2;
}
static int plain16(const u8 *p) {                     /* 난수가 아닌 16 바이트 (포인터 · 크기 · 0 · 글) — 서로 다른 바이트 12 개 미만이거나 0 이 넷 이상 */
    u32 seen[8] = {0}; int i, d = 0, z = 0;
    for (i = 0; i < 16; i++) { if (!p[i]) z++; if (!(seen[p[i] >> 5] >> (p[i] & 31) & 1)) { seen[p[i] >> 5] |= 1u << (p[i] & 31); d++; } }
    return d < 12 || z >= 4;
}
/* Ed25519: 공개키 = (SHA-512(씨앗) 앞 32 바이트를 다듬은 a) · B 의 y — B 는 몽고메리 꼴에서 u = 9 이므로
 *   u = X25519(a, 9) 를 구한 뒤 y = (u - 1) / (u + 1) (x 의 부호 비트는 모르니 맞출 때 맨 위 비트는 뺌) */
static const u64 SK[80] = {0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL, 0xe9b5dba58189dbbcULL, 0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL, 0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL, 0xd807aa98a3030242ULL, 0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL, 0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL, 0xc19bf174cf692694ULL, 0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL, 0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL, 0x2de92c6f592b0275ULL, 0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL, 0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL, 0xbf597fc7beef0ee4ULL, 0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL, 0x06ca6351e003826fULL, 0x142929670a0e6e70ULL, 0x27b70a8546d22ffcULL, 0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL, 0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL, 0x92722c851482353bULL, 0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL, 0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL, 0xd192e819d6ef5218ULL, 0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL, 0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL, 0x34b0bcb5e19b48a8ULL, 0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL, 0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL, 0x748f82ee5defb2fcULL, 0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL, 0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL, 0xc67178f2e372532bULL, 0xca273eceea26619cULL, 0xd186b8c721c0c207ULL, 0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL, 0x06f067aa72176fbaULL, 0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL, 0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL, 0x431d67c49c100d4cULL, 0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL, 0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL};
static const u64 SH[8] = {0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL, 0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL};
static u64 rr64(u64 x, int n) { return x >> n | x << (64 - n); }
static void sha512(const u8 *msg, size_t n, u8 out[64]) {     /* 짧은 입력용 (씨앗 32 바이트) */
    u64 h[8], w[80], a, b, c, d, e, f, g, hh, t1, t2; u8 blk[256]; size_t nb, i, j, k;
    memcpy(h, SH, sizeof h);
    nb = (n + 17 + 127) / 128; memset(blk, 0, sizeof blk); memcpy(blk, msg, n); blk[n] = 0x80;
    for (i = 0; i < 8; i++) blk[nb * 128 - 1 - i] = (u8)(((u64)n * 8) >> (8 * i));
    for (k = 0; k < nb; k++) {
        const u8 *q = blk + 128 * k;
        for (i = 0; i < 16; i++) { w[i] = 0; for (j = 0; j < 8; j++) w[i] = w[i] << 8 | q[8 * i + j]; }
        for (i = 16; i < 80; i++) w[i] = (rr64(w[i - 2], 19) ^ rr64(w[i - 2], 61) ^ (w[i - 2] >> 6)) + w[i - 7] + (rr64(w[i - 15], 1) ^ rr64(w[i - 15], 8) ^ (w[i - 15] >> 7)) + w[i - 16];
        a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4]; f = h[5]; g = h[6]; hh = h[7];
        for (i = 0; i < 80; i++) {
            t1 = hh + (rr64(e, 14) ^ rr64(e, 18) ^ rr64(e, 41)) + ((e & f) ^ (~e & g)) + SK[i] + w[i];
            t2 = (rr64(a, 28) ^ rr64(a, 34) ^ rr64(a, 39)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    for (i = 0; i < 8; i++) for (j = 0; j < 8; j++) out[8 * i + j] = (u8)(h[i] >> (56 - 8 * j));
}
static void ed25519_pub(u8 out[32], const u8 seed[32]) {
    static const u8 NINE[32] = {9};
    u8 hsh[64], uu[32]; u64 u[5], one[5] = {1}, num[5], den[5], y[5];
    sha512(seed, 32, hsh); x25519(uu, hsh, NINE);            /* x25519 가 앞 32 바이트를 다듬음 */
    fe_load(u, uu); fe_sub(num, u, one); fe_add(den, u, one); fe_carry(den); fe_inv(den, den); fe_mul(y, num, den); fe_store(out, y);
}

/* secp256k1 (비트코인 곡선 · a = 0 · p = 2^256 - 0x1000003d1): 개인키 d (빅 엔디언 32 바이트) → 공개키 X
 *   네 자리 64 비트 (작은 자리 먼저) · 야코비 좌표 · 단순한 두 배 · 더하기 (찾기용이라 일정 시간일 필요 없음) */
#define KC 0x1000003d1ULL
static const u64 KP[4] = {0xfffffffefffffc2fULL, 0xffffffffffffffffULL, 0xffffffffffffffffULL, 0xffffffffffffffffULL};
static const u64 KN[4] = {0xbfd25e8cd0364141ULL, 0xbaaedce6af48a03bULL, 0xfffffffffffffffeULL, 0xffffffffffffffffULL};
static const u64 KGX[4] = {0x59f2815b16f81798ULL, 0x029bfcdb2dce28d9ULL, 0x55a06295ce870b07ULL, 0x79be667ef9dcbbacULL};
static const u64 KGY[4] = {0x9c47d08ffb10d4b8ULL, 0xfd17b448a6855419ULL, 0x5da4fbfc0e1108a8ULL, 0x483ada7726a3c465ULL};
static int k_ge(const u64 a[4], const u64 b[4]) { int i; for (i = 3; i >= 0; i--) if (a[i] != b[i]) return a[i] > b[i]; return 1; }
static void k_fold(u64 r[4], u64 hi) {             /* r + hi · 2^256 = r + hi · KC (mod p) */
    while (hi) { u128 c = (u128)hi * KC; int i; for (i = 0; i < 4; i++) { c += r[i]; r[i] = (u64)c; c >>= 64; } hi = (u64)c; }
    if (k_ge(r, KP)) { u128 c = KC; int i; for (i = 0; i < 4; i++) { c += r[i]; r[i] = (u64)c; c >>= 64; } }
}
static void k_add(u64 r[4], const u64 a[4], const u64 b[4]) { u128 c = 0; int i; for (i = 0; i < 4; i++) { c += (u128)a[i] + b[i]; r[i] = (u64)c; c >>= 64; } k_fold(r, (u64)c); }
static void k_sub(u64 r[4], const u64 a[4], const u64 b[4]) {
    u64 br = 0; int i;
    for (i = 0; i < 4; i++) { u64 x = a[i] - b[i] - br; br = (a[i] < b[i]) || (a[i] == b[i] && br) ? 1 : 0; r[i] = x; }
    if (br) { u64 bb = 0; u64 x = r[0] - KC; bb = r[0] < KC; r[0] = x; for (i = 1; i < 4 && bb; i++) { bb = r[i] == 0; r[i]--; } }
}
static void k_mul(u64 r[4], const u64 a[4], const u64 b[4]) {
    u64 t[8] = {0}; int i, j; u128 c;
    for (i = 0; i < 4; i++) { c = 0; for (j = 0; j < 4; j++) { c += (u128)a[i] * b[j] + t[i + j]; t[i + j] = (u64)c; c >>= 64; } t[i + 4] = (u64)c; }
    c = 0; for (i = 0; i < 4; i++) { c += (u128)t[4 + i] * KC + t[i]; r[i] = (u64)c; c >>= 64; }
    k_fold(r, (u64)c);
}
static void k_inv(u64 r[4], const u64 a[4]) {        /* a^(p-2) */
    u64 e[4], x[4] = {1, 0, 0, 0}; int i;
    memcpy(e, KP, sizeof e); e[0] -= 2;
    for (i = 255; i >= 0; i--) { k_mul(x, x, x); if (e[i >> 6] >> (i & 63) & 1) k_mul(x, x, a); }
    memcpy(r, x, sizeof x);
}
static int k_zero(const u64 a[4]) { return !(a[0] | a[1] | a[2] | a[3]); }
typedef struct { u64 x[4], y[4], z[4]; int inf; } KPt;
static void k_dbl(KPt *p) {
    u64 A[4], B[4], C[4], D[4], E[4], F[4], t[4];
    if (p->inf || k_zero(p->y)) { p->inf = 1; return; }
    k_mul(A, p->x, p->x); k_mul(B, p->y, p->y); k_mul(C, B, B);
    k_add(t, p->x, B); k_mul(t, t, t); k_sub(t, t, A); k_sub(t, t, C); k_add(D, t, t);
    k_add(E, A, A); k_add(E, E, A); k_mul(F, E, E);
    k_mul(t, p->y, p->z); k_add(p->z, t, t);
    k_sub(p->x, F, D); k_sub(p->x, p->x, D);
    k_sub(t, D, p->x); k_mul(t, E, t); k_add(C, C, C); k_add(C, C, C); k_add(C, C, C); k_sub(p->y, t, C);
}
static void k_madd(KPt *p) {                        /* p += G (G 는 아핀) */
    u64 Z1Z1[4], U2[4], S2[4], H[4], HH[4], I[4], J[4], R[4], V[4], t[4];
    if (p->inf) { memcpy(p->x, KGX, 32); memcpy(p->y, KGY, 32); memset(p->z, 0, 32); p->z[0] = 1; p->inf = 0; return; }
    k_mul(Z1Z1, p->z, p->z); k_mul(U2, KGX, Z1Z1); k_mul(t, p->z, Z1Z1); k_mul(S2, KGY, t);
    k_sub(H, U2, p->x); k_sub(R, S2, p->y);
    if (k_zero(H)) { if (k_zero(R)) k_dbl(p); else p->inf = 1; return; }
    k_add(R, R, R); k_mul(HH, H, H); k_add(I, HH, HH); k_add(I, I, I); k_mul(J, H, I); k_mul(V, p->x, I);
    k_mul(t, R, R); k_sub(t, t, J); k_sub(t, t, V); k_sub(t, t, V);
    k_sub(V, V, t); k_mul(V, R, V); k_mul(J, p->y, J); k_add(J, J, J); k_sub(p->y, V, J);
    k_add(V, p->z, H); k_mul(V, V, V); k_sub(V, V, Z1Z1); k_sub(p->z, V, HH);
    memcpy(p->x, t, 32);
}
static void k_maddq(KPt *p, const u64 qx[4], const u64 qy[4]) {      /* p += (qx, qy) 아핀 — k_madd 를 G 대신 아무 점으로 */
    u64 Z1Z1[4], U2[4], S2[4], H[4], HH[4], I[4], J[4], R[4], V[4], t[4];
    if (p->inf) { memcpy(p->x, qx, 32); memcpy(p->y, qy, 32); memset(p->z, 0, 32); p->z[0] = 1; p->inf = 0; return; }
    k_mul(Z1Z1, p->z, p->z); k_mul(U2, qx, Z1Z1); k_mul(t, p->z, Z1Z1); k_mul(S2, qy, t);
    k_sub(H, U2, p->x); k_sub(R, S2, p->y);
    if (k_zero(H)) { if (k_zero(R)) k_dbl(p); else p->inf = 1; return; }
    k_add(R, R, R); k_mul(HH, H, H); k_add(I, HH, HH); k_add(I, I, I); k_mul(J, H, I); k_mul(V, p->x, I);
    k_mul(t, R, R); k_sub(t, t, J); k_sub(t, t, V); k_sub(t, t, V);
    k_sub(V, V, t); k_mul(V, R, V); k_mul(J, p->y, J); k_add(J, J, J); k_sub(p->y, V, J);
    k_add(V, p->z, H); k_mul(V, V, V); k_sub(V, V, Z1Z1); k_sub(p->z, V, HH);
    memcpy(p->x, t, 32);
}
static void k_affine(KPt *p) { u64 zi[4], z2[4], z3[4]; k_inv(zi, p->z); k_mul(z2, zi, zi); k_mul(z3, z2, zi); k_mul(p->x, p->x, z2); k_mul(p->y, p->y, z3); memset(p->z, 0, 32); p->z[0] = 1; }
static u64 KT[64][16][2][4]; static volatile int g_kt;          /* KT[i][j] = j · 16^i · G (아핀) — 고정된 G 의 배수표 · 처음 쓸 때 한 번 */
static void kt_init(void) {
    KPt b, q; int i, j;
    if (g_kt) return;
    memcpy(b.x, KGX, 32); memcpy(b.y, KGY, 32); memset(b.z, 0, 32); b.z[0] = 1; b.inf = 0;
    for (i = 0; i < 64; i++) {
        q = b; memcpy(KT[i][1][0], b.x, 32); memcpy(KT[i][1][1], b.y, 32);
        for (j = 2; j < 16; j++) { k_maddq(&q, b.x, b.y); k_affine(&q); memcpy(KT[i][j][0], q.x, 32); memcpy(KT[i][j][1], q.y, 32); }
        k_maddq(&q, b.x, b.y); k_affine(&q); b = q;               /* 16^(i+1) · G */
    }
    g_kt = 1;
}
static int secp_pub(u8 out[32], const u8 dbe[32]) {   /* → 1 이면 out = 공개키 X (빅 엔디언) — 배수표로 더하기 64 번 */
    u64 d[4], zi[4], z2[4], x[4]; KPt p; int i, j;
    for (i = 0; i < 4; i++) { d[i] = 0; for (j = 0; j < 8; j++) d[i] = d[i] << 8 | dbe[31 - 8 * i - 7 + j]; }
    if (k_zero(d) || k_ge(d, KN)) return 0;
    kt_init();
    p.inf = 1;
    for (i = 0; i < 64; i++) { int nb = (int)(d[i >> 4] >> (4 * (i & 15)) & 15); if (nb) k_maddq(&p, KT[i][nb][0], KT[i][nb][1]); }
    if (p.inf) return 0;
    k_inv(zi, p.z); k_mul(z2, zi, zi); k_mul(x, p.x, z2);
    for (i = 0; i < 4; i++) for (j = 0; j < 8; j++) out[31 - 8 * i - j] = (u8)(x[i] >> (8 * j));
    return 1;
}
#define HAVE_X25519 1
#endif
JB_EXPORT const char *rc_x25519(const char *scalar, const char *point) {      /* 시험 · 대조용: 16 진수 → 16 진수 */
#ifndef HAVE_X25519
    (void)scalar; (void)point; return o_err("no int128");        /* 128 비트 곱이 없는 32 비트 대상 */
#else
    u8 k[32], u[32], o[32];
    if (unhex(scalar, k, 32) != 32 || unhex(point, u, 32) != 32) return o_err("hex");
    x25519(o, k, u); o_reset(); o_hex(o, 32); return o_done();
#endif
}
JB_EXPORT const char *rc_eckeyfind(const char *path, double off, double len, int most) {
#ifndef HAVE_X25519
    (void)path; (void)off; (void)len; (void)most; return "{\"tried\":0,\"pairs\":[]}";
#else
    /* 후보마다 공개키 넷을 계산해 표에 넣음: X25519 · Ed25519 (y · 맨 위 비트 뺌) · secp256k1 X (빅 엔디언 · 리틀 엔디언) */
    static const u8 NINE[32] = {9};
    static const char *NAME[4] = {"X25519", "Ed25519", "secp256k1", "secp256k1"};
    u8 *b, *pubs; u32 *at, *slot; FILE *f; size_t got, i; long n = 0, cap, j, h, nslot, e; int hits = 0, z;
    if (len > 268435456.0) len = 268435456.0;
    if (len < 64) return "{\"tried\":0,\"pairs\":[]}";
    if (most < 1) most = 20000;
    if (!(f = fopen8(path, "rb"))) return o_err("open");
    if (!(b = malloc((size_t)len))) { fclose(f); return o_err("memory"); }
    got = seek8(f, off) ? 0 : fread(b, 1, (size_t)len, f); fclose(f);
    cap = most; at = malloc(sizeof(u32) * cap); pubs = malloc(4 * 32 * (size_t)cap);
    for (nslot = 1; nslot < 16 * cap; nslot <<= 1) ;
    slot = calloc((size_t)nslot, sizeof(u32));
    if (!at || !pubs || !slot) { free(b); free(at); free(pubs); free(slot); return o_err("memory"); }
    for (i = 0; i + 32 <= got && n < cap; i += 4) {          /* ① 다듬은 꼴 (4 바이트마다) · ② 다듬지 않은 난수 (16 바이트 맞춤) */
        const u8 *p = b + i; int clamped = !(p[0] & 7) && (p[31] & 0xc0) == 0x40; u8 *q = pubs + 128 * n;
        if (!(clamped ? spread32(p, 22) : (((size_t)off + i) % 16 == 0 && spread32(p, 26)))) continue;
        if (!((i >= 16 && plain16(p - 16)) || (i + 48 <= got && plain16(p + 32)))) continue;     /* 난수 바다 (암호문 · 난수 풀) 가운데가 아니라 홀로 놓인 32 바이트 */
        for (j = n - 1; j >= 0 && j >= n - 64; j--) if (!memcmp(b + at[j], p, 32)) break;      /* 바로 앞에 같은 것 (되풀이 복사) */
        if (j >= 0 && j >= n - 64) continue;
        at[n] = (u32)i;
        x25519(q, p, NINE);
        ed25519_pub(q + 32, p);
        if (secp_pub(q + 64, p)) { for (z = 0; z < 32; z++) q[96 + z] = q[95 - z]; }
        else memset(q + 64, 0, 64);
        for (e = 0; e < 4; e++) {
            if (e >= 2 && !q[64] && !q[65] && !q[66] && !q[67] && !q[68] && !q[69] && !q[70] && !q[71]) continue;
            h = (long)(ld64(q + 32 * e) & (u64)(nslot - 1));
            while (slot[h]) h = (h + 1) & (nslot - 1);
            slot[h] = (u32)(4 * n + e) + 1;
        }
        n++;
    }
    o_reset(); o_add("{\"tried\":%ld,\"pairs\":[", n);
    for (i = 0; i + 32 <= got && hits < 16 && n; i++) {      /* 계산한 공개키가 메모리 어디엔가 있나 (한 바이트씩) */
        u64 key = ld64(b + i);
        for (h = (long)(key & (u64)(nslot - 1)); slot[h]; h = (h + 1) & (nslot - 1)) {
            long c = ((long)slot[h] - 1) / 4, k = ((long)slot[h] - 1) % 4; const u8 *q = pubs + 128 * c + 32 * k;
            if (ld64(q) != key || at[c] == i) continue;
            if (k == 1 ? (memcmp(q, b + i, 31) || (q[31] & 0x7f) != (b[i + 31] & 0x7f)) : memcmp(q, b + i, 32)) continue;
            o_add("%s{\"curve\":\"%s\",\"at\":%.0f,\"pub_at\":%.0f,\"priv\":\"", hits++ ? "," : "", NAME[k], off + at[c], off + (double)i);
            o_hex(b + at[c], 32); o_add("\",\"pub\":\""); o_hex(b + i, 32); o_add("\"}");
            break;
        }
    }
    o_add("]}"); free(b); free(at); free(pubs); free(slot);
    return o_done();
#endif
}
JB_EXPORT const char *rc_ecpub(const char *curve, const char *priv) {      /* 시험 · 대조용: 개인키 16 진수 → 공개키 16 진수 */
#ifndef HAVE_X25519
    (void)curve; (void)priv; return o_err("no int128");
#else
    u8 k[32], o[32];
    if (unhex(priv, k, 32) != 32) return o_err("hex");
    if (!strcmp(curve, "ed25519")) ed25519_pub(o, k);
    else if (!strcmp(curve, "secp256k1")) { if (!secp_pub(o, k)) return o_err("range"); }
    else return o_err("curve");
    o_reset(); o_hex(o, 32); return o_done();
#endif
}
