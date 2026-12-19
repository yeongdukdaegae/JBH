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
#include "rt.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
typedef struct {   /* 복소평면 하나 (아이디로 부름) */
    char *id; int np, cap; Pt *p;
    double step; unsigned long seq;   /* 눈금 간격 (100 픽셀 = step · 0 = 1) · 바뀔 때마다 seq++ (창이 다시 그릴지 봄) */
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
static void planeClear(Plane *q) { for (int i = 0; i < q->np; i++) free(q->p[i].name); free(q->p); free(q->f); free(q->cnt); char *id = q->id; unsigned long sq = q->seq; memset(q, 0, sizeof *q); q->id = id; q->seq = sq + 1; }
static void viewWant(const char *id, int on);
static int ptIx(const char *nm) { for (int i = 0; i < PL.np; i++) if (!strcmp(PL.p[i].name, nm)) return i; return -1; }
static Pt *ptOf(const char *nm, Node *at) { int i = ptIx(nm); if (i < 0) RT(at, "복소평면 '%s' 에 점 '%s' 이(가) 없습니다 (avM.setPoint(\"%s\", \"%s\", 1 + 2i); 로 놓음)", PL.id, nm, PL.id, nm); return &PL.p[i]; }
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
    planeOf(c->args.v[0], env, c->args.v[0]);
    Node **A = c->args.v + 1;
    PL.seq++;   /* 평면이 바뀜 → 열린 창은 다음 프레임에 한 번 다시 그림 */
    if (!strcmp(n, "setGrid")) {   /* 눈금: 100 픽셀 = 간격 하나 · 5 간격마다 굵은 선 */
        double g = evn(A[0], env);
        if (!(g > 0) || !isfinite(g)) RT(A[0], "눈금 간격은 0 보다 큰 수입니다 (받은 값: %g) — 100 픽셀이 간격 하나", g);
        PL.step = g; return 1;
    }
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
Value avm_query(Node *e, Env *env) {
    const char *n = e->name;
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

/* ───────── 3. 복소평면 창 (avM.showCompCoord · 0.11.1) ─────────
 *   DisPlayer 를 거치지 않고 SDL 렌더러로 바로 — 오브젝트 · 장면 · 물리 없음
 *   · 눈금선은 창 크기가 바뀔 때만 텍스처 한 장에 그려 두고 (100 픽셀 간격 · 5 칸마다 굵은 선 · 축), 그 뒤에는 복사 한 번
 *   · 점은 사각형 묶음 한 번 (SDL_RenderFillRects)
 *   · 평면이 바뀌지 않으면 (seq 그대로) 그리지 않음 — 가만히 있는 창은 그리는 비용 0
 *   · 창은 주 스레드 (u07_start 의 화면 차례 · GIL 안) 에서만 만들고 그림 · 스크립트는 바라는 상태만 적음
 *   · 화면이 없는 곳 (서버 · CI) 에서는 한 번 알리고 창 없이 계산만 (렌더리스) */
#ifndef JB_WASM
#include <SDL.h>
typedef struct { char *id; int want, failed, dirty; SDL_Window *w; SDL_Renderer *r; SDL_Texture *grid; int tw, th; unsigned long seq; Uint32 wid; double sum; int n; } View;
static View *VW; static int nVW, capVW;
static void viewWant(const char *id, int on) {
    for (int i = 0; i < nVW; i++) if (!strcmp(VW[i].id, id)) { VW[i].want = on; if (on) VW[i].failed = 0; return; }
    if (!on) return;
    if (nVW == capVW) { capVW = capVW ? capVW * 2 : 4; VW = jb_realloc(VW, sizeof(View) * (size_t)capVW); }
    memset(&VW[nVW], 0, sizeof(View)); VW[nVW].id = jb_strdup(id); VW[nVW].want = 1; nVW++;
}
static void viewClose(View *v) {
    if (v->grid) SDL_DestroyTexture(v->grid);
    if (v->r) SDL_DestroyRenderer(v->r);
    if (v->w) SDL_DestroyWindow(v->w);
    v->grid = NULL; v->r = NULL; v->w = NULL; v->wid = 0;
    if (v->n && getenv("JB_AVM_STAT")) fprintf(stderr, "[avM] '%s' 그린 횟수 %d · 한 번 평균 %.3f ms\n", v->id, v->n, v->sum / v->n);
    v->n = 0; v->sum = 0;
}
static void gridLines(SDL_Renderer *r, int W, int H) {   /* 흰 바탕 · 얇은 선 (100 px) · 굵은 선 (500 px) · 축 — 종류마다 사각형 묶음 한 번 */
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255); SDL_RenderClear(r);
    int cx = W / 2, cy = H / 2, cap = (W + H) / 100 + 8, nt = 0, nb = 0, na = 0;
    SDL_Rect *t = malloc(sizeof(SDL_Rect) * (size_t)cap), *b = malloc(sizeof(SDL_Rect) * (size_t)cap), a[2];
    for (int k = -(cx / 100) - 1; cx + 100 * k <= W; k++) { int x = cx + 100 * k; if (x < -2) continue;
        if (k == 0) a[na++] = (SDL_Rect){x - 1, 0, 3, H}; else if (k % 5 == 0) b[nb++] = (SDL_Rect){x - 1, 0, 3, H}; else t[nt++] = (SDL_Rect){x, 0, 1, H}; }
    for (int k = -(cy / 100) - 1; cy + 100 * k <= H; k++) { int y = cy + 100 * k; if (y < -2) continue;
        if (k == 0) a[na++] = (SDL_Rect){0, y - 1, W, 3}; else if (k % 5 == 0) b[nb++] = (SDL_Rect){0, y - 1, W, 3}; else t[nt++] = (SDL_Rect){0, y, W, 1}; }
    SDL_SetRenderDrawColor(r, 222, 226, 232, 255); SDL_RenderFillRects(r, t, nt);
    SDL_SetRenderDrawColor(r, 160, 168, 180, 255); SDL_RenderFillRects(r, b, nb);
    SDL_SetRenderDrawColor(r, 50, 60, 80, 255); SDL_RenderFillRects(r, a, na);
    free(t); free(b);
}
static void viewDraw(View *v, Plane *q) {
    static int noCache = -1; if (noCache < 0) noCache = getenv("JB_AVM_NOCACHE") != NULL;
    Uint64 t0 = SDL_GetPerformanceCounter();
    int W, H; SDL_GetRendererOutputSize(v->r, &W, &H);
    if (!noCache && (!v->grid || v->tw != W || v->th != H)) {   /* 눈금 텍스처: 처음 · 창 크기가 바뀔 때만 */
        if (v->grid) SDL_DestroyTexture(v->grid);
        v->grid = SDL_CreateTexture(v->r, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, W, H);
        if (v->grid && !SDL_SetRenderTarget(v->r, v->grid)) { gridLines(v->r, W, H); SDL_SetRenderTarget(v->r, NULL); v->tw = W; v->th = H; }
        else { if (v->grid) SDL_DestroyTexture(v->grid); v->grid = NULL; noCache = 1; }
    }
    if (v->grid && !noCache) SDL_RenderCopy(v->r, v->grid, NULL, NULL); else gridLines(v->r, W, H);
    double s = 100 / (q->step > 0 ? q->step : 1), cx = W / 2.0, cy = H / 2.0; int n = 0;
    SDL_Rect *pr = malloc(sizeof(SDL_Rect) * (size_t)(q->np ? q->np : 1));
    for (int i = 0; i < q->np; i++) {
        double x = cx + q->p[i].z.r * s, y = cy - q->p[i].z.i * s;
        if (x < -4 || y < -4 || x > W + 4 || y > H + 4 || !isfinite(x) || !isfinite(y)) continue;
        pr[n++] = (SDL_Rect){(int)lround(x) - 3, (int)lround(y) - 3, 7, 7};
    }
    SDL_SetRenderDrawColor(v->r, 220, 40, 60, 255); SDL_RenderFillRects(v->r, pr, n); free(pr);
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
