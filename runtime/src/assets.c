/* Terra 내장 에셋 — "terra/<이름>.png" 을 프로젝트 파일처럼 씀 (프로젝트에 같은 이름의 파일이 있으면 그것이 먼저)
 *   지형: grass · dirt · mud · sand · rock · snow · gravel · forest (낙엽 덮인 숲 바닥)  — 1024 × 1024 (가까이서
 *     흐리지 않게) · 이음매 없음 · 나머지 256
 *   나무: bark · birchbark (줄기 · 가로로 이음매 없음) · leaves · birchleaves · needles (잎 묶음 · 투명 바탕)
 *   풀: blade (풀잎 묶음 · 투명 바탕)
 * 그림은 처음 찾을 때 만들어 PNG 로 메모리에 둠 (파일 없음 · EXE · HTML 같음) */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "jb.h"

extern unsigned char *stbi_write_png_to_mem(const unsigned char *pixels, int stride_bytes, int x, int y, int n,
                                            int *out_len);
void proj_put(const char *path, const unsigned char *data, size_t len);

static int N = 256;
static double SC = 1; /* 그림 크기 · SC = N / 256 (크기 · 개수를 같은 모양으로 늘림) */

typedef struct {
    float r, g, b;
} C3;

static unsigned hsh(unsigned x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

static unsigned RS;

static double rnd(void) {
    RS ^= RS << 13;
    RS ^= RS >> 17;
    RS ^= RS << 5;
    return (RS & 0xffffff) / 16777216.0;
}

/* 이음매 없는 값 잡음 (0 ~ 1) · f0 = 처음 격자 수 · oct 겹 */
static void vnoise(float *out, unsigned seed, int f0, int oct, double pers) {
    /* 큰 그림은 잔 겹을 더 (같은 무늬 + 고운 결) */
    memset(out, 0, sizeof(float) * N * N);
    double amp = 1, tot = 0;
    oct += (int)(log2(SC) + 0.5);
    for (int o = 0; o < oct; o++) {
        int f = f0 << o;
        if (f > N) break;
        double k = (double)N / f;
        /* 격자 값 · 칸 안 위치를 먼저 (1024 그림에서 해시를 화소마다 부르지 않음 · 결과 같음) */
        double *Gt = malloc(sizeof(double) * f * f), *TX = malloc(sizeof(double) * N);
        int *X0 = malloc(sizeof(int) * N);
        for (int j = 0; j < f; j++)
            for (int i = 0; i < f; i++)
                Gt[j * f + i] =
                    (hsh(seed * 7919u + (unsigned)o * 104729u + (unsigned)j * 4099u + (unsigned)i) & 0xffff) / 65535.0;
        for (int x = 0; x < N; x++) {
            double cx = x / k;
            X0[x] = (int)cx % f;
            double tx = cx - floor(cx);
            TX[x] = tx * tx * (3 - 2 * tx);
        }
        for (int y = 0; y < N; y++) {
            double cy = y / k;
            int y0 = (int)cy % f, y1 = (y0 + 1) % f;
            double ty = cy - floor(cy);
            ty = ty * ty * (3 - 2 * ty);
            const double *r0 = Gt + y0 * f, *r1 = Gt + y1 * f;
            float *ow = out + (size_t)y * N;
            for (int x = 0; x < N; x++) {
                int x0 = X0[x], x1 = x0 + 1 == f ? 0 : x0 + 1;
                double tx = TX[x];
                double a = r0[x0] + (r0[x1] - r0[x0]) * tx, b = r1[x0] + (r1[x1] - r1[x0]) * tx;
                ow[x] += (float)(amp * (a + (b - a) * ty));
            }
        }
        free(Gt);
        free(TX);
        free(X0);
        tot += amp;
        amp *= pers;
    }
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < N * N; i++) {
        out[i] /= (float)tot;
        if (out[i] < lo) lo = out[i];
        if (out[i] > hi) hi = out[i];
    }
    for (int i = 0; i < N * N; i++) out[i] = (out[i] - lo) / (hi - lo > 1e-6f ? hi - lo : 1);
}

static double clamp01(double x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

static C3 mix(C3 a, C3 b, double t) {
    C3 c = {(float)(a.r + (b.r - a.r) * t), (float)(a.g + (b.g - a.g) * t), (float)(a.b + (b.b - a.b) * t)};
    return c;
}

static C3 mul(C3 a, double k) {
    C3 c = {(float)(a.r * k), (float)(a.g * k), (float)(a.b * k)};
    return c;
}

/* 그림판 (RGBA float) · 덧칠 (알파 섞기) · 가장자리를 넘으면 반대편 (wrap) */
static float *IMG; /* N × N × 4 */
static int WRAPX = 1, WRAPY = 1;

static void put(int x, int y, C3 c, double a) {
    if (a <= 0) return; /* 먼저 거름 · 범위 안이면 나머지 연산 없음 (결과 같음) */
    if ((unsigned)x >= (unsigned)N) {
        if (WRAPX) x = ((x % N) + N) % N;
        else return;
    }
    if ((unsigned)y >= (unsigned)N) {
        if (WRAPY) y = ((y % N) + N) % N;
        else return;
    }
    if (a > 1) a = 1;
    float *p = IMG + ((size_t)y * N + x) * 4;
    p[0] += (float)((c.r - p[0]) * a);
    p[1] += (float)((c.g - p[1]) * a);
    p[2] += (float)((c.b - p[2]) * a);
    p[3] = (float)(p[3] + (1 - p[3]) * a);
}

static void fill(const float *n, C3 a, C3 b) {
    for (int i = 0; i < N * N; i++) {
        C3 c = mix(a, b, n[i]);
        IMG[i * 4] = c.r;
        IMG[i * 4 + 1] = c.g;
        IMG[i * 4 + 2] = c.b;
        IMG[i * 4 + 3] = 1;
    }
}

static int SPANOFF; /* JDH_ASSETSPAN=0 = 예전 (상자 전체) */

/* 굵기 w · 끝이 둥근 선 (부드러운 가장자리) */
static void line(double x0, double y0, double x1, double y1, double w, C3 c, double a) {
    double mnx = fmin(x0, x1) - w - 1, mxx = fmax(x0, x1) + w + 1, mny = fmin(y0, y1) - w - 1,
           mxy = fmax(y0, y1) + w + 1, dx = x1 - x0, dy = y1 - y0, L2 = dx * dx + dy * dy;
    double rq = w * 0.5 + 0.5, Lq = sqrt(L2);
    for (int y = (int)floor(mny); y <= (int)ceil(mxy); y++) {
        int xa = (int)floor(mnx), xb = (int)ceil(mxx);
        if (!SPANOFF) { /* 이 줄에서 선 (둥근 끝 포함) 에 닿는 x 범위만 · 판정은 아래 그대로 (여유 1 칸) */
            double py = y + 0.5 - y0, lo = 1e30, hi = -1e30, e;
            if (fabs(py) < rq) {
                e = sqrt(rq * rq - py * py);
                lo = fmin(lo, -e);
                hi = fmax(hi, e);
            }
            if (fabs(py - dy) < rq) {
                e = sqrt(rq * rq - (py - dy) * (py - dy));
                lo = fmin(lo, dx - e);
                hi = fmax(hi, dx + e);
            }
            if (L2 > 0) {
                double a0 = -1e30, a1 = 1e30, c, u0, u1;
/* t ∈ [0,1]: px·dx ∈ [−py·dy, L2 − py·dy] · 수직 거리: px·dy ∈ [py·dx − rq·L, py·dx + rq·L] */
#define IV(k, l0, l1) \
    { \
        c = (k); \
        if (c != 0) { \
            u0 = (l0) / c; \
            u1 = (l1) / c; \
            if (u0 > u1) { \
                double t_ = u0; \
                u0 = u1; \
                u1 = t_; \
            } \
            a0 = fmax(a0, u0); \
            a1 = fmin(a1, u1); \
        } else if ((l0) > 0 || (l1) < 0) a1 = -1e30; \
    }
                IV(dx, -py * dy, L2 - py * dy)
                IV(dy, py * dx - rq * Lq, py * dx + rq * Lq)
#undef IV
                if (a0 <= a1) {
                    lo = fmin(lo, a0);
                    hi = fmax(hi, a1);
                }
            }
            if (lo > hi) continue;
            int v0 = (int)floor(x0 + lo - 0.5) - 1, v1 = (int)ceil(x0 + hi - 0.5) + 1;
            if (v0 > xa) xa = v0;
            if (v1 < xb) xb = v1;
        }
        for (int x = xa; x <= xb; x++) {
            double px = x + 0.5 - x0, py = y + 0.5 - y0, t = L2 > 0 ? clamp01((px * dx + py * dy) / L2) : 0,
                   ex = px - t * dx, ey = py - t * dy, e2 = ex * ex + ey * ey, rr = w * 0.5 + 0.5;
            if (e2 >= rr * rr) continue;
            double d = sqrt(e2) - w * 0.5;
            put(x, y, c, a * clamp01(0.5 - d));
        }
    }
}

static void ellipse(double cx, double cy, double rx, double ry, double ang, C3 c, double a) {
    double R = fmax(rx, ry) + 1, ca = cos(ang), sa = sin(ang);
    double mr0 = fmin(rx, ry), lm = 1 + 0.5 / mr0, qa = ca * ca / (rx * rx) + sa * sa / (ry * ry),
           qb0 = 2 * ca * sa * (1 / (rx * rx) - 1 / (ry * ry)), qc0 = sa * sa / (rx * rx) + ca * ca / (ry * ry);
    for (int y = (int)floor(cy - R); y <= (int)ceil(cy + R); y++) {
        int xa = (int)floor(cx - R), xb = (int)ceil(cx + R);
        if (!SPANOFF) { /* 이 줄이 타원과 겹치는 x 범위만 (이차식 근 · 여유 1 칸) */
            double py = y + 0.5 - cy, qb = qb0 * py, qc = qc0 * py * py - lm * lm, D = qb * qb - 4 * qa * qc;
            if (D < 0) continue;
            double sD = sqrt(D), r0 = (-qb - sD) / (2 * qa), r1 = (-qb + sD) / (2 * qa);
            int v0 = (int)floor(cx + r0 - 0.5) - 1, v1 = (int)ceil(cx + r1 - 0.5) + 1;
            if (v0 > xa) xa = v0;
            if (v1 < xb) xb = v1;
        }
        for (int x = xa; x <= xb; x++) {
            double px = x + 0.5 - cx, py = y + 0.5 - cy, u = (px * ca + py * sa) / rx, v = (-px * sa + py * ca) / ry,
                   u2 = u * u + v * v, mr = fmin(rx, ry), lim = 1 + 0.5 / mr;
            if (u2 >= lim * lim) continue;
            double d = (sqrt(u2) - 1) * mr;
            put(x, y, c, a * clamp01(0.5 - d));
        }
    }
}

static void grain(unsigned seed, double amt) {
    RS = seed | 1;
    for (int i = 0; i < N * N; i++) {
        double k = 1 + amt * (rnd() - 0.5) * 2;
        for (int q = 0; q < 3; q++) IMG[i * 4 + q] *= (float)k;
    }
}

static void shade(const float *n, double lo, double hi) {
    for (int i = 0; i < N * N; i++) {
        double k = lo + (hi - lo) * n[i];
        for (int q = 0; q < 3; q++) IMG[i * 4 + q] *= (float)k;
    }
}

static C3 rgb(int r, int g, int b) {
    C3 c = {r / 255.f, g / 255.f, b / 255.f};
    return c;
}

static float *A, *B, *Cn;

static void grass(void) {
    vnoise(A, 11, 2, 5, 0.5);
    vnoise(B, 12, 8, 4, 0.5);
    for (int i = 0; i < N * N; i++) A[i] = A[i] * 0.75f + B[i] * 0.25f;
    fill(A, rgb(40, 66, 30), rgb(84, 112, 50));
    vnoise(Cn, 13, 4, 4, 0.5);
    for (int i = 0; i < N * N; i++) {
        double d = clamp01((Cn[i] - 0.62) * 4) * 0.5;
        C3 c = mix(rgb((int)(IMG[i * 4] * 255), (int)(IMG[i * 4 + 1] * 255), (int)(IMG[i * 4 + 2] * 255)),
                   rgb(128, 128, 64), d);
        IMG[i * 4] = c.r;
        IMG[i * 4 + 1] = c.g;
        IMG[i * 4 + 2] = c.b;
    }
    RS = 14;
    for (int k = 0; k < (int)(5200 * SC * SC); k++) {
        double x = rnd() * N, y = rnd() * N, L = (3 + rnd() * 7) * SC, a = -M_PI / 2 + (rnd() - 0.5) * 1.3, t = rnd();
        C3 c = rgb((int)(34 + 50 * t + rnd() * 30), (int)(60 + 70 * t), (int)(24 + 26 * t));
        double al = (80 + rnd() * 100) / 255;
        if (rnd() < 0.08) {
            c = rgb(150, 146, 80);
            al = 0.6;
        }
        double x1 = x + cos(a) * L * 0.5, y1 = y + sin(a) * L * 0.5, x2 = x + cos(a + 0.25) * L,
               y2 = y + sin(a + 0.25) * L;
        line(x, y, x1, y1, SC, c, al);
        line(x1, y1, x2, y2, SC, c, al);
    }
    vnoise(A, 15, 32, 2, 0.5);
    shade(A, 0.9, 1.1);
}

static void pebbles(unsigned seed, int n, double r0, double r1, int v0, int v1, C3 tint) {
    RS = seed;
    n = (int)(n * SC * SC);
    r0 *= SC;
    r1 *= SC;
    for (int k = 0; k < n; k++) {
        double x = rnd() * N, y = rnd() * N, w = r0 + rnd() * (r1 - r0), h = w * (0.55 + rnd() * 0.4),
               an = rnd() * M_PI, v = (v0 + rnd() * (v1 - v0)) / 255;
        C3 c = {(float)(v * tint.r), (float)(v * tint.g), (float)(v * tint.b)};
        ellipse(x + SC, y + 1.5 * SC, w, h, an, rgb(25, 20, 15), 0.45);
        ellipse(x, y, w, h, an, c, 1);
        ellipse(x - w * 0.25, y - h * 0.35, w * 0.45, h * 0.35, an, mul(c, 1.35), 0.45);
    }
}

static void mud(void) {
    vnoise(A, 21, 3, 6, 0.5);
    fill(A, rgb(58, 45, 32), rgb(108, 88, 62));
    vnoise(B, 22, 4, 4, 0.5);
    for (int i = 0; i < N * N; i++) {
        double w = clamp01((B[i] - 0.55) * 3) * 0.6;
        for (int q = 0; q < 3; q++)
            IMG[i * 4 + q] = (float)(IMG[i * 4 + q] * (1 - w) + (q == 0 ? 40 : q == 1 ? 32 : 24) / 255.0 * w);
    }
    pebbles(23, 55, 1.5, 5.5, 60, 110, rgb(255, 235, 210));
    vnoise(A, 24, 64, 2, 0.5);
    shade(A, 0.88, 1.12);
}

static void dirt(void) {
    vnoise(A, 61, 4, 6, 0.55);
    fill(A, rgb(92, 70, 48), rgb(140, 110, 78));
    vnoise(B, 62, 16, 3, 0.5);
    shade(B, 0.85, 1.12);
    pebbles(63, 90, 1, 3.2, 90, 150, rgb(255, 240, 220));
    /* 잔뿌리 · 금 */
    RS = 64;
    for (int k = 0; k < (int)(60 * SC * SC); k++) {
        double x = rnd() * N, y = rnd() * N, a = rnd() * M_PI * 2, L = (4 + rnd() * 8) * SC;
        line(x, y, x + cos(a) * L, y + sin(a) * L, SC, rgb(70, 52, 34), 0.5);
    }
    grain(65, 0.08);
}

static void sand(void) {
    vnoise(A, 31, 2, 4, 0.5);
    vnoise(B, 32, 4, 5, 0.5);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            int i = y * N + x;
            double rip = 0.5 + 0.5 * sin(2 * M_PI * (9.0 * y / N + 2.0 * x / N) + 6 * A[i]);
            Cn[i] = (float)(0.55 * B[i] + 0.3 * rip * rip + 0.15);
        }
    fill(Cn, rgb(178, 156, 110), rgb(226, 208, 162));
    grain(33, 0.1);
    RS = 34;
    for (int i = 0; i < N * N; i++)
        if (rnd() < 0.025)
            for (int q = 0; q < 3; q++) IMG[i * 4 + q] *= 0.7f;
    pebbles(35, 26, 1.2, 2.6, 150, 240, rgb(255, 245, 225));
}

static void rockTex(unsigned s, C3 lo, C3 hi, double moss) {
    vnoise(A, s, 4, 6, 0.5);
    vnoise(B, s + 1, 2, 4, 0.5);
    vnoise(Cn, s + 5, 16, 3, 0.5);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            int i = y * N + x;
            double st = 0.5 + 0.5 * sin(2 * M_PI * (5.0 * y / N + 1.0 * x / N) + 7 * B[i]);
            A[i] = (float)(0.55 * A[i] + 0.3 * st + 0.15 * Cn[i]);
        }
    fill(A, lo, hi);
    vnoise(B, s + 6, 4, 5, 0.5);
    vnoise(Cn, s + 7, 8, 4, 0.5);
    for (int i = 0; i < N * N; i++) {
        double r1 = 1 - fabs(2 * B[i] - 1), r2 = 1 - fabs(2 * Cn[i] - 1),
               cr = fmax(clamp01((r1 - 0.93) * 14), 0.6 * clamp01((r2 - 0.95) * 18));
        for (int q = 0; q < 3; q++) IMG[i * 4 + q] *= (float)(1 - 0.55 * cr);
    }
    grain(s + 8, 0.08);
    if (moss > 0) {
        vnoise(B, s + 2, 4, 5, 0.5);
        vnoise(Cn, s + 3, 16, 3, 0.5);
        for (int i = 0; i < N * N; i++) {
            double m = clamp01((B[i] - 0.62) * 3.5) * clamp01((Cn[i] - 0.35) * 4) * moss;
            put(i % N, i / N, rgb(86, 102, 56), m);
        }
    }
}

static void snow(void) {
    vnoise(A, 71, 2, 5, 0.5);
    fill(A, rgb(214, 222, 236), rgb(250, 252, 255));
    /* 파인 그늘 (푸른 기) */
    vnoise(B, 72, 8, 4, 0.5);
    for (int i = 0; i < N * N; i++) {
        double s = clamp01((B[i] - 0.6) * 3) * 0.35;
        put(i % N, i / N, rgb(176, 192, 218), s);
    }
    RS = 73;
    for (int i = 0; i < N * N; i++)
        if (rnd() < 0.01) put(i % N, i / N, rgb(255, 255, 255), 1); /* 반짝이 */
    grain(74, 0.03);
}

static void gravel(void) {
    vnoise(A, 81, 4, 4, 0.5);
    fill(A, rgb(84, 80, 74), rgb(118, 112, 104));
    pebbles(82, 520, 2, 5.5, 90, 175, rgb(255, 250, 240));
    pebbles(83, 260, 1, 2.5, 70, 140, rgb(250, 240, 230));
    grain(84, 0.06);
}

static void forest(void) { /* 숲 바닥: 짙은 흙 + 갈색 · 주황 · 노란 낙엽 + 잔가지 + 이끼 */
    vnoise(A, 91, 3, 6, 0.5);
    fill(A, rgb(48, 38, 26), rgb(84, 66, 44));
    RS = 92;
    for (int k = 0; k < (int)(700 * SC * SC); k++) {
        double x = rnd() * N, y = rnd() * N, s = (2.5 + rnd() * 4.5) * SC, an = rnd() * M_PI, t = rnd();
        C3 c = t < 0.35   ? rgb(120 + (int)(rnd() * 40), 70 + (int)(rnd() * 30), 30)
               : t < 0.6  ? rgb(150, 100 + (int)(rnd() * 40), 40)
               : t < 0.85 ? rgb(96, 72, 44)
                          : rgb(170, 140, 60);
        c = mul(c, 0.7 + rnd() * 0.4);
        ellipse(x + 0.8 * SC, y + 0.8 * SC, s, s * 0.45, an, rgb(20, 15, 10), 0.35);
        ellipse(x, y, s, s * 0.45, an, c, 0.95);
        line(x - cos(an) * s, y - sin(an) * s, x + cos(an) * s, y + sin(an) * s, 0.6 * SC, mul(c, 0.7), 0.6); /* 잎맥 */
    }
    for (int k = 0; k < (int)(40 * SC * SC); k++) {
        double x = rnd() * N, y = rnd() * N, a = rnd() * M_PI * 2, L = (8 + rnd() * 18) * SC;
        line(x, y, x + cos(a) * L, y + sin(a) * L, 1.5 * SC, rgb(70, 50, 32), 0.9);
    }
    vnoise(B, 93, 4, 4, 0.5);
    for (int i = 0; i < N * N; i++) put(i % N, i / N, rgb(70, 90, 40), clamp01((B[i] - 0.68) * 4) * 0.6);
    grain(94, 0.06);
}

static void bark(int birch) { /* 세로 결 (가로로 이음매 없음 · 세로도 이음매 없음) */
    vnoise(A, birch ? 101 : 111, 8, 5, 0.55);
    if (!birch) {
        vnoise(B, 112, 16, 3, 0.5);
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                int i = y * N + x;
                double ridge =
                    0.5 + 0.5 * sin(2 * M_PI * (10.0 * x / N) + 5 * A[i]); /* 세로 골 (위상이 잡음을 따라 굽음) */
                Cn[i] = (float)(0.6 * ridge + 0.4 * B[i]);
            }
        fill(Cn, rgb(52, 38, 28), rgb(118, 96, 74));
        /* 세로로 갈라진 틈 */
        RS = 113;
        for (int k = 0; k < 140; k++) {
            double x = rnd() * N, y = rnd() * N, L = 10 + rnd() * 30;
            line(x, y, x + (rnd() - 0.5) * 3, y + L, 1.2 + rnd(), rgb(30, 22, 16), 0.7);
        }
        grain(114, 0.1);
    } else {
        fill(A, rgb(214, 210, 198), rgb(240, 238, 230));
        RS = 102;
        for (int k = 0; k < 90; k++) { /* 자작나무: 가로 줄 (껍질눈) · 검은 반점 */
            double x = rnd() * N, y = rnd() * N, L = 6 + rnd() * 22;
            line(x, y, x + L, y + (rnd() - 0.5) * 2, 1 + rnd() * 1.6, rgb(60, 56, 50), 0.85);
        }
        for (int k = 0; k < 14; k++) {
            double x = rnd() * N, y = rnd() * N;
            ellipse(x, y, 5 + rnd() * 10, 2 + rnd() * 4, (rnd() - 0.5) * 0.3, rgb(40, 36, 32), 0.9);
        }
        vnoise(B, 103, 4, 4, 0.5);
        for (int i = 0; i < N * N; i++) put(i % N, i / N, rgb(190, 170, 140), clamp01((B[i] - 0.6) * 3) * 0.4);
        grain(104, 0.05);
    }
}

/* 잎 묶음 (투명 바탕): 아래 가운데에서 나온 잔가지에 잎이 달림 · 종류 0 = 활엽 · 1 = 자작 (작고 밝음) · 2 = 바늘잎 */
static void leaves(int kind) {
    memset(IMG, 0, sizeof(float) * N * N * 4);
    WRAPX = WRAPY = 0;
    RS = 121 + kind * 17;
    /* 실제 잎의 반사색 (채도 낮음) */
    C3 dark = kind == 1   ? rgb(84, 104, 50)
              : kind == 2 ? rgb(46, 62, 34)
                          : rgb(58, 80, 40),
       lite = kind == 1   ? rgb(160, 176, 98)
              : kind == 2 ? rgb(108, 126, 72)
                          : rgb(134, 154, 80);
    int nb = kind == 2 ? 7 : 8;
    for (int b = 0; b < nb; b++) {
        double a0 = -M_PI / 2 + (b - (nb - 1) / 2.0) * (kind == 2 ? 0.32 : 0.37) +
                    (rnd() - 0.5) * (kind == 2 ? 0.15 : 0.4),
               L = N * (kind == 2 ? 0.62 + rnd() * 0.3 : 0.4 + rnd() * 0.5);
        double x0 = N / 2.0, y0 = N - 2, x1 = x0 + cos(a0) * L, y1 = y0 + sin(a0) * L;
        line(x0, y0, x1, y1, kind == 2 ? 2.2 : 2.5, rgb(78, 58, 38), 1);
        int nl = kind == 2 ? 54 : (int)(L / (kind == 1 ? 7.5 : 7));
        for (int k = 0; k < nl; k++) {
            double t = 0.18 + 0.82 * (k + rnd() * 0.5) / nl, px = x0 + (x1 - x0) * t, py = y0 + (y1 - y0) * t,
                   side = (k & 1) ? 1 : -1;
            C3 c = mix(dark, lite, rnd() * 0.85);
            c = mul(c, 0.85 + 0.3 * t);
            if (kind == 2) { /* 바늘: 가는 선 두 개 */
                double an = a0 + side * (0.75 + rnd() * 0.35), l = 14 + rnd() * 12;
                line(px, py, px + cos(an) * l, py + sin(an) * l, 2.0, mul(c, 0.75 + 0.5 * rnd()), 1);
            } else {
                /* 잎은 가지에서 조금 떨어져 제각각 — 사이로 하늘이 보임 */
                double an = a0 + side * (0.5 + rnd() * 0.9), sz = (kind == 1 ? 8 : 9.5) * (0.65 + rnd() * 0.6),
                       of = sz * 0.9 + rnd() * rnd() * 24, cx = px + cos(an) * of, cy = py + sin(an) * of;
                an += (rnd() - 0.5) * 1.4;
                c = mul(c, 0.72 + 0.56 * rnd());
                ellipse(cx, cy, sz, sz * (kind == 1 ? 0.62 : 0.5), an, c, 1);
                line(px, py, cx + cos(an) * sz * 0.8, cy + sin(an) * sz * 0.8, 0.8, mul(c, 0.72), 0.8); /* 잎맥 */
            }
        }
        if (kind != 2)
            for (int k = 0; k < 3; k++) {
                double sz = (kind == 1 ? 9 : 10) * (0.8 + rnd() * 0.4);
                ellipse(x1 + (rnd() - 0.5) * 10, y1 + (rnd() - 0.5) * 10, sz, sz * 0.55, a0, mix(dark, lite, rnd()), 1);
            }
    }
    /* 알파는 0 / 1 로 (GL 깊이에서 테두리가 비치지 않게) · 투명한 곳의 색 = 잎 색 (번짐 없게) */
    C3 avg = mix(dark, lite, 0.5);
    for (int i = 0; i < N * N; i++) {
        float *p = IMG + i * 4;
        if (p[3] >= 0.5f) p[3] = 1;
        else {
            p[0] = avg.r;
            p[1] = avg.g;
            p[2] = avg.b;
            p[3] = 0;
        }
    }
    WRAPX = WRAPY = 1;
}

static void blade(void) {
    memset(IMG, 0, sizeof(float) * N * N * 4);
    WRAPX = WRAPY = 0;
    RS = 131;
    for (int k = 0; k < 26; k++) {
        double bx = 20 + rnd() * (N - 40), lean = (rnd() - 0.5) * 70, top = 16 + rnd() * 110, bw = 7 + rnd() * 7,
               sh = rnd();
        double px = bx, py = N;
        for (int s = 1; s <= 16; s++) {
            double t = s / 16.0, y = N - (N - top) * t, x = bx + lean * t * t, w = bw * (1 - t) + 0.8;
            C3 c = mix(rgb(40, 76, 26), rgb(130 + (int)(40 * sh), 170, 70), t);
            line(px, py, x, y, w, c, 1);
            px = x;
            py = y;
        }
    }
    for (int i = 0; i < N * N; i++) {
        float *p = IMG + i * 4;
        if (p[3] >= 0.5f) p[3] = 1;
        else {
            p[0] = 0.25f;
            p[1] = 0.45f;
            p[2] = 0.15f;
            p[3] = 0;
        }
    }
    WRAPX = WRAPY = 1;
}

/* 구조물 텍스쳐 — 오두막 · 집 (지형과 같은 방식 · 이음매 없음) */
static float *LG;

static void logs(void) { /* 가로 통나무 4 개 (한 칸 64 px) · 둥근 음영 · 결 · 사이 틈 (회색 메움) */
    vnoise(A, 121, 4, 5, 0.55);
    vnoise(B, 122, 16, 3, 0.5);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            int i = y * N + x, row = y / 64;
            double t = (y % 64 + 0.5) / 64.0, ph = 0.13 * row;
            double grain =
                0.5 + 0.5 * sin(2 * M_PI * (3.0 * x / N + ph) * 1 + 40 * t + 6 * A[i]); /* 길이 방향으로 흐르는 결 */
            double c = sqrt(fmax(0, 1 - pow(2 * t - 1, 2))); /* 둥근 통나무 (가운데 밝음) */
            Cn[i] = (float)(0.55 + 0.25 * grain + 0.2 * B[i]);
            LG[i] = (float)(0.35 + 0.75 * pow(c, 0.7));
        }
    fill(Cn, rgb(70, 48, 30), rgb(176, 134, 90));
    shade(LG, 0, 1);
    /* 갈라진 틈 */
    RS = 123;
    for (int k = 0; k < 40; k++) {
        double x = rnd() * N, y = (int)(rnd() * 4) * 64 + 14 + rnd() * 36, L = 20 + rnd() * 60;
        line(x, y, x + L, y + (rnd() - 0.5) * 2, 0.7 + rnd() * 0.6, rgb(52, 34, 22), 0.45);
    }
    /* 옹이 */
    for (int k = 0; k < 10; k++) {
        double x = rnd() * N, y = (int)(rnd() * 4) * 64 + 20 + rnd() * 24;
        ellipse(x, y, 3 + rnd() * 3, 2 + rnd() * 2, 0, rgb(60, 40, 24), 0.85);
        ellipse(x, y, 1.5, 1, 0, rgb(40, 26, 16), 0.9);
    }
    for (int r = 0; r < 4; r++)
        for (int x = 0; x < N; x++)
            for (int d = -3; d <= 3; d++) {
                int y = r * 64 + d;
                double a = abs(d) <= 1 ? 0.95 : abs(d) == 2 ? 0.6 : 0.25;
                /* 메움 (흙 · 이끼 섞인 회색) */
                put(x, y, mix(rgb(118, 108, 92), rgb(46, 38, 30), A[((y + N) % N) * N + x]),
                    a * (0.6 + 0.4 * B[((y + N) % N) * N + x]));
            }
    vnoise(A, 124, 4, 4, 0.5);
    shade(A, 0.82, 1.12);
    grain(125, 0.07);
}

static void planks(void) { /* 세로 널빤지 8 장 (32 px) · 장마다 색 · 결 · 이음매 · 못 */
    vnoise(A, 131, 2, 5, 0.55);
    vnoise(B, 132, 32, 2, 0.5);
    RS = 133;
    double tone[8], cut[8];
    for (int k = 0; k < 8; k++) {
        tone[k] = 0.8 + rnd() * 0.35;
        cut[k] = rnd() * N;
    }
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            int i = y * N + x, b = x / 32;
            double u = (x % 32 + 0.5) / 32.0,
                   gr = 0.5 + 0.5 * sin(2 * M_PI * (6 * u + 0.7 * b) + 9 * A[(y * N + (x * 3) % N)]);
            Cn[i] = (float)fmin(1, (0.35 + 0.35 * gr + 0.2 * B[i]) * tone[b]);
        }
    fill(Cn, rgb(74, 52, 34), rgb(170, 132, 92));
    /* 이음매 */
    for (int y = 0; y < N; y++)
        for (int b = 0; b < 8; b++) {
            put(b * 32, y, rgb(28, 20, 14), 0.95);
            put(b * 32 + 1, y, rgb(40, 28, 18), 0.5);
            put(b * 32 + 31, y, rgb(200, 170, 130), 0.25);
        }
    /* 널 끝 */
    for (int b = 0; b < 8; b++) {
        int yc = (int)cut[b];
        for (int x = b * 32; x < b * 32 + 32; x++) {
            put(x, yc, rgb(28, 20, 14), 0.9);
            put(x, yc + 1, rgb(200, 170, 130), 0.2);
        }
        /* 못 */
        for (int q = 0; q < 2; q++) {
            double ny = yc + 6 + q * 0;
            ellipse(b * 32 + 8 + q * 16, ny, 1.4, 1.4, 0, rgb(50, 46, 44), 0.9);
        }
    }
    grain(134, 0.06);
}

static void shingles(void) { /* 나무 너와 지붕: 줄 32 px · 줄마다 엇갈림 · 아래 끝 그늘 · 비바람에 바랜 회갈색 · 이끼 */
    vnoise(A, 141, 4, 5, 0.5);
    vnoise(B, 142, 32, 2, 0.5);
    RS = 143;
    fill(A, rgb(60, 52, 44), rgb(120, 104, 86));
    for (int r = 0; r < 8; r++) {
        double x = rnd() * 20;
        while (x < N + 40) {
            double w = 18 + rnd() * 18, t = 0.7 + rnd() * 0.45;
            int y0 = r * 32;
            for (int y = y0; y < y0 + 32; y++)
                for (int xx = (int)x; xx < (int)(x + w); xx++) {
                    int X = ((xx % N) + N) % N, i = ((y % N) * N + X);
                    double v = (y - y0) / 32.0;
                    C3 c =
                        mul(mix(rgb(70, 60, 50), rgb(136, 118, 96), 0.4 * A[i] + 0.6 * B[(y % N) * N + ((X * 5) % N)]),
                            t * (0.75 + 0.35 * v));
                    put(X, y, c, 1);
                }
            /* 사이 틈 */
            for (int y = y0; y < y0 + 32; y++) {
                put((int)x, y, rgb(30, 24, 20), 0.85);
                put((int)x + 1, y, rgb(40, 32, 26), 0.4);
            }
            x += w;
        }
        /* 아래 끝 그늘 */
        for (int xx = 0; xx < N; xx++) {
            put(xx, r * 32 + 31, rgb(24, 20, 16), 0.9);
            put(xx, r * 32 + 30, rgb(40, 34, 28), 0.5);
            put(xx, r * 32, rgb(30, 26, 22), 0.6);
            put(xx, r * 32 + 1, rgb(30, 26, 22), 0.3);
        }
    }
    /* 이끼 */
    vnoise(B, 144, 4, 5, 0.5);
    vnoise(Cn, 145, 16, 3, 0.5);
    for (int i = 0; i < N * N; i++)
        put(i % N, i / N, rgb(84, 100, 52), clamp01((B[i] - 0.66) * 4) * clamp01((Cn[i] - 0.3) * 3) * 0.7);
    grain(146, 0.07);
}

static void stone(void) { /* 돌담: 둥근 막돌 (이음매 없는 보로노이) + 회반죽 · 돌마다 색 */

    enum { NP = 26 };

    double px[NP], py[NP], tn[NP];
    RS = 151;
    for (int k = 0; k < NP; k++) {
        px[k] = rnd() * N;
        py[k] = rnd() * N;
        tn[k] = rnd();
    }
    vnoise(A, 152, 8, 4, 0.5);
    vnoise(B, 153, 32, 2, 0.5);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            double d1 = 1e9, d2 = 1e9, cy = 0;
            int k1 = 0;
            for (int k = 0; k < NP; k++)
                for (int oy = -1; oy <= 1; oy++)
                    for (int ox = -1; ox <= 1; ox++) {
                        double dx = (x + 0.5) - (px[k] + ox * N), dy = ((y + 0.5) - (py[k] + oy * N)) * 1.35,
                               d = dx * dx + dy * dy;
                        if (d < d1) {
                            d2 = d1;
                            d1 = d;
                            k1 = k;
                            cy = py[k] + oy * N;
                        } else if (d < d2) d2 = d;
                    }
            double e = sqrt(d2) - sqrt(d1), m = clamp01((e - 2.2) / 3.5),
                   i0 = y * N + x; /* m 0 = 회반죽 · 1 = 돌 가운데 */
            C3 st = mix(rgb(96, 90, 82), rgb(158, 150, 136), 0.55 * tn[k1] + 0.45 * A[(int)i0]);
            st = mix(st, rgb(120, 100, 76), 0.3 * (tn[k1] > 0.7));
            C3 mo = mix(rgb(70, 66, 60), rgb(104, 98, 88), B[(int)i0]);
            double ys = clamp01((cy - y) / 18.0 + 0.5); /* 위쪽이 밝게 (볼록) */
            C3 c = mix(mo, mul(st, 0.62 + 0.38 * sqrt(m) + 0.12 * (ys - 0.5)), clamp01(m * 4));
            IMG[(int)i0 * 4] = c.r;
            IMG[(int)i0 * 4 + 1] = c.g;
            IMG[(int)i0 * 4 + 2] = c.b;
            IMG[(int)i0 * 4 + 3] = 1;
        }
    vnoise(B, 154, 4, 5, 0.5);
    vnoise(Cn, 155, 16, 3, 0.5);
    for (int i = 0; i < N * N; i++)
        put(i % N, i / N, rgb(78, 96, 50), clamp01((B[i] - 0.7) * 4) * clamp01((Cn[i] - 0.4) * 3) * 0.6);
    grain(156, 0.07);
}

/* 압축 없는 PNG (deflate 저장 블록) — 어디서 읽어도 보통 PNG */
static unsigned crcT[256];

static unsigned crc32b(const unsigned char *p, size_t n, unsigned c) {
    if (!crcT[1])
        for (unsigned i = 0; i < 256; i++) {
            unsigned v = i;
            for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            crcT[i] = v;
        }
    c = ~c;
    for (size_t i = 0; i < n; i++) c = crcT[(c ^ p[i]) & 255] ^ (c >> 8);
    return ~c;
}

static unsigned char *pngStored(const unsigned char *px, int w, int h, int *len) {
    size_t raw = (size_t)(w * 4 + 1) * h, nb = (raw + 65534) / 65535, zl = 2 + raw + nb * 5 + 4,
           tot = 8 + 25 + 12 + zl + 12;
    unsigned char *o = jb_alloc(tot), *q = o;
    static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    memcpy(q, sig, 8);
    q += 8;
#define BE(v) \
    do { \
        unsigned v_ = (unsigned)(v); \
        q[0] = v_ >> 24; \
        q[1] = v_ >> 16; \
        q[2] = v_ >> 8; \
        q[3] = v_; \
        q += 4; \
    } while (0)
    BE(13);
    unsigned char *c0 = q;
    memcpy(q, "IHDR", 4);
    q += 4;
    BE(w);
    BE(h);
    *q++ = 8;
    *q++ = 6;
    *q++ = 0;
    *q++ = 0;
    *q++ = 0;
    BE(crc32b(c0, 17, 0));
    BE(zl);
    c0 = q;
    memcpy(q, "IDAT", 4);
    q += 4;
    *q++ = 0x78;
    *q++ = 0x01;
    unsigned a1 = 1, a2 = 0;
    size_t done = 0;
    int row = 0, col = -1; /* col −1 = 줄 앞 필터 바이트 */
    while (done < raw) {
        size_t n = raw - done > 65535 ? 65535 : raw - done;
        *q++ = done + n == raw;
        *q++ = n & 255;
        *q++ = n >> 8;
        *q++ = ~n & 255;
        *q++ = (~n >> 8) & 255;
        for (size_t i = 0; i < n; i++) {
            unsigned char b;
            if (col < 0) b = 0;
            else b = px[(size_t)row * w * 4 + col];
            *q++ = b;
            a1 = (a1 + b) % 65521;
            a2 = (a2 + a1) % 65521;
            if (++col == w * 4) {
                col = -1;
                row++;
            }
        }
        done += n;
    }
    BE((a2 << 16) | a1);
    BE(crc32b(c0, (size_t)(q - c0), 0));
    BE(0);
    c0 = q;
    memcpy(q, "IEND", 4);
    q += 4;
    BE(crc32b(c0, 4, 0));
#undef BE
    *len = (int)(q - o);
    return o;
}

static void cloud(void) { /* 구름: 흰 뭉게 + 투명 (알파 = 덮임) · 이음매 없음 */
    vnoise(A, 91, 3, 6, 0.55);
    vnoise(B, 92, 12, 4, 0.5);
    for (int i = 0; i < N * N; i++) {
        double c = clamp01((A[i] - 0.47) * 3.4), v = 0.80 + 0.20 * B[i] * (0.4 + 0.6 * c);
        IMG[i * 4] = (float)v;
        IMG[i * 4 + 1] = (float)v;
        IMG[i * 4 + 2] = (float)fmin(1, v * 1.02);
        IMG[i * 4 + 3] = (float)(c * c * (3 - 2 * c));
    }
}

static const char *NAMES[] = {"grass",  "dirt",   "mud",       "sand",   "rock",        "snow",    "gravel",
                              "forest", "bark",   "birchbark", "leaves", "birchleaves", "needles", "blade",
                              "logs",   "planks", "shingles",  "stone",  "cloud",       NULL};

const char *const *jb_asset_names(void) { return NAMES; }

/* "terra/<이름>.png" 이면 만들어 프로젝트의 메모리 파일로 붙이고 1 · 아니면 0 */
int jb_asset_make(const char *path) {
    if (!path || strncmp(path, "terra/", 6)) return 0;
    const char *nm = path + 6, *dot = strrchr(nm, '.');
    if (!dot || strcmp(dot, ".png")) return 0;
    int ix = -1;
    for (int i = 0; NAMES[i]; i++)
        if ((size_t)(dot - nm) == strlen(NAMES[i]) && !strncmp(nm, NAMES[i], dot - nm)) ix = i;
    if (ix < 0) return 0;
    {
        const char *e = getenv("JDH_ASSETSPAN");
        SPANOFF = e && *e == '0';
    }
    N = ix <= 7 && !getenv("JDH_ASSET256") ? 1024 : 256;
    SC = N / 256.0; /* 지형 그림 8 가지만 1024 */
    IMG = jb_calloc(sizeof(float) * N * N * 4);
    A = jb_alloc(sizeof(float) * N * N);
    B = jb_alloc(sizeof(float) * N * N);
    Cn = jb_alloc(sizeof(float) * N * N);
    LG = jb_alloc(sizeof(float) * N * N);
    switch (ix) {
        case 0: grass(); break;
        case 1: dirt(); break;
        case 2: mud(); break;
        case 3: sand(); break;
        case 4: rockTex(41, rgb(84, 80, 76), rgb(156, 150, 140), 0.5); break;
        case 5: snow(); break;
        case 6: gravel(); break;
        case 7: forest(); break;
        case 8: bark(0); break;
        case 9: bark(1); break;
        case 10: leaves(0); break;
        case 11: leaves(1); break;
        case 12: leaves(2); break;
        case 13: blade(); break;
        case 14: logs(); break;
        case 15: planks(); break;
        case 16: shingles(); break;
        case 17: stone(); break;
        case 18: cloud(); break;
    }
    unsigned char *px = jb_alloc((size_t)N * N * 4);
    for (int i = 0; i < N * N * 4; i++) {
        double v = IMG[i];
        px[i] = (unsigned char)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255 + 0.5);
    }
    free(IMG);
    IMG = NULL;
    free(A);
    free(B);
    free(Cn);
    free(LG);
    A = B = Cn = LG = NULL;
    /* 1024 그림은 압축 없는 PNG (메모리에만 둠 · 압축이 만들기 시간의 절반) */
    int len = 0;
    unsigned char *png = N > 256 ? pngStored(px, N, N, &len) : stbi_write_png_to_mem(px, N * 4, N, N, 4, &len);
    free(px);
    if (!png) return 0;
    proj_put(jb_strdup(path), png, (size_t)len);
    return 1;
}
