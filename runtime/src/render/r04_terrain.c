/* render/r04_terrain.c — 텍스쳐 풀 · Terra 지형 (청크 · 굽기 올리기 · 풀) · 먼 나무 그림 (임포스터)
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---- Terra 지형 그리기 ----
 *   32 칸 조각마다: 시야 밖 · 거리 밖이면 건너뜀 → 칸이 화면에서 차지하는 크기로 걸음 (1 · 2 · 4 … 32 칸) → 걸음이 다른 이웃과의 틈은 치마 (틈 깊이만큼 아래로 내린 벽)
 *   텍스쳐 = 겹을 섞어 구운 조각 그림 (가까울수록 큼 · 16 ~ 2048 (기본 그리기 1024) · 프레임마다 굽는 양 한도 · 처음엔 작게 → 점점 선명) · 빛 = 꼭짓점 법선 (부드러운 음영)
 *   기본 그리기 (깊이 버퍼 없음): 지형은 늘 먼저 (가장 낮은 바닥 층) + 언덕 뒤로 완전히 가려진 모델은 건너뜀 · GLManager: 깊이 버퍼 */
static long TER_FRAME; static long TER_BUDGET;
void rd_ter_gone_grass(TerGrass *g) { if (g->tex) SDL_DestroyTexture((SDL_Texture *)g->tex); g->tex = NULL; for (int k = 0; k < 3; k++) { if (g->texL[k]) SDL_DestroyTexture((SDL_Texture *)g->texL[k]); g->texL[k] = NULL; } }
static void rd_ter_fb_free(Terra *T);
static void tdDrop(Terra *T) { TDet *D = T->det; if (!D) return; tdFreeGPU(D); free(D->wb[0]); free(D->wb[1]); free(D->cv); free(D); T->det = NULL; }
/* 가까운 땅 직접 칠하기: 겹 그림 (불러온 뒤 한 번) · 몫 그림 (카메라 가까운 조각 · 데이터가 바뀐 조각만 · 프레임에 3 ms 까지) */
extern int TER_SQUARE;   /* terra.c tra.setSquareMode: 몫 그림에 칸마다 겹 하나 (uTdH.xy < 0 = 칸 가운데 읽기) */
static TDet *tdPrep(Terra *T) {
    if (TD_ON < 0) TD_ON = getenv("JDH_NOTERDET") == NULL;
    if (!TD_ON || !GLON || T->nx < 2 || T->nz < 2 || T->nx > 2049 || T->nz > 2049 || !T->ch) return NULL;
    TDet *D = T->det;
    if (D && (D->nx != T->nx || D->nz != T->nz || D->ncv != T->cnx * T->cnz)) { tdDrop(T); D = NULL; }
    if (!D) { static int ids; D = T->det = jb_calloc(sizeof *D); D->id = ++ids; D->nx = T->nx; D->nz = T->nz; D->ncv = T->cnx * T->cnz;
        D->wb[0] = jb_calloc((size_t)D->nx * D->nz * 4); D->wb[1] = jb_calloc((size_t)D->nx * D->nz * 4); D->cv = jb_alloc(sizeof(int) * D->ncv); for (int k = 0; k < D->ncv; k++) D->cv[k] = -1; }
    int nl = 0;
    for (int k = 0; k < 8; k++) { const TerLay *L = &T->L[k]; int full = 0;
        if (L->px && L->w > 0 && L->h > 0) { int m = L->w > L->h ? L->w : L->h, lv = 1; while (m > 1 && lv < 12) { m >>= 1; lv++; } full = L->nm >= lv && L->mp[0] == L->px; }   /* 밉맵이 다 만들어진 뒤에만 (굽는 스레드가 만드는 중일 수 있음) */
        const unsigned char *px = full ? L->px : NULL;
        if (px != D->lpx[k]) { D->lpx[k] = px; if (px) tdLayUp(D, k, L); }
        double tl = L->tile > 1e-9 ? L->tile : 1; D->P[8 + k * 4] = px ? (float)(1 / tl) : 0; D->P[9 + k * 4] = px ? (float)L->w : 0; D->P[10 + k * 4] = (float)(WO[0] / tl - floor(WO[0] / tl)); D->P[11 + k * 4] = (float)(WO[2] / tl - floor(WO[2] / tl));   /* 원점 이동만큼 무늬 위상 */ nl += px != NULL; }
    if (!nl) return NULL;
    D->P[0] = WOF(T->lo[0], 0); D->P[1] = WOF(T->lo[2], 2); D->P[2] = (float)(1 / (T->nx * T->dx)); D->P[3] = (float)(1 / (T->nz * T->dz)); D->P[4] = (TER_SQUARE ? -0.5f : 0.5f) / T->nx; D->P[5] = (TER_SQUARE ? -0.5f : 0.5f) / T->nz; D->P[6] = (float)TD_R; D->P[7] = 0;
    double t0 = perf_now();
    for (int cz = 0; cz < T->cnz; cz++) for (int cx = 0; cx < T->cnx; cx++) { int k = cz * T->cnx + cx; TerChunk *C = &T->ch[k]; if (D->cv[k] == C->ver) continue;
        int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH; if (cw <= 0 || chh <= 0) continue;
        double x0 = T->lo[0] + ia * T->dx, x1 = x0 + cw * T->dx, z0 = T->lo[2] + ja * T->dz, z1 = z0 + chh * T->dz, ex = C3E[0] < x0 ? x0 - C3E[0] : C3E[0] > x1 ? C3E[0] - x1 : 0, ez = C3E[2] < z0 ? z0 - C3E[2] : C3E[2] > z1 ? C3E[2] - z1 : 0;
        if (ex * ex + ez * ez > (TD_R + 20) * (TD_R + 20)) continue;
        if (perf_now() - t0 > 3) goto done;
        for (int j = ja; j <= ja + chh; j++) for (int i = ia; i <= ia + cw; i++) { float w8[8];
            if (TER_SQUARE) { int ci = i < T->nx - 1 ? i : T->nx - 2, cj = j < T->nz - 1 ? j : T->nz - 2; float s8[8] = {0}, t8[8]; for (int q = 0; q < 4; q++) { ter_weights(T, ci + (q & 1), cj + (q >> 1), t8); for (int e = 0; e < 8; e++) s8[e] += t8[e]; }
                int bk = 0; for (int e = 1; e < 8; e++) if (s8[e] > s8[bk]) bk = e; for (int e = 0; e < 8; e++) w8[e] = e == bk; }
            else ter_weights(T, i, j, w8); unsigned char *a = D->wb[0] + ((size_t)j * D->nx + i) * 4, *b = D->wb[1] + ((size_t)j * D->nx + i) * 4;
            for (int q = 0; q < 4; q++) { double u = w8[q], v = w8[4 + q]; a[q] = (unsigned char)(u <= 0 ? 0 : u >= 1 ? 255 : u * 255 + 0.5); b[q] = (unsigned char)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255 + 0.5); } }
        tdWUp(D, ia, ja, cw + 1, chh + 1); D->cv[k] = C->ver;
    }
  done:
    tdPar(D); return D;
}
void rd_ter_gone(Terra *T) { tdDrop(T); rd_ter_fb_free(T); for (int k = 0; k < T->cnx * T->cnz; k++) { if (T->ch[k].rb) rtDel(T->ch[k].rb); T->ch[k].rb = 0; for (int g = 0; g < 8; g++) { if (T->ch[k].grb[g]) rtDel(T->ch[k].grb[g]); T->ch[k].grb[g] = 0; T->ch[k].grn[g] = 0; } T->ch[k].grk = 0; if (T->ch[k].tex) SDL_DestroyTexture((SDL_Texture *)T->ch[k].tex); T->ch[k].tex = NULL; if (T->ch[k].otex) SDL_DestroyTexture((SDL_Texture *)T->ch[k].otex); T->ch[k].otex = NULL; if (T->ch[k].ntex) SDL_DestroyTexture((SDL_Texture *)T->ch[k].ntex); T->ch[k].ntex = NULL; free(T->ch[k].npx); T->ch[k].npx = NULL; } for (int g = 0; g < 8; g++) { if (T->G[g].tex) SDL_DestroyTexture((SDL_Texture *)T->G[g].tex); T->G[g].tex = NULL; } }
static double GGEN_MS = 2.0;   /* 프레임에 여유가 없으면 줄임 (frPressure) */
static double R3P[4], GPF[3], GPS[3];   /* GPS = 2D 나눔 (JDH_FRAMELOG): 3D 위 표시 · 2D 물체 · UI */   /* GPF = 그리기 앞 (지우기 · 목록 · 시야) · 3D 뒤 (2D · UI) */   /* JDH_FRAMELOG: 3D CPU 나눔 — 0 준비 (빛 · 붙박이 목록 · 동굴) · 1 격자 고르기 · 2 물체 돌기 · 3 층 */
static double SPK[4]; static long SPKN[4]; static double TT[6];   /* JDH_CPULOG: 0 rtBuild · 1 굽기 준비 · 2 terTex · 3 붙박이 메쉬 · 4 풀 · 5 먼 묶음 */   /* JDH_R3_STATS 끊김 분석: 0 굽기 · 1 풀 만들기 · 2 먼 풀색 · 3 그림 나무 */
#define TER_FADE 350.0   /* ms — 조각 텍스쳐의 해상도가 바뀔 때 (흐림 ↔ 선명) 옛 그림에서 새 그림으로 서서히 (툭 바뀌어 거슬리지 않게 · GL 붙박이 지형) */
/* 지형 조각 텍스쳐 재사용: 큰 텍스쳐 (2048² = 16 MB) 를 만들 때마다 한 프레임에 수 ms (드라이버가 메모리를 잡고 지움) → 다 쓴 것을 같은 크기끼리 다시 씀 (모아 두는 양 ≤ 64 MB) */
#define TPOOL_N 24
static int FR_LATE;
static SDL_Texture *TPOOL[TPOOL_N]; static int TPOOLR[TPOOL_N], nTPOOL; static long TPOOLB, TPOOLF[TPOOL_N];   /* TPOOLF = 넣은 프레임 */
static SDL_Texture *texGet(int r) {
    /* 방금 놓은 텍스쳐는 GPU 가 아직 앞 프레임에서 그리는 중일 수 있음 → 바로 덮어쓰면 드라이버가 기다림 (기록: 올림 100 ~ 400 KB 에 GL 10 ~ 15 ms) · 4 프레임 지난 것만 다시 씀 · JDH_POOLAGE=0 = 바로 */
    static int age = -1; if (age < 0) { const char *e = getenv("JDH_POOLAGE"); age = e ? atoi(e) : 4; }
    for (int i = nTPOOL - 1; i >= 0; i--) if (TPOOLR[i] == r && TER_FRAME - TPOOLF[i] >= age) { SDL_Texture *t = TPOOL[i]; TPOOLB -= (long)r * r * 4; TPOOL[i] = TPOOL[nTPOOL - 1]; TPOOLR[i] = TPOOLR[nTPOOL - 1]; TPOOLF[i] = TPOOLF[nTPOOL - 1]; nTPOOL--; return t; }
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, r, r); FLC[4]++;
    if (t) { SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); }
    return t;
}
static void texPut(SDL_Texture *t) {
    if (!t) return;
#ifdef JB_WASM
    SDL_DestroyTexture(t);   /* HTML: 텍스쳐는 브라우저 쪽 · 크기를 물을 수 없어 그냥 놓음 */
#else
    int w = 0, h = 0; SDL_QueryTexture(t, NULL, NULL, &w, &h);
    if (w != h || w < 256 || (long)w * h * 4 > (64L << 20)) { SDL_DestroyTexture(t); return; }   /* 작은 것은 만들기가 싸서 그냥 놓음 */
    while (nTPOOL && (nTPOOL >= TPOOL_N || TPOOLB + (long)w * h * 4 > (64L << 20))) { SDL_DestroyTexture(TPOOL[0]); TPOOLB -= (long)TPOOLR[0] * TPOOLR[0] * 4; memmove(TPOOL, TPOOL + 1, sizeof(TPOOL[0]) * (nTPOOL - 1)); memmove(TPOOLR, TPOOLR + 1, sizeof(int) * (nTPOOL - 1)); memmove(TPOOLF, TPOOLF + 1, sizeof(long) * (nTPOOL - 1)); nTPOOL--; }   /* 오래된 것부터 놓음 */
    SDL_SetTextureAlphaMod(t, 255); SDL_SetTextureColorMod(t, 255, 255, 255);
    TPOOL[nTPOOL] = t; TPOOLR[nTPOOL] = w; TPOOLF[nTPOOL] = TER_FRAME; nTPOOL++; TPOOLB += (long)w * h * 4;
#endif
}
static void terNewTex(TerChunk *C, int r) {
    if (C->tex && rtOK() && TER_FRAME - C->seen <= 2) { if (C->otex) texPut((SDL_Texture *)C->otex); C->otex = C->tex; C->fade0 = perf_now(); }
    else if (C->tex) texPut((SDL_Texture *)C->tex);
    C->tex = texGet(r); FLC[4]++;
    if (C->tex) { SDL_SetTextureBlendMode(C->tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(C->tex, SDL_ScaleModeLinear); }
}
#define FB_N 4      /* 먼 조각 묶음 = 4 × 4 조각 */
typedef struct { unsigned rb; int rbn; unsigned key, tkey; SDL_Texture *tex; int tres; long seen; } FarB;
static long R3_FB, FBR[8];   /* JDH_R3_STATS: 묶음으로 그린 수 */
static void rd_ter_fb_free(Terra *T) { if (!T->fb) return; for (int q = 0; q < T->nfb; q++) { FarB *F = &((FarB *)T->fb)[q]; if (F->rb) rtDel(F->rb); if (F->tex) SDL_DestroyTexture(F->tex); } free(T->fb); T->fb = NULL; T->nfb = 0; }
#define FB_RES 64   /* 묶을 수 있는 조각 그림 해상도 상한 */
static void terKeepPx(TerChunk *C, const unsigned char *px, int r) {   /* 64 이하는 그대로 · 크면 상자 평균으로 64 로 줄인 사본 */
    int o = r < FB_RES ? r : FB_RES, f = r / o; if (C->sres != o || !C->spx) { free(C->spx); C->spx = jb_alloc((size_t)o * o * 4); } C->sres = o;
    if (f == 1) { memcpy(C->spx, px, (size_t)o * o * 4); return; }
    for (int y = 0; y < o; y++) for (int x = 0; x < o; x++) { unsigned acc[4] = {0, 0, 0, 0};
        for (int b = 0; b < f; b++) { const unsigned char *q = px + ((size_t)(y * f + b) * r + x * f) * 4; for (int a = 0; a < f; a++, q += 4) for (int e = 0; e < 4; e++) acc[e] += q[e]; }
        unsigned char *d = C->spx + ((size_t)y * o + x) * 4; for (int e = 0; e < 4; e++) d[e] = (unsigned char)(acc[e] / (unsigned)(f * f)); }
}
/* 큰 조각 그림 (1024 이상 · GL) 은 한 프레임에 통째로 올리지 않고 줄 묶음으로 나눠 올림 (2048² = 16 MB 를 한 번에 올리고 밉맵까지 만들면 그 프레임이 끊김)
 *   올리는 동안은 있던 그림을 그대로 · 다 올리면 바꿔 끼우고 (해상도가 바뀌면 서서히 바뀜) 밉맵 · 먼 묶음용 작은 사본도 줄 묶음마다 함께 · 프레임마다 올리는 양 한도 TER_STG */
static long TER_STG, TER_STGB;   /* TER_STGB = 흐린 조각 (16 ~ 64 px 만 있음) 몫 — 처음 선명해지는 것은 압박과 상관없이 먼저 */
static double terResK(void) { static double k = -1; if (k < 0) { const char *e = getenv("JDH_TEXRES"); k = e ? atof(e) : 1.6; if (k < 0.2) k = 0.2; } return k; }   /* 화면 화소당 구운 텍셀 (0.8 → 1.6 · GL) */
static void terStgFrame(void);
#define STG_OK(C) (TER_STG > 0 || ((C)->bres <= 64 && TER_STGB > 0))
#define TER_STG_MAX (384L << 10)   /* 프레임마다 나눠 올리는 바이트 (0.10.1: 3 MB → 1 MB → 384 KB · 밉맵 단계도 이 몫에서 · 165 Hz 한 프레임 6 ms 안에 — 사용자 기록: 1 MB 올린 프레임이 GPU 2 ~ 3 ms 더) */
static void terStageDrop(TerChunk *C) { if (C->ntex) texPut((SDL_Texture *)C->ntex); C->ntex = NULL; free(C->npx); C->npx = NULL; C->nrow = 0; free(C->nmp); C->nmp = NULL; C->nmip = 0; }
/* (0.10.1 · 사용자 기록: 큰 조각 그림을 다 올린 프레임에 glGenerateMipmap (2048² → 16 MB) 이 GPU 를 몇 ms 막음) 밉맵 단계를 CPU 에서 2 × 2 평균으로 만들어
   바탕 줄 묶음과 함께 나눠 올림 — 다 올리면 「밉맵 있음」 표시 (glBindTx 가 다시 만들지 않음) · GL (EXE) 만 · 실패하면 예전처럼 GPU 가 만듦 */
#ifndef JB_WASM
static int mipLv(int r) { int n = 0; while ((r >> n) > 1) n++; return n; }   /* 1 × 1 까지 단계 수 (바탕 제외) */
static size_t mipOff(int r, int k) { size_t o = 0; for (int q = 1; q < k; q++) o += (size_t)(r >> q) * (r >> q) * 4; return o; }   /* nmp 안 단계 k (≥ 1) 의 자리 */
static void mipRows(TerChunk *C, int r, int k, int y0, int y1) {   /* 단계 k 의 줄 y0 … y1 을 단계 k − 1 에서 */
    int w = r >> k, pw = r >> (k - 1); const unsigned char *src = k == 1 ? C->npx : C->nmp + mipOff(r, k - 1); unsigned char *dst = C->nmp + mipOff(r, k);
    for (int y = y0; y < y1; y++) { const unsigned char *a = src + (size_t)(2 * y) * pw * 4, *b = a + (size_t)pw * 4; unsigned char *d = dst + (size_t)y * w * 4;
        for (int x = 0; x < w; x++, a += 8, b += 8, d += 4) for (int e = 0; e < 4; e++) d[e] = (unsigned char)((a[e] + a[e + 4] + b[e] + b[e + 4] + 2) >> 2); }
}
static int mipUp(SDL_Texture *t, int r, int k, int y0, int y1, const unsigned char *p) {   /* 단계 k 의 줄들을 GPU 로 (묶고 풂) */
    if (!GLON || !G.TexSubImage2D) return 0; float tw, th; if (SDL_GL_BindTexture(t, &tw, &th)) return 0;
    int w = r >> k; G.PixelStorei(GL_UNPACK_ROW_LENGTH, 0); G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    G.TexSubImage2D(GL_TEXTURE_2D, k, 0, y0, w, y1 - y0, GL_RGBA, GL_UNSIGNED_BYTE, p + (size_t)y0 * w * 4); SDL_GL_UnbindTexture(t); FLC[0] += (long)w * (y1 - y0) * 4; return 1;
}
static int mipAlloc(SDL_Texture *t, int r) {   /* 단계 1 … 끝 자리 만들기 (새 텍스쳐만 · 통에서 다시 쓰는 것은 이미 있음) */
    if (!GLON || !G.TexImage2D) return 0; if (SDL_GetTextureUserData(t) == (void *)2 || SDL_GetTextureUserData(t) == (void *)1) return 1;
    float tw, th; if (SDL_GL_BindTexture(t, &tw, &th)) return 0; int n = mipLv(r);
    for (int k = 1; k <= n; k++) G.TexImage2D(GL_TEXTURE_2D, k, GL_RGBA8, r >> k, r >> k, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    SDL_GL_UnbindTexture(t); SDL_SetTextureUserData(t, (void *)2); return 1;   /* 2 = 자리는 있음 · 내용은 아직 */
}
#endif
static void terKeepRows(TerChunk *C, const unsigned char *px, int r, int y0, int y1) {   /* terKeepPx 의 줄 묶음판 (y0 · y1 은 작은 사본 한 줄의 배수) */
    int o = FB_RES, f = r / o; if (C->sres != o || !C->spx) { free(C->spx); C->spx = jb_alloc((size_t)o * o * 4); C->sres = o; }
    for (int y = y0 / f; y < y1 / f; y++) for (int x = 0; x < o; x++) { unsigned acc[4] = {0, 0, 0, 0};
        for (int b = 0; b < f; b++) { const unsigned char *q = px + ((size_t)(y * f + b) * r + x * f) * 4; for (int a = 0; a < f; a++, q += 4) for (int e = 0; e < 4; e++) acc[e] += q[e]; }
        unsigned char *d = C->spx + ((size_t)y * o + x) * 4; for (int e = 0; e < 4; e++) d[e] = (unsigned char)(acc[e] / (unsigned)(f * f)); }
}
static int terStageStep(TerChunk *C) {   /* 1 = 다 올려 바꿔 끼움 */
    if (!C->npx) return 0;
    if (C->nver != C->ver) { terStageDrop(C); return 0; }   /* 그동안 지형이 바뀜 → 버리고 다시 굽기 */
    int r = C->nres, f = r / FB_RES;
    if (!C->ntex) {   /* 큰 텍스쳐 새로 만들기는 8 프레임에 하나 (만들기 · 밉맵 자리 잡기가 한 프레임에 몰려 끊기던 것) · 풀에 같은 크기가 있으면 바로 */
        static long lastMk = -100; int inPool = 0; for (int i = 0; i < nTPOOL; i++) if (TPOOLR[i] == r) { inPool = 1; break; }
        static int mkOn = -1; if (mkOn < 0) mkOn = getenv("JDH_MKLIMIT") != NULL;   /* 기본 끔 (회귀) · JDH_MKLIMIT=1 = 켬 */
        if (mkOn && !inPool && r >= 1024) { if (TER_FRAME - lastMk < 8 || FR_LATE) return 0; lastMk = TER_FRAME; }
        static int mkSp = -1; if (mkSp < 0) mkSp = getenv("JDH_NOMKSPLIT") == NULL;   /* 새 큰 텍스쳐 (풀에 없음): 한 프레임에 하나 · 만든 프레임엔 올리지 않음 (만들기 + 밉맵 자리 + 첫 줄 올림이 한 프레임에 겹쳐 지형 그림 15 ~ 18 ms 끊기던 것) · JDH_NOMKSPLIT=1 = 예전 */
        static long mkF = -1; int fresh = mkSp && !inPool;
        if (fresh && mkF == TER_FRAME) return 0;
        C->ntex = texGet(r); FLC[4]++; if (!C->ntex) { terStageDrop(C); return 0; }
        if (fresh) mkF = TER_FRAME;
        SDL_SetTextureBlendMode(C->ntex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(C->ntex, SDL_ScaleModeLinear);
#ifndef JB_WASM
        { static int noCM = -1; if (noCM < 0) noCM = getenv("JDH_NOCPUMIP") != NULL;
          C->nmip = 0; if (!noCM && rtOK() && mipAlloc((SDL_Texture *)C->ntex, r)) { free(C->nmp); C->nmp = jb_alloc(mipOff(r, mipLv(r) + 1) + 16); C->nmip = 1; } }
#endif
        if (fresh) return 0;   /* 올림은 다음 프레임부터 */
    }
    int lv5 = 0; while (lv5 < 5 && (f >> (lv5 + 1)) >= 1 && (r >> (lv5 + 1)) >= 1) lv5++;   /* 줄 묶음 (f 의 배수) 안에서 바로 만들 수 있는 단계 */
    while (C->nrow < r && STG_OK(C)) {
        long *B_ = TER_STG > 0 ? &TER_STG : &TER_STGB;
        int n = (int)(*B_ * 3 / 4 / ((long)r * 4)); n -= n % f; if (n < f) n = f; if (C->nrow + n > r) n = r - C->nrow;
        SDL_Rect rc = {0, C->nrow, r, n}; SDL_UpdateTexture((SDL_Texture *)C->ntex, &rc, C->npx + (size_t)C->nrow * r * 4, r * 4); FLC[0] += (long)r * n * 4;
#ifndef JB_WASM
        if (C->nmip) for (int k = 1; k <= lv5 && C->nmip; k++) { int a0 = C->nrow >> k, a1 = (C->nrow + n) >> k; mipRows(C, r, k, a0, a1); if (!mipUp((SDL_Texture *)C->ntex, r, k, a0, a1, C->nmp + mipOff(r, k))) C->nmip = 0; else *B_ -= (long)(r >> k) * (a1 - a0) * 4; }
#endif
        terKeepRows(C, C->npx, r, C->nrow, C->nrow + n); C->nrow += n; *B_ -= (long)r * n * 4;
    }
    if (C->nrow < r) return 0;
#ifndef JB_WASM
    if (C->nmip) { int n = mipLv(r); for (int k = lv5 + 1; k <= n && C->nmip; k++) { mipRows(C, r, k, 0, r >> k); if (!mipUp((SDL_Texture *)C->ntex, r, k, 0, r >> k, C->nmp + mipOff(r, k))) C->nmip = 0; } }   /* 나머지 작은 단계 (≤ 64 px) 는 한 번에 */
    int cpuMip = C->nmip; free(C->nmp); C->nmp = NULL; C->nmip = 0;
#else
    int cpuMip = 0;
#endif
    if (C->tex && rtOK() && TER_FRAME - C->seen <= 2 && C->bres != r) { if (C->otex) texPut((SDL_Texture *)C->otex); C->otex = C->tex; C->fade0 = perf_now(); }   /* 해상도가 바뀌면 서서히 (terNewTex 와 같음) */
    else if (C->tex) texPut((SDL_Texture *)C->tex);
    C->tex = C->ntex; C->ntex = NULL; 
#ifndef JB_WASM
    if (cpuMip) SDL_SetTextureUserData((SDL_Texture *)C->tex, (void *)1); else
#endif
    MIP_DIRTY((SDL_Texture *)C->tex);
    C->bver = C->nver; C->bres = r; free(C->npx); C->npx = NULL; C->nrow = 0;
    return 1;
}
static SDL_Texture *terTex(Terra *T, TerChunk *C, int cx, int cz, int res) {
    C->seen = (int)TER_FRAME;
    { static int dbg = -1; if (dbg < 0) dbg = getenv("JDH_TERDBG") != NULL; if (dbg && res >= 512 && TER_FRAME % 30 == 0) fprintf(stderr, "[terdbg] f%ld ch %d,%d res %d bres %d fresh %d npx %d %d/%d stg %ld bud %ld\n", (long)TER_FRAME, cx, cz, res, C->bres, C->tex && C->bver == C->ver, C->npx != NULL, C->nrow, C->nres, (long)TER_STG, (long)TER_BUDGET); }
#if !defined(__wasm__)
    if (C->npx) { terStageStep(C); return C->tex; }   /* 나눠 올리는 중: 있던 그림 (없으면 아직 NULL → 색만) */
#endif
    int fresh = C->tex && C->bver == C->ver;
    if (fresh && (C->bres == res || (GLON && res < C->bres && C->bres <= res * 4))) return C->tex;   /* GL: 멀어져 작아져도 다시 굽지 않음 (밉맵이 알아서 줄임) */
    {   /* 뒤 스레드 굽기: 다 된 것만 올림 (한 프레임에 올리는 양 한도) · 아직이면 있는 그림 · 하나도 없으면 아주 작게 바로 굽기 */
        int rq = res;
#if defined(__wasm__) || defined(JB_COOPBAKE)
        { int cap = C->tex && C->bres >= 16 ? C->bres * 4 : 64; if (rq > cap) rq = cap; }   /* HTML: 스레드가 없어 굽기가 느림 → 4 배씩 차례로 선명하게 (큰 것 하나를 기다리며 흐린 채로 있지 않게) */
#endif
#if !defined(__wasm__)
        if (GLON && C->tex && !STG_OK(C)) return C->tex;   /* 이번 프레임 올림 몫을 다 씀: 다 구운 것도 다음 프레임에 (한 프레임에 여러 조각을 통째로 올려 끊기던 것) */
#endif
        unsigned char *bp = NULL; int br = 0, bv = 0, st = C->tex && TER_BUDGET <= 0 ? 0 : ter_bake_poll(T, cz * T->cnx + cx, rq, C->ver, &bp, &br, &bv);
        if (st == 1) {
            if (bv == C->ver) {
#if !defined(__wasm__)
                if (GLON && br >= 256 && C->tex) { C->npx = bp; C->nres = br; C->nver = bv; C->nrow = 0; TER_BUDGET -= (long)br * br; terStageStep(C); return C->tex; }   /* 큰 그림: 나눠 올림 (bp 는 다 올린 뒤 놓음) */
#endif
                if (!C->tex || C->bres != br) terNewTex(C, br);
                if (C->tex) { SDL_UpdateTexture(C->tex, NULL, bp, br * 4); MIP_DIRTY(C->tex); FLC[0] += (long)br * br * 4; TER_STG -= (long)br * br * 4; } C->bver = bv; C->bres = br; TER_BUDGET -= (long)br * br; terKeepPx(C, bp, br);
            }
            free(bp); fresh = C->tex && C->bver == C->ver;
            if (fresh && (C->bres == res || (GLON && res < C->bres && C->bres <= res * 4))) return C->tex;
            rq = res;
#if defined(__wasm__) || defined(JB_COOPBAKE)
            { int cap = C->tex && C->bres >= 16 ? C->bres * 4 : 64; if (rq > cap) rq = cap; }
#endif
            st = ter_bake_poll(T, cz * T->cnx + cx, rq, C->ver, &bp, &br, &bv);   /* 다시 요청 */
        }
        if (st == 0) { if (C->tex) return C->tex; { static int r16 = -1; if (r16 < 0) r16 = getenv("JDH_FIRST16") != NULL; res = r16 || res < 64 ? 16 : 64; } }   /* 처음 바로 굽는 그림 16 → 64 px (가까운 땅이 색 덩어리로 흐리던 것) */   /* 처음: 16 px 를 바로 (아주 쌈) → 나중에 선명하게 */
    }
    if (C->tex && TER_BUDGET <= 0) return C->tex;   /* 이번 프레임은 다 구웠음 — 있는 것 (흐리거나 지난 것) 을 그대로 */
    if (!C->tex && TER_BUDGET <= 0 && res > 32) res = 32;
    unsigned char *px = jb_alloc((size_t)res * res * 4); double sk0 = perf_now(); ter_bake(T, cx, cz, res, px); SPK[0] += perf_now() - sk0; SPKN[0]++; TER_BUDGET -= (long)res * res;
    if (!C->tex || C->bres != res) terNewTex(C, res);
    if (C->tex) { SDL_UpdateTexture(C->tex, NULL, px, res * 4); MIP_DIRTY(C->tex); FLC[0] += (long)res * res * 4; } FLC[6]++; terKeepPx(C, px, res);
    free(px); C->bver = C->ver; C->bres = res; return C->tex;
}
static double terEdgeDev(const Terra *T, int fixed, int a0, int a1, int step, int alongX) {   /* 걸음 step 으로 줄였을 때 가장자리의 높이 차 (진짜 ↔ 직선 보간) 의 최대 */
    if (step <= 1) return 0; double mx = 0;
    for (int s0 = a0; s0 < a1; s0 += step) {
        int s1 = s0 + step < a1 ? s0 + step : a1; double h0 = alongX ? T->h[(size_t)fixed * T->nx + s0] : T->h[(size_t)s0 * T->nx + fixed], h1 = alongX ? T->h[(size_t)fixed * T->nx + s1] : T->h[(size_t)s1 * T->nx + fixed];
        for (int k = s0 + 1; k < s1; k++) { double t = (double)(k - s0) / (s1 - s0), hv = alongX ? T->h[(size_t)fixed * T->nx + k] : T->h[(size_t)k * T->nx + fixed]; mx = fmax(mx, fabs(hv - (h0 + (h1 - h0) * t))); }
    }
    return mx;
}
/* Terra 풀: 보이는 조각 중 가까운 것부터 · 포기마다 엇갈린 판 둘 (양면) · 바람에 윗부분이 흔들림 · 거리 끝 25% 에서 키가 줄어 사라짐 (툭 생기지 않게)
 *   포기는 조각마다 한 번 만들어 둠 (높이 · 겹이 바뀌면 다시) · 프레임 한도 GL 16000 · 기본 그리기 3000 포기 (언덕에 가려진 조각은 건너뜀) */
static CV terCV(const double *w, double u, double v) { CV r; double d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]}; r.c[0] = dot3(d, C3R); r.c[1] = dot3(d, C3U); r.c[2] = dot3(d, C3F); r.u = u; r.v = v; r.l[0] = r.l[1] = r.l[2] = 1; r.g[0] = r.g[1] = r.g[2] = r.g[3] = 0; return r; }
/* ---------- 먼 나무 그림 (impostor) — lod 가 있는 내장 모델 (나무 · 덤불 · 바위) 을 8 방향에서 미리 그려 한 장 (8 칸) 에 담고,
 *   화면에서 작으면 (반지름 IMP_PX 화소 아래) 모델 대신 눈을 향한 판 하나 (삼각형 2 개) 로 그림 · 가까운 방향의 칸을 씀
 *   GL = 밉맵 (자동) · 기본 그리기 = 미리 줄인 그림 2 단계 (화면 크기로 고름) ---------- */
#define IMP_N 8
#define IMP_C 128
#define IMP_PX 64   /* 45 → 64: 먼 나무를 더 일찍 그림 (판) 으로 */
#define LOD_PX 150   /* 200 → 150 · 현실적인 나무: 이보다 작으면 가운데 단계 (가지 · 잎 판 줄임) */
#define LOD_FADE 300.0   /* ms */
static int LOD_BUSY;   /* 이 프레임에 단계를 바꾸는 중인 물체가 있음 */
/* 개체 한도: 단계가 있는 모델 (나무 · 덤불 · 바위) 의 꼭짓점 합이 한도를 넘으면 단계 거리 (LOD_PX · IMP_PX) 를 LODK 배로 늘려 먼 것부터 그림 (텍스쳐) 으로
 *   — 숲처럼 나무가 뭉친 곳에서 자동 · 한도 아래로 내려가면 천천히 되돌림 (JDH_LODBUD = 한도 · 0 = 끔) */
static double LODK = 1, LODC, LODCp; static long LODB = -1;
typedef struct { const Model3 *md; SDL_Texture *tex[3]; double hs, y0, cy, rs; int ok; float *ib; int nib, cib; } Imp;   /* ib = 이번 프레임 GPU 로 한 번에 그릴 나무 (자리 3 · 가로 · 세로 배율 · y 회전) */
/* 반구 팔면체 (hemi-octahedral) 격자 IMP_G × IMP_G — 칸마다 위쪽 반구의 한 방향에서 본 그림
 *   방향 d (y ≥ 0) → p = (dx, dz) / (|dx| + |dy| + |dz|) → (u, v) = (px + pz, px − pz) ∈ [−1, 1]² · 보는 방향에 가장 가까운 칸을 그림 (위에서 내려다봐도 맞는 모양)
 *   JDH_IMPAZ=1 = 예전 (옆 8 방향 · 세로 판) */
#define IMP_G 8
static int impOcta(void) { static int v = -1; if (v < 0) v = getenv("JDH_IMPAZ") == NULL; return v; }
static void impOctDec(double u, double v, double *d) { double x = (u + v) / 2, z = (u - v) / 2, y = 1 - fabs(x) - fabs(z); d[0] = x; d[1] = fmax(0, y); d[2] = z; norm3(d); }
static void impOctEnc(const double *d, int *ci, int *cj) {
    double y = fmax(0, d[1]), s = fabs(d[0]) + y + fabs(d[2]); if (s < 1e-12) { *ci = *cj = IMP_G / 2; return; }
    double px = d[0] / s, pz = d[2] / s, u = px + pz, v = px - pz;
    int i = (int)floor((u + 1) / 2 * IMP_G), j = (int)floor((v + 1) / 2 * IMP_G); *ci = i < 0 ? 0 : i >= IMP_G ? IMP_G - 1 : i; *cj = j < 0 ? 0 : j >= IMP_G ? IMP_G - 1 : j; }
static void impBasis(const double *e, double *ux, double *uy) {   /* 보는 방향 e 에 수직인 오른쪽 · 위 (위가 되도록 세계 y 를 기준 · 바로 위에서면 −z) */
    double up[3] = {0, 1, 0}; if (fabs(e[1]) > 0.999) { up[0] = 0; up[1] = 0; up[2] = -1; }
    cross3(up, e, ux); norm3(ux); cross3(e, ux, uy); norm3(uy); }
static Imp IMPS[24]; static int nIMP; static Imp *impBake(Imp *I, const Model3 *md);
static Img *impTexImg(const char *path) {
    static char **P; static Img **I; static int n, cap;   /* 풀어 둔 그림 (칸 수 제한 없음 — 넘친 것을 매번 다시 풀면 프레임마다 새어 나감) */
    for (int i = 0; i < n; i++) if (!strcmp(P[i], path)) return I[i];
    int w, h, f = 0; Img *im = rd_image(path, &w, &h, &f); if (f || !imgLoad(im)) im = NULL;
    if (n == cap) { cap = cap ? cap * 2 : 32; P = jb_realloc(P, sizeof *P * cap); I = jb_realloc(I, sizeof *I * cap); } P[n] = jb_strdup(path); I[n] = im; n++; return im;
}
static SDL_Texture *impMakeTex(const unsigned char *px, int w, int h) {
    unsigned char *bl = rgbBleed(px, w, h); SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) { SDL_UpdateTexture(t, NULL, bl ? bl : px, w * 4); SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); }
    free(bl); return t;
}
static unsigned char *impHalf(const unsigned char *s, int w, int h, double cov) {   /* 2 × 2 → 1 (불투명한 것의 평균 · 덮인 몫이 cov 이상이면 불투명) */
    int W = w / 2, H = h / 2; unsigned char *d = jb_calloc((size_t)W * H * 4);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        int c[3] = {0, 0, 0}, n = 0;
        for (int q = 0; q < 4; q++) { const unsigned char *p = s + ((size_t)(y * 2 + (q >> 1)) * w + x * 2 + (q & 1)) * 4; if (p[3] >= 128) { for (int e = 0; e < 3; e++) c[e] += p[e]; n++; } }
        unsigned char *o = d + ((size_t)y * W + x) * 4; if (n && n >= cov * 4) { for (int e = 0; e < 3; e++) o[e] = (unsigned char)(c[e] / n); o[3] = 255; }
    }
    return d;
}
static void impClose(unsigned char *px, int n) {   /* 닫기 (팽창 r 1 → 침식 r 1 · 바늘잎 사이 1 ~ 2 칸 구멍만) · 새로 채운 칸은 주변 불투명 칸 하나의 색 · JDH_IMPHOLES=1 = 하지 않음 */
    static int off = -1; if (off < 0) off = getenv("JDH_IMPHOLES") != NULL; if (off) return;
    const int R = 1; unsigned char *D = jb_calloc((size_t)n * n), *E = jb_calloc((size_t)n * n);
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { int on = 0;
        for (int dy = -R; dy <= R && !on; dy++) for (int dx = -R; dx <= R; dx++) { int X = x + dx, Y = y + dy; if (X < 0 || Y < 0 || X >= n || Y >= n || dx * dx + dy * dy > R * R) continue; if (px[((size_t)Y * n + X) * 4 + 3] >= 128) { on = 1; break; } }
        D[(size_t)y * n + x] = (unsigned char)on; }
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { int on = 1;
        for (int dy = -R; dy <= R && on; dy++) for (int dx = -R; dx <= R; dx++) { int X = x + dx, Y = y + dy; if (dx * dx + dy * dy > R * R) continue; if (X < 0 || Y < 0 || X >= n || Y >= n || !D[(size_t)Y * n + X]) { on = 0; break; } }
        E[(size_t)y * n + x] = (unsigned char)on; }
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { unsigned char *o = px + ((size_t)y * n + x) * 4; if (o[3] >= 128 || !E[(size_t)y * n + x]) continue;
        const unsigned char *pick = NULL; int k = 0; unsigned hsh = (unsigned)(x * 73856093u ^ y * 19349663u);
        for (int dy = -R; dy <= R; dy++) for (int dx = -R; dx <= R; dx++) { int X = x + dx, Y = y + dy; if (X < 0 || Y < 0 || X >= n || Y >= n) continue; const unsigned char *q = px + ((size_t)Y * n + X) * 4; if (q[3] >= 128 && (hsh % (unsigned)(++k)) == 0) pick = q; hsh = hsh * 1103515245u + 12345u; }
        if (pick) { for (int e = 0; e < 3; e++) o[e] = pick[e]; o[3] = 255; } }   /* 평균 대신 이웃 한 칸의 색을 그대로 옮김 — 무늬가 뭉개지지 않음 */
    free(D); free(E);
}
static Img *umipPath(const char *path) {   /* setPoliageMipmap 이 걸린 그림이면 그 사용자 그림 (그림 나무는 멀리서만 보이므로 처음부터 그것으로 구움) */
    for (int i = 0; i < nUMP; i++) if (UMP[i].im->path && !strcmp(UMP[i].im->path, path) && imgLoad(UMP[i].u)) return UMP[i].u; return NULL; }
static Imp *impGet(const Model3 *md) {
    /* 새로 굽기는 한 프레임에 12 ms 까지만 시작 — 나무 종류가 많은 장면의 첫 화면이 몇 초씩 멈추지 않게 (못 구운 것은 이번 프레임만 단순한 모델로 그림) */
    static int fr = -1, all = -1; static double used; if (all < 0) { const char *e = getenv("JDH_SYNCBAKE"); all = e && *e == '1'; } if (fr != (int)TER_FRAME) { fr = (int)TER_FRAME; used = 0; }
    if (IMP_DIRTY) {   /* 사용자 밉맵이 바뀜 → 이미 구운 그림 나무를 같은 자리에서 다시 (가리키는 곳이 그대로라 캐시가 깨지지 않음) */
        IMP_DIRTY = 0; for (int i = 0; i < nIMP; i++) { for (int q = 0; q < 3; q++) if (IMPS[i].tex[q]) { SDL_DestroyTexture(IMPS[i].tex[q]); IMPS[i].tex[q] = NULL; } IMPS[i].ok = -1; } }
    for (int i = 0; i < nIMP; i++) if (IMPS[i].md == md) { if (IMPS[i].ok >= 0) return IMPS[i].ok ? &IMPS[i] : NULL; if (used > 12 && !all) return NULL; double t0 = perf_now(); Imp *R = impBake(&IMPS[i], md); used += perf_now() - t0; return R; }
    if (nIMP >= (int)(sizeof IMPS / sizeof IMPS[0])) return NULL;
    if (used > 12 && !all) return NULL;
    double t0 = perf_now(); Imp *R = impBake(&IMPS[nIMP++], md); used += perf_now() - t0; return R;
}
typedef struct { const Model3 *md; Img **im; unsigned char *A; double cy, rs, rxz, y0, y1, hs; int OC, S, AW; } ImpJob;
static void impViews(void *cx, int k0, int k1) {   /* 방향 k0 ~ k1 − 1 의 그림 (방향마다 제 칸에만 씀 → 여러 코어로) */
    const ImpJob *Q = cx; const Model3 *md = Q->md; unsigned char *A = Q->A; const double cy = Q->cy, rs = Q->rs, rxz = Q->rxz, y0 = Q->y0, y1 = Q->y1, hs = Q->hs; const int OC = Q->OC, S = Q->S, AW = Q->AW;
    float *Z = jb_alloc(sizeof(float) * S * S); unsigned char *B = jb_alloc((size_t)S * S * 4);
    for (int k = k0; k < k1; k++) {
        double e[3], ux[3], uy[3], c0[3], half;
        if (OC) { impOctDec(((k % IMP_G) + 0.5) / IMP_G * 2 - 1, ((k / IMP_G) + 0.5) / IMP_G * 2 - 1, e); impBasis(e, ux, uy); c0[0] = 0; c0[1] = cy; c0[2] = 0; half = rs; }
        else { double a = k * 2 * M_PI / IMP_N; e[0] = sin(a); e[1] = 0; e[2] = cos(a); ux[0] = cos(a); ux[1] = 0; ux[2] = -sin(a); uy[0] = 0; uy[1] = 1; uy[2] = 0; c0[0] = 0; c0[1] = y0 + hs; c0[2] = 0; half = hs; }
        double L[3] = {-0.3 * ux[0] + 0.5 * e[0], 0.8 - 0.3 * ux[1] + 0.5 * e[1], -0.3 * ux[2] + 0.5 * e[2]}; norm3(L);
        for (int i = 0; i < S * S; i++) Z[i] = -1e30f; memset(B, 0, (size_t)S * S * 4);
        for (int pi = 0; pi < md->np; pi++) {
            const Part3 *pt = &md->p[pi]; Img *im = Q->im[pi]; int cr = 255, cg = 255, cb = 255; if (pt->color[0]) hexRGB(pt->color, &cr, &cg, &cb);
            for (int ti = 0; ti < pt->ntri; ti++) {
                const double *P[3] = {md->v[pt->t[ti][0]], md->v[pt->t[ti][1]], md->v[pt->t[ti][2]]}; double X[3], Y[3], D[3];
                for (int q = 0; q < 3; q++) { double r[3] = {P[q][0] - c0[0], P[q][1] - c0[1], P[q][2] - c0[2]}; X[q] = (dot3(r, ux) + half) / (2 * half) * S; Y[q] = (1 - (dot3(r, uy) + half) / (2 * half)) * S; D[q] = dot3(r, e); }
                double e1[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]}, e2[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]}, n[3]; cross3(e1, e2, n); norm3(n);
                if (dot3(n, e) < 0) { n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2]; }
                double sh = 0.7 + 0.4 * fmax(0, dot3(n, L)), shv[3] = {sh, sh, sh};
                if (md->leafy && pt->nrm) for (int q = 0; q < 3; q++) {   /* 수관: 둥근 법선 + 안쪽 · 아래쪽은 어둡게 (잎이 하늘을 가림) */
                    double nn[3] = {pt->nrm[ti][q * 3], pt->nrm[ti][q * 3 + 1], pt->nrm[ti][q * 3 + 2]}, dx = P[q][0] / rxz, dz = P[q][2] / rxz, dy = (P[q][1] - y0) / (y1 - y0), in = fmin(1, sqrt(dx * dx + dz * dz) * 0.9 + fmax(0, dy - 0.45) * 1.1);
                    shv[q] = (0.62 + 0.5 * fmax(0, dot3(nn, L))) * (0.62 + 0.38 * in) * 0.95; }
                double ar = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]); if (fabs(ar) < 1e-12) continue;
                int xa = (int)fmax(0, floor(fmin(X[0], fmin(X[1], X[2])))), xb = (int)fmin(S - 1, ceil(fmax(X[0], fmax(X[1], X[2])))), ya = (int)fmax(0, floor(fmin(Y[0], fmin(Y[1], Y[2])))), yb = (int)fmin(S - 1, ceil(fmax(Y[0], fmax(Y[1], Y[2]))));
                const float *uv = pt->uv ? pt->uv[ti] : NULL;
                const double ia = 1 / ar, dx0 = (Y[1] - Y[2]) * ia, dx1 = (Y[2] - Y[0]) * ia;   /* 무게는 x 로 곧게 변함 — 나눗셈은 삼각형에 한 번 */
                for (int y = ya; y <= yb; y++) { double py = y + 0.5, r0 = (X[1] * (Y[2] - py) - X[2] * (Y[1] - py)) * ia, r1 = (X[2] * (Y[0] - py) - X[0] * (Y[2] - py)) * ia;
                  for (int x = xa; x <= xb; x++) {
                    double px = x + 0.5, w0 = r0 + px * dx0, w1 = r1 + px * dx1, w2 = 1 - w0 - w1;
                    if (w0 < -1e-6 || w1 < -1e-6 || w2 < -1e-6) continue;
                    float z = (float)(w0 * D[0] + w1 * D[1] + w2 * D[2]); if (z <= Z[y * S + x]) continue;
                    double c[3] = {cr, cg, cb};
                    if (im && uv) { double u = w0 * uv[0] + w1 * uv[2] + w2 * uv[4], v = w0 * uv[1] + w1 * uv[3] + w2 * uv[5]; long iu = (long)u, iv = (long)v; if (iu > u) iu--; if (iv > v) iv--; int tx = (int)((u - iu) * im->w), ty = (int)((v - iv) * im->h); if (tx >= im->w || tx < 0) tx = 0; if (ty >= im->h || ty < 0) ty = 0;
                        const unsigned char *tp = im->px + ((size_t)ty * im->w + tx) * 4; if (tp[3] < 128) continue; for (int q = 0; q < 3; q++) c[q] *= tp[q] / 255.0; }
                    Z[y * S + x] = z; sh = w0 * shv[0] + w1 * shv[1] + w2 * shv[2]; unsigned char *o = B + ((size_t)y * S + x) * 4; for (int q = 0; q < 3; q++) { double cv = c[q] * sh; o[q] = (unsigned char)(cv < 255 ? cv : 255); } o[3] = 255;
                } }
            }
        }
        unsigned char *h1 = impHalf(B, S, S, 0.25);   /* 가는 가지도 남게 (1/4 만 덮여도) */
        impClose(h1, IMP_C);   /* 잎 사이 작은 구멍을 메움 — 멀리서 바늘잎 사이가 숭숭 뚫려 반투명한 얼룩처럼 보였음 */
        int ox = OC ? (k % IMP_G) * IMP_C : k * IMP_C, oy = OC ? (k / IMP_G) * IMP_C : 0;
        for (int y = 0; y < IMP_C; y++) memcpy(A + ((size_t)(oy + y) * AW + ox) * 4, h1 + (size_t)y * IMP_C * 4, IMP_C * 4);
        free(h1);
    }
    free(Z); free(B);
}
static Imp *impBake(Imp *I, const Model3 *md) {
    I->md = md; I->ok = 0;
    double rxz = 0, y0 = 1e30, y1 = -1e30; for (int k = 0; k < md->nv; k++) { rxz = fmax(rxz, hypot(md->v[k][0], md->v[k][2])); y0 = fmin(y0, md->v[k][1]); y1 = fmax(y1, md->v[k][1]); }
    if (!(y1 > y0)) return NULL;
    double hs = fmax(rxz, (y1 - y0) / 2) * 1.02; I->hs = hs; I->y0 = y0;
    double cy = (y0 + y1) / 2, rs = 0; for (int k = 0; k < md->nv; k++) { double dx = md->v[k][0], dy = md->v[k][1] - cy, dz = md->v[k][2]; rs = fmax(rs, dx * dx + dy * dy + dz * dz); }
    rs = sqrt(rs) * 1.02; I->cy = cy; I->rs = rs;
    const int OC = impOcta(), NV = OC ? IMP_G * IMP_G : IMP_N, S = IMP_C * 2, AW = OC ? IMP_C * IMP_G : IMP_C * IMP_N, AH = OC ? IMP_C * IMP_G : IMP_C;   /* 2 배로 그린 뒤 줄임 (가는 가지 · 잎) */
    unsigned char *A = jb_calloc((size_t)AW * AH * 4); Img **ims = jb_calloc(sizeof(Img *) * (size_t)(md->np + 1));
    for (int pi = 0; pi < md->np; pi++) { const Part3 *pt = &md->p[pi]; ims[pi] = pt->texPath ? impTexImg(pt->texPath) : NULL; Img *uu = pt->texPath && nUMP ? umipPath(pt->texPath) : NULL; if (uu) ims[pi] = uu; }   /* 그림은 먼저 읽어 둠 */
    ImpJob Q = {md, ims, A, cy, rs, rxz, y0, y1, hs, OC, S, AW}; jb_pfor(NV, impViews, &Q, 1); free(ims);
    I->tex[0] = impMakeTex(A, AW, AH);
    unsigned char *a1 = impHalf(A, AW, AH, 0.5), *a2 = impHalf(a1, AW / 2, AH / 2, 0.5);
    I->tex[1] = impMakeTex(a1, AW / 2, AH / 2); I->tex[2] = impMakeTex(a2, AW / 4, AH / 4); free(a1); free(a2); free(A);
    I->ok = I->tex[0] && I->tex[1] && I->tex[2]; return I->ok ? I : NULL;
}
static int impGpu(const Imp *I, const double *P, double hw, double ht, double yb, double ex, double ez, double u0, double u1, double li);
static int impGpuM(const Imp *I, const double *M, const double *S, const double *B, const float *uv, double ls, double li);
static M3 *IMP_M; static double R3_NOW;
static int glInsOK;
static int impBatchOn(void) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOIMPBATCH") != NULL;
#ifdef JB_WASM
    return !off && GLON && rtOK() && !OLVX && !OJE_RMODE;   /* HTML: WebGL2 = 인스턴싱 늘 있음 (jbw.mjs g3Ret uMd 4) */
#else
    return !off && GLON && glInsOK && rtOK() && !OLVX && !OJE_RMODE;
#endif
}   /* 지금 그리는 물체 (칸 바뀜 섞기 상태) */
#define IMP_FADE 250.0   /* ms */
static void impPush(Imp *J, const double *P, double sh, double sv, double ry) {   /* GPU 묶음에 나무 하나 (자리 3 · 가로 · 세로 배율 · y 회전) */
    if (J->nib >= J->cib) { J->cib = J->cib ? J->cib * 2 : 1024; J->ib = jb_realloc(J->ib, sizeof(float) * 6 * J->cib); }
    float *o = J->ib + (size_t)J->nib * 6; J->nib++;
    o[0] = WOF(P[0], 0); o[1] = (float)P[1]; o[2] = WOF(P[2], 2); o[3] = (float)sh; o[4] = (float)sv; o[5] = (float)ry;
}
static void impDraw(const Imp *I, const double *P, const double *s, double ry, int al) {
    if (impOcta()) {   /* 반구 팔면체: 모델 공간에서 눈 쪽 방향 → 가장 가까운 칸 · 판은 그 칸의 방향을 바라봄 (구운 그림과 같은 기하) */
        if (al >= 255 && T3_DF == 0 && impBatchOn()) {   /* 칸 고르기 · 방향 · 빛은 셰이더 (uMd 4) — CPU 는 나무마다 6 개 값만 */
            double sh = fmax(fabs(s[0]), fabs(s[2])), sv = fabs(s[1]); impPush((Imp *)I, P, sh, sv, ry);
            if (IMP_M && !MIRP) { IMP_M->impC = 0; IMP_M->impP = 0; }
            double rr = I->rs * fmax(sh, sv), d[3] = {P[0] - C3E[0], P[1] + I->cy * sv - C3E[1], P[2] - C3E[2]}, zf = dot3(d, C3F) + rr; if (zf > RZMAX) RZMAX = zf;
            { double dn = sqrt(dot3(d, d)) - rr; if (dn < RZMIN) RZMIN = dn; }
            return;
        }
        double cyW = P[1] + I->cy * s[1], dw[3] = {C3E[0] - P[0], C3E[1] - cyW, C3E[2] - P[2]}, dl = sqrt(dot3(dw, dw)); if (dl < 1e-9) return;
        double cy_ = cos(ry), sy_ = sin(ry), dm[3] = {(dw[0] * cy_ - dw[2] * sy_) / dl, dw[1] / dl, (dw[0] * sy_ + dw[2] * cy_) / dl};   /* 세계 → 모델 (y 축 −ry) */
        int ci, cj; impOctEnc(dm, &ci, &cj);
        /* 칸이 바뀌면 IMP_FADE 동안 옛 칸 · 새 칸을 디더로 섞음 (GL · LOD 전환 중이 아닐 때)
         *   칸 경계에서 떨지 않게 새 칸 방향이 지금 칸보다 조금 더 가까울 때만 바꿈 · JDH_NOIMPFADE=1 = 바로 바꿈 */
        static int nofade = -1; if (nofade < 0) nofade = getenv("JDH_NOIMPFADE") != NULL;
        M3 *mm = IMP_M; int pc = -1; double fq = 0;
        if (mm) { int nc = cj * IMP_G + ci, cc = mm->impC - 1;
            if (cc >= 0 && cc != nc) { double ec[3], en[3]; impOctDec((cc % IMP_G + 0.5) / IMP_G * 2 - 1, (cc / IMP_G + 0.5) / IMP_G * 2 - 1, ec); impOctDec((ci + 0.5) / IMP_G * 2 - 1, (cj + 0.5) / IMP_G * 2 - 1, en);
                if (dot3(en, dm) < dot3(ec, dm) + 0.004) { ci = cc % IMP_G; cj = cc / IMP_G; nc = cc; }
                else if (!MIRP) { mm->impP = (short)(cc + 1); mm->impT = R3_NOW; } }
            if (!MIRP) mm->impC = (short)(nc + 1);
            if (!nofade && GLON && T3_DF == 0 && mm->impP > 0 && mm->impP != mm->impC) { double el = R3_NOW - mm->impT; if (el < IMP_FADE && el >= 0) { pc = mm->impP - 1; fq = el / IMP_FADE; } else mm->impP = 0; } }
        int cellI[2] = {ci, cj}, nPass = pc >= 0 ? 2 : 1; signed char df0 = T3_DF; int q = (int)fmin(15, fmax(1, floor(fq * 16)));
        for (int pass = 0; pass < nPass; pass++) {
        if (nPass == 2) { if (pass == 0) { ci = pc % IMP_G; cj = pc / IMP_G; T3_DF = (signed char)-q; } else { ci = cellI[0]; cj = cellI[1]; T3_DF = (signed char)q; } }
        static double CB[IMP_G * IMP_G][9]; static int cbOk;   /* 칸마다 방향 · 오른쪽 · 위 (한 번만 셈 · 숲에서 나무 수천 그루마다 다시 세던 것) */
        if (!cbOk) { for (int c = 0; c < IMP_G * IMP_G; c++) { impOctDec((c % IMP_G + 0.5) / IMP_G * 2 - 1, (c / IMP_G + 0.5) / IMP_G * 2 - 1, CB[c]); impBasis(CB[c], CB[c] + 3, CB[c] + 6); } cbOk = 1; }
        const double *e = CB[cj * IMP_G + ci], *ux = e + 3, *uy = e + 6;
        double ew[3], uxw[3], uyw[3]; const double *src[3] = {e, ux, uy}; double *dst[3] = {ew, uxw, uyw};   /* 모델 → 세계 (y 축 +ry) */
        for (int q = 0; q < 3; q++) { const double *a = src[q]; double *b = dst[q]; b[0] = a[0] * cy_ + a[2] * sy_; b[1] = a[1]; b[2] = -a[0] * sy_ + a[2] * cy_; }
        double sh = fmax(fabs(s[0]), fabs(s[2])), sv = fabs(s[1]), hw = I->rs * sh, hh = I->rs * fmax(sh, sv);
        double cw[3] = {P[0], cyW, P[2]}, d[3] = {cw[0] - C3E[0], cw[1] - C3E[1], cw[2] - C3E[2]}, z = dot3(d, C3F); if (z < NEAR3) return;
        double hpx = 2 * hh * C3f / z; int L = GLON ? 0 : hpx > 96 ? 0 : hpx > 48 ? 1 : 2;
        double nn[3] = {ew[0] * 0.55, 0.83, ew[2] * 0.55}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)); li = fmin(1.3, li / 0.78);
        const double AT = IMP_C * IMP_G; float uv[4] = {(float)((ci * IMP_C + 0.5) / AT), (float)((IMP_C - 1) / AT), (float)((cj * IMP_C + 0.5) / AT), (float)((IMP_C - 1) / AT)};
        double B0[3] = {cw[0] - uyw[0] * hh, cw[1] - uyw[1] * hh, cw[2] - uyw[2] * hh};
        if (al >= 255) { double M[9] = {uxw[0], uxw[1], uxw[2], uyw[0], uyw[1], uyw[2], ew[0], ew[1], ew[2]}, S2[3] = {hw, 2 * hh, 1};
            double ls = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(ew, CAM3.light)); if (impGpuM(I, M, S2, B0, uv, ls, li)) continue; }
        SDL_Color col = {(Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li), (Uint8)al};
        double p0[3], p1[3], p2[3], p3[3]; for (int q = 0; q < 3; q++) { p0[q] = B0[q] - uxw[q] * hw; p1[q] = B0[q] + uxw[q] * hw; p2[q] = p1[q] + uyw[q] * 2 * hh; p3[q] = p0[q] + uyw[q] * 2 * hh; }
        double u0 = uv[0], u1 = uv[0] + uv[1], vb = uv[2] + uv[3], vt = uv[2];
        CV v0 = terCV(p0, u0, vb), v1 = terCV(p1, u1, vb), v2 = terCV(p2, u1, vt), v3 = terCV(p3, u0, vt);
        T3_SM = 0; T3_IMG = NULL; T3_FR = 2; T3_YMAX = (float)fmax(fmax(p0[1], p1[1]), fmax(p2[1], p3[1]));
        triEmit(v0, v1, v2, col, I->tex[L], NULL); triEmit(v0, v2, v3, col, I->tex[L], NULL);
        T3_FR = 0;
        }
        T3_DF = df0; return;
    }
    double ex = C3E[0] - P[0], ez = C3E[2] - P[2], el = hypot(ex, ez); if (el < 1e-9) return; ex /= el; ez /= el;
    double cy = cos(ry), sy = sin(ry), mx = ex * cy - ez * sy, mz = ex * sy + ez * cy, a = atan2(mx, mz); int k = ((int)floor(a / (2 * M_PI / IMP_N) + 0.5) % IMP_N + IMP_N) % IMP_N;
    double hw = I->hs * fabs(s[0]), ht = 2 * I->hs * fabs(s[1]), yb = P[1] + I->y0 * s[1], R[3] = {ez, 0, -ex};
    double d[3] = {P[0] - C3E[0], P[1] + ht / 2 - C3E[1], P[2] - C3E[2]}, z = dot3(d, C3F); if (z < NEAR3) return;
    double hpx = ht * C3f / z; int L = GLON ? 0 : hpx > 96 ? 0 : hpx > 48 ? 1 : 2;
    double nn[3] = {ex * 0.55, 0.83, ez * 0.55}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)); li = fmin(1.3, li / 0.78);
    SDL_Color col = {(Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li), (Uint8)al};
    double u0 = (k * IMP_C + 0.5) / (double)(IMP_C * IMP_N), u1 = ((k + 1) * IMP_C - 0.5) / (double)(IMP_C * IMP_N);
    if (al >= 255 && impGpu(I, P, hw, ht, yb, ex, ez, u0, u1, li)) return;   /* GPU 에 올려 둔 판 하나를 같은 그림끼리 한 번에 (CPU 투영 · 흘려 보내기 없음) */
    double p0[3] = {P[0] - R[0] * hw, yb, P[2] - R[2] * hw}, p1[3] = {P[0] + R[0] * hw, yb, P[2] + R[2] * hw}, p2[3] = {p1[0], yb + ht, p1[2]}, p3[3] = {p0[0], yb + ht, p0[2]};
    CV v0 = terCV(p0, u0, 0.995), v1 = terCV(p1, u1, 0.995), v2 = terCV(p2, u1, 0.005), v3 = terCV(p3, u0, 0.005);
    T3_SM = 0; T3_IMG = NULL; T3_FR = 2; T3_YMAX = (float)(yb + ht);
    triEmit(v0, v1, v2, col, I->tex[L], NULL); triEmit(v0, v2, v3, col, I->tex[L], NULL);
    T3_FR = 0;
}
static void terGrass(Terra *T, const int *LOD, int al) {
    if (!T->ng) return;
    /* 먼 풀: near (setGrassRange · 기본 50) 안은 빽빽하게 · 그 너머 range (GL 8 배 · 기본 그리기 3 배) 까지는 거리² 에 맞춰 포기를 줄이고 넓게 (땅을 덮는 정도는 그대로)
     *   빽빽한 반지름 r0 은 프레임 한도에 맞춰 저절로 줄어듦 (지난 프레임에 그릴 포기 수 → 다음 r0) */
    double gnr = T->grange > 0 ? T->grange : 50, range = gnr; if (OJE_RMODE && OJE_RDIST > 0) { range = fmin(range, OJE_RDIST); gnr = fmin(gnr, range); }
    /* 풀잎은 가까이 (setGrassRange 안) 만 그림 · 그 너머는 땅을 풀색으로 칠함 (terDraw C->gf) — 한도를 넘으면 r0 이 줄고 풀색도 따라 당겨짐 */
    /* 빽빽한 반지름은 지형 모두에 하나 (GK × 각 지형의 setGrassRange) — 지형마다 한도를 나누면 바이옴 경계를 넘을 때 몫이 뒤바뀌며 풀이 깜빡였음 */
    static long gFrame = -1; static double GK = 1, GQ = 1, gLast, gGenMs; static long gDemPrev, gDemCur; static int gBud;
    if (gFrame != TER_FRAME) { gFrame = TER_FRAME;
        double now = perf_now(), dt = gLast > 0 ? now - gLast : 16; gLast = now;   /* 풀 품질 0.15 ~ 1: 프레임이 느리면 (40ms 넘음) 한도를 줄이고 빠르면 (25ms 아래) 되돌림 */
        gGenMs = 0;   /* 풀 조각 만들기 · 올리기는 프레임마다 약 2 ms 까지 (새 조각이 한꺼번에 들어올 때 한 프레임이 길어지던 끊김) */
       if (dt > 40 && dt < 2000) GQ = fmax(0.15, GQ * 0.95); else if (dt < 25) GQ = fmin(1, GQ * 1.03);
       { static int gq1 = -1; if (gq1 < 0) gq1 = getenv("JDH_GQ1") != NULL; if (gq1) GQ = 1; }
        double b0 = (GLON ? 48000 : 3000) * GQ, tg = GK;   /* 넉넉한 사이 (한도의 0.6 ~ 1.1) 는 그대로 · 바뀔 때는 프레임마다 2 % 까지 (넘침이 크면 10 %) */
        if (gDemCur > 1.1 * b0) tg = fmax(0.04, GK * sqrt(0.95 * b0 / (double)gDemCur)); else if (gDemCur < 0.6 * b0) tg = fmin(1, GK * 1.1);
        GK = tg < GK ? fmax(tg, GK * (gDemCur > 2 * b0 ? 0.9 : 0.98)) : fmin(tg, GK * 1.02);
        gDemPrev = gDemCur; gDemCur = 0; gBud = (int)(b0 * (GLON ? 2 : 1.5)); }   /* GPU: 한도의 2 배까지는 그대로 그림 (안전 한도만) */
    (void)gDemPrev;
    double r0 = fmax(2, gnr * GK); range = r0; T->gr0 = r0; long demand = 0;
    for (int g = 0; g < 8; g++) {
        TerGrass *G = &T->G[g]; if (!(G->dens > 0) || G->tex) continue; int w, h; unsigned char *px = ter_grass_px(G, &w, &h); if (!px) continue;
        G->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
        if (G->tex) { unsigned char *bl = rgbBleed(px, w, h); SDL_UpdateTexture(G->tex, NULL, bl ? bl : px, w * 4); free(bl); SDL_SetTextureBlendMode(G->tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(G->tex, SDL_ScaleModeLinear); }
    }
    int NC = T->cnx * T->cnz; static int *ord; static double *od; static int capO; if (capO < NC) { capO = NC; ord = jb_realloc(ord, sizeof(int) * NC); od = jb_realloc(od, sizeof(double) * NC); }
    int no = 0;
    for (int k = 0; k < NC; k++) {
        if (!LOD[k]) continue; int cx = k % T->cnx, cz = k / T->cnx; TerChunk *C = &T->ch[k];
        int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
        double lo[3] = {T->lo[0] + ia * T->dx, T->lo[1] + C->ymin, T->lo[2] + ja * T->dz}, hi[3] = {T->lo[0] + (ia + cw) * T->dx, T->lo[1] + C->ymax + 2, T->lo[2] + (ja + chh) * T->dz}, cp[3];
        for (int a = 0; a < 3; a++) cp[a] = fmax(lo[a], fmin(hi[a], C3E[a]));
        double d = sqrt((cp[0] - C3E[0]) * (cp[0] - C3E[0]) + (cp[1] - C3E[1]) * (cp[1] - C3E[1]) + (cp[2] - C3E[2]) * (cp[2] - C3E[2])); if (d > range) continue;
        int at = no++; while (at > 0 && od[at - 1] > d) { od[at] = od[at - 1]; ord[at] = ord[at - 1]; at--; } od[at] = d; ord[at] = k;
    }
    int budget = gBud; double t = SDL_GetTicks() / 1000.0, wx = T->gwind[0], wz = T->gwind[1], wl = sqrt(wx * wx + wz * wz), wk = T->gwk;
    if (wl > 1e-9) { wx /= wl; wz /= wl; } else { wx = 1; wz = 0; }
    double hw = C3W / 2 / C3f, hh = C3H / 2 / C3f;
    int rtG = rtOK() && al == 255 && !getenv("JDH_NOGRT");   /* 풀잎을 GPU 에 올려 둠 (조각 · 풀 종류마다 한 번) · 바람 · 거리 줄임은 셰이더 — CPU 는 조각만 고름 */
    unsigned gkey = 0; if (rtG) { float kk[4] = {(float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2], (float)CAM3.amb}; gkey = 2166136261u; const unsigned char *kb = (const unsigned char *)kk; for (int q = 0; q < 16; q++) gkey = (gkey ^ kb[q]) * 16777619u; gkey = (gkey ^ (unsigned)T->gver * 7919u ^ (unsigned)T->gmod * 104729u ^ WO_GEN * 2246822519u) * 16777619u; }
    T3_SM = 0; T3_IMG = NULL; T3_GROUND = -1; T3_WS = 0; T3_RTR = 0; T3_FR = 2;   /* 풀잎 = 잘라내는 텍스쳐 (알파 0 / 1) — GL 에서 텍스쳐끼리 묶임 (풀 종류가 여럿이어도 그리기 호출이 늘지 않음) */
    for (int q = 0; q < no; q++) {
        int k = ord[q], cx = k % T->cnx, cz = k / T->cnx; TerChunk *C = &T->ch[k];
        if (!C->gr || C->gver != C->ver || C->ggen != T->gver || C->gfr < 0.999) {   /* 조각마다 한 번만 만듦 (거리에 따라 다시 만들던 것이 끊김의 원인) */
            if (gGenMs > GGEN_MS && q > 0) { if (!C->gr) continue; }   /* 이번 프레임 몫을 다 씀: 있던 것은 그대로 그리고 · 없는 것은 다음 프레임 (가까운 조각부터) */
            else { double fr = 1, sk0 = perf_now(); free(C->gr); C->gr = NULL; C->ngr = ter_grass_gen(T, cx, cz, &C->gr, fr); double el = perf_now() - sk0; SPK[1] += el; SPKN[1]++; gGenMs += el; C->gver = C->ver; C->ggen = T->gver; C->gfr = (float)fr; } }
        if (!C->ngr) continue;
        if (rtG) {
            unsigned key = (gkey ^ (unsigned)C->ver * 2654435761u) * 16777619u;
            if (C->grk != key && gGenMs > GGEN_MS && q > 0) { if (!C->grk) continue; }   /* 몫을 다 씀: 전에 올린 것을 그대로 (빛이 바뀐 경우 한두 프레임 늦게) */
            else if (C->grk != key) { double sk0 = perf_now(); static RV *GB; static int capG; if (capG < C->ngr * 12) { capG = C->ngr * 12 + 1024; GB = jb_realloc(GB, sizeof(RV) * capG); }
                for (int g = 0; g < 8; g++) {
                    TerGrass *G = &T->G[g]; int nv = 0; float hm = 0; if (!(G->dens > 0)) { if (C->grb[g]) rtDel(C->grb[g]); C->grb[g] = 0; C->grn[g] = 0; continue; }
                    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < C->ngr; i++) {
                        const float *o = C->gr + i * TER_GRF; if ((int)o[6] != g) continue;
                        double gm[3], gs; ter_grass_mod(T, G, (o[0] - T->lo[0]) / T->dx, (o[2] - T->lo[2]) / T->dz, gm, &gs); if (gs < 0.05) continue; double h = o[3] * fmin(gs, 4);
                        if (!pass) { if (h > hm) hm = (float)h; continue; }
                        int ii = (int)((o[0] - T->lo[0]) / T->dx + 0.5), jj = (int)((o[2] - T->lo[2]) / T->dz + 0.5); if (ii < 0) ii = 0; if (jj < 0) jj = 0; if (ii >= T->nx) ii = T->nx - 1; if (jj >= T->nz) jj = T->nz - 1;
                        const float *nn = T->n[(size_t)jj * T->nx + ii]; double nd[3] = {nn[0], nn[1], nn[2]}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nd, CAM3.light)); li = fmin(1.25, li * 1.05);
                        Uint8 cr = (Uint8)fmin(255, 255 * li * gm[0]), cg = (Uint8)fmin(255, 255 * li * gm[1]), cb = (Uint8)fmin(255, 255 * li * gm[2]);
                        Uint8 ph = (Uint8)fmin(255, fmax(0, o[7] / 6.2831853 * 255 + 0.5)), hq = (Uint8)fmin(255, h / fmax(hm, 1e-6) * 255 + 0.5); double hr = hq / 255.0 * hm, w2 = hr * 0.45;
                        double tx_ = o[9] * hr, tz_ = o[10] * hr, ty_ = hr * sqrt(fmax(0.2, 1 - o[9] * o[9] - o[10] * o[10]));   /* 벽 풀: 끝이 벽 바깥으로 */
                        for (int pl = 0; pl < 2; pl++) { double ux = pl ? -o[5] : o[4], uz = pl ? o[4] : o[5];
                            double P[4][3] = {{o[0] - ux * w2, o[1], o[2] - uz * w2}, {o[0] + ux * w2, o[1], o[2] + uz * w2}, {o[0] + tx_ + ux * w2, o[1] + ty_, o[2] + tz_ + uz * w2}, {o[0] + tx_ - ux * w2, o[1] + ty_, o[2] + tz_ - uz * w2}};
                            static const float UU[4][2] = {{0.02f, 0.99f}, {0.98f, 0.99f}, {0.98f, 0.01f}, {0.02f, 0.01f}}; static const int ID[6] = {0, 1, 2, 0, 2, 3};
                            for (int e = 0; e < 6; e++) { RV *v = &GB[nv++]; int c = ID[e]; v->x = WOF(P[c][0], 0); v->y = (float)P[c][1]; v->z = WOF(P[c][2], 2); v->l[0] = cr; v->l[1] = cg; v->l[2] = cb; v->l[3] = 255; v->u = UU[c][0]; v->v = UU[c][1]; v->g[0] = ph; v->g[1] = hq; v->g[2] = v->g[3] = 0; } }
                    }
                    if (nv) C->grb[g] = rtUp(C->grb[g], GB, nv); else if (C->grb[g]) { rtDel(C->grb[g]); C->grb[g] = 0; } C->grn[g] = nv; C->grh[g] = hm;
                }
                C->grk = key; gGenMs += perf_now() - sk0; }
            if (budget <= 0) { demand += C->ngr; continue; }
            double tt = fmod(t, 3600.0);
            for (int g = 0; g < 8; g++) { if (!C->grn[g] || !C->grb[g] || !T->G[g].tex) continue;
                if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
                RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = C->grb[g]; R->n = C->grn[g]; R->t = (SDL_Texture *)T->G[g].tex; R->md = 2; R->cut = 1;
                R->col[0] = R->col[1] = R->col[2] = R->col[3] = 1; R->S[0] = C->grh[g]; R->S[1] = (float)range; R->S[2] = (float)tt; R->P[0] = (float)wx; R->P[1] = (float)wz; R->P[2] = (float)wk; R->M[0] = R->M[4] = R->M[8] = 1; R->sky = 1; R->uv[1] = R->uv[3] = 1; }
            { int ia = cx * TER_CH, ja = cz * TER_CH; for (int q = 0; q < 8; q++) { double wq[3] = {T->lo[0] + (ia + (q & 1 ? TER_CH : 0)) * T->dx, T->lo[1] + (q & 2 ? C->ymax + 3 : C->ymin), T->lo[2] + (ja + (q & 4 ? TER_CH : 0)) * T->dz};
                double d[3] = {wq[0] - C3E[0], wq[1] - C3E[1], wq[2] - C3E[2]}, zf = dot3(d, C3F); if (zf > RZMAX) RZMAX = zf; { static double b0_[3]; if (q == 0) memcpy(b0_, wq, sizeof b0_); else if (q == 7) rzBox(b0_, wq); } } }
            budget -= C->ngr; demand += C->ngr; continue;
        }
        if (!GLON) {   /* 언덕 뒤에 숨은 조각 (가운데 꼭대기가 가려짐) */
            int ia = cx * TER_CH, ja = cz * TER_CH; double top[3] = {T->lo[0] + (ia + TER_CH / 2.0) * T->dx, T->lo[1] + C->ymax + 1, T->lo[2] + (ja + TER_CH / 2.0) * T->dz};
            if (ter_occluded(T, C3E, top)) continue;
        }
        for (int i = 0; i < C->ngr; i++) {
            const float *o = C->gr + i * TER_GRF; TerGrass *G = &T->G[(int)o[6]]; if (!(G->dens > 0)) continue;
            double b[3] = {o[0], o[1], o[2]}, e[3] = {b[0] - C3E[0], b[1] - C3E[1], b[2] - C3E[2]}, d = sqrt(dot3(e, e)); if (d > range) continue;
            double pk = 1;
            double h = o[3] * (d > 0.75 * range ? (range - d) / (0.25 * range) : 1); if (h < 0.02) continue;   /* 끝에서 낮아지며 사라짐 (그 자리는 풀색 땅) */
            double cz2 = dot3(e, C3F); if (cz2 < NEAR3 - h) continue;
            double cx2 = dot3(e, C3R), cy2 = dot3(e, C3U), mz = fmax(cz2, NEAR3); if (fabs(cx2) > mz * hw + h * 1.5 || cy2 > mz * hh + h * 1.5 || cy2 < -mz * hh - h * 1.5) continue;
            int ii = (int)((b[0] - T->lo[0]) / T->dx + 0.5), jj = (int)((b[2] - T->lo[2]) / T->dz + 0.5); if (ii < 0) ii = 0; if (jj < 0) jj = 0; if (ii >= T->nx) ii = T->nx - 1; if (jj >= T->nz) jj = T->nz - 1;
            double gm[3], gs; ter_grass_mod(T, G, (b[0] - T->lo[0]) / T->dx, (b[2] - T->lo[2]) / T->dz, gm, &gs); if (gs < 0.05) continue; h *= fmin(gs, 4);   /* setGrassColor · tintGrass · scaleGrass */
            const float *nn = T->n[(size_t)jj * T->nx + ii]; double nd[3] = {nn[0], nn[1], nn[2]}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nd, CAM3.light)); li = fmin(1.25, li * 1.05);
            SDL_Color col = {(Uint8)fmin(255, 255 * li * gm[0]), (Uint8)fmin(255, 255 * li * gm[1]), (Uint8)fmin(255, 255 * li * gm[2]), (Uint8)al};
            if (budget <= 0) { demand++; continue; }
            SDL_Texture *gtx = (SDL_Texture *)G->tex; double ua = 0.02, ub = 0.98;
            if (!GLON) {   /* 기본 그리기 밉맵: 화면에서 작은 포기는 줄인 풀잎 그림 (반짝임 · 자글거림 없게) */
                double spx = h * C3f / fmax(d, 1e-3); int L = spx < 5 ? 3 : spx < 12 ? 2 : spx < 28 ? 1 : 0;
                if (L) { if (!G->texL[L - 1]) { int pw, ph; unsigned char *px = ter_grass_px(G, &pw, &ph); if (px) { unsigned char *bl = rgbBleed(px, pw, ph); G->texL[L - 1] = pxTexLod(bl ? bl : px, pw, ph, L); free(bl); } } if (G->texL[L - 1]) gtx = (SDL_Texture *)G->texL[L - 1]; }
            }   /* 한도를 넘은 것은 세기만 (다음 프레임 r0) */
            double sway = wk * h * (0.6 * sin(t * 1.9 + o[7]) + 0.4 * sin(t * 3.1 + o[7] * 1.7)), w2 = h * 0.45 * fmin(4, 1 / sqrt(pk));   /* 줄인 만큼 넓게 (4 배까지) */
            double top[3] = {b[0] + wx * sway + o[9] * h, b[1] + h * sqrt(fmax(0.2, 1 - o[9] * o[9] - o[10] * o[10])), b[2] + wz * sway + o[10] * h};   /* 벽 풀: 끝이 벽 바깥으로 */
            int npl = d > r0 * 1.2 ? 1 : 2; double fx_ = -e[2], fz_ = e[0], fl_ = sqrt(fx_ * fx_ + fz_ * fz_) + 1e-9; fx_ /= fl_; fz_ /= fl_;   /* 먼 포기 = 눈을 향한 판 하나 (삼각형 반) · 가까우면 엇갈린 판 둘 */
            if (npl == 1) w2 *= 1.25;
            for (int pl = 0; pl < npl; pl++) {
                double ux = npl == 1 ? fx_ : pl ? -o[5] : o[4], uz = npl == 1 ? fz_ : pl ? o[4] : o[5];
                double p0[3] = {b[0] - ux * w2, b[1], b[2] - uz * w2}, p1[3] = {b[0] + ux * w2, b[1], b[2] + uz * w2}, p2[3] = {top[0] + ux * w2, top[1], top[2] + uz * w2}, p3[3] = {top[0] - ux * w2, top[1], top[2] - uz * w2};
                CV v0 = terCV(p0, ua, 0.99), v1 = terCV(p1, ub, 0.99), v2 = terCV(p2, ub, 0.01), v3 = terCV(p3, ua, 0.01);
                T3_YMAX = (float)top[1]; triEmit(v0, v1, v2, col, gtx, NULL); triEmit(v0, v2, v3, col, gtx, NULL);
            }
            budget--; demand++;
        }
    }
    T3_FR = 0; T->gdem = (double)demand; T->gfr = TER_FRAME; gDemCur += demand; gBud = budget;
}
/* 동굴 입구 칸: 지형 칸을 동굴 칸 크기의 반쯤으로 잘게 나누어 땅 겉 바로 아래가 파이지 않은 작은 삼각형만 그림 (지형과 같은 텍스쳐 · 빛) */
/* 동굴 입구 칸의 높이 · 법선 · 파임 값 기억 — cave_surf_val 을 매 프레임 칸마다 81 번 부르던 것 (숲 터널 근처 프레임에 최대 16 ms)
 *   열쇠 = 지형 · 칸 · 나눔 수 · 조각 ver · CAVE_VER · JDH_NOHOLECACHE=1 = 매번 셈 */
typedef struct { const Terra *T; int ii, jj, SS, cver, kver; float y[81], n[81][3], F[81]; } HoleC;
static HoleC *HCT[8192];
static HoleC *holeGet(Terra *T, int ii, int jj, int SS, int cver, double cs, int hole) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOHOLECACHE") != NULL;
    unsigned h = ((unsigned)(uintptr_t)T * 2654435761u ^ (unsigned)ii * 73856093u ^ (unsigned)jj * 19349663u) & 8191; HoleC *c = HCT[h];
    if (!off && c && c->T == T && c->ii == ii && c->jj == jj && c->SS == SS && c->cver == cver && c->kver == CAVE_VER) return c;
    if (!c) c = HCT[h] = jb_calloc(sizeof(HoleC));
    c->T = T; c->ii = ii; c->jj = jj; c->SS = SS; c->cver = cver; c->kver = CAVE_VER;
    for (int b = 0; b <= SS; b++) for (int a = 0; a <= SS; a++) { double fi = ii + (double)a / SS, fj = jj + (double)b / SS, x = T->lo[0] + fi * T->dx, z = T->lo[2] + fj * T->dz, y = 0, nn[3] = {0, 1, 0};
        ter_at(T, x, z, &y, nn); int k = b * 9 + a; c->y[k] = (float)y; for (int q = 0; q < 3; q++) c->n[k][q] = (float)nn[q]; c->F[k] = (float)(hole ? cave_surf_val(T, x, z) - 0.35 * cs : -1); }
    return c;
}
static void terHoleBlock(Terra *T, int ia, int ja, int cw, int chh, double tr, int i0, int j0, int i1, int j1, SDL_Color col, SDL_Texture *tex, int nLO, Obj **LO) {
    double cs = cave_min_cs(T); int S = cs > 0 ? (int)ceil(fmax(T->dx, T->dz) / (cs * 0.5)) : 1; if (S < 1) S = 1; if (S > 8) S = 8;
    for (int jj = j0; jj < j1; jj++) for (int ii = i0; ii < i1; ii++) {
        int hole = T->hole[(size_t)jj * (T->nx - 1) + ii];
        int SS = hole ? S : 1; int cver = T->ch[(jj / TER_CH) * T->cnx + ii / TER_CH].ver; const HoleC *hc = holeGet(T, ii, jj, SS, cver, cs, hole);
        CV V[9][9]; double W[9][9][3], F[9][9];
        for (int b = 0; b <= SS; b++) for (int a = 0; a <= SS; a++) {
            double fi = ii + (double)a / SS, fj = jj + (double)b / SS, x = T->lo[0] + fi * T->dx, z = T->lo[2] + fj * T->dz; int k_ = b * 9 + a; double y = hc->y[k_], nn[3] = {hc->n[k_][0], hc->n[k_][1], hc->n[k_][2]};
            F[b][a] = hc->F[k_];   /* 조금 덜 잘라 입구 가장자리를 지형이 살짝 덮음 (동굴 천장 끝과 틈이 안 보이게) */ double *w = W[b][a]; w[0] = x; w[1] = y; w[2] = z; CV *v = &V[b][a]; memset(v, 0, sizeof *v);
            double d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]}; v->c[0] = dot3(d, C3R); v->c[1] = dot3(d, C3U); v->c[2] = dot3(d, C3F);
            v->u = (0.5 + (fi - ia) / cw * (tr - 1)) / tr; v->v = (0.5 + (fj - ja) / chh * (tr - 1)) / tr;
            double li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)), l3[3] = {li, li, li};
            for (int L = 0; L < nLO; L++) { Obj *lo = LO[L]; double e[3] = {lo->pos[0] - w[0], lo->pos[1] - w[1], lo->m3->z - w[2]}, ee = dot3(e, e), el = sqrt(ee);
                double f = el < 1e-9 ? 1 : fmax(0, dot3(nn, e) / el); f *= lo->m3->lightK / (1 + ee / 16); for (int q = 0; q < 3; q++) l3[q] += f * lo->m3->lightC[q]; }
            if (nOLV) { float tv[OPX_MAX]; if (OPX_RT) opxVisPt(w, nn, tv); opxAdd(w, nn, OPX_RT ? tv : NULL, l3); }
            for (int q = 0; q < 3; q++) v->l[q] = (float)l3[q];
        }
        for (int b = 0; b < SS; b++) for (int a = 0; a < SS; a++) {
            int tri[2][3][2] = {{{a, b}, {a, b + 1}, {a + 1, b}}, {{a + 1, b}, {a, b + 1}, {a + 1, b + 1}}};
            for (int t = 0; t < 2; t++) {
                const double *A_ = W[tri[t][0][1]][tri[t][0][0]], *B_ = W[tri[t][1][1]][tri[t][1][0]], *C_ = W[tri[t][2][1]][tri[t][2][0]];
                double e1[3] = {B_[0] - A_[0], B_[1] - A_[1], B_[2] - A_[2]}, e2[3] = {C_[0] - A_[0], C_[1] - A_[1], C_[2] - A_[2]}, nn[3], toE[3] = {C3E[0] - A_[0], C3E[1] - A_[1], C3E[2] - A_[2]};
                cross3(e1, e2, nn); if (dot3(nn, toE) <= 0) continue;
                T3_YMAX = (float)fmax(A_[1], fmax(B_[1], C_[1]));
                CV P[3]; double f[3]; for (int e = 0; e < 3; e++) { P[e] = V[tri[t][e][1]][tri[t][e][0]]; f[e] = F[tri[t][e][1]][tri[t][e][0]]; }
                if (f[0] <= 0 && f[1] <= 0 && f[2] <= 0) { triEmit(P[0], P[1], P[2], col, tex, NULL); continue; }
                if (f[0] > 0 && f[1] > 0 && f[2] > 0) continue;
                CV O[4]; int no = 0;   /* 파인 곳 (f > 0) 을 잘라냄 — 경계 = f 가 0 인 선 (변 위에서 선형) */
                for (int e = 0; e < 3; e++) { int g = (e + 1) % 3; if (f[e] <= 0) O[no++] = P[e]; if ((f[e] <= 0) != (f[g] <= 0)) O[no++] = cvLerp(&P[e], &P[g], f[e] / (f[e] - f[g])); }
                for (int e = 1; e + 1 < no; e++) triEmit(O[0], O[e], O[e + 1], col, tex, NULL);
            }
        }
    }
}
/* 조각 꼭짓점 (붙박이 GPU 버퍼용) — 칸 · 치마 · uv (u0 + us × 조각 안 uv · 먼 조각 묶음은 이어 붙인 그림의 칸) */
static int terMesh(Terra *T, TerChunk *C, int ia, int ja, int cw, int chh, int step, const int *nsE, double tr, double gNear, RV *RG, RV *RB, float u0, float v0, float us) {
        int I[TER_CH + 2], J[TER_CH + 2], ni = 0, nj = 0;
        for (int i = 0; i < cw; i += step) I[ni++] = i; I[ni++] = cw;
        for (int j = 0; j < chh; j += step) J[nj++] = j; J[nj++] = chh;
                for (int b = 0; b < nj; b++) for (int a = 0; a < ni; a++) {
                    int i = ia + I[a], j = ja + J[b]; size_t q = (size_t)j * T->nx + i; RV *r = &RG[b * ni + a];
                    r->x = WOF(T->lo[0] + i * T->dx, 0); r->y = (float)(T->lo[1] + T->h[q]); r->z = WOF(T->lo[2] + j * T->dz, 2);
                    r->u = u0 + us * (float)((0.5 + (double)I[a] / cw * (tr - 1)) / tr); r->v = v0 + us * (float)((0.5 + (double)J[b] / chh * (tr - 1)) / tr);
                    double nn[3] = {T->n[q][0], T->n[q][1], T->n[q][2]}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)); Uint8 lb = (Uint8)(fmin(1, li) * 255 + 0.5);
                    r->l[0] = r->l[1] = r->l[2] = lb; r->l[3] = 255;
                    if (gNear > 0) { const unsigned char *g4 = C->gf + ((size_t)J[b] * (cw + 1) + I[a]) * 4; memcpy(r->g, g4, 4); } else memset(r->g, 0, 4);
                }
                int nv = 0;
                int hc = T->hole && T->hch && T->hch[(ja / TER_CH) * T->cnx + ia / TER_CH];   /* 동굴 입구 칸은 빼고 (그 칸은 매 프레임 따로 잘라 그림) */
                for (int b = 0; b + 1 < nj; b++) for (int a = 0; a + 1 < ni; a++) { int v00 = b * ni + a, v10 = v00 + 1, v01 = v00 + ni, v11 = v01 + 1;
                    if (hc) { int hit = 0; for (int jj = ja + J[b]; jj < ja + J[b + 1] && !hit; jj++) for (int ii = ia + I[a]; ii < ia + I[a + 1] && !hit; ii++) hit = T->hole[(size_t)jj * (T->nx - 1) + ii]; if (hit) continue; }
                    RB[nv++] = RG[v00]; RB[nv++] = RG[v01]; RB[nv++] = RG[v10]; RB[nv++] = RG[v10]; RB[nv++] = RG[v01]; RB[nv++] = RG[v11]; }
                for (int side = 0; side < 4; side++) {   /* 치마 (원래 길과 같은 깊이) — 이웃이 안 보이면 내 걸음으로 */
                    int ns = nsE[side]; if (!ns) continue;
                    int alongX = side >= 2, fixed = side == 0 ? ia : side == 1 ? ia + cw : side == 2 ? ja : ja + chh, a0 = alongX ? ia : ja, a1 = alongX ? ia + cw : ja + chh;
                    float sk = (float)(terEdgeDev(T, fixed, a0, a1, step, alongX) + terEdgeDev(T, fixed, a0, a1, ns, alongX) + 0.002 * (1 + T->ext[1]));
                    int cnt = alongX ? ni : nj;
                    for (int e = 0; e + 1 < cnt; e++) {
                        int p0 = alongX ? (side == 2 ? 0 : (nj - 1) * ni) + e : e * ni + (side == 0 ? 0 : ni - 1), p1 = alongX ? p0 + 1 : p0 + ni;
                        RV t0 = RG[p0], t1 = RG[p1], b0 = t0, b1 = t1; b0.y -= sk; b1.y -= sk;
                        RB[nv++] = t0; RB[nv++] = b0; RB[nv++] = t1; RB[nv++] = t1; RB[nv++] = b0; RB[nv++] = b1;
                    }
                }
        return nv;
}
static void terDraw(Terra *T, Obj *o, int nLO, Obj **LO) {
    if (o->off) return;
    { double q0 = perf_now(); ter_bake_resume(); ter_bake_prep(T);
    { static long bkF = -1; static double bkT; if (bkF != TER_FRAME) { double nw = perf_now(), fr = bkT ? nw - bkT : 16; bkT = nw; bkF = TER_FRAME; (void)fr; ter_bake_step(GLON ? 4 : 3); } } TT[1] += perf_now() - q0; }   /* HTML: 스레드 없이 프레임마다 정해진 시간만 굽기 (EXE 는 빈 함수) */   /* 뒤 스레드 굽기: 지형 명령 뒤 멈춘 것을 풀고 · 그림 읽기는 본 스레드에서 */
    T3_WS = 0; T3_RTR = 0; T3_FR = 1; T3_GROUND = GLON ? -1 : -3;   /* 기본 그리기: 지형 층 (-3) = 그 아래의 바닥 (물 평면 등) 다음 · 같은 높이의 물체 전 */ T3_IMG = NULL; T3_ND = 0;
    int al = o->alpha >= 0 ? o->alpha : 255, textured = 0; for (int k = 0; k < 8; k++) if (T->L[k].img) textured = 1;
    int r0, g0, b0; hexRGB(T->color, &r0, &g0, &b0);
    double target = GLON ? 6 : 12, cell = fmin(T->dx, T->dz);
    int NC = T->cnx * T->cnz; static int *LOD; static int capL; if (capL < NC) { capL = NC; LOD = jb_realloc(LOD, sizeof(int) * NC); }
    for (int cz = 0; cz < T->cnz; cz++) for (int cx = 0; cx < T->cnx; cx++) {   /* 1: 보이는 조각 · 걸음 */
        int k = cz * T->cnx + cx; TerChunk *C = &T->ch[k]; LOD[k] = 0;
        int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
        double lo[3] = {T->lo[0] + ia * T->dx, T->lo[1] + C->ymin, T->lo[2] + ja * T->dz}, hi[3] = {T->lo[0] + (ia + cw) * T->dx, T->lo[1] + C->ymax, T->lo[2] + (ja + chh) * T->dz};
        int outN = 1, outP[4] = {1, 1, 1, 1};
        for (int q = 0; q < 8; q++) {
            double w[3] = {q & 1 ? hi[0] : lo[0], q & 2 ? hi[1] : lo[1], q & 4 ? hi[2] : lo[2]}, d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]}, cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)};
            if (cc[2] >= NEAR3) outN = 0; for (int p = 0; p < 4; p++) if (frPlane(p, cc) >= 0) outP[p] = 0;
        }
        double cp[3]; for (int a = 0; a < 3; a++) cp[a] = fmax(lo[a], fmin(hi[a], C3E[a]));
        double dd = sqrt((cp[0] - C3E[0]) * (cp[0] - C3E[0]) + (cp[1] - C3E[1]) * (cp[1] - C3E[1]) + (cp[2] - C3E[2]) * (cp[2] - C3E[2]));
        if (OJE_RMODE && OJE_RDIST > 0 && dd > OJE_RDIST) continue;
        if (OJE_EXR > 0 && dd > 2 * OJE_EXR) continue;
        C->nearF = (int)TER_FRAME;   /* 거리 안 = 시야 밖이어도 텍스쳐 · 메쉬 · 풀을 버리지 않음 (돌아보면 다시 굽고 올리던 것) */
        if (outN || outP[0] || outP[1] || outP[2] || outP[3]) continue;
        double pxs = cell * C3f / fmax(dd, cell * 0.5); int step = 1; while (step < TER_CH && step * pxs < target) step *= 2;
        LOD[k] = step;
    }
    double gNear = 0; if (T->ng) { gNear = T->grange > 0 ? T->grange : 50; if (T->gr0 > 0) gNear = fmin(gNear, T->gr0); }
    static CV *VB; static double (*WP)[3]; static int capV; int MV = (TER_CH + 1) * (TER_CH + 1); if (capV < MV) { capV = MV; VB = jb_realloc(VB, sizeof(CV) * MV); WP = jb_realloc(WP, sizeof(double) * 3 * MV); }
    int rtOn = rtOK() && !nLO && !OLVX && al == 255; static RV *RG, *RB; static int capRB; TDet *TDD = rtOn && textured ? tdPrep(T) : NULL;
    if (rtOn && !RG) { RG = jb_alloc(sizeof(RV) * MV); capRB = TER_CH * TER_CH * 6 + 4 * (TER_CH + 1) * 6 + 64; RB = jb_alloc(sizeof(RV) * capRB); }
    /* 먼 조각 묶음: 4 × 4 조각이 모두 보이고 · 멀어서 그림이 작으면 (≤ 64) 그림 16 장을 한 장으로 이어 붙이고 꼭짓점도 버퍼 하나로 → 그리기 호출 1 번
     *   (조각마다 그리던 먼 땅이 호출 수백 번이던 것) · 이어 붙인 그림은 이웃 조각이 실제로도 이웃이라 이음매 없음 · JDH_NOFARB=1 이면 끔 */
    static unsigned char *MRG; static int capM, *FBX, nFBX; if (capM < NC) { capM = NC; MRG = jb_realloc(MRG, NC); FBX = jb_realloc(FBX, sizeof(int) * NC); } memset(MRG, 0, NC); nFBX = 0;
    { static int noFB = -1; if (noFB < 0) noFB = getenv("JDH_NOFARB") != NULL;
      if (rtOn && textured && !noFB) {
        int nbx = (T->cnx + FB_N - 1) / FB_N, nbz = (T->cnz + FB_N - 1) / FB_N;
        if (!T->fb || T->nfb != nbx * nbz) { if (T->fb) rd_ter_fb_free(T); T->nfb = nbx * nbz; T->fb = jb_calloc(sizeof(FarB) * T->nfb); }
        static RV *FBV; static int capFBV; int need = FB_N * FB_N * (TER_CH * TER_CH * 6 + 4 * (TER_CH + 1) * 6 + 64); if (capFBV < need) { capFBV = need; FBV = jb_realloc(FBV, sizeof(RV) * capFBV); }
        for (int bz = 0; bz < nbz; bz++) for (int bx = 0; bx < nbx; bx++) {
            int ok = 1, sr = 0, n = 0, vis = 0; int FBL[FB_N * FB_N][2], nFBL = 0;
            for (int z = bz * FB_N; z < bz * FB_N + FB_N; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N; x++) if (x < T->cnx && z < T->cnz && LOD[z * T->cnx + x]) vis++;
            if (!vis) continue;
            for (int z = bz * FB_N; z < bz * FB_N + FB_N && ok; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N && ok; x++) {
                if (x >= T->cnx || z >= T->cnz) continue; int k = z * T->cnx + x; TerChunk *C = &T->ch[k]; n++;
                if (T->hole && T->hch && T->hch[k]) { ok = 0; FBR[0]++; break; }
                if (!LOD[k]) {   /* 화면 밖 조각도 묶음에 넣음 (먼 곳 · 꼭짓점 적음) — 걸음은 거리로 · 그리기 범위 밖이면 묶지 않음 */
                    int ia_ = x * TER_CH, ja_ = z * TER_CH; double lo_[3] = {T->lo[0] + ia_ * T->dx, T->lo[1] + C->ymin, T->lo[2] + ja_ * T->dz}, hi_[3] = {T->lo[0] + (ia_ + TER_CH) * T->dx, T->lo[1] + C->ymax, T->lo[2] + (ja_ + TER_CH) * T->dz}, cp_[3];
                    for (int a = 0; a < 3; a++) cp_[a] = fmax(lo_[a], fmin(hi_[a], C3E[a])); double d_ = sqrt((cp_[0] - C3E[0]) * (cp_[0] - C3E[0]) + (cp_[1] - C3E[1]) * (cp_[1] - C3E[1]) + (cp_[2] - C3E[2]) * (cp_[2] - C3E[2]));
                    if ((OJE_RMODE && OJE_RDIST > 0 && d_ > OJE_RDIST) || (OJE_EXR > 0 && d_ > 2 * OJE_EXR)) { ok = 0; FBR[0]++; break; }
                    double pxs_ = cell * C3f / fmax(d_, cell * 0.5); int st_ = 1; while (st_ < TER_CH && st_ * pxs_ < target) st_ *= 2; FBL[nFBL][0] = k; FBL[nFBL][1] = st_; nFBL++; }
                int ia = x * TER_CH, ja = z * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
                double ccx = T->lo[0] + (ia + cw / 2.0) * T->dx, ccz = T->lo[2] + (ja + chh / 2.0) * T->dz, ccy = T->lo[1] + (C->ymin + C->ymax) / 2;
                double dd = sqrt((ccx - C3E[0]) * (ccx - C3E[0]) + (ccy - C3E[1]) * (ccy - C3E[1]) + (ccz - C3E[2]) * (ccz - C3E[2]));
                double want = fmax(cw * T->dx, chh * T->dz) * C3f / fmax(dd, 1e-3) * (GLON ? terResK() : 0.6); int res = 16; while (res < 2048 && res < want) res *= 2;
                if (res > FB_RES) { ok = 0; FBR[1]++; break; }
                { double q0 = perf_now(); terTex(T, C, x, z, res); TT[5] += perf_now() - q0; }   /* 굽기 요청 · 다 된 그림 올리기는 그대로 */
                if (!C->tex || !C->spx || C->sres != (C->bres < FB_RES ? C->bres : FB_RES) || C->otex) { ok = 0; FBR[2 + (!C->tex ? 0 : C->bver != C->ver ? 1 : !C->spx ? 2 : C->otex ? 4 : 3)]++; break; }
                sr = FB_RES;
            }
            if (!ok || n < 2) continue;
            for (int q = 0; q < nFBL; q++) { LOD[FBL[q][0]] = FBL[q][1]; FBX[nFBX++] = FBL[q][0]; }   /* 화면 밖 조각 걸음 (그리고 나서 0 으로 되돌림 · 풀은 안 만듦) */
            FarB *F = &((FarB *)T->fb)[bz * nbx + bx]; F->seen = TER_FRAME;
            unsigned key = 2166136261u, tkey = 2166136261u;
            #define FKH(h, x) h = (h ^ (unsigned)(x)) * 16777619u
            { float lf[4] = {(float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2], (float)CAM3.amb}; for (int q = 0; q < 4; q++) { unsigned u; memcpy(&u, &lf[q], 4); FKH(key, u); } }
            FKH(key, gNear > 0); FKH(key, WO_GEN); FKH(key, sr); FKH(tkey, sr);
            for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) {
                int k = z * T->cnx + x; TerChunk *C = &T->ch[k]; FKH(key, k); FKH(key, LOD[k]); FKH(key, C->ver); FKH(key, gNear > 0 ? C->gfgen + 1 : 0); FKH(tkey, k); FKH(tkey, C->bver);
                for (int side = 0; side < 4; side++) { int nx_ = x + (side == 0 ? -1 : side == 1 ? 1 : 0), nz_ = z + (side == 2 ? -1 : side == 3 ? 1 : 0);
                    FKH(key, nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz ? 0 : LOD[nz_ * T->cnx + nx_] ? LOD[nz_ * T->cnx + nx_] : LOD[k]); } }
            if (!F->tex || F->tkey != tkey) {   /* 그림 이어 붙이기 (FB_N × sr) */
                int W_ = FB_N * sr; static unsigned char *AP; static int capAP; if (capAP < W_ * W_ * 4) { capAP = W_ * W_ * 4; AP = jb_realloc(AP, capAP); } memset(AP, 0, (size_t)W_ * W_ * 4);
                for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) { TerChunk *C = &T->ch[z * T->cnx + x]; int cs = C->sres;
                    if (cs == sr) { for (int r = 0; r < sr; r++) memcpy(AP + ((size_t)((z - bz * FB_N) * sr + r) * W_ + (x - bx * FB_N) * sr) * 4, C->spx + (size_t)r * sr * 4, (size_t)sr * 4); continue; }
                    for (int r = 0; r < sr; r++) for (int c = 0; c < sr; c++) {   /* 작은 그림 (아주 먼 조각) 은 이중 선형으로 키움 */
                        double fu = (c + 0.5) * cs / sr - 0.5, fv = (r + 0.5) * cs / sr - 0.5; int u0 = (int)floor(fu), v0 = (int)floor(fv); double au = fu - u0, av = fv - v0;
                        int u1 = u0 + 1, v1 = v0 + 1; if (u0 < 0) u0 = 0; if (v0 < 0) v0 = 0; if (u1 > cs - 1) u1 = cs - 1; if (v1 > cs - 1) v1 = cs - 1;
                        const unsigned char *p00 = C->spx + ((size_t)v0 * cs + u0) * 4, *p10 = C->spx + ((size_t)v0 * cs + u1) * 4, *p01 = C->spx + ((size_t)v1 * cs + u0) * 4, *p11 = C->spx + ((size_t)v1 * cs + u1) * 4;
                        unsigned char *d = AP + ((size_t)((z - bz * FB_N) * sr + r) * W_ + (x - bx * FB_N) * sr + c) * 4;
                        for (int e = 0; e < 4; e++) d[e] = (unsigned char)((p00[e] * (1 - au) + p10[e] * au) * (1 - av) + (p01[e] * (1 - au) + p11[e] * au) * av + 0.5); } }
                if (!F->tex || F->tres != W_) { if (F->tex) SDL_DestroyTexture(F->tex); F->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W_, W_); F->tres = W_;
                    if (F->tex) { SDL_SetTextureBlendMode(F->tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(F->tex, SDL_ScaleModeLinear); } }
                if (F->tex) { SDL_UpdateTexture(F->tex, NULL, AP, W_ * 4); MIP_DIRTY(F->tex); FLC[0] += (long)W_ * W_ * 4; } F->tkey = tkey; }
            if (!F->tex) continue;
            if (!F->rb || F->key != key) {
                int nv = 0;
                for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) {
                    int k = z * T->cnx + x; TerChunk *C = &T->ch[k];
                    int ia = x * TER_CH, ja = z * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
                    if (gNear > 0 && (!C->gf || C->gfver != C->ver || C->gfgen != T->gver)) { C->gf = jb_realloc(C->gf, (size_t)(cw + 1) * (chh + 1) * 4); ter_grass_far(T, x, z, C->gf); C->gfver = C->ver; C->gfgen = T->gver; }
                    int nsE[4]; for (int side = 0; side < 4; side++) { int nx_ = x + (side == 0 ? -1 : side == 1 ? 1 : 0), nz_ = z + (side == 2 ? -1 : side == 3 ? 1 : 0);
                        nsE[side] = nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz ? 0 : (LOD[nz_ * T->cnx + nx_] ? LOD[nz_ * T->cnx + nx_] : LOD[k]); }
                    nv += terMesh(T, C, ia, ja, cw, chh, LOD[k], nsE, sr, gNear, RG, FBV + nv, (float)(x - bx * FB_N) / FB_N, (float)(z - bz * FB_N) / FB_N, 1.0f / FB_N);
                }
                F->rb = rtUp(F->rb, FBV, nv); F->rbn = nv; F->key = key;
            }
            for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) { int k = z * T->cnx + x; MRG[k] = 1; T->ch[k].seen = (int)TER_FRAME;
                int ia = x * TER_CH, ja = z * TER_CH; TerChunk *C = &T->ch[k];
                for (int q = 0; q < 8; q++) { double wq[3] = {T->lo[0] + (ia + (q & 1 ? TER_CH : 0)) * T->dx, T->lo[1] + (q & 2 ? C->ymax : C->ymin), T->lo[2] + (ja + (q & 4 ? TER_CH : 0)) * T->dz};
                    double d[3] = {wq[0] - C3E[0], wq[1] - C3E[1], wq[2] - C3E[2]}, zf = dot3(d, C3F); if (zf > RZMAX) RZMAX = zf; { static double b0_[3]; if (q == 0) memcpy(b0_, wq, sizeof b0_); else if (q == 7) rzBox(b0_, wq); } } }
            if (F->rb && F->rbn) {
                if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
                RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = F->rb; R->n = F->rbn; R->t = F->tex; R->gn = (float)gNear; R->col[0] = R->col[1] = R->col[2] = R->col[3] = 1; R3_FB++;
            }
            #undef FKH
        }
        for (int q = 0; q < T->nfb; q++) { FarB *F = &((FarB *)T->fb)[q]; if ((F->rb || F->tex) && TER_FRAME - F->seen > 3000) { if (F->rb) rtDel(F->rb); if (F->tex) SDL_DestroyTexture(F->tex); memset(F, 0, sizeof *F); } }
      } }
    for (int cz = 0; cz < T->cnz; cz++) for (int cx = 0; cx < T->cnx; cx++) {   /* 2: 넣기 */
        int k = cz * T->cnx + cx, step = LOD[k]; if (!step || MRG[k]) continue; TerChunk *C = &T->ch[k];
        int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
        int I[TER_CH + 2], J[TER_CH + 2], ni = 0, nj = 0;
        for (int i = 0; i < cw; i += step) I[ni++] = i; I[ni++] = cw;
        for (int j = 0; j < chh; j += step) J[nj++] = j; J[nj++] = chh;
        SDL_Texture *tex = NULL;
        if (textured) {
            double ccx = T->lo[0] + (ia + cw / 2.0) * T->dx, ccz = T->lo[2] + (ja + chh / 2.0) * T->dz, ccy = T->lo[1] + (C->ymin + C->ymax) / 2;
            double dd = sqrt((ccx - C3E[0]) * (ccx - C3E[0]) + (ccy - C3E[1]) * (ccy - C3E[1]) + (ccz - C3E[2]) * (ccz - C3E[2]));
            double want = fmax(cw * T->dx, chh * T->dz) * C3f / fmax(dd, 1e-3) * (GLON ? terResK() : 0.6); int res = 16, rmax = GLON ? 2048 : 1024; while (res < rmax && res < want) res *= 2;   /* 가까운 조각은 크게 (구조물 옆 땅도 흐리지 않게) */
            if (OJE_EXR > 0 && dd - 0.75 * fmax(cw * T->dx, chh * T->dz) > OJE_EXR && res > 128) res = 128;   /* 안개 속 (setExRender 너머) 조각은 128 까지만 — 다음 군계를 미리 크게 굽느라 (HTML 은 그리는 스레드에서) 느려지던 것 */
            { double q0 = perf_now(); tex = terTex(T, C, cx, cz, res); TT[2] += perf_now() - q0; }
        }
        double tr = tex && C->bres > 1 ? C->bres : 2;
        if (gNear > 0 && (!C->gf || C->gfver != C->ver || C->gfgen != T->gver)) { C->gf = jb_realloc(C->gf, (size_t)(cw + 1) * (chh + 1) * 4); { double sk0 = perf_now(); ter_grass_far(T, cx, cz, C->gf); SPK[2] += perf_now() - sk0; SPKN[2]++; } C->gfver = C->ver; C->gfgen = T->gver; }
        int hcR = T->hole && T->hch && T->hch[k];
        if (rtOn) {   /* 붙박이: 걸음 · 이웃 걸음 (치마) · 데이터 · 풀 · 텍스쳐 해상도 · 햇빛이 같으면 GPU 버퍼 그대로 */
            int nsE[4]; unsigned key = 2166136261u;
            #define RKH(x) key = (key ^ (unsigned)(x)) * 16777619u
            for (int side = 0; side < 4; side++) { int nx_ = cx + (side == 0 ? -1 : side == 1 ? 1 : 0), nz_ = cz + (side == 2 ? -1 : side == 3 ? 1 : 0);
                nsE[side] = nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz ? 0 : (LOD[nz_ * T->cnx + nx_] ? LOD[nz_ * T->cnx + nx_] : step); RKH(nsE[side]); }
            RKH(step); RKH(WO_GEN); RKH(C->ver); RKH(gNear > 0 ? C->gfgen + 1 : 0); RKH((int)tr); RKH(tex != NULL); RKH(hcR ? T->hch[k] : 0);
            { float lf[4] = {(float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2], (float)CAM3.amb}; for (int q = 0; q < 4; q++) { unsigned u; memcpy(&u, &lf[q], 4); RKH(u); } }
            #undef RKH
            C->seen = (int)TER_FRAME;
            static int rbThr = -1; if (rbThr < 0) rbThr = getenv("JDH_NOMESHTHR") == NULL;   /* 깎는 중인 조각 (ver 가 매 프레임 바뀜): 같은 걸음이면 메쉬 다시 올림은 80 ms 에 한 번 (매 프레임 수 MB 씩 버퍼를 다시 올려 GPU 가 밀리던 것) */
            int rbSkip = rbThr && C->rb && C->rbk != key && C->rbs == step * 8192 + (int)tr + (tex != NULL) * 4096 && perf_now() - C->rbT < 80;
            if (!C->rb || (C->rbk != key && !rbSkip)) { double q0 = perf_now(); C->rbs = step * 8192 + (int)tr + (tex != NULL) * 4096; C->rbT = q0;
                int nv = terMesh(T, C, ia, ja, cw, chh, step, nsE, tr, gNear, RG, RB, 0, 0, 1);
                C->rb = rtUp(C->rb, RB, nv); C->rbn = nv; C->rbk = key; TT[3] += perf_now() - q0;
            }
            if (C->rb && C->rbn) {
                double fk = 1; if (C->otex && tex) { fk = (perf_now() - C->fade0) / TER_FADE; if (fk >= 1 || fk < 0) { texPut((SDL_Texture *)C->otex); C->otex = NULL; fk = 1; } }
                if (C->otex && tex) {   /* 옛 그림을 먼저 (불투명) → 새 그림을 fk 만큼 겹쳐 (깊이 같음 · LEQUAL) */
                    if (nRIT + 2 > capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
                    RItem *O = &RIT[nRIT++]; memset(O, 0, sizeof *O); O->buf = C->rb; O->n = C->rbn; O->t = (SDL_Texture *)C->otex; O->gn = (float)gNear; O->col[0] = O->col[1] = O->col[2] = O->col[3] = 1;
                }
                if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
                RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = C->rb; R->n = C->rbn; R->t = tex; R->gn = (float)gNear;
                { double hx = cw * T->dx / 2, hy = (C->ymax - C->ymin) / 2 + 1, hz = chh * T->dz / 2; R->P[0] = WOF(T->lo[0] + ia * T->dx + hx, 0); R->P[1] = (float)(T->lo[1] + (C->ymax + C->ymin) / 2); R->P[2] = WOF(T->lo[2] + ja * T->dz + hz, 2); R->br = (float)sqrt(hx * hx + hy * hy + hz * hz); }   /* 둘레 구 (그림자 지도에서 거름) */
                if (tex && TDD && TDD->cv[k] == C->ver) {   /* 가까운 조각만 직접 칠하기 (몫 그림이 올라간 뒤) */
                    double x0 = T->lo[0] + ia * T->dx, x1 = x0 + cw * T->dx, z0 = T->lo[2] + ja * T->dz, z1 = z0 + chh * T->dz, ex = C3E[0] < x0 ? x0 - C3E[0] : C3E[0] > x1 ? C3E[0] - x1 : 0, ez = C3E[2] < z0 ? z0 - C3E[2] : C3E[2] > z1 ? C3E[2] - z1 : 0;
                    if (ex * ex + ez * ez < TD_R * TD_R) { R->td = TDD; R->tdb = (float)((tr - 1) / fmax(cw * T->dx, 1e-6)); } }
                if (tex) { R->col[0] = R->col[1] = R->col[2] = 1; } else { R->col[0] = r0 / 255.0f; R->col[1] = g0 / 255.0f; R->col[2] = b0 / 255.0f; } R->col[3] = (float)fmax(0.004, fmin(1, fk));
                for (int q = 0; q < 8; q++) { double wq[3] = {T->lo[0] + (ia + (q & 1 ? cw : 0)) * T->dx, T->lo[1] + (q & 2 ? C->ymax : C->ymin), T->lo[2] + (ja + (q & 4 ? chh : 0)) * T->dz};
                    double d[3] = {wq[0] - C3E[0], wq[1] - C3E[1], wq[2] - C3E[2]}, zf = dot3(d, C3F); if (zf > RZMAX) RZMAX = zf; { static double b0_[3]; if (q == 0) memcpy(b0_, wq, sizeof b0_); else if (q == 7) rzBox(b0_, wq); } }
            }
            if (hcR) {   /* 동굴 입구 칸만 매 프레임 잘라 보냄 (나머지 땅은 GPU 에 그대로 · 예전엔 조각 전체를 매 프레임 CPU 로) */
                T3_GRS = gNear > 0; T3_SM = 1; T3_GLA[0] = T3_GLA[1] = T3_GLA[2] = 0;
                SDL_Color colH = textured && tex ? (SDL_Color){255, 255, 255, (Uint8)al} : (SDL_Color){(Uint8)r0, (Uint8)g0, (Uint8)b0, (Uint8)al};
                for (int b = 0; b + 1 < nj; b++) for (int a = 0; a + 1 < ni; a++) { int hit = 0;
                    for (int jj = ja + J[b]; jj < ja + J[b + 1] && !hit; jj++) for (int ii = ia + I[a]; ii < ia + I[a + 1] && !hit; ii++) hit = T->hole[(size_t)jj * (T->nx - 1) + ii];
                    if (hit) terHoleBlock(T, ia, ja, cw, chh, tr, ia + I[a], ja + J[b], ia + I[a + 1], ja + J[b + 1], colH, tex, nLO, LO); }
                T3_SM = 0; T3_GRS = 0;   /* 끄지 않고 넘어가면 뒤에 그리는 반투명 물 면 · 판이 쓰레기 풀색을 섞어 물이 갑자기 초록이 됨 */
            }
            continue;
        }
        for (int b = 0; b < nj; b++) for (int a = 0; a < ni; a++) {   /* 꼭짓점 (카메라 공간 · UV · 빛) */
            int i = ia + I[a], j = ja + J[b]; size_t q = (size_t)j * T->nx + i; CV *v = &VB[b * ni + a]; double *w = WP[b * ni + a];
            w[0] = T->lo[0] + i * T->dx; w[1] = T->lo[1] + T->h[q]; w[2] = T->lo[2] + j * T->dz;
            double d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]}; v->c[0] = dot3(d, C3R); v->c[1] = dot3(d, C3U); v->c[2] = dot3(d, C3F);
            v->u = (0.5 + (double)I[a] / cw * (tr - 1)) / tr; v->v = (0.5 + (double)J[b] / chh * (tr - 1)) / tr;   /* 반 텍셀 안쪽 (0 · 1 딱 끝은 소프트웨어 그리기에서 비어 보임) */
            double nn[3] = {T->n[q][0], T->n[q][1], T->n[q][2]}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)), l3[3] = {li, li, li};
            for (int L = 0; L < nLO; L++) {
                Obj *lo = LO[L]; double e[3] = {lo->pos[0] - w[0], lo->pos[1] - w[1], lo->m3->z - w[2]}, ee = dot3(e, e), el = sqrt(ee);
                double f = el < 1e-9 ? 1 : fmax(0, dot3(nn, e) / el); f *= lo->m3->lightK / (1 + ee / 16); for (int qq = 0; qq < 3; qq++) l3[qq] += f * lo->m3->lightC[qq];
            }
            if (nOLV) { float tv[OPX_MAX]; if (OPX_RT) opxTerVis(T, q, w, nn, tv); opxAdd(w, nn, OPX_RT ? tv : NULL, l3); }
            for (int qq = 0; qq < 3; qq++) v->l[qq] = (float)l3[qq];
            v->g[3] = 0;
            if (gNear > 0) {   /* 먼 풀밭: 풀이 일정 이상 덮인 땅은 풀잎 거리의 0.45 → 0.95 배 사이에서 풀색으로 (풀이 성겨져도 풀밭으로 보임) */
                const unsigned char *g4 = C->gf + ((size_t)J[b] * (cw + 1) + I[a]) * 4;
                if (g4[3]) { double dv = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), t = (dv - 0.45 * gNear) / (0.5 * gNear); if (t > 0) { if (t > 1) t = 1; t = t * t * (3 - 2 * t);
                    for (int e = 0; e < 3; e++) v->g[e] = g4[e]; v->g[3] = (float)(t * g4[3] / 255.0); } }   /* 풀잎이 사라지기 전에 땅이 풀색이 됨 */
            }
        }
        T3_GRS = gNear > 0;
        SDL_Color col = textured && tex ? (SDL_Color){255, 255, 255, (Uint8)al} : (SDL_Color){(Uint8)r0, (Uint8)g0, (Uint8)b0, (Uint8)al};
        T3_SM = 1; T3_GLA[0] = T3_GLA[1] = T3_GLA[2] = 0;
        #define TER_TRI(p, q_, r_) do { const double *A_ = WP[p], *B_ = WP[q_], *C_ = WP[r_]; double e1[3] = {B_[0] - A_[0], B_[1] - A_[1], B_[2] - A_[2]}, e2[3] = {C_[0] - A_[0], C_[1] - A_[1], C_[2] - A_[2]}, nn[3], toE[3] = {C3E[0] - A_[0], C3E[1] - A_[1], C3E[2] - A_[2]}; \
            cross3(e1, e2, nn); if (dot3(nn, toE) > 0) { T3_YMAX = (float)fmax(A_[1], fmax(B_[1], C_[1])); triEmit(VB[p], VB[q_], VB[r_], col, tex, NULL); } } while (0)
        int hc = T->hole && T->hch && T->hch[k];   /* 동굴 입구 칸은 그리지 않음 (동굴 메쉬가 땅 겉을 대신) */
        for (int b = 0; b + 1 < nj; b++) for (int a = 0; a + 1 < ni; a++) {
            int v00 = b * ni + a, v10 = v00 + 1, v01 = v00 + ni, v11 = v01 + 1;
            if (hc) { int hit = 0; for (int jj = ja + J[b]; jj < ja + J[b + 1] && !hit; jj++) for (int ii = ia + I[a]; ii < ia + I[a + 1] && !hit; ii++) hit = T->hole[(size_t)jj * (T->nx - 1) + ii];
                if (hit) { terHoleBlock(T, ia, ja, cw, chh, tr, ia + I[a], ja + J[b], ia + I[a + 1], ja + J[b + 1], col, tex, nLO, LO); continue; } }
            TER_TRI(v00, v01, v10); TER_TRI(v10, v01, v11);
        }
        /* 치마: 이웃 조각의 걸음이 다르면 (틈) 그 가장자리 아래로 — 깊이 = 두 조각이 가장자리에서 진짜 높이와 다른 만큼의 합 */
        for (int side = 0; side < 4; side++) {
            int nx_ = cx + (side == 0 ? -1 : side == 1 ? 1 : 0), nz_ = cz + (side == 2 ? -1 : side == 3 ? 1 : 0);
            if (nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz) continue;
            int ns = LOD[nz_ * T->cnx + nx_]; if (!ns) continue;   /* 걸음이 같아도 (조각마다 텍스쳐가 달라 따로 그리면 소프트웨어 그리기에서 점 틈이 생김) 얕게 */
            int alongX = side >= 2, fixed = side == 0 ? ia : side == 1 ? ia + cw : side == 2 ? ja : ja + chh, a0 = alongX ? ia : ja, a1 = alongX ? ia + cw : ja + chh;
            double sk = terEdgeDev(T, fixed, a0, a1, step, alongX) + terEdgeDev(T, fixed, a0, a1, ns, alongX) + 0.002 * (1 + T->ext[1]);
            int cnt = alongX ? ni : nj; double out[3] = {side == 0 ? -1 : side == 1 ? 1 : 0, 0, side == 2 ? -1 : side == 3 ? 1 : 0};
            for (int e = 0; e + 1 < cnt; e++) {
                int p0 = alongX ? (side == 2 ? 0 : (nj - 1) * ni) + e : e * ni + (side == 0 ? 0 : ni - 1), p1 = alongX ? p0 + 1 : p0 + ni;
                CV t0 = VB[p0], t1 = VB[p1], b0 = t0, b1 = t1;
                double w0[3] = {WP[p0][0], WP[p0][1] - sk, WP[p0][2]}, w1[3] = {WP[p1][0], WP[p1][1] - sk, WP[p1][2]};
                { double d[3] = {w0[0] - C3E[0], w0[1] - C3E[1], w0[2] - C3E[2]}; b0.c[0] = dot3(d, C3R); b0.c[1] = dot3(d, C3U); b0.c[2] = dot3(d, C3F); }
                { double d[3] = {w1[0] - C3E[0], w1[1] - C3E[1], w1[2] - C3E[2]}; b1.c[0] = dot3(d, C3R); b1.c[1] = dot3(d, C3U); b1.c[2] = dot3(d, C3F); }
                double e1[3] = {WP[p1][0] - WP[p0][0], WP[p1][1] - WP[p0][1], WP[p1][2] - WP[p0][2]}, e2[3] = {0, -sk, 0}, nn[3]; cross3(e1, e2, nn);
                int flip = dot3(nn, out) < 0; double toE[3] = {C3E[0] - WP[p0][0], C3E[1] - WP[p0][1], C3E[2] - WP[p0][2]};
                if (dot3(out, toE) <= 0) continue;   /* 치마는 바깥쪽에서만 보임 */
                T3_YMAX = (float)fmax(WP[p0][1], WP[p1][1]);
                if (!flip) { triEmit(t0, b0, t1, col, tex, NULL); triEmit(t1, b0, b1, col, tex, NULL); }
                else { triEmit(t0, t1, b0, col, tex, NULL); triEmit(t1, b1, b0, col, tex, NULL); }
            }
        }
        #undef TER_TRI
        T3_SM = 0; T3_GRS = 0;
    }
    for (int k = 0; k < NC; k++) { TerChunk *C = &T->ch[k]; long lu = C->nearF > C->seen ? C->nearF : C->seen; if (C->tex && TER_FRAME - lu > 300) { texPut((SDL_Texture *)C->tex); C->tex = NULL; } if (C->npx && TER_FRAME - lu > 30) terStageDrop(C); if (C->otex && (TER_FRAME - C->seen > 2 || perf_now() - C->fade0 > TER_FADE)) { texPut((SDL_Texture *)C->otex); C->otex = NULL; } if (C->rb && TER_FRAME - lu > 300) { rtDel(C->rb); C->rb = 0; } if (C->grk && TER_FRAME - lu > 300) { for (int g = 0; g < 8; g++) { if (C->grb[g]) rtDel(C->grb[g]); C->grb[g] = 0; C->grn[g] = 0; } C->grk = 0; } if (C->gr && TER_FRAME - lu > 600) { free(C->gr); C->gr = NULL; C->ngr = 0; } }   /* 풀 포기 자료도 오래 안 보이면 놓음 (다시 오면 같은 씨앗으로 다시 만듦) */   /* 오래 안 보인 조각 텍스쳐는 놓음 */
    T3_GROUND = -1; T3_FR = 0;
    for (int q = 0; q < nFBX; q++) LOD[FBX[q]] = 0;
    { double q0 = perf_now(); terGrass(T, LOD, al); TT[4] += perf_now() - q0; }
}
static int terHides(const double *P, double R) {   /* 기본 그리기: 모델 (가운데 P · 반지름 R) 의 꼭대기까지 눈에서 보이는 선을 지형이 막으면 1 */
    double top[3] = {P[0], P[1] + R, P[2]};
    for (int t = 0; t < nTERS; t++) { Terra *T = TERS[t]; if (!T->o || T->o->dead || T->o->off) continue; if (ter_occluded(T, C3E, top)) return 1; }
    return 0;
}
static int CAVE_CAM;   /* 눈이 동굴 (파낸 공기) 안 */
static int caveVis(Model3 *md) {   /* 동굴 조각이 눈에서 보이는지 — 고른 점 (공기 쪽) 중 하나라도 바위에 막히지 않으면 보임 · 밖에서는 하늘빛이 닿는 조각만 · 눈이 0.25 넘게 움직이거나 동굴이 바뀌면 다시 잼 */
    double d[3] = {C3E[0] - md->cvEye[0], C3E[1] - md->cvEye[1], C3E[2] - md->cvEye[2]};
    /* 멀리서는 덜 자주 잼: 다시 재는 거리 = max(0.25, 조각까지 거리 × 3 %) · 동굴 밖에서 150 넘게 떨어진 조각 = 입구 조각만 보임 (광선 없이)
     *   멀리 있는 동굴 (기차 예제의 터널) 이 매 프레임 조각마다 수 km 광선을 쏘던 것 */
    double cc[3] = {0, 0, 0}; for (int k = 0; k < md->ncvs; k++) for (int q = 0; q < 3; q++) cc[q] += md->cvs[k][q] / md->ncvs; for (int q = 0; q < 3; q++) cc[q] -= C3E[q]; double dd = md->ncvs ? sqrt(dot3(cc, cc)) : 0, tol = fmax(0.25, dd * 0.03);
    if (md->cvVer == CAVE_VER && md->cvCam == CAVE_CAM && d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < tol * tol) return md->cvVis;   /* 눈이 동굴 안팎을 오가면 다시 잼 — 밖에서 잰 「입구 보임」 을 터널 안에서 그대로 써 지형이 한 프레임씩 번쩍이던 것 */
    if (md->ncvs && !CAVE_CAM && dd > 150) { md->cvVis = md->cvsky > 0.5f; md->cvVer = CAVE_VER; md->cvCam = CAVE_CAM; memcpy(md->cvEye, C3E, sizeof md->cvEye); return md->cvVis; }
    int vis = 0;
    if (md->ncvs) {   /* 눈이 조각 가까이 (고른 점 상자 + 상자 크기의 절반) 면 언제나 보임 — 큰 방에서 고른 점이 모두 기둥 · 벽 뒤에 있어 바로 앞 조각이 빠지던 것 */
        double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300}, sp = 0;
        for (int k = 0; k < md->ncvs; k++) for (int a = 0; a < 3; a++) { lo[a] = fmin(lo[a], md->cvs[k][a]); hi[a] = fmax(hi[a], md->cvs[k][a]); }
        for (int a = 0; a < 3; a++) sp = fmax(sp, hi[a] - lo[a]);
        vis = 1; for (int a = 0; a < 3; a++) if (C3E[a] < lo[a] - sp * 0.5 - 1 || C3E[a] > hi[a] + sp * 0.5 + 1) vis = 0; }
    for (int k = 0; k < md->ncvs && !vis; k++) { double p[3] = {md->cvs[k][0], md->cvs[k][1], md->cvs[k][2]}; vis = !cave_blocked(C3E, p); }
    md->cvVis = vis; md->cvVer = CAVE_VER; md->cvCam = CAVE_CAM; memcpy(md->cvEye, C3E, sizeof md->cvEye); return vis;
}

/* ---- 붙박이 모델 (GL · Sodium 식 2 단계): 모델 (부분) 꼭짓점은 모델 공간으로 GPU 에 한 번 · 매 프레임은 자리 · 회전 · 크기 · 색만 넘김
 *   CPU 가 나무 꼭짓점을 매 프레임 돌리고 · 투영하고 · 삼각형마다 빛을 재던 것을 없앰 — 빛 (해 · 둘레) · 부드러운 음영 · 안개 · 물 흐림은 셰이더가 같은 식으로
 *   원래 길: 빛 오브젝트 · optix 빛 · 반투명 · 소프트바디 · 동굴 조각 · 바닥 판 · 수면 · setBlob · 그리기 범위 (setRenderMode) · JDH_NORETAIN=1 */
typedef struct { const Model3 *md; long fr; unsigned key; int np, thin; unsigned *buf; int *n; unsigned long long fp; int stab; int cv; unsigned ab; int an; } MCe;   /* ab · an = 부분을 모두 이은 버퍼 (부분 색이 다 같을 때 한 번에) */   /* fp = 배열 자리 · 개수 지문 · stab = 내용이 안 바뀐 프레임 수 */
enum { MCN = 4096 }; static MCe MC[MCN];
typedef struct { Obj *o; const Model3 *md; } RHOe; static RHOe *RHO; static int capRHO; static long RT_NM;
/* 64 비트 낱말 단위 (바이트마다 하던 것보다 약 8 배 빠름) */
static unsigned long long mcMix(unsigned long long k, const void *p, size_t L) {
    const unsigned char *b = (const unsigned char *)p; size_t i = 0;
    for (; i + 8 <= L; i += 8) { unsigned long long w; memcpy(&w, b + i, 8); k = (k ^ w) * 0x100000001b3ULL; k ^= k >> 29; }
    for (; i < L; i++) k = (k ^ b[i]) * 0x100000001b3ULL;
    return k; }
static unsigned mcHash(const Model3 *md) {
    unsigned long long k = 1469598103934665603ULL; k = mcMix(k, md->v, sizeof(double) * 3 * (size_t)md->nv);
    for (int p = 0; p < md->np; p++) { const Part3 *pt = &md->p[p]; k = (k ^ (unsigned)pt->ntri) * 0x100000001b3ULL;
        k = mcMix(k, pt->t, sizeof(int) * 3 * (size_t)pt->ntri);
        if (pt->uv) k = mcMix(k, pt->uv, sizeof(float) * 6 * (size_t)pt->ntri); else k = (k ^ 7u) * 0x100000001b3ULL;
        if (pt->nrm) k = mcMix(k, pt->nrm, sizeof(float) * 9 * (size_t)pt->ntri); else k = (k ^ 11u) * 0x100000001b3ULL; }
    return (unsigned)(k ^ (k >> 32)) | 1;
}
