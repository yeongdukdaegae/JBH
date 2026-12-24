/* quatro.c — 256비트 부동소수점 (IEEE 754 binary256 · 0.11.1)
 *
 *   꼴: 부호 1 · 지수 19 (치우침 262143) · 가수 236 (+ 숨은 1 = 정밀도 237 비트 ≈ 71.3 자리)
 *   안에서는 Q = 가수 256 비트 (w[7] 의 맨 위 비트가 1) × 2^(e − 256) — 값 = f · 2^e, f ∈ [0.5, 1)
 *   + − × ÷ · √ · % 는 256 비트로 정확히 계산한 뒤 237 비트로 반올림 (가장 가까운 짝수) — binary256 과 같은 답
 *   초월 함수 (exp · ln · sin · cos · atan …) 는 256 비트 (보호 비트 19) 로 계산한 뒤 237 비트로 반올림 — 마지막 비트 한두 개 안
 *   서브노멀은 없음: 2^-262142 보다 작으면 0 · 2^262144 이상이면 inf
 *   32비트 조각만 씀 (wasm32 · Windows 에도 __int128 없음) */
#include "rt.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "quatro_2pi.h"

typedef Q256 Q;
enum { QZ, QF, QI, QN };   /* 0 · 유한 · inf · nan */
#define QP 237     /* binary256 정밀도 */
#define QW 256     /* 안에서 쓰는 정밀도 (보호 비트 19) */
#define QEMAX 262144L
#define QEMIN (-262141L)

static Q qz(int s) { Q r; memset(&r, 0, sizeof r); r.s = (uint8_t)s; r.c = QZ; return r; }
static Q qinf(int s) { Q r = qz(s); r.c = QI; return r; }
static Q qnan(void) { Q r = qz(0); r.c = QN; return r; }
Q q_nan(void) { return qnan(); }

static int topbit(const uint32_t *a, int n) {
    for (int i = n - 1; i >= 0; i--) if (a[i]) { int b = 31; while (!(a[i] >> b & 1)) b--; return i * 32 + b; }
    return -1;
}
static int getbit(const uint32_t *a, int n, long i) { if (i < 0 || i >= (long)n * 32) return 0; return a[i / 32] >> (i % 32) & 1; }
static int anybelow(const uint32_t *a, int n, long i) {   /* i 보다 낮은 비트 가운데 1 이 있나 */
    if (i <= 0) return 0; if (i > (long)n * 32) i = (long)n * 32;
    long w = i / 32; for (long k = 0; k < w; k++) if (a[k]) return 1;
    int b = (int)(i % 32); return b && (a[w] & ((1u << b) - 1));
}

/* 값 = A (n 조각 정수) × 2^E · st = A 아래에 버린 1 이 있음 → P 비트로 반올림한 Q */
static Q qmake(int s, const uint32_t *A, int n, long E, int st, int P) {
    int h = topbit(A, n);
    if (h < 0) return qz(s);
    long sh = h - 255;
    Q r; memset(&r, 0, sizeof r); r.s = (uint8_t)s; r.c = QF;
    if (sh >= 0) {
        long ws = sh / 32; int bs = (int)(sh % 32);
        for (int i = 0; i < 8; i++) {
            long j = i + ws; uint32_t lo = j < n ? A[j] : 0, hi = j + 1 < n ? A[j + 1] : 0;
            r.w[i] = bs ? (lo >> bs) | (hi << (32 - bs)) : lo;
        }
    } else {
        long ls = -sh; long ws = ls / 32; int bs = (int)(ls % 32);
        for (int i = 7; i >= 0; i--) {
            long j = i - ws; uint32_t cur = j >= 0 && j < n ? A[j] : 0, lower = j - 1 >= 0 && j - 1 < n ? A[j - 1] : 0;
            r.w[i] = bs ? (cur << bs) | (lower >> (32 - bs)) : cur;
        }
    }
    int g = sh >= 1 ? getbit(A, n, sh - 1) : 0;
    int stk = st || (sh >= 2 && anybelow(A, n, sh - 1));
    long e = E + h + 1;
    int rr = 256 - P, up;
    if (rr == 0) up = g && (stk || (r.w[0] & 1));
    else {
        int gb = r.w[(rr - 1) / 32] >> ((rr - 1) % 32) & 1;
        int lo = stk || g || anybelow(r.w, 8, rr - 1);
        int odd = rr < 256 && (r.w[rr / 32] >> (rr % 32) & 1);
        up = gb && (lo || odd);
        for (int k = 0; k < rr; k++) r.w[k / 32] &= ~(1u << (k % 32));
    }
    if (up) {
        uint64_t c = (uint64_t)1 << (rr % 32); int k = rr / 32;
        for (; k < 8 && c; k++) { uint64_t t = (uint64_t)r.w[k] + c; r.w[k] = (uint32_t)t; c = t >> 32; }
        if (c) { memset(r.w, 0, sizeof r.w); r.w[7] = 0x80000000u; e++; }
    }
    if (e > QEMAX) return qinf(s);
    if (e < QEMIN) return qz(s);
    r.e = (int32_t)e; return r;
}
static Q qround(Q a, int P) { if (a.c != QF) return a; return qmake(a.s, a.w, 8, (long)a.e - 256, 0, P); }

Q q_d(double x) {
    if (isnan(x)) return qnan();
    if (isinf(x)) return qinf(x < 0);
    if (x == 0) return qz(signbit(x) != 0);
    int ex; double f = frexp(fabs(x), &ex);
    uint64_t m = (uint64_t)ldexp(f, 64);
    uint32_t A[2] = {(uint32_t)m, (uint32_t)(m >> 32)};
    return qmake(x < 0, A, 2, (long)ex - 64, 0, QP);
}
double q_tod(Q a) {
    if (a.c == QN) return NAN;
    if (a.c == QI) return a.s ? -INFINITY : INFINITY;
    if (a.c == QZ) return a.s ? -0.0 : 0.0;
    Q r = qmake(a.s, a.w, 8, (long)a.e - 256, 0, 53);
    if (r.c != QF) return r.c == QI ? (r.s ? -INFINITY : INFINITY) : (r.s ? -0.0 : 0.0);
    uint64_t t = (uint64_t)r.w[7] << 32 | r.w[6];
    if (r.e > 1100) return r.s ? -INFINITY : INFINITY;
    if (r.e < -1200) return r.s ? -0.0 : 0.0;
    double v = ldexp((double)t, r.e - 64); return r.s ? -v : v;
}

static int qcmpm(const Q *a, const Q *b) {   /* |a| 와 |b| (둘 다 0 이 아닌 유한) */
    if (a->e != b->e) return a->e > b->e ? 1 : -1;
    for (int i = 7; i >= 0; i--) if (a->w[i] != b->w[i]) return a->w[i] > b->w[i] ? 1 : -1;
    return 0;
}
int q_cmp(Q a, Q b) {   /* -1 · 0 · 1 · 2 = 비교할 수 없음 (nan) */
    if (a.c == QN || b.c == QN) return 2;
    if (a.c == QZ && b.c == QZ) return 0;
    int sa = a.c == QZ ? 0 : a.s ? -1 : 1, sb = b.c == QZ ? 0 : b.s ? -1 : 1;
    if (sa != sb) return sa < sb ? -1 : 1;
    if (a.c == QI || b.c == QI) { if (a.c == QI && b.c == QI) return 0; int m = a.c == QI ? 1 : -1; return sa < 0 ? -m : m; }
    int m = qcmpm(&a, &b); return sa < 0 ? -m : m;
}

static Q qaddp(Q a, Q b, int sub, int P) {
    if (sub) b.s ^= 1;
    if (a.c == QN || b.c == QN) return qnan();
    if (a.c == QI || b.c == QI) { if (a.c == QI && b.c == QI && a.s != b.s) return qnan(); return a.c == QI ? a : b; }
    if (a.c == QZ) { if (b.c == QZ) return qz(a.s && b.s); return qround(b, P); }
    if (b.c == QZ) return qround(a, P);
    if (qcmpm(&a, &b) < 0) { Q t = a; a = b; b = t; }
    long d = (long)a.e - b.e;
    uint32_t X[10] = {0}, Y[10] = {0}; int st = 0;
    for (int i = 0; i < 8; i++) X[i + 1] = a.w[i];
    if (d >= 300) st = 1;
    else {
        uint32_t B[10] = {0}; for (int i = 0; i < 8; i++) B[i + 1] = b.w[i];
        long ws = d / 32; int bs = (int)(d % 32);
        st = anybelow(B, 10, d);
        for (int i = 0; i < 10; i++) { long j = i + ws; uint32_t lo = j < 10 ? B[j] : 0, hi = j + 1 < 10 ? B[j + 1] : 0; Y[i] = bs ? (lo >> bs) | (hi << (32 - bs)) : lo; }
    }
    uint32_t Z[10];
    if (a.s == b.s) { uint64_t c = 0; for (int i = 0; i < 10; i++) { uint64_t t = (uint64_t)X[i] + Y[i] + c; Z[i] = (uint32_t)t; c = t >> 32; } }
    else {
        int64_t br = 0; for (int i = 0; i < 10; i++) { int64_t t = (int64_t)X[i] - Y[i] - br; br = t < 0; Z[i] = (uint32_t)(t + (br ? ((int64_t)1 << 32) : 0)); }
        if (st) { for (int i = 0; i < 10; i++) { if (Z[i]--) break; } }
        if (topbit(Z, 10) < 0 && !st) return qz(0);
    }
    return qmake(a.s, Z, 10, (long)a.e - 288, st, P);
}
static Q qmulp(Q a, Q b, int P) {
    int s = a.s ^ b.s;
    if (a.c == QN || b.c == QN) return qnan();
    if (a.c == QI || b.c == QI) { if (a.c == QZ || b.c == QZ) return qnan(); return qinf(s); }
    if (a.c == QZ || b.c == QZ) return qz(s);
    uint32_t R[16] = {0};
    for (int i = 0; i < 8; i++) { uint64_t c = 0; for (int j = 0; j < 8; j++) { uint64_t t = (uint64_t)a.w[i] * b.w[j] + R[i + j] + c; R[i + j] = (uint32_t)t; c = t >> 32; } R[i + 8] = (uint32_t)c; }
    return qmake(s, R, 16, (long)a.e + b.e - 512, 0, P);
}
static int ge9(const uint32_t *a, const uint32_t *b, int n) { for (int i = n - 1; i >= 0; i--) if (a[i] != b[i]) return a[i] > b[i]; return 1; }
static void sub9(uint32_t *a, const uint32_t *b, int n) { int64_t br = 0; for (int i = 0; i < n; i++) { int64_t t = (int64_t)a[i] - b[i] - br; br = t < 0; a[i] = (uint32_t)(t + (br ? ((int64_t)1 << 32) : 0)); } }
static void shl1(uint32_t *a, int n, int in) { for (int i = n - 1; i > 0; i--) a[i] = a[i] << 1 | a[i - 1] >> 31; a[0] = a[0] << 1 | (uint32_t)in; }
static Q qdivp(Q a, Q b, int P) {
    int s = a.s ^ b.s;
    if (a.c == QN || b.c == QN) return qnan();
    if (a.c == QI) return b.c == QI ? qnan() : qinf(s);
    if (b.c == QI) return qz(s);
    if (b.c == QZ) return a.c == QZ ? qnan() : qinf(s);
    if (a.c == QZ) return qz(s);
    /* 몫 = (Ma · 2^288) / Mb — 32 비트 자리씩 (크누스 D) · 나누는 수의 맨 위 비트는 언제나 1 */
    uint32_t U[18] = {0}, Qt[17] = {0}; const uint32_t *B = b.w; int st = 0, lo = 0;
    for (int i = 0; i < 8; i++) U[i + 9] = a.w[i];
    while (lo < 7 && !B[lo]) lo++;
    if (lo == 7) {   /* 짧은 수 (작은 정수 등) 로 나누기 */
        uint64_t r = 0; for (int i = 16; i >= 7; i--) { uint64_t t = r << 32 | U[i]; Qt[i - 7] = (uint32_t)(t / B[7]); r = t % B[7]; }
        st = r != 0;
    } else {
        for (int j = 9; j >= 0; j--) {
            uint64_t t = (uint64_t)U[j + 8] << 32 | U[j + 7], q = t / B[7], r = t % B[7];
            while (q >> 32 || q * B[6] > (r << 32 | U[j + 6])) { q--; r += B[7]; if (r >> 32) break; }
            uint64_t c = 0; int64_t br = 0;
            for (int i = 0; i < 8; i++) { uint64_t m = q * B[i] + c; c = m >> 32; int64_t d = (int64_t)U[i + j] - (int64_t)(uint32_t)m + br; U[i + j] = (uint32_t)d; br = d >> 32; }
            int64_t d = (int64_t)U[j + 8] - (int64_t)c + br; U[j + 8] = (uint32_t)d;
            if (d < 0) { q--; uint64_t k = 0; for (int i = 0; i < 8; i++) { k += (uint64_t)U[i + j] + B[i]; U[i + j] = (uint32_t)k; k >>= 32; } U[j + 8] += (uint32_t)k; }
            Qt[j] = (uint32_t)q;
        }
        for (int i = 0; i < 8; i++) if (U[i]) st = 1;
    }
    return qmake(s, Qt, 17, (long)a.e - b.e - 288, st, P);
}
static Q qsqrtp(Q a, int P) {
    if (a.c == QN) return qnan();
    if (a.c == QZ) return a;
    if (a.s) return qnan();
    if (a.c == QI) return a;
    long E = (long)a.e - 256; long k = 288; if ((E - k) & 1) k++;
    uint32_t N[18] = {0};   /* N = M · 2^k */
    { long ws = k / 32; int bs = (int)(k % 32); for (int i = 0; i < 8; i++) { uint64_t v = (uint64_t)a.w[i] << bs; N[i + ws] |= (uint32_t)v; if (i + ws + 1 < 18) N[i + ws + 1] |= (uint32_t)(v >> 32); } }
    uint32_t res[18] = {0}, bit[18] = {0}, t[18];
    int hb = topbit(N, 18) & ~1; bit[hb / 32] = 1u << (hb % 32);
    for (;;) {
        uint64_t c = 0; for (int i = 0; i < 18; i++) { uint64_t v = (uint64_t)res[i] + bit[i] + c; t[i] = (uint32_t)v; c = v >> 32; }
        if (ge9(N, t, 18)) {
            sub9(N, t, 18);
            for (int i = 0; i < 18; i++) res[i] = res[i] >> 1 | (i + 1 < 18 ? res[i + 1] << 31 : 0);
            c = 0; for (int i = 0; i < 18; i++) { uint64_t v = (uint64_t)res[i] + bit[i] + c; res[i] = (uint32_t)v; c = v >> 32; }
        } else for (int i = 0; i < 18; i++) res[i] = res[i] >> 1 | (i + 1 < 18 ? res[i + 1] << 31 : 0);
        int z = 1; for (int i = 0; i < 18; i++) { bit[i] = bit[i] >> 2 | (i + 1 < 18 ? bit[i + 1] << 30 : 0); if (bit[i]) z = 0; }
        if (z) break;
    }
    int st = topbit(N, 18) >= 0;
    return qmake(0, res, 18, (E - k) / 2, st, P);
}

Q q_add(Q a, Q b) { return qaddp(a, b, 0, QP); }
Q q_sub(Q a, Q b) { return qaddp(a, b, 1, QP); }
Q q_mul(Q a, Q b) { return qmulp(a, b, QP); }
Q q_div(Q a, Q b) { return qdivp(a, b, QP); }
Q q_sqrt(Q a) { return qsqrtp(a, QP); }
Q q_neg(Q a) { if (a.c != QN) a.s ^= 1; return a; }
Q q_abs(Q a) { a.s = 0; return a; }
int q_isint(Q a) {   /* 정수인가 */
    if (a.c == QZ) return 1; if (a.c != QF) return 0;
    if (a.e <= 0) return 0; if (a.e >= 256) return 1;
    return !anybelow(a.w, 8, 256 - a.e);
}
Q q_trunc(Q a) {
    if (a.c != QF) return a;
    if (a.e <= 0) return qz(a.s);
    if (a.e >= 256) return a;
    for (int k = 0; k < 256 - a.e; k++) a.w[k / 32] &= ~(1u << (k % 32));
    return a;
}
Q q_floor(Q a) { Q t = q_trunc(a); if (a.c == QF && a.s && q_cmp(t, a) != 0) t = q_sub(t, q_d(1)); return t; }
Q q_ceil(Q a) { Q t = q_trunc(a); if (a.c == QF && !a.s && q_cmp(t, a) != 0) t = q_add(t, q_d(1)); return t; }
Q q_round(Q a) { return q_floor(qaddp(a, q_d(0.5), 0, QW)); }   /* Math.round 과 같음 (반은 위로) */
Q q_fmod(Q a, Q b) {   /* a − trunc(a / b) · b (정확히 · 부호는 a) */
    if (a.c == QN || b.c == QN || a.c == QI || b.c == QZ) return qnan();
    if (a.c == QZ || b.c == QI) return a;
    if (qcmpm(&a, &b) < 0) return a;
    uint32_t R[9] = {0}, B[9] = {0};
    for (int i = 0; i < 8; i++) { R[i] = a.w[i]; B[i] = b.w[i]; }
    long d = (long)a.e - b.e;
    if (ge9(R, B, 9)) sub9(R, B, 9);
    for (long i = 0; i < d; i++) { shl1(R, 9, 0); if (ge9(R, B, 9)) sub9(R, B, 9); }
    return qmake(a.s, R, 9, (long)b.e - 256, 0, QP);
}

/* ---------- 상수 (mpmath 로 만든 768 비트 · 0.fff… × 2^e) ---------- */
static const char *HX_PIO2 = "c90fdaa22168c234c4c6628b80dc1cd129024e088a67cc74020bbea63b139b22514a08798e3404ddef9519b3cd3a431b302b0a6df25f14374fe1356d6d51c245e485b576625e7ec6f44c42e9a637ed6b0bff5cb6f406b7edee386bfb5a899fa5";
static const char *HX_LN2 = "b17217f7d1cf79abc9e3b39803f2f6af40f343267298b62d8a0d175b8baafa2be7b876206debac98559552fb4afa1b10ed2eae35c138214427573b291169b8253e96ca16224ae8c51acbda11317c387eb9ea9bc3b136603b256fa0ec7657f74b";
static const char *HX_LN10 = "935d8dddaaa8ac16ea56d62b82d30a28e28fecf9da5df90e83c61e8201f02d72962f02d7b1a8105ccc70cbc02c5f0d682c622418410be2dafb8f788402e516d6782cf8a28a8c911e765aa6c3b0d831fbef66ceb04ab3c6fa5161bb49d219c7bb";
static Q qslice(const char *hx, int e, int from, int len, int P) {   /* 비트 [from, from + len) 만 — 값 = 그 정수 × 2^(e − from − len) */
    uint32_t A[9] = {0};
    for (int i = 0; i < len; i++) {
        int b = from + i, hd = hx[b / 4]; int v = hd <= '9' ? hd - '0' : hd - 'a' + 10;
        if (v >> (3 - b % 4) & 1) { int p = len - 1 - i; A[p / 32] |= 1u << (p % 32); }
    }
    int st = 0; if (P < len) { for (int i = from + len; i < 768; i++) { int hd = hx[i / 4]; int v = hd <= '9' ? hd - '0' : hd - 'a' + 10; if (v >> (3 - i % 4) & 1) { st = 1; break; } } }
    return qmake(0, A, 9, (long)e - from - len, st, P);
}
typedef struct { Q full, p1, p2, p3; } QC;
static QC CPIO2, CLN2, CLN10; static int QCON;
static void qcon(void) {
    if (QCON) return;
    const char *H[3] = {HX_PIO2, HX_LN2, HX_LN10}; int E[3] = {1, 0, 2}; QC *C[3] = {&CPIO2, &CLN2, &CLN10};
    for (int i = 0; i < 3; i++) {
        C[i]->full = qslice(H[i], E[i], 0, 280, QW);
        C[i]->p1 = qslice(H[i], E[i], 0, 200, 200);   /* 200 비트씩 → k < 2^56 이면 k · p1 · k · p2 가 정확 */
        C[i]->p2 = qslice(H[i], E[i], 200, 200, 200);
        C[i]->p3 = qslice(H[i], E[i], 400, 280, QW);
    }
    QCON = 1;
}
Q q_pi(void) { qcon(); Q p = CPIO2.full; p.e++; return qround(p, QP); }

static Q qsc(Q a, long k) { if (a.c == QF) { long e = (long)a.e + k; if (e > QEMAX) return qinf(a.s); if (e < QEMIN) return qz(a.s); a.e = (int32_t)e; } return a; }   /* × 2^k */
static Q qredc(Q x, const QC *c, Q k) {   /* x − k · c (세 조각 · k 는 정수) */
    Q r = qaddp(x, qmulp(k, c->p1, QW), 1, QW);
    r = qaddp(r, qmulp(k, c->p2, QW), 1, QW);
    return qaddp(r, qmulp(k, c->p3, QW), 1, QW);
}
static Q qexpW(Q x) {
    if (x.c == QN) return x;
    if (x.c == QI) return x.s ? qz(0) : x;
    if (x.c == QZ) return q_d(1);
    double xd = q_tod(x);
    if (xd > 181710) return qinf(0);
    if (xd < -181710) return qz(0);
    qcon();
    Q k = q_d(nearbyint(xd / 0.69314718055994530942));
    Q r = qredc(x, &CLN2, k);
    r = qsc(r, -12);
    /* u = e^r − 1 = r + r²/2! + … · 그다음 (1 + u)² = 1 + (2u + u²) 를 12 번 */
    Q u = r, t = r;
    for (int n = 2; n < 80; n++) {
        t = qdivp(qmulp(t, r, QW), q_d(n), QW);
        if (t.c == QZ || (long)t.e < (long)u.e - 270) break;
        u = qaddp(u, t, 0, QW);
    }
    for (int i = 0; i < 12; i++) u = qaddp(qsc(u, 1), qmulp(u, u, QW), 0, QW);
    Q y = qaddp(q_d(1), u, 0, QW);
    return qsc(y, (long)q_tod(k));
}
static Q qlnW(Q x) {
    if (x.c == QN || x.s) return x.c == QZ ? qinf(1) : qnan();
    if (x.c == QZ) return qinf(1);
    if (x.c == QI) return x;
    qcon();
    long E = x.e; Q m = x; m.e = 0;   /* m ∈ [0.5, 1) */
    if (m.w[7] < 0xB504F334u) { m.e = 1; E -= 1; }   /* m ∈ [√½, √2) */
    Q one = q_d(1);
    Q z = qdivp(qaddp(m, one, 1, QW), qaddp(m, one, 0, QW), QW);
    Q s = z;
    if (z.c != QZ) {
        Q z2 = qmulp(z, z, QW), p = z;
        for (int n = 3; n < 400; n += 2) {
            p = qmulp(p, z2, QW); Q t = qdivp(p, q_d(n), QW);
            if (t.c == QZ || (long)t.e < (long)s.e - 270) break;
            s = qaddp(s, t, 0, QW);
        }
    }
    s = qsc(s, 1);
    if (E == 0) return s;
    Q Ek = q_d((double)E);
    Q r = qaddp(qmulp(Ek, CLN2.p1, QW), qmulp(Ek, CLN2.p2, QW), 0, QW);
    r = qaddp(r, qmulp(Ek, CLN2.p3, QW), 0, QW);
    return qaddp(r, s, 0, QW);
}
static Q qsinS(Q r) {   /* |r| ≤ π/4 */
    if (r.c == QZ) return r;
    Q r2 = qmulp(r, r, QW), t = r, s = r;
    for (int n = 2; n < 200; n += 2) {
        t = qdivp(qmulp(t, r2, QW), q_d((double)n * (n + 1)), QW); t.s ^= 1;
        if (t.c == QZ || (long)t.e < (long)s.e - 270) break;
        s = qaddp(s, t, 0, QW);
    }
    return s;
}
static Q qcosS(Q r) {
    Q r2 = qmulp(r, r, QW), t = q_d(1), s = t;
    if (r.c == QZ) return s;
    for (int n = 1; n < 200; n += 2) {
        t = qdivp(qmulp(t, r2, QW), q_d((double)n * (n + 1)), QW); t.s ^= 1;
        if (t.c == QZ || (long)t.e < (long)s.e - 270) break;
        s = qaddp(s, t, 0, QW);
    }
    return s;
}
/* 큰 라디안 각도 줄이기 (Payne–Hanek): |x| = W · 2^e2 (W 256 비트 정수) 에서 x · (2/π) 의 정수 부분 mod 4 와 소수 부분.
   2/π 의 2^-(e2-2) 보다 높은 자리는 W · 2^e2 와 곱하면 4 의 배수라 버리고, 그 아래 1024 비트만 곱함 (Q2PI 표).
   소수 부분이 ½ 이상이면 1 을 빼 [-½, ½) 로 · r = f · π/2 (|r| ≤ π/4) · *qd = 사분면 */
static Q qredPH(Q x, int *qd) {
    enum { L = 1024, NC = L / 32 };
    long e2 = (long)x.e - 256, i0 = e2 - 3;
    uint32_t C[NC], P[NC + 8];
    memset(C, 0, sizeof C); memset(P, 0, sizeof P);
    for (int p = 0; p < L; p++) {   /* C 의 p 번째 비트 = 2/π 의 2^-(i0 + L - p) 자리 */
        long i = i0 + L - p;
        if (i < 1 || i > (long)Q2PI_N * 32) continue;
        if (Q2PI[(i - 1) / 32] >> (31 - (i - 1) % 32) & 1) C[p / 32] |= 1u << (p % 32);
    }
    for (int a = 0; a < 8; a++) {   /* P = W × C */
        uint64_t cy = 0;
        for (int b = 0; b < NC; b++) {
            uint64_t t = (uint64_t)x.w[a] * C[b] + P[a + b] + cy;
            P[a + b] = (uint32_t)t; cy = t >> 32;
        }
        for (int k = a + NC; cy && k < NC + 8; k++) { uint64_t t = (uint64_t)P[k] + cy; P[k] = (uint32_t)t; cy = t >> 32; }
    }
    /* x · (2/π) = P × 2^(3 − L) → 정수 부분 = P >> (L − 3) · 소수 = 아래 L − 3 비트 */
    int q = getbit(P, NC + 8, L - 3) | getbit(P, NC + 8, L - 2) << 1;
    uint32_t F[NC]; memcpy(F, P, sizeof F);
    F[NC - 1] &= (1u << ((L - 3) % 32)) - 1;   /* L − 3 = 1021 → 위 3 비트를 지움 */
    int neg = 0;
    if (getbit(F, NC, L - 4)) {   /* ½ 이상 → 1 − f (음수) · 사분면 +1 */
        uint32_t one[NC]; memset(one, 0, sizeof one); one[(L - 3) / 32] |= 1u << ((L - 3) % 32);
        uint64_t bw = 0;
        for (int k = 0; k < NC; k++) { uint64_t t = (uint64_t)one[k] - F[k] - bw; F[k] = (uint32_t)t; bw = (t >> 32) & 1; }
        neg = 1; q = (q + 1) & 3;
    }
    Q f = qmake(neg, F, NC, 3 - L, 0, QW);
    Q r = qmulp(f, CPIO2.full, QW);
    if (x.s) { if (r.c != QZ) r.s ^= 1; q = (4 - q) & 3; }
    *qd = q;
    return r;
}
static void qsincosW(Q x, int deg, Q *sn, Q *cs) {   /* deg = 1: x 는 도 */
    if (x.c != QF && x.c != QZ) { *sn = *cs = qnan(); return; }
    qcon();
    Q k, r; int qd;
    if (deg) {
        Q n90 = q_d(90);
        if (x.c == QF && x.e > 40) x = q_fmod(x, q_d(360));   /* 큰 각은 360 으로 정확히 나눈 나머지 */
        k = q_round(qdivp(x, n90, QW));
        r = qaddp(x, qmulp(k, n90, QW), 1, QW);   /* 도 단위로 정확히 */
        Q pi180 = qdivp(CPIO2.full, n90, QW);
        r = qmulp(r, pi180, QW);
    } else if (x.c == QF && x.e > 48) {   /* |x| ≥ 2^48: 2/π 표로 정확히 */
        r = qredPH(x, &qd); k = q_d(qd);
    } else {
        double xd = q_tod(x);
        k = q_d(nearbyint(xd * 0.63661977236758134308));   /* |k| < 2^48 → k · p1 · k · p2 가 정확 */
        r = qredc(x, &CPIO2, k);
    }
    Q m4 = q_fmod(k, q_d(4)); qd = (int)q_tod(m4); if (qd < 0) qd += 4;
    Q s = qsinS(r), c = qcosS(r);
    switch (qd) {
    case 0: *sn = s; *cs = c; break;
    case 1: *sn = c; *cs = q_neg(s); break;
    case 2: *sn = q_neg(s); *cs = q_neg(c); break;
    default: *sn = q_neg(c); *cs = s; break;
    }
}
static Q qatanW(Q x) {
    if (x.c == QN) return x;
    qcon();
    if (x.c == QI) { Q h = CPIO2.full; h.s = x.s; return h; }
    if (x.c == QZ) return x;
    int neg = x.s; x.s = 0; int inv = 0;
    Q one = q_d(1);
    if (q_cmp(x, one) > 0) { x = qdivp(one, x, QW); inv = 1; }
    for (int i = 0; i < 3; i++) x = qdivp(x, qaddp(one, qsqrtp(qaddp(one, qmulp(x, x, QW), 0, QW), QW), 0, QW), QW);
    Q x2 = qmulp(x, x, QW), p = x, s = x;
    for (int n = 3; n < 400; n += 2) {
        p = qmulp(p, x2, QW); p.s ^= 1; Q t = qdivp(p, q_d(n), QW);
        if (t.c == QZ || (long)t.e < (long)s.e - 270) break;
        s = qaddp(s, t, 0, QW);
    }
    s = qsc(s, 3);
    if (inv) s = qaddp(CPIO2.full, s, 1, QW);
    s.s = (uint8_t)neg; return s;
}
static Q qatan2W(Q y, Q x) {
    qcon();
    if (y.c == QN || x.c == QN) return qnan();
    if (x.c == QZ) { if (y.c == QZ) return qz(0); Q h = CPIO2.full; h.s = y.s; return h; }
    Q a = qatanW(qdivp(y, x, QW));
    if (!x.s) return a;
    Q pi = qsc(CPIO2.full, 1);
    return y.s ? qaddp(a, pi, 1, QW) : qaddp(a, pi, 0, QW);
}
static Q qpowW(Q x, Q y) {
    if (y.c == QZ) return q_d(1);
    if (x.c == QN || y.c == QN) return qnan();
    if (q_isint(y) && fabs(q_tod(y)) < 2147483648.0) {
        long n = (long)q_tod(y); int neg = n < 0; if (neg) n = -n;
        Q r = q_d(1), p = x;
        while (n) { if (n & 1) r = qmulp(r, p, QW); n >>= 1; if (n) p = qmulp(p, p, QW); }
        return neg ? qdivp(q_d(1), r, QW) : r;
    }
    if (x.c == QZ) return y.s ? qinf(0) : qz(0);
    if (x.s) return qnan();
    return qexpW(qmulp(y, qlnW(x), QW));
}

Q q_exp(Q x) { return qround(qexpW(x), QP); }
Q q_ln(Q x) { return qround(qlnW(x), QP); }
Q q_log10(Q x) { qcon(); return qround(qdivp(qlnW(x), CLN10.full, QW), QP); }
Q q_sin(Q x, int deg) { Q s, c; qsincosW(x, deg, &s, &c); return qround(s, QP); }
Q q_cos(Q x, int deg) { Q s, c; qsincosW(x, deg, &s, &c); return qround(c, QP); }
Q q_tan(Q x, int deg) { Q s, c; qsincosW(x, deg, &s, &c); return qround(qdivp(s, c, QW), QP); }
static Q qtodeg(Q r, int deg) { if (!deg) return r; qcon(); return qdivp(qmulp(r, q_d(90), QW), CPIO2.full, QW); }
Q q_atan(Q x, int deg) { return qround(qtodeg(qatanW(x), deg), QP); }
Q q_atan2(Q y, Q x, int deg) { return qround(qtodeg(qatan2W(y, x), deg), QP); }
static Q q1mx2(Q x) { Q one = q_d(1); return qmulp(qaddp(one, x, 1, QW), qaddp(one, x, 0, QW), QW); }   /* (1 − x)(1 + x) */
Q q_asin(Q x, int deg) { if (q_cmp(q_abs(x), q_d(1)) > 0) return qnan(); return qround(qtodeg(qatan2W(x, qsqrtp(q1mx2(x), QW)), deg), QP); }
Q q_acos(Q x, int deg) { if (q_cmp(q_abs(x), q_d(1)) > 0) return qnan(); return qround(qtodeg(qatan2W(qsqrtp(q1mx2(x), QW), x), deg), QP); }
Q q_pow(Q x, Q y) { return qround(qpowW(x, y), QP); }
Q q_rt(Q x, Q n) {   /* n 제곱근 · 음수의 홀수 제곱근은 실수 */
    if (x.c == QN || n.c == QN || n.c == QZ) return qnan();
    int ni = q_isint(n); double nd = q_tod(n);
    int odd = ni && fabs(nd) < 1e15 && fmod(fabs(nd), 2) == 1;
    if (x.s && x.c != QZ) { if (!odd) return qnan(); return q_neg(q_rt(q_neg(x), n)); }
    if (x.c == QZ) return nd > 0 ? x : qinf(0);
    Q y = qexpW(qdivp(qlnW(x), n, QW));
    if (ni && nd >= 2 && nd <= 4096) {   /* 뉴턴 한 번: y = ((n − 1) y + x / y^(n−1)) / n — 거듭제곱 수는 정확히 */
        long k = (long)nd; Q p = qpowW(y, q_d((double)(k - 1)));
        y = qdivp(qaddp(qmulp(q_d((double)(k - 1)), y, QW), qdivp(x, p, QW), 0, QW), n, QW);
    }
    return qround(y, QP);
}

/* ---------- 쌍곡선 · 감마 · 오차 함수 (0.11.1) ---------- */
static Q qsinhS(Q x) {   /* 테일러 (|x| ≤ ½) */
    Q x2 = qmulp(x, x, QW), t = x, s = x;
    for (int n = 2; n < 200; n += 2) { t = qdivp(qmulp(t, x2, QW), q_d((double)n * (n + 1)), QW); if (t.c == QZ || (long)t.e < (long)s.e - 270) break; s = qaddp(s, t, 0, QW); }
    return s;
}
static int qsmall(Q x, int e) { return x.c == QZ || (x.c == QF && x.e <= e); }   /* |x| < 2^e */
Q q_sinh(Q x) {
    if (x.c == QN || x.c == QI || x.c == QZ) return x;
    if (qsmall(x, -1)) return qround(qsinhS(x), QP);
    Q e = qexpW(x); return qround(qsc(qaddp(e, qdivp(q_d(1), e, QW), 1, QW), -1), QP);
}
Q q_cosh(Q x) { if (x.c == QN) return x; if (x.c == QI) return q_abs(x); Q e = qexpW(q_abs(x)); if (e.c == QI) return e; return qround(qsc(qaddp(e, qdivp(q_d(1), e, QW), 0, QW), -1), QP); }
Q q_tanh(Q x) {
    if (x.c == QN || x.c == QZ) return x;
    if (qsmall(x, -1)) { Q s = qsinhS(x); return qround(qdivp(s, qsqrtp(qaddp(q_d(1), qmulp(s, s, QW), 0, QW), QW), QW), QP); }
    int neg = x.s; x.s = 0; Q r = q_d(1);
    if (x.c == QF && q_tod(x) < 200) r = qaddp(r, qdivp(q_d(2), qaddp(qexpW(qsc(x, 1)), r, 0, QW), QW), 1, QW);
    r.s = (uint8_t)neg; return qround(r, QP);
}
static Q qatanhW(Q x) {   /* |x| < 1 */
    if (x.c == QZ) return x;
    if (qsmall(x, -2)) { Q x2 = qmulp(x, x, QW), p = x, s = x; for (int n = 3; n < 400; n += 2) { p = qmulp(p, x2, QW); Q t = qdivp(p, q_d(n), QW); if (t.c == QZ || (long)t.e < (long)s.e - 270) break; s = qaddp(s, t, 0, QW); } return s; }
    Q one = q_d(1); return qsc(qlnW(qdivp(qaddp(one, x, 0, QW), qaddp(one, x, 1, QW), QW)), -1);
}
Q q_atanh(Q x) { if (x.c == QN) return x; int c = q_cmp(q_abs(x), q_d(1)); if (c > 0) return qnan(); if (c == 0) return qinf(x.s); return qround(qatanhW(x), QP); }
static Q qasinhW(Q x) {
    if (x.c != QF) return x;
    int neg = x.s; x.s = 0; Q h = qsqrtp(qaddp(q_d(1), qmulp(x, x, QW), 0, QW), QW);
    Q r = qsmall(x, -2) ? qatanhW(qdivp(x, h, QW)) : qlnW(qaddp(x, h, 0, QW)); r.s = (uint8_t)neg; return r;
}
Q q_asinh(Q x) { return qround(qasinhW(x), QP); }
Q q_acosh(Q x) { if (x.c == QN || q_cmp(x, q_d(1)) < 0) return qnan(); if (x.c == QI) return x; return qround(qsc(qasinhW(qsqrtp(qsc(qaddp(x, q_d(1), 1, QW), -1), QW)), 1), QP); }
Q q_ln1p(Q x) {   /* ln(1 + x) — x 가 작아도 자릿수를 잃지 않음 */
    if (x.c == QN || x.c == QZ) return x; Q one = q_d(1);
    if (qsmall(x, -2)) return qround(qsc(qatanhW(qdivp(x, qaddp(q_d(2), x, 0, QW), QW)), 1), QP);
    return qround(qlnW(qaddp(one, x, 0, QW)), QP);
}
/* 베르누이 수 B2 … B80 — 탄젠트 수 (Brent · Harvey: 더하기와 작은 곱만 → 자릿수를 잃지 않음) */
#define NBER 40
static Q BERN[NBER + 1]; static int BERN_OK;
static void qbern(void) {
    if (BERN_OK) return;
    Q T[NBER + 1]; T[1] = q_d(1);
    for (int k = 2; k <= NBER; k++) T[k] = qmulp(q_d(k - 1), T[k - 1], QW);
    for (int k = 2; k <= NBER; k++) for (int j = k; j <= NBER; j++) T[j] = qaddp(qmulp(q_d(j - k), T[j - 1], QW), qmulp(q_d(j - k + 2), T[j], QW), 0, QW);
    for (int n = 1; n <= NBER; n++) { Q p = qsc(q_d(1), 2 * n); BERN[n] = qdivp(qmulp(q_d(2 * n), T[n], QW), qmulp(p, qaddp(p, q_d(1), 1, QW), QW), QW); if (!(n & 1)) BERN[n].s ^= 1; }
    BERN_OK = 1;
}
Q q_bern(int k) { qbern(); return k >= 1 && k <= NBER ? qround(BERN[k], QP) : qnan(); }   /* B_{2k} */
static Q qlgamS(Q x) {   /* 스털링 (x ≥ 60) */
    qbern(); Q pi2 = qsc(CPIO2.full, 2), lx = qlnW(x);
    Q s = qaddp(qmulp(qaddp(x, q_d(0.5), 1, QW), lx, QW), x, 1, QW); s = qaddp(s, qsc(qlnW(pi2), -1), 0, QW);
    Q x2 = qmulp(x, x, QW), p = x;
    for (int n = 1; n <= NBER; n++) { Q t = qdivp(BERN[n], qmulp(q_d((double)(2 * n) * (2 * n - 1)), p, QW), QW); if (t.c == QZ || (long)t.e < (long)s.e - 275) break; s = qaddp(s, t, 0, QW); p = qmulp(p, x2, QW); }
    return s;
}
static Q qsinpi(Q x) {   /* sin(πx) — 가까운 정수를 정확히 뺀 뒤 */
    Q k = q_round(x), f = qaddp(x, k, 1, QW), s, c; qsincosW(qmulp(f, qsc(CPIO2.full, 1), QW), 0, &s, &c);
    if (q_fmod(k, q_d(2)).c != QZ) s.s ^= 1; return s;
}
static Q qlgamW(Q x, Q *P) {   /* x > 0: lnΓ(x + N) · *P = x(x+1)…(x+N−1) */
    *P = q_d(1); qcon(); while (q_cmp(x, q_d(60)) < 0) { *P = qmulp(*P, x, QW); x = qaddp(x, q_d(1), 0, QW); }
    return qlgamS(x);
}
Q q_gamma(Q x) {
    if (x.c == QN) return x; if (x.c == QI) return x.s ? qnan() : x; if (x.c == QZ) return qnan();
    qcon();
    if (q_isint(x)) { if (x.s) return qnan(); double d = q_tod(x); if (d <= 1000) { Q r = q_d(1); for (int i = 2; i < (int)d; i++) r = qmulp(r, q_d(i), QW); return qround(r, QP); } }
    if (q_cmp(x, q_d(0.5)) < 0) {
        if (x.s && q_tod(x) < -30000) return qz(0);
        Q P, l = qlgamW(qaddp(q_d(1), x, 1, QW), &P), g = qdivp(qexpW(l), P, QW);
        return qround(qdivp(qsc(CPIO2.full, 1), qmulp(qsinpi(x), g, QW), QW), QP);
    }
    if (q_tod(x) > 30000) return qinf(0);
    Q P, l = qlgamW(x, &P); return qround(qdivp(qexpW(l), P, QW), QP);
}
Q q_lgamma(Q x) {   /* ln|Γ(x)| */
    if (x.c == QN) return x; if (x.c == QI) return x.s ? qnan() : x; if (x.c == QZ || (x.s && q_isint(x))) return qnan();
    qcon(); Q P;
    if (q_cmp(x, q_d(0.5)) < 0) { Q l = qlgamW(qaddp(q_d(1), x, 1, QW), &P); l = qaddp(l, qlnW(P), 1, QW); Q sp = qsinpi(x); sp.s = 0; return qround(qaddp(qlnW(qdivp(qsc(CPIO2.full, 1), sp, QW)), l, 1, QW), QP); }
    if (q_isint(x) && q_tod(x) <= 2) return qz(0);
    Q l = qlgamW(x, &P); return qround(qaddp(l, qlnW(P), 1, QW), QP);
}
Q q_polygamma(int m, Q x) {   /* ψ⁽ᵐ⁾(x) (m = 0 디감마) — 60 이상으로 옮긴 뒤 점근 급수 */
    if (x.c != QF || m < 0 || m > 20 || (x.s && (q_isint(x) || q_tod(x) < -20000))) return qnan();
    qcon(); qbern(); Q one = q_d(1), s = qz(0), mf = one; for (int i = 2; i <= m; i++) mf = qmulp(mf, q_d(i), QW);
    double lim = 60 + 2 * m;
    while (q_tod(x) < lim) { Q p = x; for (int i = 0; i < m; i++) p = qmulp(p, x, QW); s = qaddp(s, qdivp(one, p, QW), 0, QW); x = qaddp(x, one, 0, QW); }
    s = qmulp(s, mf, QW);   /* m! Σ 1/(x+i)^(m+1) */
    Q x2 = qmulp(x, x, QW), a;
    if (m == 0) {
        a = qaddp(qlnW(x), qdivp(q_d(0.5), x, QW), 1, QW); Q p = x2;
        for (int k = 1; k <= NBER; k++) { a = qaddp(a, qdivp(BERN[k], qmulp(q_d(2 * k), p, QW), QW), 1, QW); p = qmulp(p, x2, QW); }
        return qround(qaddp(a, s, 1, QW), QP);
    }
    Q xm = one; for (int i = 0; i < m; i++) xm = qmulp(xm, x, QW);
    a = qaddp(qdivp(qdivp(mf, q_d(m), QW), xm, QW), qdivp(mf, qmulp(q_d(2), qmulp(xm, x, QW), QW), QW), 0, QW);
    Q c = one, p = qmulp(xm, x2, QW); for (int i = 3; i <= m + 1; i++) c = qmulp(c, q_d(i), QW);   /* (2k+m−1)!/(2k)! · k = 1: (m+1)!/2 */
    for (int k = 1; k <= NBER; k++) { a = qaddp(a, qdivp(qmulp(BERN[k], c, QW), p, QW), 0, QW); c = qdivp(qmulp(c, q_d((double)(2 * k + m) * (2 * k + m + 1)), QW), q_d((double)(2 * k + 1) * (2 * k + 2)), QW); p = qmulp(p, x2, QW); }
    a = qaddp(a, s, 0, QW); if (!(m & 1)) a.s ^= 1; return qround(a, QP);
}
static Q qrtpi(void) { qcon(); return qsqrtp(qsc(CPIO2.full, 1), QW); }
static Q qerfS(Q x) {   /* 2/√π · e^(−x²) Σ 2ⁿ x^(2n+1) / (2n+1)!! — 모두 같은 부호 */
    Q x2 = qmulp(x, x, QW), t = x, s = x;
    for (int n = 1; n < 3000; n++) { t = qdivp(qmulp(t, qsc(x2, 1), QW), q_d(2 * n + 1), QW); if (t.c == QZ || (long)t.e < (long)s.e - 270) break; s = qaddp(s, t, 0, QW); }
    Q m = x2; m.s ^= 1; return qdivp(qsc(qmulp(s, qexpW(m), QW), 1), qrtpi(), QW);
}
static Q qerfcF(Q x) {   /* 연분수 (x ≥ 2) */
    double xd = q_tod(x); if (xd > 430) return qz(0);
    int n = (int)(3800 / (xd * xd) + 1600 / xd) + 30; Q t = x;
    for (int k = n; k >= 1; k--) t = qaddp(x, qdivp(q_d(k * 0.5), t, QW), 0, QW);
    Q m = qmulp(x, x, QW); m.s ^= 1; return qdivp(qexpW(m), qmulp(t, qrtpi(), QW), QW);
}
Q q_erf(Q x) {
    if (x.c == QN || x.c == QZ) return x; int neg = x.s; x.s = 0; Q r;
    if (x.c == QI) r = q_d(1); else if (q_tod(x) < 3) r = qerfS(x); else r = qaddp(q_d(1), qerfcF(x), 1, QW);
    r.s = (uint8_t)neg; return qround(r, QP);
}
Q q_erfc(Q x) {
    if (x.c == QN) return x; if (x.c == QI) return x.s ? q_d(2) : qz(0);
    if (!x.s && q_tod(x) >= 2) return qround(qerfcF(x), QP);
    if (x.s && q_tod(x) < -3) { x.s = 0; return qround(qaddp(q_d(2), qerfcF(x), 1, QW), QP); }
    return qround(x.c == QZ ? q_d(1) : qaddp(q_d(1), qerfS(x), 1, QW), QP);
}

/* ---------- 10 진 글자 ---------- */
static Q qpow10W(long n) {   /* 10^n (n ≥ 0) */
    Q r = q_d(1), p = q_d(10);
    while (n) { if (n & 1) r = qmulp(r, p, QW); n >>= 1; if (n) p = qmulp(p, p, QW); }
    return r;
}
Q q_parse(const char *s, int *ok) {
    const char *p = s; int neg = 0; *ok = 0;
    while (*p == ' ') p++;
    if (*p == '-' || *p == '+') { neg = *p == '-'; p++; }
    if (!strncmp(p, "inf", 3)) { *ok = 1; return qinf(neg); }
    if (!strncmp(p, "nan", 3)) { *ok = 1; return qnan(); }
    uint32_t A[120] = {0}; int n = 1, nd = 0, st = 0; long e10 = 0; int any = 0, dot = 0;
    for (;; p++) {
        if (*p == '.') { if (dot) break; dot = 1; continue; }
        if (*p == '_') continue;
        if (*p < '0' || *p > '9') break;
        any = 1; int d = *p - '0';
        if (nd >= 1000) { if (d) st = 1; if (!dot) e10++; continue; }
        if (dot) e10--;
        if (d || nd) nd++;
        uint64_t c = (uint64_t)d;
        for (int i = 0; i < n; i++) { uint64_t t = (uint64_t)A[i] * 10 + c; A[i] = (uint32_t)t; c = t >> 32; }
        if (c && n < 120) A[n++] = (uint32_t)c;
    }
    if (!any) return qz(0);
    if (*p == 'e' || *p == 'E') {
        const char *q = p + 1; int en = 0; if (*q == '-' || *q == '+') { en = *q == '-'; q++; }
        if (*q >= '0' && *q <= '9') { long x = 0; while (*q >= '0' && *q <= '9') { if (x < 100000000) x = x * 10 + (*q - '0'); q++; } e10 += en ? -x : x; p = q; }
    }
    while (*p == ' ') p++;
    if (*p) return qz(0);
    *ok = 1;
    Q m = qmake(neg, A, n, 0, st, QW);
    if (m.c == QZ) return m;
    if (e10 > 80000) return qinf(neg);
    if (e10 < -80000) return qz(neg);
    Q r = e10 >= 0 ? qmulp(m, qpow10W(e10), QW) : qdivp(m, qpow10W(-e10), QW);
    return qround(r, QP);
}
static int bigdiv10(uint32_t *a, int n) { uint64_t r = 0; for (int i = n - 1; i >= 0; i--) { uint64_t t = r << 32 | a[i]; a[i] = (uint32_t)(t / 10); r = t % 10; } return (int)r; }
static int bigcmp(const uint32_t *a, const uint32_t *b, int n) { for (int i = n - 1; i >= 0; i--) if (a[i] != b[i]) return a[i] > b[i] ? 1 : -1; return 0; }
static void bigp10(uint32_t *a, int n, int k) { memset(a, 0, sizeof(uint32_t) * (size_t)n); a[0] = 1; for (int j = 0; j < k; j++) { uint64_t c = 0; for (int i = 0; i < n; i++) { uint64_t t = (uint64_t)a[i] * 10 + c; a[i] = (uint32_t)t; c = t >> 32; } } }
char *q_fmt(Q a, int digits) {   /* 유효 숫자 digits 개 (끝의 0 은 뺌) */
    if (a.c == QN) return jb_strdup("nan");
    if (a.c == QI) return jb_strdup(a.s ? "-inf" : "inf");
    if (a.c == QZ) return jb_strdup("0");
    if (digits < 1) digits = 1; if (digits > 72) digits = 72;
    Q x = a; x.s = 0;
    double f = ((double)x.w[7] * 4294967296.0 + x.w[6]) / 18446744073709551616.0;
    long X = (long)floor(log10(f) + x.e * 0.30102999566398119521);
    uint32_t I[9], lo[9], hi[9];
    bigp10(lo, 9, digits - 1); bigp10(hi, 9, digits);
    for (int tries = 0; tries < 4; tries++) {
        long p = digits - 1 - X;
        Q T = p >= 0 ? qmulp(x, qpow10W(p), QW) : qdivp(x, qpow10W(-p), QW);
        memset(I, 0, sizeof I);
        if (T.c == QF && T.e > 0 && T.e <= 288) {   /* I = T 를 반올림한 정수 */
            long sh = 256 - T.e;
            uint32_t W[9] = {0}; for (int i = 0; i < 8; i++) W[i] = T.w[i];
            int rb = sh >= 1 ? getbit(W, 9, sh - 1) : 0;
            if (sh >= 0) { long ws = sh / 32; int bs = (int)(sh % 32); for (int i = 0; i < 9; i++) { long j = i + ws; uint32_t l = j < 9 ? W[j] : 0, h = j + 1 < 9 ? W[j + 1] : 0; I[i] = bs ? (l >> bs) | (h << (32 - bs)) : l; } }
            else { long ls = -sh; for (int i = 8; i >= 0; i--) { long j = i - ls / 32; int bs = (int)(ls % 32); uint32_t c = j >= 0 ? W[j] : 0, l = j - 1 >= 0 ? W[j - 1] : 0; I[i] = bs ? (c << bs) | (l >> (32 - bs)) : c; } }
            if (rb) { for (int i = 0; i < 9; i++) if (++I[i]) break; }
        }
        if (bigcmp(I, hi, 9) >= 0) { X++; continue; }
        if (bigcmp(I, lo, 9) < 0) { X--; continue; }
        break;
    }
    char d[80]; for (int i = digits - 1; i >= 0; i--) d[i] = (char)('0' + bigdiv10(I, 9)); d[digits] = 0;
    int nd = digits; while (nd > 1 && d[nd - 1] == '0') nd--; d[nd] = 0;
    char out[200]; char *o = out; if (a.s) *o++ = '-';
    if (X >= -7 && X < 72) {
        if (X < 0) { *o++ = '0'; *o++ = '.'; for (long i = 0; i < -X - 1; i++) *o++ = '0'; memcpy(o, d, (size_t)nd); o += nd; }
        else {
            for (long i = 0; i <= X; i++) *o++ = i < nd ? d[i] : '0';
            if (nd > X + 1) { *o++ = '.'; memcpy(o, d + X + 1, (size_t)(nd - X - 1)); o += nd - X - 1; }
        }
        *o = 0;
    } else {
        *o++ = d[0]; if (nd > 1) { *o++ = '.'; memcpy(o, d + 1, (size_t)(nd - 1)); o += nd - 1; }
        snprintf(o, 40, "e%c%s%ld", X < 0 ? '-' : '+', labs(X) < 10 ? "0" : "", labs(X));
    }
    return jb_strdup(out);
}

/* ---------- binary256 32 바이트 (큰 쪽 먼저 · data 의 float 8 바이트와 같은 차례) ---------- */
void q_to256(Q a, unsigned char *b) {
    uint32_t W[8] = {0};
    if (a.c == QF) {
        Q r = qround(a, QP);
        if (r.c == QF) {
            for (int i = 0; i < 236; i++) { int src = i + 19; if (r.w[src / 32] >> (src % 32) & 1) W[i / 32] |= 1u << (i % 32); }
            uint32_t E = (uint32_t)(r.e - 1 + 262143);
            for (int i = 0; i < 19; i++) if (E >> i & 1) { int p = 236 + i; W[p / 32] |= 1u << (p % 32); }
        } else a = r;
    }
    if (a.c == QI || a.c == QN) { for (int i = 236; i < 255; i++) W[i / 32] |= 1u << (i % 32); if (a.c == QN) W[0] |= 1; }
    if (a.s && a.c != QN) W[7] |= 0x80000000u;
    for (int i = 0; i < 32; i++) b[31 - i] = (unsigned char)(W[i / 4] >> (8 * (i % 4)));
}
Q q_from256(const unsigned char *b) {
    uint32_t W[8] = {0}; for (int i = 0; i < 32; i++) W[i / 4] |= (uint32_t)b[31 - i] << (8 * (i % 4));
    int s = W[7] >> 31; uint32_t E = 0;
    for (int i = 0; i < 19; i++) { int p = 236 + i; if (W[p / 32] >> (p % 32) & 1) E |= 1u << i; }
    int fz = !anybelow(W, 8, 236);
    if (E == 0x7FFFF) return fz ? qinf(s) : qnan();
    if (E == 0) { if (fz) return qz(s); return qz(s); }   /* 서브노멀은 0 으로 */
    Q r; memset(&r, 0, sizeof r); r.s = (uint8_t)s; r.c = QF;
    for (int i = 0; i < 236; i++) if (W[i / 32] >> (i % 32) & 1) { int d = i + 19; r.w[d / 32] |= 1u << (d % 32); }
    r.w[7] |= 0x80000000u; r.e = (int32_t)((long)E - 262143 + 1);
    return r;
}
