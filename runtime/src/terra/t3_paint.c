/* t3_paint.c — 그림 저장 · 붓
 * terra.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void pngChunk(FILE *f, const char *ty, const unsigned char *d, unsigned n) {
    unsigned char L[4] = {(unsigned char)(n >> 24), (unsigned char)(n >> 16), (unsigned char)(n >> 8),
                          (unsigned char)n};
    fwrite(L, 1, 4, f);
    fwrite(ty, 1, 4, f);
    if (n) fwrite(d, 1, n, f);
    unsigned c = pngCrc(0xFFFFFFFFu, (const unsigned char *)ty, 4);
    c = pngCrc(c, d, n) ^ 0xFFFFFFFFu;
    unsigned char C[4] = {(unsigned char)(c >> 24), (unsigned char)(c >> 16), (unsigned char)(c >> 8),
                          (unsigned char)c};
    fwrite(C, 1, 4, f);
}

unsigned char *stbi_zlib_compress(unsigned char *data, int data_len, int *out_len, int quality);

int ter_save_png(const Terra *T, const char *path, int splat) {
    int w = T->nx, h = T->nz, ok;
    if (!splat) { /* 16 비트 회색 (8 비트면 높이가 계단처럼 됨) — stb 는 16 비트 PNG 를 못 쓰므로 직접 (zlib 은 stb 것) */
        size_t row = (size_t)w * 2 + 1;
        unsigned char *raw = jb_alloc(row * h);
        for (int j = 0; j < h; j++) {
            unsigned char *r = raw + row * j;
            r[0] = 0;
            for (int i = 0; i < w; i++) {
                double v = T->ext[1] > 0 ? T->h[(size_t)j * w + i] / T->ext[1] : 0;
                unsigned u = (unsigned)(fmin(1, fmax(0, v)) * 65535 + 0.5);
                r[1 + i * 2] = (unsigned char)(u >> 8);
                r[2 + i * 2] = (unsigned char)u;
            }
        }
        int zl = 0;
        unsigned char *z = stbi_zlib_compress(raw, (int)(row * h), &zl, 8);
        free(raw);
        if (!z) return 0;
        FILE *f = fopen(path, "wb");
        if (!f) {
            free(z);
            return 0;
        }
        static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
        fwrite(sig, 1, 8, f);
        unsigned char ih[13] = {(unsigned char)(w >> 24),
                                (unsigned char)(w >> 16),
                                (unsigned char)(w >> 8),
                                (unsigned char)w,
                                (unsigned char)(h >> 24),
                                (unsigned char)(h >> 16),
                                (unsigned char)(h >> 8),
                                (unsigned char)h,
                                16,
                                0,
                                0,
                                0,
                                0};
        pngChunk(f, "IHDR", ih, 13);
        pngChunk(f, "IDAT", z, (unsigned)zl);
        pngChunk(f, "IEND", NULL, 0);
        free(z);
        ok = !ferror(f);
        ok &= fclose(f) == 0;
        return ok;
    }
    unsigned char *g = jb_calloc((size_t)w * h * 4);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            float W8[8];
            vertW(T, i, j, W8);
            for (int c = 0; c < 4; c++) g[((size_t)j * w + i) * 4 + c] = (unsigned char)(W8[c] * 255 + 0.5);
        }
    ok = stbi_write_png(path, w, h, 4, g, w * 4);
    free(g);
    return ok;
}

int ter_png_size(const unsigned char *b, size_t len, int *w, int *h) {
    int n;
    return stbi_info_from_memory(b, (int)len, w, h, &n) && *w >= 2 && *h >= 2;
}

int ter_splat(Terra *T, const unsigned char *b, size_t len) {
    int w, h, n;
    unsigned char *p = stbi_load_from_memory(b, (int)len, &w, &h, &n, 4);
    if (!p) return 0;
    if (n < 4)
        for (long q = 0; q < (long)w * h; q++) p[q * 4 + 3] = 0; /* 알파가 없는 그림 = 겹 4 없음 */
    free(T->splat);
    T->splat = jb_alloc((size_t)w * h * 4);
    memcpy(T->splat, p, (size_t)w * h * 4);
    stbi_image_free(p);
    T->sw = w;
    T->sh = h;
    return 1;
}

void ter_retex(Terra *T) {
    for (int k = 0; k < T->cnx * T->cnz; k++) T->ch[k].ver++;
}

/* ---- 풀 ---- */
void ter_weights(const Terra *T, int i, int j, float *w8) {
    if (i < 0) i = 0;
    if (j < 0) j = 0;
    if (i >= T->nx) i = T->nx - 1;
    if (j >= T->nz) j = T->nz - 1;
    vertW(T, i, j, w8);
}

static unsigned gH(unsigned x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

unsigned char *ter_grass_px(TerGrass *g, int *w, int *h) {
    if (!g->tried) {
        g->tried = 1;
        if (g->img && *g->img) {
            size_t len;
            const unsigned char *b = proj_bytes(g->img, &len);
            int n;
            if (b) g->px = stbi_load_from_memory(b, (int)len, &g->w, &g->h, &n, 4);
        }
        if (!g->px) { /* 기본 풀잎: 아래가 넓고 위가 뾰족한 잎 여럿 · 아래는 짙은 초록 → 위는 밝은 연두 · 나머지는 투명 */
            int W = 64, Hh = 64;
            g->w = W;
            g->h = Hh;
            g->px = jb_calloc((size_t)W * Hh * 4);
            for (int k = 0; k < 11; k++) {
                double bx = 4 + gH(k * 7 + 1) % 56, lean = ((int)(gH(k * 7 + 2) % 41) - 20) / 2.0,
                       top = 6 + gH(k * 7 + 3) % 22, bw = 2.2 + (gH(k * 7 + 4) % 20) / 10.0,
                       sh = (gH(k * 7 + 5) % 30) / 100.0;
                for (int y = (int)top; y < Hh; y++) {
                    double t = (y - top) / (Hh - top), cx = bx + lean * (1 - t) * (1 - t), hw = bw * t + 0.35;
                    for (int x = (int)(cx - hw - 1); x <= (int)(cx + hw + 1); x++) {
                        if (x < 0 || x >= W) continue;
                        double d = fabs(x + 0.5 - cx) - hw;
                        double a = d < 0 ? 1 : d < 1 ? 1 - d : 0;
                        if (a <= 0) continue;
                        unsigned char *o = g->px + ((size_t)y * W + x) * 4;
                        double l = 1 - t;
                        double r = 52 + 70 * l + 30 * sh, gg = 92 + 90 * l, bb = 30 + 25 * l;
                        if (a * 255 > o[3]) {
                            o[0] = (unsigned char)fmin(255, r);
                            o[1] = (unsigned char)fmin(255, gg);
                            o[2] = (unsigned char)fmin(255, bb);
                            o[3] = (unsigned char)(a * 255);
                        }
                    }
                }
            }
        }
    }
    *w = g->w;
    *h = g->h;
    return g->px;
}

int ter_grass_gen(const Terra *T, int cx, int cz, float **out,
                  double frac) { /* frac = 만들 몫 (먼 조각은 앞쪽 일부만) */
    int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja;
    if (cw > TER_CH) cw = TER_CH;
    if (chh > TER_CH) chh = TER_CH;
    int cap = 0, n = 0;
    float *R = NULL;
    static float *W;
    static int capW;
    int nv = (cw + 1) * (chh + 1);
    if (capW < nv) {
        capW = nv;
        W = jb_realloc(W, sizeof(float) * 8 * nv);
    }
    for (int j = 0; j <= chh; j++)
        for (int i = 0; i <= cw; i++) vertW(T, ia + i, ja + j, W + (j * (cw + 1) + i) * 8);
    /* 벽 풀: 칸마다 실제 겉넓이 (위에서 본 넓이 ÷ cos 경사 · 4 배까지) 로 포기 수를 셈 → 절벽 벽면에도 평지와 같은
     * 촘촘함 · 칸 고르기 = 누적 넓이 */
    static double *CA;
    static int capC;
    int nc = cw * chh;
    if (capC < nc + 1) {
        capC = nc + 1;
        CA = jb_realloc(CA, sizeof(double) * capC);
    }
    double cell = T->dx * T->dz, area = 0;
    CA[0] = 0;
    for (int j = 0; j < chh; j++)
        for (int i = 0; i < cw; i++) {
            size_t q = (size_t)(ja + j) * T->nx + ia + i;
            double ny = 0.25 * (T->n[q][1] + T->n[q + 1][1] + T->n[q + T->nx][1] + T->n[q + T->nx + 1][1]);
            area += cell / fmax(0.25, ny);
            CA[j * cw + i + 1] = area;
        }
    for (int g = 0; g < 8; g++) {
        const TerGrass *G = &T->G[g];
        if (!(G->dens > 0)) continue;
        int L = G->layer;
        int N = (int)(G->dens * area);
        if (N > 20000) N = 20000;
        int NU = (int)ceil(N * fmin(1, fmax(0, frac)));
        for (int k = 0; k < NU; k++) {
            unsigned s = gH((unsigned)(k * 2654435761u) ^ gH((unsigned)(cx * 73856093 ^ cz * 19349663 ^ g * 83492791)));
            double pick = (gH(s ^ 0x165667b1u) & 0xffffff) / 16777216.0 * area;
            int lo_ = 0, hi_ = nc - 1;
            while (lo_ < hi_) {
                int m = (lo_ + hi_) >> 1;
                if (CA[m + 1] <= pick) lo_ = m + 1;
                else hi_ = m;
            }
            double u = (lo_ % cw) + (gH(s) & 0xffff) / 65536.0,
                   v = (lo_ / cw) + (gH(s ^ 0x9e3779b9u) & 0xffff) / 65536.0,
                   r = (gH(s ^ 0x85ebca6bu) & 0xffff) / 65536.0;
            int i = (int)u, j = (int)v;
            if (i >= cw) i = cw - 1;
            if (j >= chh) j = chh - 1;
            double fu = u - i, fv = v - j;
            const float *a = W + (j * (cw + 1) + i) * 8, *b = a + 8, *c = a + (cw + 1) * 8, *d = c + 8;
            double w = (a[L] * (1 - fu) + b[L] * fu) * (1 - fv) + (c[L] * (1 - fu) + d[L] * fu) * fv;
            if (r >= w * 1.15 - 0.08) continue; /* 몫이 작은 곳은 드문드문 · 경계는 들쭉날쭉 */
            double x = T->lo[0] + (ia + u) * T->dx, z = T->lo[2] + (ja + v) * T->dz, y, nn[3] = {0, 1, 0};
            if (!ter_at(T, x, z, &y, nn)) continue;
            double q = (gH(s ^ 0xc2b2ae35u) & 0xffff) / 65536.0,
                   yaw = (gH(s ^ 0x27d4eb2fu) & 0xffff) / 65536.0 * 3.14159265;
            if (n == cap) {
                cap = cap ? cap * 2 : 256;
                R = jb_realloc(R, sizeof(float) * TER_GRF * cap);
            }
            float *o = R + n * TER_GRF;
            o[0] = (float)x;
            o[1] = (float)y;
            o[2] = (float)z;
            o[3] = (float)((G->h0 + (G->h1 - G->h0) * q) * (0.6 + 0.4 * fmin(1, w)));
            o[4] = (float)cos(yaw);
            o[5] = (float)sin(yaw);
            o[6] = (float)g;
            o[7] = (float)(r * 6.2831853);
            o[8] = N ? (float)k / N : 0;
            /* 45° 부터 기울기 시작 · 거의 수직이면 바깥으로 0.62 (끝은 위로) */
            {
                double ny = fmax(0, fmin(1, nn[1])), t_ = fmax(0, fmin(1, (0.8 - ny) / 0.55));
                t_ = t_ * t_ * (3 - 2 * t_) * 0.62;
                double hl = sqrt(nn[0] * nn[0] + nn[2] * nn[2]) + 1e-9;
                /* 벽 풀은 뿌리를 살짝 묻음 (벽과 틈 없게) */
                o[9] = (float)(nn[0] / hl * t_);
                o[10] = (float)(nn[2] / hl * t_);
                y -= 0.04 * o[3] * t_;
                o[1] = (float)y;
            }
            n++;
        }
    }
    *out = R;
    return n;
}

/* ---------- tra.polyBrush — obJector 오브젝트 모양으로 지형 깎기 ----------
 *   tris = 오브젝트의 세계 삼각형 (9 값씩) → 격자 꼭짓점마다 그 위 · 아래 면 높이 (BOT · TOP · 발자국 = 둘 다 있는 칸)
 *   type 0 cut (파기 · 밑면 − v 까지 내림) · 1 fill (쌓기 · 윗면 + v 까지 올림) · 2 seat (앉히기 · 밑면 + v 에 꼭
 *     맞춤 = 파기 + 쌓기) · 3 stamp (찍기 · 두께 × v 만큼 더함)
 *   둘레 비탈: 폭 = w × soft · 발자국 가장자리 (t = 0) → 폭 끝 (t = 1) 을 ease 곡선으로 원래 땅에 이음 — soft 0 =
 *     비탈 없음 (직각 · 계단)
 *   ease 0 linear · 1 smooth (S 자) · 2 in (가장자리 쪽 완만) · 3 out (바깥 쪽 완만) · 4 round (둥근 어깨)
 *   box = 바뀐 칸 (i0 j0 i1 j1) · *mask = 발자국 (box 크기 · 다음 부름까지 씀) · 돌려줌 = 바뀐 칸 수 */
static double pbEase(int e, double t) {
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    switch (e) {
        case 1: return t * t * (3 - 2 * t);
        case 2: return t * t;
        case 3: return 1 - (1 - t) * (1 - t);
        case 4: return sqrt(1 - (1 - t) * (1 - t));
        default: return t;
    }
}

int ter_poly_brush(Terra *T, const double (*tris)[9], int nt, int type, double w, double v, double soft, int ease,
                   int *box, unsigned char **mask) {
    static unsigned char *MK;
    static float *BOT, *TOP, *DD;
    static int *NI;
    static size_t cap;
    double lo0 = 1e300, hi0 = -1e300, lo2 = 1e300, hi2 = -1e300, ylo = 1e300, yhi = -1e300;
    if (nt <= 0) return 0;
    for (int t = 0; t < nt; t++)
        for (int k = 0; k < 3; k++) {
            const double *p = tris[t] + 3 * k;
            lo0 = fmin(lo0, p[0]);
            hi0 = fmax(hi0, p[0]);
            lo2 = fmin(lo2, p[2]);
            hi2 = fmax(hi2, p[2]);
            ylo = fmin(ylo, p[1]);
            yhi = fmax(yhi, p[1]);
        }
    int I0 = (int)floor((lo0 - T->lo[0]) / T->dx), I1 = (int)ceil((hi0 - T->lo[0]) / T->dx),
        J0 = (int)floor((lo2 - T->lo[2]) / T->dz), J1 = (int)ceil((hi2 - T->lo[2]) / T->dz);
    if (I1 < 0 || J1 < 0 || I0 > T->nx - 1 || J0 > T->nz - 1) return 0;
    double cs = fmin(T->dx, T->dz), bw = fmax(0, w) * fmax(0, fmin(1, soft)); /* 비탈 폭 (세계 단위) */
    int E = (int)ceil(bw / cs) + 2;
    if (E > 512) E = 512;
    int i0 = I0 - E, i1 = I1 + E, j0 = J0 - E, j1 = J1 + E;
    if (i0 < 0) i0 = 0;
    if (j0 < 0) j0 = 0;
    if (i1 > T->nx - 1) i1 = T->nx - 1;
    if (j1 > T->nz - 1) j1 = T->nz - 1;
    int W = i1 - i0 + 1, Hh = j1 - j0 + 1;
    size_t n = (size_t)W * Hh;
    if (cap < n) {
        cap = n;
        MK = jb_realloc(MK, n);
        BOT = jb_realloc(BOT, n * sizeof(float));
        TOP = jb_realloc(TOP, n * sizeof(float));
        DD = jb_realloc(DD, n * sizeof(float));
        NI = jb_realloc(NI, n * sizeof(int));
    }
    for (size_t q = 0; q < n; q++) {
        BOT[q] = 1e30f;
        TOP[q] = -1e30f;
        MK[q] = 0;
    }
    for (int t = 0; t < nt; t++) { /* 삼각형을 위에서 내려다보고 격자 꼭짓점에 찍음 */
        const double *a = tris[t], *b = tris[t] + 3, *c = tris[t] + 6;
        double den = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
        if (fabs(den) < 1e-12) continue;
        int ia = (int)floor((fmin(a[0], fmin(b[0], c[0])) - T->lo[0]) / T->dx),
            ib = (int)ceil((fmax(a[0], fmax(b[0], c[0])) - T->lo[0]) / T->dx);
        int ja = (int)floor((fmin(a[2], fmin(b[2], c[2])) - T->lo[2]) / T->dz),
            jb = (int)ceil((fmax(a[2], fmax(b[2], c[2])) - T->lo[2]) / T->dz);
        if (ia < i0) ia = i0;
        if (ib > i1) ib = i1;
        if (ja < j0) ja = j0;
        if (jb > j1) jb = j1;
        for (int j = ja; j <= jb; j++)
            for (int i = ia; i <= ib; i++) {
                double x = T->lo[0] + i * T->dx, z = T->lo[2] + j * T->dz;
                double l1 = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / den,
                       l2 = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / den, l3 = 1 - l1 - l2;
                if (l1 < -1e-9 || l2 < -1e-9 || l3 < -1e-9) continue;
                float y = (float)(l1 * a[1] + l2 * b[1] + l3 * c[1]);
                size_t q = (size_t)(j - j0) * W + (i - i0);
                if (y < BOT[q]) BOT[q] = y;
                if (y > TOP[q]) TOP[q] = y;
                MK[q] = 1;
            }
    }
    int any = 0;
    for (size_t q = 0; q < n; q++)
        if (MK[q]) {
            any = 1;
            break;
        }
    if (!any) { /* 칸보다 가는 오브젝트: 가운데 꼭짓점 하나 */
        int i = (int)floor(((lo0 + hi0) / 2 - T->lo[0]) / T->dx + 0.5),
            j = (int)floor(((lo2 + hi2) / 2 - T->lo[2]) / T->dz + 0.5);
        if (i < i0 || i > i1 || j < j0 || j > j1) return 0;
        size_t q = (size_t)(j - j0) * W + (i - i0);
        MK[q] = 1;
        BOT[q] = (float)ylo;
        TOP[q] = (float)yhi;
    }
    /* 가장 가까운 발자국 칸 (8 방향 두 번 훑기 · 가까운 씨앗 넘겨받기) */
    for (size_t q = 0; q < n; q++) {
        NI[q] = MK[q] ? (int)q : -1;
        DD[q] = MK[q] ? 0 : 1e30f;
    }
#define PB_TRY(q, qq) \
    do { \
        int s_ = NI[qq]; \
        if (s_ >= 0) { \
            int si = s_ % W, sj = s_ / W; \
            double ex = ((int)((q) % W) - si) * T->dx, ez = ((int)((q) / W) - sj) * T->dz; \
            float dd = (float)sqrt(ex * ex + ez * ez); \
            if (dd < DD[q]) { \
                DD[q] = dd; \
                NI[q] = s_; \
            } \
        } \
    } while (0)
    for (int pass = 0; pass < 2; pass++) {
        for (int j = 0; j < Hh; j++)
            for (int i = 0; i < W; i++) {
                size_t q = (size_t)j * W + i;
                if (MK[q]) continue;
                if (i > 0) PB_TRY(q, q - 1);
                if (j > 0) {
                    PB_TRY(q, q - W);
                    if (i > 0) PB_TRY(q, q - W - 1);
                    if (i < W - 1) PB_TRY(q, q - W + 1);
                }
            }
        for (int j = Hh - 1; j >= 0; j--)
            for (int i = W - 1; i >= 0; i--) {
                size_t q = (size_t)j * W + i;
                if (MK[q]) continue;
                if (i < W - 1) PB_TRY(q, q + 1);
                if (j < Hh - 1) {
                    PB_TRY(q, q + W);
                    if (i < W - 1) PB_TRY(q, q + W + 1);
                    if (i > 0) PB_TRY(q, q + W - 1);
                }
            }
    }
#undef PB_TRY
    /* 비탈 기준 높이: 발자국 가장자리 칸의 밑면 · 윗면을 가장자리를 따라 고름 (낮은 다각형 구 · 원기둥의 가장자리
     * 면은 가팔라서 칸마다 높이가 튐 → 비탈에 가시) */
    if (bw >= 0.5 * cs)
        for (int it = 0; it < 4; it++)
            for (int pass = 0; pass < 2; pass++) {
                float *R = pass ? TOP : BOT;
                for (int j = 0; j < Hh; j++)
                    for (int i = 0; i < W; i++) {
                        size_t q = (size_t)j * W + i;
                        if (!MK[q]) continue;
                        int edge = i == 0 || j == 0 || i == W - 1 || j == Hh - 1 || !MK[q - 1] || !MK[q + 1] ||
                                   !MK[q - W] || !MK[q + W];
                        if (!edge) {
                            DD[q] = R[q];
                            continue;
                        }
                        double sum = 0;
                        int c = 0;
                        for (int dj = -2; dj <= 2; dj++)
                            for (int di = -2; di <= 2; di++) {
                                int ii = i + di, jj = j + dj;
                                if (ii < 0 || jj < 0 || ii >= W || jj >= Hh) continue;
                                size_t r = (size_t)jj * W + ii;
                                if (!MK[r]) continue;
                                int e2 = ii == 0 || jj == 0 || ii == W - 1 || jj == Hh - 1 || !MK[r - 1] ||
                                         !MK[r + 1] || !MK[r - W] || !MK[r + W];
                                if (e2) {
                                    sum += R[r];
                                    c++;
                                }
                            }
                        DD[q] = (float)(c ? sum / c : R[q]);
                    }
                for (size_t q = 0; q < n; q++)
                    if (MK[q]) R[q] = DD[q];
            }
    for (size_t q = 0; q < n; q++)
        if (MK[q]) DD[q] = 0; /* 거리 되돌림 (위에서 잠시 씀 · 바깥 칸은 그대로) */
    int changed = 0;
    for (int j = 0; j < Hh; j++)
        for (int i = 0; i < W; i++) {
            size_t q = (size_t)j * W + i, g = (size_t)(j + j0) * T->nx + (i + i0);
            int s = NI[q];
            if (s < 0) continue;
            double h0 = T->lo[1] + T->h[g], d = DD[q], e; /* e = 원래 땅 몫 (발자국 0 → 비탈 끝 1) */
            /* 폭이 반 칸보다 좁으면 비탈 없음 (직각) */
            if (MK[q]) e = 0;
            else if (bw < 0.5 * cs) e = 1;
            else e = pbEase(ease, (d - 0.5 * cs) / bw);
            if (e >= 1) continue;
            double rb = BOT[s], rt = TOP[s], y;
            if (type == 0) {
                double tg = rb - v;
                y = fmin(h0, tg + (h0 - tg) * e);
            } else if (type == 1) {
                double tg = rt + v;
                y = fmax(h0, tg + (h0 - tg) * e);
            } else if (type == 2) {
                double tg = rb + v;
                y = tg + (h0 - tg) * e;
            }
            /* set: 땅 = 블럭 윗면 (+ 값) · 모자라면 채우고 넘치면 깎음 */
            else if (type == 4) {
                double tg = rt + v;
                y = tg + (h0 - tg) * e;
            } else y = h0 + v * (rt - rb) * (1 - e);
            if (fabs(y - h0) > 1e-6) {
                T->h[g] = clampH(T, y - T->lo[1]);
                changed++;
            }
        }
    if (changed) ter_dirty(T, i0, j0, i1, j1);
    box[0] = i0;
    box[1] = j0;
    box[2] = i1;
    box[3] = j1;
    *mask = MK;
    return changed;
}
