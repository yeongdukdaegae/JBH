/* render/r05g1_probe.c — 간접광 (opx.setIndirect): 빛을 재는 점들과 광선
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음)
 *   세계에 붙은 점 격자 두 단계 (촘촘한 것 + 네 배 넓은 것) 가 받는 빛 (팔면체 6 × 6 방향) 과 둘레 물체까지의 거리
 *     (14 × 14 방향) 를 기억함
 *   점마다 광선 GI_RAYS 개 → 맞은 자리의 빛 (해 · optix 빛 · 광원 오브젝트 · 발광) + 지난번 격자의 빛 (여러 번 튐)
 *   거리 (평균 · 제곱 평균) 로 벽 너머의 점을 뺌 (체비쇼프) → 빛이 벽을 새지 않음
 *   빛의 셈은 선형 · A = 하늘빛 (amb^2.2) — 하늘이 다 트인 곳은 받는 빛이 정확히 A = 예전 그림 그대로
 *   시간이 아니라 정해진 개수만큼 하므로 (GI_ROWS) 코어 수와 상관없이 결과가 같음 · 다 모이면 멈춤 */
typedef struct {
    double c; /* 간격 */
    int o[3]; /* 첫 점의 칸 번호 */
} GiLv;

static GiLv GIL[GI_LV];
static int (*GIC)[3]; /* 칸마다 지금 담긴 점의 번호 */
static unsigned short *GIN; /* 칸마다 모은 횟수 (0 = 아직) */

/* ---- 광선이 볼 장면 ---- */
typedef struct {
    LzO z;
    float lo[3], hi[3];
    int col, md; /* col = 부분마다 색 (GIP) 의 첫 자리 · md = 모델 표의 번호 */
} GiO;

typedef struct {
    float a[3], e[3];
} GiP; /* 반사율 · 발광 (선형) */

typedef struct {
    const Model3 *md;
    LzB *tr;
    int nt;
} GiM;

static GiO *GIO;
static GiP *GIP;
static GiM GIMD[LZ_TREES];
static int nGIO, capGIO, nGIP, capGIP, nGIMD;
static double GIlo[3], GIhi[3];

typedef struct {
    float lo[3], hi[3];
    int l, n;
} GiB;

static GiB *GIB;
static int *GII, nGIB, capGIB;
static int GI_SA;

static float giLin(double v) { return (float)pow(v < 0 ? 0 : v, 2.2); }

/* 그림의 평균색 (선형) — 그림마다 한 번 */
static const float *giAvg(Img *im) {
    typedef struct {
        const Img *im;
        const unsigned char *px;
        unsigned ver;
        float c[3];
    } Av;

    static Av T[128];
    static int nx;
    static const float W[3] = {0.5f, 0.5f, 0.5f};
    if (!im || !imgLoad(im) || !im->px || im->w < 1 || im->h < 1) return W;
    for (int i = 0; i < 128; i++)
        if (T[i].im == im && T[i].px == im->px && T[i].ver == im->ver) return T[i].c;
    Av *a = &T[nx++ & 127];
    a->im = im;
    a->px = im->px;
    a->ver = im->ver;
    double s[3] = {0, 0, 0}, w = 0;
    size_t n = (size_t)im->w * im->h, st = n / 1024 + 1;
    for (size_t i = 0; i < n; i += st) {
        const unsigned char *p = im->px + i * 4;
        double al = p[3] / 255.0;
        for (int q = 0; q < 3; q++) s[q] += al * giLin(p[q] / 255.0);
        w += al;
    }
    for (int q = 0; q < 3; q++) a->c[q] = (float)(w > 0 ? s[q] / w : 0);
    return a->c;
}

static void m3bound(Model3 *md);

/* 부분마다 색 — 그리기 (render3dIn) 와 같은 차례로 고름 */
static void giCols(GiO *G) {
    Obj *o = G->z.o;
    M3 *m = o->m3;
    const Model3 *md = G->z.md;
    G->col = nGIP;
    if (nGIP + md->np > capGIP) {
        capGIP = (nGIP + md->np) * 2 + 256;
        GIP = jb_realloc(GIP, sizeof(GiP) * (size_t)capGIP);
    }
    for (int pi = 0; pi < md->np; pi++) {
        GiP *P = &GIP[nGIP++];
        const Part3 *pt = &md->p[pi];
        Obj *fo = m->vf ? (pi < m->nvf ? m->vf[pi] : NULL) : pi < m->nf ? faceObj(m, pi) : NULL;
        memset(P, 0, sizeof *P);
        if (fo && (fo->off || fo->alpha == 0)) {
            P->a[0] = -1; /* 뚫린 면 */
            continue;
        }
        Obj *co = fo && !md->own ? fo : o;
        int r, g, b;
        hexRGB(adjHex(co, co == fo ? fo->color : pt->color[0] ? pt->color : o->color), &r, &g, &b);
        double c[3] = {r / 255.0, g / 255.0, b / 255.0}, fl = fluoOf(m, fo);
        for (int q = 0; q < 3; q++) P->a[q] = giLin(G->z.kind == 2 ? G->z.mc[q] : c[q]);
        if (!md->own && fo && fo->hasTex && fo->tex.ref && !(fo->m3 && fo->m3->vsrc)) {
            const float *t = giAvg(adjImg(fo, fo->tex.ref));
            for (int q = 0; q < 3; q++) P->a[q] *= t[q];
        }
        const M3 *gm = fo && fo->m3 && fo->m3->glow > 0 ? fo->m3 : m;
        for (int q = 0; q < 3; q++) {
            P->e[q] = giLin(fmin(4, gm->glow * gm->glowC[q])) + (float)fl * P->a[q];
            P->a[q] = fminf(0.92f, P->a[q] * (float)(1 - fl));
        }
    }
}

static int giCmp(const void *x, const void *y) {
    const GiO *a = &GIO[*(const int *)x], *b = &GIO[*(const int *)y];
    float u = a->lo[GI_SA] + a->hi[GI_SA], v = b->lo[GI_SA] + b->hi[GI_SA];
    return u < v ? -1 : u > v ? 1 : *(const int *)x - *(const int *)y;
}

static void giNode(int i, int s, int n) {
    GiB *B = &GIB[i];
    for (int q = 0; q < 3; q++) {
        B->lo[q] = 1e30f;
        B->hi[q] = -1e30f;
    }
    for (int k = s; k < s + n; k++)
        for (int q = 0; q < 3; q++) {
            B->lo[q] = fminf(B->lo[q], GIO[GII[k]].lo[q]);
            B->hi[q] = fmaxf(B->hi[q], GIO[GII[k]].hi[q]);
        }
    B->l = s;
    B->n = n;
    if (n <= 2) return;
    float e[3] = {B->hi[0] - B->lo[0], B->hi[1] - B->lo[1], B->hi[2] - B->lo[2]};
    GI_SA = e[0] > e[1] ? (e[0] > e[2] ? 0 : 2) : (e[1] > e[2] ? 1 : 2);
    qsort(GII + s, (size_t)n, sizeof *GII, giCmp);
    int c = nGIB;
    nGIB += 2;
    B->l = c;
    B->n = 0;
    giNode(c, s, n / 2);
    giNode(c + 1, s + n / 2, n - n / 2);
}

static unsigned long long giMix(unsigned long long h, const void *p, size_t n) {
    const unsigned char *b = p;
    while (n >= 8) {
        unsigned long long v;
        memcpy(&v, b, 8);
        h = (h ^ v) * 0x9E3779B97F4A7C15ull;
        h ^= h >> 29;
        b += 8;
        n -= 8;
    }
    while (n--) h = (h ^ *b++) * 1099511628211ull;
    return h;
}

/* 장면의 지문 — 물체의 자리 · 모양 · 색 · 빛이 하나라도 바뀌면 달라짐 */
static unsigned long long giSig(DrawList *dl) {
    unsigned long long h = 1469598103934665603ull;
    unsigned g = gfx_obj_gen();
    h = giMix(h, &g, sizeof g);
    for (int i = 0; i < dl->n; i++) {
        const Obj *o = dl->v[i];
        if (o->kind != OK_M3D || !o->m3 || o->ter || o->gas) continue;
        const M3 *m = o->m3;
        if (m->model && (m->model->cave || m->model->liq || m->model->wat)) continue;
        double d[12] = {o->pos[0], o->pos[1], m->z,   o->scale[0], o->scale[1], m->sz,
                        m->rot[0], m->rot[1], m->rot[2], m->glow,    m->metal,    m->fluo};
        h = giMix(h, d, sizeof d);
        h = giMix(h, m->glowC, sizeof m->glowC);
        h = giMix(h, o->color, sizeof o->color);
        int k[4] = {o->alpha, o->off, m->rtr, o->caOn};
        h = giMix(h, k, sizeof k);
        h = giMix(h, &m->model, sizeof m->model);
        if (o->caOn) h = giMix(h, o->ca, sizeof o->ca);
        /* 면마다 색 · 그림 */
        if (m->fco && m->fcg == g && m->nf <= 8)
            for (int f = 0; f < m->nf; f++) {
                const Obj *fo = m->fco[f];
                if (!fo) continue;
                h = giMix(h, fo->color, sizeof fo->color);
                const void *t = fo->hasTex ? (const void *)fo->tex.ref : NULL;
                h = giMix(h, &t, sizeof t);
                int a[2] = {fo->alpha, fo->off};
                h = giMix(h, a, sizeof a);
                if (fo->m3) h = giMix(h, &fo->m3->glow, sizeof fo->m3->glow);
            }
    }
    return h;
}

static unsigned long long giLightSig(void) {
    unsigned long long h = giMix(7, &OLKEY, sizeof OLKEY);
    h = giMix(h, CAM3.light, sizeof CAM3.light);
    h = giMix(h, &CAM3.amb, sizeof CAM3.amb);
    h = giMix(h, &OPX_GI, sizeof OPX_GI);
    for (int t = 0; t < nTERS; t++) {
        const Terra *T = TERS[t];
        if (!T || !T->o) continue;
        h = giMix(h, T->lo, sizeof T->lo);
        h = giMix(h, &T->gver, sizeof T->gver);
        int f = T->o->dead || T->o->off;
        h = giMix(h, &f, sizeof f);
    }
    return h;
}

static int giModel(const Model3 *md) {
    for (int i = 0; i < nGIMD; i++)
        if (GIMD[i].md == md) return i;
    if (nGIMD >= LZ_TREES) return -1;
    int nt = 0;
    for (int p = 0; p < md->np; p++) nt += md->p[p].ntri;
    GIMD[nGIMD].md = md;
    GIMD[nGIMD].nt = nt;
    GIMD[nGIMD].tr = NULL;
    return nGIMD++;
}

/* 장면이 바뀌었을 때만: 물체 · 색 · 물체들의 상자 나무 */
static void giScene(DrawList *dl) {
    nGIO = nGIP = nGIMD = 0;
    for (int q = 0; q < 3; q++) {
        GIlo[q] = 1e30;
        GIhi[q] = -1e30;
    }
    for (int i = 0; i < dl->n; i++) {
        Obj *o = dl->v[i];
        if (nGIO == capGIO) {
            capGIO = capGIO ? capGIO * 2 : 128;
            GIO = jb_realloc(GIO, sizeof(GiO) * (size_t)capGIO);
        }
        GiO *G = &GIO[nGIO];
        if (!lzMake(&G->z, o) || G->z.kind == 1) continue;
        /* 뼈가 있거나 말랑한 것은 모양이 매번 바뀜 → 빛을 받기만 함 */
        const Model3 *md = G->z.md;
        if (md->sk || o->soft) continue;
        G->md = giModel(md);
        if (G->md < 0) continue;
        if (md->bbV != (const void *)md->v || md->bbN != md->nv) m3bound((Model3 *)md);
        for (int q = 0; q < 3; q++) {
            double c = G->z.P[q], e = 0;
            for (int k = 0; k < 3; k++) {
                c += G->z.M[q][k] * G->z.s[k] * (md->bbl[k] + md->bbh[k]) / 2;
                e += fabs(G->z.M[q][k] * G->z.s[k] * (md->bbh[k] - md->bbl[k]) / 2);
            }
            e += 1e-4 * (1 + fabs(c));
            G->lo[q] = (float)(c - e);
            G->hi[q] = (float)(c + e);
            GIlo[q] = fmin(GIlo[q], c - e);
            GIhi[q] = fmax(GIhi[q], c + e);
        }
        giCols(G);
        nGIO++;
    }
    if (capGIB < 2 * nGIO + 2) {
        capGIB = 2 * nGIO + 256;
        GIB = jb_realloc(GIB, sizeof(GiB) * (size_t)capGIB);
        GII = jb_realloc(GII, sizeof(int) * (size_t)capGIB);
    }
    for (int i = 0; i < nGIO; i++) GII[i] = i;
    nGIB = 1;
    if (nGIO) giNode(0, 0, nGIO);
}

/* 광선을 쏘기 전 매번: 모델마다 삼각형 나무 (모양이 바뀌었으면 다시) */
static void giTrees(void) {
    lzTick++;
    for (int i = 0; i < nGIMD; i++) GIMD[i].tr = lzTree(GIMD[i].md);
    for (int i = 0; i < nGIO; i++) GIO[i].z.tr = GIMD[GIO[i].md].tr;
}

/* ---- 광선 ---- */
typedef struct {
    double t, n[3];
    int o, p; /* 물체 · 부분 (o = −1 없음 · −2 지형) */
    const Terra *T;
} GiH;

static double giTer(const Terra *T, const double *o, const double *d, double L, double *n) {
    double y, nn[3], st = fmax(T->dx, T->dz), pt = 0, top = T->lo[1] + T->ext[1];
    if (d[1] > 0 && o[1] > top) return L;
    if (d[1] < 0 && o[1] > top) pt = (top - o[1]) / d[1];
    double ho = hypot(d[0], d[2]);
    if (ho < 0.15) st = fmax(st, 1);
    if (pt == 0 && ter_at(T, o[0], o[2], &y, nn) && o[1] < y) { /* 땅속에서 시작 */
        n[0] = n[2] = 0;
        n[1] = 1;
        return 0;
    }
    for (int k = 0; k < 96 && pt < L; k++) {
        double t = fmin(L, pt + st * (0.6 + k * 0.05)), x = o[0] + d[0] * t, z = o[2] + d[2] * t, h = o[1] + d[1] * t;
        if (d[1] > 0 && h > top) return L;
        if (ter_at(T, x, z, &y, nn) && h < y) {
            double a = pt, b = t;
            for (int j = 0; j < 5; j++) {
                double m = (a + b) / 2;
                if (ter_at(T, o[0] + d[0] * m, o[2] + d[2] * m, &y, nn) && o[1] + d[1] * m < y) {
                    b = m;
                    memcpy(n, nn, sizeof nn);
                } else a = m;
            }
            if (b == t) memcpy(n, nn, sizeof nn);
            return b;
        }
        if (t >= L) return L;
        pt = t;
    }
    return L;
}

/* any = 막혔는지만 (맞으면 바로 끝) */
static int giRay(const double *o, const double *d, double L, int any, GiH *H) {
    double iv[3];
    for (int q = 0; q < 3; q++) iv[q] = 1 / (fabs(d[q]) < 1e-12 ? 1e-12 : d[q]);
    H->t = L;
    H->o = -1;
    if (nGIO) {
        int st[64], sp = 0;
        st[sp++] = 0;
        while (sp) {
            const GiB *b = &GIB[st[--sp]];
            if (!lzBox((const LzBn *)b, o, iv, H->t)) continue;
            if (!b->n) {
                if (sp < 62) {
                    st[sp++] = b->l;
                    st[sp++] = b->l + 1;
                }
                continue;
            }
            for (int k = b->l; k < b->l + b->n; k++) {
                const GiO *G = &GIO[GII[k]];
                double t = H->t, n[3];
                int p;
                if (!G->z.tr && GIMD[G->md].nt > 200) continue;
                if (!lzObjP(&G->z, o, d, &t, n, &p) || GIP[G->col + p].a[0] < 0) continue;
                H->t = t;
                H->o = GII[k];
                H->p = p;
                memcpy(H->n, n, sizeof H->n);
                if (any) return 1;
            }
        }
    }
    for (int t = 0; t < nTERS; t++) {
        const Terra *T = TERS[t];
        if (!T || !T->o || T->o->dead || T->o->off) continue;
        double n[3], x = giTer(T, o, d, H->t, n);
        if (x < H->t) {
            H->t = x;
            H->o = -2;
            H->T = T;
            memcpy(H->n, n, sizeof H->n);
            if (any) return 1;
        }
    }
    return H->o != -1;
}

/* ---- 격자 읽기 ---- */
static inline float giSgn(float x) { return x < 0 ? -1.f : 1.f; }

static void giOct(const float *d, float *u) { /* 방향 → 0 ~ 1 */
    float s = fabsf(d[0]) + fabsf(d[1]) + fabsf(d[2]), x = d[0] / s, z = d[2] / s;
    if (d[1] < 0) {
        float a = (1 - fabsf(z)) * giSgn(x), b = (1 - fabsf(x)) * giSgn(z);
        x = a;
        z = b;
    }
    u[0] = x * 0.5f + 0.5f;
    u[1] = z * 0.5f + 0.5f;
}

static void giDec(float u, float v, float *d) {
    float x = u * 2 - 1, z = v * 2 - 1, y = 1 - fabsf(x) - fabsf(z);
    if (y < 0) {
        float a = (1 - fabsf(z)) * giSgn(x), b = (1 - fabsf(x)) * giSgn(z);
        x = a;
        z = b;
    }
    float l = sqrtf(x * x + y * y + z * z);
    d[0] = x / l;
    d[1] = y / l;
    d[2] = z / l;
}

static inline int giMod(int a, int n) {
    int m = a % n;
    return m < 0 ? m + n : m;
}

static inline int giSlot(int l, int x, int y, int z) {
    return l * GI_N + (giMod(y, GI_NY) * GI_NZ + giMod(z, GI_NZ)) * GI_NX + giMod(x, GI_NX);
}

/* 칸 s 의 왼쪽 위 — 받는 빛 · 거리 (거리는 점마다 두 값만) */
static inline float *giTI(int s) { return GIA + ((size_t)(GI_HD + s / 128 * GI_TI) * GI_W + (size_t)(s % 128) * GI_TI) * 4; }

static inline float *giTD(int s) {
    int p = s / 2;
    return GIA + ((size_t)(p / 64) * GI_TD * GI_W + (size_t)(p % 64) * GI_TD) * 4 + (s & 1) * 2;
}

/* 쌍선형 (둘레 칸 덕에 이웃 점과 섞이지 않음) · T = 칸 크기 */
static void giTap(const float *t, const float *u, int T, int n, float *o) {
    float x = u[0] * (T - 2) + 0.5f, y = u[1] * (T - 2) + 0.5f;
    int i = (int)x, j = (int)y;
    float a = x - i, b = y - j;
    const float *p = t + (j * GI_W + i) * 4, *q = p + GI_W * 4;
    for (int k = 0; k < n; k++)
        o[k] = (p[k] * (1 - a) + p[k + 4] * a) * (1 - b) + (q[k] * (1 - a) + q[k + 4] * a) * b;
}

/* 단계 하나 — 돌려줌 = 쓸 몫 (가장자리로 갈수록 0 · 음수 = 안쪽인데 쓸 점이 없음) */
static float giLevel(int l, const double *W, const float *N, float *o) {
    const GiLv *L = &GIL[l];
    double g[3];
    float ed = 1e9f, a[3];
    int b[3];
    static const int NN[3] = {GI_NX, GI_NY, GI_NZ};
    for (int q = 0; q < 3; q++) {
        double p = (W[q] + N[q] * 0.25 * L->c) / L->c - GI_OFF, f = floor(p);
        g[q] = p;
        b[q] = (int)f;
        a[q] = (float)(p - f);
        ed = fminf(ed, fminf((float)(p - L->o[q]), (float)(L->o[q] + NN[q] - 1 - p)));
    }
    if (ed <= 0) return 0;
    float nu[2], sw = 0;
    giOct(N, nu);
    o[0] = o[1] = o[2] = 0;
    for (int k = 0; k < 8; k++) {
        int c[3] = {b[0] + (k & 1), b[1] + (k >> 1 & 1), b[2] + (k >> 2)};
        int s = giSlot(l, c[0], c[1], c[2]);
        const float *t = giTI(s);
        if (t[3] <= 0) continue;
        float w = 1, d[3], r = 0;
        for (int q = 0; q < 3; q++) {
            w *= c[q] == b[q] ? 1 - a[q] : a[q];
            d[q] = (float)(g[q] - c[q]);
            r += d[q] * d[q];
        }
        r = sqrtf(r);
        /* 면의 뒤쪽 점 (벽 너머) 은 빼고 · 비스듬한 점은 덜 */
        float dn = -(d[0] * N[0] + d[1] * N[1] + d[2] * N[2]), f = r > 1e-4f ? 0.5f + 0.5f * dn / r : 1;
        w *= (f * f + 0.05f) * fmaxf(1e-5f, fminf(1, (dn + 0.25f) * 4));
        /* 점에서 이 자리까지 막혔는지 (거리는 칸 단위) */
        if (r > 1e-4f) {
            float du[2], m[2];
            giOct(d, du);
            giTap(giTD(s), du, GI_TD, 2, m);
            if (r > m[0]) {
                float v = fminf(8e-3f, fabsf(m[1] - m[0] * m[0]) + 1e-3f), e = r - m[0], h = fmaxf(0, v / (v + e * e) * 1.4f - 0.4f);
                /* 모든 점이 막힌 모서리에서는 조금 막힌 점이 많이 막힌 점 (벽 너머) 을 이기게 */
                float l = 1 + 2000 * e * e;
                w *= fmaxf(h * h * h, 1e-4f / (l * l));
            }
        }
        w = fmaxf(w, 1e-12f);
        float v[3];
        giTap(t, nu, GI_TI, 3, v);
        for (int q = 0; q < 3; q++) o[q] += w * v[q];
        sw += w;
    }
    if (sw <= 0) return -1;
    for (int q = 0; q < 3; q++) o[q] /= sw;
    return ed < 1 ? ed : 1;
}

/* 세계 자리 W · 법선 N 이 받는 간접광 (선형 · 격자 밖 = 하늘빛 · 쓸 점이 하나도 없는 곳 = none) */
static void giAt(const double *W, const float *N, float none, float *o) {
    float a[3], b[3], ka = giLevel(0, W, N, a), kb = ka < 1 ? giLevel(1, W, N, b) : 0;
    if (ka <= 0 && kb < 0) {
        o[0] = o[1] = o[2] = none;
        return;
    }
    for (int q = 0; q < 3; q++) {
        float far_ = (float)GI_A;
        if (kb > 0) far_ += (b[q] - far_) * kb;
        o[q] = ka > 0 ? far_ + (a[q] - far_) * ka : far_;
    }
}

/* ---- 맞은 자리의 빛 ---- */
static int giOpen(const double *p, const double *n, const double *d, double L) { /* 빛 쪽이 트였는지 */
    double o[3], e = 2e-3 + 1e-5 * (fabs(p[0]) + fabs(p[1]) + fabs(p[2]));
    for (int q = 0; q < 3; q++) o[q] = p[q] + n[q] * e;
    GiH h;
    return !giRay(o, d, L, 1, &h);
}

static void giShade(const double *p, const double *n, const float *al, const float *em, double *out) {
    double li = CAM3.amb, t[3], ll = sqrt(dot3(CAM3.light, CAM3.light)), k = dot3(n, CAM3.light);
    if (k > 1e-4 && ll > 1e-9) {
        double d[3] = {CAM3.light[0] / ll, CAM3.light[1] / ll, CAM3.light[2] / ll};
        if (giOpen(p, n, d, 300)) li += (1 - CAM3.amb) * k;
    }
    t[0] = t[1] = t[2] = li;
    for (int i = 0; i < nOLV; i++) {
        double f = opxF(&OLV[i], p, n);
        if (f < 0.004) continue;
        double d[3] = {OLV[i].p[0] - p[0], OLV[i].p[1] - p[1], OLV[i].p[2] - p[2]}, l = sqrt(dot3(d, d));
        if (l < 1e-6) continue;
        for (int q = 0; q < 3; q++) d[q] /= l;
        if (!giOpen(p, n, d, l - 0.02)) continue;
        for (int q = 0; q < 3; q++) t[q] += f * OLV[i].c[q];
    }
    for (int i = 0; i < nLOU; i++) {
        double d[3] = {LOU[i * 4] + WO[0] - p[0], LOU[i * 4 + 1] - p[1], LOU[i * 4 + 2] + WO[2] - p[2]},
               l = sqrt(dot3(d, d));
        if (l < 1e-6) continue;
        double f = LOU[i * 4 + 3] * fmax(0, dot3(n, d) / l) / (1 + l * l / 16);
        for (int q = 0; q < 3; q++) t[q] += f * LOUC[i * 4 + q];
    }
    /* 지난번 격자 = 이미 여러 번 튄 빛 (세기를 키워도 끝없이 커지지 않게 나눔) */
    float g[3], nf[3] = {(float)n[0], (float)n[1], (float)n[2]};
    giAt(p, nf, 0, g);
    double s = fmax(1, OPX_GI);
    for (int q = 0; q < 3; q++)
        out[q] = s * (al[q] * (pow(fmin(2, t[q]), 2.2) - GI_A + g[q] / s) + em[q]);
}

static void giTerCol(const Terra *T, float *c) {
    int r, g, b;
    if (T->nl && T->L[0].px && T->L[0].w > 0) {
        const TerLay *L = &T->L[0];
        size_t n = (size_t)L->w * L->h, st = n / 256 + 1;
        double s[3] = {0, 0, 0};
        int m = 0;
        for (size_t i = 0; i < n; i += st, m++)
            for (int q = 0; q < 3; q++) s[q] += giLin(L->px[i * 4 + q] / 255.0);
        for (int q = 0; q < 3; q++) c[q] = (float)(s[q] / m);
        return;
    }
    hexRGB(T->color, &r, &g, &b);
    c[0] = giLin(r / 255.0);
    c[1] = giLin(g / 255.0);
    c[2] = giLin(b / 255.0);
}
