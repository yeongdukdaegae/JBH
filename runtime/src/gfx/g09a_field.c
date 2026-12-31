/* gfx/g09a_field.c — 높이 물: 물결 · 튐
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---- Fluwery 액체 방식 (0.9.6 · fl.setMode("id", "height" | "particle" | "visual") · 기본 height) ----
 *   height   = 높이장: 액체 상자의 바닥 넓이 위 2D 격자 (칸마다 물 높이 hh · 수면 빠르기 hv · 파동 방정식 · 부피
 *     그대로) — 물결이 퍼지고 가장자리에서 되튐
 *              · 몸이 들어오거나 움직이면 밀어낸 만큼 그 칸이 솟거나 꺼짐 (= 물결) · 잠긴 몫만큼 전체 수면이 오름
 *                (hg) · 몸은 부력 · 끌림을 받음
 *              · 튀거나 넘치지 않음 (가장자리 = 벽 · 빠르게 들어온 몸만 몇 방울 튀었다 돌아옴) · 붓기 = 물줄기 입자가
 *                수면에 닿으면 그 칸의 물이 됨
 *              · 계산 격자는 거칠고 (긴 변 ≈ 40 칸) 그림은 곱게 (칸을 2 ~ 4 개로 나눠 3 차 보간)
 *   particle = PBF 입자 (위 그대로)
 *   visual   = 보이기만 좋은 액체: 수면 = 평균 높이 + 잔물결 (사인 3 개) + 몸이 수면을 지난 자리의 둥근 물결 (식으로)
 *     · 몸에 힘을 주지 않음 · 거의 공짜
 *   거리 단순화 (fl.setAutoSimplify · 기본 FLU_AUTO_DEF · 0 = 끔): 카메라에서 액체 상자까지 > 거리 = 한 단계 아래 · >
 *     2 × 거리 = 두 단계 (particle → height → visual) · 가까워지면 (거리의 0.9 배 안) 돌아옴
 *   몸 ↔ 액체 힘은 flhForces (height) 와 fluSolid · fluBuoy (particle) 에만 있음 — flhDisplace 는 몸 → 물 한쪽 (물결만) */
enum { FM_PART, FM_HEIGHT, FM_VIS };

static const char *FM_NAME[3] = {"particle", "height", "visual"};
#define FLU_AUTO_DEF 25.0 /* 세계 단위 (jook 의 미터) — 물통 (2 단위) 이 화면 폭의 몇 % 뿐인 거리 */
static double FLU_AUTO = FLU_AUTO_DEF;
#define FLH_MAXG 128 /* 높이장 한 변의 칸 수 한도 */

static void flhGrid(Flu *F) { /* 바닥 넓이 → 높이장 칸 (긴 변 ≈ 40 칸 · 입자 간격보다 잘게는 안 함) */
    double md = fmax(F->fw, F->fd), ct = fmax(F->sp, md / 40);
    int gx = (int)lround(F->fw / ct), gz = (int)lround(F->fd / ct);
    if (gx < 1) gx = 1;
    if (gz < 1) gz = 1;
    if (gx > FLH_MAXG) gx = FLH_MAXG;
    if (gz > FLH_MAXG) gz = FLH_MAXG;
    if (!F->hh || gx * gz > F->gx * F->gz) {
        size_t b = sizeof(double) * gx * gz;
        F->hh = jb_realloc(F->hh, b);
        F->hv = jb_realloc(F->hv, b);
        F->hd = jb_realloc(F->hd, b);
        F->hn = jb_realloc(F->hn, b);
        F->hp = jb_realloc(F->hp, b);
    }
    F->gx = gx;
    F->gz = gz;
    F->cx = F->fw / gx;
    F->cz = F->fd / gz;
    /* SWE 칸 면 빠르기 */
    F->su = jb_realloc(F->su, sizeof(double) * (gx + 1) * gz);
    F->sw = jb_realloc(F->sw, sizeof(double) * gx * (gz + 1));
    memset(F->su, 0, sizeof(double) * (gx + 1) * gz);
    memset(F->sw, 0, sizeof(double) * gx * (gz + 1));
    F->spa = jb_realloc(F->spa, sizeof(double) * 2 * (gx + gz));
    memset(F->spa, 0, sizeof(double) * 2 * (gx + gz));
    F->hf = jb_realloc(F->hf, sizeof(double) * gx * gz);
    memset(F->hf, 0, sizeof(double) * gx * gz);
    /* 넘침: 가장자리 칸마다 넘친 부피 (물방울 하나만큼 모이면 냄) */
    F->hq = jb_realloc(F->hq, sizeof(double) * gx * gz);
    memset(F->hq, 0, sizeof(double) * gx * gz);
    /* 물줄기가 누르는 압력 (수두 m · 수면이 그만큼 파임) */ /* 거품 (칸마다 덮인 몫 0 ~ 1) */
    memset(F->hh, 0, sizeof(double) * gx * gz);
    memset(F->hv, 0, sizeof(double) * gx * gz);
    memset(F->hd, 0, sizeof(double) * gx * gz);
    memset(F->hp, 0, sizeof(double) * gx * gz);
    F->hg = 0;
    F->hfresh = 1;
}

static inline int flhIn(const Flu *F, double x, double z) {
    return x >= F->fx0 && x <= F->fx0 + F->fw && z >= F->fz0 && z <= F->fz0 + F->fd;
}

static inline int flhCol(const Flu *F, double x, double z) { /* 가장 가까운 칸 (밖이면 가장자리 칸) */
    int i = (int)floor((x - F->fx0) / F->cx), j = (int)floor((z - F->fz0) / F->cz);
    if (i < 0) i = 0;
    if (j < 0) j = 0;
    if (i >= F->gx) i = F->gx - 1;
    if (j >= F->gz) j = F->gz - 1;
    return i + j * F->gx;
}

static double flhAt(const Flu *F, const double *H, double x, double z) { /* 칸 가운데 값의 쌍선형 */
    double u = (x - F->fx0) / F->cx - 0.5, v = (z - F->fz0) / F->cz - 0.5;
    int i = (int)floor(u), j = (int)floor(v);
    double fu = u - i, fv = v - j;
    int i0 = i < 0        ? 0
             : i >= F->gx ? F->gx - 1
                          : i,
        i1 = i + 1 < 0        ? 0
             : i + 1 >= F->gx ? F->gx - 1
                              : i + 1,
        j0 = j < 0        ? 0
             : j >= F->gz ? F->gz - 1
                          : j,
        j1 = j + 1 < 0        ? 0
             : j + 1 >= F->gz ? F->gz - 1
                              : j + 1;
    const double *r0 = H + j0 * F->gx, *r1 = H + j1 * F->gx;
    return (r0[i0] * (1 - fu) + r0[i1] * fu) * (1 - fv) + (r1[i0] * (1 - fu) + r1[i1] * fu) * fv;
}

/* 수면 높이 = 물결 장 + 떨어진 물이 쌓인 몫 */
static double flhS(const Flu *F, double x, double z) { return flhAt(F, F->hh, x, z) + flhAt(F, F->hp, x, z); }

static inline double flhCR(double p0, double p1, double p2, double p3, double t) {
    return 0.5 *
           (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t * t * t);
}

/* 그림용: 칸 가운데 값의 3 차 (Catmull-Rom) — 거친 계산 격자를 매끈하게 */
static double flhSmooth(const Flu *F, const double *H, double x, double z) {
    double u = (x - F->fx0) / F->cx - 0.5, v = (z - F->fz0) / F->cz - 0.5;
    int i = (int)floor(u), j = (int)floor(v);
    double fu = u - i, fv = v - j, r[4];
    for (int q = 0; q < 4; q++) {
        int jj = j - 1 + q;
        if (jj < 0) jj = 0;
        if (jj >= F->gz) jj = F->gz - 1;
        const double *R = H + jj * F->gx;
        double p[4];
        for (int a = 0; a < 4; a++) {
            int ii = i - 1 + a;
            if (ii < 0) ii = 0;
            if (ii >= F->gx) ii = F->gx - 1;
            p[a] = R[ii];
        }
        r[q] = flhCR(p[0], p[1], p[2], p[3], fu);
    }
    return flhCR(r[0], r[1], r[2], r[3], fv);
}

static inline double flhLevel(const Flu *F) { return F->y0 + F->vol / (F->fw * F->fd); } /* 물만의 평균 수면 */

/* visual 수면 (그림 격자 (sx + 1) × (sz + 1) 점): 평균 높이 + 잔물결 (사인 3 개 · x 와 z 로 나눠 미리 셈) + 둥근 물결
 * (식) */
static void flvSurf(const Flu *F, int sx, int sz, double *Y) {
    double L = flhLevel(F), dep = L - F->y0, vk = 1 - F->visc, t = F->tv;
    int nx = sx + 1, nz = sz + 1;
    if (dep <= 0) {
        for (int c = 0; c < nx * nz; c++) Y[c] = F->y0;
        return;
    }
    double a = 0.012 * vk * vk * fmin(1, dep / 0.3) * fmin(1, fmin(F->fw, F->fd) / 1.5);
    /* 방향 x · z · 파수 · 위상 */
    static const double W[3][4] = {{0.8, 0.6, 5.5, 0.0}, {-0.5, 0.866, 8.3, 1.7}, {0.24, -0.97, 12.1, 4.1}};
    static double *SC;
    static int cs;
    int need = 3 * 2 * (nx + nz);
    if (need > cs) {
        cs = need;
        SC = jb_realloc(SC, sizeof(double) * cs);
    }
    double *SA = SC, *CA = SC + 3 * nx, *SB = SC + 6 * nx, *CB = SB + 3 * nz;
    for (int q = 0; q < 3; q++) { /* sin(A + B) = sin A cos B + cos A sin B (A = x 쪽 · B = z 쪽 − ωt + 위상) */
        double k = W[q][2], om = sqrt(BOX_G * k * tanh(k * dep)), aq = a / (1 + q);
        for (int i = 0; i < nx; i++) {
            double A = k * W[q][0] * (F->fx0 + F->fw * i / sx);
            SA[q * nx + i] = aq * sin(A);
            CA[q * nx + i] = aq * cos(A);
        }
        for (int j = 0; j < nz; j++) {
            double B = k * W[q][1] * (F->fz0 + F->fd * j / sz) - om * t + W[q][3];
            SB[q * nz + j] = sin(B);
            CB[q * nz + j] = cos(B);
        }
    }
    for (int j = 0; j < nz; j++)
        for (int i = 0; i < nx; i++) {
            double y = L;
            for (int q = 0; q < 3; q++) y += SA[q * nx + i] * CB[q * nz + j] + CA[q * nx + i] * SB[q * nz + j];
            Y[i + j * nx] = y;
        }
    for (int q = 0; q < F->nrp; q++) { /* 둥근 물결: 앞자리 둘레 (± 3 × 0.16) 만 */
        const double *r = F->rp[q];
        double age = t - r[2];
        if (age < 0 || age > 3) continue;
        double amp = r[3] * exp(-1.3 * age), front = r[4] * age;
        for (int j = 0; j < nz; j++)
            for (int i = 0; i < nx; i++) {
                double dx = F->fx0 + F->fw * i / sx - r[0], dz = F->fz0 + F->fd * j / sz - r[1],
                       R = sqrt(dx * dx + dz * dz), u = (R - front) / 0.16;
                if (fabs(u) > 3) continue;
                Y[i + j * nx] += amp * exp(-0.5 * u * u) * cos(6.2832 * u) / (1 + 3 * R);
            }
    }
}

/* 몸을 지나는 세로줄 (x, z) 의 아래 · 위 끝 */
static int flhChord(const BCache *k, double x, double z, double *lo, double *hi) {
    double dx = x - k->c[0], dz = z - k->c[2];
    if (k->ball) {
        double r2 = k->rad * k->rad - dx * dx - dz * dz;
        if (r2 <= 0) return 0;
        double s = sqrt(r2);
        *lo = k->c[1] - s;
        *hi = k->c[1] + s;
        return 1;
    }
    double d0[3] = {dx, 0, dz}, up[3] = {0, 1, 0}, o[3], d[3], t0 = -1e30, t1 = 1e30;
    mvRT(k->R, d0, o);
    mvRT(k->R, up, d);
    for (int a = 0; a < 3; a++) {
        if (fabs(d[a]) < 1e-12) {
            if (fabs(o[a]) > k->h[a]) return 0;
            continue;
        }
        double ta = (-k->h[a] - o[a]) / d[a], tb = (k->h[a] - o[a]) / d[a];
        if (ta > tb) {
            double q = ta;
            ta = tb;
            tb = q;
        }
        if (ta > t0) t0 = ta;
        if (tb < t1) t1 = tb;
    }
    if (t0 >= t1) return 0;
    *lo = k->c[1] + t0;
    *hi = k->c[1] + t1;
    return 1;
}

static inline void flhExt(const BCache *k, double *e) {
    for (int a = 0; a < 3; a++) e[a] = k->ball ? k->rad : k->ah[a];
}

/* 물방울 하나 (높이장 위를 날다가 수면에 닿으면 물이 됨) */
static void flhAddPart(Flu *F, const double *x, const double *v) {
    if (F->n >= FLU_MAX) return;
    fluGrow(F, F->n + 1);
    int i = F->n++;
    for (int a = 0; a < 3; a++) {
        F->x[i * 3 + a] = x[a];
        F->v[i * 3 + a] = v[a];
    }
    F->nn[i] = 0;
    F->slp[i] = 0;
}

/* 빠르게 들어온 몸 둘레에서 몇 방울 (그 칸의 물을 덜어 냄 · 떨어지면 돌아옴) */
static void flhSplash(Flu *F, const BCache *k, double S, double spd) {
    double q = F->sp * F->sp * F->sp, ca = F->cx * F->cz;
    int m = (int)(spd * k->rad * 18 * (1 - 0.8 * F->visc));
    if (m > 16) m = 16;
    if (m < 2) return;
    for (int s = 0; s < m; s++) {
        double an = s * 6.2832 / m + 0.37 * F->tv, r = k->rad + 0.5 * F->sp,
               x[3] = {k->c[0] + cos(an) * r, S + 0.3 * F->sp, k->c[2] + sin(an) * r};
        if (!flhIn(F, x[0], x[2])) continue;
        int c = flhCol(F, x[0], x[2]);
        if (F->hh[c] * ca < 2 * q) continue;
        double up = spd * (0.35 + 0.2 * ((s * 7) % 5) / 4.0), v[3] = {cos(an) * spd * 0.22, up, sin(an) * spd * 0.22};
        /* nn 1 = 튄 물방울 (밖에 떨어져도 물은 돌아옴) */
        F->hh[c] -= q / ca;
        F->vol -= q;
        flhAddPart(F, x, v);
        if (F->n) F->nn[F->n - 1] = 1;
        if (F->hf) F->hf[c] += F->ofm * fmin(1, 0.25 * spd); /* 거품 */
    }
}

/* 몸 → 물 (한쪽 · 힘 없음): 쉬는 수면 아래로 잠긴 높이 D (칸마다) 의 바뀐 몫 → 그 칸이 솟거나 꺼짐 (물결) · 잠긴 부피
 * ÷ 넓이 = 전체 수면이 오름 (hg) */
static void flhDisplace(Flu *F, Obj **B, int nb, double h) {
    int G = F->gx * F->gz;
    double *Dn = F->hn, ca = F->cx * F->cz, A = F->fw * F->fd, Lr = flhLevel(F) + F->hg, tot = 0, dsum = 0;
    memset(Dn, 0, sizeof(double) * G);
    (void)B;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j];
        if (k->skip) continue;
        double e[3];
        flhExt(k, e);
        if (k->c[1] - e[1] > Lr + F->sp || k->c[1] + e[1] < F->y0) continue;
        if (k->c[0] + e[0] < F->fx0 || k->c[0] - e[0] > F->fx0 + F->fw || k->c[2] + e[2] < F->fz0 ||
            k->c[2] - e[2] > F->fz0 + F->fd)
            continue;
        int i0 = (int)floor((k->c[0] - e[0] - F->fx0) / F->cx), i1 = (int)floor((k->c[0] + e[0] - F->fx0) / F->cx),
            j0 = (int)floor((k->c[2] - e[2] - F->fz0) / F->cz), j1 = (int)floor((k->c[2] + e[2] - F->fz0) / F->cz);
        if (i0 < 0) i0 = 0;
        if (j0 < 0) j0 = 0;
        if (i1 >= F->gx) i1 = F->gx - 1;
        if (j1 >= F->gz) j1 = F->gz - 1;
        for (int jz = j0; jz <= j1; jz++)
            for (int ix = i0; ix <= i1; ix++) {
                double sum = 0;
                for (int q = 0; q < 4; q++) { /* 칸마다 4 점 (몸이 칸보다 작아도 매끈하게) */
                    double x = F->fx0 + (ix + 0.25 + 0.5 * (q & 1)) * F->cx,
                           z = F->fz0 + (jz + 0.25 + 0.5 * (q >> 1)) * F->cz, lo, hi;
                    if (flhChord(k, x, z, &lo, &hi)) {
                        double u = fmin(hi, Lr) - fmax(lo, F->y0);
                        if (u > 0) sum += u;
                    }
                }
                Dn[ix + jz * F->gx] += 0.25 * sum;
            }
        if (k->im > 0) { /* 빠르게 들어옴: 몸 바닥이 이번 걸음에 수면을 지남 → 물방울 */
            double vy = k->o->m3->bvel[1], bot = k->c[1] - e[1], S = F->y0 + flhS(F, k->c[0], k->c[2]) + F->hg;
            if (vy < -2 * FLU_SPL && bot < S && bot - vy * h >= S && !F->hfresh) flhSplash(F, k, S, -vy);
        }
    }
    for (int c = 0; c < G; c++) {
        tot += Dn[c] - F->hd[c];
        dsum += Dn[c];
    }
    /* 바뀐 몫은 그 칸 둘레 3 × 3 에 나눠 (한 칸짜리 뾰족한 물결 없이) · 같은 부피를 고루 빼서 물의 부피는 그대로
     * (전체 오름은 hg) */
    if (!F->hfresh && tot != 0) {
        double m = tot / G;
        static const double K[3] = {0.0625, 0.125, 0.25};
        for (int jz = 0; jz < F->gz; jz++)
            for (int ix = 0; ix < F->gx; ix++) {
                int c = ix + jz * F->gx;
                double d = Dn[c] - F->hd[c];
                if (d == 0) continue;
                double kept = 0;
                for (int b = -1; b <= 1; b++)
                    for (int a = -1; a <= 1; a++) {
                        double wgt = K[2 - abs(a) - abs(b)];
                        int i2 = ix + a, j2 = jz + b;
                        if (i2 < 0 || j2 < 0 || i2 >= F->gx || j2 >= F->gz) kept += wgt;
                        else F->hh[i2 + j2 * F->gx] += d * wgt;
                    }
                F->hh[c] += d * kept;
            }
        for (int c = 0; c < G; c++) F->hh[c] -= m;
    }
    memcpy(F->hd, Dn, sizeof(double) * G);
    F->hg = dsum * ca / A;
    F->hfresh = 0;
}

/* 물 → 몸 (height 방식의 힘은 여기만): 부력 = 액체 밀도 × 잠긴 부피 × g (수면 = 그 자리의 물결 높이) + 끌림 (수면이
 * 오르내리는 쪽으로) + 도는 것 줄임 */
static void flhForces(Flu *F, Obj **B, int nb, double h) {
    double g = BOX_G * boxGrav, top = -1e30;
    (void)B;
    for (int c = 0; c < F->gx * F->gz; c++)
        if (F->hh[c] + F->hp[c] > top) top = F->hh[c] + F->hp[c];
    top += F->y0 + F->hg;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j];
        if (k->skip || k->im <= 0) continue;
        double e[3];
        flhExt(k, e);
        if (k->c[1] - e[1] > top || k->c[1] + e[1] < F->y0 - F->sp) continue;
        if (k->c[0] + e[0] < F->fx0 || k->c[0] - e[0] > F->fx0 + F->fw || k->c[2] + e[2] < F->fz0 ||
            k->c[2] - e[2] > F->fz0 + F->fd)
            continue;
        double fr = 0, vy = 0, all = 0;
        int N = 8;
        /* 몸의 바닥 그림자 8 × 8 세로줄: 몸 안 길이 중 수면 아래 길이 (점으로 세면 몫이 계단처럼 바뀌어 몸이 떨림) */
        for (int z = 0; z < N; z++)
            for (int x = 0; x < N; x++) {
                double px = k->c[0] + ((x + 0.5) / N * 2 - 1) * e[0], pz = k->c[2] + ((z + 0.5) / N * 2 - 1) * e[2], lo,
                       hi;
                if (!flhChord(k, px, pz, &lo, &hi)) continue;
                all += hi - lo;
                if (!flhIn(F, px, pz)) continue;
                double u = fmin(hi, F->y0 + flhS(F, px, pz) + F->hg) - fmax(lo, F->y0 - F->sp);
                if (u <= 0) continue;
                fr += u;
                vy += u * flhAt(F, F->hv, px, pz);
            }
        if (all <= 0 || fr <= 0) continue;
        vy /= fr;
        fr /= all;
        double V = k->ball ? 4.0 / 3 * M_PI * k->rad * k->rad * k->rad : 8 * k->h[0] * k->h[1] * k->h[2],
               *bv = k->o->m3->bvel;
        double b0 = bv[1];
        bv[1] += F->dens * V * fr * g * k->im * h;
        /* 부력으로 위로 튀는 빠르기 상한 = 잠긴 깊이에서 떠오르는 만큼 (물줄기가 몸 옆에 떨어져 수면이 한 곳에 솟으면
         * 무거운 액체 (수은) 에서 몸이 하늘로 튀던 것) */
        {
            double cap = fmax(vy, 0) + sqrt(2 * fabs(g) * fr * 2 * e[1]);
            if (bv[1] > cap) bv[1] = fmax(b0, cap);
        }
        /* 가벼운 몸일수록 빨리 물의 빠르기로 (fluBuoy 와 같은 식) */
        double dr = 1 - exp(-h * (1.5 + 6 * F->visc) * fr * F->dens * V * k->im);
        bv[0] -= bv[0] * dr;
        bv[2] -= bv[2] * dr;
        bv[1] += (vy - bv[1]) * dr;
        M3 *m = k->o->m3;
        if (m->brot) {
            double q = exp(-h * 2 * fr * (0.5 + F->visc));
            for (int a = 0; a < 3; a++) m->bw[a] *= q;
        }
    }
}

/* 얕은 물 방정식 (보존형 · 엇갈린 격자): 칸 = 수면 높이 H (평균 깊이 dep 위) · 칸 사이 면 = 수평 빠르기 u (x) · w (z)
 *   ∂u/∂t + (u·∇)u = −g ∂H/∂x − 마찰 · ∂H/∂t = −∇·((dep + H) u) — 물이 실제로 흘러 퍼지고 (운동량 · 이류), 깊이에
 *     따라 물결 빠르기 √(g D) · 벽 = 면 빠르기 0 (부피 그대로)
 *   몸 · 떨어진 물이 주는 세로 빠르기 (hv) 는 짧게 (0.08 초) 수면을 밀어 올리고 / 누르고 사라짐 → SWE 가 물결로
 *     퍼뜨림 · JDH_OLDWAVE2=1 = 예전 파동 방정식 */
static void flhSWE(Flu *F, double h) {
    int gx = F->gx, gz = F->gz;
    double g = BOX_G * fabs(boxGrav), dep = fmax(0.002, F->vol / (F->fw * F->fd)), cx = F->cx, cz = F->cz,
           dm = fmin(cx, cz), *H = F->hh, *V = F->hv, *U = F->su, *W = F->sw;
    double vmax = 0, hmax = 0;
    for (int c = 0; c < gx * gz; c++)
        if (H[c] > hmax) hmax = H[c];
    for (int f = 0; f < (gx + 1) * gz; f++)
        if (fabs(U[f]) > vmax) vmax = fabs(U[f]);
    for (int f = 0; f < gx * (gz + 1); f++)
        if (fabs(W[f]) > vmax) vmax = fabs(W[f]);
    int ns = (int)ceil((sqrt(g * (dep + hmax)) + vmax) * h / (0.35 * dm));
    if (ns < 1) ns = 1;
    if (ns > 24) ns = 24;
    double dt = h / ns, fr = exp(-dt * (0.15 + 6 * F->visc)), vs = exp(-dt / 0.08);
    static double *Un, *Wn;
    static int capU, capW;
    int nU = (gx + 1) * gz, nW = gx * (gz + 1);
    if (nU > capU) {
        capU = nU;
        Un = jb_realloc(Un, sizeof(double) * nU);
    }
    if (nW > capW) {
        capW = nW;
        Wn = jb_realloc(Wn, sizeof(double) * nW);
    }
#define UF(i, j) U[(i) + (j) * (gx + 1)]
#define WF(i, j) W[(i) + (j) * gx]
    double *Q = F->hq;
    if (Q) {
        double qk = exp(-h / 0.1);
        for (int c = 0; c < gx * gz; c++) Q[c] *= qk;
    }
#define HP(c) (H[c] + (Q ? Q[c] : 0)) /* 압력 수두를 더한 수면 (물줄기가 누르는 자리) */
    for (int s = 0; s < ns; s++) {
        for (int c = 0; c < gx * gz; c++) {
            H[c] += dt * V[c];
            V[c] *= vs;
        } /* 세로 빠르기 → 수면 (짧게 · 합 = V × 0.08) */
        /* 운동량: 압력 (수면 기울기) + 이류 (위쪽 바람 방향) + 마찰 */
        for (int j = 0; j < gz; j++)
            for (int i = 0; i <= gx; i++) {
                double u = UF(i, j);
                if (i == 0 || i == gx) {
                    Un[i + j * (gx + 1)] = 0;
                    continue;
                }
                double wa = 0.25 * (WF(i - 1, j) + WF(i, j) + WF(i - 1, j + 1) + WF(i, j + 1));
                double dux = u > 0 ? (u - UF(i - 1, j)) / cx : (UF(i + 1, j) - u) / cx,
                       duz =
                           wa > 0 ? (j > 0 ? (u - UF(i, j - 1)) / cz : 0) : (j < gz - 1 ? (UF(i, j + 1) - u) / cz : 0);
                double nu = u - dt * (g * (HP(i + j * gx) - HP(i - 1 + j * gx)) / cx + u * dux + wa * duz);
                Un[i + j * (gx + 1)] = nu * fr;
            }
        for (int j = 0; j <= gz; j++)
            for (int i = 0; i < gx; i++) {
                double w = WF(i, j);
                if (j == 0 || j == gz) {
                    Wn[i + j * gx] = 0;
                    continue;
                }
                double ua = 0.25 * (UF(i, j - 1) + UF(i + 1, j - 1) + UF(i, j) + UF(i + 1, j));
                double dwz = w > 0 ? (w - WF(i, j - 1)) / cz : (WF(i, j + 1) - w) / cz,
                       dwx =
                           ua > 0 ? (i > 0 ? (w - WF(i - 1, j)) / cx : 0) : (i < gx - 1 ? (WF(i + 1, j) - w) / cx : 0);
                double nw = w - dt * (g * (HP(i + j * gx) - HP(i + (j - 1) * gx)) / cz + w * dwz + ua * dwx);
                Wn[i + j * gx] = nw * fr;
            }
        memcpy(U, Un, sizeof(double) * nU);
        memcpy(W, Wn, sizeof(double) * nW);
        /* 부피: 위쪽 바람 깊이로 흐름 (마른 칸에서는 나가지 않음) */
        for (int j = 0; j < gz; j++)
            for (int i = 0; i < gx; i++) {
                int c = i + j * gx;
                double D = fmax(0, dep + H[c]);
                double ul = UF(i, j), ur = UF(i + 1, j), wb = WF(i, j), wf = WF(i, j + 1);
                double fl = ul * (ul > 0 ? (i > 0 ? fmax(0, dep + H[c - 1]) : 0) : D),
                       frx = ur * (ur > 0 ? D : (i < gx - 1 ? fmax(0, dep + H[c + 1]) : 0));
                double fb = wb * (wb > 0 ? (j > 0 ? fmax(0, dep + H[c - gx]) : 0) : D),
                       ff = wf * (wf > 0 ? D : (j < gz - 1 ? fmax(0, dep + H[c + gx]) : 0));
                F->hn[c] = H[c] - dt * ((frx - fl) / cx + (ff - fb) / cz);
            }
        memcpy(H, F->hn, sizeof(double) * gx * gz);
    }
#undef UF
#undef WF
#undef HP
}

static void flhWave(Flu *F, double h) {
    /* 파동 방정식 (얕은 물: 빠르기 √(g × 깊이)) · 가장자리 = 벽 (되튐) · 부피 그대로 · 점성만큼 잦아듦 */
    if (F->su && F->sw && !ENVON("JDH_OLDWAVE2")) {
        flhSWE(F, h);
        return;
    }
    int gx = F->gx, gz = F->gz;
    double g = BOX_G * fabs(boxGrav), dep = fmax(0.005, F->vol / (F->fw * F->fd)), c2 = g * dep,
           dm = fmin(F->cx, F->cz);
    int ns = (int)ceil(sqrt(c2) * h / (0.45 * dm));
    if (ns < 1) ns = 1;
    if (ns > 8) {
        ns = 8;
        double cm = 0.45 * dm * ns / h;
        c2 = cm * cm;
    }
    double dt = h / ns, damp = exp(-dt * (0.25 + 6 * F->visc)), kx = c2 * dt / (F->cx * F->cx),
           kz = c2 * dt / (F->cz * F->cz), kv = 0.03 * (1 + 3 * F->visc), *H = F->hh, *V = F->hv;
    for (int s = 0; s < ns; s++) {
        for (int j = 0, c = 0; j < gz; j++)
            for (int i = 0; i < gx; i++, c++) {
                double l = 0, hc = H[c];
                if (i > 0) l += kx * (H[c - 1] - hc);
                if (i < gx - 1) l += kx * (H[c + 1] - hc);
                if (j > 0) l += kz * (H[c - gx] - hc);
                if (j < gz - 1) l += kz * (H[c + gx] - hc);
                V[c] = (V[c] + l) * damp;
            }
        /* 칸 크기의 떨림만 빨리 없앰 (수면 빠르기를 이웃 쪽으로 조금 · 긴 물결은 거의 그대로) */
        for (int j = 0, c = 0; j < gz; j++)
            for (int i = 0; i < gx; i++, c++) {
                double l = 0;
                int k = 0;
                if (i > 0) {
                    l += V[c - 1];
                    k++;
                }
                if (i < gx - 1) {
                    l += V[c + 1];
                    k++;
                }
                if (j > 0) {
                    l += V[c - gx];
                    k++;
                }
                if (j < gz - 1) {
                    l += V[c + gx];
                    k++;
                }
                F->hn[c] = V[c] + kv * (l - k * V[c]);
            }
        memcpy(V, F->hn, sizeof(double) * gx * gz);
        for (int c = 0; c < gx * gz; c++) H[c] += dt * V[c];
    }
}

double TW_B = 0, TW_R = 0; /* tra.setTerrainWater (부력 몫 · 끌림 몫 · 0 ~ 1 · 기본 0 = 힘 없음) */

/* visual 액체 (지형 물) → 몸: 평평한 수면 아래 몫만큼 부력 + 끌림 (물결 · 튐 없음 · 1 = height 방식과 같은 세기) */
static void flvForces(Flu *F, int nb, double h) {
    double g = BOX_G * boxGrav, L = flhLevel(F);
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j];
        if (k->skip || k->im <= 0) continue;
        double e[3];
        flhExt(k, e);
        if (k->c[1] - e[1] > L || k->c[1] + e[1] < F->y0 - F->sp) continue;
        if (k->c[0] + e[0] < F->fx0 || k->c[0] - e[0] > F->fx0 + F->fw || k->c[2] + e[2] < F->fz0 ||
            k->c[2] - e[2] > F->fz0 + F->fd)
            continue;
        double fr = 0, all = 0;
        int N = 6;
        for (int z = 0; z < N; z++)
            for (int x = 0; x < N; x++) {
                double px = k->c[0] + ((x + 0.5) / N * 2 - 1) * e[0], pz = k->c[2] + ((z + 0.5) / N * 2 - 1) * e[2], lo,
                       hi;
                if (!flhChord(k, px, pz, &lo, &hi)) continue;
                all += hi - lo;
                if (!flhIn(F, px, pz)) continue;
                double u = fmin(hi, L) - fmax(lo, F->y0 - F->sp);
                if (u > 0) fr += u;
            }
        if (all <= 0 || fr <= 0) continue;
        fr /= all;
        double V = k->ball ? 4.0 / 3 * M_PI * k->rad * k->rad * k->rad : 8 * k->h[0] * k->h[1] * k->h[2],
               *bv = k->o->m3->bvel;
        if (TW_B > 0) {
            double b0 = bv[1];
            bv[1] += TW_B * F->dens * V * fr * g * k->im * h;
            /* 떠오르는 빠르기 상한 (잠긴 깊이만큼) */
            double cap = sqrt(2 * fabs(g) * TW_B * fr * 2 * e[1]);
            if (bv[1] > cap) bv[1] = fmax(b0, cap);
        }
        /* 1 = 걸쭉함 (나무 상자 ≈ 0.3 m/s 로 가라앉음 · 무거울수록 빨리) */
        if (TW_R > 0) {
            double dr = 1 - exp(-h * TW_R * 15 * (1 + 4 * F->visc) * fr * F->dens * V * k->im);
            bv[0] -= bv[0] * dr;
            bv[1] -= bv[1] * dr;
            bv[2] -= bv[2] * dr;
            M3 *m = k->o->m3;
            if (m->brot) {
                double q = exp(-h * 2 * TW_R * fr * (0.5 + F->visc));
                for (int a = 0; a < 3; a++) m->bw[a] *= q;
            }
        }
    }
}

/* visual: 몸이 수면을 지나면 (들어감 · 나옴 · 걸쳐 옆으로 움직임) 그 자리에 둥근 물결 하나 (보이기만 · 몸은 그대로)
 * */
static void flvRipples(Flu *F, int nb, double h) {
    double L = flhLevel(F), cw = fmin(1.2, sqrt(BOX_G * fmax(0.01, L - F->y0)));
    F->rpt -= h;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j];
        if (k->skip) continue;
        double e[3];
        flhExt(k, e);
        if (!flhIn(F, k->c[0], k->c[2])) continue;
        double *bv = k->o->m3->bvel, vy = bv[1], bot = k->c[1] - e[1], top = k->c[1] + e[1],
               vh = sqrt(bv[0] * bv[0] + bv[2] * bv[2]), amp = 0;
        if ((bot < L && bot - vy * h >= L) || (top > L && top - vy * h <= L))
            amp = fmin(0.05, 0.025 * fabs(vy) * fmin(k->rad, 0.5));
        else if (bot < L && top > L && vh > 0.3 && F->rpt <= 0) {
            amp = fmin(0.02, 0.01 * vh * fmin(k->rad, 0.5));
            F->rpt = 0.15;
        }
        if (amp < 0.002) continue;
        int q = F->nrp;
        if (q >= 16) {
            double old = 1e30;
            q = 0;
            for (int r = 0; r < 16; r++)
                if (F->rp[r][2] < old) {
                    old = F->rp[r][2];
                    q = r;
                }
        } else F->nrp++;
        F->rp[q][0] = k->c[0];
        F->rp[q][1] = k->c[2];
        F->rp[q][2] = F->tv;
        F->rp[q][3] = amp * (1 - 0.7 * F->visc);
        F->rp[q][4] = cw;
    }
}

/* 물에 꽂힌 물줄기 (잠긴 제트): 수면을 지나면서 바로 물이 되지 않고 물속으로 파고들며
   둘레 물에 끌려 느려지고 (끌림 τ 0.07 초 · 끈적일수록 빨리) 옆으로 퍼짐 (잃은 빠르기의 0.35) → 느려지거나 (0.3 m/s)
     바닥에 닿으면 그 자리에서 물이 됨
   들어가는 순간: 운동량 q·v / (칸 넓이 · 깊이) 로 그 자리를 누름 + 거품 — 수면에서 한꺼번에 합쳐져 위에 뭉치던 것
     (JDH_NOPLUNGE=1 끔) */
static void flhImpact(Flu *F, const double *x, const double *v, int stream) {
    double q = F->sp * F->sp * F->sp, ca = F->cx * F->cz;
    int c = flhCol(F, x[0], x[2]), ix = c % F->gx, jz = c / F->gx;
    /* 물줄기가 끌고 들어간 공기 · 둘레 물까지 함께 밀리는 몫 */
    static double RK = -1;
    if (RK < 0) {
        const char *e = getenv("JDH_RIPPLE");
        RK = e ? atof(e) : 2.5;
    }
    double Dp = fmax(F->hh[c] + F->vol / (F->fw * F->fd), 2 * F->sp), vs2 = fmin(8.0, fmax(0, -v[1])),
           dv = -fmin(0.6 * RK, RK * q * vs2 / (ca * Dp));
    /* 실제 물줄기가 때리는 힘은 일정하지 않고 떨림 (난류 · 끌려 들어간 공기 방울) → 누르는 세기를 초당 ≈ 7 번
     * 출렁이게 (+ 방울마다 흔들림) 해서 그 자리에서 둥근 물결이 계속 퍼져 나감 (JDH_STEADYJET=1 끔) */
    {
        static int steady = -1;
        if (steady < 0) steady = getenv("JDH_STEADYJET") != NULL;
        if (!steady) {
            unsigned hs = (unsigned)(F->tv * 1000.0) * 2654435761u ^ (unsigned)(x[0] * 9973.0) * 40503u;
            double rn = (hs & 0xffff) / 65535.0;
            double fl = 1 + 0.75 * sin(6.283185307 * 7.0 * F->tv) + 0.45 * sin(6.283185307 * 11.3 * F->tv + 1.7) +
                        0.2 * (rn - 0.5);
            dv *= fl < 0 ? 0 : fl;
        }
        /* 때리는 자리 · 세기를 기억 → 그림 (flhMesh) 이 그 자리를 가운데로 하는 잔물결 고리를 수면에 더함 */
        if (stream) { /* 이어진 물줄기만 (튀었다 다른 곳에 떨어지는 방울이 섞이면 고리 가운데가 물줄기에서 벗어났음) */
            double wq = fmin(1, q * vs2 / (ca * 0.02));
            if (F->ja < 1e-6) {
                F->jx = x[0];
                F->jz = x[2];
            } else {
                F->jx += (x[0] - F->jx) * 0.3;
                F->jz += (x[2] - F->jz) * 0.3;
            }
            F->ja = fmin(1, F->ja + 0.06 * wq);
            F->jt = F->tv;
        }
    }
    /* 가운데 둘레 (반지름 2.5 칸) 를 고르게 누르고 그 바깥 고리를 올림 (합 0) — 한 칸만 누르고 네 이웃을 올리면 닿는
     * 자리에 뾰족한 혹이 생겼음 */
    {
        double wd[7][7], wu[7][7], sd = 0, su = 0;
        for (int b = -3; b <= 3; b++)
            for (int a = -3; a <= 3; a++) {
                int i2 = ix + a, j2 = jz + b;
                double r = sqrt((double)(a * a + b * b));
                int in = i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz;
                wd[b + 3][a + 3] = in && r <= 1.2 ? (1 - r / 1.5) : 0;
                wu[b + 3][a + 3] = in && r > 1.2 && r <= 2.6 ? 1 - fabs(r - 1.9) / 0.8 : 0;
                sd += wd[b + 3][a + 3];
                su += wu[b + 3][a + 3];
            }
        if (sd > 0 && su > 0)
            for (int b = -3; b <= 3; b++)
                for (int a = -3; a <= 3; a++) {
                    int cc = ix + a + (jz + b) * F->gx;
                    if (wd[b + 3][a + 3] > 0) F->hv[cc] += dv * wd[b + 3][a + 3] / sd;
                    if (wu[b + 3][a + 3] > 0) F->hv[cc] -= dv * wu[b + 3][a + 3] / su;
                }
        /* 물줄기 압력: 운동량 q·v 를 누르는 넓이 · g 로 나눈 수두를 쌓고 (0.1 초에 1/e 로 빠짐)
           SWE 의 기울기가 (수면 + 압력 수두) 를 쓰므로 계속 붓는 동안 그 자리가 오목하게 파이고 둘레가 솟은 채로
             유지됨 (깊이 ≤ 물 깊이 × 0.5 · 2.5 cm) — JDH_NOJETP=1 끔 */
        static int nojp = -1;
        if (nojp < 0) nojp = getenv("JDH_NOJETP") != NULL;
        /* 실제 물줄기 밑은 몇 mm 만 파임 (2.5 cm 이면 앞쪽 둔덕이 물줄기 끝을 가려 물줄기가 고리 뒤에 꽂혀 보였음) */
        if (F->hq && !nojp && sd > 0) {
            double g = BOX_G * fabs(boxGrav);
            if (g < 1e-6) g = 9.8;
            static double JK = -1;
            if (JK < 0) {
                const char *e = getenv("JDH_JETP");
                JK = e ? atof(e) : 1.0;
            }
            double Ad = sd * ca, dq = JK * q * vs2 / (Ad * g), cap = fmin(0.003, 0.3 * Dp);
            for (int b = -3; b <= 3; b++)
                for (int a = -3; a <= 3; a++)
                    if (wd[b + 3][a + 3] > 0) {
                        int cc = ix + a + (jz + b) * F->gx;
                        F->hq[cc] = fmin(cap * wd[b + 3][a + 3] / wd[3][3], F->hq[cc] + dq * wd[b + 3][a + 3]);
                    }
        }
    }
    /* 엷은 기포만 (흰 덩어리로 보이던 것) */
    if (F->hf && F->ofm > 0 && vs2 > 0.6) {
        double fa = F->ofm * (vs2 - 0.6) * q / ca * 0.12;
        for (int b = -1; b <= 1; b++)
            for (int a = -1; a <= 1; a++) {
                int i2 = ix + a, j2 = jz + b;
                if (i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz) F->hf[i2 + j2 * F->gx] += fa * (a || b ? 0.5 : 1);
            }
    }
}
