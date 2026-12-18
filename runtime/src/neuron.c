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
static void forwardN(Net *k, const double *xn) {
    memcpy(k->a[0], xn, sizeof(double) * (size_t)NI(k));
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
    }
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
/* 배우기 · 지표 전에: 검증 분리 · 정규화 통계 (처음 한 번) · 정규화한 사본 · 앙상블이면 구성원마다 부트스트랩 줄 */
static void prepare(Net *k) {
    if (!k->dirty) return;
    int n = k->nData, ni = NI(k), no = NO(k);
    k->perm = jb_realloc(k->perm, sizeof(int) * (size_t)(n ? n : 1));
    for (int i = 0; i < n; i++) k->perm[i] = i;
    k->nVal = 0;
    if (k->valFrac > 0 && n >= 2) { shuffle(k->perm, n); k->nVal = (int)floor(n * k->valFrac + 0.5); if (k->nVal < 1) k->nVal = 1; if (k->nVal > n - 1) k->nVal = n - 1; }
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
    o->hasPI = k->nMem >= 2 && k->out == A_LIN;
    double z = 0; if (o->hasPI) { ensureS2(k, c); z = probit((1 + k->level) / 2); }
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
    prepare(k);
    int from = set == 1 ? k->nTrain : 0, to = set == 0 ? k->nTrain : k->nData;
    if (to <= from) RT(c, "모델 '%s' 에 %s 데이터가 없습니다%s", k->name, set == 1 ? "검증" : "배우는", set == 1 ? " — nn.setValidation(\"모델\", 0.2); 로 나누십시오" : "");
    int w = !strcmp(name, "loss") ? 1 : !strcmp(name, "mse") ? 2 : !strcmp(name, "rmse") ? 3 : !strcmp(name, "mae") ? 4 : !strcmp(name, "r2") ? 5 : !strcmp(name, "accuracy") ? 6 : !strcmp(name, "coverage") ? 7 : !strcmp(name, "width") ? 8 : 0;
    if (!w) RT(c, "지표 '%s' 은(는) 없습니다 (loss · mse · rmse · mae · r2 · accuracy · coverage · width)", name);
    if (w == 6 && k->out == A_LIN) RT(c, "accuracy 는 sigmoid · softmax 모델의 지표입니다 (linear 는 mse · rmse · mae · r2)");
    if (w >= 7 && !(k->nMem >= 2 && k->out == A_LIN)) RT(c, "%s 는 예측 구간의 지표라 linear 모델에 nn.setEnsemble(\"%s\", 5); 가 필요합니다", name, k->name);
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
/* k 겹 교차 검증 — 원래 모델은 그대로 · 겹마다 같은 구조 · 설정의 새 모델 (정규화 · 안쪽 검증 · 조기 멈춤 · 앙상블도 겹 안에서) */
static Value crossValidate(Net *k, int folds, long long epochs, Node *c) {
    int n = k->nData, ni = NI(k), no = NO(k), lin = k->out == A_LIN, pi = lin && k->nMem >= 2;
    if (folds < 2 || folds > 50) RT(c, "겹 수는 2 ~ 50 입니다 (보통 5 · 10)");
    if (n < 2 * folds) RT(c, "모델 '%s' 의 데이터 %d줄로는 %d겹으로 나눌 수 없습니다 (겹마다 2줄 이상 · 겹 수를 줄이세요)", k->name, n, folds);
    int *idx = jb_alloc(sizeof(int) * (size_t)n); for (int i = 0; i < n; i++) idx[i] = i; shuffle(idx, n);
    const char *nmL[] = {"r2", "rmse", "mae", "loss", "coverage", "width"}, *nmC[] = {"accuracy", "loss"};
    int nk = lin ? (pi ? 6 : 4) : 2; double val[64][6];
    for (int f = 0; f < folds; f++) {
        int a = (int)((long long)f * n / folds), b = (int)((long long)(f + 1) * n / folds);
        Net *t = netAlloc(k->name, k->sz, k->nl, k->hid, k->out, c);
        t->lr = k->lr; t->l2 = k->l2; t->batch = k->batch; t->norm = k->norm; t->valFrac = k->valFrac; t->patience = k->patience; t->level = k->level;
        netInit(t); if (k->nMem >= 2) setEnsemble(t, k->nMem, c);
        for (int i = 0; i < n; i++) if (i < a || i >= b) { int r = idx[i]; addRow(t, k->X + (size_t)r * ni, k->Y + (size_t)r * no, no, c); }
        train(t, epochs, c);
        Res r; evalSet(t, idx + a, b - a, k->X, k->Y, &r, c);
        if (lin) { val[f][0] = r.r2; val[f][1] = r.rmse; val[f][2] = r.mae; val[f][3] = r.loss; val[f][4] = r.cov; val[f][5] = r.width; }
        else { val[f][0] = r.acc; val[f][1] = r.loss; }
        netFree(t);
    }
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
    int h0 = csvHeader(&t, ic, nI, hdr) || csvHeader(&t, oc, nO, hdr), added = 0, skipped = 0;
    double *x = jb_alloc(sizeof(double) * (size_t)ni), *y = jb_alloc(sizeof(double) * (size_t)(nO > no ? nO : no));
    for (int r = h0; r < t.nr; r++) {
        int ok = 1; Row *R = &t.r[r];
        for (int i = 0; ok && i < nI; i++) ok = ic[i] < R->n && cellNum(R->v[ic[i]], &x[i]);
        for (int j = 0; ok && j < nO; j++) ok = oc[j] < R->n && cellNum(R->v[oc[j]], &y[j]);
        if (!ok) { skipped++; continue; }
        addRow(k, x, y, nO, c); added++;
    }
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
    int pi = k->nMem >= 2 && k->out == A_LIN; double z = 0;   /* 앙상블 + linear: pred_lo · pred_hi (예측 구간) 도 */
    if (pi) { ensureS2(k, c); z = probit((1 + k->level) / 2); }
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
static int vecOf(Value e, double *dst, int n) { if (e.k != V_LIST || e.u.l->n != n) return 0; for (int i = 0; i < n; i++) { if (e.u.l->items[i].k != V_NUM) return 0; dst[i] = e.u.l->items[i].u.n; } return 1; }
static void importText(const char *name, const char *txt, Node *c) {
    Value v; const char *bad = "Neuron 모델 글자가 아닙니다 (nn.exportModel 로 만든 것만 불러옵니다)";
    if (json_parse(txt, &v) <= 0) RT(c, "%s", bad);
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
    if (!strcmp(n, "importModel")) { char *s = evs(c->args.v[1], env); importText(nm, s, c); free(s); free(nm); return 1; }
    if (!strcmp(n, "removeModel")) { netDrop(nm); free(nm); return 1; }
    Net *k = netOf(nm, c); free(nm);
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
    if (!strcmp(n, "exportModel")) { if (k->nMem >= 2 && k->out == A_LIN && k->nData && k->epochs) ensureS2(k, c); putAs(c, env, v_strown(exportText(k))); return 1; }
    if (!strcmp(n, "setEnsemble")) { double K = evn(c->args.v[1], env); if (K < 0 || K > 50 || K != floor(K)) RT(c->args.v[1], "구성원 수는 2 ~ 50 입니다 (0 · 1 = 앙상블 끔 · 보통 5 ~ 10)"); setEnsemble(k, (int)K, c); return 1; }
    if (!strcmp(n, "setInterval")) { double l = evn(c->args.v[1], env); if (!(l >= 0.5 && l <= 0.999)) RT(c->args.v[1], "구간 수준은 0.5 ~ 0.999 입니다 (보통 0.9 · 0.95)"); k->level = l; return 1; }
    if (!strcmp(n, "crossValidate")) { double f = evn(c->args.v[1], env), e = evn(c->args.v[2], env); if (e < 0) RT(c->args.v[2], "세대 수는 0 이상입니다"); putAs(c, env, crossValidate(k, (int)f, (long long)e, c)); return 1; }
    if (!strcmp(n, "predictInterval")) {   /* [평균, 아래, 위] (출력 하나 · list) · 출력마다 [평균, 아래, 위] (compound) */
        if (!(k->nMem >= 2 && k->out == A_LIN)) RT(c, "nn.predictInterval 은 linear 모델의 앙상블이 필요합니다 — nn.setEnsemble(\"%s\", 5); 뒤에 nn.train", k->name);
        ensureS2(k, c);
        double *x = jb_alloc(sizeof(double) * (size_t)NI(k)); inputOf(k, c->args.v[1], env, x); fwdRaw(k, x); free(x);
        int no = NO(k), ty = c->asInfo->ty; double z = probit((1 + k->level) / 2), lo, hi;
        if (ty == TY_LIST && no > 1) RT(c, "출력이 %d개라 compound 변수에 출력마다 [평균, 아래, 위] 로 받습니다", no);
        Value out = v_list(ty == TY_COMPOUND);
        for (int j = 0; j < no; j++) {
            bounds(k, j, z, &lo, &hi); Value r = ty == TY_COMPOUND ? v_list(0) : out;
            list_push(r.u.l, v_num(outRaw(k, j))); list_push(r.u.l, v_num(lo)); list_push(r.u.l, v_num(hi));
            if (ty == TY_COMPOUND) list_push(out.u.l, r);
        }
        putAs(c, env, out); return 1;
    }
    return 0;
}
Value nn_query(Node *e, Env *env) {   /* 식: loss · valLoss · accuracy · metric · classify · dataCount · epochCount · isStopped */
    char *nm = evs(e->args.v[0], env); Net *k = netOf(nm, e); free(nm);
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
