/* gfx/g08_fluwery.c — Fluwery 액체 — 입자 (PBF · 스레드 · 구역 바람)
 * gfx.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- Fluwery (Use Fluwery call fl; · obJector 의 액체) ----------
 *   PBF (Position Based Fluids · Macklin · Müller 2013): 입자마다 이웃 밀도가 처음 (정지) 밀도와 같아지게 위치를 고침 → 비압축 액체 · 부력 · 튐이 저절로
 *   fl.setLiquid([x, y, z], [w, h, d], "id", 색): 상자 안을 입자 (간격 fl.setSpacing · 기본 0.12) 로 채움 · fl.pour("id", [x, y, z], [vx, vy, vz], 초당 개수) 붓기 · fl.stopPour
 *   fl.setFluidMate("머티리얼", 점성, 표면장력) → jook.setObjMaterialAs("액체", "머티리얼") = 밀도 (머티리얼) · 점성 · 표면장력
 *   jook 몸 (상자 · 공 · 회전) · 소프트바디 입자 · 고무막 입자와 서로 밀어냄 (몸은 속도도 받음 = 뜨고 가라앉음) · 그림 = 입자 밀도의 등치면 (m3_iso) · 반투명 */
typedef struct Flu { const char *id; Model3 *md; int n, cap; double *x, *xp, *v, *lam, *dp, *rho; float *pw, *pg, *pr; int *nbr; unsigned char *nn; int *hc, *hs, *ho, hsz, reord, G[3], hmask; double glo[3], gih;
    double sp, h, h2, kp, kg, rho0, eps, wq, mass, dens, visc, ten, P[3]; char color[8]; int pour, spn; double ep[3], ev[3], rate, acc; double fI;
    float *fld; int fcap; double (*tri)[3]; int tcap; float *imp, *crn; unsigned char *slp; int nbAll; float *wup;
    int mode, emode, lvl, lnx, lny, lnz, gx, gz, nrp, hfresh; double hg, asd, fx0, fz0, fw, fd, y0, cx, cz, vol, tv, rpt, rp[16][5]; double *hh, *hv, *hd, *hn, *spa, *hp; double clar; double *su, *sw; double *hf, *hq, of0, oclr, ofm; int omet, uclar; double jx, jz, ja, jt; } Flu;   /* 0.9.6 액체 방식: mode = fl.setMode (FM_*) · emode = 지금 쓰는 방식 (거리 단순화 lvl 단계 아래) · lnx·lny·lnz = setLiquid 의 입자 격자 · 바닥 넓이 fx0 ~ fx0+fw · fz0 ~ fz0+fd · 바닥 y0
         · 높이장 gx × gz 칸 (cx × cz) · hh = 칸의 높이 (물 + 몸이 밀어낸 몫) · hv = 수면 빠르기 · hd = 몸이 밀어낸 높이 (지난 걸음) · hn = 이번 걸음 · vol = 물 부피 (입자가 아닐 때) · tv = 시각 · rp = visual 의 둥근 물결 [x, z, 시작, 높이, 빠르기] · asd = setAutoSimplify (id 마다 · −1 = 전체 값) */   /* slp = 조용한 걸음 수 (FLU_ZZ 이상 = 잠 · 계산 안 함) · nbAll = 다음 걸음에 잠든 입자 이웃도 다시 찾음 · wup = 벽 타고 오를 속도 (벽을 따라 위쪽 · 이 걸음) */   /* imp = 이 걸음에 벽 · 몸에 부딪힌 빠르기 (법선 × 속력 · 튀기기) */
static Flu **FLS; static int nFLS; static double FLU_SP = 0.12;
#define FLU_NB 64          /* 입자마다 이웃 수 한도 */
#define FLU_MAX 16000      /* 액체 하나의 입자 수 한도 */
#define FLU_TRI 400000     /* 표면 삼각형 한도 */
#define FLU_SHEET 17      /* 이웃 수가 이보다 적은 입자 = 얇은 물 (덩어리 속 ≈ 26 · 겉면 ≈ 17 · 한 겹 ≈ 8) */
#define FLU_SHEETK 1.8
#define FLU_RS 2.6        /* 표면 장의 입자 반지름 = 간격 × 이만큼 (클수록 겉면이 매끈 · 표면장력이 있는 물은 입자 하나하나의 혹이 보이지 않음 · 예전 2) */
#define FLU_CS 0.5         /* 표면 격자 칸 = 입자 간격 × 이만큼 (작을수록 폴리곤이 많고 매끈함) */
#define FLU_GMAX (128L * 128 * 128)   /* 표면 격자 칸 수 한도 (넘으면 칸을 키움) */
#define FLU_ZZ 36          /* 덩어리 속 입자가 이만큼 걸음 (0.6 초) 조용하면 잠 */
#define FLU_NNI 20         /* 이웃이 이만큼 이상 = 덩어리 속 (겉 · 벽 · 바닥에 닿은 입자는 늘 깨어 있음) */
static inline double fluW(const Flu *F, double r2) { if (r2 >= F->h2) return 0; double q = F->h2 - r2; return F->kp * q * q * q; }
static inline double fluG(const Flu *F, double r) { if (r >= F->h || r <= 1e-12) return 0; double q = F->h - r; return F->kg * q * q; }   /* spiky 기울기 크기 (r̂ 방향) */
static Flu *fluOf(const char *id) { for (int q = 0; q < nFLS; q++) if (FLS[q]->id == id) return FLS[q]; return NULL; }
static void fluFree(Flu *F) { free(F->hq); free(F->hf); free(F->su); free(F->sw); free(F->spa); free(F->hp); free(F->hh); free(F->hv); free(F->hd); free(F->hn); free(F->x); free(F->xp); free(F->v); free(F->lam); free(F->dp); free(F->rho); free(F->nbr); free(F->pw); free(F->pg); free(F->pr); free(F->nn); free(F->hc); free(F->hs); free(F->ho); free(F->fld); free(F->tri); free(F->imp); free(F->crn); free(F->slp); free(F->wup); free(F); }
static void fluGrow(Flu *F, int need) {
    if (need <= F->cap) return; int c = F->cap ? F->cap : 256; while (c < need) c *= 2; if (c > FLU_MAX) c = FLU_MAX; F->cap = c;
    F->x = jb_realloc(F->x, sizeof(double) * 3 * c); F->xp = jb_realloc(F->xp, sizeof(double) * 3 * c); F->v = jb_realloc(F->v, sizeof(double) * 3 * c); F->dp = jb_realloc(F->dp, sizeof(double) * 3 * c);
    F->lam = jb_realloc(F->lam, sizeof(double) * c); F->imp = jb_realloc(F->imp, sizeof(float) * 3 * c); F->crn = jb_realloc(F->crn, sizeof(float) * 3 * c); F->rho = jb_realloc(F->rho, sizeof(double) * c); F->nbr = jb_realloc(F->nbr, sizeof(int) * FLU_NB * c); F->pw = jb_realloc(F->pw, sizeof(float) * FLU_NB * c); F->pg = jb_realloc(F->pg, sizeof(float) * FLU_NB * c); F->pr = jb_realloc(F->pr, sizeof(float) * FLU_NB * c); F->nn = jb_realloc(F->nn, c); F->slp = jb_realloc(F->slp, c); F->wup = jb_realloc(F->wup, sizeof(float) * 3 * c); F->hc = jb_realloc(F->hc, sizeof(int) * c); F->hs = jb_realloc(F->hs, sizeof(int) * c);
}
static void fluCalib(Flu *F) {   /* 간격 sp 의 격자 가운데 입자의 밀도 = 정지 밀도 · 완화 ε · 표면 등치값 */
    F->h = 1.8 * F->sp; F->h2 = F->h * F->h; F->kp = 315.0 / (64 * M_PI * pow(F->h, 9)); F->kg = -45.0 / (M_PI * pow(F->h, 6)); double r0 = 0, g2 = 0; int R = 3;
    for (int z = -R; z <= R; z++) for (int y = -R; y <= R; y++) for (int x = -R; x <= R; x++) {
        double d2 = (x * x + y * y + z * z) * F->sp * F->sp; r0 += fluW(F, d2);
        double r = sqrt(d2), g = fluG(F, r); g2 += g * g;
    }
    F->rho0 = r0; F->eps = 0.15 * g2 / (r0 * r0); F->wq = fluW(F, 0.04 * F->h * F->h);
    double Rs = FLU_RS * F->sp, fc = 0;   /* 표면: 입자마다 (1 − r²/R²)³ 를 더한 장 · 격자 칸 가운데 값의 반 */
    for (int z = -R; z <= R; z++) for (int y = -R; y <= R; y++) for (int x = -R; x <= R; x++) {
        double d2 = ((x + 0.5) * (x + 0.5) + (y + 0.5) * (y + 0.5) + (z + 0.5) * (z + 0.5)) * F->sp * F->sp, q = 1 - d2 / (Rs * Rs); if (q > 0) fc += q * q * q;
    }
    F->fI = 0.5 * fc;
}
static inline unsigned fluHash(int x, int y, int z) { return (unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ (unsigned)z * 83492791u; }
static inline int fluKey(const Flu *F, int x, int y, int z) {   /* 칸 번호: 촘촘한 격자면 그대로 · 넓게 흩어졌으면 해시 (통 hmask + 1 개) */
    if (F->hmask) return (int)(fluHash(x, y, z) & (unsigned)F->hmask);
    return x + F->G[0] * (y + F->G[1] * z);
}
/* 둘레 칸 (반지름 R 칸) 의 입자 차례 구간들 — 촘촘한 격자 = x 로 이어진 줄 · 해시 = 겹치지 않는 통 */
static int fluRanges(const Flu *F, const int *c, int R, int (*rg)[2]) {
    int k = 0;
    if (F->hmask) {
        int seen[125], ns = 0; if (R > 2) R = 2;
        for (int z = c[2] - R; z <= c[2] + R; z++) for (int y = c[1] - R; y <= c[1] + R; y++) for (int x = c[0] - R; x <= c[0] + R; x++) {
            int h = fluKey(F, x, y, z), dup = 0; for (int u = 0; u < ns; u++) if (seen[u] == h) { dup = 1; break; } if (dup) continue; seen[ns++] = h;
            if (F->ho[h] < F->ho[h + 1]) { rg[k][0] = F->ho[h]; rg[k][1] = F->ho[h + 1]; k++; }
        }
        return k;
    }
    const int *G = F->G; int x0 = c[0] - R < 0 ? 0 : c[0] - R, x1 = c[0] + R >= G[0] ? G[0] - 1 : c[0] + R; if (x0 > x1) return 0;
    for (int z = c[2] - R; z <= c[2] + R; z++) { if (z < 0 || z >= G[2]) continue;
        for (int y = c[1] - R; y <= c[1] + R; y++) { if (y < 0 || y >= G[1]) continue;
            long row = G[0] * (y + (long)G[1] * z); int s0 = F->ho[row + x0], s1 = F->ho[row + x1 + 1]; if (s0 < s1) { rg[k][0] = s0; rg[k][1] = s1; k++; }
        } }
    return k;
}
static void fluCellOf(const Flu *F, const double *p, int *c) {
    for (int a = 0; a < 3; a++) { c[a] = (int)floor((p[a] - F->glo[a]) * F->gih); if (!F->hmask) { if (c[a] < 0) c[a] = 0; if (c[a] >= F->G[a]) c[a] = F->G[a] - 1; } }
}
/* ---- 액체 입자 고리를 여러 스레드로 (Fluwery) — 입자마다 자기 자리만 쓰는 고리 (야코비) 만 · 결과는 한 스레드와 똑같음
 *   스레드 수 = 코어 수 − 1 (≤ 7 · JDH_FLU_THREADS 로 바꿈 · 1 = 끔) · 쉴 때는 잠듦 · 입자가 적으면 (≤ 600) 그냥 한 스레드 · wasm 은 한 스레드 */
typedef struct { Flu *F; double ir, sc, att, hh, h6, gm, ad, pr, h; int nb; } FluCx;
typedef void (*PForFn)(void *, int, int);
static void pforT(int n, PForFn fn, void *cx, int mn);
#define pfor(n, fn, cx) pforT(n, fn, cx, 600)
#if defined(__wasm__) || defined(__EMSCRIPTEN__)
static void pforT(int n, PForFn fn, void *cx, int mn) { (void)mn; fn(cx, 0, n); }
void jb_set_max_core(int n) { (void)n; }   /* HTML: 스레드 없음 — 늘 1 */
int jb_core_count(void) { return 4096; }   /* HTML: run setCore 는 아무것도 하지 않음 (코어 밖 로그도 없음) */
void jb_pin_thread(const int *core, int n) { (void)core; (void)n; }
int jb_max_core(void) { return 1; }
#else
static int PF_NT = -1, PF_n, PF_gen, PF_left, PF_T = 1, PF_CORES, PF_USE, PF_SEEN0[257]; static PForFn PF_fn; static void *PF_cx;   /* PF_USE = 쓰는 코어 수 (본 스레드 포함 · jaw.setMaxCore) · PF_T = 이번 나눔에 쓴 수 */
static pthread_mutex_t PF_M = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t PF_C = PTHREAD_COND_INITIALIZER, PF_D = PTHREAD_COND_INITIALIZER;
/* 나눔이 잇달아 올 때 (3D 한 장면에 수십 번) 잠들었다 깨는 값 (한 번에 0.1 ms 안팎) 이 일보다 커지지 않게, 잠들기 전에 잠깐 (0.1 ms) 다음 일을 지켜봄 — 코어가 4 개 이상일 때만 · JDH_NOSPIN=1 끔 */
#if defined(__x86_64__) || defined(__i386__)
#define PF_RELAX() __builtin_ia32_pause()
#elif defined(__aarch64__)
#define PF_RELAX() __asm__ volatile("yield")
#else
#define PF_RELAX() ((void)0)
#endif
static int PF_SPIN;
static int pfSpin(const int *v, int x, int eq) {   /* *v == x (eq) 또는 != x 가 될 때까지 잠깐 · 되면 1 */
    if (!PF_SPIN) return 0;
    double t0 = 0; for (int i = 1;; i++) {
        if ((__atomic_load_n(v, __ATOMIC_ACQUIRE) == x) == eq) return 1;
        PF_RELAX(); if (!(i & 63)) { double t = rt_mono(); if (t0 == 0) t0 = t; else if (t - t0 > 0.1) return 0; } }
}
/* 일을 일꾼 수의 4 배로 잘게 나누고 먼저 끝난 쪽이 다음 조각을 가져감 — 늦은 일꾼 (다른 프로그램에 코어를 뺏김 · 그 구간만 무거움) 하나를 모두가 기다리지 않게 */
static int PF_next, PF_parts;
static void pfTake(PForFn fn, void *cx, int n, int P) {
    for (;;) { int q = __atomic_fetch_add(&PF_next, 1, __ATOMIC_RELAXED); if (q >= P) return;
        int i0 = (int)((long long)n * q / P), i1 = (int)((long long)n * (q + 1) / P); if (i1 > i0) fn(cx, i0, i1); }
}
static void *pfWork(void *a) {
    jb_thread_prio(-1);   /* 일꾼은 그리는 스레드보다 낮게 (코어를 다 차지해도 그리기가 밀리지 않게) */
    int k = (int)(intptr_t)a, seen = PF_SEEN0[k];   /* 나중에 만든 일꾼이 지난 일을 다시 하지 않게 (만들 때의 번호부터) */
    for (;;) {
        pfSpin(&PF_gen, seen, 0); pthread_mutex_lock(&PF_M); while (PF_gen == seen) pthread_cond_wait(&PF_C, &PF_M);
        seen = PF_gen; PForFn fn = PF_fn; void *cx = PF_cx; int n = PF_n, T = PF_T, P = PF_parts; pthread_mutex_unlock(&PF_M);
        if (k < T) pfTake(fn, cx, n, P);   /* 코어 수를 줄였으면 남는 일꾼은 쉼 */
        pthread_mutex_lock(&PF_M); if (__atomic_sub_fetch(&PF_left, 1, __ATOMIC_RELEASE) == 0) pthread_cond_signal(&PF_D); pthread_mutex_unlock(&PF_M);
    }
    return NULL;
}
/* 일꾼 만들기 · jaw.setMaxCore — want 0 = 자동 (코어 수 · 8 까지 · JDH_FLU_THREADS 가 있으면 그것) · 코어보다 크면 코어 수 · 일꾼은 모자랄 때만 더 만듦 (줄이면 남는 일꾼은 쉼) */
static void pfInit(int want) {
    if (!PF_CORES) {
#ifdef _WIN32
        const char *np = getenv("NUMBER_OF_PROCESSORS"); PF_CORES = np ? atoi(np) : 1;
#else
        PF_CORES = jb_core_count();
#endif
        if (PF_CORES < 1) PF_CORES = 1; if (PF_CORES > 256) PF_CORES = 256; PF_SPIN = PF_CORES >= 4 && !getenv("JDH_NOSPIN");
    }
    int c = want;
    if (c <= 0) { const char *e = getenv("JDH_FLU_THREADS"); c = e && *e ? atoi(e) : PF_CORES; if (c > 8) c = 8; }
    if (c > PF_CORES) c = PF_CORES; if (c < 1) c = 1;
    if (PF_NT < 0) PF_NT = 0;
    while (PF_NT + 1 < c) { pthread_t t; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED); PF_SEEN0[PF_NT + 1] = PF_gen; int ok = !pthread_create(&t, &at, pfWork, (void *)(intptr_t)(PF_NT + 1)); pthread_attr_destroy(&at); if (!ok) break; PF_NT++; }
    PF_USE = c < PF_NT + 1 ? c : PF_NT + 1;
}
static pthread_mutex_t PF_I = PTHREAD_MUTEX_INITIALIZER;   /* 처음 만들기는 한 번만 — 지형 굽기 스레드와 본 스레드가 동시에 처음 부르면 일꾼이 두 벌 생겨 PF_left 가 음수 → 영원히 기다림 */
static pthread_mutex_t PF_U = PTHREAD_MUTEX_INITIALIZER;   /* 다른 스레드가 쓰는 중이거나 안에서 또 부르면 한 스레드로 */
void jb_set_max_core(int n) {   /* 나눔이 도는 중이면 끝날 때까지 기다렸다 바꿈 (새 일꾼이 지난 일 번호를 받지 않게) */
    pthread_mutex_lock(&PF_I); pthread_mutex_lock(&PF_U);
    pfInit(n); pthread_mutex_unlock(&PF_U); pthread_mutex_unlock(&PF_I);
}
int jb_max_core(void) { pthread_mutex_lock(&PF_I); if (PF_NT < 0) pfInit(0); int u = PF_USE; pthread_mutex_unlock(&PF_I); return u; }
static void pforT(int n, PForFn fn, void *cx, int mn) {   /* mn = 이보다 적으면 한 스레드 */
    pthread_mutex_lock(&PF_I);
    if (PF_NT < 0) pfInit(0);
    pthread_mutex_unlock(&PF_I);
    if (!PF_NT || PF_USE <= 1 || n <= mn) { fn(cx, 0, n); return; }
    if (pthread_mutex_trylock(&PF_U)) { fn(cx, 0, n); return; }
    int T = PF_USE < PF_NT + 1 ? PF_USE : PF_NT + 1;
    pthread_mutex_lock(&PF_M); PF_fn = fn; PF_cx = cx; PF_n = n; PF_T = T; PF_next = 0; PF_parts = n < T * 4 ? n : T * 4; int P = PF_parts; __atomic_store_n(&PF_left, PF_NT, __ATOMIC_RELAXED); __atomic_add_fetch(&PF_gen, 1, __ATOMIC_RELEASE); pthread_cond_broadcast(&PF_C); pthread_mutex_unlock(&PF_M);
    pfTake(fn, cx, n, P);
    pfSpin(&PF_left, 0, 1); pthread_mutex_lock(&PF_M); while (PF_left) pthread_cond_wait(&PF_D, &PF_M); pthread_mutex_unlock(&PF_M);
    pthread_mutex_unlock(&PF_U);
}
#endif
void jb_pfor(int n, void (*fn)(void *, int, int), void *cx, int mn) { pforT(n, fn, cx, mn); }
static void flNb(void *cx, int i0, int i1) {
    Flu *F = cx;
    double h2 = F->h * F->h; int rg[125][2];
    for (int i = i0; i < i1; i++) {
        if (F->slp[i] >= FLU_ZZ && !F->nbAll) continue;   /* 잠든 입자: 목록 그대로 (자리가 안 바뀜) */
        double *p = &F->xp[i * 3]; int c[3], cnt = 0, *L = &F->nbr[i * FLU_NB]; fluCellOf(F, p, c);
        int nr = fluRanges(F, c, 1, rg);
        for (int t = 0; t < nr && cnt < FLU_NB; t++) for (int s2 = rg[t][0]; s2 < rg[t][1] && cnt < FLU_NB; s2++) {
            int j = F->hs[s2]; if (j == i) continue; double *q = &F->xp[j * 3], d0 = q[0] - p[0], d1 = q[1] - p[1], d2 = q[2] - p[2];
            if (d0 * d0 + d1 * d1 + d2 * d2 < h2) L[cnt++] = j;
        }
        F->nn[i] = (unsigned char)cnt;
    }
}
static void fluNeigh(Flu *F) {   /* 칸 크기 h 의 격자 (액체를 감싸는 상자 · 세어 늘어놓기 · 넓게 흩어지면 해시) → 입자마다 이웃 목록 */
    int n = F->n; double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int i = 0; i < n; i++) for (int a = 0; a < 3; a++) { double v = F->xp[i * 3 + a]; if (v < lo[a]) lo[a] = v; if (v > hi[a]) hi[a] = v; }
    F->gih = 1 / F->h; long tot = 1; for (int a = 0; a < 3; a++) { F->G[a] = (int)((hi[a] - lo[a]) * F->gih) + 1; tot *= F->G[a]; F->glo[a] = lo[a]; }
    F->hmask = 0;
    if (tot > 8L * n + 4096) { long hs = 1; while (hs < 2L * n) hs <<= 1; F->hmask = (int)(hs - 1); tot = hs; }   /* 몇 방울이 멀리 튐 → 빈 칸만 많은 격자 대신 해시 */
    if (tot + 1 > F->hsz) { F->hsz = (int)(tot + 1); F->ho = jb_realloc(F->ho, sizeof(int) * (F->hsz + 1)); }
    memset(F->ho, 0, sizeof(int) * (tot + 1));
    for (int i = 0; i < n; i++) { int c[3]; fluCellOf(F, &F->xp[i * 3], c); F->hc[i] = fluKey(F, c[0], c[1], c[2]); F->ho[F->hc[i] + 1]++; }
    for (long k = 0; k < tot; k++) F->ho[k + 1] += F->ho[k];
    { static int *fill; static long cf; if (tot > cf) { cf = tot; fill = jb_realloc(fill, sizeof(int) * cf); } memcpy(fill, F->ho, sizeof(int) * tot); for (int i = 0; i < n; i++) F->hs[fill[F->hc[i]]++] = i; }
    if (++F->reord >= 16) {   /* 가끔 입자를 칸 차례로 다시 늘어놓음 (이웃이 메모리에서도 가까움 = 캐시) */
        F->reord = 0; double *t = F->dp;
        double *arr[3] = {F->x, F->xp, F->v};
        for (int k = 0; k < 3; k++) { for (int s2 = 0; s2 < n; s2++) memcpy(&t[s2 * 3], &arr[k][F->hs[s2] * 3], sizeof(double) * 3); memcpy(arr[k], t, sizeof(double) * 3 * n); }
        double *arr1[2] = {F->lam, F->rho};   /* 잠든 입자는 λ · 밀도를 다시 안 구하므로 같이 옮김 */
        for (int k = 0; k < 2; k++) { for (int s2 = 0; s2 < n; s2++) t[s2] = arr1[k][F->hs[s2]]; memcpy(arr1[k], t, sizeof(double) * n); }
        { unsigned char *sl = (unsigned char *)F->crn; for (int s2 = 0; s2 < n; s2++) sl[s2] = F->slp[F->hs[s2]]; memcpy(F->slp, sl, n); }
        F->nbAll = 1;   /* 번호가 바뀜 → 잠든 입자 목록도 다시 */
        int *hc2 = (int *)F->imp; for (int s2 = 0; s2 < n; s2++) hc2[s2] = F->hc[F->hs[s2]]; memcpy(F->hc, hc2, sizeof(int) * n);
        for (int s2 = 0; s2 < n; s2++) F->hs[s2] = s2;
    }
    pfor(n, flNb, F);   /* 입자마다 이웃 목록 (자기 칸만 씀 → 여러 스레드) */
    F->nbAll = 0;
}
#define FLU_SPL 1.2   /* 이보다 빠르게 (단위/초) 부딪혀야 튐 */
#define FLU_RUN 0.3   /* 벽으로 이보다 빠르게 밀려와야 타고 오름 (잔잔한 물의 떨림은 빼고) */
static void fluSolidP(Flu *F, Obj **B, int nb, double h, int fin, int rec, int I0, int I1) {   /* 입자 I0 ~ I1 − 1 (fin 이 아니면 입자마다 자기 자리만 씀 → 여러 스레드) */
    double pr = 0.5 * F->sp, ip = F->mass > 0 ? 1 / F->mass : 0;
    for (int i = I0; i < I1; i++) {
        if (F->slp[i] >= FLU_ZZ) continue;   /* 잠든 입자 (몸이 다가오면 먼저 깨움) */
        double *x = &F->xp[i * 3], xo[3]; memcpy(xo, &F->x[i * 3], sizeof xo);
        for (int j = 0; j < nb; j++) {   /* 입자는 몸 밖으로 · 몸은 다가오던 속도만큼의 충격량만 받음 (위치로 밀면 가벼운 몸이 튕겨 나감) */
            BCache *k = &BCC[j]; if (k->skip) continue; double nr[3], dep; if (!pbHitC(k, x, pr, nr, &dep)) continue;
            if (!k->ball && dep > pr) {   /* 가운데가 상자 안: 가장 가까운 면이 아니라 들어온 쪽 면으로 (바닥에 붙은 벽 밑으로 새지 않게) */
                double dl[3] = {x[0] - k->c[0], x[1] - k->c[1], x[2] - k->c[2]}, dq[3] = {xo[0] - k->c[0], xo[1] - k->c[1], xo[2] - k->c[2]}, l[3], lo[3], nl[3] = {0, 0, 0};
                mvRT(k->R, dl, l); mvRT(k->R, dq, lo); int ax = -1; double best = 0;
                for (int a = 0; a < 3; a++) { double o = fabs(lo[a]) - k->h[a]; if (o > best) { best = o; ax = a; } }
                if (ax >= 0) { double s = lo[ax] < 0 ? -1 : 1; nl[ax] = s; dep = k->h[ax] + pr - l[ax] * s; mvR(k->R, nl, nr); }
            }
            double *bv = k->o->m3->bvel, vn = 0; for (int a = 0; a < 3; a++) vn += ((x[a] - xo[a]) / h - bv[a]) * nr[a];
            if (rec && vn < -FLU_SPL) { float *im = &F->imp[i * 3]; for (int a = 0; a < 3; a++) im[a] += (float)(nr[a] * -vn); }   /* 튀기기: 빠르게 부딪힌 입자 (풀기 뒤 일부 되튐) */
            if (rec && vn < -FLU_RUN && fabs(nr[1]) < 0.8) {   /* 벽 타고 오름: 벽에 밀려온 물은 벽을 따라 위로 (벽 쪽 운동량이 위로 바뀜) */
                double t[3] = {-nr[1] * nr[0], 1 - nr[1] * nr[1], -nr[1] * nr[2]}, tl = sqrt(dot3g(t, t)), sp2 = -vn - FLU_RUN; float *wu = &F->wup[i * 3];
                if (sp2 * sp2 > (double)wu[0] * wu[0] + (double)wu[1] * wu[1] + (double)wu[2] * wu[2]) for (int a = 0; a < 3; a++) wu[a] = (float)(t[a] / tl * sp2);
            }
            double w = ip + k->im;   /* 입자만 밖으로 (몸이 받는 힘은 fluBuoy 의 부력 + 부딪는 충격량) */
            for (int a = 0; a < 3; a++) x[a] += nr[a] * dep;
            if (fin && vn < -1.0 && k->im > 0 && ip > 0 && !ARCADE) {   /* ARCADE: 몸은 안 밂 */ double jn = -(vn + 1.0) / w;   /* 튀기는 것만 (가만히 받치는 힘은 부력이 함) */ for (int a = 0; a < 3; a++) bv[a] -= nr[a] * jn * k->im; }
        }
        if (nTERS) terSoftPush(x, &F->x[i * 3], pr, 0.1, NULL);   /* Terra 땅 (위치만 밖으로 · 들어오던 속도 없앰) */
        for (int q = 0; q < nMBS && fin; q++) {
            Memb *M = MBS[q]; int i0, i1, j0, j1; if (x[1] > M->y0 + 3 * (M->w + M->d) || x[1] < M->y0 - 3 * (M->w + M->d)) continue;
            mbRange(M, x, pr + M->pr, &i0, &i1, &j0, &j1);
            for (int jj = j0; jj <= j1; jj++) for (int ii = i0; ii <= i1; ii++) { int a = ii + jj * (M->nx + 1); ppHit(x, ip, &M->x[a * 3], M->pin[a] || ARCADE ? 0 : M->im, pr + M->pr); }   /* ARCADE: 막은 안 밂 */
        }
    }
}
typedef struct { Flu *F; Obj **B; int nb, rec; double h; } FluSC;
static void flSolidCb(void *cx, int i0, int i1) { FluSC *X = cx; fluSolidP(X->F, X->B, X->nb, X->h, 0, X->rec, i0, i1); }
static void fluSolid(Flu *F, Obj **B, int nb, double h, int fin, int rec) {   /* jook 몸 · 고무막 · 소프트바디 입자와 서로 밀어냄 (몸 · 입자는 질량 비대로) · rec = 부딪힌 빠르기를 imp 에 (첫 번만) */
    double pr = 0.5 * F->sp, ip = F->mass > 0 ? 1 / F->mass : 0;
    if (fin) fluSolidP(F, B, nb, h, 1, rec, 0, F->n); else { FluSC X = {F, B, nb, rec, h}; pfor(F->n, flSolidCb, &X); }   /* 마지막 반복은 몸에 충격량도 줌 (한 스레드) */
    if (!F->n || !fin) return;
    double ih = F->gih; int rg[125][2];
    for (int j = 0; j < nb; j++) {   /* 소프트바디: 겉 입자마다 둘레 칸의 액체 입자 (fluNeigh 의 격자) */
        SB *b = sbOf(B[j]); if (!b) continue; double rr = pr + b->pr;
        for (int p = 0; p < b->np; p++) {
            if (!b->surf[p] || sbNC(b, B[j]->soft, p)) continue; double *y = &b->x[p * 3]; int c[3], R = (int)ceil(rr * ih), out = 0;
            for (int a = 0; a < 3; a++) { c[a] = (int)floor((y[a] - F->glo[a]) * ih); if (!F->hmask && (c[a] + R < 0 || c[a] - R >= F->G[a])) out = 1; } if (out) continue;
            int nr = fluRanges(F, c, R, rg);
            for (int t = 0; t < nr; t++) for (int s = rg[t][0]; s < rg[t][1]; s++) ppHit(&F->xp[F->hs[s] * 3], ip, y, ARCADE ? 0 : b->im, rr);   /* ARCADE: 말랑한 몸은 안 밂 */
        }
    }
}
static int cmpFloat(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static void fluBuoy(Flu *F, Obj **B, int nb, double h) {   /* 아르키메데스: 몸 둘레 물 높이 (아래에서 이어진 덩어리의 맨 위) 아래로 잠긴 몫 (4×4×4 점) → 액체 밀도 × 잠긴 부피 × g 위로 + 액체 속도 쪽 끌림 */
    if (ARCADE) return;   /* jook.setArcadePhysics: 부력 · 끌림 없음 */
    double g = BOX_G * boxGrav;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j]; if (k->skip || k->im <= 0) continue;
        double R = k->rad + 2 * F->h, top = -1e30, vf[3] = {0, 0, 0}, sw = 0, lo = 1e30; int ny = 0;
        static float *YS; static int YC; if (YC < F->n) { YC = F->n; YS = jb_realloc(YS, sizeof(float) * YC); }
        for (int i = 0; i < F->n; i++) {   /* 몸 둘레 기둥 안의 덩어리 입자 (이웃 8 이상 = 튄 물방울 아님) */
            double *x = &F->xp[i * 3], dx = x[0] - k->c[0], dz = x[2] - k->c[2]; if (dx * dx + dz * dz > R * R || F->nn[i] < 8) continue;
            if (fabs(x[1] - k->c[1]) < k->rad + F->h) { sw += 1; for (int a = 0; a < 3; a++) vf[a] += F->v[i * 3 + a]; }
            double *vi = &F->v[i * 3]; if (dx * dx + dz * dz < k->rad * k->rad || dot3g(vi, vi) > 1.44) continue; YS[ny++] = (float)x[1];   /* 수면은 몸 둘레 고리의 고인 물로만 (몸 위에 쌓이거나 옆면을 타고 흘러내리는 물 · 물줄기는 빼고) */
        }
        if (!ny) continue;
        qsort(YS, ny, sizeof(float), cmpFloat);   /* 수면 = 아래에서부터 끊기지 않고 이어진 물의 맨 위 (몸 위에 떨어져 쌓이는 물줄기는 몸 때문에 끊겨 빠짐 → 물줄기가 몸을 띄우지 않음) */
        lo = YS[0]; top = YS[0]; for (int q = 1; q < ny; q++) { if (YS[q] - top > 2 * F->h) break; top = YS[q]; }
        top += 0.5 * F->sp;
        double fr = 0; int N = 4, cnt = 0;
        for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            double l[3] = {((x + 0.5) / N * 2 - 1), ((y + 0.5) / N * 2 - 1), ((z + 0.5) / N * 2 - 1)}, w[3];
            if (k->ball) { if (dot3g(l, l) > 1) continue; for (int a = 0; a < 3; a++) w[a] = l[a] * k->rad; }
            else { double s[3] = {l[0] * k->h[0], l[1] * k->h[1], l[2] * k->h[2]}; mvR(k->R, s, w); }
            double py = k->c[1] + w[1]; cnt++; if (py < top && py > lo - F->sp) fr += 1;
        }
        {   /* 몸 위에 얹힌 물의 무게 (수면보다 위 · 몸 바로 위 · 고인 물): 입자는 몸 밖으로만 밀리고 몸은 힘을 안 받았음 → 물줄기를 맞으면 쌓인 물만큼 눌려 가라앉음 */
            int on = 0; double r2 = k->rad * k->rad, yt = k->c[1] + k->rad + 6 * F->h;
            for (int i = 0; i < F->n; i++) { double *x = &F->xp[i * 3], dx = x[0] - k->c[0], dz = x[2] - k->c[2]; if (x[1] <= top || x[1] <= k->c[1] || x[1] > yt || dx * dx + dz * dz > r2) continue; double *vi = &F->v[i * 3]; if (dot3g(vi, vi) < 1.44) on++; }
            if (on) k->o->m3->bvel[1] -= on * F->mass * g * k->im * h;
        }
        if (!cnt || fr <= 0) continue;
        fr /= cnt; if (sw > 0) for (int a = 0; a < 3; a++) vf[a] /= sw;
        double V = k->ball ? 4.0 / 3 * M_PI * k->rad * k->rad * k->rad : 8 * k->h[0] * k->h[1] * k->h[2], *bv = k->o->m3->bvel;
        bv[1] += F->dens * V * fr * g * k->im * h;
        double dr = 1 - exp(-h * (1.5 + 6 * F->visc) * fr * F->dens * V * k->im);   /* 가벼운 몸일수록 빨리 액체 속도로 */
        for (int a = 0; a < 3; a++) bv[a] += (vf[a] - bv[a]) * dr;
    }
}
/* ---- 구역 바람 (sf.setWind([지점1], [지점2], [방향], 강도, 지속 ms, 통과)) — SteamFunk
 *   두 지점 사이 상자 안에서 방향 쪽으로 붊 · 강도 = 바람의 압력 q (= ½ρv² · 공기 ρ 1.2) → 바람 빠르기 w = √(2q/1.2) (3D 세계 단위/초 · 2D 는 × 100 화소/초)
 *   몸이 받는 힘 = q × (바람을 받는 넓이) × (상대 빠르기 / w)² — 바람보다 빨리 가면 더 밀지 않음 (2D 는 넓이 대신 길이 · 100 화소 = 1)
 *   통과 false = 오브젝트가 바람을 막음 (바람이 들어오는 쪽에 다른 몸이 있으면 그 뒤는 바람 그늘) · 지속 0 = 영원히
 *   jook 몸 · 2D colliders · SteamFunk 기체 · Fluwery 액체 모두 받음 */
typedef struct { double lo[3], hi[3], d[3], q, w, until; int pass, dim; } RWind;
#define RW_MAX 64
static RWind RW[RW_MAX]; static int nRW;
static void rwPrune(void) { double now = perf_now(); int k = 0; for (int i = 0; i < nRW; i++) if (RW[i].until <= 0 || now < RW[i].until) RW[k++] = RW[i]; nRW = k; }
/* p 에서 바람이 오는 쪽 (−d) 으로 구역 끝까지의 거리 */
static double rwUp(const RWind *r, const double *p) {
    double t = 1e300; for (int a = 0; a < r->dim; a++) { double u = -r->d[a]; if (u > 1e-12) t = fmin(t, (r->hi[a] - p[a]) / u); else if (u < -1e-12) t = fmin(t, (r->lo[a] - p[a]) / u); }
    return t > 0 ? t : 0;
}
/* 선분 p + t·u (0 < t < tm) 이 상자 (가운데 c · 반 크기 hf) 를 지나는가 */
static int rwSeg(const double *p, const double *u, double tm, const double *c, const double *hf, int D) {
    double t0 = 1e-6, t1 = tm;
    for (int a = 0; a < D; a++) {
        double lo = c[a] - hf[a] - p[a], hi = c[a] + hf[a] - p[a];
        if (fabs(u[a]) < 1e-12) { if (lo > 0 || hi < 0) return 0; continue; }
        double ta = lo / u[a], tb = hi / u[a]; if (ta > tb) { double w = ta; ta = tb; tb = w; }
        if (ta > t0) t0 = ta; if (tb < t1) t1 = tb; if (t0 > t1) return 0;
    }
    return 1;
}
/* 상자 (가운데 c · 반 크기 hf) 가 구역과 겹친 비율 */
static double rwFrac(const RWind *r, const double *c, const double *hf) {
    double f = 1; for (int a = 0; a < r->dim; a++) { double s = 2 * hf[a]; if (s < 1e-9) { if (c[a] < r->lo[a] || c[a] > r->hi[a]) return 0; continue; } double o = fmin(c[a] + hf[a], r->hi[a]) - fmax(c[a] - hf[a], r->lo[a]); if (o <= 0) return 0; f *= fmin(1, o / s); }
    return f;
}
static void rwBodyBox(Obj *o, double *c, double *hf) {   /* jook 몸의 세계 축 상자 (돌면 돌린 상자를 감싸는 것) */
    M3 *m = o->m3; bodyC(o, c);
    if (m->body == 2) { hf[0] = hf[1] = hf[2] = m->brad; return; }
    double h[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2};
    if (m->brot && (m->rot[0] != 0 || m->rot[1] != 0 || m->rot[2] != 0)) { double R[9]; rotMat(m->rot, R); for (int a = 0; a < 3; a++) hf[a] = fabs(R[a * 3]) * h[0] + fabs(R[a * 3 + 1]) * h[1] + fabs(R[a * 3 + 2]) * h[2]; }
    else memcpy(hf, h, sizeof h);
}
static void rwBodies3(Obj **B, int nb, double dt) {
    rwPrune(); if (!nRW || !nb) return;
    double (*C)[3] = jb_alloc(sizeof(double) * 6 * nb), (*H)[3] = C + nb;
    for (int i = 0; i < nb; i++) rwBodyBox(B[i], C[i], H[i]);
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k]; if (r->dim != 3) continue;
        double u[3] = {-r->d[0], -r->d[1], -r->d[2]};
        for (int i = 0; i < nb; i++) {
            M3 *m = B[i]->m3; double im = bodyInvM(B[i]); if (m->btrig || im <= 0 || sbOf(B[i])) continue;
            double f = rwFrac(r, C[i], H[i]); if (f <= 0) continue;
            double vr = r->w - dot3g(m->bvel, r->d); if (vr <= 0) continue;
            if (!r->pass) {   /* 바람 그늘: 가운데에서 바람이 오는 쪽으로 구역 끝까지 다른 몸이 있으면 막힘 */
                double tm = rwUp(r, C[i]); int sh = 0;
                for (int j = 0; j < nb && !sh; j++) { if (j == i || B[j]->m3->btrig) continue; double ex[3]; for (int a = 0; a < 3; a++) ex[a] = H[j][a]; sh = rwSeg(C[i], u, tm, C[j], ex, 3); }
                if (sh) continue;
            }
            double A = m->body == 2 ? 3.14159265 * m->brad * m->brad : fabs(r->d[0]) * 4 * H[i][1] * H[i][2] + fabs(r->d[1]) * 4 * H[i][0] * H[i][2] + fabs(r->d[2]) * 4 * H[i][0] * H[i][1];
            double x = vr / r->w, dv = fmin(vr, r->q * A * f * x * x * im * dt);
            for (int a = 0; a < 3; a++) m->bvel[a] += r->d[a] * dv;
        }
    }
    free(C);
}
static double rwLast2;
static void rwStep2(void) {   /* 2D colliders (그리기 틱마다) */
    double now = perf_now(), dt = (now - rwLast2) / 1000; rwLast2 = now; if (dt > 0.05) dt = 0.05;
    rwPrune(); if (!nRW || dt <= 0) return;
    int any = 0; for (int k = 0; k < nRW; k++) if (RW[k].dim == 2) any = 1; if (!any) return;
    Obj **O = NULL; int n = 0, cap = 0;
    FOR_OBJ(o) if (o->hasCol && live(o) && !o->ui) { if (n == cap) { cap = cap ? cap * 2 : 32; O = jb_realloc(O, sizeof(Obj *) * cap); } O[n++] = o; }
    double (*C)[3] = jb_alloc(sizeof(double) * 6 * (n ? n : 1)), (*H)[3] = C + n;
    for (int i = 0; i < n; i++) {
        Obj *o = O[i]; double an = o->angle * D2R, ca = fabs(cos(an)), sa = fabs(sin(an)), hx = fabs(o->colSize[0]) / 2, hy = fabs(o->colSize[1]) / 2;
        C[i][0] = o->pos[0] + o->colOff[0]; C[i][1] = o->pos[1] + o->colOff[1]; C[i][2] = 0; H[i][0] = ca * hx + sa * hy; H[i][1] = sa * hx + ca * hy; H[i][2] = 0;
    }
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k]; if (r->dim != 2) continue;
        double u[3] = {-r->d[0], -r->d[1], 0}, W = r->w * 100;
        for (int i = 0; i < n; i++) {
            Obj *o = O[i]; if (o->anchored) continue; double im = colInvM(o, 1); if (im >= 1e11) continue;
            double f = rwFrac(r, C[i], H[i]); if (f <= 0) continue;
            double vr = W - (o->vel[0] * r->d[0] + o->vel[1] * r->d[1]); if (vr <= 0) continue;
            if (!r->pass) {
                double tm = rwUp(r, C[i]); int sh = 0;
                for (int j = 0; j < n && !sh; j++) { if (j == i) continue; sh = rwSeg(C[i], u, tm, C[j], H[j], 2); }
                if (sh) continue;
            }
            double L = (fabs(r->d[0]) * 2 * H[i][1] + fabs(r->d[1]) * 2 * H[i][0]) / 100, x = vr / W, dv = fmin(vr, r->q * L * f * x * x * im * dt * 100);   /* 가속 (세계 단위) × 100 = 화소 */
            o->vel[0] += r->d[0] * dv; o->vel[1] += r->d[1] * dv; physKick(o);
        }
    }
    free(C); free(O);
}
static void rwFlu(Flu *F, Obj **B, int nb, double h) {   /* Fluwery: 입자 하나 (크기 sp · 밀도) 가 받는 힘 → 가속 q (vr/w)² / (밀도 × sp) */
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k]; if (r->dim != 3) continue;
        double u[3] = {-r->d[0], -r->d[1], -r->d[2]}, a0 = r->q / (fmax(F->dens, 0.01) * F->sp); int nbk = 0; Obj *bk[32]; double bc[32][3], bh[32][3];
        if (!r->pass) for (int j = 0; j < nb && nbk < 32; j++) { if (B[j]->m3->btrig) continue; rwBodyBox(B[j], bc[nbk], bh[nbk]); if (rwFrac(r, bc[nbk], bh[nbk]) > 0) bk[nbk++] = B[j]; }
        for (int i = 0; i < F->n; i++) {
            double *p = &F->x[i * 3], *v = &F->v[i * 3];
            if (p[0] < r->lo[0] || p[0] > r->hi[0] || p[1] < r->lo[1] || p[1] > r->hi[1] || p[2] < r->lo[2] || p[2] > r->hi[2]) continue;
            double vr = r->w - dot3g(v, r->d); if (vr <= 0) continue;
            if (nbk) { double tm = rwUp(r, p); int sh = 0; for (int j = 0; j < nbk && !sh; j++) sh = rwSeg(p, u, tm, bc[j], bh[j], 3); if (sh) continue; }
            double x = vr / r->w, dv = fmin(vr, a0 * x * x * h); for (int a = 0; a < 3; a++) v[a] += r->d[a] * dv;
        }
        (void)bk;
    }
}
static void flDens(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double ir = X->ir, att = X->att;
    for (int i = i0; i < i1; i++) {   /* 밀도 · λ (잠든 입자는 전의 값 그대로) */
            if (F->slp[i] >= FLU_ZZ) continue;
            double *p = &F->xp[i * 3], rho = fluW(F, 0), gi[3] = {0, 0, 0}, s2 = 0; int *L = &F->nbr[i * FLU_NB]; float *PW = &F->pw[i * FLU_NB], *PG = &F->pg[i * FLU_NB], *PR = &F->pr[i * FLU_NB];
            for (int u = 0; u < F->nn[i]; u++) {   /* 짝마다 W · 기울기 / r 을 남겨 둠 (아래 위치 고침이 같은 자리로 다시 씀) */
                double *q = &F->xp[L[u] * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r2 = dot3g(d, d), r = sqrt(r2), w = fluW(F, r2);
                rho += w; double gm = fluG(F, r) * ir, gr = r > 1e-12 ? gm / r : 0; PW[u] = (float)w; PG[u] = (float)gr; PR[u] = (float)r; for (int a = 0; a < 3; a++) gi[a] += gr * d[a]; s2 += gm * gm;
            }
            double C = rho * ir - 1; if (C < 0) C *= att;   /* 덜 빽빽하면 표면장력만큼만 당김 (0 = 당기지 않음) */
            F->rho[i] = rho; F->lam[i] = -C / (dot3g(gi, gi) + s2 + F->eps);
        }
}
static void flPos(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double sc = X->sc;
    for (int i = i0; i < i1; i++) {   /* 위치 고침 (야코비) */
            if (F->slp[i] >= FLU_ZZ) { F->dp[i * 3] = F->dp[i * 3 + 1] = F->dp[i * 3 + 2] = 0; continue; }
            double *p = &F->xp[i * 3], dp[3] = {0, 0, 0}, iwq = 1 / F->wq; int *L = &F->nbr[i * FLU_NB]; float *PW = &F->pw[i * FLU_NB], *PG = &F->pg[i * FLU_NB];
            for (int u = 0; u < F->nn[i]; u++) {
                int j = L[u]; double *q = &F->xp[j * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]};
                double wr = PW[u] * iwq, w2 = wr * wr, s = sc * w2 * w2, k = (F->lam[i] + F->lam[j] + s) * PG[u];
                for (int a = 0; a < 3; a++) dp[a] += k * d[a];
            }
            double dl = sqrt(dot3g(dp, dp)), mx = 0.5 * F->sp; if (dl > mx) for (int a = 0; a < 3; a++) dp[a] *= mx / dl;
            memcpy(&F->dp[i * 3], dp, sizeof dp);
        }
}
static void flXsph(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double ir = X->ir;
    for (int i = i0; i < i1; i++) {
        if (F->slp[i] >= FLU_ZZ) { F->dp[i * 3] = F->dp[i * 3 + 1] = F->dp[i * 3 + 2] = 0; continue; }
        double *p = &F->xp[i * 3], dv[3] = {0, 0, 0}; int *L = &F->nbr[i * FLU_NB];
        float *PW = &F->pw[i * FLU_NB]; (void)p;   /* 마지막 반복의 W (위치가 조금밖에 안 바뀜) */
        for (int u = 0; u < F->nn[i]; u++) { int j = L[u]; double w = PW[u] * ir; for (int a = 0; a < 3; a++) dv[a] += (F->v[j * 3 + a] - F->v[i * 3 + a]) * w; }
        memcpy(&F->dp[i * 3], dv, sizeof dv);
    }
}
/* 소용돌이 살리기 (vorticity confinement · Macklin & Müller 2013 5 절): ω_i = Σ (v_j − v_i) × ∇W_ij · η = Σ |ω_j| ∇W_ij · N = η / |η| · f = ε (N × ω_i)
 *   PBF 의 위치 보정 · XSPH 가 작은 소용돌이를 뭉개는 것을 되살림 (물이 휘감기며 도는 모양) · JDH_NOVORT=1 = 끔 */
static float *FL_OM; static int FL_OMN;
static void flVort1(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double ir = X->ir;
    for (int i = i0; i < i1; i++) { float *o = &FL_OM[i * 4]; o[0] = o[1] = o[2] = o[3] = 0; if (F->slp[i] >= FLU_ZZ) continue;
        const double *p = &F->x[i * 3], *vi = &F->v[i * 3]; int *L = &F->nbr[i * FLU_NB]; double w[3] = {0, 0, 0};
        for (int u = 0; u < F->nn[i]; u++) { int j = L[u]; const double *q = &F->x[j * 3]; double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (r < 1e-9 || r >= F->h) continue;
            double g = fluG(F, r) * ir / r, gW[3] = {d[0] * g, d[1] * g, d[2] * g}, dv[3] = {F->v[j * 3] - vi[0], F->v[j * 3 + 1] - vi[1], F->v[j * 3 + 2] - vi[2]};
            w[0] += dv[1] * gW[2] - dv[2] * gW[1]; w[1] += dv[2] * gW[0] - dv[0] * gW[2]; w[2] += dv[0] * gW[1] - dv[1] * gW[0]; }
        o[0] = (float)w[0]; o[1] = (float)w[1]; o[2] = (float)w[2]; o[3] = (float)sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]); }
}
static void flVort2(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double ir = X->ir, eps = X->pr, h = X->h;   /* pr 자리 = ε (이 걸음만) */
    for (int i = i0; i < i1; i++) { const float *oi = &FL_OM[i * 4]; if (F->slp[i] >= FLU_ZZ || oi[3] < 1e-6) continue;
        const double *p = &F->x[i * 3]; int *L = &F->nbr[i * FLU_NB]; double et[3] = {0, 0, 0};
        for (int u = 0; u < F->nn[i]; u++) { int j = L[u]; const double *q = &F->x[j * 3]; double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (r < 1e-9 || r >= F->h) continue;
            double g = fluG(F, r) * ir / r * FL_OM[j * 4 + 3]; for (int a = 0; a < 3; a++) et[a] += d[a] * g; }
        double el = sqrt(et[0] * et[0] + et[1] * et[1] + et[2] * et[2]); if (el < 1e-9) continue; for (int a = 0; a < 3; a++) et[a] /= el;
        double f[3] = {et[1] * oi[2] - et[2] * oi[1], et[2] * oi[0] - et[0] * oi[2], et[0] * oi[1] - et[1] * oi[0]};
        for (int a = 0; a < 3; a++) F->v[i * 3 + a] += h * eps * f[a]; }
}
static void flAdh(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double ad = X->ad, hh = X->hh, pr = X->pr, h = X->h; int nb = X->nb;
    for (int i = i0; i < i1; i++) {
            if (F->slp[i] >= FLU_ZZ) continue;
            double *x = &F->x[i * 3], *v = &F->v[i * 3];
            for (int j = 0; j < nb; j++) {
                BCache *k = &BCC[j]; if (k->skip) continue; double nr[3], dep; if (!pbHitC(k, x, hh, nr, &dep)) continue;
                double r = hh - dep; if (r < 0) r = 0; double f = 4 * (r / hh) * (1 - r / hh), vn = dot3g(v, nr);
                for (int a = 0; a < 3; a++) v[a] -= nr[a] * ad * f * h;
                if (r < pr * 1.6) { double dmp = 1 - exp(-h * 30 * F->visc); for (int a = 0; a < 3; a++) { double vt = v[a] - vn * nr[a]; v[a] -= vt * dmp; } }
            }
        }
}
static void flNorm(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double hh = X->hh;
    for (int i = i0; i < i1; i++) {   /* 법선 n_i = h Σ ∇W / ρ_j (덜 빽빽한 쪽 = 겉) · 잠든 입자 = 덩어리 속 = 0 */
            if (F->slp[i] >= FLU_ZZ) { F->dp[i * 3] = F->dp[i * 3 + 1] = F->dp[i * 3 + 2] = 0; continue; }
            double *p = &F->x[i * 3], nv[3] = {0, 0, 0}; int *L = &F->nbr[i * FLU_NB];
            float *PR = &F->pr[i * FLU_NB];   /* 지금 거리를 다시 잼 (그 뒤의 응집에서 씀) */
            for (int u = 0; u < F->nn[i]; u++) { int j = L[u]; double *q = &F->x[j * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = sqrt(dot3g(d, d)); PR[u] = (float)r; if (r < 1e-12 || r >= hh) continue; double k = hh * fluG(F, r) / (F->rho[j] > 1e-9 ? F->rho[j] : F->rho0) / r; for (int a = 0; a < 3; a++) nv[a] += k * d[a]; }
            memcpy(&F->dp[i * 3], nv, sizeof nv);
        }
}
#define FLU_CURV 0.3   /* 곡률 (겉면 법선 차이) 항의 몫: 1 이면 1/60 초 걸음에서 겉 입자가 진동해 (뻣뻣함) 떨림이 덩어리 속까지 퍼짐 · 0.3 = 방울 · 물줄기는 그대로 둥글고 잔잔한 물은 가라앉음 */
static void flTen(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double hh = X->hh, h6 = X->h6, gm = X->gm, h = X->h;
    for (int i = i0; i < i1; i++) {
            if (F->slp[i] >= FLU_ZZ) continue;
            double *p = &F->x[i * 3], acc[3] = {0, 0, 0}, *ni = &F->dp[i * 3]; int *L = &F->nbr[i * FLU_NB];
            double sw = (sqrt(dot3g(ni, ni)) - 0.35) / 0.45; if (sw <= 0) continue; if (sw > 1) sw = 1;   /* 겉일수록 (법선이 클수록) 받음 · 덩어리 속 (법선 ≈ 0.2 = 잡음) 은 사방에서 당겨 알짜 0 이므로 안 받음 (받으면 압력 풀이와 다퉈 늘 떨림 → 잠들지 못함) */
            for (int u = 0; u < F->nn[i]; u++) {
                int j = L[u]; double *q = &F->x[j * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = F->pr[i * FLU_NB + u]; if (r < 1e-12 || r >= hh) continue;
                double hr = hh - r, cc = 2 * r > hh ? hr * hr * hr * r * r * r : 2 * hr * hr * hr * r * r * r - hh * hh * hh * hh * hh * hh / 64, K = 2 * F->rho0 / (F->rho[i] + F->rho[j] + 1e-9);
                cc /= h6; double *nj = &F->dp[j * 3];
                double sj = (sqrt(dot3g(nj, nj)) - 0.35) / 0.45; sj = sj < 0 ? 0 : sj > 1 ? 1 : sj;   /* 속 이웃의 법선 = 잡음 → 0 으로 봄 */
                for (int a = 0; a < 3; a++) acc[a] -= gm * K * (cc * d[a] / r + FLU_CURV * (ni[a] * sw - nj[a] * sj));
            }
            for (int a = 0; a < 3; a++) F->v[i * 3 + a] += acc[a] * h * sw;
        }
}
static double FLU_VS = 0.1, FLU_VW = 0.3;   /* 이보다 느리면 조용함 · 이보다 빠른 깨어 있는 입자는 이웃을 깨움 (단위/초 · 간격 0.12 기준 · 간격에 비례) */
static void fluWake(Flu *F, int nb, double h) {
    int n = F->n, any = 0; for (int i = 0; i < n && !any; i++) any = F->slp[i] >= FLU_ZZ; if (!any) return;
    for (int j = 0; j < nb; j++) {   /* 움직이는 몸 (kinematic 포함): 몸 둘레 h + 이번 걸음 이동만큼 */
        BCache *k = &BCC[j]; if (k->skip) continue; double *bv = k->o->m3->bvel, sp = sqrt(dot3g(bv, bv));
        if (sp < 0.02 && !k->o->m3->bkin) continue; double m = F->h + 2 * sp * h;
        for (int i = 0; i < n; i++) { if (F->slp[i] < FLU_ZZ) continue; double nr[3], dep; if (pbHitC(k, &F->x[i * 3], m, nr, &dep)) F->slp[i] = 0; }
    }
    for (int k = 0; k < nRW; k++) { RWind *r = &RW[k]; if (r->dim != 3) continue;   /* 바람 구역 안 */
        for (int i = 0; i < n; i++) { double *p = &F->x[i * 3]; if (F->slp[i] >= FLU_ZZ && p[0] >= r->lo[0] && p[0] <= r->hi[0] && p[1] >= r->lo[1] && p[1] <= r->hi[1] && p[2] >= r->lo[2] && p[2] <= r->hi[2]) F->slp[i] = 0; } }
}
static void fluSleep(Flu *F) {   /* 걸음 끝: 덩어리 속에서 조용한 입자는 잠 · 빠른 입자는 이웃의 잠든 입자를 깨움 */
    int n = F->n; double k = F->sp / 0.12, vs = FLU_VS * k, vw = FLU_VW * k, vs2 = vs * vs, vw2 = vw * vw;
    for (int i = 0; i < n; i++) {
        double *v = &F->v[i * 3], s2 = dot3g(v, v);
        if (F->slp[i] >= FLU_ZZ) { if (s2 > vw2) F->slp[i] = 0; else { v[0] = v[1] = v[2] = 0; } continue; }   /* 잠든 입자가 밀렸으면 (소프트바디) 깸 */
        if (F->nn[i] >= FLU_NNI && s2 < vs2) { if (++F->slp[i] >= FLU_ZZ) v[0] = v[1] = v[2] = 0; } else F->slp[i] = 0;
    }
    for (int i = 0; i < n; i++) {
        if (F->slp[i] >= FLU_ZZ) continue; double *v = &F->v[i * 3]; if (dot3g(v, v) <= vw2) continue;
        int *L = &F->nbr[i * FLU_NB]; for (int u = 0; u < F->nn[i]; u++) if (F->slp[L[u]] >= FLU_ZZ) F->slp[L[u]] = 0;
    }
}
#define FLU_JET 0.4   /* 이보다 빠르게 모여들어야 솟음 (떨림은 빼고) */
static void flJet(void *cx, int i0, int i1) {   /* 위에 이웃이 거의 없는 겉 입자: 둘레 입자가 수평으로 다가오는 빠르기 (가중 평균) → 그 몫만큼 위로 (dp[1] = 원하는 위 속도 · 아니면 −1e9) */
    FluCx *X = cx; Flu *F = X->F; double k = 0.8 * X->ir, h = F->h;
    for (int i = i0; i < i1; i++) {
        F->dp[i * 3 + 1] = -1e9; int nn = F->nn[i]; if (nn < 10 || F->slp[i] >= FLU_ZZ) continue;   /* 튄 물방울은 빼고 덩어리 겉만 */
        double *p = &F->x[i * 3], *v = &F->v[i * 3], sw = 0, cv = 0; int *L = &F->nbr[i * FLU_NB], above = 0;
        for (int u = 0; u < nn; u++) {
            int j = L[u]; double *q = &F->x[j * 3], dx = p[0] - q[0], dz = p[2] - q[2], dy = q[1] - p[1], r = sqrt(dx * dx + dz * dz + dy * dy); if (r >= h || r < 1e-9) continue;
            if (dy > 0.3 * h) { if (++above > 1) break; continue; }
            double rh = sqrt(dx * dx + dz * dz); if (rh < 1e-9) continue; double w = 1 - r / h, *vj = &F->v[j * 3];
            cv += w * ((vj[0] - v[0]) * dx + (vj[2] - v[2]) * dz) / rh; sw += w;
        }
        if (above > 1 || sw <= 0) continue; double c = cv / sw - FLU_JET; if (c <= 0) continue;
        F->dp[i * 3 + 1] = fmin(k * c, 4.0);
    }
}
static void fluPourSpawn(Flu *F, double h) {   /* 붓기 (모든 방식 같음) */
    if (F->pour && F->n < FLU_MAX) {   /* 붓기: 붓는 방향에 수직인 작은 원판에서 입자를 냄 */
        F->acc += F->rate * h; double d[3] = {F->ev[0], F->ev[1], F->ev[2]}, L = sqrt(dot3g(d, d)), u[3], w[3];
        if (L < 1e-9) { d[0] = 0; d[1] = -1; d[2] = 0; L = 1; } for (int a = 0; a < 3; a++) d[a] /= L;
        double t[3] = {fabs(d[1]) < 0.9 ? 0 : 1, fabs(d[1]) < 0.9 ? 1 : 0, 0}; cross3(d, t, u); double ul = sqrt(dot3g(u, u)); for (int a = 0; a < 3; a++) u[a] /= ul; cross3(d, u, w);
        int k = 0, tot = (int)F->acc;
        /* 원판 반지름 = 초당 개수 · 속도에 맞는 굵기 (입자 하나 = sp³ 부피) — 예전에는 늘 1.2 sp 라 많이 부으면 9 배쯤 겹쳐 서로 밀어내며 꼭지 밑에 둥근 덩어리가 생겼음 */
        double vs = L > 1e-6 ? L : 1, R0 = sqrt(F->rate * F->sp * F->sp * F->sp / (M_PI * vs)); if (R0 < 1.2 * F->sp || ENVON("JDH_OLDPOUR")) R0 = 1.2 * F->sp;
        while (F->acc >= 1 && F->n < FLU_MAX) {   /* 이 걸음에 낸 것들은 흐르는 쪽으로 나눠 놓음 (한 점에 겹치면 서로 세게 밀어내 튐) · 원판 위는 해바라기 꼴 */
            F->acc -= 1; fluGrow(F, F->n + 1); int i = F->n++; F->spn++;
            double an = F->spn * 2.39996323, rr = R0 * sqrt((F->spn % 7 + 0.5) / 7.0);
            if (F->emode != 0 && !ENVON("JDH_OLDSTREAM")) rr = 0;   /* 높이장 · 보이기만: 물줄기 입자는 서로 밀지 않으므로 한 줄 (축) 위에 냄 — 원판에 흩뿌리면 겉면이 울퉁불퉁 출렁여 보였음 · 굵기는 그림에서 */
            double along = L * h * (k + 0.5) / (tot > 0 ? tot : 1); k++;
            for (int a = 0; a < 3; a++) { F->x[i * 3 + a] = F->ep[a] + (u[a] * cos(an) + w[a] * sin(an)) * rr + d[a] * along; F->v[i * 3 + a] = F->ev[a]; } F->slp[i] = 0; F->nn[i] = 5;   /* 5 = 물줄기 (그림에서 조금만 키움 · 높이장 방식에서는 이웃을 세지 않음) */
        }
    }
}
static int seaSwallow(const double *x, const double *v);   /* g10b: 바다 · 호수 수면 아래로 들어온 입자 = 큰 물에 섞임 */
static void fluSub(Flu *F, Obj **B, int nb, double h) {
    double g = BOX_G * boxGrav;
    fluPourSpawn(F, h);
    int n = F->n; if (!n) return;
    fluWake(F, nb, h);   /* 움직이는 몸 · 바람 둘레의 잠든 입자를 깨움 */
    if (nRW) rwFlu(F, B, nb, h);   /* 구역 바람 */
    for (int i = 0; i < n; i++) { if (F->slp[i] < FLU_ZZ) F->v[i * 3 + 1] -= g * h; for (int a = 0; a < 3; a++) F->xp[i * 3 + a] = F->x[i * 3 + a] + F->v[i * 3 + a] * h; }
    fluNeigh(F);
    double ir = 1 / F->rho0, sc = -0.0015 / (F->eps / 0.15), att = 0.5 * F->ten;
    double tk = F->sp / 0.12;   /* 표면장력 · 부착의 가속은 입자 간격에 비례 (간격을 줄여 입자가 많아져도 같은 모양 · 같은 안정성) */
    FluCx X = {F, ir, sc, att, F->h, pow(F->h / 2, 6), 9.0 * F->ten * tk, 14.0 * F->ten * (0.4 + F->visc) * tk, 0.5 * F->sp, h, nb};   /* 여러 스레드로 나눠 도는 고리들 (입자마다 자기 칸만 씀 · 결과는 한 스레드와 같음) */
    memset(F->imp, 0, sizeof(float) * 3 * n); memset(F->crn, 0, sizeof(float) * 3 * n); memset(F->wup, 0, sizeof(float) * 3 * n); fluSolid(F, B, nb, h, 0, 1);   /* 벽을 뚫고 지나간 뒤에는 밖으로 밀려 나므로, 풀기 전 · 매 반복마다 몸 밖으로 */
    for (int it = 0; it < 4; it++) {
        pfor(n, flDens, &X);
        pfor(n, flPos, &X);
        for (int i = 0; i < n * 3; i++) F->xp[i] += F->dp[i];
        fluSolid(F, B, nb, h, it == 3, 0);
    }
    for (int i = 0; i < n; i++) for (int a = 0; a < 3; a++) F->v[i * 3 + a] = (F->xp[i * 3 + a] - F->x[i * 3 + a]) / h;
    if ((F->pour || F->spn) && !ENVON("JDH_NOSTREAMDAMP")) {   /* 공중의 물줄기 (이웃 적음 · 아무것에도 안 닿음 · 붓는 쪽으로 움직임) 는 붓는 방향에 수직인 속도를 줄임 — 실제 물줄기처럼 곧게 (입자끼리 미는 힘 · 표면장력이 쌓여 S 자로 휘던 것) */
        double d[3] = {F->ev[0], F->ev[1], F->ev[2]}, L = sqrt(dot3g(d, d)); if (L < 1e-9) { d[0] = 0; d[1] = -1; d[2] = 0; L = 1; } for (int a = 0; a < 3; a++) d[a] /= L;
        double k = exp(-10.0 * h);
        for (int i = 0; i < n; i++) { if (F->nn[i] >= 12) continue; float *im = &F->imp[i * 3]; if (im[0] != 0 || im[1] != 0 || im[2] != 0) continue;
            double *v = &F->v[i * 3], vd = v[0] * d[0] + v[1] * d[1] + v[2] * d[2], vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (vv < 1e-6 || vd < 0.5 * vv) continue;
            for (int a = 0; a < 3; a++) { double pa = v[a] - vd * d[a]; v[a] = vd * d[a] + pa * k; } } }
    {   /* 튀기기: 벽 · 바닥 · 몸에 빠르게 부딪힌 입자는 그 빠르기의 일부로 되튀고 옆으로 흩어짐 (점성이 크면 덜 · 덩어리 속은 압력이 받으므로 겉 입자일수록 더) */
        double e = 0.42 * (1 - F->visc) * (1 - F->visc);
        for (int i = 0; i < n; i++) {
            float *im = &F->imp[i * 3]; double s2 = (double)im[0] * im[0] + (double)im[1] * im[1] + (double)im[2] * im[2]; if (s2 < 1e-6) continue;
            double sp = sqrt(s2), fs = F->nn[i] < 24 ? 1 - F->nn[i] / 30.0 : 0.2, k = e * fs; unsigned hsh = (unsigned)i * 2654435761u ^ (unsigned)F->spn * 40503u;
            double r1 = ((hsh >> 8) & 1023) / 1023.0 - 0.5, r2 = ((hsh >> 18) & 1023) / 1023.0 - 0.5;   /* 옆으로 조금씩 다르게 (같은 방울로 뭉치지 않게) */
            double nv[3] = {im[0] / sp, im[1] / sp, im[2] / sp}, t[3] = {fabs(nv[1]) < 0.9 ? 0 : 1, fabs(nv[1]) < 0.9 ? 1 : 0, 0}, u[3], w[3]; cross3(nv, t, u); double ul = sqrt(dot3g(u, u)); for (int a = 0; a < 3; a++) u[a] /= ul; cross3(nv, u, w);
            for (int a = 0; a < 3; a++) F->v[i * 3 + a] += im[a] * k + (u[a] * r1 + w[a] * r2) * sp * k * 0.8;
        }
        double ec = (1 - F->visc) * (1 - F->visc);   /* 왕관 물보라: 빠르게 떨어지며 물에 들어가는 몸 둘레 고리의 겉 물이 위 · 밖으로 (점성이 크면 덜) */
        for (int j = 0; j < nb; j++) {
            BCache *k = &BCC[j]; if (k->skip || k->im <= 0) continue; double bs = -k->o->m3->bvel[1]; if (bs < 2 * FLU_SPL) continue;
            double R = k->rad, ring = R + 4 * F->sp + 0.3 * R;
            for (int i = 0; i < n; i++) {
                double *x = &F->x[i * 3], dx = x[0] - k->c[0], dz = x[2] - k->c[2], d = sqrt(dx * dx + dz * dz);
                if (d < 0.5 * R || d > ring || x[1] < k->c[1] - R - 2 * F->sp || x[1] > k->c[1] + 0.5 * R || F->nn[i] > 24) continue;
                double f = 1 - fmax(0, d - R) / (ring - R); float *c2 = &F->crn[i * 3];
                double up = 0.75 * bs * f, out = 0.5 * bs * f; if (up > c2[1]) c2[1] = (float)up; c2[0] = (float)(dx / d * out); c2[2] = (float)(dz / d * out);
            }
        }
        for (int i = 0; i < n; i++) { float *cr = &F->crn[i * 3]; if (cr[0] == 0 && cr[1] == 0 && cr[2] == 0) continue; double *v = &F->v[i * 3]; for (int a = 0; a < 3; a++) { double want = cr[a] * ec; if ((want > 0 && v[a] < want) || (want < 0 && v[a] > want)) v[a] = want; } }
        double kw = 1.0 * ec * fmin(1, 1.5 / fmax(F->dens, 0.01));   /* 벽 타고 오름: 가볍고 묽을수록 높이 (수은 · 꿀은 거의 안 오름) */
        for (int i = 0; i < n; i++) {
            float *wu = &F->wup[i * 3]; double s2 = (double)wu[0] * wu[0] + (double)wu[1] * wu[1] + (double)wu[2] * wu[2]; if (s2 < 1e-8) continue;
            double sp = sqrt(s2), t[3] = {wu[0] / sp, wu[1] / sp, wu[2] / sp}, *v = &F->v[i * 3], cur = dot3g(v, t), want = kw * sp; if (cur < 0.6 * want) for (int a = 0; a < 3; a++) v[a] += t[a] * (want - cur);
        }
        FluCx J = {F, ec}; pfor(n, flJet, &J);   /* 뾰족한 물마루: 겉에서 물이 옆으로 모여드는 곳은 위로 솟음 (물결끼리 만남 · 벽에서 되튄 물결) */
        for (int i = 0; i < n; i++) { double up = F->dp[i * 3 + 1]; if (up > F->v[i * 3 + 1]) F->v[i * 3 + 1] = up; }
    }
    fluBuoy(F, B, nb, h);
    double c = 0.02 + 0.5 * F->visc;   /* XSPH 점성: 이웃 속도 쪽으로 */
    pfor(n, flXsph, &X);
    for (int i = 0; i < n * 3; i++) { F->v[i] += c * F->dp[i]; F->x[i] = F->xp[i]; }
    if (!ENVON("JDH_NOVORT")) { if (n > FL_OMN) { FL_OMN = n * 2; FL_OM = jb_realloc(FL_OM, sizeof(float) * 4 * FL_OMN); }
        static double ve = -1; if (ve < 0) { const char *e = getenv("JDH_VORT"); ve = e ? atof(e) : 1.0; }
        FluCx V = X; V.pr = ve * F->sp * 6 * (1 - fmin(0.9, F->visc)); pfor(n, flVort1, &V); pfor(n, flVort2, &V); }   /* ε = 입자 간격 × 6 m/s (점성이 크면 줄임) */
    { double vm = 4 * F->h / h; if (vm < 20) vm = 20; double vm2 = vm * vm;   /* 안전: 한 걸음에 h 의 4 배보다 빨리 날아가지 않음 (겹쳐 생긴 입자가 터지듯 튀는 것 막음) */
      for (int i = 0; i < n; i++) { double *v = &F->v[i * 3], s2 = dot3g(v, v); if (s2 > vm2) { double k = vm / sqrt(s2); v[0] *= k; v[1] *= k; v[2] *= k; } } }
    if (F->ten > 0) {   /* 부착 (벽 타고 오름 · 적심): 몸 겉에서 h 안의 입자를 겉 쪽으로 당김 (세기 = 표면장력 × (0.4 + 점성) · 가운데 h/2 에서 가장 셈) + 벽 따라 미끄러짐을 점성만큼 줄임 */
        pfor(n, flAdh, &X);
    }
    if (F->ten > 0) {   /* 표면장력 (Akinci 2013): 응집 (가까우면 밀고 h/2 근처에서 가장 세게 당김) + 곡률 (겉면 법선 차이) → 가는 줄 · 얇은 막이 방울로 뭉침 */
        pfor(n, flNorm, &X);
        pfor(n, flTen, &X);
    }
    fluSleep(F);
    int w = 0;   /* 아주 아래로 떨어진 입자는 버림 */
    for (int i = 0; i < n; i++) { if (F->x[i * 3 + 1] < -60 || seaSwallow(&F->x[i * 3], &F->v[i * 3])) continue; if (w != i) { memcpy(&F->x[w * 3], &F->x[i * 3], sizeof(double) * 3); memcpy(&F->v[w * 3], &F->v[i * 3], sizeof(double) * 3); F->nn[w] = F->nn[i]; F->slp[w] = F->slp[i]; F->lam[w] = F->lam[i]; F->rho[w] = F->rho[i]; } w++; }
    if (w != n) F->nbAll = 1;   /* 번호가 바뀜 → 이웃 목록 다시 */
    F->n = w;
}
/* (「물줄기가 젤리 같음 · 이 높이에 중력이면 직선 · 실제 물 사진 따라」) 수도꼭지 물줄기 (사진 · 연속 방정식): 유리 기둥처럼 매끈하고 곧으며
   떨어질수록 빨라지는 만큼 가늘어짐 — 단면 넓이 × 빠르기 = 붓는 양 → 반지름 r = √(붓는 양 / (π · 빠르기))
   높이장 · 보이기만 방식에서 아직 아무것에도 닿지 않은 물줄기 입자 (nn 5) 는 장에 찍지 않고, 입자 차례 (= 낸 차례) 를 이은 선을 따라 둥근 기둥을 만듦 (입자가 휘면 기둥도 휨 · JDH_OLDSTREAM=1 예전) */
static void fluTriS(Flu *F, int *nt, const double *a, const double *b, const double *c, const double *na, const double *nb_, const double *nc, double fa, double fb, double fc);
static int fluCoh(const Flu *F, int i) {
    static int off = -1; if (off < 0) off = getenv("JDH_OLDSTREAM") != NULL;
    return !off && F->emode != 0 && F->nn && F->nn[i] == 5 && F->v;
}
static void fluStreamOut(Flu *F, int *nt, double (*P)[4], int m) {   /* 점 m 개 (아래 → 위 · 낸 차례) 를 이은 둥근 기둥 · 반지름은 점마다 */
    enum { SEG = 16 };
    static double (*Q)[4]; static int cq; if (m + 2 > cq) { cq = m + 64; Q = jb_realloc(Q, sizeof(double) * 4 * cq); }
    memcpy(Q, P, sizeof(double) * 4 * m);   /* 고르게: 이웃 평균 (끝 점은 그대로) */
    for (int k = 1; k + 1 < m; k++) for (int a = 0; a < 4; a++) Q[k][a] = 0.25 * P[k - 1][a] + 0.5 * P[k][a] + 0.25 * P[k + 1][a];
    /* 고른 간격으로 다시 나눔 (아래쪽 입자 간격 ≈ 2 cm 은 물결보다 성김) — 꼭지 (위 끝) 부터 잰 길이 sv */
    static double (*U)[5]; static int cu; double L = 0; for (int k = m - 1; k > 0; k--) L += sqrt((Q[k][0] - Q[k - 1][0]) * (Q[k][0] - Q[k - 1][0]) + (Q[k][1] - Q[k - 1][1]) * (Q[k][1] - Q[k - 1][1]) + (Q[k][2] - Q[k - 1][2]) * (Q[k][2] - Q[k - 1][2]));
    double ds = fmax(0.0025, Q[m - 1][3] * 0.5); int nu = (int)(L / ds) + 2; if (nu > 800) { nu = 800; ds = L / (nu - 2); } if (nu < 2) nu = 2;
    if (nu > cu) { cu = nu + 64; U = jb_realloc(U, sizeof(double) * 5 * cu); }
    { int k = m - 1; double acc = 0, seg = 0; int u = 0;
      for (double sv = 0; u < nu; sv += ds) { while (k > 0) { seg = sqrt((Q[k][0] - Q[k - 1][0]) * (Q[k][0] - Q[k - 1][0]) + (Q[k][1] - Q[k - 1][1]) * (Q[k][1] - Q[k - 1][1]) + (Q[k][2] - Q[k - 1][2]) * (Q[k][2] - Q[k - 1][2])); if (acc + seg >= sv || k == 1) break; acc += seg; k--; }
          double t = seg > 1e-9 ? fmin(1, fmax(0, (sv - acc) / seg)) : 0; if (k == 0) t = 0; int k0 = k, k1 = k > 0 ? k - 1 : 0;
          for (int a = 0; a < 4; a++) U[u][a] = Q[k0][a] + (Q[k1][a] - Q[k0][a]) * t; U[u][4] = fmin(sv, L); u++; if (sv >= L) break; }
      nu = u; }
    if (nu < 2) return;
    static int calm = -1; if (calm < 0) calm = getenv("JDH_CALMSTREAM") != NULL;
    double tv = F->tv, rate = F->rate > 1 ? F->rate : 140, v0 = sqrt(F->ev[0] * F->ev[0] + F->ev[1] * F->ev[1] + F->ev[2] * F->ev[2]); if (v0 < 0.3) v0 = 0.3; (void)rate;
    double prevU[3] = {1, 0, 0}; int have = 0;
    static double (*R)[SEG][6]; static int cr; if (nu > cr) { cr = nu + 64; R = jb_realloc(R, sizeof(double) * 6 * SEG * cr); }
    for (int k = 0; k < nu; k++) {
        double t[3]; int k0 = k > 0 ? k - 1 : k, k1 = k + 1 < nu ? k + 1 : k; for (int a = 0; a < 3; a++) t[a] = U[k1][a] - U[k0][a];   /* 아래로 향함 (U[0] = 꼭지) */
        double tl = sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]); if (tl < 1e-9) { t[0] = 0; t[1] = -1; t[2] = 0; tl = 1; } for (int a = 0; a < 3; a++) t[a] /= tl;
        double u[3]; if (!have) { double ref[3] = {fabs(t[1]) < 0.9 ? 0 : 1, fabs(t[1]) < 0.9 ? 1 : 0, 0}; cross3(t, ref, u); have = 1; }
        else { double pr = prevU[0] * t[0] + prevU[1] * t[1] + prevU[2] * t[2]; for (int a = 0; a < 3; a++) u[a] = prevU[a] - pr * t[a]; }   /* 비틀림 없이 옮김 */
        double ul = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); if (ul < 1e-9) { u[0] = 1; u[1] = 0; u[2] = 0; ul = 1; } for (int a = 0; a < 3; a++) u[a] /= ul; memcpy(prevU, u, sizeof u);
        double w[3]; cross3(t, u, w);
        /* 실제 물줄기 (사진): 꼭지에서는 매끈 → 떨어질수록 겉에 잔물결 (표면장력이 키우는 굵기 출렁임 · 파장 ≈ 9 × 반지름) 이 커지며 물과 같이 아래로 흐름
           + 꼭지 구멍 모양 때문에 단면이 살짝 납작해졌다 돌아오는 출렁임 (2 갈래 · 길이 따라 돎) — 시간에 따라 흘러 반사 줄이 반짝임 */
        double r0 = U[k][3], sv = U[k][4], vh = sqrt(v0 * v0 + 2 * 9.8 * fmax(0, sv)), tsec = sv > 0 ? (vh - v0) / 9.8 : 0, lam = 9.0 * r0;
        double grow = calm ? 0 : fmin(0.16, 0.012 + 0.9 * tsec * tsec + 0.25 * tsec), ph = 6.283185307 * (sv / lam) - 6.283185307 * tv * vh / lam;
        double amp1 = grow * (0.6 * sin(ph) + 0.4 * sin(1.7 * ph + 1.3)), amp2 = calm ? 0 : fmin(0.08, 0.02 + 0.5 * tsec) * cos(sv / (14 * r0) * 6.283185307 - tv * 3.1);
        double dr = grow * 6.283185307 / lam * (0.6 * cos(ph) + 0.68 * cos(1.7 * ph + 1.3)) * r0;   /* 길이 방향 기울기 (법선용) */
        for (int j = 0; j < SEG; j++) { double an = j * 6.283185307 / SEG, c = cos(an), sn = sin(an), rr = r0 * (1 + amp1 + amp2 * cos(2 * an)); double nr[3];
            for (int a = 0; a < 3; a++) nr[a] = u[a] * c + w[a] * sn - t[a] * dr;
            double nl = sqrt(nr[0] * nr[0] + nr[1] * nr[1] + nr[2] * nr[2]); for (int a = 0; a < 3; a++) { R[k][j][a + 3] = nr[a] / nl; R[k][j][a] = U[k][a] + (u[a] * c + w[a] * sn) * rr; } }
    }
    for (int k = 0; k + 1 < nu; k++) for (int j = 0; j < SEG; j++) { int j1 = (j + 1) % SEG;
        const double *a0 = R[k][j], *a1 = R[k][j1], *b0 = R[k + 1][j], *b1 = R[k + 1][j1];
        fluTriS(F, nt, a0, b0, a1, a0 + 3, b0 + 3, a1 + 3, 0, 0, 0); fluTriS(F, nt, a1, b0, b1, a1 + 3, b0 + 3, b1 + 3, 0, 0, 0); }
    for (int e = 0; e < 2; e++) { int k = e ? nu - 1 : 0, kk = e ? nu - 2 : 1; double c[3] = {U[k][0], U[k][1], U[k][2]}, nn[3];   /* 끝 마개 */
        for (int a = 0; a < 3; a++) nn[a] = U[k][a] - U[kk][a]; double l = sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]); if (l < 1e-9) continue; for (int a = 0; a < 3; a++) nn[a] /= l;
        for (int j = 0; j < SEG; j++) { int j1 = (j + 1) % SEG; fluTriS(F, nt, c, R[k][j], R[k][j1], nn, R[k][j] + 3, R[k][j1] + 3, 0, 0, 0); } }
}
static double fluDropK(void) { static double k = -1; if (k < 0) { const char *e = getenv("JDH_SPLASH"); k = e ? atof(e) : 0.35; } return k; }   /* 이어진 물줄기의 튀는 몫 (보통 물방울 대비) */
/* 튄 물방울: 반지름 2.5 ~ 5 mm 의 작은 방울 · 날아가는 쪽으로 빠르기만큼 늘임 (사진 속 물방울 꼬리) — 입자 하나 (간격³) 의 물이지만 그림은 실제 방울 크기 */
static void fluDrops(Flu *F, int *nt) {
    static int off = -1; if (off < 0) off = getenv("JDH_OLDSTREAM") != NULL; if (off || !F->nn || !F->v || F->emode == 0) return;
    enum { DS = 8, DR = 4 };
    for (int i = 0; i < F->n; i++) { if (F->nn[i] != 1) continue;
        const double *x = &F->x[i * 3], *v = &F->v[i * 3]; double vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        unsigned h = (unsigned)i * 2654435761u; double r = 0.0025 + 0.0025 * ((h >> 8) & 255) / 255.0, st = 1 + fmin(0.3, vv * 0.0015 / r);   /* 작은 물방울은 표면장력으로 거의 공 (쌀알처럼 길게 늘이던 것) · 빠를 때만 살짝 */
        double ob = 1 - 0.14 * (r / 0.005);   /* 크면 아래위로 살짝 납작 (공기 · 무게) */
        double t[3] = {0, 1, 0}; if (vv > 1e-6) for (int a = 0; a < 3; a++) t[a] = v[a] / vv;
        double ref[3] = {fabs(t[1]) < 0.9 ? 0 : 1, fabs(t[1]) < 0.9 ? 1 : 0, 0}, u[3], w[3]; cross3(t, ref, u); double ul = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); for (int a = 0; a < 3; a++) u[a] /= ul; cross3(t, u, w);
        double P[DR + 1][DS][6];
        for (int j = 0; j <= DR; j++) { double th = M_PI * j / DR, cz = cos(th), sz = sin(th);
            for (int k = 0; k < DS; k++) { double ph = 6.283185307 * k / DS, cx = cos(ph) * sz, cy = sin(ph) * sz;
                for (int a = 0; a < 3; a++) { double nrm = u[a] * cx + w[a] * cy + t[a] * cz; P[j][k][a + 3] = nrm; P[j][k][a] = x[a] + (u[a] * cx + w[a] * cy) * r + t[a] * cz * r * st; }
                P[j][k][1] = x[1] + (P[j][k][1] - x[1]) * ob; P[j][k][4] /= ob; { double nl = sqrt(P[j][k][3] * P[j][k][3] + P[j][k][4] * P[j][k][4] + P[j][k][5] * P[j][k][5]); for (int a = 3; a < 6; a++) P[j][k][a] /= nl; } } }
        for (int j = 0; j < DR; j++) for (int k = 0; k < DS; k++) { int k1 = (k + 1) % DS;
            const double *a0 = P[j][k], *a1 = P[j][k1], *b0 = P[j + 1][k], *b1 = P[j + 1][k1];
            if (j > 0) fluTriS(F, nt, a0, b0, a1, a0 + 3, b0 + 3, a1 + 3, 0, 0, 0);
            if (j < DR - 1) fluTriS(F, nt, a1, b0, b1, a1 + 3, b0 + 3, b1 + 3, 0, 0, 0); }
    }
}
static void fluStream(Flu *F, int *nt) {
    int n = F->n, m = 0; if (!F->v || !F->nn) return;
    static double (*P)[4]; static int cap; if (n + 2 > cap) { cap = n + 64; P = jb_realloc(P, sizeof(double) * 4 * cap); }
    double q = F->sp * F->sp * F->sp, rate = F->rate > 1 ? F->rate : 140, v0 = sqrt(F->ev[0] * F->ev[0] + F->ev[1] * F->ev[1] + F->ev[2] * F->ev[2]); if (v0 < 0.3) v0 = 0.3;
    double Rb = 0.8 * sqrt(rate * q / (M_PI * v0));   /* 굵기는 거의 고르게: 꼭지 바로 아래만 살짝 좁아지고 (최소 0.85 배) 그 아래는 같은 굵기 */
    #define SRAD(vv) (Rb * fmax(0.85, sqrt(v0 / fmax(v0, (vv)))))
    for (int i = 0; i < n; i++) { if (!fluCoh(F, i)) continue; const double *x = &F->x[i * 3], *v = &F->v[i * 3]; double vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (vv < 0.05) vv = 0.05;
        if (m && hypot(hypot(x[0] - P[m - 1][0], x[1] - P[m - 1][1]), x[2] - P[m - 1][2]) > 0.25 + 0.2 * vv) { if (m >= 2) fluStreamOut(F, nt, P, m); m = 0; }   /* 끊긴 곳 (붓기를 멈췄다 다시) = 따로 */
        P[m][0] = x[0]; P[m][1] = x[1]; P[m][2] = x[2]; P[m][3] = SRAD(vv); m++; }
    if (m >= 2) {   /* 아래 끝: 수면 아래로 조금 더 (불투명한 물이면 물속 몫은 잘림 · 끝 마개가 수면 위에 둥글게 보이지 않게) */
        double d[3] = {P[0][0] - P[1][0], P[0][1] - P[1][1], P[0][2] - P[1][2]}, l = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l > 1e-9) { memmove(P + 1, P, sizeof(double) * 4 * m); for (int a = 0; a < 3; a++) P[0][a] = P[1][a] + d[a] / l * 4 * F->sp; P[0][3] = P[1][3]; m++; } }
    if (F->pour && m) {   /* 꼭지 끝까지 */
        double L = sqrt(F->ev[0] * F->ev[0] + F->ev[1] * F->ev[1] + F->ev[2] * F->ev[2]); if (L < 1e-6) L = 1;
        P[m][0] = F->ep[0]; P[m][1] = F->ep[1]; P[m][2] = F->ep[2]; P[m][3] = SRAD(L); m++; }
    #undef SRAD
    if (m >= 2) fluStreamOut(F, nt, P, m);
}
typedef struct { Flu *F; double *lo, cs, Rs; int *N, Rc; double boost; const double *px; double tr2; } FluMx;
static void flSplat(void *cx, int z0, int z1) {   /* 입자 → 장 (z 가 z0 ~ z1 − 1 인 판만) · 튄 물방울: 이웃이 적은 입자는 더 크게 더해 혼자서도 겉면이 생김 (원래는 덩어리 겉면 값에 못 미쳐 안 보였음) */
    FluMx *X = cx; Flu *F = X->F; double *lo = X->lo, cs = X->cs, Rs = X->Rs, boost = X->boost; int *N = X->N, Rc = X->Rc;
    for (int i = 0; i < F->n; i++) {
        /* 공중의 물줄기 입자는 속도 반대쪽으로 늘여 찍음 (다음 입자까지의 간격만큼 · 최대 8 점) — 빨라질수록 입자 사이가 벌어져 물줄기가 중간에 사라지던 것 */
        int nn0 = F->nn ? F->nn[i] : 30, ns = 1; double sv[3] = {0, 0, 0};
        if (fluCoh(F, i)) continue;   /* 이어진 물줄기는 fluStream 이 매끈한 기둥으로 그림 */
        if (nn0 == 7 && F->emode != 0 && !ENVON("JDH_OLDSTREAM")) continue;
        if (nn0 == 1 && F->emode != 0 && !ENVON("JDH_OLDSTREAM")) continue;   /* 튄 물방울은 fluDrops 가 작은 방울로 그림 (2 cm 입자 덩어리가 혹처럼 보였음) */   /* 물속으로 파고든 물줄기 (물속 · 수면 위로 둥근 혹이 비치던 것) */
        if (nn0 < 12 && F->v && (F->pour || F->spn) && !ENVON("JDH_NOSTREAK")) { const double *v = &F->v[i * 3]; double vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (vv > 0.2) { double rt = F->rate > 1 ? F->rate : 140, Ls = fmin(vv * 7 / rt, 0.6); ns = (int)ceil(Ls / (0.5 * F->sp)); if (ns > 24) ns = 24; if (ns < 1) ns = 1; for (int a = 0; a < 3; a++) sv[a] = -v[a] / vv * Ls / ns; } }
        for (int si = 0; si < ns; si++) {
        double pS[3] = {X->px[i * 3] + sv[0] * si, X->px[i * 3 + 1] + sv[1] * si, X->px[i * 3 + 2] + sv[2] * si};
        if (si && F->pour) { double e[3] = {pS[0] - F->ep[0], pS[1] - F->ep[1], pS[2] - F->ep[2]}, d[3] = {F->ev[0], F->ev[1], F->ev[2]}; if (e[0] * d[0] + e[1] * d[1] + e[2] * d[2] < 0) break; }   /* 꼭지 위로는 늘이지 않음 */
        const double *p = pS; int cz = (int)lround((p[2] - lo[2]) / cs); if (cz + Rc < z0 || cz - Rc >= z1) continue;
        int nn = nn0; double wgt = nn < 8 ? 1 + boost * ((8 - nn) / 8.0) * ((8 - nn) / 8.0) : 1;
        if (nn < FLU_SHEET) { double ws = 1 + FLU_SHEETK * (FLU_SHEET - nn) / (double)FLU_SHEET; if (ws > wgt) wgt = ws; }   /* 얇게 퍼진 물 (한두 겹): 장 값이 덩어리 겉면 값에 못 미쳐 구멍이 숭숭 → 이웃이 적을수록 조금 더 더함 */
        if (ns > 1 || (nn0 < 12 && F->pour)) { double vv2 = F->v ? sqrt(F->v[i * 3] * F->v[i * 3] + F->v[i * 3 + 1] * F->v[i * 3 + 1] + F->v[i * 3 + 2] * F->v[i * 3 + 2]) : 1; wgt = 0.35 * fmax(1.6, vv2); }   /* 물줄기 점은 늘 같은 간격 (반 칸) · 무게 ∝ 빠르기 (빠를수록 입자 사이가 벌어지므로 줄기 1 m 당 양이 고르게 — 예전엔 아래 끝이 등치면 아래로 떨어져 수면 위에서 끊겼음) */
        double iR = 1 / (Rs * Rs);
        double D[3][16]; int c0[3]; for (int a = 0; a < 3; a++) c0[a] = (int)lround((p[a] - lo[a]) / cs);
        for (int a = 0; a < 3; a++) for (int k = -Rc; k <= Rc; k++) { double d = lo[a] + (c0[a] + k) * cs - p[a]; D[a][k + Rc] = d * d * iR; }
        float DX[16]; for (int k = 0; k <= 2 * Rc; k++) DX[k] = (float)D[0][k];
        int x0 = c0[0] < Rc ? Rc - c0[0] : 0, x1 = 2 * Rc + 1; if (c0[0] - Rc + x1 > N[0]) x1 = N[0] - c0[0] + Rc;
        for (int z = -Rc; z <= Rc; z++) { int zz = c0[2] + z; if (zz < z0 || zz >= z1) continue; double qz = 1 - D[2][z + Rc]; if (qz <= 0) continue;
            for (int y = -Rc; y <= Rc; y++) { int yy = c0[1] + y; if (yy < 0 || yy >= N[1]) continue; double qy = qz - D[1][y + Rc]; if (qy <= 0) continue;
                float *row = F->fld + N[0] * (yy + (long)N[1] * zz) + c0[0] - Rc; float qf = (float)qy, wf = (float)wgt;
                for (int x = x0; x < x1; x++) { float q = qf - DX[x]; q = q > 0 ? q : 0; row[x] += wf * q * q * q; }
            } }
        }
    }
}
#define FLU_ICH 16   /* 등치면을 나누는 z 판 묶음 수 */
/* 장 고르기: 입자 하나하나가 겉면에 혹으로 비치지 않게 (외부 힘 없는 물은 매끈함) 5 칸 이항 [1 4 6 4 1]/16 을 축마다 FLU_BLUR 번 · 덩어리 속 값은 그대로라 겉면 위치는 거의 같음 */
#define FLU_BLUR 3
typedef struct { float *f; const int *N; int ax; } FluBl;
static void flBlur(void *cx, int a0, int a1) {   /* ax 축을 따라 · 다른 두 축 줄 a0 ~ a1 − 1 */
    FluBl *X = cx; const int *N = X->N; int ax = X->ax, n = N[ax]; long st = ax == 0 ? 1 : ax == 1 ? N[0] : (long)N[0] * N[1];
    int o1 = ax == 0 ? 1 : 0, o2 = ax == 2 ? 1 : 2; long s1 = o1 == 0 ? 1 : N[0], s2 = o2 == 1 ? N[0] : (long)N[0] * N[1];
    float tmp[1024 + 4]; if (n > 1024) return;
    if (ax) {   /* 세로 · 깊이 축: 가로 줄 (메모리에 이어진 8 칸) 을 한꺼번에 — 한 칸씩 건너뛰며 읽으면 캐시를 계속 놓침 */
        for (int r = a0; r < a1; ) { int i1 = r % N[o1], m = N[o1] - i1; if (m > a1 - r) m = a1 - r; if (m > 8) m = 8;   /* o1 = 가로 (0) */
            float *b = X->f + i1 + (r / N[o1]) * s2, m2[8] = {0}, m1[8] = {0}, c[8], p1[8], p2[8];
            for (int q = 0; q < 8; q++) { c[q] = q < m ? b[q] : 0; p1[q] = q < m && n > 1 ? b[st + q] : 0; }
            for (int k = 0; k < n; k++) { const float *nx = b + (k + 2) * st;
                if (k + 2 < n && m == 8) memcpy(p2, nx, sizeof p2); else for (int q = 0; q < 8; q++) p2[q] = k + 2 < n && q < m ? nx[q] : 0;
                float o[8]; for (int q = 0; q < 8; q++) o[q] = (m2[q] + p2[q] + 4 * (m1[q] + p1[q]) + 6 * c[q]) * (1.0f / 16);
                if (m == 8) memcpy(b + k * st, o, sizeof o); else for (int q = 0; q < m; q++) b[k * st + q] = o[q];
                memcpy(m2, m1, sizeof m2); memcpy(m1, c, sizeof m1); memcpy(c, p1, sizeof c); memcpy(p1, p2, sizeof p1); }
            r += m; }
        return;
    }
    for (int r = a0; r < a1; r++) { int i1 = r % N[o1], i2 = r / N[o1]; float *b = X->f + i1 * s1 + i2 * s2;
        tmp[0] = tmp[1] = tmp[n + 2] = tmp[n + 3] = 0; memcpy(tmp + 2, b, sizeof(float) * n); const float *t = tmp + 2;
        for (int k = 0; k < n; k++) b[k] = (t[k - 2] + t[k + 2] + 4 * (t[k - 1] + t[k + 1]) + 6 * t[k]) * (1.0f / 16); }
}
static double (*ISO_B[FLU_ICH])[3]; static int ISO_C[FLU_ICH], ISO_N[FLU_ICH], ISO_O[FLU_ICH];
typedef struct { Flu *F; const float *f; int *N; double *lo, cs; float iso; int nch; } FluIso;
static void flIso(void *cx, int c0, int c1) {
    FluIso *X = cx; int *N = X->N, cells = N[2] - 1;
    for (int c = c0; c < c1; c++) {
        int z0 = (int)((long)cells * c / X->nch), z1 = (int)((long)cells * (c + 1) / X->nch); ISO_N[c] = 0; if (z1 <= z0 || !ISO_C[c]) continue;
        double org[3] = {X->lo[0], X->lo[1], X->lo[2] + z0 * X->cs};
        ISO_N[c] = m3_iso(X->f + (long)N[0] * N[1] * z0, N[0], N[1], z1 - z0 + 1, X->iso, org, X->cs, ISO_B[c], ISO_C[c]);
    }
}
static void flIsoCopy(void *cx, int c0, int c1) {
    FluIso *X = cx; Flu *F = X->F; Model3 *md = F->md;
    for (int c = c0; c < c1; c++) { double (*o)[3] = md->v + (long)ISO_O[c] * 3, (*b)[3] = ISO_B[c]; for (int k = 0; k < ISO_N[c] * 3; k++) { o[k][0] = b[k][0] - F->P[0]; o[k][1] = b[k][1] - F->P[1]; o[k][2] = b[k][2] - F->P[2]; } }
}
/* 등치면 꼭짓점 법선 = 장의 기울기 (− ∇f · 삼선형 · 중심 차분) — 면마다 평평하게 칠해 삼각형이 깨진 듯 보이던 것 */
typedef struct { Flu *F; const float *f; const int *N; const double *lo; double cs; int t0; } FluNr;
static double flSample(const FluNr *X, double x, double y, double z) {
    const int *N = X->N; double u = (x - X->lo[0]) / X->cs, v = (y - X->lo[1]) / X->cs, w = (z - X->lo[2]) / X->cs;
    int i = (int)floor(u), j = (int)floor(v), k = (int)floor(w); if (i < 0) i = 0; if (j < 0) j = 0; if (k < 0) k = 0; if (i > N[0] - 2) i = N[0] - 2; if (j > N[1] - 2) j = N[1] - 2; if (k > N[2] - 2) k = N[2] - 2;
    double a = u - i, b = v - j, c = w - k; if (a < 0) a = 0; if (a > 1) a = 1; if (b < 0) b = 0; if (b > 1) b = 1; if (c < 0) c = 0; if (c > 1) c = 1;
    const float *f = X->f; long sx = 1, sy = N[0], sz = (long)N[0] * N[1], o = i + j * sy + k * sz;
    double c00 = f[o] * (1 - a) + f[o + sx] * a, c10 = f[o + sy] * (1 - a) + f[o + sy + sx] * a, c01 = f[o + sz] * (1 - a) + f[o + sz + sx] * a, c11 = f[o + sz + sy] * (1 - a) + f[o + sz + sy + sx] * a;
    return (c00 * (1 - b) + c10 * b) * (1 - c) + (c01 * (1 - b) + c11 * b) * c;
}
/* 기울기 (중심 차분 · 간격 = 칸 하나): 여섯 자리가 모두 같은 칸 안 비율이라 비율은 한 번만 셈 · 격자 끝이면 0 을 돌려줌 (flSample 여섯 번으로) */
static int flGrad(const FluNr *X, double x, double y, double z, double *g) {
    const int *N = X->N; double ic = 1 / X->cs, u = (x - X->lo[0]) * ic, v = (y - X->lo[1]) * ic, w = (z - X->lo[2]) * ic;
    int i = (int)u, j = (int)v, k = (int)w; if (!(u >= 1 && v >= 1 && w >= 1) || i > N[0] - 3 || j > N[1] - 3 || k > N[2] - 3) return 0;
    float a = (float)(u - i), b = (float)(v - j), c = (float)(w - k); long sy = N[0], sz = (long)N[0] * N[1]; const float *f = X->f + i + j * sy + k * sz;
    #define GX_(o, s) (f[(o) - (s)] - f[(o) + (s)])
    #define GL_(o, s) (GX_(o, s) + (GX_((o) + 1, s) - GX_(o, s)) * a)
    #define GP_(o, s) (GL_(o, s) + (GL_((o) + sy, s) - GL_(o, s)) * b)
    long S[3] = {1, sy, sz}; for (int q = 0; q < 3; q++) { float p0 = GP_(0, S[q]), p1 = GP_(sz, S[q]); g[q] = p0 + (p1 - p0) * c; }
    #undef GX_
    #undef GL_
    #undef GP_
    return 1;
}
static void flNormals(void *cx, int t0, int t1) {
    FluNr *X = cx; Flu *F = X->F; Model3 *md = F->md; double h = X->cs;
    for (int t = t0; t < t1; t++) { const double (*v)[3] = (const double (*)[3])(md->v + (long)t * 3); float *N = md->p[0].nrm[t];
        double e1[3] = {v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2]}, e2[3] = {v[2][0] - v[0][0], v[2][1] - v[0][1], v[2][2] - v[0][2]}, fn[3]; cross3(e1, e2, fn);
        for (int q = 0; q < 3; q++) { double x = v[q][0] + F->P[0], y = v[q][1] + F->P[1], z = v[q][2] + F->P[2];
            double g[3], l; if (!flGrad(X, x, y, z, g)) { g[0] = flSample(X, x - h, y, z) - flSample(X, x + h, y, z); g[1] = flSample(X, x, y - h, z) - flSample(X, x, y + h, z); g[2] = flSample(X, x, y, z - h) - flSample(X, x, y, z + h); }
            l = sqrt(dot3g(g, g));
            if (l < 1e-12 || dot3g(g, fn) <= 0) { double lf = sqrt(dot3g(fn, fn)); if (lf < 1e-12) lf = 1; for (int k = 0; k < 3; k++) g[k] = fn[k] / lf; l = 1; }
            for (int k = 0; k < 3; k++) N[q * 3 + k] = (float)(g[k] / l); } }
}
static void fluCap(Flu *F, int nt) {   /* 모델 칸이 늘 때만 삼각형 번호 · UV 를 채움 (늘 같은 값) */
    Model3 *md = F->md; Part3 *pt = &md->p[0]; if (nt <= F->tcap) return;
    int c2 = F->tcap ? F->tcap : 1024; while (c2 < nt) c2 *= 2;
    md->v = jb_realloc(md->v, sizeof(double) * 3 * (c2 * 3 + 1)); pt->t = jb_realloc(pt->t, sizeof(int) * 3 * (c2 + 1)); pt->uv = jb_realloc(pt->uv, sizeof(float) * 6 * (c2 + 1));
    pt->nrm = jb_realloc(pt->nrm, sizeof(float) * 9 * (c2 + 1));   /* 꼭짓점 법선 (부드러운 음영) */
    pt->fm = jb_realloc(pt->fm, sizeof(float) * 3 * (c2 + 1));   /* 꼭짓점 거품 */
    for (int k = F->tcap; k < c2; k++) { pt->t[k][0] = k * 3; pt->t[k][1] = k * 3 + 1; pt->t[k][2] = k * 3 + 2; for (int q = 0; q < 6; q++) pt->uv[k][q] = 0; }
    F->tcap = c2;
}
static void fluMesh(Flu *F) {   /* 입자 → 장 (격자) → 등치면 삼각형 → 모델 (오브젝트 자리 P 기준) */
    Model3 *md = F->md; Part3 *pt = &md->p[0];
    if (!F->n) { md->nv = 0; pt->ntri = 0; md->rad = 0; md->bbV = NULL; return; }
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}, Rs = FLU_RS * F->sp; const double *px = F->x;
    for (int i = 0; i < F->n; i++) for (int a = 0; a < 3; a++) { double v = px[i * 3 + a]; if (v < lo[a]) lo[a] = v; if (v > hi[a]) hi[a] = v; }
    double cs = FLU_CS * F->sp; int N[3];
    { long t0 = 1; for (int a = 0; a < 3; a++) t0 *= (long)ceil((hi[a] - lo[a] + 2 * (Rs + cs)) / cs) + 1;
      if (t0 > FLU_GMAX && F->nn) {   /* 멀리 튄 외톨이 방울 하나 때문에 격자 전체가 거칠어지지 않게: 상자는 덩어리 (이웃 3 이상) 로만 · 상자 밖 방울은 안 그림 */
          double l2[3] = {1e30, 1e30, 1e30}, h2[3] = {-1e30, -1e30, -1e30};
          for (int i = 0; i < F->n; i++) { if (F->nn[i] < 3) continue; for (int a = 0; a < 3; a++) { double v = px[i * 3 + a]; if (v < l2[a]) l2[a] = v; if (v > h2[a]) h2[a] = v; } }
          if (l2[0] < 1e29) { memcpy(lo, l2, sizeof lo); memcpy(hi, h2, sizeof hi); }
      } }
    md->liq = 1; md->liqY = (float)lo[1];
    for (int a = 0; a < 3; a++) { double mg = Rs + cs + (ENVON("JDH_FLUNOBLUR") ? 0 : 2 * FLU_BLUR * cs); lo[a] -= mg; hi[a] += mg; }   /* 흐림 (이항 5 칸 × FLU_BLUR) 이 격자 밖을 0 으로 봐서 끝 (물줄기 아래 끝 · 튄 방울) 이 깎이던 것 — 그만큼 여유 */
    for (;;) { long tot = 1; for (int a = 0; a < 3; a++) { N[a] = (int)ceil((hi[a] - lo[a]) / cs) + 1; tot *= N[a]; } if (tot <= FLU_GMAX) break; cs *= 1.15; }
    long tot = (long)N[0] * N[1] * N[2]; if (tot > F->fcap) { F->fcap = (int)tot; F->fld = jb_realloc(F->fld, sizeof(float) * tot); }
    memset(F->fld, 0, sizeof(float) * tot);
    FluMx X = {F, lo, cs, Rs, N, (int)ceil(Rs / cs), F->fI / 0.7 - 1, px, 0}; if (X.Rc > 7) X.Rc = 7;
    pforT(N[2], flSplat, &X, F->n > 1500 ? 4 : 1 << 30);   /* z 판을 나눠 여러 스레드로 (스레드마다 자기 판만 씀) */
    if (!ENVON("JDH_FLUNOBLUR")) for (int it = 0; it < FLU_BLUR; it++) for (int ax = 0; ax < 3; ax++) { FluBl B = {F->fld, N, ax}; int o1 = ax == 0 ? 1 : 0, o2 = ax == 2 ? 1 : 2; pforT(N[o1] * N[o2], flBlur, &B, F->n > 1500 ? 64 : 1 << 30); }
    FluIso I = {F, F->fld, N, lo, cs, (float)F->fI, FLU_ICH};
    pforT(FLU_ICH, flIso, &I, F->n > 1500 ? 1 : 1 << 30);   /* z 판 묶음마다 등치면 (묶음마다 자기 삼각형 칸 · 여러 스레드) */
    for (int c = 0; c < FLU_ICH; c++) while (ISO_N[c] >= ISO_C[c] && ISO_C[c] < FLU_TRI) {   /* 칸이 모자란 묶음은 늘려 다시 (처음 몇 번만) */
        ISO_C[c] = ISO_C[c] ? ISO_C[c] * 2 : 4096; if (ISO_C[c] > FLU_TRI) ISO_C[c] = FLU_TRI; ISO_B[c] = jb_realloc(ISO_B[c], sizeof(double) * 9 * ISO_C[c]); flIso(&I, c, c + 1);
    }
    int nt = 0; for (int c = 0; c < FLU_ICH; c++) { ISO_O[c] = nt; if (nt + ISO_N[c] > FLU_TRI) ISO_N[c] = FLU_TRI - nt; nt += ISO_N[c]; }
    fluCap(F, nt);
    pforT(FLU_ICH, flIsoCopy, &I, F->n > 1500 ? 1 : 1 << 30);   /* 오브젝트 자리 기준으로 모델에 (묶음마다 자기 자리 · 여러 스레드) */
    md->nv = nt * 3; pt->ntri = nt; md->rad = 0; md->bbV = NULL; if (pt->fm && nt) memset(pt->fm, 0, sizeof(float) * 3 * nt);
    if (!ENVON("JDH_FLUFLAT")) { FluNr R = {F, F->fld, N, lo, cs, 0}; pforT(nt, flNormals, &R, nt > 4000 ? 512 : 1 << 30); }
    else for (int t = 0; t < nt; t++) { const double (*v)[3] = (const double (*)[3])(md->v + (long)t * 3); double e1[3] = {v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2]}, e2[3] = {v[2][0] - v[0][0], v[2][1] - v[0][1], v[2][2] - v[0][2]}, m[3]; cross3(e1, e2, m); double l = sqrt(dot3g(m, m)); if (l < 1e-12) l = 1; for (int q = 0; q < 9; q++) pt->nrm[t][q] = (float)(m[q % 3] / l); }
}

