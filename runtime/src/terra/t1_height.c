/* t1_height.c — 높이 · 잡음 · 겹
 * terra.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include "../rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "stb_image.h"
#include "stb_image_write.h"
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
extern const unsigned char *proj_bytes(const char *path, size_t *len);

Terra **TERS;
int nTERS;

int TER_LIM = TER_MAXV; /* tra.setTerrainLimit — 그 뒤에 만드는 지형부터 */

Terra *ter_new(const char *id, const double *pos, const double *ext, int nx, int nz) {
    if (nx < 2) nx = 2;
    if (nz < 2) nz = 2;
    if (nx > TER_LIM) nx = TER_LIM;
    if (nz > TER_LIM) nz = TER_LIM;
    Terra *T = jb_calloc(sizeof(Terra));
    T->id = id;
    T->nx = nx;
    T->nz = nz;
    for (int a = 0; a < 3; a++) {
        T->ext[a] = ext[a];
        T->lo[a] = pos[a] - ext[a] / 2;
    }
    T->dx = ext[0] / (nx - 1);
    T->dz = ext[2] / (nz - 1);
    T->h = jb_calloc(sizeof(float) * nx * nz);
    T->n = jb_calloc(sizeof(float) * 3 * nx * nz);
    T->cnx = (nx - 1 + TER_CH - 1) / TER_CH;
    T->cnz = (nz - 1 + TER_CH - 1) / TER_CH;
    T->ch = jb_calloc(sizeof(TerChunk) * T->cnx * T->cnz);
    strcpy(T->color, "#6f8f4f");
    TERS = jb_realloc(TERS, sizeof(Terra *) * (nTERS + 1));
    TERS[nTERS++] = T;
    ter_dirty(T, 0, 0, nx - 1, nz - 1);
    return T;
}

unsigned long TER_SHAPE_GEN; /* 지형 높이가 바뀔 때마다 +1 (render.c sgHidden 이 가림 결과를 다시 셈) */
static void tbDrop(Terra *T);

void ter_free(Terra *T) {
    if (!T) return;
    ter_bake_pause();
    tbDrop(T);
    for (int i = 0; i < nTERS; i++)
        if (TERS[i] == T) {
            TERS[i] = TERS[--nTERS];
            break;
        }
    rd_ter_gone(T);
    for (int k = 0; k < 8; k++) {
        ter_lay_free(&T->L[k]);
        free(T->G[k].px);
    }
    for (int k = 0; k < T->cnx * T->cnz; k++) {
        free(T->ch[k].gr);
        free(T->ch[k].gf);
        free(T->ch[k].spx);
        free(T->ch[k].npx);
    }
    free(T->h);
    free(T->n);
    free(T->paint);
    free(T->splat);
    free(T->gtint);
    free(T->gsc);
    free(T->ch);
    free(T);
}

static inline float H(const Terra *T, int i, int j) {
    if (i < 0) i = 0;
    if (j < 0) j = 0;
    if (i >= T->nx) i = T->nx - 1;
    if (j >= T->nz) j = T->nz - 1;
    return T->h[(size_t)j * T->nx + i];
}

void ter_dirty(Terra *T, int i0, int j0, int i1, int j1) {
    if (i0 < 0) i0 = 0;
    if (j0 < 0) j0 = 0;
    if (i1 > T->nx - 1) i1 = T->nx - 1;
    if (j1 > T->nz - 1) j1 = T->nz - 1;
    /* 법선 = 가운데 차분 */
    for (int j = j0 > 0 ? j0 - 1 : 0; j <= j1 + 1 && j < T->nz; j++)
        for (int i = i0 > 0 ? i0 - 1 : 0; i <= i1 + 1 && i < T->nx; i++) {
            double gx = (H(T, i + 1, j) - H(T, i - 1, j)) / ((i > 0 && i < T->nx - 1 ? 2 : 1) * T->dx),
                   gz = (H(T, i, j + 1) - H(T, i, j - 1)) / ((j > 0 && j < T->nz - 1 ? 2 : 1) * T->dz);
            double L = sqrt(gx * gx + 1 + gz * gz);
            float *n = T->n[(size_t)j * T->nx + i];
            n[0] = (float)(-gx / L);
            n[1] = (float)(1 / L);
            n[2] = (float)(-gz / L);
        }
    int c0 = (i0 > 0 ? i0 - 2 : 0) / TER_CH, c1 = (i1 + 1) / TER_CH, r0 = (j0 > 0 ? j0 - 2 : 0) / TER_CH,
        r1 = (j1 + 1) / TER_CH;
    if (c1 >= T->cnx) c1 = T->cnx - 1;
    if (r1 >= T->cnz) r1 = T->cnz - 1;
    static int full = -1;
    if (full < 0) full = getenv("JDH_TDFULL") != NULL;
    /* 꼭짓점 하나 (setHeight): 높이 범위는 넓히기만 (다시 훑지 않음 · 범위는 가림 · 자르기에만 쓰여 넉넉해도 됨) */
    if (i0 == i1 && j0 == j1 && !full) {
        float y = T->h[(size_t)j0 * T->nx + i0];
        for (int r = r0; r <= r1; r++)
            for (int c = c0; c <= c1; c++) {
                TerChunk *C = &T->ch[r * T->cnx + c];
                C->ver++;
                TER_SHAPE_GEN++;
                if (i0 >= c * TER_CH && i0 <= c * TER_CH + TER_CH && j0 >= r * TER_CH && j0 <= r * TER_CH + TER_CH) {
                    if (y < C->ymin) C->ymin = y;
                    if (y > C->ymax) C->ymax = y;
                }
            }
        return;
    }
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++) {
            TerChunk *C = &T->ch[r * T->cnx + c];
            C->ver++;
            TER_SHAPE_GEN++;
            float lo = 1e30f, hi = -1e30f;
            int ia = c * TER_CH, ib = ia + TER_CH, ja = r * TER_CH, jb = ja + TER_CH;
            if (ib > T->nx - 1) ib = T->nx - 1;
            if (jb > T->nz - 1) jb = T->nz - 1;
            for (int j = ja; j <= jb; j++)
                for (int i = ia; i <= ib; i++) {
                    float y = T->h[(size_t)j * T->nx + i];
                    if (y < lo) lo = y;
                    if (y > hi) hi = y;
                }
            C->ymin = lo;
            C->ymax = hi;
        }
}

int ter_png(Terra *T, const unsigned char *b, size_t len) {
    int w, h, n;
    float *g = NULL;
    if (stbi_is_16_bit_from_memory(b, (int)len)) {
        unsigned short *p = stbi_load_16_from_memory(b, (int)len, &w, &h, &n, 1);
        if (!p) return 0;
        g = jb_alloc(sizeof(float) * w * h);
        for (long k = 0; k < (long)w * h; k++) g[k] = p[k] / 65535.0f;
        stbi_image_free(p);
    } else {
        unsigned char *p = stbi_load_from_memory(b, (int)len, &w, &h, &n, 1);
        if (!p) return 0;
        g = jb_alloc(sizeof(float) * w * h);
        for (long k = 0; k < (long)w * h; k++) g[k] = p[k] / 255.0f;
        stbi_image_free(p);
    }
    for (int j = 0; j < T->nz; j++)
        for (int i = 0; i < T->nx; i++) { /* 격자 ↔ 그림 크기가 다르면 쌍선형 */
            double fx = T->nx > 1 ? (double)i * (w - 1) / (T->nx - 1) : 0,
                   fy = T->nz > 1 ? (double)j * (h - 1) / (T->nz - 1) : 0;
            int x0 = (int)fx, y0 = (int)fy, x1 = x0 + 1 < w ? x0 + 1 : x0, y1 = y0 + 1 < h ? y0 + 1 : y0;
            double u = fx - x0, v = fy - y0;
            double a = g[(size_t)y0 * w + x0] * (1 - u) + g[(size_t)y0 * w + x1] * u,
                   c = g[(size_t)y1 * w + x0] * (1 - u) + g[(size_t)y1 * w + x1] * u;
            T->h[(size_t)j * T->nx + i] = (float)((a * (1 - v) + c * v) * T->ext[1]);
        }
    free(g);
    ter_dirty(T, 0, 0, T->nx - 1, T->nz - 1);
    return 1;
}

/* ---- 노이즈 (펄린 · 옥타브 6 · rough = 옥타브마다 남는 몫 0.3 ~ 0.7) ---- */
static unsigned char PERM[512];

static void permSeed(int seed) {
    unsigned s = (unsigned)seed * 2654435761u + 12345u;
    for (int i = 0; i < 256; i++) PERM[i] = (unsigned char)i;
    for (int i = 255; i > 0; i--) {
        s = s * 1103515245u + 12345u;
        int j = (int)((s >> 8) % (unsigned)(i + 1));
        unsigned char t = PERM[i];
        PERM[i] = PERM[j];
        PERM[j] = t;
    }
    for (int i = 0; i < 256; i++) PERM[256 + i] = PERM[i];
}

static double grad2(int h, double x, double y) {
    switch (h & 7) {
        case 0: return x + y;
        case 1: return x - y;
        case 2: return -x + y;
        case 3: return -x - y;
        case 4: return x;
        case 5: return -x;
        case 6: return y;
        default: return -y;
    }
}

static double fade(double t) { return t * t * t * (t * (t * 6 - 15) + 10); }

static double perlin(double x, double y) {
    int X = (int)floor(x) & 255, Y = (int)floor(y) & 255;
    x -= floor(x);
    y -= floor(y);
    double u = fade(x), v = fade(y);
    int a = PERM[X] + Y, b = PERM[X + 1] + Y;
    double n00 = grad2(PERM[a], x, y), n10 = grad2(PERM[b], x - 1, y), n01 = grad2(PERM[a + 1], x, y - 1),
           n11 = grad2(PERM[b + 1], x - 1, y - 1);
    return (n00 + (n10 - n00) * u) * (1 - v) + (n01 + (n11 - n01) * u) * v;
}

void ter_noise(Terra *T, int seed, double rough) {
    if (rough < 0) rough = 0;
    if (rough > 1) rough = 1;
    permSeed(seed);
    double per = 0.3 + 0.4 * rough, base = 3.0, mn = 1e30, mx = -1e30;
    double ox = (seed & 1023) * 0.618, oz = ((seed >> 10) & 1023) * 0.382;
    for (int j = 0; j < T->nz; j++)
        for (int i = 0; i < T->nx; i++) {
            double x = (double)i / (T->nx - 1) * base + ox,
                   z = (double)j / (T->nz - 1) * base * T->ext[2] / (T->ext[0] > 0 ? T->ext[0] : 1) + oz, a = 1, f = 1,
                   s = 0;
            for (int o = 0; o < 6; o++) {
                s += a * perlin(x * f, z * f);
                a *= per;
                f *= 2.03;
            }
            T->h[(size_t)j * T->nx + i] = (float)s;
            if (s < mn) mn = s;
            if (s > mx) mx = s;
        }
    double k = mx - mn > 1e-12 ? T->ext[1] / (mx - mn) : 0;
    for (long q = 0; q < (long)T->nx * T->nz; q++) T->h[q] = (float)((T->h[q] - mn) * k);
    ter_dirty(T, 0, 0, T->nx - 1, T->nz - 1);
}

/* 월드 잡음 (tra.setWorldNoise) — 세계 좌표 그대로라 타일 경계가 이어짐 · 0 ~ 1 · 표를 따로 둠 (굽기 스레드가 PERM 을
 * 읽음) */
static unsigned char WPERM[512];
static int WP_SEED = -2147483647 - 1, WP_ON;

static double wperlin(double x, double y) {
    int X = (int)floor(x) & 255, Y = (int)floor(y) & 255;
    x -= floor(x);
    y -= floor(y);
    double u = fade(x), v = fade(y);
    int a = WPERM[X] + Y, b = WPERM[X + 1] + Y;
    double n00 = grad2(WPERM[a], x, y), n10 = grad2(WPERM[b], x - 1, y), n01 = grad2(WPERM[a + 1], x, y - 1),
           n11 = grad2(WPERM[b + 1], x - 1, y - 1);
    return (n00 + (n10 - n00) * u) * (1 - v) + (n01 + (n11 - n01) * u) * v;
}

double ter_wnoise(int seed, double rough, double fq, double x, double z) { /* fq = 세계 단위마다 바탕 주기 수 */
    if (!WP_ON || seed != WP_SEED) {
        unsigned s = (unsigned)seed * 2654435761u + 12345u;
        for (int i = 0; i < 256; i++) WPERM[i] = (unsigned char)i;
        for (int i = 255; i > 0; i--) {
            s = s * 1103515245u + 12345u;
            int j = (int)((s >> 8) % (unsigned)(i + 1));
            unsigned char t = WPERM[i];
            WPERM[i] = WPERM[j];
            WPERM[j] = t;
        }
        for (int i = 0; i < 256; i++) WPERM[256 + i] = WPERM[i];
        WP_SEED = seed;
        WP_ON = 1;
    }
    if (rough < 0) rough = 0;
    if (rough > 1) rough = 1;
    double per = 0.3 + 0.4 * rough, a = 1, f = 1, s = 0, as = 0, ox = (seed & 1023) * 0.618,
           oz = ((seed >> 10) & 1023) * 0.382;
    for (int o = 0; o < 6; o++) {
        s += a * wperlin(x * fq * f + ox + o * 17.3, z * fq * f + oz - o * 11.9);
        as += a;
        a *= per;
        f *= 2.03;
    }
    double v = 0.5 + 0.75 * s / as;
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

int ter_at(const Terra *T, double x, double z, double *y, double *n) {
    double fx = (x - T->lo[0]) / T->dx, fz = (z - T->lo[2]) / T->dz;
    if (!(fx >= 0 && fz >= 0 && fx <= T->nx - 1 && fz <= T->nz - 1)) return 0;
    int i = (int)fx, j = (int)fz;
    if (i > T->nx - 2) i = T->nx - 2;
    if (j > T->nz - 2) j = T->nz - 2;
    double u = fx - i, v = fz - j, h00 = H(T, i, j), h10 = H(T, i + 1, j), h01 = H(T, i, j + 1),
           h11 = H(T, i + 1, j + 1), hh;
    if (u + v <= 1) hh = h00 + (h10 - h00) * u + (h01 - h00) * v;
    else hh = h11 + (h01 - h11) * (1 - u) + (h10 - h11) * (1 - v);
    if (y) *y = T->lo[1] + hh;
    if (n) { /* 꼭짓점 법선의 쌍선형 (공이 칸 모서리에서 튀지 않게) */
        const float *a = T->n[(size_t)j * T->nx + i], *b = T->n[(size_t)j * T->nx + i + 1],
                    *c = T->n[(size_t)(j + 1) * T->nx + i], *d = T->n[(size_t)(j + 1) * T->nx + i + 1];
        double L = 0;
        for (int q = 0; q < 3; q++) {
            n[q] = (a[q] * (1 - u) + b[q] * u) * (1 - v) + (c[q] * (1 - u) + d[q] * u) * v;
            L += n[q] * n[q];
        }
        L = sqrt(L);
        if (L > 1e-12)
            for (int q = 0; q < 3; q++) n[q] /= L;
        else {
            n[0] = n[2] = 0;
            n[1] = 1;
        }
    }
    return 1;
}

/* ---- 조각 (붓) — 반지름 안 꼭짓점에 코사인 감쇠 ---- */
#define BRUSH(T, x, z, r, BODY) \
    do { \
        int i0 = (int)floor(((x) - (r) - T->lo[0]) / T->dx), i1 = (int)ceil(((x) + (r) - T->lo[0]) / T->dx), \
            j0 = (int)floor(((z) - (r) - T->lo[2]) / T->dz), j1 = (int)ceil(((z) + (r) - T->lo[2]) / T->dz); \
        if (i0 < 0) i0 = 0; \
        if (j0 < 0) j0 = 0; \
        if (i1 > T->nx - 1) i1 = T->nx - 1; \
        if (j1 > T->nz - 1) j1 = T->nz - 1; \
        if (i0 > i1 || j0 > j1) break; \
        for (int j = j0; j <= j1; j++) \
            for (int i = i0; i <= i1; i++) { \
                double ddx = T->lo[0] + i * T->dx - (x), ddz = T->lo[2] + j * T->dz - (z), \
                       d = sqrt(ddx * ddx + ddz * ddz); \
                if (d >= (r)) continue; \
                double f = 0.5 * (1 + cos(M_PI * d / (r))); \
                size_t q = (size_t)j * T->nx + i; \
                (void)q; \
                BODY; \
            } \
        ter_dirty(T, i0, j0, i1, j1); \
    } while (0)

static float clampH(const Terra *T, double y) { return (float)(y < 0 ? 0 : y > T->ext[1] ? T->ext[1] : y); }

void ter_raise(Terra *T, double x, double z, double r, double amt) {
    BRUSH(T, x, z, r, T->h[q] = clampH(T, T->h[q] + amt * f));
}

void ter_flatten(Terra *T, double x, double z, double r, double y) {
    double t = y - T->lo[1];
    BRUSH(T, x, z, r, T->h[q] = clampH(T, T->h[q] + (t - T->h[q]) * f));
}

/* 붓 범위 (+1 칸) 만 복사 — 전에는 부를 때마다 높이 전체 (4097² = 64 MB) 를 복사했음 */
void ter_smooth(Terra *T, double x, double z, double r, double k) {
    int i0 = (int)floor((x - r - T->lo[0]) / T->dx) - 1, i1 = (int)ceil((x + r - T->lo[0]) / T->dx) + 1,
        j0 = (int)floor((z - r - T->lo[2]) / T->dz) - 1, j1 = (int)ceil((z + r - T->lo[2]) / T->dz) + 1;
    if (i0 < 0) i0 = 0;
    if (j0 < 0) j0 = 0;
    if (i1 > T->nx - 1) i1 = T->nx - 1;
    if (j1 > T->nz - 1) j1 = T->nz - 1;
    if (i0 > i1 || j0 > j1) return;
    int bw = i1 - i0 + 1, bh = j1 - j0 + 1;
    float *o = jb_alloc(sizeof(float) * bw * bh);
    for (int j = 0; j < bh; j++) memcpy(o + (size_t)j * bw, T->h + (size_t)(j0 + j) * T->nx + i0, sizeof(float) * bw);
#define O(i, j) \
    o[(size_t)(((j) < j0 ? j0 : (j) > j1 ? j1 : (j)) - j0) * bw + (((i) < i0 ? i0 : (i) > i1 ? i1 : (i)) - i0)]
    BRUSH(T, x, z, r, {
        double av = (O(i - 1, j) + O(i + 1, j) + O(i, j - 1) + O(i, j + 1) + O(i - 1, j - 1) + O(i + 1, j - 1) +
                     O(i - 1, j + 1) + O(i + 1, j + 1) + O(i, j)) /
                    9;
        double o0 = O(i, j);
        T->h[q] = clampH(T, o0 + (av - o0) * f * k);
    });
#undef O
    free(o);
}

void ter_set(Terra *T, double x, double z, double y) {
    int i = (int)floor((x - T->lo[0]) / T->dx + 0.5), j = (int)floor((z - T->lo[2]) / T->dz + 0.5);
    if (i < 0 || j < 0 || i >= T->nx || j >= T->nz) return;
    T->h[(size_t)j * T->nx + i] = clampH(T, y - T->lo[1]);
    ter_dirty(T, i, j, i, j);
}

/* 겹 L 의 몫을 k × 감쇠만큼 올리고 다른 겹은 그만큼 줄임 (합 ≤ 255) */
void ter_paint(Terra *T, int L, double x, double z, double r, double k) {
    if (!T->paint) T->paint = jb_calloc((size_t)T->nx * T->nz * 8);
    BRUSH(T, x, z, r, {
        unsigned char *p = T->paint + q * 8;
        double a = k * f;
        if (a > 1) a = 1;
        for (int m = 0; m < 8; m++)
            p[m] = (unsigned char)(m == L ? p[m] * (1 - a) + 255 * a + 0.5 : p[m] * (1 - a) + 0.5);
        int s = 0;
        for (int m = 0; m < 8; m++) s += p[m];
        if (s > 255) p[L] -= (unsigned char)(s - 255);
    });
}

static void tintPx(unsigned char *p, const int *rgb, double a) { /* 색을 rgb 쪽으로 a 만큼 · 몫 (p[3]) 은 늘어남 */
    if (a > 1) a = 1;
    if (a <= 0) return;
    double A = p[3] / 255.0;
    for (int e = 0; e < 3; e++) p[e] = (unsigned char)(p[e] + (rgb[e] - p[e]) * (A > 0 ? a : 1) + 0.5);
    p[3] = (unsigned char)((A + (1 - A) * a) * 255 + 0.5);
}

/* 풀 색을 그 자리만 rgb 쪽으로 (흰색 = 되돌림) */
void ter_grass_tint(Terra *T, double x, double z, double r, const int *rgb, double k) {
    if (!T->gtint) T->gtint = jb_calloc((size_t)T->nx * T->nz * 4);
    BRUSH(T, x, z, r, tintPx(T->gtint + q * 4, rgb, k * f));
    T->gmod++;
}

void ter_grass_scale(Terra *T, double x, double z, double r,
                     double s) { /* 풀 키 배율을 그 자리만 s 쪽으로 (0 = 풀 없음) */
    if (!T->gsc) {
        size_t n = (size_t)T->nx * T->nz;
        T->gsc = jb_alloc(n * sizeof(float));
        for (size_t q = 0; q < n; q++) T->gsc[q] = 1;
    }
    BRUSH(T, x, z, r, T->gsc[q] = (float)(T->gsc[q] + (s - T->gsc[q]) * f));
    T->gmod++;
}

/* 반지름 안 = 0 · 바깥 띠 (r × 0.25 · 2 이상) 에서 원래 값으로 */
void ter_grass_clear(Terra *T, double x, double z, double r) {
    if (!T->gsc) {
        size_t n = (size_t)T->nx * T->nz;
        T->gsc = jb_alloc(n * sizeof(float));
        for (size_t q = 0; q < n; q++) T->gsc[q] = 1;
    }
    double e = fmax(2, r * 0.25), R = r + e;
    BRUSH(T, x, z, R, {
        double t = (d - r) / e;
        double k = t <= 0 ? 0 : t * t * (3 - 2 * t);
        if (T->gsc[q] > k) T->gsc[q] = (float)k;
        (void)f;
    });
    T->gmod++;
}

/* fi · fj = 격자 자리 (소수 · 네 꼭짓점을 섞음) */
void ter_grass_mod(const Terra *T, const TerGrass *G, double fi, double fj, double *mul, double *sc) {
    for (int e = 0; e < 3; e++) mul[e] = G && G->tset ? G->tint[e] / 255.0 : 1;
    *sc = 1;
    if (!T->gtint && !T->gsc) return;
    if (fi < 0) fi = 0;
    if (fj < 0) fj = 0;
    if (fi > T->nx - 1) fi = T->nx - 1;
    if (fj > T->nz - 1) fj = T->nz - 1;
    int i = (int)fi, j = (int)fj;
    if (i > T->nx - 2) i = T->nx - 2;
    if (j > T->nz - 2) j = T->nz - 2;
    if (i < 0) i = 0;
    if (j < 0) j = 0;
    double u = fi - i, v = fj - j;
    size_t q[4] = {(size_t)j * T->nx + i, (size_t)j * T->nx + i + 1, (size_t)(j + 1) * T->nx + i,
                   (size_t)(j + 1) * T->nx + i + 1};
    double w[4] = {(1 - u) * (1 - v), u * (1 - v), (1 - u) * v, u * v};
    if (T->gtint) {
        double m[3] = {0, 0, 0};
        for (int k = 0; k < 4; k++) {
            const unsigned char *p = T->gtint + q[k] * 4;
            double a = p[3] / 255.0;
            for (int e = 0; e < 3; e++) m[e] += w[k] * (1 - a + a * p[e] / 255.0);
        }
        for (int e = 0; e < 3; e++) mul[e] *= m[e];
    }
    if (T->gsc) {
        double s = 0;
        for (int k = 0; k < 4; k++) s += w[k] * T->gsc[q[k]];
        *sc = s;
    }
}

/* ---- 겹 섞기 ---- */
static void layLoad(TerLay *L) {
    if (L->tried || !L->img) return;
    L->tried = 1;
    size_t len;
    const unsigned char *b = proj_bytes(L->img, &len);
    if (!b) return;
    int n;
    L->px = stbi_load_from_memory(b, (int)len, &L->w, &L->h, &n, 4);
    /* 밉맵: 2×2 평균으로 줄인 단계들 (멀리 · 흐리게 굽는 조각은 줄인 단계에서 읽음 → 같은 무늬가 촘촘히 되풀이되지 않음) */
    L->nm = 0;
    if (!L->px) return;
    L->mp[0] = L->px;
    L->mw[0] = L->w;
    L->mh[0] = L->h;
    L->nm = 1;
    while (L->nm < 12 && (L->mw[L->nm - 1] > 1 || L->mh[L->nm - 1] > 1)) {
        int k = L->nm, pw = L->mw[k - 1], ph = L->mh[k - 1], w = pw > 1 ? pw / 2 : 1, h = ph > 1 ? ph / 2 : 1;
        const unsigned char *s = L->mp[k - 1];
        unsigned char *d = jb_alloc((size_t)w * h * 4);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                for (int q = 0; q < 4; q++) {
                    int x0 = x * 2 % pw, x1 = (x * 2 + 1) % pw, y0 = y * 2 % ph, y1 = (y * 2 + 1) % ph;
                    d[((size_t)y * w + x) * 4 + q] =
                        (unsigned char)((s[((size_t)y0 * pw + x0) * 4 + q] + s[((size_t)y0 * pw + x1) * 4 + q] +
                                         s[((size_t)y1 * pw + x0) * 4 + q] + s[((size_t)y1 * pw + x1) * 4 + q] + 2) /
                                        4);
                }
        L->mp[k] = d;
        L->mw[k] = w;
        L->mh[k] = h;
        L->nm++;
    }
}

void ter_lay_free(TerLay *L) {
    for (int k = 1; k < L->nm; k++) free(L->mp[k]);
    L->nm = 0;
    free(L->px);
    L->px = NULL;
}

static double band(double x, double a, double b, double f) { /* a ~ b 안 = 1 · 밖으로 f 만큼 부드럽게 0 */
    if (a > b) {
        double t = a;
        a = b;
        b = t;
    }
    if (x >= a && x <= b) return 1;
    double d = x < a ? a - x : x - b;
    if (d >= f) return 0;
    double t = 1 - d / f;
    return t * t * (3 - 2 * t);
}

/* 무게를 격자 사이 아무 곳 (gi · gj = 격자 칸 단위 · 소수) 에서 — 굽기가 텍셀마다 불러 겹 경계가 격자를 따라 계단 ·
 *   마름모로 잘리지 않게
 *   y = 그 점의 세계 높이 · sl = 경사 (도) · pm = 칠한 몫 8 개 (0 ~ 255 · 꼭짓점 사이를 섞은 값 · NULL = 없음) */
static void wAt(const Terra *T, double gi, double gj, double y, double sl, const double *pm, float *w) {
    int first = -1;
    for (int k = 0; k < 8; k++)
        if (T->L[k].img && k != T->cliff1 - 1) {
            first = k;
            break;
        }
    for (int k = 0; k < 8; k++) w[k] = 0;
    if (first < 0) return;
    w[first] = 1;
    double fh = fmax(0.02 * T->ext[1], 1e-6);
    for (int k = 0; k < 8; k++) { /* 규칙: 번호가 큰 겹이 덮음 */
        const TerLay *L = &T->L[k];
        if (!L->img || !L->rule) continue;
        double a = band(y, L->h0, L->h1, fh) * band(sl, L->s0, L->s1, 3);
        if (a <= 0) continue;
        for (int m = 0; m < 8; m++) w[m] *= (float)(1 - a);
        w[k] += (float)a;
    }
    if (T->splat) { /* 스플랫: R G B A = 겹 1 ~ 4 의 몫 (합으로 나눔 · 합이 1 보다 작으면 그만큼만 덮음) */
        double fx = T->nx > 1 ? gi * (T->sw - 1) / (T->nx - 1) : 0, fy = T->nz > 1 ? gj * (T->sh - 1) / (T->nz - 1) : 0;
        if (fx < 0) fx = 0;
        if (fy < 0) fy = 0;
        if (fx > T->sw - 1) fx = T->sw - 1;
        if (fy > T->sh - 1) fy = T->sh - 1;
        int x0 = (int)fx, y0 = (int)fy, x1 = x0 + 1 < T->sw ? x0 + 1 : x0, y1 = y0 + 1 < T->sh ? y0 + 1 : y0;
        double u = fx - x0, v = fy - y0, s[4], sum = 0;
        for (int c = 0; c < 4; c++) {
            const unsigned char *P = T->splat;
            s[c] =
                ((P[((size_t)y0 * T->sw + x0) * 4 + c] * (1 - u) + P[((size_t)y0 * T->sw + x1) * 4 + c] * u) * (1 - v) +
                 (P[((size_t)y1 * T->sw + x0) * 4 + c] * (1 - u) + P[((size_t)y1 * T->sw + x1) * 4 + c] * u) * v) /
                255;
            sum += s[c];
        }
        if (sum > 1e-6) {
            double a = fmin(1, sum);
            for (int m = 0; m < 8; m++) w[m] *= (float)(1 - a);
            for (int c = 0; c < 4; c++) w[c] += (float)(a * s[c] / sum);
        }
    }
    if (pm) {
        double s = 0;
        for (int m = 0; m < 8; m++) s += pm[m];
        if (s > 0.5) {
            double a = fmin(1, s / 255.0);
            for (int m = 0; m < 8; m++) w[m] = (float)(w[m] * (1 - a) + pm[m] / 255.0);
        }
    }
    /* tra.setCliffTexture — 경사가 정한 값 이상인 벽은 맨 위에 그 그림 (옆에서 비춘 텍스쳐 · 칠하기 · 스플랫보다 위)
     * */
    if (T->cliff1) {
        int k = T->cliff1 - 1;
        double a = band(sl, T->cliffS, 90, 3);
        if (a > 0) {
            for (int m = 0; m < 8; m++) w[m] *= (float)(1 - a);
            w[k] += (float)a;
        }
    }
    double s = 0;
    for (int m = 0; m < 8; m++) {
        if (!T->L[m].img) w[m] = 0;
        s += w[m];
    }
    if (s > 1e-6)
        for (int m = 0; m < 8; m++) w[m] = (float)(w[m] / s);
    else w[first] = 1;
}

static void vertW(const Terra *T, int i, int j, float *w) {
    size_t q = (size_t)j * T->nx + i;
    double pm[8], *pp = NULL;
    if (T->paint) {
        const unsigned char *p = T->paint + q * 8;
        for (int m = 0; m < 8; m++) pm[m] = p[m];
        pp = pm;
    }
    wAt(T, i, j, T->lo[1] + T->h[q], acos(fmin(1, fmax(-1, T->n[q][1]))) * 180 / M_PI, pp, w);
}

/* floor 를 libm 부르지 않고 (굽기에서 가장 자주 불림) */
static inline double ffl(double x) {
    double t = (double)(long long)x;
    return t > x ? t - 1 : t;
}

/* 한 단계: 반복 + 쌍선형 */
static inline void layLevel(const unsigned char *px, int W, int H, double u, double v, double *c) {
    /* x ≥ −0.5 → 자름으로 floor */
    double x = (u - ffl(u)) * W - 0.5, y = (v - ffl(v)) * H - 0.5;
    int x0 = (int)(x + 1.0) - 1, y0 = (int)(y + 1.0) - 1;
    double a = x - x0, b = y - y0;
    int x1 = x0 + 1, y1 = y0 + 1;
    /* 2 의 거듭제곱 (내장 · 밉맵 단계) = 나머지 대신 마스크 */
    if (!(W & (W - 1)) && !(H & (H - 1))) {
        x0 &= W - 1;
        x1 &= W - 1;
        y0 &= H - 1;
        y1 &= H - 1;
    } else {
        if (x0 < 0) x0 += W;
        if (y0 < 0) y0 += H;
        if (x1 >= W) x1 -= W;
        if (y1 >= H) y1 -= H;
        if (x0 >= W) x0 -= W;
        if (y0 >= H) y0 -= H;
    }
    const unsigned char *p00 = px + ((size_t)y0 * W + x0) * 4, *p10 = px + ((size_t)y0 * W + x1) * 4,
                        *p01 = px + ((size_t)y1 * W + x0) * 4, *p11 = px + ((size_t)y1 * W + x1) * 4;
    for (int q = 0; q < 3; q++) c[q] = (p00[q] * (1 - a) + p10[q] * a) * (1 - b) + (p01[q] * (1 - a) + p11[q] * a) * b;
}
