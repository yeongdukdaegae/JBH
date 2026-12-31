/* render/r03a_plan.c — 그림자 상자와 그릴 차례 정하기
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---------- GLManager: glm.setGL; — 3D 삼각형을 OpenGL 로 (깊이 버퍼 · 원근 보정 · 잘게 나누지 않음) ----------
 *   창은 SDL 의 opengl 그리기 (호환 프로파일) · 2D 는 그대로 SDL · 3D 만 여기서 GL 로 바로 그린 뒤 SDL 이 기억하는 GL
 *     상태를 되돌림
 *   GL 3.3 이 안 되거나 opengl 그리기를 못 만들면 원래 그리기 (화가 방식) 그대로 */
/* 붙박이 지형 (Sodium 식): 조각 꼭짓점을 세계 자리로 GPU 버퍼에 한 번 올리고 (LOD · 데이터 · 빛이 바뀔 때만 다시) 매
 *   프레임은 카메라 · 안개만 넘김
 *   CPU 가 매 프레임 지형 삼각형을 투영 · 정렬 · 올리던 것을 없앰 · 동굴 입구 칸 · 빛 오브젝트 · optix 빛 · 반투명
 *     지형은 원래 길 · JDH_NORETAIN=1 이면 끔 */
typedef struct {
    float x, y, z;
    Uint8 l[4];
    float u, v;
    Uint8 g[4];
} RV;

/* md 1 = 붙박이 모델 (모델 공간 꼭짓점 · M 회전 · S 크기 · P 자리 · 빛은 셰이더) */
typedef struct {
    unsigned buf;
    int n;
    SDL_Texture *t;
    float col[4], gn;
    int md, cut, smo, mir;
    float M[9], S[3], P[3], gl[3], sky, uv[4], df, zk;
    int io, ni;
    float im[3];
    float mt[4];
    float pb[4], pe[4];
    int en;
    SDL_Texture *pt[3];
    void *td;
    float tdb, br;
    unsigned mk;
    unsigned char sho;
    unsigned sb;
    int pal;
} RItem; /* sb = 뼈 번호 · 무게 버퍼 (0 = 뼈 없음) · pal = 팔레트의 첫 칸 */

/* br = 자리에서 가장 먼 꼭짓점까지 (0 = 모름) · mk = 재질 값 지문 (같은 것끼리 묶어 그림) */ /* mt = 금속 (색 rgb · 반사율 · 0 = 금속 아님) — 거울 그림의 금속을 GPU 로 */

/* 지형마다: 겹 그림 (원래 해상도 · 밉맵 · 되풀이) + 겹 몫 그림 2 장 (꼭짓점마다 8 겹) — 가까운 땅은 셰이더가
 *   (원래 겹 그림 ÷ 구운 해상도로 흐린 겹 그림) 을 구운 그림에 곱함 → 구운 그림의 칠 · 절벽 · 풀색은 그대로 두고
 *     잃었던 잔결만 되살림 · JDH_NOTERDET=1 = 끔 */
typedef struct TDet {
    int nx, nz, id;
    const unsigned char *lpx[8];
    unsigned lt[8], wt[2];
    int *cv, ncv;
    float P[40];
    unsigned char *wb[2];
    long used;
} TDet;

static int TD_ON = -1;
static const double TD_R = 80; /* 직접 칠하는 거리 (0.6 R 부터 흐려지며 R 에서 끝) */
static RItem *RIT;
static int nRIT, capRIT;
static double RZMAX, RZMIN = 1e30;

static void rzBox(const double *lo, const double *hi) { /* 상자까지 가장 가까운 거리 → RZMIN (카메라가 안에 있으면 0) */
    double dd = 0;
    for (int q = 0; q < 3; q++) {
        double v = C3E[q] < lo[q] ? lo[q] - C3E[q] : C3E[q] > hi[q] ? C3E[q] - hi[q] : 0;
        dd += v * v;
    }
    dd = sqrt(dd);
    if (dd < RZMIN) RZMIN = dd;
} /* RZMIN = 붙박이 것까지 가장 가까운 거리 (가까운 면 · 0.10.1) */

/* 붙박이 항목을 같은 버퍼 · 텍스쳐 · 앞뒤 면끼리 모음 (같은 나무 종류가 이어지면 버퍼 · 텍스쳐 · 꼭짓점 형식 · 같은
 *   uniform 을 다시 보내지 않음)
 *   불투명만 정렬 · 겹쳐 서서히 바뀌는 항목 (알파 < 1) 은 원래 차례로 맨 뒤 */
/* 그리는 차례 (깊이는 처음에 한 번 지움 · 차례만 바꿈 → 화면 같음): 불투명 모델 → 지형 → 잘라내는 모델 (잎) → 풀
 *   같은 버퍼 · 텍스쳐 안에서는 가까운 것부터 (인스턴스도 그 차례) — 뒤의 화소가 깊이 검사에서 일찍 버려져 GPU
 *     칠하기가 줄어듦 · JDH_NOF2B=1 이면 예전 차례 */
static int F2B = -1;

static int ritCls(const RItem *r) {
    if (F2B == 0) return r->md == 1 ? 1 + r->mir : 0;
    /* 불투명 모델 → 지형 (화면 대부분 · 언덕 뒤 풀 · 나무를 깊이로 걸러 줌) → 지형 바뀜 겹치기 (옛 그림 다음) → 잎
     * (잘라내기) → 풀 */
    if (r->md == 1) return r->cut ? 4 : r->mir ? 1 : 0;
    if (r->md == 4) return 4;
    if (r->md == 2) return 5;
    return r->col[3] < 0.999f ? 3 : 2;
}

/* 재질이 같은가 (값 · 그림 · 반사 환경) — 같으면 인스턴스로 한 번에 */
static int pbSame(const RItem *x, const RItem *y) {
    return x->mk == y->mk && x->en == y->en && !memcmp(x->pb, y->pb, sizeof x->pb) &&
           !memcmp(x->pe, y->pe, sizeof x->pe) && !memcmp(x->pt, y->pt, sizeof x->pt);
}

static unsigned pbKey(const RItem *r) {
    if (!r->pb[0]) return 0;
    unsigned h = 2166136261u;
    const unsigned char *a[3] = {(const unsigned char *)r->pb, (const unsigned char *)r->pe,
                                 (const unsigned char *)r->pt};
    const size_t n[3] = {sizeof r->pb, sizeof r->pe, sizeof r->pt};
    for (int k = 0; k < 3; k++)
        for (size_t i = 0; i < n[k]; i++) h = (h ^ a[k][i]) * 16777619u;
    return (h ^ (unsigned)(r->en + 2) * 2654435761u) | 1;
}

static int ritCmp(const void *a, const void *b) {
    const RItem *x = *(RItem *const *)a, *y = *(RItem *const *)b;
    int cx = ritCls(x), cy = ritCls(y);
    if (cx != cy) return cx - cy;
    if (x->buf != y->buf) return x->buf < y->buf ? -1 : 1;
    if (x->t != y->t) return (uintptr_t)x->t < (uintptr_t)y->t ? -1 : 1;
    if (x->mk != y->mk) return x->mk < y->mk ? -1 : 1;
    if (F2B && x->zk != y->zk) return x->zk < y->zk ? -1 : 1;
    return x < y ? -1 : x > y;
}

/* (0.10.1 · 사용자: 열차 몸과 창 띠 (3 cm 차이) 가 멀리서 번갈아 보임 = 깊이 정밀도) 가까운 면을 0.025 m 고정 → 이번
 *   프레임 가장 가까운 것의 절반 (0.025 … 1 m)
   24 비트 깊이에서 200 m 의 깊이 칸이 9.5 cm → 1 m 일 때 0.24 cm · 가까이 다가가면 자동으로 다시 작아짐 ·
     JDH_NEARFIX=1 이면 예전 (0.025 고정) */
static long TER_FRAME;

static double glNear(float zminStream) {
    static int fix = -1;
    if (fix < 0) fix = getenv("JDH_NEARFIX") != NULL;
    double lo = NEAR3 * 0.5;
    if (fix) return lo;
    double ct =
        C3f / hypot(C3f, hypot(C3W / 2, C3H / 2)); /* 화면 모서리 방향의 cos — 거리 d 인 점의 깊이는 d·ct 이상 */
    double z = fmin((double)zminStream, nRIT ? RZMIN * ct : 1e30);
    if (!(z < 1e29)) return lo;
    double n = z * 0.5;
    n = n < lo ? lo : n > 1.0 ? 1.0 : n;
    /* 가까운 면을 프레임마다 바꾸면 깊이 정밀도가 매번 달라져 물 · 물가처럼 겹친 면의 앞뒤가 프레임마다 뒤바뀜 (깜빡임)
     *   → lo × 2^k 단계로만 · 줄일 때 (잘림 막기) 는 바로 · 늘릴 때는 2 단계 이상 큰 값이 90 프레임 이어질 때만 ·
     *     JDH_NEARSTEP=0 = 매 프레임 그대로 */
    static int step = -1;
    if (step < 0) {
        const char *e = getenv("JDH_NEARSTEP");
        step = !(e && e[0] == '0');
    }
    if (!step) return n;
    static double cur = -1;
    static long frm = -1, upN;
    if (frm == TER_FRAME && cur > 0) return cur;
    frm = TER_FRAME;
    double q = lo;
    while (q * 2 <= n) q *= 2;
    if (cur < 0 || q < cur) {
        cur = q;
        upN = 0;
    } else if (q >= cur * 4) {
        if (++upN > 90) {
            cur = q / 2;
            upN = 0;
        }
    } else upN = 0;
    return cur;
}

/* 뼈 팔레트: 이 프레임에 그릴 물체들의 행렬 (관절마다 행 3 개 · RGBA32F · 너비 1024) — 꼭짓점 셰이더가 읽음 */
static float *PALB;
static int nPAL, capPAL; /* 칸 (float 4 개) 수 */

static int palPush(const float (*m)[12], int n) {
    int need = ((nPAL + n * 3) / 1024 + 1) * 1024;
    if (capPAL < need) {
        capPAL = need * 2;
        PALB = jb_realloc(PALB, sizeof(float) * 4 * capPAL);
    }
    int at = nPAL;
    memcpy(PALB + at * 4, m, sizeof(float) * 12 * n);
    nPAL += n * 3;
    return at;
}

static void ritSort(void) {
    static RItem **P, *T;
    static int cap;
    if (nRIT < 2) return;
    if (cap < nRIT) {
        cap = nRIT + 256;
        P = jb_realloc(P, sizeof *P * cap);
        T = jb_realloc(T, sizeof *T * cap);
    }
    if (F2B < 0) F2B = getenv("JDH_NOF2B") == NULL;
    for (int i = 0; i < nRIT; i++) {
        RItem *r = &RIT[i];
        r->zk = r->md == 1 ? (float)((r->P[0] - (C3E[0] - WO[0])) * C3F[0] + (r->P[1] - C3E[1]) * C3F[1] +
                                     (r->P[2] - (C3E[2] - WO[2])) * C3F[2])
                           : 0;
    }
    int no = 0;
    for (int i = 0; i < nRIT; i++)
        if (RIT[i].col[3] >= 0.999f) P[no++] = &RIT[i];
    qsort(P, no, sizeof *P, ritCmp);
    int k = no;
    for (int i = 0; i < nRIT; i++)
        if (RIT[i].col[3] < 0.999f) P[k++] = &RIT[i];
    for (int i = 0; i < nRIT; i++) T[i] = *P[i];
    memcpy(RIT, T, sizeof *T * nRIT);
}

static int rtOK(void);
static unsigned rtUp(unsigned old, const RV *v, int n);
static void rtDel(unsigned b);
/* GPU 버퍼를 지우거나 다시 채울 때마다 +1 — 기억한 그리기 항목 (SGri) 이 낡은 버퍼를 쓰지 않게 */
static unsigned long RT_BGEN;

/* 화면에서 겹친 유리: 앞 유리 (가장 가까운 면이 더 앞) 뒤에 있는 유리는 뒤 층 (1) — 뒤 층을 먼저 합성해 장면에 넣고,
 * 앞 층이 그 위를 꺾어 봄 (거리에 따라 달라짐) */
static int T3_GLS;

static void rtLayers(void) {
    RT_LAYERS = 0;
    RT_LAYER = 0;
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOGLASS2") != NULL;
    if (off || !T3_GLS) return;

    enum { NO = 64 };

    float B[NO][5];
    int nb = 0;
    unsigned short id[NO];
    for (int i = 0; i < nT3B; i++) {
        Tri3 *T = &T3B[i];
        T->rl = 0;
        if (T->rt != 1 || T->sg < 0 || !T->ro) continue;
        int k = 0;
        while (k < nb && id[k] != T->ro) k++;
        if (k == nb) {
            if (nb == NO) continue;
            id[nb] = T->ro;
            B[nb][0] = B[nb][1] = 1e9f;
            B[nb][2] = B[nb][3] = -1e9f;
            B[nb][4] = 1e9f;
            nb++;
        }
        for (int q = 0; q < 3; q++) {
            float x = T->v[q].position.x, y = T->v[q].position.y;
            if (x < B[k][0]) B[k][0] = x;
            if (y < B[k][1]) B[k][1] = y;
            if (x > B[k][2]) B[k][2] = x;
            if (y > B[k][3]) B[k][3] = y;
            float z = T->cz[q] > 1e-6f ? T->cz[q] : T->depth;
            if (z < B[k][4]) B[k][4] = z;
        }
    }
    if (nb < 2) return;
    unsigned char lay[NO] = {0};
    int any = 0;
    for (int a = 0; a < nb; a++)
        for (int b = 0; b < nb; b++)
            if (a != b && B[b][4] < B[a][4] && B[a][0] < B[b][2] && B[b][0] < B[a][2] && B[a][1] < B[b][3] &&
                B[b][1] < B[a][3]) {
                lay[a] = 1;
                any = 1;
                break;
            }
    if (!any) return;
    for (int i = 0; i < nT3B; i++) {
        Tri3 *T = &T3B[i];
        if (!T->rt || T->sg < 0 || !T->ro) continue;
        for (int k = 0; k < nb; k++)
            if (id[k] == T->ro) {
                T->rl = lay[k];
                break;
            }
    }
    RT_LAYERS = 1;
}

#define RT_SKIP(T) \
    (RT_LAYERS && ((T)->rl != RT_LAYER || (RT_LAYER == 1 && (T)->sg < 0))) /* 뒤 층 = 유리만 · 금속은 앞 층 */

/* 환경 반사 한 벌 (만들기 = r05c_env.c) */
enum { EN_MAX = 9 };

typedef struct EnvM {
    int on, ready, ph, src, cap, up, aw, ah, jw, jh, jy;
    unsigned key;
    float *A, *B, *jA, *jB, *mp[5];
    double c[3], lo[3], hi[3];
    char id[96];
    unsigned tA, tB;
} EnvM;

static EnvM ENVS[EN_MAX], *ENV_CAP;
int OPX_ENV; /* 0 끔 · 1 지금 하늘 · 2 파일 */

/* opx.setShadow — 해 그림자 지도 두 장 (가까운 곳 · 먼 곳): 빛 쪽 카메라 값 (GL · WebGL 같은 것)
 *   지도 한 장 (2S × S) 의 왼쪽 = 먼 곳 (반지름 최대 90 · JDH_SHR · 장면이 작으면 그만큼 줄임) · 오른쪽 = 가까운 곳
 *     (먼 곳의 1/5) · 칸 수 S = 2048 (JDH_SHS)
 *   셰이더가 점마다 가까운 지도 → 가장자리에서 먼 지도로 섞어 읽고 (3×3 쌍선형) 햇빛 몫에만 곱함 · 카메라가 움직여도
 *     가장자리가 흔들리지 않게 지도 칸에 맞춰 중심을 붙임 */
typedef struct {
    double E[3], Cc[3], rad, fl, tx;
} ShCam;

static ShCam SHC[3];
static double shR[3], shU[3], shF[3], shL[3], shLl;
static int shS, shNC;
#define SH_D 2000.0
#define SH_N 1000.0
#define SH_FR 3500.0

/* 먼 그림자 지도는 한 프레임 걸러 (더 먼 셋째 장은 네 프레임에 한 번) — 앞서 그린 지도를 그 빛 카메라 값과 함께 다시
 * 씀 (해 · 칸 수 · 원점이 같고 카메라가 조금만 움직였을 때) · JDH_SHEVERY=1 = 매 프레임 */
static struct {
    ShCam P;
    double F[3];
    int S, ok, n;
    unsigned long wg;
} SHRU[3];

static int shReuse(int k) {
    static int ev = -1;
    if (ev < 0) ev = getenv("JDH_SHEVERY") != NULL;
    double d = 0;
    for (int q = 0; q < 3; q++) d += (SHC[k].Cc[q] - SHRU[k].P.Cc[q]) * (SHC[k].Cc[q] - SHRU[k].P.Cc[q]);
    SHRU[k].n++;
    if (!ev && shNC > 1 && SHRU[k].ok && SHRU[k].n < (k == 2 ? 4 : 2) && d < (k == 2 ? 256 : 16) && SHRU[k].S == shS &&
        SHRU[k].P.rad == SHC[k].rad && SHRU[k].wg == (unsigned long)WO_GEN &&
        fabs(SHRU[k].F[0] - shF[0]) + fabs(SHRU[k].F[1] - shF[1]) + fabs(SHRU[k].F[2] - shF[2]) < 1e-9) {
        SHC[k] = SHRU[k].P;
        return 1;
    }
    SHRU[k].P = SHC[k];
    memcpy(SHRU[k].F, shF, sizeof shF);
    SHRU[k].S = shS;
    SHRU[k].wg = (unsigned long)WO_GEN;
    SHRU[k].ok = 1;
    SHRU[k].n = 0;
    return 0;
}

/* 그림자가 닿는 가장 먼 반지름 (화면 밖 물체를 고를 때도 씀) */
#define SH_FAR 4.0 /* 셋째 장 = 둘째 장의 네 배 */

static double shRad(void) {
    static double r = -1;
    if (r < 0) {
        const char *e = getenv("JDH_SHR");
        r = e ? atof(e) : 90;
        if (r < 2) r = 2;
    }
    return OPX_SHLV >= 2 && GLON ? r * SH_FAR : r;
}

static int shCams(double zmin, double zmax, int smax) {
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}, ll = sqrt(dot3(L, L));
    if (ll < 1e-6) return 0;
    for (int q = 0; q < 3; q++) {
        shL[q] = L[q] / ll;
        shF[q] = -shL[q];
    }
    shLl = ll;
    const char *e = getenv("JDH_SHS");
    int S = e ? atoi(e) : 2048;
    if (S < 256) S = 256;
    if (S > smax) S = smax;
    S &= ~3;
    shS = S;
    e = getenv("JDH_SHR");
    double rad = e ? atof(e) : 90;
    if (rad < 2) rad = 2;
    /* 장면이 다 들어오는 만큼만 (단계로 — 매 프레임 바뀌면 가장자리가 흔들림) */
    double rfar = rad * SH_FAR;
    while (rad > 4 && rad * 0.70710678 > zmax * 1.1) rad *= 0.70710678;
    double up[3] = {0, 1, 0};
    cross3(shF, up, shR);
    if (dot3(shR, shR) < 1e-8) {
        double z[3] = {0, 0, -1};
        cross3(shF, z, shR);
    }
    norm3(shR);
    cross3(shR, shF, shU);
    while (rfar > 4 && rfar * 0.70710678 > zmax * 1.1) rfar *= 0.70710678;
    /* 0 = 먼 곳 · 1 = 가까운 곳 · 2 = 더 먼 곳 (단계 2 · 3 이고 장면이 그만큼 넓을 때) */
    shNC = getenv("JDH_SHONE") ? 1 : OPX_SHLV >= 2 && rfar > rad * 1.4 ? 3 : 2;
    if (zmin > zmax) zmin = 0;
    for (int k = 0; k < shNC; k++) {
        ShCam *C = &SHC[k];
        C->rad = k == 2 ? rfar : k ? rad * 0.2 : rad;
        double zc = C->rad * 0.7;
        if (k == 1 && zmin + C->rad * 0.5 > zc) zc = zmin + C->rad * 0.5;
        C->tx = C->rad * 2 / S;
        C->fl = S * 0.5 * SH_D / C->rad;
        for (int q = 0; q < 3; q++) C->Cc[q] = C3E[q] + C3F[q] * zc;
        double cr = dot3(C->Cc, shR), cu = dot3(C->Cc, shU), dr = floor(cr / C->tx) * C->tx - cr,
               du = floor(cu / C->tx) * C->tx - cu;
        for (int q = 0; q < 3; q++) {
            C->Cc[q] += shR[q] * dr + shU[q] * du;
            C->E[q] = C->Cc[q] + shL[q] * SH_D;
        }
    }
    return 1;
}

/* 그림자 지도 한 장의 칸 나눔 (GL · WebGL 같은 것) — 너비 2S
 *   해: 먼 곳 (0, 0) · 가까운 곳 (S, 0) · 더 먼 곳 (0, S)
 *   빛 (opx.setLightShadow): 그 아래 빛마다 2 × 3 칸 (칸 하나 = S/4) · 점광 = 여섯 면 · 원뿔 빛 = 2 × 2 칸을 합친 한 장
 *   빛의 지도는 둘레 물체가 그대로면 다시 그리지 않음 (물체 값으로 만든 열쇠가 같을 때) · 뼈가 움직이는 모델 · 매번
 *     흘려 그리는 삼각형이 닿으면 매 프레임 */
/* sun = 해 (네모로 거름) · 아니면 lr = 빛이 닿는 거리 */
typedef struct {
    double E[3], R[3], U[3], F[3], C[3];
    float fl, n, f, rad;
    int x, y, S, sun, i0, ni;
    double lr;
} ShVw;

static ShVw SHV[3 + 24];
static int nSHV, *SHI, nSHI, capSHI;
static int shW, shH, shAll;
static float SHU[112];

typedef struct {
    unsigned long long key, id, fk[6];
    int L;
} LsB; /* fk = 면마다의 열쇠 (바뀐 쪽 면만 다시 그림) */

static LsB LSB[4];
/* 이번 프레임에 그림자를 드리우는 optix 빛 (OLV 번호 · 세기 — 다섯째 빛이 가까워지면 서서히 바뀌게) */
static int LSn, LSid[4];
static float LSk[4];

static int lsOff(void) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOLSHADOW") != NULL;
    return off;
}

/* 화면에 닿는 빛 가운데 카메라에 가까운 넷 (불꽃처럼 잠깐 켜지는 빛은 빼고) */
static void lsPick(double frNW, double frNH) {
    LSn = 0;
    if (!OPX_LSH || !PXON() || MIRP || ENV_CAP || !nOLV || lsOff()) return;
    int id[OPX_MAX], n = 0;
    double dk[OPX_MAX];
    for (int L = 0; L < nOLV; L++) {
        if (L >= SPK_I0 && L < SPK_I0 + SPK_NL) continue;
        const OLx *o = &OLV[L];
        double d[3] = {o->p[0] - C3E[0], o->p[1] - C3E[1], o->p[2] - C3E[2]}, r = sqrt(o->r2),
               cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)};
        int out = cc[2] < -r;
        for (int k = 0; k < 4 && !out; k++)
            if (frPlane(k, cc) < -r * (k < 2 ? frNW : frNH)) out = 1;
        if (out) continue;
        dk[L] = sqrt(dot3(d, d)) - r;
        id[n++] = L;
    }
    for (int i = 1; i < n; i++) {
        int x = id[i], j = i;
        while (j > 0 && dk[id[j - 1]] > dk[x]) {
            id[j] = id[j - 1];
            j--;
        }
        id[j] = x;
    }
    LSn = n > 4 ? 4 : n;
    for (int i = 0; i < LSn; i++) {
        LSid[i] = id[i];
        double w = fmax(0.5, 0.1 * sqrt(OLV[id[i]].r2));
        LSk[i] = n > 4 ? (float)fmin(1, fmax(0, (dk[id[4]] - dk[id[i]]) / w)) : 1;
    }
}

/* 그 빛들이 닿는 거리 안의 물체인가 (화면 밖이어도 그림자를 드리울 수 있음) */
static int lsNear(const double *P, double R) {
    for (int i = 0; i < LSn; i++) {
        const OLx *o = &OLV[LSid[i]];
        double d[3] = {P[0] - o->p[0], P[1] - o->p[1], P[2] - o->p[2]}, r = sqrt(o->r2) + R;
        if (dot3(d, d) < r * r) return 1;
    }
    return 0;
}

static void shIdx(int i) {
    if (nSHI >= capSHI) {
        capSHI = capSHI ? capSHI * 2 : 1024;
        SHI = jb_realloc(SHI, sizeof(int) * capSHI);
    }
    SHI[nSHI++] = i;
}

static unsigned long long shHash(unsigned long long h, const void *p, size_t n) {
    const unsigned char *b = p;
    for (; n >= 4; n -= 4, b += 4) {
        unsigned w;
        memcpy(&w, b, 4);
        h = (h ^ w) * 1099511628211ull;
        h ^= h >> 29;
    }
    return h;
}

#define SH_LN(r) fmax(0.03, (r) * 0.002)
#define SH_GB 0.97 /* 칸 가장자리를 조금 남김 (이웃한 면의 그림자가 끊겨 보이지 않게) */
static const double SH_FC[6][3][3] = {/* 점광 여섯 면: 오른쪽 · 위 · 앞 (+x −x +y −y +z −z · 셰이더 lsV 와 같은 차례) */
                                      {{0, 0, 1}, {0, 1, 0}, {1, 0, 0}},  {{0, 0, -1}, {0, 1, 0}, {-1, 0, 0}},
                                      {{1, 0, 0}, {0, 0, 1}, {0, 1, 0}},  {{-1, 0, 0}, {0, 0, 1}, {0, -1, 0}},
                                      {{-1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {{1, 0, 0}, {0, 1, 0}, {0, 0, -1}}};
static int shStreamNear(const double *p, double r);

/* 이번 프레임의 그림자 계획 → SHV (그릴 칸) · SHI (칸마다 그릴 붙박이 항목 번호) · SHU (셰이더 값) · 0 = 그림자 없음
 * · 항목 = RIT[0 … nRIT) */
static int shPlan(double zmin, double zmax, int mx) {
    nSHV = nSHI = 0;
    memset(SHU, 0, sizeof SHU);
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOSHADOW") != NULL;
    if (off || MIRP || !nRIT) return 0;
    static int noCul = -1;
    if (noCul < 0) noCul = getenv("JDH_NOSHCULL") != NULL;
    int lsRow = OPX_LSH && PXON() && nOPX > SPK_NL && !lsOff();
    if (ENV_CAP) LSn = 0;
    int smax = OPX_SHLV >= 2 || lsRow ? (int)(mx / 2.75) : mx / 2;
    int sun = OPX_SHADOW && shCams(zmin, zmax, smax);
    if (!sun && !LSn) return 0;
    if (!sun) {
        const char *e = getenv("JDH_SHS");
        int S = e ? atoi(e) : 2048;
        if (S < 256) S = 256;
        if (S > smax) S = smax;
        shS = S & ~3;
    }
    int S = shS, c = S / 4, hs = OPX_SHADOW ? (OPX_SHLV >= 2 ? 2 * S : S) : 0, W = 2 * S, H = hs + (lsRow ? 3 * c : 0);
    if (H < 1) H = 1;
    if (W != shW || H != shH) {
        shAll = 1;
        shW = W;
        shH = H;
    }
    if (shAll) {
        for (int k = 0; k < 3; k++) SHRU[k].ok = 0;
        for (int k = 0; k < 4; k++) LSB[k].key = 0;
        shAll = 0;
    }
    float *u = SHU;
    u[1] = (float)S;
    u[27] = (float)W;
    u[28] = (float)H;
    u[29] = (float)OPX_SHLV;
    u[31] = (float)LSn;
    u[106] = (float)c;
    if (sun) {
        const ShCam *C = &SHC[0], *Q = &SHC[1], *Z = &SHC[2];
        int re[3] = {shReuse(0), 0, shNC > 2 ? shReuse(2) : 1};
        u[0] = 1;
        u[2] = (float)C->rad;
        u[3] = (float)C->fl;
        u[4] = (float)((SH_FR + SH_N) / (SH_FR - SH_N));
        u[5] = (float)(-2 * SH_FR * SH_N / (SH_FR - SH_N));
        u[6] = (float)CAM3.amb;
        u[7] = (float)shLl;
        u[26] = (float)C->tx;
        for (int q = 0; q < 3; q++) {
            u[8 + q] = WOF(C->E[q], q);
            u[11 + q] = (float)shR[q];
            u[14 + q] = (float)shU[q];
            u[17 + q] = (float)shF[q];
            u[20 + q] = WOF(C->Cc[q], q);
            u[23 + q] = (float)shL[q];
        }
        if (shNC > 1) {
            u[32] = (float)Q->rad;
            u[33] = (float)Q->fl;
            u[34] = (float)Q->tx;
            for (int q = 0; q < 3; q++) {
                u[35 + q] = WOF(Q->E[q], q);
                u[38 + q] = WOF(Q->Cc[q], q);
            }
        }
        if (shNC > 2) {
            u[41] = (float)Z->rad;
            u[42] = (float)Z->fl;
            u[43] = (float)Z->tx;
            for (int q = 0; q < 3; q++) {
                u[44 + q] = WOF(Z->E[q], q);
                u[47 + q] = WOF(Z->Cc[q], q);
            }
        }
        for (int k = 0; k < shNC; k++) {
            if (re[k]) continue;
            const ShCam *K = &SHC[k];
            ShVw *v = &SHV[nSHV++];
            memset(v, 0, sizeof *v);
            memcpy(v->E, K->E, 24);
            memcpy(v->R, shR, 24);
            memcpy(v->U, shU, 24);
            memcpy(v->F, shF, 24);
            memcpy(v->C, K->Cc, 24);
            v->fl = (float)K->fl;
            v->n = SH_N;
            v->f = SH_FR;
            v->rad = (float)K->rad;
            v->S = S;
            v->x = k == 1 ? S : 0;
            v->y = k == 2 ? S : 0;
            v->sun = 1;
            v->i0 = nSHI;
            /* 이 지도 칸에 닿는 것만 (빛에서 본 네모 밖은 뺌) */
            double cx = WOF(K->Cc[0], 0), cy = K->Cc[1], cz = WOF(K->Cc[2], 2);
            for (int i = 0; i < nRIT; i++) {
                const RItem *r = &RIT[i];
                if (r->br > 0 && !noCul) {
                    double dx = r->P[0] - cx, dy = r->P[1] - cy, dz = r->P[2] - cz, m = K->rad + r->br;
                    if (fabs(dx * shR[0] + dy * shR[1] + dz * shR[2]) > m ||
                        fabs(dx * shU[0] + dy * shU[1] + dz * shU[2]) > m)
                        continue;
                }
                shIdx(i);
            }
            v->ni = nSHI - v->i0;
        }
    }
    /* 빛마다 칸 묶음 하나 — 지난 프레임에 쓰던 묶음을 그대로 (다시 안 그리려고) */
    int blk[4], used[4] = {0, 0, 0, 0};
    unsigned long long idk[4];
    for (int i = 0; i < LSn; i++) {
        const OLx *o = &OLV[LSid[i]];
        double pw[8] = {o->p[0], o->p[1], o->p[2], o->d[0], o->d[1], o->d[2], o->r2, o->spot ? o->c0 : -2};
        idk[i] = shHash(1469598103934665603ull, pw, sizeof pw);
        blk[i] = -1;
        for (int b = 0; b < 4 && blk[i] < 0; b++)
            if (!used[b] && LSB[b].key && LSB[b].id == idk[i]) {
                blk[i] = b;
                used[b] = 1;
            }
    }
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < LSn; i++)
            for (int b = 0; b < 4 && blk[i] < 0; b++)
                if (!used[b] && (pass || LSB[b].L == LSid[i])) {
                    blk[i] = b;
                    used[b] = 1;
                }
    for (int i = 0; i < LSn; i++) {
        const OLx *o = &OLV[LSid[i]];
        double r = sqrt(o->r2), nn = SH_LN(r), half = o->spot ? acos(fmax(-1, fmin(1, o->c0))) : 9;
        int cone = half < 1.2, b = blk[i], cs = cone ? 2 * c : c, x0 = b * 2 * c, y0 = hs;
        double fl = cone ? cs * 0.5 * SH_GB / tan(half + 0.01) : cs * 0.5 * SH_GB, B[3][3] = {{0}};
        if (cone) {
            memcpy(B[2], o->d, 24);
            norm3(B[2]);
            double up[3] = {0, 1, 0};
            if (fabs(B[2][1]) > 0.98) {
                up[1] = 0;
                up[2] = -1;
            }
            cross3(B[2], up, B[0]);
            norm3(B[0]);
            cross3(B[0], B[2], B[1]);
        }
        u[50 + i * 4] = (float)x0;
        u[51 + i * 4] = (float)y0;
        u[52 + i * 4] = (float)cs;
        u[53 + i * 4] = LSk[i];
        u[66 + i * 4] = (float)((r + nn) / (r - nn));
        u[67 + i * 4] = (float)(-2 * r * nn / (r - nn));
        u[68 + i * 4] = (float)fl;
        u[69 + i * 4] = (float)cone;
        for (int q = 0; q < 3; q++) {
            u[82 + i * 3 + q] = (float)B[0][q];
            u[94 + i * 3 + q] = (float)B[1][q];
        }
        /* 닿는 거리 안의 항목 — 빛을 감싼 작은 물체 (전등 유리 · 갓 · 횃불 머리) 는 뺌 · 풀 (바람) · 먼 나무 그림은 뺌 */
        double lx = WOF(o->p[0], 0), ly = o->p[1], lz = WOF(o->p[2], 2), small = fmin(1.5, r * 0.04);
        int i0 = nSHI;
        unsigned long long h = 0;
        int dyn = shStreamNear(o->p, r);
        static unsigned long long *HV;
        static int hc;
        if (hc < nRIT) {
            hc = nRIT + 256;
            HV = jb_realloc(HV, sizeof *HV * (size_t)hc);
        }
        for (int k = 0; k < nRIT; k++) {
            const RItem *R = &RIT[k];
            if (R->md > 1 || R->col[3] < 0.5f || R->n < 3) continue;
            if (R->br > 0) {
                double dx = R->P[0] - lx, dy = R->P[1] - ly, dz = R->P[2] - lz, dd = dx * dx + dy * dy + dz * dz,
                       m = r + R->br;
                if (dd > m * m) continue;
                if (R->md == 1 && dd < R->br * R->br &&
                    (R->br < small || (dd < 0.01 * R->br * R->br && R->gl[0] + R->gl[1] + R->gl[2] > 0)))
                    continue;
            }
            /* 뼈가 움직이는 것 = 매번 다른 열쇠 */
            shIdx(k);
            unsigned long long w = shHash(1469598103934665603ull ^ R->buf, R->M, sizeof R->M);
            w = shHash(w, R->S, sizeof R->S);
            w = shHash(w, R->P, sizeof R->P);
            w = shHash(w, &R->df, sizeof R->df);
            if (R->sb) {
                static unsigned tick;
                tick++;
                w = shHash(w, &tick, sizeof tick);
            }
            HV[k] = w = w * 2 + (unsigned)R->n;
            h += w;
        }
        int cnt = nSHI - i0;
        h = (h ^ idk[i] ^ ((unsigned long long)WO_GEN << 40)) | 1;
        LsB *K = &LSB[b];
        K->L = LSid[i];
        if (!dyn && K->key == h) {
            K->id = idk[i];
            nSHI = i0;
            continue;
        }
        int keep = !dyn && K->key && K->id == idk[i];
        K->key = dyn ? 1 : h;
        K->id = idk[i];
        if (dyn) memset(K->fk, 0, sizeof K->fk);
        for (int fc = 0; fc < (cone ? 1 : 6); fc++) {
            ShVw *v = &SHV[nSHV++];
            memset(v, 0, sizeof *v);
            memcpy(v->E, o->p, 24);
            memcpy(v->R, cone ? B[0] : SH_FC[fc][0], 24);
            memcpy(v->U, cone ? B[1] : SH_FC[fc][1], 24);
            memcpy(v->F, cone ? B[2] : SH_FC[fc][2], 24);
            v->fl = (float)fl;
            v->n = (float)nn;
            v->f = (float)r;
            v->S = cs;
            v->x = x0 + (cone ? 0 : fc % 2 * c);
            v->y = y0 + (cone ? 0 : fc / 2 * c);
            v->lr = r;
            v->i0 = nSHI;
            double tn = cs * 0.5 / fl, sc = sqrt(1 + tn * tn);
            for (int q = 0; q < cnt; q++) {
                int k = SHI[i0 + q];
                const RItem *R = &RIT[k];
                if (R->br > 0 && !noCul) {
                    double d[3] = {R->P[0] - lx, R->P[1] - ly, R->P[2] - lz}, a = dot3(d, v->F), m = R->br * sc;
                    if (a < -R->br || fabs(dot3(d, v->R)) > a * tn + m || fabs(dot3(d, v->U)) > a * tn + m) continue;
                }
                shIdx(k);
            }
            v->ni = nSHI - v->i0;
            unsigned long long fh = idk[i] ^ ((unsigned long long)WO_GEN << 40);
            for (int q = v->i0; q < nSHI; q++) fh += HV[SHI[q]];
            fh |= 1;
            if (keep && K->fk[fc] == fh) {
                nSHI = v->i0;
                nSHV--;
            } else if (!dyn) K->fk[fc] = fh;
        }
    }
    {
        static int dbg = -1;
        if (dbg < 0) dbg = getenv("JDH_SHSTAT") != NULL;
        static int nf, nd;
        nd += nSHV;
        if (dbg && ++nf % 60 == 0) {
            fprintf(stderr, "[shadow] 판 %d × %d · 빛 %d · 이번 칸 %d · 평균 %.1f · 항목 %d\n", W, H, LSn, nSHV,
                    nd / 60.0, nSHI);
            nd = 0;
        }
    }
    return 1;
}

static Img *skyImg(const char *path);
static Img *ultMask(double *T);
static int uIsModel(const char *t);

/* 납작한 구름 그림 (3D 모델을 준 것이면 내장 그림) */
static const char *cloudFlat(void) { return uIsModel(SKY_CLOUD.tex) ? "terra/cloud.png" : SKY_CLOUD.tex; }

static int skyOnNow(void);
static double SKY_S[3], SKY_DAY;
/* 구름 그림자 값 16 개 (GL · WebGL 같은 것): 0 켬 · 1 2 깊이 식 · 3 초점 · 4 높이 · 5 그림 한 장 크기 · 6 진하기 · 7
 * 사라지는 거리 · 8 ~ 10 해 쪽 · 11 12 그림 자리 · 13 14 그림 주소 (wasm) · 15 16 그림 크기 */
static Img *clImg;

static int clParams(double n, double f, float *u) {
    if (!SKY_CLOUD.on || MIRP) return 0;
    {
        static int off = -1;
        if (off < 0) off = getenv("JDH_NOCLOUDSH") != NULL || getenv("JDH_NOCLOUD") != NULL;
        if (off) return 0;
    }
    double dh = SKY_CLOUD.h - C3E[1];
    if (dh <= 0.5) return 0;
    double L[3];
    if (skyOnNow()) {
        if (!SKY_SUN.on) return 0;
        memcpy(L, SKY_S, sizeof L);
    } else {
        for (int q = 0; q < 3; q++) L[q] = CAM3.light[q];
    }
    {
        double l = sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
        if (l < 1e-9) return 0;
        for (int q = 0; q < 3; q++) L[q] /= l;
    }
    double vis = (skyOnNow() ? SKY_DAY : 1) * fmin(1, (L[1] - 0.04) / 0.16);
    if (vis <= 0.01) return 0;
    double Tu = 0;
    Img *im = SKY_CLOUD.ult ? ultMask(&Tu) : skyImg(cloudFlat());
    if (!im || !imgLoad(im) || !im->px || im->w < 2 || im->h < 2) return 0;
    clImg = im;
    double T = Tu > 0 ? Tu : fmax(30, 3 * dh), s = perf_now() / 1000.0, ox = SKY_CLOUD.dir[0] * SKY_CLOUD.rate * s,
           oz = SKY_CLOUD.dir[1] * SKY_CLOUD.rate * s;
    /* 원점 이동을 빼 둔 자리 → 그림 자리 (소수부만) */
    double of0 = (WO[0] - ox) / T, of1 = (WO[2] - oz) / T;
    of0 -= floor(of0);
    of1 -= floor(of1);
    const char *ek = getenv("JDH_CLSK");
    uintptr_t pa = (uintptr_t)im->px;
    u[0] = 1;
    u[1] = (float)((f + n) / (f - n));
    u[2] = (float)(-2 * f * n / (f - n));
    u[3] = (float)C3f;
    u[4] = (float)SKY_CLOUD.h;
    u[5] = (float)T;
    u[6] = (float)((ek ? atof(ek) : 0.45) * vis);
    u[7] = (float)(Tu > 0 ? Tu * 0.53 : 40 * dh);
    for (int q = 0; q < 3; q++) u[8 + q] = (float)L[q];
    u[11] = (float)of0;
    u[12] = (float)of1;
    u[13] = (float)(pa & 0xFFFF);
    u[14] = (float)((pa >> 16) & 0xFFFF);
    u[15] = (float)im->w;
    u[16] = (float)im->h;
    return 1;
}
