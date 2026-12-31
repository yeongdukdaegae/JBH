/* gfx/g11_steamfunk.c — SteamFunk 기체 · 붙은 상자 묶기 · 상자 물리 명령
 * gfx.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- SteamFunk (Use SteamFunk call sf; · 기체 · 연기 · 증기 · 불꽃) ----------
 *   격자 (Stam 의 stable fluids): 칸마다 밀도 d · 온도 T · 속도 u — 걸음마다 ① 내뿜기 ② 힘 (부력 · 바람 · 소용돌이 살리기) ③ 속도 옮기기 (되짚어 보간)
 *   ④ 압력으로 발산 없앰 (가우스-자이델 · 물체 칸은 막힘 · 상자 가장자리는 열림 = 기체가 빠져나감) ⑤ 밀도 · 온도 옮기기 ⑥ 사라짐 · 식음
 *   2D (DisPlayer · 화소 단위 · colliders 몸) · 3D (obJector · 세계 단위 · jook 몸) — 몸은 기체를 막고 밀며 (몸 속도) · 기체 (바람 · 폭발) 는 움직이는 몸을 밂 (sf.setPush)
 *   그림: 2D = 칸 하나가 화소 하나인 텍스쳐를 늘려 (선형) · 3D = 보는 방향에 가장 가까운 축으로 자른 반투명 층 (꼭짓점마다 투명도 · 깊이 정렬은 3D 삼각형과 함께) */
typedef struct GasX { Gas g; int n, nx, ny, nz, sxy; double ext[3], buoy, fade, swirl, push, wind[3], acc;
    float *u[3], *u0[3], *d0, *T0, *p, *dv, *cv[3], *cm, *ex, *J, *J0; int exOn; unsigned char *sol, *out, *nb, *nc; float *sv[3];
    int emit; double ep[3], ev[3], eamt, eheat; } GasX;
static GasX **GSS; static double SFK_CS2 = 8, SFK_CS3 = 0.25;
#define SFK_MAX2 (256 * 256)   /* 2D 칸 수 한도 */
#define SFK_MAX3 (48 * 48 * 48) /* 3D 칸 수 한도 */
static GasX *gasOf(const char *id) { for (int q = 0; q < nGSS; q++) if (GSS[q]->g.id == id) return GSS[q]; return NULL; }
static void gasFree(GasX *G) {
    free(G->g.d); free(G->g.T); free(G->d0); free(G->T0); free(G->p); free(G->dv); free(G->cm); free(G->ex); free(G->J); free(G->J0); free(G->sol); free(G->out); free(G->nb); free(G->nc); free(G->g.px);
    for (int a = 0; a < 3; a++) { free(G->u[a]); free(G->u0[a]); free(G->cv[a]); free(G->sv[a]); }
    if (G->g.tex) rd_gas_gone(&G->g);
    free(G);
}
static inline int gI(const GasX *G, int i, int j, int k) { return i + G->nx * j + G->sxy * k; }
/* 되짚은 자리 (칸 단위): 칸 가운데에서 속도 u0 를 따라 dt 만큼 거슬러 간 곳 — 한 걸음에 한 번 재서 속도 · 밀도 · 온도가 함께 씀 · out = 상자 밖 */
static void gTrace(GasX *G, double dt) {
    float k = (float)(dt / G->g.cs), X = G->nx - 0.5f, Y = G->ny - 0.5f, Z = G->nz - 0.5f; int D = G->g.dim;
    float *bx = G->cv[0], *by = G->cv[1], *bz = G->cv[2]; unsigned char *out = G->out;
    for (int c = 0, kz = 0; kz < G->nz; kz++) for (int j = 0; j < G->ny; j++) for (int i = 0; i < G->nx; i++, c++) {
        float x = i - k * G->u0[0][c], y = j - k * G->u0[1][c], z = D == 3 ? kz - k * G->u0[2][c] : 0;
        bx[c] = x; by[c] = y; bz[c] = z; out[c] = x < -0.5f || y < -0.5f || x > X || y > Y || (D == 3 && (z < -0.5f || z > Z));
    }
}
static inline float gS2(const GasX *G, const float *f, float x, float y) {   /* 2D 쌍선형 (상자 안으로 자름) */
    int nx = G->nx, ny = G->ny; if (x < 0) x = 0; if (y < 0) y = 0; if (x > nx - 1.001f) x = nx - 1.001f; if (y > ny - 1.001f) y = ny - 1.001f;
    int i = (int)x, j = (int)y; float fx = x - i, fy = y - j; const float *r = f + nx * j;
    return (r[i] * (1 - fx) + r[i + 1] * fx) * (1 - fy) + (r[i + nx] * (1 - fx) + r[i + nx + 1] * fx) * fy;
}
static inline float gS3(const GasX *G, const float *f, float x, float y, float z) {   /* 3D 삼선형 */
    int nx = G->nx, ny = G->ny, nz = G->nz, sxy = G->sxy;
    if (x < 0) x = 0; if (y < 0) y = 0; if (z < 0) z = 0; if (x > nx - 1.001f) x = nx - 1.001f; if (y > ny - 1.001f) y = ny - 1.001f; if (z > nz - 1.001f) z = nz - 1.001f;
    int i = (int)x, j = (int)y, k = (int)z; float fx = x - i, fy = y - j, fz = z - k; const float *a = f + i + nx * j + sxy * k, *b = a + sxy;
    float c0 = (a[0] * (1 - fx) + a[1] * fx) * (1 - fy) + (a[nx] * (1 - fx) + a[nx + 1] * fx) * fy;
    float c1 = (b[0] * (1 - fx) + b[1] * fx) * (1 - fy) + (b[nx] * (1 - fx) + b[nx + 1] * fx) * fy;
    return c0 * (1 - fz) + c1 * fz;
}
static float gSample(const GasX *G, const float *f, double x, double y, double z, int clampOut) {   /* 한 점 (값 읽기 · MacCormack) — 밖이면 0 (clampOut = 가장자리 값) */
    if (!clampOut && (x < -0.5 || y < -0.5 || x > G->nx - 0.5 || y > G->ny - 0.5 || (G->g.dim == 3 && (z < -0.5 || z > G->nz - 0.5)))) return 0;
    return G->g.dim == 2 ? gS2(G, f, (float)x, (float)y) : gS3(G, f, (float)x, (float)y, (float)z);
}
/* 되짚은 자리의 값으로 옮김 — 상자 밖: 속도는 바람 (outV) · 밀도 · 온도는 0 · 물체 칸: 속도는 그대로 · 나머지 0 */
typedef struct { GasX *G; float *dst; const float *src, *hat; float *back; int isVel; float outV, k; } GAdv;   /* 칸마다 따로라 여러 코어로 나눔 (결과는 한 코어와 같음) */
#define GPAR 12000   /* 이보다 작은 격자는 한 코어 */
static void gAdvRun(void *cx, int c0, int c1) {
    const GAdv *Q = cx; const GasX *G = Q->G; float *dst = Q->dst; const float *src = Q->src; int isVel = Q->isVel; float outV = Q->outV;
    const float *bx = G->cv[0], *by = G->cv[1], *bz = G->cv[2]; const unsigned char *out = G->out, *sol = G->sol;
    if (G->g.dim == 2) { for (int c = c0; c < c1; c++) dst[c] = sol[c] ? (isVel ? src[c] : 0) : out[c] ? (isVel ? outV : 0) : gS2(G, src, bx[c], by[c]); }
    else { for (int c = c0; c < c1; c++) dst[c] = sol[c] ? (isVel ? src[c] : 0) : out[c] ? (isVel ? outV : 0) : gS3(G, src, bx[c], by[c], bz[c]); }
}
static void gAdvect(GasX *G, float *dst, const float *src, int isVel, float outV) { GAdv Q = {G, dst, src, NULL, NULL, isVel, outV, 0}; pforT(G->n, gAdvRun, &Q, GPAR); }
/* 밀도 옮기기 (MacCormack · Selle 2008): 되짚은 값 → 거꾸로 다시 옮겨 생긴 오차의 반을 고침 → 되짚은 자리 둘레 칸의 최소 ~ 최대로 자름
 *   그냥 되짚기는 걸음마다 선형 보간이 뭉개 연기가 금방 퍼지고 옅어짐 (부력도 같이 사라져 안 올라감) · 이건 모양이 오래 남음 */
static void gAdvBack(void *cx, int z0, int z1) {   /* 거꾸로: 앞으로 따라간 자리의 hat */
    const GAdv *Q = cx; const GasX *G = Q->G; float k = Q->k; int D = G->g.dim;
    for (int kz = D == 3 ? z0 : 0; kz < (D == 3 ? z1 : 1); kz++) for (int j = D == 3 ? 0 : z0; j < (D == 3 ? G->ny : z1); j++) for (int i = 0, c = G->nx * j + G->sxy * kz; i < G->nx; i++, c++) {
        if (G->sol[c]) { Q->back[c] = 0; continue; }
        Q->back[c] = gSample(G, Q->hat, i + k * G->u0[0][c], j + k * G->u0[1][c], D == 3 ? kz + k * G->u0[2][c] : 0, 0);
    }
}
static void gAdvFix(void *cx, int c0, int c1);
static void gAdvectMC(GasX *G, float *dst, const float *src, double dt, float *hat, float *back) {
    GAdv Q = {G, dst, src, hat, back, 0, 0, (float)(dt / G->g.cs)}; int D = G->g.dim;
    gAdvect(G, hat, src, 0, 0);
    pforT(D == 3 ? G->nz : G->ny, gAdvBack, &Q, G->n > GPAR ? 1 : 1 << 30); pforT(G->n, gAdvFix, &Q, GPAR);
}
static void gAdvFix(void *cx, int c0, int c1) {
    const GAdv *Q = cx; const GasX *G = Q->G; float *dst = Q->dst; const float *src = Q->src, *hat = Q->hat, *back = Q->back; int D = G->g.dim, nx = G->nx, sxy = G->sxy;
    const float *bx = G->cv[0], *by = G->cv[1], *bz = G->cv[2];
    for (int c = c0; c < c1; c++) {
        if (G->sol[c] || G->out[c]) { dst[c] = hat[c]; continue; }
        float v = hat[c] + 0.5f * (src[c] - back[c]);
        float x = bx[c], y = by[c], z = bz[c]; if (x < 0) x = 0; if (y < 0) y = 0; if (x > G->nx - 1.001f) x = G->nx - 1.001f; if (y > G->ny - 1.001f) y = G->ny - 1.001f;
        int i0 = (int)x, j0 = (int)y; const float *a = src + i0 + nx * j0; float lo = fminf(fminf(a[0], a[1]), fminf(a[nx], a[nx + 1])), hi = fmaxf(fmaxf(a[0], a[1]), fmaxf(a[nx], a[nx + 1]));
        if (D == 3) { if (z < 0) z = 0; if (z > G->nz - 1.001f) z = G->nz - 1.001f; int k0 = (int)z; a = src + i0 + nx * j0 + sxy * k0; const float *b = a + sxy;
            lo = fminf(fminf(fminf(a[0], a[1]), fminf(a[nx], a[nx + 1])), fminf(fminf(b[0], b[1]), fminf(b[nx], b[nx + 1])));
            hi = fmaxf(fmaxf(fmaxf(a[0], a[1]), fmaxf(a[nx], a[nx + 1])), fmaxf(fmaxf(b[0], b[1]), fmaxf(b[nx], b[nx + 1]))); }
        dst[c] = v < lo || v > hi ? hat[c] : v;   /* 범위를 넘으면 그냥 되짚은 값 (흔들림 · 음수 없음) */
    }
}
/* 이웃 표: 칸마다 상자 안 · 막히지 않은 이웃 비트 (−x +x −y +y −z +z) · 압력에서 세는 이웃 수 (상자 밖 = 압력 0 도 셈 · 물체는 안 셈) */
static void gNbr(GasX *G) {
    int D = G->g.dim, nx = G->nx, ny = G->ny, nz = G->nz, sxy = G->sxy;
    for (int c = 0, kz = 0; kz < nz; kz++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++, c++) {
        unsigned m = 0; int cnt = 0;
        int in[6] = {i > 0, i + 1 < nx, j > 0, j + 1 < ny, D == 3 && kz > 0, D == 3 && kz + 1 < nz}, off[6] = {-1, 1, -nx, nx, -sxy, sxy};
        for (int e = 0; e < 2 * D; e++) { if (!in[e]) { cnt++; continue; } if (!G->sol[c + off[e]]) { m |= 1u << e; cnt++; } }
        G->nb[c] = (unsigned char)m; G->nc[c] = (unsigned char)cnt;
    }
}
/* 압력: 발산을 없애는 p (SOR 가우스-자이델 · 지난 걸음의 p 에서 시작) — 물체 칸 이웃은 막힘 · 상자 밖은 0 (열림) */
static void gProject(GasX *G) {
    int D = G->g.dim, nx = G->nx, ny = G->ny, nz = G->nz, sxy = G->sxy, n = G->n; float h = (float)G->g.cs, h2 = h * h;
    for (int c = 0, kz = 0; kz < nz; kz++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++, c++) {
        if (G->sol[c]) { G->dv[c] = 0; G->p[c] = 0; continue; }
        float s = 0; int cc[3] = {i, j, kz}, nn[3] = {nx, ny, nz}, off[3] = {1, nx, sxy};
        for (int a = 0; a < D; a++) {
            float up, dn;
            if (cc[a] + 1 < nn[a]) { int q = c + off[a]; up = G->sol[q] ? G->sv[a][q] : G->u[a][q]; } else up = G->u[a][c];
            if (cc[a] > 0) { int q = c - off[a]; dn = G->sol[q] ? G->sv[a][q] : G->u[a][q]; } else dn = G->u[a][c];
            s += (up - dn) * 0.5f;
        }
        G->dv[c] = (s / h - (G->exOn ? G->ex[c] : 0)) * h2;   /* 오른쪽 = 발산 × h² · ex = 터뜨림의 팽창 (그만큼 밖으로 흐름) */
    }
    unsigned full = D == 2 ? 0x0F : 0x3F; const float om = 1.6f; float *P = G->p; const unsigned char *nb = G->nb, *nc = G->nc, *sol = G->sol; const float *R = G->dv;
    for (int it = 0; it < 16; it++)
        for (int c = 0; c < n; c++) {
            if (sol[c]) continue; unsigned m = nb[c]; float sm;
            if (m == full) sm = P[c - 1] + P[c + 1] + P[c - nx] + P[c + nx] + (D == 3 ? P[c - sxy] + P[c + sxy] : 0);
            else { sm = 0; if (m & 1) sm += P[c - 1]; if (m & 2) sm += P[c + 1]; if (m & 4) sm += P[c - nx]; if (m & 8) sm += P[c + nx]; if (m & 16) sm += P[c - sxy]; if (m & 32) sm += P[c + sxy]; }
            int cnt = nc[c]; if (!cnt) continue;
            P[c] += om * ((sm - R[c]) / cnt - P[c]);
        }
    for (int c = 0, kz = 0; kz < nz; kz++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++, c++) {
        if (sol[c]) continue;
        int cc[3] = {i, j, kz}, nn[3] = {nx, ny, nz}, off[3] = {1, nx, sxy}; float pc = P[c];
        for (int a = 0; a < D; a++) {
            float pu = cc[a] + 1 < nn[a] ? (sol[c + off[a]] ? pc : P[c + off[a]]) : 0, pd = cc[a] > 0 ? (sol[c - off[a]] ? pc : P[c - off[a]]) : 0;
            G->u[a][c] -= (pu - pd) / (2 * h);
        }
    }
}
/* 소용돌이 살리기 (vorticity confinement · Fedkiw 2001): 되짚기로 뭉개진 작은 소용돌이를 되살림 — 연기가 말려 올라가는 모양 */
static void gSwirl(GasX *G, double dt) {
    if (G->swirl <= 0) return;
    int D = G->g.dim, nx = G->nx, ny = G->ny, nz = G->nz; double h = G->g.cs, eps = G->swirl * 2.5 * h;
#define GU(a, c) G->u[a][c]
    for (int kz = 0; kz < nz; kz++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
        int c = gI(G, i, j, kz);
        int xp = i + 1 < nx ? c + 1 : c, xm = i > 0 ? c - 1 : c, yp = j + 1 < ny ? c + nx : c, ym = j > 0 ? c - nx : c;
        if (D == 2) { G->cv[2][c] = (float)(((GU(1, xp) - GU(1, xm)) - (GU(0, yp) - GU(0, ym))) / (2 * h)); G->cm[c] = fabsf(G->cv[2][c]); continue; }
        int zp = kz + 1 < nz ? c + G->sxy : c, zm = kz > 0 ? c - G->sxy : c;
        double wx = ((GU(2, yp) - GU(2, ym)) - (GU(1, zp) - GU(1, zm))) / (2 * h), wy = ((GU(0, zp) - GU(0, zm)) - (GU(2, xp) - GU(2, xm))) / (2 * h), wz = ((GU(1, xp) - GU(1, xm)) - (GU(0, yp) - GU(0, ym))) / (2 * h);
        G->cv[0][c] = (float)wx; G->cv[1][c] = (float)wy; G->cv[2][c] = (float)wz; G->cm[c] = (float)sqrt(wx * wx + wy * wy + wz * wz);
    }
#undef GU
    for (int kz = 0; kz < nz; kz++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
        int c = gI(G, i, j, kz); if (G->sol[c]) continue;
        int xp = i + 1 < nx ? c + 1 : c, xm = i > 0 ? c - 1 : c, yp = j + 1 < ny ? c + nx : c, ym = j > 0 ? c - nx : c;
        double gx = (G->cm[xp] - G->cm[xm]) / (2 * h), gy = (G->cm[yp] - G->cm[ym]) / (2 * h), gz = 0;
        if (D == 3) { int zp = kz + 1 < nz ? c + G->sxy : c, zm = kz > 0 ? c - G->sxy : c; gz = (G->cm[zp] - G->cm[zm]) / (2 * h); }
        double L = sqrt(gx * gx + gy * gy + gz * gz); if (L < 1e-9) continue; gx /= L; gy /= L; gz /= L;
        if (D == 2) { double w = G->cv[2][c]; G->u[0][c] += (float)(eps * gy * w * dt); G->u[1][c] -= (float)(eps * gx * w * dt); continue; }
        double wx = G->cv[0][c], wy = G->cv[1][c], wz = G->cv[2][c];
        G->u[0][c] += (float)(eps * (gy * wz - gz * wy) * dt); G->u[1][c] += (float)(eps * (gz * wx - gx * wz) * dt); G->u[2][c] += (float)(eps * (gx * wy - gy * wx) * dt);
    }
}
/* 세계 자리 → 칸 단위 (칸 가운데 = 정수) */
static void gCell(const GasX *G, const double *p, double *q) { for (int a = 0; a < G->g.dim; a++) q[a] = (p[a] - G->g.lo[a]) / G->g.cs - 0.5; if (G->g.dim == 2) q[2] = 0; }
/* 반지름 r (칸) 안의 칸에 밀도 · 온도 · 속도를 더함 (가운데가 가장 많이 · 부드럽게) — 내뿜기 · 터뜨리기 */
static void gSplat(GasX *G, const double *p, double r, double dd, double dT, const double *vel, double radial) {
    double q[3]; gCell(G, p, q); int D = G->g.dim, lo[3], hi[3];
    for (int a = 0; a < 3; a++) { if (a >= D) { lo[a] = hi[a] = 0; continue; } lo[a] = (int)floor(q[a] - r); hi[a] = (int)ceil(q[a] + r); int nn = a == 0 ? G->nx : a == 1 ? G->ny : G->nz; if (lo[a] < 0) lo[a] = 0; if (hi[a] > nn - 1) hi[a] = nn - 1; }
    for (int kz = lo[2]; kz <= hi[2]; kz++) for (int j = lo[1]; j <= hi[1]; j++) for (int i = lo[0]; i <= hi[0]; i++) {
        double dx = i - q[0], dy = j - q[1], dz = D == 3 ? kz - q[2] : 0, r2 = dx * dx + dy * dy + dz * dz; if (r2 > r * r) continue;
        int c = gI(G, i, j, kz); if (G->sol[c]) continue;
        double w = 1 - r2 / (r * r); w *= w;
        G->g.d[c] += (float)(dd * w); G->g.T[c] += (float)(dT * w); if (G->g.T[c] > 4) G->g.T[c] = 4;
        if (vel) for (int a = 0; a < D; a++) G->u[a][c] += (float)((vel[a] - G->u[a][c]) * w * 0.3);
        if (radial != 0) { double L = sqrt(r2); if (L > 1e-6) { double dv[3] = {dx, dy, dz}; for (int a = 0; a < D; a++) G->u[a][c] += (float)(radial * w * dv[a] / L); } }
    }
}
/* 몸 → 막힌 칸 (몸 속도) · 기체 → 몸 (끌림) */
static void gBodies2(GasX *G, double dt) {
    memset(G->sol, 0, G->n);
    FOR_OBJ(o) {
        if (!o->hasCol || !live(o) || o->ui) continue;
        double cx = o->pos[0] + o->colOff[0], cy = o->pos[1] + o->colOff[1], hx = fabs(o->colSize[0]) / 2, hy = fabs(o->colSize[1]) / 2, R = hypot(hx, hy);
        if (cx + R < G->g.lo[0] || cy + R < G->g.lo[1] || cx - R > G->g.lo[0] + G->ext[0] || cy - R > G->g.lo[1] + G->ext[1]) continue;
        double an = o->angle * D2R, ca = cos(an), sa = sin(an), h = G->g.cs;
        int i0 = (int)floor((cx - R - G->g.lo[0]) / h), i1 = (int)ceil((cx + R - G->g.lo[0]) / h), j0 = (int)floor((cy - R - G->g.lo[1]) / h), j1 = (int)ceil((cy + R - G->g.lo[1]) / h);
        if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 > G->nx - 1) i1 = G->nx - 1; if (j1 > G->ny - 1) j1 = G->ny - 1;
        double ug[2] = {0, 0}; int nu = 0, dyn = !o->anchored && colInvM(o, 1) < 1e11;
        for (int j = j0 - 1; j <= j1 + 1; j++) for (int i = i0 - 1; i <= i1 + 1; i++) {
            if (i < 0 || j < 0 || i >= G->nx || j >= G->ny) continue;
            double wx = G->g.lo[0] + (i + 0.5) * h - cx, wy = G->g.lo[1] + (j + 0.5) * h - cy, lx = wx * ca + wy * sa, ly = -wx * sa + wy * ca;
            int c = gI(G, i, j, 0);
            if (fabs(lx) <= hx && fabs(ly) <= hy) {
                G->sol[c] = 1; double w = o->cRot ? o->angVel : 0;
                G->sv[0][c] = (float)(o->vel[0] - w * wy); G->sv[1][c] = (float)(o->vel[1] + w * wx);
                G->g.d[c] = 0; G->g.T[c] = 0;
            } else if (dyn && fabs(lx) <= hx + h * 1.5 && fabs(ly) <= hy + h * 1.5) { ug[0] += G->u[0][c]; ug[1] += G->u[1][c]; nu++; }   /* 둘레 한 칸 반의 기체 속도 */
        }
        if (dyn && nu && G->push > 0 && !ARCADE) {
            double m = 1 / colInvM(o, 1), S = sqrt(fabs(o->colSize[0] * o->colSize[1])) / 100, rate = G->push * 0.15 * S / fmax(m, 1e-6), k = 1 - exp(-rate * dt);
            double dvx = (ug[0] / nu - o->vel[0]) * k, dvy = (ug[1] / nu - o->vel[1]) * k;
            if (fabs(dvx) + fabs(dvy) > 1e-3) { o->vel[0] += dvx; o->vel[1] += dvy; physKick(o); }
        }
    }
}
static void gBodies3(GasX *G, Obj **B, int nb, double dt) {
    memset(G->sol, 0, G->n);
    static int toff = -1; if (toff < 0) toff = getenv("JDH_NOTERSOFT") != NULL;
    if (nTERS && !toff) { double h = G->g.cs;   /* Terra 땅 아래 칸 = 막힘 (멈춘 벽) */
        for (int kz = 0; kz < G->nz; kz++) for (int i = 0; i < G->nx; i++) {
            double x = G->g.lo[0] + (i + 0.5) * h, z = G->g.lo[2] + (kz + 0.5) * h, y; if (!terGround(x, z, &y, NULL, NULL)) continue;
            int jt = (int)floor((y - G->g.lo[1]) / h - 0.5); if (jt >= G->ny) jt = G->ny - 1;
            for (int j = 0; j <= jt; j++) { int cc = gI(G, i, j, kz); G->sol[cc] = 1; for (int a = 0; a < 3; a++) G->sv[a][cc] = 0; G->g.d[cc] = 0; G->g.T[cc] = 0; } }
    }
    for (int b = 0; b < nb; b++) {
        Obj *o = B[b]; M3 *m = o->m3; if (m->btrig || !live(o)) continue;
        double c[3]; bodyC(o, c); double hs[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2}; int ball = m->body == 2; if (ball) hs[0] = hs[1] = hs[2] = m->brad;
        double R = ball ? m->brad : sqrt(hs[0] * hs[0] + hs[1] * hs[1] + hs[2] * hs[2]), h = G->g.cs;
        int lo[3], hi[3], skip = 0;
        for (int a = 0; a < 3; a++) {
            if (c[a] + R < G->g.lo[a] || c[a] - R > G->g.lo[a] + G->ext[a]) skip = 1;
            int nn = a == 0 ? G->nx : a == 1 ? G->ny : G->nz; lo[a] = (int)floor((c[a] - R - G->g.lo[a]) / h) - 1; hi[a] = (int)ceil((c[a] + R - G->g.lo[a]) / h) + 1; if (lo[a] < 0) lo[a] = 0; if (hi[a] > nn - 1) hi[a] = nn - 1;
        }
        if (skip) continue;
        double Rm[9]; int rot = m->brot && (m->rot[0] != 0 || m->rot[1] != 0 || m->rot[2] != 0); if (rot) rotMat(m->rot, Rm);
        double ug[3] = {0, 0, 0}; int nu = 0, dyn = bodyInvM(o) > 0 && !sbOf(o);
        for (int kz = lo[2]; kz <= hi[2]; kz++) for (int j = lo[1]; j <= hi[1]; j++) for (int i = lo[0]; i <= hi[0]; i++) {
            double w[3] = {G->g.lo[0] + (i + 0.5) * h - c[0], G->g.lo[1] + (j + 0.5) * h - c[1], G->g.lo[2] + (kz + 0.5) * h - c[2]}, l[3];
            if (rot) { l[0] = Rm[0] * w[0] + Rm[3] * w[1] + Rm[6] * w[2]; l[1] = Rm[1] * w[0] + Rm[4] * w[1] + Rm[7] * w[2]; l[2] = Rm[2] * w[0] + Rm[5] * w[1] + Rm[8] * w[2]; } else memcpy(l, w, sizeof l);   /* 몸 좌표 = Rᵀ w */
            int in = ball ? l[0] * l[0] + l[1] * l[1] + l[2] * l[2] <= R * R : fabs(l[0]) <= hs[0] && fabs(l[1]) <= hs[1] && fabs(l[2]) <= hs[2];
            int cc = gI(G, i, j, kz);
            if (in) {
                G->sol[cc] = 1; const double *om = m->brot ? m->bw : NULL;
                for (int a = 0; a < 3; a++) G->sv[a][cc] = (float)m->bvel[a];
                if (om) { G->sv[0][cc] += (float)(om[1] * w[2] - om[2] * w[1]); G->sv[1][cc] += (float)(om[2] * w[0] - om[0] * w[2]); G->sv[2][cc] += (float)(om[0] * w[1] - om[1] * w[0]); }
                G->g.d[cc] = 0; G->g.T[cc] = 0;
            } else if (dyn) {
                int near = ball ? l[0] * l[0] + l[1] * l[1] + l[2] * l[2] <= (R + 1.5 * h) * (R + 1.5 * h) : fabs(l[0]) <= hs[0] + 1.5 * h && fabs(l[1]) <= hs[1] + 1.5 * h && fabs(l[2]) <= hs[2] + 1.5 * h;
                if (near) { for (int a = 0; a < 3; a++) ug[a] += G->u[a][cc]; nu++; }
            }
        }
        if (dyn && nu && G->push > 0 && !ARCADE) {
            double ms = 1 / bodyInvM(o), vol = ball ? 4.18879 * R * R * R : m->bsize[0] * m->bsize[1] * m->bsize[2], S = pow(fmax(vol, 1e-9), 2.0 / 3), rate = G->push * 0.15 * S / fmax(ms, 1e-6), k = 1 - exp(-rate * dt);
            for (int a = 0; a < 3; a++) m->bvel[a] += (ug[a] / nu - m->bvel[a]) * k;
        }
    }
}
/* 터뜨림의 충격: 둘레 몸 (반지름 × 6 안) 에 밖으로 속도 — 가벼울수록 · 가까울수록 많이 (기체 흐름만으로는 순간이라 몸이 거의 안 움직임) */
static void gBlast(GasX *G, const double *p, double R, double sp) {
    if (G->push <= 0 || ARCADE) return; int D = G->g.dim;
    if (D == 2) {
        FOR_OBJ(o) {
            if (!o->hasCol || !live(o) || o->ui || o->anchored || colInvM(o, 1) >= 1e11) continue;
            double dx = o->pos[0] + o->colOff[0] - p[0], dy = o->pos[1] + o->colOff[1] - p[1], L = hypot(dx, dy); if (L > 6 * R || L < 1e-6) continue;
            double m = 1 / colInvM(o, 1), S = sqrt(fabs(o->colSize[0] * o->colSize[1])) / 100, f = fmin(1, R / L) * fmin(1, 0.5 * G->push * S / fmax(m, 1e-6));
            o->vel[0] += sp * f * dx / L; o->vel[1] += sp * f * dy / L; physKick(o);
        }
        return;
    }
    FOR_OBJ(o) {
        if (o->kind != OK_M3D || !o->m3 || !o->m3->body || o->m3->body == 3 || o->m3->btrig || !live(o) || bodyInvM(o) <= 0 || sbOf(o)) continue;
        double c[3]; bodyC(o, c); double d[3] = {c[0] - p[0], c[1] - p[1], c[2] - p[2]}, L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (L > 6 * R || L < 1e-6) continue;
        M3 *m = o->m3; double ms = 1 / bodyInvM(o), vol = m->body == 2 ? 4.18879 * m->brad * m->brad * m->brad : m->bsize[0] * m->bsize[1] * m->bsize[2], S = pow(fmax(vol, 1e-9), 2.0 / 3);
        double f = fmin(1, (R / L) * (R / L)) * fmin(1, 0.5 * G->push * S / fmax(ms, 1e-6));
        { M3 *t = dm(o); double k = m->gpar ? bodyMass0(m) * bodyInvM(o) : 1; for (int a = 0; a < 3; a++) t->bvel[a] += k * sp * f * d[a] / L; }   /* 묶인 부분: 묶음을 (질량 몫만큼) */
        if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
    }
}
/* 분출 줄기: 흐름이 한 방향으로 곧은 곳 (둘레 칸 속도의 평균 크기 / 크기의 평균 ≥ 약 0.85 · 빠르기 ≥ 칸 3 개/초) 은
   실제 분출처럼 옆으로 덜 섞임 — 격자 옮기기의 수치 확산을 되돌리듯 흐름에 수직인 축으로만 옅은 칸 → 진한 칸으로 기체를 옮김 (총량 그대로 · 음수 없음)
   → 방출점과 그 경로는 진하고 가는 줄기로 남고, 느려지거나 흩어지면 (방향성이 낮으면) 예전처럼 퍼짐
   · 방출점에서 갓 나온 기체 (J: 나올 때 1 · 함께 옮겨지며 ≈ 0.7 초에 1/e) 에만 — 처마 · 벽에 부딪혀 옆으로 흐르는 묵은 연기는 뭉치지 않고 퍼짐 (실제 분출도 멀어질수록 둘레 공기를 빨아들여 넓어짐) */
static void gJet(GasX *G, double dt) {
    int D = G->g.dim, n = G->n, nn[3] = {G->nx, G->ny, D == 3 ? G->nz : 1}, off[3] = {1, G->nx, G->sxy};
    float *K = G->cm, *dd = G->dv, *d = G->g.d; double h = G->g.cs, sth = 3 * h, beta = 1 - exp(-4.0 * dt);
    int any = 0;
    for (int c = 0; c < n; c++) {
        K[c] = 0; if (G->sol[c] || d[c] < 1e-4f || G->J[c] < 0.02f) continue;
        int cc[3] = {c % G->nx, (c / G->nx) % G->ny, D == 3 ? c / G->sxy : 0};
        double sv[3] = {0, 0, 0}, sm = 0; int m = 0;
        for (int e = -1; e < 2 * D; e++) {   /* 자기 + 축마다 양옆 */
            int q = c; if (e >= 0) { int a = e >> 1, sg = (e & 1) ? 1 : -1; if (cc[a] + sg < 0 || cc[a] + sg >= nn[a]) continue; q = c + sg * off[a]; if (G->sol[q]) continue; }
            double L = 0; for (int a = 0; a < D; a++) { sv[a] += G->u[a][q]; L += (double)G->u[a][q] * G->u[a][q]; } sm += sqrt(L); m++;
        }
        if (m < 3 || sm < 1e-9) continue;
        double mv = sqrt(sv[0] * sv[0] + sv[1] * sv[1] + sv[2] * sv[2]), coh = mv / sm, sp = mv / m;
        if (coh < 0.8 || sp < sth) continue;
        double x = fmin(1, (coh - 0.8) / 0.17), y = fmin(1, (sp - sth) / sth);
        K[c] = (float)(x * x * (3 - 2 * x) * y * y * (3 - 2 * y) * fminf(1, G->J[c])); any = 1;
    }
    if (!any) return;
    memset(dd, 0, sizeof(float) * n);
    for (int a = 0; a < D; a++) for (int c = 0; c < n; c++) {   /* 면 (c, c + 축) 마다 한 번 */
        int ia = a == 0 ? c % G->nx : a == 1 ? (c / G->nx) % G->ny : c / G->sxy; if (ia + 1 >= nn[a]) continue;
        int q = c + off[a]; if (G->sol[c] || G->sol[q]) continue;
        float k = fmaxf(K[c], K[q]); if (k <= 0) continue;
        /* 흐름에 수직일수록 (흐름 방향 축이면 0) */
        double u2 = 0, ua = 0.5 * (G->u[a][c] + G->u[a][q]); for (int b = 0; b < D; b++) { double v = 0.5 * (G->u[b][c] + G->u[b][q]); u2 += v * v; }
        double w = u2 > 1e-12 ? 1 - ua * ua / u2 : 0; if (w <= 0) continue;
        int hi = d[c] >= d[q] ? c : q, lo = hi == c ? q : c; float diff = d[hi] - d[lo]; if (diff <= 0) continue;
        float f = (float)(beta * k * w * 0.25) * diff; if (f > 0.15f * d[lo]) f = 0.15f * d[lo];   /* 옅은 칸을 한 번에 너무 비우지 않게 */
        dd[hi] += f; dd[lo] -= f;
    }
    for (int c = 0; c < n; c++) { d[c] += dd[c]; if (d[c] < 0) d[c] = 0; }
}
/* 구역 바람 → 기체: 구역 안 칸의 흐름을 바람 빠르기 쪽으로 (바람 방향 성분만 · 더 빠르면 그대로) · 통과 false = 몸 (막힌 칸) 뒤는 바람 그늘
 *   그늘은 바람이 들어오는 쪽 판부터 한 판씩 (가장 큰 방향 축) 앞 판의 그늘을 옮겨 받음 (선형 보간 · 한 칸마다 2 % 씩 풀림) */
static float *rwSh; static int rwShN;
static void gWind(GasX *G, double dt) {
    int D = G->g.dim; double h = G->g.cs; int N[3] = {G->nx, G->ny, D == 3 ? G->nz : 1};
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k]; if (r->dim != D) continue;
        int lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0}, empty = 0;
        for (int a = 0; a < D; a++) { lo[a] = (int)ceil((r->lo[a] - G->g.lo[a]) / h - 0.5); hi[a] = (int)floor((r->hi[a] - G->g.lo[a]) / h - 0.5); if (lo[a] < 0) lo[a] = 0; if (hi[a] > N[a] - 1) hi[a] = N[a] - 1; if (lo[a] > hi[a]) empty = 1; }
        if (empty) continue;
        double W = r->w * (D == 2 ? 100 : 1), kk = 1 - exp(-4 * dt);
        int m = 0; for (int a = 1; a < D; a++) if (fabs(r->d[a]) > fabs(r->d[m])) m = a;
        int a1 = m == 0 ? 1 : 0, a2 = m == 2 ? 1 : 2, s = r->d[m] >= 0 ? 1 : -1; double dm = fabs(r->d[m]), o1 = -r->d[a1] / dm, o2 = a2 < D ? -r->d[a2] / dm : 0;
        if (!r->pass && rwShN < G->n) { free(rwSh); rwSh = jb_alloc(sizeof(float) * G->n); rwShN = G->n; }
        for (int t = 0; t <= hi[m] - lo[m]; t++) {
            int im = s > 0 ? lo[m] + t : hi[m] - t;
            for (int ia = lo[a1]; ia <= hi[a1]; ia++) for (int ib = lo[a2]; ib <= hi[a2]; ib++) {
                int id[3]; id[m] = im; id[a1] = ia; id[a2] = ib; int c = gI(G, id[0], id[1], id[2]);
                if (G->sol[c]) { if (!r->pass) rwSh[c] = 1; continue; }
                float sv = 0;
                if (!r->pass && t > 0) {   /* 앞 판 (바람이 오는 쪽) 의 그늘 */
                    double x = ia + o1, y = ib + o2; int x0 = (int)floor(x), y0 = (int)floor(y); double fx = x - x0, fy = y - y0; float acc = 0;
                    for (int q = 0; q < 4; q++) {
                        int xi = x0 + (q & 1), yi = y0 + (q >> 1); double w = ((q & 1) ? fx : 1 - fx) * ((q >> 1) ? fy : 1 - fy); if (w <= 0) continue;
                        if (xi < lo[a1] || xi > hi[a1] || yi < lo[a2] || yi > hi[a2]) continue;
                        int jd[3]; jd[m] = im - s; jd[a1] = xi; jd[a2] = yi; acc += (float)w * rwSh[gI(G, jd[0], jd[1], jd[2])];
                    }
                    sv = acc * 0.98f;
                }
                if (!r->pass) rwSh[c] = sv;
                double vr = W - (G->u[0][c] * r->d[0] + G->u[1][c] * r->d[1] + (D == 3 ? G->u[2][c] * r->d[2] : 0)); if (vr <= 0) continue;
                double e = vr * kk * (1 - sv); for (int a = 0; a < D; a++) G->u[a][c] += (float)(r->d[a] * e);
            }
        }
    }
}
static void gasSub(GasX *G, double dt, Obj **B, int nb) {
    int D = G->g.dim, n = G->n; double h = G->g.cs;
    if (D == 2) gBodies2(G, dt); else gBodies3(G, B, nb, dt);
    gNbr(G);
    if (G->exOn) { float k = (float)exp(-dt / 0.12); int on = 0; for (int c = 0; c < n; c++) { G->ex[c] *= k; if (G->ex[c] < 1e-3f) G->ex[c] = 0; else on = 1; } G->exOn = on; }
    if (G->emit) { double r = 2.0; gSplat(G, G->ep, r, G->eamt * dt, G->eheat * dt * 4, G->ev, 0);
        /* 갓 나온 기체 표시 (분출 줄기 · gJet) — 방출점 둘레 = 1 */
        double q[3]; gCell(G, G->ep, q); int D = G->g.dim, lo[3], hi[3];
        for (int a = 0; a < 3; a++) { if (a >= D) { lo[a] = hi[a] = 0; continue; } int nn = a == 0 ? G->nx : a == 1 ? G->ny : G->nz; lo[a] = (int)floor(q[a] - r); hi[a] = (int)ceil(q[a] + r); if (lo[a] < 0) lo[a] = 0; if (hi[a] > nn - 1) hi[a] = nn - 1; }
        for (int kz = lo[2]; kz <= hi[2]; kz++) for (int j = lo[1]; j <= hi[1]; j++) for (int i = lo[0]; i <= hi[0]; i++) {
            double dx = i - q[0], dy = j - q[1], dz = D == 3 ? kz - q[2] : 0; if (dx * dx + dy * dy + dz * dz > r * r) continue;
            G->J[gI(G, i, j, kz)] = 1;
        }
    }
    /* 힘: 부력 (밀도 · 열) · 바람 쪽으로 천천히 */
    double gk = D == 2 ? 1500 : 15, wk = 1 - exp(-0.6 * dt);   /* 부력 가속 (밀도 · 열 1 당 · 2D 화소/s² · 3D 세계 단위/s² — 칸 크기와 상관없음) */
    for (int c = 0; c < n; c++) {
        if (G->sol[c]) continue;
        G->u[1][c] += (float)(gk * (G->buoy * fminf(G->g.d[c], 2) + 3.0 * G->g.T[c]) * dt);
        for (int a = 0; a < D; a++) G->u[a][c] += (float)((G->wind[a] - G->u[a][c]) * wk * (G->g.d[c] < 0.02 ? 1 : 0.4));
    }
    if (nRW) { rwPrune(); gWind(G, dt); }   /* 구역 바람 */
    gSwirl(G, dt);
    double vmax = 4 * h / dt; for (int a = 0; a < D; a++) for (int c = 0; c < n; c++) { float v = G->u[a][c]; if (v > vmax) G->u[a][c] = (float)vmax; else if (v < -vmax) G->u[a][c] = (float)-vmax; }
    gProject(G);   /* 압력은 한 번 (힘 뒤) — 옮기기는 발산 없는 속도로 */
    for (int a = 0; a < D; a++) memcpy(G->u0[a], G->u[a], sizeof(float) * n);
    gTrace(G, dt);
    for (int a = 0; a < D; a++) gAdvect(G, G->u[a], G->u0[a], 1, (float)G->wind[a]);
    memcpy(G->d0, G->g.d, sizeof(float) * n); memcpy(G->T0, G->g.T, sizeof(float) * n);
    gAdvectMC(G, G->g.d, G->d0, dt, G->cm, G->dv); gAdvect(G, G->g.T, G->T0, 0, 0);
    memcpy(G->J0, G->J, sizeof(float) * n); gAdvect(G, G->J, G->J0, 0, 0);
    { float fj = (float)exp(-dt / 0.7); for (int c = 0; c < n; c++) { G->J[c] *= fj; if (G->J[c] < 1e-3f) G->J[c] = 0; } }   /* 나온 지 오래될수록 (≈ 0.7 초) 둘레 공기와 섞여 보통 기체 */
    gJet(G, dt);   /* 방출점에서 갓 나온 곧은 분출 줄기는 옆으로 덜 섞임 */
    float fd = (float)exp(-G->fade * 2 * dt), fT = (float)exp(-1.2 * dt);
    for (int c = 0; c < n; c++) { G->g.d[c] *= fd; G->g.T[c] *= fT; if (G->g.d[c] < 1e-5f) G->g.d[c] = 0; if (G->g.T[c] < 1e-5f) G->g.T[c] = 0; }
    G->g.dirty = 1;
}
static GasX *gasValid(int k) {   /* 기체 오브젝트가 지워졌거나 같은 id 로 바뀌면 기체도 없앰 */
    GasX *G = GSS[k]; Obj *o = obj_get(G->g.id);
    if (o && o == G->g.o && !o->dead && o->gas == &G->g) return G;
    gasFree(G); GSS[k] = GSS[--nGSS]; return NULL;
}
static double gasAcc2, gasAcc3;
static void gasStep(int dim, Obj **B, int nb, double dt) {   /* 1/60 초씩 · 한 프레임 ≤ 3 (느리면 기체만 느려짐) */
    for (int k = nGSS - 1; k >= 0; k--) gasValid(k);
    int any = 0; for (int k = 0; k < nGSS; k++) if (GSS[k]->g.dim == dim) any = 1; if (!any) return;
    double *acc = dim == 2 ? &gasAcc2 : &gasAcc3, H = 1.0 / 60;
    *acc += dt; int sub = (int)floor(*acc / H + 1e-9); if (sub > 3) { sub = 3; *acc = 3 * H; } *acc -= sub * H;
    static int st = -1; static double tS, t0; static int nS; if (st < 0) st = getenv("JDH_SFK_STATS") != NULL; double a0 = st ? perf_now() : 0;
    for (int s = 0; s < sub; s++) for (int k = 0; k < nGSS; k++) if (GSS[k]->g.dim == dim) gasSub(GSS[k], H, B, nb);
    if (st && sub) { tS += perf_now() - a0; nS += sub; if (!t0) t0 = a0; if (a0 - t0 > 2000) { fprintf(stderr, "[sfk] 칸 %d · 걸음 %.2f ms × %.0f/s\n", GSS[0]->n, tS / nS, nS * 1000 / (a0 - t0)); tS = 0; nS = 0; t0 = a0; } }   /* JDH_SFK_STATS=1 */
    if (sub) redraw();
}
static double gasLast2;
static void gasStep2(void) {   /* 2D: 그리기 틱마다 (gfx_tick_loop) */
    int any = 0; for (int k = 0; k < nGSS; k++) if (GSS[k]->g.dim == 2) any = 1;
    double now = perf_now(); if (!any) { gasLast2 = now; return; }
    double dt = (now - gasLast2) / 1000; gasLast2 = now; if (dt > 0.05) dt = 0.05; if (dt <= 0) return;
    gasStep(2, NULL, 0, dt);
}
static void gasMake(Node *c, const char *in, const double *p, const double *sz, const char *color, int D) {
    double cs = D == 2 ? SFK_CS2 : SFK_CS3; int N[3] = {1, 1, 1}; long tot = 1;
    for (int a = 0; a < D; a++) { N[a] = (int)ceil(sz[a] / cs - 1e-9); if (N[a] < 2) N[a] = 2; tot *= N[a]; }
    long lim = D == 2 ? SFK_MAX2 : SFK_MAX3;
    if (tot > lim) RT(c->args.v[1], "칸이 너무 많습니다 (%ld 칸 · 한도 %ld) — 상자를 줄이거나 sf.setCell 로 칸을 키우십시오", tot, lim);
    GasX *G = gasOf(in);
    if (G) { gasFree(G); for (int k = 0; k < nGSS; k++) if (GSS[k] == G) { GSS[k] = GSS[--nGSS]; break; } }
    G = jb_calloc(sizeof(GasX)); G->g.id = in; G->g.dim = D; G->g.cs = cs; G->g.opac = 1.5; G->buoy = 0.3; G->fade = 0.15; G->swirl = 0.4; G->push = 1;
    memcpy(G->g.N, N, sizeof N); G->nx = N[0]; G->ny = N[1]; G->nz = N[2]; G->sxy = N[0] * N[1]; G->n = (int)tot;
    for (int a = 0; a < 3; a++) { G->ext[a] = a < D ? N[a] * cs : 0; G->g.lo[a] = a < D ? p[a] - G->ext[a] / 2 : 0; }
    snprintf(G->g.color, sizeof G->g.color, "%s", color);
    size_t fb = sizeof(float) * tot;
    G->g.d = jb_calloc(fb); G->g.T = jb_calloc(fb); G->d0 = jb_calloc(fb); G->T0 = jb_calloc(fb); G->p = jb_calloc(fb); G->dv = jb_calloc(fb); G->cm = jb_calloc(fb); G->ex = jb_calloc(fb); G->J = jb_calloc(fb); G->J0 = jb_calloc(fb); G->sol = jb_calloc(tot); G->g.sol = G->sol; G->out = jb_calloc(tot); G->nb = jb_calloc(tot); G->nc = jb_calloc(tot);
    for (int a = 0; a < 3; a++) { G->u[a] = jb_calloc(fb); G->u0[a] = jb_calloc(fb); G->cv[a] = jb_calloc(fb); G->sv[a] = jb_calloc(fb); }
    GSS = jb_realloc(GSS, sizeof(GasX *) * (nGSS + 1)); GSS[nGSS++] = G;
    Obj *o;
    if (D == 3) {
        Model3 *md = jb_calloc(sizeof(Model3)); md->name = "gas"; md->np = 1; md->p = jb_calloc(sizeof(Part3));
        double one[3] = {1, 1, 1}; o = modelPut(in, md, p, one, color, c);
        if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
    } else {
        Obj *old = obj_get(in);
        o = obj_new(in, OK_NONE); o->pos[0] = p[0]; o->pos[1] = p[1]; o->scale[0] = G->ext[0]; o->scale[1] = G->ext[1]; strcpy(o->color, color);
        keepRel(old, o); obj_set(o); if (!old) born(o, c);
        if (!gasLast2) gasLast2 = perf_now();
    }
    o->gas = &G->g; G->g.o = o; redraw();
}
static int sfkCall(Node *c, Env *env, const char *n) {
    if (ARCADE && (IS("setWind") || IS("setPush"))) return arcSkip(c, n);   /* 바람 · 몸을 미는 힘만 정하는 명령 */
    needObj(c); int D = gfx_oje() ? 3 : 2;
    if (IS("setGas")) {
        double p[3] = {0, 0, 0}, sz[3] = {0, 0, 0};
        if (D == 3) { mat13(c->args.v[0], env, p); mat13(c->args.v[1], env, sz); } else { mat12(c->args.v[0], env, p); mat12(c->args.v[1], env, sz); }
        for (int a = 0; a < D; a++) if (!(sz[a] > 0)) RT(c->args.v[1], "크기는 0 보다 큽니다");
        const char *in = jb_in(idArg(c, 2, env)); if (!*in) RT(c->args.v[2], "id 가 비어 있습니다");
        char color[8]; colorArg(c->args.v[3], env, color);
        gasMake(c, in, p, sz, color, D); return S_OK;
    }
    if (IS("setCell")) {
        double s = numArg(c->args.v[0], env);
        if (D == 2) { if (!(s >= 2 && s <= 64)) RT(c->args.v[0], "2D 칸 크기는 2 ~ 64 (화소) 입니다 (받은 값: %g)", s); SFK_CS2 = s; }
        else { if (!(s >= 0.02 && s <= 4)) RT(c->args.v[0], "3D 칸 크기는 0.02 ~ 4 입니다 (받은 값: %g)", s); SFK_CS3 = s; }
        return S_OK;
    }
    if (IS("setWind") && c->args.n == 6) {   /* 구역 바람 */
        double p1[3] = {0, 0, 0}, p2[3] = {0, 0, 0}, d[3] = {0, 0, 0};
        if (D == 3) { mat13(c->args.v[0], env, p1); mat13(c->args.v[1], env, p2); mat13(c->args.v[2], env, d); } else { mat12(c->args.v[0], env, p1); mat12(c->args.v[1], env, p2); mat12(c->args.v[2], env, d); }
        double L = sqrt(dot3g(d, d)), q = numArg(c->args.v[3], env), ms = numArg(c->args.v[4], env); int pass = evn(c->args.v[5], env) != 0;
        if (!(L > 1e-9) || !isfinite(L)) RT(c->args.v[2], "방향이 0 입니다 (바람이 부는 쪽 벡터)");
        if (!(q >= 0 && q <= 100000)) RT(c->args.v[3], "강도는 0 ~ 100000 (바람의 압력 · 1 넓이에 강도만큼의 힘) 입니다 (받은 값: %g)", q);
        if (!(ms >= 0 && ms <= 86400000)) RT(c->args.v[4], "지속은 0 ~ 86400000 ms 입니다 (0 = 영원히) (받은 값: %g)", ms);
        rwPrune(); if (q <= 0) return S_OK;
        if (nRW == RW_MAX) { memmove(RW, RW + 1, sizeof(RWind) * (RW_MAX - 1)); nRW--; }   /* 가득 차면 가장 먼저 만든 것을 지움 */
        RWind *r = &RW[nRW++]; memset(r, 0, sizeof *r); r->dim = D; r->q = q; r->w = sqrt(2 * q / 1.2); r->pass = pass; r->until = ms > 0 ? perf_now() + ms : 0;
        for (int a = 0; a < D; a++) { r->lo[a] = fmin(p1[a], p2[a]); r->hi[a] = fmax(p1[a], p2[a]); r->d[a] = d[a] / L; }
        if (D == 3 && !boxOn) { boxOn = 1; boxLast = perf_now(); }
        if (D == 2) physStart();
        return S_OK;
    }
    const char *in = jb_in(idArg(c, 0, env)); GasX *G = gasOf(in);
    if (!G) RT(c->args.v[0], "기체 '%s' 이(가) 없습니다 (sf.setGas 로 먼저 만드십시오)", in);
    if (G->g.dim != D) RT(c->args.v[0], "기체 '%s' 은(는) %dD 장면에서 만들었습니다", in, G->g.dim);
    if (IS("emit")) {
        if (D == 3) { mat13(c->args.v[1], env, G->ep); mat13(c->args.v[2], env, G->ev); } else { mat12(c->args.v[1], env, G->ep); mat12(c->args.v[2], env, G->ev); G->ep[2] = G->ev[2] = 0; }
        double a = numArg(c->args.v[3], env), t = numArg(c->args.v[4], env);
        if (!(a >= 0 && a <= 100)) RT(c->args.v[3], "양은 0 ~ 100 (초당 밀도) 입니다 (받은 값: %g)", a);
        if (!(t >= 0 && t <= 1)) RT(c->args.v[4], "열은 0 ~ 1 입니다 (0 = 찬 연기 · 1 = 불꽃) (받은 값: %g)", t);
        G->eamt = a; G->eheat = t; G->emit = 1; return S_OK;
    }
    if (IS("stopEmit")) { G->emit = 0; return S_OK; }
    if (IS("puff")) {
        double p[3] = {0, 0, 0}; if (D == 3) mat13(c->args.v[1], env, p); else mat12(c->args.v[1], env, p);
        double a = numArg(c->args.v[2], env), pw = numArg(c->args.v[3], env);
        if (!(a >= 0 && a <= 100)) RT(c->args.v[2], "양은 0 ~ 100 입니다 (받은 값: %g)", a);
        if (!(pw >= 0 && pw <= 1000)) RT(c->args.v[3], "힘은 0 ~ 1000 (가운데에서 밖으로 · 세계 단위 /초 · 2D 는 화소 /초 ÷ 10) 입니다 (받은 값: %g)", pw);
        double r = 3, sp = pw * (D == 2 ? 10 : 1); gSplat(G, p, r, a, pw > 0 ? 0.6 : 0, NULL, 0);
        if (sp > 0) {   /* 팽창 (발산) 으로 — 압력을 풀면 상자 전체에 밖으로 흐름이 생김 (반지름 끝에서 속도 ≈ 힘 · 0.15 초쯤) · 그냥 바깥 속도를 주면 압력이 지워 버림 */
            double q[3]; gCell(G, p, q); double e0 = (D == 2 ? 2 : 3) * sp / (r * G->g.cs);
            for (int kz = 0; kz < G->nz; kz++) for (int j = 0; j < G->ny; j++) for (int i = 0; i < G->nx; i++) {
                double dx = i - q[0], dy = j - q[1], dz = D == 3 ? kz - q[2] : 0, r2 = dx * dx + dy * dy + dz * dz; if (r2 > r * r) continue;
                G->ex[gI(G, i, j, kz)] += (float)e0;
            }
            G->exOn = 1;
            gBlast(G, p, r * G->g.cs, sp);
        }
        G->g.dirty = 1; redraw(); return S_OK;
    }
    if (IS("setGasFlow")) {
        double b = numArg(c->args.v[1], env), f = numArg(c->args.v[2], env), s = numArg(c->args.v[3], env);
        if (!(b >= -1 && b <= 1)) RT(c->args.v[1], "부력은 -1 ~ 1 입니다 (음수 = 가라앉음) (받은 값: %g)", b);
        if (!(f >= 0 && f <= 1)) RT(c->args.v[2], "사라짐은 0 ~ 1 입니다 (0 = 그대로 남음) (받은 값: %g)", f);
        if (!(s >= 0 && s <= 1)) RT(c->args.v[3], "소용돌이는 0 ~ 1 입니다 (받은 값: %g)", s);
        G->buoy = b; G->fade = f; G->swirl = s; return S_OK;
    }
    if (IS("setWind")) { double w[3] = {0, 0, 0}; if (D == 3) mat13(c->args.v[1], env, w); else mat12(c->args.v[1], env, w); memcpy(G->wind, w, sizeof w); return S_OK; }
    if (IS("setHotColor")) { char col[8]; colorArg(c->args.v[1], env, col); memcpy(G->g.hot, col, 8); G->g.hasHot = 1; G->g.dirty = 1; return S_OK; }
    if (IS("setPush")) { double k = numArg(c->args.v[1], env); if (!(k >= 0 && k <= 10)) RT(c->args.v[1], "미는 힘은 0 ~ 10 입니다 (0 = 몸을 밀지 않음) (받은 값: %g)", k); G->push = k; return S_OK; }
    if (IS("setOpacity")) { double k = numArg(c->args.v[1], env); if (!(k >= 0 && k <= 10)) RT(c->args.v[1], "짙기는 0 ~ 10 입니다 (받은 값: %g)", k); G->g.opac = k; G->g.dirty = 1; return S_OK; }
    RT(c, "SteamFunk 에 '%s' 명령어가 없습니다", c->name); return S_OK;
}
Value sfk_query(Node *e, Env *env) {   /* sf.density("id", 자리) · sf.total("id") */
    char *id = strArg(e->args.v[0], env); GasX *G = gasOf(jb_in(id)); free(id);
    if (!G) return v_num(0);
    if (!strcmp(e->name, "total")) { double s = 0; for (int c = 0; c < G->n; c++) s += G->g.d[c]; return v_num(s * pow(G->g.cs, G->g.dim) / (G->g.dim == 2 ? 10000 : 1)); }
    double p[3] = {0, 0, 0}, q[3] = {0, 0, 0}; if (G->g.dim == 3) mat13(e->args.v[1], env, p); else mat12(e->args.v[1], env, p);
    gCell(G, p, q); return v_num(gSample(G, G->g.d, q[0], q[1], q[2], 0));
}
/* ---- 붙은 상자 묶기 (타일맵처럼 · 물리만) — 움직이지 않는 축 정렬 상자 중 머티리얼이 같고 면이 딱 붙은 것을 큰 상자 하나로 셈
 *   짝 검사가 줄고 (n² → 몇 개) 이음매에 걸리지 않음 (타일 사이 모서리에 미끄러지던 몸이 턱 걸리던 것) · 부딪힌 상대 (collidedObj) 는 가장 가까운 원래 타일로 돌려 줌
 *   하나짜리 묶음은 원래 오브젝트 그대로 (차례 · 결과가 예전과 같음) · JDH_NO_COL_MERGE=1 = 끔 (시험용) */
/* 3D (jook): 묶은 몸 목록 — 원래 몸 (묶이지 않은 것 · 하나짜리) 은 원래 차례 · 묶인 것은 큰 상자 하나 (가짜 오브젝트) 로 끝에 */
static Obj **JMO; static Obj *JMS; static M3 *JMM; static int nJMS; static MGrp *JMG; static unsigned long long JMSig = 1;
static int jookMerged(Obj **B, int nb, Obj ***out) {
    static int off = -1; if (off < 0) off = getenv("JDH_NO_COL_MERGE") != NULL;
    int ns = 0; unsigned long long sig = 1469598103934665603ULL;
    char *st = jb_calloc(nb ? nb : 1);
    for (int i = 0; i < nb; i++) {
        M3 *m = B[i]->m3; if (off || m->body != 1 || m->gpar || m->btrig || m->bkin || bodyInvM(B[i]) != 0 || B[i]->soft || (m->brot && (m->rot[0] != 0 || m->rot[1] != 0 || m->rot[2] != 0))) continue;
        st[i] = 1; ns++; double c[3]; bodyC(B[i], c);
        double v[8] = {c[0], c[1], c[2], m->bsize[0], m->bsize[1], m->bsize[2], m->be, m->bfricSet ? m->bfric : -1};
        sig ^= (unsigned long long)(uintptr_t)B[i]; sig *= 1099511628211ULL; for (int q = 0; q < 8; q++) { unsigned long long u; memcpy(&u, &v[q], 8); sig ^= u; sig *= 1099511628211ULL; }
    }
    if (ns < 2) { free(st); *out = B; return nb; }
    if (sig != JMSig) {   /* 바뀌었을 때만 다시 묶음 */
        JMSig = sig; for (int g = 0; g < nJMS; g++) free(JMG[g].mem); free(JMG); free(JMS); free(JMM);
        MGrp *G = jb_calloc(sizeof(MGrp) * ns); int n = 0;
        for (int i = 0; i < nb; i++) if (st[i]) { M3 *m = B[i]->m3; double c[3]; bodyC(B[i], c); for (int q = 0; q < 3; q++) { G[n].lo[q] = c[q] - m->bsize[q] / 2; G[n].hi[q] = c[q] + m->bsize[q] / 2; } G[n].key = mgKey(m->be, m->bfricSet ? m->bfric : -1, m->bfricSet); if (G[n].key < 0) G[n].key = 1000 + i; G[n].mem = jb_alloc(sizeof(int)); G[n].mem[0] = i; G[n].nm = 1; n++; }
        nJMS = mgMerge(G, n, 3); JMG = G; JMS = jb_calloc(sizeof(Obj) * nJMS); JMM = jb_calloc(sizeof(M3) * nJMS);
        for (int g = 0; g < nJMS; g++) {
            if (G[g].nm < 2) continue; Obj *f = B[G[g].mem[0]]; JMS[g] = *f; JMS[g].hits = NULL; JMM[g] = *f->m3; JMS[g].m3 = &JMM[g];
            char nm[32]; snprintf(nm, sizeof nm, "\x01jm%d", g); JMS[g].id = jb_in(nm);
            for (int q = 0; q < 3; q++) { JMM[g].bsize[q] = G[g].hi[q] - G[g].lo[q]; JMM[g].boff[q] = 0; JMM[g].rot[q] = 0; JMM[g].bvel[q] = 0; }
            JMS[g].pos[0] = (G[g].lo[0] + G[g].hi[0]) / 2; JMS[g].pos[1] = (G[g].lo[1] + G[g].hi[1]) / 2; JMM[g].z = (G[g].lo[2] + G[g].hi[2]) / 2; JMM[g].banch = 1;
        }
    }
    JMO = jb_realloc(JMO, sizeof(Obj *) * (nb + nJMS)); int k = 0;
    char *grouped = jb_calloc(nb ? nb : 1); for (int g = 0; g < nJMS; g++) if (JMG[g].nm >= 2) for (int q = 0; q < JMG[g].nm; q++) if (JMG[g].mem[q] < nb) grouped[JMG[g].mem[q]] = 1;
    for (int i = 0; i < nb; i++) if (!grouped[i]) JMO[k++] = B[i];
    for (int g = 0; g < nJMS; g++) if (JMG[g].nm >= 2) JMO[k++] = &JMS[g];
    free(grouped); free(st); *out = JMO; return k;
}
static void jookUnmerge(Obj **B, int nb) {   /* 큰 상자와 부딪힌 몸: 상대를 가장 가까운 원래 상자로 */
    for (int i = 0; i < nb; i++) {   /* collidedObjId 목록: 합친 상자 → 접점에 가장 가까운 원래 상자 (그 상자에도 이 몸을) */
        Obj *o = B[i]; Hits *H = o->hits; if (o->m3->bcolN != boxN || !H || H->n != boxN) continue;
        for (int q = H->k - 1; q >= 0; q--) {
            if (H->h[q].id[0] != '\x01') continue; int g = atoi(H->h[q].id + 3); double w[3] = {o->pos[0] + H->h[q].p[0], o->pos[1] + H->h[q].p[1], o->m3->z + H->h[q].p[2]}, best = 1e300; Obj *bo = NULL;
            hitDel(H, q); if (g < 0 || g >= nJMS) continue;
            for (int r = 0; r < JMG[g].nm; r++) {
                int j = JMG[g].mem[r]; if (j >= nb) continue; Obj *t = B[j]; double tc[3], d2 = 0; bodyC(t, tc);
                for (int a = 0; a < 3; a++) { double e = fabs(w[a] - tc[a]) - t->m3->bsize[a] / 2; if (e > 0) d2 += e * e; }
                if (d2 < best) { best = d2; bo = t; }
            }
            if (bo) hitPair3(o, bo, w);
        }
    }
    for (int i = 0; i < nb; i++) {
        M3 *m = B[i]->m3; if (m->bcolN != boxN || !m->bcolWith || m->bcolWith[0] != '\x01') continue;
        int g = atoi(m->bcolWith + 3); if (g < 0 || g >= nJMS) continue;
        double c[3], best = 1e300; Obj *bo = NULL; bodyC(B[i], c);
        for (int q = 0; q < JMG[g].nm; q++) {
            int j = JMG[g].mem[q]; if (j >= nb) continue; Obj *t = B[j]; double tc[3], d2 = 0; bodyC(t, tc);
            for (int a = 0; a < 3; a++) { double h = t->m3->bsize[a] / 2, e = fabs(c[a] - tc[a]) - h; if (e > 0) d2 += e * e; }
            if (d2 < best) { best = d2; bo = t; }
        }
        if (bo) { m->bcolWith = bo->id; bo->m3->bcolN = boxN; bo->m3->bcolWith = B[i]->id; }
    }
}
static int segBox(const double *a, const double *b, const double *c, const double *hf) {   /* 선분 a → b 가 축 상자 (가운데 c · 반 크기 hf) 를 지남 (끝 2% 는 뺌) */
    double t0 = 0.0, t1 = 0.98;
    for (int k = 0; k < 3; k++) { double d = b[k] - a[k], lo = c[k] - hf[k], hi = c[k] + hf[k];
        if (fabs(d) < 1e-12) { if (a[k] < lo || a[k] > hi) return 0; continue; }
        double u = (lo - a[k]) / d, v = (hi - a[k]) / d; if (u > v) { double t = u; u = v; v = t; } if (u > t0) t0 = u; if (v < t1) t1 = v; if (t0 > t1) return 0; }
    return t0 > 1e-6;   /* 눈이 상자 안이면 가리지 않은 것으로 */
}
static void jookHidden(Obj **B, int nb) {   /* jook.setOccludedStatic: 눈 → 몸 가운데 · 윗면이 둘 다 정적 상자 (벽) 나 지형에 막히면 가린 몸 (프레임마다 한 번) */
    static double (*SB)[6]; static int capS; int ns = 0;
    for (int i = 0; i < nb; i++) { Obj *o = B[i]; if (o->m3->body != 1 || bodyInvM(o) != 0 || o->m3->btrig) continue; if (ns == capS) { capS = capS ? capS * 2 : 32; SB = jb_realloc(SB, sizeof *SB * capS); } rwBodyBox(o, SB[ns], SB[ns] + 3); ns++; }
    for (int i = 0; i < nb; i++) {
        Obj *o = B[i]; M3 *m = o->m3; m->bhid = 0; if (bodyInvM(o) == 0 || m->btrig || m->gpar) continue;
        double c[3], hf[3]; rwBodyBox(o, c, hf); double tp[3] = {c[0], c[1] + hf[1], c[2]}; const double *P2[2] = {c, tp}; int hid = 1;
        for (int q = 0; q < 2 && hid; q++) {
            int blk = 0; for (int s = 0; s < ns && !blk; s++) blk = segBox(CAM3.eye, P2[q], SB[s], SB[s] + 3);
            int inC = nCAVES && (cave_in(CAM3.eye[0], CAM3.eye[1], CAM3.eye[2]) || cave_in(P2[q][0], P2[q][1], P2[q][2]));   /* 동굴 안: 지형 높이 대신 동굴 바위로 */
            for (int t = 0; t < nTERS && !blk && !inC; t++) { Terra *T = TERS[t]; if (T->o && !T->o->dead && live(T->o)) blk = ter_occluded(T, CAM3.eye, P2[q]); }
            if (!blk && inC) blk = cave_blocked(CAM3.eye, P2[q]);
            hid = blk;
        }
        m->bhid = (char)hid;
    }
}
static void seaForces(Obj **B, int nb, double h);
/* 부딪힐 수 있는 짝 찾기: 둘레 상자 (여유를 둠) 를 가로로 훑어 겹치는 것만 · 전에는 몸 n 개에 n² / 2 짝을 걸음마다 봄 */
typedef struct { int a, b; } JPr; typedef struct { double lo[3], hi[3], c[3], mg; } JBx; typedef struct { double x; int i; } JSx;
static JPr *JPR; static int capJPR; static JBx *JBX; static int capJBX;
static int jsxCmp(const void *a, const void *b) { double x = ((const JSx *)a)->x, y = ((const JSx *)b)->x; if (x != y) return x < y ? -1 : 1; return ((const JSx *)a)->i - ((const JSx *)b)->i; }
static int jpMoved(Obj *o, int i) { double c[3]; bodyC(o, c); const JBx *B = &JBX[i]; for (int q = 0; q < 3; q++) if (!(fabs(c[q] - B->c[q]) <= B->mg)) return 1; return 0; }
static int jpHit(const JBx *a, const JBx *b) { return a->lo[0] <= b->hi[0] && b->lo[0] <= a->hi[0] && a->lo[2] <= b->hi[2] && b->lo[2] <= a->hi[2] && a->lo[1] <= b->hi[1] && b->lo[1] <= a->hi[1]; }
static int jpFind(Obj **P, int np, const char *fix) {   /* 짝의 수 (JPR · 작은 번호부터) · -1 = 전부 훑는 편이 나음 */
    static int off = -1; if (off < 0) off = getenv("JDH_NO_JOOK_GRID") != NULL;
    if (off || np < 24) return -1;
    static JSx *D, *F; static JPr *T; static int *cnt, *big; static int capN, capT; int nD = 0, nF = 0, nB = 0, n = 0; double wsum = 0; int wn = 0;
    if (np > capJBX) { capJBX = np + np / 2; JBX = jb_realloc(JBX, sizeof(JBx) * capJBX); }
    if (np + 1 > capN) { capN = np + np / 2 + 1; D = jb_realloc(D, sizeof(JSx) * capN); F = jb_realloc(F, sizeof(JSx) * capN); cnt = jb_realloc(cnt, sizeof(int) * capN); big = jb_realloc(big, sizeof(int) * capN); }
    for (int i = 0; i < np; i++) {
        if (fix[i] == 2) continue; M3 *m = P[i]->m3; JBx *B = &JBX[i]; double e[3]; bodyC(P[i], B->c);
        if (m->body == 2) e[0] = e[1] = e[2] = m->brad;
        else if (m->brot) { double R[9]; rotMat(m->rot, R); for (int q = 0; q < 3; q++) e[q] = (fabs(R[q * 3] * m->bsize[0]) + fabs(R[q * 3 + 1] * m->bsize[1]) + fabs(R[q * 3 + 2] * m->bsize[2])) / 2; }
        else for (int q = 0; q < 3; q++) e[q] = fabs(m->bsize[q]) / 2;
        B->mg = fix[i] ? 1e-6 : fmin(e[0], fmin(e[1], e[2])) * 0.3 + 1e-4;
        for (int q = 0; q < 3; q++) { double r = e[q] + B->mg + 1e-6 * (1 + fabs(B->c[q])); B->lo[q] = B->c[q] - r; B->hi[q] = B->c[q] + r; if (!(B->hi[q] - B->lo[q] < 1e30)) return -1; }
        if (fix[i]) { wsum += B->hi[0] - B->lo[0]; wn++; }
    }
    double wide = wn ? wsum / wn * 4 : 0, wmax = 0;   /* 유난히 넓은 붙박이 (바닥 등) 는 따로 — 나머지는 가로 자리로 바로 찾음 */
    for (int i = 0; i < np; i++) { if (fix[i] == 2) continue; const JBx *B = &JBX[i]; double w = B->hi[0] - B->lo[0];
        if (!fix[i]) { D[nD].x = B->lo[0]; D[nD++].i = i; } else if (w > wide) big[nB++] = i; else { if (w > wmax) wmax = w; F[nF].x = B->lo[0]; F[nF++].i = i; } }
    if (!nD) return 0;
    qsort(D, nD, sizeof(JSx), jsxCmp); if (nF) qsort(F, nF, sizeof(JSx), jsxCmp);
#define JPADD(x_, y_) do { int a_ = (x_), b_ = (y_); if (n == capT) { capT = capT ? capT * 2 : 512; T = jb_realloc(T, sizeof(JPr) * capT); } T[n].a = a_ < b_ ? a_ : b_; T[n++].b = a_ < b_ ? b_ : a_; } while (0)
    int f0 = 0;
    for (int k = 0; k < nD; k++) {
        int i = D[k].i; const JBx *B = &JBX[i];
        for (int q = k + 1; q < nD && D[q].x <= B->hi[0]; q++) if (jpHit(B, &JBX[D[q].i])) JPADD(i, D[q].i);
        for (int q = 0; q < nB; q++) if (jpHit(B, &JBX[big[q]])) JPADD(i, big[q]);
        while (f0 < nF && F[f0].x < B->lo[0] - wmax) f0++;
        for (int q = f0; q < nF && F[q].x <= B->hi[0]; q++) if (jpHit(B, &JBX[F[q].i])) JPADD(i, F[q].i);
    }
#undef JPADD
    if (n > capJPR) { capJPR = n + n / 2; JPR = jb_realloc(JPR, sizeof(JPr) * capJPR); }
    memset(cnt, 0, sizeof(int) * (np + 1)); for (int k = 0; k < n; k++) cnt[T[k].a + 1]++; for (int i = 0; i < np; i++) cnt[i + 1] += cnt[i];
    for (int k = 0; k < n; k++) JPR[cnt[T[k].a]++] = T[k];
    for (int k = 1; k < n; k++) { JPr x = JPR[k]; int q = k - 1; while (q >= 0 && JPR[q].a == x.a && JPR[q].b > x.b) { JPR[q + 1] = JPR[q]; q--; } JPR[q + 1] = x; }
    return n;
}
static void boxStep(void) {
    if (!boxOn) return;
    double now = perf_now(), dt = (now - boxLast) / 1000, rdt = dt; boxLast = now; if (dt > 0.05) dt = 0.05; if (dt <= 0) return;
    Obj **B = NULL; int nb = 0, cap = 0; static Obj **GS; static int nGS, capGS; nGS = 0;
    static BCt *CT; static int capC; static Obj **PL; static int nPL, capPL; nPL = 0;
    static Obj **BC; static int nBC, capBC; static unsigned bcGen;   /* 몸이 있는 오브젝트 목록 — 오브젝트 · 명령이 그대로면 다시 훑지 않음 */
    if (bcGen != OBJ_GEN) { nBC = 0; FOR_OBJ(o) if (o->kind == OK_M3D && o->m3 && o->m3->body) { if (nBC == capBC) { capBC = capBC ? capBC * 2 : 64; BC = jb_realloc(BC, sizeof(Obj *) * capBC); } BC[nBC++] = o; } bcGen = OBJ_GEN; }
    for (int bi = 0; bi < nBC; bi++) { Obj *o = BC[bi]; if (o->dead || !o->m3 || !o->m3->body || !live(o)) continue;
        if (o->m3->body == 4) { if (o->m3->poly) { if (nPL == capPL) { capPL = capPL ? capPL * 2 : 32; PL = jb_realloc(PL, sizeof(Obj *) * capPL); } polyUpd(o); PL[nPL++] = o; } continue; }   /* 폴리곤 몸 (움직이지 않음) */
        if (o->m3->body == 3) { if (!o->m3->gpar && o->m3->grp) { if (nGS == capGS) { capGS = capGS ? capGS * 2 : 8; GS = jb_realloc(GS, sizeof(Obj *) * capGS); } GS[nGS++] = o; } continue; }   /* 묶음 (맨 위만 움직임) */
        if (nb == cap) { cap = cap ? cap * 2 : 32; B = jb_realloc(B, sizeof(Obj *) * cap); } B[nb++] = o;
    }
    for (int i = 0; i < nGS; i++) {   /* 코드가 묶음의 자리 · 돌림을 바꿨을 수 있음 · 회전 물리 켜고 끔 */
        M3 *m = GS[i]->m3; if (m->brot != JOOK_ROT) { m->brot = JOOK_ROT; if (!JOOK_ROT) m->bw[0] = m->bw[1] = m->bw[2] = 0; }
        grpSync(GS[i]);
    }
    for (int i = 0; i < nb; i++) {   /* setAnchorObj: 지난 프레임부터 코드가 옮긴 만큼이 빠르기 (2 보다 크게 뛰면 순간 이동 · 0) */
        M3 *m = B[i]->m3; if (!m->bkin) continue; double c[3]; bodyC(B[i], c);
        if (m->bkv) { double d[3] = {c[0] - m->bkp[0], c[1] - m->bkp[1], c[2] - m->bkp[2]}; int tp = dot3g(d, d) > 4; for (int a = 0; a < 3; a++) m->bvel[a] = tp ? 0 : d[a] / rdt; }
        memcpy(m->bkp, c, sizeof c); m->bkv = 1;
    }
    if (nRW && !ARCADE) { double *gs = nGS ? (grpVelOut(B, nb), grpSnap(B, nb)) : NULL; rwBodies3(B, nb, dt); grpTake(B, nb, gs); }   /* 구역 바람 (sf.setWind 여섯 칸) */
    for (int i = 0; i < nb; i++) {   /* 회전 물리 (jook.enableColRot) 를 켜고 끈 것을 몸마다 맞춤: 켜면 상자가 모델의 돌림을 따름 (붙은 간격도 모델 좌표로) */
        M3 *m = B[i]->m3; if (m->brot == JOOK_ROT) continue;
        double R[9], l[3]; rotMat(m->rot, R);
        if (JOOK_ROT) mvRT(R, m->boff, l); else { mvR(R, m->boff, l); m->bw[0] = m->bw[1] = m->bw[2] = 0; }
        memcpy(m->boff, l, sizeof l); m->brot = JOOK_ROT;
    }
    int wk = wakAny(B, nb), sub = (int)ceil(dt * (wk ? 480 : 240)); if (sub < 1) sub = 1; if (sub > (wk ? 24 : 12)) sub = wk ? 24 : 12; double h = dt / sub; int moved = 0;
    boxN++; if (wk) wakPre(B, nb);
    for (int s = 0; s < sub; s++) {
        for (int i = 0; i < nGS; i++) {   /* 묶음: 중력 (중력을 받는 부분의 질량 몫) · 옮기기 · 돌리기 */
            Obj *g = GS[i]; M3 *m = g->m3; if (bodyInvM(g) == 0) continue;
            m->bvel[1] -= BOX_G * boxGrav * h * m->grp->gf;
            if (m->bvel[0] != 0 || m->bvel[1] != 0 || m->bvel[2] != 0) { double d[3] = {m->bvel[0] * h, m->bvel[1] * h, m->bvel[2] * h}; grpMove(g, d); moved = 1; }
            if (m->brot && (m->bw[0] != 0 || m->bw[1] != 0 || m->bw[2] != 0)) { grpSpin(g, h); moved = 1; }
        }
        for (int i = 0; i < nb; i++) {
            M3 *m = B[i]->m3; if (m->gpar || m->btrig || bodyInvM(B[i]) == 0 || sbOf(B[i])) continue;
            if (m->bgrav) m->bvel[1] -= BOX_G * boxGrav * h;
            if (m->bvel[0] != 0 || m->bvel[1] != 0 || m->bvel[2] != 0) { double d[3] = {m->bvel[0] * h, m->bvel[1] * h, m->bvel[2] * h}; bodyMove(B[i], d); moved = 1; }
            if (m->brot && (m->bw[0] != 0 || m->bw[1] != 0 || m->bw[2] != 0)) { bodySpin(B[i], h); moved = 1; }
        }
        seaForces(B, nb, h);   /* jook.setFloat (바다 · 호수) */
        int nc = 0; Obj **P; int np = jookMerged(B, nb, &P);   /* 붙은 정적 상자는 큰 상자 하나로 */
        if (JOOK_HID && s == 0) jookHidden(B, nb);
        char *fix = jb_alloc(np ? np : 1); for (int i = 0; i < np; i++) fix[i] = P[i]->m3->btrig || sbOf(P[i]) ? 2 : bodyInvM(P[i]) == 0;
        static Obj **TG; static int capTG; if (nGS) { if (np > capTG) { capTG = np; TG = jb_realloc(TG, sizeof(Obj *) * np); } for (int i = 0; i < np; i++) TG[i] = P[i]->m3->gpar ? grpTop(P[i]) : NULL; }
        int nPR = nGS ? -1 : jpFind(P, np, fix), spill = 0, k0 = 0;   /* 가까운 짝만 (차례는 전부 훑을 때와 같음) · 묶음이 있으면 전부 */
        for (int i = 0, j = 0;;) {
            if (nPR >= 0 && !spill) { if (k0 == nPR) break; i = JPR[k0].a; j = JPR[k0].b; k0++; }
            else { if (++j >= np) { if (++i >= np - 1) break; j = i + 1; } if (fix[i] == 2 || fix[j] == 2 || (fix[i] && fix[j])) continue; }
            if (JOOK_HID && !fix[i] && !fix[j] && (P[i]->m3->bhid || P[j]->m3->bhid)) continue;   /* 가려진 몸: 움직이는 몸끼리는 계산 안 함 */
            if (nGS && TG[i] && TG[i] == TG[j]) continue;   /* 같은 묶음의 부분끼리는 부딪히지 않음 */
            if (P[i]->m3->brot || P[j]->m3->brot) { if (nc == capC) { capC = capC ? capC * 2 : 16; CT = jb_realloc(CT, sizeof(BCt) * capC); } if (bodyPrep(&CT[nc], P[i], P[j], h)) nc++; }
            else bodyResolve(P[i], P[j], h);
            if (nPR >= 0 && !spill && (jpMoved(P[i], i) || jpMoved(P[j], j))) spill = 1;   /* 밀려서 여유보다 멀리 감 (드묾) → 남은 짝은 전부 훑음 */
        }
        if (nTERS) for (int i = 0; i < np; i++) {   /* Terra 지형 */
            if (fix[i]) continue;
            for (int t = 0; t < nTERS; t++) {
                Terra *T = TERS[t]; if (!T->o || T->o->dead || !live(T->o)) continue;
                if (nc == capC) { capC = capC ? capC * 2 : 16; CT = jb_realloc(CT, sizeof(BCt) * capC); }
                if (terPrep(&CT[nc], P[i], T, h)) nc++;
            }
        }
        if (nPL) for (int i = 0; i < np; i++) {   /* 폴리곤 몸 */
            if (fix[i]) continue;
            for (int t = 0; t < nPL; t++) {
                if (PL[t]->m3->btrig) continue;
                if (nc == capC) { capC = capC ? capC * 2 : 16; CT = jb_realloc(CT, sizeof(BCt) * capC); }
                if (polyPrep(&CT[nc], P[i], PL[t], h)) nc++;
            }
        }
        free(fix);
        for (int it = 0; it < 12 && nc; it++) for (int k = 0; k < nc; k++) bodySolve(&CT[k]);
        if (P != B) jookUnmerge(B, nb);
        if (wk) { wakSub(B, nb, h); moved = 1; }
        for (int i = 0; i < nb; i++) if (B[i]->m3->gpar && B[i]->m3->bcolN == boxN) { M3 *t = dm(B[i]); t->bcolN = boxN; t->bcolWith = B[i]->m3->bcolWith; if (!t->bfricSet) t->bfric = B[i]->m3->bfricSet ? B[i]->m3->bfric : 0.5; }   /* 묶음도 닿음 (isCollided · collidedObj) */
        for (int i = 0; i < nGS; i++) { M3 *m = GS[i]->m3; if (!m->brot || m->bcolN != boxN) continue; double k = exp(-4 * m->bfric * h); for (int a = 0; a < 3; a++) m->bw[a] *= k; }   /* 묶음의 구름 저항 (닿은 부분의 마찰) */
        for (int i = 0; i < nb; i++) {   /* 거의 멈춘 채 닿아 있는 몸: 남은 아주 작은 돌림을 없앰 (천천히 미끄러지며 도는 것 막음) */
            M3 *m = B[i]->m3; if (m->gpar || !m->brot || m->bcolN != boxN) continue;
            if (dot3g(m->bw, m->bw) < 0.02 * 0.02 && dot3g(m->bvel, m->bvel) < 0.03 * 0.03 && 0) m->bw[0] = m->bw[1] = m->bw[2] = 0;
            { double mu = m->bfricSet ? m->bfric : 0.5, k = exp(-4 * mu * h); for (int a = 0; a < 3; a++) m->bw[a] *= k; }   /* 점성 (구름 저항): 닿아 있으면 돌림이 마찰만큼 서서히 줆 (공 · 상자가 끝없이 구르지 않음) */
        }
    }
    if (wk) wakSync(B, nb);
    for (int i = 0; i < nb; i++) {   /* 트리거 */
        M3 *m = B[i]->m3; if (!m->btrig) continue;
        const char *hit = NULL; for (int j = 0; j < nb; j++) if (j != i && !B[j]->m3->btrig && bodyOverlapAABB(B[i], B[j])) { hit = B[j]->id; break; }
        if (hit) { m->bisTrig = 1; m->btrigId = hit; } else if (!m->bhold) { m->bisTrig = 0; m->btrigId = ""; }
    }
    for (int t = 0; t < nPL; t++) {   /* 폴리곤 트리거: 실제 모양과 겹치는 몸 */
        M3 *m = PL[t]->m3; if (!m->btrig) continue;
        const char *hit = NULL; for (int j = 0; j < nb && !hit; j++) { double n3[3], dp, pp[16][3], pq[16]; if (!B[j]->m3->btrig && polyHit(B[j], PL[t], n3, &dp, pp, pq)) hit = B[j]->id; }
        if (hit) { m->bisTrig = 1; m->btrigId = hit; } else if (!m->bhold) { m->bisTrig = 0; m->btrigId = ""; }
    }
    if (nGS) grpVelOut(B, nb);   /* 부분의 Xvel 등 = 묶음에서 그 자리의 속도 */
    if (nFLS || nGSS) {
        double *gs = nGS ? grpSnap(B, nb) : NULL;
        if (nFLS) { fluStep(B, nb, dt); moved = 1; }   /* Fluwery 액체 */
        if (nGSS) gasStep(3, B, nb, dt);   /* SteamFunk 3D 기체 */
        if (gs) { grpTake(B, nb, gs); grpVelOut(B, nb); }
    }
    free(B); if (moved) redraw();
}
static Obj *bodyOf(Node *c, Env *env) {
    Obj *o = objOf(idArg(c, 0, env), c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    if (o->kind != OK_M3D || !o->m3 || !o->m3->body) RT(c, "'%s' 에 jook 몸이 없습니다 (jook.setBox · setBall 로 먼저 붙이십시오)", o->id);
    return o;
}
static Obj *bodyPut(Node *c, Env *env, const char *id, const double *ctr) {
    if (!*id) RT(c, "id 가 비어 있습니다");
    Obj *o = obj_get(id); if (o && o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
    if (o && o->kind != OK_M3D) RT(c, "'%s' 은(는) 3D 모델이 아닙니다 (jook 는 obJector 의 3D 모델에 붙음)", id);
    if (o && o->m3 && o->m3->body == 3) RT(c, "'%s' 은(는) 묶음입니다 — 상자 · 공은 부분에 붙입니다", id);
    if (!o) { camName(id, c); o = obj_new(jb_in(id), OK_M3D); o->m3 = jb_calloc(sizeof(M3)); o->pos[0] = ctr[0]; o->pos[1] = ctr[1]; o->m3->z = ctr[2]; o->scale[0] = o->scale[1] = 1; o->m3->sz = 1; obj_set(o); born(o, c); }
    M3 *m = o->m3; m->boff[0] = ctr[0] - o->pos[0]; m->boff[1] = ctr[1] - o->pos[1]; m->boff[2] = ctr[2] - m->z;
    if (m->body == 4) { jp_free(m->poly); m->poly = NULL; m->banch = 0; }   /* 폴리곤 몸 → 상자 · 공 */
    if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
    (void)env; return o;
}
static int boxCall(Node *c, Env *env, const char *n) {
    if (IS("setArcadePhysics")) { ARCADE = 1; return S_OK; }
    if (IS("setOccludedStatic")) { JOOK_HID = evn(c->args.v[0], env) != 0; if (!JOOK_HID) FOR_OBJ(o) if (o->kind == OK_M3D && o->m3) o->m3->bhid = 0; return S_OK; }   /* 카메라에서 벽 · 지형에 가린 움직이는 몸은 정적 콜라이더와만 부딪힘 (움직이는 몸끼리는 건너뜀 · 처음 켬) */   /* 유체 · 부피 · 바람 · 파열이 콜라이더에 주는 힘을 끔 (프로그램 전체) */
    if (IS("setGravity")) { boxGrav = numArg(c->args.v[0], env); return S_OK; }
    if (IS("setFloat")) {   /* jook.setFloat("id", 밀도 비율) — 바다 · 호수에 뜸 (몸 밀도 ÷ 물 밀도 · 0 = 끔) */
        needObj(c); const char *in = jb_in(idArg(c, 0, env)); Obj *o = obj_get(in); double r = numArg(c->args.v[1], env);
        if (!o || o->dead || !o->m3 || !o->m3->body) RT(c->args.v[0], "'%s' 은(는) jook 몸이 아닙니다 (jook.setBox · setBall 로 먼저)", in);
        if (!(r >= 0 && r <= 100)) RT(c->args.v[1], "밀도 비율은 0 ~ 100 입니다 (0 = 끔 · 1 보다 작으면 뜸 · 받은 값: %g)", r);
        o->m3->bflt = r; if (!boxOn) { boxOn = 1; boxLast = perf_now(); } return S_OK;
    }
    if (IS("enableColRot")) { JOOK_ROT = evn(c->args.v[0], env) != 0; return S_OK; }   /* 모든 jook 몸의 회전 물리 켜기 · 끄기 (처음 끔) */
    if (IS("setBoxVisible")) { BOX_VIS = evn(c->args.v[0], env) != 0; redraw(); return S_OK; }
    needObj(c);
    if (IS("setBox") || IS("setTrigger")) {
        double p[3], sz[3]; mat13(c->args.v[0], env, p); mat13(c->args.v[1], env, sz);
        for (int q = 0; q < 3; q++) if (!(sz[q] > 0)) RT(c->args.v[1], "크기는 0 보다 커야 합니다");
        Obj *o = bodyPut(c, env, idArg(c, 2, env), p); M3 *m = o->m3;
        m->body = 1; memcpy(m->bsize, sz, sizeof sz);
        if (IS("setTrigger") && m->gpar) RT(c, "'%s' 은(는) 묶음 '%s' 의 부분이라 트리거로 바꿀 수 없습니다", o->id, m->gpar->id);
        if (IS("setTrigger")) { m->btrig = 1; m->bhold = evn(c->args.v[3], env) != 0; m->bisTrig = 0; m->btrigId = ""; }
        else { double e = numArg(c->args.v[3], env); if (!(e >= 0 && e <= 1)) RT(c->args.v[3], "탄성계수는 0 ~ 1 입니다"); m->be = e; m->bgrav = evn(c->args.v[4], env) != 0; m->btrig = 0; }
        if (m->gpar) grpCalcUp(o);
        redraw(); return S_OK;
    }
    if (IS("setBall")) {
        double p[3]; mat13(c->args.v[0], env, p); double r = numArg(c->args.v[1], env); if (!(r > 0)) RT(c->args.v[1], "반지름은 0 보다 커야 합니다");
        Obj *o = bodyPut(c, env, idArg(c, 2, env), p); M3 *m = o->m3;
        double e = numArg(c->args.v[3], env); if (!(e >= 0 && e <= 1)) RT(c->args.v[3], "탄성계수는 0 ~ 1 입니다");
        m->body = 2; m->brad = r; m->be = e; m->bgrav = evn(c->args.v[4], env) != 0; m->btrig = 0; if (m->gpar) grpCalcUp(o); redraw(); return S_OK;
    }
    if (IS("setMaterial")) { matSet(c, env); return S_OK; }
    if (IS("setPolygon") || IS("setPolyTrigger")) {   /* jook.setPolygon("id", "hull" | "mesh") — 모델 모양 그대로의 움직이지 않는 몸 · setPolyTrigger = 닿음만 알림 */
        const char *id = idArg(c, 0, env); Obj *o = obj_get(id); if (o && o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
        if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->model || o->ter || o->gas || o->m3->grp || !o->m3->model->nv) RT(c->args.v[0], "'%s' 은(는) 모양이 있는 3D 모델이 아닙니다 (폴리곤 몸은 모델의 꼭짓점 · 삼각형으로 만듦)", id);
        if (o->m3->gpar) RT(c->args.v[0], "'%s' 은(는) 묶음 '%s' 의 부분이라 폴리곤 몸으로 바꿀 수 없습니다 (폴리곤 몸은 움직이지 않음)", o->id, o->m3->gpar->id);
        if (o->soft) RT(c->args.v[0], "'%s' 은(는) 말랑한 몸 (wakppuBall) 이라 폴리곤 몸으로 바꿀 수 없습니다", o->id);
        char *k = strArg(c->args.v[1], env); int mode = !strcmp(k, "hull") ? 3 : !strcmp(k, "mesh") ? 4 : 0; free(k);
        if (!mode) RT(c->args.v[1], "모양은 \"hull\" (볼록 껍질 · 사실화) 또는 \"mesh\" (삼각형 그대로 · 극사실화) 입니다");
        gfx_poly_set(o, mode); M3 *m = o->m3;
        if (IS("setPolyTrigger")) { m->btrig = 1; m->bhold = evn(c->args.v[2], env) != 0; m->bisTrig = 0; m->btrigId = ""; } else m->btrig = 0;
        redraw(); return S_OK;
    }
    if (IS("setObjMaterialAs") && membOf(jb_in(idArg(c, 0, env)))) { membMat(c, env); return S_OK; }   /* 고무막: setAdvMate (촘촘함 · 연결부 수 · 장력 한계) */
    if (IS("setObjMaterialAs") && fluOf(jb_in(idArg(c, 0, env)))) { fluMat(c, env); return S_OK; }   /* Fluwery 액체: 밀도 · 점성 · 표면장력 */
    if (IS("groupizeObj")) {   /* jook.groupizeObj("a", "b", …) as ("묶음") — 한 몸 (복합 강체) 으로 */
        const char *gid = c->asName ? jb_in(c->asName) : NULL;
        if (!gid || !*gid) RT(c, "groupizeObj 는 묶음 id 를 as (\"id\") 로 정합니다 (예: jook.groupizeObj(\"a\", \"b\") as (\"car\");)");
        if (obj_get(gid)) RT(c, "id '%s' 은(는) 이미 있습니다 — 묶음 id 는 새 이름으로 씁니다", gid);
        int n = c->args.n; Obj **ch = jb_alloc(sizeof(Obj *) * (n ? n : 1));
        for (int i = 0; i < n; i++) {
            const char *id = idArg(c, i, env); Obj *o = obj_get(id); if (o && o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
            if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->body) { free(ch); RT(c->args.v[i], "'%s' 에 jook 몸이 없습니다 (jook.setBox · setBall 로 먼저 붙이거나, 묶음 id 를 씁니다)", id); }
            if (o->m3->gpar) { free(ch); RT(c->args.v[i], "'%s' 은(는) 이미 묶음 '%s' 에 들어 있습니다 (먼저 jook.separateObj(\"%s\");)", o->id, o->m3->gpar->id, o->m3->gpar->id); }
            if (o->m3->btrig) { free(ch); RT(c->args.v[i], "'%s' 은(는) 트리거라 묶을 수 없습니다", o->id); }
            if (o->m3->bkin) { free(ch); RT(c->args.v[i], "'%s' 은(는) setAnchorObj 로 코드가 움직이는 몸이라 묶을 수 없습니다", o->id); }
            if (o->soft) { free(ch); RT(c->args.v[i], "'%s' 은(는) 말랑한 몸 (wakppuBall) 이라 묶을 수 없습니다", o->id); }
            for (int j = 0; j < i; j++) if (ch[j] == o) { free(ch); RT(c->args.v[i], "'%s' 이(가) 두 번 있습니다", o->id); }
            ch[i] = o;
        }
        grpMake(c, gid, ch, n); return S_OK;
    }
    if (IS("separateObj")) {   /* 묶음 풀기 — 한 겹만 (하위 묶음은 남음) */
        const char *id = idArg(c, 0, env); Obj *g = obj_get(id);
        if (!g || g->kind != OK_M3D || !g->m3 || g->m3->body != 3 || !g->m3->grp) RT(c->args.v[0], "'%s' 은(는) 묶음이 아닙니다 (jook.groupizeObj(…) as (\"id\"); 로 만든 것만 풂)", id);
        grpSplit(g); obj_delete(g->id); redraw(); return S_OK;
    }
    Obj *o = bodyOf(c, env); M3 *m = o->m3;
    if (m->gpar && (IS("setVelocity") || IS("setSpin") || IS("setVelocityX") || IS("setVelocityY") || IS("setVelocityZ") || IS("push") || IS("setAnchor"))) { o = grpTop(o); m = o->m3; }   /* 묶인 부분: 묶음 전체를 */
    if (m->body == 3) {
        JGrp *G = m->grp;
        if (IS("setFriction")) { double f = numArg(c->args.v[1], env); if (!(f >= 0)) RT(c->args.v[1], "마찰계수는 0 이상입니다 (0 = 미끄러움)"); grpFric(o, f); return S_OK; }
        if (IS("setAnchor")) { G->uanch = evn(c->args.v[1], env) != 0; grpCalc(o); grpCalcUp(o); if (m->banch) m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0; return S_OK; }
        if (!IS("setVelocity") && !IS("setSpin") && !IS("setVelocityX") && !IS("setVelocityY") && !IS("setVelocityZ") && !IS("push"))
            RT(c, "묶음 '%s' 에는 %s 를 쓸 수 없습니다 — 부분마다 쓰거나 jook.separateObj 로 푼 뒤 씁니다 (묶음에는 setVelocity · setSpin · push · setAnchor · setFriction)", o->id, c->name);
    }
    if (m->gpar && (IS("setAnchorObj"))) RT(c, "'%s' 은(는) 묶음 '%s' 의 부분이라 setAnchorObj 를 쓸 수 없습니다", o->id, m->gpar->id);
    if (IS("setObjMaterialAs")) { PhysMat *t = matOf(c, env, 1);
        if (t->adv && t->acon && t->acon != 6 && t->acon != 18 && t->acon != 26) RT(c->args.v[1], "말랑한 몸의 연결부 수는 6 · 18 · 26 입니다 (머티리얼 '%s' 은(는) %d 입니다 — 4 · 8 은 고무막용)", t->id, t->acon); if (m->gpar && t->adv) RT(c->args.v[1], "'%s' 은(는) 묶음 '%s' 의 부분이라 말랑한 머티리얼을 입힐 수 없습니다", o->id, m->gpar->id); m->bfric = t->f; m->bfricSet = 1; m->bdens = t->d; m->bmass = 0; m->be = t->e; softAttach(o, t); if (m->gpar) grpCalcUp(o); return S_OK; }
    if (IS("setCenter") || IS("setMassCenter")) {   /* 무게 중심 (몸 가운데 기준 · 모델을 돌리기 전 좌표) — 회전 물리는 jook.enableColRot(true) 로 켬 */
        double v[3]; mat13(c->args.v[1], env, v);
        memcpy(m->bcom, v, sizeof v); if (m->gpar) grpCalcUp(o); return S_OK;
    }
    if (IS("setVelocity")) { mat13(c->args.v[1], env, m->bvel); return S_OK; }
    if (IS("setSpin")) { double w[3]; mat13(c->args.v[1], env, w); for (int q = 0; q < 3; q++) m->bw[q] = w[q] * D2R; return S_OK; }   /* 각속도 (도/초 · 세계 축) — 회전 물리가 켜진 몸만 돎 */
    if (IS("setVelocityX") || IS("setVelocityY") || IS("setVelocityZ")) { double v = numArg(c->args.v[1], env); if (!isfinite(v)) RT(c->args.v[1], "속도가 수가 아닙니다"); m->bvel[n[11] - 'X'] = v; return S_OK; }
    if (IS("push")) { double J[3]; mat13(c->args.v[1], env, J); double im = bodyInvM(o); for (int q = 0; q < 3; q++) m->bvel[q] += J[q] * im; return S_OK; }   /* 충격량 (질량 × 속도) — 무거우면 덜 움직임 */
    if (IS("setFriction")) { double f = numArg(c->args.v[1], env); if (!(f >= 0)) RT(c->args.v[1], "마찰계수는 0 이상입니다 (0 = 미끄러움)"); m->bfric = f; m->bfricSet = 1; return S_OK; }
    if (IS("setMass")) { double ms = numArg(c->args.v[1], env); if (!(ms > 0)) RT(c->args.v[1], "질량은 0 보다 커야 합니다"); m->bmass = ms; { SB *b = sbOf(o); if (b) b->im = bodyInvM(o) * b->np; } if (m->gpar) grpCalcUp(o); return S_OK; }   /* 이미 소프트바디면 입자 질량도 (setSoftBody 다음에 불러도) */
    if (IS("setAnchorObj")) { int on = evn(c->args.v[1], env) != 0; if (on && !m->bkin) { m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0; m->bkv = 0; } m->bkin = on; return S_OK; }   /* 물리가 움직이지 않음 · 코드 (setModelPos · moveEase) 로 옮긴 빠르기로 다른 몸을 밂 · 끄면 그 빠르기로 날아감 */
    if (IS("setAnchor")) { m->banch = evn(c->args.v[1], env) != 0; if (m->banch) m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0; return S_OK; }
    return S_OK;
}
