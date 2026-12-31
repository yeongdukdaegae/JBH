/* render/r08a1_effects.c — 평면 거울 · 불꽃 · 입자 · 안개
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
static SDL_Texture *AAT;
static int AAW, AAH;

/* 평면 반사: 화면에 보이는 평평한 금속 (반사율 0.5 이상) 중 가장 크게 보이는 것 하나 → MPW · MIRO (없으면 0)
 *   평평함 = 넓이가 가장 큰 면 방향의 삼각형 넓이가 모델 전체의 35 % 넘음 (얇은 판 · 메쉬 평면) · 그 방향 중 카메라 쪽 면 */
static int mirFind(DrawList *dl) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOMIRROR") != NULL;
    if (off) return 0;
    double best = 0;
    int found = 0;
    static const void *CO[512];
    static double CP[512][4];
    int nC = 0;
    nMIRS = 0;
    for (int i = 0; i < dl->n; i++) {
        Obj *o = dl->v[i];
        if (o->kind != OK_M3D || o->off || !o->m3 || !o->m3->model || o->m3->metal < 0.5 || o->m3->rtr) continue;
        M3 *m = o->m3;
        Model3 *md = m->model;
        int nt = 0;
        for (int p = 0; p < md->np; p++) nt += md->p[p].ntri;
        if (nt < 1 || nt > 20000) continue;
        double s[3] = {o->scale[0], o->scale[1], m->sz}, P_[3] = {o->pos[0], o->pos[1], m->z}, Mm[9];
        rtXf(m, Mm);
        double ed[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]};
        if (dot3(ed, C3F) <= 0) continue; /* 카메라 뒤 */

        /* (최적화) 평평한지 · 면 방향은 크기를 곱한 모델 공간에서 한 번만 셈 (회전 · 자리와 상관없음) — 물체 · 모델 ·
         * 크기가 같으면 지난 결과에 회전 · 자리만 곱함 (JDH_NOMIRCACHE=1 = 매 프레임) */
        typedef struct {
            const void *o;
            const void *md;
            int nv;
            double k[3];
            signed char ok[2];
            double ns[2][3], dk[2], ag[2];
        } MfC;

        static MfC MFC[1024];
        static int mfOff = -1;
        if (mfOff < 0) mfOff = getenv("JDH_NOMIRCACHE") != NULL;
        MfC *mc = &MFC[((uintptr_t)o >> 4) & 1023];
        if (mfOff || mc->o != o || mc->md != md || mc->nv != md->nv || memcmp(mc->k, s, sizeof s)) {
            mc->o = o;
            mc->md = md;
            mc->nv = md->nv;
            memcpy(mc->k, s, sizeof s);
            mc->ok[0] = mc->ok[1] = 0;
#define MW(k, out) \
    do { \
        out[0] = md->v[k][0] * s[0]; \
        out[1] = md->v[k][1] * s[1]; \
        out[2] = md->v[k][2] * s[2]; \
    } while (0)
            double n0[3] = {0, 0, 0}, amax = 0, at = 0;
            for (int p = 0; p < md->np; p++)
                for (int t = 0; t < md->p[p].ntri; t++) {
                    const int *T = md->p[p].t[t];
                    double A[3], B[3], C[3];
                    MW(T[0], A);
                    MW(T[1], B);
                    MW(T[2], C);
                    double u[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]},
                           v[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]}, n[3];
                    cross3(u, v, n);
                    double a = sqrt(dot3(n, n));
                    at += a;
                    if (a > amax) {
                        amax = a;
                        for (int j = 0; j < 3; j++) n0[j] = n[j] / a;
                    }
                }
            if (amax > 0)
                for (int sg = 0; sg < 2; sg++) {
                    double nn[3] = {sg ? -n0[0] : n0[0], sg ? -n0[1] : n0[1], sg ? -n0[2] : n0[2]}, ag = 0,
                           dmax = -1e30;
                    for (int p = 0; p < md->np; p++)
                        for (int t = 0; t < md->p[p].ntri; t++) {
                            const int *T = md->p[p].t[t];
                            double A[3], B[3], C[3];
                            MW(T[0], A);
                            MW(T[1], B);
                            MW(T[2], C);
                            double u[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]},
                                   v[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]}, n[3];
                            cross3(u, v, n);
                            double a = sqrt(dot3(n, n));
                            if (a <= 0) continue;
                            if (dot3(n, nn) / a > 0.999 || dot3(n, nn) / a < -0.999) {
                                if (dot3(n, nn) > 0) ag += a;
                                double d0 = dot3(nn, A);
                                if (d0 > dmax) dmax = d0;
                            }
                        }
                    if (ag < 0.35 * at) continue;
                    mc->ok[sg] = 1;
                    memcpy(mc->ns[sg], nn, sizeof nn);
                    mc->dk[sg] = dmax;
                    mc->ag[sg] = ag;
                }
#undef MW
        }
        for (int sg = 0; sg < 2; sg++) {
            if (!mc->ok[sg]) continue;
            const double *ns = mc->ns[sg];
            double nn[3];
            for (int j = 0; j < 3; j++) nn[j] = ns[0] * Mm[j] + ns[1] * Mm[3 + j] + ns[2] * Mm[6 + j];
            double dmax = dot3(nn, P_) + mc->dk[sg], ag = mc->ag[sg];
            double e = dot3(nn, C3E) - dmax;
            if (e <= 1e-4) continue; /* 카메라가 이 면의 앞에 있어야 */
            double dd = dot3(ed, ed), sc = ag / fmax(dd, 1e-6);
            if (nC < 512) {
                CO[nC] = o;
                CP[nC][0] = nn[0];
                CP[nC][1] = nn[1];
                CP[nC][2] = nn[2];
                CP[nC][3] = dmax;
                nC++;
            }
            if (sc > best) {
                best = sc;
                found = 1;
                MIRO = o;
                MPW[0] = nn[0];
                MPW[1] = nn[1];
                MPW[2] = nn[2];
                MPW[3] = dmax;
            }
        }
    }
    /* 같은 평면의 다른 금속도 같은 거울 그림을 씀 */
    if (found)
        for (int i = 0; i < nC && nMIRS < 256; i++)
            if (CO[i] != MIRO && dot3(CP[i], MPW) > 0.999 && fabs(CP[i][3] - MPW[3]) < 0.01 + 0.002 * fabs(MPW[3])) {
                int dup = 0;
                for (int j = 0; j < nMIRS; j++) dup |= MIRS[j] == CO[i];
                if (!dup) MIRS[nMIRS++] = CO[i];
            }
    return found;
}
#ifndef JB_WASM
static GLuint mrFbo, mrTx[2];
static int mrW, mrH;
static GLint mrPrev; /* GL 거울 그림 판 (색 · 깊이) */

static int mrGLBegin(int w, int h) {
    if (!rtGLInit()) return 0;
    if (!mrFbo) {
        GX.GenFramebuffers(1, &mrFbo);
        GX.GenTextures(2, mrTx);
    }
    G.ActiveTexture(GL_TEXTURE4);
    GLint ob;
    G.GetIntegerv(GL_TEXTURE_BINDING_2D, &ob);
    if (mrW != w || mrH != h) {
        G.BindTexture(GL_TEXTURE_2D, mrTx[0]);
        G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        G.BindTexture(GL_TEXTURE_2D, mrTx[1]);
        G.TexImage2D(GL_TEXTURE_2D, 0, 0x81A6, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        G.TexParameteri(GL_TEXTURE_2D, 0x884C, GL_NONE);
        mrW = w;
        mrH = h;
    }
    G.BindTexture(GL_TEXTURE_2D, (GLuint)ob);
    G.ActiveTexture(GL_TEXTURE0);
    MRTEX = mrTx[0];
    SDL_RenderFlush(ren);
    G.GetIntegerv(0x8CA6, &mrPrev);
    GX.BindFramebuffer(0x8D40, mrFbo);
    GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, mrTx[0], 0);
    GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, mrTx[1], 0);
    if (GX.CheckFramebufferStatus(0x8D40) != 0x8CD5) {
        GX.BindFramebuffer(0x8D40, (GLuint)mrPrev);
        return 0;
    }
    GLfloat cc[4];
    GX.GetFloatv(GL_COLOR_CLEAR_VALUE, cc);
    int r, g, b;
    hexRGB(bgNow, &r, &g, &b);
    G.Viewport(0, 0, w, h);
    GX.ClearColor(r / 255.0f, g / 255.0f, b / 255.0f, 1);
    G.DepthMask(GL_TRUE);
    G.ClearDepth(1);
    G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    GX.ClearColor(cc[0], cc[1], cc[2], cc[3]);
    return 1;
}

static void mrGLEnd(void) { GX.BindFramebuffer(0x8D40, (GLuint)mrPrev); }
#endif
/* 거울 그림 한 번 (본 그림 전) — 성공하면 MIRON = 1 */
static void mirPass(DrawList *dl) {
    MIRON = 0;
    MIRO = NULL;
    if (MIRP || !OPX_SHADER) return;
#ifdef JB_WASM
    if (!GLON) return;
    {
        int w, h;
        pixSize(&w, &h);
        C3W = w;
        C3H = h;
        memcpy(C3E, CAM3.eye, sizeof C3E);
        if (CAM3.zoom > 0 && CAM3.zoom != 1)
            for (int q = 0; q < 3; q++) C3E[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;
        for (int q = 0; q < 3; q++) C3F[q] = CAM3.at[q] - CAM3.eye[q];
        norm3(C3F);
    }
    if (!mirFind(dl)) return;
    {
        int r, g, b;
        hexRGB(bgNow, &r, &g, &b);
        if (!jbwg_mir(1, r, g, b)) return;
    }
    MIRP = 1;
    render3dIn(dl);
    MIRP = 0;
    jbwg_mir(0, 0, 0, 0);
    MIRON = 1;
#else
    if (!(GLON || dbOn())) return;
    {
        int w, h;
        pixSize(&w, &h);
        C3W = w;
        C3H = h;
        memcpy(C3E, CAM3.eye, sizeof C3E);
        if (CAM3.zoom > 0 && CAM3.zoom != 1)
            for (int q = 0; q < 3; q++) C3E[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;
        for (int q = 0; q < 3; q++) C3F[q] = CAM3.at[q] - CAM3.eye[q];
        norm3(C3F);
    }
    if (!mirFind(dl)) return;
    if (GLON) {
        if (!mrGLBegin((int)C3W, (int)C3H)) return;
        double t0_ = perf_now();
        MIRP = 1;
        render3dIn(dl);
        MIRP = 0;
        mrGLEnd();
        MIRON = 1;
        {
            static int dbg = -1;
            static double acc;
            static int n;
            if (dbg < 0) dbg = getenv("JDH_T_MIRMS") != NULL;
            if (dbg) {
                acc += perf_now() - t0_;
                if (++n == 120) {
                    fprintf(stderr, "[mirms] %.2f\n", acc / n);
                    acc = 0;
                    n = 0;
                }
            }
        }
    } else {
        MIRP = 1;
        render3dIn(dl);
        MIRP = 0;
        MIRON = MRC && MRW > 0;
    }
#endif
}

static void render3dB(DrawList *dl);

/* opx.setSpark: 화면을 보는 빛 조각 (가운데가 밝은 동그라미 · 더해 섞기) + 그동안 잠깐 optix 점광 — 켜짐 genTime ms
 * 동안 0 → 1 · 꺼짐 demTime ms 동안 1 → 0 */
static double sparkEnv(const OpxSpark *S, double now) {
    double t = now - S->t0;
    if (t < 0) return 0;
    if (t < S->gen) return t / S->gen;
    t -= S->gen;
    return S->dem > 0 ? fmax(0, 1 - t / S->dem) : (t <= 0 ? 1 : 0);
}

static void sparkTick(double now) {
    int k = 0;
    for (int i = 0; i < nSPKS; i++)
        if (now - SPKS[i].t0 < SPKS[i].gen + SPKS[i].dem) SPKS[k++] = SPKS[i];
    nSPKS = k;
}

static SDL_Texture *SPKT;

static int sparkDir(const OpxSpark *S, double *d) { /* 방향 (단위) · 모델 id 면 지금 그 모델 쪽 · 없으면 0 */
    if (!S->dir) return 0;
    if (S->aim[0]) {
        Obj *t = gfx_obj(jb_in(S->aim));
        if (!t || !t->m3) return 0;
        double v[3] = {t->pos[0] - S->p[0], t->pos[1] - S->p[1], t->m3->z - S->p[2]}, l = sqrt(dot3(v, v));
        if (l < 1e-9) return 0;
        for (int q = 0; q < 3; q++) d[q] = v[q] / l;
        return 1;
    }
    memcpy(d, S->d, sizeof S->d);
    return 1;
}

static void sparkEmit(void) {
    if (!nSPKS) return;
    if (!SPKT) {
        enum { N = 64 };

        static uint32_t px[N * N];
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                double dx = (x + 0.5) / N * 2 - 1, dy = (y + 0.5) / N * 2 - 1, r = sqrt(dx * dx + dy * dy),
                       a = r >= 1 ? 0 : exp(-r * r * 2.6) * sqrt(1 - r) * 0.75 + (r < 0.22 ? (0.22 - r) / 0.22 : 0);
                int A = (int)(fmin(1, a) * 255 + 0.5);
                px[y * N + x] = 0x00ffffffu | ((uint32_t)A << 24);
            }
        SPKT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, N, N);
        if (!SPKT) return;
        SDL_UpdateTexture(SPKT, NULL, px, N * 4);
    }
    double now = perf_now();
    int fr = T3_FR, sm = T3_SM;
    Img *im = T3_IMG;
    T3_FR = 0;
    T3_SM = 0;
    T3_IMG = NULL;
    T3_RTR = 0;
    T3_DF = 0;
    T3_BL = 1;
    for (int i = 0; i < nSPKS; i++) {
        const OpxSpark *S = &SPKS[i];
        double e = sparkEnv(S, now) * fmin(1, S->str);
        if (e <= 0.002) continue;
        double r = S->rad, P[4][3];
        static const double sx[4] = {-1, -1, 1, 1}, sy[4] = {1, -1, -1, 1};
        double dd[3];
        int dir = sparkDir(S, dd), dk = dir ? 1 : 0;
        double rr = dir ? r * 0.6 : r; /* 가운데 동그란 빛 (방향이 있으면 작게 · 원뿔이 따로) */
        for (int k = 0; k < 4; k++)
            for (int q = 0; q < 3; q++) P[k][q] = S->p[q] + (C3R[q] * sx[k] + C3U[q] * sy[k]) * rr;
        CV a = terCV(P[0], 0, 0), b = terCV(P[1], 0, 1), c = terCV(P[2], 1, 1), d = terCV(P[3], 1, 0);
        double k = fmax(1, S->str);
        SDL_Color col = {(Uint8)fmin(255, S->c[0] * 255 * k), (Uint8)fmin(255, S->c[1] * 255 * k),
                         (Uint8)fmin(255, S->c[2] * 255 * k), (Uint8)fmin(255, e * 255)};
        triEmit(a, b, c, col, SPKT, NULL);
        triEmit(a, c, d, col, SPKT, NULL);
        /* 방향 있는 불꽃 = 꼭짓점이 불꽃 자리인 3D 원뿔 (원뿔 각 그대로) · 꼭짓점에서 밝고 끝으로 갈수록 어두워짐
         * (더해 섞기) · 한 겹 */
        if (dk) {
            double ex[3], ey[3];
            {
                double t[3] = {fabs(dd[1]) < 0.9 ? 0 : 1, fabs(dd[1]) < 0.9 ? 1 : 0, 0};
                ex[0] = dd[1] * t[2] - dd[2] * t[1];
                ex[1] = dd[2] * t[0] - dd[0] * t[2];
                ex[2] = dd[0] * t[1] - dd[1] * t[0];
                double l = sqrt(dot3(ex, ex));
                for (int q = 0; q < 3; q++) ex[q] /= l;
                ey[0] = dd[1] * ex[2] - dd[2] * ex[1];
                ey[1] = dd[2] * ex[0] - dd[0] * ex[2];
                ey[2] = dd[0] * ex[1] - dd[1] * ex[0];
            }
            double L = r * 4;
            T3_SM = 1;

            enum { NS = 32, NR = 6 }; /* 한 겹 · 둘레 32 × 길이 6 칸으로 잘게 나눔 */

            double h = S->ang * M_PI / 360, R = L * fmin(3, tan(h)), ch = cos(atan2(R, L)), sh = sin(atan2(R, L));
            SDL_Color cc = col;
            cc.a = (Uint8)fmin(255, e * 255 * 0.45);
            /* 꼭짓점 밝기 = (1 − 길이 비율) × |면 · 시선|^1.5 — 시선과 마주 보는 면 (화면의 원뿔 가운데) 은 밝고
             * 옆으로 비껴 보이는 가장자리는 0 (빛 덩어리를 지나는 길이가 짧음) */
            static double PV[NR + 1][NS + 1][3], LV[NR + 1][NS + 1];
            for (int a = 0; a <= NS; a++) {
                double an = 2 * M_PI * a / NS, ca = cos(an), sa = sin(an), nr[3];
                for (int q = 0; q < 3; q++) nr[q] = (ex[q] * ca + ey[q] * sa) * ch - dd[q] * sh;
                for (int t = 0; t <= NR; t++) {
                    double f = (double)t / NR, *P = PV[t][a];
                    for (int q = 0; q < 3; q++) P[q] = S->p[q] + dd[q] * L * f + (ex[q] * ca + ey[q] * sa) * R * f;
                    double v[3] = {C3E[0] - P[0], C3E[1] - P[1], C3E[2] - P[2]}, vl = sqrt(dot3(v, v));
                    double m = vl > 1e-9 ? fabs(dot3(nr, v)) / vl : 1;
                    LV[t][a] = (1 - f) * pow(m, 1.5);
                }
            }
            for (int t = 0; t < NR; t++)
                for (int a = 0; a < NS; a++) {
                    CV A = terCV(PV[t][a], 0.5, 0.5), B = terCV(PV[t + 1][a], 0.5, 0.5),
                       C = terCV(PV[t + 1][a + 1], 0.5, 0.5), D = terCV(PV[t][a + 1], 0.5, 0.5);
                    A.l[0] = A.l[1] = A.l[2] = (float)LV[t][a];
                    B.l[0] = B.l[1] = B.l[2] = (float)LV[t + 1][a];
                    C.l[0] = C.l[1] = C.l[2] = (float)LV[t + 1][a + 1];
                    D.l[0] = D.l[1] = D.l[2] = (float)LV[t][a + 1];
                    /* t = 0 줄은 꼭짓점 하나라 삼각형 하나 */
                    triEmit(A, B, C, cc, NULL, NULL);
                    if (t) triEmit(A, C, D, cc, NULL, NULL);
                }
            T3_SM = 0;
        }
    }
    T3_FR = fr;
    T3_SM = sm;
    T3_IMG = im;
    T3_BL = 0;
}

/* dis/oje.setParticle — 입자: 프레임마다 움직임 (힘 · 중력 · 공기 저항 조금) · 끝 40 % 동안 흐려짐 · 3D = 카메라를
 * 보는 판 · 2D = 화면 판 */
static SDL_Texture *PTCT;

static SDL_Texture *ptcDefTex(void) {
    if (!PTCT) {
        enum { N = 32 };

        static uint32_t px[N * N];
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                double dx = (x + 0.5) / N * 2 - 1, dy = (y + 0.5) / N * 2 - 1, r = sqrt(dx * dx + dy * dy),
                       a = r >= 1 ? 0 : pow(1 - r * r, 1.6);
                px[y * N + x] = 0x00ffffffu | ((uint32_t)(a * 255 + 0.5) << 24);
            }
        PTCT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, N, N);
        if (PTCT) {
            SDL_SetTextureBlendMode(PTCT, SDL_BLENDMODE_BLEND);
            SDL_UpdateTexture(PTCT, NULL, px, N * 4);
        }
    }
    return PTCT;
}

static void ptcStep(int dim) { /* 이 차원의 입자를 지난 프레임부터 지금까지 움직이고 다 된 것은 뺌 */
    static double last[4];
    double now = perf_now(), dt = last[dim] > 0 ? (now - last[dim]) / 1000.0 : 0;
    last[dim] = now;
    if (dt > 0.1) dt = 0.1;
    if (dt <= 0) return;
    int k = 0;
    float g = dim == 3 ? 9.8f : 980.0f, dr = (float)exp(-0.6 * dt);
    for (int i = 0; i < nPTCL; i++) {
        Ptc *q = &PTCL[i];
        if (q->dim == dim) {
            q->age += (float)dt;
            if (q->age >= q->life) continue;
            if (q->grav) q->v[1] -= g * (float)dt;
            for (int c = 0; c < 3; c++) {
                q->v[c] *= dr;
                q->p[c] += q->v[c] * (float)dt;
            }
        }
        if (k != i) PTCL[k] = *q;
        k++;
    }
    nPTCL = k;
    gfx_ptc_collide(dim, dt);
}

static float ptcFade(const Ptc *q) {
    float t = q->age / q->life;
    return t < 0.6f ? 1.0f : fmaxf(0, 1 - (t - 0.6f) / 0.4f);
}

static void ptcEmit3(void) {
    if (!nPTCL) return;
    if (!MIRP) ptcStep(3);
    int fr = T3_FR, sm = T3_SM;
    Img *im = T3_IMG;
    T3_FR = 0;
    T3_SM = 0;
    T3_IMG = NULL;
    T3_RTR = 0;
    T3_DF = 0;
    T3_BL = 0;
    for (int i = 0; i < nPTCL; i++) {
        const Ptc *q = &PTCL[i];
        if (q->dim != 3) continue;
        float a = ptcFade(q);
        if (a <= 0.004f) continue;
        SDL_Texture *t = q->img ? imgTex((Img *)q->img) : ptcDefTex();
        if (!t) continue;
        double P[4][3];
        static const double sx[4] = {-1, -1, 1, 1}, sy[4] = {1, -1, -1, 1};
        for (int k = 0; k < 4; k++)
            for (int c = 0; c < 3; c++) P[k][c] = q->p[c] + (C3R[c] * sx[k] * q->s[0] + C3U[c] * sy[k] * q->s[1]) * 0.5;
        CV A = terCV(P[0], q->uv[0], q->uv[1]), B = terCV(P[1], q->uv[0], q->uv[3]),
           C = terCV(P[2], q->uv[2], q->uv[3]), D = terCV(P[3], q->uv[2], q->uv[1]);
        SDL_Color col = {q->c[0], q->c[1], q->c[2], (Uint8)(a * 255)};
        triEmit(A, B, C, col, t, NULL);
        triEmit(A, C, D, col, t, NULL);
    }
    T3_FR = fr;
    T3_SM = sm;
    T3_IMG = im;
}

static SDL_Texture *FOGT;

/* 기본 안개 덩어리 64 px: 둥근 가장자리 + 잡음 (뭉게구름처럼 · 겹치면 이음매가 안 보임) */
static SDL_Texture *fogDefTex(void) {
    if (!FOGT) {
        enum { N = 64 };

        static uint32_t px[N * N];
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                double dx = (x + 0.5) / N * 2 - 1, dy = (y + 0.5) / N * 2 - 1, r = sqrt(dx * dx + dy * dy), nz = 0,
                       am = 0.5, f = 3;
                for (int o = 0; o < 4; o++) {
                    nz += am * sin(dx * f * 2.1 + o * 1.3 + sin(dy * f * 1.7 + o)) *
                          cos(dy * f * 1.9 - o * 0.7 + sin(dx * f * 1.3));
                    am *= 0.5;
                    f *= 2.03;
                }
                double e = r + nz * 0.22, a = e >= 1 ? 0 : pow(1 - e * e, 1.8) * (0.8 + 0.2 * nz);
                if (a < 0) a = 0;
                if (a > 1) a = 1;
                px[y * N + x] = 0x00ffffffu | ((uint32_t)(a * 255 + 0.5) << 24);
            }
        FOGT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, N, N);
        if (FOGT) {
            SDL_SetTextureBlendMode(FOGT, SDL_BLENDMODE_BLEND);
            SDL_UpdateTexture(FOGT, NULL, px, N * 4);
        }
    }
    return FOGT;
}

/* 물살 흔적 (품질 1 · 기본 그리기): 수면의 높이를 따라 눕힌 부드러운 자국 — 격자 꼭짓점에 칠하면 굽은 자취가 칸을
 * 따라 꺾임 */
static void wkEmit3(void) {
    extern int sea_wakes(double(*w)[4], int max);
    extern double sea_wave_any(double x, double z);
    if (TRA_QLT < 1 || MIRP || (GLON && TRA_QLT >= 2)) return;
    double w[48][4];
    int n = sea_wakes(w, 48);
    if (!n) return;
    SDL_Texture *t = fogDefTex();
    if (!t) return;
    int fr = T3_FR, sm = T3_SM;
    Img *im = T3_IMG;
    T3_FR = 0;
    T3_SM = 0;
    T3_IMG = NULL;
    T3_RTR = 0;
    T3_DF = 0;
    T3_BL = 0;

    enum { G = 4 };

    double V[G + 1][G + 1][3];
    for (int i = 0; i < n; i++) {
        double r = w[i][2] * 1.5, rt = w[i][0] * 7.3 + w[i][1] * 4.1, cr = cos(rt), sr = sin(rt);
        int a = (int)(255 * fmin(0.55, 0.5 * w[i][3]));
        if (a < 2) continue;
        SDL_Color col = {225, 246, 244, (Uint8)a};
        for (int j = 0; j <= G; j++)
            for (int k = 0; k <= G; k++) {
                double u = (k * 2.0 / G - 1) * r, v = (j * 2.0 / G - 1) * r;
                V[j][k][0] = w[i][0] + u * cr - v * sr;
                V[j][k][2] = w[i][1] + u * sr + v * cr;
                V[j][k][1] = sea_wave_any(V[j][k][0], V[j][k][2]) + 0.03;
            }
        for (int j = 0; j < G; j++)
            for (int k = 0; k < G; k++) {
                double u0 = (double)k / G, u1 = (k + 1.0) / G, v0 = (double)j / G, v1 = (j + 1.0) / G;
                CV A = terCV(V[j][k], u0, v0), B = terCV(V[j + 1][k], u0, v1), C = terCV(V[j + 1][k + 1], u1, v1),
                   D = terCV(V[j][k + 1], u1, v0);
                triEmit(A, B, C, col, t, NULL);
                triEmit(A, C, D, col, t, NULL);
            }
    }
    T3_FR = fr;
    T3_SM = sm;
    T3_IMG = im;
}

static void fogStep(int dim) {
    static double last[4];
    double now = perf_now(), dt = last[dim] > 0 ? (now - last[dim]) / 1000.0 : 0;
    last[dim] = now;
    gfx_fog_step(dim, dt);
}

static float fogFade(const FogP *q) {
    float t = q->age / q->life;
    return t < 0.15f ? t / 0.15f : t > 0.6f ? fmaxf(0, 1 - (t - 0.6f) / 0.4f) : 1.0f;
}

static void fogLit(const FogP *q, Uint8 *o) { /* 안개 빛: 해 쪽은 밝게 (구름처럼 고르게) + optix 점광 (가까울수록) */
    double L[3] = {0.62, 0.62, 0.62};
    for (int i = 0; i < nOPX; i++) {
        const OpxL *P = &OPX[i];
        double d2 = 0;
        for (int k = 0; k < 3; k++) {
            double d = P->p[k] - q->p[k];
            d2 += d * d;
        }
        double f = P->s / (1 + d2 / 16.0);
        if (f < 0.004) continue;
        for (int k = 0; k < 3; k++) L[k] += P->c[k] * f * 0.8;
    }
    for (int k = 0; k < 3; k++) {
        double v = q->c[k] * fmin(1.6, L[k] + 0.38);
        o[k] = (Uint8)(v > 255 ? 255 : v);
    }
}

static int fogNoSoft(void) {
    static int v = -1;
    if (v < 0) v = getenv("JDH_NOFOGSOFT") != NULL;
    return v;
}

static int fogGround(double x, double z, double *y) { /* 안개 밑 땅 높이 (Terra 지형 · 바다/호수 면) */
    int ok = 0;
    double best = -1e300;
    for (int t = 0; t < nTERS; t++) {
        const Terra *T = TERS[t];
        if (!T->o || T->o->dead || T->o->off) continue;
        double h;
        if (ter_at(T, x, z, &h, NULL) && h > best) {
            best = h;
            ok = 1;
        }
    }
    if (ok) *y = best;
    return ok;
}

static void fogEmit3(void) {
    if (!MIRP) fogStep(3);
    if (!nFOGP) return;
    int fr = T3_FR, sm = T3_SM;
    Img *im = T3_IMG;
    T3_FR = 0;
    T3_SM = 0;
    T3_IMG = NULL;
    T3_RTR = 0;
    T3_DF = 0;
    T3_BL = 0;
    for (int i = 0; i < nFOGP; i++) {
        const FogP *q = &FOGP[i];
        if (q->dim != 3) continue;
        float a = fogFade(q) * q->a;
        if (a <= 0.004f) continue;
        SDL_Texture *t = q->img ? imgTex((Img *)q->img) : fogDefTex();
        if (!t) continue;
        double r = q->r0 * (0.6 + 0.8 * q->age / q->life), d2 = 0;
        for (int k = 0; k < 3; k++) {
            double d = q->p[k] - C3E[k];
            d2 += d * d;
        }
        if (d2 < r * r * 0.5) continue; /* 카메라가 덩어리 안 → 판 대신 화면 덮개 (gfx_fog_inside) */
        /* 가까이 오면 서서히 (판이 눈앞에서 툭 사라지지 않게) */
        float sa = (float)fmin(1, (sqrt(d2) - r * 0.7) / (r * 0.6 + 1e-9));
        a *= sa;
        /* 덩어리마다 돌려 같은 무늬가 늘어서지 않게 */
        double P[4][3], rt = (i * 2.399963) - (int)(i * 2.399963 / 6.283185) * 6.283185, cr = cos(rt), sr = sin(rt);
        static const double sx[4] = {-1, -1, 1, 1}, sy[4] = {1, -1, -1, 1};
        for (int k = 0; k < 4; k++) {
            double u = sx[k] * cr - sy[k] * sr, w = sx[k] * sr + sy[k] * cr;
            for (int c = 0; c < 3; c++) P[k][c] = q->p[c] + (C3R[c] * u + C3U[c] * w) * r;
        }
        Uint8 lc[3];
        fogLit(q, lc);
        /* 땅에 걸친 덩어리만 잘게 나눠 땅 가까운 칸을 흐리게 (가운데 아래 + 판 네 귀 아래 — 뒤 · 옆 언덕에 닿는 판도)
         * */
        double gy = -1e30;
        int low = 0;
        if (!fogNoSoft()) {
            double g;
            if (fogGround(q->p[0], q->p[2], &g)) {
                gy = g;
                if (q->p[1] - r < g + r * 0.5) low = 1;
            }
            for (int k = 0; k < 4 && !low; k++)
                if (fogGround(P[k][0], P[k][2], &g)) {
                    if (gy < -1e29) gy = g;
                    if (P[k][1] < g + r * 0.45) low = 1;
                }
        }
        if (!low) {
            CV A = terCV(P[0], q->uv[0], q->uv[1]), B = terCV(P[1], q->uv[0], q->uv[3]),
               C = terCV(P[2], q->uv[2], q->uv[3]), D = terCV(P[3], q->uv[2], q->uv[1]);
            SDL_Color col = {lc[0], lc[1], lc[2], (Uint8)(fminf(1, a) * 255)};
            triEmit(A, B, C, col, t, NULL);
            triEmit(A, C, D, col, t, NULL);
            continue;
        }

        enum { G = 6 };

        double V[G + 1][G + 1][3], U_[G + 1], W_[G + 1];
        for (int j = 0; j <= G; j++) {
            double fy = (double)j / G;
            W_[j] = q->uv[1] + (q->uv[3] - q->uv[1]) * fy;
            for (int k = 0; k <= G; k++) {
                double fx = (double)k / G;
                if (!j) U_[k] = q->uv[0] + (q->uv[2] - q->uv[0]) * fx;
                for (int c = 0; c < 3; c++) {
                    double top = P[0][c] + (P[3][c] - P[0][c]) * fx, bot = P[1][c] + (P[2][c] - P[1][c]) * fx;
                    V[j][k][c] = top + (bot - top) * fy;
                }
            }
        }
        for (int j = 0; j < G; j++)
            for (int k = 0; k < G; k++) {
                double cx = 0, cy = 0, cz = 0;
                for (int c = 0; c < 4; c++) {
                    const double *v = V[j + (c >> 1)][k + (c & 1)];
                    cx += v[0] * 0.25;
                    cy += v[1] * 0.25;
                    cz += v[2] * 0.25;
                }
                double g2;
                if (!fogGround(cx, cz, &g2)) g2 = gy;
                if (g2 < -1e29) g2 = cy - r;
                double e = (cy - g2) / (r * 0.45);
                if (e <= 0) continue;
                if (e > 1) e = 1;
                e = e * e * (3 - 2 * e);
                float aa = (float)(fminf(1, a) * e);
                if (aa <= 0.004f) continue;
                CV A = terCV(V[j][k], U_[k], W_[j]), B = terCV(V[j + 1][k], U_[k], W_[j + 1]),
                   C = terCV(V[j + 1][k + 1], U_[k + 1], W_[j + 1]), D = terCV(V[j][k + 1], U_[k + 1], W_[j]);
                SDL_Color col = {lc[0], lc[1], lc[2], (Uint8)(aa * 255)};
                triEmit(A, B, C, col, t, NULL);
                triEmit(A, C, D, col, t, NULL);
            }
    }
    T3_FR = fr;
    T3_SM = sm;
    T3_IMG = im;
}

static void fogDraw2(void) {
    fogStep(2);
    if (!nFOGP) return;
    jdh__redraw();
    for (int i = 0; i < nFOGP; i++) {
        const FogP *q = &FOGP[i];
        if (q->dim != 2) continue;
        float a = fogFade(q) * q->a;
        if (a <= 0.004f) continue;
        SDL_Texture *t = q->img ? imgTex((Img *)q->img) : fogDefTex();
        if (!t) continue;
        double r = q->r0 * (0.6 + 0.8 * q->age / q->life), rt = i * 2.399963, cr = cos(rt), sr = sin(rt);
        SDL_Vertex v[4];
        static const float cx[4] = {-1, 1, 1, -1}, cy[4] = {1, 1, -1, -1};
        int idx[6] = {0, 1, 2, 0, 2, 3};
        float uu[4] = {q->uv[0], q->uv[2], q->uv[2], q->uv[0]}, vv[4] = {q->uv[1], q->uv[1], q->uv[3], q->uv[3]};
        for (int k = 0; k < 4; k++) {
            double u = cx[k] * cr - cy[k] * sr, w = cx[k] * sr + cy[k] * cr;
            w2s(q->p[0] + u * r, q->p[1] + w * r, &v[k].position.x, &v[k].position.y);
            v[k].color.r = q->c[0];
            v[k].color.g = q->c[1];
            v[k].color.b = q->c[2];
            v[k].color.a = (Uint8)(fminf(1, a) * 255);
            v[k].tex_coord.x = uu[k];
            v[k].tex_coord.y = vv[k];
        }
        SDL_SetTextureColorMod(t, 255, 255, 255);
        SDL_SetTextureAlphaMod(t, 255);
        SDL_RenderGeometry(ren, t, v, 4, idx, 6);
    }
}

static void fogCover3(void) { /* 카메라가 안개 속 → 화면 전체를 안개 색으로 덮음 (3D 장면 위 · 2D/UI 아래) */
    if (!nFOGP) return;
    float rgb[3];
    double a = gfx_fog_inside(C3E, rgb);
    if (a <= 0.004) return;
    int w, h;
    pixSize(&w, &h);
    SDL_Vertex v[4];
    int idx[6] = {0, 1, 2, 0, 2, 3};
    float X[4] = {0, (float)w, (float)w, 0}, Y[4] = {0, 0, (float)h, (float)h};
    for (int k = 0; k < 4; k++) {
        v[k].position.x = X[k];
        v[k].position.y = Y[k];
        v[k].color.r = (Uint8)rgb[0];
        v[k].color.g = (Uint8)rgb[1];
        v[k].color.b = (Uint8)rgb[2];
        v[k].color.a = (Uint8)(a * 255);
        v[k].tex_coord.x = v[k].tex_coord.y = 0;
    }
    SDL_RenderGeometry(ren, NULL, v, 4, idx, 6);
}

static void vlineEmit3(void) { /* oje.setVector + setLine — 두 오브젝트 사이 띠 (카메라를 봄) */
    if (!nVLN) return;
    int fr = T3_FR, sm = T3_SM;
    Img *im = T3_IMG;
    T3_FR = 0;
    T3_SM = 0;
    T3_IMG = NULL;
    T3_RTR = 0;
    T3_DF = 0;
    T3_BL = 0;
    for (int i = 0; i < nVLN; i++) {
        const VLine *L = &VLN[i];
        if (L->dim != 3 || L->th <= 0) continue;
        double a[3], b[3];
        if (!gfx_vline_end(L, 0, a) || !gfx_vline_end(L, 1, b)) continue;
        double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]},
               m[3] = {(a[0] + b[0]) / 2 - C3E[0], (a[1] + b[1]) / 2 - C3E[1], (a[2] + b[2]) / 2 - C3E[2]},
               s[3] = {d[1] * m[2] - d[2] * m[1], d[2] * m[0] - d[0] * m[2], d[0] * m[1] - d[1] * m[0]};
        double sl = sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
        if (sl < 1e-12) continue;
        for (int q = 0; q < 3; q++) s[q] *= L->th * 0.5 / sl;
        double P[4][3];
        for (int q = 0; q < 3; q++) {
            P[0][q] = a[q] + s[q];
            P[1][q] = a[q] - s[q];
            P[2][q] = b[q] - s[q];
            P[3][q] = b[q] + s[q];
        }
        CV A = terCV(P[0], 0, 0), B = terCV(P[1], 0, 1), C = terCV(P[2], 1, 1), D = terCV(P[3], 1, 0);
        SDL_Color col = {L->c[0], L->c[1], L->c[2], L->c[3]};
        triEmit(A, B, C, col, NULL, NULL);
        triEmit(A, C, D, col, NULL, NULL);
        triEmit(A, C, B, col, NULL, NULL);
        triEmit(A, D, C, col, NULL, NULL);
    }
    T3_FR = fr;
    T3_SM = sm;
    T3_IMG = im;
}

static void vlineDraw2(void) { /* dis.setVector + setLine */
    for (int i = 0; i < nVLN; i++) {
        const VLine *L = &VLN[i];
        if (L->dim != 2 || L->th <= 0) continue;
        double a[3], b[3];
        if (!gfx_vline_end(L, 0, a) || !gfx_vline_end(L, 1, b)) continue;
        float ax, ay, bx, by;
        w2s(a[0], a[1], &ax, &ay);
        w2s(b[0], b[1], &bx, &by);
        float dx = bx - ax, dy = by - ay, l = sqrtf(dx * dx + dy * dy);
        if (l < 1e-6f) continue;
        float h = (float)(L->th * TX_z * TX_d * 0.5);
        if (h < 0.5f) h = 0.5f;
        float nx = -dy / l * h, ny = dx / l * h;
        SDL_Vertex v[4];
        float px[4] = {ax + nx, ax - nx, bx - nx, bx + nx}, py[4] = {ay + ny, ay - ny, by - ny, by + ny};
        int idx[6] = {0, 1, 2, 0, 2, 3};
        for (int k = 0; k < 4; k++) {
            v[k].position.x = px[k];
            v[k].position.y = py[k];
            v[k].color.r = L->c[0];
            v[k].color.g = L->c[1];
            v[k].color.b = L->c[2];
            v[k].color.a = L->c[3];
            v[k].tex_coord.x = v[k].tex_coord.y = 0;
        }
        SDL_RenderGeometry(ren, NULL, v, 4, idx, 6);
    }
}

static void ptcDraw2(void) {
    if (!nPTCL) return;
    ptcStep(2);
    for (int i = 0; i < nPTCL; i++) {
        const Ptc *q = &PTCL[i];
        if (q->dim != 2) continue;
        float a = ptcFade(q);
        if (a <= 0.004f) continue;
        SDL_Texture *t = q->img ? imgTex((Img *)q->img) : ptcDefTex();
        if (!t) continue;
        SDL_Vertex v[4];
        static const float cx[4] = {-1, 1, 1, -1}, cy[4] = {1, 1, -1, -1};
        int idx[6] = {0, 1, 2, 0, 2, 3};
        float uu[4] = {q->uv[0], q->uv[2], q->uv[2], q->uv[0]}, vv[4] = {q->uv[1], q->uv[1], q->uv[3], q->uv[3]};
        for (int k = 0; k < 4; k++) {
            w2s(q->p[0] + cx[k] * q->s[0] * 0.5, q->p[1] + cy[k] * q->s[1] * 0.5, &v[k].position.x, &v[k].position.y);
            v[k].color.r = q->c[0];
            v[k].color.g = q->c[1];
            v[k].color.b = q->c[2];
            v[k].color.a = (Uint8)(a * 255);
            v[k].tex_coord.x = uu[k];
            v[k].tex_coord.y = vv[k];
        }
        SDL_SetTextureColorMod(t, 255, 255, 255);
        SDL_SetTextureAlphaMod(t, 255);
        SDL_RenderGeometry(ren, t, v, 4, idx, 6);
    }
}

static void render3d(DrawList *dl) {
    woFrame();
    double now = perf_now();
    sparkTick(now);
    int n0 = nOPX;
    SPK_NL = 0;
    SPK_I0 = n0;
    for (int i = 0; i < nSPKS && nOPX < OPX_MAX; i++) {
        const OpxSpark *S = &SPKS[i];
        double e = sparkEnv(S, now);
        if (e <= 0.01) continue;
        OpxL L;
        memset(&L, 0, sizeof L);
        memcpy(L.p, S->p, sizeof L.p);
        memcpy(L.c, S->c, sizeof L.c);
        L.s = S->str * e * 0.5;
        /* 방향 = 원뿔 빛 (opx.setLight 와 같음) */
        if (S->dir) {
            L.spot = 1;
            L.ang = S->ang;
            memcpy(L.d, S->d, sizeof L.d);
            memcpy(L.aim, S->aim, sizeof L.aim);
        }
        OPX[nOPX++] = L;
        SPK_NL++;
    }
    /* opx.setObjGlow — 오브젝트 자리의 점광 (따라 움직임 · 진짜 빛처럼 동굴 어둠도 켬) */
    for (int i = 0; i < nOGLOW && nOPX < OPX_MAX; i++) {
        if (OGLOW_S[i] <= 0) continue; /* 0 = 형광 — 빛은 안 냄 */
        Obj *o = gfx_obj(jb_in(OGLOW_ID[i]));
        if (!o || !o->m3 || o->off) continue;
        OpxL L;
        memset(&L, 0, sizeof L);
        L.p[0] = o->pos[0];
        L.p[1] = o->pos[1];
        L.p[2] = o->m3->z;
        int R_, G_, B_;
        hexRGB(ocol(o), &R_, &G_, &B_);
        L.c[0] = R_ / 255.0;
        L.c[1] = G_ / 255.0;
        L.c[2] = B_ / 255.0;
        L.s = OGLOW_S[i];
        OPX[nOPX++] = L;
    }
    if (nOPX != n0) OPX_VER++;
    render3dB(dl);
    if (nOPX != n0) {
        nOPX = n0;
        OPX_VER++;
    }
    SPK_NL = 0;
    if (nSPKS || nFOGP) jdh__redraw(); /* 불꽃이 남아 있는 동안 계속 다시 그림 */
}
