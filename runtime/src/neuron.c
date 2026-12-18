/* Neuron — 머신러닝 (Use Neuron call nn;) · 엔진 내장 · 바깥 라이브러리 없이 C 로만 (EXE · 웹 · HTML · APK 가 같은 결과)
 *   모델 = 이름 붙은 완전 연결 신경망 (다층 퍼셉트론) — 층마다  z = W·a + b  →  a = 활성화(z)
 *   배우기 = 역전파 (오차를 뒤에서 앞으로 나눠 기울기) + Adam (기울기의 평균 · 크기로 걸음을 맞춤) · 미니 배치 · 세대마다 섞음
 *   출력 활성화가 손실을 정함 (셋 다 출력 층의 오차 = 예측 - 정답 이 되는 짝):
 *     "sigmoid" = 예 / 아니오 (출력마다 0 ~ 1 · 이진 교차 엔트로피)
 *     "softmax" = 여럿 중 하나 (합이 1 인 확률 · 교차 엔트로피 · 정답은 번호 (1 부터) 로 넣어도 됨)
 *     "linear"  = 숫자 맞히기 (회귀 · 평균 제곱 오차)
 *   숨은 층 활성화: "relu" · "tanh" · "sigmoid"
 *
 *   nn.setModel("m", [2, 8, 1], "tanh", "sigmoid");   층 크기 (입력 · 숨은 층 … · 출력) · 숨은 층 활성화 · 출력 활성화 (같은 이름이면 새로 만듦)
 *   nn.addData("m", 입력, 정답); · nn.clearData("m"); · nn.setLearnRate("m", 0.01); · nn.setBatch("m", 32); · nn.setSeed(1);
 *   nn.train("m", 세대 수);                          모아 둔 데이터로 그만큼 배움 (한 번에 끝까지 · 프레임마다 조금씩 부르면 화면이 안 멈춤)
 *   nn.predict("m", 입력) as ("out");                list · compound = 출력 전부 · float = 첫 출력
 *   nn.exportModel("m") as ("s"); · nn.importModel("m", s);   모델 ↔ JSON 글자 (Store 에 넣어 두기 · 파일로 내보내기)
 *   nn.removeModel("m");
 *   식: nn.loss("m") (마지막 세대의 평균 손실) · nn.accuracy("m") (데이터에서 맞힌 비율 · linear 는 0) · nn.classify("m", 입력) (int)
 *       nn.dataCount("m") (모은 데이터 수) · nn.epochCount("m") (지금까지 배운 세대 수)
 *   입력 · 정답 = 숫자 하나 · list · 행렬 (행렬은 줄 차례로 펼침)
 *   난수는 자체 xorshift (nn.setSeed 로 정함 · 기본 1) — 같은 코드 · 같은 데이터면 어디서나 같은 결과 */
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

typedef struct {
    char *name;
    int nl, sz[NN_MAX_LAYERS];               /* nl = 층 수 (입력 포함) */
    int hid, out;                            /* 활성화 */
    double *W[NN_MAX_LAYERS], *B[NN_MAX_LAYERS];   /* W[l] = sz[l+1] × sz[l] (줄 = 다음 층의 뉴런) */
    double *gW[NN_MAX_LAYERS], *gB[NN_MAX_LAYERS]; /* 배치의 기울기 합 */
    double *mW[NN_MAX_LAYERS], *vW[NN_MAX_LAYERS], *mB[NN_MAX_LAYERS], *vB[NN_MAX_LAYERS];   /* Adam 의 1차 · 2차 모멘트 */
    double *a[NN_MAX_LAYERS], *d[NN_MAX_LAYERS];   /* 층마다 출력 · 오차 (한 견본) */
    double lr; int batch; long long step, epochs; double loss;
    double *X, *Y; int nData, capData;       /* 모은 데이터 (줄마다 sz[0] · sz[nl-1]) */
} Net;
static Net **NETS; static int NNETS;
static unsigned long long RNG = 0x9E3779B97F4A7C15ULL;

/* ---- 난수 (xorshift64*) ---- */
static void seed(long long s) { RNG = (unsigned long long)s * 0x9E3779B97F4A7C15ULL + 0x632BE59BD9B4E019ULL; if (!RNG) RNG = 1; }
static double rnd01(void) { RNG ^= RNG >> 12; RNG ^= RNG << 25; RNG ^= RNG >> 27; return (double)((RNG * 2685821657736338717ULL) >> 11) / 9007199254740992.0; }

/* ---- 모델 찾기 · 만들기 · 지우기 ---- */
static int netIx(const char *n) { for (int i = 0; i < NNETS; i++) if (!strcmp(NETS[i]->name, n)) return i; return -1; }
static Net *netOf(const char *n, Node *c) {
    int i = netIx(n); if (i < 0) RT(c, "Neuron 모델 '%s' 이(가) 없습니다 — 먼저 nn.setModel(\"%s\", [입력 수, 숨은 뉴런 수, 출력 수], \"tanh\", \"sigmoid\"); 로 만드십시오", n, n);
    return NETS[i];
}
static void netFree(Net *k) {
    for (int l = 0; l < NN_MAX_LAYERS; l++) { free(k->W[l]); free(k->B[l]); free(k->gW[l]); free(k->gB[l]); free(k->mW[l]); free(k->vW[l]); free(k->mB[l]); free(k->vB[l]); free(k->a[l]); free(k->d[l]); }
    free(k->X); free(k->Y); free(k->name); free(k);
}
static void netDrop(const char *n) { int i = netIx(n); if (i < 0) return; netFree(NETS[i]); memmove(&NETS[i], &NETS[i + 1], sizeof(Net *) * (size_t)(NNETS - i - 1)); NNETS--; }
static void netPut(Net *k) { netDrop(k->name); NETS = jb_realloc(NETS, sizeof(Net *) * (size_t)(NNETS + 1)); NETS[NNETS++] = k; }
static int actOf(const char *s, int hidden, Node *c) {
    if (hidden) { if (!strcmp(s, "relu")) return A_RELU; if (!strcmp(s, "tanh")) return A_TANH; if (!strcmp(s, "sigmoid")) return A_SIG;
        RT(c, "숨은 층 활성화 '%s' 은(는) 없습니다 (relu · tanh · sigmoid)", s); }
    if (!strcmp(s, "sigmoid")) return A_SIG; if (!strcmp(s, "softmax")) return A_SOFT; if (!strcmp(s, "linear")) return A_LIN;
    RT(c, "출력 활성화 '%s' 은(는) 없습니다 (sigmoid = 예/아니오 · softmax = 여럿 중 하나 · linear = 숫자 맞히기)", s); return 0;
}
/* 층 크기 · 활성화로 빈 모델 (가중치는 아직 0) */
static Net *netAlloc(const char *name, const int *sz, int nl, int hid, int out, Node *c) {
    if (nl < 2) RT(c, "층은 2개 이상입니다 ([입력 수, 출력 수] · 보통은 [입력, 숨은 층, 출력])");
    if (nl > NN_MAX_LAYERS) RT(c, "층은 %d개까지입니다 (받은 것: %d개)", NN_MAX_LAYERS, nl);
    long long np = 0;
    for (int l = 0; l < nl; l++) { if (sz[l] < 1 || sz[l] > NN_MAX_WIDTH) RT(c, "%d번째 층의 크기 %d 은(는) 1 ~ %d 이어야 합니다", l + 1, sz[l], NN_MAX_WIDTH); if (l) np += (long long)sz[l] * (sz[l - 1] + 1); }
    if (np > NN_MAX_PARAMS) RT(c, "모델이 너무 큽니다 (가중치 %lld개 · %d개까지)", np, NN_MAX_PARAMS);
    if (out == A_SOFT && sz[nl - 1] < 2) RT(c, "softmax 는 출력이 2개 이상입니다 (하나면 sigmoid 를 쓰십시오)");
    Net *k = jb_calloc(sizeof(Net)); k->name = jb_strdup(name); k->nl = nl; memcpy(k->sz, sz, sizeof(int) * (size_t)nl);
    k->hid = hid; k->out = out; k->lr = 0.01; k->batch = 32;
    for (int l = 0; l < nl; l++) { k->a[l] = jb_calloc(sizeof(double) * (size_t)sz[l]); k->d[l] = jb_calloc(sizeof(double) * (size_t)sz[l]); }
    for (int l = 0; l + 1 < nl; l++) {
        size_t nw = (size_t)sz[l + 1] * (size_t)sz[l], nb = (size_t)sz[l + 1];
        k->W[l] = jb_calloc(sizeof(double) * nw); k->gW[l] = jb_calloc(sizeof(double) * nw); k->mW[l] = jb_calloc(sizeof(double) * nw); k->vW[l] = jb_calloc(sizeof(double) * nw);
        k->B[l] = jb_calloc(sizeof(double) * nb); k->gB[l] = jb_calloc(sizeof(double) * nb); k->mB[l] = jb_calloc(sizeof(double) * nb); k->vB[l] = jb_calloc(sizeof(double) * nb);
    }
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
    Value v = ev(arg, env); int n = numsOf(v, dst, k->sz[0], arg, "입력");
    if (n != k->sz[0]) { v_free(&v); RT(arg, "모델 '%s' 의 입력은 숫자 %d개입니다 (받은 것: %d개)", k->name, k->sz[0], n); }
    v_free(&v);
}

/* ---- 앞으로 (예측) ---- */
static void forward(Net *k, const double *x) {
    memcpy(k->a[0], x, sizeof(double) * (size_t)k->sz[0]);
    for (int l = 0; l + 1 < k->nl; l++) {
        int fi = k->sz[l], fo = k->sz[l + 1], last = l + 2 == k->nl, act = last ? k->out : k->hid;
        const double *W = k->W[l], *in = k->a[l]; double *o = k->a[l + 1];
        for (int j = 0; j < fo; j++) { double s = k->B[l][j]; const double *w = W + (size_t)j * fi; for (int i = 0; i < fi; i++) s += w[i] * in[i]; o[j] = s; }
        if (act == A_SOFT) { double mx = o[0], t = 0; for (int j = 1; j < fo; j++) if (o[j] > mx) mx = o[j]; for (int j = 0; j < fo; j++) { o[j] = exp(o[j] - mx); t += o[j]; } for (int j = 0; j < fo; j++) o[j] /= t; }
        else for (int j = 0; j < fo; j++) o[j] = act == A_SIG ? 1.0 / (1.0 + exp(-o[j])) : act == A_TANH ? tanh(o[j]) : act == A_RELU ? (o[j] > 0 ? o[j] : 0) : o[j];
    }
}
static double lossOf(Net *k, const double *y) {
    int n = k->sz[k->nl - 1]; const double *p = k->a[k->nl - 1]; double s = 0;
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
    for (int l = L - 1; l >= 0; l--) {
        int fi = k->sz[l], fo = k->sz[l + 1]; const double *W = k->W[l], *dn = k->d[l + 1], *in = k->a[l];
        for (int j = 0; j < fo; j++) { double g = dn[j]; double *gw = k->gW[l] + (size_t)j * fi; for (int i = 0; i < fi; i++) gw[i] += g * in[i]; k->gB[l][j] += g; }
        if (l == 0) break;
        for (int i = 0; i < fi; i++) {
            double s = 0; for (int j = 0; j < fo; j++) s += W[(size_t)j * fi + i] * dn[j];
            double a = in[i]; k->d[l][i] = s * (k->hid == A_SIG ? a * (1 - a) : k->hid == A_TANH ? 1 - a * a : (a > 0 ? 1 : 0));
        }
    }
}
static void adam(Net *k, int m) {
    const double b1 = 0.9, b2 = 0.999, eps = 1e-8; k->step++;
    double c1 = 1 - pow(b1, (double)k->step), c2 = 1 - pow(b2, (double)k->step), lr = k->lr * sqrt(c2) / c1;
    for (int l = 0; l + 1 < k->nl; l++) {
        size_t nw = (size_t)k->sz[l + 1] * (size_t)k->sz[l], nb = (size_t)k->sz[l + 1];
        for (size_t i = 0; i < nw; i++) { double g = k->gW[l][i] / m; k->mW[l][i] = b1 * k->mW[l][i] + (1 - b1) * g; k->vW[l][i] = b2 * k->vW[l][i] + (1 - b2) * g * g; k->W[l][i] -= lr * k->mW[l][i] / (sqrt(k->vW[l][i]) + eps); k->gW[l][i] = 0; }
        for (size_t i = 0; i < nb; i++) { double g = k->gB[l][i] / m; k->mB[l][i] = b1 * k->mB[l][i] + (1 - b1) * g; k->vB[l][i] = b2 * k->vB[l][i] + (1 - b2) * g * g; k->B[l][i] -= lr * k->mB[l][i] / (sqrt(k->vB[l][i]) + eps); k->gB[l][i] = 0; }
    }
}
static void train(Net *k, long long epochs, Node *c) {
    if (!k->nData) RT(c, "모델 '%s' 에 데이터가 없습니다 — 먼저 nn.addData(\"%s\", 입력, 정답); 으로 넣으십시오", k->name, k->name);
    int n = k->nData, ni = k->sz[0], no = k->sz[k->nl - 1]; int *ord = jb_alloc(sizeof(int) * (size_t)n);
    for (int i = 0; i < n; i++) ord[i] = i;
    for (long long e = 0; e < epochs; e++) {
        for (int i = n - 1; i > 0; i--) { int j = (int)(rnd01() * (i + 1)); if (j > i) j = i; int t = ord[i]; ord[i] = ord[j]; ord[j] = t; }   /* 세대마다 섞음 */
        double tot = 0;
        for (int s = 0; s < n; s += k->batch) {
            int m = n - s < k->batch ? n - s : k->batch;
            for (int b = 0; b < m; b++) { int r = ord[s + b]; forward(k, k->X + (size_t)r * ni); tot += lossOf(k, k->Y + (size_t)r * no); backward(k, k->Y + (size_t)r * no); }
            adam(k, m);
        }
        k->loss = tot / n; k->epochs++;
        if (!isfinite(k->loss)) { free(ord); RT(c, "모델 '%s' 의 손실이 숫자가 아니게 되었습니다 (배우는 속도가 너무 큼 · nn.setLearnRate 로 줄이십시오)", k->name); }
    }
    free(ord);
}
static int argmax(const double *p, int n) { int b = 0; for (int j = 1; j < n; j++) if (p[j] > p[b]) b = j; return b; }
static int classOf(Net *k) {   /* 1 부터 (sigmoid 출력 하나 = 0 · 1) */
    int no = k->sz[k->nl - 1]; const double *p = k->a[k->nl - 1];
    if (no == 1) return k->out == A_LIN ? (int)lround(p[0]) : p[0] >= 0.5;
    return argmax(p, no) + 1;
}
static double accuracy(Net *k) {
    if (!k->nData || k->out == A_LIN) return 0;
    int ni = k->sz[0], no = k->sz[k->nl - 1], ok = 0;
    for (int r = 0; r < k->nData; r++) {
        forward(k, k->X + (size_t)r * ni); const double *y = k->Y + (size_t)r * no, *p = k->a[k->nl - 1];
        if (k->out == A_SOFT) ok += argmax(p, no) == argmax(y, no);
        else { int all = 1; for (int j = 0; j < no; j++) if ((p[j] >= 0.5) != (y[j] >= 0.5)) all = 0; ok += all; }
    }
    return (double)ok / k->nData;
}

/* ---- 내보내기 · 불러오기: ["jbnn", 1, [층 크기], 숨은 활성화, 출력 활성화, 속도, 배치, 세대, [[W…], …], [[B…], …]] ---- */
typedef struct { char *s; size_t n, cap; } Buf;
static void bput(Buf *b, const char *t) { size_t L = strlen(t); if (b->n + L + 1 > b->cap) { b->cap = (b->n + L + 1) * 2; b->s = jb_realloc(b->s, b->cap); } memcpy(b->s + b->n, t, L + 1); b->n += L; }
static void bnum(Buf *b, double v) { char t[40]; snprintf(t, sizeof t, "%.17g", v); bput(b, t); }
static char *exportText(Net *k) {
    Buf b = {0}; char t[128];
    bput(&b, "[\"jbnn\", 1, [");
    for (int l = 0; l < k->nl; l++) { snprintf(t, sizeof t, "%s%d", l ? ", " : "", k->sz[l]); bput(&b, t); }
    snprintf(t, sizeof t, "], \"%s\", \"%s\", ", ACT_NAME[k->hid], ACT_NAME[k->out]); bput(&b, t);
    bnum(&b, k->lr); snprintf(t, sizeof t, ", %d, %lld, [", k->batch, k->epochs); bput(&b, t);
    for (int q = 0; q < 2; q++) {
        if (q) bput(&b, "], [");
        for (int l = 0; l + 1 < k->nl; l++) {
            size_t n = q ? (size_t)k->sz[l + 1] : (size_t)k->sz[l + 1] * (size_t)k->sz[l]; const double *v = q ? k->B[l] : k->W[l];
            bput(&b, l ? ", [" : "[");
            for (size_t i = 0; i < n; i++) { if (i) bput(&b, ", "); bnum(&b, v[i]); }
            bput(&b, "]");
        }
    }
    bput(&b, "]]"); return b.s;
}
static void importText(const char *name, const char *txt, Node *c) {
    Value v; const char *bad = "Neuron 모델 글자가 아닙니다 (nn.exportModel 로 만든 것만 불러옵니다)";
    if (json_parse(txt, &v) <= 0) RT(c, "%s", bad);
    List *L = v.k == V_LIST ? v.u.l : NULL;
    if (!L || L->n != 10 || L->items[0].k != V_STR || strcmp(L->items[0].u.s, "jbnn") || L->items[2].k != V_LIST || L->items[3].k != V_STR || L->items[4].k != V_STR || L->items[8].k != V_LIST || L->items[9].k != V_LIST) { v_free(&v); RT(c, "%s", bad); }
    int sz[NN_MAX_LAYERS], nl = L->items[2].u.l->n; if (nl > NN_MAX_LAYERS) nl = NN_MAX_LAYERS + 1;
    for (int l = 0; l < nl && l < NN_MAX_LAYERS; l++) { Value e = L->items[2].u.l->items[l]; sz[l] = e.k == V_NUM ? (int)e.u.n : 0; }
    Net *k = netAlloc(name, sz, nl, actOf(L->items[3].u.s, 1, c), actOf(L->items[4].u.s, 0, c), c);
    if (L->items[5].k == V_NUM && L->items[5].u.n > 0) k->lr = L->items[5].u.n;
    if (L->items[6].k == V_NUM && L->items[6].u.n >= 1) k->batch = (int)L->items[6].u.n;
    if (L->items[7].k == V_NUM) k->epochs = (long long)L->items[7].u.n;
    for (int q = 0; q < 2; q++) {
        List *P = L->items[8 + q].u.l; int ok = P->n == nl - 1;
        for (int l = 0; ok && l + 1 < nl; l++) {
            int n = q ? sz[l + 1] : sz[l + 1] * sz[l]; Value e = P->items[l];
            if (e.k != V_LIST || e.u.l->n != n) { ok = 0; break; }
            for (int i = 0; i < n; i++) { if (e.u.l->items[i].k != V_NUM) { ok = 0; break; } (q ? k->B[l] : k->W[l])[i] = e.u.l->items[i].u.n; }
        }
        if (!ok) { netFree(k); v_free(&v); RT(c, "%s (가중치 수가 층 크기와 맞지 않음)", bad); }
    }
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
        Value s = ev(c->args.v[1], env); int sz[NN_MAX_LAYERS + 1];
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
        int ni = k->sz[0], no = k->sz[k->nl - 1];
        if (k->nData >= NN_MAX_DATA) RT(c, "데이터는 모델마다 %d개까지입니다", NN_MAX_DATA);
        if (k->nData == k->capData) { k->capData = k->capData ? k->capData * 2 : 64; k->X = jb_realloc(k->X, sizeof(double) * (size_t)k->capData * ni); k->Y = jb_realloc(k->Y, sizeof(double) * (size_t)k->capData * no); }
        double *x = k->X + (size_t)k->nData * ni, *y = k->Y + (size_t)k->nData * no;
        inputOf(k, c->args.v[0 + 1], env, x);
        Value v = ev(c->args.v[2], env); int got = numsOf(v, NULL, -1, c->args.v[2], "정답");
        if (got == no) numsOf(v, y, no, c->args.v[2], "정답");
        else if (got == 1 && k->out == A_SOFT) {   /* softmax: 번호 (1 부터) → 그 칸만 1 */
            double cl = v.k == V_NUM ? v.u.n : v.k == V_MAT ? v.u.m->d[0] : v.u.l->items[0].k == V_NUM ? v.u.l->items[0].u.n : 0;
            if (cl != floor(cl) || cl < 1 || cl > no) { v_free(&v); RT(c->args.v[2], "정답 번호 %g 은(는) 1 ~ %d 이어야 합니다", cl, no); }
            for (int j = 0; j < no; j++) y[j] = j + 1 == (int)cl;
        } else { v_free(&v); RT(c->args.v[2], "모델 '%s' 의 정답은 숫자 %d개입니다%s (받은 것: %d개)", k->name, no, k->out == A_SOFT ? " 또는 번호 하나" : "", got); }
        v_free(&v); k->nData++; return 1;
    }
    if (!strcmp(n, "clearData")) { k->nData = 0; return 1; }
    if (!strcmp(n, "setLearnRate")) { double r = evn(c->args.v[1], env); if (!(r > 0 && r <= 10)) RT(c->args.v[1], "배우는 속도는 0 보다 크고 10 이하입니다 (보통 0.001 ~ 0.1)"); k->lr = r; return 1; }
    if (!strcmp(n, "setBatch")) { double b = evn(c->args.v[1], env); if (b < 1 || b > 1e6) RT(c->args.v[1], "배치 크기는 1 이상입니다"); k->batch = (int)b; return 1; }
    if (!strcmp(n, "train")) { double e = evn(c->args.v[1], env); if (e < 0) RT(c->args.v[1], "세대 수는 0 이상입니다"); train(k, (long long)e, c); return 1; }
    if (!strcmp(n, "predict")) {
        double *x = jb_alloc(sizeof(double) * (size_t)k->sz[0]); inputOf(k, c->args.v[1], env, x); forward(k, x); free(x);
        int no = k->sz[k->nl - 1], ty = c->asInfo->ty; const double *p = k->a[k->nl - 1];
        if (ty == TY_LIST || ty == TY_COMPOUND) { Value l = v_list(ty == TY_COMPOUND); for (int j = 0; j < no; j++) list_push(l.u.l, v_num(p[j])); putAs(c, env, l); }
        else putAs(c, env, v_num(p[0]));
        return 1;
    }
    if (!strcmp(n, "exportModel")) { putAs(c, env, v_strown(exportText(k))); return 1; }
    return 0;
}
Value nn_query(Node *e, Env *env) {   /* 식: loss · accuracy · classify · dataCount · epochCount */
    char *nm = evs(e->args.v[0], env); Net *k = netOf(nm, e); free(nm);
    if (!strcmp(e->name, "loss")) return v_num(k->loss);
    if (!strcmp(e->name, "accuracy")) return v_num(accuracy(k));
    if (!strcmp(e->name, "dataCount")) return v_num(k->nData);
    if (!strcmp(e->name, "epochCount")) return v_num((double)k->epochs);
    double *x = jb_alloc(sizeof(double) * (size_t)k->sz[0]); inputOf(k, e->args.v[1], env, x); forward(k, x); free(x);
    return v_num(classOf(k));
}
