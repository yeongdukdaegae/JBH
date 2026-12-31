/* ---------- Terra 큰 물 (바다 · 호수 · 파도 · 뜨기)
 *   tra.setSea("id", 수면 높이, #물색, 맑기) — 끝없는 바다 (카메라를 따라가는 격자 · 가까울수록 촘촘)
 *   tra.setLake("id", [x, z], 수면 높이, #물색, 맑기) — 그 자리에서 지형을 따라 수면보다 낮은 땅만 채움 (테두리 =
 *     지형과 만나는 선)
 *   tra.setWave("id", 파고, 방향, 속도, 거칠기) — 파도 (파고 = 마루 ~ 골 · 방향 = 각도 또는 [x, z] · 속도 = 파도가
 *     가는 빠르기 단위/초 · 거칠기 0 ~ 1)
 *   tra.waveAt("id", [x, z]) — 그 자리 수면 높이 (값 · 그림과 같은 식)
 *   jook.setFloat("id", 밀도 비율) — 몸이 바다 · 호수에 뜸 (비율 = 몸 밀도 ÷ 물 밀도 · 1 보다 작으면 뜸 · 0 = 끔)
 *   수면 = 사인 파 NW 개의 합 (분산 ω² = g·k) · 얕은 곳은 파도가 작아지고 물가에 거품 · 먼 곳은 짧은 파부터 줄임 (그림만)
 *   그리기 = Fluwery visual 액체와 같은 물 모델 (md->wat · flu_waters 로 맑기 · 물속 안개 · 하늘 반사) */
#define SEA_NW 10
#define SEA_N 129 /* 바다 격자 한 변 꼭짓점 (가운데가 촘촘) */

typedef struct Sea {
    const char *id;
    int lake;
    double lv, cx, cz, clar, P[3];
    char color[8];
    double wh, wd[2], ws, wr;
    double K[SEA_NW][2], om[SEA_NW], A[SEA_NW], ph[SEA_NW], lam[SEA_NW];
    double t;
    /* pk ps pv = 그물 무늬 세기 · 크기 · 빠르기 · pt = 무늬의 흐른 때 */
    Model3 *md;
    int tcap;
    unsigned char *msk;
    int mw, mh;
    double mx0, mz0, mc;
    int bs, bw, bh;
    double bb[4];
    double pk, ps, pv, pt;
} Sea;

static Sea **SEAS;
static int nSEAS;
static int SEA_SPLASH = 1; /* tra.setSplash (처음 켬) */
/* tra.setLakeAuto (처음 켬) · 지형 모양 번호 · 마지막으로 다시 채운 때 */
static int LAKE_AUTO = 1;
static unsigned long LAKE_GEN;
static double LAKE_T;

static Sea *seaOf(const char *in) {
    for (int i = 0; i < nSEAS; i++)
        if (SEAS[i]->id == in) {
            Obj *o = obj_get(in);
            if (o && !o->dead) return SEAS[i];
        }
    return NULL;
}

static int terYAny(double x, double z, double *y) { /* 그 자리 지형 높이 (지형이 여럿이면 가장 높은 것 · 없으면 0) */
    int hit = 0;
    double best = -1e300;
    for (int i = 0; i < nTERS; i++) {
        Terra *T = TERS[i];
        if (!T->o || T->o->dead) continue;
        double h;
        if (x < T->lo[0] || x > T->lo[0] + T->ext[0] || z < T->lo[2] || z > T->lo[2] + T->ext[2]) continue;
        if (ter_at(T, x, z, &h, NULL) && h > best) {
            best = h;
            hit = 1;
        }
    }
    if (hit) *y = best;
    return hit;
}

static double seaHash(int i, int k) {
    unsigned h = (unsigned)i * 374761393u + (unsigned)k * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffffff) / 16777216.0;
}

static void seaWaves(
    Sea *S) { /* 파 성분: 가장 긴 파 λp = 2π·c²/g (c = 속도) · 짧을수록 작게 · 방향은 거칠기만큼 흩어짐 */
    double g = BOX_G, H = S->wh, c = S->ws, lp = c > 0.05 ? 2 * M_PI * c * c / g : fmax(2, 14 * H),
           r = 0.35 + 0.5 * S->wr, sw = 0, base = atan2(S->wd[1], S->wd[0]);
    for (int i = 0; i < SEA_NW; i++) {
        double lam = lp * pow(0.72, i), w = pow(r, i) * lam / lp;
        sw += w;
        double th = base + (i ? (seaHash(i, 1) * 2 - 1) * (0.25 + 1.0 * S->wr) : 0), k = 2 * M_PI / lam;
        S->lam[i] = lam;
        S->K[i][0] = k * cos(th);
        S->K[i][1] = k * sin(th);
        S->om[i] = c > 0.05 ? sqrt(g * k) : 0;
        S->ph[i] = seaHash(i, 7) * 2 * M_PI;
        S->A[i] = w;
    }
    /* 합 ≈ 파고 ÷ 2 의 1.35 배 (성분이 다 겹치는 일은 드묾) */
    for (int i = 0; i < SEA_NW; i++) S->A[i] *= sw > 0 ? H / 2 / sw * 1.35 : 0;
}

/* 얕은 곳 파 줄임 (물가 0 · 깊이 ≥ 0.5 + 2 × 파고 → 1) */
static double seaDepthK(const Sea *S, double x, double z, double *dep) {
    double y;
    double d = terYAny(x, z, &y) ? S->lv - y : 1e9;
    if (dep) *dep = d;
    if (d <= 0) return 0;
    double f = d / (0.5 + 2 * S->wh);
    return f >= 1 ? 1 : f;
}

static int SEA_AUTOMIP = 1;
static double SEA_FPX = 800; /* tra.AutoMipMap · 화면 초점 (화소) */
static double seaRange(void);

/* 수면 높이 (far = 카메라에서 거리 · 0 = 정확히) · gx gz = 기울기 */
static double seaH(const Sea *S, double x, double z, double far, double *gx, double *gz) {
    double y = 0, dx = 0, dz = 0, lim = 0;
    /* 밉맵처럼: 화면에서 한 파장이 8 화소 · 격자 1.5 칸보다 짧은 파는 지움 (가까운 곳은 자세히 · 먼 곳은 흐릿하게) */
    if (far > 0 && SEA_AUTOMIP) {
        double cell =
            S->lake ? S->mc * S->bs : 2.5 * seaRange() * pow(fmin(1, far / seaRange()), 0.6) / ((SEA_N - 1) / 2.0);
        lim = fmax(8 * far / SEA_FPX, 1.5 * cell);
    }
    for (int i = 0; i < SEA_NW; i++) {
        double a = S->A[i];
        if (a <= 0) continue;
        if (far > 0 && SEA_AUTOMIP) {
            double f = (S->lam[i] - lim) / lim;
            if (f <= 0) continue;
            if (f < 1) a *= f * f * (3 - 2 * f);
        }
        double ph = S->K[i][0] * x + S->K[i][1] * z - S->om[i] * S->t + S->ph[i], s = sin(ph), c = cos(ph);
        y += a * s;
        dx += a * c * S->K[i][0];
        dz += a * c * S->K[i][1];
    }
    if (gx) *gx = dx;
    if (gz) *gz = dz;
    return y;
}

static void seaPuff(const Sea *S, const double *p, const double *v0, double spd, double sz, int n, double up);
static int SEA_SWB; /* 이번 틱에 섞이며 튄 물방울 수 (많이 쏟아져도 물보라가 넘치지 않게) */

/* Fluwery 입자가 바다 · 호수 수면 아래 → 1 (그 물이 큰 물에 섞임 · 빠르게 떨어졌으면 작은 물보라) */
static int seaSwallow(const double *x, const double *v) {
    for (int i = 0; i < nSEAS; i++) {
        Sea *S = SEAS[i];
        if (x[1] > S->lv + S->wh + 0.05) continue;
        if (S->lake) {
            if (!S->msk || x[0] < S->bb[0] || x[0] >= S->bb[1] || x[2] < S->bb[2] || x[2] >= S->bb[3]) continue;
            int a = (int)((x[0] - S->mx0) / (S->mc * S->bs)), b = (int)((x[2] - S->mz0) / (S->mc * S->bs));
            if (a < 0 || b < 0 || a >= S->bw || b >= S->bh || !S->msk[a + b * S->bw]) continue;
        }
        Obj *o = obj_get(S->id);
        if (!o || o->dead || o->off) continue;
        double dep;
        double k = seaDepthK(S, x[0], x[2], &dep);
        if (dep <= 0) continue;
        if (x[1] > S->lv + k * seaH(S, x[0], x[2], 0, NULL, NULL) - 0.01) continue;
        double vy = -v[1];
        if (SEA_SPLASH && vy > 2.5 && SEA_SWB < 40) {
            SEA_SWB++;
            double p[3] = {x[0], S->lv, x[2]}, v0[3] = {v[0] * 0.2, 0, v[2] * 0.2};
            seaPuff(S, p, v0, fmin(4, vy * 0.35), 0.1, 1, 0.6);
        }
        return 1;
    }
    return 0;
}

double sea_wave_at(const Sea *S, double x, double z) {
    double k = seaDepthK(S, x, z, NULL);
    return S->lv + k * seaH(S, x, z, 0, NULL, NULL);
}

static void seaCap(Sea *S, int nt) {
    Model3 *md = S->md;
    Part3 *pt = &md->p[0];
    if (nt <= S->tcap) return;
    int c2 = S->tcap ? S->tcap : 4096;
    while (c2 < nt) c2 *= 2;
    md->v = jb_realloc(md->v, sizeof(double) * 3 * (c2 * 3 + 1));
    pt->t = jb_realloc(pt->t, sizeof(int) * 3 * (c2 + 1));
    pt->uv = jb_realloc(pt->uv, sizeof(float) * 6 * (c2 + 1));
    pt->nrm = jb_realloc(pt->nrm, sizeof(float) * 9 * (c2 + 1));
    pt->fm = jb_realloc(pt->fm, sizeof(float) * 3 * (c2 + 1));
    /* u = 8192: 셰이더가 수면임을 앎 (빛 그물) */
    for (int k = S->tcap; k < c2; k++) {
        pt->t[k][0] = k * 3;
        pt->t[k][1] = k * 3 + 1;
        pt->t[k][2] = k * 3 + 2;
        for (int q = 0; q < 6; q++) pt->uv[k][q] = q & 1 ? 0 : 8192;
    }
    S->tcap = c2;
}

/* ---- 물살 흔적 (tra.setSplash): 콜라이더가 수면을 휘저은 자리마다 흰 자국 하나 — 퍼지며 옅어짐
 *   tra.setQuality 0 = 물방울만 · 1 = 옅은 거품 (수면에 눕힌 둥근 자국) · 2 = 화소마다 부서진 거품 · 3 = 거기에 뿌연
 *     물 · 번지는 고리 (기본 그리기는 늘 1 의 거품) ---- */
#define WK_MAX 64
#define WK_LIFE 3.4

/* WKT = 물의 시계 (초) */
typedef struct {
    const Sea *S;
    double x, z, r, a, t;
} Wake;

static Wake WK[WK_MAX];
static int WKi;
static double WKT;

static int wkNow(const Wake *w, double *r, double *a) {
    if (!w->S) return 0;
    double g = (WKT - w->t) / WK_LIFE;
    if (g < 0 || g >= 1) return 0;
    *r = w->r * (1 + 1.3 * g);
    *a = w->a * (1 - g) * sqrt(1 - g) * fmin(1, g * 24 + 0.25);
    return *a > 0.01;
}

double sea_wave_at(const Sea *S, double x, double z);

static void wkAdd(const Sea *S, double x, double z, double r, double a) {
    WK[WKi] = (Wake){S, x, z, r, a, WKT};
    WKi = (WKi + 1) % WK_MAX;
}

double sea_wave_any(double x, double z) {
    for (int i = 0; i < WK_MAX; i++)
        if (WK[i].S) return sea_wave_at(WK[i].S, x, z);
    return 0;
}

int sea_wakes(double (*w)[4], int max) { /* 셰이더로 보낼 자국 (가깝고 짙은 것부터) */
    int n = 0;
    double sc[WK_MAX];
    if (!SEA_SPLASH || max > WK_MAX) return 0;
    for (int i = 0; i < WK_MAX; i++) {
        double r, a;
        if (!wkNow(&WK[i], &r, &a)) continue;
        double s = a * r / (4 + hypot(WK[i].x - CAM3.eye[0], WK[i].z - CAM3.eye[2]));
        int k = n < max ? n : max - 1;
        if (n >= max && sc[k] >= s) continue;
        while (k > 0 && sc[k - 1] < s) {
            sc[k] = sc[k - 1];
            memcpy(w[k], w[k - 1], sizeof w[0]);
            k--;
        }
        sc[k] = s;
        w[k][0] = WK[i].x;
        w[k][1] = WK[i].z;
        w[k][2] = r;
        w[k][3] = a;
        if (n < max) n++;
    }
    return n;
}

typedef struct {
    double p[3], n[3], f;
} SeaV;

static void seaVert(const Sea *S, double x, double z, const double *eye, SeaV *v) {
    double dep, k = seaDepthK(S, x, z, &dep), far = hypot(x - eye[0], z - eye[2]), gx, gz,
                h = seaH(S, x, z, far, &gx, &gz);
    v->p[0] = x;
    v->p[1] = S->lv + k * h;
    v->p[2] = z;
    gx *= k;
    gz *= k;
    double l = sqrt(gx * gx + 1 + gz * gz);
    v->n[0] = -gx / l;
    v->n[1] = 1 / l;
    v->n[2] = -gz / l;
    double sh = dep < 1e8 ? 1 - fmin(1, fmax(0, dep / (0.3 + 1.5 * S->wh))) : 0; /* 물가 거품 띠 */
    double cr = S->wh > 0 ? fmax(0, (h / (S->wh * 0.5 + 1e-9)) - 0.75) * 1.6 : 0; /* 파도 마루 거품 */
    v->f = fmin(1, sh * (0.65 + 0.35 * sin(S->t * 1.7 + dep * 3)) + cr * k);
}

static void seaTri(Sea *S, int *nt, const SeaV *a, const SeaV *b, const SeaV *c) {
    seaCap(S, *nt + 1);
    double(*o)[3] = S->md->v + (long)*nt * 3;
    const SeaV *p[3] = {a, b, c};
    double e1[3] = {b->p[0] - a->p[0], b->p[1] - a->p[1], b->p[2] - a->p[2]},
           e2[3] = {c->p[0] - a->p[0], c->p[1] - a->p[1], c->p[2] - a->p[2]}, n[3];
    cross3(e1, e2, n);
    if (n[1] < 0) {
        const SeaV *t = p[1];
        p[1] = p[2];
        p[2] = t;
    } /* 앞면 = 위 */
    float *N = S->md->p[0].nrm[*nt], *Fm = S->md->p[0].fm[*nt];
    for (int q = 0; q < 3; q++) {
        for (int k = 0; k < 3; k++) {
            o[q][k] = p[q]->p[k] - S->P[k];
            N[q * 3 + k] = (float)p[q]->n[k];
        }
        Fm[q] = (float)p[q]->f;
    }
    (*nt)++;
}

static double seaRange(void) {
    extern double OJE_EXR;
    return OJE_EXR > 0 ? fmax(400, OJE_EXR * 1.2) : 3000;
}

static void seaMesh(
    Sea *S) { /* 바다: 카메라 둘레 격자 (u ∈ [-1, 1] → 거리 R·|u|^2.5) · 호수: 물 칸 묶음 (bs × bs 칸) */
    const double *eye = CAM3.eye;
    int nt = 0;
    static SeaV *VV;
    static int cv;
    if (!S->lake) {
        int N = SEA_N;
        if (N * N > cv) {
            cv = N * N;
            VV = jb_realloc(VV, sizeof(SeaV) * cv);
        }
        double R = seaRange(), sn = R * pow(2.0 / (N - 1), 2.5);
        if (sn < 0.25) sn = 0.25;
        /* 가까운 칸 크기에 맞춰 옮김 (물결이 헤엄치지 않게) */
        double ex = floor(eye[0] / sn + 0.5) * sn, ez = floor(eye[2] / sn + 0.5) * sn;
        for (int j = 0; j < N; j++)
            for (int i = 0; i < N; i++) {
                double u = i * 2.0 / (N - 1) - 1, w = j * 2.0 / (N - 1) - 1,
                       x = ex + (u < 0 ? -1 : 1) * R * pow(fabs(u), 2.5),
                       z = ez + (w < 0 ? -1 : 1) * R * pow(fabs(w), 2.5);
                seaVert(S, x, z, eye, &VV[i + j * N]);
            }
        for (int j = 0; j < N - 1; j++)
            for (int i = 0; i < N - 1; i++) {
                SeaV *a = &VV[i + j * N], *b = &VV[i + 1 + j * N], *c = &VV[i + (j + 1) * N],
                     *d = &VV[i + 1 + (j + 1) * N];
                if (a->p[1] < S->lv - 50 && d->p[1] < S->lv - 50) continue;
                seaTri(S, &nt, a, b, d);
                seaTri(S, &nt, a, d, c);
            }
        S->bb[0] = ex - R;
        S->bb[1] = ex + R;
        S->bb[2] = ez - R;
        S->bb[3] = ez + R;
    } else if (S->msk) {
        int W = S->bw + 1, Hh = S->bh + 1;
        if (W * Hh > cv) {
            cv = W * Hh;
            VV = jb_realloc(VV, sizeof(SeaV) * cv);
        }
        static unsigned char *use;
        static int cu;
        if (W * Hh > cu) {
            cu = W * Hh;
            use = jb_realloc(use, cu);
        }
        memset(use, 0, (size_t)W * Hh);
        double bsz = S->mc * S->bs;
        for (int j = 0; j < S->bh; j++)
            for (int i = 0; i < S->bw; i++)
                if (S->msk[i + j * S->bw]) {
                    use[i + j * W] = use[i + 1 + j * W] = use[i + (j + 1) * W] = use[i + 1 + (j + 1) * W] = 1;
                }
        for (int j = 0; j < Hh; j++)
            for (int i = 0; i < W; i++)
                if (use[i + j * W]) seaVert(S, S->mx0 + i * bsz, S->mz0 + j * bsz, eye, &VV[i + j * W]);
        for (int j = 0; j < S->bh; j++)
            for (int i = 0; i < S->bw; i++)
                if (S->msk[i + j * S->bw]) {
                    SeaV *a = &VV[i + j * W], *b = &VV[i + 1 + j * W], *c = &VV[i + (j + 1) * W],
                         *d = &VV[i + 1 + (j + 1) * W];
                    seaTri(S, &nt, a, b, d);
                    seaTri(S, &nt, a, d, c);
                }
    }
    Model3 *md = S->md;
    md->p[0].ntri = nt;
    md->nv = nt * 3;
    md->rad = 0;
    md->bbV = NULL;
}

/* 호수: 가운데 칸에서 수면보다 낮은 땅을 이어 채움 (가운데를 덮는 지형 안 · 고운 칸 최대 1024²) → 묶음 칸 bs × bs */
static void seaFlood(Sea *S, double cx, double cz) {
    Terra *T = NULL;
    for (int i = 0; i < nTERS; i++) {
        Terra *U = TERS[i];
        if (U->o && !U->o->dead && cx >= U->lo[0] && cx <= U->lo[0] + U->ext[0] && cz >= U->lo[2] &&
            cz <= U->lo[2] + U->ext[2])
            T = U;
    }
    free(S->msk);
    S->msk = NULL;
    if (!T) return;
    double c = fmax(fmax(T->dx, T->dz), fmax(T->ext[0], T->ext[2]) / 1024);
    int gw = (int)ceil(T->ext[0] / c), gh = (int)ceil(T->ext[2] / c);
    if (gw < 1) gw = 1;
    if (gh < 1) gh = 1;
    unsigned char *f = jb_calloc((size_t)gw * gh);
    int *q = jb_alloc(sizeof(int) * (size_t)gw * gh), qh = 0, qt = 0;
#define WET(i, j) \
    ({ \
        double _y; \
        ter_at(T, T->lo[0] + ((i) + 0.5) * c, T->lo[2] + ((j) + 0.5) * c, &_y, NULL); \
        _y < S->lv; \
    })
    int i0 = (int)((cx - T->lo[0]) / c), j0 = (int)((cz - T->lo[2]) / c);
    if (i0 >= gw) i0 = gw - 1;
    if (j0 >= gh) j0 = gh - 1;
    if (WET(i0, j0)) {
        f[i0 + j0 * gw] = 1;
        q[qt++] = i0 + j0 * gw;
    }
    int lo[2] = {i0, j0}, hi[2] = {i0, j0};
    while (qh < qt) {
        int k = q[qh++], i = k % gw, j = k / gw;
        static const int D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        if (i < lo[0]) lo[0] = i;
        if (i > hi[0]) hi[0] = i;
        if (j < lo[1]) lo[1] = j;
        if (j > hi[1]) hi[1] = j;
        for (int d = 0; d < 4; d++) {
            int a = i + D[d][0], b = j + D[d][1];
            if (a < 0 || b < 0 || a >= gw || b >= gh || f[a + b * gw]) continue;
            if (WET(a, b)) {
                f[a + b * gw] = 1;
                q[qt++] = a + b * gw;
            } else f[a + b * gw] = 2;
        }
    }
#undef WET
    free(q);
    if (!qt) {
        free(f);
        return;
    }
    lo[0] = lo[0] > 0 ? lo[0] - 1 : 0;
    lo[1] = lo[1] > 0 ? lo[1] - 1 : 0;
    hi[0] = hi[0] < gw - 1 ? hi[0] + 1 : gw - 1;
    hi[1] = hi[1] < gh - 1 ? hi[1] + 1 : gh - 1;
    int ew = hi[0] - lo[0] + 1, eh = hi[1] - lo[1] + 1, bs = (int)ceil(fmax(ew, eh) / 192.0);
    if (bs < 1) bs = 1;
    S->bs = bs;
    S->bw = (ew + bs - 1) / bs;
    S->bh = (eh + bs - 1) / bs;
    S->mc = c;
    S->mx0 = T->lo[0] + lo[0] * c;
    S->mz0 = T->lo[2] + lo[1] * c;
    S->msk = jb_calloc((size_t)S->bw * S->bh);
    /* 물 칸 + 물에 닿은 마른 칸 (테두리가 지형 밑으로 들어감) */
    for (int j = lo[1]; j <= hi[1]; j++)
        for (int i = lo[0]; i <= hi[0]; i++) {
            if (!f[i + j * gw]) continue;
            S->msk[(i - lo[0]) / bs + (j - lo[1]) / bs * S->bw] = 1;
        }
    S->bb[0] = S->mx0;
    S->bb[1] = S->mx0 + S->bw * bs * c;
    S->bb[2] = S->mz0;
    S->bb[3] = S->mz0 + S->bh * bs * c;
    free(f);
}

static void seaRefill(Sea *S) { /* 호수를 지금 지형으로 다시 채움 (수면 높이 그대로 · 가운데가 마르면 빈 호수) */
    int had = S->msk != NULL;
    seaFlood(S, S->cx, S->cz);
    seaMesh(S);
    redraw();
    if (had && !S->msk) rt_sys("⚠ 호수 '%s' 의 가운데 땅이 수면 (%g) 보다 높아져 물이 비었습니다", S->id, S->lv);
}

static void seaMake(Node *c, const char *in, int lake, const double *cxz, double lv, const char *color, double clar) {
    Sea *S = seaOf(in);
    if (!S) {
        S = jb_calloc(sizeof(Sea));
        S->id = in;
        SEAS = jb_realloc(SEAS, sizeof(Sea *) * (nSEAS + 1));
        SEAS[nSEAS++] = S;
        /* 처음 = 잔잔한 물결 (tra.setWave 로 바꿈) */
        S->wh = 0.15;
        S->wd[0] = 1;
        S->wd[1] = 0;
        S->ws = 3;
        S->wr = 0.5;
        S->pk = 1;
        S->ps = 2;
        S->pv = 1;
        seaWaves(S);
        Model3 *md = jb_calloc(sizeof(Model3));
        md->name = lake ? "lake" : "sea";
        md->wat = 1;
        md->wf0 = 0.02f;
        md->np = 1;
        md->p = jb_calloc(sizeof(Part3));
        S->md = md;
    }
    S->lake = lake;
    S->lv = lv;
    S->clar = clar;
    snprintf(S->color, sizeof S->color, "%s", color);
    S->P[0] = lake ? cxz[0] : 0;
    S->P[1] = lv;
    S->P[2] = lake ? cxz[1] : 0;
    S->cx = S->P[0];
    S->cz = S->P[2];
    if (lake) seaFlood(S, cxz[0], cxz[1]);
    else {
        free(S->msk);
        S->msk = NULL;
    }
    double one[3] = {1, 1, 1};
    Obj *o = modelPut(in, S->md, S->P, one, color, c);
    if (o && o->m3) o->m3->smo = 1;
    seaMesh(S);
    redraw();
}

static void seaTick(void) { /* 프레임마다: 시간 · 격자 (보이는 물만) */
    SEA_SWB = 0;
    {
        double w = 0, hh = 0;
        rd_size(&w, &hh);
        double fv = CAM3.fov > 1 ? CAM3.fov : 60;
        if (hh > 1) SEA_FPX = hh / (2 * tan(fv * 3.14159265358979 / 360));
    }
    static double last;
    double now = perf_now(), dt = last ? (now - last) / 1000 : 0;
    last = now;
    if (dt > 0.1) dt = 0.1;
    /* 지형 높이가 바뀌면 호수를 다시 채움 (붓으로 끄는 동안은 0.1 초에 한 번 · 마지막 변경은 반드시) */
    {
        extern unsigned long TER_SHAPE_GEN;
        static int pend;
        if (TER_SHAPE_GEN != LAKE_GEN) pend = 1;
        if (pend && LAKE_AUTO && now - LAKE_T >= 100) {
            pend = 0;
            LAKE_GEN = TER_SHAPE_GEN;
            LAKE_T = now;
            for (int i = 0; i < nSEAS; i++)
                if (SEAS[i]->lake) seaRefill(SEAS[i]);
        }
        if (!LAKE_AUTO) LAKE_GEN = TER_SHAPE_GEN;
    }
    WKT += dt;
    for (int i = 0; i < nSEAS; i++) {
        Sea *S = SEAS[i];
        Obj *o = obj_get(S->id);
        if (!o || o->dead || o->m3 == NULL || o->m3->model != S->md) continue;
        S->t += dt;
        S->pt += dt * S->pv;
        if (!o->off) {
            seaMesh(S);
            redraw();
        }
    }
}

int sea_pattern(const Model3 *md, double *k) {
    for (int i = 0; i < nSEAS; i++)
        if (SEAS[i]->md == md) {
            k[0] = SEAS[i]->pk;
            k[1] = SEAS[i]->pt;
            k[2] = SEAS[i]->ps;
            return 1;
        }
    return 0;
}

/* 물속 빛기둥 (opx.setWaterRay): 눈이 들어 있는 물의 물결 — O = 파마다 (Kx, Kz, 위상, 높이) · W = 수면 높이 · 뿌연
 * 정도 · 빛이 모이는 깊이 */
int sea_rays(const double *eye, float *O, double *W) {
    for (int q = 0; q < nSEAS; q++) {
        Sea *S = SEAS[q];
        Obj *o = obj_get(S->id);
        if (!o || o->dead || o->off || eye[0] < S->bb[0] || eye[0] > S->bb[1] || eye[2] < S->bb[2] ||
            eye[2] > S->bb[3] || eye[1] >= S->lv)
            continue;
        double K[SEA_NW][2], A[SEA_NW], P[SEA_NW], r2 = 0;
        int n = 0;
        for (int i = 0; i < SEA_NW; i++)
            if (S->A[i] > 0 && S->lam[i] > 0.3 && S->lam[i] < 7) {
                K[n][0] = S->K[i][0];
                K[n][1] = S->K[i][1];
                A[n] = S->A[i];
                P[n++] = fmod(S->ph[i] - S->om[i] * S->t, 2 * M_PI);
            }
        /* 잔잔한 물 · 아주 긴 파도 = 잔물결로 */
        if (n < 4)
            for (n = 0; n < 8; n++) {
                double lam = 3.2 * pow(0.8, n), th = seaHash(n, 3) * 2 * M_PI, k = 2 * M_PI / lam;
                K[n][0] = k * cos(th);
                K[n][1] = k * sin(th);
                A[n] = lam * lam * 0.004;
                P[n] = fmod(seaHash(n, 5) * 6.2831853 - sqrt(BOX_G * k) * 0.5 * S->t, 2 * M_PI);
            }
        for (int i = 0; i < n; i++) {
            double c = A[i] * (K[i][0] * K[i][0] + K[i][1] * K[i][1]);
            r2 += c * c / 2;
        }
        /* 빛이 모이는 깊이를 1.2 ~ 5 로 */
        double F = 1 / (0.25 * 2 * sqrt(fmax(r2, 1e-12))), m = F > 5 ? F / 5 : F < 1.2 ? F / 1.2 : 1;
        for (int i = 0; i < n; i++) {
            O[i * 4] = (float)K[i][0];
            O[i * 4 + 1] = (float)K[i][1];
            O[i * 4 + 2] = (float)P[i];
            O[i * 4 + 3] = (float)(A[i] * m);
        }
        W[0] = S->lv;
        W[1] = S->clar > 0 ? 3 / S->clar : 0.12;
        W[2] = F / m;
        unsigned r = 40, g = 90, b = 120;
        if (S->color[0] == '#') sscanf(S->color + 1, "%02x%02x%02x", &r, &g, &b);
        W[3] = r / 255.0;
        W[4] = g / 255.0;
        W[5] = b / 255.0;
        return n;
    }
    return 0;
}

double sea_clock(void) { return nSEAS ? SEAS[0]->t : 0; }

int sea_waters(double (*w)[9], const Model3 **md,
               int max) { /* 물 목록 (맑기 · 물속 안개 · 그림) — flu_waters 뒤에 붙음 */
    int n = 0;
    for (int q = 0; q < nSEAS && n < max; q++) {
        Sea *S = SEAS[q];
        if (S->clar <= 0) continue;
        Obj *o = obj_get(S->id);
        if (!o || o->dead || o->off || !o->m3 || o->m3->model != S->md) continue;
        unsigned r = 40, g = 90, b = 120;
        if (S->color[0] == '#') sscanf(S->color + 1, "%02x%02x%02x", &r, &g, &b);
        double *W = w[n];
        W[0] = S->bb[0];
        W[1] = S->bb[1];
        W[2] = S->bb[2];
        W[3] = S->bb[3];
        W[4] = S->lv;
        W[5] = 3 / S->clar;
        W[6] = r;
        W[7] = g;
        W[8] = b;
        md[n] = S->md;
        n++;
    }
    return n;
}

static unsigned SEA_RNG = 0x2545f491u;

static double seaRnd(void) {
    SEA_RNG ^= SEA_RNG << 13;
    SEA_RNG ^= SEA_RNG >> 17;
    SEA_RNG ^= SEA_RNG << 5;
    return (SEA_RNG & 0xffffff) / 16777216.0;
}

/* 물방울 n 개 (setParticle 과 같은 입자 · 중력 · 부딪힘) */
static void seaPuff(const Sea *S, const double *p, const double *v0, double spd, double sz, int n, double up) {
    unsigned r = 40, g = 90, b = 120;
    if (S->color[0] == '#') sscanf(S->color + 1, "%02x%02x%02x", &r, &g, &b);
    r = (r + 3 * 235) / 4;
    g = (g + 3 * 242) / 4;
    b = (b + 3 * 245) / 4; /* 물색이 조금 섞인 흰 물보라 */
    for (int i = 0; i < n; i++) {
        Ptc *q;
        if (nPTCL < PTC_MAX) q = &PTCL[nPTCL++];
        else q = &PTCL[(int)(seaRnd() * PTC_MAX) % PTC_MAX];
        double a = seaRnd() * 6.283185307, cz = up + (1 - up) * seaRnd(), rr = sqrt(fmax(0, 1 - cz * cz)),
               s = spd * (0.35 + 0.65 * seaRnd());
        double d[3] = {rr * cos(a), cz, rr * sin(a)};
        for (int k = 0; k < 3; k++) {
            q->p[k] = (float)(p[k] + d[k] * sz * 0.4 * (k == 1 ? 0 : 1));
            q->v[k] = (float)(d[k] * s + v0[k] * 0.3);
        }
        double ps = (0.08 + 0.1 * sz) * (0.6 + 0.8 * seaRnd());
        q->age = 0;
        q->life = (float)(0.6 + 0.7 * seaRnd());
        q->s[0] = q->s[1] = (float)ps;
        q->uv[0] = q->uv[1] = 0;
        q->uv[2] = q->uv[3] = 1;
        q->c[0] = (unsigned char)r;
        q->c[1] = (unsigned char)g;
        q->c[2] = (unsigned char)b;
        q->dim = 3;
        q->grav = 1;
        q->col = 0;
        q->img = NULL;
    }
    redraw();
}

/* 몸이 수면을 뚫고 들어가면 물보라 · 물 위를 빠르게 지나면 물살 */
static void seaSplash(const Sea *S, Obj *o, const double *c, const double *ah, double h) {
    M3 *m = o->m3;
    double wy = sea_wave_at(S, c[0], c[2]), bot = c[1] - ah[1], top = c[1] + ah[1], *v = m->bvel;
    int in = bot < wy, was = m->bspl > 0;
    m->bspl = in ? 1 : 0;
    double sz = fmax(ah[0], ah[2]);
    if (sz > 20) sz = 20;
    /* 수면 가까이에서 움직이는 몸: 간 만큼 (제자리에서 휘저으면 0.22 초마다) 자국 하나 */
    if (TRA_QLT >= 1 && in && top > wy - 0.25 - 0.5 * ah[1]) {
        double spin = sqrt(dot3g(m->bw, m->bw)) * sz, sp = hypot(v[0], v[2]) + 0.7 * fabs(v[1]) + 0.6 * spin,
               r = 0.75 * sz + 0.18, d = hypot(c[0] - m->wkx, c[2] - m->wkz);
        if (sp > 0.35 && (d > 0.55 * r || WKT - m->wkt > 0.22 || m->wkt > WKT)) {
            m->wkx = c[0];
            m->wkz = c[2];
            m->wkt = WKT;
            wkAdd(S, c[0], c[2], r * (!was && v[1] < -1.5 ? 1.7 : 1), fmin(1, 0.22 + sp / 4));
        }
    }
    if (in && !was && v[1] < -1.5) { /* 들어감: 빠르기 · 크기만큼 */
        double spd = fmin(25, 0.45 * -v[1] + 1), p[3] = {c[0], wy, c[2]};
        int n = (int)fmin(260, 18 + 9 * -v[1] * sqrt(sz + 0.2));
        seaPuff(S, p, v, spd, sz + 0.3, n, 0.55);
        if (ENVON("JDH_SPLDBG")) fprintf(stderr, "[splash] %s n %d v %.2f t %.0f\n", o->id, n, v[1], perf_now());
    } else if (in && top > wy - 0.05) { /* 물 위를 지남: 옆 빠르기 3 넘으면 물살 (초당 빠르기 × 6 개) */
        double vh = hypot(v[0], v[2]), v0_ = TRA_QLT >= 3 ? 0.7 : TRA_QLT == 2 ? 1.2 : 3;
        if (vh > v0_) {
            double want = (TRA_QLT >= 2 ? (vh - v0_) * 9 + 1 : vh * 6) * h * (0.5 + sz);
            int n = (int)want;
            if (seaRnd() < want - n) n++;
            if (n) {
                double p[3] = {c[0] - v[0] / vh * ah[0], wy, c[2] - v[2] / vh * ah[2]}, v0[3] = {0, 0, 0};
                seaPuff(S, p, v0, fmin(8, 0.25 * vh + 0.8), sz * 0.6 + 0.2, n, 0.7);
            }
        }
    }
}

/* jook.setFloat: 몸 아래 3 × 3 점의 물 높이로 부력 (기울임 포함) + 물 저항 */
static void seaForces(Obj **B, int nb, double h) {
    if (!nSEAS) return;
    double g = BOX_G * boxGrav;
    for (int j = 0; j < nb; j++) {
        Obj *o = B[j];
        M3 *m = o->m3;
        if (m->btrig) continue;
        int fixd = m->gpar || bodyInvM(o) == 0;
        if (fixd && !m->gpar && !m->bkin) continue;
        double c[3], R[9];
        bodyC(o, c);
        bodyR(o, R);
        int ball = m->body == 2;
        double hx[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2};
        double ah[3];
        for (int a = 0; a < 3; a++)
            ah[a] = ball ? m->brad : fabs(R[3 * a]) * hx[0] + fabs(R[3 * a + 1]) * hx[1] + fabs(R[3 * a + 2]) * hx[2];
        Sea *S = NULL;
        for (int i = 0; i < nSEAS && !S; i++) {
            Sea *T = SEAS[i];
            Obj *so = obj_get(T->id);
            if (!so || so->dead || so->off) continue;
            if (T->lake && (c[0] < T->bb[0] || c[0] > T->bb[1] || c[2] < T->bb[2] || c[2] > T->bb[3])) continue;
            if (c[1] - ah[1] < T->lv + T->wh + 1) S = T;
        }
        if (!S) {
            m->bspl = 0;
            continue;
        }
        if (SEA_SPLASH) seaSplash(S, o, c, ah, h);
        if (fixd || !(m->bflt > 0)) continue;
        int N = ball ? 1 : 3;
        double fr = 0, tq[3] = {0, 0, 0}, wsum = 0;
        for (int b = 0; b < N; b++)
            for (int a = 0; a < N; a++) {
                double l[3] = {N > 1 ? (a - 1) * hx[0] * 0.8 : 0, 0, N > 1 ? (b - 1) * hx[2] * 0.8 : 0}, r[3];
                mvR(R, l, r);
                double px = c[0] + r[0], pz = c[2] + r[2], py = c[1] + r[1], wy = sea_wave_at(S, px, pz);
                if (S->lake) {
                    int bi = (int)((px - S->mx0) / (S->mc * S->bs)), bj = (int)((pz - S->mz0) / (S->mc * S->bs));
                    if (bi < 0 || bj < 0 || bi >= S->bw || bj >= S->bh || !S->msk[bi + bj * S->bw]) continue;
                }
                double f = (wy - (py - ah[1])) / (2 * ah[1]);
                f = f < 0 ? 0 : f > 1 ? 1 : f;
                if (ball) f = f * f * (3 - 2 * f); /* 공: 잠긴 부피 몫 (구 꼴) */
                double F = g / m->bflt * f / (N * N); /* 단위 질량마다 힘 */
                fr += f / (N * N);
                wsum += 1;
                double fv[3] = {0, F, 0}, t[3];
                cross3(r, fv, t);
                for (int k = 0; k < 3; k++) tq[k] += t[k];
            }
        if (fr <= 0) continue;
        m->bvel[1] += g / m->bflt * fr * h;
        (void)wsum;
        double dr = exp(-h * (0.8 + 2.5 * fr));
        m->bvel[1] *= dr;
        double dh = exp(-h * (0.3 + 1.2 * fr));
        m->bvel[0] *= dh;
        m->bvel[2] *= dh;
        if (m->brot) { /* 기울임: 회전 관성 ≈ 상자 (m (b² + c²) / 3) */
            double I[3] = {(hx[1] * hx[1] + hx[2] * hx[2]) / 3 + 1e-6, (hx[0] * hx[0] + hx[2] * hx[2]) / 3 + 1e-6,
                           (hx[0] * hx[0] + hx[1] * hx[1]) / 3 + 1e-6};
            for (int k = 0; k < 3; k++) m->bw[k] += tq[k] / I[k] * h;
            double q = exp(-h * (0.6 + 3 * fr));
            for (int k = 0; k < 3; k++) m->bw[k] *= q;
        }
    }
}

static int seaCall(Node *c, Env *env, const char *n) {
    if (IS("setSea") || IS("setLake")) {
        int lake = IS("setLake"), a = 0;
        const char *in = jb_in(idArg(c, a++, env));
        double xz[2] = {0, 0};
        if (lake) mat12(c->args.v[a++], env, xz);
        double lv = numArg(c->args.v[a], env);
        if (!isfinite(lv)) RT(c->args.v[a], "수면 높이가 숫자가 아닙니다");
        a++;
        char color[8];
        colorArg(c->args.v[a++], env, color);
        double cl = numArg(c->args.v[a], env);
        if (!(cl >= 0 && cl <= 1e5))
            RT(c->args.v[a], "맑기는 0 ~ 100000 입니다 (보이는 거리 · 0 = 안 비침 · 받은 값: %g)", cl);
        seaMake(c, in, lake, xz, lv, color, cl);
        if (lake) {
            Sea *S = seaOf(in);
            if (S && !S->msk)
                RT(c->args.v[1],
                   "그 자리에는 수면 (%g) 보다 낮은 지형이 없습니다 — 지형 위 낮은 곳을 가운데로 주십시오", lv);
        }
        return S_OK;
    }
    if (IS("setQuality")) { /* tra.setQuality(0 ~ 3) — 바다 · 호수의 물빛 단계 */
        int k = (int)numArg(c->args.v[0], env);
        if (k < 0 || k > 3) RT(c->args.v[0], "품질은 0 ~ 3 입니다 (받은 값: %d)", k);
        TRA_QLT = k;
        redraw();
        return S_OK;
    }
    if (IS("setWaterPattern")) { /* tra.setWaterPattern("id", 세기, 크기, 빠르기) — 수면의 빛 그물 (tra.setQuality 2 이상에서 보임) */
        const char *in = jb_in(idArg(c, 0, env));
        Sea *S = seaOf(in);
        if (!S)
            RT(c->args.v[0], "'%s' 은(는) 바다 · 호수가 아닙니다 (tra.setSea · tra.setLake 로 먼저 만드십시오)", in);
        double k = numArg(c->args.v[1], env), sz = numArg(c->args.v[2], env), v = numArg(c->args.v[3], env);
        if (!(k >= 0 && k <= 3)) RT(c->args.v[1], "무늬 세기는 0 ~ 3 입니다 (0 = 없음 · 받은 값: %g)", k);
        if (!(sz >= 0.1 && sz <= 200))
            RT(c->args.v[2], "무늬 크기는 0.1 ~ 200 입니다 (그물 한 칸의 너비 · 받은 값: %g)", sz);
        if (!(v >= 0 && v <= 20))
            RT(c->args.v[3], "무늬 빠르기는 0 ~ 20 입니다 (0 = 멈춤 · 1 = 보통 · 받은 값: %g)", v);
        S->pk = k;
        S->ps = sz;
        S->pv = v;
        redraw();
        return S_OK;
    }
    /* tra.AutoMipMap(bit) — 바다 · 호수 물결: 가까운 곳은 자세히 · 먼 곳은 화면에서 너무 잘게 보이는 짧은 파부터 지움
     * (처음 켬) */
    if (IS("AutoMipMap")) {
        SEA_AUTOMIP = numArg(c->args.v[0], env) != 0;
        redraw();
        return S_OK;
    }
    /* tra.setSplash(bit) — 바다 · 호수의 물 튀김 (몸이 들어갈 때 물보라 · 빠르게 지날 때 물살 · 처음 켬) */
    if (IS("setSplash")) {
        SEA_SPLASH = numArg(c->args.v[0], env) != 0;
        return S_OK;
    }
    /* tra.setLakeAuto(bit) — 지형이 바뀌면 호수를 저절로 다시 채움 (처음 켬) */
    if (IS("setLakeAuto")) {
        LAKE_AUTO = numArg(c->args.v[0], env) != 0;
        return S_OK;
    }
    if (IS("refillLake") || IS("setLakeLevel")) { /* tra.refillLake("id") · tra.setLakeLevel("id", 수면 높이) */
        const char *in = jb_in(idArg(c, 0, env));
        Sea *S = seaOf(in);
        if (!S || !S->lake) RT(c->args.v[0], "'%s' 은(는) 호수가 아닙니다 (tra.setLake 로 먼저 만드십시오)", in);
        if (IS("setLakeLevel")) {
            double lv = numArg(c->args.v[1], env);
            if (!isfinite(lv)) RT(c->args.v[1], "수면 높이가 숫자가 아닙니다");
            S->lv = lv;
            S->P[1] = lv;
            Obj *o = obj_get(in);
            if (o) o->pos[1] = lv;
        }
        seaRefill(S);
        return S_OK;
    }
    if (IS("setWave")) {
        const char *in = jb_in(idArg(c, 0, env));
        Sea *S = seaOf(in);
        if (!S)
            RT(c->args.v[0], "'%s' 은(는) 바다 · 호수가 아닙니다 (tra.setSea · tra.setLake 로 먼저 만드십시오)", in);
        double H = numArg(c->args.v[1], env), sp = numArg(c->args.v[3], env), rg = numArg(c->args.v[4], env),
               d[2] = {1, 0};
        if (!(H >= 0 && H <= 100)) RT(c->args.v[1], "파고는 0 ~ 100 입니다 (받은 값: %g)", H);
        if (!(sp >= 0 && sp <= 200)) RT(c->args.v[3], "속도는 0 ~ 200 입니다 (단위/초 · 받은 값: %g)", sp);
        if (!(rg >= 0 && rg <= 1)) RT(c->args.v[4], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", rg);
        Value v = ev(c->args.v[2], env);
        if (v.k == V_MAT && v.u.m->r == 1 && (v.u.m->c == 2 || v.u.m->c == 3)) {
            d[0] = v.u.m->d[0];
            d[1] = v.u.m->d[v.u.m->c - 1];
            double l = hypot(d[0], d[1]);
            if (l < 1e-9) {
                v_free(&v);
                RT(c->args.v[2], "방향 [x, z] 가 0 입니다");
            }
            d[0] /= l;
            d[1] /= l;
        } else if (v.k == V_NUM) {
            double a = v.u.n * D2R;
            d[0] = cos(a);
            d[1] = sin(a);
        } else {
            char *k = kind_txt(v);
            v_free(&v);
            RT(c->args.v[2], "방향에는 각도 (숫자 · 0 = +x · 90 = +z) 나 [x, z] 를 넣습니다 (받은 값: %s)", k);
        }
        v_free(&v);
        S->wh = H;
        S->ws = sp;
        S->wr = rg;
        S->wd[0] = d[0];
        S->wd[1] = d[1];
        seaWaves(S);
        seaMesh(S);
        redraw();
        return S_OK;
    }
    return -1;
}

static int soakSea(Obj *o) { /* 몸이 바다 · 호수에 닿아 있음 (몸의 바닥이 그 자리 수면보다 아래) */
    if (o->m3->body == 3 || o->m3->body == 4) {
        if (o->m3->body == 3)
            FOR_OBJ(p) if (p->kind == OK_M3D && p->m3 && p->m3->gpar == o && p->m3->body && soakSea(p)) return 1;
        return 0;
    }
    M3 *m = o->m3;
    double c[3], R[9];
    bodyC(o, c);
    bodyR(o, R);
    int ball = m->body == 2;
    double hx[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2},
           ay = ball ? m->brad : fabs(R[3]) * hx[0] + fabs(R[4]) * hx[1] + fabs(R[5]) * hx[2];
    for (int i = 0; i < nSEAS; i++) {
        Sea *S = SEAS[i];
        Obj *so = obj_get(S->id);
        if (!so || so->dead || so->off || c[1] - ay > S->lv + S->wh + 0.05) continue;
        if (S->lake) {
            if (!S->msk || c[0] < S->bb[0] || c[0] >= S->bb[1] || c[2] < S->bb[2] || c[2] >= S->bb[3]) continue;
            int a = (int)((c[0] - S->mx0) / (S->mc * S->bs)), b = (int)((c[2] - S->mz0) / (S->mc * S->bs));
            if (a < 0 || b < 0 || a >= S->bw || b >= S->bh || !S->msk[a + b * S->bw]) continue;
        }
        double dep;
        seaDepthK(S, c[0], c[2], &dep);
        if (dep > 0 && c[1] - ay < sea_wave_at(S, c[0], c[2])) return 1;
    }
    return 0;
}

/* 몸이 Fluwery 액체에 닿아 있음: 입자 (간격의 0.7 배 안) · 높이장 (몸의 바닥이 수면보다 아래) */
static int soakFlu(Obj *o) {
    if (o->m3->body == 3 || o->m3->body == 4) {
        if (o->m3->body == 3)
            FOR_OBJ(p) if (p->kind == OK_M3D && p->m3 && p->m3->gpar == o && p->m3->body && soakFlu(p)) return 1;
        return 0;
    }
    M3 *m = o->m3;
    double c[3], R[9];
    bodyC(o, c);
    bodyR(o, R);
    int ball = m->body == 2;
    double hx[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2},
           ay = ball ? m->brad : fabs(R[3]) * hx[0] + fabs(R[4]) * hx[1] + fabs(R[5]) * hx[2];
    for (int q = 0; q < nFLS; q++) {
        Flu *F = FLS[q];
        Obj *fo = obj_get(F->id);
        if (!fo || fo->dead || fo->off) continue;
        double g = 0.7 * F->sp;
        for (int i = 0; i < F->n; i++) {
            double d[3] = {F->x[i * 3] - c[0], F->x[i * 3 + 1] - c[1], F->x[i * 3 + 2] - c[2]}, l[3];
            if (ball) {
                if (dot3g(d, d) < (m->brad + g) * (m->brad + g)) return 1;
                continue;
            }
            mvRT(R, d, l);
            if (fabs(l[0]) < hx[0] + g && fabs(l[1]) < hx[1] + g && fabs(l[2]) < hx[2] + g) return 1;
        }
        if (F->emode == FM_PART || F->fw <= 0 || F->fd <= 0 || F->vol <= 0 || c[0] < F->fx0 || c[0] > F->fx0 + F->fw ||
            c[2] < F->fz0 || c[2] > F->fz0 + F->fd)
            continue;
        double lv = F->emode == FM_HEIGHT && F->hh ? F->y0 + flhS(F, c[0], c[2]) + F->hg : flhLevel(F);
        if (lv > F->y0 + 1e-4 && c[1] - ay < lv && c[1] + ay > F->y0) return 1;
    }
    return 0;
}

Value soak_query(Node *e, Env *env, int flu) { /* tra.isColSoaked("id") · fl.isColSoaked("id") → bit */
    char *id = strArg(e->args.v[0], env);
    Obj *o = obj_get(jb_in(id));
    if (o && !o->dead && (o->kind != OK_M3D || !o->m3 || !o->m3->body))
        RT(e, "'%s' 에 jook 몸이 없습니다 (jook.setBox · setBall 로 먼저 붙이십시오)", id);
    free(id);
    return v_num(o && !o->dead && !o->off && (flu ? soakFlu(o) : soakSea(o)));
}

Value sea_query(Node *e, Env *env) { /* tra.waveAt("id", [x, z]) */
    char *id = strArg(e->args.v[0], env);
    Sea *S = seaOf(jb_in(id));
    free(id);
    double xz[2];
    mat12(e->args.v[1], env, xz);
    if (!S) return v_num(0);
    return v_num(sea_wave_at(S, xz[0], xz[1]));
}
