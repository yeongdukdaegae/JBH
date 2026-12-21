/* Terra — 지형 (Use Terra call tra; · obJector 하위)
 *   높이 = 꼭짓점 격자 (nx × nz · 1025² 까지) 의 세계 단위 높이 (지형 상자 바닥에서 · 0 ~ 높이) — 회색 그림 · 노이즈 · 코드 조각 (올리기 · 평평 · 부드럽게 · 한 점)
 *   겹 (1 ~ 8): 텍스쳐 + 반복 크기 · 높이/경사 규칙 (번호가 큰 겹이 위를 덮음) · 스플랫 맵 (R G B A = 겹 1 ~ 4) · 칠하기 (꼭짓점마다 겹 8 개 몫)
 *   칸 나누기: (i, j) – (i, j+1) – (i+1, j) 와 (i+1, j) – (i, j+1) – (i+1, j+1) — 그림 · 높이 재기 · 충돌이 같은 삼각형을 씀
 *   그림 행 0 = 가장 작은 z (기본 카메라에서 먼 쪽 · 지도처럼 위가 먼 쪽) · 열 0 = 가장 작은 x */
#include "rt.h"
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

Terra **TERS; int nTERS;

int TER_LIM = TER_MAXV;   /* tra.setTerrainLimit — 그 뒤에 만드는 지형부터 */
Terra *ter_new(const char *id, const double *pos, const double *ext, int nx, int nz) {
    if (nx < 2) nx = 2; if (nz < 2) nz = 2; if (nx > TER_LIM) nx = TER_LIM; if (nz > TER_LIM) nz = TER_LIM;
    Terra *T = jb_calloc(sizeof(Terra)); T->id = id; T->nx = nx; T->nz = nz;
    for (int a = 0; a < 3; a++) { T->ext[a] = ext[a]; T->lo[a] = pos[a] - ext[a] / 2; }
    T->dx = ext[0] / (nx - 1); T->dz = ext[2] / (nz - 1);
    T->h = jb_calloc(sizeof(float) * nx * nz); T->n = jb_calloc(sizeof(float) * 3 * nx * nz);
    T->cnx = (nx - 1 + TER_CH - 1) / TER_CH; T->cnz = (nz - 1 + TER_CH - 1) / TER_CH;
    T->ch = jb_calloc(sizeof(TerChunk) * T->cnx * T->cnz);
    strcpy(T->color, "#6f8f4f");
    TERS = jb_realloc(TERS, sizeof(Terra *) * (nTERS + 1)); TERS[nTERS++] = T;
    ter_dirty(T, 0, 0, nx - 1, nz - 1);
    return T;
}
unsigned long TER_SHAPE_GEN;   /* 지형 높이가 바뀔 때마다 +1 (render.c sgHidden 이 가림 결과를 다시 셈) */
static void tbDrop(Terra *T);
void ter_free(Terra *T) {
    if (!T) return;
    ter_bake_pause(); tbDrop(T);
    for (int i = 0; i < nTERS; i++) if (TERS[i] == T) { TERS[i] = TERS[--nTERS]; break; }
    rd_ter_gone(T);
    for (int k = 0; k < 8; k++) { ter_lay_free(&T->L[k]); free(T->G[k].px); }
    for (int k = 0; k < T->cnx * T->cnz; k++) { free(T->ch[k].gr); free(T->ch[k].gf); free(T->ch[k].spx); free(T->ch[k].npx); }
    free(T->h); free(T->n); free(T->paint); free(T->splat); free(T->gtint); free(T->gsc); free(T->ch); free(T);
}
static inline float H(const Terra *T, int i, int j) { if (i < 0) i = 0; if (j < 0) j = 0; if (i >= T->nx) i = T->nx - 1; if (j >= T->nz) j = T->nz - 1; return T->h[(size_t)j * T->nx + i]; }
void ter_dirty(Terra *T, int i0, int j0, int i1, int j1) {
    if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 > T->nx - 1) i1 = T->nx - 1; if (j1 > T->nz - 1) j1 = T->nz - 1;
    for (int j = j0 > 0 ? j0 - 1 : 0; j <= j1 + 1 && j < T->nz; j++) for (int i = i0 > 0 ? i0 - 1 : 0; i <= i1 + 1 && i < T->nx; i++) {   /* 법선 = 가운데 차분 */
        double gx = (H(T, i + 1, j) - H(T, i - 1, j)) / ((i > 0 && i < T->nx - 1 ? 2 : 1) * T->dx), gz = (H(T, i, j + 1) - H(T, i, j - 1)) / ((j > 0 && j < T->nz - 1 ? 2 : 1) * T->dz);
        double L = sqrt(gx * gx + 1 + gz * gz); float *n = T->n[(size_t)j * T->nx + i]; n[0] = (float)(-gx / L); n[1] = (float)(1 / L); n[2] = (float)(-gz / L);
    }
    int c0 = (i0 > 0 ? i0 - 2 : 0) / TER_CH, c1 = (i1 + 1) / TER_CH, r0 = (j0 > 0 ? j0 - 2 : 0) / TER_CH, r1 = (j1 + 1) / TER_CH;
    if (c1 >= T->cnx) c1 = T->cnx - 1; if (r1 >= T->cnz) r1 = T->cnz - 1;
    static int full = -1; if (full < 0) full = getenv("JDH_TDFULL") != NULL;
    if (i0 == i1 && j0 == j1 && !full) {   /* 꼭짓점 하나 (setHeight): 높이 범위는 넓히기만 (다시 훑지 않음 · 범위는 가림 · 자르기에만 쓰여 넉넉해도 됨) */
        float y = T->h[(size_t)j0 * T->nx + i0];
        for (int r = r0; r <= r1; r++) for (int c = c0; c <= c1; c++) { TerChunk *C = &T->ch[r * T->cnx + c]; C->ver++; TER_SHAPE_GEN++;
            if (i0 >= c * TER_CH && i0 <= c * TER_CH + TER_CH && j0 >= r * TER_CH && j0 <= r * TER_CH + TER_CH) { if (y < C->ymin) C->ymin = y; if (y > C->ymax) C->ymax = y; } }
        return;
    }
    for (int r = r0; r <= r1; r++) for (int c = c0; c <= c1; c++) {
        TerChunk *C = &T->ch[r * T->cnx + c]; C->ver++; TER_SHAPE_GEN++;
        float lo = 1e30f, hi = -1e30f; int ia = c * TER_CH, ib = ia + TER_CH, ja = r * TER_CH, jb = ja + TER_CH; if (ib > T->nx - 1) ib = T->nx - 1; if (jb > T->nz - 1) jb = T->nz - 1;
        for (int j = ja; j <= jb; j++) for (int i = ia; i <= ib; i++) { float y = T->h[(size_t)j * T->nx + i]; if (y < lo) lo = y; if (y > hi) hi = y; }
        C->ymin = lo; C->ymax = hi;
    }
}
int ter_png(Terra *T, const unsigned char *b, size_t len) {
    int w, h, n; float *g = NULL;
    if (stbi_is_16_bit_from_memory(b, (int)len)) {
        unsigned short *p = stbi_load_16_from_memory(b, (int)len, &w, &h, &n, 1); if (!p) return 0;
        g = jb_alloc(sizeof(float) * w * h); for (long k = 0; k < (long)w * h; k++) g[k] = p[k] / 65535.0f; stbi_image_free(p);
    } else {
        unsigned char *p = stbi_load_from_memory(b, (int)len, &w, &h, &n, 1); if (!p) return 0;
        g = jb_alloc(sizeof(float) * w * h); for (long k = 0; k < (long)w * h; k++) g[k] = p[k] / 255.0f; stbi_image_free(p);
    }
    for (int j = 0; j < T->nz; j++) for (int i = 0; i < T->nx; i++) {   /* 격자 ↔ 그림 크기가 다르면 쌍선형 */
        double fx = T->nx > 1 ? (double)i * (w - 1) / (T->nx - 1) : 0, fy = T->nz > 1 ? (double)j * (h - 1) / (T->nz - 1) : 0;
        int x0 = (int)fx, y0 = (int)fy, x1 = x0 + 1 < w ? x0 + 1 : x0, y1 = y0 + 1 < h ? y0 + 1 : y0; double u = fx - x0, v = fy - y0;
        double a = g[(size_t)y0 * w + x0] * (1 - u) + g[(size_t)y0 * w + x1] * u, c = g[(size_t)y1 * w + x0] * (1 - u) + g[(size_t)y1 * w + x1] * u;
        T->h[(size_t)j * T->nx + i] = (float)((a * (1 - v) + c * v) * T->ext[1]);
    }
    free(g); ter_dirty(T, 0, 0, T->nx - 1, T->nz - 1); return 1;
}
/* ---- 노이즈 (펄린 · 옥타브 6 · rough = 옥타브마다 남는 몫 0.3 ~ 0.7) ---- */
static unsigned char PERM[512];
static void permSeed(int seed) {
    unsigned s = (unsigned)seed * 2654435761u + 12345u; for (int i = 0; i < 256; i++) PERM[i] = (unsigned char)i;
    for (int i = 255; i > 0; i--) { s = s * 1103515245u + 12345u; int j = (int)((s >> 8) % (unsigned)(i + 1)); unsigned char t = PERM[i]; PERM[i] = PERM[j]; PERM[j] = t; }
    for (int i = 0; i < 256; i++) PERM[256 + i] = PERM[i];
}
static double grad2(int h, double x, double y) { switch (h & 7) { case 0: return x + y; case 1: return x - y; case 2: return -x + y; case 3: return -x - y; case 4: return x; case 5: return -x; case 6: return y; default: return -y; } }
static double fade(double t) { return t * t * t * (t * (t * 6 - 15) + 10); }
static double perlin(double x, double y) {
    int X = (int)floor(x) & 255, Y = (int)floor(y) & 255; x -= floor(x); y -= floor(y); double u = fade(x), v = fade(y);
    int a = PERM[X] + Y, b = PERM[X + 1] + Y;
    double n00 = grad2(PERM[a], x, y), n10 = grad2(PERM[b], x - 1, y), n01 = grad2(PERM[a + 1], x, y - 1), n11 = grad2(PERM[b + 1], x - 1, y - 1);
    return (n00 + (n10 - n00) * u) * (1 - v) + (n01 + (n11 - n01) * u) * v;
}
void ter_noise(Terra *T, int seed, double rough) {
    if (rough < 0) rough = 0; if (rough > 1) rough = 1;
    permSeed(seed); double per = 0.3 + 0.4 * rough, base = 3.0, mn = 1e30, mx = -1e30;
    double ox = (seed & 1023) * 0.618, oz = ((seed >> 10) & 1023) * 0.382;
    for (int j = 0; j < T->nz; j++) for (int i = 0; i < T->nx; i++) {
        double x = (double)i / (T->nx - 1) * base + ox, z = (double)j / (T->nz - 1) * base * T->ext[2] / (T->ext[0] > 0 ? T->ext[0] : 1) + oz, a = 1, f = 1, s = 0;
        for (int o = 0; o < 6; o++) { s += a * perlin(x * f, z * f); a *= per; f *= 2.03; }
        T->h[(size_t)j * T->nx + i] = (float)s; if (s < mn) mn = s; if (s > mx) mx = s;
    }
    double k = mx - mn > 1e-12 ? T->ext[1] / (mx - mn) : 0;
    for (long q = 0; q < (long)T->nx * T->nz; q++) T->h[q] = (float)((T->h[q] - mn) * k);
    ter_dirty(T, 0, 0, T->nx - 1, T->nz - 1);
}
/* 월드 잡음 (tra.setWorldNoise) — 세계 좌표 그대로라 타일 경계가 이어짐 · 0 ~ 1 · 표를 따로 둠 (굽기 스레드가 PERM 을 읽음) */
static unsigned char WPERM[512]; static int WP_SEED = -2147483647 - 1, WP_ON;
static double wperlin(double x, double y) {
    int X = (int)floor(x) & 255, Y = (int)floor(y) & 255; x -= floor(x); y -= floor(y); double u = fade(x), v = fade(y);
    int a = WPERM[X] + Y, b = WPERM[X + 1] + Y;
    double n00 = grad2(WPERM[a], x, y), n10 = grad2(WPERM[b], x - 1, y), n01 = grad2(WPERM[a + 1], x, y - 1), n11 = grad2(WPERM[b + 1], x - 1, y - 1);
    return (n00 + (n10 - n00) * u) * (1 - v) + (n01 + (n11 - n01) * u) * v;
}
double ter_wnoise(int seed, double rough, double fq, double x, double z) {   /* fq = 세계 단위마다 바탕 주기 수 */
    if (!WP_ON || seed != WP_SEED) {
        unsigned s = (unsigned)seed * 2654435761u + 12345u; for (int i = 0; i < 256; i++) WPERM[i] = (unsigned char)i;
        for (int i = 255; i > 0; i--) { s = s * 1103515245u + 12345u; int j = (int)((s >> 8) % (unsigned)(i + 1)); unsigned char t = WPERM[i]; WPERM[i] = WPERM[j]; WPERM[j] = t; }
        for (int i = 0; i < 256; i++) WPERM[256 + i] = WPERM[i]; WP_SEED = seed; WP_ON = 1;
    }
    if (rough < 0) rough = 0; if (rough > 1) rough = 1;
    double per = 0.3 + 0.4 * rough, a = 1, f = 1, s = 0, as = 0, ox = (seed & 1023) * 0.618, oz = ((seed >> 10) & 1023) * 0.382;
    for (int o = 0; o < 6; o++) { s += a * wperlin(x * fq * f + ox + o * 17.3, z * fq * f + oz - o * 11.9); as += a; a *= per; f *= 2.03; }
    double v = 0.5 + 0.75 * s / as; return v < 0 ? 0 : v > 1 ? 1 : v;
}
int ter_at(const Terra *T, double x, double z, double *y, double *n) {
    double fx = (x - T->lo[0]) / T->dx, fz = (z - T->lo[2]) / T->dz;
    if (!(fx >= 0 && fz >= 0 && fx <= T->nx - 1 && fz <= T->nz - 1)) return 0;
    int i = (int)fx, j = (int)fz; if (i > T->nx - 2) i = T->nx - 2; if (j > T->nz - 2) j = T->nz - 2;
    double u = fx - i, v = fz - j, h00 = H(T, i, j), h10 = H(T, i + 1, j), h01 = H(T, i, j + 1), h11 = H(T, i + 1, j + 1), hh;
    if (u + v <= 1) hh = h00 + (h10 - h00) * u + (h01 - h00) * v; else hh = h11 + (h01 - h11) * (1 - u) + (h10 - h11) * (1 - v);
    if (y) *y = T->lo[1] + hh;
    if (n) {   /* 꼭짓점 법선의 쌍선형 (공이 칸 모서리에서 튀지 않게) */
        const float *a = T->n[(size_t)j * T->nx + i], *b = T->n[(size_t)j * T->nx + i + 1], *c = T->n[(size_t)(j + 1) * T->nx + i], *d = T->n[(size_t)(j + 1) * T->nx + i + 1];
        double L = 0; for (int q = 0; q < 3; q++) { n[q] = (a[q] * (1 - u) + b[q] * u) * (1 - v) + (c[q] * (1 - u) + d[q] * u) * v; L += n[q] * n[q]; }
        L = sqrt(L); if (L > 1e-12) for (int q = 0; q < 3; q++) n[q] /= L; else { n[0] = n[2] = 0; n[1] = 1; }
    }
    return 1;
}
/* ---- 조각 (붓) — 반지름 안 꼭짓점에 코사인 감쇠 ---- */
#define BRUSH(T, x, z, r, BODY) do { \
    int i0 = (int)floor(((x) - (r) - T->lo[0]) / T->dx), i1 = (int)ceil(((x) + (r) - T->lo[0]) / T->dx), j0 = (int)floor(((z) - (r) - T->lo[2]) / T->dz), j1 = (int)ceil(((z) + (r) - T->lo[2]) / T->dz); \
    if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 > T->nx - 1) i1 = T->nx - 1; if (j1 > T->nz - 1) j1 = T->nz - 1; if (i0 > i1 || j0 > j1) break; \
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) { double ddx = T->lo[0] + i * T->dx - (x), ddz = T->lo[2] + j * T->dz - (z), d = sqrt(ddx * ddx + ddz * ddz); if (d >= (r)) continue; \
        double f = 0.5 * (1 + cos(M_PI * d / (r))); size_t q = (size_t)j * T->nx + i; (void)q; BODY; } \
    ter_dirty(T, i0, j0, i1, j1); } while (0)
static float clampH(const Terra *T, double y) { return (float)(y < 0 ? 0 : y > T->ext[1] ? T->ext[1] : y); }
void ter_raise(Terra *T, double x, double z, double r, double amt) { BRUSH(T, x, z, r, T->h[q] = clampH(T, T->h[q] + amt * f)); }
void ter_flatten(Terra *T, double x, double z, double r, double y) { double t = y - T->lo[1]; BRUSH(T, x, z, r, T->h[q] = clampH(T, T->h[q] + (t - T->h[q]) * f)); }
void ter_smooth(Terra *T, double x, double z, double r, double k) {   /* 붓 범위 (+1 칸) 만 복사 — 전에는 부를 때마다 높이 전체 (4097² = 64 MB) 를 복사했음 */
    int i0 = (int)floor((x - r - T->lo[0]) / T->dx) - 1, i1 = (int)ceil((x + r - T->lo[0]) / T->dx) + 1, j0 = (int)floor((z - r - T->lo[2]) / T->dz) - 1, j1 = (int)ceil((z + r - T->lo[2]) / T->dz) + 1;
    if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 > T->nx - 1) i1 = T->nx - 1; if (j1 > T->nz - 1) j1 = T->nz - 1; if (i0 > i1 || j0 > j1) return;
    int bw = i1 - i0 + 1, bh = j1 - j0 + 1; float *o = jb_alloc(sizeof(float) * bw * bh);
    for (int j = 0; j < bh; j++) memcpy(o + (size_t)j * bw, T->h + (size_t)(j0 + j) * T->nx + i0, sizeof(float) * bw);
    #define O(i, j) o[(size_t)(((j) < j0 ? j0 : (j) > j1 ? j1 : (j)) - j0) * bw + (((i) < i0 ? i0 : (i) > i1 ? i1 : (i)) - i0)]
    BRUSH(T, x, z, r, { double av = (O(i - 1, j) + O(i + 1, j) + O(i, j - 1) + O(i, j + 1) + O(i - 1, j - 1) + O(i + 1, j - 1) + O(i - 1, j + 1) + O(i + 1, j + 1) + O(i, j)) / 9; double o0 = O(i, j); T->h[q] = clampH(T, o0 + (av - o0) * f * k); });
    #undef O
    free(o);
}
void ter_set(Terra *T, double x, double z, double y) {
    int i = (int)floor((x - T->lo[0]) / T->dx + 0.5), j = (int)floor((z - T->lo[2]) / T->dz + 0.5);
    if (i < 0 || j < 0 || i >= T->nx || j >= T->nz) return;
    T->h[(size_t)j * T->nx + i] = clampH(T, y - T->lo[1]); ter_dirty(T, i, j, i, j);
}
void ter_paint(Terra *T, int L, double x, double z, double r, double k) {   /* 겹 L 의 몫을 k × 감쇠만큼 올리고 다른 겹은 그만큼 줄임 (합 ≤ 255) */
    if (!T->paint) T->paint = jb_calloc((size_t)T->nx * T->nz * 8);
    BRUSH(T, x, z, r, { unsigned char *p = T->paint + q * 8; double a = k * f; if (a > 1) a = 1;
        for (int m = 0; m < 8; m++) p[m] = (unsigned char)(m == L ? p[m] * (1 - a) + 255 * a + 0.5 : p[m] * (1 - a) + 0.5);
        int s = 0; for (int m = 0; m < 8; m++) s += p[m]; if (s > 255) p[L] -= (unsigned char)(s - 255); });
}
static void tintPx(unsigned char *p, const int *rgb, double a) {   /* 색을 rgb 쪽으로 a 만큼 · 몫 (p[3]) 은 늘어남 */
    if (a > 1) a = 1; if (a <= 0) return; double A = p[3] / 255.0;
    for (int e = 0; e < 3; e++) p[e] = (unsigned char)(p[e] + (rgb[e] - p[e]) * (A > 0 ? a : 1) + 0.5);
    p[3] = (unsigned char)((A + (1 - A) * a) * 255 + 0.5);
}
void ter_grass_tint(Terra *T, double x, double z, double r, const int *rgb, double k) {   /* 풀 색을 그 자리만 rgb 쪽으로 (흰색 = 되돌림) */
    if (!T->gtint) T->gtint = jb_calloc((size_t)T->nx * T->nz * 4);
    BRUSH(T, x, z, r, tintPx(T->gtint + q * 4, rgb, k * f)); T->gmod++;
}
void ter_grass_scale(Terra *T, double x, double z, double r, double s) {   /* 풀 키 배율을 그 자리만 s 쪽으로 (0 = 풀 없음) */
    if (!T->gsc) { size_t n = (size_t)T->nx * T->nz; T->gsc = jb_alloc(n * sizeof(float)); for (size_t q = 0; q < n; q++) T->gsc[q] = 1; }
    BRUSH(T, x, z, r, T->gsc[q] = (float)(T->gsc[q] + (s - T->gsc[q]) * f)); T->gmod++;
}
void ter_grass_clear(Terra *T, double x, double z, double r) {   /* 반지름 안 = 0 · 바깥 띠 (r × 0.25 · 2 이상) 에서 원래 값으로 */
    if (!T->gsc) { size_t n = (size_t)T->nx * T->nz; T->gsc = jb_alloc(n * sizeof(float)); for (size_t q = 0; q < n; q++) T->gsc[q] = 1; }
    double e = fmax(2, r * 0.25), R = r + e;
    BRUSH(T, x, z, R, { double t = (d - r) / e; double k = t <= 0 ? 0 : t * t * (3 - 2 * t); if (T->gsc[q] > k) T->gsc[q] = (float)k; (void)f; }); T->gmod++;
}
void ter_grass_mod(const Terra *T, const TerGrass *G, double fi, double fj, double *mul, double *sc) {   /* fi · fj = 격자 자리 (소수 · 네 꼭짓점을 섞음) */
    for (int e = 0; e < 3; e++) mul[e] = G && G->tset ? G->tint[e] / 255.0 : 1; *sc = 1;
    if (!T->gtint && !T->gsc) return;
    if (fi < 0) fi = 0; if (fj < 0) fj = 0; if (fi > T->nx - 1) fi = T->nx - 1; if (fj > T->nz - 1) fj = T->nz - 1;
    int i = (int)fi, j = (int)fj; if (i > T->nx - 2) i = T->nx - 2; if (j > T->nz - 2) j = T->nz - 2; if (i < 0) i = 0; if (j < 0) j = 0; double u = fi - i, v = fj - j;
    size_t q[4] = {(size_t)j * T->nx + i, (size_t)j * T->nx + i + 1, (size_t)(j + 1) * T->nx + i, (size_t)(j + 1) * T->nx + i + 1}; double w[4] = {(1 - u) * (1 - v), u * (1 - v), (1 - u) * v, u * v};
    if (T->gtint) { double m[3] = {0, 0, 0}; for (int k = 0; k < 4; k++) { const unsigned char *p = T->gtint + q[k] * 4; double a = p[3] / 255.0; for (int e = 0; e < 3; e++) m[e] += w[k] * (1 - a + a * p[e] / 255.0); } for (int e = 0; e < 3; e++) mul[e] *= m[e]; }
    if (T->gsc) { double s = 0; for (int k = 0; k < 4; k++) s += w[k] * T->gsc[q[k]]; *sc = s; }
}
/* ---- 겹 섞기 ---- */
static void layLoad(TerLay *L) {
    if (L->tried || !L->img) return; L->tried = 1;
    size_t len; const unsigned char *b = proj_bytes(L->img, &len); if (!b) return;
    int n; L->px = stbi_load_from_memory(b, (int)len, &L->w, &L->h, &n, 4);
    /* 밉맵: 2×2 평균으로 줄인 단계들 (멀리 · 흐리게 굽는 조각은 줄인 단계에서 읽음 → 같은 무늬가 촘촘히 되풀이되지 않음) */
    L->nm = 0; if (!L->px) return; L->mp[0] = L->px; L->mw[0] = L->w; L->mh[0] = L->h; L->nm = 1;
    while (L->nm < 12 && (L->mw[L->nm - 1] > 1 || L->mh[L->nm - 1] > 1)) {
        int k = L->nm, pw = L->mw[k - 1], ph = L->mh[k - 1], w = pw > 1 ? pw / 2 : 1, h = ph > 1 ? ph / 2 : 1; const unsigned char *s = L->mp[k - 1]; unsigned char *d = jb_alloc((size_t)w * h * 4);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int q = 0; q < 4; q++) { int x0 = x * 2 % pw, x1 = (x * 2 + 1) % pw, y0 = y * 2 % ph, y1 = (y * 2 + 1) % ph;
            d[((size_t)y * w + x) * 4 + q] = (unsigned char)((s[((size_t)y0 * pw + x0) * 4 + q] + s[((size_t)y0 * pw + x1) * 4 + q] + s[((size_t)y1 * pw + x0) * 4 + q] + s[((size_t)y1 * pw + x1) * 4 + q] + 2) / 4); }
        L->mp[k] = d; L->mw[k] = w; L->mh[k] = h; L->nm++;
    }
}
void ter_lay_free(TerLay *L) { for (int k = 1; k < L->nm; k++) free(L->mp[k]); L->nm = 0; free(L->px); L->px = NULL; }
static double band(double x, double a, double b, double f) {   /* a ~ b 안 = 1 · 밖으로 f 만큼 부드럽게 0 */
    if (a > b) { double t = a; a = b; b = t; }
    if (x >= a && x <= b) return 1; double d = x < a ? a - x : x - b; if (d >= f) return 0; double t = 1 - d / f; return t * t * (3 - 2 * t);
}
/* 무게를 격자 사이 아무 곳 (gi · gj = 격자 칸 단위 · 소수) 에서 — 굽기가 텍셀마다 불러 겹 경계가 격자를 따라 계단 · 마름모로 잘리지 않게
 *   y = 그 점의 세계 높이 · sl = 경사 (도) · pm = 칠한 몫 8 개 (0 ~ 255 · 꼭짓점 사이를 섞은 값 · NULL = 없음) */
static void wAt(const Terra *T, double gi, double gj, double y, double sl, const double *pm, float *w) {
    int first = -1; for (int k = 0; k < 8; k++) if (T->L[k].img && k != T->cliff1 - 1) { first = k; break; }
    for (int k = 0; k < 8; k++) w[k] = 0; if (first < 0) return;
    w[first] = 1;
    double fh = fmax(0.02 * T->ext[1], 1e-6);
    for (int k = 0; k < 8; k++) {   /* 규칙: 번호가 큰 겹이 덮음 */
        const TerLay *L = &T->L[k]; if (!L->img || !L->rule) continue;
        double a = band(y, L->h0, L->h1, fh) * band(sl, L->s0, L->s1, 3); if (a <= 0) continue;
        for (int m = 0; m < 8; m++) w[m] *= (float)(1 - a); w[k] += (float)a;
    }
    if (T->splat) {   /* 스플랫: R G B A = 겹 1 ~ 4 의 몫 (합으로 나눔 · 합이 1 보다 작으면 그만큼만 덮음) */
        double fx = T->nx > 1 ? gi * (T->sw - 1) / (T->nx - 1) : 0, fy = T->nz > 1 ? gj * (T->sh - 1) / (T->nz - 1) : 0; if (fx < 0) fx = 0; if (fy < 0) fy = 0; if (fx > T->sw - 1) fx = T->sw - 1; if (fy > T->sh - 1) fy = T->sh - 1;
        int x0 = (int)fx, y0 = (int)fy, x1 = x0 + 1 < T->sw ? x0 + 1 : x0, y1 = y0 + 1 < T->sh ? y0 + 1 : y0; double u = fx - x0, v = fy - y0, s[4], sum = 0;
        for (int c = 0; c < 4; c++) { const unsigned char *P = T->splat; s[c] = ((P[((size_t)y0 * T->sw + x0) * 4 + c] * (1 - u) + P[((size_t)y0 * T->sw + x1) * 4 + c] * u) * (1 - v) + (P[((size_t)y1 * T->sw + x0) * 4 + c] * (1 - u) + P[((size_t)y1 * T->sw + x1) * 4 + c] * u) * v) / 255; sum += s[c]; }
        if (sum > 1e-6) { double a = fmin(1, sum); for (int m = 0; m < 8; m++) w[m] *= (float)(1 - a); for (int c = 0; c < 4; c++) w[c] += (float)(a * s[c] / sum); }
    }
    if (pm) { double s = 0; for (int m = 0; m < 8; m++) s += pm[m]; if (s > 0.5) { double a = fmin(1, s / 255.0); for (int m = 0; m < 8; m++) w[m] = (float)(w[m] * (1 - a) + pm[m] / 255.0); } }
    if (T->cliff1) {   /* tra.setCliffTexture — 경사가 정한 값 이상인 벽은 맨 위에 그 그림 (옆에서 비춘 텍스쳐 · 칠하기 · 스플랫보다 위) */
        int k = T->cliff1 - 1; double a = band(sl, T->cliffS, 90, 3);
        if (a > 0) { for (int m = 0; m < 8; m++) w[m] *= (float)(1 - a); w[k] += (float)a; }
    }
    double s = 0; for (int m = 0; m < 8; m++) { if (!T->L[m].img) w[m] = 0; s += w[m]; }
    if (s > 1e-6) for (int m = 0; m < 8; m++) w[m] = (float)(w[m] / s); else w[first] = 1;
}
static void vertW(const Terra *T, int i, int j, float *w) {
    size_t q = (size_t)j * T->nx + i; double pm[8], *pp = NULL;
    if (T->paint) { const unsigned char *p = T->paint + q * 8; for (int m = 0; m < 8; m++) pm[m] = p[m]; pp = pm; }
    wAt(T, i, j, T->lo[1] + T->h[q], acos(fmin(1, fmax(-1, T->n[q][1]))) * 180 / M_PI, pp, w);
}
static inline double ffl(double x) { double t = (double)(long long)x; return t > x ? t - 1 : t; }   /* floor 를 libm 부르지 않고 (굽기에서 가장 자주 불림) */
static inline void layLevel(const unsigned char *px, int W, int H, double u, double v, double *c) {   /* 한 단계: 반복 + 쌍선형 */
    double x = (u - ffl(u)) * W - 0.5, y = (v - ffl(v)) * H - 0.5; int x0 = (int)(x + 1.0) - 1, y0 = (int)(y + 1.0) - 1; double a = x - x0, b = y - y0;   /* x ≥ −0.5 → 자름으로 floor */
    int x1 = x0 + 1, y1 = y0 + 1;
    if (!(W & (W - 1)) && !(H & (H - 1))) { x0 &= W - 1; x1 &= W - 1; y0 &= H - 1; y1 &= H - 1; }   /* 2 의 거듭제곱 (내장 · 밉맵 단계) = 나머지 대신 마스크 */
    else { if (x0 < 0) x0 += W; if (y0 < 0) y0 += H; if (x1 >= W) x1 -= W; if (y1 >= H) y1 -= H; if (x0 >= W) x0 -= W; if (y0 >= H) y0 -= H; }
    const unsigned char *p00 = px + ((size_t)y0 * W + x0) * 4, *p10 = px + ((size_t)y0 * W + x1) * 4, *p01 = px + ((size_t)y1 * W + x0) * 4, *p11 = px + ((size_t)y1 * W + x1) * 4;
    for (int q = 0; q < 3; q++) c[q] = (p00[q] * (1 - a) + p10[q] * a) * (1 - b) + (p01[q] * (1 - a) + p11[q] * a) * b;
}
static inline void laySampleL(const TerLay *L, double u, double v, double lod, double *c) {   /* 밉맵 단계 사이 (삼선형) */
    if (lod <= 0 || L->nm < 2) { layLevel(L->px, L->w, L->h, u, v, c); return; }
    if (lod >= L->nm - 1) { int k = L->nm - 1; layLevel(L->mp[k], L->mw[k], L->mh[k], u, v, c); return; }
    int k = (int)lod; double f = lod - k, c2[3];
    if (f < 1.0 / 64) { layLevel(L->mp[k], L->mw[k], L->mh[k], u, v, c); return; }   /* 두 단계 사이가 거의 끝이면 한 단계만 (차이 < 1.6 %) */
    if (f > 63.0 / 64) { layLevel(L->mp[k + 1], L->mw[k + 1], L->mh[k + 1], u, v, c); return; }
    layLevel(L->mp[k], L->mw[k], L->mh[k], u, v, c); layLevel(L->mp[k + 1], L->mw[k + 1], L->mh[k + 1], u, v, c2);
    for (int q = 0; q < 3; q++) c[q] += (c2[q] - c[q]) * f;
}
static inline void laySample(const TerLay *L, double u, double v, double *c) { layLevel(L->px, L->w, L->h, u, v, c); }
static int grassAvg(TerGrass *G) {   /* 풀잎 그림의 평균 색 (알파 가중) */
    if (G->avgok) return G->avgok > 0; int w, h; const unsigned char *px = ter_grass_px(G, &w, &h); G->avgok = -1; if (!px) return 0;
    double sc[3] = {0, 0, 0}, sa = 0; for (long q = 0; q < (long)w * h; q++) { double al = px[q * 4 + 3]; for (int e = 0; e < 3; e++) sc[e] += px[q * 4 + e] * al; sa += al; }
    if (sa <= 0) return 0; for (int e = 0; e < 3; e++) G->avg[e] = (float)(sc[e] / sa); G->avgok = 1; return 1;
}
void ter_grass_far(Terra *T, int cx, int cz, unsigned char *out) {
    /* 덮임 = Σ 겹 몫 × min(1, 촘촘함 / 3) × min(1, 키 배율) — 0.2 이하 = 0 · 0.45 이상 = 다 (「일정 이상 쌓인 땅」) */
    int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
    int ok[8] = {0}, any = 0; for (int g = 0; g < 8; g++) { TerGrass *G = &T->G[g]; ok[g] = G->dens > 0 && G->layer >= 0 && G->layer <= 7 && grassAvg(G); any |= ok[g]; }
    for (int j = 0; j <= chh; j++) for (int i = 0; i <= cw; i++) {
        unsigned char *o = out + ((size_t)j * (cw + 1) + i) * 4; o[0] = o[1] = o[2] = o[3] = 0; if (!any) continue;
        float W8[8]; vertW(T, ia + i, ja + j, W8); double cov = 0, c[3] = {0, 0, 0};
        for (int g = 0; g < 8; g++) if (ok[g]) { TerGrass *G = &T->G[g]; double mul[3], sc; ter_grass_mod(T, G, ia + i, ja + j, mul, &sc); double k = W8[G->layer] * fmin(1, G->dens / 3) * fmin(1, sc); if (k <= 0) continue;
            cov += k; for (int e = 0; e < 3; e++) c[e] += k * G->avg[e] * mul[e]; }
        if (cov <= 0) continue; double a = (cov - 0.2) / 0.25; if (a <= 0) continue; if (a > 1) a = 1; a = a * a * (3 - 2 * a);
        for (int e = 0; e < 3; e++) o[e] = (unsigned char)fmin(255, c[e] / cov * 1.05 + 0.5); o[3] = (unsigned char)(a * 255 + 0.5);
    }
}
static void *volatile TB_JOBX; static volatile int TB_ABT;   /* 뒤 스레드가 굽는 중인 일 · 1 = 그만 (지형을 바꾸는 명령이 끝까지 기다리지 않게) */
typedef struct { double tw, lodK[8]; const float *NZ; Terra *T; int ia, ja, cw, chh, res, r0, g0, b0, anyImg; unsigned char *out; const float *W; double gt[8][4]; int perTx, sg; const float *Wf; double avgL[8], hbD; } BkX;
int TER_SQUARE;   /* tra.setSquareMode — 겹 그림 경계를 칸 단위로 (칸마다 몫이 가장 큰 겹 하나 · 섞지 않음) */
static void bkRows(void *cx_, int y0, int y1) {   /* 굽기: 텍셀 줄 y0 ~ y1 (일꾼 스레드에서 나눠 · 읽기만) */
    BkX *X = cx_; Terra *T = X->T; int ia = X->ia, ja = X->ja, cw = X->cw, chh = X->chh, res = X->res, r0 = X->r0, g0 = X->g0, b0 = X->b0; unsigned char *out = X->out; const float *W = X->W; double (*gt)[4] = X->gt;
    for (int ty = y0; ty < y1; ty++) { if (TB_ABT && X == TB_JOBX) return; for (int tx = 0; tx < res; tx++) {
        double fi = (tx + 0.5) / res * cw, fj = (ty + 0.5) / res * chh; int i = (int)fi, j = (int)fj; if (i > cw - 1) i = cw - 1; if (j > chh - 1) j = chh - 1;
        double u = fi - i, v = fj - j; const float *a = W + (j * (cw + 1) + i) * 8, *b = a + 8, *c = a + (cw + 1) * 8, *d = c + 8;
        double wx = T->lo[0] + (ia + fi) * T->dx, wz = T->lo[2] + (ja + fj) * T->dz, col[3] = {0, 0, 0};
        /* 가파른 곳: 위에서만 비추면 텍스쳐가 세로로 늘어남 → 세 방향 (위 · 옆 x · 옆 z) 에서 비춘 것을 법선으로 섞음 (triplanar) */
        size_t q00 = (size_t)(ja + j) * T->nx + ia + i, q01 = q00 + T->nx; double nn[3], wy = 0;
        for (int e = 0; e < 3; e++) nn[e] = (T->n[q00][e] * (1 - u) + T->n[q00 + 1][e] * u) * (1 - v) + (T->n[q01][e] * (1 - u) + T->n[q01 + 1][e] * u) * v;
        double bxw = nn[0] * nn[0], byw = nn[1] * nn[1], bzw = nn[2] * nn[2]; bxw *= bxw; byw *= byw; bzw *= bzw; double bs = bxw + byw + bzw + 1e-12; bxw /= bs; byw /= bs; bzw /= bs;
        int tri = byw < 0.97; if (tri) wy = T->lo[1] + (T->h[q00] * (1 - u) + T->h[q00 + 1] * u) * (1 - v) + (T->h[q01] * (1 - u) + T->h[q01 + 1] * u) * v;
        float wt[8];   /* 규칙 · 스플랫이 있으면 칸을 SG × SG 로 나눈 촘촘한 무게표 (bkSetup) 를 섞음 — 꼭짓점 무게만 섞으면 경계가 격자 모양 (계단 · 마름모) 이 됨 */
        if (X->Wf) { int sg = X->sg, sw = cw * sg + 1; double gx = fi * sg, gz = fj * sg; int i2 = (int)gx, j2 = (int)gz; if (i2 > cw * sg - 1) i2 = cw * sg - 1; if (j2 > chh * sg - 1) j2 = chh * sg - 1;
            double u2 = gx - i2, v2 = gz - j2; const float *A = X->Wf + ((size_t)j2 * sw + i2) * 8, *B = A + 8, *Cc = A + (size_t)sw * 8, *D = Cc + 8;
            for (int k = 0; k < 8; k++) wt[k] = (float)((A[k] * (1 - u2) + B[k] * u2) * (1 - v2) + (Cc[k] * (1 - u2) + D[k] * u2) * v2); }
        else for (int k = 0; k < 8; k++) wt[k] = (float)((a[k] * (1 - u) + b[k] * u) * (1 - v) + (c[k] * (1 - u) + d[k] * u) * v);
        if (TER_SQUARE) { int bk = 0; double bw = -1; for (int k = 0; k < 8; k++) { double m = a[k] + b[k] + c[k] + d[k]; if (m > bw) { bw = m; bk = k; } } for (int k = 0; k < 8; k++) wt[k] = k == bk; }   /* 칸 가운데 몫 (네 꼭짓점 평균) 이 가장 큰 겹 */
        double sk[8][3]; int nk = 0, kk[8];
        for (int k = 0; k < 8; k++) {
            double w = wt[k]; if (w < 0.004) continue;
            const TerLay *L = &T->L[k]; double s[3];
            if (L->px && L->w > 0) {
                double tl = L->tile > 1e-9 ? L->tile : 1, lod = X->lodK[k];   /* 굽는 텍셀 하나가 덮는 그림 텍셀 수 → 밉맵 단계 (+1 = 더 세게 · 조각마다 한 번 셈) */
                laySampleL(L, wx / tl, wz / tl, lod, s);
                {   /* 되풀이 깨기: 3.4 배 큰 · 비튼 무늬를 섞고 (주기가 겹치지 않음) 아주 느린 잡음으로 밝기를 바꿈 */
                    double s2[3], ru = (wx * 0.80 - wz * 0.60) / (tl * 3.4), rv = (wx * 0.60 + wz * 0.80) / (tl * 3.4); laySampleL(L, ru + 0.37, rv + 0.71, lod - 1.77, s2);
                    const float *na = X->NZ + (j * (cw + 1) + i) * 16 + k * 2, *nb = na + 16, *nc = na + (cw + 1) * 16, *nd = nc + 16;   /* 느린 잡음은 꼭짓점에서 한 번 (텍셀마다 perlin 을 부르지 않음) */
                    double nz = (na[0] * (1 - u) + nb[0] * u) * (1 - v) + (nc[0] * (1 - u) + nd[0] * u) * v, mx = 0.35 + 0.25 * nz, br = 1 + 0.12 * ((na[1] * (1 - u) + nb[1] * u) * (1 - v) + (nc[1] * (1 - u) + nd[1] * u) * v);
                    for (int e = 0; e < 3; e++) s[e] = (s[e] * (1 - mx) + s2[e] * mx) * br;
                }
                if (tri) { double sx[3], sz[3];   /* 몫이 0.4 % 아래인 옆면은 읽지 않음 (그 몫은 윗면 색으로) */
                    if (bxw > 0.004) laySampleL(L, wz / tl, -wy / tl, lod, sx); else for (int e = 0; e < 3; e++) sx[e] = s[e];
                    if (bzw > 0.004) laySampleL(L, wx / tl, -wy / tl, lod, sz); else for (int e = 0; e < 3; e++) sz[e] = s[e];
                    for (int e = 0; e < 3; e++) s[e] = s[e] * byw + sx[e] * bxw + sz[e] * bzw; }
            } else { s[0] = r0; s[1] = g0; s[2] = b0; }
            if (gt[k][3] > 0) { double lm[3] = {1, 1, 1}, ls = 1, gm = gt[k][3];
                if (T->gtint || T->gsc) { ter_grass_mod(T, NULL, ia + fi, ja + fj, lm, &ls); gm *= fmin(1, fmax(0, ls)); }   /* tintGrass · scaleGrass 도 땅 색에 */
                for (int e = 0; e < 3; e++) s[e] += (gt[k][e] * lm[e] - s[e]) * gm; }
            for (int q = 0; q < 3; q++) sk[nk][q] = s[q]; kk[nk++] = k;
        }
        if (nk > 1 && X->hbD > 0) {   /* 높이 섞기: 겹마다 무늬의 밝기 차 (그 겹 평균보다 밝은 = 튀어나온 곳) 를 무게에 더해, 가장 높은 것에서 hbD 안쪽만 남김 → 경계가 무늬 (돌 틈 · 눈 덩이) 를 따라 깔끔하게 갈림 */
            double v8[8], mx = -1e9, bs = 0;
            for (int n = 0; n < nk; n++) { double l = (0.3 * sk[n][0] + 0.59 * sk[n][1] + 0.11 * sk[n][2]) / 255 - X->avgL[kk[n]]; v8[n] = wt[kk[n]] + 0.45 * l; if (v8[n] > mx) mx = v8[n]; }
            for (int n = 0; n < nk; n++) { v8[n] = v8[n] - (mx - X->hbD); if (v8[n] < 0) v8[n] = 0; bs += v8[n]; }
            if (bs > 1e-9) for (int n = 0; n < nk; n++) for (int q = 0; q < 3; q++) col[q] += v8[n] / bs * sk[n][q];
        } else for (int n = 0; n < nk; n++) for (int q = 0; q < 3; q++) col[q] += wt[kk[n]] * sk[n][q];
        if (!X->anyImg) { col[0] = r0; col[1] = g0; col[2] = b0; }
        unsigned char *o = out + ((size_t)ty * res + tx) * 4;
        for (int q = 0; q < 3; q++) o[q] = (unsigned char)(col[q] < 0 ? 0 : col[q] > 255 ? 255 : col[q] + 0.5); o[3] = 255;
    }
    }
}
static void bkSetup(Terra *T, int cx, int cz, int res, unsigned char *out, BkX *Xp) {   /* 굽기 준비 (무게 · 잡음 표) — 줄 굽기는 bkRows */
    /* 풀이 자라는 겹은 땅 색을 풀잎 평균 색 쪽으로 (풀이 성겨지는 먼 곳 · 풀 거리 밖에서도 풀밭으로 보이게) */
    double gt[8][4]; memset(gt, 0, sizeof gt);
    for (int g = 0; g < 8; g++) { TerGrass *G = &T->G[g]; if (!(G->dens > 0) || G->layer < 0 || G->layer > 7) continue; int w, h; const unsigned char *px = ter_grass_px(G, &w, &h); if (!px) continue;
        double sc[3] = {0, 0, 0}, sa = 0; for (long q = 0; q < (long)w * h; q++) { double al = px[q * 4 + 3]; for (int e = 0; e < 3; e++) sc[e] += px[q * 4 + e] * al; sa += al; }
        if (sa <= 0) continue; double m = 0.65 * fmin(1, G->dens / 3); for (int e = 0; e < 3; e++) gt[G->layer][e] = sc[e] / sa * 1.05 * (G->tset ? G->tint[e] / 255.0 : 1); gt[G->layer][3] = fmax(gt[G->layer][3], m); }
    int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
    int nv = (cw + 1) * (chh + 1); float *W = jb_alloc(sizeof(float) * 8 * nv);   /* 굽기는 뒤 스레드에서도 돌므로 static 버퍼 없음 */
    for (int k = 0; k < 8; k++) layLoad(&T->L[k]);
    for (int j = 0; j <= chh; j++) for (int i = 0; i <= cw; i++) vertW(T, ia + i, ja + j, W + (j * (cw + 1) + i) * 8);
    float *NZ = jb_alloc(sizeof(float) * 16 * nv);
    for (int j = 0; j <= chh; j++) for (int i = 0; i <= cw; i++) { double wx = T->lo[0] + (ia + i) * T->dx, wz = T->lo[2] + (ja + j) * T->dz; float *z = NZ + (j * (cw + 1) + i) * 16;
        for (int k = 0; k < 8; k++) { double tl = T->L[k].tile > 1e-9 ? T->L[k].tile : 1; if (!T->L[k].px) { z[k * 2] = z[k * 2 + 1] = 0; continue; }
            z[k * 2] = (float)perlin(wx / (tl * 7.3) + k * 13.1, wz / (tl * 7.3) - k * 7.7); z[k * 2 + 1] = (float)perlin(wx / (tl * 17.0) - 31.4, wz / (tl * 17.0) + k * 5.3); } }
    int r0, g0, b0; { const char *x = T->color[0] == '#' ? T->color + 1 : T->color; unsigned v = (unsigned)strtoul(x, NULL, 16); if (strlen(x) == 3) { r0 = (v >> 8 & 15) * 17; g0 = (v >> 4 & 15) * 17; b0 = (v & 15) * 17; } else { r0 = v >> 16 & 255; g0 = v >> 8 & 255; b0 = v & 255; } }
    BkX X; X.NZ = NZ; X.tw = fmax(cw * T->dx, chh * T->dz) / res; for (int k = 0; k < 8; k++) { const TerLay *L = &T->L[k]; double tl = L->tile > 1e-9 ? L->tile : 1; if (L->px) { double r_ = log2(fmax(X.tw * L->w / tl, 1e-9)); { static int blur = -1; if (blur < 0) blur = getenv("JDH_TEXBLUR") != NULL; X.lodK[k] = r_ + (blur ? 1.0 : 0.0) + fmax(0, r_ - 2.0); } }   /* 한 단계 더 흐리게 (+1) 뺌 · JDH_TEXBLUR=1 = 예전 */ else X.lodK[k] = 0; }   /* 먼 (낮은 해상도) 조각은 밉맵을 더 세게 → 타일 무늬가 뭉개짐 */ X.T = T; X.ia = ia; X.ja = ja; X.cw = cw; X.chh = chh; X.res = res; X.r0 = r0; X.g0 = g0; X.b0 = b0; X.out = out; X.W = W; memcpy(X.gt, gt, sizeof gt);
    X.anyImg = 0; for (int k = 0; k < 8; k++) if (T->L[k].img) X.anyImg = 1;
    { static int ob = -1; if (ob < 0) ob = getenv("JDH_OLDBLEND") != NULL;   /* 예전 (꼭짓점 무게 · 직선 섞기) */
      int rl = 0; for (int k = 0; k < 8; k++) if (T->L[k].img && T->L[k].rule) rl = 1;
      X.perTx = !ob && (rl || T->splat); X.Wf = NULL; X.sg = cw > 0 ? res / cw / 4 : 1; if (X.sg > 4) X.sg = 4;   /* 칸 하나에 텍셀 8 개 이상일 때만 (먼 · 흐린 조각은 꼭짓점 무게로 충분) */
      if (X.perTx && X.sg >= 2) { int sg = X.sg, sw = cw * sg + 1, sh = chh * sg + 1; float *Wf = jb_alloc(sizeof(float) * 8 * (size_t)sw * sh);
          for (int j2 = 0; j2 < sh; j2++) for (int i2 = 0; i2 < sw; i2++) {
              int i = i2 / sg, j = j2 / sg; if (i > cw - 1) i = cw - 1; if (j > chh - 1) j = chh - 1; double u = (double)i2 / sg - i, v = (double)j2 / sg - j;
              size_t q00 = (size_t)(ja + j) * T->nx + ia + i, q01 = q00 + T->nx; double nn[3];
              for (int e = 0; e < 3; e++) nn[e] = (T->n[q00][e] * (1 - u) + T->n[q00 + 1][e] * u) * (1 - v) + (T->n[q01][e] * (1 - u) + T->n[q01 + 1][e] * u) * v;
              double nl = sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]) + 1e-12, y = T->lo[1] + (T->h[q00] * (1 - u) + T->h[q00 + 1] * u) * (1 - v) + (T->h[q01] * (1 - u) + T->h[q01 + 1] * u) * v;
              double pm[8], *pp = NULL; if (T->paint) { const unsigned char *P0 = T->paint + q00 * 8, *P1 = P0 + 8, *P2 = T->paint + q01 * 8, *P3 = P2 + 8; for (int m = 0; m < 8; m++) pm[m] = (P0[m] * (1 - u) + P1[m] * u) * (1 - v) + (P2[m] * (1 - u) + P3[m] * u) * v; pp = pm; }
              wAt(T, ia + i + u, ja + j + v, y, acos(fmin(1, fmax(-1, nn[1] / nl))) * 180 / M_PI, pp, Wf + ((size_t)j2 * sw + i2) * 8); }
          X.Wf = Wf; }
      for (int k = 0; k < 8; k++) { const TerLay *L = &T->L[k]; X.avgL[k] = 0.5; if (L->px && L->nm > 0) { const unsigned char *m = L->mp[L->nm - 1]; X.avgL[k] = (0.3 * m[0] + 0.59 * m[1] + 0.11 * m[2]) / 255; } }
      double lv = 0; for (int k = 0; k < 8; k++) if (X.lodK[k] > lv) lv = X.lodK[k];
      X.hbD = ob ? 0 : 0.10 + 0.08 * fmin(1, fmax(0, lv - 2) / 4); }   /* 먼 (흐리게 굽는) 조각은 경계를 조금 넓게 (가물거림 없게) */
    *Xp = X;
}
#include <time.h>
static double bkNowMs(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }   /* 개발용 JDH_BAKEBENCH (굽기 속도) */
/* (코어 몫 자동) 뒤 굽기 스레드는 화면이 밀리는 동안 (render.c frPressure) 일꾼 스레드를 빌리지 않고 혼자 16 줄씩 굽고, 코어가 2 개 이하면 그만큼 쉼 (반반) — 그리는 스레드가 코어를 받도록
 *   (우선순위를 낮추면 코어가 적은 PC 에서 아예 못 돌아 멈추던 것 대신 · 몫으로 나눔) · JDH_NOBAKESHARE=1 끔 */
static JB_TLS int TB_SELF;
typedef struct { void *X; int y0; } BkOff;
static void bkRowsOff(void *c, int a, int b) { BkOff *o = c; bkRows(o->X, o->y0 + a, o->y0 + b); }
extern int rd_frame_press(void);
static void bkRun(int res, void *X) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOBAKESHARE") != NULL;
    if (off || !TB_SELF || !rd_frame_press()) { jb_pfor(res, bkRows, X, 63); return; }
    for (int y = 0; y < res; y += 16) {
        int y1 = y + 16 < res ? y + 16 : res; double t0 = bkNowMs(); bkRows(X, y, y1);
        if (rd_frame_press()) { if (jb_core_count() > 2) continue; double d = bkNowMs() - t0; if (d > 4) d = 4; if (d > 0.05) { struct timespec s = {0, (long)(d * 1e6)}; nanosleep(&s, NULL); } }
        else if (y1 < res) { jb_pfor(res - y1, bkRowsOff, &(BkOff){X, y1}, 63); break; }   /* 밀림이 풀리면 나머지는 다시 나눠서 */
    }
}
void ter_bake(Terra *T, int cx, int cz, int res, unsigned char *out) { static int bb = -1; static double bt; static long bn, bc; if (bb < 0) bb = getenv("JDH_BAKEBENCH") != NULL; double b0_ = bb ? bkNowMs() : 0; BkX X; bkSetup(T, cx, cz, res, out, &X); if (TB_SELF) TB_JOBX = &X; bkRun(res, &X); if (TB_SELF) TB_JOBX = NULL; free((void *)X.W); free((void *)X.NZ); free((void *)X.Wf);  if (bb) { bt += bkNowMs() - b0_; bn += (long)res * res; if (++bc % 100 == 0) fprintf(stderr, "[bake] %ld 번 · %.1f ns/텍셀\n", bc, bt * 1e6 / bn); } }
void ter_bake_prep(Terra *T) {   /* 굽기 전에 본 스레드에서: 겹 그림 · 풀잎 그림 읽기 (뒤 스레드가 늦게 읽다 겹치지 않게) */
    for (int k = 0; k < 8; k++) layLoad(&T->L[k]);
    for (int g = 0; g < 8; g++) if (T->G[g].dens > 0) { int w, h; ter_grass_px(&T->G[g], &w, &h); }
}
/* 뒤 스레드 굽기 (Sodium 처럼 조각 만들기를 그리기와 떼어 냄): 본 스레드는 요청만 · 다 된 것만 올림 · 그동안은 있는 (흐린) 그림
 *   지형을 바꾸거나 지우는 명령 (terCall · ter_free) 은 ter_bake_pause 로 굽는 중인 일이 끝나길 기다리고 새 일을 멈춤 (다음 그리기에서 다시 풀림) */
#define TBQ 48
typedef struct { Terra *T; int k, res, ver, st; unsigned char *px; long seen; } TBJob;   /* seen = 마지막으로 물어본 차례 (안 보이게 된 조각의 일이 칸을 막지 않게 오래된 것부터 비움) */
static long TB_TICK;
/* 다 구운 그림은 기다리는 일보다 TB_KEEP3 번 더 묻는 동안 둠 — 조각이 많은 큰 지형 (산 · 1000 조각 넘게 묻는 프레임) 에서 큐가 늘 차 있어,
 *   다 구운 2048 그림이 그 조각이 다시 묻기 전에 밀려 버려지고 다시 굽기를 되풀이함 (가까운 땅이 32 px 흐린 그림에 머묾) · JDH_TBKEEP=0 = 예전 */
#define TB_KEEP3 tbKeep3()
static long tbKeep3(void) { static long v = -1; if (v < 0) { const char *e = getenv("JDH_TBKEEP"); v = e ? atol(e) : 64L * 48; } return v; }   /* st 0 빈칸 · 1 기다림 · 2 굽는 중 · 3 다 됨 */
static TBJob TBJ[TBQ];
#if !defined(__wasm__) && !defined(__EMSCRIPTEN__) && !defined(JB_COOPBAKE)
#include <pthread.h>
static pthread_mutex_t TB_M = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t TB_C = PTHREAD_COND_INITIALIZER, TB_D = PTHREAD_COND_INITIALIZER; static int TB_ON, TB_PAUSE, TB_BUSY;
static void *tbWork(void *a) {
    TB_SELF = 1;
    jb_thread_prio(-1);   /* 뒤 굽기는 그리는 스레드보다 낮게 */
    (void)a;
    for (;;) {
        pthread_mutex_lock(&TB_M); int b = -1;
        for (;;) { b = -1; if (!TB_PAUSE) for (int i = 0; i < TBQ; i++) if (TBJ[i].st == 1 && (b < 0 || TBJ[i].res > TBJ[b].res)) b = i; if (b >= 0) break; pthread_cond_wait(&TB_C, &TB_M); }   /* 큰 (가까운) 것 먼저 */
        TBJob J = TBJ[b]; TBJ[b].st = 2; TB_BUSY = 1; pthread_mutex_unlock(&TB_M);
        unsigned char *px = jb_alloc((size_t)J.res * J.res * 4); ter_bake(J.T, J.k % J.T->cnx, J.k / J.T->cnx, J.res, px);
        pthread_mutex_lock(&TB_M); TB_BUSY = 0; int ab = TB_ABT; TB_ABT = 0; if (TBJ[b].st == 2 && TBJ[b].T && ab) { free(px); TBJ[b].st = 1; } else if (TBJ[b].st == 2 && TBJ[b].T) { TBJ[b].px = px; TBJ[b].st = 3; } else { free(px); TBJ[b].st = 0; } pthread_cond_broadcast(&TB_D); pthread_mutex_unlock(&TB_M);
    }
    return NULL;
}
void ter_bake_pause(void) { if (!TB_ON) return; pthread_mutex_lock(&TB_M); TB_PAUSE = 1; if (TB_BUSY && !getenv("JDH_BAKEWAIT")) TB_ABT = 1; while (TB_BUSY) pthread_cond_wait(&TB_D, &TB_M); pthread_mutex_unlock(&TB_M); }   /* 굽는 중이면 줄 사이에서 그만두게 하고 (일은 다시 기다림으로) 그것만 기다림 · JDH_BAKEWAIT=1 = 예전 (끝까지 기다림) */
void ter_bake_resume(void) { if (!TB_ON || !TB_PAUSE) return; pthread_mutex_lock(&TB_M); TB_PAUSE = 0; pthread_cond_signal(&TB_C); pthread_mutex_unlock(&TB_M); }
int ter_bake_poll(Terra *T, int k, int res, int ver, unsigned char **px, int *rres, int *rver) {   /* 1 = 다 된 그림 (px 넘겨받음) · 0 = 아직 (요청해 둠) · -1 = 뒤 스레드 없음 */
    if (!TB_ON) { const char *e = getenv("JDH_SYNCBAKE"); if (e && *e == '1') return -1; pthread_t t; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED); if (pthread_create(&t, &at, tbWork, NULL)) return -1; TB_ON = 1; }
    pthread_mutex_lock(&TB_M); int r = 0, fr = -1, me = -1;
    TB_TICK++; int old = -1;
    for (int i = 0; i < TBQ; i++) { if (TBJ[i].st && TBJ[i].T == T && TBJ[i].k == k) { me = i; break; } if (!TBJ[i].st && fr < 0) fr = i; if ((TBJ[i].st == 1 || TBJ[i].st == 3) && (old < 0 || TBJ[i].seen + (TBJ[i].st == 3 ? TB_KEEP3 : 0) < TBJ[old].seen + (TBJ[old].st == 3 ? TB_KEEP3 : 0))) old = i; }
    if (me < 0 && fr < 0 && old >= 0 && TB_TICK - TBJ[old].seen > 4 * TBQ + (TBJ[old].st == 3 ? TB_KEEP3 : 0)) { free(TBJ[old].px); TBJ[old].px = NULL; TBJ[old].st = 0; fr = old; }   /* 칸이 다 찼으면 오래 안 물어본 일을 비움 — 다 구운 것은 훨씬 오래 둠 */
    if (me >= 0) TBJ[me].seen = TB_TICK; else if (fr >= 0) TBJ[fr].seen = TB_TICK;
    if (me >= 0 && TBJ[me].st == 3) { *px = TBJ[me].px; *rres = TBJ[me].res; *rver = TBJ[me].ver; TBJ[me].st = 0; TBJ[me].px = NULL; r = 1; }
    else if (me >= 0 && TBJ[me].st == 1) { TBJ[me].res = res; TBJ[me].ver = ver; }
    else if (me < 0 && fr >= 0) { TBJ[fr].T = T; TBJ[fr].k = k; TBJ[fr].res = res; TBJ[fr].ver = ver; TBJ[fr].px = NULL; TBJ[fr].st = 1; pthread_cond_signal(&TB_C); }
    pthread_mutex_unlock(&TB_M); return r;
}
static void tbDrop(Terra *T) {   /* 지형을 지울 때 (멈춘 채로 부름 → 굽는 중인 일은 없음): 이 지형의 일 지우기 */
    if (!TB_ON) return; pthread_mutex_lock(&TB_M);
    for (int i = 0; i < TBQ; i++) if (TBJ[i].st && TBJ[i].T == T) { free(TBJ[i].px); TBJ[i].px = NULL; TBJ[i].T = NULL; TBJ[i].st = 0; }
    pthread_mutex_unlock(&TB_M);
}
#else
/* HTML (wasm · 스레드 없음): 뒤 스레드 대신 한 프레임에 정해진 시간만큼 줄 단위로 나눠 굽기 (큰 조각 하나를 한 번에 굽다 끊기던 것)
 *   ter_bake_step(ms) 를 프레임마다 (terDraw 처음) 부름 · 일은 큰 (가까운) 것 먼저 · 다 된 것은 poll 이 넘겨줌 */
static int TB_PAUSE; static int TB_CUR = -1; static BkX TB_X; static int TB_ROW;
static void tbAbort(void) { if (TB_CUR >= 0) { free((void *)TB_X.W); free((void *)TB_X.NZ); free((void *)TB_X.Wf); TB_CUR = -1; } }
void ter_bake_pause(void) { if (TB_CUR >= 0) { TBJob *J = &TBJ[TB_CUR]; free(J->px); J->px = NULL; J->st = 1; tbAbort(); } TB_PAUSE = 1; }
void ter_bake_resume(void) { TB_PAUSE = 0; }
void ter_bake_step(double ms) {
    if (TB_PAUSE) return; double t0 = perf_now();
    while (perf_now() - t0 < ms) {
        if (TB_CUR < 0) { int b = -1; for (int i = 0; i < TBQ; i++) if (TBJ[i].st == 1 && (b < 0 || TBJ[i].res < TBJ[b].res || (TBJ[i].res == TBJ[b].res && TBJ[i].seen > TBJ[b].seen))) b = i; if (b < 0) return;   /* 작은 것 (흐린 조각) 먼저 · 4 배씩 차례로 올라가므로 가까운 조각도 곧 선명해짐 */
            TBJob *J = &TBJ[b]; J->st = 2; J->px = jb_alloc((size_t)J->res * J->res * 4); bkSetup(J->T, J->k % J->T->cnx, J->k / J->T->cnx, J->res, J->px, &TB_X); TB_CUR = b; TB_ROW = 0; }
        TBJob *J = &TBJ[TB_CUR]; int n = 8; if (TB_ROW + n > J->res) n = J->res - TB_ROW; bkRows(&TB_X, TB_ROW, TB_ROW + n); TB_ROW += n;
        if (TB_ROW >= J->res) { J->st = 3; free((void *)TB_X.W); free((void *)TB_X.NZ); free((void *)TB_X.Wf); TB_CUR = -1; }
    }
}
int ter_bake_poll(Terra *T, int k, int res, int ver, unsigned char **px, int *rres, int *rver) {
    { const char *e = getenv("JDH_SYNCBAKE"); if (e && *e == '1') return -1; }
    int r = 0, fr = -1, me = -1;
    TB_TICK++; int old = -1;
    for (int i = 0; i < TBQ; i++) { if (TBJ[i].st && TBJ[i].T == T && TBJ[i].k == k) { me = i; break; } if (!TBJ[i].st && fr < 0) fr = i; if ((TBJ[i].st == 1 || TBJ[i].st == 3) && (old < 0 || TBJ[i].seen + (TBJ[i].st == 3 ? TB_KEEP3 : 0) < TBJ[old].seen + (TBJ[old].st == 3 ? TB_KEEP3 : 0))) old = i; }
    if (me < 0 && fr < 0 && old >= 0 && TB_TICK - TBJ[old].seen > 4 * TBQ + (TBJ[old].st == 3 ? TB_KEEP3 : 0)) { free(TBJ[old].px); TBJ[old].px = NULL; TBJ[old].st = 0; fr = old; }   /* 칸이 다 찼으면 오래 안 물어본 일을 비움 — 다 구운 것은 훨씬 오래 둠 */
    if (me >= 0) TBJ[me].seen = TB_TICK; else if (fr >= 0) TBJ[fr].seen = TB_TICK;
    if (me >= 0 && TBJ[me].st == 3) { *px = TBJ[me].px; *rres = TBJ[me].res; *rver = TBJ[me].ver; TBJ[me].st = 0; TBJ[me].px = NULL; r = 1; }
    else if (me >= 0 && TBJ[me].st == 1) { TBJ[me].res = res; TBJ[me].ver = ver; }
    else if (me < 0 && fr >= 0) { TBJ[fr].T = T; TBJ[fr].k = k; TBJ[fr].res = res; TBJ[fr].ver = ver; TBJ[fr].px = NULL; TBJ[fr].st = 1; }
    return r;
}
static void tbDrop(Terra *T) {
    if (TB_CUR >= 0 && TBJ[TB_CUR].T == T) tbAbort();
    for (int i = 0; i < TBQ; i++) if (TBJ[i].st && TBJ[i].T == T) { free(TBJ[i].px); TBJ[i].px = NULL; TBJ[i].T = NULL; TBJ[i].st = 0; }
}
#endif
#if !defined(__wasm__) && !defined(__EMSCRIPTEN__) && !defined(JB_COOPBAKE)
void ter_bake_step(double ms) { (void)ms; }
#endif
int ter_occluded(const Terra *T, const double *eye, const double *p) {   /* 눈 → p 의 선을 따라 (칸 크기마다 · 256 번까지) 지형 아래로 들어가는지 */
    double d[3] = {p[0] - eye[0], p[1] - eye[1], p[2] - eye[2]}, L = sqrt(d[0] * d[0] + d[2] * d[2]); if (L < 1e-9) return 0;
    int n = (int)(L / fmin(T->dx, T->dz)); if (n < 8) n = 8; if (n > 256) n = 256;
    double cw = TER_CH * T->dx, chh = TER_CH * T->dz, tol = 1e-3 * (1 + T->ext[1]);
    /* 선을 이 지형의 xz 사각형으로 자름 — 밖의 점은 ter_at 이 0 이라 결과는 같음 (지형이 여럿이면 대부분 선이 다른 지형 위라 256 번을 헛돌던 것) */
    double ta = 0, tb = 1; for (int a = 0; a < 2; a++) { double dd = d[a * 2], o = eye[a * 2], lo = T->lo[a * 2], hi = lo + (a ? (T->nz - 1) * T->dz : (T->nx - 1) * T->dx);
        if (fabs(dd) < 1e-12) { if (o < lo || o > hi) return 0; continue; } double t0 = (lo - o) / dd, t1 = (hi - o) / dd; if (t0 > t1) { double q = t0; t0 = t1; t1 = q; } if (t0 > ta) ta = t0; if (t1 < tb) tb = t1; }
    if (ta > tb) return 0;
    int k0 = (int)floor(ta * n); if (k0 < 1) k0 = 1; int k1 = (int)ceil(tb * n); if (k1 > n) k1 = n;
    for (int k = k0; k < k1; k++) {
        double t = (double)k / n; if (t > 0.97) break;
        double x = eye[0] + d[0] * t, y = eye[1] + d[1] * t, z = eye[2] + d[2] * t, hy;
        {   /* 조각 (32 칸) 의 가장 높은 꼭짓점보다 이 조각 안의 선이 다 위면 조각 끝까지 건너뜀 — 결과는 같음 (조각 안 땅 ≤ ymax) */
            int ci = (int)floor((x - T->lo[0]) / cw), cj = (int)floor((z - T->lo[2]) / chh);
            if (ci >= 0 && cj >= 0 && ci < T->cnx && cj < T->cnz) { const TerChunk *C = &T->ch[cj * T->cnx + ci]; double top = T->lo[1] + C->ymax;
                double te = 1e300; for (int a = 0; a < 2; a++) { double dd = d[a * 2], o = eye[a * 2], lo = T->lo[a * 2] + (a ? cj * chh : ci * cw), hi = lo + (a ? chh : cw);
                    if (dd > 1e-12) te = fmin(te, (hi - o) / dd); else if (dd < -1e-12) te = fmin(te, (lo - o) / dd); }
                if (te > t) { double ye = eye[1] + d[1] * fmin(te, 1.0); if (fmin(y, ye) >= top) { int kk = (int)ceil(te * n); if (kk > k) { k = kk - 1; continue; } } } }
        }
        if (ter_at(T, x, z, &hy, NULL) && y < hy - tol) return 1;
    }
    return 0;
}
static unsigned pngCrc(unsigned c, const unsigned char *b, size_t n) { static unsigned t[256]; if (!t[1]) for (unsigned i = 0; i < 256; i++) { unsigned k = i; for (int j = 0; j < 8; j++) k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1; t[i] = k; }
    for (size_t i = 0; i < n; i++) c = t[(c ^ b[i]) & 255] ^ (c >> 8); return c; }
static void pngChunk(FILE *f, const char *ty, const unsigned char *d, unsigned n) {
    unsigned char L[4] = {(unsigned char)(n >> 24), (unsigned char)(n >> 16), (unsigned char)(n >> 8), (unsigned char)n}; fwrite(L, 1, 4, f); fwrite(ty, 1, 4, f); if (n) fwrite(d, 1, n, f);
    unsigned c = pngCrc(0xFFFFFFFFu, (const unsigned char *)ty, 4); c = pngCrc(c, d, n) ^ 0xFFFFFFFFu; unsigned char C[4] = {(unsigned char)(c >> 24), (unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c}; fwrite(C, 1, 4, f); }
unsigned char *stbi_zlib_compress(unsigned char *data, int data_len, int *out_len, int quality);
int ter_save_png(const Terra *T, const char *path, int splat) {
    int w = T->nx, h = T->nz, ok;
    if (!splat) {   /* 16 비트 회색 (8 비트면 높이가 계단처럼 됨) — stb 는 16 비트 PNG 를 못 쓰므로 직접 (zlib 은 stb 것) */
        size_t row = (size_t)w * 2 + 1; unsigned char *raw = jb_alloc(row * h);
        for (int j = 0; j < h; j++) { unsigned char *r = raw + row * j; r[0] = 0;
            for (int i = 0; i < w; i++) { double v = T->ext[1] > 0 ? T->h[(size_t)j * w + i] / T->ext[1] : 0; unsigned u = (unsigned)(fmin(1, fmax(0, v)) * 65535 + 0.5); r[1 + i * 2] = (unsigned char)(u >> 8); r[2 + i * 2] = (unsigned char)u; } }
        int zl = 0; unsigned char *z = stbi_zlib_compress(raw, (int)(row * h), &zl, 8); free(raw); if (!z) return 0;
        FILE *f = fopen(path, "wb"); if (!f) { free(z); return 0; }
        static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10}; fwrite(sig, 1, 8, f);
        unsigned char ih[13] = {(unsigned char)(w >> 24), (unsigned char)(w >> 16), (unsigned char)(w >> 8), (unsigned char)w, (unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), (unsigned char)h, 16, 0, 0, 0, 0};
        pngChunk(f, "IHDR", ih, 13); pngChunk(f, "IDAT", z, (unsigned)zl); pngChunk(f, "IEND", NULL, 0); free(z);
        ok = !ferror(f); ok &= fclose(f) == 0; return ok;
    }
    unsigned char *g = jb_calloc((size_t)w * h * 4);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { float W8[8]; vertW(T, i, j, W8); for (int c = 0; c < 4; c++) g[((size_t)j * w + i) * 4 + c] = (unsigned char)(W8[c] * 255 + 0.5); }
    ok = stbi_write_png(path, w, h, 4, g, w * 4); free(g); return ok;
}
int ter_png_size(const unsigned char *b, size_t len, int *w, int *h) { int n; return stbi_info_from_memory(b, (int)len, w, h, &n) && *w >= 2 && *h >= 2; }
int ter_splat(Terra *T, const unsigned char *b, size_t len) {
    int w, h, n; unsigned char *p = stbi_load_from_memory(b, (int)len, &w, &h, &n, 4); if (!p) return 0;
    if (n < 4) for (long q = 0; q < (long)w * h; q++) p[q * 4 + 3] = 0;   /* 알파가 없는 그림 = 겹 4 없음 */
    free(T->splat); T->splat = jb_alloc((size_t)w * h * 4); memcpy(T->splat, p, (size_t)w * h * 4); stbi_image_free(p); T->sw = w; T->sh = h; return 1;
}
void ter_retex(Terra *T) { for (int k = 0; k < T->cnx * T->cnz; k++) T->ch[k].ver++; }

/* ---- 풀 ---- */
void ter_weights(const Terra *T, int i, int j, float *w8) { if (i < 0) i = 0; if (j < 0) j = 0; if (i >= T->nx) i = T->nx - 1; if (j >= T->nz) j = T->nz - 1; vertW(T, i, j, w8); }
static unsigned gH(unsigned x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
unsigned char *ter_grass_px(TerGrass *g, int *w, int *h) {
    if (!g->tried) {
        g->tried = 1;
        if (g->img && *g->img) { size_t len; const unsigned char *b = proj_bytes(g->img, &len); int n; if (b) g->px = stbi_load_from_memory(b, (int)len, &g->w, &g->h, &n, 4); }
        if (!g->px) {   /* 기본 풀잎: 아래가 넓고 위가 뾰족한 잎 여럿 · 아래는 짙은 초록 → 위는 밝은 연두 · 나머지는 투명 */
            int W = 64, Hh = 64; g->w = W; g->h = Hh; g->px = jb_calloc((size_t)W * Hh * 4);
            for (int k = 0; k < 11; k++) {
                double bx = 4 + gH(k * 7 + 1) % 56, lean = ((int)(gH(k * 7 + 2) % 41) - 20) / 2.0, top = 6 + gH(k * 7 + 3) % 22, bw = 2.2 + (gH(k * 7 + 4) % 20) / 10.0, sh = (gH(k * 7 + 5) % 30) / 100.0;
                for (int y = (int)top; y < Hh; y++) {
                    double t = (y - top) / (Hh - top), cx = bx + lean * (1 - t) * (1 - t), hw = bw * t + 0.35;
                    for (int x = (int)(cx - hw - 1); x <= (int)(cx + hw + 1); x++) {
                        if (x < 0 || x >= W) continue; double d = fabs(x + 0.5 - cx) - hw; double a = d < 0 ? 1 : d < 1 ? 1 - d : 0; if (a <= 0) continue;
                        unsigned char *o = g->px + ((size_t)y * W + x) * 4; double l = 1 - t;
                        double r = 52 + 70 * l + 30 * sh, gg = 92 + 90 * l, bb = 30 + 25 * l;
                        if (a * 255 > o[3]) { o[0] = (unsigned char)fmin(255, r); o[1] = (unsigned char)fmin(255, gg); o[2] = (unsigned char)fmin(255, bb); o[3] = (unsigned char)(a * 255); }
                    }
                }
            }
        }
    }
    *w = g->w; *h = g->h; return g->px;
}
int ter_grass_gen(const Terra *T, int cx, int cz, float **out, double frac) {   /* frac = 만들 몫 (먼 조각은 앞쪽 일부만) */
    int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
    int cap = 0, n = 0; float *R = NULL;
    static float *W; static int capW; int nv = (cw + 1) * (chh + 1); if (capW < nv) { capW = nv; W = jb_realloc(W, sizeof(float) * 8 * nv); }
    for (int j = 0; j <= chh; j++) for (int i = 0; i <= cw; i++) vertW(T, ia + i, ja + j, W + (j * (cw + 1) + i) * 8);
    /* 벽 풀: 칸마다 실제 겉넓이 (위에서 본 넓이 ÷ cos 경사 · 4 배까지) 로 포기 수를 셈 → 절벽 벽면에도 평지와 같은 촘촘함 · 칸 고르기 = 누적 넓이 */
    static double *CA; static int capC; int nc = cw * chh; if (capC < nc + 1) { capC = nc + 1; CA = jb_realloc(CA, sizeof(double) * capC); }
    double cell = T->dx * T->dz, area = 0; CA[0] = 0;
    for (int j = 0; j < chh; j++) for (int i = 0; i < cw; i++) {
        size_t q = (size_t)(ja + j) * T->nx + ia + i; double ny = 0.25 * (T->n[q][1] + T->n[q + 1][1] + T->n[q + T->nx][1] + T->n[q + T->nx + 1][1]);
        area += cell / fmax(0.25, ny); CA[j * cw + i + 1] = area; }
    for (int g = 0; g < 8; g++) {
        const TerGrass *G = &T->G[g]; if (!(G->dens > 0)) continue; int L = G->layer;
        int N = (int)(G->dens * area); if (N > 20000) N = 20000; int NU = (int)ceil(N * fmin(1, fmax(0, frac)));
        for (int k = 0; k < NU; k++) {
            unsigned s = gH((unsigned)(k * 2654435761u) ^ gH((unsigned)(cx * 73856093 ^ cz * 19349663 ^ g * 83492791)));
            double pick = (gH(s ^ 0x165667b1u) & 0xffffff) / 16777216.0 * area; int lo_ = 0, hi_ = nc - 1;
            while (lo_ < hi_) { int m = (lo_ + hi_) >> 1; if (CA[m + 1] <= pick) lo_ = m + 1; else hi_ = m; }
            double u = (lo_ % cw) + (gH(s) & 0xffff) / 65536.0, v = (lo_ / cw) + (gH(s ^ 0x9e3779b9u) & 0xffff) / 65536.0, r = (gH(s ^ 0x85ebca6bu) & 0xffff) / 65536.0;
            int i = (int)u, j = (int)v; if (i >= cw) i = cw - 1; if (j >= chh) j = chh - 1; double fu = u - i, fv = v - j;
            const float *a = W + (j * (cw + 1) + i) * 8, *b = a + 8, *c = a + (cw + 1) * 8, *d = c + 8;
            double w = (a[L] * (1 - fu) + b[L] * fu) * (1 - fv) + (c[L] * (1 - fu) + d[L] * fu) * fv;
            if (r >= w * 1.15 - 0.08) continue;   /* 몫이 작은 곳은 드문드문 · 경계는 들쭉날쭉 */
            double x = T->lo[0] + (ia + u) * T->dx, z = T->lo[2] + (ja + v) * T->dz, y, nn[3] = {0, 1, 0}; if (!ter_at(T, x, z, &y, nn)) continue;
            double q = (gH(s ^ 0xc2b2ae35u) & 0xffff) / 65536.0, yaw = (gH(s ^ 0x27d4eb2fu) & 0xffff) / 65536.0 * 3.14159265;
            if (n == cap) { cap = cap ? cap * 2 : 256; R = jb_realloc(R, sizeof(float) * TER_GRF * cap); }
            float *o = R + n * TER_GRF; o[0] = (float)x; o[1] = (float)y; o[2] = (float)z; o[3] = (float)((G->h0 + (G->h1 - G->h0) * q) * (0.6 + 0.4 * fmin(1, w)));
            o[4] = (float)cos(yaw); o[5] = (float)sin(yaw); o[6] = (float)g; o[7] = (float)(r * 6.2831853); o[8] = N ? (float)k / N : 0;
            { double ny = fmax(0, fmin(1, nn[1])), t_ = fmax(0, fmin(1, (0.8 - ny) / 0.55)); t_ = t_ * t_ * (3 - 2 * t_) * 0.62; double hl = sqrt(nn[0] * nn[0] + nn[2] * nn[2]) + 1e-9;   /* 45° 부터 기울기 시작 · 거의 수직이면 바깥으로 0.62 (끝은 위로) */
              o[9] = (float)(nn[0] / hl * t_); o[10] = (float)(nn[2] / hl * t_); y -= 0.04 * o[3] * t_; o[1] = (float)y; }   /* 벽 풀은 뿌리를 살짝 묻음 (벽과 틈 없게) */
            n++;
        }
    }
    *out = R; return n;
}
/* ---------- tra.polyBrush — obJector 오브젝트 모양으로 지형 깎기 ----------
 *   tris = 오브젝트의 세계 삼각형 (9 값씩) → 격자 꼭짓점마다 그 위 · 아래 면 높이 (BOT · TOP · 발자국 = 둘 다 있는 칸)
 *   type 0 cut (파기 · 밑면 − v 까지 내림) · 1 fill (쌓기 · 윗면 + v 까지 올림) · 2 seat (앉히기 · 밑면 + v 에 꼭 맞춤 = 파기 + 쌓기) · 3 stamp (찍기 · 두께 × v 만큼 더함)
 *   둘레 비탈: 폭 = w × soft · 발자국 가장자리 (t = 0) → 폭 끝 (t = 1) 을 ease 곡선으로 원래 땅에 이음 — soft 0 = 비탈 없음 (직각 · 계단)
 *   ease 0 linear · 1 smooth (S 자) · 2 in (가장자리 쪽 완만) · 3 out (바깥 쪽 완만) · 4 round (둥근 어깨)
 *   box = 바뀐 칸 (i0 j0 i1 j1) · *mask = 발자국 (box 크기 · 다음 부름까지 씀) · 돌려줌 = 바뀐 칸 수 */
static double pbEase(int e, double t) {
    if (t <= 0) return 0; if (t >= 1) return 1;
    switch (e) { case 1: return t * t * (3 - 2 * t); case 2: return t * t; case 3: return 1 - (1 - t) * (1 - t); case 4: return sqrt(1 - (1 - t) * (1 - t)); default: return t; }
}
int ter_poly_brush(Terra *T, const double (*tris)[9], int nt, int type, double w, double v, double soft, int ease, int *box, unsigned char **mask) {
    static unsigned char *MK; static float *BOT, *TOP, *DD; static int *NI; static size_t cap;
    double lo0 = 1e300, hi0 = -1e300, lo2 = 1e300, hi2 = -1e300, ylo = 1e300, yhi = -1e300;
    if (nt <= 0) return 0;
    for (int t = 0; t < nt; t++) for (int k = 0; k < 3; k++) { const double *p = tris[t] + 3 * k; lo0 = fmin(lo0, p[0]); hi0 = fmax(hi0, p[0]); lo2 = fmin(lo2, p[2]); hi2 = fmax(hi2, p[2]); ylo = fmin(ylo, p[1]); yhi = fmax(yhi, p[1]); }
    int I0 = (int)floor((lo0 - T->lo[0]) / T->dx), I1 = (int)ceil((hi0 - T->lo[0]) / T->dx), J0 = (int)floor((lo2 - T->lo[2]) / T->dz), J1 = (int)ceil((hi2 - T->lo[2]) / T->dz);
    if (I1 < 0 || J1 < 0 || I0 > T->nx - 1 || J0 > T->nz - 1) return 0;
    double cs = fmin(T->dx, T->dz), bw = fmax(0, w) * fmax(0, fmin(1, soft));   /* 비탈 폭 (세계 단위) */
    int E = (int)ceil(bw / cs) + 2; if (E > 512) E = 512;
    int i0 = I0 - E, i1 = I1 + E, j0 = J0 - E, j1 = J1 + E; if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 > T->nx - 1) i1 = T->nx - 1; if (j1 > T->nz - 1) j1 = T->nz - 1;
    int W = i1 - i0 + 1, Hh = j1 - j0 + 1; size_t n = (size_t)W * Hh;
    if (cap < n) { cap = n; MK = jb_realloc(MK, n); BOT = jb_realloc(BOT, n * sizeof(float)); TOP = jb_realloc(TOP, n * sizeof(float)); DD = jb_realloc(DD, n * sizeof(float)); NI = jb_realloc(NI, n * sizeof(int)); }
    for (size_t q = 0; q < n; q++) { BOT[q] = 1e30f; TOP[q] = -1e30f; MK[q] = 0; }
    for (int t = 0; t < nt; t++) {   /* 삼각형을 위에서 내려다보고 격자 꼭짓점에 찍음 */
        const double *a = tris[t], *b = tris[t] + 3, *c = tris[t] + 6;
        double den = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]); if (fabs(den) < 1e-12) continue;
        int ia = (int)floor((fmin(a[0], fmin(b[0], c[0])) - T->lo[0]) / T->dx), ib = (int)ceil((fmax(a[0], fmax(b[0], c[0])) - T->lo[0]) / T->dx);
        int ja = (int)floor((fmin(a[2], fmin(b[2], c[2])) - T->lo[2]) / T->dz), jb = (int)ceil((fmax(a[2], fmax(b[2], c[2])) - T->lo[2]) / T->dz);
        if (ia < i0) ia = i0; if (ib > i1) ib = i1; if (ja < j0) ja = j0; if (jb > j1) jb = j1;
        for (int j = ja; j <= jb; j++) for (int i = ia; i <= ib; i++) {
            double x = T->lo[0] + i * T->dx, z = T->lo[2] + j * T->dz;
            double l1 = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / den, l2 = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / den, l3 = 1 - l1 - l2;
            if (l1 < -1e-9 || l2 < -1e-9 || l3 < -1e-9) continue;
            float y = (float)(l1 * a[1] + l2 * b[1] + l3 * c[1]); size_t q = (size_t)(j - j0) * W + (i - i0);
            if (y < BOT[q]) BOT[q] = y; if (y > TOP[q]) TOP[q] = y; MK[q] = 1;
        }
    }
    int any = 0; for (size_t q = 0; q < n; q++) if (MK[q]) { any = 1; break; }
    if (!any) {   /* 칸보다 가는 오브젝트: 가운데 꼭짓점 하나 */
        int i = (int)floor(((lo0 + hi0) / 2 - T->lo[0]) / T->dx + 0.5), j = (int)floor(((lo2 + hi2) / 2 - T->lo[2]) / T->dz + 0.5);
        if (i < i0 || i > i1 || j < j0 || j > j1) return 0; size_t q = (size_t)(j - j0) * W + (i - i0); MK[q] = 1; BOT[q] = (float)ylo; TOP[q] = (float)yhi;
    }
    /* 가장 가까운 발자국 칸 (8 방향 두 번 훑기 · 가까운 씨앗 넘겨받기) */
    for (size_t q = 0; q < n; q++) { NI[q] = MK[q] ? (int)q : -1; DD[q] = MK[q] ? 0 : 1e30f; }
    #define PB_TRY(q, qq) do { int s_ = NI[qq]; if (s_ >= 0) { int si = s_ % W, sj = s_ / W; double ex = ((int)((q) % W) - si) * T->dx, ez = ((int)((q) / W) - sj) * T->dz; float dd = (float)sqrt(ex * ex + ez * ez); if (dd < DD[q]) { DD[q] = dd; NI[q] = s_; } } } while (0)
    for (int pass = 0; pass < 2; pass++) {
        for (int j = 0; j < Hh; j++) for (int i = 0; i < W; i++) { size_t q = (size_t)j * W + i; if (MK[q]) continue;
            if (i > 0) PB_TRY(q, q - 1); if (j > 0) { PB_TRY(q, q - W); if (i > 0) PB_TRY(q, q - W - 1); if (i < W - 1) PB_TRY(q, q - W + 1); } }
        for (int j = Hh - 1; j >= 0; j--) for (int i = W - 1; i >= 0; i--) { size_t q = (size_t)j * W + i; if (MK[q]) continue;
            if (i < W - 1) PB_TRY(q, q + 1); if (j < Hh - 1) { PB_TRY(q, q + W); if (i < W - 1) PB_TRY(q, q + W + 1); if (i > 0) PB_TRY(q, q + W - 1); } }
    }
    #undef PB_TRY
    /* 비탈 기준 높이: 발자국 가장자리 칸의 밑면 · 윗면을 가장자리를 따라 고름 (낮은 다각형 구 · 원기둥의 가장자리 면은 가팔라서 칸마다 높이가 튐 → 비탈에 가시) */
    if (bw >= 0.5 * cs) for (int it = 0; it < 4; it++) for (int pass = 0; pass < 2; pass++) {
        float *R = pass ? TOP : BOT;
        for (int j = 0; j < Hh; j++) for (int i = 0; i < W; i++) { size_t q = (size_t)j * W + i; if (!MK[q]) continue;
            int edge = i == 0 || j == 0 || i == W - 1 || j == Hh - 1 || !MK[q - 1] || !MK[q + 1] || !MK[q - W] || !MK[q + W]; if (!edge) { DD[q] = R[q]; continue; }
            double sum = 0; int c = 0; for (int dj = -2; dj <= 2; dj++) for (int di = -2; di <= 2; di++) { int ii = i + di, jj = j + dj; if (ii < 0 || jj < 0 || ii >= W || jj >= Hh) continue; size_t r = (size_t)jj * W + ii; if (!MK[r]) continue;
                int e2 = ii == 0 || jj == 0 || ii == W - 1 || jj == Hh - 1 || !MK[r - 1] || !MK[r + 1] || !MK[r - W] || !MK[r + W]; if (e2) { sum += R[r]; c++; } }
            DD[q] = (float)(c ? sum / c : R[q]); }
        for (size_t q = 0; q < n; q++) if (MK[q]) R[q] = DD[q];
    }
    for (size_t q = 0; q < n; q++) if (MK[q]) DD[q] = 0;   /* 거리 되돌림 (위에서 잠시 씀 · 바깥 칸은 그대로) */
    int changed = 0;
    for (int j = 0; j < Hh; j++) for (int i = 0; i < W; i++) {
        size_t q = (size_t)j * W + i, g = (size_t)(j + j0) * T->nx + (i + i0); int s = NI[q]; if (s < 0) continue;
        double h0 = T->lo[1] + T->h[g], d = DD[q], e;   /* e = 원래 땅 몫 (발자국 0 → 비탈 끝 1) */
        if (MK[q]) e = 0; else if (bw < 0.5 * cs) e = 1; else e = pbEase(ease, (d - 0.5 * cs) / bw);   /* 폭이 반 칸보다 좁으면 비탈 없음 (직각) */
        if (e >= 1) continue;
        double rb = BOT[s], rt = TOP[s], y;
        if (type == 0) { double tg = rb - v; y = fmin(h0, tg + (h0 - tg) * e); }
        else if (type == 1) { double tg = rt + v; y = fmax(h0, tg + (h0 - tg) * e); }
        else if (type == 2) { double tg = rb + v; y = tg + (h0 - tg) * e; }
        else if (type == 4) { double tg = rt + v; y = tg + (h0 - tg) * e; }   /* set: 땅 = 블럭 윗면 (+ 값) · 모자라면 채우고 넘치면 깎음 */
        else y = h0 + v * (rt - rb) * (1 - e);
        if (fabs(y - h0) > 1e-6) { T->h[g] = clampH(T, y - T->lo[1]); changed++; }
    }
    if (changed) ter_dirty(T, i0, j0, i1, j1);
    box[0] = i0; box[1] = j0; box[2] = i1; box[3] = j1; *mask = MK; return changed;
}
