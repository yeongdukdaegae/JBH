/* shapes.h — 부드러운 모델링 · 다각형 메쉬 만들기 · 세분화 · 꼭짓점 법선 (머리 파일만 · C 표준 라이브러리만)
 *   실행기 (runtime/src/gfx.c · oje.setShape · setLathe · setBlob · setSurface · setSmooth) 와 ModelList 플러그인 (미리보기) 이 같은 것을 씀 → 화면과 게임이 똑같음
 *   ShPM = 다각형 메쉬: 꼭짓점 (붙어 있음 · 이음매도 하나) + 면 (꼭짓점 3 개 이상 · 모서리마다 UV · 면마다 부분 번호 0 부터)
 *   모양은 단위 상자 (-0.5 ~ 0.5) 안에 (크기로 늘림) — 메타볼 · 회전체 · 직접 만든 면은 받은 좌표 그대로
 *   면의 차례 = 밖에서 볼 때 시계 반대 (실행기의 큐브와 같음)
 *   세분화 = Catmull-Clark (면 → 사각형 · 둥글게) · 법선 = 모서리마다 (이웃 면과 각이 SH_CREASE 도보다 작으면 섞음 · 원기둥 옆면은 매끈 · 뚜껑 모서리는 날카롭게) */
#ifndef JB_SHAPES_H
#define JB_SHAPES_H
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define SH_CREASE 60.0

typedef struct {
    int nv, capv; double (*v)[3];
    int nf, capf; int *fo, *fp;          /* fo = 면 k 의 첫 모서리 (fo[nf] = 끝) · fp = 부분 번호 */
    int nc, capc; int *fc; float (*uv)[2];   /* 모서리 (면의 꼭짓점 번호 · UV) */
    int np;                              /* 부분 수 */
} ShPM;

static void shInit(ShPM *m) { memset(m, 0, sizeof *m); m->fo = (int *)malloc(sizeof(int)); m->fo[0] = 0; }
static void shFree(ShPM *m) { free(m->v); free(m->fo); free(m->fp); free(m->fc); free(m->uv); memset(m, 0, sizeof *m); }
static int shV(ShPM *m, double x, double y, double z) {
    if (m->nv == m->capv) { m->capv = m->capv ? m->capv * 2 : 64; m->v = (double (*)[3])realloc(m->v, sizeof(double) * 3 * m->capv); }
    m->v[m->nv][0] = x; m->v[m->nv][1] = y; m->v[m->nv][2] = z; return m->nv++;
}
/* 면 하나 (꼭짓점 n 개 · uv = n × 2 또는 NULL) */
static void shF(ShPM *m, int part, int n, const int *ix, const float *uv) {
    if (n < 3) return;
    if (m->nf + 1 >= m->capf) { m->capf = m->capf ? m->capf * 2 : 64; m->fo = (int *)realloc(m->fo, sizeof(int) * (m->capf + 1)); m->fp = (int *)realloc(m->fp, sizeof(int) * m->capf); }
    if (m->nc + n > m->capc) { while (m->nc + n > m->capc) m->capc = m->capc ? m->capc * 2 : 256; m->fc = (int *)realloc(m->fc, sizeof(int) * m->capc); m->uv = (float (*)[2])realloc(m->uv, sizeof(float) * 2 * m->capc); }
    for (int i = 0; i < n; i++) { m->fc[m->nc + i] = ix[i]; m->uv[m->nc + i][0] = uv ? uv[i * 2] : 0; m->uv[m->nc + i][1] = uv ? uv[i * 2 + 1] : 0; }
    m->fp[m->nf] = part; m->nc += n; m->nf++; m->fo[m->nf] = m->nc; if (part + 1 > m->np) m->np = part + 1;
}
static void shF4(ShPM *m, int part, int a, int b, int c, int d, float u0, float v0, float u1, float v1) {   /* 사각형 a (왼위) b (왼아래) c (오른아래) d (오른위) */
    int ix[4] = {a, b, c, d}; float uv[8] = {u0, v0, u0, v1, u1, v1, u1, v0}; shF(m, part, 4, ix, uv);
}
static void shF3(ShPM *m, int part, int a, int b, int c, const float *uv6) { int ix[3] = {a, b, c}; shF(m, part, 3, ix, uv6); }
static void shCross(const double *a, const double *b, double *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static double shLen(const double *a) { return sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
static void shFaceN(const ShPM *m, int f, double *n) {   /* Newell (크기 = 넓이 × 2) */
    n[0] = n[1] = n[2] = 0; int a = m->fo[f], e = m->fo[f + 1];
    for (int i = a; i < e; i++) { const double *p = m->v[m->fc[i]], *q = m->v[m->fc[i + 1 < e ? i + 1 : a]]; n[0] += (p[1] - q[1]) * (p[2] + q[2]); n[1] += (p[2] - q[2]) * (p[0] + q[0]); n[2] += (p[0] - q[0]) * (p[1] + q[1]); }
}
/* 고리 (원 위의 점 seg 개 · y · 반지름 rx · rz) — 번호를 돌려줌 */
static int shRing(ShPM *m, int seg, double y, double rx, double rz, double a0) {
    int b = m->nv; for (int j = 0; j < seg; j++) { double t = a0 + 2 * M_PI * j / seg; shV(m, rx * sin(t), y, rz * cos(t)); } return b;
}
/* 두 고리 사이의 띠 (위 고리 a · 아래 고리 b · 둘 다 seg 개 · 밖을 봄) */
static void shBand(ShPM *m, int part, int a, int b, int seg, float v0, float v1, int inward) {
    for (int j = 0; j < seg; j++) { int k = (j + 1) % seg; float u0 = (float)j / seg, u1 = (float)(j + 1) / seg;
        if (!inward) shF4(m, part, a + j, b + j, b + k, a + k, u0, v0, u1, v1);
        else shF4(m, part, a + k, b + k, b + j, a + j, 1 - u1, v0, 1 - u0, v1); }
}
/* 원판 (고리 하나 · 위를 보면 up = 1) — n 각형 면 하나 (평면 UV) */
static void shDisc(ShPM *m, int part, int ring, int seg, int up) {
    int *ix = (int *)malloc(sizeof(int) * seg); float *uv = (float *)malloc(sizeof(float) * 2 * seg);
    for (int j = 0; j < seg; j++) { int k = up ? j : seg - 1 - j; ix[j] = ring + k; double x = m->v[ring + k][0], z = m->v[ring + k][2], r = 0; for (int q = 0; q < seg; q++) { double rr = hypot(m->v[ring + q][0], m->v[ring + q][2]); if (rr > r) r = rr; } if (r < 1e-12) r = 1;
        uv[j * 2] = (float)(0.5 + 0.5 * x / r); uv[j * 2 + 1] = (float)(up ? 0.5 + 0.5 * z / r : 0.5 - 0.5 * z / r); }
    shF(m, part, seg, ix, uv); free(ix); free(uv);
}
static int shClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ── 도형 (단위 상자 안 · 부분 번호는 설명서의 id_k 와 같음 (0 부터)) ── */
/* 원기둥: 1 옆 · 2 위 · 3 아래 */
static void shCylinder(ShPM *m, int seg) {
    seg = shClampI(seg, 3, 128); int t = shRing(m, seg, .5, .5, .5, 0), b = shRing(m, seg, -.5, .5, .5, 0);
    shBand(m, 0, t, b, seg, 0, 1, 0); shDisc(m, 1, t, seg, 1); shDisc(m, 2, b, seg, 0);
}
/* 원뿔: 1 옆 · 2 아래 */
static void shCone(ShPM *m, int seg) {
    seg = shClampI(seg, 3, 128); int b = shRing(m, seg, -.5, .5, .5, 0);
    for (int j = 0; j < seg; j++) { int k = (j + 1) % seg, ap = shV(m, 0, .5, 0); float uv[6] = {(float)(j + .5) / seg, 0, (float)j / seg, 1, (float)(j + 1) / seg, 1}; shF3(m, 0, ap, b + j, b + k, uv); }
    shDisc(m, 1, b, seg, 0);
}
/* 각뿔: 옆면마다 부분 (1 ~ n) · n + 1 = 아래 (꼭대기 꼭짓점 하나) */
static void shPyramid(ShPM *m, int sides) {
    sides = shClampI(sides, 3, 32); int b = shRing(m, sides, -.5, .5, .5, M_PI / sides), ap = shV(m, 0, .5, 0);
    for (int j = 0; j < sides; j++) { int k = (j + 1) % sides; float uv[6] = {.5f, 0, 0, 1, 1, 1}; shF3(m, j, ap, b + j, b + k, uv); }
    shDisc(m, sides, b, sides, 0);
}
/* 캡슐: 위아래 반구 + 가운데 원기둥 (ratio = 원기둥 높이 비율 · 크기 [1, 2, 1] 이면 끝이 반원) — 부분 하나 */
static void shCapsule(ShPM *m, int seg, double ratio) {
    seg = shClampI(seg, 4, 64); if (!(ratio >= 0 && ratio <= 0.95)) ratio = 0.5;
    int W = seg * 2, h = seg / 2 < 2 ? 2 : seg / 2; double c = ratio / 2, e = (1 - ratio) / 2;   /* 끝 반구 높이 e */
    int nr = 2 * h, *ring = (int *)malloc(sizeof(int) * (nr + 1));
    int np = shV(m, 0, .5, 0), sp;
    for (int i = 1; i <= h; i++) { double th = M_PI / 2 * i / h; ring[i] = shRing(m, W, c + e * cos(th), .5 * sin(th), .5 * sin(th), 0); }
    for (int i = 0; i < h; i++) { double th = M_PI / 2 * (h - i) / h; ring[h + 1 + i] = shRing(m, W, -c - e * cos(th), .5 * sin(th), .5 * sin(th), 0); }
    sp = shV(m, 0, -.5, 0); int last = 2 * h;   /* ring[1 .. 2h] */
    for (int j = 0; j < W; j++) { int k = (j + 1) % W; float u0 = (float)j / W, u1 = (float)(j + 1) / W;
        float a[6] = {(u0 + u1) / 2, 0, u0, 0.05f, u1, 0.05f}; shF3(m, 0, np, ring[1] + j, ring[1] + k, a);
        float b[6] = {u0, .95f, (u0 + u1) / 2, 1, u1, .95f}; shF3(m, 0, ring[last] + j, sp, ring[last] + k, b); }
    for (int i = 1; i < last; i++) shBand(m, 0, ring[i], ring[i + 1], W, (float)i / (last + 1), (float)(i + 1) / (last + 1), 0);
    free(ring);
}
/* 도넛: 큰 고리 seg · 단면 rs · 굵기 th (0 ~ 1 · 관의 지름 / 바깥 지름) — 부분 하나 · 높이는 관의 지름 (크기 y 로 늘림) */
static void shTorus(ShPM *m, int seg, int rs, double th) {
    seg = shClampI(seg, 3, 128); rs = shClampI(rs, 3, 64); if (!(th > 0.02 && th <= 1)) th = 0.4;
    if (th > 0.95) th = 0.95; double r = th / 2, R = .5 - r;   /* r = 관 반지름 · R = 가운데 고리 반지름 */
    int b = m->nv;
    for (int i = 0; i < seg; i++) { double a = 2 * M_PI * i / seg; for (int j = 0; j < rs; j++) { double t = 2 * M_PI * j / rs, d = R + r * cos(t); shV(m, d * sin(a), r * sin(t), d * cos(a)); } }
    for (int i = 0; i < seg; i++) for (int j = 0; j < rs; j++) { int i2 = (i + 1) % seg, j2 = (j + 1) % rs;
        shF4(m, 0, b + i * rs + j2, b + i * rs + j, b + i2 * rs + j, b + i2 * rs + j2, (float)i / seg, 1 - (float)(j + 1) / rs, (float)(i + 1) / seg, 1 - (float)j / rs); }
}
/* 반구: 위 둥근 면 (y -0.5 ~ 0.5 · 크기 y 를 x 의 반으로 하면 진짜 반구) · 1 둥근 면 · 2 바닥 */
static void shHemisphere(ShPM *m, int seg) {
    seg = shClampI(seg, 4, 64); int W = seg * 2, h = seg / 2 < 2 ? 2 : seg / 2, *ring = (int *)malloc(sizeof(int) * (h + 1));
    int np = shV(m, 0, .5, 0);
    for (int i = 1; i <= h; i++) { double t = M_PI / 2 * i / h; ring[i] = shRing(m, W, -.5 + cos(t), .5 * sin(t), .5 * sin(t), 0); }
    for (int j = 0; j < W; j++) { int k = (j + 1) % W; float u0 = (float)j / W, u1 = (float)(j + 1) / W, v1 = 1.0f / h; float a[6] = {(u0 + u1) / 2, 0, u0, v1, u1, v1}; shF3(m, 0, np, ring[1] + j, ring[1] + k, a); }
    for (int i = 1; i < h; i++) shBand(m, 0, ring[i], ring[i + 1], W, (float)i / h, (float)(i + 1) / h, 0);
    shDisc(m, 1, ring[h], W, 0); free(ring);
}
/* 쐐기 (비탈): 뒤 (-Z) 가 높고 앞 (+Z) 이 바닥 · 1 비탈 · 2 뒤 · 3 아래 · 4 왼 (-X) · 5 오른 (+X) */
static void shWedge(ShPM *m) {
    int a = shV(m, -.5, -.5, .5), b = shV(m, .5, -.5, .5), c = shV(m, .5, -.5, -.5), d = shV(m, -.5, -.5, -.5), e = shV(m, -.5, .5, -.5), f = shV(m, .5, .5, -.5);
    shF4(m, 0, e, a, b, f, 0, 0, 1, 1);          /* 비탈 */
    shF4(m, 1, f, c, d, e, 0, 0, 1, 1);          /* 뒤 */
    shF4(m, 2, a, d, c, b, 0, 0, 1, 1);          /* 아래 */
    { float u[6] = {0, 0, 0, 1, 1, 1}; shF3(m, 3, e, d, a, u); }   /* 왼 */
    { float u[6] = {1, 0, 0, 1, 1, 1}; shF3(m, 4, f, b, c, u); }   /* 오른 */
}
/* 지오데식 구 (정이십면체를 level 번 나눔 · 고른 삼각형) — 부분 하나 · UV = 경위도 */
static void shIcosphere(ShPM *m, int level) {
    level = shClampI(level, 0, 4);
    double t = (1 + sqrt(5.0)) / 2; static const int F[20][3] = {{0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},{1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},{3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},{4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}};
    double V0[12][3] = {{-1,t,0},{1,t,0},{-1,-t,0},{1,-t,0},{0,-1,t},{0,1,t},{0,-1,-t},{0,1,-t},{t,0,-1},{t,0,1},{-t,0,-1},{-t,0,1}};
    int nt = 20, cap = 20; for (int l = 0; l < level; l++) cap *= 4;
    int (*T)[3] = (int (*)[3])malloc(sizeof(int) * 3 * cap); memcpy(T, F, sizeof F);
    for (int i = 0; i < 12; i++) { double L = shLen(V0[i]); shV(m, V0[i][0] / L * .5, V0[i][1] / L * .5, V0[i][2] / L * .5); }
    for (int l = 0; l < level; l++) {
        int (*N)[3] = (int (*)[3])malloc(sizeof(int) * 3 * nt * 4), nn = 0;
        int ne = 0, cape = nt * 3; int (*E)[3] = (int (*)[3])malloc(sizeof(int) * 3 * cape);   /* (a, b, 가운데 번호) */
        for (int i = 0; i < nt; i++) {
            int mid[3];
            for (int e = 0; e < 3; e++) { int a = T[i][e], b = T[i][(e + 1) % 3], lo = a < b ? a : b, hi = a < b ? b : a, f = -1;
                for (int q = 0; q < ne; q++) if (E[q][0] == lo && E[q][1] == hi) { f = E[q][2]; break; }
                if (f < 0) { double p[3]; for (int k = 0; k < 3; k++) p[k] = (m->v[a][k] + m->v[b][k]) / 2; double L = shLen(p); f = shV(m, p[0] / L * .5, p[1] / L * .5, p[2] / L * .5); E[ne][0] = lo; E[ne][1] = hi; E[ne][2] = f; ne++; }
                mid[e] = f; }
            int a = T[i][0], b = T[i][1], c = T[i][2];
            int Q[4][3] = {{a, mid[0], mid[2]}, {b, mid[1], mid[0]}, {c, mid[2], mid[1]}, {mid[0], mid[1], mid[2]}}; memcpy(N[nn], Q, sizeof Q); nn += 4;
        }
        free(E); free(T); T = N; nt = nn;
    }
    for (int i = 0; i < nt; i++) {   /* 차례: 밖에서 볼 때 시계 반대 (정이십면체 표는 반대라 뒤집음) */
        int ix[3] = {T[i][0], T[i][2], T[i][1]}; float uv[6];
        for (int q = 0; q < 3; q++) { const double *p = m->v[ix[q]]; uv[q * 2] = (float)(0.5 + atan2(p[0], p[2]) / (2 * M_PI)); uv[q * 2 + 1] = (float)(acos(fmax(-1, fmin(1, p[1] / .5))) / M_PI); }
        for (int q = 0; q < 3; q++) { if (uv[q * 2] - uv[((q + 1) % 3) * 2] > .5f) uv[((q + 1) % 3) * 2] += 1; }   /* 이음매를 넘는 삼각형 */
        for (int q = 0; q < 3; q++) { if (uv[((q + 1) % 3) * 2] - uv[q * 2] > .5f) uv[q * 2] += 1; }
        double cr[3], e1[3], e2[3]; for (int k = 0; k < 3; k++) { e1[k] = m->v[ix[1]][k] - m->v[ix[0]][k]; e2[k] = m->v[ix[2]][k] - m->v[ix[0]][k]; } shCross(e1, e2, cr);
        if (cr[0] * m->v[ix[0]][0] + cr[1] * m->v[ix[0]][1] + cr[2] * m->v[ix[0]][2] < 0) { int s = ix[1]; ix[1] = ix[2]; ix[2] = s; float su = uv[2], sv = uv[3]; uv[2] = uv[4]; uv[3] = uv[5]; uv[4] = su; uv[5] = sv; }
        shF(m, 0, 3, ix, uv);
    }
    free(T);
}
static void shWeld(ShPM *m, double eps);
/* 계단 (n 단 · 앞 (+Z) 이 아래 단 · 뒤가 꼭대기) — 1 디딤판 · 2 챌판 (앞면) · 3 옆 · 4 뒤 · 5 바닥 */
static void shStairs(ShPM *m, int steps) {
    steps = shClampI(steps, 1, 64); double dz = 1.0 / steps, dy = 1.0 / steps;
    for (int s = 0; s < steps; s++) {
        double z0 = .5 - s * dz, z1 = z0 - dz, yt = -.5 + (s + 1) * dy;   /* 단 s: z1 ~ z0 · 높이 -0.5 ~ yt */
        int a = shV(m, -.5, yt, z0), b = shV(m, .5, yt, z0), c = shV(m, .5, yt, z1), d = shV(m, -.5, yt, z1);   /* 디딤판 */
        shF4(m, 0, d, a, b, c, 0, 0, 1, 1);
        int e = shV(m, -.5, yt - dy, z0), f = shV(m, .5, yt - dy, z0); shF4(m, 1, a, e, f, b, 0, 0, 1, 1);   /* 챌판 */
        int g = shV(m, -.5, -.5, z0), h = shV(m, -.5, -.5, z1), i = shV(m, .5, -.5, z0), j = shV(m, .5, -.5, z1);   /* 옆 (기둥 하나씩) */
        shF4(m, 2, d, h, g, a, 0, 0, 1, 1); shF4(m, 2, b, i, j, c, 0, 0, 1, 1);
        (void)e; (void)f;
    }
    int a = shV(m, .5, .5, -.5), b = shV(m, .5, -.5, -.5), c = shV(m, -.5, -.5, -.5), d = shV(m, -.5, .5, -.5); shF4(m, 3, a, b, c, d, 0, 0, 1, 1);   /* 뒤 */
    int e = shV(m, -.5, -.5, .5), f = shV(m, .5, -.5, .5), g = shV(m, .5, -.5, -.5), h = shV(m, -.5, -.5, -.5); shF4(m, 4, e, h, g, f, 0, 0, 1, 1);   /* 바닥 */
    shWeld(m, 1e-7);
}
/* 관 (속 빈 원기둥 · th = 벽 두께 / 반지름 0 ~ 1) — 1 바깥 · 2 안 · 3 위 · 4 아래 */
static void shTube(ShPM *m, int seg, double th) {
    seg = shClampI(seg, 3, 128); if (!(th > 0.01 && th < 1)) th = 0.25; double ri = .5 * (1 - th);
    int ot = shRing(m, seg, .5, .5, .5, 0), ob = shRing(m, seg, -.5, .5, .5, 0), it = shRing(m, seg, .5, ri, ri, 0), ib = shRing(m, seg, -.5, ri, ri, 0);
    shBand(m, 0, ot, ob, seg, 0, 1, 0); shBand(m, 1, it, ib, seg, 0, 1, 1);
    for (int j = 0; j < seg; j++) { int k = (j + 1) % seg; float u0 = (float)j / seg, u1 = (float)(j + 1) / seg;
        shF4(m, 2, it + j, ot + j, ot + k, it + k, u0, 0, u1, 1); shF4(m, 3, ob + j, ib + j, ib + k, ob + k, u0, 0, u1, 1); }
}
/* 아치 (반원 고리를 Z 로 · 아래가 열림 · 크기 y 를 x 의 반으로 하면 둥근 아치) — 1 바깥 · 2 안 · 3 앞 · 4 뒤 · 5 바닥 (발) */
static void shArch(ShPM *m, int seg, double th) {
    seg = shClampI(seg, 2, 128); if (!(th > 0.01 && th < 1)) th = 0.3;
    double ro = .5, ri = .5 * (1 - th); int n = seg + 1;
    int of = m->nv; for (int j = 0; j < n; j++) { double a = M_PI * j / seg; shV(m, -ro * cos(a), -.5 + sin(a), .5); }
    int ob = m->nv; for (int j = 0; j < n; j++) { double a = M_PI * j / seg; shV(m, -ro * cos(a), -.5 + sin(a), -.5); }
    int iF = m->nv; for (int j = 0; j < n; j++) { double a = M_PI * j / seg; shV(m, -ri * cos(a), -.5 + sin(a) * (ri / ro), .5); }
    int iB = m->nv; for (int j = 0; j < n; j++) { double a = M_PI * j / seg; shV(m, -ri * cos(a), -.5 + sin(a) * (ri / ro), -.5); }
    for (int j = 0; j < seg; j++) { float u0 = (float)j / seg, u1 = (float)(j + 1) / seg;
        shF4(m, 0, ob + j + 1, ob + j, of + j, of + j + 1, u0, 0, u1, 1);   /* 바깥 (위를 봄) */
        shF4(m, 1, iF + j + 1, iF + j, iB + j, iB + j + 1, u0, 0, u1, 1);   /* 안 (아래를 봄) */
        shF4(m, 2, of + j + 1, of + j, iF + j, iF + j + 1, u0, 0, u1, 1);   /* 앞 */
        shF4(m, 3, iB + j + 1, iB + j, ob + j, ob + j + 1, u0, 0, u1, 1); } /* 뒤 */
    shF4(m, 4, of, ob, iB, iF, 0, 0, 1, 1); shF4(m, 4, iF + seg, iB + seg, ob + seg, of + seg, 0, 0, 1, 1);   /* 두 발 바닥 */
}
/* 꼭짓점 붙이기 (같은 자리 = 하나 · 면의 번호를 고침) — 반올림 격자로 */
static void shWeld(ShPM *m, double eps) {
    int *map = (int *)malloc(sizeof(int) * (m->nv + 1)), nn = 0; double (*nv)[3] = (double (*)[3])malloc(sizeof(double) * 3 * (m->nv + 1));
    for (int i = 0; i < m->nv; i++) {
        int f = -1; for (int j = 0; j < nn && f < 0; j++) if (fabs(nv[j][0] - m->v[i][0]) < eps && fabs(nv[j][1] - m->v[i][1]) < eps && fabs(nv[j][2] - m->v[i][2]) < eps) f = j;
        if (f < 0) { memcpy(nv[nn], m->v[i], sizeof(double) * 3); f = nn++; }
        map[i] = f;
    }
    for (int c = 0; c < m->nc; c++) m->fc[c] = map[m->fc[c]];
    free(m->v); m->v = nv; m->nv = nn; m->capv = nn + 1; free(map);
}
/* 둥근 상자 (모서리 반지름 r · 0 ~ 0.5 · 둥근 띠 seg 칸) — 부분 = 큐브의 면 차례 (1 위 · 2 +X · 3 -Z · 4 -X · 5 +Z · 6 아래) */
static void shRoundBox(ShPM *m, double r, int seg) {
    if (!(r >= 0.005 && r <= 0.5)) r = 0.12; seg = shClampI(seg, 1, 16);
    int N = 2 * seg + 1; double *c = (double *)malloc(sizeof(double) * (N + 1));   /* 한 변의 좌표 (끝 띠는 촘촘히) */
    for (int k = 0; k <= seg; k++) c[k] = -.5 + r * (1 - cos(M_PI / 2 * k / seg)) ; for (int k = 0; k <= seg; k++) c[N - k] = -c[k];
    if (r >= 0.5 - 1e-9) for (int k = 0; k <= N; k++) c[k] = -.5 + (double)k / N;
    static const double F[6][3][3] = {   /* 면: 가운데 · u 방향 · v 방향 (밖에서 볼 때 u 오른쪽 · v 아래) */
        {{0, .5, 0}, {1, 0, 0}, {0, 0, 1}}, {{.5, 0, 0}, {0, 0, -1}, {0, -1, 0}}, {{0, 0, -.5}, {-1, 0, 0}, {0, -1, 0}},
        {{-.5, 0, 0}, {0, 0, 1}, {0, -1, 0}}, {{0, 0, .5}, {1, 0, 0}, {0, -1, 0}}, {{0, -.5, 0}, {1, 0, 0}, {0, 0, -1}}};
    double core = .5 - r;
    for (int f = 0; f < 6; f++) {
        int base = m->nv;
        for (int j = 0; j <= N; j++) for (int i = 0; i <= N; i++) {
            double p[3], q[3], d[3]; for (int a = 0; a < 3; a++) p[a] = F[f][0][a] + F[f][1][a] * c[i] + F[f][2][a] * c[j];
            for (int a = 0; a < 3; a++) { q[a] = p[a] < -core ? -core : p[a] > core ? core : p[a]; d[a] = p[a] - q[a]; }
            double L = shLen(d); if (L > 1e-12) for (int a = 0; a < 3; a++) q[a] += d[a] / L * r; else memcpy(q, p, sizeof q);
            shV(m, q[0], q[1], q[2]);
        }
        for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) { int a = base + j * (N + 1) + i;
            shF4(m, f, a, a + N + 1, a + N + 2, a + 1, (float)(c[i] + .5), (float)(c[j] + .5), (float)(c[i + 1] + .5), (float)(c[j + 1] + .5)); }
    }
    free(c); shWeld(m, 1e-7);
}
/* 회전체: 옆모양 점 [반지름, 높이] n 개를 Y 축 둘레로 seg 번 (반지름 0 = 축 위 한 점) — 부분 하나 · 위에서 아래 차례로 주면 밖을 봄 */
static void shLathe(ShPM *m, const double (*pr)[2], int n, int seg) {
    seg = shClampI(seg, 3, 128); if (n < 2) return;
    int *row = (int *)malloc(sizeof(int) * n), *pole = (int *)malloc(sizeof(int) * n);
    int up = pr[0][1] >= pr[n - 1][1];   /* 위 → 아래 차례이면 그대로 (밖) · 아래 → 위면 뒤집음 */
    for (int k = 0; k < n; k++) { pole[k] = fabs(pr[k][0]) < 1e-9; row[k] = pole[k] ? shV(m, 0, pr[k][1], 0) : shRing(m, seg, pr[k][1], fabs(pr[k][0]), fabs(pr[k][0]), 0); }
    for (int k = 0; k + 1 < n; k++) {
        int a = up ? k : k + 1, b = up ? k + 1 : k; float v0 = (float)k / (n - 1), v1 = (float)(k + 1) / (n - 1); if (!up) { float t = v0; v0 = v1; v1 = t; }
        for (int j = 0; j < seg; j++) { int q = (j + 1) % seg; float u0 = (float)j / seg, u1 = (float)(j + 1) / seg;
            if (pole[a] && pole[b]) continue;
            if (pole[a]) { float uv[6] = {(u0 + u1) / 2, v0, u0, v1, u1, v1}; shF3(m, 0, row[a], row[b] + j, row[b] + q, uv); }
            else if (pole[b]) { float uv[6] = {u0, v0, (u0 + u1) / 2, v1, u1, v0}; shF3(m, 0, row[a] + j, row[b], row[a] + q, uv); }
            else shF4(m, 0, row[a] + j, row[b] + j, row[b] + q, row[a] + q, u0, v0, u1, v1); }
    }
    free(row); free(pole);
}
/* 돌출 — 외곽선 (x, y 점 n 개) 과 구멍들을 z 로 두께 d 만큼 (앞 z = +d/2 · 뒤 -d/2) · 부분 0 앞면 · 1 뒷면 · 2 옆면
 *   외곽선은 시계 반대 · 구멍은 시계 방향으로 맞춤 · 앞뒤 면 = 구멍을 다리로 이은 뒤 귀 자르기 (ear clipping) */
static double shArea2(const double (*P)[2], const int *ix, int n) { double a = 0; for (int i = 0; i < n; i++) { const double *p = P[ix[i]], *q = P[ix[(i + 1) % n]]; a += p[0] * q[1] - q[0] * p[1]; } return a; }
static int shSegX(const double *a, const double *b, const double *c, const double *d) {   /* 선분 ab · cd 가 끝점 말고 엇갈림 */
    double d1 = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]), d2 = (b[0] - a[0]) * (d[1] - a[1]) - (b[1] - a[1]) * (d[0] - a[0]);
    double d3 = (d[0] - c[0]) * (a[1] - c[1]) - (d[1] - c[1]) * (a[0] - c[0]), d4 = (d[0] - c[0]) * (b[1] - c[1]) - (d[1] - c[1]) * (b[0] - c[0]);
    return ((d1 > 1e-12 && d2 < -1e-12) || (d1 < -1e-12 && d2 > 1e-12)) && ((d3 > 1e-12 && d4 < -1e-12) || (d3 < -1e-12 && d4 > 1e-12));
}
static int shInTri(const double *p, const double *a, const double *b, const double *c) {
    double d1 = (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]), d2 = (c[0] - b[0]) * (p[1] - b[1]) - (c[1] - b[1]) * (p[0] - b[0]), d3 = (a[0] - c[0]) * (p[1] - c[1]) - (a[1] - c[1]) * (p[0] - c[0]);
    return d1 >= -1e-12 && d2 >= -1e-12 && d3 >= -1e-12;
}
static void shExtrude(ShPM *m, const double (*P)[2], int np, const int *lo, const int *ln, int nl, double d) {   /* P = 모든 점 · 고리 nl 개 (0 = 외곽선 · 나머지 구멍) · 고리 k = P[lo[k] .. lo[k]+ln[k]) */
    if (nl < 1 || ln[0] < 3 || d <= 0) return;
    int **R = (int **)malloc(sizeof(int *) * nl);
    for (int k = 0; k < nl; k++) { R[k] = (int *)malloc(sizeof(int) * ln[k]); for (int i = 0; i < ln[k]; i++) R[k][i] = lo[k] + i;
        double a = shArea2(P, R[k], ln[k]); if ((k == 0) == (a < 0)) for (int i = 0; i < ln[k] / 2; i++) { int t = R[k][i]; R[k][i] = R[k][ln[k] - 1 - i]; R[k][ln[k] - 1 - i] = t; } }
    int *vf = (int *)malloc(sizeof(int) * np), *vb = (int *)malloc(sizeof(int) * np);
    double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30;
    for (int i = 0; i < np; i++) { vf[i] = shV(m, P[i][0], P[i][1], d / 2); vb[i] = shV(m, P[i][0], P[i][1], -d / 2); if (i < ln[0]) { if (P[i][0] < x0) x0 = P[i][0]; if (P[i][0] > x1) x1 = P[i][0]; if (P[i][1] < y0) y0 = P[i][1]; if (P[i][1] > y1) y1 = P[i][1]; } }
    double W = x1 - x0 > 1e-12 ? x1 - x0 : 1, H = y1 - y0 > 1e-12 ? y1 - y0 : 1;
    /* 구멍 잇기: 가장 오른쪽 점이 큰 구멍부터 · 그 점에서 가장 가깝고 어떤 변과도 엇갈리지 않는 다각형 점으로 다리 */
    int cap = np + 2 * nl + 4, n = ln[0], *poly = (int *)malloc(sizeof(int) * cap); memcpy(poly, R[0], sizeof(int) * n);
    int *ord = (int *)malloc(sizeof(int) * nl), no = 0; double *mx = (double *)malloc(sizeof(double) * nl); int *mi = (int *)malloc(sizeof(int) * nl);
    for (int k = 1; k < nl; k++) { if (ln[k] < 3) continue; mi[k] = 0; for (int i = 1; i < ln[k]; i++) if (P[R[k][i]][0] > P[R[k][mi[k]]][0]) mi[k] = i; mx[k] = P[R[k][mi[k]]][0]; ord[no++] = k; }
    for (int a = 1; a < no; a++) for (int b = a; b > 0 && mx[ord[b]] > mx[ord[b - 1]]; b--) { int t = ord[b]; ord[b] = ord[b - 1]; ord[b - 1] = t; }
    for (int oi = 0; oi < no; oi++) { int k = ord[oi]; const double *M = P[R[k][mi[k]]]; int best = -1; double bd = 1e300;
        for (int i = 0; i < n; i++) { const double *V = P[poly[i]]; double dd = (V[0] - M[0]) * (V[0] - M[0]) + (V[1] - M[1]) * (V[1] - M[1]); if (dd >= bd) continue;
            int ok = 1; for (int j = 0; j < n && ok; j++) if (shSegX(M, V, P[poly[j]], P[poly[(j + 1) % n]])) ok = 0;
            for (int q = oi; q < no && ok; q++) { int h = ord[q]; for (int j = 0; j < ln[h] && ok; j++) if (shSegX(M, V, P[R[h][j]], P[R[h][(j + 1) % ln[h]]])) ok = 0; }
            if (ok) { bd = dd; best = i; } }
        if (best < 0) continue;
        int add = ln[k] + 2, *np2 = (int *)malloc(sizeof(int) * (n + add)), w = 0;
        for (int i = 0; i <= best; i++) np2[w++] = poly[i];
        for (int j = 0; j <= ln[k]; j++) np2[w++] = R[k][(mi[k] + j) % ln[k]];
        np2[w++] = poly[best]; for (int i = best + 1; i < n; i++) np2[w++] = poly[i];
        free(poly); poly = np2; n = w; }
    /* 귀 자르기 */
    int *tri = (int *)malloc(sizeof(int) * 3 * (n > 2 ? n : 3)), nt = 0, guard = 0, i = 0;
    int *L = (int *)malloc(sizeof(int) * n); memcpy(L, poly, sizeof(int) * n); int c = n;
    while (c > 3 && guard < c * 4) {
        int a = L[(i + c - 1) % c], b = L[i % c], e = L[(i + 1) % c]; const double *A = P[a], *B = P[b], *E = P[e];
        double cr = (B[0] - A[0]) * (E[1] - A[1]) - (B[1] - A[1]) * (E[0] - A[0]); int ear = cr > 1e-14;
        for (int j = 0; j < c && ear; j++) { int q = L[j]; if (q == a || q == b || q == e) continue; const double *Q = P[q];
            if ((Q[0] == A[0] && Q[1] == A[1]) || (Q[0] == B[0] && Q[1] == B[1]) || (Q[0] == E[0] && Q[1] == E[1])) continue; if (shInTri(Q, A, B, E)) ear = 0; }
        if (ear) { tri[nt * 3] = a; tri[nt * 3 + 1] = b; tri[nt * 3 + 2] = e; nt++; memmove(L + i % c, L + i % c + 1, sizeof(int) * (c - i % c - 1)); c--; guard = 0; if (i >= c) i = 0; }
        else { i = (i + 1) % c; guard++; }
    }
    if (c == 3) { tri[nt * 3] = L[0]; tri[nt * 3 + 1] = L[1]; tri[nt * 3 + 2] = L[2]; nt++; }
    for (int t = 0; t < nt; t++) { int a = tri[t * 3], b = tri[t * 3 + 1], e = tri[t * 3 + 2];
        float uf[6] = {(float)((P[a][0] - x0) / W), (float)(1 - (P[a][1] - y0) / H), (float)((P[b][0] - x0) / W), (float)(1 - (P[b][1] - y0) / H), (float)((P[e][0] - x0) / W), (float)(1 - (P[e][1] - y0) / H)};
        shF3(m, 0, vf[a], vf[b], vf[e], uf);
        float ub[6] = {1 - uf[0], uf[1], 1 - uf[4], uf[5], 1 - uf[2], uf[3]}; shF3(m, 1, vb[a], vb[e], vb[b], ub); }
    /* 옆면: 고리마다 변 i → i+1 (밖에서 볼 때 시계 반대) · u = 둘레 길이 비율 */
    for (int k = 0; k < nl; k++) { if (ln[k] < 3) continue; double per = 0, acc = 0; for (int q = 0; q < ln[k]; q++) { const double *p = P[R[k][q]], *r = P[R[k][(q + 1) % ln[k]]]; per += hypot(r[0] - p[0], r[1] - p[1]); } if (per <= 0) per = 1;
        for (int q = 0; q < ln[k]; q++) { int a = R[k][q], b = R[k][(q + 1) % ln[k]]; double l = hypot(P[b][0] - P[a][0], P[b][1] - P[a][1]);
            float u0 = (float)(acc / per), u1 = (float)((acc + l) / per); acc += l;
            shF4(m, 2, vf[a], vb[a], vb[b], vf[b], u0, 0, u1, 1); } }
    for (int k = 0; k < nl; k++) free(R[k]); free(R); free(vf); free(vb); free(poly); free(ord); free(mx); free(mi); free(tri); free(L);
}
/* 메타볼 (공 n 개 [x, y, z, 반지름] 이 녹아 붙은 면) — 표면 그물 (surface nets · 사각형 면 → 세분화 · 법선이 고움) · res = 가장 긴 변의 칸 수 · 부분 하나 */
static void shBlob(ShPM *m, const double (*B)[4], int nb, int res) {
    if (nb < 1) return; res = shClampI(res, 6, 96);
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    /* 범위 = 공 가운데들의 상자 + R (R² = 양수 공 r² 합) — 그 밖은 모든 공에서 R 보다 멀어 값 < 0 (공이 모이면 표면이 반지름보다 부풀어도 잘리지 않음) */
    double R2 = 0; for (int i = 0; i < nb; i++) if (B[i][3] > 0) R2 += B[i][3] * B[i][3];
    double R = sqrt(R2) * 1.02 + 1e-6;
    for (int i = 0; i < nb; i++) for (int a = 0; a < 3; a++) { if (B[i][a] - R < lo[a]) lo[a] = B[i][a] - R; if (B[i][a] + R > hi[a]) hi[a] = B[i][a] + R; }
    double L = 0; for (int a = 0; a < 3; a++) if (hi[a] - lo[a] > L) L = hi[a] - lo[a]; double h = L / res;
    int n[3]; for (int a = 0; a < 3; a++) { n[a] = (int)ceil((hi[a] - lo[a]) / h) + 1; if (n[a] < 2) n[a] = 2; }
    int nx = n[0], ny = n[1], nz = n[2]; size_t NG = (size_t)nx * ny * nz;
    float *g = (float *)malloc(sizeof(float) * NG);   /* 값 = Σ r² / d² - 1 (0 = 표면 · 양수 = 안) */
    for (int k = 0; k < nz; k++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
        double p[3] = {lo[0] + i * h, lo[1] + j * h, lo[2] + k * h}, s = 0;
        for (int b = 0; b < nb; b++) { double dx = p[0] - B[b][0], dy = p[1] - B[b][1], dz = p[2] - B[b][2], d2 = dx * dx + dy * dy + dz * dz, r2 = B[b][3] * B[b][3]; if (B[b][3] < 0) s -= r2 / (d2 + 1e-9); else s += r2 / (d2 + 1e-9); }
        g[(size_t)k * nx * ny + (size_t)j * nx + i] = (float)(s - 1);
    }
    #define SHG(i, j, k) g[(size_t)(k) * nx * ny + (size_t)(j) * nx + (i)]
    int cx = nx - 1, cy = ny - 1, cz = nz - 1; int *cv = (int *)malloc(sizeof(int) * (size_t)cx * cy * cz);
    for (int k = 0; k < cz; k++) for (int j = 0; j < cy; j++) for (int i = 0; i < cx; i++) {   /* 칸마다 꼭짓점 (부호가 바뀌는 변의 교점 평균) */
        int in = 0, out = 0; double acc[3] = {0, 0, 0}; int ne = 0; size_t ci = (size_t)k * cx * cy + (size_t)j * cx + i; cv[ci] = -1;
        for (int c = 0; c < 8; c++) { if (SHG(i + (c & 1), j + ((c >> 1) & 1), k + ((c >> 2) & 1)) > 0) in++; else out++; }
        if (!in || !out) continue;
        static const int E[12][2] = {{0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7}};
        for (int e = 0; e < 12; e++) { int a = E[e][0], b = E[e][1];
            double va = SHG(i + (a & 1), j + ((a >> 1) & 1), k + ((a >> 2) & 1)), vb = SHG(i + (b & 1), j + ((b >> 1) & 1), k + ((b >> 2) & 1));
            if ((va > 0) == (vb > 0)) continue; double t = va / (va - vb);
            acc[0] += (a & 1) + t * ((b & 1) - (a & 1)); acc[1] += ((a >> 1) & 1) + t * (((b >> 1) & 1) - ((a >> 1) & 1)); acc[2] += ((a >> 2) & 1) + t * (((b >> 2) & 1) - ((a >> 2) & 1)); ne++; }
        cv[ci] = shV(m, lo[0] + (i + acc[0] / ne) * h, lo[1] + (j + acc[1] / ne) * h, lo[2] + (k + acc[2] / ne) * h);
    }
    #define SHC(i, j, k) cv[(size_t)(k) * cx * cy + (size_t)(j) * cx + (i)]
    for (int k = 1; k < cz; k++) for (int j = 1; j < cy; j++) for (int i = 0; i < cx; i++) {   /* X 방향 변 (i, j, k) → (i+1, j, k) 둘레 네 칸 */
        double a = SHG(i, j, k), b = SHG(i + 1, j, k); if ((a > 0) == (b > 0)) continue;
        int q[4] = {SHC(i, j - 1, k - 1), SHC(i, j, k - 1), SHC(i, j, k), SHC(i, j - 1, k)}; if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
        if (a > 0) shF4(m, 0, q[0], q[1], q[2], q[3], 0, 0, 1, 1); else shF4(m, 0, q[3], q[2], q[1], q[0], 0, 0, 1, 1);
    }
    for (int k = 1; k < cz; k++) for (int j = 0; j < cy; j++) for (int i = 1; i < cx; i++) {   /* Y 방향 */
        double a = SHG(i, j, k), b = SHG(i, j + 1, k); if ((a > 0) == (b > 0)) continue;
        int q[4] = {SHC(i - 1, j, k - 1), SHC(i - 1, j, k), SHC(i, j, k), SHC(i, j, k - 1)}; if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
        if (a > 0) shF4(m, 0, q[0], q[1], q[2], q[3], 0, 0, 1, 1); else shF4(m, 0, q[3], q[2], q[1], q[0], 0, 0, 1, 1);
    }
    for (int k = 0; k < cz; k++) for (int j = 1; j < cy; j++) for (int i = 1; i < cx; i++) {   /* Z 방향 */
        double a = SHG(i, j, k), b = SHG(i, j, k + 1); if ((a > 0) == (b > 0)) continue;
        int q[4] = {SHC(i - 1, j - 1, k), SHC(i, j - 1, k), SHC(i, j, k), SHC(i - 1, j, k)}; if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
        if (a > 0) shF4(m, 0, q[0], q[1], q[2], q[3], 0, 0, 1, 1); else shF4(m, 0, q[3], q[2], q[1], q[0], 0, 0, 1, 1);
    }
    #undef SHG
    #undef SHC
    free(g); free(cv);
    for (int c = 0; c < m->nc; c++) { const double *p = m->v[m->fc[c]]; m->uv[c][0] = (float)(0.5 + atan2(p[0] - (lo[0] + hi[0]) / 2, p[2] - (lo[2] + hi[2]) / 2) / (2 * M_PI)); m->uv[c][1] = (float)((hi[1] - p[1]) / (hi[1] - lo[1] + 1e-12)); }   /* 원통 감기 */
}
/* 직접 만든 면 (꼭짓점 · 면 = 3 개 이상) 의 UV: 면마다 가장 큰 법선 축으로 펴서 (상자 감기) 메쉬 둘레 상자에 맞춤 */
static void shBoxUV(ShPM *m) {
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int i = 0; i < m->nv; i++) for (int a = 0; a < 3; a++) { if (m->v[i][a] < lo[a]) lo[a] = m->v[i][a]; if (m->v[i][a] > hi[a]) hi[a] = m->v[i][a]; }
    for (int f = 0; f < m->nf; f++) { double n[3]; shFaceN(m, f, n); int ax = fabs(n[0]) > fabs(n[1]) ? (fabs(n[0]) > fabs(n[2]) ? 0 : 2) : (fabs(n[1]) > fabs(n[2]) ? 1 : 2);
        int ua = ax == 0 ? 2 : 0, va = ax == 1 ? 2 : 1; double su = n[ax] > 0 ? 1 : -1; if (ax == 0) su = -su;
        for (int c = m->fo[f]; c < m->fo[f + 1]; c++) { const double *p = m->v[m->fc[c]]; double u = (p[ua] - lo[ua]) / (hi[ua] - lo[ua] + 1e-12), v = (hi[va] - p[va]) / (hi[va] - lo[va] + 1e-12); if (ax == 1) v = (p[2] - lo[2]) / (hi[2] - lo[2] + 1e-12); m->uv[c][0] = (float)(su > 0 ? u : 1 - u); m->uv[c][1] = (float)v; } }
}

/* ── 면 곡선 (oje.setFaceCurve · 0.9.8) — 면을 법선 쪽으로 부풀림 (음수 = 오목) ──
 *   면을 가운데로 줄인 고리 rings 겹으로 나누고 (모서리는 그대로 → 이웃 면과 틈 없음) 고리 r 을 높이 × 이징 (r / rings) 만큼 올림
 *   이징 = moveEase 와 같은 번호 (0 곧게 = 뿔 · 1 in-out = 종 · 2 in = 뾰족 · 3 out = 둥근 지붕 · 4 sin in-out · 5 sin in · 6 sin out = 반구 비슷)
 *   face = 1 부터 (0 = 모든 면) · 바뀐 면의 첫 조각은 그 자리 · 나머지는 끝에 (다른 면 번호는 그대로) */
static double shEase(int e, double k) {   /* builtins.c jb_ease 11 ~ 16 과 같음 */
    if (k <= 0) return 0; if (k >= 1) return 1;
    switch (e) { case 1: return k < 0.5 ? 4 * k * k * k : 1 - pow(-2 * k + 2, 3) / 2; case 2: return k * k * k; case 3: return 1 - pow(1 - k, 3);
                 case 4: return (1 - cos(k * M_PI)) / 2; case 5: return 1 - cos(k * M_PI / 2); case 6: return sin(k * M_PI / 2); }
    return k;
}
static void shBulge(const ShPM *m, ShPM *o, int face, double h, int ease, int rings, int M) {   /* rings = 고리 수 · M = 안쪽 고리의 변마다 나눔 (바깥 모서리는 원래 두 점 → 이웃과 틈 없음) · 세분화할 것은 거칠게 (2, 1) → 세분화가 둥근 혹으로 폄 */
    if (rings < 2) rings = 2; if (rings > 32) rings = 32; if (M < 1) M = 1; if (M > 8) M = 8;
    shInit(o); for (int i = 0; i < m->nv; i++) shV(o, m->v[i][0], m->v[i][1], m->v[i][2]);
    int *pend = NULL, np = 0, cap = 0; float *puv = NULL; int *pn = NULL, *pp = NULL, npf = 0, capf = 0;   /* 끝에 붙일 조각 */
    for (int f = 0; f < m->nf; f++) {
        int a = m->fo[f], n = m->fo[f + 1] - a, first = 1, P = m->fp[f];
        if ((face && f != face - 1) || n < 3) { shF(o, P, n, m->fc + a, (const float *)m->uv[a]); continue; }
        double c[3] = {0, 0, 0}, nr[3], cu[2] = {0, 0}; for (int i = 0; i < n; i++) { for (int q = 0; q < 3; q++) c[q] += m->v[m->fc[a + i]][q] / n; cu[0] += m->uv[a + i][0] / n; cu[1] += m->uv[a + i][1] / n; }
        shFaceN(m, f, nr); double L = shLen(nr); if (L < 1e-15) { shF(o, P, n, m->fc + a, (const float *)m->uv[a]); continue; } for (int q = 0; q < 3; q++) nr[q] /= L;
        int K = n * M; double (*bp)[3] = (double (*)[3])malloc(sizeof(double) * 3 * K); float (*bu)[2] = (float (*)[2])malloc(sizeof(float) * 2 * K); double Ravg = 0;
        for (int i = 0; i < n; i++) { int j = (i + 1) % n; const double *pi = m->v[m->fc[a + i]], *pj = m->v[m->fc[a + j]];
            for (int s = 0; s < M; s++) { double u = (double)s / M; for (int q = 0; q < 3; q++) bp[i * M + s][q] = pi[q] + (pj[q] - pi[q]) * u;
                for (int q = 0; q < 2; q++) bu[i * M + s][q] = (float)(m->uv[a + i][q] + (m->uv[a + j][q] - m->uv[a + i][q]) * u);
                double d[3] = {bp[i * M + s][0] - c[0], bp[i * M + s][1] - c[1], bp[i * M + s][2] - c[2]}; Ravg += shLen(d) / K; } }
        int *ring = (int *)malloc(sizeof(int) * K * rings); float (*ru)[2] = (float (*)[2])malloc(sizeof(float) * 2 * K * rings);   /* 고리 1 ~ rings-1 (0 = 원래 꼭짓점 · rings = 가운데) */
        for (int r = 1; r < rings; r++) { double t = (double)r / rings, sc = 1 - t, z = h * shEase(ease, t), w = t * t * (3 - 2 * t);   /* w = 안쪽일수록 둥글게 (모서리 → 원) */
            for (int k = 0; k < K; k++) { double d[3] = {bp[k][0] - c[0], bp[k][1] - c[1], bp[k][2] - c[2]}, Ld = shLen(d), rr = Ld + (Ravg - Ld) * w, g = Ld > 1e-15 ? rr / Ld * sc : 0;
                ring[r * K + k - K] = shV(o, c[0] + d[0] * g + nr[0] * z, c[1] + d[1] * g + nr[1] * z, c[2] + d[2] * g + nr[2] * z);
                ru[r * K + k - K][0] = (float)(cu[0] + (bu[k][0] - cu[0]) * sc); ru[r * K + k - K][1] = (float)(cu[1] + (bu[k][1] - cu[1]) * sc); } }
        int ctr = shV(o, c[0] + nr[0] * h * shEase(ease, 1), c[1] + nr[1] * h * shEase(ease, 1), c[2] + nr[2] * h * shEase(ease, 1));
        #define BQ_EMIT(cnt, IX, UV) do { if (first) { shF(o, P, cnt, IX, UV); first = 0; break; } \
            if (np + (cnt) > cap) { cap = (np + (cnt)) * 2 + 64; pend = (int *)realloc(pend, sizeof(int) * cap); puv = (float *)realloc(puv, sizeof(float) * 2 * cap); } \
            if (npf + 1 > capf) { capf = capf * 2 + 64; pn = (int *)realloc(pn, sizeof(int) * capf); pp = (int *)realloc(pp, sizeof(int) * capf); } \
            memcpy(pend + np, IX, sizeof(int) * (cnt)); memcpy(puv + np * 2, UV, sizeof(float) * 2 * (cnt)); np += (cnt); pn[npf] = (cnt); pp[npf] = P; npf++; } while (0)
        #define R1(k) ring[((k) % K)]
        #define R1U(k) ru[((k) % K)]
        for (int i = 0; i < n; i++) {   /* 바깥 모서리 (원래 두 점) → 첫 고리 (M + 1 점): 부채꼴 (M = 1 이면 사각형) */
            int j = (i + 1) % n, vi = m->fc[a + i], vj = m->fc[a + j], h2 = M / 2;
            if (M == 1) { int ix[4] = {vi, vj, R1(j), R1(i)}; float uv[8] = {m->uv[a + i][0], m->uv[a + i][1], m->uv[a + j][0], m->uv[a + j][1], R1U(j)[0], R1U(j)[1], R1U(i)[0], R1U(i)[1]}; BQ_EMIT(4, ix, uv); continue; }
            for (int s = 0; s < M; s++) { int own = s < h2 ? vi : vj; const float *ou = s < h2 ? m->uv[a + i] : m->uv[a + j];
                int ix[3] = {own, R1(i * M + s + 1), R1(i * M + s)}; float uv[6] = {ou[0], ou[1], R1U(i * M + s + 1)[0], R1U(i * M + s + 1)[1], R1U(i * M + s)[0], R1U(i * M + s)[1]}; BQ_EMIT(3, ix, uv);
                if (s + 1 == h2) { int ix2[3] = {vi, vj, R1(i * M + h2)}; float uv2[6] = {m->uv[a + i][0], m->uv[a + i][1], m->uv[a + j][0], m->uv[a + j][1], R1U(i * M + h2)[0], R1U(i * M + h2)[1]}; BQ_EMIT(3, ix2, uv2); } } }
        for (int r = 1; r + 1 < rings; r++) for (int k = 0; k < K; k++) { int k2 = (k + 1) % K, o0 = (r - 1) * K, o1 = r * K;   /* 고리 사이 = 사각형 */
            int ix[4] = {ring[o0 + k], ring[o0 + k2], ring[o1 + k2], ring[o1 + k]}; float uv[8] = {ru[o0 + k][0], ru[o0 + k][1], ru[o0 + k2][0], ru[o0 + k2][1], ru[o1 + k2][0], ru[o1 + k2][1], ru[o1 + k][0], ru[o1 + k][1]}; BQ_EMIT(4, ix, uv); }
        for (int k = 0; k < K; k++) { int k2 = (k + 1) % K, o0 = (rings - 2) * K; int ix[3] = {ring[o0 + k], ring[o0 + k2], ctr}; float uv[6] = {ru[o0 + k][0], ru[o0 + k][1], ru[o0 + k2][0], ru[o0 + k2][1], (float)cu[0], (float)cu[1]}; BQ_EMIT(3, ix, uv); }
        #undef BQ_EMIT
        #undef R1
        #undef R1U
        free(bp); free(bu); free(ring); free(ru);
    }
    for (int i = 0, at = 0; i < npf; at += pn[i], i++) shF(o, pp[i], pn[i], pend + at, puv + at * 2);
    if (m->np > o->np) o->np = m->np;
    free(pend); free(puv); free(pn); free(pp);
}

/* ── Catmull-Clark 세분화 (한 번) — 면 → 사각형 · 경계는 곡선 · 부분 · UV 는 그대로 이어짐 ── */
typedef struct { int a, b, f0, f1, ep; } ShEdge;
static int shEdgeFind(ShEdge *E, int *head, int *next, int a, int b) { int lo = a < b ? a : b, hi = a < b ? b : a; for (int e = head[lo]; e >= 0; e = next[e]) if (E[e].b == hi) return e; return -1; }
static void shSubdiv(const ShPM *m, ShPM *o) {
    shInit(o);
    int nE = 0, capE = m->nc + 4; ShEdge *E = (ShEdge *)malloc(sizeof(ShEdge) * capE); int *head = (int *)malloc(sizeof(int) * (m->nv + 1)), *next = (int *)malloc(sizeof(int) * capE);
    for (int i = 0; i < m->nv; i++) head[i] = -1;
    int *ce = (int *)malloc(sizeof(int) * (m->nc + 1));   /* 모서리 c → 변 (c → 다음) */
    for (int f = 0; f < m->nf; f++) for (int c = m->fo[f]; c < m->fo[f + 1]; c++) {
        int a = m->fc[c], b = m->fc[c + 1 < m->fo[f + 1] ? c + 1 : m->fo[f]], e = shEdgeFind(E, head, next, a, b);
        if (e < 0) { e = nE++; E[e].a = a < b ? a : b; E[e].b = a < b ? b : a; E[e].f0 = f; E[e].f1 = -1; next[e] = head[E[e].a]; head[E[e].a] = e; } else if (E[e].f1 < 0 && E[e].f0 != f) E[e].f1 = f;
        ce[c] = e;
    }
    double (*fp)[3] = (double (*)[3])malloc(sizeof(double) * 3 * (m->nf + 1));
    for (int f = 0; f < m->nf; f++) { int a = m->fo[f], e = m->fo[f + 1]; fp[f][0] = fp[f][1] = fp[f][2] = 0; for (int c = a; c < e; c++) for (int k = 0; k < 3; k++) fp[f][k] += m->v[m->fc[c]][k]; for (int k = 0; k < 3; k++) fp[f][k] /= (e - a); }
    /* 새 꼭짓점: 원래 꼭짓점 (0 ~ nv-1) · 변 점 · 면 점 */
    double (*sF)[3] = (double (*)[3])calloc(m->nv + 1, sizeof(double) * 3), (*sR)[3] = (double (*)[3])calloc(m->nv + 1, sizeof(double) * 3), (*sB)[3] = (double (*)[3])calloc(m->nv + 1, sizeof(double) * 3);
    int *nF = (int *)calloc(m->nv + 1, sizeof(int)), *nR = (int *)calloc(m->nv + 1, sizeof(int)), *nB = (int *)calloc(m->nv + 1, sizeof(int));
    for (int f = 0; f < m->nf; f++) for (int c = m->fo[f]; c < m->fo[f + 1]; c++) { int v = m->fc[c]; for (int k = 0; k < 3; k++) sF[v][k] += fp[f][k]; nF[v]++; }
    for (int e = 0; e < nE; e++) {
        double mid[3]; for (int k = 0; k < 3; k++) mid[k] = (m->v[E[e].a][k] + m->v[E[e].b][k]) / 2;
        for (int k = 0; k < 3; k++) { sR[E[e].a][k] += mid[k]; sR[E[e].b][k] += mid[k]; } nR[E[e].a]++; nR[E[e].b]++;
        if (E[e].f1 < 0) { for (int k = 0; k < 3; k++) { sB[E[e].a][k] += m->v[E[e].b][k]; sB[E[e].b][k] += m->v[E[e].a][k]; } nB[E[e].a]++; nB[E[e].b]++; }
    }
    for (int v = 0; v < m->nv; v++) {
        double p[3];
        if (nB[v] >= 2) for (int k = 0; k < 3; k++) p[k] = (6 * m->v[v][k] + sB[v][k] * 2.0 / nB[v]) / 8;   /* 경계: (이웃 둘 + 6 × 나) / 8 */
        else if (nF[v] >= 3 && nR[v] == nF[v]) { int n = nF[v]; for (int k = 0; k < 3; k++) p[k] = (sF[v][k] / n + 2 * sR[v][k] / n + (n - 3) * m->v[v][k]) / n; }
        else memcpy(p, m->v[v], sizeof p);
        shV(o, p[0], p[1], p[2]);
    }
    int eb = o->nv;
    for (int e = 0; e < nE; e++) {
        double p[3]; for (int k = 0; k < 3; k++) p[k] = E[e].f1 >= 0 ? (m->v[E[e].a][k] + m->v[E[e].b][k] + fp[E[e].f0][k] + fp[E[e].f1][k]) / 4 : (m->v[E[e].a][k] + m->v[E[e].b][k]) / 2;
        shV(o, p[0], p[1], p[2]);
    }
    int fb = o->nv; for (int f = 0; f < m->nf; f++) shV(o, fp[f][0], fp[f][1], fp[f][2]);
    for (int f = 0; f < m->nf; f++) {
        int a = m->fo[f], e = m->fo[f + 1], n = e - a; float fu[2] = {0, 0}; for (int c = a; c < e; c++) { fu[0] += m->uv[c][0] / n; fu[1] += m->uv[c][1] / n; }
        for (int c = a; c < e; c++) {
            int cn = c + 1 < e ? c + 1 : a, cp = c > a ? c - 1 : e - 1;
            int ix[4] = {m->fc[c], eb + ce[c], fb + f, eb + ce[cp]};
            float uv[8] = {m->uv[c][0], m->uv[c][1], (m->uv[c][0] + m->uv[cn][0]) / 2, (m->uv[c][1] + m->uv[cn][1]) / 2, fu[0], fu[1], (m->uv[c][0] + m->uv[cp][0]) / 2, (m->uv[c][1] + m->uv[cp][1]) / 2};
            shF(o, m->fp[f], 4, ix, uv);
        }
    }
    o->np = m->np;
    free(E); free(head); free(next); free(ce); free(fp); free(sF); free(sR); free(sB); free(nF); free(nR); free(nB);
}
/* 삼각형 모서리 법선 (면 k 를 부채꼴로 나눈 차례대로 · 삼각형마다 9 개) — 이웃 면과 SH_CREASE 도보다 덜 꺾이면 섞음 · 넓은 면일수록 많이
 *   tri = 삼각형 수 (꼭짓점 3 개 · 면 차례 · 부채꼴) · out[t][9] */
static int shTriCount(const ShPM *m) { int n = 0; for (int f = 0; f < m->nf; f++) n += m->fo[f + 1] - m->fo[f] - 2; return n; }
static void shCornerNormals(const ShPM *m, float (*out)[9], double creaseDeg) {
    double (*fn)[3] = (double (*)[3])malloc(sizeof(double) * 3 * (m->nf + 1)), (*fu)[3] = (double (*)[3])malloc(sizeof(double) * 3 * (m->nf + 1));
    for (int f = 0; f < m->nf; f++) { shFaceN(m, f, fn[f]); double L = shLen(fn[f]); for (int k = 0; k < 3; k++) fu[f][k] = L > 1e-15 ? fn[f][k] / L : 0; }
    int *cnt = (int *)calloc(m->nv + 1, sizeof(int)), *st = (int *)malloc(sizeof(int) * (m->nv + 2)), *lst = (int *)malloc(sizeof(int) * (m->nc + 1));
    for (int c = 0; c < m->nc; c++) cnt[m->fc[c]]++;
    st[0] = 0; for (int v = 0; v < m->nv; v++) st[v + 1] = st[v] + cnt[v]; memset(cnt, 0, sizeof(int) * (m->nv + 1));
    for (int f = 0; f < m->nf; f++) for (int c = m->fo[f]; c < m->fo[f + 1]; c++) { int v = m->fc[c]; lst[st[v] + cnt[v]++] = f; }
    double ck = cos(creaseDeg * M_PI / 180); int t = 0;
    for (int f = 0; f < m->nf; f++) {
        int a = m->fo[f], e = m->fo[f + 1]; double cn[64][3]; int n = e - a;
        for (int c = a; c < e; c++) { int v = m->fc[c]; double s[3] = {0, 0, 0};
            for (int q = st[v]; q < st[v + 1]; q++) { int g = lst[q]; if (g == f || fu[g][0] * fu[f][0] + fu[g][1] * fu[f][1] + fu[g][2] * fu[f][2] >= ck) for (int k = 0; k < 3; k++) s[k] += fn[g][k]; }
            double L = shLen(s); if (L < 1e-15) { memcpy(s, fu[f], sizeof s); L = 1; }
            if (c - a < 64) for (int k = 0; k < 3; k++) cn[c - a][k] = s[k] / L; }
        for (int k = 1; k + 1 < n; k++) { int ix[3] = {0, k, k + 1}; for (int q = 0; q < 3; q++) for (int d = 0; d < 3; d++) out[t][q * 3 + d] = (float)(ix[q] < 64 ? cn[ix[q]][d] : fu[f][d]); t++; }
    }
    free(fn); free(fu); free(cnt); free(st); free(lst);
}
/* 삼각형들 → 다각형 메쉬 (같은 자리 꼭짓점을 붙이고 · 같은 부분 · 같은 평면의 이웃 삼각형 둘을 사각형 하나로) — setSmooth 가 큐브 · 공 · .obj 를 세분화할 때 */
static void shFromTris(ShPM *m, int nv, const double (*v)[3], int nt, const int (*t)[3], const float (*uv)[6], const int *part) {
    shInit(m); for (int i = 0; i < nv; i++) shV(m, v[i][0], v[i][1], v[i][2]);
    int *map = (int *)malloc(sizeof(int) * (nv + 1)); { /* 붙이기: 정렬 없이 격자 해시 */
        int hs = 1; while (hs < nv * 2) hs <<= 1; int *hh = (int *)malloc(sizeof(int) * hs), *hn = (int *)malloc(sizeof(int) * (nv + 1)); for (int i = 0; i < hs; i++) hh[i] = -1;
        for (int i = 0; i < nv; i++) { long long kx = llround(v[i][0] * 1e5), ky = llround(v[i][1] * 1e5), kz = llround(v[i][2] * 1e5); unsigned h = (unsigned)(kx * 73856093LL ^ ky * 19349663LL ^ kz * 83492791LL) & (unsigned)(hs - 1); int f = -1;
            for (int j = hh[h]; j >= 0; j = hn[j]) if (fabs(v[j][0] - v[i][0]) < 1e-5 && fabs(v[j][1] - v[i][1]) < 1e-5 && fabs(v[j][2] - v[i][2]) < 1e-5) { f = map[j]; break; }
            map[i] = f >= 0 ? f : i; hn[i] = hh[h]; hh[h] = i; }
        free(hh); free(hn); }
    char *used = (char *)calloc(nt + 1, 1);
    int hs = 1; while (hs < nt * 4) hs <<= 1; int *eh = (int *)malloc(sizeof(int) * hs), *en = (int *)malloc(sizeof(int) * (nt * 3 + 1)); for (int i = 0; i < hs; i++) eh[i] = -1;
    #define SHEK(a, b) (((unsigned)((a) < (b) ? (a) : (b)) * 2654435761u ^ (unsigned)((a) < (b) ? (b) : (a)) * 40503u) & (unsigned)(hs - 1))
    for (int i = 0; i < nt; i++) for (int e = 0; e < 3; e++) { int a = map[t[i][e]], b = map[t[i][(e + 1) % 3]]; unsigned h = SHEK(a, b); en[i * 3 + e] = eh[h]; eh[h] = i * 3 + e; }
    for (int i = 0; i < nt; i++) {
        if (used[i]) continue; used[i] = 1;
        int A[3] = {map[t[i][0]], map[t[i][1]], map[t[i][2]]}; if (A[0] == A[1] || A[1] == A[2] || A[0] == A[2]) continue;
        double n1[3], e1[3], e2[3]; for (int k = 0; k < 3; k++) { e1[k] = v[t[i][1]][k] - v[t[i][0]][k]; e2[k] = v[t[i][2]][k] - v[t[i][0]][k]; } shCross(e1, e2, n1); double L1 = shLen(n1);
        int best = -1, be = -1, bo = -1; double bl = -1;
        for (int e = 0; e < 3 && L1 > 1e-15; e++) {   /* 가장 긴 변 건너의 같은 평면 삼각형 */
            int a = A[e], b = A[(e + 1) % 3]; double l = 0; for (int k = 0; k < 3; k++) l += (v[t[i][e]][k] - v[t[i][(e + 1) % 3]][k]) * (v[t[i][e]][k] - v[t[i][(e + 1) % 3]][k]);
            for (int q = eh[SHEK(a, b)]; q >= 0; q = en[q]) { int j = q / 3, ee = q % 3; if (j == i || used[j] || (part && part[j] != part[i])) continue;
                int c = map[t[j][ee]], d = map[t[j][(ee + 1) % 3]]; if (!(c == b && d == a)) continue;
                double n2[3], f1[3], f2[3]; for (int k = 0; k < 3; k++) { f1[k] = v[t[j][1]][k] - v[t[j][0]][k]; f2[k] = v[t[j][2]][k] - v[t[j][0]][k]; } shCross(f1, f2, n2); double L2 = shLen(n2);
                if (L2 < 1e-15 || (n1[0] * n2[0] + n1[1] * n2[1] + n1[2] * n2[2]) / (L1 * L2) < 0.9999) continue;
                if (l > bl) { bl = l; best = j; be = e; bo = ee; } }
        }
        int pt = part ? part[i] : 0;
        if (best >= 0) {   /* 사각형: i 의 (e+2) · e · (best 의 남은 점) · e+1 */
            used[best] = 1; int o3 = (bo + 2) % 3;
            int ix[4] = {A[(be + 2) % 3], A[be], map[t[best][o3]], A[(be + 1) % 3]};
            float q[8] = {uv[i][((be + 2) % 3) * 2], uv[i][((be + 2) % 3) * 2 + 1], uv[i][be * 2], uv[i][be * 2 + 1], uv[best][o3 * 2], uv[best][o3 * 2 + 1], uv[i][((be + 1) % 3) * 2], uv[i][((be + 1) % 3) * 2 + 1]};
            shF(m, pt, 4, ix, q);
        } else shF(m, pt, 3, A, uv[i]);
    }
    #undef SHEK
    free(map); free(used); free(eh); free(en);
}
#endif
