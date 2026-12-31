/* g08b_step.c — 액체 입자: 강 · 한 걸음 (fluSub)
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- 구역 바람 (sf.setWind([지점1], [지점2], [방향], 강도, 지속 ms, 통과)) — SteamFunk
 *   두 지점 사이 상자 안에서 방향 쪽으로 붊 · 강도 = 바람의 압력 q (= ½ρv² · 공기 ρ 1.2) → 바람 빠르기 w = √(2q/1.2)
 *     (3D 세계 단위/초 · 2D 는 × 100 화소/초)
 *   몸이 받는 힘 = q × (바람을 받는 넓이) × (상대 빠르기 / w)² — 바람보다 빨리 가면 더 밀지 않음 (2D 는 넓이 대신
 *     길이 · 100 화소 = 1)
 *   통과 false = 오브젝트가 바람을 막음 (바람이 들어오는 쪽에 다른 몸이 있으면 그 뒤는 바람 그늘) · 지속 0 = 영원히
 *   jook 몸 · 2D colliders · SteamFunk 기체 · Fluwery 액체 모두 받음 */
typedef struct {
    double lo[3], hi[3], d[3], q, w, until;
    int pass, dim;
} RWind;

#define RW_MAX 64
static RWind RW[RW_MAX];
static int nRW;

static void rwPrune(void) {
    double now = perf_now();
    int k = 0;
    for (int i = 0; i < nRW; i++)
        if (RW[i].until <= 0 || now < RW[i].until) RW[k++] = RW[i];
    nRW = k;
}

/* p 에서 바람이 오는 쪽 (−d) 으로 구역 끝까지의 거리 */
static double rwUp(const RWind *r, const double *p) {
    double t = 1e300;
    for (int a = 0; a < r->dim; a++) {
        double u = -r->d[a];
        if (u > 1e-12) t = fmin(t, (r->hi[a] - p[a]) / u);
        else if (u < -1e-12) t = fmin(t, (r->lo[a] - p[a]) / u);
    }
    return t > 0 ? t : 0;
}

/* 선분 p + t·u (0 < t < tm) 이 상자 (가운데 c · 반 크기 hf) 를 지나는가 */
static int rwSeg(const double *p, const double *u, double tm, const double *c, const double *hf, int D) {
    double t0 = 1e-6, t1 = tm;
    for (int a = 0; a < D; a++) {
        double lo = c[a] - hf[a] - p[a], hi = c[a] + hf[a] - p[a];
        if (fabs(u[a]) < 1e-12) {
            if (lo > 0 || hi < 0) return 0;
            continue;
        }
        double ta = lo / u[a], tb = hi / u[a];
        if (ta > tb) {
            double w = ta;
            ta = tb;
            tb = w;
        }
        if (ta > t0) t0 = ta;
        if (tb < t1) t1 = tb;
        if (t0 > t1) return 0;
    }
    return 1;
}

/* 상자 (가운데 c · 반 크기 hf) 가 구역과 겹친 비율 */
static double rwFrac(const RWind *r, const double *c, const double *hf) {
    double f = 1;
    for (int a = 0; a < r->dim; a++) {
        double s = 2 * hf[a];
        if (s < 1e-9) {
            if (c[a] < r->lo[a] || c[a] > r->hi[a]) return 0;
            continue;
        }
        double o = fmin(c[a] + hf[a], r->hi[a]) - fmax(c[a] - hf[a], r->lo[a]);
        if (o <= 0) return 0;
        f *= fmin(1, o / s);
    }
    return f;
}

static void rwBodyBox(Obj *o, double *c, double *hf) { /* jook 몸의 세계 축 상자 (돌면 돌린 상자를 감싸는 것) */
    M3 *m = o->m3;
    bodyC(o, c);
    if (m->body == 2) {
        hf[0] = hf[1] = hf[2] = m->brad;
        return;
    }
    double h[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2};
    if (m->brot && (m->rot[0] != 0 || m->rot[1] != 0 || m->rot[2] != 0)) {
        double R[9];
        rotMat(m->rot, R);
        for (int a = 0; a < 3; a++)
            hf[a] = fabs(R[a * 3]) * h[0] + fabs(R[a * 3 + 1]) * h[1] + fabs(R[a * 3 + 2]) * h[2];
    } else memcpy(hf, h, sizeof h);
}

static void rwBodies3(Obj **B, int nb, double dt) {
    rwPrune();
    if (!nRW || !nb) return;
    double(*C)[3] = jb_alloc(sizeof(double) * 6 * nb), (*H)[3] = C + nb;
    for (int i = 0; i < nb; i++) rwBodyBox(B[i], C[i], H[i]);
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k];
        if (r->dim != 3) continue;
        double u[3] = {-r->d[0], -r->d[1], -r->d[2]};
        for (int i = 0; i < nb; i++) {
            M3 *m = B[i]->m3;
            double im = bodyInvM(B[i]);
            if (m->btrig || im <= 0 || sbOf(B[i])) continue;
            double f = rwFrac(r, C[i], H[i]);
            if (f <= 0) continue;
            double vr = r->w - dot3g(m->bvel, r->d);
            if (vr <= 0) continue;
            if (!r->pass) { /* 바람 그늘: 가운데에서 바람이 오는 쪽으로 구역 끝까지 다른 몸이 있으면 막힘 */
                double tm = rwUp(r, C[i]);
                int sh = 0;
                for (int j = 0; j < nb && !sh; j++) {
                    if (j == i || B[j]->m3->btrig) continue;
                    double ex[3];
                    for (int a = 0; a < 3; a++) ex[a] = H[j][a];
                    sh = rwSeg(C[i], u, tm, C[j], ex, 3);
                }
                if (sh) continue;
            }
            double A = m->body == 2 ? 3.14159265 * m->brad * m->brad
                                    : fabs(r->d[0]) * 4 * H[i][1] * H[i][2] + fabs(r->d[1]) * 4 * H[i][0] * H[i][2] +
                                          fabs(r->d[2]) * 4 * H[i][0] * H[i][1];
            double x = vr / r->w, dv = fmin(vr, r->q * A * f * x * x * im * dt);
            for (int a = 0; a < 3; a++) m->bvel[a] += r->d[a] * dv;
        }
    }
    free(C);
}

static double rwLast2;

static void rwStep2(void) { /* 2D colliders (그리기 틱마다) */
    double now = perf_now(), dt = (now - rwLast2) / 1000;
    rwLast2 = now;
    if (dt > 0.05) dt = 0.05;
    rwPrune();
    if (!nRW || dt <= 0) return;
    int any = 0;
    for (int k = 0; k < nRW; k++)
        if (RW[k].dim == 2) any = 1;
    if (!any) return;
    Obj **O = NULL;
    int n = 0, cap = 0;
    FOR_OBJ(o) if (o->hasCol && live(o) && !o->ui) {
        if (n == cap) {
            cap = cap ? cap * 2 : 32;
            O = jb_realloc(O, sizeof(Obj *) * cap);
        }
        O[n++] = o;
    }
    double(*C)[3] = jb_alloc(sizeof(double) * 6 * (n ? n : 1)), (*H)[3] = C + n;
    for (int i = 0; i < n; i++) {
        Obj *o = O[i];
        double an = o->angle * D2R, ca = fabs(cos(an)), sa = fabs(sin(an)), hx = fabs(o->colSize[0]) / 2,
               hy = fabs(o->colSize[1]) / 2;
        C[i][0] = o->pos[0] + o->colOff[0];
        C[i][1] = o->pos[1] + o->colOff[1];
        C[i][2] = 0;
        H[i][0] = ca * hx + sa * hy;
        H[i][1] = sa * hx + ca * hy;
        H[i][2] = 0;
    }
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k];
        if (r->dim != 2) continue;
        double u[3] = {-r->d[0], -r->d[1], 0}, W = r->w * 100;
        for (int i = 0; i < n; i++) {
            Obj *o = O[i];
            if (o->anchored) continue;
            double im = colInvM(o, 1);
            if (im >= 1e11) continue;
            double f = rwFrac(r, C[i], H[i]);
            if (f <= 0) continue;
            double vr = W - (o->vel[0] * r->d[0] + o->vel[1] * r->d[1]);
            if (vr <= 0) continue;
            if (!r->pass) {
                double tm = rwUp(r, C[i]);
                int sh = 0;
                for (int j = 0; j < n && !sh; j++) {
                    if (j == i) continue;
                    sh = rwSeg(C[i], u, tm, C[j], H[j], 2);
                }
                if (sh) continue;
            }
            /* 가속 (세계 단위) × 100 = 화소 */
            double L = (fabs(r->d[0]) * 2 * H[i][1] + fabs(r->d[1]) * 2 * H[i][0]) / 100, x = vr / W,
                   dv = fmin(vr, r->q * L * f * x * x * im * dt * 100);
            o->vel[0] += r->d[0] * dv;
            o->vel[1] += r->d[1] * dv;
            physKick(o);
        }
    }
    free(C);
    free(O);
}

/* Fluwery: 입자 하나 (크기 sp · 밀도) 가 받는 힘 → 가속 q (vr/w)² / (밀도 × sp) */
static void rwFlu(Flu *F, Obj **B, int nb, double h) {
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k];
        if (r->dim != 3) continue;
        double u[3] = {-r->d[0], -r->d[1], -r->d[2]}, a0 = r->q / (fmax(F->dens, 0.01) * F->sp);
        int nbk = 0;
        Obj *bk[32];
        double bc[32][3], bh[32][3];
        if (!r->pass)
            for (int j = 0; j < nb && nbk < 32; j++) {
                if (B[j]->m3->btrig) continue;
                rwBodyBox(B[j], bc[nbk], bh[nbk]);
                if (rwFrac(r, bc[nbk], bh[nbk]) > 0) bk[nbk++] = B[j];
            }
        for (int i = 0; i < F->n; i++) {
            double *p = &F->x[i * 3], *v = &F->v[i * 3];
            if (p[0] < r->lo[0] || p[0] > r->hi[0] || p[1] < r->lo[1] || p[1] > r->hi[1] || p[2] < r->lo[2] ||
                p[2] > r->hi[2])
                continue;
            double vr = r->w - dot3g(v, r->d);
            if (vr <= 0) continue;
            if (nbk) {
                double tm = rwUp(r, p);
                int sh = 0;
                for (int j = 0; j < nbk && !sh; j++) sh = rwSeg(p, u, tm, bc[j], bh[j], 3);
                if (sh) continue;
            }
            double x = vr / r->w, dv = fmin(vr, a0 * x * x * h);
            for (int a = 0; a < 3; a++) v[a] += r->d[a] * dv;
        }
        (void)bk;
    }
}

static void flDens(void *cx, int i0, int i1) {
    FluCx *X = cx;
    Flu *F = X->F;
    double ir = X->ir, att = X->att;
    for (int i = i0; i < i1; i++) { /* 밀도 · λ (잠든 입자는 전의 값 그대로) */
        if (F->slp[i] >= FLU_ZZ) continue;
        double *p = &F->xp[i * 3], rho = fluW(F, 0), gi[3] = {0, 0, 0}, s2 = 0;
        int *L = &F->nbr[i * FLU_NB];
        float *PW = &F->pw[i * FLU_NB], *PG = &F->pg[i * FLU_NB], *PR = &F->pr[i * FLU_NB];
        /* 짝마다 W · 기울기 / r 을 남겨 둠 (아래 위치 고침이 같은 자리로 다시 씀) */
        for (int u = 0; u < F->nn[i]; u++) {
            double *q = &F->xp[L[u] * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r2 = dot3g(d, d),
                   r = sqrt(r2), w = fluW(F, r2);
            rho += w;
            double gm = fluG(F, r) * ir, gr = r > 1e-12 ? gm / r : 0;
            PW[u] = (float)w;
            PG[u] = (float)gr;
            PR[u] = (float)r;
            for (int a = 0; a < 3; a++) gi[a] += gr * d[a];
            s2 += gm * gm;
        }
        double C = rho * ir - 1;
        if (C < 0) C *= att; /* 덜 빽빽하면 표면장력만큼만 당김 (0 = 당기지 않음) */
        F->rho[i] = rho;
        F->lam[i] = -C / (dot3g(gi, gi) + s2 + F->eps);
    }
}

static void flPos(void *cx, int i0, int i1) {
    FluCx *X = cx;
    Flu *F = X->F;
    double sc = X->sc;
    for (int i = i0; i < i1; i++) { /* 위치 고침 (야코비) */
        if (F->slp[i] >= FLU_ZZ) {
            F->dp[i * 3] = F->dp[i * 3 + 1] = F->dp[i * 3 + 2] = 0;
            continue;
        }
        double *p = &F->xp[i * 3], dp[3] = {0, 0, 0}, iwq = 1 / F->wq;
        int *L = &F->nbr[i * FLU_NB];
        float *PW = &F->pw[i * FLU_NB], *PG = &F->pg[i * FLU_NB];
        for (int u = 0; u < F->nn[i]; u++) {
            int j = L[u];
            double *q = &F->xp[j * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]};
            double wr = PW[u] * iwq, w2 = wr * wr, s = sc * w2 * w2, k = (F->lam[i] + F->lam[j] + s) * PG[u];
            for (int a = 0; a < 3; a++) dp[a] += k * d[a];
        }
        double dl = sqrt(dot3g(dp, dp)), mx = 0.5 * F->sp;
        if (dl > mx)
            for (int a = 0; a < 3; a++) dp[a] *= mx / dl;
        memcpy(&F->dp[i * 3], dp, sizeof dp);
    }
}

static void flXsph(void *cx, int i0, int i1) {
    FluCx *X = cx;
    Flu *F = X->F;
    double ir = X->ir;
    for (int i = i0; i < i1; i++) {
        if (F->slp[i] >= FLU_ZZ) {
            F->dp[i * 3] = F->dp[i * 3 + 1] = F->dp[i * 3 + 2] = 0;
            continue;
        }
        double *p = &F->xp[i * 3], dv[3] = {0, 0, 0};
        int *L = &F->nbr[i * FLU_NB];
        float *PW = &F->pw[i * FLU_NB];
        (void)p; /* 마지막 반복의 W (위치가 조금밖에 안 바뀜) */
        for (int u = 0; u < F->nn[i]; u++) {
            int j = L[u];
            double w = PW[u] * ir;
            for (int a = 0; a < 3; a++) dv[a] += (F->v[j * 3 + a] - F->v[i * 3 + a]) * w;
        }
        memcpy(&F->dp[i * 3], dv, sizeof dv);
    }
}

/* 소용돌이 살리기 (vorticity confinement · Macklin & Müller 2013 5 절): ω_i = Σ (v_j − v_i) × ∇W_ij · η = Σ |ω_j|
 *   ∇W_ij · N = η / |η| · f = ε (N × ω_i)
 *   PBF 의 위치 보정 · XSPH 가 작은 소용돌이를 뭉개는 것을 되살림 (물이 휘감기며 도는 모양) · JDH_NOVORT=1 = 끔 */
static float *FL_OM;
static int FL_OMN;

static void flVort1(void *cx, int i0, int i1) {
    FluCx *X = cx;
    Flu *F = X->F;
    double ir = X->ir;
    for (int i = i0; i < i1; i++) {
        float *o = &FL_OM[i * 4];
        o[0] = o[1] = o[2] = o[3] = 0;
        if (F->slp[i] >= FLU_ZZ) continue;
        const double *p = &F->x[i * 3], *vi = &F->v[i * 3];
        int *L = &F->nbr[i * FLU_NB];
        double w[3] = {0, 0, 0};
        for (int u = 0; u < F->nn[i]; u++) {
            int j = L[u];
            const double *q = &F->x[j * 3];
            double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (r < 1e-9 || r >= F->h) continue;
            double g = fluG(F, r) * ir / r, gW[3] = {d[0] * g, d[1] * g, d[2] * g},
                   dv[3] = {F->v[j * 3] - vi[0], F->v[j * 3 + 1] - vi[1], F->v[j * 3 + 2] - vi[2]};
            w[0] += dv[1] * gW[2] - dv[2] * gW[1];
            w[1] += dv[2] * gW[0] - dv[0] * gW[2];
            w[2] += dv[0] * gW[1] - dv[1] * gW[0];
        }
        o[0] = (float)w[0];
        o[1] = (float)w[1];
        o[2] = (float)w[2];
        o[3] = (float)sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
    }
}

static void flVort2(void *cx, int i0, int i1) {
    FluCx *X = cx;
    Flu *F = X->F;
    double ir = X->ir, eps = X->pr, h = X->h; /* pr 자리 = ε (이 걸음만) */
    for (int i = i0; i < i1; i++) {
        const float *oi = &FL_OM[i * 4];
        if (F->slp[i] >= FLU_ZZ || oi[3] < 1e-6) continue;
        const double *p = &F->x[i * 3];
        int *L = &F->nbr[i * FLU_NB];
        double et[3] = {0, 0, 0};
        for (int u = 0; u < F->nn[i]; u++) {
            int j = L[u];
            const double *q = &F->x[j * 3];
            double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (r < 1e-9 || r >= F->h) continue;
            double g = fluG(F, r) * ir / r * FL_OM[j * 4 + 3];
            for (int a = 0; a < 3; a++) et[a] += d[a] * g;
        }
        double el = sqrt(et[0] * et[0] + et[1] * et[1] + et[2] * et[2]);
        if (el < 1e-9) continue;
        for (int a = 0; a < 3; a++) et[a] /= el;
        double f[3] = {et[1] * oi[2] - et[2] * oi[1], et[2] * oi[0] - et[0] * oi[2], et[0] * oi[1] - et[1] * oi[0]};
        for (int a = 0; a < 3; a++) F->v[i * 3 + a] += h * eps * f[a];
    }
}

static void flAdh(void *cx, int i0, int i1) {
    FluCx *X = cx;
    Flu *F = X->F;
    double ad = X->ad, hh = X->hh, pr = X->pr, h = X->h;
    int nb = X->nb;
    for (int i = i0; i < i1; i++) {
        if (F->slp[i] >= FLU_ZZ) continue;
        double *x = &F->x[i * 3], *v = &F->v[i * 3];
        for (int j = 0; j < nb; j++) {
            BCache *k = &BCC[j];
            if (k->skip) continue;
            double nr[3], dep;
            if (!pbHitC(k, x, hh, nr, &dep)) continue;
            double r = hh - dep;
            if (r < 0) r = 0;
            double f = 4 * (r / hh) * (1 - r / hh), vn = dot3g(v, nr);
            for (int a = 0; a < 3; a++) v[a] -= nr[a] * ad * f * h;
            if (r < pr * 1.6) {
                double dmp = 1 - exp(-h * 30 * F->visc);
                for (int a = 0; a < 3; a++) {
                    double vt = v[a] - vn * nr[a];
                    v[a] -= vt * dmp;
                }
            }
        }
    }
}

static void flNorm(void *cx, int i0, int i1) {
    FluCx *X = cx;
    Flu *F = X->F;
    double hh = X->hh;
    for (int i = i0; i < i1; i++) { /* 법선 n_i = h Σ ∇W / ρ_j (덜 빽빽한 쪽 = 겉) · 잠든 입자 = 덩어리 속 = 0 */
        if (F->slp[i] >= FLU_ZZ) {
            F->dp[i * 3] = F->dp[i * 3 + 1] = F->dp[i * 3 + 2] = 0;
            continue;
        }
        double *p = &F->x[i * 3], nv[3] = {0, 0, 0};
        int *L = &F->nbr[i * FLU_NB];
        float *PR = &F->pr[i * FLU_NB]; /* 지금 거리를 다시 잼 (그 뒤의 응집에서 씀) */
        for (int u = 0; u < F->nn[i]; u++) {
            int j = L[u];
            double *q = &F->x[j * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = sqrt(dot3g(d, d));
            PR[u] = (float)r;
            if (r < 1e-12 || r >= hh) continue;
            double k = hh * fluG(F, r) / (F->rho[j] > 1e-9 ? F->rho[j] : F->rho0) / r;
            for (int a = 0; a < 3; a++) nv[a] += k * d[a];
        }
        memcpy(&F->dp[i * 3], nv, sizeof nv);
    }
}

#define FLU_CURV \
    0.3 /* 곡률 (겉면 법선 차이) 항의 몫: 1 이면 1/60 초 걸음에서 겉 입자가 진동해 (뻣뻣함) 떨림이 덩어리 속까지 퍼짐 · 0.3 = 방울 · 물줄기는 그대로 둥글고 잔잔한 물은 가라앉음 */

static void flTen(void *cx, int i0, int i1) {
    FluCx *X = cx;
    Flu *F = X->F;
    double hh = X->hh, h6 = X->h6, gm = X->gm, h = X->h;
    for (int i = i0; i < i1; i++) {
        if (F->slp[i] >= FLU_ZZ) continue;
        double *p = &F->x[i * 3], acc[3] = {0, 0, 0}, *ni = &F->dp[i * 3];
        int *L = &F->nbr[i * FLU_NB];
        /* 겉일수록 (법선이 클수록) 받음 · 덩어리 속 (법선 ≈ 0.2 = 잡음) 은 사방에서 당겨 알짜 0 이므로 안 받음
             * (받으면 압력 풀이와 다퉈 늘 떨림 → 잠들지 못함) */
        double sw = (sqrt(dot3g(ni, ni)) - 0.35) / 0.45;
        if (sw <= 0) continue;
        if (sw > 1) sw = 1;
        for (int u = 0; u < F->nn[i]; u++) {
            int j = L[u];
            double *q = &F->x[j * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = F->pr[i * FLU_NB + u];
            if (r < 1e-12 || r >= hh) continue;
            double hr = hh - r,
                   cc = 2 * r > hh ? hr * hr * hr * r * r * r
                                   : 2 * hr * hr * hr * r * r * r - hh * hh * hh * hh * hh * hh / 64,
                   K = 2 * F->rho0 / (F->rho[i] + F->rho[j] + 1e-9);
            cc /= h6;
            double *nj = &F->dp[j * 3];
            /* 속 이웃의 법선 = 잡음 → 0 으로 봄 */
            double sj = (sqrt(dot3g(nj, nj)) - 0.35) / 0.45;
            sj = sj < 0 ? 0 : sj > 1 ? 1 : sj;
            for (int a = 0; a < 3; a++) acc[a] -= gm * K * (cc * d[a] / r + FLU_CURV * (ni[a] * sw - nj[a] * sj));
        }
        for (int a = 0; a < 3; a++) F->v[i * 3 + a] += acc[a] * h * sw;
    }
}

/* 이보다 느리면 조용함 · 이보다 빠른 깨어 있는 입자는 이웃을 깨움 (단위/초 · 간격 0.12 기준 · 간격에 비례) */
static double FLU_VS = 0.1, FLU_VW = 0.3;

static void fluWake(Flu *F, int nb, double h) {
    int n = F->n, any = 0;
    for (int i = 0; i < n && !any; i++) any = F->slp[i] >= FLU_ZZ;
    if (!any) return;
    for (int j = 0; j < nb; j++) { /* 움직이는 몸 (kinematic 포함): 몸 둘레 h + 이번 걸음 이동만큼 */
        BCache *k = &BCC[j];
        if (k->skip) continue;
        double *bv = k->o->m3->bvel, sp = sqrt(dot3g(bv, bv));
        if (sp < 0.02 && !k->o->m3->bkin) continue;
        double m = F->h + 2 * sp * h;
        for (int i = 0; i < n; i++) {
            if (F->slp[i] < FLU_ZZ) continue;
            double nr[3], dep;
            if (pbHitC(k, &F->x[i * 3], m, nr, &dep)) F->slp[i] = 0;
        }
    }
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k];
        if (r->dim != 3) continue; /* 바람 구역 안 */
        for (int i = 0; i < n; i++) {
            double *p = &F->x[i * 3];
            if (F->slp[i] >= FLU_ZZ && p[0] >= r->lo[0] && p[0] <= r->hi[0] && p[1] >= r->lo[1] && p[1] <= r->hi[1] &&
                p[2] >= r->lo[2] && p[2] <= r->hi[2])
                F->slp[i] = 0;
        }
    }
}

static void fluSleep(Flu *F) { /* 걸음 끝: 덩어리 속에서 조용한 입자는 잠 · 빠른 입자는 이웃의 잠든 입자를 깨움 */
    int n = F->n;
    double k = F->sp / 0.12, vs = FLU_VS * k, vw = FLU_VW * k, vs2 = vs * vs, vw2 = vw * vw;
    for (int i = 0; i < n; i++) {
        double *v = &F->v[i * 3], s2 = dot3g(v, v);
        /* 잠든 입자가 밀렸으면 (소프트바디) 깸 */
        if (F->slp[i] >= FLU_ZZ) {
            if (s2 > vw2) F->slp[i] = 0;
            else {
                v[0] = v[1] = v[2] = 0;
            }
            continue;
        }
        if (F->nn[i] >= FLU_NNI && s2 < vs2) {
            if (++F->slp[i] >= FLU_ZZ) v[0] = v[1] = v[2] = 0;
        } else F->slp[i] = 0;
    }
    for (int i = 0; i < n; i++) {
        if (F->slp[i] >= FLU_ZZ) continue;
        double *v = &F->v[i * 3];
        if (dot3g(v, v) <= vw2) continue;
        int *L = &F->nbr[i * FLU_NB];
        for (int u = 0; u < F->nn[i]; u++)
            if (F->slp[L[u]] >= FLU_ZZ) F->slp[L[u]] = 0;
    }
}

#define FLU_JET 0.4 /* 이보다 빠르게 모여들어야 솟음 (떨림은 빼고) */

/* 위에 이웃이 거의 없는 겉 입자: 둘레 입자가 수평으로 다가오는 빠르기 (가중 평균) → 그 몫만큼 위로 (dp[1] = 원하는 위
 * 속도 · 아니면 −1e9) */
static void flJet(void *cx, int i0, int i1) {
    FluCx *X = cx;
    Flu *F = X->F;
    double k = 0.8 * X->ir, h = F->h;
    for (int i = i0; i < i1; i++) {
        /* 튄 물방울은 빼고 덩어리 겉만 */
        F->dp[i * 3 + 1] = -1e9;
        int nn = F->nn[i];
        if (nn < 10 || F->slp[i] >= FLU_ZZ) continue;
        double *p = &F->x[i * 3], *v = &F->v[i * 3], sw = 0, cv = 0;
        int *L = &F->nbr[i * FLU_NB], above = 0;
        for (int u = 0; u < nn; u++) {
            int j = L[u];
            double *q = &F->x[j * 3], dx = p[0] - q[0], dz = p[2] - q[2], dy = q[1] - p[1],
                   r = sqrt(dx * dx + dz * dz + dy * dy);
            if (r >= h || r < 1e-9) continue;
            if (dy > 0.3 * h) {
                if (++above > 1) break;
                continue;
            }
            double rh = sqrt(dx * dx + dz * dz);
            if (rh < 1e-9) continue;
            double w = 1 - r / h, *vj = &F->v[j * 3];
            cv += w * ((vj[0] - v[0]) * dx + (vj[2] - v[2]) * dz) / rh;
            sw += w;
        }
        if (above > 1 || sw <= 0) continue;
        double c = cv / sw - FLU_JET;
        if (c <= 0) continue;
        F->dp[i * 3 + 1] = fmin(k * c, 4.0);
    }
}

static void fluPourSpawn(Flu *F, double h) { /* 붓기 (모든 방식 같음) */
    if (F->pour && F->n < FLU_MAX) { /* 붓기: 붓는 방향에 수직인 작은 원판에서 입자를 냄 */
        F->acc += F->rate * h;
        double d[3] = {F->ev[0], F->ev[1], F->ev[2]}, L = sqrt(dot3g(d, d)), u[3], w[3];
        if (L < 1e-9) {
            d[0] = 0;
            d[1] = -1;
            d[2] = 0;
            L = 1;
        }
        for (int a = 0; a < 3; a++) d[a] /= L;
        double t[3] = {fabs(d[1]) < 0.9 ? 0 : 1, fabs(d[1]) < 0.9 ? 1 : 0, 0};
        cross3(d, t, u);
        double ul = sqrt(dot3g(u, u));
        for (int a = 0; a < 3; a++) u[a] /= ul;
        cross3(d, u, w);
        int k = 0, tot = (int)F->acc;
        /* 원판 반지름 = 초당 개수 · 속도에 맞는 굵기 (입자 하나 = sp³ 부피) — 예전에는 늘 1.2 sp 라 많이 부으면 9
         * 배쯤 겹쳐 서로 밀어내며 꼭지 밑에 둥근 덩어리가 생겼음 */
        double vs = L > 1e-6 ? L : 1, R0 = sqrt(F->rate * F->sp * F->sp * F->sp / (M_PI * vs));
        if (R0 < 1.2 * F->sp || ENVON("JDH_OLDPOUR")) R0 = 1.2 * F->sp;
        /* 이 걸음에 낸 것들은 흐르는 쪽으로 나눠 놓음 (한 점에 겹치면 서로 세게 밀어내 튐) · 원판 위는 해바라기 꼴 */
        while (F->acc >= 1 && F->n < FLU_MAX) {
            F->acc -= 1;
            fluGrow(F, F->n + 1);
            int i = F->n++;
            F->spn++;
            double an = F->spn * 2.39996323, rr = R0 * sqrt((F->spn % 7 + 0.5) / 7.0);
            /* 높이장 · 보이기만: 물줄기 입자는 서로 밀지 않으므로 한 줄 (축) 위에 냄 — 원판에 흩뿌리면 겉면이
             * 울퉁불퉁 출렁여 보였음 · 굵기는 그림에서 */
            if (F->emode != 0 && !ENVON("JDH_OLDSTREAM")) rr = 0;
            double along = L * h * (k + 0.5) / (tot > 0 ? tot : 1);
            k++;
            /* 5 = 물줄기 (그림에서 조금만 키움 · 높이장 방식에서는 이웃을 세지 않음) */
            for (int a = 0; a < 3; a++) {
                F->x[i * 3 + a] = F->ep[a] + (u[a] * cos(an) + w[a] * sin(an)) * rr + d[a] * along;
                F->v[i * 3 + a] = F->ev[a];
            }
            F->slp[i] = 0;
            F->nn[i] = 5;
        }
    }
}

static int seaSwallow(const double *x, const double *v); /* g10b: 바다 · 호수 수면 아래로 들어온 입자 = 큰 물에 섞임 */

static void fluSub(Flu *F, Obj **B, int nb, double h) {
    double g = BOX_G * boxGrav;
    fluPourSpawn(F, h);
    int n = F->n;
    if (!n) return;
    fluWake(F, nb, h); /* 움직이는 몸 · 바람 둘레의 잠든 입자를 깨움 */
    if (nRW) rwFlu(F, B, nb, h); /* 구역 바람 */
    for (int i = 0; i < n; i++) {
        if (F->slp[i] < FLU_ZZ) F->v[i * 3 + 1] -= g * h;
        for (int a = 0; a < 3; a++) F->xp[i * 3 + a] = F->x[i * 3 + a] + F->v[i * 3 + a] * h;
    }
    fluNeigh(F);
    double ir = 1 / F->rho0, sc = -0.0015 / (F->eps / 0.15), att = 0.5 * F->ten;
    /* 표면장력 · 부착의 가속은 입자 간격에 비례 (간격을 줄여 입자가 많아져도 같은 모양 · 같은 안정성) */
    double tk = F->sp / 0.12;
    /* 여러 스레드로 나눠 도는 고리들 (입자마다 자기 칸만 씀 · 결과는 한 스레드와 같음) */
    FluCx X = {
        F,           ir, sc, att, F->h, pow(F->h / 2, 6), 9.0 * F->ten * tk, 14.0 * F->ten * (0.4 + F->visc) * tk,
        0.5 * F->sp, h,  nb};
    /* 벽을 뚫고 지나간 뒤에는 밖으로 밀려 나므로, 풀기 전 · 매 반복마다 몸 밖으로 */
    memset(F->imp, 0, sizeof(float) * 3 * n);
    memset(F->crn, 0, sizeof(float) * 3 * n);
    memset(F->wup, 0, sizeof(float) * 3 * n);
    fluSolid(F, B, nb, h, 0, 1);
    for (int it = 0; it < 4; it++) {
        pfor(n, flDens, &X);
        pfor(n, flPos, &X);
        for (int i = 0; i < n * 3; i++) F->xp[i] += F->dp[i];
        fluSolid(F, B, nb, h, it == 3, 0);
    }
    for (int i = 0; i < n; i++)
        for (int a = 0; a < 3; a++) F->v[i * 3 + a] = (F->xp[i * 3 + a] - F->x[i * 3 + a]) / h;
    /* 공중의 물줄기 (이웃 적음 · 아무것에도 안 닿음 · 붓는 쪽으로 움직임) 는 붓는 방향에 수직인 속도를 줄임 — 실제
     * 물줄기처럼 곧게 (입자끼리 미는 힘 · 표면장력이 쌓여 S 자로 휘던 것) */
    if ((F->pour || F->spn) && !ENVON("JDH_NOSTREAMDAMP")) {
        double d[3] = {F->ev[0], F->ev[1], F->ev[2]}, L = sqrt(dot3g(d, d));
        if (L < 1e-9) {
            d[0] = 0;
            d[1] = -1;
            d[2] = 0;
            L = 1;
        }
        for (int a = 0; a < 3; a++) d[a] /= L;
        double k = exp(-10.0 * h);
        for (int i = 0; i < n; i++) {
            if (F->nn[i] >= 12) continue;
            float *im = &F->imp[i * 3];
            if (im[0] != 0 || im[1] != 0 || im[2] != 0) continue;
            double *v = &F->v[i * 3], vd = v[0] * d[0] + v[1] * d[1] + v[2] * d[2],
                   vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (vv < 1e-6 || vd < 0.5 * vv) continue;
            for (int a = 0; a < 3; a++) {
                double pa = v[a] - vd * d[a];
                v[a] = vd * d[a] + pa * k;
            }
        }
    }
    /* 튀기기: 벽 · 바닥 · 몸에 빠르게 부딪힌 입자는 그 빠르기의 일부로 되튀고 옆으로 흩어짐 (점성이 크면 덜 · 덩어리
     * 속은 압력이 받으므로 겉 입자일수록 더) */
    {
        double e = 0.42 * (1 - F->visc) * (1 - F->visc);
        for (int i = 0; i < n; i++) {
            float *im = &F->imp[i * 3];
            double s2 = (double)im[0] * im[0] + (double)im[1] * im[1] + (double)im[2] * im[2];
            if (s2 < 1e-6) continue;
            double sp = sqrt(s2), fs = F->nn[i] < 24 ? 1 - F->nn[i] / 30.0 : 0.2, k = e * fs;
            unsigned hsh = (unsigned)i * 2654435761u ^ (unsigned)F->spn * 40503u;
            /* 옆으로 조금씩 다르게 (같은 방울로 뭉치지 않게) */
            double r1 = ((hsh >> 8) & 1023) / 1023.0 - 0.5, r2 = ((hsh >> 18) & 1023) / 1023.0 - 0.5;
            double nv[3] = {im[0] / sp, im[1] / sp, im[2] / sp},
                   t[3] = {fabs(nv[1]) < 0.9 ? 0 : 1, fabs(nv[1]) < 0.9 ? 1 : 0, 0}, u[3], w[3];
            cross3(nv, t, u);
            double ul = sqrt(dot3g(u, u));
            for (int a = 0; a < 3; a++) u[a] /= ul;
            cross3(nv, u, w);
            for (int a = 0; a < 3; a++) F->v[i * 3 + a] += im[a] * k + (u[a] * r1 + w[a] * r2) * sp * k * 0.8;
        }
        /* 왕관 물보라: 빠르게 떨어지며 물에 들어가는 몸 둘레 고리의 겉 물이 위 · 밖으로 (점성이 크면 덜) */
        double ec = (1 - F->visc) * (1 - F->visc);
        for (int j = 0; j < nb; j++) {
            BCache *k = &BCC[j];
            if (k->skip || k->im <= 0) continue;
            double bs = -k->o->m3->bvel[1];
            if (bs < 2 * FLU_SPL) continue;
            double R = k->rad, ring = R + 4 * F->sp + 0.3 * R;
            for (int i = 0; i < n; i++) {
                double *x = &F->x[i * 3], dx = x[0] - k->c[0], dz = x[2] - k->c[2], d = sqrt(dx * dx + dz * dz);
                if (d < 0.5 * R || d > ring || x[1] < k->c[1] - R - 2 * F->sp || x[1] > k->c[1] + 0.5 * R ||
                    F->nn[i] > 24)
                    continue;
                double f = 1 - fmax(0, d - R) / (ring - R);
                float *c2 = &F->crn[i * 3];
                double up = 0.75 * bs * f, out = 0.5 * bs * f;
                if (up > c2[1]) c2[1] = (float)up;
                c2[0] = (float)(dx / d * out);
                c2[2] = (float)(dz / d * out);
            }
        }
        for (int i = 0; i < n; i++) {
            float *cr = &F->crn[i * 3];
            if (cr[0] == 0 && cr[1] == 0 && cr[2] == 0) continue;
            double *v = &F->v[i * 3];
            for (int a = 0; a < 3; a++) {
                double want = cr[a] * ec;
                if ((want > 0 && v[a] < want) || (want < 0 && v[a] > want)) v[a] = want;
            }
        }
        /* 벽 타고 오름: 가볍고 묽을수록 높이 (수은 · 꿀은 거의 안 오름) */
        double kw = 1.0 * ec * fmin(1, 1.5 / fmax(F->dens, 0.01));
        for (int i = 0; i < n; i++) {
            float *wu = &F->wup[i * 3];
            double s2 = (double)wu[0] * wu[0] + (double)wu[1] * wu[1] + (double)wu[2] * wu[2];
            if (s2 < 1e-8) continue;
            double sp = sqrt(s2), t[3] = {wu[0] / sp, wu[1] / sp, wu[2] / sp}, *v = &F->v[i * 3], cur = dot3g(v, t),
                   want = kw * sp;
            if (cur < 0.6 * want)
                for (int a = 0; a < 3; a++) v[a] += t[a] * (want - cur);
        }
        /* 뾰족한 물마루: 겉에서 물이 옆으로 모여드는 곳은 위로 솟음 (물결끼리 만남 · 벽에서 되튄 물결) */
        FluCx J = {F, ec};
        pfor(n, flJet, &J);
        for (int i = 0; i < n; i++) {
            double up = F->dp[i * 3 + 1];
            if (up > F->v[i * 3 + 1]) F->v[i * 3 + 1] = up;
        }
    }
    fluBuoy(F, B, nb, h);
    double c = 0.02 + 0.5 * F->visc; /* XSPH 점성: 이웃 속도 쪽으로 */
    pfor(n, flXsph, &X);
    for (int i = 0; i < n * 3; i++) {
        F->v[i] += c * F->dp[i];
        F->x[i] = F->xp[i];
    }
    if (!ENVON("JDH_NOVORT")) {
        if (n > FL_OMN) {
            FL_OMN = n * 2;
            FL_OM = jb_realloc(FL_OM, sizeof(float) * 4 * FL_OMN);
        }
        static double ve = -1;
        if (ve < 0) {
            const char *e = getenv("JDH_VORT");
            ve = e ? atof(e) : 1.0;
        }
        /* ε = 입자 간격 × 6 m/s (점성이 크면 줄임) */
        FluCx V = X;
        V.pr = ve * F->sp * 6 * (1 - fmin(0.9, F->visc));
        pfor(n, flVort1, &V);
        pfor(n, flVort2, &V);
    }
    /* 안전: 한 걸음에 h 의 4 배보다 빨리 날아가지 않음 (겹쳐 생긴 입자가 터지듯 튀는 것 막음) */
    {
        double vm = 4 * F->h / h;
        if (vm < 20) vm = 20;
        double vm2 = vm * vm;
        for (int i = 0; i < n; i++) {
            double *v = &F->v[i * 3], s2 = dot3g(v, v);
            if (s2 > vm2) {
                double k = vm / sqrt(s2);
                v[0] *= k;
                v[1] *= k;
                v[2] *= k;
            }
        }
    }
    /* 부착 (벽 타고 오름 · 적심): 몸 겉에서 h 안의 입자를 겉 쪽으로 당김 (세기 = 표면장력 × (0.4 + 점성) · 가운데 h/2
     * 에서 가장 셈) + 벽 따라 미끄러짐을 점성만큼 줄임 */
    if (F->ten > 0) {
        pfor(n, flAdh, &X);
    }
    /* 표면장력 (Akinci 2013): 응집 (가까우면 밀고 h/2 근처에서 가장 세게 당김) + 곡률 (겉면 법선 차이) → 가는 줄 ·
     * 얇은 막이 방울로 뭉침 */
    if (F->ten > 0) {
        pfor(n, flNorm, &X);
        pfor(n, flTen, &X);
    }
    fluSleep(F);
    int w = 0; /* 아주 아래로 떨어진 입자는 버림 */
    for (int i = 0; i < n; i++) {
        if (F->x[i * 3 + 1] < -60 || seaSwallow(&F->x[i * 3], &F->v[i * 3])) continue;
        if (w != i) {
            memcpy(&F->x[w * 3], &F->x[i * 3], sizeof(double) * 3);
            memcpy(&F->v[w * 3], &F->v[i * 3], sizeof(double) * 3);
            F->nn[w] = F->nn[i];
            F->slp[w] = F->slp[i];
            F->lam[w] = F->lam[i];
            F->rho[w] = F->rho[i];
        }
        w++;
    }
    if (w != n) F->nbAll = 1; /* 번호가 바뀜 → 이웃 목록 다시 */
    F->n = w;
}
