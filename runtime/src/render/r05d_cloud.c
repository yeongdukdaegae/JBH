/* render/r05d_cloud.c — 3D 구름 (tra.setUltCloud)
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀)
 *   구름 모양 = 밀도 격자 (안개 칸) 네 벌 — 내장 뭉게구름 또는 setCloud 에 준 3D 모델 (.glb · .obj …) 의 속을 채운 것
 *     + 가장자리 잡음
 *   빛 = 격자마다 해 쪽으로 지나온 안개의 두께 → 스며든 빛 · 하늘빛 · 해를 등지면 테두리가 빛남
 *   그리기 = 구름마다 카메라 쪽에서 본 모습을 부피 적분으로 그림 한 장에 굽고, 그 방향을 보는 판으로 띄움
 *     보는 방향이나 해가 바뀌면 프레임마다 조금씩 다시 굽고 서서히 바꿈 — GL · WebGL · 기본 그리기가 같은 그림
 *   자리 = 바람을 따라 흐르는 16 × 16 칸 무늬 (칸마다 있을지 · 크기 · 높이가 정해짐) · 땅 그림자도 같은 무늬 */
#define UN 96
#define UH 48
#define ULN 48
#define ULH 24
#define UPER 16
#define UEXT 26.0 /* 안개 짙기 (격자 폭 1 을 지날 때의 광학 두께) */

typedef struct {
    unsigned char *d, *l;
} UVol;

static UVol UVS[4];
static char UVkey[260];
static int UVok;
static double UVlit[3];
static unsigned UVgen;

static double uhash(int x, int y, int z, int s) {
    unsigned h =
        (unsigned)x * 374761393u + (unsigned)y * 668265263u + (unsigned)z * 2147483647u + (unsigned)s * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    h *= 2246822519u;
    return ((h ^ (h >> 13)) & 0xffffff) / 16777215.0;
}

static double unoise(double x, double y, double z, int s) {
    int a = (int)floor(x), b = (int)floor(y), c = (int)floor(z);
    double u = x - a, v = y - b, w = z - c;
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
    w = w * w * (3 - 2 * w);
    double r = 0;
    for (int k = 0; k < 8; k++)
        r += uhash(a + (k & 1), b + ((k >> 1) & 1), c + (k >> 2), s) * ((k & 1) ? u : 1 - u) *
             (((k >> 1) & 1) ? v : 1 - v) * ((k >> 2) ? w : 1 - w);
    return r;
}

/* 뭉글뭉글 (1 = 볼록) */
static double ubillow(double x, double y, double z, int s) {
    double a = 0.5, r = 0, n = 0;
    for (int o = 0; o < 4; o++) {
        r += a * fabs(2 * unoise(x, y, z, s + o * 7) - 1);
        n += a;
        x *= 2.07;
        y *= 2.07;
        z *= 2.07;
        a *= 0.55;
    }
    return 1 - r / n;
}

typedef struct {
    int v, n, model;
    double b[40][4];
    float *occ;
    unsigned char *d;
} UShapeJ;

static void uShapeRows(void *cx, int k0, int k1) {
    UShapeJ *J = cx;
    for (int k = k0; k < k1; k++)
        for (int j = 0; j < UH; j++)
            for (int i = 0; i < UN; i++) {
                double x = (i + 0.5) / UN - 0.5, y = ((j + 0.5) / UH - 0.5) * 0.5, z = (k + 0.5) / UN - 0.5, f, d = 0;
                if (J->model) f = J->occ[((size_t)k * UH + j) * UN + i];
                else {
                    f = 1;
                    for (int q = 0; q < J->n; q++) {
                        double *b = J->b[q], dx = x - b[0], dy = (y - b[1]) * 1.12, dz = z - b[2],
                               t = 1 - sqrt(dx * dx + dy * dy + dz * dz) / b[3];
                        if (t > 0) f *= 1 - fmin(1, t * 1.05);
                    }
                    f = 1 - f;
                }
                if (f > 0.002) {
                    double nz = ubillow(x * 11 + J->v * 5.3, y * 12, z * 11, 11 + J->v * 31);
                    d = J->model
                            ? skySm(0.30, 0.72, f + (nz - 0.62) * 0.75)
                            : skySm(0.05, 0.62, f + (nz - 0.70) * 1.5) * skySm(-0.19, -0.13, y + (nz - 0.6) * 0.09);
                    double e = fmin(fmin(0.5 - fabs(x), 0.5 - fabs(z)), 0.25 - fabs(y));
                    d *= skySm(0, 0.03, e);
                }
                J->d[((size_t)k * UH + j) * UN + i] = (unsigned char)(d * 255 + 0.5);
            }
}

static void uBlur(float *o, int ax) { /* 한 축 [1 2 1]/4 두 번 */
    static const int ST[3] = {1, UN, UN * UH};
    int D[3] = {UN, UH, UN}, n = D[ax], st = ST[ax];
    float t[UN];
    for (int a = 0; a < D[(ax + 1) % 3]; a++)
        for (int b = 0; b < D[(ax + 2) % 3]; b++) {
            float *p = o + (size_t)a * ST[(ax + 1) % 3] + (size_t)b * ST[(ax + 2) % 3];
            for (int r = 0; r < 2; r++) {
                for (int i = 0; i < n; i++) t[i] = p[(size_t)i * st];
                for (int i = 0; i < n; i++)
                    p[(size_t)i * st] = (t[i > 0 ? i - 1 : 0] + 2 * t[i] + t[i < n - 1 ? i + 1 : n - 1]) * 0.25f;
            }
        }
}

/* 모델 속을 채움: 칸마다 위로 쏜 줄이 면을 지난 횟수 (겉 · 안 방향 셈) + 얇은 면은 면 자체 */
static float *uVoxel(const Model3 *m, int rot) {
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int i = 0; i < m->nv; i++)
        for (int q = 0; q < 3; q++) {
            lo[q] = fmin(lo[q], m->v[i][q]);
            hi[q] = fmax(hi[q], m->v[i][q]);
        }
    double w = fmax(hi[0] - lo[0], hi[2] - lo[2]), h = hi[1] - lo[1];
    if (!(w > 0) && !(h > 0)) return NULL;
    double sc = fmin(0.80 * UN / fmax(w, 1e-9), 0.80 * UH / fmax(h, 1e-9));
    float *o = jb_calloc(sizeof(float) * UN * UH * UN);
    int *acc = jb_calloc(sizeof(int) * UN * (UH + 1) * UN);
    for (int p = 0; p < m->np; p++)
        for (int t = 0; t < m->p[p].ntri; t++) {
            double P[3][3];
            for (int e = 0; e < 3; e++) {
                const double *v = m->v[m->p[p].t[t][e]];
                double x = (v[0] - (lo[0] + hi[0]) / 2) * sc, y = (v[1] - (lo[1] + hi[1]) / 2) * sc,
                       z = (v[2] - (lo[2] + hi[2]) / 2) * sc;
                for (int r = 0; r < rot; r++) {
                    double q = x;
                    x = z;
                    z = -q;
                }
                P[e][0] = x + UN / 2.0;
                P[e][1] = y + UH / 2.0;
                P[e][2] = z + UN / 2.0;
            }
            double L = 0;
            for (int e = 0; e < 3; e++) {
                double s = 0;
                for (int q = 0; q < 3; q++) {
                    double d = P[(e + 1) % 3][q] - P[e][q];
                    s += d * d;
                }
                L = fmax(L, sqrt(s));
            }
            int n = (int)fmin(200, ceil(L * 1.5)) + 1;
            for (int a = 0; a <= n; a++)
                for (int b = 0; a + b <= n; b++) {
                    double u = (double)a / n, v = (double)b / n;
                    int c[3];
                    for (int q = 0; q < 3; q++) c[q] = (int)(P[0][q] * (1 - u - v) + P[1][q] * u + P[2][q] * v);
                    if (c[0] >= 0 && c[0] < UN && c[1] >= 0 && c[1] < UH && c[2] >= 0 && c[2] < UN)
                        o[((size_t)c[2] * UH + c[1]) * UN + c[0]] = 0.7f;
                }
            double ar = (P[1][0] - P[0][0]) * (P[2][2] - P[0][2]) - (P[2][0] - P[0][0]) * (P[1][2] - P[0][2]);
            if (fabs(ar) < 1e-9) continue;
            int x0 = (int)fmax(0, floor(fmin(P[0][0], fmin(P[1][0], P[2][0])))),
                x1 = (int)fmin(UN - 1, ceil(fmax(P[0][0], fmax(P[1][0], P[2][0])))),
                z0 = (int)fmax(0, floor(fmin(P[0][2], fmin(P[1][2], P[2][2])))),
                z1 = (int)fmin(UN - 1, ceil(fmax(P[0][2], fmax(P[1][2], P[2][2]))));
            for (int z = z0; z <= z1; z++)
                for (int x = x0; x <= x1; x++) {
                    double px = x + 0.5013, pz = z + 0.4987,
                           a1 = ((px - P[0][0]) * (P[2][2] - P[0][2]) - (P[2][0] - P[0][0]) * (pz - P[0][2])) / ar,
                           a2 = ((P[1][0] - P[0][0]) * (pz - P[0][2]) - (px - P[0][0]) * (P[1][2] - P[0][2])) / ar;
                    if (a1 < 0 || a2 < 0 || a1 + a2 > 1) continue;
                    int y = (int)ceil(P[0][1] + a1 * (P[1][1] - P[0][1]) + a2 * (P[2][1] - P[0][1]) - 0.5);
                    y = y < 0 ? 0 : y > UH ? UH : y;
                    acc[((size_t)z * (UH + 1) + y) * UN + x] += ar > 0 ? 1 : -1;
                }
        }
    /* 닫히지 않은 줄 = 면만 */
    for (int z = 0; z < UN; z++)
        for (int x = 0; x < UN; x++) {
            int s = 0;
            for (int y = 0; y <= UH; y++) s += acc[((size_t)z * (UH + 1) + y) * UN + x];
            if (s) continue;
            s = 0;
            for (int y = 0; y < UH; y++) {
                s += acc[((size_t)z * (UH + 1) + y) * UN + x];
                if (s) o[((size_t)z * UH + y) * UN + x] = 1;
            }
        }
    free(acc);
    for (int r = 0; r < 2; r++)
        for (int a = 0; a < 3; a++) uBlur(o, a);
    return o;
}

static int uIsModel(const char *t) {
    const char *e = strrchr(t, '.');
    if (!e) return 0;
    static const char *X[] = {".glb", ".gltf", ".obj", ".stl", ".ply"};
    for (int i = 0; i < 5; i++)
        if (!strcasecmp(e, X[i])) return 1;
    return 0;
}

static void uDetail(void);

static int uShapes(void) {
    const char *key = uIsModel(SKY_CLOUD.tex) ? SKY_CLOUD.tex : "";
    if (UVok && !strcmp(key, UVkey)) return 1;
    Model3 *m = NULL;
    if (key[0]) {
        char err[300] = "";
        m = m3_load(key, err, sizeof err);
        if (!m) {
            rt_sys("구름 모델을 읽을 수 없어 기본 구름으로 그립니다: %s", err[0] ? err : key);
        }
    }
    for (int v = 0; v < 4; v++) {
        UShapeJ J;
        memset(&J, 0, sizeof J);
        J.v = v;
        if (!UVS[v].d) {
            UVS[v].d = jb_alloc((size_t)UN * UH * UN);
            UVS[v].l = jb_alloc((size_t)ULN * ULH * ULN);
        }
        J.d = UVS[v].d;
        if (m) {
            J.occ = uVoxel(m, v);
            J.model = J.occ != NULL;
        }
        /* 납작한 바닥 위에 가운데가 높은 공 여럿 */
        if (!J.model) {
            J.n = 26 + v * 3;
            double ea = 0.30 + 0.05 * uhash(v, 1, 0, 3), eb = 0.17 + 0.09 * uhash(v, 2, 0, 3), th = v * 0.8;
            for (int q = 0; q < J.n; q++) {
                double a = uhash(q, v, 1, 5) * 2 * M_PI, r = sqrt(uhash(q, v, 2, 5)), x = cos(a) * r * ea,
                       z = sin(a) * r * eb, up = 1 - r * r, R = 0.075 + 0.10 * up * (0.5 + 0.5 * uhash(q, v, 3, 5));
                J.b[q][0] = x * cos(th) - z * sin(th);
                J.b[q][2] = x * sin(th) + z * cos(th);
                J.b[q][1] = -0.16 + R * 0.5 + 0.21 * up * uhash(q, v, 4, 5);
                J.b[q][3] = R;
            }
        }
        jb_pfor(UN, uShapeRows, &J, 8);
        free(J.occ);
    }
    snprintf(UVkey, sizeof UVkey, "%s", key);
    UVok = 1;
    UVlit[0] = UVlit[1] = UVlit[2] = 0;
    UVgen++;
    uDetail();
    return 1;
}

/* 자리 (−0.5 ~ 0.5 · −0.25 ~ 0.25) → 0 ~ 1 (이은 값) */
static double uAt(const unsigned char *g, int nx, int ny, double x, double y, double z) {
    x = (x + 0.5) * nx - 0.5;
    y = (y * 2 + 0.5) * ny - 0.5;
    z = (z + 0.5) * nx - 0.5;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (z < 0) z = 0;
    if (x > nx - 1.001) x = nx - 1.001;
    if (y > ny - 1.001) y = ny - 1.001;
    if (z > nx - 1.001) z = nx - 1.001;
    int a = (int)x, b = (int)y, c = (int)z;
    float u = (float)(x - a), v = (float)(y - b), w = (float)(z - c);
    const unsigned char *p = g + ((size_t)c * ny + b) * nx + a, *q = p + (size_t)ny * nx;
    float e = (p[0] * (1 - u) + p[1] * u) * (1 - v) + (p[nx] * (1 - u) + p[nx + 1] * u) * v,
          f = (q[0] * (1 - u) + q[1] * u) * (1 - v) + (q[nx] * (1 - u) + q[nx + 1] * u) * v;
    return (e * (1 - w) + f * w) * (1 / 255.0f);
}

static unsigned char *UDT;

enum { UDN = 32 }; /* 이어지는 잔 무늬 (가장자리를 뭉글뭉글 갉아 냄) */

static void uDetail(void) {
    if (UDT) return;
    UDT = jb_alloc(UDN * UDN * UDN);
    for (int z = 0; z < UDN; z++)
        for (int y = 0; y < UDN; y++)
            for (int x = 0; x < UDN; x++) {
                double r = 0, a = 0.6;
                int P = 4;
                /* 이어지는 점 무늬: 가장 가까운 점까지 */
                for (int o = 0; o < 2; o++, P *= 2, a *= 0.6) {
                    double m = 9;
                    double X = (x + 0.5) / UDN * P, Y = (y + 0.5) / UDN * P, Z = (z + 0.5) / UDN * P;
                    int i = (int)X, j = (int)Y, k = (int)Z;
                    for (int q = 0; q < 27; q++) {
                        int I = i + q % 3 - 1, J = j + q / 3 % 3 - 1, K = k + q / 9 - 1, A = (I + P) % P,
                            B = (J + P) % P, C = (K + P) % P;
                        double dx = I + uhash(A, B, C, 21 + o) - X, dy = J + uhash(A, B, C, 31 + o) - Y,
                               dz = K + uhash(A, B, C, 41 + o) - Z;
                        m = fmin(m, dx * dx + dy * dy + dz * dz);
                    }
                    r += a * fmin(1, sqrt(m));
                }
                UDT[(z * UDN + y) * UDN + x] = (unsigned char)(fmin(1, r / 0.96 * 1.25) * 255);
            }
}

static double uDet(double x, double y, double z) {
    x *= UDN * 9.0;
    y *= UDN * 9.0;
    z *= UDN * 9.0;
    int a = (int)floor(x), b = (int)floor(y), c = (int)floor(z);
    float u = (float)(x - a), v = (float)(y - b), w = (float)(z - c);
    float r[2];
    int M = UDN - 1;
    for (int k = 0; k < 2; k++) {
        const unsigned char *p = UDT + ((c + k) & M) * UDN * UDN;
        const unsigned char *q0 = p + (b & M) * UDN, *q1 = p + ((b + 1) & M) * UDN;
        int A = a & M, B = (a + 1) & M;
        r[k] = (q0[A] * (1 - u) + q0[B] * u) * (1 - v) + (q1[A] * (1 - u) + q1[B] * u) * v;
    }
    return (r[0] * (1 - w) + r[1] * w) * (1 / 255.0f);
}

typedef struct {
    UVol *V;
    double L[3];
} ULitJ;

static void uLitRows(void *cx, int k0, int k1) {
    ULitJ *J = cx;
    const double st = 0.028;
    for (int k = k0; k < k1; k++)
        for (int j = 0; j < ULH; j++)
            for (int i = 0; i < ULN; i++) {
                double p[3] = {(i + 0.5) / ULN - 0.5, ((j + 0.5) / ULH - 0.5) * 0.5, (k + 0.5) / ULN - 0.5}, t = 0;
                for (int s = 0; s < 24 && t < 0.5; s++) {
                    for (int q = 0; q < 3; q++) p[q] += J->L[q] * st;
                    if (fabs(p[0]) > 0.5 || fabs(p[1]) > 0.25 || fabs(p[2]) > 0.5) break;
                    t += uAt(J->V->d, UN, UH, p[0], p[1], p[2]) * st;
                }
                /* 곧은 빛 + 여러 번 흩어져 깊이 스며든 빛 */
                J->V->l[((size_t)k * ULH + j) * ULN + i] =
                    (unsigned char)(255 * (0.55 * exp(-UEXT * 0.55 * t) + 0.45 * exp(-UEXT * 0.09 * t)) + 0.5);
            }
}

/* 구름 하나의 그림 */
typedef struct {
    int i, j, seen, vis;
    SDL_Texture *t, *ot;
    double e[3], ux[3], uy[3], oux[3], ouy[3], t0, dist;
    unsigned key;
} USlot;

static USlot USL[320];
static int nUSL;
#define URAD 0.53

typedef struct {
    USlot *s;
    int on, N, row;
    unsigned key;
    UVol *V;
    double e[3], ux[3], uy[3], L[3], sun[3], at[3], ab[3], hz[3], hk, ph;
    unsigned char *px;
} UBake;

static UBake UBK;

static void uBakeRows(void *cx, int y0, int y1) {
    UBake *B = cx;
    const int N = B->N;
    const double ds = 0.017;
    y0 += B->row;
    y1 += B->row;
    for (int y = y0; y < y1; y++)
        for (int x = 0; x < N; x++) {
            unsigned char *o = B->px + ((size_t)y * N + x) * 4;
            o[0] = o[1] = o[2] = 200;
            o[3] = 0;
            double X = ((x + 0.5) / N * 2 - 1) * URAD, Y = (1 - (y + 0.5) / N * 2) * URAD, a[3], t0 = -0.8, t1 = 0.8;
            static const double H[3] = {0.5, 0.25, 0.5};
            for (int q = 0; q < 3; q++) {
                a[q] = B->ux[q] * X + B->uy[q] * Y;
                double d = B->e[q];
                if (fabs(d) < 1e-6) {
                    if (fabs(a[q]) > H[q]) t1 = -9;
                } else {
                    double p = (-H[q] - a[q]) / d, r = (H[q] - a[q]) / d;
                    if (p > r) {
                        double z = p;
                        p = r;
                        r = z;
                    }
                    t0 = fmax(t0, p);
                    t1 = fmin(t1, r);
                }
            }
            if (t1 <= t0) continue;
            double T = 1, C[3] = {0, 0, 0}, t = t1 - ds * uhash(x, y, 0, 77);
            while (t > t0) {
                double p[3] = {a[0] + B->e[0] * t, a[1] + B->e[1] * t, a[2] + B->e[2] * t},
                       d = uAt(B->V->d, UN, UH, p[0], p[1], p[2]);
                t -= ds;
                if (d < 0.004) {
                    t -= ds * 0.6;
                    continue;
                }
                if (d < 0.97) {
                    d -= (1 - d) * 0.75 * uDet(p[0], p[1], p[2]);
                    if (d < 0.004) continue;
                }
                double dt = exp(-UEXT * 2.0 * d * ds), l = uAt(B->V->l, ULN, ULH, p[0], p[1], p[2]) * B->ph,
                       hy = p[1] * 2 + 0.5, w = T * (1 - dt), pw = 0.72 + 0.28 * d;
                for (int q = 0; q < 3; q++) C[q] += w * (B->sun[q] * l * pw + B->ab[q] + (B->at[q] - B->ab[q]) * hy);
                T *= dt;
                if (T < 0.015) {
                    T = 0;
                    break;
                }
            }
            double A = 1 - T;
            if (A < 0.003) continue;
            for (int q = 0; q < 3; q++) {
                double c = C[q] / A;
                c = c > 0.8 ? 0.8 + (1 - exp(-(c - 0.8) / 0.22)) * 0.2 : c;
                c = c * 255 * (1 - B->hk) + B->hz[q] * B->hk;
                o[q] = (unsigned char)(c < 0 ? 0 : c > 255 ? 255 : c);
            }
            o[3] = (unsigned char)(A * 255 + 0.5);
        }
}

/* 칸 (i, j) 의 구름: 있는지 · 크기 (0.65 ~ 1.25) · 칸 안 자리 · 높이 흔들림 · 돌려주는 값 = 모양 1 ~ 4 */
static int uCell0(int i, int j, double *sz, double *ox, double *oz, double *oy) {
    /* 몰린 곳 · 트인 곳 */
    int a = ((i % UPER) + UPER) % UPER, b = ((j % UPER) + UPER) % UPER;
    double g = unoise(a * 0.31, b * 0.31, 0.5, 91);
    if (uhash(a, b, 0, 61) > 0.18 + 0.78 * g) return 0;
    *sz = 0.65 + 0.6 * uhash(a, b, 1, 61);
    *ox = 0.28 + 0.44 * uhash(a, b, 2, 61);
    *oz = 0.28 + 0.44 * uhash(a, b, 3, 61);
    *oy = uhash(a, b, 4, 61) - 0.5;
    return 1 + (int)(uhash(a, b, 5, 61) * 3.999);
}

static int uCell(int i, int j, double *sz, double *ox, double *oz, double *oy) { /* 무늬는 바뀌지 않으므로 한 번만 셈 */

    static struct {
        int v;
        double q[4];
    } T[UPER][UPER];

    static int ok;
    if (!ok) {
        ok = 1;
        for (int b = 0; b < UPER; b++)
            for (int a = 0; a < UPER; a++)
                T[b][a].v = uCell0(a, b, &T[b][a].q[0], &T[b][a].q[1], &T[b][a].q[2], &T[b][a].q[3]);
    }
    int a = ((i % UPER) + UPER) % UPER, b = ((j % UPER) + UPER) % UPER;
    *sz = T[b][a].q[0];
    *ox = T[b][a].q[1];
    *oz = T[b][a].q[2];
    *oy = T[b][a].q[3];
    return T[b][a].v;
}

static double uWide(void) { return fmin(900, fmax(24, SKY_CLOUD.h * 0.8)); } /* 구름 하나의 폭 (높이에 맞춤) */

#define UCELL (uWide() * 1.25)
static Img *UMASK;
static unsigned UMgen;

static Img *ultMask(double *T) { /* 땅 그림자용: 16 칸 무늬를 위에서 본 덮임 (한 번) */
    if (!SKY_CLOUD.ult || !UVok) return NULL;
    *T = UCELL * UPER;

    enum { N = 512 };

    if (UMASK && UMgen == UVgen) return UMASK;
    UMgen = UVgen;
    float *A = jb_calloc(sizeof(float) * N * N), *col = jb_alloc(sizeof(float) * UN * UN * 4);
    for (int v = 0; v < 4; v++)
        for (int k = 0; k < UN; k++)
            for (int i = 0; i < UN; i++) {
                double s = 0;
                for (int j = 0; j < UH; j++) s += UVS[v].d[((size_t)k * UH + j) * UN + i];
                col[((size_t)v * UN + k) * UN + i] = (float)(1 - exp(-UEXT * s / 255 * 0.5 / UH));
            }
    double cw = (double)N / UPER;
    for (int b = 0; b < UPER; b++)
        for (int a = 0; a < UPER; a++) {
            double sz, ox, oz, oy;
            int v = uCell(a, b, &sz, &ox, &oz, &oy);
            if (!v) continue;
            double W = sz / 1.25 * cw, cx = (a + ox) * cw, cy = (b + oz) * cw;
            int r = (int)ceil(W / 2);
            for (int y = -r; y <= r; y++)
                for (int x = -r; x <= r; x++) {
                    int i = (int)((x / W + 0.5) * UN), k = (int)((y / W + 0.5) * UN);
                    if (i < 0 || k < 0 || i >= UN || k >= UN) continue;
                    float c = col[((size_t)(v - 1) * UN + k) * UN + i];
                    int X = ((int)(cx + x) % N + N) % N, Y = ((int)(cy + y) % N + N) % N;
                    float *p = &A[(size_t)Y * N + X];
                    *p = 1 - (1 - *p) * (1 - c);
                }
        }
    Img *im = jb_calloc(sizeof(Img));
    im->loaded = 1;
    im->w = im->h = N;
    im->px = jb_alloc((size_t)N * N * 4);
    for (int i = 0; i < N * N; i++) {
        im->px[i * 4] = im->px[i * 4 + 1] = im->px[i * 4 + 2] = 255;
        im->px[i * 4 + 3] = (unsigned char)(A[i] * 255 + 0.5f);
    }
    free(A);
    free(col);
    UMASK = im;
    return im;
}

static void uStart(USlot *s, UVol *V, const double *e, double Wpx, const double *L, int day, double hk,
                   const double *hz, unsigned key) {
    UBake *B = &UBK;
    int N = Wpx > 420 ? 320 : Wpx > 230 ? 224 : Wpx > 110 ? 144 : 88;
    if (!B->px) B->px = jb_alloc(320 * 320 * 4);
    B->s = s;
    B->on = 1;
    B->N = N;
    B->row = 0;
    B->V = V;
    B->key = key;
    memcpy(B->e, e, sizeof B->e);
    memcpy(B->L, L, sizeof B->L);
    B->hk = hk;
    memcpy(B->hz, hz, sizeof B->hz);
    double up[3] = {0, 1, 0};
    if (fabs(e[1]) > 0.995) {
        up[1] = 0;
        up[2] = -1;
    }
    cross3(up, e, B->ux);
    norm3(B->ux);
    cross3(e, B->ux, B->uy);
    norm3(B->uy);
    /* 해 쪽을 보면 테두리가 빛남 */
    double c = -dot3(e, L), g = 0.72, hg = (1 - g * g) / pow(1 + g * g - 2 * g * c, 1.5);
    B->ph = 0.86 + fmin(1.1, 0.13 * hg);
    double dk = day ? SKY_DAY : 1, tw = 0;
    if (day && SKY_SUN.on) tw = skySm(-0.18, 0.0, SKY_S[1]) * (1 - skySm(0.06, 0.34, SKY_S[1]));
    static const double SD[3] = {0.80, 0.765, 0.70}, ST[3] = {1.05, 0.52, 0.26}, AT[3] = {0.50, 0.545, 0.61},
                        AB[3] = {0.37, 0.405, 0.46}, AN[3] = {0.030, 0.038, 0.062}, TT[3] = {0.34, 0.27, 0.34};
    int moon = day && !(SKY_SUN.on && SKY_S[1] > -0.1);
    for (int q = 0; q < 3; q++) {
        B->sun[q] = moon ? 0.10 + 0.02 * q : (SD[q] + (ST[q] - SD[q]) * tw) * fmax(dk, tw * 0.8);
        B->at[q] = AN[q] + (AT[q] + (TT[q] - AT[q]) * tw * 0.7) * fmax(dk, tw * 0.45);
        B->ab[q] = AN[q] + (AB[q] + (TT[q] * 0.8 - AB[q]) * tw * 0.7) * fmax(dk, tw * 0.45);
    }
}

static int uStep(double ms) { /* 굽기를 ms 만큼 · 끝나면 그림으로 올림 */
    UBake *B = &UBK;
    double t0 = perf_now();
    int ch = B->N >= 224 ? 16 : 32;
    while (B->row < B->N) {
        int n = B->N - B->row < ch ? B->N - B->row : ch;
        jb_pfor(n, uBakeRows, B, 8);
        B->row += n;
        if (perf_now() - t0 > ms) break;
    }
    if (B->row < B->N) return 0;
    USlot *s = B->s;
    B->on = 0;
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, B->N, B->N);
    if (!t) return 1;
    unsigned char *bl = rgbBleed(B->px, B->N, B->N);
    SDL_UpdateTexture(t, NULL, bl ? bl : B->px, B->N * 4);
    free(bl);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    if (s->ot) SDL_DestroyTexture(s->ot);
    s->ot = s->t;
    memcpy(s->oux, s->ux, sizeof s->ux);
    memcpy(s->ouy, s->uy, sizeof s->uy);
    s->t = t;
    memcpy(s->e, B->e, sizeof s->e);
    memcpy(s->ux, B->ux, sizeof s->ux);
    memcpy(s->uy, B->uy, sizeof s->uy);
    s->key = B->key;
    s->t0 = perf_now();
    return 1;
}

static void uQuad(SDL_Texture *t, const double *c, const double *ux, const double *uy, double r, double a) {
    if (!t || a <= 0.004) return;
    double P[4][3];
    static const double X[4] = {-1, -1, 1, 1}, Y[4] = {1, -1, -1, 1};
    for (int k = 0; k < 4; k++)
        for (int q = 0; q < 3; q++) P[k][q] = c[q] + (ux[q] * X[k] + uy[q] * Y[k]) * r;
    CV A = terCV(P[0], 0, 0), B = terCV(P[1], 0, 1), C = terCV(P[2], 1, 1), D = terCV(P[3], 1, 0);
    SDL_Color col = {255, 255, 255, (Uint8)(fmin(1, a) * 248)};
    triEmit(A, B, C, col, t, NULL);
    triEmit(A, C, D, col, t, NULL);
}

static void ultClear(void) {
    if (!nUSL) return;
    for (int i = 0; i < nUSL; i++) {
        if (USL[i].t) SDL_DestroyTexture(USL[i].t);
        if (USL[i].ot) SDL_DestroyTexture(USL[i].ot);
    }
    nUSL = 0;
    memset(USL, 0, sizeof USL);
    UBK.on = 0;
}

static void ultCloudEmit(void) {
    static int frame;
    if (!SKY_CLOUD.on || !SKY_CLOUD.ult || getenv("JDH_NOCLOUD")) {
        if (!MIRP) ultClear();
        return;
    }
    static double lastH;
    if (!MIRP) {
        frame++;
        if (lastH != SKY_CLOUD.h) {
            ultClear();
            lastH = SKY_CLOUD.h;
        }
        unsigned g = UVgen;
        uShapes();
        if (g != UVgen) ultClear();
    }
    if (!UVok) return;
    int day = skyOnNow();
    double L[3];
    if (day) memcpy(L, SKY_SUN.on && SKY_S[1] > -0.1 ? SKY_S : SKY_M, sizeof L);
    else
        for (int q = 0; q < 3; q++) L[q] = CAM3.light[q];
    if (dot3(L, L) < 1e-9) L[1] = 1;
    norm3(L);
    if (!MIRP && !UBK.on && dot3(L, UVlit) < 0.9985) {
        for (int v = 0; v < 4; v++) {
            ULitJ J = {&UVS[v], {L[0], L[1], L[2]}};
            jb_pfor(ULN, uLitRows, &J, 6);
        }
        memcpy(UVlit, L, sizeof L);
    }
    unsigned key = 1u +
                   (unsigned)(lrint(UVlit[0] * 20) * 73856093 ^ lrint(UVlit[1] * 20) * 19349663 ^
                              lrint(UVlit[2] * 20) * 83492791) +
                   (day ? (unsigned)lrint(SKY_DAY * 16) * 977u : 0);
    double W = uWide(), cell = UCELL, s = perf_now() / 1000.0, wx = SKY_CLOUD.dir[0] * SKY_CLOUD.rate * s,
           wz = SKY_CLOUD.dir[1] * SKY_CLOUD.rate * s, R = cell * 8.5;
    int ci = (int)floor((C3E[0] - wx) / cell), cj = (int)floor((C3E[2] - wz) / cell);
    /* 하늘 물체: 거리 안개 대신 굽을 때 지평선 색을 섞음 */
    int fr = T3_FR, sm = T3_SM;
    Img *im = T3_IMG;
    double exr = OJE_EXR;
    T3_FR = 0;
    T3_SM = 0;
    T3_IMG = NULL;
    T3_RTR = 0;
    T3_DF = 0;
    T3_BL = 0;
    OJE_EXR = 0;
    /* fill = 그리기 전에 훑기만: 빈 구름이 많으면 (처음 · 시점이 확 바뀜) 한 번에 채움 */
    double best = 1;
    USlot *bs = NULL;
    double be[3], bpx = 0, bhk = 0, bhz[3];
    int bv = 0, wait = 0, fill = !MIRP;
    double tIn = perf_now();
    static double tFill = -1e9;
again:
    best = 1;
    bs = NULL;
    wait = 0;
    for (int dj = -9; dj <= 9; dj++)
        for (int di = -9; di <= 9; di++) {
            double sz, ox, oz, oy;
            int v = uCell(ci + di, cj + dj, &sz, &ox, &oz, &oy);
            if (!v) continue;
            double w = W * sz,
                   c[3] = {(ci + di + ox) * cell + wx, SKY_CLOUD.h + w * 0.17 + oy * W * 0.22,
                           (cj + dj + oz) * cell + wz},
                   e[3] = {C3E[0] - c[0], C3E[1] - c[1], C3E[2] - c[2]}, dist = sqrt(dot3(e, e));
            if (dist > R || dist < 1e-3) continue;
            for (int q = 0; q < 3; q++) e[q] /= dist;
            double r = w * URAD, a = (1 - skySm(R * 0.72, R, dist)) * skySm(r * 0.55, r * 1.25, dist),
                   z = -dist * dot3(e, C3F), xr = -dist * dot3(e, C3R), yr = -dist * dot3(e, C3U);
            if (z < -r || a <= 0.004) continue;
            double k = z * 0.5 / C3f, m = r * 1.45;
            if (fabs(xr) > fmax(0, k * C3W) + m || fabs(yr) > fmax(0, k * C3H) + m) continue;
            USlot *S = NULL, *old = NULL;
            for (int i = 0; i < nUSL; i++) {
                if (USL[i].i == ci + di && USL[i].j == cj + dj) {
                    S = &USL[i];
                    break;
                }
                if (!old || USL[i].seen < old->seen) old = &USL[i];
            }
            if (!S) {
                if (MIRP) continue;
                if (nUSL < 320) S = &USL[nUSL++];
                else {
                    S = old;
                    if (S->seen >= frame - 2 || UBK.s == S) continue;
                    if (S->t) SDL_DestroyTexture(S->t);
                    if (S->ot) SDL_DestroyTexture(S->ot);
                }
                memset(S, 0, sizeof *S);
                S->i = ci + di;
                S->j = cj + dj;
            }
            /* 0.0011 ≈ 2.7° */
            if (!MIRP) {
                S->seen = frame;
                double px = 2 * r * C3f / fmax(dist, 1),
                       er = !S->t ? 60 : fmax(0, 1 - dot3(e, S->e)) / 0.0011 + (S->key != key ? 3 : 0);
                if (!S->t) wait++;
                double pr = er * fmin(1, 0.25 + px / 300);
                if (er > 1 && pr > best && !(UBK.on && UBK.s == S)) {
                    best = pr;
                    bs = S;
                    memcpy(be, e, sizeof be);
                    bpx = px;
                    bv = v - 1;
                    bhk = skySm(R * 0.12, R * 0.95, dist) * 0.8;
                    double d[3] = {-e[0], fmax(0.02, -e[1]), -e[2]};
                    norm3(d);
                    if (day) skyCol(d, bhz);
                    else
                        for (int q = 0; q < 3; q++) bhz[q] = EXF[q];
                }
            }
            if (fill) continue;
            double f = S->ot ? (perf_now() - S->t0) / 700 : fmin(1, (perf_now() - S->t0) / 700);
            if (f >= 1 || perf_now() - tFill < 60) f = 1;
            double g = 1 - f;
            if (S->t) uQuad(S->t, c, S->ux, S->uy, r, a * (1 - g * g));
            if (S->ot && f < 1) uQuad(S->ot, c, S->oux, S->ouy, r, a * (1 - f * f));
        }
    if (fill) {
        if (wait > 6 && perf_now() - tFill > 3000) fill = 2;
        if (fill == 2) {
            if (!UBK.on && bs) uStart(bs, &UVS[bv], be, bpx, UVlit, day, bhk, bhz, key);
            if (UBK.on) uStep(400);
            if (wait && perf_now() - tIn < 350) goto again;
            tFill = perf_now();
        }
        fill = 0;
        goto again;
    }
    if (!MIRP) {
        for (int i = 0; i < nUSL; i++)
            if (USL[i].ot && perf_now() - USL[i].t0 > 900) {
                SDL_DestroyTexture(USL[i].ot);
                USL[i].ot = NULL;
            }
        if (!UBK.on && bs) uStart(bs, &UVS[bv], be, bpx, UVlit, day, bhk, bhz, key);
        if (UBK.on) uStep(FR_PRESS ? 0.7 : 2.5);
        {
            static int st = -1;
            if (st < 0) st = getenv("JDH_CLOUDMS") != NULL;
            static double acc;
            static int nc;
            acc += perf_now() - tIn;
            if (st && ++nc == 60) {
                fprintf(stderr, "[ultcloud] %.2f ms · 구름 %d · 기다림 %d\n", acc / nc, nUSL, wait);
                nc = 0;
                acc = 0;
            }
        }
        jdh__redraw();
    }
    T3_FR = fr;
    T3_SM = sm;
    T3_IMG = im;
    OJE_EXR = exr;
}
