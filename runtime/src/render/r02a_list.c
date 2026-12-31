/* render/r02a_list.c — 3D 삼각형 모으기 · 투영
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
static double SHMS;
static int SHN; /* (측정) 셰이더를 만든 시간 · 수 — JDH_FRAMELOG 의 끊김 줄 */

/* ymax = 원래 삼각형의 가장 높은 y (세계) · lay = 바닥 층 (아래 render3d) */
typedef struct {
    SDL_Vertex v[3];
    float depth;
    SDL_Texture *t;
    float ymax;
    int lay, seq;
    float cz[3];
    unsigned char fr, gd, fg[3][4];
    signed char df;
    unsigned char rt, a0, bc[3], bl, hv;
    float sg;
    float vn[3][3];
    float ior;
    unsigned short ro;
    unsigned char rl, em;
} Tri3;

/* fr = GL 에서 차례가 상관없음 (1 = 불투명 · 2 = 잘라내는 텍스쳐 (투명 / 불투명뿐 · 내장 잎)) → 텍스쳐끼리 모아
     * 한 번에 */
/* cz = 꼭짓점의 카메라 깊이 (GLManager 의 깊이 버퍼 · 원근 보정) */ /* seq = 넣은 차례 (깊이가 같으면 먼저 넣은 것부터 — 안개 덧칠이 제 면 바로 뒤에) */

/* 누르기 (can.obj.id.isMouseTouched · 버튼): 그린 앞면 삼각형 (화면 픽셀) 과 그 면 · 모델 */
/* lay = 그리는 층 (바닥은 그 위의 것보다 먼저 그리므로 누르기도 위의 것이 이김) */
typedef struct {
    struct Obj *face, *model;
    float x[3], y[3], depth, ymax;
    int lay;
} Hit3;

static Hit3 *H3;
static int nH3, capH3;
static int rhoPick(double px, double py, const Hit3 *best, Hit3 *out);
static int nRHO;

/* 죽은 오브젝트를 놓기 전에: 지난 프레임의 링크 · 3D 누르기 기록이 그것을 가리키지 않게 */
void rd_drop_hits(void) {
    nLH = 0;
    nH3 = 0;
    nRHO = 0;
}

struct Obj *rd_pick3d(double ux, double uy, struct Obj **model) { /* 화면 단위 (가운데 0 · 위 +) → 가장 앞의 면 */
    int w, h;
    pixSize(&w, &h);
    double u = unitPx(), px = w / 2.0 + ux * u, py = h / 2.0 - uy * u;
    Hit3 *best = NULL;
    for (int i = 0; i < nH3; i++) {
        Hit3 *t = &H3[i];
        double d1 = (px - t->x[1]) * (t->y[0] - t->y[1]) - (t->x[0] - t->x[1]) * (py - t->y[1]),
               d2 = (px - t->x[2]) * (t->y[1] - t->y[2]) - (t->x[1] - t->x[2]) * (py - t->y[2]),
               d3 = (px - t->x[0]) * (t->y[2] - t->y[0]) - (t->x[2] - t->x[0]) * (py - t->y[0]);
        int neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
        if (neg && pos) continue;
        if (!best || t->lay > best->lay || (t->lay == best->lay && t->depth < best->depth)) best = t;
    }
    static Hit3 rb_;
    if (rhoPick(px, py, best, &rb_)) best = &rb_; /* 붙박이 모델은 누를 때만 삼각형을 셈 */
    if (model) *model = best ? best->model : NULL;
    return best ? best->face : NULL;
}

/* R3_BK = 인스턴스 묶음 · 낱 모델 · 풀 · 지형 (JDH_R3_STATS) */
static Tri3 *T3B;
static int nT3B, capT3B;
static long R3_BAT, R3_INST, R3_BK[4];
/* GL 그리기 묶음 수 (JDH_R3_STATS) */
static signed char
    T3_DF; /* LOD 디더 전환: + q = 이 삼각형은 화소의 q/16 만 (가까운 단계) · − q = 나머지 (먼 단계) · 0 = 다 — GL 에서만 */

static Tri3 *triPush(void) {
    if (nT3B == capT3B) {
        capT3B = capT3B ? capT3B * 2 : 1024;
        T3B = jb_realloc(T3B, sizeof(Tri3) * capT3B);
    }
    T3B[nT3B].seq = nT3B;
    T3B[nT3B].df = T3_DF;
    memset(T3B[nT3B].fg, 0, sizeof T3B[nT3B].fg);
    return &T3B[nT3B++];
}

static __attribute__((unused)) int triCmp(const void *a, const void *b) {
    const Tri3 *A = a, *B = b;
    if (A->lay != B->lay) return A->lay - B->lay;
    float x = A->depth, y = B->depth;
    if (x != y) return x < y ? 1 : -1;
    return A->seq - B->seq;
}

static int *T3O; /* 정렬한 차례 (triSort) — 88 바이트 구조체를 두 번 옮기지 않고 번호만 */

/* 텍스쳐 → 차례 번호 (프레임마다 새로) */
enum { TXH = 8192 };

static unsigned long long TXK[TXH];
static int TXV[TXH], nTX;

static void triKey(void *cx, int a, int b) { /* 기본 그리기의 정렬 키 (여러 코어로 · 아래 고리와 같은 식) */
    unsigned long long *K = ((void **)cx)[0];
    int *I = ((void **)cx)[1];
    for (int i = a; i < b; i++) {
        unsigned u;
        float f = T3B[i].depth;
        memcpy(&u, &f, 4);
        u = (u & 0x80000000u) ? ~u : (u | 0x80000000u);
        K[i] = ((unsigned long long)(unsigned)(T3B[i].lay + 0x40000000) << 32) | (unsigned)~u;
        I[i] = i;
    }
}

/* 기수 정렬 (11 비트씩) 을 조각으로 나눠 여러 코어로 */
enum { RX_P = 8 };

typedef struct {
    int n, np, sh;
    unsigned long long *K, *K2, o[RX_P], a[RX_P];
    int *I, *I2, c[RX_P][2048];
} RxCx;

static int rxAt(const RxCx *X, int p) { return (int)((long long)X->n * p / X->np); }

static void rxBits(void *cx, int p0, int p1) {
    RxCx *X = cx;
    for (int p = p0; p < p1; p++) {
        unsigned long long o = 0, a = ~0ull;
        for (int i = rxAt(X, p), e = rxAt(X, p + 1); i < e; i++) {
            o |= X->K[i];
            a &= X->K[i];
        }
        X->o[p] = o;
        X->a[p] = a;
    }
}

static void rxCount(void *cx, int p0, int p1) {
    RxCx *X = cx;
    for (int p = p0; p < p1; p++) {
        int *c = X->c[p], sh = X->sh;
        memset(c, 0, sizeof X->c[p]);
        for (int i = rxAt(X, p), e = rxAt(X, p + 1); i < e; i++) c[X->K[i] >> sh & 2047]++;
    }
}

static void rxMove(void *cx, int p0, int p1) {
    RxCx *X = cx;
    for (int p = p0; p < p1; p++) {
        int *c = X->c[p], sh = X->sh;
        for (int i = rxAt(X, p), e = rxAt(X, p + 1); i < e; i++) {
            int d = c[X->K[i] >> sh & 2047]++;
            X->K2[d] = X->K[i];
            X->I2[d] = X->I[i];
        }
    }
}

static void triSort(void) {
    if (GLON) {
        memset(TXK, 0, sizeof TXK);
        nTX = 0;
    }
    static unsigned long long *K, *K2;
    static int *I, *I2, capK;
    int n = nT3B;
    if (n > capK) {
        capK = n + 1024;
        K = jb_realloc(K, 8 * capK);
        K2 = jb_realloc(K2, 8 * capK);
        I = jb_realloc(I, sizeof(int) * capK);
        I2 = jb_realloc(I2, sizeof(int) * capK);
    }
    T3O = I;
    if (n < 2) {
        if (n == 1) I[0] = 0;
        return;
    }
    if (!GLON) {
        void *cx[2] = {K, I};
        jb_pfor(n, triKey, cx, 4000);
    }
    /* 키 = 층 (위 32 비트) · 깊이를 거꾸로 (아래 32 비트) — 같으면 기수 정렬이 안정적이라 넣은 차례 그대로 */
    else
        for (int i = 0; i < n; i++) {
            unsigned u;
            float f = T3B[i].depth;
            memcpy(&u, &f, 4);
            u = (u & 0x80000000u) ? ~u : (u | 0x80000000u);
            K[i] = ((unsigned long long)(unsigned)(T3B[i].lay + 0x40000000) << 32) | (unsigned)~u;
            I[i] = i;
            /* GL (깊이 버퍼): 차례가 상관없는 불투명 삼각형은 층 안에서 먼저 · 텍스쳐끼리 모음 (그리기 호출 수 = 텍스쳐
         * 수) · 반투명은 그 뒤에 먼 것부터 */
            if (GLON) {
                const Tri3 *T = &T3B[i];
                unsigned lo32 = 0x80000000u | (~u >> 1);
                if (T->fr && nTX < TXH / 2 && T->v[0].color.a == 255 && T->v[1].color.a == 255 &&
                    T->v[2].color.a == 255 && T->lay != 0x30000000) {
                    unsigned long long key = ((unsigned long long)(uintptr_t)T->t << 16) |
                                             ((unsigned long long)(unsigned char)T->df << 2) | T->fr;
                    unsigned hh = (unsigned)(((key >> 4) ^ (key >> 20)) * 2654435761u) & (TXH - 1);
                    while (TXK[hh] && TXK[hh] != key) hh = (hh + 1) & (TXH - 1);
                    if (!TXK[hh]) {
                        TXK[hh] = key;
                        TXV[hh] = nTX++;
                    }
                    lo32 = (unsigned)TXV[hh] & 0x7fffffffu;
                }
                K[i] = (K[i] & 0xffffffff00000000ull) | lo32;
            }
        }
    int np = n > 12000 ? jb_max_core() : 1; /* 조각 수 (조각마다 세고 · 조각 차례대로 자리를 나눠 받아 안정 정렬 그대로) */
    if (np > RX_P) np = RX_P;
    static RxCx X;
    X.n = n;
    X.np = np;
    X.K = K;
    /* 모든 키에서 같은 자리는 건너뜀 */
    jb_pfor(np, rxBits, &X, np > 1 ? 1 : 2);
    unsigned long long o = 0, a = ~0ull;
    for (int p = 0; p < np; p++) {
        o |= X.o[p];
        a &= X.a[p];
    }
    for (int sh = 0; sh < 64; sh += 11) {
        if (!((o ^ a) >> sh & 2047)) continue;
        X.K = K;
        X.I = I;
        X.K2 = K2;
        X.I2 = I2;
        X.sh = sh;
        jb_pfor(np, rxCount, &X, np > 1 ? 1 : 2);
        for (int b = 0, t = 0; b < 2048; b++)
            for (int p = 0; p < np; p++) {
                int v = X.c[p][b];
                X.c[p][b] = t;
                t += v;
            }
        jb_pfor(np, rxMove, &X, np > 1 ? 1 : 2);
        unsigned long long *tk = K;
        K = K2;
        K2 = tk;
        int *ti = I;
        I = I2;
        I2 = ti;
    }
    T3O = I;
}

static float T3_YMAX;
static int T3_GROUND; /* 지금 넣는 삼각형의 ymax · 바닥이면 -1 이 아닌 바닥 번호 */
static double C3R[3], C3U[3], C3F[3], C3E[3], C3f, C3W, C3H;
/* 원점 이동 (오픈월드): 카메라가 기준점에서 4096 넘게 멀어지면 GPU 로 보내는 세계 좌표 (float) 의 기준을 카메라 근처
 *   (2048 칸에 맞춤 · x · z 만) 로 옮김
 *   코드의 좌표 (double) 는 그대로 · 원점 둘레 장면은 늘 0 이라 예전과 같음 · 바뀌면 WO_GEN++ → 지형 · 풀 · 붙박이
 *     버퍼를 다시 만듦
 *   JDH_NOORIGIN=1 = 끔 · JDH_WORIGIN=1 = 처음부터 (300, -500) 으로 옮겨 시작 · 1024 마다 옮김 (시험용) */
static double WO[3];
static unsigned WO_GEN;
#define WOF(v, a) ((float)((v) - WO[a]))

static void woFrame(void) {
    static int md = -1;
    if (md < 0) md = getenv("JDH_NOORIGIN") ? 0 : getenv("JDH_WORIGIN") ? 2 : 1;
    if (!md) return;
    double ex = CAM3.eye[0], ez = CAM3.eye[2], lim = md == 2 ? 1024 : 4096;
    if (md == 2 && !WO_GEN) {
        WO[0] = 300;
        WO[2] = -500;
        WO_GEN++;
        return;
    } /* 시험: 처음부터 어긋난 원점 */
    if (fabs(ex - WO[0]) > lim || fabs(ez - WO[2]) > lim) {
        WO[0] = floor(ex / 2048 + 0.5) * 2048;
        WO[2] = floor(ez / 2048 + 0.5) * 2048;
        WO_GEN++;
        if (getenv("JDH_WORLDDBG")) fprintf(stderr, "[origin] %.0f %.0f\n", WO[0], WO[2]);
    }
}

/* 평평한 거울 금속: 거울 건너편 카메라로 장면을 한 번 더 그려 (MIRP) 거울 화소에 그대로 붙임
 *   MPW = 거울 평면 (세계 · n·X = d · n 은 카메라 쪽) · MPC = 같은 평면 (거울 카메라 공간 · 그 뒤쪽을 자름) · MIRO =
 *     거울 오브젝트 · MRC = 기본 그리기의 거울 그림 */
static int MBBon;
static double MBB[4], MBBe; /* 거울 그림에서 거울이 차지하는 화면 칸 */
/* MIRS = 거울과 같은 평면의 금속 (같이 진짜 거울로) */
static int MIRP, MIRON;
static unsigned MRTEX;
static double MPW[4], MPC[4];
static const void *MIRO;
static const void *MIRS[256];
static int nMIRS;

static int mirIn(const void *o) {
    if (o == MIRO) return 1;
    for (int i = 0; i < nMIRS; i++)
        if (MIRS[i] == o) return 1;
    return 0;
}

static uint32_t *MRC;
static int MRW, MRH, MRCcap;

static inline double dot3(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static inline void cross3(const double *a, const double *b, double *o) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

static inline void norm3(double *a) {
    double L = sqrt(dot3(a, a));
    if (L > 1e-12) {
        a[0] /= L;
        a[1] /= L;
        a[2] /= L;
    }
}

/* 카메라 공간 꼭짓점 + UV · l = 꼭짓점의 빛 (0.9.8 부드러운 음영 · T3_SM 일 때만) */
typedef struct {
    double c[3];
    double u, v;
    float l[3];
    float g[4];
    float fo;
    float wn[3];
} CV; /* g = 먼 풀 색 (RGB 0 ~ 255) + 몫 (0 ~ 1) · T3_GRS 일 때만 읽음 */

/* 부드러운 음영: 색 = 바탕색 × 꼭짓점 빛 + 발광 */
static int T3_SM;
static float T3_GLA[3];
static unsigned char T3_EM; /* 색에서 스스로 내는 빛의 몫 (0 ~ 255 · 간접광이 바꾸지 않음) */
static int T3_FR; /* T3_FR = 넣는 삼각형의 fr (지형 1 · 내장 terra/ 텍스쳐 2) */
#define NEAR3 0.05
/* oje.setExRender: 눈에서 EXR 넘게 떨어진 곳부터 배경색 안개가 점점 짙어짐 (3 × EXR 에서 가장 짙음 · 80%) · 텍스쳐는
 * 거리에 따라 흐린 단계 (imgTexLod) · 덜 잘게 나눔 */
/* 지금 넣는 면의 텍스쳐 그림 (흐린 단계를 고를 때) */
static Img *T3_IMG;
static double T3_ND, T3_PX;
/* T3_PX = 지금 모델의 화면 반지름 (화소 · 0 = 모름) */ /* T3_ND = 지금 모델의 가장 가까운 거리 (흐림 단계는 모델마다 하나 · 삼각형마다 바꾸면 이음매가 자글자글함) */
static int EXF[3]; /* 안개 색 = 배경색 */

/* d ~ 2d: 점점 흐려짐 · 2d 밖 = 배경색 (안 보임) */
static double exFog(double dist) {
    double d = OJE_EXR;
    if (d <= 0 || dist <= d) return 0;
    double f = (dist - d) / d;
    return f > 1 ? 1 : f;
}

static int T3_GASV;
static int T3_GC[6]; /* SteamFunk 층을 넣는 동안: 꼭짓점마다 투명도 · 색 (CV 의 u · v) */
/* 유체 투명도 (Fluwery fl.setClarity): 물속을 지난 길이 L 만큼 물색으로 — 흐림 = 1 − e^(−흡수 · L) · 카메라가
 * 물속이면 물색 안개 */
static double WAT[8][9];
static const Model3 *WMD[8];
static int nWAT, WUND = -1, T3_WS, WTJ = -1;
/* 이번 프레임에 불꽃이 잠깐 더한 optix 빛 수 (동굴 어둠은 진짜 빛만) */
static void sparkEmit(void);
static void wkEmit3(void);
static void ptcEmit3(void);
static void fogEmit3(void);
static void ptcDraw2(void);
static void vlineEmit3(void);
static void vlineDraw2(void);
static int SPK_NL, SPK_I0;
static int T3_DMAX; /* 바다 · 호수: 큰 삼각형을 가장 먼 꼭짓점 깊이로 정렬 (물보라 등 반투명이 물에 덮이지 않게) */
static int T3_VN; /* 넣는 꼭짓점에 세계 법선 (CV.wn) 이 있음 → 사실적 투명 · 금속 반사가 면마다가 아니라 부드럽게 */

/* 꼭짓점 법선 (카메라 공간 · 눈 쪽) — 없으면 면 법선 */
static void rtVN(const Tri3 *T, int q, const float *P, float fx, float fy, float *nx, float *ny) {
    if (!T->hv) {
        *nx = fx;
        *ny = fy;
        return;
    }
    const float *w = T->vn[q];
    float x = (float)(w[0] * C3R[0] + w[1] * C3R[1] + w[2] * C3R[2]),
          y = (float)(w[0] * C3U[0] + w[1] * C3U[1] + w[2] * C3U[2]),
          z = (float)(w[0] * C3F[0] + w[1] * C3F[1] + w[2] * C3F[2]), l = sqrtf(x * x + y * y + z * z);
    if (l < 1e-9f) {
        *nx = fx;
        *ny = fy;
        return;
    }
    x /= l;
    y /= l;
    z /= l;
    if (x * P[0] + y * P[1] + z * P[2] > 0) {
        x = -x;
        y = -y;
    }
    *nx = x;
    *ny = y;
}

/* T3_RO = 이 프레임 투명체 번호 (겹친 유리 두 겹) · RT_LAYER 0 앞 / 1 뒤 */
static int T3_RTR, T3_RTB, T3_A0, T3_BL, T3_RO, RT_LAYERS, RT_LAYER, RO_N;
static float T3_SG, T3_IOR = 1.4f;
static unsigned char T3_BC[3]; /* T3_BL = 더해 섞기 (opx.setObjBlend · 불꽃) */
/* opx.setRealTransp: 이 물체 삼각형 = 사실적 투명 (1 앞면 · 2 뒷면) · SG = 흡수 계수 (1/거리) */
static void rtReflU(float *o);
static int rtLightsU(float *o);

/* tra.setQuality(0 ~ 3) — 바다 · 호수의 물빛: 1 산란 (물속을 지난 길이만큼 붉은빛부터 흡수 · 물색 (푸른빛) 이 산란) ·
 *   2 수면의 빛 그물 + 바닥의 빛 무늬 · 3 물속 짙고 옅은 얼룩
   1 은 모든 그리기 · 2 · 3 은 GPU 그리기 (화소마다) */
static int wqSea(const Model3 *md) { return md && md->name && (!strcmp(md->name, "sea") || !strcmp(md->name, "lake")); }

#define WQ_ON(k) (TRA_QLT > 0 && wqSea(WMD[k]))
/* 물마다 그물 무늬 (tra.setWaterPattern): 세기 · 흐른 때 · 어긋남 x z (원점이 옮겨져도 무늬는 그 자리) · 배율 */
static double WQK[8][5];

static void wqVals(float *q) {
    extern double sea_clock(void);
    extern int sea_pattern(const Model3 *md, double *k);
    for (int k = 0; k < nWAT && k < 8; k++) {
        double a[3] = {1, 0, 2};
        sea_pattern(WMD[k], a);
        double sc = 2 / a[2];
        WQK[k][0] = a[0];
        WQK[k][1] = fmod(a[1], 4096);
        WQK[k][2] = fmod(WO[0] * sc, 2048);
        WQK[k][3] = fmod(WO[2] * sc, 2048);
        WQK[k][4] = sc;
    }
    q[0] = (float)TRA_QLT;
    q[1] = (float)fmod(sea_clock(), 4096);
    q[2] = (float)fmod(WO[0], 2048);
    q[3] = (float)fmod(WO[2], 2048);
}

static void wqWakes(float *f) {
    extern int sea_wakes(double(*w)[4], int max);
    double w[24][4];
    int n = TRA_QLT >= 2 ? sea_wakes(w, 24) : 0;
    memset(f, 0, sizeof(float) * 96);
    for (int i = 0; i < n; i++) {
        f[i * 4] = (float)(w[i][0] - WO[0]);
        f[i * 4 + 1] = (float)(w[i][1] - WO[2]);
        f[i * 4 + 2] = (float)w[i][2];
        f[i * 4 + 3] = (float)w[i][3];
    }
}

/* 길이 × 흡수 x 를 지난 뒤 남는 빛 (색마다) — 셰이더 wqT 와 같은 식 */
static void wqT(const double *wc, double x, double *T) {
    double m = fmax(wc[0], fmax(wc[1], wc[2])) / 255;
    for (int q = 0; q < 3; q++) {
        double r = fmax(0, 1 - wc[q] / 255 / fmax(m, 0.02));
        T[q] = exp(-x * (0.5 + 1.7 * r * sqrt(r)));
    }
}

static double WTD; /* 그 점의 물 깊이 × 흡수 */

/* 얕은 바닥에서 되비친 빛이 물속에서 다시 흩어짐 (셰이더 wqS) */
static void wqS(double *wc) {
    double T[3];
    wqT(wc, 1, T);
    double M = fmax(T[0], fmax(T[1], T[2])), k = 0.8 * exp(-0.55 * WTD);
    for (int q = 0; q < 3; q++) wc[q] += (T[q] * 0.84 * 255 / M - wc[q]) * k;
}

static double watFog(const double *c, double dist) { /* 카메라 공간 점 c → 물 흐림 (0 ~ 1) · WTC = 그 물의 색 */
    double P[3];
    for (int q = 0; q < 3; q++) P[q] = C3E[q] + c[0] * C3R[q] + c[1] * C3U[q] + c[2] * C3F[q];
    int j = WUND;
    double L = 0;
    if (j < 0) {
        for (int k = 0; k < nWAT && j < 0; k++)
            if (P[0] >= WAT[k][0] && P[0] <= WAT[k][1] && P[2] >= WAT[k][2] && P[2] <= WAT[k][3] && P[1] < WAT[k][4])
                j = k;
        if (j < 0) return 0;
        double lv = WAT[j][4], dy = C3E[1] - P[1];
        L = dy > 1e-9 ? dist * (lv - P[1]) / dy : dist;
    } else { /* 물속에서: 물 밖은 수직에서 48.6° 안 (스넬의 창) 으로만 보임 — 그보다 비스듬하면 수면이 거울 (전반사) = 물만 */
        double lv = WAT[j][4], dy = P[1] - C3E[1];
        L = P[1] < lv || dy <= 0.661 * dist ? dist : dist * (lv - C3E[1]) / dy;
    }
    if (L > dist) L = dist;
    if (L <= 0) return 0;
    WTJ = j;
    WTD = WAT[j][5] * fmax(0, WAT[j][4] - P[1]);
    return 1 - exp(-WAT[j][5] * L);
}

static int T3_GRS; /* 지형: 꼭짓점의 g (먼 풀) 를 씀 */

static void projPush(const CV *a, const CV *b, const CV *c, SDL_Color col, SDL_Texture *t, const double *uvm) {
    const CV *s[3] = {a, b, c};
    double fg[3] = {0, 0, 0}, gc[3][3] = {{0}}, wm[3][3];
    int fog = 0, wqm = 0;
    if (OJE_EXR > 0 || nWAT || T3_GRS) {
        for (int i = 0; i < 3; i++) { /* 공기 안개 f (배경색) + 물 흐림 w (물색) → 합친 흐림 a · 섞을 색 gc */
            double d = sqrt(dot3(s[i]->c, s[i]->c)), f = OJE_EXR > 0 ? exFog(d) : 0,
                   w = nWAT && !GLON ? (WTJ = -1, watFog(s[i]->c, d)) : 0, wc3[3] = {0, 0, 0};
            if (w > 0) {
                for (int q = 0; q < 3; q++) wc3[q] = WAT[WTJ][6 + q];
            }
            wm[i][0] = wm[i][1] = wm[i][2] = 1;
            if (w > 0 && WQ_ON(WTJ)) { /* 산란: 색마다 다른 흐림 = 가장 덜 흐린 색의 흐림 + 나머지는 물체 색을 어둡게 */
                double T[3];
                wqT(wc3, -log(fmax(1e-9, 1 - w)), T);
                double M = fmax(T[0], fmax(T[1], T[2])), W1 = fmax(1e-6, 1 - M);
                wqm = 1;
                wqS(wc3);
                w = 1 - M;
                for (int q = 0; q < 3; q++) {
                    wm[i][q] = T[q] / M;
                    wc3[q] = fmin(255, wc3[q] * (1 - T[q]) / W1);
                }
            }
            double A = 1 - (1 - w) * (1 - f);
            fg[i] = A;
            if (A > 0) fog = 1;
            /* 가까운 쪽이 나중에 덮음: 물속이면 물이 · 물 밖이면 공기가 */
            for (int q = 0; q < 3; q++)
                gc[i][q] = A > 1e-6 ? (WUND >= 0 ? (w > 0 ? wc3[q] * w : 0) + EXF[q] * f * (1 - w)
                                                 : (w > 0 ? wc3[q] * w * (1 - f) : 0) + EXF[q] * f) /
                                          A
                                    : EXF[q];
            /* 먼 풀밭: 땅 바로 위라 안개 · 물보다 먼저 — 섞을 색 = 풀색 (꼭짓점 빛) 을 안개 아래에 */
            if (T3_GRS && s[i]->g[3] > 0.002f) {
                double g = s[i]->g[3], B = 1 - (1 - g) * (1 - A), G3[3];
                for (int q = 0; q < 3; q++) G3[q] = fmin(255, s[i]->g[q] * (T3_SM ? s[i]->l[q] : 1));
                for (int q = 0; q < 3; q++) gc[i][q] = (G3[q] * g * (1 - A) + (A > 1e-6 ? gc[i][q] * A : 0)) / B;
                fg[i] = A = B;
                fog = 1;
            }
        }
        /* 섞을 색이 꼭짓점마다 따로 보간되므로, 흐림이 적은 꼭짓점의 색은 삼각형의 흐린 색 쪽으로 (풀밭 가장자리에
         * 밝은 테두리가 생기지 않게) */
        if (fog) {
            double sf = fg[0] + fg[1] + fg[2], fm = fmax(fg[0], fmax(fg[1], fg[2])), M[3] = {0, 0, 0};
            if (sf > 1e-6 && fm > 1e-6) {
                for (int q = 0; q < 3; q++) M[q] = (gc[0][q] * fg[0] + gc[1][q] * fg[1] + gc[2][q] * fg[2]) / sf;
                for (int i = 0; i < 3; i++) {
                    double k = 1 - fg[i] / fm;
                    for (int q = 0; q < 3; q++) gc[i][q] += (M[q] - gc[i][q]) * k;
                }
            }
        }
        /* 흐린 단계: 모델의 가장 가까운 거리 / EXR 이 2 배가 될 때마다 한 단계 · GL 의 잘라내는 잎 텍스쳐는 그대로
         * (흐리면 반투명 테두리가 얼룩덜룩) */
        if (t && T3_IMG && OJE_EXR > 0 && !GLON) {
            if (T3_ND > OJE_EXR) {
                int L = 1 + (int)floor(log2(T3_ND / OJE_EXR));
                t = imgTexLod(T3_IMG, L);
            }
        }
    }
    /* 기본 그리기 밉맵: 화면에서 작은 모델 (반지름 화소) 은 줄인 텍스쳐 (GL 은 밉맵이 자동) */
    if (t && T3_IMG && !GLON && T3_PX > 0 && !(OJE_EXR > 0 && T3_ND > OJE_EXR)) {
        /* (더 세게: 바위 · 먼 모델 반짝임) */
        int L = T3_PX < 45 ? 3 : T3_PX < 100 ? 2 : T3_PX < 200 ? 1 : 0;
        if (L) t = imgTexLod(T3_IMG, L);
    }
    Tri3 *T = triPush();
    T->ro = (unsigned short)T3_RO;
    T->rl = 0;
    T->bl = (unsigned char)T3_BL;
    T->em = T3_EM;
    T->hv = (unsigned char)(T3_VN != 0);
    if (T3_VN) {
        const CV *sv[3] = {a, b, c};
        for (int q = 0; q < 3; q++) memcpy(T->vn[q], sv[q]->wn, sizeof T->vn[q]);
    }
    T->rt = (unsigned char)(T3_RTR ? (T3_RTB ? 2 : 1) : 0);
    T->sg = T3_SG;
    T->ior = T3_IOR;
    T->a0 = (unsigned char)T3_A0;
    memcpy(T->bc, T3_BC, 3);
    T->t = t;
    T->ymax = T3_YMAX;
    T->lay = T3_GROUND;
    T->depth = T3_DMAX ? (float)fmax(a->c[2], fmax(b->c[2], c->c[2])) : (float)((a->c[2] + b->c[2] + c->c[2]) / 3);
    T->fr = (unsigned char)(t ? T3_FR : 1);
    for (int i = 0; i < 3; i++) {
        T->v[i].position.x = (float)(C3W / 2 + C3f * s[i]->c[0] / s[i]->c[2]);
        T->v[i].position.y = (float)(C3H / 2 - C3f * s[i]->c[1] / s[i]->c[2]);
        SDL_Color cb = col;
        if (T3_SM) {
            cb.r = (Uint8)fminf(255, col.r * s[i]->l[0] + T3_GLA[0]);
            cb.g = (Uint8)fminf(255, col.g * s[i]->l[1] + T3_GLA[1]);
            cb.b = (Uint8)fminf(255, col.b * s[i]->l[2] + T3_GLA[2]);
        }
        if (wqm) {
            cb.r = (Uint8)(cb.r * wm[i][0] + 0.5);
            cb.g = (Uint8)(cb.g * wm[i][1] + 0.5);
            cb.b = (Uint8)(cb.b * wm[i][2] + 0.5);
        }
        SDL_Color cc = cb;
        /* 색만 있으면 안개색으로 섞음 · 텍스쳐면 어둡게 한 뒤 안개색 삼각형을 덧칠 (SDL 의 곱하기만으로는 밝은 안개를
         * 못 냄) */
        if (fog) {
            double f = fg[i];
            if (!t && !GLON) {
                cc.r = (Uint8)(cb.r * (1 - f) + gc[i][0] * f + 0.5);
                cc.g = (Uint8)(cb.g * (1 - f) + gc[i][1] * f + 0.5);
                cc.b = (Uint8)(cb.b * (1 - f) + gc[i][2] * f + 0.5);
            }
            /* GL: 셰이더가 픽셀마다 안개색으로 섞음 (덧칠 삼각형 없음 · 잎 모양 그대로) */
            else if (GLON) {
                for (int q = 0; q < 3; q++) T->fg[i][q] = (unsigned char)(gc[i][q] + 0.5);
                T->fg[i][3] = (unsigned char)(f * 255 + 0.5);
            } else {
                cc.r = (Uint8)(cb.r * (1 - f) + 0.5);
                cc.g = (Uint8)(cb.g * (1 - f) + 0.5);
                cc.b = (Uint8)(cb.b * (1 - f) + 0.5);
            }
        }
        if (T3_GASV) { /* SteamFunk 층: u = 투명도 (0 ~ 1) · v = 뜨거움 (0 ~ 1) — 기본색 ↔ 뜨거운 색 */
            double h = fmax(0, fmin(1, s[i]->v)), a = fmax(0, fmin(1, s[i]->u));
            cc.r = (Uint8)(T3_GC[0] + (T3_GC[3] - T3_GC[0]) * h);
            cc.g = (Uint8)(T3_GC[1] + (T3_GC[4] - T3_GC[1]) * h);
            cc.b = (Uint8)(T3_GC[2] + (T3_GC[5] - T3_GC[2]) * h);
            if (fog) {
                double f = fg[i];
                cc.r = (Uint8)(cc.r * (1 - f) + gc[i][0] * f);
                cc.g = (Uint8)(cc.g * (1 - f) + gc[i][1] * f);
                cc.b = (Uint8)(cc.b * (1 - f) + gc[i][2] * f);
            }
            cc.a = (Uint8)(a * col.a + 0.5);
        }
        if (T3_WS) { /* 수면: 비스듬히 볼수록 진하게 (프레넬) · 바로 내려다보면 물속이 비침 */
            double e1[3], e2[3], nn[3];
            for (int q = 0; q < 3; q++) {
                e1[q] = b->c[q] - a->c[q];
                e2[q] = c->c[q] - a->c[q];
            }
            cross3(e1, e2, nn);
            double ln = sqrt(dot3(nn, nn)) * sqrt(dot3(s[i]->c, s[i]->c)),
                   ct = ln > 1e-12 ? fabs(dot3(nn, s[i]->c)) / ln : 1, k = 1 - ct, fr = 0.18 + 0.72 * k * k * k;
            if (T3_SM && s[i]->fo > 0) fr = fr + (1 - fr) * fmin(1, s[i]->fo * 0.5); /* 거품은 안 비침 */
            cc.a = (Uint8)(col.a * fr + 0.5);
        }
        T->v[i].color = cc;
        double u = s[i]->u, v = s[i]->v;
        if (uvm) {
            if (uvm[4]) u = 1 - u;
            if (uvm[5]) v = 1 - v;
            u = (uvm[0] + u * uvm[2]) / uvm[6];
            v = (uvm[1] + v * uvm[3]) / uvm[7];
        }
        T->v[i].tex_coord.x = (float)u;
        T->v[i].tex_coord.y = (float)v;
        T->cz[i] = (float)s[i]->c[2];
    }
    if (fog && t && !GLON && !T->rt) {
        Tri3 base = *T, *O = triPush();
        int sq = O->seq;
        *O = base;
        O->seq = sq;
        O->t = NULL;
        O->fr = 0;
        /* T 는 triPush 가 늘리면 옛 자리 — base 를 씀 */
        for (int i = 0; i < 3; i++) {
            O->v[i].color.r = (Uint8)(gc[i][0] + 0.5);
            O->v[i].color.g = (Uint8)(gc[i][1] + 0.5);
            O->v[i].color.b = (Uint8)(gc[i][2] + 0.5);
            O->v[i].color.a = (Uint8)(fg[i] * base.v[i].color.a + 0.5);
        }
    }
}
