/* render/r07_swdepth.c — 기본 그리기 깊이 버퍼 (dbDraw) · 사실적 투명 · 굴절 · 금속 합성 (dbComp · dbTrace)
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
#ifndef JB_WASM
/* 소프트웨어 깊이 버퍼 — GLManager 없이 3D 를 CPU 로 칠함: 화소마다 카메라 깊이를 비교해 가까운 것만 (먼 것부터 칠하는 차례가 틀려 벽 · 물가가 깨지던 것)
 *   원근 보정 (1/z 로 색 · UV 보간) · 텍스쳐 쌍선형 · 반투명은 정렬 차례대로 섞되 깊이를 쓰지 않음 · 같은 깊이 (안개 덧칠) 는 통과
 *   가로 띠 (8 줄) 를 번갈아 일꾼에게 — 같은 화소는 한 일꾼만 칠하므로 차례가 지켜짐 · 결과는 미리 곱한 알파 판 하나로 화면에 */
typedef struct { float x[3], y[3], w[3], c[3][4], u[3], v[3], n[3], sg, a0; int y0, y1, op, rt, bl, hv; float vn[3][2]; unsigned char bc[3]; const DbMir *m; float ior; unsigned char rl, fo; } DbTri;   /* fo = 완전히 불투명 (색 · 그림) */
static DbTri *DBT_; static int DBTcap, DBTn;
static float *DBZ; static uint32_t *DBC; static int DBW, DBH, DBcap, DBNI;
static SDL_Texture *DBTX; static int DBTXW, DBTXH;
/* 사실적 투명 (opx.setRealTransp) 화소 판: 맨 앞 앞면 (깊이 · 색 · 법선 · 흡수) + 앞면 · 뒷면 깊이 합 / 수 → 두께 = Σ뒤 − Σ앞 (+ 가려진 쪽은 불투명 깊이까지)
 *   삼각형 차례와 상관없이 더하기만 하므로 한 몸 안의 겹친 면 (물줄기 · 수면 이음새) 에 경계 · 접합부 색이 생기지 않음 */
static float *RBw, *RBn, *RFior, *HXr, *HYr, *HXb, *HYb, *HCc;   /* RB = 맨 앞 뒷면 (깊이 · 방향) · RFior = 앞면 굴절률 · H?r/b = 빨강 · 파랑이 닿은 곳 · HCc = 눈동자 흐림 */
static int DB_PLANEX = -1, DB_OLDSTEP, DB_NOHINT; static JB_TLS float DBHINT;   /* DBHINT = 왼쪽 화소의 굴절 빛이 닿은 거리 (같은 줄 이웃은 거의 같은 곳에 닿음) */ static float *RFw, *RFn, *RFsg, *RFa0, *RSF, *RSB, *RMw, *RMn, *RMsg, *RMa0; static uint32_t *RFc, *RFb, *DBC2, *RMb, *MCB; static int DBPH, DB_GLASS; static double QZT[5], QZM; static int QZN; static float *HX, *HY; static uint32_t *HEC; static int DB_MC; static uint32_t *SAT; static int SATW;   /* HX/HY = 굴절이 닿은 곳 (2 단계) · SAT = 비칠 색의 누적 합 (확대된 곳은 넓게 섞어 읽음 · 줄무늬 없앰) */   /* MCB = 맨 앞 금속의 반사까지 끝난 색 (1 단계) · DBPH 1 = 그 단계 */   /* RM* = 맨 앞 금속 (유리에 가려져도) — 유리 너머 금속의 반사 */ static float *DBZ2; static unsigned char *RNF, *RNB; static int RFcap, DB_RT;
#if defined(__SSE2__)
#include <emmintrin.h>
#endif
/* libm 을 부르지 않는 작은 셈 (화소마다 부르는 곳) */
static inline int ifl(float x) { int t = (int)x; return t > x ? t - 1 : t; }
static inline float mnf(float a, float b) { return a < b ? a : b; }
static inline float mxf(float a, float b) { return a > b ? a : b; }
static inline __attribute__((always_inline)) void dbTexL(const uint32_t *px, int tw, int th, float u, float v, float *o) {
    float fx = u * tw - 0.5f, fy = v * th - 0.5f; int x0 = ifl(fx), y0 = ifl(fy); float ax = fx - x0, ay = fy - y0;
    int x1 = x0 + 1, y1 = y0 + 1; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 < 0) x1 = 0; if (y1 < 0) y1 = 0; if (x1 >= tw) x1 = tw - 1; if (y1 >= th) y1 = th - 1; if (x0 >= tw) x0 = tw - 1; if (y0 >= th) y0 = th - 1;
    const unsigned char *p00 = (const unsigned char *)(px + (size_t)y0 * tw + x0), *p10 = (const unsigned char *)(px + (size_t)y0 * tw + x1),
        *p01 = (const unsigned char *)(px + (size_t)y1 * tw + x0), *p11 = (const unsigned char *)(px + (size_t)y1 * tw + x1);
    float w00 = (1 - ax) * (1 - ay), w10 = ax * (1 - ay), w01 = (1 - ax) * ay, w11 = ax * ay;
#if defined(__SSE2__)
    const __m128i Z = _mm_setzero_si128(); int a, b, c, d; memcpy(&a, p00, 4); memcpy(&b, p10, 4); memcpy(&c, p01, 4); memcpy(&d, p11, 4);
    #define PX4(v) _mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128(v), Z), Z))
    __m128 r = _mm_add_ps(_mm_add_ps(_mm_add_ps(_mm_mul_ps(PX4(a), _mm_set1_ps(w00)), _mm_mul_ps(PX4(b), _mm_set1_ps(w10))), _mm_mul_ps(PX4(c), _mm_set1_ps(w01))), _mm_mul_ps(PX4(d), _mm_set1_ps(w11)));
    #undef PX4
    _mm_storeu_ps(o, _mm_mul_ps(r, _mm_set1_ps(1.0f / 255)));
#else
    for (int k = 0; k < 4; k++) o[k] = (p00[k] * w00 + p10[k] * w10 + p01[k] * w01 + p11[k] * w11) * (1.0f / 255);
#endif
}
static inline __attribute__((always_inline)) void dbTex(const DbMir *m, float u, float v, float *o) { dbTexL(m->px, m->w, m->h, u, v, o); }
/* (최적화) 줄인 그림: 화소 하나에 텍스쳐 여러 칸이 들어가는 먼 면은 반씩 줄인 그림에서 읽음 — 큰 그림을 띄엄띄엄 읽느라 메모리를 기다리던 것 · 멀리서 반짝거리던 것도 줄어듦 (GPU 그리기와 같은 방식)
 *   화소마다 한 칸 이상은 남는 크기를 고름 (흐려지지 않게) · 불투명한 그림만 · 자주 바뀌는 그림 (동영상 …) 은 만들지 않음 · JDH_NOMIP=1 끔 */
static int DB_MIP = -1;
static void dbMips(void) {
    if (DB_MIP < 0) DB_MIP = getenv("JDH_NOMIP") == NULL;
    DBFR++; if (!DB_MIP) return; long left = 3L << 20;   /* 한 프레임에 만드는 양 */
    for (int i = 0; i < DBMcap && left > 0; i++) { DbMir *m = &DBM[i];
        if (!m->t || !m->px || !m->use) continue;
        m->use = 0; if (m->nm || m->opq <= 0 || m->w < 128 || m->h < 128 || DBFR - m->upd < 4) continue;
        size_t tot = 0; int n = 0; for (int k = 1; k <= DBMIPS && (m->w >> k) >= 8 && (m->h >> k) >= 8; k++) { tot += (size_t)(m->w >> k) * (m->h >> k); n = k; }
        uint32_t *o = malloc(4 * tot); if (!o) continue;
        const uint32_t *a = m->px; int aw = m->w; uint32_t *d = o;
        for (int k = 1; k <= n; k++) { int w = m->w >> k, h = m->h >> k;
            for (int y = 0; y < h; y++) { const uint32_t *p = a + (size_t)(2 * y) * aw, *q = p + aw;
                for (int x = 0; x < w; x++) { uint32_t A = p[2 * x], B = p[2 * x + 1], C = q[2 * x], D = q[2 * x + 1];   /* 넷의 평균 (두 칸씩 한 번에) */
                    uint32_t lo = (((A & 0xff00ff) + (B & 0xff00ff) + (C & 0xff00ff) + (D & 0xff00ff) + 0x20002) >> 2) & 0xff00ff, hi = ((((A >> 8) & 0xff00ff) + ((B >> 8) & 0xff00ff) + ((C >> 8) & 0xff00ff) + ((D >> 8) & 0xff00ff) + 0x20002) >> 2) & 0xff00ff;
                    d[(size_t)y * w + x] = lo | hi << 8; } }
            a = d; aw = w; d += (size_t)w * h; }
        left -= (long)m->w * m->h; m->mip = o; m->nm = (unsigned char)n; }
}
/* 줄임 단계 → 그림 */
static inline const uint32_t *dbLev(const DbMir *m, int k, int *w, int *h) { const uint32_t *p = m->mip; if (k <= 0) { *w = m->w; *h = m->h; return m->px; } for (int q = 1; q < k; q++) p += (size_t)(m->w >> q) * (m->h >> q); *w = m->w >> k; *h = m->h >> k; return p; }
static inline void dbBlend(uint32_t *px, const float *c, float a) {
    unsigned char *d = (unsigned char *)px; float ia2 = 1 - a;
    d[0] = (unsigned char)(c[0] * a * 255 + d[0] * ia2 + 0.5f); d[1] = (unsigned char)(c[1] * a * 255 + d[1] * ia2 + 0.5f);
    d[2] = (unsigned char)(c[2] * a * 255 + d[2] * ia2 + 0.5f); d[3] = (unsigned char)(a * 255 + d[3] * ia2 + 0.5f);
}
/* 단계: 1 = 불투명 · 2 = 사실적 투명 모으기 · 3 = 반투명 (투명체 앞면 뒤) · 5 = 반투명 (투명체 앞면 앞) */
static int DB_SPAN = 1;
static void dbTri(const DbTri *T, int pass, int ya, int yb, uint32_t *DBIP) {   /* DBIP = 구멍 난 그림을 칠할 때: 화소의 맨 앞 불투명 번호 */
    uint32_t me = (uint32_t)(T - DBT_) + 1;
    float x0 = T->x[0], y0 = T->y[0], x1 = T->x[1], y1 = T->y[1], x2 = T->x[2], y2 = T->y[2];
    float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0), ia = 1.0f / area;
    float xmn = mnf(x0, mnf(x1, x2)), xmx = mxf(x0, mxf(x1, x2));
    int xa = (int)floorf(xmn), xb = (int)ceilf(xmx); if (xa < 0) xa = 0; if (xb > DBW - 1) xb = DBW - 1;
    /* 위-왼쪽 규칙: 경계가 겹치는 이웃 삼각형을 두 번 칠하지 않게 (반투명 물에 줄이 생김) */
    int tl0 = (y2 - y1 < 0) || (y2 == y1 && x2 - x1 > 0), tl1 = (y0 - y2 < 0) || (y0 == y2 && x0 - x2 > 0), tl2 = (y1 - y0 < 0) || (y1 == y0 && x1 - x0 > 0);
    for (int y = ya; y <= yb; y++) {
        float py = y + 0.5f; size_t row = (size_t)y * DBW; float *zr = DBZ + row; uint32_t *cr = DBC + row;
        int xs = xa, xe = xb;
        if (DB_SPAN) {   /* 이 줄에서 세 변 안쪽인 x 범위만 (경계 판정은 아래에서 그대로 · 여유 1 칸) */
            float lo = -1e30f, hi = 1e30f; int no = 0;
            #define DBE(xi, yi, xj, yj) { float A = -((yj) - (yi)), B = ((xj) - (xi)) * (py - (yi)) - A * (xi) + A * 0.5f; \
                if (A > 1e-3f) { float t = -B / A; if (t > lo) lo = t; } else if (A < -1e-3f) { float t = -B / A; if (t < hi) hi = t; } }
            DBE(x1, y1, x2, y2) DBE(x2, y2, x0, y0) DBE(x0, y0, x1, y1)
            #undef DBE
            (void)no; if (lo > hi + 2) continue;
            if (lo > -1e6f) { if (lo > 1e6f) continue; int v = ifl(lo) - 1; if (v > xs) xs = v; }
            if (hi < 1e6f) { if (hi < -1e6f) continue; int v = -ifl(-hi) + 1; if (v < xe) xe = v; }
        }
        for (int x = xs; x <= xe; x++) {
            float px = x + 0.5f;
            float e0 = (x2 - x1) * (py - y1) - (y2 - y1) * (px - x1), e1 = (x0 - x2) * (py - y2) - (y0 - y2) * (px - x2), e2 = (x1 - x0) * (py - y0) - (y1 - y0) * (px - x0);
            if (e0 < 0 || e1 < 0 || e2 < 0) continue;
            if ((e0 == 0 && !tl0) || (e1 == 0 && !tl1) || (e2 == 0 && !tl2)) continue;
            float b0 = e0 * ia, b1 = e1 * ia, b2 = e2 * ia;
            float w = b0 * T->w[0] + b1 * T->w[1] + b2 * T->w[2];
            size_t q = row + x;
            if (DBIP && DBIP[q] > me ? zr[x] >= w * 0.9999f : w < zr[x] * 0.9999f) continue;   /* 뒤 (조금 뒤까지는 통과 = 덧칠 · 같은 면) · 차례가 뒤인 불투명이 이미 있으면 그쪽이 덧칠했을 것 */
            if (pass == 2) {
                float z = 1.0f / w;
                if (T->rt == 2) { RSB[q] += z; if (RNB[q] < 255) RNB[q]++;
                    if (w > RBw[q]) { RBw[q] = w; float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w;   /* 맨 앞 뒷면의 깊이 · 방향 (빛이 나가는 면) */
                        if (T->hv) { float ax = q0 * T->vn[0][0] + q1 * T->vn[1][0] + q2 * T->vn[2][0], ay = q0 * T->vn[0][1] + q1 * T->vn[1][1] + q2 * T->vn[2][1], az = -sqrtf(mxf(0, 1 - ax * ax - ay * ay)), l = sqrtf(ax * ax + ay * ay + az * az); RBn[q * 3] = ax / l; RBn[q * 3 + 1] = ay / l; RBn[q * 3 + 2] = az / l; }
                        else { RBn[q * 3] = T->n[0]; RBn[q * 3 + 1] = T->n[1]; RBn[q * 3 + 2] = T->n[2]; } }
                    continue; }
                if (T->sg >= 0) { RSF[q] += z; if (RNF[q] < 255) RNF[q]++; }   /* 금속 겉면은 유리 두께에 넣지 않음 (뒤에 금속이 있으면 열린 면으로 잘못 셈) */
                if (T->sg < 0 && w > RMw[q]) {   /* 맨 앞 금속 따로 (유리 뒤에 있어도) */
                    float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w; RMw[q] = w; RMsg[q] = T->sg;
                    if (T->hv) { float ax = q0 * T->vn[0][0] + q1 * T->vn[1][0] + q2 * T->vn[2][0], ay = q0 * T->vn[0][1] + q1 * T->vn[1][1] + q2 * T->vn[2][1], az = -sqrtf(mxf(0, 1 - ax * ax - ay * ay)), l = sqrtf(ax * ax + ay * ay + az * az); RMn[q * 3] = ax / l; RMn[q * 3 + 1] = ay / l; RMn[q * 3 + 2] = az / l; }
                    else { RMn[q * 3] = T->n[0]; RMn[q * 3 + 1] = T->n[1]; RMn[q * 3 + 2] = T->n[2]; }
                    unsigned char *e = (unsigned char *)&RMb[q]; e[0] = T->bc[0]; e[1] = T->bc[1]; e[2] = T->bc[2]; e[3] = 255; RMa0[q] = T->a0; }
                if (w > RFw[q]) {
                    float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w; unsigned char *d = (unsigned char *)&RFc[q];
                    for (int k = 0; k < 4; k++) { float c = q0 * T->c[0][k] + q1 * T->c[1][k] + q2 * T->c[2][k]; d[k] = (unsigned char)(mnf(1, mxf(0, c)) * 255 + 0.5f); }
                    RFw[q] = w; if (T->hv) { float ax = q0 * T->vn[0][0] + q1 * T->vn[1][0] + q2 * T->vn[2][0], ay = q0 * T->vn[0][1] + q1 * T->vn[1][1] + q2 * T->vn[2][1], az = -sqrtf(mxf(0, 1 - ax * ax - ay * ay)), l = sqrtf(ax * ax + ay * ay + az * az); RFn[q * 3] = ax / l; RFn[q * 3 + 1] = ay / l; RFn[q * 3 + 2] = az / l; } else { RFn[q * 3] = T->n[0]; RFn[q * 3 + 1] = T->n[1]; RFn[q * 3 + 2] = T->n[2]; } RFsg[q] = T->sg; RFa0[q] = T->a0; RFior[q] = T->ior; { unsigned char *e = (unsigned char *)&RFb[q]; e[0] = T->bc[0]; e[1] = T->bc[1]; e[2] = T->bc[2]; e[3] = 255; }
                }
                continue;
            }
            if (pass == 3 && DB_RT && RFw[q] > 0 && w >= RFw[q]) continue;
            if (pass == 5 && !(RFw[q] > 0 && w >= RFw[q])) continue;
            float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w, c[4];
            for (int k = 0; k < 4; k++) c[k] = q0 * T->c[0][k] + q1 * T->c[1][k] + q2 * T->c[2][k];
            if (T->m) { float t[4]; dbTex(T->m, q0 * T->u[0] + q1 * T->u[1] + q2 * T->u[2], q0 * T->v[0] + q1 * T->v[1] + q2 * T->v[2], t); for (int k = 0; k < 4; k++) c[k] *= t[k]; }
            float a = c[3]; if (a <= 0.002f) continue;
            if (a > 1) a = 1;
            if (T->bl) { unsigned char *d = (unsigned char *)&cr[x]; float D[3], S[3], R[3]; for (int k = 0; k < 3; k++) { D[k] = d[k] / 255.0f; S[k] = mnf(1, mxf(0, c[k])); }   /* 섞기 방식 (setBlendMode) — GL 과 같은 식 */
                float ld = 0.299f * D[0] + 0.587f * D[1] + 0.114f * D[2], ls = 0.299f * S[0] + 0.587f * S[1] + 0.114f * S[2];
                for (int k = 0; k < 3; k++) { float r;
                    switch (T->bl) { case 1: r = D[k] + S[k] * a; break; case 2: r = D[k] * (1 - a + S[k] * a); break; case 3: r = D[k] + S[k] * a * (1 - D[k]); break; case 5: r = D[k] - S[k] * a; break;
                        case 4: r = D[k] < 0.5f ? 2 * D[k] * S[k] : 1 - 2 * (1 - D[k]) * (1 - S[k]); r = D[k] + (mnf(1, mxf(0, r)) - D[k]) * a; break;
                        case 6: r = S[k] + ld - ls; r = D[k] + (mnf(1, mxf(0, r)) - D[k]) * a; break;
                        default: r = D[k] + ls - ld; r = D[k] + (mnf(1, mxf(0, r)) - D[k]) * a; break; }
                    R[k] = r; }
                for (int k = 0; k < 3; k++) { int v = (int)(mnf(1, mxf(0, R[k])) * 255 + 0.5f); d[k] = (unsigned char)v; } continue; }
            dbBlend(&cr[x], c, a);
            if (T->op && a >= 0.5f) { zr[x] = w; if (DBIP) DBIP[q] = me; }
        }
    }
}
static int DB_PASS; static float DB_SX;
/* 완전히 불투명한 삼각형 (T->fo): 먼저 화소마다 깊이와 맨 앞 삼각형 번호 (DBI) 만 네 칸씩 — 색은 다 끝난 뒤 보이는 것만 한 번 (dbResolve)
 *   통과 규칙 · 식은 dbTri 와 같아 그림이 같음 · JDH_NODEFER=1 = 차례대로 모두 칠함 */
static uint32_t *DBI; static int DBIcap, DB_DEFER = 1;
/* (최적화) 가까운 것부터 칠하고, 8×8 칸마다 가장 먼 깊이 (HZM) 를 두어 그보다 뒤인 삼각형은 화소를 보지 않고 버림 — 칸은 띠 (8 줄) 안이라 한 일꾼만 만짐
 *   차례를 거꾸로 돌므로 통과 규칙도 뒤집음: 뒤 차례가 앞을 이기던 식 (w ≥ z × 0.9999) 의 반대일 때만 씀 → 그림이 같음 */
typedef struct { int y0, y1; unsigned char k, r; } DbK; static DbK *DBK;   /* k: 0 = 버림 · 1 = 완전히 불투명 · 2 = 구멍 난 불투명 · 3 = 반투명 — 큰 구조체를 읽지 않고 고르는 표 */
static float *HZM; static unsigned char *HZD; static int HZW, HZcap;   /* HZD = 1: 칸에 새로 칠함 → 볼 때 다시 셈 */
static float hzTile(int tx, int band) {
    size_t q = (size_t)band * HZW + tx; if (!HZD[q]) return HZM[q];
    int xa = tx << 3, xb = xa + 8, ya = band << 3, yb = ya + 8; if (xb > DBW) xb = DBW; if (yb > DBH) yb = DBH; float mn = 1e30f; HZD[q] = 0;
    for (int y = ya; y < yb && mn > 0; y++) { const float *z = DBZ + (size_t)y * DBW; int x = xa;
#if defined(__SSE2__)
        if (xb - xa == 8) { __m128 m = _mm_min_ps(_mm_loadu_ps(z + xa), _mm_loadu_ps(z + xa + 4)); m = _mm_min_ps(m, _mm_movehl_ps(m, m)); m = _mm_min_ss(m, _mm_shuffle_ps(m, m, 1)); float v = _mm_cvtss_f32(m); if (v < mn) mn = v; x = xb; }
#endif
        for (; x < xb; x++) if (z[x] < mn) mn = z[x]; }
    return HZM[q] = mn;
}
static void dbTriId(const DbTri *T, uint32_t id, int ya, int yb) {
    float x0 = T->x[0], y0 = T->y[0], x1 = T->x[1], y1 = T->y[1], x2 = T->x[2], y2 = T->y[2], ia = 1.0f / ((x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0));
    float xmn = mnf(x0, mnf(x1, x2)), xmx = mxf(x0, mxf(x1, x2)); if (xmx < 0 || xmn > DBW) return;
    int xa = xmn < 0 ? 0 : (int)xmn, xb = xmx > DBW - 1 ? DBW - 1 : -ifl(-xmx); if (xb > DBW - 1) xb = DBW - 1;
    if (xa > xb) return;
    { int t0 = xa >> 3, t1 = xb >> 3, band = ya >> 3; size_t q = (size_t)band * HZW;
      if (t1 - t0 < 6) { float wm = mxf(T->w[0], mxf(T->w[1], T->w[2])); int t = t0; while (t <= t1 && hzTile(t, band) >= wm) t++; if (t > t1) return; }
      for (int t = t0; t <= t1; t++) HZD[q + t] = 1; }
    int tl0 = (y2 - y1 < 0) || (y2 == y1 && x2 - x1 > 0), tl1 = (y0 - y2 < 0) || (y0 == y2 && x0 - x2 > 0), tl2 = (y1 - y0 < 0) || (y1 == y0 && x1 - x0 > 0);
    float k0 = y2 - y1, k1 = y0 - y2, k2 = y1 - y0, w0 = T->w[0], w1 = T->w[1], w2 = T->w[2];
#if defined(__SSE2__)
    const __m128 K0 = _mm_set1_ps(k0), K1 = _mm_set1_ps(k1), K2 = _mm_set1_ps(k2), X0 = _mm_set1_ps(x0), X1 = _mm_set1_ps(x1), X2 = _mm_set1_ps(x2), IA = _mm_set1_ps(ia), W0 = _mm_set1_ps(w0), W1 = _mm_set1_ps(w1), W2 = _mm_set1_ps(w2), Z = _mm_setzero_ps(), C9 = _mm_set1_ps(0.9999f), ST = _mm_set_ps(3.5f, 2.5f, 1.5f, 0.5f);
    const __m128 E0 = _mm_castsi128_ps(_mm_set1_epi32(tl0 ? -1 : 0)), E1 = _mm_castsi128_ps(_mm_set1_epi32(tl1 ? -1 : 0)), E2 = _mm_castsi128_ps(_mm_set1_epi32(tl2 ? -1 : 0)); const __m128i ID = _mm_set1_epi32((int)id);
#endif
    for (int y = ya; y <= yb; y++) {
        float py = y + 0.5f; float *zr = DBZ + (size_t)y * DBW; uint32_t *ir = DBI + (size_t)y * DBW; int xs = xa, xe = xb;
        float a0 = (x2 - x1) * (py - y1), a1 = (x0 - x2) * (py - y2), a2 = (x1 - x0) * (py - y0);
        if (xb - xa > 3) {   /* 이 줄에서 세 변 안쪽인 범위 (여유 1 칸 · 경계 판정은 아래에서 그대로) */
            float lo = -1e6f, hi = 1e6f, t;
            #define DBE(K, A0, X) if (K < -1e-3f) { t = X + A0 / K - 0.5f; if (t > lo) lo = t; } else if (K > 1e-3f) { t = X + A0 / K - 0.5f; if (t < hi) hi = t; }
            DBE(k0, a0, x1) DBE(k1, a1, x2) DBE(k2, a2, x0)
            #undef DBE
            if (lo > hi + 2 || lo > xb + 1 || hi < xa - 1) continue;
            if (lo > xs) { int v = ifl(lo) - 1; if (v > xs) xs = v; } if (hi < xe) { int v = -ifl(-hi) + 1; if (v < xe) xe = v; }
        }
        int x = xs;
#if defined(__SSE2__)
        for (; x <= xe && x + 3 < DBW; x += 4) {
            __m128 px = _mm_add_ps(_mm_set1_ps((float)x), ST);
            __m128 e0 = _mm_sub_ps(_mm_set1_ps(a0), _mm_mul_ps(K0, _mm_sub_ps(px, X1))), e1 = _mm_sub_ps(_mm_set1_ps(a1), _mm_mul_ps(K1, _mm_sub_ps(px, X2))), e2 = _mm_sub_ps(_mm_set1_ps(a2), _mm_mul_ps(K2, _mm_sub_ps(px, X0)));
            __m128 m = _mm_and_ps(_mm_or_ps(_mm_cmpgt_ps(e0, Z), _mm_and_ps(_mm_cmpeq_ps(e0, Z), E0)), _mm_and_ps(_mm_or_ps(_mm_cmpgt_ps(e1, Z), _mm_and_ps(_mm_cmpeq_ps(e1, Z), E1)), _mm_or_ps(_mm_cmpgt_ps(e2, Z), _mm_and_ps(_mm_cmpeq_ps(e2, Z), E2))));
            if (!_mm_movemask_ps(m)) continue;
            __m128 w = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_mul_ps(e0, IA), W0), _mm_mul_ps(_mm_mul_ps(e1, IA), W1)), _mm_mul_ps(_mm_mul_ps(e2, IA), W2)), z = _mm_loadu_ps(zr + x);
            m = _mm_and_ps(m, _mm_cmplt_ps(z, _mm_mul_ps(w, C9))); if (!_mm_movemask_ps(m)) continue;
            _mm_storeu_ps(zr + x, _mm_or_ps(_mm_and_ps(m, w), _mm_andnot_ps(m, z)));
            __m128i mi = _mm_castps_si128(m), o = _mm_loadu_si128((const __m128i *)(ir + x)); _mm_storeu_si128((__m128i *)(ir + x), _mm_or_si128(_mm_and_si128(mi, ID), _mm_andnot_si128(mi, o)));
        }
#endif
        for (; x <= xe; x++) {
            float px = x + 0.5f, e0 = a0 - k0 * (px - x1), e1 = a1 - k1 * (px - x2), e2 = a2 - k2 * (px - x0);
            if (e0 < 0 || e1 < 0 || e2 < 0 || (e0 == 0 && !tl0) || (e1 == 0 && !tl1) || (e2 == 0 && !tl2)) continue;
            float w = e0 * ia * w0 + e1 * ia * w1 + e2 * ia * w2; if (!(zr[x] < w * 0.9999f)) continue;
            zr[x] = w; ir[x] = id;
        }
    }
}
static void dbResolve(int ya, int yb) {   /* 띠 하나: 화소마다 맨 앞 삼각형의 색 */
    for (int y = ya; y <= yb; y++) { size_t row = (size_t)y * DBW; const uint32_t *ir = DBI + row; const float *zr = DBZ + row; uint32_t *cr = DBC + row; float py = y + 0.5f;
        for (int x = 0; x < DBW; ) { uint32_t id = ir[x]; if (!id) { x++; continue; }
            const DbTri *T = &DBT_[id - 1]; float x0 = T->x[0], y0 = T->y[0], x1 = T->x[1], y1 = T->y[1], x2 = T->x[2], y2 = T->y[2], ia = 1.0f / ((x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0));
            float a0 = (x2 - x1) * (py - y1), a1 = (x0 - x2) * (py - y2), a2 = (x1 - x0) * (py - y0), k0 = y2 - y1, k1 = y0 - y2, k2 = y1 - y0;
            const uint32_t *tp = NULL; int tw = 0, th = 0, lv = -1, nx = x; float gwx = 0, gwy = 0, gux = 0, guy = 0, gvx = 0, gvy = 0;
            if (T->m) { tp = T->m->px; tw = T->m->w; th = T->m->h;
                if (T->m->nm) {   /* u · w 와 v · w 와 w 는 화면에서 곧은 식 → 그 기울기로 화소 하나가 덮는 텍스쳐 칸 수 */
                    float A0 = T->w[0] * ia, A1 = T->w[1] * ia, A2 = T->w[2] * ia, h0 = x2 - x1, h1 = x0 - x2, h2 = x1 - x0;
                    gwx = -(k0 * A0 + k1 * A1 + k2 * A2); gwy = h0 * A0 + h1 * A1 + h2 * A2; gux = -(k0 * A0 * T->u[0] + k1 * A1 * T->u[1] + k2 * A2 * T->u[2]); guy = h0 * A0 * T->u[0] + h1 * A1 * T->u[1] + h2 * A2 * T->u[2];
                    gvx = -(k0 * A0 * T->v[0] + k1 * A1 * T->v[1] + k2 * A2 * T->v[2]); gvy = h0 * A0 * T->v[0] + h1 * A1 * T->v[1] + h2 * A2 * T->v[2]; lv = 0; } }
            for (; x < DBW && ir[x] == id; x++) {
                float px = x + 0.5f, w = zr[x], iw = ia / w, q0 = (a0 - k0 * (px - x1)) * iw * T->w[0], q1 = (a1 - k1 * (px - x2)) * iw * T->w[1], q2 = (a2 - k2 * (px - x0)) * iw * T->w[2], c[4], tu = 0, tv = 0;
                if (tp) { tu = q0 * T->u[0] + q1 * T->u[1] + q2 * T->u[2]; tv = q0 * T->v[0] + q1 * T->v[1] + q2 * T->v[2];
                    if (lv >= 0 && x >= nx) { nx = x + 16;   /* 16 화소마다 단계 고름: 덮는 넓이의 제곱근 (n 칸 → log2 n 을 내림) */
                        float ax = gux - tu * gwx, ay = guy - tu * gwy, bx = gvx - tv * gwx, by = gvy - tv * gwy, ar = fabsf(ax * by - ay * bx) / (w * w) * (float)T->m->w * T->m->h; int k = 0;
                        while (k < T->m->nm && ar >= 4) { ar *= 0.25f; k++; }
                        if (k != lv || !k) { tp = dbLev(T->m, k, &tw, &th); lv = k; } } }
#if defined(__SSE2__)
                __m128 C = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_set1_ps(q0), _mm_loadu_ps(T->c[0])), _mm_mul_ps(_mm_set1_ps(q1), _mm_loadu_ps(T->c[1]))), _mm_mul_ps(_mm_set1_ps(q2), _mm_loadu_ps(T->c[2])));
                if (tp) { dbTexL(tp, tw, th, tu, tv, c); C = _mm_mul_ps(C, _mm_loadu_ps(c)); }
                __m128i I = _mm_cvttps_epi32(_mm_add_ps(_mm_mul_ps(C, _mm_set1_ps(255)), _mm_set1_ps(0.5f))); I = _mm_packs_epi32(I, I); cr[x] = (uint32_t)_mm_cvtsi128_si32(_mm_packus_epi16(I, I)) | 0xff000000u;
                continue;
#endif
                for (int k = 0; k < 4; k++) c[k] = q0 * T->c[0][k] + q1 * T->c[1][k] + q2 * T->c[2][k];
                if (tp) { float t[4]; dbTexL(tp, tw, th, tu, tv, t); for (int k = 0; k < 3; k++) c[k] *= t[k]; }
                unsigned char *d = (unsigned char *)&cr[x]; d[0] = (unsigned char)(c[0] * 255 + 0.5f); d[1] = (unsigned char)(c[1] * 255 + 0.5f); d[2] = (unsigned char)(c[2] * 255 + 0.5f); d[3] = 255;
            } } }
}
/* 기본 그리기 해 그림자 (opx.setShadow · GL 없음): 빛 카메라로 불투명 삼각형의 깊이 지도 (CPU · 기본 2048 · JDH_SWSHS) → 불투명을 다 칠한 띠마다
   화소 깊이로 세계 자리 · 이웃 깊이로 면 방향을 되살려 지도와 비교 (3×3) → 색에 곱함 (GL shGL 과 같은 식) · 화면 밖 물체는 드리우지 않음 · JDH_NOSWSHADOW=1 끔 */
static float *SWSM; static int SWSS, SWSON; static double swE[3], swR[3], swU[3], swF[3], swFl, swRad, swCc[3], swLd[3], swA, swK; static int SWSTn;
static float (*SWST)[9]; static int *SWBS, *SWBI, SWBIc, SWBn, SWBin = -1;   /* 띠 (16 줄) 마다 걸치는 삼각형 목록 (JDH_NOSWBIN = 전부 훑음) */   /* 빛 지도 자리 (u, v, z) × 3 */
static void swShRaster(void *cx, int i0, int i1) {
    (void)cx; int S = SWSS;
    for (int it = i0; it < i1; it++) { int ya = it * 16, yb = ya + 15; if (yb > S - 1) yb = S - 1;
        for (size_t q = (size_t)ya * S, qe = (size_t)(yb + 1) * S; q < qe; q++) SWSM[q] = 1e30f;
        int ta = SWBin ? SWBS[it] : 0, te = SWBin ? SWBS[it + 1] : SWSTn;
        for (int ti = ta; ti < te; ti++) { const float *o = SWST[SWBin ? SWBI[ti] : ti];
            float ymn = fminf(o[1], fminf(o[4], o[7])), ymx = fmaxf(o[1], fmaxf(o[4], o[7])); if (ymx < ya || ymn > yb + 1) continue;
            float xmn = fminf(o[0], fminf(o[3], o[6])), xmx = fmaxf(o[0], fmaxf(o[3], o[6]));
            int xa = (int)floorf(xmn), xb = (int)ceilf(xmx), y0 = (int)floorf(ymn), y1 = (int)ceilf(ymx); if (xa < 0) xa = 0; if (xb > S - 1) xb = S - 1; if (y0 < ya) y0 = ya; if (y1 > yb) y1 = yb;
            float x0 = o[0], Y0 = o[1], x1 = o[3], Y1 = o[4], x2 = o[6], Y2 = o[7], ar = (x1 - x0) * (Y2 - Y0) - (Y1 - Y0) * (x2 - x0); if (fabsf(ar) < 1e-9f) continue; float ia = 1 / ar;
            float d0 = -(Y2 - Y1) * ia, d1 = -(Y0 - Y2) * ia, dz = d0 * o[2] + d1 * o[5] - (d0 + d1) * o[8];   /* x 로 한 칸 갈 때 늘어나는 값 */
            for (int y = y0; y <= y1; y++) { float py = y + 0.5f; float *row = SWSM + (size_t)y * S;
                float px = xa + 0.5f, e0 = ((x2 - x1) * (py - Y1) - (Y2 - Y1) * (px - x1)) * ia, e1 = ((x0 - x2) * (py - Y2) - (Y0 - Y2) * (px - x2)) * ia;
                int s0 = xa, s1 = xb;   /* 이 줄에서 세 변 안쪽인 x 범위 */
                { float lo = 0, hi = (float)(xb - xa); float E[3] = {e0, e1, 1 - e0 - e1}, Dd[3] = {d0, d1, -d0 - d1};
                  for (int k = 0; k < 3; k++) { if (Dd[k] > 1e-9f) { float t = (-1e-4f - E[k]) / Dd[k]; if (t > lo) lo = t; } else if (Dd[k] < -1e-9f) { float t = (-1e-4f - E[k]) / Dd[k]; if (t < hi) hi = t; } else if (E[k] < -1e-4f) { lo = 1; hi = 0; } }
                  if (lo > hi) continue; s0 = xa + (int)ceilf(lo - 1e-3f); s1 = xa + (int)floorf(hi + 1e-3f); if (s0 < xa) s0 = xa; if (s1 > xb) s1 = xb; }
                float z = e0 * o[2] + e1 * o[5] + (1 - e0 - e1) * o[8] + dz * (s0 - xa);
                for (int x = s0; x <= s1; x++, z += dz) if (z < row[x]) row[x] = z; } } }
}
static void swShBuild0(void);
static void swShBuild(void) { swShBuild0(); nSWOFF = 0; }
static void swShBuild0(void) {
    SWSON = 0;
    { static int off = -1; if (off < 0) off = getenv("JDH_NOSWSHADOW") != NULL || getenv("JDH_NOSHADOW") != NULL; if (off || !OPX_SHADOW || GLON || MIRP || nT3B <= 0) return; }
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}, ll = sqrt(dot3(L, L)); if (ll < 1e-6) return; for (int q = 0; q < 3; q++) L[q] /= ll;
    { const char *e = getenv("JDH_SWSHS"); int S = e ? atoi(e) : 2048; if (S < 128) S = 128; if (S > 4096) S = 4096; if (S != SWSS) { SWSS = S; SWSM = jb_realloc(SWSM, sizeof(float) * (size_t)S * S); } }
    { const char *e = getenv("JDH_SHR"); swRad = e ? atof(e) : 90; if (swRad < 2) swRad = 2; }
    int S = SWSS; const double D = 2000; double up[3] = {0, 1, 0};
    for (int q = 0; q < 3; q++) { swCc[q] = C3E[q] + C3F[q] * swRad * 0.7; swF[q] = -L[q]; swLd[q] = L[q]; }
    cross3(swF, up, swR); if (dot3(swR, swR) < 1e-8) { double z[3] = {0, 0, -1}; cross3(swF, z, swR); } norm3(swR); cross3(swR, swF, swU);
    { double tx = swRad * 2 / S, cr = dot3(swCc, swR), cu = dot3(swCc, swU), dr = floor(cr / tx) * tx - cr, du = floor(cu / tx) * tx - cu; for (int q = 0; q < 3; q++) swCc[q] += swR[q] * dr + swU[q] * du; }
    for (int q = 0; q < 3; q++) swE[q] = swCc[q] + L[q] * D;
    swFl = S * 0.5 * D / swRad; swA = CAM3.amb; swK = ll;
    static int cap; SWSTn = 0;
    for (int i = 0; i < nT3B; i++) { const Tri3 *T = &T3B[T3O[i]];
        if (T->rt || T->fr == 2 || T->bl || T->v[0].color.a < 250 || T->v[1].color.a < 250 || T->v[2].color.a < 250) continue;
        if (SWSTn >= cap) { cap = SWSTn + 4096; SWST = jb_realloc(SWST, sizeof *SWST * (size_t)cap); }
        float *o = SWST[SWSTn]; int ok = 1;
        for (int k = 0; k < 3; k++) { double cz = T->cz[k] > 1e-6f ? T->cz[k] : T->depth; if (cz <= 0) { ok = 0; break; }
            double cx = (T->v[k].position.x - C3W / 2) * cz / C3f, cy = (C3H / 2 - T->v[k].position.y) * cz / C3f, d[3];
            for (int q = 0; q < 3; q++) d[q] = C3E[q] + cx * C3R[q] + cy * C3U[q] + cz * C3F[q] - swE[q];
            double lz = dot3(d, swF); if (lz <= 1) { ok = 0; break; }
            o[k * 3] = (float)(dot3(d, swR) * swFl / lz + S * 0.5); o[k * 3 + 1] = (float)(S * 0.5 - dot3(d, swU) * swFl / lz); o[k * 3 + 2] = (float)lz; }
        if (ok) SWSTn++; }
    for (int i = 0; i < nSWOFF; i++) { const SwOff *F = &SWOFF[i]; const Model3 *md = F->md; static double (*WV)[3]; static int capWV;   /* 화면 밖 물체 → 그림자 지도에만 */
        if (md->nv > capWV) { capWV = md->nv + 256; WV = jb_realloc(WV, sizeof(double) * 3 * (size_t)capWV); }
        for (int k = 0; k < md->nv; k++) { double cm[3]; xf3(&F->xf, md->v[k][0], md->v[k][1], md->v[k][2], WV[k], cm); }
        for (int p = 0; p < md->np; p++) { const Part3 *pt = &md->p[p]; for (int t = 0; t < pt->ntri; t++) {
            if (SWSTn >= cap) { cap = SWSTn + 4096; SWST = jb_realloc(SWST, sizeof *SWST * (size_t)cap); }
            float *o = SWST[SWSTn]; int ok = 1;
            for (int k = 0; k < 3; k++) { int vi = pt->t[t][k]; if (vi < 0 || vi >= md->nv) { ok = 0; break; } double d[3]; for (int q = 0; q < 3; q++) d[q] = WV[vi][q] - swE[q];
                double lz = dot3(d, swF); if (lz <= 1) { ok = 0; break; }
                o[k * 3] = (float)(dot3(d, swR) * swFl / lz + S * 0.5); o[k * 3 + 1] = (float)(S * 0.5 - dot3(d, swU) * swFl / lz); o[k * 3 + 2] = (float)lz; }
            if (ok) SWSTn++; } } }
    if (!SWSTn) return;
    static int tm = -1; if (tm < 0) tm = getenv("JDH_SWSHT") != NULL; double t0 = tm ? perf_now() : 0;
    if (SWBin < 0) SWBin = getenv("JDH_NOSWBIN") == NULL;
    if (SWBin) { int nb = (S + 15) / 16; if (nb + 1 > SWBn) { SWBn = nb + 1; SWBS = jb_realloc(SWBS, sizeof(int) * SWBn); } memset(SWBS, 0, sizeof(int) * (nb + 1));
        for (int t = 0; t < SWSTn; t++) { const float *o = SWST[t]; float ymn = fminf(o[1], fminf(o[4], o[7])), ymx = fmaxf(o[1], fmaxf(o[4], o[7]));
            int b0 = (int)floorf(ymn) >> 4, b1 = (int)ceilf(ymx) >> 4; if (ymx < 0 || ymn > S) continue; if (b0 < 0) b0 = 0; if (b1 > nb - 1) b1 = nb - 1; for (int b = b0; b <= b1; b++) SWBS[b + 1]++; }
        for (int b = 0; b < nb; b++) SWBS[b + 1] += SWBS[b];
        if (SWBS[nb] > SWBIc) { SWBIc = SWBS[nb] + 4096; SWBI = jb_realloc(SWBI, sizeof(int) * SWBIc); }
        { static int *fp, fpn; if (nb > fpn) { fpn = nb; fp = jb_realloc(fp, sizeof(int) * fpn); } memcpy(fp, SWBS, sizeof(int) * nb);
          for (int t = 0; t < SWSTn; t++) { const float *o = SWST[t]; float ymn = fminf(o[1], fminf(o[4], o[7])), ymx = fmaxf(o[1], fmaxf(o[4], o[7]));
              int b0 = (int)floorf(ymn) >> 4, b1 = (int)ceilf(ymx) >> 4; if (ymx < 0 || ymn > S) continue; if (b0 < 0) b0 = 0; if (b1 > nb - 1) b1 = nb - 1; for (int b = b0; b <= b1; b++) SWBI[fp[b]++] = t; } } }
    jb_pfor((S + 15) / 16, swShRaster, NULL, 1);
    if (tm) { static double acc; static int nn; acc += perf_now() - t0; if (++nn == 30) { fprintf(stderr, "[swsh] tris %d raster %.2f ms\n", SWSTn, acc / 30); acc = 0; nn = 0; } }
    SWSON = 1;
}
static inline double swShVP(int x, int y, double sx, double *P) {   /* 화면 화소 → 카메라 공간 자리 (0 = 빈 곳) */
    float w = DBZ[(size_t)y * DBW + x]; if (w <= 0) return 0; double z = 1.0 / w;
    P[0] = ((x + 0.5) / sx - C3W / 2) * z / C3f; P[1] = (C3H / 2 - (y + 0.5) / sx) * z / C3f; P[2] = z; return z;
}
static float SWCL[17]; static int SWCLON;   /* 구름 그림자 (clParams 와 같은 값) */
static void swClRows(int ya, int yb) {
    Img *im = clImg; if (!im || !im->px) return; double sx = DB_SX > 0 ? DB_SX : 1, h = SWCL[4], T = SWCL[5], K = SWCL[6], R = SWCL[7], L[3] = {SWCL[8], SWCL[9], SWCL[10]}, o0 = SWCL[11], o1 = SWCL[12];
    int iw = im->w, ih = im->h; const unsigned char *px = (const unsigned char *)im->px;
    for (int y = ya; y <= yb; y++) for (int x = 0; x < DBW; x++) { double P[3]; if (!swShVP(x, y, sx, P)) continue;
        double W[3]; for (int q = 0; q < 3; q++) W[q] = C3E[q] + C3R[q] * P[0] + C3U[q] * P[1] + C3F[q] * P[2];
        double hx = W[0] - C3E[0], hz = W[2] - C3E[2], hd = sqrt(hx * hx + hz * hz), fd = hd <= 0.45 * R ? 1 : hd >= R ? 0 : 1 - (hd - 0.45 * R) / (0.55 * R); if (fd <= 0) continue; fd = fd * fd * (3 - 2 * fd);
        double t = (h - W[1]) / L[1]; if (t < 0) continue;
        double u = ((W[0] + L[0] * t) / T + o0) * iw - 0.5, v = ((W[2] + L[2] * t) / T + o1) * ih - 0.5; u -= floor(u / iw) * iw; v -= floor(v / ih) * ih;
        int i0 = (int)u, j0 = (int)v; double ax = u - i0, ay = v - j0; int i1 = (i0 + 1) % iw, j1 = (j0 + 1) % ih;
        double a = ((px[((size_t)j0 * iw + i0) * 4 + 3] * (1 - ax) + px[((size_t)j0 * iw + i1) * 4 + 3] * ax) * (1 - ay) + (px[((size_t)j1 * iw + i0) * 4 + 3] * (1 - ax) + px[((size_t)j1 * iw + i1) * 4 + 3] * ax) * ay) / 255.0;
        double f = 1 - K * a * fd; if (f >= 0.999) continue;
        unsigned char *c = (unsigned char *)&DBC[(size_t)y * DBW + x]; for (int q = 0; q < 3; q++) c[q] = (unsigned char)(c[q] * f + 0.5); }
}
static void swShRows(int ya, int yb) {
    int S = SWSS; double sx = DB_SX > 0 ? DB_SX : 1, tx = swRad * 2 / S;
    for (int y = ya; y <= yb; y++) for (int x = 0; x < DBW; x++) { double P[3]; if (!swShVP(x, y, sx, P)) continue;
        double A[3], B[3], a1[3], a2[3], d[3], n[3]; int ha = x + 1 < DBW && swShVP(x + 1, y, sx, A), hb = x > 0 && swShVP(x - 1, y, sx, B);
        if (ha && hb) { if (fabs(A[2] - P[2]) < fabs(P[2] - B[2])) for (int q = 0; q < 3; q++) a1[q] = A[q] - P[q]; else for (int q = 0; q < 3; q++) a1[q] = P[q] - B[q]; }
        else if (ha) for (int q = 0; q < 3; q++) a1[q] = A[q] - P[q]; else if (hb) for (int q = 0; q < 3; q++) a1[q] = P[q] - B[q]; else continue;
        ha = y + 1 <= yb && swShVP(x, y + 1, sx, A); hb = y - 1 >= ya && swShVP(x, y - 1, sx, B);
        if (ha && hb) { if (fabs(A[2] - P[2]) < fabs(P[2] - B[2])) for (int q = 0; q < 3; q++) a2[q] = P[q] - A[q]; else for (int q = 0; q < 3; q++) a2[q] = B[q] - P[q]; }
        else if (ha) for (int q = 0; q < 3; q++) a2[q] = P[q] - A[q]; else if (hb) for (int q = 0; q < 3; q++) a2[q] = B[q] - P[q];
        else { if (y + 1 < DBH && swShVP(x, y + 1, sx, A)) for (int q = 0; q < 3; q++) a2[q] = P[q] - A[q]; else if (y > 0 && swShVP(x, y - 1, sx, B)) for (int q = 0; q < 3; q++) a2[q] = B[q] - P[q]; else continue; }
        cross3(a1, a2, n); double nl_ = sqrt(dot3(n, n)); if (nl_ < 1e-12) continue; for (int q = 0; q < 3; q++) n[q] /= nl_; if (dot3(n, P) > 0) for (int q = 0; q < 3; q++) n[q] = -n[q];
        double W[3], N[3]; for (int q = 0; q < 3; q++) { W[q] = C3E[q] + C3R[q] * P[0] + C3U[q] * P[1] + C3F[q] * P[2]; N[q] = C3R[q] * n[0] + C3U[q] * n[1] + C3F[q] * n[2]; }
        double nl = dot3(N, swLd); if (nl <= 0) continue;
        double hd[3]; for (int q = 0; q < 3; q++) hd[q] = W[q] - swCc[q]; double hl = dot3(hd, swLd), h2[3]; for (int q = 0; q < 3; q++) h2[q] = hd[q] - swLd[q] * hl;
        double ed = sqrt(dot3(h2, h2)) / swRad; ed = ed <= 0.75 ? 0 : ed >= 1 ? 1 : (ed - 0.75) / 0.25; ed = ed * ed * (3 - 2 * ed); if (ed >= 1) continue;
        for (int q = 0; q < 3; q++) d[q] = W[q] - swE[q]; double cz = dot3(d, swF); if (cz <= 1) continue;
        double u = dot3(d, swR) * swFl / cz + S * 0.5 - 0.5, v = S * 0.5 - dot3(d, swU) * swFl / cz - 0.5; int iu = (int)floor(u), iv = (int)floor(v); double ax = u - iu, ay = v - iv;
        if (iu < 1 || iv < 1 || iu >= S - 2 || iv >= S - 2) continue;
        double tn = sqrt(fmax(0, 1 - nl * nl)) / fmax(nl, 0.05), b = tx * (1.5 + fmin(tn, 8.0) * 1.2), vis = 0, wx[4] = {1 - ax, 1, 1, ax}, wy[4] = {1 - ay, 1, 1, ay};
        for (int j = 0; j < 4; j++) { const float *r = SWSM + (size_t)(iv - 1 + j) * S + iu - 1; double sr = 0; for (int i = 0; i < 4; i++) if (cz - b <= r[i]) sr += wx[i]; vis += sr * wy[j]; }   /* 3×3 쌍선형 (가장자리 계단 없이) */
        vis = vis / 9 * (1 - ed) + ed; if (vis >= 0.999) continue;
        double k = swK * nl, f = (swA + (1 - swA) * k * vis) / fmax(1e-3, swA + (1 - swA) * k); if (f > 1) f = 1; if (f < 0) f = 0;
        unsigned char *c = (unsigned char *)&DBC[(size_t)y * DBW + x]; for (int q = 0; q < 3; q++) c[q] = (unsigned char)(c[q] * f + 0.5); }
}
static int *DBL, *DBLS, DBLcap, DBLScap;   /* 일꾼 몫 (it) 마다 걸치는 삼각형 (차례대로) — 몫마다 전부 훑지 않게 */
static int DBKN[4];   /* 갈래마다 있는지 */
static void dbBand(void *cx, int i0, int i1) {
    (void)cx;

    for (int it = i0; it < i1; it++) {
        static const int P1[3] = {1, 2, 3}, P6[2] = {2, 3}; int np = DB_PASS == 5 ? 1 : DB_PASS == 6 ? 2 : (DB_RT ? (RT_LAYERS ? 2 : 3) : 2);   /* 두 겹 유리: 1 = 불투명 + 뒤 층 유리 · 6 = 앞 층 유리 + 반투명 */
        for (int pi = 0; pi < np; pi++) {
            int pass = DB_PASS == 5 ? 5 : DB_PASS == 6 ? P6[pi] : (DB_RT ? P1[pi] : (pi ? 3 : 1));
            int sub = pass == 1 && DB_DEFER ? 2 : 1;
            for (int sp = 0; sp < sub; sp++) {   /* 불투명: 번호만 → 색 → 구멍 난 그림 (차례는 번호로 지킴) */
                if (sp == 1) { for (int band = it; (band << 3) < DBH; band += DBNI) { int ya = band << 3, yb = ya + 7; if (yb > DBH - 1) yb = DBH - 1; dbResolve(ya, yb); } }
                int want = pass == 1 ? (sub == 2 ? 1 + sp : 0) : pass == 3 || pass == 5 ? 3 : 0, rev = sub == 2 && !sp; if (want && !DBKN[want]) continue;
                for (int ln = DBLS[it + 1] - DBLS[it], lk = 0; lk < ln; lk++) {
                    int ti = DBL[rev ? DBLS[it + 1] - 1 - lk : DBLS[it] + lk]; if (want && DBK[ti].k != want) continue;   /* 완전히 불투명 = 가까운 것부터 */
                    const DbTri *T = &DBT_[ti];
                    if (pass == 1 ? ((T->rt && T->sg >= 0) || !T->op) : pass == 2 ? !T->rt : (T->rt || T->op)) continue;
                    if (sub == 2 && T->fo != !sp) continue;
                    if (pass == 2 && RT_LAYERS && (T->sg >= 0 ? T->rl != RT_LAYER : RT_LAYER == 0)) continue;   /* 기본 그리기: 금속은 뒤 층 차례에 반사까지 칠함 → 앞 유리가 그 그림을 굴절 · 금속 (sg < 0) 은 불투명으로도 (바탕색) */
                    int band = T->y0 >> 3; band += (it - band % DBNI + DBNI) % DBNI;
                    for (; (band << 3) <= T->y1; band += DBNI) {
                        int ya = band << 3, yb = ya + 7; if (ya < T->y0) ya = T->y0; if (yb > T->y1) yb = T->y1;
                        if (sub == 2 && !sp) dbTriId(T, (uint32_t)ti + 1, ya, yb); else dbTri(T, pass, ya, yb, sp ? DBI : NULL);
                    }
                }
            }
            if (pass == 1 && SWSON) for (int band = it; (band << 3) < DBH; band += DBNI) { int ya = band << 3, yb = ya + 7; if (yb > DBH - 1) yb = DBH - 1; swShRows(ya, yb); }
            if (pass == 1 && SWCLON) for (int band = it; (band << 3) < DBH; band += DBNI) { int ya = band << 3, yb = ya + 7; if (yb > DBH - 1) yb = DBH - 1; swClRows(ya, yb); }   /* 구름 그림자 */   /* 불투명을 다 칠한 띠에 해 그림자 */
        }
    }
}
/* 투명체 합성: 뒤 (굴절로 비켜 본 배경) × 색별 투과 + 산란 (몸 색) · 프레넬 반사 */
static float DB_UP[3], DB_L[3], DB_SK[3], DB_GR[3], DB_LT[65];   /* 반사: 카메라 공간 위 · 해 방향 · 하늘 / 땅 색 (0 ~ 1) */
static void dbEnv(const float *r, float *o) {   /* 화면 밖으로 나간 빛 = 하늘 / 땅 (방향으로) */
    float up = r[0] * DB_UP[0] + r[1] * DB_UP[1] + r[2] * DB_UP[2], t = fmaxf(0, fminf(1, up + 0.6f)); t = t * t * (3 - 2 * t); float hz = 1 - fabsf(up); hz = hz * hz * hz * 0.35f;
    for (int c = 0; c < 3; c++) o[c] = fminf(1, (DB_GR[c] + (DB_SK[c] - DB_GR[c]) * t + hz) * 0.6f);
}
/* 굴절 빛 따라가기: 앞면 (n) 에서 꺾임 → 닫힌 몸이면 안쪽 면 (뒷면 · 튕기면 앞면) 을 실제 깊이 · 방향으로 찾아 다시 꺾여 나감 (못 나가면 안에서 튕김 · 4 번까지)
   → 화면에서 약 2 화소씩 장면 깊이에 닿을 때까지. 돌려줌 1 닿음 · 0 못 닿음 (fx/fy = 마지막 자리) · −1 안에 갇힘 */
static int DB_NOTHICK = -1;
static int dbTrace(const float *d, const float *Pf, const float *n, float eta, int open, float th, float zf, float *ofx, float *ofy, float *od) {
    float e = 1 / eta, ci = -(d[0] * n[0] + d[1] * n[1] + d[2] * n[2]), kk = 1 - e * e * (1 - ci * ci), t1[3], P0[3] = {Pf[0], Pf[1], Pf[2]};
    if (kk < 0) kk = 0; for (int c = 0; c < 3; c++) t1[c] = e * d[c] + (e * ci - sqrtf(kk)) * n[c];
    *ofx = -1; *ofy = -1;
    if (!open) { int ok = 0;
        for (int b = 0; b < 4 && !ok; b++) {
            int toBack = t1[2] >= 0; const float *W = toBack ? RBw : RFw, *NN = toBack ? RBn : RFn; float L = fmaxf(th, zf * 0.002f), nb[3] = {0, 0, -1}; int got = 0;
            for (int it = 0; it < 3; it++) { float Q[3] = {P0[0] + t1[0] * L, P0[1] + t1[1] * L, P0[2] + t1[2] * L}; if (Q[2] < 0.05f) break;
                int px = (int)((C3W / 2 + C3f * Q[0] / Q[2]) * DB_SX), py = (int)((C3H / 2 - C3f * Q[1] / Q[2]) * DB_SX); if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
                size_t r = (size_t)py * DBW + px; if (!(W[r] > 0)) break; float zb = 1 / W[r], V[3] = {((px + 0.5f) / DB_SX - C3W / 2) / C3f * zb, -((py + 0.5f) / DB_SX - C3H / 2) / C3f * zb, zb};
                nb[0] = NN[r * 3]; nb[1] = NN[r * 3 + 1]; nb[2] = NN[r * 3 + 2]; got = 1;
                float dn = t1[0] * nb[0] + t1[1] * nb[1] + t1[2] * nb[2]; if (fabsf(dn) < 1e-3f) break;
                float L2;
                if (fabsf(t1[2]) > 0.25f && !DB_PLANEX) {   /* 나가는 자리 = 그 면의 실제 깊이 (이웃 4 화소 사이로 이음) 에 닿는 곳 — 매끈한 법선으로 만든 평면은 삼각형마다 어긋나 톱니가 생김 */
                    float fx = (C3W / 2 + C3f * Q[0] / Q[2]) * DB_SX - 0.5f, fy = (C3H / 2 - C3f * Q[1] / Q[2]) * DB_SX - 0.5f; int ix = (int)floorf(fx), iy = (int)floorf(fy); float zq = zb;
                    if (ix >= 0 && iy >= 0 && ix + 1 < DBW && iy + 1 < DBH) { size_t r0 = (size_t)iy * DBW + ix; float w00 = W[r0], w10 = W[r0 + 1], w01 = W[r0 + DBW], w11 = W[r0 + DBW + 1];
                        if (w00 > 0 && w10 > 0 && w01 > 0 && w11 > 0 && fabsf(w00 - w11) < w00 * 0.05f && fabsf(w10 - w01) < w00 * 0.05f) { float ax = fx - ix, ay = fy - iy;
                            zq = (1 / w00) * (1 - ax) * (1 - ay) + (1 / w10) * ax * (1 - ay) + (1 / w01) * (1 - ax) * ay + (1 / w11) * ax * ay; } }
                    L2 = L + (zq - Q[2]) / t1[2]; }
                else L2 = ((V[0] - P0[0]) * nb[0] + (V[1] - P0[1]) * nb[1] + (V[2] - P0[2]) * nb[2]) / dn;
                L = fmaxf(0, fminf(L2, zf * 3)); }
            {   /* 유리 안을 지나는 동안 장면 물체에 먼저 닿으면 거기서 멈춤 (물체가 유리 속 · 유리에 닿음) */
                float Le = got ? L : fminf(th, zf * 3); static int NOIN = -1; if (NOIN < 0) NOIN = getenv("JDH_T_NOIN") != NULL;
                for (int q = 1; q <= 8 && !NOIN; q++) { float tq = Le * q / 8, Qq[3] = {P0[0] + t1[0] * tq, P0[1] + t1[1] * tq, P0[2] + t1[2] * tq}; if (Qq[2] < 0.05f) break;
                    float fx = (C3W / 2 + C3f * Qq[0] / Qq[2]) * DB_SX, fy = (C3H / 2 - C3f * Qq[1] / Qq[2]) * DB_SX; int px = (int)fx, py = (int)fy; if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
                    float zz = DBZ2[(size_t)py * DBW + px]; if (zz > 0 && Qq[2] >= 1 / zz) { *ofx = fx - 0.5f; *ofy = fy - 0.5f; if (od) { od[0] = t1[0]; od[1] = t1[1]; od[2] = t1[2]; DBHINT = 0; } return 1; } } }
            if (!got) { if (b == 0) { float L0 = fminf(th, zf * 3); for (int c = 0; c < 3; c++) P0[c] += t1[c] * L0; } ok = 1; break; }   /* 안쪽 면을 못 찾음 = 꺾지 않고 그대로 */
            for (int c = 0; c < 3; c++) P0[c] += t1[c] * L;
            float N[3] = {nb[0], nb[1], nb[2]}, dn = t1[0] * N[0] + t1[1] * N[1] + t1[2] * N[2]; if (dn > 0) { N[0] = -N[0]; N[1] = -N[1]; N[2] = -N[2]; dn = -dn; }
            float c2 = -dn, k2 = 1 - eta * eta * (1 - c2 * c2);
            if (k2 >= 0) { for (int c = 0; c < 3; c++) t1[c] = eta * t1[c] + (eta * c2 - sqrtf(k2)) * N[c]; ok = 1; }
            else for (int c = 0; c < 3; c++) t1[c] -= 2 * dn * N[c];   /* 안에서 전반사 */
        }
        if (!ok) return -1; }
    if (DB_NOTHICK < 0) DB_NOTHICK = getenv("JDH_NOTHICK") != NULL;
    if (od) { od[0] = t1[0]; od[1] = t1[1]; od[2] = t1[2]; }
    int beh = 0; float sA = 0, sB = -1, st = 0, ds = zf * 0.01f, lx = (C3W / 2 + C3f * P0[0] / P0[2]) * DB_SX, ly = (C3H / 2 - C3f * P0[1] / P0[2]) * DB_SX;
    if (!DB_OLDSTEP) { float h = zf * 0.01f, Qh[3] = {P0[0] + t1[0] * h, P0[1] + t1[1] * h, P0[2] + t1[2] * h};   /* (최적화) 첫 걸음을 화면에서 2 화소가 되게 바로 잡음 (아주 작은 걸음부터 두 배씩 늘리지 않음) */
        if (Qh[2] > 0.05f) { float m0 = (fabsf((C3W / 2 + C3f * Qh[0] / Qh[2]) * DB_SX - lx) + fabsf((C3H / 2 - C3f * Qh[1] / Qh[2]) * DB_SX - ly)) / h; if (m0 > 1e-6f) ds = fminf(fmaxf(2.0f / m0, zf * 1e-4f), zf * 2); } }
    if (od && !DB_NOHINT && DBHINT > 0) {   /* (최적화) 왼쪽 화소가 닿은 거리의 85 % 부터 — 그 사이 두 곳 (1/3 · 2/3) 이 장면 앞이면 건너뜀 (얇은 물체를 놓치지 않게 확인) */
        float s0 = DBHINT * 0.85f; int okh = 1;
        for (int k = 1; k <= 3 && okh; k++) { float tt = s0 * k / 3, Qk[3] = {P0[0] + t1[0] * tt, P0[1] + t1[1] * tt, P0[2] + t1[2] * tt}; if (Qk[2] < 0.05f) { okh = 0; break; }
            int px = (int)lrintf((C3W / 2 + C3f * Qk[0] / Qk[2]) * DB_SX), py = (int)lrintf((C3H / 2 - C3f * Qk[1] / Qk[2]) * DB_SX); if (px < 0 || py < 0 || px >= DBW || py >= DBH) { okh = 0; break; }
            float zz = DBZ2[(size_t)py * DBW + px]; if (zz > 0 && Qk[2] >= 1 / zz) okh = 0;
            if (k == 3 && okh) { st = sA = s0; lx = (C3W / 2 + C3f * Qk[0] / Qk[2]) * DB_SX; ly = (C3H / 2 - C3f * Qk[1] / Qk[2]) * DB_SX; } } }
    for (int it = 0; it < 400; it++) { float tn = st + ds, Qk[3] = {P0[0] + t1[0] * tn, P0[1] + t1[1] * tn, P0[2] + t1[2] * tn}; if (Qk[2] < 0.05f) break;
        float fx = (C3W / 2 + C3f * Qk[0] / Qk[2]) * DB_SX, fy = (C3H / 2 - C3f * Qk[1] / Qk[2]) * DB_SX, mv = fabsf(fx - lx) + fabsf(fy - ly);
        if (mv > 3.0f && ds > zf * 1e-4f) { ds *= 0.5f; continue; }
        int px = (int)lrintf(fx), py = (int)lrintf(fy); if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
        st = tn; lx = fx; ly = fy; *ofx = fx - 0.5f; *ofy = fy - 0.5f;
        float zz = DBZ2[(size_t)py * DBW + px]; if (zz > 0 && Qk[2] >= 1 / zz) { if (DB_NOTHICK || Qk[2] - 1 / zz <= fmaxf(fabsf(t1[2]) * ds * 2 + zf * 0.002f, 0.06f / zz)) { sB = st; break; } beh = 1; }   /* 물체 뒤로 지나간 빛은 닿은 게 아님 (깊이 판에 두께가 없어 물체가 꺾인 빛 방향으로 늘어나 보였음) */
        sA = st; if (DB_OLDSTEP) { if (mv < 1.0f) ds *= 2; } else if (mv < 1.5f) ds *= fminf(2.0f, 2.2f / fmaxf(mv, 0.05f)); if (st > zf * 200) break; }   /* 걸음 ≈ 2 화소로 맞춤 */
    if (sB > 0) for (int k = 0; k < 6; k++) { float sm = (sA + sB) * 0.5f, Qm[3] = {P0[0] + t1[0] * sm, P0[1] + t1[1] * sm, P0[2] + t1[2] * sm}; if (Qm[2] < 0.05f) break;
        float fx = (C3W / 2 + C3f * Qm[0] / Qm[2]) * DB_SX, fy = (C3H / 2 - C3f * Qm[1] / Qm[2]) * DB_SX; int px = (int)lrintf(fx), py = (int)lrintf(fy); if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
        float zz = DBZ2[(size_t)py * DBW + px]; if (zz > 0 && Qm[2] >= 1 / zz) { sB = sm; *ofx = fx - 0.5f; *ofy = fy - 0.5f; } else sA = sm; }
    if (od) DBHINT = sB > 0 ? sB : 0;
    if (sB <= 0 && beh && !DB_NOTHICK && Pf[2] > 0.05f) { *ofx = (C3W / 2 + C3f * Pf[0] / Pf[2]) * DB_SX - 0.5f; *ofy = (C3H / 2 - C3f * Pf[1] / Pf[2]) * DB_SX - 0.5f; return 1; }   /* 물체 뒤로만 지나가고 못 닿음 = 그 뒤는 화면에 없음 → 꺾이지 않은 자리 색 (물체가 늘어나 보이거나 어두운 테가 생기지 않게) */
    return sB > 0;
}
/* 유리 너머 색 한 자리: 둘레 4 화소 (금속이면 반사까지 끝난 색) + 폭 rr 만큼 섞기 (둘레보다 훨씬 밝은 반짝임은 그대로) */
static void dbSampleBG(float fx, float fy, float wf, float rr, float *o) {
    int sx = (int)lrintf(fx + 0.5f), sy = (int)lrintf(fy + 0.5f); if (sx < 0) sx = 0; if (sy < 0) sy = 0; if (sx >= DBW) sx = DBW - 1; if (sy >= DBH) sy = DBH - 1;
    { const unsigned char *c8 = (const unsigned char *)&DBC2[(size_t)sy * DBW + sx]; for (int c = 0; c < 3; c++) o[c] = c8[c] / 255.0f; }
    if (fx < 0 || fy < 0 || fx >= DBW - 1 || fy >= DBH - 1) return;
    int ix = (int)fx, iy = (int)fy; float ax = fx - ix, ay = fy - iy, acc[3] = {0, 0, 0}, wsum = 0;
    for (int j = 0; j < 4; j++) { size_t t = (size_t)(iy + (j >> 1)) * DBW + ix + (j & 1); if (!(DBZ2[t] < wf)) continue; float w_ = ((j & 1) ? ax : 1 - ax) * ((j >> 1) ? ay : 1 - ay); if (w_ <= 0) continue;
        const unsigned char *c8 = (const unsigned char *)&DBC2[t]; if (RMw[t] > 0 && RMw[t] < wf && (DBZ2[t] <= 0 || 1 / RMw[t] < 1 / DBZ2[t] + 0.02f / RMw[t])) c8 = (const unsigned char *)&MCB[t];
        for (int c = 0; c < 3; c++) acc[c] += c8[c] / 255.0f * w_; wsum += w_; }
    if (wsum > 1e-4f) for (int c = 0; c < 3; c++) o[c] = acc[c] / wsum;
    if (!SAT || rr <= 0.6f) return;
    int x0 = (int)floorf(fx + 0.5f - rr), x1 = (int)floorf(fx + 0.5f + rr), y0 = (int)floorf(fy + 0.5f - rr), y1 = (int)floorf(fy + 0.5f + rr);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > DBW - 1) x1 = DBW - 1; if (y1 > DBH - 1) y1 = DBH - 1; if (x1 < x0 || y1 < y0) return;
    float cnt = (float)((x1 - x0 + 1) * (y1 - y0 + 1)), m = fminf(1, rr - 0.6f), bl[3];
    for (int c = 0; c < 3; c++) { const uint32_t *A = SAT + (size_t)c * SATW * (DBH + 1);
        double sm = (double)A[(size_t)(y1 + 1) * SATW + x1 + 1] - A[(size_t)y0 * SATW + x1 + 1] - A[(size_t)(y1 + 1) * SATW + x0] + A[(size_t)y0 * SATW + x0]; bl[c] = (float)(sm / cnt) / 255.0f; }
    float dl = (0.3f * (o[0] - bl[0]) + 0.59f * (o[1] - bl[1]) + 0.11f * (o[2] - bl[2]) - 0.15f) / 0.2f; dl = fmaxf(0, fminf(1, dl)); { float lo_ = (0.3f * o[0] + 0.59f * o[1] + 0.11f * o[2] - 0.75f) / 0.2f; lo_ = fmaxf(0, fminf(1, lo_)); dl *= lo_ * lo_ * (3 - 2 * lo_); }   /* 반짝임 = 아주 밝은 점만 (밝은 면 가장자리를 반짝임으로 보지 않음 · 톱니) */ m *= 1 - dl * dl * (3 - 2 * dl);
    for (int c = 0; c < 3; c++) o[c] += (bl[c] - o[c]) * m;
}
static void dbComp(void *cx, int i0, int i1) {
    (void)cx;
    const int M1 = DBPH == 1; const float *RFw_ = M1 ? RMw : RFw, *RFn_ = M1 ? RMn : RFn, *RFsg_ = M1 ? RMsg : RFsg, *RFa0_ = M1 ? RMa0 : RFa0; const uint32_t *RFb_ = M1 ? RMb : RFb, *RFc_ = M1 ? RMb : RFc;   /* 1 단계 = 맨 앞 금속 층으로 같은 계산 */
    for (int y = i0; y < i1; y++) for (int x = 0; x < DBW; x++) {
        size_t q = (size_t)y * DBW + x; if (M1 ? !(RMw[q] > 0) : (!RNF[q] && !(RFw_[q] > 0))) continue;
        if (!M1 && DB_MC && !RNF[q] && RFsg[q] < 0 && RMw[q] > 0 && fabsf(RMw[q] - RFw[q]) <= RFw[q] * 1e-4f && ((const unsigned char *)&MCB[q])[3] == 255) { DBC[q] = MCB[q]; continue; }   /* (최적화) 맨 앞이 금속이고 1 단계에서 이미 계산 = 그대로 씀 (두 번 계산하지 않음) */
        float wf = RFw_[q], zf = 1.0f / wf, zo = DBZ2[q] > 0 ? 1.0f / DBZ2[q] : -1; int hitM = 0;
        float th = RSB[q] - RSF[q];
        int open = RNF[q] - RNB[q];
        if (open > 0) th += open * (zo > 0 ? zo : zf + 3.0f / fmaxf(RFsg_[q], 1e-3f));
        if (th < 0) th = 0;
        float n[3] = {0, 0, 0}; int nn = 0;   /* 법선 = 둘레 3×3 평균 (면마다 꺾이지 않게) */
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= DBW || yy >= DBH) continue;
            size_t r = (size_t)yy * DBW + xx; if (!(RFw_[r] > 0) || fabsf(RFw_[r] - wf) > wf * 0.05f) continue;
            n[0] += RFn_[r * 3]; n[1] += RFn_[r * 3 + 1]; n[2] += RFn_[r * 3 + 2]; nn++;
        }
        float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (nl > 1e-6f) { n[0] /= nl; n[1] /= nl; n[2] /= nl; } else { n[0] = n[1] = 0; n[2] = -1; }
        float vx = ((x + 0.5f) / DB_SX - C3W / 2) / C3f, vy = -((y + 0.5f) / DB_SX - C3H / 2) / C3f, vl = sqrtf(vx * vx + vy * vy + 1);
        float ct = fabsf(n[0] * vx + n[1] * vy + n[2]) / vl, k = 1 - ct, sch = 0.1f + 0.9f * k * k * k * k;   /* (「반사 좀 더 진하게 · 실제 물처럼」) */
        const unsigned char *S8 = (const unsigned char *)&RFc_[q]; float S[3] = {S8[0] / 255.0f, S8[1] / 255.0f, S8[2] / 255.0f}, Av = S8[3] / 255.0f, a0 = RFa0_[q] / 255.0f;
        float Fv = a0 < 0.999f ? fmaxf(0, (Av - a0) / (1 - a0)) : 0, F = fmaxf(Fv, sch); if (F > 1) F = 1;
        /* 굴절: 법선의 화면 쪽 성분 × 두께 (η 1.33) — 비켜 본 곳이 투명체 앞에 있으면 제자리 */
        /* 굴절 = 앞면에서 꺾여 (η 1.4) 두께만큼 지나 뒷면 (구처럼 대칭인 현) 에서 다시 꺾여 나간 빛이 닿는 장면 — 구슬은 뒤가 뒤집혀 보임 · 열린 면 (물) 은 꺾인 빛이 바로 바닥에 */
        int sx_ = x, sy_ = y; size_t sq = q; float fsx = -1, fsy = -1, fsxr = -1, fsyr = -1, fsxb = -1, fsyb = -1, coc = 0; int trap = 0;   /* fsx/fsy = 닿은 곳 (초록 · 소수) · r/b = 빨강 · 파랑 (색 갈라짐) · coc = 눈동자 크기만큼의 흐림 (화소) */
        if (DBPH == 2) {   /* 실제 앞면 · 뒷면 방향으로 꺾고 (안에서 못 나가면 다시 튕김) 장면까지 따라감 — 색마다 굴절률 조금 다르게 · 눈동자 가장자리에서 본 것과의 차이 = 흐림 */
            float d[3] = {vx / vl, vy / vl, 1 / vl}, P0[3] = {vx * zf, vy * zf, zf}, eta = RFior[q] > 0.5f ? RFior[q] : 1.4f, dsp = (eta - 1) * 0.03f, od[3] = {0, 0, 1}, hz = RFa0[q] / 255.0f;   /* hz = 불투명도 (setObjAlpha) — 낮을수록 선명 · 높을수록 뿌옇게 */
            { static JB_TLS int hx_ = -9, hy_ = -9; if (x != hx_ + 1 || y != hy_) DBHINT = 0; hx_ = x; hy_ = y; }   /* 바로 왼쪽 화소일 때만 이어 씀 */
            int rg = dbTrace(d, P0, n, eta, open > 0, th, zf, &fsx, &fsy, od);
            if (rg < 0) { HX[q] = -2; HY[q] = -2; continue; }
            if (rg == 0) { float e3[3]; dbEnv(od, e3); HX[q] = -3; HY[q] = -3; unsigned char *ec = (unsigned char *)&HEC[q]; for (int c = 0; c < 3; c++) ec[c] = (unsigned char)(e3[c] * 255 + 0.5f); ec[3] = 255; continue; }   /* 화면 밖으로 나감 = 하늘 / 땅 (화면 가장자리 한 줄을 늘이지 않음) */
            static int OPXFULL = -1; if (OPXFULL < 0) OPXFULL = getenv("JDH_OPXFULL") != NULL;
            if (OPXFULL) {   /* 예전 방식: 색마다 따로 따라감 + 눈동자 흐림 2 번 더 */
                if (dbTrace(d, P0, n, eta - dsp, open > 0, th, zf, &fsxr, &fsyr, NULL) <= 0) { fsxr = fsx; fsyr = fsy; }
                if (dbTrace(d, P0, n, eta + dsp, open > 0, th, zf, &fsxb, &fsyb, NULL) <= 0) { fsxb = fsx; fsyb = fsy; }
                if (hz > 0.02f) for (int ax = 0; ax < 2; ax++) { float A = zf * 0.0015f, e3[3] = {ax ? 0 : A, ax ? A : 0, 0}, d2[3] = {P0[0] - e3[0], P0[1] - e3[1], P0[2]}, l2 = sqrtf(d2[0] * d2[0] + d2[1] * d2[1] + d2[2] * d2[2]), hx, hy;
                    for (int c = 0; c < 3; c++) d2[c] /= l2;
                    if (fsx >= 0 && dbTrace(d2, P0, n, eta, open > 0, th, zf, &hx, &hy, NULL) > 0 && hx >= 0) { float dd = sqrtf((hx - fsx) * (hx - fsx) + (hy - fsy) * (hy - fsy)); if (dd > coc) coc = dd; } }
            } else {   /* (최적화) 초록 한 번만 따라감 — 빨강 · 파랑은 초록이 밀린 양의 ∓3 % · 눈동자 흐림 = 밀린 양 × 3 % (확대될수록 흐림) */
                float mx = fsx - x, my = fsy - y, k = dsp / fmaxf(eta - 1, 0.05f);   /* = 0.03 */
                fsxr = fsx - mx * k; fsyr = fsy - my * k; fsxb = fsx + mx * k; fsyb = fsy + my * k;
                coc = sqrtf(mx * mx + my * my) * 0.03f;
            }
            { float *X2[2] = {&fsxr, &fsxb}, *Y2[2] = {&fsyr, &fsyb}; for (int k = 0; k < 2; k++) { float dx_ = *X2[k] - fsx, dy_ = *Y2[k] - fsy, l = sqrtf(dx_ * dx_ + dy_ * dy_); if (l > 3) { *X2[k] = fsx + dx_ * 3 / l; *Y2[k] = fsy + dy_ * 3 / l; } } }   /* 색 갈라짐은 3 화소까지 */
            HX[q] = fsx; HY[q] = fsy; HXr[q] = fsxr; HYr[q] = fsyr; HXb[q] = fsxb; HYb[q] = fsyb; HCc[q] = coc * hz * 3; continue; }   /* 눈동자 흐림 × 불투명도 */   /* 2 단계: 닿은 곳만 적어 둠 */
        if (DBPH == 0 && DB_GLASS) { fsx = HX[q]; fsy = HY[q]; fsxr = HXr[q]; fsyr = HYr[q]; fsxb = HXb[q]; fsyb = HYb[q]; coc = HCc[q]; trap = fsx < -1.5f && fsx > -2.5f; if (fsx >= -0.5f) { sx_ = (int)floorf(fsx + 0.5f); sy_ = (int)floorf(fsy + 0.5f); } else { sx_ = -1; sy_ = -1; } }
        if (sx_ >= 0 && sy_ >= 0 && sx_ < DBW && sy_ < DBH) { size_t t = (size_t)sy_ * DBW + sx_; if (DBZ2[t] < wf) sq = t; }
        const unsigned char *B8 = (const unsigned char *)&DBC2[sq]; float BG[3] = {B8[0] / 255.0f, B8[1] / 255.0f, B8[2] / 255.0f};
        if (!DBPH && DB_GLASS && fsx >= 0 && (sq != q || sx_ == x)) {   /* 닿은 곳 둘레를 섞어 읽음: 폭 = 이웃 화소와 닿은 곳 차이 (확대) · 눈동자 흐림 중 큰 것 · 색마다 제 자리에서 (색 갈라짐) · 금속은 반사까지 끝난 색 */
            float f = 0; const int ox[4] = {1, -1, 0, 0}, oy[4] = {0, 0, 1, -1};
            for (int j = 0; j < 4; j++) { int xx = x + ox[j], yy = y + oy[j]; if (xx < 0 || yy < 0 || xx >= DBW || yy >= DBH) continue; size_t r = (size_t)yy * DBW + xx;
                if (!(RFw[r] > 0) || HX[r] < 0 || fabsf(RFw[r] - wf) > wf * 0.05f) continue; float dx_ = HX[r] - fsx, dy_ = HY[r] - fsy, dd = sqrtf(dx_ * dx_ + dy_ * dy_); if (dd > f) f = dd; }
            float rr = fmaxf(fminf(fmaxf(f * 0.5f, coc), 24.0f), 3.0f * RFa0_[q] / 255.0f), cr[3], cg[3], cb[3];
            { float kf = 1; if (f > 3) { float t_ = fminf(1, (f - 3) / 7); kf = 1 - t_ * t_ * (3 - 2 * t_); } fsxr = fsx + (fsxr - fsx) * kf; fsyr = fsy + (fsyr - fsy) * kf; fsxb = fsx + (fsxb - fsx) * kf; fsyb = fsy + (fsyb - fsy) * kf; }   /* 크게 늘어나는 곳 (렌즈 가장자리) 은 색 갈라짐을 줄임 — 무지개 빗살 */   /* 최소 흐림 = 3 × 불투명도 (알파 70 ≈ 0.8 화소 · 알파 낮을수록 선명) */
            dbSampleBG(fsx, fsy, wf, rr, cg); BG[1] = cg[1];
            if (fsxr >= 0) { dbSampleBG(fsxr, fsyr, wf, rr, cr); BG[0] = cr[0]; } else BG[0] = cg[0];
            if (fsxb >= 0) { dbSampleBG(fsxb, fsyb, wf, rr, cb); BG[2] = cb[2]; } else BG[2] = cg[2]; }
        const unsigned char *C8 = (const unsigned char *)&RFb_[q]; float Bc[3] = {C8[0] / 255.0f, C8[1] / 255.0f, C8[2] / 255.0f};
        /* 반사 = 반사 방향으로 화면 속 장면을 따라가 닿은 곳 (화면 공간 반사) · 못 찾으면 하늘 / 땅 (배경색) + 해 반짝임 */
        float Rc[3], Rm[3], RMX[3]; { float d[3] = {vx / vl, vy / vl, 1 / vl}, dn = d[0] * n[0] + d[1] * n[1] + d[2] * n[2], r[3] = {d[0] - 2 * dn * n[0], d[1] - 2 * dn * n[1], d[2] - 2 * dn * n[2]};
            float up = r[0] * DB_UP[0] + r[1] * DB_UP[1] + r[2] * DB_UP[2], t = fmaxf(0, fminf(1, (up + 0.6f) / 1.0f)); t = t * t * (3 - 2 * t);
            float sp = r[0] * DB_L[0] + r[1] * DB_L[1] + r[2] * DB_L[2]; if (sp > 0.45f) { float ls = logf(sp); sp = (sp > 0.95f ? expf(200 * ls) * 2.5f : 0) + expf(12 * ls) * 0.35f; } else sp = 0;   /* (최적화) 작은 값은 0 (0.45^12 × 0.35 < 0.0002) */
            float hz = 1 - fabsf(up); hz = hz * hz * hz * 0.35f;   /* 지평선 쪽이 밝음 (하늘빛이 비스듬히 들어옴) */
            for (int c = 0; c < 3; c++) Rc[c] = DB_GR[c] + (DB_SK[c] - DB_GR[c]) * t + hz;
            float P0[3] = {vx * zf, vy * zf, zf}; float hit = 0, hc[3] = {0, 0, 0}; hitM = 0;
            /* 화면 공간 반사: 앞으로 걸어가다 장면 뒤로 들어가면 그 사이를 반씩 좁혀 겉면을 찾음 (물체가 늘어나거나 두 번 비치지 않게) */
            #define DBZAT(QQ, PX, PY, ZZ) do { float lx_ = C3W / 2 + C3f * (QQ)[0] / (QQ)[2], ly_ = C3H / 2 - C3f * (QQ)[1] / (QQ)[2]; PX = (int)(lx_ * DB_SX); PY = (int)(ly_ * DB_SX); \
                ZZ = (PX < 0 || PY < 0 || PX >= DBW || PY >= DBH || DBZ2[(size_t)PY * DBW + PX] <= 0) ? 1e30f : 1 / DBZ2[(size_t)PY * DBW + PX]; } while (0)
            float sp0 = 0;
            const int mirQ = RFsg_[q] < -1.5f && MIRON && MRC && MRW == DBW && MRH == DBH;   /* (최적화) 평면 거울 금속은 거울 그림을 씀 = 화면 반사 따라가기를 하지 않음 */
            static float KP[25]; if (KP[1] == 0) for (int k = 0; k <= 24; k++) KP[k] = powf((float)k, 1.35f);   /* (최적화) 걸음 길이 표 */
            static JB_TLS int sh_x = -9, sh_y = -9, sh_k = 0, sh_ph = -1; int k0 = 1;   /* (최적화) 바로 왼쪽 화소가 k 걸음에서 닿았으면 k − 2 부터 (그 앞 두 곳이 장면 앞인지 확인) */
            if (!DB_NOHINT && x == sh_x + 1 && y == sh_y && DBPH == sh_ph && sh_k > 3 && !mirQ) { int ks = sh_k - 2, ok_ = 1;
                for (int j = 0; j < 2 && ok_; j++) { int kk_ = j ? ks - 1 : ks / 2; float st_ = zf * 0.03f * KP[kk_], Qh[3] = {P0[0] + r[0] * st_, P0[1] + r[1] * st_, P0[2] + r[2] * st_}; int hx2, hy2; float zh;
                    if (Qh[2] < 0.05f) { ok_ = 0; break; } DBZAT(Qh, hx2, hy2, zh); if (hx2 < 0 || hy2 < 0 || hx2 >= DBW || hy2 >= DBH || (zh < 1e29f && Qh[2] > zh)) ok_ = 0; }
                if (ok_) { k0 = ks; sp0 = zf * 0.03f * KP[ks - 1]; } }
            sh_x = x; sh_y = y; sh_ph = DBPH; sh_k = 0;
            for (int k2 = k0; k2 <= 24 && r[2] > -0.95f && !mirQ; k2++) { float st = zf * 0.03f * KP[k2], Q[3] = {P0[0] + r[0] * st, P0[1] + r[1] * st, P0[2] + r[2] * st};
                if (Q[2] < 0.05f) break; float lx = C3W / 2 + C3f * Q[0] / Q[2], ly = C3H / 2 - C3f * Q[1] / Q[2]; int px = (int)(lx * DB_SX), py = (int)(ly * DB_SX);
                if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
                size_t t2 = (size_t)py * DBW + px; if (DBZ2[t2] <= 0) { sp0 = st; continue; } float zs2 = 1 / DBZ2[t2];
                if (Q[2] > zs2) { float lo = sp0, hi = st; for (int b = 0; b < 6; b++) { float md = (lo + hi) * 0.5f, Qm[3] = {P0[0] + r[0] * md, P0[1] + r[1] * md, P0[2] + r[2] * md}; int mx_, my_; float zm;
                        if (Qm[2] < 0.05f) { lo = md; continue; } DBZAT(Qm, mx_, my_, zm); if (Qm[2] > zm) hi = md; else lo = md; }
                    Q[0] = P0[0] + r[0] * hi; Q[1] = P0[1] + r[1] * hi; Q[2] = P0[2] + r[2] * hi; DBZAT(Q, px, py, zs2);
                    if (zs2 < 1e29f && Q[2] - zs2 < (st - sp0) * 0.35f + zf * 0.06f) { t2 = (size_t)py * DBW + px; const unsigned char *H8 = (const unsigned char *)&DBC2[t2]; if (H8[3] < 64) break;
                        if (RMw[t2] > 0 && DBZ2[t2] > 0 && fabsf(1 / RMw[t2] - 1 / DBZ2[t2]) < 0.02f / RMw[t2]) { hitM = 1; if (DBPH == 0 && DB_MC) H8 = (const unsigned char *)&MCB[t2]; }   /* 비친 것이 금속이면 반사까지 끝난 색 (은 공 아래가 하얗던 것) */
                        float ed = fminf(fminf((float)px, (float)(DBW - 1 - px)), fminf((float)py, (float)(DBH - 1 - py))) / (40 * DB_SX); hit = fminf(1, ed) * fminf(1, fmaxf(0, (24 - k2) / 6.0f));   /* 끝 몇 걸음만 흐려짐 (예전: 멀수록 계속 흐려 반사가 깨져 보임) */
                        for (int c = 0; c < 3; c++) hc[c] = H8[c] / (float)H8[3]; sh_k = k2; break; } }
                sp0 = st; }
            #undef DBZAT
            float lg[3] = {0, 0, 0};   /* optix 빛이 겉면에 비친 반짝임 (반사 방향 · 빛 쪽) */
            for (int li = 0; li < (int)DB_LT[0]; li++) { const float *Lq = DB_LT + 1 + li * 8; float dx = Lq[0] - P0[0], dy = Lq[1] - P0[1], dz = Lq[2] - P0[2], dd = dx * dx + dy * dy + dz * dz; if (dd > Lq[6] || dd < 1e-8f) continue;
                float dl = sqrtf(dd), s2 = (r[0] * dx + r[1] * dy + r[2] * dz) / dl; if (s2 <= 0.9f) continue; float l2_ = logf(s2), kk = 1 - dd / Lq[6], g = ((s2 > 0.985f ? expf(900 * l2_) * 90 : 0) + expf(90 * l2_) * 0.9f) * kk * kk / (1 + dd * 0.05f);   /* (최적화) 0.9 아래는 0.9^90 × 0.9 < 0.0001 */   /* 빛이 비친 자리는 아주 밝음 (프레넬을 곱해도 하얗게) */
                for (int c = 0; c < 3; c++) lg[c] += Lq[3 + c] * g; }
            for (int c = 0; c < 3; c++) { Rm[c] = fminf(20.0f, Rc[c] * 0.5f * (1 - hit) + hc[c] * hit + sp + lg[c]); RMX[c] = sp + lg[c]; }   /* 거울 금속: 장면을 그대로 비춤 (못 찾으면 어두운 하늘빛) */
            for (int c = 0; c < 3; c++) Rc[c] = fminf(20.0f, (Rc[c] * (1 - hit) + hc[c] * hit) * 0.7f + S[c] * 0.3f + sp + lg[c]); }
        if (RFsg_[q] < -1.5f && MIRON && MRC && MRW == DBW && MRH == DBH) {   /* 평면 거울: 거울 건너편에서 그린 그림을 그대로 (+ 빛 반짝임) */
            const unsigned char *M8 = (const unsigned char *)&MRC[q];
            for (int c = 0; c < 3; c++) Rm[c] = M8[c] / 255.0f + RMX[c]; }
        if (RFsg_[q] < 0) {   /* 금속 = 화소마다 반사 (화면 속 방 · 빛) × 금속 색 · 비치지 않음 */
            unsigned char *d = (unsigned char *)&DBC[q];
            const unsigned char *S0 = (const unsigned char *)&DBC2[q];   /* 바탕 = 장면에 그려진 금속 (텍스쳐 · 빛) */
            if (M1) d = (unsigned char *)&MCB[q];   /* 1 단계: 유리가 비출 금속 색만 따로 */
            for (int c = 0; c < 3; c++) { float v = S0[c] / 255.0f * (1 - a0) + Bc[c] * Rm[c] * a0; d[c] = (unsigned char)(fminf(1, fmaxf(0, v)) * 255 + 0.5f); } d[3] = (M1 && hitM) ? 254 : 255; continue; }   /* 1 단계에서 금속에 비친 금속 = 254 (2 단계에서 다시 계산) */   /* 앞면 빛 (물 겉 음영) 을 조금 섞어 잔물결이 보이게 */
        if (trap) for (int c = 0; c < 3; c++) BG[c] = Rc[c] * 0.8f;
        if (!DBPH && DB_GLASS && HX[q] < -2.5f) { const unsigned char *ec = (const unsigned char *)&HEC[q]; for (int c = 0; c < 3; c++) BG[c] = ec[c] / 255.0f; }   /* 안에서 계속 전반사 = 둘레 반사가 보임 */
        float tr = (float)fmax(0.02, OPX_TR), sk = 0.15f + 0.85f * (1 - tr), sg = RFsg_[q], sa = sg * 0.125f / tr, T = expf(-sa * th), mx = fmaxf(Bc[0], fmaxf(Bc[1], Bc[2])), o[4];   /* 유리처럼: 흡수 · 산란은 알파가 뜻하는 것의 1/4 */
        for (int c = 0; c < 3; c++) {   /* 색별 흡수: 몸 색에서 약한 성분일수록 빨리 사라짐 (물 = 빨강부터) · 산란 = 몸 색 · 반사 = 앞면 빛 (하늘 · 반짝임) 쪽으로 밝게 */
            float h = mx > 1e-4f ? Bc[c] / mx : 1, Tc = expf(-sa * th * (0.4f + 1.2f * (1 - h))), R = Rc[c];
            o[c] = (1 - F) * (BG[c] * Tc + Bc[c] * (1 - T) * sk) + F * R + (open > 0 ? 0 : 0.08f * fmaxf(0, fminf(1, 1 - th / 0.2f))) * R;
        }
        o[3] = (1 - F) * (B8[3] / 255.0f * T + (1 - T) * sk) + F;
        { static int dbg = -1; if (dbg < 0) dbg = getenv("JDH_T_RTDBG") ? atoi(getenv("JDH_T_RTDBG")) : 0;
          if (dbg == 1) { float g = fminf(1, sg * th / 3); o[0] = o[1] = o[2] = g; o[3] = 1; } else if (dbg == 2) { o[0] = RNF[q] * 0.25f; o[1] = RNB[q] * 0.25f; o[2] = open > 0 ? 1 : 0; o[3] = 1; } else if (dbg == 4) { o[0] = RBn[q * 3] * 0.5f + 0.5f; o[1] = RBn[q * 3 + 1] * 0.5f + 0.5f; o[2] = RBw[q] > 0 ? 1 : 0; o[3] = 1; } else if (dbg == 5) { o[0] = o[1] = o[2] = fminf(1, th * 8); o[3] = 1; } else if (dbg == 6) { o[0] = HX[q] >= 0 ? (HX[q] - x) * 0.02f + 0.5f : 0; o[1] = HX[q] >= 0 ? (HY[q] - y) * 0.02f + 0.5f : 0; o[2] = 0; o[3] = 1; } else if (dbg == 3) { o[0] = n[0] * 0.5f + 0.5f; o[1] = n[1] * 0.5f + 0.5f; o[2] = -n[2]; o[3] = 1; } }
        unsigned char *d = (unsigned char *)&DBC[q];
        for (int c = 0; c < 4; c++) { float v = o[c]; if (c < 3 && v > o[3]) v = o[3]; d[c] = (unsigned char)(fminf(1, fmaxf(0, v)) * 255 + 0.5f); }
    }
}
/* 0 = 그리지 못함 (원래 SDL 그리기로) */
static void dbSetup(void *cx, int i0, int i1) {   /* 정렬한 삼각형 i0 ~ i1 − 1 을 화면 칸 단위로 (서로 상관없어 여러 스레드로) */
    const float *Q = cx; float sx = Q[0], sy = Q[1]; int th = DBH;
    for (int i = i0; i < i1; i++) {
        const Tri3 *S = &T3B[T3O[i]]; DbTri *T = &DBT_[i]; T->rt = 0; T->y0 = 8; T->y1 = 0;   /* 버린 삼각형 = 빈 줄 범위 (목록에 안 들어감) */
        int bad = 0; float ymn = 1e30f, ymx = -1e30f; DBK[i].k = DBK[i].r = 0; DBK[i].y0 = 8; DBK[i].y1 = 0;
        for (int k = 0; k < 3; k++) {
            T->x[k] = S->v[k].position.x * sx; T->y[k] = S->v[k].position.y * sy;
            float z = S->cz[k] > 1e-6f ? S->cz[k] : (S->depth > 1e-6f ? S->depth : 0); if (z <= 0) bad = 1; T->w[k] = z > 0 ? 1.0f / z : 0;
            T->c[k][0] = S->v[k].color.r * (1.0f / 255); T->c[k][1] = S->v[k].color.g * (1.0f / 255); T->c[k][2] = S->v[k].color.b * (1.0f / 255); T->c[k][3] = S->v[k].color.a * (1.0f / 255);
            T->u[k] = S->v[k].tex_coord.x; T->v[k] = S->v[k].tex_coord.y;
            ymn = mnf(ymn, T->y[k]); ymx = mxf(ymx, T->y[k]);
        }
        if (bad) continue;
        float area = (T->x[1] - T->x[0]) * (T->y[2] - T->y[0]) - (T->y[1] - T->y[0]) * (T->x[2] - T->x[0]);
        if (!(fabsf(area) >= 1e-6f && fabsf(area) < 1e30f)) continue;   /* 숫자가 아닌 자리 (NaN · 무한대) 의 꼭짓점도 여기서 버림 */
        if (area < 0) {   /* 시계 방향으로 맞춤 (가장자리 식의 부호) */
            float t; t = T->x[1]; T->x[1] = T->x[2]; T->x[2] = t; t = T->y[1]; T->y[1] = T->y[2]; T->y[2] = t; t = T->w[1]; T->w[1] = T->w[2]; T->w[2] = t;
            t = T->u[1]; T->u[1] = T->u[2]; T->u[2] = t; t = T->v[1]; T->v[1] = T->v[2]; T->v[2] = t;
            for (int k = 0; k < 4; k++) { t = T->c[1][k]; T->c[1][k] = T->c[2][k]; T->c[2][k] = t; }
        }
        if (!(ymn > -1e8f && ymx < 1e8f)) { ymn = mxf(ymn, -1e8f); ymx = mnf(ymx, 1e8f); }
        { float xmn = mnf(T->x[0], mnf(T->x[1], T->x[2])), xmx = mxf(T->x[0], mxf(T->x[1], T->x[2])); if (xmx < 0.5f || xmn > DBW || (xmx - xmn < 1 && -ifl(-(xmn - 0.5f)) > ifl(xmx - 0.5f))) continue; }   /* 화소 가운데를 하나도 지나지 않는 작은 삼각형 */
        int yy0 = -ifl(-(ymn - 0.5f)), yy1 = ifl(ymx - 0.5f); if (yy0 < 0) yy0 = 0; if (yy1 > th - 1) yy1 = th - 1;
        if (yy0 > yy1) continue;
        T->y0 = yy0; T->y1 = yy1;
        T->m = NULL;
        if (S->t) { T->m = dbFind(S->t); if (T->m && !T->m->px) T->m = NULL; }
        T->op = S->v[0].color.a == 255 && S->v[1].color.a == 255 && S->v[2].color.a == 255 && S->lay != 0x30000000 && !S->bl;
        T->fo = T->op;
        if (T->fo && T->m) { DbMir *m = (DbMir *)T->m; if (!m->opq) { size_t n = (size_t)m->w * m->h, q = 0; while (q < n && (m->px[q] >> 24) == 255) q++; m->opq = q == n ? 1 : -1; } T->fo = m->opq > 0; } if (T->fo && T->m && !T->m->use) ((DbMir *)T->m)->use = 1;
        T->rl = S->rl; T->rt = S->rt; T->sg = S->sg; T->a0 = S->a0; memcpy(T->bc, S->bc, 3); T->bl = S->bl; T->ior = S->ior;
        { DbK *K = &DBK[i]; K->y0 = yy0; K->y1 = yy1; K->r = !T->rt ? 0 : T->sg >= 0 ? 1 : 2; K->k = T->op ? (K->r == 1 ? 4 : T->fo ? 1 : 2) : T->rt ? 4 : 3; }
        if (T->rt) {   /* 카메라 공간 면 법선 (눈 쪽) */
            float P[3][3]; for (int k = 0; k < 3; k++) { float z = S->cz[k] > 1e-6f ? S->cz[k] : S->depth; P[k][0] = (S->v[k].position.x - C3W / 2) * z / C3f; P[k][1] = -(S->v[k].position.y - C3H / 2) * z / C3f; P[k][2] = z; }
            float a[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]}, b[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]};
            float nx = a[1] * b[2] - a[2] * b[1], ny = a[2] * b[0] - a[0] * b[2], nz = a[0] * b[1] - a[1] * b[0], l = sqrtf(nx * nx + ny * ny + nz * nz);
            if (l < 1e-12f) l = 1; nx /= l; ny /= l; nz /= l; if (nx * P[0][0] + ny * P[0][1] + nz * P[0][2] > 0) { nx = -nx; ny = -ny; nz = -nz; }
            T->n[0] = nx; T->n[1] = ny; T->n[2] = nz;
            T->hv = S->hv; if (S->hv) { for (int k = 0; k < 3; k++) rtVN(S, k, P[k], nx, ny, &T->vn[k][0], &T->vn[k][1]); if (area < 0) { float t0 = T->vn[1][0], t1 = T->vn[1][1]; T->vn[1][0] = T->vn[2][0]; T->vn[1][1] = T->vn[2][1]; T->vn[2][0] = t0; T->vn[2][1] = t1; } }   /* 꼭짓점 법선 (위에서 1 · 2 를 바꿨으면 같이) */
        }
    }
}
static int dbDraw(void) {
    int tw, th; SDL_Texture *tg = SDL_GetRenderTarget(ren);
    if (tg) { if (SDL_QueryTexture(tg, NULL, NULL, &tw, &th)) return 0; } else if (SDL_GetRendererOutputSize(ren, &tw, &th)) return 0;
    float sx = 1, sy = 1; SDL_RenderGetScale(ren, &sx, &sy); if (sx <= 0 || sy <= 0) return 0;
    if (tw <= 0 || th <= 0 || (long)tw * th > 16L * 1024 * 1024) return 0;
    if ((long)tw * th > DBcap) { DBcap = tw * th; DBZ = jb_realloc(DBZ, sizeof(float) * DBcap); DBC = jb_realloc(DBC, 4 * (size_t)DBcap); }
    DBW = tw; DBH = th;
    memset(DBZ, 0, sizeof(float) * (size_t)tw * th); memset(DBC, 0, 4 * (size_t)tw * th);
    if (nT3B > DBTcap) { DBTcap = nT3B + 1024; DBT_ = jb_realloc(DBT_, sizeof(DbTri) * DBTcap); DBK = jb_realloc(DBK, sizeof(DbK) * DBTcap); }
    HZW = (tw + 7) >> 3; { int hn = HZW * ((th + 7) >> 3); if (hn > HZcap) { HZcap = hn; HZM = jb_realloc(HZM, sizeof(float) * hn); HZD = jb_realloc(HZD, hn); } memset(HZM, 0, sizeof(float) * hn); memset(HZD, 0, hn); }
    dbMips(); DBTn = 0; int nrt = 0, ngl = 0, nmt = 0; int RLAY = 0; if (!MIRP) { rtLayers(); RLAY = RT_LAYERS; }
    { float Q[2] = {sx, sy}; jb_pfor(nT3B, dbSetup, Q, nT3B > 1500 ? 512 : 1 << 30); DBTn = nT3B; }
    DBKN[1] = DBKN[2] = DBKN[3] = 0; for (int i = 0; i < DBTn; i++) { const DbK *K = &DBK[i]; if (K->k && K->k < 4) DBKN[K->k] = 1; if (K->r == 1) ngl++; else if (K->r) nmt++; } nrt = ngl + nmt;
    DBNI = 2 * jb_max_core(); if (DBNI < 1) DBNI = 1;
    if (DB_PLANEX < 0) { DB_SPAN = getenv("JDH_NODBSPAN") == NULL; DB_DEFER = getenv("JDH_NODEFER") == NULL; DB_PLANEX = getenv("JDH_PLANEX") != NULL; DB_OLDSTEP = getenv("JDH_OLDSTEP") != NULL; DB_NOHINT = getenv("JDH_NOHINT") != NULL; } DB_RT = nrt > 0; DB_GLASS = ngl > 0; size_t np = (size_t)tw * th;
    if (DB_RT) {
        if ((long)np > RFcap) { RFcap = (int)np; RFw = jb_realloc(RFw, 4 * np); RFn = jb_realloc(RFn, 12 * np); RFsg = jb_realloc(RFsg, 4 * np); RFa0 = jb_realloc(RFa0, 4 * np); RSF = jb_realloc(RSF, 4 * np); RSB = jb_realloc(RSB, 4 * np); RMw = jb_realloc(RMw, 4 * np); RMn = jb_realloc(RMn, 12 * np); RMa0 = jb_realloc(RMa0, 4 * np); MCB = jb_realloc(MCB, 4 * np); RBw = jb_realloc(RBw, 4 * np); RBn = jb_realloc(RBn, 12 * np); RFior = jb_realloc(RFior, 4 * np); RMsg = jb_realloc(RMsg, 4 * np); RMb = jb_realloc(RMb, 4 * np);
            RFc = jb_realloc(RFc, 4 * np); RFb = jb_realloc(RFb, 4 * np); DBC2 = jb_realloc(DBC2, 4 * np); DBZ2 = jb_realloc(DBZ2, 4 * np); RNF = jb_realloc(RNF, np); RNB = jb_realloc(RNB, np); }
        memset(RFw, 0, 4 * np); memset(RMw, 0, 4 * np); memset(RBw, 0, 4 * np); memset(RSF, 0, 4 * np); memset(RSB, 0, 4 * np); memset(RNF, 0, np); memset(RNB, 0, np);
    }
    {   /* 몫 목록 */
        if (DBNI + 2 > DBLScap) { DBLScap = DBNI + 64; DBLS = jb_realloc(DBLS, sizeof(int) * (size_t)DBLScap); }
        memset(DBLS, 0, sizeof(int) * (size_t)(DBNI + 2));
        for (int i = 0; i < DBTn; i++) { int b0 = DBK[i].y0 >> 3, b1 = DBK[i].y1 >> 3; if (b1 - b0 >= DBNI) b1 = b0 + DBNI - 1; for (int b = b0; b <= b1; b++) DBLS[b % DBNI + 2]++; }
        for (int k = 2; k <= DBNI + 1; k++) DBLS[k] += DBLS[k - 1];
        if (DBLS[DBNI + 1] > DBLcap) { DBLcap = DBLS[DBNI + 1] + 4096; DBL = jb_realloc(DBL, sizeof(int) * (size_t)DBLcap); }
        for (int i = 0; i < DBTn; i++) { int b0 = DBK[i].y0 >> 3, b1 = DBK[i].y1 >> 3; if (b1 - b0 >= DBNI) b1 = b0 + DBNI - 1; for (int b = b0; b <= b1; b++) DBL[DBLS[b % DBNI + 1]++] = i; }
        if (DB_DEFER) { if ((long)np > DBIcap) { DBIcap = (int)np; DBI = jb_realloc(DBI, 4 * np); } memset(DBI, 0, 4 * np); }
    }
    int ngl0 = ngl; RT_LAYERS = 0; RT_LAYER = 0;
    if (DB_GLASS && !MIRP && RLAY) { RT_LAYERS = 1; if (RT_LAYERS) { int g1 = 0; ngl0 = 0; for (int i = 0; i < DBTn; i++) if (DBT_[i].rt && DBT_[i].sg >= 0) { if (DBT_[i].rl) g1++; else ngl0++; } if (!g1) RT_LAYERS = 0; else RT_LAYER = 1; } }   /* 기본 그리기 두 겹 유리 (JDH_NOGLASS2) */
    DB_SX = sx; swShBuild(); SWCLON = !MIRP && clParams(0.1, 100, SWCL);
    QZM = perf_now(); DB_PASS = 1; jb_pfor(DBNI, dbBand, NULL, 1); SWSON = 0; QZT[0] += perf_now() - QZM; QZM = perf_now();
    if (MIRP) {   /* 거울 그림: 화면에 내지 않고 MRC 로 (빈 곳 = 배경색) */
        if ((long)np > MRCcap) { MRCcap = (int)np; MRC = jb_realloc(MRC, 4 * np); } MRW = tw; MRH = th;
        int br, bg_, bb; hexRGB(bgNow, &br, &bg_, &bb);
        for (size_t q = 0; q < np; q++) { const unsigned char *c = (const unsigned char *)&DBC[q]; unsigned char *d = (unsigned char *)&MRC[q]; int ia = 255 - c[3];
            d[0] = (unsigned char)(c[0] + br * ia / 255); d[1] = (unsigned char)(c[1] + bg_ * ia / 255); d[2] = (unsigned char)(c[2] + bb * ia / 255); d[3] = 255; }
        return 1;
    }
    if (DB_RT) for (int LY = RT_LAYERS; LY >= 0; LY--) {
        if (LY < RT_LAYERS) {   /* 앞 층: 뒤 층을 합성한 그림이 바탕 */
            memset(RFw, 0, 4 * np); memset(RMw, 0, 4 * np); memset(RBw, 0, 4 * np); memset(RSF, 0, 4 * np); memset(RSB, 0, 4 * np); memset(RNF, 0, np); memset(RNB, 0, np);
            RT_LAYER = 0; DB_GLASS = ngl0 > 0; DB_PASS = 6; jb_pfor(DBNI, dbBand, NULL, 1); }
        memcpy(DBC2, DBC, 4 * np); memcpy(DBZ2, DBZ, 4 * np); DB_SX = sx;
        { float R12[12]; rtReflU(R12); memcpy(DB_UP, R12, 12); memcpy(DB_L, R12 + 3, 12); memcpy(DB_SK, R12 + 6, 12); memcpy(DB_GR, R12 + 9, 12); rtLightsU(DB_LT); }
        DB_MC = 0; if (!DB_GLASS && nmt) { DBPH = 1; jb_pfor(th, dbComp, NULL, 64); DBPH = 0; DB_MC = 1; }   /* 금속만: 금속에 비친 금속도 반사까지 끝난 색 */
        if (DB_GLASS) { QZM = perf_now(); DBPH = 1; jb_pfor(th, dbComp, NULL, 64); QZT[1] += perf_now() - QZM; QZM = perf_now(); DB_MC = 1; DBPH = 2;   /* 유리가 있으면 먼저 맨 앞 금속 층의 반사 색 → 굴절이 닿은 곳 → 비칠 색의 누적 합 */
            static size_t HXcap; if (np > HXcap) { HXcap = np; HX = jb_realloc(HX, 4 * np); HY = jb_realloc(HY, 4 * np); HEC = jb_realloc(HEC, 4 * np); HXr = jb_realloc(HXr, 4 * np); HYr = jb_realloc(HYr, 4 * np); HXb = jb_realloc(HXb, 4 * np); HYb = jb_realloc(HYb, 4 * np); HCc = jb_realloc(HCc, 4 * np); SAT = jb_realloc(SAT, 4 * 3 * (size_t)(tw + 1) * (th + 1)); }
            for (size_t q = 0; q < np; q++) HX[q] = -1;
            jb_pfor(th, dbComp, NULL, 64); DBPH = 0; QZT[2] += perf_now() - QZM; QZM = perf_now();
            SATW = tw + 1; size_t pl = (size_t)SATW * (th + 1);
            for (int c = 0; c < 3; c++) { uint32_t *A = SAT + c * pl; memset(A, 0, 4 * (size_t)SATW); }
            for (int y = 0; y < th; y++) { uint32_t row[3] = {0, 0, 0}; for (int c = 0; c < 3; c++) SAT[c * pl + (size_t)(y + 1) * SATW] = 0;
                for (int x = 0; x < tw; x++) { size_t t = (size_t)y * tw + x; const unsigned char *c8 = (const unsigned char *)&DBC2[t];
                    if (RMw[t] > 0 && DBZ2[t] > 0 && fabsf(1 / RMw[t] - 1 / DBZ2[t]) < 0.02f / RMw[t]) c8 = (const unsigned char *)&MCB[t];
                    for (int c = 0; c < 3; c++) { row[c] += c8[c]; SAT[c * pl + (size_t)(y + 1) * SATW + x + 1] = SAT[c * pl + (size_t)y * SATW + x + 1] + row[c]; } } } }   /* 유리가 있으면 먼저 맨 앞 금속 층의 반사 색 */
        if (DB_GLASS) QZT[3] += perf_now() - QZM; QZM = perf_now(); jb_pfor(th, dbComp, NULL, 64); QZT[4] += perf_now() - QZM;
        if (LY) continue;
        DB_PASS = 5; jb_pfor(DBNI, dbBand, NULL, 1);
        static int dbtOn = -1; if (dbtOn < 0) dbtOn = getenv("JDH_DBT") != NULL;   /* JDH_DBT=1 = 사실적 투명 단계별 시간 (8 프레임 평균) */
        if (dbtOn && ++QZN >= 8) { fprintf(stderr, "[dbt] pass1 %.2f mc %.2f trace %.2f sat %.2f comp %.2f ms\n", QZT[0]/8, QZT[1]/8, QZT[2]/8, QZT[3]/8, QZT[4]/8); memset(QZT, 0, sizeof QZT); QZN = 0; }
    }
    if (!DBTX || DBTXW != tw || DBTXH != th) {
        if (DBTX) SDL_DestroyTexture(DBTX);
        DBTX = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, tw, th); DBTXW = tw; DBTXH = th;
        if (!DBTX) return 0;
        SDL_BlendMode bm = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
        if (SDL_SetTextureBlendMode(DBTX, bm)) SDL_SetTextureBlendMode(DBTX, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(DBTX, SDL_ScaleModeNearest);
    }
    void *pp; int pitch;
    if (SDL_LockTexture(DBTX, NULL, &pp, &pitch)) return 0;
    for (int y = 0; y < th; y++) memcpy((char *)pp + (size_t)y * pitch, DBC + (size_t)y * tw, (size_t)tw * 4);
    SDL_UnlockTexture(DBTX);
    SDL_FRect dr = {0, 0, tw / sx, th / sy}; SDL_RenderCopyF(ren, DBTX, NULL, &dr);
    return 1;
}
#endif
