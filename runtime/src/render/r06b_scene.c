/* r06b_scene.c — 3D 장면 그리기 (render3dIn)
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void render3dIn(DrawList *dl) {
    RT_MTL = RT_PB = 0;
    RO_N = 0;
    if (!gfx_oje()) return;
    /* 개체 한도 (꼭짓점 · 지난 프레임) */
    if (!MIRP) {
        if (LODB < 0) {
            const char *e = getenv("JDH_LODBUD");
            LODB = e ? atol(e) : -2;
        }
        long bud = LODB == -2 ? (GLON ? 600000 : 150000) : LODB;
        LODCp = LODC;
        LODC = 0;
        if (bud <= 0) LODK = 1;
        else if (LODCp > bud) LODK = fmin(8, LODK * (1 + 0.15 * fmin(1, LODCp / bud - 1) + 0.02));
        else if (LODCp < 0.7 * bud) LODK = fmax(1, LODK / 1.03);
    }
    int w, h;
    pixSize(&w, &h);
    C3W = w;
    C3H = h;
    memcpy(C3E, CAM3.eye, sizeof C3E);
    /* YunMint setZoom */
    if (CAM3.zoom > 0 && CAM3.zoom != 1)
        for (int q = 0; q < 3; q++) C3E[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;
    double up[3] = {0, 1, 0};
    for (int q = 0; q < 3; q++) C3F[q] = CAM3.at[q] - CAM3.eye[q];
    norm3(C3F);
    cross3(C3F, up, C3R);
    if (dot3(C3R, C3R) < 1e-12) {
        double z[3] = {0, 0, -1};
        cross3(C3F, z, C3R);
    }
    norm3(C3R);
    cross3(C3R, C3F, C3U);
    /* YunMint rotateCam 의 z */
    if (CAM3.roll != 0) {
        double r = CAM3.roll * D2R, cr = cos(r), sr = sin(r);
        for (int q = 0; q < 3; q++) {
            double R = C3R[q], U = C3U[q];
            C3R[q] = R * cr + U * sr;
            C3U[q] = U * cr - R * sr;
        }
    }
    C3f = (h / 2.0) / tan(CAM3.fov * D2R / 2);
    if (MIRP) { /* 거울 건너편 카메라: 눈 · 축을 거울 면에 비춤 (같은 화면 자리에 비친 장면이 그려짐) */
        const double *N = MPW;
        double e = dot3(N, C3E) - N[3];
        for (int q = 0; q < 3; q++) C3E[q] -= 2 * e * N[q];
        double *A[3] = {C3R, C3U, C3F};
        for (int k = 0; k < 3; k++) {
            double t = dot3(N, A[k]);
            for (int q = 0; q < 3; q++) A[k][q] -= 2 * t * N[q];
        }
        MPC[0] = dot3(N, C3R);
        MPC[1] = dot3(N, C3U);
        MPC[2] = dot3(N, C3F);
        MPC[3] = dot3(N, C3E) - N[3] - 1e-3;
        /* (최적화) 거울이 차지하는 화면 칸 (거울 면 위 점은 비친 눈에서도 같은 자리) — 이 칸 밖이나 거울 뒤쪽 물체는
         * 거울 그림에 안 넣음 */
        MBBon = !getenv("JDH_NOMIRCULL");
        MBB[0] = MBB[1] = 1e30;
        MBB[2] = MBB[3] = -1e30;
        for (int k = -1; k < nMIRS && MBBon; k++) {
            const Obj *mo = k < 0 ? (const Obj *)MIRO : (const Obj *)MIRS[k];
            if (!mo || !mo->m3 || !mo->m3->model) {
                MBBon = 0;
                break;
            }
            Model3 *mm = mo->m3->model;
            if (mm->rad <= 0) {
                double r = 1e-9;
                for (int q = 0; q < mm->nv; q++) r = fmax(r, sqrt(dot3(mm->v[q], mm->v[q])));
                mm->rad = r;
            }
            double R = mm->rad * fmax(fabs(mo->scale[0]), fmax(fabs(mo->scale[1]), fabs(mo->m3->sz))),
                   d[3] = {mo->pos[0] - C3E[0], mo->pos[1] - C3E[1], mo->m3->z - C3E[2]};
            double cz = dot3(d, C3F);
            if (cz < R + NEAR3) {
                MBBon = 0;
                break;
            }
            double sx = C3W / 2 + C3f * dot3(d, C3R) / cz, sy = C3H / 2 - C3f * dot3(d, C3U) / cz,
                   r = R * C3f / cz * 1.25 + 2;
            MBB[0] = fmin(MBB[0], sx - r);
            MBB[1] = fmin(MBB[1], sy - r);
            MBB[2] = fmax(MBB[2], sx + r);
            MBB[3] = fmax(MBB[3], sy + r);
        }
        MBBe = dot3(N, C3E) - N[3];
    }
    /* 거울 그림: 프레임 세기 · 굽기 · 올리기 없음 (본 그림 몫) */
    if (MIRP) {
        nT3B = 0;
        nH3 = 0;
        nG3 = 0;
        nRIT = 0;
        RZMAX = 0;
        RZMIN = 1e30;
        nRHO = 0;
        T3_BUDGET = 0;
        TER_STG = 0;
        GGEN_MS = 0;
    }
    /* 한 프레임에 굽는 양을 나눔 (새 지형에 들어설 때 한 번에 몰려 끊기지 않게) */
    else {
        nT3B = 0;
        nH3 = 0;
        nG3 = 0;
        nRIT = 0;
        RZMAX = 0;
        RZMIN = 1e30;
        nRHO = 0;
        T3_BUDGET = 0;
        TER_FRAME++;
        TER_BUDGET = 640L * 640;
        frPressure();
        terStgFrame();
        GGEN_MS = FR_PRESS ? 0.5 : 2.0;
    }
    WATSH = !getenv("JDH_NOWATSH");
    hexRGB(bgNow, &EXF[0], &EXF[1], &EXF[2]);
    if (!MIRP) skyFrame(); /* 하늘: 빛 · 안개색 */
    {
        extern int flu_waters(double(*w)[9], const Model3 **md, int max);
        nWAT = flu_waters(WAT, WMD, 8);
        WUND = -1;
        for (int k = 0; k < nWAT && WUND < 0; k++)
            if (C3E[0] >= WAT[k][0] && C3E[0] <= WAT[k][1] && C3E[2] >= WAT[k][2] && C3E[2] <= WAT[k][3] &&
                C3E[1] < WAT[k][4])
                WUND = k;
        if (WUND >= 0 && !MIRP) { /* 물속: 배경 = 물색 (조금 어둡게) */
            SDL_SetRenderDrawColor(ren, (Uint8)(WAT[WUND][6] * 0.7), (Uint8)(WAT[WUND][7] * 0.7),
                                   (Uint8)(WAT[WUND][8] * 0.7), 255);
            SDL_FRect R = {0, 0, (float)w, (float)h};
            SDL_RenderFillRectF(ren, &R);
            for (int q = 0; q < 3; q++) WAT[WUND][6 + q] *= 0.7;
        } else if (!MIRP) {
            skyDraw();
            {
                double t0 = perf_now();
                cloudDraw();
                static double acc;
                static int nc;
                acc += perf_now() - t0;
                if (++nc == 120 && getenv("JDH_CLOUDMS")) {
                    fprintf(stderr, "[cloud] %.2f ms\n", acc / nc);
                }
                if (nc == 120) {
                    nc = 0;
                    acc = 0;
                }
            }
        }
    }
    /* 광원 오브젝트 (oje.setObjLight) — 점광 · 세기 × 색 × max(0, n·l) / (1 + (d/4)²) · 자기 자신은 비추지 않음 */
    Obj *LO[16];
    int nLO = 0;
    /* 목록이 그대로면 (dl->gen) 빛 · 동굴 조각 자리만 기억해 두고 그것만 봄 — 나무 2 만 그루를 매 프레임 세 번 훑던 것 */
    static int *SPI, nSPL = -1, nSPC, capSP;
    static unsigned spGen;
    static int spN;
    if (!dl->gen || dl->gen != spGen || dl->n != spN || nSPL < 0) {
        if (capSP < dl->n + 1) {
            capSP = dl->n + 256;
            SPI = jb_realloc(SPI, sizeof(int) * capSP);
        }
        nSPL = 0;
        for (int i = 0; i < dl->n; i++) {
            Obj *o = dl->v[i];
            if (o->kind == OK_M3D && o->m3 && o->m3->lightK > 0) SPI[nSPL++] = i;
        }
        nSPC = 0;
        for (int i = 0; i < dl->n; i++) {
            Obj *o = dl->v[i];
            if (o->kind == OK_M3D && o->m3 && o->m3->model && o->m3->model->cave) SPI[nSPL + nSPC++] = i;
        }
        spGen = dl->gen;
        spN = dl->n;
    }
    const int *LI = SPI, *CI = SPI + nSPL;
    int nLI = nSPL, nCI = nSPC;
    for (int q = 0; q < nLI && nLO < 16; q++) {
        Obj *o = dl->v[LI[q]];
        if (o->kind == OK_M3D && o->m3 && o->m3->lightK > 0 && !o->off) LO[nLO++] = o;
    }
    nLOU = nLO;
    for (int L = 0; L < nLO; L++) {
        Obj *lo = LO[L];
        LOU[L * 4] = WOF(lo->pos[0], 0);
        LOU[L * 4 + 1] = (float)lo->pos[1];
        LOU[L * 4 + 2] = WOF(lo->m3->z, 2);
        LOU[L * 4 + 3] = (float)lo->m3->lightK;
        for (int q = 0; q < 3; q++) LOUC[L * 4 + q] = (float)lo->m3->lightC[q];
        LOUC[L * 4 + 3] = 0;
    }
    static int opxDbg = -1;
    if (opxDbg < 0) opxDbg = getenv("JDH_OPXDBG") != NULL;
    if (opxDbg) {
        static int fr;
        if (++fr % 2 == 0)
            fprintf(stderr, "[opxdbg] %d", fr),
                fprintf(stderr, " dv %d pl %d t %.1f %.1f %.1f %.1f", DBG_DV, DBG_PL, DBG_T[0], DBG_T[1], DBG_T[2],
                        DBG_T[3]),
                (nRDY ? fprintf(stderr, " sr0 %.2f r0 %.2f", RDY[0].sr, RDY[0].r) : 0),
                (nRDY > 1 ? fprintf(stderr, " sr1 %.2f r1 %.2f", RDY[1].sr, RDY[1].r) : 0),
                DBG_DV = DBG_PL = 0, DBG_T[0] = DBG_T[1] = DBG_T[2] = DBG_T[3] = 0,
                fprintf(stderr, " sv %d sl %d dyn %d rtn %d key %08x\n", DBG_SV, DBG_SL, nRDY, RTn, SHKEY);
        DBG_SV = DBG_SL = 0;
    }
    double r3p0 = perf_now();
    R3P[0] = R3P[1] = R3P[2] = R3P[3] = 0;
    opxFrame();
    {
        double m0 = perf_now();
        rtBuild(dl);
        R3_MS[0] += perf_now() - m0;
        TT[0] += perf_now() - m0;
    }
    int nGasQ = 0, terVis = 1;
    static int noCC = -1;
    if (noCC < 0) noCC = getenv("JDH_NOCAVECULL") != NULL;
    CAVE_CAM = nCAVES && cave_in(C3E[0], C3E[1], C3E[2]);
    if (NOCC_ < 0) NOCC_ = getenv("JDH_NOCAVECELL") != NULL;
    if (CAVE_CAM && !noCC) {
        terVis = 0; /* 동굴 안: 입구 (하늘빛 0.5 넘는 조각) 가 하나라도 보일 때만 지형 · 풀 */
        for (int q = 0; q < nCI && !terVis; q++) {
            Obj *o = dl->v[CI[q]];
            if (o->kind == OK_M3D && o->m3 && o->m3->model && o->m3->model->cave && o->m3->model->cvsky > 0.5f &&
                caveVis(o->m3->model))
                terVis = 1;
        }
    }
    /* 동굴 조각 보임 = 광선으로 보임 + 보이는 조각과 맞닿은 조각 (한 겹 넓힘) — 기둥 · 모서리 뒤로 조금만 보이는
     * 조각이 고른 점 모두 막혀 하늘색 구멍이 나던 것 */
    static unsigned char *cvOn;
    static int cvCap;
    static float(*cvB)[6];
    if (nCAVES && !noCC) {
        if (dl->n > cvCap) {
            cvCap = dl->n + 256;
            cvOn = jb_realloc(cvOn, cvCap);
            cvB = jb_realloc(cvB, sizeof(float) * 6 * cvCap);
        }
        int nv_ = 0;
        static int *VI;
        static int viCap;
        if (dl->n > viCap) {
            viCap = dl->n + 256;
            VI = jb_realloc(VI, sizeof(int) * viCap);
        }
        for (int q = 0; q < nCI; q++) {
            int i = CI[q];
            Obj *o = dl->v[i];
            cvOn[i] = 0;
            if (o->kind != OK_M3D || !o->m3 || !o->m3->model || !o->m3->model->cave) continue;
            Model3 *md = o->m3->model;
            float *b = cvB[i];
            if (md->cvBBv != CAVE_VER + 1) { /* 조각 상자는 동굴이 바뀔 때만 다시 (전에는 매 프레임 꼭짓점을 다 훑음) */
                float *q = md->cvBB;
                q[0] = q[1] = q[2] = 1e30f;
                q[3] = q[4] = q[5] = -1e30f;
                for (int k = 0; k < md->ncvs; k++)
                    for (int a = 0; a < 3; a++) {
                        q[a] = fminf(q[a], md->cvs[k][a]);
                        q[3 + a] = fmaxf(q[3 + a], md->cvs[k][a]);
                    }
                float sp = fmaxf(q[3] - q[0], fmaxf(q[4] - q[1], q[5] - q[2])) * 0.35f + 1;
                for (int a = 0; a < 3; a++) {
                    q[a] -= sp;
                    q[3 + a] += sp;
                }
                md->cvBBv = CAVE_VER + 1;
            }
            memcpy(b, md->cvBB, sizeof md->cvBB);
            if (caveVis(md)) {
                cvOn[i] = 2;
                VI[nv_++] = i;
            }
        }
        for (int q = 0; q < nCI; q++) {
            int i = CI[q];
            if (!cvOn[i] && dl->v[i]->kind == OK_M3D && dl->v[i]->m3 && dl->v[i]->m3->model &&
                dl->v[i]->m3->model->cave) {
                float *b = cvB[i];
                for (int q = 0; q < nv_ && !cvOn[i]; q++) {
                    float *c = cvB[VI[q]];
                    if (b[0] <= c[3] && c[0] <= b[3] && b[1] <= c[4] && c[1] <= b[4] && b[2] <= c[5] && c[2] <= b[5])
                        cvOn[i] = 1;
                }
            }
        }
    }
    const double frNW = hypot(C3f, C3W / 2), frNH = hypot(C3f, C3H / 2);
    lsPick(frNW, frNH);
    R3P[0] = perf_now() - r3p0;
    r3p0 = perf_now();
    int sgOn =
        MIRP ? 0 : sgFrame(dl, frNW, frNH); /* 거울 그림은 칸 가림 캐시를 쓰지 않음 (눈이 달라 캐시가 흐트러짐) */
    R3P[1] = perf_now() - r3p0;
    r3p0 = perf_now();
    R3_NOW = perf_now(); /* 프레임 시각 한 번 (물체마다 시계를 읽던 것 · 숲 나무 수천 그루) */
    static int ctOn = -1;
    if (ctOn < 0) ctOn = getenv("JDH_R3_STATS") != NULL;
    double ctT = ctOn ? perf_now() : 0;
    int ctC = 0;
    /* 그릴 물체 번호 목록 (칸째 시야 밖은 뺌 · 순서는 그대로) — 수만 개를 돌며 건너뛰던 것을 볼 것만 */
    static int *VIS;
    static int capVIS;
    int nVIS = 0;
    if (capVIS < dl->n + 1) {
        capVIS = dl->n + 1024;
        VIS = jb_realloc(VIS, sizeof(int) * capVIS);
    }
    if (sgOn) {
        for (int i = 0; i < dl->n; i++)
            if (!SGskip[i]) VIS[nVIS++] = i;
        R3_OBJD += dl->n - nVIS;
    } else {
        for (int i = 0; i < dl->n; i++) VIS[i] = i;
        nVIS = dl->n;
    }
    /* 잔상 사본 (목록 밖 번호) */
    if (nAF && !ENV_CAP) {
        afGather3();
        if (capVIS < nVIS + nAFV + 1) {
            capVIS = nVIS + nAFV + 1024;
            VIS = jb_realloc(VIS, sizeof(int) * capVIS);
        }
        for (int k = 0; k < nAFV; k++) VIS[nVIS++] = AF_BASE + k;
    } else nAFV = 0;
#define VOBJ(i) ((i) >= AF_BASE ? AFV[(i) - AF_BASE] : dl->v[i])
    /* 동굴 · 터널 안: 붙박이 물체마다 바위 가림 광선 두 개 (가운데 · 꼭대기) — 다시 볼 차례인 것만 모아 일꾼 스레드로
     *   한꺼번에 (결과는 같은 SGcb 에)
     *   예전: 그리기 줄에서 하나씩 (달리는 기차가 터널에 들어가면 수백 개가 매 프레임) · JDH_NOCBPAR=1 = 예전 */
    {
        static int off = -1;
        if (off < 0) off = getenv("JDH_NOCBPAR") != NULL;
        if (!off && nCAVES && !noCC && CAVE_CAM && sgOn && NOCC_ == 0) {
            static int *CBL;
            static int capCBL;
            int nCBL = 0;
            if (capCBL < nVIS + 1) {
                capCBL = nVIS + 1024;
                CBL = jb_realloc(CBL, sizeof(int) * capCBL);
            }
            for (int vq = 0; vq < nVIS; vq++) {
                int i = VIS[vq];
                if (i >= SGcap || !SGin[i] || SGdyn[i]) continue;
                const Obj *o = VOBJ(i);
                if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->m3->model->cave || o->alpha == 0) continue;
                if (SGcf[i] > TER_FRAME - (SGcb[i] ? 8 : 4)) {
                    double dx = C3E[0] - SGce[i][0], dy = C3E[1] - SGce[i][1], dz = C3E[2] - SGce[i][2],
                           ex = o->pos[0] - C3E[0], ez = o->m3->z - C3E[2], tl = 0.25 + 0.005 * sqrt(ex * ex + ez * ez);
                    if (dx * dx + dy * dy + dz * dz < tl * tl) continue;
                }
                CBL[nCBL++] = i;
            }
            if (nCBL >= 32) {
                struct {
                    DrawList *dl;
                    int *L;
                } X = {dl, CBL};

                jb_pfor(nCBL, cbRun, &X, 16);
            }
        }
    }
    for (int vq = 0; vq < nVIS; vq++) {
        int i = VIS[vq];
        if (MIRP && mirIn(VOBJ(i))) continue; /* 거울 그림: 거울 자신은 빼고 */
        /* 앞 물체 미리 읽기 */
        if (vq + 8 < nVIS) {
            const char *po = (const char *)VOBJ(VIS[vq + 8]);
            __builtin_prefetch(po);
            __builtin_prefetch(po + 64);
            __builtin_prefetch(po + offsetof(Obj, m3));
        }
        if (vq + 5 < nVIS) {
            const Obj *q = VOBJ(VIS[vq + 5]);
            const char *pm = (const char *)q->m3;
            if (pm) {
                __builtin_prefetch(pm);
                __builtin_prefetch(pm + offsetof(M3, nf));
                __builtin_prefetch(pm + offsetof(M3, glow));
                __builtin_prefetch(pm + offsetof(M3, fco));
                __builtin_prefetch(pm + offsetof(M3, fluo));
            }
        }
        /* 상자의 면 오브젝트도 */
        if (vq + 3 < nVIS) {
            const M3 *q = VOBJ(VIS[vq + 3])->m3;
            if (q && q->fco && q->nf <= 8)
                for (int k = 0; k < q->nf; k++) {
                    const char *f = (const char *)q->fco[k];
                    if (f) {
                        __builtin_prefetch(f + offsetof(Obj, color));
                        __builtin_prefetch(f + offsetof(Obj, off));
                        __builtin_prefetch(f + offsetof(Obj, m3));
                    }
                }
        }
        if (vq + 1 < nVIS) {
            const M3 *q = VOBJ(VIS[vq + 1])->m3;
            if (q && q->fco && q->fcg == gfx_obj_gen() && q->nf <= 8)
                for (int k = 0; k < q->nf; k++) {
                    const Obj *f = q->fco[k];
                    if (f && f->m3) {
                        __builtin_prefetch((const char *)f->m3 + offsetof(M3, glow));
                        __builtin_prefetch((const char *)f->m3 + offsetof(M3, fluo));
                    }
                }
        }
        if (ctOn) {
            double t_ = perf_now();
            CT_MS[ctC] += t_ - ctT;
            ctT = t_;
        }
        ctC = 0;
        T3_DF = 0;
        {
            static int on = -1;
            if (on < 0) on = getenv("JDH_OBJMS") != NULL;
            if (on) { /* 시험용: 물체마다 CPU ms (240 프레임 평균 · 거울 그림은 한 줄) */
                static const char *ln;
                static double tl, acc[64];
                static const char *nm[64];
                static int nn, fr;
                double t_ = perf_now();
                if (ln) {
                    int k;
                    for (k = 0; k < nn && nm[k] != ln; k++);
                    if (k == nn && nn < 64) nm[nn++] = ln;
                    if (k < 64) acc[k] += t_ - tl;
                }
                ln = MIRP ? "(거울 그림)" : VOBJ(i)->id;
                tl = t_;
                if (vq == 0 && !MIRP && ++fr % 240 == 0) {
                    for (int k = 0; k < nn; k++)
                        if (acc[k] / 240 > 0.05) fprintf(stderr, "[obj] %s %.2f\n", nm[k], acc[k] / 240);
                    fprintf(stderr, "--\n");
                    memset(acc, 0, sizeof acc);
                }
            }
        }
        Obj *o = VOBJ(i);
        if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->alpha == 0) continue;
        if (o->ter && !terVis) continue;
        if (o->m3->model->cave && !noCC && !cvOn[i]) {
            R3_OBJD++;
            continue;
        } /* 바위 뒤 동굴 조각 */
        /* Terra */
        if (o->ter) {
            int t0_ = nT3B;
            double m0 = perf_now();
            DYNON = 1;
            terDraw(o->ter, o, nLO, LO);
            T3_GRS = 0;
            T3_SM = 0;
            R3_MS[0] += perf_now() - m0;
            R3_TERT += nT3B - t0_;
            continue;
        }
        /* 반사 구역 찍기: 구역 안의 거울 같은 물체는 뺌 (제 모습이 엉뚱한 자리에 비치지 않게) */
        if (ENV_CAP && o->m3 && o->m3->pb && o->m3->pbR >= 0 && (o->m3->pbM >= 0.5f || o->m3->pbR < 0.15f) &&
            fmax(o->scale[0], fmax(o->scale[1], o->m3->sz)) <
                0.5 * fmax(ENV_CAP->hi[0] - ENV_CAP->lo[0], ENV_CAP->hi[2] - ENV_CAP->lo[2]))
            continue;
        if (o->gas) {
            if (o->gas->dim == 3 && !o->off) nGasQ++;
            continue;
        } /* SteamFunk 기체 — 물체를 다 넣은 뒤 (아래) */
        Model3 *md = o->m3->model;
        M3 *m = o->m3;
        const Soft *sf = o->soft && o->soft->dim == 3 && (!o->soft->idle || o->soft->shaped) && o->soft->model == md
                             ? o->soft
                             : NULL;
        /* 뼈 자세 · GPU 로 그리면 꼭짓점은 필요할 때만 */
        if (sf) md = softMesh(md, sf);
        SkAnim *ska = sf ? NULL : SKA(m);
        if (ska) md = gfx_sk_model(ska, !GLON);
        double s[3] = {o->scale[0], o->scale[1], m->sz}, P_[3] = {o->pos[0], o->pos[1], m->z};
        /* 작게 보이는 공은 낮은 해상도 공으로 (LOD) — 작은 공 20개가 매 프레임 삼각형 2만 개였음 */
        if (!sf && md->np == 1 && md->name && !strcmp(md->name, "sphere") && md->nv > 7 * 13) {
            /* 둘레가 어긋나는 양이 0.2 화소를 넘지 않게 */
            static Model3 *LODS[6];
            static const int SEG[6] = {4, 6, 8, 12, 18, 24};
            double d[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]}, z = dot3(d, C3F),
                   R = 0.5 * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2])));
            double px = z > NEAR3 ? R * C3f / z : 1e9; /* 화면 반지름 (화소) */
            int L = px < 2 ? 0 : px < 4.4 ? 1 : px < 8 ? 2 : px < 20 ? 3 : px < 45 ? 4 : px < 90 ? 5 : -1;
            if (L >= 0) {
                if (!LODS[L]) LODS[L] = m3_sphere(SEG[L]);
                if (LODS[L]->nv < md->nv) md = LODS[L];
            }
        }
        /* impB · mdB = LOD 디더 전환의 먼 단계 · dq = 가까운 단계가 차지하는 화소 (1 ~ 15 / 16) */
        const Imp *imp = NULL, *impB = NULL;
        const Model3 *mdB = NULL;
        int dq = 0;
        double lpx = 0;
        T3_PX = 0;
        /* 둘레 구가 화면 밖 (시야 네 면 · 눈 뒤) 이면 건너뜀 · 1 픽셀보다 작으면 건너뜀 · lod (현실적인 나무 · 바위)
         * 는 작을수록 간단한 판 */
        if (!sf && md->nv >= 8) {
            if (md->rad <= 0) {
                double r = 1e-9;
                for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k])));
                md->rad = r;
            }
            double d[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]},
                   R = md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2])));
            double cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)};
            int out = cc[2] < NEAR3 - R;
            for (int k = 0; k < 4 && !out; k++)
                if (frPlane(k, cc) < -R * (k < 2 ? frNW : frNH)) out = 1;
            if (!out && cc[2] > R && R * C3f / cc[2] < 0.6) out = 1;
            if (!out && MIRP && MBBon) { /* (최적화) 거울 그림: 거울 뒤쪽 (비친 눈 쪽) 물체 · 거울 칸 밖 물체는 뺌 */
                double dp = dot3(MPW, P_) - MPW[3];
                if ((MBBe > 0 ? dp : -dp) > R) out = 1;
                else if (cc[2] > R + NEAR3) {
                    double sx = C3W / 2 + C3f * cc[0] / cc[2], sy = C3H / 2 - C3f * cc[1] / cc[2],
                           r = R * C3f / (cc[2] - R) + 2;
                    if (sx + r < MBB[0] || sx - r > MBB[2] || sy + r < MBB[1] || sy - r > MBB[3]) out = 1;
                }
            }
            static int swoff = -1;
            if (swoff < 0) swoff = getenv("JDH_NOSWSHOFF") == NULL;
            if (!out && swoff && !sf && OPX_SHADOW && !GLON && !MIRP) {
                int part = cc[2] < R + NEAR3;
                for (int k = 0; k < 4 && !part; k++)
                    if (frPlane(k, cc) < R * (k < 2 ? frNW : frNH)) part = 1;
                /* 화면 가장자리에 걸친 물체: 화면 밖 부분도 그림자 지도에 */
                if (part) swShOff(o, md, m, s, P_, R, frNW, frNH);
            }
            if (out) {
                if (swoff && !sf) swShOff(o, md, m, s, P_, R, frNW, frNH);
                if (shCastOff(o, md, m, s, P_, R, nLO, frNW, frNH)) {
                    R3_SHO++;
                    if (R3_SHOD < 0) R3_SHOD = getenv("JDH_SHODBG") != NULL;
                    if (R3_SHOD) fprintf(stderr, "[sho] %s\n", o->id);
                }
                R3_OBJD++;
                continue;
            }
            if (cc[2] > NEAR3) T3_PX = R * C3f / cc[2];
            if (md->lod && cc[2] > NEAR3) {
                double px = R * C3f / cc[2];
                static int noImp = -1;
                if (noImp < 0) noImp = getenv("JDH_NOIMP") != NULL;
                int impOK = !noImp && fabs(m->rot[0]) < 1e-9 && fabs(m->rot[2]) < 1e-9,
                    fade = GLON && !sf && (o->alpha < 0 || o->alpha >= 255);
                lpx = px;
                /* 단계: 0 = 모델 그대로 · 1 = 가운데 (가지 · 잎 판 줄임) · 2 = 그림 (못 쓰면 가장 간단한 모델) — 둘레
                 *   ±10 % 는 지금 단계 그대로 (오락가락 않게)
                 *   GL: 단계가 바뀌면 LOD_FADE 동안 옛 단계와 새 단계를 서로 다른 화소에 나눠 그림 (디더 · 툭 바뀌지
                 *     않고 차츰 · 깊이는 둘 다 씀) */
                double LPX = LOD_PX * LODK, IPX = IMP_PX * LODK;
                int cur = m->lodCur ? m->lodCur - 1 : px >= LPX ? 0 : px >= IPX ? 1 : 2, tg = cur;
                double now = R3_NOW;
                if (cur == 0 && px < LPX * 0.9) tg = px < IPX * 0.9 ? 2 : 1;
                else if (cur == 1) {
                    if (px > LPX * 1.1) tg = 0;
                    else if (px < IPX * 0.9) tg = 2;
                } else if (cur == 2 && px > IPX * 1.1) tg = px > LPX * 1.1 ? 0 : 1;
                if (MIRP) {
                } else if (!m->lodCur) m->lodT0 = -1e9;
                else if (tg != cur) {
                    m->lodPrev = (unsigned char)cur;
                    m->lodT0 = now;
                }
                if (!MIRP) m->lodCur = (unsigned char)(tg + 1);
                double fk = fade ? (now - m->lodT0) / LOD_FADE : 1;
                Model3 *m0 = md, *mlo = md->lod->lod ? md->lod->lod : md->lod;
                if (fk < 1) {
                    int lv = m->lodPrev;
                    dq = (int)floor(fk * 16 + 0.5);
                    dq = dq < 1 ? 1 : dq > 15 ? 15 : dq;
                    LOD_BUSY = 1;
                    if (lv == 2 && impOK) {
                        impB = impGet(m0);
                        if (!impB) mdB = mlo;
                    } else mdB = lv == 0 ? m0 : lv == 1 ? m0->lod : mlo;
                }
                if (tg == 2) {
                    if (impOK) imp = impGet(m0);
                    md = mlo;
                } else if (tg == 1) md = m0->lod;
                if (dq && !impB && mdB == md) dq = 0;
                LODC += imp ? 4 : md->nv;
            }
        }
        R3_OBJ++;
        if (OJE_RMODE || OJE_EXR > 0) { /* 그리기 범위 · setExRender 2배 거리: 모델 전체가 밖이면 건너뜀 (둘레 구) */
            if (md->rad <= 0) {
                double r = 1e-9;
                for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k])));
                md->rad = r;
            }
            double R = md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2]))),
                   d[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]};
            T3_ND = sqrt(dot3(d, d)) - R;
            if (OJE_EXR > 0 && T3_ND > 2 * OJE_EXR) continue;
            if (OJE_RMODE && OJE_RDIST > 0 && sqrt(dot3(d, d)) - R > OJE_RDIST) continue;
            if (OJE_RMODE == 2) {
                double cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)};
                int out = cc[2] < NEAR3 - R;
                for (int k = 0; k < 4 && !out; k++) {
                    double nl = k < 2 ? hypot(C3f, C3W / 2) : hypot(C3f, C3H / 2);
                    if (frPlane(k, cc) < -R * nl) out = 1;
                }
                if (out) continue;
            }
        }
        /* 동굴 안 물체 · 동굴 안에서 본 물체: 가운데 · 꼭대기가 둘 다 바위에 막히면 건너뜀 */
        if (nCAVES && !md->cave && !noCC && (CAVE_CAM || cave_in(P_[0], P_[1], P_[2]))) {
            if (md->rad <= 0) {
                double r = 1e-9;
                for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k])));
                md->rad = r;
            }
            /* 붙박이 물체: 눈이 거리의 0.5 % (+0.25) 넘게 움직였거나 (가려짐 8 · 보임 4) 프레임 지나야 다시 광선 — 숲
             * 터널에서 나무 수천 개가 매 프레임 광선 두 개씩 쏘던 것 */
            int ck = sgOn && i < SGcap && SGin[i] && !SGdyn[i] && NOCC_ == 0, hid = 0;
            if (ck && SGcf[i] > TER_FRAME - (SGcb[i] ? 8 : 4)) {
                double dx = C3E[0] - SGce[i][0], dy = C3E[1] - SGce[i][1], dz = C3E[2] - SGce[i][2],
                       ex = P_[0] - C3E[0], ez = P_[2] - C3E[2], tl = 0.25 + 0.005 * sqrt(ex * ex + ez * ez);
                if (dx * dx + dy * dy + dz * dz < tl * tl) hid = SGcb[i];
                else ck = 2;
            } else if (ck) ck = 2;
            if (ck != 1) {
                double top[3] = {P_[0], P_[1] + md->rad * fabs(s[1]), P_[2]};
                hid = cave_blocked(C3E, P_) && cave_blocked(C3E, top);
                if (ck == 2) {
                    SGcb[i] = (unsigned char)hid;
                    SGcf[i] = TER_FRAME - (i & 3);
                    SGce[i][0] = (float)C3E[0];
                    SGce[i][1] = (float)C3E[1];
                    SGce[i][2] = (float)C3E[2];
                }
            }
            if (hid) {
                R3_OBJD++;
                continue;
            }
        }
        if (nTERS && !GLON) { /* 언덕 뒤로 완전히 가려진 모델 — 깊이 버퍼가 없어 지형을 먼저 그리므로 건너뜀 */
            if (md->rad <= 0) {
                double r = 1e-9;
                for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k])));
                md->rad = r;
            }
            /* 동굴 조각 · 동굴 안 물체는 언덕 가림을 하지 않음 */
            if (!md->cave && !(nCAVES && cave_in(P_[0], P_[1], P_[2])) &&
                terHides(P_, md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2])))))
                continue;
        }
        if (dq) { /* LOD 디더 전환: 먼 단계를 나머지 화소에 먼저 (붙박이로 못 그리면 전환 없이 가운데에서 바꿈) */
            static int skyEnvD = -1;
            if (skyEnvD < 0) skyEnvD = getenv("JDH_CAVESKY") != NULL;
            T3_DF = (signed char)-dq;
            if (impB) {
                double px0 = T3_PX;
                T3_GROUND = -1;
                T3_WS = 0;
                T3_RTR = 0;
                T3_PX = 0;
                IMP_M = m;
                impDraw(impB, P_, s, m->rot[1] * D2R, 255);
                T3_PX = px0;
            } else if (mdB && !rtModel(o, mdB, m, s, P_, nLO, skyEnvD || nOPX > SPK_NL)) {
                dq = 0;
            }
            T3_DF = (signed char)dq;
        }
        if (!imp) {
            static int skyEnv0 = -1;
            if (skyEnv0 < 0) skyEnv0 = getenv("JDH_CAVESKY") != NULL;
            static int noRC = -1;
            if (noRC < 0) noRC = getenv("JDH_NORICACHE") != NULL;
            int rc = !noRC && sgOn && !dq && T3_DF == 0 && i < SGcap && SGin[i] && !SGdyn[i] && rtOK() && !nLO &&
                     (!OLVX || m->pb);
            if (rc && i < SGriCap) {
                SGRi *C = &SGri[i];
                /* 기억한 항목 그대로 */
                if (C->n && C->md == md && C->bg == RT_BGEN && TER_FRAME - C->f < 8 && ((TER_FRAME + i) & 7)) {
                    if (nRIT + C->n > capRIT) {
                        while (nRIT + C->n > capRIT) capRIT = capRIT ? capRIT * 2 : 256;
                        RIT = jb_realloc(RIT, sizeof(RItem) * capRIT);
                    }
                    memcpy(RIT + nRIT, C->r, sizeof(RItem) * C->n);
                    nRIT += C->n;
                    for (int q = 0; q < C->n; q++)
                        if (C->r[q].pb[0]) RT_PB = 1;
                    double R = md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2]))),
                           d[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]}, zf = dot3(d, C3F) + R;
                    if (zf > RZMAX) RZMAX = zf;
                    {
                        double dn = sqrt(dot3(d, d)) - R;
                        if (dn < RZMIN) RZMIN = dn;
                    }
                    if (nRHO >= capRHO) {
                        capRHO = capRHO ? capRHO * 2 : 256;
                        RHO = jb_realloc(RHO, sizeof(RHOe) * capRHO);
                    }
                    RHO[nRHO].o = o;
                    RHO[nRHO].md = md;
                    nRHO++;
                    RT_NM++;
                    ctC = 2;
                    continue;
                }
            }
            int r0 = nRIT;
            if (rtModel(o, md, m, s, P_, nLO, skyEnv0 || nOPX > SPK_NL)) {
                ctC = 2;
                /* 텍스쳐 있는 모델은 기억하지 않음 (텍스쳐가 바뀌거나 지워질 수 있음) */
                if (rc) {
                    int nn = nRIT - r0, tx = 0;
                    for (int q = r0; q < nRIT; q++)
                        if (RIT[q].t) tx = 1;
                    if (!tx && nn > 0 && nn <= 16) {
                        if (SGriCap < SGcap) {
                            int oc = SGriCap;
                            SGriCap = SGcap;
                            SGri = jb_realloc(SGri, sizeof(SGRi) * SGriCap);
                            memset(SGri + oc, 0, sizeof(SGRi) * (SGriCap - oc));
                        }
                        SGRi *C = &SGri[i];
                        if (C->cap < nn) {
                            C->cap = nn;
                            C->r = jb_realloc(C->r, sizeof(RItem) * nn);
                        }
                        memcpy(C->r, RIT + r0, sizeof(RItem) * nn);
                        C->n = nn;
                        C->md = md;
                        C->f = TER_FRAME;
                        C->bg = RT_BGEN;
                    }
                }
                continue;
            }
        }
        if (imp) {
            ctC = 1;
            CT_N[1]++;
            T3_GROUND = -1;
            T3_WS = 0;
            T3_RTR = 0;
            T3_PX = 0;
            IMP_M = m;
            if (sgOn && !dq && T3_DF == 0 && (o->alpha < 0 || o->alpha >= 255) && GLON && impOcta() && impBatchOn())
                sgImpRec(i, imp, o, P_);
            impDraw(imp, P_, s, m->rot[1] * D2R, o->alpha >= 0 ? o->alpha : 255);
            continue;
        }
        ctC = 2;
        CT_N[2]++;
        for (int k_ = 0; k_ < md->np; k_++) CT_N[3] += md->p[k_].ntri;
        double rx = m->rot[0] * D2R, ry = m->rot[1] * D2R, rz = m->rot[2] * D2R, cx = cos(rx), sx_ = sin(rx),
               cy = cos(ry), sy_ = sin(ry), cz = cos(rz), sz_ = sin(rz);
        static double(*WB)[3], (*CB)[3];
        static int *VCB, capWB; /* 모델마다 malloc 하지 않고 다시 씀 */
        if (md->nv > capWB) {
            capWB = md->nv + 256;
            WB = jb_realloc(WB, sizeof(double) * 3 * capWB);
            CB = jb_realloc(CB, sizeof(double) * 3 * capWB);
            VCB = jb_realloc(VCB, sizeof(int) * capWB);
        }
        if (ska) gfx_sk_model(ska, 1);
        double(*W0)[3] = WB, (*Cm0)[3] = CB, (*W)[3] = W0, (*Cm)[3] = Cm0;
        /* 갈라진 소프트바디: 꼭짓점마다 조각 → 두 조각에 걸친 삼각형은 그 가운데의 조각으로 꼭짓점을 다시 셈 (금이
         * 생기지 않게) */
        int *VC = sf && sf->comp ? VCB : NULL;
        XF3 xf = {{s[0], s[1], s[2]},   {P_[0], P_[1], P_[2]}, cos(m->rot[0] * D2R), sin(m->rot[0] * D2R),
                  cos(m->rot[1] * D2R), sin(m->rot[1] * D2R),  cos(m->rot[2] * D2R), sin(m->rot[2] * D2R)};
        double Wx[3][3], Cx[3][3];
        /* 움직임 흐림 · 시간 누적: 지난 프레임의 자세 */
        if (!sf && pvWant()) {
            double pm[9];
            rtXf(m, pm);
            pvNote(m, md, pm, s, P_, 1);
        }
        if (!sf && md->nv >= 256) {
            VxCx Q = {&xf, s, W, Cm, md};
            jb_pfor(md->nv, vxRun, &Q, 1500);
        } else
            for (int k = 0; k < md->nv; k++) { /* 크기 → Z → X → Y 로 돌림 → 위치 */
                double x = md->v[k][0], y = md->v[k][1], z = md->v[k][2], t;
                if (sf) {
                    double q[3] = {(x - sf->lo[0]) / sf->ext[0], (y - sf->lo[1]) / sf->ext[1],
                                   (z - sf->lo[2]) / sf->ext[2]},
                           d[3];
                    if (VC) {
                        VC[k] = soft_comp(sf, q);
                        soft_at_c(sf, q, VC[k], d);
                    } else soft_at(sf, q, d);
                    x += d[0] * sf->ext[0];
                    y += d[1] * sf->ext[1];
                    z += d[2] * sf->ext[2];
                }
                x *= s[0];
                y *= s[1];
                z *= s[2];
                t = x * cz - y * sz_;
                y = x * sz_ + y * cz;
                x = t;
                t = y * cx - z * sx_;
                z = y * sx_ + z * cx;
                y = t;
                t = x * cy + z * sy_;
                z = -x * sy_ + z * cy;
                x = t;
                W[k][0] = x + P_[0];
                W[k][1] = y + P_[1];
                W[k][2] = z + P_[2];
                double d[3] = {W[k][0] - C3E[0], W[k][1] - C3E[1], W[k][2] - C3E[2]};
                Cm[k][0] = dot3(d, C3R);
                Cm[k][1] = dot3(d, C3U);
                Cm[k][2] = dot3(d, C3F);
            }
        int mirror = (s[0] < 0) ^ (s[1] < 0) ^ (s[2] < 0); /* 크기가 음수인 축이 홀수면 앞뒤가 뒤집힘 */
        /* 바닥: 꼭짓점이 모두 같은 높이인 모델 (setPlane · 평평한 메쉬) 을 눈이 위에서 볼 때 — 깊이 버퍼가 없으므로
         * 바닥은 그 위의 것보다 먼저 그림 (닿은 물체 아랫부분이 가려지지 않게) */
        T3_GROUND = -1;
        T3_WS = 0;
        for (int k = 0; k < nWAT; k++)
            if (WMD[k] == md) T3_WS = 1;
#ifndef JB_WASM
        /* 금속도 이 길로 — 화소마다 반사 (거울) */
        T3_RTR = (m->rtr || m->metal > 0) && (GLON || dbOn()) && !MIRP && OPX_SHADER;
#else
        T3_RTR = (m->rtr || m->metal > 0) && GLON && !MIRP && OPX_SHADER; /* HTML: WebGL2 (wasm/jbw/ rt) */
#endif
        int pbo_ = pbAny(m, md);
        T3_BL = M3BM(m);
        if (T3_BL) T3_RTR = 0;
        /* opx.setObjBlend = 색 더해 섞기 (발광처럼 · 뒤가 비침) */
        {
            T3_RO = T3_RTR ? (++RO_N & 0xffff) : 0;
            if (!T3_RO && T3_RTR) T3_RO = ++RO_N;
        } /* 투명체 번호 (겹친 유리 두 겹 나누기) */
        /* 동굴 하늘빛 어둠 = optix 빛을 쓸 때만 (opx.setLight) · JDH_CAVESKY=1 = 개발용으로 늘 켬 */
        static int skyEnv = -1;
        if (skyEnv < 0) skyEnv = getenv("JDH_CAVESKY") != NULL;
        int skyOn = skyEnv || nOPX > SPK_NL || skyOnNow(); /* 해 · 달이 있으면 동굴 안은 어두움 */
        static int noLM = -1;
        if (noLM < 0) noLM = getenv("JDH_NOLMASK") != NULL;
        OLM = OPM = ~0ull;
        /* 물체 둘레 공에서 가장 가까운 거리로 최대 세기를 잡아 1/255 아래면 이 물체는 그 빛을 계산하지 않음 */
        if (!noLM && (nOLV || nOPX)) {
            double Rr = md->rad * sqrt(fmax(s[0] * s[0], fmax(s[1] * s[1], s[2] * s[2]))) * 1.001 + 1e-6;
            for (int L = 0; L < nOLV && L < 64; L++) {
                const OLx *O = &OLV[L];
                double d[3] = {O->p[0] - P_[0], O->p[1] - P_[1], O->p[2] - P_[2]}, dm = fmax(0, sqrt(dot3(d, d)) - Rr),
                       d2 = dm * dm;
                double k = d2 >= O->r2 ? 0 : 1 - d2 / O->r2, mc = fmax(O->c[0], fmax(O->c[1], O->c[2])),
                       f = O->s > 0 ? 2.4 * O->s / (1 + d2 / (16 * O->s)) * k * k * mc : 0;
                if (f < 1.0 / 255) OLM &= ~(1ull << L);
            }
            if (m->metal > 0) {
                double q = fmax(0, fmin(1, (m->metal - 0.9) / 0.1)), kab = 2.5 * (1 + 5 * q) + 0.4 * (1 - 0.9 * q),
                       mm = fmax(m->metalC[0], fmax(m->metalC[1], m->metalC[2])) * m->metal;
                for (int L = 0; L < nOPX && L < 64; L++) {
                    const OpxL *O = &OPX[L];
                    double d[3] = {O->p[0] - P_[0], O->p[1] - P_[1], O->p[2] - P_[2]},
                           dm = fmax(0, sqrt(dot3(d, d)) - Rr), d2 = dm * dm, R2 = 576 * O->s;
                    double k = d2 >= R2 ? 0 : 1 - d2 / R2, mc = fmax(O->c[0], fmax(O->c[1], O->c[2])),
                           g = kab * k * k / (1 + d2 * 0.05) * 255 * mc * O->s * 3 * mm;
                    if (g < 1) OPM &= ~(1ull << L);
                }
            }
        }
        /* optix: 동굴 조각 = 꼭짓점마다 빛 (캐시) · 물체 = setRayTrace 면 꼭짓점마다 빛 보임 비트 (캐시) */
        DYNON = 1;
        float ovis[OPX_MAX], *ovp = NULL;
        const float *opl = NULL;
        const unsigned long long *svm = NULL;
        if (nOLV) {
            if (OPX_RT && !sf) {
                double R2 = md->rad * md->rad * dot3(s, s);
                int nearL = 0;
                for (int L = 0; L < nOLV && !nearL; L++) {
                    double d[3] = {OLV[L].p[0] - P_[0], OLV[L].p[1] - P_[1], OLV[L].p[2] - P_[2]},
                           r = sqrt(OLV[L].r2) + sqrt(R2);
                    if (dot3(d, d) < r * r) nearL = 1;
                }
                if (nearL) {
                    double h[10] = {P_[0], P_[1],     P_[2],     s[0],      s[1],
                                    s[2],  m->rot[0], m->rot[1], m->rot[2], (double)(size_t)md};
                    unsigned k = SHKEY;
                    const unsigned char *b = (const unsigned char *)h;
                    for (size_t q = 0; q < sizeof h; q++) k = (k ^ b[q]) * 16777619u;
                    k |= 1;
                    if (!m->svm || m->svN != md->nv || m->svKey != k) {
                        double t0s = perf_now();
                        if (m->svN != md->nv) {
                            free(m->svm);
                            m->svm = jb_alloc(sizeof(unsigned long long) * (md->nv ? md->nv : 1));
                            m->svN = md->nv;
                        }
                        int smN = m->smo > 0 && md->p[0].nrm && !m->rot[0] && !m->rot[1] && !m->rot[2] && s[0] &&
                                  s[1] && s[2];
                        opxVisAll(md, W, s, smN, m->svm);
                        m->svKey = k;
                        m->svEvt = REVN;
                        DBG_SV++;
                        m->slcKey = 0;
                        DBG_T[1] += perf_now() - t0s;
                    }
                    /* 바뀐 가리개 둘레를 지나는 꼭짓점 · 빛만 다시 (빛 RGB 캐시도 그 꼭짓점만) */
                    else if (m->svEvt != REVN) {
                        unsigned k0_ = k;
                        int full = 0, chg = 0;
                        /* 무리 (같은 자리) 마다 광선 한 번 */
                        int smE = m->smo > 0 && md->p[0].nrm && !m->rot[0] && !m->rot[1] && !m->rot[2] && s[0] &&
                                  s[1] && s[2];
                        if (smE) m3vn(md);
                        m3uq(md);
                        for (int r = 0; r < md->nv && !full; r++) {
                            if (md->uq[r] != r) continue;
                            const int *g = md->uqL + md->uqS[r];
                            int ng = md->uqS[r + 1] - md->uqS[r];
                            for (int L = 0; L < nOLV; L++) {
                                double d[3] = {OLV[L].p[0] - W[r][0], OLV[L].p[1] - W[r][1], OLV[L].p[2] - W[r][2]};
                                if (dot3(d, d) > OLV[L].r2) continue;
                                int h = rtEvHits(m->svEvt, OLV[L].p, W[r]);
                                if (h < 0) {
                                    full = 1;
                                    break;
                                }
                                if (!h) continue;
                                double dl = sqrt(dot3(d, d)) + 1e-12, a2[3];
                                for (int q = 0; q < 3; q++) a2[q] = W[r][q] + d[q] / dl * 0.08;
                                int sh = opxShadow(&OLV[L], a2);
                                for (int k = 0; k < ng; k++) {
                                    int v = g[k];
                                    int fc = !smE || d[0] * md->vn[v][0] / s[0] + d[1] * md->vn[v][1] / s[1] +
                                                             d[2] * md->vn[v][2] / s[2] >
                                                         0;
                                    unsigned long long nb =
                                        !sh && fc ? m->svm[v] | (1ull << L) : m->svm[v] & ~(1ull << L);
                                    if (nb != m->svm[v]) {
                                        m->svm[v] = nb;
                                        chg = 1;
                                        if (m->slc && m->slcKey == k0_ && md->vn) {
                                            double lc3[3] = {0, 0, 0},
                                                   nv3[3] = {md->vn[v][0], md->vn[v][1], md->vn[v][2]};
                                            float vb[OPX_MAX];
                                            for (int L2 = 0; L2 < nOLV; L2++) vb[L2] = (float)((m->svm[v] >> L2) & 1);
                                            opxAdd(W[v], nv3, vb, lc3);
                                            for (int q = 0; q < 3; q++) m->slc[v * 3 + q] = (float)lc3[q];
                                        }
                                    }
                                }
                            }
                        }
                        if (full) {
                            int smN = m->smo > 0 && md->p[0].nrm && !m->rot[0] && !m->rot[1] && !m->rot[2] && s[0] &&
                                      s[1] && s[2];
                            opxVisAll(md, W, s, smN, m->svm);
                            m->slcKey = 0;
                            DBG_SV++;
                        }
                        if (chg) m->dvKey = 0;
                        m->svEvt = REVN;
                    }
                    svm = m->svm;
                    ovp = ovis;
                    /* 이 물체가 움직이는 가리개의 범위 그림자 안에 들 수 있을 때만 꼭짓점마다 움직이는 가리개를 봄 */
                    DYNON = 0;
                    {
                        double Rr0 = sqrt(R2);
                        for (int y = 0; y < nRDY && !DYNON; y++)
                            for (int L = 0; L < nOLV && !DYNON; L++) {
                                const double *A = OLV[L].p, *Cc = RDY[y].sc;
                                double ab[3] = {P_[0] - A[0], P_[1] - A[1], P_[2] - A[2]},
                                       ac[3] = {Cc[0] - A[0], Cc[1] - A[1], Cc[2] - A[2]}, ll = dot3(ab, ab),
                                       t = ll > 1e-12 ? fmax(0, fmin(1, dot3(ac, ab) / ll)) : 0,
                                       e[3] = {ac[0] - ab[0] * t, ac[1] - ab[1] * t, ac[2] - ab[2] * t};
                                if (dot3(e, e) < (RDY[y].sr + Rr0) * (RDY[y].sr + Rr0)) DYNON = 1;
                            }
                    }
                    /* 부드러운 음영: 꼭짓점마다 빛 RGB 캐시 — 움직이는 가리개가 빛 → 이 물체 사이에 올 수 있을 때만
                     * 매 프레임 */
                    if (m->smo > 0 && md->p[0].nrm) {
                        /* 범위 그림자가 이 물체에 닿을 수 있는 빛만 */
                        int dyn = 0;
                        double Rr = sqrt(R2);
                        unsigned long long lmask = 0;
                        for (int y = 0; y < nRDY; y++)
                            for (int L = 0; L < nOLV; L++) {
                                if ((lmask >> L) & 1) continue;
                                const double *A = OLV[L].p, *Cc = RDY[y].sc;
                                double ab[3] = {P_[0] - A[0], P_[1] - A[1], P_[2] - A[2]},
                                       ac[3] = {Cc[0] - A[0], Cc[1] - A[1], Cc[2] - A[2]}, ll = dot3(ab, ab),
                                       t = ll > 1e-12 ? fmax(0, fmin(1, dot3(ac, ab) / ll)) : 0,
                                       e[3] = {ac[0] - ab[0] * t, ac[1] - ab[1] * t, ac[2] - ab[2] * t};
                                if (dot3(e, e) < (RDY[y].sr + Rr) * (RDY[y].sr + Rr)) {
                                    dyn = 1;
                                    lmask |= 1ull << L;
                                }
                            }
                        m3vn(md);
                        /* 돌린 모델: 법선을 돌려야 해서 캐시 안 씀 */
                        int noRot = !m->rot[0] && !m->rot[1] && !m->rot[2] && s[0] > 0 && s[1] > 0 && s[2] > 0;
                        if (noRot) {
                            /* 멈춘 가리개만의 빛 (캐시) [0, nv) · 이 프레임 빛 [nv, 2nv) */
                            if (!m->slc || m->slcKey != k || m->svN != md->nv) {
                                if (!m->slc || m->svN != md->nv) {
                                    free(m->slc);
                                    m->slc = jb_alloc(sizeof(float) * 6 * (md->nv ? md->nv : 1));
                                }
                                for (int v = 0; v < md->nv; v++) {
                                    double lc3[3] = {0, 0, 0}, nv3[3] = {md->vn[v][0], md->vn[v][1], md->vn[v][2]};
                                    float vb[OPX_MAX];
                                    for (int L = 0; L < nOLV; L++) vb[L] = (float)((m->svm[v] >> L) & 1);
                                    opxAdd(W[v], nv3, vb, lc3);
                                    for (int q = 0; q < 3; q++) m->slc[v * 3 + q] = (float)lc3[q];
                                }
                                m->slcKey = k;
                                DBG_SL++;
                            }
                            opl = m->slc;
                            /* 움직이는 가리개: 미리 잡은 범위의 그림자에 걸리는 꼭짓점만 (목록은 범위가 바뀔 때만
                             * 다시) */
                            if (dyn) {
                                float *F = m->slc + 3 * md->nv;
                                unsigned dk = (DYNGEN ^ k ^ m->slcKey * 0x85ebca6bu ^
                                               (unsigned)(lmask * 0x9e3779b97f4a7c15ull >> 32)) |
                                              1;
                                double t0d = perf_now();
                                /* 목록 = (꼭짓점, 빛, 그 빛의 세기) — 빛 → 꼭짓점 선분이 미리 잡은 범위를 지나고 멈춘
                                 * 것엔 안 막힌 짝만 */
                                if (m->dvKey != dk) {
                                    DBG_DV++;
                                    m->ndvl = 0;
                                    memcpy(F, m->slc, sizeof(float) * 3 * md->nv);
                                    /* 같은 자리 무리마다 선분 시험 한 번 · 목록에서 무리의 첫 짝에 표시 (256) —
                                     * 프레임마다 광선도 무리마다 한 번 */
                                    m3uq(md);
                                    for (int r = 0; r < md->nv; r++) {
                                        if (md->uq[r] != r) continue;
                                        const int *g = md->uqL + md->uqS[r];
                                        int ng = md->uqS[r + 1] - md->uqS[r];
                                        unsigned long long gm = 0;
                                        for (int k2 = 0; k2 < ng; k2++) gm |= m->svm[g[k2]];
                                        gm &= lmask;
                                        if (!gm) continue;
                                        for (int L = 0; L < nOLV; L++) {
                                            if (!(gm >> L & 1)) continue;
                                            const double *A = OLV[L].p;
                                            double ab[3] = {W[r][0] - A[0], W[r][1] - A[1], W[r][2] - A[2]},
                                                   ll = dot3(ab, ab);
                                            if (ll > OLV[L].r2) continue;
                                            int hit = 0;
                                            for (int y = 0; y < nRDY && !hit; y++) {
                                                double ac[3] = {RDY[y].sc[0] - A[0], RDY[y].sc[1] - A[1],
                                                                RDY[y].sc[2] - A[2]},
                                                       t = fmax(0, fmin(1, dot3(ac, ab) / (ll + 1e-12))),
                                                       e[3] = {ac[0] - ab[0] * t, ac[1] - ab[1] * t, ac[2] - ab[2] * t};
                                                if (dot3(e, e) < RDY[y].sr * RDY[y].sr) hit = 1;
                                            }
                                            if (!hit) continue;
                                            int first = 1;
                                            for (int k2 = 0; k2 < ng; k2++) {
                                                int v = g[k2];
                                                if (!(m->svm[v] >> L & 1)) continue;
                                                double nv3[3] = {md->vn[v][0], md->vn[v][1], md->vn[v][2]};
                                                /* 빛을 등짐 (ab = 빛 → 꼭짓점) */
                                                if (ab[0] * nv3[0] / s[0] + ab[1] * nv3[1] / s[1] +
                                                        ab[2] * nv3[2] / s[2] >=
                                                    0)
                                                    continue;
                                                double f = opxF(&OLV[L], W[v], nv3);
                                                if (f < 0.002) continue;
                                                if (m->ndvl == m->cdvl) {
                                                    m->cdvl = m->cdvl ? m->cdvl * 2 : 256;
                                                    m->dvl = jb_realloc(m->dvl, sizeof(int) * 2 * m->cdvl);
                                                    m->dvf = jb_realloc(m->dvf, sizeof(float) * m->cdvl);
                                                }
                                                m->dvl[2 * m->ndvl] = v;
                                                m->dvl[2 * m->ndvl + 1] = L | (first ? 256 : 0);
                                                m->dvf[m->ndvl++] = (float)f;
                                                first = 0;
                                            }
                                        }
                                    }
                                    m->dvKey = dk;
                                }
                                /* 지난 프레임에 뺀 것 되돌림 */
                                for (int i2 = 0; i2 < m->ndvl; i2++) {
                                    int v = m->dvl[2 * i2];
                                    memcpy(F + v * 3, m->slc + v * 3, sizeof(float) * 3);
                                }
                                int blk = 0;
                                /* 지금 공 둘레 → 삼각형 순으로 막히면 그 빛만 뺌 (같은 자리 무리는 첫 짝에서 한 번)
                                 * */
                                for (int i2 = 0; i2 < m->ndvl; i2++) {
                                    int v = m->dvl[2 * i2], L = m->dvl[2 * i2 + 1] & 255;
                                    /* sqrt 없이 지금 공 둘레와 선분 거리 */
                                    if (m->dvl[2 * i2 + 1] & 256) {
                                        blk = 0;
                                        const double *A = OLV[L].p;
                                        double aw[3] = {W[v][0] - A[0], W[v][1] - A[1], W[v][2] - A[2]},
                                               ww = dot3(aw, aw) + 1e-12;
                                        int nr_ = 0;
                                        for (int y = 0; y < nRDY && !nr_; y++) {
                                            double ac[3] = {RDY[y].c[0] - A[0], RDY[y].c[1] - A[1], RDY[y].c[2] - A[2]},
                                                   t = dot3(ac, aw);
                                            if (t < 0) t = 0;
                                            if (t > ww) t = ww;
                                            double tt = t / ww,
                                                   e[3] = {ac[0] - aw[0] * tt, ac[1] - aw[1] * tt, ac[2] - aw[2] * tt};
                                            if (dot3(e, e) < RDY[y].r * RDY[y].r) nr_ = 1;
                                        }
                                        if (nr_) {
                                            double a2[3], d[3] = {-aw[0], -aw[1], -aw[2]}, dl = sqrt(ww);
                                            for (int q = 0; q < 3; q++) a2[q] = W[v][q] + d[q] / dl * 0.08;
                                            blk = rtDyn(A, a2);
                                        }
                                    }
                                    if (blk)
                                        for (int q = 0; q < 3; q++) F[v * 3 + q] -= m->dvf[i2] * (float)OLV[L].c[q];
                                }
                                DBG_PL += m->ndvl;
                                DBG_T[0] += perf_now() - t0d;
                                opl = F;
                            }
                        }
                    }
                }
            }
        }
        float *mdSky = skyOn ? md->sky : NULL;
        /* 동굴 안 물체: 그 자리의 하늘빛만큼 해 · 둘레 빛 */
        double skyO = !skyOn || md->cave ? 1 : nCAVES ? cave_sky_at(P_[0], P_[1], P_[2]) : 1;
        if (skyO < 0.04) skyO = 0.04;
        if (md->cave) T3_GROUND = GLON ? -1 : -3; /* 동굴 = 지형 층 (기본 그리기 · 지형과 깊이로 섞임) */
        else if (md->nv >= 3) {
            double y0 = W[0][1], y1 = y0, x0 = W[0][0], x1 = x0, z0 = W[0][2], z1 = z0;
            /* (최적화) 돌리지 않은 물체: 모델 상자 (캐시) × 크기 + 자리 — 꼭짓점을 매 프레임 다 훑지 않음 */
            if (!m->rot[0] && !m->rot[1] && !m->rot[2] && !sf && md->bbN == md->nv && md->bbV == (const void *)md->v &&
                !ENVON("JDH_NOBBC")) {
                for (int a = 0; a < 3; a++) {
                    double u = md->bbl[a] * s[a], v = md->bbh[a] * s[a], lo = u < v ? u : v, hi = u < v ? v : u;
                    if (a == 0) {
                        x0 = P_[0] + lo;
                        x1 = P_[0] + hi;
                    } else if (a == 1) {
                        y0 = P_[1] + lo;
                        y1 = P_[1] + hi;
                    } else {
                        z0 = P_[2] + lo;
                        z1 = P_[2] + hi;
                    }
                }
            } else {
                for (int k = 1; k < md->nv; k++) {
                    const double *w = W[k];
                    y0 = w[1] < y0 ? w[1] : y0;
                    y1 = w[1] > y1 ? w[1] : y1;
                    x0 = w[0] < x0 ? w[0] : x0;
                    x1 = w[0] > x1 ? w[0] : x1;
                    z0 = w[2] < z0 ? w[2] : z0;
                    z1 = w[2] > z1 ? w[2] : z1;
                }
                if (!sf && md->bbV != (const void *)md->v) {
                    double l[3] = {md->v[0][0], md->v[0][1], md->v[0][2]}, h[3] = {l[0], l[1], l[2]};
                    for (int k = 1; k < md->nv; k++)
                        for (int a = 0; a < 3; a++) {
                            double q = md->v[k][a];
                            if (q < l[a]) l[a] = q;
                            if (q > h[a]) h[a] = q;
                        }
                    memcpy(md->bbl, l, sizeof l);
                    memcpy(md->bbh, h, sizeof h);
                    md->bbN = md->nv;
                    md->bbV = (const void *)md->v;
                }
            }
            /* 얇은 판 (setCube 바닥 · 납작한 그림자 원판) 도 바닥 — 두께가 가로 · 깊이의 2% 이하 · 0.25 이하면 윗면
             * 높이 (y1) 의 바닥으로 */
            double th = y1 - y0, sp = fmin(x1 - x0, z1 - z0);
            if ((th <= 1e-4 * (1 + fabs(y0)) || (th <= 0.02 * sp && th <= 0.25)) && C3E[1] > y1) {
                int g = -1;
                for (int k = 0; k < nG3; k++)
                    if (fabs(G3[k] - y1) <= 1e-4 * (1 + fabs(y1))) g = k;
                if (g < 0 && nG3 < 64) {
                    G3[nG3] = y1;
                    g = nG3++;
                }
                T3_GROUND = g;
            }
            /* 기본 그리기: 입자 액체 = 가장 낮은 입자 높이의 바닥 층 (삼각형은 바닥 아님 · 그 아래 물체가 먼저) */
            else if (md->liq && !GLON && C3E[1] > md->liqY) {
                double lv = md->liqY;
                int g = -1;
                for (int k = 0; k < nG3; k++)
                    if (fabs(G3[k] - lv) <= 1e-4 * (1 + fabs(lv))) g = k;
                if (g < 0 && nG3 < 64) {
                    G3[nG3] = lv;
                    nG3++;
                }
            }
            /* 기본 그리기: setClarity 액체 = 수면 높이의 바닥 (지형 물가가 수면 위에 그려짐 · 깊이 버퍼가 없으므로)
             * */
            else if (T3_WS && !GLON) {
                double lv = 0;
                for (int k = 0; k < nWAT; k++)
                    if (WMD[k] == md) lv = WAT[k][4];
                if (C3E[1] > lv) {
                    int g = -1;
                    for (int k = 0; k < nG3; k++)
                        if (fabs(G3[k] - lv) <= 1e-4 * (1 + fabs(lv))) g = k;
                    if (g < 0 && nG3 < 64) {
                        G3[nG3] = lv;
                        g = nG3++;
                    }
                    T3_GROUND = g;
                }
            }
        }
        for (int pi = 0; pi < md->np; pi++) {
            Part3 *pt = &md->p[pi];
            /* 면 전체가 뒤를 보거나 화면 밖이면 여기서 끝 — 면 오브젝트 (넓게 흩어진 메모리) · 색 · 그림을 읽지 않음
             * (상자는 여섯 면 중 셋이 늘 뒷면) */
            if (pt->ntri <= 4 && !VC && !(T3_RTR && m->rtr)) {
                int vis = 0;
                for (int ti = 0; ti < pt->ntri && !vis; ti++) {
                    int ia = pt->t[ti][0], ib = pt->t[ti][1], ic = pt->t[ti][2];
                    if (mirror) {
                        int q = ib;
                        ib = ic;
                        ic = q;
                    }
                    double e1[3] = {W[ib][0] - W[ia][0], W[ib][1] - W[ia][1], W[ib][2] - W[ia][2]},
                           e2[3] = {W[ic][0] - W[ia][0], W[ic][1] - W[ia][1], W[ic][2] - W[ia][2]}, nn[3],
                           toE[3] = {C3E[0] - W[ia][0], C3E[1] - W[ia][1], C3E[2] - W[ia][2]};
                    cross3(e1, e2, nn);
                    vis = dot3(nn, toE) > 0 && !triOut(Cm[ia], Cm[ib], Cm[ic]);
                }
                if (!vis) continue;
            }
            Obj *fo = m->vf ? (pi < m->nvf ? m->vf[pi] : NULL) : pi < m->nf ? faceObj(m, pi) : NULL;
            if (fo && (fo->off || fo->alpha == 0)) continue;
            Obj *co = fo && !md->own ? fo : o;
            const char *hex = adjHex(co, co == fo ? fo->color : pt->color[0] ? pt->color : o->color);
            int al = fo && fo->alpha >= 0 ? fo->alpha : 255;
            if (o->alpha >= 0) al = al * o->alpha / 255;
            int r, g, b;
            hexRGB(hex, &r, &g, &b);
            if (fo && fo->m3 && fo->m3->vsrc) r = g = b = 255;
            double fl_ = fluoOf(m, fo);
            if (T3_RTR && !m->rtr) { /* 거울 금속: 흡수 자리 = −1 (표시) · 몸 색 자리 = 금속 색 · 알파 자리 = 반사율 */
                T3_SG = MIRON && mirIn(o) ? -2 : -1;
                T3_A0 = (int)lrint(fmin(1, m->metal) * 255);
                for (int q = 0; q < 3; q++) T3_BC[q] = (unsigned char)fmin(255, m->metalC[q] * 255);
            } else if (T3_RTR) {
                double L0 = fmax(1e-3, md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2]))));
                T3_SG = (float)(-log(1 - fmin(al, 247) / 255.0) / L0);
                T3_A0 = al;
                T3_IOR = (m->refr == 2 || (m->refr == 0 && !OPX_REFR)) ? 1.0f : m->ior > 0 ? m->ior : 1.4f;
                /* 산란 색 = 몸 색 × 고른 빛 (면 방향과 상관없이) */
                double li = CAM3.amb + (1 - CAM3.amb) * 0.65;
                T3_BC[0] = (unsigned char)fmin(255, r * li);
                T3_BC[1] = (unsigned char)fmin(255, g * li);
                T3_BC[2] = (unsigned char)fmin(255, b * li);
            }
            double uvm[8];
            SDL_Texture *tex = md->own ? NULL : faceTex(fo, uvm);
            if (tex && pt->uv && fo->caOn) r = g = b = 255;
            /* 내장 텍스쳐 (잎 · 껍질 = 투명 / 불투명뿐) */
            T3_FR = tex && fo && fo->tex.path && !strncmp(fo->tex.path, "terra/", 6) ? 2 : 0;
            int pbS = pbo_ && (m->pb || pt->pm);
            const float(*NRM)[9] = (const float(*)[9])(pt->nrm ? pt->nrm : pbS ? pt->fnrm : NULL);
            /* 부드러운 음영 (oje.setSmooth · setShape) — 꼭짓점마다 빛을 재서 삼각형 안을 섞음 */
            int smP = ((m->smo > 0 && pt->nrm) || pbS) && !sf;
            double pc[3] = {0, 0, 0}; /* 광원은 면 (부분) 가운데에서 잼 — 삼각형마다 재면 같은 면에 금이 보임 */
            if ((nLO || (nOLV && !opl)) && pt->ntri) {
                for (int ti = 0; ti < pt->ntri; ti++)
                    for (int q = 0; q < 3; q++)
                        for (int a = 0; a < 3; a++) pc[a] += W[pt->t[ti][q]][a];
                for (int a = 0; a < 3; a++) pc[a] /= 3.0 * pt->ntri;
            }
            int tf = 0;
            if (pt->ntri >= 64 && !sf && !T3_RTR && !T3_BL && !T3_WS && !T3_GRS && !T3_GASV && !MIRP && !pbS &&
                !(m->metal > 0) && !OJE_RMODE && (GLON || !nWAT) && WUND < 0) {
                static int off = -1;
                if (off < 0) off = getenv("JDH_NOTRIPAR") != NULL;
                if (!off) {
                    TfCx Q;
                    memset(&Q, 0, sizeof Q);
                    Q.o = o;
                    Q.fo = fo;
                    Q.m = m;
                    Q.md = md;
                    Q.pt = pt;
                    Q.W = W;
                    Q.C = Cm;
                    Q.xf = &xf;
                    Q.s = s;
                    Q.mirror = mirror;
                    Q.r = r;
                    Q.g = g;
                    Q.b = b;
                    Q.al = al;
                    Q.smP = smP;
                    Q.useF = !NRM;
                    Q.NRM = NRM;
                    Q.nLO = nLO;
                    Q.LO = LO;
                    Q.uvm = uvm;
                    Q.opl = opl;
                    Q.sky = mdSky;
                    Q.svm = svm;
                    Q.ovis = ovp != NULL;
                    Q.skyO = skyO;
                    memcpy(Q.pc, pc, sizeof pc);
                    int fg_ = fo && fo->m3 && fo->m3->glow > 0;
                    Q.gk = fg_ ? fo->m3->glow : m->glow;
                    memcpy(Q.gc, fg_ ? fo->m3->glowC : m->glowC, sizeof Q.gc);
                    if (tex && pt->uv) {
                        SDL_Texture *t0 = tex;
                        if (T3_IMG && !GLON) {
                            if (OJE_EXR > 0 && T3_ND > OJE_EXR)
                                t0 = imgTexLod(T3_IMG, 1 + (int)floor(log2(T3_ND / OJE_EXR)));
                            else if (md->cave)
                                for (int L = 1; L < 4; L++) Q.tex[L] = imgTexLod(T3_IMG, L);
                            else if (T3_PX > 0 && T3_PX < 200)
                                t0 = imgTexLod(T3_IMG, T3_PX < 45 ? 3 : T3_PX < 100 ? 2 : 1);
                        }
                        Q.tex[0] = t0;
                    }
                    if (!tfPart(&Q)) continue;
                    tf = 1;
                }
            }
            for (int ti = 0; ti < pt->ntri; ti++) {
                if (tf && TFC[ti] != 2) continue;
                int ia = pt->t[ti][0], ib = pt->t[ti][1], ic = pt->t[ti][2];
                double(*W)[3] = W0, (*Cm)[3] = Cm0;
                /* 사라진 조각 (setDebrisLife) */
                if (VC && sf->cgone && VC[ia] == VC[ib] && VC[ia] == VC[ic] && sf->cgone[VC[ia]]) continue;
                /* 두 조각에 걸친 삼각형: 가운데 자리의 조각 하나로 세 꼭짓점을 다시 셈 */
                if (VC && (VC[ia] != VC[ib] || VC[ia] != VC[ic])) {
                    double q[3];
                    for (int a = 0; a < 3; a++)
                        q[a] = ((md->v[ia][a] + md->v[ib][a] + md->v[ic][a]) / 3 - sf->lo[a]) / sf->ext[a];
                    int cc = soft_comp(sf, q), ix[3] = {ia, ib, ic};
                    if (sf->cgone && sf->cgone[cc]) continue;
                    for (int e = 0; e < 3; e++) {
                        const double *v = md->v[ix[e]];
                        double qq[3], d[3];
                        for (int a = 0; a < 3; a++) qq[a] = (v[a] - sf->lo[a]) / sf->ext[a];
                        soft_at_c(sf, qq, cc, d);
                        xf3(&xf, v[0] + d[0] * sf->ext[0], v[1] + d[1] * sf->ext[1], v[2] + d[2] * sf->ext[2], Wx[e],
                            Cx[e]);
                    }
                    W = Wx;
                    Cm = Cx;
                    ia = 0;
                    ib = 1;
                    ic = 2;
                }
                if (mirror) {
                    int q = ib;
                    ib = ic;
                    ic = q;
                }
                double e1[3] = {W[ib][0] - W[ia][0], W[ib][1] - W[ia][1], W[ib][2] - W[ia][2]},
                       e2[3] = {W[ic][0] - W[ia][0], W[ic][1] - W[ia][1], W[ic][2] - W[ia][2]}, nn[3];
                cross3(e1, e2, nn);
                double toE[3] = {C3E[0] - W[ia][0], C3E[1] - W[ia][1], C3E[2] - W[ia][2]};
                if (dot3(nn, toE) <= 0) { /* 뒷면 (정규화 전에 — 방향만 봄) */
                    if (T3_RTR && m->rtr) { /* 사실적 투명: 뒷면 = 두께 (빛 계산 없음) · 거울 금속은 앞면만 */
                        CV A, B, Cv;
                        memset(&A, 0, sizeof A);
                        memset(&B, 0, sizeof B);
                        memset(&Cv, 0, sizeof Cv);
                        memcpy(A.c, Cm[ia], sizeof A.c);
                        memcpy(B.c, Cm[ib], sizeof B.c);
                        memcpy(Cv.c, Cm[ic], sizeof Cv.c);
                        int vn0 = T3_VN;
                        T3_VN = 0;
                        static int flatB = -1;
                        if (flatB < 0) flatB = getenv("JDH_FLATBACK") != NULL;
                        /* 뒷면도 매끈한 법선 (나가는 빛이 삼각형마다 꺾여 렌즈 속에 톱니 · 칸이 생김) */
                        if (smP && NRM && !flatB) {
                            CV *cvp[3] = {&A, &B, &Cv};
                            int kk[3] = {0, mirror ? 2 : 1, mirror ? 1 : 2};
                            for (int q = 0; q < 3; q++) {
                                const float *N = NRM[ti] + kk[q] * 3;
                                double x = N[0] / (fabs(s[0]) > 1e-12 ? s[0] : 1e-12),
                                       y = N[1] / (fabs(s[1]) > 1e-12 ? s[1] : 1e-12),
                                       z = N[2] / (fabs(s[2]) > 1e-12 ? s[2] : 1e-12), t;
                                t = x * xf.cz - y * xf.sz;
                                y = x * xf.sz + y * xf.cz;
                                x = t;
                                t = y * xf.cx - z * xf.sx;
                                z = y * xf.sx + z * xf.cx;
                                y = t;
                                t = x * xf.cy + z * xf.sy;
                                z = -x * xf.sy + z * xf.cy;
                                x = t;
                                double vn[3] = {x, y, z};
                                norm3(vn);
                                if (dot3(vn, nn) < 0) {
                                    vn[0] = -vn[0];
                                    vn[1] = -vn[1];
                                    vn[2] = -vn[2];
                                }
                                for (int qq = 0; qq < 3; qq++) cvp[q]->wn[qq] = (float)vn[qq];
                            }
                            T3_VN = 1;
                        }
                        SDL_Color c0 = {0, 0, 0, 255};
                        int sm0 = T3_SM, ws0 = T3_WS;
                        T3_SM = 0;
                        T3_WS = 0;
                        T3_RTB = 1;
                        triEmit(A, B, Cv, c0, NULL, NULL);
                        T3_RTB = 0;
                        T3_SM = sm0;
                        T3_WS = ws0;
                        T3_VN = vn0;
                    }
                    continue;
                }
                if (triOut(Cm[ia], Cm[ib], Cm[ic])) continue;
                norm3(nn);
                /* 흐림 거리 2배 밖 = 안 보임 */
                if (OJE_EXR > 0 && triDist2(C3E, W[ia], W[ib], W[ic]) > 4 * OJE_EXR * OJE_EXR) continue;
                if (OJE_RMODE) { /* range: 눈에서 거리 안의 폴리곤만 · watchable: 화면 (시야) 안에 걸친 폴리곤만 (+ 거리) */
                    if (OJE_RDIST > 0 && triDist2(C3E, W[ia], W[ib], W[ic]) > OJE_RDIST * OJE_RDIST) continue;
                    if (OJE_RMODE == 2) {
                        int out = Cm[ia][2] < NEAR3 && Cm[ib][2] < NEAR3 && Cm[ic][2] < NEAR3;
                        for (int k = 0; k < 4 && !out; k++)
                            out = frPlane(k, Cm[ia]) < 0 && frPlane(k, Cm[ib]) < 0 && frPlane(k, Cm[ic]) < 0;
                        if (out) continue;
                    }
                }
                double lit = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light));
                lit *= mdSky ? fmax(0.04, (mdSky[pt->t[ti][0]] + mdSky[pt->t[ti][1]] + mdSky[pt->t[ti][2]]) / 3) : skyO;
                double lc[3] = {lit, lit, lit};
                if (nLO) {
                    const double *ctr = pc;
                    for (int L = 0; L < nLO; L++) {
                        Obj *lo = LO[L];
                        if (lo == o) continue;
                        double d[3] = {lo->pos[0] - ctr[0], lo->pos[1] - ctr[1], lo->m3->z - ctr[2]}, dd = dot3(d, d),
                               dl_ = sqrt(dd);
                        double f = dl_ < 1e-9 ? 1 : fmax(0, dot3(nn, d) / dl_);
                        f *= lo->m3->lightK / (1 + dd / 16);
                        for (int q = 0; q < 3; q++) lc[q] += f * lo->m3->lightC[q];
                    }
                }
                if (opl) {
                    for (int q = 0; q < 3; q++)
                        lc[q] +=
                            (opl[pt->t[ti][0] * 3 + q] + opl[pt->t[ti][1] * 3 + q] + opl[pt->t[ti][2] * 3 + q]) / 3;
                } else if (nOLV) {
                    if (svm)
                        for (int L = 0; L < nOLV; L++)
                            ovis[L] = (opxVb(svm, pt->t[ti][0], L, W[pt->t[ti][0]]) +
                                       opxVb(svm, pt->t[ti][1], L, W[pt->t[ti][1]]) +
                                       opxVb(svm, pt->t[ti][2], L, W[pt->t[ti][2]])) /
                                      3;
                    opxAdd(pc, nn, ovp, lc);
                }
                double gk = fo && fo->m3 && fo->m3->glow > 0 ? fo->m3->glow : m->glow;
                const double *gc = fo && fo->m3 && fo->m3->glow > 0 ? fo->m3->glowC : m->glowC;
                /* 형광: 빛 · 그늘 없이 제 색 그대로 */
                if (fl_ > 0)
                    for (int q = 0; q < 3; q++) lc[q] = lc[q] * (1 - fl_) + fl_;
                double cr = r * lc[0] + 255 * gk * gc[0], cg = g * lc[1] + 255 * gk * gc[1],
                       cb = b * lc[2] + 255 * gk * gc[2];
                if (m->metal > 0 && !T3_RTR) {
                    double P3[3] = {(W[ia][0] + W[ib][0] + W[ic][0]) / 3, (W[ia][1] + W[ib][1] + W[ic][1]) / 3,
                                    (W[ia][2] + W[ib][2] + W[ic][2]) / 3},
                           bs[3] = {cr, cg, cb}, mo[3];
                    metalCol(m, P3, nn, bs, mo);
                    cr = mo[0];
                    cg = mo[1];
                    cb = mo[2];
                }
                if (pbS) {
                    double P3[3] = {(W[ia][0] + W[ib][0] + W[ic][0]) / 3, (W[ia][1] + W[ib][1] + W[ic][1]) / 3,
                                    (W[ia][2] + W[ib][2] + W[ic][2]) / 3},
                           bs[3] = {r, g, b}, gg[3] = {gk * gc[0], gk * gc[1], gk * gc[2]}, mo[3];
                    pbrCol(m, pt, P3, nn, bs, gg, skyO, mo);
                    cr = mo[0];
                    cg = mo[1];
                    cb = mo[2];
                }
                int alT = al;
                if (md->wat && WATSH && al < 255) { /* 물: 비스듬히 볼수록 덜 비침 (프레넬 · 슐리크) · 거품은 안 비침 */
                    double vv[3] = {C3E[0] - (W[ia][0] + W[ib][0] + W[ic][0]) / 3,
                                    C3E[1] - (W[ia][1] + W[ib][1] + W[ic][1]) / 3,
                                    C3E[2] - (W[ia][2] + W[ib][2] + W[ic][2]) / 3};
                    norm3(vv);
                    double fr = watFres(fabs(dot3(nn, vv)), md->wf0 > 0 ? md->wf0 : 0.02),
                           fo = pt->fm ? fmax(pt->fm[ti][0], fmax(pt->fm[ti][1], pt->fm[ti][2])) : 0;
                    fr = fr + (1 - fr) * 0.5 * fo;
                    alT = (int)(al + (255 - al) * fr);
                }
                SDL_Color col = {(Uint8)fmin(255, cr), (Uint8)fmin(255, cg), (Uint8)fmin(255, cb), (Uint8)alT};
                if (Cm[ia][2] > NEAR3 && Cm[ib][2] > NEAR3 && Cm[ic][2] > NEAR3) {
                    if (nH3 == capH3) {
                        capH3 = capH3 ? capH3 * 2 : 256;
                        H3 = jb_realloc(H3, sizeof(Hit3) * capH3);
                    }
                    Hit3 *ht = &H3[nH3++];
                    ht->face = fo;
                    ht->model = o;
                    int ix[3] = {ia, ib, ic};
                    for (int q = 0; q < 3; q++) {
                        ht->x[q] = (float)(C3W / 2 + C3f * Cm[ix[q]][0] / Cm[ix[q]][2]);
                        ht->y[q] = (float)(C3H / 2 - C3f * Cm[ix[q]][1] / Cm[ix[q]][2]);
                    }
                    ht->depth = (float)((Cm[ia][2] + Cm[ib][2] + Cm[ic][2]) / 3);
                    ht->lay = T3_GROUND;
                    ht->ymax = (float)fmax(W[ia][1], fmax(W[ib][1], W[ic][1]));
                }
                CV A, B, Cv;
                A.fo = B.fo = Cv.fo = 0;
                memcpy(A.c, Cm[ia], sizeof A.c);
                memcpy(B.c, Cm[ib], sizeof B.c);
                memcpy(Cv.c, Cm[ic], sizeof Cv.c);
                const float *uv = pt->uv ? pt->uv[ti] : NULL;
                int ka = mirror ? 0 : 0, kb = mirror ? 2 : 1, kc = mirror ? 1 : 2;
                if (smP) { /* 모서리 법선 → 세계 (크기로 나눈 뒤 모델과 같은 차례로 돌림) → 빛 */
                    CV *cvp[3] = {&A, &B, &Cv};
                    int kk[3] = {ka, kb, kc}, wi[3] = {ia, ib, ic};
                    /* 재질을 준 평평한 면 = 면 법선으로 꼭짓점마다 (큰 바닥이 삼각형 경계로 갈리지 않게) */
                    float fN[9];
                    int useF = !NRM || (m->smo <= 0 && NRM == (const float(*)[9])pt->nrm);
                    if (useF) {
                        const double *p0 = md->v[pt->t[ti][0]], *p1 = md->v[pt->t[ti][1]], *p2 = md->v[pt->t[ti][2]];
                        double e1[3], e2[3], c3[3];
                        for (int q = 0; q < 3; q++) {
                            e1[q] = p1[q] - p0[q];
                            e2[q] = p2[q] - p0[q];
                        }
                        cross3(e1, e2, c3);
                        norm3(c3);
                        for (int q = 0; q < 9; q++) fN[q] = (float)c3[q % 3];
                    }
                    /* (최적화) 같은 꼭짓점 · 같은 모서리 법선이면 이 물체 안에서 빛을 한 번만 셈 (매끈한 공 =
                     * 꼭짓점마다 삼각형 6 개가 나눔) · JDH_NOVLC=1 = 모서리마다 */
                    static int vlcOff = -1;
                    if (vlcOff < 0) vlcOff = getenv("JDH_NOVLC") != NULL;
                    static float *VLN, *VLL;
                    static unsigned *VLS;
                    static unsigned VLG;
                    static int VLcap;
                    int vlc = !vlcOff && !mdSky && !(md->wat && WATSH);
                    if (vlc) {
                        if (md->nv > VLcap) {
                            VLcap = md->nv;
                            VLN = jb_realloc(VLN, sizeof(float) * 3 * VLcap);
                            VLL = jb_realloc(VLL, sizeof(float) * 6 * VLcap);
                            VLS = jb_realloc(VLS, sizeof(unsigned) * VLcap);
                            memset(VLS, 0, sizeof(unsigned) * VLcap);
                            VLG = 0;
                        }
                        static const void *VLo;
                        static int VLti = -1, VLp = -1;
                        if (VLo != (const void *)o || ti <= VLti || pi != VLp) {
                            if (++VLG == 0) {
                                memset(VLS, 0, sizeof(unsigned) * VLcap);
                                VLG = 1;
                            }
                            VLo = o;
                            VLp = pi;
                        }
                        VLti = ti;
                    }
                    for (int q = 0; q < 3; q++) {
                        const float *N = useF ? fN + kk[q] * 3 : NRM[ti] + kk[q] * 3;
                        if (vlc) {
                            int vi = wi[q];
                            float sg = 0;
                            if (VLS[vi] == VLG && VLN[vi * 3] == N[0] && VLN[vi * 3 + 1] == N[1] &&
                                VLN[vi * 3 + 2] == N[2]) {
                                const float *c = VLL + vi * 6;
                                double vn[3] = {c[3], c[4], c[5]};
                                sg = dot3(vn, nn) < 0 ? -1.f : 1.f;
                                if (sg > 0) {
                                    for (int qq = 0; qq < 3; qq++) {
                                        cvp[q]->l[qq] = c[qq];
                                        cvp[q]->wn[qq] = c[3 + qq];
                                    }
                                    continue;
                                }
                            }
                        }
                        double x = N[0] / (fabs(s[0]) > 1e-12 ? s[0] : 1e-12),
                               y = N[1] / (fabs(s[1]) > 1e-12 ? s[1] : 1e-12),
                               z = N[2] / (fabs(s[2]) > 1e-12 ? s[2] : 1e-12), t;
                        t = x * xf.cz - y * xf.sz;
                        y = x * xf.sz + y * xf.cz;
                        x = t;
                        t = y * xf.cx - z * xf.sx;
                        z = y * xf.sx + z * xf.cx;
                        y = t;
                        t = x * xf.cy + z * xf.sy;
                        z = -x * xf.sy + z * xf.cy;
                        x = t;
                        double vn[3] = {x, y, z};
                        norm3(vn);
                        if (dot3(vn, nn) < 0) {
                            vn[0] = -vn[0];
                            vn[1] = -vn[1];
                            vn[2] = -vn[2];
                        }
                        double li = (CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(vn, CAM3.light))) *
                                    (mdSky ? fmax(0.04, mdSky[pt->t[ti][kk[q]]]) : skyO),
                               l3[3] = {li, li, li};
                        for (int L = 0; L < nLO; L++) {
                            Obj *lo = LO[L];
                            if (lo == o) continue;
                            const double *wp = W[wi[q]];
                            double d[3] = {lo->pos[0] - wp[0], lo->pos[1] - wp[1], lo->m3->z - wp[2]}, dd = dot3(d, d),
                                   dl_ = sqrt(dd);
                            double f = dl_ < 1e-9 ? 1 : fmax(0, dot3(vn, d) / dl_);
                            f *= lo->m3->lightK / (1 + dd / 16);
                            for (int qq = 0; qq < 3; qq++) l3[qq] += f * lo->m3->lightC[qq];
                        }
                        if (opl)
                            for (int qq = 0; qq < 3; qq++) l3[qq] += opl[wi[q] * 3 + qq];
                        else if (nOLV) {
                            if (svm)
                                for (int L = 0; L < nOLV; L++) ovis[L] = opxVb(svm, wi[q], L, W[wi[q]]);
                            opxAdd(W[wi[q]], vn, ovp, l3);
                        }
                        /* 물: 하늘 반사 (프레넬) + 햇빛 반짝임 */
                        if (md->wat && WATSH) {
                            double fo = pt->fm ? pt->fm[ti][kk[q]] : 0;
                            watShade(md, W[wi[q]], vn, r, g, b, li, fo, l3);
                            cvp[q]->fo = (float)fo;
                        }
                        /* 금속 = 꼭짓점마다 */
                        if (m->metal > 0 && !T3_RTR) {
                            double bs[3] = {r * l3[0], g * l3[1], b * l3[2]}, mo[3];
                            metalCol(m, W[wi[q]], vn, bs, mo);
                            l3[0] = mo[0] / fmax(r, 1);
                            l3[1] = mo[1] / fmax(g, 1);
                            l3[2] = mo[2] / fmax(b, 1);
                        }
                        if (pbS) {
                            double bs[3] = {r, g, b}, gg[3] = {0, 0, 0}, mo[3];
                            pbrCol(m, pt, W[wi[q]], vn, bs, gg, skyO, mo);
                            l3[0] = mo[0] / fmax(r, 1);
                            l3[1] = mo[1] / fmax(g, 1);
                            l3[2] = mo[2] / fmax(b, 1);
                        }
                        if (fl_ > 0)
                            for (int qq = 0; qq < 3; qq++) l3[qq] = l3[qq] * (1 - fl_) + fl_; /* 형광 */
                        for (int qq = 0; qq < 3; qq++) {
                            cvp[q]->l[qq] = (float)l3[qq];
                            cvp[q]->wn[qq] = (float)vn[qq];
                        }
                        if (vlc) {
                            int vi = wi[q];
                            VLS[vi] = VLG;
                            memcpy(VLN + vi * 3, N, sizeof(float) * 3);
                            for (int qq = 0; qq < 3; qq++) {
                                VLL[vi * 6 + qq] = (float)l3[qq];
                                VLL[vi * 6 + 3 + qq] = (float)vn[qq];
                            }
                        }
                    }
                    SDL_Color bc = {(Uint8)r, (Uint8)g, (Uint8)b, (Uint8)alT};
                    col = bc;
                    for (int qq = 0; qq < 3; qq++) T3_GLA[qq] = (float)(255 * gk * gc[qq]);
                    T3_SM = 1;
                    T3_VN = T3_RTR;
                }
                A.u = uv ? uv[ka * 2] : 0;
                A.v = uv ? uv[ka * 2 + 1] : 0;
                B.u = uv ? uv[kb * 2] : 0;
                B.v = uv ? uv[kb * 2 + 1] : 0;
                Cv.u = uv ? uv[kc * 2] : 0;
                Cv.v = uv ? uv[kc * 2 + 1] : 0;
                /* 반복하는 UV (1 을 넘음 · .obj 의 타일 바닥 등): 삼각형마다 0 ~ 1 칸으로 옮기고 넘치는 것은 끝에
                 * 맞춤 (SDL 2 는 반복이 없음) */
                if (tex && uv) {
                    double ku = floor(fmin(A.u, fmin(B.u, Cv.u)) + 1e-6), kv = floor(fmin(A.v, fmin(B.v, Cv.v)) + 1e-6);
                    CV *z3[3] = {&A, &B, &Cv};
                    for (int q = 0; q < 3; q++) {
                        z3[q]->u = fmax(0, fmin(1, z3[q]->u - ku));
                        z3[q]->v = fmax(0, fmin(1, z3[q]->v - kv));
                    }
                }
                T3_YMAX = (float)fmax(W[ia][1], fmax(W[ib][1], W[ic][1]));
                /* 동굴 = 삼각형마다 밉맵 (그림 한 장이 화면에서 130 · 60 화소보다 작으면 줄인 그림) */
                if (md->cave && tex) {
                    double z = (Cm[ia][2] + Cm[ib][2] + Cm[ic][2]) / 3;
                    T3_PX = z > NEAR3 ? md->prm[pi < 3 ? pi : 0] * C3f / z : 0;
                }
                T3_DMAX = md->wat && md->name && (!strcmp(md->name, "sea") || !strcmp(md->name, "lake"));
                triEmit(A, B, Cv, col, tex && uv ? tex : NULL, tex && uv ? uvm : NULL);
                T3_SM = 0;
                T3_VN = 0;
                T3_DMAX = 0;
            }
        }
        T3_FR = 0;
        if (VC) fracFaces(o, sf, &xf, T3_GROUND, nLO, LO);
    }
    OLM = OPM = ~0ull;
    sparkEmit();
    lzFrame(dl);
    wkEmit3();
    ptcEmit3();
    fogEmit3();
    ultCloudEmit();
    vlineEmit3();
    T3_DF = 0;
    T3_RTR = 0;
    T3_BL = 0;
    R3P[2] = perf_now() - r3p0;
    r3p0 = perf_now();
    if (!nT3B && !nRIT) {
        if (nGasQ && !MIRP) gasPass(dl);
        return;
    }
    /* 층: 바닥 높이를 낮은 것부터 h1 < h2 … — 바닥 k 는 2k + 1 · 그 밖의 삼각형은 2 × (꼭대기가 위에 있는 바닥 수) —
     * 같은 층 안에서만 먼 것부터 */
    if (nG3) {
        int ord[64];
        for (int k = 0; k < nG3; k++) ord[k] = k;
        for (int a = 1; a < nG3; a++)
            for (int b = a; b > 0 && G3[ord[b - 1]] > G3[ord[b]]; b--) {
                int q = ord[b];
                ord[b] = ord[b - 1];
                ord[b - 1] = q;
            }
        int rank[64];
        for (int k = 0; k < nG3; k++) rank[ord[k]] = k;
        for (int i = 0; i < nT3B; i++) {
            Tri3 *T = &T3B[i];
            if (T->lay == -2) {
                T->lay = 0x30000000;
                continue;
            } /* 기체 층 = 맨 나중 */
            T->gd = 0;
            /* GL: 깊이 버퍼가 픽셀마다 가림 — 층으로 나누면 물가가 삼각형 모양 (톱니) 이 됨 · 바닥은 조금 뒤로 밀어
             * (polygon offset) 위에 놓인 것이 이김 */
            if (GLON) {
                T->gd = T->lay >= 0;
                T->lay = 0;
                continue;
            }
            if (T->lay >= 0) {
                T->lay = 3 * rank[T->lay] + 1;
                continue;
            }
            int n = 0;
            for (int k = 0; k < nG3; k++)
                if (T->ymax > G3[k] + 1e-4 * (1 + fabs(G3[k]))) n++;
            T->lay = T->lay == -3 ? 3 * n - 1 : 3 * n; /* 지형 삼각형 = 아래 바닥들 다음 · 물체 전 */
        }
        for (int i = 0; i < nH3; i++) { /* 누르기도 같은 층 */
            Hit3 *T = &H3[i];
            if (T->lay >= 0) {
                T->lay = 3 * rank[T->lay] + 1;
                continue;
            }
            int n = 0;
            for (int k = 0; k < nG3; k++)
                if (T->ymax > G3[k] + 1e-4 * (1 + fabs(G3[k]))) n++;
            T->lay = T->lay == -3 ? 3 * n - 1 : 3 * n;
        }
    } else {
        for (int i = 0; i < nT3B; i++) {
            T3B[i].gd = 0;
            T3B[i].lay = T3B[i].lay == -2 ? 0x30000000 : T3B[i].lay == -3 ? -1 : 0;
        }
        for (int i = 0; i < nH3; i++) H3[i].lay = H3[i].lay == -3 ? -1 : 0;
    }
    if (getenv("JDH_3D_STATS")) fprintf(stderr, "3D %d\n", nT3B);
    if (ctOn) CT_MS[ctC] += perf_now() - ctT;
    R3P[3] = perf_now() - r3p0;
    /* 층 → 깊이 (먼 것 먼저) → 넣은 차례 · 기수 정렬 (88 바이트 구조체 qsort 가 그리기의 절반이었음) */
    {
        double m0 = perf_now();
        triSort();
        R3_MS[1] += perf_now() - m0;
    }
    (void)0;
    if (GLON) {
        double m0 = perf_now();
        glDraw3();
#ifndef JB_WASM
        /* JDH_FRAMELOG: GPU 가 다 그릴 때까지 기다려 GL 시간 = 실제 GPU 시간 */
        {
            static int nf = -1;
            if (nf < 0) nf = getenv("JDH_FRAMELOG_NOFINISH") != NULL;
            if (FL_ON > 0 && G.Finish && !nf) G.Finish();
        } /* NOFINISH = GPU 를 기다리지 않고 기록 (실제 흐름 그대로 · GL 칸은 보내는 시간만) */
#endif
        R3_MS[2] += perf_now() - m0;
        if (nGasQ && !MIRP) gasPass(dl);
        return;
    }
#ifndef JB_WASM
    if (dbOn()) {
        double m0 = perf_now();
        int ok = dbDraw();
        R3_MS[2] += perf_now() - m0;
        if (ok) {
            if (nGasQ && !MIRP) gasPass(dl);
            return;
        }
    }
#endif
    static SDL_Vertex *VB;
    static int *IB;
    static int capVB;
    if (capVB < nT3B * 3) {
        capVB = nT3B * 3 + 256;
        VB = jb_realloc(VB, sizeof(SDL_Vertex) * capVB);
        IB = jb_realloc(IB, sizeof(int) * capVB);
        for (int i = 0; i < capVB; i++) IB[i] = i;
    }
    for (int i = 0; i < nT3B;) { /* 같은 텍스쳐가 이어지는 동안 한 번에 */
        SDL_Texture *t = T3B[T3O[i]].t;
        int j = i, n = 0;
        while (j < nT3B && T3B[T3O[j]].t == t) {
            memcpy(&VB[n], T3B[T3O[j]].v, sizeof(SDL_Vertex) * 3);
            n += 3;
            j++;
        }
        /* 3D 면 텍스쳐 = imgTexUp (키운 그림 + 선형) */
        if (t) {
            SDL_SetTextureColorMod(t, 255, 255, 255);
            SDL_SetTextureAlphaMod(t, 255);
        }
        SDL_RenderGeometry(ren, t, VB, n, IB, n);
        i = j;
    }
    if (nGasQ && !MIRP) gasPass(dl); /* SteamFunk 기체는 물체를 다 그린 뒤 (먼 기체부터) */
}
