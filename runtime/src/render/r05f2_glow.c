/* r05f2_glow.c — 레이저: 빛줄기 · 번짐 격자 · 그리기
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- 기본 그리기: 빛줄기 띠 ---- */
static SDL_Texture *LZT;

/* u 0 ~ 0.5 = 빛줄기 (가운데 0.25) · 0.5 ~ 1 = 둥근 자리 */
static void lzQuad(double P[4][3], const float *c, double a0, double a1, double u0, double u1) {
    if (!LZT) {
        enum { W = 64 };

        static uint32_t px[W * W * 2];
        for (int y = 0; y < W; y++)
            for (int x = 0; x < W * 2; x++) {
                double u = (x % W + 0.5) / W * 2 - 1, v = (y + 0.5) / W * 2 - 1, r2 = x < W ? u * u : u * u + v * v,
                       a = fmax(0, exp(-r2 * 3.4) - exp(-3.4)) / (1 - exp(-3.4));
                px[y * W * 2 + x] = 0x00FFFFFFu | ((uint32_t)(a * 255 + 0.5) << 24);
            }
        LZT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W * 2, W);
        if (!LZT) return;
        SDL_UpdateTexture(LZT, NULL, px, W * 8);
    }
    double mx = fmaxf(c[0], fmaxf(c[1], c[2])), am = (a0 + a1) / 2 * mx, wh = fmin(1, fmax(0, am - 1) * 0.35);
    if (mx <= 0) return;
    SDL_Color k = {0, 0, 0, (Uint8)(fmin(1, am) * 255)};
    Uint8 *kk[3] = {&k.r, &k.g, &k.b};
    for (int q = 0; q < 3; q++) {
        double v = c[q] / mx;
        *kk[q] = (Uint8)(255 * (v + (1 - v) * wh));
    }
    CV a = terCV(P[0], u0, 0.02), b = terCV(P[1], u1, 0.02), d = terCV(P[2], u1, 0.98), e = terCV(P[3], u0, 0.98);
    triEmit(a, b, d, k, LZT, NULL);
    triEmit(a, d, e, k, LZT, NULL);
    triEmit(a, d, b, k, LZT, NULL);
    triEmit(a, e, d, k, LZT, NULL);
}

/* 가운데 p 에서 옆 방향과 반 너비 */
static void lzSide(const double *p, const double *d, const LzSeg *S, double w, double *s, double *hw,
                   const double *sp) {
    double e[3] = {p[0] - C3E[0], p[1] - C3E[1], p[2] - C3E[2]}, z = fmax(0.05, dot3(e, C3F)), l;
    (void)S;
    s[0] = d[1] * e[2] - d[2] * e[1];
    s[1] = d[2] * e[0] - d[0] * e[2];
    s[2] = d[0] * e[1] - d[1] * e[0];
    l = sqrt(dot3(s, s));
    if (l < 1e-9) {
        memcpy(s, C3R, sizeof(double) * 3);
        l = 1;
    }
    for (int q = 0; q < 3; q++) s[q] /= l;
    /* 바깥 · 고른 안쪽 — 이웃 갈래의 반쪽끼리 겹쳐 이어짐 */
    double pr = fabs(dot3(s, sp)) / 2;
    hw[0] = fmax(2.2 * w, 1.6 * z / C3f);
    if (pr > 0.5 * hw[0]) hw[0] = fmin(hw[0], fmax(1.6 * z / C3f, 0.5 * pr));
    hw[1] = fmax(0, pr - hw[0]);
    hw[0] += pr;
}

static void lzRibbons(void) {
    int fr = T3_FR, sm = T3_SM;
    Img *im = T3_IMG;
    T3_FR = 0;
    T3_SM = 0;
    T3_IMG = NULL;
    T3_RTR = 0;
    T3_DF = 0;
    T3_BL = 1;
    double air = fmin(1.6, OPX_AIR);
    for (int i = 0; i < nLZS; i++) {
        const LzSeg *S = &LZS[i];
        double A[3], B[3], d[3], sa[3], sb[3];
        for (int q = 0; q < 3; q++) {
            A[q] = (S->a[0][q] + S->a[1][q]) / 2;
            B[q] = (S->b[0][q] + S->b[1][q]) / 2;
            sa[q] = S->a[1][q] - S->a[0][q];
            sb[q] = S->b[1][q] - S->b[0][q];
            d[q] = B[q] - A[q];
        }
        double L = sqrt(dot3(d, d));
        if (L < 1e-5) continue;
        for (int q = 0; q < 3; q++) d[q] /= L;
        float c[3];
        for (int q = 0; q < 3; q++) c[q] = S->c[q] * OPX_AIRC[q];
        int ns = L > 12  ? 8
                 : L > 3 ? 4
                         : 1,
            wd = S->w2 > S->w * 1.5 || fabs(lzD(S->a[0], S->a[1]) - lzD(S->b[0], S->b[1])) > 4 * S->w;
        if (wd) ns = L > 3 ? 14 : 8;
        for (int k = 0; k < ns; k++) {
            double t[2] = {wd ? pow(k / (double)ns, 1.6) : k / (double)ns,
                           wd ? pow((k + 1) / (double)ns, 1.6) : (k + 1) / (double)ns},
                   C[2][3], sd[2][3], hw[2][2], am[2];
            for (int e = 0; e < 2; e++) {
                double sp[3];
                for (int q = 0; q < 3; q++) {
                    C[e][q] = A[q] + (B[q] - A[q]) * t[e];
                    sp[q] = sa[q] + (sb[q] - sa[q]) * t[e];
                }
                double we = S->w + (S->w2 - S->w) * t[e];
                lzSide(C[e], d, S, we, sd[e], hw[e], sp);
                am[e] = air * (S->t0 + (S->t1 - S->t0) * t[e]) * (S->in ? 0.5 : 1) * sqrt(2.2 * S->w / hw[e][0]) *
                        (we > S->w ? S->w / we : 1);
            }
            if (air > 0)
                for (int g = 0; g < 3; g++) {
                    if (g == 1 && hw[0][1] <= 0 && hw[1][1] <= 0) continue;
                    double Q[4][3], h[2][2];
                    for (int e = 0; e < 2; e++) {
                        h[e][0] = g == 0 ? -hw[e][0] : g == 1 ? -hw[e][1] : hw[e][1];
                        h[e][1] = g == 0 ? -hw[e][1] : g == 1 ? hw[e][1] : hw[e][0];
                    }
                    for (int q = 0; q < 3; q++) {
                        Q[0][q] = C[0][q] + sd[0][q] * h[0][0];
                        Q[1][q] = C[0][q] + sd[0][q] * h[0][1];
                        Q[2][q] = C[1][q] + sd[1][q] * h[1][1];
                        Q[3][q] = C[1][q] + sd[1][q] * h[1][0];
                    }
                    lzQuad(Q, c, am[0], am[1], g == 0 ? 0.005 : 0.25, g == 2 ? 0.495 : 0.25);
                }
        }
        if (S->end) {
            double r = S->w2 * 5, e[3], Q[4][3], z;
            for (int q = 0; q < 3; q++) e[q] = B[q] - C3E[q];
            z = sqrt(dot3(e, e));
            r = fmax(r, 2.5 * z / C3f);
            static const double sx[4] = {-1, 1, 1, -1}, sy[4] = {1, 1, -1, -1};
            double hs = r + sqrt(dot3(sb, sb)) / 2;
            for (int k = 0; k < 4; k++)
                for (int q = 0; q < 3; q++)
                    Q[k][q] = B[q] - e[q] / fmax(z, 1e-6) * hs * 0.8 + (C3R[q] * sx[k] + C3U[q] * sy[k]) * hs;
            double a = S->t1 * r / hs * (S->w2 > S->w ? 0.6 * S->w / S->w2 : 1);
            lzQuad(Q, S->c, a, a, 0.505, 0.995);
        }
    }
    T3_FR = fr;
    T3_SM = sm;
    T3_IMG = im;
    T3_BL = 0;
}

/* ---- 번진 빛의 격자 ---- */
#define LZ_G 32
static float *LZG;
static int LZGn[3];
static double LZGo[3], LZGc;

typedef struct {
    float a[3], u[3], L, c[3], hw;
} LzL;

static LzL LZL[LZ_SEG];
static int nLZL;
/* 벽: 격자의 이웃한 두 점 사이를 물체가 막는지 (1 = +x · 2 = +y · 4 = +z 쪽) — 번진 빛이 벽을 넘지 않게 */
static unsigned char *LZW_;
static int LZN_, LZWany;
static unsigned long long LZWk;
static unsigned LZWv;

static int lzBlk(const double *a, const double *d, double L) {
    for (int i = 0; i < nLZO; i++) {
        double t = L, n[3];
        if (LZO[i].kind != 1 && lzObj(&LZO[i], a, d, &t, n)) return 1;
    }
    return (nTERS || nCAVES) && lzGround(a, d, L) < L - 1e-9;
}

static void lzWallRun(void *cx, int s, int e) {
    (void)cx;
    int nx = LZGn[0], ny = LZGn[1], nz = LZGn[2];
    static const double D[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int k = s; k < e; k++)
        for (int j = 0; j < ny; j++)
            for (int i = 0; i < nx; i++) {
                double p[3] = {LZGo[0] + i * LZGc, LZGo[1] + j * LZGc, LZGo[2] + k * LZGc};
                int f = 0;
                if (i + 1 < nx && lzBlk(p, D[0], LZGc)) f |= 1;
                if (j + 1 < ny && lzBlk(p, D[1], LZGc)) f |= 2;
                if (k + 1 < nz && lzBlk(p, D[2], LZGc)) f |= 4;
                LZW_[(k * ny + j) * nx + i] = (unsigned char)f;
            }
}

static unsigned long long lzMix(unsigned long long h, const void *p, size_t n) {
    const unsigned char *b = p;
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull;
    return h;
}

static unsigned long long lzGeoSig(void) {
    unsigned long long h = 14695981039346656037ull;
    for (int i = 0; i < nLZO; i++) {
        const LzO *O = &LZO[i];
        if (O->kind == 1) continue;
        h = lzMix(h, O->P, sizeof O->P);
        h = lzMix(h, O->s, sizeof O->s);
        h = lzMix(h, O->M, sizeof O->M);
        unsigned m = O->tr ? O->tr->h : lzHash(O->md);
        h = lzMix(h, &m, sizeof m);
    }
    return h;
}

static void lzWalls(void) {
    unsigned long long k = lzGeoSig();
    k = lzMix(k, LZGn, sizeof LZGn);
    k = lzMix(k, LZGo, sizeof LZGo);
    k = lzMix(k, &LZGc, sizeof LZGc);
    if (k == LZWk && LZW_) return;
    LZWk = k;
    LZWv++;
    static int cap;
    LZN_ = LZGn[0] * LZGn[1] * LZGn[2];
    if (LZN_ > cap) {
        cap = LZN_;
        LZW_ = jb_realloc(LZW_, (size_t)cap);
    }
    jb_pfor(LZGn[2], lzWallRun, NULL, 1);
    LZWany = 0;
    for (int i = 0; i < LZN_; i++)
        if (LZW_[i]) {
            LZWany = 1;
            break;
        }
}

/* 점 하나에서 격자 전체가 보이는 정도 (0 ~ 1): 바깥으로 한 점씩, 광원 쪽 이웃 셋의 값을 방향만큼 섞음 (막힌 쪽은 0) */
static void lzSpread(const unsigned char *W, const int *g, const int *c, float *V) {
    int nx = g[0], ny = g[1], nz = g[2], sy = nx, sz = nx * ny;
    for (int a = 0; a < nz; a++) {
        int k = a < nz - c[2] ? c[2] + a : nz - 1 - a, dk = k - c[2];
        for (int b = 0; b < ny; b++) {
            int j = b < ny - c[1] ? c[1] + b : ny - 1 - b, dj = j - c[1], q = (k * ny + j) * nx;
            for (int m = 0; m < nx; m++) {
                int i = m < nx - c[0] ? c[0] + m : nx - 1 - m, di = i - c[0], n = q + i,
                    w = abs(di) + abs(dj) + abs(dk);
                if (!w) {
                    V[n] = 1;
                    continue;
                }
                float v = 0;
                if (di > 0) {
                    if (!(W[n - 1] & 1)) v += di * V[n - 1];
                } else if (di < 0 && !(W[n] & 1)) v -= di * V[n + 1];
                if (dj > 0) {
                    if (!(W[n - sy] & 2)) v += dj * V[n - sy];
                } else if (dj < 0 && !(W[n] & 2)) v -= dj * V[n + sy];
                if (dk > 0) {
                    if (!(W[n - sz] & 4)) v += dk * V[n - sz];
                } else if (dk < 0 && !(W[n] & 4)) v -= dk * V[n + sz];
                V[n] = v / w;
            }
        }
    }
}

/* 점 p 와 같은 쪽 (벽에 가리지 않음) 에 있는 가까운 격자점 */
static void lzNear(const double *p, int *c) {
    int b[3];
    double f[3], best = 1e9;
    for (int q = 0; q < 3; q++) {
        f[q] = (p[q] - LZGo[q]) / LZGc;
        b[q] = (int)floor(f[q]);
        c[q] = (int)fmin(LZGn[q] - 1, fmax(0, floor(f[q] + 0.5)));
    }
    for (int m = 0; m < 8; m++) {
        int g[3];
        double d[3], l = 0;
        int ok = 1;
        for (int q = 0; q < 3; q++) {
            g[q] = b[q] + (m >> q & 1);
            if (g[q] < 0 || g[q] >= LZGn[q]) ok = 0;
            d[q] = (g[q] - f[q]) * LZGc;
            l += d[q] * d[q];
        }
        if (!ok || l >= best) continue;
        l = sqrt(l);
        if (l > 1e-9) {
            for (int q = 0; q < 3; q++) d[q] /= l;
            if (LZWany && lzBlk(p, d, l)) continue;
        }
        best = l * l;
        memcpy(c, g, sizeof g);
    }
}
#ifdef JB_WASM
#define LZ_LOCK()
#define LZ_UNLOCK()
#else
static SDL_SpinLock LZlk;
#define LZ_LOCK() SDL_AtomicLock(&LZlk)
#define LZ_UNLOCK() SDL_AtomicUnlock(&LZlk)
#endif
static float *LZF; /* LZF = 점마다 빛 셋 (펴 놓은 차례) */

static void lzGridRun(void *cx, int s, int e) {
    int per = *(int *)cx, nx = LZGn[0], ny = LZGn[1];
    float R = (float)(3 * LZGc), iR = 1 / R;
    float *A = jb_calloc(sizeof(float) * 3 * (size_t)LZN_),
          *V = LZWany ? jb_alloc(sizeof(float) * (size_t)LZN_ * (size_t)per) : NULL;
    for (int l = s; l < e; l++) {
        const LzL *Q = &LZL[l];
        int ns = (int)ceil(Q->L / (2.5 * LZGc));
        if (ns > per) ns = per;
        if (ns < 1) ns = 1;
        if (V)
            for (int m = 0; m < ns; m++) {
                double p[3];
                for (int q = 0; q < 3; q++) p[q] = Q->a[q] + Q->u[q] * Q->L * (m + 0.5) / ns;
                int c[3];
                lzNear(p, c);
                lzSpread(LZW_, LZGn, c, V + (size_t)LZN_ * m);
            }
        for (int n = 0; n < LZN_; n++) {
            int i = n % nx, j = n / nx % ny, k = n / nx / ny;
            float d[3] = {(float)(LZGo[0] + i * LZGc) - Q->a[0], (float)(LZGo[1] + j * LZGc) - Q->a[1],
                          (float)(LZGo[2] + k * LZGc) - Q->a[2]},
                  z = d[0] * Q->u[0] + d[1] * Q->u[1] + d[2] * Q->u[2],
                  h2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2] - z * z, h = sqrtf(h2 > 1e-10f ? h2 : 1e-10f),
                  u = h2 * iR * iR, K = u < 1 ? (3.75f - 5 * u + 2.25f * u * u) * iR : 1 / h, t0 = atanf(-z / h),
                  th = atanf((Q->L - z) / h) - t0;
            /* 3 칸 안은 화소마다 빼는 몫과 맞아야 하므로 그대로 */
            if (V && u > 1) {
                float a = t0, g = 0;
                for (int m = 0; m < ns; m++) {
                    float b = atanf((Q->L * (m + 1) / ns - z) / h);
                    g += (b - a) * V[(size_t)LZN_ * m + n];
                    a = b;
                }
                float f = fminf(1, (h * iR - 1) / 0.6f);
                f = f * f * (3 - 2 * f);
                th += (g - th) * f;
            }
            float v = K * th;
            for (int q = 0; q < 3; q++) A[n * 3 + q] += v * Q->c[q];
        }
    }
    LZ_LOCK();
    for (int n = 0; n < LZN_ * 3; n++) LZF[n] += A[n];
    LZ_UNLOCK();
    free(A);
    free(V);
}

/* 끝없이 퍼지는 빛: 격자에 담긴 빛을 다시 광원으로 — 4 칸 덩어리끼리 값이 멎을 때까지 되풀이한 뒤 두 칸마다 모음 */
static float *LZT_, *LZD_;
static unsigned char *LZCw;
static int LZB_, LZC_, LZBn[3], LZCn[3];

static void lzLinkRun(void *cx, int s, int e) {
    (void)cx;
    float *V = jb_alloc(sizeof(float) * (size_t)LZC_);
    for (int b = s; b < e; b++) {
        int c[3] = {b % LZBn[0] * 2 + 1, b / LZBn[0] % LZBn[1] * 2 + 1, b / LZBn[0] / LZBn[1] * 2 + 1};
        for (int q = 0; q < 3; q++)
            if (c[q] > LZCn[q] - 1) c[q] = LZCn[q] - 1;
        if (LZWany) lzSpread(LZCw, LZCn, c, V);
        float *T = LZT_ + (size_t)b * LZC_;
        int r = 0;
        for (int k = 0; k < LZCn[2]; k++)
            for (int j = 0; j < LZCn[1]; j++) {
                int d0 = (k - c[2]) * (k - c[2]) + (j - c[1]) * (j - c[1]);
                for (int i = 0; i < LZCn[0]; i++, r++) T[r] = LZD_[d0 + (i - c[0]) * (i - c[0])] * (LZWany ? V[r] : 1);
            }
    }
    free(V);
}

static void lzLinks(double sg) {
    static int cap, cw;
    for (int q = 0; q < 3; q++) {
        LZBn[q] = (LZGn[q] + 3) / 4;
        LZCn[q] = LZGn[q] / 2;
    }
    LZB_ = LZBn[0] * LZBn[1] * LZBn[2];
    LZC_ = LZCn[0] * LZCn[1] * LZCn[2];
    int n = LZB_ * LZC_;
    if (n > cap) {
        cap = n;
        LZT_ = jb_realloc(LZT_, sizeof(float) * (size_t)n);
    }
    if (LZC_ > cw) {
        cw = LZC_;
        LZCw = jb_realloc(LZCw, (size_t)cw);
    }
    for (int k = 0; k < LZCn[2]; k++)
        for (int j = 0; j < LZCn[1]; j++)
            for (int i = 0; i < LZCn[0]; i++) {
                int f = (2 * k * LZGn[1] + 2 * j) * LZGn[0] + 2 * i;
                LZCw[(k * LZCn[1] + j) * LZCn[0] + i] = (unsigned char)((
                    LZW_[f] | (LZW_[f + 1] & 1) | (LZW_[f + LZGn[0]] & 2) | (LZW_[f + LZGn[0] * LZGn[1]] & 4)));
            }
    int nd = 3 * (LZ_G / 2) * (LZ_G / 2) + 1;
    if (!LZD_) LZD_ = jb_alloc(sizeof(float) * (size_t)nd);
    double h = 2 * LZGc, bs = 2 * h, vol = bs * bs * bs;
    for (int i = 0; i < nd; i++)
        LZD_[i] = (float)(sg * vol * exp(-sg * h * sqrt(i)) / (4 * M_PI * (i * h * h + 0.36 * bs * bs)));
    jb_pfor(LZB_, lzLinkRun, NULL, 1);
}

static int lzBC(int b) {
    int c[3] = {b % LZBn[0] * 2 + 1, b / LZBn[0] % LZBn[1] * 2 + 1, b / LZBn[0] / LZBn[1] * 2 + 1};
    for (int q = 0; q < 3; q++)
        if (c[q] > LZCn[q] - 1) c[q] = LZCn[q] - 1;
    return (c[2] * LZCn[1] + c[1]) * LZCn[0] + c[0];
}

static void lzBounce(void) {
    /* 덩어리는 많아야 8 × 8 × 8 */
    static unsigned v = ~0u;
    static double sgo = -1;
    static float D[1536], B[1536], N[1536], *G;
    static int cg, bc[512];
    double sg = 0.138 * OPX_AIR / (0.4 + OPX_AIR);
    int nx = LZGn[0], ny = LZGn[1], nz = LZGn[2];
    if (v != LZWv || sgo != sg) {
        v = LZWv;
        sgo = sg;
        lzLinks(sg);
        if (LZC_ > cg) {
            cg = LZC_;
            G = jb_realloc(G, sizeof(float) * 3 * (size_t)cg);
        }
        for (int b = 0; b < LZB_; b++) bc[b] = lzBC(b);
    }
    memset(D, 0, sizeof D);
    for (int k = 0; k < nz; k++)
        for (int j = 0; j < ny; j++) {
            int b = (k / 4 * LZBn[1] + j / 4) * LZBn[0], n = (k * ny + j) * nx;
            for (int i = 0; i < nx; i++)
                for (int q = 0; q < 3; q++) D[(b + i / 4) * 3 + q] += LZF[(n + i) * 3 + q] / 64;
        }
    memcpy(B, D, sizeof B);
    for (int it = 0; it < 24; it++) {
        memset(N, 0, sizeof N);
        for (int b = 0; b < LZB_; b++) {
            const float *T = LZT_ + (size_t)b * LZC_;
            float r = B[b * 3], g = B[b * 3 + 1], u = B[b * 3 + 2];
            if (r + g + u <= 0) continue;
            for (int c = 0; c < LZB_; c++) {
                float t = T[bc[c]];
                N[c * 3] += t * r;
                N[c * 3 + 1] += t * g;
                N[c * 3 + 2] += t * u;
            }
        }
        float df = 0, mx = 1e-9f;
        for (int c = 0; c < LZB_ * 3; c++) {
            float n = D[c] + N[c];
            df = fmaxf(df, fabsf(n - B[c]));
            mx = fmaxf(mx, n);
            B[c] = n;
        }
        if (df < 0.004f * mx) break;
    }
    memset(G, 0, sizeof(float) * 3 * (size_t)LZC_);
    for (int b = 0; b < LZB_; b++) {
        const float *T = LZT_ + (size_t)b * LZC_;
        float r = B[b * 3], g = B[b * 3 + 1], u = B[b * 3 + 2];
        for (int c = 0; c < LZC_; c++) {
            G[c * 3] += T[c] * r;
            G[c * 3 + 1] += T[c] * g;
            G[c * 3 + 2] += T[c] * u;
        }
    }
    const float *C = G; /* 두 칸 격자 → 점마다 (벽 너머의 이웃은 빼고 섞음) */
    for (int k = 0; k < nz; k++)
        for (int j = 0; j < ny; j++)
            for (int i = 0; i < nx; i++) {
                int n = (k * ny + j) * nx + i;
                float a[3] = {0, 0, 0}, w = 0;
                for (int m = 0; m < 8; m++) {
                    int x = i, y = j, z = k, ok = 1, nn = n;
                    if (!(i & 1) && (m & 1)) continue;
                    if (!(j & 1) && (m & 2)) continue;
                    if (!(k & 1) && (m & 4)) continue;
                    if (i & 1) {
                        if (m & 1) {
                            if (LZW_[nn] & 1) ok = 0;
                            x++;
                            nn++;
                            if (x / 2 >= LZCn[0]) continue;
                        } else {
                            x--;
                            nn--;
                            if (LZW_[nn] & 1) ok = 0;
                        }
                    }
                    if (j & 1) {
                        if (m & 2) {
                            if (LZW_[nn] & 2) ok = 0;
                            y++;
                            nn += nx;
                            if (y / 2 >= LZCn[1]) continue;
                        } else {
                            y--;
                            nn -= nx;
                            if (LZW_[nn] & 2) ok = 0;
                        }
                    }
                    if (k & 1) {
                        if (m & 4) {
                            if (LZW_[nn] & 4) ok = 0;
                            z++;
                            if (z / 2 >= LZCn[2]) continue;
                        } else {
                            z--;
                            nn -= nx * ny;
                            if (LZW_[nn] & 4) ok = 0;
                        }
                    }
                    float f = ok ? 1 : 1e-4f;
                    const float *c = C + 3 * ((z / 2 * LZCn[1] + y / 2) * LZCn[0] + x / 2);
                    for (int q = 0; q < 3; q++) a[q] += f * c[q];
                    w += f;
                }
                if (w > 0)
                    for (int q = 0; q < 3; q++) LZF[n * 3 + q] += a[q] / w;
            }
}

static void lzGrid(void) { /* 빛줄기가 바뀔 때만 */
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    nLZL = 0;
    double sp = 0;
    for (int i = 0; i < nLZS; i++) {
        const LzSeg *S = &LZS[i];
        if (!S->gm) continue;
        for (int e = 0; e < 2; e++)
            for (int q = 0; q < 3; q++) {
                lo[q] = fmin(lo[q], S->a[e][q]);
                hi[q] = fmax(hi[q], S->a[e][q]);
                if (S->end) {
                    lo[q] = fmin(lo[q], S->b[e][q]);
                    hi[q] = fmax(hi[q], S->b[e][q]);
                }
            }
    }
    /* 아무 데도 닿지 않고 뻗는 빛은 여기까지만 (격자가 커져 번짐이 뭉개지지 않게) */
    for (int q = 0; q < 3; q++) sp = fmax(sp, hi[q] - lo[q]);
    sp = fmax(6, sp * 0.5);
    for (int i = 0; i < nLZS; i++) {
        const LzSeg *S = &LZS[i];
        if (!S->gm || S->end) continue;
        double L = lzD(S->a[0], S->b[0]), k = L > sp ? sp / L : 1;
        for (int q = 0; q < 3; q++) {
            double x = S->a[0][q] + (S->b[0][q] - S->a[0][q]) * k;
            lo[q] = fmin(lo[q], x);
            hi[q] = fmax(hi[q], x);
        }
    }
    /* 빛이 조금 움직여도 격자는 제자리 (벽을 다시 재지 않음) */
    LZGn[0] = 0;
    if (hi[0] < lo[0]) return;
    double mx = fmax(hi[0] - lo[0], fmax(hi[1] - lo[1], hi[2] - lo[2]));
    static double gk = 0;
    if (!gk) {
        const char *e = getenv("JDH_LASERCELL");
        gk = e ? atof(e) : 1;
    }
    LZGc = fmax(0.02, mx * 1.35 / (LZ_G - 9));
    LZGc = pow(1.12, ceil(log(LZGc) / log(1.12) - 1e-6)) * gk;
    double pad = 4 * LZGc + mx * 0.17;
    for (int q = 0; q < 3; q++) {
        LZGn[q] = (int)ceil((hi[q] - lo[q] + 2 * pad) / LZGc) + 1;
        if (LZGn[q] > LZ_G) LZGn[q] = LZ_G;
        if (LZGn[q] < 8) LZGn[q] = 8;
        LZGn[q] = LZGn[q] + 3 < LZ_G ? (LZGn[q] + 3) & ~3 : LZ_G;
        LZGo[q] = floor(((lo[q] + hi[q]) / 2 - (LZGn[q] - 1) * LZGc / 2) / (2 * LZGc) + 0.5) * 2 * LZGc + 0.37 * LZGc;
    }
    for (int i = 0; i < nLZS; i++) {
        const LzSeg *S = &LZS[i];
        if (!S->gm) continue;
        double A[3], B[3];
        for (int q = 0; q < 3; q++) {
            A[q] = (S->a[0][q] + S->a[1][q]) / 2;
            B[q] = (S->b[0][q] + S->b[1][q]) / 2;
        }
        double L = lzD(A, B);
        if (L < 1e-5) continue;
        float am = (S->t0 + S->t1) / 2;
        /* 격자로는 구별되지 않는 이웃은 합침 */
        int j = 0;
        for (; j < nLZL; j++) {
            LzL *Q = &LZL[j];
            double e[3] = {Q->a[0] + Q->u[0] * Q->L, Q->a[1] + Q->u[1] * Q->L, Q->a[2] + Q->u[2] * Q->L},
                   a[3] = {Q->a[0], Q->a[1], Q->a[2]};
            if (lzD(a, A) < 0.5 * LZGc && lzD(e, B) < 0.5 * LZGc) {
                Q->hw = fmaxf(Q->hw, (float)((lzD(a, A) + lzD(e, B)) / 2));
                break;
            }
        }
        LzL *Q = &LZL[j];
        if (j == nLZL) {
            nLZL++;
            for (int q = 0; q < 3; q++) {
                Q->a[q] = (float)A[q];
                Q->u[q] = (float)((B[q] - A[q]) / L);
                Q->c[q] = 0;
            }
            Q->L = (float)L;
            Q->hw = 0;
        }
        Q->hw = fmaxf(Q->hw, (float)((lzD(S->a[0], S->a[1]) + lzD(S->b[0], S->b[1])) / 4));
        if (S->w2 > S->w) Q->hw = fmaxf(Q->hw, 0.85f * (S->w + S->w2));
        for (int q = 0; q < 3; q++) Q->c[q] += S->c[q] * am * S->gp * (S->w2 > S->w ? S->w / S->w0 : 1);
    }
    static int cap;
    int ty = (LZGn[2] + 7) / 8, n = LZGn[0] * 8 * LZGn[1] * ty * 4;
    if (n > cap) {
        cap = n;
        LZG = jb_realloc(LZG, sizeof(float) * (size_t)cap);
    }
    memset(LZG, 0, sizeof(float) * (size_t)n);
    double T_[4];
    T_[0] = perf_now();
    lzWalls();
    T_[1] = perf_now();
    static int fc;
    if (LZN_ > fc) {
        fc = LZN_;
        LZF = jb_realloc(LZF, sizeof(float) * 3 * (size_t)fc);
    }
    memset(LZF, 0, sizeof(float) * 3 * (size_t)LZN_);
    int per = nLZL ? 160 / nLZL : 1;
    per = per > 8 ? 8 : per < 1 ? 1 : per;
    jb_pfor(nLZL, lzGridRun, &per, 1);
    static int nob = -1;
    if (nob < 0) nob = getenv("JDH_LASER1") != NULL;
    T_[2] = perf_now();
    if (!nob) lzBounce();
    T_[3] = perf_now();
    if (getenv("JDH_LZT"))
        fprintf(stderr, "[lzt] n %d lines %d wall %.1f run %.1f bounce %.1f\n", LZN_, nLZL, T_[1] - T_[0],
                T_[2] - T_[1], T_[3] - T_[2]);
    for (int m = 0; m < LZN_; m++) {
        int i = m % LZGn[0], j = m / LZGn[0] % LZGn[1], k = m / LZGn[0] / LZGn[1];
        float *g = LZG + 4 * (((k / 8) * LZGn[1] + j) * LZGn[0] * 8 + (k % 8) * LZGn[0] + i);
        g[0] = LZF[m * 3];
        g[1] = LZF[m * 3 + 1];
        g[2] = LZF[m * 3 + 2];
        g[3] = 1;
    }
}

/* ---- 한 프레임 ---- */
static void lzFrame(DrawList *dl) {
    if (!nLZR) {
        if (nLZS) {
            nLZS = 0;
        }
        return;
    }
    if (!MIRP && !ENV_CAP) {
        static LzSeg old[LZ_SEG];
        static int no = -1;
        double t0 = perf_now();
        lzRays(dl);
        LZ_MS = perf_now() - t0;
        if (no != nLZS || memcmp(old, LZS, sizeof(LzSeg) * (size_t)nLZS)) {
            no = nLZS;
            memcpy(old, LZS, sizeof(LzSeg) * (size_t)nLZS);
            LZ_VER++;
        }
        static int dbg = -1;
        if (dbg < 0) {
            const char *e = getenv("JDH_LASERLOG");
            dbg = e ? atoi(e) : 0;
        }
        if (dbg) {
            fprintf(stderr, "[laser] %d", nLZS);
            if (dbg == 2) {
                fprintf(stderr, " 길 %.2f ms 격자 %.2f ms\n", LZ_MS, LZ_GMS);
                goto drw;
            }
            for (int i = 0; i < nLZS; i++)
                fprintf(stderr, " | %.3f %.3f %.3f > %.3f %.3f %.3f c %.3f %.3f %.3f%s%s", LZS[i].a[0][0],
                        LZS[i].a[0][1], LZS[i].a[0][2], LZS[i].b[0][0], LZS[i].b[0][1], LZS[i].b[0][2], LZS[i].c[0],
                        LZS[i].c[1], LZS[i].c[2], LZS[i].in ? " in" : "", LZS[i].end ? " end" : "");
            fputc('\n', stderr);
        }
    }
drw:
    if (!lzPx()) lzRibbons();
}

/* GPU: 격자 + 토막마다 식 → 16 비트 판에 모아 (모자란 몫은 음수) 화면에 더함 */
static void lzCam(const double *p, float *o) {
    double d[3] = {p[0] - C3E[0], p[1] - C3E[1], p[2] - C3E[2]};
    o[0] = (float)dot3(d, C3R);
    o[1] = (float)dot3(d, C3U);
    o[2] = (float)dot3(d, C3F);
}

static void lzOne(int w, int h, float P[4][3], float *O, double pad) { /* 토막 하나 — 둘레 pad 안의 칸만 */
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
    int all = 0;
    for (int e = 0; e < 2; e++) {
        double q[2][3];
        for (int k = 0; k < 2; k++)
            for (int j = 0; j < 3; j++) q[k][j] = P[e * 2 + k][j];
        if (q[0][2] < -pad && q[1][2] < -pad) continue;
        double nz = pad * 1.2 + 0.05;
        /* 눈 바로 옆을 지나면 화면 전체 */
        for (int k = 0; k < 2; k++)
            if (q[k][2] < nz) {
                if (q[1 - k][2] <= nz) {
                    all = 1;
                    break;
                }
                double t = (nz - q[k][2]) / (q[1 - k][2] - q[k][2]);
                for (int j = 0; j < 3; j++) q[k][j] += (q[1 - k][j] - q[k][j]) * t;
                if (P[e * 2 + k][2] > -pad) {
                    all = 1;
                    break;
                }
            }
        if (all) break;
        for (int k = 0; k < 2; k++) {
            double z = q[k][2] - pad * 0.7, r = pad * C3f / z + 4, x = q[k][0] * C3f / q[k][2] + w / 2.0,
                   y = q[k][1] * C3f / q[k][2] + h / 2.0;
            x0 = fmin(x0, x - r);
            x1 = fmax(x1, x + r);
            y0 = fmin(y0, y - r);
            y1 = fmax(y1, y + r);
        }
    }
    if (all) {
        x0 = y0 = 0;
        x1 = w;
        y1 = h;
    }
    x0 = fmax(0, floor(x0));
    y0 = fmax(0, floor(y0));
    x1 = fmin(w, ceil(x1));
    y1 = fmin(h, ceil(y1));
    if (x1 <= x0 || y1 <= y0) return;
    for (int k = 0; k < 3; k++) {
        O[k] = P[0][k];
        O[4 + k] = P[1][k];
        O[8 + k] = P[2][k];
        O[12 + k] = P[3][k];
    }
    px_rect((int)x0, (int)y0, (int)(x1 - x0), (int)(y1 - y0));
    px_draw(PX_LZB, PXT_DEPTH, PXT_NONE, PXT_NONE, PXT_LB, w, h, 2, PXV, O, 7);
}

static void lzGL(int w, int h) {
    double LZW = 1e9;
    for (int i = 0; i < nLZS; i++) LZW = fmin(LZW, LZS[i].w);
    static unsigned up;
    double st = 0.015 * OPX_AIR, glow = 0.011 * OPX_AIR * OPX_AIR / (0.4 + OPX_AIR);
    px_tex(PXT_LB, w, h, 1);
    static unsigned long long gs;
    static double ga;
    unsigned long long g_ = lzGeoSig();
    if (up != LZ_VER || gs != g_ || ga != OPX_AIR) {
        double t0 = perf_now();
        up = LZ_VER;
        gs = g_;
        ga = OPX_AIR;
        lzGrid();
        LZ_GMS = perf_now() - t0;
        if (LZGn[0]) px_up(PXT_LG, LZGn[0] * 8, LZGn[1] * ((LZGn[2] + 7) / 8), LZG);
    }
    pxDst(w, h);
    int gr = LZGn[0] > 0 && glow > 0;
    double c = gr ? LZGc : 1;
    pxV(7, (C3E[0] - LZGo[0]) / c, (C3E[1] - LZGo[1]) / c, (C3E[2] - LZGo[2]) / c, 0);
    pxV(8, C3R[0] / c, C3R[1] / c, C3R[2] / c, 0);
    pxV(9, C3U[0] / c, C3U[1] / c, C3U[2] / c, 0);
    pxV(10, C3F[0] / c, C3F[1] / c, C3F[2] / c, 0);
    if (gr) pxV(11, LZGn[0], LZGn[1], LZGn[2], (LZGn[2] + 7) / 8);
    else pxV(11, 1, 1, 1, 1);
    pxV(12, gr ? glow : 0, st, 0, 0);
    int lw = (w + 1) / 2, lh = (h + 1) / 2;
    pxV(13, lw, lh, 1.0 / lw, 1.0 / lh);
    px_tex(PXT_LH, lw, lh, 1);
    pxDst(lw, lh);
    px_draw(PX_LZG, PXT_DEPTH, gr ? PXT_LG : PXT_NONE, PXT_NONE, PXT_LH, lw, lh, 0, PXV, NULL, 0);
    pxDst(w, h);
    px_draw(PX_LZU, PXT_DEPTH, PXT_LH, PXT_NONE, PXT_LB, w, h, 0, PXV, NULL, 0);
    for (int i = 0; i < nLZS; i++) {
        const LzSeg *S = &LZS[i];
        float P[4][3], O[28];
        lzCam(S->a[0], P[0]);
        lzCam(S->b[0], P[1]);
        lzCam(S->a[1], P[2]);
        lzCam(S->b[1], P[3]);
        memset(O, 0, sizeof O);
        for (int k = 0; k < 3; k++) O[16 + k] = (float)(S->c[k] * OPX_AIRC[k]);
        O[3] = S->w;
        O[7] = S->end ? S->t1 * 1.2f * S->w / S->w2 : 0;
        O[11] = S->t0;
        O[15] = S->t1;
        O[19] = (float)(OPX_AIR * (S->in ? 0.5 : 1));
        O[22] = (float)st;
        O[24] = S->w2;
        if (O[19] > 0 || O[7] > 0) lzOne(w, h, P, O, fmaxf(S->w, S->w2) * 4.5);
    }
    if (gr)
        for (int i = 0; i < nLZL; i++) {
            const LzL *Q = &LZL[i];
            float P[4][3], O[28];
            if (0.35 * Q->hw * Q->hw > 9 * LZGc * LZGc) continue; /* 3 칸보다 넓은 빛은 격자만으로 맞음 */
            double a[3], b[3];
            for (int k = 0; k < 3; k++) {
                a[k] = Q->a[k];
                b[k] = Q->a[k] + Q->u[k] * Q->L;
            }
            lzCam(a, P[0]);
            lzCam(b, P[1]);
            memcpy(P[2], P[0], 12);
            memcpy(P[3], P[1], 12);
            memset(O, 0, sizeof O);
            /* 번짐이 화면 밝기 한 단계에도 못 미침 */
            for (int k = 0; k < 3; k++) O[16 + k] = (float)(Q->c[k] * OPX_AIRC[k]);
            double m = fmax(O[16], fmax(O[17], O[18])) * glow;
            if (m < 0.0004) continue;
            O[3] = O[24] = (float)LZW;
            O[11] = O[15] = 1;
            O[20] = (float)(3 * LZGc);
            O[21] = (float)glow;
            O[22] = (float)st;
            O[23] = Q->hw;
            lzOne(w, h, P, O, 3 * LZGc);
        }
    px_rect(0, 0, 0, 0);
    px_draw(PX_LZC, PXT_LB, PXT_NONE, PXT_NONE, PX_SCR, w, h, 2, PXV, NULL, 0);
}
