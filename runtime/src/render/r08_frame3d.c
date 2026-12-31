/* render/r08_frame3d.c — 계단 없애기 · 평면 거울 · render3d · 편집 손잡이 · 오버레이
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
static SDL_Texture *AAT; static int AAW, AAH;

/* 평면 반사: 화면에 보이는 평평한 금속 (반사율 0.5 이상) 중 가장 크게 보이는 것 하나 → MPW · MIRO (없으면 0)
 *   평평함 = 넓이가 가장 큰 면 방향의 삼각형 넓이가 모델 전체의 35 % 넘음 (얇은 판 · 메쉬 평면) · 그 방향 중 카메라 쪽 면 */
static int mirFind(DrawList *dl) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOMIRROR") != NULL; if (off) return 0;
    double best = 0; int found = 0; static const void *CO[512]; static double CP[512][4]; int nC = 0; nMIRS = 0;
    for (int i = 0; i < dl->n; i++) { Obj *o = dl->v[i];
        if (o->kind != OK_M3D || o->off || !o->m3 || !o->m3->model || o->m3->metal < 0.5 || o->m3->rtr) continue;
        M3 *m = o->m3; Model3 *md = m->model; int nt = 0; for (int p = 0; p < md->np; p++) nt += md->p[p].ntri; if (nt < 1 || nt > 20000) continue;
        double s[3] = {o->scale[0], o->scale[1], m->sz}, P_[3] = {o->pos[0], o->pos[1], m->z}, Mm[9]; rtXf(m, Mm);
        double ed[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]}; if (dot3(ed, C3F) <= 0) continue;   /* 카메라 뒤 */
        /* (최적화) 평평한지 · 면 방향은 크기를 곱한 모델 공간에서 한 번만 셈 (회전 · 자리와 상관없음) — 물체 · 모델 · 크기가 같으면 지난 결과에 회전 · 자리만 곱함 (JDH_NOMIRCACHE=1 = 매 프레임) */
        typedef struct { const void *o; const void *md; int nv; double k[3]; signed char ok[2]; double ns[2][3], dk[2], ag[2]; } MfC; static MfC MFC[1024]; static int mfOff = -1; if (mfOff < 0) mfOff = getenv("JDH_NOMIRCACHE") != NULL;
        MfC *mc = &MFC[((uintptr_t)o >> 4) & 1023];
        if (mfOff || mc->o != o || mc->md != md || mc->nv != md->nv || memcmp(mc->k, s, sizeof s)) {
            mc->o = o; mc->md = md; mc->nv = md->nv; memcpy(mc->k, s, sizeof s); mc->ok[0] = mc->ok[1] = 0;
            #define MW(k, out) do { out[0] = md->v[k][0] * s[0]; out[1] = md->v[k][1] * s[1]; out[2] = md->v[k][2] * s[2]; } while (0)
            double n0[3] = {0, 0, 0}, amax = 0, at = 0;
            for (int p = 0; p < md->np; p++) for (int t = 0; t < md->p[p].ntri; t++) { const int *T = md->p[p].t[t]; double A[3], B[3], C[3]; MW(T[0], A); MW(T[1], B); MW(T[2], C);
                double u[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]}, v[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]}, n[3]; cross3(u, v, n); double a = sqrt(dot3(n, n)); at += a; if (a > amax) { amax = a; for (int j = 0; j < 3; j++) n0[j] = n[j] / a; } }
            if (amax > 0) for (int sg = 0; sg < 2; sg++) { double nn[3] = {sg ? -n0[0] : n0[0], sg ? -n0[1] : n0[1], sg ? -n0[2] : n0[2]}, ag = 0, dmax = -1e30;
                for (int p = 0; p < md->np; p++) for (int t = 0; t < md->p[p].ntri; t++) { const int *T = md->p[p].t[t]; double A[3], B[3], C[3]; MW(T[0], A); MW(T[1], B); MW(T[2], C);
                    double u[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]}, v[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]}, n[3]; cross3(u, v, n); double a = sqrt(dot3(n, n)); if (a <= 0) continue;
                    if (dot3(n, nn) / a > 0.999 || dot3(n, nn) / a < -0.999) { if (dot3(n, nn) > 0) ag += a; double d0 = dot3(nn, A); if (d0 > dmax) dmax = d0; } }
                if (ag < 0.35 * at) continue;
                mc->ok[sg] = 1; memcpy(mc->ns[sg], nn, sizeof nn); mc->dk[sg] = dmax; mc->ag[sg] = ag; }
            #undef MW
        }
        for (int sg = 0; sg < 2; sg++) { if (!mc->ok[sg]) continue; const double *ns = mc->ns[sg]; double nn[3];
            for (int j = 0; j < 3; j++) nn[j] = ns[0] * Mm[j] + ns[1] * Mm[3 + j] + ns[2] * Mm[6 + j];
            double dmax = dot3(nn, P_) + mc->dk[sg], ag = mc->ag[sg];
            double e = dot3(nn, C3E) - dmax; if (e <= 1e-4) continue;   /* 카메라가 이 면의 앞에 있어야 */
            double dd = dot3(ed, ed), sc = ag / fmax(dd, 1e-6);
            if (nC < 512) { CO[nC] = o; CP[nC][0] = nn[0]; CP[nC][1] = nn[1]; CP[nC][2] = nn[2]; CP[nC][3] = dmax; nC++; }
            if (sc > best) { best = sc; found = 1; MIRO = o; MPW[0] = nn[0]; MPW[1] = nn[1]; MPW[2] = nn[2]; MPW[3] = dmax; } }
    }
    if (found) for (int i = 0; i < nC && nMIRS < 256; i++) if (CO[i] != MIRO && dot3(CP[i], MPW) > 0.999 && fabs(CP[i][3] - MPW[3]) < 0.01 + 0.002 * fabs(MPW[3])) { int dup = 0; for (int j = 0; j < nMIRS; j++) dup |= MIRS[j] == CO[i]; if (!dup) MIRS[nMIRS++] = CO[i]; }   /* 같은 평면의 다른 금속도 같은 거울 그림을 씀 */
    return found;
}
#ifndef JB_WASM
static GLuint mrFbo, mrTx[2]; static int mrW, mrH; static GLint mrPrev;   /* GL 거울 그림 판 (색 · 깊이) */
static int mrGLBegin(int w, int h) {
    if (!rtGLInit()) return 0;
    if (!mrFbo) { GX.GenFramebuffers(1, &mrFbo); GX.GenTextures(2, mrTx); }
    G.ActiveTexture(GL_TEXTURE4); GLint ob; G.GetIntegerv(GL_TEXTURE_BINDING_2D, &ob);
    if (mrW != w || mrH != h) {
        G.BindTexture(GL_TEXTURE_2D, mrTx[0]); G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        G.BindTexture(GL_TEXTURE_2D, mrTx[1]); G.TexImage2D(GL_TEXTURE_2D, 0, 0x81A6, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, 0x884C, GL_NONE);
        mrW = w; mrH = h; }
    G.BindTexture(GL_TEXTURE_2D, (GLuint)ob); G.ActiveTexture(GL_TEXTURE0); MRTEX = mrTx[0];
    SDL_RenderFlush(ren); G.GetIntegerv(0x8CA6, &mrPrev);
    GX.BindFramebuffer(0x8D40, mrFbo); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, mrTx[0], 0); GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, mrTx[1], 0);
    if (GX.CheckFramebufferStatus(0x8D40) != 0x8CD5) { GX.BindFramebuffer(0x8D40, (GLuint)mrPrev); return 0; }
    GLfloat cc[4]; GX.GetFloatv(GL_COLOR_CLEAR_VALUE, cc); int r, g, b; hexRGB(bgNow, &r, &g, &b);
    G.Viewport(0, 0, w, h); GX.ClearColor(r / 255.0f, g / 255.0f, b / 255.0f, 1); G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); GX.ClearColor(cc[0], cc[1], cc[2], cc[3]);
    return 1;
}
static void mrGLEnd(void) { GX.BindFramebuffer(0x8D40, (GLuint)mrPrev); }
#endif
/* 거울 그림 한 번 (본 그림 전) — 성공하면 MIRON = 1 */
static void mirPass(DrawList *dl) {
    MIRON = 0; MIRO = NULL;
    if (MIRP || !OPX_SHADER) return;
#ifdef JB_WASM
    if (!GLON) return;
    { int w, h; pixSize(&w, &h); C3W = w; C3H = h; memcpy(C3E, CAM3.eye, sizeof C3E);
      if (CAM3.zoom > 0 && CAM3.zoom != 1) for (int q = 0; q < 3; q++) C3E[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;
      for (int q = 0; q < 3; q++) C3F[q] = CAM3.at[q] - CAM3.eye[q]; norm3(C3F); }
    if (!mirFind(dl)) return;
    { int r, g, b; hexRGB(bgNow, &r, &g, &b); if (!jbwg_mir(1, r, g, b)) return; }
    MIRP = 1; render3dIn(dl); MIRP = 0; jbwg_mir(0, 0, 0, 0); MIRON = 1;
#else
    if (!(GLON || dbOn())) return;
    { int w, h; pixSize(&w, &h); C3W = w; C3H = h; memcpy(C3E, CAM3.eye, sizeof C3E);
      if (CAM3.zoom > 0 && CAM3.zoom != 1) for (int q = 0; q < 3; q++) C3E[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;
      for (int q = 0; q < 3; q++) C3F[q] = CAM3.at[q] - CAM3.eye[q]; norm3(C3F); }
    if (!mirFind(dl)) return;
    if (GLON) { if (!mrGLBegin((int)C3W, (int)C3H)) return; double t0_ = perf_now(); MIRP = 1; render3dIn(dl); MIRP = 0; mrGLEnd(); MIRON = 1;
        { static int dbg = -1; static double acc; static int n; if (dbg < 0) dbg = getenv("JDH_T_MIRMS") != NULL; if (dbg) { acc += perf_now() - t0_; if (++n == 120) { fprintf(stderr, "[mirms] %.2f\n", acc / n); acc = 0; n = 0; } } } }
    else { MIRP = 1; render3dIn(dl); MIRP = 0; MIRON = MRC && MRW > 0; }
#endif
}
static void render3dB(DrawList *dl);
/* opx.setSpark: 화면을 보는 빛 조각 (가운데가 밝은 동그라미 · 더해 섞기) + 그동안 잠깐 optix 점광 — 켜짐 genTime ms 동안 0 → 1 · 꺼짐 demTime ms 동안 1 → 0 */
static double sparkEnv(const OpxSpark *S, double now) { double t = now - S->t0; if (t < 0) return 0; if (t < S->gen) return t / S->gen; t -= S->gen; return S->dem > 0 ? fmax(0, 1 - t / S->dem) : (t <= 0 ? 1 : 0); }
static void sparkTick(double now) { int k = 0; for (int i = 0; i < nSPKS; i++) if (now - SPKS[i].t0 < SPKS[i].gen + SPKS[i].dem) SPKS[k++] = SPKS[i]; nSPKS = k; }
static SDL_Texture *SPKT;
static int sparkDir(const OpxSpark *S, double *d) {   /* 방향 (단위) · 모델 id 면 지금 그 모델 쪽 · 없으면 0 */
    if (!S->dir) return 0;
    if (S->aim[0]) { Obj *t = gfx_obj(jb_in(S->aim)); if (!t || !t->m3) return 0; double v[3] = {t->pos[0] - S->p[0], t->pos[1] - S->p[1], t->m3->z - S->p[2]}, l = sqrt(dot3(v, v)); if (l < 1e-9) return 0; for (int q = 0; q < 3; q++) d[q] = v[q] / l; return 1; }
    memcpy(d, S->d, sizeof S->d); return 1;
}
static void sparkEmit(void) {
    if (!nSPKS) return;
    if (!SPKT) { enum { N = 64 }; static uint32_t px[N * N]; for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) { double dx = (x + 0.5) / N * 2 - 1, dy = (y + 0.5) / N * 2 - 1, r = sqrt(dx * dx + dy * dy), a = r >= 1 ? 0 : exp(-r * r * 2.6) * sqrt(1 - r) * 0.75 + (r < 0.22 ? (0.22 - r) / 0.22 : 0); int A = (int)(fmin(1, a) * 255 + 0.5); px[y * N + x] = 0x00ffffffu | ((uint32_t)A << 24); }
        SPKT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, N, N); if (!SPKT) return; SDL_UpdateTexture(SPKT, NULL, px, N * 4); }
    double now = perf_now(); int fr = T3_FR, sm = T3_SM; Img *im = T3_IMG; T3_FR = 0; T3_SM = 0; T3_IMG = NULL; T3_RTR = 0; T3_DF = 0; T3_BL = 1;
    for (int i = 0; i < nSPKS; i++) { const OpxSpark *S = &SPKS[i]; double e = sparkEnv(S, now) * fmin(1, S->str); if (e <= 0.002) continue;
        double r = S->rad, P[4][3]; static const double sx[4] = {-1, -1, 1, 1}, sy[4] = {1, -1, -1, 1};
        double dd[3]; int dir = sparkDir(S, dd), dk = dir ? 1 : 0;
        double rr = dir ? r * 0.6 : r;   /* 가운데 동그란 빛 (방향이 있으면 작게 · 원뿔이 따로) */
        for (int k = 0; k < 4; k++) for (int q = 0; q < 3; q++) P[k][q] = S->p[q] + (C3R[q] * sx[k] + C3U[q] * sy[k]) * rr;
        CV a = terCV(P[0], 0, 0), b = terCV(P[1], 0, 1), c = terCV(P[2], 1, 1), d = terCV(P[3], 1, 0);
        double k = fmax(1, S->str); SDL_Color col = {(Uint8)fmin(255, S->c[0] * 255 * k), (Uint8)fmin(255, S->c[1] * 255 * k), (Uint8)fmin(255, S->c[2] * 255 * k), (Uint8)fmin(255, e * 255)};
        triEmit(a, b, c, col, SPKT, NULL); triEmit(a, c, d, col, SPKT, NULL);
        if (dk) {   /* 방향 있는 불꽃 = 꼭짓점이 불꽃 자리인 3D 원뿔 (원뿔 각 그대로) · 꼭짓점에서 밝고 끝으로 갈수록 어두워짐 (더해 섞기) · 한 겹 */
            double ex[3], ey[3]; { double t[3] = {fabs(dd[1]) < 0.9 ? 0 : 1, fabs(dd[1]) < 0.9 ? 1 : 0, 0}; ex[0] = dd[1] * t[2] - dd[2] * t[1]; ex[1] = dd[2] * t[0] - dd[0] * t[2]; ex[2] = dd[0] * t[1] - dd[1] * t[0];
                double l = sqrt(dot3(ex, ex)); for (int q = 0; q < 3; q++) ex[q] /= l; ey[0] = dd[1] * ex[2] - dd[2] * ex[1]; ey[1] = dd[2] * ex[0] - dd[0] * ex[2]; ey[2] = dd[0] * ex[1] - dd[1] * ex[0]; }
            double L = r * 4; T3_SM = 1; enum { NS = 32, NR = 6 };   /* 한 겹 · 둘레 32 × 길이 6 칸으로 잘게 나눔 */
            double h = S->ang * M_PI / 360, R = L * fmin(3, tan(h)), ch = cos(atan2(R, L)), sh = sin(atan2(R, L));
            SDL_Color cc = col; cc.a = (Uint8)fmin(255, e * 255 * 0.45);
            /* 꼭짓점 밝기 = (1 − 길이 비율) × |면 · 시선|^1.5 — 시선과 마주 보는 면 (화면의 원뿔 가운데) 은 밝고 옆으로 비껴 보이는 가장자리는 0 (빛 덩어리를 지나는 길이가 짧음) */
            static double PV[NR + 1][NS + 1][3], LV[NR + 1][NS + 1];
            for (int a = 0; a <= NS; a++) { double an = 2 * M_PI * a / NS, ca = cos(an), sa = sin(an), nr[3];
                for (int q = 0; q < 3; q++) nr[q] = (ex[q] * ca + ey[q] * sa) * ch - dd[q] * sh;
                for (int t = 0; t <= NR; t++) { double f = (double)t / NR, *P = PV[t][a];
                    for (int q = 0; q < 3; q++) P[q] = S->p[q] + dd[q] * L * f + (ex[q] * ca + ey[q] * sa) * R * f;
                    double v[3] = {C3E[0] - P[0], C3E[1] - P[1], C3E[2] - P[2]}, vl = sqrt(dot3(v, v)); double m = vl > 1e-9 ? fabs(dot3(nr, v)) / vl : 1;
                    LV[t][a] = (1 - f) * pow(m, 1.5); } }
            for (int t = 0; t < NR; t++) for (int a = 0; a < NS; a++) {
                CV A = terCV(PV[t][a], 0.5, 0.5), B = terCV(PV[t + 1][a], 0.5, 0.5), C = terCV(PV[t + 1][a + 1], 0.5, 0.5), D = terCV(PV[t][a + 1], 0.5, 0.5);
                A.l[0] = A.l[1] = A.l[2] = (float)LV[t][a]; B.l[0] = B.l[1] = B.l[2] = (float)LV[t + 1][a]; C.l[0] = C.l[1] = C.l[2] = (float)LV[t + 1][a + 1]; D.l[0] = D.l[1] = D.l[2] = (float)LV[t][a + 1];
                triEmit(A, B, C, cc, NULL, NULL); if (t) triEmit(A, C, D, cc, NULL, NULL); }   /* t = 0 줄은 꼭짓점 하나라 삼각형 하나 */
            T3_SM = 0;
        }
    }
    T3_FR = fr; T3_SM = sm; T3_IMG = im; T3_BL = 0;
}
/* dis/oje.setParticle — 입자: 프레임마다 움직임 (힘 · 중력 · 공기 저항 조금) · 끝 40 % 동안 흐려짐 · 3D = 카메라를 보는 판 · 2D = 화면 판 */
static SDL_Texture *PTCT;
static SDL_Texture *ptcDefTex(void) {
    if (!PTCT) { enum { N = 32 }; static uint32_t px[N * N]; for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) { double dx = (x + 0.5) / N * 2 - 1, dy = (y + 0.5) / N * 2 - 1, r = sqrt(dx * dx + dy * dy), a = r >= 1 ? 0 : pow(1 - r * r, 1.6);
            px[y * N + x] = 0x00ffffffu | ((uint32_t)(a * 255 + 0.5) << 24); }
        PTCT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, N, N); if (PTCT) { SDL_SetTextureBlendMode(PTCT, SDL_BLENDMODE_BLEND); SDL_UpdateTexture(PTCT, NULL, px, N * 4); } }
    return PTCT;
}
static void ptcStep(int dim) {   /* 이 차원의 입자를 지난 프레임부터 지금까지 움직이고 다 된 것은 뺌 */
    static double last[4]; double now = perf_now(), dt = last[dim] > 0 ? (now - last[dim]) / 1000.0 : 0; last[dim] = now; if (dt > 0.1) dt = 0.1;
    if (dt <= 0) return; int k = 0; float g = dim == 3 ? 9.8f : 980.0f, dr = (float)exp(-0.6 * dt);
    for (int i = 0; i < nPTCL; i++) { Ptc *q = &PTCL[i];
        if (q->dim == dim) { q->age += (float)dt; if (q->age >= q->life) continue;
            if (q->grav) q->v[1] -= g * (float)dt; for (int c = 0; c < 3; c++) { q->v[c] *= dr; q->p[c] += q->v[c] * (float)dt; } }
        if (k != i) PTCL[k] = *q; k++; }
    nPTCL = k; gfx_ptc_collide(dim, dt);
}
static float ptcFade(const Ptc *q) { float t = q->age / q->life; return t < 0.6f ? 1.0f : fmaxf(0, 1 - (t - 0.6f) / 0.4f); }
static void ptcEmit3(void) {
    if (!nPTCL) return; if (!MIRP) ptcStep(3);
    int fr = T3_FR, sm = T3_SM; Img *im = T3_IMG; T3_FR = 0; T3_SM = 0; T3_IMG = NULL; T3_RTR = 0; T3_DF = 0; T3_BL = 0;
    for (int i = 0; i < nPTCL; i++) { const Ptc *q = &PTCL[i]; if (q->dim != 3) continue; float a = ptcFade(q); if (a <= 0.004f) continue;
        SDL_Texture *t = q->img ? imgTex((Img *)q->img) : ptcDefTex(); if (!t) continue;
        double P[4][3]; static const double sx[4] = {-1, -1, 1, 1}, sy[4] = {1, -1, -1, 1};
        for (int k = 0; k < 4; k++) for (int c = 0; c < 3; c++) P[k][c] = q->p[c] + (C3R[c] * sx[k] * q->s[0] + C3U[c] * sy[k] * q->s[1]) * 0.5;
        CV A = terCV(P[0], q->uv[0], q->uv[1]), B = terCV(P[1], q->uv[0], q->uv[3]), C = terCV(P[2], q->uv[2], q->uv[3]), D = terCV(P[3], q->uv[2], q->uv[1]);
        SDL_Color col = {q->c[0], q->c[1], q->c[2], (Uint8)(a * 255)}; triEmit(A, B, C, col, t, NULL); triEmit(A, C, D, col, t, NULL); }
    T3_FR = fr; T3_SM = sm; T3_IMG = im;
}
static SDL_Texture *FOGT;
static SDL_Texture *fogDefTex(void) {   /* 기본 안개 덩어리 64 px: 둥근 가장자리 + 잡음 (뭉게구름처럼 · 겹치면 이음매가 안 보임) */
    if (!FOGT) { enum { N = 64 }; static uint32_t px[N * N];
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) { double dx = (x + 0.5) / N * 2 - 1, dy = (y + 0.5) / N * 2 - 1, r = sqrt(dx * dx + dy * dy), nz = 0, am = 0.5, f = 3;
            for (int o = 0; o < 4; o++) { nz += am * sin(dx * f * 2.1 + o * 1.3 + sin(dy * f * 1.7 + o)) * cos(dy * f * 1.9 - o * 0.7 + sin(dx * f * 1.3)); am *= 0.5; f *= 2.03; }
            double e = r + nz * 0.22, a = e >= 1 ? 0 : pow(1 - e * e, 1.8) * (0.8 + 0.2 * nz); if (a < 0) a = 0; if (a > 1) a = 1;
            px[y * N + x] = 0x00ffffffu | ((uint32_t)(a * 255 + 0.5) << 24); }
        FOGT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, N, N); if (FOGT) { SDL_SetTextureBlendMode(FOGT, SDL_BLENDMODE_BLEND); SDL_UpdateTexture(FOGT, NULL, px, N * 4); } }
    return FOGT;
}
static void wkEmit3(void) {   /* 물살 흔적 (품질 1 · 기본 그리기): 수면의 높이를 따라 눕힌 부드러운 자국 — 격자 꼭짓점에 칠하면 굽은 자취가 칸을 따라 꺾임 */
    extern int sea_wakes(double (*w)[4], int max); extern double sea_wave_any(double x, double z); if (TRA_QLT < 1 || MIRP || (GLON && TRA_QLT >= 2)) return;
    double w[48][4]; int n = sea_wakes(w, 48); if (!n) return; SDL_Texture *t = fogDefTex(); if (!t) return;
    int fr = T3_FR, sm = T3_SM; Img *im = T3_IMG; T3_FR = 0; T3_SM = 0; T3_IMG = NULL; T3_RTR = 0; T3_DF = 0; T3_BL = 0;
    enum { G = 4 }; double V[G + 1][G + 1][3];
    for (int i = 0; i < n; i++) { double r = w[i][2] * 1.5, rt = w[i][0] * 7.3 + w[i][1] * 4.1, cr = cos(rt), sr = sin(rt); int a = (int)(255 * fmin(0.55, 0.5 * w[i][3])); if (a < 2) continue; SDL_Color col = {225, 246, 244, (Uint8)a};
        for (int j = 0; j <= G; j++) for (int k = 0; k <= G; k++) { double u = (k * 2.0 / G - 1) * r, v = (j * 2.0 / G - 1) * r; V[j][k][0] = w[i][0] + u * cr - v * sr; V[j][k][2] = w[i][1] + u * sr + v * cr; V[j][k][1] = sea_wave_any(V[j][k][0], V[j][k][2]) + 0.03; }
        for (int j = 0; j < G; j++) for (int k = 0; k < G; k++) { double u0 = (double)k / G, u1 = (k + 1.0) / G, v0 = (double)j / G, v1 = (j + 1.0) / G; CV A = terCV(V[j][k], u0, v0), B = terCV(V[j + 1][k], u0, v1), C = terCV(V[j + 1][k + 1], u1, v1), D = terCV(V[j][k + 1], u1, v0);
            triEmit(A, B, C, col, t, NULL); triEmit(A, C, D, col, t, NULL); } }
    T3_FR = fr; T3_SM = sm; T3_IMG = im;
}
static void fogStep(int dim) { static double last[4]; double now = perf_now(), dt = last[dim] > 0 ? (now - last[dim]) / 1000.0 : 0; last[dim] = now; gfx_fog_step(dim, dt); }
static float fogFade(const FogP *q) { float t = q->age / q->life; return t < 0.15f ? t / 0.15f : t > 0.6f ? fmaxf(0, 1 - (t - 0.6f) / 0.4f) : 1.0f; }
static void fogLit(const FogP *q, Uint8 *o) {   /* 안개 빛: 해 쪽은 밝게 (구름처럼 고르게) + optix 점광 (가까울수록) */
    double L[3] = {0.62, 0.62, 0.62};
    for (int i = 0; i < nOPX; i++) { const OpxL *P = &OPX[i]; double d2 = 0; for (int k = 0; k < 3; k++) { double d = P->p[k] - q->p[k]; d2 += d * d; } double f = P->s / (1 + d2 / 16.0); if (f < 0.004) continue; for (int k = 0; k < 3; k++) L[k] += P->c[k] * f * 0.8; }
    for (int k = 0; k < 3; k++) { double v = q->c[k] * fmin(1.6, L[k] + 0.38); o[k] = (Uint8)(v > 255 ? 255 : v); }
}
static int fogNoSoft(void) { static int v = -1; if (v < 0) v = getenv("JDH_NOFOGSOFT") != NULL; return v; }
static int fogGround(double x, double z, double *y) {   /* 안개 밑 땅 높이 (Terra 지형 · 바다/호수 면) */
    int ok = 0; double best = -1e300;
    for (int t = 0; t < nTERS; t++) { const Terra *T = TERS[t]; if (!T->o || T->o->dead || T->o->off) continue; double h; if (ter_at(T, x, z, &h, NULL) && h > best) { best = h; ok = 1; } }
    if (ok) *y = best; return ok;
}
static void fogEmit3(void) {
    if (!MIRP) fogStep(3); if (!nFOGP) return;
    int fr = T3_FR, sm = T3_SM; Img *im = T3_IMG; T3_FR = 0; T3_SM = 0; T3_IMG = NULL; T3_RTR = 0; T3_DF = 0; T3_BL = 0;
    for (int i = 0; i < nFOGP; i++) { const FogP *q = &FOGP[i]; if (q->dim != 3) continue; float a = fogFade(q) * q->a; if (a <= 0.004f) continue;
        SDL_Texture *t = q->img ? imgTex((Img *)q->img) : fogDefTex(); if (!t) continue;
        double r = q->r0 * (0.6 + 0.8 * q->age / q->life), d2 = 0; for (int k = 0; k < 3; k++) { double d = q->p[k] - C3E[k]; d2 += d * d; }
        if (d2 < r * r * 0.5) continue;   /* 카메라가 덩어리 안 → 판 대신 화면 덮개 (gfx_fog_inside) */
        float sa = (float)fmin(1, (sqrt(d2) - r * 0.7) / (r * 0.6 + 1e-9)); a *= sa;   /* 가까이 오면 서서히 (판이 눈앞에서 툭 사라지지 않게) */
        double P[4][3], rt = (i * 2.399963) - (int)(i * 2.399963 / 6.283185) * 6.283185, cr = cos(rt), sr = sin(rt);   /* 덩어리마다 돌려 같은 무늬가 늘어서지 않게 */
        static const double sx[4] = {-1, -1, 1, 1}, sy[4] = {1, -1, -1, 1};
        for (int k = 0; k < 4; k++) { double u = sx[k] * cr - sy[k] * sr, w = sx[k] * sr + sy[k] * cr; for (int c = 0; c < 3; c++) P[k][c] = q->p[c] + (C3R[c] * u + C3U[c] * w) * r; }
        Uint8 lc[3]; fogLit(q, lc);
        double gy = -1e30; int low = 0;   /* 땅에 걸친 덩어리만 잘게 나눠 땅 가까운 칸을 흐리게 (가운데 아래 + 판 네 귀 아래 — 뒤 · 옆 언덕에 닿는 판도) */
        if (!fogNoSoft()) { double g; if (fogGround(q->p[0], q->p[2], &g)) { gy = g; if (q->p[1] - r < g + r * 0.5) low = 1; }
            for (int k = 0; k < 4 && !low; k++) if (fogGround(P[k][0], P[k][2], &g)) { if (gy < -1e29) gy = g; if (P[k][1] < g + r * 0.45) low = 1; } }
        if (!low) { CV A = terCV(P[0], q->uv[0], q->uv[1]), B = terCV(P[1], q->uv[0], q->uv[3]), C = terCV(P[2], q->uv[2], q->uv[3]), D = terCV(P[3], q->uv[2], q->uv[1]);
            SDL_Color col = {lc[0], lc[1], lc[2], (Uint8)(fminf(1, a) * 255)}; triEmit(A, B, C, col, t, NULL); triEmit(A, C, D, col, t, NULL); continue; }
        enum { G = 6 }; double V[G + 1][G + 1][3], U_[G + 1], W_[G + 1];
        for (int j = 0; j <= G; j++) { double fy = (double)j / G; W_[j] = q->uv[1] + (q->uv[3] - q->uv[1]) * fy;
            for (int k = 0; k <= G; k++) { double fx = (double)k / G; if (!j) U_[k] = q->uv[0] + (q->uv[2] - q->uv[0]) * fx;
                for (int c = 0; c < 3; c++) { double top = P[0][c] + (P[3][c] - P[0][c]) * fx, bot = P[1][c] + (P[2][c] - P[1][c]) * fx; V[j][k][c] = top + (bot - top) * fy; } } }
        for (int j = 0; j < G; j++) for (int k = 0; k < G; k++) { double cx = 0, cy = 0, cz = 0;
            for (int c = 0; c < 4; c++) { const double *v = V[j + (c >> 1)][k + (c & 1)]; cx += v[0] * 0.25; cy += v[1] * 0.25; cz += v[2] * 0.25; }
            double g2; if (!fogGround(cx, cz, &g2)) g2 = gy; if (g2 < -1e29) g2 = cy - r; double e = (cy - g2) / (r * 0.45); if (e <= 0) continue; if (e > 1) e = 1; e = e * e * (3 - 2 * e);
            float aa = (float)(fminf(1, a) * e); if (aa <= 0.004f) continue;
            CV A = terCV(V[j][k], U_[k], W_[j]), B = terCV(V[j + 1][k], U_[k], W_[j + 1]), C = terCV(V[j + 1][k + 1], U_[k + 1], W_[j + 1]), D = terCV(V[j][k + 1], U_[k + 1], W_[j]);
            SDL_Color col = {lc[0], lc[1], lc[2], (Uint8)(aa * 255)}; triEmit(A, B, C, col, t, NULL); triEmit(A, C, D, col, t, NULL); } }
    T3_FR = fr; T3_SM = sm; T3_IMG = im;
}
static void fogDraw2(void) {
    fogStep(2); if (!nFOGP) return; jdh__redraw();
    for (int i = 0; i < nFOGP; i++) { const FogP *q = &FOGP[i]; if (q->dim != 2) continue; float a = fogFade(q) * q->a; if (a <= 0.004f) continue;
        SDL_Texture *t = q->img ? imgTex((Img *)q->img) : fogDefTex(); if (!t) continue;
        double r = q->r0 * (0.6 + 0.8 * q->age / q->life), rt = i * 2.399963, cr = cos(rt), sr = sin(rt);
        SDL_Vertex v[4]; static const float cx[4] = {-1, 1, 1, -1}, cy[4] = {1, 1, -1, -1}; int idx[6] = {0, 1, 2, 0, 2, 3};
        float uu[4] = {q->uv[0], q->uv[2], q->uv[2], q->uv[0]}, vv[4] = {q->uv[1], q->uv[1], q->uv[3], q->uv[3]};
        for (int k = 0; k < 4; k++) { double u = cx[k] * cr - cy[k] * sr, w = cx[k] * sr + cy[k] * cr; w2s(q->p[0] + u * r, q->p[1] + w * r, &v[k].position.x, &v[k].position.y);
            v[k].color.r = q->c[0]; v[k].color.g = q->c[1]; v[k].color.b = q->c[2]; v[k].color.a = (Uint8)(fminf(1, a) * 255); v[k].tex_coord.x = uu[k]; v[k].tex_coord.y = vv[k]; }
        SDL_SetTextureColorMod(t, 255, 255, 255); SDL_SetTextureAlphaMod(t, 255); SDL_RenderGeometry(ren, t, v, 4, idx, 6); }
}
static void fogCover3(void) {   /* 카메라가 안개 속 → 화면 전체를 안개 색으로 덮음 (3D 장면 위 · 2D/UI 아래) */
    if (!nFOGP) return; float rgb[3]; double a = gfx_fog_inside(C3E, rgb); if (a <= 0.004) return;
    int w, h; pixSize(&w, &h); SDL_Vertex v[4]; int idx[6] = {0, 1, 2, 0, 2, 3}; float X[4] = {0, (float)w, (float)w, 0}, Y[4] = {0, 0, (float)h, (float)h};
    for (int k = 0; k < 4; k++) { v[k].position.x = X[k]; v[k].position.y = Y[k]; v[k].color.r = (Uint8)rgb[0]; v[k].color.g = (Uint8)rgb[1]; v[k].color.b = (Uint8)rgb[2]; v[k].color.a = (Uint8)(a * 255); v[k].tex_coord.x = v[k].tex_coord.y = 0; }
    SDL_RenderGeometry(ren, NULL, v, 4, idx, 6);
}
static void vlineEmit3(void) {   /* oje.setVector + setLine — 두 오브젝트 사이 띠 (카메라를 봄) */
    if (!nVLN) return; int fr = T3_FR, sm = T3_SM; Img *im = T3_IMG; T3_FR = 0; T3_SM = 0; T3_IMG = NULL; T3_RTR = 0; T3_DF = 0; T3_BL = 0;
    for (int i = 0; i < nVLN; i++) { const VLine *L = &VLN[i]; if (L->dim != 3 || L->th <= 0) continue; double a[3], b[3]; if (!gfx_vline_end(L, 0, a) || !gfx_vline_end(L, 1, b)) continue;
        double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, m[3] = {(a[0] + b[0]) / 2 - C3E[0], (a[1] + b[1]) / 2 - C3E[1], (a[2] + b[2]) / 2 - C3E[2]}, s[3] = {d[1] * m[2] - d[2] * m[1], d[2] * m[0] - d[0] * m[2], d[0] * m[1] - d[1] * m[0]};
        double sl = sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]); if (sl < 1e-12) continue; for (int q = 0; q < 3; q++) s[q] *= L->th * 0.5 / sl;
        double P[4][3]; for (int q = 0; q < 3; q++) { P[0][q] = a[q] + s[q]; P[1][q] = a[q] - s[q]; P[2][q] = b[q] - s[q]; P[3][q] = b[q] + s[q]; }
        CV A = terCV(P[0], 0, 0), B = terCV(P[1], 0, 1), C = terCV(P[2], 1, 1), D = terCV(P[3], 1, 0);
        SDL_Color col = {L->c[0], L->c[1], L->c[2], L->c[3]}; triEmit(A, B, C, col, NULL, NULL); triEmit(A, C, D, col, NULL, NULL); triEmit(A, C, B, col, NULL, NULL); triEmit(A, D, C, col, NULL, NULL); }
    T3_FR = fr; T3_SM = sm; T3_IMG = im;
}
static void vlineDraw2(void) {   /* dis.setVector + setLine */
    for (int i = 0; i < nVLN; i++) { const VLine *L = &VLN[i]; if (L->dim != 2 || L->th <= 0) continue; double a[3], b[3]; if (!gfx_vline_end(L, 0, a) || !gfx_vline_end(L, 1, b)) continue;
        float ax, ay, bx, by; w2s(a[0], a[1], &ax, &ay); w2s(b[0], b[1], &bx, &by); float dx = bx - ax, dy = by - ay, l = sqrtf(dx * dx + dy * dy); if (l < 1e-6f) continue;
        float h = (float)(L->th * TX_z * TX_d * 0.5); if (h < 0.5f) h = 0.5f; float nx = -dy / l * h, ny = dx / l * h;
        SDL_Vertex v[4]; float px[4] = {ax + nx, ax - nx, bx - nx, bx + nx}, py[4] = {ay + ny, ay - ny, by - ny, by + ny}; int idx[6] = {0, 1, 2, 0, 2, 3};
        for (int k = 0; k < 4; k++) { v[k].position.x = px[k]; v[k].position.y = py[k]; v[k].color.r = L->c[0]; v[k].color.g = L->c[1]; v[k].color.b = L->c[2]; v[k].color.a = L->c[3]; v[k].tex_coord.x = v[k].tex_coord.y = 0; }
        SDL_RenderGeometry(ren, NULL, v, 4, idx, 6); }
}
static void ptcDraw2(void) {
    if (!nPTCL) return; ptcStep(2);
    for (int i = 0; i < nPTCL; i++) { const Ptc *q = &PTCL[i]; if (q->dim != 2) continue; float a = ptcFade(q); if (a <= 0.004f) continue;
        SDL_Texture *t = q->img ? imgTex((Img *)q->img) : ptcDefTex(); if (!t) continue;
        SDL_Vertex v[4]; static const float cx[4] = {-1, 1, 1, -1}, cy[4] = {1, 1, -1, -1}; int idx[6] = {0, 1, 2, 0, 2, 3};
        float uu[4] = {q->uv[0], q->uv[2], q->uv[2], q->uv[0]}, vv[4] = {q->uv[1], q->uv[1], q->uv[3], q->uv[3]};
        for (int k = 0; k < 4; k++) { w2s(q->p[0] + cx[k] * q->s[0] * 0.5, q->p[1] + cy[k] * q->s[1] * 0.5, &v[k].position.x, &v[k].position.y);
            v[k].color.r = q->c[0]; v[k].color.g = q->c[1]; v[k].color.b = q->c[2]; v[k].color.a = (Uint8)(a * 255); v[k].tex_coord.x = uu[k]; v[k].tex_coord.y = vv[k]; }
        SDL_SetTextureColorMod(t, 255, 255, 255); SDL_SetTextureAlphaMod(t, 255); SDL_RenderGeometry(ren, t, v, 4, idx, 6); }
}
static void render3d(DrawList *dl) {
    woFrame(); double now = perf_now(); sparkTick(now); int n0 = nOPX; SPK_NL = 0; SPK_I0 = n0;
    for (int i = 0; i < nSPKS && nOPX < OPX_MAX; i++) { const OpxSpark *S = &SPKS[i]; double e = sparkEnv(S, now); if (e <= 0.01) continue;
        OpxL L; memset(&L, 0, sizeof L); memcpy(L.p, S->p, sizeof L.p); memcpy(L.c, S->c, sizeof L.c); L.s = S->str * e * 0.5;
        if (S->dir) { L.spot = 1; L.ang = S->ang; memcpy(L.d, S->d, sizeof L.d); memcpy(L.aim, S->aim, sizeof L.aim); }   /* 방향 = 원뿔 빛 (opx.setLight 와 같음) */
        OPX[nOPX++] = L; SPK_NL++; }
    for (int i = 0; i < nOGLOW && nOPX < OPX_MAX; i++) {   /* opx.setObjGlow — 오브젝트 자리의 점광 (따라 움직임 · 진짜 빛처럼 동굴 어둠도 켬) */
        if (OGLOW_S[i] <= 0) continue;   /* 0 = 형광 — 빛은 안 냄 */
        Obj *o = gfx_obj(jb_in(OGLOW_ID[i])); if (!o || !o->m3 || o->off) continue;
        OpxL L; memset(&L, 0, sizeof L); L.p[0] = o->pos[0]; L.p[1] = o->pos[1]; L.p[2] = o->m3->z; int R_, G_, B_; hexRGB(ocol(o), &R_, &G_, &B_); L.c[0] = R_ / 255.0; L.c[1] = G_ / 255.0; L.c[2] = B_ / 255.0; L.s = OGLOW_S[i]; OPX[nOPX++] = L; }
    if (nOPX != n0) OPX_VER++;
    render3dB(dl);
    if (nOPX != n0) { nOPX = n0; OPX_VER++; } SPK_NL = 0;
    if (nSPKS || nFOGP) jdh__redraw();   /* 불꽃이 남아 있는 동안 계속 다시 그림 */
}
static void render3dB(DrawList *dl) {   /* oje.setAntiAliasing(true): 3D 를 가로 · 세로 2 배 판에 그린 뒤 줄여서 (선형 = 2×2 평균) 화면에 — 모서리 계단이 부드러워짐 */
#ifndef JB_WASM   /* HTML · APK 는 WebGL 이 이미 안티에일리어싱 (antialias: true) */
    if (OJE_AA && !GLON && gfx_oje() && SDL_RenderTargetSupported(ren)) {   /* GLManager 는 잠시 그대로 (판에 깊이 버퍼가 없음) */
        int w, h; pixSize(&w, &h);
        if (!AAT || AAW != w * 2 || AAH != h * 2) {
            if (AAT) SDL_DestroyTexture(AAT);
            AAT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w * 2, h * 2); AAW = w * 2; AAH = h * 2;
            if (AAT) { SDL_SetTextureScaleMode(AAT, SDL_ScaleModeLinear); SDL_SetTextureBlendMode(AAT, SDL_BLENDMODE_NONE); }
        }
        SDL_Texture *prevT = SDL_GetRenderTarget(ren);   /* PageJaw 게임 칸에 그리는 중이면 그 판으로 되돌림 */
        if (AAT && SDL_SetRenderTarget(ren, AAT) == 0) {
            int r, g, b; hexRGB(bgNow, &r, &g, &b);
            SDL_SetRenderDrawColor(ren, (Uint8)r, (Uint8)g, (Uint8)b, 255); SDL_RenderClear(ren);
            SDL_RenderSetScale(ren, 2, 2); AAOV[0] = w; AAOV[1] = h;
            { double q0 = perf_now(); render3dIn(dl); TT[5] += perf_now() - q0; }
            AAOV[0] = AAOV[1] = 0; SDL_RenderSetScale(ren, 1, 1);
            SDL_SetRenderTarget(ren, prevT);
            SDL_RenderCopy(ren, AAT, NULL, NULL);
            return;
        }
    }
#endif
    static int st = -1; static double tS, t0; static long nTri, nTer, nOb, nObD, nBat; static double mS[3]; static int nS; if (st < 0) st = getenv("JDH_R3_STATS") != NULL;   /* JDH_R3_STATS=1: 3D 그리기 평균 ms · 삼각형 (2 초마다) */
    if (FL_ON < 0) { const char *e = getenv("JDH_FRAMELOG"); FL_ON = e && *e ? 1 : 0; }
    double a0 = st || FL_ON > 0 ? perf_now() : 0;
    envFrame(); envCapture(dl);
    memset(FBR, 0, sizeof FBR); R3_FB = 0; R3_BK[0] = R3_BK[1] = R3_BK[2] = R3_BK[3] = 0; R3_TERT = R3_OBJ = R3_OBJD = R3_BAT = 0; R3_MS[0] = R3_MS[1] = R3_MS[2] = 0;
    for (int q = 0; q < 4; q++) { SPK[q] = 0; SPKN[q] = 0; }
    mirPass(dl);
    { double q0 = perf_now(); render3dIn(dl); TT[5] += perf_now() - q0; }
    if (FL_ON > 0) {   /* JDH_FRAMELOG=파일: 0.5 초마다 요약 + JDH_FRAMELOG_MS (기본 12) ms 넘은 프레임 한 줄씩 (+ 3D 부분 · 그리기 밖: 입력 · 물리 · run · 잠금 (= 스크립트) · 잠) (실제 PC 의 끊김 원인 찾기) */
        static double lastS, w0, wMax, wSum, wCpu, wGl, wPr; static int wN; static FILE *ff; static long fc0[8]; if (!ff) { ff = fopen(getenv("JDH_FRAMELOG"), "w"); if (!ff) FL_ON = 0; }
        double e_ = perf_now(), fr = lastS ? a0 - lastS : 0, cpu = e_ - a0 - R3_MS[2]; lastS = a0; if (!w0) w0 = a0;
        static double prevGl, prevCpu, prevPr; static long pc[8];
        static double flMs = -1; if (flMs < 0) { const char *e = getenv("JDH_FRAMELOG_MS"); flMs = e ? atof(e) : 12; }   /* 이보다 긴 프레임은 한 줄씩 (165 Hz 한 프레임 = 6 ms) */
        if (ff && fr > flMs) fprintf(ff, "  끊김 %.0f ms (지난 프레임: 3D CPU %.1f · GL/GPU %.1f · 화면 내기 %.1f · 나머지 %.1f · 텍스쳐 올림 %ld KB · 만들기 %ld · 밉맵 %ld (%ld KB) · 붙박이 버퍼 %ld KB · 흘림 %ld KB · 굽기 %ld · 그림나무 %ld · 셰이더 %.0f ms %d 개)\n", fr, prevCpu, prevGl, prevPr, fr - prevCpu - prevGl - prevPr, pc[0] >> 10, pc[4], pc[1], pc[2] >> 10, pc[3] >> 10, pc[5] >> 10, pc[6], pc[7], SHMS, SHN); if (fr > flMs) SHMS = 0, SHN = 0;
        static double pv[16]; double cv[16] = {R3_MS[0], R3_MS[1], SPK[0], SPK[1], SPK[2], SPK[3], RT_FLR[0], RT_FLR[1], RT_FLR[2], RT_FLR[3], RT_FLR[4], RT_FLR[5], R3P[0], R3P[1], R3P[2], R3P[3]}; for (int q = 0; q < 6; q++) RT_FLR[q] = 0;
        double pin[4] = {RD_PIN[0], RD_PIN[1], RD_PIN[2], RD_PIN[3]}; RD_PIN[0] = RD_PIN[1] = RD_PIN[2] = RD_PIN[3] = 0;
        static double ttP[6], ttD[6], ttPv[6]; for (int q = 0; q < 6; q++) { ttD[q] = TT[q] - ttP[q]; ttP[q] = TT[q]; }
        if (ff && fr > flMs) fprintf(ff, "    └ 3D: 지형 %.1f · 정렬 %.1f · 굽기 %.1f · 풀 %.1f · 풀색 %.1f · 그림나무 %.1f · 준비 %.1f · 격자 %.1f · 물체 %.1f · 층 %.1f [지형 그림 %.1f · 지형 메쉬 %.1f · 풀 %.1f · 붙박이 목록 %.1f] │ 밖: 입력 %.1f (이벤트 %.0f · SDL 펌프 %.1f · 처리 최대 %.1f · 마우스 이동 %.0f) · 물리 %.1f · run 기다림 %.1f · 잠금 기다림 %.1f · 잠 %.1f (넘침 최대 %.1f) · 엔진 프레임 일 %.1f · 그리기 앞 %.1f · 2D %.1f (3D 위 표시 %.1f · 2D 물체 %.1f · UI %.1f) · 그리기 전체 %.1f\n", pv[0], pv[1], pv[2], pv[3], pv[4], pv[5], pv[12], pv[13], pv[14], pv[15], ttPv[2], ttPv[3], ttPv[4], ttPv[0], cv[6], pin[0], pin[1], pin[2], pin[3], cv[7], cv[8], cv[9], cv[10], cv[11], RT_FLR[6], GPF[0], GPF[1], GPS[0], GPS[1], GPS[2], RT_FLR[7]);
        memcpy(pv, cv, sizeof pv); memcpy(ttPv, ttD, sizeof ttPv); RT_FLR[6] = RT_FLR[7] = 0;
        wN++; wSum += fr; if (fr > wMax) wMax = fr; wCpu += cpu; wGl += R3_MS[2]; wPr += FL_PRES;
        prevGl = R3_MS[2]; prevCpu = cpu; prevPr = FL_PRES; FL_PRES = 0; for (int q = 0; q < 8; q++) { pc[q] = FLC[q] - fc0[q]; fc0[q] = FLC[q]; }
        if (ff && a0 - w0 >= 500) { fprintf(ff, "%.1f s · fps %.1f · 최악 %.0f ms · 평균 3D CPU %.1f · GL/GPU %.1f · 화면 내기 %.1f · 나머지 %.1f · 삼각형 %d · 붙박이 %d\n", a0 / 1000, wN * 1000.0 / (a0 - w0), wMax, wCpu / wN, wGl / wN, wPr / wN, (wSum - wCpu - wGl - wPr) / wN, nT3B, FL_RIT); fflush(ff); w0 = a0; wN = 0; wMax = wSum = wCpu = wGl = wPr = 0; }
    }
    static double spkMs = -1; if (spkMs < 0) { const char *e = getenv("JDH_SPKMS"); spkMs = e ? atof(e) : 0; }   /* 개발용: CPU 몫 (굽기·풀·풀색·그림) 이 n ms 넘는 프레임도 찍음 */
    if (st && (perf_now() - a0 > 150 || (spkMs > 0 && SPK[0] + SPK[1] + SPK[2] + SPK[3] > spkMs))) fprintf(stderr, "[spike] %.0f ms · 굽기 %.0f (%ld) · 풀 %.0f (%ld) · 풀색 %.0f (%ld) · 지형 %.0f 정렬 %.0f GL %.0f\n", perf_now() - a0, SPK[0], SPKN[0], SPK[1], SPKN[1], SPK[2], SPKN[2], R3_MS[0], R3_MS[1], R3_MS[2]);
    if (st) { tS += perf_now() - a0; nTri += nT3B; nTer += R3_TERT; nOb += R3_OBJ; nObD += R3_OBJD; nBat += R3_BAT; for (int q = 0; q < 3; q++) mS[q] += R3_MS[q]; nS++; if (!t0) t0 = a0; if (a0 - t0 > 2000) { fprintf(stderr, "[r3] %.2f ms · tris %ld (지형 %ld) · 물체 %ld (건너뜀 %ld) · 묶음 %ld · 지형 %.1f 정렬 %.1f GL %.1f ms · %s\n", tS / nS, nTri / nS, nTer / nS, nOb / nS, nObD / nS, nBat / nS, mS[0] / nS, mS[1] / nS, mS[2] / nS, GLON ? "GL" : "SW"); fprintf(stderr, "[ct] 고르기 %.1f · 그림 %.1f (%ld) · 모델 %.1f ms (%ld · 삼각형 %ld · 붙박이 %ld · 인스턴스 %ld · 칸째 그림 %ld)\n", CT_MS[0] / nS, CT_MS[1] / nS, CT_N[1] / nS, CT_MS[2] / nS, CT_N[2] / nS, CT_N[3] / nS, RT_NM / nS, R3_INST / nS, IMPC_N / nS); fprintf(stderr, "[lod] 한도 배율 %.2f · 꼭짓점 %.0f\n", LODK, LODCp);
#if defined(__GLIBC__) && !defined(JB_WASM)
#if __GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33)
{ struct mallinfo2 mi = mallinfo2(); fprintf(stderr, "[mem] 힙 %.1f MB (큰 블록 %.1f MB)\n", (mi.uordblks + mi.hblkhd) / 1048576.0, mi.hblkhd / 1048576.0); }
#else   /* glibc 2.28 대상 (tools/linux/build.sh) 에는 mallinfo2 가 없음 */
{ struct mallinfo mi = mallinfo(); fprintf(stderr, "[mem] 힙 %.1f MB (큰 블록 %.1f MB)\n", ((double)(unsigned)mi.uordblks + (unsigned)mi.hblkhd) / 1048576.0, (unsigned)mi.hblkhd / 1048576.0); }
#endif
#endif
 fprintf(stderr, "[bat] 인스턴스 %ld · 낱 모델 %ld · 풀 %ld · 지형 %ld (먼 묶음 %ld) 안보임 %ld 가까움 %ld 텍없음 %ld 지남 %ld 사본 %ld  해상 %ld 페이드 %ld\n", R3_BK[0], R3_BK[1], R3_BK[2], R3_BK[3], R3_FB, FBR[0], FBR[1], FBR[2], FBR[3], FBR[4], FBR[5], FBR[6]); RT_NM = 0; R3_INST = 0; memset(CT_MS, 0, sizeof CT_MS); memset(CT_N, 0, sizeof CT_N); IMPC_N = 0; tS = 0; nTri = nTer = nOb = nObD = nBat = 0; mS[0] = mS[1] = mS[2] = 0; nS = 0; t0 = a0; } }
}
/* jook 몸 테두리 (jook.setBoxVisible) — 상자 = 모서리 12 개 · 공 = 큰 원 3 개 · 트리거는 노랑 · 그 밖은 초록 (render3d 의 카메라 그대로) */
static int w3s(const double *p, float *x, float *y) {
    double d[3] = {p[0] - C3E[0], p[1] - C3E[1], p[2] - C3E[2]}, c[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)};
    if (c[2] < NEAR3) return 0; *x = (float)(C3W / 2 + C3f * c[0] / c[2]); *y = (float)(C3H / 2 - C3f * c[1] / c[2]); return 1;
}
static void wline(const double *a, const double *b) { SDL_FPoint p[2]; if (w3s(a, &p[0].x, &p[0].y) && w3s(b, &p[1].x, &p[1].y)) SDL_RenderDrawLinesF(ren, p, 2); }   /* 작은 SDL (wasm) 은 DrawLinesF 만 */
/* Emulator 편집 손잡이 — 옮기기 (화살표) · 크기 (끝 네모) · 돌리기 (고리) · X 빨강 · Y 초록 · Z 파랑 (화면 픽셀 · 그린 뒤 마우스가 이것으로 고름) */
static struct { int on, dim; float o[2], a[3][2], ring[3][33][2]; int rok[3][33]; double L, ax[3][3]; } GZ;
static const Uint8 GZC[3][3] = {{235, 77, 75}, {106, 186, 76}, {72, 126, 232}};
static void gzLine(float x0, float y0, float x1, float y1) {   /* 굵기 3 픽셀 */
    float dx = x1 - x0, dy = y1 - y0, L = sqrtf(dx * dx + dy * dy); if (L < 1e-3f) return;
    for (int d = -1; d <= 1; d++) { float nx = -dy / L * d, ny = dx / L * d; SDL_FPoint p[2] = {{x0 + nx, y0 + ny}, {x1 + nx, y1 + ny}}; SDL_RenderDrawLinesF(ren, p, 2); }
}
static void gzHead(float x0, float y0, float x1, float y1) {
    float dx = x1 - x0, dy = y1 - y0, L = sqrtf(dx * dx + dy * dy); if (L < 1e-3f) return; float ux = dx / L, uy = dy / L;
    if (EMU_TOOL == 0 || EMU_TOOL == 3) { SDL_FPoint p[4] = {{x1 + ux * 12, y1 + uy * 12}, {x1 - uy * 6, y1 + ux * 6}, {x1 + uy * 6, y1 - ux * 6}, {x1 + ux * 12, y1 + uy * 12}}; SDL_RenderDrawLinesF(ren, p, 4); for (int t = 1; t < 6; t++) { SDL_FPoint q[2] = {{x1 - uy * t, y1 + ux * t}, {x1 + uy * t, y1 - ux * t}}; q[0].x += ux * (6 - t) * 2; q[0].y += uy * (6 - t) * 2; q[1].x += ux * (6 - t) * 2; q[1].y += uy * (6 - t) * 2; SDL_RenderDrawLinesF(ren, q, 2); } }
    else for (int t = -5; t <= 5; t++) { SDL_FPoint q[2] = {{x1 - 5, y1 + t}, {x1 + 5, y1 + t}}; SDL_RenderDrawLinesF(ren, q, 2); }
}
static void gzRingDraw(int k) {
    SDL_SetRenderDrawColor(ren, GZC[k][0], GZC[k][1], GZC[k][2], 255);
    for (int i = 0; i < 32; i++) if (GZ.rok[k][i] && GZ.rok[k][i + 1]) gzLine(GZ.ring[k][i][0], GZ.ring[k][i][1], GZ.ring[k][i + 1][0], GZ.ring[k][i + 1][1]);
}
static void gzPivotMark(float cx, float cy) {   /* 피벗 표시 = 노란 동그라미 + 십자 */
    SDL_SetRenderDrawColor(ren, 255, 214, 0, 255); SDL_FPoint p[25];
    for (int r = 9; r <= 10; r++) { for (int i = 0; i <= 24; i++) { double a = i * M_PI / 12; p[i].x = (float)(cx + r * cos(a)); p[i].y = (float)(cy + r * sin(a)); } SDL_RenderDrawLinesF(ren, p, 25); }
    SDL_FPoint h[2] = {{cx - 14, cy}, {cx + 14, cy}}, v[2] = {{cx, cy - 14}, {cx, cy + 14}}; SDL_RenderDrawLinesF(ren, h, 2); SDL_RenderDrawLinesF(ren, v, 2);
}
static void gzDraw3(const double *c, const double *R, const double *rot, int grp) {   /* 3D (render3d 의 카메라 그대로) */
    float cx, cy; if (!w3s(c, &cx, &cy)) return;
    double d[3] = {c[0] - C3E[0], c[1] - C3E[1], c[2] - C3E[2]}, z = dot3(d, C3F); if (z < NEAR3) return;
    double L = 90.0 * z / C3f; GZ.L = L; GZ.o[0] = cx; GZ.o[1] = cy; GZ.dim = 3; GZ.on = 1;
    double ry = rot[1] * D2R;
    for (int k = 0; k < 3; k++) {
        double *A = GZ.ax[k];
        if (EMU_TOOL == 2) { if (k == 0) { A[0] = cos(ry); A[1] = 0; A[2] = -sin(ry); } else if (k == 1) { A[0] = 0; A[1] = 1; A[2] = 0; } else { A[0] = R[2]; A[1] = R[5]; A[2] = R[8]; } }   /* 각도 = Ry · Rx · Rz: y 는 세계 Y · x 는 Y 로 돌린 X · z 는 제 Z */
        else if (EMU_TOOL == 1) { A[0] = R[k]; A[1] = R[3 + k]; A[2] = R[6 + k]; }
        else { A[0] = k == 0; A[1] = k == 1; A[2] = k == 2; }   /* 옮기기 · 피벗 = 세계 축 */
        if (EMU_TOOL == 2) {
            double u[3], v[3], t[3] = {fabs(A[0]) < .9, fabs(A[0]) >= .9, 0}; cross3(A, t, u); norm3(u); cross3(A, u, v);
            for (int i = 0; i <= 32; i++) { double a = i * M_PI / 16, P[3]; for (int q = 0; q < 3; q++) P[q] = c[q] + L * .8 * (cos(a) * u[q] + sin(a) * v[q]); GZ.rok[k][i] = w3s(P, &GZ.ring[k][i][0], &GZ.ring[k][i][1]); }
            gzRingDraw(k);
        } else {
            if (grp && EMU_TOOL == 1) { GZ.a[k][0] = cx; GZ.a[k][1] = cy; continue; }   /* 묶음은 크기 없음 */
            double P[3] = {c[0] + A[0] * L, c[1] + A[1] * L, c[2] + A[2] * L};
            if (!w3s(P, &GZ.a[k][0], &GZ.a[k][1])) { GZ.a[k][0] = cx; GZ.a[k][1] = cy; continue; }
            SDL_SetRenderDrawColor(ren, GZC[k][0], GZC[k][1], GZC[k][2], 255); gzLine(cx, cy, GZ.a[k][0], GZ.a[k][1]); gzHead(cx, cy, GZ.a[k][0], GZ.a[k][1]);
        }
    }
    if (EMU_TOOL == 3) gzPivotMark(cx, cy);
}
#ifndef JB_WASM
static void camIcon(const double *eye, const double *at, double s, int main) {   /* 몸통 (상자) + 필름 통 둘 + 렌즈 (앞으로 벌어진 사각뿔) · 보는 곳까지 점선 */
    double f[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]}, L = sqrt(dot3(f, f)); if (L < 1e-9) return; for (int q = 0; q < 3; q++) f[q] /= L;
    double up[3] = {0, 1, 0}, r[3], u[3]; cross3(f, up, r); if (sqrt(dot3(r, r)) < 1e-6) { double z[3] = {0, 0, 1}; cross3(f, z, r); } norm3(r); cross3(r, f, u);
    if (main) SDL_SetRenderDrawColor(ren, 120, 220, 255, 255); else SDL_SetRenderDrawColor(ren, 170, 180, 200, 255);
    double c[3], P[8][3]; for (int q = 0; q < 3; q++) c[q] = eye[q] - f[q] * s * 0.55;
    for (int k = 0; k < 8; k++) { double a = k & 1 ? 0.32 : -0.32, b = k & 2 ? 0.26 : -0.26, d = k & 4 ? 0.5 : -0.5; for (int q = 0; q < 3; q++) P[k][q] = c[q] + (r[q] * a + u[q] * b + f[q] * d) * s; }
    for (int k = 0; k < 8; k++) for (int b = 1; b < 8; b <<= 1) if (!(k & b)) wline(P[k], P[k | b]);
    for (int w = 0; w < 2; w++) { double o[3], prev[3]; for (int q = 0; q < 3; q++) o[q] = c[q] + u[q] * s * 0.5 + f[q] * s * (w ? 0.24 : -0.26);   /* 필름 통 (원) */
        for (int i = 0; i <= 16; i++) { double t = i * M_PI / 8, p[3]; for (int q = 0; q < 3; q++) p[q] = o[q] + (u[q] * cos(t) + f[q] * sin(t)) * s * 0.24; if (i) wline(prev, p); memcpy(prev, p, sizeof p); } }
    double E[4][3]; for (int k = 0; k < 4; k++) { double a = k & 1 ? 0.3 : -0.3, b = k & 2 ? 0.24 : -0.24; for (int q = 0; q < 3; q++) E[k][q] = eye[q] + (f[q] * 0.45 + r[q] * a + u[q] * b) * s; }
    double B[3]; for (int q = 0; q < 3; q++) B[q] = eye[q] - f[q] * s * 0.05;
    for (int k = 0; k < 4; k++) wline(B, E[k]); wline(E[0], E[1]); wline(E[1], E[3]); wline(E[3], E[2]); wline(E[2], E[0]);
    SDL_SetRenderDrawColor(ren, main ? 120 : 170, main ? 220 : 180, 255, 110);
    for (int i = 0; i < 24; i += 2) { double a[3], b[3]; for (int q = 0; q < 3; q++) { a[q] = eye[q] + (at[q] - eye[q]) * i / 24.0; b[q] = eye[q] + (at[q] - eye[q]) * (i + 1) / 24.0; } wline(a, b); }
}
static void emuCamIcons(const Cam3 *game) {
    double ve[3] = {CAM3.eye[0], CAM3.eye[1], CAM3.eye[2]};
    static double E[16][3], A[16][3]; int mi = -1, n = gfx_yun_cams(E, A, &mi, 16);
    if (!n) { memcpy(E[0], game->eye, sizeof E[0]); memcpy(A[0], game->at, sizeof A[0]); n = 1; mi = 0; }
    else if (mi >= 0) { memcpy(E[mi], game->eye, sizeof E[mi]); memcpy(A[mi], game->at, sizeof A[mi]); }
    for (int i = 0; i < n; i++) { double d[3] = {E[i][0] - ve[0], E[i][1] - ve[1], E[i][2] - ve[2]}, s = fmin(3, fmax(0.25, sqrt(dot3(d, d)) * 0.06)); camIcon(E[i], A[i], s, i == mi); }
    static double rp[80][3], kp[64][3];
    for (int a = 0; ; a++) { int nk = 0, m = gfx_kef_cam_path(a, rp, 80, kp, 64, &nk); if (m < 0) break;   /* 카메라 키프레임: 눈이 지나는 길 (하늘색) · 키프레임 (마름모) */
        SDL_SetRenderDrawColor(ren, 120, 220, 255, 255); for (int i = 1; i < m; i++) wline(rp[i - 1], rp[i]);
        for (int i = 0; i < nk; i++) { float x, y; if (!w3s(kp[i], &x, &y)) continue; for (int t = -6; t <= 6; t++) { float h = 6 - fabsf((float)t); SDL_FPoint q[2] = {{x - h, y + t}, {x + h, y + t}}; SDL_RenderDrawLinesF(ren, q, 2); } } }
}
#endif
static void gzDraw2(float cx, float cy, double ppu, double ang) {   /* 2D (화면 픽셀 · 위 = +y) */
    GZ.on = 1; GZ.dim = 2; GZ.o[0] = cx; GZ.o[1] = cy; GZ.L = 80 / (ppu > 1e-9 ? ppu : 1);
    double a = EMU_TOOL == 1 ? ang * D2R : 0;
    if (EMU_TOOL == 2) {
        GZ.ax[2][0] = 0; GZ.ax[2][1] = 0; GZ.ax[2][2] = -1;   /* 보는 쪽 (2D 각도 + = 시계 반대) */
        for (int i = 0; i <= 32; i++) { double t = i * M_PI / 16; GZ.ring[2][i][0] = (float)(cx + 64 * cos(t)); GZ.ring[2][i][1] = (float)(cy - 64 * sin(t)); GZ.rok[2][i] = 1; }
        gzRingDraw(2); return;
    }
    for (int k = 0; k < 2; k++) {
        double ux = k == 0 ? cos(a) : -sin(a), uy = k == 0 ? sin(a) : cos(a);
        GZ.ax[k][0] = ux; GZ.ax[k][1] = uy; GZ.ax[k][2] = 0;
        GZ.a[k][0] = (float)(cx + ux * 80); GZ.a[k][1] = (float)(cy - uy * 80);
        SDL_SetRenderDrawColor(ren, GZC[k][0], GZC[k][1], GZC[k][2], 255); gzLine(cx, cy, GZ.a[k][0], GZ.a[k][1]); gzHead(cx, cy, GZ.a[k][0], GZ.a[k][1]);
    }
    if (EMU_TOOL == 3) gzPivotMark(cx, cy);
}
/* 발광 — 오브젝트 창에서 누른 것 (금색) · 오버레이로 고른 것 (주황) · 다중 선택 (하늘색): 화면에 비친 모양의 볼록 껍질을 몇 겹으로 (벽 너머도 보임) */
static SDL_FPoint OVB[2]; static int OVBOK;   /* 오버레이로 고른 것의 화면 상자 (픽셀) — 도구 단추를 그 옆에 */
static int hullF(SDL_FPoint *p, int n, SDL_FPoint *h) {   /* 볼록 껍질 (monotone chain · p 는 정렬됨) */
    for (int i = 1; i < n; i++) { SDL_FPoint t = p[i]; int j = i - 1; while (j >= 0 && (p[j].x > t.x || (p[j].x == t.x && p[j].y > t.y))) { p[j + 1] = p[j]; j--; } p[j + 1] = t; }
    int k = 0;
    for (int i = 0; i < n; i++) { while (k >= 2 && (h[k - 1].x - h[k - 2].x) * (p[i].y - h[k - 2].y) - (h[k - 1].y - h[k - 2].y) * (p[i].x - h[k - 2].x) <= 0) k--; h[k++] = p[i]; }
    for (int i = n - 2, t = k + 1; i >= 0; i--) { while (k >= t && (h[k - 1].x - h[k - 2].x) * (p[i].y - h[k - 2].y) - (h[k - 1].y - h[k - 2].y) * (p[i].x - h[k - 2].x) <= 0) k--; h[k++] = p[i]; }
    return k > 1 ? k - 1 : k;
}
static void emuGlowDraw(SDL_FPoint *p, int n, int c) {
    static const Uint8 GC[3][3] = {{255, 209, 102}, {255, 159, 67}, {94, 200, 255}};
    static SDL_FPoint h[1100], q[1100]; if (n < 2) return; if (n > 1024) n = 1024;
    int m = hullF(p, n, h); if (m < 2) return;
    float cx = 0, cy = 0; for (int i = 0; i < m; i++) { cx += h[i].x; cy += h[i].y; } cx /= m; cy /= m;
    if (c == 1) for (int i = 0; i < m; i++) { if (!OVBOK) { OVB[0] = OVB[1] = h[i]; OVBOK = 1; } OVB[0].x = fminf(OVB[0].x, h[i].x); OVB[0].y = fminf(OVB[0].y, h[i].y); OVB[1].x = fmaxf(OVB[1].x, h[i].x); OVB[1].y = fmaxf(OVB[1].y, h[i].y); }
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    for (int pass = 6; pass >= 0; pass--) {
        float e = 1.5f + pass * 1.5f; SDL_SetRenderDrawColor(ren, GC[c][0], GC[c][1], GC[c][2], (Uint8)(pass == 0 ? 255 : 170 / (pass + 1)));
        for (int i = 0; i < m; i++) { float dx = h[i].x - cx, dy = h[i].y - cy, d = sqrtf(dx * dx + dy * dy); if (d < 1e-3f) d = 1e-3f; q[i].x = h[i].x + dx / d * e; q[i].y = h[i].y + dy / d * e; }
        q[m] = q[0]; SDL_RenderDrawLinesF(ren, q, m + 1);
    }
}
static void glow3(void) {   /* render3d 바로 뒤 (그 카메라 그대로) */
    Obj *v[256]; int col[256], n = gfx_emu_glow(v, col, 256); static SDL_FPoint P[1100];
    for (int i = 0; i < n; i++) {
        Obj *o = v[i]; if (o->kind != OK_M3D || !o->m3) continue; M3 *m = o->m3; int np = 0;
        XF3 xf = {{o->scale[0], o->scale[1], m->sz}, {o->pos[0], o->pos[1], m->z}, cos(m->rot[0] * D2R), sin(m->rot[0] * D2R), cos(m->rot[1] * D2R), sin(m->rot[1] * D2R), cos(m->rot[2] * D2R), sin(m->rot[2] * D2R)};
        double W[3], Cm[3];
        if (m->model && m->model->nv) { int st = m->model->nv / 1000 + 1; for (int k = 0; k < m->model->nv && np < 1024; k += st) { xf3(&xf, m->model->v[k][0], m->model->v[k][1], m->model->v[k][2], W, Cm); if (w3s(W, &P[np].x, &P[np].y)) np++; } }
        else for (int k = 0; k < 8; k++) { xf3(&xf, k & 1 ? .5 : -.5, k & 2 ? .5 : -.5, k & 4 ? .5 : -.5, W, Cm); if (w3s(W, &P[np].x, &P[np].y)) np++; }
        emuGlowDraw(P, np, col[i]);
    }
}
/* 오버레이 도구 단추 (고른 것 옆 · 세로): 옮기기 · 크기 · 돌리기 · 피벗 (켜고 끔) · ModelList · 닫기 */
#define OVN 6
static void ovlRect(int i, float *x, float *y, float *s) {
    int pw, ph; pixSize(&pw, &ph); float k = (float)fmax(1, pw / 1280.0); *s = 28 * k;
    float bx = OVB[1].x + 12 * k, by = OVB[0].y; if (bx + *s > pw - 4) bx = OVB[0].x - 12 * k - *s; if (bx < 4) bx = 4;
    if (by + OVN * (*s + 3 * k) > ph - 4) by = ph - 4 - OVN * (*s + 3 * k); if (by < 4) by = 4;
    *x = bx; *y = by + i * (*s + 3 * k);
}
static void gtmIcon(int t, float x, float y, float s);
static void ovlDraw(void) {
    if (!EMU_OVL || !OVBOK) return;
    for (int i = 0; i < OVN; i++) {
        float x, y, s; ovlRect(i, &x, &y, &s); int on = i < 3 ? EMU_TOOL == i : i == 3 ? EMU_TOOL == 3 : 0;
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ren, on ? 74 : i == 5 ? 60 : 30, on ? 136 : 33, on ? 255 : 38, on ? 220 : 190); SDL_FRect b = {x, y, s, s}; SDL_RenderFillRectF(ren, &b);
        SDL_SetRenderDrawColor(ren, 255, 159, 67, 200); { SDL_FPoint e[5] = {{x, y}, {x + s, y}, {x + s, y + s}, {x, y + s}, {x, y}}; SDL_RenderDrawLinesF(ren, e, 5); }
        SDL_SetRenderDrawColor(ren, 255, 255, 255, 235);
        if (i < 4) gtmIcon(i, x, y, s);
        else if (i == 4) { float cx = x + s / 2, cy = y + s / 2, r = s * .28f; SDL_FPoint d[5] = {{cx, cy - r}, {cx + r, cy}, {cx, cy + r}, {cx - r, cy}, {cx, cy - r}}; SDL_RenderDrawLinesF(ren, d, 5); SDL_FRect c = {cx - 2, cy - 2, 4, 4}; SDL_RenderFillRectF(ren, &c); }   /* ◇ ModelList */
        else { float r = s * .25f, cx = x + s / 2, cy = y + s / 2; gzLine(cx - r, cy - r, cx + r, cy + r); gzLine(cx - r, cy + r, cx + r, cy - r); }
    }
}
static int ovlHit(double px, double py) { if (!EMU_OVL || !OVBOK) return -1; for (int i = 0; i < OVN; i++) { float x, y, s; ovlRect(i, &x, &y, &s); if (px >= x && px < x + s && py >= y && py < y + s) return i; } return -1; }
/* 편집 도구 메뉴 — 창 오른쪽 위 작은 단추 넷 (옮기기 · 크기 · 돌리기 · 피벗) · 누르면 도구가 바뀜 (W · R · E · T 와 같음) */
static const int GTM_ORD[4] = {0, 1, 2, 3};
static void gtmRect(int i, float *x, float *y, float *s) { int pw, ph; pixSize(&pw, &ph); float k = (float)fmax(1, unitPx() > 0 ? pw / 1280.0 : 1); *s = 30 * k; *x = pw - (4 - i) * (*s + 4 * k) - 6 * k; *y = 8 * k; }
static void gtmIcon(int t, float x, float y, float s) {
    float cx = x + s / 2, cy = y + s / 2, r = s * .3f;
    if (t == 0) { gzLine(cx - r, cy, cx + r, cy); gzLine(cx, cy - r, cx, cy + r); for (int d = 0; d < 4; d++) { float ux = d == 0 ? 1 : d == 1 ? -1 : 0, uy = d == 2 ? 1 : d == 3 ? -1 : 0; SDL_FPoint p[3] = {{cx + ux * r - uy * 4 - ux * 4, cy + uy * r + ux * 4 - uy * 4}, {cx + ux * (r + 1), cy + uy * (r + 1)}, {cx + ux * r + uy * 4 - ux * 4, cy + uy * r - ux * 4 - uy * 4}}; SDL_RenderDrawLinesF(ren, p, 3); } }
    else if (t == 1) { SDL_FPoint b[5] = {{cx - r, cy - r * .2f}, {cx + r * .2f, cy - r * .2f}, {cx + r * .2f, cy + r}, {cx - r, cy + r}, {cx - r, cy - r * .2f}}; SDL_RenderDrawLinesF(ren, b, 5); gzLine(cx, cy, cx + r, cy - r); SDL_FPoint h[3] = {{cx + r - 6, cy - r}, {cx + r, cy - r}, {cx + r, cy - r + 6}}; SDL_RenderDrawLinesF(ren, h, 3); }
    else if (t == 2) { SDL_FPoint p[22]; for (int i = 0; i < 22; i++) { double a = (40 + i * 13) * M_PI / 180; p[i].x = (float)(cx + r * cos(a)); p[i].y = (float)(cy - r * sin(a)); } SDL_RenderDrawLinesF(ren, p, 22); for (int i = 20; i < 22; i++) {} SDL_FPoint h[3] = {{p[21].x - 5, p[21].y - 3}, {p[21].x, p[21].y}, {p[21].x + 1, p[21].y - 6}}; SDL_RenderDrawLinesF(ren, h, 3); }
    else { gzPivotMark(cx, cy); }
}
static void gtmDraw(void) {
    for (int i = 0; i < 4; i++) {
        float x, y, s; gtmRect(i, &x, &y, &s); int on = EMU_TOOL == GTM_ORD[i];
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ren, on ? 74 : 30, on ? 136 : 33, on ? 255 : 38, on ? 210 : 170); SDL_FRect b = {x, y, s, s}; SDL_RenderFillRectF(ren, &b);
        SDL_SetRenderDrawColor(ren, 255, 255, 255, on ? 255 : 200); gtmIcon(GTM_ORD[i], x, y, s);
    }
}
static int gtmHit(double px, double py) { for (int i = 0; i < 4; i++) { float x, y, s; gtmRect(i, &x, &y, &s); if (px >= x && px < x + s && py >= y && py < y + s) return GTM_ORD[i]; } return -1; }
static void boxWire(DrawList *dl) {
    for (int i = 0; i < dl->n; i++) {
        Obj *o = dl->v[i]; if (o->kind != OK_M3D || !o->m3 || !o->m3->body || o->m3->body == 3) continue;   /* 묶음 (body 3) 은 부분만 그림 */
        M3 *m = o->m3; double c[3] = {o->pos[0] + m->boff[0], o->pos[1] + m->boff[1], m->z + m->boff[2]};
        if (m->btrig) SDL_SetRenderDrawColor(ren, 255, 214, 0, 255); else SDL_SetRenderDrawColor(ren, 77, 226, 120, 255);
        if (m->body == 4) {   /* 폴리곤 몸: 껍질 모서리 · 공 · 삼각형 (3000 개까지) */
            JPoly *P = m->poly; if (!P || P->key[9] != 1) continue;
            for (int k = 0; k < P->nh; k++) { JHull *H = &P->h[k]; for (int e = 0; e < H->ne; e++) wline(H->v[H->e[e][0]], H->v[H->e[e][1]]); }
            for (int k = 0; k < P->ns; k++) for (int ax = 0; ax < 3; ax++) for (int q = 0; q < 24; q++) {
                double a0 = q * 2 * M_PI / 24, a1 = (q + 1) * 2 * M_PI / 24, p0[3], p1[3]; int u = (ax + 1) % 3, v = (ax + 2) % 3;
                for (int z = 0; z < 3; z++) { p0[z] = P->s[k][z]; p1[z] = P->s[k][z]; }
                p0[u] += P->s[k][3] * cos(a0); p0[v] += P->s[k][3] * sin(a0); p1[u] += P->s[k][3] * cos(a1); p1[v] += P->s[k][3] * sin(a1); wline(p0, p1);
            }
            for (int k = 0; k < P->nt && k < 3000; k++) { wline(P->t[k], P->t[k] + 3); wline(P->t[k] + 3, P->t[k] + 6); wline(P->t[k] + 6, P->t[k]); }
            continue;
        }
        if (m->body == 1) {
            double h[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2}, P[8][3];
            for (int k = 0; k < 8; k++) { P[k][0] = c[0] + (k & 1 ? h[0] : -h[0]); P[k][1] = c[1] + (k & 2 ? h[1] : -h[1]); P[k][2] = c[2] + (k & 4 ? h[2] : -h[2]); }
            for (int k = 0; k < 8; k++) for (int b = 1; b < 8; b <<= 1) if (!(k & b)) wline(P[k], P[k | b]);
        } else {
            for (int ax = 0; ax < 3; ax++) for (int k = 0; k < 32; k++) {
                double a0 = k * 2 * M_PI / 32, a1 = (k + 1) * 2 * M_PI / 32, p0[3], p1[3];
                for (int q = 0; q < 3; q++) { p0[q] = c[q]; p1[q] = c[q]; }
                int u = (ax + 1) % 3, v = (ax + 2) % 3;
                p0[u] += m->brad * cos(a0); p0[v] += m->brad * sin(a0); p1[u] += m->brad * cos(a1); p1[v] += m->brad * sin(a1);
                wline(p0, p1);
            }
        }
    }
}
