/* render/r06a_batch.c — 3D 장면: 화면 밖 고르기 · 꼭짓점 채우기
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* MBBon · MBB · MBBe = r02a_list.c (r03 의 거울 그림 가위에서도 씀) */
/* 올림 몫 = 프레임 시간에 비례 (느린 PC 는 한 프레임에 더 올림 · 384 KB 고정이면 3 fps 에서 2048 조각 하나에 1 분) */
static void terStgFrame(void) {
    static double last;
    double now = perf_now(), dt = last > 0 ? now - last : 16;
    last = now;
    if (dt > 250) dt = 250;
    /* 느린 PC 판단은 평균 프레임으로 (한 번 멈춘 프레임 뒤에 몫이 수 MB 로 불어 또 멈추던 것) */
    static double ema = 16;
    ema += (dt - ema) * 0.05;
    static int oldT = -1;
    if (oldT < 0) oldT = getenv("JDH_STGDT") != NULL;
    double dk = oldT ? dt : fmin(dt, ema);
    long base = FR_LATE ? 0 : FR_PRESS ? TER_STG_MAX / 4 : TER_STG_MAX, byT = dk > 16 ? (long)(dk * (24 << 10)) : 0;
    static int old = -1;
    if (old < 0) old = getenv("JDH_OLDSTG") != NULL;
    if (old) byT = 0;
    TER_STG = base > byT ? base : byT;
    if (TER_STG > (12L << 20)) TER_STG = 12L << 20;
    TER_STGB = old ? 0 : (2L << 20) + byT;
}

/* opx.setShadow: 화면 밖 물체도 그림자 지도 범위 (빛 방향으로 본 원기둥) 안이면 그림자만 드리우게 붙박이 항목으로
 * (sho = 1 · 본 그림에서는 빠짐) · JDH_NOSHOFF=1 끔 */
static int R3_SHO;
static int R3_SHOD = -1;

/* 기본 그리기: 화면 밖이지만 그림자가 화면에 닿는 물체 (swShBuild 가 빛 깊이 지도에만 그림) */
typedef struct {
    const Model3 *md;
    XF3 xf;
} SwOff;

static SwOff *SWOFF;
static int nSWOFF, capSWOFF;

static int swShOff(Obj *o, const Model3 *md, M3 *m, const double *s, const double *P_, double R, double frNW,
                   double frNH) {
    if (!OPX_SHADOW || GLON || MIRP || (o->alpha >= 0 && o->alpha < 255) || o->kind != OK_M3D) return 0;
    if (!shReachView(P_, R, frNW, frNH)) return 0;
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}, ll = sqrt(dot3(L, L));
    if (ll < 1e-6) return 0;
    for (int q = 0; q < 3; q++) L[q] /= ll;
    static double rad = -1;
    if (rad < 0) {
        const char *e = getenv("JDH_SHR");
        rad = e ? atof(e) : 90;
        if (rad < 2) rad = 2;
    }
    double c[3], d[3];
    for (int q = 0; q < 3; q++) {
        c[q] = C3E[q] + C3F[q] * rad * 0.7;
        d[q] = P_[q] - c[q];
    }
    double a = dot3(d, L), p2 = dot3(d, d) - a * a;
    if (p2 > (rad + R) * (rad + R) || a < -R) return 0;
    if (nSWOFF == capSWOFF) {
        capSWOFF = capSWOFF ? capSWOFF * 2 : 64;
        SWOFF = jb_realloc(SWOFF, sizeof *SWOFF * (size_t)capSWOFF);
    }
    SwOff *w = &SWOFF[nSWOFF++];
    w->md = md->lod && md->lod != md ? md->lod : md;
    XF3 xf = {{s[0], s[1], s[2]},   {P_[0], P_[1], P_[2]}, cos(m->rot[0] * D2R), sin(m->rot[0] * D2R),
              cos(m->rot[1] * D2R), sin(m->rot[1] * D2R),  cos(m->rot[2] * D2R), sin(m->rot[2] * D2R)};
    w->xf = xf;
    return 1;
}

static int shCastOff(Obj *o, const Model3 *md, M3 *m, const double *s, const double *P_, double R, int nLO, double frNW,
                     double frNH) {
    if ((!OPX_SHADOW && !LSn) || !GLON || MIRP || !rtOK() || (o->alpha >= 0 && o->alpha < 255)) return 0;
    if (!shReachView(P_, R, frNW, frNH)) return 0;
    if (!(LSn && lsNear(P_, R))) {
        double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}, ll = sqrt(dot3(L, L));
        if (ll < 1e-6) return 0;
        for (int q = 0; q < 3; q++) L[q] /= ll;
        const double rad = shRad();
        double c[3], d[3];
        for (int q = 0; q < 3; q++) {
            c[q] = C3E[q] + C3F[q] * rad * 0.7;
            d[q] = P_[q] - c[q];
        }
        /* 원기둥 밖 · 그림자 범위보다 빛 반대쪽 */
        double a = dot3(d, L), p2 = dot3(d, d) - a * a;
        if (p2 > (rad + R) * (rad + R) || a < -R) return 0;
    }
    int r0 = nRIT, z0 = nRHO;
    double zmax = RZMAX, zmin = RZMIN;
    int nm = RT_NM;
    const Model3 *mm = md->lod && md->lod != md ? md->lod : md;
    signed char df = T3_DF;
    T3_DF = 0;
    int ok = rtModel(o, mm, m, s, P_, nLO, 0);
    T3_DF = df;
    if (!ok) {
        nRIT = r0;
        nRHO = z0;
        RZMAX = zmax;
        RZMIN = zmin;
        RT_NM = nm;
        return 0;
    }
    for (int q = r0; q < nRIT; q++) RIT[q].sho = 1;
    nRHO = z0;
    RZMAX = zmax;
    RZMIN = zmin;
    RT_NM = nm;
    return 1;
}

/* ---- 큰 모델 (동굴 · 액체 표면 · 세밀한 도형) 의 삼각형을 여러 코어로: ① 갈래 (버림 · 통째로 화면 안 · 나머지) ②
 *   통째로 안쪽인 것만 한꺼번에 채움
   ·  자르기 · 안개 · 잘게 나누기가 필요한 나머지는 예전 길 (render3dIn 의 고리) 로 · 그림은 같음 · JDH_NOTRIPAR=1 =
     끔 ---- */
typedef struct {
    const XF3 *xf;
    const double *s;
    double (*W)[3], (*C)[3];
    const Model3 *md;
} VxCx;

static void vxRun(void *cx, int a, int b) { /* 꼭짓점: 크기 → Z → X → Y → 자리 → 카메라 */
    const VxCx *Q = cx;
    const XF3 *f = Q->xf;
    const double *s = Q->s;
    double R[9];
    for (int c = 0; c < 3; c++) {
        double x = c == 0 ? s[0] : 0, y = c == 1 ? s[1] : 0, z = c == 2 ? s[2] : 0, t;
        t = x * f->cz - y * f->sz;
        y = x * f->sz + y * f->cz;
        x = t;
        t = y * f->cx - z * f->sx;
        z = y * f->sx + z * f->cx;
        y = t;
        t = x * f->cy + z * f->sy;
        z = -x * f->sy + z * f->cy;
        x = t;
        R[c] = x;
        R[3 + c] = y;
        R[6 + c] = z;
    }
    double P[3] = {f->P[0], f->P[1], f->P[2]}, E[3] = {C3E[0], C3E[1], C3E[2]}, Rr[3], U[3], F[3];
    memcpy(Rr, C3R, sizeof Rr);
    memcpy(U, C3U, sizeof U);
    memcpy(F, C3F, sizeof F);
    for (int k = a; k < b; k++) {
        const double *v = Q->md->v[k];
        double *w = Q->W[k], *c = Q->C[k], x = R[0] * v[0] + R[1] * v[1] + R[2] * v[2] + P[0],
               y = R[3] * v[0] + R[4] * v[1] + R[5] * v[2] + P[1], z = R[6] * v[0] + R[7] * v[1] + R[8] * v[2] + P[2];
        w[0] = x;
        w[1] = y;
        w[2] = z;
        x -= E[0];
        y -= E[1];
        z -= E[2];
        c[0] = x * Rr[0] + y * Rr[1] + z * Rr[2];
        c[1] = x * U[0] + y * U[1] + z * U[2];
        c[2] = x * F[0] + y * F[1] + z * F[2];
    }
}

/* 모델의 둘레 구 (rad) 와 상자 (bbl ~ bbh) — 물처럼 프레임마다 바뀌는 큰 모델이 있어 여러 코어로 한 번에 */
typedef struct {
    const Model3 *md;
    double r2, l[3], h[3];
    int lk;
} BndCx;

static void m3bndRun(void *cx, int a, int b) {
    BndCx *Q = cx;
    double(*v)[3] = Q->md->v, r2 = 0, l[3] = {1e300, 1e300, 1e300}, h[3] = {-1e300, -1e300, -1e300};
    for (int k = a; k < b; k++) {
        double d = v[k][0] * v[k][0] + v[k][1] * v[k][1] + v[k][2] * v[k][2];
        r2 = d > r2 ? d : r2;
        for (int q = 0; q < 3; q++) {
            double x = v[k][q];
            l[q] = x < l[q] ? x : l[q];
            h[q] = x > h[q] ? x : h[q];
        }
    }
    while (__atomic_exchange_n(&Q->lk, 1, __ATOMIC_ACQUIRE)) {}
    if (r2 > Q->r2) Q->r2 = r2;
    for (int q = 0; q < 3; q++) {
        if (l[q] < Q->l[q]) Q->l[q] = l[q];
        if (h[q] > Q->h[q]) Q->h[q] = h[q];
    }
    __atomic_store_n(&Q->lk, 0, __ATOMIC_RELEASE);
}

static void m3bound(Model3 *md) {
    if (md->nv <= 0) {
        md->rad = 1e-9;
        return;
    }
    BndCx Q = {md, 0, {1e300, 1e300, 1e300}, {-1e300, -1e300, -1e300}, 0};
    jb_pfor(md->nv, m3bndRun, &Q, 4000);
    if (md->rad <= 0) md->rad = fmax(1e-9, sqrt(Q.r2));
    memcpy(md->bbl, Q.l, sizeof Q.l);
    memcpy(md->bbh, Q.h, sizeof Q.h);
    md->bbN = md->nv;
    md->bbV = (const void *)md->v;
}

/* 층 번호 매기기 (render3d 의 「층」 설명) — 삼각형마다 상관없어 여러 코어로 */
typedef struct {
    const int *rank;
    int n;
} LayCx;

static int T3_GLS; /* 사실적 유리 삼각형이 하나라도 있음 (rtLayers 가 모두 훑지 않게) */

static int layAbove(float y, int n) {
    int c = 0;
    for (int k = 0; k < n; k++)
        if (y > G3[k] + 1e-4 * (1 + fabs(G3[k]))) c++;
    return c;
}

static void layTri(void *cx, int a, int b) {
    const LayCx *X = cx;
    int gls = 0;
    for (int i = a; i < b; i++) {
        Tri3 *T = &T3B[i];
        T->rl = 0;
        gls |= T->rt == 1 && T->sg >= 0;
        if (T->lay == -2) {
            if (!X->n) T->gd = 0;
            T->lay = 0x30000000; /* 기체 층 = 맨 나중 */
        } else if (!X->n) {
            T->gd = 0;
            T->lay = T->lay == -3 ? -1 : 0;
        }
        /* GL: 깊이 버퍼가 픽셀마다 가림 — 층으로 나누면 물가가 삼각형 모양 (톱니) 이 됨 · 바닥은 조금 뒤로 밀어
         * (polygon offset) 위에 놓인 것이 이김 */
        else if (GLON) {
            T->gd = T->lay >= 0;
            T->lay = 0;
        } else {
            T->gd = 0;
            if (T->lay >= 0) T->lay = 3 * X->rank[T->lay] + 1;
            else { /* 지형 삼각형 = 아래 바닥들 다음 · 물체 전 */
                int n = layAbove(T->ymax, X->n);
                T->lay = T->lay == -3 ? 3 * n - 1 : 3 * n;
            }
        }
    }
    if (gls) __atomic_store_n(&T3_GLS, 1, __ATOMIC_RELAXED);
}

static void layHit(void *cx, int a, int b) { /* 누르기도 같은 층 */
    const LayCx *X = cx;
    for (int i = a; i < b; i++) {
        Hit3 *T = &H3[i];
        if (!X->n) T->lay = T->lay == -3 ? -1 : 0;
        else if (T->lay >= 0) T->lay = 3 * X->rank[T->lay] + 1;
        else {
            int n = layAbove(T->ymax, X->n);
            T->lay = T->lay == -3 ? 3 * n - 1 : 3 * n;
        }
    }
}

typedef struct {
    Obj *o, *fo;
    const M3 *m;
    const Model3 *md;
    const Part3 *pt;
    double (*W)[3], (*C)[3];
    const XF3 *xf;
    const double *s;
    int mirror, r, g, b, al, smP, useF, nLO, ovis;
    const float (*NRM)[9];
    SDL_Texture *tex[4];
    const double *uvm;
    const float *opl, *sky;
    const unsigned long long *svm;
    Obj **LO;
    double skyO, pc[3], gk, gc[3];
    unsigned char em;
    unsigned char *cls;
    const int *L;
    Tri3 *T;
    Hit3 *H;
    int seq;
    /* 물체 · 부분의 값 (넣을 때의 T3_*) */
    double fl;
    float sg, ior;
    int ground, ro, now; /* now = 모델을 여러 물체가 돌려 씀 (뼈대) → 미루지 않음 */
    signed char df;
    unsigned char fr, a0, bc[3];
} TfCx;

/* 라이브러리를 부르지 않는 최소 · 최대 · 내림 (삼각형마다 수십 번) */
static inline double dmn_(double a, double b) { return a < b ? a : b; }

static inline double dmx_(double a, double b) { return a > b ? a : b; }

static inline double dfl_(double x) {
    if (!(x > -1e9 && x < 1e9)) return floor(x);
    int t = (int)x;
    return t > x ? t - 1 : t;
}

static void tfClass(void *cx, int a, int b) { /* 0 = 안 보임 · 1 = 빠른 길 · 2 = 예전 길 */
    const TfCx *Q = cx;
    double hw = C3W / 2 * 1.02, hh = C3H / 2 * 1.02, R2 = OJE_EXR > 0 ? OJE_EXR * OJE_EXR : 1e300;
    int direct = GLON;
#ifndef JB_WASM
    direct |= dbOn() && Q->al == 255;
#endif
    for (int ti = a; ti < b; ti++) {
        const int *t = Q->pt->t[ti];
        int ia = t[0], ib = t[1], ic = t[2];
        if (Q->mirror) {
            int q = ib;
            ib = ic;
            ic = q;
        }
        const double *A = Q->C[ia], *B = Q->C[ib], *C = Q->C[ic];
        const double *wa = Q->W[ia], *wb = Q->W[ib], *wc = Q->W[ic];
        double f1[3] = {wb[0] - wa[0], wb[1] - wa[1], wb[2] - wa[2]},
               f2[3] = {wc[0] - wa[0], wc[1] - wa[1], wc[2] - wa[2]},
               te[3] = {C3E[0] - wa[0], C3E[1] - wa[1], C3E[2] - wa[2]}, n[3];
        cross3(f1, f2, n);
        if (dot3(n, te) <= 0 || triOut(A, B, C)) {
            Q->cls[ti] = 0;
            continue;
        }
        const double *cc[3] = {A, B, C};
        int ok = 1;
        for (int k = 0; k < 3 && ok; k++) {
            const double *c = cc[k];
            double z = c[2], x = c[0] * C3f, y = c[1] * C3f;
            ok = z >= NEAR3 && x + z * hw >= 0 && -x + z * hw >= 0 && y + z * hh >= 0 && -y + z * hh >= 0 &&
                 dot3(c, c) < R2;
        }
        if (ok && !direct) {
            CV P[3];
            for (int k = 0; k < 3; k++) memcpy(P[k].c, cc[k], sizeof P[k].c);
            int tx = Q->tex[0] != NULL;
            ok = edgeNeed(&P[0], &P[1], tx) <= 1 && edgeNeed(&P[1], &P[2], tx) <= 1 && edgeNeed(&P[2], &P[0], tx) <= 1;
        }
        Q->cls[ti] = ok ? 1 : 2;
    }
}

static void tfLit(const TfCx *Q, const double *w, const double *n, double *lc) { /* 빛 오브젝트 (oje.setObjLight) */
    for (int L = 0; L < Q->nLO; L++) {
        Obj *lo = Q->LO[L];
        if (lo == Q->o) continue;
        double d[3] = {lo->pos[0] - w[0], lo->pos[1] - w[1], lo->m3->z - w[2]}, dd = dot3(d, d), dl = sqrt(dd),
               f = dl < 1e-9 ? 1 : dmx_(0, dot3(n, d) / dl);
        f *= lo->m3->lightK / (1 + dd / 16);
        for (int q = 0; q < 3; q++) lc[q] += f * lo->m3->lightC[q];
    }
}

static void tfFill(void *cx, int a, int b) {
    const TfCx *Q = cx;
    const Model3 *md = Q->md;
    const Part3 *pt = Q->pt;
    const double *s = Q->s;
    const XF3 *f = Q->xf;
    float ovis[OPX_MAX];
    const double hx = C3W / 2, hy = C3H / 2;
    double fl_ = Q->fl;
    int wsh = md->wat && WATSH, dmax = md->wat && md->name && (!strcmp(md->name, "sea") || !strcmp(md->name, "lake"));
    double is[3];
    for (int q = 0; q < 3; q++) is[q] = 1 / (fabs(s[q]) > 1e-12 ? s[q] : 1e-12);
    for (int k = a; k < b; k++) {
        int ti = Q->L[k];
        const int *t = pt->t[ti];
        int ix[3] = {t[0], t[1], t[2]};
        if (Q->mirror) {
            int q = ix[1];
            ix[1] = ix[2];
            ix[2] = q;
        }
        static const int KN[3] = {0, 1, 2}, KM[3] = {0, 2, 1};
        const int *kk = Q->mirror ? KM : KN;
        const double *w[3] = {Q->W[ix[0]], Q->W[ix[1]], Q->W[ix[2]]}, *c[3] = {Q->C[ix[0]], Q->C[ix[1]], Q->C[ix[2]]};
        double e1[3] = {w[1][0] - w[0][0], w[1][1] - w[0][1], w[1][2] - w[0][2]},
               e2[3] = {w[2][0] - w[0][0], w[2][1] - w[0][1], w[2][2] - w[0][2]}, nn[3];
        cross3(e1, e2, nn);
        norm3(nn);
        int al = Q->al;
        if (wsh && al < 255) {
            double v[3] = {C3E[0] - (w[0][0] + w[1][0] + w[2][0]) / 3, C3E[1] - (w[0][1] + w[1][1] + w[2][1]) / 3,
                           C3E[2] - (w[0][2] + w[1][2] + w[2][2]) / 3};
            norm3(v);
            double fr = watFres(fabs(dot3(nn, v)), md->wf0 > 0 ? md->wf0 : 0.02),
                   fo = pt->fm ? dmx_(pt->fm[ti][0], dmx_(pt->fm[ti][1], pt->fm[ti][2])) : 0;
            fr = fr + (1 - fr) * 0.5 * fo;
            al = (int)(al + (255 - al) * fr);
        }
        SDL_Color col[3];
        if (Q->smP) {
            float fN[9];
            if (Q->useF) {
                const double *p0 = md->v[t[0]], *p1 = md->v[t[1]], *p2 = md->v[t[2]];
                double g1[3], g2[3], c3[3];
                for (int q = 0; q < 3; q++) {
                    g1[q] = p1[q] - p0[q];
                    g2[q] = p2[q] - p0[q];
                }
                cross3(g1, g2, c3);
                norm3(c3);
                for (int q = 0; q < 9; q++) fN[q] = (float)c3[q % 3];
            }
            for (int q = 0; q < 3; q++) {
                const float *N = Q->useF ? fN + kk[q] * 3 : Q->NRM[ti] + kk[q] * 3;
                double x = N[0] * is[0], y = N[1] * is[1], z = N[2] * is[2], h;
                h = x * f->cz - y * f->sz;
                y = x * f->sz + y * f->cz;
                x = h;
                h = y * f->cx - z * f->sx;
                z = y * f->sx + z * f->cx;
                y = h;
                h = x * f->cy + z * f->sy;
                z = -x * f->sy + z * f->cy;
                x = h;
                double vn[3] = {x, y, z};
                norm3(vn);
                if (dot3(vn, nn) < 0) {
                    vn[0] = -vn[0];
                    vn[1] = -vn[1];
                    vn[2] = -vn[2];
                }
                double li = (CAM3.amb + (1 - CAM3.amb) * dmx_(0, dot3(vn, CAM3.light))) *
                            (Q->sky ? dmx_(0.04, Q->sky[t[kk[q]]]) : Q->skyO),
                       l3[3] = {li, li, li};
                if (Q->nLO) tfLit(Q, w[q], vn, l3);
                if (Q->opl)
                    for (int j = 0; j < 3; j++) l3[j] += Q->opl[ix[q] * 3 + j];
                else if (nOLV) {
                    if (Q->svm)
                        for (int L = 0; L < nOLV; L++) ovis[L] = opxVb(Q->svm, ix[q], L, w[q]);
                    opxAdd(w[q], vn, Q->ovis ? ovis : NULL, l3);
                }
                if (wsh) watShade(md, w[q], vn, Q->r, Q->g, Q->b, li, pt->fm ? pt->fm[ti][kk[q]] : 0, l3);
                if (fl_ > 0)
                    for (int j = 0; j < 3; j++) l3[j] = l3[j] * (1 - fl_) + fl_;
                double G = 255 * Q->gk, cr = Q->r * l3[0] + G * Q->gc[0], cg = Q->g * l3[1] + G * Q->gc[1],
                       cb = Q->b * l3[2] + G * Q->gc[2];
                col[q].r = (Uint8)(cr < 255 ? cr : 255);
                col[q].g = (Uint8)(cg < 255 ? cg : 255);
                col[q].b = (Uint8)(cb < 255 ? cb : 255);
                col[q].a = (Uint8)al;
            }
        } else {
            double lit = CAM3.amb + (1 - CAM3.amb) * dmx_(0, dot3(nn, CAM3.light));
            lit *= Q->sky ? dmx_(0.04, (Q->sky[t[0]] + Q->sky[t[1]] + Q->sky[t[2]]) / 3) : Q->skyO;
            double lc[3] = {lit, lit, lit};
            if (Q->nLO) tfLit(Q, Q->pc, nn, lc);
            if (Q->opl)
                for (int j = 0; j < 3; j++)
                    lc[j] += (Q->opl[t[0] * 3 + j] + Q->opl[t[1] * 3 + j] + Q->opl[t[2] * 3 + j]) / 3;
            else if (nOLV) {
                if (Q->svm)
                    for (int L = 0; L < nOLV; L++)
                        ovis[L] = (opxVb(Q->svm, t[0], L, Q->W[t[0]]) + opxVb(Q->svm, t[1], L, Q->W[t[1]]) +
                                   opxVb(Q->svm, t[2], L, Q->W[t[2]])) /
                                  3;
                opxAdd(Q->pc, nn, Q->ovis ? ovis : NULL, lc);
            }
            if (fl_ > 0)
                for (int j = 0; j < 3; j++) lc[j] = lc[j] * (1 - fl_) + fl_;
            double G = 255 * Q->gk, cr = Q->r * lc[0] + G * Q->gc[0], cg = Q->g * lc[1] + G * Q->gc[1],
                   cb = Q->b * lc[2] + G * Q->gc[2];
            col[0].r = (Uint8)(cr < 255 ? cr : 255);
            col[0].g = (Uint8)(cg < 255 ? cg : 255);
            col[0].b = (Uint8)(cb < 255 ? cb : 255);
            col[0].a = (Uint8)al;
            col[1] = col[2] = col[0];
        }
        Tri3 *T = &Q->T[k];
        memset(T, 0, sizeof *T);
        T->seq = Q->seq + k;
        T->df = Q->df;
        double z3 = (c[0][2] + c[1][2] + c[2][2]) / 3;
        SDL_Texture *tx = Q->tex[0];
        if (tx && Q->tex[1] && md->cave) {
            double px = z3 > NEAR3 ? md->prm[(pt - md->p) < 3 ? (pt - md->p) : 0] * C3f / z3 : 0;
            if (px > 0) tx = Q->tex[px < 45 ? 3 : px < 100 ? 2 : px < 200 ? 1 : 0];
        }
        const float *uv = pt->uv ? pt->uv[ti] : NULL;
        if (!uv) tx = NULL;
        double U[3], V[3];
        for (int q = 0; q < 3; q++) {
            U[q] = uv ? uv[kk[q] * 2] : 0;
            V[q] = uv ? uv[kk[q] * 2 + 1] : 0;
        }
        if (tx) {
            double ku = dfl_(dmn_(U[0], dmn_(U[1], U[2])) + 1e-6), kv = dfl_(dmn_(V[0], dmn_(V[1], V[2])) + 1e-6);
            const double *u = Q->uvm;
            for (int q = 0; q < 3; q++) {
                double x = dmx_(0, dmn_(1, U[q] - ku)), y = dmx_(0, dmn_(1, V[q] - kv));
                if (u[4]) x = 1 - x;
                if (u[5]) y = 1 - y;
                U[q] = (u[0] + x * u[2]) / u[6];
                V[q] = (u[1] + y * u[3]) / u[7];
            }
        }
        T->t = tx;
        T->ymax = (float)dmx_(w[0][1], dmx_(w[1][1], w[2][1]));
        T->lay = Q->ground;
        T->depth = dmax ? (float)dmx_(c[0][2], dmx_(c[1][2], c[2][2])) : (float)z3;
        T->fr = (unsigned char)(tx ? Q->fr : 1);
        T->sg = Q->sg;
        T->ior = Q->ior;
        T->a0 = Q->a0;
        T->em = Q->em;
        memcpy(T->bc, Q->bc, 3);
        T->ro = (unsigned short)Q->ro;
        Hit3 *h = &Q->H[k];
        h->face = Q->fo;
        h->model = Q->o;
        h->depth = (float)z3;
        h->lay = Q->ground;
        h->ymax = T->ymax;
        for (int q = 0; q < 3; q++) {
            double iz = 1 / c[q][2];
            T->v[q].position.x = h->x[q] = (float)(hx + C3f * c[q][0] * iz);
            T->v[q].position.y = h->y[q] = (float)(hy - C3f * c[q][1] * iz);
            T->v[q].color = col[q];
            T->v[q].tex_coord.x = (float)U[q];
            T->v[q].tex_coord.y = (float)V[q];
            T->cz[q] = (float)c[q][2];
        }
    }
}

static unsigned char *TFC;
static int TFcap;

/* 모델의 꼭짓점 (세계 WB · 카메라 CB) — 미뤄 둔 부분이 있으면 그 자리는 두고 뒤에 이어 씀 (WBo = 지금 모델의 처음) */
static double (*WB)[3], (*CB)[3];
static int *VCB, capWB, WBo, WBn;

/* 작은 부분들의 채우기 (tfFill) 는 모아 두었다가 한 번에 여러 코어로 — 물체 수백 개가 저마다 삼각형 백 개쯤이면 부분마다
 * 나누는 값이 더 큼. 삼각형 자리 (T3B · H3) 는 넣을 때 잡아 두므로 차례는 그대로 */
typedef struct {
    TfCx Q;
    XF3 xf;
    double s[3], uvm[8];
    int w0, t0, h0, l0, k0, n; /* 꼭짓점 · 삼각형 · 누르기 · 목록의 처음 · 앞 일들의 삼각형 합 · 수 */
} TfJob;

static TfJob *TFJ;
static int nTFJ, capTFJ, *TFL, nTFL, capTFL;

static void tfJobs(void *cx, int a, int b) {
    (void)cx;
    int lo = 0, hi = nTFJ - 1;
    while (lo < hi) {
        int m = (lo + hi + 1) / 2;
        if (TFJ[m].k0 <= a) lo = m;
        else hi = m - 1;
    }
    for (; lo < nTFJ && a < b; lo++) {
        TfJob *J = &TFJ[lo];
        int e = J->k0 + J->n < b ? J->k0 + J->n : b;
        tfFill(&J->Q, a - J->k0, e - J->k0);
        a = e;
    }
}

static void tfFlush(void) {
    if (nTFJ) {
        for (int i = 0; i < nTFJ; i++) { /* 모으는 동안 옮겨졌을 수 있어 자리는 이제 정함 */
            TfJob *J = &TFJ[i];
            J->Q.W = WB + J->w0;
            J->Q.C = CB + J->w0;
            J->Q.T = T3B + J->t0;
            J->Q.H = H3 + J->h0;
            J->Q.L = TFL + J->l0;
            J->Q.xf = &J->xf;
            J->Q.s = J->s;
            J->Q.uvm = J->uvm;
        }
        jb_pfor(nTFL, tfJobs, NULL, 128);
    }
    nTFJ = nTFL = 0;
    WBo = WBn = 0;
}

/* 다음 모델의 꼭짓점 자리 nv 칸 */
static void tfVerts(int nv) {
    if (WBn > 60000 || nTFL > 40000) tfFlush();
    WBo = WBn;
    if (WBo + nv > capWB) {
        capWB = WBo + nv + 256 + capWB / 2;
        WB = jb_realloc(WB, sizeof(double) * 3 * capWB);
        CB = jb_realloc(CB, sizeof(double) * 3 * capWB);
        VCB = jb_realloc(VCB, sizeof(int) * capWB);
    }
}

static int tfPart(TfCx *Q) { /* 돌려줌: 예전 길로 갈 삼각형이 있으면 1 (TFC == 2 인 것만) */
    int n = Q->pt->ntri, nf = 0, ns = 0;
    if (n > TFcap) {
        TFcap = n + 1024;
        TFC = jb_realloc(TFC, TFcap);
    }
    if (nTFL + n > capTFL) {
        capTFL = nTFL + n + 1024 + capTFL / 2;
        TFL = jb_realloc(TFL, sizeof(int) * capTFL);
    }
    int *L = TFL + nTFL;
    Q->cls = TFC;
    Q->L = L;
    jb_pfor(n, tfClass, Q, 256);
    for (int i = 0; i < n; i++) {
        if (TFC[i] == 1) L[nf++] = i;
        else ns += TFC[i] == 2;
    }
    if (nf) {
        int c0 = capT3B;
        while (nT3B + nf > capT3B) capT3B = capT3B ? capT3B * 2 : 1024;
        if (c0 != capT3B) T3B = jb_realloc(T3B, sizeof(Tri3) * capT3B);
        c0 = capH3;
        while (nH3 + nf > capH3) capH3 = capH3 ? capH3 * 2 : 256;
        if (c0 != capH3) H3 = jb_realloc(H3, sizeof(Hit3) * capH3);
        Q->T = T3B + nT3B;
        Q->H = H3 + nH3;
        Q->seq = nT3B;
        Q->fl = fluoOf(Q->m, Q->fo);
        Q->df = T3_DF;
        Q->ground = T3_GROUND;
        Q->fr = (unsigned char)T3_FR;
        Q->sg = T3_SG;
        Q->ior = T3_IOR;
        Q->a0 = (unsigned char)T3_A0;
        memcpy(Q->bc, T3_BC, 3);
        Q->ro = T3_RO;
        /* 물빛 · optix 빛은 그때그때의 전역 값을 봄 → 바로 */
        if (nf < 2048 && Q->md->nv <= 8192 && !nOLV && !Q->md->wat && !Q->now) {
            if (nTFJ == capTFJ) {
                capTFJ = capTFJ ? capTFJ * 2 : 128;
                TFJ = jb_realloc(TFJ, sizeof(TfJob) * capTFJ);
            }
            TfJob *J = &TFJ[nTFJ++];
            J->Q = *Q;
            J->xf = *Q->xf;
            memcpy(J->s, Q->s, sizeof J->s);
            memcpy(J->uvm, Q->uvm, sizeof J->uvm);
            J->w0 = WBo;
            J->t0 = nT3B;
            J->h0 = nH3;
            J->l0 = J->k0 = nTFL;
            J->n = nf;
            nTFL += nf;
            WBn = WBo + Q->md->nv;
        } else jb_pfor(nf, tfFill, Q, 128);
        nT3B += nf;
        nH3 += nf;
        T3_BUDGET += nf;
    }
    return ns > 0;
}
