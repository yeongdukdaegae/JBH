/* r02b_clip.c — 잘라내기 · 내보내기 · 정렬 · 부드러운 몸 메쉬
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static CV cvLerp(const CV *a, const CV *b, double k) {
    CV r;
    r.fo = (float)(a->fo + (b->fo - a->fo) * k);
    for (int q = 0; q < 3; q++) {
        r.c[q] = a->c[q] + (b->c[q] - a->c[q]) * k;
        r.l[q] = (float)(a->l[q] + (b->l[q] - a->l[q]) * k);
    }
    r.u = a->u + (b->u - a->u) * k;
    r.v = a->v + (b->v - a->v) * k;
    for (int q = 0; q < 4; q++) r.g[q] = (float)(a->g[q] + (b->g[q] - a->g[q]) * k);
    for (int q = 0; q < 3; q++) r.wn[q] = (float)(a->wn[q] + (b->wn[q] - a->wn[q]) * k);
    return r;
}

/* 삼각형 하나 (카메라 공간): 가까운 면 (z = NEAR3) 으로 자르고 · 텍스쳐면 화면 크기만큼 잘게 나눠 (원근을 흉내) 넣음 */
/* 잘게 나눔 (원근 기준): SDL_RenderGeometry 는 삼각형 안의 텍스쳐를 평면 그대로 펴므로 (원근 보정 없음) 가까운 쪽 ·
 *   먼 쪽 거리가 많이 다른 변을 반으로 나눔
 *   변마다 「진짜 가운데 (3D 가운데를 투영)」 와 「화면에서 두 끝의 가운데」 가 몇 픽셀 어긋나는지 (= 텍스쳐가 휘는
 *     정도) 를 재서 1 픽셀이 넘으면 나눔 —
 *   변의 두 끝만으로 정하므로 이웃 삼각형도 같은 변을 똑같이 나눔 (틈 없음) · 색만 있는 삼각형은 깊이 순서를 위해
 *     화면에서 60 픽셀 넘는 변도 나눔 (0.9.6b: 90 → 60 — 물통 벽과 액체 옆면이 톱니처럼 섞이던 것) · 깊이 14 ·
 *     프레임당 삼각형 한도 */
static int T3_BUDGET;

/* 변이 setClarity 액체 상자 (수면 아래) 에 걸침 → 기본 그리기는 꼭짓점마다 물 흐림을 매기므로 잘게 나눔 */
static int watEdge(const CV *p, const CV *q) {
    double P[3], Q[3];
    for (int k = 0; k < 3; k++) {
        P[k] = C3E[k] + p->c[0] * C3R[k] + p->c[1] * C3U[k] + p->c[2] * C3F[k];
        Q[k] = C3E[k] + q->c[0] * C3R[k] + q->c[1] * C3U[k] + q->c[2] * C3F[k];
    }
    for (int j = 0; j < nWAT; j++)
        if (fmax(P[0], Q[0]) >= WAT[j][0] && fmin(P[0], Q[0]) <= WAT[j][1] && fmax(P[2], Q[2]) >= WAT[j][2] &&
            fmin(P[2], Q[2]) <= WAT[j][3] && fmin(P[1], Q[1]) < WAT[j][4])
            return 1;
    return 0;
}

static double edgeNeed(const CV *p, const CV *q, int tex) {
    double px = C3f * p->c[0] / p->c[2], py = C3f * p->c[1] / p->c[2], qx = C3f * q->c[0] / q->c[2],
           qy = C3f * q->c[1] / q->c[2];
    double L = sqrt((qx - px) * (qx - px) + (qy - py) * (qy - py)), need = L / (tex ? 240.0 : 60.0);
    if (nWAT && WUND < 0 && L > 24 && watEdge(p, q) && L / 24 > need) need = L / 24;
    if (tex) {
        double mz = (p->c[2] + q->c[2]) / 2, mx = C3f * (p->c[0] + q->c[0]) / 2 / mz,
               my = C3f * (p->c[1] + q->c[1]) / 2 / mz;
        /* 허용 1 픽셀 */
        double ex = mx - (px + qx) / 2, ey = my - (py + qy) / 2, err = sqrt(ex * ex + ey * ey);
        if (err > need) need = err;
    }
    return need;
}

static void triSub(const CV *A, const CV *B, const CV *C, SDL_Color col, SDL_Texture *t, const double *uvm, int depth) {
    /* GPU: 원근 보정 · 깊이 버퍼라 잘게 나눌 필요 없음 */
    if (GLON) {
        projPush(A, B, C, col, t, uvm);
        T3_BUDGET++;
        return;
    }
#ifndef JB_WASM
    /* 깊이 버퍼로 칠하면 원근이 화소마다 맞으므로 나눌 까닭이 없음 — 꼭짓점마다 매기는 안개 · 물 흐림이 걸친 것과
     * 반투명 (정렬) 만 나눔 · JDH_OLDSUB=1 = 예전대로 */
    if (!depth && dbOn() && col.a == 255 && !T3_BL && !T3_GASV && !T3_WS && !T3_RTR) {
        static int off = -1;
        if (off < 0) off = getenv("JDH_OLDSUB") != NULL;
        double R2 = OJE_EXR > 0 ? OJE_EXR * OJE_EXR : 1e300;
        if (!off && WUND < 0 && dot3(A->c, A->c) < R2 && dot3(B->c, B->c) < R2 && dot3(C->c, C->c) < R2 &&
            !(nWAT && (watEdge(A, B) || watEdge(B, C) || watEdge(C, A)))) {
            projPush(A, B, C, col, t, uvm);
            T3_BUDGET++;
            return;
        }
    }
#endif
    double nab = edgeNeed(A, B, t != NULL), nbc = edgeNeed(B, C, t != NULL), nca = edgeNeed(C, A, t != NULL);
    double m = fmax(nab, fmax(nbc, nca));
    if (m <= 1 || depth >= 14 || T3_BUDGET > 100000) {
        projPush(A, B, C, col, t, uvm);
        T3_BUDGET++;
        return;
    }
    if (m == nab) {
        CV M = cvLerp(A, B, 0.5);
        triSub(A, &M, C, col, t, uvm, depth + 1);
        triSub(&M, B, C, col, t, uvm, depth + 1);
    } else if (m == nbc) {
        CV M = cvLerp(B, C, 0.5);
        triSub(A, B, &M, col, t, uvm, depth + 1);
        triSub(A, &M, C, col, t, uvm, depth + 1);
    } else {
        CV M = cvLerp(C, A, 0.5);
        triSub(A, B, &M, col, t, uvm, depth + 1);
        triSub(&M, B, C, col, t, uvm, depth + 1);
    }
}

static inline int cvInside(const CV *p, double hw, double hh) { /* 가까운 면 · 시야 네 면 안쪽 (자를 것 없음) */
    double z = p->c[2], x = p->c[0] * C3f, y = p->c[1] * C3f;
    return z >= NEAR3 && x + z * hw >= 0 && -x + z * hw >= 0 && y + z * hh >= 0 && -y + z * hh >= 0;
}

/* 세 꼭짓점이 모두 가까운 면 뒤 · 또는 시야 한 면의 바깥 (triEmit 이 어차피 버릴 것 · 빛을 재기 전에) */
static inline int triOut(const double *a, const double *b, const double *c) {
    if (a[2] < NEAR3 && b[2] < NEAR3 && c[2] < NEAR3) return 1;
    if (a[2] < NEAR3 || b[2] < NEAR3 || c[2] < NEAR3) return 0;
    double hw = C3W / 2 * 1.02 / C3f, hh = C3H / 2 * 1.02 / C3f;
    return (a[0] < -a[2] * hw && b[0] < -b[2] * hw && c[0] < -c[2] * hw) ||
           (a[0] > a[2] * hw && b[0] > b[2] * hw && c[0] > c[2] * hw) ||
           (a[1] < -a[2] * hh && b[1] < -b[2] * hh && c[1] < -c[2] * hh) ||
           (a[1] > a[2] * hh && b[1] > b[2] * hh && c[1] > c[2] * hh);
}

static void triEmit(CV a, CV b, CV c, SDL_Color col, SDL_Texture *t, const double *uvm) {
    /* 대부분의 삼각형은 통째로 안쪽 — 자르기 (복사 · 다섯 번 돌기) 없이 바로 */
    {
        double hw = C3W / 2 * 1.02, hh = C3H / 2 * 1.02;
        if (cvInside(&a, hw, hh) && cvInside(&b, hw, hh) && cvInside(&c, hw, hh) &&
            (!MIRP || (MPC[3] + MPC[0] * a.c[0] + MPC[1] * a.c[1] + MPC[2] * a.c[2] >= 0 &&
                       MPC[3] + MPC[0] * b.c[0] + MPC[1] * b.c[1] + MPC[2] * b.c[2] >= 0 &&
                       MPC[3] + MPC[0] * c.c[0] + MPC[1] * c.c[1] + MPC[2] * c.c[2] >= 0))) {
            triSub(&a, &b, &c, col, t, uvm, 0);
            return;
        }
    }
    CV in[3] = {a, b, c}, out[4];
    int n = 0;
    for (int i = 0; i < 3; i++) {
        const CV *p = &in[i], *q = &in[(i + 1) % 3];
        int pi = p->c[2] >= NEAR3, qi = q->c[2] >= NEAR3;
        if (pi) out[n++] = *p;
        if (pi != qi) out[n++] = cvLerp(p, q, (NEAR3 - p->c[2]) / (q->c[2] - p->c[2]));
    }
    if (n < 3) return;
    /* 화면 (시야) 의 네 면으로도 자름 — 화면 밖으로 크게 뻗은 바닥 조각을 화면 밖까지 잘게 나누지 않게 (바라보는
     * 방향에 따라 삼각형 수가 크게 달라지던 것) · 여유 2% */
    {
        CV buf[2][12];
        int m = n;
        for (int i = 0; i < n; i++) buf[0][i] = out[i];
        int cur = 0;
        double hw = C3W / 2 * 1.02, hh = C3H / 2 * 1.02;
        for (int k = 0; k < (MIRP ? 5 : 4) && m >= 3; k++) { /* MIRP: 다섯째 = 거울 면 (거울 뒤쪽 물체는 비치지 않음) */
            CV *src = buf[cur], *dst = buf[cur ^ 1];
            int dn = 0;
            for (int i = 0; i < m && dn < 11; i++) {
                const CV *p = &src[i], *q = &src[(i + 1) % m];
                double dp = k == 0   ? p->c[0] * C3f + p->c[2] * hw
                            : k == 1 ? -p->c[0] * C3f + p->c[2] * hw
                            : k == 2 ? p->c[1] * C3f + p->c[2] * hh
                            : k == 3 ? -p->c[1] * C3f + p->c[2] * hh
                                     : MPC[3] + MPC[0] * p->c[0] + MPC[1] * p->c[1] + MPC[2] * p->c[2];
                double dq = k == 0   ? q->c[0] * C3f + q->c[2] * hw
                            : k == 1 ? -q->c[0] * C3f + q->c[2] * hw
                            : k == 2 ? q->c[1] * C3f + q->c[2] * hh
                            : k == 3 ? -q->c[1] * C3f + q->c[2] * hh
                                     : MPC[3] + MPC[0] * q->c[0] + MPC[1] * q->c[1] + MPC[2] * q->c[2];
                if (dp >= 0) dst[dn++] = *p;
                if ((dp >= 0) != (dq >= 0) && dn < 12) dst[dn++] = cvLerp(p, q, dp / (dp - dq));
            }
            m = dn;
            cur ^= 1;
        }
        if (m < 3) return;
        for (int k = 1; k + 1 < m; k++) triSub(&buf[cur][0], &buf[cur][k], &buf[cur][k + 1], col, t, uvm, 0);
        return;
    }
    for (int k = 1; k + 1 < n; k++) triSub(&out[0], &out[k], &out[k + 1], col, t, uvm, 0);
}

/* 형광 정도: 모델 (opx.setObjGlow · 동영상 판) 과 면 (동영상을 입힌 면) 가운데 큰 쪽 */
static double fluoOf(const M3 *m, const Obj *fo) {
    double f = m->fluo;
    if (fo && fo->m3 && fo->m3->fluo > f) f = fo->m3->fluo;
    return f;
}

/* 면 오브젝트의 텍스쳐 (돌린 텍스쳐 포함) · uvm = [sx, sy, rw, rh, 좌우반전, 위아래반전, 그림 폭, 그림 높이] */
static SDL_Texture *faceTex(Obj *fo, double *uvm) {
    /* 동영상 판 · 동영상을 입힌 면 (oje.setVideoPlayer) — 판의 면에 그림을 입히면 그 그림이 먼저 */
    if (fo && fo->m3 && fo->m3->vsrc && (!fo->hasTex || fo->m3->vsrc->worn)) {
        int w = 2, h = 2;
        SDL_Texture *t = vidTexO(fo->m3->vsrc, fo);
        if (t) vid_info(fo->m3->vsrc->v, NULL, NULL, NULL, &w, &h);
        else t = vidBlack();
        if (!t) return NULL;
        T3_IMG = NULL;
        uvm[0] = uvm[1] = uvm[4] = uvm[5] = 0;
        uvm[2] = uvm[6] = w;
        uvm[3] = uvm[7] = h;
        return t;
    }
    if (!fo || !fo->hasTex || !fo->tex.ref) return NULL;
    Img *im = adjImg(fo, fo->tex.ref);
    TexUse T = fo->tex;
    if (fo->texRot != 0 && imgLoad(im)) {
        Img *R = rotImg(fo, im);
        if (R) {
            im = R;
            T.x1 = 0;
            T.y1 = 0;
            T.x2 = R->w;
            T.y2 = R->h;
        }
    }
    SDL_Texture *t = imgTexUp(im);
    if (!t) return NULL;
    T3_IMG = im;
    uvm[0] = fmin(T.x1, T.x2);
    uvm[1] = fmin(T.y1, T.y2);
    uvm[2] = fabs(T.x2 - T.x1);
    uvm[3] = fabs(T.y2 - T.y1);
    uvm[4] = T.x2 < T.x1;
    uvm[5] = T.y2 < T.y1;
    uvm[6] = im->w;
    uvm[7] = im->h;
    return t;
}

/* 점 p 에서 삼각형 abc 까지 거리의 제곱 (Ericson · 가장 가까운 점) — oje.setRenderMode("range") */
static double triDist2(const double *p, const double *a, const double *b, const double *c) {
    double ab[3], ac[3], ap[3], q[3];
    for (int i = 0; i < 3; i++) {
        ab[i] = b[i] - a[i];
        ac[i] = c[i] - a[i];
        ap[i] = p[i] - a[i];
    }
    double d1 = dot3(ab, ap), d2 = dot3(ac, ap);
    if (d1 <= 0 && d2 <= 0) {
        memcpy(q, a, sizeof q);
        goto out;
    }
    double bp[3];
    for (int i = 0; i < 3; i++) bp[i] = p[i] - b[i];
    double d3 = dot3(ab, bp), d4 = dot3(ac, bp);
    if (d3 >= 0 && d4 <= d3) {
        memcpy(q, b, sizeof q);
        goto out;
    }
    double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        double v = d1 / (d1 - d3);
        for (int i = 0; i < 3; i++) q[i] = a[i] + v * ab[i];
        goto out;
    }
    double cp[3];
    for (int i = 0; i < 3; i++) cp[i] = p[i] - c[i];
    double d5 = dot3(ab, cp), d6 = dot3(ac, cp);
    if (d6 >= 0 && d5 <= d6) {
        memcpy(q, c, sizeof q);
        goto out;
    }
    double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        double w = d2 / (d2 - d6);
        for (int i = 0; i < 3; i++) q[i] = a[i] + w * ac[i];
        goto out;
    }
    double va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
        double w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        for (int i = 0; i < 3; i++) q[i] = b[i] + w * (c[i] - b[i]);
        goto out;
    }
    {
        double den = 1 / (va + vb + vc), v = vb * den, w = vc * den;
        for (int i = 0; i < 3; i++) q[i] = a[i] + ab[i] * v + ac[i] * w;
    }
out: {
    double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]};
    return dot3(d, d);
}
}

/* 화면 (시야) 의 네 면: 카메라 공간 점이 그 안쪽이면 ≥ 0 — oje.setRenderMode("watchable") */
static inline double frPlane(int k, const double *v) {
    double hw = C3W / 2, hh = C3H / 2;
    return k == 0   ? v[0] * C3f + v[2] * hw
           : k == 1 ? -v[0] * C3f + v[2] * hw
           : k == 2 ? v[1] * C3f + v[2] * hh
                    : -v[1] * C3f + v[2] * hh;
}

static double G3[64];
static int nG3; /* 이 프레임의 바닥 높이들 */

/* wakppuBall: 말랑한 3D 모델은 삼각형을 잘게 나눈 사본으로 그림 (꼭짓점이 적은 상자도 격자대로 휘게) — 모델 ·
 * 분할마다 하나 기억 */
typedef struct {
    Model3 *src;
    int n;
    Model3 *m;
} SoftMC;

static SoftMC *SMC;
static int nSMC;

static Model3 *softMesh(Model3 *md, const Soft *sf) {
    int key = sf->n * 1000000 + sf->na[0] * 10000 + sf->na[1] * 100 + sf->na[2];
    for (int i = 0; i < nSMC; i++)
        if (SMC[i].src == md && SMC[i].n == key) return SMC[i].m;
    int tot = 0;
    for (int pi = 0; pi < md->np; pi++) tot += md->p[pi].ntri;
    /* 삼각형마다 나눔 수 = 그 삼각형이 걸친 격자 칸 수 (축마다 따로: 얇은 판의 두께 쪽은 적게) — 예전엔 모든 삼각형을
     * 가장 촘촘한 축의 2 배로 나눠 판자 하나가 삼각형 2만 개였음 */
    int *KT = jb_alloc(sizeof(int) * (tot ? tot : 1)), q0 = 0;
    long sum = 0;
    double fac = 1;
    for (int pass = 0; pass < 8; pass++) {
        q0 = 0;
        sum = 0;
        for (int pi = 0; pi < md->np; pi++)
            for (int ti = 0; ti < md->p[pi].ntri; ti++) {
                double c = 1;
                for (int e = 0; e < 3; e++) {
                    const double *A = md->v[md->p[pi].t[ti][e]], *B = md->v[md->p[pi].t[ti][(e + 1) % 3]];
                    double d = 0;
                    for (int a = 0; a < 3; a++) {
                        double na = a < sf->dim ? (sf->na[a] > 0 ? sf->na[a] : sf->n) : 1,
                               x = fabs(A[a] - B[a]) / sf->ext[a] * na;
                        d = fmax(d, x);
                    }
                    c = fmax(c, d);
                }
                int k = (int)ceil(c * fac - 1e-9);
                if (k < 1) k = 1;
                if (k > 64) k = 64;
                KT[q0++] = k;
                sum += (long)k * k;
            }
        if (sum <= 40000) break;
        fac *= sqrt(40000.0 / sum) * 0.95;
    }
    Model3 *m = md;
    if (sum > tot && tot) {
        m = jb_calloc(sizeof(Model3));
        m->name = md->name;
        m->np = md->np;
        m->p = jb_calloc(sizeof(Part3) * (md->np ? md->np : 1));
        long nvTot = 0;
        for (int i = 0; i < tot; i++) nvTot += (long)(KT[i] + 1) * (KT[i] + 2) / 2;
        m->v = jb_alloc(sizeof(double) * 3 * (size_t)nvTot);
        float(*uvv)[2] = jb_alloc(sizeof(float) * 2 * (65 * 66 / 2));
        int qi = 0;
        for (int pi = 0; pi < md->np; pi++) {
            Part3 *s0 = &md->p[pi], *d0 = &m->p[pi];
            *d0 = *s0;
            long nt0 = 0;
            for (int ti = 0; ti < s0->ntri; ti++) nt0 += (long)KT[qi + ti] * KT[qi + ti];
            d0->t = jb_alloc(sizeof(int) * 3 * (nt0 ? nt0 : 1));
            d0->uv = s0->uv ? jb_alloc(sizeof(float) * 6 * (nt0 ? nt0 : 1)) : NULL;
            int nt = 0;
            for (int ti = 0; ti < s0->ntri; ti++) {
                int k = KT[qi++];
                const double *A = md->v[s0->t[ti][0]], *B = md->v[s0->t[ti][1]], *C = md->v[s0->t[ti][2]];
                int base = m->nv;
                for (int i = 0; i <= k; i++)
                    for (int j = 0; j <= k - i; j++) {
                        double a = (double)i / k, b = (double)j / k;
                        double *V = m->v[m->nv++];
                        for (int q = 0; q < 3; q++) V[q] = A[q] + (B[q] - A[q]) * a + (C[q] - A[q]) * b;
                        if (s0->uv) {
                            const float *u = s0->uv[ti];
                            int o = m->nv - 1 - base;
                            uvv[o][0] = (float)(u[0] + (u[2] - u[0]) * a + (u[4] - u[0]) * b);
                            uvv[o][1] = (float)(u[1] + (u[3] - u[1]) * a + (u[5] - u[1]) * b);
                        }
                    }
#define SIX(i, j) ((i) * (k + 1) - (i) * ((i) - 1) / 2 + (j))
                for (int i = 0; i < k; i++)
                    for (int j = 0; j < k - i; j++) {
                        int tri[2][3] = {{SIX(i, j), SIX(i + 1, j), SIX(i, j + 1)},
                                         {SIX(i + 1, j), SIX(i + 1, j + 1), SIX(i, j + 1)}};
                        for (int h = 0; h < (j < k - 1 - i ? 2 : 1); h++) {
                            for (int q = 0; q < 3; q++) {
                                d0->t[nt][q] = base + tri[h][q];
                                if (d0->uv) {
                                    d0->uv[nt][q * 2] = uvv[tri[h][q]][0];
                                    d0->uv[nt][q * 2 + 1] = uvv[tri[h][q]][1];
                                }
                            }
                            nt++;
                        }
                    }
#undef SIX
            }
            d0->ntri = nt;
        }
        free(uvv);
    }
    free(KT);
    SMC = jb_realloc(SMC, sizeof(SoftMC) * (nSMC + 1));
    SMC[nSMC].src = md;
    SMC[nSMC].n = key;
    SMC[nSMC].m = m;
    nSMC++;
    return m;
}

/* jaw.collectGarbage — 말랑한 몸 그리기 사본 (필요하면 다음 그림에서 다시 만듦) · 남는 힙을 OS 에 */
void rd_gc_caches(void) {
    for (int i = 0; i < nSMC; i++) {
        Model3 *m = SMC[i].m;
        if (m == SMC[i].src) continue;
        for (int p = 0; p < m->np; p++) {
            free(m->p[p].t);
            free(m->p[p].uv);
        }
        free(m->p);
        free(m->v);
        free(m->vn);
        free(m->uq);
        free(m->uqS);
        free(m->uqL);
        free(m);
    }
    free(SMC);
    SMC = NULL;
    nSMC = 0;
#if defined(__GLIBC__)
    malloc_trim(0);
#elif defined(_WIN32)
    _heapmin();
#endif
}

/* 모델 자리 (x, y, z) → 크기 → Z → X → Y 돌림 → 위치 (W) · 카메라 공간 (Cm) */
typedef struct {
    double s[3], P[3], cx, sx, cy, sy, cz, sz;
} XF3;

static void xf3(const XF3 *f, double x, double y, double z, double *W, double *Cm) {
    double t;
    x *= f->s[0];
    y *= f->s[1];
    z *= f->s[2];
    t = x * f->cz - y * f->sz;
    y = x * f->sz + y * f->cz;
    x = t;
    t = y * f->cx - z * f->sx;
    z = y * f->sx + z * f->cx;
    y = t;
    t = x * f->cy + z * f->sy;
    z = -x * f->sy + z * f->cy;
    x = t;
    W[0] = x + f->P[0];
    W[1] = y + f->P[1];
    W[2] = z + f->P[2];
    double d[3] = {W[0] - C3E[0], W[1] - C3E[1], W[2] - C3E[2]};
    Cm[0] = dot3(d, C3R);
    Cm[1] = dot3(d, C3U);
    Cm[2] = dot3(d, C3F);
}

/* 말랑한 몸의 격자 자리 q (0 ~ 1) → 모델 자리 (공 몸이면 정육면체를 공으로 폄 · sbOn 과 같은 식) + 그 조각의 변형 */
static void softLatP(const Soft *sf, const double *q, int comp, double *x) {
    double g[3] = {2 * q[0] - 1, 2 * q[1] - 1, 2 * q[2] - 1}, d[3];
    if (sf->ball) {
        double x2 = g[0] * g[0], y2 = g[1] * g[1], z2 = g[2] * g[2];
        double h[3] = {g[0] * sqrt(fmax(0, 1 - y2 / 2 - z2 / 2 + y2 * z2 / 3)),
                       g[1] * sqrt(fmax(0, 1 - z2 / 2 - x2 / 2 + z2 * x2 / 3)),
                       g[2] * sqrt(fmax(0, 1 - x2 / 2 - y2 / 2 + x2 * y2 / 3))};
        memcpy(g, h, sizeof g);
    }
    soft_at_c(sf, q, comp, d);
    for (int a = 0; a < 3; a++) x[a] = sf->lo[a] + (g[a] + 1) / 2 * sf->ext[a] + d[a] * sf->ext[a];
}

/* 깨진 안쪽 면: 서로 다른 조각에 속한 이웃 마디 (i, j) 사이 — 두 마디 가운데의 평면에 조각마다 하나씩 (i 쪽은 j 를
 *   향함 · j 쪽은 i 를 향함)
   보이는 것만: 뒷면 · 아직 붙어 있어 서로 가리는 면 (두 쪽 꼭짓점이 거의 같은 자리) · 그리기 범위 밖은 넣지 않음 · 색
     = 오브젝트 색을 조금 어둡게 (속살) */
/* optix 빛 (opx.setLight) — 그 프레임의 풀이: 방향 (비출 모델) · 원뿔 · 닿는 거리 */
typedef struct {
    double p[3], c[3], s, r2, d[3], c0, c1;
    int spot;
} OLx;

/* 이 물체 둘레에서 색 한 단계 (1/255) 도 못 바꾸는 빛은 건너뜀 */
static OLx OLV[OPX_MAX];
static int nOLV;
static unsigned OLKEY;
static unsigned long long OLM = ~0ull, OPM = ~0ull;
/* opx.setPixeLight(1): GPU 그리기에서 해 · optix 빛을 화소마다 — 빛이 있어도 붙박이 (GPU 상주) 길을 씀 · 그림자 광선
 * (setRayTrace) 이 켜지면 그 빛은 원래 꼭짓점 길 */
#define PXN 16

/* 빛 그림자 (setLightShadow) 는 화소마다 셈하는 빛에만 걸리므로 같이 켬 */
static int GION; /* 간접광 (r03h) — 화소마다 셈한 빛 위에 얹음 */

static int PXON(void) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOPIXEL") != NULL;
    return (OPX_PX || OPX_LSH || GION) && OPX_SHADER && GLON && !OPX_RT && !off;
}
