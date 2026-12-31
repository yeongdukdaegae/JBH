/* s1_basic.h — 기본 도형
 * shapes.h 가 차례대로 포함함 (따로 컴파일하지 않음) */
#define JB_SHAPES_H
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define SH_CREASE 60.0

typedef struct {
    int nv, capv;
    double (*v)[3];
    int nf, capf;
    int *fo, *fp; /* fo = 면 k 의 첫 모서리 (fo[nf] = 끝) · fp = 부분 번호 */
    int nc, capc;
    int *fc;
    float (*uv)[2]; /* 모서리 (면의 꼭짓점 번호 · UV) */
    int np; /* 부분 수 */
} ShPM;

static void shInit(ShPM *m) {
    memset(m, 0, sizeof *m);
    m->fo = (int *)malloc(sizeof(int));
    m->fo[0] = 0;
}

static void shFree(ShPM *m) {
    free(m->v);
    free(m->fo);
    free(m->fp);
    free(m->fc);
    free(m->uv);
    memset(m, 0, sizeof *m);
}

static int shV(ShPM *m, double x, double y, double z) {
    if (m->nv == m->capv) {
        m->capv = m->capv ? m->capv * 2 : 64;
        m->v = (double(*)[3])realloc(m->v, sizeof(double) * 3 * m->capv);
    }
    m->v[m->nv][0] = x;
    m->v[m->nv][1] = y;
    m->v[m->nv][2] = z;
    return m->nv++;
}

/* 면 하나 (꼭짓점 n 개 · uv = n × 2 또는 NULL) */
static void shF(ShPM *m, int part, int n, const int *ix, const float *uv) {
    if (n < 3) return;
    if (m->nf + 1 >= m->capf) {
        m->capf = m->capf ? m->capf * 2 : 64;
        m->fo = (int *)realloc(m->fo, sizeof(int) * (m->capf + 1));
        m->fp = (int *)realloc(m->fp, sizeof(int) * m->capf);
    }
    if (m->nc + n > m->capc) {
        while (m->nc + n > m->capc) m->capc = m->capc ? m->capc * 2 : 256;
        m->fc = (int *)realloc(m->fc, sizeof(int) * m->capc);
        m->uv = (float(*)[2])realloc(m->uv, sizeof(float) * 2 * m->capc);
    }
    for (int i = 0; i < n; i++) {
        m->fc[m->nc + i] = ix[i];
        m->uv[m->nc + i][0] = uv ? uv[i * 2] : 0;
        m->uv[m->nc + i][1] = uv ? uv[i * 2 + 1] : 0;
    }
    m->fp[m->nf] = part;
    m->nc += n;
    m->nf++;
    m->fo[m->nf] = m->nc;
    if (part + 1 > m->np) m->np = part + 1;
}

/* 사각형 a (왼위) b (왼아래) c (오른아래) d (오른위) */
static void shF4(ShPM *m, int part, int a, int b, int c, int d, float u0, float v0, float u1, float v1) {
    int ix[4] = {a, b, c, d};
    float uv[8] = {u0, v0, u0, v1, u1, v1, u1, v0};
    shF(m, part, 4, ix, uv);
}

static void shF3(ShPM *m, int part, int a, int b, int c, const float *uv6) {
    int ix[3] = {a, b, c};
    shF(m, part, 3, ix, uv6);
}

static void shCross(const double *a, const double *b, double *o) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

static double shLen(const double *a) { return sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }

static void shFaceN(const ShPM *m, int f, double *n) { /* Newell (크기 = 넓이 × 2) */
    n[0] = n[1] = n[2] = 0;
    int a = m->fo[f], e = m->fo[f + 1];
    for (int i = a; i < e; i++) {
        const double *p = m->v[m->fc[i]], *q = m->v[m->fc[i + 1 < e ? i + 1 : a]];
        n[0] += (p[1] - q[1]) * (p[2] + q[2]);
        n[1] += (p[2] - q[2]) * (p[0] + q[0]);
        n[2] += (p[0] - q[0]) * (p[1] + q[1]);
    }
}

/* 고리 (원 위의 점 seg 개 · y · 반지름 rx · rz) — 번호를 돌려줌 */
static int shRing(ShPM *m, int seg, double y, double rx, double rz, double a0) {
    int b = m->nv;
    for (int j = 0; j < seg; j++) {
        double t = a0 + 2 * M_PI * j / seg;
        shV(m, rx * sin(t), y, rz * cos(t));
    }
    return b;
}

/* 두 고리 사이의 띠 (위 고리 a · 아래 고리 b · 둘 다 seg 개 · 밖을 봄) */
static void shBand(ShPM *m, int part, int a, int b, int seg, float v0, float v1, int inward) {
    for (int j = 0; j < seg; j++) {
        int k = (j + 1) % seg;
        float u0 = (float)j / seg, u1 = (float)(j + 1) / seg;
        if (!inward) shF4(m, part, a + j, b + j, b + k, a + k, u0, v0, u1, v1);
        else shF4(m, part, a + k, b + k, b + j, a + j, 1 - u1, v0, 1 - u0, v1);
    }
}

/* 원판 (고리 하나 · 위를 보면 up = 1) — n 각형 면 하나 (평면 UV) */
static void shDisc(ShPM *m, int part, int ring, int seg, int up) {
    int *ix = (int *)malloc(sizeof(int) * seg);
    float *uv = (float *)malloc(sizeof(float) * 2 * seg);
    for (int j = 0; j < seg; j++) {
        int k = up ? j : seg - 1 - j;
        ix[j] = ring + k;
        double x = m->v[ring + k][0], z = m->v[ring + k][2], r = 0;
        for (int q = 0; q < seg; q++) {
            double rr = hypot(m->v[ring + q][0], m->v[ring + q][2]);
            if (rr > r) r = rr;
        }
        if (r < 1e-12) r = 1;
        uv[j * 2] = (float)(0.5 + 0.5 * x / r);
        uv[j * 2 + 1] = (float)(up ? 0.5 + 0.5 * z / r : 0.5 - 0.5 * z / r);
    }
    shF(m, part, seg, ix, uv);
    free(ix);
    free(uv);
}

static int shClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ── 도형 (단위 상자 안 · 부분 번호는 설명서의 id_k 와 같음 (0 부터)) ── */
/* 원기둥: 1 옆 · 2 위 · 3 아래 */
static void shCylinder(ShPM *m, int seg) {
    seg = shClampI(seg, 3, 128);
    int t = shRing(m, seg, .5, .5, .5, 0), b = shRing(m, seg, -.5, .5, .5, 0);
    shBand(m, 0, t, b, seg, 0, 1, 0);
    shDisc(m, 1, t, seg, 1);
    shDisc(m, 2, b, seg, 0);
}

/* 원뿔: 1 옆 · 2 아래 */
static void shCone(ShPM *m, int seg) {
    seg = shClampI(seg, 3, 128);
    int b = shRing(m, seg, -.5, .5, .5, 0);
    for (int j = 0; j < seg; j++) {
        int k = (j + 1) % seg, ap = shV(m, 0, .5, 0);
        float uv[6] = {(float)(j + .5) / seg, 0, (float)j / seg, 1, (float)(j + 1) / seg, 1};
        shF3(m, 0, ap, b + j, b + k, uv);
    }
    shDisc(m, 1, b, seg, 0);
}

/* 각뿔: 옆면마다 부분 (1 ~ n) · n + 1 = 아래 (꼭대기 꼭짓점 하나) */
static void shPyramid(ShPM *m, int sides) {
    sides = shClampI(sides, 3, 32);
    int b = shRing(m, sides, -.5, .5, .5, M_PI / sides), ap = shV(m, 0, .5, 0);
    for (int j = 0; j < sides; j++) {
        int k = (j + 1) % sides;
        float uv[6] = {.5f, 0, 0, 1, 1, 1};
        shF3(m, j, ap, b + j, b + k, uv);
    }
    shDisc(m, sides, b, sides, 0);
}

/* 캡슐: 위아래 반구 + 가운데 원기둥 (ratio = 원기둥 높이 비율 · 크기 [1, 2, 1] 이면 끝이 반원) — 부분 하나 */
static void shCapsule(ShPM *m, int seg, double ratio) {
    seg = shClampI(seg, 4, 64);
    if (!(ratio >= 0 && ratio <= 0.95)) ratio = 0.5;
    int W = seg * 2, h = seg / 2 < 2 ? 2 : seg / 2;
    double c = ratio / 2, e = (1 - ratio) / 2; /* 끝 반구 높이 e */
    int nr = 2 * h, *ring = (int *)malloc(sizeof(int) * (nr + 1));
    int np = shV(m, 0, .5, 0), sp;
    for (int i = 1; i <= h; i++) {
        double th = M_PI / 2 * i / h;
        ring[i] = shRing(m, W, c + e * cos(th), .5 * sin(th), .5 * sin(th), 0);
    }
    for (int i = 0; i < h; i++) {
        double th = M_PI / 2 * (h - i) / h;
        ring[h + 1 + i] = shRing(m, W, -c - e * cos(th), .5 * sin(th), .5 * sin(th), 0);
    }
    sp = shV(m, 0, -.5, 0);
    int last = 2 * h; /* ring[1 .. 2h] */
    for (int j = 0; j < W; j++) {
        int k = (j + 1) % W;
        float u0 = (float)j / W, u1 = (float)(j + 1) / W;
        float a[6] = {(u0 + u1) / 2, 0, u0, 0.05f, u1, 0.05f};
        shF3(m, 0, np, ring[1] + j, ring[1] + k, a);
        float b[6] = {u0, .95f, (u0 + u1) / 2, 1, u1, .95f};
        shF3(m, 0, ring[last] + j, sp, ring[last] + k, b);
    }
    for (int i = 1; i < last; i++)
        shBand(m, 0, ring[i], ring[i + 1], W, (float)i / (last + 1), (float)(i + 1) / (last + 1), 0);
    free(ring);
}

/* 도넛: 큰 고리 seg · 단면 rs · 굵기 th (0 ~ 1 · 관의 지름 / 바깥 지름) — 부분 하나 · 높이는 관의 지름 (크기 y 로 늘림) */
static void shTorus(ShPM *m, int seg, int rs, double th) {
    seg = shClampI(seg, 3, 128);
    rs = shClampI(rs, 3, 64);
    if (!(th > 0.02 && th <= 1)) th = 0.4;
    if (th > 0.95) th = 0.95;
    double r = th / 2, R = .5 - r; /* r = 관 반지름 · R = 가운데 고리 반지름 */
    int b = m->nv;
    for (int i = 0; i < seg; i++) {
        double a = 2 * M_PI * i / seg;
        for (int j = 0; j < rs; j++) {
            double t = 2 * M_PI * j / rs, d = R + r * cos(t);
            shV(m, d * sin(a), r * sin(t), d * cos(a));
        }
    }
    for (int i = 0; i < seg; i++)
        for (int j = 0; j < rs; j++) {
            int i2 = (i + 1) % seg, j2 = (j + 1) % rs;
            shF4(m, 0, b + i * rs + j2, b + i * rs + j, b + i2 * rs + j, b + i2 * rs + j2, (float)i / seg,
                 1 - (float)(j + 1) / rs, (float)(i + 1) / seg, 1 - (float)j / rs);
        }
}

/* 반구: 위 둥근 면 (y -0.5 ~ 0.5 · 크기 y 를 x 의 반으로 하면 진짜 반구) · 1 둥근 면 · 2 바닥 */
static void shHemisphere(ShPM *m, int seg) {
    seg = shClampI(seg, 4, 64);
    int W = seg * 2, h = seg / 2 < 2 ? 2 : seg / 2, *ring = (int *)malloc(sizeof(int) * (h + 1));
    int np = shV(m, 0, .5, 0);
    for (int i = 1; i <= h; i++) {
        double t = M_PI / 2 * i / h;
        ring[i] = shRing(m, W, -.5 + cos(t), .5 * sin(t), .5 * sin(t), 0);
    }
    for (int j = 0; j < W; j++) {
        int k = (j + 1) % W;
        float u0 = (float)j / W, u1 = (float)(j + 1) / W, v1 = 1.0f / h;
        float a[6] = {(u0 + u1) / 2, 0, u0, v1, u1, v1};
        shF3(m, 0, np, ring[1] + j, ring[1] + k, a);
    }
    for (int i = 1; i < h; i++) shBand(m, 0, ring[i], ring[i + 1], W, (float)i / h, (float)(i + 1) / h, 0);
    shDisc(m, 1, ring[h], W, 0);
    free(ring);
}

/* 쐐기 (비탈): 뒤 (-Z) 가 높고 앞 (+Z) 이 바닥 · 1 비탈 · 2 뒤 · 3 아래 · 4 왼 (-X) · 5 오른 (+X) */
static void shWedge(ShPM *m) {
    int a = shV(m, -.5, -.5, .5), b = shV(m, .5, -.5, .5), c = shV(m, .5, -.5, -.5), d = shV(m, -.5, -.5, -.5),
        e = shV(m, -.5, .5, -.5), f = shV(m, .5, .5, -.5);
    shF4(m, 0, e, a, b, f, 0, 0, 1, 1); /* 비탈 */
    shF4(m, 1, f, c, d, e, 0, 0, 1, 1); /* 뒤 */
    shF4(m, 2, a, d, c, b, 0, 0, 1, 1); /* 아래 */
    {
        float u[6] = {0, 0, 0, 1, 1, 1};
        shF3(m, 3, e, d, a, u);
    } /* 왼 */
    {
        float u[6] = {1, 0, 0, 1, 1, 1};
        shF3(m, 4, f, b, c, u);
    } /* 오른 */
}

/* 지오데식 구 (정이십면체를 level 번 나눔 · 고른 삼각형) — 부분 하나 · UV = 경위도 */
static void shIcosphere(ShPM *m, int level) {
    level = shClampI(level, 0, 4);
    double t = (1 + sqrt(5.0)) / 2;
    static const int F[20][3] = {{0, 11, 5},  {0, 5, 1},  {0, 1, 7},  {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4},
                                 {11, 10, 2}, {10, 7, 6}, {7, 1, 8},  {3, 9, 4},  {3, 4, 2},   {3, 2, 6}, {3, 6, 8},
                                 {3, 8, 9},   {4, 9, 5},  {2, 4, 11}, {6, 2, 10}, {8, 6, 7},   {9, 8, 1}};
    double V0[12][3] = {{-1, t, 0},  {1, t, 0},  {-1, -t, 0}, {1, -t, 0}, {0, -1, t},  {0, 1, t},
                        {0, -1, -t}, {0, 1, -t}, {t, 0, -1},  {t, 0, 1},  {-t, 0, -1}, {-t, 0, 1}};
    int nt = 20, cap = 20;
    for (int l = 0; l < level; l++) cap *= 4;
    int(*T)[3] = (int(*)[3])malloc(sizeof(int) * 3 * cap);
    memcpy(T, F, sizeof F);
    for (int i = 0; i < 12; i++) {
        double L = shLen(V0[i]);
        shV(m, V0[i][0] / L * .5, V0[i][1] / L * .5, V0[i][2] / L * .5);
    }
    for (int l = 0; l < level; l++) {
        int(*N)[3] = (int(*)[3])malloc(sizeof(int) * 3 * nt * 4), nn = 0;
        int ne = 0, cape = nt * 3;
        int(*E)[3] = (int(*)[3])malloc(sizeof(int) * 3 * cape); /* (a, b, 가운데 번호) */
        for (int i = 0; i < nt; i++) {
            int mid[3];
            for (int e = 0; e < 3; e++) {
                int a = T[i][e], b = T[i][(e + 1) % 3], lo = a < b ? a : b, hi = a < b ? b : a, f = -1;
                for (int q = 0; q < ne; q++)
                    if (E[q][0] == lo && E[q][1] == hi) {
                        f = E[q][2];
                        break;
                    }
                if (f < 0) {
                    double p[3];
                    for (int k = 0; k < 3; k++) p[k] = (m->v[a][k] + m->v[b][k]) / 2;
                    double L = shLen(p);
                    f = shV(m, p[0] / L * .5, p[1] / L * .5, p[2] / L * .5);
                    E[ne][0] = lo;
                    E[ne][1] = hi;
                    E[ne][2] = f;
                    ne++;
                }
                mid[e] = f;
            }
            int a = T[i][0], b = T[i][1], c = T[i][2];
            int Q[4][3] = {{a, mid[0], mid[2]}, {b, mid[1], mid[0]}, {c, mid[2], mid[1]}, {mid[0], mid[1], mid[2]}};
            memcpy(N[nn], Q, sizeof Q);
            nn += 4;
        }
        free(E);
        free(T);
        T = N;
        nt = nn;
    }
    for (int i = 0; i < nt; i++) { /* 차례: 밖에서 볼 때 시계 반대 (정이십면체 표는 반대라 뒤집음) */
        int ix[3] = {T[i][0], T[i][2], T[i][1]};
        float uv[6];
        for (int q = 0; q < 3; q++) {
            const double *p = m->v[ix[q]];
            uv[q * 2] = (float)(0.5 + atan2(p[0], p[2]) / (2 * M_PI));
            uv[q * 2 + 1] = (float)(acos(fmax(-1, fmin(1, p[1] / .5))) / M_PI);
        }
        /* 이음매를 넘는 삼각형 */
        for (int q = 0; q < 3; q++) {
            if (uv[q * 2] - uv[((q + 1) % 3) * 2] > .5f) uv[((q + 1) % 3) * 2] += 1;
        }
        for (int q = 0; q < 3; q++) {
            if (uv[((q + 1) % 3) * 2] - uv[q * 2] > .5f) uv[q * 2] += 1;
        }
        double cr[3], e1[3], e2[3];
        for (int k = 0; k < 3; k++) {
            e1[k] = m->v[ix[1]][k] - m->v[ix[0]][k];
            e2[k] = m->v[ix[2]][k] - m->v[ix[0]][k];
        }
        shCross(e1, e2, cr);
        if (cr[0] * m->v[ix[0]][0] + cr[1] * m->v[ix[0]][1] + cr[2] * m->v[ix[0]][2] < 0) {
            int s = ix[1];
            ix[1] = ix[2];
            ix[2] = s;
            float su = uv[2], sv = uv[3];
            uv[2] = uv[4];
            uv[3] = uv[5];
            uv[4] = su;
            uv[5] = sv;
        }
        shF(m, 0, 3, ix, uv);
    }
    free(T);
}

static void shWeld(ShPM *m, double eps);

/* 계단 (n 단 · 앞 (+Z) 이 아래 단 · 뒤가 꼭대기) — 1 디딤판 · 2 챌판 (앞면) · 3 옆 · 4 뒤 · 5 바닥 */
static void shStairs(ShPM *m, int steps) {
    steps = shClampI(steps, 1, 64);
    double dz = 1.0 / steps, dy = 1.0 / steps;
    for (int s = 0; s < steps; s++) {
        double z0 = .5 - s * dz, z1 = z0 - dz, yt = -.5 + (s + 1) * dy; /* 단 s: z1 ~ z0 · 높이 -0.5 ~ yt */
        int a = shV(m, -.5, yt, z0), b = shV(m, .5, yt, z0), c = shV(m, .5, yt, z1),
            d = shV(m, -.5, yt, z1); /* 디딤판 */
        shF4(m, 0, d, a, b, c, 0, 0, 1, 1);
        int e = shV(m, -.5, yt - dy, z0), f = shV(m, .5, yt - dy, z0);
        shF4(m, 1, a, e, f, b, 0, 0, 1, 1); /* 챌판 */
        /* 옆 (기둥 하나씩) */
        int g = shV(m, -.5, -.5, z0), h = shV(m, -.5, -.5, z1), i = shV(m, .5, -.5, z0), j = shV(m, .5, -.5, z1);
        shF4(m, 2, d, h, g, a, 0, 0, 1, 1);
        shF4(m, 2, b, i, j, c, 0, 0, 1, 1);
        (void)e;
        (void)f;
    }
    /* 뒤 */
    int a = shV(m, .5, .5, -.5), b = shV(m, .5, -.5, -.5), c = shV(m, -.5, -.5, -.5), d = shV(m, -.5, .5, -.5);
    shF4(m, 3, a, b, c, d, 0, 0, 1, 1);
    /* 바닥 */
    int e = shV(m, -.5, -.5, .5), f = shV(m, .5, -.5, .5), g = shV(m, .5, -.5, -.5), h = shV(m, -.5, -.5, -.5);
    shF4(m, 4, e, h, g, f, 0, 0, 1, 1);
    shWeld(m, 1e-7);
}

/* 관 (속 빈 원기둥 · th = 벽 두께 / 반지름 0 ~ 1) — 1 바깥 · 2 안 · 3 위 · 4 아래 */
static void shTube(ShPM *m, int seg, double th) {
    seg = shClampI(seg, 3, 128);
    if (!(th > 0.01 && th < 1)) th = 0.25;
    double ri = .5 * (1 - th);
    int ot = shRing(m, seg, .5, .5, .5, 0), ob = shRing(m, seg, -.5, .5, .5, 0), it = shRing(m, seg, .5, ri, ri, 0),
        ib = shRing(m, seg, -.5, ri, ri, 0);
    shBand(m, 0, ot, ob, seg, 0, 1, 0);
    shBand(m, 1, it, ib, seg, 0, 1, 1);
    for (int j = 0; j < seg; j++) {
        int k = (j + 1) % seg;
        float u0 = (float)j / seg, u1 = (float)(j + 1) / seg;
        shF4(m, 2, it + j, ot + j, ot + k, it + k, u0, 0, u1, 1);
        shF4(m, 3, ob + j, ib + j, ib + k, ob + k, u0, 0, u1, 1);
    }
}

/* 아치 (반원 고리를 Z 로 · 아래가 열림 · 크기 y 를 x 의 반으로 하면 둥근 아치) — 1 바깥 · 2 안 · 3 앞 · 4 뒤 · 5 바닥 (발) */
static void shArch(ShPM *m, int seg, double th) {
    seg = shClampI(seg, 2, 128);
    if (!(th > 0.01 && th < 1)) th = 0.3;
    double ro = .5, ri = .5 * (1 - th);
    int n = seg + 1;
    int of = m->nv;
    for (int j = 0; j < n; j++) {
        double a = M_PI * j / seg;
        shV(m, -ro * cos(a), -.5 + sin(a), .5);
    }
    int ob = m->nv;
    for (int j = 0; j < n; j++) {
        double a = M_PI * j / seg;
        shV(m, -ro * cos(a), -.5 + sin(a), -.5);
    }
    int iF = m->nv;
    for (int j = 0; j < n; j++) {
        double a = M_PI * j / seg;
        shV(m, -ri * cos(a), -.5 + sin(a) * (ri / ro), .5);
    }
    int iB = m->nv;
    for (int j = 0; j < n; j++) {
        double a = M_PI * j / seg;
        shV(m, -ri * cos(a), -.5 + sin(a) * (ri / ro), -.5);
    }
    for (int j = 0; j < seg; j++) {
        float u0 = (float)j / seg, u1 = (float)(j + 1) / seg;
        shF4(m, 0, ob + j + 1, ob + j, of + j, of + j + 1, u0, 0, u1, 1); /* 바깥 (위를 봄) */
        shF4(m, 1, iF + j + 1, iF + j, iB + j, iB + j + 1, u0, 0, u1, 1); /* 안 (아래를 봄) */
        shF4(m, 2, of + j + 1, of + j, iF + j, iF + j + 1, u0, 0, u1, 1); /* 앞 */
        shF4(m, 3, iB + j + 1, iB + j, ob + j, ob + j + 1, u0, 0, u1, 1);
    } /* 뒤 */
    shF4(m, 4, of, ob, iB, iF, 0, 0, 1, 1);
    shF4(m, 4, iF + seg, iB + seg, ob + seg, of + seg, 0, 0, 1, 1); /* 두 발 바닥 */
}

/* 꼭짓점 붙이기 (같은 자리 = 하나 · 면의 번호를 고침) — 반올림 격자로 */
static void shWeld(ShPM *m, double eps) {
    int *map = (int *)malloc(sizeof(int) * (m->nv + 1)), nn = 0;
    double(*nv)[3] = (double(*)[3])malloc(sizeof(double) * 3 * (m->nv + 1));
    for (int i = 0; i < m->nv; i++) {
        int f = -1;
        for (int j = 0; j < nn && f < 0; j++)
            if (fabs(nv[j][0] - m->v[i][0]) < eps && fabs(nv[j][1] - m->v[i][1]) < eps &&
                fabs(nv[j][2] - m->v[i][2]) < eps)
                f = j;
        if (f < 0) {
            memcpy(nv[nn], m->v[i], sizeof(double) * 3);
            f = nn++;
        }
        map[i] = f;
    }
    for (int c = 0; c < m->nc; c++) m->fc[c] = map[m->fc[c]];
    free(m->v);
    m->v = nv;
    m->nv = nn;
    m->capv = nn + 1;
    free(map);
}

/* 둥근 상자 (모서리 반지름 r · 0 ~ 0.5 · 둥근 띠 seg 칸) — 부분 = 큐브의 면 차례 (1 위 · 2 +X · 3 -Z · 4 -X · 5 +Z ·
 * 6 아래) */
static void shRoundBox(ShPM *m, double r, int seg) {
    if (!(r >= 0.005 && r <= 0.5)) r = 0.12;
    seg = shClampI(seg, 1, 16);
    int N = 2 * seg + 1;
    double *c = (double *)malloc(sizeof(double) * (N + 1)); /* 한 변의 좌표 (끝 띠는 촘촘히) */
    for (int k = 0; k <= seg; k++) c[k] = -.5 + r * (1 - cos(M_PI / 2 * k / seg));
    for (int k = 0; k <= seg; k++) c[N - k] = -c[k];
    if (r >= 0.5 - 1e-9)
        for (int k = 0; k <= N; k++) c[k] = -.5 + (double)k / N;
    static const double F[6][3][3] = {/* 면: 가운데 · u 방향 · v 방향 (밖에서 볼 때 u 오른쪽 · v 아래) */
                                      {{0, .5, 0}, {1, 0, 0}, {0, 0, 1}},    {{.5, 0, 0}, {0, 0, -1}, {0, -1, 0}},
                                      {{0, 0, -.5}, {-1, 0, 0}, {0, -1, 0}}, {{-.5, 0, 0}, {0, 0, 1}, {0, -1, 0}},
                                      {{0, 0, .5}, {1, 0, 0}, {0, -1, 0}},   {{0, -.5, 0}, {1, 0, 0}, {0, 0, -1}}};
    double core = .5 - r;
    for (int f = 0; f < 6; f++) {
        int base = m->nv;
        for (int j = 0; j <= N; j++)
            for (int i = 0; i <= N; i++) {
                double p[3], q[3], d[3];
                for (int a = 0; a < 3; a++) p[a] = F[f][0][a] + F[f][1][a] * c[i] + F[f][2][a] * c[j];
                for (int a = 0; a < 3; a++) {
                    q[a] = p[a] < -core ? -core : p[a] > core ? core : p[a];
                    d[a] = p[a] - q[a];
                }
                double L = shLen(d);
                if (L > 1e-12)
                    for (int a = 0; a < 3; a++) q[a] += d[a] / L * r;
                else memcpy(q, p, sizeof q);
                shV(m, q[0], q[1], q[2]);
            }
        for (int j = 0; j < N; j++)
            for (int i = 0; i < N; i++) {
                int a = base + j * (N + 1) + i;
                shF4(m, f, a, a + N + 1, a + N + 2, a + 1, (float)(c[i] + .5), (float)(c[j] + .5),
                     (float)(c[i + 1] + .5), (float)(c[j + 1] + .5));
            }
    }
    free(c);
    shWeld(m, 1e-7);
}

/* 회전체: 옆모양 점 [반지름, 높이] n 개를 Y 축 둘레로 seg 번 (반지름 0 = 축 위 한 점) — 부분 하나 · 위에서 아래
 * 차례로 주면 밖을 봄 */
static void shLathe(ShPM *m, const double (*pr)[2], int n, int seg) {
    seg = shClampI(seg, 3, 128);
    if (n < 2) return;
    int *row = (int *)malloc(sizeof(int) * n), *pole = (int *)malloc(sizeof(int) * n);
    int up = pr[0][1] >= pr[n - 1][1]; /* 위 → 아래 차례이면 그대로 (밖) · 아래 → 위면 뒤집음 */
    for (int k = 0; k < n; k++) {
        pole[k] = fabs(pr[k][0]) < 1e-9;
        row[k] = pole[k] ? shV(m, 0, pr[k][1], 0) : shRing(m, seg, pr[k][1], fabs(pr[k][0]), fabs(pr[k][0]), 0);
    }
    for (int k = 0; k + 1 < n; k++) {
        int a = up ? k : k + 1, b = up ? k + 1 : k;
        float v0 = (float)k / (n - 1), v1 = (float)(k + 1) / (n - 1);
        if (!up) {
            float t = v0;
            v0 = v1;
            v1 = t;
        }
        for (int j = 0; j < seg; j++) {
            int q = (j + 1) % seg;
            float u0 = (float)j / seg, u1 = (float)(j + 1) / seg;
            if (pole[a] && pole[b]) continue;
            if (pole[a]) {
                float uv[6] = {(u0 + u1) / 2, v0, u0, v1, u1, v1};
                shF3(m, 0, row[a], row[b] + j, row[b] + q, uv);
            } else if (pole[b]) {
                float uv[6] = {u0, v0, (u0 + u1) / 2, v1, u1, v0};
                shF3(m, 0, row[a] + j, row[b], row[a] + q, uv);
            } else shF4(m, 0, row[a] + j, row[b] + j, row[b] + q, row[a] + q, u0, v0, u1, v1);
        }
    }
    free(row);
    free(pole);
}

/* 돌출 — 외곽선 (x, y 점 n 개) 과 구멍들을 z 로 두께 d 만큼 (앞 z = +d/2 · 뒤 -d/2) · 부분 0 앞면 · 1 뒷면 · 2 옆면
 *   외곽선은 시계 반대 · 구멍은 시계 방향으로 맞춤 · 앞뒤 면 = 구멍을 다리로 이은 뒤 귀 자르기 (ear clipping) */
static double shArea2(const double (*P)[2], const int *ix, int n) {
    double a = 0;
    for (int i = 0; i < n; i++) {
        const double *p = P[ix[i]], *q = P[ix[(i + 1) % n]];
        a += p[0] * q[1] - q[0] * p[1];
    }
    return a;
}

/* 선분 ab · cd 가 끝점 말고 엇갈림 */
static int shSegX(const double *a, const double *b, const double *c, const double *d) {
    double d1 = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]),
           d2 = (b[0] - a[0]) * (d[1] - a[1]) - (b[1] - a[1]) * (d[0] - a[0]);
    double d3 = (d[0] - c[0]) * (a[1] - c[1]) - (d[1] - c[1]) * (a[0] - c[0]),
           d4 = (d[0] - c[0]) * (b[1] - c[1]) - (d[1] - c[1]) * (b[0] - c[0]);
    return ((d1 > 1e-12 && d2 < -1e-12) || (d1 < -1e-12 && d2 > 1e-12)) &&
           ((d3 > 1e-12 && d4 < -1e-12) || (d3 < -1e-12 && d4 > 1e-12));
}
