/* gfx/g11a_gas.c — SteamFunk 기체
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---------- SteamFunk (Use SteamFunk call sf; · 기체 · 연기 · 증기 · 불꽃) ----------
 *   격자 (Stam 의 stable fluids): 칸마다 밀도 d · 온도 T · 속도 u — 걸음마다 ① 내뿜기 ② 힘 (부력 · 바람 · 소용돌이
 *     살리기) ③ 속도 옮기기 (되짚어 보간)
 *   ④ 압력으로 발산 없앰 (가우스-자이델 · 물체 칸은 막힘 · 상자 가장자리는 열림 = 기체가 빠져나감) ⑤ 밀도 · 온도
 *     옮기기 ⑥ 사라짐 · 식음
 *   2D (DisPlayer · 화소 단위 · colliders 몸) · 3D (obJector · 세계 단위 · jook 몸) — 몸은 기체를 막고 밀며 (몸 속도)
 *     · 기체 (바람 · 폭발) 는 움직이는 몸을 밂 (sf.setPush)
 *   그림: 2D = 칸 하나가 화소 하나인 텍스쳐를 늘려 (선형) · 3D = 보는 방향에 가장 가까운 축으로 자른 반투명 층
 *     (꼭짓점마다 투명도 · 깊이 정렬은 3D 삼각형과 함께) */
typedef struct GasX {
    Gas g;
    int n, nx, ny, nz, sxy;
    double ext[3], buoy, fade, swirl, push, wind[3], acc;
    float *u[3], *u0[3], *d0, *T0, *p, *dv, *cv[3], *cm, *ex, *J, *J0;
    int exOn;
    unsigned char *sol, *out, *nb, *nc;
    float *sv[3];
    int emit;
    double ep[3], ev[3], eamt, eheat;
} GasX;

static GasX **GSS;
static double SFK_CS2 = 8, SFK_CS3 = 0.25;
#define SFK_MAX2 (256 * 256) /* 2D 칸 수 한도 */
#define SFK_MAX3 (48 * 48 * 48) /* 3D 칸 수 한도 */

static GasX *gasOf(const char *id) {
    for (int q = 0; q < nGSS; q++)
        if (GSS[q]->g.id == id) return GSS[q];
    return NULL;
}

static void gasFree(GasX *G) {
    free(G->g.d);
    free(G->g.T);
    free(G->d0);
    free(G->T0);
    free(G->p);
    free(G->dv);
    free(G->cm);
    free(G->ex);
    free(G->J);
    free(G->J0);
    free(G->sol);
    free(G->out);
    free(G->nb);
    free(G->nc);
    free(G->g.px);
    for (int a = 0; a < 3; a++) {
        free(G->u[a]);
        free(G->u0[a]);
        free(G->cv[a]);
        free(G->sv[a]);
    }
    if (G->g.tex) rd_gas_gone(&G->g);
    free(G);
}

static inline int gI(const GasX *G, int i, int j, int k) { return i + G->nx * j + G->sxy * k; }

/* 되짚은 자리 (칸 단위): 칸 가운데에서 속도 u0 를 따라 dt 만큼 거슬러 간 곳 — 한 걸음에 한 번 재서 속도 · 밀도 ·
 * 온도가 함께 씀 · out = 상자 밖 */
static void gTrace(GasX *G, double dt) {
    float k = (float)(dt / G->g.cs), X = G->nx - 0.5f, Y = G->ny - 0.5f, Z = G->nz - 0.5f;
    int D = G->g.dim;
    float *bx = G->cv[0], *by = G->cv[1], *bz = G->cv[2];
    unsigned char *out = G->out;
    for (int c = 0, kz = 0; kz < G->nz; kz++)
        for (int j = 0; j < G->ny; j++)
            for (int i = 0; i < G->nx; i++, c++) {
                float x = i - k * G->u0[0][c], y = j - k * G->u0[1][c], z = D == 3 ? kz - k * G->u0[2][c] : 0;
                bx[c] = x;
                by[c] = y;
                bz[c] = z;
                out[c] = x < -0.5f || y < -0.5f || x > X || y > Y || (D == 3 && (z < -0.5f || z > Z));
            }
}

static inline float gS2(const GasX *G, const float *f, float x, float y) { /* 2D 쌍선형 (상자 안으로 자름) */
    int nx = G->nx, ny = G->ny;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > nx - 1.001f) x = nx - 1.001f;
    if (y > ny - 1.001f) y = ny - 1.001f;
    int i = (int)x, j = (int)y;
    float fx = x - i, fy = y - j;
    const float *r = f + nx * j;
    return (r[i] * (1 - fx) + r[i + 1] * fx) * (1 - fy) + (r[i + nx] * (1 - fx) + r[i + nx + 1] * fx) * fy;
}

static inline float gS3(const GasX *G, const float *f, float x, float y, float z) { /* 3D 삼선형 */
    int nx = G->nx, ny = G->ny, nz = G->nz, sxy = G->sxy;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (z < 0) z = 0;
    if (x > nx - 1.001f) x = nx - 1.001f;
    if (y > ny - 1.001f) y = ny - 1.001f;
    if (z > nz - 1.001f) z = nz - 1.001f;
    int i = (int)x, j = (int)y, k = (int)z;
    float fx = x - i, fy = y - j, fz = z - k;
    const float *a = f + i + nx * j + sxy * k, *b = a + sxy;
    float c0 = (a[0] * (1 - fx) + a[1] * fx) * (1 - fy) + (a[nx] * (1 - fx) + a[nx + 1] * fx) * fy;
    float c1 = (b[0] * (1 - fx) + b[1] * fx) * (1 - fy) + (b[nx] * (1 - fx) + b[nx + 1] * fx) * fy;
    return c0 * (1 - fz) + c1 * fz;
}

/* 한 점 (값 읽기 · MacCormack) — 밖이면 0 (clampOut = 가장자리 값) */
static float gSample(const GasX *G, const float *f, double x, double y, double z, int clampOut) {
    if (!clampOut && (x < -0.5 || y < -0.5 || x > G->nx - 0.5 || y > G->ny - 0.5 ||
                      (G->g.dim == 3 && (z < -0.5 || z > G->nz - 0.5))))
        return 0;
    return G->g.dim == 2 ? gS2(G, f, (float)x, (float)y) : gS3(G, f, (float)x, (float)y, (float)z);
}

/* 되짚은 자리의 값으로 옮김 — 상자 밖: 속도는 바람 (outV) · 밀도 · 온도는 0 · 물체 칸: 속도는 그대로 · 나머지 0 */
/* 칸마다 따로라 여러 코어로 나눔 (결과는 한 코어와 같음) */
typedef struct {
    GasX *G;
    float *dst;
    const float *src, *hat;
    float *back;
    int isVel;
    float outV, k;
} GAdv;

#define GPAR 12000 /* 이보다 작은 격자는 한 코어 */

static void gAdvRun(void *cx, int c0, int c1) {
    const GAdv *Q = cx;
    const GasX *G = Q->G;
    float *dst = Q->dst;
    const float *src = Q->src;
    int isVel = Q->isVel;
    float outV = Q->outV;
    const float *bx = G->cv[0], *by = G->cv[1], *bz = G->cv[2];
    const unsigned char *out = G->out, *sol = G->sol;
    if (G->g.dim == 2) {
        for (int c = c0; c < c1; c++)
            dst[c] = sol[c] ? (isVel ? src[c] : 0) : out[c] ? (isVel ? outV : 0) : gS2(G, src, bx[c], by[c]);
    } else {
        for (int c = c0; c < c1; c++)
            dst[c] = sol[c] ? (isVel ? src[c] : 0) : out[c] ? (isVel ? outV : 0) : gS3(G, src, bx[c], by[c], bz[c]);
    }
}

static void gAdvect(GasX *G, float *dst, const float *src, int isVel, float outV) {
    GAdv Q = {G, dst, src, NULL, NULL, isVel, outV, 0};
    pforT(G->n, gAdvRun, &Q, GPAR);
}

/* 밀도 옮기기 (MacCormack · Selle 2008): 되짚은 값 → 거꾸로 다시 옮겨 생긴 오차의 반을 고침 → 되짚은 자리 둘레 칸의
 *   최소 ~ 최대로 자름
 *   그냥 되짚기는 걸음마다 선형 보간이 뭉개 연기가 금방 퍼지고 옅어짐 (부력도 같이 사라져 안 올라감) · 이건 모양이
 *     오래 남음 */
static void gAdvBack(void *cx, int z0, int z1) { /* 거꾸로: 앞으로 따라간 자리의 hat */
    const GAdv *Q = cx;
    const GasX *G = Q->G;
    float k = Q->k;
    int D = G->g.dim;
    for (int kz = D == 3 ? z0 : 0; kz < (D == 3 ? z1 : 1); kz++)
        for (int j = D == 3 ? 0 : z0; j < (D == 3 ? G->ny : z1); j++)
            for (int i = 0, c = G->nx * j + G->sxy * kz; i < G->nx; i++, c++) {
                if (G->sol[c]) {
                    Q->back[c] = 0;
                    continue;
                }
                Q->back[c] =
                    gSample(G, Q->hat, i + k * G->u0[0][c], j + k * G->u0[1][c], D == 3 ? kz + k * G->u0[2][c] : 0, 0);
            }
}

static void gAdvFix(void *cx, int c0, int c1);

static void gAdvectMC(GasX *G, float *dst, const float *src, double dt, float *hat, float *back) {
    GAdv Q = {G, dst, src, hat, back, 0, 0, (float)(dt / G->g.cs)};
    int D = G->g.dim;
    gAdvect(G, hat, src, 0, 0);
    pforT(D == 3 ? G->nz : G->ny, gAdvBack, &Q, G->n > GPAR ? 1 : 1 << 30);
    pforT(G->n, gAdvFix, &Q, GPAR);
}

static void gAdvFix(void *cx, int c0, int c1) {
    const GAdv *Q = cx;
    const GasX *G = Q->G;
    float *dst = Q->dst;
    const float *src = Q->src, *hat = Q->hat, *back = Q->back;
    int D = G->g.dim, nx = G->nx, sxy = G->sxy;
    const float *bx = G->cv[0], *by = G->cv[1], *bz = G->cv[2];
    for (int c = c0; c < c1; c++) {
        if (G->sol[c] || G->out[c]) {
            dst[c] = hat[c];
            continue;
        }
        float v = hat[c] + 0.5f * (src[c] - back[c]);
        float x = bx[c], y = by[c], z = bz[c];
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (x > G->nx - 1.001f) x = G->nx - 1.001f;
        if (y > G->ny - 1.001f) y = G->ny - 1.001f;
        int i0 = (int)x, j0 = (int)y;
        const float *a = src + i0 + nx * j0;
        float lo = fminf(fminf(a[0], a[1]), fminf(a[nx], a[nx + 1])),
              hi = fmaxf(fmaxf(a[0], a[1]), fmaxf(a[nx], a[nx + 1]));
        if (D == 3) {
            if (z < 0) z = 0;
            if (z > G->nz - 1.001f) z = G->nz - 1.001f;
            int k0 = (int)z;
            a = src + i0 + nx * j0 + sxy * k0;
            const float *b = a + sxy;
            lo = fminf(fminf(fminf(a[0], a[1]), fminf(a[nx], a[nx + 1])),
                       fminf(fminf(b[0], b[1]), fminf(b[nx], b[nx + 1])));
            hi = fmaxf(fmaxf(fmaxf(a[0], a[1]), fmaxf(a[nx], a[nx + 1])),
                       fmaxf(fmaxf(b[0], b[1]), fmaxf(b[nx], b[nx + 1])));
        }
        dst[c] = v < lo || v > hi ? hat[c] : v; /* 범위를 넘으면 그냥 되짚은 값 (흔들림 · 음수 없음) */
    }
}

/* 이웃 표: 칸마다 상자 안 · 막히지 않은 이웃 비트 (−x +x −y +y −z +z) · 압력에서 세는 이웃 수 (상자 밖 = 압력 0 도 셈
 * · 물체는 안 셈) */
/* 3D = 층 (z) · 2D = 줄 (y) 단위로 여러 코어에 나눔 (작은 격자는 한 코어) */
static void gPlanes(GasX *G, PForFn fn, void *cx) {
    pforT(G->g.dim == 3 ? G->nz : G->ny, fn, cx, G->n >= GPAR ? 1 : 1 << 30);
}

/* 나눔 [p0, p1) 의 층 · 줄 범위 */
#define GSPAN                                                                                                          \
    int z0 = D == 3 ? p0 : 0, z1 = D == 3 ? p1 : 1, y0 = D == 3 ? 0 : p0, y1 = D == 3 ? ny : p1;

static void gNbrRun(void *cx, int p0, int p1) {
    GasX *G = cx;
    int D = G->g.dim, nx = G->nx, ny = G->ny, nz = G->nz, sxy = G->sxy;
    GSPAN
    for (int kz = z0; kz < z1; kz++)
        for (int j = y0; j < y1; j++)
            for (int i = 0, c = nx * j + sxy * kz; i < nx; i++, c++) {
                unsigned m = 0;
                int cnt = 0;
                int in[6] = {i > 0, i + 1 < nx, j > 0, j + 1 < ny, D == 3 && kz > 0, D == 3 && kz + 1 < nz},
                    off[6] = {-1, 1, -nx, nx, -sxy, sxy};
                for (int e = 0; e < 2 * D; e++) {
                    if (!in[e]) {
                        cnt++;
                        continue;
                    }
                    if (!G->sol[c + off[e]]) {
                        m |= 1u << e;
                        cnt++;
                    }
                }
                G->nb[c] = (unsigned char)m;
                G->nc[c] = (unsigned char)cnt;
            }
}

static void gNbr(GasX *G) { gPlanes(G, gNbrRun, G); }

/* 압력: 발산을 없애는 p (SOR 가우스-자이델 · 지난 걸음의 p 에서 시작) — 물체 칸 이웃은 막힘 · 상자 밖은 0 (열림) */
static void gDivRun(void *cx, int p0, int p1) { /* 발산 */
    GasX *G = cx;
    int D = G->g.dim, nx = G->nx, ny = G->ny, nz = G->nz, sxy = G->sxy;
    float h = (float)G->g.cs, h2 = h * h;
    GSPAN
    for (int kz = z0; kz < z1; kz++)
        for (int j = y0; j < y1; j++)
            for (int i = 0, c = nx * j + sxy * kz; i < nx; i++, c++) {
                if (G->sol[c]) {
                    G->dv[c] = 0;
                    G->p[c] = 0;
                    continue;
                }
                float s = 0;
                int cc[3] = {i, j, kz}, nn[3] = {nx, ny, nz}, off[3] = {1, nx, sxy};
                for (int a = 0; a < D; a++) {
                    float up, dn;
                    if (cc[a] + 1 < nn[a]) {
                        int q = c + off[a];
                        up = G->sol[q] ? G->sv[a][q] : G->u[a][q];
                    } else up = G->u[a][c];
                    if (cc[a] > 0) {
                        int q = c - off[a];
                        dn = G->sol[q] ? G->sv[a][q] : G->u[a][q];
                    } else dn = G->u[a][c];
                    s += (up - dn) * 0.5f;
                }
                /* 오른쪽 = 발산 × h² · ex = 터뜨림의 팽창 (그만큼 밖으로 흐름) */
                G->dv[c] = (s / h - (G->exOn ? G->ex[c] : 0)) * h2;
            }
}

/* 가우스-자이델은 앞 칸의 새 값을 바로 쓰므로 한 번 안에서는 나눌 수 없음 → 반복 it 를 반복 it − 1 의 두 덩어리 뒤에서
 *   따라가게 겹쳐 돌림 (한 코어로 차례대로 돈 것과 비트까지 같음)
 *   반복은 앞 번호부터 나눠 받으므로 기다리는 상대는 늘 이미 도는 중 (서로 기다리다 멈추지 않음) */
enum { GSOR = 16 };

typedef struct {
    GasX *G;
    int U, nU; /* 덩어리 = U 칸 · 수 */
    int done[GSOR][16];
} GSor;

static void gSorCells(const GasX *G, int c0, int c1) {
    int D = G->g.dim, nx = G->nx, sxy = G->sxy;
    unsigned full = D == 2 ? 0x0F : 0x3F;
    const float om = 1.6f;
    float *P = G->p;
    const unsigned char *nb = G->nb, *nc = G->nc, *sol = G->sol;
    const float *R = G->dv;
    for (int c = c0; c < c1; c++) {
        if (sol[c]) continue;
        unsigned m = nb[c];
        float sm;
        if (m == full) sm = P[c - 1] + P[c + 1] + P[c - nx] + P[c + nx] + (D == 3 ? P[c - sxy] + P[c + sxy] : 0);
        else {
            sm = 0;
            if (m & 1) sm += P[c - 1];
            if (m & 2) sm += P[c + 1];
            if (m & 4) sm += P[c - nx];
            if (m & 8) sm += P[c + nx];
            if (m & 16) sm += P[c - sxy];
            if (m & 32) sm += P[c + sxy];
        }
        int cnt = nc[c];
        if (!cnt) continue;
        P[c] += om * ((sm - R[c]) / cnt - P[c]);
    }
}

static void gSorRun(void *cx, int i0, int i1) {
    GSor *Q = cx;
    for (int it = i0; it < i1; it++)
        for (int u = 0; u < Q->nU; u++) {
            if (it > 0) {
                int need = u + 2 < Q->nU ? u + 2 : Q->nU;
                for (int w = 0; __atomic_load_n(&Q->done[it - 1][0], __ATOMIC_ACQUIRE) < need; w++) {
#ifndef JB_WASM
                    PF_RELAX();
                    if (w > 2000) sched_yield(); /* 상대가 코어를 뺏겼을 때 */
#endif
                }
            }
            int c1 = (u + 1) * Q->U;
            gSorCells(Q->G, u * Q->U, c1 < Q->G->n ? c1 : Q->G->n);
            __atomic_store_n(&Q->done[it][0], u + 1, __ATOMIC_RELEASE);
        }
}

static void gGradRun(void *cx, int p0, int p1) { /* 속도에서 압력의 기울기를 뺌 */
    GasX *G = cx;
    int D = G->g.dim, nx = G->nx, ny = G->ny, nz = G->nz, sxy = G->sxy;
    float h = (float)G->g.cs;
    const float *P = G->p;
    const unsigned char *sol = G->sol;
    GSPAN
    for (int kz = z0; kz < z1; kz++)
        for (int j = y0; j < y1; j++)
            for (int i = 0, c = nx * j + sxy * kz; i < nx; i++, c++) {
                if (sol[c]) continue;
                int cc[3] = {i, j, kz}, nn[3] = {nx, ny, nz}, off[3] = {1, nx, sxy};
                float pc = P[c];
                for (int a = 0; a < D; a++) {
                    float pu = cc[a] + 1 < nn[a] ? (sol[c + off[a]] ? pc : P[c + off[a]]) : 0,
                          pd = cc[a] > 0 ? (sol[c - off[a]] ? pc : P[c - off[a]]) : 0;
                    G->u[a][c] -= (pu - pd) / (2 * h);
                }
            }
}

static void gProject(GasX *G) {
    gPlanes(G, gDivRun, G);
    GSor Q;
    memset(&Q, 0, sizeof Q);
    Q.G = G;
    if (G->g.dim == 3) Q.U = G->sxy;
    else Q.U = G->nx * (1 + 400 / G->nx);
    Q.nU = (G->n + Q.U - 1) / Q.U;
    pforT(GSOR, gSorRun, &Q, G->n >= GPAR && Q.nU >= 8 ? 1 : GSOR);
    gPlanes(G, gGradRun, G);
}

/* 소용돌이 살리기 (vorticity confinement · Fedkiw 2001): 되짚기로 뭉개진 작은 소용돌이를 되살림 — 연기가 말려
 * 올라가는 모양 */
typedef struct {
    GasX *G;
    double dt;
} GSwl;

static void gCurlRun(void *cx, int p0, int p1) { /* 도는 세기 */
    GasX *G = ((GSwl *)cx)->G;
    int D = G->g.dim, nx = G->nx, ny = G->ny, nz = G->nz;
    double h = G->g.cs;
    GSPAN
#define GU(a, c) G->u[a][c]
    for (int kz = z0; kz < z1; kz++)
        for (int j = y0; j < y1; j++)
            for (int i = 0; i < nx; i++) {
                int c = gI(G, i, j, kz);
                int xp = i + 1 < nx ? c + 1 : c, xm = i > 0 ? c - 1 : c, yp = j + 1 < ny ? c + nx : c,
                    ym = j > 0 ? c - nx : c;
                if (D == 2) {
                    G->cv[2][c] = (float)(((GU(1, xp) - GU(1, xm)) - (GU(0, yp) - GU(0, ym))) / (2 * h));
                    G->cm[c] = fabsf(G->cv[2][c]);
                    continue;
                }
                int zp = kz + 1 < nz ? c + G->sxy : c, zm = kz > 0 ? c - G->sxy : c;
                double wx = ((GU(2, yp) - GU(2, ym)) - (GU(1, zp) - GU(1, zm))) / (2 * h),
                       wy = ((GU(0, zp) - GU(0, zm)) - (GU(2, xp) - GU(2, xm))) / (2 * h),
                       wz = ((GU(1, xp) - GU(1, xm)) - (GU(0, yp) - GU(0, ym))) / (2 * h);
                G->cv[0][c] = (float)wx;
                G->cv[1][c] = (float)wy;
                G->cv[2][c] = (float)wz;
                G->cm[c] = (float)sqrt(wx * wx + wy * wy + wz * wz);
            }
#undef GU
}

static void gSwirlRun(void *cx, int p0, int p1) { /* 센 쪽으로 감아 줌 */
    GasX *G = ((GSwl *)cx)->G;
    double dt = ((GSwl *)cx)->dt;
    int D = G->g.dim, nx = G->nx, ny = G->ny, nz = G->nz;
    double h = G->g.cs, eps = G->swirl * 2.5 * h;
    GSPAN
    for (int kz = z0; kz < z1; kz++)
        for (int j = y0; j < y1; j++)
            for (int i = 0; i < nx; i++) {
                int c = gI(G, i, j, kz);
                if (G->sol[c]) continue;
                int xp = i + 1 < nx ? c + 1 : c, xm = i > 0 ? c - 1 : c, yp = j + 1 < ny ? c + nx : c,
                    ym = j > 0 ? c - nx : c;
                double gx = (G->cm[xp] - G->cm[xm]) / (2 * h), gy = (G->cm[yp] - G->cm[ym]) / (2 * h), gz = 0;
                if (D == 3) {
                    int zp = kz + 1 < nz ? c + G->sxy : c, zm = kz > 0 ? c - G->sxy : c;
                    gz = (G->cm[zp] - G->cm[zm]) / (2 * h);
                }
                double L = sqrt(gx * gx + gy * gy + gz * gz);
                if (L < 1e-9) continue;
                gx /= L;
                gy /= L;
                gz /= L;
                if (D == 2) {
                    double w = G->cv[2][c];
                    G->u[0][c] += (float)(eps * gy * w * dt);
                    G->u[1][c] -= (float)(eps * gx * w * dt);
                    continue;
                }
                double wx = G->cv[0][c], wy = G->cv[1][c], wz = G->cv[2][c];
                G->u[0][c] += (float)(eps * (gy * wz - gz * wy) * dt);
                G->u[1][c] += (float)(eps * (gz * wx - gx * wz) * dt);
                G->u[2][c] += (float)(eps * (gx * wy - gy * wx) * dt);
            }
}

static void gSwirl(GasX *G, double dt) {
    if (G->swirl <= 0) return;
    GSwl Q = {G, dt};
    gPlanes(G, gCurlRun, &Q);
    gPlanes(G, gSwirlRun, &Q);
}

/* 세계 자리 → 칸 단위 (칸 가운데 = 정수) */
static void gCell(const GasX *G, const double *p, double *q) {
    for (int a = 0; a < G->g.dim; a++) q[a] = (p[a] - G->g.lo[a]) / G->g.cs - 0.5;
    if (G->g.dim == 2) q[2] = 0;
}

/* 반지름 r (칸) 안의 칸에 밀도 · 온도 · 속도를 더함 (가운데가 가장 많이 · 부드럽게) — 내뿜기 · 터뜨리기 */
static void gSplat(GasX *G, const double *p, double r, double dd, double dT, const double *vel, double radial) {
    double q[3];
    gCell(G, p, q);
    int D = G->g.dim, lo[3], hi[3];
    for (int a = 0; a < 3; a++) {
        if (a >= D) {
            lo[a] = hi[a] = 0;
            continue;
        }
        lo[a] = (int)floor(q[a] - r);
        hi[a] = (int)ceil(q[a] + r);
        int nn = a == 0 ? G->nx : a == 1 ? G->ny : G->nz;
        if (lo[a] < 0) lo[a] = 0;
        if (hi[a] > nn - 1) hi[a] = nn - 1;
    }
    for (int kz = lo[2]; kz <= hi[2]; kz++)
        for (int j = lo[1]; j <= hi[1]; j++)
            for (int i = lo[0]; i <= hi[0]; i++) {
                double dx = i - q[0], dy = j - q[1], dz = D == 3 ? kz - q[2] : 0, r2 = dx * dx + dy * dy + dz * dz;
                if (r2 > r * r) continue;
                int c = gI(G, i, j, kz);
                if (G->sol[c]) continue;
                double w = 1 - r2 / (r * r);
                w *= w;
                G->g.d[c] += (float)(dd * w);
                G->g.T[c] += (float)(dT * w);
                if (G->g.T[c] > 4) G->g.T[c] = 4;
                if (vel)
                    for (int a = 0; a < D; a++) G->u[a][c] += (float)((vel[a] - G->u[a][c]) * w * 0.3);
                if (radial != 0) {
                    double L = sqrt(r2);
                    if (L > 1e-6) {
                        double dv[3] = {dx, dy, dz};
                        for (int a = 0; a < D; a++) G->u[a][c] += (float)(radial * w * dv[a] / L);
                    }
                }
            }
}

/* 몸 → 막힌 칸 (몸 속도) · 기체 → 몸 (끌림) */
static void gBodies2(GasX *G, double dt) {
    memset(G->sol, 0, G->n);
    FOR_OBJ(o) {
        if (!o->hasCol || !live(o) || o->ui) continue;
        double cx = o->pos[0] + o->colOff[0], cy = o->pos[1] + o->colOff[1], hx = fabs(o->colSize[0]) / 2,
               hy = fabs(o->colSize[1]) / 2, R = hypot(hx, hy);
        if (cx + R < G->g.lo[0] || cy + R < G->g.lo[1] || cx - R > G->g.lo[0] + G->ext[0] ||
            cy - R > G->g.lo[1] + G->ext[1])
            continue;
        double an = o->angle * D2R, ca = cos(an), sa = sin(an), h = G->g.cs;
        int i0 = (int)floor((cx - R - G->g.lo[0]) / h), i1 = (int)ceil((cx + R - G->g.lo[0]) / h),
            j0 = (int)floor((cy - R - G->g.lo[1]) / h), j1 = (int)ceil((cy + R - G->g.lo[1]) / h);
        if (i0 < 0) i0 = 0;
        if (j0 < 0) j0 = 0;
        if (i1 > G->nx - 1) i1 = G->nx - 1;
        if (j1 > G->ny - 1) j1 = G->ny - 1;
        double ug[2] = {0, 0};
        int nu = 0, dyn = !o->anchored && colInvM(o, 1) < 1e11;
        for (int j = j0 - 1; j <= j1 + 1; j++)
            for (int i = i0 - 1; i <= i1 + 1; i++) {
                if (i < 0 || j < 0 || i >= G->nx || j >= G->ny) continue;
                double wx = G->g.lo[0] + (i + 0.5) * h - cx, wy = G->g.lo[1] + (j + 0.5) * h - cy,
                       lx = wx * ca + wy * sa, ly = -wx * sa + wy * ca;
                int c = gI(G, i, j, 0);
                if (fabs(lx) <= hx && fabs(ly) <= hy) {
                    G->sol[c] = 1;
                    double w = o->cRot ? o->angVel : 0;
                    G->sv[0][c] = (float)(o->vel[0] - w * wy);
                    G->sv[1][c] = (float)(o->vel[1] + w * wx);
                    G->g.d[c] = 0;
                    G->g.T[c] = 0;
                    /* 둘레 한 칸 반의 기체 속도 */
                } else if (dyn && fabs(lx) <= hx + h * 1.5 && fabs(ly) <= hy + h * 1.5) {
                    ug[0] += G->u[0][c];
                    ug[1] += G->u[1][c];
                    nu++;
                }
            }
        if (dyn && nu && G->push > 0 && !ARCADE) {
            double m = 1 / colInvM(o, 1), S = sqrt(fabs(o->colSize[0] * o->colSize[1])) / 100,
                   rate = G->push * 0.15 * S / fmax(m, 1e-6), k = 1 - exp(-rate * dt);
            double dvx = (ug[0] / nu - o->vel[0]) * k, dvy = (ug[1] / nu - o->vel[1]) * k;
            if (fabs(dvx) + fabs(dvy) > 1e-3) {
                o->vel[0] += dvx;
                o->vel[1] += dvy;
                physKick(o);
            }
        }
    }
}

static void gBodies3(GasX *G, Obj **B, int nb, double dt) {
    memset(G->sol, 0, G->n);
    static int toff = -1;
    if (toff < 0) toff = getenv("JDH_NOTERSOFT") != NULL;
    if (nTERS && !toff) {
        double h = G->g.cs; /* Terra 땅 아래 칸 = 막힘 (멈춘 벽) */
        for (int kz = 0; kz < G->nz; kz++)
            for (int i = 0; i < G->nx; i++) {
                double x = G->g.lo[0] + (i + 0.5) * h, z = G->g.lo[2] + (kz + 0.5) * h, y;
                if (!terGround(x, z, &y, NULL, NULL)) continue;
                int jt = (int)floor((y - G->g.lo[1]) / h - 0.5);
                if (jt >= G->ny) jt = G->ny - 1;
                for (int j = 0; j <= jt; j++) {
                    int cc = gI(G, i, j, kz);
                    G->sol[cc] = 1;
                    for (int a = 0; a < 3; a++) G->sv[a][cc] = 0;
                    G->g.d[cc] = 0;
                    G->g.T[cc] = 0;
                }
            }
    }
    for (int b = 0; b < nb; b++) {
        Obj *o = B[b];
        M3 *m = o->m3;
        if (m->btrig || !live(o)) continue;
        double c[3];
        bodyC(o, c);
        double hs[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2};
        int ball = m->body == 2;
        if (ball) hs[0] = hs[1] = hs[2] = m->brad;
        double R = ball ? m->brad : sqrt(hs[0] * hs[0] + hs[1] * hs[1] + hs[2] * hs[2]), h = G->g.cs;
        int lo[3], hi[3], skip = 0;
        for (int a = 0; a < 3; a++) {
            if (c[a] + R < G->g.lo[a] || c[a] - R > G->g.lo[a] + G->ext[a]) skip = 1;
            int nn = a == 0 ? G->nx : a == 1 ? G->ny : G->nz;
            lo[a] = (int)floor((c[a] - R - G->g.lo[a]) / h) - 1;
            hi[a] = (int)ceil((c[a] + R - G->g.lo[a]) / h) + 1;
            if (lo[a] < 0) lo[a] = 0;
            if (hi[a] > nn - 1) hi[a] = nn - 1;
        }
        if (skip) continue;
        double Rm[9];
        int rot = m->brot && (m->rot[0] != 0 || m->rot[1] != 0 || m->rot[2] != 0);
        if (rot) rotMat(m->rot, Rm);
        double ug[3] = {0, 0, 0};
        int nu = 0, dyn = bodyInvM(o) > 0 && !sbOf(o);
        for (int kz = lo[2]; kz <= hi[2]; kz++)
            for (int j = lo[1]; j <= hi[1]; j++)
                for (int i = lo[0]; i <= hi[0]; i++) {
                    double w[3] = {G->g.lo[0] + (i + 0.5) * h - c[0], G->g.lo[1] + (j + 0.5) * h - c[1],
                                   G->g.lo[2] + (kz + 0.5) * h - c[2]},
                           l[3];
                    /* 몸 좌표 = Rᵀ w */
                    if (rot) {
                        l[0] = Rm[0] * w[0] + Rm[3] * w[1] + Rm[6] * w[2];
                        l[1] = Rm[1] * w[0] + Rm[4] * w[1] + Rm[7] * w[2];
                        l[2] = Rm[2] * w[0] + Rm[5] * w[1] + Rm[8] * w[2];
                    } else memcpy(l, w, sizeof l);
                    int in = ball ? l[0] * l[0] + l[1] * l[1] + l[2] * l[2] <= R * R
                                  : fabs(l[0]) <= hs[0] && fabs(l[1]) <= hs[1] && fabs(l[2]) <= hs[2];
                    int cc = gI(G, i, j, kz);
                    if (in) {
                        G->sol[cc] = 1;
                        const double *om = m->brot ? m->bw : NULL;
                        for (int a = 0; a < 3; a++) G->sv[a][cc] = (float)m->bvel[a];
                        if (om) {
                            G->sv[0][cc] += (float)(om[1] * w[2] - om[2] * w[1]);
                            G->sv[1][cc] += (float)(om[2] * w[0] - om[0] * w[2]);
                            G->sv[2][cc] += (float)(om[0] * w[1] - om[1] * w[0]);
                        }
                        G->g.d[cc] = 0;
                        G->g.T[cc] = 0;
                    } else if (dyn) {
                        int near = ball ? l[0] * l[0] + l[1] * l[1] + l[2] * l[2] <= (R + 1.5 * h) * (R + 1.5 * h)
                                        : fabs(l[0]) <= hs[0] + 1.5 * h && fabs(l[1]) <= hs[1] + 1.5 * h &&
                                              fabs(l[2]) <= hs[2] + 1.5 * h;
                        if (near) {
                            for (int a = 0; a < 3; a++) ug[a] += G->u[a][cc];
                            nu++;
                        }
                    }
                }
        if (dyn && nu && G->push > 0 && !ARCADE) {
            double ms = 1 / bodyInvM(o), vol = ball ? 4.18879 * R * R * R : m->bsize[0] * m->bsize[1] * m->bsize[2],
                   S = pow(fmax(vol, 1e-9), 2.0 / 3), rate = G->push * 0.15 * S / fmax(ms, 1e-6),
                   k = 1 - exp(-rate * dt);
            for (int a = 0; a < 3; a++) m->bvel[a] += (ug[a] / nu - m->bvel[a]) * k;
        }
    }
}

/* 터뜨림의 충격: 둘레 몸 (반지름 × 6 안) 에 밖으로 속도 — 가벼울수록 · 가까울수록 많이 (기체 흐름만으로는 순간이라
 * 몸이 거의 안 움직임) */
static void gBlast(GasX *G, const double *p, double R, double sp) {
    if (G->push <= 0 || ARCADE) return;
    int D = G->g.dim;
    if (D == 2) {
        FOR_OBJ(o) {
            if (!o->hasCol || !live(o) || o->ui || o->anchored || colInvM(o, 1) >= 1e11) continue;
            double dx = o->pos[0] + o->colOff[0] - p[0], dy = o->pos[1] + o->colOff[1] - p[1], L = hypot(dx, dy);
            if (L > 6 * R || L < 1e-6) continue;
            double m = 1 / colInvM(o, 1), S = sqrt(fabs(o->colSize[0] * o->colSize[1])) / 100,
                   f = fmin(1, R / L) * fmin(1, 0.5 * G->push * S / fmax(m, 1e-6));
            o->vel[0] += sp * f * dx / L;
            o->vel[1] += sp * f * dy / L;
            physKick(o);
        }
        return;
    }
    FOR_OBJ(o) {
        if (o->kind != OK_M3D || !o->m3 || !o->m3->body || o->m3->body == 3 || o->m3->btrig || !live(o) ||
            bodyInvM(o) <= 0 || sbOf(o))
            continue;
        double c[3];
        bodyC(o, c);
        double d[3] = {c[0] - p[0], c[1] - p[1], c[2] - p[2]}, L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (L > 6 * R || L < 1e-6) continue;
        M3 *m = o->m3;
        double ms = 1 / bodyInvM(o),
               vol = m->body == 2 ? 4.18879 * m->brad * m->brad * m->brad : m->bsize[0] * m->bsize[1] * m->bsize[2],
               S = pow(fmax(vol, 1e-9), 2.0 / 3);
        double f = fmin(1, (R / L) * (R / L)) * fmin(1, 0.5 * G->push * S / fmax(ms, 1e-6));
        /* 묶인 부분: 묶음을 (질량 몫만큼) */
        {
            M3 *t = dm(o);
            double k = m->gpar ? bodyMass0(m) * bodyInvM(o) : 1;
            for (int a = 0; a < 3; a++) t->bvel[a] += k * sp * f * d[a] / L;
        }
        if (!boxOn) {
            boxOn = 1;
            boxLast = perf_now();
        }
    }
}

/* 분출 줄기: 흐름이 한 방향으로 곧은 곳 (둘레 칸 속도의 평균 크기 / 크기의 평균 ≥ 약 0.85 · 빠르기 ≥ 칸 3 개/초) 은
   실제 분출처럼 옆으로 덜 섞임 — 격자 옮기기의 수치 확산을 되돌리듯 흐름에 수직인 축으로만 옅은 칸 → 진한 칸으로
     기체를 옮김 (총량 그대로 · 음수 없음)
   → 방출점과 그 경로는 진하고 가는 줄기로 남고, 느려지거나 흩어지면 (방향성이 낮으면) 예전처럼 퍼짐
   · 방출점에서 갓 나온 기체 (J: 나올 때 1 · 함께 옮겨지며 ≈ 0.7 초에 1/e) 에만 — 처마 · 벽에 부딪혀 옆으로 흐르는
     묵은 연기는 뭉치지 않고 퍼짐 (실제 분출도 멀어질수록 둘레 공기를 빨아들여 넓어짐) */
static void gJet(GasX *G, double dt) {
    int D = G->g.dim, n = G->n, nn[3] = {G->nx, G->ny, D == 3 ? G->nz : 1}, off[3] = {1, G->nx, G->sxy};
    float *K = G->cm, *dd = G->dv, *d = G->g.d;
    double h = G->g.cs, sth = 3 * h, beta = 1 - exp(-4.0 * dt);
    int any = 0;
    for (int c = 0; c < n; c++) {
        K[c] = 0;
        if (G->sol[c] || d[c] < 1e-4f || G->J[c] < 0.02f) continue;
        int cc[3] = {c % G->nx, (c / G->nx) % G->ny, D == 3 ? c / G->sxy : 0};
        double sv[3] = {0, 0, 0}, sm = 0;
        int m = 0;
        for (int e = -1; e < 2 * D; e++) { /* 자기 + 축마다 양옆 */
            int q = c;
            if (e >= 0) {
                int a = e >> 1, sg = (e & 1) ? 1 : -1;
                if (cc[a] + sg < 0 || cc[a] + sg >= nn[a]) continue;
                q = c + sg * off[a];
                if (G->sol[q]) continue;
            }
            double L = 0;
            for (int a = 0; a < D; a++) {
                sv[a] += G->u[a][q];
                L += (double)G->u[a][q] * G->u[a][q];
            }
            sm += sqrt(L);
            m++;
        }
        if (m < 3 || sm < 1e-9) continue;
        double mv = sqrt(sv[0] * sv[0] + sv[1] * sv[1] + sv[2] * sv[2]), coh = mv / sm, sp = mv / m;
        if (coh < 0.8 || sp < sth) continue;
        double x = fmin(1, (coh - 0.8) / 0.17), y = fmin(1, (sp - sth) / sth);
        K[c] = (float)(x * x * (3 - 2 * x) * y * y * (3 - 2 * y) * fminf(1, G->J[c]));
        any = 1;
    }
    if (!any) return;
    memset(dd, 0, sizeof(float) * n);
    for (int a = 0; a < D; a++)
        for (int c = 0; c < n; c++) { /* 면 (c, c + 축) 마다 한 번 */
            int ia = a == 0 ? c % G->nx : a == 1 ? (c / G->nx) % G->ny : c / G->sxy;
            if (ia + 1 >= nn[a]) continue;
            int q = c + off[a];
            if (G->sol[c] || G->sol[q]) continue;
            float k = fmaxf(K[c], K[q]);
            if (k <= 0) continue;
            /* 흐름에 수직일수록 (흐름 방향 축이면 0) */
            double u2 = 0, ua = 0.5 * (G->u[a][c] + G->u[a][q]);
            for (int b = 0; b < D; b++) {
                double v = 0.5 * (G->u[b][c] + G->u[b][q]);
                u2 += v * v;
            }
            double w = u2 > 1e-12 ? 1 - ua * ua / u2 : 0;
            if (w <= 0) continue;
            int hi = d[c] >= d[q] ? c : q, lo = hi == c ? q : c;
            float diff = d[hi] - d[lo];
            if (diff <= 0) continue;
            /* 옅은 칸을 한 번에 너무 비우지 않게 */
            float f = (float)(beta * k * w * 0.25) * diff;
            if (f > 0.15f * d[lo]) f = 0.15f * d[lo];
            dd[hi] += f;
            dd[lo] -= f;
        }
    for (int c = 0; c < n; c++) {
        d[c] += dd[c];
        if (d[c] < 0) d[c] = 0;
    }
}

/* 구역 바람 → 기체: 구역 안 칸의 흐름을 바람 빠르기 쪽으로 (바람 방향 성분만 · 더 빠르면 그대로) · 통과 false = 몸
 *   (막힌 칸) 뒤는 바람 그늘
 *   그늘은 바람이 들어오는 쪽 판부터 한 판씩 (가장 큰 방향 축) 앞 판의 그늘을 옮겨 받음 (선형 보간 · 한 칸마다 2 % 씩
 *     풀림) */
static float *rwSh;
static int rwShN;

static void gWind(GasX *G, double dt) {
    int D = G->g.dim;
    double h = G->g.cs;
    int N[3] = {G->nx, G->ny, D == 3 ? G->nz : 1};
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k];
        if (r->dim != D) continue;
        int lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0}, empty = 0;
        for (int a = 0; a < D; a++) {
            lo[a] = (int)ceil((r->lo[a] - G->g.lo[a]) / h - 0.5);
            hi[a] = (int)floor((r->hi[a] - G->g.lo[a]) / h - 0.5);
            if (lo[a] < 0) lo[a] = 0;
            if (hi[a] > N[a] - 1) hi[a] = N[a] - 1;
            if (lo[a] > hi[a]) empty = 1;
        }
        if (empty) continue;
        double W = r->w * (D == 2 ? 100 : 1), kk = 1 - exp(-4 * dt);
        int m = 0;
        for (int a = 1; a < D; a++)
            if (fabs(r->d[a]) > fabs(r->d[m])) m = a;
        int a1 = m == 0 ? 1 : 0, a2 = m == 2 ? 1 : 2, s = r->d[m] >= 0 ? 1 : -1;
        double dm = fabs(r->d[m]), o1 = -r->d[a1] / dm, o2 = a2 < D ? -r->d[a2] / dm : 0;
        if (!r->pass && rwShN < G->n) {
            free(rwSh);
            rwSh = jb_alloc(sizeof(float) * G->n);
            rwShN = G->n;
        }
        for (int t = 0; t <= hi[m] - lo[m]; t++) {
            int im = s > 0 ? lo[m] + t : hi[m] - t;
            for (int ia = lo[a1]; ia <= hi[a1]; ia++)
                for (int ib = lo[a2]; ib <= hi[a2]; ib++) {
                    int id[3];
                    id[m] = im;
                    id[a1] = ia;
                    id[a2] = ib;
                    int c = gI(G, id[0], id[1], id[2]);
                    if (G->sol[c]) {
                        if (!r->pass) rwSh[c] = 1;
                        continue;
                    }
                    float sv = 0;
                    if (!r->pass && t > 0) { /* 앞 판 (바람이 오는 쪽) 의 그늘 */
                        double x = ia + o1, y = ib + o2;
                        int x0 = (int)floor(x), y0 = (int)floor(y);
                        double fx = x - x0, fy = y - y0;
                        float acc = 0;
                        for (int q = 0; q < 4; q++) {
                            int xi = x0 + (q & 1), yi = y0 + (q >> 1);
                            double w = ((q & 1) ? fx : 1 - fx) * ((q >> 1) ? fy : 1 - fy);
                            if (w <= 0) continue;
                            if (xi < lo[a1] || xi > hi[a1] || yi < lo[a2] || yi > hi[a2]) continue;
                            int jd[3];
                            jd[m] = im - s;
                            jd[a1] = xi;
                            jd[a2] = yi;
                            acc += (float)w * rwSh[gI(G, jd[0], jd[1], jd[2])];
                        }
                        sv = acc * 0.98f;
                    }
                    if (!r->pass) rwSh[c] = sv;
                    double vr = W - (G->u[0][c] * r->d[0] + G->u[1][c] * r->d[1] + (D == 3 ? G->u[2][c] * r->d[2] : 0));
                    if (vr <= 0) continue;
                    double e = vr * kk * (1 - sv);
                    for (int a = 0; a < D; a++) G->u[a][c] += (float)(r->d[a] * e);
                }
        }
    }
}

static void gasSub(GasX *G, double dt, Obj **B, int nb) {
    int D = G->g.dim, n = G->n;
    double h = G->g.cs;
    if (D == 2) gBodies2(G, dt);
    else gBodies3(G, B, nb, dt);
    gNbr(G);
    if (G->exOn) {
        float k = (float)exp(-dt / 0.12);
        int on = 0;
        for (int c = 0; c < n; c++) {
            G->ex[c] *= k;
            if (G->ex[c] < 1e-3f) G->ex[c] = 0;
            else on = 1;
        }
        G->exOn = on;
    }
    if (G->emit) {
        double r = 2.0;
        gSplat(G, G->ep, r, G->eamt * dt, G->eheat * dt * 4, G->ev, 0);
        /* 갓 나온 기체 표시 (분출 줄기 · gJet) — 방출점 둘레 = 1 */
        double q[3];
        gCell(G, G->ep, q);
        int D = G->g.dim, lo[3], hi[3];
        for (int a = 0; a < 3; a++) {
            if (a >= D) {
                lo[a] = hi[a] = 0;
                continue;
            }
            int nn = a == 0 ? G->nx : a == 1 ? G->ny : G->nz;
            lo[a] = (int)floor(q[a] - r);
            hi[a] = (int)ceil(q[a] + r);
            if (lo[a] < 0) lo[a] = 0;
            if (hi[a] > nn - 1) hi[a] = nn - 1;
        }
        for (int kz = lo[2]; kz <= hi[2]; kz++)
            for (int j = lo[1]; j <= hi[1]; j++)
                for (int i = lo[0]; i <= hi[0]; i++) {
                    double dx = i - q[0], dy = j - q[1], dz = D == 3 ? kz - q[2] : 0;
                    if (dx * dx + dy * dy + dz * dz > r * r) continue;
                    G->J[gI(G, i, j, kz)] = 1;
                }
    }
    /* 힘: 부력 (밀도 · 열) · 바람 쪽으로 천천히 */
    /* 부력 가속 (밀도 · 열 1 당 · 2D 화소/s² · 3D 세계 단위/s² — 칸 크기와 상관없음) */
    double gk = D == 2 ? 1500 : 15, wk = 1 - exp(-0.6 * dt);
    for (int c = 0; c < n; c++) {
        if (G->sol[c]) continue;
        G->u[1][c] += (float)(gk * (G->buoy * fminf(G->g.d[c], 2) + 3.0 * G->g.T[c]) * dt);
        for (int a = 0; a < D; a++)
            G->u[a][c] += (float)((G->wind[a] - G->u[a][c]) * wk * (G->g.d[c] < 0.02 ? 1 : 0.4));
    }
    if (nRW) {
        rwPrune();
        gWind(G, dt);
    } /* 구역 바람 */
    gSwirl(G, dt);
    double vmax = 4 * h / dt;
    for (int a = 0; a < D; a++)
        for (int c = 0; c < n; c++) {
            float v = G->u[a][c];
            if (v > vmax) G->u[a][c] = (float)vmax;
            else if (v < -vmax) G->u[a][c] = (float)-vmax;
        }
    gProject(G); /* 압력은 한 번 (힘 뒤) — 옮기기는 발산 없는 속도로 */
    for (int a = 0; a < D; a++) memcpy(G->u0[a], G->u[a], sizeof(float) * n);
    gTrace(G, dt);
    for (int a = 0; a < D; a++) gAdvect(G, G->u[a], G->u0[a], 1, (float)G->wind[a]);
    memcpy(G->d0, G->g.d, sizeof(float) * n);
    memcpy(G->T0, G->g.T, sizeof(float) * n);
    gAdvectMC(G, G->g.d, G->d0, dt, G->cm, G->dv);
    gAdvect(G, G->g.T, G->T0, 0, 0);
    memcpy(G->J0, G->J, sizeof(float) * n);
    gAdvect(G, G->J, G->J0, 0, 0);
    /* 나온 지 오래될수록 (≈ 0.7 초) 둘레 공기와 섞여 보통 기체 */
    {
        float fj = (float)exp(-dt / 0.7);
        for (int c = 0; c < n; c++) {
            G->J[c] *= fj;
            if (G->J[c] < 1e-3f) G->J[c] = 0;
        }
    }
    gJet(G, dt); /* 방출점에서 갓 나온 곧은 분출 줄기는 옆으로 덜 섞임 */
    float fd = (float)exp(-G->fade * 2 * dt), fT = (float)exp(-1.2 * dt);
    for (int c = 0; c < n; c++) {
        G->g.d[c] *= fd;
        G->g.T[c] *= fT;
        if (G->g.d[c] < 1e-5f) G->g.d[c] = 0;
        if (G->g.T[c] < 1e-5f) G->g.T[c] = 0;
    }
    G->g.dirty = 1;
}

static GasX *gasValid(int k) { /* 기체 오브젝트가 지워졌거나 같은 id 로 바뀌면 기체도 없앰 */
    GasX *G = GSS[k];
    Obj *o = obj_get(G->g.id);
    if (o && o == G->g.o && !o->dead && o->gas == &G->g) return G;
    gasFree(G);
    GSS[k] = GSS[--nGSS];
    return NULL;
}

static double gasAcc2, gasAcc3;

static void gasStep(int dim, Obj **B, int nb, double dt) { /* 1/60 초씩 · 한 프레임 ≤ 3 (느리면 기체만 느려짐) */
    for (int k = nGSS - 1; k >= 0; k--) gasValid(k);
    int any = 0;
    for (int k = 0; k < nGSS; k++)
        if (GSS[k]->g.dim == dim) any = 1;
    if (!any) return;
    double *acc = dim == 2 ? &gasAcc2 : &gasAcc3, H = 1.0 / 60;
    *acc += dt;
    int sub = (int)floor(*acc / H + 1e-9);
    if (sub > 3) {
        sub = 3;
        *acc = 3 * H;
    }
    *acc -= sub * H;
    static int st = -1;
    static double tS, t0;
    static int nS;
    if (st < 0) st = getenv("JDH_SFK_STATS") != NULL;
    double a0 = st ? perf_now() : 0;
    for (int s = 0; s < sub; s++)
        for (int k = 0; k < nGSS; k++)
            if (GSS[k]->g.dim == dim) gasSub(GSS[k], H, B, nb);
    /* JDH_SFK_STATS=1 */
    if (st && sub) {
        tS += perf_now() - a0;
        nS += sub;
        if (!t0) t0 = a0;
        if (a0 - t0 > 2000) {
            fprintf(stderr, "[sfk] 칸 %d · 걸음 %.2f ms × %.0f/s\n", GSS[0]->n, tS / nS, nS * 1000 / (a0 - t0));
            tS = 0;
            nS = 0;
            t0 = a0;
        }
    }
    if (sub) redraw();
}

static double gasLast2;

static void gasStep2(void) { /* 2D: 그리기 틱마다 (gfx_tick_loop) */
    int any = 0;
    for (int k = 0; k < nGSS; k++)
        if (GSS[k]->g.dim == 2) any = 1;
    double now = perf_now();
    if (!any) {
        gasLast2 = now;
        return;
    }
    double dt = (now - gasLast2) / 1000;
    gasLast2 = now;
    if (dt > 0.05) dt = 0.05;
    if (dt <= 0) return;
    gasStep(2, NULL, 0, dt);
}

static void gasMake(Node *c, const char *in, const double *p, const double *sz, const char *color, int D) {
    double cs = D == 2 ? SFK_CS2 : SFK_CS3;
    int N[3] = {1, 1, 1};
    long tot = 1;
    for (int a = 0; a < D; a++) {
        N[a] = (int)ceil(sz[a] / cs - 1e-9);
        if (N[a] < 2) N[a] = 2;
        tot *= N[a];
    }
    long lim = D == 2 ? SFK_MAX2 : SFK_MAX3;
    if (tot > lim)
        RT(c->args.v[1], "칸이 너무 많습니다 (%ld 칸 · 한도 %ld) — 상자를 줄이거나 sf.setCell 로 칸을 키우십시오", tot,
           lim);
    GasX *G = gasOf(in);
    if (G) {
        gasFree(G);
        for (int k = 0; k < nGSS; k++)
            if (GSS[k] == G) {
                GSS[k] = GSS[--nGSS];
                break;
            }
    }
    G = jb_calloc(sizeof(GasX));
    G->g.id = in;
    G->g.dim = D;
    G->g.cs = cs;
    G->g.opac = 1.5;
    G->buoy = 0.3;
    G->fade = 0.15;
    G->swirl = 0.4;
    G->push = 1;
    memcpy(G->g.N, N, sizeof N);
    G->nx = N[0];
    G->ny = N[1];
    G->nz = N[2];
    G->sxy = N[0] * N[1];
    G->n = (int)tot;
    for (int a = 0; a < 3; a++) {
        G->ext[a] = a < D ? N[a] * cs : 0;
        G->g.lo[a] = a < D ? p[a] - G->ext[a] / 2 : 0;
    }
    snprintf(G->g.color, sizeof G->g.color, "%s", color);
    size_t fb = sizeof(float) * tot;
    G->g.d = jb_calloc(fb);
    G->g.T = jb_calloc(fb);
    G->d0 = jb_calloc(fb);
    G->T0 = jb_calloc(fb);
    G->p = jb_calloc(fb);
    G->dv = jb_calloc(fb);
    G->cm = jb_calloc(fb);
    G->ex = jb_calloc(fb);
    G->J = jb_calloc(fb);
    G->J0 = jb_calloc(fb);
    G->sol = jb_calloc(tot);
    G->g.sol = G->sol;
    G->out = jb_calloc(tot);
    G->nb = jb_calloc(tot);
    G->nc = jb_calloc(tot);
    for (int a = 0; a < 3; a++) {
        G->u[a] = jb_calloc(fb);
        G->u0[a] = jb_calloc(fb);
        G->cv[a] = jb_calloc(fb);
        G->sv[a] = jb_calloc(fb);
    }
    GSS = jb_realloc(GSS, sizeof(GasX *) * (nGSS + 1));
    GSS[nGSS++] = G;
    Obj *o;
    if (D == 3) {
        Model3 *md = jb_calloc(sizeof(Model3));
        md->name = "gas";
        md->np = 1;
        md->p = jb_calloc(sizeof(Part3));
        double one[3] = {1, 1, 1};
        o = modelPut(in, md, p, one, color, c);
        if (!boxOn) {
            boxOn = 1;
            boxLast = perf_now();
        }
    } else {
        Obj *old = obj_get(in);
        o = obj_new(in, OK_NONE);
        o->pos[0] = p[0];
        o->pos[1] = p[1];
        o->scale[0] = G->ext[0];
        o->scale[1] = G->ext[1];
        strcpy(o->color, color);
        keepRel(old, o);
        obj_set(o);
        if (!old) born(o, c);
        if (!gasLast2) gasLast2 = perf_now();
    }
    o->gas = &G->g;
    G->g.o = o;
    redraw();
}

static int sfkCall(Node *c, Env *env, const char *n) {
    if (ARCADE && (IS("setWind") || IS("setPush"))) return arcSkip(c, n); /* 바람 · 몸을 미는 힘만 정하는 명령 */
    needObj(c);
    int D = gfx_oje() ? 3 : 2;
    if (IS("setGas")) {
        double p[3] = {0, 0, 0}, sz[3] = {0, 0, 0};
        if (D == 3) {
            mat13(c->args.v[0], env, p);
            mat13(c->args.v[1], env, sz);
        } else {
            mat12(c->args.v[0], env, p);
            mat12(c->args.v[1], env, sz);
        }
        for (int a = 0; a < D; a++)
            if (!(sz[a] > 0)) RT(c->args.v[1], "크기는 0 보다 큽니다");
        const char *in = jb_in(idArg(c, 2, env));
        if (!*in) RT(c->args.v[2], "id 가 비어 있습니다");
        char color[8];
        colorArg(c->args.v[3], env, color);
        gasMake(c, in, p, sz, color, D);
        return S_OK;
    }
    if (IS("setCell")) {
        double s = numArg(c->args.v[0], env);
        if (D == 2) {
            if (!(s >= 2 && s <= 64)) RT(c->args.v[0], "2D 칸 크기는 2 ~ 64 (화소) 입니다 (받은 값: %g)", s);
            SFK_CS2 = s;
        } else {
            if (!(s >= 0.02 && s <= 4)) RT(c->args.v[0], "3D 칸 크기는 0.02 ~ 4 입니다 (받은 값: %g)", s);
            SFK_CS3 = s;
        }
        return S_OK;
    }
    if (IS("setWind") && c->args.n == 6) { /* 구역 바람 */
        double p1[3] = {0, 0, 0}, p2[3] = {0, 0, 0}, d[3] = {0, 0, 0};
        if (D == 3) {
            mat13(c->args.v[0], env, p1);
            mat13(c->args.v[1], env, p2);
            mat13(c->args.v[2], env, d);
        } else {
            mat12(c->args.v[0], env, p1);
            mat12(c->args.v[1], env, p2);
            mat12(c->args.v[2], env, d);
        }
        double L = sqrt(dot3g(d, d)), q = numArg(c->args.v[3], env), ms = numArg(c->args.v[4], env);
        int pass = evn(c->args.v[5], env) != 0;
        if (!(L > 1e-9) || !isfinite(L)) RT(c->args.v[2], "방향이 0 입니다 (바람이 부는 쪽 벡터)");
        if (!(q >= 0 && q <= 100000))
            RT(c->args.v[3], "강도는 0 ~ 100000 (바람의 압력 · 1 넓이에 강도만큼의 힘) 입니다 (받은 값: %g)", q);
        if (!(ms >= 0 && ms <= 86400000))
            RT(c->args.v[4], "지속은 0 ~ 86400000 ms 입니다 (0 = 영원히) (받은 값: %g)", ms);
        rwPrune();
        if (q <= 0) return S_OK;
        /* 가득 차면 가장 먼저 만든 것을 지움 */
        if (nRW == RW_MAX) {
            memmove(RW, RW + 1, sizeof(RWind) * (RW_MAX - 1));
            nRW--;
        }
        RWind *r = &RW[nRW++];
        memset(r, 0, sizeof *r);
        r->dim = D;
        r->q = q;
        r->w = sqrt(2 * q / 1.2);
        r->pass = pass;
        r->until = ms > 0 ? perf_now() + ms : 0;
        for (int a = 0; a < D; a++) {
            r->lo[a] = fmin(p1[a], p2[a]);
            r->hi[a] = fmax(p1[a], p2[a]);
            r->d[a] = d[a] / L;
        }
        if (D == 3 && !boxOn) {
            boxOn = 1;
            boxLast = perf_now();
        }
        if (D == 2) physStart();
        return S_OK;
    }
    const char *in = jb_in(idArg(c, 0, env));
    GasX *G = gasOf(in);
    if (!G) RT(c->args.v[0], "기체 '%s' 이(가) 없습니다 (sf.setGas 로 먼저 만드십시오)", in);
    if (G->g.dim != D) RT(c->args.v[0], "기체 '%s' 은(는) %dD 장면에서 만들었습니다", in, G->g.dim);
    if (IS("emit")) {
        if (D == 3) {
            mat13(c->args.v[1], env, G->ep);
            mat13(c->args.v[2], env, G->ev);
        } else {
            mat12(c->args.v[1], env, G->ep);
            mat12(c->args.v[2], env, G->ev);
            G->ep[2] = G->ev[2] = 0;
        }
        double a = numArg(c->args.v[3], env), t = numArg(c->args.v[4], env);
        if (!(a >= 0 && a <= 100)) RT(c->args.v[3], "양은 0 ~ 100 (초당 밀도) 입니다 (받은 값: %g)", a);
        if (!(t >= 0 && t <= 1)) RT(c->args.v[4], "열은 0 ~ 1 입니다 (0 = 찬 연기 · 1 = 불꽃) (받은 값: %g)", t);
        G->eamt = a;
        G->eheat = t;
        G->emit = 1;
        return S_OK;
    }
    if (IS("stopEmit")) {
        G->emit = 0;
        return S_OK;
    }
    if (IS("puff")) {
        double p[3] = {0, 0, 0};
        if (D == 3) mat13(c->args.v[1], env, p);
        else mat12(c->args.v[1], env, p);
        double a = numArg(c->args.v[2], env), pw = numArg(c->args.v[3], env);
        if (!(a >= 0 && a <= 100)) RT(c->args.v[2], "양은 0 ~ 100 입니다 (받은 값: %g)", a);
        if (!(pw >= 0 && pw <= 1000))
            RT(c->args.v[3],
               "힘은 0 ~ 1000 (가운데에서 밖으로 · 세계 단위 /초 · 2D 는 화소 /초 ÷ 10) 입니다 (받은 값: %g)", pw);
        double r = 3, sp = pw * (D == 2 ? 10 : 1);
        gSplat(G, p, r, a, pw > 0 ? 0.6 : 0, NULL, 0);
        /* 팽창 (발산) 으로 — 압력을 풀면 상자 전체에 밖으로 흐름이 생김 (반지름 끝에서 속도 ≈ 힘 · 0.15 초쯤) · 그냥
         * 바깥 속도를 주면 압력이 지워 버림 */
        if (sp > 0) {
            double q[3];
            gCell(G, p, q);
            double e0 = (D == 2 ? 2 : 3) * sp / (r * G->g.cs);
            for (int kz = 0; kz < G->nz; kz++)
                for (int j = 0; j < G->ny; j++)
                    for (int i = 0; i < G->nx; i++) {
                        double dx = i - q[0], dy = j - q[1], dz = D == 3 ? kz - q[2] : 0,
                               r2 = dx * dx + dy * dy + dz * dz;
                        if (r2 > r * r) continue;
                        G->ex[gI(G, i, j, kz)] += (float)e0;
                    }
            G->exOn = 1;
            gBlast(G, p, r * G->g.cs, sp);
        }
        G->g.dirty = 1;
        redraw();
        return S_OK;
    }
    if (IS("setGasFlow")) {
        double b = numArg(c->args.v[1], env), f = numArg(c->args.v[2], env), s = numArg(c->args.v[3], env);
        if (!(b >= -1 && b <= 1)) RT(c->args.v[1], "부력은 -1 ~ 1 입니다 (음수 = 가라앉음) (받은 값: %g)", b);
        if (!(f >= 0 && f <= 1)) RT(c->args.v[2], "사라짐은 0 ~ 1 입니다 (0 = 그대로 남음) (받은 값: %g)", f);
        if (!(s >= 0 && s <= 1)) RT(c->args.v[3], "소용돌이는 0 ~ 1 입니다 (받은 값: %g)", s);
        G->buoy = b;
        G->fade = f;
        G->swirl = s;
        return S_OK;
    }
    if (IS("setWind")) {
        double w[3] = {0, 0, 0};
        if (D == 3) mat13(c->args.v[1], env, w);
        else mat12(c->args.v[1], env, w);
        memcpy(G->wind, w, sizeof w);
        return S_OK;
    }
    if (IS("setHotColor")) {
        char col[8];
        colorArg(c->args.v[1], env, col);
        memcpy(G->g.hot, col, 8);
        G->g.hasHot = 1;
        G->g.dirty = 1;
        return S_OK;
    }
    if (IS("setPush")) {
        double k = numArg(c->args.v[1], env);
        if (!(k >= 0 && k <= 10)) RT(c->args.v[1], "미는 힘은 0 ~ 10 입니다 (0 = 몸을 밀지 않음) (받은 값: %g)", k);
        G->push = k;
        return S_OK;
    }
    if (IS("setOpacity")) {
        double k = numArg(c->args.v[1], env);
        if (!(k >= 0 && k <= 10)) RT(c->args.v[1], "짙기는 0 ~ 10 입니다 (받은 값: %g)", k);
        G->g.opac = k;
        G->g.dirty = 1;
        return S_OK;
    }
    RT(c, "SteamFunk 에 '%s' 명령어가 없습니다", c->name);
    return S_OK;
}

Value sfk_query(Node *e, Env *env) { /* sf.density("id", 자리) · sf.total("id") */
    char *id = strArg(e->args.v[0], env);
    GasX *G = gasOf(jb_in(id));
    free(id);
    if (!G) return v_num(0);
    if (!strcmp(e->name, "total")) {
        double s = 0;
        for (int c = 0; c < G->n; c++) s += G->g.d[c];
        return v_num(s * pow(G->g.cs, G->g.dim) / (G->g.dim == 2 ? 10000 : 1));
    }
    double p[3] = {0, 0, 0}, q[3] = {0, 0, 0};
    if (G->g.dim == 3) mat13(e->args.v[1], env, p);
    else mat12(e->args.v[1], env, p);
    gCell(G, p, q);
    return v_num(gSample(G, G->g.d, q[0], q[1], q[2], 0));
}
