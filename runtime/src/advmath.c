/* advMath (0.11.1) — 고급 수학: 비대칭 행렬의 고윳값 (복소수) · 렌더리스 복소좌표계 (Use advMath call avM;)
 *
 * 1. 고윳값 (일반 실수 행렬)  cx_eig — jawbreaker 의 compEigenValues · compEigenVector 와 avM.roots 가 씀
 *    ① 하우스홀더 반사로 헤센베르크 꼴 (대각 바로 아래 한 줄 밑은 모두 0) 로 바꿈 — 고윳값은 그대로
 *    ② 복소 이동 QR: H − μI = QR → RQ + μI 를 되풀이하면 대각 아래 줄이 0 으로 줄어 고윳값이 대각에 남음
 *       (μ = 오른쪽 아래 2 × 2 의 고윳값 중 끝 성분에 가까운 쪽 · 윌킨슨 이동 · 10 번 안 줄면 엉뚱한 이동으로 흔듦)
 *    ③ 실수 행렬의 복소 고윳값은 켤레 짝 (a ± bi) 으로 나오므로 짝끼리 맞춰 정확히 켤레로 · 아주 작은 허수부는 0
 *    ④ 고유벡터: (A − λI) x = b 를 되풀이해 풀기 (역반복) — λ 가 정확할수록 한두 번에 그 방향으로 모임
 *    정렬: 실수부 작은 것부터 · 같으면 허수부 작은 것부터 · 벡터: 길이 1 · 크기가 가장 큰 성분 (같으면 앞 번호) 을 양의 실수로
 *
 * 2. 렌더리스 복소좌표계 — 화면 · 창 · GPU 없이 계산만 하는 복소평면 (서버 · --no-box · 웹에서도 똑같이)
 *    점 (이름 → 복소수) 을 놓고 사상 (z → z + w · z·w · zⁿ · 1/z · eᶻ · 뫼비우스 · 회전) 으로 옮기고 거리 · 각도를 읽음
 *    격자: 평면을 nx × ny 칸으로 나눠 칸마다 f(z) (다항식 · 거듭제곱 · 지수 · 뫼비우스 · 만델브로 · 쥘리아 · 뉴턴) 를 계산해 둠
 *    → avM.fieldAt · fieldCount 로 읽거나 avM.exportField 로 CSV — 그리기는 원할 때 따로 (렌더와 계산을 나눔) */
#include <float.h>
#include "rt.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct { double r, i; } Cx;
static Cx CX(double r, double i) { Cx z = {r, i}; return z; }
static Cx cAdd(Cx a, Cx b) { return CX(a.r + b.r, a.i + b.i); }
static Cx cSub(Cx a, Cx b) { return CX(a.r - b.r, a.i - b.i); }
static Cx cMul(Cx a, Cx b) { return CX(a.r * b.r - a.i * b.i, a.r * b.i + a.i * b.r); }
static Cx cConj(Cx a) { return CX(a.r, -a.i); }
static double cAbs(Cx a) { return hypot(a.r, a.i); }
static Cx cDivx(Cx a, Cx b) {   /* Smith */
    if (fabs(b.r) >= fabs(b.i)) { double t = b.i / b.r, d = b.r + b.i * t; return CX((a.r + a.i * t) / d, (a.i - a.r * t) / d); }
    double t = b.r / b.i, d = b.r * t + b.i; return CX((a.r * t + a.i) / d, (a.i * t - a.r) / d);
}
static Cx cSqrtx(Cx a) {   /* 주값 (실수부 ≥ 0) */
    double m = cAbs(a); if (m == 0) return CX(0, 0);
    double r = sqrt(0.5 * (m + fabs(a.r))), s = 0.5 * a.i / r;
    return a.r >= 0 ? CX(r, s) : CX(fabs(s), a.i >= 0 ? r : -r);
}
static Cx cExpx(Cx a) { double e = exp(a.r); return CX(e * cos(a.i), e * sin(a.i)); }
static Cx cLogx(Cx a) { return CX(log(cAbs(a)), atan2(a.i, a.r)); }
static Cx cPowx(Cx a, Cx b) {
    if (b.i == 0 && b.r == floor(b.r) && fabs(b.r) <= 1 << 20) {   /* 정수 거듭제곱 = 곱셈 (정확) */
        long k = (long)b.r; Cx r = CX(1, 0), x = a; unsigned long u = k < 0 ? (unsigned long)(-k) : (unsigned long)k;
        while (u) { if (u & 1) r = cMul(r, x); x = cMul(x, x); u >>= 1; }
        return k < 0 ? cDivx(CX(1, 0), r) : r;
    }
    if (a.r == 0 && a.i == 0) return CX(0, 0);
    return cExpx(cMul(b, cLogx(a)));
}
static Cx cxOf(Value v, Node *at, const char *what) {
    if (v.k == V_NUM) return CX(v.u.n, 0);
    if (v.k == V_CPX) return CX(v.u.cx[0], v.u.cx[1]);
    if (v.k == V_BIG) return CX(big_dbl(v.u.bg), 0);
    if (v.k == V_QD) return CX(q_tod(qd_of(v)), 0);
    RT(at, "%s 은(는) 숫자나 복소수 (comp) 입니다", what);
    return CX(0, 0);
}
static Cx unitDeg(double deg) {   /* e^{iθ} (도) — 90 의 배수는 정확히 (1 · i · −1 · −i) */
    double q = fmod(deg, 360); if (q < 0) q += 360;
    if (q == 0) return CX(1, 0); if (q == 90) return CX(0, 1); if (q == 180) return CX(-1, 0); if (q == 270) return CX(0, -1);
    double t = deg * M_PI / 180; return CX(cos(t), sin(t));
}
static Value cxVal(Cx z) { return v_cpx(z.r == 0 ? 0 : z.r, z.i == 0 ? 0 : z.i); }   /* -0 → 0 */

/* ───────── 1. 일반 실수 행렬의 고윳값 ───────── */
/* 복소 기븐스: [c s; −s̄ c] [a; b] = [ρ; 0] (c 는 실수) */
static void givens(Cx a, Cx b, double *c, Cx *s) {
    double aa = cAbs(a), bb = cAbs(b);
    if (bb == 0) { *c = 1; *s = CX(0, 0); return; }
    if (aa == 0) { *c = 0; *s = CX(1, 0); return; }
    double r = hypot(aa, bb); *c = aa / r;
    Cx ph = CX(a.r / aa, a.i / aa); *s = cMul(ph, CX(b.r / r, -b.i / r));
}
/* A (n × n · 행 우선) → 고윳값 w (n 개) · 고유벡터 V (n × n · k 열 = w[k] · NULL 이면 안 구함) — 0 = 됨 · -1 = 수렴 안 함 */
int cx_eig(int n, const double *A, double *wr, double *wi, double *vr, double *vi) {
    double nrm = 0; for (int i = 0; i < n * n; i++) nrm = fmax(nrm, fabs(A[i]));
    double *h = malloc(sizeof(double) * (size_t)n * n); memcpy(h, A, sizeof(double) * (size_t)n * n);
    double *u = malloc(sizeof(double) * (size_t)n);
    for (int k = 0; k + 2 < n; k++) {   /* ① 하우스홀더: k 열의 k+2 행부터 아래를 0 으로 */
        double al = 0; for (int i = k + 1; i < n; i++) al += h[i * n + k] * h[i * n + k];
        al = sqrt(al); if (al == 0) continue;
        if (h[(k + 1) * n + k] > 0) al = -al;
        double un = 0; for (int i = k + 1; i < n; i++) { u[i] = h[i * n + k]; } u[k + 1] -= al;
        for (int i = k + 1; i < n; i++) un += u[i] * u[i];
        if (un == 0) continue;
        for (int j = 0; j < n; j++) {   /* H ← (I − 2uuᵀ/uᵀu) H */
            double t = 0; for (int i = k + 1; i < n; i++) t += u[i] * h[i * n + j];
            t = 2 * t / un; for (int i = k + 1; i < n; i++) h[i * n + j] -= t * u[i];
        }
        for (int i = 0; i < n; i++) {   /* H ← H (I − 2uuᵀ/uᵀu) */
            double t = 0; for (int j = k + 1; j < n; j++) t += h[i * n + j] * u[j];
            t = 2 * t / un; for (int j = k + 1; j < n; j++) h[i * n + j] -= t * u[j];
        }
        for (int i = k + 2; i < n; i++) h[i * n + k] = 0;
    }
    Cx *H = malloc(sizeof(Cx) * (size_t)n * n); for (int i = 0; i < n * n; i++) H[i] = CX(h[i], 0);
    free(h); free(u);
    Cx *w = malloc(sizeof(Cx) * (size_t)n); double *cs = malloc(sizeof(double) * (size_t)n); Cx *sn = malloc(sizeof(Cx) * (size_t)n);
    int hi = n - 1, it = 0, total = 0, ok = 0;
    while (hi >= 0) {   /* ② 이동 QR */
        int l = hi;
        while (l > 0) {
            double s = cAbs(H[(l - 1) * n + l - 1]) + cAbs(H[l * n + l]); if (s == 0) s = nrm;
            if (cAbs(H[l * n + l - 1]) <= 1e-16 * s) { H[l * n + l - 1] = CX(0, 0); break; }
            l--;
        }
        if (l == hi) { w[hi] = H[hi * n + hi]; hi--; it = 0; continue; }
        if (++total > 100 * n + 100) { ok = -1; break; }
        Cx mu;
        if (++it % 11 == 0) mu = cAdd(H[hi * n + hi], CX(cAbs(H[hi * n + hi - 1]) * 0.75, cAbs(H[hi * n + hi - 1]) * 0.75));   /* 멈춘 듯하면 흔듦 */
        else {
            Cx a = H[(hi - 1) * n + hi - 1], b = H[(hi - 1) * n + hi], c = H[hi * n + hi - 1], d = H[hi * n + hi];
            Cx tr2 = CX((a.r + d.r) / 2, (a.i + d.i) / 2), df = CX((a.r - d.r) / 2, (a.i - d.i) / 2);
            Cx sq = cSqrtx(cAdd(cMul(df, df), cMul(b, c)));
            Cx m1 = cAdd(tr2, sq), m2 = cSub(tr2, sq);
            mu = cAbs(cSub(m1, d)) <= cAbs(cSub(m2, d)) ? m1 : m2;
        }
        for (int k = l; k <= hi; k++) H[k * n + k] = cSub(H[k * n + k], mu);
        for (int k = l; k < hi; k++) {   /* QR: 아래 줄을 기븐스로 0 으로 (행) */
            givens(H[k * n + k], H[(k + 1) * n + k], &cs[k], &sn[k]);
            double c = cs[k]; Cx s = sn[k];
            for (int j = k; j <= hi; j++) {
                Cx x = H[k * n + j], y = H[(k + 1) * n + j];
                H[k * n + j] = cAdd(CX(c * x.r, c * x.i), cMul(s, y));
                H[(k + 1) * n + j] = cAdd(cMul(CX(-s.r, s.i), x), CX(c * y.r, c * y.i));
            }
        }
        for (int k = l; k < hi; k++) {   /* RQ: 같은 회전을 오른쪽에서 (열) */
            double c = cs[k]; Cx s = sn[k]; int top = k + 2 < hi ? k + 2 : hi;
            for (int i = l; i <= top; i++) {
                Cx x = H[i * n + k], y = H[i * n + k + 1];
                H[i * n + k] = cAdd(CX(c * x.r, c * x.i), cMul(cConj(s), y));
                H[i * n + k + 1] = cAdd(cMul(CX(-s.r, -s.i), x), CX(c * y.r, c * y.i));
            }
        }
        for (int k = l; k <= hi; k++) H[k * n + k] = cAdd(H[k * n + k], mu);
    }
    free(H); free(cs); free(sn);
    if (ok) { free(w); return -1; }
    double tol = 1e-12 * (nrm > 0 ? nrm : 1);
    for (int k = 0; k < n; k++) if (fabs(w[k].i) <= tol) w[k].i = 0;
    for (int k = 0; k < n; k++) if (w[k].i > 0) {   /* ③ 켤레 짝 맞추기 */
        int b = -1; double bd = 0;
        for (int j = 0; j < n; j++) if (w[j].i < 0) { double d = cAbs(cSub(w[j], cConj(w[k]))); if (b < 0 || d < bd) { b = j; bd = d; } }
        if (b >= 0 && bd <= 1e-6 * (nrm > 0 ? nrm : 1)) { double re = (w[k].r + w[b].r) / 2, im = (w[k].i - w[b].i) / 2; w[k] = CX(re, im); w[b] = CX(re, -im); }
    }
    for (int i = 1; i < n; i++) {   /* 정렬 (안정) */
        Cx x = w[i]; int j = i;
        while (j > 0 && (w[j - 1].r > x.r + tol || (fabs(w[j - 1].r - x.r) <= tol && w[j - 1].i > x.i))) { w[j] = w[j - 1]; j--; }
        w[j] = x;
    }
    for (int k = 0; k < n; k++) { wr[k] = w[k].r; wi[k] = w[k].i; }
    if (vr) {   /* ④ 역반복 */
        Cx *M = malloc(sizeof(Cx) * (size_t)n * n), *x = malloc(sizeof(Cx) * (size_t)n), *y = malloc(sizeof(Cx) * (size_t)n); int *pv = malloc(sizeof(int) * (size_t)n);
        double tiny = 1e-14 * (nrm > 0 ? nrm : 1);
        for (int k = 0; k < n; k++) {
            for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) M[i * n + j] = CX(A[i * n + j] - (i == j ? w[k].r : 0), i == j ? -w[k].i : 0);
            for (int c = 0; c < n; c++) {   /* LU · 부분 피벗 · 0 피벗은 아주 작은 값으로 (λ 가 정확하면 일부러 특이) */
                int p = c; for (int i = c + 1; i < n; i++) if (cAbs(M[i * n + c]) > cAbs(M[p * n + c])) p = i;
                pv[c] = p;
                if (p != c) for (int j = 0; j < n; j++) { Cx t = M[c * n + j]; M[c * n + j] = M[p * n + j]; M[p * n + j] = t; }
                if (cAbs(M[c * n + c]) < tiny) M[c * n + c] = CX(tiny, 0);
                for (int i = c + 1; i < n; i++) {
                    Cx f = cDivx(M[i * n + c], M[c * n + c]); M[i * n + c] = f;
                    for (int j = c + 1; j < n; j++) M[i * n + j] = cSub(M[i * n + j], cMul(f, M[c * n + j]));
                }
            }
            for (int i = 0; i < n; i++) x[i] = CX(1, 0);
            for (int rep = 0; rep < 3; rep++) {
                for (int c = 0; c < n; c++) if (pv[c] != c) { Cx t = x[c]; x[c] = x[pv[c]]; x[pv[c]] = t; }
                for (int i = 0; i < n; i++) { Cx s = x[i]; for (int j = 0; j < i; j++) s = cSub(s, cMul(M[i * n + j], y[j])); y[i] = s; }
                for (int i = n - 1; i >= 0; i--) { Cx s = y[i]; for (int j = i + 1; j < n; j++) s = cSub(s, cMul(M[i * n + j], x[j])); x[i] = cDivx(s, M[i * n + i]); }
                double m = 0; for (int i = 0; i < n; i++) m = fmax(m, cAbs(x[i]));
                if (!(m > 0) || !isfinite(m)) { for (int i = 0; i < n; i++) x[i] = CX(i == k % n, 0); continue; }
                for (int i = 0; i < n; i++) x[i] = CX(x[i].r / m, x[i].i / m);
            }
            double s2 = 0, mx = 0; for (int i = 0; i < n; i++) { s2 += x[i].r * x[i].r + x[i].i * x[i].i; mx = fmax(mx, cAbs(x[i])); }
            int big = 0; for (int i = 0; i < n; i++) if (cAbs(x[i]) >= mx * (1 - 1e-9)) { big = i; break; }
            Cx ph = cDivx(CX(cAbs(x[big]), 0), x[big]); double inv = 1 / sqrt(s2);
            for (int i = 0; i < n; i++) {
                Cx z = cMul(x[i], ph); z.r *= inv; z.i *= inv;
                if (fabs(z.r) < 1e-13) z.r = 0;
                if (fabs(z.i) < 1e-13) z.i = 0;
                vr[i * n + k] = z.r; vi[i * n + k] = z.i;
            }
        }
        free(M); free(x); free(y); free(pv);
    }
    free(w); return 0;
}

/* ───────── 1-Q. setQuatroMode: 일반 실수 행렬의 고윳값 · 복소 함수 · 다항식의 근을 256 비트로 (규칙은 double 판과 같음) ───────── */
typedef struct { Q256 r, i; } CQ;
static CQ CQv(Q256 r, Q256 i) { CQ z = {r, i}; return z; }
static CQ cqD(double r, double i) { return CQv(q_d(r), q_d(i)); }
static CQ cqAdd(CQ a, CQ b) { return CQv(q_add(a.r, b.r), q_add(a.i, b.i)); }
static CQ cqSub(CQ a, CQ b) { return CQv(q_sub(a.r, b.r), q_sub(a.i, b.i)); }
static CQ cqMul(CQ a, CQ b) { return CQv(q_sub(q_mul(a.r, b.r), q_mul(a.i, b.i)), q_add(q_mul(a.r, b.i), q_mul(a.i, b.r))); }
static CQ cqConj(CQ a) { return CQv(a.r, q_neg(a.i)); }
static CQ cqSc(CQ a, Q256 k) { return CQv(q_mul(a.r, k), q_mul(a.i, k)); }
static Q256 cqAbs(CQ a) { return q_sqrt(q_add(q_mul(a.r, a.r), q_mul(a.i, a.i))); }
static CQ cqDiv(CQ a, CQ b) { Q256 d = q_add(q_mul(b.r, b.r), q_mul(b.i, b.i)); return CQv(q_div(q_add(q_mul(a.r, b.r), q_mul(a.i, b.i)), d), q_div(q_sub(q_mul(a.i, b.r), q_mul(a.r, b.i)), d)); }
static CQ cqSqrt(CQ a) {
    Q256 m = cqAbs(a); if (m.c == 0) return cqD(0, 0);
    Q256 r = q_sqrt(q_mul(q_d(0.5), q_add(m, q_abs(a.r)))), sh = q_div(q_mul(q_d(0.5), a.i), r);
    if (!(a.r.s && a.r.c)) return CQv(r, sh);
    return CQv(q_abs(sh), (a.i.s && a.i.c) ? q_neg(r) : r);
}
static CQ cqExp(CQ a) { Q256 e = q_exp(a.r); return CQv(q_mul(e, q_cos(a.i, 0)), q_mul(e, q_sin(a.i, 0))); }
static CQ cqLog(CQ a) { return CQv(q_ln(cqAbs(a)), q_atan2(a.i, a.r, 0)); }
static int qLt(Q256 a, Q256 b) { return q_cmp(a, b) < 0; }
static int qNeg(Q256 a) { return a.s && a.c; }
static Q256 qMax(Q256 a, Q256 b) { return q_cmp(a, b) >= 0 ? a : b; }
static void givensQ(CQ a, CQ b, Q256 *c, CQ *s) {
    Q256 aa = cqAbs(a), bb = cqAbs(b);
    if (bb.c == 0) { *c = q_d(1); *s = cqD(0, 0); return; }
    if (aa.c == 0) { *c = q_d(0); *s = cqD(1, 0); return; }
    Q256 r = q_sqrt(q_add(q_mul(aa, aa), q_mul(bb, bb))); *c = q_div(aa, r);
    CQ ph = CQv(q_div(a.r, aa), q_div(a.i, aa)); *s = cqMul(ph, CQv(q_div(b.r, r), q_neg(q_div(b.i, r))));
}
/* A (n × n · Q) → w (n) · V (n × n · NULL = 안 구함) — 0 = 됨 */
static int cq_eig(int n, const Q256 *A, CQ *wout, CQ *V) {
    Q256 nrm = q_d(0); for (int i = 0; i < n * n; i++) nrm = qMax(nrm, q_abs(A[i]));
    Q256 *h = malloc(sizeof(Q256) * (size_t)n * n), *u = malloc(sizeof(Q256) * (size_t)n); memcpy(h, A, sizeof(Q256) * (size_t)n * n);
    for (int k = 0; k + 2 < n; k++) {
        Q256 al = q_d(0); for (int i = k + 1; i < n; i++) al = q_add(al, q_mul(h[i * n + k], h[i * n + k]));
        al = q_sqrt(al); if (al.c == 0) continue;
        if (h[(k + 1) * n + k].c && !h[(k + 1) * n + k].s) al = q_neg(al);
        for (int i = k + 1; i < n; i++) u[i] = h[i * n + k]; u[k + 1] = q_sub(u[k + 1], al);
        Q256 un = q_d(0); for (int i = k + 1; i < n; i++) un = q_add(un, q_mul(u[i], u[i]));
        if (un.c == 0) continue;
        for (int j = 0; j < n; j++) { Q256 t = q_d(0); for (int i = k + 1; i < n; i++) t = q_add(t, q_mul(u[i], h[i * n + j])); t = q_div(q_add(t, t), un); for (int i = k + 1; i < n; i++) h[i * n + j] = q_sub(h[i * n + j], q_mul(t, u[i])); }
        for (int i = 0; i < n; i++) { Q256 t = q_d(0); for (int j = k + 1; j < n; j++) t = q_add(t, q_mul(h[i * n + j], u[j])); t = q_div(q_add(t, t), un); for (int j = k + 1; j < n; j++) h[i * n + j] = q_sub(h[i * n + j], q_mul(t, u[j])); }
        for (int i = k + 2; i < n; i++) h[i * n + k] = q_d(0);
    }
    CQ *H = malloc(sizeof(CQ) * (size_t)n * n); for (int i = 0; i < n * n; i++) H[i] = CQv(h[i], q_d(0));
    free(h); free(u);
    CQ *w = malloc(sizeof(CQ) * (size_t)n), *sn = malloc(sizeof(CQ) * (size_t)n); Q256 *cs = malloc(sizeof(Q256) * (size_t)n);
    Q256 dfl = q_pow(q_d(2), q_d(-240)), q75 = q_d(0.75), half = q_d(0.5);
    int hi = n - 1, it = 0, total = 0, ok = 0;
    while (hi >= 0) {
        int l = hi;
        while (l > 0) {
            Q256 sm = q_add(cqAbs(H[(l - 1) * n + l - 1]), cqAbs(H[l * n + l])); if (sm.c == 0) sm = nrm;
            if (q_cmp(cqAbs(H[l * n + l - 1]), q_mul(dfl, sm)) <= 0) { H[l * n + l - 1] = cqD(0, 0); break; }
            l--;
        }
        if (l == hi) { w[hi] = H[hi * n + hi]; hi--; it = 0; continue; }
        if (++total > 200 * n + 200) { ok = -1; break; }
        CQ mu;
        if (++it % 11 == 0) { Q256 t = q_mul(cqAbs(H[hi * n + hi - 1]), q75); mu = cqAdd(H[hi * n + hi], CQv(t, t)); }
        else {
            CQ a = H[(hi - 1) * n + hi - 1], b = H[(hi - 1) * n + hi], c = H[hi * n + hi - 1], d = H[hi * n + hi];
            CQ tr2 = cqSc(cqAdd(a, d), half), df = cqSc(cqSub(a, d), half), sq = cqSqrt(cqAdd(cqMul(df, df), cqMul(b, c)));
            CQ m1 = cqAdd(tr2, sq), m2 = cqSub(tr2, sq);
            mu = q_cmp(cqAbs(cqSub(m1, d)), cqAbs(cqSub(m2, d))) <= 0 ? m1 : m2;
        }
        for (int k = l; k <= hi; k++) H[k * n + k] = cqSub(H[k * n + k], mu);
        for (int k = l; k < hi; k++) {
            givensQ(H[k * n + k], H[(k + 1) * n + k], &cs[k], &sn[k]); Q256 c = cs[k]; CQ sv = sn[k];
            for (int j = k; j <= hi; j++) { CQ x = H[k * n + j], y = H[(k + 1) * n + j]; H[k * n + j] = cqAdd(cqSc(x, c), cqMul(sv, y)); H[(k + 1) * n + j] = cqAdd(cqMul(CQv(q_neg(sv.r), sv.i), x), cqSc(y, c)); }
        }
        for (int k = l; k < hi; k++) {
            Q256 c = cs[k]; CQ sv = sn[k]; int top = k + 2 < hi ? k + 2 : hi;
            for (int i = l; i <= top; i++) { CQ x = H[i * n + k], y = H[i * n + k + 1]; H[i * n + k] = cqAdd(cqSc(x, c), cqMul(cqConj(sv), y)); H[i * n + k + 1] = cqAdd(cqMul(CQv(q_neg(sv.r), q_neg(sv.i)), x), cqSc(y, c)); }
        }
        for (int k = l; k <= hi; k++) H[k * n + k] = cqAdd(H[k * n + k], mu);
    }
    free(H); free(cs); free(sn);
    if (ok) { free(w); return -1; }
    Q256 one = q_d(1), sc = q_cmp(nrm, q_d(0)) > 0 ? nrm : one, tol = q_mul(q_pow(q_d(10), q_d(-60)), sc);
    for (int k = 0; k < n; k++) if (q_cmp(q_abs(w[k].i), tol) <= 0) w[k].i = q_d(0);
    for (int k = 0; k < n; k++) if (w[k].i.c && !w[k].i.s) {
        int b = -1; Q256 bd = q_d(0);
        for (int j = 0; j < n; j++) if (qNeg(w[j].i)) { Q256 dd = cqAbs(cqSub(w[j], cqConj(w[k]))); if (b < 0 || qLt(dd, bd)) { b = j; bd = dd; } }
        if (b >= 0 && q_cmp(bd, q_mul(q_pow(q_d(10), q_d(-30)), sc)) <= 0) { Q256 re = q_mul(half, q_add(w[k].r, w[b].r)), im = q_mul(half, q_sub(w[k].i, w[b].i)); w[k] = CQv(re, im); w[b] = CQv(re, q_neg(im)); }
    }
    for (int i = 1; i < n; i++) {
        CQ x = w[i]; int j = i;
        while (j > 0 && (q_cmp(w[j - 1].r, q_add(x.r, tol)) > 0 || (q_cmp(q_abs(q_sub(w[j - 1].r, x.r)), tol) <= 0 && q_cmp(w[j - 1].i, x.i) > 0))) { w[j] = w[j - 1]; j--; }
        w[j] = x;
    }
    for (int k = 0; k < n; k++) wout[k] = w[k];
    if (V) {
        CQ *M = malloc(sizeof(CQ) * (size_t)n * n), *x = malloc(sizeof(CQ) * (size_t)n), *y = malloc(sizeof(CQ) * (size_t)n); int *pv = malloc(sizeof(int) * (size_t)n);
        Q256 tiny = q_mul(q_pow(q_d(10), q_d(-68)), sc), z13 = q_pow(q_d(10), q_d(-62));
        for (int k = 0; k < n; k++) {
            for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) M[i * n + j] = i == j ? CQv(q_sub(A[i * n + j], w[k].r), q_neg(w[k].i)) : CQv(A[i * n + j], q_d(0));
            for (int c = 0; c < n; c++) {
                int pp = c; for (int i = c + 1; i < n; i++) if (q_cmp(cqAbs(M[i * n + c]), cqAbs(M[pp * n + c])) > 0) pp = i;
                pv[c] = pp;
                if (pp != c) for (int j = 0; j < n; j++) { CQ t = M[c * n + j]; M[c * n + j] = M[pp * n + j]; M[pp * n + j] = t; }
                if (qLt(cqAbs(M[c * n + c]), tiny)) M[c * n + c] = CQv(tiny, q_d(0));
                for (int i = c + 1; i < n; i++) { CQ f = cqDiv(M[i * n + c], M[c * n + c]); M[i * n + c] = f; for (int j = c + 1; j < n; j++) M[i * n + j] = cqSub(M[i * n + j], cqMul(f, M[c * n + j])); }
            }
            for (int i = 0; i < n; i++) x[i] = cqD(1, 0);
            for (int rep = 0; rep < 4; rep++) {
                for (int c = 0; c < n; c++) if (pv[c] != c) { CQ t = x[c]; x[c] = x[pv[c]]; x[pv[c]] = t; }
                for (int i = 0; i < n; i++) { CQ sm = x[i]; for (int j = 0; j < i; j++) sm = cqSub(sm, cqMul(M[i * n + j], y[j])); y[i] = sm; }
                for (int i = n - 1; i >= 0; i--) { CQ sm = y[i]; for (int j = i + 1; j < n; j++) sm = cqSub(sm, cqMul(M[i * n + j], x[j])); x[i] = cqDiv(sm, M[i * n + i]); }
                Q256 m = q_d(0); for (int i = 0; i < n; i++) m = qMax(m, cqAbs(x[i]));
                if (m.c != 1) { for (int i = 0; i < n; i++) x[i] = cqD(i == k % n, 0); continue; }
                for (int i = 0; i < n; i++) x[i] = cqSc(x[i], q_div(one, m));
            }
            Q256 s2 = q_d(0), mx = q_d(0); for (int i = 0; i < n; i++) { s2 = q_add(s2, q_add(q_mul(x[i].r, x[i].r), q_mul(x[i].i, x[i].i))); mx = qMax(mx, cqAbs(x[i])); }
            int big = 0; Q256 thr = q_mul(mx, q_sub(one, q_pow(q_d(10), q_d(-40)))); for (int i = 0; i < n; i++) if (q_cmp(cqAbs(x[i]), thr) >= 0) { big = i; break; }
            CQ ph = cqDiv(CQv(cqAbs(x[big]), q_d(0)), x[big]); Q256 inv = q_div(one, q_sqrt(s2));
            for (int i = 0; i < n; i++) { CQ z = cqSc(cqMul(x[i], ph), inv); if (qLt(q_abs(z.r), z13)) z.r = q_d(0); if (qLt(q_abs(z.i), z13)) z.i = q_d(0); V[i * n + k] = z; }
        }
        free(M); free(x); free(y); free(pv);
    }
    free(w); return 0;
}
static Value cqVal(CQ z) { return v_cpxq(z.r.c == 0 ? q_d(0) : z.r, z.i.c == 0 ? q_d(0) : z.i); }
Value adv_eigenQ(const Mat *a, int n, int vecK, Node *e) {
    Q256 *A = malloc(sizeof(Q256) * (size_t)n * n); for (int i = 0; i < n * n; i++) A[i] = m_q(a, i);
    CQ *w = malloc(sizeof(CQ) * (size_t)n), *V = vecK ? malloc(sizeof(CQ) * (size_t)n * n) : NULL;
    if (cq_eig(n, A, w, V)) { free(A); free(w); free(V); RT(e, "%s: 반복해도 수렴하지 않았습니다", e->name); }
    Value L = v_list(0);
    if (!vecK) for (int k = 0; k < n; k++) list_push(L.u.l, cqVal(w[k]));
    else for (int i = 0; i < n; i++) list_push(L.u.l, cqVal(V[i * n + vecK - 1]));
    free(A); free(w); free(V); return L;
}
static CQ cqOfV(Value v, Node *at, const char *what) {
    if (v.k == V_CPX) { Q256 z[2]; cx_q(v.u.cx, z); return CQv(z[0], z[1]); }
    if (v.k == V_NUM || v.k == V_QD || v.k == V_BIG) return CQv(qd_of(v), q_d(0));
    RT(at, "%s 은(는) 숫자나 복소수 (comp) 입니다", what); return cqD(0, 0);
}
static CQ cqLitOr(Node *n, Value v, Node *at, const char *what) {   /* 숫자 글자 · 3i 는 글자에서 바로 */
    if (n && n->k == N_NUM) { char b[400]; snprintf(b, sizeof b, "%s", n->str ? n->str : n->raw); size_t L = strlen(b); int im = L && b[L - 1] == 'i'; if (im) b[L - 1] = 0; int ok; Q256 q = q_parse(b, &ok); if (ok) return im || n->cpx ? CQv(q_d(0), q) : CQv(q, q_d(0)); }
    if (n && n->k == N_UN && n->op == '-' && n->a && n->a->k == N_NUM) { CQ z = cqLitOr(n->a, v, at, what); return CQv(q_neg(z.r), q_neg(z.i)); }
    return cqOfV(v, at, what);
}
static CQ argCq(Node *a, Env *env, const char *what) { Value v = ev(a, env); CQ z = cqLitOr(a, v, a, what); v_free(&v); return z; }
static int listCq(Node *a, Env *env, CQ *dst, int max, const char *what) {
    if (a->k == N_MAT) { if (a->args.n > max) RT(a, "%s 은(는) %d개까지입니다", what, max); for (int i = 0; i < a->args.n; i++) dst[i] = argCq(a->args.v[i], env, what); return a->args.n; }
    Value v = ev(a, env); int n = 0;
    if (v.k == V_LIST) { for (int i = 0; i < v.u.l->n; i++) { if (n >= max) { v_free(&v); RT(a, "%s 은(는) %d개까지입니다", what, max); } dst[n++] = cqOfV(v.u.l->items[i], a, what); } }
    else if (v.k == V_MAT) { int m = v.u.m->r * v.u.m->c; for (int i = 0; i < m; i++) { if (n >= max) { v_free(&v); RT(a, "%s 은(는) %d개까지입니다", what, max); } dst[n++] = CQv(m_q(v.u.m, i), q_d(0)); } }
    else dst[n++] = cqOfV(v, a, what);
    v_free(&v); return n;
}
static Value rootsQ(const CQ *c0, int n0, Node *at) {
    int s = 0; while (s < n0 && c0[s].r.c == 0 && c0[s].i.c == 0) s++;
    const CQ *c = c0 + s; int n = n0 - s;
    if (n < 2) RT(at, "avM.roots 에는 계수를 2개 이상 (높은 차수부터 · 첫 계수 ≠ 0) 넣습니다 — 예: [1, 0, 1] = z² + 1");
    int d = n - 1, real = 1; for (int i = 0; i < n; i++) if (c[i].i.c) real = 0;
    Value L = v_list(0);
    if (real) {
        Q256 *A = malloc(sizeof(Q256) * (size_t)(d > 0 ? d : 1) * (size_t)(d > 0 ? d : 1)); CQ *w = malloc(sizeof(CQ) * (size_t)d);
        for (int i = 0; i < d * d; i++) A[i] = q_d(0);
        for (int j = 0; j < d; j++) A[j] = q_neg(q_div(c[j + 1].r, c[0].r));
        for (int i = 1; i < d; i++) A[i * d + i - 1] = q_d(1);
        if (cq_eig(d, A, w, NULL)) { free(A); free(w); v_free(&L); RT(at, "avM.roots: 수렴하지 않았습니다"); }
        /* 다듬기: 뉴턴 두 번 (동반 행렬의 고윳값 → 다항식의 근으로 마지막 자리까지) */
        for (int k = 0; k < d; k++) for (int it = 0; it < 2; it++) {
            CQ p = c[0], dp = cqD(0, 0); for (int i = 1; i < n; i++) { dp = cqAdd(cqMul(dp, w[k]), p); p = cqAdd(cqMul(p, w[k]), c[i]); }
            if (cqAbs(dp).c) w[k] = cqSub(w[k], cqDiv(p, dp));
        }
        for (int k = 0; k < d; k++) list_push(L.u.l, cqVal(w[k]));
        free(A); free(w); return L;
    }
    CQ *z = malloc(sizeof(CQ) * (size_t)d), *m = malloc(sizeof(CQ) * (size_t)n);
    for (int i = 0; i < n; i++) m[i] = cqDiv(c[i], c[0]);
    double R = 1; for (int i = 1; i < n; i++) R = fmax(R, pow(q_tod(cqAbs(m[i])), 1.0 / i) * 2);
    for (int k = 0; k < d; k++) { double t = 2 * M_PI * k / d + 0.4; z[k] = cqD(R * 0.5 * cos(t), R * 0.5 * sin(t)); }
    Q256 stop = q_mul(q_d(R), q_pow(q_d(10), q_d(-70)));
    for (int it = 0; it < 2000; it++) {
        Q256 mv = q_d(0);
        for (int k = 0; k < d; k++) {
            CQ den = cqD(1, 0); for (int j = 0; j < d; j++) if (j != k) den = cqMul(den, cqSub(z[k], z[j]));
            CQ pz = m[0]; for (int i = 1; i < n; i++) pz = cqAdd(cqMul(pz, z[k]), m[i]);
            CQ dz = cqDiv(pz, den); z[k] = cqSub(z[k], dz); mv = qMax(mv, cqAbs(dz));
        }
        if (q_cmp(mv, stop) < 0) break;
    }
    for (int i = 1; i < d; i++) { CQ x = z[i]; int j = i; while (j > 0 && (q_cmp(z[j - 1].r, x.r) > 0 || (q_cmp(z[j - 1].r, x.r) == 0 && q_cmp(z[j - 1].i, x.i) > 0))) { z[j] = z[j - 1]; j--; } z[j] = x; }
    for (int k = 0; k < d; k++) list_push(L.u.l, cqVal(z[k]));
    free(z); free(m); return L;
}
/* jawbreaker 의 compEigenValues(m) · compEigenVector(m, k) — 행렬 모듈 (run.c) 이 부름 */
static _Thread_local struct { int n, vec; double *in, *wr, *wi, *vr, *vi; } CE;   /* 마지막 입력 하나 (값 → 벡터를 차례로 불러도 한 번만 계산) */
Value adv_eigen(const double *a, int n, int vecK, Node *e) {
    int hit = CE.in && CE.n == n && !memcmp(CE.in, a, sizeof(double) * (size_t)n * n);
    if (!hit || (vecK && !CE.vec)) {
        double *wr = malloc(sizeof(double) * (size_t)n), *wi = malloc(sizeof(double) * (size_t)n), *vr = NULL, *vi = NULL;
        if (vecK) { vr = malloc(sizeof(double) * (size_t)n * n); vi = malloc(sizeof(double) * (size_t)n * n); }
        if (cx_eig(n, a, wr, wi, vr, vi)) { free(wr); free(wi); free(vr); free(vi); RT(e, "%s: 반복해도 수렴하지 않았습니다", e->name); }
        free(CE.in); free(CE.wr); free(CE.wi); free(CE.vr); free(CE.vi);
        CE.n = n; CE.vec = vecK != 0; CE.wr = wr; CE.wi = wi; CE.vr = vr; CE.vi = vi;
        CE.in = malloc(sizeof(double) * (size_t)n * n); memcpy(CE.in, a, sizeof(double) * (size_t)n * n);
    }
    Value L = v_list(0);
    if (!vecK) for (int k = 0; k < n; k++) list_push(L.u.l, cxVal(CX(CE.wr[k], CE.wi[k])));
    else for (int i = 0; i < n; i++) list_push(L.u.l, cxVal(CX(CE.vr[i * n + vecK - 1], CE.vi[i * n + vecK - 1])));
    return L;
}

/* ───────── 2. 렌더리스 복소좌표계 (Use advMath call avM;) ───────── */
typedef struct { char *name; Cx z; } Pt;
typedef struct { char *id; Cx a, b; int rgb; } Vec;
typedef struct { char *id; int n, rgb, closed; Cx *z; } PathG;
static Cx *pathPoints(Node *p, Node *tA, Node *tB, Env *env, int *n);   /* gph.setPath: 꺾은선 (평면 좌표 · 원 · 원호는 한 바퀴 512 조각) · closed = 처음 = 끝 */
typedef struct Graph { Node *key; int n; double *xy; int rgb; double sx, si; Env *env; unsigned long eid; } Graph;   /* env · eid = 부른 자리의 환경 (배율이 바뀌면 그 환경이 아직 살아 있을 때 다시 계산) */   /* 함수 그래프: 점 (x, y) 차례 · NaN 쌍 = 끊김 (불연속 · 정의 안 됨) · key = 부른 자리 (같은 자리면 바꿔 놓음) · sx · si = 계산할 때의 픽셀 배율 */   /* 벡터 (화살표) a → b · rgb = 0xRRGGBB (-1 = 기본색) */
typedef struct {   /* 복소평면 하나 (아이디로 부름) */
    char *id; int np, cap; Pt *p;
    double step, stepI; unsigned long seq;   /* 눈금 간격: 가로 (실수축) step · 세로 (허수축) stepI (100 픽셀 = 간격 하나 · 0 = 1) · 바뀔 때마다 seq++ (창이 다시 그릴지 봄) */
    int nv, capv; Vec *v;
    int nph, capph; PathG *ph;   /* 경로 (setPath) */
    int ng, capg; struct Graph *g;   /* 함수 그래프 (setFuncDisplayed) */
    double zoom;   /* 창의 확대 배율 (원점이 가운데 · 0 = 1) — 눈금선 사이 = 100 × zoom 픽셀 */
    struct { Node *key; Env *env; unsigned long eid; int cell, w, h; unsigned *px; double sx, si; unsigned long seq; } dom;   /* 도메인 컬러링 (setDomainColor): px = 칸마다 0xRRGGBB · w × h 칸 · sx · si = 계산할 때의 픽셀 배율 */
    int gon, nx, ny; double re0, re1, im0, im1; Cx *f; int *cnt;   /* 격자: f = 칸마다 값 · cnt = 반복 수 (만델브로 · 쥘리아 · 뉴턴) */
} Plane;
static Plane **PLS; static int nPL, capPL;
static _Thread_local Plane *cur;   /* 지금 명령이 다루는 평면 */
#define PL (*cur)
static Plane *planeFind(const char *id) { for (int i = 0; i < nPL; i++) if (!strcmp(PLS[i]->id, id)) return PLS[i]; return NULL; }
static void planeOf(Node *idArg, Env *env, Node *at) {   /* 첫 값 = 평면 아이디 → cur */
    char *id = evs(idArg, env); Plane *q = planeFind(id);
    if (!q) {
        char m[512] = ""; for (int i = 0; i < nPL && strlen(m) < 400; i++) { if (i) strcat(m, ", "); strncat(m, PLS[i]->id, 64); }
        char idc[80]; snprintf(idc, sizeof idc, "%s", id); free(id);
        RT(at, "복소평면 '%s' 이(가) 없습니다 — avM.setCompCoord(\"%s\"); 로 먼저 만듭니다%s%s%s", idc, idc, nPL ? " (있는 평면: " : "", m, nPL ? ")" : "");
    }
    free(id); cur = q;
}
static void planeClear(Plane *q) { for (int i = 0; i < q->np; i++) free(q->p[i].name); free(q->p); for (int i = 0; i < q->nv; i++) free(q->v[i].id); free(q->v); for (int i = 0; i < q->nph; i++) { free(q->ph[i].id); free(q->ph[i].z); } free(q->ph); for (int i = 0; i < q->ng; i++) free(q->g[i].xy); free(q->g); free(q->dom.px); free(q->f); free(q->cnt); char *id = q->id; unsigned long sq = q->seq; memset(q, 0, sizeof *q); q->id = id; q->seq = sq + 1; }
static void viewWant(const char *id, int on);
static int ptIx(const char *nm) { for (int i = 0; i < PL.np; i++) if (!strcmp(PL.p[i].name, nm)) return i; return -1; }
static Pt *ptOf(const char *nm, Node *at) { int i = ptIx(nm); if (i < 0) RT(at, "복소평면 '%s' 에 점 '%s' 이(가) 없습니다 (avM.setPoint(\"%s\", \"%s\", 1 + 2i); 로 놓음)", PL.id, nm, PL.id, nm); return &PL.p[i]; }
static int vecIx(Plane *q, const char *id) { for (int i = 0; i < q->nv; i++) if (!strcmp(q->v[i].id, id)) return i; return -1; }
static Cx argXY(Node *a, Env *env, const char *what) {   /* [x, y] (리스트 · 행렬 한 줄) 또는 복소수 x + yi */
    Value v = ev(a, env); Cx z = CX(0, 0); int ok = 1;
    if (v.k == V_NUM || v.k == V_CPX) z = cxOf(v, a, what);
    else if (v.k == V_LIST) { List *l = v.u.l; if (l->n != 2 || l->items[0].k != V_NUM || l->items[1].k != V_NUM) ok = 0; else z = CX(l->items[0].u.n, l->items[1].u.n); }
    else if (v.k == V_MAT) { Mat *m = v.u.m; if (m->r * m->c != 2) ok = 0; else z = CX(m->d[0], m->d[1]); }
    else ok = 0;
    v_free(&v);
    if (!ok || !isfinite(z.r) || !isfinite(z.i)) RT(a, "%s 은(는) [x, y] (숫자 두 개) 또는 복소수입니다 (예: [1, 2] · 1 + 2i)", what);
    return z;
}
static int argRGB(Node *a, Env *env) {   /* "#ff8800" · "#f80" · 114514 → 0xRRGGBB */
    Value v = ev(a, env); char t[16] = "";
    if (v.k == V_STR) snprintf(t, sizeof t, "%s", v.u.s[0] == '#' ? v.u.s + 1 : v.u.s);
    else if (v.k == V_NUM) snprintf(t, sizeof t, "%.0f", v.u.n);
    v_free(&v);
    size_t L = strlen(t); int ok = L == 3 || L == 6;
    for (size_t i = 0; i < L; i++) if (!isxdigit((unsigned char)t[i])) ok = 0;
    if (!ok) RT(a, "색은 헥스코드입니다 (예: \"#ff8800\" · \"#f80\" · 114514)");
    if (L == 3) { char w[7] = {t[0], t[0], t[1], t[1], t[2], t[2], 0}; memcpy(t, w, 7); }
    return (int)strtol(t, NULL, 16);
}
/* ── 함수 그래프 · 연속 판별: 식 안의 x 를 바꿔 가며 계산 (x = 이 식만의 변수 · 검사기가 범위를 만듦) ── */
_Thread_local int JB_NANOK;
typedef struct { Node *e; Env *xe; Slot *xs; long cnt; int nanOld; } Smp;
static void smpOpen(Smp *S, Node *e, Env *env) {
    S->e = e; S->cnt = 0; S->xe = env_new(env);
    S->xs = env_def(S->xe, jb_in("x"), TY_FLOAT, NULL, v_num(0));
    S->nanOld = JB_NANOK; JB_NANOK = 1;   /* sqrt(-1) · 1/0 · log(0) = 그 x 에서 정의 안 됨 (오류로 멈추지 않음) */
}
static void smpClose(Smp *S) { JB_NANOK = S->nanOld; for (int i = 0; i < S->xe->n; i++) { v_free(&S->xe->s[i]->v); free(S->xe->s[i]); } free(S->xe->s); free(S->xe); }
static double fAt(Smp *S, double x) {
    S->xs->v = v_num(x); S->cnt++;
    Value r = ev(S->e, S->xe); double y = NAN;
    if (r.k == V_NUM) y = r.u.n;
    else if (r.k == V_CPX) y = fabs(r.u.cx[1]) <= 1e-12 * fmax(1, fabs(r.u.cx[0])) ? r.u.cx[0] : NAN;   /* 허수부가 남으면 그 x 에서는 정의 안 됨 */
    else { v_free(&r); JB_NANOK = S->nanOld; RT(S->e, "그래프 식은 숫자를 돌려줘야 합니다 (예: axisY=f(x, a, b) · axisY=x * x)"); }
    v_free(&r); return y;
}
typedef struct { double *xy; int n, cap; } Pts;
static void ptsAdd(Pts *P, double x, double y) { if (P->n + 2 > P->cap) { P->cap = P->cap ? P->cap * 2 : 1024; P->xy = jb_realloc(P->xy, sizeof(double) * (size_t)P->cap); } P->xy[P->n++] = x; P->xy[P->n++] = y; }
static void ptsBrk(Pts *P) { if (P->n >= 2 && !isnan(P->xy[P->n - 1])) ptsAdd(P, NAN, NAN); }
/* [x0, x1] 을 반씩 나눠 봄: 이웃 점의 높이 차가 1.5 픽셀 이하가 될 때까지 (연속이면 반드시 줄어듦) · 끝까지 줄지 않으면 뜀 (불연속) → 끊음 */
static void segRefine(Smp *S, Pts *P, double x0, double y0, double x1, double y1, int d, double si, double lim) {
    int f0 = isfinite(y0), f1 = isfinite(y1);
    if (!f0 && !f1) { ptsBrk(P); return; }
    double w = x1 - x0;
    if (!f0 || !f1) {   /* 정의역의 끝 (sqrt · log · 1/0): 정의된 쪽으로 가까이 가서 끊음 */
        if (d >= 40 || w <= 1e-12 * fmax(1, fabs(x0)) || S->cnt > 400000) { if (f1) { ptsBrk(P); ptsAdd(P, x1, y1); } else ptsBrk(P); return; }
        double xm = x0 + w / 2, ym = fAt(S, xm);
        segRefine(S, P, x0, y0, xm, ym, d + 1, si, lim); segRefine(S, P, xm, ym, x1, y1, d + 1, si, lim); return;
    }
    double dy = fabs(y1 - y0) * si;
    if (dy <= 1.5 || S->cnt > 400000 || (y0 * si > lim && y1 * si > lim) || (y0 * si < -lim && y1 * si < -lim)) { ptsAdd(P, x1, y1); return; }
    if (d >= 50 || w <= 4e-16 * fmax(1, fabs(x0))) { ptsBrk(P); ptsAdd(P, x1, y1); return; }   /* 폭이 0 에 가까워도 뜀이 남음 = 불연속 */
    double xm = x0 + w / 2, ym = fAt(S, xm);
    segRefine(S, P, x0, y0, xm, ym, d + 1, si, lim); segRefine(S, P, xm, ym, x1, y1, d + 1, si, lim);
}
/* x0 에서 연속인가: f(x0) 가 정의되고, 양쪽에서 다가갈 때 차이가 0 으로 줄어듦 (h = 10^-2 … 10^-12) */
static int contAt(Smp *S, double x0) {
    double f0 = fAt(S, x0); if (!isfinite(f0)) return 0;
    double dPrev = -1, d3 = 0, d6 = 0, d12 = 0;
    for (int k = 2; k <= 12; k++) {
        double h = pow(10, -k) * fmax(1, fabs(x0)), L = fAt(S, x0 - h), R = fAt(S, x0 + h);
        if (!isfinite(L) || !isfinite(R)) return 0;
        double dd = fmax(fabs(L - f0), fabs(R - f0));
        if (k == 3) d3 = dd; if (k == 6) d6 = dd; if (k == 12) d12 = dd; dPrev = dd;
    }
    (void)dPrev;
    double tol = 1e-6 * fmax(1, fabs(f0));
    if (d12 <= tol) return 1;
    return d12 < 0.5 * d6 && d6 < 0.5 * d3;   /* 천천히 줄어도 줄면 연속 (세제곱근 같은 곳) · 그대로면 뜀 */
}
/* 그래프 하나를 지금 배율로 계산 — 가로 ±1600 픽셀 (창 3200 픽셀까지) 을 2 픽셀마다 · 구간마다 segRefine */
static void graphSample(Plane *q, Graph *gr, Node *e, Env *env) {
    double zm = q->zoom > 0 ? q->zoom : 1, g = 100 * zm, st = q->step > 0 ? q->step : 1;
    double sx = g / st, si = g / (q->stepI > 0 ? q->stepI : st), X = 1600 / sx;
    int qOld = JB_QMODE; JB_QMODE = 0;   /* 그리는 용도 — setQuatroMode 에서도 double (점 수천 개 · ode 같은 식도 빠르게) */
    Smp S; smpOpen(&S, e, env); Pts P = {0};
    int N = 1600; double xp = -X, yp = fAt(&S, xp);
    if (isfinite(yp)) ptsAdd(&P, xp, yp);
    for (int i = 1; i <= N; i++) { double xn = -X + 2 * X * i / N, yn = fAt(&S, xn); segRefine(&S, &P, xp, yp, xn, yn, 0, si, 3000); xp = xn; yp = yn; }
    smpClose(&S); JB_QMODE = qOld;
    free(gr->xy); gr->xy = P.xy; gr->n = P.n / 2; gr->sx = sx; gr->si = si;
}
/* 도메인 컬러링: 가로 1600 · 세로 1000 픽셀 (원점이 가운데) 을 cell 픽셀 칸마다 w = f(z) 로 칠함
 *   색 = 편각 arg w (빨강 = 양의 실수 → 노랑 → 초록 → 청록 = 음의 실수 → 파랑 → 자홍) · 밝기 띠 = |w| 가 2 배 될 때마다 · 정의 안 됨 = 검정 · 무한대 (극) = 흰색
 *   그리는 데 쓰는 것이라 setQuatroMode 에서도 double 로 계산 (칸 수십만 개) */
#define DOMW 1600
#define DOMH 1000
static unsigned domRGB(double wr, double wi) {
    if (isnan(wr) || isnan(wi)) return 0;
    double r = hypot(wr, wi); if (!isfinite(r)) return 0xffffff;
    double h = atan2(wi, wr) / (2 * M_PI); h -= floor(h);
    double lr = log2(fmax(r, 1e-300)), band = lr - floor(lr), V = r == 0 ? 0 : 0.55 + 0.45 * band;
    double S = fmin(fmax(1.6 / (1 + 0.08 * fmax(lr, 0)), 0.35), 1);
    double h6 = h * 6; int i = (int)h6 % 6; double f = h6 - floor(h6), p = V * (1 - S), q = V * (1 - S * f), t = V * (1 - S * (1 - f)), R, G, B;
    switch (i) { case 0: R = V; G = t; B = p; break; case 1: R = q; G = V; B = p; break; case 2: R = p; G = V; B = t; break;
                 case 3: R = p; G = q; B = V; break; case 4: R = t; G = p; B = V; break; default: R = V; G = p; B = q; }
    return ((unsigned)lround(R * 255) << 16) | ((unsigned)lround(G * 255) << 8) | (unsigned)lround(B * 255);
}
static void domSample(Plane *q, Node *e, Env *env) {
    double zm = q->zoom > 0 ? q->zoom : 1, g = 100 * zm, st = q->step > 0 ? q->step : 1;
    double sx = g / st, si = g / (q->stepI > 0 ? q->stepI : st);
    int c = q->dom.cell > 0 ? q->dom.cell : 2, w = DOMW / c, h = DOMH / c;
    unsigned *px = malloc(sizeof(unsigned) * (size_t)w * (size_t)h);
    Env *xe = env_new(env); Slot *zs = env_def(xe, jb_in("z"), TY_COMP, NULL, v_cpx(0, 0));
    int nanOld = JB_NANOK, qOld = JB_QMODE; JB_NANOK = 1; JB_QMODE = 0;
    for (int iy = 0; iy < h; iy++) for (int ix = 0; ix < w; ix++) {
        double re = ((ix + 0.5) * c - DOMW / 2.0) / sx, im = (DOMH / 2.0 - (iy + 0.5) * c) / si;
        v_free(&zs->v); zs->v = v_cpx(re, im);
        Value r = ev(e, xe); double wr = NAN, wi = NAN;
        if (r.k == V_NUM) { wr = r.u.n; wi = 0; }
        else if (r.k == V_CPX) { wr = r.u.cx[0]; wi = r.u.cx[1]; }
        else { v_free(&r); JB_NANOK = nanOld; JB_QMODE = qOld; free(px); RT(e, "도메인 컬러링 식은 복소수 (또는 숫자) 를 돌려줘야 합니다 (예: axisZ=z * z - 1)"); }
        v_free(&r); px[(size_t)iy * w + ix] = domRGB(wr, wi);
    }
    JB_NANOK = nanOld; JB_QMODE = qOld;
    for (int i = 0; i < xe->n; i++) { v_free(&xe->s[i]->v); free(xe->s[i]); } free(xe->s); free(xe);
    free(q->dom.px); q->dom.px = px; q->dom.w = w; q->dom.h = h; q->dom.sx = sx; q->dom.si = si; q->dom.seq++;
}
/* 배율 · 눈금이 바뀜 → 그래프를 다시 계산. 부른 자리의 환경이 지금 환경 (또는 그 바깥) 이면 아직 살아 있으므로 그 값으로 (a, b 도 지금 값)
 *   · 이미 끝난 블록 · 함수에서 만든 그래프는 예전 점을 그대로 (늘이거나 줄여 그림) — 저장한 환경은 따라가지 않고 지금 환경 쪽만 훑음 (끝난 환경을 읽지 않음) */
static int graphsRefresh(Plane *q, Env *env) {
    int n = 0;
    for (int i = 0; i < q->ng; i++) {
        Graph *gr = &q->g[i]; int alive = 0;
        for (Env *e = env; e; e = e->p) if (e == gr->env && e->id == gr->eid) { alive = 1; break; }
        if (alive) { graphSample(q, gr, gr->key, gr->env); n++; }
    }
    if (q->dom.px) { int alive = 0; for (Env *e = env; e; e = e->p) if (e == q->dom.env && e->id == q->dom.eid) { alive = 1; break; } if (alive) domSample(q, q->dom.key, q->dom.env); }
    if (q->ng && getenv("JB_AVM_STAT")) fprintf(stderr, "[avM] '%s' 그래프 다시 계산 %d / %d\n", q->id, n, q->ng);
    return n;
}
static Cx argCx(Node *a, Env *env, const char *what) { Value v = ev(a, env); Cx z = cxOf(v, a, what); v_free(&v); return z; }
static int listCx(Node *a, Env *env, Cx *dst, int max, const char *what) {   /* list · 행렬 · 숫자 → 복소수 여럿 */
    Value v = ev(a, env); int n = 0;
    if (v.k == V_LIST) { for (int i = 0; i < v.u.l->n; i++) { if (n >= max) { v_free(&v); RT(a, "%s 은(는) %d개까지입니다", what, max); } dst[n++] = cxOf(v.u.l->items[i], a, what); } }
    else if (v.k == V_MAT) { int m = v.u.m->r * v.u.m->c; for (int i = 0; i < m; i++) { if (n >= max) { v_free(&v); RT(a, "%s 은(는) %d개까지입니다", what, max); } dst[n++] = CX(v.u.m->d[i], 0); } }
    else dst[n++] = cxOf(v, a, what);
    v_free(&v); return n;
}
static Cx mapOne(const char *op, Cx z, Cx w, Node *at) {
    if (!strcmp(op, "add")) return cAdd(z, w);
    if (!strcmp(op, "mul")) return cMul(z, w);
    if (!strcmp(op, "pow")) return cPowx(z, w);
    if (!strcmp(op, "inv")) { if (z.r == 0 && z.i == 0) RT(at, "0 의 역수 (1/z) 는 없습니다"); return cDivx(CX(1, 0), z); }
    if (!strcmp(op, "conj")) return cConj(z);
    if (!strcmp(op, "exp")) return cExpx(z);
    if (!strcmp(op, "log")) { if (z.r == 0 && z.i == 0) RT(at, "log 0 은 없습니다"); return cLogx(z); }
    if (!strcmp(op, "sqrt")) return cSqrtx(z);
    RT(at, "사상은 add · mul · pow · inv · conj · exp · log · sqrt 입니다 (받은 값: %s)", op);
    return z;
}
static Cx mobius(Cx z, const Cx *m, Node *at) {
    Cx d = cAdd(cMul(m[2], z), m[3]);
    if (d.r == 0 && d.i == 0) RT(at, "뫼비우스 변환의 분모 cz + d 가 0 입니다 (그 점은 무한대로 감)");
    return cDivx(cAdd(cMul(m[0], z), m[1]), d);
}
static Cx polyAt(const Cx *c, int n, Cx z) { Cx r = CX(0, 0); for (int i = 0; i < n; i++) r = cAdd(cMul(r, z), c[i]); return r; }   /* 높은 차수부터 (호너) */
/* 다항식의 근: 동반 행렬의 고윳값 (cx_eig) — 계수가 복소수면 뒤랑-케르너 반복 */
static Value roots(const Cx *c0, int n0, Node *at) {
    int s = 0; while (s < n0 && c0[s].r == 0 && c0[s].i == 0) s++;
    const Cx *c = c0 + s; int n = n0 - s;
    if (n < 2) RT(at, "avM.roots 에는 계수를 2개 이상 (높은 차수부터 · 첫 계수 ≠ 0) 넣습니다 — 예: [1, 0, 1] = z² + 1");
    if (n < 2) return v_list(0);
    int d = n - 1, real = 1; for (int i = 0; i < n; i++) if (c[i].i != 0) real = 0;
    Value L = v_list(0);
    if (real) {
        double *A = calloc((size_t)d * d, sizeof(double)), *wr = malloc(sizeof(double) * (size_t)d), *wi = malloc(sizeof(double) * (size_t)d);
        for (int j = 0; j < d; j++) A[j] = -c[j + 1].r / c[0].r;
        for (int i = 1; i < d; i++) A[i * d + i - 1] = 1;
        if (cx_eig(d, A, wr, wi, NULL, NULL)) { free(A); free(wr); free(wi); v_free(&L); RT(at, "avM.roots: 수렴하지 않았습니다"); }
        for (int k = 0; k < d; k++) list_push(L.u.l, cxVal(CX(wr[k], wi[k])));
        free(A); free(wr); free(wi); return L;
    }
    Cx *z = malloc(sizeof(Cx) * (size_t)d), *m = malloc(sizeof(Cx) * (size_t)n);
    for (int i = 0; i < n; i++) m[i] = cDivx(c[i], c[0]);
    double R = 1; for (int i = 1; i < n; i++) R = fmax(R, pow(cAbs(m[i]), 1.0 / i) * 2);
    for (int k = 0; k < d; k++) z[k] = cMul(CX(R * 0.5, 0), cExpx(CX(0, 2 * M_PI * k / d + 0.4)));
    for (int it = 0; it < 500; it++) {
        double mv = 0;
        for (int k = 0; k < d; k++) {
            Cx den = CX(1, 0); for (int j = 0; j < d; j++) if (j != k) den = cMul(den, cSub(z[k], z[j]));
            Cx dz = cDivx(polyAt(m, n, z[k]), den); z[k] = cSub(z[k], dz); mv = fmax(mv, cAbs(dz));
        }
        if (mv < 1e-15 * R) break;
    }
    for (int i = 1; i < d; i++) { Cx x = z[i]; int j = i; while (j > 0 && (z[j - 1].r > x.r || (z[j - 1].r == x.r && z[j - 1].i > x.i))) { z[j] = z[j - 1]; j--; } z[j] = x; }
    for (int k = 0; k < d; k++) list_push(L.u.l, cxVal(z[k]));
    free(z); free(m); return L;
}
static int gridIx(Node *e, Node **A, Env *env, int *ix, int *iy) {
    if (!PL.gon) RT(e, "복소평면 '%s' 에 격자가 없습니다 — avM.setField(\"%s\", [실수 시작, 끝], [허수 시작, 끝], [가로 칸, 세로 칸]); 를 먼저", PL.id, PL.id);
    double x = evn(A[0], env), y = evn(A[1], env);
    if (x != floor(x) || y != floor(y) || x < 0 || y < 0 || x >= PL.nx || y >= PL.ny) RT(e, "격자 번호는 0 ~ %d, 0 ~ %d 입니다 (받은 값: %g, %g)", PL.nx - 1, PL.ny - 1, x, y);
    *ix = (int)x; *iy = (int)y; return (int)y * PL.nx + (int)x;
}
static Cx cellZ(int ix, int iy) {
    return CX(PL.nx > 1 ? PL.re0 + (PL.re1 - PL.re0) * ix / (PL.nx - 1) : PL.re0, PL.ny > 1 ? PL.im0 + (PL.im1 - PL.im0) * iy / (PL.ny - 1) : PL.im0);
}
static void fillField(const char *kind, Node *pa, Env *env, Node *c) {
    if (!PL.gon) RT(c, "복소평면 '%s' 에 격자가 없습니다 — avM.setField(\"%s\", [실수 시작, 끝], [허수 시작, 끝], [가로 칸, 세로 칸]); 를 먼저", PL.id, PL.id);
    Cx q[64]; int nq = listCx(pa, env, q, 64, "격자 값");
    int N = PL.nx * PL.ny;
    if (!strcmp(kind, "mandelbrot") || !strcmp(kind, "julia")) {   /* z ← z² + c · |z| > 2 면 벗어남 → 그때까지 센 수 */
        int jul = kind[0] == 'j';
        if (jul && nq != 2) RT(pa, "julia 는 [c, 최대 반복] 을 넣습니다 (예: [-0.8 + 0.156i, 200])");
        double mi = jul ? q[1].r : q[0].r;
        if (mi != floor(mi) || mi < 1 || mi > 100000) RT(pa, "최대 반복은 1 ~ 100000 의 정수입니다");
        for (int k = 0; k < N; k++) {
            Cx z0 = cellZ(k % PL.nx, k / PL.nx), z = jul ? z0 : CX(0, 0), cc = jul ? q[0] : z0; int it = 0;
            while (it < (int)mi && z.r * z.r + z.i * z.i <= 4) { z = cAdd(cMul(z, z), cc); it++; }
            PL.f[k] = z; PL.cnt[k] = it;
        }
        return;
    }
    if (!strcmp(kind, "newton")) {   /* 뉴턴 z ← z − p(z)/p'(z) · 값 = 닿은 근 · 수 = 걸린 반복 */
        if (nq < 2) RT(pa, "newton 에는 다항식 계수 (높은 차수부터 · 2개 이상) 를 넣습니다 — 예: [1, 0, 0, -1] = z³ − 1");
        Cx dp[64]; int d = nq - 1; for (int i = 0; i < d; i++) dp[i] = cMul(q[i], CX(d - i, 0));
        for (int k = 0; k < N; k++) {
            Cx z = cellZ(k % PL.nx, k / PL.nx); int it = 0;
            for (; it < 100; it++) {
                Cx dd = polyAt(dp, d, z); if (cAbs(dd) == 0) break;
                Cx st = cDivx(polyAt(q, nq, z), dd); z = cSub(z, st);
                if (cAbs(st) < 1e-12 * (1 + cAbs(z))) { it++; break; }
            }
            PL.f[k] = z; PL.cnt[k] = it;
        }
        return;
    }
    if (!strcmp(kind, "mobius") && nq != 4) RT(pa, "mobius 에는 [a, b, c, d] 를 넣습니다 ((az + b) / (cz + d))");
    if (!strcmp(kind, "poly") && nq < 1) RT(pa, "poly 에는 계수 (높은 차수부터) 를 넣습니다");
    for (int k = 0; k < N; k++) {
        Cx z = cellZ(k % PL.nx, k / PL.nx), r;
        if (!strcmp(kind, "z")) r = z;
        else if (!strcmp(kind, "poly")) r = polyAt(q, nq, z);
        else if (!strcmp(kind, "mobius")) { Cx d = cAdd(cMul(q[2], z), q[3]); r = d.r == 0 && d.i == 0 ? CX(INFINITY, 0) : cDivx(cAdd(cMul(q[0], z), q[1]), d); }
        else if (!strcmp(kind, "inv")) r = z.r == 0 && z.i == 0 ? CX(INFINITY, 0) : cDivx(CX(1, 0), z);
        else if (!strcmp(kind, "log")) r = z.r == 0 && z.i == 0 ? CX(-INFINITY, 0) : cLogx(z);
        else if (!strcmp(kind, "pow") || !strcmp(kind, "exp") || !strcmp(kind, "sqrt")) r = kind[0] == 'p' ? cPowx(z, q[0]) : kind[0] == 'e' ? cExpx(z) : cSqrtx(z);
        else RT(c, "격자 종류는 z · poly · pow · exp · log · sqrt · inv · mobius · mandelbrot · julia · newton 입니다 (받은 값: %s)", kind);
        PL.f[k] = r; PL.cnt[k] = 0;
    }
}
static void num(char *b, double x) {   /* CSV 숫자 — 17 자리 (다시 읽으면 같은 값) · 무한대는 inf */
    if (isinf(x)) strcpy(b, x > 0 ? "inf" : "-inf"); else if (isnan(x)) strcpy(b, "nan"); else snprintf(b, 32, "%.17g", x == 0 ? 0 : x);
}
int avm_stmt(Node *c, Env *env, int *st) {
    (void)st; const char *n = c->name;
    if (!strcmp(n, "setQuatroMode")) { JB_QMODE = 1; return 1; }   /* 한 번 켜면 끝까지 (끄는 명령 없음) */
    if (!strcmp(n, "setCompCoord") || !strcmp(n, "removeCompCoord")) {   /* 아이디로 평면을 만듦 (있으면 비움) · 지움 */
        char *id = evs(c->args.v[0], env);
        if (!*id || strlen(id) > 64) { free(id); RT(c->args.v[0], "복소평면 아이디는 1 ~ 64 글자입니다"); }
        Plane *q = planeFind(id);
        if (n[0] == 'r') {
            if (q) { viewWant(q->id, 0); planeClear(q); free(q->id); free(q); int k = 0; while (PLS[k] != q) k++; memmove(PLS + k, PLS + k + 1, sizeof(Plane *) * (size_t)(nPL - k - 1)); nPL--; }
            free(id); return 1;
        }
        if (q) { planeClear(q); free(id); return 1; }
        if (nPL >= 1000) { free(id); RT(c, "복소평면은 1000 개까지입니다"); }
        if (nPL == capPL) { capPL = capPL ? capPL * 2 : 8; PLS = jb_realloc(PLS, sizeof(Plane *) * (size_t)capPL); }
        q = calloc(1, sizeof(Plane)); q->id = id; PLS[nPL++] = q; return 1;
    }
    if (!strcmp(n, "setPath")) {   /* gph.setPath("p", "id", z = 경로, 색) — 경로를 꺾은선으로 (그림이라 늘 double) · 같은 id 면 바꿔 놓음 */
        Node **V = c->args.v;
        char *id = evs(V[1], env);
        if (!*id || strlen(id) > 64) { free(id); RT(V[1], "경로 id 는 1 ~ 64 글자입니다"); }
        int rgb = (c->args.n >= 5 && V[3]->argKey) ? (c->args.n > 5 ? argRGB(V[5], env) : -1) : c->args.n > 3 ? argRGB(V[3], env) : -1;
        int cv = c->args.n >= 5 && V[3]->argKey; int n = 0; Cx *z = pathPoints(V[2], cv ? V[3] : NULL, cv ? V[4] : NULL, env, &n);
        planeOf(V[0], env, V[0]); PL.seq++;
        int k = -1; for (int i = 0; i < PL.nph; i++) if (!strcmp(PL.ph[i].id, id)) k = i;
        if (k < 0) {
            if (PL.nph >= 10000) { free(id); free(z); RT(c, "경로는 평면마다 10000 개까지입니다"); }
            if (PL.nph == PL.capph) { PL.capph = PL.capph ? PL.capph * 2 : 4; PL.ph = jb_realloc(PL.ph, sizeof(PathG) * (size_t)PL.capph); }
            k = PL.nph++; PL.ph[k].id = id;
        } else { free(id); free(PL.ph[k].z); }
        PL.ph[k].z = z; PL.ph[k].n = n; PL.ph[k].rgb = rgb; PL.ph[k].closed = n > 2 && z[0].r == z[n - 1].r && z[0].i == z[n - 1].i;
        return 1;
    }
    if (!strcmp(n, "setVector")) {   /* gph.setVector([x1, y1], [x2, y2], "벡터 id", "평면 id", 색) — 같은 id 면 바꿔 놓음 */
        Node **V = c->args.v;
        Cx a = argXY(V[0], env, "벡터의 시작점"), b = argXY(V[1], env, "벡터의 끝점");
        char *id = evs(V[2], env);
        if (!*id || strlen(id) > 64) { free(id); RT(V[2], "벡터 id 는 1 ~ 64 글자입니다"); }
        int rgb = c->args.n > 4 ? argRGB(V[4], env) : -1;
        planeOf(V[3], env, V[3]); PL.seq++;
        int i = vecIx(cur, id);
        if (i >= 0) { free(id); PL.v[i].a = a; PL.v[i].b = b; PL.v[i].rgb = rgb; return 1; }
        if (PL.nv >= 100000) { free(id); RT(c, "벡터는 평면마다 100000 개까지입니다"); }
        if (PL.nv == PL.capv) { PL.capv = PL.capv ? PL.capv * 2 : 8; PL.v = jb_realloc(PL.v, sizeof(Vec) * (size_t)PL.capv); }
        PL.v[PL.nv++] = (Vec){id, a, b, rgb}; return 1;
    }
    planeOf(c->args.v[0], env, c->args.v[0]);
    Node **A = c->args.v + 1;
    PL.seq++;   /* 평면이 바뀜 → 열린 창은 다음 프레임에 한 번 다시 그림 */
    if (!strcmp(n, "setGrid")) {   /* 눈금: 100 픽셀 = 간격 하나 · 5 간격마다 굵은 선 */
        double g = evn(A[0], env);
        if (!(g > 0) || !isfinite(g)) RT(A[0], "눈금 간격은 0 보다 큰 수입니다 (받은 값: %g) — 100 픽셀이 간격 하나", g);
        PL.step = PL.stepI = g; graphsRefresh(cur, env); return 1;
    }
    if (!strcmp(n, "setGridAxis")) {   /* 축마다 눈금 간격: 가로 (실수축) · 세로 (허수축) */
        double gr = evn(A[0], env), gi = evn(A[1], env);
        if (!(gr > 0) || !isfinite(gr)) RT(A[0], "실수축 (가로) 눈금 간격은 0 보다 큰 수입니다 (받은 값: %g) — 100 픽셀이 간격 하나", gr);
        if (!(gi > 0) || !isfinite(gi)) RT(A[1], "허수축 (세로) 눈금 간격은 0 보다 큰 수입니다 (받은 값: %g) — 100 픽셀이 간격 하나", gi);
        PL.step = gr; PL.stepI = gi; graphsRefresh(cur, env); return 1;
    }
    if (!strcmp(n, "setZoom")) {   /* 창 확대: 2 = 두 배 크게 · 0.5 = 절반 (점 · 벡터 값은 그대로 · 그래프는 그 배율로 다시 계산) */
        double z = evn(A[0], env);
        if (!(z > 0) || !isfinite(z) || z < 1e-4 || z > 1e4) RT(A[0], "확대 배율은 0.0001 ~ 10000 입니다 (받은 값: %g) — 1 = 그대로 · 2 = 두 배", z);
        PL.zoom = z; graphsRefresh(cur, env); return 1;
    }
    if (!strcmp(n, "setFuncDisplayed")) {   /* gph.setFuncDisplayed("p", axisY=f(x, a, b)); — 지금 배율로 계산해 둠 (배율 · 눈금이 바뀌면 다시) */
        Graph *gr = NULL; for (int i = 0; i < PL.ng; i++) if (PL.g[i].key == A[0]) gr = &PL.g[i];
        if (!gr) {
            if (PL.ng >= 256) RT(c, "그래프는 평면마다 256 개까지입니다 — gph.clearFuncs(\"%s\"); 로 지웁니다", PL.id);
            if (PL.ng == PL.capg) { PL.capg = PL.capg ? PL.capg * 2 : 4; PL.g = jb_realloc(PL.g, sizeof(Graph) * (size_t)PL.capg); }
            static const int PAL[] = {0x4fc3f7, 0x81c784, 0xffb74d, 0xe57373, 0xba68c8, 0xfff176};
            gr = &PL.g[PL.ng]; memset(gr, 0, sizeof *gr); gr->key = A[0]; gr->rgb = PAL[PL.ng % 6]; PL.ng++;
        }
        gr->env = env; gr->eid = env->id;
        graphSample(cur, gr, A[0], env); return 1;
    }
    if (!strcmp(n, "setDomainColor")) {   /* gph.setDomainColor("p", axisZ=f(z), 칸 픽셀) — 평면 전체를 w = f(z) 의 색으로 (배율 · 눈금이 바뀌면 다시) */
        int cell = 2;
        if (c->args.n > 2) { double cd = evn(A[1], env); if (!(cd >= 1 && cd <= 16) || cd != floor(cd)) RT(A[1], "도메인 컬러링의 칸 크기는 1 ~ 16 픽셀 (정수) 입니다 (받은 값: %g) — 작을수록 곱고 느림", cd); cell = (int)cd; }
        PL.dom.cell = cell; PL.dom.key = A[0]; PL.dom.env = env; PL.dom.eid = env->id;
        domSample(cur, A[0], env); return 1;
    }
    if (!strcmp(n, "clearDomainColor")) { free(PL.dom.px); PL.dom.px = NULL; PL.dom.key = NULL; return 1; }
    if (!strcmp(n, "clearFuncs")) { for (int i = 0; i < PL.ng; i++) free(PL.g[i].xy); PL.ng = 0; return 1; }
    if (!strcmp(n, "removeVector")) {
        char *id = evs(A[0], env); int i = vecIx(cur, id);
        if (i < 0) { char t[80]; snprintf(t, sizeof t, "%s", id); free(id); RT(A[0], "복소평면 '%s' 에 벡터 '%s' 이(가) 없습니다", PL.id, t); }
        free(id); free(PL.v[i].id); memmove(PL.v + i, PL.v + i + 1, sizeof(Vec) * (size_t)(PL.nv - i - 1)); PL.nv--; return 1;
    }
    if (!strcmp(n, "clearVectors")) { for (int i = 0; i < PL.nv; i++) free(PL.v[i].id); PL.nv = 0; return 1; }
    if (!strcmp(n, "removePath")) {
        char *id = evs(A[0], env); int k = -1; for (int i = 0; i < PL.nph; i++) if (!strcmp(PL.ph[i].id, id)) k = i;
        if (k < 0) { char t[80]; snprintf(t, sizeof t, "%s", id); free(id); RT(A[0], "복소평면 '%s' 에 경로 '%s' 이(가) 없습니다", PL.id, t); }
        free(id); free(PL.ph[k].id); free(PL.ph[k].z); memmove(PL.ph + k, PL.ph + k + 1, sizeof(PathG) * (size_t)(PL.nph - k - 1)); PL.nph--; return 1;
    }
    if (!strcmp(n, "clearPaths")) { for (int i = 0; i < PL.nph; i++) { free(PL.ph[i].id); free(PL.ph[i].z); } PL.nph = 0; return 1; }
    if (!strcmp(n, "showCompCoord") || !strcmp(n, "hideCompCoord")) { viewWant(PL.id, n[0] == 's'); return 1; }
    if (!strcmp(n, "setPoint")) {
        char *nm = evs(A[0], env); Cx z = argCx(A[1], env, "점의 자리");
        if (!*nm || strlen(nm) > 64) { free(nm); RT(A[0], "점 이름은 1 ~ 64 글자입니다"); }
        int i = ptIx(nm);
        if (i >= 0) { PL.p[i].z = z; free(nm); return 1; }
        if (PL.np >= 100000) { free(nm); RT(c, "점은 100000 개까지입니다"); }
        if (PL.np == PL.cap) { PL.cap = PL.cap ? PL.cap * 2 : 16; PL.p = jb_realloc(PL.p, sizeof(Pt) * (size_t)PL.cap); }
        PL.p[PL.np].name = nm; PL.p[PL.np].z = z; PL.np++; return 1;
    }
    if (!strcmp(n, "removePoint")) {
        char *nm = evs(A[0], env); int i = ptIx(nm); free(nm);
        if (i >= 0) { free(PL.p[i].name); memmove(PL.p + i, PL.p + i + 1, sizeof(Pt) * (size_t)(PL.np - i - 1)); PL.np--; }
        return 1;
    }
    if (!strcmp(n, "clearPoints")) { for (int i = 0; i < PL.np; i++) free(PL.p[i].name); PL.np = 0; return 1; }
    if (!strcmp(n, "mapPoints")) {
        char *op = evs(A[0], env); Cx w = argCx(A[1], env, "사상의 값");
        static const char *OPS[] = {"add", "mul", "pow", "inv", "conj", "exp", "log", "sqrt"}; int okop = 0;
        for (size_t q = 0; q < sizeof OPS / sizeof *OPS; q++) if (!strcmp(op, OPS[q])) okop = 1;
        if (!okop) { char m[80]; snprintf(m, sizeof m, "%s", op); free(op); RT(A[0], "사상은 add · mul · pow · inv · conj · exp · log · sqrt 입니다 (받은 값: %s)", m); }
        for (int i = 0; i < PL.np; i++) PL.p[i].z = mapOne(op, PL.p[i].z, w, c);
        free(op); return 1;
    }
    if (!strcmp(n, "rotatePoints")) {   /* 가운데를 축으로 각도 (도) 만큼 = (z − o)·e^{iθ} + o */
        Cx r = unitDeg(evn(A[0], env)), o = argCx(A[1], env, "회전 가운데");
        for (int i = 0; i < PL.np; i++) PL.p[i].z = cAdd(cMul(cSub(PL.p[i].z, o), r), o);
        return 1;
    }
    if (!strcmp(n, "mobiusPoints")) {
        Cx m[4]; for (int k = 0; k < 4; k++) m[k] = argCx(A[k], env, "뫼비우스 계수");
        if (cAbs(cSub(cMul(m[0], m[3]), cMul(m[1], m[2]))) == 0) RT(c, "뫼비우스 계수는 ad − bc ≠ 0 이어야 합니다 (0 이면 모든 점이 한 점으로)");
        for (int i = 0; i < PL.np; i++) PL.p[i].z = mobius(PL.p[i].z, m, c);
        return 1;
    }
    if (!strcmp(n, "setField")) {
        Cx a[4]; double r[2], im[2], sz[2];
        for (int k = 0; k < 3; k++) {
            int m = listCx(A[k], env, a, 4, "격자 범위");
            if (m != 2) RT(A[k], "%s 은(는) 숫자 두 개입니다", k == 0 ? "실수 범위 [시작, 끝]" : k == 1 ? "허수 범위 [시작, 끝]" : "칸 수 [가로, 세로]");
            double *t = k == 0 ? r : k == 1 ? im : sz; t[0] = a[0].r; t[1] = a[1].r;
        }
        if (sz[0] != floor(sz[0]) || sz[1] != floor(sz[1]) || sz[0] < 1 || sz[1] < 1 || sz[0] * sz[1] > 4000000) RT(A[2], "칸 수는 1 이상의 정수 · 모두 합쳐 4000000 칸까지입니다");
        if (!(r[0] < r[1]) || !(im[0] < im[1])) RT(c, "범위는 [작은 값, 큰 값] 입니다");
        free(PL.f); free(PL.cnt);
        PL.nx = (int)sz[0]; PL.ny = (int)sz[1]; PL.re0 = r[0]; PL.re1 = r[1]; PL.im0 = im[0]; PL.im1 = im[1];
        PL.f = calloc((size_t)PL.nx * PL.ny, sizeof(Cx)); PL.cnt = calloc((size_t)PL.nx * PL.ny, sizeof(int)); PL.gon = 1;
        for (int k = 0; k < PL.nx * PL.ny; k++) PL.f[k] = cellZ(k % PL.nx, k / PL.nx);
        return 1;
    }
    if (!strcmp(n, "fillField")) { char *k = evs(A[0], env); fillField(k, A[1], env, c); free(k); return 1; }
    if (!strcmp(n, "exportField")) {
        if (!PL.gon) RT(c, "복소평면 '%s' 에 격자가 없습니다 — avM.setField(\"%s\", …); 를 먼저", PL.id, PL.id);
        char *path = evs(A[0], env);
        size_t cap = (size_t)PL.nx * PL.ny * 120 + 64, L = 0; char *b = malloc(cap);
        L += (size_t)sprintf(b, "ix,iy,re,im,f_re,f_im,abs,arg,count\n");
        for (int k = 0; k < PL.nx * PL.ny; k++) {
            Cx z = cellZ(k % PL.nx, k / PL.nx), f = PL.f[k]; char s[6][32];
            num(s[0], z.r); num(s[1], z.i); num(s[2], f.r); num(s[3], f.i); num(s[4], cAbs(f)); num(s[5], atan2(f.i, f.r) * 180 / M_PI);
            if (L + 300 > cap) { cap *= 2; b = jb_realloc(b, cap); }
            L += (size_t)sprintf(b + L, "%d,%d,%s,%s,%s,%s,%s,%s,%d\n", k % PL.nx, k / PL.nx, s[0], s[1], s[2], s[3], s[4], s[5], PL.cnt[k]);
        }
        int ok = rt_write_text(path, b); free(b);
        if (!ok) { char m[300]; snprintf(m, sizeof m, "%s", path); free(path); RT(c, "'%s' 에 쓸 수 없습니다 (프로젝트 안의 경로)", m); }
        free(path); return 1;
    }
    return 0;
}
static Value residueQuery(Node *e, Env *env);
static Value countZerosQuery(Node *e, Env *env);
static int contSym(Node *e, Env *env, double x0, int *ok);
Value avm_query(Node *e, Env *env) {
    if (!strcmp(e->name, "residue")) return residueQuery(e, env);
    if (!strcmp(e->name, "countZeros")) return countZerosQuery(e, env);
    if (!strcmp(e->name, "formula")) return sym_formula(e->args.v[0], env);
    if (!strcmp(e->name, "coefs")) return sym_coefs(e->args.v[0], env);
    if (!strcmp(e->name, "isContinuous")) {   /* avM.isContinuous(axisY=f(x, a), x0) → 1 = x0 에서 연속 */
        double x0 = evn(e->args.v[1], env);
        int ok, r = contSym(e->args.v[0], env, x0, &ok);
        if (!ok) { Smp S; smpOpen(&S, e->args.v[0], env); r = contAt(&S, x0); smpClose(&S); }
        return v_num(r);
    }
    const char *n = e->name;
    if (JB_QMODE && !strcmp(n, "roots")) { CQ q[257]; int m = listCq(e->args.v[0], env, q, 257, "다항식 계수"); return rootsQ(q, m, e); }
    if (JB_QMODE && (!strcmp(n, "conj") || !strcmp(n, "exp") || !strcmp(n, "log") || !strcmp(n, "sqrt") || !strcmp(n, "arg"))) {   /* 256 비트 */
        CQ z = argCq(e->args.v[0], env, n);
        if (!strcmp(n, "arg")) return v_qd(q_atan2(z.i, z.r, 1));
        if (!strcmp(n, "log") && z.r.c == 0 && z.i.c == 0) RT(e, "log 0 은 없습니다");
        return cqVal(n[0] == 'c' ? cqConj(z) : n[0] == 'e' ? cqExp(z) : n[0] == 'l' ? cqLog(z) : cqSqrt(z));
    }
    if (JB_QMODE && !strcmp(n, "polar")) { CQ r = argCq(e->args.v[0], env, "polar 의 크기"), t = argCq(e->args.v[1], env, "polar 의 각도"); return cqVal(CQv(q_mul(r.r, q_cos(t.r, 1)), q_mul(r.r, q_sin(t.r, 1)))); }
    if (!strcmp(n, "roots")) { Cx q[257]; int m = listCx(e->args.v[0], env, q, 257, "다항식 계수"); return roots(q, m, e); }
    if (!strcmp(n, "conj") || !strcmp(n, "exp") || !strcmp(n, "log") || !strcmp(n, "sqrt") || !strcmp(n, "arg")) {
        Cx z = argCx(e->args.v[0], env, n);
        if (!strcmp(n, "arg")) return v_num(atan2(z.i, z.r) * 180 / M_PI);
        if (!strcmp(n, "log") && z.r == 0 && z.i == 0) RT(e, "log 0 은 없습니다");
        return cxVal(n[0] == 'c' ? cConj(z) : n[0] == 'e' ? cExpx(z) : n[0] == 'l' ? cLogx(z) : cSqrtx(z));
    }
    if (!strcmp(n, "polar")) { double r = evn(e->args.v[0], env); Cx u = unitDeg(evn(e->args.v[1], env)); return cxVal(CX(r * u.r, r * u.i)); }
    planeOf(e->args.v[0], env, e->args.v[0]);
    Node **A = e->args.v + 1;
    if (!strcmp(n, "hasVector")) { char *nm = evs(A[0], env); int h = vecIx(cur, nm) >= 0; free(nm); return v_num(h); }
    if (!strcmp(n, "vectorCount")) return v_num(PL.nv);
    if (!strcmp(n, "zoom")) return v_num(PL.zoom > 0 ? PL.zoom : 1);
    if (!strcmp(n, "funcCount")) return v_num(PL.ng);
    if (!strcmp(n, "pathCount")) return v_num(PL.nph);
    if (!strcmp(n, "domainColorAt")) {   /* gph.domainColorAt("p", z) → "#rrggbb" (도메인 컬러링의 그 점 색 · 없거나 칠한 범위 밖이면 "") */
        Value zv = ev(A[0], env); Cx z = cxOf(zv, A[0], "domainColorAt 의 점"); v_free(&zv);
        if (!PL.dom.px) return v_str("");
        int c = PL.dom.cell > 0 ? PL.dom.cell : 2;
        double px = z.r * PL.dom.sx + DOMW / 2.0, py = DOMH / 2.0 - z.i * PL.dom.si;
        int ix = (int)floor(px / c), iy = (int)floor(py / c);
        if (!(px >= 0 && py >= 0) || ix >= PL.dom.w || iy >= PL.dom.h) return v_str("");
        char t[8]; snprintf(t, sizeof t, "#%06x", PL.dom.px[(size_t)iy * PL.dom.w + ix]); return v_str(t);
    }
    if (!strcmp(n, "hasPoint")) { char *nm = evs(A[0], env); int h = ptIx(nm) >= 0; free(nm); return v_num(h); }
    if (!strcmp(n, "pointCount")) return v_num(PL.np);
    if (!strcmp(n, "point") || !strcmp(n, "angle")) {
        char *nm = evs(A[0], env); Cx z = ptOf(nm, A[0])->z; free(nm);
        return n[0] == 'p' ? cxVal(z) : v_num(atan2(z.i, z.r) * 180 / M_PI);
    }
    if (!strcmp(n, "dist")) {
        char *a = evs(A[0], env), *b = evs(A[1], env); Cx za = ptOf(a, A[0])->z, zb = ptOf(b, A[1])->z; free(a); free(b);
        return v_num(cAbs(cSub(za, zb)));
    }
    if (!strcmp(n, "fieldWidth") || !strcmp(n, "fieldHeight")) return v_num(!PL.gon ? 0 : n[4] == 'W' ? PL.nx : PL.ny);
    if (!strcmp(n, "fieldAt") || !strcmp(n, "fieldCount") || !strcmp(n, "fieldZ")) {
        int ix, iy, k = gridIx(e, A, env, &ix, &iy);
        return !strcmp(n, "fieldAt") ? cxVal(PL.f[k]) : !strcmp(n, "fieldZ") ? cxVal(cellZ(ix, iy)) : v_num(PL.cnt[k]);
    }
    RT(e, "advMath 에 '%s' 값이 없습니다", n);
    return v_num(0);
}

/* ───────── 4. 기호 미분 · 극한 (dfc · lim · avM.formula · avM.coefs · 0.11.1) ─────────
 *   식 (Node) → 기호 나무 (Sym): 숫자 · x · 다른 변수 (그때 값으로 계산) · + − × ÷ ** · 수학 함수
 *   · 사용자 함수는 몸통이 returnVal 하나면 그 식을 펼침 (매개변수 = 넣은 식) · dynFunc 는 지금 몸통을 펼침
 *   · 미분: 규칙대로 (곱 · 몫 · 연쇄 · 거듭제곱) → 정리 (숫자 모음 · 0 · 1 · 같은 항 합침)
 *   · 값: 그때의 x 와 다른 변수 값으로 계산 · 식: avM.formula · 다항식이면 계수: avM.coefs
 *   · 극한: 다항식 · 유리식은 차수로 (정확히) · 그 밖은 x → c 를 10^-k 로 다가가며 (수치) */
enum { SY_N, SY_X, SY_V, SY_PI, SY_ADD, SY_MUL, SY_POW, SY_FN, SY_U };   /* SY_U: 부정적분의 치환 변수 (잠깐만 씀) */   /* SY_ADD · SY_MUL = 두 항 (a + b · a × b) · 뺄셈 = a + (−1 × b) · 나눗셈 = a × b^−1 */
enum { F_SIN, F_COS, F_TAN, F_ASIN, F_ACOS, F_ATAN, F_SINR, F_COSR, F_TANR, F_ASINR, F_ACOSR, F_ATANR, F_SQRT, F_LN, F_LOG10, F_ABS,
       F_SINH, F_COSH, F_TANH, F_ASINH, F_ACOSH, F_ATANH, F_GAMMA, F_LNGAM, F_ERF, F_ERFC, F_NF, F_RT = F_NF, F_POLY };   /* F_POLY = polygamma(n, u) · n 은 v 에 (0 = digamma) */   /* F_RT = rt(u, n) · n (상수) 은 v 에 */
static const char *FNM[F_NF + 2] = {"sin", "cos", "tan", "asin", "acos", "atan", "sinRad", "cosRad", "tanRad", "asinRad", "acosRad", "atanRad", "sqrt", "ln", "log10", "abs", "sinh", "cosh", "tanh", "asinh", "acosh", "atanh", "gamma", "lnGamma", "erf", "erfc", "rt", "polygamma"};
static double symMath(int f, double u, double v) { double xs[2] = {u, v}; if (f == F_POLY) { xs[0] = v; xs[1] = u; } return math_call(FNM[f], xs); }
typedef struct Sym { int k, f; double v; struct Sym *a, *b; Node *n, *cn; int dyn; struct Sym *nx; Q256 qv; int hq; } Sym;   /* hq: SY_N 의 quatro 값 qv (avM.setQuatroMode · double 과 다를 때만) */   /* SY_V: n = 변수 노드 · 계산할 환경: dyn ≥ 0 = dynFunc 의 환경 (SYE) · cn = 펼친 함수를 부른 노드 (그 함수의 파일 · 라이브러리) · 둘 다 없으면 부른 곳 */
static _Thread_local Sym *SYA;   /* 만든 것 모두 (한 번에 놓음) */
static _Thread_local Env **SYE; static _Thread_local int nSYE;   /* dynFunc 의 환경 (펼칠 때 적어 둠) */
static Sym *sy(int k) { Sym *s = jb_calloc(sizeof(Sym)); s->k = k; s->nx = SYA; SYA = s; return s; }
static Sym *syN(double v) { Sym *s = sy(SY_N); s->v = v; return s; }
int JB_QMODE;   /* avM.setQuatroMode() — 한 번 켜면 끝까지 (되돌릴 수 없음): dfc · lim · solve · taylor · tagn · tagnVal · ode · odeSystem · A \ b 를 256 비트로 */
static Q256 syq(Sym *s) { return s->hq ? s->qv : q_d(s->v); }
static Sym *syNQ(double v, Q256 q) { Sym *s = syN(v); if (JB_QMODE && q.c == 1 && q_cmp(q, q_d(v)) != 0) { s->qv = q; s->hq = 1; } return s; }
static int qIs(Q256 q, double v) { return q_cmp(q, q_d(v)) == 0; }
static Sym *syB(int k, Sym *a, Sym *b) { Sym *s = sy(k); s->a = a; s->b = b; return s; }
static Sym *syF(int f, Sym *a) { Sym *s = sy(SY_FN); s->f = f; s->a = a; return s; }
static void syFreeAll(void) { while (SYA) { Sym *n = SYA->nx; free(SYA); SYA = n; } free(SYE); SYE = NULL; nSYE = 0; }
static Sym *syE(void) { return syNQ(M_E, q_exp(q_d(1))); }   /* e */
static int syHasX(Sym *s) { if (!s) return 0; if (s->k == SY_X) return 1; return syHasX(s->a) || syHasX(s->b); }
static int syIsN(Sym *s, double v) { return s->k == SY_N && s->v == v; }
static int syEq(Sym *a, Sym *b) {
    if (a->k != b->k) return 0;
    switch (a->k) {
    case SY_N: return a->v == b->v;
    case SY_X: case SY_PI: case SY_U: return 1;
    case SY_V: return a->n->name == b->n->name && a->cn == b->cn && a->dyn == b->dyn;
    case SY_FN: return a->f == b->f && a->v == b->v && syEq(a->a, b->a);
    default: return syEq(a->a, b->a) && syEq(a->b, b->b);
    }
}
/* ── 식 → 기호 ── */
static _Thread_local int SY_SOFT, SY_FAILED;   /* SY_SOFT = 펼칠 수 없어도 멈추지 않고 SY_FAILED (연속 판별이 기호로 해 볼 때) */
#define SYERR(at, ...) do { if (SY_SOFT) { SY_FAILED = 1; return syN(NAN); } RT(at, __VA_ARGS__); } while (0)
typedef struct { const char *nm; Sym *s; } SyBind;   /* 펼친 함수의 매개변수 */
Env *rt_fn_base(Node *c, Env *env);
int rt_dyn_parts(Node *c, Env *env, Node **decl, Node **body, Env **denv);
static Sym *syOf(Node *e, Env *env, SyBind *bd, int nbd, Node *cn, int dyn, int depth);
static Sym *syNest(Node *e, Env *env, SyBind *bd, int nbd, Node *cn, int dyn, int depth);
static Sym *sumSym(Node *e, Env *env, SyBind *bd, int nbd, Node *cn, int dyn, int depth);
static Sym *syPart(Node *e, Env *env);
static Sym *sySimp(Sym *s); static double syEv(Sym *s, double x, Env *env, Node *at);
static Q256 qFnOf(int f, Q256 u, double nv);
static Sym *syInline(Node *c, Env *env, Node *body, const char **pn, int np, Node *bcn, int bdyn, SyBind *bd, int nbd, Node *cn, int dyn, int depth) {
    if (depth > 40) SYERR(c, "dfc · lim: 함수가 너무 깊게 서로 부릅니다 (40 단계) — 자기 자신을 부르는 함수는 식으로 펼칠 수 없습니다");
    SyBind nb[32]; if (np > 32) SYERR(c, "dfc · lim: 매개변수가 32 개보다 많은 함수는 펼치지 않습니다");
    for (int i = 0; i < np; i++) { nb[i].nm = pn[i]; nb[i].s = i < c->args.n ? syOf(c->args.v[i], env, bd, nbd, cn, dyn, depth + 1) : syN(0); }
    return syOf(body, env, nb, np, bcn, bdyn, depth + 1);
}
static Sym *syOf(Node *e, Env *env, SyBind *bd, int nbd, Node *cn, int dyn, int depth) {
    switch (e->k) {
    case N_NUM: if (e->cpx) SYERR(e, "dfc · lim 은 실수 식만 다룹니다 (허수 %s)", e->raw);
        if (JB_QMODE) { int ok; Q256 q = q_parse(e->str ? e->str : e->raw, &ok); return ok ? syNQ(e->num, q) : syN(e->num); }   /* 0.1 은 글자에서 바로 */
        return syN(e->num);
    case N_BOOL: return syN(e->num);
    case N_ID: {
        for (int i = nbd - 1; i >= 0; i--) if (!strcmp(bd[i].nm, e->name)) return bd[i].s;
        if (!strcmp(e->name, "x") && !cn && dyn < 0) return sy(SY_X);   /* 맨 바깥 식의 x = 미분 · 극한의 변수 */
        Sym *s = sy(SY_V); s->n = e; s->cn = cn; s->dyn = dyn; return s;
    }
    case N_UN:
        if (e->op == '-') return syB(SY_MUL, syN(-1), syOf(e->a, env, bd, nbd, cn, dyn, depth));
        if (e->op == '+') return syOf(e->a, env, bd, nbd, cn, dyn, depth);
        break;
    case N_BIN: {
        Sym *a = syOf(e->a, env, bd, nbd, cn, dyn, depth), *b = syOf(e->b, env, bd, nbd, cn, dyn, depth);
        switch (e->op) {
        case '+': return syB(SY_ADD, a, b);
        case '-': return syB(SY_ADD, a, syB(SY_MUL, syN(-1), b));
        case '*': return syB(SY_MUL, a, b);
        case '/': return syB(SY_MUL, a, syB(SY_POW, b, syN(-1)));
        case 'P': return syB(SY_POW, a, b);
        }
        SYERR(e, "dfc · lim 은 + − × ÷ ** 와 수학 함수로 된 식만 다룹니다 (연산 '%c' 는 미분할 수 없음)", e->op == '%' ? '%' : e->op);
    }
    case N_CALL: {
        if (e->symQ == 1 || e->symQ == 11 || e->symQ == 12) return syNest(e, env, bd, nbd, cn, dyn, depth);   /* 식 안의 dfc · itg */
        if (e->symQ == 16 || e->symQ == 17) return sumSym(e, env, bd, nbd, cn, dyn, depth);
        if (e->isMath) {
            if (!strcmp(e->name, "pi")) return sy(SY_PI);
            if (!strcmp(e->name, "rt") && e->args.n == 2) {   /* rt(u, n): n 은 x 가 없는 수 (그때 값) · 2 = sqrt */
                Sym *ns = sySimp(syOf(e->args.v[1], env, bd, nbd, cn, dyn, depth));
                if (syHasX(ns)) SYERR(e->args.v[1], "rt(u, n) 의 n 에는 x 를 쓸 수 없습니다 (x 를 지수로 쓰려면 u ** (1 / n))");
                double n = syEv(ns, 0, env, e); if (!isfinite(n) || n == 0) SYERR(e->args.v[1], "rt 의 n 은 0 이 아닌 수입니다");
                Sym *u = syOf(e->args.v[0], env, bd, nbd, cn, dyn, depth);
                if (n == 2) return syF(F_SQRT, u);
                if (n == 1) return u;
                Sym *r = syF(F_RT, u); r->v = n; return r;
            }
            if (!strcmp(e->name, "pow") && e->args.n == 2) return syB(SY_POW, syOf(e->args.v[0], env, bd, nbd, cn, dyn, depth), syOf(e->args.v[1], env, bd, nbd, cn, dyn, depth));
            if (!strcmp(e->name, "digamma") || !strcmp(e->name, "polygamma")) {
                int two = e->args.n == 2; double n = 0;
                if (two) { Sym *ns = sySimp(syOf(e->args.v[0], env, bd, nbd, cn, dyn, depth)); if (syHasX(ns)) SYERR(e->args.v[0], "polygamma(n, u) 의 n 에는 x 를 쓸 수 없습니다"); n = syEv(ns, 0, env, e); }
                Sym *r = syF(F_POLY, syOf(e->args.v[two], env, bd, nbd, cn, dyn, depth)); r->v = n; return r;
            }
            for (int f = 0; f < F_NF; f++) if (!strcmp(e->name, FNM[f]) && e->args.n == 1) return syF(f, syOf(e->args.v[0], env, bd, nbd, cn, dyn, depth));
            SYERR(e, "%s(…) 은(는) 미분할 수 없습니다 (계단 · 무작위 · 최대 최소는 매끄럽지 않음) — dfc · lim 은 sin · cos · tan · asin · … · sqrt · rt · ln · log10 · abs · pow · pi · sinh … · gamma · erf 와 사칙연산", e->name);
        }
        if (e->target == M_DYN) {
            Node *decl, *body; Env *de;
            if (!rt_dyn_parts(e, env, &decl, &body, &de)) SYERR(e, "dynFunc '%s' 에 아직 식이 없습니다", e->name);
            const char *pn[32]; int np = decl->nparams < 32 ? decl->nparams : 32; for (int i = 0; i < np; i++) pn[i] = decl->params[i].name;
            SYE = jb_realloc(SYE, sizeof(Env *) * (size_t)(nSYE + 1)); SYE[nSYE++] = de;
            return syInline(e, env, body, pn, np, NULL, nSYE - 1, bd, nbd, cn, dyn, depth);
        }
        if (e->tdef && e->target == M_USER) {
            Node *d = e->tdef;
            if (d->body.n != 1 || d->body.v[0]->k != N_CALL || !d->body.v[0]->name || strcmp(d->body.v[0]->name, "return") || d->body.v[0]->args.n != 1)
                SYERR(e, "함수 '%s' 은(는) 식으로 펼칠 수 없어 미분할 수 없습니다 — 몸통이 returnVal(식); 한 줄인 함수 · dynFunc 만 (반복문 · 여러 문장은 안 됨)", e->name);
            const char *pn[32]; int np = d->nparams < 32 ? d->nparams : 32; for (int i = 0; i < np; i++) pn[i] = d->params[i].name;
            return syInline(e, env, d->body.v[0]->args.v[0], pn, np, e, -1, bd, nbd, cn, dyn, depth);
        }
        SYERR(e, "'%s' 은(는) 식으로 펼칠 수 없어 미분할 수 없습니다 (라이브러리 · 메서드 · 함수 값)", e->name ? e->name : "?");
    }
    default: break;
    }
    SYERR(e, "dfc · lim 은 숫자 식만 다룹니다 (이 꼴은 식으로 바꿀 수 없음)");
    return NULL;
}
static Sym *syRepX(Sym *s, Sym *r) { if (!s) return NULL; if (s->k == SY_X) return r; if (!syHasX(s)) return s; Sym *t = sy(s->k), *keep = t->nx; *t = *s; t->nx = keep; t->a = syRepX(s->a, r); t->b = syRepX(s->b, r); return t; }
/* ── 정리: 숫자 모음 · 0 · 1 · 같은 항 합침 ── */
static Sym *sySimp(Sym *s);
static int addTerms(Sym *s, Sym **t, int n, int max) { if (s->k == SY_ADD) { n = addTerms(s->a, t, n, max); return addTerms(s->b, t, n, max); } if (n < max) t[n++] = s; return n; }
static int mulFacs(Sym *s, Sym **t, int n, int max) { if (s->k == SY_MUL) { n = mulFacs(s->a, t, n, max); return mulFacs(s->b, t, n, max); } if (n < max) t[n++] = s; return n; }
static void splitCoefQ(Sym *s, double *c, Q256 *cq, Sym **rest) {   /* 3 × a × x → 3 · (a × x) · cq = quatro 로 (setQuatroMode) */
    Sym *f[64]; int n = mulFacs(s, f, 0, 64); double k = 1; Q256 kq = q_d(1); Sym *r = NULL;
    for (int i = 0; i < n; i++) { if (f[i]->k == SY_N) { k *= f[i]->v; if (JB_QMODE) kq = q_mul(kq, syq(f[i])); } else r = r ? syB(SY_MUL, r, f[i]) : f[i]; }
    *c = k; if (cq) *cq = JB_QMODE ? kq : q_d(k); *rest = r;
}
static void splitCoef(Sym *s, double *c, Sym **rest) { splitCoefQ(s, c, NULL, rest);
}
static Sym *sySimp(Sym *s) {
    switch (s->k) {
    case SY_N: case SY_X: case SY_V: case SY_PI: return s;
    case SY_FN: {
        Sym *a = sySimp(s->a);
        if (a->k == SY_N) {   /* 깔끔한 값만 숫자로 (sqrt(4) = 2 · sin(0) = 0 · rt(8, 3) = 2) */
            double v = symMath(s->f, a->v, s->v);
            if (isfinite(v) && (v == round(v) || s->f == F_ABS)) {
                if (!JB_QMODE) return syN(v);
                Q256 qv = qFnOf(s->f, syq(a), s->v);   /* setQuatroMode: 256 비트로도 깔끔할 때만 (ln(2.718281828459045) 는 1 − 8.3e-17) */
                if (s->f == F_ABS || q_isint(qv)) return syNQ(v, qv);
            }
        }
        if (a == s->a) return s;
        Sym *r = syF(s->f, a); r->v = s->v; return r;
    }
    case SY_POW: {
        Sym *a = sySimp(s->a), *b = sySimp(s->b);
        if (syIsN(b, 0)) return syN(1);
        if (syIsN(b, 1)) return a;
        if (syIsN(a, 0) && b->k == SY_N && b->v > 0) return syN(0);
        if (syIsN(a, 1)) return syN(1);
        if (a->k == SY_N && b->k == SY_N) { double v = pow(a->v, b->v); if (isfinite(v)) return JB_QMODE ? syNQ(v, q_pow(syq(a), syq(b))) : syN(v); }
        if (a->k == SY_POW && b->k == SY_N && a->b->k == SY_N && (b->v == round(b->v))) return sySimp(syB(SY_POW, a->a, syN(a->b->v * b->v)));   /* (u^2)^3 = u^6 (정수 지수만) */
        if (b->k == SY_N && b->v == round(b->v) && b->v >= 2 && fmod(b->v, 2) == 0 && a->k == SY_FN && a->f == F_SQRT) return sySimp(syB(SY_POW, a->a, syN(b->v / 2)));   /* (√u)^2 = u */
        if (b->k == SY_N && b->v == round(b->v) && fabs(b->v) <= 64 && a->k == SY_MUL) {   /* (k f g)^n = k^n f^n g^n (정수 지수만) */
            Sym *f[64]; int n = mulFacs(a, f, 0, 64); Sym *r = NULL;
            for (int i = 0; i < n; i++) { Sym *q = sySimp(syB(SY_POW, f[i], b)); r = r ? syB(SY_MUL, r, q) : q; }
            return sySimp(r);
        }
        return syB(SY_POW, a, b);
    }
    case SY_MUL: {
        Sym *f[64]; int n = mulFacs(s, f, 0, 64); double k = 1; Q256 kq = q_d(1);
        Sym *g[64]; double e[64]; Q256 eq[64]; int m = 0;   /* 같은 밑끼리 지수를 더함: x × x = x^2 (setQuatroMode 면 지수도 256 비트로 더함) */
        for (int i = 0; i < n; i++) {
            Sym *t = sySimp(f[i]);
            if (t->k == SY_MUL) { Sym *f2[64]; int n2 = mulFacs(t, f2, 0, 64); for (int j = 0; j < n2 && n < 64; j++) f[n++] = f2[j]; continue; }
            if (t->k == SY_N) { k *= t->v; if (JB_QMODE) kq = q_mul(kq, syq(t)); continue; }
            Sym *base = t; double ex = 1; Q256 exq = q_d(1); Sym *symEx = NULL;
            if (t->k == SY_POW) { if (t->b->k == SY_N) { base = t->a; ex = t->b->v; exq = syq(t->b); } else symEx = t->b; }
            int j = -1; if (!symEx) for (int q = 0; q < m; q++) if (g[q] && syEq(g[q], base)) { j = q; break; }
            if (j >= 0) { e[j] += ex; eq[j] = q_add(eq[j], exq); if (JB_QMODE) e[j] = q_tod(eq[j]); }
            else if (m < 64) { g[m] = symEx ? t : base; e[m] = symEx ? 1 : ex; eq[m] = symEx ? q_d(1) : exq; m++; }
        }
        if (k == 0) return syN(0);
        Sym *r = NULL;
        for (int q = 0; q < m; q++) { if (JB_QMODE ? eq[q].c == 0 : e[q] == 0) continue; Sym *t = (JB_QMODE ? qIs(eq[q], 1) : e[q] == 1) ? g[q] : sySimp(syB(SY_POW, g[q], JB_QMODE ? syNQ(e[q], eq[q]) : syN(e[q]))); if (t->k == SY_N) { k *= t->v; if (JB_QMODE) kq = q_mul(kq, syq(t)); continue; } r = r ? syB(SY_MUL, r, t) : t; }
        if (JB_QMODE) { if (!r) return syNQ(k, kq); return qIs(kq, 1) ? r : syB(SY_MUL, syNQ(k, kq), r); }
        if (!r) return syN(k);
        return k == 1 ? r : syB(SY_MUL, syN(k), r);
    }
    case SY_ADD: {
        Sym *t[128]; int n = addTerms(s, t, 0, 128); double k = 0; Q256 kq = q_d(0); int QM = JB_QMODE;
        Sym *rs[128]; double cs[128]; Q256 csq[128]; int m = 0;
        for (int i = 0; i < n; i++) {
            Sym *u = sySimp(t[i]);
            if (u->k == SY_ADD) { Sym *t2[128]; int n2 = addTerms(u, t2, 0, 128); for (int j = 0; j < n2 && n < 128; j++) t[n++] = t2[j]; continue; }
            if (u->k == SY_N) { k += u->v; if (QM) kq = q_add(kq, syq(u)); continue; }
            double c; Q256 cq; Sym *r; splitCoefQ(u, &c, &cq, &r); if (!r) { k += c; if (QM) kq = q_add(kq, cq); continue; }
            int j = -1; for (int q = 0; q < m; q++) if (syEq(rs[q], r)) { j = q; break; }
            if (j >= 0) { cs[j] += c; if (QM) csq[j] = q_add(csq[j], cq); } else if (m < 128) { rs[m] = r; cs[m] = c; csq[m] = cq; m++; }
        }
        Sym *r = NULL;
        for (int q = 0; q < m; q++) {
            if (QM ? qIs(csq[q], 0) : cs[q] == 0) continue;
            Sym *u = (QM ? qIs(csq[q], 1) : cs[q] == 1) ? rs[q] : syB(SY_MUL, QM ? syNQ(cs[q], csq[q]) : syN(cs[q]), rs[q]); r = r ? syB(SY_ADD, r, u) : u;
        }
        if ((QM ? !qIs(kq, 0) : k != 0) || !r) { Sym *c = QM ? syNQ(k, kq) : syN(k); r = r ? syB(SY_ADD, r, c) : c; }
        return r;
    }
    }
    return s;
}
/* ── 미분 ── */
static Sym *syD(Sym *s, Node *at) {
    switch (s->k) {
    case SY_N: case SY_V: case SY_PI: return syN(0);
    case SY_X: return syN(1);
    case SY_ADD: return syB(SY_ADD, syD(s->a, at), syD(s->b, at));
    case SY_MUL: return syB(SY_ADD, syB(SY_MUL, syD(s->a, at), s->b), syB(SY_MUL, s->a, syD(s->b, at)));
    case SY_POW: {
        Sym *u = s->a, *v = s->b; int hu = syHasX(u), hv = syHasX(v);
        if (!hu && !hv) return syN(0);
        if (!hv) return syB(SY_MUL, syB(SY_MUL, v, syB(SY_POW, u, syB(SY_ADD, v, syN(-1)))), syD(u, at));   /* v u^(v−1) u' */
        if (!hu) return syB(SY_MUL, syB(SY_MUL, s, syF(F_LN, u)), syD(v, at));                           /* a^v ln a · v' */
        return syB(SY_MUL, s, syB(SY_ADD, syB(SY_MUL, syD(v, at), syF(F_LN, u)), syB(SY_MUL, v, syB(SY_MUL, syD(u, at), syB(SY_POW, u, syN(-1))))));   /* u^v (v' ln u + v u'/u) */
    }
    case SY_FN: {
        Sym *u = s->a, *du = syD(u, at), *r; Sym *D2R = syB(SY_MUL, sy(SY_PI), syB(SY_POW, syN(180), syN(-1))), *R2D = syB(SY_MUL, syN(180), syB(SY_POW, sy(SY_PI), syN(-1)));
        Sym *one_u2 = syB(SY_ADD, syN(1), syB(SY_MUL, syN(-1), syB(SY_POW, u, syN(2))));
        switch (s->f) {
        case F_SINR: r = syF(F_COSR, u); break;
        case F_COSR: r = syB(SY_MUL, syN(-1), syF(F_SINR, u)); break;
        case F_TANR: r = syB(SY_POW, syF(F_COSR, u), syN(-2)); break;
        case F_SIN: r = syB(SY_MUL, D2R, syF(F_COS, u)); break;
        case F_COS: r = syB(SY_MUL, syB(SY_MUL, syN(-1), D2R), syF(F_SIN, u)); break;
        case F_TAN: r = syB(SY_MUL, D2R, syB(SY_POW, syF(F_COS, u), syN(-2))); break;
        case F_ASINR: r = syB(SY_POW, one_u2, syN(-0.5)); break;
        case F_ACOSR: r = syB(SY_MUL, syN(-1), syB(SY_POW, one_u2, syN(-0.5))); break;
        case F_ATANR: r = syB(SY_POW, syB(SY_ADD, syN(1), syB(SY_POW, u, syN(2))), syN(-1)); break;
        case F_ASIN: r = syB(SY_MUL, R2D, syB(SY_POW, one_u2, syN(-0.5))); break;
        case F_ACOS: r = syB(SY_MUL, syB(SY_MUL, syN(-1), R2D), syB(SY_POW, one_u2, syN(-0.5))); break;
        case F_ATAN: r = syB(SY_MUL, R2D, syB(SY_POW, syB(SY_ADD, syN(1), syB(SY_POW, u, syN(2))), syN(-1))); break;
        case F_SQRT: r = syB(SY_MUL, syN(0.5), syB(SY_POW, syF(F_SQRT, u), syN(-1))); break;
        case F_LN: r = syB(SY_POW, u, syN(-1)); break;
        case F_LOG10: r = syB(SY_POW, syB(SY_MUL, u, syF(F_LN, syN(10))), syN(-1)); break;
        case F_ABS: r = syB(SY_MUL, u, syB(SY_POW, syF(F_ABS, u), syN(-1))); break;
        case F_RT: r = syB(SY_MUL, syB(SY_MUL, s, syNQ(1 / s->v, q_div(q_d(1), q_d(s->v)))), syB(SY_POW, u, syN(-1))); break;   /* rt(u, n)' = rt(u, n) / (n u) · u' (u ≠ 0 · 홀수 n 의 음수 쪽도) */   /* u / |u| — u = 0 에서는 정의 안 됨 (미분할 수 없음) */
        case F_SINH: r = syF(F_COSH, u); break;
        case F_COSH: r = syF(F_SINH, u); break;
        case F_TANH: r = syB(SY_POW, syF(F_COSH, u), syN(-2)); break;
        case F_ASINH: r = syB(SY_POW, syB(SY_ADD, syB(SY_POW, u, syN(2)), syN(1)), syN(-0.5)); break;
        case F_ACOSH: r = syB(SY_POW, syB(SY_ADD, syB(SY_POW, u, syN(2)), syN(-1)), syN(-0.5)); break;
        case F_ATANH: r = syB(SY_POW, one_u2, syN(-1)); break;
        case F_ERF: case F_ERFC: r = syB(SY_MUL, syB(SY_MUL, syN(s->f == F_ERF ? 2 : -2), syB(SY_POW, sy(SY_PI), syN(-0.5))), syB(SY_POW, syE(), syB(SY_MUL, syN(-1), syB(SY_POW, u, syN(2))))); break;
        case F_GAMMA: r = syB(SY_MUL, s, syF(F_POLY, u)); break;       /* Γ′ = Γ ψ */
        case F_LNGAM: r = syF(F_POLY, u); break;
        case F_POLY: r = syF(F_POLY, u); r->v = s->v + 1; break;
        default: RT(at, "미분할 수 없는 함수입니다"); r = NULL;
        }
        return syB(SY_MUL, r, du);
    }
    }
    return syN(0);
}
/* ── 값 ── */
static double syEv(Sym *s, double x, Env *env, Node *at) {
    switch (s->k) {
    case SY_N: return s->v;
    case SY_X: return x;
    case SY_PI: return M_PI;
    case SY_V: {
        if (s->n->name[0] == 1) return 0.7310585786300049;   /* 겹친 식의 바깥 x (syNest) — 확인할 때만 쓰는 아무 값 */
        Env *e = s->dyn >= 0 ? SYE[s->dyn] : s->cn ? rt_fn_base(s->cn, env) : env;
        Value v = ev(s->n, e); double r = v.k == V_NUM ? v.u.n : v.k == V_QD ? q_tod(*(Q256 *)v.u.qd) : v.k == V_CPX && v.u.cx[1] == 0 ? v.u.cx[0] : NAN; v_free(&v);
        if (isnan(r)) RT(s->n, "dfc · lim: 변수 '%s' 은(는) 숫자여야 합니다", s->n->name);
        return r;
    }
    case SY_ADD: return syEv(s->a, x, env, at) + syEv(s->b, x, env, at);
    case SY_MUL: return syEv(s->a, x, env, at) * syEv(s->b, x, env, at);
    case SY_POW: { double a = syEv(s->a, x, env, at), b = syEv(s->b, x, env, at); return b == -1 ? 1 / a : b == 2 ? a * a : pow(a, b); }
    case SY_FN: return symMath(s->f, syEv(s->a, x, env, at), s->v);
    }
    return NAN;
}
/* ── 글자 (avM.formula) ── */
typedef struct { char *s; size_t n, cap; } SB;
static void sbAdd(SB *b, const char *t) { size_t L = strlen(t); if (b->n + L + 1 > b->cap) { b->cap = (b->n + L + 1) * 2; b->s = jb_realloc(b->s, b->cap); } memcpy(b->s + b->n, t, L + 1); b->n += L; }
static int syPrec(Sym *s) { switch (s->k) { case SY_ADD: return 1; case SY_MUL: return 2; case SY_POW: return s->b->k == SY_N && s->b->v < 0 ? 2 : 4; case SY_N: return s->v < 0 ? 3 : 9; default: return 9; } }
static void syStr(Sym *s, SB *b, int outer);
static void numStr(SB *b, double v) { char *t = fmt_float(v); sbAdd(b, t); free(t); }
static void mulStr(Sym *s, SB *b, double neg) {   /* 곱: 숫자 × 분자 인수 / 분모 인수 — neg = −1 이면 부호를 뒤집어 씀 (뺄셈 쪽) */
    Sym *f[64]; int n = mulFacs(s, f, 0, 64); double k = neg;
    Sym *nu[64], *de[64]; int nn = 0, nd = 0;
    for (int i = 0; i < n; i++) {
        if (f[i]->k == SY_N) { k *= f[i]->v; continue; }
        if (f[i]->k == SY_POW && f[i]->b->k == SY_N && f[i]->b->v < 0) de[nd++] = f[i]->b->v == -1 ? f[i]->a : syB(SY_POW, f[i]->a, syN(-f[i]->b->v));
        else nu[nn++] = f[i];
    }
    double kd = 1;   /* 1/180 → 분모 180 */
    if (k != 0 && fabs(k) < 1) { double r = 1 / fabs(k); if (fabs(r - round(r)) < 1e-9 * r && r < 1e9) { kd = round(r); k = k > 0 ? 1 : -1; } }
    if (k < 0) { sbAdd(b, "-"); k = -k; }
    int any = 0;
    if (k != 1 || !nn) { numStr(b, k); any = 1; }
    for (int i = 0; i < nn; i++) { if (any) sbAdd(b, " * "); syStr(nu[i], b, 3); any = 1; }
    if (nd || kd != 1) {
        sbAdd(b, " / ");
        int cnt = nd + (kd != 1); if (cnt > 1) sbAdd(b, "(");
        int w = 0; if (kd != 1) { numStr(b, kd); w = 1; }
        for (int i = 0; i < nd; i++) { if (w) sbAdd(b, " * "); syStr(de[i], b, 3); w = 1; }
        if (cnt > 1) sbAdd(b, ")");
    }
}
static void syStr(Sym *s, SB *b, int outer) {
    int p = syPrec(s), par = p < outer; if (par) sbAdd(b, "(");
    switch (s->k) {
    case SY_N: numStr(b, s->v); break;
    case SY_X: sbAdd(b, "x"); break;
    case SY_PI: sbAdd(b, "pi()"); break;
    case SY_V: sbAdd(b, s->n->name[0] == 1 ? "x" : s->n->name); break;
    case SY_FN: if (s->f == F_POLY) { if (s->v == 0) sbAdd(b, "digamma("); else { sbAdd(b, "polygamma("); numStr(b, s->v); sbAdd(b, ", "); } } else { sbAdd(b, FNM[s->f]); sbAdd(b, "("); } syStr(s->a, b, 0); if (s->f == F_RT) { sbAdd(b, ", "); numStr(b, s->v); } sbAdd(b, ")"); break;
    case SY_ADD: {
        Sym *t[128]; int n = addTerms(s, t, 0, 128);
        for (int i = 0; i < n; i++) {
            double c; Sym *r; splitCoef(t[i], &c, &r);
            if (i == 0) { if (t[i]->k == SY_MUL) mulStr(t[i], b, 1); else syStr(t[i], b, 2); continue; }
            if (c < 0) { sbAdd(b, " - "); if (!r) numStr(b, -c); else mulStr(t[i], b, -1); }
            else { sbAdd(b, " + "); if (t[i]->k == SY_MUL) mulStr(t[i], b, 1); else syStr(t[i], b, 2); }
        }
        break;
    }
    case SY_MUL: mulStr(s, b, 1); break;
    case SY_POW:
        if (s->b->k == SY_N && s->b->v < 0) { mulStr(s, b, 1); break; }
        if (syIsN(s->b, 0.5)) { sbAdd(b, "sqrt("); syStr(s->a, b, 0); sbAdd(b, ")"); break; }
        syStr(s->a, b, 5); sbAdd(b, " ** "); syStr(s->b, b, 5); break;
    }
    if (par) sbAdd(b, ")");
}
/* ── 다항식이면 계수 (낮은 차수부터 · 계수는 x 가 없는 기호) ── */
static int syPoly(Sym *s, Sym **c, int max) {   /* → 차수 + 1 (0 = 다항식 아님) */
    if (!syHasX(s)) { c[0] = s; return 1; }
    switch (s->k) {
    case SY_X: if (max < 2) return 0; c[0] = syN(0); c[1] = syN(1); return 2;
    case SY_ADD: {
        Sym *a[65], *b[65]; int na = syPoly(s->a, a, max), nb = syPoly(s->b, b, max); if (!na || !nb) return 0;
        int n = na > nb ? na : nb; for (int i = 0; i < n; i++) c[i] = i < na && i < nb ? syB(SY_ADD, a[i], b[i]) : i < na ? a[i] : b[i]; return n;
    }
    case SY_MUL: {
        Sym *a[65], *b[65]; int na = syPoly(s->a, a, max), nb = syPoly(s->b, b, max); if (!na || !nb || na + nb - 1 > max) return 0;
        int n = na + nb - 1; for (int i = 0; i < n; i++) c[i] = syN(0);
        for (int i = 0; i < na; i++) for (int j = 0; j < nb; j++) c[i + j] = syB(SY_ADD, c[i + j], syB(SY_MUL, a[i], b[j]));
        return n;
    }
    case SY_POW: {
        if (s->b->k != SY_N || s->b->v < 0 || s->b->v != round(s->b->v) || s->b->v > 64) return 0;
        Sym *a[65]; int na = syPoly(s->a, a, max); if (!na) return 0;
        int k = (int)s->b->v; Sym *r[65]; int nr = 1; r[0] = syN(1);
        for (int t = 0; t < k; t++) {
            if (nr + na - 1 > max) return 0;
            Sym *q[65]; int nq = nr + na - 1; for (int i = 0; i < nq; i++) q[i] = syN(0);
            for (int i = 0; i < nr; i++) for (int j = 0; j < na; j++) q[i + j] = syB(SY_ADD, q[i + j], syB(SY_MUL, r[i], a[j]));
            for (int i = 0; i < nq; i++) r[i] = q[i]; nr = nq;
        }
        for (int i = 0; i < nr; i++) c[i] = r[i]; return nr;
    }
    default: return 0;
    }
}

/* ── 미분 · 극한 · 식 · 계수: 부르는 곳 ── */
static int limSame(double a, double b) { if (isinf(a) || isinf(b)) return a == b; return a == b || fabs(a - b) <= 1e-6 * fmax(1, fmax(fabs(a), fabs(b))); }
static Sym *syBuild(Node *e, Env *env) { return syOf(e, env, NULL, 0, NULL, -1, 0); }
static double xNow(Env *env, Node *at) {   /* dfc 의 값 = 지금 x 에서 */
    Slot *s = env_get(env, jb_in("x"));
    if (!s) RT(at, "dfc 는 x 에 대해 미분한 값을 지금 x 에서 계산합니다 — x 가 있는 곳 (axisY= · dynFunc f(float x) · 함수의 매개변수 x · var float call x) 에서 씁니다");
    if (s->v.k == V_QD) return q_tod(*(Q256 *)s->v.u.qd);
    if (s->v.k != V_NUM) RT(at, "dfc: x 는 숫자여야 합니다");
    return s->v.u.n;
}
static Q256 xNowQ(Env *env, Node *at) { Slot *s = env_get(env, jb_in("x")); if (s && s->v.k == V_QD) return *(Q256 *)s->v.u.qd; return q_d(xNow(env, at)); }
static Sym *syDer(Node *e, Env *env, int order, Node *at) {
    Sym *s = sySimp(syBuild(e, env));
    for (int i = 0; i < order; i++) s = sySimp(syD(s, at));
    return s;
}
/* 극한 (수치): x → c (c 유한 · 한쪽 sd = ±1) 또는 x → ±∞ (inf = ±1) */
static _Thread_local Smp *LIMSMP;   /* 식으로 펼칠 수 없는 함수 (반복문) 의 극한: s = NULL 이면 x 를 넣어 직접 계산 */
static double limEv(Sym *s, double x, Env *env, Node *at) { return s ? syEv(s, x, env, at) : fAt(LIMSMP, x); }
static double limNum(Sym *s, double c, int sd, int inf, Env *env, Node *at, int *ok) {
    /* t = 0.1 · 2^-k 로 다가가며 (x = c ± t · max(1, |c|) · 또는 x = ±1/t) 리처드슨 외삽 — 오차가 t 의 거듭제곱 꼴이면 값이 자리 잡기 전에 극한을 짐작 */
    enum { NK = 18, NJ = 8 };
    double y[NK], T[NK][NJ];
    for (int k = 0; k < NK; k++) { double t = 0.1 * ldexp(1, -k), x = inf ? inf / t : c + sd * t * fmax(1, fabs(c)); y[k] = limEv(s, x, env, at); }
    *ok = 1;
    double best = NAN, be = INFINITY;
    for (int i = 0; i < NK; i++) {
        T[i][0] = y[i];
        for (int j = 1; j < NJ && j <= i; j++) {
            T[i][j] = T[i][j - 1] + (T[i][j - 1] - T[i - 1][j - 1]) / (ldexp(1, j) - 1);
            if (!isfinite(T[i][j]) || !isfinite(T[i][j - 1])) continue;
            double e = fabs(T[i][j] - T[i][j - 1]) + fabs(T[i][j] - T[i - 1][j - 1]);
            if (e < be) { be = e; best = T[i][j]; }
        }
    }
    if (isfinite(best) && be <= 1e-10 * fmax(1, fabs(best))) return fabs(best) <= 10 * be ? 0 : best;
    /* 외삽이 안 맞는 꼴 (√t · 흔들림): 10^-k 로 다가가 처음 자리 잡는 곳 · Aitken */
    double z[16]; int n = 0;
    for (int k = 1; k <= 14; k++) { double x = inf ? inf * pow(10, k) : c + sd * pow(10, -k - 1) * fmax(1, fabs(c)); if (!inf && x == c) break; z[n++] = limEv(s, x, env, at); }
    for (int i = 2; i < n; i++) {
        if (!isfinite(z[i]) || !isfinite(z[i - 1]) || !isfinite(z[i - 2])) continue;
        double d1 = z[i - 1] - z[i - 2], d2 = z[i] - z[i - 1];
        if (fabs(d2) <= 1e-7 * fmax(1, fabs(z[i]))) {
            double L = z[i];
            if (fabs(d2) < fabs(d1) && d2 - d1 != 0) { double t = z[i] - d2 * d2 / (d2 - d1); if (isfinite(t) && fabs(t - z[i]) <= 10 * fabs(d2)) L = t; }
            if (fabs(L) <= 10 * fabs(d2) || fabs(L) < 1e-12) L = 0;
            return L;
        }
    }
    int last = n - 1; while (last >= 0 && isnan(z[last])) last--;
    if (last < 3) { *ok = 0; return NAN; }
    double A = z[last], B = z[last - 2];
    if (isinf(A)) return A;
    if (fabs(A) > 1e6 && fabs(A) > 10 * fabs(B) && (A > 0) == (B > 0)) return A > 0 ? INFINITY : -INFINITY;
    *ok = 0; return NAN;
}
/* ── 극한 (기호): 넣어 보기 · 0/0 · ∞/∞ 는 로피탈 · 0·∞ · 1^∞ · 0^0 · ∞^0 은 바꿔서 · NaN = 이 길로는 모름 (수치로) ── */
static double sideH(double c) { return 1e-8 * fmax(1, fabs(c)); }
static double limS(Sym *f, double c, int sd, Env *env, Node *at, int d);
static void splitND(Sym *f, Sym **num, Sym **den) {   /* 곱 → 분자 · 분모 (지수가 음수인 인수) */
    Sym *t[64]; int n = mulFacs(f, t, 0, 64); Sym *nu = NULL, *de = NULL;
    for (int i = 0; i < n; i++) {
        if (t[i]->k == SY_POW && t[i]->b->k == SY_N && t[i]->b->v < 0) { Sym *q = t[i]->b->v == -1 ? t[i]->a : syB(SY_POW, t[i]->a, syN(-t[i]->b->v)); de = de ? syB(SY_MUL, de, q) : q; }
        else nu = nu ? syB(SY_MUL, nu, t[i]) : t[i];
    }
    *num = nu ? nu : syN(1); *den = de;
}
static double sgnNear(Sym *f, double c, int sd, Env *env, Node *at) {   /* c 의 그쪽 가까이에서 f 의 부호 */
    for (int k = 8; k <= 14; k += 2) { double h = pow(10, -k) * fmax(1, fabs(c)), v = syEv(f, c + sd * h, env, at); if (isfinite(v) && v != 0) return v > 0 ? 1 : -1; }
    return 0;
}
/* 펼치기: 곱을 합에 나눠 곱함 ((a + b) c = ac + bc) · 작은 정수 거듭제곱의 합도 · 항이 너무 많아지면 그대로 */
static _Thread_local int EXN;
static Sym *syExpand(Sym *s) {
    if (++EXN > 4000) return s;
    switch (s->k) {
    case SY_ADD: return syB(SY_ADD, syExpand(s->a), syExpand(s->b));
    case SY_MUL: {
        Sym *a = sySimp(syExpand(s->a)), *b = sySimp(syExpand(s->b));
        if (a->k == SY_ADD) return syB(SY_ADD, syExpand(syB(SY_MUL, a->a, b)), syExpand(syB(SY_MUL, a->b, b)));
        if (b->k == SY_ADD) return syB(SY_ADD, syExpand(syB(SY_MUL, a, b->a)), syExpand(syB(SY_MUL, a, b->b)));
        return syB(SY_MUL, a, b);
    }
    case SY_POW: {
        Sym *a = sySimp(syExpand(s->a));
        if (a->k == SY_ADD && s->b->k == SY_N && s->b->v >= 2 && s->b->v <= 4 && s->b->v == round(s->b->v)) { Sym *r = a; for (int i = 1; i < (int)s->b->v; i++) r = syExpand(syB(SY_MUL, r, a)); return r; }
        return syB(SY_POW, a, s->b);
    }
    default: return s;
    }
}
static Sym *syEx(Sym *s) { EXN = 0; return sySimp(syExpand(sySimp(s))); }
static int isSqrt(Sym *s, Sym **u) { if (s->k == SY_FN && s->f == F_SQRT) { *u = s->a; return 1; } if (s->k == SY_POW && syIsN(s->b, 0.5)) { *u = s->a; return 1; } return 0; }
/* g × e: 합에는 항마다 · √u 를 인수로 가진 항은 g 를 √ 안으로 (g · √u = sgn(g) · √(g² u)) — ∞ · 0 이 서로 지워지게 */
static Sym *syMulIn(Sym *g, Sym *e, double gs) {
    e = sySimp(e);
    if (e->k == SY_ADD) { Sym *t[128]; int n = addTerms(e, t, 0, 128); Sym *r = NULL; for (int i = 0; i < n; i++) { Sym *q = syMulIn(g, t[i], gs); r = r ? syB(SY_ADD, r, q) : q; } return sySimp(r); }
    Sym *f[64]; int n = mulFacs(e, f, 0, 64), qi = -1; Sym *u = NULL;
    for (int i = 0; i < n; i++) if (isSqrt(f[i], &u)) { qi = i; break; }
    if (qi < 0 || !gs) return syEx(syB(SY_MUL, g, e));
    Sym *in = syEx(syB(SY_MUL, syB(SY_MUL, g, g), u)), *r = syB(SY_MUL, syN(gs), syF(F_SQRT, in));
    for (int i = 0; i < n; i++) if (i != qi) r = syB(SY_MUL, r, f[i]);
    return sySimp(r);
}
static Sym *syRecip(Sym *g) {   /* 1 / (k · f1^p1 · …) = (1/k) · f1^−p1 · … — sySimp 이 (a b)^−1 을 풀지 않으므로 */
    Sym *f[64]; int n = mulFacs(sySimp(g), f, 0, 64); Sym *r = NULL;
    for (int i = 0; i < n; i++) {
        Sym *q;
        if (f[i]->k == SY_N) q = syN(1 / f[i]->v);
        else if (f[i]->k == SY_POW && f[i]->b->k == SY_N) q = f[i]->b->v == -1 ? f[i]->a : syB(SY_POW, f[i]->a, syN(-f[i]->b->v));
        else q = syB(SY_POW, f[i], syN(-1));
        r = r ? syB(SY_MUL, r, q) : q;
    }
    return sySimp(r ? r : syN(1));
}
static Sym *domTerm(Sym *e, double c, int sd, Env *env, Node *at) {   /* 합에서 c 가까이 가장 큰 항 (곱 · 거듭제곱 하나) */
    Sym *t[128]; int n = addTerms(sySimp(e), t, 0, 128); Sym *best = NULL; double bv = -1;
    double h = 1e-6 * fmax(1, fabs(c));
    for (int i = 0; i < n; i++) { if (!syHasX(t[i])) continue; double v = fabs(syEv(t[i], c + sd * h, env, at)); if (isfinite(v) && v > bv) { bv = v; best = t[i]; } }
    return best;
}
static double limQuot(Sym *num, Sym *den, double c, int sd, Env *env, Node *at, int d) {
    if (d > 10) return NAN;
    double a = limS(num, c, sd, env, at, d + 1), b = limS(den, c, sd, env, at, d + 1);
    if (isnan(a) || isnan(b)) return NAN;
    if (b != 0 && isfinite(b)) return a / b;
    if (isinf(b) && isfinite(a)) return 0;
    if (b == 0 && a != 0) { double sg = sgnNear(den, c, sd, env, at); if (!sg) return NAN; return ((a > 0) == (sg > 0)) ? INFINITY : -INFINITY; }
    if (isinf(a) && isinf(b) && d < 8) {   /* ∞/∞: 분자에서 가장 큰 항 g 로 위아래를 나눔 (√ 안으로도) — 로피탈이 같은 꼴을 되풀이하는 것 (√ 가 든 식) 을 피함 */
        Sym *g = domTerm(num, c, sd, env, at);
        if (g) {
            Sym *gi = syRecip(g); double gs = sgnNear(gi, c, sd, env, at);
            if (gs) { double r = limQuot(syMulIn(gi, num, gs), syMulIn(gi, den, gs), c, sd, env, at, d + 2); if (!isnan(r)) return r; }
        }
    }
    /* 0/0 · ∞/∞ → 로피탈: 분자 · 분모를 각각 미분 */
    Sym *n2 = sySimp(syD(num, at)), *d2 = sySimp(syD(den, at));
    return limQuot(n2, d2, c, sd, env, at, d + 1);
}
static _Thread_local double fnLimV;   /* rt(u, n) · polygamma(n, u) 의 n */
static double fnLim(int f, double u, Sym *arg, double c, int sd, Env *env, Node *at) {
    if (isinf(u)) {
        switch (f) {
        case F_ATANR: return u > 0 ? M_PI / 2 : -M_PI / 2;
        case F_ATAN: return u > 0 ? 90 : -90;
        case F_SQRT: case F_LN: case F_LOG10: return u > 0 ? INFINITY : NAN;
        case F_ABS: case F_COSH: return INFINITY;
        case F_SINH: case F_ASINH: return u;
        case F_TANH: case F_ERF: return u > 0 ? 1 : -1;
        case F_ERFC: return u > 0 ? 0 : 2;
        case F_ACOSH: case F_GAMMA: case F_LNGAM: return u > 0 ? INFINITY : NAN;
        default: return NAN;   /* sin · cos · tan 은 흔들림 (극한 없음 · 수치가 판단) */
        }
    }
    if ((f == F_LN || f == F_LOG10) && u == 0) return sgnNear(arg, c, sd, env, at) > 0 ? -INFINITY : NAN;
    if (f == F_TANR && fabs(cos(u)) < 1e-9) return NAN;
    if (f == F_TAN && fabs(cos(u * M_PI / 180)) < 1e-9) return NAN;
    double v = symMath(f, u, fnLimV);
    if (f == F_SQRT && u == 0) return sgnNear(arg, c, sd, env, at) >= 0 ? 0 : NAN;
    return isfinite(v) ? v : NAN;
}
/* ∞ − ∞: 로그는 하나로 (ln u − ln v = ln(u/v)) · 분수는 통분 · √ 가 든 항은 켤레 ((R + S)(R − S) = R² − S²) · 그래도 안 되면 가장 큰 항으로 묶음 */
static double limInfInf(Sym *f, double c, int sd, Env *env, Node *at, int d) {
    if (d > 30) return NAN;
    Sym *t[128]; int n = addTerms(sySimp(f), t, 0, 128);
    {   /* 로그 */
        Sym *rest = NULL, *prod = NULL; int nl = 0;
        for (int i = 0; i < n; i++) { double k; Sym *r; splitCoef(t[i], &k, &r);
            if (r && r->k == SY_FN && r->f == F_LN) { Sym *q = k == 1 ? r->a : syB(SY_POW, r->a, syN(k)); prod = prod ? syB(SY_MUL, prod, q) : q; nl++; }
            else rest = rest ? syB(SY_ADD, rest, t[i]) : t[i]; }
        if (nl >= 2) {
            double L = limS(sySimp(syF(F_LN, sySimp(prod))), c, sd, env, at, d + 1), R = rest ? limS(rest, c, sd, env, at, d + 1) : 0;
            if (!isnan(L) && !isnan(R) && !(isinf(L) && isinf(R) && L != R)) return L + R;
        }
    }
    {   /* √ 켤레: 항 하나가 k √u 면 R + S = (R² − S²) / (R − S) */
        for (int i = 0; i < n; i++) {
            double k; Sym *r, *u; splitCoef(t[i], &k, &r); if (!r || !isSqrt(r, &u)) continue;
            Sym *R = NULL; for (int j = 0; j < n; j++) if (j != i) R = R ? syB(SY_ADD, R, t[j]) : t[j];
            if (!R) break;
            Sym *num = syEx(syB(SY_ADD, syB(SY_POW, R, syN(2)), syB(SY_MUL, syN(-k * k), u)));
            Sym *den = sySimp(syB(SY_ADD, R, syB(SY_MUL, syN(-k), r)));
            double v = limQuot(num, den, c, sd, env, at, d + 1); if (!isnan(v)) return v;
            break;
        }
    }
    {   /* 분수: 통분 */
        int anyDen = 0; Sym *nu[128], *de[128];
        for (int i = 0; i < n; i++) { Sym *num, *den; splitND(t[i], &num, &den); nu[i] = num; de[i] = den ? den : syN(1); if (den) anyDen = 1; }
        if (anyDen && n <= 6) {
            Sym *N = NULL, *D = syN(1);
            for (int i = 0; i < n; i++) { Sym *q = nu[i]; for (int j = 0; j < n; j++) if (j != i) q = syB(SY_MUL, q, de[j]); N = N ? syB(SY_ADD, N, q) : q; D = syB(SY_MUL, D, de[i]); }
            double r = limQuot(syEx(N), syEx(D), c, sd, env, at, d + 1); if (!isnan(r)) return r;
        }
    }
    {   /* 가장 큰 항 g 로 묶음: g (1 + 나머지 / g) */
        Sym *g = domTerm(f, c, sd, env, at);
        if (g) {
            Sym *gi = syRecip(g); double gs = sgnNear(gi, c, sd, env, at);
            if (gs) { Sym *in = syMulIn(gi, f, gs); double a = limS(g, c, sd, env, at, d + 1), b = limS(in, c, sd, env, at, d + 1);
                if (!isnan(a) && !isnan(b)) { if (b != 0) return a * b; return limQuot(in, gi, c, sd, env, at, d + 1); } }
        }
    }
    return NAN;
}
static double limS(Sym *f, double c, int sd, Env *env, Node *at, int d) {   /* x → c (한쪽 sd) · c 는 유한 */
    if (d > 40) return NAN;
    if (!syHasX(f)) return syEv(f, c, env, at);
    {   /* 이어진 곳이면 넣은 값 (그쪽 가까이도 같은지 봄) */
        double v = syEv(f, c, env, at);
        if (isfinite(v)) { double w = syEv(f, c + sd * sideH(c), env, at); if (isfinite(w) && fabs(w - v) <= 1e-5 * fmax(1, fabs(v))) return v; }
    }
    switch (f->k) {
    case SY_X: return c;
    case SY_ADD: {
        double a = limS(f->a, c, sd, env, at, d + 1), b = limS(f->b, c, sd, env, at, d + 1);
        if (isnan(a) || isnan(b)) return NAN;
        if (isinf(a) && isinf(b) && a != b) return limInfInf(f, c, sd, env, at, d);   /* ∞ − ∞ */
        return a + b;
    }
    case SY_MUL: {
        Sym *num, *den; splitND(f, &num, &den);
        if (den) return limQuot(num, den, c, sd, env, at, d + 1);
        double a = limS(f->a, c, sd, env, at, d + 1), b = limS(f->b, c, sd, env, at, d + 1);
        if (isnan(a) || isnan(b)) return NAN;
        if ((a == 0 && isinf(b)) || (isinf(a) && b == 0)) { Sym *z = a == 0 ? f->a : f->b, *w = a == 0 ? f->b : f->a; return limQuot(z, syB(SY_POW, w, syN(-1)), c, sd, env, at, d + 1); }   /* 0·∞ = 0 / (1/∞) */
        return a * b;
    }
    case SY_POW: {
        if (f->b->k == SY_N && f->b->v < 0) return limQuot(syN(1), f->b->v == -1 ? f->a : syB(SY_POW, f->a, syN(-f->b->v)), c, sd, env, at, d + 1);
        double u = limS(f->a, c, sd, env, at, d + 1), v = limS(f->b, c, sd, env, at, d + 1);
        if (isnan(u) || isnan(v)) return NAN;
        if ((u == 1 && isinf(v)) || (u == 0 && v == 0) || (isinf(u) && v == 0)) {   /* 1^∞ · 0^0 · ∞^0 → e^(lim v ln u) */
            double L = limS(sySimp(syB(SY_MUL, f->b, syF(F_LN, f->a))), c, sd, env, at, d + 1);
            return isnan(L) ? NAN : exp(L);
        }
        if (u == 0) { if (v > 0) return 0; double sg = sgnNear(f->a, c, sd, env, at); if (sg > 0) return INFINITY; return NAN; }
        double r = pow(u, v); return isnan(r) ? NAN : r;
    }
    case SY_FN: {
        double u = limS(f->a, c, sd, env, at, d + 1); if (isnan(u)) return NAN;
        if (f->f == F_RT) {   /* rt(u, n): 홀수 n 은 부호 그대로 · 짝수 n 은 u ≥ 0 쪽만 */
            int odd = f->v == floor(f->v) && fmod(fabs(f->v), 2) == 1;
            if (isinf(u)) { if (f->v < 0) return (u > 0 || odd) ? 0 : NAN; return u > 0 ? INFINITY : odd ? -INFINITY : NAN; }
            if (u == 0) { if (f->v < 0) { double sg = sgnNear(f->a, c, sd, env, at); return sg > 0 ? INFINITY : (sg < 0 && odd) ? -INFINITY : NAN; } if (!odd && sgnNear(f->a, c, sd, env, at) < 0) return NAN; return 0; }
            double v = jb_rt(u, f->v); return isfinite(v) ? v : NAN;
        }
        if (f->f == F_RT && u == 0) return NAN;
        fnLimV = f->v; return fnLim(f->f, u, f->a, c, sd, env, at);
    }
    }
    return NAN;
}
static double limSymAt(Sym *s, double c, int inf, int sd, Env *env, Node *at) {   /* 기호로: 유한 c 는 한쪽 sd · ±∞ 는 x = 1/t (t → 0 그쪽) */
    if (!inf) return limS(s, c, sd, env, at, 0);
    Sym *t = sySimp(syRepX(s, syB(SY_POW, sy(SY_X), syN(-1))));
    return limS(t, 0, inf, env, at, 0);
}
/* 극한 (식): 유리식 · 다항식이면 x → ±∞ 를 차수로 · x → c 는 넣어서 (분모가 0 이 아니면) */
static Sym *limSym(Sym *s, double c, int inf, Env *env, Node *at) {
    Sym *num = s, *den = syN(1);
    if (s->k == SY_MUL) {   /* a × b^−1 꼴 */
        Sym *f[64]; int n = mulFacs(s, f, 0, 64); num = NULL; den = NULL;
        for (int i = 0; i < n; i++) { if (f[i]->k == SY_POW && f[i]->b->k == SY_N && f[i]->b->v < 0) { Sym *t = f[i]->b->v == -1 ? f[i]->a : syB(SY_POW, f[i]->a, syN(-f[i]->b->v)); den = den ? syB(SY_MUL, den, t) : t; } else num = num ? syB(SY_MUL, num, f[i]) : f[i]; }
        if (!num) num = syN(1); if (!den) den = syN(1);
    } else if (s->k == SY_POW && s->b->k == SY_N && s->b->v == -1) { num = syN(1); den = s->a; }
    Sym *pc[65], *qc[65]; int np = syPoly(num, pc, 64), nq = syPoly(den, qc, 64);
    if (!np || !nq) {
        if (inf || !syHasX(s)) return NULL;
        return NULL;
    }
    for (int i = 0; i < np; i++) pc[i] = sySimp(pc[i]);
    for (int i = 0; i < nq; i++) qc[i] = sySimp(qc[i]);
    while (np > 1 && syIsN(pc[np - 1], 0)) np--;
    while (nq > 1 && syIsN(qc[nq - 1], 0)) nq--;
    if (inf) {
        if (np < nq) return syN(0);
        if (np == nq) return sySimp(syB(SY_MUL, pc[np - 1], syB(SY_POW, qc[nq - 1], syN(-1))));
        double lead = syEv(pc[np - 1], 0, env, at) / syEv(qc[nq - 1], 0, env, at); int odd = (np - nq) % 2;
        return syN(((lead > 0) != (inf < 0 && odd)) ? INFINITY : -INFINITY);
    }
    return NULL;   /* 유한한 c: 수치로 (0/0 · 한쪽만 등을 함께 봄) */
}
static double limOne(Sym *s, double c, Env *env, Node *at, Sym **form) {   /* x → c (±∞ 포함) · 두 쪽이 같아야 */
    int inf = isinf(c) ? (c > 0 ? 1 : -1) : 0;
    Sym *f = limSym(s, c, inf, env, at);
    if (f) { if (form) *form = f; return syEv(f, 0, env, at); }
    if (inf) {
        double sv = limSymAt(s, 0, inf, 0, env, at);
        if (!isnan(sv)) { if (form) *form = syN(sv); return sv; }
        int ok; double v = limNum(s, 0, 0, inf, env, at, &ok);
        if (!ok) RT(at, "lim: x → %s 에서 극한이 없습니다 (값이 한 곳으로 모이지 않음 · 예: sin(x))", inf > 0 ? "inf" : "-inf");
        if (form) *form = syN(v);
        return v;
    }
    int okL = 1, okR = 1; double L = limSymAt(s, c, 0, -1, env, at), R = limSymAt(s, c, 0, 1, env, at);
    if (isnan(L)) L = limNum(s, c, -1, 0, env, at, &okL);
    if (isnan(R)) R = limNum(s, c, 1, 0, env, at, &okR);
    char cs[40]; { char *t = fmt_float(c); snprintf(cs, sizeof cs, "%s", t); free(t); }
    if (!okL || !okR) RT(at, "lim: x → %s 에서 극한이 없습니다 (%s 값이 한 곳으로 모이지 않거나 정의되지 않음)", cs, !okL ? "왼쪽" : "오른쪽");
    if (!limSame(L, R)) { char *a = fmt_float(L), *b = fmt_float(R); char m[160]; snprintf(m, sizeof m, "왼쪽 %s · 오른쪽 %s", a, b); free(a); free(b); RT(at, "lim: x → %s 의 왼쪽 · 오른쪽 극한이 다릅니다 (%s)", cs, m); }
    double v = (L + R) / 2; if (isinf(L)) v = L;
    if (form) {   /* x 를 c 로 넣은 식이 그 값이면 그 식 (a 같은 변수가 남음) · 아니면 숫자 */
        Sym *t = NULL; double direct = syEv(s, c, env, at);
        if (isfinite(direct) && fabs(direct - v) <= 1e-9 * fmax(1, fabs(v))) { Sym *cs2 = syN(c); t = sySimp(syRepX(s, cs2)); }
        *form = t ? t : syN(v);
    }
    return v;
}
static double limTarget(Node *a, Env *env) {
    if (a->k == N_ID && !strcmp(a->name, "inf")) return INFINITY;
    if (a->k == N_UN && a->op == '-' && a->a->k == N_ID && !strcmp(a->a->name, "inf")) return -INFINITY;
    return evn(a, env);
}
static double limOpaque1(Node *e, Env *env, double c) {   /* 반복문이 있는 함수: 수치로만 (양쪽에서 다가감) */
    char cs[40]; { char *t = fmt_float(c); snprintf(cs, sizeof cs, "%s", isinf(c) ? (c > 0 ? "inf" : "-inf") : t); free(t); }
    int okL = 1, okR = 1; double L, R;
    if (isinf(c)) { L = R = limNum(NULL, 0, 0, c > 0 ? 1 : -1, env, e, &okL); }
    else { L = limNum(NULL, c, -1, 0, env, e, &okL); R = limNum(NULL, c, 1, 0, env, e, &okR); }
    if (!okL || !okR) RT(e, "lim: x → %s 에서 극한이 없습니다 (값이 한 곳으로 모이지 않거나 정의되지 않음 · 식으로 펼칠 수 없는 함수라 수치로 봄)", cs);
    if (!limSame(L, R)) { char *a = fmt_float(L), *b = fmt_float(R); char m[160]; snprintf(m, sizeof m, "왼쪽 %s · 오른쪽 %s", a, b); free(a); free(b); RT(e, "lim: x → %s 의 왼쪽 · 오른쪽 극한이 다릅니다 (%s)", cs, m); }
    return isinf(L) ? L : (L + R) / 2;
}
static double limOpaque(Node *e, Env *env) {
    Smp S; smpOpen(&S, e->args.v[0], env); Smp *old = LIMSMP; LIMSMP = &S;
    double v1 = limOpaque1(e, env, limTarget(e->args.v[1], env));
    if (e->args.n > 2) {
        double v2 = limOpaque1(e, env, limTarget(e->args.v[2], env));
        if (!limSame(v1, v2)) { LIMSMP = old; smpClose(&S); char *p = fmt_float(v1), *q = fmt_float(v2); char m[160]; snprintf(m, sizeof m, "%s · %s", p, q); free(p); free(q); RT(e, "lim: 두 방향의 극한이 다릅니다 (%s) — 하나씩 따로 구합니다", m); }
    }
    LIMSMP = old; smpClose(&S); return v1;
}
static int limCanSym(Node *e, Env *env) {   /* 식으로 펼칠 수 있는가 (반복문이 있는 함수 → 0 → 수치로) */
    int so = SY_SOFT, fa = SY_FAILED; SY_SOFT = 1; SY_FAILED = 0;
    syBuild(e->args.v[0], env); int ok = !SY_FAILED; SY_SOFT = so; SY_FAILED = fa; return ok;
}
static double limAll(Node *e, Env *env, Sym **form) {   /* lim(식, x = c) · lim(식, x = c1, c2) — 둘이 같을 때만 */
    if (!limCanSym(e, env)) { double v = limOpaque(e, env); if (form) *form = syN(v); return v; }
    Sym *s = sySimp(syBuild(e->args.v[0], env));
    double c1 = limTarget(e->args.v[1], env);
    Sym *f1 = NULL; double v1 = limOne(s, c1, env, e, form ? &f1 : NULL);
    if (e->args.n > 2) {
        double c2 = limTarget(e->args.v[2], env); Sym *f2 = NULL; double v2 = limOne(s, c2, env, e, form ? &f2 : NULL);
        if (!limSame(v1, v2)) {
            char *a = fmt_float(c1), *b = fmt_float(c2), *p = fmt_float(v1), *q = fmt_float(v2); char m[200]; snprintf(m, sizeof m, "x → %s: %s · x → %s: %s", a, p, b, q); free(a); free(b); free(p); free(q);
            RT(e, "lim: 두 방향의 극한이 다릅니다 (%s) — 하나씩 따로 구합니다", m);
        }
    }
    if (form) *form = f1;
    return v1;
}
/* 연속 판별 (기호): f(x0) 가 정의되고 왼쪽 · 오른쪽 극한이 f(x0) 와 같음 · 펼칠 수 없거나 기호로 모르면 *ok = 0 (수치로) */
static int contSym(Node *e, Env *env, double x0, int *ok) {
    *ok = 0; SY_SOFT = 1; SY_FAILED = 0;
    Sym *s = sySimp(syBuild(e, env)); SY_SOFT = 0;
    if (SY_FAILED) { syFreeAll(); return 0; }
    double f0 = syEv(s, x0, env, e);
    if (!isfinite(f0)) { syFreeAll(); *ok = 1; return 0; }
    double L = limSymAt(s, x0, 0, -1, env, e), R = limSymAt(s, x0, 0, 1, env, e);
    syFreeAll();
    if (isnan(L) || isnan(R)) return 0;
    *ok = 1;
    double tol = 1e-12 * fmax(1, fabs(f0));
    return fabs(L - f0) <= tol && fabs(R - f0) <= tol;
}
/* taylor · tagn · tagnVal (0.11.1): c 에서의 테일러 다항식 Σ f⁽ᵏ⁾(c) / k! · (x − c)^k
 *   도함수는 기호로 (syD 를 k 번) · 계수는 x 에 c 를 넣은 식 (다른 변수 a 는 남음 → avM.formula 에 "a / 2")
 *   · c 에서 도함수 식이 정의되지 않으면 (sin x / x 의 0 같은 메울 수 있는 점) 기호 극한 (양쪽이 같아야) · 아니면 오류
 *   tagn = 1 차 (접선 y = f(c) + f'(c)(x − c)) · tagnVal = f'(c) (접선 기울기) */
/* 멱급수 (로랑 꼴): x = c + h 에서 Σ a[i] h^(v + i) — 도함수 식이 c 에서 정의되지 않을 때 (sin x / x 의 0) 계수를 구함
 *   덧셈 · 곱셈 · 나눗셈 (앞의 0 을 떼고 v 를 옮김) · 함수는 미분방정식 점화식 (exp · ln · 거듭제곱 · sin · cos · tan · atan …) */
enum { SRN = 40 };
typedef struct { double a[SRN]; int v, ok; } Ser;
static Ser srC(double x) { Ser r; memset(&r, 0, sizeof r); r.a[0] = x; r.ok = isfinite(x); return r; }
static Ser srBad(void) { Ser r; memset(&r, 0, sizeof r); return r; }
static Ser srNorm(Ser s) {   /* 앞의 정확한 0 을 떼어 v 로 */
    if (!s.ok) return s; int z = 0; while (z < SRN && s.a[z] == 0) z++;
    if (z == SRN) { s.v = 0; return s; }
    if (z) { memmove(s.a, s.a + z, sizeof(double) * (SRN - z)); for (int i = SRN - z; i < SRN; i++) s.a[i] = NAN; s.v += z; }
    return s;
}
static Ser srAdd(Ser x, Ser y) {
    if (!x.ok || !y.ok) return srBad();
    int v = x.v < y.v ? x.v : y.v; Ser r = srC(0); r.v = v;
    for (int i = 0; i < SRN; i++) { int ix = i + v - x.v, iy = i + v - y.v; double a = ix >= 0 && ix < SRN ? x.a[ix] : (ix < 0 ? 0 : NAN), b = iy >= 0 && iy < SRN ? y.a[iy] : (iy < 0 ? 0 : NAN); r.a[i] = a + b; }
    return srNorm(r);
}
static Ser srMul(Ser x, Ser y) {
    if (!x.ok || !y.ok) return srBad();
    Ser r = srC(0); r.v = x.v + y.v;
    for (int i = 0; i < SRN; i++) { double t = 0; for (int j = 0; j <= i; j++) t += x.a[j] * y.a[i - j]; r.a[i] = t; }
    return srNorm(r);
}
static Ser srInv(Ser y) {   /* 1 / y */
    y = srNorm(y); if (!y.ok || y.a[0] == 0 || isnan(y.a[0])) return srBad();
    Ser r = srC(0); r.v = -y.v; r.a[0] = 1 / y.a[0];
    for (int i = 1; i < SRN; i++) { double t = 0; for (int j = 1; j <= i; j++) t += y.a[j] * r.a[i - j]; r.a[i] = -t / y.a[0]; }
    return r;
}
static Ser srShift0(Ser u, int *okp) {   /* v ≥ 0 인 급수를 v = 0 꼴로 (함수의 인자) */
    if (!u.ok || u.v < 0) { *okp = 0; return u; }
    if (u.v > 0) { int k = u.v; memmove(u.a + k, u.a, sizeof(double) * (SRN - k)); for (int i = 0; i < k; i++) u.a[i] = 0; u.v = 0; }
    *okp = 1; return u;
}
static Ser srD(Ser u) { Ser r = srC(0); for (int i = 0; i + 1 < SRN; i++) r.a[i] = (i + 1) * u.a[i + 1]; r.a[SRN - 1] = NAN; return r; }   /* v = 0 꼴만 */
static Ser srI(Ser d, double c0) { Ser r = srC(c0); for (int i = 1; i < SRN; i++) r.a[i] = d.a[i - 1] / i; return r; }
static Ser srFn(int f, double nv, Ser u) {
    int ok; u = srShift0(u, &ok); if (!ok) return srBad();
    double u0 = u.a[0]; Ser du = srD(u), r;
    switch (f) {
    case F_SINR: case F_COSR: case F_SIN: case F_COS: {
        double k = (f == F_SIN || f == F_COS) ? M_PI / 180 : 1; Ser S = srC(sin(k * u0)), C = srC(cos(k * u0));
        for (int i = 1; i < SRN; i++) { double ts = 0, tc = 0; for (int j = 0; j < i; j++) { ts += C.a[j] * du.a[i - 1 - j]; tc += S.a[j] * du.a[i - 1 - j]; } S.a[i] = k * ts / i; C.a[i] = -k * tc / i; }
        r = (f == F_SINR || f == F_SIN) ? S : C; break;
    }
    case F_TANR: case F_TAN: {
        double k = f == F_TAN ? M_PI / 180 : 1; if (fabs(cos(k * u0)) < 1e-300) return srBad();
        Ser T = srC(tan(k * u0));   /* T' = k (1 + T²) u' */
        for (int i = 1; i < SRN; i++) { double t = 0; for (int j = 0; j < i; j++) { double q = (j == 0 ? 1 : 0); for (int m = 0; m <= j; m++) q += T.a[m] * T.a[j - m]; t += q * du.a[i - 1 - j]; } T.a[i] = k * t / i; }
        r = T; break;
    }
    case F_SINH: case F_COSH: {
        Ser S = srC(sinh(u0)), C = srC(cosh(u0));
        for (int i = 1; i < SRN; i++) { double ts = 0, tc = 0; for (int j = 0; j < i; j++) { ts += C.a[j] * du.a[i - 1 - j]; tc += S.a[j] * du.a[i - 1 - j]; } S.a[i] = ts / i; C.a[i] = tc / i; }
        r = f == F_SINH ? S : C; break;
    }
    case F_TANH: r = srMul(srFn(F_SINH, 0, u), srInv(srFn(F_COSH, 0, u))); { int o5; r = srShift0(r, &o5); if (!o5) return srBad(); } break;
    case F_ASINH: case F_ACOSH: case F_ATANH: case F_ERF: case F_ERFC: {   /* r = ∫ f′(u) u′ */
        Ser uu = srMul(u, u), d; int o5;
        if (f == F_ATANH) { if (!(fabs(u0) < 1)) return srBad(); d = srMul(du, srInv(srAdd(srC(1), srMul(srC(-1), uu)))); }
        else if (f == F_ERF || f == F_ERFC) {
            Ser w = srMul(srC(-1), uu); w = srShift0(w, &o5); if (!o5) return srBad(); Ser dw = srD(w), E = srC(exp(w.a[0]));
            for (int i = 1; i < SRN; i++) { double t = 0; for (int j = 0; j < i; j++) t += E.a[j] * dw.a[i - 1 - j]; E.a[i] = t / i; }
            d = srMul(du, srMul(srC((f == F_ERF ? 2 : -2) / sqrt(M_PI)), E));
        } else { Ser w = srAdd(uu, srC(f == F_ASINH ? 1 : -1)); w = srShift0(w, &o5); if (!o5 || !(w.a[0] > 0)) return srBad(); d = srMul(du, srInv(srFn(F_SQRT, 0, w))); }
        d = srShift0(d, &o5); if (!o5) return srBad();
        r = srI(d, symMath(f, u0, 0)); break;
    }
    case F_LN: case F_LOG10: {
        if (!(u0 > 0)) return srBad();
        Ser q = srMul(du, srInv(u)); int o2; q = srShift0(q, &o2); if (!o2) return srBad();
        r = srI(q, log(u0)); if (f == F_LOG10) for (int i = 0; i < SRN; i++) r.a[i] /= log(10); break;
    }
    case F_SQRT: case F_RT: {
        double p = f == F_SQRT ? 0.5 : 1 / nv; int odd = f == F_RT && nv == floor(nv) && fmod(fabs(nv), 2) == 1;
        if (u0 == 0 || (u0 < 0 && !odd)) return srBad();
        double sg = u0 < 0 ? -1 : 1; Ser w = srC(sg * pow(fabs(u0), p));   /* w' u = p w u' */
        for (int i = 1; i < SRN; i++) {   /* Σ_{j} w'_j u_{i-1-j} = p Σ w_j u'_{i-1-j} */
            double rhs = 0, lhs = 0; for (int j = 0; j < i; j++) rhs += w.a[j] * du.a[i - 1 - j];
            for (int j = 0; j < i - 1; j++) lhs += (j + 1) * w.a[j + 1] * u.a[i - 1 - j];
            w.a[i] = (p * rhs - lhs) / (i * u0);
        }
        r = w; break;
    }
    case F_ATANR: case F_ATAN: case F_ASINR: case F_ASIN: case F_ACOSR: case F_ACOS: {
        Ser uu = srMul(u, u), d;
        if (f == F_ATANR || f == F_ATAN) d = srMul(du, srInv(srAdd(srC(1), uu)));
        else { Ser one_m = srAdd(srC(1), srMul(srC(-1), uu)); int o3; one_m = srShift0(one_m, &o3); if (!o3 || !(one_m.a[0] > 0)) return srBad(); Ser rs = srFn(F_SQRT, 0, one_m); d = srMul(du, srInv(rs)); }
        int o4; d = srShift0(d, &o4); if (!o4) return srBad();
        double k = (f == F_ATAN || f == F_ASIN || f == F_ACOS) ? 180 / M_PI : 1, c0 = f == F_ATANR || f == F_ATAN ? atan(u0) : f == F_ASINR || f == F_ASIN ? asin(u0) : acos(u0);
        r = srI(d, c0); if (f == F_ACOSR || f == F_ACOS) for (int i = 1; i < SRN; i++) r.a[i] = -r.a[i];
        for (int i = 0; i < SRN; i++) r.a[i] *= k; break;
    }
    case F_ABS: if (u0 == 0) return srBad(); r = u; if (u0 < 0) for (int i = 0; i < SRN; i++) r.a[i] = -r.a[i]; break;
    default: return srBad();
    }
    r.v = 0; r.ok = 1; return srNorm(r);
}
static Ser srOf(Sym *s, double c, Env *env, Node *at) {
    switch (s->k) {
    case SY_N: return srC(s->v);
    case SY_PI: return srC(M_PI);
    case SY_V: return srC(syEv(s, 0, env, at));
    case SY_X: { Ser r = srC(c); r.a[1] = 1; return srNorm(r); }
    case SY_ADD: return srAdd(srOf(s->a, c, env, at), srOf(s->b, c, env, at));
    case SY_MUL: return srMul(srOf(s->a, c, env, at), srOf(s->b, c, env, at));
    case SY_POW: {
        Ser a = srOf(s->a, c, env, at);
        if (s->b->k == SY_N && s->b->v == floor(s->b->v) && fabs(s->b->v) <= 64) {
            int n = (int)fabs(s->b->v); Ser r = srC(1);
            for (int i = 0; i < n; i++) r = srMul(r, a);
            return s->b->v < 0 ? srInv(r) : r;
        }
        if (!syHasX(s->b)) { double p = syEv(s->b, 0, env, at); Ser r = srFn(F_RT, 1 / p, a); return r; }   /* u^p = rt(u, 1/p) (u > 0 쪽) */
        Ser l = srFn(F_LN, 0, a); Ser e = srMul(srOf(s->b, c, env, at), l); int ok; e = srShift0(e, &ok); if (!ok) return srBad();   /* u^v = exp(v ln u) */
        Ser r = srC(exp(e.a[0])); Ser de = srD(e);
        for (int i = 1; i < SRN; i++) { double t = 0; for (int j = 0; j < i; j++) t += r.a[j] * de.a[i - 1 - j]; r.a[i] = t / i; }
        return srNorm(r);
    }
    case SY_FN: return srFn(s->f, s->v, srOf(s->a, c, env, at));
    }
    return srBad();
}
static double srCoef(Ser s, int k) {   /* h^k 의 계수 (없으면 NaN) */
    if (!s.ok) return NAN; int i = k - s.v; if (s.v < 0) return NAN; if (i < 0) return 0; if (i >= SRN - 8) return NAN; return s.a[i];
}
/* setQuatroMode: 같은 멱급수를 256 비트로 (규칙은 위의 Ser 와 같음) */
static Q256 syEvQ(Sym *s, Q256 x, Env *env, Node *at);
typedef struct { Q256 a[SRN]; int v, ok; } SerQ;
static int qFinS(Q256 q) { return q.c <= 1; }
static SerQ sqC(Q256 x) { SerQ r; for (int i = 0; i < SRN; i++) r.a[i] = q_d(0); r.a[0] = x; r.v = 0; r.ok = qFinS(x); return r; }
static SerQ sqBad(void) { SerQ r = sqC(q_d(0)); r.ok = 0; return r; }
static SerQ sqNorm(SerQ s) {
    if (!s.ok) return s; int z = 0; while (z < SRN && s.a[z].c == 0) z++;
    if (z == SRN) { s.v = 0; return s; }
    if (z) { memmove(s.a, s.a + z, sizeof(Q256) * (SRN - z)); for (int i = SRN - z; i < SRN; i++) s.a[i] = q_nan(); s.v += z; }
    return s;
}
static SerQ sqAdd(SerQ x, SerQ y) {
    if (!x.ok || !y.ok) return sqBad();
    int v = x.v < y.v ? x.v : y.v; SerQ r = sqC(q_d(0)); r.v = v;
    for (int i = 0; i < SRN; i++) { int ix = i + v - x.v, iy = i + v - y.v; Q256 a = ix >= 0 && ix < SRN ? x.a[ix] : (ix < 0 ? q_d(0) : q_nan()), b = iy >= 0 && iy < SRN ? y.a[iy] : (iy < 0 ? q_d(0) : q_nan()); r.a[i] = q_add(a, b); }
    return sqNorm(r);
}
static SerQ sqMul(SerQ x, SerQ y) {
    if (!x.ok || !y.ok) return sqBad();
    SerQ r = sqC(q_d(0)); r.v = x.v + y.v;
    for (int i = 0; i < SRN; i++) { Q256 t = q_d(0); for (int j = 0; j <= i; j++) t = q_add(t, q_mul(x.a[j], y.a[i - j])); r.a[i] = t; }
    return sqNorm(r);
}
static SerQ sqSc(SerQ x, Q256 k) { for (int i = 0; i < SRN; i++) x.a[i] = q_mul(x.a[i], k); return x; }
static SerQ sqInv(SerQ y) {
    y = sqNorm(y); if (!y.ok || y.a[0].c != 1) return sqBad();
    SerQ r = sqC(q_d(0)); r.v = -y.v; r.a[0] = q_div(q_d(1), y.a[0]);
    for (int i = 1; i < SRN; i++) { Q256 t = q_d(0); for (int j = 1; j <= i; j++) t = q_add(t, q_mul(y.a[j], r.a[i - j])); r.a[i] = q_neg(q_div(t, y.a[0])); }
    return r;
}
static SerQ sqShift0(SerQ u, int *okp) {
    if (!u.ok || u.v < 0) { *okp = 0; return u; }
    if (u.v > 0) { int k = u.v; memmove(u.a + k, u.a, sizeof(Q256) * (SRN - k)); for (int i = 0; i < k; i++) u.a[i] = q_d(0); u.v = 0; }
    *okp = 1; return u;
}
static SerQ sqD(SerQ u) { SerQ r = sqC(q_d(0)); for (int i = 0; i + 1 < SRN; i++) r.a[i] = q_mul(q_d(i + 1), u.a[i + 1]); r.a[SRN - 1] = q_nan(); return r; }
static SerQ sqI(SerQ d, Q256 c0) { SerQ r = sqC(c0); for (int i = 1; i < SRN; i++) r.a[i] = q_div(d.a[i - 1], q_d(i)); return r; }
static SerQ sqFn(int f, double nv, SerQ u) {
    int ok; u = sqShift0(u, &ok); if (!ok) return sqBad();
    Q256 u0 = u.a[0]; SerQ du = sqD(u), r; Q256 one = q_d(1);
    switch (f) {
    case F_SINR: case F_COSR: case F_SIN: case F_COS: {
        int dg = f == F_SIN || f == F_COS; Q256 k = dg ? q_div(q_pi(), q_d(180)) : one;
        SerQ S = sqC(q_sin(u0, dg)), C = sqC(q_cos(u0, dg));
        for (int i = 1; i < SRN; i++) { Q256 ts = q_d(0), tc = q_d(0); for (int j = 0; j < i; j++) { ts = q_add(ts, q_mul(C.a[j], du.a[i - 1 - j])); tc = q_add(tc, q_mul(S.a[j], du.a[i - 1 - j])); } S.a[i] = q_div(q_mul(k, ts), q_d(i)); C.a[i] = q_neg(q_div(q_mul(k, tc), q_d(i))); }
        r = (f == F_SINR || f == F_SIN) ? S : C; break;
    }
    case F_TANR: case F_TAN: {
        int dg = f == F_TAN; Q256 k = dg ? q_div(q_pi(), q_d(180)) : one; if (q_cos(u0, dg).c == 0) return sqBad();
        SerQ T = sqC(q_tan(u0, dg));
        for (int i = 1; i < SRN; i++) { Q256 t = q_d(0); for (int j = 0; j < i; j++) { Q256 q = q_d(j == 0 ? 1 : 0); for (int m = 0; m <= j; m++) q = q_add(q, q_mul(T.a[m], T.a[j - m])); t = q_add(t, q_mul(q, du.a[i - 1 - j])); } T.a[i] = q_div(q_mul(k, t), q_d(i)); }
        r = T; break;
    }
    case F_SINH: case F_COSH: {
        SerQ S = sqC(q_sinh(u0)), C = sqC(q_cosh(u0));
        for (int i = 1; i < SRN; i++) { Q256 ts = q_d(0), tc = q_d(0); for (int j = 0; j < i; j++) { ts = q_add(ts, q_mul(C.a[j], du.a[i - 1 - j])); tc = q_add(tc, q_mul(S.a[j], du.a[i - 1 - j])); } S.a[i] = q_div(ts, q_d(i)); C.a[i] = q_div(tc, q_d(i)); }
        r = f == F_SINH ? S : C; break;
    }
    case F_TANH: r = sqMul(sqFn(F_SINH, 0, u), sqInv(sqFn(F_COSH, 0, u))); { int o5; r = sqShift0(r, &o5); if (!o5) return sqBad(); } break;
    case F_ASINH: case F_ACOSH: case F_ATANH: case F_ERF: case F_ERFC: {
        SerQ uu = sqMul(u, u), d; int o5;
        if (f == F_ATANH) { if (q_cmp(q_abs(u0), one) >= 0) return sqBad(); d = sqMul(du, sqInv(sqAdd(sqC(one), sqSc(uu, q_d(-1))))); }
        else if (f == F_ERF || f == F_ERFC) {
            SerQ w = sqSc(uu, q_d(-1)); w = sqShift0(w, &o5); if (!o5) return sqBad(); SerQ dw = sqD(w), E = sqC(q_exp(w.a[0]));
            for (int i = 1; i < SRN; i++) { Q256 t = q_d(0); for (int j = 0; j < i; j++) t = q_add(t, q_mul(E.a[j], dw.a[i - 1 - j])); E.a[i] = q_div(t, q_d(i)); }
            d = sqMul(du, sqSc(E, q_div(q_d(f == F_ERF ? 2 : -2), q_sqrt(q_pi()))));
        } else { SerQ w = sqAdd(uu, sqC(q_d(f == F_ASINH ? 1 : -1))); w = sqShift0(w, &o5); if (!o5 || !(w.a[0].c == 1 && !w.a[0].s)) return sqBad(); d = sqMul(du, sqInv(sqFn(F_SQRT, 0, w))); }
        d = sqShift0(d, &o5); if (!o5) return sqBad();
        r = sqI(d, qFnOf(f, u0, 0)); break;
    }
    case F_LN: case F_LOG10: {
        if (!(u0.c == 1 && !u0.s)) return sqBad();
        SerQ q = sqMul(du, sqInv(u)); int o2; q = sqShift0(q, &o2); if (!o2) return sqBad();
        r = sqI(q, q_ln(u0)); if (f == F_LOG10) r = sqSc(r, q_div(one, q_ln(q_d(10)))); break;
    }
    case F_SQRT: case F_RT: {
        Q256 p = f == F_SQRT ? q_d(0.5) : q_div(one, q_d(nv)); int odd = f == F_RT && nv == floor(nv) && fmod(fabs(nv), 2) == 1;
        if (u0.c == 0 || (u0.s && !odd)) return sqBad();
        Q256 au = q_abs(u0), w0 = f == F_SQRT ? q_sqrt(au) : q_rt(au, q_d(nv)); if (u0.s) w0 = q_neg(w0);
        SerQ w = sqC(w0);
        for (int i = 1; i < SRN; i++) {
            Q256 rhs = q_d(0), lhs = q_d(0); for (int j = 0; j < i; j++) rhs = q_add(rhs, q_mul(w.a[j], du.a[i - 1 - j]));
            for (int j = 0; j < i - 1; j++) lhs = q_add(lhs, q_mul(q_mul(q_d(j + 1), w.a[j + 1]), u.a[i - 1 - j]));
            w.a[i] = q_div(q_sub(q_mul(p, rhs), lhs), q_mul(q_d(i), u0));
        }
        r = w; break;
    }
    case F_ATANR: case F_ATAN: case F_ASINR: case F_ASIN: case F_ACOSR: case F_ACOS: {
        SerQ uu = sqMul(u, u), d;
        if (f == F_ATANR || f == F_ATAN) d = sqMul(du, sqInv(sqAdd(sqC(one), uu)));
        else { SerQ om = sqAdd(sqC(one), sqSc(uu, q_d(-1))); int o3; om = sqShift0(om, &o3); if (!o3 || !(om.a[0].c == 1 && !om.a[0].s)) return sqBad(); d = sqMul(du, sqInv(sqFn(F_SQRT, 0, om))); }
        int o4; d = sqShift0(d, &o4); if (!o4) return sqBad();
        int dg = f == F_ATAN || f == F_ASIN || f == F_ACOS;
        Q256 c0 = f == F_ATANR || f == F_ATAN ? q_atan(u0, 0) : f == F_ASINR || f == F_ASIN ? q_asin(u0, 0) : q_acos(u0, 0);
        r = sqI(d, c0); if (f == F_ACOSR || f == F_ACOS) for (int i = 1; i < SRN; i++) r.a[i] = q_neg(r.a[i]);
        if (dg) r = sqSc(r, q_div(q_d(180), q_pi())); break;
    }
    case F_ABS: if (u0.c == 0) return sqBad(); r = u; if (u0.s) r = sqSc(r, q_d(-1)); break;
    default: return sqBad();
    }
    r.v = 0; r.ok = 1; return sqNorm(r);
}
static SerQ sqOf(Sym *s, Q256 c, Env *env, Node *at) {
    switch (s->k) {
    case SY_N: return sqC(syq(s));
    case SY_PI: return sqC(q_pi());
    case SY_V: return sqC(syEvQ(s, q_d(0), env, at));
    case SY_X: { SerQ r = sqC(c); r.a[1] = q_d(1); return sqNorm(r); }
    case SY_ADD: return sqAdd(sqOf(s->a, c, env, at), sqOf(s->b, c, env, at));
    case SY_MUL: return sqMul(sqOf(s->a, c, env, at), sqOf(s->b, c, env, at));
    case SY_POW: {
        SerQ a = sqOf(s->a, c, env, at);
        if (s->b->k == SY_N && s->b->v == floor(s->b->v) && fabs(s->b->v) <= 64) {
            int n = (int)fabs(s->b->v); SerQ r = sqC(q_d(1));
            for (int i = 0; i < n; i++) r = sqMul(r, a);
            return s->b->v < 0 ? sqInv(r) : r;
        }
        SerQ l = sqFn(F_LN, 0, a); SerQ e = sqMul(sqOf(s->b, c, env, at), l); int ok; e = sqShift0(e, &ok); if (!ok) return sqBad();
        SerQ r = sqC(q_exp(e.a[0])); SerQ de = sqD(e);
        for (int i = 1; i < SRN; i++) { Q256 t = q_d(0); for (int j = 0; j < i; j++) t = q_add(t, q_mul(r.a[j], de.a[i - 1 - j])); r.a[i] = q_div(t, q_d(i)); }
        return sqNorm(r);
    }
    case SY_FN: return sqFn(s->f, s->v, sqOf(s->a, c, env, at));
    }
    return sqBad();
}
static Q256 sqCoef(SerQ s, int k) {
    if (!s.ok || s.v < 0) return q_nan(); int i = k - s.v; if (i < 0) return q_d(0); if (i >= SRN - 8) return q_nan(); return s.a[i];
}
static int syCount(Sym *s) { if (!s) return 0; int n = 1 + syCount(s->a); return n > 200000 ? n : n + syCount(s->b); }
static _Thread_local Q256 TYQ;   /* setQuatroMode: 테일러의 점 c (quatro) */
static Sym *tyCoef(Sym *d, double c, int k, Env *env, Node *at, const char *who) {   /* d (k 번째 도함수) 의 c 에서의 값 · 식 */
    double v = syEv(d, c, env, at);   /* 정리하기 전의 식으로 (정리는 0 × ∞ 를 0 으로 만듦) */
    if (isfinite(v)) return sySimp(syRepX(d, syNQ(c, TYQ)));
    double L = limSymAt(d, c, 0, -1, env, at), R = limSymAt(d, c, 0, 1, env, at);
    if (isfinite(L) && isfinite(R) && fabs(L - R) <= 1e-12 * fmax(1, fabs(L))) return syN(L == R ? L : (L + R) / 2);
    char *t = fmt_float(c); char m[48]; snprintf(m, sizeof m, "%s", t); free(t);
    if (k == 0) RT(at, "%s: x = %s 에서 함수가 정의되지 않고 극한도 없습니다 (끊긴 곳 · 정의역 밖)", who, m);
    RT(at, "%s: x = %s 에서 %d 번 미분할 수 없습니다 (뾰족한 곳 · 끊긴 곳 · 정의역 끝 — |x| 의 0 · sqrt 의 0)", who, m, k);
    return syN(NAN);
}
static Sym *taylorSym(Node *fe, Env *env, double c, int n, Node *at, const char *who) {
    if (!isfinite(c)) RT(at, "%s 의 점 x = c 는 유한한 수입니다", who);
    if (n < 0 || n > 20) RT(at, "taylor 의 차수는 0 ~ 20 입니다 (받은 값: %d)", n);
    Sym *d = sySimp(syBuild(fe, env)), *r = NULL; double fact = 1; Q256 factq = q_d(1); Ser SR; SerQ *SQ_ = NULL; int srDone = 0;
    if (!JB_QMODE) TYQ = q_d(c);
    Sym *xc = c == 0 && TYQ.c == 0 ? sy(SY_X) : syB(SY_ADD, sy(SY_X), syNQ(-c, q_neg(TYQ)));
    int ser = 0;   /* 1 = 멱급수로만 (f 가 c 에서 정의되지 않음 · 도함수 식이 너무 커짐) */
    for (int k = 0; k <= n; k++) {
        if (k) { fact *= k; factq = q_mul(factq, q_d(k)); }
        if (k && !ser) { d = sySimp(syD(d, at)); if (syCount(d) > 20000) ser = 1; }
        Sym *a;
        {   /* 도함수 식이 c 에서 정의되면 기호로 · 아니면 멱급수의 계수 × k! */
            double v = ser ? NAN : syEv(d, c, env, at);
            if (k == 0 && !isfinite(v)) ser = 1;   /* 0/0 꼴 (x/(e^x − 1) 의 0) — 도함수도 같은 꼴이라 멱급수로 끝까지 */
            if (isfinite(v)) a = sySimp(syRepX(d, syNQ(c, TYQ)));
            else if (JB_QMODE) {   /* 256 비트 멱급수 */
                if (!srDone) { SQ_ = malloc(sizeof(SerQ)); *SQ_ = sqOf(sySimp(syBuild(fe, env)), TYQ, env, at); srDone = 1; }
                Q256 cv = sqCoef(*SQ_, k);
                if (cv.c <= 1) { Q256 aq = q_mul(cv, factq); a = syNQ(q_tod(aq), aq); }
                else { if (ser && k) RT(at, "%s: %d 번째 도함수의 식이 너무 커졌고 멱급수로도 구할 수 없습니다 — 차수를 낮춥니다", who, k); a = tyCoef(d, c, k, env, at, who); }
            }
            else {
                if (!srDone) { SR = srOf(sySimp(syBuild(fe, env)), c, env, at); srDone = 1; }
                double cv = srCoef(SR, k);
                if (isfinite(cv)) a = syN(cv * fact);
                else { if (ser && k) RT(at, "%s: %d 번째 도함수의 식이 너무 커졌고 멱급수로도 구할 수 없습니다 — 차수를 낮춥니다", who, k); a = tyCoef(d, c, k, env, at, who); }
            }
        }
        if (syIsN(a, 0)) continue;
        Sym *t = k == 0 ? a : syB(SY_MUL, syB(SY_MUL, a, syNQ(1 / fact, q_div(q_d(1), factq))), k == 1 ? xc : syB(SY_POW, xc, syN(k)));
        r = r ? syB(SY_ADD, r, t) : t;
    }
    free(SQ_);
    return sySimp(r ? r : syN(0));
}
static Q256 syEvQ(Sym *s, Q256 x, Env *env, Node *at);
static int syHasXk(Sym *s) { return s && (s->k == SY_X || syHasXk(s->a) || syHasXk(s->b)); }
static Q256 evQ(Node *a, Env *env) {   /* 값 (quatro) — setQuatroMode 면 식으로 펼쳐 256 비트로 (6.2831853… · 2 * pi() 가 double 을 거치지 않음) */
    if (JB_QMODE && a->ty != TY_STRING) {
        int so = SY_SOFT, fa = SY_FAILED; SY_SOFT = 1; SY_FAILED = 0;
        Sym *s = syBuild(a, env); int bad = SY_FAILED || syHasXk(s); SY_SOFT = so; SY_FAILED = fa;
        if (!bad) return syEvQ(s, q_d(0), env, a);
    }
    Value v = ev(a, env); Q256 q = qd_of(v); v_free(&v); return q;
}
Q256 avm_evq(Node *a, Env *env) { return evQ(a, env); }
static Q256 TAGQ;   /* setQuatroMode: tagnVal 의 값 (quatro) */
static double tagnSlope(Node *e, Env *env) {   /* 1 차 테일러의 기울기 (메울 수 있는 점도 멱급수로) */
    double c = e->args.n > 1 ? evn(e->args.v[1], env) : xNow(env, e);
    if (JB_QMODE) TYQ = e->args.n > 1 ? evQ(e->args.v[1], env) : xNowQ(env, e);
    Sym *p = taylorSym(e->args.v[0], env, c, 1, e, "tagnVal");
    Sym *dp = sySimp(syD(p, e));
    if (JB_QMODE) { TAGQ = syEvQ(dp, TYQ, env, e); return q_tod(TAGQ); }
    return syEv(dp, c, env, e);
}
static Sym *tySym(Node *e, Env *env) {   /* taylor · tagn → 다항식 */
    if (JB_QMODE) TYQ = evQ(e->args.v[1], env);
    if (e->symQ == 4) return taylorSym(e->args.v[0], env, evn(e->args.v[1], env), (int)evn(e->args.v[2], env), e, "taylor");
    return taylorSym(e->args.v[0], env, evn(e->args.v[1], env), 1, e, "tagn");
}
/* ode · odeSystem (0.11.1): dy/dt = f(t, y) 를 처음 값에서 걸어감 — Dormand–Prince 5(4) 적응 걸음 (SciPy RK45 와 같은 방법)
 *   한 걸음에 기울기 7 번 (마지막 = 다음 걸음의 처음 · FSAL) · 5 차 답으로 가고 4 차와의 차이로 오차를 짐작
 *   · 오차 ≤ 1 (허용치: 상대 1e-13 · 절대 1e-15 · 변수마다 · 정확한 답과 약 1e-13) 이면 받아들임 · 걸음 h ← h · min(5, max(0.2, 0.9 err^(−1/5)))
 *   · 식은 실행기로 계산 (t · y · 상태 변수 칸을 가진 작은 환경) · 걸음 100 만 번을 넘으면 오류 (굳은 방정식일 수 있음) */
typedef struct { int n; Node **f; Env *ev; Slot *ts, *ys[32]; Node *at; long steps; int soft, bad; } Ode;   /* soft = 그래프 안 (JB_NANOK) — 오류 대신 bad = 1 → NaN (선이 끊김) */
static void odeF(Ode *O, double t, const double *y, double *dy) {
    O->ts->v = v_num(t); for (int i = 0; i < O->n; i++) O->ys[i]->v = v_num(y[i]);
    for (int i = 0; i < O->n; i++) {
        Value r = ev(O->f[i], O->ev); double v = r.k == V_NUM ? r.u.n : NAN; v_free(&r);
        if (!isfinite(v) && O->soft) { O->bad = 1; dy[i] = 0; continue; }
        if (!isfinite(v)) { char *a = fmt_float(t); char m[48]; snprintf(m, sizeof m, "%s", a); free(a); RT(O->f[i], "ode: t = %s 에서 기울기 식이 정의되지 않거나 무한대입니다 (답이 그 전에 끝없이 커짐 · 정의역 밖)", m); }
        dy[i] = v;
    }
}
static void odeGo(Ode *O, double t, double t1, double *y, double *h, double *k1) {   /* t → t1 (h = 다음 걸음 짐작 · k1 = t 에서의 기울기 · 둘 다 이어 씀) */
    static const double c2 = 1 / 5.0, c3 = 3 / 10.0, c4 = 4 / 5.0, c5 = 8 / 9.0,
        a21 = 1 / 5.0, a31 = 3 / 40.0, a32 = 9 / 40.0, a41 = 44 / 45.0, a42 = -56 / 15.0, a43 = 32 / 9.0,
        a51 = 19372 / 6561.0, a52 = -25360 / 2187.0, a53 = 64448 / 6561.0, a54 = -212 / 729.0,
        a61 = 9017 / 3168.0, a62 = -355 / 33.0, a63 = 46732 / 5247.0, a64 = 49 / 176.0, a65 = -5103 / 18656.0,
        b1 = 35 / 384.0, b3 = 500 / 1113.0, b4 = 125 / 192.0, b5 = -2187 / 6784.0, b6 = 11 / 84.0,
        e1 = 71 / 57600.0, e3 = -71 / 16695.0, e4 = 71 / 1920.0, e5 = -17253 / 339200.0, e6 = 22 / 525.0, e7 = -1 / 40.0;
    const double RT_ = 1e-13, AT_ = 1e-15; int n = O->n; double dir = t1 >= t ? 1 : -1;
    double k2[32], k3[32], k4[32], k5[32], k6[32], k7[32], yt[32], yn[32];
    while ((t1 - t) * dir > 0 && !O->bad) {
        double hh = fabs(*h); if (hh > fabs(t1 - t)) hh = fabs(t1 - t);
        double hs = hh * dir; int last = hh == fabs(t1 - t);
        for (int i = 0; i < n; i++) yt[i] = y[i] + hs * a21 * k1[i];                                                        odeF(O, t + c2 * hs, yt, k2);
        for (int i = 0; i < n; i++) yt[i] = y[i] + hs * (a31 * k1[i] + a32 * k2[i]);                                       odeF(O, t + c3 * hs, yt, k3);
        for (int i = 0; i < n; i++) yt[i] = y[i] + hs * (a41 * k1[i] + a42 * k2[i] + a43 * k3[i]);                         odeF(O, t + c4 * hs, yt, k4);
        for (int i = 0; i < n; i++) yt[i] = y[i] + hs * (a51 * k1[i] + a52 * k2[i] + a53 * k3[i] + a54 * k4[i]);           odeF(O, t + c5 * hs, yt, k5);
        for (int i = 0; i < n; i++) yt[i] = y[i] + hs * (a61 * k1[i] + a62 * k2[i] + a63 * k3[i] + a64 * k4[i] + a65 * k5[i]); odeF(O, t + hs, yt, k6);
        for (int i = 0; i < n; i++) yn[i] = y[i] + hs * (b1 * k1[i] + b3 * k3[i] + b4 * k4[i] + b5 * k5[i] + b6 * k6[i]);
        double tn = last ? t1 : t + hs;
        odeF(O, tn, yn, k7);
        if (O->bad) return;
        double err = 0;
        for (int i = 0; i < n; i++) {
            double ei = hs * (e1 * k1[i] + e3 * k3[i] + e4 * k4[i] + e5 * k5[i] + e6 * k6[i] + e7 * k7[i]);
            double sc = AT_ + RT_ * fmax(fabs(y[i]), fabs(yn[i])), q = ei / sc; err += q * q;
        }
        err = sqrt(err / n);
        if (++O->steps > 1000000 && O->soft) { O->bad = 1; return; }
        if (O->steps > 1000000) RT(O->at, "ode: 걸음이 100 만 번을 넘었습니다 — 굳은 (stiff) 방정식이거나 답이 끝없이 커집니다");
        double fac = err == 0 ? 5 : 0.9 * pow(err, -0.2); if (fac > 5) fac = 5; if (fac < 0.2) fac = 0.2;
        if (err <= 1) { t = tn; for (int i = 0; i < n; i++) { y[i] = yn[i]; k1[i] = k7[i]; } if (!last || fac > 1) *h = hh * fac; }
        else { *h = hh * fac; if (*h < 1e-14 * fmax(1, fabs(t)) && O->soft) { O->bad = 1; return; } if (*h < 1e-14 * fmax(1, fabs(t))) RT(O->at, "ode: 걸음이 너무 작아졌습니다 — 이 근처에서 답이 끊기거나 굳은 (stiff) 방정식입니다"); }
        if (O->soft) for (int i = 0; i < n; i++) if (fabs(y[i]) > 1e12) { O->bad = 1; return; }   /* 그래프: 화면 밖으로 끝없이 커짐 → 거기서 끊음 (점근선까지 걸음을 줄이며 가지 않음) */
    }
}
static double odeH0(Ode *O, double t0, double t1, const double *y, const double *k1) {   /* 처음 걸음 짐작 (Hairer 의 방법 줄임) */
    double d0 = 0, d1 = 0; for (int i = 0; i < O->n; i++) { double sc = 1e-15 + 1e-13 * fabs(y[i]); d0 += (y[i] / sc) * (y[i] / sc); d1 += (k1[i] / sc) * (k1[i] / sc); }
    d0 = sqrt(d0 / O->n); d1 = sqrt(d1 / O->n);
    double h = (d0 < 1e-5 || d1 < 1e-5) ? 1e-6 : 0.01 * d0 / d1;
    double span = fabs(t1 - t0); if (h > span) h = span; if (h < 1e-12 * fmax(1, span)) h = 1e-12 * fmax(1, span);
    return h;
}
static void odeOpen(Ode *O, Node *at, Env *env, Node **f, const char **nm, int n) {
    memset(O, 0, sizeof *O); O->n = n; O->f = f; O->at = at; O->ev = env_new(env);
    O->ts = env_def(O->ev, jb_in("t"), TY_FLOAT, NULL, v_num(0));
    for (int i = 0; i < n; i++) O->ys[i] = env_def(O->ev, jb_in(nm[i]), TY_FLOAT, NULL, v_num(0));
}
static void odeClose(Ode *O) { for (int i = 0; i < O->ev->n; i++) { v_free(&O->ev->s[i]->v); free(O->ev->s[i]); } free(O->ev->s); free(O->ev); }
static Value odeQuery(Node *e, Env *env) {
    if (e->symQ == 7) {
        double t0 = evn(e->args.v[1], env), t1 = evn(e->args.v[2], env), y = evn(e->args.v[3], env);
        if (!isfinite(t0) || !isfinite(t1) || !isfinite(y)) RT(e, "ode 의 시간 · 처음 값은 유한한 수입니다");
        Ode O; Node *f[1] = {e->args.v[0]}; const char *nm[1] = {"y"}; odeOpen(&O, e, env, f, nm, 1); O.soft = JB_NANOK;
        double k1[1]; odeF(&O, t0, &y, k1); double h = O.bad ? 0 : odeH0(&O, t0, t1, &y, k1);
        if (!O.bad) odeGo(&O, t0, t1, &y, &h, k1);
        odeClose(&O); return v_num(O.bad || !isfinite(y) ? NAN : y);
    }
    Node *L = e->args.v[0]; int n = L->args.n; const char *nm[32]; double y[32], k1[32];
    for (int i = 0; i < n; i++) { nm[i] = e->args.v[1 + i]->argKey; y[i] = evn(e->args.v[1 + i], env); if (!isfinite(y[i])) RT(e->args.v[1 + i], "'%s' 의 처음 값은 유한한 수입니다", nm[i]); }
    double t0 = evn(e->args.v[1 + n], env), t1 = evn(e->args.v[2 + n], env), sv = evn(e->args.v[3 + n], env);
    if (!isfinite(t0) || !isfinite(t1)) RT(e, "odeSystem 의 시간은 유한한 수입니다");
    if (!(sv >= 1 && sv <= 1000000 && sv == floor(sv))) RT(e->args.v[3 + n], "odeSystem 의 칸 수는 1 ~ 1000000 의 정수입니다");
    int steps = (int)sv;
    Ode O; odeOpen(&O, e, env, L->args.v, nm, n);
    Value R = v_list(0);
    #define ROW(tt) do { Value r = v_list(0); list_push(r.u.l, v_num(tt)); for (int i = 0; i < n; i++) list_push(r.u.l, v_num(y[i])); list_push(R.u.l, r); } while (0)
    ROW(t0);
    odeF(&O, t0, y, k1); double h = odeH0(&O, t0, t1, y, k1), t = t0;
    for (int k = 1; k <= steps; k++) { double tk = k == steps ? t1 : t0 + (t1 - t0) * k / steps; odeGo(&O, t, tk, y, &h, k1); t = tk; ROW(t); }
    #undef ROW
    odeClose(&O); return R;
}
/* solve (0.11.1): f(x) = 0 인 x
 *   solve(f(x), x = x0): 뉴턴 (기울기는 기호 미분 · 0 이면 수치) · 걸음은 |f| 가 줄 때까지 반씩 (멀리 튀지 않게) · 걸음이 double 의 끝자리만큼 작아지면 멈춤
 *   solve(f(x), x = a, b): f(a) · f(b) 부호가 다르면 반씩 나눠 이웃한 두 double 까지 (구간 안의 근 · 끝자리까지 정확)
 *   끝: 이웃 double 중 |f| 가 가장 작은 것 · |f| 가 0 근처가 아니면 근이 아님 (오류 · 1/x 의 0 같은 끊긴 곳도) */
static double sF(Sym *f, double x, Env *env, Node *at) { return syEv(f, x, env, at); }
/* 두 배 정밀도 (double-double · 약 32자리) 로 f 를 계산 — 근 후보 (이웃한 double) 중 진짜 가까운 것을 고를 때만
 *   + − × ÷ · 정수 거듭제곱 · sqrt · pi 는 두 배로 · 그 밖의 함수는 double (오차가 그 함수의 값 하나뿐) */
typedef struct { double h, l; } DD;
static DD ddS(double a, double b) { double s = a + b, z = s - a, e = (a - (s - z)) + (b - z); return (DD){s, e}; }
static DD ddN(DD a) { double s = a.h + a.l; return (DD){s, a.l - (s - a.h)}; }
static DD ddAdd(DD a, DD b) { DD s = ddS(a.h, b.h); s.l += a.l + b.l; return ddN(s); }
static DD ddMul(DD a, DD b) { double p = a.h * b.h, e = fma(a.h, b.h, -p); e += a.h * b.l + a.l * b.h; return ddN((DD){p, e}); }
static DD ddDiv(DD a, DD b) { double q = a.h / b.h; DD r = ddAdd(a, ddMul((DD){-q, 0}, b)); double q2 = (r.h + r.l) / b.h; return ddN((DD){q, q2}); }
static DD ddEv(Sym *s, double x, Env *env, Node *at) {
    switch (s->k) {
    case SY_N: return (DD){s->v, 0};
    case SY_X: return (DD){x, 0};
    case SY_PI: return (DD){3.141592653589793, 1.2246467991473532e-16};
    case SY_ADD: return ddAdd(ddEv(s->a, x, env, at), ddEv(s->b, x, env, at));
    case SY_MUL: return ddMul(ddEv(s->a, x, env, at), ddEv(s->b, x, env, at));
    case SY_POW: {
        if (s->b->k == SY_N && s->b->v == floor(s->b->v) && fabs(s->b->v) <= 64) {
            DD a = ddEv(s->a, x, env, at), r = {1, 0}; int n = (int)fabs(s->b->v);
            while (n) { if (n & 1) r = ddMul(r, a); n >>= 1; if (n) a = ddMul(a, a); }
            return s->b->v < 0 ? ddDiv((DD){1, 0}, r) : r;
        }
        return (DD){syEv(s, x, env, at), 0};
    }
    case SY_FN:
        if (s->f == F_SQRT) { DD a = ddEv(s->a, x, env, at); double r = sqrt(a.h); if (!(r > 0)) return (DD){r, 0}; DD e = ddAdd(a, ddMul((DD){-r, 0}, (DD){r, 0})); return ddN((DD){r, (e.h + e.l) / (2 * r)}); }
        return (DD){syEv(s, x, env, at), 0};
    default: return (DD){syEv(s, x, env, at), 0};
    }
}
static double ddAbs(Sym *f, double x, Env *env, Node *at) { DD v = ddEv(f, x, env, at); double r = fabs(v.h + v.l); return isnan(v.h) ? INFINITY : r; }
static double ddPick(Sym *f, double x, Env *env, Node *at) {   /* x 와 앞뒤 4 개의 double 중 |f| (두 배 정밀도) 가 가장 작은 것 */
    double best = x, bv = ddAbs(f, x, env, at), l = x, r = x;
    for (int i = 0; i < 4; i++) {
        l = nextafter(l, -INFINITY); r = nextafter(r, INFINITY);
        double vl = ddAbs(f, l, env, at), vr = ddAbs(f, r, env, at);
        if (vl < bv) { bv = vl; best = l; } if (vr < bv) { bv = vr; best = r; }
    }
    return best;
}
static char *fx6(double v) { return fmt_float(v); }
static double solveNewton(Sym *f, Sym *df, double x0, Env *env, Node *at) {
    double x = x0, fx = sF(f, x, env, at), f0 = fabs(fx);
    if (!isfinite(fx)) { char *t = fx6(x0); char m[48]; snprintf(m, sizeof m, "%s", t); free(t); RT(at, "solve: 시작값 x = %s 에서 식이 정의되지 않습니다 — 다른 시작값을 넣습니다", m); }
    int ok = fx == 0;
    for (int it = 0; it < 200 && !ok; it++) {
        double d = sF(df, x, env, at);
        if (!isfinite(d) || d == 0) { double h = 1e-7 * fmax(1, fabs(x)); d = (sF(f, x + h, env, at) - sF(f, x - h, env, at)) / (2 * h); }
        if (!isfinite(d) || d == 0) break;
        double st = fx / d, xn = x, fn = fx; int k;
        for (k = 0; k < 60; k++) { xn = x - st; fn = sF(f, xn, env, at); if (isfinite(fn) && fabs(fn) < fabs(fx)) break; st /= 2; }
        if (k == 60) { ok = fabs(st) <= 4 * fabs(nextafter(x, INFINITY) - x) || fabs(x - (x - st)) == 0; break; }
        int tiny = fabs(xn - x) <= 2 * fabs(nextafter(x, INFINITY) - x);
        x = xn; fx = fn;
        if (fx == 0 || tiny) { ok = 1; break; }
    }
    if (ok) { x = ddPick(f, x, env, at); fx = sF(f, x, env, at); }
    if (!ok || !(fabs(fx) <= 1e-9 * fmax(1, f0))) { char *t = fx6(x0); char m[48]; snprintf(m, sizeof m, "%s", t); free(t); RT(at, "solve: x = %s 근처에서 근 (f(x) = 0) 을 찾지 못했습니다 — 근이 없거나 (x² + 1) 시작값이 멉니다 · 구간을 알면 solve(f(x), x = a, b)", m); }
    return x == 0 ? 0 : x;   /* −0 은 0 */
}
static double solveBracket(Sym *f, double a, double b, Env *env, Node *at) {
    if (a > b) { double t = a; a = b; b = t; }
    double fa = sF(f, a, env, at), fb = sF(f, b, env, at), sc = fmax(1, fmax(fabs(fa), fabs(fb)));
    if (!isfinite(fa) || !isfinite(fb)) RT(at, "solve: 구간의 끝 (x = a 또는 b) 에서 식이 정의되지 않습니다");
    if (fa == 0) return a; if (fb == 0) return b;
    if ((fa > 0) == (fb > 0)) RT(at, "solve: f(a) 와 f(b) 의 부호가 같습니다 — 구간 [a, b] 안에서 부호가 바뀌어야 근이 있다고 알 수 있습니다 (시작값 하나로: solve(f(x), x = x0))");
    for (int it = 0; it < 2200; it++) {
        double m = a + (b - a) / 2; if (!(m > a && m < b)) break;
        double fm = sF(f, m, env, at);
        if (fm == 0) return m;
        if (!isfinite(fm)) RT(at, "solve: 구간 안에서 식이 정의되지 않는 곳이 있습니다 (끊긴 곳 · 정의역 밖) — 구간을 좁힙니다");
        if ((fm > 0) == (fa > 0)) { a = m; fa = fm; } else { b = m; fb = fm; }
    }
    double r = ddPick(f, fabs(fa) <= fabs(fb) ? a : b, env, at), fr = fmin(fabs(fa), fabs(fb));
    if (!(fr <= 1e-6 * sc)) RT(at, "solve: 구간 안에서 부호가 바뀌는 곳은 근이 아니라 끊긴 곳입니다 (예: 1/x 의 0 · tan 의 극) — 구간을 바꿉니다");
    return r == 0 ? 0 : r;
}
static double solveAll(Node *e, Env *env) {
    Sym *f = sySimp(syBuild(e->args.v[0], env));
    double a = evn(e->args.v[1], env);
    if (!isfinite(a)) RT(e->args.v[1], "solve 의 시작값 · 구간은 유한한 수입니다");
    if (e->args.n > 2) { double b = evn(e->args.v[2], env); if (!isfinite(b)) RT(e->args.v[2], "solve 의 구간은 유한한 수입니다"); return solveBracket(f, a, b, env, e); }
    Sym *df = sySimp(syD(f, e));
    return solveNewton(f, df, a, env, e);
}
/* ───────── setQuatroMode (0.11.1): 256 비트로 계산하는 쪽 ─────────
 *   식 (Sym) 의 숫자는 qv 에 quatro 값도 들고 다님 (sySimp 이 합치는 계수도) · 값은 syEvQ
 *   lim: 기호 극한 (limS · limQuot · limInfInf) 을 그대로 옮긴 limSQ … — 꼴을 고르는 판단 (부호 · 가장 큰 항) 은 double 로 · 값은 quatro
 *   solve: 뉴턴 · 반씩 나누기를 quatro 로 · ode: Gragg–Bulirsch–Stoer (중점법 + 외삽 · 차수를 올려 가며) — 상대 허용치 1e-66 */
static Q256 qFnOf(int f, Q256 u, double nv) {
    switch (f) {
    case F_SIN: return q_sin(u, 1); case F_COS: return q_cos(u, 1); case F_TAN: return q_tan(u, 1);
    case F_ASIN: return q_asin(u, 1); case F_ACOS: return q_acos(u, 1); case F_ATAN: return q_atan(u, 1);
    case F_SINR: return q_sin(u, 0); case F_COSR: return q_cos(u, 0); case F_TANR: return q_tan(u, 0);
    case F_ASINR: return q_asin(u, 0); case F_ACOSR: return q_acos(u, 0); case F_ATANR: return q_atan(u, 0);
    case F_SQRT: return q_sqrt(u); case F_LN: return u.c == 0 ? q_neg(q_div(q_d(1), q_d(0))) : q_ln(u); case F_LOG10: return u.c == 0 ? q_neg(q_div(q_d(1), q_d(0))) : q_log10(u);
    case F_ABS: return q_abs(u);
    case F_SINH: return q_sinh(u); case F_COSH: return q_cosh(u); case F_TANH: return q_tanh(u);
    case F_ASINH: return q_asinh(u); case F_ACOSH: return q_acosh(u); case F_ATANH: return q_atanh(u);
    case F_GAMMA: return q_gamma(u); case F_LNGAM: return q_lgamma(u); case F_ERF: return q_erf(u); case F_ERFC: return q_erfc(u);
    case F_POLY: return nv == floor(nv) && nv >= 0 && nv <= 20 ? q_polygamma((int)nv, u) : q_nan();
    case F_RT: return q_rt(u, q_d(nv));
    }
    return q_nan();
}
static Q256 syEvQ(Sym *s, Q256 x, Env *env, Node *at) {
    switch (s->k) {
    case SY_N: return syq(s);
    case SY_X: return x;
    case SY_PI: return q_pi();
    case SY_V: {
        if (s->n->name[0] == 1) return q_d(0.7310585786300049);
        Env *e = s->dyn >= 0 ? SYE[s->dyn] : s->cn ? rt_fn_base(s->cn, env) : env;
        Value v = ev(s->n, e); Q256 r = v.k == V_NUM || v.k == V_QD || v.k == V_BIG ? qd_of(v) : v.k == V_CPX && v.u.cx[1] == 0 ? q_d(v.u.cx[0]) : q_nan(); int bad = r.c == 3 && v.k != V_NUM && v.k != V_QD; v_free(&v);
        if (bad) RT(s->n, "dfc · lim: 변수 '%s' 은(는) 숫자여야 합니다", s->n->name);
        return r;
    }
    case SY_ADD: return q_add(syEvQ(s->a, x, env, at), syEvQ(s->b, x, env, at));
    case SY_MUL: return q_mul(syEvQ(s->a, x, env, at), syEvQ(s->b, x, env, at));
    case SY_POW: { Q256 a = syEvQ(s->a, x, env, at); if (s->b->k == SY_N && s->b->v == -1 && !s->b->hq) return q_div(q_d(1), a); return q_pow(a, syEvQ(s->b, x, env, at)); }
    case SY_FN: return qFnOf(s->f, syEvQ(s->a, x, env, at), s->v);
    }
    return q_nan();
}
#define QNAN_ (q_nan())
static int qNan(Q256 q) { return q.c == 3; }
static int qInf(Q256 q) { return q.c == 2; }
static int qZero(Q256 q) { return q.c == 0; }
static int qFin(Q256 q) { return q.c <= 1; }
static int qPos(Q256 q) { return q.c != 0 && q.c != 3 && !q.s; }
static Q256 qInfS(int neg) { Q256 r = q_div(q_d(1), q_d(0)); return neg ? q_neg(r) : r; }
static Q256 limSQ(Sym *f, double c, Q256 cq, int sd, Env *env, Node *at, int d);
static Q256 limQuotQ(Sym *num, Sym *den, double c, Q256 cq, int sd, Env *env, Node *at, int d) {
    if (d > 10) return QNAN_;
    Q256 a = limSQ(num, c, cq, sd, env, at, d + 1), b = limSQ(den, c, cq, sd, env, at, d + 1);
    if (qNan(a) || qNan(b)) return QNAN_;
    if (!qZero(b) && qFin(b)) return q_div(a, b);
    if (qInf(b) && qFin(a)) return q_d(0);
    if (qZero(b) && !qZero(a)) { double sg = sgnNear(den, c, sd, env, at); if (!sg) return QNAN_; return qInfS(qPos(a) != (sg > 0)); }
    if (qInf(a) && qInf(b) && d < 8) {
        Sym *g = domTerm(num, c, sd, env, at);
        if (g) {
            Sym *gi = syRecip(g); double gs = sgnNear(gi, c, sd, env, at);
            if (gs) { Q256 r = limQuotQ(syMulIn(gi, num, gs), syMulIn(gi, den, gs), c, cq, sd, env, at, d + 2); if (!qNan(r)) return r; }
        }
    }
    Sym *n2 = sySimp(syD(num, at)), *d2 = sySimp(syD(den, at));
    return limQuotQ(n2, d2, c, cq, sd, env, at, d + 1);
}
static Q256 fnLimQ(int f, Q256 u, Sym *arg, double c, int sd, Env *env, Node *at) {
    if (qInf(u)) {
        int pos = qPos(u); Q256 h = q_div(q_pi(), q_d(2));
        switch (f) {
        case F_ATANR: return pos ? h : q_neg(h);
        case F_ATAN: return q_d(pos ? 90 : -90);
        case F_SQRT: case F_LN: case F_LOG10: return pos ? u : QNAN_;
        case F_ABS: case F_COSH: return qInfS(0);
        case F_SINH: case F_ASINH: return u;
        case F_TANH: case F_ERF: return q_d(pos ? 1 : -1);
        case F_ERFC: return q_d(pos ? 0 : 2);
        case F_ACOSH: case F_GAMMA: case F_LNGAM: return pos ? u : QNAN_;
        default: return QNAN_;
        }
    }
    double ud = q_tod(u);
    if ((f == F_LN || f == F_LOG10) && qZero(u)) return sgnNear(arg, c, sd, env, at) > 0 ? qInfS(1) : QNAN_;
    if (f == F_TANR && fabs(cos(ud)) < 1e-9) return QNAN_;
    if (f == F_TAN && fabs(cos(ud * M_PI / 180)) < 1e-9) return QNAN_;
    if (f == F_SQRT && qZero(u)) return sgnNear(arg, c, sd, env, at) >= 0 ? q_d(0) : QNAN_;
    Q256 v = qFnOf(f, u, fnLimV); return qFin(v) ? v : QNAN_;
}
static Q256 limInfInfQ(Sym *f, double c, Q256 cq, int sd, Env *env, Node *at, int d) {
    if (d > 30) return QNAN_;
    Sym *t[128]; int n = addTerms(sySimp(f), t, 0, 128);
    {
        Sym *rest = NULL, *prod = NULL; int nl = 0;
        for (int i = 0; i < n; i++) { double k; Q256 kq; Sym *r; splitCoefQ(t[i], &k, &kq, &r);
            if (r && r->k == SY_FN && r->f == F_LN) { Sym *q = qIs(kq, 1) ? r->a : syB(SY_POW, r->a, syNQ(k, kq)); prod = prod ? syB(SY_MUL, prod, q) : q; nl++; }
            else rest = rest ? syB(SY_ADD, rest, t[i]) : t[i]; }
        if (nl >= 2) {
            Q256 L = limSQ(sySimp(syF(F_LN, sySimp(prod))), c, cq, sd, env, at, d + 1), R = rest ? limSQ(rest, c, cq, sd, env, at, d + 1) : q_d(0);
            if (!qNan(L) && !qNan(R) && !(qInf(L) && qInf(R) && L.s != R.s)) return q_add(L, R);
        }
    }
    {
        for (int i = 0; i < n; i++) {
            double k; Q256 kq; Sym *r, *u; splitCoefQ(t[i], &k, &kq, &r); if (!r || !isSqrt(r, &u)) continue;
            Sym *R = NULL; for (int j = 0; j < n; j++) if (j != i) R = R ? syB(SY_ADD, R, t[j]) : t[j];
            if (!R) break;
            Sym *num = syEx(syB(SY_ADD, syB(SY_POW, R, syN(2)), syB(SY_MUL, syNQ(-k * k, q_neg(q_mul(kq, kq))), u)));
            Sym *den = sySimp(syB(SY_ADD, R, syB(SY_MUL, syNQ(-k, q_neg(kq)), r)));
            Q256 v = limQuotQ(num, den, c, cq, sd, env, at, d + 1); if (!qNan(v)) return v;
            break;
        }
    }
    {
        int anyDen = 0; Sym *nu[128], *de[128];
        for (int i = 0; i < n; i++) { Sym *num, *den; splitND(t[i], &num, &den); nu[i] = num; de[i] = den ? den : syN(1); if (den) anyDen = 1; }
        if (anyDen && n <= 6) {
            Sym *N = NULL, *D = syN(1);
            for (int i = 0; i < n; i++) { Sym *q = nu[i]; for (int j = 0; j < n; j++) if (j != i) q = syB(SY_MUL, q, de[j]); N = N ? syB(SY_ADD, N, q) : q; D = syB(SY_MUL, D, de[i]); }
            Q256 r = limQuotQ(syEx(N), syEx(D), c, cq, sd, env, at, d + 1); if (!qNan(r)) return r;
        }
    }
    {
        Sym *g = domTerm(f, c, sd, env, at);
        if (g) {
            Sym *gi = syRecip(g); double gs = sgnNear(gi, c, sd, env, at);
            if (gs) { Sym *in = syMulIn(gi, f, gs); Q256 a = limSQ(g, c, cq, sd, env, at, d + 1), b = limSQ(in, c, cq, sd, env, at, d + 1);
                if (!qNan(a) && !qNan(b)) { if (!qZero(b)) return q_mul(a, b); return limQuotQ(in, gi, c, cq, sd, env, at, d + 1); } }
        }
    }
    return QNAN_;
}
static Q256 limSQ(Sym *f, double c, Q256 cq, int sd, Env *env, Node *at, int d) {
    if (d > 40) return QNAN_;
    if (!syHasX(f)) return syEvQ(f, cq, env, at);
    {
        Q256 v = syEvQ(f, cq, env, at);
        if (qFin(v)) { double vd = q_tod(v), w = syEv(f, c + sd * sideH(c), env, at); if (isfinite(w) && fabs(w - vd) <= 1e-5 * fmax(1, fabs(vd))) return v; }
    }
    switch (f->k) {
    case SY_X: return cq;
    case SY_ADD: {
        Q256 a = limSQ(f->a, c, cq, sd, env, at, d + 1), b = limSQ(f->b, c, cq, sd, env, at, d + 1);
        if (qNan(a) || qNan(b)) return QNAN_;
        if (qInf(a) && qInf(b) && a.s != b.s) return limInfInfQ(f, c, cq, sd, env, at, d);
        return q_add(a, b);
    }
    case SY_MUL: {
        Sym *num, *den; splitND(f, &num, &den);
        if (den) return limQuotQ(num, den, c, cq, sd, env, at, d + 1);
        Q256 a = limSQ(f->a, c, cq, sd, env, at, d + 1), b = limSQ(f->b, c, cq, sd, env, at, d + 1);
        if (qNan(a) || qNan(b)) return QNAN_;
        if ((qZero(a) && qInf(b)) || (qInf(a) && qZero(b))) { Sym *z = qZero(a) ? f->a : f->b, *w = qZero(a) ? f->b : f->a; return limQuotQ(z, syB(SY_POW, w, syN(-1)), c, cq, sd, env, at, d + 1); }
        return q_mul(a, b);
    }
    case SY_POW: {
        if (f->b->k == SY_N && f->b->v < 0) return limQuotQ(syN(1), f->b->v == -1 ? f->a : syB(SY_POW, f->a, syNQ(-f->b->v, q_neg(syq(f->b)))), c, cq, sd, env, at, d + 1);
        Q256 u = limSQ(f->a, c, cq, sd, env, at, d + 1), v = limSQ(f->b, c, cq, sd, env, at, d + 1);
        if (qNan(u) || qNan(v)) return QNAN_;
        if ((qIs(u, 1) && qInf(v)) || (qZero(u) && qZero(v)) || (qInf(u) && qZero(v))) {
            Q256 L = limSQ(sySimp(syB(SY_MUL, f->b, syF(F_LN, f->a))), c, cq, sd, env, at, d + 1);
            return qNan(L) ? QNAN_ : q_exp(L);
        }
        if (qZero(u)) { if (qPos(v)) return q_d(0); double sg = sgnNear(f->a, c, sd, env, at); if (sg > 0) return qInfS(0); return QNAN_; }
        Q256 r = q_pow(u, v); return qNan(r) ? QNAN_ : r;
    }
    case SY_FN: {
        Q256 u = limSQ(f->a, c, cq, sd, env, at, d + 1); if (qNan(u)) return QNAN_;
        if (f->f == F_RT) {
            int odd = f->v == floor(f->v) && fmod(fabs(f->v), 2) == 1;
            if (qInf(u)) { if (f->v < 0) return (qPos(u) || odd) ? q_d(0) : QNAN_; return qPos(u) ? u : odd ? u : QNAN_; }
            if (qZero(u)) { if (f->v < 0) { double sg = sgnNear(f->a, c, sd, env, at); return sg > 0 ? qInfS(0) : (sg < 0 && odd) ? qInfS(1) : QNAN_; } if (!odd && sgnNear(f->a, c, sd, env, at) < 0) return QNAN_; return q_d(0); }
            Q256 v = q_rt(u, q_d(f->v)); return qFin(v) ? v : QNAN_;
        }
        if (f->f == F_RT && qZero(u)) return QNAN_;
        fnLimV = f->v; return fnLimQ(f->f, u, f->a, c, sd, env, at);
    }
    }
    return QNAN_;
}
static Q256 limSymAtQ(Sym *s, double c, Q256 cq, int inf, int sd, Env *env, Node *at) {
    if (!inf) return limSQ(s, c, cq, sd, env, at, 0);
    Sym *t = sySimp(syRepX(s, syB(SY_POW, sy(SY_X), syN(-1))));
    return limSQ(t, 0, q_d(0), inf, env, at, 0);
}
static Q256 limTargetQ(Node *a, Env *env) {
    if (a->k == N_ID && !strcmp(a->name, "inf")) return qInfS(0);
    if (a->k == N_UN && a->op == '-' && a->a->k == N_ID && !strcmp(a->a->name, "inf")) return qInfS(1);
    return evQ(a, env);
}
static int qSame(Q256 a, Q256 b) {
    if (qInf(a) || qInf(b)) return qInf(a) && qInf(b) && a.s == b.s;
    Q256 d = q_abs(q_sub(a, b)), m = q_abs(a); if (q_cmp(q_abs(b), m) > 0) m = q_abs(b); if (q_cmp(m, q_d(1)) < 0) m = q_d(1);
    return q_cmp(d, q_mul(m, q_d(1e-60))) <= 0;
}
/* setQuatroMode: 수치 극한도 256 비트 — 같은 리처드슨 외삽을 더 깊게 (t = 0.1 · 2^-k · k < 64 · 표 24 열) · 안 맞으면 10^-k 로 다가가 Aitken */
static Q256 limNumQ(Sym *s, Q256 cq, int sd, int inf, Env *env, Node *at, int *ok) {
    enum { NK = 64, NJ = 24 };
    static _Thread_local Q256 T[NK][NJ];
    Q256 one = q_d(1), sc = q_cmp(q_abs(cq), one) > 0 ? q_abs(cq) : one, best = q_nan(), be = q_nan();
    for (int i = 0; i < NK; i++) {
        Q256 t = q_mul(q_d(0.1), q_pow(q_d(2), q_d(-i))), x = inf ? q_div(q_d(inf), t) : q_add(cq, q_mul(q_d(sd), q_mul(t, sc)));
        T[i][0] = syEvQ(s, x, env, at);
        for (int j = 1; j < NJ && j <= i; j++) {
            T[i][j] = q_add(T[i][j - 1], q_div(q_sub(T[i][j - 1], T[i - 1][j - 1]), q_sub(q_pow(q_d(2), q_d(j)), one)));
            if (T[i][j].c > 1 || T[i][j - 1].c > 1) continue;
            Q256 e = q_add(q_abs(q_sub(T[i][j], T[i][j - 1])), q_abs(q_sub(T[i][j], T[i - 1][j - 1])));
            if (be.c == 3 || q_cmp(e, be) < 0) { be = e; best = T[i][j]; }
        }
    }
    *ok = 1;
    if (best.c <= 1) { Q256 m = q_cmp(q_abs(best), one) > 0 ? q_abs(best) : one;
        if (q_cmp(be, q_mul(q_pow(q_d(10), q_d(-40)), m)) <= 0) return q_cmp(q_abs(best), q_mul(q_d(10), be)) <= 0 ? q_d(0) : best; }
    Q256 z[64]; int n = 0;
    for (int k = 1; k <= 60; k++) { Q256 p = q_pow(q_d(10), q_d(k)), x = inf ? q_mul(q_d(inf), p) : q_add(cq, q_mul(q_d(sd), q_mul(q_div(one, q_mul(p, q_d(10))), sc))); z[n++] = syEvQ(s, x, env, at); }
    int bi = -1; Q256 br = q_d(0);   /* 가장 잘 자리 잡은 곳 (다음 값과의 차이가 가장 작은 곳) */
    for (int i = 2; i < n; i++) {
        if (z[i].c > 1 || z[i - 1].c > 1 || z[i - 2].c > 1) continue;
        Q256 m = q_cmp(q_abs(z[i]), one) > 0 ? q_abs(z[i]) : one, r = q_div(q_abs(q_sub(z[i], z[i - 1])), m);
        if (bi < 0 || q_cmp(r, br) < 0) { bi = i; br = r; }
    }
    if (bi >= 0 && q_cmp(br, q_pow(q_d(10), q_d(-25))) <= 0) {
        int i = bi; Q256 d1 = q_sub(z[i - 1], z[i - 2]), d2 = q_sub(z[i], z[i - 1]), L = z[i], dd = q_sub(d2, d1);
        if (q_cmp(q_abs(d2), q_abs(d1)) < 0 && dd.c) { Q256 t = q_sub(z[i], q_div(q_mul(d2, d2), dd)); if (t.c <= 1 && q_cmp(q_abs(q_sub(t, z[i])), q_mul(q_d(10), q_abs(d2))) <= 0) L = t; }
        if (q_cmp(q_abs(L), q_mul(q_d(10), q_abs(d2))) <= 0) L = q_d(0);
        return L;
    }
    /* 256 비트로도 자리 잡지 않으면 double 판의 판정 (흔들림 · 발산) 을 따름 */
    return q_d(limNum(s, q_tod(cq), sd, inf, env, at, ok));
}
static Q256 limOneQ(Sym *s, Q256 cq, Env *env, Node *at) {
    double c = q_tod(cq); int inf = qInf(cq) ? (qPos(cq) ? 1 : -1) : 0;
    Sym *f = limSym(s, c, inf, env, at);
    if (f) return syEvQ(f, q_d(0), env, at);
    if (inf) {
        Q256 sv = limSymAtQ(s, 0, q_d(0), inf, 0, env, at);
        if (!qNan(sv)) return sv;
        int ok; Q256 v = limNumQ(s, q_d(0), 0, inf, env, at, &ok);
        if (!ok) RT(at, "lim: x → %s 에서 극한이 없습니다 (값이 한 곳으로 모이지 않음 · 예: sin(x))", inf > 0 ? "inf" : "-inf");
        return v;
    }
    int okL = 1, okR = 1; Q256 L = limSymAtQ(s, c, cq, 0, -1, env, at), R = limSymAtQ(s, c, cq, 0, 1, env, at);
    if (qNan(L)) L = limNumQ(s, cq, -1, 0, env, at, &okL);
    if (qNan(R)) R = limNumQ(s, cq, 1, 0, env, at, &okR);
    char cs[40]; { char *t = fmt_float(c); snprintf(cs, sizeof cs, "%s", t); free(t); }
    if (!okL || !okR) RT(at, "lim: x → %s 에서 극한이 없습니다 (%s 값이 한 곳으로 모이지 않거나 정의되지 않음)", cs, !okL ? "왼쪽" : "오른쪽");
    if (!qSame(L, R) && !limSame(q_tod(L), q_tod(R))) { char *a = q_fmt(L, 12), *b = q_fmt(R, 12); char m[160]; snprintf(m, sizeof m, "왼쪽 %s · 오른쪽 %s", a, b); free(a); free(b); RT(at, "lim: x → %s 의 왼쪽 · 오른쪽 극한이 다릅니다 (%s)", cs, m); }
    return qInf(L) ? L : q_cmp(L, R) == 0 ? L : q_div(q_add(L, R), q_d(2));
}
static Q256 limAllQ(Node *e, Env *env) {
    if (!limCanSym(e, env)) return q_d(limOpaque(e, env));   /* 반복문이 있는 함수 — x 를 float 로 받으니 double 로 */
    Sym *s = sySimp(syBuild(e->args.v[0], env));
    Q256 v1 = limOneQ(s, limTargetQ(e->args.v[1], env), env, e);
    if (e->args.n > 2) {
        Q256 v2 = limOneQ(s, limTargetQ(e->args.v[2], env), env, e);
        if (!qSame(v1, v2)) { char *p = q_fmt(v1, 12), *q = q_fmt(v2, 12); char m[200]; snprintf(m, sizeof m, "%s · %s", p, q); free(p); free(q); RT(e, "lim: 두 방향의 극한이 다릅니다 (%s) — 하나씩 따로 구합니다", m); }
    }
    return v1;
}
/* solve (quatro) */
static Q256 solveNewtonQ(Sym *f, Sym *df, Q256 x0, Env *env, Node *at) {
    Q256 x = x0, fx = syEvQ(f, x, env, at), f0 = q_abs(fx);
    if (!qFin(fx)) { char *t = q_fmt(x0, 20); char m[48]; snprintf(m, sizeof m, "%s", t); free(t); RT(at, "solve: 시작값 x = %s 에서 식이 정의되지 않습니다 — 다른 시작값을 넣습니다", m); }
    int ok = qZero(fx); Q256 eps = q_pow(q_d(2), q_d(-232));
    for (int it = 0; it < 400 && !ok; it++) {
        Q256 d = syEvQ(df, x, env, at);
        if (!qFin(d) || qZero(d)) break;
        Q256 st = q_div(fx, d), xn = x, fn = fx; int k;
        for (k = 0; k < 80; k++) { xn = q_sub(x, st); fn = syEvQ(f, xn, env, at); if (qFin(fn) && q_cmp(q_abs(fn), q_abs(fx)) < 0) break; st = q_div(st, q_d(2)); }
        Q256 sc = q_abs(x); if (q_cmp(sc, q_d(1e-300)) < 0) sc = q_d(1e-300);
        if (k == 80) { ok = q_cmp(q_abs(st), q_mul(sc, q_mul(eps, q_d(64)))) <= 0; break; }
        int tiny = q_cmp(q_abs(q_sub(xn, x)), q_mul(sc, eps)) <= 0;
        x = xn; fx = fn;
        if (qZero(fx) || tiny) { ok = 1; break; }
    }
    Q256 lim = f0; if (q_cmp(lim, q_d(1)) < 0) lim = q_d(1);
    if (!ok || q_cmp(q_abs(fx), q_mul(lim, q_d(1e-40))) > 0) { char *t = q_fmt(x0, 20); char m[48]; snprintf(m, sizeof m, "%s", t); free(t); RT(at, "solve: x = %s 근처에서 근 (f(x) = 0) 을 찾지 못했습니다 — 근이 없거나 (x² + 1) 시작값이 멉니다 · 구간을 알면 solve(f(x), x = a, b)", m); }
    return qZero(x) ? q_d(0) : x;
}
static Q256 solveBracketQ(Sym *f, Q256 a, Q256 b, Env *env, Node *at) {
    if (q_cmp(a, b) > 0) { Q256 t = a; a = b; b = t; }
    Q256 fa = syEvQ(f, a, env, at), fb = syEvQ(f, b, env, at);
    if (!qFin(fa) || !qFin(fb)) RT(at, "solve: 구간의 끝 (x = a 또는 b) 에서 식이 정의되지 않습니다");
    if (qZero(fa)) return a; if (qZero(fb)) return b;
    if (fa.s == fb.s) RT(at, "solve: f(a) 와 f(b) 의 부호가 같습니다 — 구간 [a, b] 안에서 부호가 바뀌어야 근이 있다고 알 수 있습니다 (시작값 하나로: solve(f(x), x = x0))");
    Q256 sc = q_abs(fa); if (q_cmp(q_abs(fb), sc) > 0) sc = q_abs(fb); if (q_cmp(sc, q_d(1)) < 0) sc = q_d(1);
    for (int it = 0; it < 600; it++) {
        Q256 m = q_add(a, q_div(q_sub(b, a), q_d(2)));
        if (q_cmp(m, a) <= 0 || q_cmp(m, b) >= 0) break;
        Q256 fm = syEvQ(f, m, env, at);
        if (qZero(fm)) return m;
        if (!qFin(fm)) RT(at, "solve: 구간 안에서 식이 정의되지 않는 곳이 있습니다 (끊긴 곳 · 정의역 밖) — 구간을 좁힙니다");
        if (fm.s == fa.s) { a = m; fa = fm; } else { b = m; fb = fm; }
    }
    Q256 r = q_cmp(q_abs(fa), q_abs(fb)) <= 0 ? a : b, fr = q_cmp(q_abs(fa), q_abs(fb)) <= 0 ? q_abs(fa) : q_abs(fb);
    if (q_cmp(fr, q_mul(sc, q_d(1e-30))) > 0) RT(at, "solve: 구간 안에서 부호가 바뀌는 곳은 근이 아니라 끊긴 곳입니다 (예: 1/x 의 0 · tan 의 극) — 구간을 바꿉니다");
    return qZero(r) ? q_d(0) : r;
}
static Q256 solveAllQ(Node *e, Env *env) {
    Sym *f = sySimp(syBuild(e->args.v[0], env));
    Q256 a = evQ(e->args.v[1], env);
    if (!qFin(a)) RT(e->args.v[1], "solve 의 시작값 · 구간은 유한한 수입니다");
    if (e->args.n > 2) { Q256 b = evQ(e->args.v[2], env); if (!qFin(b)) RT(e->args.v[2], "solve 의 구간은 유한한 수입니다"); return solveBracketQ(f, a, b, env, e); }
    return solveNewtonQ(f, sySimp(syD(f, e)), a, env, e);
}
/* ode (quatro): Gragg–Bulirsch–Stoer */
typedef struct { Ode *O; Sym *F[32]; int xi; long evals; Q256 *X, rtol, atol; } OdeQ;   /* X = 외삽 표 (BSK × BSK × 32) */
static void odeFQ(OdeQ *Q, Q256 t, const Q256 *y, Q256 *dy) {
    Ode *O = Q->O; v_free(&O->ts->v); O->ts->v = v_qd(t);
    for (int i = 0; i < O->n; i++) { v_free(&O->ys[i]->v); O->ys[i]->v = v_qd(y[i]); }
    Q256 xv = Q->xi >= 0 ? y[Q->xi] : q_d(0);
    for (int i = 0; i < O->n; i++) {
        dy[i] = syEvQ(Q->F[i], xv, O->ev, O->f[i]);
        if (!qFin(dy[i])) { char *a = q_fmt(t, 12); char m[48]; snprintf(m, sizeof m, "%s", a); free(a); RT(O->f[i], "ode: t = %s 에서 기울기 식이 정의되지 않거나 무한대입니다 (답이 그 전에 끝없이 커짐 · 정의역 밖)", m); }
    }
    if (++Q->evals > 3000000) RT(O->at, "ode: 계산이 너무 많아졌습니다 (setQuatroMode · 기울기 300 만 번) — 굳은 방정식이거나 구간이 깁니다");
}
#define BSK 16
#define XQ(Q, j, k, i) (Q)->X[((j) * BSK + (k)) * 32 + (i)]
static int bsStep(OdeQ *Q, Q256 t, Q256 H, const Q256 *y, const Q256 *f0, Q256 *out, int *used) {   /* 한 걸음 H — 중점법 n = 2, 4, 6 … 을 외삽 · 받아들이면 1 */
    int n = Q->O->n; Q256 z0[32], z1[32], z2[32], fz[32];
    for (int j = 0; j < BSK; j++) {
        int nj = 2 * (j + 1); Q256 h = q_div(H, q_d(nj)), h2 = q_mul(h, q_d(2));
        for (int i = 0; i < n; i++) { z0[i] = y[i]; z1[i] = q_add(y[i], q_mul(h, f0[i])); }
        for (int m = 1; m < nj; m++) {
            odeFQ(Q, q_add(t, q_mul(h, q_d(m))), z1, fz);
            for (int i = 0; i < n; i++) { z2[i] = q_add(z0[i], q_mul(h2, fz[i])); z0[i] = z1[i]; z1[i] = z2[i]; }
        }
        odeFQ(Q, q_add(t, H), z1, fz);
        for (int i = 0; i < n; i++) XQ(Q, j, 0, i) = q_div(q_add(q_add(z1[i], z0[i]), q_mul(h, fz[i])), q_d(2));   /* Gragg 의 다듬기 */
        for (int k = 1; k <= j; k++) {   /* Aitken–Neville (h² 의 다항식) */
            double A = (double)(j + 1) * (j + 1), B = (double)(j - k + 1) * (j - k + 1); Q256 den = q_div(q_d(A - B), q_d(B));   /* (n_j / n_{j−k})² − 1 — 정수로 (double 의 4/3 은 끝자리가 틀림) */
            for (int i = 0; i < n; i++) XQ(Q, j, k, i) = q_add(XQ(Q, j, k - 1, i), q_div(q_sub(XQ(Q, j, k - 1, i), XQ(Q, j - 1, k - 1, i)), den));
        }
        if (j < 2) continue;
        Q256 err = q_d(0);
        for (int i = 0; i < n; i++) {
            Q256 sc = q_abs(y[i]); if (q_cmp(q_abs(XQ(Q, j, j, i)), sc) > 0) sc = q_abs(XQ(Q, j, j, i));
            Q256 e = q_div(q_abs(q_sub(XQ(Q, j, j, i), XQ(Q, j, j - 1, i))), q_add(Q->atol, q_mul(Q->rtol, sc)));
            if (q_cmp(e, err) > 0) err = e;
        }
        if (q_cmp(err, q_d(1)) <= 0) { for (int i = 0; i < n; i++) out[i] = XQ(Q, j, j, i); *used = j; return 1; }
    }
    *used = BSK; return 0;
}
static void odeGoQ(OdeQ *Q, Q256 t, Q256 t1, Q256 *y, Q256 *H) {
    int n = Q->O->n; Q256 f0[32], out[32];
    while (q_cmp(t, t1) != 0) {
        Q256 rest = q_sub(t1, t); int last = 0;
        if (q_cmp(q_abs(*H), q_abs(rest)) >= 0) { *H = rest; last = 1; }
        if (H->s != rest.s) *H = q_neg(*H);
        odeFQ(Q, t, y, f0);
        int used, tries = 0;
        while (!bsStep(Q, t, *H, y, f0, out, &used)) { *H = q_div(*H, q_d(4)); last = 0; if (++tries > 60) RT(Q->O->at, "ode: 걸음이 너무 작아졌습니다 (setQuatroMode) — 굳은 방정식일 수 있습니다"); }
        for (int i = 0; i < n; i++) y[i] = out[i];
        t = last ? t1 : q_add(t, *H);
        if (used <= 5) *H = q_mul(*H, q_d(2)); else if (used >= 11) *H = q_mul(*H, q_d(0.6));
    }
}
static int odeQOpen(OdeQ *Q, Ode *O, Env *env, const char **nm) {   /* 식을 기호로 (못 하면 0 → double 로) */
    memset(Q, 0, sizeof *Q); Q->O = O; Q->xi = -1; int ok;
    Q->rtol = q_parse("1e-66", &ok); Q->atol = q_parse("1e-70", &ok); Q->X = jb_alloc(sizeof(Q256) * BSK * BSK * 32);
    for (int i = 0; i < O->n; i++) if (!strcmp(nm[i], "x")) Q->xi = i;
    SY_SOFT = 1; SY_FAILED = 0;
    for (int i = 0; i < O->n && !SY_FAILED; i++) Q->F[i] = sySimp(syBuild(O->f[i], O->ev));
    SY_SOFT = 0; (void)env;
    return !SY_FAILED;
}
static Value odeQueryQ(Node *e, Env *env) {
    if (e->symQ == 7) {
        Q256 t0 = evQ(e->args.v[1], env), t1 = evQ(e->args.v[2], env), y = evQ(e->args.v[3], env);
        if (!qFin(t0) || !qFin(t1) || !qFin(y)) RT(e, "ode 의 시간 · 처음 값은 유한한 수입니다");
        Ode O; Node *f[1] = {e->args.v[0]}; const char *nm[1] = {"y"}; odeOpen(&O, e, env, f, nm, 1);
        OdeQ Q; if (!odeQOpen(&Q, &O, env, nm)) { free(Q.X); odeClose(&O); syFreeAll(); return odeQuery(e, env); }   /* 식으로 펼칠 수 없으면 double 로 */
        Q256 H = q_div(q_sub(t1, t0), q_d(4));
        odeGoQ(&Q, t0, t1, &y, &H); odeClose(&O); free(Q.X); syFreeAll(); return v_qd(y);
    }
    Node *L = e->args.v[0]; int n = L->args.n; const char *nm[32]; Q256 y[32];
    for (int i = 0; i < n; i++) { nm[i] = e->args.v[1 + i]->argKey; y[i] = evQ(e->args.v[1 + i], env); if (!qFin(y[i])) RT(e->args.v[1 + i], "'%s' 의 처음 값은 유한한 수입니다", nm[i]); }
    Q256 t0 = evQ(e->args.v[1 + n], env), t1 = evQ(e->args.v[2 + n], env); double sv = evn(e->args.v[3 + n], env);
    if (!qFin(t0) || !qFin(t1)) RT(e, "odeSystem 의 시간은 유한한 수입니다");
    if (!(sv >= 1 && sv <= 1000000 && sv == floor(sv))) RT(e->args.v[3 + n], "odeSystem 의 칸 수는 1 ~ 1000000 의 정수입니다");
    int steps = (int)sv;
    Ode O; odeOpen(&O, e, env, L->args.v, nm, n);
    OdeQ Q; if (!odeQOpen(&Q, &O, env, nm)) { free(Q.X); odeClose(&O); syFreeAll(); return odeQuery(e, env); }   /* 식으로 펼칠 수 없으면 double 로 */
    Value R = v_list(0);
    #define ROWQ(tt) do { Value r = v_list(0); list_push(r.u.l, v_qd(tt)); for (int i = 0; i < n; i++) list_push(r.u.l, v_qd(y[i])); list_push(R.u.l, r); } while (0)
    ROWQ(t0);
    Q256 H = q_div(q_sub(t1, t0), q_d(4 * steps)), t = t0;
    for (int k = 1; k <= steps; k++) { Q256 tk = k == steps ? t1 : q_add(t0, q_div(q_mul(q_sub(t1, t0), q_d(k)), q_d(steps))); odeGoQ(&Q, t, tk, y, &H); t = tk; ROWQ(t); }
    #undef ROWQ
    odeClose(&O); free(Q.X); syFreeAll(); return R;
}
/* ───────── 정적분 itg(f(x), x = a, b) (0.11.1) ─────────
 *   tanh-sinh (유한 구간) · exp-sinh (끝없는 구간) 이중지수 구적법 — 점을 끝으로 아주 빽빽하게 몰아 끝점에서 무한대인 함수 (1/√x · ln x) 도 됨
 *   · 끝점에서의 거리 δ 를 직접 씀 (x = a + δ) — c + r·x 로 하면 끝점 근처에서 자릿수를 잃음. 식이면 f(a + δ) 를 기호로 정리해 둠 (1/√(x − 1) 의 1 이 상쇄됨)
 *   · 간격을 반씩 (앞 단계의 점은 다시 씀) · 두 단계가 허용치 (double 1e-14 · quatro 1e-66) 안이면 멈춤
 *   · 구간 안의 끊긴 점 (극 · 점프 · 0/0) 은 1024 칸을 훑어 찾고 (뜀이 반씩 나눠도 줄지 않는 곳) 거기서 나눔
 *   · 발산: 끝점 근처에서 δ · |f| (끝없는 쪽은 x · |f|) 가 줄지 않으면 (1/x · 1/x²) */
static Q256 limTargetQ(Node *a, Env *env);
typedef struct { Node *fe, *ge; Env *env; Node *at; Sym *f; int sym; Smp S, S2; int smp, smp2; } Ig;   /* ge = 두 번째 곡선 (area: f − g) */
static double igF(Ig *G, double x) { if (G->sym) return syEv(G->f, x, G->env, G->at); double y = fAt(&G->S, x); return G->smp2 ? y - fAt(&G->S2, x) : y; }
static Q256 smpQ(Smp *S, Q256 x) {
    S->xs->v = v_qd(x); S->cnt++; Value r = ev(S->e, S->xe); Q256 y = q_nan();
    if (r.k == V_NUM || r.k == V_QD || r.k == V_BIG) y = qd_of(r); else if (r.k == V_CPX && r.u.cx[1] == 0) y = q_d(r.u.cx[0]);
    v_free(&r); return y;
}
static Q256 igFQ(Ig *G, Q256 x) {
    if (G->sym) return syEvQ(G->f, x, G->env, G->at);
    Q256 y = smpQ(&G->S, x); return G->smp2 ? q_sub(y, smpQ(&G->S2, x)) : y;
}
static void igOpen2(Ig *G, Node *fe, Node *ge, Env *env, Node *at) {
    memset(G, 0, sizeof *G); G->fe = fe; G->ge = ge; G->env = env; G->at = at;
    int so = SY_SOFT, fa = SY_FAILED; SY_SOFT = 1; SY_FAILED = 0;
    Sym *f = syBuild(fe, env); if (ge) f = syB(SY_ADD, f, syB(SY_MUL, syN(-1), syBuild(ge, env)));
    f = sySimp(f); G->sym = !SY_FAILED; SY_SOFT = so; SY_FAILED = fa;
    G->f = f;
    smpOpen(&G->S, fe, env); G->smp = 1;   /* NaN 허용 (sqrt(-1) = 그 x 에서 정의 안 됨) · 식으로 못 펼치면 x 를 바꿔 가며 부름 */
    if (ge) { smpOpen(&G->S2, ge, env); G->smp2 = 1; }
}
static void igOpen(Ig *G, Node *fe, Env *env, Node *at) { igOpen2(G, fe, NULL, env, at); }
static void igClose(Ig *G) { if (G->smp2) smpClose(&G->S2); G->smp2 = 0; if (G->smp) smpClose(&G->S); G->smp = 0; }
/* 한쪽 끝에서의 함수: g(δ) = f(e + sg · δ) — 식이면 기호로 정리 */
typedef struct { Ig *G; Sym *g; double e; Q256 eq; int sg; } Side;
static Side sideOf(Ig *G, double e, Q256 eq, int sg) {
    Side S = {G, NULL, e, eq, sg};
    if (G->sym) { Sym *sh = syB(SY_ADD, syNQ(e, eq), sg > 0 ? sy(SY_X) : syB(SY_MUL, syN(-1), sy(SY_X))); S.g = sySimp(syRepX(G->f, sh)); }
    return S;
}
static double sdF(Side *S, double d) { if (S->g) return syEv(S->g, d, S->G->env, S->G->at); return igF(S->G, S->e + S->sg * d); }
static Q256 sdFQ(Side *S, Q256 d) { if (S->g) return syEvQ(S->g, d, S->G->env, S->G->at); return igFQ(S->G, q_add(S->eq, S->sg > 0 ? d : q_neg(d))); }
static void igDiv(Ig *G, const char *where, double at) {
    char *t = isinf(at) ? strdup(at > 0 ? "inf" : "-inf") : fmt_float(at); char m[48]; snprintf(m, sizeof m, "%s", t); free(t);
    igClose(G); syFreeAll();
    if (isinf(at)) RT(G->at, "%s: 적분이 발산합니다 — x 가 %s 로 갈 때 함수가 충분히 빨리 0 으로 줄지 않습니다 (예: ∫[1, inf) 1/x · 흔들리는 sin x)", G->at->name, m);
    RT(G->at, "%s: 적분이 발산합니다 — x = %s %s함수가 너무 빨리 커집니다 (예: ∫[0, 1] 1/x · ∫[-1, 1] 1/x²)", G->at->name, m, where);
}
/* 발산 판정: 끝 e 에서 δ · |g(δ)| (끝없는 쪽: X · |g(X)|) 가 세 점에서 줄지 않으면 발산 */
static void sideDiv(Side *S, double r, int inf, double scale, int Q) {
    double p[3], d0 = inf ? fmax(1, fabs(S->e)) : r;
    for (int i = 0; i < 3; i++) {
        double k = Q ? pow(10, -10.0 * (i + 1)) : pow(10, -3.0 * (i + 1)), d = inf ? d0 / k : d0 * k, v;
        if (Q) { Q256 dq = inf ? q_div(q_d(d0), q_pow(q_d(10), q_d(-10.0 * (i + 1)))) : q_mul(q_d(d0), q_pow(q_d(10), q_d(-10.0 * (i + 1)))); v = q_tod(q_mul(dq, q_abs(sdFQ(S, dq)))); }
        else v = d * fabs(sdF(S, d));
        p[i] = v;
    }
    if (!isfinite(p[0]) || !isfinite(p[2])) return;   /* 판정 못 함 — 적분에 맡김 */
    if (p[0] > 1e-12 * (1 + scale) && p[2] >= 0.9 * p[0]) igDiv(S->G, inf ? "" : "근처에서 ", inf ? (S->sg > 0 ? INFINITY : -INFINITY) : S->e);
}
/* 유한 조각 [a, b]: tanh-sinh — 끝점 a · b 에서 δ 만큼 */
static double tsD(Ig *G, double a, double b, double sc, int *ok) {
    double r = (b - a) / 2, tol = 1e-14; Side A = sideOf(G, a, q_d(a), 1), B = sideOf(G, b, q_d(b), -1);
    double c0 = sdF(&A, r); if (!isfinite(c0)) c0 = sdF(&B, r);
    double S = M_PI / 2 * (isfinite(c0) ? c0 : 0), Sa = fabs(S), prev = NAN;
    for (int l = 0; l <= 11; l++) {
        double h = ldexp(1, -l);
        for (int k = 1; k * h <= 6.8; k += l ? 2 : 1) {
            double t = k * h, u = M_PI / 2 * sinh(t), d = exp(-u) / cosh(u), w = M_PI / 2 * cosh(t) / (cosh(u) * cosh(u)), dd = r * d;
            if (dd == 0) break;
            double v1 = sdF(&A, dd), v2 = sdF(&B, dd);
            if (!isfinite(v1) || !isfinite(v2)) { if (d < 1e-12) continue; *ok = -1; return a + (isfinite(v1) ? b - a - dd : dd); }   /* 정의 안 되는 점 */
            S += w * (v1 + v2); Sa += w * (fabs(v1) + fabs(v2));
        }
        double I = r * h * S;
        if (l >= 3 && fabs(I - prev) <= tol * (r * h * Sa + 0.1 * sc * (b - a)) + 1e-300) { *ok = 1; return I; }   /* 함수 크기 기준 절대 허용치도 (값이 0 인 조각의 끝점 반올림 잡음) */
        prev = I;
    }
    *ok = 0; return prev;
}
/* 끝없는 조각 [e, ∞) (sg = 1) · (-∞, e] (sg = -1): exp-sinh x = e ± exp(π/2 sinh t) */
static double esD(Ig *G, double e, int sg, double sc, int *ok) {
    double tol = 1e-14; Side A = sideOf(G, e, q_d(e), sg); double S = 0, Sa = 0, prev = NAN;
    for (int l = 0; l <= 11; l++) {
        double h = ldexp(1, -l);
        for (int k = l ? 1 : 0; k * h <= 6.5; k += l ? 2 : 1) for (int sn = -1; sn <= 1; sn += 2) {
            if (k == 0 && sn > 0) continue;
            double t = sn * k * h, ex = exp(M_PI / 2 * sinh(t)), w = M_PI / 2 * cosh(t) * ex;
            if (!isfinite(ex) || ex == 0) continue;
            double v = sdF(&A, ex);
            if (!isfinite(v)) { if (ex > 1e8 * fmax(1, fabs(e)) || ex < 1e-12) continue; *ok = -1; return e + sg * ex; }
            S += w * v; Sa += w * fabs(v);
        }
        double I = h * S;
        if (l >= 3 && fabs(I - prev) <= tol * (h * Sa + 0.1 * sc) + 1e-300) { *ok = 1; return I; }
        prev = I;
    }
    *ok = 0; return prev;
}
static double tsSum(Ig *G, double a, double b, double scale) {   /* 조각 하나 (끝은 끊긴 점 · inf 일 수 있음) */
    int ok = 0; double v;
    if (isinf(a) && isinf(b)) return tsSum(G, a, 0, scale) + tsSum(G, 0, b, scale);
    if (isinf(b)) { Side A = sideOf(G, a, q_d(a), 1); sideDiv(&A, 1, 0, scale, 0); sideDiv(&A, 1, 1, scale, 0); v = esD(G, a, 1, scale, &ok); }
    else if (isinf(a)) { Side B = sideOf(G, b, q_d(b), -1); sideDiv(&B, 1, 0, scale, 0); sideDiv(&B, 1, 1, scale, 0); v = esD(G, b, -1, scale, &ok); }
    else { Side A = sideOf(G, a, q_d(a), 1), B = sideOf(G, b, q_d(b), -1); sideDiv(&A, (b - a) / 2, 0, scale, 0); sideDiv(&B, (b - a) / 2, 0, scale, 0); v = tsD(G, a, b, scale, &ok); }
    if (ok < 0) { char *t = fmt_float(v); char m[48]; snprintf(m, sizeof m, "%s", t); free(t); igClose(G); syFreeAll(); RT(G->at, "%s: x = %s 근처에서 함수가 정의되지 않습니다 (정의역 밖 · 예: sqrt 의 음수 · ln 의 0 이하)", G->at->name, m); }
    if (!ok) { igClose(G); syFreeAll(); RT(G->at, "%s: 적분이 수렴하지 않습니다 (값이 자리 잡지 않음 — 끝없는 구간에서 흔들리는 함수 · 아주 빨리 흔들리는 함수 · 아주 느리게 줄어드는 끝) — 구간을 나눠 보세요", G->at->name); }
    return v;
}
/* 구간 안의 끊긴 점: [lo, hi] 를 1024 칸 훑어 (끝없는 쪽은 ±1000 까지) — 정의 안 되는 한 점 · 반씩 나눠도 줄지 않는 뜀 */
static int igBreaks(Ig *G, double a, double b, double *bp, int *bk, int max, double *scale) {
    double lo = isinf(a) ? (isinf(b) ? -1000 : fmin(b, 0) - 1000) : a, hi = isinf(b) ? (isinf(a) ? 1000 : fmax(a, 0) + 1000) : b;
    enum { N = 1024 }; static _Thread_local double X[N + 1], Y[N + 1];
    int n = 0; double sc = 0;
    for (int i = 0; i <= N; i++) { X[i] = lo + (hi - lo) * i / N; Y[i] = (i == 0 && !isinf(a)) || (i == N && !isinf(b)) ? NAN : igF(G, X[i]); if (isfinite(Y[i])) sc = fmax(sc, fabs(Y[i])); }
    *scale = sc;
    for (int i = 1; i < N && n < max; i++) if (!isfinite(Y[i])) {   /* 한 점만 정의 안 됨 (1/x 의 0 · sin x / x 의 0) 인지 */
        double e = (hi - lo) / N * 1e-6, l = igF(G, X[i] - e), r = igF(G, X[i] + e);
        if (isfinite(l) && isfinite(r)) { bk[n] = 0; bp[n++] = X[i]; }
        else { char *t = fmt_float(X[i]); char m[48]; snprintf(m, sizeof m, "%s", t); free(t); igClose(G); syFreeAll(); RT(G->at, "%s: x = %s 근처에서 함수가 정의되지 않습니다 (정의역 밖 · 예: sqrt 의 음수 · ln 의 0 이하) — 구간을 정의역 안으로", G->at->name, m); }
    }
    for (int i = 0; i < N && n < max; i++) {
        if (!isfinite(Y[i]) || !isfinite(Y[i + 1])) continue;
        double d = fabs(Y[i + 1] - Y[i]), dl = i > 0 && isfinite(Y[i - 1]) ? fabs(Y[i] - Y[i - 1]) : 0, dr = i + 2 <= N && isfinite(Y[i + 2]) ? fabs(Y[i + 2] - Y[i + 1]) : 0;
        if (!(d > 4 * (dl + dr) && d > 1e-9 * (1 + sc))) continue;
        double x0 = X[i], x1 = X[i + 1], y0 = Y[i], y1 = Y[i + 1];   /* 반씩: 뜀이 큰 쪽으로 · 매끄러우면 뜀이 반씩 줄어 사라짐 */
        for (int k = 0; k < 80 && x1 - x0 > 8.9e-16 * fmax(1, fabs(x0)); k++) {
            double xm = x0 + (x1 - x0) / 2, ym = igF(G, xm);
            if (!isfinite(ym)) { x0 = x1 = xm; break; }
            if (fabs(ym - y0) >= fabs(y1 - ym)) { x1 = xm; y1 = ym; } else { x0 = xm; y0 = ym; }
        }
        if (x0 == x1 || fabs(y1 - y0) > 0.25 * d) { double c = x0 + (x1 - x0) / 2; if (n == 0 || c > bp[n - 1]) { bk[n] = 1; bp[n++] = c; } }
    }
    /* 꺾인 점 (|x| 의 0 · 기울기만 끊김): 이웃한 기울기 차이가 한 곳에서만 튐 → 반씩 좁혀 (직선에서 더 벗어나는 쪽으로) → 양쪽 기울기가 정말 다르면 끊긴 점 */
    for (int i = 1; i + 1 < N && n < max; i++) {
        if (i < 3 || i + 3 > N || !isfinite(Y[i - 1]) || !isfinite(Y[i]) || !isfinite(Y[i + 1])) continue;
        double s2 = fabs(Y[i + 1] - 2 * Y[i] + Y[i - 1]);
        /* 꺾인 점이 두 칸 사이면 이웃한 두 곳이 같이 튐 → 두 칸 떨어진 곳과 비교 */
        double s2l = i >= 3 && isfinite(Y[i - 3]) && isfinite(Y[i - 2]) ? fabs(Y[i - 1] - 2 * Y[i - 2] + Y[i - 3]) : 0, s2r = i + 3 <= N && isfinite(Y[i + 3]) && isfinite(Y[i + 2]) ? fabs(Y[i + 3] - 2 * Y[i + 2] + Y[i + 1]) : 0;
        if (!(s2 > 4 * (s2l + s2r) && s2 > 1e-9 * (1 + sc))) continue;
        int near = 0; for (int j = 0; j < n; j++) if (fabs(bp[j] - X[i]) <= 2 * (hi - lo) / N) near = 1;
        if (near) continue;
        double x0 = X[i - 1], x1 = X[i + 1], y0 = Y[i - 1], y1 = Y[i + 1];
        for (int k = 0; k < 70 && x1 - x0 > 8.9e-16 * fmax(1, fabs(x0)); k++) {   /* 반 중 가운데 점이 직선에서 더 벗어나는 쪽 */
            double xm = x0 + (x1 - x0) / 2, ym = igF(G, xm); if (!isfinite(ym)) break;
            double ql = x0 + (xm - x0) / 2, qr = xm + (x1 - xm) / 2, yl = igF(G, ql), yr = igF(G, qr);
            double el = fabs(yl - (y0 + ym) / 2), er = fabs(yr - (ym + y1) / 2);
            if (el >= er) { x1 = xm; y1 = ym; } else { x0 = xm; y0 = ym; }
        }
        /* 꺾임이면 양쪽 기울기 차이가 간격과 상관없이 남음 · 매끄러우면 간격에 비례해 줄어듦 — 두 간격으로 비교 */
        double c = x0 + (x1 - x0) / 2, fc = igF(G, c), dk[2];
        for (int q = 0; q < 2; q++) { double hh = (hi - lo) * (q ? 1e-9 : 1e-6); dk[q] = fabs((igF(G, c + hh) - fc) / hh - (fc - igF(G, c - hh)) / hh); }
        if (isfinite(dk[0]) && isfinite(dk[1]) && dk[1] > 0.5 * dk[0] && dk[1] > 1e-6 * (1 + sc / (hi - lo))) { bk[n] = 2; bp[n++] = c; }
    }
    for (int i = 1; i < n; i++) { double v = bp[i]; int kv = bk[i], j = i; while (j > 0 && bp[j - 1] > v) { bp[j] = bp[j - 1]; bk[j] = bk[j - 1]; j--; } bp[j] = v; bk[j] = kv; }
    { int m = 0; for (int i = 0; i < n; i++) if (m == 0 || bp[i] - bp[m - 1] > 1e-13 * fmax(1, fabs(bp[i]))) { bp[m] = bp[i]; bk[m++] = bk[i]; } n = m; }   /* 겹친 점 하나로 */
    return n;
}
static double itgAll2(Node *e, Env *env, double a, double b) {
    Ig G; igOpen(&G, e->args.v[0], env, e);
    double bp[64], sc; int bk[64], n = igBreaks(&G, a, b, bp, bk, 64, &sc);
    double sum = 0, lo = a;
    for (int i = 0; i <= n; i++) { double hi = i < n ? bp[i] : b; if (hi > lo) sum += tsSum(&G, lo, hi, sc); lo = hi; }
    igClose(&G); return sum;
}

/* setQuatroMode: 같은 적분을 256 비트로 — 점 · 무게 · 함수 값 모두 Q256 · 허용치 1e-66
 *   끊긴 점은 double 로 찾고 (위의 훑기) 256 비트로 다시 좁힘 (뜀: 뜀이 큰 쪽 · 꺾임: 직선에서 더 벗어나는 쪽) — 1/3 같은 점이 double 반올림만큼 어긋나지 않게 */
static double itgAll2(Node *e, Env *env, double a, double b);
static Q256 igRefineQ(Ig *G, double c, int kind, double span) {
    Q256 w = q_d(fmax(64 * 2.2e-16 * fmax(1, fabs(c)), 1e-300)), x0 = q_sub(q_d(c), w), x1 = q_add(q_d(c), w);
    if (kind == 0) return q_d(c);
    Q256 y0 = igFQ(G, x0), y1 = igFQ(G, x1), half = q_d(0.5);
    for (int k = 0; k < 230; k++) {
        Q256 xm = q_mul(half, q_add(x0, x1)), ym = igFQ(G, xm);
        if (q_cmp(xm, x0) == 0 || q_cmp(xm, x1) == 0) break;
        if (ym.c > 1) return xm;
        if (kind == 1) { if (q_cmp(q_abs(q_sub(ym, y0)), q_abs(q_sub(y1, ym))) >= 0) { x1 = xm; y1 = ym; } else { x0 = xm; y0 = ym; } }
        else {
            Q256 ql = q_mul(half, q_add(x0, xm)), qr = q_mul(half, q_add(xm, x1));
            Q256 el = q_abs(q_sub(igFQ(G, ql), q_mul(half, q_add(y0, ym)))), er = q_abs(q_sub(igFQ(G, qr), q_mul(half, q_add(ym, y1))));
            if (q_cmp(el, er) >= 0) { x1 = xm; y1 = ym; } else { x0 = xm; y0 = ym; }
        }
    }
    (void)span; return q_mul(half, q_add(x0, x1));
}
/* 점 · 무게 캐시 (함수와 상관없음 · 가장 가는 간격 2^-10 의 번호로) — 적분마다 exp 를 다시 계산하지 않게 */
enum { QLV = 10, QTS = 7680, QES = 6656 };   /* tanh-sinh t ≤ 7.5 · exp-sinh |t| ≤ 6.5 */
static Q256 *QTD, *QTW, *QEX, *QEW; static unsigned char *QTOK, *QEOK;
static void qtsNode(int k, Q256 *d, Q256 *w) {   /* t = k / 1024 · 끝점까지 거리 d = 2/(e^(2u)+1) · u = π/2 sinh t */
    if (!QTD) { QTD = calloc(QTS + 1, sizeof(Q256)); QTW = calloc(QTS + 1, sizeof(Q256)); QTOK = calloc(QTS + 1, 1); }
    if (!QTOK[k]) {
        Q256 pi2 = q_mul(q_d(0.5), q_pi()), one = q_d(1), half = q_d(0.5), et = q_exp(q_div(q_d(k), q_d(1024))), iet = q_div(one, et);
        Q256 sh = q_mul(half, q_sub(et, iet)), ch = q_mul(half, q_add(et, iet)), eu = q_exp(q_mul(pi2, sh)), cu = q_mul(half, q_add(eu, q_div(one, eu)));
        QTD[k] = q_div(q_d(2), q_add(q_mul(eu, eu), one)); QTW[k] = q_div(q_mul(pi2, ch), q_mul(cu, cu)); QTOK[k] = 1;
    }
    *d = QTD[k]; *w = QTW[k];
}
static void qesNode(int k, Q256 *x, Q256 *w) {   /* t = k / 1024 (−6656 … 6656) · x = exp(π/2 sinh t) */
    if (!QEX) { QEX = calloc(2 * QES + 1, sizeof(Q256)); QEW = calloc(2 * QES + 1, sizeof(Q256)); QEOK = calloc(2 * QES + 1, 1); }
    int i = k + QES;
    if (!QEOK[i]) {
        Q256 pi2 = q_mul(q_d(0.5), q_pi()), one = q_d(1), half = q_d(0.5), et = q_exp(q_div(q_d(k), q_d(1024))), iet = q_div(one, et);
        Q256 sh = q_mul(half, q_sub(et, iet)), ch = q_mul(half, q_add(et, iet)), ex = q_exp(q_mul(pi2, sh));
        QEX[i] = ex; QEW[i] = q_mul(q_mul(pi2, ch), ex); QEOK[i] = 1;
    }
    *x = QEX[i]; *w = QEW[i];
}
/* 꼬리 자르기: 첫 단계 (간격 1) 에서 항이 허용치보다 훨씬 작아진 곳 다음부터는 더 가는 단계에서도 계산하지 않음 (이중지수라 항이 아주 빨리 줄어듦) */
static Q256 tsQ(Ig *G, Q256 a, Q256 b, double sc, int *ok) {
    Q256 r = q_mul(q_d(0.5), q_sub(b, a)), pi2 = q_mul(q_d(0.5), q_pi()), tol = q_pow(q_d(10), q_d(-66)), tiny = q_pow(q_d(10), q_d(-72));
    Side A = sideOf(G, q_tod(a), a, 1), B = sideOf(G, q_tod(b), b, -1);
    Q256 c0 = sdFQ(&A, r); if (c0.c > 1) c0 = sdFQ(&B, r);
    Q256 S = q_mul(pi2, c0.c <= 1 ? c0 : q_d(0)), Sa = q_abs(S), prev = q_nan(), abst = q_mul(q_d(0.1 * sc), q_sub(b, a));
    int kcut = QTS;   /* 2^-10 번호 */
    for (int l = 0; l <= QLV; l++) {
        int st = 1 << (QLV - l);   /* 이 단계의 간격 (번호) */
        for (int k = st; k <= kcut; k += l ? 2 * st : st) {
            Q256 d, w; qtsNode(k, &d, &w); Q256 dd = q_mul(r, d);
            if (dd.c == 0) { if (!l) kcut = k; break; }
            Q256 v1 = sdFQ(&A, dd), v2 = sdFQ(&B, dd);
            if (v1.c > 1 || v2.c > 1) { if (q_tod(d) < 1e-30) continue; *ok = -1; return v1.c > 1 ? q_add(a, dd) : q_sub(b, dd); }
            Q256 tm = q_mul(w, q_add(q_abs(v1), q_abs(v2)));
            S = q_add(S, q_mul(w, q_add(v1, v2))); Sa = q_add(Sa, tm);
            if (!l && k >= 3 * st && q_cmp(tm, q_mul(tiny, Sa)) < 0) { kcut = k; break; }
        }
        Q256 h = q_pow(q_d(2), q_d(-l)), I = q_mul(q_mul(r, h), S);
        if (l >= 3 && q_cmp(q_abs(q_sub(I, prev)), q_mul(tol, q_add(q_mul(q_mul(r, h), Sa), abst))) <= 0) { *ok = 1; return I; }
        prev = I;
    }
    *ok = 0; return prev;
}
static Q256 esQ(Ig *G, Q256 e, int sg, double sc, int *ok) {
    Q256 tol = q_pow(q_d(10), q_d(-66)), tiny = q_pow(q_d(10), q_d(-72)), S = q_d(0), Sa = q_d(0), prev = q_nan();
    Side A = sideOf(G, q_tod(e), e, sg);
    int cut[2] = {QES, QES};   /* [0] = 끝 e 쪽 (t < 0) · [1] = 끝없는 쪽 (t > 0) */
    for (int l = 0; l <= QLV; l++) {
        int st = 1 << (QLV - l);
        for (int sd = 0; sd < 2; sd++) for (int k = (l ? st : (sd ? st : 0)); k <= cut[sd]; k += l ? 2 * st : st) {
            Q256 x, w; qesNode(sd ? k : -k, &x, &w);
            if (x.c != 1) { if (!l) cut[sd] = k; break; }
            Q256 v = sdFQ(&A, x);
            if (v.c > 1) { double xd = q_tod(x); if (xd > 1e8 * fmax(1, fabs(q_tod(e))) || xd < 1e-30) continue; *ok = -1; return sg > 0 ? q_add(e, x) : q_sub(e, x); }
            Q256 tm = q_mul(w, q_abs(v));
            S = q_add(S, q_mul(w, v)); Sa = q_add(Sa, tm);
            if (!l && k >= 3 * st && q_cmp(tm, q_mul(tiny, Sa)) < 0) { cut[sd] = k; break; }
        }
        Q256 h = q_pow(q_d(2), q_d(-l)), I = q_mul(h, S);
        if (l >= 3 && q_cmp(q_abs(q_sub(I, prev)), q_mul(tol, q_add(q_mul(h, Sa), q_d(0.1 * sc)))) <= 0) { *ok = 1; return I; }
        prev = I;
    }
    *ok = 0; return prev;
}
static Q256 tsSumQ(Ig *G, double a, double b, Q256 aq, Q256 bq, double scale) {
    int ok = 0; Q256 v;
    if (isinf(a) && isinf(b)) return q_add(tsSumQ(G, a, 0, aq, q_d(0), scale), tsSumQ(G, 0, b, q_d(0), bq, scale));
    if (isinf(b)) { Side A = sideOf(G, a, aq, 1); sideDiv(&A, 1, 0, scale, 1); sideDiv(&A, 1, 1, scale, 1); v = esQ(G, aq, 1, scale, &ok); }
    else if (isinf(a)) { Side B = sideOf(G, b, bq, -1); sideDiv(&B, 1, 0, scale, 1); sideDiv(&B, 1, 1, scale, 1); v = esQ(G, bq, -1, scale, &ok); }
    else { Side A = sideOf(G, a, aq, 1), B = sideOf(G, b, bq, -1); sideDiv(&A, (b - a) / 2, 0, scale, 1); sideDiv(&B, (b - a) / 2, 0, scale, 1); v = tsQ(G, aq, bq, scale, &ok); }
    if (ok < 0) { char *t = q_fmt(v, 12); char m[64]; snprintf(m, sizeof m, "%s", t); free(t); igClose(G); syFreeAll(); RT(G->at, "%s: x = %s 근처에서 함수가 정의되지 않습니다 (정의역 밖 · 예: sqrt 의 음수 · ln 의 0 이하)", G->at->name, m); }
    if (!ok) { igClose(G); syFreeAll(); RT(G->at, "%s: 적분이 수렴하지 않습니다 (값이 자리 잡지 않음 — 끝없는 구간에서 흔들리는 함수 · 아주 빨리 흔들리는 함수 · 아주 느리게 줄어드는 끝) — 구간을 나눠 보세요", G->at->name); }
    return v;
}
static Q256 itgRangeQ(Node *e, Env *env, Q256 aq, Q256 bq);
static Q256 itgAllQ(Node *e, Env *env) {
    Q256 aq = limTargetQ(e->args.v[1], env), bq = limTargetQ(e->args.v[2], env);
    if (aq.c == 3 || bq.c == 3) RT(e, "itg 의 구간은 숫자 · inf · -inf 입니다");
    return itgRangeQ(e, env, aq, bq);
}
static Q256 itgRangeQ(Node *e, Env *env, Q256 aq, Q256 bq) {
    int neg = 0;
    if (q_cmp(aq, bq) == 0) return q_d(0);
    if (q_cmp(aq, bq) > 0) { Q256 t = aq; aq = bq; bq = t; neg = 1; }
    double a = aq.c == 2 ? (aq.s ? -INFINITY : INFINITY) : q_tod(aq), b = bq.c == 2 ? (bq.s ? -INFINITY : INFINITY) : q_tod(bq);
    Ig G; igOpen(&G, e->args.v[0], env, e);
    if (!G.sym) {   /* 식으로 펼칠 수 없는 함수 (반복문 · 매개변수가 float) 는 x 를 double 로 받으므로 256 비트로 모이지 않음 — double 로 계산 */
        igClose(&G); double r = itgAll2(e, env, a, b); return q_d(neg ? -r : r);
    }
    double bp[64], sc; int bk[64], n = igBreaks(&G, a, b, bp, bk, 64, &sc);
    Q256 sum = q_d(0), lq = aq; double lo = a;
    for (int i = 0; i <= n; i++) {
        double hi = i < n ? bp[i] : b; Q256 hq = i < n ? igRefineQ(&G, bp[i], bk[i], b - a) : bq;
        if (hi > lo) sum = q_add(sum, tsSumQ(&G, lo, hi, lq, hq, sc));
        lo = hi; lq = hq;
    }
    igClose(&G); return neg ? q_neg(sum) : sum;
}
static double itgAll(Node *e, Env *env) {
    double a = limTarget(e->args.v[1], env), b = limTarget(e->args.v[2], env);
    if (isnan(a) || isnan(b)) RT(e, "itg 의 구간은 숫자 · inf · -inf 입니다");
    if (a == b) return 0;
    if (a > b) { double t = a; a = b; b = t; return -itgAll2(e, env, a, b); }
    return itgAll2(e, env, a, b);
}

/* ───────── 넓이 area (0.11.1) ─────────
 *   area(f(x), x = a, b) = ∫|f| · area(f(x), g(x), x = a, b) = ∫|f − g| · area(f(x), g(x)) = 두 곡선이 둘러싼 넓이 (첫 교점 ~ 마지막 교점 · [-1000, 1000] 에서 찾음)
 *   근 (부호가 바뀌는 곳) 과 끊긴 점에서 나눠 조각마다 정적분 · 절댓값을 더함 — 조각 안에서는 부호가 같아 |∫| = ∫| | */
static int igRoots(Ig *G, double lo, double hi, int n, double *r, int max, double sc) {   /* [lo, hi] 를 n 칸 훑어 부호가 바뀌는 곳 → 반씩 나눠 이웃한 double 까지 (뛰는 곳 = 극 · 점프는 뺌) */
    int m = 0; double x0 = lo, y0 = igF(G, lo);
    for (int i = 1; i <= n && m < max; i++) {
        double x1 = lo + (hi - lo) * i / n, y1 = igF(G, x1);
        if (y1 == 0 && i < n) { r[m++] = x1; x0 = x1; y0 = y1; continue; }
        if (isfinite(y0) && isfinite(y1) && y0 != 0 && (y0 < 0) != (y1 < 0)) {
            double a = x0, b = x1, fa = y0, fb = y1;
            for (int k = 0; k < 200; k++) { double c = a + (b - a) / 2; if (c <= a || c >= b) break; double fc = igF(G, c); if (!isfinite(fc)) break; if (fc == 0) { a = b = c; fa = fb = 0; break; } if ((fc < 0) == (fa < 0)) { a = c; fa = fc; } else { b = c; fb = fc; } }
            if (fabs(fa) <= 1e-6 * (1 + sc) || fabs(fb) <= 1e-6 * (1 + sc)) r[m++] = fabs(fa) <= fabs(fb) ? a : b;   /* 0 에 다가감 = 근 · 아니면 뜀 (끊긴 점 쪽에서 나눔) */
        }
        x0 = x1; y0 = y1;
    }
    return m;
}
static Q256 igRootQ(Ig *G, double c) {   /* 근을 256 비트로 다시 좁힘 (부호로 반씩) */
    Q256 w = q_d(fmax(64 * 2.2e-16 * fmax(1, fabs(c)), 1e-300)), a = q_sub(q_d(c), w), b = q_add(q_d(c), w), fa = igFQ(G, a), fb = igFQ(G, b), half = q_d(0.5);
    if (fa.c > 1 || fb.c > 1 || (fa.c && fb.c && fa.s == fb.s)) return q_d(c);
    for (int k = 0; k < 240; k++) { Q256 m = q_mul(half, q_add(a, b)); if (q_cmp(m, a) == 0 || q_cmp(m, b) == 0) break; Q256 fm = igFQ(G, m); if (fm.c == 0) return m; if (fm.c > 1) break; if (fm.s == fa.s) { a = m; fa = fm; } else { b = m; fb = fm; } }
    return q_mul(half, q_add(a, b));
}
static int cmpPt(const void *x, const void *y) { double a = *(const double *)x, b = *(const double *)y; return a < b ? -1 : a > b; }
/* 나눌 점 (끊긴 점 + 근) 을 모음 · kind: 0 · 1 · 2 = 끊긴 점의 종류 · 3 = 근 */
static int areaPts(Ig *G, double a, double b, double *pt, int *kd, int max, double *sc) {
    int bk[64]; double bp[64]; int nb = igBreaks(G, a, b, bp, bk, 64, sc);
    double lo = isinf(a) ? (isinf(b) ? -1000 : fmin(b, 0) - 1000) : a, hi = isinf(b) ? (isinf(a) ? 1000 : fmax(a, 0) + 1000) : b;
    double rt[256]; int nr = igRoots(G, lo, hi, 2048, rt, 256, *sc);
    int n = 0; double P[320][2];
    for (int i = 0; i < nb; i++) { P[n][0] = bp[i]; P[n][1] = bk[i]; n++; }
    for (int i = 0; i < nr && n < 320; i++) if (rt[i] > a && rt[i] < b) { P[n][0] = rt[i]; P[n][1] = 3; n++; }
    qsort(P, n, sizeof P[0], cmpPt);
    int m = 0; for (int i = 0; i < n && m < max; i++) if (m == 0 || P[i][0] - pt[m - 1] > 1e-13 * fmax(1, fabs(P[i][0]))) { pt[m] = P[i][0]; kd[m++] = (int)P[i][1]; }
    return m;
}
static void areaBounds(Ig *G, Node *e, double *a, double *b) {   /* area(f, g): 첫 교점 ~ 마지막 교점 */
    double sc = 0; for (int i = 0; i <= 64; i++) { double y = igF(G, -1000 + 2000.0 * i / 64); if (isfinite(y)) sc = fmax(sc, fabs(y)); }
    double rt[256]; int nr = igRoots(G, -1000, 1000, 8000, rt, 256, sc);
    if (nr < 2) { igClose(G); syFreeAll(); RT(e, "area: 두 곡선의 교점이 %d개라 둘러싼 영역이 없습니다 ([-1000, 1000] 에서 찾음) — 구간을 정해 주세요: area(f(x), g(x), x = a, b)", nr); }
    *a = rt[0]; *b = rt[nr - 1];
}
static double areaAll(Node *e, Env *env) {
    int two = e->args.n != 3; Ig G; igOpen2(&G, e->args.v[0], two ? e->args.v[1] : NULL, env, e);
    double a, b;
    if (e->args.n == 2) areaBounds(&G, e, &a, &b);
    else { a = limTarget(e->args.v[two ? 2 : 1], env); b = limTarget(e->args.v[two ? 3 : 2], env); }
    if (isnan(a) || isnan(b)) { igClose(&G); RT(e, "area 의 구간은 숫자 · inf · -inf 입니다"); }
    if (a == b) { igClose(&G); return 0; }
    if (a > b) { double t = a; a = b; b = t; }
    double pt[320], sc; int kd[320], n = areaPts(&G, a, b, pt, kd, 320, &sc);
    double sum = 0, lo = a;
    for (int i = 0; i <= n; i++) { double hi = i < n ? pt[i] : b; if (hi > lo) sum += fabs(tsSum(&G, lo, hi, sc)); lo = hi; }
    igClose(&G); return sum;
}
static Q256 areaAllQ(Node *e, Env *env) {
    int two = e->args.n != 3; Ig G; igOpen2(&G, e->args.v[0], two ? e->args.v[1] : NULL, env, e);
    if (!G.sym) { igClose(&G); return q_d(areaAll(e, env)); }   /* 식으로 못 펼치면 double (itg 와 같은 이유) */
    double a, b; Q256 aq, bq;
    if (e->args.n == 2) { areaBounds(&G, e, &a, &b); aq = igRootQ(&G, a); bq = igRootQ(&G, b); }
    else { aq = limTargetQ(e->args.v[two ? 2 : 1], env); bq = limTargetQ(e->args.v[two ? 3 : 2], env);
        if (aq.c == 3 || bq.c == 3) { igClose(&G); RT(e, "area 의 구간은 숫자 · inf · -inf 입니다"); }
        a = aq.c == 2 ? (aq.s ? -INFINITY : INFINITY) : q_tod(aq); b = bq.c == 2 ? (bq.s ? -INFINITY : INFINITY) : q_tod(bq); }
    if (q_cmp(aq, bq) == 0) { igClose(&G); return q_d(0); }
    if (q_cmp(aq, bq) > 0) { Q256 t = aq; aq = bq; bq = t; double u = a; a = b; b = u; }
    double pt[320], sc; int kd[320], n = areaPts(&G, a, b, pt, kd, 320, &sc);
    Q256 sum = q_d(0), lq = aq; double lo = a;
    for (int i = 0; i <= n; i++) {
        double hi = i < n ? pt[i] : b; Q256 hq = i < n ? (kd[i] == 3 ? igRootQ(&G, pt[i]) : igRefineQ(&G, pt[i], kd[i], b - a)) : bq;
        if (hi > lo) sum = q_add(sum, q_abs(tsSumQ(&G, lo, hi, lq, hq, sc)));
        lo = hi; lq = hq;
    }
    igClose(&G); return sum;
}
/* ───────── 부정적분 itg(f(x)) · 아래 끝만 itg(f(x), x = a) (0.11.1) ─────────
 *   규칙을 차례로: 선형성 (합 · x 가 없는 인수는 밖으로) → 기본 함수표 (안쪽이 x 의 일차식) → 유리식 (다항식 나눗셈 + 부분분수 ·
 *   분모의 근은 동반 행렬의 고윳값을 256 비트로) → 치환 (u = g(x) · f / g′ 가 g 만의 식이면) → 부분적분 (다항식 × eˣ · sin · cos ·
 *   다항식 × ln · atan … · eˣ × sin · cos) → 펼쳐서 다시
 *   결과마다 다시 미분해 원래 식과 14 점에서 맞춰 봄 (double 1e-7 · setQuatroMode 1e-45) — 틀린 식은 버리고 다음 규칙으로 */
static _Thread_local Env *IENV; static _Thread_local Node *IAT;
static Sym *iM(Sym *a, Sym *b) { return syB(SY_MUL, a, b); }
static Sym *iA(Sym *a, Sym *b) { return syB(SY_ADD, a, b); }
static Sym *iP(Sym *a, double n) { return syB(SY_POW, a, syN(n)); }
static Sym *iDiv(Sym *a, Sym *b) { return iM(a, syB(SY_POW, b, syN(-1))); }
static Sym *iNeg(Sym *a) { return iM(syN(-1), a); }
static Sym *iQ(double p, double q) { return syNQ(p / q, q_div(q_d(p), q_d(q))); }
static Sym *iNum(Q256 v) { return syNQ(q_tod(v), v); }
static Sym *iR2D(void) { return iM(syN(180), syB(SY_POW, sy(SY_PI), syN(-1))); }
static Sym *iD2R(void) { return iM(sy(SY_PI), syB(SY_POW, syN(180), syN(-1))); }
static int syHasV(Sym *s) { return s && (s->k == SY_V || syHasV(s->a) || syHasV(s->b)); }
static int iHasU(Sym *s) { return s && (s->k == SY_U || iHasU(s->a) || iHasU(s->b)); }
static Sym *iCopy(Sym *s) { Sym *t = sy(s->k), *keep = t->nx; *t = *s; t->nx = keep; return t; }
static Sym *iRepG(Sym *s, Sym *g) {   /* g 와 같은 부분식을 U 로 */
    if (!s) return NULL; if (syEq(s, g)) return sy(SY_U); if (!syHasX(s)) return s;
    Sym *t = iCopy(s); t->a = iRepG(s->a, g); t->b = iRepG(s->b, g); return t;
}
static Sym *iUtoX(Sym *s) { if (!s) return NULL; if (s->k == SY_U) return sy(SY_X); if (!iHasU(s)) return s; Sym *t = iCopy(s); t->a = iUtoX(s->a); t->b = iUtoX(s->b); return t; }
static Sym *iLin(Sym *u) {   /* u = a·x + b → a (x 가 없고 0 이 아님) · 아니면 NULL */
    if (!syHasX(u)) return NULL;
    Sym *d = sySimp(syD(u, IAT)); if (syHasX(d) || syIsN(d, 0)) return NULL; return d;
}
static const double IPT[] = {0.37, 1.13, 2.71, 0.61, 4.3, 0.15, 7.9, -0.83, -2.4, -0.29, 13.7, 0.93, 0.053, 21.1};
#define NIPT ((int)(sizeof IPT / sizeof *IPT))
static int iOk(Sym *F, Sym *f) {   /* F′ = f 인가 (여러 점에서) */
    Sym *dF = sySimp(syD(F, IAT)); int nano = JB_NANOK; JB_NANOK = 1; int good = 0, bad = 0;
    if (JB_QMODE) {
        Q256 a[NIPT], b[NIPT], sc = q_d(0);
        for (int i = 0; i < NIPT; i++) { a[i] = syEvQ(dF, q_d(IPT[i]), IENV, IAT); b[i] = syEvQ(f, q_d(IPT[i]), IENV, IAT); if (qFin(b[i])) sc = qMax(sc, q_abs(b[i])); }
        Q256 tol = q_pow(q_d(10), q_d(-45)), fl = q_mul(sc, q_pow(q_d(10), q_d(-55)));
        for (int i = 0; i < NIPT && !bad; i++) {
            if (!qFin(a[i]) || !qFin(b[i])) continue;
            Q256 d = q_abs(q_sub(a[i], b[i])), m = qMax(qMax(q_abs(a[i]), q_abs(b[i])), fl);
            if (q_cmp(d, q_mul(tol, m)) > 0) bad = 1; else good++;
        }
    } else {
        double a[NIPT], b[NIPT], sc = 0;
        for (int i = 0; i < NIPT; i++) { a[i] = syEv(dF, IPT[i], IENV, IAT); b[i] = syEv(f, IPT[i], IENV, IAT); if (isfinite(b[i])) sc = fmax(sc, fabs(b[i])); }
        for (int i = 0; i < NIPT && !bad; i++) {
            if (!isfinite(a[i]) || !isfinite(b[i])) continue;
            if (fabs(a[i] - b[i]) > 1e-7 * fmax(fmax(fabs(a[i]), fabs(b[i])), 1e-9 * sc)) bad = 1; else good++;
        }
    }
    JB_NANOK = nano; return !bad && good >= 3;
}
static Sym *iRec(Sym *f, int d);
static Q256 iSnap(Q256 v, Q256 rel) {   /* 작은 분수 (분모 ≤ 1000) 에 아주 가까우면 그 분수로 — 부분분수 계수 · 근이 1/2 · −3 같은 값이면 정확히 */
    if (!qFin(v) || v.c == 0) return v;
    double dv = q_tod(v); if (!isfinite(dv) || fabs(dv) > 1e12) return v;
    Q256 lim = q_mul(q_abs(v), rel);
    for (int q = 1; q <= 1000; q++) { double p = round(dv * q); Q256 r = q_div(q_d(p), q_d(q)); if (q_cmp(q_abs(q_sub(r, v)), lim) <= 0) return r; }
    return v;
}
/* 유리식: 다항식 ÷ 다항식 (계수는 숫자) — 몫은 거듭제곱 규칙 · 나머지는 부분분수
 *   실근 r (중복 m): A₁/(x − r) + … + A_m/(x − r)^m → A ln|x − r| · −A/((j − 1)(x − r)^(j−1))
 *   켤레 복소근 α ± βi (한 번): (Bx + C)/(x² + px + q) → B/2 · ln(x² + px + q) + (C + Bα)/β · atan((x − α)/β)
 *   계수는 몇 점에서 맞춘 연립방정식 (256 비트) 으로 */
static Sym *iRat(Sym *f) {
    Sym *num, *den; splitND(f, &num, &den);
    Sym *nc[41], *dc[41]; int nn = syPoly(sySimp(syEx(num)), nc, 40); if (!nn) return NULL;
    if (!den) {   /* 다항식: Σ cᵢ xⁱ⁺¹ / (i + 1) */
        Sym *r = NULL;
        for (int i = 0; i < nn; i++) { Sym *c = sySimp(nc[i]); if (syIsN(c, 0)) continue; Sym *t = iM(iM(c, iQ(1, i + 1)), iP(sy(SY_X), i + 1)); r = r ? iA(r, t) : t; }
        return r ? r : syN(0);
    }
    int nd = syPoly(sySimp(syEx(den)), dc, 40); if (nd < 2 || nd - 1 > 12) return NULL;
    for (int i = 0; i < nn; i++) if (syHasV(nc[i])) return NULL;
    for (int i = 0; i < nd; i++) if (syHasV(dc[i])) return NULL;
    int dN = nn - 1, dD = nd - 1; Q256 N[41], D[41];
    for (int i = 0; i < 41; i++) N[i] = D[i] = q_d(0);   /* 분자 차수 < 분모 차수면 나머지가 N[nn..dD−1] (= 0) 까지 읽음 */
    for (int i = 0; i < nn; i++) N[i] = syEvQ(sySimp(nc[i]), q_d(0), IENV, IAT);
    for (int i = 0; i < nd; i++) D[i] = syEvQ(sySimp(dc[i]), q_d(0), IENV, IAT);
    while (dD > 0 && D[dD].c == 0) dD--; if (dD < 1) return NULL;
    for (int i = 0; i <= dN; i++) if (!qFin(N[i])) return NULL;
    for (int i = 0; i <= dD; i++) if (!qFin(D[i])) return NULL;
    Q256 ld = D[dD]; for (int i = 0; i <= dD; i++) D[i] = q_div(D[i], ld); for (int i = 0; i <= dN; i++) N[i] = q_div(N[i], ld);
    Q256 Qt[41]; int dQ = dN - dD; for (int k = 0; k < 41; k++) Qt[k] = q_d(0);
    for (int k = dQ; k >= 0; k--) { Qt[k] = N[k + dD]; for (int j = 0; j <= dD; j++) N[k + j] = q_sub(N[k + j], q_mul(Qt[k], D[j])); }
    int dR = dD - 1;   /* 나머지 R = N[0..dD−1] */
    /* 분모의 근: 동반 행렬 → 뉴턴으로 다듬음 */
    Q256 A[144]; CQ w[12];
    for (int i = 0; i < dD * dD; i++) A[i] = q_d(0);
    for (int j = 0; j < dD; j++) A[j] = q_neg(D[dD - 1 - j]);
    for (int i = 1; i < dD; i++) A[i * dD + i - 1] = q_d(1);
    if (cq_eig(dD, A, w, NULL)) return NULL;
    CQ Dc[13]; for (int i = 0; i <= dD; i++) Dc[i] = CQv(D[dD - i], q_d(0));   /* 높은 차수부터 */
    for (int k = 0; k < dD; k++) for (int it = 0; it < 3; it++) {
        CQ p = Dc[0], dp = cqD(0, 0); for (int i = 1; i <= dD; i++) { dp = cqAdd(cqMul(dp, w[k]), p); p = cqAdd(cqMul(p, w[k]), Dc[i]); }
        if (q_cmp(cqAbs(dp), q_pow(q_d(10), q_d(-30))) > 0) w[k] = cqSub(w[k], cqDiv(p, dp));
    }
    /* 같은 근 (중복) 묶기 · 평균 · 작은 분수로 맞춤 · 실근 / 복소근 */
    int used[12] = {0}, nr = 0; CQ rz[12]; int rm[12];
    for (int i = 0; i < dD; i++) {
        if (used[i]) continue; CQ s = w[i]; int m = 1; used[i] = 1; double ai = q_tod(cqAbs(w[i]));
        for (int j = i + 1; j < dD; j++) if (!used[j] && q_tod(cqAbs(cqSub(w[i], w[j]))) <= 1e-5 * (1 + ai)) { s = cqAdd(s, w[j]); m++; used[j] = 1; }
        s = cqSc(s, q_div(q_d(1), q_d(m)));
        Q256 rel = q_pow(q_d(10), q_d(-28));
        s.r = iSnap(s.r, rel); s.i = iSnap(s.i, rel);
        if (q_tod(q_abs(s.i)) <= 1e-20 * (1 + ai)) s.i = q_d(0);
        rz[nr] = s; rm[nr] = m; nr++;
    }
    /* 미지수: 실근마다 m 개 · 복소 켤레 (허수부 > 0 만) 마다 2 개 */
    int cnt = 0, nU = 0; int ki[12]; for (int i = 0; i < nr; i++) { if (rz[i].i.c == 0) { ki[i] = 1; cnt += rm[i]; } else if (!rz[i].i.s) { if (rm[i] > 1) return NULL; ki[i] = 2; cnt += 2; } else ki[i] = 0; }
    if (cnt != dD) return NULL;
    nU = dD;
    Q256 M[144], rhs[12];
    for (int r = 0; r < nU; r++) {
        Q256 x = q_d(0.31 + 0.73 * r + 0.017 * r * r);
        for (int tr = 0; tr < 8; tr++) {   /* 근에 너무 가까운 점은 피함 */
            int near = 0; for (int i = 0; i < nr; i++) if (q_tod(cqAbs(cqSub(CQv(x, q_d(0)), rz[i]))) < 0.05) near = 1;
            if (!near) break; x = q_add(x, q_d(0.137));
        }
        Q256 Rv = q_d(0), Dv = q_d(0); for (int i = dR; i >= 0; i--) Rv = q_add(q_mul(Rv, x), N[i]); for (int i = dD; i >= 0; i--) Dv = q_add(q_mul(Dv, x), D[i]);
        rhs[r] = q_div(Rv, Dv);
        int c = 0;
        for (int i = 0; i < nr; i++) {
            if (ki[i] == 1) { Q256 t = q_sub(x, rz[i].r), p = q_d(1); for (int j = 1; j <= rm[i]; j++) { p = q_mul(p, t); M[r * nU + c++] = q_div(q_d(1), p); } }
            else if (ki[i] == 2) { Q256 qd = q_add(q_mul(q_sub(x, rz[i].r), q_sub(x, rz[i].r)), q_mul(rz[i].i, rz[i].i)); M[r * nU + c++] = q_div(x, qd); M[r * nU + c++] = q_div(q_d(1), qd); }
        }
    }
    for (int c = 0; c < nU; c++) {   /* 가우스 소거 (부분 피벗) */
        int p = c; for (int r = c + 1; r < nU; r++) if (q_cmp(q_abs(M[r * nU + c]), q_abs(M[p * nU + c])) > 0) p = r;
        if (M[p * nU + c].c == 0) return NULL;
        if (p != c) { for (int j = 0; j < nU; j++) { Q256 t = M[c * nU + j]; M[c * nU + j] = M[p * nU + j]; M[p * nU + j] = t; } Q256 t = rhs[c]; rhs[c] = rhs[p]; rhs[p] = t; }
        for (int r = c + 1; r < nU; r++) { Q256 fa = q_div(M[r * nU + c], M[c * nU + c]); if (fa.c == 0) continue; for (int j = c; j < nU; j++) M[r * nU + j] = q_sub(M[r * nU + j], q_mul(fa, M[c * nU + j])); rhs[r] = q_sub(rhs[r], q_mul(fa, rhs[c])); }
    }
    Q256 cf[12]; for (int c = nU - 1; c >= 0; c--) { Q256 s = rhs[c]; for (int j = c + 1; j < nU; j++) s = q_sub(s, q_mul(M[c * nU + j], cf[j])); cf[c] = q_div(s, M[c * nU + c]); }
    Q256 big = q_d(0); for (int c = 0; c < nU; c++) big = qMax(big, q_abs(cf[c]));
    for (int c = 0; c < nU; c++) { if (q_cmp(q_abs(cf[c]), q_mul(big, q_pow(q_d(10), q_d(-40)))) <= 0) cf[c] = q_d(0); else cf[c] = iSnap(cf[c], q_pow(q_d(10), q_d(-40))); }
    Sym *X = sy(SY_X), *F = NULL;
#define IADD(t) do { Sym *t_ = (t); F = F ? iA(F, t_) : t_; } while (0)
    for (int k = 0; k <= dQ; k++) if (Qt[k].c) IADD(iM(iNum(q_div(Qt[k], q_d(k + 1))), iP(X, k + 1)));
    int c = 0;
    for (int i = 0; i < nr; i++) {
        if (ki[i] == 1) {
            Sym *u = rz[i].r.c ? iA(X, iNum(q_neg(rz[i].r))) : X;
            for (int j = 1; j <= rm[i]; j++, c++) {
                if (!cf[c].c) continue;
                if (j == 1) IADD(iM(iNum(cf[c]), syF(F_LN, syF(F_ABS, u))));
                else IADD(iM(iNum(q_div(cf[c], q_d(1 - j))), iP(u, 1 - j)));
            }
        } else if (ki[i] == 2) {
            Q256 B = cf[c], C = cf[c + 1], al = rz[i].r, be = rz[i].i; c += 2;
            Sym *qd = iA(iA(iP(X, 2), iM(iNum(q_mul(q_d(-2), al)), X)), iNum(q_add(q_mul(al, al), q_mul(be, be))));
            if (B.c) IADD(iM(iNum(q_div(B, q_d(2))), syF(F_LN, qd)));
            Q256 k2 = q_div(q_add(C, q_mul(B, al)), be);
            if (k2.c) IADD(iM(iNum(k2), syF(F_ATANR, iM(iA(X, iNum(q_neg(al))), iNum(q_div(q_d(1), be))))));
        }
    }
#undef IADD
    return F ? F : syN(0);
}
/* ∫ P(x) k^(αx² + βx + γ) dx (다항식 × 가우스 · α ln k < 0) → 오차 함수 erf
 *   A = −α ln k · B = β ln k 라 하면 G = e^(−Ax² + Bx): ∫G = ½√(π/A) e^(B²/4A) erf(√A x − B/(2√A))
 *   ∫xⁿG = (−xⁿ⁻¹G + (n − 1)∫xⁿ⁻²G + B∫xⁿ⁻¹G) / (2A) */
static Sym *iGauss(Sym *f) {
    Sym *fa[64]; int n = mulFacs(f, fa, 0, 64); Sym *g = NULL, *P = syN(1);
    for (int i = 0; i < n; i++) { if (!g && fa[i]->k == SY_POW && !syHasX(fa[i]->a) && syHasX(fa[i]->b)) g = fa[i]; else P = iM(P, fa[i]); }
    if (!g) return NULL;
    Sym *q[65], *pc[65]; if (syPoly(g->b, q, 8) != 3) return NULL;
    int np = syPoly(P, pc, 32); if (!np) return NULL;
    Sym *L = syF(F_LN, g->a), *A = sySimp(iNeg(iM(q[2], L))), *B = sySimp(iM(q[1], L));
    double av = syEv(A, 0, IENV, IAT); if (!(av > 0) || !isfinite(av)) return NULL;
    Sym *X = sy(SY_X), *I[32], *rA = syF(F_SQRT, A);
    I[0] = iM(iM(syN(0.5), syF(F_SQRT, iDiv(sy(SY_PI), A))), iM(syB(SY_POW, g->a, iA(q[0], iDiv(iP(B, 2), iM(iM(syN(4), A), L)))), syF(F_ERF, iA(iM(rA, X), iNeg(iDiv(B, iM(syN(2), rA)))))));
    Sym *R = iM(pc[0], I[0]);
    for (int k = 1; k < np; k++) {
        Sym *t = iNeg(k == 1 ? g : iM(iP(X, k - 1), g)); if (k >= 2) t = iA(t, iM(syN(k - 1), I[k - 2])); t = iA(t, iM(B, I[k - 1]));
        I[k] = sySimp(iDiv(t, iM(syN(2), A))); R = iA(R, iM(pc[k], I[k]));
    }
    return sySimp(R);
}
/* 기본 함수표 (인수 하나 · 안쪽 u 가 x 의 일차식 · a = u′) */
static Sym *iTab(Sym *r, int d) {
    Sym *X = sy(SY_X);
    if (r->k == SY_X) return iM(syN(0.5), iP(X, 2));
    if (r->k == SY_POW) {
        Sym *u = r->a, *n = r->b;
        if (!syHasX(n) && u->k == SY_FN && (u->f == F_SQRT || (u->f == F_RT && fmod(u->v, 2) == 0)) && iLin(u->a))   /* (√v)^n = v^(n/2) */
            return iTab(syB(SY_POW, u->a, sySimp(iM(n, syN(u->f == F_SQRT ? 0.5 : 1 / u->v)))), d);
        if (!syHasX(n)) {
            Sym *a = iLin(u);
            if (a) {
                if (syIsN(n, -1)) return iDiv(syF(F_LN, syF(F_ABS, u)), a);
                Sym *n1 = sySimp(iA(n, syN(1))); return iDiv(syB(SY_POW, u, n1), iM(n1, a));
            }
            if (u->k == SY_FN && n->k == SY_N && (a = iLin(u->a))) {
                Sym *v = u->a; int f = u->f; double k = n->v;
                if (k == -2 && f == F_COSH) return iDiv(syF(F_TANH, v), a);
                if (k == -2 && f == F_SINH) return iDiv(iNeg(syB(SY_POW, syF(F_TANH, v), syN(-1))), a);
                if (k == 2 && f == F_TANH) return iRec(iA(syN(1), iNeg(iP(syF(F_COSH, v), -2))), d + 1);
                if (k == 2 && (f == F_SINH || f == F_COSH)) return iRec(iM(syN(0.5), iA(syF(F_COSH, iM(syN(2), v)), syN(f == F_COSH ? 1 : -1))), d + 1);
                if (k == -2 && f == F_COSR) return iDiv(syF(F_TANR, v), a);
                if (k == -2 && f == F_SINR) return iDiv(iNeg(syB(SY_POW, syF(F_TANR, v), syN(-1))), a);
                if (k == -2 && f == F_COS) return iDiv(iM(iR2D(), syF(F_TAN, v)), a);
                if (k == -2 && f == F_SIN) return iDiv(iNeg(iM(iR2D(), syB(SY_POW, syF(F_TAN, v), syN(-1)))), a);
                if (k == 2 && (f == F_SINR || f == F_COSR || f == F_SIN || f == F_COS)) {   /* sin² = (1 − cos 2v)/2 · cos² = (1 + cos 2v)/2 */
                    int cf = (f == F_SINR || f == F_COSR) ? F_COSR : F_COS;
                    Sym *c2 = syF(cf, iM(syN(2), v));
                    return iRec(iM(syN(0.5), iA(syN(1), (f == F_SINR || f == F_SIN) ? iNeg(c2) : c2)), d + 1);
                }
                if (k == 2 && (f == F_TANR || f == F_TAN)) return iRec(iA(iP(syF(f == F_TANR ? F_COSR : F_COS, v), -2), syN(-1)), d + 1);
            }
            return NULL;
        }
        if (!syHasX(u)) { Sym *a = iLin(n); if (a) return iDiv(r, iM(a, syF(F_LN, u))); }   /* k^(a x + b) */
        return NULL;
    }
    if (r->k == SY_FN) {
        Sym *u = r->a, *a = iLin(u), *F; if (!a) return NULL;
        Sym *one_u2 = iA(syN(1), iNeg(iP(u, 2))), *ln1u2 = syF(F_LN, iA(syN(1), iP(u, 2)));
        switch (r->f) {
        case F_SINR: F = iNeg(syF(F_COSR, u)); break;
        case F_COSR: F = syF(F_SINR, u); break;
        case F_TANR: F = iNeg(syF(F_LN, syF(F_ABS, syF(F_COSR, u)))); break;
        case F_SIN: F = iNeg(iM(iR2D(), syF(F_COS, u))); break;
        case F_COS: F = iM(iR2D(), syF(F_SIN, u)); break;
        case F_TAN: F = iNeg(iM(iR2D(), syF(F_LN, syF(F_ABS, syF(F_COS, u))))); break;
        case F_LN: F = iA(iM(u, syF(F_LN, u)), iNeg(u)); break;
        case F_LOG10: F = iDiv(iA(iM(u, syF(F_LN, u)), iNeg(u)), syF(F_LN, syN(10))); break;
        case F_SQRT: F = iM(iQ(2, 3), iP(u, 1.5)); break;
        case F_RT: F = iM(iQ(r->v, r->v + 1), iM(u, r)); break;
        case F_ATANR: F = iA(iM(u, syF(F_ATANR, u)), iNeg(iM(syN(0.5), ln1u2))); break;
        case F_ASINR: F = iA(iM(u, syF(F_ASINR, u)), syF(F_SQRT, one_u2)); break;
        case F_ACOSR: F = iA(iM(u, syF(F_ACOSR, u)), iNeg(syF(F_SQRT, one_u2))); break;
        case F_ATAN: F = iA(iM(u, syF(F_ATAN, u)), iNeg(iM(iR2D(), iM(syN(0.5), ln1u2)))); break;
        case F_ASIN: F = iA(iM(u, syF(F_ASIN, u)), iM(iR2D(), syF(F_SQRT, one_u2))); break;
        case F_ACOS: F = iA(iM(u, syF(F_ACOS, u)), iNeg(iM(iR2D(), syF(F_SQRT, one_u2)))); break;
        case F_ABS: F = iM(syN(0.5), iM(u, syF(F_ABS, u))); break;
        case F_SINH: F = syF(F_COSH, u); break;
        case F_COSH: F = syF(F_SINH, u); break;
        case F_TANH: F = syF(F_LN, syF(F_COSH, u)); break;
        case F_ASINH: F = iA(iM(u, r), iNeg(syF(F_SQRT, iA(iP(u, 2), syN(1))))); break;
        case F_ACOSH: F = iA(iM(u, r), iNeg(syF(F_SQRT, iA(iP(u, 2), syN(-1))))); break;
        case F_ATANH: F = iA(iM(u, r), iM(syN(0.5), syF(F_LN, one_u2))); break;
        case F_ERF: case F_ERFC: F = iA(iM(u, r), iM(syN(r->f == F_ERF ? 1 : -1), iM(syB(SY_POW, sy(SY_PI), syN(-0.5)), syB(SY_POW, syE(), iNeg(iP(u, 2)))))); break;
        case F_POLY: if (r->v == 0) F = syF(F_LNGAM, u); else { F = syF(F_POLY, u); F->v = r->v - 1; } break;
        default: return NULL;
        }
        return iDiv(F, a);
    }
    return NULL;
}
static int iCands(Sym *s, Sym *top, Sym **c, int n, int max) {   /* 치환 후보: 함수 · 거듭제곱 · 합 (x 가 있는 것) */
    if (!s || !syHasX(s) || s->k == SY_X) return n;
    if (s != top && (s->k == SY_FN || s->k == SY_POW || s->k == SY_ADD) && n < max) { int dup = 0; for (int i = 0; i < n; i++) if (syEq(c[i], s)) { dup = 1; break; } if (!dup) c[n++] = s; }
    n = iCands(s->a, top, c, n, max); return iCands(s->b, top, c, n, max);
}
static Sym *iSub(Sym *f, int d) {   /* ∫ h(g(x)) g′(x) dx = H(g(x)) */
    Sym *c[40]; int n = iCands(f, f, c, 0, 40);
    for (int i = 0; i < n; i++) {
        Sym *g = c[i], *dg = sySimp(syD(g, IAT));
        if (!syHasX(dg)) continue;   /* 일차식 안쪽은 함수표 · 펼치기가 맡음 */
        Sym *q = sySimp(iM(f, syB(SY_POW, dg, syN(-1))));
        Sym *q2 = iRepG(q, g); if (syHasX(q2) || !iHasU(q2)) continue;
        Sym *H = iRec(iUtoX(q2), d + 1); if (!H) continue;
        Sym *F = syRepX(H, g); if (iOk(F, f)) return F;
    }
    return NULL;
}
static int iLogLike(Sym *s) { if (s->k == SY_POW && s->b->k == SY_N && s->b->v >= 1 && s->b->v == round(s->b->v) && s->b->v <= 8) s = s->a; if (s->k != SY_FN) return 0; switch (s->f) { case F_LN: case F_LOG10: case F_ATANR: case F_ASINR: case F_ACOSR: case F_ATAN: case F_ASIN: case F_ACOS: case F_ASINH: case F_ACOSH: case F_ATANH: case F_ERF: case F_ERFC: return 1; default: return 0; } }
static Sym *iParts(Sym *f, int d) {   /* ∫ u dv = u v − ∫ v du */
    Sym *fa[64]; int n = mulFacs(f, fa, 0, 64); Sym *P = NULL, *T = NULL, *T2 = NULL; int nt = 0;
    for (int i = 0; i < n; i++) { Sym *pc[21]; if (syPoly(fa[i], pc, 20) >= 2) P = P ? iM(P, fa[i]) : fa[i]; else { nt++; if (!T) T = fa[i]; else T2 = fa[i]; } }
    if (nt == 2 && !P) {   /* eˣ × sin · cos (돌아오는 꼴) — 공식으로: ∫e^(Ax) sin(Bx) = e^(Ax)(A sin − B cos)/(A² + B²) */
        Sym *E = T->k == SY_POW && !syHasX(T->a) ? T : T2->k == SY_POW && !syHasX(T2->a) ? T2 : NULL, *S = E == T ? T2 : T;
        if (E && S->k == SY_FN && (S->f == F_SINR || S->f == F_COSR || S->f == F_SIN || S->f == F_COS)) {
            Sym *al = iLin(E->b), *ga = iLin(S->a); if (!al || !ga) return NULL;
            int deg = S->f == F_SIN || S->f == F_COS, isSin = S->f == F_SINR || S->f == F_SIN;
            Sym *w = deg ? iM(iD2R(), S->a) : S->a, *Ar = iM(al, syF(F_LN, E->a)), *Br = deg ? iM(ga, iD2R()) : ga;
            Sym *sn = syF(F_SINR, w), *cs = syF(F_COSR, w);
            Sym *num = isSin ? iA(iM(Ar, sn), iNeg(iM(Br, cs))) : iA(iM(Ar, cs), iM(Br, sn));
            Sym *F = iDiv(iM(E, num), iA(iP(Ar, 2), iP(Br, 2)));
            if (iOk(F, f)) return F;
        }
        return NULL;
    }
    if (nt == 1 && !P && iLogLike(T)) P = syN(1);   /* ∫ ln² x = x ln² x − ∫ x · (ln² x)′ */
    if (nt != 1 || !P) return NULL;
    Sym *pc[21]; int np = syPoly(sySimp(syEx(P)), pc, 20); if (np < 1 || np > 12 || (np < 2 && !iLogLike(T))) return NULL;
    Sym *F;
    if (iLogLike(T)) {   /* u = ln … (미분하면 유리식) · dv = 다항식 */
        Sym *W = iRat(P); if (!W) return NULL;
        Sym *I2 = iRec(sySimp(iM(W, syD(T, IAT))), d + 1); if (!I2) return NULL;
        F = iA(iM(T, W), iNeg(I2));
    } else {   /* u = 다항식 (미분할수록 차수가 줆) · dv = eˣ · sin · cos … */
        Sym *V = iRec(T, d + 1); if (!V) return NULL;
        Sym *I2 = iRec(sySimp(iM(sySimp(syD(P, IAT)), V)), d + 1); if (!I2) return NULL;
        F = iA(iM(P, V), iNeg(I2));
    }
    return iOk(F, f) ? F : NULL;
}
static Sym *iRec(Sym *f, int d) {
    if (d > 24) return NULL;
    f = sySimp(f);
    if (!syHasX(f)) return iM(f, sy(SY_X));
    if (f->k == SY_ADD) {
        Sym *t[128]; int n = addTerms(f, t, 0, 128); Sym *r = NULL; int ok = 1;
        for (int i = 0; i < n && ok; i++) { Sym *I = iRec(t[i], d + 1); if (!I) ok = 0; else r = r ? iA(r, I) : I; }
        if (ok) return r;
        Sym *R = iRat(f); if (R && iOk(R, f)) return R;
        return NULL;
    }
    Sym *fa[64]; int n = mulFacs(f, fa, 0, 64); Sym *c = NULL, *xr = NULL;
    for (int i = 0; i < n; i++) if (!syHasX(fa[i])) c = c ? iM(c, fa[i]) : fa[i]; else xr = xr ? iM(xr, fa[i]) : fa[i];
    if (c) { Sym *I = iRec(xr, d + 1); return I ? iM(c, I) : NULL; }
    Sym *F;
    if (n == 1 && (F = iTab(f, d)) && iOk(F, f)) return F;
    if ((F = iRat(f)) && iOk(F, f)) return F;
    if ((F = iGauss(f)) && iOk(F, f)) return F;
    if ((F = iSub(f, d))) return F;
    if ((F = iParts(f, d))) return F;
    Sym *e = sySimp(syEx(f)); if (!syEq(e, f)) { F = iRec(e, d + 1); if (F) return F; }
    return NULL;
}
static Sym *syIntTop(Sym *f) { Sym *F = iRec(f, 0); return F ? sySimp(F) : NULL; }
static const char *ITG_NO = "식으로 적분할 수 없습니다 (sin x / x · e^x / x 처럼 식으로 된 부정적분이 없는 함수 · 또는 아직 모르는 꼴) — 구간을 주면 itg(f(x), x = a, b) 는 숫자로 됩니다";
static Sym *itgSymF(Node *e, Env *env) {   /* itg(f(x)) 의 F (못 찾으면 오류) */
    Env *se = IENV; Node *sa = IAT; IENV = env; IAT = e;
    Sym *f = sySimp(syBuild(e->args.v[0], env)), *F = syIntTop(f);
    IENV = se; IAT = sa;
    if (!F) { syFreeAll(); RT(e, "itg: %s", ITG_NO); }
    return F;
}
static Sym *itgSoftF(Node *e, Env *env) {   /* 식으로 펼쳐지고 적분되면 F · 아니면 NULL */
    int so = SY_SOFT, fa = SY_FAILED; SY_SOFT = 1; SY_FAILED = 0;
    Sym *f = syBuild(e->args.v[0], env); int bad = SY_FAILED; SY_SOFT = so; SY_FAILED = fa;
    if (bad) return NULL;
    Env *se = IENV; Node *sa = IAT; IENV = env; IAT = e;
    Sym *F = syIntTop(sySimp(f)); IENV = se; IAT = sa; return F;
}
static int itgClean(Node *e, Env *env, double lo, double hi) {   /* [lo, hi] 안에 끊긴 점이 없나 (있으면 F(x) − F(a) 대신 숫자로 · 발산은 거기서 오류) */
    Ig G; igOpen(&G, e->args.v[0], env, e); double bp[64], sc; int bk[64]; int n = igBreaks(&G, lo, hi, bp, bk, 64, &sc); igClose(&G);
    for (int i = 0; i < n; i++) if (bk[i] != 2) return 0;   /* 꺾임만은 괜찮음 */
    return 1;
}
static double itgLow(Node *e, Env *env) {   /* itg(f(x), x = a) = ∫[a, x] f */
    double a = limTarget(e->args.v[1], env), x = xNow(env, e);
    if (isnan(a) || isinf(a)) RT(e->args.v[1], "itg(f(x), x = a) 의 a 는 숫자입니다");
    if (a == x) return 0;
    double lo = a < x ? a : x, hi = a < x ? x : a;
    Sym *F = itgSoftF(e, env);
    if (F && itgClean(e, env, lo, hi)) { int nano = JB_NANOK; JB_NANOK = 1; double v = syEv(F, x, env, e) - syEv(F, a, env, e); JB_NANOK = nano; if (isfinite(v)) return v; }
    return a < x ? itgAll2(e, env, a, x) : -itgAll2(e, env, x, a);
}
static Q256 itgRangeQ(Node *e, Env *env, Q256 aq, Q256 bq);
static Q256 itgLowQ(Node *e, Env *env) {
    Q256 aq = limTargetQ(e->args.v[1], env), xq = xNowQ(env, e);
    if (!qFin(aq)) RT(e->args.v[1], "itg(f(x), x = a) 의 a 는 숫자입니다");
    if (q_cmp(aq, xq) == 0) return q_d(0);
    double a = q_tod(aq), x = q_tod(xq), lo = a < x ? a : x, hi = a < x ? x : a;
    Sym *F = itgSoftF(e, env);
    if (F && itgClean(e, env, lo, hi)) { int nano = JB_NANOK; JB_NANOK = 1; Q256 v = q_sub(syEvQ(F, xq, env, e), syEvQ(F, aq, env, e)); JB_NANOK = nano; if (qFin(v)) return v; }
    return q_cmp(aq, xq) < 0 ? itgRangeQ(e, env, aq, xq) : q_neg(itgRangeQ(e, env, xq, aq));
}
static Sym *itgLowSym(Node *e, Env *env) {   /* avM.formula(itg(f(x), x = a)) = F(x) − F(a) */
    Sym *F = itgSymF(e, env);
    Sym *as = JB_QMODE ? iNum(limTargetQ(e->args.v[1], env)) : syN(limTarget(e->args.v[1], env));
    return sySimp(iA(F, iNeg(syRepX(F, as))));
}
/* ── 복소 경로 적분 itg(f(z), z = 경로) (0.11.1 · docs/design/path-integral.md 1 단계) ──
 *   경로: 직선 z = a, b · 꺾은선 z = [p0, …] · 원 z = circle(c, r, 방향?) · 원호 z = arc(c, r, θ0, θ1) (도)
 *   닫힌 매끈한 경로 (원 · 한 바퀴 원호) = 사다리꼴 (주기 함수라 지수적으로 수렴 · 점을 두 배씩)
 *   열린 조각 (직선 · 원호) = tanh-sinh (t ∈ [0, 1] · 끝점까지의 거리를 따로 · 끝에서 무한대인 1/√z 도)
 *   f 는 z (comp) 칸 하나짜리 환경에서 ev · JB_NANOK (경로 위 정의 안 됨 → NaN → 오류) */
typedef struct { Node *fe; Env *xe; Slot *zs; Node *at; int nanOld, soft, bad; } Pf;   /* soft = 원 위에서 정의 안 되면 오류 대신 bad (residue) */
static void pfOpen(Pf *F, Node *fe, Env *env, Node *at) {
    F->fe = fe; F->at = at; F->xe = env_new(env); F->zs = env_def(F->xe, jb_in("z"), TY_COMP, NULL, v_cpx(0, 0));
    F->nanOld = JB_NANOK; JB_NANOK = 1; F->soft = F->bad = 0;
}
static void pfClose(Pf *F) { JB_NANOK = F->nanOld; for (int i = 0; i < F->xe->n; i++) { v_free(&F->xe->s[i]->v); free(F->xe->s[i]); } free(F->xe->s); free(F->xe); }
static Cx pfD(Pf *F, Cx z) {
    v_free(&F->zs->v); F->zs->v = v_cpx(z.r, z.i);
    Value r = ev(F->fe, F->xe); Cx w = CX(NAN, NAN);
    if (r.k == V_NUM) w = CX(r.u.n, 0); else if (r.k == V_CPX) w = CX(r.u.cx[0], r.u.cx[1]); else if (r.k == V_QD) w = CX(q_tod(qd_of(r)), 0);
    else { v_free(&r); pfClose(F); RT(F->fe, "경로 적분의 식은 z 로 계산하는 복소수 (또는 숫자) 를 돌려줘야 합니다"); }
    v_free(&r); return w;
}
static CQ pfQ(Pf *F, CQ z) {
    v_free(&F->zs->v); F->zs->v = v_cpxq(z.r, z.i);
    Value r = ev(F->fe, F->xe); CQ w;
    if (r.k == V_NUM || r.k == V_QD || r.k == V_BIG || r.k == V_CPX) w = cqOfV(r, F->fe, "경로 적분의 식");
    else { v_free(&r); pfClose(F); RT(F->fe, "경로 적분의 식은 z 로 계산하는 복소수 (또는 숫자) 를 돌려줘야 합니다"); }
    v_free(&r); return w;
}
static int cxFin(Cx z) { return isfinite(z.r) && isfinite(z.i); }
static int cqFin(CQ z) { return z.r.c <= 1 && z.i.c <= 1; }
static void pathBad(Pf *F, double zr, double zi, const char *why) {
    char *a = fmt_float(zr), *b = fmt_float(fabs(zi)); char m[96]; snprintf(m, sizeof m, "%s %s %si", a, zi < 0 ? "-" : "+", b); free(a); free(b);
    const char *nm = F->at->k == N_CALL && F->at->name ? F->at->name : "itg";
    pfClose(F); RT(F->at, "%s: 경로 위 z ≈ %s %s", nm, m, why);
}
static void circSlow(Pf *F, double cr, double ci, double r) {
    char *a = fmt_float(cr), *b = fmt_float(fabs(ci)), *c = fmt_float(r);
    char m[160]; snprintf(m, sizeof m, "중심 %s %s %si · 반지름 %s", a, ci < 0 ? "-" : "+", b, c); free(a); free(b); free(c);
    pfClose(F); RT(F->at, "%s: 원 (%s) 위에서 적분이 수렴하지 않습니다 — 원이 가지 자름선 (log · √ · ** 의 음의 실수축) 을 지나거나 원 위 · 아주 가까이에 특이점이 있습니다 (반지름을 바꾸거나 arc 로 나눕니다)", F->at->k == N_CALL && F->at->name ? F->at->name : "itg", m);
}
/* 조각: 직선 (a → b) 또는 원호 (c + r e^{iθ} · θ0 → θ1 · 라디안) */
typedef struct { int arc, cur; Cx a, b, c; double r, t0, t1; CQ aq, bq, cq; Q256 rq, t0q, t1q; Node *g; Env *te; Slot *ts; } Pc;   /* cur = 아무 곡선 z = g(t) (t0 → t1) */
/* 아무 곡선 z = g(t): g 는 t (이 식만의 실수 변수) 로 계산하는 복소수 식 · z'(t) 는 리더스 외삽 (중심 차분을 1.4 배씩 줄여 가며)
 *   — 구간 밖은 계산하지 않음 (끝점 가까이에서는 h 를 끝까지의 거리로 줄임 · 그곳은 tanh-sinh 무게가 아주 작음) */
static void curOpen(Pc *P, Node *g, const char *tn, Env *env) { P->cur = 1; P->g = g; P->te = env_new(env); P->ts = env_def(P->te, jb_in(tn), TY_FLOAT, NULL, v_num(0)); }
static void curClose(Pc *P) { if (!P->te) return; for (int i = 0; i < P->te->n; i++) { v_free(&P->te->s[i]->v); free(P->te->s[i]); } free(P->te->s); free(P->te); P->te = NULL; }
static Cx curD(Pc *P, double t) {
    v_free(&P->ts->v); P->ts->v = v_num(t);
    int no = JB_NANOK; JB_NANOK = 1; Value r = ev(P->g, P->te); JB_NANOK = no;
    Cx z = CX(NAN, NAN);
    if (r.k == V_NUM) z = CX(r.u.n, 0); else if (r.k == V_CPX) z = CX(r.u.cx[0], r.u.cx[1]); else if (r.k == V_QD) z = CX(q_tod(qd_of(r)), 0);
    else { v_free(&r); RT(P->g, "곡선 z = g(t) 의 식은 복소수 (또는 숫자) 를 돌려줘야 합니다"); }
    v_free(&r); return z;
}
static CQ curQ(Pc *P, Q256 t) {
    v_free(&P->ts->v); P->ts->v = v_qd(t);
    int no = JB_NANOK; JB_NANOK = 1; Value r = ev(P->g, P->te); JB_NANOK = no;
    if (r.k != V_NUM && r.k != V_QD && r.k != V_BIG && r.k != V_CPX) { v_free(&r); RT(P->g, "곡선 z = g(t) 의 식은 복소수 (또는 숫자) 를 돌려줘야 합니다"); }
    CQ z = cqOfV(r, P->g, "곡선 z = g(t)"); v_free(&r); return z;
}
static Cx curDer(Pc *P, double t) {
    double lo = fmin(P->t0, P->t1), hi = fmax(P->t0, P->t1), h = fmin(0.1 * (hi - lo), 0.9 * fmin(t - lo, hi - t));
    if (!(h > 1e-300)) h = 1e-300;
    Cx a[10][10], ans = CX(NAN, NAN); double err = INFINITY;
    a[0][0] = cMul(cSub(curD(P, t + h), curD(P, t - h)), CX(0.5 / h, 0));
    for (int i = 1; i < 10; i++) {
        h /= 1.4; a[0][i] = cMul(cSub(curD(P, t + h), curD(P, t - h)), CX(0.5 / h, 0)); double fac = 1.96;
        for (int j = 1; j <= i; j++) {
            a[j][i] = cMul(cSub(cMul(a[j - 1][i], CX(fac, 0)), a[j - 1][i - 1]), CX(1 / (fac - 1), 0)); fac *= 1.96;
            double et = fmax(cAbs(cSub(a[j][i], a[j - 1][i])), cAbs(cSub(a[j][i], a[j - 1][i - 1])));
            if (et <= err) { err = et; ans = a[j][i]; }
        }
        if (cAbs(cSub(a[i][i], a[i - 1][i - 1])) >= 2 * err) break;
    }
    return ans;
}
/* 256 비트: 16 차 중심 차분 (점 ±1h ~ ±8h · 계수 c_k = (−1)^{k+1} (8!)² / (k (8−k)! (8+k)!)) · h = 2e-4 × 조각 길이 (끝 가까이는 거리/9)
 *   오차 ≈ ε/h + h¹⁶ → 약 1e-63 (곡선 조각의 허용치는 1e-58) */
static CQ curDerQ(Pc *P, Q256 t) {
    static Q256 C[9]; static int init;
    if (!init) { Q256 f8 = q_d(40320); for (int k = 1; k <= 8; k++) { Q256 num = q_mul(f8, f8), den = q_d(k); for (int j = 2; j <= 8 - k; j++) den = q_mul(den, q_d(j)); for (int j = 2; j <= 8 + k; j++) den = q_mul(den, q_d(j)); C[k] = q_div(num, den); if (!(k & 1)) C[k] = q_neg(C[k]); } init = 1; }
    Q256 lo = q_cmp(P->t0q, P->t1q) < 0 ? P->t0q : P->t1q, hi = q_cmp(P->t0q, P->t1q) < 0 ? P->t1q : P->t0q, dl = q_sub(t, lo), dh = q_sub(hi, t);
    Q256 h = q_mul(q_d(2e-4), q_sub(hi, lo)), e9 = q_div(q_cmp(dl, dh) < 0 ? dl : dh, q_d(9)); if (q_cmp(e9, h) < 0) h = e9;
    if (h.c == 0) return cqD(0, 0);
    CQ S = cqD(0, 0);
    for (int k = 1; k <= 8; k++) { Q256 kh = q_mul(q_d(k), h); S = cqAdd(S, cqSc(cqSub(curQ(P, q_add(t, kh)), curQ(P, q_sub(t, kh))), C[k])); }
    return cqSc(S, q_div(q_d(1), h));
}
static Cx pcZ(Pc *P, double d, int fromEnd) {   /* 시작 (또는 끝) 에서 t 로 d 만큼 간 점 */
    if (P->cur) return curD(P, fromEnd ? P->t1 - (P->t1 - P->t0) * d : P->t0 + (P->t1 - P->t0) * d);
    if (!P->arc) { Cx dz = cSub(P->b, P->a); return fromEnd ? cSub(P->b, cMul(dz, CX(d, 0))) : cAdd(P->a, cMul(dz, CX(d, 0))); }
    double th = fromEnd ? P->t1 - (P->t1 - P->t0) * d : P->t0 + (P->t1 - P->t0) * d;
    return cAdd(P->c, CX(P->r * cos(th), P->r * sin(th)));
}
static Cx pcDz(Pc *P, Cx z) { if (!P->arc) return cSub(P->b, P->a); Cx u = cSub(z, P->c); return CX(-u.i * (P->t1 - P->t0), u.r * (P->t1 - P->t0)); }   /* dz/dt */
static CQ pcZQ(Pc *P, Q256 d, int fromEnd) {
    if (P->cur) { Q256 sp = q_sub(P->t1q, P->t0q); return curQ(P, fromEnd ? q_sub(P->t1q, q_mul(sp, d)) : q_add(P->t0q, q_mul(sp, d))); }
    if (!P->arc) { CQ dz = cqSub(P->bq, P->aq); return fromEnd ? cqSub(P->bq, cqSc(dz, d)) : cqAdd(P->aq, cqSc(dz, d)); }
    Q256 sp = q_sub(P->t1q, P->t0q), th = fromEnd ? q_sub(P->t1q, q_mul(sp, d)) : q_add(P->t0q, q_mul(sp, d));
    return cqAdd(P->cq, CQv(q_mul(P->rq, q_cos(th, 0)), q_mul(P->rq, q_sin(th, 0))));
}
static CQ pcDzQ(Pc *P, CQ z) { if (!P->arc) return cqSub(P->bq, P->aq); CQ u = cqSub(z, P->cq); Q256 sp = q_sub(P->t1q, P->t0q); return CQv(q_neg(q_mul(u.i, sp)), q_mul(u.r, sp)); }
static Cx pcAt(Pc *P, double d, int fe, Cx *dz) {   /* 점과 dz/dτ (τ ∈ [0, 1]) */
    if (P->cur) { double t = fe ? P->t1 - (P->t1 - P->t0) * d : P->t0 + (P->t1 - P->t0) * d; Cx z = curD(P, t); *dz = cMul(curDer(P, t), CX(P->t1 - P->t0, 0)); return z; }
    Cx z = pcZ(P, d, fe); *dz = pcDz(P, z); return z;
}
static CQ pcAtQ(Pc *P, Q256 d, int fe, CQ *dz) {
    if (P->cur) { Q256 sp = q_sub(P->t1q, P->t0q), t = fe ? q_sub(P->t1q, q_mul(sp, d)) : q_add(P->t0q, q_mul(sp, d)); CQ z = curQ(P, t); *dz = cqSc(curDerQ(P, t), sp); return z; }
    CQ z = pcZQ(P, d, fe); *dz = pcDzQ(P, z); return z;
}
/* 열린 조각: tanh-sinh — t = 1/2 ± (1/2)(1 − d) · d = 2/(e^{2u} + 1) (끝점까지 · 앞 단계 점은 다시 씀) */
static Cx pcTS(Pf *F, Pc *P) {
    double tol = 1e-14;
    Cx dzm, zm = pcAt(P, 0.5, 0, &dzm), g0 = cMul(pfD(F, zm), dzm);
    if (!cxFin(g0)) pathBad(F, zm.r, zm.i, "에서 식이 정의되지 않습니다 (극 · 0 으로 나눔 — 주값 적분은 하지 않음)");
    Cx S = cMul(g0, CX(M_PI / 2, 0)), prev = CX(NAN, NAN); double Sa = cAbs(g0) * M_PI / 2;
    for (int l = 0; l <= 11; l++) {
        double h = ldexp(1, -l);
        for (int k = 1; k * h <= 6.8; k += l ? 2 : 1) {
            double t = k * h, u = M_PI / 2 * sinh(t), d = exp(-u) / cosh(u), w = M_PI / 2 * cosh(t) / (cosh(u) * cosh(u)), dd = d / 2;
            if (dd == 0) break;
            Cx q1, q2, z1 = pcAt(P, dd, 0, &q1), v1 = cMul(pfD(F, z1), q1), z2 = pcAt(P, dd, 1, &q2), v2 = cMul(pfD(F, z2), q2);
            if (!cxFin(v1) || !cxFin(v2)) {
                if (d < 1e-12) continue;   /* 끝점 바로 옆 (적분할 수 있는 특이점이면 무게가 0 으로) */
                Cx zb = cxFin(v1) ? z2 : z1; pathBad(F, zb.r, zb.i, "에서 식이 정의되지 않습니다 (극 · 0 으로 나눔 — 주값 적분은 하지 않음)");
            }
            S = cAdd(S, cMul(cAdd(v1, v2), CX(w, 0))); Sa += w * (cAbs(v1) + cAbs(v2));
        }
        Cx I = cMul(S, CX(h / 2, 0));
        if (l >= 3 && cAbs(cSub(I, prev)) <= tol * (h / 2 * Sa) + 1e-300) return I;
        prev = I;
    }
    pathBad(F, zm.r, zm.i, "근처 조각에서 적분이 수렴하지 않습니다 — 경로 위 · 끝점이나 아주 가까이에 극이 있거나 (1/z 의 0) 가지 자름선 (log · √) 을 지납니다");
    return prev;
}
static CQ pcTSQ(Pf *F, Pc *P) {
    Q256 tol = q_pow(q_d(10), q_d(P->cur ? -58 : -66)), tiny = q_pow(q_d(10), q_d(-72)), pi2 = q_mul(q_d(0.5), q_pi()), half = q_d(0.5);
    CQ dzm, zm = pcAtQ(P, half, 0, &dzm), g0 = cqMul(pfQ(F, zm), dzm);
    if (!cqFin(g0)) pathBad(F, q_tod(zm.r), q_tod(zm.i), "에서 식이 정의되지 않습니다 (극 · 0 으로 나눔 — 주값 적분은 하지 않음)");
    CQ S = cqSc(g0, pi2), prev = CQv(q_nan(), q_nan()); Q256 Sa = q_mul(cqAbs(g0), pi2);
    int kcut = QTS;
    for (int l = 0; l <= QLV; l++) {
        int st = 1 << (QLV - l);
        for (int k = st; k <= kcut; k += l ? 2 * st : st) {
            Q256 d, w; qtsNode(k, &d, &w); Q256 dd = q_mul(half, d);
            if (dd.c == 0) { if (!l) kcut = k; break; }
            CQ q1, q2, z1 = pcAtQ(P, dd, 0, &q1), v1 = cqMul(pfQ(F, z1), q1), z2 = pcAtQ(P, dd, 1, &q2), v2 = cqMul(pfQ(F, z2), q2);
            if (!cqFin(v1) || !cqFin(v2)) {
                if (q_tod(d) < 1e-30) continue;
                CQ zb = cqFin(v1) ? z2 : z1; pathBad(F, q_tod(zb.r), q_tod(zb.i), "에서 식이 정의되지 않습니다 (극 · 0 으로 나눔 — 주값 적분은 하지 않음)");
            }
            Q256 tm = q_mul(w, q_add(cqAbs(v1), cqAbs(v2)));
            S = cqAdd(S, cqSc(cqAdd(v1, v2), w)); Sa = q_add(Sa, tm);
            if (!l && k >= 3 * st && q_cmp(tm, q_mul(tiny, Sa)) < 0) { kcut = k; break; }
        }
        Q256 h2 = q_mul(half, q_pow(q_d(2), q_d(-l))); CQ I = cqSc(S, h2);
        if (l >= 3 && q_cmp(cqAbs(cqSub(I, prev)), q_mul(tol, q_mul(h2, Sa))) <= 0) return I;
        prev = I;
    }
    pathBad(F, q_tod(zm.r), q_tod(zm.i), "근처 조각에서 적분이 수렴하지 않습니다 — 경로 위 · 끝점이나 아주 가까이에 극이 있거나 (1/z 의 0) 가지 자름선 (log · √) 을 지납니다");
    return prev;
}
/* 닫힌 원 (한 바퀴 · dir = ±1): 사다리꼴 Σ f(z_k) · i (z_k − c) · dir · 2π/N */
static Cx circTrap(Pf *F, Cx c, double r, double t0, int dir, double *sa) {
    int N = 8; Cx S = CX(0, 0); double Sa = 0, prevOk = 0, pdd = INFINITY; Cx prev = CX(0, 0);
    for (int k = 0; k < N; k++) { double th = t0 + dir * 2 * M_PI * k / N; Cx z = cAdd(c, CX(r * cos(th), r * sin(th))), g = cMul(pfD(F, z), CX(-(z.i - c.i) * dir, (z.r - c.r) * dir)); if (!cxFin(g)) { if (F->soft) { F->bad = 1; return CX(NAN, NAN); } pathBad(F, z.r, z.i, "에서 식이 정의되지 않습니다 (원 위의 극 — 반지름을 바꿉니다)"); } S = cAdd(S, g); Sa += cAbs(g); }
    for (;;) {
        Cx I = cMul(S, CX(2 * M_PI / N, 0));
        double dd = cAbs(cSub(I, prev));
        if (prevOk && N >= 32 && dd <= 1e-14 * (Sa * 2 * M_PI / N) + 1e-300) { if (sa) *sa = Sa * 2 * M_PI / N; return I; }
        if (prevOk && N >= 64 && dd >= 0.5 * pdd && dd <= 1e-11 * (Sa * 2 * M_PI / N)) { if (sa) *sa = Sa * 2 * M_PI / N; return I; }   /* 반올림 바닥 */
        pdd = dd;
        if (N >= (1 << 20)) { if (F->soft) { F->bad = 1; return CX(NAN, NAN); } circSlow(F, c.r, c.i, r); }
        prev = I; prevOk = 1;
        for (int k = 0; k < N; k++) { double th = t0 + dir * 2 * M_PI * (k + 0.5) / N; Cx z = cAdd(c, CX(r * cos(th), r * sin(th))), g = cMul(pfD(F, z), CX(-(z.i - c.i) * dir, (z.r - c.r) * dir)); if (!cxFin(g)) { if (F->soft) { F->bad = 1; return CX(NAN, NAN); } pathBad(F, z.r, z.i, "에서 식이 정의되지 않습니다 (원 위의 극 — 반지름을 바꿉니다)"); } S = cAdd(S, g); Sa += cAbs(g); }
        N *= 2;
    }
}
static CQ circTrapQ(Pf *F, CQ c, Q256 r, Q256 t0, int dir, Q256 *sa) {
    Q256 tp = q_mul(q_d(2 * dir), q_pi()), tol = q_pow(q_d(10), q_d(-68)), pdq = q_d(INFINITY); int N = 8; CQ S = cqD(0, 0), prev = cqD(0, 0); Q256 Sa = q_d(0); int prevOk = 0;
    #define CTQ_ADD(frac) { Q256 th = q_add(t0, q_mul(tp, frac)); CQ z = cqAdd(c, CQv(q_mul(r, q_cos(th, 0)), q_mul(r, q_sin(th, 0)))), u = cqSub(z, c), g = cqMul(pfQ(F, z), dir > 0 ? CQv(q_neg(u.i), u.r) : CQv(u.i, q_neg(u.r))); \
        if (!cqFin(g)) { if (F->soft) { F->bad = 1; return CQv(q_nan(), q_nan()); } pathBad(F, q_tod(z.r), q_tod(z.i), "에서 식이 정의되지 않습니다 (원 위의 극 — 반지름을 바꿉니다)"); } S = cqAdd(S, g); Sa = q_add(Sa, cqAbs(g)); }
    for (int k = 0; k < N; k++) CTQ_ADD(q_div(q_d(k), q_d(N)))
    for (;;) {
        Q256 hq = q_div(q_mul(q_d(2), q_pi()), q_d(N)); CQ I = cqSc(S, hq);
        Q256 dq = cqAbs(cqSub(I, prev));
        if (prevOk && N >= 32 && q_cmp(dq, q_mul(tol, q_mul(Sa, hq))) <= 0) { if (sa) *sa = q_mul(Sa, hq); return I; }
        if (prevOk && N >= 64 && q_cmp(dq, q_mul(q_d(0.5), pdq)) >= 0 && q_cmp(dq, q_mul(q_pow(q_d(10), q_d(-55)), q_mul(Sa, hq))) <= 0) { if (sa) *sa = q_mul(Sa, hq); return I; }   /* 반올림 바닥 (작은 원 · 지움) — 더 줄지 않음 */
        pdq = dq;
        if (N >= (1 << 16)) { if (F->soft) { F->bad = 1; return CQv(q_nan(), q_nan()); } circSlow(F, q_tod(c.r), q_tod(c.i), q_tod(r)); }
        prev = I; prevOk = 1;
        for (int k = 0; k < N; k++) CTQ_ADD(q_div(q_add(q_d(k), q_d(0.5)), q_d(N)))
        N *= 2;
    }
    #undef CTQ_ADD
}
/* 닫힌 매끈한 곡선 (g · g' 이 처음과 끝에서 같음): t_k = t0 + kT/N 의 사다리꼴 (주기 함수 → 지수적으로 수렴)
 *   z'(t_k) 는 표본의 푸리에 급수를 미분 (FFT · 스펙트럼 미분) — 미분에 g 를 더 계산하지 않음 · N 을 두 배로 할 때 앞의 표본을 다시 씀 */
static void fftD(Cx *a, int n, int inv) {
    for (int i = 1, j = 0; i < n; i++) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { Cx t = a[i]; a[i] = a[j]; a[j] = t; } }
    for (int len = 2; len <= n; len <<= 1) { double ang = 2 * M_PI / len * (inv ? 1 : -1); Cx wl = CX(cos(ang), sin(ang));
        for (int i = 0; i < n; i += len) { Cx w = CX(1, 0); for (int j = 0; j < len / 2; j++) { Cx u = a[i + j], v = cMul(a[i + j + len / 2], w); a[i + j] = cAdd(u, v); a[i + j + len / 2] = cSub(u, v); w = cMul(w, wl); } } }
    if (inv) for (int i = 0; i < n; i++) { a[i].r /= n; a[i].i /= n; }
}
static void fftQ(CQ *a, int n, int inv) {   /* 회전 인자는 그 길이마다 q_cos · q_sin 으로 바로 (곱해 나가면 오차가 쌓임) */
    for (int i = 1, j = 0; i < n; i++) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { CQ t = a[i]; a[i] = a[j]; a[j] = t; } }
    CQ *tw = jb_alloc(sizeof(CQ) * (size_t)(n / 2 + 1)); Q256 tp = q_mul(q_d(inv ? 2 : -2), q_pi());
    for (int j = 0; j < n / 2; j++) { Q256 ang = q_div(q_mul(tp, q_d(j)), q_d(n)); tw[j] = CQv(q_cos(ang, 0), q_sin(ang, 0)); }
    for (int len = 2; len <= n; len <<= 1) { int st = n / len;
        for (int i = 0; i < n; i += len) for (int j = 0; j < len / 2; j++) { CQ u = a[i + j], v = cqMul(a[i + j + len / 2], tw[j * st]); a[i + j] = cqAdd(u, v); a[i + j + len / 2] = cqSub(u, v); } }
    free(tw);
    if (inv) { Q256 in = q_div(q_d(1), q_d(n)); for (int i = 0; i < n; i++) a[i] = cqSc(a[i], in); }
}
static Cx curTrap(Pf *F, Pc *P) {
    double T = P->t1 - P->t0, pdd = INFINITY; Cx prev = CX(0, 0), *z = NULL, *d = NULL; int N = 16, M = 0, ok = 0;
    for (int lv = 0; lv < 13; lv++, N *= 2) {
        Cx *zn = jb_alloc(sizeof(Cx) * (size_t)N); d = jb_realloc(d, sizeof(Cx) * (size_t)N);
        for (int k = 0; k < N; k++) zn[k] = (M && !(k & 1)) ? z[k / 2] : curD(P, P->t0 + T * k / N);
        free(z); z = zn; M = N;
        for (int k = 0; k < N; k++) { if (!cxFin(z[k])) { free(z); free(d); pathBad(F, NAN, NAN, "근처에서 곡선 z = g(t) 를 계산할 수 없습니다"); } d[k] = z[k]; }
        fftD(d, N, 0);
        for (int m = 0; m < N; m++) { int mm = m < N / 2 ? m : m == N / 2 ? 0 : m - N; double w = 2 * M_PI * mm / T; d[m] = CX(-d[m].i * w, d[m].r * w); }
        fftD(d, N, 1);
        Cx S = CX(0, 0); double Sa = 0;
        for (int k = 0; k < N; k++) { Cx g = cMul(pfD(F, z[k]), d[k]); if (!cxFin(g)) { Cx zk = z[k]; free(z); free(d); pathBad(F, zk.r, zk.i, "에서 식이 정의되지 않습니다 (곡선 위의 극)"); } S = cAdd(S, g); Sa += cAbs(g); }
        Cx I = cMul(S, CX(T / N, 0)); double sc = Sa * fabs(T) / N, dd = cAbs(cSub(I, prev));
        if ((ok && dd <= 1e-14 * sc + 1e-300) || (ok && N >= 128 && dd >= 0.5 * pdd && dd <= 1e-11 * sc)) { free(z); free(d); return I; }
        prev = I; ok = 1; pdd = dd;
    }
    free(z); free(d); F->bad = 1;   /* 수렴 안 함 (곡선 안에 꺾인 곳 · 특이점 가까이) → 부른 쪽이 tanh-sinh 로 */
    return prev;
}
static CQ curTrapQ(Pf *F, Pc *P) {
    Q256 T = q_sub(P->t1q, P->t0q), tol = q_pow(q_d(10), q_d(-66)), lim = q_pow(q_d(10), q_d(-58)), pdd = q_d(INFINITY); CQ prev = cqD(0, 0), *z = NULL, *d = NULL; int N = 16, M = 0, ok = 0;
    for (int lv = 0; lv < 11; lv++, N *= 2) {
        CQ *zn = jb_alloc(sizeof(CQ) * (size_t)N); d = jb_realloc(d, sizeof(CQ) * (size_t)N);
        for (int k = 0; k < N; k++) zn[k] = (M && !(k & 1)) ? z[k / 2] : curQ(P, q_add(P->t0q, q_div(q_mul(T, q_d(k)), q_d(N))));
        free(z); z = zn; M = N;
        for (int k = 0; k < N; k++) { if (!cqFin(z[k])) { free(z); free(d); pathBad(F, NAN, NAN, "근처에서 곡선 z = g(t) 를 계산할 수 없습니다"); } d[k] = z[k]; }
        fftQ(d, N, 0);
        Q256 w0 = q_div(q_mul(q_d(2), q_pi()), T);
        for (int m = 0; m < N; m++) { int mm = m < N / 2 ? m : m == N / 2 ? 0 : m - N; Q256 w = q_mul(w0, q_d(mm)); d[m] = CQv(q_neg(q_mul(d[m].i, w)), q_mul(d[m].r, w)); }
        fftQ(d, N, 1);
        CQ S = cqD(0, 0); Q256 Sa = q_d(0);
        for (int k = 0; k < N; k++) { CQ g = cqMul(pfQ(F, z[k]), d[k]); if (!cqFin(g)) { CQ zk = z[k]; free(z); free(d); pathBad(F, q_tod(zk.r), q_tod(zk.i), "에서 식이 정의되지 않습니다 (곡선 위의 극)"); } S = cqAdd(S, g); Sa = q_add(Sa, cqAbs(g)); }
        Q256 hq = q_div(T, q_d(N)); CQ I = cqSc(S, hq); Q256 sc = q_abs(q_mul(Sa, hq)), dd = cqAbs(cqSub(I, prev));
        if ((ok && q_cmp(dd, q_mul(tol, sc)) <= 0) || (ok && N >= 128 && q_cmp(dd, q_mul(q_d(0.5), pdd)) >= 0 && q_cmp(dd, q_mul(lim, sc)) <= 0)) { free(z); free(d); return I; }
        prev = I; ok = 1; pdd = dd;
    }
    free(z); free(d); F->bad = 1;
    return prev;
}
static int curClosed(Pc *P) {   /* double 로 봄: g(t0) = g(t1) · g'(t0) = g'(t1) (구간 밖 한 걸음은 괜찮다고 봄 — 주기 곡선) */
    double h = 1e-5 * fabs(P->t1 - P->t0);
    Cx a = curD(P, P->t0), b = curD(P, P->t1), da = cMul(cSub(curD(P, P->t0 + h), curD(P, P->t0 - h)), CX(0.5 / h, 0)), db = cMul(cSub(curD(P, P->t1 + h), curD(P, P->t1 - h)), CX(0.5 / h, 0));
    double sc = fmax(1, fmax(cAbs(a), cAbs(b))), sd = fmax(1e-300, fmax(cAbs(da), cAbs(db)));
    return cxFin(a) && cxFin(b) && cxFin(da) && cxFin(db) && cAbs(cSub(a, b)) <= 1e-12 * sc && cAbs(cSub(da, db)) <= 1e-6 * sd;
}
static CQ ptQ(Node *n, Env *env) { if (n->ty == TY_FLOAT || n->ty == TY_INT || n->ty == TY_QUATRO) return CQv(evQ(n, env), q_d(0)); return argCq(n, env, "경로의 점"); }
static Cx ptD(Node *n, Env *env) { Value v = ev(n, env); Cx z = cxOf(v, n, "경로의 점"); v_free(&v); if (!cxFin(z)) RT(n, "경로의 점은 유한한 수입니다"); return z; }
static int isPathCall(Node *p, const char *nm) { return p->k == N_CALL && !p->lib && !strcmp(p->name, nm); }
/* gph.setPath 의 점: circle · arc → 한 바퀴 512 조각 (16 ~ 200000) · [점] · 리스트 → 그대로 */
static Cx *pathPoints(Node *p, Node *tA, Node *tB, Env *env, int *np) {
    int q0 = JB_QMODE; JB_QMODE = 0; Cx *z = NULL; int n = 0;
    if (tA) {   /* 아무 곡선 z = g(t) — 2048 조각 (정의 안 되는 t 는 끊김 = NaN) */
        double d0 = evn(tA, env), d1 = evn(tB, env);
        if (!isfinite(d0) || !isfinite(d1) || d0 == d1) { JB_QMODE = q0; RT(tA, "곡선의 %s 구간은 서로 다른 유한한 수입니다", tA->argKey); }
        Pc P; memset(&P, 0, sizeof P); curOpen(&P, p, tA->argKey, env);
        n = 2049; z = jb_alloc(sizeof(Cx) * (size_t)n);
        for (int k = 0; k < n; k++) z[k] = curD(&P, d0 + (d1 - d0) * k / (n - 1));
        curClose(&P);
        if (cAbs(cSub(z[0], z[n - 1])) <= 1e-9 * fmax(1, cAbs(z[0]))) z[n - 1] = z[0];
    } else if (p->k == N_CALL && !p->lib && (!strcmp(p->name, "circle") || !strcmp(p->name, "arc"))) {
        Node **A = p->args.v; int ci = p->name[0] == 'c'; Cx c = ptD(A[0], env); double r = evn(A[1], env), t0 = 0, t1 = 2 * M_PI;
        if (!(r > 0) || !isfinite(r)) { JB_QMODE = q0; RT(A[1], "%s 의 반지름은 0 보다 큰 수입니다 (받은 값: %g)", p->name, r); }
        if (ci && p->args.n > 2) { double dv = evn(A[2], env); if (dv != 1 && dv != -1) { JB_QMODE = q0; RT(A[2], "circle 의 셋째 값은 방향 — 1 (반시계 · 기본) 또는 -1 (시계) 입니다 (받은 값: %g)", dv); } t1 = 2 * M_PI * dv; }
        if (!ci) { double d0 = evn(A[2], env), d1 = evn(A[3], env); if (!isfinite(d0) || !isfinite(d1) || fabs(d1 - d0) > 360000) { JB_QMODE = q0; RT(p, "arc 의 각도는 유한한 수 (도 · 1000 바퀴까지) 입니다"); } t0 = d0 * M_PI / 180; t1 = d1 * M_PI / 180; }
        int m = (int)ceil(fabs(t1 - t0) / (2 * M_PI) * 512); if (m < 16) m = 16; if (m > 200000) m = 200000;
        z = jb_alloc(sizeof(Cx) * (size_t)(m + 1));
        for (int k = 0; k <= m; k++) { double th = t0 + (t1 - t0) * k / m; z[k] = cAdd(c, CX(r * cos(th), r * sin(th))); }
        if (ci || fabs(fabs(t1 - t0) - 2 * M_PI * round(fabs(t1 - t0) / (2 * M_PI))) < 1e-12) z[m] = z[0];   /* 닫힌 원 = 처음 = 끝 (정확히) */
        n = m + 1;
    } else if (p->k == N_MAT) {
        n = p->args.n; z = jb_alloc(sizeof(Cx) * (size_t)(n ? n : 1)); for (int i = 0; i < n; i++) z[i] = ptD(p->args.v[i], env);
    } else {
        Value L = ev(p, env);
        if (L.k != V_LIST) { v_free(&L); JB_QMODE = q0; RT(p, "경로는 circle(중심, 반지름) · arc(중심, 반지름, 시작각, 끝각) · [점, …] 입니다"); }
        n = L.u.l->n; z = jb_alloc(sizeof(Cx) * (size_t)(n ? n : 1));
        for (int i = 0; i < n; i++) { z[i] = cxOf(L.u.l->items[i], p, "경로의 점"); if (!cxFin(z[i])) { v_free(&L); free(z); JB_QMODE = q0; RT(p, "경로의 점은 유한한 수입니다"); } }
        v_free(&L);
    }
    JB_QMODE = q0;
    if (n < 2 || n > 200001) { free(z); RT(p, "경로는 점 2 ~ 200000 개입니다 (받은 점: %d개)", n); }
    *np = n; return z;
}
/* ── 5 단계: 한 값 부정적분이 있으면 식으로 바로 — F(끝) − F(시작) ──
 *   f(z) 를 항 c · zⁿ · e^(a z + b) 의 합으로 펼침 (c · a · b 복소수 · n 정수 · + − × ÷ (항 하나로) · ** 정수 · avM.exp(일차식))
 *   항마다: a = 0 이면 c z^(n+1)/(n+1) (n = −1 은 log → 숫자로) · a ≠ 0 · n ≥ 0 이면 e^(az+b) Σ (−1)^k n!/(n−k)! z^(n−k) / a^(k+1)
 *   펼칠 수 없거나 log · 지수적분 꼴이면 0 (숫자 적분으로) · 음의 거듭제곱이 있으면 경로가 0 을 지나지 않을 때만 */
typedef struct { CQ c, a, b; int n; } CTm;
#define CTMAX 256
static int nodeHasZ(Node *e) {
    if (!e) return 0;
    if (e->k == N_ID && e->name && !strcmp(e->name, "z")) return 1;
    if (nodeHasZ(e->a) || nodeHasZ(e->b)) return 1;
    if (e->k == N_CALL || e->k == N_MAT) for (int i = 0; i < e->args.n; i++) if (nodeHasZ(e->args.v[i])) return 1;
    return 0;
}
static int cqZero(CQ z) { return z.r.c == 0 && z.i.c == 0; }
static CQ ctConst(Node *e, Env *env) { return JB_QMODE ? ptQ(e, env) : ({ Cx z = ptD(e, env); cqD(z.r, z.i); }); }
static int ctMulL(CTm *x, int nx, CTm *y, int ny, CTm *o) {
    if ((long)nx * ny > CTMAX) return -1;
    int n = 0; for (int i = 0; i < nx; i++) for (int j = 0; j < ny; j++) o[n++] = (CTm){cqMul(x[i].c, y[j].c), cqAdd(x[i].a, y[j].a), cqAdd(x[i].b, y[j].b), x[i].n + y[j].n};
    return n;
}
static int ctOf(Node *e, Env *env, CTm *o) {
    if (!nodeHasZ(e)) { o[0] = (CTm){ctConst(e, env), cqD(0, 0), cqD(0, 0), 0}; return 1; }
    if (e->k == N_ID) { o[0] = (CTm){cqD(1, 0), cqD(0, 0), cqD(0, 0), 1}; return 1; }
    if (e->k == N_UN && (e->op == '-' || e->op == '+')) { int n = ctOf(e->a, env, o); if (n > 0 && e->op == '-') for (int i = 0; i < n; i++) o[i].c = cqSc(o[i].c, q_d(-1)); return n; }
    if (e->k == N_BIN) {
        CTm *x = jb_alloc(sizeof(CTm) * CTMAX), *y = jb_alloc(sizeof(CTm) * CTMAX); int nx = ctOf(e->a, env, x), ny = -1, n = -1;
        if (nx < 0) goto done;
        if (e->op == 'P') {
            if (nodeHasZ(e->b)) goto done;
            double k = q_tod(ctConst(e->b, env).r); if (k != floor(k) || fabs(k) > 64) goto done;
            if (k < 0) { if (nx != 1 || cqZero(x[0].c)) goto done; x[0] = (CTm){cqDiv(cqD(1, 0), x[0].c), cqSc(x[0].a, q_d(-1)), cqSc(x[0].b, q_d(-1)), -x[0].n}; k = -k; }
            CTm *r = jb_alloc(sizeof(CTm) * CTMAX), *t = jb_alloc(sizeof(CTm) * CTMAX); int nr = 1; r[0] = (CTm){cqD(1, 0), cqD(0, 0), cqD(0, 0), 0};
            for (int i = 0; i < (int)k && nr >= 0; i++) { nr = ctMulL(r, nr, x, nx, t); if (nr >= 0) memcpy(r, t, sizeof(CTm) * (size_t)nr); }
            if (nr >= 0) memcpy(o, r, sizeof(CTm) * (size_t)nr); n = nr; free(r); free(t); goto done;
        }
        ny = ctOf(e->b, env, y); if (ny < 0) goto done;
        if (e->op == '+' || e->op == '-') { if (nx + ny > CTMAX) goto done; memcpy(o, x, sizeof(CTm) * (size_t)nx); for (int i = 0; i < ny; i++) { o[nx + i] = y[i]; if (e->op == '-') o[nx + i].c = cqSc(y[i].c, q_d(-1)); } n = nx + ny; goto done; }
        if (e->op == '*') { n = ctMulL(x, nx, y, ny, o); goto done; }
        if (e->op == '/') { if (ny != 1 || cqZero(y[0].c)) goto done; y[0] = (CTm){cqDiv(cqD(1, 0), y[0].c), cqSc(y[0].a, q_d(-1)), cqSc(y[0].b, q_d(-1)), -y[0].n}; n = ctMulL(x, nx, y, 1, o); goto done; }
    done:
        free(x); free(y); return n;
    }
    if (e->k == N_CALL && e->avmQ && !strcmp(e->name, "exp") && e->args.n == 1) {   /* avM.exp(a z + b) */
        CTm *x = jb_alloc(sizeof(CTm) * CTMAX); int nx = ctOf(e->args.v[0], env, x); CQ a = cqD(0, 0), b = cqD(0, 0); int ok = nx > 0;
        for (int i = 0; ok && i < nx; i++) { if (!cqZero(x[i].a) || !cqZero(x[i].b) || x[i].n < 0 || x[i].n > 1) ok = 0; else if (x[i].n) a = cqAdd(a, x[i].c); else b = cqAdd(b, x[i].c); }
        free(x); if (!ok) return -1;
        o[0] = (CTm){cqD(1, 0), a, b, 0}; return 1;
    }
    return -1;
}
static CQ cqPowI(CQ z, int n) { if (n < 0) return cqDiv(cqD(1, 0), cqPowI(z, -n)); CQ r = cqD(1, 0); while (n) { if (n & 1) r = cqMul(r, z); z = cqMul(z, z); n >>= 1; } return r; }
static CQ ctF(CTm *t, int n, CQ z) {   /* 부정적분 F(z) */
    CQ S = cqD(0, 0);
    for (int i = 0; i < n; i++) {
        if (cqZero(t[i].a)) { S = cqAdd(S, cqMul(cqMul(t[i].c, cqExp(t[i].b)), cqSc(cqPowI(z, t[i].n + 1), q_div(q_d(1), q_d(t[i].n + 1))))); continue; }
        CQ E = cqMul(t[i].c, cqExp(cqAdd(cqMul(t[i].a, z), t[i].b))), P = cqD(0, 0), ia = cqDiv(cqD(1, 0), t[i].a), ak = ia; Q256 fac = q_d(1);
        for (int k = 0; k <= t[i].n; k++) { CQ term = cqMul(cqSc(cqPowI(z, t[i].n - k), fac), ak); P = k & 1 ? cqSub(P, term) : cqAdd(P, term); fac = q_mul(fac, q_d(t[i].n - k)); ak = cqMul(ak, ia); }
        S = cqAdd(S, cqMul(E, P));
    }
    return S;
}
static int segNear0(Cx A, Cx B) {   /* 선분 A → B 가 0 을 (거의) 지나는가 */
    Cx d = cSub(B, A); double L2 = d.r * d.r + d.i * d.i, t = L2 > 0 ? -(A.r * d.r + A.i * d.i) / L2 : 0; t = fmin(1, fmax(0, t));
    return cAbs(cAdd(A, cMul(d, CX(t, 0)))) <= 1e-9 * fmax(1, fmax(cAbs(A), cAbs(B)));
}
static int exactPath(Node *e, Env *env, CQ *res) {
    Node *fe = e->args.v[0], *p = e->args.v[1];
    CTm *t = jb_alloc(sizeof(CTm) * CTMAX); int n = ctOf(fe, env, t), neg = 0;
    if (n <= 0) { free(t); return 0; }
    for (int i = 0; i < n; i++) { if (cqZero(t[i].c)) continue; if (cqZero(t[i].a) ? t[i].n == -1 : t[i].n < 0) { free(t); return 0; } if (t[i].n < 0) neg = 1; }
    CQ A, B;
    if (e->args.n == 4 && e->args.v[2]->argKey) {   /* 곡선: 끝점만 (0 을 지나는지 모르므로 음의 거듭제곱이면 숫자로) */
        if (neg) { free(t); return 0; }
        Pc P; memset(&P, 0, sizeof P); curOpen(&P, p, e->args.v[2]->argKey, env);
        if (JB_QMODE) { A = curQ(&P, evQ(e->args.v[2], env)); B = curQ(&P, evQ(e->args.v[3], env)); }
        else { Cx a = curD(&P, evn(e->args.v[2], env)), b = curD(&P, evn(e->args.v[3], env)); A = cqD(a.r, a.i); B = cqD(b.r, b.i); }
        curClose(&P);
    } else if (e->args.n == 3) { A = ctConst(p, env); B = ctConst(e->args.v[2], env); if (neg && segNear0(CX(q_tod(A.r), q_tod(A.i)), CX(q_tod(B.r), q_tod(B.i)))) { free(t); return 0; } }
    else if (isPathCall(p, "circle") || isPathCall(p, "arc")) {
        Node **R = p->args.v; CQ c = ctConst(R[0], env); Q256 r = JB_QMODE ? evQ(R[1], env) : q_d(evn(R[1], env)); double rd = q_tod(r);
        if (!(rd > 0) || !isfinite(rd)) { free(t); return 0; }   /* 반지름 오류는 숫자 쪽이 알림 */
        if (neg && fabs(q_tod(cqAbs(c)) - rd) <= 1e-9 * fmax(1, rd)) { free(t); return 0; }
        if (p->name[0] == 'c') { if (p->args.n > 2) { double dv = evn(R[2], env); if (dv != 1 && dv != -1) { free(t); return 0; } } free(t); *res = cqD(0, 0); return 1; }   /* 닫힌 원 = 0 */
        Q256 k = q_div(q_pi(), q_d(180)), th0 = q_mul(JB_QMODE ? evQ(R[2], env) : q_d(evn(R[2], env)), k), th1 = q_mul(JB_QMODE ? evQ(R[3], env) : q_d(evn(R[3], env)), k);
        if (!isfinite(q_tod(th0)) || !isfinite(q_tod(th1))) { free(t); return 0; }
        A = cqAdd(c, CQv(q_mul(r, q_cos(th0, 0)), q_mul(r, q_sin(th0, 0)))); B = cqAdd(c, CQv(q_mul(r, q_cos(th1, 0)), q_mul(r, q_sin(th1, 0))));
    } else {   /* 꺾은선: 처음 · 끝 (음의 거듭제곱이면 조각마다 0 을 피하는지) */
        int m = 0; CQ *pts = NULL;
        if (p->k == N_MAT) { m = p->args.n; pts = jb_alloc(sizeof(CQ) * (size_t)(m ? m : 1)); for (int i = 0; i < m; i++) pts[i] = ctConst(p->args.v[i], env); }
        else { Value L = ev(p, env); if (L.k != V_LIST) { v_free(&L); free(t); return 0; } m = L.u.l->n; pts = jb_alloc(sizeof(CQ) * (size_t)(m ? m : 1)); for (int i = 0; i < m; i++) pts[i] = cqOfV(L.u.l->items[i], p, "꺾은선의 점"); v_free(&L); }
        if (m < 2) { free(pts); free(t); return 0; }
        for (int i = 0; neg && i + 1 < m; i++) if (segNear0(CX(q_tod(pts[i].r), q_tod(pts[i].i)), CX(q_tod(pts[i + 1].r), q_tod(pts[i + 1].i)))) { free(pts); free(t); return 0; }
        A = pts[0]; B = pts[m - 1]; free(pts);
    }
    if (!cqFin(A) || !cqFin(B)) { free(t); return 0; }
    CQ r = cqSub(ctF(t, n, B), ctF(t, n, A)); free(t);
    if (!cqFin(r)) return 0;
    *res = r; return 1;
}
static Value pathQuery(Node *e, Env *env) {
    { CQ r; if (exactPath(e, env, &r)) return JB_QMODE ? cqVal(r) : cxVal(CX(q_tod(r.r), q_tod(r.i))); }   /* 한 값 부정적분 → 식으로 바로 */
    Node *fe = e->args.v[0], *p = e->args.v[1]; int Q = JB_QMODE;
    Pc pcs[1]; Pf F; Cx S = CX(0, 0); CQ SQ = cqD(0, 0);
    if (e->args.n == 4 && e->args.v[2]->argKey) {   /* 아무 곡선 z = g(t), t = t0, t1 — 4 조각 (quatro 1 조각) 으로 tanh-sinh */
        Node *tA = e->args.v[2], *tB = e->args.v[3];
        Q256 a0 = Q ? evQ(tA, env) : q_d(0), a1 = Q ? evQ(tB, env) : q_d(0); double d0 = Q ? q_tod(a0) : evn(tA, env), d1 = Q ? q_tod(a1) : evn(tB, env);
        if (!isfinite(d0) || !isfinite(d1)) RT(tA, "곡선의 %s 구간은 유한한 수입니다", tA->argKey);
        if (d0 == d1) return Q ? cqVal(cqD(0, 0)) : cxVal(CX(0, 0));
        pfOpen(&F, fe, env, e);
        { Pc t; memset(&t, 0, sizeof t); curOpen(&t, p, tA->argKey, env); t.t0 = d0; t.t1 = d1; t.t0q = a0; t.t1q = a1;
          if (curClosed(&t)) { F.bad = 0; if (Q) SQ = curTrapQ(&F, &t); else S = curTrap(&F, &t); if (!F.bad) { curClose(&t); pfClose(&F); return Q ? cqVal(SQ) : cxVal(S); } S = CX(0, 0); SQ = cqD(0, 0); }
          curClose(&t); }
        int np = Q ? 1 : 4;   /* quatro 는 한 조각 (점마다 미분이 비쌈) */
        for (int i = 0; i < np; i++) {
            memset(pcs, 0, sizeof pcs); curOpen(pcs, p, tA->argKey, env);
            pcs[0].t0 = d0 + (d1 - d0) * i / np; pcs[0].t1 = d0 + (d1 - d0) * (i + 1) / np;
            if (Q) { Q256 sp = q_sub(a1, a0); pcs[0].t0q = q_add(a0, q_div(q_mul(sp, q_d(i)), q_d(np))); pcs[0].t1q = q_add(a0, q_div(q_mul(sp, q_d(i + 1)), q_d(np))); SQ = cqAdd(SQ, pcTSQ(&F, pcs)); }
            else S = cAdd(S, pcTS(&F, pcs));
            curClose(pcs);
        }
        pfClose(&F); return Q ? cqVal(SQ) : cxVal(S);
    }
    if (e->args.n == 3 || p->k == N_MAT || !(isPathCall(p, "circle") || isPathCall(p, "arc"))) {   /* 직선 · 꺾은선 */
        int n = 0, cap = 0; Cx *zs = NULL; CQ *zq = NULL;
        #define PUSHPT(nd) { if (n == cap) { cap = cap ? 2 * cap : 16; zs = jb_realloc(zs, sizeof(Cx) * (size_t)cap); zq = jb_realloc(zq, sizeof(CQ) * (size_t)cap); } if (Q) { zq[n] = ptQ(nd, env); zs[n] = CX(q_tod(zq[n].r), q_tod(zq[n].i)); } else zs[n] = ptD(nd, env); n++; }
        if (e->args.n == 3) { PUSHPT(p) PUSHPT(e->args.v[2]) }
        else if (p->k == N_MAT) { for (int i = 0; i < p->args.n; i++) PUSHPT(p->args.v[i]) }
        else {
            Value L = ev(p, env);
            if (L.k != V_LIST) { v_free(&L); RT(p, "경로는 직선 (z = 시작, 끝) · 꺾은선 (z = [점, …]) · circle(중심, 반지름) · arc(중심, 반지름, 시작각, 끝각) 입니다"); }
            for (int i = 0; i < L.u.l->n; i++) {
                if (n == cap) { cap = cap ? 2 * cap : 16; zs = jb_realloc(zs, sizeof(Cx) * (size_t)cap); zq = jb_realloc(zq, sizeof(CQ) * (size_t)cap); }
                if (Q) { zq[n] = cqOfV(L.u.l->items[i], p, "꺾은선의 점"); zs[n] = CX(q_tod(zq[n].r), q_tod(zq[n].i)); } else { zs[n] = cxOf(L.u.l->items[i], p, "꺾은선의 점"); if (!cxFin(zs[n])) { v_free(&L); RT(p, "꺾은선의 점은 유한한 수입니다"); } }
                n++;
            }
            v_free(&L);
        }
        #undef PUSHPT
        if (n < 2 || n > 10000) { free(zs); free(zq); RT(p, "꺾은선은 점 2 ~ 10000 개입니다 (받은 점: %d개)", n); }
        pfOpen(&F, fe, env, e);
        for (int i = 0; i + 1 < n; i++) {
            if (zs[i].r == zs[i + 1].r && zs[i].i == zs[i + 1].i && (!Q || (q_cmp(zq[i].r, zq[i + 1].r) == 0 && q_cmp(zq[i].i, zq[i + 1].i) == 0))) continue;
            memset(pcs, 0, sizeof pcs); pcs[0].a = zs[i]; pcs[0].b = zs[i + 1];
            if (Q) { pcs[0].aq = zq[i]; pcs[0].bq = zq[i + 1]; SQ = cqAdd(SQ, pcTSQ(&F, pcs)); } else S = cAdd(S, pcTS(&F, pcs));
        }
        pfClose(&F); free(zs); free(zq);
        return Q ? cqVal(SQ) : cxVal(S);
    }
    /* 원 · 원호 */
    int ci = p->name[0] == 'c'; Node **A = p->args.v;
    CQ cq = Q ? ptQ(A[0], env) : cqD(0, 0); Cx c = Q ? CX(q_tod(cq.r), q_tod(cq.i)) : ptD(A[0], env);
    Q256 rq = Q ? evQ(A[1], env) : q_d(0); double r = Q ? q_tod(rq) : evn(A[1], env);
    if (!(r > 0) || !isfinite(r)) RT(A[1], "%s 의 반지름은 0 보다 큰 수입니다 (받은 값: %g)", ci ? "circle" : "arc", r);
    if (ci) {
        int dir = 1;
        if (p->args.n > 2) { double dv = evn(A[2], env); if (dv != 1 && dv != -1) RT(A[2], "circle 의 셋째 값은 방향 — 1 (반시계 · 기본) 또는 -1 (시계) 입니다 (받은 값: %g)", dv); dir = (int)dv; }
        pfOpen(&F, fe, env, e);
        if (Q) SQ = circTrapQ(&F, cq, rq, q_d(0), dir, NULL); else S = circTrap(&F, c, r, 0, dir, NULL);
        pfClose(&F); return Q ? cqVal(SQ) : cxVal(S);
    }
    Q256 a0 = Q ? evQ(A[2], env) : q_d(0), a1 = Q ? evQ(A[3], env) : q_d(0); double d0 = Q ? q_tod(a0) : evn(A[2], env), d1 = Q ? q_tod(a1) : evn(A[3], env);
    if (!isfinite(d0) || !isfinite(d1)) RT(p, "arc 의 각도는 유한한 수 (도) 입니다");
    if (d0 == d1) return Q ? cqVal(cqD(0, 0)) : cxVal(CX(0, 0));
    Q256 k = q_div(q_pi(), q_d(180));
    pfOpen(&F, fe, env, e);
    if (fabs(d1 - d0) == 360 && (!Q || q_cmp(q_abs(q_sub(a1, a0)), q_d(360)) == 0)) {   /* 한 바퀴 = 닫힌 원 (사다리꼴) */
        int dir = d1 > d0 ? 1 : -1;
        if (Q) SQ = circTrapQ(&F, cq, rq, q_mul(a0, k), dir, NULL); else S = circTrap(&F, c, r, d0 * M_PI / 180, dir, NULL);
    } else {
        int pieces = (int)ceil(fabs(d1 - d0) / 90); if (pieces < 1) pieces = 1; if (pieces > 4000) { pfClose(&F); RT(p, "arc 는 1000 바퀴까지입니다"); }   /* 90° 마다 나눔 (tanh-sinh 가 고르게) */
        for (int i = 0; i < pieces; i++) {
            memset(pcs, 0, sizeof pcs); pcs[0].arc = 1; pcs[0].c = c; pcs[0].r = r;
            pcs[0].t0 = (d0 + (d1 - d0) * i / pieces) * M_PI / 180; pcs[0].t1 = (d0 + (d1 - d0) * (i + 1) / pieces) * M_PI / 180;
            if (Q) {
                pcs[0].cq = cq; pcs[0].rq = rq; Q256 sp = q_sub(a1, a0);
                pcs[0].t0q = q_mul(q_add(a0, q_div(q_mul(sp, q_d(i)), q_d(pieces))), k); pcs[0].t1q = q_mul(q_add(a0, q_div(q_mul(sp, q_d(i + 1)), q_d(pieces))), k);
                SQ = cqAdd(SQ, pcTSQ(&F, pcs));
            } else S = cAdd(S, pcTS(&F, pcs));
        }
    }
    pfClose(&F); return Q ? cqVal(SQ) : cxVal(S);
}
/* avM.residue(f(z), z = p) — p 를 도는 원 위 적분 / 2πi (사다리꼴)
 *   반지름을 ρ0 = 0.1037·max(1, |p|) 에서 4 배씩 1e-5·max(1, |p|) 까지 줄이며 (크기 ∮|f||dz| 가 1e7 배 넘게 커지거나 f 가 넘치면 멈춤)
 *   이웃한 두 반지름의 값이 크기에 견주어 1e-9 (quatro 1e-60) 안이면 같은 무리 — 가장 작은 반지름 쪽 무리 (다른 특이점이 빠진 뒤) 에서
 *   반지름이 가장 큰 값을 돌려줌 (반올림 오차가 가장 작음) · 마지막 무리가 값 하나뿐이면 다른 특이점이 아주 가까이 → 오류 */
static Value residueQuery(Node *e, Env *env) {
    Node *fe = e->args.v[0], *pn = e->args.v[1]; int Q = JB_QMODE; Pf F;
    CQ pq = Q ? ptQ(pn, env) : cqD(0, 0); Cx p = Q ? CX(q_tod(pq.r), q_tod(pq.i)) : ptD(pn, env);
    double rho = 0.1037 * fmax(1, cAbs(p)), sd[13], smin = INFINITY; Cx rd[13]; CQ rq[13]; Q256 sq[13]; int n = 0;
    pfOpen(&F, fe, env, e); F.soft = 1;
    for (int k = 0; k < 13 && rho >= 1e-5 * fmax(1, cAbs(p)); k++, rho /= 4) {   /* 1e-5 아래는 z − p 의 지움으로 자릿수를 잃음 */
        F.bad = 0;
        if (Q) { rq[n] = circTrapQ(&F, pq, q_mul(q_d(0.1037 * fmax(1, cAbs(p))), q_pow(q_d(0.25), q_d(k))), q_d(0), 1, &sq[n]); sd[n] = q_tod(sq[n]); }
        else rd[n] = circTrap(&F, p, rho, 0, 1, &sd[n]);
        if (F.bad) break;
        n++; if (sd[n - 1] < smin) smin = sd[n - 1];
        if (sd[n - 1] > 1e7 * smin) break;
    }
    pfClose(&F);
    char *a = fmt_float(p.r), *b = fmt_float(fabs(p.i)); char m[96]; snprintf(m, sizeof m, "%s %s %si", a, p.i < 0 ? "-" : "+", b); free(a); free(b);
    if (n < 2) RT(e, "residue: z = %s 둘레에서 f 를 계산할 수 없습니다 (원 위에 극이 있거나 f 가 너무 빨리 커짐)", m);
    #define RAGREE(i, j) (Q ? q_cmp(cqAbs(cqSub(rq[i], rq[j])), q_mul(q_pow(q_d(10), q_d(-60)), q_cmp(sq[i], sq[j]) > 0 ? sq[i] : sq[j])) <= 0 : cAbs(cSub(rd[i], rd[j])) <= 1e-9 * fmax(sd[i], sd[j]) + 1e-300)
    int j = n - 1; while (j > 0 && RAGREE(j - 1, j)) j--;
    #undef RAGREE
    if (j == n - 1) RT(e, "residue: z = %s 의 아주 가까이에 다른 특이점이 있어 유수를 가려낼 수 없습니다 (원을 줄여도 값이 바뀜)", m);
    if (Q) { Q256 tp = q_mul(q_d(2), q_pi()); return cqVal(CQv(q_div(rq[j].i, tp), q_neg(q_div(rq[j].r, tp)))); }
    return cxVal(CX(rd[j].i / (2 * M_PI), -rd[j].r / (2 * M_PI)));
}
/* avM.countZeros(f(z), z = 닫힌 경로) — 편각 원리: 경로를 따라 f(z) 가 0 을 몇 번 도는지 (= 안쪽 영점 수 − 극 수 · 겹친 근은 겹친 수만큼)
 *   f' 없이 arg f 의 변화를 더함 (한 걸음에 0.6 라디안 아래가 되도록 반씩 나눔) · 그래서 반복문이 있는 함수도 · 결과는 정수 */
static double windSeg(Pf *F, Pc *P, double ta, double tb, Cx fa, Cx fb, int dep) {
    double tm = (ta + tb) / 2; Cx zm = pcZ(P, tm, 0), fm = pfD(F, zm);
    if (!cxFin(fm) || (fm.r == 0 && fm.i == 0)) pathBad(F, zm.r, zm.i, "에서 f 가 0 이거나 정의되지 않습니다 (경로 위의 영점 · 극 — 경로를 옮깁니다)");
    double d1 = atan2(fm.i * fa.r - fm.r * fa.i, fm.r * fa.r + fm.i * fa.i), d2 = atan2(fb.i * fm.r - fb.r * fm.i, fb.r * fm.r + fb.i * fm.i), df = atan2(fb.i * fa.r - fb.r * fa.i, fb.r * fa.r + fb.i * fa.i);
    if (fabs(d1) < 0.6 && fabs(d2) < 0.6 && fabs(d1 + d2 - df) < 1e-9) return d1 + d2;
    if (dep >= 45) pathBad(F, zm.r, zm.i, "근처에서 f 의 영점이나 극이 경로에 너무 가깝습니다 (경로를 옮깁니다)");
    return windSeg(F, P, ta, tm, fa, fm, dep + 1) + windSeg(F, P, tm, tb, fm, fb, dep + 1);
}
static double windPiece(Pf *F, Pc *P, int n0) {
    double tot = 0; Cx z0 = pcZ(P, 0, 0), f0 = pfD(F, z0);
    if (!cxFin(f0) || (f0.r == 0 && f0.i == 0)) pathBad(F, z0.r, z0.i, "에서 f 가 0 이거나 정의되지 않습니다 (경로 위의 영점 · 극 — 경로를 옮깁니다)");
    for (int k = 1; k <= n0; k++) {
        double t = (double)k / n0; Cx z1 = pcZ(P, t, 0), f1 = pfD(F, z1);
        if (!cxFin(f1) || (f1.r == 0 && f1.i == 0)) pathBad(F, z1.r, z1.i, "에서 f 가 0 이거나 정의되지 않습니다 (경로 위의 영점 · 극 — 경로를 옮깁니다)");
        tot += windSeg(F, P, (double)(k - 1) / n0, t, f0, f1, 0); f0 = f1;
    }
    return tot;
}
static Value countZerosQuery(Node *e, Env *env) {
    Node *fe = e->args.v[0], *p = e->args.v[1]; Pf F; Pc P; double tot = 0;
    int cz = p->k == N_CALL && !p->lib && !strcmp(p->name, "circle"), ar = p->k == N_CALL && !p->lib && !strcmp(p->name, "arc");
    int q0 = JB_QMODE; JB_QMODE = 0;   /* 정수를 세므로 double 로 충분 */
    if (e->args.n == 4) {   /* 아무 닫힌 곡선 z = g(t), t = t0, t1 (g(t0) = g(t1)) */
        double d0 = evn(e->args.v[2], env), d1 = evn(e->args.v[3], env);
        if (!isfinite(d0) || !isfinite(d1) || d0 == d1) { JB_QMODE = q0; RT(e->args.v[2], "곡선의 %s 구간은 서로 다른 유한한 수입니다", e->args.v[2]->argKey); }
        memset(&P, 0, sizeof P); curOpen(&P, p, e->args.v[2]->argKey, env); P.t0 = d0; P.t1 = d1;
        Cx za = curD(&P, d0), zb = curD(&P, d1);
        if (!(cAbs(cSub(za, zb)) <= 1e-9 * fmax(1, fmax(cAbs(za), cAbs(zb))))) { curClose(&P); JB_QMODE = q0; RT(p, "countZeros 의 곡선은 닫힌 경로 — g(%s0) = g(%s1) 이어야 합니다 (처음 %g%+gi · 끝 %g%+gi)", e->args.v[2]->argKey, e->args.v[2]->argKey, za.r, za.i, zb.r, zb.i); }
        pfOpen(&F, fe, env, e); tot = windPiece(&F, &P, 512); pfClose(&F); curClose(&P);
    } else if (cz || ar) {
        Node **A = p->args.v; Cx c = ptD(A[0], env); double r = evn(A[1], env);
        if (!(r > 0) || !isfinite(r)) { JB_QMODE = q0; RT(A[1], "%s 의 반지름은 0 보다 큰 수입니다 (받은 값: %g)", p->name, r); }
        double t0 = 0, t1 = 2 * M_PI;
        if (cz && p->args.n > 2) { double dv = evn(A[2], env); if (dv != 1 && dv != -1) { JB_QMODE = q0; RT(A[2], "circle 의 셋째 값은 방향 — 1 (반시계 · 기본) 또는 -1 (시계) 입니다 (받은 값: %g)", dv); } t1 = 2 * M_PI * dv; }
        if (ar) {
            double d0 = evn(A[2], env), d1 = evn(A[3], env), tw = (d1 - d0) / 360;
            if (!isfinite(tw) || tw == 0 || tw != floor(tw) || fabs(tw) > 1000) { JB_QMODE = q0; RT(p, "countZeros 의 arc 는 닫힌 경로 — 끝각 − 시작각 이 360° 의 배수 (0 이 아님) 여야 합니다 (받은 값: %g° → %g°)", d0, d1); }
            t0 = d0 * M_PI / 180; t1 = d1 * M_PI / 180;
        }
        memset(&P, 0, sizeof P); P.arc = 1; P.c = c; P.r = r; P.t0 = t0; P.t1 = t1;
        pfOpen(&F, fe, env, e); tot = windPiece(&F, &P, (int)fmin(256 * fabs(t1 - t0) / (2 * M_PI), 256000)); pfClose(&F);
    } else {
        int n = 0, cap = 0; Cx *zs = NULL;
        if (p->k == N_MAT) { for (int i = 0; i < p->args.n; i++) { if (n == cap) { cap = cap ? 2 * cap : 16; zs = jb_realloc(zs, sizeof(Cx) * (size_t)cap); } zs[n++] = ptD(p->args.v[i], env); } }
        else {
            Value L = ev(p, env);
            if (L.k != V_LIST) { v_free(&L); JB_QMODE = q0; RT(p, "countZeros 의 경로는 닫힌 경로입니다 — z = circle(중심, 반지름) · z = [처음, …, 처음]"); }
            for (int i = 0; i < L.u.l->n; i++) { if (n == cap) { cap = cap ? 2 * cap : 16; zs = jb_realloc(zs, sizeof(Cx) * (size_t)cap); } zs[n] = cxOf(L.u.l->items[i], p, "꺾은선의 점"); if (!cxFin(zs[n])) { v_free(&L); free(zs); JB_QMODE = q0; RT(p, "꺾은선의 점은 유한한 수입니다"); } n++; }
            v_free(&L);
        }
        if (n < 3 || zs[0].r != zs[n - 1].r || zs[0].i != zs[n - 1].i) { free(zs); JB_QMODE = q0; RT(p, "countZeros 의 꺾은선은 닫힌 경로 — 점이 3 개 이상이고 마지막 점이 처음 점과 같아야 합니다 (z = [1, 1i, -1, -1i, 1])"); }
        pfOpen(&F, fe, env, e);
        for (int i = 0; i + 1 < n; i++) { if (zs[i].r == zs[i + 1].r && zs[i].i == zs[i + 1].i) continue; memset(&P, 0, sizeof P); P.a = zs[i]; P.b = zs[i + 1]; tot += windPiece(&F, &P, 64); }
        pfClose(&F); free(zs);
    }
    JB_QMODE = q0;
    double w = tot / (2 * M_PI), k = round(w);
    if (fabs(w - k) > 0.01) RT(e, "countZeros: 도는 수가 정수가 아닙니다 (%.4f) — 경로가 닫혀 있지 않거나 f 가 해석적이 아닙니다 (conj · abs)", w);
    return v_num(k);
}
/* ───────── 편미분 · 기울기 · 다중 적분 · 합 기호 (0.11.1 · docs/design/multivar.md) ───────── */
/* 겹친 식 (dfc · itg 안의 dfc · itg · 편미분): 안쪽 변수를 X 로 놓고, 바깥의 X 는 자리표 (이름이 \1 인 변수) 로 잠깐 바꿔 둠 → 끝나면 되돌림 */
static _Thread_local Node HOLDN[48]; static char HOLDS[48][2]; static _Thread_local int HOLDK;
static Sym *syHold(void) {
    int k = HOLDK++ % 48; HOLDS[k][0] = 1; memset(&HOLDN[k], 0, sizeof(Node)); HOLDN[k].k = N_ID; HOLDN[k].name = HOLDS[k];
    Sym *s = sy(SY_V); s->n = &HOLDN[k]; s->dyn = -1; return s;
}
static int syHasH(Sym *s, Node *h) { return s && ((s->k == SY_V && s->n == h) || syHasH(s->a, h) || syHasH(s->b, h)); }
static Sym *syRep2(Sym *s, Sym *xr, Node *h) {   /* X → xr · 자리표 h → X (한꺼번에) */
    if (!s) return NULL; if (s->k == SY_X) return xr; if (s->k == SY_V) return s->n == h ? sy(SY_X) : s;
    if (!syHasX(s) && !syHasH(s, h)) return s;
    Sym *t = sy(s->k), *keep = t->nx; *t = *s; t->nx = keep; t->a = syRep2(s->a, xr, h); t->b = syRep2(s->b, xr, h); return t;
}
static Sym *syNest(Node *e, Env *env, SyBind *bd, int nbd, Node *cn, int dyn, int depth) {
    Node *vn = e->symV ? e->args.v[1] : NULL; const char *var = vn ? vn->name : "x"; int top = !cn && dyn < 0;
    Sym *ov = NULL; for (int i = nbd - 1; i >= 0; i--) if (!strcmp(bd[i].nm, var)) { ov = bd[i].s; break; }
    if (!ov) {
        if (!strcmp(var, "x")) { if (top) ov = sy(SY_X); else SYERR(e, "%s 안의 x 는 그 함수의 매개변수 x 여야 식으로 펼칠 수 있습니다", e->name); }
        else { ov = sy(SY_V); ov->n = vn; ov->cn = cn; ov->dyn = dyn; }
    }
    Sym *H = syHold(); SyBind nb[36]; int n = 0, hx = 0;
    if (top) { nb[n].nm = "x"; nb[n++].s = H; }   /* 바깥의 x (매개변수 x 가 있으면 그것이 뒤에 와서 이김) */
    for (int i = nbd > 32 ? nbd - 32 : 0; i < nbd; i++) { nb[n].nm = bd[i].nm; nb[n++].s = syRepX(bd[i].s, H); }
    nb[n].nm = var; nb[n++].s = sy(SY_X); (void)hx;
    Sym *f = sySimp(syOf(e->args.v[0], env, nb, n, cn, dyn, depth + 1)), *F;
    if (SY_FAILED) return syN(NAN);
    if (e->symQ == 1) {
        int oi = e->symV ? 2 : 1, order = e->args.n > oi ? (int)evn(e->args.v[oi], env) : 1; if (order < 1 || order > 10) SYERR(e, "dfc 의 차수는 1 ~ 10 입니다");
        F = f; for (int i = 0; i < order; i++) F = sySimp(syD(F, e));
    } else {
        Env *se = IENV; Node *sa = IAT; IENV = env; IAT = e; F = syIntTop(f); IENV = se; IAT = sa;
        if (!F) SYERR(e, "itg: %s", ITG_NO);
        if (e->symQ == 12) { Sym *as = JB_QMODE ? iNum(limTargetQ(e->args.v[1], env)) : syN(limTarget(e->args.v[1], env)); F = sySimp(iA(F, iNeg(syRepX(F, as)))); }
    }
    return sySimp(syRep2(F, ov, H->n));
}
static Sym *syPart(Node *e, Env *env) { return syNest(e, env, NULL, 0, NULL, -1, 0); }   /* dfc(f, y[, 차수]) */
static Value partVal(Node *e, Env *env) {
    Sym *s = syPart(e, env); int nano = JB_NANOK, hx = syHasX(s), bad; Value v; JB_NANOK = 1;
    if (JB_QMODE) { Q256 q = syEvQ(s, hx ? xNowQ(env, e) : q_d(0), env, e); bad = q.c > 1; v = v_qd(q); }
    else { double r = syEv(s, hx ? xNow(env, e) : 0, env, e); bad = !isfinite(r); v = v_num(r); }
    JB_NANOK = nano; syFreeAll();
    if (bad && !nano) { v_free(&v); RT(e, "%s: 지금 점에서 '%s' (으)로 미분할 수 없습니다 (미분한 식이 정의되지 않음 — 뾰족한 곳 · 정의역 밖)", e->name, e->args.v[1]->name); }
    return v;
}
static Value gradQuery(Node *e, Env *env) {   /* grad(f, x, y, …) → [∂f/∂x, ∂f/∂y, …] */
    Value L = v_list(0);
    for (int i = 1; i < e->args.n; i++) { Node t = *e, *av[2] = {e->args.v[0], e->args.v[i]}; t.symQ = 1; t.symV = 1; t.args.v = av; t.args.n = 2; list_push(L.u.l, partVal(&t, env)); }
    return L;
}
/* ── 다중 적분 itg(f, x = a, b, y = c(x), d(x)[, z = …]) — 바깥 변수부터 · 안쪽 끝에는 바깥 변수를 쓸 수 있음
 *   차원마다: 가우스 · 르장드르 두 차수가 맞으면 끝 (매끈한 함수) → 아니면 tanh-sinh (끝에서 무한대 · 끝없는 구간) → 그래도 안 되면 반씩 나눔 (꺾임 · 점프) */
#define GLMAX 54
static Q256 q10(int e) { return q_pow(q_d(10), q_d(e)); }
typedef struct { int n; double x[GLMAX], w[GLMAX]; Q256 xq[GLMAX], wq[GLMAX]; } GL;
static GL GLT[4]; static int GLOK;
static void glInit(void) {
    if (GLOK) return; static const int N[4] = {12, 24, 36, 54};
    for (int t = 0; t < 4; t++) {
        int n = N[t]; GLT[t].n = n;
        for (int i = 0; i < n / 2; i++) {
            Q256 x = q_d(cos(M_PI * (i + 0.75) / (n + 0.5))), dp = q_d(1), one = q_d(1);
            for (int it = 0; it < 9; it++) {
                Q256 p0 = one, p1 = x; for (int k = 2; k <= n; k++) { Q256 p2 = q_div(q_sub(q_mul(q_mul(q_d(2 * k - 1), x), p1), q_mul(q_d(k - 1), p0)), q_d(k)); p0 = p1; p1 = p2; }
                dp = q_div(q_mul(q_d(n), q_sub(q_mul(x, p1), p0)), q_sub(q_mul(x, x), one)); x = q_sub(x, q_div(p1, dp));
            }
            Q256 w = q_div(q_d(2), q_mul(q_sub(one, q_mul(x, x)), q_mul(dp, dp)));
            GLT[t].xq[i] = q_neg(x); GLT[t].xq[n - 1 - i] = x; GLT[t].wq[i] = GLT[t].wq[n - 1 - i] = w;
        }
        for (int i = 0; i < n; i++) { GLT[t].x[i] = q_tod(GLT[t].xq[i]); GLT[t].w[i] = q_tod(GLT[t].wq[i]); }
    }
    GLOK = 1;
}
typedef struct { Node *e; Env *xe, *env; Slot *s[3]; int nd, nanOld, xk; long cnt; Sym *f, *lo[3], *hi[3]; int done; } Nd;
static void ndClose(Nd *D) { if (D->done) return; D->done = 1; JB_NANOK = D->nanOld; for (int i = 0; i < D->xe->n; i++) { v_free(&D->xe->s[i]->v); free(D->xe->s[i]); } free(D->xe->s); free(D->xe); }
#define NDFAIL(D, ...) do { Node *at_ = (D)->e; ndClose(D); syFreeAll(); RT(at_, __VA_ARGS__); } while (0)
static void ndTick(Nd *D, long lim) { if (++D->cnt > lim) NDFAIL(D, "itg: 다중 적분이 너무 오래 걸립니다 (%ld 만 번 계산해도 수렴하지 않음) — 꺾임 · 점프가 있는 곳에서 구간을 나누거나 안쪽 끝을 영역의 경계로 적습니다%s", lim / 10000, JB_QMODE ? " (setQuatroMode 의 끝없는 구간 · 끝에서 무한대인 다중 적분은 아주 느림)" : ""); }
static double ndI(Nd *D, int k);
static double ndF(Nd *D, int k, double x) {
    v_free(&D->s[k]->v); D->s[k]->v = v_num(x);
    if (k + 1 < D->nd) return ndI(D, k + 1);
    ndTick(D, 40000000); Value r = ev(D->e->args.v[0], D->xe); double y = r.k == V_NUM ? r.u.n : r.k == V_QD ? q_tod(qd_of(r)) : NAN; v_free(&r); return y;
}
static double ndGL(Nd *D, int k, double a, double b, int t, double *ab) {
    GL *G = &GLT[t]; double c = a + (b - a) / 2, h = (b - a) / 2, s = 0, A = 0; for (int i = 0; i < G->n; i++) { double y = G->w[i] * ndF(D, k, c + h * G->x[i]); s += y; A += fabs(y); } *ab = A * fabs(h); return s * h;
}
static double ndBis(Nd *D, int k, double a, double b, double sc, double w0, int d) {
    double A, B, p = ndGL(D, k, a, b, 0, &A), q = ndGL(D, k, a, b, 1, &B);
    if (isnan(p) || isnan(q)) return NAN;
    if (fabs(p - q) <= (k + 1 < D->nd ? 1e-12 : 1e-14) * sc || (b - a) <= 1e-13 * w0 || d > 48) return q;
    double m = a + (b - a) / 2; double l = ndBis(D, k, a, m, sc, w0, d + 1); return l + ndBis(D, k, m, b, sc, w0, d + 1);
}
static double ndTS(Nd *D, int k, double a, double b, int *st) {   /* *st: 0 수렴 · 1 안 됨 · 2 발산 */
    int ty = isinf(a) ? (isinf(b) ? 3 : 2) : isinf(b) ? 1 : 0; double S = 0, A = 0, I = NAN, edge = 0;
    for (int L = 1; L <= 8; L++) {
        double h = ldexp(1, -L);
        for (int dir = 1; dir >= -1; dir -= 2) {
            int small = 0; double last = 0;
            for (int j = (dir < 0 && L == 1) ? 1 : (L == 1 ? 0 : 1); ; j += L == 1 ? 1 : 2) {
                double u = dir * j * h, sh = M_PI / 2 * sinh(u), cu = M_PI / 2 * cosh(u), x, w, dd = 1;
                if (ty == 0) { double q = exp(-2 * fabs(sh)); dd = (b - a) * q / (1 + q); x = u < 0 ? a + dd : b - dd; if (u == 0) x = a + (b - a) / 2; w = 2 * (b - a) * cu * q / ((1 + q) * (1 + q)); if (x == a || x == b || dd < 1e-300) { edge = fmax(edge, last); break; } }
                else if (ty == 3) { x = sinh(sh); w = cosh(sh) * cu; if (!isfinite(x) || !isfinite(w)) { edge = fmax(edge, last); break; } }
                else { double t = exp(sh); w = t * cu; if (!isfinite(w) || t == 0) { edge = fmax(edge, last); break; } x = ty == 1 ? a + t : b - t; if (x == (ty == 1 ? a : b)) { edge = fmax(edge, last); break; } }
                double y = ndF(D, k, x);
                if (isnan(y) || isinf(y)) {   /* 0/0 처럼 한 점만 빠진 곳: 바로 옆의 평균 */
                    double e = 1e-7 * (fabs(x) > 1 ? fabs(x) : ty ? 1 : fmin(1, dd)); double y1 = ndF(D, k, x - e), y2 = ndF(D, k, x + e); y = (y1 + y2) / 2;
                    if (!isfinite(y)) { if (A > 0 && last <= 1e-12 * A * h) break; *st = 3; return NAN; }   /* 끝에 아주 가까운 곳의 넘침은 버림 */
                }
                double v = y * w; S += v; A += fabs(v); last = fabs(v) * h;
                if (fabs(v) <= 1e-18 * A) { if (++small >= 4) break; } else small = 0;
            }
        }
        double In = S * h; if (edge > 1e-9 * A * h) { *st = 2; return In; }
        if (L >= 4 && fabs(In - I) <= (k + 1 < D->nd ? 2e-12 : 3e-14) * A * h) { *st = 0; return In; }
        if (A == 0 && L >= 4) { *st = 0; return 0; }
        I = In;
    }
    *st = 1; return I;
}
static double ndI(Nd *D, int k) {
    double a = limTarget(D->e->args.v[1 + 2 * k], D->xe), b = limTarget(D->e->args.v[2 + 2 * k], D->xe), sg = 1; const char *vn = D->e->args.v[1 + 2 * k]->argKey;
    if (isnan(a) || isnan(b)) NDFAIL(D, "itg: '%s' 의 구간 끝이 정의되지 않습니다 (안쪽 끝의 식이 정의역 밖 — √ 안이 음수 등)", vn);
    if (a == b) return 0; if (a > b) { double t = a; a = b; b = t; sg = -1; }
    if (isfinite(a) && isfinite(b)) { double A, B, q = ndGL(D, k, a, b, 1, &B), p = ndGL(D, k, a, b, 0, &A); if (fabs(p - q) <= (k + 1 < D->nd ? 2e-12 : 1e-13) * B) return sg * q; }   /* 바깥 차원은 안쪽의 오차만큼 느슨하게 */
    int st; double r = ndTS(D, k, a, b, &st);
    if (st == 1 && isfinite(a) && isfinite(b)) { double B; ndGL(D, k, a, b, 1, &B); r = ndBis(D, k, a, b, B, b - a, 0); if (isfinite(r)) st = 0; }
    if (st == 3 || (st == 0 && isnan(r))) NDFAIL(D, "itg: '%s' 구간 안에 식이 정의되지 않는 곳이 있습니다", vn);
    if (st == 2) NDFAIL(D, "itg: '%s' 쪽 적분이 발산하거나 끝에서 너무 천천히 모입니다 (끝이 0 이 아닌 곳에서 무한대면 변수를 옮겨 0 이 되게 합니다)", vn);
    if (st) NDFAIL(D, "itg: '%s' 쪽 적분이 수렴하지 않습니다 (끝없는 구간에서 흔들리거나 너무 천천히 줄어듦)", vn);
    return sg * r;
}
/* 256 비트 (setQuatroMode) — 식을 기호로 펼쳐 계산 */
static Q256 ndXq(Nd *D) { return D->xk >= 0 ? qd_of(D->s[D->xk]->v) : D->xk == -2 ? xNowQ(D->env, D->e) : q_d(0); }
static Q256 ndIQ(Nd *D, int k);
static Q256 ndFQ(Nd *D, int k, Q256 x) {
    v_free(&D->s[k]->v); D->s[k]->v = v_qd(x); if (k + 1 < D->nd) return ndIQ(D, k + 1);
    ndTick(D, 2000000); return syEvQ(D->f, ndXq(D), D->xe, D->e);
}
static Q256 ndGLQ(Nd *D, int k, Q256 a, Q256 b, int t, Q256 *ab) {
    GL *G = &GLT[t]; Q256 h = q_mul(q_sub(b, a), q_d(0.5)), c = q_add(a, h), s = q_d(0), A = q_d(0);
    for (int i = 0; i < G->n; i++) { Q256 y = q_mul(G->wq[i], ndFQ(D, k, q_add(c, q_mul(h, G->xq[i])))); if (y.c > 1) { *ab = q_d(0); return q_nan(); } s = q_add(s, y); A = q_add(A, q_abs(y)); }
    *ab = q_mul(A, h); return q_mul(s, h);
}
/* 마디와 무게는 구간과 상관없음 (유한 = 길이 1 로) → 한 번만 계산해 둠 */
typedef struct { Q256 x, w; char ok; } TsN; static TsN *TSN[3][10][2]; static int TSC[3][10][2];
static TsN *tsNode(int c, int L, int neg, int j) {
    TsN **T = &TSN[c][L][neg]; int *C = &TSC[c][L][neg]; if (j >= *C) { int n = j + 64; *T = realloc(*T, n * sizeof(TsN)); if (!*T) exit(1); memset(*T + *C, 0, (n - *C) * sizeof(TsN)); *C = n; }
    TsN *t = &(*T)[j]; if (t->ok) return t;
    Q256 u = q_d((neg ? -1 : 1) * ldexp(j, -L)), ph = q_div(q_pi(), q_d(2)), one = q_d(1), sh = q_mul(ph, q_sinh(u)), cu = q_mul(ph, q_cosh(u));
    if (c == 0) { Q256 q = q_exp(q_mul(q_d(-2), q_abs(sh))), oq = q_add(one, q); t->x = q_div(q, oq); t->w = q_div(q_mul(q_mul(q_d(2), cu), q), q_mul(oq, oq)); }
    else if (c == 2) { t->x = q_sinh(sh); t->w = q_mul(q_cosh(sh), cu); }
    else { t->x = q_exp(sh); t->w = q_mul(t->x, cu); }
    t->ok = 1; return t;
}
static Q256 ndTSQ(Nd *D, int k, Q256 a, Q256 b, int *st) {
    int ty = a.c == 2 ? (b.c == 2 ? 3 : 2) : b.c == 2 ? 1 : 0; Q256 S = q_d(0), A = q_d(0), I = q_nan(), wd = ty ? q_d(1) : q_sub(b, a); double edge = -1e9;
    Q256 e18 = q10(-74), tol = q10(-40);   /* 간격을 반으로 하면 맞는 자릿수가 두 배 → 차이가 10⁻⁴⁰ 이면 이번 값은 10⁻⁷⁰ 근처 */
    for (int L = 1; L <= 9; L++) {
        Q256 h = q_d(ldexp(1, -L));
        for (int dir = 1; dir >= -1; dir -= 2) {
            int small = 0; Q256 last = q_d(0);
            for (int j = (dir < 0 && L == 1) ? 1 : (L == 1 ? 0 : 1); ; j += L == 1 ? 1 : 2) {
                Q256 x, w; int stop = 0;
                if (ldexp(j, -L) > 11) stop = 1;
                else {
                    TsN *t = tsNode(ty == 0 ? 0 : ty == 3 ? 2 : 1, L, dir < 0, j); x = t->x; w = t->w;
                    if (ty == 0) { Q256 dd = q_mul(wd, x); w = q_mul(wd, w); x = j == 0 ? q_add(a, q_mul(wd, q_d(0.5))) : dir < 0 ? q_add(a, dd) : q_sub(b, dd); if (q_cmp(x, a) == 0 || q_cmp(x, b) == 0) stop = 1; }
                    else if (ty != 3) { x = ty == 1 ? q_add(a, x) : q_sub(b, x); if (q_cmp(x, ty == 1 ? a : b) == 0) stop = 1; }
                }
                if (stop) { if (last.c && A.c) edge = fmax(edge, log10(q_tod(q_div(last, A)) + 1e-300)); break; }
                Q256 y = ndFQ(D, k, x); if (y.c > 1) { if (A.c && q_cmp(last, q_mul(q10(-40), A)) <= 0) break; *st = 3; return q_nan(); }
                Q256 v = q_mul(y, w); S = q_add(S, v); A = q_add(A, q_abs(v)); last = q_abs(v);
                if (q_cmp(last, q_mul(e18, A)) <= 0) { if (++small >= 4) break; } else small = 0;
            }
        }
        Q256 In = q_mul(S, h); if (edge > -30) { *st = 2; return In; }
        if (L >= 5 && I.c <= 1 && q_cmp(q_abs(q_sub(In, I)), q_mul(q_mul(tol, A), h)) <= 0) { *st = 0; return In; }
        I = In;
    }
    *st = 1; return I;
}
static Q256 ndEnd(Nd *D, int i, Sym *s) { return s ? syEvQ(s, ndXq(D), D->xe, D->e) : limTargetQ(D->e->args.v[i], D->xe); }
static Q256 ndIQ(Nd *D, int k) {
    Q256 a = ndEnd(D, 1 + 2 * k, D->lo[k]), b = ndEnd(D, 2 + 2 * k, D->hi[k]); int neg = 0; const char *vn = D->e->args.v[1 + 2 * k]->argKey;
    if (a.c == 3 || b.c == 3) NDFAIL(D, "itg: '%s' 의 구간 끝이 정의되지 않습니다", vn);
    int c = q_cmp(a, b); if (c == 0) return q_d(0); if (c > 0) { Q256 t = a; a = b; b = t; neg = 1; }
    if (a.c <= 1 && b.c <= 1) { Q256 A, B, q = ndGLQ(D, k, a, b, 3, &B), p = ndGLQ(D, k, a, b, 2, &A); if (q.c <= 1 && p.c <= 1 && q_cmp(q_abs(q_sub(p, q)), q_mul(q_pow(q_d(10), q_d(-62)), B)) <= 0) return neg ? q_neg(q) : q; }
    int st; Q256 r = ndTSQ(D, k, a, b, &st);
    if (st) NDFAIL(D, st == 2 ? "itg: '%s' 쪽 적분이 발산하거나 끝에서 너무 천천히 모입니다" : st == 3 ? "itg: '%s' 구간 안에 식이 정의되지 않는 곳이 있습니다" : "itg: '%s' 쪽 적분이 256 비트로 수렴하지 않습니다 (꺾임 · 점프가 있으면 구간을 나눕니다)", vn);
    return neg ? q_neg(r) : r;
}
static Value multiQuery(Node *e, Env *env) {
    glInit(); Nd D; memset(&D, 0, sizeof D); D.e = e; D.env = env; D.nd = (e->args.n - 1) / 2; D.xk = -1; D.xe = env_new(env);
    for (int k = 0; k < D.nd; k++) { const char *nm = jb_in(e->args.v[1 + 2 * k]->argKey); D.s[k] = env_def(D.xe, nm, TY_FLOAT, NULL, v_num(0)); if (!strcmp(nm, "x")) D.xk = k; }
    D.nanOld = JB_NANOK; JB_NANOK = 1;
    if (JB_QMODE) {
        int so = SY_SOFT, fa = SY_FAILED; SY_SOFT = 1; SY_FAILED = 0; D.f = sySimp(syBuild(e->args.v[0], D.xe)); int bad = SY_FAILED;
        for (int i = 0; i < D.nd * 2 && !bad; i++) { Node *n = e->args.v[1 + i]; SY_FAILED = 0; Sym *s = syBuild(n, D.xe); if (SY_FAILED || (s->k == SY_V && !strcmp(s->n->name, "inf")) || (n->k == N_UN && n->a->k == N_ID && !strcmp(n->a->name, "inf"))) s = NULL; if (i & 1) D.hi[i / 2] = s; else D.lo[i / 2] = s; }
        SY_SOFT = so; SY_FAILED = fa;
        if (!bad) { if (D.xk < 0 && syHasX(D.f)) D.xk = -2; Q256 r = ndIQ(&D, 0); ndClose(&D); syFreeAll(); return v_qd(r); }
        int q0 = JB_QMODE; JB_QMODE = 0; double r = ndI(&D, 0); JB_QMODE = q0; ndClose(&D); syFreeAll(); return v_qd(q_d(r));   /* 반복문이 있는 함수: double 로 */
    }
    double r = ndI(&D, 0); ndClose(&D); syFreeAll(); return v_num(r);
}
/* ── 합 sum(f, n = a, b) · 곱 prod(f, n = a, b) — b 에 inf
 *   유한: 차례로 (보정 합) · 끝없는 합은 안에서 언제나 256 비트:
 *   ① 항이 빨리 줄면 그대로 더함 ② 부호가 번갈아 = 체비쇼프 가속 (Cohen–Villegas–Zagier) ③ 부호가 같음 = 반 바인하르던으로 번갈아 꼴로 바꾼 뒤 ②
 *   ④ 그 밖 (복소수 · 불규칙) = 레빈 u 변환 — 두 차수의 값이 맞을 때만 돌려줌 · 항이 0 으로 안 가거나 n 배에 견줘 천천히 줄면 발산 */
/* 계산하는 동안 다른 run 으로 차례를 넘기지 않음 (JB_QMODE · JB_NANOK 이 섞이지 않게 · wasm 은 식 안에서 멈출 수 없음) → 항 · 표본 수에 한도 */
typedef struct { Node *e, *fe; Env *env, *xe; Slot *ns; Sym *f; int ln, qOld, nanOld, open; } Sm;
static void smClose(Sm *S) { if (!S->open) return; S->open = 0; JB_QMODE = S->qOld; JB_NANOK = S->nanOld; for (int i = 0; i < S->xe->n; i++) { v_free(&S->xe->s[i]->v); free(S->xe->s[i]); } free(S->xe->s); free(S->xe); syFreeAll(); }
#define SMFAIL(S, ...) do { Node *at_ = (S)->e; smClose(S); RT(at_, __VA_ARGS__); } while (0)
static Node *nodeFindId(Node *e, const char *nm) {
    if (!e) return NULL; if (e->k == N_ID && e->name && !strcmp(e->name, nm)) return e;
    Node *r = nodeFindId(e->a, nm); if (r) return r; if ((r = nodeFindId(e->b, nm))) return r;
    if (e->k == N_CALL || e->k == N_MAT) for (int i = 0; i < e->args.n; i++) if ((r = nodeFindId(e->args.v[i], nm))) return r;
    return NULL;
}
static CQ smT(Sm *S, Q256 n) {
    if (S->f) { Q256 y = syEvQ(S->f, n, S->env, S->e); return CQv(S->ln ? q_ln1p(y) : y, q_d(0)); }
    v_free(&S->ns->v); S->ns->v = v_qd(n); Value r = ev(S->fe, S->xe); CQ w = CQv(q_nan(), q_d(0));
    if (r.k == V_NUM || r.k == V_QD || r.k == V_BIG || r.k == V_CPX) w = cqOfV(r, S->fe, "합 · 곱의 항");
    v_free(&r); return w;
}
static int cqOk(CQ a) { return a.r.c <= 1 && a.i.c <= 1; }
static void smBad(Sm *S, double n) { char *t = fmt_float(n); char m[64]; snprintf(m, sizeof m, "%s", t); free(t); const char *k = S->e->args.v[1]->argKey; SMFAIL(S, "%s: %s = %s 의 항이 정의되지 않습니다", S->e->name, k, m); }
static CQ cvz(CQ *b, int n) {   /* Σ (−1)^k b_k */
    Q256 d = q_pow(q_add(q_d(3), q_sqrt(q_d(8))), q_d(n)); d = q_mul(q_add(d, q_div(q_d(1), d)), q_d(0.5)); Q256 B = q_d(-1), c = q_neg(d); CQ s = cqD(0, 0);
    for (int k = 0; k < n; k++) { c = q_sub(B, c); s = cqAdd(s, cqSc(b[k], c)); B = q_div(q_mul(B, q_d((double)(k + n) * (k - n))), q_d((k + 0.5) * (k + 1))); }
    return cqSc(s, q_div(q_d(1), d));
}
static int cqNear(CQ a, CQ b, Q256 tol) { return cqOk(a) && cqOk(b) && q_cmp(cqAbs(cqSub(a, b)), tol) <= 0; }
static int levin(CQ *Sn, CQ *t, int n, CQ *out, Q256 *err) {   /* 레빈 u: ω_j = (j + 1) t_j */
    CQ L1 = cqD(NAN, 0), L2 = L1; int have = 0;
    for (int k = 4; k < n; k++) {
        CQ N = cqD(0, 0), M = cqD(0, 0); Q256 C = q_d(1);
        for (int j = 0; j <= k; j++) {
            if (t[j].r.c == 0 && t[j].i.c == 0) return 0;
            Q256 g = q_mul(C, q_pow(q_div(q_d(j + 1), q_d(k + 1)), q_d(k - 1))); if (j & 1) g = q_neg(g);
            CQ iw = cqDiv(CQv(g, q_d(0)), cqSc(t[j], q_d(j + 1))); N = cqAdd(N, cqMul(iw, Sn[j])); M = cqAdd(M, iw); C = q_div(q_mul(C, q_d(k - j)), q_d(j + 1));
        }
        if (M.r.c == 0 && M.i.c == 0) continue;
        CQ L = cqDiv(N, M); if (!cqOk(L)) continue;
        if (cqOk(L1) && cqOk(L2)) { Q256 e = q_add(cqAbs(cqSub(L, L1)), cqAbs(cqSub(L1, L2))); if (!have || q_cmp(e, *err) < 0) { *err = e; *out = L; have = 1; } }
        L2 = L1; L1 = L;
    }
    return have;
}
static CQ smInf(Sm *S, double a) {
    CQ s = cqD(0, 0); Q256 big = q_d(0), tiny = q10(-76); double k = 0; int small = 0, user = S->qOld; Q256 mag[8]; for (int i = 0; i < 8; i++) mag[i] = q_d(0);
    const char *nm = S->e->name, *vn = S->e->args.v[1]->argKey; int fast = 1;
    for (;; k++) {
        CQ t = smT(S, q_d(a + k)); if (!cqOk(t)) smBad(S, a + k);
        s = cqAdd(s, t); Q256 m = cqAbs(t); if (q_cmp(m, big) > 0) big = m;
        if (q_cmp(m, q_mul(tiny, cqAbs(s))) <= 0) { if (++small >= 6 && k >= 12) break; } else small = 0;
        if (k >= 24 && ((long)k & 7) == 0) {
            Q256 mx = q_d(0), now = m; for (int i = 0; i < 8; i++) if (q_cmp(mag[i], mx) > 0) mx = mag[i];
            if (q_cmp(now, q_mul(q_d(0.66), mx)) > 0 && !(k < 4000 && q_cmp(cqAbs(smT(S, q_d(a + 6000))), q_mul(q10(-30), mx)) < 0)) { fast = 0; break; }
            for (int i = 0; i < 8; i++) mag[i] = q_d(0);
        }
        mag[(long)k & 7] = m; if (k > 8000) { fast = 0; break; }
    }
    Q256 as = cqAbs(s);
    if (fast) {
        if (q_cmp(q_mul(big, q10(-71)), q_mul(as, q10(user ? -40 : -15))) > 0 && q_cmp(q_mul(big, q10(-71)), q10(-60)) > 0) SMFAIL(S, "%s: 큰 항들이 서로 지워져 자릿수가 남지 않습니다 (가장 큰 항이 합보다 훨씬 큼) — 식을 바꿔 계산합니다", nm);
        return s;
    }
    double K = a + k;   /* 꼬리 = Σ_{j ≥ 1} f(K + j) */
    Q256 m3 = cqAbs(smT(S, q_d(K + 1000))), m6 = cqAbs(smT(S, q_d(K + 1000000))), m6b = cqAbs(smT(S, q_d(K + 1000001))); if (q_cmp(m6b, m6) > 0) m6 = m6b;
    if (m3.c > 1 || m6.c > 1 || (m6.c && q_cmp(m6, q_mul(m3, q_d(0.95))) > 0)) SMFAIL(S, "%s: 수렴하지 않습니다 (%s 이(가) 커져도 항이 %s 으로 가지 않음)", nm, vn, S->ln ? "1" : "0");
    CQ T[96]; int same = 1, alt = 1, real = 1, sg0 = 0;
    for (int j = 0; j < 96; j++) { T[j] = smT(S, q_d(K + 1 + j)); if (!cqOk(T[j])) smBad(S, K + 1 + j); if (T[j].i.c) real = 0; if (T[j].r.c == 0) same = alt = 0; int g = T[j].r.s ? -1 : 1; if (!j) sg0 = g; else { if (g != sg0) same = 0; if (g != (j & 1 ? -sg0 : sg0)) alt = 0; } }
    CQ tail; Q256 tol = q_mul(qMax(as, cqAbs(T[0])), q10(user ? -50 : -16));
    if (real && alt) { for (int j = 1; j < 96; j += 2) T[j] = cqSc(T[j], q_d(-1)); tail = cvz(T, 95); if (cqNear(tail, cvz(T, 72), tol)) return cqAdd(s, tail); for (int j = 1; j < 96; j += 2) T[j] = cqSc(T[j], q_d(-1)); }
    else if (real && same) {
        CQ b[96]; int ok = 1;
        for (int kk = 0; kk < 95 && ok; kk++) {
            Q256 v = q_d(0), prev = q_d(0), eps = q10(-75); int i = 0;
            for (; i < 3000; i++) { Q256 p = q_pow(q_d(2), q_d(i)), t = q_mul(p, smT(S, q_add(q_d(K), q_mul(p, q_d(kk + 1)))).r); if (t.c > 1) { ok = 0; break; } v = q_add(v, t); Q256 at = q_abs(t);
                if (q_cmp(at, q_mul(eps, q_abs(v))) <= 0) break;
                if (i >= 40 && q_cmp(at, q_mul(prev, q_d(0.985))) > 0) SMFAIL(S, "%s: %s", nm, "발산하거나 너무 천천히 줄어듭니다 (1/n 처럼 줄어드는 항의 합은 끝없이 커집니다)"); prev = at; }
            if (i >= 3000) ok = 0; b[kk] = CQv(v, q_d(0));
        }
        if (ok) { tail = cvz(b, 95); if (cqNear(tail, cvz(b, 72), tol)) return cqAdd(s, tail); }
    }
    CQ P[61], out; Q256 err; P[0] = cqAdd(s, T[0]); for (int j = 1; j < 61; j++) P[j] = cqAdd(P[j - 1], T[j]);
    if (levin(P, T, 61, &out, &err) && q_cmp(err, q_mul(cqAbs(out), q10(user ? -35 : -14))) <= 0) return out;
    SMFAIL(S, "%s: 수렴하는지 확인할 수 없습니다 (너무 천천히 줄거나 항이 불규칙함) — 끝을 유한한 수로 정해 계산합니다", nm); return s;
}
static CQ smProd(Sm *S, double a, Node *vn) {   /* ∏ — 앞 24 개는 곱하고 꼬리는 exp Σ ln(1 + (f − 1)) */
    CQ p = cqD(1, 0); int M = 24;
    for (int k = 0; k < M; k++) { CQ t = smT(S, q_d(a + k)); if (!cqOk(t)) smBad(S, a + k); p = cqMul(p, t); if (cqZero(p)) return p; }
    (void)vn;
    if (S->f) {
        Sym *f0 = S->f, *d = sySimp(syB(SY_ADD, f0, syN(-1))); int pos = 1;
        for (int k = 0; k < 40 && pos; k++) { Q256 y = syEvQ(d, q_d(a + M + k), S->env, S->e); if (y.c > 1 || q_cmp(y, q_d(-1)) <= 0) pos = 0; }
        if (pos) { S->f = d; S->ln = 1; CQ L = smInf(S, a + M); S->ln = 0; S->f = f0; return cqSc(p, q_exp(L.r)); }
    }
    CQ P[61], T[61]; CQ prev = p; for (int j = 0; j < 61; j++) { CQ t = smT(S, q_d(a + M + j)); if (!cqOk(t)) smBad(S, a + M + j); P[j] = cqMul(prev, t); T[j] = cqSub(P[j], prev); prev = P[j]; }
    if (cqNear(P[60], P[50], q_mul(cqAbs(P[60]), q10(-70)))) return P[60];
    CQ far = cqSub(smT(S, q_d(a + 1000000)), cqD(1, 0)); CQ out; Q256 err;
    if (q_cmp(cqAbs(far), q_d(1e-3)) < 0 && levin(P, T, 61, &out, &err) && q_cmp(err, q_mul(cqAbs(out), q10(S->qOld ? -35 : -14))) <= 0) return out;
    SMFAIL(S, "prod: 수렴하지 않거나 확인할 수 없습니다 (항이 1 로 충분히 빨리 가야 함)"); return p;
}
static Value sumQuery(Node *e, Env *env) {
    int isP = e->symQ == 17, cx = e->ty == TY_COMP, inf; const char *vn = e->args.v[1]->argKey;
    double a = limTarget(e->args.v[1], env), b = limTarget(e->args.v[2], env); inf = isinf(b) && b > 0;
    if (!isfinite(a) || a != floor(a) || (!inf && (!isfinite(b) || b != floor(b)))) RT(e, "%s 의 처음 · 끝은 정수입니다 (끝에는 inf 도) — %s(1 / %s ** 2, %s = 1, inf)", e->name, e->name, vn, vn);
    if (!inf && b - a > (JB_QMODE ? 5e6 : 1e8)) RT(e, "%s: 항이 너무 많습니다 (끝에 inf 를 쓰면 가속해서 계산합니다)", e->name);
    Sm S; memset(&S, 0, sizeof S); S.e = e; S.fe = e->args.v[0]; S.env = env; S.xe = env_new(env); S.ns = env_def(S.xe, jb_in(vn), TY_FLOAT, NULL, v_num(0)); S.qOld = JB_QMODE; S.nanOld = JB_NANOK; S.open = 1; JB_NANOK = 1;
    if (!inf && !JB_QMODE) {   /* 유한: double · 노이마이어 보정 합 */
        double s[2] = {isP ? 1 : 0, 0}, c[2] = {0, 0};
        for (double n = a; n <= b; n++) {
            S.ns->v = v_num(n); Value r = ev(S.fe, S.xe); double y[2] = {NAN, 0};
            if (r.k == V_NUM) y[0] = r.u.n; else if (r.k == V_CPX) { y[0] = r.u.cx[0]; y[1] = r.u.cx[1]; } else if (r.k == V_QD) y[0] = q_tod(qd_of(r)); else if (r.k == V_BIG) y[0] = q_tod(qd_of(r)); v_free(&r);
            if (!isfinite(y[0]) || !isfinite(y[1])) smBad(&S, n);
            if (isP) { double t = s[0] * y[0] - s[1] * y[1]; s[1] = s[0] * y[1] + s[1] * y[0]; s[0] = t; }
            else for (int q = 0; q < 1 + cx; q++) { double t = s[q] + y[q]; c[q] += fabs(s[q]) >= fabs(y[q]) ? (s[q] - t) + y[q] : (y[q] - t) + s[q]; s[q] = t; }
        }
        smClose(&S); if (!isfinite(s[0] + c[0]) || !isfinite(s[1] + c[1])) RT(e, "%s: 결과가 너무 큽니다", e->name);
        return cx ? v_cpx(s[0] + c[0], s[1] + c[1]) : v_num(s[0] + c[0]);
    }
    JB_QMODE = 1;
    if (!cx) {   /* 실수 식은 기호로 펼쳐 256 비트로 (n = X · 바깥의 x 는 변수로) */
        SyBind bd[2]; int nb = 0; Node *xn = strcmp(vn, "x") ? nodeFindId(S.fe, "x") : NULL;
        if (xn) { Sym *v = sy(SY_V); v->n = xn; v->dyn = -1; bd[nb].nm = "x"; bd[nb++].s = v; } bd[nb].nm = vn; bd[nb++].s = sy(SY_X);
        int so = SY_SOFT, fa = SY_FAILED; SY_SOFT = 1; SY_FAILED = 0; Sym *f = sySimp(syOf(S.fe, env, bd, nb, NULL, -1, 0)); if (!SY_FAILED) S.f = f; SY_SOFT = so; SY_FAILED = fa;
    }
    CQ r;
    if (!inf) { r = cqD(isP ? 1 : 0, 0); for (double n = a; n <= b; n++) { CQ t = smT(&S, q_d(n)); if (!cqOk(t)) smBad(&S, n); r = isP ? cqMul(r, t) : cqAdd(r, t); } }
    else r = isP ? smProd(&S, a, NULL) : smInf(&S, a);
    int user = S.qOld; smClose(&S);
    if (!cqOk(r)) RT(e, "%s: 결과가 정의되지 않습니다", e->name);
    if (cx) { Q256 n = q_mul(cqAbs(r), q10(-66)); if (q_cmp(q_abs(r.r), n) < 0) r.r = q_d(0); if (q_cmp(q_abs(r.i), n) < 0) r.i = q_d(0); }   /* 반올림 잡음 */
    if (user) return cx ? cqVal(r) : v_qd(r.r);
    return cx ? v_cpx(q_tod(r.r), q_tod(r.i)) : v_num(q_tod(r.r));
}
static Sym *sumSym(Node *e, Env *env, SyBind *bd, int nbd, Node *cn, int dyn, int depth) {   /* dfc · itg · lim 안의 유한한 합 (200 항까지) 은 펼침 */
    Sym *sa = sySimp(syOf(e->args.v[1], env, bd, nbd, cn, dyn, depth + 1)), *sb = NULL; Node *bn = e->args.v[2];
    if (!(bn->k == N_ID && !strcmp(bn->name, "inf"))) sb = sySimp(syOf(bn, env, bd, nbd, cn, dyn, depth + 1));
    if (SY_FAILED) return syN(NAN);
    if (!sb || syHasX(sa) || syHasX(sb)) SYERR(e, "%s: 끝이 정해진 합 · 곱만 식으로 펼칠 수 있습니다 (inf · x 까지는 안 됨)", e->name);
    double a = syEv(sa, 0, env, e), b = syEv(sb, 0, env, e); if (a != floor(a) || b != floor(b) || b - a > 200) SYERR(e, "%s: 200 항까지만 식으로 펼칩니다", e->name);
    SyBind nb[34]; int n = 0; for (int i = nbd > 32 ? nbd - 32 : 0; i < nbd; i++) nb[n++] = bd[i]; nb[n].nm = e->args.v[1]->argKey;
    Sym *r = NULL; for (double k = a; k <= b; k++) { nb[n].s = syN(k); Sym *t = syOf(e->args.v[0], env, nb, n + 1, cn, dyn, depth + 1); r = r ? syB(e->symQ == 17 ? SY_MUL : SY_ADD, r, t) : t; if (!((int)(k - a) & 31)) r = sySimp(r); }
    return r ? r : syN(e->symQ == 17 ? 1 : 0);
}
/* ───────── 최솟값 · 최댓값 · 극점: minimize · maximize · critPoints (변수 하나 · 0.11.1 · docs/design/minimize.md) ─────────
 *   함수값을 견주지 않고 f' (기호 미분) 의 부호가 바뀌는 곳을 끝자리까지 · 마지막은 256 비트로 다듬음 → 가장 가까운 double (setQuatroMode 면 quatro 그대로)
 *   구간: 1024 칸을 훑어 칸마다 (부호 바뀜 · f'' 로 숨은 쌍 · 끊긴 곳 · 정의역의 끝) + 두 끝 → 가장 낮은 곳
 *   시작값: 내리막 쪽으로 걸음을 2 배씩 → 부호가 바뀌는 칸
 *   식으로 펼칠 수 없는 함수 (반복문): 황금 분할 + 다섯 점 기울기로 한 번 더 */
#define MZN 1024
typedef struct { double x, F, lo, hi, w; int kind, how; } MzC;   /* kind -1 최소 · 1 최대 · 0 평평한 변곡점 · how 0 = 끝점 a · 1 = b · 2 = f' 의 근 · 3 = 정의역 끝 · 끊긴 곳 */
typedef struct { Node *e; Env *env; Smp S; Sym *f, *d, *d2; int sg, val, down; double dx; MzC *c; int n, cap; } Mz;
static void mzOpen(Mz *M, Node *e, Env *env, int sg) {
    memset(M, 0, sizeof *M); M->e = e; M->env = env; M->sg = sg; const char *vn = e->args.v[1]->argKey; Node *fe = e->args.v[0];
    SyBind bd[2]; int nb = 0; Node *xn = strcmp(vn, "x") ? nodeFindId(fe, "x") : NULL;
    if (xn) { Sym *v = sy(SY_V); v->n = xn; v->dyn = -1; bd[nb].nm = "x"; bd[nb++].s = v; } bd[nb].nm = vn; bd[nb++].s = sy(SY_X);
    int so = SY_SOFT, fa = SY_FAILED; SY_SOFT = 1; SY_FAILED = 0;
    M->f = sySimp(syOf(fe, env, bd, nb, NULL, -1, 0));
    if (!SY_FAILED) { M->d = sySimp(syD(M->f, e)); if (!SY_FAILED) M->d2 = sySimp(syD(M->d, e)); }
    M->val = SY_FAILED; SY_SOFT = so; SY_FAILED = fa;
    M->S.e = fe; M->S.xe = env_new(env); M->S.xs = env_def(M->S.xe, jb_in(vn), TY_FLOAT, NULL, v_num(0)); M->S.nanOld = JB_NANOK; JB_NANOK = 1;
}
static void mzClose(Mz *M) { smpClose(&M->S); free(M->c); M->c = NULL; syFreeAll(); }
#define MZERR(M, ...) do { Node *at_ = (M)->e; mzClose(M); RT(at_, __VA_ARGS__); } while (0)
static double mzF(Mz *M, double x) { double r = M->val ? fAt(&M->S, x) : syEv(M->f, x, M->env, M->e); return isfinite(r) ? M->sg * r : NAN; }
static double mzD(Mz *M, double x) { return M->sg * syEv(M->d, x, M->env, M->e); }
static double mzD2(Mz *M, double x) { return M->sg * syEv(M->d2, x, M->env, M->e); }
static Q256 mzQ(Mz *M, Sym *s, Q256 x) { Q256 r = syEvQ(s, x, M->env, M->e); return M->sg < 0 ? q_neg(r) : r; }
static int sg0(double v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }   /* NaN 도 0 */
static double mid2(double a, double b) { double m = a + (b - a) / 2; return isfinite(m) ? m : a / 2 + b / 2; }
static void mzAdd(Mz *M, double x, double lo, double hi, double w, int kind, int how) {
    double F = mzF(M, x); if (!isfinite(F)) return;
    if (M->n == M->cap) { M->cap = M->cap ? 2 * M->cap : 16; M->c = jb_realloc(M->c, sizeof(MzC) * (size_t)M->cap); }
    M->c[M->n++] = (MzC){x, F, lo, hi, w, kind, how};
}
static double mzEdge(Mz *M, double in, double out) {   /* in 은 정의됨 · out 은 아님 → 정의된 마지막 점 */
    for (int i = 0; i < 2200; i++) { double m = mid2(in, out); if (m == in || m == out) break; if (isfinite(mzF(M, m))) in = m; else out = m; }
    return in;
}
static int mzBlow(Mz *M, double p, int dir, double span) {   /* p 로 다가갈 때 (p + dir · s · s → 0) 끝없이 커지면 1 · 작아지면 -1 · 아니면 0 — 반씩 다가갈 때의 바뀜이 줄지 않음 */
    double u = 4096 * (nextafter(fabs(p), INFINITY) - fabs(p)), s1 = fmax(span * 1e-3, 1e3 * u), s2 = fmax(span * 1e-6, u);
    if (s1 > span) return 0;
    double q1 = mzF(M, p + dir * s1 / 2) - mzF(M, p + dir * s1), q2 = mzF(M, p + dir * s2 / 2) - mzF(M, p + dir * s2);
    if (sg0(q1) == 0 || sg0(q1) != sg0(q2)) return 0;
    return fabs(q2) >= 0.8 * fabs(q1) ? sg0(q1) : 0;
}
static void mzSide(Mz *M, double p, int dir, double span) {   /* 끊긴 곳 · 정의역 끝의 한쪽 */
    if (mzBlow(M, p, dir, span) < 0) { M->down = 1; M->dx = p; }
    mzAdd(M, p, p, p, span, 9, 3);
}
static void mzCell(Mz *M, double l, double r, int sl, int sr, int dep) {   /* l · r 은 정의됨 · sl · sr = 그 근처의 f' 부호 (0 아님) */
    if (dep > 40 || !(l < r)) return;
    double lo = l, hi = r, w = r - l;
    if (sl != sr) {
        for (int i = 0; i < 2200; i++) {
            double m = mid2(lo, hi); if (m == lo || m == hi) break;
            double D = mzD(M, m); int s = sg0(D);
            if (!isfinite(mzF(M, m))) {   /* 사이에 정의 안 된 곳 */
                double a = mzEdge(M, lo, m), b = mzEdge(M, hi, m); mzSide(M, a, -1, a - l > 0 ? a - l : w); mzSide(M, b, 1, r - b > 0 ? r - b : w); return;
            }
            if (s == 0) { lo = hi = m; break; }
            if (s == sl) lo = m; else hi = m;
        }
        if (lo != hi) {
            int bl = mzBlow(M, lo, -1, lo - l), br = mzBlow(M, hi, 1, r - hi);
            if (bl || br) { if (bl < 0 || br < 0) { M->down = 1; M->dx = lo; } return; }
        }
        double Fl = mzF(M, lo), Fh = mzF(M, hi); int kind = sl < 0 ? -1 : 1;
        mzAdd(M, (kind < 0 ? Fl <= Fh : Fl >= Fh) ? lo : hi, l, r, w, kind, 2); return;
    }
    double Fl = mzF(M, l), Fr = mzF(M, r);
    if (sl * (Fr - Fl) < -1e-13 * fmax(fabs(Fl), fabs(Fr))) {   /* f' 은 내리막인데 값은 올라감 → 사이에서 끊겼거나 숨은 골짜기 */
        for (int i = 0; i < 2200; i++) {
            double m = mid2(lo, hi); if (m == lo || m == hi) break;
            double Fm = mzF(M, m); int s = sg0(mzD(M, m));
            if (!isfinite(Fm)) { double a = mzEdge(M, lo, m), b = mzEdge(M, hi, m); mzSide(M, a, -1, w); mzSide(M, b, 1, w); return; }
            if (s == -sl) { mzCell(M, l, m, sl, s, dep + 1); mzCell(M, m, r, s, sr, dep + 1); return; }
            if (sl * (Fm - Fl) < 0) { hi = m; Fr = Fm; } else { lo = m; Fl = Fm; }
        }
        mzSide(M, lo, -1, fmax(lo - l, w * 1e-3)); mzSide(M, hi, 1, fmax(r - hi, w * 1e-3)); return;
    }
    if (sl * mzD2(M, l) < 0 && sl * mzD2(M, r) > 0) {   /* |f'| 이 칸 안에서 가장 작아졌다 커짐 → 숨은 쌍 · 변곡점 */
        for (int i = 0; i < 2200; i++) { double m = mid2(lo, hi); if (m == lo || m == hi) break; if (sl * mzD2(M, m) <= 0) lo = m; else hi = m; }
        double Da = mzD(M, lo), Db = mzD(M, hi), Dm = fabs(Da) <= fabs(Db) ? Da : Db, x = fabs(Da) <= fabs(Db) ? lo : hi;
        if (fabs(Dm) <= 1e-11 * fmax(fabs(mzD(M, l)), fabs(mzD(M, r)))) mzAdd(M, x, l, r, w, 0, 2);
        else if (sg0(Dm) == -sl) { mzCell(M, l, x, sl, -sl, dep + 1); mzCell(M, x, r, -sl, sr, dep + 1); }
    }
}
static void mzScan(Mz *M, double a, double b) {
    double h = (b - a) / MZN, *X = jb_alloc(sizeof(double) * (MZN + 1)), *F = jb_alloc(sizeof(double) * (MZN + 1)); int *S = jb_alloc(sizeof(int) * (MZN + 1));
    for (int i = 0; i <= MZN; i++) { X[i] = i == MZN ? b : a + (b - a) * i / MZN; F[i] = mzF(M, X[i]); S[i] = isfinite(F[i]) ? sg0(mzD(M, X[i])) : 0; }
    mzAdd(M, a, a, a, h, 9, 0);
    for (int i = 0; i < MZN; i++) {
        double l = X[i], r = X[i + 1]; int sl = S[i], sr = S[i + 1], dl = isfinite(F[i]), dr = isfinite(F[i + 1]);
        if (!(l < r)) continue;
        if (dl != dr) {   /* 정의역의 끝이 칸 안에 */
            double p = dl ? mzEdge(M, l, r) : mzEdge(M, r, l); mzSide(M, p, dl ? -1 : 1, h);
            if (dl) { r = p; sr = 0; } else { l = p; sl = 0; }
        } else if (!dl) continue;
        double e = (r - l) * 1e-7;
        if (!sl) { double t = l + e; if (t > l && t < r) { sl = sg0(mzD(M, t)); if (sl) l = t; } if (!sl) sl = sr; }
        if (!sr) { double t = r - e; if (t > l && t < r) { sr = sg0(mzD(M, t)); if (sr) r = t; } if (!sr) sr = sl; }
        if (sl && sr) mzCell(M, l, r, sl, sr, 0);
        if (dr && dl && i + 1 < MZN && !S[i + 1]) {   /* 훑는 점이 바로 f' = 0 (또는 뾰족한 곳): 양옆 부호로 */
            double m = X[i + 1]; int pl = sg0(mzD(M, m - h * 1e-7)), pr = sg0(mzD(M, m + h * 1e-7));
            if (!pl) pl = S[i]; if (!pr) pr = S[i + 2];
            if (pl && pr && (pl != pr || mzD(M, m) == 0)) mzAdd(M, m, X[i], X[i + 2], h, pl == pr ? 0 : pl < 0 ? -1 : 1, 2);
            else if (pl != pr) mzAdd(M, m, m, m, h, 9, 3);
        }
    }
    mzAdd(M, b, b, b, h, 9, 1); free(X); free(F); free(S);
}
static Q256 mzPol(Mz *M, const MzC *c) {   /* f' = 0 을 256 비트로 — 뉴턴 · 안 되면 (뾰족 · x⁴) 반씩 */
    Q256 x = q_d(c->x), q = x, tol = JB_QMODE ? q_pow(q_d(2), q_d(-228)) : q_d(1e-24); Sym *g = c->kind ? M->d : M->d2; int ok = 0;
    if (c->kind) for (int i = 0; i < 12; i++) {
        Q256 d = mzQ(M, M->d, q), d2 = mzQ(M, M->d2, q); if (!qFin(d) || !qFin(d2)) break; if (qZero(d)) { ok = 1; break; } if (qZero(d2)) break;
        Q256 st = q_div(d, d2); q = q_sub(q, st); if (q_cmp(q_abs(q_sub(q, x)), q_d(1e-4 * c->w)) > 0) break;
        Q256 sc = q_abs(q); if (q_cmp(sc, q_d(1e-3 * c->w)) < 0) sc = q_d(1e-3 * c->w);
        if (q_cmp(q_abs(st), q_mul(sc, tol)) <= 0) { ok = 1; break; }
    }
    if (ok && c->kind) { Q256 d2 = mzQ(M, M->d2, q); if (!qFin(d2) || (qZero(d2) ? 0 : (d2.s ? -1 : 1) != -c->kind)) ok = 0; }
    if (!ok) {
        double w = fmax(4 * (nextafter(fabs(c->x), INFINITY) - fabs(c->x)), c->w * 1e-18); Q256 lo = x, hi = x; int found = 0, s = 0;
        for (; c->x - w >= c->lo && c->x + w <= c->hi; w *= 4) {
            lo = q_sub(x, q_d(w)); hi = q_add(x, q_d(w)); Q256 a = mzQ(M, g, lo), b = mzQ(M, g, hi);
            if (qFin(a) && qFin(b) && !qZero(a) && !qZero(b) && a.s != b.s) { found = 1; s = a.s; break; }
        }
        if (!found) return x;
        q = x;
        for (int i = 0; i < 900; i++) {
            q = q_div(q_add(lo, hi), q_d(2)); if (q_cmp(q, lo) <= 0 || q_cmp(q, hi) >= 0) break;
            Q256 v = mzQ(M, g, q); if (!qFin(v) || qZero(v)) break; if (v.s == s) lo = q; else hi = q;
            Q256 sc = q_abs(q); if (q_cmp(sc, q_d(1e-3 * c->w)) < 0) sc = q_d(1e-3 * c->w);
            if (q_cmp(q_sub(hi, lo), JB_QMODE ? q_mul(sc, q_d(1e-75)) : q_mul(sc, tol)) <= 0) break;
        }
        if (c->kind) { Q256 fl = mzQ(M, M->f, lo), fh = mzQ(M, M->f, hi), fq = mzQ(M, M->f, q); int k = c->kind; if (qFin(fl) && (!qFin(fq) || q_cmp(fl, fq) == k)) { q = lo; fq = fl; } if (qFin(fh) && (!qFin(fq) || q_cmp(fh, fq) == k)) q = hi; }
        /* 뾰족한 곳이 double 로 딱 떨어지면 (|x - 1|) 그 값 */
        if (q_cmp(q_abs(q_sub(q, x)), q_mul(q_abs(x), q_d(1e-17))) < 0 && !qFin(mzQ(M, g, x))) q = x;
    }
    if (q_cmp(q_abs(q), q_d(c->w * 1e-20)) < 0 && c->lo < 0 && c->hi > 0) { double z = mzF(M, 0); if (isfinite(z) && !(c->kind < 0 ? z > c->F : c->kind > 0 ? z < c->F : 0)) q = q_d(0); }   /* 0 이 답일 때 1e-40 같은 찌꺼기 */
    return q;
}
/* 식으로 못 펼치는 함수 */
static Q256 mzGold(Mz *M, double a, double b) {
    int qv = 0; if (JB_QMODE) for (int i = 1; i < 4 && !qv; i++) { Q256 y = smpQ(&M->S, q_add(q_d(a), q_div(q_mul(q_sub(q_d(b), q_d(a)), q_d(i)), q_d(7)))); qv = qFin(y) && q_cmp(y, q_d(q_tod(y))) != 0; }   /* 함수 속이 double (float 변수) 이면 256 비트로 견줘도 소용없음 */
    if (qv) {
        Q256 A = q_d(a), B = q_d(b), g = q_div(q_sub(q_sqrt(q_d(5)), q_d(1)), q_d(2)), C = q_sub(B, q_mul(g, q_sub(B, A))), D = q_add(A, q_mul(g, q_sub(B, A)));
        Q256 fc = smpQ(&M->S, C), fd = smpQ(&M->S, D), tol = q_d((b - a) * 1e-35); if (M->sg < 0) { fc = q_neg(fc); fd = q_neg(fd); }
        for (int i = 0; i < 400 && q_cmp(q_sub(B, A), tol) > 0; i++) {
            if (!qFin(fd) || q_cmp(fc, fd) <= 0) { B = D; D = C; fd = fc; C = q_sub(B, q_mul(g, q_sub(B, A))); fc = smpQ(&M->S, C); if (M->sg < 0) fc = q_neg(fc); }
            else { A = C; C = D; fc = fd; D = q_add(A, q_mul(g, q_sub(B, A))); fd = smpQ(&M->S, D); if (M->sg < 0) fd = q_neg(fd); }
        }
        return q_div(q_add(A, B), q_d(2));
    }
    double g = 0.6180339887498949, a0 = a, b0 = b, c = b - g * (b - a), d = a + g * (b - a), fc = mzF(M, c), fd = mzF(M, d);
    for (int i = 0; i < 200 && b - a > 1e-9 * fmax(fabs(a) + fabs(b), 1e-6 * (b0 - a0)); i++) {
        if (!isfinite(fd) || fc <= fd) { b = d; d = c; fd = fc; c = b - g * (b - a); fc = mzF(M, c); } else { a = c; c = d; fc = fd; d = a + g * (b - a); fd = mzF(M, d); }
    }
    double x = fc <= fd ? c : d, fx = fmin(fc, fd);
    for (int k = 0; k < 3; k++) {   /* 다섯 점으로 기울기 0 */
        double h = 1e-3 * fmax(fabs(x), 0.1 * (b0 - a0)); if (x - 2 * h < a0 || x + 2 * h > b0) h = fmin(x - a0, b0 - x) / 2; if (!(h > 0)) break;
        double p1 = mzF(M, x + h), m1 = mzF(M, x - h), p2 = mzF(M, x + 2 * h), m2 = mzF(M, x - 2 * h), d1 = (8 * (p1 - m1) - (p2 - m2)) / (12 * h), dd = (16 * (p1 + m1) - (p2 + m2) - 30 * fx) / (12 * h * h);
        double xn = x - d1 / dd, fn; if (!(dd > 0) || !isfinite(xn) || fabs(xn - x) > h) break;
        fn = mzF(M, xn); if (!(fn <= fx + 1e-13 * fmax(fmax(fabs(fx), fabs(p1)), fabs(p2)))) break;   /* 함수 속의 반올림 잡음은 봐줌 · 뾰족한 곳이면 훨씬 커서 물리침 */ x = xn; fx = fn;
    }
    return q_d(x);
}
static void mzScanV(Mz *M, double a, double b) {
    double h = (b - a) / MZN, *X = jb_alloc(sizeof(double) * (MZN + 1)), *F = jb_alloc(sizeof(double) * (MZN + 1));
    for (int i = 0; i <= MZN; i++) { X[i] = i == MZN ? b : a + (b - a) * i / MZN; F[i] = mzF(M, X[i]); }
    mzAdd(M, a, a, a, h, 9, 0);
    for (int i = 0; i < MZN; i++) {
        if (isfinite(F[i]) != isfinite(F[i + 1])) { int dl = isfinite(F[i]) != 0; mzSide(M, dl ? mzEdge(M, X[i], X[i + 1]) : mzEdge(M, X[i + 1], X[i]), dl ? -1 : 1, h); }
        if (i && isfinite(F[i - 1]) && isfinite(F[i]) && isfinite(F[i + 1])) {
            for (int k = -1; k <= 1; k += 2) {
                if (!(k * (F[i] - F[i - 1]) > 0 && k * (F[i] - F[i + 1]) >= 0)) continue;
                if (k < 0) mzAdd(M, q_tod(mzGold(M, X[i - 1], X[i + 1])), X[i - 1], X[i + 1], h, -1, 4);
                else if (M->e->symQ == 20) { M->sg = -M->sg; double x = q_tod(mzGold(M, X[i - 1], X[i + 1])); M->sg = -M->sg; mzAdd(M, x, X[i - 1], X[i + 1], h, 1, 4); }
            }
        }
    }
    mzAdd(M, b, b, b, h, 9, 1); free(X); free(F);
}
static void mzFall(Mz *M, double x) { char *t = fmt_float(fabs(x) < 1e-100 ? 0 : x); char m[48]; snprintf(m, sizeof m, "%s", t); free(t); const char *nm = M->e->name; int mx = M->sg < 0;
    MZERR(M, "%s: x = %s 근처에서 값이 끝없이 %s집니다 (1/x 의 0 · ln 의 0 같은 곳) — %s이 없습니다 · 그 점을 뺀 구간을 넣습니다", nm, m, mx ? "커" : "작아", mx ? "최댓값" : "최솟값"); }
static void mzNone(Mz *M, int dir) { const char *nm = M->e->name, *v = M->e->args.v[1]->argKey; int mx = M->sg < 0;
    MZERR(M, "%s: %s 이(가) 끝없이 %s져도 값이 계속 %s — %s이 없거나 끝없는 쪽에 있습니다 · 구간을 넣습니다: %s(식, %s = 0, 10)", nm, v, dir > 0 ? "커" : "작아", mx ? "커집니다" : "작아집니다", mx ? "최댓값" : "최솟값", nm, v); }
static Q256 mzStart(Mz *M, double x0) {   /* 시작값에서 내리막으로 */
    double Fx = mzF(M, x0), x = x0; const char *nm = M->e->name;
    if (!isfinite(Fx)) { char *t = fmt_float(x0); char m[48]; snprintf(m, sizeof m, "%s", t); free(t); MZERR(M, "%s: 시작값 %s 에서 식이 정의되지 않습니다 — 다른 시작값을 넣습니다", nm, m); }
    double sc = fmax(fabs(x0), 1), h = 0.01 * sc; int dir = M->val ? 0 : -sg0(mzD(M, x0));
    if (!M->val && M->d->k == SY_N && M->d->v == 0) MZERR(M, "%s: 값이 어디서나 같습니다 (%s 에 따라 바뀌지 않는 식)", nm, M->e->args.v[1]->argKey);
    if (!dir) {   /* 기울기 0 · 뾰족 · 식이 아님: 양옆을 멀리까지 살핌 */
        for (double s = M->val ? 1e-6 * sc : 1e-9 * sc; s <= h && !dir; s *= 4) {
            double R = mzF(M, x0 + s), L = mzF(M, x0 - s), lv = Fx - 4 * DBL_EPSILON * fabs(Fx);
            if (R < lv && (!(L < lv) || R <= L)) dir = 1; else if (L < lv) dir = -1;
            if (dir) { if (!M->val) { x = x0 + dir * s; Fx = mzF(M, x); } }
        }
        if (!dir && M->val) { Q256 r = mzGold(M, x0 - h, x0 + h); return r; }
        if (!dir) {   /* 이미 최소 */
            int sl = sg0(mzD(M, x0 - h * 1e-3)), sr = sg0(mzD(M, x0 + h * 1e-3));
            if (sl < 0 && sr > 0) { MzC c = {x0, Fx, x0 - h * 1e-3, x0 + h * 1e-3, h * 2e-3, -1, 2}; return mzPol(M, &c); }
            if (!sl && !sr) MZERR(M, "%s: 시작값 근처가 평평해서 어느 쪽이 내리막인지 알 수 없습니다 — 다른 시작값이나 구간을 넣습니다", nm);
            return q_d(x0);
        }
    }
    double prev = x, Fp = Fx, back = x - dir * h;
    for (int i = 0; i < 1100; i++) {
        double nx = prev + dir * h, Fn, w = fabs(nx - prev); h *= 2;
        if (!isfinite(nx)) mzNone(M, dir);
        Fn = mzF(M, nx);
        double l = fmin(prev, nx), r = fmax(prev, nx);
        if (!isfinite(Fn)) {   /* 정의역의 끝 · 넘침 */
            double p = mzEdge(M, prev, nx); if (fabs(p) > 1e100 * sc) mzNone(M, dir);
            if (mzBlow(M, p, -dir, w) < 0) { if (fabs(p) > 1e4 * sc) mzNone(M, dir); mzFall(M, p); }
            nx = p; Fn = mzF(M, p); l = fmin(prev, nx); r = fmax(prev, nx);
            if (M->val) { double t = mid2(prev, p); if (Fn < Fp && !(mzF(M, t) < Fn)) return q_d(p); return mzGold(M, fmin(back, p), fmax(back, p)); }
            int s = sg0(mzD(M, p)); if (!s) s = sg0(mzD(M, p - dir * w * 1e-7));
            if (s != dir && s) return q_d(p);
        }
        if (M->val) {
            if (Fn == Fp && w > 1e3 * sc) mzNone(M, dir);
            if (Fn >= Fp) return mzGold(M, fmin(back, nx), fmax(back, nx));
            back = prev; prev = nx; Fp = Fn; continue;
        }
        int s = sg0(mzD(M, nx));
        if (!s) {   /* 딱 0 이거나 (x⁴ · 뾰족) 아래로 넘쳐 평평 */
            double e = w * 1e-6; if (mzF(M, nx + dir * e) > Fn || sg0(mzD(M, nx + dir * e)) == dir) s = dir;
            else if (mzD(M, nx + dir * e) == 0 && w > 16 * sc) mzNone(M, dir);
            else s = -dir;
            if (s == dir) { nx += dir * e; l = fmin(prev, nx); r = fmax(prev, nx); }
        }
        if (s == dir || Fn > Fp + 1e-13 * fabs(Fp)) {
            M->n = 0; mzCell(M, l, r, dir > 0 ? -1 : s, dir > 0 ? s : 1, 0);
            if (M->down) mzFall(M, M->dx);
            int b = -1; for (int k = 0; k < M->n; k++) if (M->c[k].kind != 0 && M->c[k].kind != 1 && (b < 0 || (dir > 0 ? M->c[k].x < M->c[b].x : M->c[k].x > M->c[b].x))) b = k;   /* 먼저 만나는 것 */
            if (b >= 0) return M->c[b].how == 2 ? mzPol(M, &M->c[b]) : q_d(M->c[b].x);
        }
        back = prev; prev = nx; Fp = Fn;
    }
    mzNone(M, dir); return q_d(0);
}
static Q256 mzEnd(Mz *M, const MzC *c, Env *env) {   /* 후보 → 끝자리까지 */
    if (c->how == 0 || c->how == 1) return evQ(M->e->args.v[1 + (evn(M->e->args.v[1], env) == c->x ? 0 : 1)], env);
    if (c->how == 4) { if (!JB_QMODE) return q_d(c->x); if (c->kind > 0) M->sg = -M->sg; Q256 r = mzGold(M, c->lo, c->hi); if (c->kind > 0) M->sg = -M->sg; return r; }
    if (c->how == 2) return mzPol(M, c);
    return q_d(fabs(c->x) < 1e-300 ? 0 : c->x);
}
static Value minQuery(Node *e, Env *env) {
    int crit = e->symQ == 20, two = e->args.n > 2; double a = evn(e->args.v[1], env), b = two ? evn(e->args.v[2], env) : 0;
    if (!isfinite(a) || !isfinite(b)) RT(e->args.v[1], "%s 의 시작값 · 구간은 유한한 수입니다", e->name);
    if (two && a == b) RT(e->args.v[2], "%s: 구간의 두 끝이 같습니다", e->name);
    Mz M; mzOpen(&M, e, env, e->symQ == 19 ? -1 : 1); Q256 r;
    if (!two) { r = mzStart(&M, a); mzClose(&M); }
    else {
        if (a > b) { double t = a; a = b; b = t; }
        if (crit && !M.val && M.d->k == SY_N && M.d->v == 0) MZERR(&M, "critPoints: 값이 어디서나 같습니다 (%s 에 따라 바뀌지 않는 식)", e->args.v[1]->argKey);
        if (M.val) mzScanV(&M, a, b); else mzScan(&M, a, b);
        if (crit) {
            Value L = v_list(0); double last = -INFINITY;
            for (int i = 1; i < M.n; i++) for (int k = i; k > 0 && M.c[k].x < M.c[k - 1].x; k--) { MzC t = M.c[k]; M.c[k] = M.c[k - 1]; M.c[k - 1] = t; }
            for (int i = 0; i < M.n; i++) {
                if (M.c[i].kind == 9) continue;
                Q256 q = mzEnd(&M, &M.c[i], env); double x = q_tod(q); if (x - last <= 1e-7 * M.c[i].w) continue; last = x;
                Value P = v_list(0); if (x == 0) x = 0;
                if (JB_QMODE) { list_push(P.u.l, v_qd(q)); list_push(P.u.l, v_qd(M.val ? smpQ(&M.S, q) : syEvQ(M.f, q, env, e))); }
                else { list_push(P.u.l, v_num(x)); list_push(P.u.l, v_num(mzF(&M, x))); }
                list_push(P.u.l, v_num(M.c[i].kind)); list_push(L.u.l, P);
            }
            mzClose(&M); return L;
        }
        if (M.down) mzFall(&M, M.dx);
        if (!M.n) MZERR(&M, "%s: 구간 안에서 식이 정의되는 곳을 찾지 못했습니다", e->name);
        int k = 0; for (int i = 1; i < M.n; i++) { double d = M.c[k].F - M.c[i].F, t = 2 * DBL_EPSILON * fabs(M.c[k].F); if (d > t || (d >= -t && M.c[i].how == 2 && M.c[k].how == 3)) k = i; }   /* 같으면 앞 (작은 x) */
        MzC c = M.c[k]; r = mzEnd(&M, &c, env); mzClose(&M);
    }
    if (JB_QMODE) return v_qd(qZero(r) ? q_d(0) : r);
    double x = q_tod(r); return v_num(x == 0 ? 0 : x);
}
Value sym_query(Node *e, Env *env) {
    if (e->symQ >= 18 && e->symQ <= 20) return minQuery(e, env);   /* minimize · maximize · critPoints */
    if (e->symQ == 14) return gradQuery(e, env);
    if (e->symQ == 15) return multiQuery(e, env);
    if (e->symQ == 16 || e->symQ == 17) return sumQuery(e, env);
    if (e->symQ == 1 && e->symV) return partVal(e, env);
    if (e->symQ == 13) return pathQuery(e, env);   /* 복소 경로 적분 */   /* dfc(식, 차수?) · lim(식, x = c, c2?) · solve(식, x = x0[, b]) → float */
    int nano = JB_NANOK; double r;
    if (JB_QMODE) {   /* avM.setQuatroMode — quatro 로 돌려줌 (float 자리에 넣으면 가장 가까운 double) */
        if (e->symQ == 7 || e->symQ == 8) return odeQueryQ(e, env);
        Q256 q;
        if (e->symQ == 3) q = solveAllQ(e, env);
        else if (e->symQ == 9) q = itgAllQ(e, env);
        else if (e->symQ == 10) q = areaAllQ(e, env);
        else if (e->symQ == 12) q = itgLowQ(e, env);
        else if (e->symQ == 11) {
            Q256 x = xNowQ(env, e); Sym *F = itgSymF(e, env); q = syEvQ(F, x, env, e);
            if (!qFin(q) && !nano) { char *t = q_fmt(x, 20); char m[64]; snprintf(m, sizeof m, "%s", t); free(t); syFreeAll(); RT(e, "itg: x = %s 에서 부정적분이 정의되지 않습니다 (F 가 그 점에서 끊김 · 정의역 밖)", m); }
        }
        else if (e->symQ == 5) { tagnSlope(e, env); q = TAGQ; }
        else if (e->symQ == 4 || e->symQ == 6) { Q256 x = xNowQ(env, e); Sym *p = tySym(e, env); q = syEvQ(p, x, env, e); }
        else if (e->name[0] == 'd') {
            int order = e->args.n > 1 ? (int)evn(e->args.v[1], env) : 1;
            if (order < 1 || order > 10) RT(e->args.v[1], "dfc 의 차수는 1 ~ 10 입니다 (받은 값: %d)", order);
            Q256 x = xNowQ(env, e); Sym *s = syDer(e->args.v[0], env, order, e);
            q = syEvQ(s, x, env, e);
            if (!qFin(q) && !nano) { char *t = q_fmt(x, 20); char m[64]; snprintf(m, sizeof m, "%s", t); free(t); syFreeAll(); RT(e, "x = %s 에서 미분할 수 없습니다 (미분한 식이 그 점에서 정의되지 않음 — 뾰족한 곳 · 끊긴 곳 · 정의역 밖)", m); }
        } else q = limAllQ(e, env);
        syFreeAll(); return v_qd(q);
    }
    if (e->symQ == 7 || e->symQ == 8) return odeQuery(e, env);
    if (e->symQ == 9) { r = itgAll(e, env); syFreeAll(); return v_num(r); }
    if (e->symQ == 10) { r = areaAll(e, env); syFreeAll(); return v_num(r); }
    if (e->symQ == 12) { r = itgLow(e, env); syFreeAll(); return v_num(r); }
    if (e->symQ == 11) {
        double x = xNow(env, e); Sym *F = itgSymF(e, env); int nn = JB_NANOK; JB_NANOK = 1; r = syEv(F, x, env, e); JB_NANOK = nn; syFreeAll();
        if (!isfinite(r) && !nano) { char *t = fmt_float(x); char m[64]; snprintf(m, sizeof m, "%s", t); free(t); RT(e, "itg: x = %s 에서 부정적분이 정의되지 않습니다 (F 가 그 점에서 끊김 · 정의역 밖)", m); }
        return v_num(r);
    }
    if (e->symQ == 3) { r = solveAll(e, env); syFreeAll(); return v_num(r); }
    if (e->symQ == 5) { r = tagnSlope(e, env); syFreeAll(); return v_num(r); }
    if (e->symQ == 4 || e->symQ == 6) { double x = xNow(env, e); Sym *p = tySym(e, env); r = syEv(p, x, env, e); syFreeAll(); return v_num(r); }
    if (e->name[0] == 'd') {
        int order = e->args.n > 1 ? (int)evn(e->args.v[1], env) : 1;
        if (order < 1 || order > 10) RT(e->args.v[1], "dfc 의 차수는 1 ~ 10 입니다 (받은 값: %d)", order);
        double x = xNow(env, e);
        Sym *s = syDer(e->args.v[0], env, order, e);
        r = syEv(s, x, env, e); syFreeAll();
        if (!isfinite(r) && !nano) { char *t = fmt_float(x); char m[64]; snprintf(m, sizeof m, "%s", t); free(t); RT(e, "x = %s 에서 미분할 수 없습니다 (미분한 식이 그 점에서 정의되지 않음 — 뾰족한 곳 · 끊긴 곳 · 정의역 밖)", m); }
    } else { r = limAll(e, env, NULL); syFreeAll(); }
    return v_num(r);
}
/* avM.formula(식) → 글자 · avM.coefs(식) → 다항식의 계수 리스트 (높은 차수부터 · 그때의 변수 값으로) — 식 안의 dfc · lim 도 식으로 */
static Sym *syTop(Node *e, Env *env) {
    if (e->k == N_CALL && e->symQ == 1 && e->symV) return syPart(e, env);
    if (e->k == N_CALL && e->symQ == 1) { int order = e->args.n > 1 ? (int)evn(e->args.v[1], env) : 1; if (order < 1 || order > 10) RT(e, "dfc 의 차수는 1 ~ 10 입니다"); return syDer(e->args.v[0], env, order, e); }
    if (e->k == N_CALL && e->symQ == 2) { Sym *f = NULL; limAll(e, env, &f); return f ? f : syN(NAN); }
    if (e->k == N_CALL && e->symQ == 3) return syN(solveAll(e, env));
    if (e->k == N_CALL && e->symQ == 9) return syN(itgAll(e, env));
    if (e->k == N_CALL && e->symQ == 10) return syN(areaAll(e, env));
    if (e->k == N_CALL && e->symQ == 11) return itgSymF(e, env);
    if (e->k == N_CALL && e->symQ == 12) return itgLowSym(e, env);
    if (e->k == N_CALL && e->symQ == 7) { Value v = odeQuery(e, env); return syN(v.u.n); }
    if (e->k == N_CALL && e->symQ == 5) return syN(tagnSlope(e, env));
    if (e->k == N_CALL && (e->symQ == 4 || e->symQ == 6)) return tySym(e, env);
    return sySimp(syBuild(e, env));
}
Value sym_formula(Node *e, Env *env) { Sym *s = syTop(e, env); SB b = {0}; syStr(s, &b, 0); syFreeAll(); return v_strown(b.s ? b.s : jb_strdup("0")); }
Value sym_coefs(Node *e, Env *env) {
    Sym *s = syTop(e, env), *c[65]; int n = syPoly(s, c, 64);
    if (!n) { SB b = {0}; syStr(s, &b, 0); char m[200]; snprintf(m, sizeof m, "%.180s", b.s ? b.s : ""); free(b.s); syFreeAll(); RT(e, "coefs: x 의 다항식이 아닙니다 (%s) — 계수는 다항식 (x 의 0 이상 정수 거듭제곱) 일 때만", m); }
    if (JB_QMODE) {   /* setQuatroMode: 계수도 quatro (테일러 계수 1/5040 이 71자리) */
        Q256 q[65]; for (int i = 0; i < n; i++) q[i] = syEvQ(sySimp(c[i]), q_d(0), env, e);
        while (n > 1 && q[n - 1].c == 0) n--;
        Value L = v_list(0); for (int i = n - 1; i >= 0; i--) list_push(L.u.l, v_qd(q[i]));
        syFreeAll(); return L;
    }
    double v[65]; for (int i = 0; i < n; i++) v[i] = syEv(sySimp(c[i]), 0, env, e);
    while (n > 1 && v[n - 1] == 0) n--;
    Value L = v_list(0); for (int i = n - 1; i >= 0; i--) list_push(L.u.l, v_num(v[i]));
    syFreeAll(); return L;
}

/* ───────── 3. 복소평면 창 (gph.showCompCoord · 0.11.1) ─────────
 *   DisPlayer 를 거치지 않고 SDL 렌더러로 바로 — 오브젝트 · 장면 · 물리 없음
 *   · 눈금선은 창 크기가 바뀔 때만 텍스처 한 장에 그려 두고 (100 픽셀 간격 · 5 칸마다 굵은 선 · 축), 그 뒤에는 복사 한 번
 *   · 점은 사각형 묶음 한 번 (SDL_RenderFillRects)
 *   · 평면이 바뀌지 않으면 (seq 그대로) 그리지 않음 — 가만히 있는 창은 그리는 비용 0
 *   · 창은 주 스레드 (u07_start 의 화면 차례 · GIL 안) 에서만 만들고 그림 · 스크립트는 바라는 상태만 적음
 *   · 화면이 없는 곳 (서버 · CI) 에서는 한 번 알리고 창 없이 계산만 (렌더리스) */
#ifndef JB_WASM
#include <SDL.h>
typedef struct { char *id; int want, failed, dirty; SDL_Window *w; SDL_Renderer *r; SDL_Texture *grid, *dtex; int tw, th; double tz; unsigned long seq, dseq; Uint32 wid; double sum; int n; } View;
static View *VW; static int nVW, capVW;
static void viewWant(const char *id, int on) {
    for (int i = 0; i < nVW; i++) if (!strcmp(VW[i].id, id)) { VW[i].want = on; if (on) VW[i].failed = 0; return; }
    if (!on) return;
    if (nVW == capVW) { capVW = capVW ? capVW * 2 : 4; VW = jb_realloc(VW, sizeof(View) * (size_t)capVW); }
    memset(&VW[nVW], 0, sizeof(View)); VW[nVW].id = jb_strdup(id); VW[nVW].want = 1; nVW++;
}
static void viewClose(View *v) {
    if (v->grid) SDL_DestroyTexture(v->grid);
    if (v->dtex) SDL_DestroyTexture(v->dtex);
    if (v->r) SDL_DestroyRenderer(v->r);
    if (v->w) SDL_DestroyWindow(v->w);
    v->grid = NULL; v->dtex = NULL; v->r = NULL; v->w = NULL; v->wid = 0;
    if (v->n && getenv("JB_AVM_STAT")) fprintf(stderr, "[avM] '%s' 그린 횟수 %d · 한 번 평균 %.3f ms\n", v->id, v->n, v->sum / v->n);
    v->n = 0; v->sum = 0;
}
static void gridLines(SDL_Renderer *r, int W, int H, double g, int over) {   /* 검은 바탕 · 흰 축 · 얇은 선 (g 픽셀 = 간격 하나) · 굵은 선 (5 간격) — 종류마다 사각형 묶음 한 번
                                                                      · 많이 줄이면 (선 사이 20 픽셀 미만) 5 간격씩 묶어 성기게 — 얇은 선 5 개 = 굵은 선 하나가 늘 지킴 */
    if (!over) { SDL_SetRenderDrawColor(r, 0, 0, 0, 255); SDL_RenderClear(r); }
    else SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);   /* 도메인 컬러링 위: 반투명 선 */
    double cx = W / 2.0, cy = H / 2.0, st = g;   /* st = 얇은 선 사이 (픽셀) */
    while (st < 20) st *= 5;
    int thick = 1, cap = 8 + (int)((W + H) / st) + 8, nt = 0, nb = 0, na = 0;
    SDL_Rect *t = malloc(sizeof(SDL_Rect) * (size_t)cap), *b = malloc(sizeof(SDL_Rect) * (size_t)cap), a[2];
    a[na++] = (SDL_Rect){(int)lround(cx) - 1, 0, 3, H}; a[na++] = (SDL_Rect){0, (int)lround(cy) - 1, W, 3};
    if (thick) for (int ax = 0; ax < 2; ax++) {
        double c0 = ax ? cy : cx; int L = ax ? H : W;
        long k0 = (long)floor(-c0 / st) - 1, k1 = (long)ceil((L - c0) / st) + 1;
        for (long k = k0; k <= k1; k++) {
            if (k == 0) continue;
            long kk = k; int p = (int)lround(c0 + k * st); if (p < -2 || p > L + 2) continue;
            int big = kk % 5 == 0;
            if (nt + nb >= cap) break;
            SDL_Rect R = ax ? (big ? (SDL_Rect){0, p - 1, W, 3} : (SDL_Rect){0, p, W, 1}) : (big ? (SDL_Rect){p - 1, 0, 3, H} : (SDL_Rect){p, 0, 1, H});
            if (big) b[nb++] = R; else t[nt++] = R;
        }
    }
    if (over) { SDL_SetRenderDrawColor(r, 0, 0, 0, 70); SDL_RenderFillRects(r, t, nt); SDL_SetRenderDrawColor(r, 0, 0, 0, 150); SDL_RenderFillRects(r, b, nb); }
    else { SDL_SetRenderDrawColor(r, 48, 52, 60, 255); SDL_RenderFillRects(r, t, nt); SDL_SetRenderDrawColor(r, 110, 116, 128, 255); SDL_RenderFillRects(r, b, nb); }
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255); SDL_RenderFillRects(r, a, na);
    if (over) SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    free(t); free(b);
}
static void viewDraw(View *v, Plane *q) {
    static int noCache = -1; if (noCache < 0) noCache = getenv("JB_AVM_NOCACHE") != NULL;
    Uint64 t0 = SDL_GetPerformanceCounter();
    int W, H; SDL_GetRendererOutputSize(v->r, &W, &H);
    double zm = q->zoom > 0 ? q->zoom : 1, g = 100 * zm;
    if (!noCache && (!v->grid || v->tw != W || v->th != H || v->tz != zm)) {   /* 눈금 텍스처: 처음 · 창 크기나 배율이 바뀔 때만 */
        if (v->grid) SDL_DestroyTexture(v->grid);
        v->grid = SDL_CreateTexture(v->r, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, W, H);
        if (v->grid && !SDL_SetRenderTarget(v->r, v->grid)) { gridLines(v->r, W, H, g, 0); SDL_SetRenderTarget(v->r, NULL); v->tw = W; v->th = H; v->tz = zm; }
        else { if (v->grid) SDL_DestroyTexture(v->grid); v->grid = NULL; noCache = 1; }
    }
    double s = g / (q->step > 0 ? q->step : 1), si = g / (q->stepI > 0 ? q->stepI : (q->step > 0 ? q->step : 1)), cx = W / 2.0, cy = H / 2.0; int n = 0;
    if (q->dom.px) {   /* 도메인 컬러링: 검은 바탕 → 색 그림 (계산한 배율에서 지금 배율로 늘이거나 줄임) → 반투명 눈금 · 흰 축 */
        SDL_SetRenderDrawColor(v->r, 0, 0, 0, 255); SDL_RenderClear(v->r);
        if (!v->dtex || v->dseq != q->dom.seq) {
            if (v->dtex) SDL_DestroyTexture(v->dtex);
            v->dtex = SDL_CreateTexture(v->r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, q->dom.w, q->dom.h);
            if (v->dtex) {
                Uint32 *buf = malloc(sizeof(Uint32) * (size_t)q->dom.w * (size_t)q->dom.h);
                for (size_t k = 0; k < (size_t)q->dom.w * (size_t)q->dom.h; k++) buf[k] = 0xff000000u | q->dom.px[k];
                SDL_UpdateTexture(v->dtex, NULL, buf, q->dom.w * 4); free(buf);
                SDL_SetTextureScaleMode(v->dtex, SDL_ScaleModeLinear);
            }
            v->dseq = q->dom.seq;
        }
        double kx = s / q->dom.sx, ky = si / q->dom.si;
        SDL_Rect d = {(int)lround(cx - DOMW / 2.0 * kx), (int)lround(cy - DOMH / 2.0 * ky), (int)lround(DOMW * kx), (int)lround(DOMH * ky)};
        if (v->dtex) SDL_RenderCopy(v->r, v->dtex, NULL, &d);
        gridLines(v->r, W, H, g, 1);
    }
    else if (v->grid && !noCache) SDL_RenderCopy(v->r, v->grid, NULL, NULL); else gridLines(v->r, W, H, g, 0);
    for (int gi = 0; gi < q->ng; gi++) {   /* 함수 그래프: 이웃 점마다 폭 2 픽셀 띠 · 그래프 하나를 한 번에 */
        Graph *G = &q->g[gi]; if (G->n < 2) continue;
        SDL_Vertex *vx = malloc(sizeof(SDL_Vertex) * 4 * (size_t)G->n); int *ix = malloc(sizeof(int) * 6 * (size_t)G->n), nvx = 0, nix = 0;
        SDL_Color col = {(Uint8)(G->rgb >> 16), (Uint8)(G->rgb >> 8), (Uint8)G->rgb, 255};
        for (int k = 0; k + 1 < G->n; k++) {
            double ax = G->xy[2 * k], ay = G->xy[2 * k + 1], bx = G->xy[2 * k + 2], by = G->xy[2 * k + 3];
            if (isnan(ax) || isnan(bx) || isnan(ay) || isnan(by)) continue;
            double x0 = cx + ax * s, y0 = cy - ay * si, x1 = cx + bx * s, y1 = cy - by * si;
            if (fmax(y0, y1) < -10 || fmin(y0, y1) > H + 10 || fmax(x0, x1) < -10 || fmin(x0, x1) > W + 10) continue;
            y0 = fmin(fmax(y0, -1e5), 1e5); y1 = fmin(fmax(y1, -1e5), 1e5);
            double dx = x1 - x0, dy = y1 - y0, L = hypot(dx, dy); if (!(L > 1e-9)) continue;
            double nx = -dy / L, ny = dx / L;
            float P[4][2] = {{x0 + nx, y0 + ny}, {x0 - nx, y0 - ny}, {x1 - nx, y1 - ny}, {x1 + nx, y1 + ny}};
            for (int m = 0; m < 4; m++) vx[nvx + m] = (SDL_Vertex){{P[m][0], P[m][1]}, col, {0, 0}};
            int T[6] = {0, 1, 2, 0, 2, 3}; for (int m = 0; m < 6; m++) ix[nix++] = nvx + T[m];
            nvx += 4;
        }
        if (nix) SDL_RenderGeometry(v->r, NULL, vx, nvx, ix, nix);
        free(vx); free(ix);
    }
    for (int pi = 0; pi < q->nph; pi++) {   /* 경로 (setPath): 폭 2.5 픽셀 띠 + 길이를 따라 화살표 (방향) · 닫힌 경로 4 개 · 열린 경로 2 개 + 끝 */
        PathG *P = &q->ph[pi]; int rgb = P->rgb >= 0 ? P->rgb : 0xffe066;
        SDL_Color col = {(Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, 255};
        int nA = P->closed ? 4 : 3, cap = 4 * P->n + 3 * nA;
        SDL_Vertex *vx = malloc(sizeof(SDL_Vertex) * (size_t)cap); int *ix = malloc(sizeof(int) * (size_t)(6 * P->n + 3 * nA)), nvx = 0, nix = 0;
        double *cl = malloc(sizeof(double) * (size_t)P->n); cl[0] = 0;
        for (int k = 0; k + 1 < P->n; k++) {
            double x0 = cx + P->z[k].r * s, y0 = cy - P->z[k].i * si, x1 = cx + P->z[k + 1].r * s, y1 = cy - P->z[k + 1].i * si, dx = x1 - x0, dy = y1 - y0, L = hypot(dx, dy);
            cl[k + 1] = cl[k] + (isfinite(L) ? L : 0);
            if (!(L > 1e-9) || !isfinite(L) || fmax(x0, x1) < -10 || fmin(x0, x1) > W + 10 || fmax(y0, y1) < -10 || fmin(y0, y1) > H + 10) continue;
            double nx = -dy / L * 1.25, ny = dx / L * 1.25;
            float Q4[4][2] = {{x0 + nx, y0 + ny}, {x0 - nx, y0 - ny}, {x1 - nx, y1 - ny}, {x1 + nx, y1 + ny}};
            for (int m = 0; m < 4; m++) vx[nvx + m] = (SDL_Vertex){{Q4[m][0], Q4[m][1]}, col, {0, 0}};
            int T[6] = {0, 1, 2, 0, 2, 3}; for (int m = 0; m < 6; m++) ix[nix++] = nvx + T[m];
            nvx += 4;
        }
        double tot = cl[P->n - 1];
        for (int a = 0; a < nA && tot > 20; a++) {   /* 화살표 머리: 길이의 (a + 0.5)/4 (닫힘) · 1/4 · 3/4 · 끝 (열림) */
            double want = P->closed ? tot * (a + 0.5) / nA : a == 2 ? tot : tot * (a ? 0.75 : 0.25);
            int k = 0; while (k + 2 < P->n && cl[k + 1] < want) k++;
            double x0 = cx + P->z[k].r * s, y0 = cy - P->z[k].i * si, x1 = cx + P->z[k + 1].r * s, y1 = cy - P->z[k + 1].i * si, L = hypot(x1 - x0, y1 - y0);
            if (!(L > 1e-9) || !isfinite(L)) continue;
            double u = fmin(1, fmax(0, (want - cl[k]) / L)), ux = (x1 - x0) / L, uy = (y1 - y0) / L, tx = x0 + (x1 - x0) * u, ty = y0 + (y1 - y0) * u, hl = 13, hw = 6;
            if (a == 2 && !P->closed) { tx = x1; ty = y1; }
            float H3[3][2] = {{tx + ux * hl * 0.5, ty + uy * hl * 0.5}, {tx - ux * hl * 0.5 - uy * hw, ty - uy * hl * 0.5 + ux * hw}, {tx - ux * hl * 0.5 + uy * hw, ty - uy * hl * 0.5 - ux * hw}};
            if (a == 2 && !P->closed) for (int m = 0; m < 3; m++) { H3[m][0] -= ux * hl * 0.5; H3[m][1] -= uy * hl * 0.5; }
            for (int m = 0; m < 3; m++) { vx[nvx + m] = (SDL_Vertex){{H3[m][0], H3[m][1]}, col, {0, 0}}; ix[nix++] = nvx + m; }
            nvx += 3;
        }
        if (nix) SDL_RenderGeometry(v->r, NULL, vx, nvx, ix, nix);
        free(vx); free(ix); free(cl);
    }
    if (q->nv) {   /* 벡터: 몸통 (사각형 = 삼각형 2) + 머리 (삼각형 1) · 모든 벡터를 정점 하나의 묶음으로 한 번에 */
        SDL_Vertex *vx = malloc(sizeof(SDL_Vertex) * 7 * (size_t)q->nv); int *ix = malloc(sizeof(int) * 9 * (size_t)q->nv), nvx = 0, nix = 0;
        for (int i = 0; i < q->nv; i++) {
            Vec *e = &q->v[i];
            double x0 = cx + e->a.r * s, y0 = cy - e->a.i * si, x1 = cx + e->b.r * s, y1 = cy - e->b.i * si, dx = x1 - x0, dy = y1 - y0, L = hypot(dx, dy);
            if (!(L > 0.5) || !isfinite(L) || L > 1e7) continue;
            if (fmax(x0, x1) < -20 || fmin(x0, x1) > W + 20 || fmax(y0, y1) < -20 || fmin(y0, y1) > H + 20) continue;
            double ux = dx / L, uy = dy / L, hl = fmin(14, L * 0.6), hw = hl * 0.45, bw = 1.5, bx = x1 - ux * hl, by = y1 - uy * hl;
            int rgb = e->rgb >= 0 ? e->rgb : 0xffc83c;
            SDL_Color col = {(Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, 255};
            float P[7][2] = {{x0 - uy * bw, y0 + ux * bw}, {x0 + uy * bw, y0 - ux * bw}, {bx + uy * bw, by - ux * bw}, {bx - uy * bw, by + ux * bw},
                             {bx - uy * hw, by + ux * hw}, {bx + uy * hw, by - ux * hw}, {x1, y1}};
            for (int k = 0; k < 7; k++) vx[nvx + k] = (SDL_Vertex){{P[k][0], P[k][1]}, col, {0, 0}};
            int T[9] = {0, 1, 2, 0, 2, 3, 4, 5, 6}; for (int k = 0; k < 9; k++) ix[nix++] = nvx + T[k];
            nvx += 7;
        }
        if (nix) SDL_RenderGeometry(v->r, NULL, vx, nvx, ix, nix);
        free(vx); free(ix);
    }
    SDL_Rect *pr = malloc(sizeof(SDL_Rect) * (size_t)(q->np ? q->np : 1));
    for (int i = 0; i < q->np; i++) {
        double x = cx + q->p[i].z.r * s, y = cy - q->p[i].z.i * si;
        if (x < -4 || y < -4 || x > W + 4 || y > H + 4 || !isfinite(x) || !isfinite(y)) continue;
        pr[n++] = (SDL_Rect){(int)lround(x) - 3, (int)lround(y) - 3, 7, 7};
    }
    SDL_SetRenderDrawColor(v->r, 255, 70, 90, 255); SDL_RenderFillRects(v->r, pr, n); free(pr);
    const char *shot = getenv("JB_AVM_SHOT");
    if (shot && *shot) {   /* 시험용: 그린 그림을 BMP 로 (내보내기 전에 읽음) */
        SDL_Surface *sf = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
        if (sf && !SDL_RenderReadPixels(v->r, NULL, SDL_PIXELFORMAT_ARGB8888, sf->pixels, sf->pitch)) SDL_SaveBMP(sf, shot);
        if (sf) SDL_FreeSurface(sf);
    }
    SDL_RenderPresent(v->r);
    v->sum += (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency(); v->n++;
}
int avm_event(void *ev) {   /* advMath 창의 이벤트면 1 (DisPlayer 입력으로 넘기지 않음) */
    SDL_Event *e = ev; Uint32 id = 0;
    switch (e->type) {
    case SDL_WINDOWEVENT: id = e->window.windowID; break;
    case SDL_MOUSEMOTION: id = e->motion.windowID; break;
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: id = e->button.windowID; break;
    case SDL_MOUSEWHEEL: id = e->wheel.windowID; break;
    case SDL_KEYDOWN: case SDL_KEYUP: id = e->key.windowID; break;
    default: return 0;
    }
    for (int i = 0; i < nVW; i++) if (VW[i].w && VW[i].wid == id) {
        if (e->type == SDL_WINDOWEVENT) {
            if (e->window.event == SDL_WINDOWEVENT_CLOSE) VW[i].want = 0;
            else if (e->window.event == SDL_WINDOWEVENT_EXPOSED || e->window.event == SDL_WINDOWEVENT_SIZE_CHANGED) VW[i].dirty = 1;
        }
        return 1;
    }
    return 0;
}
void avm_frame(void) {   /* 주 스레드 · GIL 안 · 화면 차례마다 */
    if (!nVW) return;
    int rdOpen = rd_is_open();
    for (int i = 0; i < nVW; i++) {
        View *v = &VW[i]; Plane *q = planeFind(v->id);
        if (!q) v->want = 0;
        if (!v->want) { if (v->w) viewClose(v); continue; }
        if (!v->w && !v->failed) {
            if (!SDL_WasInit(SDL_INIT_VIDEO) && SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
                v->failed = 1; fprintf(stderr, "⚠ 복소평면 '%s' 창을 열지 않습니다 — 화면이 없음 (%s) · 계산은 그대로 (렌더리스)\n", v->id, SDL_GetError()); continue;
            }
            {   /* 실제 화면이 없어 SDL 이 보이지 않는 드라이버로 넘어간 경우 (서버 · 컨테이너) — 일부러 고른 것 (SDL_VIDEODRIVER) 이 아니면 창 없이 */
                const char *dv = SDL_GetCurrentVideoDriver(), *want = getenv("SDL_VIDEODRIVER");
                if (dv && (!strcmp(dv, "offscreen") || !strcmp(dv, "dummy")) && !(want && *want)) {
                    v->failed = 1; fprintf(stderr, "⚠ 복소평면 '%s' 창을 열지 않습니다 — 화면이 없음 (SDL 드라이버 %s) · 계산은 그대로 (렌더리스)\n", v->id, dv); continue;
                }
            }
            char title[96]; snprintf(title, sizeof title, "advMath · %s", v->id);
            v->w = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 800, 600, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
            if (v->w) { v->r = SDL_CreateRenderer(v->w, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE); if (!v->r) v->r = SDL_CreateRenderer(v->w, -1, SDL_RENDERER_SOFTWARE); }
            if (!v->w || !v->r) { v->failed = 1; fprintf(stderr, "⚠ 복소평면 '%s' 창을 열지 못했습니다 (%s) · 계산은 그대로 (렌더리스)\n", v->id, SDL_GetError()); viewClose(v); continue; }
            v->wid = SDL_GetWindowID(v->w); v->dirty = 1;
            if (getenv("JB_AVM_STAT")) fprintf(stderr, "[avM] '%s' 창 · 비디오 드라이버 %s\n", v->id, SDL_GetCurrentVideoDriver());
        }
        if (v->w && (v->dirty || v->seq != q->seq)) { viewDraw(v, q); v->seq = q->seq; v->dirty = 0; }
    }
    if (!rdOpen) {   /* DisPlayer 창이 없으면 이벤트를 여기서 (있으면 rd_poll 이 avm_event 로 넘김) */
        SDL_Event e;
        while (SDL_PollEvent(&e)) { if (e.type == SDL_QUIT) { for (int i = 0; i < nVW; i++) VW[i].want = 0; continue; } avm_event(&e); }
    }
}
int avm_open(void) { for (int i = 0; i < nVW; i++) if (VW[i].w || (VW[i].want && !VW[i].failed)) return 1; return 0; }
#else
static void viewWant(const char *id, int on) {   /* 웹: 다른 창을 열 수 없음 — 한 번 알리고 계산만 */
    static int told; if (on && !told) { told = 1; fprintf(stderr, "⚠ 웹에서는 복소평면 '%s' 창을 열지 않습니다 · 계산은 그대로 (렌더리스)\n", id); }
}
int avm_event(void *ev) { (void)ev; return 0; }
void avm_frame(void) {}
int avm_open(void) { return 0; }
#endif
