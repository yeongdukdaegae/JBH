/* render/r07d_indirect.c — 기본 그리기: 간접광을 화소에 (opx.setIndirect)
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음)
 *   네 화소마다 한 자리에서 격자를 읽고 그 사이는 섞음 (같은 면일 때만 · 아니면 그 화소에서 바로)
 *   이미 칠한 색 = 바탕색 × 예전 빛 T (꼭짓점 셈 × 해 그림자) → × ((T^2.2 − A + G) / T^2.2)^(1/2.2) */
static float *SWGF; /* 화소마다 해 그림자가 곱한 값 (swShRows 가 씀) */
static int SWGFcap;
static unsigned GIfr; /* 그린 횟수 (일꾼의 기억을 새로) */
static int DB_ONLY; /* 1 = 불투명까지만 · 2 = 그 뒤만 (간접광이 그 사이에) */

typedef struct {
    float w, n[3], x[3], t[3];
} GiPx; /* w = 1/깊이 (0 = 빈 곳) · x = G − A · t = 예전 빛 */

static GiPx *GPX;
static int capGPX, GPW, GPH;
static float GIPW[4097], GIPQ[1025]; /* x^(1/2.2) · x = 0 ~ 16 (제곱 간격) | x^2.2 · x = 0 ~ 4 */

static inline double swShVP(int x, int y, double sx, double *P) { /* 화면 화소 → 카메라 공간 자리 (0 = 빈 곳) */
    float w = DBZ[(size_t)y * DBW + x];
    if (w <= 0) return 0;
    double z = 1.0 / w;
    P[0] = ((x + 0.5) / sx - C3W / 2) * z / C3f;
    P[1] = (C3H / 2 - (y + 0.5) / sx) * z / C3f;
    P[2] = z;
    return z;
}

static void giOnes(void *cx, int a, int b) {
    (void)cx;
    for (size_t i = (size_t)a * DBW; i < (size_t)b * DBW; i++) SWGF[i] = 1;
}

/* 화소를 칠한 삼각형의 면 방향 (세계) — 번호가 이 화소의 것이 아니면 0 */
static int giFace(int x, int y, double sx, const double *P, double *N) {
    static JB_TLS uint32_t li;
    static JB_TLS const void *lb;
    static JB_TLS unsigned lf;
    static JB_TLS double ln[3], ld;
    if (!DB_DEFER) return 0;
    uint32_t id = DBI[(size_t)y * DBW + x];
    if (!id || id > (uint32_t)DBTn) return 0;
    if (id != li || lb != (const void *)DBT_ || lf != GIfr) {
        const DbTri *T = &DBT_[id - 1];
        double V[3][3], a[3], b[3], n[3];
        for (int k = 0; k < 3; k++) {
            double z = 1.0 / T->w[k];
            V[k][0] = (T->x[k] / sx - C3W / 2) * z / C3f;
            V[k][1] = (C3H / 2 - T->y[k] / sx) * z / C3f;
            V[k][2] = z;
        }
        for (int q = 0; q < 3; q++) {
            a[q] = V[1][q] - V[0][q];
            b[q] = V[2][q] - V[0][q];
        }
        cross3(a, b, n);
        double l = sqrt(dot3(n, n));
        li = id;
        lb = DBT_;
        lf = GIfr;
        ld = 1e30;
        if (l > 1e-14) {
            if (dot3(n, V[0]) > 0) l = -l;
            for (int q = 0; q < 3; q++) ln[q] = n[q] / l;
            ld = dot3(ln, V[0]);
        }
    }
    if (fabs(dot3(ln, P) - ld) > 0.004 * P[2]) return 0;
    for (int q = 0; q < 3; q++) N[q] = C3R[q] * ln[0] + C3U[q] * ln[1] + C3F[q] * ln[2];
    return 1;
}

static int giNorm(int x, int y, double sx, const double *P, double *N) { /* 없으면 깊이의 이웃으로 */
    if (giFace(x, y, sx, P, N)) return 1;
    double A[3], B[3], e[2][3], n[3];
    for (int k = 0; k < 2; k++) {
        int xa = x + !k, ya = y + k, xb = x - !k, yb = y - k,
            ha = xa < DBW && ya < DBH && swShVP(xa, ya, sx, A), hb = xb >= 0 && yb >= 0 && swShVP(xb, yb, sx, B);
        if (!ha && !hb) return 0;
        if (ha && (!hb || fabs(A[2] - P[2]) < fabs(P[2] - B[2])))
            for (int q = 0; q < 3; q++) e[k][q] = A[q] - P[q];
        else
            for (int q = 0; q < 3; q++) e[k][q] = P[q] - B[q];
    }
    cross3(e[0], e[1], n);
    double l = sqrt(dot3(n, n));
    if (l < 1e-14) return 0;
    if (dot3(n, P) > 0) l = -l;
    for (int q = 0; q < 3; q++) N[q] = (C3R[q] * n[0] + C3U[q] * n[1] + C3F[q] * n[2]) / l;
    return 1;
}

static void giPx(int x, int y, double sx, GiPx *o) {
    double P[3], N[3], W[3];
    o->w = 0;
    if (!swShVP(x, y, sx, P) || !giNorm(x, y, sx, P, N)) return;
    for (int q = 0; q < 3; q++) W[q] = C3E[q] + C3R[q] * P[0] + C3U[q] * P[1] + C3F[q] * P[2];
    float n[3] = {(float)N[0], (float)N[1], (float)N[2]}, g[3];
    giAt(W, n, (float)GI_A, g);
    double li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(N, CAM3.light)), t[3] = {li, li, li};
    if (nOLV) opxAdd(W, N, NULL, t);
    double s = fmin(1, OPX_GI);
    for (int q = 0; q < 3; q++) {
        o->n[q] = n[q];
        o->x[q] = (float)((g[q] - GI_A) * s);
        o->t[q] = (float)fmax(t[q], 0.02);
    }
    o->w = (float)(1 / P[2]);
}

static void giLatt(void *cx, int a, int b) {
    double sx = *(double *)cx;
    for (int j = a; j < b; j++)
        for (int i = 0; i < GPW; i++) {
            int x = i * 4, y = j * 4;
            giPx(x < DBW ? x : DBW - 1, y < DBH ? y : DBH - 1, sx, &GPX[j * GPW + i]);
        }
}

static float giRoot(float x) {
    if (x <= 0) return 0;
    if (x >= 15.9f) return powf(x, 1 / 2.2f);
    float u = sqrtf(x) * 1024;
    int i = (int)u;
    return GIPW[i] + (GIPW[i + 1] - GIPW[i]) * (u - i);
}

static inline float giPow(float x) { /* x^2.2 */
    if (x >= 3.99f) return powf(x, 2.2f);
    float u = x * 256;
    int i = (int)u;
    return GIPQ[i] + (GIPQ[i + 1] - GIPQ[i]) * (u - i);
}

static void giRows(void *cx, int a, int b) {
    double sx = *(double *)cx;
    for (int y = a; y < b; y++) {
        const float *z = DBZ + (size_t)y * DBW, *sf = SWGF + (size_t)y * DBW;
        unsigned char *c = (unsigned char *)(DBC + (size_t)y * DBW);
        const uint32_t *id = DB_DEFER ? DBI + (size_t)y * DBW : NULL;
        const GiPx *R = GPX + (y >> 2) * GPW;
        float fy = (y & 3) / 4.0f;
        for (int x = 0; x < DBW; x++) {
            float w = z[x], em = 0;
            if (w <= 0) continue;
            if (id && id[x] && id[x] <= (uint32_t)DBTn) em = DBT_[id[x] - 1].em;
            if (em >= 1) continue;
            const GiPx *p[4] = {R + (x >> 2), R + (x >> 2) + 1, R + (x >> 2) + GPW, R + (x >> 2) + GPW + 1}, *o = NULL;
            GiPx t;
            float fx = (x & 3) / 4.0f, k[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy},
                  X[3] = {0, 0, 0}, T[3] = {0, 0, 0}, pw = 0;
            for (int q = 0; q < 4; q++) {
                if (k[q] <= 0) continue;
                if (p[q]->w <= 0) goto one;
                if (!o) o = p[q];
                else if (o->n[0] * p[q]->n[0] + o->n[1] * p[q]->n[1] + o->n[2] * p[q]->n[2] < 0.93f) goto one;
                pw += k[q] * p[q]->w;
                for (int j = 0; j < 3; j++) {
                    X[j] += k[q] * p[q]->x[j];
                    T[j] += k[q] * p[q]->t[j];
                }
            }
            if (fabsf(pw - w) > 0.004f * w) { /* 다른 면 */
            one:
                giPx(x, y, sx, &t);
                if (t.w <= 0) continue;
                memcpy(X, t.x, sizeof X);
                memcpy(T, t.t, sizeof T);
            }
            for (int q = 0; q < 3; q++) {
                float t = T[q] * sf[x], f = giRoot(1 + X[q] / fmaxf(1e-6f, giPow(t)));
                f += (1 - f) * em;
                float v = c[x * 4 + q] * f + 0.5f;
                c[x * 4 + q] = (unsigned char)(v > 255 ? 255 : v);
            }
        }
    }
}

static void giSoft(double sx) {
    if (GIPW[1] == 0) {
        for (int i = 0; i < 1025; i++) GIPQ[i] = powf(i / 256.0f, 2.2f);
        for (int i = 0; i < 4097; i++) GIPW[i] = powf((i / 1024.0f) * (i / 1024.0f), 1 / 2.2f);
    }
    GPW = (DBW + 3) / 4 + 1;
    GPH = (DBH + 3) / 4 + 1;
    if (GPW * GPH > capGPX) {
        capGPX = GPW * GPH;
        GPX = jb_realloc(GPX, sizeof(GiPx) * (size_t)capGPX);
    }
    jb_pfor(GPH, giLatt, &sx, 4);
    jb_pfor(DBH, giRows, &sx, 16);
}
