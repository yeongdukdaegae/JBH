/* gfx/g09_fluwery_height.c — Fluwery 액체 방식 (높이 물 SWE · 물줄기 · 물방울 · 거품 · 표면 메쉬)
 * gfx.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---- Fluwery 액체 방식 (0.9.6 · fl.setMode("id", "height" | "particle" | "visual") · 기본 height) ----
 *   height   = 높이장: 액체 상자의 바닥 넓이 위 2D 격자 (칸마다 물 높이 hh · 수면 빠르기 hv · 파동 방정식 · 부피 그대로) — 물결이 퍼지고 가장자리에서 되튐
 *              · 몸이 들어오거나 움직이면 밀어낸 만큼 그 칸이 솟거나 꺼짐 (= 물결) · 잠긴 몫만큼 전체 수면이 오름 (hg) · 몸은 부력 · 끌림을 받음
 *              · 튀거나 넘치지 않음 (가장자리 = 벽 · 빠르게 들어온 몸만 몇 방울 튀었다 돌아옴) · 붓기 = 물줄기 입자가 수면에 닿으면 그 칸의 물이 됨
 *              · 계산 격자는 거칠고 (긴 변 ≈ 40 칸) 그림은 곱게 (칸을 2 ~ 4 개로 나눠 3 차 보간)
 *   particle = PBF 입자 (위 그대로)
 *   visual   = 보이기만 좋은 액체: 수면 = 평균 높이 + 잔물결 (사인 3 개) + 몸이 수면을 지난 자리의 둥근 물결 (식으로) · 몸에 힘을 주지 않음 · 거의 공짜
 *   거리 단순화 (fl.setAutoSimplify · 기본 FLU_AUTO_DEF · 0 = 끔): 카메라에서 액체 상자까지 > 거리 = 한 단계 아래 · > 2 × 거리 = 두 단계 (particle → height → visual) · 가까워지면 (거리의 0.9 배 안) 돌아옴
 *   몸 ↔ 액체 힘은 flhForces (height) 와 fluSolid · fluBuoy (particle) 에만 있음 — flhDisplace 는 몸 → 물 한쪽 (물결만) */
enum { FM_PART, FM_HEIGHT, FM_VIS };
static const char *FM_NAME[3] = {"particle", "height", "visual"};
#define FLU_AUTO_DEF 25.0   /* 세계 단위 (jook 의 미터) — 물통 (2 단위) 이 화면 폭의 몇 % 뿐인 거리 */
static double FLU_AUTO = FLU_AUTO_DEF;
#define FLH_MAXG 128        /* 높이장 한 변의 칸 수 한도 */
static void flhGrid(Flu *F) {   /* 바닥 넓이 → 높이장 칸 (긴 변 ≈ 40 칸 · 입자 간격보다 잘게는 안 함) */
    double md = fmax(F->fw, F->fd), ct = fmax(F->sp, md / 40);
    int gx = (int)lround(F->fw / ct), gz = (int)lround(F->fd / ct); if (gx < 1) gx = 1; if (gz < 1) gz = 1; if (gx > FLH_MAXG) gx = FLH_MAXG; if (gz > FLH_MAXG) gz = FLH_MAXG;
    if (!F->hh || gx * gz > F->gx * F->gz) { size_t b = sizeof(double) * gx * gz; F->hh = jb_realloc(F->hh, b); F->hv = jb_realloc(F->hv, b); F->hd = jb_realloc(F->hd, b); F->hn = jb_realloc(F->hn, b); F->hp = jb_realloc(F->hp, b); }
    F->gx = gx; F->gz = gz; F->cx = F->fw / gx; F->cz = F->fd / gz;
    F->su = jb_realloc(F->su, sizeof(double) * (gx + 1) * gz); F->sw = jb_realloc(F->sw, sizeof(double) * gx * (gz + 1)); memset(F->su, 0, sizeof(double) * (gx + 1) * gz); memset(F->sw, 0, sizeof(double) * gx * (gz + 1));   /* SWE 칸 면 빠르기 */
    F->spa = jb_realloc(F->spa, sizeof(double) * 2 * (gx + gz)); memset(F->spa, 0, sizeof(double) * 2 * (gx + gz));
    F->hf = jb_realloc(F->hf, sizeof(double) * gx * gz); memset(F->hf, 0, sizeof(double) * gx * gz);
    F->hq = jb_realloc(F->hq, sizeof(double) * gx * gz); memset(F->hq, 0, sizeof(double) * gx * gz);   /* 물줄기가 누르는 압력 (수두 m · 수면이 그만큼 파임) */   /* 거품 (칸마다 덮인 몫 0 ~ 1) */   /* 넘침: 가장자리 칸마다 넘친 부피 (물방울 하나만큼 모이면 냄) */
    memset(F->hh, 0, sizeof(double) * gx * gz); memset(F->hv, 0, sizeof(double) * gx * gz); memset(F->hd, 0, sizeof(double) * gx * gz); memset(F->hp, 0, sizeof(double) * gx * gz); F->hg = 0; F->hfresh = 1;
}
static inline int flhIn(const Flu *F, double x, double z) { return x >= F->fx0 && x <= F->fx0 + F->fw && z >= F->fz0 && z <= F->fz0 + F->fd; }
static inline int flhCol(const Flu *F, double x, double z) {   /* 가장 가까운 칸 (밖이면 가장자리 칸) */
    int i = (int)floor((x - F->fx0) / F->cx), j = (int)floor((z - F->fz0) / F->cz); if (i < 0) i = 0; if (j < 0) j = 0; if (i >= F->gx) i = F->gx - 1; if (j >= F->gz) j = F->gz - 1; return i + j * F->gx;
}
static double flhAt(const Flu *F, const double *H, double x, double z) {   /* 칸 가운데 값의 쌍선형 */
    double u = (x - F->fx0) / F->cx - 0.5, v = (z - F->fz0) / F->cz - 0.5; int i = (int)floor(u), j = (int)floor(v); double fu = u - i, fv = v - j;
    int i0 = i < 0 ? 0 : i >= F->gx ? F->gx - 1 : i, i1 = i + 1 < 0 ? 0 : i + 1 >= F->gx ? F->gx - 1 : i + 1, j0 = j < 0 ? 0 : j >= F->gz ? F->gz - 1 : j, j1 = j + 1 < 0 ? 0 : j + 1 >= F->gz ? F->gz - 1 : j + 1;
    const double *r0 = H + j0 * F->gx, *r1 = H + j1 * F->gx;
    return (r0[i0] * (1 - fu) + r0[i1] * fu) * (1 - fv) + (r1[i0] * (1 - fu) + r1[i1] * fu) * fv;
}
static double flhS(const Flu *F, double x, double z) { return flhAt(F, F->hh, x, z) + flhAt(F, F->hp, x, z); }   /* 수면 높이 = 물결 장 + 떨어진 물이 쌓인 몫 */
static inline double flhCR(double p0, double p1, double p2, double p3, double t) { return 0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t * t * t); }
static double flhSmooth(const Flu *F, const double *H, double x, double z) {   /* 그림용: 칸 가운데 값의 3 차 (Catmull-Rom) — 거친 계산 격자를 매끈하게 */
    double u = (x - F->fx0) / F->cx - 0.5, v = (z - F->fz0) / F->cz - 0.5; int i = (int)floor(u), j = (int)floor(v); double fu = u - i, fv = v - j, r[4];
    for (int q = 0; q < 4; q++) {
        int jj = j - 1 + q; if (jj < 0) jj = 0; if (jj >= F->gz) jj = F->gz - 1; const double *R = H + jj * F->gx; double p[4];
        for (int a = 0; a < 4; a++) { int ii = i - 1 + a; if (ii < 0) ii = 0; if (ii >= F->gx) ii = F->gx - 1; p[a] = R[ii]; }
        r[q] = flhCR(p[0], p[1], p[2], p[3], fu);
    }
    return flhCR(r[0], r[1], r[2], r[3], fv);
}
static inline double flhLevel(const Flu *F) { return F->y0 + F->vol / (F->fw * F->fd); }   /* 물만의 평균 수면 */
static void flvSurf(const Flu *F, int sx, int sz, double *Y) {   /* visual 수면 (그림 격자 (sx + 1) × (sz + 1) 점): 평균 높이 + 잔물결 (사인 3 개 · x 와 z 로 나눠 미리 셈) + 둥근 물결 (식) */
    double L = flhLevel(F), dep = L - F->y0, vk = 1 - F->visc, t = F->tv; int nx = sx + 1, nz = sz + 1;
    if (dep <= 0) { for (int c = 0; c < nx * nz; c++) Y[c] = F->y0; return; }
    double a = 0.012 * vk * vk * fmin(1, dep / 0.3) * fmin(1, fmin(F->fw, F->fd) / 1.5);
    static const double W[3][4] = {{0.8, 0.6, 5.5, 0.0}, {-0.5, 0.866, 8.3, 1.7}, {0.24, -0.97, 12.1, 4.1}};   /* 방향 x · z · 파수 · 위상 */
    static double *SC; static int cs; int need = 3 * 2 * (nx + nz); if (need > cs) { cs = need; SC = jb_realloc(SC, sizeof(double) * cs); }
    double *SA = SC, *CA = SC + 3 * nx, *SB = SC + 6 * nx, *CB = SB + 3 * nz;
    for (int q = 0; q < 3; q++) {   /* sin(A + B) = sin A cos B + cos A sin B (A = x 쪽 · B = z 쪽 − ωt + 위상) */
        double k = W[q][2], om = sqrt(BOX_G * k * tanh(k * dep)), aq = a / (1 + q);
        for (int i = 0; i < nx; i++) { double A = k * W[q][0] * (F->fx0 + F->fw * i / sx); SA[q * nx + i] = aq * sin(A); CA[q * nx + i] = aq * cos(A); }
        for (int j = 0; j < nz; j++) { double B = k * W[q][1] * (F->fz0 + F->fd * j / sz) - om * t + W[q][3]; SB[q * nz + j] = sin(B); CB[q * nz + j] = cos(B); }
    }
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) { double y = L; for (int q = 0; q < 3; q++) y += SA[q * nx + i] * CB[q * nz + j] + CA[q * nx + i] * SB[q * nz + j]; Y[i + j * nx] = y; }
    for (int q = 0; q < F->nrp; q++) {   /* 둥근 물결: 앞자리 둘레 (± 3 × 0.16) 만 */
        const double *r = F->rp[q]; double age = t - r[2]; if (age < 0 || age > 3) continue; double amp = r[3] * exp(-1.3 * age), front = r[4] * age;
        for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
            double dx = F->fx0 + F->fw * i / sx - r[0], dz = F->fz0 + F->fd * j / sz - r[1], R = sqrt(dx * dx + dz * dz), u = (R - front) / 0.16; if (fabs(u) > 3) continue;
            Y[i + j * nx] += amp * exp(-0.5 * u * u) * cos(6.2832 * u) / (1 + 3 * R);
        }
    }
}
static int flhChord(const BCache *k, double x, double z, double *lo, double *hi) {   /* 몸을 지나는 세로줄 (x, z) 의 아래 · 위 끝 */
    double dx = x - k->c[0], dz = z - k->c[2];
    if (k->ball) { double r2 = k->rad * k->rad - dx * dx - dz * dz; if (r2 <= 0) return 0; double s = sqrt(r2); *lo = k->c[1] - s; *hi = k->c[1] + s; return 1; }
    double d0[3] = {dx, 0, dz}, up[3] = {0, 1, 0}, o[3], d[3], t0 = -1e30, t1 = 1e30; mvRT(k->R, d0, o); mvRT(k->R, up, d);
    for (int a = 0; a < 3; a++) {
        if (fabs(d[a]) < 1e-12) { if (fabs(o[a]) > k->h[a]) return 0; continue; }
        double ta = (-k->h[a] - o[a]) / d[a], tb = (k->h[a] - o[a]) / d[a]; if (ta > tb) { double q = ta; ta = tb; tb = q; } if (ta > t0) t0 = ta; if (tb < t1) t1 = tb;
    }
    if (t0 >= t1) return 0; *lo = k->c[1] + t0; *hi = k->c[1] + t1; return 1;
}
static inline void flhExt(const BCache *k, double *e) { for (int a = 0; a < 3; a++) e[a] = k->ball ? k->rad : k->ah[a]; }
static void flhAddPart(Flu *F, const double *x, const double *v) {   /* 물방울 하나 (높이장 위를 날다가 수면에 닿으면 물이 됨) */
    if (F->n >= FLU_MAX) return; fluGrow(F, F->n + 1); int i = F->n++;
    for (int a = 0; a < 3; a++) { F->x[i * 3 + a] = x[a]; F->v[i * 3 + a] = v[a]; } F->nn[i] = 0; F->slp[i] = 0;
}
static void flhSplash(Flu *F, const BCache *k, double S, double spd) {   /* 빠르게 들어온 몸 둘레에서 몇 방울 (그 칸의 물을 덜어 냄 · 떨어지면 돌아옴) */
    double q = F->sp * F->sp * F->sp, ca = F->cx * F->cz; int m = (int)(spd * k->rad * 18 * (1 - 0.8 * F->visc)); if (m > 16) m = 16; if (m < 2) return;
    for (int s = 0; s < m; s++) {
        double an = s * 6.2832 / m + 0.37 * F->tv, r = k->rad + 0.5 * F->sp, x[3] = {k->c[0] + cos(an) * r, S + 0.3 * F->sp, k->c[2] + sin(an) * r};
        if (!flhIn(F, x[0], x[2])) continue; int c = flhCol(F, x[0], x[2]); if (F->hh[c] * ca < 2 * q) continue;
        double up = spd * (0.35 + 0.2 * ((s * 7) % 5) / 4.0), v[3] = {cos(an) * spd * 0.22, up, sin(an) * spd * 0.22};
        F->hh[c] -= q / ca; F->vol -= q; flhAddPart(F, x, v); if (F->n) F->nn[F->n - 1] = 1;   /* nn 1 = 튄 물방울 (밖에 떨어져도 물은 돌아옴) */
        if (F->hf) F->hf[c] += F->ofm * fmin(1, 0.25 * spd);   /* 거품 */
    }
}
static void flhDisplace(Flu *F, Obj **B, int nb, double h) {   /* 몸 → 물 (한쪽 · 힘 없음): 쉬는 수면 아래로 잠긴 높이 D (칸마다) 의 바뀐 몫 → 그 칸이 솟거나 꺼짐 (물결) · 잠긴 부피 ÷ 넓이 = 전체 수면이 오름 (hg) */
    int G = F->gx * F->gz; double *Dn = F->hn, ca = F->cx * F->cz, A = F->fw * F->fd, Lr = flhLevel(F) + F->hg, tot = 0, dsum = 0; memset(Dn, 0, sizeof(double) * G); (void)B;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j]; if (k->skip) continue; double e[3]; flhExt(k, e);
        if (k->c[1] - e[1] > Lr + F->sp || k->c[1] + e[1] < F->y0) continue;
        if (k->c[0] + e[0] < F->fx0 || k->c[0] - e[0] > F->fx0 + F->fw || k->c[2] + e[2] < F->fz0 || k->c[2] - e[2] > F->fz0 + F->fd) continue;
        int i0 = (int)floor((k->c[0] - e[0] - F->fx0) / F->cx), i1 = (int)floor((k->c[0] + e[0] - F->fx0) / F->cx), j0 = (int)floor((k->c[2] - e[2] - F->fz0) / F->cz), j1 = (int)floor((k->c[2] + e[2] - F->fz0) / F->cz);
        if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 >= F->gx) i1 = F->gx - 1; if (j1 >= F->gz) j1 = F->gz - 1;
        for (int jz = j0; jz <= j1; jz++) for (int ix = i0; ix <= i1; ix++) {
            double sum = 0;
            for (int q = 0; q < 4; q++) {   /* 칸마다 4 점 (몸이 칸보다 작아도 매끈하게) */
                double x = F->fx0 + (ix + 0.25 + 0.5 * (q & 1)) * F->cx, z = F->fz0 + (jz + 0.25 + 0.5 * (q >> 1)) * F->cz, lo, hi;
                if (flhChord(k, x, z, &lo, &hi)) { double u = fmin(hi, Lr) - fmax(lo, F->y0); if (u > 0) sum += u; }
            }
            Dn[ix + jz * F->gx] += 0.25 * sum;
        }
        if (k->im > 0) {   /* 빠르게 들어옴: 몸 바닥이 이번 걸음에 수면을 지남 → 물방울 */
            double vy = k->o->m3->bvel[1], bot = k->c[1] - e[1], S = F->y0 + flhS(F, k->c[0], k->c[2]) + F->hg;
            if (vy < -2 * FLU_SPL && bot < S && bot - vy * h >= S && !F->hfresh) flhSplash(F, k, S, -vy);
        }
    }
    for (int c = 0; c < G; c++) { tot += Dn[c] - F->hd[c]; dsum += Dn[c]; }
    if (!F->hfresh && tot != 0) {   /* 바뀐 몫은 그 칸 둘레 3 × 3 에 나눠 (한 칸짜리 뾰족한 물결 없이) · 같은 부피를 고루 빼서 물의 부피는 그대로 (전체 오름은 hg) */
        double m = tot / G; static const double K[3] = {0.0625, 0.125, 0.25};
        for (int jz = 0; jz < F->gz; jz++) for (int ix = 0; ix < F->gx; ix++) {
            int c = ix + jz * F->gx; double d = Dn[c] - F->hd[c]; if (d == 0) continue; double kept = 0;
            for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) {
                double wgt = K[2 - abs(a) - abs(b)]; int i2 = ix + a, j2 = jz + b;
                if (i2 < 0 || j2 < 0 || i2 >= F->gx || j2 >= F->gz) kept += wgt; else F->hh[i2 + j2 * F->gx] += d * wgt;
            }
            F->hh[c] += d * kept;
        }
        for (int c = 0; c < G; c++) F->hh[c] -= m;
    }
    memcpy(F->hd, Dn, sizeof(double) * G); F->hg = dsum * ca / A; F->hfresh = 0;
}
static void flhForces(Flu *F, Obj **B, int nb, double h) {   /* 물 → 몸 (height 방식의 힘은 여기만): 부력 = 액체 밀도 × 잠긴 부피 × g (수면 = 그 자리의 물결 높이) + 끌림 (수면이 오르내리는 쪽으로) + 도는 것 줄임 */
    double g = BOX_G * boxGrav, top = -1e30; (void)B; for (int c = 0; c < F->gx * F->gz; c++) if (F->hh[c] + F->hp[c] > top) top = F->hh[c] + F->hp[c]; top += F->y0 + F->hg;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j]; if (k->skip || k->im <= 0) continue; double e[3]; flhExt(k, e);
        if (k->c[1] - e[1] > top || k->c[1] + e[1] < F->y0 - F->sp) continue;
        if (k->c[0] + e[0] < F->fx0 || k->c[0] - e[0] > F->fx0 + F->fw || k->c[2] + e[2] < F->fz0 || k->c[2] - e[2] > F->fz0 + F->fd) continue;
        double fr = 0, vy = 0, all = 0; int N = 8;
        for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) {   /* 몸의 바닥 그림자 8 × 8 세로줄: 몸 안 길이 중 수면 아래 길이 (점으로 세면 몫이 계단처럼 바뀌어 몸이 떨림) */
            double px = k->c[0] + ((x + 0.5) / N * 2 - 1) * e[0], pz = k->c[2] + ((z + 0.5) / N * 2 - 1) * e[2], lo, hi;
            if (!flhChord(k, px, pz, &lo, &hi)) continue; all += hi - lo;
            if (!flhIn(F, px, pz)) continue;
            double u = fmin(hi, F->y0 + flhS(F, px, pz) + F->hg) - fmax(lo, F->y0 - F->sp); if (u <= 0) continue;
            fr += u; vy += u * flhAt(F, F->hv, px, pz);
        }
        if (all <= 0 || fr <= 0) continue;
        vy /= fr; fr /= all;
        double V = k->ball ? 4.0 / 3 * M_PI * k->rad * k->rad * k->rad : 8 * k->h[0] * k->h[1] * k->h[2], *bv = k->o->m3->bvel;
        double b0 = bv[1]; bv[1] += F->dens * V * fr * g * k->im * h;
        { double cap = fmax(vy, 0) + sqrt(2 * fabs(g) * fr * 2 * e[1]); if (bv[1] > cap) bv[1] = fmax(b0, cap); }   /* 부력으로 위로 튀는 빠르기 상한 = 잠긴 깊이에서 떠오르는 만큼 (물줄기가 몸 옆에 떨어져 수면이 한 곳에 솟으면 무거운 액체 (수은) 에서 몸이 하늘로 튀던 것) */
        double dr = 1 - exp(-h * (1.5 + 6 * F->visc) * fr * F->dens * V * k->im);   /* 가벼운 몸일수록 빨리 물의 빠르기로 (fluBuoy 와 같은 식) */
        bv[0] -= bv[0] * dr; bv[2] -= bv[2] * dr; bv[1] += (vy - bv[1]) * dr;
        M3 *m = k->o->m3; if (m->brot) { double q = exp(-h * 2 * fr * (0.5 + F->visc)); for (int a = 0; a < 3; a++) m->bw[a] *= q; }
    }
}
/* 얕은 물 방정식 (보존형 · 엇갈린 격자): 칸 = 수면 높이 H (평균 깊이 dep 위) · 칸 사이 면 = 수평 빠르기 u (x) · w (z)
 *   ∂u/∂t + (u·∇)u = −g ∂H/∂x − 마찰 · ∂H/∂t = −∇·((dep + H) u) — 물이 실제로 흘러 퍼지고 (운동량 · 이류), 깊이에 따라 물결 빠르기 √(g D) · 벽 = 면 빠르기 0 (부피 그대로)
 *   몸 · 떨어진 물이 주는 세로 빠르기 (hv) 는 짧게 (0.08 초) 수면을 밀어 올리고 / 누르고 사라짐 → SWE 가 물결로 퍼뜨림 · JDH_OLDWAVE2=1 = 예전 파동 방정식 */
static void flhSWE(Flu *F, double h) {
    int gx = F->gx, gz = F->gz; double g = BOX_G * fabs(boxGrav), dep = fmax(0.002, F->vol / (F->fw * F->fd)), cx = F->cx, cz = F->cz, dm = fmin(cx, cz), *H = F->hh, *V = F->hv, *U = F->su, *W = F->sw;
    double vmax = 0, hmax = 0; for (int c = 0; c < gx * gz; c++) if (H[c] > hmax) hmax = H[c];
    for (int f = 0; f < (gx + 1) * gz; f++) if (fabs(U[f]) > vmax) vmax = fabs(U[f]); for (int f = 0; f < gx * (gz + 1); f++) if (fabs(W[f]) > vmax) vmax = fabs(W[f]);
    int ns = (int)ceil((sqrt(g * (dep + hmax)) + vmax) * h / (0.35 * dm)); if (ns < 1) ns = 1; if (ns > 24) ns = 24;
    double dt = h / ns, fr = exp(-dt * (0.15 + 6 * F->visc)), vs = exp(-dt / 0.08);
    static double *Un, *Wn; static int capU, capW; int nU = (gx + 1) * gz, nW = gx * (gz + 1); if (nU > capU) { capU = nU; Un = jb_realloc(Un, sizeof(double) * nU); } if (nW > capW) { capW = nW; Wn = jb_realloc(Wn, sizeof(double) * nW); }
    #define UF(i, j) U[(i) + (j) * (gx + 1)]
    #define WF(i, j) W[(i) + (j) * gx]
    double *Q = F->hq; if (Q) { double qk = exp(-h / 0.1); for (int c = 0; c < gx * gz; c++) Q[c] *= qk; }
    #define HP(c) (H[c] + (Q ? Q[c] : 0))   /* 압력 수두를 더한 수면 (물줄기가 누르는 자리) */
    for (int s = 0; s < ns; s++) {
        for (int c = 0; c < gx * gz; c++) { H[c] += dt * V[c]; V[c] *= vs; }   /* 세로 빠르기 → 수면 (짧게 · 합 = V × 0.08) */
        /* 운동량: 압력 (수면 기울기) + 이류 (위쪽 바람 방향) + 마찰 */
        for (int j = 0; j < gz; j++) for (int i = 0; i <= gx; i++) { double u = UF(i, j); if (i == 0 || i == gx) { Un[i + j * (gx + 1)] = 0; continue; }
            double wa = 0.25 * (WF(i - 1, j) + WF(i, j) + WF(i - 1, j + 1) + WF(i, j + 1));
            double dux = u > 0 ? (u - UF(i - 1, j)) / cx : (UF(i + 1, j) - u) / cx, duz = wa > 0 ? (j > 0 ? (u - UF(i, j - 1)) / cz : 0) : (j < gz - 1 ? (UF(i, j + 1) - u) / cz : 0);
            double nu = u - dt * (g * (HP(i + j * gx) - HP(i - 1 + j * gx)) / cx + u * dux + wa * duz); Un[i + j * (gx + 1)] = nu * fr; }
        for (int j = 0; j <= gz; j++) for (int i = 0; i < gx; i++) { double w = WF(i, j); if (j == 0 || j == gz) { Wn[i + j * gx] = 0; continue; }
            double ua = 0.25 * (UF(i, j - 1) + UF(i + 1, j - 1) + UF(i, j) + UF(i + 1, j));
            double dwz = w > 0 ? (w - WF(i, j - 1)) / cz : (WF(i, j + 1) - w) / cz, dwx = ua > 0 ? (i > 0 ? (w - WF(i - 1, j)) / cx : 0) : (i < gx - 1 ? (WF(i + 1, j) - w) / cx : 0);
            double nw = w - dt * (g * (HP(i + j * gx) - HP(i + (j - 1) * gx)) / cz + w * dwz + ua * dwx); Wn[i + j * gx] = nw * fr; }
        memcpy(U, Un, sizeof(double) * nU); memcpy(W, Wn, sizeof(double) * nW);
        /* 부피: 위쪽 바람 깊이로 흐름 (마른 칸에서는 나가지 않음) */
        for (int j = 0; j < gz; j++) for (int i = 0; i < gx; i++) { int c = i + j * gx; double D = fmax(0, dep + H[c]);
            double ul = UF(i, j), ur = UF(i + 1, j), wb = WF(i, j), wf = WF(i, j + 1);
            double fl = ul * (ul > 0 ? (i > 0 ? fmax(0, dep + H[c - 1]) : 0) : D), frx = ur * (ur > 0 ? D : (i < gx - 1 ? fmax(0, dep + H[c + 1]) : 0));
            double fb = wb * (wb > 0 ? (j > 0 ? fmax(0, dep + H[c - gx]) : 0) : D), ff = wf * (wf > 0 ? D : (j < gz - 1 ? fmax(0, dep + H[c + gx]) : 0));
            F->hn[c] = H[c] - dt * ((frx - fl) / cx + (ff - fb) / cz); }
        memcpy(H, F->hn, sizeof(double) * gx * gz);
    }
    #undef UF
    #undef WF
    #undef HP
}
static void flhWave(Flu *F, double h) {
    if (F->su && F->sw && !ENVON("JDH_OLDWAVE2")) { flhSWE(F, h); return; }   /* 파동 방정식 (얕은 물: 빠르기 √(g × 깊이)) · 가장자리 = 벽 (되튐) · 부피 그대로 · 점성만큼 잦아듦 */
    int gx = F->gx, gz = F->gz; double g = BOX_G * fabs(boxGrav), dep = fmax(0.005, F->vol / (F->fw * F->fd)), c2 = g * dep, dm = fmin(F->cx, F->cz);
    int ns = (int)ceil(sqrt(c2) * h / (0.45 * dm)); if (ns < 1) ns = 1; if (ns > 8) { ns = 8; double cm = 0.45 * dm * ns / h; c2 = cm * cm; }
    double dt = h / ns, damp = exp(-dt * (0.25 + 6 * F->visc)), kx = c2 * dt / (F->cx * F->cx), kz = c2 * dt / (F->cz * F->cz), kv = 0.03 * (1 + 3 * F->visc), *H = F->hh, *V = F->hv;
    for (int s = 0; s < ns; s++) {
        for (int j = 0, c = 0; j < gz; j++) for (int i = 0; i < gx; i++, c++) {
            double l = 0, hc = H[c];
            if (i > 0) l += kx * (H[c - 1] - hc); if (i < gx - 1) l += kx * (H[c + 1] - hc);
            if (j > 0) l += kz * (H[c - gx] - hc); if (j < gz - 1) l += kz * (H[c + gx] - hc);
            V[c] = (V[c] + l) * damp;
        }
        for (int j = 0, c = 0; j < gz; j++) for (int i = 0; i < gx; i++, c++) {   /* 칸 크기의 떨림만 빨리 없앰 (수면 빠르기를 이웃 쪽으로 조금 · 긴 물결은 거의 그대로) */
            double l = 0; int k = 0; if (i > 0) { l += V[c - 1]; k++; } if (i < gx - 1) { l += V[c + 1]; k++; } if (j > 0) { l += V[c - gx]; k++; } if (j < gz - 1) { l += V[c + gx]; k++; }
            F->hn[c] = V[c] + kv * (l - k * V[c]);
        }
        memcpy(V, F->hn, sizeof(double) * gx * gz);
        for (int c = 0; c < gx * gz; c++) H[c] += dt * V[c];
    }
}
double TW_B = 0, TW_R = 0;   /* tra.setTerrainWater (부력 몫 · 끌림 몫 · 0 ~ 1 · 기본 0 = 힘 없음) */
static void flvForces(Flu *F, int nb, double h) {   /* visual 액체 (지형 물) → 몸: 평평한 수면 아래 몫만큼 부력 + 끌림 (물결 · 튐 없음 · 1 = height 방식과 같은 세기) */
    double g = BOX_G * boxGrav, L = flhLevel(F);
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j]; if (k->skip || k->im <= 0) continue; double e[3]; flhExt(k, e);
        if (k->c[1] - e[1] > L || k->c[1] + e[1] < F->y0 - F->sp) continue;
        if (k->c[0] + e[0] < F->fx0 || k->c[0] - e[0] > F->fx0 + F->fw || k->c[2] + e[2] < F->fz0 || k->c[2] - e[2] > F->fz0 + F->fd) continue;
        double fr = 0, all = 0; int N = 6;
        for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) {
            double px = k->c[0] + ((x + 0.5) / N * 2 - 1) * e[0], pz = k->c[2] + ((z + 0.5) / N * 2 - 1) * e[2], lo, hi;
            if (!flhChord(k, px, pz, &lo, &hi)) continue; all += hi - lo;
            if (!flhIn(F, px, pz)) continue;
            double u = fmin(hi, L) - fmax(lo, F->y0 - F->sp); if (u > 0) fr += u;
        }
        if (all <= 0 || fr <= 0) continue;
        fr /= all;
        double V = k->ball ? 4.0 / 3 * M_PI * k->rad * k->rad * k->rad : 8 * k->h[0] * k->h[1] * k->h[2], *bv = k->o->m3->bvel;
        if (TW_B > 0) { double b0 = bv[1]; bv[1] += TW_B * F->dens * V * fr * g * k->im * h;
            double cap = sqrt(2 * fabs(g) * TW_B * fr * 2 * e[1]); if (bv[1] > cap) bv[1] = fmax(b0, cap); }   /* 떠오르는 빠르기 상한 (잠긴 깊이만큼) */
        if (TW_R > 0) { double dr = 1 - exp(-h * TW_R * 15 * (1 + 4 * F->visc) * fr * F->dens * V * k->im);   /* 1 = 걸쭉함 (나무 상자 ≈ 0.3 m/s 로 가라앉음 · 무거울수록 빨리) */
            bv[0] -= bv[0] * dr; bv[1] -= bv[1] * dr; bv[2] -= bv[2] * dr;
            M3 *m = k->o->m3; if (m->brot) { double q = exp(-h * 2 * TW_R * fr * (0.5 + F->visc)); for (int a = 0; a < 3; a++) m->bw[a] *= q; } }
    }
}
static void flvRipples(Flu *F, int nb, double h) {   /* visual: 몸이 수면을 지나면 (들어감 · 나옴 · 걸쳐 옆으로 움직임) 그 자리에 둥근 물결 하나 (보이기만 · 몸은 그대로) */
    double L = flhLevel(F), cw = fmin(1.2, sqrt(BOX_G * fmax(0.01, L - F->y0))); F->rpt -= h;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j]; if (k->skip) continue; double e[3]; flhExt(k, e); if (!flhIn(F, k->c[0], k->c[2])) continue;
        double *bv = k->o->m3->bvel, vy = bv[1], bot = k->c[1] - e[1], top = k->c[1] + e[1], vh = sqrt(bv[0] * bv[0] + bv[2] * bv[2]), amp = 0;
        if ((bot < L && bot - vy * h >= L) || (top > L && top - vy * h <= L)) amp = fmin(0.05, 0.025 * fabs(vy) * fmin(k->rad, 0.5));
        else if (bot < L && top > L && vh > 0.3 && F->rpt <= 0) { amp = fmin(0.02, 0.01 * vh * fmin(k->rad, 0.5)); F->rpt = 0.15; }
        if (amp < 0.002) continue;
        int q = F->nrp; if (q >= 16) { double old = 1e30; q = 0; for (int r = 0; r < 16; r++) if (F->rp[r][2] < old) { old = F->rp[r][2]; q = r; } } else F->nrp++;
        F->rp[q][0] = k->c[0]; F->rp[q][1] = k->c[2]; F->rp[q][2] = F->tv; F->rp[q][3] = amp * (1 - 0.7 * F->visc); F->rp[q][4] = cw;
    }
}
/* 물에 꽂힌 물줄기 (잠긴 제트): 수면을 지나면서 바로 물이 되지 않고 물속으로 파고들며
   둘레 물에 끌려 느려지고 (끌림 τ 0.07 초 · 끈적일수록 빨리) 옆으로 퍼짐 (잃은 빠르기의 0.35) → 느려지거나 (0.3 m/s) 바닥에 닿으면 그 자리에서 물이 됨
   들어가는 순간: 운동량 q·v / (칸 넓이 · 깊이) 로 그 자리를 누름 + 거품 — 수면에서 한꺼번에 합쳐져 위에 뭉치던 것 (JDH_NOPLUNGE=1 끔) */
static void flhImpact(Flu *F, const double *x, const double *v, int stream) {
    double q = F->sp * F->sp * F->sp, ca = F->cx * F->cz; int c = flhCol(F, x[0], x[2]), ix = c % F->gx, jz = c / F->gx;
    static double RK = -1; if (RK < 0) { const char *e = getenv("JDH_RIPPLE"); RK = e ? atof(e) : 2.5; }   /* 물줄기가 끌고 들어간 공기 · 둘레 물까지 함께 밀리는 몫 */
    double Dp = fmax(F->hh[c] + F->vol / (F->fw * F->fd), 2 * F->sp), vs2 = fmin(8.0, fmax(0, -v[1])), dv = -fmin(0.6 * RK, RK * q * vs2 / (ca * Dp));
    {   /* 실제 물줄기가 때리는 힘은 일정하지 않고 떨림 (난류 · 끌려 들어간 공기 방울) → 누르는 세기를 초당 ≈ 7 번 출렁이게 (+ 방울마다 흔들림) 해서 그 자리에서 둥근 물결이 계속 퍼져 나감 (JDH_STEADYJET=1 끔) */
        static int steady = -1; if (steady < 0) steady = getenv("JDH_STEADYJET") != NULL;
        if (!steady) { unsigned hs = (unsigned)(F->tv * 1000.0) * 2654435761u ^ (unsigned)(x[0] * 9973.0) * 40503u; double rn = (hs & 0xffff) / 65535.0;
            double fl = 1 + 0.75 * sin(6.283185307 * 7.0 * F->tv) + 0.45 * sin(6.283185307 * 11.3 * F->tv + 1.7) + 0.2 * (rn - 0.5); dv *= fl < 0 ? 0 : fl; }
        /* 때리는 자리 · 세기를 기억 → 그림 (flhMesh) 이 그 자리를 가운데로 하는 잔물결 고리를 수면에 더함 */
        if (stream) {   /* 이어진 물줄기만 (튀었다 다른 곳에 떨어지는 방울이 섞이면 고리 가운데가 물줄기에서 벗어났음) */
            double wq = fmin(1, q * vs2 / (ca * 0.02)); if (F->ja < 1e-6) { F->jx = x[0]; F->jz = x[2]; } else { F->jx += (x[0] - F->jx) * 0.3; F->jz += (x[2] - F->jz) * 0.3; }
            F->ja = fmin(1, F->ja + 0.06 * wq); F->jt = F->tv; }
    }
    {   /* 가운데 둘레 (반지름 2.5 칸) 를 고르게 누르고 그 바깥 고리를 올림 (합 0) — 한 칸만 누르고 네 이웃을 올리면 닿는 자리에 뾰족한 혹이 생겼음 */
        double wd[7][7], wu[7][7], sd = 0, su = 0;
        for (int b = -3; b <= 3; b++) for (int a = -3; a <= 3; a++) { int i2 = ix + a, j2 = jz + b; double r = sqrt((double)(a * a + b * b)); int in = i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz;
            wd[b + 3][a + 3] = in && r <= 1.2 ? (1 - r / 1.5) : 0; wu[b + 3][a + 3] = in && r > 1.2 && r <= 2.6 ? 1 - fabs(r - 1.9) / 0.8 : 0; sd += wd[b + 3][a + 3]; su += wu[b + 3][a + 3]; }
        if (sd > 0 && su > 0) for (int b = -3; b <= 3; b++) for (int a = -3; a <= 3; a++) { int cc = ix + a + (jz + b) * F->gx;
            if (wd[b + 3][a + 3] > 0) F->hv[cc] += dv * wd[b + 3][a + 3] / sd; if (wu[b + 3][a + 3] > 0) F->hv[cc] -= dv * wu[b + 3][a + 3] / su; }
        /* 물줄기 압력: 운동량 q·v 를 누르는 넓이 · g 로 나눈 수두를 쌓고 (0.1 초에 1/e 로 빠짐)
           SWE 의 기울기가 (수면 + 압력 수두) 를 쓰므로 계속 붓는 동안 그 자리가 오목하게 파이고 둘레가 솟은 채로 유지됨 (깊이 ≤ 물 깊이 × 0.5 · 2.5 cm) — JDH_NOJETP=1 끔 */
        static int nojp = -1; if (nojp < 0) nojp = getenv("JDH_NOJETP") != NULL;
        if (F->hq && !nojp && sd > 0) { double g = BOX_G * fabs(boxGrav); if (g < 1e-6) g = 9.8; static double JK = -1; if (JK < 0) { const char *e = getenv("JDH_JETP"); JK = e ? atof(e) : 1.0; } double Ad = sd * ca, dq = JK * q * vs2 / (Ad * g), cap = fmin(0.003, 0.3 * Dp);   /* 실제 물줄기 밑은 몇 mm 만 파임 (2.5 cm 이면 앞쪽 둔덕이 물줄기 끝을 가려 물줄기가 고리 뒤에 꽂혀 보였음) */
            for (int b = -3; b <= 3; b++) for (int a = -3; a <= 3; a++) if (wd[b + 3][a + 3] > 0) { int cc = ix + a + (jz + b) * F->gx; F->hq[cc] = fmin(cap * wd[b + 3][a + 3] / wd[3][3], F->hq[cc] + dq * wd[b + 3][a + 3]); } }
    }
    if (F->hf && F->ofm > 0 && vs2 > 0.6) { double fa = F->ofm * (vs2 - 0.6) * q / ca * 0.12;   /* 엷은 기포만 (흰 덩어리로 보이던 것) */
        for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { int i2 = ix + a, j2 = jz + b; if (i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz) F->hf[i2 + j2 * F->gx] += fa * (a || b ? 0.5 : 1); } }
}
static int flhPlunge(Flu *F, int i, double *x, double *v, double S, double h) {   /* 1 = 아직 물속을 지나는 중 (물이 되지 않음) */
    static int off = -1; if (off < 0) off = getenv("JDH_NOPLUNGE") != NULL; if (off) return 0;
    if (F->nn[i] != 7) { flhImpact(F, x, v, F->nn[i] == 5); F->nn[i] = 7; F->slp[i] = 0; }
    double k = 1 - exp(-h / (0.07 / (1 + 4 * F->visc))), dvy = -v[1] * k;
    unsigned hs = (unsigned)i * 2654435761u ^ (unsigned)(F->tv * 613.0) * 40503u; double an = (hs & 0xffff) / 65535.0 * 6.2832;
    for (int a = 0; a < 3; a++) v[a] -= v[a] * k;
    v[0] += cos(an) * dvy * 0.35; v[2] += sin(an) * dvy * 0.35;
    double sp2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    if (sp2 < 0.09 || x[1] < F->y0 + 1.2 * F->sp || ++F->slp[i] > 240) return 0;
    if (v[1] > -0.05) v[1] = -0.05;   /* 바깥 if (v[1] ≤ 0) 를 지나게 */
    return 1;
}
static void flhParts(Flu *F, int nb, double h) {   /* 높이장 위의 물줄기 · 물방울: 떨어지다 몸에 막히고, 바닥 넓이 안에서 수면에 닿으면 물이 됨 (밖에서 오래 멈춰 있으면 사라짐) */
    double g = BOX_G * boxGrav, q = F->sp * F->sp * F->sp, ca = F->cx * F->cz, pr = 0.5 * F->sp, ev = 0, mp = F->dens * q; int w = 0;
    for (int i = 0; i < F->n; i++) {
        double *x = &F->x[i * 3], *v = &F->v[i * 3]; v[1] -= g * h; for (int a = 0; a < 3; a++) x[a] += v[a] * h; int land = 0;
        for (int j = 0; j < nb; j++) {
            BCache *k = &BCC[j]; if (k->skip) continue; double nr[3], dep;
            if (!pbHitC(k, x, pr, nr, &dep)) {   /* 모서리를 막 넘음 (면에서 반 칸 안): 면 쪽으로 당겨 옆면을 따라 흐름 */
                if (pbHitC(k, x, pr + F->sp * 0.5, nr, &dep) && nr[1] < 0.3 && nr[1] > -0.3) for (int a = 0; a < 3; a += 2) v[a] -= nr[a] * g * h * 0.6;
                continue;
            }
            double *bv = k->o->m3->bvel, vn = 0; for (int a = 0; a < 3; a++) { x[a] += nr[a] * dep; vn += (v[a] - bv[a]) * nr[a]; }
            if (vn < 0) {
                for (int a = 0; a < 3; a++) v[a] -= nr[a] * vn * 1.2;
                if (k->im > 0 && !ARCADE) {   /* 물줄기 · 물방울이 몸을 때림 → 몸도 그만큼 밀림 (운동량: 방울 질량 = 액체 밀도 × 간격³ · 되튐 0.2 · 한 방울에 0.5 m/s 까지) */
                    double dvb = fmin(0.5, mp * -vn * 1.2 * k->im); for (int a = 0; a < 3; a++) bv[a] -= nr[a] * dvb;
                }
            }
            for (int a = 0; a < 3; a++) v[a] *= 0.97;
            if (nr[1] > 0.3) land = 1;
            if (nr[1] > 0.3) {   /* 몸 위에 내려앉음 → 몸 가운데에서 바깥쪽으로 천천히 미끄러짐 (예전: 몸 위에 쌓여 탑처럼 솟음 · 수은 물줄기) · 빠르기 0.6 까지 (빠르면 모서리에서 옆으로 날아감) */
                double dx = x[0] - k->o->pos[0], dz = x[2] - k->o->m3->z, L = hypot(dx, dz);
                if (L < 1e-6) { dx = cos(i * 2.39996); dz = sin(i * 2.39996); L = 1; }
                for (int a = 0; a < 3; a += 2) v[a] += (a ? dz : dx) / L * g * h * 0.8;
                double hs = hypot(v[0] - bv[0], v[2] - bv[2]); if (hs > 0.6) { double r = 0.6 / hs; v[0] = bv[0] + (v[0] - bv[0]) * r; v[2] = bv[2] + (v[2] - bv[2]) * r; }
            } else if (nr[1] > -0.3) {   /* 옆면: 면을 타고 흘러내림 (옆으로 가는 빠르기는 크게 줄이고 면 쪽으로 살짝 당김) */
                for (int a = 0; a < 3; a += 2) v[a] = bv[a] + (v[a] - bv[a]) * 0.8 - nr[a] * g * h * 0.3;
            }
        }
        int gone = x[1] < -60; double mg = fmax(0.1, 2 * fmax(F->cx, F->cz));   /* 바닥 넓이 둘레 2 칸 (≥ 0.1) 도 안으로 (액체와 벽 사이 틈에 물방울이 고여 남던 것 → 가장자리 칸의 물이 됨) */
        if (!gone && F->nn[i] != 3 && x[0] >= F->fx0 - mg && x[0] <= F->fx0 + F->fw + mg && x[2] >= F->fz0 - mg && x[2] <= F->fz0 + F->fd + mg && v[1] <= 0) {
            double S = F->emode == FM_HEIGHT ? F->y0 + (ENVON("JDH_OLDMERGE") ? flhS(F, x[0], x[2]) : fmin(flhS(F, x[0], x[2]), flhSmooth(F, F->hh, x[0], x[2]) + flhSmooth(F, F->hp, x[0], x[2]))) + F->hg : flhLevel(F);   /* 그려진 수면 (매끈하게 한 것) 아래로 들어간 뒤에 합침 — 물줄기 끝이 수면 위에서 끊겨 보이던 것 */
            double vs = -v[1]; unsigned hs = (unsigned)i * 2654435761u ^ (unsigned)(F->tv * 977.0) * 40503u ^ (unsigned)F->n * 2246822519u; double u1 = (hs & 0xffff) / 65535.0, u2 = ((hs >> 16) & 0xffff) / 65535.0;
            if (x[1] <= S && F->emode == FM_HEIGHT && F->nn[i] != 1 && vs > 1.2 && u1 < fmin(0.55, (vs - 1.2) * 0.3) * (1 - 0.85 * fmin(1, F->visc)) * (F->nn[i] == 5 && !ENVON("JDH_OLDSTREAM") ? fluDropK() : fmin(1, F->sp / 0.07))) {   /* 이어진 물줄기도 튐 — 방울은 실제 크기 (mm) 로 따로 그림 (fluDrops) */   /* 튀는 몫은 입자 크기에 비례 (작은 세면대에서 2 cm 입자가 왕관처럼 튀면 물줄기 끝에 혹이 생겼음 · 실제 물방울은 mm) */   /* 물줄기가 수면을 세게 때림 → 일부는 물방울로 튀어 오름 (왕관처럼 바깥 · 위로 · 빠를수록 많이 · 끈적이면 적게) · 다시 떨어지면 물이 됨 (양 그대로) */
                double an = u2 * 6.2832, out = vs * (0.18 + 0.22 * u1 / 0.55), up = vs * (0.22 + 0.28 * u2);
                v[0] = v[0] * 0.3 + cos(an) * out; v[2] = v[2] * 0.3 + sin(an) * out; v[1] = up; x[1] = S + 0.3 * F->sp; F->nn[i] = 1; F->slp[i] = 0;
                int c = flhCol(F, x[0], x[2]), ix = c % F->gx, jz = c / F->gx, nn = 0, nb4[4]; double dv = fmin(3, vs) * 0.02;   /* 때린 자리는 살짝 꺼지고 이웃은 그만큼 오름 (합 0 · 부피 그대로) */
                if (ix > 0) nb4[nn++] = c - 1; if (ix < F->gx - 1) nb4[nn++] = c + 1; if (jz > 0) nb4[nn++] = c - F->gx; if (jz < F->gz - 1) nb4[nn++] = c + F->gx;
                if (nn) { F->hv[c] -= dv; for (int u = 0; u < nn; u++) F->hv[nb4[u]] += dv / nn; }
            } else
            if (x[1] <= S && F->emode == FM_HEIGHT && !ENVON("JDH_OLDMERGE") && (ENVON("JDH_NOPLUNGE") ? x[1] > S - 5.0 * F->sp : flhPlunge(F, i, x, v, S, h))) {   /* 수면 아래 한 칸까지는 그대로 (빠르기 그대로 · 느리게 하면 수면 위에 혹처럼 쌓였음) → 그림에서 수면으로 스며들어 녹아듦 (닿는 순간 사라지던 것) */
            } else
            if (x[1] <= S) {   /* 물이 됨 */
                F->vol += q; gone = 1;
                if (F->emode == FM_HEIGHT) {   /* 그 칸 둘레 3 × 3 에 부피 (한 칸에 몰면 칸마다 뾰족하게 솟음) */
                    int c = flhCol(F, x[0], x[2]), ix = c % F->gx, jz = c / F->gx; int nearB = 0;
                    for (int b = -1; b <= 1 && !nearB; b++) for (int a = -1; a <= 1; a++) { int i2 = ix + a, j2 = jz + b; if (i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz && F->hd[i2 + j2 * F->gx] > 0) { nearB = 1; break; } }
                    if (nearB) { ev += q; goto merged; }   /* 몸 밑 · 바로 옆 칸 (몸을 타고 흘러내린 물): 물 전체에 고루 — 그 칸에 쌓이면 수면이 몸 둘레에만 솟아 무거운 액체 (수은) 에서 몸이 튀어 오름 */
                    static int oldPile = -1; if (oldPile < 0) oldPile = getenv("JDH_OLDPILE") != NULL;
                    if (oldPile) {   /* 떨어진 물은 먼저 그 자리에 쌓임 (hp · 둥근 둔덕 · 반지름 ≈ 0.12) → flhPile 이 천천히 물결 장으로 풂: 물줄기가 떨어지는 곳이 가장 높음
                           가운데는 떨어진 빠르기만큼 덜 쌓임 (물줄기 힘이 누름 · 4 m/s 에서 가운데 몫 절반) */
                        int R = (int)ceil(fmax(0.06, 1.7 * F->sp) / fmin(F->cx, F->cz)); if (R < 2) R = 2; if (R > 6) R = 6;
                        double Rr = R + 0.5, pc = fmin(0.95, -v[1] / 3), W[13][13], sw = 0;
                        for (int b = -R; b <= R; b++) for (int a = -R; a <= R; a++) {
                            double r2 = (a * a + b * b) / (Rr * Rr), w = r2 < 1 ? (1 - r2) * (1 - r2) * (1 - pc * exp(-r2 * 8)) : 0; int i2 = ix + a, j2 = jz + b;
                            if (i2 < 0 || j2 < 0 || i2 >= F->gx || j2 >= F->gz) w = 0; W[b + R][a + R] = w; sw += w;
                        }
                        if (sw <= 0) F->hp[c] += q / ca; else for (int b = -R; b <= R; b++) for (int a = -R; a <= R; a++) if (W[b + R][a + R] > 0) F->hp[ix + a + (jz + b) * F->gx] += W[b + R][a + R] / sw * q / ca;
                    }   /* 둔덕을 쌓지 않음: 부피는 물 전체 (vol) 로 · 떨어진 힘 (아래 운동량) 이 그 자리를 오목하게 누르고 둘레로 물결 — 실제 물줄기 밑은 솟지 않고 파임 */
                    /* 운동량: 방울 (부피 q · 빠르기 vs) 이 칸의 물기둥 (넓이 ca × 깊이 D) 을 누름 → 수면 빠르기 −q·vs / (ca·D) · 이웃은 그만큼 올림 (합 0 = 부피 그대로) — 예전 고정 0.03 × 빠르기 */
                    double Dp = fmax(F->hh[c], 2 * F->sp), vs2 = fmin(8.0, fmax(0, -v[1])), dv = getenv("JDH_OLDWAVE") ? fmax(-3, v[1]) * 0.03 : -fmin(0.6, q * vs2 / (ca * Dp));
                    int nn = 0, nb4[4];
                    if (ix > 0) nb4[nn++] = c - 1; if (ix < F->gx - 1) nb4[nn++] = c + 1; if (jz > 0) nb4[nn++] = c - F->gx; if (jz < F->gz - 1) nb4[nn++] = c + F->gx;
                    if (F->nn[i] == 7) { dv = 0; vs2 = 0; }   /* 잠긴 물줄기: 들어갈 때 이미 누름 */
                    if (nn) { F->hv[c] += dv; for (int u = 0; u < nn; u++) F->hv[nb4[u]] -= dv / nn; }
                    if (F->hf && F->ofm > 0 && vs2 > 0.6) {   /* 거품: 떨어진 물이 공기를 끌고 들어감 (빠를수록 · 둘레 3 × 3) */
                        double fa = F->ofm * (vs2 - 0.6) * q / ca * 0.45;
                        for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { int i2 = ix + a, j2 = jz + b; if (i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz) F->hf[i2 + j2 * F->gx] += fa * (a || b ? 0.5 : 1); }
                    }
                    merged:;
                } else if (F->rpt <= 0 && F->nrp < 16) { double *r = F->rp[F->nrp++]; r[0] = x[0]; r[1] = x[2]; r[2] = F->tv; r[3] = 0.008; r[4] = 0.8; F->rpt = 0.12; }
            } else {   /* 수면 위 (몸 위 등) 에서 0.5 초 넘게 멈춤 → 그 칸의 물이 됨 (쌓여 남지 않게 · 양 그대로) */
                double s2 = dot3g(v, v); if (s2 < 0.04) { if (++F->slp[i] > 30) { gone = 1; F->vol += q; ev += q; } } else F->slp[i] = 0;
            }
        } else if (!gone && F->nn[i] == 3) {   /* 넘친 물: 바닥 (몸 윗면) 에 닿은 지 0.4 초 → 사라짐 (양은 이미 뺐음) */
            if (land) { F->slp[i]++; v[0] *= 0.85; v[2] *= 0.85; } if (F->slp[i] > 24) gone = 1;   /* 바닥에서는 멀리 미끄러지지 않음 */
        } else if (!gone) {   /* 밖에서 멈춤 1.5 초: 물줄기는 쏟아진 것 (사라짐) · 튄 물방울은 가장 가까운 칸으로 돌아옴 (양이 줄지 않게) */
            double s2 = dot3g(v, v); if (s2 < 0.09) { if (++F->slp[i] > 90) { gone = 1; if (F->nn[i] == 1) { F->vol += q; ev += q; } } } else F->slp[i] = 0;
        }
        if (!gone && seaSwallow(x, v)) gone = 1;   /* 바다 · 호수에 떨어짐 → 큰 물에 섞임 */
        if (gone) continue;
        if (w != i) { memcpy(&F->x[w * 3], x, sizeof(double) * 3); memcpy(&F->v[w * 3], v, sizeof(double) * 3); F->slp[w] = F->slp[i]; F->nn[w] = F->nn[i]; } w++;
    }
    F->n = w;
    if (ev > 0 && F->emode == FM_HEIGHT) { int G = F->gx * F->gz; double d = ev / (ca * G); for (int c = 0; c < G; c++) F->hh[c] += d; }   /* 멈춰서 물이 된 방울은 물 전체에 고루 (한 칸에 몰면 뾰족하게 솟고, 몸 밑 칸이면 몸을 띄움) */
    if (F->nrp) { int r = 0; for (int s = 0; s < F->nrp; s++) if (F->tv - F->rp[s][2] < 3) { if (r != s) memcpy(F->rp[r], F->rp[s], sizeof F->rp[0]); r++; } F->nrp = r; }   /* 다 잦아든 둥근 물결은 뺌 */
}
static double flhRimAt(int nb, double x, double z, double S, double fl) {   /* (x, z) 세로줄의 둑 높이: 수면 S 아래까지 내려오고 윗면이 액체 바닥 fl 보다 높은 몸 (바닥 몸은 둑이 아님) 가운데 가장 높은 윗면 (없으면 −∞) */
    double r = -1e30, lo, hi;
    for (int j = 0; j < nb; j++) { BCache *k = &BCC[j]; if (k->skip) continue; if (flhChord(k, x, z, &lo, &hi) && lo < S && hi > fl && hi > r) r = hi; }
    return r;
}
static void flhSpill(Flu *F, int nb, double h) {   /* 흘러넘침: 가장자리 칸 수면이 바깥 둑 (그 자리의 몸 윗면) 보다 높으면 넘친 만큼 (보 공식 · 0.6 × 폭 × d × √(g d)) 덜어 둑 너머로 물방울을 냄
                                                       둑이 될 몸이 없는 가장자리는 예전처럼 보이지 않는 벽 (넘치지 않음) · 넘친 물방울 (nn = 3 · 그림 상자에 들어감) 은 다시 이 물이 되지 않음 (몸 윗면 (바닥) 에 닿고 0.4 초 뒤 사라짐) */
    int gx = F->gx, gz = F->gz, ne = 2 * (gx + gz); if (!F->spa || !nb) return;
    double g = BOX_G * fabs(boxGrav), q = F->sp * F->sp * F->sp, ca = F->cx * F->cz, st = 0.5 * fmin(F->cx, F->cz), reach = fmax(0.3, 4 * fmax(F->cx, F->cz));
    for (int e = 0; e < ne; e++) {
        int s = e < gx ? 0 : e < 2 * gx ? 1 : e < 2 * gx + gz ? 2 : 3, t = s == 0 ? e : s == 1 ? e - gx : s == 2 ? e - 2 * gx : e - 2 * gx - gz;
        int i = s < 2 ? t : (s == 2 ? 0 : gx - 1), j = s < 2 ? (s == 0 ? 0 : gz - 1) : t, c = i + j * gx;
        double ox = s == 2 ? -1 : s == 3 ? 1 : 0, oz = s == 0 ? -1 : s == 1 ? 1 : 0, S = F->y0 + F->hh[c] + F->hp[c] + F->hg;
        double px = s < 2 ? F->fx0 + (i + 0.5) * F->cx : (s == 2 ? F->fx0 : F->fx0 + F->fw), pz = s < 2 ? (s == 0 ? F->fz0 : F->fz0 + F->fd) : F->fz0 + (j + 0.5) * F->cz;
        double rim = -1e30, d0 = 0;
        for (double d = st; d <= reach && rim < -1e29; d += st) { rim = flhRimAt(nb, px + ox * d, pz + oz * d, S, F->y0 + 0.5 * F->sp); d0 = d; }   /* 가장자리 바깥에서 가장 가까운 둑 */
        if (rim < -1e29 || S <= rim) continue;
        double dh = S - rim, Lw = s < 2 ? F->cx : F->cz, dv = fmin(0.6 * Lw * dh * sqrt(g * dh) * h, 0.5 * dh * ca);
        if (dv > F->hh[c] * ca) dv = fmax(0, F->hh[c] * ca);
        F->hh[c] -= dv / ca; F->vol -= dv; F->spa[e] += dv;
        if (F->spa[e] < q) continue;
        double d1 = d0; while (d1 < d0 + 2 && flhRimAt(nb, px + ox * d1, pz + oz * d1, rim + 1e-6 + F->sp, F->y0 + 0.5 * F->sp) >= rim - F->sp) d1 += st;   /* 둑 바깥 끝 */
        double vo = 0.15 + 0.6 * sqrt(g * dh);   /* 둑을 넘는 빠르기 (얕게 넘치면 벽을 타고 흐르듯) */
        while (F->spa[e] >= q) {
            F->spa[e] -= q; if (F->n >= FLU_MAX) continue;   /* 입자 한도: 넘친 물은 그냥 사라짐 */
            fluGrow(F, F->n + 1); int n = F->n++; F->spn++; double u = ((F->spn * 2654435761u) >> 8 & 1023) / 1023.0 - 0.5;
            double *x = &F->x[n * 3], *v = &F->v[n * 3];
            x[0] = px + ox * (d1 + 0.5 * F->sp) + (s < 2 ? u * F->cx : 0); x[1] = rim + 0.5 * F->sp; x[2] = pz + oz * (d1 + 0.5 * F->sp) + (s < 2 ? 0 : u * F->cz);
            v[0] = ox * vo; v[1] = 0; v[2] = oz * vo; F->slp[n] = 0; F->nn[n] = 3;
        }
    }
}
static void flhPile(Flu *F, double h) {   /* 쌓인 물 hp → 물결 장 hh (0.35 초에 1/e · 끈적일수록 느림 · 한 칸 높이 0.12 를 넘는 몫은 바로) */
    double k = 1 - exp(-h / (0.35 * (1 + 3 * F->visc))), cap = 0.12; int G = F->gx * F->gz;
    for (int c = 0; c < G; c++) { double p = F->hp[c]; if (p == 0) continue; double t = p * k; if (p - t > cap) t = p - cap; F->hp[c] -= t; F->hh[c] += t; }
}
/* 거품: 떨어진 물 · 튄 곳 · 빠르게 오르내리는 수면 (부서지는 물결) 에서 생겨, 물 흐름 (SWE 빠르기) 을 따라 떠가며
   터져 사라짐 (물 ≈ 2 초에 1/e · 머티리얼마다 다름) — 그림은 수면 꼭짓점을 희게 (JDH_NOFOAM=1 끔) */
static void flhFoam(Flu *F, double h) {
    if (F->ja > 0) { F->ja *= exp(-h / 0.12); if (F->ja < 1e-4) F->ja = 0; }   /* 물줄기가 멈추면 고리도 0.1 초 남짓에 잦아듦 */
    if (!F->hf || F->ofm <= 0) return; static int off = -1; if (off < 0) off = getenv("JDH_NOFOAM") != NULL; if (off) { memset(F->hf, 0, sizeof(double) * F->gx * F->gz); return; }
    int gx = F->gx, gz = F->gz, n = gx * gz; double cx = F->cx, cz = F->cz, *Q = F->hn;   /* hn 은 걸음 사이에 비어 있음 (그림 때만 씀) */
    for (int c = 0; c < n; c++) { double vz = fabs(F->hv[c]); if (vz > 0.25) F->hf[c] += F->ofm * (vz - 0.25) * h * 1.6; }   /* 빠르게 솟는 수면 = 부서짐 */
    for (int j = 0; j < gz; j++) for (int i = 0; i < gx; i++) {   /* 떠감: 칸 가운데 빠르기로 거꾸로 따라가 읽음 (반 라그랑주) */
        double u = F->su ? 0.5 * (F->su[i + j * (gx + 1)] + F->su[i + 1 + j * (gx + 1)]) : 0, w = F->sw ? 0.5 * (F->sw[i + j * gx] + F->sw[i + (j + 1) * gx]) : 0;
        double px = i - u * h / cx, pz = j - w * h / cz; if (px < 0) px = 0; if (pz < 0) pz = 0; if (px > gx - 1) px = gx - 1; if (pz > gz - 1) pz = gz - 1;
        int i0 = (int)px, j0 = (int)pz, i1 = i0 + 1 < gx ? i0 + 1 : i0, j1 = j0 + 1 < gz ? j0 + 1 : j0; double tx = px - i0, tz = pz - j0;
        Q[i + j * gx] = (F->hf[i0 + j0 * gx] * (1 - tx) + F->hf[i1 + j0 * gx] * tx) * (1 - tz) + (F->hf[i0 + j1 * gx] * (1 - tx) + F->hf[i1 + j1 * gx] * tx) * tz;
    }
    double dk = exp(-h / (2.0 * F->ofm + 0.2)), df = 0.06;   /* 터짐 · 조금 퍼짐 */
    for (int j = 0; j < gz; j++) for (int i = 0; i < gx; i++) { int c = i + j * gx; double s = 0; int k = 0;
        if (i > 0) { s += Q[c - 1]; k++; } if (i < gx - 1) { s += Q[c + 1]; k++; } if (j > 0) { s += Q[c - gx]; k++; } if (j < gz - 1) { s += Q[c + gx]; k++; }
        double v = Q[c] + (k ? df * (s / k - Q[c]) : 0); v *= dk; F->hf[c] = v > 1.5 ? 1.5 : v < 0 ? 0 : v; }
}
static void flhSub(Flu *F, Obj **B, int nb, double h) {   /* height · visual 의 한 걸음 (1/60 초) */
    F->tv += h; fluPourSpawn(F, h);
    if (F->emode == FM_HEIGHT) { flhDisplace(F, B, nb, h); if (!ARCADE) flhForces(F, B, nb, h); flhSpill(F, nb, h); flhPile(F, h);   /* ARCADE: 물이 몸을 안 밂 (몸이 물결을 만드는 것은 그대로) */  flhWave(F, h); }
    else { if (F->mode == FM_VIS && (TW_B > 0 || TW_R > 0) && !ARCADE) flvForces(F, nb, h); flvRipples(F, nb, h); }
    flhParts(F, nb, h);
    if (F->emode == FM_HEIGHT) flhFoam(F, h);
}
static void fluTri(Flu *F, int *nt, const double *a, const double *b, const double *c, const double *want) {   /* 삼각형 하나 (앞면이 want 쪽으로) */
    double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, n[3]; cross3(e1, e2, n);
    if (dot3g(n, want) < 0) { const double *t = b; b = c; c = t; }
    fluCap(F, *nt + 1); double (*o)[3] = F->md->v + (long)*nt * 3; const double *p[3] = {a, b, c};
    for (int q = 0; q < 3; q++) for (int k = 0; k < 3; k++) o[q][k] = p[q][k] - F->P[k];
    { double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, m[3]; cross3(e1, e2, m); double l = sqrt(dot3g(m, m)); if (l < 1e-12) l = 1;
      float *N = F->md->p[0].nrm[*nt]; for (int q = 0; q < 3; q++) for (int k = 0; k < 3; k++) N[q * 3 + k] = (float)(m[k] / l); }
    F->md->p[0].fm[*nt][0] = F->md->p[0].fm[*nt][1] = F->md->p[0].fm[*nt][2] = 0;
    (*nt)++;
}
/* 수면 삼각형: 꼭짓점마다 법선 (물결 기울기 · 반사가 물결을 따라 흐름) + 거품 */
static void fluTriS(Flu *F, int *nt, const double *a, const double *b, const double *c, const double *na, const double *nb_, const double *nc, double fa, double fb, double fc) {
    double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, n[3]; cross3(e1, e2, n);
    if (n[0] * (na[0] + nb_[0] + nc[0]) + n[1] * (na[1] + nb_[1] + nc[1]) + n[2] * (na[2] + nb_[2] + nc[2]) < 0) { const double *t = b; b = c; c = t; t = nb_; nb_ = nc; nc = t; double f = fb; fb = fc; fc = f; }   /* 앞면 = 꼭짓점 법선 쪽 */
    fluCap(F, *nt + 1); double (*o)[3] = F->md->v + (long)*nt * 3; const double *p[3] = {a, b, c}, *nn[3] = {na, nb_, nc}; double ff[3] = {fa, fb, fc};
    float *N = F->md->p[0].nrm[*nt], *Fm = F->md->p[0].fm[*nt];
    for (int q = 0; q < 3; q++) { for (int k = 0; k < 3; k++) { o[q][k] = p[q][k] - F->P[k]; N[q * 3 + k] = (float)nn[q][k]; } Fm[q] = (float)(ff[q] > 1 ? 1 : ff[q]); }
    (*nt)++;
}
static void flhMesh(Flu *F) {   /* height · visual 그림: 날고 있는 물방울 (등치면) + 수면 (곱게 나눈 격자) + 옆 네 면 + 바닥 */
    fluMesh(F); Model3 *md = F->md; int nt = md->p[0].ntri;
    fluStream(F, &nt); fluDrops(F, &nt); md->p[0].ntri = nt;
    if (F->vol <= 0 || F->fw <= 0 || F->fd <= 0) { md->nv = nt * 3; md->bbV = NULL; return; }
    int sx, sz;
    if (F->emode == FM_VIS) { double r = F->fw / F->fd; sx = r >= 1 ? 48 : (int)fmax(2, lround(48 * r)); sz = r >= 1 ? (int)fmax(2, lround(48 / r)) : 48; }
    else { int sub = (int)ceil(64.0 / (F->gx > F->gz ? F->gx : F->gz)); if (sub < 1) sub = 1; if (sub > 4) sub = 4; sx = F->gx * sub; sz = F->gz * sub; }
    static double *Y; static int cy; int nvx = (sx + 1) * (sz + 1); if (nvx > cy) { cy = nvx; Y = jb_realloc(Y, sizeof(double) * cy); }
    double y0 = F->y0, mn = y0 + 0.002;
    if (F->emode == FM_VIS) flvSurf(F, sx, sz, Y);
    else { for (int c = 0; c < F->gx * F->gz; c++) F->hn[c] = F->hh[c] + F->hp[c]; }   /* hn = 그림용 수면 (물결 + 쌓인 몫 · 걸음 사이에는 안 씀) */
    if (F->emode != FM_VIS) for (int j = 0; j <= sz; j++) for (int i = 0; i <= sx; i++) Y[i + j * (sx + 1)] = y0 + flhSmooth(F, F->hn, F->fx0 + F->fw * i / sx, F->fz0 + F->fd * j / sz) + F->hg;
    {   /* 물줄기가 때리는 자리의 잔물결 고리 — 모세관-중력파 (ω² = g·k + (σ/ρ)·k³ · 물 λ ≈ 4 cm → 약 7 Hz · 속도 0.27 m/s)
           높이 ∝ 세기 / √거리 · 점성으로 바깥에서 사라짐 · 가운데 (물줄기 굵기 안) 는 없음 — 거친 계산 격자 (≈ 1.4 cm) 로는 고리가 안 보여 그림에서 더함 (JDH_NORINGS=1 끔) */
        static int nor = -1; if (nor < 0) nor = getenv("JDH_NORINGS") != NULL;
        if (!nor && F->emode == FM_HEIGHT && F->ja > 1e-4) {
            double lam = 0.04, k = 6.283185307 / lam, g = 9.8, sg = 7.3e-5 * (F->ten > 0 ? F->ten / 0.45 : 1), om = sqrt(g * k + sg * k * k * k);
            double A = 0.0010 * F->ja * (1 - 0.8 * fmin(1, F->visc)), r0 = 0.6 * lam, rd = 0.22 * (1 - 0.7 * fmin(1, F->visc));
            for (int j = 0; j <= sz; j++) for (int i = 0; i <= sx; i++) { double x = F->fx0 + F->fw * i / sx - F->jx, z = F->fz0 + F->fd * j / sz - F->jz, r = sqrt(x * x + z * z);
                if (r < 0.25 * r0 || r > 4 * rd) continue; double w = (r < r0 ? (r - 0.25 * r0) / (0.75 * r0) : 1) * sqrt(r0 / fmax(r, r0)) * exp(-r / rd);
                Y[i + j * (sx + 1)] += A * w * sin(k * r - om * F->tv); }
        }
    }
    for (int c = 0; c < nvx; c++) if (Y[c] < mn) Y[c] = mn;
    if (F->emode == FM_HEIGHT && F->clar <= 0 && !ENVON("JDH_NOSTREAMCLIP")) {   /* 사실적 투명에서도 물속 물줄기를 남김 (잘라 낸 판 991dd6f 되돌림) */   /* 비치는 물 (setClarity) 이면 물속 물줄기도 보임 */   /* 물줄기 · 물방울 겉면 중 수면 아래 (물속) 삼각형은 버림 — 깊이 버퍼 없는 기본 그리기에서 물속 끝 (둥근 머리) 이 수면 위에 덧그려져 혹처럼 보였음 */
        int w = 0; Part3 *pt = &md->p[0];
        for (int k = 0; k < nt; k++) { double (*v)[3] = md->v + (long)k * 3; int below = 1;
            for (int q = 0; q < 3 && below; q++) { double x = v[q][0] + F->P[0], y = v[q][1] + F->P[1], z = v[q][2] + F->P[2];
                if (!flhIn(F, x, z) || y > y0 + flhSmooth(F, F->hn, x, z) + F->hg - 0.25 * F->sp) below = 0; }
            if (below) continue;
            if (w != k) { memcpy(md->v + (long)w * 3, v, sizeof(double) * 9); memcpy(pt->nrm[w], pt->nrm[k], sizeof(float) * 9); memcpy(pt->fm[w], pt->fm[k], sizeof(float) * 3); }
            w++; }
        nt = w; pt->ntri = nt;
    }
    double dn[3] = {0, -1, 0};
    #define FV(i, j, o) double o[3] = {F->fx0 + F->fw * (i) / sx, Y[(i) + (j) * (sx + 1)], F->fz0 + F->fd * (j) / sz}
    static int flatS = -1; if (flatS < 0) flatS = getenv("JDH_FLATWAVE") != NULL;
    double dx = F->fw / sx, dz = F->fd / sz;
    #define VN(i, j, o) double o[3]; { int i0_ = (i) > 0 ? (i) - 1 : (i), i1_ = (i) < sx ? (i) + 1 : (i), j0_ = (j) > 0 ? (j) - 1 : (j), j1_ = (j) < sz ? (j) + 1 : (j); \
        o[0] = flatS ? 0 : -(Y[i1_ + (j) * (sx + 1)] - Y[i0_ + (j) * (sx + 1)]) / ((i1_ - i0_) * dx); o[1] = 1; o[2] = flatS ? 0 : -(Y[(i) + j1_ * (sx + 1)] - Y[(i) + j0_ * (sx + 1)]) / ((j1_ - j0_) * dz); \
        double l_ = sqrt(o[0] * o[0] + 1 + o[2] * o[2]); o[0] /= l_; o[1] /= l_; o[2] /= l_; }
    #define FM(i, j) (F->hf && F->emode == FM_HEIGHT ? flhAt(F, F->hf, F->fx0 + F->fw * (i) / sx, F->fz0 + F->fd * (j) / sz) : 0)
    for (int j = 0; j < sz; j++) for (int i = 0; i < sx; i++) {
        FV(i, j, a); FV(i + 1, j, b); FV(i, j + 1, c); FV(i + 1, j + 1, d);
        VN(i, j, na); VN(i + 1, j, nb_); VN(i, j + 1, nc); VN(i + 1, j + 1, nd);
        double fa = FM(i, j), fb = FM(i + 1, j), fc = FM(i, j + 1), fd = FM(i + 1, j + 1);
        fluTriS(F, &nt, a, c, b, na, nc, nb_, fa, fc, fb); fluTriS(F, &nt, b, c, d, nb_, nc, nd, fb, fc, fd);
    }
    #undef VN
    #undef FM
    for (int s = 0; s < 4; s++) {   /* 옆 네 면 (바닥 y0 에서 수면까지) */
        int alongX = s < 2, m = alongX ? sx : sz; double out[3] = {s == 2 ? -1 : s == 3 ? 1 : 0, 0, s == 0 ? -1 : s == 1 ? 1 : 0};
        for (int t = 0; t < m; t++) {
            int i0 = alongX ? t : (s == 2 ? 0 : sx), i1 = alongX ? t + 1 : i0, j0 = alongX ? (s == 0 ? 0 : sz) : t, j1 = alongX ? j0 : t + 1;
            FV(i0, j0, a); FV(i1, j1, b); double a0[3] = {a[0], y0, a[2]}, b0[3] = {b[0], y0, b[2]};
            fluTri(F, &nt, a0, a, b, out); fluTri(F, &nt, a0, b, b0, out);
        }
    }
    { double a[3] = {F->fx0, y0, F->fz0}, b[3] = {F->fx0 + F->fw, y0, F->fz0}, c[3] = {F->fx0, y0, F->fz0 + F->fd}, d[3] = {F->fx0 + F->fw, y0, F->fz0 + F->fd}; fluTri(F, &nt, a, b, c, dn); fluTri(F, &nt, b, d, c, dn); }
    #undef FV
    md->nv = nt * 3; md->p[0].ntri = nt; md->rad = 0; md->bbV = NULL;
}
static void fluDraw(Flu *F) { if (F->emode == FM_PART) fluMesh(F); else flhMesh(F); }
static void fluToHF(Flu *F) {   /* 입자 → 높이장 (칸마다 입자 수 × 간격³ · 두 번 고르게 · 부피 그대로) */
    flhGrid(F); double q = F->sp * F->sp * F->sp, ca = F->cx * F->cz; int G = F->gx * F->gz;
    for (int i = 0; i < F->n; i++) F->hh[flhCol(F, F->x[i * 3], F->x[i * 3 + 2])] += q / ca;
    F->vol = F->n * q; F->n = 0;
    for (int it = 0; it < 2; it++) {
        memcpy(F->hn, F->hh, sizeof(double) * G);
        for (int j = 0; j < F->gz; j++) for (int i = 0; i < F->gx; i++) { int c = i + j * F->gx;
            if (i < F->gx - 1) { double f = 0.125 * (F->hh[c] - F->hh[c + 1]); F->hn[c] -= f; F->hn[c + 1] += f; }
            if (j < F->gz - 1) { double f = 0.125 * (F->hh[c] - F->hh[c + F->gx]); F->hn[c] -= f; F->hn[c + F->gx] += f; } }
        memcpy(F->hh, F->hn, sizeof(double) * G);
    }
}
static void fluFromHF(Flu *F) {   /* 높이장 · visual → 입자 (setLiquid 와 같은 격자 · 칸마다 물 높이만큼 쌓음 · 모두 합해 부피 ÷ 간격³ 개) */
    if (F->hh && F->hp) for (int c = 0; c < F->gx * F->gz; c++) { F->hh[c] += F->hp[c]; F->hp[c] = 0; }   /* 쌓인 몫도 물 높이로 */
    double q = F->sp * F->sp * F->sp; long N = lround(F->vol / q); if (N > FLU_MAX - F->n) N = FLU_MAX - F->n; if (N < 0) N = 0;
    int nx = F->lnx, nz = F->lnz; double *cnt = jb_alloc(sizeof(double) * nx * nz), sum = 0, lv = F->vol / (F->fw * F->fd);
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
        double x = F->fx0 + (i + 0.5) * F->sp, z = F->fz0 + (j + 0.5) * F->sp, w = F->emode == FM_HEIGHT && F->hh ? flhAt(F, F->hh, x, z) : lv;
        cnt[i + j * nx] = w > 0 ? w : 0; sum += cnt[i + j * nx];
    }
    double s = sum > 0 ? N / sum : 0, cum = 0; long placed = 0; fluGrow(F, (int)(F->n + N > 0 ? F->n + N : 1));
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
        cum += cnt[i + j * nx] * s; long tgt = lround(cum); int k = (int)(tgt - placed); placed = tgt;
        for (int y = 0; y < k && F->n < FLU_MAX; y++) {
            int p = F->n++; double *x = &F->x[p * 3];
            x[0] = F->fx0 + (i + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp; x[1] = F->y0 + (y + 0.5) * F->sp; x[2] = F->fz0 + (j + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp;
            F->v[p * 3] = F->v[p * 3 + 1] = F->v[p * 3 + 2] = 0; F->nn[p] = 30; F->slp[p] = 0;
        }
    }
    free(cnt); F->vol = 0; F->nbAll = 1;
}
static void fluSetEMode(Flu *F, int m) {   /* 지금 쓰는 방식을 바꿈 (부피 · fl.count 그대로) */
    if (m != FM_PART && (F->lnx <= 0 || F->lnz <= 0)) m = FM_PART;   /* 크기 0 (붓기로만 채우는 액체) = 늘 입자 */
    int o = F->emode; if (m == o) return;
    if (o == FM_PART) { if (m == FM_HEIGHT) fluToHF(F); else { F->vol = F->n * F->sp * F->sp * F->sp; F->n = 0; } }
    else if (m == FM_PART) { for (int i = 0; i < F->n; i++) F->nn[i] = 30; fluFromHF(F); }
    else if (m == FM_HEIGHT) { flhGrid(F); double lv = F->vol / (F->fw * F->fd); for (int c = 0; c < F->gx * F->gz; c++) F->hh[c] = lv; }   /* visual → height: 고른 수면에서 */
    F->emode = m;
}
static double fluCamDist(const Flu *F) {   /* 메인 카메라 눈에서 액체 상자 (바닥 넓이 × 높이) 까지 */
    double top = F->y0 + (F->emode == FM_PART ? F->lny * F->sp : F->vol / (F->fw * F->fd)), lo[3] = {F->fx0, F->y0, F->fz0}, hi[3] = {F->fx0 + F->fw, top, F->fz0 + F->fd}, d2 = 0;
    for (int a = 0; a < 3; a++) { double e = CAM3.eye[a], d = e < lo[a] ? lo[a] - e : e > hi[a] ? e - hi[a] : 0; d2 += d * d; } return sqrt(d2);
}
static void fluAuto(Flu *F) {   /* 거리 단순화: 멀면 한 단계 (> D) · 두 단계 (> 2D) 아래 · 돌아올 때는 0.9 배 안으로 (경계에서 오락가락하지 않게) */
    double D = F->asd >= 0 ? F->asd : FLU_AUTO; int l = 0;
    if (D > 0 && F->lnx > 0 && F->lnz > 0) {
        double d = fluCamDist(F); l = d > 2 * D ? 2 : d > D ? 1 : 0;
        if (l < F->lvl) { double d9 = d / 0.9; l = d9 > 2 * D ? 2 : d9 > D ? 1 : 0; }
    }
    F->lvl = l; int m = F->mode + l; if (m > FM_VIS) m = FM_VIS; fluSetEMode(F, m);
}

static Flu *fluValid(int k) {   /* 액체 오브젝트가 지워졌거나 다른 모델로 바뀌면 액체도 없앰 */
    Flu *F = FLS[k]; Obj *o = obj_get(F->id);
    if (o && !o->dead && o->kind == OK_M3D && o->m3 && o->m3->model == F->md) return F;
    fluFree(F); FLS[k] = FLS[--nFLS]; return NULL;
}
static void fluStep(Obj **B, int nb, double dt) {   /* boxStep 끝에서: 1/60 초씩 (한 프레임 ≤ 4) */
    for (int k = nFLS - 1; k >= 0; k--) fluValid(k);
    if (!nFLS) return;
    static double HZ, acc; if (!HZ) { const char *e = getenv("JDH_FLU_HZ"); HZ = e ? atof(e) : 60; }
    acc += dt; int sub = (int)floor(acc * HZ + 1e-9); if (sub > 4) { sub = 4; acc = 4 / HZ; } acc -= sub / HZ; double h = 1 / HZ;   /* 고정 걸음 (1/60 초 · 남은 시간은 다음 프레임으로) · 한 프레임 ≤ 4 (느리면 액체만 느려짐) */
    if (!sub) return;
    static int st = -1; static double tS, tM, t0; static int nS, nM; if (st < 0) st = getenv("JDH_FLU_STATS") != NULL; double a0 = st ? perf_now() : 0;
    for (int k = 0; k < nFLS; k++) fluAuto(FLS[k]);   /* 거리 단순화 (프레임마다 · 카메라에서 멀면 한 단계 아래) */
    for (int s = 0; s < sub; s++) { bcFill(B, nb); for (int k = 0; k < nFLS; k++) { Flu *F = FLS[k]; if (F->emode != FM_PART) { flhSub(F, B, nb, h); continue; } int m = F->ten * F->sp / 0.12 > 0.5 ? 2 : 1; for (int q = 0; q < m; q++) fluSub(F, B, nb, h / m); } }   /* 표면장력이 세면 (수은) 반 걸음씩 둘 (한 번에 당기면 덩어리가 터지듯 갈라짐) */
    double a1 = st ? perf_now() : 0;
    for (int k = 0; k < nFLS; k++) fluDraw(FLS[k]);
    if (st) {   /* JDH_FLU_STATS=1: 2 초마다 걸음 · 표면 평균 ms (stderr) */
        tS += a1 - a0; nS += sub; tM += perf_now() - a1; nM++; if (!t0) t0 = a0;
        if (a0 - t0 > 2000) { int zz = 0; if (nFLS) for (int i = 0; i < FLS[0]->n; i++) zz += FLS[0]->slp[i] >= FLU_ZZ; fprintf(stderr, "[flu] %s · 입자 %d (잠 %d) · 걸음 %.3f ms × %.0f/s · 표면 %.3f ms · 삼각형 %d · 화면 %.0f/s\n", nFLS ? FM_NAME[FLS[0]->emode] : "-", nFLS ? FLS[0]->n : 0, zz, tS / nS, nS * 1000 / (a0 - t0), tM / nM, nFLS ? FLS[0]->md->p[0].ntri : 0, nM * 1000 / (a0 - t0)); tS = tM = 0; nS = nM = 0; t0 = a0; }
    }
}
static void fluMake(Node *c, const char *in, const double *p, const double *sz, const char *color) {
    Flu *F = fluOf(in);
    if (!F) {
        F = jb_calloc(sizeof(Flu)); F->id = in; F->visc = 0.02; F->ten = 0.6;   /* 머티리얼이 없으면 물 */
        F->mode = F->emode = FM_HEIGHT; F->asd = -1;   /* 0.9.6: 기본 = 높이장 · 거리 단순화 = 전체 값 */
        Model3 *md = jb_calloc(sizeof(Model3)); md->name = "liquid"; md->wat = 1; md->np = 1; md->p = jb_calloc(sizeof(Part3)); F->md = md;
        FLS = jb_realloc(FLS, sizeof(Flu *) * (nFLS + 1)); FLS[nFLS++] = F;
        F->dens = 1;   /* 머티리얼이 없으면 밀도 1 (물) */
        F->of0 = 0.02; F->ofm = 1; md->wat = 1; md->wf0 = 0.02f;   /* 빛 · 거품은 물 (비침은 setClarity 또는 머티리얼 "water") */
    }
    F->sp = FLU_SP; fluCalib(F); F->mass = F->dens * F->sp * F->sp * F->sp;   /* 입자 하나의 질량 = 밀도 × 간격³ (jook 의 질량 = 밀도 × 부피 와 같은 단위) */
    double one[3] = {1, 1, 1}; memcpy(F->P, p, sizeof F->P); snprintf(F->color, sizeof F->color, "%s", color);
    Obj *o = modelPut(in, F->md, p, one, color, c); if (o && o->m3) o->m3->smo = 1;   /* 부드러운 음영 (꼭짓점 법선) */
    F->n = 0; F->pour = 0; F->acc = 0; F->vol = 0; F->nrp = 0; F->tv = 0;
    int nx = (int)floor(sz[0] / F->sp + 1e-9), ny = (int)floor(sz[1] / F->sp + 1e-9), nz = (int)floor(sz[2] / F->sp + 1e-9);
    F->lnx = nx; F->lny = ny; F->lnz = nz; F->fx0 = p[0] - sz[0] / 2; F->fz0 = p[2] - sz[2] / 2; F->y0 = p[1] - sz[1] / 2; F->fw = nx * F->sp; F->fd = nz * F->sp;
    int em = F->mode + F->lvl; if (em > FM_VIS) em = FM_VIS; if (nx <= 0 || nz <= 0) em = FM_PART;
    long want = (long)nx * ny * nz; if (want > FLU_MAX && F->mode == FM_PART) RT(c->args.v[1], "입자가 너무 많습니다 (%ld 개 · 한도 %d) — 상자를 줄이거나 fl.setSpacing 을 키우십시오 (fl.setMode 가 \"height\" · \"visual\" 이면 한도 없음)", want, FLU_MAX);
    F->emode = em;
    if (em != FM_PART) {   /* 높이장 · visual: 칸마다 같은 높이 (부피 = 입자로 채울 때와 같음 → fl.count 같음) */
        flhGrid(F); double hy = ny * F->sp; for (int q = 0; q < F->gx * F->gz; q++) F->hh[q] = hy; F->vol = (double)want * F->sp * F->sp * F->sp;
        fluDraw(F); if (!boxOn) { boxOn = 1; boxLast = perf_now(); } return;
    }
    fluGrow(F, (int)(want > 0 ? want : 1));
    for (int z = 0; z < nz; z++) for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) {
        int i = F->n++; double *q = &F->x[i * 3];
        q[0] = p[0] - sz[0] / 2 + (x + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp;
        q[1] = p[1] - sz[1] / 2 + (y + 0.5) * F->sp; q[2] = p[2] - sz[2] / 2 + (z + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp;
        F->v[i * 3] = F->v[i * 3 + 1] = F->v[i * 3 + 2] = 0; F->nn[i] = 30; F->slp[i] = 0;
    }
    F->nbAll = 1;
    fluDraw(F);
    if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
}
/* 실제 액체 (머티리얼을 만들지 않고 이름으로 · 같은 이름의 머티리얼을 만들면 그것이 먼저)
 *   밀도 = g/cm³ · 점성 = log10(점도 mPa·s) / 4 (물 1 → 0 · 꿀 10⁴ → 1) 에 가깝게 · 표면장력 = 물 72 mN/m → 0.6 · 수은 485 → 1 (그 사이 로그) */
/* 빛: f0 = 바로 볼 때 반사 ((n − 1) / (n + 1))² (물 n 1.333 → 0.02 · 기름 1.47 → 0.036) · clar = 보이는 거리 (m · 0 = 안 비침: 우유 · 피 · 수은)
 *   fm = 거품 (물 1 · 끈적이거나 금속이면 0) · met = 금속 (수은: 거의 거울 · 반사 0.75) */
typedef struct { const char *en, *ko; double d, v, t, f0, clar, fm; int met; } FluKind;
static const FluKind FLK[] = {
    {"water", "물", 1.0, 0.02, 0.45, 0.02, 3.0, 1.0, 0}, {"seawater", "바닷물", 1.025, 0.03, 0.46, 0.021, 1.2, 1.3, 0}, {"oil", "기름", 0.92, 0.45, 0.32, 0.036, 0.6, 0.15, 0},
    {"honey", "꿀", 1.42, 0.95, 0.55, 0.04, 0.12, 0, 0}, {"mercury", "수은", 13.53, 0.03, 1.0, 0.75, 0, 0, 1}, {"milk", "우유", 1.03, 0.08, 0.5, 0.022, 0, 0.5, 0},
    {"alcohol", "알코올", 0.79, 0.03, 0.22, 0.023, 3.0, 0.4, 0}, {"glycerin", "글리세린", 1.26, 0.8, 0.6, 0.036, 2.0, 0.05, 0},
    {"blood", "피", 1.06, 0.15, 0.55, 0.025, 0, 0.3, 0}, {NULL, NULL, 0, 0, 0, 0, 0, 0, 0}};
static void fluOpt(Flu *F, double f0, double clar, double fm, int met) {   /* 머티리얼의 빛 · 거품 → 모델 (그림이 읽음) */
    F->of0 = f0; F->oclr = clar; F->ofm = fm; F->omet = met;   /* oclr = 실제 보이는 거리 (지금은 기록만 · 비침은 setClarity 로 켬) */
    if (F->md) { F->md->wat = met ? 2 : 1; F->md->wf0 = (float)f0; }
}
static void fluMat(Node *c, Env *env) {   /* jook.setObjMaterialAs("액체", "머티리얼") — 밀도 · 점성 · 표면장력 */
    Flu *F = fluOf(jb_in(idArg(c, 0, env)));
    char *nm = strArg(c->args.v[1], env); const char *in = jb_in(nm); int user = 0; for (int i = 0; i < nPMats; i++) if (PMATS[i].id == in) user = 1;
    if (!user) for (const FluKind *k = FLK; k->en; k++) if (!strcmp(nm, k->en) || !strcmp(nm, k->ko)) {
        F->visc = k->v; F->ten = k->t; F->dens = k->d; F->mass = k->d * F->sp * F->sp * F->sp; fluOpt(F, k->f0, k->clar, k->fm, k->met); free(nm); return;
    }
    free(nm);
    PhysMat *t = matOf(c, env, 1);
    F->visc = t->fl ? t->fvisc : 0.02; F->ten = t->fl ? t->ften : 0.6;
    F->dens = t->d; F->mass = t->d * F->sp * F->sp * F->sp; fluOpt(F, 0.03, F->uclar ? F->clar : 0, fmax(0, 1 - F->visc * 1.5), 0);   /* 직접 만든 머티리얼: 거품은 묽을수록 · 비침은 setClarity 로 */
}
static int fluCall(Node *c, Env *env, const char *n) {
    needObj(c);
    if (IS("setLiquid")) {
        double p[3], sz[3]; mat13(c->args.v[0], env, p); mat13(c->args.v[1], env, sz);
        if (!(sz[0] >= 0 && sz[1] >= 0 && sz[2] >= 0)) RT(c->args.v[1], "크기는 0 이상입니다");
        const char *in = jb_in(idArg(c, 2, env)); char color[8]; colorArg(c->args.v[3], env, color);
        fluMake(c, in, p, sz, color); return S_OK;
    }
    if (IS("setSpacing")) { double s = numArg(c->args.v[0], env); if (!(s >= 0.01 && s <= 1)) RT(c->args.v[0], "입자 간격은 0.01 ~ 1 입니다 (받은 값: %g)", s); FLU_SP = s; return S_OK; }
    if (IS("setFluidMate")) {
        PhysMat *t = matOf(c, env, 0); double v = numArg(c->args.v[1], env), s = numArg(c->args.v[2], env);
        if (!(v >= 0 && v <= 1)) RT(c->args.v[1], "점성은 0 ~ 1 입니다 (받은 값: %g)", v);
        if (!(s >= 0 && s <= 1)) RT(c->args.v[2], "표면장력은 0 ~ 1 입니다 (받은 값: %g)", s);
        t->fl = 1; t->fvisc = v; t->ften = s; return S_OK;
    }
    if (IS("setAutoSimplify") && c->args.n == 1) {   /* 전체 (모든 액체 · id 마다 값이 없으면) */
        double d = numArg(c->args.v[0], env); if (!(d >= 0)) RT(c->args.v[0], "거리는 0 이상입니다 (0 = 끔 · 받은 값: %g)", d); FLU_AUTO = d; return S_OK;
    }
    const char *in = jb_in(idArg(c, 0, env)); Flu *F = fluOf(in);
    if (!F) RT(c->args.v[0], "액체 '%s' 이(가) 없습니다 (fl.setLiquid 로 먼저 만드십시오 · 빈 액체 = 크기 [0, 0, 0])", in);
    if (IS("pour")) {
        mat13(c->args.v[1], env, F->ep); mat13(c->args.v[2], env, F->ev); double r = numArg(c->args.v[3], env);
        if (!(r > 0 && r <= 20000)) RT(c->args.v[3], "초당 개수는 0 보다 크고 20000 이하입니다 (받은 값: %g)", r);
        F->rate = r; F->pour = 1; if (!boxOn) { boxOn = 1; boxLast = perf_now(); } return S_OK;
    }
    if (IS("stopPour")) { F->pour = 0; F->acc = 0; return S_OK; }
    if (IS("setMode")) {   /* "height" (기본) · "particle" · "visual" — 바로 바꿈 (부피 그대로) */
        char *m = strArg(c->args.v[1], env); int k = -1; for (int q = 0; q < 3; q++) if (!strcmp(m, FM_NAME[q])) k = q;
        if (k < 0) { char b[64]; snprintf(b, sizeof b, "%s", m); free(m); RT(c->args.v[1], "액체 방식은 \"height\" · \"particle\" · \"visual\" 중 하나입니다 (받은 값: \"%s\")", b); }
        free(m); F->mode = k; int em = k + F->lvl; if (em > FM_VIS) em = FM_VIS; fluSetEMode(F, em); fluDraw(F); return S_OK;
    }
    if (IS("setClarity")) {   /* 유체 투명도: 물속을 지나는 길이만큼 물색으로 흐려짐 (보이는 거리 = 바닥이 거의 안 보이는 길이 · 0 = 끔) + 물속 안개 */
        double d = numArg(c->args.v[1], env); if (!(d >= 0)) RT(c->args.v[1], "보이는 거리는 0 이상입니다 (0 = 끔 · 받은 값: %g)", d);
        F->clar = d; F->uclar = 1; redraw(); return S_OK;
    }
    if (IS("setAutoSimplify")) { double d = numArg(c->args.v[1], env); if (!(d >= 0)) RT(c->args.v[1], "거리는 0 이상입니다 (0 = 끔 · 받은 값: %g)", d); F->asd = d; return S_OK; }
    RT(c, "Fluwery 에 '%s' 명령어가 없습니다", c->name); return S_OK;
}
Value flu_query(Node *e, Env *env) {   /* fl.count("id") = 입자 수 (height · visual = 부피 ÷ 간격³ + 날고 있는 물방울) · fl.mode("id") = 지금 쓰는 방식 */
    if (!strcmp(e->name, "isColSoaked")) { extern Value soak_query(Node *e, Env *env, int flu); return soak_query(e, env, 1); }
    char *id = strArg(e->args.v[0], env); Flu *F = fluOf(jb_in(id)); free(id);
    if (!strcmp(e->name, "mode")) return v_str(F ? FM_NAME[F->emode] : "");
    return v_num(F ? (double)(F->n + lround(F->vol / (F->sp * F->sp * F->sp))) : 0);
}
/* render.c 가 프레임마다 읽음: setClarity 가 켜진 액체 — [x0, x1, z0, z1, 수면 높이, 흡수 (3 / 보이는 거리), r, g, b] + 모델 */
int flu_waters(double (*w)[9], const Model3 **md, int max) {
    int n = 0;
    for (int q = 0; q < nFLS && n < max; q++) {
        Flu *F = FLS[q]; if (F->clar <= 0 || F->fw <= 0 || F->fd <= 0) continue;
        Obj *o = obj_get(F->id); if (!o || o->dead || o->off || !o->m3 || o->m3->model != F->md) continue;
        double A = F->fw * F->fd, lv = F->y0 + (F->emode == FM_PART ? F->n * F->sp * F->sp * F->sp : F->vol) / A + (F->emode == FM_HEIGHT ? F->hg : 0);
        unsigned r = 60, g = 120, b = 160; if (F->color[0] == '#') sscanf(F->color + 1, "%02x%02x%02x", &r, &g, &b);
        double *W = w[n]; W[0] = F->fx0; W[1] = F->fx0 + F->fw; W[2] = F->fz0; W[3] = F->fz0 + F->fd; W[4] = lv; W[5] = 3 / F->clar; W[6] = r; W[7] = g; W[8] = b; md[n] = F->md; n++;
    }
    { extern int sea_waters(double (*w)[9], const Model3 **md, int max); n += sea_waters(w + n, md + n, max - n); }   /* 바다 · 호수 */
    return n;
}
extern const unsigned char *proj_bytes(const char *path, size_t *len);
