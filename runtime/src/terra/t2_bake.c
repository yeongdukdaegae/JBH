/* t2_bake.c — 색 굽기
 * terra.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static inline void laySampleL(const TerLay *L, double u, double v, double lod,
                              double *c) { /* 밉맵 단계 사이 (삼선형) */
    if (lod <= 0 || L->nm < 2) {
        layLevel(L->px, L->w, L->h, u, v, c);
        return;
    }
    if (lod >= L->nm - 1) {
        int k = L->nm - 1;
        layLevel(L->mp[k], L->mw[k], L->mh[k], u, v, c);
        return;
    }
    int k = (int)lod;
    double f = lod - k, c2[3];
    /* 두 단계 사이가 거의 끝이면 한 단계만 (차이 < 1.6 %) */
    if (f < 1.0 / 64) {
        layLevel(L->mp[k], L->mw[k], L->mh[k], u, v, c);
        return;
    }
    if (f > 63.0 / 64) {
        layLevel(L->mp[k + 1], L->mw[k + 1], L->mh[k + 1], u, v, c);
        return;
    }
    layLevel(L->mp[k], L->mw[k], L->mh[k], u, v, c);
    layLevel(L->mp[k + 1], L->mw[k + 1], L->mh[k + 1], u, v, c2);
    for (int q = 0; q < 3; q++) c[q] += (c2[q] - c[q]) * f;
}

static inline void laySample(const TerLay *L, double u, double v, double *c) { layLevel(L->px, L->w, L->h, u, v, c); }

static int grassAvg(TerGrass *G) { /* 풀잎 그림의 평균 색 (알파 가중) */
    if (G->avgok) return G->avgok > 0;
    int w, h;
    const unsigned char *px = ter_grass_px(G, &w, &h);
    G->avgok = -1;
    if (!px) return 0;
    double sc[3] = {0, 0, 0}, sa = 0;
    for (long q = 0; q < (long)w * h; q++) {
        double al = px[q * 4 + 3];
        for (int e = 0; e < 3; e++) sc[e] += px[q * 4 + e] * al;
        sa += al;
    }
    if (sa <= 0) return 0;
    for (int e = 0; e < 3; e++) G->avg[e] = (float)(sc[e] / sa);
    G->avgok = 1;
    return 1;
}

void ter_grass_far(Terra *T, int cx, int cz, unsigned char *out) {
    /* 덮임 = Σ 겹 몫 × min(1, 촘촘함 / 3) × min(1, 키 배율) — 0.2 이하 = 0 · 0.45 이상 = 다 (「일정 이상 쌓인 땅」) */
    int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja;
    if (cw > TER_CH) cw = TER_CH;
    if (chh > TER_CH) chh = TER_CH;
    int ok[8] = {0}, any = 0;
    for (int g = 0; g < 8; g++) {
        TerGrass *G = &T->G[g];
        ok[g] = G->dens > 0 && G->layer >= 0 && G->layer <= 7 && grassAvg(G);
        any |= ok[g];
    }
    for (int j = 0; j <= chh; j++)
        for (int i = 0; i <= cw; i++) {
            unsigned char *o = out + ((size_t)j * (cw + 1) + i) * 4;
            o[0] = o[1] = o[2] = o[3] = 0;
            if (!any) continue;
            float W8[8];
            vertW(T, ia + i, ja + j, W8);
            double cov = 0, c[3] = {0, 0, 0};
            for (int g = 0; g < 8; g++)
                if (ok[g]) {
                    TerGrass *G = &T->G[g];
                    double mul[3], sc;
                    ter_grass_mod(T, G, ia + i, ja + j, mul, &sc);
                    double k = W8[G->layer] * fmin(1, G->dens / 3) * fmin(1, sc);
                    if (k <= 0) continue;
                    cov += k;
                    for (int e = 0; e < 3; e++) c[e] += k * G->avg[e] * mul[e];
                }
            if (cov <= 0) continue;
            double a = (cov - 0.2) / 0.25;
            if (a <= 0) continue;
            if (a > 1) a = 1;
            a = a * a * (3 - 2 * a);
            for (int e = 0; e < 3; e++) o[e] = (unsigned char)fmin(255, c[e] / cov * 1.05 + 0.5);
            o[3] = (unsigned char)(a * 255 + 0.5);
        }
}

/* 뒤 스레드가 굽는 중인 일 · 1 = 그만 (지형을 바꾸는 명령이 끝까지 기다리지 않게) */
static void *volatile TB_JOBX;
static volatile int TB_ABT;

typedef struct {
    double tw, lodK[8];
    const float *NZ;
    Terra *T;
    int ia, ja, cw, chh, res, r0, g0, b0, anyImg;
    unsigned char *out;
    const float *W;
    double gt[8][4];
    int perTx, sg;
    const float *Wf;
    double avgL[8], hbD;
} BkX;

int TER_SQUARE; /* tra.setSquareMode — 겹 그림 경계를 칸 단위로 (칸마다 몫이 가장 큰 겹 하나 · 섞지 않음) */

static void bkRows(void *cx_, int y0, int y1) { /* 굽기: 텍셀 줄 y0 ~ y1 (일꾼 스레드에서 나눠 · 읽기만) */
    BkX *X = cx_;
    Terra *T = X->T;
    int ia = X->ia, ja = X->ja, cw = X->cw, chh = X->chh, res = X->res, r0 = X->r0, g0 = X->g0, b0 = X->b0;
    unsigned char *out = X->out;
    const float *W = X->W;
    double(*gt)[4] = X->gt;
    for (int ty = y0; ty < y1; ty++) {
        if (TB_ABT && X == TB_JOBX) return;
        for (int tx = 0; tx < res; tx++) {
            double fi = (tx + 0.5) / res * cw, fj = (ty + 0.5) / res * chh;
            int i = (int)fi, j = (int)fj;
            if (i > cw - 1) i = cw - 1;
            if (j > chh - 1) j = chh - 1;
            double u = fi - i, v = fj - j;
            const float *a = W + (j * (cw + 1) + i) * 8, *b = a + 8, *c = a + (cw + 1) * 8, *d = c + 8;
            double wx = T->lo[0] + (ia + fi) * T->dx, wz = T->lo[2] + (ja + fj) * T->dz, col[3] = {0, 0, 0};
            /* 가파른 곳: 위에서만 비추면 텍스쳐가 세로로 늘어남 → 세 방향 (위 · 옆 x · 옆 z) 에서 비춘 것을 법선으로 섞음
         * (triplanar) */
            size_t q00 = (size_t)(ja + j) * T->nx + ia + i, q01 = q00 + T->nx;
            double nn[3], wy = 0;
            for (int e = 0; e < 3; e++)
                nn[e] = (T->n[q00][e] * (1 - u) + T->n[q00 + 1][e] * u) * (1 - v) +
                        (T->n[q01][e] * (1 - u) + T->n[q01 + 1][e] * u) * v;
            double bxw = nn[0] * nn[0], byw = nn[1] * nn[1], bzw = nn[2] * nn[2];
            bxw *= bxw;
            byw *= byw;
            bzw *= bzw;
            double bs = bxw + byw + bzw + 1e-12;
            bxw /= bs;
            byw /= bs;
            bzw /= bs;
            int tri = byw < 0.97;
            if (tri)
                wy = T->lo[1] + (T->h[q00] * (1 - u) + T->h[q00 + 1] * u) * (1 - v) +
                     (T->h[q01] * (1 - u) + T->h[q01 + 1] * u) * v;
            /* 규칙 · 스플랫이 있으면 칸을 SG × SG 로 나눈 촘촘한 무게표 (bkSetup) 를 섞음 — 꼭짓점 무게만 섞으면 경계가
         * 격자 모양 (계단 · 마름모) 이 됨 */
            float wt[8];
            if (X->Wf) {
                int sg = X->sg, sw = cw * sg + 1;
                double gx = fi * sg, gz = fj * sg;
                int i2 = (int)gx, j2 = (int)gz;
                if (i2 > cw * sg - 1) i2 = cw * sg - 1;
                if (j2 > chh * sg - 1) j2 = chh * sg - 1;
                double u2 = gx - i2, v2 = gz - j2;
                const float *A = X->Wf + ((size_t)j2 * sw + i2) * 8, *B = A + 8, *Cc = A + (size_t)sw * 8, *D = Cc + 8;
                for (int k = 0; k < 8; k++)
                    wt[k] = (float)((A[k] * (1 - u2) + B[k] * u2) * (1 - v2) + (Cc[k] * (1 - u2) + D[k] * u2) * v2);
            } else
                for (int k = 0; k < 8; k++)
                    wt[k] = (float)((a[k] * (1 - u) + b[k] * u) * (1 - v) + (c[k] * (1 - u) + d[k] * u) * v);
            /* 칸 가운데 몫 (네 꼭짓점 평균) 이 가장 큰 겹 */
            if (TER_SQUARE) {
                int bk = 0;
                double bw = -1;
                for (int k = 0; k < 8; k++) {
                    double m = a[k] + b[k] + c[k] + d[k];
                    if (m > bw) {
                        bw = m;
                        bk = k;
                    }
                }
                for (int k = 0; k < 8; k++) wt[k] = k == bk;
            }
            double sk[8][3];
            int nk = 0, kk[8];
            for (int k = 0; k < 8; k++) {
                double w = wt[k];
                if (w < 0.004) continue;
                const TerLay *L = &T->L[k];
                double s[3];
                if (L->px && L->w > 0) {
                    /* 굽는 텍셀 하나가 덮는 그림 텍셀 수 → 밉맵 단계 (+1 = 더 세게 · 조각마다 한 번 셈) */
                    double tl = L->tile > 1e-9 ? L->tile : 1, lod = X->lodK[k];
                    laySampleL(L, wx / tl, wz / tl, lod, s);
                    { /* 되풀이 깨기: 3.4 배 큰 · 비튼 무늬를 섞고 (주기가 겹치지 않음) 아주 느린 잡음으로 밝기를 바꿈 */
                        double s2[3], ru = (wx * 0.80 - wz * 0.60) / (tl * 3.4),
                                      rv = (wx * 0.60 + wz * 0.80) / (tl * 3.4);
                        laySampleL(L, ru + 0.37, rv + 0.71, lod - 1.77, s2);
                        /* 느린 잡음은 꼭짓점에서 한 번 (텍셀마다 perlin 을 부르지 않음) */
                        const float *na = X->NZ + (j * (cw + 1) + i) * 16 + k * 2, *nb = na + 16,
                                    *nc = na + (cw + 1) * 16, *nd = nc + 16;
                        double nz = (na[0] * (1 - u) + nb[0] * u) * (1 - v) + (nc[0] * (1 - u) + nd[0] * u) * v,
                               mx = 0.35 + 0.25 * nz,
                               br = 1 + 0.12 * ((na[1] * (1 - u) + nb[1] * u) * (1 - v) +
                                                (nc[1] * (1 - u) + nd[1] * u) * v);
                        for (int e = 0; e < 3; e++) s[e] = (s[e] * (1 - mx) + s2[e] * mx) * br;
                    }
                    if (tri) {
                        double sx[3], sz[3]; /* 몫이 0.4 % 아래인 옆면은 읽지 않음 (그 몫은 윗면 색으로) */
                        if (bxw > 0.004) laySampleL(L, wz / tl, -wy / tl, lod, sx);
                        else
                            for (int e = 0; e < 3; e++) sx[e] = s[e];
                        if (bzw > 0.004) laySampleL(L, wx / tl, -wy / tl, lod, sz);
                        else
                            for (int e = 0; e < 3; e++) sz[e] = s[e];
                        for (int e = 0; e < 3; e++) s[e] = s[e] * byw + sx[e] * bxw + sz[e] * bzw;
                    }
                } else {
                    s[0] = r0;
                    s[1] = g0;
                    s[2] = b0;
                }
                if (gt[k][3] > 0) {
                    double lm[3] = {1, 1, 1}, ls = 1, gm = gt[k][3];
                    /* tintGrass · scaleGrass 도 땅 색에 */
                    if (T->gtint || T->gsc) {
                        ter_grass_mod(T, NULL, ia + fi, ja + fj, lm, &ls);
                        gm *= fmin(1, fmax(0, ls));
                    }
                    for (int e = 0; e < 3; e++) s[e] += (gt[k][e] * lm[e] - s[e]) * gm;
                }
                for (int q = 0; q < 3; q++) sk[nk][q] = s[q];
                kk[nk++] = k;
            }
            /* 높이 섞기: 겹마다 무늬의 밝기 차 (그 겹 평균보다 밝은 = 튀어나온 곳) 를 무게에 더해, 가장 높은 것에서 hbD
         * 안쪽만 남김 → 경계가 무늬 (돌 틈 · 눈 덩이) 를 따라 깔끔하게 갈림 */
            if (nk > 1 && X->hbD > 0) {
                double v8[8], mx = -1e9, bs = 0;
                for (int n = 0; n < nk; n++) {
                    double l = (0.3 * sk[n][0] + 0.59 * sk[n][1] + 0.11 * sk[n][2]) / 255 - X->avgL[kk[n]];
                    v8[n] = wt[kk[n]] + 0.45 * l;
                    if (v8[n] > mx) mx = v8[n];
                }
                for (int n = 0; n < nk; n++) {
                    v8[n] = v8[n] - (mx - X->hbD);
                    if (v8[n] < 0) v8[n] = 0;
                    bs += v8[n];
                }
                if (bs > 1e-9)
                    for (int n = 0; n < nk; n++)
                        for (int q = 0; q < 3; q++) col[q] += v8[n] / bs * sk[n][q];
            } else
                for (int n = 0; n < nk; n++)
                    for (int q = 0; q < 3; q++) col[q] += wt[kk[n]] * sk[n][q];
            if (!X->anyImg) {
                col[0] = r0;
                col[1] = g0;
                col[2] = b0;
            }
            unsigned char *o = out + ((size_t)ty * res + tx) * 4;
            for (int q = 0; q < 3; q++) o[q] = (unsigned char)(col[q] < 0 ? 0 : col[q] > 255 ? 255 : col[q] + 0.5);
            o[3] = 255;
        }
    }
}

/* 굽기 준비 (무게 · 잡음 표) — 줄 굽기는 bkRows */
static void bkSetup(Terra *T, int cx, int cz, int res, unsigned char *out, BkX *Xp) {
    /* 풀이 자라는 겹은 땅 색을 풀잎 평균 색 쪽으로 (풀이 성겨지는 먼 곳 · 풀 거리 밖에서도 풀밭으로 보이게) */
    double gt[8][4];
    memset(gt, 0, sizeof gt);
    for (int g = 0; g < 8; g++) {
        TerGrass *G = &T->G[g];
        if (!(G->dens > 0) || G->layer < 0 || G->layer > 7) continue;
        int w, h;
        const unsigned char *px = ter_grass_px(G, &w, &h);
        if (!px) continue;
        double sc[3] = {0, 0, 0}, sa = 0;
        for (long q = 0; q < (long)w * h; q++) {
            double al = px[q * 4 + 3];
            for (int e = 0; e < 3; e++) sc[e] += px[q * 4 + e] * al;
            sa += al;
        }
        if (sa <= 0) continue;
        double m = 0.65 * fmin(1, G->dens / 3);
        for (int e = 0; e < 3; e++) gt[G->layer][e] = sc[e] / sa * 1.05 * (G->tset ? G->tint[e] / 255.0 : 1);
        gt[G->layer][3] = fmax(gt[G->layer][3], m);
    }
    int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja;
    if (cw > TER_CH) cw = TER_CH;
    if (chh > TER_CH) chh = TER_CH;
    /* 굽기는 뒤 스레드에서도 돌므로 static 버퍼 없음 */
    int nv = (cw + 1) * (chh + 1);
    float *W = jb_alloc(sizeof(float) * 8 * nv);
    for (int k = 0; k < 8; k++) layLoad(&T->L[k]);
    for (int j = 0; j <= chh; j++)
        for (int i = 0; i <= cw; i++) vertW(T, ia + i, ja + j, W + (j * (cw + 1) + i) * 8);
    float *NZ = jb_alloc(sizeof(float) * 16 * nv);
    for (int j = 0; j <= chh; j++)
        for (int i = 0; i <= cw; i++) {
            double wx = T->lo[0] + (ia + i) * T->dx, wz = T->lo[2] + (ja + j) * T->dz;
            float *z = NZ + (j * (cw + 1) + i) * 16;
            for (int k = 0; k < 8; k++) {
                double tl = T->L[k].tile > 1e-9 ? T->L[k].tile : 1;
                if (!T->L[k].px) {
                    z[k * 2] = z[k * 2 + 1] = 0;
                    continue;
                }
                z[k * 2] = (float)perlin(wx / (tl * 7.3) + k * 13.1, wz / (tl * 7.3) - k * 7.7);
                z[k * 2 + 1] = (float)perlin(wx / (tl * 17.0) - 31.4, wz / (tl * 17.0) + k * 5.3);
            }
        }
    int r0, g0, b0;
    {
        const char *x = T->color[0] == '#' ? T->color + 1 : T->color;
        unsigned v = (unsigned)strtoul(x, NULL, 16);
        if (strlen(x) == 3) {
            r0 = (v >> 8 & 15) * 17;
            g0 = (v >> 4 & 15) * 17;
            b0 = (v & 15) * 17;
        } else {
            r0 = v >> 16 & 255;
            g0 = v >> 8 & 255;
            b0 = v & 255;
        }
    }
    BkX X;
    X.NZ = NZ;
    X.tw = fmax(cw * T->dx, chh * T->dz) / res;
    for (int k = 0; k < 8; k++) {
        const TerLay *L = &T->L[k];
        double tl = L->tile > 1e-9 ? L->tile : 1;
        if (L->px) {
            double r_ = log2(fmax(X.tw * L->w / tl, 1e-9));
            {
                static int blur = -1;
                if (blur < 0) blur = getenv("JDH_TEXBLUR") != NULL;
                X.lodK[k] = r_ + (blur ? 1.0 : 0.0) + fmax(0, r_ - 2.0);
            }
        } /* 한 단계 더 흐리게 (+1) 뺌 · JDH_TEXBLUR=1 = 예전 */ else
            X.lodK[k] = 0;
    } /* 먼 (낮은 해상도) 조각은 밉맵을 더 세게 → 타일 무늬가 뭉개짐 */
    X.T = T;
    X.ia = ia;
    X.ja = ja;
    X.cw = cw;
    X.chh = chh;
    X.res = res;
    X.r0 = r0;
    X.g0 = g0;
    X.b0 = b0;
    X.out = out;
    X.W = W;
    memcpy(X.gt, gt, sizeof gt);
    X.anyImg = 0;
    for (int k = 0; k < 8; k++)
        if (T->L[k].img) X.anyImg = 1;
    {
        static int ob = -1;
        if (ob < 0) ob = getenv("JDH_OLDBLEND") != NULL; /* 예전 (꼭짓점 무게 · 직선 섞기) */
        int rl = 0;
        for (int k = 0; k < 8; k++)
            if (T->L[k].img && T->L[k].rule) rl = 1;
        /* 칸 하나에 텍셀 8 개 이상일 때만 (먼 · 흐린 조각은 꼭짓점 무게로 충분) */
        X.perTx = !ob && (rl || T->splat);
        X.Wf = NULL;
        X.sg = cw > 0 ? res / cw / 4 : 1;
        if (X.sg > 4) X.sg = 4;
        if (X.perTx && X.sg >= 2) {
            int sg = X.sg, sw = cw * sg + 1, sh = chh * sg + 1;
            float *Wf = jb_alloc(sizeof(float) * 8 * (size_t)sw * sh);
            for (int j2 = 0; j2 < sh; j2++)
                for (int i2 = 0; i2 < sw; i2++) {
                    int i = i2 / sg, j = j2 / sg;
                    if (i > cw - 1) i = cw - 1;
                    if (j > chh - 1) j = chh - 1;
                    double u = (double)i2 / sg - i, v = (double)j2 / sg - j;
                    size_t q00 = (size_t)(ja + j) * T->nx + ia + i, q01 = q00 + T->nx;
                    double nn[3];
                    for (int e = 0; e < 3; e++)
                        nn[e] = (T->n[q00][e] * (1 - u) + T->n[q00 + 1][e] * u) * (1 - v) +
                                (T->n[q01][e] * (1 - u) + T->n[q01 + 1][e] * u) * v;
                    double nl = sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]) + 1e-12,
                           y = T->lo[1] + (T->h[q00] * (1 - u) + T->h[q00 + 1] * u) * (1 - v) +
                               (T->h[q01] * (1 - u) + T->h[q01 + 1] * u) * v;
                    double pm[8], *pp = NULL;
                    if (T->paint) {
                        const unsigned char *P0 = T->paint + q00 * 8, *P1 = P0 + 8, *P2 = T->paint + q01 * 8,
                                            *P3 = P2 + 8;
                        for (int m = 0; m < 8; m++)
                            pm[m] = (P0[m] * (1 - u) + P1[m] * u) * (1 - v) + (P2[m] * (1 - u) + P3[m] * u) * v;
                        pp = pm;
                    }
                    wAt(T, ia + i + u, ja + j + v, y, acos(fmin(1, fmax(-1, nn[1] / nl))) * 180 / M_PI, pp,
                        Wf + ((size_t)j2 * sw + i2) * 8);
                }
            X.Wf = Wf;
        }
        for (int k = 0; k < 8; k++) {
            const TerLay *L = &T->L[k];
            X.avgL[k] = 0.5;
            if (L->px && L->nm > 0) {
                const unsigned char *m = L->mp[L->nm - 1];
                X.avgL[k] = (0.3 * m[0] + 0.59 * m[1] + 0.11 * m[2]) / 255;
            }
        }
        double lv = 0;
        for (int k = 0; k < 8; k++)
            if (X.lodK[k] > lv) lv = X.lodK[k];
        /* 먼 (흐리게 굽는) 조각은 경계를 조금 넓게 (가물거림 없게) */
        X.hbD = ob ? 0 : 0.10 + 0.08 * fmin(1, fmax(0, lv - 2) / 4);
    }
    *Xp = X;
}

#include <time.h>

/* 개발용 JDH_BAKEBENCH (굽기 속도) */
static double bkNowMs(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

/* (코어 몫 자동) 뒤 굽기 스레드는 화면이 밀리는 동안 (render.c frPressure) 일꾼 스레드를 빌리지 않고 혼자 16 줄씩
 *   굽고, 코어가 2 개 이하면 그만큼 쉼 (반반) — 그리는 스레드가 코어를 받도록
 *   (우선순위를 낮추면 코어가 적은 PC 에서 아예 못 돌아 멈추던 것 대신 · 몫으로 나눔) · JDH_NOBAKESHARE=1 끔 */
static JB_TLS int TB_SELF;

typedef struct {
    void *X;
    int y0;
} BkOff;

static void bkRowsOff(void *c, int a, int b) {
    BkOff *o = c;
    bkRows(o->X, o->y0 + a, o->y0 + b);
}

extern int rd_frame_press(void);

static void bkRun(int res, void *X) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOBAKESHARE") != NULL;
    if (off || !TB_SELF || !rd_frame_press()) {
        jb_pfor(res, bkRows, X, 63);
        return;
    }
    for (int y = 0; y < res; y += 16) {
        int y1 = y + 16 < res ? y + 16 : res;
        double t0 = bkNowMs();
        bkRows(X, y, y1);
        if (rd_frame_press()) {
            if (jb_core_count() > 2) continue;
            double d = bkNowMs() - t0;
            if (d > 4) d = 4;
            if (d > 0.05) {
                struct timespec s = {0, (long)(d * 1e6)};
                nanosleep(&s, NULL);
            }
        }
        /* 밀림이 풀리면 나머지는 다시 나눠서 */
        else if (y1 < res) {
            jb_pfor(res - y1, bkRowsOff, &(BkOff){X, y1}, 63);
            break;
        }
    }
}

void ter_bake(Terra *T, int cx, int cz, int res, unsigned char *out) {
    static int bb = -1;
    static double bt;
    static long bn, bc;
    if (bb < 0) bb = getenv("JDH_BAKEBENCH") != NULL;
    double b0_ = bb ? bkNowMs() : 0;
    BkX X;
    bkSetup(T, cx, cz, res, out, &X);
    if (TB_SELF) TB_JOBX = &X;
    bkRun(res, &X);
    if (TB_SELF) TB_JOBX = NULL;
    free((void *)X.W);
    free((void *)X.NZ);
    free((void *)X.Wf);
    if (bb) {
        bt += bkNowMs() - b0_;
        bn += (long)res * res;
        if (++bc % 100 == 0) fprintf(stderr, "[bake] %ld 번 · %.1f ns/텍셀\n", bc, bt * 1e6 / bn);
    }
}

void ter_bake_prep(
    Terra *T) { /* 굽기 전에 본 스레드에서: 겹 그림 · 풀잎 그림 읽기 (뒤 스레드가 늦게 읽다 겹치지 않게) */
    for (int k = 0; k < 8; k++) layLoad(&T->L[k]);
    for (int g = 0; g < 8; g++)
        if (T->G[g].dens > 0) {
            int w, h;
            ter_grass_px(&T->G[g], &w, &h);
        }
}

/* 뒤 스레드 굽기 (Sodium 처럼 조각 만들기를 그리기와 떼어 냄): 본 스레드는 요청만 · 다 된 것만 올림 · 그동안은 있는
 *   (흐린) 그림
 *   지형을 바꾸거나 지우는 명령 (terCall · ter_free) 은 ter_bake_pause 로 굽는 중인 일이 끝나길 기다리고 새 일을 멈춤
 *     (다음 그리기에서 다시 풀림) */
#define TBQ 48

/* seen = 마지막으로 물어본 차례 (안 보이게 된 조각의 일이 칸을 막지 않게 오래된 것부터 비움) */
typedef struct {
    Terra *T;
    int k, res, ver, st;
    unsigned char *px;
    long seen;
} TBJob;

static long TB_TICK;
/* 다 구운 그림은 기다리는 일보다 TB_KEEP3 번 더 묻는 동안 둠 — 조각이 많은 큰 지형 (산 · 1000 조각 넘게 묻는 프레임)
 *   에서 큐가 늘 차 있어,
 *   다 구운 2048 그림이 그 조각이 다시 묻기 전에 밀려 버려지고 다시 굽기를 되풀이함 (가까운 땅이 32 px 흐린 그림에
 *     머묾) · JDH_TBKEEP=0 = 예전 */
#define TB_KEEP3 tbKeep3()

/* st 0 빈칸 · 1 기다림 · 2 굽는 중 · 3 다 됨 */
static long tbKeep3(void) {
    static long v = -1;
    if (v < 0) {
        const char *e = getenv("JDH_TBKEEP");
        v = e ? atol(e) : 64L * 48;
    }
    return v;
}

static TBJob TBJ[TBQ];
#if !defined(__wasm__) && !defined(__EMSCRIPTEN__) && !defined(JB_COOPBAKE)
#include <pthread.h>
static pthread_mutex_t TB_M = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t TB_C = PTHREAD_COND_INITIALIZER, TB_D = PTHREAD_COND_INITIALIZER;
static int TB_ON, TB_PAUSE, TB_BUSY;

static void *tbWork(void *a) {
    TB_SELF = 1;
    jb_thread_prio(-1); /* 뒤 굽기는 그리는 스레드보다 낮게 */
    (void)a;
    for (;;) {
        pthread_mutex_lock(&TB_M);
        int b = -1;
        /* 큰 (가까운) 것 먼저 */
        for (;;) {
            b = -1;
            if (!TB_PAUSE)
                for (int i = 0; i < TBQ; i++)
                    if (TBJ[i].st == 1 && (b < 0 || TBJ[i].res > TBJ[b].res)) b = i;
            if (b >= 0) break;
            pthread_cond_wait(&TB_C, &TB_M);
        }
        TBJob J = TBJ[b];
        TBJ[b].st = 2;
        TB_BUSY = 1;
        pthread_mutex_unlock(&TB_M);
        unsigned char *px = jb_alloc((size_t)J.res * J.res * 4);
        ter_bake(J.T, J.k % J.T->cnx, J.k / J.T->cnx, J.res, px);
        pthread_mutex_lock(&TB_M);
        TB_BUSY = 0;
        int ab = TB_ABT;
        TB_ABT = 0;
        if (TBJ[b].st == 2 && TBJ[b].T && ab) {
            free(px);
            TBJ[b].st = 1;
        } else if (TBJ[b].st == 2 && TBJ[b].T) {
            TBJ[b].px = px;
            TBJ[b].st = 3;
        } else {
            free(px);
            TBJ[b].st = 0;
        }
        pthread_cond_broadcast(&TB_D);
        pthread_mutex_unlock(&TB_M);
    }
    return NULL;
}

/* 굽는 중이면 줄 사이에서 그만두게 하고 (일은 다시 기다림으로) 그것만 기다림 · JDH_BAKEWAIT=1 = 예전 (끝까지 기다림)
 * */
void ter_bake_pause(void) {
    if (!TB_ON) return;
    pthread_mutex_lock(&TB_M);
    TB_PAUSE = 1;
    if (TB_BUSY && !getenv("JDH_BAKEWAIT")) TB_ABT = 1;
    while (TB_BUSY) pthread_cond_wait(&TB_D, &TB_M);
    pthread_mutex_unlock(&TB_M);
}

void ter_bake_resume(void) {
    if (!TB_ON || !TB_PAUSE) return;
    pthread_mutex_lock(&TB_M);
    TB_PAUSE = 0;
    pthread_cond_signal(&TB_C);
    pthread_mutex_unlock(&TB_M);
}

/* 1 = 다 된 그림 (px 넘겨받음) · 0 = 아직 (요청해 둠) · -1 = 뒤 스레드 없음 */
int ter_bake_poll(Terra *T, int k, int res, int ver, unsigned char **px, int *rres, int *rver) {
    if (!TB_ON) {
        const char *e = getenv("JDH_SYNCBAKE");
        if (e && *e == '1') return -1;
        pthread_t t;
        pthread_attr_t at;
        pthread_attr_init(&at);
        pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&t, &at, tbWork, NULL)) return -1;
        TB_ON = 1;
    }
    pthread_mutex_lock(&TB_M);
    int r = 0, fr = -1, me = -1;
    TB_TICK++;
    int old = -1;
    for (int i = 0; i < TBQ; i++) {
        if (TBJ[i].st && TBJ[i].T == T && TBJ[i].k == k) {
            me = i;
            break;
        }
        if (!TBJ[i].st && fr < 0) fr = i;
        if ((TBJ[i].st == 1 || TBJ[i].st == 3) && (old < 0 || TBJ[i].seen + (TBJ[i].st == 3 ? TB_KEEP3 : 0) <
                                                                  TBJ[old].seen + (TBJ[old].st == 3 ? TB_KEEP3 : 0)))
            old = i;
    }
    /* 칸이 다 찼으면 오래 안 물어본 일을 비움 — 다 구운 것은 훨씬 오래 둠 */
    if (me < 0 && fr < 0 && old >= 0 && TB_TICK - TBJ[old].seen > 4 * TBQ + (TBJ[old].st == 3 ? TB_KEEP3 : 0)) {
        free(TBJ[old].px);
        TBJ[old].px = NULL;
        TBJ[old].st = 0;
        fr = old;
    }
    if (me >= 0) TBJ[me].seen = TB_TICK;
    else if (fr >= 0) TBJ[fr].seen = TB_TICK;
    if (me >= 0 && TBJ[me].st == 3) {
        *px = TBJ[me].px;
        *rres = TBJ[me].res;
        *rver = TBJ[me].ver;
        TBJ[me].st = 0;
        TBJ[me].px = NULL;
        r = 1;
    } else if (me >= 0 && TBJ[me].st == 1) {
        TBJ[me].res = res;
        TBJ[me].ver = ver;
    } else if (me < 0 && fr >= 0) {
        TBJ[fr].T = T;
        TBJ[fr].k = k;
        TBJ[fr].res = res;
        TBJ[fr].ver = ver;
        TBJ[fr].px = NULL;
        TBJ[fr].st = 1;
        pthread_cond_signal(&TB_C);
    }
    pthread_mutex_unlock(&TB_M);
    return r;
}

static void tbDrop(Terra *T) { /* 지형을 지울 때 (멈춘 채로 부름 → 굽는 중인 일은 없음): 이 지형의 일 지우기 */
    if (!TB_ON) return;
    pthread_mutex_lock(&TB_M);
    for (int i = 0; i < TBQ; i++)
        if (TBJ[i].st && TBJ[i].T == T) {
            free(TBJ[i].px);
            TBJ[i].px = NULL;
            TBJ[i].T = NULL;
            TBJ[i].st = 0;
        }
    pthread_mutex_unlock(&TB_M);
}
#else
/* HTML (wasm · 스레드 없음): 뒤 스레드 대신 한 프레임에 정해진 시간만큼 줄 단위로 나눠 굽기 (큰 조각 하나를 한 번에
 *   굽다 끊기던 것)
 *   ter_bake_step(ms) 를 프레임마다 (terDraw 처음) 부름 · 일은 큰 (가까운) 것 먼저 · 다 된 것은 poll 이 넘겨줌 */
static int TB_PAUSE;
static int TB_CUR = -1;
static BkX TB_X;
static int TB_ROW;

static void tbAbort(void) {
    if (TB_CUR >= 0) {
        free((void *)TB_X.W);
        free((void *)TB_X.NZ);
        free((void *)TB_X.Wf);
        TB_CUR = -1;
    }
}

void ter_bake_pause(void) {
    if (TB_CUR >= 0) {
        TBJob *J = &TBJ[TB_CUR];
        free(J->px);
        J->px = NULL;
        J->st = 1;
        tbAbort();
    }
    TB_PAUSE = 1;
}

void ter_bake_resume(void) { TB_PAUSE = 0; }

void ter_bake_step(double ms) {
    if (TB_PAUSE) return;
    double t0 = perf_now();
    while (perf_now() - t0 < ms) {
        /* 작은 것 (흐린 조각) 먼저 · 4 배씩 차례로 올라가므로 가까운 조각도 곧 선명해짐 */
        if (TB_CUR < 0) {
            int b = -1;
            for (int i = 0; i < TBQ; i++)
                if (TBJ[i].st == 1 &&
                    (b < 0 || TBJ[i].res < TBJ[b].res || (TBJ[i].res == TBJ[b].res && TBJ[i].seen > TBJ[b].seen)))
                    b = i;
            if (b < 0) return;
            TBJob *J = &TBJ[b];
            J->st = 2;
            J->px = jb_alloc((size_t)J->res * J->res * 4);
            bkSetup(J->T, J->k % J->T->cnx, J->k / J->T->cnx, J->res, J->px, &TB_X);
            TB_CUR = b;
            TB_ROW = 0;
        }
        TBJob *J = &TBJ[TB_CUR];
        int n = 8;
        if (TB_ROW + n > J->res) n = J->res - TB_ROW;
        bkRows(&TB_X, TB_ROW, TB_ROW + n);
        TB_ROW += n;
        if (TB_ROW >= J->res) {
            J->st = 3;
            free((void *)TB_X.W);
            free((void *)TB_X.NZ);
            free((void *)TB_X.Wf);
            TB_CUR = -1;
        }
    }
}

int ter_bake_poll(Terra *T, int k, int res, int ver, unsigned char **px, int *rres, int *rver) {
    {
        const char *e = getenv("JDH_SYNCBAKE");
        if (e && *e == '1') return -1;
    }
    int r = 0, fr = -1, me = -1;
    TB_TICK++;
    int old = -1;
    for (int i = 0; i < TBQ; i++) {
        if (TBJ[i].st && TBJ[i].T == T && TBJ[i].k == k) {
            me = i;
            break;
        }
        if (!TBJ[i].st && fr < 0) fr = i;
        if ((TBJ[i].st == 1 || TBJ[i].st == 3) && (old < 0 || TBJ[i].seen + (TBJ[i].st == 3 ? TB_KEEP3 : 0) <
                                                                  TBJ[old].seen + (TBJ[old].st == 3 ? TB_KEEP3 : 0)))
            old = i;
    }
    /* 칸이 다 찼으면 오래 안 물어본 일을 비움 — 다 구운 것은 훨씬 오래 둠 */
    if (me < 0 && fr < 0 && old >= 0 && TB_TICK - TBJ[old].seen > 4 * TBQ + (TBJ[old].st == 3 ? TB_KEEP3 : 0)) {
        free(TBJ[old].px);
        TBJ[old].px = NULL;
        TBJ[old].st = 0;
        fr = old;
    }
    if (me >= 0) TBJ[me].seen = TB_TICK;
    else if (fr >= 0) TBJ[fr].seen = TB_TICK;
    if (me >= 0 && TBJ[me].st == 3) {
        *px = TBJ[me].px;
        *rres = TBJ[me].res;
        *rver = TBJ[me].ver;
        TBJ[me].st = 0;
        TBJ[me].px = NULL;
        r = 1;
    } else if (me >= 0 && TBJ[me].st == 1) {
        TBJ[me].res = res;
        TBJ[me].ver = ver;
    } else if (me < 0 && fr >= 0) {
        TBJ[fr].T = T;
        TBJ[fr].k = k;
        TBJ[fr].res = res;
        TBJ[fr].ver = ver;
        TBJ[fr].px = NULL;
        TBJ[fr].st = 1;
    }
    return r;
}

static void tbDrop(Terra *T) {
    if (TB_CUR >= 0 && TBJ[TB_CUR].T == T) tbAbort();
    for (int i = 0; i < TBQ; i++)
        if (TBJ[i].st && TBJ[i].T == T) {
            free(TBJ[i].px);
            TBJ[i].px = NULL;
            TBJ[i].T = NULL;
            TBJ[i].st = 0;
        }
}
#endif
#if !defined(__wasm__) && !defined(__EMSCRIPTEN__) && !defined(JB_COOPBAKE)
void ter_bake_step(double ms) { (void)ms; }
#endif
/* 눈 → p 의 선을 따라 (칸 크기마다 · 256 번까지) 지형 아래로 들어가는지 */
int ter_occluded(const Terra *T, const double *eye, const double *p) {
    double d[3] = {p[0] - eye[0], p[1] - eye[1], p[2] - eye[2]}, L = sqrt(d[0] * d[0] + d[2] * d[2]);
    if (L < 1e-9) return 0;
    int n = (int)(L / fmin(T->dx, T->dz));
    if (n < 8) n = 8;
    if (n > 256) n = 256;
    double cw = TER_CH * T->dx, chh = TER_CH * T->dz, tol = 1e-3 * (1 + T->ext[1]);
    /* 선을 이 지형의 xz 사각형으로 자름 — 밖의 점은 ter_at 이 0 이라 결과는 같음 (지형이 여럿이면 대부분 선이 다른
     * 지형 위라 256 번을 헛돌던 것) */
    double ta = 0, tb = 1;
    for (int a = 0; a < 2; a++) {
        double dd = d[a * 2], o = eye[a * 2], lo = T->lo[a * 2],
               hi = lo + (a ? (T->nz - 1) * T->dz : (T->nx - 1) * T->dx);
        if (fabs(dd) < 1e-12) {
            if (o < lo || o > hi) return 0;
            continue;
        }
        double t0 = (lo - o) / dd, t1 = (hi - o) / dd;
        if (t0 > t1) {
            double q = t0;
            t0 = t1;
            t1 = q;
        }
        if (t0 > ta) ta = t0;
        if (t1 < tb) tb = t1;
    }
    if (ta > tb) return 0;
    int k0 = (int)floor(ta * n);
    if (k0 < 1) k0 = 1;
    int k1 = (int)ceil(tb * n);
    if (k1 > n) k1 = n;
    for (int k = k0; k < k1; k++) {
        double t = (double)k / n;
        if (t > 0.97) break;
        double x = eye[0] + d[0] * t, y = eye[1] + d[1] * t, z = eye[2] + d[2] * t, hy;
        /* 조각 (32 칸) 의 가장 높은 꼭짓점보다 이 조각 안의 선이 다 위면 조각 끝까지 건너뜀 — 결과는 같음 (조각 안 땅
         * ≤ ymax) */
        {
            int ci = (int)floor((x - T->lo[0]) / cw), cj = (int)floor((z - T->lo[2]) / chh);
            if (ci >= 0 && cj >= 0 && ci < T->cnx && cj < T->cnz) {
                const TerChunk *C = &T->ch[cj * T->cnx + ci];
                double top = T->lo[1] + C->ymax;
                double te = 1e300;
                for (int a = 0; a < 2; a++) {
                    double dd = d[a * 2], o = eye[a * 2], lo = T->lo[a * 2] + (a ? cj * chh : ci * cw),
                           hi = lo + (a ? chh : cw);
                    if (dd > 1e-12) te = fmin(te, (hi - o) / dd);
                    else if (dd < -1e-12) te = fmin(te, (lo - o) / dd);
                }
                if (te > t) {
                    double ye = eye[1] + d[1] * fmin(te, 1.0);
                    if (fmin(y, ye) >= top) {
                        int kk = (int)ceil(te * n);
                        if (kk > k) {
                            k = kk - 1;
                            continue;
                        }
                    }
                }
            }
        }
        if (ter_at(T, x, z, &hy, NULL) && y < hy - tol) return 1;
    }
    return 0;
}

static unsigned pngCrc(unsigned c, const unsigned char *b, size_t n) {
    static unsigned t[256];
    if (!t[1])
        for (unsigned i = 0; i < 256; i++) {
            unsigned k = i;
            for (int j = 0; j < 8; j++) k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1;
            t[i] = k;
        }
    for (size_t i = 0; i < n; i++) c = t[(c ^ b[i]) & 255] ^ (c >> 8);
    return c;
}
