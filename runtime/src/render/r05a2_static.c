/* r05a2_static.c — 붙박이 격자 (sgFrame) · 누름
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 먼 나무 그림 (impostor) = GPU 에 한 번 올린 판 (네모 하나) + 오브젝트마다 자리 · 크기 · 방향 · 아틀라스 칸만
 *   붙박이 모델 (md 1) 과 같은 길 → 같은 그림 (아틀라스) 끼리 인스턴스로 한 번에 그림 · 빛 = 예전 impDraw 와 같은 값
 *     (하늘빛 자리로 맞춤) · 반투명 · 빛 오브젝트 · 기본 그리기는 예전 길 · JDH_NOIMPGPU=1 끔 */
static Model3 IMPQ;

static int impGpu(const Imp *I, const double *P, double hw, double ht, double yb, double ex, double ez, double u0,
                  double u1, double li) {
    /* 열 = 판의 x (오른쪽) · y (위) · z (눈 쪽) */
    double M[9] = {ez, 0, -ex, 0, 1, 0, ex, 0, ez}, S[3] = {hw, ht, 1}, B[3] = {P[0], yb, P[2]};
    float uv[4] = {(float)u0, (float)(u1 - u0), 0.005f, 0.99f};
    double ls = CAM3.amb + (1 - CAM3.amb) * fmax(0, ex * CAM3.light[0] + ez * CAM3.light[2]);
    return impGpuM(I, M, S, B, uv, ls, li);
}

static int impGpuM(const Imp *I, const double *M, const double *S, const double *B, const float *uv, double ls,
                   double li) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOIMPGPU") != NULL;
    if (off || !rtOK() || OLVX || OJE_RMODE) return 0;
    if (!IMPQ.nv) { /* 판: x −1 ~ 1 · y 0 ~ 1 · +Z 를 바라봄 (앞면 반시계) */
        static double V[4][3] = {{-1, 0, 0}, {1, 0, 0}, {1, 1, 0}, {-1, 1, 0}};
        static int T[2][3] = {{0, 1, 2}, {0, 2, 3}};
        static float UV[2][6] = {{0, 1, 1, 1, 1, 0}, {0, 1, 1, 0, 0, 0}};
        static Part3 PT;
        PT.ntri = 2;
        PT.t = T;
        PT.uv = UV;
        IMPQ.nv = 4;
        IMPQ.v = V;
        IMPQ.np = 1;
        IMPQ.p = &PT;
        IMPQ.rad = 1.5;
        IMPQ.own = 1;
    }
    /* 판 버퍼는 프레임에 한 번만 찾음 */
    static MCe *eq;
    static long eqF = -1;
    if (eqF != TER_FRAME || !eq || eq->md != &IMPQ) {
        eq = mcGet(&IMPQ);
        eqF = TER_FRAME;
    }
    MCe *e = eq;
    if (!e || !e->n[0] || !e->buf[0]) return 0;
    if (nRIT >= capRIT) {
        capRIT = capRIT ? capRIT * 2 : 256;
        RIT = jb_realloc(RIT, sizeof(RItem) * capRIT);
    }
    /* 디더 섞기 (LOD · 칸 바뀜) 도 GPU 에서 */
    RItem *R = &RIT[nRIT++];
    memset(R, 0, sizeof *R);
    R->buf = e->buf[0];
    R->n = e->n[0];
    R->t = I->tex[0];
    R->md = 1;
    R->cut = 1;
    R->df = T3_DF / 16.0f;
    for (int q = 0; q < 9; q++) R->M[q] = (float)M[q];
    for (int q = 0; q < 3; q++) {
        R->S[q] = (float)S[q];
        R->P[q] = WOF(B[q], q);
    }
    /* 셰이더가 판 법선 (눈 쪽) 으로 셈하는 빛 → 하늘빛 자리로 예전 값에 맞춤 */
    double want = fmin(1.3, li);
    R->sky = (float)(ls > 0.01 ? want / ls : want);
    R->col[0] = R->col[1] = R->col[2] = 1;
    R->col[3] = 1;
    for (int q = 0; q < 4; q++) R->uv[q] = uv[q];
    double cx[3] = {B[0] + M[3] * S[1] / 2, B[1] + M[4] * S[1] / 2, B[2] + M[5] * S[1] / 2},
           d[3] = {cx[0] - C3E[0], cx[1] - C3E[1], cx[2] - C3E[2]}, rr = fmax(S[0], S[1]), zf = dot3(d, C3F) + rr;
    if (zf > RZMAX) RZMAX = zf;
    {
        double dn = sqrt(dot3(d, d)) - rr;
        if (dn < RZMIN) RZMIN = dn;
    }
    return 1;
}

/* 이번 프레임에 모은 먼 나무 (그림마다) → RItem uMd 4 하나씩 (인스턴스 값은 IMPI 에 이어 붙임 · glDrawRet 이 한 번 올림) */
static float *IMPI;
static int nIMPI, capIMPI;

static void impFlushGpu(void) {
    nIMPI = 0;
    for (int k = 0; k < nIMP; k++) {
        Imp *I = &IMPS[k];
        if (!I->nib) continue;
        if (!IMPQ.nv) {
            static double V[4][3] = {{-1, 0, 0}, {1, 0, 0}, {1, 1, 0}, {-1, 1, 0}};
            static int T[2][3] = {{0, 1, 2}, {0, 2, 3}};
            static float UV[2][6] = {{0, 1, 1, 1, 1, 0}, {0, 1, 1, 0, 0, 0}};
            static Part3 PT;
            PT.ntri = 2;
            PT.t = T;
            PT.uv = UV;
            IMPQ.nv = 4;
            IMPQ.v = V;
            IMPQ.np = 1;
            IMPQ.p = &PT;
            IMPQ.rad = 1.5;
            IMPQ.own = 1;
        }
        MCe *e = mcGet(&IMPQ);
        if (!e || !e->n[0] || !e->buf[0]) {
            I->nib = 0;
            continue;
        }
        if (capIMPI < (nIMPI + I->nib) * 6) {
            capIMPI = (nIMPI + I->nib) * 6 * 2 + 4096;
            IMPI = jb_realloc(IMPI, sizeof(float) * capIMPI);
        }
        memcpy(IMPI + (size_t)nIMPI * 6, I->ib, sizeof(float) * 6 * I->nib);
        if (nRIT >= capRIT) {
            capRIT = capRIT ? capRIT * 2 : 256;
            RIT = jb_realloc(RIT, sizeof(RItem) * capRIT);
        }
        RItem *R = &RIT[nRIT++];
        memset(R, 0, sizeof *R);
        R->buf = e->buf[0];
        R->n = e->n[0];
        R->t = I->tex[0];
        R->md = 4;
        R->cut = 1;
        R->col[0] = R->col[1] = R->col[2] = R->col[3] = 1;
        R->io = nIMPI;
        R->ni = I->nib;
        R->im[0] = (float)I->rs;
        R->im[1] = (float)I->cy;
        R->im[2] = IMP_G;
        nIMPI += I->nib;
        I->nib = 0;
    }
}

/* 붙박이 모델: 누른 자리의 가장 앞 앞면 삼각형 (render3dIn 과 같은 셈) */
static int rhoPick(double px, double py, const Hit3 *best, Hit3 *out) {
    int got = 0;
    static double(*W)[3], (*Cm)[3];
    static int cap;
    for (int i = 0; i < nRHO; i++) {
        Obj *o = RHO[i].o;
        const Model3 *md = RHO[i].md;
        M3 *m = o->m3;
        if (!m) continue;
        {
            SkAnim *A = SKA(m);
            if (A && md == A->md->sk->bind) md = gfx_sk_model(A, 1);
            else if (m->model != md) continue;
        }
        if (md->nv > cap) {
            cap = md->nv + 256;
            W = jb_realloc(W, sizeof(double) * 3 * cap);
            Cm = jb_realloc(Cm, sizeof(double) * 3 * cap);
        }
        double s[3] = {o->scale[0], o->scale[1], m->sz}, P_[3] = {o->pos[0], o->pos[1], m->z}, Mm[9];
        rtXf(m, Mm);
        for (int k = 0; k < md->nv; k++) {
            double x = md->v[k][0] * s[0], y = md->v[k][1] * s[1], z = md->v[k][2] * s[2];
            for (int a = 0; a < 3; a++) W[k][a] = Mm[a] * x + Mm[3 + a] * y + Mm[6 + a] * z + P_[a];
            double dd[3] = {W[k][0] - C3E[0], W[k][1] - C3E[1], W[k][2] - C3E[2]};
            Cm[k][0] = dot3(dd, C3R);
            Cm[k][1] = dot3(dd, C3U);
            Cm[k][2] = dot3(dd, C3F);
        }
        int mirror = (s[0] < 0) ^ (s[1] < 0) ^ (s[2] < 0);
        for (int pi = 0; pi < md->np; pi++) {
            const Part3 *pt = &md->p[pi];
            Obj *fo = m->vf ? (pi < m->nvf ? m->vf[pi] : NULL) : pi < m->nf ? faceObj(m, pi) : NULL;
            if (fo && (fo->off || fo->alpha == 0)) continue;
            for (int ti = 0; ti < pt->ntri; ti++) {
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
                if (dot3(nn, toE) <= 0) continue;
                if (!(Cm[ia][2] > NEAR3 && Cm[ib][2] > NEAR3 && Cm[ic][2] > NEAR3)) continue;
                int ix[3] = {ia, ib, ic};
                float X[3], Y[3];
                for (int q = 0; q < 3; q++) {
                    X[q] = (float)(C3W / 2 + C3f * Cm[ix[q]][0] / Cm[ix[q]][2]);
                    Y[q] = (float)(C3H / 2 - C3f * Cm[ix[q]][1] / Cm[ix[q]][2]);
                }
                double d1 = (px - X[1]) * (Y[0] - Y[1]) - (X[0] - X[1]) * (py - Y[1]),
                       d2 = (px - X[2]) * (Y[1] - Y[2]) - (X[1] - X[2]) * (py - Y[2]),
                       d3 = (px - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (py - Y[0]);
                if ((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0)) continue;
                float depth = (float)((Cm[ia][2] + Cm[ib][2] + Cm[ic][2]) / 3),
                      ymax = (float)fmax(W[ia][1], fmax(W[ib][1], W[ic][1]));
                int lay = 0;
                if (nG3) {
                    int n = 0;
                    for (int k = 0; k < nG3; k++)
                        if (ymax > G3[k] + 1e-4 * (1 + fabs(G3[k]))) n++;
                    lay = 3 * n;
                }
                const Hit3 *bb = got ? out : best;
                if (!bb || lay > bb->lay || (lay == bb->lay && depth < bb->depth)) {
                    out->face = fo;
                    out->model = o;
                    memcpy(out->x, X, sizeof X);
                    memcpy(out->y, Y, sizeof Y);
                    out->depth = depth;
                    out->ymax = ymax;
                    out->lay = lay;
                    got = 1;
                }
            }
        }
    }
    return got;
}

static double CT_MS[3];
static long CT_N[4]; /* JDH_R3_STATS: 물체 고르기 · 먼 나무 그림 · 모델 (ms · 개수 · 모델 삼각형) */
/* JDH_R3_STATS: 지형 삼각형 · 그린 물체 · 건너뛴 물체 */
static long R3_TERT, R3_OBJ, R3_OBJD;
static double R3_MS[3]; /* R3_MS = 지형 · 정렬 · GL 보내기 ms */
/* 붙박이 물체 격자: 움직이지 않는 모델 (심은 나무 · 바위 · 선로 마디 …) 을 48 m 칸에 묶고, 칸의 둘레 구가 시야 밖 ·
 *   그리기 범위 밖이면 칸 전체를 건너뜀
 *   매 프레임 수만 개를 하나씩 시야 검사하던 것 → 칸 수백 개 · 움직인 물체는 격자에서 빼고 하나씩 (목록 · 차례가
 *     바뀌면 다시 만듦) · JDH_NOGRID=1 이면 끔 */
#define SG_CS 48.0

/* hid = 지형에 가림 (he = 그때 눈) */
typedef struct {
    int a, n;
    double c[3], r, lo[3], hi[3];
    int hid;
    double he[3];
    long hf;
    unsigned long hk;
    int chid;
    double che[3];
    long chf;
    double rm;
    long recF;
    int rc, rbad, ok;
    float *cf;
} SGc; /* cf = 칸째 그림 나무 값 (물체마다 6 · 8 프레임마다 다시 읽음) */

/* rm = 물체 반지름 최대 · recF/rc/rbad/ok = 먼 칸 그림 나무 기억 (아래 sgImpCell) */ /* chid = 동굴 안에서 볼 때 바위에 가림 */

static Obj **SGo;
static double (*SGp)[4];
static unsigned char *SGin, *SGdyn, *SGskip;
static int *SGix, SGn, SGcap, nSGC, SGbad;
static SGc *SGC;
static long SGbuilds;
static int *SGcell;
static const Imp **SGimp;
static const Model3 **SGmod;
static int SGcellCap;

/* 붙박이 물체의 GPU 그리기 항목 기억: 텍스쳐 없는 모델 (선로 · 기둥 같은 상자) 은 rtModel 이 만든 항목을 물체마다 기억해 두고
 *   8 프레임 중 7 은 그대로 붙임 (면 찾기 · 색 풀기 · 회전 행렬 · 버퍼 찾기를 건너뜀) · 8 번째에 다시 만듦 · GPU
 *     버퍼가 바뀌면 (RT_BGEN) 바로 다시 · JDH_NORICACHE=1 = 끔 */
/* 물체 → 칸 · 기억한 그림 · 모델 */
typedef struct {
    RItem *r;
    int n, cap;
    const Model3 *md;
    long f;
    unsigned long bg;
} SGRi;

static SGRi *SGri;
static int SGriCap;

static int sgElig(const Obj *o) {
    if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->ter || o->gas || o->soft || SKA(o->m3)) return 0;
    const Model3 *md = o->m3->model;
    return !md->cave && md->nv >= 8;
}

static void sgBuild(DrawList *dl) {
    int n = dl->n;
    SGbuilds++;
    static Obj **pd;
    static unsigned char *pdy;
    static int pdn; /* 앞 격자에서 움직였던 물체는 계속 따로 */
    double lo[2] = {1e300, 1e300}, hi[2] = {-1e300, -1e300};
    int ne = 0;
    for (int i = 0; i < n; i++) {
        Obj *o = dl->v[i];
        SGo[i] = o;
        SGin[i] = 0;
        if (!(i < pdn && pd[i] == o)) SGdyn[i] = 0; /* 같은 자리의 같은 물체면 움직임 표시를 이어감 */
        if (!sgElig(o) || SGdyn[i]) continue;
        M3 *m = o->m3;
        Model3 *md = m->model;
        if (md->rad <= 0) {
            double r = 1e-9;
            for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k])));
            md->rad = r;
        }
        SGp[i][0] = o->pos[0];
        SGp[i][1] = o->pos[1];
        SGp[i][2] = m->z;
        SGp[i][3] = md->rad * fmax(fabs(o->scale[0]), fmax(fabs(o->scale[1]), fabs(m->sz)));
        SGin[i] = 1;
        ne++;
        lo[0] = fmin(lo[0], SGp[i][0]);
        hi[0] = fmax(hi[0], SGp[i][0]);
        lo[1] = fmin(lo[1], SGp[i][2]);
        hi[1] = fmax(hi[1], SGp[i][2]);
    }
    nSGC = 0;
    SGbad = 0;
    if (ne < 256) {
        for (int i = 0; i < n; i++) SGin[i] = 0;
        return;
    }
    int gx = (int)((hi[0] - lo[0]) / SG_CS) + 1, gz = (int)((hi[1] - lo[1]) / SG_CS) + 1;
    if ((long)gx * gz > 1 << 20) {
        for (int i = 0; i < n; i++) SGin[i] = 0;
        return;
    }
    int NC = gx * gz;
    static int *cnt, *cell;
    static int capC;
    if (capC < NC + 1) {
        capC = NC + 1;
        cnt = jb_realloc(cnt, sizeof(int) * capC);
    }
    memset(cnt, 0, sizeof(int) * (NC + 1));
    cell = jb_realloc(cell, sizeof(int) * (n + 1));
    for (int i = 0; i < n; i++)
        if (SGin[i]) {
            int cx = (int)((SGp[i][0] - lo[0]) / SG_CS), cz = (int)((SGp[i][2] - lo[1]) / SG_CS);
            cell[i] = cz * gx + cx;
            cnt[cell[i] + 1]++;
        }
    for (int c = 0; c < NC; c++) cnt[c + 1] += cnt[c];
    static int *fill;
    static int capF;
    if (capF < NC) {
        capF = NC;
        fill = jb_realloc(fill, sizeof(int) * capF);
    }
    memcpy(fill, cnt, sizeof(int) * NC);
    for (int i = 0; i < n; i++)
        if (SGin[i]) SGix[fill[cell[i]]++] = i;
    for (int c = 0; c < nSGC; c++) {
        free(SGC[c].cf);
        SGC[c].cf = NULL;
    }
    for (int k = 0; k < SGriCap; k++)
        SGri[k].n = 0; /* 목록이 바뀜 = 번호가 바뀜 → 기억한 항목 버림 (메모리는 다시 씀) */
    SGC = jb_realloc(SGC, sizeof(SGc) * NC);
    for (int c = 0; c < NC; c++) {
        int a = cnt[c], b = cnt[c + 1];
        if (a == b) continue;
        SGc *C = &SGC[nSGC++];
        C->a = a;
        C->n = b - a;
        double l[3] = {1e300, 1e300, 1e300}, h[3] = {-1e300, -1e300, -1e300}, rm = 0;
        for (int k = a; k < b; k++) {
            int i = SGix[k];
            for (int q = 0; q < 3; q++) {
                l[q] = fmin(l[q], SGp[i][q]);
                h[q] = fmax(h[q], SGp[i][q]);
            }
            rm = fmax(rm, SGp[i][3]);
        }
        for (int q = 0; q < 3; q++) {
            C->lo[q] = l[q] - rm;
            C->hi[q] = h[q] + rm;
        }
        C->hid = 0;
        C->hf = -1000;
        C->rm = rm;
        C->recF = -10;
        C->rc = 0;
        C->rbad = 0;
        C->ok = 0;
        C->cf = NULL;
        if (SGcellCap < n) {
            SGcellCap = n + 1024;
            SGcell = jb_realloc(SGcell, sizeof(int) * SGcellCap);
            SGimp = jb_realloc(SGimp, sizeof *SGimp * SGcellCap);
            SGmod = jb_realloc(SGmod, sizeof *SGmod * SGcellCap);
        }
        for (int k = a; k < b; k++) SGcell[SGix[k]] = nSGC - 1;
        for (int q = 0; q < 3; q++) C->c[q] = (l[q] + h[q]) / 2;
        C->r =
            0.5 * sqrt((h[0] - l[0]) * (h[0] - l[0]) + (h[1] - l[1]) * (h[1] - l[1]) + (h[2] - l[2]) * (h[2] - l[2])) +
            rm;
    }
    if (pdn < n) pd = jb_realloc(pd, sizeof *pd * (n + 1024));
    pdn = n;
    memcpy(pd, SGo, sizeof *pd * n);
    (void)pdy;
    if (getenv("JDH_R3_STATS") && SGbuilds % 50 == 1)
        fprintf(stderr, "[grid] build %ld · cells %d · in %d\n", SGbuilds, nSGC, ne);
}

/* 칸이 지형 (언덕 · 산등성이) 뒤에 숨었는지: 칸 상자 윗면 (물체 반지름만큼 높임) 의 모서리 4 · 변 가운데 4 · 가운데 1
 *   이 모두 가려야 숨음 (보수적)
 *   눈이 0.5 m + 거리의 0.5 % 넘게 움직이면 다시 봄 · 숨은 칸은 8 프레임마다 다시 확인 · JDH_NOTEROCC=1 이면 끔 */
static int sgHidden(SGc *C, double dist, double R) {
    if (dist < R * 1.2 + 4) return 0;
    double mv = sqrt((C3E[0] - C->he[0]) * (C3E[0] - C->he[0]) + (C3E[1] - C->he[1]) * (C3E[1] - C->he[1]) +
                     (C3E[2] - C->he[2]) * (C3E[2] - C->he[2]));
    /* 눈이 그대로고 지형 (높이 · 수) 이 그대로면 결과도 그대로 — 예전엔 4 / 8 프레임마다 광선 9 개를 다시 쏨 · 이제
     * 32 프레임마다 (안전) · JDH_OCCOLD=1 = 예전 */
    extern unsigned long TER_SHAPE_GEN;
    static int old = -1;
    if (old < 0) old = getenv("JDH_OCCOLD") != NULL;
    unsigned long key = TER_SHAPE_GEN * 64 + (unsigned long)nTERS;
    if (TER_FRAME - C->hf < (old ? (C->hid ? 8 : 4) : 32) && mv < 0.5 + 0.005 * dist && (old || C->hk == key))
        return C->hid;
    /* 칸마다 다른 때에 (한 프레임에 몰리지 않게) */
    memcpy(C->he, C3E, sizeof C->he);
    C->hf = TER_FRAME - (old ? 0 : (long)((C - SGC) & 15));
    C->hk = key;
    double y = C->hi[1];
    for (int k = 0; k < 9; k++) {
        double fx = k % 3 * 0.5, fz = k / 3 * 0.5,
               p[3] = {C->lo[0] + (C->hi[0] - C->lo[0]) * fx, y, C->lo[2] + (C->hi[2] - C->lo[2]) * fz}, any = 0;
        for (int t = 0; t < nTERS && !any; t++) {
            Terra *T = TERS[t];
            if (!T->o || T->o->dead || T->o->off) continue;
            if (ter_occluded(T, C3E, p)) any = 1;
        }
        if (!any) {
            C->hid = 0;
            return 0;
        }
    }
    C->hid = 1;
    return 1;
}

/* 먼 칸 그림 나무 기억: 칸 전체가 그림 나무 (GPU 묶음) 로만 그려질 만큼 멀면 물체를 하나씩 보지 않고 칸째 넘김
 *   기록: 칸이 시야 안에 다 들어오고 멀 때 한 프레임은 평소대로 그리며 물체마다 그림 · 모델을 기억 (모두 GPU 묶음으로
 *     갔을 때만 씀)
 *   재생: 멀고 (가장 큰 물체도 그림 단계 문턱 아래) 시야에 걸치면 칸의 물체마다 자리 · 배율 · 회전만 읽어 바로 묶음에
 *     넣음 (모델 · 투명도 · 기울임이 바뀌었으면 그 칸은 평소대로)
 *   하나씩 하던 시야 · 크기 검사는 칸째 — 화면 밖 나무 몇 그루가 GPU 로 더 갈 수 있음 · JDH_NOIMPCELL=1 = 끔 */
static long IMPC_N; /* 이번 프레임 칸째 넘긴 나무 수 (R3_STATS) */

static int sgImpCell(SGc *C, DrawList *dl, const double *d, const double *cc, double R, double frNW, double frNH) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOIMPCELL") != NULL;
    if (off || !GLON || !impOcta() || !impBatchOn() || OJE_RMODE || CAVE_CAM) return 0;
    /* 가장 가까운 물체도 그림 단계에 머무를 거리 */
    double IPX = IMP_PX * LODK, zmin = cc[2] - R;
    if (zmin <= NEAR3 + 1 || C->rm * C3f / zmin >= IPX * 1.05) return 0;
    /* setExRender 2 배 거리에 걸친 칸은 하나씩 */
    double dist = sqrt(dot3(d, d));
    if (OJE_EXR > 0 && dist + R >= 2 * OJE_EXR) return 0;
    /* 새로 기록 = 기억한 값은 다시 만듦 */
    if (C->recF == TER_FRAME - 1 && !C->ok) {
        C->ok = C->rc == C->n && !C->rbad;
        if (C->ok) {
            free(C->cf);
            C->cf = NULL;
        }
    }
    /* 7 프레임은 기억한 값 그대로 (물체를 읽지 않음) · 8 번째에 물체를 다시 읽어 확인 — 붙박이 나무의 배율 · 회전 ·
     * 투명도 바뀜은 늦어도 7 프레임 뒤 */
    if (C->ok && C->cf && ((TER_FRAME + (C - SGC)) & 7)) {
        const float *f = C->cf;
        for (int k = C->a; k < C->a + C->n; k++, f += 6) {
            int i = SGix[k];
            SGskip[i] = 1;
            if (f[3] < 0) continue;
            Imp *J = (Imp *)SGimp[i];
            if (J->nib >= J->cib) {
                J->cib = J->cib ? J->cib * 2 : 1024;
                J->ib = jb_realloc(J->ib, sizeof(float) * 6 * J->cib);
            }
            memcpy(J->ib + (size_t)J->nib * 6, f, sizeof(float) * 6);
            J->nib++;
        }
        double zf = cc[2] + R;
        if (zf > RZMAX) RZMAX = zf;
        if (dist - R < RZMIN) RZMIN = dist - R;
        LODC += 4L * C->n;
        R3_OBJ += C->n;
        IMPC_N += C->n;
        return 1;
    }
    if (C->ok) {
        if (!C->cf) C->cf = jb_alloc(sizeof(float) * 6 * (size_t)C->n);
        int e = C->a + C->n, k = C->a; /* 한 번에: 확인하며 넣고 · 바뀐 물체가 있으면 넣은 것을 되돌림 */
        for (; k < e; k++) {
            int i = SGix[k];
            if (k + 6 < e) __builtin_prefetch(dl->v[SGix[k + 6]]);
            const Obj *o = dl->v[i];
            const M3 *m = o->m3;
            if (!m || m->model != SGmod[i] || o->soft || (o->alpha > 0 && o->alpha < 255) || m->rot[0] != 0 ||
                m->rot[2] != 0)
                break;
            float *f = C->cf + (size_t)(k - C->a) * 6;
            if (o->alpha == 0) {
                f[3] = -1;
                continue;
            }
            double P[3] = {o->pos[0], o->pos[1], m->z};
            impPush((Imp *)SGimp[i], P, fmax(fabs(o->scale[0]), fabs(m->sz)), fabs(o->scale[1]), m->rot[1] * D2R);
            Imp *J = (Imp *)SGimp[i];
            memcpy(f, J->ib + (size_t)(J->nib - 1) * 6, sizeof(float) * 6);
        }
        if (k < e) {
            for (int q = C->a; q < k; q++) {
                int i = SGix[q];
                if (dl->v[i]->alpha != 0) ((Imp *)SGimp[i])->nib--;
            }
            C->ok = 0;
            free(C->cf);
            C->cf = NULL;
        }
        if (C->ok) {
            for (k = C->a; k < e; k++) SGskip[SGix[k]] = 1;
            double zf = cc[2] + R;
            if (zf > RZMAX) RZMAX = zf;
            if (dist - R < RZMIN) RZMIN = dist - R;
            LODC += 4L * C->n;
            R3_OBJ += C->n;
            IMPC_N += C->n;
            return 1;
        }
    }
    /* 다 들어와야 기록 (하나씩 시야 밖이면 빠져 수가 모자람) */
    int in = cc[2] > NEAR3 + R + 1;
    for (int k = 0; k < 4 && in; k++)
        if (frPlane(k, cc) < R * (k < 2 ? frNW : frNH)) in = 0;
    if (in && C->recF != TER_FRAME) {
        C->recF = TER_FRAME;
        C->rc = 0;
        C->rbad = 0;
    }
    return 0;
}

/* 물체 하나가 GPU 묶음으로 감 (기록 중인 칸이면 셈) */
static void sgImpRec(int i, const Imp *imp, const Obj *o, const double *P) {
    if (!SGcell || i >= SGcellCap || !SGin || !SGin[i] || SGdyn[i]) return;
    SGc *C = &SGC[SGcell[i]];
    if (C->recF != TER_FRAME) return;
    SGimp[i] = imp;
    SGmod[i] = o->m3->model;
    C->rc++;
    if (nCAVES && cave_in(P[0], P[1], P[2])) C->rbad = 1;
}

/* 이 프레임에 건너뛸 물체 표시 · 0 = 격자 안 씀 */
static int NOCC_ = -1; /* JDH_NOCAVECELL = 붙박이 물체 동굴 가림 결과 재사용 끔 */
/* 붙박이 물체의 동굴 가림 결과 · 그때 눈 위치 · 프레임 */
static float (*SGce)[3];
static long *SGcf;
static unsigned char *SGcb;

/* 해 그림자: 화면 밖 물체 (둘레 구 P · R) 의 그림자가 화면에 닿을 수 있는지 — 빛이 가는 쪽으로 구를 밀며 시야 안인지 봄 */
static int shReachView(const double *P, double R, double frNW, double frNH) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOSHOFF") != NULL;
    if (!off && LSn && lsNear(P, R)) return 1;
    if (off || !OPX_SHADOW || MIRP) return 0;
    double T[3] = {-CAM3.light[0], -CAM3.light[1], -CAM3.light[2]}, ll = sqrt(dot3(T, T));
    if (ll < 1e-6 || T[1] > -0.05 * ll) return 0;
    for (int q = 0; q < 3; q++) T[q] /= ll;
    const double rad = shRad();
    /* 눈 아래 rad 까지 떨어지는 길이 */
    double h = P[1] + R - (C3E[1] - rad), tmax = fmin(2 * rad, h / -T[1]);
    if (tmax <= 0) return 0;
    int ns = 2 + (int)fmin(14, tmax / fmax(R, 1));
    double st = tmax / ns, rr = R + st * 0.5 + 0.5;
    for (int k = 1; k <= ns; k++) {
        double t = st * k, d[3];
        for (int q = 0; q < 3; q++) d[q] = P[q] + T[q] * t - C3E[q];
        double cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)};
        if (cc[2] < NEAR3 - rr || cc[2] > rad * 1.6 + rr) continue;
        int out = 0;
        for (int j = 0; j < 4 && !out; j++)
            if (frPlane(j, cc) < -rr * (j < 2 ? frNW : frNH)) out = 1;
        if (!out) return 1;
    }
    return 0;
}

static int SGforce;

void rd_grid_dirty(void) { SGforce = 1; }

static int sgFrame(DrawList *dl, double frNW, double frNH) {
    /* 원점이 옮겨짐 → 기억한 자리 값 버림 */
    {
        static unsigned wg;
        if (wg != WO_GEN) {
            wg = WO_GEN;
            for (int c = 0; c < nSGC; c++) {
                free(SGC[c].cf);
                SGC[c].cf = NULL;
            }
            for (int k = 0; k < SGriCap; k++) SGri[k].n = 0;
        }
    }
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOGRID") != NULL;
    if (off) return 0;
    int n = dl->n, rebuild = n != SGn || SGforce;
    static unsigned sgG;
    SGforce = 0;
    /* 목록이 그대로 (dl->gen) 면 비교 생략 */
    if (!(dl->gen && dl->gen == sgG))
        for (int i = 0; i < n && !rebuild; i++)
            if (dl->v[i] != SGo[i]) rebuild = 1;
    sgG = dl->gen;
    /* 목록이 그대로면 격자 안 물체만 (자리 목록) · 3D 기록은 기억한 주소로 · 앞의 것을 미리 읽어 둠 — 나무 2 만
     * 그루의 자리 확인이 매 프레임 1 ms 가까이 들던 것 */
    static int *SGmi;
    static M3 **SGmm;
    static int nSGm, capSGm;
    static unsigned sgMG;
    static int stg = -1;
    static unsigned sgPh;
    if (stg < 0) stg = getenv("JDH_NOGRIDSTAGGER") == NULL;
    sgPh++;
    /* 지난 프레임에 숨은 칸의 물체는 8 프레임에 한 번씩 나눠 봄 (보이는 칸은 매 프레임) — 처음 움직인 붙박이 물체가
     * 보이지 않던 칸에서 늦어도 7 프레임 뒤 격자를 떠남 */
    if (!rebuild && dl->gen && dl->gen == sgMG) {
        for (int q = 0; q < nSGm; q++) {
            if (q + 24 < nSGm) {
                int j = SGmi[q + 24];
                if (!stg || !SGskip[j] || ((unsigned)(q + 24) & 7) == (sgPh & 7)) {
                    __builtin_prefetch(&dl->v[j]->pos[0]);
                    __builtin_prefetch(&SGmm[q + 24]->z);
                }
            }
            int i = SGmi[q];
            if (stg && SGskip[i] && ((unsigned)q & 7) != (sgPh & 7)) continue;
            const Obj *o = dl->v[i];
            const double *p = SGp[i];
            if (o->pos[0] != p[0] || o->pos[1] != p[1] || SGmm[q]->z != p[2]) {
                SGdyn[i] = 1;
                rebuild = 1;
            }
        }
    } else if (!rebuild)
        for (int i = 0; i < n; i++)
            if (SGin[i]) {
                Obj *o = dl->v[i];
                const double *p = SGp[i];
                if (o->pos[0] != p[0] || o->pos[1] != p[1] || o->m3->z != p[2] || !sgElig(o)) {
                    SGdyn[i] = 1;
                    rebuild = 1;
                }
            }
    if (rebuild) {
        if (SGcap < n) {
            SGcap = n + 1024;
            SGo = jb_realloc(SGo, sizeof *SGo * SGcap);
            SGp = jb_realloc(SGp, sizeof *SGp * SGcap);
            SGin = jb_realloc(SGin, SGcap);
            SGdyn = jb_realloc(SGdyn, SGcap);
            SGskip = jb_realloc(SGskip, SGcap);
            SGce = jb_realloc(SGce, sizeof *SGce * SGcap);
            SGcf = jb_realloc(SGcf, sizeof *SGcf * SGcap);
            SGcb = jb_realloc(SGcb, SGcap);
            SGix = jb_realloc(SGix, sizeof(int) * SGcap);
        }
        if (n > SGn) memset(SGdyn + SGn, 0, n - SGn);
        for (int k = 0; k < n; k++) SGcf[k] = -(1L << 29);
        SGn = n;
        sgBuild(dl);
    }
    if (rebuild || sgMG != dl->gen) {
        if (capSGm < n + 1) {
            capSGm = n + 1024;
            SGmi = jb_realloc(SGmi, sizeof(int) * capSGm);
            SGmm = jb_realloc(SGmm, sizeof(M3 *) * capSGm);
        }
        nSGm = 0;
        for (int i = 0; i < n; i++)
            if (SGin[i]) {
                SGmi[nSGm] = i;
                SGmm[nSGm++] = dl->v[i]->m3;
            }
        sgMG = dl->gen;
    }
    if (!nSGC) return 0;
    static int occOn = -1;
    if (occOn < 0) occOn = getenv("JDH_NOTEROCC") == NULL;
    memset(SGskip, 0, n);
    int occOK =
        occOn && nTERS && !CAVE_CAM; /* 동굴 · 터널 안 (눈이 땅 밑) 이면 끔 — 입구 밖이 다 가린 것으로 보이므로 */
    for (int t = 0; t < nTERS && occOK; t++) {
        Terra *T = TERS[t];
        double hy;
        if (T->o && !T->o->dead && !T->o->off && ter_at(T, C3E[0], C3E[2], &hy, NULL) && C3E[1] < hy + 0.05) occOK = 0;
    }
    for (int c = 0; c < nSGC; c++) {
        const SGc *C = &SGC[c];
        double d[3] = {C->c[0] - C3E[0], C->c[1] - C3E[1], C->c[2] - C3E[2]}, R = C->r;
        double cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)};
        int out = cc[2] < NEAR3 - R;
        for (int k = 0; k < 4 && !out; k++)
            if (frPlane(k, cc) < -R * (k < 2 ? frNW : frNH)) out = 1;
        if (!out && OJE_EXR > 0 && sqrt(dot3(d, d)) - R > 2 * OJE_EXR) out = 1;
        if (!out && OJE_RMODE && OJE_RDIST > 0 && sqrt(dot3(d, d)) - R > OJE_RDIST) out = 1;
        {
            int fo = out;
            if (!out && occOK) out = sgHidden((SGc *)C, sqrt(dot3(d, d)), R);
            /* 시야 밖이지만 그림자가 화면에 닿는 칸 — 물체 단위로 다시 봄 (그림자만 그림) */
            if (fo && shReachView(C->c, R, frNW, frNH)) out = 0;
        }
        if (out) {
            for (int k = C->a; k < C->a + C->n; k++) SGskip[SGix[k]] = 1;
            continue;
        }
        sgImpCell((SGc *)C, dl, d, cc, R, frNW, frNH);
    }
    return 1;
}
#ifdef JB_WASM
static double RT_FLR[8]; /* wasm: 그리기 밖 시간 나눔 없음 (JDH_FRAMELOG 는 네이티브) */
#endif
/* 지난 프레임이 화면 주기 (모니터 주사율) 를 25 % 넘기면 다음 30 프레임은 지형 그림 올리기 · 풀 만들기 몫을 1/4 로
   (밀린 일은 여유가 생긴 프레임에 · 한 번 놓친 프레임 뒤에 또 몰아서 하다 연달아 놓치던 것) · JDH_NOPRESS=1 끔 */
static int FR_PRESS;

int rd_frame_press(void) { return FR_PRESS > 0; } /* 뒤 굽기가 몫을 줄일 때 (terra.c bkRun) */

static void frPressure(void) {
    static double last, per = 1000.0 / 60;
    static int off = -1, chk;
    if (off < 0) off = getenv("JDH_NOPRESS") != NULL;
    if (off) {
        FR_PRESS = 0;
        return;
    }
#ifndef JB_WASM
    if (win && (chk++ % 240) == 0) {
        SDL_DisplayMode dm;
        if (SDL_GetWindowDisplayMode(win, &dm) == 0 && dm.refresh_rate > 0) per = 1000.0 / dm.refresh_rate;
    }
#else
    (void)chk;
#endif
    double now = perf_now(), dt = last ? now - last : 0;
    last = now;
    if (dt > per * 1.25 && dt < 1000) FR_PRESS = 30;
    else if (FR_PRESS) FR_PRESS--;
    /* 지난 프레임이 주기를 조금이라도 넘겼으면 이번과 다음 프레임은 텍스쳐를 올리지 않음 — 기록에서 늦은 프레임
     * 대부분 (900/1217) 이 올림과 겹침 · JDH_NOLATESKIP=1 = 끔 */
    /* 늘 늦는 PC (느린 GPU · HTML) 는 건너뛰지 않음 — 안 그러면 지형이 영영 안 올라감 */
    {
        static int ls = -1;
        static double lr;
        if (ls < 0) ls = getenv("JDH_LATESKIP") == NULL; /* 기본 끔 · JDH_LATESKIP=1 = 켬 */
        int late = dt > per * 1.08 && dt < 1000;
        lr = lr * 0.97 + (late ? 0.03 : 0);
        if (!ls && late && lr < 0.3) FR_LATE = 2;
        else if (FR_LATE) FR_LATE--;
    }
}

/* 동굴 가림 광선 (일꾼 스레드) — 물체 자리 · 모델 반지름 (LOD 고르기 전 모델) · 결과를 SGcb · SGcf · SGce 에 */
static void cbRun(void *x, int a, int b) {
    struct {
        DrawList *dl;
        int *L;
    } *X = x;

    for (int q = a; q < b; q++) {
        int i = X->L[q];
        const Obj *o = X->dl->v[i];
        const M3 *m = o->m3;
        const Model3 *md = m->model;
        double P[3] = {o->pos[0], o->pos[1], m->z}, r = md->rad > 0 ? md->rad : 0,
               top[3] = {P[0], P[1] + r * fabs(o->scale[1]), P[2]};
        int hid = cave_blocked(C3E, P) && cave_blocked(C3E, top);
        SGcb[i] = (unsigned char)hid;
        SGcf[i] = TER_FRAME - (i & 3);
        SGce[i][0] = (float)C3E[0];
        SGce[i][1] = (float)C3E[1];
        SGce[i][2] = (float)C3E[2];
    }
}
