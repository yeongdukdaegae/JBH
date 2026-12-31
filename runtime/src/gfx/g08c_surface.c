/* g08c_surface.c — 액체 입자: 물줄기 · 물방울 · 표면 메쉬
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* (「물줄기가 젤리 같음 · 이 높이에 중력이면 직선 · 실제 물 사진 따라」) 수도꼭지 물줄기 (사진 · 연속 방정식): 유리
 *   기둥처럼 매끈하고 곧으며
   떨어질수록 빨라지는 만큼 가늘어짐 — 단면 넓이 × 빠르기 = 붓는 양 → 반지름 r = √(붓는 양 / (π · 빠르기))
   높이장 · 보이기만 방식에서 아직 아무것에도 닿지 않은 물줄기 입자 (nn 5) 는 장에 찍지 않고, 입자 차례 (= 낸 차례) 를
     이은 선을 따라 둥근 기둥을 만듦 (입자가 휘면 기둥도 휨 · JDH_OLDSTREAM=1 예전) */
static void fluTriS(Flu *F, int *nt, const double *a, const double *b, const double *c, const double *na,
                    const double *nb_, const double *nc, double fa, double fb, double fc);

static int fluCoh(const Flu *F, int i) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_OLDSTREAM") != NULL;
    return !off && F->emode != 0 && F->nn && F->nn[i] == 5 && F->v;
}

/* 점 m 개 (아래 → 위 · 낸 차례) 를 이은 둥근 기둥 · 반지름은 점마다 */
static void fluStreamOut(Flu *F, int *nt, double (*P)[4], int m) {
    enum { SEG = 16 };

    static double(*Q)[4];
    static int cq;
    if (m + 2 > cq) {
        cq = m + 64;
        Q = jb_realloc(Q, sizeof(double) * 4 * cq);
    }
    memcpy(Q, P, sizeof(double) * 4 * m); /* 고르게: 이웃 평균 (끝 점은 그대로) */
    for (int k = 1; k + 1 < m; k++)
        for (int a = 0; a < 4; a++) Q[k][a] = 0.25 * P[k - 1][a] + 0.5 * P[k][a] + 0.25 * P[k + 1][a];
    /* 고른 간격으로 다시 나눔 (아래쪽 입자 간격 ≈ 2 cm 은 물결보다 성김) — 꼭지 (위 끝) 부터 잰 길이 sv */
    static double(*U)[5];
    static int cu;
    double L = 0;
    for (int k = m - 1; k > 0; k--)
        L +=
            sqrt((Q[k][0] - Q[k - 1][0]) * (Q[k][0] - Q[k - 1][0]) + (Q[k][1] - Q[k - 1][1]) * (Q[k][1] - Q[k - 1][1]) +
                 (Q[k][2] - Q[k - 1][2]) * (Q[k][2] - Q[k - 1][2]));
    double ds = fmax(0.0025, Q[m - 1][3] * 0.5);
    int nu = (int)(L / ds) + 2;
    if (nu > 800) {
        nu = 800;
        ds = L / (nu - 2);
    }
    if (nu < 2) nu = 2;
    if (nu > cu) {
        cu = nu + 64;
        U = jb_realloc(U, sizeof(double) * 5 * cu);
    }
    {
        int k = m - 1;
        double acc = 0, seg = 0;
        int u = 0;
        for (double sv = 0; u < nu; sv += ds) {
            while (k > 0) {
                seg = sqrt((Q[k][0] - Q[k - 1][0]) * (Q[k][0] - Q[k - 1][0]) +
                           (Q[k][1] - Q[k - 1][1]) * (Q[k][1] - Q[k - 1][1]) +
                           (Q[k][2] - Q[k - 1][2]) * (Q[k][2] - Q[k - 1][2]));
                if (acc + seg >= sv || k == 1) break;
                acc += seg;
                k--;
            }
            double t = seg > 1e-9 ? fmin(1, fmax(0, (sv - acc) / seg)) : 0;
            if (k == 0) t = 0;
            int k0 = k, k1 = k > 0 ? k - 1 : 0;
            for (int a = 0; a < 4; a++) U[u][a] = Q[k0][a] + (Q[k1][a] - Q[k0][a]) * t;
            U[u][4] = fmin(sv, L);
            u++;
            if (sv >= L) break;
        }
        nu = u;
    }
    if (nu < 2) return;
    static int calm = -1;
    if (calm < 0) calm = getenv("JDH_CALMSTREAM") != NULL;
    double tv = F->tv, rate = F->rate > 1 ? F->rate : 140,
           v0 = sqrt(F->ev[0] * F->ev[0] + F->ev[1] * F->ev[1] + F->ev[2] * F->ev[2]);
    if (v0 < 0.3) v0 = 0.3;
    (void)rate;
    double prevU[3] = {1, 0, 0};
    int have = 0;
    static double(*R)[SEG][6];
    static int cr;
    if (nu > cr) {
        cr = nu + 64;
        R = jb_realloc(R, sizeof(double) * 6 * SEG * cr);
    }
    for (int k = 0; k < nu; k++) {
        /* 아래로 향함 (U[0] = 꼭지) */
        double t[3];
        int k0 = k > 0 ? k - 1 : k, k1 = k + 1 < nu ? k + 1 : k;
        for (int a = 0; a < 3; a++) t[a] = U[k1][a] - U[k0][a];
        double tl = sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        if (tl < 1e-9) {
            t[0] = 0;
            t[1] = -1;
            t[2] = 0;
            tl = 1;
        }
        for (int a = 0; a < 3; a++) t[a] /= tl;
        double u[3];
        if (!have) {
            double ref[3] = {fabs(t[1]) < 0.9 ? 0 : 1, fabs(t[1]) < 0.9 ? 1 : 0, 0};
            cross3(t, ref, u);
            have = 1;
        }
        /* 비틀림 없이 옮김 */
        else {
            double pr = prevU[0] * t[0] + prevU[1] * t[1] + prevU[2] * t[2];
            for (int a = 0; a < 3; a++) u[a] = prevU[a] - pr * t[a];
        }
        double ul = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        if (ul < 1e-9) {
            u[0] = 1;
            u[1] = 0;
            u[2] = 0;
            ul = 1;
        }
        for (int a = 0; a < 3; a++) u[a] /= ul;
        memcpy(prevU, u, sizeof u);
        double w[3];
        cross3(t, u, w);
        /* 실제 물줄기 (사진): 꼭지에서는 매끈 → 떨어질수록 겉에 잔물결 (표면장력이 키우는 굵기 출렁임 · 파장 ≈ 9 ×
         *   반지름) 이 커지며 물과 같이 아래로 흐름
           + 꼭지 구멍 모양 때문에 단면이 살짝 납작해졌다 돌아오는 출렁임 (2 갈래 · 길이 따라 돎) — 시간에 따라 흘러
             반사 줄이 반짝임 */
        double r0 = U[k][3], sv = U[k][4], vh = sqrt(v0 * v0 + 2 * 9.8 * fmax(0, sv)),
               tsec = sv > 0 ? (vh - v0) / 9.8 : 0, lam = 9.0 * r0;
        double grow = calm ? 0 : fmin(0.16, 0.012 + 0.9 * tsec * tsec + 0.25 * tsec),
               ph = 6.283185307 * (sv / lam) - 6.283185307 * tv * vh / lam;
        double amp1 = grow * (0.6 * sin(ph) + 0.4 * sin(1.7 * ph + 1.3)),
               amp2 = calm ? 0 : fmin(0.08, 0.02 + 0.5 * tsec) * cos(sv / (14 * r0) * 6.283185307 - tv * 3.1);
        /* 길이 방향 기울기 (법선용) */
        double dr = grow * 6.283185307 / lam * (0.6 * cos(ph) + 0.68 * cos(1.7 * ph + 1.3)) * r0;
        for (int j = 0; j < SEG; j++) {
            double an = j * 6.283185307 / SEG, c = cos(an), sn = sin(an), rr = r0 * (1 + amp1 + amp2 * cos(2 * an));
            double nr[3];
            for (int a = 0; a < 3; a++) nr[a] = u[a] * c + w[a] * sn - t[a] * dr;
            double nl = sqrt(nr[0] * nr[0] + nr[1] * nr[1] + nr[2] * nr[2]);
            for (int a = 0; a < 3; a++) {
                R[k][j][a + 3] = nr[a] / nl;
                R[k][j][a] = U[k][a] + (u[a] * c + w[a] * sn) * rr;
            }
        }
    }
    for (int k = 0; k + 1 < nu; k++)
        for (int j = 0; j < SEG; j++) {
            int j1 = (j + 1) % SEG;
            const double *a0 = R[k][j], *a1 = R[k][j1], *b0 = R[k + 1][j], *b1 = R[k + 1][j1];
            fluTriS(F, nt, a0, b0, a1, a0 + 3, b0 + 3, a1 + 3, 0, 0, 0);
            fluTriS(F, nt, a1, b0, b1, a1 + 3, b0 + 3, b1 + 3, 0, 0, 0);
        }
    /* 끝 마개 */
    for (int e = 0; e < 2; e++) {
        int k = e ? nu - 1 : 0, kk = e ? nu - 2 : 1;
        double c[3] = {U[k][0], U[k][1], U[k][2]}, nn[3];
        for (int a = 0; a < 3; a++) nn[a] = U[k][a] - U[kk][a];
        double l = sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
        if (l < 1e-9) continue;
        for (int a = 0; a < 3; a++) nn[a] /= l;
        for (int j = 0; j < SEG; j++) {
            int j1 = (j + 1) % SEG;
            fluTriS(F, nt, c, R[k][j], R[k][j1], nn, R[k][j] + 3, R[k][j1] + 3, 0, 0, 0);
        }
    }
}

/* 이어진 물줄기의 튀는 몫 (보통 물방울 대비) */
static double fluDropK(void) {
    static double k = -1;
    if (k < 0) {
        const char *e = getenv("JDH_SPLASH");
        k = e ? atof(e) : 0.35;
    }
    return k;
}

/* 튄 물방울: 반지름 2.5 ~ 5 mm 의 작은 방울 · 날아가는 쪽으로 빠르기만큼 늘임 (사진 속 물방울 꼬리) — 입자 하나
 * (간격³) 의 물이지만 그림은 실제 방울 크기 */
static void fluDrops(Flu *F, int *nt) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_OLDSTREAM") != NULL;
    if (off || !F->nn || !F->v || F->emode == 0) return;

    enum { DS = 8, DR = 4 };

    for (int i = 0; i < F->n; i++) {
        if (F->nn[i] != 1) continue;
        const double *x = &F->x[i * 3], *v = &F->v[i * 3];
        double vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        /* 작은 물방울은 표면장력으로 거의 공 (쌀알처럼 길게 늘이던 것) · 빠를 때만 살짝 */
        unsigned h = (unsigned)i * 2654435761u;
        double r = 0.0025 + 0.0025 * ((h >> 8) & 255) / 255.0, st = 1 + fmin(0.3, vv * 0.0015 / r);
        double ob = 1 - 0.14 * (r / 0.005); /* 크면 아래위로 살짝 납작 (공기 · 무게) */
        double t[3] = {0, 1, 0};
        if (vv > 1e-6)
            for (int a = 0; a < 3; a++) t[a] = v[a] / vv;
        double ref[3] = {fabs(t[1]) < 0.9 ? 0 : 1, fabs(t[1]) < 0.9 ? 1 : 0, 0}, u[3], w[3];
        cross3(t, ref, u);
        double ul = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        for (int a = 0; a < 3; a++) u[a] /= ul;
        cross3(t, u, w);
        double P[DR + 1][DS][6];
        for (int j = 0; j <= DR; j++) {
            double th = M_PI * j / DR, cz = cos(th), sz = sin(th);
            for (int k = 0; k < DS; k++) {
                double ph = 6.283185307 * k / DS, cx = cos(ph) * sz, cy = sin(ph) * sz;
                for (int a = 0; a < 3; a++) {
                    double nrm = u[a] * cx + w[a] * cy + t[a] * cz;
                    P[j][k][a + 3] = nrm;
                    P[j][k][a] = x[a] + (u[a] * cx + w[a] * cy) * r + t[a] * cz * r * st;
                }
                P[j][k][1] = x[1] + (P[j][k][1] - x[1]) * ob;
                P[j][k][4] /= ob;
                {
                    double nl = sqrt(P[j][k][3] * P[j][k][3] + P[j][k][4] * P[j][k][4] + P[j][k][5] * P[j][k][5]);
                    for (int a = 3; a < 6; a++) P[j][k][a] /= nl;
                }
            }
        }
        for (int j = 0; j < DR; j++)
            for (int k = 0; k < DS; k++) {
                int k1 = (k + 1) % DS;
                const double *a0 = P[j][k], *a1 = P[j][k1], *b0 = P[j + 1][k], *b1 = P[j + 1][k1];
                if (j > 0) fluTriS(F, nt, a0, b0, a1, a0 + 3, b0 + 3, a1 + 3, 0, 0, 0);
                if (j < DR - 1) fluTriS(F, nt, a1, b0, b1, a1 + 3, b0 + 3, b1 + 3, 0, 0, 0);
            }
    }
}

static void fluStream(Flu *F, int *nt) {
    int n = F->n, m = 0;
    if (!F->v || !F->nn) return;
    static double(*P)[4];
    static int cap;
    if (n + 2 > cap) {
        cap = n + 64;
        P = jb_realloc(P, sizeof(double) * 4 * cap);
    }
    double q = F->sp * F->sp * F->sp, rate = F->rate > 1 ? F->rate : 140,
           v0 = sqrt(F->ev[0] * F->ev[0] + F->ev[1] * F->ev[1] + F->ev[2] * F->ev[2]);
    if (v0 < 0.3) v0 = 0.3;
    /* 굵기는 거의 고르게: 꼭지 바로 아래만 살짝 좁아지고 (최소 0.85 배) 그 아래는 같은 굵기 */
    double Rb = 0.8 * sqrt(rate * q / (M_PI * v0));
#define SRAD(vv) (Rb * fmax(0.85, sqrt(v0 / fmax(v0, (vv)))))
    for (int i = 0; i < n; i++) {
        if (!fluCoh(F, i)) continue;
        const double *x = &F->x[i * 3], *v = &F->v[i * 3];
        double vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (vv < 0.05) vv = 0.05;
        /* 끊긴 곳 (붓기를 멈췄다 다시) = 따로 */
        if (m && hypot(hypot(x[0] - P[m - 1][0], x[1] - P[m - 1][1]), x[2] - P[m - 1][2]) > 0.25 + 0.2 * vv) {
            if (m >= 2) fluStreamOut(F, nt, P, m);
            m = 0;
        }
        P[m][0] = x[0];
        P[m][1] = x[1];
        P[m][2] = x[2];
        P[m][3] = SRAD(vv);
        m++;
    }
    /* 아래 끝: 수면 아래로 조금 더 (불투명한 물이면 물속 몫은 잘림 · 끝 마개가 수면 위에 둥글게 보이지 않게) */
    if (m >= 2) {
        double d[3] = {P[0][0] - P[1][0], P[0][1] - P[1][1], P[0][2] - P[1][2]},
               l = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l > 1e-9) {
            memmove(P + 1, P, sizeof(double) * 4 * m);
            for (int a = 0; a < 3; a++) P[0][a] = P[1][a] + d[a] / l * 4 * F->sp;
            P[0][3] = P[1][3];
            m++;
        }
    }
    if (F->pour && m) { /* 꼭지 끝까지 */
        double L = sqrt(F->ev[0] * F->ev[0] + F->ev[1] * F->ev[1] + F->ev[2] * F->ev[2]);
        if (L < 1e-6) L = 1;
        P[m][0] = F->ep[0];
        P[m][1] = F->ep[1];
        P[m][2] = F->ep[2];
        P[m][3] = SRAD(L);
        m++;
    }
#undef SRAD
    if (m >= 2) fluStreamOut(F, nt, P, m);
}

typedef struct {
    Flu *F;
    double *lo, cs, Rs;
    int *N, Rc;
    double boost;
    const double *px;
    double tr2;
} FluMx;

/* 입자 → 장 (z 가 z0 ~ z1 − 1 인 판만) · 튄 물방울: 이웃이 적은 입자는 더 크게 더해 혼자서도 겉면이 생김 (원래는
 * 덩어리 겉면 값에 못 미쳐 안 보였음) */
static void flSplat(void *cx, int z0, int z1) {
    FluMx *X = cx;
    Flu *F = X->F;
    double *lo = X->lo, cs = X->cs, Rs = X->Rs, boost = X->boost;
    int *N = X->N, Rc = X->Rc;
    for (int i = 0; i < F->n; i++) {
        /* 공중의 물줄기 입자는 속도 반대쪽으로 늘여 찍음 (다음 입자까지의 간격만큼 · 최대 8 점) — 빨라질수록 입자
         * 사이가 벌어져 물줄기가 중간에 사라지던 것 */
        int nn0 = F->nn ? F->nn[i] : 30, ns = 1;
        double sv[3] = {0, 0, 0};
        if (fluCoh(F, i)) continue; /* 이어진 물줄기는 fluStream 이 매끈한 기둥으로 그림 */
        if (nn0 == 7 && F->emode != 0 && !ENVON("JDH_OLDSTREAM")) continue;
        /* 물속으로 파고든 물줄기 (물속 · 수면 위로 둥근 혹이 비치던 것) */
        if (nn0 == 1 && F->emode != 0 && !ENVON("JDH_OLDSTREAM"))
            continue; /* 튄 물방울은 fluDrops 가 작은 방울로 그림 (2 cm 입자 덩어리가 혹처럼 보였음) */
        if (nn0 < 12 && F->v && (F->pour || F->spn) && !ENVON("JDH_NOSTREAK")) {
            const double *v = &F->v[i * 3];
            double vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (vv > 0.2) {
                double rt = F->rate > 1 ? F->rate : 140, Ls = fmin(vv * 7 / rt, 0.6);
                ns = (int)ceil(Ls / (0.5 * F->sp));
                if (ns > 24) ns = 24;
                if (ns < 1) ns = 1;
                for (int a = 0; a < 3; a++) sv[a] = -v[a] / vv * Ls / ns;
            }
        }
        for (int si = 0; si < ns; si++) {
            double pS[3] = {X->px[i * 3] + sv[0] * si, X->px[i * 3 + 1] + sv[1] * si, X->px[i * 3 + 2] + sv[2] * si};
            /* 꼭지 위로는 늘이지 않음 */
            if (si && F->pour) {
                double e[3] = {pS[0] - F->ep[0], pS[1] - F->ep[1], pS[2] - F->ep[2]},
                       d[3] = {F->ev[0], F->ev[1], F->ev[2]};
                if (e[0] * d[0] + e[1] * d[1] + e[2] * d[2] < 0) break;
            }
            const double *p = pS;
            int cz = (int)lround((p[2] - lo[2]) / cs);
            if (cz + Rc < z0 || cz - Rc >= z1) continue;
            int nn = nn0;
            double wgt = nn < 8 ? 1 + boost * ((8 - nn) / 8.0) * ((8 - nn) / 8.0) : 1;
            /* 얇게 퍼진 물 (한두 겹): 장 값이 덩어리 겉면 값에 못 미쳐 구멍이 숭숭 → 이웃이 적을수록 조금 더 더함 */
            if (nn < FLU_SHEET) {
                double ws = 1 + FLU_SHEETK * (FLU_SHEET - nn) / (double)FLU_SHEET;
                if (ws > wgt) wgt = ws;
            }
            /* 물줄기 점은 늘 같은 간격 (반 칸) · 무게 ∝ 빠르기 (빠를수록 입자 사이가 벌어지므로 줄기 1 m 당 양이 고르게 —
         * 예전엔 아래 끝이 등치면 아래로 떨어져 수면 위에서 끊겼음) */
            if (ns > 1 || (nn0 < 12 && F->pour)) {
                double vv2 = F->v ? sqrt(F->v[i * 3] * F->v[i * 3] + F->v[i * 3 + 1] * F->v[i * 3 + 1] +
                                         F->v[i * 3 + 2] * F->v[i * 3 + 2])
                                  : 1;
                wgt = 0.35 * fmax(1.6, vv2);
            }
            double iR = 1 / (Rs * Rs);
            double D[3][16];
            int c0[3];
            for (int a = 0; a < 3; a++) c0[a] = (int)lround((p[a] - lo[a]) / cs);
            for (int a = 0; a < 3; a++)
                for (int k = -Rc; k <= Rc; k++) {
                    double d = lo[a] + (c0[a] + k) * cs - p[a];
                    D[a][k + Rc] = d * d * iR;
                }
            float DX[16];
            for (int k = 0; k <= 2 * Rc; k++) DX[k] = (float)D[0][k];
            int x0 = c0[0] < Rc ? Rc - c0[0] : 0, x1 = 2 * Rc + 1;
            if (c0[0] - Rc + x1 > N[0]) x1 = N[0] - c0[0] + Rc;
            for (int z = -Rc; z <= Rc; z++) {
                int zz = c0[2] + z;
                if (zz < z0 || zz >= z1) continue;
                double qz = 1 - D[2][z + Rc];
                if (qz <= 0) continue;
                for (int y = -Rc; y <= Rc; y++) {
                    int yy = c0[1] + y;
                    if (yy < 0 || yy >= N[1]) continue;
                    double qy = qz - D[1][y + Rc];
                    if (qy <= 0) continue;
                    float *row = F->fld + N[0] * (yy + (long)N[1] * zz) + c0[0] - Rc;
                    float qf = (float)qy, wf = (float)wgt;
                    for (int x = x0; x < x1; x++) {
                        float q = qf - DX[x];
                        q = q > 0 ? q : 0;
                        row[x] += wf * q * q * q;
                    }
                }
            }
        }
    }
}

#define FLU_ICH 16 /* 등치면을 나누는 z 판 묶음 수 */
/* 장 고르기: 입자 하나하나가 겉면에 혹으로 비치지 않게 (외부 힘 없는 물은 매끈함) 5 칸 이항 [1 4 6 4 1]/16 을 축마다
 * FLU_BLUR 번 · 덩어리 속 값은 그대로라 겉면 위치는 거의 같음 */
#define FLU_BLUR 3

typedef struct {
    float *f;
    const int *N;
    int ax;
} FluBl;

static void flBlur(void *cx, int a0, int a1) { /* ax 축을 따라 · 다른 두 축 줄 a0 ~ a1 − 1 */
    FluBl *X = cx;
    const int *N = X->N;
    int ax = X->ax, n = N[ax];
    long st = ax == 0 ? 1 : ax == 1 ? N[0] : (long)N[0] * N[1];
    int o1 = ax == 0 ? 1 : 0, o2 = ax == 2 ? 1 : 2;
    long s1 = o1 == 0 ? 1 : N[0], s2 = o2 == 1 ? N[0] : (long)N[0] * N[1];
    float tmp[1024 + 4];
    if (n > 1024) return;
    if (ax) { /* 세로 · 깊이 축: 가로 줄 (메모리에 이어진 8 칸) 을 한꺼번에 — 한 칸씩 건너뛰며 읽으면 캐시를 계속 놓침 */
        /* o1 = 가로 (0) */
        for (int r = a0; r < a1;) {
            int i1 = r % N[o1], m = N[o1] - i1;
            if (m > a1 - r) m = a1 - r;
            if (m > 8) m = 8;
            float *b = X->f + i1 + (r / N[o1]) * s2, m2[8] = {0}, m1[8] = {0}, c[8], p1[8], p2[8];
            for (int q = 0; q < 8; q++) {
                c[q] = q < m ? b[q] : 0;
                p1[q] = q < m && n > 1 ? b[st + q] : 0;
            }
            for (int k = 0; k < n; k++) {
                const float *nx = b + (k + 2) * st;
                if (k + 2 < n && m == 8) memcpy(p2, nx, sizeof p2);
                else
                    for (int q = 0; q < 8; q++) p2[q] = k + 2 < n && q < m ? nx[q] : 0;
                float o[8];
                for (int q = 0; q < 8; q++) o[q] = (m2[q] + p2[q] + 4 * (m1[q] + p1[q]) + 6 * c[q]) * (1.0f / 16);
                if (m == 8) memcpy(b + k * st, o, sizeof o);
                else
                    for (int q = 0; q < m; q++) b[k * st + q] = o[q];
                memcpy(m2, m1, sizeof m2);
                memcpy(m1, c, sizeof m1);
                memcpy(c, p1, sizeof c);
                memcpy(p1, p2, sizeof p1);
            }
            r += m;
        }
        return;
    }
    for (int r = a0; r < a1; r++) {
        int i1 = r % N[o1], i2 = r / N[o1];
        float *b = X->f + i1 * s1 + i2 * s2;
        tmp[0] = tmp[1] = tmp[n + 2] = tmp[n + 3] = 0;
        memcpy(tmp + 2, b, sizeof(float) * n);
        const float *t = tmp + 2;
        for (int k = 0; k < n; k++) b[k] = (t[k - 2] + t[k + 2] + 4 * (t[k - 1] + t[k + 1]) + 6 * t[k]) * (1.0f / 16);
    }
}

static double (*ISO_B[FLU_ICH])[3];
static int ISO_C[FLU_ICH], ISO_N[FLU_ICH], ISO_O[FLU_ICH];

typedef struct {
    Flu *F;
    const float *f;
    int *N;
    double *lo, cs;
    float iso;
    int nch;
} FluIso;

static void flIso(void *cx, int c0, int c1) {
    FluIso *X = cx;
    int *N = X->N, cells = N[2] - 1;
    for (int c = c0; c < c1; c++) {
        int z0 = (int)((long)cells * c / X->nch), z1 = (int)((long)cells * (c + 1) / X->nch);
        ISO_N[c] = 0;
        if (z1 <= z0 || !ISO_C[c]) continue;
        double org[3] = {X->lo[0], X->lo[1], X->lo[2] + z0 * X->cs};
        ISO_N[c] =
            m3_iso(X->f + (long)N[0] * N[1] * z0, N[0], N[1], z1 - z0 + 1, X->iso, org, X->cs, ISO_B[c], ISO_C[c]);
    }
}

static void flIsoCopy(void *cx, int c0, int c1) {
    FluIso *X = cx;
    Flu *F = X->F;
    Model3 *md = F->md;
    for (int c = c0; c < c1; c++) {
        double(*o)[3] = md->v + (long)ISO_O[c] * 3, (*b)[3] = ISO_B[c];
        for (int k = 0; k < ISO_N[c] * 3; k++) {
            o[k][0] = b[k][0] - F->P[0];
            o[k][1] = b[k][1] - F->P[1];
            o[k][2] = b[k][2] - F->P[2];
        }
    }
}

/* 등치면 꼭짓점 법선 = 장의 기울기 (− ∇f · 삼선형 · 중심 차분) — 면마다 평평하게 칠해 삼각형이 깨진 듯 보이던 것 */
typedef struct {
    Flu *F;
    const float *f;
    const int *N;
    const double *lo;
    double cs;
    int t0;
} FluNr;

static double flSample(const FluNr *X, double x, double y, double z) {
    const int *N = X->N;
    double u = (x - X->lo[0]) / X->cs, v = (y - X->lo[1]) / X->cs, w = (z - X->lo[2]) / X->cs;
    int i = (int)floor(u), j = (int)floor(v), k = (int)floor(w);
    if (i < 0) i = 0;
    if (j < 0) j = 0;
    if (k < 0) k = 0;
    if (i > N[0] - 2) i = N[0] - 2;
    if (j > N[1] - 2) j = N[1] - 2;
    if (k > N[2] - 2) k = N[2] - 2;
    double a = u - i, b = v - j, c = w - k;
    if (a < 0) a = 0;
    if (a > 1) a = 1;
    if (b < 0) b = 0;
    if (b > 1) b = 1;
    if (c < 0) c = 0;
    if (c > 1) c = 1;
    const float *f = X->f;
    long sx = 1, sy = N[0], sz = (long)N[0] * N[1], o = i + j * sy + k * sz;
    double c00 = f[o] * (1 - a) + f[o + sx] * a, c10 = f[o + sy] * (1 - a) + f[o + sy + sx] * a,
           c01 = f[o + sz] * (1 - a) + f[o + sz + sx] * a, c11 = f[o + sz + sy] * (1 - a) + f[o + sz + sy + sx] * a;
    return (c00 * (1 - b) + c10 * b) * (1 - c) + (c01 * (1 - b) + c11 * b) * c;
}

/* 기울기 (중심 차분 · 간격 = 칸 하나): 여섯 자리가 모두 같은 칸 안 비율이라 비율은 한 번만 셈 · 격자 끝이면 0 을
 * 돌려줌 (flSample 여섯 번으로) */
static int flGrad(const FluNr *X, double x, double y, double z, double *g) {
    const int *N = X->N;
    double ic = 1 / X->cs, u = (x - X->lo[0]) * ic, v = (y - X->lo[1]) * ic, w = (z - X->lo[2]) * ic;
    int i = (int)u, j = (int)v, k = (int)w;
    if (!(u >= 1 && v >= 1 && w >= 1) || i > N[0] - 3 || j > N[1] - 3 || k > N[2] - 3) return 0;
    float a = (float)(u - i), b = (float)(v - j), c = (float)(w - k);
    long sy = N[0], sz = (long)N[0] * N[1];
    const float *f = X->f + i + j * sy + k * sz;
#define GX_(o, s) (f[(o) - (s)] - f[(o) + (s)])
#define GL_(o, s) (GX_(o, s) + (GX_((o) + 1, s) - GX_(o, s)) * a)
#define GP_(o, s) (GL_(o, s) + (GL_((o) + sy, s) - GL_(o, s)) * b)
    long S[3] = {1, sy, sz};
    for (int q = 0; q < 3; q++) {
        float p0 = GP_(0, S[q]), p1 = GP_(sz, S[q]);
        g[q] = p0 + (p1 - p0) * c;
    }
#undef GX_
#undef GL_
#undef GP_
    return 1;
}

static void flNormals(void *cx, int t0, int t1) {
    FluNr *X = cx;
    Flu *F = X->F;
    Model3 *md = F->md;
    double h = X->cs;
    /* 이웃 삼각형은 꼭짓점을 나눠 가짐 (자리가 비트까지 같음) → 방금 잰 기울기를 다시 씀 */
    enum { GC = 512 };
    double K[GC][3], V[GC][3];
    for (int k = 0; k < GC; k++) K[k][0] = NAN;
    for (int t = t0; t < t1; t++) {
        const double(*v)[3] = (const double(*)[3])(md->v + (long)t * 3);
        float *N = md->p[0].nrm[t];
        double e1[3] = {v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2]},
               e2[3] = {v[2][0] - v[0][0], v[2][1] - v[0][1], v[2][2] - v[0][2]}, fn[3];
        cross3(e1, e2, fn);
        for (int q = 0; q < 3; q++) {
            double x = v[q][0] + F->P[0], y = v[q][1] + F->P[1], z = v[q][2] + F->P[2];
            double g[3], l;
            unsigned long long b[3];
            memcpy(b, v[q], sizeof b);
            unsigned c = (unsigned)(((b[0] * 3 + b[1] * 5 + b[2] * 7) * 0x9e3779b97f4a7c15ull) >> 55);
            if (K[c][0] == v[q][0] && K[c][1] == v[q][1] && K[c][2] == v[q][2]) memcpy(g, V[c], sizeof g);
            else {
                if (!flGrad(X, x, y, z, g)) {
                    g[0] = flSample(X, x - h, y, z) - flSample(X, x + h, y, z);
                    g[1] = flSample(X, x, y - h, z) - flSample(X, x, y + h, z);
                    g[2] = flSample(X, x, y, z - h) - flSample(X, x, y, z + h);
                }
                memcpy(K[c], v[q], sizeof K[c]);
                memcpy(V[c], g, sizeof g);
            }
            l = sqrt(dot3g(g, g));
            if (l < 1e-12 || dot3g(g, fn) <= 0) {
                double lf = sqrt(dot3g(fn, fn));
                if (lf < 1e-12) lf = 1;
                for (int k = 0; k < 3; k++) g[k] = fn[k] / lf;
                l = 1;
            }
            for (int k = 0; k < 3; k++) N[q * 3 + k] = (float)(g[k] / l);
        }
    }
}

static void fluCap(Flu *F, int nt) { /* 모델 칸이 늘 때만 삼각형 번호 · UV 를 채움 (늘 같은 값) */
    Model3 *md = F->md;
    Part3 *pt = &md->p[0];
    if (nt <= F->tcap) return;
    int c2 = F->tcap ? F->tcap : 1024;
    while (c2 < nt) c2 *= 2;
    md->v = jb_realloc(md->v, sizeof(double) * 3 * (c2 * 3 + 1));
    pt->t = jb_realloc(pt->t, sizeof(int) * 3 * (c2 + 1));
    pt->uv = jb_realloc(pt->uv, sizeof(float) * 6 * (c2 + 1));
    pt->nrm = jb_realloc(pt->nrm, sizeof(float) * 9 * (c2 + 1)); /* 꼭짓점 법선 (부드러운 음영) */
    pt->fm = jb_realloc(pt->fm, sizeof(float) * 3 * (c2 + 1)); /* 꼭짓점 거품 */
    for (int k = F->tcap; k < c2; k++) {
        pt->t[k][0] = k * 3;
        pt->t[k][1] = k * 3 + 1;
        pt->t[k][2] = k * 3 + 2;
        for (int q = 0; q < 6; q++) pt->uv[k][q] = 0;
    }
    F->tcap = c2;
}

static void fluMesh(Flu *F) { /* 입자 → 장 (격자) → 등치면 삼각형 → 모델 (오브젝트 자리 P 기준) */
    Model3 *md = F->md;
    Part3 *pt = &md->p[0];
    if (!F->n) {
        md->nv = 0;
        pt->ntri = 0;
        md->rad = 0;
        md->bbV = NULL;
        return;
    }
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}, Rs = FLU_RS * F->sp;
    const double *px = F->x;
    for (int i = 0; i < F->n; i++)
        for (int a = 0; a < 3; a++) {
            double v = px[i * 3 + a];
            if (v < lo[a]) lo[a] = v;
            if (v > hi[a]) hi[a] = v;
        }
    double cs = FLU_CS * F->sp;
    int N[3];
    {
        long t0 = 1;
        for (int a = 0; a < 3; a++) t0 *= (long)ceil((hi[a] - lo[a] + 2 * (Rs + cs)) / cs) + 1;
        /* 멀리 튄 외톨이 방울 하나 때문에 격자 전체가 거칠어지지 않게: 상자는 덩어리 (이웃 3 이상) 로만 · 상자 밖
       * 방울은 안 그림 */
        if (t0 > FLU_GMAX && F->nn) {
            double l2[3] = {1e30, 1e30, 1e30}, h2[3] = {-1e30, -1e30, -1e30};
            for (int i = 0; i < F->n; i++) {
                if (F->nn[i] < 3) continue;
                for (int a = 0; a < 3; a++) {
                    double v = px[i * 3 + a];
                    if (v < l2[a]) l2[a] = v;
                    if (v > h2[a]) h2[a] = v;
                }
            }
            if (l2[0] < 1e29) {
                memcpy(lo, l2, sizeof lo);
                memcpy(hi, h2, sizeof hi);
            }
        }
    }
    md->liq = 1;
    md->liqY = (float)lo[1];
    /* 흐림 (이항 5 칸 × FLU_BLUR) 이 격자 밖을 0 으로 봐서 끝 (물줄기 아래 끝 · 튄 방울) 이 깎이던 것 — 그만큼 여유
     * */
    for (int a = 0; a < 3; a++) {
        double mg = Rs + cs + (ENVON("JDH_FLUNOBLUR") ? 0 : 2 * FLU_BLUR * cs);
        lo[a] -= mg;
        hi[a] += mg;
    }
    for (;;) {
        long tot = 1;
        for (int a = 0; a < 3; a++) {
            N[a] = (int)ceil((hi[a] - lo[a]) / cs) + 1;
            tot *= N[a];
        }
        if (tot <= FLU_GMAX) break;
        cs *= 1.15;
    }
    long tot = (long)N[0] * N[1] * N[2];
    if (tot > F->fcap) {
        F->fcap = (int)tot;
        F->fld = jb_realloc(F->fld, sizeof(float) * tot);
    }
    memset(F->fld, 0, sizeof(float) * tot);
    FluMx X = {F, lo, cs, Rs, N, (int)ceil(Rs / cs), F->fI / 0.7 - 1, px, 0};
    if (X.Rc > 7) X.Rc = 7;
    pforT(N[2], flSplat, &X, F->n > 1500 ? 4 : 1 << 30); /* z 판을 나눠 여러 스레드로 (스레드마다 자기 판만 씀) */
    if (!ENVON("JDH_FLUNOBLUR"))
        for (int it = 0; it < FLU_BLUR; it++)
            for (int ax = 0; ax < 3; ax++) {
                FluBl B = {F->fld, N, ax};
                int o1 = ax == 0 ? 1 : 0, o2 = ax == 2 ? 1 : 2;
                pforT(N[o1] * N[o2], flBlur, &B, F->n > 1500 ? 64 : 1 << 30);
            }
    FluIso I = {F, F->fld, N, lo, cs, (float)F->fI, FLU_ICH};
    pforT(FLU_ICH, flIso, &I,
          F->n > 1500 ? 1 : 1 << 30); /* z 판 묶음마다 등치면 (묶음마다 자기 삼각형 칸 · 여러 스레드) */
    /* 칸이 모자란 묶음은 늘려 다시 (처음 몇 번만) */
    for (int c = 0; c < FLU_ICH; c++)
        while (ISO_N[c] >= ISO_C[c] && ISO_C[c] < FLU_TRI) {
            ISO_C[c] = ISO_C[c] ? ISO_C[c] * 2 : 4096;
            if (ISO_C[c] > FLU_TRI) ISO_C[c] = FLU_TRI;
            ISO_B[c] = jb_realloc(ISO_B[c], sizeof(double) * 9 * ISO_C[c]);
            flIso(&I, c, c + 1);
        }
    int nt = 0;
    for (int c = 0; c < FLU_ICH; c++) {
        ISO_O[c] = nt;
        if (nt + ISO_N[c] > FLU_TRI) ISO_N[c] = FLU_TRI - nt;
        nt += ISO_N[c];
    }
    fluCap(F, nt);
    /* 오브젝트 자리 기준으로 모델에 (묶음마다 자기 자리 · 여러 스레드) */
    pforT(FLU_ICH, flIsoCopy, &I, F->n > 1500 ? 1 : 1 << 30);
    md->nv = nt * 3;
    pt->ntri = nt;
    md->rad = 0;
    md->bbV = NULL;
    if (pt->fm && nt) memset(pt->fm, 0, sizeof(float) * 3 * nt);
    if (!ENVON("JDH_FLUFLAT")) {
        FluNr R = {F, F->fld, N, lo, cs, 0};
        pforT(nt, flNormals, &R, nt > 4000 ? 512 : 1 << 30);
    } else
        for (int t = 0; t < nt; t++) {
            const double(*v)[3] = (const double(*)[3])(md->v + (long)t * 3);
            double e1[3] = {v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2]},
                   e2[3] = {v[2][0] - v[0][0], v[2][1] - v[0][1], v[2][2] - v[0][2]}, m[3];
            cross3(e1, e2, m);
            double l = sqrt(dot3g(m, m));
            if (l < 1e-12) l = 1;
            for (int q = 0; q < 9; q++) pt->nrm[t][q] = (float)(m[q % 3] / l);
        }
}
