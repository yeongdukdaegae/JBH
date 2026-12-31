/* o5_builtin.c — 기본 모델 (나무 · 바위 …)
 * oje.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- Terra 흩뿌리기의 기본 모델 — "pine" (침엽수 6) · "oak" (활엽수 5) · "bush" (덤불 1.2) · "rock" (바위 1)
 * · 세계 단위 · 밑동 = y 0 · 부분 1 = 줄기 (바위는 하나) ---------- */
static double bnz(int seed, int i) {
    unsigned h = (unsigned)(i * 374761393 + seed * 668265263);
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0xffff) / 65535.0 * 2 - 1;
}

/* 원뿔대 옆면 (위 r1 = 0 이면 원뿔) + 아래 뚜껑 */
static void bCyl(MB *b, int P, double y0, double y1, double r0, double r1, int seg) {
    int base = b->m->nv;
    for (int i = 0; i < seg; i++) {
        double a = 2 * M_PI * i / seg;
        mbV(b, r0 * sin(a), y0, r0 * cos(a));
        mbV(b, r1 * sin(a), y1, r1 * cos(a));
    }
    int ctr = mbV(b, 0, y0, 0);
    for (int i = 0; i < seg; i++) {
        int a0 = base + i * 2, a1 = base + ((i + 1) % seg) * 2;
        mbTri(b, P, a0, a1, a0 + 1, NULL);
        if (r1 > 0) mbTri(b, P, a0 + 1, a1, a1 + 1, NULL);
        mbTri(b, P, ctr, a1, a0, NULL);
    }
}

static void bIcoN(MB *b, int P, const double *c, double r, double sy, double amp, int seed, int nit);

static void bIco(MB *b, int P, const double *c, double r, double sy, double amp, int seed) {
    bIcoN(b, P, c, r, sy, amp, seed, 2);
}

/* 울퉁불퉁한 구 (정이십면체 nit 번 나눔 · 2 = 삼각형 320 · 1 = 80 · 0 = 20) */
static void bIcoN(MB *b, int P, const double *c, double r, double sy, double amp, int seed, int nit) {
    static const double t = 1.6180339887;
    double V[162][3];
    int F[320][3], nv = 12, nf = 20;
    double v0[12][3] = {{-1, t, 0},  {1, t, 0},  {-1, -t, 0}, {1, -t, 0}, {0, -1, t},  {0, 1, t},
                        {0, -1, -t}, {0, 1, -t}, {t, 0, -1},  {t, 0, 1},  {-t, 0, -1}, {-t, 0, 1}};
    int f0[20][3] = {{0, 11, 5},  {0, 5, 1},  {0, 1, 7},  {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4},
                     {11, 10, 2}, {10, 7, 6}, {7, 1, 8},  {3, 9, 4},  {3, 4, 2},   {3, 2, 6}, {3, 6, 8},
                     {3, 8, 9},   {4, 9, 5},  {2, 4, 11}, {6, 2, 10}, {8, 6, 7},   {9, 8, 1}};
    memcpy(V, v0, sizeof v0);
    memcpy(F, f0, sizeof f0);
    for (int it = 0; it < nit; it++) {
        int nf2 = 0, F2[320][3], key[640][3], nk = 0;
        for (int f = 0; f < nf; f++) {
            int m[3];
            for (int e = 0; e < 3; e++) {
                int a = F[f][e], c2 = F[f][(e + 1) % 3], lo = a < c2 ? a : c2, hi = a < c2 ? c2 : a, found = -1;
                for (int k = 0; k < nk; k++)
                    if (key[k][0] == lo && key[k][1] == hi) {
                        found = key[k][2];
                        break;
                    }
                if (found < 0) {
                    for (int q = 0; q < 3; q++) V[nv][q] = (V[a][q] + V[c2][q]) / 2;
                    found = nv++;
                    key[nk][0] = lo;
                    key[nk][1] = hi;
                    key[nk][2] = found;
                    nk++;
                }
                m[e] = found;
            }
            int a = F[f][0], bb = F[f][1], cc = F[f][2];
            int T[4][3] = {{a, m[0], m[2]}, {bb, m[1], m[0]}, {cc, m[2], m[1]}, {m[0], m[1], m[2]}};
            for (int k = 0; k < 4; k++) memcpy(F2[nf2++], T[k], sizeof T[k]);
        }
        memcpy(F, F2, sizeof(int) * 3 * nf2);
        nf = nf2;
    }
    int base = b->m->nv;
    for (int i = 0; i < nv; i++) {
        double L = sqrt(V[i][0] * V[i][0] + V[i][1] * V[i][1] + V[i][2] * V[i][2]),
               k = r * (1 + amp * bnz(seed, i)) / L;
        mbV(b, c[0] + V[i][0] * k, c[1] + V[i][1] * k * sy, c[2] + V[i][2] * k);
    }
    /* 바깥에서 볼 때 시계 반대 (cross(b − a, c − a) = 바깥) */
    for (int f = 0; f < nf; f++) mbTri(b, P, base + F[f][0], base + F[f][1], base + F[f][2], NULL);
}

/* ---------- 현실적인 나무 — "realoak" · "realbirch" · "realpine" · 가지가 재귀로 갈라지는 줄기 (텍스쳐
 * terra/bark.png) + 끝가지의 잎 카드 (투명 잎 묶음 · 양면) ---------- */
/* lo = 멀리서 쓰는 간단한 판 */
typedef struct {
    MB *b;
    int PB, PL;
    unsigned rs;
    int kind;
    double card;
    int maxD, lo;
    int nst, st[16][2];
} TreeB; /* st = 줄기 꼭짓점 범위 (부딪힘 모양) */

static double trR(TreeB *t) {
    t->rs ^= t->rs << 13;
    t->rs ^= t->rs >> 17;
    t->rs ^= t->rs << 5;
    return (t->rs & 0xffffff) / 16777216.0;
}

static void v3n(double *a) {
    double L = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    if (L > 1e-12) {
        a[0] /= L;
        a[1] /= L;
        a[2] /= L;
    }
}

static void v3x(const double *a, const double *c, double *o) {
    double x = a[1] * c[2] - a[2] * c[1], y = a[2] * c[0] - a[0] * c[2], z = a[0] * c[1] - a[1] * c[0];
    o[0] = x;
    o[1] = y;
    o[2] = z;
}

static void perpOf(const double *d, double *u) {
    double a[3] = {fabs(d[1]) < 0.9 ? 0 : 1, fabs(d[1]) < 0.9 ? 1 : 0, 0};
    v3x(a, d, u);
    v3n(u);
}

static void rotAx(double *v, const double *ax, double ang) { /* 로드리게스 */
    double c = cos(ang), s_ = sin(ang), k[3];
    v3x(ax, v, k);
    double d = ax[0] * v[0] + ax[1] * v[1] + ax[2] * v[2];
    for (int q = 0; q < 3; q++) v[q] = v[q] * c + k[q] * s_ + ax[q] * d * (1 - c);
}

/* 그림 아래 가운데 = A · 위 = g 쪽 · 가로 = sd · 양면 */
static void leafCard(TreeB *t, const double *A, const double *g, const double *sd, double S) {
    MB *b = t->b;
    int v0 = mbV(b, A[0] - sd[0] * S / 2, A[1] - sd[1] * S / 2, A[2] - sd[2] * S / 2),
        v1 = mbV(b, A[0] + sd[0] * S / 2, A[1] + sd[1] * S / 2, A[2] + sd[2] * S / 2);
    int v2 = mbV(b, A[0] + sd[0] * S / 2 + g[0] * S, A[1] + sd[1] * S / 2 + g[1] * S, A[2] + sd[2] * S / 2 + g[2] * S),
        v3 = mbV(b, A[0] - sd[0] * S / 2 + g[0] * S, A[1] - sd[1] * S / 2 + g[1] * S, A[2] - sd[2] * S / 2 + g[2] * S);
    float a[6] = {0, 1, 1, 1, 1, 0}, c[6] = {0, 1, 1, 0, 0, 0}, ar[6] = {0, 1, 1, 0, 1, 1}, cr[6] = {0, 1, 0, 0, 1, 0};
    mbTri(b, t->PL, v0, v1, v2, a);
    mbTri(b, t->PL, v0, v2, v3, c);
    mbTri(b, t->PL, v0, v2, v1, ar);
    mbTri(b, t->PL, v0, v3, v2, cr);
}

/* 잎 묶음: 엇갈린 카드 둘 (가지 방향 + 위쪽 · 아무렇게나 돌림) */
static void leafTuft(TreeB *t, const double *A, const double *dir, double S) {
    double g[3] = {dir[0] + (trR(t) - 0.5) * 0.9, dir[1] + (t->kind == 2 ? -0.15 : 0.35) + (trR(t) - 0.5) * 0.5,
                   dir[2] + (trR(t) - 0.5) * 0.9};
    v3n(g);
    double sd[3];
    perpOf(g, sd);
    rotAx(sd, g, trR(t) * M_PI);
    double k = S * (0.8 + 0.4 * trR(t)) * (t->lo ? (t->kind == 1 ? 1.9 : 1.45) : 1);
    leafCard(t, A, g, sd, k);
    if (!t->lo) {
        double s2[3] = {sd[0], sd[1], sd[2]};
        rotAx(s2, g, M_PI / 2);
        leafCard(t, A, g, s2, k * 0.9);
    }
}

static void branch(TreeB *t, const double *P0, const double *D0, double len, double rad, int depth) {
    int lo = t->lo,
        nseg = depth == 0   ? (lo ? 3 : 5)
               : depth == 1 ? (lo || t->kind == 2 ? 2 : 3)
                            : (lo ? 1 : 2),
        ring = depth == 0   ? (lo ? 5 : 8)
               : depth == 1 ? (lo             ? 3
                               : t->kind == 2 ? 4
                                              : 5)
                            : (lo ? 3 : 4);
    double P[6][3], D[6][3], R[6];
    memcpy(P[0], P0, sizeof P[0]);
    memcpy(D[0], D0, sizeof D[0]);
    R[0] = rad;
    double tip = t->kind == 2 && depth == 0 ? 0.04 : 0.55; /* 끝 굵기 / 처음 굵기 */
    for (int i = 1; i <= nseg; i++) {
        double d[3];
        memcpy(d, D[i - 1], sizeof d);
        double wob = depth == 0 ? (t->kind == 2 ? 0.03 : 0.07) : 0.28,
               tro = t->kind == 2 ? (depth ? -0.06 : 0) : (depth ? 0.12 : 0.04);
        d[0] += (trR(t) - 0.5) * wob;
        d[2] += (trR(t) - 0.5) * wob;
        d[1] += tro;
        v3n(d);
        memcpy(D[i], d, sizeof d);
        for (int q = 0; q < 3; q++) P[i][q] = P[i - 1][q] + d[q] * len / nseg;
        R[i] = rad * (1 - (1 - tip) * i / nseg);
    }
    /* 고리 (평행 이동한 틀) · u = 둘레 0 ~ 1 (이음매 꼭짓점 둘) · v = 마디마다 0 ↔ 1 번갈아 (이음매 없음) */
    MB *b = t->b;
    int base = b->m->nv;
    double u[3];
    perpOf(D[0], u);
    /* 줄기 (덤불 = 밑동 줄기들) */
    if (depth == (t->kind == 3) && t->nst < 16) {
        t->st[t->nst][0] = base;
        t->st[t->nst][1] = base + (nseg + 1) * (ring + 1);
        t->nst++;
    }
    for (int i = 0; i <= nseg; i++) {
        double dd = u[0] * D[i][0] + u[1] * D[i][1] + u[2] * D[i][2];
        for (int q = 0; q < 3; q++) u[q] -= dd * D[i][q];
        v3n(u);
        double w[3];
        v3x(u, D[i], w);
        for (int k = 0; k <= ring; k++) {
            double a = 2 * M_PI * k / ring, cs = cos(a), sn = sin(a);
            mbV(b, P[i][0] + R[i] * (sn * u[0] + cs * w[0]), P[i][1] + R[i] * (sn * u[1] + cs * w[1]),
                P[i][2] + R[i] * (sn * u[2] + cs * w[2]));
        }
    }
    for (int i = 0; i < nseg; i++)
        for (int k = 0; k < ring; k++) {
            int a0 = base + i * (ring + 1) + k, a1 = a0 + 1, t0 = a0 + ring + 1, t1 = t0 + 1;
            float u0 = (float)k / ring, u1 = (float)(k + 1) / ring, v0 = (float)(i & 1), v1 = 1 - v0;
            float A1[6] = {u0, v0, u1, v0, u0, v1}, A2[6] = {u0, v1, u1, v0, u1, v1};
            mbTri(b, t->PB, a0, a1, t0, A1);
            mbTri(b, t->PB, t0, a1, t1, A2);
        }
    if (depth >= t->maxD) { /* 끝가지: 잎 묶음 */
        int nl = lo ? (t->kind == 2 ? 2 : 1) : t->kind == 0 ? 4 : 3;
        for (int k = 0; k < nl; k++) {
            double f = 0.35 + 0.65 * (k + 1) / nl;
            int i = (int)(f * nseg);
            if (i > nseg) i = nseg;
            double A[3];
            for (int q = 0; q < 3; q++) A[q] = P[0][q] + (P[nseg][q] - P[0][q]) * f;
            leafTuft(t, A, D[i], t->card);
        }
        return;
    }
    /* 곁가지 */
    int nc;
    double t0, a0, a1, lr, rr;
    if (t->kind == 2) {
        nc = depth == 0 ? 0 : 5;
        t0 = 0.2;
        a0 = 0.7;
        a1 = 1.1;
        lr = 0.32;
        rr = 0.5;
    } else if (t->kind == 1) {
        nc = depth == 0 ? 7 : 4;
        t0 = depth == 0 ? 0.38 : 0.25;
        a0 = 0.45;
        a1 = 0.75;
        lr = depth == 0 ? 0.42 : 0.55;
        rr = 0.45;
    } else {
        nc = depth == 0 ? 7 : 5;
        t0 = depth == 0 ? 0.5 : 0.25;
        a0 = depth == 0 ? 0.55 : 0.6;
        a1 = depth == 0 ? 1.0 : 1.0;
        lr = depth == 0 ? 0.78 : 0.6;
        rr = 0.6;
    }
    if (lo) nc = nc * 2 / 3 + (nc > 1);
    double phi = trR(t) * 2 * M_PI;
    for (int c = 0; c < nc; c++) {
        double f = t0 + (1 - t0) * (c + 0.5 + (trR(t) - 0.5) * 0.4) / nc;
        int i = (int)(f * nseg);
        if (i >= nseg) i = nseg - 1;
        double fr = f * nseg - i;
        double A[3], d[3], r = R[i] + (R[i + 1] - R[i]) * fr;
        for (int q = 0; q < 3; q++) {
            A[q] = P[i][q] + (P[i + 1][q] - P[i][q]) * fr;
            d[q] = D[i + 1][q];
        }
        double ax[3];
        perpOf(d, ax);
        rotAx(ax, d, phi);
        phi += 2.39996 + (trR(t) - 0.5) * 0.5; /* 황금각 */
        double nd[3] = {d[0], d[1], d[2]};
        rotAx(nd, ax, a0 + (a1 - a0) * trR(t));
        double L = len * lr * (t->kind == 0 && depth == 0 ? 1 : 1.15 - 0.5 * f) * (0.85 + 0.3 * trR(t));
        branch(t, A, nd, L, fmax(r * rr, 0.012), depth + 1);
    }
    if (t->kind != 2 || depth > 0) {
        double A[3];
        memcpy(A, P[nseg], sizeof A);
        leafTuft(t, A, D[nseg], t->card);
    }
}

static void pineTree(TreeB *t) { /* 침엽수: 곧은 줄기 + 층층이 수평 가지 (아래가 길게 · 원뿔) + 가지마다 바늘잎 카드 */
    double P0[3] = {0, -0.15, 0}, D0[3] = {0, 1, 0}, H = 9.5;
    branch(t, P0, D0, H, 0.26, 0);
    double phi = 0;
    for (double y = 1.6; y < H - 0.3; y += (t->lo ? 0.85 : 0.6) + 0.15 * trR(t)) {
        double f = y / H, L = 3.3 * (1 - f) + 0.35;
        int nb = t->lo ? 4 : 4 + (int)(trR(t) * 3);
        for (int k = 0; k < nb; k++) {
            double a = phi + 2 * M_PI * k / nb + (trR(t) - 0.5) * 0.5, A[3] = {0, y, 0},
                   d[3] = {sin(a), -0.12 - 0.25 * (1 - f) + (trR(t) - 0.5) * 0.15, cos(a)};
            v3n(d);
            branch(t, A, d, L * (0.85 + 0.3 * trR(t)), 0.05 + 0.06 * (1 - f), 1);
        }
        phi += 0.7;
    }
    double A[3] = {0, H - 0.25, 0}, up[3] = {0, 1, 0};
    leafTuft(t, A, up, t->card * 1.2);
    leafTuft(t, A, up, t->card);
}

static Model3 *farTree(int kind) { /* 아주 멀리 (화면 30 픽셀 아래): 줄기 기둥 + 수관 덩어리 (색만 · 삼각형 수십 개) */
    MB b;
    Model3 *m = mbNew(kind == 0 ? "realoak" : kind == 1 ? "realbirch" : kind == 2 ? "realpine" : "realbush", &b);
    int T = mbPart(&b, kind == 1 ? "#cfc8b8" : "#5a4632"), L = mbPart(&b, kind == 0   ? "#465c30"
                                                                          : kind == 1 ? "#66793f"
                                                                          : kind == 2 ? "#33482f"
                                                                                      : "#4a5f34");
    if (kind == 2) {
        bCyl(&b, T, -0.15, 2.0, 0.26, 0.2, 5);
        bCyl(&b, L, 1.4, 6.6, 3.3, 0, 7);
        bCyl(&b, L, 5.0, 9.9, 1.9, 0, 6);
    } else if (kind == 3) {
        double c[3] = {0, 0.75, 0};
        bIcoN(&b, L, c, 0.95, 0.75, 0.12, 31, 0);
    } else { /* 활엽수: 수관 = 작은 덩어리 일곱 (가운데 + 둘레 여섯 · 짙은 색 / 옅은 색) — 덩어리 하나면 막대사탕처럼 보임 */
        int L2 = mbPart(&b, kind == 0 ? "#58703c" : "#788c4e");
        double cy = kind == 0 ? 5.6 : 6.4, R = kind == 0 ? 3.6 : 2.3, sy = kind == 0 ? 0.75 : 1.25;
        if (kind == 0) bCyl(&b, T, -0.15, 3.4, 0.34, 0.24, 5);
        else bCyl(&b, T, -0.15, 4.5, 0.16, 0.1, 5);
        double c0[3] = {0, cy + 0.15 * R * sy, 0};
        bIcoN(&b, L, c0, 0.62 * R, sy, 0.2, 11 + kind, 0);
        for (int k = 0; k < 6; k++) {
            double a = k * 1.0472 + 0.4 * kind,
                   c[3] = {cos(a) * 0.55 * R, cy + ((k & 1) ? 0.25 : -0.2) * R * sy, sin(a) * 0.55 * R};
            bIcoN(&b, (k & 1) ? L2 : L, c, (0.5 + 0.06 * (k % 3)) * R, sy, 0.25, 21 + k * 7 + kind, 0);
        }
    }
    free(b.capt);
    m->own = 1;
    return m;
}

/* 나무 음영: 잎 카드의 법선 = 수관 가운데에서 바깥쪽 (카드마다 제멋대로인 명암 대신 덩어리로 둥글게) · 줄기 = 이웃
 * 면의 평균 */
static void crownNormals(Model3 *m, int PB, int PL) {
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    Part3 *L = &m->p[PL], *W = &m->p[PB];
    for (int t = 0; t < L->ntri; t++)
        for (int k = 0; k < 3; k++)
            for (int q = 0; q < 3; q++) {
                double v = m->v[L->t[t][k]][q];
                lo[q] = fmin(lo[q], v);
                hi[q] = fmax(hi[q], v);
            }
    double c[3], r[3];
    for (int q = 0; q < 3; q++) {
        c[q] = (lo[q] + hi[q]) / 2;
        r[q] = fmax((hi[q] - lo[q]) / 2, 1e-3);
    }
    c[1] -= r[1] * 0.35;
    L->nrm = jb_alloc(sizeof(float) * 9 * (L->ntri + 1));
    for (int t = 0; t < L->ntri; t++)
        for (int k = 0; k < 3; k++) {
            const double *v = m->v[L->t[t][k]];
            double n[3];
            for (int q = 0; q < 3; q++) n[q] = (v[q] - c[q]) / (r[q] * r[q]) * r[1];
            v3n(n);
            n[1] += 0.25;
            v3n(n);
            for (int q = 0; q < 3; q++) L->nrm[t][k * 3 + q] = (float)n[q];
        }
    double(*S)[3] = jb_calloc(sizeof(double) * 3 * (m->nv + 1));
    W->nrm = jb_alloc(sizeof(float) * 9 * (W->ntri + 1));
    for (int t = 0; t < W->ntri; t++) {
        const double *A = m->v[W->t[t][0]], *B = m->v[W->t[t][1]], *C = m->v[W->t[t][2]];
        double a[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]}, b[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]}, n[3];
        v3x(a, b, n);
        for (int k = 0; k < 3; k++)
            for (int q = 0; q < 3; q++) S[W->t[t][k]][q] += n[q];
    }
    for (int t = 0; t < W->ntri; t++)
        for (int k = 0; k < 3; k++) {
            double n[3];
            memcpy(n, S[W->t[t][k]], sizeof n);
            v3n(n);
            for (int q = 0; q < 3; q++) W->nrm[t][k * 3 + q] = (float)n[q];
        }
    free(S);
    m->leafy = 1;
}

static Model3 *realTree(int kind, int lo) {
    MB b;
    Model3 *m = mbNew(kind == 0 ? "realoak" : kind == 1 ? "realbirch" : kind == 2 ? "realpine" : "realbush", &b);
    TreeB t = {&b,
               mbPart(&b, "#ffffff"),
               mbPart(&b, "#ffffff"),
               0x9e3779b9u ^ (unsigned)(kind * 7919 + 1),
               kind,
               kind == 0   ? 2.0
               : kind == 1 ? 1.15
               : kind == 2 ? 1.35
                           : 0.85,
               kind >= 2 ? 1 : 2,
               lo};
    m->p[0].texPath = kind == 1 ? "terra/birchbark.png" : "terra/bark.png";
    m->p[1].texPath = kind == 0 || kind == 3 ? "terra/leaves.png"
                      : kind == 1            ? "terra/birchleaves.png"
                                             : "terra/needles.png";
    if (kind == 2) pineTree(&t);
    else if (kind == 3) { /* 덤불: 밑동에서 갈라진 줄기 여럿 (높이 ~1.3) */ int ns = lo ? 4 : 6;
        double phi = 0;
        for (int k = 0; k < ns; k++) {
            double a = 0.35 + 0.55 * trR(&t), P0[3] = {0, -0.1, 0},
                   D0[3] = {sin(a) * sin(phi), cos(a), sin(a) * cos(phi)};
            branch(&t, P0, D0, 1.0 + 0.5 * trR(&t), 0.04, 1);
            phi += 2.39996;
        }
    } else {
        double P0[3] = {0, -0.15, 0}, D0[3] = {0, 1, 0};
        if (kind == 0) branch(&t, P0, D0, 3.6, 0.34, 0);
        else branch(&t, P0, D0, 7.5, 0.16, 0);
    }
    free(b.capt);
    crownNormals(m, t.PB, t.PL);
    if (!lo) { /* 부딪힘 모양 = 줄기 고리만 (잎 · 곁가지 없음) */
        MB c;
        Model3 *cm = mbNew(m->name, &c);
        int P = mbPart(&c, "#ffffff"), *map = jb_alloc(sizeof(int) * (m->nv ? m->nv : 1));
        for (int i = 0; i < m->nv; i++) map[i] = -1;
        for (int s = 0; s < t.nst; s++)
            for (int i = t.st[s][0]; i < t.st[s][1]; i++) map[i] = mbV(&c, m->v[i][0], m->v[i][1], m->v[i][2]);
        Part3 *pb = &m->p[t.PB];
        for (int i = 0; i < pb->ntri; i++) {
            int *q = pb->t[i];
            if (map[q[0]] >= 0 && map[q[1]] >= 0 && map[q[2]] >= 0) mbTri(&c, P, map[q[0]], map[q[1]], map[q[2]], NULL);
        }
        free(map);
        free(c.capt);
        m->col = cm;
        m->lod = realTree(kind, 1);
        m->lod->lod = farTree(kind);
    }
    if (getenv("JDH_TREE_STATS")) {
        int n = 0;
        for (int k = 0; k < m->np; k++) n += m->p[k].ntri;
        fprintf(stderr, "tree %s lo=%d tris=%d\n", m->name, lo, n);
    }
    return m;
}

Model3 *m3_builtin(const char *kind) {
    static Model3 *C[8];
    static const char *K[8] = {"pine", "oak", "bush", "rock", "realoak", "realbirch", "realpine", "realbush"};
    int ix = -1;
    for (int i = 0; i < 8; i++)
        if (!strcmp(kind, K[i])) ix = i;
    if (ix < 0) return NULL;
    if (C[ix]) return C[ix];
    if (ix >= 4) return C[ix] = realTree(ix - 4, 0);
    Model3 *L3[3];
    for (int det = 2; det >= 0; det--) { /* det 2 = 가까이 · 1 · 0 = 멀리 (render3dIn 이 화면 크기로 고름) */
        MB b;
        Model3 *m = mbNew(K[ix], &b);
        int sg = det == 2 ? 0 : det == 1 ? -2 : -4;
        if (ix == 0) { /* 침엽수: 줄기 + 원뿔 네 겹 */
            int T = mbPart(&b, "#5b3d24"), L = mbPart(&b, "#2c5a2e");
            bCyl(&b, T, -0.15, 1.6, 0.22, 0.14, 7 + sg / 2);
            double tier[4][3] = {{1.0, 2.6, 1.55}, {2.1, 2.3, 1.2}, {3.1, 2.0, 0.9}, {4.0, 2.0, 0.6}};
            for (int k = 0; k < 4; k += det ? 1 : 2)
                bCyl(&b, L, tier[k][0], tier[k][0] + tier[k][1] + (det ? 0 : 1.0), tier[k][2], 0, 9 + sg);
        } else if (ix == 1) { /* 활엽수: 줄기 + 둥근 수관 덩어리 넷 */
            int T = mbPart(&b, "#6a4a2e"), L = mbPart(&b, "#3f7a34");
            bCyl(&b, T, -0.15, 2.4, 0.3, 0.18, 7 + sg / 2);
            double cl[4][4] = {
                {0, 3.2, 0, 1.35}, {0.8, 2.8, 0.3, 1.0}, {-0.7, 2.9, -0.4, 1.05}, {0.1, 3.9, -0.2, 0.95}};
            if (det)
                for (int k = 0; k < 4; k++) bIcoN(&b, L, cl[k], cl[k][3], 0.85, 0.14, 11 + k, det);
            else {
                double c[3] = {0.05, 3.3, -0.05};
                bIcoN(&b, L, c, 1.75, 0.8, 0.1, 11, 1);
            }
        } else if (ix == 2) { /* 덤불 */
            int L = mbPart(&b, "#3b6a2c");
            double cl[3][4] = {{0, 0.45, 0, 0.6}, {0.45, 0.35, 0.15, 0.42}, {-0.35, 0.38, -0.25, 0.45}};
            if (det)
                for (int k = 0; k < 3; k++) bIcoN(&b, L, cl[k], cl[k][3], 0.8, 0.18, 31 + k, det);
            else {
                double c[3] = {0.03, 0.42, -0.03};
                bIcoN(&b, L, c, 0.8, 0.75, 0.15, 31, 0);
            }
        } else { /* 바위: 납작하고 울퉁불퉁 · 밑은 조금 묻힘 */
            int R = mbPart(&b, "#69645d");
            double c[3] = {0, 0.12, 0}; /* 지형 바위와 비슷한 어두운 색 · 반쯤 묻힘 */
            bIcoN(&b, R, c, 0.6, 0.65, 0.22, 77, det);
        }
        free(b.capt);
        L3[det] = m;
    }
    L3[2]->lod = L3[1];
    L3[1]->lod = L3[0];
    C[ix] = L3[2];
    return L3[2];
}
