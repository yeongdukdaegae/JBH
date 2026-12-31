/* r04d_draw.c — 지형 · 동굴 메쉬 그리기
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 조각 꼭짓점 (붙박이 GPU 버퍼용) — 칸 · 치마 · uv (u0 + us × 조각 안 uv · 먼 조각 묶음은 이어 붙인 그림의 칸) */
static int terMesh(Terra *T, TerChunk *C, int ia, int ja, int cw, int chh, int step, const int *nsE, double tr,
                   double gNear, RV *RG, RV *RB, float u0, float v0, float us) {
    int I[TER_CH + 2], J[TER_CH + 2], ni = 0, nj = 0;
    for (int i = 0; i < cw; i += step) I[ni++] = i;
    I[ni++] = cw;
    for (int j = 0; j < chh; j += step) J[nj++] = j;
    J[nj++] = chh;
    for (int b = 0; b < nj; b++)
        for (int a = 0; a < ni; a++) {
            int i = ia + I[a], j = ja + J[b];
            size_t q = (size_t)j * T->nx + i;
            RV *r = &RG[b * ni + a];
            r->x = WOF(T->lo[0] + i * T->dx, 0);
            r->y = (float)(T->lo[1] + T->h[q]);
            r->z = WOF(T->lo[2] + j * T->dz, 2);
            r->u = u0 + us * (float)((0.5 + (double)I[a] / cw * (tr - 1)) / tr);
            r->v = v0 + us * (float)((0.5 + (double)J[b] / chh * (tr - 1)) / tr);
            double nn[3] = {T->n[q][0], T->n[q][1], T->n[q][2]},
                   li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light));
            Uint8 lb = (Uint8)(fmin(1, li) * 255 + 0.5);
            r->l[0] = r->l[1] = r->l[2] = lb;
            r->l[3] = 255;
            if (gNear > 0) {
                const unsigned char *g4 = C->gf + ((size_t)J[b] * (cw + 1) + I[a]) * 4;
                memcpy(r->g, g4, 4);
            } else memset(r->g, 0, 4);
        }
    int nv = 0;
    /* 동굴 입구 칸은 빼고 (그 칸은 매 프레임 따로 잘라 그림) */
    int hc = T->hole && T->hch && T->hch[(ja / TER_CH) * T->cnx + ia / TER_CH];
    for (int b = 0; b + 1 < nj; b++)
        for (int a = 0; a + 1 < ni; a++) {
            int v00 = b * ni + a, v10 = v00 + 1, v01 = v00 + ni, v11 = v01 + 1;
            if (hc) {
                int hit = 0;
                for (int jj = ja + J[b]; jj < ja + J[b + 1] && !hit; jj++)
                    for (int ii = ia + I[a]; ii < ia + I[a + 1] && !hit; ii++)
                        hit = T->hole[(size_t)jj * (T->nx - 1) + ii];
                if (hit) continue;
            }
            RB[nv++] = RG[v00];
            RB[nv++] = RG[v01];
            RB[nv++] = RG[v10];
            RB[nv++] = RG[v10];
            RB[nv++] = RG[v01];
            RB[nv++] = RG[v11];
        }
    for (int side = 0; side < 4; side++) { /* 치마 (원래 길과 같은 깊이) — 이웃이 안 보이면 내 걸음으로 */
        int ns = nsE[side];
        if (!ns) continue;
        int alongX = side >= 2,
            fixed = side == 0   ? ia
                    : side == 1 ? ia + cw
                    : side == 2 ? ja
                                : ja + chh,
            a0 = alongX ? ia : ja, a1 = alongX ? ia + cw : ja + chh;
        float sk = (float)(terEdgeDev(T, fixed, a0, a1, step, alongX) + terEdgeDev(T, fixed, a0, a1, ns, alongX) +
                           0.002 * (1 + T->ext[1]));
        int cnt = alongX ? ni : nj;
        for (int e = 0; e + 1 < cnt; e++) {
            int p0 = alongX ? (side == 2 ? 0 : (nj - 1) * ni) + e : e * ni + (side == 0 ? 0 : ni - 1),
                p1 = alongX ? p0 + 1 : p0 + ni;
            RV t0 = RG[p0], t1 = RG[p1], b0 = t0, b1 = t1;
            b0.y -= sk;
            b1.y -= sk;
            RB[nv++] = t0;
            RB[nv++] = b0;
            RB[nv++] = t1;
            RB[nv++] = t1;
            RB[nv++] = b0;
            RB[nv++] = b1;
        }
    }
    return nv;
}

static void terDraw(Terra *T, Obj *o, int nLO, Obj **LO) {
    if (o->off) return;
    {
        double q0 = perf_now();
        ter_bake_resume();
        ter_bake_prep(T);
        /* 뒤 스레드 굽기: 지형 명령 뒤 멈춘 것을 풀고 · 그림 읽기는 본 스레드에서 */
        {
            static long bkF = -1;
            static double bkT;
            if (bkF != TER_FRAME) {
                double nw = perf_now(), fr = bkT ? nw - bkT : 16;
                bkT = nw;
                bkF = TER_FRAME;
                (void)fr;
                ter_bake_step(GLON ? 4 : 3);
            }
        }
        TT[1] += perf_now() - q0;
    } /* HTML: 스레드 없이 프레임마다 정해진 시간만 굽기 (EXE 는 빈 함수) */
    T3_WS = 0;
    T3_RTR = 0;
    T3_FR = 1;
    T3_GROUND = GLON ? -1 : -3; /* 기본 그리기: 지형 층 (-3) = 그 아래의 바닥 (물 평면 등) 다음 · 같은 높이의 물체 전 */
    T3_IMG = NULL;
    T3_ND = 0;
    int al = o->alpha >= 0 ? o->alpha : 255, textured = 0;
    for (int k = 0; k < 8; k++)
        if (T->L[k].img) textured = 1;
    int r0, g0, b0;
    hexRGB(T->color, &r0, &g0, &b0);
    double target = GLON ? 6 : 12, cell = fmin(T->dx, T->dz);
    int NC = T->cnx * T->cnz;
    static int *LOD;
    static int capL;
    if (capL < NC) {
        capL = NC;
        LOD = jb_realloc(LOD, sizeof(int) * NC);
    }
    for (int cz = 0; cz < T->cnz; cz++)
        for (int cx = 0; cx < T->cnx; cx++) { /* 1: 보이는 조각 · 걸음 */
            int k = cz * T->cnx + cx;
            TerChunk *C = &T->ch[k];
            LOD[k] = 0;
            int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja;
            if (cw > TER_CH) cw = TER_CH;
            if (chh > TER_CH) chh = TER_CH;
            double lo[3] = {T->lo[0] + ia * T->dx, T->lo[1] + C->ymin, T->lo[2] + ja * T->dz},
                   hi[3] = {T->lo[0] + (ia + cw) * T->dx, T->lo[1] + C->ymax, T->lo[2] + (ja + chh) * T->dz};
            int outN = 1, outP[4] = {1, 1, 1, 1};
            for (int q = 0; q < 8; q++) {
                double w[3] = {q & 1 ? hi[0] : lo[0], q & 2 ? hi[1] : lo[1], q & 4 ? hi[2] : lo[2]},
                       d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]},
                       cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)};
                if (cc[2] >= NEAR3) outN = 0;
                for (int p = 0; p < 4; p++)
                    if (frPlane(p, cc) >= 0) outP[p] = 0;
            }
            double cp[3];
            for (int a = 0; a < 3; a++) cp[a] = fmax(lo[a], fmin(hi[a], C3E[a]));
            double dd = sqrt((cp[0] - C3E[0]) * (cp[0] - C3E[0]) + (cp[1] - C3E[1]) * (cp[1] - C3E[1]) +
                             (cp[2] - C3E[2]) * (cp[2] - C3E[2]));
            if (OJE_RMODE && OJE_RDIST > 0 && dd > OJE_RDIST) continue;
            if (OJE_EXR > 0 && dd > 2 * OJE_EXR) continue;
            /* 거리 안 = 시야 밖이어도 텍스쳐 · 메쉬 · 풀을 버리지 않음 (돌아보면 다시 굽고 올리던 것) */
            C->nearF = (int)TER_FRAME;
            if (outN || outP[0] || outP[1] || outP[2] || outP[3]) continue;
            double pxs = cell * C3f / fmax(dd, cell * 0.5);
            int step = 1;
            while (step < TER_CH && step * pxs < target) step *= 2;
            LOD[k] = step;
        }
    double gNear = 0;
    if (T->ng) {
        gNear = T->grange > 0 ? T->grange : 50;
        if (T->gr0 > 0) gNear = fmin(gNear, T->gr0);
    }
    static CV *VB;
    static double(*WP)[3];
    static int capV;
    int MV = (TER_CH + 1) * (TER_CH + 1);
    if (capV < MV) {
        capV = MV;
        VB = jb_realloc(VB, sizeof(CV) * MV);
        WP = jb_realloc(WP, sizeof(double) * 3 * MV);
    }
    int rtOn = rtOK() && !nLO && !OLVX && al == 255;
    static RV *RG, *RB;
    static int capRB;
    TDet *TDD = rtOn && textured ? tdPrep(T) : NULL;
    if (rtOn && !RG) {
        RG = jb_alloc(sizeof(RV) * MV);
        capRB = TER_CH * TER_CH * 6 + 4 * (TER_CH + 1) * 6 + 64;
        RB = jb_alloc(sizeof(RV) * capRB);
    }
    /* 먼 조각 묶음: 4 × 4 조각이 모두 보이고 · 멀어서 그림이 작으면 (≤ 64) 그림 16 장을 한 장으로 이어 붙이고
     *   꼭짓점도 버퍼 하나로 → 그리기 호출 1 번
     *   (조각마다 그리던 먼 땅이 호출 수백 번이던 것) · 이어 붙인 그림은 이웃 조각이 실제로도 이웃이라 이음매 없음 ·
     *     JDH_NOFARB=1 이면 끔 */
    static unsigned char *MRG;
    static int capM, *FBX, nFBX;
    if (capM < NC) {
        capM = NC;
        MRG = jb_realloc(MRG, NC);
        FBX = jb_realloc(FBX, sizeof(int) * NC);
    }
    memset(MRG, 0, NC);
    nFBX = 0;
    {
        static int noFB = -1;
        if (noFB < 0) noFB = getenv("JDH_NOFARB") != NULL;
        if (rtOn && textured && !noFB) {
            int nbx = (T->cnx + FB_N - 1) / FB_N, nbz = (T->cnz + FB_N - 1) / FB_N;
            if (!T->fb || T->nfb != nbx * nbz) {
                if (T->fb) rd_ter_fb_free(T);
                T->nfb = nbx * nbz;
                T->fb = jb_calloc(sizeof(FarB) * T->nfb);
            }
            static RV *FBV;
            static int capFBV;
            int need = FB_N * FB_N * (TER_CH * TER_CH * 6 + 4 * (TER_CH + 1) * 6 + 64);
            if (capFBV < need) {
                capFBV = need;
                FBV = jb_realloc(FBV, sizeof(RV) * capFBV);
            }
            for (int bz = 0; bz < nbz; bz++)
                for (int bx = 0; bx < nbx; bx++) {
                    int ok = 1, sr = 0, n = 0, vis = 0;
                    int FBL[FB_N * FB_N][2], nFBL = 0;
                    for (int z = bz * FB_N; z < bz * FB_N + FB_N; z++)
                        for (int x = bx * FB_N; x < bx * FB_N + FB_N; x++)
                            if (x < T->cnx && z < T->cnz && LOD[z * T->cnx + x]) vis++;
                    if (!vis) continue;
                    for (int z = bz * FB_N; z < bz * FB_N + FB_N && ok; z++)
                        for (int x = bx * FB_N; x < bx * FB_N + FB_N && ok; x++) {
                            if (x >= T->cnx || z >= T->cnz) continue;
                            int k = z * T->cnx + x;
                            TerChunk *C = &T->ch[k];
                            n++;
                            if (T->hole && T->hch && T->hch[k]) {
                                ok = 0;
                                FBR[0]++;
                                break;
                            }
                            /* 화면 밖 조각도 묶음에 넣음 (먼 곳 · 꼭짓점 적음) — 걸음은 거리로 · 그리기 범위 밖이면
                             * 묶지 않음 */
                            if (!LOD[k]) {
                                int ia_ = x * TER_CH, ja_ = z * TER_CH;
                                double lo_[3] = {T->lo[0] + ia_ * T->dx, T->lo[1] + C->ymin, T->lo[2] + ja_ * T->dz},
                                       hi_[3] = {T->lo[0] + (ia_ + TER_CH) * T->dx, T->lo[1] + C->ymax,
                                                 T->lo[2] + (ja_ + TER_CH) * T->dz},
                                       cp_[3];
                                for (int a = 0; a < 3; a++) cp_[a] = fmax(lo_[a], fmin(hi_[a], C3E[a]));
                                double d_ =
                                    sqrt((cp_[0] - C3E[0]) * (cp_[0] - C3E[0]) + (cp_[1] - C3E[1]) * (cp_[1] - C3E[1]) +
                                         (cp_[2] - C3E[2]) * (cp_[2] - C3E[2]));
                                if ((OJE_RMODE && OJE_RDIST > 0 && d_ > OJE_RDIST) ||
                                    (OJE_EXR > 0 && d_ > 2 * OJE_EXR)) {
                                    ok = 0;
                                    FBR[0]++;
                                    break;
                                }
                                double pxs_ = cell * C3f / fmax(d_, cell * 0.5);
                                int st_ = 1;
                                while (st_ < TER_CH && st_ * pxs_ < target) st_ *= 2;
                                FBL[nFBL][0] = k;
                                FBL[nFBL][1] = st_;
                                nFBL++;
                            }
                            int ia = x * TER_CH, ja = z * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja;
                            if (cw > TER_CH) cw = TER_CH;
                            if (chh > TER_CH) chh = TER_CH;
                            double ccx = T->lo[0] + (ia + cw / 2.0) * T->dx, ccz = T->lo[2] + (ja + chh / 2.0) * T->dz,
                                   ccy = T->lo[1] + (C->ymin + C->ymax) / 2;
                            double dd = sqrt((ccx - C3E[0]) * (ccx - C3E[0]) + (ccy - C3E[1]) * (ccy - C3E[1]) +
                                             (ccz - C3E[2]) * (ccz - C3E[2]));
                            double want =
                                fmax(cw * T->dx, chh * T->dz) * C3f / fmax(dd, 1e-3) * (GLON ? terResK() : 0.6);
                            int res = 16;
                            while (res < 2048 && res < want) res *= 2;
                            if (res > FB_RES) {
                                ok = 0;
                                FBR[1]++;
                                break;
                            }
                            /* 굽기 요청 · 다 된 그림 올리기는 그대로 */
                            {
                                double q0 = perf_now();
                                terTex(T, C, x, z, res);
                                TT[5] += perf_now() - q0;
                            }
                            if (!C->tex || !C->spx || C->sres != (C->bres < FB_RES ? C->bres : FB_RES) || C->otex) {
                                ok = 0;
                                FBR[2 + (!C->tex ? 0 : C->bver != C->ver ? 1 : !C->spx ? 2 : C->otex ? 4 : 3)]++;
                                break;
                            }
                            sr = FB_RES;
                        }
                    if (!ok || n < 2) continue;
                    /* 화면 밖 조각 걸음 (그리고 나서 0 으로 되돌림 · 풀은 안 만듦) */
                    for (int q = 0; q < nFBL; q++) {
                        LOD[FBL[q][0]] = FBL[q][1];
                        FBX[nFBX++] = FBL[q][0];
                    }
                    FarB *F = &((FarB *)T->fb)[bz * nbx + bx];
                    F->seen = TER_FRAME;
                    unsigned key = 2166136261u, tkey = 2166136261u;
#define FKH(h, x) h = (h ^ (unsigned)(x)) * 16777619u
                    {
                        float lf[4] = {(float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2],
                                       (float)CAM3.amb};
                        for (int q = 0; q < 4; q++) {
                            unsigned u;
                            memcpy(&u, &lf[q], 4);
                            FKH(key, u);
                        }
                    }
                    FKH(key, gNear > 0);
                    FKH(key, WO_GEN);
                    FKH(key, sr);
                    FKH(tkey, sr);
                    for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++)
                        for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) {
                            int k = z * T->cnx + x;
                            TerChunk *C = &T->ch[k];
                            FKH(key, k);
                            FKH(key, LOD[k]);
                            FKH(key, C->ver);
                            FKH(key, gNear > 0 ? C->gfgen + 1 : 0);
                            FKH(tkey, k);
                            FKH(tkey, C->bver);
                            for (int side = 0; side < 4; side++) {
                                int nx_ = x + (side == 0   ? -1
                                               : side == 1 ? 1
                                                           : 0),
                                    nz_ = z + (side == 2   ? -1
                                               : side == 3 ? 1
                                                           : 0);
                                FKH(key, nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz ? 0
                                         : LOD[nz_ * T->cnx + nx_]                            ? LOD[nz_ * T->cnx + nx_]
                                                                                              : LOD[k]);
                            }
                        }
                    if (!F->tex || F->tkey != tkey) { /* 그림 이어 붙이기 (FB_N × sr) */
                        int W_ = FB_N * sr;
                        static unsigned char *AP;
                        static int capAP;
                        if (capAP < W_ * W_ * 4) {
                            capAP = W_ * W_ * 4;
                            AP = jb_realloc(AP, capAP);
                        }
                        memset(AP, 0, (size_t)W_ * W_ * 4);
                        for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++)
                            for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) {
                                TerChunk *C = &T->ch[z * T->cnx + x];
                                int cs = C->sres;
                                if (cs == sr) {
                                    for (int r = 0; r < sr; r++)
                                        memcpy(AP +
                                                   ((size_t)((z - bz * FB_N) * sr + r) * W_ + (x - bx * FB_N) * sr) * 4,
                                               C->spx + (size_t)r * sr * 4, (size_t)sr * 4);
                                    continue;
                                }
                                /* 작은 그림 (아주 먼 조각) 은 이중 선형으로 키움 */
                                for (int r = 0; r < sr; r++)
                                    for (int c = 0; c < sr; c++) {
                                        double fu = (c + 0.5) * cs / sr - 0.5, fv = (r + 0.5) * cs / sr - 0.5;
                                        int u0 = (int)floor(fu), v0 = (int)floor(fv);
                                        double au = fu - u0, av = fv - v0;
                                        int u1 = u0 + 1, v1 = v0 + 1;
                                        if (u0 < 0) u0 = 0;
                                        if (v0 < 0) v0 = 0;
                                        if (u1 > cs - 1) u1 = cs - 1;
                                        if (v1 > cs - 1) v1 = cs - 1;
                                        const unsigned char *p00 = C->spx + ((size_t)v0 * cs + u0) * 4,
                                                            *p10 = C->spx + ((size_t)v0 * cs + u1) * 4,
                                                            *p01 = C->spx + ((size_t)v1 * cs + u0) * 4,
                                                            *p11 = C->spx + ((size_t)v1 * cs + u1) * 4;
                                        unsigned char *d =
                                            AP +
                                            ((size_t)((z - bz * FB_N) * sr + r) * W_ + (x - bx * FB_N) * sr + c) * 4;
                                        for (int e = 0; e < 4; e++)
                                            d[e] = (unsigned char)((p00[e] * (1 - au) + p10[e] * au) * (1 - av) +
                                                                   (p01[e] * (1 - au) + p11[e] * au) * av + 0.5);
                                    }
                            }
                        if (!F->tex || F->tres != W_) {
                            if (F->tex) SDL_DestroyTexture(F->tex);
                            F->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W_, W_);
                            F->tres = W_;
                            if (F->tex) {
                                SDL_SetTextureBlendMode(F->tex, SDL_BLENDMODE_BLEND);
                                SDL_SetTextureScaleMode(F->tex, SDL_ScaleModeLinear);
                            }
                        }
                        if (F->tex) {
                            SDL_UpdateTexture(F->tex, NULL, AP, W_ * 4);
                            MIP_DIRTY(F->tex);
                            FLC[0] += (long)W_ * W_ * 4;
                        }
                        F->tkey = tkey;
                    }
                    if (!F->tex) continue;
                    if (!F->rb || F->key != key) {
                        int nv = 0;
                        for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++)
                            for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) {
                                int k = z * T->cnx + x;
                                TerChunk *C = &T->ch[k];
                                int ia = x * TER_CH, ja = z * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja;
                                if (cw > TER_CH) cw = TER_CH;
                                if (chh > TER_CH) chh = TER_CH;
                                if (gNear > 0 && (!C->gf || C->gfver != C->ver || C->gfgen != T->gver)) {
                                    C->gf = jb_realloc(C->gf, (size_t)(cw + 1) * (chh + 1) * 4);
                                    ter_grass_far(T, x, z, C->gf);
                                    C->gfver = C->ver;
                                    C->gfgen = T->gver;
                                }
                                int nsE[4];
                                for (int side = 0; side < 4; side++) {
                                    int nx_ = x + (side == 0   ? -1
                                                   : side == 1 ? 1
                                                               : 0),
                                        nz_ = z + (side == 2   ? -1
                                                   : side == 3 ? 1
                                                               : 0);
                                    nsE[side] = nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz
                                                    ? 0
                                                    : (LOD[nz_ * T->cnx + nx_] ? LOD[nz_ * T->cnx + nx_] : LOD[k]);
                                }
                                nv +=
                                    terMesh(T, C, ia, ja, cw, chh, LOD[k], nsE, sr, gNear, RG, FBV + nv,
                                            (float)(x - bx * FB_N) / FB_N, (float)(z - bz * FB_N) / FB_N, 1.0f / FB_N);
                            }
                        F->rb = rtUp(F->rb, FBV, nv);
                        F->rbn = nv;
                        F->key = key;
                    }
                    for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++)
                        for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) {
                            int k = z * T->cnx + x;
                            MRG[k] = 1;
                            T->ch[k].seen = (int)TER_FRAME;
                            int ia = x * TER_CH, ja = z * TER_CH;
                            TerChunk *C = &T->ch[k];
                            for (int q = 0; q < 8; q++) {
                                double wq[3] = {T->lo[0] + (ia + (q & 1 ? TER_CH : 0)) * T->dx,
                                                T->lo[1] + (q & 2 ? C->ymax : C->ymin),
                                                T->lo[2] + (ja + (q & 4 ? TER_CH : 0)) * T->dz};
                                double d[3] = {wq[0] - C3E[0], wq[1] - C3E[1], wq[2] - C3E[2]}, zf = dot3(d, C3F);
                                if (zf > RZMAX) RZMAX = zf;
                                {
                                    static double b0_[3];
                                    if (q == 0) memcpy(b0_, wq, sizeof b0_);
                                    else if (q == 7) rzBox(b0_, wq);
                                }
                            }
                        }
                    if (F->rb && F->rbn) {
                        if (nRIT >= capRIT) {
                            capRIT = capRIT ? capRIT * 2 : 256;
                            RIT = jb_realloc(RIT, sizeof(RItem) * capRIT);
                        }
                        RItem *R = &RIT[nRIT++];
                        memset(R, 0, sizeof *R);
                        R->buf = F->rb;
                        R->n = F->rbn;
                        R->t = F->tex;
                        R->gn = (float)gNear;
                        R->col[0] = R->col[1] = R->col[2] = R->col[3] = 1;
                        R3_FB++;
                    }
#undef FKH
                }
            for (int q = 0; q < T->nfb; q++) {
                FarB *F = &((FarB *)T->fb)[q];
                if ((F->rb || F->tex) && TER_FRAME - F->seen > 3000) {
                    if (F->rb) rtDel(F->rb);
                    if (F->tex) SDL_DestroyTexture(F->tex);
                    memset(F, 0, sizeof *F);
                }
            }
        }
    }
    for (int cz = 0; cz < T->cnz; cz++)
        for (int cx = 0; cx < T->cnx; cx++) { /* 2: 넣기 */
            int k = cz * T->cnx + cx, step = LOD[k];
            if (!step || MRG[k]) continue;
            TerChunk *C = &T->ch[k];
            int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja;
            if (cw > TER_CH) cw = TER_CH;
            if (chh > TER_CH) chh = TER_CH;
            int I[TER_CH + 2], J[TER_CH + 2], ni = 0, nj = 0;
            for (int i = 0; i < cw; i += step) I[ni++] = i;
            I[ni++] = cw;
            for (int j = 0; j < chh; j += step) J[nj++] = j;
            J[nj++] = chh;
            SDL_Texture *tex = NULL;
            if (textured) {
                double ccx = T->lo[0] + (ia + cw / 2.0) * T->dx, ccz = T->lo[2] + (ja + chh / 2.0) * T->dz,
                       ccy = T->lo[1] + (C->ymin + C->ymax) / 2;
                double dd = sqrt((ccx - C3E[0]) * (ccx - C3E[0]) + (ccy - C3E[1]) * (ccy - C3E[1]) +
                                 (ccz - C3E[2]) * (ccz - C3E[2]));
                /* 가까운 조각은 크게 (구조물 옆 땅도 흐리지 않게) */
                double want = fmax(cw * T->dx, chh * T->dz) * C3f / fmax(dd, 1e-3) * (GLON ? terResK() : 0.6);
                int res = 16, rmax = GLON ? 2048 : 1024;
                while (res < rmax && res < want) res *= 2;
                /* 안개 속 (setExRender 너머) 조각은 128 까지만 — 다음 군계를 미리 크게 굽느라 (HTML 은 그리는 스레드에서)
             * 느려지던 것 */
                if (OJE_EXR > 0 && dd - 0.75 * fmax(cw * T->dx, chh * T->dz) > OJE_EXR && res > 128) res = 128;
                {
                    double q0 = perf_now();
                    tex = terTex(T, C, cx, cz, res);
                    TT[2] += perf_now() - q0;
                }
            }
            double tr = tex && C->bres > 1 ? C->bres : 2;
            if (gNear > 0 && (!C->gf || C->gfver != C->ver || C->gfgen != T->gver)) {
                C->gf = jb_realloc(C->gf, (size_t)(cw + 1) * (chh + 1) * 4);
                {
                    double sk0 = perf_now();
                    ter_grass_far(T, cx, cz, C->gf);
                    SPK[2] += perf_now() - sk0;
                    SPKN[2]++;
                }
                C->gfver = C->ver;
                C->gfgen = T->gver;
            }
            int hcR = T->hole && T->hch && T->hch[k];
            if (rtOn) { /* 붙박이: 걸음 · 이웃 걸음 (치마) · 데이터 · 풀 · 텍스쳐 해상도 · 햇빛이 같으면 GPU 버퍼 그대로 */
                int nsE[4];
                unsigned key = 2166136261u;
#define RKH(x) key = (key ^ (unsigned)(x)) * 16777619u
                for (int side = 0; side < 4; side++) {
                    int nx_ = cx + (side == 0   ? -1
                                    : side == 1 ? 1
                                                : 0),
                        nz_ = cz + (side == 2   ? -1
                                    : side == 3 ? 1
                                                : 0);
                    nsE[side] = nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz
                                    ? 0
                                    : (LOD[nz_ * T->cnx + nx_] ? LOD[nz_ * T->cnx + nx_] : step);
                    RKH(nsE[side]);
                }
                RKH(step);
                RKH(WO_GEN);
                RKH(C->ver);
                RKH(gNear > 0 ? C->gfgen + 1 : 0);
                RKH((int)tr);
                RKH(tex != NULL);
                RKH(hcR ? T->hch[k] : 0);
                {
                    float lf[4] = {(float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2], (float)CAM3.amb};
                    for (int q = 0; q < 4; q++) {
                        unsigned u;
                        memcpy(&u, &lf[q], 4);
                        RKH(u);
                    }
                }
#undef RKH
                C->seen = (int)TER_FRAME;
                /* 깎는 중인 조각 (ver 가 매 프레임 바뀜): 같은 걸음이면 메쉬 다시 올림은 80 ms 에 한 번 (매 프레임 수 MB
             * 씩 버퍼를 다시 올려 GPU 가 밀리던 것) */
                static int rbThr = -1;
                if (rbThr < 0) rbThr = getenv("JDH_NOMESHTHR") == NULL;
                int rbSkip = rbThr && C->rb && C->rbk != key &&
                             C->rbs == step * 8192 + (int)tr + (tex != NULL) * 4096 && perf_now() - C->rbT < 80;
                if (!C->rb || (C->rbk != key && !rbSkip)) {
                    double q0 = perf_now();
                    C->rbs = step * 8192 + (int)tr + (tex != NULL) * 4096;
                    C->rbT = q0;
                    int nv = terMesh(T, C, ia, ja, cw, chh, step, nsE, tr, gNear, RG, RB, 0, 0, 1);
                    C->rb = rtUp(C->rb, RB, nv);
                    C->rbn = nv;
                    C->rbk = key;
                    TT[3] += perf_now() - q0;
                }
                if (C->rb && C->rbn) {
                    double fk = 1;
                    if (C->otex && tex) {
                        fk = (perf_now() - C->fade0) / TER_FADE;
                        if (fk >= 1 || fk < 0) {
                            texPut((SDL_Texture *)C->otex);
                            C->otex = NULL;
                            fk = 1;
                        }
                    }
                    if (C->otex && tex) { /* 옛 그림을 먼저 (불투명) → 새 그림을 fk 만큼 겹쳐 (깊이 같음 · LEQUAL) */
                        if (nRIT + 2 > capRIT) {
                            capRIT = capRIT ? capRIT * 2 : 256;
                            RIT = jb_realloc(RIT, sizeof(RItem) * capRIT);
                        }
                        RItem *O = &RIT[nRIT++];
                        memset(O, 0, sizeof *O);
                        O->buf = C->rb;
                        O->n = C->rbn;
                        O->t = (SDL_Texture *)C->otex;
                        O->gn = (float)gNear;
                        O->col[0] = O->col[1] = O->col[2] = O->col[3] = 1;
                    }
                    if (nRIT >= capRIT) {
                        capRIT = capRIT ? capRIT * 2 : 256;
                        RIT = jb_realloc(RIT, sizeof(RItem) * capRIT);
                    }
                    RItem *R = &RIT[nRIT++];
                    memset(R, 0, sizeof *R);
                    R->buf = C->rb;
                    R->n = C->rbn;
                    R->t = tex;
                    R->gn = (float)gNear;
                    /* 둘레 구 (그림자 지도에서 거름) */
                    {
                        double hx = cw * T->dx / 2, hy = (C->ymax - C->ymin) / 2 + 1, hz = chh * T->dz / 2;
                        R->P[0] = WOF(T->lo[0] + ia * T->dx + hx, 0);
                        R->P[1] = (float)(T->lo[1] + (C->ymax + C->ymin) / 2);
                        R->P[2] = WOF(T->lo[2] + ja * T->dz + hz, 2);
                        R->br = (float)sqrt(hx * hx + hy * hy + hz * hz);
                    }
                    if (tex && TDD && TDD->cv[k] == C->ver) { /* 가까운 조각만 직접 칠하기 (몫 그림이 올라간 뒤) */
                        double x0 = T->lo[0] + ia * T->dx, x1 = x0 + cw * T->dx, z0 = T->lo[2] + ja * T->dz,
                               z1 = z0 + chh * T->dz,
                               ex = C3E[0] < x0   ? x0 - C3E[0]
                                    : C3E[0] > x1 ? C3E[0] - x1
                                                  : 0,
                               ez = C3E[2] < z0   ? z0 - C3E[2]
                                    : C3E[2] > z1 ? C3E[2] - z1
                                                  : 0;
                        if (ex * ex + ez * ez < TD_R * TD_R) {
                            R->td = TDD;
                            R->tdb = (float)((tr - 1) / fmax(cw * T->dx, 1e-6));
                        }
                    }
                    if (tex) {
                        R->col[0] = R->col[1] = R->col[2] = 1;
                    } else {
                        R->col[0] = r0 / 255.0f;
                        R->col[1] = g0 / 255.0f;
                        R->col[2] = b0 / 255.0f;
                    }
                    R->col[3] = (float)fmax(0.004, fmin(1, fk));
                    for (int q = 0; q < 8; q++) {
                        double wq[3] = {T->lo[0] + (ia + (q & 1 ? cw : 0)) * T->dx,
                                        T->lo[1] + (q & 2 ? C->ymax : C->ymin),
                                        T->lo[2] + (ja + (q & 4 ? chh : 0)) * T->dz};
                        double d[3] = {wq[0] - C3E[0], wq[1] - C3E[1], wq[2] - C3E[2]}, zf = dot3(d, C3F);
                        if (zf > RZMAX) RZMAX = zf;
                        {
                            static double b0_[3];
                            if (q == 0) memcpy(b0_, wq, sizeof b0_);
                            else if (q == 7) rzBox(b0_, wq);
                        }
                    }
                }
                /* 동굴 입구 칸만 매 프레임 잘라 보냄 (나머지 땅은 GPU 에 그대로 · 예전엔 조각 전체를 매 프레임 CPU 로) */
                if (hcR) {
                    T3_GRS = gNear > 0;
                    T3_SM = 1;
                    T3_GLA[0] = T3_GLA[1] = T3_GLA[2] = 0;
                    SDL_Color colH = textured && tex ? (SDL_Color){255, 255, 255, (Uint8)al}
                                                     : (SDL_Color){(Uint8)r0, (Uint8)g0, (Uint8)b0, (Uint8)al};
                    for (int b = 0; b + 1 < nj; b++)
                        for (int a = 0; a + 1 < ni; a++) {
                            int hit = 0;
                            for (int jj = ja + J[b]; jj < ja + J[b + 1] && !hit; jj++)
                                for (int ii = ia + I[a]; ii < ia + I[a + 1] && !hit; ii++)
                                    hit = T->hole[(size_t)jj * (T->nx - 1) + ii];
                            if (hit)
                                terHoleBlock(T, ia, ja, cw, chh, tr, ia + I[a], ja + J[b], ia + I[a + 1], ja + J[b + 1],
                                             colH, tex, nLO, LO);
                        }
                    /* 끄지 않고 넘어가면 뒤에 그리는 반투명 물 면 · 판이 쓰레기 풀색을 섞어 물이 갑자기 초록이 됨 */
                    T3_SM = 0;
                    T3_GRS = 0;
                }
                continue;
            }
            for (int b = 0; b < nj; b++)
                for (int a = 0; a < ni; a++) { /* 꼭짓점 (카메라 공간 · UV · 빛) */
                    int i = ia + I[a], j = ja + J[b];
                    size_t q = (size_t)j * T->nx + i;
                    CV *v = &VB[b * ni + a];
                    double *w = WP[b * ni + a];
                    w[0] = T->lo[0] + i * T->dx;
                    w[1] = T->lo[1] + T->h[q];
                    w[2] = T->lo[2] + j * T->dz;
                    double d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]};
                    v->c[0] = dot3(d, C3R);
                    v->c[1] = dot3(d, C3U);
                    v->c[2] = dot3(d, C3F);
                    /* 반 텍셀 안쪽 (0 · 1 딱 끝은 소프트웨어 그리기에서 비어 보임) */
                    v->u = (0.5 + (double)I[a] / cw * (tr - 1)) / tr;
                    v->v = (0.5 + (double)J[b] / chh * (tr - 1)) / tr;
                    double nn[3] = {T->n[q][0], T->n[q][1], T->n[q][2]},
                           li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)), l3[3] = {li, li, li};
                    for (int L = 0; L < nLO; L++) {
                        Obj *lo = LO[L];
                        double e[3] = {lo->pos[0] - w[0], lo->pos[1] - w[1], lo->m3->z - w[2]}, ee = dot3(e, e),
                               el = sqrt(ee);
                        double f = el < 1e-9 ? 1 : fmax(0, dot3(nn, e) / el);
                        f *= lo->m3->lightK / (1 + ee / 16);
                        for (int qq = 0; qq < 3; qq++) l3[qq] += f * lo->m3->lightC[qq];
                    }
                    if (nOLV) {
                        float tv[OPX_MAX];
                        if (OPX_RT) opxTerVis(T, q, w, nn, tv);
                        opxAdd(w, nn, OPX_RT ? tv : NULL, l3);
                    }
                    for (int qq = 0; qq < 3; qq++) v->l[qq] = (float)l3[qq];
                    v->g[3] = 0;
                    /* 먼 풀밭: 풀이 일정 이상 덮인 땅은 풀잎 거리의 0.45 → 0.95 배 사이에서 풀색으로 (풀이 성겨져도 풀밭으로
             * 보임) */
                    if (gNear > 0) {
                        const unsigned char *g4 = C->gf + ((size_t)J[b] * (cw + 1) + I[a]) * 4;
                        if (g4[3]) {
                            double dv = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]),
                                   t = (dv - 0.45 * gNear) / (0.5 * gNear);
                            if (t > 0) {
                                if (t > 1) t = 1;
                                t = t * t * (3 - 2 * t);
                                /* 풀잎이 사라지기 전에 땅이 풀색이 됨 */
                                for (int e = 0; e < 3; e++) v->g[e] = g4[e];
                                v->g[3] = (float)(t * g4[3] / 255.0);
                            }
                        }
                    }
                }
            T3_GRS = gNear > 0;
            SDL_Color col = textured && tex ? (SDL_Color){255, 255, 255, (Uint8)al}
                                            : (SDL_Color){(Uint8)r0, (Uint8)g0, (Uint8)b0, (Uint8)al};
            T3_SM = 1;
            T3_GLA[0] = T3_GLA[1] = T3_GLA[2] = 0;
#define TER_TRI(p, q_, r_) \
    do { \
        const double *A_ = WP[p], *B_ = WP[q_], *C_ = WP[r_]; \
        double e1[3] = {B_[0] - A_[0], B_[1] - A_[1], B_[2] - A_[2]}, \
               e2[3] = {C_[0] - A_[0], C_[1] - A_[1], C_[2] - A_[2]}, nn[3], \
               toE[3] = {C3E[0] - A_[0], C3E[1] - A_[1], C3E[2] - A_[2]}; \
        cross3(e1, e2, nn); \
        if (dot3(nn, toE) > 0) { \
            T3_YMAX = (float)fmax(A_[1], fmax(B_[1], C_[1])); \
            triEmit(VB[p], VB[q_], VB[r_], col, tex, NULL); \
        } \
    } while (0)
            int hc = T->hole && T->hch && T->hch[k]; /* 동굴 입구 칸은 그리지 않음 (동굴 메쉬가 땅 겉을 대신) */
            for (int b = 0; b + 1 < nj; b++)
                for (int a = 0; a + 1 < ni; a++) {
                    int v00 = b * ni + a, v10 = v00 + 1, v01 = v00 + ni, v11 = v01 + 1;
                    if (hc) {
                        int hit = 0;
                        for (int jj = ja + J[b]; jj < ja + J[b + 1] && !hit; jj++)
                            for (int ii = ia + I[a]; ii < ia + I[a + 1] && !hit; ii++)
                                hit = T->hole[(size_t)jj * (T->nx - 1) + ii];
                        if (hit) {
                            terHoleBlock(T, ia, ja, cw, chh, tr, ia + I[a], ja + J[b], ia + I[a + 1], ja + J[b + 1],
                                         col, tex, nLO, LO);
                            continue;
                        }
                    }
                    TER_TRI(v00, v01, v10);
                    TER_TRI(v10, v01, v11);
                }
            /* 치마: 이웃 조각의 걸음이 다르면 (틈) 그 가장자리 아래로 — 깊이 = 두 조각이 가장자리에서 진짜 높이와 다른
         * 만큼의 합 */
            for (int side = 0; side < 4; side++) {
                int nx_ = cx + (side == 0 ? -1 : side == 1 ? 1 : 0), nz_ = cz + (side == 2 ? -1 : side == 3 ? 1 : 0);
                if (nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz) continue;
                /* 걸음이 같아도 (조각마다 텍스쳐가 달라 따로 그리면 소프트웨어 그리기에서 점 틈이 생김) 얕게 */
                int ns = LOD[nz_ * T->cnx + nx_];
                if (!ns) continue;
                int alongX = side >= 2,
                    fixed = side == 0   ? ia
                            : side == 1 ? ia + cw
                            : side == 2 ? ja
                                        : ja + chh,
                    a0 = alongX ? ia : ja, a1 = alongX ? ia + cw : ja + chh;
                double sk = terEdgeDev(T, fixed, a0, a1, step, alongX) + terEdgeDev(T, fixed, a0, a1, ns, alongX) +
                            0.002 * (1 + T->ext[1]);
                int cnt = alongX ? ni : nj;
                double out[3] = {side == 0 ? -1 : side == 1 ? 1 : 0, 0, side == 2 ? -1 : side == 3 ? 1 : 0};
                for (int e = 0; e + 1 < cnt; e++) {
                    int p0 = alongX ? (side == 2 ? 0 : (nj - 1) * ni) + e : e * ni + (side == 0 ? 0 : ni - 1),
                        p1 = alongX ? p0 + 1 : p0 + ni;
                    CV t0 = VB[p0], t1 = VB[p1], b0 = t0, b1 = t1;
                    double w0[3] = {WP[p0][0], WP[p0][1] - sk, WP[p0][2]},
                           w1[3] = {WP[p1][0], WP[p1][1] - sk, WP[p1][2]};
                    {
                        double d[3] = {w0[0] - C3E[0], w0[1] - C3E[1], w0[2] - C3E[2]};
                        b0.c[0] = dot3(d, C3R);
                        b0.c[1] = dot3(d, C3U);
                        b0.c[2] = dot3(d, C3F);
                    }
                    {
                        double d[3] = {w1[0] - C3E[0], w1[1] - C3E[1], w1[2] - C3E[2]};
                        b1.c[0] = dot3(d, C3R);
                        b1.c[1] = dot3(d, C3U);
                        b1.c[2] = dot3(d, C3F);
                    }
                    double e1[3] = {WP[p1][0] - WP[p0][0], WP[p1][1] - WP[p0][1], WP[p1][2] - WP[p0][2]},
                           e2[3] = {0, -sk, 0}, nn[3];
                    cross3(e1, e2, nn);
                    int flip = dot3(nn, out) < 0;
                    double toE[3] = {C3E[0] - WP[p0][0], C3E[1] - WP[p0][1], C3E[2] - WP[p0][2]};
                    if (dot3(out, toE) <= 0) continue; /* 치마는 바깥쪽에서만 보임 */
                    T3_YMAX = (float)fmax(WP[p0][1], WP[p1][1]);
                    if (!flip) {
                        triEmit(t0, b0, t1, col, tex, NULL);
                        triEmit(t1, b0, b1, col, tex, NULL);
                    } else {
                        triEmit(t0, t1, b0, col, tex, NULL);
                        triEmit(t1, b1, b0, col, tex, NULL);
                    }
                }
            }
#undef TER_TRI
            T3_SM = 0;
            T3_GRS = 0;
        }
    /* 오래 안 보인 조각 텍스쳐는 놓음 */
    for (int k = 0; k < NC; k++) {
        TerChunk *C = &T->ch[k];
        long lu = C->nearF > C->seen ? C->nearF : C->seen;
        if (C->tex && TER_FRAME - lu > 300) {
            texPut((SDL_Texture *)C->tex);
            C->tex = NULL;
        }
        if (C->npx && TER_FRAME - lu > 30) terStageDrop(C);
        if (C->otex && (TER_FRAME - C->seen > 2 || perf_now() - C->fade0 > TER_FADE)) {
            texPut((SDL_Texture *)C->otex);
            C->otex = NULL;
        }
        if (C->rb && TER_FRAME - lu > 300) {
            rtDel(C->rb);
            C->rb = 0;
        }
        if (C->grk && TER_FRAME - lu > 300) {
            for (int g = 0; g < 8; g++) {
                if (C->grb[g]) rtDel(C->grb[g]);
                C->grb[g] = 0;
                C->grn[g] = 0;
            }
            C->grk = 0;
        }
        if (C->gr && TER_FRAME - lu > 600) {
            free(C->gr);
            C->gr = NULL;
            C->ngr = 0;
        }
    } /* 풀 포기 자료도 오래 안 보이면 놓음 (다시 오면 같은 씨앗으로 다시 만듦) */
    T3_GROUND = -1;
    T3_FR = 0;
    for (int q = 0; q < nFBX; q++) LOD[FBX[q]] = 0;
    {
        double q0 = perf_now();
        terGrass(T, LOD, al);
        TT[4] += perf_now() - q0;
    }
}

/* 기본 그리기: 모델 (가운데 P · 반지름 R) 의 꼭대기까지 눈에서 보이는 선을 지형이 막으면 1 */
static int terHides(const double *P, double R) {
    double top[3] = {P[0], P[1] + R, P[2]};
    for (int t = 0; t < nTERS; t++) {
        Terra *T = TERS[t];
        if (!T->o || T->o->dead || T->o->off) continue;
        if (ter_occluded(T, C3E, top)) return 1;
    }
    return 0;
}

static int CAVE_CAM; /* 눈이 동굴 (파낸 공기) 안 */

/* 동굴 조각이 눈에서 보이는지 — 고른 점 (공기 쪽) 중 하나라도 바위에 막히지 않으면 보임 · 밖에서는 하늘빛이 닿는
 * 조각만 · 눈이 0.25 넘게 움직이거나 동굴이 바뀌면 다시 잼 */
static int caveVis(Model3 *md) {
    double d[3] = {C3E[0] - md->cvEye[0], C3E[1] - md->cvEye[1], C3E[2] - md->cvEye[2]};
    /* 멀리서는 덜 자주 잼: 다시 재는 거리 = max(0.25, 조각까지 거리 × 3 %) · 동굴 밖에서 150 넘게 떨어진 조각 = 입구
     *   조각만 보임 (광선 없이)
     *   멀리 있는 동굴 (기차 예제의 터널) 이 매 프레임 조각마다 수 km 광선을 쏘던 것 */
    double cc[3] = {0, 0, 0};
    for (int k = 0; k < md->ncvs; k++)
        for (int q = 0; q < 3; q++) cc[q] += md->cvs[k][q] / md->ncvs;
    for (int q = 0; q < 3; q++) cc[q] -= C3E[q];
    double dd = md->ncvs ? sqrt(dot3(cc, cc)) : 0, tol = fmax(0.25, dd * 0.03);
    /* 눈이 동굴 안팎을 오가면 다시 잼 — 밖에서 잰 「입구 보임」 을 터널 안에서 그대로 써 지형이 한 프레임씩 번쩍이던
     * 것 */
    if (md->cvVer == CAVE_VER && md->cvCam == CAVE_CAM && d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < tol * tol)
        return md->cvVis;
    if (md->ncvs && !CAVE_CAM && dd > 150) {
        md->cvVis = md->cvsky > 0.5f;
        md->cvVer = CAVE_VER;
        md->cvCam = CAVE_CAM;
        memcpy(md->cvEye, C3E, sizeof md->cvEye);
        return md->cvVis;
    }
    int vis = 0;
    /* 눈이 조각 가까이 (고른 점 상자 + 상자 크기의 절반) 면 언제나 보임 — 큰 방에서 고른 점이 모두 기둥 · 벽 뒤에
     * 있어 바로 앞 조각이 빠지던 것 */
    if (md->ncvs) {
        double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300}, sp = 0;
        for (int k = 0; k < md->ncvs; k++)
            for (int a = 0; a < 3; a++) {
                lo[a] = fmin(lo[a], md->cvs[k][a]);
                hi[a] = fmax(hi[a], md->cvs[k][a]);
            }
        for (int a = 0; a < 3; a++) sp = fmax(sp, hi[a] - lo[a]);
        vis = 1;
        for (int a = 0; a < 3; a++)
            if (C3E[a] < lo[a] - sp * 0.5 - 1 || C3E[a] > hi[a] + sp * 0.5 + 1) vis = 0;
    }
    for (int k = 0; k < md->ncvs && !vis; k++) {
        double p[3] = {md->cvs[k][0], md->cvs[k][1], md->cvs[k][2]};
        vis = !cave_blocked(C3E, p);
    }
    md->cvVis = vis;
    md->cvVer = CAVE_VER;
    md->cvCam = CAVE_CAM;
    memcpy(md->cvEye, C3E, sizeof md->cvEye);
    return vis;
}

/* ---- 붙박이 모델 (GL · Sodium 식 2 단계): 모델 (부분) 꼭짓점은 모델 공간으로 GPU 에 한 번 · 매 프레임은 자리 · 회전
 *   · 크기 · 색만 넘김
 *   CPU 가 나무 꼭짓점을 매 프레임 돌리고 · 투영하고 · 삼각형마다 빛을 재던 것을 없앰 — 빛 (해 · 둘레) · 부드러운
 *     음영 · 안개 · 물 흐림은 셰이더가 같은 식으로
 *   원래 길: 빛 오브젝트 · optix 빛 · 반투명 · 소프트바디 · 동굴 조각 · 바닥 판 · 수면 · setBlob · 그리기 범위
 *     (setRenderMode) · JDH_NORETAIN=1 */
/* fp = 배열 자리 · 개수 지문 · stab = 내용이 안 바뀐 프레임 수 */
typedef struct {
    const Model3 *md;
    long fr;
    unsigned key;
    int np, thin;
    unsigned *buf;
    int *n;
    unsigned long long fp;
    int stab;
    int cv;
    unsigned ab;
    int an;
} MCe; /* ab · an = 부분을 모두 이은 버퍼 (부분 색이 다 같을 때 한 번에) */

enum { MCN = 4096 };

static MCe MC[MCN];

typedef struct {
    Obj *o;
    const Model3 *md;
} RHOe;

static RHOe *RHO;
static int capRHO;
static long RT_NM;

/* 64 비트 낱말 단위 (바이트마다 하던 것보다 약 8 배 빠름) */
static unsigned long long mcMix(unsigned long long k, const void *p, size_t L) {
    const unsigned char *b = (const unsigned char *)p;
    size_t i = 0;
    for (; i + 8 <= L; i += 8) {
        unsigned long long w;
        memcpy(&w, b + i, 8);
        k = (k ^ w) * 0x100000001b3ULL;
        k ^= k >> 29;
    }
    for (; i < L; i++) k = (k ^ b[i]) * 0x100000001b3ULL;
    return k;
}

static unsigned mcHash(const Model3 *md) {
    unsigned long long k = 1469598103934665603ULL;
    k = mcMix(k, md->v, sizeof(double) * 3 * (size_t)md->nv);
    for (int p = 0; p < md->np; p++) {
        const Part3 *pt = &md->p[p];
        k = (k ^ (unsigned)pt->ntri) * 0x100000001b3ULL;
        k = mcMix(k, pt->t, sizeof(int) * 3 * (size_t)pt->ntri);
        if (pt->uv) k = mcMix(k, pt->uv, sizeof(float) * 6 * (size_t)pt->ntri);
        else k = (k ^ 7u) * 0x100000001b3ULL;
        if (pt->nrm) k = mcMix(k, pt->nrm, sizeof(float) * 9 * (size_t)pt->ntri);
        else k = (k ^ 11u) * 0x100000001b3ULL;
    }
    return (unsigned)(k ^ (k >> 32)) | 1;
}
