/* r07a_raster.c — 기본 그리기: 삼각형 칠하기 · 깊이 · 그림자 지도
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 소프트웨어 깊이 버퍼 — GLManager 없이 3D 를 CPU 로 칠함: 화소마다 카메라 깊이를 비교해 가까운 것만 (먼 것부터
 *   칠하는 차례가 틀려 벽 · 물가가 깨지던 것)
 *   원근 보정 (1/z 로 색 · UV 보간) · 텍스쳐 쌍선형 · 반투명은 정렬 차례대로 섞되 깊이를 쓰지 않음 · 같은 깊이 (안개
 *     덧칠) 는 통과
 *   가로 띠 (8 줄) 를 번갈아 일꾼에게 — 같은 화소는 한 일꾼만 칠하므로 차례가 지켜짐 · 결과는 미리 곱한 알파 판
 *     하나로 화면에 */
/* fo = 완전히 불투명 (색 · 그림) */
typedef struct {
    float x[3], y[3], w[3], c[3][4], u[3], v[3], n[3], sg, a0;
    int y0, y1, op, rt, bl, hv;
    float vn[3][2];
    unsigned char bc[3];
    const DbMir *m;
    float ior;
    unsigned char rl, fo;
    float em;
} DbTri;

static DbTri *DBT_;
static int DBTcap, DBTn;
static float *DBZ;
static uint32_t *DBC;
static int DBW, DBH, DBcap, DBNI;
static SDL_Texture *DBTX;
static int DBTXW, DBTXH;
/* 사실적 투명 (opx.setRealTransp) 화소 판: 맨 앞 앞면 (깊이 · 색 · 법선 · 흡수) + 앞면 · 뒷면 깊이 합 / 수 → 두께 =
 *   Σ뒤 − Σ앞 (+ 가려진 쪽은 불투명 깊이까지)
 *   삼각형 차례와 상관없이 더하기만 하므로 한 몸 안의 겹친 면 (물줄기 · 수면 이음새) 에 경계 · 접합부 색이 생기지 않음 */
/* RB = 맨 앞 뒷면 (깊이 · 방향) · RFior = 앞면 굴절률 · H?r/b = 빨강 · 파랑이 닿은 곳 · HCc = 눈동자 흐림 */
static float *RBw, *RBn, *RFior, *HXr, *HYr, *HXb, *HYb, *HCc;
static int DB_PLANEX = -1, DB_OLDSTEP, DB_NOHINT;
static JB_TLS float DBHINT; /* DBHINT = 왼쪽 화소의 굴절 빛이 닿은 거리 (같은 줄 이웃은 거의 같은 곳에 닿음) */
static float *RFw, *RFn, *RFsg, *RFa0, *RSF, *RSB, *RMw, *RMn, *RMsg, *RMa0;
static uint32_t *RFc, *RFb, *DBC2, *RMb, *MCB;
static int DBPH, DB_GLASS;
static double QZT[5], QZM;
static int QZN;
static float *HX, *HY;
static uint32_t *HEC;
static int DB_MC;
static uint32_t *SAT;
static int SATW;
/* HX/HY = 굴절이 닿은 곳 (2 단계) · SAT = 비칠 색의 누적 합 (확대된 곳은 넓게 섞어 읽음 · 줄무늬 없앰) */
/* MCB = 맨 앞 금속의 반사까지 끝난 색 (1 단계) · DBPH 1 = 그 단계 */ /* RM* = 맨 앞 금속 (유리에 가려져도) — 유리 너머 금속의 반사 */
static float *DBZ2;
static unsigned char *RNF, *RNB;
static int RFcap, DB_RT;
#if defined(__SSE2__)
#include <emmintrin.h>
#endif
/* libm 을 부르지 않는 작은 셈 (화소마다 부르는 곳) */
static inline int ifl(float x) {
    int t = (int)x;
    return t > x ? t - 1 : t;
}

static inline float mnf(float a, float b) { return a < b ? a : b; }

static inline float mxf(float a, float b) { return a > b ? a : b; }

static inline __attribute__((always_inline)) void dbTexL(const uint32_t *px, int tw, int th, float u, float v,
                                                         float *o) {
    float fx = u * tw - 0.5f, fy = v * th - 0.5f;
    int x0 = ifl(fx), y0 = ifl(fy);
    float ax = fx - x0, ay = fy - y0;
    int x1 = x0 + 1, y1 = y0 + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x1 >= tw) x1 = tw - 1;
    if (y1 >= th) y1 = th - 1;
    if (x0 >= tw) x0 = tw - 1;
    if (y0 >= th) y0 = th - 1;
    const unsigned char *p00 = (const unsigned char *)(px + (size_t)y0 * tw + x0),
                        *p10 = (const unsigned char *)(px + (size_t)y0 * tw + x1),
                        *p01 = (const unsigned char *)(px + (size_t)y1 * tw + x0),
                        *p11 = (const unsigned char *)(px + (size_t)y1 * tw + x1);
    float w00 = (1 - ax) * (1 - ay), w10 = ax * (1 - ay), w01 = (1 - ax) * ay, w11 = ax * ay;
#if defined(__SSE2__)
    const __m128i Z = _mm_setzero_si128();
    int a, b, c, d;
    memcpy(&a, p00, 4);
    memcpy(&b, p10, 4);
    memcpy(&c, p01, 4);
    memcpy(&d, p11, 4);
#define PX4(v) _mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128(v), Z), Z))
    __m128 r =
        _mm_add_ps(_mm_add_ps(_mm_add_ps(_mm_mul_ps(PX4(a), _mm_set1_ps(w00)), _mm_mul_ps(PX4(b), _mm_set1_ps(w10))),
                              _mm_mul_ps(PX4(c), _mm_set1_ps(w01))),
                   _mm_mul_ps(PX4(d), _mm_set1_ps(w11)));
#undef PX4
    _mm_storeu_ps(o, _mm_mul_ps(r, _mm_set1_ps(1.0f / 255)));
#else
    for (int k = 0; k < 4; k++) o[k] = (p00[k] * w00 + p10[k] * w10 + p01[k] * w01 + p11[k] * w11) * (1.0f / 255);
#endif
}

static inline __attribute__((always_inline)) void dbTex(const DbMir *m, float u, float v, float *o) {
    dbTexL(m->px, m->w, m->h, u, v, o);
}

/* (최적화) 줄인 그림: 화소 하나에 텍스쳐 여러 칸이 들어가는 먼 면은 반씩 줄인 그림에서 읽음 — 큰 그림을 띄엄띄엄
 *   읽느라 메모리를 기다리던 것 · 멀리서 반짝거리던 것도 줄어듦 (GPU 그리기와 같은 방식)
 *   화소마다 한 칸 이상은 남는 크기를 고름 (흐려지지 않게) · 불투명한 그림만 · 자주 바뀌는 그림 (동영상 …) 은 만들지
 *     않음 · JDH_NOMIP=1 끔 */
static int DB_MIP = -1;

static void dbMips(void) {
    if (DB_MIP < 0) DB_MIP = getenv("JDH_NOMIP") == NULL;
    DBFR++;
    if (!DB_MIP) return;
    long left = 3L << 20; /* 한 프레임에 만드는 양 */
    for (int i = 0; i < DBMcap && left > 0; i++) {
        DbMir *m = &DBM[i];
        if (!m->t || !m->px || !m->use) continue;
        m->use = 0;
        if (m->nm || m->opq <= 0 || m->w < 128 || m->h < 128 || DBFR - m->upd < 4) continue;
        size_t tot = 0;
        int n = 0;
        for (int k = 1; k <= DBMIPS && (m->w >> k) >= 8 && (m->h >> k) >= 8; k++) {
            tot += (size_t)(m->w >> k) * (m->h >> k);
            n = k;
        }
        uint32_t *o = malloc(4 * tot);
        if (!o) continue;
        const uint32_t *a = m->px;
        int aw = m->w;
        uint32_t *d = o;
        for (int k = 1; k <= n; k++) {
            int w = m->w >> k, h = m->h >> k;
            for (int y = 0; y < h; y++) {
                const uint32_t *p = a + (size_t)(2 * y) * aw, *q = p + aw;
                /* 넷의 평균 (두 칸씩 한 번에) */
                for (int x = 0; x < w; x++) {
                    uint32_t A = p[2 * x], B = p[2 * x + 1], C = q[2 * x], D = q[2 * x + 1];
                    uint32_t lo = (((A & 0xff00ff) + (B & 0xff00ff) + (C & 0xff00ff) + (D & 0xff00ff) + 0x20002) >> 2) &
                                  0xff00ff,
                             hi = ((((A >> 8) & 0xff00ff) + ((B >> 8) & 0xff00ff) + ((C >> 8) & 0xff00ff) +
                                    ((D >> 8) & 0xff00ff) + 0x20002) >>
                                   2) &
                                  0xff00ff;
                    d[(size_t)y * w + x] = lo | hi << 8;
                }
            }
            a = d;
            aw = w;
            d += (size_t)w * h;
        }
        left -= (long)m->w * m->h;
        m->mip = o;
        m->nm = (unsigned char)n;
    }
}

/* 줄임 단계 → 그림 */
static inline const uint32_t *dbLev(const DbMir *m, int k, int *w, int *h) {
    const uint32_t *p = m->mip;
    if (k <= 0) {
        *w = m->w;
        *h = m->h;
        return m->px;
    }
    for (int q = 1; q < k; q++) p += (size_t)(m->w >> q) * (m->h >> q);
    *w = m->w >> k;
    *h = m->h >> k;
    return p;
}

static inline void dbBlend(uint32_t *px, const float *c, float a) {
    unsigned char *d = (unsigned char *)px;
    float ia2 = 1 - a;
    d[0] = (unsigned char)(c[0] * a * 255 + d[0] * ia2 + 0.5f);
    d[1] = (unsigned char)(c[1] * a * 255 + d[1] * ia2 + 0.5f);
    d[2] = (unsigned char)(c[2] * a * 255 + d[2] * ia2 + 0.5f);
    d[3] = (unsigned char)(a * 255 + d[3] * ia2 + 0.5f);
}

/* 단계: 1 = 불투명 · 2 = 사실적 투명 모으기 · 3 = 반투명 (투명체 앞면 뒤) · 5 = 반투명 (투명체 앞면 앞) */
static int DB_SPAN = 1;

/* DBIP = 구멍 난 그림을 칠할 때: 화소의 맨 앞 불투명 번호 */
static void dbTri(const DbTri *T, int pass, int ya, int yb, uint32_t *DBIP) {
    uint32_t me = (uint32_t)(T - DBT_) + 1;
    float x0 = T->x[0], y0 = T->y[0], x1 = T->x[1], y1 = T->y[1], x2 = T->x[2], y2 = T->y[2];
    float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0), ia = 1.0f / area;
    float xmn = mnf(x0, mnf(x1, x2)), xmx = mxf(x0, mxf(x1, x2));
    int xa = (int)floorf(xmn), xb = (int)ceilf(xmx);
    if (xa < 0) xa = 0;
    if (xb > DBW - 1) xb = DBW - 1;
    /* 위-왼쪽 규칙: 경계가 겹치는 이웃 삼각형을 두 번 칠하지 않게 (반투명 물에 줄이 생김) */
    int tl0 = (y2 - y1 < 0) || (y2 == y1 && x2 - x1 > 0), tl1 = (y0 - y2 < 0) || (y0 == y2 && x0 - x2 > 0),
        tl2 = (y1 - y0 < 0) || (y1 == y0 && x1 - x0 > 0);
    for (int y = ya; y <= yb; y++) {
        float py = y + 0.5f;
        size_t row = (size_t)y * DBW;
        float *zr = DBZ + row;
        uint32_t *cr = DBC + row;
        int xs = xa, xe = xb;
        if (DB_SPAN) { /* 이 줄에서 세 변 안쪽인 x 범위만 (경계 판정은 아래에서 그대로 · 여유 1 칸) */
            float lo = -1e30f, hi = 1e30f;
            int no = 0;
#define DBE(xi, yi, xj, yj) \
    { \
        float A = -((yj) - (yi)), B = ((xj) - (xi)) * (py - (yi)) - A * (xi) + A * 0.5f; \
        if (A > 1e-3f) { \
            float t = -B / A; \
            if (t > lo) lo = t; \
        } else if (A < -1e-3f) { \
            float t = -B / A; \
            if (t < hi) hi = t; \
        } \
    }
            DBE(x1, y1, x2, y2)
            DBE(x2, y2, x0, y0)
            DBE(x0, y0, x1, y1)
#undef DBE
            (void)no;
            if (lo > hi + 2) continue;
            if (lo > -1e6f) {
                if (lo > 1e6f) continue;
                int v = ifl(lo) - 1;
                if (v > xs) xs = v;
            }
            if (hi < 1e6f) {
                if (hi < -1e6f) continue;
                int v = -ifl(-hi) + 1;
                if (v < xe) xe = v;
            }
        }
        for (int x = xs; x <= xe; x++) {
            float px = x + 0.5f;
            float e0 = (x2 - x1) * (py - y1) - (y2 - y1) * (px - x1),
                  e1 = (x0 - x2) * (py - y2) - (y0 - y2) * (px - x2),
                  e2 = (x1 - x0) * (py - y0) - (y1 - y0) * (px - x0);
            if (e0 < 0 || e1 < 0 || e2 < 0) continue;
            if ((e0 == 0 && !tl0) || (e1 == 0 && !tl1) || (e2 == 0 && !tl2)) continue;
            float b0 = e0 * ia, b1 = e1 * ia, b2 = e2 * ia;
            float w = b0 * T->w[0] + b1 * T->w[1] + b2 * T->w[2];
            size_t q = row + x;
            /* 뒤 (조금 뒤까지는 통과 = 덧칠 · 같은 면) · 차례가 뒤인 불투명이 이미 있으면 그쪽이 덧칠했을 것 */
            if (DBIP && DBIP[q] > me ? zr[x] >= w * 0.9999f : w < zr[x] * 0.9999f) continue;
            if (pass == 2) {
                float z = 1.0f / w;
                if (T->rt == 2) {
                    RSB[q] += z;
                    if (RNB[q] < 255) RNB[q]++;
                    /* 맨 앞 뒷면의 깊이 · 방향 (빛이 나가는 면) */
                    if (w > RBw[q]) {
                        RBw[q] = w;
                        float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w;
                        if (T->hv) {
                            float ax = q0 * T->vn[0][0] + q1 * T->vn[1][0] + q2 * T->vn[2][0],
                                  ay = q0 * T->vn[0][1] + q1 * T->vn[1][1] + q2 * T->vn[2][1],
                                  az = -sqrtf(mxf(0, 1 - ax * ax - ay * ay)), l = sqrtf(ax * ax + ay * ay + az * az);
                            RBn[q * 3] = ax / l;
                            RBn[q * 3 + 1] = ay / l;
                            RBn[q * 3 + 2] = az / l;
                        } else {
                            RBn[q * 3] = T->n[0];
                            RBn[q * 3 + 1] = T->n[1];
                            RBn[q * 3 + 2] = T->n[2];
                        }
                    }
                    continue;
                }
                /* 금속 겉면은 유리 두께에 넣지 않음 (뒤에 금속이 있으면 열린 면으로 잘못 셈) */
                if (T->sg >= 0) {
                    RSF[q] += z;
                    if (RNF[q] < 255) RNF[q]++;
                }
                if (T->sg < 0 && w > RMw[q]) { /* 맨 앞 금속 따로 (유리 뒤에 있어도) */
                    float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w;
                    RMw[q] = w;
                    RMsg[q] = T->sg;
                    if (T->hv) {
                        float ax = q0 * T->vn[0][0] + q1 * T->vn[1][0] + q2 * T->vn[2][0],
                              ay = q0 * T->vn[0][1] + q1 * T->vn[1][1] + q2 * T->vn[2][1],
                              az = -sqrtf(mxf(0, 1 - ax * ax - ay * ay)), l = sqrtf(ax * ax + ay * ay + az * az);
                        RMn[q * 3] = ax / l;
                        RMn[q * 3 + 1] = ay / l;
                        RMn[q * 3 + 2] = az / l;
                    } else {
                        RMn[q * 3] = T->n[0];
                        RMn[q * 3 + 1] = T->n[1];
                        RMn[q * 3 + 2] = T->n[2];
                    }
                    unsigned char *e = (unsigned char *)&RMb[q];
                    e[0] = T->bc[0];
                    e[1] = T->bc[1];
                    e[2] = T->bc[2];
                    e[3] = 255;
                    RMa0[q] = T->a0;
                }
                if (w > RFw[q]) {
                    float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w;
                    unsigned char *d = (unsigned char *)&RFc[q];
                    for (int k = 0; k < 4; k++) {
                        float c = q0 * T->c[0][k] + q1 * T->c[1][k] + q2 * T->c[2][k];
                        d[k] = (unsigned char)(mnf(1, mxf(0, c)) * 255 + 0.5f);
                    }
                    RFw[q] = w;
                    if (T->hv) {
                        float ax = q0 * T->vn[0][0] + q1 * T->vn[1][0] + q2 * T->vn[2][0],
                              ay = q0 * T->vn[0][1] + q1 * T->vn[1][1] + q2 * T->vn[2][1],
                              az = -sqrtf(mxf(0, 1 - ax * ax - ay * ay)), l = sqrtf(ax * ax + ay * ay + az * az);
                        RFn[q * 3] = ax / l;
                        RFn[q * 3 + 1] = ay / l;
                        RFn[q * 3 + 2] = az / l;
                    } else {
                        RFn[q * 3] = T->n[0];
                        RFn[q * 3 + 1] = T->n[1];
                        RFn[q * 3 + 2] = T->n[2];
                    }
                    RFsg[q] = T->sg;
                    RFa0[q] = T->a0;
                    RFior[q] = T->ior;
                    {
                        unsigned char *e = (unsigned char *)&RFb[q];
                        e[0] = T->bc[0];
                        e[1] = T->bc[1];
                        e[2] = T->bc[2];
                        e[3] = 255;
                    }
                }
                continue;
            }
            if (pass == 3 && DB_RT && RFw[q] > 0 && w >= RFw[q]) continue;
            if (pass == 5 && !(RFw[q] > 0 && w >= RFw[q])) continue;
            float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w, c[4];
            for (int k = 0; k < 4; k++) c[k] = q0 * T->c[0][k] + q1 * T->c[1][k] + q2 * T->c[2][k];
            if (T->m) {
                float t[4];
                dbTex(T->m, q0 * T->u[0] + q1 * T->u[1] + q2 * T->u[2], q0 * T->v[0] + q1 * T->v[1] + q2 * T->v[2], t);
                for (int k = 0; k < 4; k++) c[k] *= t[k];
            }
            float a = c[3];
            if (a <= 0.002f) continue;
            if (a > 1) a = 1;
            /* 섞기 방식 (setBlendMode) — GL 과 같은 식 */
            if (T->bl) {
                unsigned char *d = (unsigned char *)&cr[x];
                float D[3], S[3], R[3];
                for (int k = 0; k < 3; k++) {
                    D[k] = d[k] / 255.0f;
                    S[k] = mnf(1, mxf(0, c[k]));
                }
                float ld = 0.299f * D[0] + 0.587f * D[1] + 0.114f * D[2],
                      ls = 0.299f * S[0] + 0.587f * S[1] + 0.114f * S[2];
                for (int k = 0; k < 3; k++) {
                    float r;
                    switch (T->bl) {
                        case 1: r = D[k] + S[k] * a; break;
                        case 2: r = D[k] * (1 - a + S[k] * a); break;
                        case 3: r = D[k] + S[k] * a * (1 - D[k]); break;
                        case 5: r = D[k] - S[k] * a; break;
                        case 4:
                            r = D[k] < 0.5f ? 2 * D[k] * S[k] : 1 - 2 * (1 - D[k]) * (1 - S[k]);
                            r = D[k] + (mnf(1, mxf(0, r)) - D[k]) * a;
                            break;
                        case 6:
                            r = S[k] + ld - ls;
                            r = D[k] + (mnf(1, mxf(0, r)) - D[k]) * a;
                            break;
                        default:
                            r = D[k] + ls - ld;
                            r = D[k] + (mnf(1, mxf(0, r)) - D[k]) * a;
                            break;
                    }
                    R[k] = r;
                }
                for (int k = 0; k < 3; k++) {
                    int v = (int)(mnf(1, mxf(0, R[k])) * 255 + 0.5f);
                    d[k] = (unsigned char)v;
                }
                continue;
            }
            dbBlend(&cr[x], c, a);
            if (T->op && a >= 0.5f) {
                zr[x] = w;
                if (DBIP) DBIP[q] = me;
            }
        }
    }
}

static int DB_PASS;
static float DB_SX;
/* 완전히 불투명한 삼각형 (T->fo): 먼저 화소마다 깊이와 맨 앞 삼각형 번호 (DBI) 만 네 칸씩 — 색은 다 끝난 뒤 보이는
 *   것만 한 번 (dbResolve)
 *   통과 규칙 · 식은 dbTri 와 같아 그림이 같음 · JDH_NODEFER=1 = 차례대로 모두 칠함 */
static uint32_t *DBI;
static int DBIcap, DB_DEFER = 1;

/* (최적화) 가까운 것부터 칠하고, 8×8 칸마다 가장 먼 깊이 (HZM) 를 두어 그보다 뒤인 삼각형은 화소를 보지 않고 버림 —
 *   칸은 띠 (8 줄) 안이라 한 일꾼만 만짐
 *   차례를 거꾸로 돌므로 통과 규칙도 뒤집음: 뒤 차례가 앞을 이기던 식 (w ≥ z × 0.9999) 의 반대일 때만 씀 → 그림이 같음 */
/* k: 0 = 버림 · 1 = 완전히 불투명 · 2 = 구멍 난 불투명 · 3 = 반투명 — 큰 구조체를 읽지 않고 고르는 표 */
typedef struct {
    int y0, y1;
    unsigned char k, r;
} DbK;

static DbK *DBK;
static float *HZM;
static unsigned char *HZD;
static int HZW, HZcap; /* HZD = 1: 칸에 새로 칠함 → 볼 때 다시 셈 */

static float hzTile(int tx, int band) {
    size_t q = (size_t)band * HZW + tx;
    if (!HZD[q]) return HZM[q];
    int xa = tx << 3, xb = xa + 8, ya = band << 3, yb = ya + 8;
    if (xb > DBW) xb = DBW;
    if (yb > DBH) yb = DBH;
    float mn = 1e30f;
    HZD[q] = 0;
    for (int y = ya; y < yb && mn > 0; y++) {
        const float *z = DBZ + (size_t)y * DBW;
        int x = xa;
#if defined(__SSE2__)
        if (xb - xa == 8) {
            __m128 m = _mm_min_ps(_mm_loadu_ps(z + xa), _mm_loadu_ps(z + xa + 4));
            m = _mm_min_ps(m, _mm_movehl_ps(m, m));
            m = _mm_min_ss(m, _mm_shuffle_ps(m, m, 1));
            float v = _mm_cvtss_f32(m);
            if (v < mn) mn = v;
            x = xb;
        }
#endif
        for (; x < xb; x++)
            if (z[x] < mn) mn = z[x];
    }
    return HZM[q] = mn;
}

static void dbTriId(const DbTri *T, uint32_t id, int ya, int yb) {
    float x0 = T->x[0], y0 = T->y[0], x1 = T->x[1], y1 = T->y[1], x2 = T->x[2], y2 = T->y[2],
          ia = 1.0f / ((x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0));
    float xmn = mnf(x0, mnf(x1, x2)), xmx = mxf(x0, mxf(x1, x2));
    if (xmx < 0 || xmn > DBW) return;
    int xa = xmn < 0 ? 0 : (int)xmn, xb = xmx > DBW - 1 ? DBW - 1 : -ifl(-xmx);
    if (xb > DBW - 1) xb = DBW - 1;
    if (xa > xb) return;
    {
        int t0 = xa >> 3, t1 = xb >> 3, band = ya >> 3;
        size_t q = (size_t)band * HZW;
        if (t1 - t0 < 6) {
            float wm = mxf(T->w[0], mxf(T->w[1], T->w[2]));
            int t = t0;
            while (t <= t1 && hzTile(t, band) >= wm) t++;
            if (t > t1) return;
        }
        for (int t = t0; t <= t1; t++) HZD[q + t] = 1;
    }
    int tl0 = (y2 - y1 < 0) || (y2 == y1 && x2 - x1 > 0), tl1 = (y0 - y2 < 0) || (y0 == y2 && x0 - x2 > 0),
        tl2 = (y1 - y0 < 0) || (y1 == y0 && x1 - x0 > 0);
    float k0 = y2 - y1, k1 = y0 - y2, k2 = y1 - y0, w0 = T->w[0], w1 = T->w[1], w2 = T->w[2];
#if defined(__SSE2__)
    const __m128 K0 = _mm_set1_ps(k0), K1 = _mm_set1_ps(k1), K2 = _mm_set1_ps(k2), X0 = _mm_set1_ps(x0),
                 X1 = _mm_set1_ps(x1), X2 = _mm_set1_ps(x2), IA = _mm_set1_ps(ia), W0 = _mm_set1_ps(w0),
                 W1 = _mm_set1_ps(w1), W2 = _mm_set1_ps(w2), Z = _mm_setzero_ps(), C9 = _mm_set1_ps(0.9999f),
                 ST = _mm_set_ps(3.5f, 2.5f, 1.5f, 0.5f);
    const __m128 E0 = _mm_castsi128_ps(_mm_set1_epi32(tl0 ? -1 : 0)),
                 E1 = _mm_castsi128_ps(_mm_set1_epi32(tl1 ? -1 : 0)),
                 E2 = _mm_castsi128_ps(_mm_set1_epi32(tl2 ? -1 : 0));
    const __m128i ID = _mm_set1_epi32((int)id);
#endif
    for (int y = ya; y <= yb; y++) {
        float py = y + 0.5f;
        float *zr = DBZ + (size_t)y * DBW;
        uint32_t *ir = DBI + (size_t)y * DBW;
        int xs = xa, xe = xb;
        float a0 = (x2 - x1) * (py - y1), a1 = (x0 - x2) * (py - y2), a2 = (x1 - x0) * (py - y0);
        if (xb - xa > 3) { /* 이 줄에서 세 변 안쪽인 범위 (여유 1 칸 · 경계 판정은 아래에서 그대로) */
            float lo = -1e6f, hi = 1e6f, t;
#define DBE(K, A0, X) \
    if (K < -1e-3f) { \
        t = X + A0 / K - 0.5f; \
        if (t > lo) lo = t; \
    } else if (K > 1e-3f) { \
        t = X + A0 / K - 0.5f; \
        if (t < hi) hi = t; \
    }
            DBE(k0, a0, x1)
            DBE(k1, a1, x2)
            DBE(k2, a2, x0)
#undef DBE
            if (lo > hi + 2 || lo > xb + 1 || hi < xa - 1) continue;
            if (lo > xs) {
                int v = ifl(lo) - 1;
                if (v > xs) xs = v;
            }
            if (hi < xe) {
                int v = -ifl(-hi) + 1;
                if (v < xe) xe = v;
            }
        }
        int x = xs;
#if defined(__SSE2__)
        for (; x <= xe && x + 3 < DBW; x += 4) {
            __m128 px = _mm_add_ps(_mm_set1_ps((float)x), ST);
            __m128 e0 = _mm_sub_ps(_mm_set1_ps(a0), _mm_mul_ps(K0, _mm_sub_ps(px, X1))),
                   e1 = _mm_sub_ps(_mm_set1_ps(a1), _mm_mul_ps(K1, _mm_sub_ps(px, X2))),
                   e2 = _mm_sub_ps(_mm_set1_ps(a2), _mm_mul_ps(K2, _mm_sub_ps(px, X0)));
            __m128 m = _mm_and_ps(_mm_or_ps(_mm_cmpgt_ps(e0, Z), _mm_and_ps(_mm_cmpeq_ps(e0, Z), E0)),
                                  _mm_and_ps(_mm_or_ps(_mm_cmpgt_ps(e1, Z), _mm_and_ps(_mm_cmpeq_ps(e1, Z), E1)),
                                             _mm_or_ps(_mm_cmpgt_ps(e2, Z), _mm_and_ps(_mm_cmpeq_ps(e2, Z), E2))));
            if (!_mm_movemask_ps(m)) continue;
            __m128 w = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_mul_ps(e0, IA), W0), _mm_mul_ps(_mm_mul_ps(e1, IA), W1)),
                                  _mm_mul_ps(_mm_mul_ps(e2, IA), W2)),
                   z = _mm_loadu_ps(zr + x);
            m = _mm_and_ps(m, _mm_cmplt_ps(z, _mm_mul_ps(w, C9)));
            if (!_mm_movemask_ps(m)) continue;
            _mm_storeu_ps(zr + x, _mm_or_ps(_mm_and_ps(m, w), _mm_andnot_ps(m, z)));
            __m128i mi = _mm_castps_si128(m), o = _mm_loadu_si128((const __m128i *)(ir + x));
            _mm_storeu_si128((__m128i *)(ir + x), _mm_or_si128(_mm_and_si128(mi, ID), _mm_andnot_si128(mi, o)));
        }
#endif
        for (; x <= xe; x++) {
            float px = x + 0.5f, e0 = a0 - k0 * (px - x1), e1 = a1 - k1 * (px - x2), e2 = a2 - k2 * (px - x0);
            if (e0 < 0 || e1 < 0 || e2 < 0 || (e0 == 0 && !tl0) || (e1 == 0 && !tl1) || (e2 == 0 && !tl2)) continue;
            float w = e0 * ia * w0 + e1 * ia * w1 + e2 * ia * w2;
            if (!(zr[x] < w * 0.9999f)) continue;
            zr[x] = w;
            ir[x] = id;
        }
    }
}

static void dbResolve(int ya, int yb) { /* 띠 하나: 화소마다 맨 앞 삼각형의 색 */
    for (int y = ya; y <= yb; y++) {
        size_t row = (size_t)y * DBW;
        const uint32_t *ir = DBI + row;
        const float *zr = DBZ + row;
        uint32_t *cr = DBC + row;
        float py = y + 0.5f;
        for (int x = 0; x < DBW;) {
            uint32_t id = ir[x];
            if (!id) {
                x++;
                continue;
            }
            const DbTri *T = &DBT_[id - 1];
            float x0 = T->x[0], y0 = T->y[0], x1 = T->x[1], y1 = T->y[1], x2 = T->x[2], y2 = T->y[2],
                  ia = 1.0f / ((x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0));
            float a0 = (x2 - x1) * (py - y1), a1 = (x0 - x2) * (py - y2), a2 = (x1 - x0) * (py - y0), k0 = y2 - y1,
                  k1 = y0 - y2, k2 = y1 - y0;
            const uint32_t *tp = NULL;
            int tw = 0, th = 0, lv = -1, nx = x;
            float gwx = 0, gwy = 0, gux = 0, guy = 0, gvx = 0, gvy = 0;
            if (T->m) {
                tp = T->m->px;
                tw = T->m->w;
                th = T->m->h;
                if (T->m->nm) { /* u · w 와 v · w 와 w 는 화면에서 곧은 식 → 그 기울기로 화소 하나가 덮는 텍스쳐 칸 수 */
                    float A0 = T->w[0] * ia, A1 = T->w[1] * ia, A2 = T->w[2] * ia, h0 = x2 - x1, h1 = x0 - x2,
                          h2 = x1 - x0;
                    gwx = -(k0 * A0 + k1 * A1 + k2 * A2);
                    gwy = h0 * A0 + h1 * A1 + h2 * A2;
                    gux = -(k0 * A0 * T->u[0] + k1 * A1 * T->u[1] + k2 * A2 * T->u[2]);
                    guy = h0 * A0 * T->u[0] + h1 * A1 * T->u[1] + h2 * A2 * T->u[2];
                    gvx = -(k0 * A0 * T->v[0] + k1 * A1 * T->v[1] + k2 * A2 * T->v[2]);
                    gvy = h0 * A0 * T->v[0] + h1 * A1 * T->v[1] + h2 * A2 * T->v[2];
                    lv = 0;
                }
            }
            for (; x < DBW && ir[x] == id; x++) {
                float px = x + 0.5f, w = zr[x], iw = ia / w, q0 = (a0 - k0 * (px - x1)) * iw * T->w[0],
                      q1 = (a1 - k1 * (px - x2)) * iw * T->w[1], q2 = (a2 - k2 * (px - x0)) * iw * T->w[2], c[4],
                      tu = 0, tv = 0;
                if (tp) {
                    tu = q0 * T->u[0] + q1 * T->u[1] + q2 * T->u[2];
                    tv = q0 * T->v[0] + q1 * T->v[1] + q2 * T->v[2];
                    /* 16 화소마다 단계 고름: 덮는 넓이의 제곱근 (n 칸 → log2 n 을 내림) */
                    if (lv >= 0 && x >= nx) {
                        nx = x + 16;
                        float ax = gux - tu * gwx, ay = guy - tu * gwy, bx = gvx - tv * gwx, by = gvy - tv * gwy,
                              ar = fabsf(ax * by - ay * bx) / (w * w) * (float)T->m->w * T->m->h;
                        int k = 0;
                        while (k < T->m->nm && ar >= 4) {
                            ar *= 0.25f;
                            k++;
                        }
                        if (k != lv || !k) {
                            tp = dbLev(T->m, k, &tw, &th);
                            lv = k;
                        }
                    }
                }
#if defined(__SSE2__)
                __m128 C = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_set1_ps(q0), _mm_loadu_ps(T->c[0])),
                                                 _mm_mul_ps(_mm_set1_ps(q1), _mm_loadu_ps(T->c[1]))),
                                      _mm_mul_ps(_mm_set1_ps(q2), _mm_loadu_ps(T->c[2])));
                if (tp) {
                    dbTexL(tp, tw, th, tu, tv, c);
                    C = _mm_mul_ps(C, _mm_loadu_ps(c));
                }
                __m128i I = _mm_cvttps_epi32(_mm_add_ps(_mm_mul_ps(C, _mm_set1_ps(255)), _mm_set1_ps(0.5f)));
                I = _mm_packs_epi32(I, I);
                cr[x] = (uint32_t)_mm_cvtsi128_si32(_mm_packus_epi16(I, I)) | 0xff000000u;
                continue;
#endif
                for (int k = 0; k < 4; k++) c[k] = q0 * T->c[0][k] + q1 * T->c[1][k] + q2 * T->c[2][k];
                if (tp) {
                    float t[4];
                    dbTexL(tp, tw, th, tu, tv, t);
                    for (int k = 0; k < 3; k++) c[k] *= t[k];
                }
                unsigned char *d = (unsigned char *)&cr[x];
                d[0] = (unsigned char)(c[0] * 255 + 0.5f);
                d[1] = (unsigned char)(c[1] * 255 + 0.5f);
                d[2] = (unsigned char)(c[2] * 255 + 0.5f);
                d[3] = 255;
            }
        }
    }
}

/* 기본 그리기 해 그림자 (opx.setShadow · GL 없음): 빛 카메라로 불투명 삼각형의 깊이 지도 (CPU · 기본 2048 ·
 *   JDH_SWSHS) → 불투명을 다 칠한 띠마다
   화소 깊이로 세계 자리 · 이웃 깊이로 면 방향을 되살려 지도와 비교 (3×3) → 색에 곱함 (GL shGL 과 같은 식) · 화면 밖
     물체는 드리우지 않음 · JDH_NOSWSHADOW=1 끔 */
static float *SWSM;
static int SWSS, SWSON;
static double swE[3], swR[3], swU[3], swF[3], swFl, swRad, swCc[3], swLd[3], swA, swK;
static int SWSTn;
/* 빛 지도 자리 (u, v, z) × 3 */
static float (*SWST)[9];
static int *SWBS, *SWBI, SWBIc, SWBn, SWBin = -1; /* 띠 (16 줄) 마다 걸치는 삼각형 목록 (JDH_NOSWBIN = 전부 훑음) */

static void swShRaster(void *cx, int i0, int i1) {
    (void)cx;
    int S = SWSS;
    for (int it = i0; it < i1; it++) {
        int ya = it * 16, yb = ya + 15;
        if (yb > S - 1) yb = S - 1;
        for (size_t q = (size_t)ya * S, qe = (size_t)(yb + 1) * S; q < qe; q++) SWSM[q] = 1e30f;
        int ta = SWBin ? SWBS[it] : 0, te = SWBin ? SWBS[it + 1] : SWSTn;
        for (int ti = ta; ti < te; ti++) {
            const float *o = SWST[SWBin ? SWBI[ti] : ti];
            float ymn = fminf(o[1], fminf(o[4], o[7])), ymx = fmaxf(o[1], fmaxf(o[4], o[7]));
            if (ymx < ya || ymn > yb + 1) continue;
            float xmn = fminf(o[0], fminf(o[3], o[6])), xmx = fmaxf(o[0], fmaxf(o[3], o[6]));
            int xa = (int)floorf(xmn), xb = (int)ceilf(xmx), y0 = (int)floorf(ymn), y1 = (int)ceilf(ymx);
            if (xa < 0) xa = 0;
            if (xb > S - 1) xb = S - 1;
            if (y0 < ya) y0 = ya;
            if (y1 > yb) y1 = yb;
            float x0 = o[0], Y0 = o[1], x1 = o[3], Y1 = o[4], x2 = o[6], Y2 = o[7],
                  ar = (x1 - x0) * (Y2 - Y0) - (Y1 - Y0) * (x2 - x0);
            if (fabsf(ar) < 1e-9f) continue;
            float ia = 1 / ar;
            /* x 로 한 칸 갈 때 늘어나는 값 */
            float d0 = -(Y2 - Y1) * ia, d1 = -(Y0 - Y2) * ia, dz = d0 * o[2] + d1 * o[5] - (d0 + d1) * o[8];
            for (int y = y0; y <= y1; y++) {
                float py = y + 0.5f;
                float *row = SWSM + (size_t)y * S;
                float px = xa + 0.5f, e0 = ((x2 - x1) * (py - Y1) - (Y2 - Y1) * (px - x1)) * ia,
                      e1 = ((x0 - x2) * (py - Y2) - (Y0 - Y2) * (px - x2)) * ia;
                int s0 = xa, s1 = xb; /* 이 줄에서 세 변 안쪽인 x 범위 */
                {
                    float lo = 0, hi = (float)(xb - xa);
                    float E[3] = {e0, e1, 1 - e0 - e1}, Dd[3] = {d0, d1, -d0 - d1};
                    for (int k = 0; k < 3; k++) {
                        if (Dd[k] > 1e-9f) {
                            float t = (-1e-4f - E[k]) / Dd[k];
                            if (t > lo) lo = t;
                        } else if (Dd[k] < -1e-9f) {
                            float t = (-1e-4f - E[k]) / Dd[k];
                            if (t < hi) hi = t;
                        } else if (E[k] < -1e-4f) {
                            lo = 1;
                            hi = 0;
                        }
                    }
                    if (lo > hi) continue;
                    s0 = xa + (int)ceilf(lo - 1e-3f);
                    s1 = xa + (int)floorf(hi + 1e-3f);
                    if (s0 < xa) s0 = xa;
                    if (s1 > xb) s1 = xb;
                }
                float z = e0 * o[2] + e1 * o[5] + (1 - e0 - e1) * o[8] + dz * (s0 - xa);
                for (int x = s0; x <= s1; x++, z += dz)
                    if (z < row[x]) row[x] = z;
            }
        }
    }
}

static void swShBuild0(void);

static void swShBuild(void) {
    swShBuild0();
    nSWOFF = 0;
}

static void swShBuild0(void) {
    SWSON = 0;
    {
        static int off = -1;
        if (off < 0) off = getenv("JDH_NOSWSHADOW") != NULL || getenv("JDH_NOSHADOW") != NULL;
        if (off || !OPX_SHADOW || GLON || MIRP || nT3B <= 0) return;
    }
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}, ll = sqrt(dot3(L, L));
    if (ll < 1e-6) return;
    for (int q = 0; q < 3; q++) L[q] /= ll;
    {
        const char *e = getenv("JDH_SWSHS");
        int S = e ? atoi(e) : 2048;
        if (S < 128) S = 128;
        if (S > 4096) S = 4096;
        if (S != SWSS) {
            SWSS = S;
            SWSM = jb_realloc(SWSM, sizeof(float) * (size_t)S * S);
        }
    }
    {
        const char *e = getenv("JDH_SHR");
        swRad = e ? atof(e) : 90;
        if (swRad < 2) swRad = 2;
    }
    int S = SWSS;
    const double D = 2000;
    double up[3] = {0, 1, 0};
    for (int q = 0; q < 3; q++) {
        swCc[q] = C3E[q] + C3F[q] * swRad * 0.7;
        swF[q] = -L[q];
        swLd[q] = L[q];
    }
    cross3(swF, up, swR);
    if (dot3(swR, swR) < 1e-8) {
        double z[3] = {0, 0, -1};
        cross3(swF, z, swR);
    }
    norm3(swR);
    cross3(swR, swF, swU);
    {
        double tx = swRad * 2 / S, cr = dot3(swCc, swR), cu = dot3(swCc, swU), dr = floor(cr / tx) * tx - cr,
               du = floor(cu / tx) * tx - cu;
        for (int q = 0; q < 3; q++) swCc[q] += swR[q] * dr + swU[q] * du;
    }
    for (int q = 0; q < 3; q++) swE[q] = swCc[q] + L[q] * D;
    swFl = S * 0.5 * D / swRad;
    swA = CAM3.amb;
    swK = ll;
    static int cap;
    SWSTn = 0;
    for (int i = 0; i < nT3B; i++) {
        const Tri3 *T = &T3B[T3O[i]];
        if (T->rt || T->fr == 2 || T->bl || T->v[0].color.a < 250 || T->v[1].color.a < 250 || T->v[2].color.a < 250)
            continue;
        if (SWSTn >= cap) {
            cap = SWSTn + 4096;
            SWST = jb_realloc(SWST, sizeof *SWST * (size_t)cap);
        }
        float *o = SWST[SWSTn];
        int ok = 1;
        for (int k = 0; k < 3; k++) {
            double cz = T->cz[k] > 1e-6f ? T->cz[k] : T->depth;
            if (cz <= 0) {
                ok = 0;
                break;
            }
            double cx = (T->v[k].position.x - C3W / 2) * cz / C3f, cy = (C3H / 2 - T->v[k].position.y) * cz / C3f, d[3];
            for (int q = 0; q < 3; q++) d[q] = C3E[q] + cx * C3R[q] + cy * C3U[q] + cz * C3F[q] - swE[q];
            double lz = dot3(d, swF);
            if (lz <= 1) {
                ok = 0;
                break;
            }
            o[k * 3] = (float)(dot3(d, swR) * swFl / lz + S * 0.5);
            o[k * 3 + 1] = (float)(S * 0.5 - dot3(d, swU) * swFl / lz);
            o[k * 3 + 2] = (float)lz;
        }
        if (ok) SWSTn++;
    }
    /* 화면 밖 물체 → 그림자 지도에만 */
    for (int i = 0; i < nSWOFF; i++) {
        const SwOff *F = &SWOFF[i];
        const Model3 *md = F->md;
        static double(*WV)[3];
        static int capWV;
        if (md->nv > capWV) {
            capWV = md->nv + 256;
            WV = jb_realloc(WV, sizeof(double) * 3 * (size_t)capWV);
        }
        for (int k = 0; k < md->nv; k++) {
            double cm[3];
            xf3(&F->xf, md->v[k][0], md->v[k][1], md->v[k][2], WV[k], cm);
        }
        for (int p = 0; p < md->np; p++) {
            const Part3 *pt = &md->p[p];
            for (int t = 0; t < pt->ntri; t++) {
                if (SWSTn >= cap) {
                    cap = SWSTn + 4096;
                    SWST = jb_realloc(SWST, sizeof *SWST * (size_t)cap);
                }
                float *o = SWST[SWSTn];
                int ok = 1;
                for (int k = 0; k < 3; k++) {
                    int vi = pt->t[t][k];
                    if (vi < 0 || vi >= md->nv) {
                        ok = 0;
                        break;
                    }
                    double d[3];
                    for (int q = 0; q < 3; q++) d[q] = WV[vi][q] - swE[q];
                    double lz = dot3(d, swF);
                    if (lz <= 1) {
                        ok = 0;
                        break;
                    }
                    o[k * 3] = (float)(dot3(d, swR) * swFl / lz + S * 0.5);
                    o[k * 3 + 1] = (float)(S * 0.5 - dot3(d, swU) * swFl / lz);
                    o[k * 3 + 2] = (float)lz;
                }
                if (ok) SWSTn++;
            }
        }
    }
    if (!SWSTn) return;
    static int tm = -1;
    if (tm < 0) tm = getenv("JDH_SWSHT") != NULL;
    double t0 = tm ? perf_now() : 0;
    if (SWBin < 0) SWBin = getenv("JDH_NOSWBIN") == NULL;
    if (SWBin) {
        int nb = (S + 15) / 16;
        if (nb + 1 > SWBn) {
            SWBn = nb + 1;
            SWBS = jb_realloc(SWBS, sizeof(int) * SWBn);
        }
        memset(SWBS, 0, sizeof(int) * (nb + 1));
        for (int t = 0; t < SWSTn; t++) {
            const float *o = SWST[t];
            float ymn = fminf(o[1], fminf(o[4], o[7])), ymx = fmaxf(o[1], fmaxf(o[4], o[7]));
            int b0 = (int)floorf(ymn) >> 4, b1 = (int)ceilf(ymx) >> 4;
            if (ymx < 0 || ymn > S) continue;
            if (b0 < 0) b0 = 0;
            if (b1 > nb - 1) b1 = nb - 1;
            for (int b = b0; b <= b1; b++) SWBS[b + 1]++;
        }
        for (int b = 0; b < nb; b++) SWBS[b + 1] += SWBS[b];
        if (SWBS[nb] > SWBIc) {
            SWBIc = SWBS[nb] + 4096;
            SWBI = jb_realloc(SWBI, sizeof(int) * SWBIc);
        }
        {
            static int *fp, fpn;
            if (nb > fpn) {
                fpn = nb;
                fp = jb_realloc(fp, sizeof(int) * fpn);
            }
            memcpy(fp, SWBS, sizeof(int) * nb);
            for (int t = 0; t < SWSTn; t++) {
                const float *o = SWST[t];
                float ymn = fminf(o[1], fminf(o[4], o[7])), ymx = fmaxf(o[1], fmaxf(o[4], o[7]));
                int b0 = (int)floorf(ymn) >> 4, b1 = (int)ceilf(ymx) >> 4;
                if (ymx < 0 || ymn > S) continue;
                if (b0 < 0) b0 = 0;
                if (b1 > nb - 1) b1 = nb - 1;
                for (int b = b0; b <= b1; b++) SWBI[fp[b]++] = t;
            }
        }
    }
    jb_pfor((S + 15) / 16, swShRaster, NULL, 1);
    if (tm) {
        static double acc;
        static int nn;
        acc += perf_now() - t0;
        if (++nn == 30) {
            fprintf(stderr, "[swsh] tris %d raster %.2f ms\n", SWSTn, acc / 30);
            acc = 0;
            nn = 0;
        }
    }
    SWSON = 1;
}
