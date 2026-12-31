/* gfx/g07a_body.c — 말랑한 몸: 모양 · 변형 · 부딪힘
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---------- wakppuBall 3단계 — 진짜 소프트바디 · 고무막 (3D · jook 와 같은 걸음) ----------
 *   wak.setSoftBody("id", 1): 말랑한 jook 몸 (상자 · 공) 을 마디 입자로 — 모양 맞추기 (shape matching: 돌림 + 부피를
 *     지키는 늘임) 로 원래 모양을 찾아가고
 *     입자 하나하나가 바닥 · 다른 몸 · 고무막 · 다른 소프트바디에 부딪힘 → 충돌 모양도 실제로 찌그러짐 · 모델은 그
 *       마디 (2단계 격자) 를 따라 그려짐
 *   wak.setMembrane([x, y, z], [w, d], "id", 강성, 색): 네 변이 고정된 고무막 (격자 입자 · XPBD 길이 묶음) — 공 ·
 *     상자 · 소프트바디가 떨어지면 출렁이며 튕겨 냄
 *   jook 가 1/480 초씩 (wak 가 있을 때만) 걷고, 한 걸음마다 단단한 몸 → 입자 (위치 기반 · 서로 밀어냄: 질량 비) */
/* hn = 쉴 때 마디가 퍼진 반 크기 (몸 틀 축) · nl = 축마다 칸 수 */
typedef struct SB {
    int np, nc;
    int (*cs)[2];
    double *cl, *cll;
    unsigned char *ok, *lk;
    int *comp, ncomp, split, cdirty, big;
    double *kc, *kR, *kG, *kq, *krc, *kAI;
    int *kn;
    double *x, *xp, *v, *r, *r0, *ep, A0I[9];
    int plas;
    unsigned char *surf;
    double pr, im, mu, bl[3], c[3], R[9], G[9], om, q[4], AqqI[9], last[3], lastV[3], vc[3], rad, hn[3];
    int hit, nl, nla[3];
    const char *hitId;
    double rn[3], vin, rN[3], rt, re;
    int rc;
    const char *rId, *rIdNow;
    double tsim, *bt;
    unsigned char *gone, *cgone;
} SB;

/* tsim = 이 몸의 시뮬레이션 시간 (초) · bt = 마디가 떨어져 나온 시각 (−1 = 큰 조각) · gone = 사라진 마디 · cgone = 조각마다 */ /* rn · rc = 이 걸음에 단단한 몸과 닿은 법선 합 · vin = 이번 부딪힘의 다가온 빠르기 · rN · rId = 그 법선 · 몸 · rt = 떨어진 뒤 시간 · re = 반발계수 */

typedef struct Memb {
    const char *id;
    Model3 *md;
    int nx, nz, np, nc;
    double *x, *xp, *v;
    int (*cs)[2];
    double *cl;
    unsigned char *pin;
    double x0, z0, y0, dx, dz, pr, im, alpha, w, d;
    /* mat = 입힌 머티리얼 (setAdvMate) · ok = 연결부가 살아 있음 · li = 마디마다 [오른쪽, 앞, 대각 a-d, 대각 c-e]
     * 연결 번호 · vul = setVunerable · t0 · u0 = 처음 삼각형 (찢어지면 빼고 다시 씀) */
    const char *mat;
    double k, P[3];
    char color[8];
    int conn, rup, torn, tdirty;
    double lim;
    unsigned char *ok;
    int *li;
    double *vul, selfRes;
    int inv;
    int (*t0[2])[3];
    float (*u0[2])[6];
    int n0[2];
} Memb;

static Memb **MBS;
static int nMBS;

static void q2m(const double *q, double *R) {
    double w = q[0], x = q[1], y = q[2], z = q[3];
    R[0] = 1 - 2 * (y * y + z * z);
    R[1] = 2 * (x * y - w * z);
    R[2] = 2 * (x * z + w * y);
    R[3] = 2 * (x * y + w * z);
    R[4] = 1 - 2 * (x * x + z * z);
    R[5] = 2 * (y * z - w * x);
    R[6] = 2 * (x * z - w * y);
    R[7] = 2 * (y * z + w * x);
    R[8] = 1 - 2 * (x * x + y * y);
}

static void m2q(const double *R, double *q) {
    double t = R[0] + R[4] + R[8];
    if (t > 0) {
        double s = sqrt(t + 1) * 2;
        q[0] = s / 4;
        q[1] = (R[7] - R[5]) / s;
        q[2] = (R[2] - R[6]) / s;
        q[3] = (R[3] - R[1]) / s;
    } else if (R[0] > R[4] && R[0] > R[8]) {
        double s = sqrt(1 + R[0] - R[4] - R[8]) * 2;
        q[0] = (R[7] - R[5]) / s;
        q[1] = s / 4;
        q[2] = (R[1] + R[3]) / s;
        q[3] = (R[2] + R[6]) / s;
    } else if (R[4] > R[8]) {
        double s = sqrt(1 + R[4] - R[0] - R[8]) * 2;
        q[0] = (R[2] - R[6]) / s;
        q[1] = (R[1] + R[3]) / s;
        q[2] = s / 4;
        q[3] = (R[5] + R[7]) / s;
    } else {
        double s = sqrt(1 + R[8] - R[0] - R[4]) * 2;
        q[0] = (R[3] - R[1]) / s;
        q[1] = (R[2] + R[6]) / s;
        q[2] = (R[5] + R[7]) / s;
        q[3] = s / 4;
    }
}

/* A 의 돌림 부분 (Müller 2016 · 앞 걸음의 q 에서 시작) */
static void polarQ(const double *A, double *q) {
    for (int it = 0; it < 6; it++) {
        double R[9], om[3] = {0, 0, 0}, den = 0;
        q2m(q, R);
        for (int j = 0; j < 3; j++) {
            double r[3] = {R[j], R[3 + j], R[6 + j]}, a[3] = {A[j], A[3 + j], A[6 + j]};
            om[0] += r[1] * a[2] - r[2] * a[1];
            om[1] += r[2] * a[0] - r[0] * a[2];
            om[2] += r[0] * a[1] - r[1] * a[0];
            den += r[0] * a[0] + r[1] * a[1] + r[2] * a[2];
        }
        den = fabs(den) + 1e-9;
        for (int k = 0; k < 3; k++) om[k] /= den;
        double w = sqrt(om[0] * om[0] + om[1] * om[1] + om[2] * om[2]);
        if (w < 1e-9) break;
        double s = sin(w / 2) / w, d[4] = {cos(w / 2), om[0] * s, om[1] * s, om[2] * s}, n[4];
        n[0] = d[0] * q[0] - d[1] * q[1] - d[2] * q[2] - d[3] * q[3];
        n[1] = d[0] * q[1] + d[1] * q[0] + d[2] * q[3] - d[3] * q[2];
        n[2] = d[0] * q[2] - d[1] * q[3] + d[2] * q[0] + d[3] * q[1];
        n[3] = d[0] * q[3] + d[1] * q[2] - d[2] * q[1] + d[3] * q[0];
        double L = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2] + n[3] * n[3]);
        for (int k = 0; k < 4; k++) q[k] = n[k] / L;
    }
}

static double det3(const double *M) {
    return M[0] * (M[4] * M[8] - M[5] * M[7]) - M[1] * (M[3] * M[8] - M[5] * M[6]) + M[2] * (M[3] * M[7] - M[4] * M[6]);
}

static int inv3(const double *M, double *O) {
    double d = det3(M);
    if (fabs(d) < 1e-14) return 0;
    O[0] = (M[4] * M[8] - M[5] * M[7]) / d;
    O[1] = (M[2] * M[7] - M[1] * M[8]) / d;
    O[2] = (M[1] * M[5] - M[2] * M[4]) / d;
    O[3] = (M[5] * M[6] - M[3] * M[8]) / d;
    O[4] = (M[0] * M[8] - M[2] * M[6]) / d;
    O[5] = (M[2] * M[3] - M[0] * M[5]) / d;
    O[6] = (M[3] * M[7] - M[4] * M[6]) / d;
    O[7] = (M[1] * M[6] - M[0] * M[7]) / d;
    O[8] = (M[0] * M[4] - M[1] * M[3]) / d;
    return 1;
}

static SB *sbOf(Obj *o) { return o && o->soft ? o->soft->sb : NULL; }

/* 부딪힘에서 빼는 마디: 사라진 마디 · setDebrisCollide 0 인 몸의 떨어져 나간 조각 */
static inline int sbNC(const SB *b, const Soft *s, int p) {
    return b->gone[p] || (s->dnocol && b->split && b->comp[p] != b->big);
}

static void sbCgone(SB *b) {
    if (!b->cgone || !b->split) return;
    for (int c = 0; c < b->ncomp; c++) {
        int all = b->kn[c] > 0;
        for (int i = 0; i < b->np && all; i++)
            if (b->comp[i] == c && !b->gone[i]) all = 0;
        b->cgone[c] = all;
    }
}

/* 떨어져 나간 조각의 수명 (setDebrisLife · 0 = 그대로 둠) · 충돌 없는 조각은 큰 조각보다 30 아래로 떨어지면 사라짐
 * (끝없이 떨어지며 감싸는 공이 커지는 것 막음) */
static void sbLife(SB *b, const Soft *s, double h) {
    b->tsim += h;
    if (!b->split || (s->dlife <= 0 && !s->dnocol)) return;
    int ch = 0;
    for (int p = 0; p < b->np; p++)
        if (!b->gone[p] && b->bt[p] >= 0 &&
            ((s->dlife > 0 && b->tsim - b->bt[p] > s->dlife / 1000) || (s->dnocol && b->x[p * 3 + 1] < b->c[1] - 30))) {
            b->gone[p] = 1;
            ch = 1;
        }
    if (ch) sbCgone(b);
}

static void sbFree(Soft *s) {
    SB *b = s ? s->sb : NULL;
    if (!b) return;
    free(b->x);
    free(b->xp);
    free(b->v);
    free(b->r);
    free(b->r0);
    free(b->ep);
    free(b->surf);
    free(b->cs);
    free(b->cl);
    free(b->cll);
    free(b->ok);
    free(b->lk);
    free(b->bt);
    free(b->gone);
    free(b->cgone);
    s->cgone = NULL;
    free(b->comp);
    free(b->kc);
    free(b->kR);
    free(b->kG);
    free(b->kq);
    free(b->krc);
    free(b->kAI);
    free(b->kn);
    free(b);
    s->sb = NULL;
    s->comp = NULL;
}

static void sbOff(Obj *o) {
    SB *b = sbOf(o);
    if (!b) return;
    M3 *m = o->m3;
    memcpy(m->bvel, b->vc, sizeof b->vc);
    if (m->brot) memcpy(m->boff, b->bl, sizeof b->bl);
    else mvR(b->R, b->bl, m->boff);
    sbFree(o->soft);
    memset(o->soft->u, 0, sizeof(float) * 3 * o->soft->nn);
    memset(o->soft->v, 0, sizeof(float) * 3 * o->soft->nn);
    o->soft->idle = 1;
    redraw();
}

/* 조각 (wakppuBall 파열): 살아 있는 연결부로 이어진 입자끼리 한 조각 — 조각마다 따로 모양 맞추기 (한 덩이면 예전 그대로) */
static int ufFind(int *p, int x) {
    while (p[x] != x) {
        p[x] = p[p[x]];
        x = p[x];
    }
    return x;
}

static void sbComps(SB *b, Soft *s) {
    b->cdirty = 0;
    int np = b->np, *p = jb_alloc(sizeof(int) * np), *id = jb_alloc(sizeof(int) * np);
    for (int i = 0; i < np; i++) {
        p[i] = i;
        id[i] = -1;
    }
    for (int q = 0; q < b->nc; q++)
        if (b->ok[q]) {
            int a = ufFind(p, b->cs[q][0]), c = ufFind(p, b->cs[q][1]);
            if (a != c) p[a] = c;
        }
    int k = 0;
    for (int i = 0; i < np; i++) {
        int r = ufFind(p, i);
        if (id[r] < 0) id[r] = k++;
    }
    if (k == 1 && !b->split) {
        free(p);
        free(id);
        return;
    }
    int *comp = jb_alloc(sizeof(int) * np);
    for (int i = 0; i < np; i++) comp[i] = id[ufFind(p, i)];
    double *kq = jb_alloc(sizeof(double) * 4 * k);
    /* 새 조각은 그 입자가 있던 조각의 돌림에서 시작 */
    for (int i = np - 1; i >= 0; i--)
        memcpy(&kq[comp[i] * 4], b->split ? &b->kq[b->comp[i] * 4] : b->q, sizeof(double) * 4);
    free(b->comp);
    free(b->kq);
    b->comp = comp;
    b->kq = kq;
    b->ncomp = k;
    b->kc = jb_realloc(b->kc, sizeof(double) * 3 * k);
    b->kR = jb_realloc(b->kR, sizeof(double) * 9 * k);
    b->kG = jb_realloc(b->kG, sizeof(double) * 9 * k);
    b->krc = jb_realloc(b->krc, sizeof(double) * 3 * k);
    b->kAI = jb_realloc(b->kAI, sizeof(double) * 9 * k);
    b->kn = jb_realloc(b->kn, sizeof(int) * k);
    memset(b->krc, 0, sizeof(double) * 3 * k);
    memset(b->kn, 0, sizeof(int) * k);
    for (int i = 0; i < np; i++) {
        int c = comp[i];
        b->kn[c]++;
        for (int a = 0; a < 3; a++) b->krc[c * 3 + a] += b->r[i * 3 + a];
    }
    for (int c = 0; c < k; c++)
        for (int a = 0; a < 3; a++) b->krc[c * 3 + a] /= b->kn[c];
    double *Aq = jb_calloc(sizeof(double) * 9 * k);
    for (int i = 0; i < np; i++) {
        int c = comp[i];
        double d[3];
        for (int a = 0; a < 3; a++) d[a] = b->r[i * 3 + a] - b->krc[c * 3 + a];
        for (int a = 0; a < 3; a++)
            for (int e = 0; e < 3; e++) Aq[c * 9 + a * 3 + e] += d[a] * d[e];
    }
    b->big = 0;
    for (int c = 0; c < k; c++) {
        if (!inv3(&Aq[c * 9], &b->kAI[c * 9])) memset(&b->kAI[c * 9], 0, sizeof(double) * 9);
        if (b->kn[c] > b->kn[b->big]) b->big = c;
    }
    free(Aq);
    free(p);
    free(id);
    b->split = 1;
    s->comp = b->comp;
    s->ncomp = k;
    /* 큰 조각에서 떨어져 나온 시각 (setDebrisLife) */
    for (int i = 0; i < np; i++) {
        if (comp[i] == b->big) b->bt[i] = -1;
        else if (b->bt[i] < 0) b->bt[i] = b->tsim;
    }
    free(b->cgone);
    b->cgone = jb_calloc(k);
    for (int c = 0; c < k; c++) {
        int all = b->kn[c] > 0;
        for (int i = 0; i < np && all; i++)
            if (comp[i] == c && !b->gone[i]) all = 0;
        b->cgone[c] = all;
    }
    s->cgone = b->cgone;
    /* 깨진 자리의 안쪽 입자도 이제 겉 — 바닥 · 다른 몸에 부딪힘 */
    for (int q = 0; q < b->nc; q++)
        if (!b->ok[q]) b->surf[b->cs[q][0]] = b->surf[b->cs[q][1]] = 1;
}

/* 소성 변형 (탄성 < 1): 마디가 모양 틀에서 벗어난 양이 변형 마찰 (항복) 을 넘으면 넘은 만큼 원래 모양 (r) 이 지금
 *   모양 쪽으로 옮겨감
   — 탄성 0 = 바로 (찌그러진 채 남음 · 변형 마찰이 있으면 점토) · 탄성이 클수록 천천히 (누르고 있는 동안만 굳음) · 1 =
     늘 원래대로 */
static void sbRestUpd(SB *b) { /* r 이 바뀐 뒤: 가운데 0 · 연결부 원래 벡터 · 모양 맞추기 역행렬 (조각마다도) */
    int np = b->np;
    double cm[3] = {0, 0, 0}, Aqq[9] = {0};
    for (int p = 0; p < np; p++)
        for (int a = 0; a < 3; a++) cm[a] += b->r[p * 3 + a] / np;
    for (int p = 0; p < np; p++) {
        double *r = &b->r[p * 3];
        for (int a = 0; a < 3; a++) r[a] -= cm[a];
        for (int a = 0; a < 3; a++)
            for (int e = 0; e < 3; e++) Aqq[a * 3 + e] += r[a] * r[e];
    }
    if (!inv3(Aqq, b->AqqI)) memset(b->AqqI, 0, sizeof b->AqqI);
    for (int q = 0; q < b->nc; q++) {
        double *u = &b->r[b->cs[q][0] * 3], *w = &b->r[b->cs[q][1] * 3];
        for (int e = 0; e < 3; e++) b->cl[q * 3 + e] = w[e] - u[e];
        b->cll[q] = sqrt(dot3g(&b->cl[q * 3], &b->cl[q * 3]));
    }
    if (b->split) {
        int K = b->ncomp;
        memset(b->krc, 0, sizeof(double) * 3 * K);
        for (int p = 0; p < np; p++)
            for (int a = 0; a < 3; a++) b->krc[b->comp[p] * 3 + a] += b->r[p * 3 + a] / b->kn[b->comp[p]];
        double *Aq = jb_calloc(sizeof(double) * 9 * K);
        for (int p = 0; p < np; p++) {
            int c = b->comp[p];
            double d[3];
            for (int a = 0; a < 3; a++) d[a] = b->r[p * 3 + a] - b->krc[c * 3 + a];
            for (int a = 0; a < 3; a++)
                for (int e = 0; e < 3; e++) Aq[c * 9 + a * 3 + e] += d[a] * d[e];
        }
        for (int c = 0; c < K; c++)
            if (!inv3(&Aq[c * 9], &b->kAI[c * 9])) memset(&b->kAI[c * 9], 0, sizeof(double) * 9);
        free(Aq);
    }
}

/* 칸마다 부피 지킴 (소성 몸만): 격자 칸 (마디 8개) 의 부피 ≈ det[ex ey ez] (축마다 네 변의 평균) 을 처음 부피로 되돌림 (PBD)
   — 누른 곳의 칸이 납작해지면 그 부피만큼 옆 · 위로 밀려남 (가장자리가 솟음 · 눌린 공은 도넛처럼) */
static void sbCellVol(SB *b, const Soft *s) {
    int N0 = softN(s, 0), N1 = softN(s, 1), st[3] = {1, N0, N0 * N1};
    for (int z = 0; z < s->na[2]; z++)
        for (int y = 0; y < s->na[1]; y++)
            for (int x = 0; x < s->na[0]; x++) {
                int c0 = x + y * st[1] + z * st[2], id[8];
                for (int c = 0; c < 8; c++)
                    id[c] = c0 + (c & 1 ? st[0] : 0) + (c & 2 ? st[1] : 0) + (c & 4 ? st[2] : 0);
                if (b->split) {
                    int k = b->comp[id[0]], ok = 1;
                    for (int c = 1; c < 8; c++)
                        if (b->comp[id[c]] != k) ok = 0;
                    if (!ok) continue;
                }
                double E[3][3] = {{0}}, E0[3][3] = {{0}};
                for (int c = 0; c < 8; c++)
                    for (int a = 0; a < 3; a++) {
                        double sg = (c >> a) & 1 ? 0.25 : -0.25;
                        for (int q = 0; q < 3; q++) {
                            E[a][q] += sg * b->x[id[c] * 3 + q];
                            E0[a][q] += sg * b->r0[id[c] * 3 + q];
                        }
                    }
                double V = E[0][0] * (E[1][1] * E[2][2] - E[1][2] * E[2][1]) -
                           E[0][1] * (E[1][0] * E[2][2] - E[1][2] * E[2][0]) +
                           E[0][2] * (E[1][0] * E[2][1] - E[1][1] * E[2][0]);
                double V0 = E0[0][0] * (E0[1][1] * E0[2][2] - E0[1][2] * E0[2][1]) -
                            E0[0][1] * (E0[1][0] * E0[2][2] - E0[1][2] * E0[2][0]) +
                            E0[0][2] * (E0[1][0] * E0[2][1] - E0[1][1] * E0[2][0]);
                double sg0 = V0 < 0 ? -1 : 1;
                V0 *= sg0;
                V *= sg0; /* 격자 방향에 따라 부호가 바뀜 */
                if (V0 < 1e-12) continue;
                double C = V - V0;
                if (fabs(C) < 1e-4 * V0) continue;
                double G[3][3];
                cross3(E[1], E[2], G[0]);
                cross3(E[2], E[0], G[1]);
                cross3(E[0], E[1], G[2]); /* ∂V/∂ex · ey · ez */
                double gc[8][3], sum = 0;
                for (int c = 0; c < 8; c++) {
                    for (int q = 0; q < 3; q++) {
                        gc[c][q] = 0;
                        for (int a = 0; a < 3; a++) gc[c][q] += ((c >> a) & 1 ? 0.25 : -0.25) * G[a][q];
                    }
                    sum += dot3g(gc[c], gc[c]);
                }
                if (V < 0.25 * V0 || V > 4 * V0) continue; /* 뒤집히거나 크게 일그러진 칸은 건드리지 않음 (튀지 않게) */
                /* 반만 (다른 묶음과 다투지 않게) */
                if (sum < 1e-18) continue;
                double lam = -C / sum * 0.5 * sg0, cz = cbrt(V0), mx = 0;
                for (int c = 0; c < 8; c++) {
                    double m = fabs(lam) * sqrt(dot3g(gc[c], gc[c]));
                    if (m > mx) mx = m;
                }
                if (mx > 0.03 * cz) lam *= 0.03 * cz / mx; /* 한 번에 칸 크기의 3 % 까지만 */
                for (int c = 0; c < 8; c++)
                    for (int q = 0; q < 3; q++) b->x[id[c] * 3 + q] += lam * gc[c][q];
            }
}

static void sbPlastic(SB *b, const Soft *s, double h) {
    if (s->el >= 1 || b->im <= 0) return;
    /* hd = 가공 경화 (변형 마찰이 있으면 이미 변형된 만큼 더 버팀 · 점토 · 금속처럼) */
    double kap = s->el <= 0 ? 1 : 1 - exp(-h * 40 * (1 - s->el) * (1 - s->el) / (s->el + 0.02)),
           y = s->yf * 0.1 * fmax(b->rad, 0.05), hd = 0.5 * s->yf;
    int K = b->split ? b->ncomp : 1, ch = 0;
    double *C = jb_calloc(sizeof(double) * 3 * K);
    for (int p = 0; p < b->np; p++) {
        int c = b->split ? b->comp[p] : 0, n = b->split ? b->kn[c] : b->np;
        for (int a = 0; a < 3; a++) C[c * 3 + a] += b->x[p * 3 + a] / n;
    }
    for (int p = 0; p < b->np; p++) {
        int c = b->split ? b->comp[p] : 0;
        const double *R = b->split ? &b->kR[c * 9] : b->R, *rc = b->split ? &b->krc[c * 3] : NULL;
        double w[3], l[3], e[3];
        for (int a = 0; a < 3; a++) w[a] = b->x[p * 3 + a] - C[c * 3 + a];
        mvRT(R, w, l);
        for (int a = 0; a < 3; a++) e[a] = l[a] - (b->r[p * 3 + a] - (rc ? rc[a] : 0));
        double yp = y + hd * b->ep[p], L = sqrt(dot3g(e, e));
        if (L <= yp || L < 1e-9) continue;
        double k = (L - yp) / L * kap;
        for (int a = 0; a < 3; a++) b->r[p * 3 + a] += e[a] * k;
        b->ep[p] += (L - yp) * kap;
        ch = 1;
    }
    free(C);
    /* 소성 흐름은 부피를 지킴 — 처음 모양 (r0) 에서 지금 원래 모양 (r) 으로 가는 선형 맞춤의 행렬식으로 부피 비를
     * 재서 되돌림 (눌린 만큼 옆으로 퍼짐) */
    if (ch && !b->split && !ARCADE) {
        double A[9] = {0}, T[9];
        for (int p = 0; p < b->np; p++)
            for (int a = 0; a < 3; a++)
                for (int e = 0; e < 3; e++) A[a * 3 + e] += b->r[p * 3 + a] * b->r0[p * 3 + e];
        for (int a = 0; a < 3; a++)
            for (int e = 0; e < 3; e++)
                T[a * 3 + e] = A[a * 3] * b->A0I[e] + A[a * 3 + 1] * b->A0I[3 + e] + A[a * 3 + 2] * b->A0I[6 + e];
        double dt = det3(T);
        if (dt > 0.05 && fabs(dt - 1) > 1e-4) {
            double k = 1 / cbrt(dt);
            for (int q = 0; q < 3 * b->np; q++) b->r[q] *= k;
        }
    }
    if (ch) sbRestUpd(b);
}

static void sbOn(Obj *o) {
    Soft *s = o->soft;
    M3 *m = o->m3;
    int N0 = softN(s, 0), N1 = softN(s, 1), np = s->nn, *na = s->na;
    SB *b = jb_calloc(sizeof(SB));
    b->np = np;
    b->x = jb_alloc(sizeof(double) * 3 * np);
    b->xp = jb_alloc(sizeof(double) * 3 * np);
    b->v = jb_alloc(sizeof(double) * 3 * np);
    b->r = jb_alloc(sizeof(double) * 3 * np);
    b->surf = jb_calloc(np);
    double R[9], c[3];
    rotMat(m->rot, R);
    bodyC(o, c);
    if (m->brot) memcpy(b->bl, m->boff, sizeof b->bl);
    else mvRT(R, m->boff, b->bl);
    double mn = m->body == 2 ? 2 * m->brad : fmin(m->bsize[0], fmin(m->bsize[1], m->bsize[2]));
    /* 축마다 간격 중 가장 좁은 것의 반 */
    b->pr = mn * 0.2;
    for (int a = 0; a < 3; a++) b->pr = fmin(b->pr, (m->body == 2 ? 2 * m->brad : m->bsize[a]) / (2.0 * na[a]));
    b->pr *= 0.9;
    double cm[3] = {0, 0, 0};
    for (int i = 0; i < np; i++) {
        int k[3] = {i % N0, (i / N0) % N1, i / (N0 * N1)};
        double g[3], *r = &b->r[i * 3];
        for (int a = 0; a < 3; a++) {
            g[a] = 2.0 * k[a] / na[a] - 1;
            if (k[a] == 0 || k[a] == na[a]) b->surf[i] = 1;
        }
        if (m->body == 2) { /* 정육면체 → 공 (고르게 펴기) */
            double x2 = g[0] * g[0], y2 = g[1] * g[1], z2 = g[2] * g[2], rr = m->brad - b->pr;
            r[0] = g[0] * sqrt(fmax(0, 1 - y2 / 2 - z2 / 2 + y2 * z2 / 3)) * rr;
            r[1] = g[1] * sqrt(fmax(0, 1 - z2 / 2 - x2 / 2 + z2 * x2 / 3)) * rr;
            r[2] = g[2] * sqrt(fmax(0, 1 - x2 / 2 - y2 / 2 + x2 * y2 / 3)) * rr;
        } else
            for (int a = 0; a < 3; a++) r[a] = g[a] / 2 * fmax(m->bsize[a] - 2 * b->pr, m->bsize[a] * 0.3);
        for (int a = 0; a < 3; a++) cm[a] += r[a] / np;
    }
    double Aqq[9] = {0};
    for (int i = 0; i < np; i++) {
        double *r = &b->r[i * 3];
        for (int a = 0; a < 3; a++) r[a] -= cm[a];
        for (int a = 0; a < 3; a++)
            for (int d = 0; d < 3; d++) Aqq[a * 3 + d] += r[a] * r[d];
        b->rad = fmax(b->rad, sqrt(dot3g(r, r)));
        double w[3];
        mvR(R, r, w);
        for (int a = 0; a < 3; a++) {
            b->x[i * 3 + a] = b->xp[i * 3 + a] = c[a] + w[a];
            b->v[i * 3 + a] = m->bvel[a];
        }
    }
    if (!inv3(Aqq, b->AqqI)) memset(b->AqqI, 0, sizeof b->AqqI);
    /* 처음 모양 (그리기 격자 u 의 기준 · 소성 변형으로 r 이 바뀌어도 그대로) */
    b->r0 = jb_alloc(sizeof(double) * 3 * np);
    memcpy(b->r0, b->r, sizeof(double) * 3 * np);
    memcpy(b->A0I, b->AqqI, sizeof b->A0I);
    b->ep = jb_calloc(sizeof(double) * np);
    /* 이웃 마디끼리 길이 묶음 (축 · 면 대각선) — 눌린 마디가 이웃을 끌고 가 닿는 넓이가 생김 (모양 맞추기만으로는 한
     * 점에 무게가 몰림) */
    {
        int cap = np * 13, st[3] = {1, N0, N0 * N1}, cn = s->conn ? s->conn : 18;
        b->cs = jb_alloc(sizeof(int) * 2 * cap);
        b->cl = jb_alloc(sizeof(double) * 3 * cap);
        b->cll = jb_alloc(sizeof(double) * cap);
        for (int i = 0; i < np;
             i++) { /* 연결부 수 (setAdvMate): 6 = 축만 · 18 = + 면 대각선 (기본) · 26 = + 몸 대각선 */
            int k[3] = {i % N0, (i / N0) % N1, i / (N0 * N1)};
            for (int a = 0; a < 3; a++) {
                if (k[a] < na[a]) {
                    b->cs[b->nc][0] = i;
                    b->cs[b->nc][1] = i + st[a];
                    b->nc++;
                }
                int e = (a + 1) % 3;
                if (cn >= 18 && k[a] < na[a] && k[e] < na[e]) {
                    b->cs[b->nc][0] = i;
                    b->cs[b->nc][1] = i + st[a] + st[e];
                    b->nc++;
                    b->cs[b->nc][0] = i + st[a];
                    b->cs[b->nc][1] = i + st[e];
                    b->nc++;
                }
            }
            if (cn >= 26 && k[0] < na[0] && k[1] < na[1] && k[2] < na[2]) {
                int X = st[1], Z = st[2],
                    A[4][2] = {{i, i + 1 + X + Z}, {i + 1, i + X + Z}, {i + X, i + 1 + Z}, {i + 1 + X, i + Z}};
                for (int q = 0; q < 4; q++) {
                    b->cs[b->nc][0] = A[q][0];
                    b->cs[b->nc][1] = A[q][1];
                    b->nc++;
                }
            }
        }
        b->ok = jb_alloc(b->nc ? b->nc : 1);
        memset(b->ok, 1, b->nc ? b->nc : 1);
        b->lk = jb_alloc(b->np ? b->np : 1);
        memset(b->lk, 0, b->np ? b->np : 1);
        b->gone = jb_calloc(b->np ? b->np : 1);
        b->bt = jb_alloc(sizeof(double) * (b->np ? b->np : 1));
        for (int p = 0; p < b->np; p++) b->bt[p] = -1;
        for (int q = 0; q < b->nc; q++) {
            double *u = &b->r[b->cs[q][0] * 3], *w = &b->r[b->cs[q][1] * 3];
            int e;
            for (e = 0; e < 3; e++) b->cl[q * 3 + e] = w[e] - u[e];
            b->cll[q] = sqrt(dot3g(&b->cl[q * 3], &b->cl[q * 3]));
        }
    }
    memcpy(b->R, R, sizeof R);
    m2q(R, b->q);
    memcpy(b->c, c, sizeof c);
    b->im = bodyInvM(o) * np;
    b->mu = m->bfricSet ? m->bfric : 0.5;
    b->last[0] = o->pos[0];
    b->last[1] = o->pos[1];
    b->last[2] = m->z;
    memcpy(b->lastV, m->bvel, sizeof b->lastV);
    memcpy(b->vc, m->bvel, sizeof b->vc);
    s->sb = b;
    s->idle = 0;
    s->ball = m->body == 2;
    softBox(o);
}

/* 걸음마다 단단한 몸의 가운데 · 돌림 · 반 크기 · 감싸는 반지름을 한 번만 셈 (입자마다 rotMat 을 부르면 아주 느림) */
/* ah · rs = 돌린 상자의 세계 축 반 크기 · 행 |R| 합 (입자마다 mvRT 전에 빨리 거름) */
typedef struct {
    Obj *o;
    double c[3], R[9], h[3], ah[3], rs[3], rad, im;
    int ball, skip;
} BCache;

static BCache *BCC;
static int capBCC;

static void bcFill(Obj **B, int nb) {
    if (nb > capBCC) {
        capBCC = nb * 2;
        BCC = jb_realloc(BCC, sizeof(BCache) * capBCC);
    }
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j];
        Obj *o = B[j];
        M3 *m = o->m3;
        k->o = o;
        k->skip = m->btrig || sbOf(o) != NULL;
        if (k->skip) continue;
        bodyC(o, k->c);
        bodyR(o, k->R);
        k->ball = m->body == 2;
        k->im = bodyInvM(o);
        for (int a = 0; a < 3; a++) k->h[a] = m->bsize[a] / 2;
        k->rad = k->ball ? m->brad : sqrt(dot3g(k->h, k->h));
        for (int a = 0; a < 3; a++) {
            double *R = k->R;
            k->ah[a] = fabs(R[3 * a]) * k->h[0] + fabs(R[3 * a + 1]) * k->h[1] + fabs(R[3 * a + 2]) * k->h[2];
            k->rs[a] = fabs(R[3 * a]) + fabs(R[3 * a + 1]) + fabs(R[3 * a + 2]);
        }
    }
}

/* 입자 p (반지름 pr) 와 단단한 jook 몸 — 겹치면 몸 → 입자 방향 n · 깊이 */
static int pbHitC(BCache *k, const double *p, double pr, double *n, double *dep) {
    double d[3] = {p[0] - k->c[0], p[1] - k->c[1], p[2] - k->c[2]};
    if (k->ball) {
        double L2 = dot3g(d, d), rr = k->rad + pr;
        if (L2 >= rr * rr) return 0;
        double L = sqrt(L2);
        if (L > 1e-9)
            for (int a = 0; a < 3; a++) n[a] = d[a] / L;
        else {
            n[0] = n[2] = 0;
            n[1] = 1;
        }
        *dep = rr - L;
        return 1;
    }
    double rr = k->rad + pr;
    if (dot3g(d, d) >= rr * rr) return 0;
    /* 세계 축 상자 밖 = 아래 자기 축 검사도 반드시 실패 */
    for (int a = 0; a < 3; a++)
        if (fabs(d[a]) > (k->ah[a] + pr * k->rs[a]) * (1 + 1e-12) + 1e-12) return 0;
    double l[3], *h = k->h, *R = k->R;
    mvRT(R, d, l);
    for (int a = 0; a < 3; a++)
        if (fabs(l[a]) > h[a] + pr) return 0;
    double q[3], e[3], nl[3] = {0, 0, 0};
    for (int a = 0; a < 3; a++) {
        q[a] = l[a] < -h[a] ? -h[a] : l[a] > h[a] ? h[a] : l[a];
        e[a] = l[a] - q[a];
    }
    double L2 = dot3g(e, e);
    if (L2 > 1e-14) {
        double L = sqrt(L2);
        if (L >= pr) return 0;
        for (int a = 0; a < 3; a++) nl[a] = e[a] / L;
        *dep = pr - L;
    } else {
        int ax = 0;
        double best = 1e30;
        for (int a = 0; a < 3; a++) {
            double g = h[a] - fabs(l[a]);
            if (g < best) {
                best = g;
                ax = a;
            }
        }
        nl[ax] = l[ax] < 0 ? -1 : 1;
        *dep = pr + best;
    }
    mvR(R, nl, n);
    return 1;
}

/* 서로 밀어냄 (위치 · 질량 비) — 입자 x · 몸 o · 몸은 속도도 (위치 바뀜 / h) · 입자는 마찰 (몸에 대해 미끄러진 만큼 줄임) */
/* vcap ≥ 0 = 몸이 받는 법선 속도 한도 (압축 한계로 무겁게 받치는 마디: 운동량이 생기지 않게) */
static void pbPush(double *x, double *xp, double ip, BCache *k, const double *n, double dep, double h, double mu,
                   double vcap) {
    Obj *o = k->o;
    double ib = k->im, w = ip + ib;
    if (w <= 0) return;
    double *bv = o->m3->bvel;
    /* 몸: 겹친 만큼 자리만 옮기고, 속도는 입자 쪽으로 다가오던 만큼만 없앰 (비탄성 충격) — 겹친 깊이 / h 를 속도로
     * 주면 깊이 박힌 공이 아주 빠르게 튕겨 나감 (에너지가 생김) */
    if (ib > 0) {
        double d[3], vn = 0;
        for (int a = 0; a < 3; a++) vn += (bv[a] - (x[a] - xp[a]) / h) * n[a];
        double dv = vn > 0 ? vn * ib / w : 0;
        if (vcap >= 0 && dv > vcap) dv = vcap;
        for (int a = 0; a < 3; a++) {
            d[a] = -n[a] * dep * ib / w;
            bv[a] -= n[a] * dv;
            k->c[a] += d[a];
        }
        bodyMove(o, d);
        /* 가변체: 말랑한 몸 (조각 등) 의 입자에 맞아도 눌림 (가벼운 입자는 조금) */
        if (vn > 1 && o->soft && o->soft->deform) {
            double dir[3] = {-n[0], -n[1], -n[2]};
            softHit(o, dir, vn * fmin(1, 2 * ib / w), x);
        }
    }
    /* 밀기 전 몸에 대한 법선 속도 (다가오면 < 0) */
    double vin = 0;
    for (int a = 0; a < 3; a++) vin += ((x[a] - xp[a]) / h - bv[a]) * n[a];
    for (int a = 0; a < 3; a++) x[a] += n[a] * dep * ip / w;
    /* 입자도 다가오던 것보다 빠르게 떨어져 나가지 않음 (밀어낸 깊이 / h 가 속도가 되면 맞은 점토가 날아감 · 운동량이
     * 생김) */
    if (ip > 0) {
        double vpn = 0, vbn = 0;
        for (int a = 0; a < 3; a++) {
            vpn += (x[a] - xp[a]) / h * n[a];
            vbn += bv[a] * n[a];
        }
        const double FL = 0.5;
        /* 다가오던 빠르기까지만 (그보다 빠르게 튀면 에너지가 생김 · 반발계수는 sbRestit) */
        double cap =
            vbn + fmax(fmax(0, -vin),
                       fmin(dep / h, FL)); /* 얕은 겹침은 예전처럼 조금 밀어냄 (놓여 있는 몸이 흔들려 넘어지지 않게) */
        if (vpn > cap)
            for (int a = 0; a < 3; a++) xp[a] += n[a] * (vpn - cap) * h;
    }
    if (ip <= 0 || mu <= 0) return;
    /* 점성 (말랑한 몸의 닿은 입자): 몸에 대해 미끄러지는 빠르기가 10 × 마찰 (1/초) 로 줆 · 반작용은 몸에 — 점토가
     * 맞고 끝없이 구르거나 미끄러지지 않음 */
    {
        double vr[3], vn = 0;
        for (int a = 0; a < 3; a++) {
            vr[a] = (x[a] - xp[a]) / h - bv[a];
            vn += vr[a] * n[a];
        }
        double kk = 1 - exp(-10 * mu * h);
        for (int a = 0; a < 3; a++) {
            double J = (vr[a] - vn * n[a]) * kk / w;
            xp[a] += J * ip * h;
            if (ib > 0) bv[a] += J * ib;
        }
    }
    double dx[3];
    for (int a = 0; a < 3; a++) dx[a] = x[a] - xp[a] - bv[a] * h;
    double dn = dot3g(dx, n), t[3];
    for (int a = 0; a < 3; a++) t[a] = dx[a] - dn * n[a];
    double tl = sqrt(dot3g(t, t)), lim = mu * dep, kf = tl <= lim ? 1 : lim / tl;
    /* 마찰의 반작용도 몸에 (없으면 입자만 몸 쪽으로 끌려 운동량이 생김) */
    for (int a = 0; a < 3; a++) {
        x[a] -= t[a] * kf * ip / w;
        if (ib > 0) bv[a] += t[a] / h * kf * ib / w;
    }
}

/* 입자끼리 (속도 제한): 겹친 만큼 밀어내되, 떨어지는 상대 빠르기는 다가오던 빠르기 (+ 얕은 겹침의 작은 밀어냄) 까지만
 * — 깊이 / h 가 속도가 되면 에너지가 생김 (유리 조각이 점토를 뒤로 날리고 바닥을 뚫고 감) */
static int ppHitX(double *a, double *ap, double ia, double *b, double *bp, double ib, double rr, double h) {
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L2 = dot3g(d, d), w = ia + ib;
    if (L2 >= rr * rr || L2 < 1e-18 || w <= 0) return 0;
    double L = sqrt(L2), n[3] = {d[0] / L, d[1] / L, d[2] / L}, dep = rr - L, vin = 0; /* n = a → b */
    for (int q = 0; q < 3; q++) vin += ((b[q] - bp[q]) - (a[q] - ap[q])) / h * n[q];
    for (int q = 0; q < 3; q++) {
        a[q] -= n[q] * dep * ia / w;
        b[q] += n[q] * dep * ib / w;
    }
    double vout = 0;
    for (int q = 0; q < 3; q++) vout += ((b[q] - bp[q]) - (a[q] - ap[q])) / h * n[q];
    double cap = fmax(fmax(0, -vin), fmin(dep / h, 0.5));
    if (vout > cap) {
        double ex = (vout - cap) * h;
        for (int q = 0; q < 3; q++) {
            ap[q] -= n[q] * ex * ia / w;
            bp[q] += n[q] * ex * ib / w;
        }
    }
    return 1;
}

static int ppHit(double *a, double ia, double *b, double ib, double rr) {
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L2 = dot3g(d, d), w = ia + ib;
    if (L2 >= rr * rr || L2 < 1e-18 || w <= 0) return 0;
    double L = sqrt(L2), k = (rr - L) / L / w;
    for (int q = 0; q < 3; q++) {
        a[q] -= d[q] * k * ia;
        b[q] += d[q] * k * ib;
    }
    return 1;
}

static void mbRange(Memb *M, const double *p, double r, int *i0, int *i1, int *j0, int *j1) {
    *i0 = (int)floor((p[0] - r - M->x0) / M->dx) - 1;
    *i1 = (int)ceil((p[0] + r - M->x0) / M->dx) + 1;
    *j0 = (int)floor((p[2] - r - M->z0) / M->dz) - 1;
    *j1 = (int)ceil((p[2] + r - M->z0) / M->dz) + 1;
    if (*i0 < 0) *i0 = 0;
    if (*j0 < 0) *j0 = 0;
    if (*i1 > M->nx) *i1 = M->nx;
    if (*j1 > M->nz) *j1 = M->nz;
}

static void mbFree(Memb *M) {
    free(M->x);
    free(M->xp);
    free(M->v);
    free(M->cs);
    free(M->cl);
    free(M->pin);
    free(M->ok);
    free(M->li);
    free(M->vul);
    for (int q = 0; q < 2; q++) {
        free(M->t0[q]);
        free(M->u0[q]);
    }
    free(M);
}

/* 고무막 오브젝트가 지워졌거나 다른 모델로 바뀌면 고무막도 없앰 (모델은 놓지 않음 — 복제가 같이 쓸 수 있음) */
static Memb *mbValid(int k) {
    Memb *M = MBS[k];
    Obj *o = obj_get(M->id);
    if (o && !o->dead && o->kind == OK_M3D && o->m3 && o->m3->model == M->md) return M;
    mbFree(M);
    MBS[k] = MBS[--nMBS];
    return NULL;
}

static int wakAny(Obj **B, int nb) {
    if (nMBS) return 1;
    for (int i = 0; i < nb; i++)
        if (sbOf(B[i])) return 1;
    return 0;
}

/* 입자 틈이 넓은 말랑한 상자 (얇고 넓은 판자 = 넓은 쪽 마디 간격이 입자보다 훨씬 큼): 들어오는 공 · 입자를 마디가
 *   아니라 "몸 틀의 상자 겉" 과 부딪히게 하고,
   미는 양은 닿은 자리 둘레 마디 8 개에 3중 선형 무게로 나눔 (안 그러면 총알이 마디 사이 틈으로 그냥 빠져나감) */
static int sbEmbOk(const SB *e, double rin) {
    if (e->split || e->nl < 1) return 0;
    double sp = 0;
    for (int a = 0; a < 3; a++) sp = fmax(sp, 2 * e->hn[a] / e->nla[a]);
    return sp - 2 * e->pr > 0.5 * rin; /* 대각선 틈은 간격 × √2 라 넉넉히 */
}

/* p (반지름 rin · 질량 역수 ip) 를 밀어낼 양 mv · 마디도 밀었으면 1 */
static int sbEmb(SB *e, const double *p, double rin, double ip, double *mv, double *fr, const double *pv,
                 double h) { /* pv = 들어온 몸의 속도 (있으면 밀린 마디가 그보다 빠르게 떨어져 나가지 않음) */
    double d[3] = {p[0] - e->c[0], p[1] - e->c[1], p[2] - e->c[2]}, l[3], H[3], q[3], nl[3] = {0, 0, 0}, dep;
    mvRT(e->R, d, l);
    for (int a = 0; a < 3; a++) {
        H[a] = e->hn[a] + e->pr;
        if (fabs(l[a]) > H[a] + rin) return 0;
        q[a] = l[a] < -H[a] ? -H[a] : l[a] > H[a] ? H[a] : l[a];
    }
    double ex[3] = {l[0] - q[0], l[1] - q[1], l[2] - q[2]}, L2 = dot3g(ex, ex);
    if (L2 > 1e-14) {
        double L = sqrt(L2);
        if (L >= rin) return 0;
        for (int a = 0; a < 3; a++) nl[a] = ex[a] / L;
        dep = rin - L;
    }
    /* 깊이 박힌 것은 건드리지 않음 (한 번에 멀리 밀면 속도가 터짐) */
    else {
        int ax = 0;
        double best = 1e30;
        for (int a = 0; a < 3; a++) {
            double g = H[a] - fabs(l[a]);
            if (g < best) {
                best = g;
                ax = a;
            }
        }
        if (best > rin + e->pr) return 0;
        nl[ax] = l[ax] < 0 ? -1 : 1;
        q[ax] = H[ax] * nl[ax];
        dep = rin + best;
    }
    int N0 = e->nla[0] + 1, N1 = e->nla[1] + 1, i0[3];
    double tt[3];
    for (int a = 0; a < 3; a++) {
        int n = e->nla[a];
        double hn = e->hn[a] > 1e-9 ? e->hn[a] : 1e-9, f = (fmin(fmax(q[a], -hn), hn) + hn) / (2 * hn) * n;
        i0[a] = (int)floor(f);
        if (i0[a] > n - 1) i0[a] = n - 1;
        if (i0[a] < 0) i0[a] = 0;
        tt[a] = f - i0[a];
    }
    double w[8], s2 = 0;
    int id[8];
    for (int k = 0; k < 8; k++) {
        int dx = k & 1, dy = (k >> 1) & 1, dz = k >> 2;
        w[k] = (dx ? tt[0] : 1 - tt[0]) * (dy ? tt[1] : 1 - tt[1]) * (dz ? tt[2] : 1 - tt[2]);
        id[k] = (i0[0] + dx) + (i0[1] + dy) * N0 + (i0[2] + dz) * N0 * N1;
        s2 += w[k] * w[k];
    }
    double nw[3];
    mvR(e->R, nl, nw);
    double W = ip + e->im * s2;
    if (W <= 0) return 0;
    for (int a = 0; a < 3; a++) mv[a] = nw[a] * dep * ip / W;
    if (fr) *fr = ip / W;
    for (int k = 0; k < 8; k++) {
        if (w[k] <= 0) continue;
        double s = dep * e->im * w[k] / W, *x = &e->x[id[k] * 3], *xp = &e->xp[id[k] * 3];
        for (int a = 0; a < 3; a++) x[a] -= nw[a] * s;
        if (pv) {
            double vn = 0, bn = 0;
            for (int a = 0; a < 3; a++) {
                vn -= (x[a] - xp[a]) / h * nw[a];
                bn -= pv[a] * nw[a];
            }
            if (vn > bn)
                for (int a = 0; a < 3; a++) xp[a] -= nw[a] * (vn - bn) * h;
        }
    }
    return 1;
}

/* 밀린 입자: mv 방향 빠르기를 (몸에 대해) 다가오던 만큼까지만 */
static void sbCapV(double *y, double *yp, const double *mv, const double *v0, const double *vb, double h) {
    double L = sqrt(dot3g(mv, mv));
    if (L < 1e-12) return;
    double m[3] = {mv[0] / L, mv[1] / L, mv[2] / L}, vin = 0, vo = 0;
    for (int a = 0; a < 3; a++) {
        vin += (v0[a] - vb[a]) * m[a];
        vo += ((y[a] - yp[a]) / h - vb[a]) * m[a];
    }
    double cap = fmax(fmax(0, -vin), fmin(L / h, 0.5));
    if (vo > cap)
        for (int a = 0; a < 3; a++) yp[a] += m[a] * (vo - cap) * h;
}

/* 점성 (박힌 단단한 몸): 몸 틀 상자 안에 가운데가 들어간 몸의 속도를 둘레 마디 속도 쪽으로 끌어 맞춤 — 반대 충격은 그
 *   마디들에 (운동량 보존)
 *   빠르기 차이가 c (1/초) 의 빠르기로 줄어듦 · c = 50 × 마찰 (점토 0.8 → 40/초 = 24 m/s 공이 ≈ 0.6 만큼 파고듦) ·
 *     박힌 공이 점토 안에서 가라앉으며 점토를 밀어 올리던 것 막음 */
static void sbVisc(SB *e, const double *p, double ib, double *bv, double h) {
    if (ib <= 0 || e->im <= 0 || e->mu <= 0 || e->split || e->nl < 1) return;
    double d[3] = {p[0] - e->c[0], p[1] - e->c[1], p[2] - e->c[2]}, l[3];
    mvRT(e->R, d, l);
    for (int a = 0; a < 3; a++)
        if (fabs(l[a]) > e->hn[a]) return;
    int N0 = e->nla[0] + 1, N1 = e->nla[1] + 1, i0[3];
    double tt[3];
    for (int a = 0; a < 3; a++) {
        int n = e->nla[a];
        double hn = e->hn[a] > 1e-9 ? e->hn[a] : 1e-9, f = (l[a] + hn) / (2 * hn) * n;
        i0[a] = (int)floor(f);
        if (i0[a] > n - 1) i0[a] = n - 1;
        if (i0[a] < 0) i0[a] = 0;
        tt[a] = f - i0[a];
    }
    double w[8], s2 = 0, vl[3] = {0, 0, 0};
    int id[8];
    for (int k = 0; k < 8; k++) {
        int dx = k & 1, dy = (k >> 1) & 1, dz = k >> 2;
        w[k] = (dx ? tt[0] : 1 - tt[0]) * (dy ? tt[1] : 1 - tt[1]) * (dz ? tt[2] : 1 - tt[2]);
        id[k] = (i0[0] + dx) + (i0[1] + dy) * N0 + (i0[2] + dz) * N0 * N1;
        s2 += w[k] * w[k];
        for (int a = 0; a < 3; a++) vl[a] += w[k] * (e->x[id[k] * 3 + a] - e->xp[id[k] * 3 + a]) / h;
    }
    double W = ib + e->im * s2, kk = 1 - exp(-50 * e->mu * h);
    if (W <= 0) return;
    for (int a = 0; a < 3; a++) {
        double J = (vl[a] - bv[a]) * kk / W; /* 충격 (질량 × 속도) */
        bv[a] += J * ib;
        for (int k = 0; k < 8; k++)
            if (w[k] > 0) e->xp[id[k] * 3 + a] += J * e->im * w[k] * h; /* 마디 속도 -= J·im·w */
    }
}

/* 반발계수 (단단한 몸과 부딪힐 때): 떨어지는 상대 빠르기 ≤ e × 다가온 빠르기 — 그보다 빠르면 남는 만큼 두 몸에서
 *   덜어냄 (질량 비 · 덜어낸 에너지는 변형 · 열로 사라짐)
   말랑한 몸은 입자 탄성으로 저절로 튀므로 e 를 넘으면 에너지가 생긴 것처럼 보임 (점토가 돌에 맞고 크게 튕김) */
static void sbRestit(SB *b, Obj *o, double h) {
    if (b->rc > 0) {
        double L = sqrt(dot3g(b->rn, b->rn));
        Obj *r = obj_get(b->rIdNow);
        if (L > 1e-9 && r && r->m3) {
            double N[3] = {b->rn[0] / L, b->rn[1] / L, b->rn[2] / L}, vm[3] = {0, 0, 0};
            for (int p = 0; p < b->np; p++)
                for (int a = 0; a < 3; a++) vm[a] += b->v[p * 3 + a] / b->np;
            double vr = 0;
            for (int a = 0; a < 3; a++) vr += (vm[a] - r->m3->bvel[a]) * N[a];
            /* 몸 전체 마찰 (쿨롱): 얹힌 무게 전체로 — 입자 하나하나는 제 무게만 알아 점토가 맞고 한참 미끄러졌음 */
            if (N[1] > 0 && b->im > 0 && b->mu > 0) {
                double mu = sqrt(b->mu * (r->m3->bfricSet ? r->m3->bfric : 0.5)), t[3], tl = 0;
                for (int a = 0; a < 3; a++) {
                    t[a] = vm[a] - r->m3->bvel[a] - vr * N[a];
                    tl += t[a] * t[a];
                }
                tl = sqrt(tl);
                if (tl > 1e-9) {
                    double dv = fmin(tl, mu * BOX_G * boxGrav * N[1] * h), ir = sbOf(r) ? 0 : bodyInvM(r),
                           Ms = b->np / b->im;
                    for (int p = 0; p < b->np; p++)
                        for (int a = 0; a < 3; a++) b->v[p * 3 + a] -= t[a] / tl * dv;
                    for (int a = 0; a < 3; a++) {
                        b->vc[a] -= t[a] / tl * dv;
                        r->m3->bvel[a] += t[a] / tl * dv * Ms * ir;
                    }
                }
            }
            if (b->rId != b->rIdNow || b->rt > 0.1) b->vin = 0;
            if (vr < 0 && -vr > b->vin) {
                b->vin = -vr;
                memcpy(b->rN, N, sizeof N);
            }
            if (b->vin <= 0) memcpy(b->rN, N, sizeof N);
            b->rId = b->rIdNow;
        }
        b->rt = 0;
        b->rn[0] = b->rn[1] = b->rn[2] = 0;
        b->rc = 0;
    } else b->rt += h;
    if (b->vin <= 0 || b->rt > 0.1 || !b->rId) return;
    Obj *r = obj_get(b->rId);
    if (!r || !r->m3 || r->dead) {
        b->vin = 0;
        return;
    }
    double vm[3] = {0, 0, 0};
    for (int p = 0; p < b->np; p++)
        for (int a = 0; a < 3; a++) vm[a] += b->v[p * 3 + a] / b->np;
    double vr = 0;
    for (int a = 0; a < 3; a++) vr += (vm[a] - r->m3->bvel[a]) * b->rN[a];
    double lim = b->re * b->vin;
    if (vr <= lim) return;
    double is = b->im > 0 ? b->im / b->np : 0, ir = sbOf(r) ? 0 : bodyInvM(r), w = is + ir;
    if (w <= 0) return;
    double dv = vr - lim, ds = dv * is / w, dr = dv * ir / w;
    for (int p = 0; p < b->np; p++)
        for (int a = 0; a < 3; a++) b->v[p * 3 + a] -= ds * b->rN[a];
    for (int a = 0; a < 3; a++) {
        b->vc[a] -= ds * b->rN[a];
        r->m3->bvel[a] += dr * b->rN[a];
    }
    (void)o;
}
