/* r04c_grass.c — 풀 · 구멍
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void terGrass(Terra *T, const int *LOD, int al) {
    if (!T->ng) return;
    /* 먼 풀: near (setGrassRange · 기본 50) 안은 빽빽하게 · 그 너머 range (GL 8 배 · 기본 그리기 3 배) 까지는 거리²
     *   에 맞춰 포기를 줄이고 넓게 (땅을 덮는 정도는 그대로)
     *   빽빽한 반지름 r0 은 프레임 한도에 맞춰 저절로 줄어듦 (지난 프레임에 그릴 포기 수 → 다음 r0) */
    double gnr = T->grange > 0 ? T->grange : 50, range = gnr;
    if (OJE_RMODE && OJE_RDIST > 0) {
        range = fmin(range, OJE_RDIST);
        gnr = fmin(gnr, range);
    }
    /* 풀잎은 가까이 (setGrassRange 안) 만 그림 · 그 너머는 땅을 풀색으로 칠함 (terDraw C->gf) — 한도를 넘으면 r0 이
     * 줄고 풀색도 따라 당겨짐 */
    /* 빽빽한 반지름은 지형 모두에 하나 (GK × 각 지형의 setGrassRange) — 지형마다 한도를 나누면 바이옴 경계를 넘을 때
     * 몫이 뒤바뀌며 풀이 깜빡였음 */
    static long gFrame = -1;
    static double GK = 1, GQ = 1, gLast, gGenMs;
    static long gDemPrev, gDemCur;
    static int gBud;
    if (gFrame != TER_FRAME) {
        gFrame = TER_FRAME;
        /* 풀 품질 0.15 ~ 1: 프레임이 느리면 (40ms 넘음) 한도를 줄이고 빠르면 (25ms 아래) 되돌림 */
        double now = perf_now(), dt = gLast > 0 ? now - gLast : 16;
        gLast = now;
        /* 풀 조각 만들기 · 올리기는 프레임마다 약 2 ms 까지 (새 조각이 한꺼번에 들어올 때 한 프레임이 길어지던 끊김)
         * */
        gGenMs = 0;
        if (dt > 40 && dt < 2000) GQ = fmax(0.15, GQ * 0.95);
        else if (dt < 25) GQ = fmin(1, GQ * 1.03);
        {
            static int gq1 = -1;
            if (gq1 < 0) gq1 = getenv("JDH_GQ1") != NULL;
            if (gq1) GQ = 1;
        }
        /* 넉넉한 사이 (한도의 0.6 ~ 1.1) 는 그대로 · 바뀔 때는 프레임마다 2 % 까지 (넘침이 크면 10 %) */
        double b0 = (GLON ? 48000 : 3000) * GQ, tg = GK;
        if (gDemCur > 1.1 * b0) tg = fmax(0.04, GK * sqrt(0.95 * b0 / (double)gDemCur));
        else if (gDemCur < 0.6 * b0) tg = fmin(1, GK * 1.1);
        GK = tg < GK ? fmax(tg, GK * (gDemCur > 2 * b0 ? 0.9 : 0.98)) : fmin(tg, GK * 1.02);
        /* GPU: 한도의 2 배까지는 그대로 그림 (안전 한도만) */
        gDemPrev = gDemCur;
        gDemCur = 0;
        gBud = (int)(b0 * (GLON ? 2 : 1.5));
    }
    (void)gDemPrev;
    double r0 = fmax(2, gnr * GK);
    range = r0;
    T->gr0 = r0;
    long demand = 0;
    for (int g = 0; g < 8; g++) {
        TerGrass *G = &T->G[g];
        if (!(G->dens > 0) || G->tex) continue;
        int w, h;
        unsigned char *px = ter_grass_px(G, &w, &h);
        if (!px) continue;
        G->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
        if (G->tex) {
            unsigned char *bl = rgbBleed(px, w, h);
            SDL_UpdateTexture(G->tex, NULL, bl ? bl : px, w * 4);
            free(bl);
            SDL_SetTextureBlendMode(G->tex, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(G->tex, SDL_ScaleModeLinear);
        }
    }
    int NC = T->cnx * T->cnz;
    static int *ord;
    static double *od;
    static int capO;
    if (capO < NC) {
        capO = NC;
        ord = jb_realloc(ord, sizeof(int) * NC);
        od = jb_realloc(od, sizeof(double) * NC);
    }
    int no = 0;
    for (int k = 0; k < NC; k++) {
        if (!LOD[k]) continue;
        int cx = k % T->cnx, cz = k / T->cnx;
        TerChunk *C = &T->ch[k];
        int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja;
        if (cw > TER_CH) cw = TER_CH;
        if (chh > TER_CH) chh = TER_CH;
        double lo[3] = {T->lo[0] + ia * T->dx, T->lo[1] + C->ymin, T->lo[2] + ja * T->dz},
               hi[3] = {T->lo[0] + (ia + cw) * T->dx, T->lo[1] + C->ymax + 2, T->lo[2] + (ja + chh) * T->dz}, cp[3];
        for (int a = 0; a < 3; a++) cp[a] = fmax(lo[a], fmin(hi[a], C3E[a]));
        double d = sqrt((cp[0] - C3E[0]) * (cp[0] - C3E[0]) + (cp[1] - C3E[1]) * (cp[1] - C3E[1]) +
                        (cp[2] - C3E[2]) * (cp[2] - C3E[2]));
        if (d > range) continue;
        int at = no++;
        while (at > 0 && od[at - 1] > d) {
            od[at] = od[at - 1];
            ord[at] = ord[at - 1];
            at--;
        }
        od[at] = d;
        ord[at] = k;
    }
    int budget = gBud;
    double t = SDL_GetTicks() / 1000.0, wx = T->gwind[0], wz = T->gwind[1], wl = sqrt(wx * wx + wz * wz), wk = T->gwk;
    if (wl > 1e-9) {
        wx /= wl;
        wz /= wl;
    } else {
        wx = 1;
        wz = 0;
    }
    double hw = C3W / 2 / C3f, hh = C3H / 2 / C3f;
    /* 풀잎을 GPU 에 올려 둠 (조각 · 풀 종류마다 한 번) · 바람 · 거리 줄임은 셰이더 — CPU 는 조각만 고름 */
    int rtG = rtOK() && al == 255 && !getenv("JDH_NOGRT");
    unsigned gkey = 0;
    if (rtG) {
        float kk[4] = {(float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2], (float)CAM3.amb};
        gkey = 2166136261u;
        const unsigned char *kb = (const unsigned char *)kk;
        for (int q = 0; q < 16; q++) gkey = (gkey ^ kb[q]) * 16777619u;
        gkey = (gkey ^ (unsigned)T->gver * 7919u ^ (unsigned)T->gmod * 104729u ^ WO_GEN * 2246822519u) * 16777619u;
    }
    /* 풀잎 = 잘라내는 텍스쳐 (알파 0 / 1) — GL 에서 텍스쳐끼리 묶임 (풀 종류가 여럿이어도 그리기 호출이 늘지 않음) */
    T3_SM = 0;
    T3_IMG = NULL;
    T3_GROUND = -1;
    T3_WS = 0;
    T3_RTR = 0;
    T3_FR = 2;
    for (int q = 0; q < no; q++) {
        int k = ord[q], cx = k % T->cnx, cz = k / T->cnx;
        TerChunk *C = &T->ch[k];
        /* 조각마다 한 번만 만듦 (거리에 따라 다시 만들던 것이 끊김의 원인) */
        if (!C->gr || C->gver != C->ver || C->ggen != T->gver || C->gfr < 0.999) {
            /* 이번 프레임 몫을 다 씀: 있던 것은 그대로 그리고 · 없는 것은 다음 프레임 (가까운 조각부터) */
            if (gGenMs > GGEN_MS && q > 0) {
                if (!C->gr) continue;
            } else {
                double fr = 1, sk0 = perf_now();
                free(C->gr);
                C->gr = NULL;
                C->ngr = ter_grass_gen(T, cx, cz, &C->gr, fr);
                double el = perf_now() - sk0;
                SPK[1] += el;
                SPKN[1]++;
                gGenMs += el;
                C->gver = C->ver;
                C->ggen = T->gver;
                C->gfr = (float)fr;
            }
        }
        if (!C->ngr) continue;
        if (rtG) {
            unsigned key = (gkey ^ (unsigned)C->ver * 2654435761u) * 16777619u;
            /* 몫을 다 씀: 전에 올린 것을 그대로 (빛이 바뀐 경우 한두 프레임 늦게) */
            if (C->grk != key && gGenMs > GGEN_MS && q > 0) {
                if (!C->grk) continue;
            } else if (C->grk != key) {
                double sk0 = perf_now();
                static RV *GB;
                static int capG;
                if (capG < C->ngr * 12) {
                    capG = C->ngr * 12 + 1024;
                    GB = jb_realloc(GB, sizeof(RV) * capG);
                }
                for (int g = 0; g < 8; g++) {
                    TerGrass *G = &T->G[g];
                    int nv = 0;
                    float hm = 0;
                    if (!(G->dens > 0)) {
                        if (C->grb[g]) rtDel(C->grb[g]);
                        C->grb[g] = 0;
                        C->grn[g] = 0;
                        continue;
                    }
                    for (int pass = 0; pass < 2; pass++)
                        for (int i = 0; i < C->ngr; i++) {
                            const float *o = C->gr + i * TER_GRF;
                            if ((int)o[6] != g) continue;
                            double gm[3], gs;
                            ter_grass_mod(T, G, (o[0] - T->lo[0]) / T->dx, (o[2] - T->lo[2]) / T->dz, gm, &gs);
                            if (gs < 0.05) continue;
                            double h = o[3] * fmin(gs, 4);
                            if (!pass) {
                                if (h > hm) hm = (float)h;
                                continue;
                            }
                            int ii = (int)((o[0] - T->lo[0]) / T->dx + 0.5),
                                jj = (int)((o[2] - T->lo[2]) / T->dz + 0.5);
                            if (ii < 0) ii = 0;
                            if (jj < 0) jj = 0;
                            if (ii >= T->nx) ii = T->nx - 1;
                            if (jj >= T->nz) jj = T->nz - 1;
                            const float *nn = T->n[(size_t)jj * T->nx + ii];
                            double nd[3] = {nn[0], nn[1], nn[2]},
                                   li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nd, CAM3.light));
                            li = fmin(1.25, li * 1.05);
                            Uint8 cr = (Uint8)fmin(255, 255 * li * gm[0]), cg = (Uint8)fmin(255, 255 * li * gm[1]),
                                  cb = (Uint8)fmin(255, 255 * li * gm[2]);
                            Uint8 ph = (Uint8)fmin(255, fmax(0, o[7] / 6.2831853 * 255 + 0.5)),
                                  hq = (Uint8)fmin(255, h / fmax(hm, 1e-6) * 255 + 0.5);
                            double hr = hq / 255.0 * hm, w2 = hr * 0.45;
                            /* 벽 풀: 끝이 벽 바깥으로 */
                            double tx_ = o[9] * hr, tz_ = o[10] * hr,
                                   ty_ = hr * sqrt(fmax(0.2, 1 - o[9] * o[9] - o[10] * o[10]));
                            for (int pl = 0; pl < 2; pl++) {
                                double ux = pl ? -o[5] : o[4], uz = pl ? o[4] : o[5];
                                double P[4][3] = {{o[0] - ux * w2, o[1], o[2] - uz * w2},
                                                  {o[0] + ux * w2, o[1], o[2] + uz * w2},
                                                  {o[0] + tx_ + ux * w2, o[1] + ty_, o[2] + tz_ + uz * w2},
                                                  {o[0] + tx_ - ux * w2, o[1] + ty_, o[2] + tz_ - uz * w2}};
                                static const float UU[4][2] = {
                                    {0.02f, 0.99f}, {0.98f, 0.99f}, {0.98f, 0.01f}, {0.02f, 0.01f}};
                                static const int ID[6] = {0, 1, 2, 0, 2, 3};
                                for (int e = 0; e < 6; e++) {
                                    RV *v = &GB[nv++];
                                    int c = ID[e];
                                    v->x = WOF(P[c][0], 0);
                                    v->y = (float)P[c][1];
                                    v->z = WOF(P[c][2], 2);
                                    v->l[0] = cr;
                                    v->l[1] = cg;
                                    v->l[2] = cb;
                                    v->l[3] = 255;
                                    v->u = UU[c][0];
                                    v->v = UU[c][1];
                                    v->g[0] = ph;
                                    v->g[1] = hq;
                                    v->g[2] = v->g[3] = 0;
                                }
                            }
                        }
                    if (nv) C->grb[g] = rtUp(C->grb[g], GB, nv);
                    else if (C->grb[g]) {
                        rtDel(C->grb[g]);
                        C->grb[g] = 0;
                    }
                    C->grn[g] = nv;
                    C->grh[g] = hm;
                }
                C->grk = key;
                gGenMs += perf_now() - sk0;
            }
            if (budget <= 0) {
                demand += C->ngr;
                continue;
            }
            double tt = fmod(t, 3600.0);
            for (int g = 0; g < 8; g++) {
                if (!C->grn[g] || !C->grb[g] || !T->G[g].tex) continue;
                if (nRIT >= capRIT) {
                    capRIT = capRIT ? capRIT * 2 : 256;
                    RIT = jb_realloc(RIT, sizeof(RItem) * capRIT);
                }
                RItem *R = &RIT[nRIT++];
                memset(R, 0, sizeof *R);
                R->buf = C->grb[g];
                R->n = C->grn[g];
                R->t = (SDL_Texture *)T->G[g].tex;
                R->md = 2;
                R->cut = 1;
                R->col[0] = R->col[1] = R->col[2] = R->col[3] = 1;
                R->S[0] = C->grh[g];
                R->S[1] = (float)range;
                R->S[2] = (float)tt;
                R->P[0] = (float)wx;
                R->P[1] = (float)wz;
                R->P[2] = (float)wk;
                R->M[0] = R->M[4] = R->M[8] = 1;
                R->sky = 1;
                R->uv[1] = R->uv[3] = 1;
            }
            {
                int ia = cx * TER_CH, ja = cz * TER_CH;
                for (int q = 0; q < 8; q++) {
                    double wq[3] = {T->lo[0] + (ia + (q & 1 ? TER_CH : 0)) * T->dx,
                                    T->lo[1] + (q & 2 ? C->ymax + 3 : C->ymin),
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
            budget -= C->ngr;
            demand += C->ngr;
            continue;
        }
        if (!GLON) { /* 언덕 뒤에 숨은 조각 (가운데 꼭대기가 가려짐) */
            int ia = cx * TER_CH, ja = cz * TER_CH;
            double top[3] = {T->lo[0] + (ia + TER_CH / 2.0) * T->dx, T->lo[1] + C->ymax + 1,
                             T->lo[2] + (ja + TER_CH / 2.0) * T->dz};
            if (ter_occluded(T, C3E, top)) continue;
        }
        for (int i = 0; i < C->ngr; i++) {
            const float *o = C->gr + i * TER_GRF;
            TerGrass *G = &T->G[(int)o[6]];
            if (!(G->dens > 0)) continue;
            double b[3] = {o[0], o[1], o[2]}, e[3] = {b[0] - C3E[0], b[1] - C3E[1], b[2] - C3E[2]},
                   d = sqrt(dot3(e, e));
            if (d > range) continue;
            double pk = 1;
            /* 끝에서 낮아지며 사라짐 (그 자리는 풀색 땅) */
            double h = o[3] * (d > 0.75 * range ? (range - d) / (0.25 * range) : 1);
            if (h < 0.02) continue;
            double cz2 = dot3(e, C3F);
            if (cz2 < NEAR3 - h) continue;
            double cx2 = dot3(e, C3R), cy2 = dot3(e, C3U), mz = fmax(cz2, NEAR3);
            if (fabs(cx2) > mz * hw + h * 1.5 || cy2 > mz * hh + h * 1.5 || cy2 < -mz * hh - h * 1.5) continue;
            int ii = (int)((b[0] - T->lo[0]) / T->dx + 0.5), jj = (int)((b[2] - T->lo[2]) / T->dz + 0.5);
            if (ii < 0) ii = 0;
            if (jj < 0) jj = 0;
            if (ii >= T->nx) ii = T->nx - 1;
            if (jj >= T->nz) jj = T->nz - 1;
            /* setGrassColor · tintGrass · scaleGrass */
            double gm[3], gs;
            ter_grass_mod(T, G, (b[0] - T->lo[0]) / T->dx, (b[2] - T->lo[2]) / T->dz, gm, &gs);
            if (gs < 0.05) continue;
            h *= fmin(gs, 4);
            const float *nn = T->n[(size_t)jj * T->nx + ii];
            double nd[3] = {nn[0], nn[1], nn[2]}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nd, CAM3.light));
            li = fmin(1.25, li * 1.05);
            SDL_Color col = {(Uint8)fmin(255, 255 * li * gm[0]), (Uint8)fmin(255, 255 * li * gm[1]),
                             (Uint8)fmin(255, 255 * li * gm[2]), (Uint8)al};
            if (budget <= 0) {
                demand++;
                continue;
            }
            SDL_Texture *gtx = (SDL_Texture *)G->tex;
            double ua = 0.02, ub = 0.98;
            if (!GLON) { /* 기본 그리기 밉맵: 화면에서 작은 포기는 줄인 풀잎 그림 (반짝임 · 자글거림 없게) */
                double spx = h * C3f / fmax(d, 1e-3);
                int L = spx < 5 ? 3 : spx < 12 ? 2 : spx < 28 ? 1 : 0;
                if (L) {
                    if (!G->texL[L - 1]) {
                        int pw, ph;
                        unsigned char *px = ter_grass_px(G, &pw, &ph);
                        if (px) {
                            unsigned char *bl = rgbBleed(px, pw, ph);
                            G->texL[L - 1] = pxTexLod(bl ? bl : px, pw, ph, L);
                            free(bl);
                        }
                    }
                    if (G->texL[L - 1]) gtx = (SDL_Texture *)G->texL[L - 1];
                }
            } /* 한도를 넘은 것은 세기만 (다음 프레임 r0) */
            /* 줄인 만큼 넓게 (4 배까지) */
            double sway = wk * h * (0.6 * sin(t * 1.9 + o[7]) + 0.4 * sin(t * 3.1 + o[7] * 1.7)),
                   w2 = h * 0.45 * fmin(4, 1 / sqrt(pk));
            /* 벽 풀: 끝이 벽 바깥으로 */
            double top[3] = {b[0] + wx * sway + o[9] * h, b[1] + h * sqrt(fmax(0.2, 1 - o[9] * o[9] - o[10] * o[10])),
                             b[2] + wz * sway + o[10] * h};
            /* 먼 포기 = 눈을 향한 판 하나 (삼각형 반) · 가까우면 엇갈린 판 둘 */
            int npl = d > r0 * 1.2 ? 1 : 2;
            double fx_ = -e[2], fz_ = e[0], fl_ = sqrt(fx_ * fx_ + fz_ * fz_) + 1e-9;
            fx_ /= fl_;
            fz_ /= fl_;
            if (npl == 1) w2 *= 1.25;
            for (int pl = 0; pl < npl; pl++) {
                double ux = npl == 1 ? fx_ : pl ? -o[5] : o[4], uz = npl == 1 ? fz_ : pl ? o[4] : o[5];
                double p0[3] = {b[0] - ux * w2, b[1], b[2] - uz * w2}, p1[3] = {b[0] + ux * w2, b[1], b[2] + uz * w2},
                       p2[3] = {top[0] + ux * w2, top[1], top[2] + uz * w2},
                       p3[3] = {top[0] - ux * w2, top[1], top[2] - uz * w2};
                CV v0 = terCV(p0, ua, 0.99), v1 = terCV(p1, ub, 0.99), v2 = terCV(p2, ub, 0.01),
                   v3 = terCV(p3, ua, 0.01);
                T3_YMAX = (float)top[1];
                triEmit(v0, v1, v2, col, gtx, NULL);
                triEmit(v0, v2, v3, col, gtx, NULL);
            }
            budget--;
            demand++;
        }
    }
    T3_FR = 0;
    T->gdem = (double)demand;
    T->gfr = TER_FRAME;
    gDemCur += demand;
    gBud = budget;
}

/* 동굴 입구 칸: 지형 칸을 동굴 칸 크기의 반쯤으로 잘게 나누어 땅 겉 바로 아래가 파이지 않은 작은 삼각형만 그림
 * (지형과 같은 텍스쳐 · 빛) */
/* 동굴 입구 칸의 높이 · 법선 · 파임 값 기억 — cave_surf_val 을 매 프레임 칸마다 81 번 부르던 것 (숲 터널 근처
 *   프레임에 최대 16 ms)
 *   열쇠 = 지형 · 칸 · 나눔 수 · 조각 ver · CAVE_VER · JDH_NOHOLECACHE=1 = 매번 셈 */
typedef struct {
    const Terra *T;
    int ii, jj, SS, cver, kver;
    float y[81], n[81][3], F[81];
} HoleC;

static HoleC *HCT[8192];

static HoleC *holeGet(Terra *T, int ii, int jj, int SS, int cver, double cs, int hole) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOHOLECACHE") != NULL;
    unsigned h = ((unsigned)(uintptr_t)T * 2654435761u ^ (unsigned)ii * 73856093u ^ (unsigned)jj * 19349663u) & 8191;
    HoleC *c = HCT[h];
    if (!off && c && c->T == T && c->ii == ii && c->jj == jj && c->SS == SS && c->cver == cver && c->kver == CAVE_VER)
        return c;
    if (!c) c = HCT[h] = jb_calloc(sizeof(HoleC));
    c->T = T;
    c->ii = ii;
    c->jj = jj;
    c->SS = SS;
    c->cver = cver;
    c->kver = CAVE_VER;
    for (int b = 0; b <= SS; b++)
        for (int a = 0; a <= SS; a++) {
            double fi = ii + (double)a / SS, fj = jj + (double)b / SS, x = T->lo[0] + fi * T->dx,
                   z = T->lo[2] + fj * T->dz, y = 0, nn[3] = {0, 1, 0};
            ter_at(T, x, z, &y, nn);
            int k = b * 9 + a;
            c->y[k] = (float)y;
            for (int q = 0; q < 3; q++) c->n[k][q] = (float)nn[q];
            c->F[k] = (float)(hole ? cave_surf_val(T, x, z) - 0.35 * cs : -1);
        }
    return c;
}

static void terHoleBlock(Terra *T, int ia, int ja, int cw, int chh, double tr, int i0, int j0, int i1, int j1,
                         SDL_Color col, SDL_Texture *tex, int nLO, Obj **LO) {
    double cs = cave_min_cs(T);
    int S = cs > 0 ? (int)ceil(fmax(T->dx, T->dz) / (cs * 0.5)) : 1;
    if (S < 1) S = 1;
    if (S > 8) S = 8;
    for (int jj = j0; jj < j1; jj++)
        for (int ii = i0; ii < i1; ii++) {
            int hole = T->hole[(size_t)jj * (T->nx - 1) + ii];
            int SS = hole ? S : 1;
            int cver = T->ch[(jj / TER_CH) * T->cnx + ii / TER_CH].ver;
            const HoleC *hc = holeGet(T, ii, jj, SS, cver, cs, hole);
            CV V[9][9];
            double W[9][9][3], F[9][9];
            for (int b = 0; b <= SS; b++)
                for (int a = 0; a <= SS; a++) {
                    double fi = ii + (double)a / SS, fj = jj + (double)b / SS, x = T->lo[0] + fi * T->dx,
                           z = T->lo[2] + fj * T->dz;
                    int k_ = b * 9 + a;
                    double y = hc->y[k_], nn[3] = {hc->n[k_][0], hc->n[k_][1], hc->n[k_][2]};
                    F[b][a] =
                        hc->F[k_]; /* 조금 덜 잘라 입구 가장자리를 지형이 살짝 덮음 (동굴 천장 끝과 틈이 안 보이게) */
                    double *w = W[b][a];
                    w[0] = x;
                    w[1] = y;
                    w[2] = z;
                    CV *v = &V[b][a];
                    memset(v, 0, sizeof *v);
                    double d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]};
                    v->c[0] = dot3(d, C3R);
                    v->c[1] = dot3(d, C3U);
                    v->c[2] = dot3(d, C3F);
                    v->u = (0.5 + (fi - ia) / cw * (tr - 1)) / tr;
                    v->v = (0.5 + (fj - ja) / chh * (tr - 1)) / tr;
                    double li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)), l3[3] = {li, li, li};
                    for (int L = 0; L < nLO; L++) {
                        Obj *lo = LO[L];
                        double e[3] = {lo->pos[0] - w[0], lo->pos[1] - w[1], lo->m3->z - w[2]}, ee = dot3(e, e),
                               el = sqrt(ee);
                        double f = el < 1e-9 ? 1 : fmax(0, dot3(nn, e) / el);
                        f *= lo->m3->lightK / (1 + ee / 16);
                        for (int q = 0; q < 3; q++) l3[q] += f * lo->m3->lightC[q];
                    }
                    if (nOLV) {
                        float tv[OPX_MAX];
                        if (OPX_RT) opxVisPt(w, nn, tv);
                        opxAdd(w, nn, OPX_RT ? tv : NULL, l3);
                    }
                    for (int q = 0; q < 3; q++) v->l[q] = (float)l3[q];
                }
            for (int b = 0; b < SS; b++)
                for (int a = 0; a < SS; a++) {
                    int tri[2][3][2] = {{{a, b}, {a, b + 1}, {a + 1, b}}, {{a + 1, b}, {a, b + 1}, {a + 1, b + 1}}};
                    for (int t = 0; t < 2; t++) {
                        const double *A_ = W[tri[t][0][1]][tri[t][0][0]], *B_ = W[tri[t][1][1]][tri[t][1][0]],
                                     *C_ = W[tri[t][2][1]][tri[t][2][0]];
                        double e1[3] = {B_[0] - A_[0], B_[1] - A_[1], B_[2] - A_[2]},
                               e2[3] = {C_[0] - A_[0], C_[1] - A_[1], C_[2] - A_[2]}, nn[3],
                               toE[3] = {C3E[0] - A_[0], C3E[1] - A_[1], C3E[2] - A_[2]};
                        cross3(e1, e2, nn);
                        if (dot3(nn, toE) <= 0) continue;
                        T3_YMAX = (float)fmax(A_[1], fmax(B_[1], C_[1]));
                        CV P[3];
                        double f[3];
                        for (int e = 0; e < 3; e++) {
                            P[e] = V[tri[t][e][1]][tri[t][e][0]];
                            f[e] = F[tri[t][e][1]][tri[t][e][0]];
                        }
                        if (f[0] <= 0 && f[1] <= 0 && f[2] <= 0) {
                            triEmit(P[0], P[1], P[2], col, tex, NULL);
                            continue;
                        }
                        if (f[0] > 0 && f[1] > 0 && f[2] > 0) continue;
                        CV O[4];
                        int no = 0; /* 파인 곳 (f > 0) 을 잘라냄 — 경계 = f 가 0 인 선 (변 위에서 선형) */
                        for (int e = 0; e < 3; e++) {
                            int g = (e + 1) % 3;
                            if (f[e] <= 0) O[no++] = P[e];
                            if ((f[e] <= 0) != (f[g] <= 0)) O[no++] = cvLerp(&P[e], &P[g], f[e] / (f[e] - f[g]));
                        }
                        for (int e = 1; e + 1 < no; e++) triEmit(O[0], O[e], O[e + 1], col, tex, NULL);
                    }
                }
        }
}
