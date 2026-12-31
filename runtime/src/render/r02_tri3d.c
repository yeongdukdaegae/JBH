/* render/r02_tri3d.c — 3D 삼각형 (Tri3) 모으기 · 정렬 · 잘라내기 · 부드러운 몸 메쉬 · optix 빛 계산 · 그림자 광선
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
static double SHMS; static int SHN;   /* (측정) 셰이더를 만든 시간 · 수 — JDH_FRAMELOG 의 끊김 줄 */
typedef struct { SDL_Vertex v[3]; float depth; SDL_Texture *t; float ymax; int lay, seq; float cz[3]; unsigned char fr, gd, fg[3][4]; signed char df; unsigned char rt, a0, bc[3], bl, hv; float sg; float vn[3][3]; float ior; unsigned short ro; unsigned char rl; } Tri3;   /* fr = GL 에서 차례가 상관없음 (1 = 불투명 · 2 = 잘라내는 텍스쳐 (투명 / 불투명뿐 · 내장 잎)) → 텍스쳐끼리 모아 한 번에 */   /* cz = 꼭짓점의 카메라 깊이 (GLManager 의 깊이 버퍼 · 원근 보정) */   /* seq = 넣은 차례 (깊이가 같으면 먼저 넣은 것부터 — 안개 덧칠이 제 면 바로 뒤에) */   /* ymax = 원래 삼각형의 가장 높은 y (세계) · lay = 바닥 층 (아래 render3d) */
/* 누르기 (can.obj.id.isMouseTouched · 버튼): 그린 앞면 삼각형 (화면 픽셀) 과 그 면 · 모델 */
typedef struct { struct Obj *face, *model; float x[3], y[3], depth, ymax; int lay; } Hit3;   /* lay = 그리는 층 (바닥은 그 위의 것보다 먼저 그리므로 누르기도 위의 것이 이김) */
static Hit3 *H3; static int nH3, capH3;
static int rhoPick(double px, double py, const Hit3 *best, Hit3 *out); static int nRHO;
void rd_drop_hits(void) { nLH = 0; nH3 = 0; nRHO = 0; }   /* 죽은 오브젝트를 놓기 전에: 지난 프레임의 링크 · 3D 누르기 기록이 그것을 가리키지 않게 */
struct Obj *rd_pick3d(double ux, double uy, struct Obj **model) {   /* 화면 단위 (가운데 0 · 위 +) → 가장 앞의 면 */
    int w, h; pixSize(&w, &h); double u = unitPx(), px = w / 2.0 + ux * u, py = h / 2.0 - uy * u; Hit3 *best = NULL;
    for (int i = 0; i < nH3; i++) {
        Hit3 *t = &H3[i]; double d1 = (px - t->x[1]) * (t->y[0] - t->y[1]) - (t->x[0] - t->x[1]) * (py - t->y[1]), d2 = (px - t->x[2]) * (t->y[1] - t->y[2]) - (t->x[1] - t->x[2]) * (py - t->y[2]), d3 = (px - t->x[0]) * (t->y[2] - t->y[0]) - (t->x[2] - t->x[0]) * (py - t->y[0]);
        int neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
        if (neg && pos) continue;
        if (!best || t->lay > best->lay || (t->lay == best->lay && t->depth < best->depth)) best = t;
    }
    static Hit3 rb_; if (rhoPick(px, py, best, &rb_)) best = &rb_;   /* 붙박이 모델은 누를 때만 삼각형을 셈 */
    if (model) *model = best ? best->model : NULL;
    return best ? best->face : NULL;
}
static Tri3 *T3B; static int nT3B, capT3B; static long R3_BAT, R3_INST, R3_BK[4];   /* R3_BK = 인스턴스 묶음 · 낱 모델 · 풀 · 지형 (JDH_R3_STATS) */
static signed char T3_DF;   /* LOD 디더 전환: + q = 이 삼각형은 화소의 q/16 만 (가까운 단계) · − q = 나머지 (먼 단계) · 0 = 다 — GL 에서만 */   /* GL 그리기 묶음 수 (JDH_R3_STATS) */
static Tri3 *triPush(void) { if (nT3B == capT3B) { capT3B = capT3B ? capT3B * 2 : 1024; T3B = jb_realloc(T3B, sizeof(Tri3) * capT3B); } T3B[nT3B].seq = nT3B; T3B[nT3B].df = T3_DF; memset(T3B[nT3B].fg, 0, sizeof T3B[nT3B].fg); return &T3B[nT3B++]; }
static __attribute__((unused)) int triCmp(const void *a, const void *b) { const Tri3 *A = a, *B = b; if (A->lay != B->lay) return A->lay - B->lay; float x = A->depth, y = B->depth; if (x != y) return x < y ? 1 : -1; return A->seq - B->seq; }
static int *T3O;   /* 정렬한 차례 (triSort) — 88 바이트 구조체를 두 번 옮기지 않고 번호만 */
enum { TXH = 8192 }; static unsigned long long TXK[TXH]; static int TXV[TXH], nTX;   /* 텍스쳐 → 차례 번호 (프레임마다 새로) */
static void triKey(void *cx, int a, int b) {   /* 기본 그리기의 정렬 키 (여러 코어로 · 아래 고리와 같은 식) */
    unsigned long long *K = ((void **)cx)[0]; int *I = ((void **)cx)[1];
    for (int i = a; i < b; i++) { unsigned u; float f = T3B[i].depth; memcpy(&u, &f, 4); u = (u & 0x80000000u) ? ~u : (u | 0x80000000u); K[i] = ((unsigned long long)(unsigned)(T3B[i].lay + 0x40000000) << 32) | (unsigned)~u; I[i] = i; }
}
static void triSort(void) {
    if (GLON) { memset(TXK, 0, sizeof TXK); nTX = 0; }
    static unsigned long long *K, *K2; static int *I, *I2, *P, capK;
    int n = nT3B; if (n > capK) { capK = n + 1024; K = jb_realloc(K, 8 * capK); K2 = jb_realloc(K2, 8 * capK); I = jb_realloc(I, sizeof(int) * capK); I2 = jb_realloc(I2, sizeof(int) * capK); P = jb_realloc(P, sizeof(int) * capK); }
    T3O = I; if (n < 2) { if (n == 1) I[0] = 0; return; }
    if (n > capK) { capK = n + 1024; K = jb_realloc(K, 8 * capK); K2 = jb_realloc(K2, 8 * capK); I = jb_realloc(I, sizeof(int) * capK); I2 = jb_realloc(I2, sizeof(int) * capK); P = jb_realloc(P, sizeof(int) * capK); }
    if (!GLON) { void *cx[2] = {K, I}; jb_pfor(n, triKey, cx, 4000); }
    else for (int i = 0; i < n; i++) {   /* 키 = 층 (위 32 비트) · 깊이를 거꾸로 (아래 32 비트) — 같으면 기수 정렬이 안정적이라 넣은 차례 그대로 */
        unsigned u; float f = T3B[i].depth; memcpy(&u, &f, 4); u = (u & 0x80000000u) ? ~u : (u | 0x80000000u);
        K[i] = ((unsigned long long)(unsigned)(T3B[i].lay + 0x40000000) << 32) | (unsigned)~u; I[i] = i;
        if (GLON) {   /* GL (깊이 버퍼): 차례가 상관없는 불투명 삼각형은 층 안에서 먼저 · 텍스쳐끼리 모음 (그리기 호출 수 = 텍스쳐 수) · 반투명은 그 뒤에 먼 것부터 */
            const Tri3 *T = &T3B[i]; unsigned lo32 = 0x80000000u | (~u >> 1);
            if (T->fr && nTX < TXH / 2 && T->v[0].color.a == 255 && T->v[1].color.a == 255 && T->v[2].color.a == 255 && T->lay != 0x30000000) {
                unsigned long long key = ((unsigned long long)(uintptr_t)T->t << 16) | ((unsigned long long)(unsigned char)T->df << 2) | T->fr; unsigned hh = (unsigned)(((key >> 4) ^ (key >> 20)) * 2654435761u) & (TXH - 1);
                while (TXK[hh] && TXK[hh] != key) hh = (hh + 1) & (TXH - 1);
                if (!TXK[hh]) { TXK[hh] = key; TXV[hh] = nTX++; } lo32 = (unsigned)TXV[hh] & 0x7fffffffu;
            }
            K[i] = (K[i] & 0xffffffff00000000ull) | lo32;
        }
    }
    static int cnt[6][2048]; memset(cnt, 0, sizeof cnt);   /* 11 비트씩 여섯 번 — 세는 것은 한 번에 · 모두 같은 자리는 건너뜀 */
    for (int i = 0; i < n; i++) { unsigned long long k = K[i]; for (int q = 0; q < 6; q++) cnt[q][k >> (q * 11) & 2047]++; }
    for (int q = 0; q < 6; q++) {
        int *c = cnt[q], sh = q * 11; if (c[K[0] >> sh & 2047] == n) continue;
        for (int b = 0, t = 0; b < 2048; b++) { int v = c[b]; c[b] = t; t += v; }
        for (int i = 0; i < n; i++) { int d = c[K[i] >> sh & 2047]++; K2[d] = K[i]; I2[d] = I[i]; }
        unsigned long long *tk = K; K = K2; K2 = tk; int *ti = I; I = I2; I2 = ti;
    }
    T3O = I; (void)P;
}
static float T3_YMAX; static int T3_GROUND;   /* 지금 넣는 삼각형의 ymax · 바닥이면 -1 이 아닌 바닥 번호 */
static double C3R[3], C3U[3], C3F[3], C3E[3], C3f, C3W, C3H;
/* 원점 이동 (오픈월드): 카메라가 기준점에서 4096 넘게 멀어지면 GPU 로 보내는 세계 좌표 (float) 의 기준을 카메라 근처 (2048 칸에 맞춤 · x · z 만) 로 옮김
 *   코드의 좌표 (double) 는 그대로 · 원점 둘레 장면은 늘 0 이라 예전과 같음 · 바뀌면 WO_GEN++ → 지형 · 풀 · 붙박이 버퍼를 다시 만듦
 *   JDH_NOORIGIN=1 = 끔 · JDH_WORIGIN=1 = 처음부터 (300, -500) 으로 옮겨 시작 · 1024 마다 옮김 (시험용) */
static double WO[3]; static unsigned WO_GEN;
#define WOF(v, a) ((float)((v) - WO[a]))
static void woFrame(void) {
    static int md = -1; if (md < 0) md = getenv("JDH_NOORIGIN") ? 0 : getenv("JDH_WORIGIN") ? 2 : 1; if (!md) return;
    double ex = CAM3.eye[0], ez = CAM3.eye[2], lim = md == 2 ? 1024 : 4096;
    if (md == 2 && !WO_GEN) { WO[0] = 300; WO[2] = -500; WO_GEN++; return; }   /* 시험: 처음부터 어긋난 원점 */
    if (fabs(ex - WO[0]) > lim || fabs(ez - WO[2]) > lim) { WO[0] = floor(ex / 2048 + 0.5) * 2048; WO[2] = floor(ez / 2048 + 0.5) * 2048; WO_GEN++;
        if (getenv("JDH_WORLDDBG")) fprintf(stderr, "[origin] %.0f %.0f\n", WO[0], WO[2]); }
}
/* 평평한 거울 금속: 거울 건너편 카메라로 장면을 한 번 더 그려 (MIRP) 거울 화소에 그대로 붙임
 *   MPW = 거울 평면 (세계 · n·X = d · n 은 카메라 쪽) · MPC = 같은 평면 (거울 카메라 공간 · 그 뒤쪽을 자름) · MIRO = 거울 오브젝트 · MRC = 기본 그리기의 거울 그림 */
static int MBBon; static double MBB[4], MBBe;   /* 거울 그림에서 거울이 차지하는 화면 칸 */
static int MIRP, MIRON; static unsigned MRTEX; static double MPW[4], MPC[4]; static const void *MIRO; static const void *MIRS[256]; static int nMIRS;   /* MIRS = 거울과 같은 평면의 금속 (같이 진짜 거울로) */
static int mirIn(const void *o) { if (o == MIRO) return 1; for (int i = 0; i < nMIRS; i++) if (MIRS[i] == o) return 1; return 0; } static uint32_t *MRC; static int MRW, MRH, MRCcap;
static inline double dot3(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void cross3(const double *a, const double *b, double *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static inline void norm3(double *a) { double L = sqrt(dot3(a, a)); if (L > 1e-12) { a[0] /= L; a[1] /= L; a[2] /= L; } }
typedef struct { double c[3]; double u, v; float l[3]; float g[4]; float fo; float wn[3]; } CV;   /* g = 먼 풀 색 (RGB 0 ~ 255) + 몫 (0 ~ 1) · T3_GRS 일 때만 읽음 */   /* 카메라 공간 꼭짓점 + UV · l = 꼭짓점의 빛 (0.9.8 부드러운 음영 · T3_SM 일 때만) */
static int T3_SM; static float T3_GLA[3]; static int T3_FR;   /* T3_FR = 넣는 삼각형의 fr (지형 1 · 내장 terra/ 텍스쳐 2) */   /* 부드러운 음영: 색 = 바탕색 × 꼭짓점 빛 + 발광 */
#define NEAR3 0.05
/* oje.setExRender: 눈에서 EXR 넘게 떨어진 곳부터 배경색 안개가 점점 짙어짐 (3 × EXR 에서 가장 짙음 · 80%) · 텍스쳐는 거리에 따라 흐린 단계 (imgTexLod) · 덜 잘게 나눔 */
static Img *T3_IMG; static double T3_ND, T3_PX;   /* T3_PX = 지금 모델의 화면 반지름 (화소 · 0 = 모름) */   /* T3_ND = 지금 모델의 가장 가까운 거리 (흐림 단계는 모델마다 하나 · 삼각형마다 바꾸면 이음매가 자글자글함) */            /* 지금 넣는 면의 텍스쳐 그림 (흐린 단계를 고를 때) */
static int EXF[3];             /* 안개 색 = 배경색 */
static double exFog(double dist) { double d = OJE_EXR; if (d <= 0 || dist <= d) return 0; double f = (dist - d) / d; return f > 1 ? 1 : f; }   /* d ~ 2d: 점점 흐려짐 · 2d 밖 = 배경색 (안 보임) */
static int T3_GASV; static int T3_GC[6];   /* SteamFunk 층을 넣는 동안: 꼭짓점마다 투명도 · 색 (CV 의 u · v) */
/* 유체 투명도 (Fluwery fl.setClarity): 물속을 지난 길이 L 만큼 물색으로 — 흐림 = 1 − e^(−흡수 · L) · 카메라가 물속이면 물색 안개 */
static double WAT[8][9]; static const Model3 *WMD[8]; static int nWAT, WUND = -1, T3_WS, WTJ = -1;
static void sparkEmit(void); static void wkEmit3(void); static void ptcEmit3(void); static void fogEmit3(void); static void ptcDraw2(void); static void vlineEmit3(void); static void vlineDraw2(void); static int SPK_NL, SPK_I0;   /* 이번 프레임에 불꽃이 잠깐 더한 optix 빛 수 (동굴 어둠은 진짜 빛만) */
static int T3_DMAX;   /* 바다 · 호수: 큰 삼각형을 가장 먼 꼭짓점 깊이로 정렬 (물보라 등 반투명이 물에 덮이지 않게) */
static int T3_VN;   /* 넣는 꼭짓점에 세계 법선 (CV.wn) 이 있음 → 사실적 투명 · 금속 반사가 면마다가 아니라 부드럽게 */
static void rtVN(const Tri3 *T, int q, const float *P, float fx, float fy, float *nx, float *ny) {   /* 꼭짓점 법선 (카메라 공간 · 눈 쪽) — 없으면 면 법선 */
    if (!T->hv) { *nx = fx; *ny = fy; return; }
    const float *w = T->vn[q]; float x = (float)(w[0] * C3R[0] + w[1] * C3R[1] + w[2] * C3R[2]), y = (float)(w[0] * C3U[0] + w[1] * C3U[1] + w[2] * C3U[2]), z = (float)(w[0] * C3F[0] + w[1] * C3F[1] + w[2] * C3F[2]), l = sqrtf(x * x + y * y + z * z);
    if (l < 1e-9f) { *nx = fx; *ny = fy; return; } x /= l; y /= l; z /= l; if (x * P[0] + y * P[1] + z * P[2] > 0) { x = -x; y = -y; } *nx = x; *ny = y;
}
static int T3_RTR, T3_RTB, T3_A0, T3_BL, T3_RO, RT_LAYERS, RT_LAYER, RO_N;   /* T3_RO = 이 프레임 투명체 번호 (겹친 유리 두 겹) · RT_LAYER 0 앞 / 1 뒤 */
static float T3_SG, T3_IOR = 1.4f; static unsigned char T3_BC[3];   /* T3_BL = 더해 섞기 (opx.setObjBlend · 불꽃) */
static void rtReflU(float *o); static int rtLightsU(float *o);   /* opx.setRealTransp: 이 물체 삼각형 = 사실적 투명 (1 앞면 · 2 뒷면) · SG = 흡수 계수 (1/거리) */
/* tra.setQuality(0 ~ 3) — 바다 · 호수의 물빛: 1 산란 (물속을 지난 길이만큼 붉은빛부터 흡수 · 물색 (푸른빛) 이 산란) · 2 수면의 빛 그물 + 바닥의 빛 무늬 · 3 물속 짙고 옅은 얼룩
   1 은 모든 그리기 · 2 · 3 은 GPU 그리기 (화소마다) */
static int wqSea(const Model3 *md) { return md && md->name && (!strcmp(md->name, "sea") || !strcmp(md->name, "lake")); }
#define WQ_ON(k) (TRA_QLT > 0 && wqSea(WMD[k]))
static double WQK[8][5];   /* 물마다 그물 무늬 (tra.setWaterPattern): 세기 · 흐른 때 · 어긋남 x z (원점이 옮겨져도 무늬는 그 자리) · 배율 */
static void wqVals(float *q) { extern double sea_clock(void); extern int sea_pattern(const Model3 *md, double *k);
    for (int k = 0; k < nWAT && k < 8; k++) { double a[3] = {1, 0, 2}; sea_pattern(WMD[k], a); double sc = 2 / a[2]; WQK[k][0] = a[0]; WQK[k][1] = fmod(a[1], 4096); WQK[k][2] = fmod(WO[0] * sc, 2048); WQK[k][3] = fmod(WO[2] * sc, 2048); WQK[k][4] = sc; }
    q[0] = (float)TRA_QLT; q[1] = (float)fmod(sea_clock(), 4096); q[2] = (float)fmod(WO[0], 2048); q[3] = (float)fmod(WO[2], 2048); }
static void wqWakes(float *f) { extern int sea_wakes(double (*w)[4], int max); double w[24][4]; int n = TRA_QLT >= 2 ? sea_wakes(w, 24) : 0; memset(f, 0, sizeof(float) * 96);
    for (int i = 0; i < n; i++) { f[i * 4] = (float)(w[i][0] - WO[0]); f[i * 4 + 1] = (float)(w[i][1] - WO[2]); f[i * 4 + 2] = (float)w[i][2]; f[i * 4 + 3] = (float)w[i][3]; } }
static void wqT(const double *wc, double x, double *T) {   /* 길이 × 흡수 x 를 지난 뒤 남는 빛 (색마다) — 셰이더 wqT 와 같은 식 */
    double m = fmax(wc[0], fmax(wc[1], wc[2])) / 255; for (int q = 0; q < 3; q++) { double r = fmax(0, 1 - wc[q] / 255 / fmax(m, 0.02)); T[q] = exp(-x * (0.5 + 1.7 * r * sqrt(r))); } }
static double WTD;   /* 그 점의 물 깊이 × 흡수 */
static void wqS(double *wc) { double T[3]; wqT(wc, 1, T); double M = fmax(T[0], fmax(T[1], T[2])), k = 0.8 * exp(-0.55 * WTD); for (int q = 0; q < 3; q++) wc[q] += (T[q] * 0.84 * 255 / M - wc[q]) * k; }   /* 얕은 바닥에서 되비친 빛이 물속에서 다시 흩어짐 (셰이더 wqS) */
static double watFog(const double *c, double dist) {   /* 카메라 공간 점 c → 물 흐림 (0 ~ 1) · WTC = 그 물의 색 */
    double P[3]; for (int q = 0; q < 3; q++) P[q] = C3E[q] + c[0] * C3R[q] + c[1] * C3U[q] + c[2] * C3F[q];
    int j = WUND; double L = 0;
    if (j < 0) { for (int k = 0; k < nWAT && j < 0; k++) if (P[0] >= WAT[k][0] && P[0] <= WAT[k][1] && P[2] >= WAT[k][2] && P[2] <= WAT[k][3] && P[1] < WAT[k][4]) j = k; if (j < 0) return 0;
        double lv = WAT[j][4], dy = C3E[1] - P[1]; L = dy > 1e-9 ? dist * (lv - P[1]) / dy : dist; }
    else {   /* 물속에서: 물 밖은 수직에서 48.6° 안 (스넬의 창) 으로만 보임 — 그보다 비스듬하면 수면이 거울 (전반사) = 물만 */
        double lv = WAT[j][4], dy = P[1] - C3E[1];
        L = P[1] < lv || dy <= 0.661 * dist ? dist : dist * (lv - C3E[1]) / dy;
    }
    if (L > dist) L = dist; if (L <= 0) return 0;
    WTJ = j; WTD = WAT[j][5] * fmax(0, WAT[j][4] - P[1]); return 1 - exp(-WAT[j][5] * L);
}
static int T3_GRS;   /* 지형: 꼭짓점의 g (먼 풀) 를 씀 */
static void projPush(const CV *a, const CV *b, const CV *c, SDL_Color col, SDL_Texture *t, const double *uvm) {
    const CV *s[3] = {a, b, c}; double fg[3] = {0, 0, 0}, gc[3][3] = {{0}}, wm[3][3]; int fog = 0, wqm = 0;
    if (OJE_EXR > 0 || nWAT || T3_GRS) {
        for (int i = 0; i < 3; i++) {   /* 공기 안개 f (배경색) + 물 흐림 w (물색) → 합친 흐림 a · 섞을 색 gc */
            double d = sqrt(dot3(s[i]->c, s[i]->c)), f = OJE_EXR > 0 ? exFog(d) : 0, w = nWAT && !GLON ? (WTJ = -1, watFog(s[i]->c, d)) : 0, wc3[3] = {0, 0, 0};
            if (w > 0) { for (int q = 0; q < 3; q++) wc3[q] = WAT[WTJ][6 + q]; }
            wm[i][0] = wm[i][1] = wm[i][2] = 1;
            if (w > 0 && WQ_ON(WTJ)) {   /* 산란: 색마다 다른 흐림 = 가장 덜 흐린 색의 흐림 + 나머지는 물체 색을 어둡게 */
                double T[3]; wqT(wc3, -log(fmax(1e-9, 1 - w)), T); double M = fmax(T[0], fmax(T[1], T[2])), W1 = fmax(1e-6, 1 - M); wqm = 1; wqS(wc3); w = 1 - M;
                for (int q = 0; q < 3; q++) { wm[i][q] = T[q] / M; wc3[q] = fmin(255, wc3[q] * (1 - T[q]) / W1); } }
            double A = 1 - (1 - w) * (1 - f);
            fg[i] = A; if (A > 0) fog = 1;
            for (int q = 0; q < 3; q++) gc[i][q] = A > 1e-6 ? (WUND >= 0 ? (w > 0 ? wc3[q] * w : 0) + EXF[q] * f * (1 - w) : (w > 0 ? wc3[q] * w * (1 - f) : 0) + EXF[q] * f) / A : EXF[q];   /* 가까운 쪽이 나중에 덮음: 물속이면 물이 · 물 밖이면 공기가 */
            if (T3_GRS && s[i]->g[3] > 0.002f) {   /* 먼 풀밭: 땅 바로 위라 안개 · 물보다 먼저 — 섞을 색 = 풀색 (꼭짓점 빛) 을 안개 아래에 */
                double g = s[i]->g[3], B = 1 - (1 - g) * (1 - A), G3[3]; for (int q = 0; q < 3; q++) G3[q] = fmin(255, s[i]->g[q] * (T3_SM ? s[i]->l[q] : 1));
                for (int q = 0; q < 3; q++) gc[i][q] = (G3[q] * g * (1 - A) + (A > 1e-6 ? gc[i][q] * A : 0)) / B;
                fg[i] = A = B; fog = 1;
            }
        }
        if (fog) {   /* 섞을 색이 꼭짓점마다 따로 보간되므로, 흐림이 적은 꼭짓점의 색은 삼각형의 흐린 색 쪽으로 (풀밭 가장자리에 밝은 테두리가 생기지 않게) */
            double sf = fg[0] + fg[1] + fg[2], fm = fmax(fg[0], fmax(fg[1], fg[2])), M[3] = {0, 0, 0};
            if (sf > 1e-6 && fm > 1e-6) { for (int q = 0; q < 3; q++) M[q] = (gc[0][q] * fg[0] + gc[1][q] * fg[1] + gc[2][q] * fg[2]) / sf;
                for (int i = 0; i < 3; i++) { double k = 1 - fg[i] / fm; for (int q = 0; q < 3; q++) gc[i][q] += (M[q] - gc[i][q]) * k; } }
        }
        if (t && T3_IMG && OJE_EXR > 0 && !GLON) {   /* 흐린 단계: 모델의 가장 가까운 거리 / EXR 이 2 배가 될 때마다 한 단계 · GL 의 잘라내는 잎 텍스쳐는 그대로 (흐리면 반투명 테두리가 얼룩덜룩) */
            if (T3_ND > OJE_EXR) { int L = 1 + (int)floor(log2(T3_ND / OJE_EXR)); t = imgTexLod(T3_IMG, L); }
        }
    }
    if (t && T3_IMG && !GLON && T3_PX > 0 && !(OJE_EXR > 0 && T3_ND > OJE_EXR)) {   /* 기본 그리기 밉맵: 화면에서 작은 모델 (반지름 화소) 은 줄인 텍스쳐 (GL 은 밉맵이 자동) */
        int L = T3_PX < 45 ? 3 : T3_PX < 100 ? 2 : T3_PX < 200 ? 1 : 0; if (L) t = imgTexLod(T3_IMG, L);   /* (더 세게: 바위 · 먼 모델 반짝임) */
    }
    Tri3 *T = triPush(); T->ro = (unsigned short)T3_RO; T->rl = 0; T->bl = (unsigned char)T3_BL; T->hv = (unsigned char)(T3_VN != 0); if (T3_VN) { const CV *sv[3] = {a, b, c}; for (int q = 0; q < 3; q++) memcpy(T->vn[q], sv[q]->wn, sizeof T->vn[q]); } T->rt = (unsigned char)(T3_RTR ? (T3_RTB ? 2 : 1) : 0); T->sg = T3_SG; T->ior = T3_IOR; T->a0 = (unsigned char)T3_A0; memcpy(T->bc, T3_BC, 3); T->t = t; T->ymax = T3_YMAX; T->lay = T3_GROUND; T->depth = T3_DMAX ? (float)fmax(a->c[2], fmax(b->c[2], c->c[2])) : (float)((a->c[2] + b->c[2] + c->c[2]) / 3); T->fr = (unsigned char)(t ? T3_FR : 1);
    for (int i = 0; i < 3; i++) {
        T->v[i].position.x = (float)(C3W / 2 + C3f * s[i]->c[0] / s[i]->c[2]); T->v[i].position.y = (float)(C3H / 2 - C3f * s[i]->c[1] / s[i]->c[2]);
        SDL_Color cb = col;
        if (T3_SM) { cb.r = (Uint8)fminf(255, col.r * s[i]->l[0] + T3_GLA[0]); cb.g = (Uint8)fminf(255, col.g * s[i]->l[1] + T3_GLA[1]); cb.b = (Uint8)fminf(255, col.b * s[i]->l[2] + T3_GLA[2]); }
        if (wqm) { cb.r = (Uint8)(cb.r * wm[i][0] + 0.5); cb.g = (Uint8)(cb.g * wm[i][1] + 0.5); cb.b = (Uint8)(cb.b * wm[i][2] + 0.5); }
        SDL_Color cc = cb;
        if (fog) {   /* 색만 있으면 안개색으로 섞음 · 텍스쳐면 어둡게 한 뒤 안개색 삼각형을 덧칠 (SDL 의 곱하기만으로는 밝은 안개를 못 냄) */
            double f = fg[i];
            if (!t && !GLON) { cc.r = (Uint8)(cb.r * (1 - f) + gc[i][0] * f + 0.5); cc.g = (Uint8)(cb.g * (1 - f) + gc[i][1] * f + 0.5); cc.b = (Uint8)(cb.b * (1 - f) + gc[i][2] * f + 0.5); }
            else if (GLON) { for (int q = 0; q < 3; q++) T->fg[i][q] = (unsigned char)(gc[i][q] + 0.5); T->fg[i][3] = (unsigned char)(f * 255 + 0.5); }   /* GL: 셰이더가 픽셀마다 안개색으로 섞음 (덧칠 삼각형 없음 · 잎 모양 그대로) */
            else { cc.r = (Uint8)(cb.r * (1 - f) + 0.5); cc.g = (Uint8)(cb.g * (1 - f) + 0.5); cc.b = (Uint8)(cb.b * (1 - f) + 0.5); }
        }
        if (T3_GASV) {   /* SteamFunk 층: u = 투명도 (0 ~ 1) · v = 뜨거움 (0 ~ 1) — 기본색 ↔ 뜨거운 색 */
            double h = fmax(0, fmin(1, s[i]->v)), a = fmax(0, fmin(1, s[i]->u));
            cc.r = (Uint8)(T3_GC[0] + (T3_GC[3] - T3_GC[0]) * h); cc.g = (Uint8)(T3_GC[1] + (T3_GC[4] - T3_GC[1]) * h); cc.b = (Uint8)(T3_GC[2] + (T3_GC[5] - T3_GC[2]) * h);
            if (fog) { double f = fg[i]; cc.r = (Uint8)(cc.r * (1 - f) + gc[i][0] * f); cc.g = (Uint8)(cc.g * (1 - f) + gc[i][1] * f); cc.b = (Uint8)(cc.b * (1 - f) + gc[i][2] * f); }
            cc.a = (Uint8)(a * col.a + 0.5);
        }
        if (T3_WS) {   /* 수면: 비스듬히 볼수록 진하게 (프레넬) · 바로 내려다보면 물속이 비침 */
            double e1[3], e2[3], nn[3]; for (int q = 0; q < 3; q++) { e1[q] = b->c[q] - a->c[q]; e2[q] = c->c[q] - a->c[q]; } cross3(e1, e2, nn);
            double ln = sqrt(dot3(nn, nn)) * sqrt(dot3(s[i]->c, s[i]->c)), ct = ln > 1e-12 ? fabs(dot3(nn, s[i]->c)) / ln : 1, k = 1 - ct, fr = 0.18 + 0.72 * k * k * k;
            if (T3_SM && s[i]->fo > 0) fr = fr + (1 - fr) * fmin(1, s[i]->fo * 0.5);   /* 거품은 안 비침 */
            cc.a = (Uint8)(col.a * fr + 0.5);
        }
        T->v[i].color = cc;
        double u = s[i]->u, v = s[i]->v; if (uvm) { if (uvm[4]) u = 1 - u; if (uvm[5]) v = 1 - v; u = (uvm[0] + u * uvm[2]) / uvm[6]; v = (uvm[1] + v * uvm[3]) / uvm[7]; }
        T->v[i].tex_coord.x = (float)u; T->v[i].tex_coord.y = (float)v; T->cz[i] = (float)s[i]->c[2];
    }
    if (fog && t && !GLON && !T->rt) {
        Tri3 base = *T, *O = triPush(); int sq = O->seq; *O = base; O->seq = sq; O->t = NULL; O->fr = 0;
        for (int i = 0; i < 3; i++) { O->v[i].color.r = (Uint8)(gc[i][0] + 0.5); O->v[i].color.g = (Uint8)(gc[i][1] + 0.5); O->v[i].color.b = (Uint8)(gc[i][2] + 0.5); O->v[i].color.a = (Uint8)(fg[i] * base.v[i].color.a + 0.5); }   /* T 는 triPush 가 늘리면 옛 자리 — base 를 씀 */
    }
}
static CV cvLerp(const CV *a, const CV *b, double k) { CV r; r.fo = (float)(a->fo + (b->fo - a->fo) * k); for (int q = 0; q < 3; q++) { r.c[q] = a->c[q] + (b->c[q] - a->c[q]) * k; r.l[q] = (float)(a->l[q] + (b->l[q] - a->l[q]) * k); } r.u = a->u + (b->u - a->u) * k; r.v = a->v + (b->v - a->v) * k; for (int q = 0; q < 4; q++) r.g[q] = (float)(a->g[q] + (b->g[q] - a->g[q]) * k); for (int q = 0; q < 3; q++) r.wn[q] = (float)(a->wn[q] + (b->wn[q] - a->wn[q]) * k); return r; }
/* 삼각형 하나 (카메라 공간): 가까운 면 (z = NEAR3) 으로 자르고 · 텍스쳐면 화면 크기만큼 잘게 나눠 (원근을 흉내) 넣음 */
/* 잘게 나눔 (원근 기준): SDL_RenderGeometry 는 삼각형 안의 텍스쳐를 평면 그대로 펴므로 (원근 보정 없음) 가까운 쪽 · 먼 쪽 거리가 많이 다른 변을 반으로 나눔
 *   변마다 「진짜 가운데 (3D 가운데를 투영)」 와 「화면에서 두 끝의 가운데」 가 몇 픽셀 어긋나는지 (= 텍스쳐가 휘는 정도) 를 재서 1 픽셀이 넘으면 나눔 —
 *   변의 두 끝만으로 정하므로 이웃 삼각형도 같은 변을 똑같이 나눔 (틈 없음) · 색만 있는 삼각형은 깊이 순서를 위해 화면에서 60 픽셀 넘는 변도 나눔 (0.9.6b: 90 → 60 — 물통 벽과 액체 옆면이 톱니처럼 섞이던 것) · 깊이 14 · 프레임당 삼각형 한도 */
static int T3_BUDGET;
static int watEdge(const CV *p, const CV *q) {   /* 변이 setClarity 액체 상자 (수면 아래) 에 걸침 → 기본 그리기는 꼭짓점마다 물 흐림을 매기므로 잘게 나눔 */
    double P[3], Q[3]; for (int k = 0; k < 3; k++) { P[k] = C3E[k] + p->c[0] * C3R[k] + p->c[1] * C3U[k] + p->c[2] * C3F[k]; Q[k] = C3E[k] + q->c[0] * C3R[k] + q->c[1] * C3U[k] + q->c[2] * C3F[k]; }
    for (int j = 0; j < nWAT; j++) if (fmax(P[0], Q[0]) >= WAT[j][0] && fmin(P[0], Q[0]) <= WAT[j][1] && fmax(P[2], Q[2]) >= WAT[j][2] && fmin(P[2], Q[2]) <= WAT[j][3] && fmin(P[1], Q[1]) < WAT[j][4]) return 1;
    return 0;
}
static double edgeNeed(const CV *p, const CV *q, int tex) {
    double px = C3f * p->c[0] / p->c[2], py = C3f * p->c[1] / p->c[2], qx = C3f * q->c[0] / q->c[2], qy = C3f * q->c[1] / q->c[2];
    double L = sqrt((qx - px) * (qx - px) + (qy - py) * (qy - py)), need = L / (tex ? 240.0 : 60.0);
    if (nWAT && WUND < 0 && L > 24 && watEdge(p, q) && L / 24 > need) need = L / 24;
    if (tex) {
        double mz = (p->c[2] + q->c[2]) / 2, mx = C3f * (p->c[0] + q->c[0]) / 2 / mz, my = C3f * (p->c[1] + q->c[1]) / 2 / mz;
        double ex = mx - (px + qx) / 2, ey = my - (py + qy) / 2, err = sqrt(ex * ex + ey * ey); if (err > need) need = err;   /* 허용 1 픽셀 */
    }
    return need;
}
static void triSub(const CV *A, const CV *B, const CV *C, SDL_Color col, SDL_Texture *t, const double *uvm, int depth) {
    if (GLON) { projPush(A, B, C, col, t, uvm); T3_BUDGET++; return; }   /* GPU: 원근 보정 · 깊이 버퍼라 잘게 나눌 필요 없음 */
#ifndef JB_WASM
    /* 깊이 버퍼로 칠하면 원근이 화소마다 맞으므로 나눌 까닭이 없음 — 꼭짓점마다 매기는 안개 · 물 흐림이 걸친 것과 반투명 (정렬) 만 나눔 · JDH_OLDSUB=1 = 예전대로 */
    if (!depth && dbOn() && col.a == 255 && !T3_BL && !T3_GASV && !T3_WS && !T3_RTR) {
        static int off = -1; if (off < 0) off = getenv("JDH_OLDSUB") != NULL;
        double R2 = OJE_EXR > 0 ? OJE_EXR * OJE_EXR : 1e300;
        if (!off && WUND < 0 && dot3(A->c, A->c) < R2 && dot3(B->c, B->c) < R2 && dot3(C->c, C->c) < R2 && !(nWAT && (watEdge(A, B) || watEdge(B, C) || watEdge(C, A)))) { projPush(A, B, C, col, t, uvm); T3_BUDGET++; return; }
    }
#endif
    double nab = edgeNeed(A, B, t != NULL), nbc = edgeNeed(B, C, t != NULL), nca = edgeNeed(C, A, t != NULL);
    double m = fmax(nab, fmax(nbc, nca));
    if (m <= 1 || depth >= 14 || T3_BUDGET > 100000) { projPush(A, B, C, col, t, uvm); T3_BUDGET++; return; }
    if (m == nab) { CV M = cvLerp(A, B, 0.5); triSub(A, &M, C, col, t, uvm, depth + 1); triSub(&M, B, C, col, t, uvm, depth + 1); }
    else if (m == nbc) { CV M = cvLerp(B, C, 0.5); triSub(A, B, &M, col, t, uvm, depth + 1); triSub(A, &M, C, col, t, uvm, depth + 1); }
    else { CV M = cvLerp(C, A, 0.5); triSub(A, B, &M, col, t, uvm, depth + 1); triSub(&M, B, C, col, t, uvm, depth + 1); }
}
static inline int cvInside(const CV *p, double hw, double hh) {   /* 가까운 면 · 시야 네 면 안쪽 (자를 것 없음) */
    double z = p->c[2], x = p->c[0] * C3f, y = p->c[1] * C3f;
    return z >= NEAR3 && x + z * hw >= 0 && -x + z * hw >= 0 && y + z * hh >= 0 && -y + z * hh >= 0;
}
static inline int triOut(const double *a, const double *b, const double *c) {   /* 세 꼭짓점이 모두 가까운 면 뒤 · 또는 시야 한 면의 바깥 (triEmit 이 어차피 버릴 것 · 빛을 재기 전에) */
    if (a[2] < NEAR3 && b[2] < NEAR3 && c[2] < NEAR3) return 1; if (a[2] < NEAR3 || b[2] < NEAR3 || c[2] < NEAR3) return 0;
    double hw = C3W / 2 * 1.02 / C3f, hh = C3H / 2 * 1.02 / C3f;
    return (a[0] < -a[2] * hw && b[0] < -b[2] * hw && c[0] < -c[2] * hw) || (a[0] > a[2] * hw && b[0] > b[2] * hw && c[0] > c[2] * hw)
        || (a[1] < -a[2] * hh && b[1] < -b[2] * hh && c[1] < -c[2] * hh) || (a[1] > a[2] * hh && b[1] > b[2] * hh && c[1] > c[2] * hh);
}
static void triEmit(CV a, CV b, CV c, SDL_Color col, SDL_Texture *t, const double *uvm) {
    { double hw = C3W / 2 * 1.02, hh = C3H / 2 * 1.02;   /* 대부분의 삼각형은 통째로 안쪽 — 자르기 (복사 · 다섯 번 돌기) 없이 바로 */
      if (cvInside(&a, hw, hh) && cvInside(&b, hw, hh) && cvInside(&c, hw, hh) && (!MIRP || (MPC[3] + MPC[0] * a.c[0] + MPC[1] * a.c[1] + MPC[2] * a.c[2] >= 0 && MPC[3] + MPC[0] * b.c[0] + MPC[1] * b.c[1] + MPC[2] * b.c[2] >= 0 && MPC[3] + MPC[0] * c.c[0] + MPC[1] * c.c[1] + MPC[2] * c.c[2] >= 0))) { triSub(&a, &b, &c, col, t, uvm, 0); return; } }
    CV in[3] = {a, b, c}, out[4]; int n = 0;
    for (int i = 0; i < 3; i++) {
        const CV *p = &in[i], *q = &in[(i + 1) % 3]; int pi = p->c[2] >= NEAR3, qi = q->c[2] >= NEAR3;
        if (pi) out[n++] = *p;
        if (pi != qi) out[n++] = cvLerp(p, q, (NEAR3 - p->c[2]) / (q->c[2] - p->c[2]));
    }
    if (n < 3) return;
    /* 화면 (시야) 의 네 면으로도 자름 — 화면 밖으로 크게 뻗은 바닥 조각을 화면 밖까지 잘게 나누지 않게 (바라보는 방향에 따라 삼각형 수가 크게 달라지던 것) · 여유 2% */
    { CV buf[2][12]; int m = n; for (int i = 0; i < n; i++) buf[0][i] = out[i]; int cur = 0;
      double hw = C3W / 2 * 1.02, hh = C3H / 2 * 1.02;
      for (int k = 0; k < (MIRP ? 5 : 4) && m >= 3; k++) {   /* MIRP: 다섯째 = 거울 면 (거울 뒤쪽 물체는 비치지 않음) */
          CV *src = buf[cur], *dst = buf[cur ^ 1]; int dn = 0;
          for (int i = 0; i < m && dn < 11; i++) {
              const CV *p = &src[i], *q = &src[(i + 1) % m];
              double dp = k == 0 ? p->c[0] * C3f + p->c[2] * hw : k == 1 ? -p->c[0] * C3f + p->c[2] * hw : k == 2 ? p->c[1] * C3f + p->c[2] * hh : k == 3 ? -p->c[1] * C3f + p->c[2] * hh : MPC[3] + MPC[0] * p->c[0] + MPC[1] * p->c[1] + MPC[2] * p->c[2];
              double dq = k == 0 ? q->c[0] * C3f + q->c[2] * hw : k == 1 ? -q->c[0] * C3f + q->c[2] * hw : k == 2 ? q->c[1] * C3f + q->c[2] * hh : k == 3 ? -q->c[1] * C3f + q->c[2] * hh : MPC[3] + MPC[0] * q->c[0] + MPC[1] * q->c[1] + MPC[2] * q->c[2];
              if (dp >= 0) dst[dn++] = *p;
              if ((dp >= 0) != (dq >= 0) && dn < 12) dst[dn++] = cvLerp(p, q, dp / (dp - dq));
          }
          m = dn; cur ^= 1;
      }
      if (m < 3) return;
      for (int k = 1; k + 1 < m; k++) triSub(&buf[cur][0], &buf[cur][k], &buf[cur][k + 1], col, t, uvm, 0);
      return; }
    for (int k = 1; k + 1 < n; k++) triSub(&out[0], &out[k], &out[k + 1], col, t, uvm, 0);
}
/* 형광 정도: 모델 (opx.setObjGlow · 동영상 판) 과 면 (동영상을 입힌 면) 가운데 큰 쪽 */
static double fluoOf(const M3 *m, const Obj *fo) { double f = m->fluo; if (fo && fo->m3 && fo->m3->fluo > f) f = fo->m3->fluo; return f; }
/* 면 오브젝트의 텍스쳐 (돌린 텍스쳐 포함) · uvm = [sx, sy, rw, rh, 좌우반전, 위아래반전, 그림 폭, 그림 높이] */
static SDL_Texture *faceTex(Obj *fo, double *uvm) {
    if (fo && fo->m3 && fo->m3->vsrc && (!fo->hasTex || fo->m3->vsrc->worn)) {   /* 동영상 판 · 동영상을 입힌 면 (oje.setVideoPlayer) — 판의 면에 그림을 입히면 그 그림이 먼저 */
        int w = 2, h = 2; SDL_Texture *t = vidTexO(fo->m3->vsrc, fo); if (t) vid_info(fo->m3->vsrc->v, NULL, NULL, NULL, &w, &h); else t = vidBlack(); if (!t) return NULL; T3_IMG = NULL;
        uvm[0] = uvm[1] = uvm[4] = uvm[5] = 0; uvm[2] = uvm[6] = w; uvm[3] = uvm[7] = h; return t; }
    if (!fo || !fo->hasTex || !fo->tex.ref) return NULL;
    Img *im = adjImg(fo, fo->tex.ref); TexUse T = fo->tex;
    if (fo->texRot != 0 && imgLoad(im)) { Img *R = rotImg(fo, im); if (R) { im = R; T.x1 = 0; T.y1 = 0; T.x2 = R->w; T.y2 = R->h; } }
    SDL_Texture *t = imgTexUp(im); if (!t) return NULL;
    T3_IMG = im;
    uvm[0] = fmin(T.x1, T.x2); uvm[1] = fmin(T.y1, T.y2); uvm[2] = fabs(T.x2 - T.x1); uvm[3] = fabs(T.y2 - T.y1); uvm[4] = T.x2 < T.x1; uvm[5] = T.y2 < T.y1; uvm[6] = im->w; uvm[7] = im->h;
    return t;
}
/* 점 p 에서 삼각형 abc 까지 거리의 제곱 (Ericson · 가장 가까운 점) — oje.setRenderMode("range") */
static double triDist2(const double *p, const double *a, const double *b, const double *c) {
    double ab[3], ac[3], ap[3], q[3]; for (int i = 0; i < 3; i++) { ab[i] = b[i] - a[i]; ac[i] = c[i] - a[i]; ap[i] = p[i] - a[i]; }
    double d1 = dot3(ab, ap), d2 = dot3(ac, ap);
    if (d1 <= 0 && d2 <= 0) { memcpy(q, a, sizeof q); goto out; }
    double bp[3]; for (int i = 0; i < 3; i++) bp[i] = p[i] - b[i];
    double d3 = dot3(ab, bp), d4 = dot3(ac, bp);
    if (d3 >= 0 && d4 <= d3) { memcpy(q, b, sizeof q); goto out; }
    double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) { double v = d1 / (d1 - d3); for (int i = 0; i < 3; i++) q[i] = a[i] + v * ab[i]; goto out; }
    double cp[3]; for (int i = 0; i < 3; i++) cp[i] = p[i] - c[i];
    double d5 = dot3(ab, cp), d6 = dot3(ac, cp);
    if (d6 >= 0 && d5 <= d6) { memcpy(q, c, sizeof q); goto out; }
    double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) { double w = d2 / (d2 - d6); for (int i = 0; i < 3; i++) q[i] = a[i] + w * ac[i]; goto out; }
    double va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) { double w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); for (int i = 0; i < 3; i++) q[i] = b[i] + w * (c[i] - b[i]); goto out; }
    { double den = 1 / (va + vb + vc), v = vb * den, w = vc * den; for (int i = 0; i < 3; i++) q[i] = a[i] + ab[i] * v + ac[i] * w; }
out:
    { double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}; return dot3(d, d); }
}
/* 화면 (시야) 의 네 면: 카메라 공간 점이 그 안쪽이면 ≥ 0 — oje.setRenderMode("watchable") */
static inline double frPlane(int k, const double *v) {
    double hw = C3W / 2, hh = C3H / 2;
    return k == 0 ? v[0] * C3f + v[2] * hw : k == 1 ? -v[0] * C3f + v[2] * hw : k == 2 ? v[1] * C3f + v[2] * hh : -v[1] * C3f + v[2] * hh;
}
static double G3[64]; static int nG3;   /* 이 프레임의 바닥 높이들 */
/* wakppuBall: 말랑한 3D 모델은 삼각형을 잘게 나눈 사본으로 그림 (꼭짓점이 적은 상자도 격자대로 휘게) — 모델 · 분할마다 하나 기억 */
typedef struct { Model3 *src; int n; Model3 *m; } SoftMC;
static SoftMC *SMC; static int nSMC;
static Model3 *softMesh(Model3 *md, const Soft *sf) {
    int key = sf->n * 1000000 + sf->na[0] * 10000 + sf->na[1] * 100 + sf->na[2];
    for (int i = 0; i < nSMC; i++) if (SMC[i].src == md && SMC[i].n == key) return SMC[i].m;
    int tot = 0; for (int pi = 0; pi < md->np; pi++) tot += md->p[pi].ntri;
    /* 삼각형마다 나눔 수 = 그 삼각형이 걸친 격자 칸 수 (축마다 따로: 얇은 판의 두께 쪽은 적게) — 예전엔 모든 삼각형을 가장 촘촘한 축의 2 배로 나눠 판자 하나가 삼각형 2만 개였음 */
    int *KT = jb_alloc(sizeof(int) * (tot ? tot : 1)), q0 = 0; long sum = 0; double fac = 1;
    for (int pass = 0; pass < 8; pass++) {
        q0 = 0; sum = 0;
        for (int pi = 0; pi < md->np; pi++) for (int ti = 0; ti < md->p[pi].ntri; ti++) {
            double c = 1;
            for (int e = 0; e < 3; e++) { const double *A = md->v[md->p[pi].t[ti][e]], *B = md->v[md->p[pi].t[ti][(e + 1) % 3]]; double d = 0; for (int a = 0; a < 3; a++) { double na = a < sf->dim ? (sf->na[a] > 0 ? sf->na[a] : sf->n) : 1, x = fabs(A[a] - B[a]) / sf->ext[a] * na; d = fmax(d, x); } c = fmax(c, d); }
            int k = (int)ceil(c * fac - 1e-9); if (k < 1) k = 1; if (k > 64) k = 64; KT[q0++] = k; sum += (long)k * k;
        }
        if (sum <= 40000) break; fac *= sqrt(40000.0 / sum) * 0.95;
    }
    Model3 *m = md;
    if (sum > tot && tot) {
        m = jb_calloc(sizeof(Model3)); m->name = md->name; m->np = md->np; m->p = jb_calloc(sizeof(Part3) * (md->np ? md->np : 1));
        long nvTot = 0; for (int i = 0; i < tot; i++) nvTot += (long)(KT[i] + 1) * (KT[i] + 2) / 2;
        m->v = jb_alloc(sizeof(double) * 3 * (size_t)nvTot);
        float (*uvv)[2] = jb_alloc(sizeof(float) * 2 * (65 * 66 / 2));
        int qi = 0;
        for (int pi = 0; pi < md->np; pi++) {
            Part3 *s0 = &md->p[pi], *d0 = &m->p[pi]; *d0 = *s0; long nt0 = 0; for (int ti = 0; ti < s0->ntri; ti++) nt0 += (long)KT[qi + ti] * KT[qi + ti];
            d0->t = jb_alloc(sizeof(int) * 3 * (nt0 ? nt0 : 1)); d0->uv = s0->uv ? jb_alloc(sizeof(float) * 6 * (nt0 ? nt0 : 1)) : NULL;
            int nt = 0;
            for (int ti = 0; ti < s0->ntri; ti++) {
                int k = KT[qi++];
                const double *A = md->v[s0->t[ti][0]], *B = md->v[s0->t[ti][1]], *C = md->v[s0->t[ti][2]]; int base = m->nv;
                for (int i = 0; i <= k; i++) for (int j = 0; j <= k - i; j++) {
                    double a = (double)i / k, b = (double)j / k; double *V = m->v[m->nv++];
                    for (int q = 0; q < 3; q++) V[q] = A[q] + (B[q] - A[q]) * a + (C[q] - A[q]) * b;
                    if (s0->uv) { const float *u = s0->uv[ti]; int o = m->nv - 1 - base; uvv[o][0] = (float)(u[0] + (u[2] - u[0]) * a + (u[4] - u[0]) * b); uvv[o][1] = (float)(u[1] + (u[3] - u[1]) * a + (u[5] - u[1]) * b); }
                }
                #define SIX(i, j) ((i) * (k + 1) - (i) * ((i) - 1) / 2 + (j))
                for (int i = 0; i < k; i++) for (int j = 0; j < k - i; j++) {
                    int tri[2][3] = {{SIX(i, j), SIX(i + 1, j), SIX(i, j + 1)}, {SIX(i + 1, j), SIX(i + 1, j + 1), SIX(i, j + 1)}};
                    for (int h = 0; h < (j < k - 1 - i ? 2 : 1); h++) {
                        for (int q = 0; q < 3; q++) { d0->t[nt][q] = base + tri[h][q]; if (d0->uv) { d0->uv[nt][q * 2] = uvv[tri[h][q]][0]; d0->uv[nt][q * 2 + 1] = uvv[tri[h][q]][1]; } }
                        nt++;
                    }
                }
                #undef SIX
            }
            d0->ntri = nt;
        }
        free(uvv);
    }
    free(KT);
    SMC = jb_realloc(SMC, sizeof(SoftMC) * (nSMC + 1)); SMC[nSMC].src = md; SMC[nSMC].n = key; SMC[nSMC].m = m; nSMC++;
    return m;
}
void rd_gc_caches(void) {   /* jaw.collectGarbage — 말랑한 몸 그리기 사본 (필요하면 다음 그림에서 다시 만듦) · 남는 힙을 OS 에 */
    for (int i = 0; i < nSMC; i++) {
        Model3 *m = SMC[i].m; if (m == SMC[i].src) continue;
        for (int p = 0; p < m->np; p++) { free(m->p[p].t); free(m->p[p].uv); }
        free(m->p); free(m->v); free(m->vn); free(m->uq); free(m->uqS); free(m->uqL); free(m);
    }
    free(SMC); SMC = NULL; nSMC = 0;
#if defined(__GLIBC__)
    malloc_trim(0);
#elif defined(_WIN32)
    _heapmin();
#endif
}
/* 모델 자리 (x, y, z) → 크기 → Z → X → Y 돌림 → 위치 (W) · 카메라 공간 (Cm) */
typedef struct { double s[3], P[3], cx, sx, cy, sy, cz, sz; } XF3;
static void xf3(const XF3 *f, double x, double y, double z, double *W, double *Cm) {
    double t; x *= f->s[0]; y *= f->s[1]; z *= f->s[2];
    t = x * f->cz - y * f->sz; y = x * f->sz + y * f->cz; x = t;
    t = y * f->cx - z * f->sx; z = y * f->sx + z * f->cx; y = t;
    t = x * f->cy + z * f->sy; z = -x * f->sy + z * f->cy; x = t;
    W[0] = x + f->P[0]; W[1] = y + f->P[1]; W[2] = z + f->P[2];
    double d[3] = {W[0] - C3E[0], W[1] - C3E[1], W[2] - C3E[2]}; Cm[0] = dot3(d, C3R); Cm[1] = dot3(d, C3U); Cm[2] = dot3(d, C3F);
}
/* 말랑한 몸의 격자 자리 q (0 ~ 1) → 모델 자리 (공 몸이면 정육면체를 공으로 폄 · sbOn 과 같은 식) + 그 조각의 변형 */
static void softLatP(const Soft *sf, const double *q, int comp, double *x) {
    double g[3] = {2 * q[0] - 1, 2 * q[1] - 1, 2 * q[2] - 1}, d[3];
    if (sf->ball) { double x2 = g[0] * g[0], y2 = g[1] * g[1], z2 = g[2] * g[2]; double h[3] = {g[0] * sqrt(fmax(0, 1 - y2 / 2 - z2 / 2 + y2 * z2 / 3)), g[1] * sqrt(fmax(0, 1 - z2 / 2 - x2 / 2 + z2 * x2 / 3)), g[2] * sqrt(fmax(0, 1 - x2 / 2 - y2 / 2 + x2 * y2 / 3))}; memcpy(g, h, sizeof g); }
    soft_at_c(sf, q, comp, d);
    for (int a = 0; a < 3; a++) x[a] = sf->lo[a] + (g[a] + 1) / 2 * sf->ext[a] + d[a] * sf->ext[a];
}
/* 깨진 안쪽 면: 서로 다른 조각에 속한 이웃 마디 (i, j) 사이 — 두 마디 가운데의 평면에 조각마다 하나씩 (i 쪽은 j 를 향함 · j 쪽은 i 를 향함)
   보이는 것만: 뒷면 · 아직 붙어 있어 서로 가리는 면 (두 쪽 꼭짓점이 거의 같은 자리) · 그리기 범위 밖은 넣지 않음 · 색 = 오브젝트 색을 조금 어둡게 (속살) */
/* optix 빛 (opx.setLight) — 그 프레임의 풀이: 방향 (비출 모델) · 원뿔 · 닿는 거리 */
typedef struct { double p[3], c[3], s, r2, d[3], c0, c1; int spot; } OLx;
static OLx OLV[OPX_MAX]; static int nOLV; static unsigned OLKEY; static unsigned long long OLM = ~0ull, OPM = ~0ull;   /* 이 물체 둘레에서 색 한 단계 (1/255) 도 못 바꾸는 빛은 건너뜀 */
/* opx.setPixeLight(1): GPU 그리기에서 해 · optix 빛을 화소마다 — 빛이 있어도 붙박이 (GPU 상주) 길을 씀 · 그림자 광선 (setRayTrace) 이 켜지면 그 빛은 원래 꼭짓점 길 */
#define PXN 16
static int PXON(void) { static int off = -1; if (off < 0) off = getenv("JDH_NOPIXEL") != NULL; return (OPX_PX || OPX_LSH) && OPX_SHADER && GLON && !OPX_RT && !off; }   /* 빛 그림자 (setLightShadow) 는 화소마다 셈하는 빛에만 걸리므로 같이 켬 */
#define OLVX (nOLV && !PXON())
static int RT_MTL, RT_PB; static float LOU[16 * 4], LOUC[16 * 4]; static int nLOU;   /* 광원 오브젝트 (oje.setObjLight · 예전 빛) → 셰이더 (자리 · 세기 | 색) */   /* 이번 그림에 GPU 금속 (붙박이) 이 있음 → 빛 목록을 셰이더에 */
static int LSn, LSid[4];
static int pxLights(float *lp, float *lc, float *ld) {   /* 눈에서 가까운 빛 PXN 개 → 셰이더 (자리 · 닿는 거리² | 색 · 세기 | 방향 · 원뿔 cos (-2 = 점광)) */
    if ((!PXON() && !RT_MTL && !RT_PB) || !nOLV) return 0; int id[OPX_MAX], n = 0; double dk[OPX_MAX];
    for (int L = 0; L < nOLV; L++) { double d[3] = {OLV[L].p[0] - C3E[0], OLV[L].p[1] - C3E[1], OLV[L].p[2] - C3E[2]}; dk[L] = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) - sqrt(OLV[L].r2); id[n++] = L; }
    for (int i = 1; i < n; i++) { int x = id[i], j = i; while (j > 0 && dk[id[j - 1]] > dk[x]) { id[j] = id[j - 1]; j--; } id[j] = x; }
    if (n > PXN) n = PXN;
    for (int i = 0; i < LSn; i++) { int k = i; while (k < n && id[k] != LSid[i]) k++; int x = LSid[i]; if (k == n) k = n < PXN ? n++ : n - 1; while (k > i) { id[k] = id[k - 1]; k--; } id[i] = x; }   /* 그림자를 드리우는 빛이 앞 차례 (셰이더 k < uLsN) */
    for (int i = 0; i < n; i++) { const OLx *o = &OLV[id[i]];
        for (int q = 0; q < 3; q++) { lp[i * 4 + q] = WOF(o->p[q], q); lc[i * 4 + q] = (float)o->c[q]; ld[i * 4 + q] = (float)o->d[q]; }
        lp[i * 4 + 3] = (float)o->r2; lc[i * 4 + 3] = (float)o->s; ld[i * 4 + 3] = o->spot ? (float)o->c0 : -2.f; }
    return n;
}
static void opxFrame(void) {
    nOLV = 0; unsigned key = 2166136261u;
    for (int i = 0; i < nOPX; i++) { const OpxL *L = &OPX[i]; OLx *o = &OLV[nOLV]; memset(o, 0, sizeof *o);
        memcpy(o->p, L->p, sizeof o->p); memcpy(o->c, L->c, sizeof o->c); o->s = L->s; double r = 24 * sqrt(L->s); o->r2 = r * r;
        if (L->spot) { o->spot = 1; memcpy(o->d, L->d, sizeof o->d);
            if (L->aim[0]) { Obj *t = gfx_obj(jb_in(L->aim)); if (t && t->m3) { double d[3] = {t->pos[0] - L->p[0], t->pos[1] - L->p[1], t->m3->z - L->p[2]}, l = sqrt(dot3(d, d)); if (l > 1e-9) for (int q = 0; q < 3; q++) o->d[q] = d[q] / l; } else { o->d[0] = 0; o->d[1] = -1; o->d[2] = 0; } }
            double h = L->ang / 2 * M_PI / 180; o->c0 = cos(h); o->c1 = cos(h * 0.7); }
        const unsigned char *b = (const unsigned char *)o; for (size_t q = 0; q < sizeof *o; q++) key = (key ^ b[q]) * 16777619u;
        nOLV++; }
    OLKEY = (key ^ (unsigned)CAVE_VER * 2654435761u) | 1;
    if (getenv("JDH_OPXDBG")) { static int n_; if (n_++ < 2) for (int i = 0; i < nOLV; i++) fprintf(stderr, "[opx] %d p %.1f %.1f %.1f s %.2f c %.2f %.2f %.2f spot %d d %.2f %.2f %.2f c0 %.2f\n", i, OLV[i].p[0], OLV[i].p[1], OLV[i].p[2], OLV[i].s, OLV[i].c[0], OLV[i].c[1], OLV[i].c[2], OLV[i].spot, OLV[i].d[0], OLV[i].d[1], OLV[i].d[2], OLV[i].c0); }
}
static double opxF(const OLx *L, const double *w, const double *nn) {   /* 2.4 세기 × max(0, n·l) / (1 + d² / (16 세기)) × 끝으로 갈수록 0 (닿는 거리 24 √세기) × 원뿔 */
    double d[3] = {L->p[0] - w[0], L->p[1] - w[1], L->p[2] - w[2]}, dd = dot3(d, d); if (dd > L->r2) return 0;
    double dl = sqrt(dd), f = dl < 1e-9 ? 1 : fmax(0, dot3(nn, d) / dl); if (f <= 0) return 0;
    double k = 1 - dd / L->r2; f *= 2.4 * L->s / (1 + dd / (16 * L->s)) * k * k;
    if (L->spot && dl > 1e-9) { double ca = -dot3(d, L->d) / dl; if (ca <= L->c0) return 0; if (ca < L->c1) { double t = (ca - L->c0) / (L->c1 - L->c0); f *= t * t * (3 - 2 * t); } }
    return f;
}
/* 물 겉면: 슐리크 프레넬 (물 n = 1.33 → 바로 볼 때 2 % 반사) · 하늘 (배경색) 반사 · 해 반짝임 (블린-퐁) — 꼭짓점마다 (JDH_NOWATSH=1 끔) */
static int WATSH = 1;
static double watFres(double c, double f0) { c = c < 0 ? 0 : c > 1 ? 1 : c; double k = 1 - c, k2 = k * k; return f0 + (1 - f0) * k2 * k2 * k; }
/* md->wat 1 = 유전체 (물 · 기름 · 꿀 …) · 2 = 금속 (수은: 바탕색으로 물든 하늘 반사가 대부분) · fo = 거품 (0 ~ 1 · 흰 거품은 빛을 고루 흩뿌림) */
static void watShade(const Model3 *md, const double *w, const double *n, int r, int g, int b, double li, double fo, double *l3) {
    double v[3] = {C3E[0] - w[0], C3E[1] - w[1], C3E[2] - w[2]}; norm3(v);
    double f0 = md->wf0 > 0 ? md->wf0 : 0.02, c = dot3(n, v), fr = watFres(fabs(c), f0), sk[3]; int sr, sg, sb; hexRGB(bgNow, &sr, &sg, &sb); sk[0] = sr; sk[1] = sg; sk[2] = sb;
    double sun = li > 0.04 ? fmin(1, li) : 0;   /* 굴 안 · 그늘 = 반사도 어두움 */
    double h[3] = {v[0] + CAM3.light[0], v[1] + CAM3.light[1], v[2] + CAM3.light[2]}; norm3(h);
    double nh = fmax(0, dot3(n, h)), sp = 0; if (nh > 0.85) { double kf = fr / (3 * f0); sp = (pow(nh, 260) * 7 + pow(nh, 40) * 0.3) * (kf > 1 ? 1 : 0.3 + 0.7 * kf) * sun; }   /* 날카로운 반짝임 + 넓은 번짐 */
    const int bc[3] = {r, g, b};
    for (int q = 0; q < 3; q++) { double base = bc[q] < 8 ? 8 : bc[q], env = sk[q] * (0.55 + 0.45 * sun);
        if (md->wat == 2) l3[q] = l3[q] * 0.18 + fr * env / 255 * 1.1 + sp * 2.2 * 255 / base;   /* 금속: 반사색 = 하늘 × 바탕색 */
        else l3[q] = l3[q] * (1 - fr) + fr * env / base + sp * 255 / base;
        if (fo > 0) { double fw = 0.5 * fo * (1 - 0.6 * fr); static const int FC[3] = {205, 240, 236}; l3[q] = l3[q] * (1 - fw) + (TRA_QLT ? fw * FC[q] / base * (0.6 + 0.4 * li) : fw * 235 / base * (0.35 + 0.65 * li)); }   /* 거품: 흰색 (빛 받은 만큼) */
    }
}
static void opxAdd(const double *w, const double *nn, const float *vis, double *lc) {
    for (int L = 0; L < nOLV; L++) { if ((L < 64 && !((OLM >> L) & 1)) || (vis && vis[L] <= 0)) continue; double f = opxF(&OLV[L], w, nn); if (f <= 0) continue; if (vis) f *= vis[L]; for (int q = 0; q < 3; q++) lc[q] += f * OLV[L].c[q]; }
}
/* ---- opx.setRayTrace(1): 그림자 광선 — 빛 → 점 선분이 동굴 바위 · 지형 · 3D 모델 삼각형에 막히는지
   최적화 (켰을 때 기준): 빛이 닿는 거리 안의 모델만 · 균일 격자 + 3D DDA + 메일박스 · 가리개가 그대로면 격자 다시 쓰기 · 결과는 꼭짓점마다 캐시 (빛 · 가리개 · 동굴이 바뀔 때만) ---- */
typedef struct { float a[3], e1[3], e2[3]; } RTri;
static unsigned RTgen = 1; static RTri *RTT; static int RTn, RTcap; static unsigned *RTmb, RTstamp; static int *RTcs, *RTci, RTnc, RTnci, RTnciCap; static int RTg[3]; static double RTo[3], RTh; static unsigned RTKEY, SHKEY; static int DBG_SV, DBG_SL, DBG_DV, DBG_PL; static double DBG_T[4];
static void rtAdd(const double *A, const double *B, const double *C) {
    if (RTn == RTcap) { RTcap = RTcap ? RTcap * 2 : 4096; RTT = jb_realloc(RTT, sizeof(RTri) * RTcap); }
    RTri *t = &RTT[RTn++]; for (int q = 0; q < 3; q++) { t->a[q] = (float)A[q]; t->e1[q] = (float)(B[q] - A[q]); t->e2[q] = (float)(C[q] - A[q]); }
}
/* 움직이는 가리개 (최근 20 프레임 안에 자리 · 회전 · 크기가 바뀐 모델) 는 격자에 넣지 않고 따로: 공 둘레로 먼저 거른 뒤 삼각형 — 멈춘 것들의 캐시를 깨지 않음 */
typedef struct { double c[3], r, sc[3], sr; int t0, t1; } RDy;   /* c · r = 이 프레임 공 둘레 · sc · sr = 움직이는 범위 (미리 잡음) */
static unsigned DYNGEN; static int DYNON = 1;
static RDy *RDY; static int nRDY, capRDY; static RTri *RDT; static int nRDT, capRDT;
/* 바뀐 가리개 기록 (멈춘 무리에 들어오거나 나감 · 공 둘레) — 캐시는 그 둘레를 지나는 꼭짓점 · 빛만 다시 셈 (전부 다시는 빛 · 동굴이 바뀔 때만) */
typedef struct { double c[3], r; } REv; static REv REV[64]; static unsigned REVN, RTFULL; static int RTprevNos;
static void rtEvent(const double *c, double r) { REv *e = &REV[REVN % 64]; memcpy(e->c, c, sizeof e->c); e->r = r; REVN++; }
static int rtEvHits(unsigned from, const double *a, const double *b) {   /* from 뒤의 기록 중 선분 a → b 가 지나는 것이 있는지 (-1 = 너무 많음) */
    if (REVN - from > 64) return -1;
    double ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, ll = dot3(ab, ab) + 1e-12;
    for (unsigned k = from; k != REVN; k++) { const REv *e = &REV[k % 64]; double ac[3] = {e->c[0] - a[0], e->c[1] - a[1], e->c[2] - a[2]}, t = fmax(0, fmin(1, dot3(ac, ab) / ll)), d[3] = {ac[0] - ab[0] * t, ac[1] - ab[1] * t, ac[2] - ab[2] * t};
        if (dot3(d, d) < e->r * e->r) return 1; }
    return 0;
}
#define RT_STILL 300   /* ms — 이만큼 그대로면 멈춘 가리개 (격자 · 캐시) */
static void rtBuild(DrawList *dl) {
    nRDY = 0; nRDT = 0; DYNGEN = 2166136261u;
    if (!OPX_RT || !nOLV) { RTn = 0; SHKEY = OLKEY; return; }
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int L = 0; L < nOLV; L++) { double r = sqrt(OLV[L].r2); for (int q = 0; q < 3; q++) { lo[q] = fmin(lo[q], OLV[L].p[q] - r); hi[q] = fmax(hi[q], OLV[L].p[q] + r); } }
    unsigned key = 2166136261u; static Obj **OS; static int osCap; int nos = 0, joins = 0;
    for (int i = 0; i < dl->n; i++) { Obj *o = dl->v[i]; if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->off || o->alpha == 0 || o->ter || o->gas || o->m3->model->cave || o->m3->model->nv < 3) continue;
        M3 *m = o->m3; if (m->model->rad <= 0) { double r2 = 0; for (int v = 0; v < m->model->nv; v++) r2 = fmax(r2, dot3(m->model->v[v], m->model->v[v])); m->model->rad = sqrt(r2); }   /* 반지름이 없는 모델 (기본 도형 등) */
        double s3[3] = {o->scale[0], o->scale[1], m->sz}, P[3] = {o->pos[0], o->pos[1], m->z}, R = m->model->rad * fmax(fabs(s3[0]), fmax(fabs(s3[1]), fabs(s3[2])));
        int in = 1; for (int q = 0; q < 3; q++) if (P[q] + R < lo[q] || P[q] - R > hi[q]) in = 0; if (!in) continue;
        double h[10] = {P[0], P[1], P[2], s3[0], s3[1], s3[2], m->rot[0], m->rot[1], m->rot[2], (double)(size_t)m->model};
        unsigned hh = 2166136261u; const unsigned char *b = (const unsigned char *)h; for (size_t q = 0; q < sizeof h; q++) hh = (hh ^ b[q]) * 16777619u;
        int nowMs = (int)(long long)perf_now(); if (hh != m->rtH) { m->rtH = hh; m->rtStill = nowMs; }
        int mov = nowMs - m->rtStill < RT_STILL;
        if (mov && m->rtIn) { double c[3] = {m->rtS[0], m->rtS[1], m->rtS[2]}; rtEvent(c, m->rtS[3]); m->rtIn = 0; joins--; }   /* 멈춘 무리에서 나감 */
        if (!mov && !m->rtIn) { rtEvent(P, R * 1.01 + 1e-6); m->rtIn = 1; for (int q = 0; q < 3; q++) m->rtS[q] = (float)P[q]; m->rtS[3] = (float)(R * 1.01 + 1e-6); joins++; }   /* 들어옴 */
        if (mov) {   /* 움직이는 중: 따로 (이 프레임 삼각형) */
            Model3 *md = m->model; if (nRDY == capRDY) { capRDY = capRDY ? capRDY * 2 : 32; RDY = jb_realloc(RDY, sizeof(RDy) * capRDY); }
            RDy *y = &RDY[nRDY++]; memcpy(y->c, P, sizeof y->c); y->r = R * 1.01 + 1e-6; y->t0 = nRDT;
            {   /* 움직이는 범위: 지난 프레임 이동으로 앞을 내다봐 공 하나 · 벗어날 때만 다시 (그동안 그림자 꼭짓점 목록을 그대로 씀) */
                double v[3] = {P[0] - m->swP[0], P[1] - m->swP[1], P[2] - m->swP[2]}, sp = sqrt(dot3(v, v)); if (m->swR <= 0 || sp > R + 2) sp = 0, v[0] = v[1] = v[2] = 0;   /* 처음 · 순간이동은 속도 없음 */
                memcpy(m->swP, P, sizeof m->swP);
                double e[3] = {P[0] - m->swC[0], P[1] - m->swC[1], P[2] - m->swC[2]};
                if (m->swR <= 0 || sqrt(dot3(e, e)) + R * 1.01 > m->swR) {   /* 벗어남: 앞으로 갈 공 (이동 × 6 프레임 앞) 과 지금까지의 범위를 합쳐 키움 — 왔다갔다 하는 움직임은 곧 범위 안에 머묾 · 너무 커지면 (24 넘게) 새로 */
                    double nc[3], nr = R * 1.05 + fmin(sp * 12, R + 4) + 0.3; for (int q = 0; q < 3; q++) nc[q] = P[q] + v[q] * 6;
                    if (m->swR > 0) { double dd[3] = {nc[0] - m->swC[0], nc[1] - m->swC[1], nc[2] - m->swC[2]}, dl = sqrt(dot3(dd, dd));
                        if (dl + nr > m->swR) { double ur = (dl + nr + m->swR) / 2; if (ur <= 3 * R + 6) { double f = dl > 1e-12 ? (ur - m->swR) / dl : 0; for (int q = 0; q < 3; q++) nc[q] = m->swC[q] + dd[q] * f; nr = ur; } } else { memcpy(nc, m->swC, sizeof nc); nr = m->swR; } }
                    memcpy(m->swC, nc, sizeof nc); m->swR = nr; m->swG++; }
                memcpy(y->sc, m->swC, sizeof y->sc); y->sr = m->swR; DYNGEN = (DYNGEN ^ (unsigned)(size_t)m ^ m->swG * 2654435761u) * 16777619u; }
            double D = M_PI / 180, cx = cos(m->rot[0] * D), sx = sin(m->rot[0] * D), cy = cos(m->rot[1] * D), sy = sin(m->rot[1] * D), cz = cos(m->rot[2] * D), sz = sin(m->rot[2] * D);
            static double (*DV)[3]; static int dvCap; if (md->nv > dvCap) { dvCap = md->nv + 256; DV = jb_realloc(DV, sizeof(double) * 3 * dvCap); }
            for (int v = 0; v < md->nv; v++) { double x = md->v[v][0] * s3[0], yy = md->v[v][1] * s3[1], z = md->v[v][2] * s3[2], t;
                t = x * cz - yy * sz; yy = x * sz + yy * cz; x = t; t = yy * cx - z * sx; z = yy * sx + z * cx; yy = t; t = x * cy + z * sy; z = -x * sy + z * cy; x = t;
                DV[v][0] = x + P[0]; DV[v][1] = yy + P[1]; DV[v][2] = z + P[2]; }
            for (int pp = 0; pp < md->np; pp++) { Part3 *pt = &md->p[pp]; for (int t = 0; t < pt->ntri; t++) { if (nRDT == capRDT) { capRDT = capRDT ? capRDT * 2 : 1024; RDT = jb_realloc(RDT, sizeof(RTri) * capRDT); }
                RTri *T = &RDT[nRDT++]; const double *A = DV[pt->t[t][0]], *B = DV[pt->t[t][1]], *C = DV[pt->t[t][2]]; for (int q = 0; q < 3; q++) { T->a[q] = (float)A[q]; T->e1[q] = (float)(B[q] - A[q]); T->e2[q] = (float)(C[q] - A[q]); } } }
            y->t1 = nRDT; continue; }
        key = (key ^ hh) * 16777619u;
        if (nos == osCap) { osCap = osCap ? osCap * 2 : 256; OS = jb_realloc(OS, sizeof(Obj *) * osCap); } OS[nos++] = o; }
    key ^= (unsigned)nos * 2246822519u;
    if (nos != RTprevNos + joins) RTFULL++;   /* 기록되지 않은 변화 (지워짐 · 빛 범위 밖으로) → 전부 다시 */
    RTprevNos = nos;
    SHKEY = (OLKEY * 31u) ^ (RTFULL * 0x9e3779b9u) ^ 0x5bd1e995u; if (!SHKEY) SHKEY = 1;
    if (key == RTKEY && RTn) return; RTKEY = key; RTn = 0;
    static double (*WV)[3]; static int wvCap;
    double blo[3] = {1e30, 1e30, 1e30}, bhi[3] = {-1e30, -1e30, -1e30};
    for (int k = 0; k < nos; k++) { Obj *o = OS[k]; M3 *m = o->m3; Model3 *md = m->model;
        if (md->nv > wvCap) { wvCap = md->nv + 1024; WV = jb_realloc(WV, sizeof(double) * 3 * wvCap); }
        double s3[3] = {o->scale[0], o->scale[1], m->sz}, D = M_PI / 180, cx = cos(m->rot[0] * D), sx = sin(m->rot[0] * D), cy = cos(m->rot[1] * D), sy = sin(m->rot[1] * D), cz = cos(m->rot[2] * D), sz = sin(m->rot[2] * D);
        for (int v = 0; v < md->nv; v++) { double x = md->v[v][0] * s3[0], y = md->v[v][1] * s3[1], z = md->v[v][2] * s3[2], t;
            t = x * cz - y * sz; y = x * sz + y * cz; x = t; t = y * cx - z * sx; z = y * sx + z * cx; y = t; t = x * cy + z * sy; z = -x * sy + z * cy; x = t;
            WV[v][0] = x + o->pos[0]; WV[v][1] = y + o->pos[1]; WV[v][2] = z + m->z; for (int q = 0; q < 3; q++) { blo[q] = fmin(blo[q], WV[v][q]); bhi[q] = fmax(bhi[q], WV[v][q]); } }
        for (int p = 0; p < md->np; p++) { Part3 *pt = &md->p[p]; for (int t = 0; t < pt->ntri; t++) rtAdd(WV[pt->t[t][0]], WV[pt->t[t][1]], WV[pt->t[t][2]]); } }
    if (!RTn) return;
    for (int q = 0; q < 3; q++) { blo[q] = fmax(blo[q], lo[q]) - 0.01; bhi[q] = fmin(bhi[q], hi[q]) + 0.01; if (bhi[q] <= blo[q]) bhi[q] = blo[q] + 0.02; }
    double ext = fmax(bhi[0] - blo[0], fmax(bhi[1] - blo[1], bhi[2] - blo[2]));
    RTh = fmax(ext / 64, cbrt((bhi[0] - blo[0]) * (bhi[1] - blo[1]) * (bhi[2] - blo[2]) / (RTn * 2.0 + 1)));   /* 칸 하나에 삼각형 몇 개 · 한 축 64 칸까지 */
    for (int q = 0; q < 3; q++) { RTo[q] = blo[q]; RTg[q] = (int)ceil((bhi[q] - blo[q]) / RTh); if (RTg[q] < 1) RTg[q] = 1; if (RTg[q] > 64) RTg[q] = 64; }
    RTnc = RTg[0] * RTg[1] * RTg[2]; RTcs = jb_realloc(RTcs, sizeof(int) * (RTnc + 1)); memset(RTcs, 0, sizeof(int) * (RTnc + 1));
    for (int pass = 0; pass < 2; pass++) {
        if (pass) { for (int c = 0; c < RTnc; c++) RTcs[c + 1] += RTcs[c]; RTnci = RTcs[RTnc]; if (RTnci > RTnciCap) { RTnciCap = RTnci + 4096; RTci = jb_realloc(RTci, sizeof(int) * RTnciCap); } }
        static int *fill; static int fillCap; if (pass) { if (RTnc > fillCap) { fillCap = RTnc + 256; fill = jb_realloc(fill, sizeof(int) * fillCap); } memcpy(fill, RTcs, sizeof(int) * RTnc); }
        for (int t = 0; t < RTn; t++) { RTri *T = &RTT[t]; int c0[3], c1[3];
            for (int q = 0; q < 3; q++) { double a = T->a[q], b = a + T->e1[q], c = a + T->e2[q], mn = fmin(a, fmin(b, c)), mx = fmax(a, fmax(b, c));
                c0[q] = (int)floor((mn - RTo[q]) / RTh); c1[q] = (int)floor((mx - RTo[q]) / RTh); if (c0[q] < 0) c0[q] = 0; if (c1[q] >= RTg[q]) c1[q] = RTg[q] - 1; if (c1[q] < c0[q]) goto next; }
            for (int k = c0[2]; k <= c1[2]; k++) for (int j = c0[1]; j <= c1[1]; j++) for (int i = c0[0]; i <= c1[0]; i++) { int c = i + RTg[0] * (j + RTg[1] * k); if (pass) RTci[fill[c]++] = t; else RTcs[c + 1]++; }
            next:; } }
    RTmb = jb_realloc(RTmb, sizeof(unsigned) * RTn); memset(RTmb, 0, sizeof(unsigned) * RTn); RTstamp = 0; RTgen++;
}
static int rtTri(const RTri *T, const double *o, const double *d, double tmin, double tmax) {   /* Möller–Trumbore */
    double p[3] = {d[1] * T->e2[2] - d[2] * T->e2[1], d[2] * T->e2[0] - d[0] * T->e2[2], d[0] * T->e2[1] - d[1] * T->e2[0]}, det = T->e1[0] * p[0] + T->e1[1] * p[1] + T->e1[2] * p[2];
    if (fabs(det) < 1e-12) return 0; double inv = 1 / det, s[3] = {o[0] - T->a[0], o[1] - T->a[1], o[2] - T->a[2]}, u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) * inv; if (u < 0 || u > 1) return 0;
    double q[3] = {s[1] * T->e1[2] - s[2] * T->e1[1], s[2] * T->e1[0] - s[0] * T->e1[2], s[0] * T->e1[1] - s[1] * T->e1[0]}, v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * inv; if (v < 0 || u + v > 1) return 0;
    double t = (T->e2[0] * q[0] + T->e2[1] * q[1] + T->e2[2] * q[2]) * inv; return t > tmin && t < tmax;
}
static JB_TLS unsigned *tlMb, tlSt, tlMbG; static JB_TLS int tlMbN;   /* 삼각형 우편함 = 스레드마다 (그림자 광선을 여러 스레드로) */
static int rtHit(const double *a, const double *b) {   /* a = 빛 (빛 둘레 0.3 안은 무시 · 횃불 모델 안의 빛) · b = 점 (끝 0.03 무시) */
    if (!RTn) return 0;
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L = sqrt(dot3(d, d)); if (L < 0.35) return 0; for (int q = 0; q < 3; q++) d[q] /= L;
    double t0 = 0.3, t1 = L - 0.03, ta = t0, tb = t1;   /* 격자 상자와 자름 */
    for (int q = 0; q < 3; q++) { double lo = RTo[q], hi = RTo[q] + RTg[q] * RTh;
        if (fabs(d[q]) < 1e-12) { if (a[q] < lo || a[q] > hi) return 0; continue; }
        double u = (lo - a[q]) / d[q], v = (hi - a[q]) / d[q]; if (u > v) { double w = u; u = v; v = w; } if (u > ta) ta = u; if (v < tb) tb = v; }
    if (ta > tb) return 0;
    if (tlMbN < RTn || tlMbG != RTgen) { tlMb = jb_realloc(tlMb, sizeof(unsigned) * (RTn ? RTn : 1)); memset(tlMb, 0, sizeof(unsigned) * (RTn ? RTn : 1)); tlMbN = RTn; tlMbG = RTgen; tlSt = 0; }
    if (++tlSt == 0) { memset(tlMb, 0, sizeof(unsigned) * RTn); tlSt = 1; }
    unsigned *mb = tlMb, stp = tlSt;
    double p[3]; int c[3], st[3]; double tM[3], tD[3];
    for (int q = 0; q < 3; q++) { p[q] = a[q] + d[q] * (ta + 1e-9); c[q] = (int)floor((p[q] - RTo[q]) / RTh); if (c[q] < 0) c[q] = 0; if (c[q] >= RTg[q]) c[q] = RTg[q] - 1;
        st[q] = d[q] > 0 ? 1 : -1; double nb = RTo[q] + (c[q] + (d[q] > 0)) * RTh; tM[q] = fabs(d[q]) < 1e-12 ? 1e30 : (nb - a[q]) / d[q]; tD[q] = fabs(d[q]) < 1e-12 ? 1e30 : RTh / fabs(d[q]); }
    for (int guard = 0; guard < 512; guard++) {
        int cell = c[0] + RTg[0] * (c[1] + RTg[1] * c[2]);
        for (int k = RTcs[cell]; k < RTcs[cell + 1]; k++) { int t = RTci[k]; if (mb[t] == stp) continue; mb[t] = stp; if (rtTri(&RTT[t], a, d, t0, t1)) return 1; }
        int ax = tM[0] < tM[1] ? (tM[0] < tM[2] ? 0 : 2) : (tM[1] < tM[2] ? 1 : 2); if (tM[ax] > tb) break;
        c[ax] += st[ax]; if (c[ax] < 0 || c[ax] >= RTg[ax]) break; tM[ax] += tD[ax];
    }
    return 0;
}
static int rtDyn(const double *a, const double *b) {   /* 움직이는 가리개: 선분 a (빛) → b 가 공 둘레에 닿을 때만 삼각형 */
    if (!nRDY) return 0;
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L = sqrt(dot3(d, d)); if (L < 0.35) return 0; for (int q = 0; q < 3; q++) d[q] /= L;
    for (int k = 0; k < nRDY; k++) { const RDy *y = &RDY[k]; double e[3] = {y->c[0] - a[0], y->c[1] - a[1], y->c[2] - a[2]}, t = dot3(e, d); if (t < -y->r || t > L + y->r) continue;
        double c2 = dot3(e, e) - t * t; if (c2 > y->r * y->r) continue;
        for (int i = y->t0; i < y->t1; i++) if (rtTri(&RDT[i], a, d, 0.3, L - 0.03)) return 1; }
    return 0;
}
static inline float opxVb(const unsigned long long *bits, int v, int L, const double *w) {   /* 꼭짓점 v 의 빛 L 보임 = 캐시 (멈춘 것) && 움직이는 가리개 없음 */
    if (!((bits[v] >> L) & 1)) return 0;
    if (nRDY && DYNON) { double a[3], d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, l = sqrt(dot3(d, d)) + 1e-12; for (int q = 0; q < 3; q++) a[q] = w[q] + d[q] / l * 0.08; if (rtDyn(OLV[L].p, a)) return 0; }
    return 1;
}
static int opxShadow(const OLx *L, const double *p) {   /* 1 = 그림자 */
    if (nCAVES && cave_blocked(L->p, p)) return 1;
    for (int t = 0; t < nTERS; t++) { Terra *T = TERS[t]; if (T && T->o && !T->o->dead && ter_occluded(T, L->p, p)) return 1; }
    return rtHit(L->p, p);
}
static void m3vn(Model3 *md) {   /* 꼭짓점 법선 (면 법선 평균 · 한 번) */
    if (md->vn) return; md->vn = jb_calloc(sizeof(float) * 3 * (md->nv ? md->nv : 1));
    for (int pp = 0; pp < md->np; pp++) { Part3 *pt = &md->p[pp]; if (!pt->nrm) continue; for (int t = 0; t < pt->ntri; t++) for (int e = 0; e < 3; e++) for (int q = 0; q < 3; q++) md->vn[pt->t[t][e]][q] += pt->nrm[t][e * 3 + q]; }
    for (int v = 0; v < md->nv; v++) { double l = sqrt((double)md->vn[v][0] * md->vn[v][0] + (double)md->vn[v][1] * md->vn[v][1] + (double)md->vn[v][2] * md->vn[v][2]); if (l > 1e-9) for (int q = 0; q < 3; q++) md->vn[v][q] = (float)(md->vn[v][q] / l); }
}
static void m3uq(Model3 *md) {   /* 같은 자리 꼭짓점 묶기 (동굴 조각처럼 삼각형마다 꼭짓점을 따로 둔 모델 · 광선을 자리마다 한 번) */
    if (md->uq) return; int n = md->nv; md->uq = jb_alloc(sizeof(int) * (n ? n : 1)); md->uqS = jb_calloc(sizeof(int) * (n + 1)); md->uqL = jb_alloc(sizeof(int) * (n ? n : 1));
    int cap = 64; while (cap < n * 2) cap <<= 1; int *ht = jb_alloc(sizeof(int) * cap); for (int i = 0; i < cap; i++) ht[i] = -1;
    double sc = md->rad > 0 ? 1e5 / md->rad : 1e5;
    for (int v = 0; v < n; v++) { long long kx = llround(md->v[v][0] * sc), ky = llround(md->v[v][1] * sc), kz = llround(md->v[v][2] * sc);
        unsigned long long h = ((unsigned long long)kx * 73856093ull) ^ ((unsigned long long)ky * 19349663ull) ^ ((unsigned long long)kz * 83492791ull); unsigned q = (unsigned)(h ^ h >> 29) & (cap - 1);
        int r = v; while (ht[q] >= 0) { int u = ht[q]; if (llround(md->v[u][0] * sc) == kx && llround(md->v[u][1] * sc) == ky && llround(md->v[u][2] * sc) == kz) { r = u; break; } q = (q + 1) & (cap - 1); }
        if (r == v) ht[q] = v; md->uq[v] = r; md->uqS[r + 1]++; }
    free(ht);
    for (int v = 0; v < n; v++) md->uqS[v + 1] += md->uqS[v];
    int *at = jb_alloc(sizeof(int) * (n ? n : 1)); memcpy(at, md->uqS, sizeof(int) * (n ? n : 1)); for (int v = 0; v < n; v++) md->uqL[at[md->uq[v]]++] = v; free(at);   /* 무리 = uqL[uqS[r] .. uqS[r + 1]) (대표 r 이 첫째) */
}
static void opxVisGrp(const Model3 *md, int r, double (*W)[3], const double *s, int useN, unsigned long long *out) {   /* 대표 r 의 무리: 빛마다 광선 한 번 (무리 중 하나라도 빛을 향할 때만) · 꼭짓점마다 자기 법선으로 거름 */
    const int *g = md->uqL + md->uqS[r]; int ng = md->uqS[r + 1] - md->uqS[r]; const double *w = W[r];
    for (int k = 0; k < ng; k++) out[g[k]] = 0;
    for (int L = 0; L < nOLV; L++) { double d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, dd = dot3(d, d); if (dd > OLV[L].r2) continue;
        unsigned long long face = 0; int anyF = 0;   /* face 비트 = 무리 안 k 번째가 빛을 향함 (64 개까지 · 넘으면 모두) */
        for (int k = 0; k < ng; k++) { int v = g[k]; int f = !useN || d[0] * md->vn[v][0] / s[0] + d[1] * md->vn[v][1] / s[1] + d[2] * md->vn[v][2] / s[2] > 0; if (f) { anyF = 1; if (k < 64) face |= 1ull << k; } }
        if (!anyF) continue;
        double dl = sqrt(dd), a[3]; for (int q = 0; q < 3; q++) a[q] = w[q] + d[q] / (dl + 1e-12) * 0.08;
        if (opxShadow(&OLV[L], a)) continue;
        for (int k = 0; k < ng; k++) if (k >= 64 || (face >> k & 1)) out[g[k]] |= 1ull << L; }
}
typedef struct { const Model3 *md; double (*W)[3]; const double *s; int useN; unsigned long long *out; } VGx;
#define VG_S 256   /* 대표를 VG_S 갈래로 엇갈려 나눔 (광선 비용이 고르지 않아서) */
static void vgRun(void *cx, int b0, int b1) { VGx *X = cx; const Model3 *md = X->md;
    for (int b = b0; b < b1; b++) for (int v = b; v < md->nv; v += VG_S) if (md->uq[v] == v) opxVisGrp(md, v, X->W, X->s, X->useN, X->out); }
static void opxVisAll(Model3 *md, double (*W)[3], const double *s, int useN, unsigned long long *out) {   /* 모델 전체 보임 비트 · 꼭짓점이 많으면 일꾼 스레드로 */
    if (useN) m3vn(md); m3uq(md); VGx X = {md, W, s, useN, out};
    if (md->nv * nOLV < 400) vgRun(&X, 0, VG_S); else jb_pfor(VG_S, vgRun, &X, 1);
}
static void opxVisPtN(const double *w, const float *vn, float *vis) {   /* 부드러운 모델: 빛을 등진 꼭짓점 (n·l ≤ 0 → 어차피 빛 0) 은 광선 없이 0 */
    for (int L = 0; L < nOLV; L++) { double d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, dd = dot3(d, d); if (dd > OLV[L].r2 || d[0] * vn[0] + d[1] * vn[1] + d[2] * vn[2] <= 0) { vis[L] = 0; continue; }
        double dl = sqrt(dd), a[3]; for (int q = 0; q < 3; q++) a[q] = w[q] + d[q] / (dl + 1e-12) * 0.08;
        vis[L] = opxShadow(&OLV[L], a) ? 0 : 1; }
}
static void opxVisPt(const double *w, const double *n, float *vis) {   /* 점 하나의 빛마다 보임 (0 · 1) · n = 띄울 방향 (없으면 빛 쪽으로) */
    for (int L = 0; L < nOLV; L++) { double d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, dd = dot3(d, d); if (dd > OLV[L].r2) { vis[L] = 0; continue; }
        double dl = sqrt(dd), a[3]; for (int q = 0; q < 3; q++) a[q] = w[q] + (n ? n[q] * 0.08 : d[q] / (dl + 1e-12) * 0.08);
        vis[L] = opxShadow(&OLV[L], a) ? 0 : 1; }   /* 멈춘 가리개만 (움직이는 것은 opxVb 에서) */
}
static void opxTerVis(const Terra *T, int q, const double *w, const double *n, float *vis) {   /* 지형 꼭짓점: 빛 보임 캐시 (꼭짓점마다 열쇠 · 닿는 거리 안만 셈) */
    static struct { const Terra *T; unsigned long long *m; unsigned *k, *e; size_t n; } C[8]; int c = -1; size_t N = (size_t)T->nx * T->nz;
    for (int i = 0; i < 8; i++) if (C[i].T == T && C[i].n == N) { c = i; break; }
    if (c < 0) { for (int i = 0; i < 8; i++) if (!C[i].T || C[i].n != (size_t)C[i].T->nx * C[i].T->nz) { c = i; break; } if (c < 0) c = 0;
        free(C[c].m); free(C[c].k); free(C[c].e); C[c].T = T; C[c].n = N; C[c].m = jb_alloc(sizeof(unsigned long long) * N); C[c].k = jb_calloc(sizeof(unsigned) * N); C[c].e = jb_calloc(sizeof(unsigned) * N); }
    int redo = C[c].k[q] != SHKEY;
    if (!redo && C[c].e[q] != REVN) { for (int L = 0; L < nOLV && !redo; L++) if (rtEvHits(C[c].e[q], OLV[L].p, w)) redo = 1; if (!redo) C[c].e[q] = REVN; }
    if (redo) { C[c].e[q] = REVN; opxVisPt(w, n, vis); unsigned long long b = 0; for (int L = 0; L < nOLV; L++) if (vis[L] > 0) b |= 1ull << L; C[c].m[q] = b; C[c].k[q] = SHKEY; }
    for (int L = 0; L < nOLV; L++) vis[L] = opxVb(&C[c].m[q], 0, L, w);
}
static void fracFaces(Obj *o, const Soft *sf, const XF3 *xf, int ground, int nLO, Obj **LO) {
    int N0 = softN(sf, 0), N1 = softN(sf, 1), st[3] = {1, N0, N0 * N1}; const int *na = sf->na; int r, g, b; hexRGB(ocol(o), &r, &g, &b);
    int al = o->alpha >= 0 ? o->alpha : 255;
    for (int i = 0; i < sf->nn; i++) {
        int k[3] = {i % N0, (i / N0) % N1, i / (N0 * N1)};
        for (int ax = 0; ax < 3; ax++) {
            if (k[ax] >= na[ax]) continue; int j = i + st[ax], ci = sf->comp[i], cj = sf->comp[j]; if (ci == cj) continue;
            if (sf->cgone && (sf->cgone[ci] || sf->cgone[cj])) continue;   /* 사라진 조각의 안쪽 면도 뺌 (남은 쪽에 틈은 보이지 않게) */
            int b1 = (ax + 1) % 3, b2 = (ax + 2) % 3; double q[4][3];
            static const int SG[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            for (int c = 0; c < 4; c++) {
                q[c][ax] = (k[ax] + 0.5) / na[ax];
                q[c][b1] = fmin(1, fmax(0, (k[b1] + 0.5 * SG[c][0]) / na[b1])); q[c][b2] = fmin(1, fmax(0, (k[b2] + 0.5 * SG[c][1]) / na[b2]));
            }
            double WA[4][3], CA[4][3], WB[4][3], CB[4][3], x[3], gap = 0;
            for (int c = 0; c < 4; c++) {
                softLatP(sf, q[c], ci, x); xf3(xf, x[0], x[1], x[2], WA[c], CA[c]);
                softLatP(sf, q[c], cj, x); xf3(xf, x[0], x[1], x[2], WB[c], CB[c]);
                double d[3] = {WA[c][0] - WB[c][0], WA[c][1] - WB[c][1], WA[c][2] - WB[c][2]}; gap = fmax(gap, dot3(d, d));
            }
            double cell = fabs(xf->s[ax]) * sf->ext[ax] / na[ax];
            if (gap < (0.04 * cell) * (0.04 * cell)) continue;   /* 아직 붙어 있음 = 다른 조각이 가림 */
            for (int side = 0; side < 2; side++) {
                double (*Wq)[3] = side ? WB : WA, (*Cq)[3] = side ? CB : CA, np_[3], Wn[3], Cn[3], qn[3];
                int node = side ? j : i, cc = side ? cj : ci; for (int a = 0; a < 3; a++) qn[a] = (double)((node / st[a]) % softN(sf, a)) / na[a];
                softLatP(sf, qn, cc, np_); xf3(xf, np_[0], np_[1], np_[2], Wn, Cn);
                double ctr[3] = {0, 0, 0}; for (int c = 0; c < 4; c++) for (int a = 0; a < 3; a++) ctr[a] += Wq[c][a] / 4;
                double out[3] = {ctr[0] - Wn[0], ctr[1] - Wn[1], ctr[2] - Wn[2]};   /* 바깥 = 마디에서 면 쪽 */
                for (int t = 0; t < 2; t++) {
                    int ia = 0, ib = t ? 2 : 1, ic = t ? 3 : 2;
                    double e1[3], e2[3], nn[3]; for (int a = 0; a < 3; a++) { e1[a] = Wq[ib][a] - Wq[ia][a]; e2[a] = Wq[ic][a] - Wq[ia][a]; }
                    cross3(e1, e2, nn); if (dot3(nn, nn) < 1e-24) continue; norm3(nn);
                    if (dot3(nn, out) < 0) { int s_ = ib; ib = ic; ic = s_; for (int a = 0; a < 3; a++) nn[a] = -nn[a]; }
                    double toE[3] = {C3E[0] - Wq[ia][0], C3E[1] - Wq[ia][1], C3E[2] - Wq[ia][2]};
                    if (dot3(nn, toE) <= 0) continue;   /* 뒷면 */
                    if (OJE_EXR > 0 && triDist2(C3E, Wq[ia], Wq[ib], Wq[ic]) > 4 * OJE_EXR * OJE_EXR) continue;
                    if (OJE_RMODE) {
                        if (OJE_RDIST > 0 && triDist2(C3E, Wq[ia], Wq[ib], Wq[ic]) > OJE_RDIST * OJE_RDIST) continue;
                        if (OJE_RMODE == 2) {
                            int ou = Cq[ia][2] < NEAR3 && Cq[ib][2] < NEAR3 && Cq[ic][2] < NEAR3;
                            for (int kk = 0; kk < 4 && !ou; kk++) ou = frPlane(kk, Cq[ia]) < 0 && frPlane(kk, Cq[ib]) < 0 && frPlane(kk, Cq[ic]) < 0;
                            if (ou) continue;
                        }
                    }
                    double lit = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)), lc[3] = {lit, lit, lit};
                    for (int L = 0; L < nLO; L++) {
                        Obj *lo = LO[L]; if (lo == o) continue;
                        double d[3] = {lo->pos[0] - ctr[0], lo->pos[1] - ctr[1], lo->m3->z - ctr[2]}, dd = dot3(d, d), dl_ = sqrt(dd);
                        double f = dl_ < 1e-9 ? 1 : fmax(0, dot3(nn, d) / dl_); f *= lo->m3->lightK / (1 + dd / 16);
                        for (int qq = 0; qq < 3; qq++) lc[qq] += f * lo->m3->lightC[qq];
                    }
                    if (nOLV) opxAdd(ctr, nn, NULL, lc);
                    SDL_Color col = {(Uint8)fmin(255, r * 0.8 * lc[0]), (Uint8)fmin(255, g * 0.8 * lc[1]), (Uint8)fmin(255, b * 0.8 * lc[2]), (Uint8)al};
                    if (Cq[ia][2] > NEAR3 && Cq[ib][2] > NEAR3 && Cq[ic][2] > NEAR3) {
                        if (nH3 == capH3) { capH3 = capH3 ? capH3 * 2 : 256; H3 = jb_realloc(H3, sizeof(Hit3) * capH3); }
                        Hit3 *ht = &H3[nH3++]; ht->face = NULL; ht->model = o; int ix[3] = {ia, ib, ic};
                        for (int qq = 0; qq < 3; qq++) { ht->x[qq] = (float)(C3W / 2 + C3f * Cq[ix[qq]][0] / Cq[ix[qq]][2]); ht->y[qq] = (float)(C3H / 2 - C3f * Cq[ix[qq]][1] / Cq[ix[qq]][2]); }
                        ht->depth = (float)((Cq[ia][2] + Cq[ib][2] + Cq[ic][2]) / 3); ht->lay = ground; ht->ymax = (float)fmax(Wq[ia][1], fmax(Wq[ib][1], Wq[ic][1]));
                    }
                    CV A, B, Cv; memcpy(A.c, Cq[ia], sizeof A.c); memcpy(B.c, Cq[ib], sizeof B.c); memcpy(Cv.c, Cq[ic], sizeof Cv.c); A.u = A.v = B.u = B.v = Cv.u = Cv.v = 0;
                    T3_YMAX = (float)fmax(Wq[ia][1], fmax(Wq[ib][1], Wq[ic][1])); T3_GROUND = ground;
                    triEmit(A, B, Cv, col, NULL, NULL);
                }
            }
        }
    }
}
/* SteamFunk 3D 기체: 보는 방향에 가장 가까운 축으로 칸 가운데마다 자른 층 — 층 안의 사각형 (이웃 칸 가운데 넷) 을 꼭짓점마다 투명도로 넣음 (먼 것부터는 3D 정렬이 함)
 *   층 하나의 투명도 = 1 − e^(−밀도 × 짙기 × 2 / 층 수) (상자를 꿰뚫어 보면 2D 와 비슷한 짙기 · 칸 크기와 상관없음) · 거의 빈 사각형은 건너뜀 */
/* 기체를 가리는 물체: 깊이 버퍼가 없어 기체 층을 단단한 물체와 깊이로 섞어 정렬하면 큰 면 (삼각형 하나 = 깊이 하나) 과 작은 기체 칸의 차례가
   어긋나 굴뚝이 대각선으로 반쪽만 덮이는 등 깨져 보였음 → 기체는 모든 물체 다음에 그리고, 칸 가운데에서 눈까지의 선분이 불투명한 모델 (돌린 상자 · 공은 타원체) 을
   지나면 그 칸을 투명하게 함 */
typedef struct { double M[3][3], P[3], lo[3], hi[3]; int ball; } Occ3;
static Occ3 *OCC; static int nOCC, capOCC;
static void occBuild(DrawList *dl) {
    nOCC = 0;
    for (int i = 0; i < dl->n; i++) {
        Obj *o = dl->v[i]; if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->gas || o->off || (o->alpha >= 0 && o->alpha < 255)) continue;
        Model3 *md = o->m3->model; M3 *m = o->m3; if (md->nv < 1) continue;
        double s[3] = {o->scale[0], o->scale[1], m->sz}; if (s[0] == 0 || s[1] == 0 || s[2] == 0) continue;
        if (nOCC >= capOCC) { capOCC = capOCC * 2 + 32; OCC = jb_realloc(OCC, sizeof(Occ3) * capOCC); }
        Occ3 *q = &OCC[nOCC++];
        for (int a = 0; a < 3; a++) { q->lo[a] = 1e30; q->hi[a] = -1e30; }
        for (int k = 0; k < md->nv; k++) for (int a = 0; a < 3; a++) { q->lo[a] = fmin(q->lo[a], md->v[k][a]); q->hi[a] = fmax(q->hi[a], md->v[k][a]); }
        if (o->soft) for (int a = 0; a < 3; a++) { double e = 0.08 * (q->hi[a] - q->lo[a]); q->lo[a] -= e; q->hi[a] += e; }   /* 말랑한 몸은 조금 부풂 */
        q->ball = md->name && !strcmp(md->name, "sphere");
        /* 그리기: 크기 → Z → X → Y → 위치 · 거꾸로 = (w − P) 를 Y⁻¹ → X⁻¹ → Z⁻¹ → ÷ 크기 */
        double rx = m->rot[0] * D2R, ry = m->rot[1] * D2R, rz = m->rot[2] * D2R, cx = cos(rx), sx = sin(rx), cy = cos(ry), sy = sin(ry), cz = cos(rz), sz = sin(rz);
        double Yi[3][3] = {{cy, 0, -sy}, {0, 1, 0}, {sy, 0, cy}}, Xi[3][3] = {{1, 0, 0}, {0, cx, sx}, {0, -sx, cx}}, Zi[3][3] = {{cz, sz, 0}, {-sz, cz, 0}, {0, 0, 1}}, T[3][3], U[3][3];
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) { T[r][c] = 0; for (int k = 0; k < 3; k++) T[r][c] += Xi[r][k] * Yi[k][c]; }
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) { U[r][c] = 0; for (int k = 0; k < 3; k++) U[r][c] += Zi[r][k] * T[k][c]; }
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) q->M[r][c] = U[r][c] / s[r];
        q->P[0] = o->pos[0]; q->P[1] = o->pos[1]; q->P[2] = m->z;
        /* 납작한 모델 (setPlane 같은 한 겹 면) 은 뒤에서 보면 그리지 않으므로 (뒷면) 가리지도 않음 — 바닥 아래에서 올려다보면 기체가 통째로 사라졌음 */
        for (int a = 0; a < 3; a++) if (q->hi[a] - q->lo[a] <= 1e-9 * (1 + fabs(q->hi[a]))) {
            double pe[3] = {C3E[0] - q->P[0], C3E[1] - q->P[1], C3E[2] - q->P[2]}, e = q->M[a][0] * pe[0] + q->M[a][1] * pe[1] + q->M[a][2] * pe[2];
            if (e < q->lo[a]) { nOCC--; break; }
        }
    }
}
/* 눈에서 dir 쪽으로 가는 반직선이 가리는 물체에 처음 닿는 거리 (없으면 tmax) · 눈이 안에 든 물체는 셈하지 않음 · OC = 이 기체에 걸칠 수 있는 것만 */
static int *OCI; static int nOCI, capOCI;
static double occT(const double *dir, double tmax) {
    for (int n = 0; n < nOCI; n++) {
        const Occ3 *q = &OCC[OCI[n]]; double a[3], d[3], pa[3] = {C3E[0] - q->P[0], C3E[1] - q->P[1], C3E[2] - q->P[2]};
        for (int r = 0; r < 3; r++) { a[r] = q->M[r][0] * pa[0] + q->M[r][1] * pa[1] + q->M[r][2] * pa[2]; d[r] = q->M[r][0] * dir[0] + q->M[r][1] * dir[1] + q->M[r][2] * dir[2]; }
        double t0 = -1e30, t1 = 1e30;
        if (q->ball) {   /* 상자에 꼭 맞는 타원체 → 단위 공 */
            double A = 0, B = 0, C = -1; int bad = 0;
            for (int r = 0; r < 3; r++) { double h = (q->hi[r] - q->lo[r]) / 2, c = (q->hi[r] + q->lo[r]) / 2; if (h <= 0) { bad = 1; break; } double p = (a[r] - c) / h, v = d[r] / h; A += v * v; B += 2 * p * v; C += p * p; }
            if (bad || A <= 0) continue;
            double D = B * B - 4 * A * C; if (D < 0) continue;
            double sq = sqrt(D); t0 = (-B - sq) / (2 * A); t1 = (-B + sq) / (2 * A);
        } else {
            int miss = 0;
            for (int r = 0; r < 3 && !miss; r++) {
                if (fabs(d[r]) < 1e-12) { if (a[r] < q->lo[r] || a[r] > q->hi[r]) miss = 1; continue; }
                double u0 = (q->lo[r] - a[r]) / d[r], u1 = (q->hi[r] - a[r]) / d[r]; if (u0 > u1) { double t = u0; u0 = u1; u1 = t; }
                if (u0 > t0) t0 = u0; if (u1 < t1) t1 = u1; if (t0 > t1) miss = 1;
            }
            if (miss) continue;
        }
        if (t0 > 0 && t0 < tmax) tmax = t0;   /* t0 <= 0 = 눈이 안에 있거나 뒤 */
    }
    return tmax;
}
/* SteamFunk 3D 기체 = 광선 진행 (ray marching): 화면에서 기체 상자가 덮는 곳만 낮은 해상도 (화소 P × P 마다 광선 하나) 로
   눈 → 상자 안을 반 칸 걸음으로 걸으며 밀도 · 뜨거움을 세 방향 선형 보간 (주변 칸과 섞음) 해 앞에서부터 쌓음 (부동소수로 쌓고 마지막에 한 번만 8 비트) →
   선형으로 늘려 물체 다음에 그림. 예전의 칸마다 층 하나 (꼭짓점 투명도 삼각형) 는 층 가장자리 · 옅은 곳의 8 비트 투명도가 계단처럼 보였음.
   가리는 물체 (불투명한 모델 · 돌린 상자 · 공) 에 닿으면 그 광선은 거기서 멈춤 · 구간을 반 칸 안팎의 같은 걸음으로 나눠 가운데에서 잼 */
/* 기체 광선 하나 (화면 sx, sy): out = 앞곱 r g b · 투명도 · 가리개에 막힘 (1/0) · 막힌 거리 */
typedef struct { const double *lo, *hi; double cs, invcs, h, soft, sig, sigH; int hot, N0, N1, N2, S1, S2, B0, B1, B2; const unsigned char *BK; const float *D, *TT; int c0[3], c1[3]; } GasRay;
static void gasRay(const GasRay *K, double sx, double sy, float *out) {
    out[0] = out[1] = out[2] = out[3] = out[4] = out[5] = 0;
    const double *lo = K->lo, *hi = K->hi; int N0 = K->N0, N1 = K->N1, N2 = K->N2, S1 = K->S1, S2 = K->S2, B0 = K->B0, B1 = K->B1, B2 = K->B2, hot = K->hot;
    double cx = sx - C3W / 2, cy = C3H / 2 - sy, dir[3];
    for (int a = 0; a < 3; a++) dir[a] = C3F[a] * C3f + C3R[a] * cx + C3U[a] * cy;
    double L = sqrt(dot3(dir, dir)); for (int a = 0; a < 3; a++) dir[a] /= L;
    double t0 = NEAR3, t1 = 1e30;   /* 상자와 만나는 구간 */
    for (int a = 0; a < 3; a++) {
        if (fabs(dir[a]) < 1e-12) { if (C3E[a] < lo[a] || C3E[a] > hi[a]) return; continue; }
        double u0 = (lo[a] - C3E[a]) / dir[a], u1 = (hi[a] - C3E[a]) / dir[a]; if (u0 > u1) { double t = u0; u0 = u1; u1 = t; }
        if (u0 > t0) t0 = u0; if (u1 < t1) t1 = u1; if (t0 >= t1) return;
    }
    double tStop = 1e30;   /* 가리는 물체에 닿은 거리 — 바로 앞 (0.35 칸) 만 살짝 옅게 (윤곽이 딱딱하지 않게) */
    if (nOCI) { double tt = occT(dir, t1); if (tt < t1) { t1 = tt; tStop = tt; out[4] = 1; out[5] = (float)tt; } if (t1 <= t0) return; }
    double Ar = 0, Cr = 0, Cg = 0, Cb = 0, h = K->h, soft = K->soft, invcs = K->invcs;
    int ns = (int)ceil((t1 - t0) / h); if (ns < 1) ns = 1; double hs = (t1 - t0) / ns;   /* 구간을 똑같이 나눠 가운데에서 잼 (얇은 곳도 걸음 수에 따라 띄엄띄엄하지 않게) */
    for (int si = 0; si < ns && Ar < 0.995; si++) {
        double t = t0 + (si + 0.5) * hs;
        double gx = (C3E[0] + dir[0] * t - lo[0]) * invcs - 0.5, gy = (C3E[1] + dir[1] * t - lo[1]) * invcs - 0.5, gz = (C3E[2] + dir[2] * t - lo[2]) * invcs - 0.5;
        if (gx < -0.5) gx = -0.5; if (gy < -0.5) gy = -0.5; if (gz < -0.5) gz = -0.5;
        int bi = (int)(gx + 0.5) >> 2, bj = (int)(gy + 0.5) >> 2, bk = (int)(gz + 0.5) >> 2;
        if (bi >= B0) bi = B0 - 1; if (bj >= B1) bj = B1 - 1; if (bk >= B2) bk = B2 - 1;
        if (!K->BK[bi + B0 * (bj + B1 * bk)]) continue;
        int i0 = (int)floor(gx), j0 = (int)floor(gy), k0 = (int)floor(gz); double fx = gx - i0, fy = gy - j0, fz = gz - k0;
        if (i0 < 0) { i0 = 0; fx = 0; } else if (i0 > N0 - 2) { i0 = N0 - 2; fx = fmin(1, gx - i0); }
        if (j0 < 0) { j0 = 0; fy = 0; } else if (j0 > N1 - 2) { j0 = N1 - 2; fy = fmin(1, gy - j0); }
        if (k0 < 0) { k0 = 0; fz = 0; } else if (k0 > N2 - 2) { k0 = N2 - 2; fz = fmin(1, gz - k0); }
        int c = i0 + S1 * j0 + S2 * k0;
        double ex = 1 - fx, ey = 1 - fy, ez = 1 - fz, w[8] = {ex * ey * ez, fx * ey * ez, ex * fy * ez, fx * fy * ez, ex * ey * fz, fx * ey * fz, ex * fy * fz, fx * fy * fz};
        int o8[8] = {c, c + 1, c + S1, c + S1 + 1, c + S2, c + S2 + 1, c + S2 + S1, c + S2 + S1 + 1};
        double dd = 0, TT8 = 0; for (int e = 0; e < 8; e++) { dd += w[e] * K->D[o8[e]]; if (hot) TT8 += w[e] * K->TT[o8[e]]; }
        double ext = dd * K->sig; if (hot && TT8 > 0.05) ext += K->sigH * fmin(1, TT8);
        if (ext <= 1e-6) continue;
        if (t > tStop - soft) { double x = (tStop - t) / soft; ext *= x * x; }
        double a = 1 - exp(-ext * hs); if (OJE_EXR > 0) a *= 1 - exFog(t);
        double hh = hot ? fmin(1, TT8 * 1.2) : 0, wgt = (1 - Ar) * a;
        Cr += wgt * (K->c0[0] + (K->c1[0] - K->c0[0]) * hh); Cg += wgt * (K->c0[1] + (K->c1[1] - K->c0[1]) * hh); Cb += wgt * (K->c0[2] + (K->c1[2] - K->c0[2]) * hh); Ar += wgt;
    }
    out[0] = (float)Cr; out[1] = (float)Cg; out[2] = (float)Cb; out[3] = (float)Ar;
}
typedef struct { SDL_Texture *t; int w, h; float *buf; int cap; } GasRT;
static void gasDraw3(Obj *o) {
    Gas *g = o->gas; int N0 = g->N[0], N1 = g->N[1], N2 = g->N[2]; if (N0 < 2 || N1 < 2 || N2 < 2) return;
    double cs = g->cs, lo[3] = {g->lo[0], g->lo[1], g->lo[2]}, hi[3] = {lo[0] + N0 * cs, lo[1] + N1 * cs, lo[2] + N2 * cs};
    /* 화면에서 상자가 덮는 곳 */
    double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30, zfar = 0; int behind = 0;
    for (int k = 0; k < 8; k++) {
        double W[3] = {k & 1 ? hi[0] : lo[0], k & 2 ? hi[1] : lo[1], k & 4 ? hi[2] : lo[2]}, d[3] = {W[0] - C3E[0], W[1] - C3E[1], W[2] - C3E[2]};
        double cx = dot3(d, C3R), cy = dot3(d, C3U), cz = dot3(d, C3F); if (cz > zfar) zfar = cz;
        if (cz < NEAR3) { behind = 1; continue; }
        double sx = C3W / 2 + C3f * cx / cz, sy = C3H / 2 - C3f * cy / cz;
        x0 = fmin(x0, sx); x1 = fmax(x1, sx); y0 = fmin(y0, sy); y1 = fmax(y1, sy);
    }
    if (zfar < NEAR3) return;
    if (behind) { x0 = 0; y0 = 0; x1 = C3W; y1 = C3H; }
    x0 = fmax(0, floor(x0)); y0 = fmax(0, floor(y0)); x1 = fmin(C3W, ceil(x1)); y1 = fmin(C3H, ceil(y1));
    if (x1 - x0 < 1 || y1 - y0 < 1) return;
    double area = (x1 - x0) * (y1 - y0); int P = (int)ceil(sqrt(area / 9000.0)); if (P < 3) P = 3;   /* 광선 ≤ 약 9천 (기체는 흐릿해 낮은 해상도를 늘려도 티가 안 남) */
    int bw = (int)ceil((x1 - x0) / P) + 1, bh = (int)ceil((y1 - y0) / P) + 1;
    /* 이 기체에 걸칠 수 있는 가리개만 (카메라 공간 둘레 구 · 상자보다 멀면 뺌) */
    nOCI = 0;
    for (int i = 0; i < nOCC; i++) {
        const Occ3 *q = &OCC[i]; double c[3], r = 0;
        for (int a = 0; a < 3; a++) c[a] = (q->lo[a] + q->hi[a]) / 2;
        /* 둘레 구: 모델 공간 상자 반대각선 × 크기 (M 의 역 = 크기 · 회전) — 세계 반지름은 상자 모서리를 세계로 보낸 것의 최대 */
        double Mi[3][3], det = q->M[0][0] * (q->M[1][1] * q->M[2][2] - q->M[1][2] * q->M[2][1]) - q->M[0][1] * (q->M[1][0] * q->M[2][2] - q->M[1][2] * q->M[2][0]) + q->M[0][2] * (q->M[1][0] * q->M[2][1] - q->M[1][1] * q->M[2][0]);
        if (fabs(det) < 1e-18) continue;
        Mi[0][0] = (q->M[1][1] * q->M[2][2] - q->M[1][2] * q->M[2][1]) / det; Mi[0][1] = (q->M[0][2] * q->M[2][1] - q->M[0][1] * q->M[2][2]) / det; Mi[0][2] = (q->M[0][1] * q->M[1][2] - q->M[0][2] * q->M[1][1]) / det;
        Mi[1][0] = (q->M[1][2] * q->M[2][0] - q->M[1][0] * q->M[2][2]) / det; Mi[1][1] = (q->M[0][0] * q->M[2][2] - q->M[0][2] * q->M[2][0]) / det; Mi[1][2] = (q->M[0][2] * q->M[1][0] - q->M[0][0] * q->M[1][2]) / det;
        Mi[2][0] = (q->M[1][0] * q->M[2][1] - q->M[1][1] * q->M[2][0]) / det; Mi[2][1] = (q->M[0][1] * q->M[2][0] - q->M[0][0] * q->M[2][1]) / det; Mi[2][2] = (q->M[0][0] * q->M[1][1] - q->M[0][1] * q->M[1][0]) / det;
        double wc[3]; for (int a = 0; a < 3; a++) wc[a] = q->P[a] + Mi[a][0] * c[0] + Mi[a][1] * c[1] + Mi[a][2] * c[2];
        for (int k = 0; k < 8; k++) { double e[3] = {(k & 1 ? q->hi[0] : q->lo[0]) - c[0], (k & 2 ? q->hi[1] : q->lo[1]) - c[1], (k & 4 ? q->hi[2] : q->lo[2]) - c[2]}, w[3];
            for (int a = 0; a < 3; a++) w[a] = Mi[a][0] * e[0] + Mi[a][1] * e[1] + Mi[a][2] * e[2]; r = fmax(r, sqrt(dot3(w, w))); }
        double d[3] = {wc[0] - C3E[0], wc[1] - C3E[1], wc[2] - C3E[2]}, cz = dot3(d, C3F);
        if (cz - r > zfar) continue;   /* 상자보다 멂 */
        if (cz - r > NEAR3) {   /* 화면에서 기체 칸과 겹치지 않으면 뺌 */
            double sx = C3W / 2 + C3f * dot3(d, C3R) / cz, sy = C3H / 2 - C3f * dot3(d, C3U) / cz, sr = r * C3f / (cz - r);
            if (sx + sr < x0 || sx - sr > x1 || sy + sr < y0 || sy - sr > y1) continue;
        }
        if (nOCI >= capOCI) { capOCI = capOCI * 2 + 32; OCI = jb_realloc(OCI, sizeof(int) * capOCI); }
        OCI[nOCI++] = i;
    }
    /* 빈 곳 건너뛰기: 4 × 4 × 4 칸 덩어리마다 보이는 것이 있는지 */
    int B0 = (N0 + 3) >> 2, B1 = (N1 + 3) >> 2, B2 = (N2 + 3) >> 2, nB = B0 * B1 * B2, n = N0 * N1 * N2;
    static unsigned char *BK; static int capBK; if (nB > capBK) { capBK = nB; BK = jb_realloc(BK, capBK); }
    memset(BK, 0, nB);
    int hot = g->hasHot, S1 = N0, S2 = N0 * N1;
    /* 그리기용 밀도 · 뜨거움 = 세 축으로 [1 2 1] 흐림 (칸 무늬가 보이지 않게) × 상자 면 가까이에서 0 으로 (상자 경계가 곧은 선 · 네모로 잘려 보이지 않게) */
    static float *RD, *RT2, *TMP; static int capR; if (n > capR) { capR = n; RD = jb_realloc(RD, sizeof(float) * n); RT2 = jb_realloc(RT2, sizeof(float) * n); TMP = jb_realloc(TMP, sizeof(float) * n); }
    {
        /* 몸에 막힌 칸은 밀도 0 이라 보간하면 물체 앞 한 칸이 비어 물체 둘레에 곧은 껍질 (결계) 처럼 보였음 → 막힌 칸을 둘레 열린 칸의 평균으로 채운 사본을 흐림 */
        const float *src[2] = {g->d, g->T};
        if (g->sol) {
            static float *FD, *FT; static int capF; if (n > capF) { capF = n; FD = jb_realloc(FD, sizeof(float) * n); FT = jb_realloc(FT, sizeof(float) * n); }
            memcpy(FD, g->d, sizeof(float) * n); if (hot) memcpy(FT, g->T, sizeof(float) * n);
            int NN0[3] = {N0, N1, N2}, SS0[3] = {1, S1, S2};
            for (int c = 0; c < n; c++) if (g->sol[c]) {
                int cc[3] = {c % N0, (c / N0) % N1, c / S2}; float sd = 0, sT = 0; int m = 0;
                for (int e = 0; e < 6; e++) { int a = e >> 1, sg = (e & 1) ? 1 : -1; if (cc[a] + sg < 0 || cc[a] + sg >= NN0[a]) continue; int q = c + sg * SS0[a]; if (g->sol[q]) continue; sd += g->d[q]; sT += g->T[q]; m++; }
                FD[c] = m ? sd / m : 0; if (hot) FT[c] = m ? sT / m : 0;
            }
            src[0] = FD; src[1] = FT;
        }
        float *dst[2] = {RD, RT2}; int NN[3] = {N0, N1, N2}, SS[3] = {1, S1, S2};
        for (int f = 0; f < (hot ? 2 : 1); f++) {
            const float *in = src[f]; float *outs[3] = {TMP, dst[f], TMP};   /* x: 원본 → TMP · y: TMP → 결과 · z: 결과 → TMP → 결과 */
            for (int a = 0; a < 3; a++) {
                float *out = outs[a]; int S = SS[a], NA = NN[a];
                for (int c = 0; c < n; c++) { int ia = (c / S) % NA; float l = ia > 0 ? in[c - S] : in[c], r = ia + 1 < NA ? in[c + S] : in[c]; out[c] = 0.25f * l + 0.5f * in[c] + 0.25f * r; }
                in = out;
            }
            memcpy(dst[f], TMP, sizeof(float) * n);
        }
        double fade = 2.0;   /* 칸 */
        for (int c = 0; c < n; c++) {
            int i = c % N0, j = (c / N0) % N1, k = c / S2; double m = 1;
            int e[3] = {i < N0 - 1 - i ? i : N0 - 1 - i, j < N1 - 1 - j ? j : N1 - 1 - j, k < N2 - 1 - k ? k : N2 - 1 - k};
            for (int a = 0; a < 3; a++) if (e[a] < fade) { double x = (e[a] + 0.5) / (fade + 0.5); m *= x * x * (3 - 2 * x); }
            RD[c] *= (float)m; if (hot) RT2[c] *= (float)m;
        }
    }
    const float *D = RD, *TT = RT2;
    for (int c = 0; c < n; c++) if (D[c] > 1e-4f || (hot && TT[c] > 0.05f)) {
        int i = c % N0, j = (c / N0) % N1, k = c / S2;
        /* 보간은 옆 칸까지 번지므로 둘레 덩어리도 */
        for (int dk = -1; dk <= 1; dk++) for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++) {
            int a = (i + di) >> 2, b = (j + dj) >> 2, e = (k + dk) >> 2; if (i + di < 0 || j + dj < 0 || k + dk < 0 || a >= B0 || b >= B1 || e >= B2) continue;
            BK[a + B0 * (b + B1 * e)] = 1;
        }
    }
    int r0, g0, b0, r1, g1, b1; hexRGB(g->color, &r0, &g0, &b0); if (hot) hexRGB(g->hot, &r1, &g1, &b1); else { r1 = r0; g1 = g0; b1 = b0; }
    int ax = 0; for (int a = 1; a < 3; a++) if (fabs(C3F[a]) > fabs(C3F[ax])) ax = a;
    double depthAx = g->N[ax] * cs;   /* 예전과 같은 짙기: 보는 축 상자 두께를 지나면 광학 깊이 2 × 짙기 × 밀도 */
    double sigH = hot ? 0.35 * 8.0 / depthAx : 0;
    GasRay K = {lo, hi, cs, 1.0 / cs, cs * 0.9, cs * 0.35, g->opac * 2.0 / depthAx, sigH, hot, N0, N1, N2, S1, S2, B0, B1, B2, BK, D, TT, {r0, g0, b0}, {r1, g1, b1}};
    /* 1) 낮은 해상도: 텍셀마다 앞곱 색 (premultiplied) · 투명도 + 가리개에 막혔는지 · 막힌 거리 */
    static float *LF; static int capLF; if (bw * bh * 6 > capLF) { capLF = bw * bh * 6; LF = jb_realloc(LF, sizeof(float) * capLF); }
    int anyPix = 0;
    for (int py = 0; py < bh; py++) for (int px = 0; px < bw; px++) {
        float *f = LF + ((size_t)py * bw + px) * 6;
        gasRay(&K, x0 + (px + 0.5) * P, y0 + (py + 0.5) * P, f); if (f[3] > 1e-3f) anyPix = 1;
    }
    if (!anyPix) return;
    /* 2) 가리개 윤곽 (이웃 텍셀과 막힘 여부 · 막힌 거리가 다름) — 여기를 낮은 해상도로 늘리면 물체 둘레가 계단 · 네모 덩어리로 깨져 보였음 */
    static unsigned char *EG; static int capEG; if (bw * bh > capEG) { capEG = bw * bh; EG = jb_realloc(EG, capEG); }
    memset(EG, 0, bw * bh); int anyEdge = 0; double dT = cs * 1.5;
    for (int py = 0; py < bh; py++) for (int px = 0; px < bw; px++) {
        const float *f = LF + ((size_t)py * bw + px) * 6;
        for (int e = 0; e < 2; e++) { int nx = px + (e == 0), ny = py + (e == 1); if (nx >= bw || ny >= bh) continue;
            const float *q = LF + ((size_t)ny * bw + nx) * 6;
            if (fabsf(f[3] - q[3]) < 0.03f) continue;   /* 기체 짙기가 거의 같으면 (둘 다 빔 · 바닥처럼 매끈히 이어진 가리개) 늘려도 티 안 남 */
            if ((f[4] > 0) != (q[4] > 0) || (f[4] > 0 && fabs(f[5] - q[5]) > dT)) { EG[py * bw + px] = EG[ny * bw + nx] = 1; anyEdge = 1; } }
    }
    static GasRT RT;   /* 기체 여럿이면 차례로 다시 씀 (그리기 명령은 바로 나감) */
    int U = anyEdge ? (P + 2) / 4 : P; if (U < 1) U = 1;   /* 윤곽이 있으면 화소 U 마다 (P 3 → 1 · 16 → 4) · 없으면 예전처럼 낮은 해상도를 늘림 */
    int ow = anyEdge ? (int)ceil((x1 - x0) / U) : bw, oh = anyEdge ? (int)ceil((y1 - y0) / U) : bh;
    static unsigned char *PX; static int capPX; if (ow * oh * 4 > capPX) { capPX = ow * oh * 4; PX = jb_realloc(PX, capPX); }
    if (!anyEdge) {
        for (int i = 0; i < bw * bh; i++) { const float *f = LF + (size_t)i * 6; unsigned char *out = PX + (size_t)i * 4;
            if (f[3] < 1e-3f) { out[0] = out[1] = out[2] = out[3] = 0; continue; }
            out[0] = (unsigned char)fmin(255, f[0] / f[3] + 0.5); out[1] = (unsigned char)fmin(255, f[1] / f[3] + 0.5); out[2] = (unsigned char)fmin(255, f[2] / f[3] + 0.5); out[3] = (unsigned char)fmin(255, f[3] * 255 + 0.5); }
        /* 둘레 화소의 색을 이웃의 색으로 (투명한 화소가 검은색이라 늘릴 때 가장자리가 거뭇해지지 않게) */
        for (int py = 0; py < bh; py++) for (int px = 0; px < bw; px++) {
            unsigned char *q = PX + ((size_t)py * bw + px) * 4; if (q[3]) continue;
            for (int e = 0; e < 4; e++) { int nx = px + (e == 0) - (e == 1), ny = py + (e == 2) - (e == 3); if (nx < 0 || ny < 0 || nx >= bw || ny >= bh) continue;
                unsigned char *r = PX + ((size_t)ny * bw + nx) * 4; if (r[3]) { q[0] = r[0]; q[1] = r[1]; q[2] = r[2]; break; } }
        }
    } else {
        /* 3) 화소 U 마다: 둘레 텍셀 넷이 윤곽이 아니면 앞곱 색을 이중 선형 보간 · 윤곽이면 그 자리에서 광선을 다시 쏨 (윤곽 띠만이라 광선 수는 조금 늘어남) */
        static float *FO; static unsigned char *OF; static int capFO; if (ow * oh > capFO) { capFO = ow * oh; FO = jb_realloc(FO, sizeof(float) * 4 * capFO); OF = jb_realloc(OF, capFO); }
        /* 열 · 줄마다 둘레 텍셀 · 비율을 미리 (화소마다 floor · 나눗셈 없이) */
        static int *XI; static float *XF; static int capX; int mx = ow > oh ? ow : oh; if (mx > capX) { capX = mx; XI = jb_realloc(XI, sizeof(int) * 2 * capX); XF = jb_realloc(XF, sizeof(float) * 2 * capX); }
        int *YI = XI + capX; float *YF = XF + capX;
        for (int q = 0; q < 2; q++) { int n2 = q ? oh : ow, nb = q ? bh : bw; int *I = q ? YI : XI; float *F = q ? YF : XF;
            for (int k = 0; k < n2; k++) { double u = ((k + 0.5) * U) / P - 0.5; int i0 = (int)floor(u); double f = u - i0;
                if (i0 > nb - 2) { i0 = nb - 2; f = 1; } if (i0 < 0) { i0 = 0; f = 0; } I[k] = i0; F[k] = (float)f; } }
        for (int oy = 0; oy < oh; oy++) {
            int j0 = YI[oy], j1 = j0 + 1 < bh ? j0 + 1 : j0; float fy = YF[oy];
            const float *R0 = LF + (size_t)j0 * bw * 6, *R1 = LF + (size_t)j1 * bw * 6; const unsigned char *E0 = EG + j0 * bw, *E1 = EG + j1 * bw;
            for (int ox = 0; ox < ow; ox++) {
                int i0 = XI[ox], i1 = i0 + 1 < bw ? i0 + 1 : i0; float fx = XF[ox]; size_t oi = (size_t)oy * ow + ox; float *c = FO + oi * 4;
                if (E0[i0] | E0[i1] | E1[i0] | E1[i1]) { float cc[6]; gasRay(&K, x0 + (ox + 0.5) * U, y0 + (oy + 0.5) * U, cc); for (int k = 0; k < 4; k++) c[k] = cc[k]; OF[oi] = cc[4] > 0 ? 2 : 1; continue; }
                const float *pa = R0 + i0 * 6, *pb = R0 + i1 * 6, *pd = R1 + i0 * 6, *pe = R1 + i1 * 6; OF[oi] = 0;
                if (pa[3] + pb[3] + pd[3] + pe[3] < 1e-4f) { c[0] = c[1] = c[2] = c[3] = 0; continue; }
                float w0 = (1 - fx) * (1 - fy), w1 = fx * (1 - fy), w2 = (1 - fx) * fy, w3 = fx * fy;
                for (int k = 0; k < 4; k++) c[k] = w0 * pa[k] + w1 * pb[k] + w2 * pd[k] + w3 * pe[k];
            }
        }
        /* 가리개 윤곽 화소 = 물체 가장자리 화소는 배경과 반쯤 섞여 그려지므로 (경계 흐림) 바로 옆 안 가린 화소의 기체와 반씩 섞음 — 안 하면 윤곽을 따라 거뭇한 톱니 */
        for (int oy = 0; oy < oh; oy++) for (int ox = 0; ox < ow; ox++) {
            size_t oi = (size_t)oy * ow + ox; if (OF[oi] != 2) continue;
            double s4[4] = {0, 0, 0, 0}; int m = 0;
            for (int e = 0; e < 4; e++) { int nx = ox + (e == 0) - (e == 1), ny = oy + (e == 2) - (e == 3); if (nx < 0 || ny < 0 || nx >= ow || ny >= oh) continue;
                size_t ni = (size_t)ny * ow + nx; if (OF[ni] != 1) continue; for (int k = 0; k < 4; k++) s4[k] += FO[ni * 4 + k]; m++; }
            if (m) for (int k = 0; k < 4; k++) FO[oi * 4 + k] = (float)(0.5 * FO[oi * 4 + k] + 0.5 * s4[k] / m);
        }
        for (size_t oi = 0; oi < (size_t)ow * oh; oi++) { const float *c = FO + oi * 4; unsigned char *out = PX + oi * 4;
            if (c[3] < 1e-3f) { out[0] = out[1] = out[2] = out[3] = 0; continue; }
            out[0] = (unsigned char)fmin(255, c[0] / c[3] + 0.5); out[1] = (unsigned char)fmin(255, c[1] / c[3] + 0.5); out[2] = (unsigned char)fmin(255, c[2] / c[3] + 0.5); out[3] = (unsigned char)fmin(255, c[3] * 255 + 0.5);
        }
    }
    if (!RT.t || RT.w < ow || RT.h < oh) {
        if (RT.t) SDL_DestroyTexture(RT.t);
        RT.w = ow > RT.w ? ow + 32 : RT.w; RT.h = oh > RT.h ? oh + 32 : RT.h;
        RT.t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, RT.w, RT.h); if (!RT.t) return;
        SDL_SetTextureBlendMode(RT.t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(RT.t, SDL_ScaleModeLinear);
    }
    SDL_Rect sr = {0, 0, ow, oh}; SDL_UpdateTexture(RT.t, &sr, PX, ow * 4);
    int al = o->alpha >= 0 ? o->alpha : 255; SDL_SetTextureAlphaMod(RT.t, (Uint8)al); SDL_SetTextureColorMod(RT.t, 255, 255, 255);
    SDL_Rect src = {0, 0, ow, oh}; SDL_FRect dst = {(float)x0, (float)y0, (float)(ow * U), (float)(oh * U)};
    SDL_RenderCopyF(ren, RT.t, &src, &dst);
}
static void gasPass(DrawList *dl) {
    occBuild(dl);
    Obj *G[16]; double Z[16]; int nG = 0;
    for (int i = 0; i < dl->n && nG < 16; i++) { Obj *o = dl->v[i]; if (o->kind == OK_M3D && o->m3 && o->m3->model && o->alpha != 0 && o->gas && o->gas->dim == 3 && !o->off) {
        Gas *g = o->gas; double c[3], d[3]; for (int a = 0; a < 3; a++) { c[a] = g->lo[a] + g->N[a] * g->cs / 2; d[a] = c[a] - C3E[a]; }
        G[nG] = o; Z[nG++] = dot3(d, C3F); } }
    for (int a = 1; a < nG; a++) for (int b = a; b > 0 && Z[b - 1] < Z[b]; b--) { double t = Z[b]; Z[b] = Z[b - 1]; Z[b - 1] = t; Obj *q = G[b]; G[b] = G[b - 1]; G[b - 1] = q; }
    static int st = -1; static double tS, t0; static int nS; if (st < 0) st = getenv("JDH_SFK_STATS") != NULL; double a0 = st ? perf_now() : 0;
    for (int k = 0; k < nG; k++) gasDraw3(G[k]);
    if (st) { tS += perf_now() - a0; nS++; if (!t0) t0 = a0; if (a0 - t0 > 2000) { fprintf(stderr, "[sfk] 그리기 %.2f ms\n", tS / nS); tS = 0; nS = 0; t0 = a0; } }   /* JDH_SFK_STATS=1 */
}
