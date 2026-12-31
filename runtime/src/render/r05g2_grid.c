/* render/r05g2_grid.c — 간접광: 격자 자리 잡기 · 프레임마다 조금씩 다시 재기
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#ifdef JB_WASM
#define GI_ROWS 2 /* 프레임마다 다시 재는 줄 수 (한 줄 = 점 64 개) */
#define GI_TURN 12 /* 장면이 멈춘 뒤 도는 바퀴 수 */
#define GI_BURST 1
#else
#define GI_ROWS 8
#define GI_TURN 24
#define GI_BURST 3 /* 처음 · 간격이 바뀌었을 때 한 번에 도는 바퀴 수 */
#endif

#define GI_ND ((GI_TD - 2) * (GI_TD - 2))

/* 한 바퀴의 광선 방향 · 칸의 방향마다 광선의 몫 (점마다 같음) */
static double GID[GI_RAYS][3];
static float GIWI[36][GI_RAYS], GIWD[GI_ND][GI_RAYS], GIWS[GI_ND]; /* GIWS = 이번 바퀴에 그 방향으로 간 광선의 양 */
static int GIleft, GIcur;
static unsigned GIturn;
static int *GIQ, nGIQ; /* 이번에 잴 칸 */
static float (*GIR)[36][3], (*GIRd)[GI_ND][2];
static unsigned char *GIRk;

static double giRnd(unsigned *s) {
    *s = *s * 1664525u + 1013904223u;
    return (*s >> 8) / 16777216.0;
}

static void giDirs(unsigned turn) { /* 고른 나선 방향을 바퀴마다 다른 회전으로 */
    unsigned s = turn * 2654435761u + 12345u;
    giRnd(&s);
    double u1 = giRnd(&s), u2 = giRnd(&s) * 2 * M_PI, u3 = giRnd(&s) * 2 * M_PI, a = sqrt(1 - u1), b = sqrt(u1),
           x = a * sin(u2), y = a * cos(u2), z = b * sin(u3), w = b * cos(u3);
    double M[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                      {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                      {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
    for (int i = 0; i < GI_RAYS; i++) {
        double c = 1 - (2 * i + 1.0) / GI_RAYS, r = sqrt(1 - c * c), f = i * 2.399963229728653,
               v[3] = {r * cos(f), c, r * sin(f)};
        for (int q = 0; q < 3; q++) GID[i][q] = dot3(M[q], v);
    }
    for (int j = 0; j < 36; j++) {
        float d[3], si = 0;
        giDec((j % 6 + 0.5f) / 6, (j / 6 + 0.5f) / 6, d);
        for (int i = 0; i < GI_RAYS; i++) {
            float k = (float)(d[0] * GID[i][0] + d[1] * GID[i][1] + d[2] * GID[i][2]);
            si += GIWI[j][i] = k > 0 ? k : 0;
        }
        for (int i = 0; i < GI_RAYS; i++) GIWI[j][i] /= si;
    }
    for (int j = 0; j < GI_ND; j++) {
        const int n = GI_TD - 2;
        float d[3], sd = 0;
        giDec((j % n + 0.5f) / n, (j / n + 0.5f) / n, d);
        for (int i = 0; i < GI_RAYS; i++) {
            float k = (float)(d[0] * GID[i][0] + d[1] * GID[i][1] + d[2] * GID[i][2]);
            sd += GIWD[j][i] = k > 0.9f ? powf(k, 90) : 0;
        }
        for (int i = 0; i < GI_RAYS; i++) GIWD[j][i] /= fmaxf(sd, 1e-6f);
        GIWS[j] = sd;
    }
}

static void giProbe(void *cx, int a, int b) {
    (void)cx;
    for (int i = a; i < b; i++) {
        int s = GIQ[i], l = s / GI_N, back = 0;
        const GiLv *L = &GIL[l];
        double p[3];
        float ra[GI_RAYS][3], di[GI_RAYS];
        for (int q = 0; q < 3; q++) p[q] = (GIC[s][q] + GI_OFF) * L->c;
        for (int k = 0; k < GI_RAYS; k++) {
            GiH H;
            float mx = 2.6f; /* 한 칸 대각선보다 멀면 거리는 상관없음 */
            if (!giRay(p, GID[k], l ? 400 : 200, 0, &H)) {
                for (int q = 0; q < 3; q++) ra[k][q] = (float)GI_A;
                di[k] = mx;
                continue;
            }
            float r = (float)(H.t / L->c);
            if (dot3(H.n, GID[k]) >= 0 || (H.o == -2 && H.t == 0)) { /* 물체의 안쪽 */
                back++;
                ra[k][0] = ra[k][1] = ra[k][2] = 0;
                di[k] = fminf(mx, r * 0.2f);
                continue;
            }
            di[k] = fminf(mx, r);
            double w[3], o[3];
            float tc[3], z[3] = {0, 0, 0};
            for (int q = 0; q < 3; q++) w[q] = p[q] + GID[k][q] * H.t;
            const float *al = tc, *em = z;
            if (H.o >= 0) {
                const GiP *P = &GIP[GIO[H.o].col + H.p];
                al = P->a;
                em = P->e;
            } else giTerCol(H.T, tc);
            giShade(w, H.n, al, em, o);
            for (int q = 0; q < 3; q++) ra[k][q] = (float)fmin(16, o[q]);
        }
        GIRk[i] = back * 4 <= GI_RAYS; /* 넷 중 하나 넘게 안쪽을 봄 = 물체 속의 점 */
        for (int j = 0; j < 36; j++) {
            float *o = GIR[i][j];
            o[0] = o[1] = o[2] = 0;
            for (int k = 0; k < GI_RAYS; k++)
                for (int q = 0; q < 3; q++) o[q] += GIWI[j][k] * ra[k][q];
        }
        for (int j = 0; j < GI_ND; j++) {
            float a1 = 0, a2 = 0;
            for (int k = 0; k < GI_RAYS; k++) {
                float v = GIWD[j][k] * di[k];
                a1 += v;
                a2 += v * di[k];
            }
            GIRd[i][j][0] = a1;
            GIRd[i][j][1] = a2;
        }
    }
}

/* 팔면체 칸의 둘레 = 이어지는 반대쪽 칸 */
static void giEdge(float *t, int T, size_t n) {
#define TX(x, y) (t + ((y) * GI_W + (x)) * 4)
    int e = T - 1;
    for (int i = 1; i < e; i++) {
        memcpy(TX(i, 0), TX(e - i, 1), n);
        memcpy(TX(i, e), TX(e - i, e - 1), n);
        memcpy(TX(0, i), TX(1, e - i), n);
        memcpy(TX(e, i), TX(e - 1, e - i), n);
    }
    memcpy(TX(0, 0), TX(e - 1, e - 1), n);
    memcpy(TX(e, 0), TX(1, e - 1), n);
    memcpy(TX(0, e), TX(e - 1, 1), n);
    memcpy(TX(e, e), TX(1, 1), n);
#undef TX
}

static void giRun(void) { /* GIQ 의 점들을 재서 그림에 섞음 */
    if (!nGIQ) return;
    jb_pfor(nGIQ, giProbe, NULL, 8);
    for (int i = 0; i < nGIQ; i++) {
        int s = GIQ[i];
        float k = 2.0f / (GIN[s] + 2), /* 나중에 잰 것이 더 많이 튄 빛을 앎 */
            *A = giTI(s), *D = giTD(s);
        if (GIN[s] < GI_TURN) GIN[s]++;
        for (int y = 0; y < GI_TI; y++)
            for (int x = 0; x < GI_TI; x++) A[(y * GI_W + x) * 4 + 3] = GIRk[i];
        for (int j = 0; j < 36; j++) {
            float *o = A + ((j / 6 + 1) * GI_W + j % 6 + 1) * 4;
            for (int q = 0; q < 3; q++) o[q] += (GIR[i][j][q] - o[q]) * k;
        }
        for (int j = 0; j < GI_ND; j++) {
            float *o = D + ((j / (GI_TD - 2) + 1) * GI_W + j % (GI_TD - 2) + 1) * 4;
            /* 그 방향으로 간 광선이 적으면 조금만 */
            float w = k >= 1 ? 1 : k * fminf(1, GIWS[j] * 2);
            if (GIWS[j] < 1e-5f && k >= 1) {
                o[0] = 2.6f;
                o[1] = 2.6f * 2.6f;
                continue;
            }
            for (int q = 0; q < 2; q++) o[q] += (GIRd[i][j][q] - o[q]) * w;
        }
        giEdge(A, GI_TI, 16);
        giEdge(D, GI_TD, 8);
        GIUP[s / GI_COL] = 1;
    }
    nGIQ = 0;
}

static int giPlace(void) { /* 간격과 자리 — 간격이 바뀌면 1 */
    static const int NN[3] = {GI_NX, GI_NY, GI_NZ};
    int re = 0, ter = 0;
    for (int t = 0; t < nTERS; t++) ter |= TERS[t] && TERS[t]->o && !TERS[t]->o->dead && !TERS[t]->o->off;
    double at[3] = {CAM3.at[0] - C3E[0], CAM3.at[1] - C3E[1], CAM3.at[2] - C3E[2]}, D = sqrt(dot3(at, at)),
           cap = fmax(1, fmin(8, D * 0.12)), c = cap;
    if (!ter && nGIO) {
        c = 0;
        for (int q = 0; q < 3; q++) c = fmax(c, (GIhi[q] - GIlo[q]) / (NN[q] - 2));
        c = fmax(0.1, fmin(cap, c));
    }
    c = pow(2, ceil(log2(c) * 4 - 1e-6) / 4);
    /* 조금 바뀌는 것으로는 다시 재지 않음 */
    if (!(GIL[0].c > 0) || c > GIL[0].c * 1.01 || c < GIL[0].c / 1.6) {
        GIL[0].c = c;
        GIL[1].c = c * 4;
        re = 1;
    }
    for (int l = 0; l < GI_LV; l++) {
        GiLv *L = &GIL[l];
        for (int q = 0; q < 3; q++) {
            double h = (NN[q] - 1) * L->c / 2, f = C3E[q] + C3F[q] * fmin(D, h * 0.6);
            if (!ter && nGIO) {
                double a = GIlo[q] - L->c * 0.6 + h, b = GIhi[q] + L->c * 0.6 - h;
                f = a >= b ? (a + b) / 2 : fmax(a, fmin(b, f));
            }
            double o = (f - h) / L->c - GI_OFF;
            if (re || fabs(o - L->o[q]) > 0.8) L->o[q] = (int)floor(o + 0.5);
        }
    }
    return re;
}

static double giStep(void) { return GIL[0].c; }

/* 셰이더 값 (자리는 그리는 자리 = 세계 − WO) */
static void giVals(void) {
    static const int NN[3] = {GI_NX, GI_NY, GI_NZ};
    for (int l = 0; l < GI_LV; l++) {
        for (int q = 0; q < 3; q++) {
            GIU[l * 8 + q] = (float)(GIL[l].o[q] + GI_OFF - WO[q] / GIL[l].c);
            GIU[l * 8 + 4 + q] = (float)giMod(GIL[l].o[q], NN[q]);
        }
        GIU[l * 8 + 3] = (float)(1 / GIL[l].c);
    }
    GIU[16] = (float)CAM3.amb;
    GIU[17] = (float)GI_A;
    GIU[18] = (float)fmin(1, OPX_GI);
    for (int q = 0; q < 3; q++) GIU[20 + q] = (float)CAM3.light[q];
    GIU[19] = giSSok ? 1.f : 0.f;
    for (int q = 0; q < 3; q++) {
        GIU[24 + q] = (float)(SSc[q] - WO[q]);
        GIU[28 + q] = (float)SSc[3 + q];
        GIU[32 + q] = (float)SSc[6 + q];
        GIU[36 + q] = (float)SSc[9 + q];
        GIU[40 + q] = SSs[q];
    }
}

/* 프레임마다 (물체를 그리기 전) */
static void giFrame(DrawList *dl) {
    if (MIRP) return; /* 거울 그림은 이번 프레임의 격자를 그대로 */
    GION = 0;
    if (!(OPX_GI > 0) || PIPDRAW || ENV_CAP) return;
    GION = 1;
    if (!GIA) {
        GIA = jb_alloc(sizeof(float) * 4 * GI_W * GI_H);
        memset(GIA, 0, sizeof(float) * 4 * GI_W * GI_H);
        GIC = jb_alloc(sizeof *GIC * GI_N * GI_LV);
        GIN = jb_alloc(sizeof *GIN * GI_N * GI_LV);
        GIQ = jb_alloc(sizeof *GIQ * GI_N * GI_LV);
        GIR = jb_alloc(sizeof *GIR * GI_N * GI_LV);
        GIRd = jb_alloc(sizeof *GIRd * GI_N * GI_LV);
        GIRk = jb_alloc(GI_N * GI_LV);
        memset(GIN, 0, sizeof *GIN * GI_N * GI_LV);
        memset(GIC, 0, sizeof *GIC * GI_N * GI_LV);
    }
    static unsigned long long so, sl;
    GI_A = pow(fmax(0, CAM3.amb), 2.2);
    unsigned long long a = giSig(dl), b = giLightSig();
    static int none = 1, quiet = 99; /* quiet = 바뀌지 않은 그림 수 */
    if (a != so || none) giScene(dl);
    if (a != so || b != sl || none) {
        giSSn = 0;
        GIleft = GI_TURN * GI_RT;
        /* 바뀐 뒤에는 새로 잰 것을 더 크게 섞음 — 계속 바뀌는 동안은 덜 섞어 얼룩 · 깜박임을 줄임 */
        int cap = quiet > 20 ? 3 : 12;
        for (int s = 0; s < GI_N * GI_LV; s++)
            if (GIN[s] > cap) GIN[s] = cap;
        quiet = 0;
    } else quiet++;
    so = a;
    sl = b;
    int re = giPlace() || none;
    none = 0;
    if (re) memset(GIN, 0, sizeof *GIN * GI_N * GI_LV);
    /* 새로 들어온 자리 */
    nGIQ = 0;
    static const int NN[3] = {GI_NX, GI_NY, GI_NZ};
    for (int l = 0; l < GI_LV; l++)
        for (int y = 0; y < NN[1]; y++)
            for (int z = 0; z < NN[2]; z++)
                for (int x = 0; x < NN[0]; x++) {
                    int c[3] = {GIL[l].o[0] + x, GIL[l].o[1] + y, GIL[l].o[2] + z}, s = giSlot(l, c[0], c[1], c[2]);
                    if (GIN[s] && !memcmp(GIC[s], c, sizeof c)) continue;
                    memcpy(GIC[s], c, sizeof c);
                    GIN[s] = 0;
                    GIQ[nGIQ++] = s;
                }
    if (!nGIQ && GIleft <= 0) return;
    static unsigned dt;
    double t0 = perf_now();
    giTrees();
    if (nGIQ) {
        if (GIleft < GI_TURN * GI_RT / 2) GIleft = GI_TURN * GI_RT / 2;
        int n = nGIQ, big = n > GI_N;
        for (int k = 0; k < (big ? GI_BURST : 1); k++) {
            giDirs(++GIturn);
            nGIQ = n;
            giRun();
        }
        dt = GIturn;
    }
    if (dt != GIturn || !GIturn) {
        giDirs(GIturn);
        dt = GIturn;
    }
    for (int k = 0; k < GI_ROWS && GIleft > 0; k++, GIleft--) {
        for (int i = 0; i < GI_COL; i++) GIQ[nGIQ++] = GIcur * GI_COL + i;
        if (++GIcur < GI_RT) continue;
        GIcur = 0;
        giRun();
        giDirs(++GIturn);
        dt = GIturn;
    }
    giRun();
    if (getenv("JDH_GIT"))
        fprintf(stderr, "[gi] %.2f ms obj %d c %.2f left %d o %d %d %d\n", perf_now() - t0, nGIO, GIL[0].c, GIleft,
                GIL[0].o[0], GIL[0].o[1], GIL[0].o[2]);
    jdh__redraw();
}
#ifndef JB_WASM
static GLuint giSS(void) { return giSSok ? PXT[PXT_GI] : 0; }
#endif
