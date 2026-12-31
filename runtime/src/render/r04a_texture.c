/* render/r04a_texture.c — 지형 텍스쳐 · 텍스쳐 풀
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---- Terra 지형 그리기 ----
 *   32 칸 조각마다: 시야 밖 · 거리 밖이면 건너뜀 → 칸이 화면에서 차지하는 크기로 걸음 (1 · 2 · 4 … 32 칸) → 걸음이
 *     다른 이웃과의 틈은 치마 (틈 깊이만큼 아래로 내린 벽)
 *   텍스쳐 = 겹을 섞어 구운 조각 그림 (가까울수록 큼 · 16 ~ 2048 (기본 그리기 1024) · 프레임마다 굽는 양 한도 ·
 *     처음엔 작게 → 점점 선명) · 빛 = 꼭짓점 법선 (부드러운 음영)
 *   기본 그리기 (깊이 버퍼 없음): 지형은 늘 먼저 (가장 낮은 바닥 층) + 언덕 뒤로 완전히 가려진 모델은 건너뜀 ·
 *     GLManager: 깊이 버퍼 */
static long TER_FRAME;
static long TER_BUDGET;

void rd_ter_gone_grass(TerGrass *g) {
    if (g->tex) SDL_DestroyTexture((SDL_Texture *)g->tex);
    g->tex = NULL;
    for (int k = 0; k < 3; k++) {
        if (g->texL[k]) SDL_DestroyTexture((SDL_Texture *)g->texL[k]);
        g->texL[k] = NULL;
    }
}

static void rd_ter_fb_free(Terra *T);

static void tdDrop(Terra *T) {
    TDet *D = T->det;
    if (!D) return;
    tdFreeGPU(D);
    free(D->wb[0]);
    free(D->wb[1]);
    free(D->cv);
    free(D);
    T->det = NULL;
}

/* 가까운 땅 직접 칠하기: 겹 그림 (불러온 뒤 한 번) · 몫 그림 (카메라 가까운 조각 · 데이터가 바뀐 조각만 · 프레임에 3
 * ms 까지) */
extern int TER_SQUARE; /* terra.c tra.setSquareMode: 몫 그림에 칸마다 겹 하나 (uTdH.xy < 0 = 칸 가운데 읽기) */

static TDet *tdPrep(Terra *T) {
    if (TD_ON < 0) TD_ON = getenv("JDH_NOTERDET") == NULL;
    if (!TD_ON || !GLON || T->nx < 2 || T->nz < 2 || T->nx > 2049 || T->nz > 2049 || !T->ch) return NULL;
    TDet *D = T->det;
    if (D && (D->nx != T->nx || D->nz != T->nz || D->ncv != T->cnx * T->cnz)) {
        tdDrop(T);
        D = NULL;
    }
    if (!D) {
        static int ids;
        D = T->det = jb_calloc(sizeof *D);
        D->id = ++ids;
        D->nx = T->nx;
        D->nz = T->nz;
        D->ncv = T->cnx * T->cnz;
        D->wb[0] = jb_calloc((size_t)D->nx * D->nz * 4);
        D->wb[1] = jb_calloc((size_t)D->nx * D->nz * 4);
        D->cv = jb_alloc(sizeof(int) * D->ncv);
        for (int k = 0; k < D->ncv; k++) D->cv[k] = -1;
    }
    int nl = 0;
    for (int k = 0; k < 8; k++) {
        const TerLay *L = &T->L[k];
        int full = 0;
        /* 밉맵이 다 만들어진 뒤에만 (굽는 스레드가 만드는 중일 수 있음) */
        if (L->px && L->w > 0 && L->h > 0) {
            int m = L->w > L->h ? L->w : L->h, lv = 1;
            while (m > 1 && lv < 12) {
                m >>= 1;
                lv++;
            }
            full = L->nm >= lv && L->mp[0] == L->px;
        }
        const unsigned char *px = full ? L->px : NULL;
        if (px != D->lpx[k]) {
            D->lpx[k] = px;
            if (px) tdLayUp(D, k, L);
        }
        double tl = L->tile > 1e-9 ? L->tile : 1;
        D->P[8 + k * 4] = px ? (float)(1 / tl) : 0;
        D->P[9 + k * 4] = px ? (float)L->w : 0;
        D->P[10 + k * 4] = (float)(WO[0] / tl - floor(WO[0] / tl));
        D->P[11 + k * 4] = (float)(WO[2] / tl - floor(WO[2] / tl)); /* 원점 이동만큼 무늬 위상 */
        nl += px != NULL;
    }
    if (!nl) return NULL;
    D->P[0] = WOF(T->lo[0], 0);
    D->P[1] = WOF(T->lo[2], 2);
    D->P[2] = (float)(1 / (T->nx * T->dx));
    D->P[3] = (float)(1 / (T->nz * T->dz));
    D->P[4] = (TER_SQUARE ? -0.5f : 0.5f) / T->nx;
    D->P[5] = (TER_SQUARE ? -0.5f : 0.5f) / T->nz;
    D->P[6] = (float)TD_R;
    D->P[7] = 0;
    double t0 = perf_now();
    for (int cz = 0; cz < T->cnz; cz++)
        for (int cx = 0; cx < T->cnx; cx++) {
            int k = cz * T->cnx + cx;
            TerChunk *C = &T->ch[k];
            if (D->cv[k] == C->ver) continue;
            int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja;
            if (cw > TER_CH) cw = TER_CH;
            if (chh > TER_CH) chh = TER_CH;
            if (cw <= 0 || chh <= 0) continue;
            double x0 = T->lo[0] + ia * T->dx, x1 = x0 + cw * T->dx, z0 = T->lo[2] + ja * T->dz, z1 = z0 + chh * T->dz,
                   ex = C3E[0] < x0   ? x0 - C3E[0]
                        : C3E[0] > x1 ? C3E[0] - x1
                                      : 0,
                   ez = C3E[2] < z0   ? z0 - C3E[2]
                        : C3E[2] > z1 ? C3E[2] - z1
                                      : 0;
            if (ex * ex + ez * ez > (TD_R + 20) * (TD_R + 20)) continue;
            if (perf_now() - t0 > 3) goto done;
            for (int j = ja; j <= ja + chh; j++)
                for (int i = ia; i <= ia + cw; i++) {
                    float w8[8];
                    if (TER_SQUARE) {
                        int ci = i < T->nx - 1 ? i : T->nx - 2, cj = j < T->nz - 1 ? j : T->nz - 2;
                        float s8[8] = {0}, t8[8];
                        for (int q = 0; q < 4; q++) {
                            ter_weights(T, ci + (q & 1), cj + (q >> 1), t8);
                            for (int e = 0; e < 8; e++) s8[e] += t8[e];
                        }
                        int bk = 0;
                        for (int e = 1; e < 8; e++)
                            if (s8[e] > s8[bk]) bk = e;
                        for (int e = 0; e < 8; e++) w8[e] = e == bk;
                    } else ter_weights(T, i, j, w8);
                    unsigned char *a = D->wb[0] + ((size_t)j * D->nx + i) * 4,
                                  *b = D->wb[1] + ((size_t)j * D->nx + i) * 4;
                    for (int q = 0; q < 4; q++) {
                        double u = w8[q], v = w8[4 + q];
                        a[q] = (unsigned char)(u <= 0 ? 0 : u >= 1 ? 255 : u * 255 + 0.5);
                        b[q] = (unsigned char)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255 + 0.5);
                    }
                }
            tdWUp(D, ia, ja, cw + 1, chh + 1);
            D->cv[k] = C->ver;
        }
done:
    tdPar(D);
    return D;
}

void rd_ter_gone(Terra *T) {
    tdDrop(T);
    rd_ter_fb_free(T);
    for (int k = 0; k < T->cnx * T->cnz; k++) {
        if (T->ch[k].rb) rtDel(T->ch[k].rb);
        T->ch[k].rb = 0;
        for (int g = 0; g < 8; g++) {
            if (T->ch[k].grb[g]) rtDel(T->ch[k].grb[g]);
            T->ch[k].grb[g] = 0;
            T->ch[k].grn[g] = 0;
        }
        T->ch[k].grk = 0;
        if (T->ch[k].tex) SDL_DestroyTexture((SDL_Texture *)T->ch[k].tex);
        T->ch[k].tex = NULL;
        if (T->ch[k].otex) SDL_DestroyTexture((SDL_Texture *)T->ch[k].otex);
        T->ch[k].otex = NULL;
        if (T->ch[k].ntex) SDL_DestroyTexture((SDL_Texture *)T->ch[k].ntex);
        T->ch[k].ntex = NULL;
        free(T->ch[k].npx);
        T->ch[k].npx = NULL;
    }
    for (int g = 0; g < 8; g++) {
        if (T->G[g].tex) SDL_DestroyTexture((SDL_Texture *)T->G[g].tex);
        T->G[g].tex = NULL;
    }
}

static double GGEN_MS = 2.0; /* 프레임에 여유가 없으면 줄임 (frPressure) */
/* JDH_FRAMELOG: 3D CPU 나눔 — 0 준비 (빛 · 붙박이 목록 · 동굴) · 1 격자 고르기 · 2 물체 돌기 · 3 층 */
static double R3P[4], GPF[3], GPS[3];
/* GPS = 2D 나눔 (JDH_FRAMELOG): 3D 위 표시 · 2D 물체 · UI */ /* GPF = 그리기 앞 (지우기 · 목록 · 시야) · 3D 뒤 (2D · UI) */
/* JDH_R3_STATS 끊김 분석: 0 굽기 · 1 풀 만들기 · 2 먼 풀색 · 3 그림 나무 */
static double SPK[4];
static long SPKN[4];
static double TT[6]; /* JDH_CPULOG: 0 rtBuild · 1 굽기 준비 · 2 terTex · 3 붙박이 메쉬 · 4 풀 · 5 먼 묶음 */
#define TER_FADE \
    350.0 /* ms — 조각 텍스쳐의 해상도가 바뀔 때 (흐림 ↔ 선명) 옛 그림에서 새 그림으로 서서히 (툭 바뀌어 거슬리지 않게 · GL 붙박이 지형) */
/* 지형 조각 텍스쳐 재사용: 큰 텍스쳐 (2048² = 16 MB) 를 만들 때마다 한 프레임에 수 ms (드라이버가 메모리를 잡고 지움)
 * → 다 쓴 것을 같은 크기끼리 다시 씀 (모아 두는 양 ≤ 64 MB) */
#define TPOOL_N 24
static int FR_LATE;
/* TPOOLF = 넣은 프레임 */
static SDL_Texture *TPOOL[TPOOL_N];
static int TPOOLR[TPOOL_N], nTPOOL;
static long TPOOLB, TPOOLF[TPOOL_N];

static SDL_Texture *texGet(int r) {
    /* 방금 놓은 텍스쳐는 GPU 가 아직 앞 프레임에서 그리는 중일 수 있음 → 바로 덮어쓰면 드라이버가 기다림 (기록: 올림
     * 100 ~ 400 KB 에 GL 10 ~ 15 ms) · 4 프레임 지난 것만 다시 씀 · JDH_POOLAGE=0 = 바로 */
    static int age = -1;
    if (age < 0) {
        const char *e = getenv("JDH_POOLAGE");
        age = e ? atoi(e) : 4;
    }
    for (int i = nTPOOL - 1; i >= 0; i--)
        if (TPOOLR[i] == r && TER_FRAME - TPOOLF[i] >= age) {
            SDL_Texture *t = TPOOL[i];
            TPOOLB -= (long)r * r * 4;
            TPOOL[i] = TPOOL[nTPOOL - 1];
            TPOOLR[i] = TPOOLR[nTPOOL - 1];
            TPOOLF[i] = TPOOLF[nTPOOL - 1];
            nTPOOL--;
            return t;
        }
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, r, r);
    FLC[4]++;
    if (t) {
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    }
    return t;
}

static void texPut(SDL_Texture *t) {
    if (!t) return;
#ifdef JB_WASM
    SDL_DestroyTexture(t); /* HTML: 텍스쳐는 브라우저 쪽 · 크기를 물을 수 없어 그냥 놓음 */
#else
    int w = 0, h = 0;
    SDL_QueryTexture(t, NULL, NULL, &w, &h);
    /* 작은 것은 만들기가 싸서 그냥 놓음 */
    if (w != h || w < 256 || (long)w * h * 4 > (64L << 20)) {
        SDL_DestroyTexture(t);
        return;
    }
    /* 오래된 것부터 놓음 */
    while (nTPOOL && (nTPOOL >= TPOOL_N || TPOOLB + (long)w * h * 4 > (64L << 20))) {
        SDL_DestroyTexture(TPOOL[0]);
        TPOOLB -= (long)TPOOLR[0] * TPOOLR[0] * 4;
        memmove(TPOOL, TPOOL + 1, sizeof(TPOOL[0]) * (nTPOOL - 1));
        memmove(TPOOLR, TPOOLR + 1, sizeof(int) * (nTPOOL - 1));
        memmove(TPOOLF, TPOOLF + 1, sizeof(long) * (nTPOOL - 1));
        nTPOOL--;
    }
    SDL_SetTextureAlphaMod(t, 255);
    SDL_SetTextureColorMod(t, 255, 255, 255);
    TPOOL[nTPOOL] = t;
    TPOOLR[nTPOOL] = w;
    TPOOLF[nTPOOL] = TER_FRAME;
    nTPOOL++;
    TPOOLB += (long)w * h * 4;
#endif
}

static void terNewTex(TerChunk *C, int r) {
    if (C->tex && rtOK() && TER_FRAME - C->seen <= 2) {
        if (C->otex) texPut((SDL_Texture *)C->otex);
        C->otex = C->tex;
        C->fade0 = perf_now();
    } else if (C->tex) texPut((SDL_Texture *)C->tex);
    C->tex = texGet(r);
    FLC[4]++;
    if (C->tex) {
        SDL_SetTextureBlendMode(C->tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(C->tex, SDL_ScaleModeLinear);
    }
}

#define FB_N 4 /* 먼 조각 묶음 = 4 × 4 조각 */

typedef struct {
    unsigned rb;
    int rbn;
    unsigned key, tkey;
    SDL_Texture *tex;
    int tres;
    long seen;
} FarB;

static long R3_FB, FBR[8]; /* JDH_R3_STATS: 묶음으로 그린 수 */

static void rd_ter_fb_free(Terra *T) {
    if (!T->fb) return;
    for (int q = 0; q < T->nfb; q++) {
        FarB *F = &((FarB *)T->fb)[q];
        if (F->rb) rtDel(F->rb);
        if (F->tex) SDL_DestroyTexture(F->tex);
    }
    free(T->fb);
    T->fb = NULL;
    T->nfb = 0;
}

#define FB_RES 64 /* 묶을 수 있는 조각 그림 해상도 상한 */

/* 64 이하는 그대로 · 크면 상자 평균으로 64 로 줄인 사본 */
static void terKeepPx(TerChunk *C, const unsigned char *px, int r) {
    int o = r < FB_RES ? r : FB_RES, f = r / o;
    if (C->sres != o || !C->spx) {
        free(C->spx);
        C->spx = jb_alloc((size_t)o * o * 4);
    }
    C->sres = o;
    if (f == 1) {
        memcpy(C->spx, px, (size_t)o * o * 4);
        return;
    }
    for (int y = 0; y < o; y++)
        for (int x = 0; x < o; x++) {
            unsigned acc[4] = {0, 0, 0, 0};
            for (int b = 0; b < f; b++) {
                const unsigned char *q = px + ((size_t)(y * f + b) * r + x * f) * 4;
                for (int a = 0; a < f; a++, q += 4)
                    for (int e = 0; e < 4; e++) acc[e] += q[e];
            }
            unsigned char *d = C->spx + ((size_t)y * o + x) * 4;
            for (int e = 0; e < 4; e++) d[e] = (unsigned char)(acc[e] / (unsigned)(f * f));
        }
}

/* 큰 조각 그림 (1024 이상 · GL) 은 한 프레임에 통째로 올리지 않고 줄 묶음으로 나눠 올림 (2048² = 16 MB 를 한 번에
 *   올리고 밉맵까지 만들면 그 프레임이 끊김)
 *   올리는 동안은 있던 그림을 그대로 · 다 올리면 바꿔 끼우고 (해상도가 바뀌면 서서히 바뀜) 밉맵 · 먼 묶음용 작은
 *     사본도 줄 묶음마다 함께 · 프레임마다 올리는 양 한도 TER_STG */
/* TER_STGB = 흐린 조각 (16 ~ 64 px 만 있음) 몫 — 처음 선명해지는 것은 압박과 상관없이 먼저 */
static long TER_STG, TER_STGB;

/* 화면 화소당 구운 텍셀 (0.8 → 1.6 · GL) */
static double terResK(void) {
    static double k = -1;
    if (k < 0) {
        const char *e = getenv("JDH_TEXRES");
        k = e ? atof(e) : 1.6;
        if (k < 0.2) k = 0.2;
    }
    return k;
}

static void terStgFrame(void);
#define STG_OK(C) (TER_STG > 0 || ((C)->bres <= 64 && TER_STGB > 0))
#define TER_STG_MAX \
    (384L \
     << 10) /* 프레임마다 나눠 올리는 바이트 (0.10.1: 3 MB → 1 MB → 384 KB · 밉맵 단계도 이 몫에서 · 165 Hz 한 프레임 6 ms 안에 — 사용자 기록: 1 MB 올린 프레임이 GPU 2 ~ 3 ms 더) */

static void terStageDrop(TerChunk *C) {
    if (C->ntex) texPut((SDL_Texture *)C->ntex);
    C->ntex = NULL;
    free(C->npx);
    C->npx = NULL;
    C->nrow = 0;
    free(C->nmp);
    C->nmp = NULL;
    C->nmip = 0;
}

/* (0.10.1 · 사용자 기록: 큰 조각 그림을 다 올린 프레임에 glGenerateMipmap (2048² → 16 MB) 이 GPU 를 몇 ms 막음) 밉맵
 *   단계를 CPU 에서 2 × 2 평균으로 만들어
   바탕 줄 묶음과 함께 나눠 올림 — 다 올리면 「밉맵 있음」 표시 (glBindTx 가 다시 만들지 않음) · GL (EXE) 만 ·
     실패하면 예전처럼 GPU 가 만듦 */
#ifndef JB_WASM
static int mipLv(int r) {
    int n = 0;
    while ((r >> n) > 1) n++;
    return n;
} /* 1 × 1 까지 단계 수 (바탕 제외) */

/* nmp 안 단계 k (≥ 1) 의 자리 */
static size_t mipOff(int r, int k) {
    size_t o = 0;
    for (int q = 1; q < k; q++) o += (size_t)(r >> q) * (r >> q) * 4;
    return o;
}

static void mipRows(TerChunk *C, int r, int k, int y0, int y1) { /* 단계 k 의 줄 y0 … y1 을 단계 k − 1 에서 */
    int w = r >> k, pw = r >> (k - 1);
    const unsigned char *src = k == 1 ? C->npx : C->nmp + mipOff(r, k - 1);
    unsigned char *dst = C->nmp + mipOff(r, k);
    for (int y = y0; y < y1; y++) {
        const unsigned char *a = src + (size_t)(2 * y) * pw * 4, *b = a + (size_t)pw * 4;
        unsigned char *d = dst + (size_t)y * w * 4;
        for (int x = 0; x < w; x++, a += 8, b += 8, d += 4)
            for (int e = 0; e < 4; e++) d[e] = (unsigned char)((a[e] + a[e + 4] + b[e] + b[e + 4] + 2) >> 2);
    }
}

/* 단계 k 의 줄들을 GPU 로 (묶고 풂) */
static int mipUp(SDL_Texture *t, int r, int k, int y0, int y1, const unsigned char *p) {
    if (!GLON || !G.TexSubImage2D) return 0;
    float tw, th;
    if (SDL_GL_BindTexture(t, &tw, &th)) return 0;
    int w = r >> k;
    G.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    G.TexSubImage2D(GL_TEXTURE_2D, k, 0, y0, w, y1 - y0, GL_RGBA, GL_UNSIGNED_BYTE, p + (size_t)y0 * w * 4);
    SDL_GL_UnbindTexture(t);
    FLC[0] += (long)w * (y1 - y0) * 4;
    return 1;
}

static int mipAlloc(SDL_Texture *t,
                    int r) { /* 단계 1 … 끝 자리 만들기 (새 텍스쳐만 · 통에서 다시 쓰는 것은 이미 있음) */
    if (!GLON || !G.TexImage2D) return 0;
    if (SDL_GetTextureUserData(t) == (void *)2 || SDL_GetTextureUserData(t) == (void *)1) return 1;
    float tw, th;
    if (SDL_GL_BindTexture(t, &tw, &th)) return 0;
    int n = mipLv(r);
    for (int k = 1; k <= n; k++)
        G.TexImage2D(GL_TEXTURE_2D, k, GL_RGBA8, r >> k, r >> k, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    SDL_GL_UnbindTexture(t);
    SDL_SetTextureUserData(t, (void *)2);
    return 1; /* 2 = 자리는 있음 · 내용은 아직 */
}
#endif
/* terKeepPx 의 줄 묶음판 (y0 · y1 은 작은 사본 한 줄의 배수) */
static void terKeepRows(TerChunk *C, const unsigned char *px, int r, int y0, int y1) {
    int o = FB_RES, f = r / o;
    if (C->sres != o || !C->spx) {
        free(C->spx);
        C->spx = jb_alloc((size_t)o * o * 4);
        C->sres = o;
    }
    for (int y = y0 / f; y < y1 / f; y++)
        for (int x = 0; x < o; x++) {
            unsigned acc[4] = {0, 0, 0, 0};
            for (int b = 0; b < f; b++) {
                const unsigned char *q = px + ((size_t)(y * f + b) * r + x * f) * 4;
                for (int a = 0; a < f; a++, q += 4)
                    for (int e = 0; e < 4; e++) acc[e] += q[e];
            }
            unsigned char *d = C->spx + ((size_t)y * o + x) * 4;
            for (int e = 0; e < 4; e++) d[e] = (unsigned char)(acc[e] / (unsigned)(f * f));
        }
}

static int terStageStep(TerChunk *C) { /* 1 = 다 올려 바꿔 끼움 */
    if (!C->npx) return 0;
    if (C->nver != C->ver) {
        terStageDrop(C);
        return 0;
    } /* 그동안 지형이 바뀜 → 버리고 다시 굽기 */
    int r = C->nres, f = r / FB_RES;
    /* 큰 텍스쳐 새로 만들기는 8 프레임에 하나 (만들기 · 밉맵 자리 잡기가 한 프레임에 몰려 끊기던 것) · 풀에 같은
     * 크기가 있으면 바로 */
    if (!C->ntex) {
        static long lastMk = -100;
        int inPool = 0;
        for (int i = 0; i < nTPOOL; i++)
            if (TPOOLR[i] == r) {
                inPool = 1;
                break;
            }
        static int mkOn = -1;
        if (mkOn < 0) mkOn = getenv("JDH_MKLIMIT") != NULL; /* 기본 끔 (회귀) · JDH_MKLIMIT=1 = 켬 */
        if (mkOn && !inPool && r >= 1024) {
            if (TER_FRAME - lastMk < 8 || FR_LATE) return 0;
            lastMk = TER_FRAME;
        }
        /* 새 큰 텍스쳐 (풀에 없음): 한 프레임에 하나 · 만든 프레임엔 올리지 않음 (만들기 + 밉맵 자리 + 첫 줄 올림이
         * 한 프레임에 겹쳐 지형 그림 15 ~ 18 ms 끊기던 것) · JDH_NOMKSPLIT=1 = 예전 */
        static int mkSp = -1;
        if (mkSp < 0) mkSp = getenv("JDH_NOMKSPLIT") == NULL;
        static long mkF = -1;
        int fresh = mkSp && !inPool;
        if (fresh && mkF == TER_FRAME) return 0;
        C->ntex = texGet(r);
        FLC[4]++;
        if (!C->ntex) {
            terStageDrop(C);
            return 0;
        }
        if (fresh) mkF = TER_FRAME;
        SDL_SetTextureBlendMode(C->ntex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(C->ntex, SDL_ScaleModeLinear);
#ifndef JB_WASM
        {
            static int noCM = -1;
            if (noCM < 0) noCM = getenv("JDH_NOCPUMIP") != NULL;
            C->nmip = 0;
            if (!noCM && rtOK() && mipAlloc((SDL_Texture *)C->ntex, r)) {
                free(C->nmp);
                C->nmp = jb_alloc(mipOff(r, mipLv(r) + 1) + 16);
                C->nmip = 1;
            }
        }
#endif
        if (fresh) return 0; /* 올림은 다음 프레임부터 */
    }
    /* 줄 묶음 (f 의 배수) 안에서 바로 만들 수 있는 단계 */
    int lv5 = 0;
    while (lv5 < 5 && (f >> (lv5 + 1)) >= 1 && (r >> (lv5 + 1)) >= 1) lv5++;
    while (C->nrow < r && STG_OK(C)) {
        long *B_ = TER_STG > 0 ? &TER_STG : &TER_STGB;
        int n = (int)(*B_ * 3 / 4 / ((long)r * 4));
        n -= n % f;
        if (n < f) n = f;
        if (C->nrow + n > r) n = r - C->nrow;
        SDL_Rect rc = {0, C->nrow, r, n};
        SDL_UpdateTexture((SDL_Texture *)C->ntex, &rc, C->npx + (size_t)C->nrow * r * 4, r * 4);
        FLC[0] += (long)r * n * 4;
#ifndef JB_WASM
        if (C->nmip)
            for (int k = 1; k <= lv5 && C->nmip; k++) {
                int a0 = C->nrow >> k, a1 = (C->nrow + n) >> k;
                mipRows(C, r, k, a0, a1);
                if (!mipUp((SDL_Texture *)C->ntex, r, k, a0, a1, C->nmp + mipOff(r, k))) C->nmip = 0;
                else *B_ -= (long)(r >> k) * (a1 - a0) * 4;
            }
#endif
        terKeepRows(C, C->npx, r, C->nrow, C->nrow + n);
        C->nrow += n;
        *B_ -= (long)r * n * 4;
    }
    if (C->nrow < r) return 0;
#ifndef JB_WASM
    /* 나머지 작은 단계 (≤ 64 px) 는 한 번에 */
    if (C->nmip) {
        int n = mipLv(r);
        for (int k = lv5 + 1; k <= n && C->nmip; k++) {
            mipRows(C, r, k, 0, r >> k);
            if (!mipUp((SDL_Texture *)C->ntex, r, k, 0, r >> k, C->nmp + mipOff(r, k))) C->nmip = 0;
        }
    }
    int cpuMip = C->nmip;
    free(C->nmp);
    C->nmp = NULL;
    C->nmip = 0;
#else
    int cpuMip = 0;
#endif
    /* 해상도가 바뀌면 서서히 (terNewTex 와 같음) */
    if (C->tex && rtOK() && TER_FRAME - C->seen <= 2 && C->bres != r) {
        if (C->otex) texPut((SDL_Texture *)C->otex);
        C->otex = C->tex;
        C->fade0 = perf_now();
    } else if (C->tex) texPut((SDL_Texture *)C->tex);
    C->tex = C->ntex;
    C->ntex = NULL;
#ifndef JB_WASM
    if (cpuMip) SDL_SetTextureUserData((SDL_Texture *)C->tex, (void *)1);
    else
#endif
        MIP_DIRTY((SDL_Texture *)C->tex);
    C->bver = C->nver;
    C->bres = r;
    free(C->npx);
    C->npx = NULL;
    C->nrow = 0;
    return 1;
}

static SDL_Texture *terTex(Terra *T, TerChunk *C, int cx, int cz, int res) {
    C->seen = (int)TER_FRAME;
    {
        static int dbg = -1;
        if (dbg < 0) dbg = getenv("JDH_TERDBG") != NULL;
        if (dbg && res >= 512 && TER_FRAME % 30 == 0)
            fprintf(stderr, "[terdbg] f%ld ch %d,%d res %d bres %d fresh %d npx %d %d/%d stg %ld bud %ld\n",
                    (long)TER_FRAME, cx, cz, res, C->bres, C->tex && C->bver == C->ver, C->npx != NULL, C->nrow,
                    C->nres, (long)TER_STG, (long)TER_BUDGET);
    }
#if !defined(__wasm__)
    if (C->npx) {
        terStageStep(C);
        return C->tex;
    } /* 나눠 올리는 중: 있던 그림 (없으면 아직 NULL → 색만) */
#endif
    int fresh = C->tex && C->bver == C->ver;
    /* GL: 멀어져 작아져도 다시 굽지 않음 (밉맵이 알아서 줄임) */
    if (fresh && (C->bres == res || (GLON && res < C->bres && C->bres <= res * 4))) return C->tex;
    /* 뒤 스레드 굽기: 다 된 것만 올림 (한 프레임에 올리는 양 한도) · 아직이면 있는 그림 · 하나도 없으면 아주 작게
     * 바로 굽기 */
    {
        int rq = res;
#if defined(__wasm__) || defined(JB_COOPBAKE)
        /* HTML: 스레드가 없어 굽기가 느림 → 4 배씩 차례로 선명하게 (큰 것 하나를 기다리며 흐린 채로 있지 않게) */
        {
            int cap = C->tex && C->bres >= 16 ? C->bres * 4 : 64;
            if (rq > cap) rq = cap;
        }
#endif
#if !defined(__wasm__)
        /* 이번 프레임 올림 몫을 다 씀: 다 구운 것도 다음 프레임에 (한 프레임에 여러 조각을 통째로 올려 끊기던 것) */
        if (GLON && C->tex && !STG_OK(C)) return C->tex;
#endif
        unsigned char *bp = NULL;
        int br = 0, bv = 0,
            st = C->tex && TER_BUDGET <= 0 ? 0 : ter_bake_poll(T, cz * T->cnx + cx, rq, C->ver, &bp, &br, &bv);
        if (st == 1) {
            if (bv == C->ver) {
#if !defined(__wasm__)
                /* 큰 그림: 나눠 올림 (bp 는 다 올린 뒤 놓음) */
                if (GLON && br >= 256 && C->tex) {
                    C->npx = bp;
                    C->nres = br;
                    C->nver = bv;
                    C->nrow = 0;
                    TER_BUDGET -= (long)br * br;
                    terStageStep(C);
                    return C->tex;
                }
#endif
                if (!C->tex || C->bres != br) terNewTex(C, br);
                if (C->tex) {
                    SDL_UpdateTexture(C->tex, NULL, bp, br * 4);
                    MIP_DIRTY(C->tex);
                    FLC[0] += (long)br * br * 4;
                    TER_STG -= (long)br * br * 4;
                }
                C->bver = bv;
                C->bres = br;
                TER_BUDGET -= (long)br * br;
                terKeepPx(C, bp, br);
            }
            free(bp);
            fresh = C->tex && C->bver == C->ver;
            if (fresh && (C->bres == res || (GLON && res < C->bres && C->bres <= res * 4))) return C->tex;
            rq = res;
#if defined(__wasm__) || defined(JB_COOPBAKE)
            {
                int cap = C->tex && C->bres >= 16 ? C->bres * 4 : 64;
                if (rq > cap) rq = cap;
            }
#endif
            st = ter_bake_poll(T, cz * T->cnx + cx, rq, C->ver, &bp, &br, &bv); /* 다시 요청 */
        }
        /* 처음: 16 px 를 바로 (아주 쌈) → 나중에 선명하게 */
        if (st == 0) {
            if (C->tex) return C->tex;
            {
                static int r16 = -1;
                if (r16 < 0) r16 = getenv("JDH_FIRST16") != NULL;
                res = r16 || res < 64 ? 16 : 64;
            }
        } /* 처음 바로 굽는 그림 16 → 64 px (가까운 땅이 색 덩어리로 흐리던 것) */
    }
    if (C->tex && TER_BUDGET <= 0) return C->tex; /* 이번 프레임은 다 구웠음 — 있는 것 (흐리거나 지난 것) 을 그대로 */
    if (!C->tex && TER_BUDGET <= 0 && res > 32) res = 32;
    unsigned char *px = jb_alloc((size_t)res * res * 4);
    double sk0 = perf_now();
    ter_bake(T, cx, cz, res, px);
    SPK[0] += perf_now() - sk0;
    SPKN[0]++;
    TER_BUDGET -= (long)res * res;
    if (!C->tex || C->bres != res) terNewTex(C, res);
    if (C->tex) {
        SDL_UpdateTexture(C->tex, NULL, px, res * 4);
        MIP_DIRTY(C->tex);
        FLC[0] += (long)res * res * 4;
    }
    FLC[6]++;
    terKeepPx(C, px, res);
    free(px);
    C->bver = C->ver;
    C->bres = res;
    return C->tex;
}
