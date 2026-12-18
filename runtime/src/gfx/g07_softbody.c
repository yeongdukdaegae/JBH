/* gfx/g07_softbody.c — wakppuBall 3 단계 (소프트바디 · 고무막)
 * gfx.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- wakppuBall 3단계 — 진짜 소프트바디 · 고무막 (3D · jook 와 같은 걸음) ----------
 *   wak.setSoftBody("id", 1): 말랑한 jook 몸 (상자 · 공) 을 마디 입자로 — 모양 맞추기 (shape matching: 돌림 + 부피를 지키는 늘임) 로 원래 모양을 찾아가고
 *     입자 하나하나가 바닥 · 다른 몸 · 고무막 · 다른 소프트바디에 부딪힘 → 충돌 모양도 실제로 찌그러짐 · 모델은 그 마디 (2단계 격자) 를 따라 그려짐
 *   wak.setMembrane([x, y, z], [w, d], "id", 강성, 색): 네 변이 고정된 고무막 (격자 입자 · XPBD 길이 묶음) — 공 · 상자 · 소프트바디가 떨어지면 출렁이며 튕겨 냄
 *   jook 가 1/480 초씩 (wak 가 있을 때만) 걷고, 한 걸음마다 단단한 몸 → 입자 (위치 기반 · 서로 밀어냄: 질량 비) */
typedef struct SB { int np, nc; int (*cs)[2]; double *cl, *cll; unsigned char *ok, *lk; int *comp, ncomp, split, cdirty, big; double *kc, *kR, *kG, *kq, *krc, *kAI; int *kn; double *x, *xp, *v, *r, *r0, *ep, A0I[9]; int plas; unsigned char *surf; double pr, im, mu, bl[3], c[3], R[9], G[9], om, q[4], AqqI[9], last[3], lastV[3], vc[3], rad, hn[3]; int hit, nl, nla[3]; const char *hitId; double rn[3], vin, rN[3], rt, re; int rc; const char *rId, *rIdNow; double tsim, *bt; unsigned char *gone, *cgone; } SB;   /* tsim = 이 몸의 시뮬레이션 시간 (초) · bt = 마디가 떨어져 나온 시각 (−1 = 큰 조각) · gone = 사라진 마디 · cgone = 조각마다 */   /* rn · rc = 이 걸음에 단단한 몸과 닿은 법선 합 · vin = 이번 부딪힘의 다가온 빠르기 · rN · rId = 그 법선 · 몸 · rt = 떨어진 뒤 시간 · re = 반발계수 */   /* hn = 쉴 때 마디가 퍼진 반 크기 (몸 틀 축) · nl = 축마다 칸 수 */
typedef struct Memb { const char *id; Model3 *md; int nx, nz, np, nc; double *x, *xp, *v; int (*cs)[2]; double *cl; unsigned char *pin; double x0, z0, y0, dx, dz, pr, im, alpha, w, d;
    const char *mat; double k, P[3]; char color[8]; int conn, rup, torn, tdirty; double lim; unsigned char *ok; int *li; double *vul, selfRes; int inv; int (*t0[2])[3]; float (*u0[2])[6]; int n0[2]; } Memb;   /* mat = 입힌 머티리얼 (setAdvMate) · ok = 연결부가 살아 있음 · li = 마디마다 [오른쪽, 앞, 대각 a-d, 대각 c-e] 연결 번호 · vul = setVunerable · t0 · u0 = 처음 삼각형 (찢어지면 빼고 다시 씀) */
static Memb **MBS; static int nMBS;
static void q2m(const double *q, double *R) {
    double w = q[0], x = q[1], y = q[2], z = q[3];
    R[0] = 1 - 2 * (y * y + z * z); R[1] = 2 * (x * y - w * z); R[2] = 2 * (x * z + w * y);
    R[3] = 2 * (x * y + w * z); R[4] = 1 - 2 * (x * x + z * z); R[5] = 2 * (y * z - w * x);
    R[6] = 2 * (x * z - w * y); R[7] = 2 * (y * z + w * x); R[8] = 1 - 2 * (x * x + y * y);
}
static void m2q(const double *R, double *q) {
    double t = R[0] + R[4] + R[8];
    if (t > 0) { double s = sqrt(t + 1) * 2; q[0] = s / 4; q[1] = (R[7] - R[5]) / s; q[2] = (R[2] - R[6]) / s; q[3] = (R[3] - R[1]) / s; }
    else if (R[0] > R[4] && R[0] > R[8]) { double s = sqrt(1 + R[0] - R[4] - R[8]) * 2; q[0] = (R[7] - R[5]) / s; q[1] = s / 4; q[2] = (R[1] + R[3]) / s; q[3] = (R[2] + R[6]) / s; }
    else if (R[4] > R[8]) { double s = sqrt(1 + R[4] - R[0] - R[8]) * 2; q[0] = (R[2] - R[6]) / s; q[1] = (R[1] + R[3]) / s; q[2] = s / 4; q[3] = (R[5] + R[7]) / s; }
    else { double s = sqrt(1 + R[8] - R[0] - R[4]) * 2; q[0] = (R[3] - R[1]) / s; q[1] = (R[2] + R[6]) / s; q[2] = (R[5] + R[7]) / s; q[3] = s / 4; }
}
/* A 의 돌림 부분 (Müller 2016 · 앞 걸음의 q 에서 시작) */
static void polarQ(const double *A, double *q) {
    for (int it = 0; it < 6; it++) {
        double R[9], om[3] = {0, 0, 0}, den = 0; q2m(q, R);
        for (int j = 0; j < 3; j++) {
            double r[3] = {R[j], R[3 + j], R[6 + j]}, a[3] = {A[j], A[3 + j], A[6 + j]};
            om[0] += r[1] * a[2] - r[2] * a[1]; om[1] += r[2] * a[0] - r[0] * a[2]; om[2] += r[0] * a[1] - r[1] * a[0]; den += r[0] * a[0] + r[1] * a[1] + r[2] * a[2];
        }
        den = fabs(den) + 1e-9; for (int k = 0; k < 3; k++) om[k] /= den;
        double w = sqrt(om[0] * om[0] + om[1] * om[1] + om[2] * om[2]); if (w < 1e-9) break;
        double s = sin(w / 2) / w, d[4] = {cos(w / 2), om[0] * s, om[1] * s, om[2] * s}, n[4];
        n[0] = d[0] * q[0] - d[1] * q[1] - d[2] * q[2] - d[3] * q[3]; n[1] = d[0] * q[1] + d[1] * q[0] + d[2] * q[3] - d[3] * q[2];
        n[2] = d[0] * q[2] - d[1] * q[3] + d[2] * q[0] + d[3] * q[1]; n[3] = d[0] * q[3] + d[1] * q[2] - d[2] * q[1] + d[3] * q[0];
        double L = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2] + n[3] * n[3]); for (int k = 0; k < 4; k++) q[k] = n[k] / L;
    }
}
static double det3(const double *M) { return M[0] * (M[4] * M[8] - M[5] * M[7]) - M[1] * (M[3] * M[8] - M[5] * M[6]) + M[2] * (M[3] * M[7] - M[4] * M[6]); }
static int inv3(const double *M, double *O) {
    double d = det3(M); if (fabs(d) < 1e-14) return 0;
    O[0] = (M[4] * M[8] - M[5] * M[7]) / d; O[1] = (M[2] * M[7] - M[1] * M[8]) / d; O[2] = (M[1] * M[5] - M[2] * M[4]) / d;
    O[3] = (M[5] * M[6] - M[3] * M[8]) / d; O[4] = (M[0] * M[8] - M[2] * M[6]) / d; O[5] = (M[2] * M[3] - M[0] * M[5]) / d;
    O[6] = (M[3] * M[7] - M[4] * M[6]) / d; O[7] = (M[1] * M[6] - M[0] * M[7]) / d; O[8] = (M[0] * M[4] - M[1] * M[3]) / d; return 1;
}
static SB *sbOf(Obj *o) { return o && o->soft ? o->soft->sb : NULL; }
/* 부딪힘에서 빼는 마디: 사라진 마디 · setDebrisCollide 0 인 몸의 떨어져 나간 조각 */
static inline int sbNC(const SB *b, const Soft *s, int p) { return b->gone[p] || (s->dnocol && b->split && b->comp[p] != b->big); }
static void sbCgone(SB *b) { if (!b->cgone || !b->split) return; for (int c = 0; c < b->ncomp; c++) { int all = b->kn[c] > 0; for (int i = 0; i < b->np && all; i++) if (b->comp[i] == c && !b->gone[i]) all = 0; b->cgone[c] = all; } }
/* 떨어져 나간 조각의 수명 (setDebrisLife · 0 = 그대로 둠) · 충돌 없는 조각은 큰 조각보다 30 아래로 떨어지면 사라짐 (끝없이 떨어지며 감싸는 공이 커지는 것 막음) */
static void sbLife(SB *b, const Soft *s, double h) {
    b->tsim += h; if (!b->split || (s->dlife <= 0 && !s->dnocol)) return; int ch = 0;
    for (int p = 0; p < b->np; p++) if (!b->gone[p] && b->bt[p] >= 0 && ((s->dlife > 0 && b->tsim - b->bt[p] > s->dlife / 1000) || (s->dnocol && b->x[p * 3 + 1] < b->c[1] - 30))) { b->gone[p] = 1; ch = 1; }
    if (ch) sbCgone(b);
}
static void sbFree(Soft *s) { SB *b = s ? s->sb : NULL; if (!b) return; free(b->x); free(b->xp); free(b->v); free(b->r); free(b->r0); free(b->ep); free(b->surf); free(b->cs); free(b->cl); free(b->cll); free(b->ok); free(b->lk); free(b->bt); free(b->gone); free(b->cgone); s->cgone = NULL; free(b->comp); free(b->kc); free(b->kR); free(b->kG); free(b->kq); free(b->krc); free(b->kAI); free(b->kn); free(b); s->sb = NULL; s->comp = NULL; }
static void sbOff(Obj *o) {
    SB *b = sbOf(o); if (!b) return; M3 *m = o->m3;
    memcpy(m->bvel, b->vc, sizeof b->vc);
    if (m->brot) memcpy(m->boff, b->bl, sizeof b->bl); else mvR(b->R, b->bl, m->boff);
    sbFree(o->soft); memset(o->soft->u, 0, sizeof(float) * 3 * o->soft->nn); memset(o->soft->v, 0, sizeof(float) * 3 * o->soft->nn); o->soft->idle = 1; redraw();
}
/* 조각 (wakppuBall 파열): 살아 있는 연결부로 이어진 입자끼리 한 조각 — 조각마다 따로 모양 맞추기 (한 덩이면 예전 그대로) */
static int ufFind(int *p, int x) { while (p[x] != x) { p[x] = p[p[x]]; x = p[x]; } return x; }
static void sbComps(SB *b, Soft *s) {
    b->cdirty = 0; int np = b->np, *p = jb_alloc(sizeof(int) * np), *id = jb_alloc(sizeof(int) * np);
    for (int i = 0; i < np; i++) { p[i] = i; id[i] = -1; }
    for (int q = 0; q < b->nc; q++) if (b->ok[q]) { int a = ufFind(p, b->cs[q][0]), c = ufFind(p, b->cs[q][1]); if (a != c) p[a] = c; }
    int k = 0; for (int i = 0; i < np; i++) { int r = ufFind(p, i); if (id[r] < 0) id[r] = k++; }
    if (k == 1 && !b->split) { free(p); free(id); return; }
    int *comp = jb_alloc(sizeof(int) * np); for (int i = 0; i < np; i++) comp[i] = id[ufFind(p, i)];
    double *kq = jb_alloc(sizeof(double) * 4 * k);
    for (int i = np - 1; i >= 0; i--) memcpy(&kq[comp[i] * 4], b->split ? &b->kq[b->comp[i] * 4] : b->q, sizeof(double) * 4);   /* 새 조각은 그 입자가 있던 조각의 돌림에서 시작 */
    free(b->comp); free(b->kq); b->comp = comp; b->kq = kq; b->ncomp = k;
    b->kc = jb_realloc(b->kc, sizeof(double) * 3 * k); b->kR = jb_realloc(b->kR, sizeof(double) * 9 * k); b->kG = jb_realloc(b->kG, sizeof(double) * 9 * k);
    b->krc = jb_realloc(b->krc, sizeof(double) * 3 * k); b->kAI = jb_realloc(b->kAI, sizeof(double) * 9 * k); b->kn = jb_realloc(b->kn, sizeof(int) * k);
    memset(b->krc, 0, sizeof(double) * 3 * k); memset(b->kn, 0, sizeof(int) * k);
    for (int i = 0; i < np; i++) { int c = comp[i]; b->kn[c]++; for (int a = 0; a < 3; a++) b->krc[c * 3 + a] += b->r[i * 3 + a]; }
    for (int c = 0; c < k; c++) for (int a = 0; a < 3; a++) b->krc[c * 3 + a] /= b->kn[c];
    double *Aq = jb_calloc(sizeof(double) * 9 * k);
    for (int i = 0; i < np; i++) { int c = comp[i]; double d[3]; for (int a = 0; a < 3; a++) d[a] = b->r[i * 3 + a] - b->krc[c * 3 + a]; for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) Aq[c * 9 + a * 3 + e] += d[a] * d[e]; }
    b->big = 0; for (int c = 0; c < k; c++) { if (!inv3(&Aq[c * 9], &b->kAI[c * 9])) memset(&b->kAI[c * 9], 0, sizeof(double) * 9); if (b->kn[c] > b->kn[b->big]) b->big = c; }
    free(Aq); free(p); free(id); b->split = 1; s->comp = b->comp; s->ncomp = k;
    for (int i = 0; i < np; i++) { if (comp[i] == b->big) b->bt[i] = -1; else if (b->bt[i] < 0) b->bt[i] = b->tsim; }   /* 큰 조각에서 떨어져 나온 시각 (setDebrisLife) */
    free(b->cgone); b->cgone = jb_calloc(k); for (int c = 0; c < k; c++) { int all = b->kn[c] > 0; for (int i = 0; i < np && all; i++) if (comp[i] == c && !b->gone[i]) all = 0; b->cgone[c] = all; } s->cgone = b->cgone;
    for (int q = 0; q < b->nc; q++) if (!b->ok[q]) b->surf[b->cs[q][0]] = b->surf[b->cs[q][1]] = 1;   /* 깨진 자리의 안쪽 입자도 이제 겉 — 바닥 · 다른 몸에 부딪힘 */
}
/* 소성 변형 (탄성 < 1): 마디가 모양 틀에서 벗어난 양이 변형 마찰 (항복) 을 넘으면 넘은 만큼 원래 모양 (r) 이 지금 모양 쪽으로 옮겨감
   — 탄성 0 = 바로 (찌그러진 채 남음 · 변형 마찰이 있으면 점토) · 탄성이 클수록 천천히 (누르고 있는 동안만 굳음) · 1 = 늘 원래대로 */
static void sbRestUpd(SB *b) {   /* r 이 바뀐 뒤: 가운데 0 · 연결부 원래 벡터 · 모양 맞추기 역행렬 (조각마다도) */
    int np = b->np; double cm[3] = {0, 0, 0}, Aqq[9] = {0};
    for (int p = 0; p < np; p++) for (int a = 0; a < 3; a++) cm[a] += b->r[p * 3 + a] / np;
    for (int p = 0; p < np; p++) { double *r = &b->r[p * 3]; for (int a = 0; a < 3; a++) r[a] -= cm[a]; for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) Aqq[a * 3 + e] += r[a] * r[e]; }
    if (!inv3(Aqq, b->AqqI)) memset(b->AqqI, 0, sizeof b->AqqI);
    for (int q = 0; q < b->nc; q++) { double *u = &b->r[b->cs[q][0] * 3], *w = &b->r[b->cs[q][1] * 3]; for (int e = 0; e < 3; e++) b->cl[q * 3 + e] = w[e] - u[e]; b->cll[q] = sqrt(dot3g(&b->cl[q * 3], &b->cl[q * 3])); }
    if (b->split) {
        int K = b->ncomp; memset(b->krc, 0, sizeof(double) * 3 * K);
        for (int p = 0; p < np; p++) for (int a = 0; a < 3; a++) b->krc[b->comp[p] * 3 + a] += b->r[p * 3 + a] / b->kn[b->comp[p]];
        double *Aq = jb_calloc(sizeof(double) * 9 * K);
        for (int p = 0; p < np; p++) { int c = b->comp[p]; double d[3]; for (int a = 0; a < 3; a++) d[a] = b->r[p * 3 + a] - b->krc[c * 3 + a]; for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) Aq[c * 9 + a * 3 + e] += d[a] * d[e]; }
        for (int c = 0; c < K; c++) if (!inv3(&Aq[c * 9], &b->kAI[c * 9])) memset(&b->kAI[c * 9], 0, sizeof(double) * 9);
        free(Aq);
    }
}
/* 칸마다 부피 지킴 (소성 몸만): 격자 칸 (마디 8개) 의 부피 ≈ det[ex ey ez] (축마다 네 변의 평균) 을 처음 부피로 되돌림 (PBD)
   — 누른 곳의 칸이 납작해지면 그 부피만큼 옆 · 위로 밀려남 (가장자리가 솟음 · 눌린 공은 도넛처럼) */
static void sbCellVol(SB *b, const Soft *s) {
    int N0 = softN(s, 0), N1 = softN(s, 1), st[3] = {1, N0, N0 * N1};
    for (int z = 0; z < s->na[2]; z++) for (int y = 0; y < s->na[1]; y++) for (int x = 0; x < s->na[0]; x++) {
        int c0 = x + y * st[1] + z * st[2], id[8]; for (int c = 0; c < 8; c++) id[c] = c0 + (c & 1 ? st[0] : 0) + (c & 2 ? st[1] : 0) + (c & 4 ? st[2] : 0);
        if (b->split) { int k = b->comp[id[0]], ok = 1; for (int c = 1; c < 8; c++) if (b->comp[id[c]] != k) ok = 0; if (!ok) continue; }
        double E[3][3] = {{0}}, E0[3][3] = {{0}};
        for (int c = 0; c < 8; c++) for (int a = 0; a < 3; a++) { double sg = (c >> a) & 1 ? 0.25 : -0.25; for (int q = 0; q < 3; q++) { E[a][q] += sg * b->x[id[c] * 3 + q]; E0[a][q] += sg * b->r0[id[c] * 3 + q]; } }
        double V = E[0][0] * (E[1][1] * E[2][2] - E[1][2] * E[2][1]) - E[0][1] * (E[1][0] * E[2][2] - E[1][2] * E[2][0]) + E[0][2] * (E[1][0] * E[2][1] - E[1][1] * E[2][0]);
        double V0 = E0[0][0] * (E0[1][1] * E0[2][2] - E0[1][2] * E0[2][1]) - E0[0][1] * (E0[1][0] * E0[2][2] - E0[1][2] * E0[2][0]) + E0[0][2] * (E0[1][0] * E0[2][1] - E0[1][1] * E0[2][0]);
        double sg0 = V0 < 0 ? -1 : 1; V0 *= sg0; V *= sg0;   /* 격자 방향에 따라 부호가 바뀜 */
        if (V0 < 1e-12) continue; double C = V - V0; if (fabs(C) < 1e-4 * V0) continue;
        double G[3][3]; cross3(E[1], E[2], G[0]); cross3(E[2], E[0], G[1]); cross3(E[0], E[1], G[2]);   /* ∂V/∂ex · ey · ez */
        double gc[8][3], sum = 0;
        for (int c = 0; c < 8; c++) { for (int q = 0; q < 3; q++) { gc[c][q] = 0; for (int a = 0; a < 3; a++) gc[c][q] += ((c >> a) & 1 ? 0.25 : -0.25) * G[a][q]; } sum += dot3g(gc[c], gc[c]); }
        if (V < 0.25 * V0 || V > 4 * V0) continue;   /* 뒤집히거나 크게 일그러진 칸은 건드리지 않음 (튀지 않게) */
        if (sum < 1e-18) continue; double lam = -C / sum * 0.5 * sg0, cz = cbrt(V0), mx = 0;   /* 반만 (다른 묶음과 다투지 않게) */
        for (int c = 0; c < 8; c++) { double m = fabs(lam) * sqrt(dot3g(gc[c], gc[c])); if (m > mx) mx = m; }
        if (mx > 0.03 * cz) lam *= 0.03 * cz / mx;   /* 한 번에 칸 크기의 3 % 까지만 */
        for (int c = 0; c < 8; c++) for (int q = 0; q < 3; q++) b->x[id[c] * 3 + q] += lam * gc[c][q];
    }
}
static void sbPlastic(SB *b, const Soft *s, double h) {
    if (s->el >= 1 || b->im <= 0) return;
    double kap = s->el <= 0 ? 1 : 1 - exp(-h * 40 * (1 - s->el) * (1 - s->el) / (s->el + 0.02)), y = s->yf * 0.1 * fmax(b->rad, 0.05), hd = 0.5 * s->yf;   /* hd = 가공 경화 (변형 마찰이 있으면 이미 변형된 만큼 더 버팀 · 점토 · 금속처럼) */
    int K = b->split ? b->ncomp : 1, ch = 0; double *C = jb_calloc(sizeof(double) * 3 * K);
    for (int p = 0; p < b->np; p++) { int c = b->split ? b->comp[p] : 0, n = b->split ? b->kn[c] : b->np; for (int a = 0; a < 3; a++) C[c * 3 + a] += b->x[p * 3 + a] / n; }
    for (int p = 0; p < b->np; p++) {
        int c = b->split ? b->comp[p] : 0; const double *R = b->split ? &b->kR[c * 9] : b->R, *rc = b->split ? &b->krc[c * 3] : NULL;
        double w[3], l[3], e[3]; for (int a = 0; a < 3; a++) w[a] = b->x[p * 3 + a] - C[c * 3 + a]; mvRT(R, w, l);
        for (int a = 0; a < 3; a++) e[a] = l[a] - (b->r[p * 3 + a] - (rc ? rc[a] : 0));
        double yp = y + hd * b->ep[p], L = sqrt(dot3g(e, e)); if (L <= yp || L < 1e-9) continue;
        double k = (L - yp) / L * kap; for (int a = 0; a < 3; a++) b->r[p * 3 + a] += e[a] * k; b->ep[p] += (L - yp) * kap; ch = 1;
    }
    free(C);
    if (ch && !b->split && !ARCADE) {   /* 소성 흐름은 부피를 지킴 — 처음 모양 (r0) 에서 지금 원래 모양 (r) 으로 가는 선형 맞춤의 행렬식으로 부피 비를 재서 되돌림 (눌린 만큼 옆으로 퍼짐) */
        double A[9] = {0}, T[9]; for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) A[a * 3 + e] += b->r[p * 3 + a] * b->r0[p * 3 + e];
        for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) T[a * 3 + e] = A[a * 3] * b->A0I[e] + A[a * 3 + 1] * b->A0I[3 + e] + A[a * 3 + 2] * b->A0I[6 + e];
        double dt = det3(T); if (dt > 0.05 && fabs(dt - 1) > 1e-4) { double k = 1 / cbrt(dt); for (int q = 0; q < 3 * b->np; q++) b->r[q] *= k; }
    }
    if (ch) sbRestUpd(b);
}
static void sbOn(Obj *o) {
    Soft *s = o->soft; M3 *m = o->m3; int N0 = softN(s, 0), N1 = softN(s, 1), np = s->nn, *na = s->na;
    SB *b = jb_calloc(sizeof(SB)); b->np = np;
    b->x = jb_alloc(sizeof(double) * 3 * np); b->xp = jb_alloc(sizeof(double) * 3 * np); b->v = jb_alloc(sizeof(double) * 3 * np); b->r = jb_alloc(sizeof(double) * 3 * np); b->surf = jb_calloc(np);
    double R[9], c[3]; rotMat(m->rot, R); bodyC(o, c);
    if (m->brot) memcpy(b->bl, m->boff, sizeof b->bl); else mvRT(R, m->boff, b->bl);
    double mn = m->body == 2 ? 2 * m->brad : fmin(m->bsize[0], fmin(m->bsize[1], m->bsize[2]));
    b->pr = mn * 0.2; for (int a = 0; a < 3; a++) b->pr = fmin(b->pr, (m->body == 2 ? 2 * m->brad : m->bsize[a]) / (2.0 * na[a])); b->pr *= 0.9;   /* 축마다 간격 중 가장 좁은 것의 반 */
    double cm[3] = {0, 0, 0};
    for (int i = 0; i < np; i++) {
        int k[3] = {i % N0, (i / N0) % N1, i / (N0 * N1)}; double g[3], *r = &b->r[i * 3];
        for (int a = 0; a < 3; a++) { g[a] = 2.0 * k[a] / na[a] - 1; if (k[a] == 0 || k[a] == na[a]) b->surf[i] = 1; }
        if (m->body == 2) {   /* 정육면체 → 공 (고르게 펴기) */
            double x2 = g[0] * g[0], y2 = g[1] * g[1], z2 = g[2] * g[2], rr = m->brad - b->pr;
            r[0] = g[0] * sqrt(fmax(0, 1 - y2 / 2 - z2 / 2 + y2 * z2 / 3)) * rr; r[1] = g[1] * sqrt(fmax(0, 1 - z2 / 2 - x2 / 2 + z2 * x2 / 3)) * rr; r[2] = g[2] * sqrt(fmax(0, 1 - x2 / 2 - y2 / 2 + x2 * y2 / 3)) * rr;
        } else for (int a = 0; a < 3; a++) r[a] = g[a] / 2 * fmax(m->bsize[a] - 2 * b->pr, m->bsize[a] * 0.3);
        for (int a = 0; a < 3; a++) cm[a] += r[a] / np;
    }
    double Aqq[9] = {0};
    for (int i = 0; i < np; i++) {
        double *r = &b->r[i * 3]; for (int a = 0; a < 3; a++) r[a] -= cm[a];
        for (int a = 0; a < 3; a++) for (int d = 0; d < 3; d++) Aqq[a * 3 + d] += r[a] * r[d];
        b->rad = fmax(b->rad, sqrt(dot3g(r, r)));
        double w[3]; mvR(R, r, w);
        for (int a = 0; a < 3; a++) { b->x[i * 3 + a] = b->xp[i * 3 + a] = c[a] + w[a]; b->v[i * 3 + a] = m->bvel[a]; }
    }
    if (!inv3(Aqq, b->AqqI)) memset(b->AqqI, 0, sizeof b->AqqI);
    b->r0 = jb_alloc(sizeof(double) * 3 * np); memcpy(b->r0, b->r, sizeof(double) * 3 * np); memcpy(b->A0I, b->AqqI, sizeof b->A0I); b->ep = jb_calloc(sizeof(double) * np);   /* 처음 모양 (그리기 격자 u 의 기준 · 소성 변형으로 r 이 바뀌어도 그대로) */
    {   /* 이웃 마디끼리 길이 묶음 (축 · 면 대각선) — 눌린 마디가 이웃을 끌고 가 닿는 넓이가 생김 (모양 맞추기만으로는 한 점에 무게가 몰림) */
        int cap = np * 13, st[3] = {1, N0, N0 * N1}, cn = s->conn ? s->conn : 18; b->cs = jb_alloc(sizeof(int) * 2 * cap); b->cl = jb_alloc(sizeof(double) * 3 * cap); b->cll = jb_alloc(sizeof(double) * cap);
        for (int i = 0; i < np; i++) {   /* 연결부 수 (setAdvMate): 6 = 축만 · 18 = + 면 대각선 (기본) · 26 = + 몸 대각선 */
            int k[3] = {i % N0, (i / N0) % N1, i / (N0 * N1)};
            for (int a = 0; a < 3; a++) {
                if (k[a] < na[a]) { b->cs[b->nc][0] = i; b->cs[b->nc][1] = i + st[a]; b->nc++; }
                int e = (a + 1) % 3;
                if (cn >= 18 && k[a] < na[a] && k[e] < na[e]) { b->cs[b->nc][0] = i; b->cs[b->nc][1] = i + st[a] + st[e]; b->nc++; b->cs[b->nc][0] = i + st[a]; b->cs[b->nc][1] = i + st[e]; b->nc++; }
            }
            if (cn >= 26 && k[0] < na[0] && k[1] < na[1] && k[2] < na[2]) {
                int X = st[1], Z = st[2], A[4][2] = {{i, i + 1 + X + Z}, {i + 1, i + X + Z}, {i + X, i + 1 + Z}, {i + 1 + X, i + Z}};
                for (int q = 0; q < 4; q++) { b->cs[b->nc][0] = A[q][0]; b->cs[b->nc][1] = A[q][1]; b->nc++; }
            }
        }
        b->ok = jb_alloc(b->nc ? b->nc : 1); memset(b->ok, 1, b->nc ? b->nc : 1);
        b->lk = jb_alloc(b->np ? b->np : 1); memset(b->lk, 0, b->np ? b->np : 1);
        b->gone = jb_calloc(b->np ? b->np : 1); b->bt = jb_alloc(sizeof(double) * (b->np ? b->np : 1)); for (int p = 0; p < b->np; p++) b->bt[p] = -1;
        for (int q = 0; q < b->nc; q++) { double *u = &b->r[b->cs[q][0] * 3], *w = &b->r[b->cs[q][1] * 3]; int e; for (e = 0; e < 3; e++) b->cl[q * 3 + e] = w[e] - u[e]; b->cll[q] = sqrt(dot3g(&b->cl[q * 3], &b->cl[q * 3])); }
    }
    memcpy(b->R, R, sizeof R); m2q(R, b->q); memcpy(b->c, c, sizeof c);
    b->im = bodyInvM(o) * np;
    b->mu = m->bfricSet ? m->bfric : 0.5;
    b->last[0] = o->pos[0]; b->last[1] = o->pos[1]; b->last[2] = m->z; memcpy(b->lastV, m->bvel, sizeof b->lastV); memcpy(b->vc, m->bvel, sizeof b->vc);
    s->sb = b; s->idle = 0; s->ball = m->body == 2; softBox(o);
}
/* 걸음마다 단단한 몸의 가운데 · 돌림 · 반 크기 · 감싸는 반지름을 한 번만 셈 (입자마다 rotMat 을 부르면 아주 느림) */
typedef struct { Obj *o; double c[3], R[9], h[3], ah[3], rs[3], rad, im; int ball, skip; } BCache;   /* ah · rs = 돌린 상자의 세계 축 반 크기 · 행 |R| 합 (입자마다 mvRT 전에 빨리 거름) */
static BCache *BCC; static int capBCC;
static void bcFill(Obj **B, int nb) {
    if (nb > capBCC) { capBCC = nb * 2; BCC = jb_realloc(BCC, sizeof(BCache) * capBCC); }
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j]; Obj *o = B[j]; M3 *m = o->m3; k->o = o; k->skip = m->btrig || sbOf(o) != NULL; if (k->skip) continue;
        bodyC(o, k->c); bodyR(o, k->R); k->ball = m->body == 2; k->im = bodyInvM(o);
        for (int a = 0; a < 3; a++) k->h[a] = m->bsize[a] / 2;
        k->rad = k->ball ? m->brad : sqrt(dot3g(k->h, k->h));
        for (int a = 0; a < 3; a++) { double *R = k->R; k->ah[a] = fabs(R[3 * a]) * k->h[0] + fabs(R[3 * a + 1]) * k->h[1] + fabs(R[3 * a + 2]) * k->h[2]; k->rs[a] = fabs(R[3 * a]) + fabs(R[3 * a + 1]) + fabs(R[3 * a + 2]); }
    }
}
/* 입자 p (반지름 pr) 와 단단한 jook 몸 — 겹치면 몸 → 입자 방향 n · 깊이 */
static int pbHitC(BCache *k, const double *p, double pr, double *n, double *dep) {
    double d[3] = {p[0] - k->c[0], p[1] - k->c[1], p[2] - k->c[2]};
    if (k->ball) {
        double L2 = dot3g(d, d), rr = k->rad + pr; if (L2 >= rr * rr) return 0;
        double L = sqrt(L2); if (L > 1e-9) for (int a = 0; a < 3; a++) n[a] = d[a] / L; else { n[0] = n[2] = 0; n[1] = 1; }
        *dep = rr - L; return 1;
    }
    double rr = k->rad + pr; if (dot3g(d, d) >= rr * rr) return 0;
    for (int a = 0; a < 3; a++) if (fabs(d[a]) > (k->ah[a] + pr * k->rs[a]) * (1 + 1e-12) + 1e-12) return 0;   /* 세계 축 상자 밖 = 아래 자기 축 검사도 반드시 실패 */
    double l[3], *h = k->h, *R = k->R; mvRT(R, d, l);
    for (int a = 0; a < 3; a++) if (fabs(l[a]) > h[a] + pr) return 0;
    double q[3], e[3], nl[3] = {0, 0, 0}; for (int a = 0; a < 3; a++) { q[a] = l[a] < -h[a] ? -h[a] : l[a] > h[a] ? h[a] : l[a]; e[a] = l[a] - q[a]; }
    double L2 = dot3g(e, e);
    if (L2 > 1e-14) { double L = sqrt(L2); if (L >= pr) return 0; for (int a = 0; a < 3; a++) nl[a] = e[a] / L; *dep = pr - L; }
    else { int ax = 0; double best = 1e30; for (int a = 0; a < 3; a++) { double g = h[a] - fabs(l[a]); if (g < best) { best = g; ax = a; } } nl[ax] = l[ax] < 0 ? -1 : 1; *dep = pr + best; }
    mvR(R, nl, n); return 1;
}
/* 서로 밀어냄 (위치 · 질량 비) — 입자 x · 몸 o · 몸은 속도도 (위치 바뀜 / h) · 입자는 마찰 (몸에 대해 미끄러진 만큼 줄임) */
static void pbPush(double *x, double *xp, double ip, BCache *k, const double *n, double dep, double h, double mu, double vcap) {   /* vcap ≥ 0 = 몸이 받는 법선 속도 한도 (압축 한계로 무겁게 받치는 마디: 운동량이 생기지 않게) */
    Obj *o = k->o; double ib = k->im, w = ip + ib; if (w <= 0) return;
    double *bv = o->m3->bvel;
    if (ib > 0) {   /* 몸: 겹친 만큼 자리만 옮기고, 속도는 입자 쪽으로 다가오던 만큼만 없앰 (비탄성 충격) — 겹친 깊이 / h 를 속도로 주면 깊이 박힌 공이 아주 빠르게 튕겨 나감 (에너지가 생김) */
        double d[3], vn = 0; for (int a = 0; a < 3; a++) vn += (bv[a] - (x[a] - xp[a]) / h) * n[a];
        double dv = vn > 0 ? vn * ib / w : 0; if (vcap >= 0 && dv > vcap) dv = vcap;
        for (int a = 0; a < 3; a++) { d[a] = -n[a] * dep * ib / w; bv[a] -= n[a] * dv; k->c[a] += d[a]; } bodyMove(o, d);
        if (vn > 1 && o->soft && o->soft->deform) { double dir[3] = {-n[0], -n[1], -n[2]}; softHit(o, dir, vn * fmin(1, 2 * ib / w), x); }   /* 가변체: 말랑한 몸 (조각 등) 의 입자에 맞아도 눌림 (가벼운 입자는 조금) */
    }
    double vin = 0; for (int a = 0; a < 3; a++) vin += ((x[a] - xp[a]) / h - bv[a]) * n[a];   /* 밀기 전 몸에 대한 법선 속도 (다가오면 < 0) */
    for (int a = 0; a < 3; a++) x[a] += n[a] * dep * ip / w;
    if (ip > 0) {   /* 입자도 다가오던 것보다 빠르게 떨어져 나가지 않음 (밀어낸 깊이 / h 가 속도가 되면 맞은 점토가 날아감 · 운동량이 생김) */
        double vpn = 0, vbn = 0; for (int a = 0; a < 3; a++) { vpn += (x[a] - xp[a]) / h * n[a]; vbn += bv[a] * n[a]; }
        const double FL = 0.5;
        double cap = vbn + fmax(fmax(0, -vin), fmin(dep / h, FL));   /* 얕은 겹침은 예전처럼 조금 밀어냄 (놓여 있는 몸이 흔들려 넘어지지 않게) */ if (vpn > cap) for (int a = 0; a < 3; a++) xp[a] += n[a] * (vpn - cap) * h;   /* 다가오던 빠르기까지만 (그보다 빠르게 튀면 에너지가 생김 · 반발계수는 sbRestit) */
    }
    if (ip <= 0 || mu <= 0) return;
    {   /* 점성 (말랑한 몸의 닿은 입자): 몸에 대해 미끄러지는 빠르기가 10 × 마찰 (1/초) 로 줆 · 반작용은 몸에 — 점토가 맞고 끝없이 구르거나 미끄러지지 않음 */
        double vr[3], vn = 0; for (int a = 0; a < 3; a++) { vr[a] = (x[a] - xp[a]) / h - bv[a]; vn += vr[a] * n[a]; }
        double kk = 1 - exp(-10 * mu * h);
        for (int a = 0; a < 3; a++) { double J = (vr[a] - vn * n[a]) * kk / w; xp[a] += J * ip * h; if (ib > 0) bv[a] += J * ib; }
    }
    double dx[3]; for (int a = 0; a < 3; a++) dx[a] = x[a] - xp[a] - bv[a] * h;
    double dn = dot3g(dx, n), t[3]; for (int a = 0; a < 3; a++) t[a] = dx[a] - dn * n[a];
    double tl = sqrt(dot3g(t, t)), lim = mu * dep, kf = tl <= lim ? 1 : lim / tl;
    for (int a = 0; a < 3; a++) { x[a] -= t[a] * kf * ip / w; if (ib > 0) bv[a] += t[a] / h * kf * ib / w; }   /* 마찰의 반작용도 몸에 (없으면 입자만 몸 쪽으로 끌려 운동량이 생김) */
}
/* 입자끼리 (속도 제한): 겹친 만큼 밀어내되, 떨어지는 상대 빠르기는 다가오던 빠르기 (+ 얕은 겹침의 작은 밀어냄) 까지만 — 깊이 / h 가 속도가 되면 에너지가 생김 (유리 조각이 점토를 뒤로 날리고 바닥을 뚫고 감) */
static int ppHitX(double *a, double *ap, double ia, double *b, double *bp, double ib, double rr, double h) {
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L2 = dot3g(d, d), w = ia + ib;
    if (L2 >= rr * rr || L2 < 1e-18 || w <= 0) return 0;
    double L = sqrt(L2), n[3] = {d[0] / L, d[1] / L, d[2] / L}, dep = rr - L, vin = 0;   /* n = a → b */
    for (int q = 0; q < 3; q++) vin += ((b[q] - bp[q]) - (a[q] - ap[q])) / h * n[q];
    for (int q = 0; q < 3; q++) { a[q] -= n[q] * dep * ia / w; b[q] += n[q] * dep * ib / w; }
    double vout = 0; for (int q = 0; q < 3; q++) vout += ((b[q] - bp[q]) - (a[q] - ap[q])) / h * n[q];
    double cap = fmax(fmax(0, -vin), fmin(dep / h, 0.5));
    if (vout > cap) { double ex = (vout - cap) * h; for (int q = 0; q < 3; q++) { ap[q] -= n[q] * ex * ia / w; bp[q] += n[q] * ex * ib / w; } }
    return 1;
}
static int ppHit(double *a, double ia, double *b, double ib, double rr) {
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L2 = dot3g(d, d), w = ia + ib;
    if (L2 >= rr * rr || L2 < 1e-18 || w <= 0) return 0;
    double L = sqrt(L2), k = (rr - L) / L / w; for (int q = 0; q < 3; q++) { a[q] -= d[q] * k * ia; b[q] += d[q] * k * ib; }
    return 1;
}
static void mbRange(Memb *M, const double *p, double r, int *i0, int *i1, int *j0, int *j1) {
    *i0 = (int)floor((p[0] - r - M->x0) / M->dx) - 1; *i1 = (int)ceil((p[0] + r - M->x0) / M->dx) + 1;
    *j0 = (int)floor((p[2] - r - M->z0) / M->dz) - 1; *j1 = (int)ceil((p[2] + r - M->z0) / M->dz) + 1;
    if (*i0 < 0) *i0 = 0; if (*j0 < 0) *j0 = 0; if (*i1 > M->nx) *i1 = M->nx; if (*j1 > M->nz) *j1 = M->nz;
}
static void mbFree(Memb *M) { free(M->x); free(M->xp); free(M->v); free(M->cs); free(M->cl); free(M->pin); free(M->ok); free(M->li); free(M->vul); for (int q = 0; q < 2; q++) { free(M->t0[q]); free(M->u0[q]); } free(M); }
static Memb *mbValid(int k) {   /* 고무막 오브젝트가 지워졌거나 다른 모델로 바뀌면 고무막도 없앰 (모델은 놓지 않음 — 복제가 같이 쓸 수 있음) */
    Memb *M = MBS[k]; Obj *o = obj_get(M->id);
    if (o && !o->dead && o->kind == OK_M3D && o->m3 && o->m3->model == M->md) return M;
    mbFree(M); MBS[k] = MBS[--nMBS]; return NULL;
}
static int wakAny(Obj **B, int nb) { if (nMBS) return 1; for (int i = 0; i < nb; i++) if (sbOf(B[i])) return 1; return 0; }
/* 입자 틈이 넓은 말랑한 상자 (얇고 넓은 판자 = 넓은 쪽 마디 간격이 입자보다 훨씬 큼): 들어오는 공 · 입자를 마디가 아니라 "몸 틀의 상자 겉" 과 부딪히게 하고,
   미는 양은 닿은 자리 둘레 마디 8 개에 3중 선형 무게로 나눔 (안 그러면 총알이 마디 사이 틈으로 그냥 빠져나감) */
static int sbEmbOk(const SB *e, double rin) {
    if (e->split || e->nl < 1) return 0; double sp = 0; for (int a = 0; a < 3; a++) sp = fmax(sp, 2 * e->hn[a] / e->nla[a]);
    return sp - 2 * e->pr > 0.5 * rin;   /* 대각선 틈은 간격 × √2 라 넉넉히 */
}
static int sbEmb(SB *e, const double *p, double rin, double ip, double *mv, double *fr, const double *pv, double h) {   /* pv = 들어온 몸의 속도 (있으면 밀린 마디가 그보다 빠르게 떨어져 나가지 않음) */   /* p (반지름 rin · 질량 역수 ip) 를 밀어낼 양 mv · 마디도 밀었으면 1 */
    double d[3] = {p[0] - e->c[0], p[1] - e->c[1], p[2] - e->c[2]}, l[3], H[3], q[3], nl[3] = {0, 0, 0}, dep; mvRT(e->R, d, l);
    for (int a = 0; a < 3; a++) { H[a] = e->hn[a] + e->pr; if (fabs(l[a]) > H[a] + rin) return 0; q[a] = l[a] < -H[a] ? -H[a] : l[a] > H[a] ? H[a] : l[a]; }
    double ex[3] = {l[0] - q[0], l[1] - q[1], l[2] - q[2]}, L2 = dot3g(ex, ex);
    if (L2 > 1e-14) { double L = sqrt(L2); if (L >= rin) return 0; for (int a = 0; a < 3; a++) nl[a] = ex[a] / L; dep = rin - L; }
    else { int ax = 0; double best = 1e30; for (int a = 0; a < 3; a++) { double g = H[a] - fabs(l[a]); if (g < best) { best = g; ax = a; } } if (best > rin + e->pr) return 0; nl[ax] = l[ax] < 0 ? -1 : 1; q[ax] = H[ax] * nl[ax]; dep = rin + best; }   /* 깊이 박힌 것은 건드리지 않음 (한 번에 멀리 밀면 속도가 터짐) */
    int N0 = e->nla[0] + 1, N1 = e->nla[1] + 1, i0[3]; double tt[3];
    for (int a = 0; a < 3; a++) { int n = e->nla[a]; double hn = e->hn[a] > 1e-9 ? e->hn[a] : 1e-9, f = (fmin(fmax(q[a], -hn), hn) + hn) / (2 * hn) * n; i0[a] = (int)floor(f); if (i0[a] > n - 1) i0[a] = n - 1; if (i0[a] < 0) i0[a] = 0; tt[a] = f - i0[a]; }
    double w[8], s2 = 0; int id[8];
    for (int k = 0; k < 8; k++) { int dx = k & 1, dy = (k >> 1) & 1, dz = k >> 2; w[k] = (dx ? tt[0] : 1 - tt[0]) * (dy ? tt[1] : 1 - tt[1]) * (dz ? tt[2] : 1 - tt[2]); id[k] = (i0[0] + dx) + (i0[1] + dy) * N0 + (i0[2] + dz) * N0 * N1; s2 += w[k] * w[k]; }
    double nw[3]; mvR(e->R, nl, nw); double W = ip + e->im * s2; if (W <= 0) return 0;
    for (int a = 0; a < 3; a++) mv[a] = nw[a] * dep * ip / W; if (fr) *fr = ip / W;
    for (int k = 0; k < 8; k++) {
        if (w[k] <= 0) continue; double s = dep * e->im * w[k] / W, *x = &e->x[id[k] * 3], *xp = &e->xp[id[k] * 3]; for (int a = 0; a < 3; a++) x[a] -= nw[a] * s;
        if (pv) { double vn = 0, bn = 0; for (int a = 0; a < 3; a++) { vn -= (x[a] - xp[a]) / h * nw[a]; bn -= pv[a] * nw[a]; } if (vn > bn) for (int a = 0; a < 3; a++) xp[a] -= nw[a] * (vn - bn) * h; }
    }
    return 1;
}
static void sbCapV(double *y, double *yp, const double *mv, const double *v0, const double *vb, double h) {   /* 밀린 입자: mv 방향 빠르기를 (몸에 대해) 다가오던 만큼까지만 */
    double L = sqrt(dot3g(mv, mv)); if (L < 1e-12) return; double m[3] = {mv[0] / L, mv[1] / L, mv[2] / L}, vin = 0, vo = 0;
    for (int a = 0; a < 3; a++) { vin += (v0[a] - vb[a]) * m[a]; vo += ((y[a] - yp[a]) / h - vb[a]) * m[a]; }
    double cap = fmax(fmax(0, -vin), fmin(L / h, 0.5)); if (vo > cap) for (int a = 0; a < 3; a++) yp[a] += m[a] * (vo - cap) * h;
}
/* 점성 (박힌 단단한 몸): 몸 틀 상자 안에 가운데가 들어간 몸의 속도를 둘레 마디 속도 쪽으로 끌어 맞춤 — 반대 충격은 그 마디들에 (운동량 보존)
 *   빠르기 차이가 c (1/초) 의 빠르기로 줄어듦 · c = 50 × 마찰 (점토 0.8 → 40/초 = 24 m/s 공이 ≈ 0.6 만큼 파고듦) · 박힌 공이 점토 안에서 가라앉으며 점토를 밀어 올리던 것 막음 */
static void sbVisc(SB *e, const double *p, double ib, double *bv, double h) {
    if (ib <= 0 || e->im <= 0 || e->mu <= 0 || e->split || e->nl < 1) return;
    double d[3] = {p[0] - e->c[0], p[1] - e->c[1], p[2] - e->c[2]}, l[3]; mvRT(e->R, d, l);
    for (int a = 0; a < 3; a++) if (fabs(l[a]) > e->hn[a]) return;
    int N0 = e->nla[0] + 1, N1 = e->nla[1] + 1, i0[3]; double tt[3];
    for (int a = 0; a < 3; a++) { int n = e->nla[a]; double hn = e->hn[a] > 1e-9 ? e->hn[a] : 1e-9, f = (l[a] + hn) / (2 * hn) * n; i0[a] = (int)floor(f); if (i0[a] > n - 1) i0[a] = n - 1; if (i0[a] < 0) i0[a] = 0; tt[a] = f - i0[a]; }
    double w[8], s2 = 0, vl[3] = {0, 0, 0}; int id[8];
    for (int k = 0; k < 8; k++) { int dx = k & 1, dy = (k >> 1) & 1, dz = k >> 2; w[k] = (dx ? tt[0] : 1 - tt[0]) * (dy ? tt[1] : 1 - tt[1]) * (dz ? tt[2] : 1 - tt[2]); id[k] = (i0[0] + dx) + (i0[1] + dy) * N0 + (i0[2] + dz) * N0 * N1; s2 += w[k] * w[k];
        for (int a = 0; a < 3; a++) vl[a] += w[k] * (e->x[id[k] * 3 + a] - e->xp[id[k] * 3 + a]) / h; }
    double W = ib + e->im * s2, kk = 1 - exp(-50 * e->mu * h); if (W <= 0) return;
    for (int a = 0; a < 3; a++) {
        double J = (vl[a] - bv[a]) * kk / W;   /* 충격 (질량 × 속도) */
        bv[a] += J * ib;
        for (int k = 0; k < 8; k++) if (w[k] > 0) e->xp[id[k] * 3 + a] += J * e->im * w[k] * h;   /* 마디 속도 -= J·im·w */
    }
}
/* 반발계수 (단단한 몸과 부딪힐 때): 떨어지는 상대 빠르기 ≤ e × 다가온 빠르기 — 그보다 빠르면 남는 만큼 두 몸에서 덜어냄 (질량 비 · 덜어낸 에너지는 변형 · 열로 사라짐)
   말랑한 몸은 입자 탄성으로 저절로 튀므로 e 를 넘으면 에너지가 생긴 것처럼 보임 (점토가 돌에 맞고 크게 튕김) */
static void sbRestit(SB *b, Obj *o, double h) {
    if (b->rc > 0) {
        double L = sqrt(dot3g(b->rn, b->rn)); Obj *r = obj_get(b->rIdNow);
        if (L > 1e-9 && r && r->m3) {
            double N[3] = {b->rn[0] / L, b->rn[1] / L, b->rn[2] / L}, vm[3] = {0, 0, 0}; for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) vm[a] += b->v[p * 3 + a] / b->np;
            double vr = 0; for (int a = 0; a < 3; a++) vr += (vm[a] - r->m3->bvel[a]) * N[a];
            if (N[1] > 0 && b->im > 0 && b->mu > 0) {   /* 몸 전체 마찰 (쿨롱): 얹힌 무게 전체로 — 입자 하나하나는 제 무게만 알아 점토가 맞고 한참 미끄러졌음 */
                double mu = sqrt(b->mu * (r->m3->bfricSet ? r->m3->bfric : 0.5)), t[3], tl = 0;
                for (int a = 0; a < 3; a++) { t[a] = vm[a] - r->m3->bvel[a] - vr * N[a]; tl += t[a] * t[a]; } tl = sqrt(tl);
                if (tl > 1e-9) {
                    double dv = fmin(tl, mu * BOX_G * boxGrav * N[1] * h), ir = sbOf(r) ? 0 : bodyInvM(r), Ms = b->np / b->im;
                    for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) b->v[p * 3 + a] -= t[a] / tl * dv;
                    for (int a = 0; a < 3; a++) { b->vc[a] -= t[a] / tl * dv; r->m3->bvel[a] += t[a] / tl * dv * Ms * ir; }
                }
            }
            if (b->rId != b->rIdNow || b->rt > 0.1) b->vin = 0;
            if (vr < 0 && -vr > b->vin) { b->vin = -vr; memcpy(b->rN, N, sizeof N); }
            if (b->vin <= 0) memcpy(b->rN, N, sizeof N);
            b->rId = b->rIdNow;
        }
        b->rt = 0; b->rn[0] = b->rn[1] = b->rn[2] = 0; b->rc = 0;
    } else b->rt += h;
    if (b->vin <= 0 || b->rt > 0.1 || !b->rId) return;
    Obj *r = obj_get(b->rId); if (!r || !r->m3 || r->dead) { b->vin = 0; return; }
    double vm[3] = {0, 0, 0}; for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) vm[a] += b->v[p * 3 + a] / b->np;
    double vr = 0; for (int a = 0; a < 3; a++) vr += (vm[a] - r->m3->bvel[a]) * b->rN[a];
    double lim = b->re * b->vin; if (vr <= lim) return;
    double is = b->im > 0 ? b->im / b->np : 0, ir = sbOf(r) ? 0 : bodyInvM(r), w = is + ir; if (w <= 0) return;
    double dv = vr - lim, ds = dv * is / w, dr = dv * ir / w;
    for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) b->v[p * 3 + a] -= ds * b->rN[a];
    for (int a = 0; a < 3; a++) { b->vc[a] -= ds * b->rN[a]; r->m3->bvel[a] += dr * b->rN[a]; }
    (void)o;
}
/* Terra 지형과 무른 몸 (소프트바디 입자 · Fluwery 입자 · SteamFunk 칸) — 그 자리 땅 높이 · 법선 (동굴 구멍 · 지형 밖은 없음) */
static int terGround(double x, double z, double *y, double *n, const char **id) {
    for (int t = 0; t < nTERS; t++) { const Terra *T = TERS[t]; if (!T->o || T->o->dead) continue;
        if (x < T->lo[0] || x > T->lo[0] + T->ext[0] || z < T->lo[2] || z > T->lo[2] + T->ext[2]) continue;
        if (T->hole) { int i = (int)((x - T->lo[0]) / T->dx), j = (int)((z - T->lo[2]) / T->dz); if (i >= 0 && j >= 0 && i < T->nx - 1 && j < T->nz - 1 && T->hole[(size_t)j * (T->nx - 1) + i]) continue; }
        double nn[3]; if (!ter_at(T, x, z, y, n ? n : nn)) continue; if (id) *id = T->id; return 1; }
    return 0;
}
static int terContact(const double *x, double r, double *n, double *dep, const char **id) {   /* 반지름 r 인 점이 땅에 묻힌 깊이 (법선 방향) · 2 단위보다 깊으면 (땅 밑 동굴 등) 없음 */
    static int off = -1; if (off < 0) off = getenv("JDH_NOTERSOFT") != NULL; if (off) return 0;   /* JDH_NOTERSOFT=1 = 예전 (땅을 지나감) */
    double y; if (!nTERS || !terGround(x[0], x[2], &y, n, id)) return 0;
    double d = r - (x[1] - y) * n[1]; if (d <= 0 || d > r + 2) return 0; *dep = d; return 1;
}
static void terSoftPush(double *x, double *xp, double r, double mu, const char **id) {   /* 땅 밖으로 · 들어오던 법선 속도 없앰 · 미끄럼은 mu 만큼 줄임 */
    double n[3], dep; const char *tid = NULL; if (!terContact(x, r, n, &dep, &tid)) return; if (id) *id = tid;
    double v[3]; for (int a = 0; a < 3; a++) { x[a] += n[a] * dep; v[a] = x[a] - xp[a]; }
    double vn = v[0] * n[0] + v[1] * n[1] + v[2] * n[2], f = fmin(1, fmax(0, mu));
    for (int a = 0; a < 3; a++) { double vt = v[a] - n[a] * vn; xp[a] += vt * f + (vn < 0 ? n[a] * vn : 0); }
}
static void wakSub(Obj **B, int nb, double h) {
    double g = BOX_G * boxGrav;
    /* 1. 미리 움직임 */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; int gr = B[i]->m3->bgrav && b->im > 0; sbLife(b, B[i]->soft, h);
        for (int p = 0; p < b->np; p++) { double *x = &b->x[p * 3], *v = &b->v[p * 3]; if (b->gone[p]) { memcpy(&b->xp[p * 3], x, sizeof(double) * 3); continue; } if (gr) v[1] -= g * h; for (int a = 0; a < 3; a++) { b->xp[p * 3 + a] = x[a]; if (b->im > 0) x[a] += v[a] * h; } }
    }
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k];
        for (int p = 0; p < M->np; p++) { if (M->pin[p]) continue; double *x = &M->x[p * 3], *v = &M->v[p * 3]; v[1] -= g * h; for (int a = 0; a < 3; a++) { M->xp[p * 3 + a] = x[a]; x[a] += v[a] * h; } }
    }
    for (int i = 0; i < nb; i++) { SB *b = sbOf(B[i]); if (b && B[i]->soft->el < 1 && b->im > 0 && !ARCADE) sbCellVol(b, B[i]->soft); }   /* 1b. 소성 몸 칸 부피 (접촉보다 먼저) */
    /* 2. 모양 맞추기 (돌림 + 부피를 지키는 늘임을 섞음 · 강성 → 원래 모양으로 가는 빠르기 (2단계와 같은 진동수)) */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; Soft *s = B[i]->soft;
        if (b->split) {   /* 조각마다 모양 맞추기 */
            int K = b->ncomp; double *A = jb_calloc(sizeof(double) * 9 * K), f = 0.8 + 7.2 * s->k, om = 2 * M_PI * f, al = om * h * om * h, beta = 0.45 * (1 - s->k); if (al > 1) al = 1; if (b->im <= 0) al = 1;
            memset(b->kc, 0, sizeof(double) * 3 * K);
            for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) b->kc[b->comp[p] * 3 + a] += b->x[p * 3 + a] / b->kn[b->comp[p]];
            for (int p = 0; p < b->np; p++) { int c = b->comp[p]; for (int a = 0; a < 3; a++) { double d = b->x[p * 3 + a] - b->kc[c * 3 + a]; for (int e = 0; e < 3; e++) A[c * 9 + a * 3 + e] += d * (b->r[p * 3 + e] - b->krc[c * 3 + e]); } }
            for (int c = 0; c < K; c++) {
                double *R = &b->kR[c * 9], *G = &b->kG[c * 9], T[9];
                if (b->kn[c] < 2) { static const double I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; memcpy(R, I, sizeof I); memcpy(G, I, sizeof I); continue; }
                polarQ(&A[c * 9], &b->kq[c * 4]); q2m(&b->kq[c * 4], R); memcpy(G, R, sizeof T);
                if (beta > 0 && b->kn[c] >= 4) {
                    const double *AI = &b->kAI[c * 9];
                    for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) T[a * 3 + e] = A[c * 9 + a * 3] * AI[e] + A[c * 9 + a * 3 + 1] * AI[3 + e] + A[c * 9 + a * 3 + 2] * AI[6 + e];
                    double dt = det3(T); if (dt > 1e-6) { double k = 1 / cbrt(dt); for (int q = 0; q < 9; q++) G[q] = beta * T[q] * k + (1 - beta) * R[q]; }
                }
            }
            for (int p = 0; p < b->np; p++) { int c = b->comp[p]; double rl[3], gp[3]; for (int a = 0; a < 3; a++) rl[a] = b->r[p * 3 + a] - b->krc[c * 3 + a]; mvR(&b->kG[c * 9], rl, gp); for (int a = 0; a < 3; a++) b->x[p * 3 + a] += (b->kc[c * 3 + a] + gp[a] - b->x[p * 3 + a]) * al; }
            {   /* 오브젝트 틀 = 가장 큰 조각 (그 조각이 원래 자리에 있을 때의 몸 가운데) */
                int g = b->big; double d[3]; memcpy(b->R, &b->kR[g * 9], sizeof b->R); memcpy(b->G, &b->kG[g * 9], sizeof b->G); mvR(b->R, &b->krc[g * 3], d);
                for (int a = 0; a < 3; a++) b->c[a] = b->kc[g * 3 + a] - d[a]; m2q(b->R, b->q);
            }
            b->om = om; free(A); continue;
        }
        double c[3] = {0, 0, 0}; for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) c[a] += b->x[p * 3 + a] / b->np;
        double A[9] = {0}; for (int p = 0; p < b->np; p++) { double *r = &b->r[p * 3]; for (int a = 0; a < 3; a++) { double d = b->x[p * 3 + a] - c[a]; for (int e = 0; e < 3; e++) A[a * 3 + e] += d * r[e]; } }
        polarQ(A, b->q); q2m(b->q, b->R); memcpy(b->c, c, sizeof c);
        double T[9], G[9], beta = 0.45 * (1 - s->k); memcpy(G, b->R, sizeof G);
        if (beta > 0) {
            for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) T[a * 3 + e] = A[a * 3] * b->AqqI[e] + A[a * 3 + 1] * b->AqqI[3 + e] + A[a * 3 + 2] * b->AqqI[6 + e];
            double dt = det3(T); if (dt > 1e-6) { double k = 1 / cbrt(dt); for (int q = 0; q < 9; q++) G[q] = beta * T[q] * k + (1 - beta) * b->R[q]; }
        }
        double f = 0.8 + 7.2 * s->k, om = 2 * M_PI * f, al = om * h * om * h; if (al > 1) al = 1;
        if (b->im <= 0) al = 1;
        for (int p = 0; p < b->np; p++) { double gp[3]; mvR(G, &b->r[p * 3], gp); for (int a = 0; a < 3; a++) b->x[p * 3 + a] += (c[a] + gp[a] - b->x[p * 3 + a]) * al; }
        memcpy(b->G, G, sizeof G); b->om = om;
    }
    /* 3. 고무막 길이 묶음 (XPBD) */
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k]; double at = M->alpha / (h * h);
        for (int q = 0; q < M->nc; q++) {
            if (!M->ok[q]) continue;
            int i = M->cs[q][0], j = M->cs[q][1]; double wi = M->pin[i] ? 0 : M->im, wj = M->pin[j] ? 0 : M->im, w = wi + wj; if (w <= 0) continue;
            double *a = &M->x[i * 3], *b = &M->x[j * 3], d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L = sqrt(dot3g(d, d)); if (L < 1e-12) continue;
            if (M->inv) continue;   /* 불변 강체 = 모든 마디 고정 */
            if (M->rup && !ARCADE && L > M->lim * M->cl[q] / 0.985) { M->ok[q] = 0; M->torn++; M->tdirty = 1; continue; }   /* 장력 한계 (원래 길이의 배) 를 넘으면 끊어짐 */
            double dl = -(L - M->cl[q]) / (w + at) / L;
            if (M->rup && !ARCADE && L > M->cl[q]) {   /* Force = 이 걸음에 연결부가 당긴 힘 (XPBD λ / h² · 질량과 함께 커짐) — 물체 한계 (setSelfResist) · 양 끝 취약점 (setVunerable) 을 넘으면 끊어짐 */
                double F = (L - M->cl[q]) / (w + at) / (h * h), lv = M->selfRes; if (M->vul[i] > 0 && (lv <= 0 || M->vul[i] < lv)) lv = M->vul[i]; if (M->vul[j] > 0 && (lv <= 0 || M->vul[j] < lv)) lv = M->vul[j];
                if (lv > 0 && F > lv) { M->ok[q] = 0; M->torn++; M->tdirty = 1; continue; }
            } for (int e = 0; e < 3; e++) { a[e] -= d[e] * dl * wi; b[e] += d[e] * dl * wj; }
        }
    }
    /* 4. 부딪힘 (먼저 감싸는 공끼리 멀면 건너뜀) */
    bcFill(B, nb);
    static int *near; static int capNear; if (nb > capNear) { capNear = nb * 2; near = jb_realloc(near, sizeof(int) * capNear); }
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; Obj *oi = B[i];
        Soft *si = oi->soft; double bc[3] = {0, 0, 0}, bvc[3] = {0, 0, 0}; int nlive = 0; for (int p = 0; p < b->np; p++) if (!sbNC(b, si, p)) { nlive++; for (int a = 0; a < 3; a++) { bc[a] += b->x[p * 3 + a]; bvc[a] += b->v[p * 3 + a]; } }
        if (!nlive) continue; for (int a = 0; a < 3; a++) { bc[a] /= nlive; bvc[a] /= nlive; }
        b->nl = oi->soft->n; memcpy(b->nla, oi->soft->na, sizeof b->nla); b->hn[0] = b->hn[1] = b->hn[2] = 0; if (!oi->soft->ball) for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) b->hn[a] = fmax(b->hn[a], fabs(b->r[p * 3 + a]));
        if (oi->soft->ball) b->nl = 0;
        double br = b->rad * 1.8 + b->pr; int nn = 0;
        if (b->split) { double r2 = 0; for (int p = 0; p < b->np; p++) { if (sbNC(b, si, p)) continue; double d[3] = {b->x[p * 3] - bc[0], b->x[p * 3 + 1] - bc[1], b->x[p * 3 + 2] - bc[2]}; r2 = fmax(r2, dot3g(d, d)); } br = sqrt(r2) + 2 * b->pr; }   /* 조각이 흩어지면 감싸는 공도 커짐 */
        for (int j = 0; j < nb; j++) { BCache *k = &BCC[j]; if (j == i || k->skip) continue; double d[3] = {k->c[0] - bc[0], k->c[1] - bc[1], k->c[2] - bc[2]}, rr = br + k->rad; if (dot3g(d, d) < rr * rr) near[nn++] = j; }
        int nm = 0; for (int k = 0; k < nMBS; k++) { Memb *M = MBS[k]; if (bc[0] + br < M->x0 - M->dx || bc[0] - br > M->x0 + M->w + M->dx || bc[2] + br < M->z0 - M->dz || bc[2] - br > M->z0 + M->d + M->dz || bc[1] - br > M->y0 + 0.5 * fmax(M->w, M->d)) continue; nm++; }
        for (int q = 0; q < nn; q++) {   /* 틈이 넓은 상자: 단단한 몸을 몸 틀의 상자 겉과 */
            BCache *k = &BCC[near[q]]; if (!k->ball) continue; double rin = k->rad, mv[3];   /* 공만 (큰 바닥 상자를 공으로 치면 말랑한 몸이 퍼지지 못함) */
            sbVisc(b, k->c, k->im, k->o->m3->bvel, h);   /* 박혔으면 점성으로 함께 움직임 */
            if (!sbEmbOk(b, rin)) continue;
            double ib = k->im, fr = 0; if (!sbEmb(b, k->c, rin, ib, mv, &fr, k->o->m3->bvel, h)) continue;
            if (ib > 0) {   /* 자리만 옮기고 속도는 다가오던 만큼만 없앰 (mv / h 를 속도로 주면 박힌 공이 아주 빠르게 튕겨 나감) */
                double L = sqrt(dot3g(mv, mv)), *bv = k->o->m3->bvel;
                if (L > 1e-12) { double m[3] = {mv[0] / L, mv[1] / L, mv[2] / L}, ap = -((bv[0] - bvc[0]) * m[0] + (bv[1] - bvc[1]) * m[1] + (bv[2] - bvc[2]) * m[2]); if (ap > 0) for (int a = 0; a < 3; a++) bv[a] += m[a] * ap * fr; }
                for (int a = 0; a < 3; a++) k->c[a] += mv[a]; bodyMove(k->o, mv);
            }
            b->hit = 1; b->hitId = k->o->id; k->o->m3->bcolN = boxN; k->o->m3->bcolWith = oi->id;
            { double p[3]; for (int a = 0; a < 3; a++) p[a] = (k->c[a] + bc[a]) / 2; hitPair3(oi, k->o, p); }
        }
        for (int j = 0; j < nb; j++) {   /* 틈이 넓은 상자: 다른 말랑한 몸의 겉 입자를 몸 틀의 상자 겉과 */
            SB *e = sbOf(B[j]); if (!e || j == i || !sbEmbOk(b, e->split ? e->pr : e->rad)) continue;   /* 틈이 들어오는 몸 전체보다 넓을 때만 (입자 하나는 이웃에 묶여 있어 틈으로 못 빠짐) */
            { double dd[3] = {bc[0] - e->c[0], bc[1] - e->c[1], bc[2] - e->c[2]}, R2 = br + (e->split ? 1e30 : e->rad * 1.6 + e->pr); if (dot3g(dd, dd) > R2 * R2) continue; }
            for (int q = 0; q < e->np; q++) { if (!e->surf[q] || sbNC(e, B[j]->soft, q)) continue; double mv[3], *y = &e->x[q * 3], *yp = &e->xp[q * 3], yv[3]; for (int a = 0; a < 3; a++) yv[a] = (y[a] - yp[a]) / h; if (sbEmb(b, y, e->pr, e->im, mv, NULL, yv, h)) { for (int a = 0; a < 3; a++) y[a] += mv[a]; sbCapV(y, yp, mv, yv, bvc, h); b->hit = e->hit = 1; b->hitId = B[j]->id; e->hitId = oi->id; hitPair3(oi, B[j], y); } }
        }
        /* 다른 말랑한 몸의 겉 입자는 칸 해시로 (전에는 내 겉 입자 × 그 몸의 겉 입자 전부 = 새총 판자 · 점토에서 초에 수천만 번) — 칸 = 닿는 거리 × 1.5 (이 걸음 안에 조금 움직여도 이웃 27 칸 안) */
        static struct { int *head, *nxt, *cc, T, capN, capC, on; double cs, lo[3], hi[3]; } HJ[64]; int nhj = nb < 64 ? nb : 64;
        for (int j = i + 1; j < nhj; j++) {
            HJ[j].on = 0; SB *e = sbOf(B[j]); if (!e) continue; double rr = b->pr + e->pr, rad = e->split ? 1e30 : e->rad * 1.6 + rr;
            { double dd[3] = {bc[0] - e->c[0], bc[1] - e->c[1], bc[2] - e->c[2]}, R2 = br + rad; if (dot3g(dd, dd) > R2 * R2) continue; }
            int T = 64; while (T < e->np * 2) T <<= 1;
            if (T > HJ[j].T) { HJ[j].T = T; HJ[j].head = jb_realloc(HJ[j].head, sizeof(int) * T); } else T = HJ[j].T;
            if (e->np > HJ[j].capN) { HJ[j].capN = e->np; HJ[j].nxt = jb_realloc(HJ[j].nxt, sizeof(int) * e->np); }
            if (e->np > HJ[j].capC) { HJ[j].capC = e->np; HJ[j].cc = jb_realloc(HJ[j].cc, sizeof(int) * 3 * e->np); }
            double cs = rr * 1.5, lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}; int *hd = HJ[j].head, *nx = HJ[j].nxt, *cc = HJ[j].cc, cnt = 0; for (int q = 0; q < T; q++) hd[q] = -1;
            for (int q = e->np - 1; q >= 0; q--) {
                if (!e->surf[q] || sbNC(e, B[j]->soft, q)) continue; const double *y = &e->x[q * 3]; int *c = &cc[q * 3]; cnt++;
                for (int a = 0; a < 3; a++) { c[a] = (int)floor(y[a] / cs); if (y[a] < lo[a]) lo[a] = y[a]; if (y[a] > hi[a]) hi[a] = y[a]; }
                unsigned hk = ((unsigned)(c[0] * 73856093) ^ (unsigned)(c[1] * 19349663) ^ (unsigned)(c[2] * 83492791)) & (T - 1); nx[q] = hd[hk]; hd[hk] = q;
            }
            if (!cnt) continue;
            for (int a = 0; a < 3; a++) { HJ[j].lo[a] = lo[a] - cs; HJ[j].hi[a] = hi[a] + cs; }   /* 이 상자 밖의 입자는 볼 것 없음 */
            HJ[j].cs = cs; HJ[j].on = 1;
        }
        for (int p = 0; p < b->np; p++) {
            if (sbNC(b, si, p)) continue; double *x = &b->x[p * 3], *xp = &b->xp[p * 3];
            for (int q = 0; q < nn; q++) {   /* 단단한 몸은 안쪽 입자와도 (겉만 보면 빠른 공이 겉을 지나 안으로 들어와 그대로 뚫고 나감) */
                BCache *k = &BCC[near[q]]; Obj *oj = k->o;
                double n[3], dep; if (!pbHitC(k, x, b->pr, n, &dep)) continue;
                double mu = sqrt(b->mu * (oj->m3->bfricSet ? oj->m3->bfric : 0.5));
                double ipp = b->im, ap = 0; for (int a = 0; a < 3; a++) ap -= (bvc[a] - oj->m3->bvel[a]) * n[a];   /* 덩어리 전체 (평균 속도) 가 다가오는 빠르기 */
                double vcap = -1; if (b->lk[p] && n[1] < -0.5 && ap < 1.0) {   /* 위에 얹힌 몸을 천천히 받칠 때만 */ ipp = b->im / (b->split ? b->kn[b->comp[p]] : b->np); vcap = (ap > 0 ? ap : 0) + 2 * BOX_G * boxGrav * h; }   /* 압축 한계에 닿은 마디는 그 조각 전체가 단단한 덩어리로 받침 (무거운 것도 밀어냄) — 몸 속도는 덩어리가 다가오던 만큼 + 중력 두 걸음까지만 (안 그러면 운동량이 생겨 맞은 몸이 튕겨 나감) */
                pbPush(x, xp, ipp, k, n, dep, h, mu, vcap); b->hit = 1; b->hitId = oj->id; for (int a = 0; a < 3; a++) b->rn[a] += n[a]; b->rc++; b->rIdNow = oj->id; b->re = fmax(oi->m3->be, oj->m3->be); oj->m3->bcolN = boxN; oj->m3->bcolWith = oi->id; hitPair3(oi, oj, x);
            }
            if (nTERS) { const char *tid = NULL; terSoftPush(x, xp, b->pr, sqrt(b->mu * 0.5), &tid); if (tid) { b->hit = 1; b->hitId = tid; } }   /* Terra 땅 */
            if (!b->surf[p]) continue;
            for (int k = 0; nm && k < nMBS; k++) {
                Memb *M = MBS[k]; int i0, i1, j0, j1; double rr = b->pr + M->pr; mbRange(M, x, rr, &i0, &i1, &j0, &j1);
                for (int jj = j0; jj <= j1; jj++) for (int ii = i0; ii <= i1; ii++) { int q = ii + jj * (M->nx + 1); if (ppHit(x, b->im, &M->x[q * 3], M->pin[q] ? 0 : M->im, rr)) { b->hit = 1; b->hitId = M->id; hitAdd(oi, boxN, M->id, x[0], x[1], x[2]); } }
            }
            for (int j = i + 1; j < nb; j++) {
                SB *e = sbOf(B[j]); if (!e) continue; double rr = b->pr + e->pr, rad = e->split ? 1e30 : e->rad * 1.6 + rr;
                { double dd[3] = {bc[0] - e->c[0], bc[1] - e->c[1], bc[2] - e->c[2]}, R2 = br + rad; if (dot3g(dd, dd) > R2 * R2) continue; }
                double dc[3] = {x[0] - e->c[0], x[1] - e->c[1], x[2] - e->c[2]}; if (dot3g(dc, dc) > rad * rad) continue;
                if (j < nhj) {   /* 칸 해시 (q 순서는 전과 같게 · 같은 칸이 해시로 겹치면 한 번만) */
                    if (!HJ[j].on || x[0] < HJ[j].lo[0] || x[0] > HJ[j].hi[0] || x[1] < HJ[j].lo[1] || x[1] > HJ[j].hi[1] || x[2] < HJ[j].lo[2] || x[2] > HJ[j].hi[2]) continue;
                    double cs = HJ[j].cs; int T = HJ[j].T, *hd = HJ[j].head, *nx = HJ[j].nxt, *cc = HJ[j].cc, c0 = (int)floor(x[0] / cs), c1 = (int)floor(x[1] / cs), c2 = (int)floor(x[2] / cs);
                    for (int dz = -1; dz <= 1; dz++) for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                        int X = c0 + dx, Y = c1 + dy, Z = c2 + dz; unsigned hk = ((unsigned)(X * 73856093) ^ (unsigned)(Y * 19349663) ^ (unsigned)(Z * 83492791)) & (T - 1);
                        for (int q = hd[hk]; q >= 0; q = nx[q]) if (cc[q * 3] == X && cc[q * 3 + 1] == Y && cc[q * 3 + 2] == Z && ppHitX(x, xp, b->im, &e->x[q * 3], &e->xp[q * 3], e->im, rr, h)) { b->hit = e->hit = 1; b->hitId = B[j]->id; e->hitId = oi->id; }   /* 해시가 겹친 다른 칸은 건너뜀 (한 입자는 한 칸에만) */
                    }
                    continue;
                }
                for (int q = 0; q < e->np; q++) if (e->surf[q] && !sbNC(e, B[j]->soft, q) && ppHitX(x, xp, b->im, &e->x[q * 3], &e->xp[q * 3], e->im, rr, h)) { b->hit = e->hit = 1; b->hitId = B[j]->id; e->hitId = oi->id; }
            }
        }
        if (b->split && b->ncomp > 1) {   /* 같은 몸의 다른 조각끼리 (겉 입자 · 칸 = 입자 지름 해시) */
            static int *head, *nxt, capH, capN; int T = 1; while (T < b->np * 2) T <<= 1;
            if (T > capH) { capH = T; head = jb_realloc(head, sizeof(int) * T); } if (b->np > capN) { capN = b->np; nxt = jb_realloc(nxt, sizeof(int) * capN); }
            for (int q = 0; q < T; q++) head[q] = -1;
            double rs = 1e30; for (int q = 0; q < b->nc; q++) { double L2 = dot3g(&b->cl[q * 3], &b->cl[q * 3]); if (L2 < rs) rs = L2; }
            double rr = fmin(2 * b->pr, 0.9 * sqrt(rs)), cs = rr;   /* 쉴 때 이웃 간격보다 조금 작게 (입자 지름이 간격보다 커서 처음부터 겹침) */
            #define HK(X, Y, Z) ((unsigned)((X) * 73856093) ^ (unsigned)((Y) * 19349663) ^ (unsigned)((Z) * 83492791))
            for (int p = 0; p < b->np; p++) { if (!b->surf[p] || sbNC(b, si, p)) continue; int c[3]; for (int a = 0; a < 3; a++) c[a] = (int)floor(b->x[p * 3 + a] / cs); unsigned hk = HK(c[0], c[1], c[2]) & (T - 1); nxt[p] = head[hk]; head[hk] = p; }
            for (int p = 0; p < b->np; p++) {
                if (!b->surf[p] || sbNC(b, si, p)) continue; int c[3]; for (int a = 0; a < 3; a++) c[a] = (int)floor(b->x[p * 3 + a] / cs);
                for (int dz = -1; dz <= 1; dz++) for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++)
                    for (int q = head[HK(c[0] + dx, c[1] + dy, c[2] + dz) & (T - 1)]; q >= 0; q = nxt[q])
                        if (q > p && b->comp[q] != b->comp[p]) ppHitX(&b->x[p * 3], &b->xp[p * 3], b->im, &b->x[q * 3], &b->xp[q * 3], b->im, rr, h);
            }
            #undef HK
        }
    }
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k];
        for (int j = 0; j < nb; j++) {
            BCache *kc = &BCC[j]; if (kc->skip) continue; Obj *oj = kc->o; M3 *m = oj->m3;
            double *c = kc->c, rb = kc->rad + M->pr;
            if (c[1] - rb > M->y0 + 0.5 * fmax(M->w, M->d) || c[1] + rb < M->y0 - 2 * fmax(M->w, M->d)) continue;
            if (c[0] + rb < M->x0 - M->dx || c[0] - rb > M->x0 + M->w + M->dx || c[2] + rb < M->z0 - M->dz || c[2] - rb > M->z0 + M->d + M->dz) continue;
            int i0, i1, j0, j1; mbRange(M, c, rb, &i0, &i1, &j0, &j1);
            for (int jj = j0; jj <= j1; jj++) for (int ii = i0; ii <= i1; ii++) {
                int q = ii + jj * (M->nx + 1); double n[3], dep; if (!pbHitC(kc, &M->x[q * 3], M->pr, n, &dep)) continue;
                pbPush(&M->x[q * 3], &M->xp[q * 3], M->pin[q] ? 0 : M->im, kc, n, dep, h, 0, -1); m->bcolN = boxN; m->bcolWith = M->id; hitAdd(oj, boxN, M->id, M->x[q * 3], M->x[q * 3 + 1], M->x[q * 3 + 2]);
            }
        }
    }
    /* 4b. 이웃 묶음 — 부딪힘 뒤에 풂 (앞에서 풀면 바닥이 밀어 올린 마디를 다음 걸음에 이웃이 한꺼번에 되밀어 계속 통통 뜀) */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; Soft *s = B[i]->soft; double om = b->om, *G = b->G;
        if (s->cmin > 0) for (int p = 0; p < b->np; p++) if (b->lk[p]) b->lk[p]--;
        if (b->im > 0) {   /* 이웃 묶음 (XPBD · 강성 = 마디 질량 × ω² × 24) — 목표 틀(G)로 돌린 원래 벡터로 당김 (길이만 지키면 안으로 뒤집힌 움푹이가 그대로 남음 = setSquashable) */
            double at = b->im / (om * om * 24) / (h * h), w = 2 * b->im, k = b->im / (w + at), av = b->im / (om * om * 4) / (h * h), kv = b->im / (w + av);
            double zc = 0.4 + 0.6 * s->damp, kd = 0.5 * (1 - exp(-2 * zc * om * sqrt(24) * h));   /* 묶음 진동수 (ω√24) 의 감쇠비 · 감쇠 0 이어도 0.4 (아니면 바닥에서 멈추지 않고 계속 통통 뜀) */
            for (int q = 0; q < b->nc; q++) {
                if (!b->ok[q]) continue;
                double *u = &b->x[b->cs[q][0] * 3], *v = &b->x[b->cs[q][1] * 3], *r0 = &b->cl[q * 3];
                if (b->split) G = &b->kG[b->comp[b->cs[q][0]] * 9];
                double d[3] = {v[0] - u[0], v[1] - u[1], v[2] - u[2]}, L2 = dot3g(d, d), L = -1;   /* 세 묶음이 같은 d · 길이를 씀 (밀어 옮기면 다시 셈) — sqrt 한 번 */
                if (s->rup && !s->inv && !ARCADE) {   /* 장력 한계 (늘어난 배) · Force 한계 (setSelfResist · 양 끝 setVunerable) 를 넘으면 그 연결부가 끊어짐 */
                    double R2 = b->cll[q] * b->cll[q];
                    if (L2 > s->lim * s->lim * R2) { b->ok[q] = 0; b->cdirty = 1; continue; }
                    L = sqrt(L2); double ex = L - b->cll[q];
                    if (ex > 0) {
                        double F = ex * k / b->im / (h * h), lv = s->selfRes; int ia = b->cs[q][0], ib = b->cs[q][1];   /* 마디 질량 (1/im) × 옮긴 거리 / h² */
                        if (s->vul) { if (s->vul[ia] > 0 && (lv <= 0 || s->vul[ia] < lv)) lv = s->vul[ia]; if (s->vul[ib] > 0 && (lv <= 0 || s->vul[ib] < lv)) lv = s->vul[ib]; }
                        if (lv > 0 && F > lv) { b->ok[q] = 0; b->cdirty = 1; continue; }
                    }
                }
                if (s->cmin > 0) {   /* 압축 한계 (밀도) — 원래 길이의 cmin 배보다 짧아지지 않음 (더 누르면 그대로 밀어냄) */
                    if (L < 0) L = sqrt(L2); double Lm = s->cmin * b->cll[q];
                    if (L < Lm * 1.02 && L > 1e-12) { b->lk[b->cs[q][0]] = b->lk[b->cs[q][1]] = 2; if (L < Lm) { double c = (Lm - L) / L / 2; for (int e = 0; e < 3; e++) { u[e] -= d[e] * c; v[e] += d[e] * c; } for (int e = 0; e < 3; e++) d[e] = v[e] - u[e]; L = sqrt(dot3g(d, d)); } }
                }
                {   /* 길이 묶음 — 닿은 곳의 무게를 이웃으로 펴 줌 · 묶음 방향 상대 속도도 감쇠 (단단한 묶음이라 감쇠가 없으면 슈퍼볼처럼 튐) */
                    if (L < 0) L = sqrt(L2); if (L < 1e-12) continue;
                    double *up = &b->xp[b->cs[q][0] * 3], *vp = &b->xp[b->cs[q][1] * 3], rv = 0;
                    for (int e = 0; e < 3; e++) rv += (v[e] - vp[e] - u[e] + up[e]) * d[e];
                    double dl = -(L - b->cll[q]) / L * k - rv / (L * L) * kd; for (int e = 0; e < 3; e++) { u[e] -= d[e] * dl; v[e] += d[e] * dl; }
                }
                if (s->squash) continue;   /* setSquashable — 길이만: 안으로 뒤집힌 움푹이도 길이가 같아 그대로 남음 (피구공) */
                double ge[3]; mvR(G, r0, ge);   /* 방향 묶음 (약하게) — 목표 틀(G)로 돌린 원래 벡터 쪽으로: 뒤집힌 움푹이를 다시 폄 */
                for (int e = 0; e < 3; e++) { double C = (v[e] - u[e] - ge[e]) * kv; u[e] += C; v[e] -= C; }
            }
        }
        if (b->cdirty) {   /* 연결부가 반 넘게 끊긴 마디는 통째 떨어져 나감 (부스러기) — 아니면 남은 연결부가 모양 맞추기로 끌려가 맞은 구멍이 도로 닫힘 */
            int *tot = jb_calloc(sizeof(int) * 2 * b->np), *liv = tot + b->np;
            for (int q = 0; q < b->nc; q++) for (int e = 0; e < 2; e++) { tot[b->cs[q][e]]++; if (b->ok[q]) liv[b->cs[q][e]]++; }
            for (int q = 0; q < b->nc; q++) if (b->ok[q]) { int ia = b->cs[q][0], ib = b->cs[q][1]; if (liv[ia] * 2 < tot[ia] || liv[ib] * 2 < tot[ib]) b->ok[q] = 0; }
            free(tot); sbComps(b, s);   /* 조각을 다시 셈 */
        }
    }
    /* 5. 속도 = 움직인 만큼 · 감쇠 (소프트바디는 통째 움직임 (평행 + 돌림) 쪽으로 · 감쇠 → 2단계와 같은 비율) */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; Soft *s = B[i]->soft;
        if (b->split) {   /* 조각마다 통째 움직임 쪽으로 감쇠 */
            int K = b->ncomp; double *VC = jb_calloc(sizeof(double) * 3 * K), *CC = jb_calloc(sizeof(double) * 3 * K), *LL = jb_calloc(sizeof(double) * 3 * K), *II = jb_calloc(sizeof(double) * 9 * K), vt[3] = {0, 0, 0};
            for (int p = 0; p < b->np; p++) { int c = b->comp[p]; for (int a = 0; a < 3; a++) { b->v[p * 3 + a] = (b->x[p * 3 + a] - b->xp[p * 3 + a]) / h; VC[c * 3 + a] += b->v[p * 3 + a] / b->kn[c]; CC[c * 3 + a] += b->x[p * 3 + a] / b->kn[c]; } }
            for (int p = 0; p < b->np; p++) {
                int c = b->comp[p]; double r[3] = {b->x[p * 3] - CC[c * 3], b->x[p * 3 + 1] - CC[c * 3 + 1], b->x[p * 3 + 2] - CC[c * 3 + 2]}, *v = &b->v[p * 3], *L = &LL[c * 3], *I = &II[c * 9];
                L[0] += r[1] * v[2] - r[2] * v[1]; L[1] += r[2] * v[0] - r[0] * v[2]; L[2] += r[0] * v[1] - r[1] * v[0];
                double r2 = dot3g(r, r); for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) I[a * 3 + e] += (a == e ? r2 : 0) - r[a] * r[e];
            }
            double f = 0.8 + 7.2 * s->k, z = 0.04 + 0.96 * s->damp, keep = exp(-2 * z * 2 * M_PI * f * h);
            for (int c = 0; c < K; c++) { double Ii[9], w[3] = {0, 0, 0}; if (b->kn[c] >= 3 && inv3(&II[c * 9], Ii)) mvR(Ii, &LL[c * 3], w); memcpy(&LL[c * 3], w, sizeof w); }
            for (int p = 0; p < b->np; p++) {
                int c = b->comp[p]; double *w = &LL[c * 3], r[3] = {b->x[p * 3] - CC[c * 3], b->x[p * 3 + 1] - CC[c * 3 + 1], b->x[p * 3 + 2] - CC[c * 3 + 2]};
                double vr[3] = {VC[c * 3] + w[1] * r[2] - w[2] * r[1], VC[c * 3 + 1] + w[2] * r[0] - w[0] * r[2], VC[c * 3 + 2] + w[0] * r[1] - w[1] * r[0]};
                for (int a = 0; a < 3; a++) { b->v[p * 3 + a] = vr[a] + (b->v[p * 3 + a] - vr[a]) * keep; vt[a] += b->v[p * 3 + a] / b->np; }
            }
            memcpy(b->vc, &VC[b->big * 3], sizeof b->vc); free(VC); free(CC); free(LL); free(II); continue;
        }
        double vc[3] = {0, 0, 0}, L[3] = {0, 0, 0}, I[9] = {0}, c[3] = {0, 0, 0};
        for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) { b->v[p * 3 + a] = (b->x[p * 3 + a] - b->xp[p * 3 + a]) / h; vc[a] += b->v[p * 3 + a] / b->np; c[a] += b->x[p * 3 + a] / b->np; }
        for (int p = 0; p < b->np; p++) {
            double r[3] = {b->x[p * 3] - c[0], b->x[p * 3 + 1] - c[1], b->x[p * 3 + 2] - c[2]}, *v = &b->v[p * 3];
            L[0] += r[1] * v[2] - r[2] * v[1]; L[1] += r[2] * v[0] - r[0] * v[2]; L[2] += r[0] * v[1] - r[1] * v[0];
            double r2 = dot3g(r, r); for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) I[a * 3 + e] += (a == e ? r2 : 0) - r[a] * r[e];
        }
        double Ii[9], w[3] = {0, 0, 0}; if (inv3(I, Ii)) mvR(Ii, L, w);
        double f = 0.8 + 7.2 * s->k, z = 0.04 + 0.96 * s->damp, keep = exp(-2 * z * 2 * M_PI * f * h);
        for (int p = 0; p < b->np; p++) {
            double r[3] = {b->x[p * 3] - c[0], b->x[p * 3 + 1] - c[1], b->x[p * 3 + 2] - c[2]}, vr[3] = {vc[0] + w[1] * r[2] - w[2] * r[1], vc[1] + w[2] * r[0] - w[0] * r[2], vc[2] + w[0] * r[1] - w[1] * r[0]};
            for (int a = 0; a < 3; a++) b->v[p * 3 + a] = vr[a] + (b->v[p * 3 + a] - vr[a]) * keep;
        }
        memcpy(b->vc, vc, sizeof vc);
    }
    for (int i = 0; i < nb; i++) { SB *b = sbOf(B[i]); if (b) sbRestit(b, B[i], h); }   /* 5b. 반발계수 */
    for (int i = 0; i < nb; i++) { SB *b = sbOf(B[i]); if (b) sbPlastic(b, B[i]->soft, h); }   /* 6. 소성 변형 (탄성 < 1) */
    for (int i = 0; i < nb; i++) { SB *b = sbOf(B[i]); if (!b || !b->split) continue; for (int p = 0; p < b->np; p++) if (b->gone[p]) { memcpy(&b->x[p * 3], &b->xp[p * 3], sizeof(double) * 3); memset(&b->v[p * 3], 0, sizeof(double) * 3); } }   /* 사라진 마디는 그 자리에 멈춤 */
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k]; double keep = exp(-1.2 * h);
        for (int p = 0; p < M->np; p++) for (int a = 0; a < 3; a++) M->v[p * 3 + a] = M->pin[p] ? 0 : (M->x[p * 3 + a] - M->xp[p * 3 + a]) / h * keep;
    }
}
/* 걸음 앞: 사용자가 옮기거나 (setModelPos) 속도를 바꾼 (setVelocity · push) 것을 입자에 옮김 · 지워진 고무막 정리 */
static void wakPre(Obj **B, int nb) {
    for (int k = nMBS - 1; k >= 0; k--) mbValid(k);
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; M3 *m = B[i]->m3; double P[3] = {B[i]->pos[0], B[i]->pos[1], m->z};
        double dp[3] = {P[0] - b->last[0], P[1] - b->last[1], P[2] - b->last[2]}, dv[3] = {m->bvel[0] - b->lastV[0], m->bvel[1] - b->lastV[1], m->bvel[2] - b->lastV[2]};
        if (dot3g(dp, dp) > 1e-18) for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) { b->x[p * 3 + a] += dp[a]; b->xp[p * 3 + a] += dp[a]; }
        if (dot3g(dv, dv) > 1e-18) for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) b->v[p * 3 + a] += dv[a];
        b->hit = 0;
    }
}
/* 걸음 뒤: 오브젝트 자리 · 돌림 · 속도 · 그리기 마디 (2단계 격자 u) · 고무막 모델 꼭짓점 */
static void wakSync(Obj **B, int nb) {
    for (int i = 0; i < nb; i++) {
        Obj *o = B[i]; SB *b = sbOf(o); if (!b) continue; M3 *m = o->m3; Soft *s = o->soft; softBox(o);
        double d[3]; mvR(b->R, b->bl, d);
        o->pos[0] = b->c[0] - d[0]; o->pos[1] = b->c[1] - d[1]; m->z = b->c[2] - d[2]; rotEul(b->R, m->rot);
        if (m->brot) memcpy(m->boff, b->bl, sizeof b->bl); else memcpy(m->boff, d, sizeof d);
        memcpy(m->bvel, b->vc, sizeof b->vc); b->last[0] = o->pos[0]; b->last[1] = o->pos[1]; b->last[2] = m->z; memcpy(b->lastV, m->bvel, sizeof b->lastV);
        if (b->hit) { m->bcolN = boxN; m->bcolWith = b->hitId; }
        double sc[3] = {o->scale[0], o->scale[1], m->sz};
        for (int p = 0; p < b->np; p++) {
            double w[3] = {b->x[p * 3] - b->c[0], b->x[p * 3 + 1] - b->c[1], b->x[p * 3 + 2] - b->c[2]}, l[3]; mvRT(b->R, w, l);
            for (int a = 0; a < 3; a++) { double k = fabs(sc[a]) > 1e-9 ? sc[a] : 1, u = (l[a] - b->r0[p * 3 + a]) / k / s->ext[a]; s->u[p * 3 + a] = (float)(b->split || s->el < 1 ? u : u > 1 ? 1 : u < -1 ? -1 : u); }   /* 조각은 멀리 날아갈 수 있어 자르지 않음 */
        }
        s->idle = 0;
    }
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k]; Obj *o = obj_get(M->id); if (!o || !o->m3) continue; Model3 *md = M->md; double r = 1e-9;
        if (M->tdirty) { M->tdirty = 0; membTris(M); }
        for (int p = 0; p < M->np; p++) { double *v = md->v[p]; v[0] = M->x[p * 3] - o->pos[0]; v[1] = M->x[p * 3 + 1] - o->pos[1]; v[2] = M->x[p * 3 + 2] - o->m3->z; r = fmax(r, dot3g(v, v)); }
        md->rad = sqrt(r);
    }
}
static void membTris(Memb *M) {   /* 끊어진 연결부에 걸친 삼각형을 뺌 (윗면 · 아랫면) */
    int nx = M->nx;
    for (int P = 0; P < 2 && P < M->md->np; P++) {
        Part3 *pt = &M->md->p[P]; int n = 0;
        for (int t = 0; t < M->n0[P]; t++) {
            int cell = t / 2, i = cell % nx, j = cell / nx, a = i + j * (nx + 1), e = a + nx + 1, c = a + 1, L[3];
            if (t % 2 == 0) { L[0] = M->li[a * 4 + 1]; L[1] = M->li[e * 4]; } else { L[0] = M->li[a * 4]; L[1] = M->li[c * 4 + 1]; }
            L[2] = M->li[a * 4 + 2]; int ok = 1;
            for (int q = 0; q < 3; q++) if (L[q] >= 0 && !M->ok[L[q]]) ok = 0;
            if (!ok) continue;
            memcpy(pt->t[n], M->t0[P][t], sizeof(int) * 3); memcpy(pt->uv[n], M->u0[P][t], sizeof(float) * 6); n++;
        }
        pt->ntri = n;
    }
}
static PhysMat *matFind(const char *in) { for (int i = 0; in && i < nPMats; i++) if (PMATS[i].id == in) return &PMATS[i]; return NULL; }
static void membMake(Node *c, const char *in, const double *p, const double *wd, double k, const char *color, const char *mat) {
    PhysMat *t = matFind(mat); int adv = t && t->adv;
    double den = adv && t->aden > 0 ? t->aden : 1 / 0.22; int lo = adv && t->aden > 0 ? 2 : 6, hi = adv && t->aden > 0 ? 64 : 40;
    int nx = (int)lround(wd[0] * den), nz = (int)lround(wd[1] * den); if (nx < lo) nx = lo; if (nz < lo) nz = lo; if (nx > hi) nx = hi; if (nz > hi) nz = hi;
    int conn = adv && t->acon ? t->acon : 8;
    Memb *M = membOf(in); int inv = M ? M->inv : 0; double sres = M ? M->selfRes : 0;
    if (M && (M->nx != nx || M->nz != nz || M->conn != conn || fabs(M->w - wd[0]) > 1e-9 || fabs(M->d - wd[1]) > 1e-9)) { for (int q = 0; q < nMBS; q++) if (MBS[q] == M) { mbFree(M); MBS[q] = MBS[--nMBS]; break; } M = NULL; }
    Model3 *md = M ? M->md : m3_grid(nx, nz, wd[0] / nx, wd[1] / nz);
    double one[3] = {1, 1, 1}; modelPut(in, md, p, one, color, c);
    if (!M) {
        M = jb_calloc(sizeof(Memb)); M->id = in; M->md = md; M->nx = nx; M->nz = nz; M->np = (nx + 1) * (nz + 1); M->w = wd[0]; M->d = wd[1]; M->conn = conn;
        M->x = jb_alloc(sizeof(double) * 3 * M->np); M->xp = jb_alloc(sizeof(double) * 3 * M->np); M->v = jb_calloc(sizeof(double) * 3 * M->np); M->pin = jb_calloc(M->np);
        int cap = 4 * M->np; M->cs = jb_alloc(sizeof(int) * 2 * cap); M->cl = jb_alloc(sizeof(double) * cap); M->li = jb_alloc(sizeof(int) * 4 * M->np); M->vul = jb_calloc(sizeof(double) * M->np);
        for (int q = 0; q < 4 * M->np; q++) M->li[q] = -1;
        double dx = wd[0] / nx, dz = wd[1] / nz, dg = sqrt(dx * dx + dz * dz), pre = 0.985;   /* 조금 짧게 = 팽팽하게 당겨 둠 */
        for (int j = 0; j <= nz; j++) for (int i = 0; i <= nx; i++) {   /* 연결부 수: 4 = 가로 · 세로 · 6 = + 대각선 하나 · 8 = + 대각선 둘 (기본) */
            int a = i + j * (nx + 1);
            if (i < nx) { M->li[a * 4] = M->nc; M->cs[M->nc][0] = a; M->cs[M->nc][1] = a + 1; M->cl[M->nc++] = dx * pre; }
            if (j < nz) { M->li[a * 4 + 1] = M->nc; M->cs[M->nc][0] = a; M->cs[M->nc][1] = a + nx + 1; M->cl[M->nc++] = dz * pre; }
            if (i < nx && j < nz && conn >= 6) { M->li[a * 4 + 2] = M->nc; M->cs[M->nc][0] = a; M->cs[M->nc][1] = a + nx + 2; M->cl[M->nc++] = dg * pre; }
            if (i < nx && j < nz && conn >= 8) { M->li[a * 4 + 3] = M->nc; M->cs[M->nc][0] = a + 1; M->cs[M->nc][1] = a + nx + 1; M->cl[M->nc++] = dg * pre; }
        }
        M->ok = jb_alloc(M->nc ? M->nc : 1);
        for (int P = 0; P < 2 && P < md->np; P++) { Part3 *pt = &md->p[P]; M->n0[P] = pt->ntri; M->t0[P] = jb_alloc(sizeof(int) * 3 * (pt->ntri + 1)); M->u0[P] = jb_alloc(sizeof(float) * 6 * (pt->ntri + 1)); memcpy(M->t0[P], pt->t, sizeof(int) * 3 * pt->ntri); memcpy(M->u0[P], pt->uv, sizeof(float) * 6 * pt->ntri); }
        MBS = jb_realloc(MBS, sizeof(Memb *) * (nMBS + 1)); MBS[nMBS++] = M; M->inv = inv; M->selfRes = sres;
    }
    memset(M->ok, 1, M->nc ? M->nc : 1); M->torn = 0; M->tdirty = 1;   /* 같은 id 로 다시 = 평평하게 · 찢어진 것도 다시 붙음 */
    M->mat = t ? t->id : NULL; M->rup = adv && t->rup; M->lim = adv ? t->alim : 0; M->k = k; memcpy(M->P, p, sizeof M->P); snprintf(M->color, sizeof M->color, "%s", color);
    M->dx = wd[0] / nx; M->dz = wd[1] / nz; M->x0 = p[0] - wd[0] / 2; M->z0 = p[2] - wd[1] / 2; M->y0 = p[1];
    M->pr = 0.6 * fmax(M->dx, M->dz); M->im = M->np / (0.25 * wd[0] * wd[1]);
    M->alpha = 8e-3 * pow(10, 1 - 2 * k);   /* 강성 0 = 아주 늘어남 · 1 = 팽팽함 */
    for (int j = 0; j <= nz; j++) for (int i = 0; i <= nx; i++) {
        int a = i + j * (nx + 1); double *x = &M->x[a * 3];
        x[0] = M->x0 + i * M->dx; x[1] = p[1]; x[2] = M->z0 + j * M->dz; memcpy(&M->xp[a * 3], x, sizeof(double) * 3); M->v[a * 3] = M->v[a * 3 + 1] = M->v[a * 3 + 2] = 0;
        M->pin[a] = M->inv || i == 0 || j == 0 || i == nx || j == nz;   /* setSelfResist 0 = 불변 강체: 모든 마디를 고정 (평평한 판 그대로) */
    }
    for (int q = 0; q < M->np; q++) { md->v[q][0] = M->x[q * 3] - p[0]; md->v[q][1] = 0; md->v[q][2] = M->x[q * 3 + 2] - p[2]; } md->bbV = NULL;
    md->rad = 0;
    if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
}
static void setMembrane(Node *c, Env *env) {
    double p[3], wd[2]; mat13(c->args.v[0], env, p); mat12(c->args.v[1], env, wd);
    if (!(wd[0] > 0 && wd[1] > 0)) RT(c->args.v[1], "크기는 0 보다 커야 합니다");
    const char *id = idArg(c, 2, env); double k = numArg(c->args.v[3], env); if (!(k >= 0 && k <= 1)) RT(c->args.v[3], "강성은 0 ~ 1 입니다");
    char color[8]; colorArg(c->args.v[4], env, color);
    const char *in = jb_in(id); Memb *M = membOf(in);
    membMake(c, in, p, wd, k, color, M ? M->mat : NULL);
}
static void membMat(Node *c, Env *env) {   /* jook.setObjMaterialAs("고무막", "머티리얼") — setAdvMate 를 고무막에 (격자를 다시 만듦) */
    const char *in = jb_in(idArg(c, 0, env)); Memb *M = membOf(in); PhysMat *t = matOf(c, env, 1);
    if (t->adv && t->acon && t->acon != 4 && t->acon != 6 && t->acon != 8) RT(c->args.v[1], "고무막의 연결부 수는 4 · 6 · 8 입니다 (머티리얼 '%s' 은(는) %d 입니다 — 18 · 26 은 말랑한 몸용)", t->id, t->acon);
    double p[3], wd[2] = {M->w, M->d}, k = M->k; char color[8]; memcpy(p, M->P, sizeof p); memcpy(color, M->color, sizeof color);
    membMake(c, in, p, wd, k, color, t->id);
}
static Memb *membOf(const char *id) { for (int q = 0; q < nMBS; q++) if (MBS[q]->id == id) return MBS[q]; return NULL; }
static void membMake(Node *c, const char *in, const double *p, const double *wd, double k, const char *color, const char *mat);
static int membSelf(Node *c, const char *in, double f) {   /* 0 = 불변 강체 (평평하게 되돌리고 모든 마디 고정 · 찢어지지 않음) */
    Memb *M = membOf(in); if (!M) return 0; int was = M->inv; M->selfRes = f; M->inv = f == 0;
    if (M->inv != was) { double p[3], wd[2] = {M->w, M->d}; char color[8]; memcpy(p, M->P, sizeof p); memcpy(color, M->color, sizeof color); membMake(c, in, p, wd, M->k, color, M->mat); }
    return 1;
}
/* 격자 점 [x, y, z] (처음 만들 때 맨 왼쪽 아래 = [0, 0, 0] · 고무막은 [x, 0, z]) → 마디 번호 */
static double *vulAt(Node *c, Node *pa, Env *env, const char *id, int make) {
    const char *in = jb_in(id); Memb *M = membOf(in); double p[3]; mat13(pa, env, p); int g[3];
    for (int a = 0; a < 3; a++) { if (p[a] != floor(p[a])) RT(pa, "격자 점은 정수입니다 (받은 값: [%g, %g, %g])", p[0], p[1], p[2]); g[a] = (int)p[a]; }
    if (M) {
        if (g[1] != 0 || g[0] < 0 || g[2] < 0 || g[0] > M->nx || g[2] > M->nz) RT(pa, "고무막 '%s' 의 격자 점은 [0 ~ %d, 0, 0 ~ %d] 입니다 (받은 값: [%d, %d, %d])", id, M->nx, M->nz, g[0], g[1], g[2]);
        return &M->vul[g[0] + g[2] * (M->nx + 1)];
    }
    Obj *o = objOf(id, c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    Soft *s = o->soft; if (!s || s->dim != 3) RT(c, "'%s' 은(는) 고무막도 말랑한 3D 몸도 아닙니다 (setMembrane · 다섯째 칸이 있는 머티리얼)", id);
    int N0 = softN(s, 0), N1 = softN(s, 1);
    for (int a = 0; a < 3; a++) if (g[a] < 0 || g[a] > s->na[a]) RT(pa, "'%s' 의 격자 점은 [0 ~ %d, 0 ~ %d, 0 ~ %d] 입니다 (받은 값: [%d, %d, %d])", id, s->na[0], s->na[1], s->na[2], g[0], g[1], g[2]);
    if (!s->vul) { if (!make) return NULL; s->vul = jb_calloc(sizeof(double) * s->nn); }
    return &s->vul[g[0] + g[1] * N0 + g[2] * N0 * N1];
}
Value wak_query(Node *e, Env *env) {   /* wak.getVunerable([x, y, z], "id") */
    char *id = strArg(e->args.v[1], env); double *v = vulAt(e, e->args.v[0], env, id, 0); free(id); return v_num(v ? *v : 0);
}
/* 누르기 (3단계): 그 자리 둘레 입자에 속도 (단위/초 = 힘 / 100 · 가운데 쪽으로 · 고무막은 아래로) */
static void wakPokeSB(Obj *o, const double *p, double f) {
    SB *b = sbOf(o); if (!b) return; double d[3] = {b->c[0] - p[0], b->c[1] - p[1], b->c[2] - p[2]}, L = sqrt(dot3g(d, d)), sg = fmax(b->rad, 0.05) * 0.6;
    if (L < 1e-9) { d[0] = d[2] = 0; d[1] = -1; L = 1; }
    for (int i = 0; i < b->np; i++) { double *x = &b->x[i * 3], e[3] = {x[0] - p[0], x[1] - p[1], x[2] - p[2]}, w = exp(-dot3g(e, e) / (sg * sg)) * f / 100; for (int a = 0; a < 3; a++) b->v[i * 3 + a] += d[a] / L * w; }
}
static int wakPokeMemb(const char *id, const double *p, double f) {
    Memb *M = membOf(id); if (!M) return 0; double sg = 3 * fmax(M->dx, M->dz);
    for (int i = 0; i < M->np; i++) { if (M->pin[i]) continue; double *x = &M->x[i * 3], e[3] = {x[0] - p[0], 0, x[2] - p[2]}; M->v[i * 3 + 1] -= exp(-dot3g(e, e) / (sg * sg)) * f / 100; }
    return 1;
}
