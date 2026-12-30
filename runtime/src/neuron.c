/* Neuron — 머신러닝 (Use Neuron call nn;) · 엔진 내장 · 바깥 라이브러리 없이 C 로만 (EXE · 웹 · HTML · APK 가 같은 결과)
 *   목표: 연구에 쓸 수 있는 데이터 추정 (표 데이터의 회귀 · 분류) — CSV · 정규화 · 검증 분리 · 조기 멈춤 · L2 · 지표 · 학습 기록
 *   모델 = 이름 붙은 완전 연결 신경망 (다층 퍼셉트론) — 층마다  z = W·a + b  →  a = 활성화(z)
 *   배우기 = 역전파 + Adam · 미니 배치 · 세대마다 섞음 · 계산은 모두 double
 *   출력 활성화가 손실을 정함 (셋 다 출력 층의 오차 = 예측 - 정답 이 되는 짝):
 *     "sigmoid" = 예 / 아니오 (이진 교차 엔트로피) · "softmax" = 여럿 중 하나 (교차 엔트로피) · "linear" = 숫자 (평균 제곱 오차)
 *   숨은 층 활성화: "relu" · "tanh" · "sigmoid"
 *
 *   데이터 흐름: 원래 단위로 X · Y 에 모음 → 배우기 전에 (prepare) 검증 분리 (perm) · 정규화 통계 (배우는 쪽 줄로만 · 처음 한 번) · Xn · Yn
 *     정규화 (기본 켬): 입력마다 (x - 평균) / 표준편차 · linear 출력은 정답도 · 예측 · 지표는 원래 단위로 되돌림
 *     통계는 처음 배울 때 정해지고 그 뒤 고정 (데이터를 더해도 그대로 · 내보내기에 들어감)
 *   난수는 자체 xorshift (nn.setSeed · 기본 1) — 같은 코드 · 같은 데이터면 어디서나 같은 결과
 *   명령 · 식 목록은 editor/native/docs/ko/Neuron.jbl · 설계는 docs/design/Neuron.md */
#include "rt.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { A_LIN, A_SIG, A_TANH, A_RELU, A_SOFT };
static const char *ACT_NAME[] = {"linear", "sigmoid", "tanh", "relu", "softmax"};
#define NN_MAX_LAYERS 16
#define NN_MAX_WIDTH 4096
#define NN_MAX_PARAMS (8 * 1024 * 1024)   /* 가중치 + 편향 (64MB 쯤) */
#define NN_MAX_DATA (1 << 22)

typedef struct NetS {
    char *name;
    int nl, sz[NN_MAX_LAYERS];               /* nl = 층 수 (입력 포함) */
    int hid, out;                            /* 활성화 */
    double *W[NN_MAX_LAYERS], *B[NN_MAX_LAYERS];   /* W[l] = sz[l+1] × sz[l] (줄 = 다음 층의 뉴런) */
    double *gW[NN_MAX_LAYERS], *gB[NN_MAX_LAYERS]; /* 배치의 기울기 합 */
    double *mW[NN_MAX_LAYERS], *vW[NN_MAX_LAYERS], *mB[NN_MAX_LAYERS], *vB[NN_MAX_LAYERS];   /* Adam 의 1차 · 2차 모멘트 */
    double *bW[NN_MAX_LAYERS], *bB[NN_MAX_LAYERS]; int hasBest;   /* 조기 멈춤: 검증 손실이 가장 낮았던 가중치 */
    double *a[NN_MAX_LAYERS], *d[NN_MAX_LAYERS];   /* 층마다 출력 · 오차 (한 견본) */
    double lr, l2; int batch; long long step, epochs; double loss, valLoss;
    double *X, *Y, *Xn, *Yn; int nData, capData;   /* 원래 단위 · 정규화한 것 (줄마다 sz[0] · sz[nl-1]) */
    int norm, statsOk; double *xm, *xs, *ym, *ys;  /* 정규화 (평균 · 표준편차) */
    double valFrac; int *perm, nTrain, nVal, dirty; /* perm 앞 nTrain = 배우는 줄 · 뒤 nVal = 검증 줄 */
    int patience, wait, stopped; double best;     /* 조기 멈춤 */
    double *hT, *hV; int nH, capH;               /* 학습 기록 (세대마다 손실 · 검증 손실) */
    double *xbuf;                                /* 입력 한 줄 정규화 자리 */
    struct NetS **mem; int nMem; int *boot;      /* 앙상블 (nn.setEnsemble): 구성원 · 구성원마다 부트스트랩 줄 nTrain 개 */
    double level, *ev, *s2; int s2Ok;            /* 예측 구간: 수준 · 구성원 사이 분산 (정규화 단위) · OOB 잔차 분산 (원래 단위) */
    /* 회귀 (nn.setRegression): 최소 제곱 (QR) · 계수 · 표준오차 · t · p · 신뢰구간 · F · AIC — 신경망 칸은 쓰지 않음 (출력 하나 · 정규화 끔) */
    int ols, deg, inter, robust, olsOk, np;      /* 차수 · 교호작용 (x_i·x_j) · HC3 · 맞춤 끝 · 항 수 (절편 포함) */
    double *beta, *C, *V;                        /* 계수 · (XᵀX)⁻¹ · 계수 공분산 (보통 = σ²·C · robust = HC3) */
    double s2r, rss, tss, dfr, Fv, pF, llf; int nFit;   /* σ² · 잔차 제곱합 · 전체 제곱합 · 자유도 · F · F 의 p · 로그 가능도 · 맞춘 줄 수 */
    char **inName;                               /* 입력 이름 (CSV 머리줄 · 없으면 x1 …) */
    int *G, nG, capG, curG, split; char **gName, *gCol; /* 줄마다 묶음 번호 (-1 = 없음) · 묶음 이름 · nn.setGroup 의 지금 묶음 · 나누기 (0 자동 · 1 random · 2 group · 3 time) */
} Net;
static Net **NETS; static int NNETS;
static void netFree(Net *k);
static unsigned long long RNG = 0x9E3779B97F4A7C15ULL;

/* ---- 난수 (xorshift64*) ---- */
static void seed(long long s) { RNG = (unsigned long long)s * 0x9E3779B97F4A7C15ULL + 0x632BE59BD9B4E019ULL; if (!RNG) RNG = 1; }
static double rnd01(void) { RNG ^= RNG >> 12; RNG ^= RNG << 25; RNG ^= RNG >> 27; return (double)((RNG * 2685821657736338717ULL) >> 11) / 9007199254740992.0; }
static void shuffle(int *v, int n) { for (int i = n - 1; i > 0; i--) { int j = (int)(rnd01() * (i + 1)); if (j > i) j = i; int t = v[i]; v[i] = v[j]; v[j] = t; } }

static int NI(Net *k) { return k->sz[0]; }
static int NO(Net *k) { return k->sz[k->nl - 1]; }
static int yNorm(Net *k) { return k->norm && k->out == A_LIN; }

/* ---- 모델 찾기 · 만들기 · 지우기 ---- */
static int netIx(const char *n) { for (int i = 0; i < NNETS; i++) if (!strcmp(NETS[i]->name, n)) return i; return -1; }
static Net *netOf(const char *n, Node *c) {
    int i = netIx(n); if (i < 0) RT(c, "Neuron 모델 '%s' 이(가) 없습니다 — 먼저 nn.setModel(\"%s\", [입력 수, 숨은 뉴런 수, 출력 수], \"tanh\", \"sigmoid\"); 로 만드십시오", n, n);
    return NETS[i];
}
static void netFree(Net *k) {
    for (int l = 0; l < NN_MAX_LAYERS; l++) { free(k->W[l]); free(k->B[l]); free(k->gW[l]); free(k->gB[l]); free(k->mW[l]); free(k->vW[l]); free(k->mB[l]); free(k->vB[l]); free(k->bW[l]); free(k->bB[l]); free(k->a[l]); free(k->d[l]); }
    for (int m = 0; m < k->nMem; m++) netFree(k->mem[m]);
    free(k->mem); free(k->boot); free(k->ev); free(k->s2);
    free(k->beta); free(k->C); free(k->V); free(k->G); free(k->gCol);
    if (k->inName) for (int i = 0; i < k->sz[0]; i++) free(k->inName[i]);
    free(k->inName); for (int g = 0; g < k->nG; g++) free(k->gName[g]); free(k->gName);
    free(k->X); free(k->Y); free(k->Xn); free(k->Yn); free(k->xm); free(k->xs); free(k->ym); free(k->ys); free(k->perm); free(k->hT); free(k->hV); free(k->xbuf);
    free(k->name); free(k);
}
static void netDrop(const char *n) { int i = netIx(n); if (i < 0) return; netFree(NETS[i]); memmove(&NETS[i], &NETS[i + 1], sizeof(Net *) * (size_t)(NNETS - i - 1)); NNETS--; }
static void netPut(Net *k) { netDrop(k->name); NETS = jb_realloc(NETS, sizeof(Net *) * (size_t)(NNETS + 1)); NETS[NNETS++] = k; }
static int actOf(const char *s, int hidden, Node *c) {
    if (hidden) { if (!strcmp(s, "relu")) return A_RELU; if (!strcmp(s, "tanh")) return A_TANH; if (!strcmp(s, "sigmoid")) return A_SIG;
        RT(c, "숨은 층 활성화 '%s' 은(는) 없습니다 (relu · tanh · sigmoid)", s); }
    if (!strcmp(s, "sigmoid")) return A_SIG; if (!strcmp(s, "softmax")) return A_SOFT; if (!strcmp(s, "linear")) return A_LIN;
    RT(c, "출력 활성화 '%s' 은(는) 없습니다 (sigmoid = 예/아니오 · softmax = 여럿 중 하나 · linear = 숫자 맞히기)", s); return 0;
}
static Net *netAlloc(const char *name, const int *sz, int nl, int hid, int out, Node *c) {
    if (nl < 2) RT(c, "층은 2개 이상입니다 ([입력 수, 출력 수] · 보통은 [입력, 숨은 층, 출력])");
    if (nl > NN_MAX_LAYERS) RT(c, "층은 %d개까지입니다 (받은 것: %d개)", NN_MAX_LAYERS, nl);
    long long np = 0;
    for (int l = 0; l < nl; l++) { if (sz[l] < 1 || sz[l] > NN_MAX_WIDTH) RT(c, "%d번째 층의 크기 %d 은(는) 1 ~ %d 이어야 합니다", l + 1, sz[l], NN_MAX_WIDTH); if (l) np += (long long)sz[l] * (sz[l - 1] + 1); }
    if (np > NN_MAX_PARAMS) RT(c, "모델이 너무 큽니다 (가중치 %lld개 · %d개까지)", np, NN_MAX_PARAMS);
    if (out == A_SOFT && sz[nl - 1] < 2) RT(c, "softmax 는 출력이 2개 이상입니다 (하나면 sigmoid 를 쓰십시오)");
    Net *k = jb_calloc(sizeof(Net)); k->name = jb_strdup(name); k->nl = nl; memcpy(k->sz, sz, sizeof(int) * (size_t)nl);
    k->hid = hid; k->out = out; k->lr = 0.01; k->batch = 32; k->norm = 1; k->valLoss = -1; k->dirty = 1;
    for (int l = 0; l < nl; l++) { k->a[l] = jb_calloc(sizeof(double) * (size_t)sz[l]); k->d[l] = jb_calloc(sizeof(double) * (size_t)sz[l]); }
    for (int l = 0; l + 1 < nl; l++) {
        size_t nw = (size_t)sz[l + 1] * (size_t)sz[l], nb = (size_t)sz[l + 1];
        k->W[l] = jb_calloc(sizeof(double) * nw); k->gW[l] = jb_calloc(sizeof(double) * nw); k->mW[l] = jb_calloc(sizeof(double) * nw); k->vW[l] = jb_calloc(sizeof(double) * nw);
        k->B[l] = jb_calloc(sizeof(double) * nb); k->gB[l] = jb_calloc(sizeof(double) * nb); k->mB[l] = jb_calloc(sizeof(double) * nb); k->vB[l] = jb_calloc(sizeof(double) * nb);
    }
    int ni = sz[0], no = sz[nl - 1];
    k->xm = jb_calloc(sizeof(double) * (size_t)ni); k->xs = jb_alloc(sizeof(double) * (size_t)ni); k->ym = jb_calloc(sizeof(double) * (size_t)no); k->ys = jb_alloc(sizeof(double) * (size_t)no);
    for (int i = 0; i < ni; i++) k->xs[i] = 1;
    for (int j = 0; j < no; j++) k->ys[j] = 1;
    k->xbuf = jb_alloc(sizeof(double) * (size_t)ni);
    k->level = 0.95; k->ev = jb_calloc(sizeof(double) * (size_t)no); k->s2 = jb_calloc(sizeof(double) * (size_t)no);
    k->curG = -1;
    return k;
}
/* 처음 가중치: relu 앞은 He · 나머지는 Xavier (고른 분포) · 편향 0 */
static void netInit(Net *k) {
    for (int l = 0; l + 1 < k->nl; l++) {
        int fi = k->sz[l], fo = k->sz[l + 1], relu = (l + 2 < k->nl) && k->hid == A_RELU;
        double r = relu ? sqrt(6.0 / fi) : sqrt(6.0 / (fi + fo));
        for (int i = 0; i < fi * fo; i++) k->W[l][i] = (rnd01() * 2 - 1) * r;
    }
}

/* ---- 값 → 숫자 줄 (숫자 · list · 행렬) ---- */
static int numsOf(Value v, double *dst, int want, Node *c, const char *what) {
    int n = v.k == V_NUM ? 1 : v.k == V_MAT ? v.u.m->r * v.u.m->c : v.k == V_LIST ? v.u.l->n : -1;
    if (n < 0) RT(c, "%s 은(는) 숫자 · list · 행렬입니다", what);
    if (want >= 0 && n != want) return n;
    if (!dst) return n;
    if (v.k == V_NUM) dst[0] = v.u.n;
    else if (v.k == V_MAT) memcpy(dst, v.u.m->d, sizeof(double) * (size_t)n);
    else for (int i = 0; i < n; i++) { Value e = v.u.l->items[i]; if (e.k != V_NUM) RT(c, "%s 의 %d번째 칸이 숫자가 아닙니다", what, i + 1); dst[i] = e.u.n; }
    return n;
}
static void inputOf(Net *k, Node *arg, Env *env, double *dst) {
    Value v = ev(arg, env); int n = numsOf(v, dst, NI(k), arg, "입력");
    if (n != NI(k)) { v_free(&v); RT(arg, "모델 '%s' 의 입력은 숫자 %d개입니다 (받은 것: %d개)", k->name, NI(k), n); }
    v_free(&v);
}

/* ---- 앞으로 (a[0] 에 정규화한 입력이 들어 있음) ---- */
static void olsRow(Net *k, const double *x, double *f);
static void forwardN(Net *k, const double *xn) {
    memcpy(k->a[0], xn, sizeof(double) * (size_t)NI(k));
    if (k->ols) {   /* 회귀: 예측 = β·φ(x) · ev = 평균의 분산 φᵀVφ · s2 = 잡음 분산 (정규화를 끄므로 xn = 원래 단위) */
        int p = k->np; double f[256], y = 0, v = 0;
        olsRow(k, xn, f);
        for (int i = 0; i < p; i++) { y += k->beta[i] * f[i]; double t = 0; for (int j = 0; j < p; j++) t += k->V[(size_t)i * p + j] * f[j]; v += f[i] * t; }
        k->a[1][0] = y; k->ev[0] = v > 0 ? v : 0; return;
    }
    for (int l = 0; l + 1 < k->nl; l++) {
        int fi = k->sz[l], fo = k->sz[l + 1], last = l + 2 == k->nl, act = last ? k->out : k->hid;
        const double *W = k->W[l], *in = k->a[l]; double *o = k->a[l + 1];
        for (int j = 0; j < fo; j++) { double s = k->B[l][j]; const double *w = W + (size_t)j * fi; for (int i = 0; i < fi; i++) s += w[i] * in[i]; o[j] = s; }
        if (act == A_SOFT) { double mx = o[0], t = 0; for (int j = 1; j < fo; j++) if (o[j] > mx) mx = o[j]; for (int j = 0; j < fo; j++) { o[j] = exp(o[j] - mx); t += o[j]; } for (int j = 0; j < fo; j++) o[j] /= t; }
        else for (int j = 0; j < fo; j++) o[j] = act == A_SIG ? 1.0 / (1.0 + exp(-o[j])) : act == A_TANH ? tanh(o[j]) : act == A_RELU ? (o[j] > 0 ? o[j] : 0) : o[j];
    }
}
/* 모델의 예측 (정규화한 입력): 앙상블이면 구성원 출력의 평균을 a[마지막] 에 · 구성원 사이 분산을 ev 에 */
static void fwd(Net *k, const double *xn) {
    if (!k->nMem) { forwardN(k, xn); return; }
    int L = k->nl - 1, no = NO(k), K = k->nMem; double *acc = k->a[L];
    for (int j = 0; j < no; j++) { acc[j] = 0; k->ev[j] = 0; }
    for (int m = 0; m < K; m++) { Net *w = k->mem[m]; forwardN(w, xn); for (int j = 0; j < no; j++) { double v = w->a[L][j]; acc[j] += v; k->ev[j] += v * v; } }
    for (int j = 0; j < no; j++) { acc[j] /= K; double v = (k->ev[j] - K * acc[j] * acc[j]) / (K - 1); k->ev[j] = v > 0 ? v : 0; }
}
static void fwdRaw(Net *k, const double *x) {   /* 원래 단위의 입력 */
    for (int i = 0; i < NI(k); i++) k->xbuf[i] = (x[i] - k->xm[i]) / k->xs[i];
    fwd(k, k->xbuf);
}
static double outRaw(Net *k, int j) { double p = k->a[k->nl - 1][j]; return yNorm(k) ? p * k->ys[j] + k->ym[j] : p; }   /* 원래 단위의 출력 */
static double ysOf(Net *k, int j) { return yNorm(k) ? k->ys[j] : 1; }
/* 정규 분포의 분위수 (Acklam · 상대 오차 1e-9 쯤) — 예측 구간의 z */
static double probit(double p) {
    static const double a[] = {-3.969683028665376e+01, 2.209460984245205e+02, -2.759285104469687e+02, 1.383577518672690e+02, -3.066479806614716e+01, 2.506628277459239e+00};
    static const double b[] = {-5.447609879822406e+01, 1.615858368580409e+02, -1.556989798598866e+02, 6.680131188771972e+01, -1.328068155288572e+01};
    static const double c[] = {-7.784894002430293e-03, -3.223964580411365e-01, -2.400758277161838e+00, -2.549732539343734e+00, 4.374664141464968e+00, 2.938163982698783e+00};
    static const double d[] = {7.784695709041462e-03, 3.224671290700398e-01, 2.445134137142996e+00, 3.754408661907416e+00};
    double q, r;
    if (p < 0.02425) { q = sqrt(-2 * log(p)); return (((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1); }
    if (p > 1 - 0.02425) { q = sqrt(-2 * log(1 - p)); return -(((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1); }
    q = p - 0.5; r = q * q;
    return (((((a[0] * r + a[1]) * r + a[2]) * r + a[3]) * r + a[4]) * r + a[5]) * q / (((((b[0] * r + b[1]) * r + b[2]) * r + b[3]) * r + b[4]) * r + 1);
}
/* ---- 분포 (회귀의 p · 구간) — 자체 구현 (어디서나 같은 결과) ----
 *   lgam: Lanczos (g = 7 · 9항) · ibeta: 정규화한 불완전 베타 (연분수 · Lentz) */
static double lgam(double x) {
    static const double g[] = {0.99999999999980993, 676.5203681218851, -1259.1392167224028, 771.32342877765313, -176.61502916214059, 12.507343278686905, -0.13857109526572012, 9.9843695780195716e-6, 1.5056327351493116e-7};
    if (x < 0.5) return log(3.14159265358979323846 / fabs(sin(3.14159265358979323846 * x))) - lgam(1 - x);
    x -= 1; double a = g[0], t = x + 7.5;
    for (int i = 1; i < 9; i++) a += g[i] / (x + i);
    return 0.91893853320467274178 + (x + 0.5) * log(t) - t + log(a);
}
static double betacf(double a, double b, double x) {
    const double tiny = 1e-300; double qab = a + b, qap = a + 1, qam = a - 1, c = 1, d = 1 - qab * x / qap;
    if (fabs(d) < tiny) d = tiny; d = 1 / d; double h = d;
    for (int m = 1; m <= 400; m++) {
        int m2 = 2 * m; double aa = m * (b - m) * x / ((qam + m2) * (a + m2));
        d = 1 + aa * d; if (fabs(d) < tiny) d = tiny; c = 1 + aa / c; if (fabs(c) < tiny) c = tiny; d = 1 / d; h *= d * c;
        aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2));
        d = 1 + aa * d; if (fabs(d) < tiny) d = tiny; c = 1 + aa / c; if (fabs(c) < tiny) c = tiny; d = 1 / d; double del = d * c; h *= del;
        if (fabs(del - 1) < 1e-15) break;
    }
    return h;
}
static double ibeta(double a, double b, double x) {   /* I_x(a, b) */
    if (x <= 0) return 0; if (x >= 1) return 1;
    double bt = exp(lgam(a + b) - lgam(a) - lgam(b) + a * log(x) + b * log(1 - x));
    return x < (a + 1) / (a + b + 2) ? bt * betacf(a, b, x) / a : 1 - bt * betacf(b, a, 1 - x) / b;
}
static double tP2(double t, double df) { return df > 0 && isfinite(t) ? ibeta(df / 2, 0.5, df / (df + t * t)) : (isfinite(t) ? 1 : 0); }   /* 양쪽 p */
static double fP(double F, double d1, double d2) { return F > 0 && d1 > 0 && d2 > 0 ? ibeta(d2 / 2, d1 / 2, d2 / (d2 + d1 * F)) : 1; }
static double tQ(double p, double df) {   /* t 분포의 분위수 (p > 0.5) — 이분법 (양쪽 p = 2(1 - p)) */
    if (!(df > 0)) return probit(p);
    double want = 2 * (1 - p), lo = 0, hi = 1;
    while (tP2(hi, df) > want && hi < 1e8) hi *= 2;
    for (int i = 0; i < 200; i++) { double m = (lo + hi) / 2; if (tP2(m, df) > want) lo = m; else hi = m; }
    return (lo + hi) / 2;
}
/* 회귀의 항: [1, x1 … xn, x1² … xn², …, x1^d … xn^d, (교호작용) x1·x2 …] */
static int olsTerms(int ni, int deg, int inter) { return 1 + ni * deg + (inter ? ni * (ni - 1) / 2 : 0); }
static void olsRow(Net *k, const double *x, double *f) {
    int ni = NI(k), q = 0; f[q++] = 1;
    for (int d = 1; d <= k->deg; d++) for (int i = 0; i < ni; i++) f[q++] = pow(x[i], d);
    if (k->inter) for (int i = 0; i < ni; i++) for (int j = i + 1; j < ni; j++) f[q++] = x[i] * x[j];
}
static const char *inNameOf(Net *k, int i, char *buf, size_t n) { if (k->inName && k->inName[i]) return k->inName[i]; snprintf(buf, n, "x%d", i + 1); return buf; }
static void termName(Net *k, int t, char *out, size_t n) {   /* 항 이름: intercept · temp · temp^2 · temp*pressure */
    int ni = NI(k); char a[80], b[80];
    if (t == 0) { snprintf(out, n, "intercept"); return; }
    t--; if (t < ni * k->deg) { int d = t / ni + 1, i = t % ni; if (d == 1) snprintf(out, n, "%s", inNameOf(k, i, a, sizeof a)); else snprintf(out, n, "%s^%d", inNameOf(k, i, a, sizeof a), d); return; }
    t -= ni * k->deg;
    for (int i = 0; i < ni; i++) for (int j = i + 1; j < ni; j++) if (!t--) { snprintf(out, n, "%s*%s", inNameOf(k, i, a, sizeof a), inNameOf(k, j, b, sizeof b)); return; }
    snprintf(out, n, "?");
}
/* 구간의 z: 회귀는 t (자유도 n - p) · 신경망은 정규 분포 */
static double zOf(Net *k) { return k->ols ? tQ((1 + k->level) / 2, k->dfr) : probit((1 + k->level) / 2); }
static int hasPI(Net *k) { return k->out == A_LIN && (k->nMem >= 2 || (k->ols && k->olsOk)); }
/* fwd 뒤: 출력 j 의 예측 구간 (원래 단위) — 평균 ± z·√(구성원 사이 분산 + OOB 잔차 분산) */
static void bounds(Net *k, int j, double z, double *lo, double *hi) {
    double m = outRaw(k, j), sd = sqrt(k->ev[j] * ysOf(k, j) * ysOf(k, j) + k->s2[j]);
    *lo = m - z * sd; *hi = m + z * sd;
}
static double lossOf(Net *k, const double *y) {   /* y 는 정규화한 정답 */
    int n = NO(k); const double *p = k->a[k->nl - 1]; double s = 0;
    for (int j = 0; j < n; j++) {
        double q = p[j] < 1e-12 ? 1e-12 : p[j] > 1 - 1e-12 ? 1 - 1e-12 : p[j];
        if (k->out == A_SIG) s -= y[j] * log(q) + (1 - y[j]) * log(1 - q);
        else if (k->out == A_SOFT) { if (y[j] > 0) s -= y[j] * log(q); }
        else s += (p[j] - y[j]) * (p[j] - y[j]);
    }
    return k->out == A_SOFT ? s : s / n;
}
/* ---- 뒤로 (한 견본의 기울기를 더함) ---- */
static void backward(Net *k, const double *y) {
    int L = k->nl - 1;
    for (int j = 0; j < k->sz[L]; j++) k->d[L][j] = k->a[L][j] - y[j];   /* 출력 활성화 + 손실 짝 → 예측 - 정답 */
    for (int l = L - 1; l >= 0; l--) {   /* 가중치 줄을 한 번씩 차례로 읽으며 기울기와 앞 층 오차를 같이 (메모리를 건너뛰지 않음) */
        int fi = k->sz[l], fo = k->sz[l + 1]; const double *W = k->W[l], *dn = k->d[l + 1], *in = k->a[l]; double *dp = l ? k->d[l] : NULL;
        if (dp) memset(dp, 0, sizeof(double) * (size_t)fi);
        for (int j = 0; j < fo; j++) {
            double g = dn[j]; if (g == 0) continue;
            const double *w = W + (size_t)j * fi; double *gw = k->gW[l] + (size_t)j * fi;
            k->gB[l][j] += g;
            if (dp) for (int i = 0; i < fi; i++) { gw[i] += g * in[i]; dp[i] += w[i] * g; }
            else for (int i = 0; i < fi; i++) gw[i] += g * in[i];
        }
        if (dp) for (int i = 0; i < fi; i++) { double a = in[i]; dp[i] *= k->hid == A_SIG ? a * (1 - a) : k->hid == A_TANH ? 1 - a * a : (a > 0 ? 1 : 0); }
    }
}
static void adam(Net *k, int m) {
    const double b1 = 0.9, b2 = 0.999, eps = 1e-8; k->step++;
    double c1 = 1 - pow(b1, (double)k->step), c2 = 1 - pow(b2, (double)k->step), lr = k->lr * sqrt(c2) / c1;
    for (int l = 0; l + 1 < k->nl; l++) {
        size_t nw = (size_t)k->sz[l + 1] * (size_t)k->sz[l], nb = (size_t)k->sz[l + 1];
        for (size_t i = 0; i < nw; i++) { double g = k->gW[l][i] / m + k->l2 * k->W[l][i]; k->mW[l][i] = b1 * k->mW[l][i] + (1 - b1) * g; k->vW[l][i] = b2 * k->vW[l][i] + (1 - b2) * g * g; k->W[l][i] -= lr * k->mW[l][i] / (sqrt(k->vW[l][i]) + eps); k->gW[l][i] = 0; }
        for (size_t i = 0; i < nb; i++) { double g = k->gB[l][i] / m; k->mB[l][i] = b1 * k->mB[l][i] + (1 - b1) * g; k->vB[l][i] = b2 * k->vB[l][i] + (1 - b2) * g * g; k->B[l][i] -= lr * k->mB[l][i] / (sqrt(k->vB[l][i]) + eps); k->gB[l][i] = 0; }
    }
}
static void keepBest(Net *k, int restore) {   /* 0 = 지금 가중치를 남김 · 1 = 남긴 것으로 되돌림 */
    for (int l = 0; l + 1 < k->nl; l++) {
        size_t nw = sizeof(double) * (size_t)k->sz[l + 1] * (size_t)k->sz[l], nb = sizeof(double) * (size_t)k->sz[l + 1];
        if (!k->bW[l]) { k->bW[l] = jb_alloc(nw); k->bB[l] = jb_alloc(nb); }
        if (restore) { memcpy(k->W[l], k->bW[l], nw); memcpy(k->B[l], k->bB[l], nb); } else { memcpy(k->bW[l], k->W[l], nw); memcpy(k->bB[l], k->B[l], nb); }
    }
    if (!restore) k->hasBest = 1;
}

/* ---- 데이터 ---- */
static void addRow(Net *k, const double *x, const double *y, int ny, Node *c) {   /* ny = 출력 수 · softmax 는 1 (번호) 도 */
    int ni = NI(k), no = NO(k);
    if (k->nData >= NN_MAX_DATA) RT(c, "데이터는 모델마다 %d개까지입니다", NN_MAX_DATA);
    if (k->nData == k->capData) {
        k->capData = k->capData ? k->capData * 2 : 64;
        k->X = jb_realloc(k->X, sizeof(double) * (size_t)k->capData * ni); k->Y = jb_realloc(k->Y, sizeof(double) * (size_t)k->capData * no);
        k->Xn = jb_realloc(k->Xn, sizeof(double) * (size_t)k->capData * ni); k->Yn = jb_realloc(k->Yn, sizeof(double) * (size_t)k->capData * no);
        k->G = jb_realloc(k->G, sizeof(int) * (size_t)k->capData);
    }
    k->G[k->nData] = k->curG;
    double *dx = k->X + (size_t)k->nData * ni, *dy = k->Y + (size_t)k->nData * no;
    memcpy(dx, x, sizeof(double) * (size_t)ni);
    if (ny == no) memcpy(dy, y, sizeof(double) * (size_t)no);
    else {   /* softmax: 번호 (1 부터) → 그 칸만 1 */
        double cl = y[0];
        if (cl != floor(cl) || cl < 1 || cl > no) RT(c, "정답 번호 %g 은(는) 1 ~ %d 이어야 합니다", cl, no);
        for (int j = 0; j < no; j++) dy[j] = j + 1 == (int)cl;
    }
    k->nData++; k->dirty = 1;
}
/* ---- 묶음 (nn.setGroup · nn.setGroupColumn) · 나누기 (nn.setSplit) ----
 *   group: 같은 묶음 (같은 밭 · 같은 환자) 의 줄은 검증 · 교차 검증의 한쪽에만 — 묶음이 없는 줄은 저마다 한 묶음
 *   time: 넣은 순서 = 시간 순서 · 검증은 마지막 줄들 · 교차 검증은 앞 구간으로 배우고 바로 뒤 구간을 잼 */
static int groupId(Net *k, const char *key) {
    for (int g = 0; g < k->nG; g++) if (!strcmp(k->gName[g], key)) return g;
    if (k->nG == k->capG) { k->capG = k->capG ? k->capG * 2 : 16; k->gName = jb_realloc(k->gName, sizeof(char *) * (size_t)k->capG); }
    k->gName[k->nG] = jb_strdup(key); return k->nG++;
}
static int gidOf(Net *k, int r) { return k->G[r] >= 0 ? k->G[r] : k->nG + r; }
static int splitOf(Net *k) { return k->split ? k->split : k->nG ? 2 : 1; }   /* 자동: 묶음이 있으면 group */
/* rows (cnt 개) 의 묶음 → 서로 다른 묶음 번호 (처음 나온 순서) · 줄마다 그 묶음의 자리 */
static int groupsOf(Net *k, const int *rows, int cnt, int **uniq, int **slot) {
    int span = k->nG + k->nData, *seen = jb_alloc(sizeof(int) * (size_t)(span ? span : 1)), nu = 0;
    for (int i = 0; i < span; i++) seen[i] = -1;
    *uniq = jb_alloc(sizeof(int) * (size_t)(cnt ? cnt : 1)); *slot = jb_alloc(sizeof(int) * (size_t)(cnt ? cnt : 1));
    for (int q = 0; q < cnt; q++) { int g = gidOf(k, rows[q]); if (seen[g] < 0) { seen[g] = nu; (*uniq)[nu++] = g; } (*slot)[q] = seen[g]; }
    free(seen); return nu;
}
/* 배우기 · 지표 전에: 검증 분리 · 정규화 통계 (처음 한 번) · 정규화한 사본 · 앙상블이면 구성원마다 부트스트랩 줄 */
static void prepare(Net *k) {
    if (!k->dirty) return;
    int n = k->nData, ni = NI(k), no = NO(k);
    k->perm = jb_realloc(k->perm, sizeof(int) * (size_t)(n ? n : 1));
    for (int i = 0; i < n; i++) k->perm[i] = i;
    k->nVal = 0;
    int mode = splitOf(k);
    if (k->valFrac > 0 && n >= 2 && mode == 1) { shuffle(k->perm, n); k->nVal = (int)floor(n * k->valFrac + 0.5); if (k->nVal < 1) k->nVal = 1; if (k->nVal > n - 1) k->nVal = n - 1; }
    else if (k->valFrac > 0 && n >= 2 && mode == 3) { k->nVal = (int)floor(n * k->valFrac + 0.5); if (k->nVal < 1) k->nVal = 1; if (k->nVal > n - 1) k->nVal = n - 1; }   /* 마지막 줄들 */
    else if (k->valFrac > 0 && n >= 2) {   /* 묶음째로: 섞은 묶음을 줄 수가 비율에 닿을 때까지 검증으로 (배우는 묶음은 하나 이상 남김) */
        int *u, *sl, nu = groupsOf(k, k->perm, n, &u, &sl), want = (int)floor(n * k->valFrac + 0.5), *ord = jb_alloc(sizeof(int) * (size_t)nu), *cnt = jb_calloc(sizeof(int) * (size_t)nu);
        unsigned char *isV = jb_calloc((size_t)nu);
        for (int q = 0; q < n; q++) cnt[sl[q]]++;
        for (int g = 0; g < nu; g++) ord[g] = g;
        shuffle(ord, nu);
        int got = 0; for (int g = 0; g + 1 < nu && got < (want < 1 ? 1 : want); g++) { isV[ord[g]] = 1; got += cnt[ord[g]]; }
        int *np2 = jb_alloc(sizeof(int) * (size_t)n), a = 0;
        for (int q = 0; q < n; q++) if (!isV[sl[q]]) np2[a++] = q;
        k->nVal = n - a;
        for (int q = 0; q < n; q++) if (isV[sl[q]]) np2[a++] = q;
        memcpy(k->perm, np2, sizeof(int) * (size_t)n);
        free(np2); free(u); free(sl); free(ord); free(cnt); free(isV);
    }
    k->nTrain = n - k->nVal;
    if (k->norm && !k->statsOk && k->nTrain > 0) {   /* 배우는 줄로만 (검증 줄이 새지 않게) · 표준편차 0 이면 1 */
        int m = k->nTrain;
        for (int i = 0; i < ni; i++) { double s = 0, q = 0; for (int r = 0; r < m; r++) s += k->X[(size_t)k->perm[r] * ni + i]; s /= m; for (int r = 0; r < m; r++) { double t = k->X[(size_t)k->perm[r] * ni + i] - s; q += t * t; } q = sqrt(q / m); k->xm[i] = s; k->xs[i] = q > 1e-12 ? q : 1; }
        if (yNorm(k)) for (int j = 0; j < no; j++) { double s = 0, q = 0; for (int r = 0; r < m; r++) s += k->Y[(size_t)k->perm[r] * no + j]; s /= m; for (int r = 0; r < m; r++) { double t = k->Y[(size_t)k->perm[r] * no + j] - s; q += t * t; } q = sqrt(q / m); k->ym[j] = s; k->ys[j] = q > 1e-12 ? q : 1; }
        k->statsOk = 1;
    }
    for (int r = 0; r < n; r++) {
        for (int i = 0; i < ni; i++) k->Xn[(size_t)r * ni + i] = (k->X[(size_t)r * ni + i] - k->xm[i]) / k->xs[i];
        for (int j = 0; j < no; j++) k->Yn[(size_t)r * no + j] = yNorm(k) ? (k->Y[(size_t)r * no + j] - k->ym[j]) / k->ys[j] : k->Y[(size_t)r * no + j];
    }
    k->best = INFINITY; k->wait = 0; k->stopped = 0; k->hasBest = 0;
    if (k->nMem) {   /* 구성원마다 배우는 줄에서 같은 수를 뽑음 (중복 허용) · 뽑히지 않은 줄 (OOB) 은 잡음 추정에 */
        int t = k->nTrain; k->boot = jb_realloc(k->boot, sizeof(int) * (size_t)(t ? t : 1) * (size_t)k->nMem);
        for (int m = 0; m < k->nMem; m++) {
            Net *w = k->mem[m]; w->best = INFINITY; w->wait = 0; w->stopped = 0; w->hasBest = 0;
            for (int i = 0; i < t; i++) { int q = (int)(rnd01() * t); if (q >= t) q = t - 1; k->boot[(size_t)m * t + i] = k->perm[q]; }
        }
    }
    k->s2Ok = 0; k->dirty = 0;
}

/* ---- 회귀 (최소 제곱) ----
 *   배우는 줄 (검증 줄은 뺌) 의 설계 행렬 X (n × p) 를 Householder QR 로: R β = Qᵀy · C = (XᵀX)⁻¹ = R⁻¹R⁻ᵀ
 *   σ² = RSS / (n - p) · 계수 공분산 V = σ²C (robust = HC3: C·Σ e²/(1-h)² φφᵀ·C) · t = β / se · p = t 분포 (자유도 n - p)
 *   F = 기울기가 모두 0 이라는 가설 (robust 면 Wald) · AIC · BIC = 정규 오차의 로그 가능도 (statsmodels 와 같은 정의) */
static void olsSetup(Net *k) {
    int p = olsTerms(NI(k), k->deg, k->inter); k->np = p;
    k->beta = jb_realloc(k->beta, sizeof(double) * (size_t)p); k->C = jb_realloc(k->C, sizeof(double) * (size_t)p * p); k->V = jb_realloc(k->V, sizeof(double) * (size_t)p * p);
    memset(k->beta, 0, sizeof(double) * (size_t)p); memset(k->C, 0, sizeof(double) * (size_t)p * p); memset(k->V, 0, sizeof(double) * (size_t)p * p);
    k->olsOk = 0; k->dirty = 1;
}
static int symInv(double *A, int n) {   /* 대칭 행렬의 역 (가우스-조르당 · 부분 피벗) — 0 = 역이 없음 */
    double *B = jb_calloc(sizeof(double) * (size_t)n * n); for (int i = 0; i < n; i++) B[(size_t)i * n + i] = 1;
    double mx = 0; for (int i = 0; i < n * n; i++) if (fabs(A[i]) > mx) mx = fabs(A[i]);
    for (int c = 0; c < n; c++) {
        int pv = c; for (int r = c + 1; r < n; r++) if (fabs(A[(size_t)r * n + c]) > fabs(A[(size_t)pv * n + c])) pv = r;
        if (fabs(A[(size_t)pv * n + c]) <= mx * 1e-14) { free(B); return 0; }
        if (pv != c) for (int j = 0; j < n; j++) { double t = A[(size_t)c * n + j]; A[(size_t)c * n + j] = A[(size_t)pv * n + j]; A[(size_t)pv * n + j] = t; t = B[(size_t)c * n + j]; B[(size_t)c * n + j] = B[(size_t)pv * n + j]; B[(size_t)pv * n + j] = t; }
        double d = A[(size_t)c * n + c]; for (int j = 0; j < n; j++) { A[(size_t)c * n + j] /= d; B[(size_t)c * n + j] /= d; }
        for (int r = 0; r < n; r++) if (r != c) { double f = A[(size_t)r * n + c]; if (f != 0) for (int j = 0; j < n; j++) { A[(size_t)r * n + j] -= f * A[(size_t)c * n + j]; B[(size_t)r * n + j] -= f * B[(size_t)c * n + j]; } }
    }
    memcpy(A, B, sizeof(double) * (size_t)n * n); free(B); return 1;
}
static void olsFit(Net *k, Node *c) {
    if (!k->nData) RT(c, "회귀 '%s' 에 데이터가 없습니다 — 먼저 nn.addData(\"%s\", 입력, 정답); 또는 nn.loadCsv 로 넣으십시오", k->name, k->name);
    prepare(k);
    int n = k->nTrain, p = k->np, ni = NI(k);
    if (n <= p) RT(c, "회귀 '%s' 의 배우는 줄 %d개로는 항 %d개를 맞출 수 없습니다 (줄이 항보다 많아야 함 · 차수나 교호작용을 줄이거나 데이터를 더 넣으십시오)", k->name, n, p);
    double *A = jb_alloc(sizeof(double) * (size_t)n * p), *y = jb_alloc(sizeof(double) * (size_t)n), *dg = jb_alloc(sizeof(double) * (size_t)p), f[256];
    for (int q = 0; q < n; q++) { int r = k->perm[q]; olsRow(k, k->X + (size_t)r * ni, f); for (int j = 0; j < p; j++) A[(size_t)j * n + q] = f[j]; y[q] = k->Y[r]; }
    for (int j = 0; j < p; j++) {   /* Householder: 열 j 의 아래쪽을 0 으로 · 겹치는 항 (남은 크기가 열 크기의 1e-10 배 아래) 은 오류 */
        double *a = A + (size_t)j * n, cn = 0, nr = 0;
        for (int i = 0; i < n; i++) cn += a[i] * a[i];
        for (int i = j; i < n; i++) nr += a[i] * a[i];
        cn = sqrt(cn); nr = sqrt(nr);
        if (!(nr > 1e-10 * cn) || cn == 0) {
            char t[200]; termName(k, j, t, sizeof t); free(A); free(y); free(dg);
            if (cn == 0) RT(c, "회귀 '%s' 의 항 '%s' 이(가) 모든 줄에서 0 입니다", k->name, t);
            RT(c, "회귀 '%s' 의 항 '%s' 이(가) 앞의 항들로 만들어집니다 (공선성 — 값이 모두 같은 열 · 다른 열의 배수 · 차수에 비해 서로 다른 값이 적음)", k->name, t);
        }
        double al = a[j] > 0 ? -nr : nr; a[j] -= al; double vv = 0; for (int i = j; i < n; i++) vv += a[i] * a[i];
        for (int m = j + 1; m < p; m++) { double *b = A + (size_t)m * n, d = 0; for (int i = j; i < n; i++) d += a[i] * b[i]; d *= 2 / vv; for (int i = j; i < n; i++) b[i] -= d * a[i]; }
        { double d = 0; for (int i = j; i < n; i++) d += a[i] * y[i]; d *= 2 / vv; for (int i = j; i < n; i++) y[i] -= d * a[i]; }
        dg[j] = al;
    }
#define RR(i, j) ((i) == (j) ? dg[i] : A[(size_t)(j) * n + (i)])
    for (int i = p - 1; i >= 0; i--) { double t = y[i]; for (int j = i + 1; j < p; j++) t -= RR(i, j) * k->beta[j]; k->beta[i] = t / dg[i]; }
    double *Ri = jb_calloc(sizeof(double) * (size_t)p * p);   /* R⁻¹ (위 삼각) */
    for (int j = 0; j < p; j++) { Ri[(size_t)j * p + j] = 1 / dg[j]; for (int i = j - 1; i >= 0; i--) { double t = 0; for (int m = i + 1; m <= j; m++) t += RR(i, m) * Ri[(size_t)m * p + j]; Ri[(size_t)i * p + j] = -t / dg[i]; } }
#undef RR
    for (int i = 0; i < p; i++) for (int j = 0; j < p; j++) { double t = 0; for (int m = (i > j ? i : j); m < p; m++) t += Ri[(size_t)i * p + m] * Ri[(size_t)j * p + m]; k->C[(size_t)i * p + j] = t; }
    free(Ri); free(A); free(y); free(dg);
    double rss = 0, sy = 0, sy2 = 0;
    double *M = k->robust ? jb_calloc(sizeof(double) * (size_t)p * p) : NULL;
    for (int q = 0; q < n; q++) {
        int r = k->perm[q]; olsRow(k, k->X + (size_t)r * ni, f);
        double yh = 0; for (int j = 0; j < p; j++) yh += k->beta[j] * f[j];
        double yv = k->Y[r], e = yv - yh; rss += e * e; sy += yv; sy2 += yv * yv;
        if (M) {
            double h = 0; for (int i = 0; i < p; i++) { double t = 0; for (int j = 0; j < p; j++) t += k->C[(size_t)i * p + j] * f[j]; h += f[i] * t; }
            double w = h < 1 - 1e-12 ? e * e / ((1 - h) * (1 - h)) : 0;
            for (int i = 0; i < p; i++) for (int j = 0; j < p; j++) M[(size_t)i * p + j] += w * f[i] * f[j];
        }
    }
    k->nFit = n; k->rss = rss; k->tss = sy2 - sy * sy / n; if (k->tss < 0) k->tss = 0; k->dfr = n - p; k->s2r = rss / k->dfr;
    if (M) {
        double *T = jb_alloc(sizeof(double) * (size_t)p * p);
        for (int i = 0; i < p; i++) for (int j = 0; j < p; j++) { double t = 0; for (int m = 0; m < p; m++) t += k->C[(size_t)i * p + m] * M[(size_t)m * p + j]; T[(size_t)i * p + j] = t; }
        for (int i = 0; i < p; i++) for (int j = 0; j < p; j++) { double t = 0; for (int m = 0; m < p; m++) t += T[(size_t)i * p + m] * k->C[(size_t)m * p + j]; k->V[(size_t)i * p + j] = t; }
        free(T); free(M);
    } else for (int i = 0; i < p * p; i++) k->V[i] = k->s2r * k->C[i];
    k->Fv = 0; k->pF = 1;
    if (p > 1) {
        if (!k->robust) { k->Fv = k->s2r > 0 ? ((k->tss - rss) / (p - 1)) / k->s2r : INFINITY; }
        else {   /* Wald: bᵀ V_s⁻¹ b / (p - 1) (기울기만) */
            int q = p - 1; double *S = jb_alloc(sizeof(double) * (size_t)q * q);
            for (int i = 0; i < q; i++) for (int j = 0; j < q; j++) S[(size_t)i * q + j] = k->V[(size_t)(i + 1) * p + j + 1];
            if (symInv(S, q)) { double w = 0; for (int i = 0; i < q; i++) for (int j = 0; j < q; j++) w += k->beta[i + 1] * S[(size_t)i * q + j] * k->beta[j + 1]; k->Fv = w / q; } else k->Fv = INFINITY;
            free(S);
        }
        k->pF = isfinite(k->Fv) ? fP(k->Fv, p - 1, k->dfr) : 0;
    }
    double rr = rss / n > 1e-300 ? rss / n : 1e-300;
    k->llf = -0.5 * n * (log(2 * 3.14159265358979323846) + log(rr) + 1);
    k->s2[0] = k->s2r; k->s2Ok = 1; k->olsOk = 1; k->loss = rss / n; k->epochs++;
}
static void olsReady(Net *k, Node *c) { if (k->ols && (!k->olsOk || (k->dirty && k->nData))) olsFit(k, c); }
static double olsSe(Net *k, int t) { double v = k->V[(size_t)t * k->np + t]; return v > 0 ? sqrt(v) : 0; }
static int termIx(Net *k, const char *nm, Node *c) {
    char t[200]; for (int j = 0; j < k->np; j++) { termName(k, j, t, sizeof t); if (!strcmp(t, nm)) return j; }
    char all[2048]; size_t L = 0; all[0] = 0;
    for (int j = 0; j < k->np && L + 210 < sizeof all; j++) { termName(k, j, t, sizeof t); L += (size_t)snprintf(all + L, sizeof all - L, "%s%s", j ? " · " : "", t); }
    RT(c, "회귀 '%s' 에 항 '%s' 이(가) 없습니다 (있는 항: %s)", k->name, nm, all); return -1;
}
static double olsStat(Net *k, int t, const char *what, Node *c) {
    double b = k->beta[t], se = olsSe(k, t), tv = se > 0 ? b / se : (b == 0 ? 0 : INFINITY), z = tQ((1 + k->level) / 2, k->dfr);
    if (!strcmp(what, "coef")) return b;
    if (!strcmp(what, "se")) return se;
    if (!strcmp(what, "t")) return tv;
    if (!strcmp(what, "p")) return tP2(tv, k->dfr);
    if (!strcmp(what, "lo")) return b - z * se;
    if (!strcmp(what, "hi")) return b + z * se;
    RT(c, "'%s' 은(는) 없습니다 (coef · se · t · p · lo · hi)", what); return 0;
}
static void kv(Value out, const char *key, Value v) { Value p = v_list(1); list_push(p.u.l, v_str(key)); list_push(p.u.l, v); list_push(out.u.l, p); }
static Value olsSummary(Net *k) {
    int p = k->np, n = k->nFit; Value out = v_list(1); char t[200];
    double r2 = k->tss > 1e-300 ? 1 - k->rss / k->tss : 1, ar2 = n - 1 > 0 && k->dfr > 0 ? 1 - (1 - r2) * (n - 1) / k->dfr : r2;
    kv(out, "n", v_num(n)); kv(out, "nTerms", v_num(p)); kv(out, "df", v_num(k->dfr));
    kv(out, "r2", v_num(r2)); kv(out, "adjR2", v_num(ar2)); kv(out, "sigma", v_num(sqrt(k->s2r)));
    kv(out, "F", v_num(k->Fv)); kv(out, "pF", v_num(k->pF));
    kv(out, "aic", v_num(-2 * k->llf + 2 * p)); kv(out, "bic", v_num(-2 * k->llf + p * log((double)n)));
    kv(out, "robust", v_num(k->robust)); kv(out, "level", v_num(k->level));
    Value tm = v_list(0); for (int j = 0; j < p; j++) { termName(k, j, t, sizeof t); list_push(tm.u.l, v_str(t)); } kv(out, "terms", tm);
    const char *W[] = {"coef", "se", "t", "p", "lo", "hi"};
    for (int w = 0; w < 6; w++) { Value l = v_list(0); for (int j = 0; j < p; j++) list_push(l.u.l, v_num(olsStat(k, j, W[w], NULL))); kv(out, W[w], l); }
    return out;
}
/* 꼭짓점 (2차 회귀의 최대 · 최소): x* = -b₁ / (2b₂) · 표준오차는 델타 방법 (x* 를 b₁ 로 미분 = -1/(2b₂) · b₂ 로 미분 = b₁/(2b₂²)) */
static Value olsOptimum(Net *k, const char *in, Node *c) {
    if (!k->ols) RT(c, "nn.optimum 은 회귀 (nn.setRegression) 의 값입니다");
    if (k->deg != 2) RT(c, "nn.optimum 은 차수 2 회귀입니다 (회귀 '%s' 의 차수 %d)", k->name, k->deg);
    int ni = NI(k), i = -1; char b[80];
    for (int q = 0; q < ni; q++) if (!strcmp(inNameOf(k, q, b, sizeof b), in)) i = q;
    if (i < 0) RT(c, "회귀 '%s' 에 입력 '%s' 이(가) 없습니다", k->name, in);
    if (k->inter && ni > 1) RT(c, "교호작용이 있으면 '%s' 의 꼭짓점이 다른 입력에 따라 달라져 하나로 정할 수 없습니다 (nn.setInteraction(\"%s\", 0);)", in, k->name);
    int t1 = 1 + i, t2 = 1 + ni + i, p = k->np; double b1 = k->beta[t1], b2 = k->beta[t2];
    if (b2 == 0) RT(c, "'%s^2' 의 계수가 0 이라 꼭짓점이 없습니다", in);
    double x = -b1 / (2 * b2), g1 = -1 / (2 * b2), g2 = b1 / (2 * b2 * b2);
    double v = g1 * g1 * k->V[(size_t)t1 * p + t1] + 2 * g1 * g2 * k->V[(size_t)t1 * p + t2] + g2 * g2 * k->V[(size_t)t2 * p + t2], se = v > 0 ? sqrt(v) : 0, z = tQ((1 + k->level) / 2, k->dfr);
    Value l = v_list(0); list_push(l.u.l, v_num(x)); list_push(l.u.l, v_num(x - z * se)); list_push(l.u.l, v_num(x + z * se)); list_push(l.u.l, v_num(se)); list_push(l.u.l, v_num(b2 < 0 ? 1 : -1));
    return l;
}
static double evalLossW(Net *k, Net *w, int from, int to) {   /* 구성원 하나 (또는 모델 그 자체) 의 손실 */
    int ni = NI(k), no = NO(k); double t = 0;
    for (int q = from; q < to; q++) { int r = k->perm[q]; forwardN(w, k->Xn + (size_t)r * ni); t += lossOf(w, k->Yn + (size_t)r * no); }
    return to > from ? t / (to - from) : 0;
}
static double evalLoss(Net *k, int from, int to) {   /* 모델 (앙상블이면 평균 예측) 의 손실 */
    int ni = NI(k), no = NO(k); double t = 0;
    for (int q = from; q < to; q++) { int r = k->perm[q]; fwd(k, k->Xn + (size_t)r * ni); t += lossOf(k, k->Yn + (size_t)r * no); }
    return to > from ? t / (to - from) : 0;
}
static void histPush(Net *k, double t, double v) {
    if (k->nH == k->capH) { k->capH = k->capH ? k->capH * 2 : 64; k->hT = jb_realloc(k->hT, sizeof(double) * (size_t)k->capH); k->hV = jb_realloc(k->hV, sizeof(double) * (size_t)k->capH); }
    k->hT[k->nH] = t; k->hV[k->nH] = v; k->nH++;
}
/* 배우기 — 앙상블이면 구성원마다 자기 부트스트랩 줄로 한 세대씩 차례로 (세대가 나란히 · 구성원마다 조기 멈춤) */
static void train(Net *k, long long epochs, Node *c) {
    if (k->ols) { (void)epochs; olsFit(k, c); return; }   /* 회귀: 세대 없이 한 번에 맞춤 */
    if (!k->nData) RT(c, "모델 '%s' 에 데이터가 없습니다 — 먼저 nn.addData(\"%s\", 입력, 정답); 또는 nn.loadCsv 로 넣으십시오", k->name, k->name);
    prepare(k);
    if (k->patience > 0 && !k->nVal) RT(c, "조기 멈춤 (nn.setEarlyStop) 에는 검증 데이터가 필요합니다 — nn.setValidation(\"%s\", 0.2); 처럼 나누십시오", k->name);
    if (k->stopped) return;   /* 조기 멈춤 뒤: 데이터 · 설정이 바뀔 때까지 배우지 않음 */
    int n = k->nTrain, ni = NI(k), no = NO(k), K = k->nMem ? k->nMem : 1;
    Net **Wm = k->nMem ? k->mem : &k;
    int *ord = jb_alloc(sizeof(int) * (size_t)n * (size_t)K);
    for (int m = 0; m < K; m++) {
        memcpy(ord + (size_t)m * n, k->nMem ? k->boot + (size_t)m * n : k->perm, sizeof(int) * (size_t)n);
        Net *w = Wm[m]; if (w != k) { w->lr = k->lr; w->l2 = k->l2; w->batch = k->batch; }
    }
    for (long long e = 0; e < epochs; e++) {
        double tl = 0; int act = 0;
        for (int m = 0; m < K; m++) {
            Net *w = Wm[m]; if (w->stopped) continue; act++;
            int *o = ord + (size_t)m * n; shuffle(o, n);   /* 세대마다 섞음 */
            double tot = 0;
            for (int s = 0; s < n; s += k->batch) {
                int mb = n - s < k->batch ? n - s : k->batch;
                for (int b = 0; b < mb; b++) { int r = o[s + b]; forwardN(w, k->Xn + (size_t)r * ni); tot += lossOf(w, k->Yn + (size_t)r * no); backward(w, k->Yn + (size_t)r * no); }
                adam(w, mb);
            }
            w->loss = tot / n; w->valLoss = k->nVal ? evalLossW(k, w, n, k->nData) : -1;
            if (!isfinite(w->loss) || (k->nVal && !isfinite(w->valLoss))) { free(ord); RT(c, "모델 '%s' 의 손실이 숫자가 아니게 되었습니다 (배우는 속도가 너무 큼 · nn.setLearnRate 로 줄이십시오)", k->name); }
            if (k->patience > 0) {
                if (w->valLoss < w->best) { w->best = w->valLoss; w->wait = 0; keepBest(w, 0); }
                else if (++w->wait >= k->patience) { keepBest(w, 1); w->stopped = 1; }
            }
            tl += w->loss;
        }
        if (!act) break;
        k->loss = tl / act; k->epochs++;
        k->valLoss = !k->nVal ? -1 : k->nMem ? evalLoss(k, n, k->nData) : k->valLoss;
        histPush(k, k->loss, k->valLoss);
        if (k->nMem) { int all = 1; for (int m = 0; m < K; m++) if (!Wm[m]->stopped) all = 0; k->stopped = all; }
        if (k->stopped) break;
    }
    free(ord); k->s2Ok = 0;
}
/* 예측 구간의 잡음 분산: 배우는 줄마다 그 줄을 뽑지 않은 구성원 (OOB) 의 평균 예측과의 잔차 → 출력마다 제곱 평균 (원래 단위)
 *   OOB 가 하나도 없으면 (데이터가 아주 적음) 배우는 줄 전체의 잔차로 (낙관적) */
static void ensureS2(Net *k, Node *c) {
    if (k->ols) { olsReady(k, c); return; }
    if (k->s2Ok) return;
    if (!k->nData) RT(c, "모델 '%s' 에 예측 구간을 잴 데이터가 없습니다 (불러온 모델은 내보낼 때의 잔차를 씀 — 데이터를 넣었다면 nn.train 뒤에)", k->name);
    prepare(k);
    int n = k->nTrain, ni = NI(k), no = NO(k), L = k->nl - 1, K = k->nMem;
    double *sum = jb_calloc(sizeof(double) * (size_t)k->nData * no); int *cnt = jb_calloc(sizeof(int) * (size_t)k->nData);
    unsigned char *in = jb_alloc((size_t)k->nData + 1);
    for (int m = 0; m < K; m++) {
        memset(in, 0, (size_t)k->nData);
        for (int i = 0; i < n; i++) in[k->boot[(size_t)m * n + i]] = 1;
        for (int q = 0; q < n; q++) { int r = k->perm[q]; if (in[r]) continue; forwardN(k->mem[m], k->Xn + (size_t)r * ni); for (int j = 0; j < no; j++) sum[(size_t)r * no + j] += k->mem[m]->a[L][j]; cnt[r]++; }
    }
    int used = 0; double *vb = jb_calloc(sizeof(double) * (size_t)no); for (int j = 0; j < no; j++) k->s2[j] = 0;
    for (int q = 0; q < n; q++) {
        int r = k->perm[q]; if (!cnt[r]) continue; used++;
        fwd(k, k->Xn + (size_t)r * ni);   /* 그 자리의 구성원 사이 분산 */
        for (int j = 0; j < no; j++) { double p = sum[(size_t)r * no + j] / cnt[r] * ysOf(k, j) + (yNorm(k) ? k->ym[j] : 0), e = k->Y[(size_t)r * no + j] - p; k->s2[j] += e * e; vb[j] += k->ev[j] * ysOf(k, j) * ysOf(k, j); }
    }
    /* OOB 잔차² 에는 잡음 + 모델 오차가 함께 들어 있음 → 구성원 사이 분산 (모델 오차) 을 빼서 잡음만 (Heskes 1997 · 음수면 잔차의 1 %) */
    if (used) for (int j = 0; j < no; j++) { double e2 = k->s2[j] / used, v = e2 - vb[j] / used; k->s2[j] = v > 0.01 * e2 ? v : 0.01 * e2; }
    else {
        for (int q = 0; q < n; q++) { int r = k->perm[q]; fwd(k, k->Xn + (size_t)r * ni); for (int j = 0; j < no; j++) { double e = k->Y[(size_t)r * no + j] - outRaw(k, j); k->s2[j] += e * e; } }
        if (n) for (int j = 0; j < no; j++) k->s2[j] /= n;
    }
    free(vb); free(sum); free(cnt); free(in); k->s2Ok = 1;
}
static int argmax(const double *p, int n) { int b = 0; for (int j = 1; j < n; j++) if (p[j] > p[b]) b = j; return b; }
static int classOf(Net *k) {   /* 1 부터 (출력 하나 = sigmoid 0 · 1 · linear 반올림) */
    int no = NO(k); const double *p = k->a[k->nl - 1];
    if (no == 1) return k->out == A_LIN ? (int)lround(outRaw(k, 0)) : p[0] >= 0.5;
    return argmax(p, no) + 1;
}
/* 줄 묶음의 지표 (원래 단위의 X · Y · 줄 번호) — 회귀 지표는 출력마다 계산해 평균 · 구간 지표는 앙상블 + linear 일 때만 */
typedef struct { double loss, mse, rmse, mae, r2, acc, cov, width; int hasPI; } Res;
static void evalSet(Net *k, const int *rows, int cnt, const double *X, const double *Y, Res *o, Node *c) {
    int no = NO(k), ni = NI(k); memset(o, 0, sizeof *o);
    if (k->ols) olsReady(k, c);
    o->hasPI = hasPI(k);
    double z = 0; if (o->hasPI) { ensureS2(k, c); z = zOf(k); }
    double *se = jb_calloc(sizeof(double) * (size_t)no), *ae = jb_calloc(sizeof(double) * (size_t)no), *sy = jb_calloc(sizeof(double) * (size_t)no), *sy2 = jb_calloc(sizeof(double) * (size_t)no), *yn = jb_alloc(sizeof(double) * (size_t)no);
    int ok = 0, inside = 0;
    for (int q = 0; q < cnt; q++) {
        const double *x = X + (size_t)rows[q] * ni, *y = Y + (size_t)rows[q] * no, *p = k->a[k->nl - 1];
        fwdRaw(k, x);
        for (int j = 0; j < no; j++) yn[j] = yNorm(k) ? (y[j] - k->ym[j]) / k->ys[j] : y[j];
        o->loss += lossOf(k, yn);
        if (k->out == A_SOFT) ok += argmax(p, no) == argmax(y, no);
        else if (k->out == A_SIG) { int all = 1; for (int j = 0; j < no; j++) if ((p[j] >= 0.5) != (y[j] >= 0.5)) all = 0; ok += all; }
        for (int j = 0; j < no; j++) {
            double e = outRaw(k, j) - y[j]; se[j] += e * e; ae[j] += fabs(e); sy[j] += y[j]; sy2[j] += y[j] * y[j];
            if (o->hasPI) { double lo, hi; bounds(k, j, z, &lo, &hi); inside += y[j] >= lo && y[j] <= hi; o->width += hi - lo; }
        }
    }
    o->loss /= cnt; o->acc = (double)ok / cnt;
    for (int j = 0; j < no; j++) {
        double mse = se[j] / cnt, sst = sy2[j] - sy[j] * sy[j] / cnt;
        o->mse += mse; o->rmse += sqrt(mse); o->mae += ae[j] / cnt;
        o->r2 += sst > 1e-300 ? 1 - se[j] / sst : (se[j] < 1e-300 ? 1 : 0);
    }
    o->mse /= no; o->rmse /= no; o->mae /= no; o->r2 /= no;
    if (o->hasPI) { o->cov = (double)inside / ((double)cnt * no); o->width /= (double)cnt * no; }
    free(se); free(ae); free(sy); free(sy2); free(yn);
}
/* 지표 — set: 0 = train · 1 = val · 2 = all */
static double metric(Net *k, const char *name, int set, Node *c) {
    if (!k->nData) RT(c, "모델 '%s' 에 데이터가 없습니다", k->name);
    olsReady(k, c); prepare(k);
    int from = set == 1 ? k->nTrain : 0, to = set == 0 ? k->nTrain : k->nData;
    if (to <= from) RT(c, "모델 '%s' 에 %s 데이터가 없습니다%s", k->name, set == 1 ? "검증" : "배우는", set == 1 ? " — nn.setValidation(\"모델\", 0.2); 로 나누십시오" : "");
    int w = !strcmp(name, "loss") ? 1 : !strcmp(name, "mse") ? 2 : !strcmp(name, "rmse") ? 3 : !strcmp(name, "mae") ? 4 : !strcmp(name, "r2") ? 5 : !strcmp(name, "accuracy") ? 6 : !strcmp(name, "coverage") ? 7 : !strcmp(name, "width") ? 8 : 0;
    if (!w) RT(c, "지표 '%s' 은(는) 없습니다 (loss · mse · rmse · mae · r2 · accuracy · coverage · width)", name);
    if (w == 6 && k->out == A_LIN) RT(c, "accuracy 는 sigmoid · softmax 모델의 지표입니다 (linear 는 mse · rmse · mae · r2)");
    if (w >= 7 && !(k->out == A_LIN && (k->nMem >= 2 || k->ols))) RT(c, "%s 는 예측 구간의 지표라 회귀 (nn.setRegression) 나 linear 모델의 앙상블 (nn.setEnsemble(\"%s\", 5);) 이 필요합니다", name, k->name);
    Res r; evalSet(k, k->perm + from, to - from, k->X, k->Y, &r, c);
    return w == 1 ? r.loss : w == 2 ? r.mse : w == 3 ? r.rmse : w == 4 ? r.mae : w == 5 ? r.r2 : w == 6 ? r.acc : w == 7 ? r.cov : r.width;
}
/* 앙상블 만들기 · 없애기 — 구성원은 모델과 같은 구조 · 새 가중치 (씨앗 난수) · 배운 세대 · 기록은 처음부터 */
static void setEnsemble(Net *k, int K, Node *c) {
    for (int m = 0; m < k->nMem; m++) netFree(k->mem[m]);
    free(k->mem); k->mem = NULL; k->nMem = 0;
    if (K >= 2) {
        k->mem = jb_calloc(sizeof(Net *) * (size_t)K);
        for (int m = 0; m < K; m++) { Net *w = netAlloc(k->name, k->sz, k->nl, k->hid, k->out, c); w->norm = 0; netInit(w); k->mem[m] = w; }
        k->nMem = K;
    }
    k->epochs = 0; k->nH = 0; k->loss = 0; k->valLoss = -1; k->step = 0; k->dirty = 1;
}
/* 겹 모델: 같은 구조 · 설정 (회귀 · 입력 이름 · 묶음 이름 · 나누기도) 의 빈 모델 */
static Net *cloneCfg(Net *k, Node *c) {
    Net *t = netAlloc(k->name, k->sz, k->nl, k->hid, k->out, c);
    t->lr = k->lr; t->l2 = k->l2; t->batch = k->batch; t->norm = k->norm; t->valFrac = k->valFrac; t->patience = k->patience; t->level = k->level; t->split = k->split;
    if (k->ols) { t->ols = 1; t->deg = k->deg; t->inter = k->inter; t->robust = k->robust; t->norm = 0; olsSetup(t); }
    if (k->inName) { t->inName = jb_calloc(sizeof(char *) * (size_t)NI(k)); for (int i = 0; i < NI(k); i++) t->inName[i] = k->inName[i] ? jb_strdup(k->inName[i]) : NULL; }
    for (int g = 0; g < k->nG; g++) groupId(t, k->gName[g]);
    if (!k->ols) { netInit(t); if (k->nMem >= 2) setEnsemble(t, k->nMem, c); }
    return t;
}
static void addRowOf(Net *t, Net *k, int r, Node *c) { int g = t->curG; t->curG = k->G[r]; addRow(t, k->X + (size_t)r * NI(k), k->Y + (size_t)r * NO(k), NO(k), c); t->curG = g; }
/* k 겹 교차 검증 — 원래 모델은 그대로 · 겹마다 같은 구조 · 설정의 새 모델 (정규화 · 안쪽 검증 · 조기 멈춤 · 앙상블도 겹 안에서)
 *   random: 섞어서 k 조각 · group: 묶음째로 k 조각 (섞은 묶음을 줄이 가장 적은 겹에) · time: 순서대로 k + 1 구간 — 겹 f 는 구간 0 ~ f 로 배우고 f + 1 을 잼 */
static Value crossValidate(Net *k, int folds, long long epochs, Node *c) {
    int n = k->nData, lin = k->out == A_LIN, pi = lin && (k->nMem >= 2 || k->ols), mode = splitOf(k);
    if (folds < 2 || folds > 50) RT(c, "겹 수는 2 ~ 50 입니다 (보통 5 · 10)");
    if (mode == 3 && n < 2 * (folds + 1)) RT(c, "모델 '%s' 의 데이터 %d줄로는 시간 순서 %d겹 (구간 %d개 · 구간마다 2줄 이상) 을 만들 수 없습니다", k->name, n, folds, folds + 1);
    if (n < 2 * folds) RT(c, "모델 '%s' 의 데이터 %d줄로는 %d겹으로 나눌 수 없습니다 (겹마다 2줄 이상 · 겹 수를 줄이세요)", k->name, n, folds);
    int *idx = jb_alloc(sizeof(int) * (size_t)n), *fold = jb_alloc(sizeof(int) * (size_t)n), *tr = jb_alloc(sizeof(int) * (size_t)n), *te = jb_alloc(sizeof(int) * (size_t)n);
    for (int i = 0; i < n; i++) idx[i] = i;
    if (mode == 1) shuffle(idx, n);
    else if (mode == 2) {
        int *u, *sl, nu = groupsOf(k, idx, n, &u, &sl);
        if (nu < folds) { free(idx); free(fold); free(tr); free(te); free(u); free(sl); RT(c, "모델 '%s' 의 묶음이 %d개라 %d겹으로 나눌 수 없습니다 (묶음째로 나눔 · 겹 수를 묶음 수 이하로)", k->name, nu, folds); }
        int *ord = jb_alloc(sizeof(int) * (size_t)nu), *cnt = jb_calloc(sizeof(int) * (size_t)nu), *fs = jb_calloc(sizeof(int) * (size_t)folds), *gf = jb_alloc(sizeof(int) * (size_t)nu);
        for (int q = 0; q < n; q++) cnt[sl[q]]++;
        for (int g = 0; g < nu; g++) ord[g] = g;
        shuffle(ord, nu);
        for (int g = 0; g < nu; g++) { int b = 0; for (int f = 1; f < folds; f++) if (fs[f] < fs[b]) b = f; gf[ord[g]] = b; fs[b] += cnt[ord[g]]; }
        for (int q = 0; q < n; q++) fold[q] = gf[sl[q]];
        free(u); free(sl); free(ord); free(cnt); free(fs); free(gf);
    }
    const char *nmL[] = {"r2", "rmse", "mae", "loss", "coverage", "width"}, *nmC[] = {"accuracy", "loss"};
    int nk = lin ? (pi ? 6 : 4) : 2; double val[64][6];
    for (int f = 0; f < folds; f++) {
        int ntr = 0, nte = 0;
        if (mode == 1) { int a = (int)((long long)f * n / folds), b = (int)((long long)(f + 1) * n / folds); for (int i = 0; i < n; i++) { if (i < a || i >= b) tr[ntr++] = idx[i]; else te[nte++] = idx[i]; } }
        else if (mode == 2) { for (int i = 0; i < n; i++) { if (fold[i] == f) te[nte++] = i; else tr[ntr++] = i; } }
        else { int b1 = (int)((long long)(f + 1) * n / (folds + 1)), b2 = (int)((long long)(f + 2) * n / (folds + 1)); for (int i = 0; i < b2; i++) { if (i < b1) tr[ntr++] = i; else te[nte++] = i; } }
        Net *t = cloneCfg(k, c);
        for (int i = 0; i < ntr; i++) addRowOf(t, k, tr[i], c);
        train(t, epochs, c);
        Res r; evalSet(t, te, nte, k->X, k->Y, &r, c);
        if (lin) { val[f][0] = r.r2; val[f][1] = r.rmse; val[f][2] = r.mae; val[f][3] = r.loss; val[f][4] = r.cov; val[f][5] = r.width; }
        else { val[f][0] = r.acc; val[f][1] = r.loss; }
        netFree(t);
    }
    free(fold); free(tr); free(te);
    free(idx);
    Value out = v_list(1), per = v_list(1);
    Value p0 = v_list(1); list_push(p0.u.l, v_str("folds")); list_push(p0.u.l, v_num(folds)); list_push(out.u.l, p0);
    for (int q = 0; q < nk; q++) {
        double s = 0, s2 = 0; for (int f = 0; f < folds; f++) s += val[f][q]; s /= folds;
        for (int f = 0; f < folds; f++) s2 += (val[f][q] - s) * (val[f][q] - s); s2 = sqrt(s2 / (folds - 1));
        const char *nm = lin ? nmL[q] : nmC[q]; char sd[32]; snprintf(sd, sizeof sd, "%sSd", nm);
        Value p = v_list(1); list_push(p.u.l, v_str(nm)); list_push(p.u.l, v_num(s)); list_push(out.u.l, p);
        Value d = v_list(1); list_push(d.u.l, v_str(sd)); list_push(d.u.l, v_num(s2)); list_push(out.u.l, d);
    }
    for (int f = 0; f < folds; f++) {
        Value row = v_list(1);
        for (int q = 0; q < nk; q++) { Value p = v_list(1); list_push(p.u.l, v_str(lin ? nmL[q] : nmC[q])); list_push(p.u.l, v_num(val[f][q])); list_push(row.u.l, p); }
        list_push(per.u.l, row);
    }
    Value pf = v_list(1); list_push(pf.u.l, v_str("perFold")); list_push(pf.u.l, per); list_push(out.u.l, pf);
    return out;
}

/* 순열 중요도: 입력 열 하나의 값만 줄끼리 섞었을 때 오차가 얼마나 늘어나는가 (linear = MSE · 분류 = 손실) — 반복 평균 · 표준편차
 *   그 열이 쓸모없으면 0 근처 · 클수록 모델이 그 열에 기댐 (상관이 큰 열끼리는 서로 나눠 가져 작게 나올 수 있음) */
static Value importance(Net *k, int set, int reps, Node *c) {
    if (!k->nData) RT(c, "모델 '%s' 에 데이터가 없습니다", k->name);
    if (reps < 1 || reps > 100) RT(c, "반복 수는 1 ~ 100 입니다 (보통 5 ~ 20)");
    olsReady(k, c); prepare(k);
    int from = set == 1 ? k->nTrain : 0, to = set == 0 ? k->nTrain : k->nData, cnt = to - from, ni = NI(k), lin = k->out == A_LIN;
    if (cnt < 2) RT(c, "모델 '%s' 에 %s 데이터가 2줄 이상 있어야 합니다", k->name, set == 1 ? "검증" : "잴");
    const int *rows = k->perm + from; Res r; evalSet(k, rows, cnt, k->X, k->Y, &r, c); double base = lin ? r.mse : r.loss;
    double *X2 = jb_alloc(sizeof(double) * (size_t)k->nData * ni); int *ix = jb_alloc(sizeof(int) * (size_t)cnt);
    Value names = v_list(0), inc = v_list(0), sd = v_list(0); char b[80];
    for (int j = 0; j < ni; j++) {
        double s1 = 0, s2 = 0;
        for (int q = 0; q < reps; q++) {
            memcpy(X2, k->X, sizeof(double) * (size_t)k->nData * ni);
            for (int i = 0; i < cnt; i++) ix[i] = rows[i];
            shuffle(ix, cnt);
            for (int i = 0; i < cnt; i++) X2[(size_t)rows[i] * ni + j] = k->X[(size_t)ix[i] * ni + j];
            Res t; evalSet(k, rows, cnt, X2, k->Y, &t, c); double d = (lin ? t.mse : t.loss) - base; s1 += d; s2 += d * d;
        }
        double m = s1 / reps, v = reps > 1 ? (s2 - reps * m * m) / (reps - 1) : 0;
        list_push(names.u.l, v_str(inNameOf(k, j, b, sizeof b))); list_push(inc.u.l, v_num(m)); list_push(sd.u.l, v_num(v > 0 ? sqrt(v) : 0));
    }
    free(X2); free(ix);
    Value out = v_list(1); kv(out, "base", v_num(base)); kv(out, "names", names); kv(out, "increase", inc); kv(out, "sd", sd);
    return out;
}

/* ---- CSV ---- */
typedef struct { int n; char **v; } Row;
typedef struct { int nr; Row *r; char sep; } Csv;
static void csvFree(Csv *t) { for (int i = 0; i < t->nr; i++) { for (int j = 0; j < t->r[i].n; j++) free(t->r[i].v[j]); free(t->r[i].v); } free(t->r); }
static void csvParse(const char *s, Csv *t) {   /* 구분자: 첫 줄에서 , ; 탭 중 가장 많은 것 · "…" 안의 구분자 · 줄바꿈 · "" (따옴표) · 빈 줄은 건너뜀 */
    memset(t, 0, sizeof *t);
    int nc = 0, ns = 0, nt = 0, q = 0;
    for (const char *p = s; *p && (q || (*p != '\n' && *p != '\r')); p++) { if (*p == '"') q = !q; else if (!q) { nc += *p == ','; ns += *p == ';'; nt += *p == '\t'; } }
    t->sep = nt > nc && nt >= ns ? '\t' : ns > nc ? ';' : ',';
    if (!strncmp(s, "\xEF\xBB\xBF", 3)) s += 3;   /* UTF-8 BOM */
    int cap = 0; Row cur = {0}; int rcap = 0; size_t fl = 0, fcap = 64; char *f = jb_alloc(fcap); q = 0; int any = 0;
    for (const char *p = s; ; p++) {
        char ch = *p; int end = !ch;
        if (!end && q) { if (ch == '"') { if (p[1] == '"') { p++; } else { q = 0; continue; } } else { if (fl + 2 > fcap) f = jb_realloc(f, fcap *= 2); f[fl++] = ch; continue; } }
        if (!end && ch == '"') { q = 1; any = 1; continue; }
        if (end || ch == t->sep || ch == '\n' || ch == '\r') {
            f[fl] = 0;
            if (cur.n == rcap) { rcap = rcap ? rcap * 2 : 8; cur.v = jb_realloc(cur.v, sizeof(char *) * (size_t)rcap); }
            cur.v[cur.n++] = jb_strdup(f); if (fl) any = 1; fl = 0;
            if (end || ch == '\n' || ch == '\r') {
                if (ch == '\r' && p[1] == '\n') p++;
                if (any || cur.n > 1) { if (t->nr == cap) { cap = cap ? cap * 2 : 64; t->r = jb_realloc(t->r, sizeof(Row) * (size_t)cap); } t->r[t->nr++] = cur; }
                else { for (int j = 0; j < cur.n; j++) free(cur.v[j]); free(cur.v); }
                memset(&cur, 0, sizeof cur); rcap = 0; any = 0;
                if (end) break;
            }
            continue;
        }
        if (fl + 2 > fcap) f = jb_realloc(f, fcap *= 2);
        f[fl++] = ch;
    }
    free(f);
}
static int cellNum(const char *s, double *out) {   /* 앞뒤 빈칸 무시 · 빈칸 · NA · nan · 글자가 섞이면 0 */
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    char *e; double v = strtod(s, &e); if (e == s) return 0;
    while (*e == ' ' || *e == '\t') e++;
    if (*e || !isfinite(v)) return 0;
    *out = v; return 1;
}
/* 열 지정 → 0 부터의 열 번호: 번호 (1 부터) 하나 · list · 행렬 · 또는 글자 "temp,pressure" (쉼표로 이은 머리줄 이름 · 이름이 없으면 번호로 읽음) */
static int colName(const Csv *t, const char *nm) {
    if (t->nr) for (int j = 0; j < t->r[0].n; j++) { const char *h = t->r[0].v[j]; while (*h == ' ') h++; size_t L = strlen(h); while (L && h[L - 1] == ' ') L--; if (L == strlen(nm) && !strncmp(h, nm, L)) return j; }
    return -1;
}
static int colsOf(Value v, const Csv *t, int *hdr, int *dst, int max, Node *c, const char *what) {
    int n = 0;
    if (v.k == V_STR) {
        char *s = jb_strdup(v.u.s), *save = NULL;
        for (char *tok = strtok_r(s, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
            while (*tok == ' ') tok++; size_t L = strlen(tok); while (L && tok[L - 1] == ' ') tok[--L] = 0;
            if (!*tok) continue;
            if (n >= max) { free(s); RT(c, "%s 열이 너무 많습니다 (%d개까지)", what, max); }
            int f = colName(t, tok); double d;
            if (f >= 0) *hdr = 1;
            else if (cellNum(tok, &d) && d == floor(d) && d >= 1) f = (int)d - 1;
            else { char m[200]; snprintf(m, sizeof m, "%s", tok); free(s); RT(c, "%s 열 '%s' 이(가) 머리줄에 없습니다", what, m); }
            dst[n++] = f;
        }
        free(s);
        if (!n) RT(c, "%s 열이 비었습니다 (예: \"temp,pressure\" 또는 [1, 2])", what);
        return n;
    }
    n = v.k == V_NUM ? 1 : v.k == V_MAT ? v.u.m->r * v.u.m->c : v.k == V_LIST ? v.u.l->n : -1;
    if (n < 1) RT(c, "%s 열은 번호 (1 부터) · [번호, …] · \"열 이름,열 이름\" 입니다", what);
    if (n > max) RT(c, "%s 열이 너무 많습니다 (%d개까지)", what, max);
    for (int i = 0; i < n; i++) {
        Value e = v.k == V_NUM ? v : v.k == V_MAT ? v_num(v.u.m->d[i]) : v.u.l->items[i];
        if (e.k == V_STR) { int f = colName(t, e.u.s); if (f < 0) RT(c, "%s 열 '%s' 이(가) 머리줄에 없습니다", what, e.u.s); *hdr = 1; dst[i] = f; }
        else if (e.k == V_NUM) { if (e.u.n != floor(e.u.n) || e.u.n < 1) RT(c, "%s 열 번호 %g 은(는) 1 이상의 정수입니다", what, e.u.n); dst[i] = (int)e.u.n - 1; }
        else RT(c, "%s 열은 번호 또는 열 이름입니다", what);
    }
    return n;
}
static int csvHeader(const Csv *t, const int *cols, int nc, int hdr) {   /* 머리줄: 열 이름을 썼거나 첫 줄의 고른 칸이 숫자가 아니면 */
    if (hdr) return 1; if (!t->nr) return 0;
    double d; for (int i = 0; i < nc; i++) if (cols[i] < t->r[0].n && *t->r[0].v[cols[i]] && !cellNum(t->r[0].v[cols[i]], &d)) return 1;
    return 0;
}
static void csvLoad(Csv *t, Node *c, Env *env, Node *pathArg) {
    char *raw = evs(pathArg, env), *path = path_resolve(raw, c->file);
    const char *txt = path ? rt_read_text(path) : NULL;
    if (!txt) { char m[600]; snprintf(m, sizeof m, "%s", path ? path : raw); free(raw); free(path); RT(pathArg, "프로젝트에 '%s' 파일이 없습니다", m); }
    csvParse(txt, t); free(raw); free(path);
}
static void loadCsv(Net *k, Node *c, Env *env) {
    Csv t; csvLoad(&t, c, env, c->args.v[1]);
    int ni = NI(k), no = NO(k), hdr = 0, ic[NN_MAX_WIDTH], oc[NN_MAX_WIDTH];
    Value vi = ev(c->args.v[2], env), vo = ev(c->args.v[3], env);
    int nI = colsOf(vi, &t, &hdr, ic, NN_MAX_WIDTH, c->args.v[2], "입력"), nO = colsOf(vo, &t, &hdr, oc, NN_MAX_WIDTH, c->args.v[3], "정답");
    v_free(&vi); v_free(&vo);
    if (nI != ni) { csvFree(&t); RT(c->args.v[2], "모델 '%s' 의 입력은 %d개인데 입력 열은 %d개입니다", k->name, ni, nI); }
    if (nO != no && !(nO == 1 && k->out == A_SOFT)) { csvFree(&t); RT(c->args.v[3], "모델 '%s' 의 출력은 %d개인데 정답 열은 %d개입니다%s", k->name, no, nO, k->out == A_SOFT ? " (softmax 는 번호 열 하나도 됨)" : ""); }
    int gc = -1;
    if (k->gCol) { Value vg = v_str(k->gCol); int gcs[2]; int ng = colsOf(vg, &t, &hdr, gcs, 1, c, "묶음"); v_free(&vg); (void)ng; gc = gcs[0]; }
    int h0 = csvHeader(&t, ic, nI, hdr) || csvHeader(&t, oc, nO, hdr), added = 0, skipped = 0, g0 = k->curG;
    if (h0) {   /* 머리줄의 입력 이름 → 회귀의 항 이름 · 중요도 이름 */
        if (!k->inName) k->inName = jb_calloc(sizeof(char *) * (size_t)ni);
        for (int i = 0; i < ni; i++) if (ic[i] < t.r[0].n) { const char *h = t.r[0].v[ic[i]]; while (*h == ' ') h++; size_t L = strlen(h); while (L && h[L - 1] == ' ') L--; if (L) { free(k->inName[i]); k->inName[i] = jb_alloc(L + 1); memcpy(k->inName[i], h, L); k->inName[i][L] = 0; } }
    }
    double *x = jb_alloc(sizeof(double) * (size_t)ni), *y = jb_alloc(sizeof(double) * (size_t)(nO > no ? nO : no));
    for (int r = h0; r < t.nr; r++) {
        int ok = 1; Row *R = &t.r[r];
        for (int i = 0; ok && i < nI; i++) ok = ic[i] < R->n && cellNum(R->v[ic[i]], &x[i]);
        for (int j = 0; ok && j < nO; j++) ok = oc[j] < R->n && cellNum(R->v[oc[j]], &y[j]);
        if (ok && gc >= 0) { const char *g = gc < R->n ? R->v[gc] : ""; while (*g == ' ') g++; ok = *g != 0; if (ok) k->curG = groupId(k, g); }
        if (!ok) { skipped++; continue; }
        addRow(k, x, y, nO, c); added++;
    }
    k->curG = g0;
    free(x); free(y); csvFree(&t);
    if (skipped) { printf("⚠ nn.loadCsv: %d줄 넣음 · %d줄은 빈칸이나 숫자가 아닌 칸이 있어 건너뜀\n", added, skipped); fflush(stdout); }
    rt_sys("📊 Neuron '%s' ← CSV %d줄", k->name, added);
}
typedef struct { char *s; size_t n, cap; } Buf;
static void bput(Buf *b, const char *t) { size_t L = strlen(t); if (b->n + L + 1 > b->cap) { b->cap = (b->n + L + 1) * 2; b->s = jb_realloc(b->s, b->cap); } memcpy(b->s + b->n, t, L + 1); b->n += L; }
static void bnum(Buf *b, double v) { char t[40]; snprintf(t, sizeof t, "%.17g", v); bput(b, t); }
static void bcell(Buf *b, const char *v) {   /* 쉼표 · 따옴표 · 줄바꿈이 있으면 "…" */
    if (!strpbrk(v, ",\"\n\r")) { bput(b, v); return; }
    bput(b, "\""); for (const char *p = v; *p; p++) { char t[3] = {*p, 0, 0}; if (*p == '"') t[1] = '"'; bput(b, t); } bput(b, "\"");
}
static void predictCsv(Net *k, Node *c, Env *env) {
    Csv t; csvLoad(&t, c, env, c->args.v[1]);
    int ni = NI(k), no = NO(k), hdr = 0, ic[NN_MAX_WIDTH];
    Value vi = ev(c->args.v[2], env); int nI = colsOf(vi, &t, &hdr, ic, NN_MAX_WIDTH, c->args.v[2], "입력"); v_free(&vi);
    if (nI != ni) { csvFree(&t); RT(c->args.v[2], "모델 '%s' 의 입력은 %d개인데 입력 열은 %d개입니다", k->name, ni, nI); }
    int h0 = csvHeader(&t, ic, nI, hdr), w = 0; for (int r = 0; r < t.nr; r++) if (t.r[r].n > w) w = t.r[r].n;
    if (k->ols) olsReady(k, c);
    int pi = hasPI(k); double z = 0;   /* 회귀 · 앙상블 + linear: pred_lo · pred_hi (예측 구간) 도 */
    if (pi) { ensureS2(k, c); z = zOf(k); }
    Buf b = {0}; double *x = jb_alloc(sizeof(double) * (size_t)ni); char nb[96];
    for (int r = 0; r < t.nr; r++) {
        Row *R = &t.r[r];
        for (int j = 0; j < w; j++) { if (j) bput(&b, ","); if (j < R->n) bcell(&b, R->v[j]); }
        if (r < h0) { for (int j = 0; j < no; j++) { char pn[16]; if (no == 1) snprintf(pn, sizeof pn, "pred"); else snprintf(pn, sizeof pn, "pred%d", j + 1); snprintf(nb, sizeof nb, pi ? ",%s,%s_lo,%s_hi" : ",%s", pn, pn, pn); bput(&b, nb); } }
        else {
            int ok = 1; for (int i = 0; ok && i < nI; i++) ok = ic[i] < R->n && cellNum(R->v[ic[i]], &x[i]);
            if (ok) fwdRaw(k, x);
            for (int j = 0; j < no; j++) {
                if (!ok) { bput(&b, pi ? ",,," : ","); continue; }
                if (pi) { double lo, hi; bounds(k, j, z, &lo, &hi); snprintf(nb, sizeof nb, ",%.10g,%.10g,%.10g", outRaw(k, j), lo, hi); }
                else snprintf(nb, sizeof nb, ",%.10g", outRaw(k, j));
                bput(&b, nb);
            }
        }
        bput(&b, "\n");
    }
    free(x); csvFree(&t);
    char *raw = evs(c->args.v[3], env), *path = path_resolve(raw, c->file);
    int ok = path && rt_write_text(path, b.s ? b.s : "");
    free(b.s);
    if (!ok) { char m[600]; snprintf(m, sizeof m, "%s", raw); free(raw); free(path); RT(c->args.v[3], "nn.predictCsv 로 쓸 수 없는 경로입니다 — 코드 (.jb · .jbl) · project.jbs · 라이브러리 (.jbx) 는 안 됨 (받은 값: \"%s\")", m); }
    free(raw); free(path);
}

/* ---- 내보내기 · 불러오기 (판 2) ----
 *   ["jbnn", 2, [층 크기], 숨은 활성화, 출력 활성화, 속도, 배치, 세대, [[W…], …], [[B…], …], 정규화, 통계 있음, [입력 평균], [입력 표준편차], [출력 평균], [출력 표준편차]]
 *   판 1 (정규화 칸 없음) 도 읽음 */
static void bvec(Buf *b, const double *v, int n) { bput(b, "["); for (int i = 0; i < n; i++) { if (i) bput(b, ", "); bnum(b, v[i]); } bput(b, "]"); }
static char *exportText(Net *k) {
    Buf b = {0}; char t[160];
    bput(&b, "[\"jbnn\", 3, [");
    for (int l = 0; l < k->nl; l++) { snprintf(t, sizeof t, "%s%d", l ? ", " : "", k->sz[l]); bput(&b, t); }
    snprintf(t, sizeof t, "], \"%s\", \"%s\", ", ACT_NAME[k->hid], ACT_NAME[k->out]); bput(&b, t);
    bnum(&b, k->lr); snprintf(t, sizeof t, ", %d, %lld, [", k->batch, k->epochs); bput(&b, t);
    for (int q = 0; q < 2; q++) {
        if (q) bput(&b, "], [");
        for (int l = 0; l + 1 < k->nl; l++) { if (l) bput(&b, ", "); bvec(&b, q ? k->B[l] : k->W[l], q ? k->sz[l + 1] : k->sz[l + 1] * k->sz[l]); }
    }
    snprintf(t, sizeof t, "], %d, %d, ", k->norm, k->statsOk); bput(&b, t);
    bvec(&b, k->xm, NI(k)); bput(&b, ", "); bvec(&b, k->xs, NI(k)); bput(&b, ", "); bvec(&b, k->ym, NO(k)); bput(&b, ", "); bvec(&b, k->ys, NO(k));
    bput(&b, ", "); bnum(&b, k->level); bput(&b, ", [");   /* 판 3: 구간 수준 · 구성원 [[W…], [B…]] · OOB 잔차 분산 · 있음 */
    for (int m = 0; m < k->nMem; m++) {
        Net *w = k->mem[m]; bput(&b, m ? ", [[" : "[[");
        for (int q = 0; q < 2; q++) { if (q) bput(&b, "], ["); for (int l = 0; l + 1 < k->nl; l++) { if (l) bput(&b, ", "); bvec(&b, q ? w->B[l] : w->W[l], q ? k->sz[l + 1] : k->sz[l + 1] * k->sz[l]); } }
        bput(&b, "]]");
    }
    bput(&b, "], "); bvec(&b, k->s2, NO(k)); snprintf(t, sizeof t, ", %d]", k->s2Ok); bput(&b, t);
    return b.s;
}
/* 회귀 내보내기: ["jbols", 1, 입력 수, 차수, 교호작용, robust, [입력 이름], [β], [C], [V], σ², RSS, TSS, 자유도, F, F 의 p, 로그 가능도, 맞춘 줄 수, 구간 수준] */
static char *exportOls(Net *k) {
    Buf b = {0}; char t[160]; int p = k->np, ni = NI(k);
    snprintf(t, sizeof t, "[\"jbols\", 1, %d, %d, %d, %d, [", ni, k->deg, k->inter, k->robust); bput(&b, t);
    for (int i = 0; i < ni; i++) { char nb[80]; const char *nm = inNameOf(k, i, nb, sizeof nb); if (i) bput(&b, ", "); bput(&b, "\""); for (const char *q = nm; *q; q++) { char e[3] = {*q, 0, 0}; if (*q == '"' || *q == '\\') { e[0] = '\\'; e[1] = *q; } bput(&b, e); } bput(&b, "\""); }
    bput(&b, "], "); bvec(&b, k->beta, p); bput(&b, ", "); bvec(&b, k->C, p * p); bput(&b, ", "); bvec(&b, k->V, p * p);
    double v[] = {k->s2r, k->rss, k->tss, k->dfr, k->Fv, k->pF, k->llf, (double)k->nFit, k->level};
    for (int i = 0; i < 9; i++) { bput(&b, ", "); if (isfinite(v[i])) bnum(&b, v[i]); else bput(&b, "1e308"); }
    bput(&b, "]"); return b.s;
}
static int vecOf(Value e, double *dst, int n) { if (e.k != V_LIST || e.u.l->n != n) return 0; for (int i = 0; i < n; i++) { if (e.u.l->items[i].k != V_NUM) return 0; dst[i] = e.u.l->items[i].u.n; } return 1; }
static void importText(const char *name, const char *txt, Node *c) {
    Value v; const char *bad = "Neuron 모델 글자가 아닙니다 (nn.exportModel 로 만든 것만 불러옵니다)";
    if (json_parse(txt, &v) <= 0) RT(c, "%s", bad);
    if (v.k == V_LIST && v.u.l->n == 19 && v.u.l->items[0].k == V_STR && !strcmp(v.u.l->items[0].u.s, "jbols")) {   /* 회귀 */
        List *L = v.u.l; int ok = 1; for (int i = 1; i < 19; i++) if (i != 6 && i != 7 && i != 8 && i != 9 && L->items[i].k != V_NUM) ok = 0;
        int ni = ok ? (int)L->items[2].u.n : 0, deg = ok ? (int)L->items[3].u.n : 0, inter = ok && L->items[4].u.n != 0;
        if (!ok || ni < 1 || ni > 256 || deg < 1 || deg > 5 || olsTerms(ni, deg, inter) > 256 || L->items[6].k != V_LIST || L->items[6].u.l->n != ni) { v_free(&v); RT(c, "%s", bad); }
        int sz[2] = {ni, 1}; Net *k = netAlloc(name, sz, 2, A_TANH, A_LIN, c);
        k->ols = 1; k->deg = deg; k->inter = inter; k->robust = L->items[5].u.n != 0; k->norm = 0; olsSetup(k);
        int p = k->np; ok = vecOf(L->items[7], k->beta, p) && vecOf(L->items[8], k->C, p * p) && vecOf(L->items[9], k->V, p * p);
        k->inName = jb_calloc(sizeof(char *) * (size_t)ni);
        for (int i = 0; ok && i < ni; i++) { Value e = L->items[6].u.l->items[i]; if (e.k != V_STR) ok = 0; else k->inName[i] = jb_strdup(e.u.s); }
        if (!ok) { netFree(k); v_free(&v); RT(c, "%s (회귀 계수 수가 맞지 않음)", bad); }
        k->s2r = L->items[10].u.n; k->rss = L->items[11].u.n; k->tss = L->items[12].u.n; k->dfr = L->items[13].u.n; k->Fv = L->items[14].u.n; k->pF = L->items[15].u.n; k->llf = L->items[16].u.n; k->nFit = (int)L->items[17].u.n;
        if (L->items[18].u.n > 0 && L->items[18].u.n < 1) k->level = L->items[18].u.n;
        k->s2[0] = k->s2r; k->s2Ok = 1; k->olsOk = 1; k->dirty = 0; k->epochs = 1;
        v_free(&v); netPut(k); return;
    }
    List *L = v.k == V_LIST ? v.u.l : NULL; int ver = L && L->n >= 2 && L->items[1].k == V_NUM ? (int)L->items[1].u.n : 0;
    if (!L || L->items[0].k != V_STR || strcmp(L->items[0].u.s, "jbnn") || !((ver == 1 && L->n == 10) || (ver == 2 && L->n == 16) || (ver == 3 && L->n == 20))
        || L->items[2].k != V_LIST || L->items[3].k != V_STR || L->items[4].k != V_STR || L->items[8].k != V_LIST || L->items[9].k != V_LIST) { v_free(&v); RT(c, "%s", bad); }
    int sz[NN_MAX_LAYERS], nl = L->items[2].u.l->n; if (nl > NN_MAX_LAYERS) nl = NN_MAX_LAYERS + 1;
    for (int l = 0; l < nl && l < NN_MAX_LAYERS; l++) { Value e = L->items[2].u.l->items[l]; sz[l] = e.k == V_NUM ? (int)e.u.n : 0; }
    Net *k = netAlloc(name, sz, nl, actOf(L->items[3].u.s, 1, c), actOf(L->items[4].u.s, 0, c), c);
    if (L->items[5].k == V_NUM && L->items[5].u.n > 0) k->lr = L->items[5].u.n;
    if (L->items[6].k == V_NUM && L->items[6].u.n >= 1) k->batch = (int)L->items[6].u.n;
    if (L->items[7].k == V_NUM) k->epochs = (long long)L->items[7].u.n;
    int ok = 1;
    for (int q = 0; ok && q < 2; q++) {
        List *P = L->items[8 + q].u.l; ok = P->n == nl - 1;
        for (int l = 0; ok && l + 1 < nl; l++) ok = vecOf(P->items[l], q ? k->B[l] : k->W[l], q ? sz[l + 1] : sz[l + 1] * sz[l]);
    }
    if (ok && ver >= 2) {
        k->norm = L->items[10].k == V_NUM && L->items[10].u.n != 0; k->statsOk = L->items[11].k == V_NUM && L->items[11].u.n != 0;
        ok = vecOf(L->items[12], k->xm, sz[0]) && vecOf(L->items[13], k->xs, sz[0]) && vecOf(L->items[14], k->ym, sz[nl - 1]) && vecOf(L->items[15], k->ys, sz[nl - 1]);
    } else if (ok) { k->norm = 0; }   /* 판 1 = 정규화 없이 배운 모델 */
    if (ok && ver == 3) {
        if (L->items[16].k == V_NUM && L->items[16].u.n > 0 && L->items[16].u.n < 1) k->level = L->items[16].u.n;
        ok = L->items[17].k == V_LIST && vecOf(L->items[18], k->s2, sz[nl - 1]);
        int K = ok ? L->items[17].u.l->n : 0;
        if (ok && K >= 2) {
            long long ep = k->epochs; setEnsemble(k, K, c); k->epochs = ep;
            for (int m = 0; ok && m < K; m++) {
                Value e = L->items[17].u.l->items[m]; ok = e.k == V_LIST && e.u.l->n == 2;
                for (int q = 0; ok && q < 2; q++) {
                    Value P = e.u.l->items[q]; ok = P.k == V_LIST && P.u.l->n == nl - 1;
                    for (int l = 0; ok && l + 1 < nl; l++) ok = vecOf(P.u.l->items[l], q ? k->mem[m]->B[l] : k->mem[m]->W[l], q ? sz[l + 1] : sz[l + 1] * sz[l]);
                }
            }
        }
        k->s2Ok = ok && L->items[19].k == V_NUM && L->items[19].u.n != 0;
    }
    if (!ok) { netFree(k); v_free(&v); RT(c, "%s (가중치 · 통계 수가 층 크기와 맞지 않음)", bad); }
    if (k->epochs > 0 && k->norm) k->statsOk = 1;   /* 배운 모델의 통계는 고정 */
    v_free(&v); netPut(k);
}

/* ---- 명령 ---- */
static void putAs(Node *c, Env *env, Value v) { Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = v; }
int nn_stmt(Node *c, Env *env, int *st) {
    (void)st; const char *n = c->name;
    if (!strcmp(n, "setSeed")) { seed((long long)evn(c->args.v[0], env)); return 1; }
    char *nm = evs(c->args.v[0], env);
    if (!*nm || strlen(nm) > 64) { free(nm); RT(c->args.v[0], "모델 이름은 1 ~ 64 글자입니다"); }
    if (!strcmp(n, "setModel")) {
        Value s = ev(c->args.v[1], env); int sz[NN_MAX_LAYERS];
        int nl = numsOf(s, NULL, -1, c->args.v[1], "층 크기");
        if (nl > NN_MAX_LAYERS) { v_free(&s); free(nm); RT(c->args.v[1], "층은 %d개까지입니다 (받은 것: %d개)", NN_MAX_LAYERS, nl); }
        double t[NN_MAX_LAYERS]; numsOf(s, t, -1, c->args.v[1], "층 크기"); v_free(&s);
        for (int l = 0; l < nl; l++) { if (t[l] != floor(t[l])) { free(nm); RT(c->args.v[1], "층 크기는 정수입니다 (%d번째: %g)", l + 1, t[l]); } sz[l] = (int)t[l]; }
        char *h = evs(c->args.v[2], env), *o = evs(c->args.v[3], env);
        int ha = actOf(h, 1, c->args.v[2]), oa = actOf(o, 0, c->args.v[3]); free(h); free(o);
        Net *k = netAlloc(nm, sz, nl, ha, oa, c); free(nm); netInit(k); netPut(k); return 1;
    }
    if (!strcmp(n, "setRegression")) {   /* nn.setRegression("m", 입력 수, 차수) — 최소 제곱 회귀 (출력 하나) */
        double a = evn(c->args.v[1], env), d = evn(c->args.v[2], env);
        if (a != floor(a) || a < 1 || a > 256) { free(nm); RT(c->args.v[1], "입력 수는 1 ~ 256 의 정수입니다"); }
        if (d != floor(d) || d < 1 || d > 5) { free(nm); RT(c->args.v[2], "차수는 1 ~ 5 입니다 (1 = 직선 · 2 = 2차 곡선 (꼭짓점이 있는 모양) · 3 = 3차)"); }
        if (olsTerms((int)a, (int)d, 0) > 256) { free(nm); RT(c, "항이 너무 많습니다 (입력 × 차수 + 1 ≤ 256)"); }
        int sz[2] = {(int)a, 1}; Net *k = netAlloc(nm, sz, 2, A_TANH, A_LIN, c); free(nm);
        k->ols = 1; k->deg = (int)d; k->norm = 0; olsSetup(k); netPut(k); return 1;
    }
    if (!strcmp(n, "importModel")) { char *s = evs(c->args.v[1], env); importText(nm, s, c); free(s); free(nm); return 1; }
    if (!strcmp(n, "removeModel")) { netDrop(nm); free(nm); return 1; }
    Net *k = netOf(nm, c); free(nm);
    if (k->ols && (!strcmp(n, "setLearnRate") || !strcmp(n, "setBatch") || !strcmp(n, "setL2") || !strcmp(n, "setEarlyStop") || !strcmp(n, "setEnsemble") || !strcmp(n, "setNormalize")))
        RT(c, "'%s' 은(는) 회귀 '%s' 에 쓰지 않습니다 — 회귀는 세대 없이 한 번에 맞춤 (최소 제곱) · 구간은 t 분포로 (앙상블 필요 없음)", n, k->name);
    if (k->ols && (!strcmp(n, "predict") || !strcmp(n, "predictInterval") || !strcmp(n, "meanInterval") || !strcmp(n, "predictCsv") || !strcmp(n, "summary") || !strcmp(n, "optimum") || !strcmp(n, "exportModel"))) olsReady(k, c);
    if (!strcmp(n, "setInteraction") || !strcmp(n, "setRobust")) {
        if (!k->ols) RT(c, "nn.%s 은(는) 회귀 (nn.setRegression) 에 씁니다", n);
        int on = evn(c->args.v[1], env) != 0;
        if (n[3] == 'I') { if (on && olsTerms(NI(k), k->deg, 1) > 256) RT(c, "교호작용 항까지 256개를 넘습니다"); k->inter = on; olsSetup(k); }
        else { k->robust = on; k->olsOk = 0; k->dirty = 1; }
        return 1;
    }
    if (!strcmp(n, "setSplit")) {
        char *m = evs(c->args.v[1], env); int v = !strcmp(m, "auto") ? 0 : !strcmp(m, "random") ? 1 : !strcmp(m, "group") ? 2 : !strcmp(m, "time") ? 3 : -1; free(m);
        if (v < 0) RT(c->args.v[1], "나누기는 \"random\" · \"group\" (같은 묶음은 한쪽에만) · \"time\" (넣은 순서 = 시간) · \"auto\" (묶음이 있으면 group) 입니다");
        k->split = v; k->dirty = 1; return 1;
    }
    if (!strcmp(n, "setGroup")) {   /* 뒤따르는 nn.addData 의 묶음 ("" = 없음) */
        Value v = ev(c->args.v[1], env); char t[64];
        if (v.k == V_STR) { k->curG = *v.u.s ? groupId(k, v.u.s) : -1; }
        else if (v.k == V_NUM) { snprintf(t, sizeof t, "%.15g", v.u.n); k->curG = groupId(k, t); }
        else { v_free(&v); RT(c->args.v[1], "묶음은 글자나 숫자입니다 (예: \"밭A\" · 3)"); }
        v_free(&v); return 1;
    }
    if (!strcmp(n, "setGroupColumn")) {   /* nn.loadCsv 가 이 열을 묶음으로 읽음 ("" = 끔) */
        Value v = ev(c->args.v[1], env); char t[64];
        free(k->gCol); k->gCol = NULL;
        if (v.k == V_STR) { if (*v.u.s) k->gCol = jb_strdup(v.u.s); }
        else if (v.k == V_NUM && v.u.n == floor(v.u.n) && v.u.n >= 1) { snprintf(t, sizeof t, "%d", (int)v.u.n); k->gCol = jb_strdup(t); }
        else { v_free(&v); RT(c->args.v[1], "묶음 열은 열 이름이나 번호 (1 부터) 입니다"); }
        v_free(&v); return 1;
    }
    if (!strcmp(n, "summary")) { if (!k->ols) RT(c, "nn.summary 는 회귀 (nn.setRegression) 의 결과입니다 — 신경망은 nn.metric · nn.crossValidate · nn.importance 로 보십시오"); putAs(c, env, olsSummary(k)); return 1; }
    if (!strcmp(n, "optimum")) { char *in = evs(c->args.v[1], env); Value r = olsOptimum(k, in, c); free(in); putAs(c, env, r); return 1; }
    if (!strcmp(n, "importance")) {
        char *s = evs(c->args.v[1], env); int set = !strcmp(s, "train") ? 0 : !strcmp(s, "val") ? 1 : !strcmp(s, "all") ? 2 : -1; free(s);
        if (set < 0) RT(c->args.v[1], "잴 데이터는 \"train\" · \"val\" · \"all\" 입니다");
        double r = evn(c->args.v[2], env); putAs(c, env, importance(k, set, (int)r, c)); return 1;
    }
    if (!strcmp(n, "addData")) {
        int ni = NI(k), no = NO(k); double *x = jb_alloc(sizeof(double) * (size_t)ni), *y = jb_alloc(sizeof(double) * (size_t)no);
        inputOf(k, c->args.v[1], env, x);
        Value v = ev(c->args.v[2], env); int got = numsOf(v, NULL, -1, c->args.v[2], "정답");
        if (got != no && !(got == 1 && k->out == A_SOFT)) { v_free(&v); free(x); free(y); RT(c->args.v[2], "모델 '%s' 의 정답은 숫자 %d개입니다%s (받은 것: %d개)", k->name, no, k->out == A_SOFT ? " 또는 번호 하나" : "", got); }
        numsOf(v, y, got, c->args.v[2], "정답"); v_free(&v);
        addRow(k, x, y, got, c->args.v[2]); free(x); free(y); return 1;
    }
    if (!strcmp(n, "loadCsv")) { loadCsv(k, c, env); return 1; }
    if (!strcmp(n, "predictCsv")) { predictCsv(k, c, env); return 1; }
    if (!strcmp(n, "clearData")) { k->nData = 0; k->dirty = 1; return 1; }
    if (!strcmp(n, "setLearnRate")) { double r = evn(c->args.v[1], env); if (!(r > 0 && r <= 10)) RT(c->args.v[1], "배우는 속도는 0 보다 크고 10 이하입니다 (보통 0.001 ~ 0.1)"); k->lr = r; return 1; }
    if (!strcmp(n, "setBatch")) { double b = evn(c->args.v[1], env); if (b < 1 || b > 1e6) RT(c->args.v[1], "배치 크기는 1 이상입니다"); k->batch = (int)b; return 1; }
    if (!strcmp(n, "setNormalize")) {
        int on = evn(c->args.v[1], env) != 0;
        if (k->epochs > 0 && on != k->norm) RT(c, "모델 '%s' 은(는) 이미 배우기 시작해서 정규화를 바꿀 수 없습니다 — nn.setModel 바로 뒤에 쓰십시오", k->name);
        k->norm = on; k->statsOk = 0; k->dirty = 1;
        if (!on) { for (int i = 0; i < NI(k); i++) { k->xm[i] = 0; k->xs[i] = 1; } for (int j = 0; j < NO(k); j++) { k->ym[j] = 0; k->ys[j] = 1; } }
        return 1;
    }
    if (!strcmp(n, "setValidation")) { double f = evn(c->args.v[1], env); if (!(f >= 0 && f <= 0.9)) RT(c->args.v[1], "검증 비율은 0 ~ 0.9 입니다 (보통 0.2)"); if (k->epochs > 0 && k->statsOk && f != k->valFrac) printf("⚠ nn.setValidation: 모델 '%s' 은(는) 이미 배워서 정규화 통계는 그대로입니다 (처음 나눈 배우는 줄로 정함)\n", k->name); k->valFrac = f; k->dirty = 1; return 1; }
    if (!strcmp(n, "setL2")) { double l = evn(c->args.v[1], env); if (!(l >= 0 && l <= 1)) RT(c->args.v[1], "L2 세기는 0 ~ 1 입니다 (보통 0.0001 ~ 0.01 · 0 = 끔)"); k->l2 = l; return 1; }
    if (!strcmp(n, "setEarlyStop")) { double p = evn(c->args.v[1], env); if (p < 0) RT(c->args.v[1], "기다리는 세대 수는 0 이상입니다 (0 = 끔)"); k->patience = (int)p; k->wait = 0; k->stopped = 0; k->best = INFINITY; k->hasBest = 0; return 1; }
    if (!strcmp(n, "train")) { double e = evn(c->args.v[1], env); if (e < 0) RT(c->args.v[1], "세대 수는 0 이상입니다"); train(k, (long long)e, c); return 1; }
    if (!strcmp(n, "predict")) {
        double *x = jb_alloc(sizeof(double) * (size_t)NI(k)); inputOf(k, c->args.v[1], env, x); fwdRaw(k, x); free(x);
        int no = NO(k), ty = c->asInfo->ty;
        if (ty == TY_LIST || ty == TY_COMPOUND) { Value l = v_list(ty == TY_COMPOUND); for (int j = 0; j < no; j++) list_push(l.u.l, v_num(outRaw(k, j))); putAs(c, env, l); }
        else putAs(c, env, v_num(outRaw(k, 0)));
        return 1;
    }
    if (!strcmp(n, "history")) {   /* [[세대, 손실, 검증 손실 (없으면 -1)], …] */
        Value l = v_list(1); long long e0 = k->epochs - k->nH;
        for (int i = 0; i < k->nH; i++) { Value r = v_list(0); list_push(r.u.l, v_num((double)(e0 + i + 1))); list_push(r.u.l, v_num(k->hT[i])); list_push(r.u.l, v_num(k->hV[i])); list_push(l.u.l, r); }
        putAs(c, env, l); return 1;
    }
    if (!strcmp(n, "exportModel") && k->ols) { putAs(c, env, v_strown(exportOls(k))); return 1; }
    if (!strcmp(n, "exportModel")) { if (k->nMem >= 2 && k->out == A_LIN && k->nData && k->epochs) ensureS2(k, c); putAs(c, env, v_strown(exportText(k))); return 1; }
    if (!strcmp(n, "setEnsemble")) { double K = evn(c->args.v[1], env); if (K < 0 || K > 50 || K != floor(K)) RT(c->args.v[1], "구성원 수는 2 ~ 50 입니다 (0 · 1 = 앙상블 끔 · 보통 5 ~ 10)"); setEnsemble(k, (int)K, c); return 1; }
    if (!strcmp(n, "setInterval")) { double l = evn(c->args.v[1], env); if (!(l >= 0.5 && l <= 0.999)) RT(c->args.v[1], "구간 수준은 0.5 ~ 0.999 입니다 (보통 0.9 · 0.95)"); k->level = l; return 1; }
    if (!strcmp(n, "crossValidate")) { double f = evn(c->args.v[1], env), e = evn(c->args.v[2], env); if (e < 0) RT(c->args.v[2], "세대 수는 0 이상입니다"); putAs(c, env, crossValidate(k, (int)f, (long long)e, c)); return 1; }
    if (!strcmp(n, "predictInterval") || !strcmp(n, "meanInterval")) {   /* [평균, 아래, 위] (출력 하나 · list) · 출력마다 [평균, 아래, 위] (compound) · meanInterval = 평균의 신뢰구간 (잡음 빼고) */
        if (!hasPI(k)) RT(c, "nn.%s 은(는) 회귀 (nn.setRegression) 나 linear 모델의 앙상블이 필요합니다 — nn.setEnsemble(\"%s\", 5); 뒤에 nn.train", n, k->name);
        int mean = n[0] == 'm';
        ensureS2(k, c);
        double *x = jb_alloc(sizeof(double) * (size_t)NI(k)); inputOf(k, c->args.v[1], env, x); fwdRaw(k, x); free(x);
        int no = NO(k), ty = c->asInfo->ty; double z = zOf(k), lo, hi;
        if (ty == TY_LIST && no > 1) RT(c, "출력이 %d개라 compound 변수에 출력마다 [평균, 아래, 위] 로 받습니다", no);
        Value out = v_list(ty == TY_COMPOUND);
        for (int j = 0; j < no; j++) {
            if (mean) { double m = outRaw(k, j), sd = sqrt(k->ev[j] * ysOf(k, j) * ysOf(k, j)); lo = m - z * sd; hi = m + z * sd; } else bounds(k, j, z, &lo, &hi);
            Value r = ty == TY_COMPOUND ? v_list(0) : out;
            list_push(r.u.l, v_num(outRaw(k, j))); list_push(r.u.l, v_num(lo)); list_push(r.u.l, v_num(hi));
            if (ty == TY_COMPOUND) list_push(out.u.l, r);
        }
        putAs(c, env, out); return 1;
    }
    return 0;
}
Value nn_query(Node *e, Env *env) {   /* 식: loss · valLoss · accuracy · metric · classify · dataCount · epochCount · isStopped · coef */
    char *nm = evs(e->args.v[0], env); Net *k = netOf(nm, e); free(nm);
    if (k->ols && k->nData && (!strcmp(e->name, "loss") || !strcmp(e->name, "classify") || !strcmp(e->name, "coef"))) olsReady(k, e);
    if (!strcmp(e->name, "coef")) {   /* nn.coef("m", "항", "coef · se · t · p · lo · hi") */
        if (!k->ols) RT(e, "nn.coef 는 회귀 (nn.setRegression) 의 값입니다");
        if (!k->olsOk) RT(e, "회귀 '%s' 에 데이터가 없습니다", k->name);
        char *t = evs(e->args.v[1], env), *w = evs(e->args.v[2], env); int ix = termIx(k, t, e->args.v[1]); double r = olsStat(k, ix, w, e->args.v[2]); free(t); free(w); return v_num(r);
    }
    if (!strcmp(e->name, "loss")) return v_num(k->loss);
    if (!strcmp(e->name, "valLoss")) return v_num(k->valLoss);
    if (!strcmp(e->name, "accuracy")) return v_num(!k->nData || k->out == A_LIN ? 0 : metric(k, "accuracy", 2, e));
    if (!strcmp(e->name, "dataCount")) return v_num(k->nData);
    if (!strcmp(e->name, "epochCount")) return v_num((double)k->epochs);
    if (!strcmp(e->name, "isStopped")) return v_num(k->stopped);
    if (!strcmp(e->name, "metric")) {
        char *w = evs(e->args.v[1], env), *s = evs(e->args.v[2], env);
        int set = !strcmp(s, "train") ? 0 : !strcmp(s, "val") ? 1 : !strcmp(s, "all") ? 2 : -1;
        if (set < 0) { free(w); free(s); RT(e->args.v[2], "지표의 데이터는 \"train\" · \"val\" · \"all\" 입니다"); }
        double r = metric(k, w, set, e); free(w); free(s); return v_num(r);
    }
    double *x = jb_alloc(sizeof(double) * (size_t)NI(k)); inputOf(k, e->args.v[1], env, x); fwdRaw(k, x); free(x);
    return v_num(classOf(k));
}
