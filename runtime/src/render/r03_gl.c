/* render/r03_gl.c — GLManager (OpenGL · WebGL2) · 셰이더 · 사실적 투명 GL 판
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- GLManager: glm.setGL; — 3D 삼각형을 OpenGL 로 (깊이 버퍼 · 원근 보정 · 잘게 나누지 않음) ----------
 *   창은 SDL 의 opengl 그리기 (호환 프로파일) · 2D 는 그대로 SDL · 3D 만 여기서 GL 로 바로 그린 뒤 SDL 이 기억하는 GL 상태를 되돌림
 *   GL 3.3 이 안 되거나 opengl 그리기를 못 만들면 원래 그리기 (화가 방식) 그대로 */
/* 붙박이 지형 (Sodium 식): 조각 꼭짓점을 세계 자리로 GPU 버퍼에 한 번 올리고 (LOD · 데이터 · 빛이 바뀔 때만 다시) 매 프레임은 카메라 · 안개만 넘김
 *   CPU 가 매 프레임 지형 삼각형을 투영 · 정렬 · 올리던 것을 없앰 · 동굴 입구 칸 · 빛 오브젝트 · optix 빛 · 반투명 지형은 원래 길 · JDH_NORETAIN=1 이면 끔 */
typedef struct { float x, y, z; Uint8 l[4]; float u, v; Uint8 g[4]; } RV;
typedef struct { unsigned buf; int n; SDL_Texture *t; float col[4], gn; int md, cut, smo, mir; float M[9], S[3], P[3], gl[3], sky, uv[4], df, zk; int io, ni; float im[3]; float mt[4]; float pb[4], pe[4]; int en; SDL_Texture *pt[3]; void *td; float tdb, br; unsigned mk; unsigned char sho; unsigned sb; int pal; } RItem;   /* sb = 뼈 번호 · 무게 버퍼 (0 = 뼈 없음) · pal = 팔레트의 첫 칸 */   /* br = 자리에서 가장 먼 꼭짓점까지 (0 = 모름) · mk = 재질 값 지문 (같은 것끼리 묶어 그림) */   /* mt = 금속 (색 rgb · 반사율 · 0 = 금속 아님) — 거울 그림의 금속을 GPU 로 */   /* md 1 = 붙박이 모델 (모델 공간 꼭짓점 · M 회전 · S 크기 · P 자리 · 빛은 셰이더) */
/* 지형마다: 겹 그림 (원래 해상도 · 밉맵 · 되풀이) + 겹 몫 그림 2 장 (꼭짓점마다 8 겹) — 가까운 땅은 셰이더가
 *   (원래 겹 그림 ÷ 구운 해상도로 흐린 겹 그림) 을 구운 그림에 곱함 → 구운 그림의 칠 · 절벽 · 풀색은 그대로 두고 잃었던 잔결만 되살림 · JDH_NOTERDET=1 = 끔 */
typedef struct TDet { int nx, nz, id; const unsigned char *lpx[8]; unsigned lt[8], wt[2]; int *cv, ncv; float P[40]; unsigned char *wb[2]; long used; } TDet;
static int TD_ON = -1; static const double TD_R = 80;   /* 직접 칠하는 거리 (0.6 R 부터 흐려지며 R 에서 끝) */
static RItem *RIT; static int nRIT, capRIT; static double RZMAX, RZMIN = 1e30;
static void rzBox(const double *lo, const double *hi) {   /* 상자까지 가장 가까운 거리 → RZMIN (카메라가 안에 있으면 0) */
    double dd = 0; for (int q = 0; q < 3; q++) { double v = C3E[q] < lo[q] ? lo[q] - C3E[q] : C3E[q] > hi[q] ? C3E[q] - hi[q] : 0; dd += v * v; }
    dd = sqrt(dd); if (dd < RZMIN) RZMIN = dd;
}   /* RZMIN = 붙박이 것까지 가장 가까운 거리 (가까운 면 · 0.10.1) */
/* 붙박이 항목을 같은 버퍼 · 텍스쳐 · 앞뒤 면끼리 모음 (같은 나무 종류가 이어지면 버퍼 · 텍스쳐 · 꼭짓점 형식 · 같은 uniform 을 다시 보내지 않음)
 *   불투명만 정렬 · 겹쳐 서서히 바뀌는 항목 (알파 < 1) 은 원래 차례로 맨 뒤 */
/* 그리는 차례 (깊이는 처음에 한 번 지움 · 차례만 바꿈 → 화면 같음): 불투명 모델 → 지형 → 잘라내는 모델 (잎) → 풀
 *   같은 버퍼 · 텍스쳐 안에서는 가까운 것부터 (인스턴스도 그 차례) — 뒤의 화소가 깊이 검사에서 일찍 버려져 GPU 칠하기가 줄어듦 · JDH_NOF2B=1 이면 예전 차례 */
static int F2B = -1;
static int ritCls(const RItem *r) { if (F2B == 0) return r->md == 1 ? 1 + r->mir : 0;
    /* 불투명 모델 → 지형 (화면 대부분 · 언덕 뒤 풀 · 나무를 깊이로 걸러 줌) → 지형 바뀜 겹치기 (옛 그림 다음) → 잎 (잘라내기) → 풀 */
    if (r->md == 1) return r->cut ? 4 : r->mir ? 1 : 0; if (r->md == 4) return 4; if (r->md == 2) return 5; return r->col[3] < 0.999f ? 3 : 2; }
/* 재질이 같은가 (값 · 그림 · 반사 환경) — 같으면 인스턴스로 한 번에 */
static int pbSame(const RItem *x, const RItem *y) { return x->mk == y->mk && x->en == y->en && !memcmp(x->pb, y->pb, sizeof x->pb) && !memcmp(x->pe, y->pe, sizeof x->pe) && !memcmp(x->pt, y->pt, sizeof x->pt); }
static unsigned pbKey(const RItem *r) { if (!r->pb[0]) return 0; unsigned h = 2166136261u; const unsigned char *a[3] = {(const unsigned char *)r->pb, (const unsigned char *)r->pe, (const unsigned char *)r->pt}; const size_t n[3] = {sizeof r->pb, sizeof r->pe, sizeof r->pt};
    for (int k = 0; k < 3; k++) for (size_t i = 0; i < n[k]; i++) h = (h ^ a[k][i]) * 16777619u; return (h ^ (unsigned)(r->en + 2) * 2654435761u) | 1; }
static int ritCmp(const void *a, const void *b) {
    const RItem *x = *(RItem *const *)a, *y = *(RItem *const *)b; int cx = ritCls(x), cy = ritCls(y);
    if (cx != cy) return cx - cy; if (x->buf != y->buf) return x->buf < y->buf ? -1 : 1; if (x->t != y->t) return (uintptr_t)x->t < (uintptr_t)y->t ? -1 : 1;
    if (x->mk != y->mk) return x->mk < y->mk ? -1 : 1;
    if (F2B && x->zk != y->zk) return x->zk < y->zk ? -1 : 1;
    return x < y ? -1 : x > y;
}
/* (0.10.1 · 사용자: 열차 몸과 창 띠 (3 cm 차이) 가 멀리서 번갈아 보임 = 깊이 정밀도) 가까운 면을 0.025 m 고정 → 이번 프레임 가장 가까운 것의 절반 (0.025 … 1 m)
   24 비트 깊이에서 200 m 의 깊이 칸이 9.5 cm → 1 m 일 때 0.24 cm · 가까이 다가가면 자동으로 다시 작아짐 · JDH_NEARFIX=1 이면 예전 (0.025 고정) */
static long TER_FRAME;
static double glNear(float zminStream) {
    static int fix = -1; if (fix < 0) fix = getenv("JDH_NEARFIX") != NULL; double lo = NEAR3 * 0.5;
    if (fix) return lo;
    double ct = C3f / hypot(C3f, hypot(C3W / 2, C3H / 2));   /* 화면 모서리 방향의 cos — 거리 d 인 점의 깊이는 d·ct 이상 */
    double z = fmin((double)zminStream, nRIT ? RZMIN * ct : 1e30); if (!(z < 1e29)) return lo;
    double n = z * 0.5; n = n < lo ? lo : n > 1.0 ? 1.0 : n;
    /* 가까운 면을 프레임마다 바꾸면 깊이 정밀도가 매번 달라져 물 · 물가처럼 겹친 면의 앞뒤가 프레임마다 뒤바뀜 (깜빡임)
     *   → lo × 2^k 단계로만 · 줄일 때 (잘림 막기) 는 바로 · 늘릴 때는 2 단계 이상 큰 값이 90 프레임 이어질 때만 · JDH_NEARSTEP=0 = 매 프레임 그대로 */
    static int step = -1; if (step < 0) { const char *e = getenv("JDH_NEARSTEP"); step = !(e && e[0] == '0'); }
    if (!step) return n;
    static double cur = -1; static long frm = -1, upN; if (frm == TER_FRAME && cur > 0) return cur; frm = TER_FRAME;
    double q = lo; while (q * 2 <= n) q *= 2;
    if (cur < 0 || q < cur) { cur = q; upN = 0; } else if (q >= cur * 4) { if (++upN > 90) { cur = q / 2; upN = 0; } } else upN = 0;
    return cur;
}
/* 뼈 팔레트: 이 프레임에 그릴 물체들의 행렬 (관절마다 행 3 개 · RGBA32F · 너비 1024) — 꼭짓점 셰이더가 읽음 */
static float *PALB; static int nPAL, capPAL;   /* 칸 (float 4 개) 수 */
static int palPush(const float (*m)[12], int n) {
    int need = ((nPAL + n * 3) / 1024 + 1) * 1024; if (capPAL < need) { capPAL = need * 2; PALB = jb_realloc(PALB, sizeof(float) * 4 * capPAL); } int at = nPAL; memcpy(PALB + at * 4, m, sizeof(float) * 12 * n); nPAL += n * 3; return at; }
static void ritSort(void) {
    static RItem **P, *T; static int cap; if (nRIT < 2) return; if (cap < nRIT) { cap = nRIT + 256; P = jb_realloc(P, sizeof *P * cap); T = jb_realloc(T, sizeof *T * cap); }
    if (F2B < 0) F2B = getenv("JDH_NOF2B") == NULL;
    for (int i = 0; i < nRIT; i++) { RItem *r = &RIT[i]; r->zk = r->md == 1 ? (float)((r->P[0] - (C3E[0] - WO[0])) * C3F[0] + (r->P[1] - C3E[1]) * C3F[1] + (r->P[2] - (C3E[2] - WO[2])) * C3F[2]) : 0; }
    int no = 0; for (int i = 0; i < nRIT; i++) if (RIT[i].col[3] >= 0.999f) P[no++] = &RIT[i];
    qsort(P, no, sizeof *P, ritCmp); int k = no; for (int i = 0; i < nRIT; i++) if (RIT[i].col[3] < 0.999f) P[k++] = &RIT[i];
    for (int i = 0; i < nRIT; i++) T[i] = *P[i]; memcpy(RIT, T, sizeof *T * nRIT);
}
static int rtOK(void); static unsigned rtUp(unsigned old, const RV *v, int n); static void rtDel(unsigned b);
static unsigned long RT_BGEN;   /* GPU 버퍼를 지우거나 다시 채울 때마다 +1 — 기억한 그리기 항목 (SGri) 이 낡은 버퍼를 쓰지 않게 */
/* 화면에서 겹친 유리: 앞 유리 (가장 가까운 면이 더 앞) 뒤에 있는 유리는 뒤 층 (1) — 뒤 층을 먼저 합성해 장면에 넣고, 앞 층이 그 위를 꺾어 봄 (거리에 따라 달라짐) */
static void rtLayers(void) {
    RT_LAYERS = 0; RT_LAYER = 0; static int off = -1; if (off < 0) off = getenv("JDH_NOGLASS2") != NULL; if (off) return;
    enum { NO = 64 }; float B[NO][5]; int nb = 0; unsigned short id[NO];
    for (int i = 0; i < nT3B; i++) { Tri3 *T = &T3B[i]; T->rl = 0; if (T->rt != 1 || T->sg < 0 || !T->ro) continue;
        int k = 0; while (k < nb && id[k] != T->ro) k++; if (k == nb) { if (nb == NO) continue; id[nb] = T->ro; B[nb][0] = B[nb][1] = 1e9f; B[nb][2] = B[nb][3] = -1e9f; B[nb][4] = 1e9f; nb++; }
        for (int q = 0; q < 3; q++) { float x = T->v[q].position.x, y = T->v[q].position.y; if (x < B[k][0]) B[k][0] = x; if (y < B[k][1]) B[k][1] = y; if (x > B[k][2]) B[k][2] = x; if (y > B[k][3]) B[k][3] = y; float z = T->cz[q] > 1e-6f ? T->cz[q] : T->depth; if (z < B[k][4]) B[k][4] = z; } }
    if (nb < 2) return;
    unsigned char lay[NO] = {0}; int any = 0;
    for (int a = 0; a < nb; a++) for (int b = 0; b < nb; b++) if (a != b && B[b][4] < B[a][4] && B[a][0] < B[b][2] && B[b][0] < B[a][2] && B[a][1] < B[b][3] && B[b][1] < B[a][3]) { lay[a] = 1; any = 1; break; }
    if (!any) return;
    for (int i = 0; i < nT3B; i++) { Tri3 *T = &T3B[i]; if (!T->rt || T->sg < 0 || !T->ro) continue; for (int k = 0; k < nb; k++) if (id[k] == T->ro) { T->rl = lay[k]; break; } }
    RT_LAYERS = 1;
}
#define RT_SKIP(T) (RT_LAYERS && ((T)->rl != RT_LAYER || (RT_LAYER == 1 && (T)->sg < 0)))   /* 뒤 층 = 유리만 · 금속은 앞 층 */
/* 환경 반사 한 벌 (만들기 = r05c_env.c) */
enum { EN_MAX = 9 };
typedef struct EnvM { int on, ready, ph, src, cap, up, aw, ah, jw, jh, jy; unsigned key; float *A, *B, *jA, *jB, *mp[5]; double c[3], lo[3], hi[3]; char id[96]; unsigned tA, tB; } EnvM;
static EnvM ENVS[EN_MAX], *ENV_CAP; int OPX_ENV;   /* 0 끔 · 1 지금 하늘 · 2 파일 */
/* opx.setShadow — 해 그림자 지도 두 장 (가까운 곳 · 먼 곳): 빛 쪽 카메라 값 (GL · WebGL 같은 것)
 *   지도 한 장 (2S × S) 의 왼쪽 = 먼 곳 (반지름 최대 90 · JDH_SHR · 장면이 작으면 그만큼 줄임) · 오른쪽 = 가까운 곳 (먼 곳의 1/5) · 칸 수 S = 2048 (JDH_SHS)
 *   셰이더가 점마다 가까운 지도 → 가장자리에서 먼 지도로 섞어 읽고 (3×3 쌍선형) 햇빛 몫에만 곱함 · 카메라가 움직여도 가장자리가 흔들리지 않게 지도 칸에 맞춰 중심을 붙임 */
typedef struct { double E[3], Cc[3], rad, fl, tx; } ShCam; static ShCam SHC[3]; static double shR[3], shU[3], shF[3], shL[3], shLl; static int shS, shNC;
#define SH_D 2000.0
#define SH_N 1000.0
#define SH_FR 3500.0
/* 먼 그림자 지도는 한 프레임 걸러 (더 먼 셋째 장은 네 프레임에 한 번) — 앞서 그린 지도를 그 빛 카메라 값과 함께 다시 씀 (해 · 칸 수 · 원점이 같고 카메라가 조금만 움직였을 때) · JDH_SHEVERY=1 = 매 프레임 */
static struct { ShCam P; double F[3]; int S, ok, n; unsigned long wg; } SHRU[3];
static int shReuse(int k) {
    static int ev = -1; if (ev < 0) ev = getenv("JDH_SHEVERY") != NULL;
    double d = 0; for (int q = 0; q < 3; q++) d += (SHC[k].Cc[q] - SHRU[k].P.Cc[q]) * (SHC[k].Cc[q] - SHRU[k].P.Cc[q]); SHRU[k].n++;
    if (!ev && shNC > 1 && SHRU[k].ok && SHRU[k].n < (k == 2 ? 4 : 2) && d < (k == 2 ? 256 : 16) && SHRU[k].S == shS && SHRU[k].P.rad == SHC[k].rad && SHRU[k].wg == (unsigned long)WO_GEN && fabs(SHRU[k].F[0] - shF[0]) + fabs(SHRU[k].F[1] - shF[1]) + fabs(SHRU[k].F[2] - shF[2]) < 1e-9) { SHC[k] = SHRU[k].P; return 1; }
    SHRU[k].P = SHC[k]; memcpy(SHRU[k].F, shF, sizeof shF); SHRU[k].S = shS; SHRU[k].wg = (unsigned long)WO_GEN; SHRU[k].ok = 1; SHRU[k].n = 0; return 0;
}
/* 그림자가 닿는 가장 먼 반지름 (화면 밖 물체를 고를 때도 씀) */
#define SH_FAR 4.0   /* 셋째 장 = 둘째 장의 네 배 */
static double shRad(void) { static double r = -1; if (r < 0) { const char *e = getenv("JDH_SHR"); r = e ? atof(e) : 90; if (r < 2) r = 2; } return OPX_SHLV >= 2 && GLON ? r * SH_FAR : r; }
static int shCams(double zmin, double zmax, int smax) {
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}, ll = sqrt(dot3(L, L)); if (ll < 1e-6) return 0; for (int q = 0; q < 3; q++) { shL[q] = L[q] / ll; shF[q] = -shL[q]; } shLl = ll;
    const char *e = getenv("JDH_SHS"); int S = e ? atoi(e) : 2048; if (S < 256) S = 256; if (S > smax) S = smax; S &= ~3; shS = S;
    e = getenv("JDH_SHR"); double rad = e ? atof(e) : 90; if (rad < 2) rad = 2;
    double rfar = rad * SH_FAR; while (rad > 4 && rad * 0.70710678 > zmax * 1.1) rad *= 0.70710678;   /* 장면이 다 들어오는 만큼만 (단계로 — 매 프레임 바뀌면 가장자리가 흔들림) */
    double up[3] = {0, 1, 0}; cross3(shF, up, shR); if (dot3(shR, shR) < 1e-8) { double z[3] = {0, 0, -1}; cross3(shF, z, shR); } norm3(shR); cross3(shR, shF, shU);
    while (rfar > 4 && rfar * 0.70710678 > zmax * 1.1) rfar *= 0.70710678;
    shNC = getenv("JDH_SHONE") ? 1 : OPX_SHLV >= 2 && rfar > rad * 1.4 ? 3 : 2; if (zmin > zmax) zmin = 0;   /* 0 = 먼 곳 · 1 = 가까운 곳 · 2 = 더 먼 곳 (단계 2 · 3 이고 장면이 그만큼 넓을 때) */
    for (int k = 0; k < shNC; k++) { ShCam *C = &SHC[k]; C->rad = k == 2 ? rfar : k ? rad * 0.2 : rad; double zc = C->rad * 0.7; if (k == 1 && zmin + C->rad * 0.5 > zc) zc = zmin + C->rad * 0.5;
        C->tx = C->rad * 2 / S; C->fl = S * 0.5 * SH_D / C->rad; for (int q = 0; q < 3; q++) C->Cc[q] = C3E[q] + C3F[q] * zc;
        double cr = dot3(C->Cc, shR), cu = dot3(C->Cc, shU), dr = floor(cr / C->tx) * C->tx - cr, du = floor(cu / C->tx) * C->tx - cu;
        for (int q = 0; q < 3; q++) { C->Cc[q] += shR[q] * dr + shU[q] * du; C->E[q] = C->Cc[q] + shL[q] * SH_D; } }
    return 1;
}
/* 그림자 지도 한 장의 칸 나눔 (GL · WebGL 같은 것) — 너비 2S
 *   해: 먼 곳 (0, 0) · 가까운 곳 (S, 0) · 더 먼 곳 (0, S)
 *   빛 (opx.setLightShadow): 그 아래 빛마다 2 × 3 칸 (칸 하나 = S/4) · 점광 = 여섯 면 · 원뿔 빛 = 2 × 2 칸을 합친 한 장
 *   빛의 지도는 둘레 물체가 그대로면 다시 그리지 않음 (물체 값으로 만든 열쇠가 같을 때) · 뼈가 움직이는 모델 · 매번 흘려 그리는 삼각형이 닿으면 매 프레임 */
typedef struct { double E[3], R[3], U[3], F[3], C[3]; float fl, n, f, rad; int x, y, S, sun, i0, ni; double lr; } ShVw;   /* sun = 해 (네모로 거름) · 아니면 lr = 빛이 닿는 거리 */
static ShVw SHV[3 + 24]; static int nSHV, *SHI, nSHI, capSHI; static int shW, shH, shAll; static float SHU[112];
typedef struct { unsigned long long key, id, fk[6]; int L; } LsB;   /* fk = 면마다의 열쇠 (바뀐 쪽 면만 다시 그림) */ static LsB LSB[4];
static int LSn, LSid[4]; static float LSk[4];   /* 이번 프레임에 그림자를 드리우는 optix 빛 (OLV 번호 · 세기 — 다섯째 빛이 가까워지면 서서히 바뀌게) */
static int lsOff(void) { static int off = -1; if (off < 0) off = getenv("JDH_NOLSHADOW") != NULL; return off; }
/* 화면에 닿는 빛 가운데 카메라에 가까운 넷 (불꽃처럼 잠깐 켜지는 빛은 빼고) */
static void lsPick(double frNW, double frNH) {
    LSn = 0; if (!OPX_LSH || !PXON() || MIRP || ENV_CAP || !nOLV || lsOff()) return;
    int id[OPX_MAX], n = 0; double dk[OPX_MAX];
    for (int L = 0; L < nOLV; L++) { if (L >= SPK_I0 && L < SPK_I0 + SPK_NL) continue; const OLx *o = &OLV[L]; double d[3] = {o->p[0] - C3E[0], o->p[1] - C3E[1], o->p[2] - C3E[2]}, r = sqrt(o->r2), cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)}; int out = cc[2] < -r;
        for (int k = 0; k < 4 && !out; k++) if (frPlane(k, cc) < -r * (k < 2 ? frNW : frNH)) out = 1; if (out) continue;
        dk[L] = sqrt(dot3(d, d)) - r; id[n++] = L; }
    for (int i = 1; i < n; i++) { int x = id[i], j = i; while (j > 0 && dk[id[j - 1]] > dk[x]) { id[j] = id[j - 1]; j--; } id[j] = x; }
    LSn = n > 4 ? 4 : n;
    for (int i = 0; i < LSn; i++) { LSid[i] = id[i]; double w = fmax(0.5, 0.1 * sqrt(OLV[id[i]].r2)); LSk[i] = n > 4 ? (float)fmin(1, fmax(0, (dk[id[4]] - dk[id[i]]) / w)) : 1; }
}
/* 그 빛들이 닿는 거리 안의 물체인가 (화면 밖이어도 그림자를 드리울 수 있음) */
static int lsNear(const double *P, double R) {
    for (int i = 0; i < LSn; i++) { const OLx *o = &OLV[LSid[i]]; double d[3] = {P[0] - o->p[0], P[1] - o->p[1], P[2] - o->p[2]}, r = sqrt(o->r2) + R; if (dot3(d, d) < r * r) return 1; }
    return 0;
}
static void shIdx(int i) { if (nSHI >= capSHI) { capSHI = capSHI ? capSHI * 2 : 1024; SHI = jb_realloc(SHI, sizeof(int) * capSHI); } SHI[nSHI++] = i; }
static unsigned long long shHash(unsigned long long h, const void *p, size_t n) { const unsigned char *b = p; for (; n >= 4; n -= 4, b += 4) { unsigned w; memcpy(&w, b, 4); h = (h ^ w) * 1099511628211ull; h ^= h >> 29; } return h; }
#define SH_LN(r) fmax(0.03, (r) * 0.002)
#define SH_GB 0.97   /* 칸 가장자리를 조금 남김 (이웃한 면의 그림자가 끊겨 보이지 않게) */
static const double SH_FC[6][3][3] = {   /* 점광 여섯 면: 오른쪽 · 위 · 앞 (+x −x +y −y +z −z · 셰이더 lsV 와 같은 차례) */
    {{0, 0, 1}, {0, 1, 0}, {1, 0, 0}}, {{0, 0, -1}, {0, 1, 0}, {-1, 0, 0}}, {{1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, -1, 0}}, {{-1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {{1, 0, 0}, {0, 1, 0}, {0, 0, -1}}};
static int shStreamNear(const double *p, double r);
/* 이번 프레임의 그림자 계획 → SHV (그릴 칸) · SHI (칸마다 그릴 붙박이 항목 번호) · SHU (셰이더 값) · 0 = 그림자 없음 · 항목 = RIT[0 … nRIT) */
static int shPlan(double zmin, double zmax, int mx) {
    nSHV = nSHI = 0; memset(SHU, 0, sizeof SHU); static int off = -1; if (off < 0) off = getenv("JDH_NOSHADOW") != NULL; if (off || MIRP || !nRIT) return 0;
    static int noCul = -1; if (noCul < 0) noCul = getenv("JDH_NOSHCULL") != NULL;
    int lsRow = OPX_LSH && PXON() && nOPX > SPK_NL && !lsOff(); if (ENV_CAP) LSn = 0; int smax = OPX_SHLV >= 2 || lsRow ? (int)(mx / 2.75) : mx / 2;
    int sun = OPX_SHADOW && shCams(zmin, zmax, smax); if (!sun && !LSn) return 0;
    if (!sun) { const char *e = getenv("JDH_SHS"); int S = e ? atoi(e) : 2048; if (S < 256) S = 256; if (S > smax) S = smax; shS = S & ~3; }
    int S = shS, c = S / 4, hs = OPX_SHADOW ? (OPX_SHLV >= 2 ? 2 * S : S) : 0, W = 2 * S, H = hs + (lsRow ? 3 * c : 0); if (H < 1) H = 1;
    if (W != shW || H != shH) { shAll = 1; shW = W; shH = H; } if (shAll) { for (int k = 0; k < 3; k++) SHRU[k].ok = 0; for (int k = 0; k < 4; k++) LSB[k].key = 0; shAll = 0; }
    float *u = SHU; u[1] = (float)S; u[27] = (float)W; u[28] = (float)H; u[29] = (float)OPX_SHLV; u[31] = (float)LSn; u[106] = (float)c;
    if (sun) { const ShCam *C = &SHC[0], *Q = &SHC[1], *Z = &SHC[2]; int re[3] = {shReuse(0), 0, shNC > 2 ? shReuse(2) : 1};
        u[0] = 1; u[2] = (float)C->rad; u[3] = (float)C->fl; u[4] = (float)((SH_FR + SH_N) / (SH_FR - SH_N)); u[5] = (float)(-2 * SH_FR * SH_N / (SH_FR - SH_N)); u[6] = (float)CAM3.amb; u[7] = (float)shLl; u[26] = (float)C->tx;
        for (int q = 0; q < 3; q++) { u[8 + q] = WOF(C->E[q], q); u[11 + q] = (float)shR[q]; u[14 + q] = (float)shU[q]; u[17 + q] = (float)shF[q]; u[20 + q] = WOF(C->Cc[q], q); u[23 + q] = (float)shL[q]; }
        if (shNC > 1) { u[32] = (float)Q->rad; u[33] = (float)Q->fl; u[34] = (float)Q->tx; for (int q = 0; q < 3; q++) { u[35 + q] = WOF(Q->E[q], q); u[38 + q] = WOF(Q->Cc[q], q); } }
        if (shNC > 2) { u[41] = (float)Z->rad; u[42] = (float)Z->fl; u[43] = (float)Z->tx; for (int q = 0; q < 3; q++) { u[44 + q] = WOF(Z->E[q], q); u[47 + q] = WOF(Z->Cc[q], q); } }
        for (int k = 0; k < shNC; k++) { if (re[k]) continue; const ShCam *K = &SHC[k]; ShVw *v = &SHV[nSHV++]; memset(v, 0, sizeof *v); memcpy(v->E, K->E, 24); memcpy(v->R, shR, 24); memcpy(v->U, shU, 24); memcpy(v->F, shF, 24); memcpy(v->C, K->Cc, 24);
            v->fl = (float)K->fl; v->n = SH_N; v->f = SH_FR; v->rad = (float)K->rad; v->S = S; v->x = k == 1 ? S : 0; v->y = k == 2 ? S : 0; v->sun = 1; v->i0 = nSHI;
            double cx = WOF(K->Cc[0], 0), cy = K->Cc[1], cz = WOF(K->Cc[2], 2);   /* 이 지도 칸에 닿는 것만 (빛에서 본 네모 밖은 뺌) */
            for (int i = 0; i < nRIT; i++) { const RItem *r = &RIT[i]; if (r->br > 0 && !noCul) { double dx = r->P[0] - cx, dy = r->P[1] - cy, dz = r->P[2] - cz, m = K->rad + r->br; if (fabs(dx * shR[0] + dy * shR[1] + dz * shR[2]) > m || fabs(dx * shU[0] + dy * shU[1] + dz * shU[2]) > m) continue; } shIdx(i); }
            v->ni = nSHI - v->i0; } }
    /* 빛마다 칸 묶음 하나 — 지난 프레임에 쓰던 묶음을 그대로 (다시 안 그리려고) */
    int blk[4], used[4] = {0, 0, 0, 0}; unsigned long long idk[4];
    for (int i = 0; i < LSn; i++) { const OLx *o = &OLV[LSid[i]]; double pw[8] = {o->p[0], o->p[1], o->p[2], o->d[0], o->d[1], o->d[2], o->r2, o->spot ? o->c0 : -2}; idk[i] = shHash(1469598103934665603ull, pw, sizeof pw); blk[i] = -1;
        for (int b = 0; b < 4 && blk[i] < 0; b++) if (!used[b] && LSB[b].key && LSB[b].id == idk[i]) { blk[i] = b; used[b] = 1; } }
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < LSn; i++) for (int b = 0; b < 4 && blk[i] < 0; b++) if (!used[b] && (pass || LSB[b].L == LSid[i])) { blk[i] = b; used[b] = 1; }
    for (int i = 0; i < LSn; i++) { const OLx *o = &OLV[LSid[i]]; double r = sqrt(o->r2), nn = SH_LN(r), half = o->spot ? acos(fmax(-1, fmin(1, o->c0))) : 9; int cone = half < 1.2, b = blk[i], cs = cone ? 2 * c : c, x0 = b * 2 * c, y0 = hs;
        double fl = cone ? cs * 0.5 * SH_GB / tan(half + 0.01) : cs * 0.5 * SH_GB, B[3][3] = {{0}};
        if (cone) { memcpy(B[2], o->d, 24); norm3(B[2]); double up[3] = {0, 1, 0}; if (fabs(B[2][1]) > 0.98) { up[1] = 0; up[2] = -1; } cross3(B[2], up, B[0]); norm3(B[0]); cross3(B[0], B[2], B[1]); }
        u[50 + i * 4] = (float)x0; u[51 + i * 4] = (float)y0; u[52 + i * 4] = (float)cs; u[53 + i * 4] = LSk[i];
        u[66 + i * 4] = (float)((r + nn) / (r - nn)); u[67 + i * 4] = (float)(-2 * r * nn / (r - nn)); u[68 + i * 4] = (float)fl; u[69 + i * 4] = (float)cone; for (int q = 0; q < 3; q++) { u[82 + i * 3 + q] = (float)B[0][q]; u[94 + i * 3 + q] = (float)B[1][q]; }
        /* 닿는 거리 안의 항목 — 빛을 감싼 작은 물체 (전등 유리 · 갓 · 횃불 머리) 는 뺌 · 풀 (바람) · 먼 나무 그림은 뺌 */
        double lx = WOF(o->p[0], 0), ly = o->p[1], lz = WOF(o->p[2], 2), small = fmin(1.5, r * 0.04); int i0 = nSHI; unsigned long long h = 0; int dyn = shStreamNear(o->p, r); static unsigned long long *HV; static int hc; if (hc < nRIT) { hc = nRIT + 256; HV = jb_realloc(HV, sizeof *HV * (size_t)hc); }
        for (int k = 0; k < nRIT; k++) { const RItem *R = &RIT[k]; if (R->md > 1 || R->col[3] < 0.5f || R->n < 3) continue;
            if (R->br > 0) { double dx = R->P[0] - lx, dy = R->P[1] - ly, dz = R->P[2] - lz, dd = dx * dx + dy * dy + dz * dz, m = r + R->br; if (dd > m * m) continue; if (R->md == 1 && dd < R->br * R->br && (R->br < small || (dd < 0.01 * R->br * R->br && R->gl[0] + R->gl[1] + R->gl[2] > 0))) continue; }
            shIdx(k); unsigned long long w = shHash(1469598103934665603ull ^ R->buf, R->M, sizeof R->M); w = shHash(w, R->S, sizeof R->S); w = shHash(w, R->P, sizeof R->P); w = shHash(w, &R->df, sizeof R->df); if (R->sb) { static unsigned tick; tick++; w = shHash(w, &tick, sizeof tick); } HV[k] = w = w * 2 + (unsigned)R->n; h += w; }   /* 뼈가 움직이는 것 = 매번 다른 열쇠 */
        int cnt = nSHI - i0; h = (h ^ idk[i] ^ ((unsigned long long)WO_GEN << 40)) | 1; LsB *K = &LSB[b]; K->L = LSid[i];
        if (!dyn && K->key == h) { K->id = idk[i]; nSHI = i0; continue; } int keep = !dyn && K->key && K->id == idk[i]; K->key = dyn ? 1 : h; K->id = idk[i]; if (dyn) memset(K->fk, 0, sizeof K->fk);
        for (int fc = 0; fc < (cone ? 1 : 6); fc++) { ShVw *v = &SHV[nSHV++]; memset(v, 0, sizeof *v); memcpy(v->E, o->p, 24); memcpy(v->R, cone ? B[0] : SH_FC[fc][0], 24); memcpy(v->U, cone ? B[1] : SH_FC[fc][1], 24); memcpy(v->F, cone ? B[2] : SH_FC[fc][2], 24);
            v->fl = (float)fl; v->n = (float)nn; v->f = (float)r; v->S = cs; v->x = x0 + (cone ? 0 : fc % 2 * c); v->y = y0 + (cone ? 0 : fc / 2 * c); v->lr = r; v->i0 = nSHI;
            double tn = cs * 0.5 / fl, sc = sqrt(1 + tn * tn);
            for (int q = 0; q < cnt; q++) { int k = SHI[i0 + q]; const RItem *R = &RIT[k]; if (R->br > 0 && !noCul) { double d[3] = {R->P[0] - lx, R->P[1] - ly, R->P[2] - lz}, a = dot3(d, v->F), m = R->br * sc; if (a < -R->br || fabs(dot3(d, v->R)) > a * tn + m || fabs(dot3(d, v->U)) > a * tn + m) continue; } shIdx(k); }
            v->ni = nSHI - v->i0; unsigned long long fh = idk[i] ^ ((unsigned long long)WO_GEN << 40); for (int q = v->i0; q < nSHI; q++) fh += HV[SHI[q]]; fh |= 1;
            if (keep && K->fk[fc] == fh) { nSHI = v->i0; nSHV--; } else if (!dyn) K->fk[fc] = fh; } }
    { static int dbg = -1; if (dbg < 0) dbg = getenv("JDH_SHSTAT") != NULL; static int nf, nd; nd += nSHV; if (dbg && ++nf % 60 == 0) { fprintf(stderr, "[shadow] 판 %d × %d · 빛 %d · 이번 칸 %d · 평균 %.1f · 항목 %d\n", W, H, LSn, nSHV, nd / 60.0, nSHI); nd = 0; } }
    return 1;
}
static Img *skyImg(const char *path); static Img *ultMask(double *T); static int uIsModel(const char *t);
static const char *cloudFlat(void) { return uIsModel(SKY_CLOUD.tex) ? "terra/cloud.png" : SKY_CLOUD.tex; }   /* 납작한 구름 그림 (3D 모델을 준 것이면 내장 그림) */
static int skyOnNow(void); static double SKY_S[3], SKY_DAY;
/* 구름 그림자 값 16 개 (GL · WebGL 같은 것): 0 켬 · 1 2 깊이 식 · 3 초점 · 4 높이 · 5 그림 한 장 크기 · 6 진하기 · 7 사라지는 거리 · 8 ~ 10 해 쪽 · 11 12 그림 자리 · 13 14 그림 주소 (wasm) · 15 16 그림 크기 */
static Img *clImg;
static int clParams(double n, double f, float *u) {
    if (!SKY_CLOUD.on || MIRP) return 0;
    { static int off = -1; if (off < 0) off = getenv("JDH_NOCLOUDSH") != NULL || getenv("JDH_NOCLOUD") != NULL; if (off) return 0; }
    double dh = SKY_CLOUD.h - C3E[1]; if (dh <= 0.5) return 0;
    double L[3]; if (skyOnNow()) { if (!SKY_SUN.on) return 0; memcpy(L, SKY_S, sizeof L); } else { for (int q = 0; q < 3; q++) L[q] = CAM3.light[q]; }
    { double l = sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]); if (l < 1e-9) return 0; for (int q = 0; q < 3; q++) L[q] /= l; }
    double vis = (skyOnNow() ? SKY_DAY : 1) * fmin(1, (L[1] - 0.04) / 0.16); if (vis <= 0.01) return 0;
    double Tu = 0; Img *im = SKY_CLOUD.ult ? ultMask(&Tu) : skyImg(cloudFlat()); if (!im || !imgLoad(im) || !im->px || im->w < 2 || im->h < 2) return 0; clImg = im;
    double T = Tu > 0 ? Tu : fmax(30, 3 * dh), s = perf_now() / 1000.0, ox = SKY_CLOUD.dir[0] * SKY_CLOUD.rate * s, oz = SKY_CLOUD.dir[1] * SKY_CLOUD.rate * s;
    double of0 = (WO[0] - ox) / T, of1 = (WO[2] - oz) / T; of0 -= floor(of0); of1 -= floor(of1);   /* 원점 이동을 빼 둔 자리 → 그림 자리 (소수부만) */
    const char *ek = getenv("JDH_CLSK"); uintptr_t pa = (uintptr_t)im->px;
    u[0] = 1; u[1] = (float)((f + n) / (f - n)); u[2] = (float)(-2 * f * n / (f - n)); u[3] = (float)C3f; u[4] = (float)SKY_CLOUD.h; u[5] = (float)T; u[6] = (float)((ek ? atof(ek) : 0.45) * vis); u[7] = (float)(Tu > 0 ? Tu * 0.53 : 40 * dh);
    for (int q = 0; q < 3; q++) u[8 + q] = (float)L[q]; u[11] = (float)of0; u[12] = (float)of1; u[13] = (float)(pa & 0xFFFF); u[14] = (float)((pa >> 16) & 0xFFFF); u[15] = (float)im->w; u[16] = (float)im->h;
    return 1;
}
#ifndef JB_WASM
#include <SDL_opengl.h>
static struct {
    const GLubyte *(APIENTRY *GetString)(GLenum); void (APIENTRY *GetIntegerv)(GLenum, GLint *); GLboolean (APIENTRY *IsEnabled)(GLenum);
    void (APIENTRY *Enable)(GLenum); void (APIENTRY *Disable)(GLenum); void (APIENTRY *PolygonOffset)(GLfloat, GLfloat); void (APIENTRY *DepthMask)(GLboolean); void (APIENTRY *DepthFunc)(GLenum);
    void (APIENTRY *Clear)(GLbitfield); void (APIENTRY *ClearDepth)(GLdouble); void (APIENTRY *Viewport)(GLint, GLint, GLsizei, GLsizei); void (APIENTRY *DrawArrays)(GLenum, GLint, GLsizei);
    void (APIENTRY *EnableClientState)(GLenum); void (APIENTRY *BindTexture)(GLenum, GLuint); void (APIENTRY *DisableClientState)(GLenum);
    void (APIENTRY *TexParameteri)(GLenum, GLenum, GLint); void (APIENTRY *TexParameterf)(GLenum, GLenum, GLfloat); PFNGLGENERATEMIPMAPPROC GenerateMipmap; void (APIENTRY *Finish)(void);
    void (APIENTRY *Scissor)(GLint, GLint, GLsizei, GLsizei); void (APIENTRY *TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *); void (APIENTRY *TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *); void (APIENTRY *PixelStorei)(GLenum, GLint);
    PFNGLBLENDFUNCSEPARATEPROC BlendFuncSeparate; PFNGLACTIVETEXTUREPROC ActiveTexture;
    PFNGLCREATESHADERPROC CreateShader; PFNGLSHADERSOURCEPROC ShaderSource; PFNGLCOMPILESHADERPROC CompileShader; PFNGLGETSHADERIVPROC GetShaderiv; PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog;
    PFNGLCREATEPROGRAMPROC CreateProgram; PFNGLATTACHSHADERPROC AttachShader; PFNGLBINDATTRIBLOCATIONPROC BindAttribLocation; PFNGLLINKPROGRAMPROC LinkProgram; PFNGLGETPROGRAMIVPROC GetProgramiv;
    PFNGLUSEPROGRAMPROC UseProgram; PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation; PFNGLUNIFORM1IPROC Uniform1i; PFNGLUNIFORM2FPROC Uniform2f; PFNGLUNIFORM3FPROC Uniform3f; PFNGLUNIFORM3FVPROC Uniform3fv; PFNGLUNIFORM4FVPROC Uniform4fv; PFNGLUNIFORM4FPROC Uniform4f;
    PFNGLGENBUFFERSPROC GenBuffers; PFNGLBINDBUFFERPROC BindBuffer; PFNGLBUFFERDATAPROC BufferData; PFNGLDELETEBUFFERSPROC DeleteBuffers; PFNGLUNIFORM1FPROC Uniform1f; PFNGLUNIFORMMATRIX3FVPROC UniformMatrix3fv; void (APIENTRY *FrontFace)(GLenum); void (APIENTRY *CullFace)(GLenum);
    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray; PFNGLDISABLEVERTEXATTRIBARRAYPROC DisableVertexAttribArray; PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer;
    void (APIENTRY *VertexAttribDivisor)(GLuint, GLuint); void (APIENTRY *DrawArraysInstanced)(GLenum, GLint, GLsizei, GLsizei);   /* 없을 수 있음 (그러면 하나씩) */
} G;
static GLint glUrtm, glUrtd, glUrtv; static GLuint glProg, glProg2, glVbo; static float glAniso; static GLint glUbm, glUbd, glUbv; static GLuint bmT; static int bmW, bmH; static void (APIENTRY *glBlendEq)(GLenum);
static GLint glUdf, glUtz, glUvp, glUpj, glUtex, glUts, glUwn, glUwu, glUeye, glUwb, glUwl, glUwc;
#define GLA_P 1   /* 1 · 6 · 7: NVIDIA 호환 프로파일에서 고정 기능 배열 (0 꼭짓점 · 3 색 · 8 텍스쳐) 과 겹치지 않는 번호 */
#define GLA_C 6
#define GLA_T 7
#define GLA_F 11
#define GLA_W 12
static const GLuint GLI[8] = {2, 4, 5, 9, 10, 13, 14, 15};   /* 인스턴스 속성 (iM0 iM1 iM2 iS iP iC iG iU) */
static GLuint glIns; static int glInsOK;
static GLuint glSh(GLenum ty, const char *src) {
    GLuint s = G.CreateShader(ty); G.ShaderSource(s, 1, &src, NULL); G.CompileShader(s); GLint ok = 0; G.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char lg[512] = ""; G.GetShaderInfoLog(s, sizeof lg, NULL, lg); rt_sys("GLManager: 셰이더 오류 — %s", lg); return 0; }
    return s;
}
static void shUni(GLuint p);
/* 붙박이 프로그램 두 판: 0 = 가벼운 판 (그림자 · 현실적인 재질을 쓰지 않는 프레임 — 그 부분을 아예 뺌) · 1 = 다 있는 판 (처음 필요할 때 만듦) */
static const char *glVS2; static char *glFS2; static GLuint glProgA, glProgB; static int glProgBt; static int shOn, lsOn;
/* 깊이만 쓰는 판 (그림자 지도 · 깊이 먼저 깔기): 0 = 꽉 찬 것 (버림 없음 → GPU 가 화소 계산을 건너뜀) · 1 = 잎 · 디더 (버릴 화소만 고름) · JDH_NODEPTHPROG=1 끔 */
static GLuint glProgD[2]; static int glProgDt; static int DEPTHP, DEPKEEP, PREP;   /* DEPTHP = 지금 그리는 깊이 판 (1 · 2) · DEPKEEP = 깊이를 지우지 않음 */
static GLuint rtProgLink(GLuint v2, GLuint f2);
static int rtDepOK(void) {
    if (!glProgDt) { glProgDt = 1; if (getenv("JDH_NODEPTHPROG")) return 0;
        static const char *F0 = "#version 120\nvoid main() { gl_FragColor = vec4(1.0); }\n";
        static const char *F1 = "#version 120\nuniform sampler2D uS; uniform int uTex; uniform vec2 uTs, uTz; uniform float uDf; varying vec2 vT; varying float vDf;\n"
            "void main() { float df_ = uDf + vDf; if (df_ != 0.0) { float dh = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); if (df_ > 0.0 ? dh >= df_ : dh < -df_) discard; }\n"
            "  if (uTex == 2) { float a = texture2D(uS, vT * uTs, 0.75).a; vec2 g = vT * uTs * uTz; float md = max(dot(dFdx(g), dFdx(g)), dot(dFdy(g), dFdy(g))), lod = max(0.0, 0.5 * log2(max(md, 1e-8)) + 0.75); if (a * (1.0 + lod * 0.25) < 0.5) discard; } gl_FragColor = vec4(1.0); }\n";
        for (int k = 0; k < 2; k++) { GLuint v = glSh(GL_VERTEX_SHADER, glVS2), f = v ? glSh(GL_FRAGMENT_SHADER, k ? F1 : F0) : 0; glProgD[k] = f ? rtProgLink(v, f) : 0; } }
    return glProgD[0] && glProgD[1];
}
static GLuint rtProgMk(int full) {
    const char *DF = full ? "#define SHQ (uShOn > 0)\n#define LSQ (uLsN > 0)\n#define PBQ true\n" : "#define SHQ false\n#define LSQ false\n#define PBQ false\n"; char *src = jb_alloc(strlen(DF) + strlen(glFS2) + 1);
    { const char *b = glFS2, *e = strchr(b, '\n'); size_t k = (size_t)(e - b) + 1; memcpy(src, b, k); strcpy(src + k, DF); strcat(src, b + k); }   /* #version 줄 뒤에 */
    GLuint v2 = glSh(GL_VERTEX_SHADER, glVS2), f2 = v2 ? glSh(GL_FRAGMENT_SHADER, src) : 0; free(src); if (!f2) return 0;
    return rtProgLink(v2, f2);
}
static GLuint rtProgLink(GLuint v2, GLuint f2) {
    GLuint P2 = G.CreateProgram(); G.AttachShader(P2, v2); G.AttachShader(P2, f2);
    G.BindAttribLocation(P2, GLA_P, "aP"); G.BindAttribLocation(P2, GLA_C, "aC"); G.BindAttribLocation(P2, GLA_T, "aT"); G.BindAttribLocation(P2, GLA_F, "aF");
    { static const char *INAM[8] = {"iM0", "iM1", "iM2", "iS", "iP", "iC", "iG", "iU"}; for (int q = 0; q < 8; q++) G.BindAttribLocation(P2, GLI[q], INAM[q]); }
    G.LinkProgram(P2); GLint ok2 = 0; G.GetProgramiv(P2, GL_LINK_STATUS, &ok2); if (!ok2) return 0;
    GLint pv2; G.GetIntegerv(GL_CURRENT_PROGRAM, &pv2); G.UseProgram(P2); G.Uniform1i(G.GetUniformLocation(P2, "uS"), 0); G.Uniform1i(G.GetUniformLocation(P2, "uPal"), 1); for (int q = 0; q < 10; q++) { char nm[8]; snprintf(nm, sizeof nm, q < 8 ? "uTL%d" : "uTW%d", q < 8 ? q : q - 8); G.Uniform1i(G.GetUniformLocation(P2, nm), 2 + q); } G.UseProgram((GLuint)pv2);
    return P2;
}
static void rtProgPick(void) {
    if (DEPTHP) { glProg2 = glProgD[DEPTHP - 1]; return; }
    int full = shOn || lsOn; for (int i = 0; i < nRIT && !full; i++) full = RIT[i].pb[0] > 0;
    if (full && !glProgBt) { glProgBt = 1; glProgB = rtProgMk(1); } glProg2 = full && glProgB ? glProgB : glProgA;
}
static int glInit(void) {
    SDL_RendererInfo ri; if (SDL_GetRendererInfo(ren, &ri) || !ri.name || strcmp(ri.name, "opengl")) { rt_sys("GLManager: OpenGL 그리기를 만들 수 없어 원래 그리기로 그립니다 (%s)", ri.name ? ri.name : "?"); return 0; }
#define GLP(n) if (!(*(void **)&G.n = SDL_GL_GetProcAddress("gl" #n))) { rt_sys("GLManager: gl" #n " 이 없어 원래 그리기로 그립니다"); return 0; }
    GLP(Scissor) GLP(TexImage2D) GLP(TexSubImage2D) GLP(PixelStorei) GLP(Finish) GLP(GetString) GLP(GetIntegerv) GLP(IsEnabled) GLP(Enable) GLP(Disable) GLP(PolygonOffset) GLP(DepthMask) GLP(DepthFunc) GLP(Clear) GLP(ClearDepth) GLP(Viewport) GLP(DrawArrays) GLP(EnableClientState) GLP(DisableClientState) GLP(BindTexture) GLP(TexParameteri) GLP(TexParameterf) GLP(GenerateMipmap)
    const char *ver = (const char *)G.GetString(GL_VERSION); int ma = 0, mi = 0; if (!ver || sscanf(ver, "%d.%d", &ma, &mi) != 2 || ma * 10 + mi < 33) { rt_sys("GLManager: OpenGL %s — 3.3 이상이 아니라 원래 그리기로 그립니다", ver ? ver : "?"); return 0; }
    GLint db = 0; G.GetIntegerv(GL_DEPTH_BITS, &db); if (db < 16) { rt_sys("GLManager: 깊이 버퍼가 없어 (%d 비트) 원래 그리기로 그립니다", (int)db); return 0; }
    GLP(BlendFuncSeparate) GLP(ActiveTexture) GLP(CreateShader) GLP(ShaderSource) GLP(CompileShader) GLP(GetShaderiv) GLP(GetShaderInfoLog) GLP(CreateProgram) GLP(AttachShader) GLP(BindAttribLocation) GLP(LinkProgram) GLP(GetProgramiv)
    GLP(UseProgram) GLP(GetUniformLocation) GLP(Uniform1i) GLP(Uniform2f) GLP(Uniform3f) GLP(Uniform3fv) GLP(Uniform4fv) GLP(Uniform4f) GLP(GenBuffers) GLP(BindBuffer) GLP(BufferData) GLP(EnableVertexAttribArray) GLP(DisableVertexAttribArray) GLP(VertexAttribPointer) GLP(DeleteBuffers) GLP(Uniform1f) GLP(UniformMatrix3fv) GLP(FrontFace) GLP(CullFace)
#undef GLP
    static const char *VS =
        "#version 120\nattribute vec3 aP; attribute vec4 aC; attribute vec2 aT; attribute vec4 aF; attribute vec3 aW; uniform vec2 uVp, uJt; uniform vec4 uPj; varying vec4 vC; varying vec2 vT; varying vec4 vF; varying vec3 vW;\n"
        "void main() { float z = aP.z; gl_Position = vec4((aP.x * uPj.z / uVp.x * 2.0 - 1.0) * z, (1.0 - aP.y * uPj.w / uVp.y * 2.0) * z, z * uPj.x + uPj.y, z); gl_Position.xy += uJt * z; vC = aC; vT = aT; vF = aF; vW = aW; }\n";
    static const char *FSH1 = "#version 120\nvarying vec4 vC; varying vec2 vT; varying vec4 vF; varying vec3 vW; const float vDf = 0.0;\n";
    static const char *FSH2 = "#version 120\nuniform vec4 uCp; varying vec4 vC; varying vec2 vT; varying vec3 vW; varying vec4 vG; varying vec3 vL; varying float vDf; vec4 vF; uniform float uExr, uGn; uniform vec3 uExf;\n"
        "varying vec3 vN; varying vec4 vB; varying vec4 vK; varying float vPx; uniform vec3 uLt; uniform float uAmb; uniform int uLn; uniform vec4 uLp[16], uLc[16], uLd[16]; uniform vec4 uMt; uniform vec3 uMk, uMg; uniform int uLon; uniform vec4 uLo[16], uLoC[16];\n";
    static const char *FS =
        "uniform sampler2D uS; uniform int uTex; uniform vec2 uTs, uTz; uniform float uDf; vec4 C0; bool PB_ = false;\n"
        "uniform int uBm; uniform sampler2D uBd; uniform vec2 uBv;\n"   /* 섞기 방식 (opx.setBlendMode) · uBd = 그리기 전 화면 (오버레이 · 색만 · 밝기만) */
        "vec4 bmo(vec4 c) { if (uBm <= 0) return c; if (uBm == 1 || uBm == 3 || uBm == 5) return vec4(c.rgb * c.a, c.a); if (uBm == 2) return vec4(mix(vec3(1.0), c.rgb, c.a), 1.0);\n"
        "  vec3 d = texture2D(uBd, gl_FragCoord.xy / uBv).rgb, s = c.rgb, r; vec3 Y = vec3(0.299, 0.587, 0.114); float ld = dot(d, Y), ls = dot(s, Y);\n"
        "  if (uBm == 4) r = mix(2.0 * d * s, 1.0 - 2.0 * (1.0 - d) * (1.0 - s), step(0.5, d)); else if (uBm == 6) r = s + (ld - ls); else r = d + (ls - ld);\n"
        "  return vec4(clamp(r, 0.0, 1.0), c.a); }\n"
        "uniform int uWn, uWu; uniform vec3 uEye; uniform vec4 uWb[4]; uniform vec4 uWl[4]; uniform vec3 uWc[4];\n"
        "uniform int uTdN; uniform sampler2D uTL0, uTL1, uTL2, uTL3, uTL4, uTL5, uTL6, uTL7, uTW0, uTW1; uniform vec4 uTdO, uTdH, uTdT[8]; uniform float uTdB;\n"
        /* 가까운 땅 직접 칠하기: 원래 겹 그림 ÷ 구운 해상도로 흐린 겹 그림 (몫은 꼭짓점 몫 그림) → 구운 그림에 곱함 · 비탈은 법선 쪽 면에 투영 */
        "vec3 tdet() { vec3 dx = dFdx(vW), dy = dFdy(vW), an = abs(cross(dx, dy)); bool top = an.y >= max(an.x, an.z), sx = an.x > an.z;\n"
        "  vec2 p = top ? vW.xz : (sx ? vec2(vW.z, -vW.y) : vec2(vW.x, -vW.y)), px = top ? dx.xz : (sx ? vec2(dx.z, -dx.y) : vec2(dx.x, -dx.y)), py = top ? dy.xz : (sx ? vec2(dy.z, -dy.y) : vec2(dy.x, -dy.y)); float m2 = max(dot(px, px), dot(py, py));\n"
        "  float dist = length(vW - uEye); if (dist > uTdH.z) return vec3(1.0); vec2 wu = vec2((vW.x - uTdO.x) * uTdO.z, (vW.z - uTdO.y) * uTdO.w); if (uTdH.x < 0.0) { vec2 nn = 0.5 / -uTdH.xy; wu = (floor(wu * nn) + 0.5) / nn; } else wu += uTdH.xy; vec4 w0 = texture2D(uTW0, wu), w1 = texture2D(uTW1, wu); vec3 hi = vec3(0.0), lo = vec3(0.0);\n"
        "  #define TL(k, S, W) if (uTdT[k].y > 0.0 && W > 0.004) { vec2 uv = p * uTdT[k].x + (top ? uTdT[k].zw : vec2(sx ? uTdT[k].w : uTdT[k].z, 0.0)); float al = 0.5 * log2(max(m2 * uTdT[k].x * uTdT[k].x * uTdT[k].y * uTdT[k].y, 1e-10)), lb = log2(max(uTdT[k].y * uTdT[k].x / uTdB, 1e-6)); vec3 h = texture2D(S, uv).rgb; hi += W * h; lo += W * (lb > al + 0.2 ? texture2D(S, uv, lb - al).rgb : h); }\n"
        "  TL(0, uTL0, w0.r) TL(1, uTL1, w0.g) TL(2, uTL2, w0.b) TL(3, uTL3, w0.a) TL(4, uTL4, w1.r) TL(5, uTL5, w1.g) TL(6, uTL6, w1.b) TL(7, uTL7, w1.a) \n"
        "  #undef TL\n"
        "  if (uTdH.w > 0.5) return uTdH.w < 1.5 ? hi : uTdH.w < 2.5 ? lo : uTdH.w < 3.5 ? w0.rgb : vec3(w0.a, w1.r, w1.g);\n"
        "  float lh = dot(hi, vec3(0.299, 0.587, 0.114)), ll = dot(lo, vec3(0.299, 0.587, 0.114)); if (ll < 0.02) return vec3(1.0); float lr = clamp(lh / ll, 0.3, 2.5); vec3 r = mix(vec3(lr), clamp(hi / max(lo, vec3(0.04)), 0.5, 2.0), 0.25); return mix(vec3(1.0), r, 1.0 - smoothstep(0.6 * uTdH.z, uTdH.z, dist)); }\n"
        "uniform vec4 uWq, uWk[4]; vec4 wK = vec4(1.0, 0.0, 0.0, 0.0); float wS = 1.0;\n"
        "vec2 wqH(vec2 c, float n) { c = mod(c, n); vec3 q = fract(vec3(c.xyx) * vec3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return fract((q.xx + q.yz) * q.zy); }\n"
        "float wqN(vec2 p, float n) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(wqH(i, n).x, wqH(i + vec2(1.0, 0.0), n).x, f.x), mix(wqH(i + vec2(0.0, 1.0), n).x, wqH(i + vec2(1.0, 1.0), n).x, f.x), f.y); }\n"
        "float wqE(vec2 p, float n, float t) { vec2 i = floor(p), f = p - i; float a = 9.0, b = 9.0; for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 g = vec2(float(x), float(y)), h = wqH(i + g, n), d = g + 0.5 + 0.42 * sin(t + 6.2831853 * h) - f; float m = length(d); if (m < a) { b = a; a = m; } else if (m < b) b = m; } return b - a; }\n"
        "float wqNet(vec2 p, float soft) { float t = wK.y, px = max(length(dFdx(p)), length(dFdy(p))); p += 0.9 * (vec2(wqN(p / 4.0 + vec2(0.09 * t, 0.0), 512.0), wqN(p / 4.0 + vec2(37.0, 0.09 * t), 512.0)) - 0.5) * 2.0 + 0.95 * (vec2(wqN(p, 2048.0), wqN(p + 19.0, 2048.0)) - 0.5) + 0.42 * sin(p.yx * 1.69961 + vec2(0.31, -0.27) * t + vec2(0.0, 1.7)) + 0.17 * sin(p.yx * 3.89937 + vec2(-0.6, 0.5) * t);\n"
        "  float k = px / 2.0, fk = 1.0 - smoothstep(0.012, 0.075, k), e = wqE(p / 2.0, 1024.0, 0.8 * t), w = 0.03 + soft + 2.0 * k; return (1.0 - smoothstep(0.0, w, e)) * (0.03 + soft) / w * fk; }\n"
        "vec3 wqT(vec3 wc, float x) { float m = max(wc.r, max(wc.g, wc.b)); vec3 r = 1.0 - wc / max(m, 0.02); return exp(-x * (0.5 + 1.7 * r * sqrt(r))); } vec3 wqS(vec3 wc, float d) { vec3 t = wqT(wc, 1.0); return mix(wc, t * 0.84 / max(t.r, max(t.g, t.b)), 0.8 * exp(-0.55 * d)); }\n"
        "void wqSurf(inout vec4 c) { float bd = 1e9; for (int k = 0; k < 4; k++) if (k < uWn && uWl[k].z > 0.5 && vW.x >= uWb[k].x && vW.x <= uWb[k].y && vW.z >= uWb[k].z && vW.z <= uWb[k].w && abs(vW.y - uWl[k].x) < bd) { bd = abs(vW.y - uWl[k].x); wK = uWk[k]; wS = uWl[k].w; } if (bd > 1e8 || wK.x <= 0.0) return;\n"
        "  vec2 p = vW.xz * wS + wK.zw; float br = smoothstep(0.38, 0.72, 0.6 * wqN(p / 2.0 + vec2(0.10 * wK.y, 7.0), 1024.0) + 0.4 * wqN(p * 1.0 + vec2(3.0, -0.16 * wK.y), 2048.0)); float n = min(1.0, 1.3 * wqNet(p, 0.0)) * br * 0.8 + 0.10 * wqNet(p, 0.22) * br; n = min(0.95, n * wK.x); float l = clamp(dot(c.rgb, vec3(0.4)) + 0.55, 0.0, 1.0); c.rgb = mix(c.rgb, vec3(0.86, 0.97, 0.97) * l, n); c.a = max(c.a, n); }\n"
        "uniform vec4 uWf[24];\n"
        "void wqWake(inout vec4 c) { float f = 0.0, g = 0.0; for (int i = 0; i < 24; i++) { vec4 w = uWf[i]; if (w.w <= 0.0) break; vec2 d = vW.xz - w.xy; float q = dot(d, d) / (w.z * w.z); if (q < 9.0) { f += w.w * exp(-2.0 * q); float e = (sqrt(q) - 1.6) / 0.17; g += w.w * exp(-e * e); } }\n"
        "  if (f + g < 0.01) return; f = 1.0 - exp(-1.3 * f); vec2 p = vW.xz + uWq.zw; float t = uWq.y, n = 0.4 * wqN(p * 3.0 + vec2(0.35 * t, 0.0), 6144.0) + 0.35 * wqN(p * 7.0 - vec2(0.0, 0.5 * t), 14336.0) + 0.25 * wqN(p * 17.0 + vec2(0.4 * t), 34816.0);\n"
        "  float fo = smoothstep(0.66, 1.25, f * 0.75 + n * 0.75) * min(1.0, 2.0 * f) * 0.8, mk = (uWq.x > 2.5 ? 0.62 : 0.3) * f, rg = uWq.x > 2.5 ? 0.4 * min(1.0, g) * smoothstep(0.3, 0.7, n) : 0.0, l = clamp(dot(c.rgb, vec3(0.4)) + 0.55, 0.0, 1.0);\n"
        "  c.rgb = mix(c.rgb, vec3(0.60, 0.93, 0.90) * l, mk); fo = max(fo, rg); c.rgb = mix(c.rgb, vec3(0.95, 1.0, 1.0) * l, fo); c.a = max(c.a, max(fo, mk)); }\n"
        "vec3 wat(inout vec4 c, out vec3 wc) { wc = vec3(0.0); if (uWn == 0) return vec3(0.0); if (uWq.x > 1.5 && uTex == 0 && vT.x > 8000.0) { wqSurf(c); wqWake(c); } vec3 d = vW - uEye; float dist = length(d), L = 0.0, lv = 0.0, ka = 0.0, wq = 0.0; int j = uWu;\n"
        "  if (j < 0) for (int k = 0; k < 4; k++) if (j < 0 && k < uWn && vW.x >= uWb[k].x && vW.x <= uWb[k].y && vW.z >= uWb[k].z && vW.z <= uWb[k].w && vW.y < uWl[k].x) j = k;\n"
        "  if (j < 0) return vec3(0.0);\n"
        "  for (int k = 0; k < 4; k++) if (k == j) { lv = uWl[k].x; ka = uWl[k].y; wq = uWl[k].z; wS = uWl[k].w; wK = uWk[k]; wc = uWc[k]; }\n"
        "  if (uWu < 0) { float dy = uEye.y - vW.y; L = dy > 1e-6 ? dist * (lv - vW.y) / dy : dist; }\n"
        "  else { float dy = vW.y - uEye.y; L = (vW.y < lv || dy <= 0.661 * dist) ? dist : dist * (lv - uEye.y) / dy; }\n"
        "  L = clamp(L, 0.0, dist); if (uWq.x < 0.5 || wq < 0.5) return vec3(1.0 - exp(-ka * L)); vec2 p = vW.xz + uWq.zw;\n"
        "  if (uWq.x > 2.5) ka *= 0.55 + 0.9 * smoothstep(0.25, 0.75, 0.65 * wqN(p / 32.0, 64.0) + 0.35 * wqN(p / 8.0 + 5.0, 256.0));\n"
        "  float dp = lv - vW.y; if (uWq.x > 1.5 && dp > 0.0 && wK.x > 0.0) c.rgb *= 1.0 + 0.45 * wK.x * wqNet((vW.xz + 0.35 * dp) * wS + wK.zw, 0.16) * smoothstep(0.3, 0.7, wqN((vW.xz * wS + wK.zw) / 4.0 + vec2(11.0, 0.05 * wK.y), 512.0)) * exp(-0.5 * ka * dp) * smoothstep(0.0, 0.4, dp); vec3 T = wqT(wc, ka * L); wc = wqS(wc, ka * max(dp, 0.0)); return 1.0 - T; }\n"
        "vec4 fin(vec4 c) { float s = c.r + c.g + c.b + c.a; return s > -1e6 && s < 1e6 ? c : vec4(0.0); }\n"   /* 수가 아닌 값 (NaN) 화소 = 0 (8 비트 판에서는 저절로 0 · 실수 판에서는 블룸이 화면 가득 퍼뜨림) */
        "void shade() { float df_ = uDf + vDf; if (df_ != 0.0) { float dh = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); if (df_ > 0.0 ? dh >= df_ : dh < -df_) discard; }\n"
        "  vec4 c = C0; if (uTex >= 1 && !PB_) c *= uTex == 2 ? texture2D(uS, vT * uTs, 0.75) : texture2D(uS, vT * uTs); if (uTex == 2) { vec2 g = vT * uTs * uTz; float md = max(dot(dFdx(g), dFdx(g)), dot(dFdy(g), dFdy(g))), lod = max(0.0, 0.5 * log2(max(md, 1e-8)) + 0.75); c.a *= 1.0 + lod * 0.25; if (c.a < 0.5) discard; c.a = 1.0; } if (uTdN > 0 && uTex == 1) { if (uTdH.w > 0.5) c.rgb = tdet(); else c.rgb *= tdet(); } if (c.a < 0.004) discard; vec3 wc; vec3 w = wat(c, wc); if (uWu >= 0) c.rgb = mix(mix(c.rgb, vF.rgb, vF.a), wc, w); else c.rgb = mix(mix(c.rgb, wc, w), vF.rgb, vF.a); gl_FragColor = fin(bmo(c)); }\n";
    /* 해 그림자: 이 점 w · 법선 n → 햇빛이 닿는 몫 0 ~ 1 (지도 두 장) · shK = 이미 빛까지 셈한 색에 곱할 값 (둘레 빛은 남김) */
    static const char *SHG =
        "uniform int uShOn; uniform sampler2D uShM; uniform vec3 uShE, uShR, uShU, uShF, uShL, uShC, uSnE, uSnC; uniform vec4 uShP, uShQ; uniform vec3 uSnP;\n"
        "uniform vec3 uSfE, uSfC, uSfP; uniform vec4 uShA; uniform int uLsN; uniform vec4 uLsP[4], uLsZ[4]; uniform vec3 uLsR[4], uLsU[4];\n"
        /* 지도 칸 o 안의 자리 p: 3 × 3 쌍선형 */
        "float shB(vec2 p, vec2 o, float dr) { vec2 b = floor(p), f = p - b; float v = 0.0;\n"
        "  for (int j = 0; j < 4; j++) { float wy = j == 0 ? 1.0 - f.y : j == 3 ? f.y : 1.0; for (int i = 0; i < 4; i++) { float wx = i == 0 ? 1.0 - f.x : i == 3 ? f.x : 1.0; if (dr <= texture2D(uShM, (b + vec2(float(i) - 0.5, float(j) - 0.5) + o) * uShA.xy).r) v += wx * wy; } }\n"
        "  return v / 9.0; }\n"
        /* 거리에 따른 번짐 (단계 3): 가리는 것까지의 평균 거리를 재고, 멀수록 넓게 흐림 · k = (해 번짐, 빛 크기, 찾는 넓이 m) · tn = 면이 기운 정도 · 찾은 것이 없거나 좁으면 위의 고른 읽기 */
        "float shP(vec2 p, vec2 o, float S, float cz, float dr, vec2 ab, float ppm, vec3 k, float tn) { float no = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), R = clamp(k.z * ppm, 2.0, 28.0), zs = 0.0, c = 0.0;\n"
        "  for (int i = 0; i < 10; i++) { float r = sqrt((float(i) + 0.5) / 10.0) * R, a = float(i) * 2.3999632 + no; vec2 q = clamp(p + 0.5 + vec2(cos(a), sin(a)) * r, vec2(1.0), vec2(S - 1.0)); float zb = ab.y / (texture2D(uShM, (q + o) * uShA.xy).r * 2.0 - 1.0 - ab.x); if (zb < cz - (r + 1.0) * tn / ppm) { zs += zb; c += 1.0; } }\n"
        "  float h = shB(p, o, dr); if (c < 0.5) return h; zs /= c; float w = min((k.x + k.y / zs) * (cz - zs) * ppm, 32.0); if (w < 1.5) return h; float v = 0.0;\n"
        "  for (int i = 0; i < 24; i++) { float r = sqrt((float(i) + 0.5) / 24.0) * w, a = float(i) * 2.3999632 + no; vec2 q = clamp(p + 0.5 + vec2(cos(a), sin(a)) * r, vec2(1.0), vec2(S - 1.0)); float z = cz - r * tn / ppm; if ((ab.y / z + ab.x + 1.0) * 0.5 <= texture2D(uShM, (q + o) * uShA.xy).r) v += 1.0; }\n"
        "  return mix(h, v / 24.0, clamp((w - 1.5) / 1.5, 0.0, 1.0)); }\n"
        "float shT(vec3 w, vec3 E, float fl, vec2 o, float nl) { vec3 d = w - E; float S = uShP.x, cz = dot(d, uShF); vec2 p = vec2(dot(d, uShR), dot(d, uShU)) * fl / cz + 0.5 * S - 0.5; if (p.x < 2.0 || p.y < 2.0 || p.x > S - 4.0 || p.y > S - 4.0) return 1.0;\n"
        "  float dr = (uShQ.w / cz + uShQ.z + 1.0) * 0.5; if (uShA.z > 2.5) return shP(p, o, S, cz, dr, uShQ.zw, fl / cz, vec3(0.018, 0.0, 0.45), min(4.0, sqrt(max(0.0, 1.0 - nl * nl)) / max(nl, 0.05))); return shB(p, o, dr); }\n"
        "float shV(vec3 w, vec3 n) { float nl = dot(n, uShL); if (nl <= 0.0) return 1.0; float sn = 0.6 + 2.6 * sqrt(max(0.0, 1.0 - nl * nl)); vec3 hd = w - uShC; float ed = smoothstep(0.75, 1.0, length(hd - uShL * dot(hd, uShL)) / uShP.z), en = 1.0, v = 1.0;\n"
        "  if (uSnP.x > 0.0) { vec3 h2 = w - uSnC; en = smoothstep(0.75, 0.95, length(h2 - uShL * dot(h2, uShL)) / uSnP.x); if (en < 1.0) v = shT(w + n * (uSnP.z * sn), uSnE, uSnP.y, vec2(uShP.x, 0.0), nl); }\n"
        "  if (en > 0.0) { float vz = 1.0; if (uSfP.x > 0.0 && ed > 0.0) { vec3 h3 = w - uSfC; float e3 = smoothstep(0.75, 1.0, length(h3 - uShL * dot(h3, uShL)) / uSfP.x); if (e3 < 1.0) vz = mix(shT(w + n * (uSfP.z * sn), uSfE, uSfP.y, vec2(0.0, uShP.x), nl), 1.0, e3); }\n"
        "    float vf = ed < 1.0 ? mix(shT(w + n * (uShP.w * sn), uShE, uShP.y, vec2(0.0), nl), vz, ed) : vz; v = mix(v, vf, en); } return v; }\n"
        /* 빛 그림자 (opx.setLightShadow): 빛 k (자리 lp · 원뿔 방향 ld) 가 이 점에 닿는 몫 0 ~ 1 */
        "float lsV(int k, vec3 lp, vec3 ld, vec3 w, vec3 n) { vec4 P = uLsP[k], Z = uLsZ[k]; vec3 d = w - lp; float dl = length(d), nl = max(-dot(n, d) / max(dl, 1e-4), 0.05), st = sqrt(max(0.0, 1.0 - nl * nl)); d += n * (dl / Z.z * (0.8 + 2.6 * st)); vec2 p, o = P.xy; float cz;\n"
        "  if (Z.w > 0.5) { cz = dot(d, ld); p = vec2(dot(d, uLsR[k]), dot(d, uLsU[k])); } else { vec3 a = abs(d); if (a.x >= a.y && a.x >= a.z) { float s = d.x > 0.0 ? 1.0 : -1.0; cz = a.x; p = vec2(s * d.z, d.y); o.x += s > 0.0 ? 0.0 : P.z; }\n"
        "    else if (a.y >= a.z) { float s = d.y > 0.0 ? 1.0 : -1.0; cz = a.y; p = vec2(s * d.x, d.z); o += vec2(s > 0.0 ? 0.0 : P.z, P.z); } else { float s = d.z > 0.0 ? 1.0 : -1.0; cz = a.z; p = vec2(-s * d.x, d.y); o += vec2(s > 0.0 ? 0.0 : P.z, 2.0 * P.z); } }\n"
        "  if (cz < 0.02) return 1.0; p = clamp(p * Z.z / cz + 0.5 * P.z - 0.5, vec2(1.0), vec2(P.z - 3.0)); float dr = (Z.y / cz + Z.x + 1.0) * 0.5, v = uShA.z > 2.5 ? shP(p, o, P.z, cz, dr, Z.xy, Z.z / cz, vec3(0.0, 0.07, 0.12), min(4.0, st / nl)) : shB(p, o, dr); return mix(1.0, v, P.w); }\n"
        "float shK(vec3 w, vec3 n) { float v = shV(w, n); if (v >= 0.999) return 1.0; float k = uShQ.y * max(dot(n, uShL), 0.0); return clamp((uShQ.x + (1.0 - uShQ.x) * k * v) / max(1e-3, uShQ.x + (1.0 - uShQ.x) * k), 0.0, 1.0); }\n"
        "vec3 shFN(vec3 w, vec3 eye) { vec3 n = normalize(cross(dFdx(w), dFdy(w))); return dot(n, eye - w) < 0.0 ? -n : n; }\n";
    static const char *FSM1 = "uniform int uRtM; uniform sampler2D uRtD; uniform vec2 uRtV; uniform vec3 uCe, uCr, uCu, uCf; uniform vec3 uCv;\nvoid main() { if (uRtM > 0) { float zf = texture2D(uRtD, gl_FragCoord.xy / uRtV).b; bool f = zf > 0.0 && 1.0 / gl_FragCoord.w < zf * 0.9999; if ((uRtM == 1 && f) || (uRtM == 2 && !f)) discard; } C0 = vC; if (uShOn > 0 && vC.a > 0.98) { float z = 1.0 / gl_FragCoord.w; vec2 q = (gl_FragCoord.xy - uCv.xy * 0.5) / uCv.z * z; vec3 w = uCe + uCr * q.x + uCu * q.y + uCf * z; C0.rgb *= shK(w, shFN(w, uCe)); } shade(); }\n";
    /* 붙박이 지형: 조각 꼭짓점 (세계 자리 · 빛 · 먼 풀밭색) 은 GPU 에 한 번 올려 두고 카메라만 넘김 — 안개 · 먼 풀밭은 픽셀마다 (projPush 와 같은 식) */
    static const char *FSM2 =
        /* opx.setPixeLight: vPx 1 = 모델 (해 + 빛을 화소마다 · 보간한 법선) · 2 = 붙박이 지형 · 풀 (해는 꼭짓점 그대로 · optix 빛만 화소마다 · 화면 미분 법선) — opxF 와 같은 식 */
        "vec3 pxL(vec3 n) { vec3 lc = vec3(0.0); for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 d = uLp[k].xyz - vW; float dd = dot(d, d); if (dd > uLp[k].w) continue;\n"
        "    float dl = sqrt(dd), f = dl < 1e-6 ? 1.0 : max(0.0, dot(n, d) / dl); if (f <= 0.0) continue; float kk = 1.0 - dd / uLp[k].w; f *= 2.4 * uLc[k].w / (1.0 + dd / (16.0 * uLc[k].w)) * kk * kk;\n"
        "    if (uLd[k].w > -1.5 && dl > 1e-6) { float ca = -dot(d, uLd[k].xyz) / dl, c0 = uLd[k].w; if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } }\n"
        "    if (LSQ && k < uLsN) f *= lsV(k, uLp[k].xyz, uLd[k].xyz, vW, n); lc += f * uLc[k].rgb; }\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLon) break; vec3 d = uLo[k].xyz - vW; float dd = dot(d, d), dl = sqrt(dd), f = dl < 1e-9 ? 1.0 : max(0.0, dot(n, d) / dl); lc += f * uLo[k].w / (1.0 + dd / 16.0) * uLoC[k].rgb; }\n"   /* 광원 오브젝트 (예전 빛) — CPU 와 같은 식 */
        "  return lc; }\n"
        /* 금속 (거울 그림): metalCol 과 같은 식을 화소마다 — 하늘 · 땅 반사 + 해 반짝임 + optix 빛 반짝임 */
        "float SV_ = 1.0;\n"
        "vec3 mtl(vec3 n, vec3 base) { vec3 v = normalize(vW - uEye), r = reflect(v, n); float t = clamp((r.y + 0.6) / 1.0, 0.0, 1.0); t = t * t * (3.0 - 2.0 * t);\n"
        "  float rl = max(0.0, dot(r, uLt)), r2 = rl * rl, r4 = r2 * r2, sp = ((rl > 0.85 ? pow(rl, 60.0) * 320.0 : 0.0) + r4 * r4 * 40.0) * SV_; float q = clamp((uMt.w - 0.9) / 0.1, 0.0, 1.0), ex = 300.0 + 2700.0 * q, ka = 2.5 * (1.0 + 5.0 * q), kb = 0.4 * (1.0 - 0.9 * q); vec3 lg = vec3(0.0);\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 dl = uLp[k].xyz - vW; float dd = dot(dl, dl), R2 = 576.0 * uLc[k].w; if (dd > R2 || dd < 1e-10) continue; float s2 = dot(r, dl) / sqrt(dd); if (s2 <= 0.6) continue; float kk = 1.0 - dd / R2;\n"
        "    lg += uLc[k].rgb * uLc[k].w * (pow(s2, ex) * ka + pow(s2, 24.0) * kb) * kk * kk / (1.0 + dd * 0.05) * 3.0; }\n"
        "  return min(vec3(1.0), base * (1.0 - uMt.w) + uMt.rgb * (mix(uMg, uMk, t) + vec3(sp / 255.0) + lg) * uMt.w); }\n"
        "vec4 pxLit() { if (vPx < 1.5) { vec3 n = normalize(vN); if (SHQ) SV_ = shV(vW, n); float li = (uAmb + (1.0 - uAmb) * max(0.0, dot(n, uLt)) * SV_) * vK.a; if (uTex == 2) li = (uAmb + (1.0 - uAmb) * (0.62 * max(0.0, dot(n, uLt)) * SV_ + 0.38 * (0.55 + 0.45 * dot(n, uLt)) * (0.45 + 0.55 * SV_))) * vK.a; vec3 bc = min(vB.rgb * (vec3(li) + pxL(n)) + vK.rgb, vec3(1.0)); if (uMt.w > 0.0) bc = mtl(n, bc); return vec4(bc, vB.a); }\n"
        "  vec3 n = normalize(cross(dFdx(vW), dFdy(vW))); if (dot(n, uEye - vW) < 0.0) n = -n; return vec4(min(vC.rgb * (SHQ ? shK(vW, n) : 1.0) + vB.rgb * pxL(n), vec3(1.0)), vC.a); }\n"
        /* opx.setMaterial: 현실적인 재질 (금속 · 거칠기) — 선형 빛으로 셈 (GGX · 스미스 · 슐리크) · 둘레 빛은 하늘 · 땅 두 색을 거칠기만큼 섞음 · 정면에서 받은 빛의 밝기는 보통 재질과 같음
         *   uPb = (켬, 금속, 거칠기, 1 노말 · 2 가림거칠기금속 · 4 발광 그림) · uPe = (발광 색, 노말 세기) · 그림은 땅 겹 그림 자리 (uTL0 ~ 2) 를 같이 씀 (지형과 겹쳐 쓰는 일이 없음) */
        "uniform vec4 uPb, uPe; uniform float uHdr; uniform int uEnv; uniform sampler2D uEnA, uEnB; uniform vec3 uEnC, uEnL, uEnH;\n"
        /* 환경 반사: uEnA = 또렷한 둘레 그림 · uEnB = 거칠기별 흐린 그림 5 칸 + 받는 빛 1 칸 · uEnv 2 = 반사 구역 (상자 벽까지의 거리로 비치는 자리를 바로잡음) */
        "vec2 enU(vec3 d) { return vec2(atan(d.z, d.x) * 0.15915494 + 0.5, acos(clamp(d.y, -1.0, 1.0)) * 0.31830989); }\n"
        "vec3 enB(vec2 u, float k) { return texture2D(uEnB, vec2(u.x, (k * 64.0 + clamp(u.y * 64.0, 0.5, 63.5)) / 384.0)).rgb; }\n"
        "vec3 enR(vec3 r, float ro) { if (uEnv > 1) { vec3 t = max((uEnH - vW) / r, (uEnL - vW) / r); float k = min(t.x, min(t.y, t.z)); if (k > 0.0) r = normalize(vW + r * k - uEnC); }\n"
        "  vec2 u = enU(r); vec3 a = texture2D(uEnA, u).rgb, a2 = texture2D(uEnA, vec2(fract(u.x + 0.5) - 0.5, u.y)).rgb; if (abs(u.x - 0.5) > 0.25) a = a2;\n"
        "  if (ro < 0.15) return mix(a, enB(u, 0.0), clamp((ro - 0.05) / 0.1, 0.0, 1.0)); if (ro < 0.3) return mix(enB(u, 0.0), enB(u, 1.0), (ro - 0.15) / 0.15); if (ro < 0.5) return mix(enB(u, 1.0), enB(u, 2.0), (ro - 0.3) / 0.2);\n"
        "  if (ro < 0.7) return mix(enB(u, 2.0), enB(u, 3.0), (ro - 0.5) / 0.2); return mix(enB(u, 3.0), enB(u, 4.0), (ro - 0.7) / 0.3); }\n"
        "vec3 gx(vec3 n, vec3 v, vec3 l, float nv, float a, vec3 f0, vec3 dif, vec3 rad) { float nl = dot(n, l); if (nl <= 0.0) return vec3(0.0); vec3 h = normalize(v + l); float nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0), a2 = a * a;\n"
        "  float d = nh * nh * (a2 - 1.0) + 1.0, D = a2 / (d * d), V = 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 1e-4); vec3 F = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);\n"
        "  return (dif * (1.0 - F) + min(D * V, 200.0) * F) * rad * nl; }\n"
        "vec4 pbr() { vec4 tx = uTex >= 1 ? texture2D(uS, vT * uTs) : vec4(1.0); vec3 n = normalize(vN), v = normalize(uEye - vW); float me = uPb.y, ro = uPb.z, ao = 1.0, fl = uPb.w; bool fe = fl > 3.5; if (fe) fl -= 4.0; bool fo = fl > 1.5; if (fo) fl -= 2.0;\n"
        "  if (fl > 0.5) { vec3 p1 = dFdx(vW), p2 = dFdy(vW), q2 = cross(p2, n), q1 = cross(n, p1); vec2 a = dFdx(vT), b = dFdy(vT); vec3 T = q2 * a.x + q1 * b.x, B = q2 * a.y + q1 * b.y; float im = 1.0 / sqrt(max(max(dot(T, T), dot(B, B)), 1e-24)); vec3 m = texture2D(uTL0, vT).xyz * 2.0 - 1.0; m.xy *= uPe.w; if (dot(cross(p1, p2), n) < 0.0) im = -im; n = normalize(T * (im * m.x) - B * (im * m.y) + n * m.z); }\n"
        "  if (fo) { vec3 o = texture2D(uTL1, vT).rgb; ao = o.r; ro *= o.g; me *= o.b; } ro = clamp(ro, 0.045, 1.0); vec3 al = pow(vB.rgb * tx.rgb, vec3(2.2)), f0 = mix(vec3(0.04), al, me), dif = al * (1.0 - me); float nv = max(dot(n, v), 1e-3), a = ro * ro, A = pow(uAmb, 2.2), K = pow(vK.a, 2.2);\n"
        "  vec3 gn_ = normalize(vN); SV_ = (SHQ ? shV(vW, gn_) : 1.0) * smoothstep(0.0, 0.12, dot(gn_, uLt)); vec3 c = gx(n, v, uLt, nv, a, f0, dif, vec3((1.0 - A) * K * SV_));\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 d = uLp[k].xyz - vW; float dd = dot(d, d); if (dd > uLp[k].w || dd < 1e-10) continue; float dl = sqrt(dd), kk = 1.0 - dd / uLp[k].w, f = 2.4 * uLc[k].w / (1.0 + dd / (16.0 * uLc[k].w)) * kk * kk;\n"
        "    if (uLd[k].w > -1.5) { float ca = -dot(d, uLd[k].xyz) / dl, c0 = uLd[k].w; if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } }\n"
        "    if (LSQ && k < uLsN) f *= lsV(k, uLp[k].xyz, uLd[k].xyz, vW, normalize(vN)); c += gx(n, v, d / dl, nv, a, f0, dif, pow(uLc[k].rgb * f, vec3(2.2))); }\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLon) break; vec3 d = uLo[k].xyz - vW; float dd = dot(d, d); if (dd < 1e-10) continue; c += gx(n, v, d / sqrt(dd), nv, a, f0, dif, pow(uLo[k].w / (1.0 + dd / 16.0) * uLoC[k].rgb, vec3(2.2))); }\n"
        "  vec3 r = reflect(-v, n), S = pow(uMk, vec3(2.2)), Gd = pow(uMg, vec3(2.2)); float w = mix(0.12, 1.0, ro); vec3 ev = mix(Gd, S, smoothstep(-w, w, r.y + 0.05)), ir = vec3(mix(0.75, 1.2, n.y * 0.5 + 0.5)); if (uEnv > 0) { ev = enR(r, ro); ir = enB(enU(n), 5.0); }\n"
        "  vec4 q = ro * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04); float a4 = min(q.x * q.x, exp2(-9.28 * nv)) * q.x + q.y; vec2 ab = vec2(-1.04, 1.04) * a4 + q.zw;\n"
        "  c += (ev * (f0 * ab.x + ab.y) + dif * A * ir) * ao * K; vec3 em = pow(vK.rgb, vec3(2.2)); if (fe) em += pow(texture2D(uTL2, vT).rgb, vec3(2.2)) * uPe.rgb; else em += uPe.rgb; c += em;\n"
        "  c = pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); if (uHdr < 0.5) c = min(c, vec3(1.0)); return vec4(c, vB.a * tx.a); }\n"
        "void main() { if (uCp.w > -1e29 && dot(uCp.xyz, vW) < uCp.w) discard; C0 = vC; if (PBQ && vPx > 2.5) { PB_ = true; C0 = pbr(); } else if (vPx > 0.5 && (uLn > 0 || uLon > 0) || vPx > 0.5 && vPx < 1.5) C0 = pxLit(); else if (SHQ) { float sk_ = shK(vW, dot(vN, vN) > 0.1 ? normalize(vN) : shFN(vW, uEye)); C0.rgb *= uTex == 2 ? 0.4 + 0.6 * sk_ : sk_; } float dist = length(vW - uEye), A = 0.0; if (uExr > 0.0 && dist > uExr) A = min(1.0, (dist - uExr) / uExr); vec3 gc = uExf; float F = A;\n"
        "  if (uGn > 0.0 && vG.a > 0.002) { float t = clamp((dist - 0.45 * uGn) / (0.5 * uGn), 0.0, 1.0); t = t * t * (3.0 - 2.0 * t); float g = t * vG.a;\n"
        "    if (g > 0.0) { vec3 G3 = min(vG.rgb / vG.a * vL, vec3(1.0)); float B = 1.0 - (1.0 - g) * (1.0 - A); gc = (G3 * g * (1.0 - A) + uExf * A) / B; F = B; } }\n"
        "  vF = vec4(gc, F); shade(); }\n";
    static const char *VS2 =
        "#version 120\ninvariant gl_Position;\nattribute vec3 aP; attribute vec4 aC; attribute vec2 aT; attribute vec4 aF; uniform vec2 uVp, uJt; uniform vec4 uPj; uniform vec3 uE, uR, uU, uFw; uniform float uFl; uniform vec4 uCol;\n"
        "uniform int uMd; uniform sampler2D uPal; uniform vec2 uPl; uniform mat3 uM; uniform vec3 uMs, uMp, uGl, uLt; uniform float uAmb, uSky, uSm; uniform vec4 uUv, uIm, uMt; uniform int uLon, uVx, uLn; uniform vec4 uLp[16], uLc[16], uLd[16], uLo[16], uLoC[16]; uniform vec3 uMk, uMg; uniform float uPbV;\n"
        /* uVx 1 = 꼭짓점마다 빛 (CPU 의 꼭짓점 빛과 같은 식 · 화소마다 계산하지 않아 GPU 비용 작음) — 광원 오브젝트 · 거울 속 금속이 있을 때 */
        "vec3 vtxL(vec3 n, vec3 w) { vec3 lc = vec3(0.0); for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 d = uLp[k].xyz - w; float dd = dot(d, d); if (dd > uLp[k].w) continue; float dl = sqrt(dd), f = dl < 1e-6 ? 1.0 : max(0.0, dot(n, d) / dl); if (f <= 0.0) continue;\n"
        "    float kk = 1.0 - dd / uLp[k].w; f *= 2.4 * uLc[k].w / (1.0 + dd / (16.0 * uLc[k].w)) * kk * kk; if (uLd[k].w > -1.5 && dl > 1e-6) { float ca = -dot(d, uLd[k].xyz) / dl, c0 = uLd[k].w; if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } } lc += f * uLc[k].rgb; }\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLon) break; vec3 d = uLo[k].xyz - w; float dd = dot(d, d), dl = sqrt(dd), f = dl < 1e-9 ? 1.0 : max(0.0, dot(n, d) / dl); lc += f * uLo[k].w / (1.0 + dd / 16.0) * uLoC[k].rgb; } return lc; }\n"
        "vec3 vmtl(vec3 n, vec3 w, vec3 base) { vec3 v = normalize(w - uE), r = reflect(v, n); float t = clamp((r.y + 0.6) / 1.0, 0.0, 1.0); t = t * t * (3.0 - 2.0 * t);\n"
        "  float rl = max(0.0, dot(r, uLt)), r2 = rl * rl, r4 = r2 * r2, sp = (rl > 0.85 ? pow(rl, 60.0) * 320.0 : 0.0) + r4 * r4 * 40.0; float q = clamp((uMt.w - 0.9) / 0.1, 0.0, 1.0), ex = 300.0 + 2700.0 * q, ka = 2.5 * (1.0 + 5.0 * q), kb = 0.4 * (1.0 - 0.9 * q); vec3 lg = vec3(0.0);\n"
        "  for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 dl = uLp[k].xyz - w; float dd = dot(dl, dl), R2 = 576.0 * uLc[k].w; if (dd > R2 || dd < 1e-10) continue; float s2 = dot(r, dl) / sqrt(dd); if (s2 <= 0.6) continue; float kk = 1.0 - dd / R2;\n"
        "    lg += uLc[k].rgb * uLc[k].w * (pow(s2, ex) * ka + pow(s2, 24.0) * kb) * kk * kk / (1.0 + dd * 0.05) * 3.0; }\n"
        "  return min(vec3(1.0), base * (1.0 - uMt.w) + uMt.rgb * (mix(uMg, uMk, t) + vec3(sp / 255.0) + lg) * uMt.w); }\n"
        "attribute vec3 iM0, iM1, iM2, iS, iP; attribute vec4 iC, iG, iU;\n"
        /* uMd 5 = 뼈가 있는 모델: iC = 팔레트 번호 4 개 · iU = 무게 · uPl = (첫 칸, 팔레트 높이) — 자리 · 법선을 옮긴 뒤로는 uMd 1 과 같음 */
        "vec4 palT(float k) { k += uPl.x; float y = floor(k / 1024.0); return texture2DLod(uPal, vec2((k - y * 1024.0 + 0.5) / 1024.0, (y + 0.5) / uPl.y), 0.0); }\n"
        "varying vec4 vC; varying vec2 vT; varying vec3 vW; varying vec4 vG; varying vec3 vL; varying float vDf; varying vec3 vN; varying vec4 vB; varying vec4 vK; varying float vPx; uniform int uPx;\n"
        "void main() { vDf = 0.0; vN = vec3(0.0); vB = vec4(0.0); vK = vec4(0.0); vPx = 0.0; float iLi = 1.0; vec2 iT = vec2(0.0); mat3 M_ = uM; vec3 S_ = uMs, P_ = uMp, G_ = uGl; vec4 C_ = uCol, U_ = uUv; float K_ = uSky; if (uMd == 3) { M_ = mat3(iM0, iM1, iM2); S_ = iS; P_ = iP; C_ = iC; G_ = iG.rgb; K_ = iG.a; U_ = iU; } vec3 wp = aP, nc_ = aC.xyz * 2.0 - 1.0, nq_ = aF.xyz * 2.0 - 1.0; bool m1_ = uMd == 1 || uMd == 3 || uMd == 5;\n"
        "  if (uMd == 5) { vec4 r0 = vec4(0.0), r1 = r0, r2 = r0; for (int k = 0; k < 4; k++) { float w = iU[k], j = iC[k] * 3.0; if (w <= 0.0) continue; r0 += w * palT(j); r1 += w * palT(j + 1.0); r2 += w * palT(j + 2.0); }\n"
        "    vec4 p4 = vec4(aP, 1.0); wp = vec3(dot(r0, p4), dot(r1, p4), dot(r2, p4)); nc_ = vec3(dot(r0.xyz, nc_), dot(r1.xyz, nc_), dot(r2.xyz, nc_)); nq_ = vec3(dot(r0.xyz, nq_), dot(r1.xyz, nq_), dot(r2.xyz, nq_)); }\n"
        "  if (m1_) wp = M_ * (wp * S_) + P_;\n"
        /* uMd 4 = 먼 나무 그림 (반구 팔면체) 한 번에: 나무마다 자리 iP · (가로 배율, 세로 배율, y 회전) iS 만 받고, 눈 방향 → 칸 고르기 · 판 방향 · 빛 · uv 를 셰이더가 셈
         *   uIm = (구 반지름, 가운데 높이, 칸 수, 0 = 가까운 칸 / 1 = 이웃 칸) — 두 번 그려 칸 경계에서 디더로 섞음 (상태 없이 매끄럽게 넘어감) */
        "  if (uMd == 4) { vec3 c = iP + vec3(0.0, uIm.y * iS.y, 0.0); vec3 dw = normalize(uE - c); float cr = cos(iS.z), sr = sin(iS.z);\n"
        "    vec3 dm = vec3(dw.x * cr - dw.z * sr, dw.y, dw.x * sr + dw.z * cr); float ss = max(abs(dm.x) + max(dm.y, 0.0) + abs(dm.z), 1e-6); vec2 pp = dm.xz / ss;\n"
        "    vec2 g = clamp((vec2(pp.x + pp.y, pp.x - pp.y) + 1.0) * 0.5 * uIm.z - 0.5, 0.0, uIm.z - 1.0), n = clamp(floor(g + 0.5), 0.0, uIm.z - 1.0), f = g - n, cl = n; float wn = 1.0 - max(abs(f.x), abs(f.y));\n"
        "    if (uIm.w > 0.5) { vec2 sd = abs(f.x) > abs(f.y) ? vec2(sign(f.x), 0.0) : vec2(0.0, sign(f.y)); cl = clamp(n + sd, 0.0, uIm.z - 1.0); vDf = (cl.x == n.x && cl.y == n.y) ? -1.0 : -wn; } else vDf = wn > 0.999 ? 0.0 : wn;\n"
        "    vec2 cu = (cl + 0.5) / uIm.z * 2.0 - 1.0; float ex = (cu.x + cu.y) * 0.5, ez = (cu.x - cu.y) * 0.5; vec3 e = normalize(vec3(ex, max(0.0, 1.0 - abs(ex) - abs(ez)), ez));\n"
        "    vec3 up = abs(e.y) > 0.999 ? vec3(0.0, 0.0, -1.0) : vec3(0.0, 1.0, 0.0), ux = normalize(cross(up, e)), uy = normalize(cross(e, ux));\n"
        "    vec3 ew = vec3(e.x * cr + e.z * sr, e.y, -e.x * sr + e.z * cr), uxw = vec3(ux.x * cr + ux.z * sr, ux.y, -ux.x * sr + ux.z * cr), uyw = vec3(uy.x * cr + uy.z * sr, uy.y, -uy.x * sr + uy.z * cr);\n"
        "    float sh = iS.x, hw = uIm.x * sh, hh = uIm.x * max(sh, iS.y); wp = c - uyw * hh + uxw * (aP.x * hw) + uyw * (aP.y * 2.0 * hh);\n"
        "    vec3 nn = vec3(ew.x * 0.55, 0.83, ew.z * 0.55); vN = nn; iLi = min(1.3, (uAmb + (1.0 - uAmb) * max(0.0, dot(nn, uLt))) / 0.78);\n"
        "    float AT = uIm.z * 128.0; iT = vec2((cl.x * 128.0 + 0.5 + 127.0 * aT.x) / AT, (cl.y * 128.0 + 0.5 + 127.0 * aT.y) / AT); }\n"
        "  if (uMd == 2) { vN = vec3(0.0, 1.0, 0.0); float h = aF.y * uMs.x; bool tp = aT.y < 0.5; vec3 b = aP; if (tp) b.y -= h; float fd = clamp((uMs.y - length(b - uE)) / (0.25 * uMs.y), 0.0, 1.0);\n"
        "    if (tp) { float hh = h * fd, sw = uMp.z * hh * (0.6 * sin(uMs.z * 1.9 + aF.x * 6.2831853) + 0.4 * sin(uMs.z * 3.1 + aF.x * 10.681415)); wp = vec3(aP.x + uMp.x * sw, b.y + hh, aP.z + uMp.y * sw); } }\n"
        "  vec3 d = wp - uE; float cz = dot(d, uFw); gl_Position = vec4(2.0 * uFl * dot(d, uR) / uVp.x, 2.0 * uFl * dot(d, uU) / uVp.y, cz * uPj.x + uPj.y, cz); gl_Position.xy += uJt * cz; vW = wp;\n"
        "  if (m1_) { vec3 nf = normalize(M_ * (nc_ / S_)), n = nf; if (uSm > 0.5) { vec3 ns = normalize(M_ * (nq_ / S_)); n = dot(ns, nf) < 0.0 && uSm < 1.5 ? -ns : ns; }\n"
        "    float li = (uAmb + (1.0 - uAmb) * max(0.0, dot(n, uLt))) * K_; vL = vec3(li); vN = n; vC = vec4(min(C_.rgb * li + G_, vec3(1.0)), C_.a); vT = vec2(U_.x + U_.y * aT.x, U_.z + U_.w * aT.y); vG = vec4(0.0); if (uPbV > 0.5) { vPx = 3.0; vN = n; vB = C_; vK = vec4(G_, K_); } else if (uVx > 0) { vec3 c = min(C_.rgb * (vec3(li) + vtxL(n, wp)) + G_, vec3(1.0)); if (uMt.w > 0.0) c = vmtl(n, wp, c); vC = vec4(c, C_.a); } else if (uPx > 0 || uMt.w > 0.0 || uLon > 0) { vPx = 1.0; vN = n; vB = C_; vK = vec4(G_, K_); } }\n"
        "  else if (uMd == 4) { vL = vec3(iLi); vC = vec4(min(vec3(iLi) * uCol.rgb, vec3(1.0)), uCol.a); vT = iT; vG = vec4(0.0); }\n"
        "  else { vL = aC.rgb; vC = vec4(min(aC.rgb * uCol.rgb, vec3(1.0)), uCol.a); vT = aT; vG = uMd == 2 ? vec4(0.0) : vec4(aF.rgb * aF.a, aF.a); if (uPx > 0) { vPx = 2.0; vB = uCol; } } }\n";
    char *fs1 = jb_alloc(strlen(FSH1) + strlen(FS) + strlen(SHG) + strlen(FSM1) + 1), *fs2 = jb_alloc(strlen(FSH2) + strlen(FS) + strlen(SHG) + strlen(FSM2) + 1);
    strcpy(fs1, FSH1); strcat(fs1, FS); strcat(fs1, SHG); strcat(fs1, FSM1); strcpy(fs2, FSH2); strcat(fs2, FS); strcat(fs2, SHG); strcat(fs2, FSM2);
    GLuint v = glSh(GL_VERTEX_SHADER, VS), f = v ? glSh(GL_FRAGMENT_SHADER, fs1) : 0; if (!f) return 0;
    glProg = G.CreateProgram(); G.AttachShader(glProg, v); G.AttachShader(glProg, f);
    G.BindAttribLocation(glProg, GLA_P, "aP"); G.BindAttribLocation(glProg, GLA_C, "aC"); G.BindAttribLocation(glProg, GLA_T, "aT"); G.BindAttribLocation(glProg, GLA_F, "aF"); G.BindAttribLocation(glProg, GLA_W, "aW");
    G.LinkProgram(glProg); GLint ok = 0; G.GetProgramiv(glProg, GL_LINK_STATUS, &ok); if (!ok) { rt_sys("GLManager: 셰이더를 잇지 못해 원래 그리기로 그립니다"); return 0; }
    glVS2 = VS2; glFS2 = fs2; glProgA = glProg2 = rtProgMk(0);   /* 붙박이 지형 · 모델 프로그램 (안 되면 매 프레임 넣는 원래 길) */
    free(fs1);
    glUbm = G.GetUniformLocation(glProg, "uBm"); glUbd = G.GetUniformLocation(glProg, "uBd"); glUbv = G.GetUniformLocation(glProg, "uBv"); *(void **)&glBlendEq = SDL_GL_GetProcAddress("glBlendEquation");
    glUdf = G.GetUniformLocation(glProg, "uDf"); glUvp = G.GetUniformLocation(glProg, "uVp"); glUpj = G.GetUniformLocation(glProg, "uPj"); glUtex = G.GetUniformLocation(glProg, "uTex"); glUts = G.GetUniformLocation(glProg, "uTs"); glUtz = G.GetUniformLocation(glProg, "uTz"); glUwn = G.GetUniformLocation(glProg, "uWn"); glUwu = G.GetUniformLocation(glProg, "uWu"); glUeye = G.GetUniformLocation(glProg, "uEye"); glUwb = G.GetUniformLocation(glProg, "uWb"); glUwl = G.GetUniformLocation(glProg, "uWl"); glUwc = G.GetUniformLocation(glProg, "uWc");
    glUrtm = G.GetUniformLocation(glProg, "uRtM"); glUrtd = G.GetUniformLocation(glProg, "uRtD"); glUrtv = G.GetUniformLocation(glProg, "uRtV");
    GLint pv; G.GetIntegerv(GL_CURRENT_PROGRAM, &pv); G.UseProgram(glProg); G.Uniform1i(G.GetUniformLocation(glProg, "uS"), 0); G.Uniform1i(glUrtd, 3); G.Uniform1i(glUrtm, 0); G.UseProgram((GLuint)pv);
    G.GenBuffers(1, &glVbo);
    { *(void **)&G.VertexAttribDivisor = SDL_GL_GetProcAddress("glVertexAttribDivisor"); if (!G.VertexAttribDivisor) *(void **)&G.VertexAttribDivisor = SDL_GL_GetProcAddress("glVertexAttribDivisorARB");
      *(void **)&G.DrawArraysInstanced = SDL_GL_GetProcAddress("glDrawArraysInstanced"); if (!G.DrawArraysInstanced) *(void **)&G.DrawArraysInstanced = SDL_GL_GetProcAddress("glDrawArraysInstancedARB");
      GLint mx = 0; G.GetIntegerv(0x8869 /* GL_MAX_VERTEX_ATTRIBS */, &mx); glInsOK = glProg2 && G.VertexAttribDivisor && G.DrawArraysInstanced && mx >= 16 && !getenv("JDH_NOINST"); if (glInsOK) G.GenBuffers(1, &glIns); }   /* 같은 모델 여럿 = 한 번에 */
    { const char *ex = (const char *)G.GetString(GL_EXTENSIONS); glAniso = 0; if (ex && strstr(ex, "GL_EXT_texture_filter_anisotropic")) { GLint mx = 0; G.GetIntegerv(0x84FF, &mx); glAniso = mx >= 8 ? 8 : (float)mx; } { const char *e = getenv("JDH_ANISO"); if (e) glAniso = (float)atof(e); }   /* 측정용: 비등방 필터 단계 */ }   /* 비스듬한 땅 · 풀 텍스쳐를 덜 뭉개지게 (있으면 8 배) */
    rt_sys("GLManager: 3D 를 GPU 로 그립니다 (OpenGL %s · %s)", ver, (const char *)G.GetString(GL_RENDERER));
    return 1;
}
#ifndef RT_FRONT
#define RT_FRONT GL_CCW
#endif
static int rtOK(void) { static int off = -1; if (off < 0) off = getenv("JDH_NORETAIN") != NULL; static int mr = -1; if (mr < 0) mr = getenv("JDH_NOMIRRT") == NULL; return GLON && glProg2 && !off && (!MIRP || mr); }   /* 거울 그림 = 모두 흘려 보냄 (거울 면으로 자르기 위해) */
static unsigned rtUp(unsigned old, const RV *v, int n) { if (old) RT_BGEN++; GLuint b = old; if (!b) G.GenBuffers(1, &b); GLint ab; G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &ab); G.BindBuffer(GL_ARRAY_BUFFER, b); G.BufferData(GL_ARRAY_BUFFER, sizeof(RV) * n, v, GL_STATIC_DRAW); FLC[3] += (long)sizeof(RV) * n; G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)ab); return b; }
static void rtDel(unsigned b) { GLuint x = b; RT_BGEN++; if (x && glProg2) G.DeleteBuffers(1, &x); }
static void umipApply(SDL_Texture *t) {   /* tra.setPoliageMipmap: 밉맵 단계 lv 이하를 사용자 그림으로 (GenerateMipmap 바로 뒤 · 묶인 텍스쳐) */
    for (int i = 0; i < nUMP; i++) { Img *im = UMP[i].im, *u = UMP[i].u; if (!(im->tex == t || im->up == t) || !imgLoad(u) || !u->px) continue;
        int W = 0, H = 0; SDL_QueryTexture(t, NULL, NULL, &W, &H); if (W < 1 || H < 1 || u->w < 1 || u->h < 1) return;
        GLint rl = 0, al = 4; G.GetIntegerv(0x0CF2, &rl); G.GetIntegerv(GL_UNPACK_ALIGNMENT, &al); G.PixelStorei(0x0CF2 /* UNPACK_ROW_LENGTH: SDL 이 남겨 둔 값이면 드라이버가 줄 버퍼 밖을 읽어 멈춤 */, 0); G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        for (int L = UMP[i].lv; (W >> L) >= 1 || (H >> L) >= 1; L++) {
            int w = W >> L, h = H >> L; if (w < 1) w = 1; if (h < 1) h = 1; unsigned char *b = jb_alloc((size_t)w * h * 4);
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {   /* 상자 평균으로 줄임 (알파 곱해 섞음) */
                int x0 = x * u->w / w, x1 = (x + 1) * u->w / w, y0 = y * u->h / h, y1 = (y + 1) * u->h / h; if (x1 <= x0) x1 = x0 + 1; if (y1 <= y0) y1 = y0 + 1;
                double s[4] = {0, 0, 0, 0}; int n = 0;
                for (int yy = y0; yy < y1 && yy < u->h; yy++) for (int xx = x0; xx < x1 && xx < u->w; xx++) { const unsigned char *c = u->px + ((size_t)yy * u->w + xx) * 4; double a = c[3]; s[0] += c[0] * a; s[1] += c[1] * a; s[2] += c[2] * a; s[3] += a; n++; }
                unsigned char *d = b + ((size_t)y * w + x) * 4; for (int k = 0; k < 3; k++) d[k] = (unsigned char)(s[3] > 0 ? s[k] / s[3] + 0.5 : 0); d[3] = (unsigned char)(n ? s[3] / n + 0.5 : 0);
            }
            G.TexImage2D(GL_TEXTURE_2D, L, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, b); free(b);
            if (w == 1 && h == 1) break;
        }
        G.PixelStorei(0x0CF2, rl); G.PixelStorei(GL_UNPACK_ALIGNMENT, al);
        return;
    }
}
static void glBindTx(SDL_Texture *t, GLuint prog, GLint utz, float *tw, float *th) {   /* SDL 텍스쳐를 묶고 밉맵 (처음 · 다시 구운 뒤 한 번) */
    SDL_SetTextureColorMod(t, 255, 255, 255); SDL_SetTextureAlphaMod(t, 255); *tw = *th = 1;
    if (SDL_GL_BindTexture(t, tw, th)) { *tw = *th = 0; return; } G.UseProgram(prog);
    if (SDL_GetTextureUserData(t) != (void *)1) { G.GenerateMipmap(GL_TEXTURE_2D); if (nUMP) umipApply(t); SDL_SetTextureUserData(t, (void *)1); { int qw = 0, qh = 0; SDL_QueryTexture(t, NULL, NULL, &qw, &qh); FLC[1]++; FLC[2] += (long)qw * qh * 4; } }
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); if (glAniso > 0) G.TexParameterf(GL_TEXTURE_2D, 0x84FE, glAniso);
    int qw = 1, qh = 1; SDL_QueryTexture(t, NULL, NULL, &qw, &qh); if (utz >= 0) G.Uniform2f(utz, (float)qw / (*tw > 0 ? *tw : 1), (float)qh / (*th > 0 ? *th : 1));
}
static void wqUni(GLuint p) { float q[4]; wqVals(q); G.Uniform4f(G.GetUniformLocation(p, "uWq"), q[0], q[1], q[2], q[3]); float w[16]; for (int i = 0; i < 16; i++) w[i] = (float)WQK[i / 4][i % 4]; G.Uniform4fv(G.GetUniformLocation(p, "uWk"), 4, w); float f[96]; wqWakes(f); G.Uniform4fv(G.GetUniformLocation(p, "uWf"), 24, f); }   /* tra.setQuality */
static void glWatU(GLuint p) {   /* 물 흐림 uniform (두 프로그램 같은 값) */
    int nw = nWAT > 4 ? 4 : nWAT; G.Uniform1i(G.GetUniformLocation(p, "uWn"), nw); G.Uniform1i(G.GetUniformLocation(p, "uWu"), WUND < 4 ? WUND : -1); G.Uniform3f(G.GetUniformLocation(p, "uEye"), WOF(C3E[0], 0), (float)C3E[1], WOF(C3E[2], 2));
    float wb[16], wl[16], wc[12], wq_[4]; wqVals(wq_); for (int k = 0; k < nw; k++) { for (int q = 0; q < 4; q++) wb[k * 4 + q] = (float)(WAT[k][q] - WO[q < 2 ? 0 : 2]); wl[k * 4] = (float)WAT[k][4]; wl[k * 4 + 1] = (float)WAT[k][5]; wl[k * 4 + 2] = (float)WQ_ON(k); wl[k * 4 + 3] = (float)WQK[k][4]; for (int q = 0; q < 3; q++) wc[k * 3 + q] = (float)(WAT[k][6 + q] / 255); }
    if (nw) { wqUni(p); G.Uniform4fv(G.GetUniformLocation(p, "uWb"), nw, wb); G.Uniform4fv(G.GetUniformLocation(p, "uWl"), nw, wl); G.Uniform3fv(G.GetUniformLocation(p, "uWc"), nw, wc); }
}
static void (APIENTRY *tdGen)(GLsizei, GLuint *), (APIENTRY *tdDelT)(GLsizei, const GLuint *);
static int tdGL(void) { if (!tdGen) { *(void **)&tdGen = SDL_GL_GetProcAddress("glGenTextures"); *(void **)&tdDelT = SDL_GL_GetProcAddress("glDeleteTextures"); } return tdGen && tdDelT && glProg2; }
static void tdLayUp(TDet *D, int k, const TerLay *L) {   /* 겹 그림: 원래 해상도 + CPU 밉맵 (terra.c 가 만든 것) · 되풀이 */
    if (!tdGL()) return; G.PixelStorei(0x0CF2 /* UNPACK_ROW_LENGTH (SDL 이 남겨 둠) */, 0); G.PixelStorei(GL_UNPACK_ALIGNMENT, 4); G.ActiveTexture(GL_TEXTURE0 + 2); if (D->lt[k]) { GLuint o = D->lt[k]; tdDelT(1, &o); } GLuint t; tdGen(1, &t); D->lt[k] = t; G.BindTexture(GL_TEXTURE_2D, t);
    for (int l = 0; l < L->nm; l++) G.TexImage2D(GL_TEXTURE_2D, l, GL_RGBA, L->mw[l], L->mh[l], 0, GL_RGBA, GL_UNSIGNED_BYTE, L->mp[l]);
    G.TexParameteri(GL_TEXTURE_2D, 0x813D /* MAX_LEVEL */, L->nm - 1); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); if (glAniso > 0) G.TexParameterf(GL_TEXTURE_2D, 0x84FE, glAniso);
    G.BindTexture(GL_TEXTURE_2D, 0); G.ActiveTexture(GL_TEXTURE0); FLC[1]++; FLC[2] += (long)L->w * L->h * 5;
}
static void tdWUp(TDet *D, int x, int y, int w, int h) {   /* 몫 그림 (꼭짓점 하나 = 한 텍셀) 의 한 조각만 올림 */
    if (!tdGL()) return; G.PixelStorei(0x0CF2, 0); G.PixelStorei(GL_UNPACK_ALIGNMENT, 4); G.ActiveTexture(GL_TEXTURE0 + 2);
    for (int q = 0; q < 2; q++) {
        if (!D->wt[q]) { GLuint t; tdGen(1, &t); D->wt[q] = t; G.BindTexture(GL_TEXTURE_2D, t); G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, D->nx, D->nz, 0, GL_RGBA, GL_UNSIGNED_BYTE, D->wb[q]);
            G.TexParameteri(GL_TEXTURE_2D, 0x813D, 0); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); FLC[2] += (long)D->nx * D->nz * 4; }
        else { G.BindTexture(GL_TEXTURE_2D, D->wt[q]); G.PixelStorei(0x0CF2 /* UNPACK_ROW_LENGTH */, D->nx); G.TexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, D->wb[q] + ((size_t)y * D->nx + x) * 4); G.PixelStorei(0x0CF2, 0); FLC[2] += (long)w * h * 4; }
    }
    G.BindTexture(GL_TEXTURE_2D, 0); G.ActiveTexture(GL_TEXTURE0);
}
static void tdPar(TDet *D) { (void)D; }
static void tdFreeGPU(TDet *D) { if (!tdGL()) return; for (int k = 0; k < 8; k++) if (D->lt[k]) { GLuint o = D->lt[k]; tdDelT(1, &o); } for (int q = 0; q < 2; q++) if (D->wt[q]) { GLuint o = D->wt[q]; tdDelT(1, &o); } }
static void impFlushGpu(void); static float *IMPI; static int nIMPI;
static int hdOn;   /* 지금 16 비트 판에 그리는 중 */
static void envBind(GLuint p, int i);
static int SH_PASS;   /* 그림자 지도를 그리는 중 */
static GLuint palT; static int palH;
static void palUp(void) {   /* 팔레트를 텍스쳐로 (프레임마다) */
    palH = 0; if (!nPAL || !tdGL()) return; if (!palT) tdGen(1, &palT); int H = (nPAL + 1023) / 1024; G.ActiveTexture(GL_TEXTURE1); G.BindTexture(GL_TEXTURE_2D, palT); G.PixelStorei(0x0CF2 /* UNPACK_ROW_LENGTH */, 0); G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    G.TexImage2D(GL_TEXTURE_2D, 0, 0x8814 /* GL_RGBA32F */, 1024, H, 0, GL_RGBA, GL_FLOAT, PALB); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); G.BindTexture(GL_TEXTURE_2D, 0); G.ActiveTexture(GL_TEXTURE0); palH = H; FLC[5] += (long)nPAL * 16;
}
static float PXJ[2];   /* 시간 누적 계단 없애기: 이번 프레임의 화소 안 어긋남 (r03p_post.c pxJit) */
static void pxJU(GLuint p, int on) { G.Uniform2f(G.GetUniformLocation(p, "uJt"), on ? PXJ[0] : 0, on ? PXJ[1] : 0); }
static void glDrawRet(int w, int h, double n, double f) {   /* 붙박이 지형 조각들 (불투명 · 깊이 씀) */
    rtProgPick(); G.UseProgram(glProg2); GLuint p = glProg2;
    G.Uniform2f(G.GetUniformLocation(p, "uVp"), (float)w, (float)h); G.Uniform4f(G.GetUniformLocation(p, "uPj"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1);
    pxJU(p, !SH_PASS && (!DEPTHP || PREP));
    G.Uniform3f(G.GetUniformLocation(p, "uE"), WOF(C3E[0], 0), (float)C3E[1], WOF(C3E[2], 2)); G.Uniform3f(G.GetUniformLocation(p, "uR"), (float)C3R[0], (float)C3R[1], (float)C3R[2]);
    G.Uniform3f(G.GetUniformLocation(p, "uU"), (float)C3U[0], (float)C3U[1], (float)C3U[2]); G.Uniform3f(G.GetUniformLocation(p, "uFw"), (float)C3F[0], (float)C3F[1], (float)C3F[2]); G.Uniform1f(G.GetUniformLocation(p, "uFl"), (float)C3f);
    G.Uniform1f(G.GetUniformLocation(p, "uExr"), (float)OJE_EXR); G.Uniform3f(G.GetUniformLocation(p, "uExf"), (float)(EXF[0] / 255.0), (float)(EXF[1] / 255.0), (float)(EXF[2] / 255.0));
    glWatU(p); shUni(p);
    if (MIRP) G.Uniform4f(G.GetUniformLocation(p, "uCp"), (float)MPW[0], (float)MPW[1], (float)MPW[2], (float)(MPW[3] - MPW[0] * WO[0] - MPW[2] * WO[2] + 1e-3)); else G.Uniform4f(G.GetUniformLocation(p, "uCp"), 0, 0, 0, -1e30f);   /* (최적화) 거울 그림도 붙박이 — 거울 면 뒤쪽은 화소에서 버림 */
    GLenum FR_ = MIRP ? (RT_FRONT == GL_CCW ? GL_CW : GL_CCW) : RT_FRONT;   /* 거울 카메라는 좌우가 뒤집혀 감기는 방향도 반대 */
    GLint uDf = G.GetUniformLocation(p, "uDf"), uCol = G.GetUniformLocation(p, "uCol"), uGn = G.GetUniformLocation(p, "uGn"), uTex = G.GetUniformLocation(p, "uTex"), uTs = G.GetUniformLocation(p, "uTs"), uTz = G.GetUniformLocation(p, "uTz");
    { static int pxl = -1; if (pxl < 0) pxl = getenv("JDH_PIXLIGHTS") != NULL; G.Uniform1i(G.GetUniformLocation(p, "uVx"), !pxl && !(OPX_LSH && PXON()) && (nLOU > 0 || RT_MTL)); }   /* 광원 오브젝트 · 금속 = 꼭짓점 빛 (JDH_PIXLIGHTS=1 = 화소마다) */
    G.Uniform1i(G.GetUniformLocation(p, "uLon"), nLOU); if (nLOU) { G.Uniform4fv(G.GetUniformLocation(p, "uLo"), nLOU, LOU); G.Uniform4fv(G.GetUniformLocation(p, "uLoC"), nLOU, LOUC); }
    GLint uMt = G.GetUniformLocation(p, "uMt"); float mtB[4] = {0, 0, 0, 0}; G.Uniform4f(uMt, 0, 0, 0, 0); int pbB = 0, pbAnyT = 0; GLint uPbV = G.GetUniformLocation(p, "uPbV"), uPb = G.GetUniformLocation(p, "uPb"), uPe = G.GetUniformLocation(p, "uPe"); G.Uniform1f(uPbV, 0); G.Uniform1f(G.GetUniformLocation(p, "uHdr"), (float)hdOn);
    G.Uniform1i(G.GetUniformLocation(p, "uEnA"), 12); G.Uniform1i(G.GetUniformLocation(p, "uEnB"), 13); G.Uniform1i(G.GetUniformLocation(p, "uEnv"), 0); int enB_ = -1;
    { float R12[12]; rtReflU(R12); G.Uniform3f(G.GetUniformLocation(p, "uMk"), R12[6], R12[7], R12[8]); G.Uniform3f(G.GetUniformLocation(p, "uMg"), R12[9], R12[10], R12[11]); }   /* 금속 하늘 · 땅빛 (metalCol 과 같은 값) */
    GLint uMd = G.GetUniformLocation(p, "uMd"), uM = G.GetUniformLocation(p, "uM"), uMs = G.GetUniformLocation(p, "uMs"), uMp = G.GetUniformLocation(p, "uMp"), uGl = G.GetUniformLocation(p, "uGl"), uSky = G.GetUniformLocation(p, "uSky"), uSm = G.GetUniformLocation(p, "uSm"), uUv = G.GetUniformLocation(p, "uUv");
    G.Uniform3f(G.GetUniformLocation(p, "uLt"), (float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2]); G.Uniform1f(G.GetUniformLocation(p, "uAmb"), (float)CAM3.amb);
    { float lp[PXN * 4], lc[PXN * 4], ld[PXN * 4]; int ln = pxLights(lp, lc, ld); G.Uniform1i(G.GetUniformLocation(p, "uPx"), PXON()); G.Uniform1i(G.GetUniformLocation(p, "uLn"), ln);
      if (ln) { G.Uniform4fv(G.GetUniformLocation(p, "uLp"), ln, lp); G.Uniform4fv(G.GetUniformLocation(p, "uLc"), ln, lc); G.Uniform4fv(G.GetUniformLocation(p, "uLd"), ln, ld); } }
    int cull = -1;
    G.DepthMask(GL_TRUE); G.ClearDepth(1); if (!DEPKEEP) G.Clear(GL_DEPTH_BUFFER_BIT); G.Disable(GL_POLYGON_OFFSET_FILL); if (PREP) { G.Enable(GL_POLYGON_OFFSET_FILL); G.PolygonOffset(1, 2); }   /* 먼저 까는 깊이는 살짝 뒤로 — 묶는 방법이 달라 깊이가 미세하게 어긋나도 본 그리기가 지워지지 않게 */
    G.EnableVertexAttribArray(GLA_P); G.EnableVertexAttribArray(GLA_C); G.EnableVertexAttribArray(GLA_T); G.EnableVertexAttribArray(GLA_F);
    /* 바뀐 것만 보냄: 텍스쳐 · 버퍼 (꼭짓점 형식) · 색 · 모드 · 발광 · 하늘 · uv 는 앞 항목과 같으면 건너뜀 */
    /* 인스턴싱: 정렬된 붙박이 모델 중 같은 버퍼 · 텍스쳐 · 잘라내기 · 부드럽게 · 거울이 이어지면 (디더 · 반투명 아님) 한 번에 — 물체마다 값은 인스턴스 속성 (27 float) */
    static int *GRP, *GOF, capGR; static float *IB; static int capIB; int nIB = 0; static int noPbI = -1; if (noPbI < 0) noPbI = getenv("JDH_NOPBINST") != NULL;
    if (glInsOK) { if (capGR < nRIT) { capGR = nRIT + 256; GRP = jb_realloc(GRP, sizeof(int) * capGR); GOF = jb_realloc(GOF, sizeof(int) * capGR); }
        for (int i = 0; i < nRIT; ) { const RItem *R = &RIT[i]; int j = i + 1;
            if (R->sb) {}   /* 뼈가 있는 것은 하나씩 */
            else if (SH_PASS && !noPbI && R->md == 1 && !R->cut && R->df == 0) while (j < nRIT) { const RItem *Q = &RIT[j]; if (Q->md != 1 || Q->sb || Q->cut || Q->buf != R->buf || Q->mir != R->mir || Q->df != 0) break; j++; }   /* 그림자 지도 = 모양만 — 재질 · 그림 · 색이 달라도 묶음 */
            else if (R->md == 1 && R->df == 0 && R->col[3] >= 0.999f && R->mt[3] == 0 && !(noPbI && R->pb[0])) while (j < nRIT) { const RItem *Q = &RIT[j]; if (Q->md != 1 || Q->sb || !pbSame(Q, R) || Q->mt[3] != 0 || Q->buf != R->buf || Q->t != R->t || Q->cut != R->cut || Q->smo != R->smo || Q->mir != R->mir || Q->df != 0 || Q->col[3] < 0.999f) break; j++; }
            if (j - i < 2) { GRP[i] = 1; i++; continue; }
            GRP[i] = j - i; GOF[i] = nIB; if (capIB < (nIB + j - i) * 27) { capIB = (nIB + j - i) * 27 * 2 + 1024; IB = jb_realloc(IB, sizeof(float) * capIB); }
            for (int k = i; k < j; k++) { const RItem *Q = &RIT[k]; float *o = IB + (size_t)nIB * 27; memcpy(o, Q->M, 9 * 4); memcpy(o + 9, Q->S, 12); memcpy(o + 12, Q->P, 12); memcpy(o + 15, Q->col, 16); memcpy(o + 19, Q->gl, 12); o[22] = Q->sky; memcpy(o + 23, Q->uv, 16); nIB++; if (k > i) GRP[k] = 0; }
            i = j; }
        if (nIB) { G.BindBuffer(GL_ARRAY_BUFFER, glIns); G.BufferData(GL_ARRAY_BUFFER, sizeof(float) * 27 * nIB, IB, GL_STREAM_DRAW); FLC[5] += (long)sizeof(float) * 27 * nIB; } }
    GLint uPl = G.GetUniformLocation(p, "uPl"); if (palH) { G.ActiveTexture(GL_TEXTURE1); G.BindTexture(GL_TEXTURE_2D, palT); G.ActiveTexture(GL_TEXTURE0); }
    static GLuint glImpB; GLint uIm = G.GetUniformLocation(p, "uIm");
    if (nIMPI) { if (!glImpB) G.GenBuffers(1, &glImpB); G.BindBuffer(GL_ARRAY_BUFFER, glImpB); G.BufferData(GL_ARRAY_BUFFER, sizeof(float) * 6 * nIMPI, IMPI, GL_STREAM_DRAW); FLC[5] += (long)sizeof(float) * 6 * nIMPI; }
    GLint uTdN = G.GetUniformLocation(p, "uTdN"), uTdB = G.GetUniformLocation(p, "uTdB"); const TDet *tdB_ = NULL; int tdAny = 0; G.Uniform1i(uTdN, 0);
    SDL_Texture *tB = NULL; int tOK = 0; float tw = 1, th = 1; unsigned bufB = 0; int haveB = 0, mdB = -1, texB = -1; float colB[4] = {-1, -1, -1, -1}, gnB = -1, dfB = -99, glB[3] = {-1, -1, -1}, skyB = -1, smB = -1, uvB[4] = {-9, -9, -9, -9}, tsB[2] = {-1, -1};
    for (int i = 0; i < nRIT; i++) {
        const RItem *R = &RIT[i]; SDL_Texture *t = R->t; int gn = glInsOK && nIB ? GRP[i] : 1; if (gn == 0) continue;
        { static int sk = -1; if (sk < 0) { const char *e = getenv("JDH_GLSKIP"); sk = e ? atoi(e) : 0; }   /* 측정용: 1 지형 · 2 잎 (잘라내기 모델) · 4 불투명 모델 · 8 풀 */
          if (sk && ((R->md == 0 && (sk & 1)) || (R->md == 1 && R->cut && (sk & 2)) || (R->md == 1 && !R->cut && (sk & 4)) || (R->md == 2 && (sk & 8)))) continue; }
        if (t != tB) { if (tB && tOK) SDL_GL_UnbindTexture(tB); tB = t; tOK = 0; tw = th = 1; if (t) { glBindTx(t, p, uTz, &tw, &th); tOK = tw != 0; } }
        if (t && !tOK) t = NULL;
        { int tm = t ? (R->cut ? 2 : 1) : 0; if (tm != texB) { G.Uniform1i(uTex, tm); texB = tm; } }
        { const TDet *D = R->md == 0 && t ? (const TDet *)R->td : NULL;   /* 가까운 땅 직접 칠하기 — 지형이 바뀔 때만 그림 10 장 · 값을 다시 */
          if (D != tdB_) { G.Uniform1i(uTdN, D ? 1 : 0);
            if (D) { for (int q = 0; q < 10; q++) { G.ActiveTexture(GL_TEXTURE0 + 2 + q); G.BindTexture(GL_TEXTURE_2D, q < 8 ? D->lt[q] : D->wt[q - 8]); } G.ActiveTexture(GL_TEXTURE0); tdAny = 1;
              G.Uniform4f(G.GetUniformLocation(p, "uTdO"), D->P[0], D->P[1], D->P[2], D->P[3]); { static int dbg = -1; if (dbg < 0) { const char *e = getenv("JDH_TDDBG"); dbg = e ? atoi(e) : 0; } G.Uniform4f(G.GetUniformLocation(p, "uTdH"), D->P[4], D->P[5], D->P[6], (float)dbg); } G.Uniform4fv(G.GetUniformLocation(p, "uTdT"), 8, D->P + 8); }
            tdB_ = D; }
          if (D) G.Uniform1f(uTdB, R->tdb); }
        if (R->pb[0] || pbB) { int on = R->pb[0] > 0;   /* 현실적인 재질: 값 + 그림 3 장 (땅 겹 그림 자리) */
            if (on != pbB) { G.Uniform1f(uPbV, (float)on); pbB = on; }
            if (on && R->en != enB_) { enB_ = R->en; envBind(p, R->en); }
            if (on) { G.Uniform4f(uPb, 1, R->pb[1], R->pb[2], R->pb[3]); G.Uniform4f(uPe, R->pe[0], R->pe[1], R->pe[2], R->pe[3]);
                for (int q = 0; q < 3; q++) if (R->pt[q]) { float a_, b_; G.ActiveTexture(GL_TEXTURE0 + 2 + q); glBindTx(R->pt[q], p, -1, &a_, &b_); pbAnyT = 1; tdB_ = NULL; } G.ActiveTexture(GL_TEXTURE0); } }
        if (tw != tsB[0] || th != tsB[1]) { G.Uniform2f(uTs, tw, th); tsB[0] = tw; tsB[1] = th; }
        if (memcmp(colB, R->col, sizeof colB)) { G.Uniform4f(uCol, R->col[0], R->col[1], R->col[2], R->col[3]); memcpy(colB, R->col, sizeof colB); }
        if (R->gn != gnB) { G.Uniform1f(uGn, R->gn); gnB = R->gn; } { int mv = gn >= 2 ? 3 : R->sb ? 5 : R->md; if (mv != mdB) { G.Uniform1i(uMd, mv); mdB = mv; } } if (R->df != dfB) { G.Uniform1f(uDf, R->df); dfB = R->df; }
        if (R->md && (float)R->smo != smB) { G.Uniform1f(uSm, (float)R->smo); smB = (float)R->smo; }
        if (memcmp(mtB, R->mt, sizeof mtB)) { G.Uniform4f(uMt, R->mt[0], R->mt[1], R->mt[2], R->mt[3]); memcpy(mtB, R->mt, sizeof mtB); }
        if (R->md && gn < 2) { G.UniformMatrix3fv(uM, 1, GL_FALSE, R->M); G.Uniform3f(uMs, R->S[0], R->S[1], R->S[2]); G.Uniform3f(uMp, R->P[0], R->P[1], R->P[2]);
            if (memcmp(glB, R->gl, sizeof glB)) { G.Uniform3f(uGl, R->gl[0], R->gl[1], R->gl[2]); memcpy(glB, R->gl, sizeof glB); }
            if (R->sky != skyB) { G.Uniform1f(uSky, R->sky); skyB = R->sky; } if ((float)R->smo != smB) { G.Uniform1f(uSm, (float)R->smo); smB = (float)R->smo; }
            if (memcmp(uvB, R->uv, sizeof uvB)) { G.Uniform4f(uUv, R->uv[0], R->uv[1], R->uv[2], R->uv[3]); memcpy(uvB, R->uv, sizeof uvB); } }
        { int c = R->md == 1 ? 1 + R->mir : 0; if (c != cull) { if (!c) G.Disable(GL_CULL_FACE); else { G.Enable(GL_CULL_FACE); G.CullFace(GL_BACK); G.FrontFace(c == 1 ? FR_ : (FR_ == GL_CCW ? GL_CW : GL_CCW)); } cull = c; } }
        if (!haveB || R->buf != bufB) { G.BindBuffer(GL_ARRAY_BUFFER, R->buf); bufB = R->buf; haveB = 1;
            G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)0); G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, l));
            G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)offsetof(RV, u)); G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, g)); }
        if (R->col[3] < 0.999f) G.DepthMask(GL_FALSE);   /* 새 그림 겹치기 (옛 그림 위 · 같은 깊이) */
        if (R->md == 4) { G.BindBuffer(GL_ARRAY_BUFFER, glImpB); bufB = 0; haveB = 0;   /* 먼 나무 한 번에: iP · iS (자리 · 배율 · 회전) 만 · 두 번 (가까운 칸 · 이웃 칸 디더) */
            G.EnableVertexAttribArray(GLI[4]); G.VertexAttribPointer(GLI[4], 3, GL_FLOAT, GL_FALSE, 24, (void *)(size_t)(R->io * 24)); G.VertexAttribDivisor(GLI[4], 1);
            G.EnableVertexAttribArray(GLI[3]); G.VertexAttribPointer(GLI[3], 3, GL_FLOAT, GL_FALSE, 24, (void *)(size_t)(R->io * 24 + 12)); G.VertexAttribDivisor(GLI[3], 1);
            G.BindBuffer(GL_ARRAY_BUFFER, R->buf); G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)0); G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, l));
            G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)offsetof(RV, u)); G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, g));
            if (dfB != 0) { G.Uniform1f(uDf, 0); dfB = 0; }
            for (int pass = 0; pass < 2; pass++) { G.Uniform4f(uIm, R->im[0], R->im[1], R->im[2], (float)pass); G.DrawArraysInstanced(GL_TRIANGLES, 0, R->n, R->ni); R3_BAT++; R3_INST += R->ni; }
            G.VertexAttribDivisor(GLI[4], 0); G.DisableVertexAttribArray(GLI[4]); G.VertexAttribDivisor(GLI[3], 0); G.DisableVertexAttribArray(GLI[3]); continue; }
        if (gn >= 2) { static const int SZ[8] = {3, 3, 3, 3, 3, 4, 4, 4}, OF[8] = {0, 3, 6, 9, 12, 15, 19, 23}; G.BindBuffer(GL_ARRAY_BUFFER, glIns);
            for (int q = 0; q < 8; q++) { G.EnableVertexAttribArray(GLI[q]); G.VertexAttribPointer(GLI[q], SZ[q], GL_FLOAT, GL_FALSE, 27 * 4, (void *)(size_t)((GOF[i] * 27 + OF[q]) * 4)); G.VertexAttribDivisor(GLI[q], 1); }
            G.DrawArraysInstanced(GL_TRIANGLES, 0, R->n, gn); R3_BAT++; R3_INST += gn; R3_BK[0]++;
            for (int q = 0; q < 8; q++) { G.VertexAttribDivisor(GLI[q], 0); G.DisableVertexAttribArray(GLI[q]); } }
        else if (R->sb) { G.Uniform2f(uPl, (float)R->pal, (float)palH); G.BindBuffer(GL_ARRAY_BUFFER, R->sb); G.EnableVertexAttribArray(GLI[5]); G.VertexAttribPointer(GLI[5], 4, GL_UNSIGNED_SHORT, GL_FALSE, sizeof(RV), (void *)0); G.EnableVertexAttribArray(GLI[7]); G.VertexAttribPointer(GLI[7], 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)8);
            G.DrawArrays(GL_TRIANGLES, 0, R->n); R3_BAT++; R3_BK[1]++; G.DisableVertexAttribArray(GLI[5]); G.DisableVertexAttribArray(GLI[7]); }
        else { G.DrawArrays(GL_TRIANGLES, 0, R->n); R3_BAT++; R3_BK[R->md == 1 ? 1 : R->md == 2 ? 2 : 3]++; }
        if (R->col[3] < 0.999f) G.DepthMask(GL_TRUE);
    }
    if (tB && tOK) SDL_GL_UnbindTexture(tB);
    if (palH) { G.ActiveTexture(GL_TEXTURE1); G.BindTexture(GL_TEXTURE_2D, 0); G.ActiveTexture(GL_TEXTURE0); }
    if (pbAnyT) { for (int q = 0; q < 3; q++) { G.ActiveTexture(GL_TEXTURE0 + 2 + q); G.BindTexture(GL_TEXTURE_2D, 0); G.Disable(GL_TEXTURE_2D); } G.ActiveTexture(GL_TEXTURE0); } G.Uniform1f(uPbV, 0);
    if (tdAny) { for (int q = 0; q < 10; q++) { G.ActiveTexture(GL_TEXTURE0 + 2 + q); G.BindTexture(GL_TEXTURE_2D, 0); } G.ActiveTexture(GL_TEXTURE0); } G.Uniform1i(uTdN, 0);
    G.DisableVertexAttribArray(GLA_F); G.Disable(GL_CULL_FACE); G.FrontFace(GL_CCW); G.Uniform4f(uMt, 0, 0, 0, 0); G.Uniform1i(uMd, 0); G.Uniform1f(uDf, 0);
    FL_RIT = nRIT; nRIT = 0;
}
typedef struct { float x, y, z; Uint8 c[4]; float u, v; Uint8 f[4]; float wx, wy, wz; } GLV;
/* T3B (층 → 먼 것부터 정렬된 T3O 차례) 를 GL 로: 층이 바뀌면 깊이를 지움 (바닥 층은 원래처럼 그 위의 것보다 먼저) · 불투명은 깊이를 씀 · 반투명은 깊이 검사만 */
/* opx.setRealTransp — GL: 투명체 앞면 (법선 · 깊이 · 색) 을 따로 그린 판 + 앞면 · 뒷면 깊이 합 (32 비트 실수 판 · 더하기) → 장면 색 · 깊이를 베낀 텍스쳐와 합성
 *   반투명 (보통) 은 투명체 앞면 뒤 / 앞으로 나눠 합성 전 / 후에 그림 (셰이더 uRtM) · 안 되면 (FBO · 실수 텍스쳐 없음) 보통 반투명 */
typedef struct { float x, y, z; Uint8 c[4]; float n[4]; Uint8 b[4]; float sd; } RTV;
static struct {
    void (APIENTRY *GenFramebuffers)(GLsizei, GLuint *); void (APIENTRY *BindFramebuffer)(GLenum, GLuint); void (APIENTRY *FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
    GLenum (APIENTRY *CheckFramebufferStatus)(GLenum); void (APIENTRY *GenTextures)(GLsizei, GLuint *); void (APIENTRY *DeleteTextures)(GLsizei, const GLuint *);
    void (APIENTRY *CopyTexSubImage2D)(GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei); void (APIENTRY *ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat); GLenum (APIENTRY *GetError)(void); void (APIENTRY *GetFloatv)(GLenum, GLfloat *); void (APIENTRY *ColorMask)(GLboolean, GLboolean, GLboolean, GLboolean);
    void (APIENTRY *DrawBuffers)(GLsizei, const GLenum *); void (APIENTRY *Scissor)(GLint, GLint, GLsizei, GLsizei);   /* (최적화) 여러 판에 한 번에 (없으면 예전처럼 네 번) */
} GX;
static int RTG = -1, rtMRT = -1; static GLuint rtFbo, rtT[12], rtPF, rtPF4, rtPT, rtPC, rtVb, rtQb, rtHZ, rtPH; static int rtHW, rtHH, rtHon = -1;   /* (최적화) HZ = 8×8 칸마다 둘레 ±8 화소의 가장 가까운 깊이 — 빈 칸은 빛을 크게 건너뜀 (그림은 같음) */ static int rtW, rtH, rtNM_, rtNG_, rtBB[4];   /* rtBB = 유리 · 금속이 차지하는 화면 칸 (GL 아래쪽 원점 · x0 y0 x1 y1) — 합성은 이 칸만 */   /* rtNG_ = 유리 (금속 아닌) 앞면 삼각형 수 — 0 이면 두께 · 뒷면 판을 건너뜀 */ static GLint rtUf[4], rtUt[3], rtUc[8], rtUr[4], rtUl[2];
enum { RT_FN, RT_FC, RT_FB, RT_FD, RT_TH, RT_SC, RT_SD, RT_MN, RT_MB, RT_MC, RT_BN, RT_FX };   /* BN = 맨 앞 뒷면 (방향 · 깊이) · FX = 앞면 굴절률 */   /* MC = 맨 앞 금속의 반사까지 끝난 색 (유리 너머로 비칠 때 그대로) */   /* MN · MB = 맨 앞 금속 (유리에 가려져도) */
static GLuint rtProg0(const char *vs, const char *fs, int quad);
static GLuint rtProg(const char *vs, const char *fs, int quad) { double t0 = perf_now(); GLuint p = rtProg0(vs, fs, quad); SHMS += perf_now() - t0; SHN++; return p; }
static GLuint rtProg0(const char *vs, const char *fs, int quad) {
    GLuint v = glSh(GL_VERTEX_SHADER, vs), f = v ? glSh(GL_FRAGMENT_SHADER, fs) : 0; if (!f) return 0;
    GLuint p = G.CreateProgram(); G.AttachShader(p, v); G.AttachShader(p, f);
    if (quad) G.BindAttribLocation(p, 1, "aQ"); else { G.BindAttribLocation(p, 1, "aP"); G.BindAttribLocation(p, 6, "aC"); G.BindAttribLocation(p, 7, "aN"); G.BindAttribLocation(p, 11, "aB"); G.BindAttribLocation(p, 12, "aS"); }
    G.LinkProgram(p); GLint ok = 0; G.GetProgramiv(p, GL_LINK_STATUS, &ok); return ok ? p : 0;
}
static int rtGLInit(void) {
    if (RTG >= 0) return RTG; RTG = 0;
    if (getenv("JDH_NORTGL")) return 0;
#define GXP(n) if (!(*(void **)&GX.n = SDL_GL_GetProcAddress("gl" #n))) return 0;
    GXP(GenFramebuffers) GXP(BindFramebuffer) GXP(FramebufferTexture2D) GXP(CheckFramebufferStatus) GXP(GenTextures) GXP(DeleteTextures) GXP(CopyTexSubImage2D) GXP(ClearColor) GXP(GetError) GXP(GetFloatv) GXP(ColorMask)
#undef GXP
    static const char *VS = "#version 120\nattribute vec3 aP; attribute vec4 aC; attribute vec4 aN; attribute vec4 aB; attribute float aS; uniform vec2 uVp, uJt; uniform vec4 uPj; varying vec4 vC, vN, vB; varying float vZ, vS;\n"
        "void main() { float z = aP.z; gl_Position = vec4((aP.x * uPj.z / uVp.x * 2.0 - 1.0) * z, (1.0 - aP.y * uPj.w / uVp.y * 2.0) * z, z * uPj.x + uPj.y, z); gl_Position.xy += uJt * z; vC = aC; vN = aN; vB = aB; vZ = z; vS = aS; }\n";
    static const char *FSF = "#version 120\nvarying vec4 vC, vN, vB; varying float vZ, vS; uniform int uM;\n"
        "void main() { if (uM == 0) gl_FragColor = vec4(vN.x, vN.y, vZ, vN.w); else if (uM == 1) gl_FragColor = vC; else if (uM == 3) gl_FragColor = vec4(abs(vS), 0.0, 0.0, 1.0); else gl_FragColor = vB; }\n";
    static const char *FSF4 = "#version 120\nvarying vec4 vC, vN, vB; varying float vZ, vS;\n"
        "void main() { gl_FragData[0] = vec4(vN.x, vN.y, vZ, vN.w); gl_FragData[1] = vC; gl_FragData[2] = vB; gl_FragData[3] = vec4(abs(vS), 0.0, 0.0, 1.0); }\n";
    static const char *FST = "#version 120\nvarying vec4 vC, vN, vB; varying float vZ, vS; uniform sampler2D uSD; uniform vec2 uVp2;\n"
        "void main() { if (vN.w < 0.0) discard; float d = texture2D(uSD, gl_FragCoord.xy / uVp2).r; if (gl_FragCoord.z > d + 1e-6) discard; gl_FragColor = vec4(vS > 0.0 ? -vZ : vZ, vS > 0.0 ? 1.0 : -1.0, 0.0, 0.0); }\n";
    static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
    static const char *FSC = "#version 120\nuniform sampler2D uSC, uSD, uTH, uFN, uFC, uFB, uMR, uMN, uMB, uMC, uBN, uFX, uHZ; uniform float uMRo, uPh; uniform vec3 uHS; uniform vec2 uVp; uniform vec2 uAB; uniform float uF, uTr; uniform vec3 uUp, uLc, uSk, uGr; uniform int uLn; uniform vec4 uLq[16];\n"
        "float lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n"
        "vec4 tFN(vec2 p) { return uPh > 0.5 ? texture2D(uMN, p) : texture2D(uFN, p); } vec4 tFC(vec2 p) { return uPh > 0.5 ? texture2D(uMB, p) : texture2D(uFC, p); } vec4 tFB(vec2 p) { return uPh > 0.5 ? texture2D(uMB, p) : texture2D(uFB, p); }\n"
        "vec3 colAt(vec2 p) { vec3 c = texture2D(uSC, p).rgb; vec4 fs = texture2D(uMN, p); float zq = lz(texture2D(uSD, p).r); if (fs.z > 0.0 && fs.z < zq + fs.z * 0.02) c = texture2D(uMC, p).rgb; return c; }\n"
        "float trc(vec3 d, vec3 Pf, vec3 n, float eta, float op, float th, float z0, out vec2 su, out vec3 od) { su = vec2(-1.0); vec2 su0 = (uVp * 0.5 + uF * Pf.xy / Pf.z) / uVp; bool beh = false; vec3 t1 = refract(d, n, 1.0 / eta), P0 = Pf; od = t1;\n"   /* 실제 앞면 · 뒷면 방향으로 꺾고 (못 나가면 안에서 튕김) 장면까지 따라감 · 1 닿음 0 못 닿음 −1 갇힘 */
        " if (op <= 0.0) { bool ok = false; for (int b = 0; b < 4; b++) { if (ok) break; bool toB = t1.z >= 0.0; float L = max(th, z0 * 0.002); vec3 nb = vec3(0.0, 0.0, -1.0); bool got = false;\n"
        "  for (int it = 0; it < 3; it++) { vec3 Q = P0 + t1 * L; if (Q.z < 0.05) break; vec2 sp = (uVp * 0.5 + uF * Q.xy / Q.z) / uVp; if (sp.x < 0.0 || sp.y < 0.0 || sp.x > 1.0 || sp.y > 1.0) break; vec4 s4 = toB ? texture2D(uBN, sp) : texture2D(uFN, sp); if (s4.z <= 0.0) break;\n"
        "   vec3 V = vec3((sp * uVp - uVp * 0.5) / uF, 1.0) * s4.z; nb = normalize(vec3(s4.xy, -sqrt(max(0.0, 1.0 - dot(s4.xy, s4.xy))))); got = true; float dn = dot(t1, nb); if (abs(dn) < 1e-3) break; L = clamp(dot(V - P0, nb) / dn, 0.0, z0 * 3.0); }\n"
        "  { float Le = got ? L : min(th, z0 * 3.0); for (int q = 1; q <= 8; q++) { vec3 Qq = P0 + t1 * (Le * float(q) / 8.0); if (Qq.z < 0.05) break; vec2 sq = (uVp * 0.5 + uF * Qq.xy / Qq.z) / uVp; if (sq.x < 0.0 || sq.y < 0.0 || sq.x > 1.0 || sq.y > 1.0) break; if (Qq.z >= lz(texture2D(uSD, sq).r)) { su = sq; od = t1; return 1.0; } } }     if (!got) { if (b == 0) P0 += t1 * min(th, z0 * 3.0); ok = true; break; } P0 += t1 * L; vec3 N = dot(t1, nb) > 0.0 ? -nb : nb; vec3 t2 = refract(t1, N, eta); if (dot(t2, t2) > 1e-6) { t1 = t2; ok = true; } else t1 = reflect(t1, N); }\n"
        "  if (!ok) return -1.0; }\n"
        " od = t1; float sA = 0.0, sB = -1.0, st = 0.0, ds = z0 * 0.01; vec2 lp = uVp * 0.5 + uF * P0.xy / P0.z; { float h = z0 * 0.01; vec3 Qh = P0 + t1 * h; if (Qh.z > 0.05) { vec2 fh = uVp * 0.5 + uF * Qh.xy / Qh.z; float m0 = (abs(fh.x - lp.x) + abs(fh.y - lp.y)) / h; if (m0 > 1e-6) ds = clamp(2.0 / m0, z0 * 1e-4, z0 * 2.0); } }\n"
        " for (int it = 0; it < 400; it++) { if (uHS.z > 0.5 && lp.x >= 0.0 && lp.y >= 0.0 && lp.x <= uVp.x && lp.y <= uVp.y) { float tm = texture2D(uHZ, (floor(lp / 8.0) + 0.5) / uHS.xy).r; float st2 = st, ds2 = ds; vec2 lp2 = lp; for (int k = 0; k < 8; k++) { float tn = st2 + ds2; vec3 Qs = P0 + t1 * tn; if (Qs.z < 0.05) break; vec2 fs = uVp * 0.5 + uF * Qs.xy / Qs.z; float ms = abs(fs.x - lp2.x) + abs(fs.y - lp2.y); if (ms > 3.0 && ds2 > z0 * 1e-4) { ds2 *= 0.5; continue; } if (fs.x < 0.0 || fs.y < 0.0 || fs.x > uVp.x || fs.y > uVp.y || abs(fs.x - lp.x) > 8.0 || abs(fs.y - lp.y) > 8.0 || Qs.z >= tm) break; st2 = tn; lp2 = fs; if (ms < 1.5) ds2 *= min(2.0, 2.2 / max(ms, 0.05)); if (st2 > z0 * 200.0) break; } if (st2 > st) { st = st2; lp = lp2; ds = ds2; su = lp / uVp; sA = st; continue; } }\n"
        "  float tn = st + ds; vec3 Qk = P0 + t1 * tn; if (Qk.z < 0.05) break; vec2 fp = uVp * 0.5 + uF * Qk.xy / Qk.z; float mv = abs(fp.x - lp.x) + abs(fp.y - lp.y); if (mv > 3.0 && ds > z0 * 1e-4) { ds *= 0.5; continue; }\n"
        "  if (fp.x < 0.0 || fp.y < 0.0 || fp.x > uVp.x || fp.y > uVp.y) break; st = tn; lp = fp; su = fp / uVp; float zs = lz(texture2D(uSD, su).r), dz = Qk.z - zs; if (dz >= 0.0) { if (dz <= max(abs(t1.z) * ds * 2.0 + z0 * 0.002, zs * 0.06)) { sB = st; break; } beh = true; } sA = st; if (mv < 1.5) ds *= min(2.0, 2.2 / max(mv, 0.05)); if (st > z0 * 200.0) break; }\n"
        " if (sB > 0.0) { for (int k = 0; k < 6; k++) { float sm = (sA + sB) * 0.5; vec3 Qm = P0 + t1 * sm; vec2 sk = (uVp * 0.5 + uF * Qm.xy / Qm.z) / uVp; if (Qm.z >= lz(texture2D(uSD, sk).r)) { sB = sm; su = sk; } else sA = sm; } } if (sB <= 0.0 && beh) { su = su0; return 1.0; } return sB > 0.0 ? 1.0 : 0.0; }\n"
        "vec3 c4(vec2 p, float fr) { vec2 o = vec2(max(fr * 0.5, 0.5)) / uVp; return 0.25 * (colAt(p + o) + colAt(p - o) + colAt(p + vec2(o.x, -o.y)) + colAt(p + vec2(-o.x, o.y))); }\n"   /* (최적화) 색 갈라짐 = 네 곳 평균의 차이만 (색마다 16 곳을 다시 섞지 않음) */
        "vec3 smp(vec2 su, float fr, float z0, vec3 dflt) { if (su.x < 0.0 || su.y < 0.0 || su.x > 1.0 || su.y > 1.0 || lz(texture2D(uSD, su).r) <= z0) return dflt; vec3 c = colAt(su); vec3 ac = vec3(0.0); float aw = 0.0;\n"   /* 둘레를 폭 fr 만큼 섞음 · 둘레보다 훨씬 밝은 반짝임은 그대로 */
        " if (fr <= 0.6) return c; for (int j = 0; j < 16; j++) { vec2 p2 = su + (vec2(float(j - (j / 4) * 4), float(j / 4)) - 1.5) * (fr * 0.6667) / uVp; if (p2.x < 0.0 || p2.y < 0.0 || p2.x > 1.0 || p2.y > 1.0 || lz(texture2D(uSD, p2).r) <= z0) continue; ac += colAt(p2); aw += 1.0; }\n"
        " if (aw > 0.0) { vec3 bl = ac / aw; c = mix(c, bl, min(1.0, fr - 0.6) * (1.0 - smoothstep(0.15, 0.35, dot(c - bl, vec3(0.3, 0.59, 0.11))) * smoothstep(0.75, 0.95, dot(c, vec3(0.3, 0.59, 0.11))))); } return c; }\n"   /* 비칠 곳이 금속이면 반사 · 반짝임까지 끝난 색 */
        "void main() { vec2 px = gl_FragCoord.xy, uv = px / uVp; vec4 fn = tFN(uv); if (fn.z <= 0.0 || (uPh > 0.5 && fn.w >= 0.0)) discard; float z0 = fn.z, zs = lz(texture2D(uSD, uv).r); if (z0 > zs * 1.0001) discard; if (uPh < 0.5 && fn.w < 0.0) { vec4 fm0 = texture2D(uMN, uv); if (abs(fm0.z - z0) < z0 * 1e-3) { vec4 mc0 = texture2D(uMC, uv); if (mc0.a > 0.75) { gl_FragColor = vec4(mc0.rgb, 1.0); return; } } }\n"
        " vec4 t4 = texture2D(uTH, uv); float th = t4.r; float op = floor(t4.g + 0.5); if (op > 0.0) th += op * zs; th = max(th, 0.0);\n"
        " vec2 nn = vec2(0.0); float k = 0.0; for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { vec4 q = tFN((px + vec2(float(dx), float(dy))) / uVp); if (q.z > 0.0 && abs(q.z - z0) < z0 * 0.05) { nn += q.xy; k += 1.0; } }\n"
        " nn /= max(k, 1.0); vec3 n = vec3(nn, -sqrt(max(0.0, 1.0 - dot(nn, nn)))); n = normalize(n);\n"
        " vec3 v = vec3((px.x - uVp.x * 0.5) / uF, (px.y - uVp.y * 0.5) / uF, 1.0); float ct = abs(dot(n, v)) / length(v), e = 1.0 - ct, sch = 0.1 + 0.9 * e * e * e * e;\n"
        " vec4 S = tFC(uv), B = tFB(uv); float sg = fn.w, a0 = B.a; float Fv = a0 < 0.999 ? max(0.0, (S.a - a0) / (1.0 - a0)) : 0.0, F = min(1.0, max(Fv, sch));\n"
        " vec3 bg = texture2D(uSC, uv).rgb; float trap = 0.0;\n"
        " if (uPh < 0.5) { float eta = texture2D(uFX, uv).r; if (eta < 0.5) eta = 1.4; float dsp = (eta - 1.0) * 0.03; vec3 dI = v / length(v), P0 = v * z0, od, o2; vec2 su, sur, sub; float hz = B.a;\n"   /* 색마다 굴절률 조금 다르게 (색 갈라짐) · 눈동자 가장자리에서 본 것과의 차이 = 흐림 */
        "  float rg = trc(dI, P0, n, eta, op, th, z0, su, od); vec2 mv = su - uv; float kd = dsp / max(eta - 1.0, 0.05); sur = su - mv * kd; sub = su + mv * kd;\n"
        "  float coc = rg > 0.5 ? length(mv * uVp) * 0.03 : 0.0;\n"
        "  { vec2 d1 = (sur - su) * uVp, d2 = (sub - su) * uVp; if (length(d1) > 3.0) sur = su + d1 * (3.0 / length(d1)) / uVp; if (length(d2) > 3.0) sub = su + d2 * (3.0 / length(d2)) / uVp; }\n"
        "  vec2 spx = su * uVp; float la = length(dFdx(spx)), lb = length(dFdy(spx)), fr = max(min(max(0.5 * max(la, lb), coc * hz * 3.0), 24.0), 3.0 * hz);\n"
        "  if (rg < -0.5) trap = 1.0; else if (rg < 0.5) { float ue = dot(od, uUp); bg = min(vec3(1.0), (mix(uGr, uSk, smoothstep(0.0, 1.0, clamp(ue + 0.6, 0.0, 1.0))) + pow(1.0 - abs(ue), 3.0) * 0.35) * 0.6); } else if (su.x >= 0.0) { vec3 cg = smp(su, fr, z0, bg); vec3 c0 = c4(su, fr); float kf = 1.0 - smoothstep(3.0, 10.0, max(la, lb)); bg = clamp(vec3(cg.r + (c4(sur, fr).r - c0.r) * kf, cg.g, cg.b + (c4(sub, fr).b - c0.b) * kf), 0.0, 1.0); } }\n"
   /* 비친 곳이 금속이면 반사까지 끝난 색 */
        " vec3 dd = v / length(v), rr = reflect(dd, n); float upr = dot(rr, uUp), tt = smoothstep(0.0, 1.0, clamp((upr + 0.6) / 1.0, 0.0, 1.0)), hz = pow(1.0 - abs(upr), 3.0) * 0.35;\n"" float spd = max(dot(rr, uLc), 0.0), spc = pow(spd, 200.0) * 2.5 + pow(spd, 12.0) * 0.35; vec3 Rc = mix(uGr, uSk, tt) + hz; vec3 P0 = v * z0; float hit = 0.0, hitM = 0.0; vec3 hc = vec3(0.0);\n"" float sp0 = 0.0; for (int k2 = 1; k2 <= 24; k2++) { if (rr.z <= -0.95 || (sg < -1.5 && uMRo > 0.5)) break; float st = z0 * 0.03 * pow(float(k2), 1.35); vec3 Q = P0 + rr * st; if (Q.z < 0.05) break; vec2 sp2 = vec2(uVp.x * 0.5 + uF * Q.x / Q.z, uVp.y * 0.5 + uF * Q.y / Q.z);\n""   if (sp2.x < 0.0 || sp2.y < 0.0 || sp2.x >= uVp.x || sp2.y >= uVp.y) break; float zq = lz(texture2D(uSD, sp2 / uVp).r);\n""   if (Q.z > zq) { float lo = sp0, hi = st; for (int b = 0; b < 6; b++) { float md = (lo + hi) * 0.5; vec3 Qm = P0 + rr * md; if (Qm.z < 0.05) { lo = md; continue; } vec2 sm = vec2(uVp.x * 0.5 + uF * Qm.x / Qm.z, uVp.y * 0.5 + uF * Qm.y / Qm.z); if (Qm.z > lz(texture2D(uSD, sm / uVp).r)) hi = md; else lo = md; }\n""     Q = P0 + rr * hi; sp2 = vec2(uVp.x * 0.5 + uF * Q.x / Q.z, uVp.y * 0.5 + uF * Q.y / Q.z); zq = lz(texture2D(uSD, sp2 / uVp).r); if (Q.z - zq < (st - sp0) * 0.35 + z0 * 0.06) { vec4 h4 = texture2D(uSC, sp2 / uVp); if (h4.a < 0.25) break; { vec4 fm = texture2D(uMN, sp2 / uVp); if (fm.z > 0.0 && abs(fm.z - zq) < fm.z * 0.02) { hitM = 1.0; if (uPh < 0.5) h4 = vec4(texture2D(uMC, sp2 / uVp).rgb, 1.0); } }\n""     float ed = min(min(sp2.x, uVp.x - 1.0 - sp2.x), min(sp2.y, uVp.y - 1.0 - sp2.y)) / 40.0; hit = min(1.0, ed) * clamp(float(24 - k2) / 6.0, 0.0, 1.0); hc = h4.rgb / max(h4.a, 1e-3); break; } } sp0 = st; }\n"" vec3 lg = vec3(0.0); for (int li = 0; li < 8; li++) { if (li >= uLn) break; vec4 a = uLq[li * 2], b2 = uLq[li * 2 + 1]; vec3 dl3 = a.xyz - P0; float dd = dot(dl3, dl3); if (dd > a.w || dd < 1e-8) continue; float s2 = dot(rr, dl3) / sqrt(dd); if (s2 <= 0.0) continue; float kk = 1.0 - dd / a.w; lg += b2.rgb * (pow(s2, 900.0) * 90.0 + pow(s2, 90.0) * 0.9) * kk * kk / (1.0 + dd * 0.05); }\n"
        " if (sg < 0.0) { vec3 Rm = min(vec3(20.0), Rc * 0.5 * (1.0 - hit) + hc * hit + spc + lg); if (sg < -1.5 && uMRo > 0.5) Rm = texture2D(uMR, uv).rgb + spc + lg; gl_FragColor = vec4(min(vec3(1.0), mix(texture2D(uSC, uv).rgb, B.rgb * Rm, a0)), uPh > 0.5 && hitM > 0.5 ? 0.5 : 1.0); return; }\n"
        " Rc = min(vec3(20.0), (Rc * (1.0 - hit) + hc * hit) * 0.7 + S.rgb * 0.3 + spc + lg); if (trap > 0.5) bg = Rc * 0.8;\n"
        " float tr = max(uTr, 0.02), sk = 0.15 + 0.85 * (1.0 - tr), sa = sg * 0.125 / tr, T = exp(-sa * th), mx = max(B.r, max(B.g, B.b)); vec3 h = mx > 1e-4 ? B.rgb / mx : vec3(1.0); vec3 Tc = exp(-sa * th * (0.4 + 1.2 * (1.0 - h))); vec3 R = Rc;\n"
        " gl_FragColor = vec4((1.0 - F) * (bg * Tc + B.rgb * (1.0 - T) * sk) + F * R + (op > 0.0 ? 0.0 : 0.08 * clamp(1.0 - th / 0.2, 0.0, 1.0)) * R, 1.0); }\n";   /* 닫힌 유리: 겉면 코팅처럼 반사를 조금 더 (렌즈 · 구슬에서도 반사가 보이게) */
    rtPF = rtProg(VS, FSF, 0); *(void **)&GX.DrawBuffers = SDL_GL_GetProcAddress("glDrawBuffers"); *(void **)&GX.Scissor = SDL_GL_GetProcAddress("glScissor"); rtPF4 = GX.DrawBuffers && !getenv("JDH_NOMRT") ? rtProg(VS, FSF4, 0) : 0; rtPT = rtProg(VS, FST, 0); rtPC = rtProg(VSQ, FSC, 1);
    { static const char *FSH = "#version 120\nuniform sampler2D uSD; uniform vec2 uVp, uAB;\nfloat lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n"
        "void main() { vec2 o = floor(gl_FragCoord.xy) * 8.0 - 8.0; float m = 1e30; for (int y = 0; y < 24; y++) for (int x = 0; x < 24; x++) { vec2 p = o + vec2(float(x), float(y)) + 0.5; if (p.x < 0.0 || p.y < 0.0 || p.x > uVp.x || p.y > uVp.y) continue; float d = texture2D(uSD, p / uVp).r; m = min(m, lz(d)); } gl_FragColor = vec4(m, 0.0, 0.0, 1.0); }\n";
      rtPH = getenv("JDH_HIZ") ? rtProg(VSQ, FSH, 1) : 0;   /* 기본 끔 — 사용자 PC 에서 켜면 느렸음 (JDH_HIZ=1 = 켬) */   /* 건너뛸 때도 원래 걸음을 그대로 흉내 냄 (깊이 읽기만 생략 · 결과 같음) */ }
    if (!rtPF || !rtPT || !rtPC) { rt_sys("GLManager: 사실적 투명 셰이더를 만들지 못해 보통 반투명으로 그립니다"); return 0; }
    const char *nf[2] = {"uVp", "uPj"}; for (int i = 0; i < 2; i++) { rtUf[i] = G.GetUniformLocation(rtPF, nf[i]); rtUt[i] = G.GetUniformLocation(rtPT, nf[i]); }
    rtUf[2] = G.GetUniformLocation(rtPF, "uM"); rtUt[2] = G.GetUniformLocation(rtPT, "uVp2"); rtUf[3] = G.GetUniformLocation(rtPC, "uTr"); rtUr[0] = G.GetUniformLocation(rtPC, "uUp"); rtUr[1] = G.GetUniformLocation(rtPC, "uLc"); rtUr[2] = G.GetUniformLocation(rtPC, "uSk"); rtUr[3] = G.GetUniformLocation(rtPC, "uGr"); rtUl[0] = G.GetUniformLocation(rtPC, "uLn"); rtUl[1] = G.GetUniformLocation(rtPC, "uLq");
    const char *nc[8] = {"uVp", "uAB", "uF", "uSC", "uSD", "uTH", "uFN", "uFC"}; for (int i = 0; i < 8; i++) rtUc[i] = G.GetUniformLocation(rtPC, nc[i]);
    GLint pv; G.GetIntegerv(GL_CURRENT_PROGRAM, &pv);
    G.UseProgram(rtPT); G.Uniform1i(G.GetUniformLocation(rtPT, "uSD"), 4);
    G.UseProgram(rtPC); for (int i = 0; i < 6; i++) { static const char *sn[6] = {"uSC", "uSD", "uTH", "uFN", "uFC", "uFB"}; G.Uniform1i(G.GetUniformLocation(rtPC, sn[i]), 4 + i); } G.Uniform1i(G.GetUniformLocation(rtPC, "uMR"), 10); G.Uniform1i(G.GetUniformLocation(rtPC, "uMN"), 11); G.Uniform1i(G.GetUniformLocation(rtPC, "uMB"), 12); G.Uniform1i(G.GetUniformLocation(rtPC, "uMC"), 13); G.Uniform1i(G.GetUniformLocation(rtPC, "uBN"), 14); G.Uniform1i(G.GetUniformLocation(rtPC, "uFX"), 15);
    G.UseProgram((GLuint)pv);
    GX.GenFramebuffers(1, &rtFbo); GX.GenTextures(12, rtT); GX.GenTextures(1, &rtHZ);
    if (rtPH) { G.UseProgram(rtPH); G.Uniform1i(G.GetUniformLocation(rtPH, "uSD"), 4); G.UseProgram(rtPC); G.Uniform1i(G.GetUniformLocation(rtPC, "uHZ"), 3); G.UseProgram((GLuint)pv); } G.GenBuffers(1, &rtVb); G.GenBuffers(1, &rtQb);
    float q[6] = {-1, -1, 3, -1, -1, 3}; GLint ab; G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &ab); G.BindBuffer(GL_ARRAY_BUFFER, rtQb); G.BufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW); G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)ab);
    RTG = 1; return 1;
}
static int rtGLSize(int w, int h) {   /* 판 텍스쳐 (창 크기가 바뀌면 다시) */
    static int fmH = 0; if (rtW == w && rtH == h && fmH == hdOn) return 1; fmH = hdOn;
    static const GLint IF[12] = {0x8814, GL_RGBA8, GL_RGBA8, 0x81A6, 0x8814, GL_RGBA8, 0x81A6, 0x8814, GL_RGBA8, GL_RGBA8, 0x8814, 0x8814}; static const GLenum FM[12] = {GL_RGBA, GL_RGBA, GL_RGBA, GL_DEPTH_COMPONENT, GL_RGBA, GL_RGBA, GL_DEPTH_COMPONENT, GL_RGBA, GL_RGBA, GL_RGBA, GL_RGBA, GL_RGBA};
    static const GLenum TY[12] = {GL_FLOAT, GL_UNSIGNED_BYTE, GL_UNSIGNED_BYTE, GL_UNSIGNED_INT, GL_FLOAT, GL_UNSIGNED_BYTE, GL_UNSIGNED_INT, GL_FLOAT, GL_UNSIGNED_BYTE, GL_UNSIGNED_BYTE, GL_FLOAT, GL_FLOAT};
    G.ActiveTexture(GL_TEXTURE4); GLint ob; G.GetIntegerv(GL_TEXTURE_BINDING_2D, &ob);
    for (int i = 0; i < 12; i++) { G.BindTexture(GL_TEXTURE_2D, rtT[i]); G.TexImage2D(GL_TEXTURE_2D, 0, hdOn && (i == RT_SC || i == RT_MC) ? 0x881A : IF[i], w, h, 0, FM[i], TY[i], NULL); GLint fl = (i == RT_SC || i == RT_MC) ? GL_LINEAR : GL_NEAREST;   /* 비칠 색은 부드럽게 섞어 읽음 */
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fl); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fl);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (FM[i] == GL_DEPTH_COMPONENT) G.TexParameteri(GL_TEXTURE_2D, 0x884C /* COMPARE_MODE */, GL_NONE); }
    rtHW = (w + 7) / 8; rtHH = (h + 7) / 8; G.BindTexture(GL_TEXTURE_2D, rtHZ); G.TexImage2D(GL_TEXTURE_2D, 0, 0x8814, rtHW, rtHH, 0, GL_RGBA, GL_FLOAT, NULL);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    G.BindTexture(GL_TEXTURE_2D, (GLuint)ob); G.ActiveTexture(GL_TEXTURE0);
    GLint of; G.GetIntegerv(0x8CA6, &of); GX.BindFramebuffer(0x8D40, rtFbo);
    if (rtPH) { GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtHZ, 0); rtHon = GX.CheckFramebufferStatus(0x8D40) == 0x8CD5; }
    GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, rtT[RT_FD], 0); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_FN], 0); int ok1 = GX.CheckFramebufferStatus(0x8D40) == 0x8CD5;
    GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_TH], 0); int ok2 = GX.CheckFramebufferStatus(0x8D40) == 0x8CD5;
    GX.BindFramebuffer(0x8D40, (GLuint)of);
    if (!ok1 || !ok2) { rt_sys("GLManager: 사실적 투명 판을 만들지 못해 보통 반투명으로 그립니다"); RTG = 0; return 0; }
    rtW = w; rtH = h; return 1;
}
static void rtAttr(int on) {
    static const GLuint L[5] = {1, 6, 7, 11, 12};
    if (!on) { for (int i = 0; i < 5; i++) G.DisableVertexAttribArray(L[i]); return; }
    for (int i = 0; i < 5; i++) G.EnableVertexAttribArray(L[i]);
    G.VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(RTV), (void *)0); G.VertexAttribPointer(6, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RTV), (void *)offsetof(RTV, c));
    G.VertexAttribPointer(7, 4, GL_FLOAT, GL_FALSE, sizeof(RTV), (void *)offsetof(RTV, n)); G.VertexAttribPointer(11, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RTV), (void *)offsetof(RTV, b));
    G.VertexAttribPointer(12, 1, GL_FLOAT, GL_FALSE, sizeof(RTV), (void *)offsetof(RTV, sd));
}
static int rtNF, rtNB;   /* 앞면 · 뒷면 꼭짓점 수 (rtVb = 앞면 다음 뒷면) */
static int rtGLFront(int w, int h, double n, double f) {   /* 0 = 이 프레임은 보통 반투명으로 */
    int nr = 0; for (int i = 0; i < nT3B; i++) if (T3B[i].rt && !RT_SKIP(&T3B[i])) nr++;
    if (!nr || !rtGLInit() || !rtGLSize(w, h)) return 0;
    static RTV *V; static int cap; if (cap < nr * 3) { cap = nr * 3 + 3072; V = jb_realloc(V, sizeof(RTV) * cap); }
    int k = 0;
    for (int pass = 1; pass <= 2; pass++) for (int i = 0; i < nT3B; i++) { const Tri3 *T = &T3B[i]; if (T->rt != pass || RT_SKIP(T)) continue;
        float P[3][3]; for (int q = 0; q < 3; q++) { float z = T->cz[q] > 1e-6f ? T->cz[q] : T->depth; P[q][0] = (T->v[q].position.x - C3W / 2) * z / C3f; P[q][1] = -(T->v[q].position.y - C3H / 2) * z / C3f; P[q][2] = z; }
        float a[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]}, b[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]};
        float nx = a[1] * b[2] - a[2] * b[1], ny = a[2] * b[0] - a[0] * b[2], nz = a[0] * b[1] - a[1] * b[0], l = sqrtf(nx * nx + ny * ny + nz * nz); if (l < 1e-12f) l = 1; nx /= l; ny /= l; nz /= l;
        if (nx * P[0][0] + ny * P[0][1] + nz * P[0][2] > 0) { nx = -nx; ny = -ny; }
        for (int q = 0; q < 3; q++) { RTV *o = &V[k++]; o->x = T->v[q].position.x; o->y = T->v[q].position.y; o->z = P[q][2]; memcpy(o->c, &T->v[q].color, 4); rtVN(T, q, P[q], nx, ny, &o->n[0], &o->n[1]); o->n[2] = 0; o->n[3] = T->sg;
            o->b[0] = T->bc[0]; o->b[1] = T->bc[1]; o->b[2] = T->bc[2]; o->b[3] = T->a0; o->sd = (pass == 1 ? 1.0f : -1.0f) * (T->ior > 0 ? T->ior : 1.4f); }
        if (pass == 1) rtNF = k;
    }
    rtNB = k - rtNF;
    {   /* (최적화) 합성할 칸 = 앞면 삼각형들의 화면 범위 + 여유 6 화소 (그 밖은 합성 셰이더를 돌리지 않음) */
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (int q = 0; q < k; q++) { x0 = fminf(x0, V[q].x); x1 = fmaxf(x1, V[q].x); y0 = fminf(y0, V[q].y); y1 = fmaxf(y1, V[q].y); }
        int X0 = (int)floorf(x0) - 6, X1 = (int)ceilf(x1) + 6, Y0 = h - ((int)ceilf(y1) + 6), Y1 = h - ((int)floorf(y0) - 6);
        rtBB[0] = X0 < 0 ? 0 : X0; rtBB[1] = Y0 < 0 ? 0 : Y0; rtBB[2] = X1 > w ? w : X1; rtBB[3] = Y1 > h ? h : Y1;
        if (getenv("JDH_NORTSCISSOR") || rtBB[2] <= rtBB[0] || rtBB[3] <= rtBB[1]) { rtBB[0] = 0; rtBB[1] = 0; rtBB[2] = w; rtBB[3] = h; } }
    int m0 = k, nm = 0; for (int i = 0; i < nT3B; i++) if (T3B[i].rt == 1 && T3B[i].sg < 0 && !RT_SKIP(&T3B[i])) nm++;   /* 금속 앞면을 한 번 더 (유리 뒤 금속의 반사용) */
    if (nm) { if (cap < k + nm * 3) { cap = k + nm * 3 + 3072; V = jb_realloc(V, sizeof(RTV) * cap); } for (int j = 0; j < rtNF; j += 3) if (V[j].n[3] < 0) { memcpy(&V[k], &V[j], sizeof(RTV) * 3); k += 3; } }
    int rtNM = k - m0; rtNM_ = rtNM; rtNG_ = rtNF / 3 - rtNM / 3;
    GLint of; G.GetIntegerv(0x8CA6, &of); GLfloat cc[4]; GX.GetFloatv(GL_COLOR_CLEAR_VALUE, cc);   /* SDL 이 지우는 색을 기억하므로 되돌림 */
    G.BindBuffer(GL_ARRAY_BUFFER, rtVb); G.BufferData(GL_ARRAY_BUFFER, sizeof(RTV) * k, V, GL_STREAM_DRAW);
    GX.BindFramebuffer(0x8D40, rtFbo); GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, rtT[RT_FD], 0); G.Viewport(0, 0, w, h);
    G.UseProgram(rtPF); pxJU(rtPF, 1); G.Uniform2f(rtUf[0], (float)w, (float)h); G.Uniform4f(rtUf[1], (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1);
    rtAttr(1); G.Disable(GL_BLEND); G.Disable(GL_POLYGON_OFFSET_FILL); G.Enable(GL_DEPTH_TEST);
    int mrtDone = 0;
    if (rtPF4 && rtMRT != 0) {   /* (최적화) 네 판 (법선 · 앞면 색 · 몸 색 · 굴절률) 을 한 번에 — 안 되는 기계면 예전처럼 네 번 */
        static const GLenum DB4[4] = {0x8CE0, 0x8CE1, 0x8CE2, 0x8CE3}; static const int TX4[4] = {RT_FN, RT_FC, RT_FB, RT_FX};
        for (int i = 0; i < 4; i++) GX.FramebufferTexture2D(0x8D40, 0x8CE0 + i, GL_TEXTURE_2D, rtT[TX4[i]], 0);
        GX.DrawBuffers(4, DB4);
        if (rtMRT < 0) rtMRT = GX.CheckFramebufferStatus(0x8D40) == 0x8CD5;
        if (rtMRT) { G.UseProgram(rtPF4); pxJU(rtPF4, 1); G.Uniform2f(G.GetUniformLocation(rtPF4, "uVp"), (float)w, (float)h); G.Uniform4f(G.GetUniformLocation(rtPF4, "uPj"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1);
            GX.ClearColor(0, 0, 0, 0); G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); G.DepthFunc(GL_LESS); if (rtNF) G.DrawArrays(GL_TRIANGLES, 0, rtNF); mrtDone = 1;
            G.UseProgram(rtPF); }
        for (int i = 1; i < 4; i++) GX.FramebufferTexture2D(0x8D40, 0x8CE0 + i, GL_TEXTURE_2D, 0, 0);
        GX.DrawBuffers(1, DB4); }
    for (int m = 0; m < 4 && !mrtDone; m++) {   /* 0 법선 · 깊이 · 흡수 → 1 앞면 색 → 2 몸 색 · 원래 알파 → 3 굴절률 (같은 깊이 = 맨 앞 면) */
        static const int TX[4] = {RT_FN, RT_FC, RT_FB, RT_FX}; GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[TX[m]], 0);
        GX.ClearColor(0, 0, 0, 0); if (!m) { G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); G.DepthFunc(GL_LESS); } else { G.Clear(GL_COLOR_BUFFER_BIT); G.DepthMask(GL_FALSE); G.DepthFunc(GL_LEQUAL); }
        G.Uniform1i(rtUf[2], m); if (rtNF) G.DrawArrays(GL_TRIANGLES, 0, rtNF);
    }
    GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_BN], 0); GX.ClearColor(0, 0, 0, 0); G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); G.DepthFunc(GL_LESS);   /* 맨 앞 뒷면: 방향 · 깊이 (빛이 실제로 나가는 면) */
    G.Uniform1i(rtUf[2], 0); if (rtNB && rtNG_ > 0) G.DrawArrays(GL_TRIANGLES, rtNF, rtNB);   /* (최적화) 유리가 없으면 뒷면은 안 그림 (금속만 = 쓰지 않음) */
    int mrt2 = 0;
    if (rtPF4 && rtMRT == 1 && rtNM) {   /* (최적화) 금속 두 판도 한 번에 */
        static const GLenum DB3[3] = {0x8CE0, 0 /* GL_NONE */, 0x8CE2};
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_MN], 0); GX.FramebufferTexture2D(0x8D40, 0x8CE2, GL_TEXTURE_2D, rtT[RT_MB], 0); GX.DrawBuffers(3, DB3);
        if (GX.CheckFramebufferStatus(0x8D40) == 0x8CD5) { G.UseProgram(rtPF4); GX.ClearColor(0, 0, 0, 0); G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); G.DepthFunc(GL_LESS); G.DrawArrays(GL_TRIANGLES, m0, rtNM); G.UseProgram(rtPF); mrt2 = 1; }
        GX.FramebufferTexture2D(0x8D40, 0x8CE2, GL_TEXTURE_2D, 0, 0); GX.DrawBuffers(1, DB3); }
    for (int m = 0; m < 3 && !mrt2; m += 2) {   /* 맨 앞 금속만: 0 법선 → MN · 2 몸 색 · 반사율 → MB */
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[m ? RT_MB : RT_MN], 0); GX.ClearColor(0, 0, 0, 0);
        if (!m) { G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); G.DepthFunc(GL_LESS); } else { G.Clear(GL_COLOR_BUFFER_BIT); G.DepthMask(GL_FALSE); G.DepthFunc(GL_LEQUAL); }
        G.Uniform1i(rtUf[2], m); if (rtNM) G.DrawArrays(GL_TRIANGLES, m0, rtNM);
    }
    rtAttr(0); GX.BindFramebuffer(0x8D40, (GLuint)of); GX.ClearColor(cc[0], cc[1], cc[2], cc[3]); G.Viewport(0, 0, w, h); G.DepthMask(GL_TRUE); G.DepthFunc(GL_LEQUAL); G.Enable(GL_BLEND);
    G.ActiveTexture(GL_TEXTURE3); G.BindTexture(GL_TEXTURE_2D, rtT[RT_FN]); G.ActiveTexture(GL_TEXTURE0);   /* 보통 반투명이 앞면 뒤 / 앞을 가름 (uRtD) */
    return 1;
}
static void rtGLComp(int w, int h, double n, double f) {   /* 장면 베끼기 → 두께 → 합성 (원래 판에) */
    GLint of; G.GetIntegerv(0x8CA6, &of); GLfloat cc[4]; GX.GetFloatv(GL_COLOR_CLEAR_VALUE, cc);
    G.ActiveTexture(GL_TEXTURE4); G.BindTexture(GL_TEXTURE_2D, rtT[RT_SD]); GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    G.ActiveTexture(GL_TEXTURE5); G.BindTexture(GL_TEXTURE_2D, rtT[RT_SC]); GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    G.ActiveTexture(GL_TEXTURE4); G.BindTexture(GL_TEXTURE_2D, rtT[RT_SD]);
    if (rtNG_ > 0) {   /* (최적화) 유리가 없으면 두께 판을 건너뜀 (금속만 = 쓰지 않음) */
    /* 두께: 앞면 −z · 뒷면 +z (더하기) · 장면 깊이 뒤는 버림 */
    GX.BindFramebuffer(0x8D40, rtFbo); GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_TH], 0);
    G.Viewport(0, 0, w, h); GX.ClearColor(0, 0, 0, 0); G.Clear(GL_COLOR_BUFFER_BIT); G.Disable(GL_DEPTH_TEST); G.Enable(GL_BLEND); G.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    G.UseProgram(rtPT); pxJU(rtPT, 1); G.Uniform2f(rtUt[0], (float)w, (float)h); G.Uniform4f(rtUt[1], (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1); G.Uniform2f(rtUt[2], (float)w, (float)h);
    G.BindBuffer(GL_ARRAY_BUFFER, rtVb); rtAttr(1); G.DrawArrays(GL_TRIANGLES, 0, rtNF + rtNB); rtAttr(0);
    }
    if (rtPH && rtHon > 0 && rtNG_ > 0) {   /* (최적화) 칸마다 가장 가까운 장면 깊이 (유리 너머 따라가기가 빈 칸을 건너뜀) */
        GX.BindFramebuffer(0x8D40, rtFbo); GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtHZ, 0);
        G.Viewport(0, 0, rtHW, rtHH); G.Disable(GL_BLEND); G.Disable(GL_DEPTH_TEST); G.UseProgram(rtPH);
        G.Uniform2f(G.GetUniformLocation(rtPH, "uVp"), (float)w, (float)h); G.Uniform2f(G.GetUniformLocation(rtPH, "uAB"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)));
        G.BindBuffer(GL_ARRAY_BUFFER, rtQb); G.EnableVertexAttribArray(1); G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0); G.DrawArrays(GL_TRIANGLES, 0, 3); G.DisableVertexAttribArray(1); }
    GX.BindFramebuffer(0x8D40, (GLuint)of); GX.ClearColor(cc[0], cc[1], cc[2], cc[3]); G.Viewport(0, 0, w, h);
    static const int TX[6] = {RT_SC, RT_SD, RT_TH, RT_FN, RT_FC, RT_FB}; for (int i = 0; i < 6; i++) { G.ActiveTexture(GL_TEXTURE4 + i); G.BindTexture(GL_TEXTURE_2D, rtT[TX[i]]); }
    G.ActiveTexture(GL_TEXTURE3); G.BindTexture(GL_TEXTURE_2D, rtHZ);
    G.ActiveTexture(GL_TEXTURE0); G.Disable(GL_BLEND); G.Disable(GL_DEPTH_TEST);
    G.UseProgram(rtPC); G.Uniform3f(G.GetUniformLocation(rtPC, "uHS"), (float)rtHW, (float)rtHH, rtPH && rtHon > 0 && rtNG_ > 0 ? 1.0f : 0.0f); G.Uniform2f(rtUc[0], (float)w, (float)h); G.Uniform2f(rtUc[1], (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n))); G.Uniform1f(rtUc[2], (float)C3f); G.Uniform1f(rtUf[3], (float)OPX_TR); { float R12[12]; rtReflU(R12); G.Uniform3f(rtUr[0], R12[0], R12[1], R12[2]); G.Uniform3f(rtUr[1], R12[3], R12[4], R12[5]); G.Uniform3f(rtUr[2], R12[6], R12[7], R12[8]); G.Uniform3f(rtUr[3], R12[9], R12[10], R12[11]); float LT[65]; int nl = rtLightsU(LT); float L4[64]; for (int i = 0; i < nl; i++) { memcpy(L4 + i * 8, LT + 1 + i * 8, 3 * 4); L4[i * 8 + 3] = LT[1 + i * 8 + 6]; memcpy(L4 + i * 8 + 4, LT + 1 + i * 8 + 3, 3 * 4); L4[i * 8 + 7] = 0; } G.Uniform1i(rtUl[0], nl); if (nl) G.Uniform4fv(rtUl[1], nl * 2, L4); }
    G.ActiveTexture(GL_TEXTURE0 + 10); G.BindTexture(GL_TEXTURE_2D, MIRON ? (GLuint)MRTEX : 0); G.ActiveTexture(GL_TEXTURE0 + 11); G.BindTexture(GL_TEXTURE_2D, rtT[RT_MN]); G.ActiveTexture(GL_TEXTURE0 + 12); G.BindTexture(GL_TEXTURE_2D, rtT[RT_MB]); G.ActiveTexture(GL_TEXTURE0 + 14); G.BindTexture(GL_TEXTURE_2D, rtT[RT_BN]); G.ActiveTexture(GL_TEXTURE0 + 15); G.BindTexture(GL_TEXTURE_2D, rtT[RT_FX]); G.ActiveTexture(GL_TEXTURE0); G.Uniform1f(G.GetUniformLocation(rtPC, "uMRo"), MIRON ? 1.0f : 0.0f);   /* 평면 거울 그림 */
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb); G.EnableVertexAttribArray(1); G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    { GLint uph = G.GetUniformLocation(rtPC, "uPh");
      if (rtNM_ > 0) {   /* 1 단계: 맨 앞 금속의 반사 · 반짝임까지 끝난 색 → MC (유리 너머로 비칠 때 그대로 씀) */
        GX.BindFramebuffer(0x8D40, rtFbo); GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_MC], 0);
        G.ActiveTexture(GL_TEXTURE0 + 13); G.BindTexture(GL_TEXTURE_2D, 0); G.ActiveTexture(GL_TEXTURE0);
        if (GX.Scissor) { G.Enable(GL_SCISSOR_TEST); GX.Scissor(rtBB[0], rtBB[1], rtBB[2] - rtBB[0], rtBB[3] - rtBB[1]); }
        G.Uniform1f(uph, 1.0f); G.DrawArrays(GL_TRIANGLES, 0, 3); G.Uniform1f(uph, 0.0f); G.Disable(GL_SCISSOR_TEST); GX.BindFramebuffer(0x8D40, (GLuint)of); }
      G.ActiveTexture(GL_TEXTURE0 + 13); G.BindTexture(GL_TEXTURE_2D, rtT[RT_MC]); G.ActiveTexture(GL_TEXTURE0); G.Uniform1f(uph, 0.0f); }
    if (GX.Scissor) { G.Enable(GL_SCISSOR_TEST); GX.Scissor(rtBB[0], rtBB[1], rtBB[2] - rtBB[0], rtBB[3] - rtBB[1]); }   /* (최적화) 유리 · 금속 칸만 합성 */
    G.DrawArrays(GL_TRIANGLES, 0, 3); G.Disable(GL_SCISSOR_TEST); G.DisableVertexAttribArray(1);
    for (int u = 13; u <= 15; u++) { G.ActiveTexture(GL_TEXTURE0 + u); G.BindTexture(GL_TEXTURE_2D, 0); } G.ActiveTexture(GL_TEXTURE0);
    G.Enable(GL_BLEND); G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); G.Enable(GL_DEPTH_TEST); G.DepthFunc(GL_LEQUAL);
    G.ActiveTexture(GL_TEXTURE3); G.BindTexture(GL_TEXTURE_2D, rtT[RT_FN]); G.ActiveTexture(GL_TEXTURE0);
}
/* opx.setHDR — 3D 를 16 비트 실수 판에 그림 (배경 · 하늘은 시작할 때 화면에서 옮김) → 효과 (그림자 · 가림 · 블룸) 까지 1 을 넘는 밝기로 → 끝에서 노출 · 톤매핑해 화면에
 *   판의 값 = 감마 색 그대로 (1 을 넘을 수 있음) 라 반투명 섞기 · 안개 · 곱하는 효과의 모양은 예전과 같음 · 노출 · 톤매핑만 선형으로 풀어 셈 · JDH_NOHDR=1 = 끔 */
static GLuint hdFbo, hdT, hdD, hdL, hdX[2], hdPT, hdPL, hdPX; static int hdW, hdH, hdOK = -1, hdXi, hdXn; static double hdXt;
static void (APIENTRY *hdBlit)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
static void hdTex(GLuint t, GLint ifm, int w, int h, GLint fl) { int dp = ifm == 0x88F0; G.BindTexture(GL_TEXTURE_2D, t); G.TexImage2D(GL_TEXTURE_2D, 0, ifm, w, h, 0, dp ? 0x84F9 : GL_RGBA, dp ? 0x84FA : GL_FLOAT, NULL);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fl); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fl == GL_LINEAR_MIPMAP_NEAREST ? GL_LINEAR : fl); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }
static int hdInit(void) {
    if (hdOK >= 0) return hdOK; hdOK = 0; if (getenv("JDH_NOHDR") || !rtGLInit()) return 0; *(void **)&hdBlit = SDL_GL_GetProcAddress("glBlitFramebuffer"); if (!hdBlit) return 0;
    static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
    static const char *FT = "#version 120\nuniform sampler2D uS, uX; uniform vec2 uDst; uniform float uE; uniform int uTm;\n"
        "void main() { vec3 c = pow(max(texture2D(uS, gl_FragCoord.xy / uDst).rgb, vec3(0.0)), vec3(2.2)); float e = uE > 0.0 ? uE : texture2D(uX, vec2(0.5)).r; c *= e;\n"
        "  if (uTm == 1) { float p = max(c.r, max(c.g, c.b)); if (p > 0.6) { float q = 1.0 - 0.16 / (p - 0.2); c = mix(c * (q / p), vec3(q), 1.0 - 1.0 / (0.15 * (p - q) + 1.0)); } }\n"   /* 부드럽게: 0.6 (선형) 까지 그대로 · 그 위만 1 로 다가가며 흰색으로 */
        "  else if (uTm == 2) { c = c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14); }\n"   /* 영화: ACES 근사 */
        "  gl_FragColor = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0); }\n";
    static const char *FL = "#version 120\nuniform sampler2D uS; uniform vec2 uDst;\nvoid main() { vec2 uv = gl_FragCoord.xy / uDst; float s = 0.0; for (int y = 0; y < 2; y++) for (int x = 0; x < 2; x++) { vec3 c = pow(max(texture2D(uS, uv + (vec2(float(x), float(y)) - 0.5) * 0.5 / uDst).rgb, vec3(0.0)), vec3(2.2)); s += log(max(dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-3)); } gl_FragColor = vec4(s * 0.25); }\n";
    static const char *FX = "#version 120\nuniform sampler2D uS, uX; uniform float uE;\nvoid main() { float e = clamp(0.2 / exp(texture2D(uS, vec2(0.5), 12.0).r), 0.25, 6.0); gl_FragColor = vec4(mix(texture2D(uX, vec2(0.5)).r, e, uE)); }\n";
    hdPT = rtProg(VSQ, FT, 1); hdPL = rtProg(VSQ, FL, 1); hdPX = rtProg(VSQ, FX, 1); if (!hdPT || !hdPL || !hdPX) return 0;
    GX.GenFramebuffers(1, &hdFbo); GX.GenTextures(1, &hdT); GX.GenTextures(1, &hdD); GX.GenTextures(1, &hdL); GX.GenTextures(2, hdX); hdOK = 1; return 1;
}
static int hdBegin(int w, int h, GLuint *of) {
    if (!OPX_HDR || MIRP || w < 16 || h < 16 || !hdInit()) return 0;
    GLint o, ob; G.GetIntegerv(0x8CA6, &o); G.ActiveTexture(GL_TEXTURE0); G.GetIntegerv(GL_TEXTURE_BINDING_2D, &ob); GX.BindFramebuffer(0x8D40, hdFbo);
    if (hdW != w || hdH != h) { hdTex(hdT, 0x881A, w, h, GL_NEAREST); hdTex(hdD, 0x88F0 /* DEPTH24_STENCIL8 */, w, h, GL_NEAREST); hdTex(hdL, 0x881A, 64, 64, GL_LINEAR_MIPMAP_NEAREST); hdTex(hdX[0], 0x881A, 1, 1, GL_NEAREST); hdTex(hdX[1], 0x881A, 1, 1, GL_NEAREST); hdW = w; hdH = h; hdXn = 0; }
    GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, hdT, 0); GX.FramebufferTexture2D(0x8D40, 0x821A, GL_TEXTURE_2D, hdD, 0); G.BindTexture(GL_TEXTURE_2D, (GLuint)ob);
    if (GX.CheckFramebufferStatus(0x8D40) != 0x8CD5) { GX.BindFramebuffer(0x8D40, (GLuint)o); hdOK = 0; rt_sys("optix: 16 비트 판을 만들지 못해 보통 밝기로 그립니다"); return 0; }
    GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST); G.Disable(GL_SCISSOR_TEST); GX.BindFramebuffer(0x8CA8 /* READ */, (GLuint)o); hdBlit(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    GX.BindFramebuffer(0x8D40, hdFbo); if (sc) G.Enable(GL_SCISSOR_TEST); *of = (GLuint)o; return 1;
}
static void hdQuad(GLuint p, GLuint s, GLuint x, int w, int h, float e) {
    G.UseProgram(p); G.Viewport(0, 0, w, h); G.ActiveTexture(GL_TEXTURE1); G.BindTexture(GL_TEXTURE_2D, x); G.ActiveTexture(GL_TEXTURE0); G.BindTexture(GL_TEXTURE_2D, s);
    G.Uniform1i(G.GetUniformLocation(p, "uS"), 0); G.Uniform1i(G.GetUniformLocation(p, "uX"), 1); G.Uniform2f(G.GetUniformLocation(p, "uDst"), (float)w, (float)h); G.Uniform1f(G.GetUniformLocation(p, "uE"), e); G.Uniform1i(G.GetUniformLocation(p, "uTm"), OPX_TONE); G.DrawArrays(GL_TRIANGLES, 0, 3);
}
static void hdEnd(int w, int h, GLuint of) {
    G.Disable(GL_DEPTH_TEST); G.Disable(GL_BLEND); GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST); G.Disable(GL_SCISSOR_TEST); G.DepthMask(GL_FALSE);
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb); G.EnableVertexAttribArray(1); G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    if (OPX_EXPO <= 0) {   /* 자동 노출: 화면 밝기의 로그 평균 → 0.2 에 맞추는 배수 · 눈처럼 천천히 (처음은 바로) */
        double t = perf_now(), dt = fmax(0, fmin(0.5, (t - hdXt) / 1000)); hdXt = t; GX.FramebufferTexture2D(0x8D40, 0x821A, GL_TEXTURE_2D, 0, 0);
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, hdL, 0); hdQuad(hdPL, hdT, 0, 64, 64, 0); G.BindTexture(GL_TEXTURE_2D, hdL); G.GenerateMipmap(GL_TEXTURE_2D);
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, hdX[!hdXi], 0); hdQuad(hdPX, hdL, hdX[hdXi], 1, 1, hdXn ? (float)(1 - exp(-1.6 * dt)) : 1); hdXi = !hdXi; hdXn = 1; } else hdXn = 0;
    GX.BindFramebuffer(0x8D40, of); hdQuad(hdPT, hdT, hdX[hdXi], w, h, (float)OPX_EXPO);
    G.ActiveTexture(GL_TEXTURE1); G.BindTexture(GL_TEXTURE_2D, 0); G.ActiveTexture(GL_TEXTURE0); G.DisableVertexAttribArray(1); G.Enable(GL_BLEND); G.Enable(GL_DEPTH_TEST); if (sc) G.Enable(GL_SCISSOR_TEST);
}
/* opx.setBloom — 3D 그림을 베껴 밝은 곳만 (부드러운 문턱) 반 크기로 → 1/2 씩 줄이며 번짐 (dual filter) → 키우며 더함 → 화면에 더해 섞음 · 2D / UI 는 그 뒤라 번지지 않음 */
static GLuint blFbo, blT[8], blP0, blPD, blPU, blPC; static int blW, blH, blL, blOK = -1;
static int blInit(void) {
    if (blOK >= 0) return blOK; blOK = 0; if (!rtGLInit()) return 0;
    static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
    static const char *F0 = "#version 120\nuniform sampler2D uS; uniform vec2 uSrc, uDst; uniform vec2 uTh;\n"
        "vec3 pf(vec3 c) { float br = max(c.r, max(c.g, c.b)); if (!(c.r + c.g + c.b < 1e4)) return vec3(0.0); float sf = clamp(br - uTh.x + uTh.y, 0.0, 2.0 * uTh.y); sf = sf * sf / (4.0 * uTh.y + 1e-4); return c * (max(sf, br - uTh.x) / max(br, 1e-4)); }\n"
        "void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 0.5 / uSrc; gl_FragColor = vec4(0.25 * (pf(texture2D(uS, uv + vec2(-h.x, -h.y)).rgb) + pf(texture2D(uS, uv + vec2(h.x, -h.y)).rgb) + pf(texture2D(uS, uv + vec2(-h.x, h.y)).rgb) + pf(texture2D(uS, uv + h).rgb)), 1.0); }\n";
    static const char *FD = "#version 120\nuniform sampler2D uS; uniform vec2 uSrc, uDst;\n"
        "void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 1.0 / uSrc; vec3 c = texture2D(uS, uv).rgb * 4.0 + texture2D(uS, uv - h).rgb + texture2D(uS, uv + h).rgb + texture2D(uS, uv + vec2(h.x, -h.y)).rgb + texture2D(uS, uv - vec2(h.x, -h.y)).rgb; gl_FragColor = vec4(c / 8.0, 1.0); }\n";
    static const char *FU = "#version 120\nuniform sampler2D uS; uniform vec2 uSrc, uDst;\n"
        "void main() { vec2 uv = gl_FragCoord.xy / uDst, h = 0.5 / uSrc; vec3 c = texture2D(uS, uv + vec2(-2.0 * h.x, 0.0)).rgb + texture2D(uS, uv + vec2(2.0 * h.x, 0.0)).rgb + texture2D(uS, uv + vec2(0.0, 2.0 * h.y)).rgb + texture2D(uS, uv + vec2(0.0, -2.0 * h.y)).rgb\n"
        " + 2.0 * (texture2D(uS, uv + h).rgb + texture2D(uS, uv - h).rgb + texture2D(uS, uv + vec2(h.x, -h.y)).rgb + texture2D(uS, uv + vec2(-h.x, h.y)).rgb); gl_FragColor = vec4(c / 12.0, 1.0); }\n";
    static const char *FC = "#version 120\nuniform sampler2D uS; uniform vec2 uDst; uniform float uK;\n"
        "void main() { gl_FragColor = vec4(texture2D(uS, gl_FragCoord.xy / uDst).rgb * uK, 1.0); }\n";
    blP0 = rtProg(VSQ, F0, 1); blPD = rtProg(VSQ, FD, 1); blPU = rtProg(VSQ, FU, 1); blPC = rtProg(VSQ, FC, 1);
    if (!blP0 || !blPD || !blPU || !blPC) return 0;
    GX.GenFramebuffers(1, &blFbo); GX.GenTextures(8, blT); blOK = 1; return 1;
}
static float blK(void) { const char *e = getenv("JDH_BLK"); return e ? (float)atof(e) : 4.0f; } static float blTh(void) { const char *e = getenv("JDH_BLTH"); return e ? (float)atof(e) : 0.7f; }
static void blPass(GLuint prog, GLuint src, int sw, int sh, GLuint dst, int dw, int dh, float k) {
    if (dst) { GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, dst, 0); }
    G.Viewport(0, 0, dw, dh); G.UseProgram(prog); G.BindTexture(GL_TEXTURE_2D, src);
    G.Uniform1i(G.GetUniformLocation(prog, "uS"), 0); G.Uniform2f(G.GetUniformLocation(prog, "uSrc"), (float)sw, (float)sh); G.Uniform2f(G.GetUniformLocation(prog, "uDst"), (float)dw, (float)dh);
    G.Uniform2f(G.GetUniformLocation(prog, "uTh"), hdOn ? 1.0f : blTh(), 0.25f); G.Uniform1f(G.GetUniformLocation(prog, "uK"), k);
    G.DrawArrays(GL_TRIANGLES, 0, 3);
}
static float BL_MUL = 1;   /* 2D 는 밝은 면이 넓어 절반 (o2Bloom) */
static void blGL(int w, int h) {
    if (!OPX_BLOOM || MIRP || w < 16 || h < 16 || !blInit()) return;
    { static int off = -1; if (off < 0) off = getenv("JDH_NOBLOOM") != NULL; if (off) return; }
    static int fmH = 0; if (blW != w || blH != h || fmH != hdOn) { fmH = hdOn;   /* 판: 0 = 화면 그대로 · i = 1/2^i */
        int L = 0; while (L < 6 && (w >> (L + 1)) >= 8 && (h >> (L + 1)) >= 8) L++; blL = L; blW = w; blH = h;
        G.ActiveTexture(GL_TEXTURE0);
        for (int i = hdOn ? 1 : 0; i <= L; i++) { G.BindTexture(GL_TEXTURE_2D, blT[i]); G.TexImage2D(GL_TEXTURE_2D, 0, hdOn ? 0x881A /* RGBA16F */ : GL_RGBA8, i ? w >> i : w, i ? h >> i : h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }
    }
    if (blL < 2) return;
    GLint of; G.GetIntegerv(0x8CA6, &of); GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST);
    G.Disable(GL_DEPTH_TEST); G.Disable(GL_BLEND); G.Disable(GL_SCISSOR_TEST); G.DepthMask(GL_FALSE); G.ActiveTexture(GL_TEXTURE0);
    if (!hdOn) { G.BindTexture(GL_TEXTURE_2D, blT[0]); GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h); }   /* 16 비트 판은 그림이 이미 텍스쳐 — 베끼지 않고 바로 읽음 */
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb); G.EnableVertexAttribArray(1); G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    GX.BindFramebuffer(0x8D40, blFbo);
    blPass(blP0, hdOn ? hdT : blT[0], w, h, blT[1], w >> 1, h >> 1, 1);
    for (int i = 1; i < blL; i++) blPass(blPD, blT[i], w >> i, h >> i, blT[i + 1], w >> (i + 1), h >> (i + 1), 1);
    G.Enable(GL_BLEND); G.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    for (int i = blL - 1; i >= 1; i--) blPass(blPU, blT[i + 1], w >> (i + 1), h >> (i + 1), blT[i], w >> i, h >> i, 1);
    GX.BindFramebuffer(0x8D40, (GLuint)of);
    blPass(blPC, blT[1], w >> 1, h >> 1, 0, w, h, blK() * BL_MUL * (hdOn ? 0.3f : 1) / (float)blL);   /* 단계마다 더해졌으니 단계 수로 나눔 */
    G.DisableVertexAttribArray(1); G.BindTexture(GL_TEXTURE_2D, 0);
    G.Viewport(0, 0, w, h); G.Enable(GL_DEPTH_TEST); if (sc) G.Enable(GL_SCISSOR_TEST);
    G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}
/* opx.setAO — 화면 공간 둘레 가림: 깊이를 베껴 화소마다 둘레 12 곳 (반지름 0.6 m · 돌린 나선) 을 보고 가려진 만큼 어둡게 → 반 크기 판 → 화면에 곱해 섞음 (하늘 · 먼 곳은 그대로) */
static GLuint aoFbo, aoT[3], aoP, aoPC; static int aoW, aoH, aoOK = -1;
static int aoInit(void) {
    if (aoOK >= 0) return aoOK; aoOK = 0; if (!rtGLInit()) return 0;
    static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
    static const char *FA = "#version 120\nuniform sampler2D uD; uniform vec2 uVp, uAB, uDst; uniform float uF, uR, uK;\n"
        "float lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n"
        "vec3 vp(vec2 p) { p = floor(p) + 0.5; float z = lz(texture2D(uD, p / uVp).r); return vec3((p - uVp * 0.5) / uF * z, z); }\n"   /* 화소 한가운데 (깊이와 자리가 어긋나면 비스듬한 면에 줄무늬) */
        "void main() { vec2 px = floor(gl_FragCoord.xy / uDst * uVp) + 0.5; float d0 = texture2D(uD, px / uVp).r; if (d0 >= 0.99999) { gl_FragColor = vec4(1.0); return; }\n"
        " vec3 P = vp(px), a1 = vp(px + vec2(1.0, 0.0)) - P, a2 = P - vp(px - vec2(1.0, 0.0)), b1 = vp(px + vec2(0.0, 1.0)) - P, b2 = P - vp(px - vec2(0.0, 1.0));\n"
        " vec3 Px = abs(a1.z) < abs(a2.z) ? a1 : a2, Py = abs(b1.z) < abs(b2.z) ? b1 : b2; vec3 n = normalize(cross(Px, Py)); if (dot(n, P) > 0.0) n = -n;\n"   /* 깊이 차가 작은 쪽 이웃으로 법선 (가장자리 · 계단 줄무늬 없게) */
        " if (uK < 0.0) { gl_FragColor = vec4(fract(P.z / 4.0), fract(P.z), n.y * 0.5 + 0.5, 1.0); return; }\n"
        " float rp = uR * uF / P.z; float ez = clamp(log2(P.z + 1.0) / 14.0, 0.0, 0.999) * 255.0; vec3 E = vec3(floor(ez) / 255.0, fract(ez), 1.0); if (rp < 1.5) { gl_FragColor = vec4(1.0, E); return; } rp = min(rp, 120.0);\n"
        " vec2 g4 = mod(floor(gl_FragCoord.xy), 4.0); float an = 6.2831853 * fract((g4.x * 4.0 + g4.y) * 0.4375 + 0.03), rj = fract((g4.x * 4.0 + g4.y) * 0.8125 + 0.03), ao = 0.0;\n"
        " for (int i = 0; i < 12; i++) { float t = (float(i) + rj) / 12.0, a = an + float(i) * 2.3999632; vec2 o = vec2(cos(a), sin(a)) * rp * t; vec3 Q = vp(px + o), v = Q - P; float vv = dot(v, v);\n"
        "  ao += max(0.0, dot(v, n) - 0.004 * P.z) / (vv + 0.01) * (1.0 - smoothstep(uR * uR, 4.0 * uR * uR, vv)); }\n"
        " ao = clamp(1.0 - uK * uR * ao / 12.0, 0.0, 1.0); ao = 0.22 + 0.78 * ao * ao; ao = mix(ao, 1.0, smoothstep(60.0, 120.0, P.z)); gl_FragColor = vec4(ao, E); }\n";
    static const char *FC = "#version 120\nuniform sampler2D uS, uD; uniform vec2 uSrc, uDst, uAB;\n"   /* 4 × 4 칸 평균 (무늬 한 벌이 꼭 한 번씩 → 점무늬 없음) · 깊이가 다른 칸은 빼서 물체 가장자리로 번지지 않게 */
        "void main() { float d = texture2D(uD, gl_FragCoord.xy / uDst).r; if (d >= 0.99999) { gl_FragColor = vec4(1.0); return; } float z = uAB.y / ((2.0 * d - 1.0) - uAB.x), e0 = log2(z + 1.0) / 14.0 * 255.0, sw = 1e-4, sa = 1e-4;\n"
        "  vec2 b = floor(gl_FragCoord.xy / uDst * uSrc - 1.5); for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { vec3 t = texture2D(uS, (b + vec2(float(i), float(j)) + 0.5) / uSrc).rgb; float w = max(0.0, 1.0 - abs(t.g * 255.0 + t.b - e0) * 2.5); sw += w; sa += w * t.r; } gl_FragColor = vec4(vec3(sa / sw), 1.0); }\n";
    aoP = rtProg(VSQ, FA, 1); aoPC = rtProg(VSQ, FC, 1); if (!aoP || !aoPC) return 0;
    GX.GenFramebuffers(1, &aoFbo); GX.GenTextures(3, aoT); aoOK = 1; return 1;
}
/* 화면 깊이를 베낀 텍스쳐 — 구름 그림자 · 둘레 가림이 한 프레임에 한 번만 베껴 같이 씀 (둘 다 깊이를 바꾸지 않음) */
static GLuint dpT; static int dpW, dpH, dpOK;
static GLuint dpCopy(int w, int h) {
    G.ActiveTexture(GL_TEXTURE0); if (!dpT) GX.GenTextures(1, &dpT); G.BindTexture(GL_TEXTURE_2D, dpT);
    if (dpW != w || dpH != h) { dpW = w; dpH = h; dpOK = 0; G.TexImage2D(GL_TEXTURE_2D, 0, 0x81A6, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, 0x884C, GL_NONE);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }
    if (!dpOK) { GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h); dpOK = 1; }
    return dpT;
}
static void aoGL(int w, int h, double n, double f) {
    if (!OPX_AO || MIRP || w < 16 || h < 16 || !aoInit()) return;
    { static int off = -1; if (off < 0) off = getenv("JDH_NOAO") != NULL; if (off) return; }
    int hw = (w + 1) / 2, hh = (h + 1) / 2;
    if (aoW != w || aoH != h) { aoW = w; aoH = h; G.ActiveTexture(GL_TEXTURE0);
        G.BindTexture(GL_TEXTURE_2D, aoT[1]); G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, hw, hh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }
    GLint of; G.GetIntegerv(0x8CA6, &of); GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST);
    GLuint dT = dpCopy(w, h);
    G.Disable(GL_DEPTH_TEST); G.Disable(GL_BLEND); G.Disable(GL_SCISSOR_TEST); G.DepthMask(GL_FALSE);
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb); G.EnableVertexAttribArray(1); G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    GX.BindFramebuffer(0x8D40, aoFbo); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, aoT[1], 0); G.Viewport(0, 0, hw, hh);
    G.UseProgram(aoP); G.Uniform1i(G.GetUniformLocation(aoP, "uD"), 0); G.Uniform2f(G.GetUniformLocation(aoP, "uVp"), (float)w, (float)h); G.Uniform2f(G.GetUniformLocation(aoP, "uDst"), (float)hw, (float)hh);
    G.Uniform2f(G.GetUniformLocation(aoP, "uAB"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n))); G.Uniform1f(G.GetUniformLocation(aoP, "uF"), (float)C3f);
    { const char *e = getenv("JDH_AOR"), *k = getenv("JDH_AOK"); G.Uniform1f(G.GetUniformLocation(aoP, "uR"), e ? (float)atof(e) : 0.6f); G.Uniform1f(G.GetUniformLocation(aoP, "uK"), k ? (float)atof(k) : 1.3f); }
    G.DrawArrays(GL_TRIANGLES, 0, 3);
    GX.BindFramebuffer(0x8D40, (GLuint)of); G.Viewport(0, 0, w, h);
    G.Enable(GL_BLEND); if (getenv("JDH_AODBG")) G.BlendFuncSeparate(GL_ONE, GL_ZERO, GL_ZERO, GL_ONE); else G.BlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);   /* 곱하기 (JDH_AODBG = 가림만 보기) */
    G.UseProgram(aoPC); G.ActiveTexture(GL_TEXTURE1); G.BindTexture(GL_TEXTURE_2D, dT); G.ActiveTexture(GL_TEXTURE0); G.BindTexture(GL_TEXTURE_2D, aoT[1]); G.Uniform1i(G.GetUniformLocation(aoPC, "uD"), 1); G.Uniform2f(G.GetUniformLocation(aoPC, "uAB"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n))); G.Uniform1i(G.GetUniformLocation(aoPC, "uS"), 0); G.Uniform2f(G.GetUniformLocation(aoPC, "uSrc"), (float)hw, (float)hh); G.Uniform2f(G.GetUniformLocation(aoPC, "uDst"), (float)w, (float)h);
    G.DrawArrays(GL_TRIANGLES, 0, 3);
    G.DisableVertexAttribArray(1); G.BindTexture(GL_TEXTURE_2D, 0);
    G.Enable(GL_DEPTH_TEST); if (sc) G.Enable(GL_SCISSOR_TEST);
    G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}
/* 구름 그림자 (tra.setCloud) — 화면 깊이로 각 점의 자리를 되살려 해 쪽으로 구름 평면까지 올라가 구름 그림의 덮임을 읽고 곱해서 어둡게
 *   하늘에 그리는 구름과 같은 크기 · 흐름 · 해가 낮으면 옅어짐 · 멀면 (구름이 안 보이는 거리) 사라짐 · JDH_NOCLOUDSH=1 끔 · JDH_CLSK = 진하기 (기본 0.45) */
static GLuint clP, clGT; static int clOK = -1; static Img *clGI;
static void clGL(int w, int h, double n, double f) {
    float u[17]; if (w < 16 || h < 16 || !clParams(n, f, u)) return; Img *im = clImg;
    if (clOK < 0) { clOK = 0; if (!rtGLInit()) return;
        static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
        static const char *FS = "#version 120\nuniform sampler2D uD, uC; uniform vec2 uVp, uAB, uOf; uniform float uF, uH, uT, uK, uR, uDb;\n"
            "uniform vec3 uE, uR3, uU, uFw, uL;\n"
            "void main() { vec2 px = floor(gl_FragCoord.xy) + 0.5; float d0 = texture2D(uD, px / uVp).r; if (d0 >= 0.99999) { gl_FragColor = vec4(1.0); return; }\n"
            " float z = uAB.y / ((2.0 * d0 - 1.0) - uAB.x); vec2 q = (px - uVp * 0.5) / uF * z; vec3 W = uE + uR3 * q.x + uU * q.y + uFw * z;\n"
            " float up = uH - W.y; if (up <= 0.0) { gl_FragColor = vec4(1.0); return; }\n"
            " vec3 Q = W + uL * (up / uL.y); vec2 uv = Q.xz / uT + uOf; float a = texture2D(uC, uv).a;\n"
            " float dd = length(W.xz - uE.xz); a *= 1.0 - smoothstep(uR * 0.45, uR, dd);\n"
            " if (uDb > 0.5) { gl_FragColor = vec4(fract(uv), a, 1.0); return; } gl_FragColor = vec4(vec3(1.0 - uK * a), 1.0); }\n";
        clP = rtProg(VSQ, FS, 1); if (!clP) return; GX.GenTextures(1, &clGT); clOK = 1; }
    if (!clOK) return;
    G.ActiveTexture(GL_TEXTURE1); G.BindTexture(GL_TEXTURE_2D, clGT);
    if (clGI != im) { clGI = im; G.PixelStorei(0x0CF2, 0); G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, im->w, im->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, im->px);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        if (G.GenerateMipmap) { G.GenerateMipmap(GL_TEXTURE_2D); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); } else G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); }
    G.ActiveTexture(GL_TEXTURE0);
    GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST);
    dpCopy(w, h);
    G.Disable(GL_DEPTH_TEST); G.Disable(GL_SCISSOR_TEST); G.DepthMask(GL_FALSE);
    int dbg = getenv("JDH_CLDBG") != NULL; G.Enable(GL_BLEND); if (dbg) G.BlendFuncSeparate(GL_ONE, GL_ZERO, GL_ZERO, GL_ONE); else G.BlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);   /* JDH_CLDBG = 그림 자리 · 덮임만 */
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb); G.EnableVertexAttribArray(1); G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    GLuint p = clP; G.UseProgram(p);
    G.Uniform1i(G.GetUniformLocation(p, "uD"), 0); G.Uniform1i(G.GetUniformLocation(p, "uC"), 1);
    G.Uniform2f(G.GetUniformLocation(p, "uVp"), (float)w, (float)h); G.Uniform2f(G.GetUniformLocation(p, "uAB"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)));
    G.Uniform2f(G.GetUniformLocation(p, "uOf"), u[11], u[12]); G.Uniform1f(G.GetUniformLocation(p, "uF"), u[3]);
    G.Uniform1f(G.GetUniformLocation(p, "uH"), u[4]); G.Uniform1f(G.GetUniformLocation(p, "uT"), u[5]); G.Uniform1f(G.GetUniformLocation(p, "uK"), u[6]); G.Uniform1f(G.GetUniformLocation(p, "uR"), u[7]);
    G.Uniform3f(G.GetUniformLocation(p, "uE"), WOF(C3E[0], 0), (float)C3E[1], WOF(C3E[2], 2)); G.Uniform3f(G.GetUniformLocation(p, "uR3"), (float)C3R[0], (float)C3R[1], (float)C3R[2]);
    G.Uniform3f(G.GetUniformLocation(p, "uU"), (float)C3U[0], (float)C3U[1], (float)C3U[2]); G.Uniform3f(G.GetUniformLocation(p, "uFw"), (float)C3F[0], (float)C3F[1], (float)C3F[2]);
    G.Uniform3f(G.GetUniformLocation(p, "uL"), u[8], u[9], u[10]); G.Uniform1f(G.GetUniformLocation(p, "uDb"), dbg ? 1.0f : 0.0f);
    G.ActiveTexture(GL_TEXTURE1); G.BindTexture(GL_TEXTURE_2D, clGT); G.ActiveTexture(GL_TEXTURE0);
    G.DrawArrays(GL_TRIANGLES, 0, 3);
    G.DisableVertexAttribArray(1); G.ActiveTexture(GL_TEXTURE1); G.BindTexture(GL_TEXTURE_2D, 0); G.ActiveTexture(GL_TEXTURE0); G.BindTexture(GL_TEXTURE_2D, 0);
    G.Enable(GL_DEPTH_TEST); if (sc) G.Enable(GL_SCISSOR_TEST);
    G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}
/* 환경 반사 그림을 셰이더에 (칸 12 · 13) · 새로 만든 것은 이때 올림 */
static void envBind(GLuint p, int i) {
    EnvM *E = i >= 0 ? &ENVS[i] : NULL; if (!E || !E->ready) { G.Uniform1i(G.GetUniformLocation(p, "uEnv"), 0); return; }
    if (E->up) { E->up = 0; if (!E->tA) { GLuint t[2]; GX.GenTextures(2, t); E->tA = t[0]; E->tB = t[1]; } G.ActiveTexture(GL_TEXTURE0 + 12); G.PixelStorei(GL_UNPACK_ROW_LENGTH, 0); G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        for (int k = 0; k < 2; k++) { G.BindTexture(GL_TEXTURE_2D, k ? E->tB : E->tA); G.TexImage2D(GL_TEXTURE_2D, 0, 0x881A /* RGBA16F */, k ? 128 : E->aw, k ? 384 : E->ah, 0, GL_RGBA, GL_FLOAT, k ? E->B : E->A);
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, k ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR); if (!k) G.GenerateMipmap(GL_TEXTURE_2D); } }
    G.ActiveTexture(GL_TEXTURE0 + 12); G.BindTexture(GL_TEXTURE_2D, E->tA); G.ActiveTexture(GL_TEXTURE0 + 13); G.BindTexture(GL_TEXTURE_2D, E->tB); G.ActiveTexture(GL_TEXTURE0); G.Uniform1i(G.GetUniformLocation(p, "uEnv"), i ? 2 : 1);
    if (i) { G.Uniform3f(G.GetUniformLocation(p, "uEnC"), WOF(E->c[0], 0), (float)E->c[1], WOF(E->c[2], 2)); G.Uniform3f(G.GetUniformLocation(p, "uEnL"), WOF(E->lo[0], 0), (float)E->lo[1], WOF(E->lo[2], 2)); G.Uniform3f(G.GetUniformLocation(p, "uEnH"), WOF(E->hi[0], 0), (float)E->hi[1], WOF(E->hi[2], 2)); }
}
/* 해 그림자 지도 그리기 (값은 위 shCams · 비교는 셰이더의 shV · shK) · JDH_NOSHADOW=1 끔 */
static GLuint shFbo, shT[2]; static int shOK = -1, shTW, shTH;
static int shInit(void) { if (shOK >= 0) return shOK; shOK = 0; if (!rtGLInit()) return 0; GX.GenFramebuffers(1, &shFbo); GX.GenTextures(2, shT); return shOK = 1; }
/* 그림자 값 (SHU) 을 셰이더에 (지도 = 텍스쳐 칸 14) · 지도를 그리는 동안 · 없으면 0 */
static void shUni(GLuint p) {
    G.Uniform1i(G.GetUniformLocation(p, "uShM"), 14); G.Uniform1i(G.GetUniformLocation(p, "uShOn"), shOn); G.Uniform1i(G.GetUniformLocation(p, "uLsN"), lsOn ? LSn : 0); if (!shOn && !lsOn) return;
    const float *u = SHU; G.Uniform4f(G.GetUniformLocation(p, "uShA"), 1 / u[27], 1 / u[28], u[29], 0);
    #define U3(nm, o) G.Uniform3fv(G.GetUniformLocation(p, nm), 1, u + (o))
    if (shOn) { U3("uShE", 8); U3("uShR", 11); U3("uShU", 14); U3("uShF", 17); U3("uShC", 20); U3("uShL", 23); U3("uSnP", 32); U3("uSnE", 35); U3("uSnC", 38); U3("uSfP", 41); U3("uSfE", 44); U3("uSfC", 47);
        G.Uniform4f(G.GetUniformLocation(p, "uShP"), u[1], u[3], u[2], u[26]); G.Uniform4f(G.GetUniformLocation(p, "uShQ"), u[6], u[7], u[4], u[5]); }
    if (lsOn) { G.Uniform4fv(G.GetUniformLocation(p, "uLsP"), LSn, u + 50); G.Uniform4fv(G.GetUniformLocation(p, "uLsZ"), LSn, u + 66); G.Uniform3fv(G.GetUniformLocation(p, "uLsR"), LSn, u + 82); G.Uniform3fv(G.GetUniformLocation(p, "uLsU"), LSn, u + 94); }
    #undef U3
    G.ActiveTexture(GL_TEXTURE0 + 14); G.BindTexture(GL_TEXTURE_2D, shT[0]); G.ActiveTexture(GL_TEXTURE0);
}
static void shTexDepth(GLuint t, int w, int h) {
    G.BindTexture(GL_TEXTURE_2D, t); G.TexImage2D(GL_TEXTURE_2D, 0, 0x81A6, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, 0x884C, GL_NONE);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
/* 흘려 그리는 삼각형 (붙박이로 못 올린 물체 · 부드러운 몸 · 액체 등) 을 그림자 지도에 — 불투명만 (유리 · 섞기 · 잘라내는 잎 · 반투명 빼고) · JDH_NOSHSTREAM=1 끔
   화면 자리 (x, y, cz) 를 본 카메라로 세계 자리로 되돌려 빛 카메라로 그림 */
static void shDropOnly(void) {   /* 본 그림에 남길 것만 */ int k = 0; for (int i = 0; i < nRIT; i++) if (!RIT[i].sho) { if (k != i) RIT[k] = RIT[i]; k++; } nRIT = k; }
static GLuint shSP, shSB; static GLint shSpE, shSpR, shSpU, shSpF, shSpP; static float *shSV; static int shSVc, shSN;
static void shStreamGet(double W, double H) {   /* 이번 프레임의 흘려 그리는 불투명 삼각형 → 세계 자리 (본 카메라로 되돌림) */
    shSN = 0; static int off = -1; if (off < 0) off = getenv("JDH_NOSHSTREAM") != NULL; if (off || nT3B <= 0) return; int n = 0;
    for (int i = 0; i < nT3B; i++) { const Tri3 *T = &T3B[T3O[i]];
        if (T->rt || T->fr == 2 || T->bl || T->df || T->v[0].color.a < 250 || T->v[1].color.a < 250 || T->v[2].color.a < 250) continue;
        if (shSVc < (n + 1) * 9) { shSVc = (n + 1) * 9 + 9 * 4096; shSV = jb_realloc(shSV, sizeof(float) * shSVc); }
        float *o = shSV + n * 9; n++;
        for (int k = 0; k < 3; k++) { double cz = T->cz[k], cx = (T->v[k].position.x - W / 2) * cz / C3f, cy = (H / 2 - T->v[k].position.y) * cz / C3f;
            for (int q = 0; q < 3; q++) o[k * 3 + q] = (float)(C3E[q] + cx * C3R[q] + cy * C3U[q] + cz * C3F[q]); } }
    shSN = n;
}
static int shStreamNear(const double *p, double r) { for (int i = 0; i < shSN; i++) { const float *o = shSV + i * 9; double d[3] = {o[0] - p[0], o[1] - p[1], o[2] - p[2]}; if (dot3(d, d) < r * r) return 1; } return 0; }
static void shStream(const ShVw *C, int up) {
    int n = shSN; if (!n) return;
    if (!shSP) { static int bad; if (bad) return;
        static const char *VS = "#version 120\nattribute vec3 aP; uniform vec3 uE, uR, uU, uF; uniform vec4 uPj; void main() { vec3 d = aP - uE; float z = dot(d, uF); gl_Position = vec4(dot(d, uR) * uPj.x, dot(d, uU) * uPj.y, z * uPj.z + uPj.w, z); }\n";
        static const char *FS = "#version 120\nvoid main() { gl_FragColor = vec4(1.0); }\n";
        shSP = rtProg(VS, FS, 0); if (!shSP) { bad = 1; return; }
        shSpE = G.GetUniformLocation(shSP, "uE"); shSpR = G.GetUniformLocation(shSP, "uR"); shSpU = G.GetUniformLocation(shSP, "uU"); shSpF = G.GetUniformLocation(shSP, "uF"); shSpP = G.GetUniformLocation(shSP, "uPj");
        G.GenBuffers(1, &shSB); }
    GLint prog, ab; G.GetIntegerv(GL_CURRENT_PROGRAM, &prog); G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &ab); GLboolean cf = G.IsEnabled(GL_CULL_FACE);
    G.UseProgram(shSP);
    #define U3(u, a) G.Uniform3f(u, (float)(a)[0], (float)(a)[1], (float)(a)[2])
    U3(shSpE, C->E); U3(shSpR, C->R); U3(shSpU, C->U); U3(shSpF, C->F);
    #undef U3
    G.Uniform4f(shSpP, 2 * C->fl / C->S, 2 * C->fl / C->S, (C->f + C->n) / (C->f - C->n), -2 * C->f * C->n / (C->f - C->n));
    if (cf) G.Disable(GL_CULL_FACE); G.Enable(GL_DEPTH_TEST); G.DepthFunc(GL_LEQUAL); G.DepthMask(GL_TRUE);
    G.BindBuffer(GL_ARRAY_BUFFER, shSB); if (up) G.BufferData(GL_ARRAY_BUFFER, sizeof(float) * 9 * n, shSV, GL_STREAM_DRAW);
    G.EnableVertexAttribArray(1); G.VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 12, (void *)0);
    G.DrawArrays(GL_TRIANGLES, 0, n * 3);
    G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)ab); G.UseProgram((GLuint)prog); if (cf) G.Enable(GL_CULL_FACE);
}
/* 목록에서 꽉 찬 것만 (앞쪽에) · 나머지 (잎 · 풀 · 디더) 는 뒤쪽에 — 깊이 판 두 개로 나눠 그림 */
static RItem *shSI; static int shSIc;
static int ritSolid(const RItem *r) { return r->col[3] >= 0.999f && r->df == 0 && (r->md == 0 || (r->md == 1 && !r->cut)); }
static void depDraw(int n, int cutToo, int S, int H, double a, double b) {   /* shSI[0 … n) 을 깊이만 */
    RItem *full = RIT; int all = nRIT; static RItem *T; static int tc; if (tc < n) { tc = n + 256; T = jb_realloc(T, sizeof(RItem) * tc); }
    int k = 0, m = 0; for (int i = 0; i < n; i++) if (ritSolid(&shSI[i])) { if (k != i) shSI[k] = shSI[i]; k++; } else if (shSI[i].col[3] >= 0.999f) T[m++] = shSI[i];
    SH_PASS = 1; RIT = shSI; nRIT = k; DEPTHP = 1; glDrawRet(S, H, a, b);
    if (cutToo && m) { RIT = T; nRIT = m; DEPTHP = 2; DEPKEEP = 1; glDrawRet(S, H, a, b); DEPKEEP = 0; }
    SH_PASS = 0; DEPTHP = 0; RIT = full; nRIT = all;
}
/* 붙박이 목록을 빛 카메라로 한 번씩 더 그림 (glDrawRet 은 목록을 비우므로 개수를 되돌림) — 무엇을 어느 칸에 = shPlan */
static void shMap(int w, int h, double zmin, double zmax) {
    shOn = lsOn = 0; if ((!OPX_SHADOW && !LSn) || MIRP || !nRIT || !shInit()) { shDropOnly(); return; }
    static GLint mx; if (!mx) G.GetIntegerv(0x0D33 /* GL_MAX_TEXTURE_SIZE */, &mx); shStreamGet(w, h);
    if (!shPlan(zmin, zmax, mx)) { shDropOnly(); return; }
    if (shTW != shW || shTH != shH) { shTW = shW; shTH = shH; G.ActiveTexture(GL_TEXTURE0); shTexDepth(shT[0], shW, shH);
        G.BindTexture(GL_TEXTURE_2D, shT[1]); G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, shW, shH, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); G.BindTexture(GL_TEXTURE_2D, 0); }
    double sE[3], sR[3], sU[3], sF[3], sf = C3f, sW = C3W, sH = C3H; memcpy(sE, C3E, 24); memcpy(sR, C3R, 24); memcpy(sU, C3U, 24); memcpy(sF, C3F, 24);
    GLint of, sb[4]; G.GetIntegerv(0x8CA6, &of); GLboolean sc = G.IsEnabled(GL_SCISSOR_TEST); G.GetIntegerv(GL_SCISSOR_BOX, sb);
    GX.BindFramebuffer(0x8D40, shFbo); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, shT[1], 0); GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, shT[0], 0);
    if (GX.CheckFramebufferStatus(0x8D40) == 0x8CD5) {
        GX.ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE); G.Enable(GL_SCISSOR_TEST);
        int all = nRIT; RItem *full = RIT; if (shSIc < all) { shSIc = all + 256; shSI = jb_realloc(shSI, sizeof(RItem) * shSIc); } int dep = rtDepOK();
        for (int k = 0; k < nSHV; k++) { const ShVw *V = &SHV[k]; memcpy(C3E, V->E, 24); memcpy(C3R, V->R, 24); memcpy(C3U, V->U, 24); memcpy(C3F, V->F, 24); C3f = V->fl; C3W = C3H = V->S;
            G.Viewport(V->x, V->y, V->S, V->S); GX.Scissor(V->x, V->y, V->S, V->S);
            int n = 0; for (int i = 0; i < V->ni; i++) shSI[n++] = full[SHI[V->i0 + i]];
            if (dep) depDraw(n, 1, V->S, V->S, V->n, V->f); else { RIT = shSI; nRIT = n; SH_PASS = 1; glDrawRet(V->S, V->S, V->n, V->f); SH_PASS = 0; RIT = full; nRIT = all; }
            shStream(V, k == 0); }   /* 매번 흘려 그리는 불투명 삼각형도 그림자를 드리움 */
        GX.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); shOn = SHU[0] > 0; lsOn = LSn > 0;
    }
    shDropOnly();   /* 그림자만 드리우는 (화면 밖) 항목은 본 그림에서 뺌 */
    GX.BindFramebuffer(0x8D40, (GLuint)of); G.Viewport(0, 0, w, h); GX.Scissor(sb[0], sb[1], sb[2], sb[3]); if (!sc) G.Disable(GL_SCISSOR_TEST);
    memcpy(C3E, sE, 24); memcpy(C3R, sR, 24); memcpy(C3U, sU, 24); memcpy(C3F, sF, 24); C3f = sf; C3W = sW; C3H = sH;
}
#ifndef JB_WASM
/* 깊이 먼저 깔기: 현실적인 재질 (화소 값이 비쌈) 이 있는 장면은 꽉 찬 것의 깊이를 먼저 그려 가려질 화소의 재질 계산을 없앰 · JDH_NOPREPASS=1 끔 */
static int prePass(int w, int h, double n, double f) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOPREPASS") != NULL; if (off || MIRP || nRIT < 2) return 0;
    int pb = 0; for (int i = 0; i < nRIT && !pb; i++) pb = RIT[i].pb[0] > 0; if (!pb || !rtGLInit() || !rtDepOK()) return 0;
    if (shSIc < nRIT) { shSIc = nRIT + 256; shSI = jb_realloc(shSI, sizeof(RItem) * shSIc); } int k = 0; for (int i = 0; i < nRIT; i++) if (ritSolid(&RIT[i])) shSI[k++] = RIT[i];
    GX.ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE); PREP = 1; depDraw(k, 0, w, h, n, f); PREP = 0; G.Disable(GL_POLYGON_OFFSET_FILL); GX.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); return 1;
}
/* 색 보정 (dis. · oje. setBright · setContrast · setSaturation · setWarmth · setGamma · setTint · setVignette) — 화면을 베껴 한 번에 고쳐 그림 */
static GLuint cgP, cgT; static int cgW, cgH, cgOK = -1;
static int cgGL(const ColGrade *C, GLuint fx, float t) {   /* fx = 색 보정 대신 쓸 프로그램 (oje.setShader) · t = 흐른 초 */
    if (cgOK == 0) return 0;
    if (cgOK < 0) { cgOK = 0; if (!rtGLInit()) return 0;
        static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
        static const char *F = "#version 120\nuniform sampler2D uS; uniform vec4 uVp, uA, uB; uniform vec3 uT;\n"
            "void main() { vec2 uv = (gl_FragCoord.xy - uVp.xy) / uVp.zw; vec3 c = texture2D(uS, uv).rgb * uA.x; c = (c - 0.5) * uA.y + 0.5;\n"
            "  float l = dot(c, vec3(0.299, 0.587, 0.114)); c = mix(vec3(l), c, uA.z); c *= vec3(1.0 + 0.2 * uA.w, 1.0 + 0.03 * uA.w, 1.0 - 0.2 * uA.w);\n"
            "  c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / uB.x)); c = mix(c, c * uT, uB.y); float d = length(uv - 0.5) * 1.41421; c *= 1.0 - uB.z * smoothstep(uB.w, uB.w + 0.6, d);\n"
            "  gl_FragColor = vec4(clamp(c, 0.0, 1.0), 1.0); }\n";
        cgP = rtProg(VSQ, F, 1); if (!cgP) return 0; GX.GenTextures(1, &cgT); cgOK = 1; }
    SDL_RenderFlush(ren);
    GLint vp[4], prog, ab, tb, at; G.GetIntegerv(GL_VIEWPORT, vp); if (vp[2] < 1 || vp[3] < 1) return 0;
    G.GetIntegerv(GL_CURRENT_PROGRAM, &prog); G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &ab); G.GetIntegerv(GL_ACTIVE_TEXTURE, &at);
    GLboolean bl = G.IsEnabled(GL_BLEND), dt = G.IsEnabled(GL_DEPTH_TEST), sc = G.IsEnabled(GL_SCISSOR_TEST);
    G.ActiveTexture(GL_TEXTURE0); G.GetIntegerv(GL_TEXTURE_BINDING_2D, &tb);
    G.BindTexture(GL_TEXTURE_2D, cgT);
    if (cgW != vp[2] || cgH != vp[3]) { G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vp[2], vp[3], 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); cgW = vp[2]; cgH = vp[3]; }
    GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vp[0], vp[1], vp[2], vp[3]);
    G.Disable(GL_BLEND); G.Disable(GL_DEPTH_TEST); G.Disable(GL_SCISSOR_TEST);
    GLuint P = fx ? fx : cgP; G.UseProgram(P); G.Uniform1i(G.GetUniformLocation(P, "uS"), 0); G.Uniform4f(G.GetUniformLocation(P, "uVp"), (float)vp[0], (float)vp[1], (float)vp[2], (float)vp[3]);
    if (fx) { G.Uniform1f(G.GetUniformLocation(P, "time"), t); G.Uniform2f(G.GetUniformLocation(P, "size"), (float)vp[2], (float)vp[3]); }
    else { G.Uniform4f(G.GetUniformLocation(cgP, "uA"), C->b, C->c, C->s, C->w); G.Uniform4f(G.GetUniformLocation(cgP, "uB"), C->g, C->tk, C->vk, C->vr); G.Uniform3f(G.GetUniformLocation(cgP, "uT"), C->t[0], C->t[1], C->t[2]); }
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb); G.EnableVertexAttribArray(1); G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    G.DrawArrays(GL_TRIANGLES, 0, 3); G.DisableVertexAttribArray(1);
    G.BindTexture(GL_TEXTURE_2D, (GLuint)tb); G.ActiveTexture((GLenum)at); G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)ab); G.UseProgram((GLuint)prog);
    if (bl) G.Enable(GL_BLEND); if (dt) G.Enable(GL_DEPTH_TEST); if (sc) G.Enable(GL_SCISSOR_TEST);
    return 1;
}
#endif
/* 섞기 방식: 1 더하기 · 2 곱하기 · 3 스크린 · 5 빼기 = 고정 섞기 (셰이더가 알파를 미리 곱함) · 4 오버레이 · 6 색만 · 7 밝기만 = 그리기 전 화면을 복사해 셰이더에서 섞음 */
static int bmSet(int m) {
    if (m <= 0 || m > 7) { G.Uniform1i(glUbm, 0); return 0; }
    if (m == 5 && !glBlendEq) m = 1;
    if ((m == 4 || m >= 6) && !rtGLInit()) m = 0;
    G.Uniform1i(glUbm, m); if (!m) return 0;
    if (m == 1) G.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    else if (m == 2) G.BlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
    else if (m == 3) G.BlendFuncSeparate(GL_ONE_MINUS_DST_COLOR, GL_ONE, GL_ZERO, GL_ONE);
    else if (m == 5) { glBlendEq(0x800B); G.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE); }   /* GL_FUNC_REVERSE_SUBTRACT = 화면 − 색 */
    else {
        GLint vp[4]; G.GetIntegerv(GL_VIEWPORT, vp); int w = vp[2], h = vp[3]; if (w < 1 || h < 1) { G.Uniform1i(glUbm, 0); return 0; }
        if (!bmT) GX.GenTextures(1, &bmT);
        G.ActiveTexture(GL_TEXTURE0 + 15); G.BindTexture(GL_TEXTURE_2D, bmT);
        if (bmW != w || bmH != h) { G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); bmW = w; bmH = h; }
        GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vp[0], vp[1], w, h); G.ActiveTexture(GL_TEXTURE0);
        G.Uniform1i(glUbd, 15); G.Uniform2f(glUbv, (float)w, (float)h);
    }
    return m;
}
static void bmReset(void) { if (glBlendEq) glBlendEq(0x8006); G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); }
#include "r03p_post.c"   /* 화면 후처리 (빛줄기 · 시간 누적 · 초점 · 움직임 · FXAA) */
static void glDraw3(void) {
    impFlushGpu();
    static GLV *VB; static int cap; int n3 = nT3B * 3;
    { static int sk = -1; if (sk < 0) { const char *e = getenv("JDH_GLSKIP"); sk = e ? atoi(e) : 0; } if (sk & 16) nT3B = n3 = 0; }   /* 측정용: 16 흘려 보내는 삼각형 */
    if (cap < n3) { cap = n3 + 3072; VB = jb_realloc(VB, sizeof(GLV) * cap); }
    float zmax = 1, zmin = 1e30f;
    for (int i = 0; i < nT3B; i++) { const Tri3 *T = &T3B[T3O[i]]; GLV *o = &VB[i * 3]; for (int k = 0; k < 3; k++) { o[k].x = T->v[k].position.x; o[k].y = T->v[k].position.y; o[k].z = T->cz[k]; memcpy(o[k].c, &T->v[k].color, 4); o[k].u = T->v[k].tex_coord.x; o[k].v = T->v[k].tex_coord.y; memcpy(o[k].f, T->fg[k], 4); if (nWAT) { double cx = (o[k].x - C3W / 2) * T->cz[k] / C3f, cy = (C3H / 2 - o[k].y) * T->cz[k] / C3f, cz = T->cz[k]; o[k].wx = (float)(C3E[0] - WO[0] + cx * C3R[0] + cy * C3U[0] + cz * C3F[0]); o[k].wy = (float)(C3E[1] + cx * C3R[1] + cy * C3U[1] + cz * C3F[1]); o[k].wz = (float)(C3E[2] - WO[2] + cx * C3R[2] + cy * C3U[2] + cz * C3F[2]); } if (T->cz[k] > zmax) zmax = T->cz[k]; if (T->cz[k] < zmin) zmin = T->cz[k]; } }
    SDL_RenderFlush(ren);
    GLint prog, abuf, vp[4], atex, tex2, bs[4]; GLboolean blend = G.IsEnabled(GL_BLEND), dt = G.IsEnabled(GL_DEPTH_TEST), va = G.IsEnabled(GL_VERTEX_ARRAY), ca = G.IsEnabled(GL_COLOR_ARRAY), ta = G.IsEnabled(GL_TEXTURE_COORD_ARRAY), dm;
    G.GetIntegerv(GL_CURRENT_PROGRAM, &prog); G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &abuf); G.GetIntegerv(GL_VIEWPORT, vp); G.GetIntegerv(GL_ACTIVE_TEXTURE, &atex); G.ActiveTexture(GL_TEXTURE0); G.GetIntegerv(GL_TEXTURE_BINDING_2D, &tex2);
    G.GetIntegerv(GL_BLEND_SRC_RGB, &bs[0]); G.GetIntegerv(GL_BLEND_DST_RGB, &bs[1]); G.GetIntegerv(GL_BLEND_SRC_ALPHA, &bs[2]); G.GetIntegerv(GL_BLEND_DST_ALPHA, &bs[3]);
    { GLint m; G.GetIntegerv(GL_DEPTH_WRITEMASK, &m); dm = m ? GL_TRUE : GL_FALSE; }
    if (va) G.DisableClientState(GL_VERTEX_ARRAY); if (ca) G.DisableClientState(GL_COLOR_ARRAY); if (ta) G.DisableClientState(GL_TEXTURE_COORD_ARRAY);
    int w = (int)C3W, h = (int)C3H; G.Viewport(0, 0, w, h);
    if (nRIT && RZMAX > zmax) zmax = (float)RZMAX;
    double n = glNear(zmin), f = zmax * 1.05 + 1;
    int ret = nRIT > 0; shOn = lsOn = 0;
    /* 거울 그림: 거울이 차지하는 화면 칸만 칠함 (나머지 화소는 본 그림에서 쓰지 않음) · JDH_NOMIRSCISSOR=1 = 전체 */
    GLboolean scW = G.IsEnabled(GL_SCISSOR_TEST); int scOn = 0; GLint scB[4];
    { static int off = -1; if (off < 0) off = getenv("JDH_NOMIRSCISSOR") != NULL;
      if (MIRP && MBBon && GX.Scissor && !off) { int X0 = (int)floor(MBB[0]) - 2, X1 = (int)ceil(MBB[2]) + 2, Y0 = h - ((int)ceil(MBB[3]) + 2), Y1 = h - ((int)floor(MBB[1]) - 2);
          if (X0 < 0) X0 = 0; if (Y0 < 0) Y0 = 0; if (X1 > w) X1 = w; if (Y1 > h) Y1 = h;
          if (X1 > X0 && Y1 > Y0) { G.GetIntegerv(GL_SCISSOR_BOX, scB); G.Enable(GL_SCISSOR_TEST); GX.Scissor(X0, Y0, X1 - X0, Y1 - Y0); scOn = 1; } } }
    G.Enable(GL_BLEND); G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); G.Enable(GL_DEPTH_TEST); G.DepthFunc(GL_LEQUAL);
    pxJit(w, h); GLuint hdOf = 0; hdOn = hdBegin(w, h, &hdOf);
    if (ret) { palUp(); ritSort(); shMap(w, h, nRIT ? fmin(zmin, RZMIN) : zmin, zmax); int pre = prePass(w, h, n, f); DEPKEEP = pre; glDrawRet(w, h, n, f); DEPKEEP = 0; } nPAL = 0;
    rtLayers(); int rtg = rtGLFront(w, h, n, f);   /* 사실적 투명 앞면 판 (없으면 0) · 겹친 유리는 앞 층 판 */
    G.UseProgram(glProg); pxJU(glProg, 1); G.Uniform2f(glUvp, (float)w, (float)h); G.Uniform4f(glUpj, (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1);
    { int nw = nWAT > 4 ? 4 : nWAT; G.Uniform1i(glUwn, nw); G.Uniform1i(glUwu, WUND < 4 ? WUND : -1); G.Uniform3f(glUeye, WOF(C3E[0], 0), (float)C3E[1], WOF(C3E[2], 2));   /* 물 흐림은 셰이더가 픽셀마다 */
      float wb[16], wl[16], wc[12], wq_[4]; wqVals(wq_); for (int k = 0; k < nw; k++) { for (int q = 0; q < 4; q++) wb[k * 4 + q] = (float)(WAT[k][q] - WO[q < 2 ? 0 : 2]); wl[k * 4] = (float)WAT[k][4]; wl[k * 4 + 1] = (float)WAT[k][5]; wl[k * 4 + 2] = (float)WQ_ON(k); wl[k * 4 + 3] = (float)WQK[k][4]; for (int q = 0; q < 3; q++) wc[k * 3 + q] = (float)(WAT[k][6 + q] / 255); }
      if (nw) { wqUni(glProg); G.Uniform4fv(glUwb, nw, wb); G.Uniform4fv(glUwl, nw, wl); G.Uniform3fv(glUwc, nw, wc); } }
    G.Enable(GL_BLEND); G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    G.Enable(GL_DEPTH_TEST); G.DepthFunc(GL_LEQUAL);
    G.BindBuffer(GL_ARRAY_BUFFER, glVbo); if (n3) { G.BufferData(GL_ARRAY_BUFFER, sizeof(GLV) * n3, VB, GL_STREAM_DRAW); FLC[5] += (long)sizeof(GLV) * n3; }
    G.EnableVertexAttribArray(GLA_P); G.EnableVertexAttribArray(GLA_C); G.EnableVertexAttribArray(GLA_T); G.EnableVertexAttribArray(GLA_F); G.EnableVertexAttribArray(GLA_W); G.VertexAttribPointer(GLA_W, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, wx));
    G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, f));
    G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)0); G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, c)); G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, u));
    G.Uniform2f(glUrtv, (float)w, (float)h); G.Uniform1i(glUrtm, 0);
    shUni(glProg); if (shOn) { G.Uniform3f(G.GetUniformLocation(glProg, "uCe"), WOF(C3E[0], 0), (float)C3E[1], WOF(C3E[2], 2)); G.Uniform3f(G.GetUniformLocation(glProg, "uCr"), (float)C3R[0], (float)C3R[1], (float)C3R[2]); G.Uniform3f(G.GetUniformLocation(glProg, "uCu"), (float)C3U[0], (float)C3U[1], (float)C3U[2]);
        G.Uniform3f(G.GetUniformLocation(glProg, "uCf"), (float)C3F[0], (float)C3F[1], (float)C3F[2]); G.Uniform3f(G.GetUniformLocation(glProg, "uCv"), (float)w, (float)h, (float)C3f); }
    int lay = ret ? 0 : 0x7fffffff;   /* 붙박이 지형을 그렸으면 깊이는 이미 지움 (같은 층 0) */
    for (int pass = 0; pass < (rtg ? 2 : 1); pass++) {   /* 투명체가 있으면: 0 = 불투명 + 투명체 앞면 뒤의 반투명 → 합성 → 1 = 앞면 앞의 반투명 */
    if (pass) { if (RT_LAYERS) { RT_LAYER = 1; if (rtGLFront(w, h, n, f)) rtGLComp(w, h, n, f); RT_LAYER = 0; rtGLFront(w, h, n, f); }   /* 뒤 층 유리를 먼저 장면에 합성 → 앞 층 판을 다시 만듦 */
        rtGLComp(w, h, n, f); G.UseProgram(glProg); G.BindBuffer(GL_ARRAY_BUFFER, glVbo);
    G.EnableVertexAttribArray(GLA_P); G.EnableVertexAttribArray(GLA_C); G.EnableVertexAttribArray(GLA_T); G.EnableVertexAttribArray(GLA_F); G.EnableVertexAttribArray(GLA_W); G.VertexAttribPointer(GLA_W, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, wx));
    G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, f));
    G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)0); G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, c)); G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, u));
    }
    for (int i = 0; i < nT3B; ) {   /* 같은 텍스쳐 · 같은 층 · 같은 깊이 쓰기가 이어지는 동안 한 번에 */
        const Tri3 *T0 = &T3B[T3O[i]]; SDL_Texture *t = T0->t; int L = T0->lay;
        int op = T0->v[0].color.a == 255 && T0->v[1].color.a == 255 && T0->v[2].color.a == 255 && L != 0x30000000 && !T0->bl, cut = op && T0->t && T0->fr == 2;
        int j = i + 1;
        if (T0->rt && T0->sg >= 0) { while (j < nT3B && T3B[T3O[j]].rt && T3B[T3O[j]].sg >= 0) j++; i = j; continue; }   /* 투명체는 따로 (rtGLFront · rtGLComp) · 금속 (sg < 0) 은 여기서도 그림 (텍스쳐 · 빛 = 합성의 바탕색) */
        if (pass && op) { i = j; continue; }
        while (j < nT3B) { const Tri3 *T = &T3B[T3O[j]]; if (T->rt && T->sg >= 0) break; if (T->bl != T0->bl) break; int o2 = T->v[0].color.a == 255 && T->v[1].color.a == 255 && T->v[2].color.a == 255 && T->lay != 0x30000000 && !T->bl; if (T->t != t || T->lay != L || o2 != op || (o2 && T->fr == 2) != cut || T->gd != T0->gd || T->df != T0->df) break; j++; }
        if (L != lay && !pass) { G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_DEPTH_BUFFER_BIT); lay = L; }
        G.DepthMask(op ? GL_TRUE : GL_FALSE);
        if (T0->gd) { G.Enable(GL_POLYGON_OFFSET_FILL); G.PolygonOffset(1, 4); } else G.Disable(GL_POLYGON_OFFSET_FILL);
        float tw = 1, th = 1;
        if (t) { SDL_SetTextureColorMod(t, 255, 255, 255); SDL_SetTextureAlphaMod(t, 255); if (SDL_GL_BindTexture(t, &tw, &th)) t = NULL; else G.UseProgram(glProg); }
        if (t) {   /* 밉맵: 화면에서 보이는 크기대로 줄인 단계를 GPU 가 골라 씀 (풀 · 잎도) · 텍스쳐를 처음 쓰거나 다시 구웠을 때 한 번 만듦 */
            if (SDL_GetTextureUserData(t) != (void *)1) { G.GenerateMipmap(GL_TEXTURE_2D); if (nUMP) umipApply(t); SDL_SetTextureUserData(t, (void *)1); { int qw = 0, qh = 0; SDL_QueryTexture(t, NULL, NULL, &qw, &qh); FLC[1]++; FLC[2] += (long)qw * qh * 4; } }
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); if (glAniso > 0) G.TexParameterf(GL_TEXTURE_2D, 0x84FE, glAniso);
            int qw = 1, qh = 1; SDL_QueryTexture(t, NULL, NULL, &qw, &qh); G.Uniform2f(glUtz, (float)qw / (tw > 0 ? tw : 1), (float)qh / (th > 0 ? th : 1));
        }
        G.Uniform1i(glUrtm, rtg && !op ? (pass ? 2 : 1) : 0);
        G.Uniform1i(glUtex, t ? (cut ? 2 : 1) : 0); G.Uniform2f(glUts, tw, th); G.Uniform1f(glUdf, T0->df / 16.0f);
        int bm = bmSet(T0->bl);   /* 섞기 방식 (setBlendMode · setObjBlend · 불꽃 = 더하기) */
        G.DrawArrays(GL_TRIANGLES, i * 3, (j - i) * 3); R3_BAT++;
        if (bm) bmReset();
        if (t) SDL_GL_UnbindTexture(t);
        i = j;
    }
    }
    G.Disable(GL_POLYGON_OFFSET_FILL);
    G.DisableVertexAttribArray(GLA_P); G.DisableVertexAttribArray(GLA_C); G.DisableVertexAttribArray(GLA_T); G.DisableVertexAttribArray(GLA_F); G.DisableVertexAttribArray(GLA_W);
    dpOK = 0; clGL(w, h, n, f); aoGL(w, h, n, f); pxGL(w, h, n, f); blGL(w, h); if (hdOn) { hdEnd(w, h, hdOf); hdOn = 0; } pxFxaa(w, h);
    G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)abuf); G.UseProgram((GLuint)prog);
    G.DepthMask(dm); if (!dt) G.Disable(GL_DEPTH_TEST);
    G.BlendFuncSeparate((GLenum)bs[0], (GLenum)bs[1], (GLenum)bs[2], (GLenum)bs[3]); if (!blend) G.Disable(GL_BLEND);
    if (va) G.EnableClientState(GL_VERTEX_ARRAY); if (ca) G.EnableClientState(GL_COLOR_ARRAY); if (ta) G.EnableClientState(GL_TEXTURE_COORD_ARRAY);
    G.ActiveTexture(GL_TEXTURE0); G.BindTexture(GL_TEXTURE_2D, (GLuint)tex2);
    G.Viewport(vp[0], vp[1], vp[2], vp[3]); G.ActiveTexture((GLenum)atex);
    if (scOn) { if (scW) GX.Scissor(scB[0], scB[1], scB[2], scB[3]); else G.Disable(GL_SCISSOR_TEST); }
}
#else
/* wasm: 같은 삼각형 · 묶음을 JS (jbw.mjs gl3) 에 한 번에 넘김 — WebGL2 · 같은 셰이더 (GLSL 300 es) */
__attribute__((import_module("jbwg"), import_name("gl3ok"))) int jbwg_gl3ok(void);
__attribute__((import_module("jbwg"), import_name("gl3"))) void jbwg_gl3(const void *vb, int nv, const int *bat, int nb, const float *u);
int jbw_tex_id(SDL_Texture *t);
typedef struct { float x, y, z; Uint8 c[4]; float u, v; Uint8 f[4]; float wx, wy, wz; } GLV;
__attribute__((import_module("jbwg"), import_name("rbuf"))) int jbwg_rbuf(int old, const void *v, int n);
__attribute__((import_module("jbwg"), import_name("rdel"))) void jbwg_rdel(int id);
__attribute__((import_module("jbwg"), import_name("hdr"))) int jbwg_hdr(int on, int tone, float expo);   /* opx.setHDR: 1 = 16 비트 판 시작 · 0 = 톤매핑해 화면에 */
__attribute__((import_module("jbwg"), import_name("envt"))) void jbwg_envt(int i, const float *A, int aw, int ah, const float *B);
__attribute__((import_module("jbwg"), import_name("envz"))) void jbwg_envz(int i, const float *z);
static void envWasm(void) { for (int i = 0; i < EN_MAX; i++) { EnvM *E = &ENVS[i]; if (!E->ready) continue; if (E->up) { E->up = 0; jbwg_envt(i, E->A, E->aw, E->ah, E->B); }
    if (i) { float z[9]; for (int q = 0; q < 3; q++) { z[q] = WOF(E->c[q], q); z[3 + q] = WOF(E->lo[q], q); z[6 + q] = WOF(E->hi[q], q); } jbwg_envz(i, z); } } }
__attribute__((import_module("jbwg"), import_name("gl3r"))) void jbwg_gl3r(const float *it, int n, const float *u);
__attribute__((import_module("jbwg"), import_name("gl3i"))) void jbwg_gl3i(const float *ib, int n);
__attribute__((import_module("jbwg"), import_name("gl3p"))) void jbwg_gl3p(const float *p, int n);   /* 뼈 팔레트 (칸 수) */
__attribute__((import_module("jbwg"), import_name("gl3t"))) int jbwg_gl3t(const void *v, int nf, int nb, const float *u);
__attribute__((import_module("jbwg"), import_name("gl3t2"))) void jbwg_gl3t2(const void *v, int nf, int nb, int nm);   /* 겹친 유리의 뒤 층 (합성 때 먼저) */
__attribute__((import_module("jbwg"), import_name("mir"))) int jbwg_mir(int on, int r, int g, int b);   /* 평면 반사 그림 판 (1 = 켜고 비움 · 0 = 화면으로) */   /* opx.setRealTransp — 1 = JS 가 맡음 */
typedef struct { float x, y, z; Uint8 c[4]; float n[4]; Uint8 b[4]; float sd; } RTV;
static int rtOK(void) { static int ok = -1; if (ok < 0) { const char *e = getenv("JDH_NORETAIN"); ok = !(e && *e == '1'); } static int mr = -1; if (mr < 0) { const char *e = getenv("JDH_NOMIRRT"); mr = !(e && *e == '1'); } return GLON && ok && (!MIRP || mr); }
static unsigned rtUp(unsigned old, const RV *v, int n) { if (old) RT_BGEN++; return (unsigned)jbwg_rbuf((int)old, v, n); }
static void rtDel(unsigned b) { RT_BGEN++; if (b) jbwg_rdel((int)b); }
static int glInit(void) { int ok = jbwg_gl3ok(); if (ok) rt_sys("GLManager: 3D 를 GPU 로 그립니다 (WebGL2)"); else rt_sys("GLManager: WebGL2 가 없어 원래 그리기로 그립니다"); return ok; }
static void impFlushGpu(void); static float *IMPI; static int nIMPI;
__attribute__((import_module("jbwg"), import_name("umip"))) void jbwg_umip(int id, int L, const void *p, int w, int h);
/* 가까운 땅 직접 칠하기 (jbw.mjs g3.td) — tdl = 겹 그림 한 단계 · tdw = 몫 그림 조각 (행 길이 nx) · tdd = 지움 */
__attribute__((import_module("jbwg"), import_name("tdl"))) void jbwg_tdl(int id, int k, int lv, int nlv, const void *p, int w, int h);
__attribute__((import_module("jbwg"), import_name("tdw"))) void jbwg_tdw(int id, int x, int y, int w, int h, const void *p0, const void *p1, int nx, int nz);
__attribute__((import_module("jbwg"), import_name("tdd"))) void jbwg_tdd(int id);
static void tdLayUp(TDet *D, int k, const TerLay *L) { for (int l = 0; l < L->nm; l++) jbwg_tdl(D->id, k, l, L->nm, L->mp[l], L->mw[l], L->mh[l]); D->lt[k] = 1; }
static void tdWUp(TDet *D, int x, int y, int w, int h) { jbwg_tdw(D->id, x, y, w, h, D->wb[0] + ((size_t)y * D->nx + x) * 4, D->wb[1] + ((size_t)y * D->nx + x) * 4, D->nx, D->nz); D->wt[0] = D->wt[1] = 1; }
static void tdFreeGPU(TDet *D) { jbwg_tdd(D->id); }
__attribute__((import_module("jbwg"), import_name("tdp"))) void jbwg_tdp(int id, const float *P);
static void tdPar(TDet *D) { jbwg_tdp(D->id, D->P); }
/* 그림자 (HTML): 계획은 shPlan 그대로 — 셰이더 값 SHU · 칸마다 값 20 개 · 칸마다 그릴 항목 번호를 jbw.mjs 로 (그림자만 드리우는 화면 밖 항목은 목록 뒤쪽) */
__attribute__((import_module("jbwg"), import_name("gl3s"))) void jbwg_gl3s(const float *u, const float *v, int nv, const int *idx, int ni, int all);
__attribute__((import_module("jbwg"), import_name("mts"))) int jbwg_mts(void);
static int shStreamNear(const double *p, double r) { (void)p; (void)r; return 0; }
static int shWasm(double zmin, double zmax) {   /* 돌려줌 = 본 그림에 그릴 항목 수 */
    int m = 0; static RItem *T; static int tc; for (int i = 0; i < nRIT; i++) m += !RIT[i].sho;
    if (m < nRIT) { if (tc < nRIT) { tc = nRIT + 256; T = jb_realloc(T, sizeof(RItem) * tc); } int a = 0, b = m; for (int i = 0; i < nRIT; i++) T[RIT[i].sho ? b++ : a++] = RIT[i]; memcpy(RIT, T, sizeof(RItem) * nRIT); }
    static int mx; if (!mx) mx = jbwg_mts(); if ((!OPX_SHADOW && !LSn) || !shPlan(zmin, zmax, mx)) { jbwg_gl3s(NULL, NULL, 0, NULL, 0, 0); return m; }
    static float V[27 * 20]; for (int k = 0; k < nSHV; k++) { const ShVw *v = &SHV[k]; float *o = V + k * 20; for (int q = 0; q < 3; q++) { o[q] = WOF(v->E[q], q); o[3 + q] = (float)v->R[q]; o[6 + q] = (float)v->U[q]; o[9 + q] = (float)v->F[q]; }
        o[12] = v->fl; o[13] = (v->f + v->n) / (v->f - v->n); o[14] = -2 * v->f * v->n / (v->f - v->n); o[15] = (float)v->x; o[16] = (float)v->y; o[17] = (float)v->S; o[18] = (float)v->i0; o[19] = (float)v->ni; }
    jbwg_gl3s(SHU, V, nSHV, SHI, nSHI, nRIT); return m;
}
void jbw_tex_size(SDL_Texture *t, int *w, int *h);
static void umipWasm(void) {   /* tra.setPoliageMipmap (HTML): 텍스쳐 id 가 바뀐 것만 단계별로 줄여 JS 에 (r03 umipApply 와 같은 상자 평균) */
    static int sent[64][2];
    for (int i = 0; i < nUMP; i++) { Img *im = UMP[i].im, *u = UMP[i].u; SDL_Texture *ts[2] = {im->tex, im->up};
        for (int k = 0; k < 2; k++) { SDL_Texture *t = ts[k]; int id = t ? jbw_tex_id(t) : 0; if (!id || sent[i][k] == id * 64 + UMP[i].lv || !imgLoad(u) || !u->px) continue; sent[i][k] = id * 64 + UMP[i].lv;
            int W = 0, H = 0; jbw_tex_size(t, &W, &H); if (W < 1 || H < 1) continue;
            for (int L = UMP[i].lv; ; L++) { int w = W >> L, h = H >> L; if (w < 1) w = 1; if (h < 1) h = 1; unsigned char *b = jb_alloc((size_t)w * h * 4);
                for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { int x0 = x * u->w / w, x1 = (x + 1) * u->w / w, y0 = y * u->h / h, y1 = (y + 1) * u->h / h; if (x1 <= x0) x1 = x0 + 1; if (y1 <= y0) y1 = y0 + 1;
                    double sm[4] = {0, 0, 0, 0}; int n = 0; for (int yy = y0; yy < y1 && yy < u->h; yy++) for (int xx = x0; xx < x1 && xx < u->w; xx++) { const unsigned char *c = u->px + ((size_t)yy * u->w + xx) * 4; double a = c[3]; sm[0] += c[0] * a; sm[1] += c[1] * a; sm[2] += c[2] * a; sm[3] += a; n++; }
                    unsigned char *d = b + ((size_t)y * w + x) * 4; for (int q = 0; q < 3; q++) d[q] = (unsigned char)(sm[3] > 0 ? sm[q] / sm[3] + 0.5 : 0); d[3] = (unsigned char)(n ? sm[3] / n + 0.5 : 0); }
                jbwg_umip(id, L, b, w, h); free(b); if (w == 1 && h == 1) break; } } }
}
#include "r03p_post.c"
static void glDraw3(void) {
    impFlushGpu(); if (nUMP) umipWasm();
    static GLV *VB; static int cap, *BT, bcap; int n3 = nT3B * 3;
    if (!nT3B && !nRIT) return;
    if (cap < n3) { cap = n3 + 3072; VB = jb_realloc(VB, sizeof(GLV) * cap); }
    float zmax = 1, zmin = 1e30f;
    for (int i = 0; i < nT3B; i++) { const Tri3 *T = &T3B[T3O[i]]; GLV *o = &VB[i * 3]; for (int k = 0; k < 3; k++) { o[k].x = T->v[k].position.x; o[k].y = T->v[k].position.y; o[k].z = T->cz[k]; memcpy(o[k].c, &T->v[k].color, 4); o[k].u = T->v[k].tex_coord.x; o[k].v = T->v[k].tex_coord.y; memcpy(o[k].f, T->fg[k], 4); o[k].wx = o[k].wy = o[k].wz = 0; if (nWAT) { double cx = (o[k].x - C3W / 2) * T->cz[k] / C3f, cy = (C3H / 2 - o[k].y) * T->cz[k] / C3f, cz = T->cz[k]; o[k].wx = (float)(C3E[0] - WO[0] + cx * C3R[0] + cy * C3U[0] + cz * C3F[0]); o[k].wy = (float)(C3E[1] + cx * C3R[1] + cy * C3U[1] + cz * C3F[1]); o[k].wz = (float)(C3E[2] - WO[2] + cx * C3R[2] + cy * C3U[2] + cz * C3F[2]); } if (T->cz[k] > zmax) zmax = T->cz[k]; if (T->cz[k] < zmin) zmin = T->cz[k]; } }
    if (nRIT && RZMAX > zmax) zmax = (float)RZMAX;
    float U[720]; memset(U, 0, sizeof U);
    double n = glNear(zmin), f = zmax * 1.05 + 1;
    U[0] = (float)C3W; U[1] = (float)C3H; U[2] = (float)((f + n) / (f - n)); U[3] = (float)(-2 * f * n / (f - n));
    int nw = nWAT > 4 ? 4 : nWAT; U[4] = (float)nw; U[5] = (float)(WUND < 4 ? WUND : -1); U[6] = WOF(C3E[0], 0); U[7] = (float)C3E[1]; U[8] = WOF(C3E[2], 2);
    wqWakes(U + 616);   /* 물살 흔적 → jbw.mjs uWf (U[616 ~ 711]) */
    wqVals(U + 596);   /* tra.setQuality → jbw.mjs uWq · uWk (U[600 ~ 615]) */
    for (int k = 0; k < nw; k++) { for (int q = 0; q < 4; q++) U[12 + k * 4 + q] = (float)(WAT[k][q] - WO[q < 2 ? 0 : 2]); U[28 + k * 4] = (float)WAT[k][4]; U[28 + k * 4 + 1] = (float)WAT[k][5]; U[28 + k * 4 + 2] = (float)WQ_ON(k); U[28 + k * 4 + 3] = (float)WQK[k][4]; for (int q = 0; q < 4; q++) U[600 + k * 4 + q] = (float)WQK[k][q]; for (int q = 0; q < 3; q++) U[44 + k * 3 + q] = (float)(WAT[k][6 + q] / 255); }
    for (int q = 0; q < 3; q++) { U[56 + q] = (float)C3R[q]; U[59 + q] = (float)C3U[q]; U[62 + q] = (float)C3F[q]; U[67 + q] = (float)(EXF[q] / 255.0); } U[65] = (float)C3f; U[66] = (float)OJE_EXR; for (int q = 0; q < 3; q++) U[70 + q] = (float)CAM3.light[q]; U[73] = (float)CAM3.amb;
    U[74] = (float)PXON(); U[75] = (float)pxLights(U + 80, U + 144, U + 208);   /* opx.setPixeLight → jbw.mjs g3Ret */
    U[76] = (float)OPX_TR;   /* opx.setRealTransRate → jbw.mjs rt */
    rtReflU(U + 280);   /* 반사 uniform 12 개 → jbw.mjs rt (U[280 ~ 291]) */
    rtLightsU(U + 296);   /* 겉면에 비치는 빛 → U[296 ~ 360] */
    U[362] = MIRON ? 1.0f : 0.0f;   /* 평면 거울 그림 있음 (jbw.mjs rt.mro) */
    /* 붙박이: 광원 오브젝트 · 금속은 꼭짓점 빛 (render.c VS2 uVx 와 같음) · 거울 그림은 거울 면 뒤를 버리고 감기는 방향 반대 · 거울 칸만 칠함 */
    clParams(n, f, U + 576);   /* 구름 그림자 → jbw.mjs clGL (U[576 ~ 592]) */
    U[367] = OPX_BLOOM && !MIRP && !getenv("JDH_NOBLOOM") ? 1.0f : 0.0f;
    if (OPX_AO && !MIRP && !getenv("JDH_NOAO")) { const char *e = getenv("JDH_AOR"), *k = getenv("JDH_AOK"); U[560] = 1; U[561] = (float)((f + n) / (f - n)); U[562] = (float)(-2 * f * n / (f - n)); U[563] = (float)C3f; U[564] = e ? (float)atof(e) : 0.6f; U[565] = k ? (float)atof(k) : 1.3f; }   /* U[512 ~ 540] = 그림자 */   /* opx.setAO → jbw.mjs aoGL */   /* opx.setBloom (jbw.mjs bloom) */
    U[364] = (float)nLOU; U[365] = !(OPX_LSH && PXON()) && (nLOU > 0 || RT_MTL) ? 1.0f : 0.0f; U[366] = MIRP ? 1.0f : 0.0f;
    if (MIRP) { U[368] = (float)MPW[0]; U[369] = (float)MPW[1]; U[370] = (float)MPW[2]; U[371] = (float)(MPW[3] - MPW[0] * WO[0] - MPW[2] * WO[2] + 1e-3); } else U[371] = -1e30f;
    { float R12[12]; rtReflU(R12); for (int q = 0; q < 6; q++) U[372 + q] = R12[6 + q]; }
    if (MIRP && MBBon && !getenv("JDH_NOMIRSCISSOR")) { int w_ = (int)C3W, h_ = (int)C3H, X0 = (int)floor(MBB[0]) - 2, X1 = (int)ceil(MBB[2]) + 2, Y0 = h_ - ((int)ceil(MBB[3]) + 2), Y1 = h_ - ((int)floor(MBB[1]) - 2);
        if (X0 < 0) X0 = 0; if (Y0 < 0) Y0 = 0; if (X1 > w_) X1 = w_; if (Y1 > h_) Y1 = h_; if (X1 > X0 && Y1 > Y0) { U[378] = 1; U[379] = (float)X0; U[380] = (float)Y0; U[381] = (float)(X1 - X0); U[382] = (float)(Y1 - Y0); } }
    if (nLOU) { memcpy(U + 384, LOU, sizeof(float) * 4 * nLOU); memcpy(U + 448, LOUC, sizeof(float) * 4 * nLOU); }
    pxJit((int)C3W, (int)C3H); U[545] = PXJ[0]; U[546] = PXJ[1];   /* 화소 안 어긋남 → jbw.mjs uJt */
    int hdon = OPX_HDR && !MIRP && !getenv("JDH_NOHDR") ? jbwg_hdr(1, OPX_TONE, (float)OPX_EXPO) : 0;
    int rtj = 0;   /* 투명체: 앞면 · 뒷면을 JS 로 (받으면 보통 묶음에서 빼고 반투명 묶음에 512 표시) */
    rtLayers();   /* 겹친 유리: 뒤 층 (1) 을 먼저 gl3t2 로 → 앞 층 (0) 을 gl3t 로 */
    if (!RT_LAYERS) jbwg_gl3t2(NULL, 0, 0, 0);
    for (int LY = RT_LAYERS ? 1 : 0; LY >= 0; LY--) { RT_LAYER = LY; int nr = 0; for (int i = 0; i < nT3B; i++) if (T3B[i].rt && !RT_SKIP(&T3B[i])) nr++;
      if (nr) { static RTV *V; static int vc; if (vc < nr * 3) { vc = nr * 3 + 3072; V = jb_realloc(V, sizeof(RTV) * vc); } int k = 0, nf = 0;
        for (int pass = 1; pass <= 2; pass++) for (int i = 0; i < nT3B; i++) { const Tri3 *T = &T3B[i]; if (T->rt != pass || RT_SKIP(T)) continue;
            float P[3][3]; for (int q = 0; q < 3; q++) { float z = T->cz[q] > 1e-6f ? T->cz[q] : T->depth; P[q][0] = (T->v[q].position.x - C3W / 2) * z / C3f; P[q][1] = -(T->v[q].position.y - C3H / 2) * z / C3f; P[q][2] = z; }
            float a[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]}, bb[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]};
            float nx = a[1] * bb[2] - a[2] * bb[1], ny = a[2] * bb[0] - a[0] * bb[2], nz = a[0] * bb[1] - a[1] * bb[0], l = sqrtf(nx * nx + ny * ny + nz * nz); if (l < 1e-12f) l = 1; nx /= l; ny /= l; nz /= l;
            if (nx * P[0][0] + ny * P[0][1] + nz * P[0][2] > 0) { nx = -nx; ny = -ny; }
            for (int q = 0; q < 3; q++) { RTV *o = &V[k++]; o->x = T->v[q].position.x; o->y = T->v[q].position.y; o->z = P[q][2]; memcpy(o->c, &T->v[q].color, 4); rtVN(T, q, P[q], nx, ny, &o->n[0], &o->n[1]); o->n[2] = 0; o->n[3] = T->sg;
                o->b[0] = T->bc[0]; o->b[1] = T->bc[1]; o->b[2] = T->bc[2]; o->b[3] = T->a0; o->sd = (pass == 1 ? 1.0f : -1.0f) * (T->ior > 0 ? T->ior : 1.4f); }
            if (pass == 1) nf = k; }
        int nb = k - nf, nm = 0; for (int j = 0; j < nf; j++) if (V[j].n[3] < 0) nm++;   /* 금속 앞면을 한 번 더 (유리 뒤 금속의 반사용) */
        if (nm) { if (vc < k + nm) { vc = k + nm + 3072; V = jb_realloc(V, sizeof(RTV) * vc); } for (int j = 0; j < nf; j += 3) if (V[j].n[3] < 0) { memcpy(&V[k], &V[j], sizeof(RTV) * 3); k += 3; } }
        U[363] = (float)(k - nf - nb);
        if (LY == 1) jbwg_gl3t2(V, nf, nb, k - nf - nb); else rtj = jbwg_gl3t(V, nf, nb, U); }
      else if (LY == 1) jbwg_gl3t2(NULL, 0, 0, 0); }
    RT_LAYER = 0;
    int nb = 0, lay = nRIT ? 0 : 0x7fffffff;   /* 붙박이 지형을 먼저 그리면 깊이는 그쪽에서 지움 */
    for (int i = 0; i < nT3B; ) {   /* 묶음: 처음 · 개수 · 텍스쳐 id · 표시 (1 깊이 씀 · 2 잘라내기 · 4 바닥 판 · 8 이 앞에서 깊이 지움) */
        const Tri3 *T0 = &T3B[T3O[i]]; SDL_Texture *t = T0->t; int L = T0->lay;
        if (rtj && T0->rt && T0->sg >= 0) { int j = i + 1; while (j < nT3B && T3B[T3O[j]].rt && T3B[T3O[j]].sg >= 0) j++; i = j; continue; }
        int op = T0->v[0].color.a == 255 && T0->v[1].color.a == 255 && T0->v[2].color.a == 255 && L != 0x30000000 && !T0->bl, cut = op && T0->t && T0->fr == 2;
        int j = i + 1;
        while (j < nT3B) { const Tri3 *T = &T3B[T3O[j]]; if (rtj && T->rt && T->sg >= 0) break; if (T->bl != T0->bl) break; int o2 = T->v[0].color.a == 255 && T->v[1].color.a == 255 && T->v[2].color.a == 255 && T->lay != 0x30000000 && !T->bl; if (T->t != t || T->lay != L || o2 != op || (o2 && T->fr == 2) != cut || T->gd != T0->gd || T->df != T0->df) break; j++; }
        if (bcap < (nb + 1) * 4) { bcap = (nb + 1) * 4 + 1024; BT = jb_realloc(BT, sizeof(int) * bcap); }
        int *b = &BT[nb * 4]; b[0] = i * 3; b[1] = (j - i) * 3; b[2] = t ? jbw_tex_id(t) : 0; b[3] = (op ? 1 : 0) | (cut ? 2 : 0) | (T0->gd ? 4 : 0) | (L != lay ? 8 : 0) | (((T0->df + 16) & 31) << 4) | (rtj && !op ? 512 : 0) | ((T0->bl & 7) << 12); lay = L;
        nb++; R3_BAT++; i = j;
    }
    if (nRIT) {   /* 붙박이 지형: [버퍼 · 꼭짓점 수 · 텍스쳐 · 색 rgba · 풀 거리] */
        ritSort(); int nMain = shWasm(fmin(zmin, RZMIN), zmax);
        enum { RIF = 64 };   /* [버퍼 · 꼭짓점 수 · 텍스쳐 · 색 rgba · 풀 거리 · 모델? · M 9 · S 3 · P 3 · 발광 3 · 하늘 · uv 4 · 잘라내기 · 부드럽게 · 거울] */
        static float *IT; static int icap; if (icap < nRIT * RIF) { icap = nRIT * RIF + 256; IT = jb_realloc(IT, sizeof(float) * icap); }
        for (int i = 0; i < nRIT; i++) { const RItem *R = &RIT[i]; float *o = &IT[i * RIF]; o[0] = (float)R->buf; o[1] = (float)R->n; o[2] = R->t ? (float)jbw_tex_id(R->t) : 0; for (int q = 0; q < 4; q++) o[3 + q] = R->col[q]; o[7] = R->gn;
            o[8] = (float)R->md; memcpy(o + 9, R->M, sizeof R->M); memcpy(o + 18, R->S, sizeof R->S); memcpy(o + 21, R->P, sizeof R->P); memcpy(o + 24, R->gl, sizeof R->gl); o[27] = R->sky; memcpy(o + 28, R->uv, sizeof R->uv); o[32] = (float)R->cut; o[33] = (float)R->smo; o[34] = (float)R->mir; o[35] = R->df;
            memcpy(o + 36, R->mt, sizeof(float) * 4);   /* 금속 색 + 반사율 */
            { const TDet *D = R->md == 0 ? (const TDet *)R->td : NULL; o[40] = D ? (float)D->id : 0; o[41] = R->tdb; if (D) memcpy(o + 42, D->P, sizeof(float) * 8); else memset(o + 42, 0, sizeof(float) * 8); }   /* 가까운 땅 직접 칠하기 (겹 값 32 개는 tdp) */
            for (int q = 0; q < 4; q++) { o[50 + q] = R->pb[q]; o[54 + q] = R->pe[q]; } for (int q = 0; q < 3; q++) o[58 + q] = R->pt[q] ? (float)jbw_tex_id(R->pt[q]) : 0; o[61] = (float)(R->en + 1); o[62] = R->br; o[63] = (float)R->sb; if (R->sb) o[42] = (float)R->pal;   /* 현실적인 재질 */
            if (R->md == 4) { o[9] = R->im[0]; o[10] = R->im[1]; o[11] = R->im[2]; o[12] = (float)R->io; o[13] = (float)R->ni; }   /* 먼 나무 한 번에 */
            R3_BAT++; }
        if (nIMPI) jbwg_gl3i(IMPI, nIMPI);
        if (nPAL) jbwg_gl3p(PALB, nPAL); nPAL = 0;
        envWasm();
        jbwg_gl3r(IT, nMain, U); FL_RIT = nRIT; nRIT = 0;
    }
    int pxa = pxAny(), blm = pxa && U[367] > 0.5f; if (blm) U[367] = 0;   /* 후처리가 있으면 블룸은 그 뒤에 */
    if (nT3B || U[560] > 0.5f || U[576] > 0.5f || U[367] > 0.5f) jbwg_gl3(VB, n3, BT, nb, U);   /* 흘려 보낼 삼각형이 없어도 화면 효과 (AO · 구름 그림자 · 블룸) 는 돌림 */
    pxGL((int)C3W, (int)C3H, n, f); if (blm) px_bloom((int)C3W, (int)C3H);
    if (hdon) jbwg_hdr(0, OPX_TONE, (float)OPX_EXPO);
    pxFxaa((int)C3W, (int)C3H);
}
#endif
