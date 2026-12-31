/* gfx/g08a_solid.c — 액체 입자: 스레드 · 벽 · 뜨는 힘
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---------- Fluwery (Use Fluwery call fl; · obJector 의 액체) ----------
 *   PBF (Position Based Fluids · Macklin · Müller 2013): 입자마다 이웃 밀도가 처음 (정지) 밀도와 같아지게 위치를 고침
 *     → 비압축 액체 · 부력 · 튐이 저절로
 *   fl.setLiquid([x, y, z], [w, h, d], "id", 색): 상자 안을 입자 (간격 fl.setSpacing · 기본 0.12) 로 채움 ·
 *     fl.pour("id", [x, y, z], [vx, vy, vz], 초당 개수) 붓기 · fl.stopPour
 *   fl.setFluidMate("머티리얼", 점성, 표면장력) → jook.setObjMaterialAs("액체", "머티리얼") = 밀도 (머티리얼) · 점성
 *     · 표면장력
 *   jook 몸 (상자 · 공 · 회전) · 소프트바디 입자 · 고무막 입자와 서로 밀어냄 (몸은 속도도 받음 = 뜨고 가라앉음) ·
 *     그림 = 입자 밀도의 등치면 (m3_iso) · 반투명 */
typedef struct Flu {
    const char *id;
    Model3 *md;
    int n, cap;
    double *x, *xp, *v, *lam, *dp, *rho;
    float *pw, *pg, *pr;
    int *nbr;
    unsigned char *nn;
    int *hc, *hs, *ho, hsz, reord, G[3], hmask;
    double glo[3], gih;
    double sp, h, h2, kp, kg, rho0, eps, wq, mass, dens, visc, ten, P[3];
    char color[8];
    int pour, spn;
    double ep[3], ev[3], rate, acc;
    double fI;
    float *fld;
    int fcap;
    double (*tri)[3];
    int tcap;
    float *imp, *crn;
    unsigned char *slp;
    int nbAll;
    float *wup;
    int mode, emode, lvl, lnx, lny, lnz, gx, gz, nrp, hfresh;
    double hg, asd, fx0, fz0, fw, fd, y0, cx, cz, vol, tv, rpt, rp[16][5];
    double *hh, *hv, *hd, *hn, *spa, *hp;
    double clar;
    double *su, *sw;
    double *hf, *hq, of0, oclr, ofm;
    int omet, uclar;
    double jx, jz, ja, jt;
} Flu;   /* 0.9.6 액체 방식: mode = fl.setMode (FM_*) · emode = 지금 쓰는 방식 (거리 단순화 lvl 단계 아래) · lnx·lny·lnz = setLiquid 의 입자 격자 · 바닥 넓이 fx0 ~ fx0+fw · fz0 ~ fz0+fd · 바닥 y0
         · 높이장 gx × gz 칸 (cx × cz) · hh = 칸의 높이 (물 + 몸이 밀어낸 몫) · hv = 수면 빠르기 · hd = 몸이 밀어낸
           높이 (지난 걸음) · hn = 이번 걸음 · vol = 물 부피 (입자가 아닐 때) · tv = 시각 · rp = visual 의 둥근 물결
           [x, z, 시작, 높이, 빠르기] · asd = setAutoSimplify (id 마다 · −1 = 전체 값) */   /* slp = 조용한 걸음 수
           (FLU_ZZ 이상 = 잠 · 계산 안 함) · nbAll = 다음 걸음에 잠든 입자 이웃도 다시 찾음 · wup = 벽 타고 오를 속도
           (벽을 따라 위쪽 · 이 걸음) */   /* imp = 이 걸음에 벽 · 몸에 부딪힌 빠르기 (법선 × 속력 · 튀기기) */

static Flu **FLS;
static int nFLS;
static double FLU_SP = 0.12;
#define FLU_NB 64 /* 입자마다 이웃 수 한도 */
#define FLU_MAX 16000 /* 액체 하나의 입자 수 한도 */
#define FLU_TRI 400000 /* 표면 삼각형 한도 */
#define FLU_SHEET 17 /* 이웃 수가 이보다 적은 입자 = 얇은 물 (덩어리 속 ≈ 26 · 겉면 ≈ 17 · 한 겹 ≈ 8) */
#define FLU_SHEETK 1.8
#define FLU_RS \
    2.6 /* 표면 장의 입자 반지름 = 간격 × 이만큼 (클수록 겉면이 매끈 · 표면장력이 있는 물은 입자 하나하나의 혹이 보이지 않음 · 예전 2) */
#define FLU_CS 0.5 /* 표면 격자 칸 = 입자 간격 × 이만큼 (작을수록 폴리곤이 많고 매끈함) */
#define FLU_GMAX (128L * 128 * 128) /* 표면 격자 칸 수 한도 (넘으면 칸을 키움) */
#define FLU_ZZ 36 /* 덩어리 속 입자가 이만큼 걸음 (0.6 초) 조용하면 잠 */
#define FLU_NNI 20 /* 이웃이 이만큼 이상 = 덩어리 속 (겉 · 벽 · 바닥에 닿은 입자는 늘 깨어 있음) */

static inline double fluW(const Flu *F, double r2) {
    if (r2 >= F->h2) return 0;
    double q = F->h2 - r2;
    return F->kp * q * q * q;
}

/* spiky 기울기 크기 (r̂ 방향) */
static inline double fluG(const Flu *F, double r) {
    if (r >= F->h || r <= 1e-12) return 0;
    double q = F->h - r;
    return F->kg * q * q;
}

static Flu *fluOf(const char *id) {
    for (int q = 0; q < nFLS; q++)
        if (FLS[q]->id == id) return FLS[q];
    return NULL;
}

static void fluFree(Flu *F) {
    free(F->hq);
    free(F->hf);
    free(F->su);
    free(F->sw);
    free(F->spa);
    free(F->hp);
    free(F->hh);
    free(F->hv);
    free(F->hd);
    free(F->hn);
    free(F->x);
    free(F->xp);
    free(F->v);
    free(F->lam);
    free(F->dp);
    free(F->rho);
    free(F->nbr);
    free(F->pw);
    free(F->pg);
    free(F->pr);
    free(F->nn);
    free(F->hc);
    free(F->hs);
    free(F->ho);
    free(F->fld);
    free(F->tri);
    free(F->imp);
    free(F->crn);
    free(F->slp);
    free(F->wup);
    free(F);
}

static void fluGrow(Flu *F, int need) {
    if (need <= F->cap) return;
    int c = F->cap ? F->cap : 256;
    while (c < need) c *= 2;
    if (c > FLU_MAX) c = FLU_MAX;
    F->cap = c;
    F->x = jb_realloc(F->x, sizeof(double) * 3 * c);
    F->xp = jb_realloc(F->xp, sizeof(double) * 3 * c);
    F->v = jb_realloc(F->v, sizeof(double) * 3 * c);
    F->dp = jb_realloc(F->dp, sizeof(double) * 3 * c);
    F->lam = jb_realloc(F->lam, sizeof(double) * c);
    F->imp = jb_realloc(F->imp, sizeof(float) * 3 * c);
    F->crn = jb_realloc(F->crn, sizeof(float) * 3 * c);
    F->rho = jb_realloc(F->rho, sizeof(double) * c);
    F->nbr = jb_realloc(F->nbr, sizeof(int) * FLU_NB * c);
    F->pw = jb_realloc(F->pw, sizeof(float) * FLU_NB * c);
    F->pg = jb_realloc(F->pg, sizeof(float) * FLU_NB * c);
    F->pr = jb_realloc(F->pr, sizeof(float) * FLU_NB * c);
    F->nn = jb_realloc(F->nn, c);
    F->slp = jb_realloc(F->slp, c);
    F->wup = jb_realloc(F->wup, sizeof(float) * 3 * c);
    F->hc = jb_realloc(F->hc, sizeof(int) * c);
    F->hs = jb_realloc(F->hs, sizeof(int) * c);
}

static void fluCalib(Flu *F) { /* 간격 sp 의 격자 가운데 입자의 밀도 = 정지 밀도 · 완화 ε · 표면 등치값 */
    F->h = 1.8 * F->sp;
    F->h2 = F->h * F->h;
    F->kp = 315.0 / (64 * M_PI * pow(F->h, 9));
    F->kg = -45.0 / (M_PI * pow(F->h, 6));
    double r0 = 0, g2 = 0;
    int R = 3;
    for (int z = -R; z <= R; z++)
        for (int y = -R; y <= R; y++)
            for (int x = -R; x <= R; x++) {
                double d2 = (x * x + y * y + z * z) * F->sp * F->sp;
                r0 += fluW(F, d2);
                double r = sqrt(d2), g = fluG(F, r);
                g2 += g * g;
            }
    F->rho0 = r0;
    F->eps = 0.15 * g2 / (r0 * r0);
    F->wq = fluW(F, 0.04 * F->h * F->h);
    double Rs = FLU_RS * F->sp, fc = 0; /* 표면: 입자마다 (1 − r²/R²)³ 를 더한 장 · 격자 칸 가운데 값의 반 */
    for (int z = -R; z <= R; z++)
        for (int y = -R; y <= R; y++)
            for (int x = -R; x <= R; x++) {
                double d2 = ((x + 0.5) * (x + 0.5) + (y + 0.5) * (y + 0.5) + (z + 0.5) * (z + 0.5)) * F->sp * F->sp,
                       q = 1 - d2 / (Rs * Rs);
                if (q > 0) fc += q * q * q;
            }
    F->fI = 0.5 * fc;
}

static inline unsigned fluHash(int x, int y, int z) {
    return (unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ (unsigned)z * 83492791u;
}

/* 칸 번호: 촘촘한 격자면 그대로 · 넓게 흩어졌으면 해시 (통 hmask + 1 개) */
static inline int fluKey(const Flu *F, int x, int y, int z) {
    if (F->hmask) return (int)(fluHash(x, y, z) & (unsigned)F->hmask);
    return x + F->G[0] * (y + F->G[1] * z);
}

/* 둘레 칸 (반지름 R 칸) 의 입자 차례 구간들 — 촘촘한 격자 = x 로 이어진 줄 · 해시 = 겹치지 않는 통 */
static int fluRanges(const Flu *F, const int *c, int R, int (*rg)[2]) {
    int k = 0;
    if (F->hmask) {
        int seen[125], ns = 0;
        if (R > 2) R = 2;
        for (int z = c[2] - R; z <= c[2] + R; z++)
            for (int y = c[1] - R; y <= c[1] + R; y++)
                for (int x = c[0] - R; x <= c[0] + R; x++) {
                    int h = fluKey(F, x, y, z), dup = 0;
                    for (int u = 0; u < ns; u++)
                        if (seen[u] == h) {
                            dup = 1;
                            break;
                        }
                    if (dup) continue;
                    seen[ns++] = h;
                    if (F->ho[h] < F->ho[h + 1]) {
                        rg[k][0] = F->ho[h];
                        rg[k][1] = F->ho[h + 1];
                        k++;
                    }
                }
        return k;
    }
    const int *G = F->G;
    int x0 = c[0] - R < 0 ? 0 : c[0] - R, x1 = c[0] + R >= G[0] ? G[0] - 1 : c[0] + R;
    if (x0 > x1) return 0;
    for (int z = c[2] - R; z <= c[2] + R; z++) {
        if (z < 0 || z >= G[2]) continue;
        for (int y = c[1] - R; y <= c[1] + R; y++) {
            if (y < 0 || y >= G[1]) continue;
            long row = G[0] * (y + (long)G[1] * z);
            int s0 = F->ho[row + x0], s1 = F->ho[row + x1 + 1];
            if (s0 < s1) {
                rg[k][0] = s0;
                rg[k][1] = s1;
                k++;
            }
        }
    }
    return k;
}

static void fluCellOf(const Flu *F, const double *p, int *c) {
    for (int a = 0; a < 3; a++) {
        c[a] = (int)floor((p[a] - F->glo[a]) * F->gih);
        if (!F->hmask) {
            if (c[a] < 0) c[a] = 0;
            if (c[a] >= F->G[a]) c[a] = F->G[a] - 1;
        }
    }
}

/* ---- 액체 입자 고리를 여러 스레드로 (Fluwery) — 입자마다 자기 자리만 쓰는 고리 (야코비) 만 · 결과는 한 스레드와 똑같음
 *   스레드 수 = 코어 수 − 1 (≤ 7 · JDH_FLU_THREADS 로 바꿈 · 1 = 끔) · 쉴 때는 잠듦 · 입자가 적으면 (≤ 600) 그냥 한
 *     스레드 · wasm 은 한 스레드 */
typedef struct {
    Flu *F;
    double ir, sc, att, hh, h6, gm, ad, pr, h;
    int nb;
} FluCx;

typedef void (*PForFn)(void *, int, int);
static void pforT(int n, PForFn fn, void *cx, int mn);
#define pfor(n, fn, cx) pforT(n, fn, cx, 600)
#if defined(__wasm__) || defined(__EMSCRIPTEN__)
static void pforT(int n, PForFn fn, void *cx, int mn) {
    (void)mn;
    fn(cx, 0, n);
}

void jb_set_max_core(int n) { (void)n; } /* HTML: 스레드 없음 — 늘 1 */

int jb_core_count(void) { return 4096; } /* HTML: run setCore 는 아무것도 하지 않음 (코어 밖 로그도 없음) */

void jb_pin_thread(const int *core, int n) {
    (void)core;
    (void)n;
}

int jb_max_core(void) { return 1; }
#else
#include <sched.h>
/* PF_USE = 쓰는 코어 수 (본 스레드 포함 · jaw.setMaxCore) · PF_T = 이번 나눔에 쓴 수 */
static int PF_NT = -1, PF_n, PF_gen, PF_left, PF_T = 1, PF_CORES, PF_USE, PF_SEEN0[257];
static PForFn PF_fn;
static void *PF_cx;
static pthread_mutex_t PF_M = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t PF_C = PTHREAD_COND_INITIALIZER, PF_D = PTHREAD_COND_INITIALIZER;
/* 나눔이 잇달아 올 때 (3D 한 장면에 수십 번) 잠들었다 깨는 값 (한 번에 0.1 ms 안팎) 이 일보다 커지지 않게, 잠들기
 * 전에 잠깐 (0.1 ms) 다음 일을 지켜봄 — 코어가 4 개 이상일 때만 · JDH_NOSPIN=1 끔 */
#if defined(__x86_64__) || defined(__i386__)
#define PF_RELAX() __builtin_ia32_pause()
#elif defined(__aarch64__)
#define PF_RELAX() __asm__ volatile("yield")
#else
#define PF_RELAX() ((void)0)
#endif
static int PF_SPIN;

static int pfSpin(const int *v, int x, int eq) { /* *v == x (eq) 또는 != x 가 될 때까지 잠깐 · 되면 1 */
    if (!PF_SPIN) return 0;
    double t0 = 0;
    for (int i = 1;; i++) {
        if ((__atomic_load_n(v, __ATOMIC_ACQUIRE) == x) == eq) return 1;
        PF_RELAX();
        if (!(i & 63)) {
            double t = rt_mono();
            if (t0 == 0) t0 = t;
            else if (t - t0 > 0.1) return 0;
        }
    }
}

/* 일을 일꾼 수의 4 배로 잘게 나누고 먼저 끝난 쪽이 다음 조각을 가져감 — 늦은 일꾼 (다른 프로그램에 코어를 뺏김 · 그
 * 구간만 무거움) 하나를 모두가 기다리지 않게 */
static int PF_next, PF_parts;

static void pfTake(PForFn fn, void *cx, int n, int P) {
    for (;;) {
        int q = __atomic_fetch_add(&PF_next, 1, __ATOMIC_RELAXED);
        if (q >= P) return;
        int i0 = (int)((long long)n * q / P), i1 = (int)((long long)n * (q + 1) / P);
        if (i1 > i0) fn(cx, i0, i1);
    }
}

static void *pfWork(void *a) {
    jb_thread_prio(-1); /* 일꾼은 그리는 스레드보다 낮게 (코어를 다 차지해도 그리기가 밀리지 않게) */
    int k = (int)(intptr_t)a, seen = PF_SEEN0[k]; /* 나중에 만든 일꾼이 지난 일을 다시 하지 않게 (만들 때의 번호부터) */
    for (;;) {
        pfSpin(&PF_gen, seen, 0);
        pthread_mutex_lock(&PF_M);
        while (PF_gen == seen) pthread_cond_wait(&PF_C, &PF_M);
        seen = PF_gen;
        PForFn fn = PF_fn;
        void *cx = PF_cx;
        int n = PF_n, T = PF_T, P = PF_parts;
        pthread_mutex_unlock(&PF_M);
        if (k < T) pfTake(fn, cx, n, P); /* 코어 수를 줄였으면 남는 일꾼은 쉼 */
        pthread_mutex_lock(&PF_M);
        if (__atomic_sub_fetch(&PF_left, 1, __ATOMIC_RELEASE) == 0) pthread_cond_signal(&PF_D);
        pthread_mutex_unlock(&PF_M);
    }
    return NULL;
}

/* 일꾼 만들기 · jaw.setMaxCore — want 0 = 자동 (코어 수 · 8 까지 · JDH_FLU_THREADS 가 있으면 그것) · 코어보다 크면
 * 코어 수 · 일꾼은 모자랄 때만 더 만듦 (줄이면 남는 일꾼은 쉼) */
static void pfInit(int want) {
    if (!PF_CORES) {
#ifdef _WIN32
        const char *np = getenv("NUMBER_OF_PROCESSORS");
        PF_CORES = np ? atoi(np) : 1;
#else
        PF_CORES = jb_core_count();
#endif
        if (PF_CORES < 1) PF_CORES = 1;
        if (PF_CORES > 256) PF_CORES = 256;
        PF_SPIN = PF_CORES >= 4 && !getenv("JDH_NOSPIN");
    }
    int c = want;
    if (c <= 0) {
        const char *e = getenv("JDH_FLU_THREADS");
        c = e && *e ? atoi(e) : PF_CORES;
        if (c > 8) c = 8;
    }
    if (c > PF_CORES) c = PF_CORES;
    if (c < 1) c = 1;
    if (PF_NT < 0) PF_NT = 0;
    while (PF_NT + 1 < c) {
        pthread_t t;
        pthread_attr_t at;
        pthread_attr_init(&at);
        pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
        PF_SEEN0[PF_NT + 1] = PF_gen;
        int ok = !pthread_create(&t, &at, pfWork, (void *)(intptr_t)(PF_NT + 1));
        pthread_attr_destroy(&at);
        if (!ok) break;
        PF_NT++;
    }
    PF_USE = c < PF_NT + 1 ? c : PF_NT + 1;
}

/* 처음 만들기는 한 번만 — 지형 굽기 스레드와 본 스레드가 동시에 처음 부르면 일꾼이 두 벌 생겨 PF_left 가 음수 →
 * 영원히 기다림 */
static pthread_mutex_t PF_I = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t PF_U = PTHREAD_MUTEX_INITIALIZER; /* 다른 스레드가 쓰는 중이거나 안에서 또 부르면 한 스레드로 */

void jb_set_max_core(int n) { /* 나눔이 도는 중이면 끝날 때까지 기다렸다 바꿈 (새 일꾼이 지난 일 번호를 받지 않게) */
    pthread_mutex_lock(&PF_I);
    pthread_mutex_lock(&PF_U);
    pfInit(n);
    pthread_mutex_unlock(&PF_U);
    pthread_mutex_unlock(&PF_I);
}

int jb_max_core(void) {
    pthread_mutex_lock(&PF_I);
    if (PF_NT < 0) pfInit(0);
    int u = PF_USE;
    pthread_mutex_unlock(&PF_I);
    return u;
}

static void pforT(int n, PForFn fn, void *cx, int mn) { /* mn = 이보다 적으면 한 스레드 */
    pthread_mutex_lock(&PF_I);
    if (PF_NT < 0) pfInit(0);
    pthread_mutex_unlock(&PF_I);
    if (!PF_NT || PF_USE <= 1 || n <= mn) {
        fn(cx, 0, n);
        return;
    }
    if (pthread_mutex_trylock(&PF_U)) {
        fn(cx, 0, n);
        return;
    }
    int T = PF_USE < PF_NT + 1 ? PF_USE : PF_NT + 1;
    pthread_mutex_lock(&PF_M);
    PF_fn = fn;
    PF_cx = cx;
    PF_n = n;
    PF_T = T;
    PF_next = 0;
    PF_parts = n < T * 4 ? n : T * 4;
    int P = PF_parts;
    __atomic_store_n(&PF_left, PF_NT, __ATOMIC_RELAXED);
    __atomic_add_fetch(&PF_gen, 1, __ATOMIC_RELEASE);
    pthread_cond_broadcast(&PF_C);
    pthread_mutex_unlock(&PF_M);
    pfTake(fn, cx, n, P);
    pfSpin(&PF_left, 0, 1);
    pthread_mutex_lock(&PF_M);
    while (PF_left) pthread_cond_wait(&PF_D, &PF_M);
    pthread_mutex_unlock(&PF_M);
    pthread_mutex_unlock(&PF_U);
}
#endif
void jb_pfor(int n, void (*fn)(void *, int, int), void *cx, int mn) { pforT(n, fn, cx, mn); }

static void flNb(void *cx, int i0, int i1) {
    Flu *F = cx;
    double h2 = F->h * F->h;
    int rg[125][2];
    for (int i = i0; i < i1; i++) {
        if (F->slp[i] >= FLU_ZZ && !F->nbAll) continue; /* 잠든 입자: 목록 그대로 (자리가 안 바뀜) */
        double *p = &F->xp[i * 3];
        int c[3], cnt = 0, *L = &F->nbr[i * FLU_NB];
        fluCellOf(F, p, c);
        int nr = fluRanges(F, c, 1, rg);
        for (int t = 0; t < nr && cnt < FLU_NB; t++)
            for (int s2 = rg[t][0]; s2 < rg[t][1] && cnt < FLU_NB; s2++) {
                int j = F->hs[s2];
                if (j == i) continue;
                double *q = &F->xp[j * 3], d0 = q[0] - p[0], d1 = q[1] - p[1], d2 = q[2] - p[2];
                if (d0 * d0 + d1 * d1 + d2 * d2 < h2) L[cnt++] = j;
            }
        F->nn[i] = (unsigned char)cnt;
    }
}

/* 칸 크기 h 의 격자 (액체를 감싸는 상자 · 세어 늘어놓기 · 넓게 흩어지면 해시) → 입자마다 이웃 목록 */
static void fluNeigh(Flu *F) {
    int n = F->n;
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int i = 0; i < n; i++)
        for (int a = 0; a < 3; a++) {
            double v = F->xp[i * 3 + a];
            if (v < lo[a]) lo[a] = v;
            if (v > hi[a]) hi[a] = v;
        }
    F->gih = 1 / F->h;
    long tot = 1;
    for (int a = 0; a < 3; a++) {
        F->G[a] = (int)((hi[a] - lo[a]) * F->gih) + 1;
        tot *= F->G[a];
        F->glo[a] = lo[a];
    }
    F->hmask = 0;
    /* 몇 방울이 멀리 튐 → 빈 칸만 많은 격자 대신 해시 */
    if (tot > 8L * n + 4096) {
        long hs = 1;
        while (hs < 2L * n) hs <<= 1;
        F->hmask = (int)(hs - 1);
        tot = hs;
    }
    if (tot + 1 > F->hsz) {
        F->hsz = (int)(tot + 1);
        F->ho = jb_realloc(F->ho, sizeof(int) * (F->hsz + 1));
    }
    memset(F->ho, 0, sizeof(int) * (tot + 1));
    for (int i = 0; i < n; i++) {
        int c[3];
        fluCellOf(F, &F->xp[i * 3], c);
        F->hc[i] = fluKey(F, c[0], c[1], c[2]);
        F->ho[F->hc[i] + 1]++;
    }
    for (long k = 0; k < tot; k++) F->ho[k + 1] += F->ho[k];
    {
        static int *fill;
        static long cf;
        if (tot > cf) {
            cf = tot;
            fill = jb_realloc(fill, sizeof(int) * cf);
        }
        memcpy(fill, F->ho, sizeof(int) * tot);
        for (int i = 0; i < n; i++) F->hs[fill[F->hc[i]]++] = i;
    }
    if (++F->reord >= 16) { /* 가끔 입자를 칸 차례로 다시 늘어놓음 (이웃이 메모리에서도 가까움 = 캐시) */
        F->reord = 0;
        double *t = F->dp;
        double *arr[3] = {F->x, F->xp, F->v};
        for (int k = 0; k < 3; k++) {
            for (int s2 = 0; s2 < n; s2++) memcpy(&t[s2 * 3], &arr[k][F->hs[s2] * 3], sizeof(double) * 3);
            memcpy(arr[k], t, sizeof(double) * 3 * n);
        }
        double *arr1[2] = {F->lam, F->rho}; /* 잠든 입자는 λ · 밀도를 다시 안 구하므로 같이 옮김 */
        for (int k = 0; k < 2; k++) {
            for (int s2 = 0; s2 < n; s2++) t[s2] = arr1[k][F->hs[s2]];
            memcpy(arr1[k], t, sizeof(double) * n);
        }
        {
            unsigned char *sl = (unsigned char *)F->crn;
            for (int s2 = 0; s2 < n; s2++) sl[s2] = F->slp[F->hs[s2]];
            memcpy(F->slp, sl, n);
        }
        F->nbAll = 1; /* 번호가 바뀜 → 잠든 입자 목록도 다시 */
        int *hc2 = (int *)F->imp;
        for (int s2 = 0; s2 < n; s2++) hc2[s2] = F->hc[F->hs[s2]];
        memcpy(F->hc, hc2, sizeof(int) * n);
        for (int s2 = 0; s2 < n; s2++) F->hs[s2] = s2;
    }
    pfor(n, flNb, F); /* 입자마다 이웃 목록 (자기 칸만 씀 → 여러 스레드) */
    F->nbAll = 0;
}

#define FLU_SPL 1.2 /* 이보다 빠르게 (단위/초) 부딪혀야 튐 */
#define FLU_RUN 0.3 /* 벽으로 이보다 빠르게 밀려와야 타고 오름 (잔잔한 물의 떨림은 빼고) */

/* 입자 I0 ~ I1 − 1 (fin 이 아니면 입자마다 자기 자리만 씀 → 여러 스레드) */
static void fluSolidP(Flu *F, Obj **B, int nb, double h, int fin, int rec, int I0, int I1) {
    double pr = 0.5 * F->sp, ip = F->mass > 0 ? 1 / F->mass : 0;
    for (int i = I0; i < I1; i++) {
        if (F->slp[i] >= FLU_ZZ) continue; /* 잠든 입자 (몸이 다가오면 먼저 깨움) */
        double *x = &F->xp[i * 3], xo[3];
        memcpy(xo, &F->x[i * 3], sizeof xo);
        /* 입자는 몸 밖으로 · 몸은 다가오던 속도만큼의 충격량만 받음 (위치로 밀면 가벼운 몸이 튕겨 나감) */
        for (int j = 0; j < nb; j++) {
            BCache *k = &BCC[j];
            if (k->skip) continue;
            double nr[3], dep;
            if (!pbHitC(k, x, pr, nr, &dep)) continue;
            /* 가운데가 상자 안: 가장 가까운 면이 아니라 들어온 쪽 면으로 (바닥에 붙은 벽 밑으로 새지 않게) */
            if (!k->ball && dep > pr) {
                double dl[3] = {x[0] - k->c[0], x[1] - k->c[1], x[2] - k->c[2]},
                       dq[3] = {xo[0] - k->c[0], xo[1] - k->c[1], xo[2] - k->c[2]}, l[3], lo[3], nl[3] = {0, 0, 0};
                mvRT(k->R, dl, l);
                mvRT(k->R, dq, lo);
                int ax = -1;
                double best = 0;
                for (int a = 0; a < 3; a++) {
                    double o = fabs(lo[a]) - k->h[a];
                    if (o > best) {
                        best = o;
                        ax = a;
                    }
                }
                if (ax >= 0) {
                    double s = lo[ax] < 0 ? -1 : 1;
                    nl[ax] = s;
                    dep = k->h[ax] + pr - l[ax] * s;
                    mvR(k->R, nl, nr);
                }
            }
            double *bv = k->o->m3->bvel, vn = 0;
            for (int a = 0; a < 3; a++) vn += ((x[a] - xo[a]) / h - bv[a]) * nr[a];
            /* 튀기기: 빠르게 부딪힌 입자 (풀기 뒤 일부 되튐) */
            if (rec && vn < -FLU_SPL) {
                float *im = &F->imp[i * 3];
                for (int a = 0; a < 3; a++) im[a] += (float)(nr[a] * -vn);
            }
            /* 벽 타고 오름: 벽에 밀려온 물은 벽을 따라 위로 (벽 쪽 운동량이 위로 바뀜) */
            if (rec && vn < -FLU_RUN && fabs(nr[1]) < 0.8) {
                double t[3] = {-nr[1] * nr[0], 1 - nr[1] * nr[1], -nr[1] * nr[2]}, tl = sqrt(dot3g(t, t)),
                       sp2 = -vn - FLU_RUN;
                float *wu = &F->wup[i * 3];
                if (sp2 * sp2 > (double)wu[0] * wu[0] + (double)wu[1] * wu[1] + (double)wu[2] * wu[2])
                    for (int a = 0; a < 3; a++) wu[a] = (float)(t[a] / tl * sp2);
            }
            double w = ip + k->im; /* 입자만 밖으로 (몸이 받는 힘은 fluBuoy 의 부력 + 부딪는 충격량) */
            for (int a = 0; a < 3; a++) x[a] += nr[a] * dep;
            if (fin && vn < -1.0 && k->im > 0 && ip > 0 && !ARCADE) { /* ARCADE: 몸은 안 밂 */
                double jn = -(vn + 1.0) / w; /* 튀기는 것만 (가만히 받치는 힘은 부력이 함) */
                for (int a = 0; a < 3; a++) bv[a] -= nr[a] * jn * k->im;
            }
        }
        if (nTERS) terSoftPush(x, &F->x[i * 3], pr, 0.1, NULL); /* Terra 땅 (위치만 밖으로 · 들어오던 속도 없앰) */
        for (int q = 0; q < nMBS && fin; q++) {
            Memb *M = MBS[q];
            int i0, i1, j0, j1;
            if (x[1] > M->y0 + 3 * (M->w + M->d) || x[1] < M->y0 - 3 * (M->w + M->d)) continue;
            mbRange(M, x, pr + M->pr, &i0, &i1, &j0, &j1);
            /* ARCADE: 막은 안 밂 */
            for (int jj = j0; jj <= j1; jj++)
                for (int ii = i0; ii <= i1; ii++) {
                    int a = ii + jj * (M->nx + 1);
                    ppHit(x, ip, &M->x[a * 3], M->pin[a] || ARCADE ? 0 : M->im, pr + M->pr);
                }
        }
    }
}

typedef struct {
    Flu *F;
    Obj **B;
    int nb, rec;
    double h;
} FluSC;

static void flSolidCb(void *cx, int i0, int i1) {
    FluSC *X = cx;
    fluSolidP(X->F, X->B, X->nb, X->h, 0, X->rec, i0, i1);
}

/* jook 몸 · 고무막 · 소프트바디 입자와 서로 밀어냄 (몸 · 입자는 질량 비대로) · rec = 부딪힌 빠르기를 imp 에 (첫 번만)
 * */
static void fluSolid(Flu *F, Obj **B, int nb, double h, int fin, int rec) {
    double pr = 0.5 * F->sp, ip = F->mass > 0 ? 1 / F->mass : 0;
    /* 마지막 반복은 몸에 충격량도 줌 (한 스레드) */
    if (fin) fluSolidP(F, B, nb, h, 1, rec, 0, F->n);
    else {
        FluSC X = {F, B, nb, rec, h};
        pfor(F->n, flSolidCb, &X);
    }
    if (!F->n || !fin) return;
    double ih = F->gih;
    int rg[125][2];
    for (int j = 0; j < nb; j++) { /* 소프트바디: 겉 입자마다 둘레 칸의 액체 입자 (fluNeigh 의 격자) */
        SB *b = sbOf(B[j]);
        if (!b) continue;
        double rr = pr + b->pr;
        for (int p = 0; p < b->np; p++) {
            if (!b->surf[p] || sbNC(b, B[j]->soft, p)) continue;
            double *y = &b->x[p * 3];
            int c[3], R = (int)ceil(rr * ih), out = 0;
            for (int a = 0; a < 3; a++) {
                c[a] = (int)floor((y[a] - F->glo[a]) * ih);
                if (!F->hmask && (c[a] + R < 0 || c[a] - R >= F->G[a])) out = 1;
            }
            if (out) continue;
            int nr = fluRanges(F, c, R, rg);
            /* ARCADE: 말랑한 몸은 안 밂 */
            for (int t = 0; t < nr; t++)
                for (int s = rg[t][0]; s < rg[t][1]; s++) ppHit(&F->xp[F->hs[s] * 3], ip, y, ARCADE ? 0 : b->im, rr);
        }
    }
}

static int cmpFloat(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

/* 아르키메데스: 몸 둘레 물 높이 (아래에서 이어진 덩어리의 맨 위) 아래로 잠긴 몫 (4×4×4 점) → 액체 밀도 × 잠긴 부피 ×
 * g 위로 + 액체 속도 쪽 끌림 */
static void fluBuoy(Flu *F, Obj **B, int nb, double h) {
    if (ARCADE) return; /* jook.setArcadePhysics: 부력 · 끌림 없음 */
    double g = BOX_G * boxGrav;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j];
        if (k->skip || k->im <= 0) continue;
        double R = k->rad + 2 * F->h, top = -1e30, vf[3] = {0, 0, 0}, sw = 0, lo = 1e30;
        int ny = 0;
        static float *YS;
        static int YC;
        if (YC < F->n) {
            YC = F->n;
            YS = jb_realloc(YS, sizeof(float) * YC);
        }
        for (int i = 0; i < F->n; i++) { /* 몸 둘레 기둥 안의 덩어리 입자 (이웃 8 이상 = 튄 물방울 아님) */
            double *x = &F->xp[i * 3], dx = x[0] - k->c[0], dz = x[2] - k->c[2];
            if (dx * dx + dz * dz > R * R || F->nn[i] < 8) continue;
            if (fabs(x[1] - k->c[1]) < k->rad + F->h) {
                sw += 1;
                for (int a = 0; a < 3; a++) vf[a] += F->v[i * 3 + a];
            }
            /* 수면은 몸 둘레 고리의 고인 물로만 (몸 위에 쌓이거나 옆면을 타고 흘러내리는 물 · 물줄기는 빼고) */
            double *vi = &F->v[i * 3];
            if (dx * dx + dz * dz < k->rad * k->rad || dot3g(vi, vi) > 1.44) continue;
            YS[ny++] = (float)x[1];
        }
        if (!ny) continue;
        /* 수면 = 아래에서부터 끊기지 않고 이어진 물의 맨 위 (몸 위에 떨어져 쌓이는 물줄기는 몸 때문에 끊겨 빠짐 →
         * 물줄기가 몸을 띄우지 않음) */
        qsort(YS, ny, sizeof(float), cmpFloat);
        lo = YS[0];
        top = YS[0];
        for (int q = 1; q < ny; q++) {
            if (YS[q] - top > 2 * F->h) break;
            top = YS[q];
        }
        top += 0.5 * F->sp;
        double fr = 0;
        int N = 4, cnt = 0;
        for (int z = 0; z < N; z++)
            for (int y = 0; y < N; y++)
                for (int x = 0; x < N; x++) {
                    double l[3] = {((x + 0.5) / N * 2 - 1), ((y + 0.5) / N * 2 - 1), ((z + 0.5) / N * 2 - 1)}, w[3];
                    if (k->ball) {
                        if (dot3g(l, l) > 1) continue;
                        for (int a = 0; a < 3; a++) w[a] = l[a] * k->rad;
                    } else {
                        double s[3] = {l[0] * k->h[0], l[1] * k->h[1], l[2] * k->h[2]};
                        mvR(k->R, s, w);
                    }
                    double py = k->c[1] + w[1];
                    cnt++;
                    if (py < top && py > lo - F->sp) fr += 1;
                }
        /* 몸 위에 얹힌 물의 무게 (수면보다 위 · 몸 바로 위 · 고인 물): 입자는 몸 밖으로만 밀리고 몸은 힘을 안 받았음
         * → 물줄기를 맞으면 쌓인 물만큼 눌려 가라앉음 */
        {
            int on = 0;
            double r2 = k->rad * k->rad, yt = k->c[1] + k->rad + 6 * F->h;
            for (int i = 0; i < F->n; i++) {
                double *x = &F->xp[i * 3], dx = x[0] - k->c[0], dz = x[2] - k->c[2];
                if (x[1] <= top || x[1] <= k->c[1] || x[1] > yt || dx * dx + dz * dz > r2) continue;
                double *vi = &F->v[i * 3];
                if (dot3g(vi, vi) < 1.44) on++;
            }
            if (on) k->o->m3->bvel[1] -= on * F->mass * g * k->im * h;
        }
        if (!cnt || fr <= 0) continue;
        fr /= cnt;
        if (sw > 0)
            for (int a = 0; a < 3; a++) vf[a] /= sw;
        double V = k->ball ? 4.0 / 3 * M_PI * k->rad * k->rad * k->rad : 8 * k->h[0] * k->h[1] * k->h[2],
               *bv = k->o->m3->bvel;
        bv[1] += F->dens * V * fr * g * k->im * h;
        double dr = 1 - exp(-h * (1.5 + 6 * F->visc) * fr * F->dens * V * k->im); /* 가벼운 몸일수록 빨리 액체 속도로 */
        for (int a = 0; a < 3; a++) bv[a] += (vf[a] - bv[a]) * dr;
    }
}
