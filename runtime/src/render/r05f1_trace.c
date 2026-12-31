/* render/r05f1_trace.c — 레이저: 빛의 길 (굴절 · 반사 · 부채꼴)
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음)
 *   방법: Mykhailo Moroz, "Fast real-time volumetric fog caustics: R3V" — 빛줄기 둘레의 번진 빛 (거리 h 에 1/h) 을 둘로 나눔
 *     · 흐린 몫 K(h) = 세계에 붙은 격자 (반지름 R = 3 칸으로 흐림 · 칸이 커도 됨)
 *     · 나머지 1/h − K(h) = 화소마다 식으로 적분 (R 밖은 정확히 0) · 빛줄기 자체 = 가우스를 시선으로 적분 (erf)
 *   빛의 길은 CPU 에서 정해진 광선만 따라감 (무작위 없음): 사실적 투명 물체 = 굴절 · 반사 (프레넬) · 금속 = 반사 · 그
 *     밖 = 멈춤
 *   무지개: 파장 경계 LZ_K + 1 개의 광선 → 이웃한 두 광선 사이가 한 색의 부채꼴
 *   기본 그리기 · 거울 속 = 빛줄기만 (카메라를 보는 띠) */
#define LZ_K 10
#define LZ_SEG 480
#define LZ_NODE 20
#define LZ_LEN 120.0

/* 두 가장자리 광선 · 색 (세기 포함) · 양 끝에 남은 빛 · 굵기 · end = 물체에 닿음 · gm = 격자에 넣음 */
typedef struct {
    double a[2][3], b[2][3];
    float c[3], t0, t1, w, w2, w0, gp;
    int end, in, gm;
} LzSeg;

static double LZ_MS, LZ_GMS;
static LzSeg LZS[LZ_SEG];
static int nLZS;
static unsigned LZ_VER;

/* kind 0 막음 · 1 유리 · 2 금속 */
typedef struct {
    Obj *o;
    const Model3 *md;
    double P[3], s[3], M[3][3], R;
    int kind;
    float ior, sg, mt, mc[3];
    struct LzB_ *tr;
} LzO;

static LzO *LZO;
static int nLZO, capLZO;

/* 모델 하나의 삼각형 나무 (멈춘 모양만 · 모델 좌표) */
typedef struct {
    float lo[3], hi[3];
    int l, n;
} LzBn; /* n > 0 = 잎 (l = 첫 자리) · 아니면 자식 l · l + 1 */

typedef struct LzB_ {
    const Model3 *md;
    unsigned h, used;
    int nn, nt;
    LzBn *b;
    int (*t)[2];
} LzB;

#define LZ_TREES 96
static LzB LZB[LZ_TREES];
static unsigned lzTick;

static const int *lzTri(const Model3 *md, const int *q) { return md->p[q[0]].t[q[1]]; }

static unsigned lzHash(const Model3 *md) {
    unsigned h = 2166136261u ^ (unsigned)md->nv;
    h = (h * 16777619u) ^ (unsigned)(size_t)md->v;
    for (int p = 0; p < md->np; p++) h = (h ^ (unsigned)md->p[p].ntri) * 16777619u;
    int st = md->nv / 64 + 1;
    for (int i = 0; i < md->nv; i += st) {
        const unsigned char *p = (const unsigned char *)md->v[i];
        for (int k = 0; k < 24; k++) h = (h ^ p[k]) * 16777619u;
    }
    return h ? h : 1;
}

static const Model3 *LZ_SM;
static int LZ_SA;

static int lzCmp(const void *x, const void *y) {
    const int *a = lzTri(LZ_SM, x), *b = lzTri(LZ_SM, y);
    double u = 0, v = 0;
    for (int k = 0; k < 3; k++) {
        u += LZ_SM->v[a[k]][LZ_SA];
        v += LZ_SM->v[b[k]][LZ_SA];
    }
    return u < v ? -1 : u > v;
}

static void lzNode(LzB *B, int i, int s, int n) {
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int k = s; k < s + n; k++) {
        const int *t = lzTri(B->md, B->t[k]);
        for (int c = 0; c < 3; c++)
            for (int q = 0; q < 3; q++) {
                lo[q] = fmin(lo[q], B->md->v[t[c]][q]);
                hi[q] = fmax(hi[q], B->md->v[t[c]][q]);
            }
    }
    for (int q = 0; q < 3; q++) {
        double e = 1e-5 * (1 + fabs(lo[q]) + fabs(hi[q]));
        B->b[i].lo[q] = (float)(lo[q] - e);
        B->b[i].hi[q] = (float)(hi[q] + e);
    }
    if (n <= 6) {
        B->b[i].l = s;
        B->b[i].n = n;
        return;
    }
    LZ_SA = hi[0] - lo[0] > hi[1] - lo[1] ? (hi[0] - lo[0] > hi[2] - lo[2] ? 0 : 2)
                                          : (hi[1] - lo[1] > hi[2] - lo[2] ? 1 : 2);
    qsort(B->t + s, (size_t)n, sizeof *B->t, lzCmp);
    int c = B->nn;
    B->nn += 2;
    B->b[i].l = c;
    B->b[i].n = 0;
    lzNode(B, c, s, n / 2);
    lzNode(B, c + 1, s + n / 2, n - n / 2);
}

static LzB *lzTree(const Model3 *md) {
    if (md->sk || md->cave) return NULL;
    int nt = 0;
    for (int p = 0; p < md->np; p++) nt += md->p[p].ntri;
    if (nt <= 48) return NULL;
    unsigned h = lzHash(md);
    int old = -1;
    for (int i = 0; i < LZ_TREES; i++) {
        if (LZB[i].md == md && LZB[i].h == h) {
            LZB[i].used = lzTick;
            return &LZB[i];
        }
        if (LZB[i].md == md) {
            old = i;
            break;
        }
        if (LZB[i].used != lzTick && (old < 0 || LZB[i].used < LZB[old].used)) old = i;
    }
    if (old < 0) return NULL; /* 이번 프레임에 쓰는 나무는 버리지 않음 */
    LzB *B = &LZB[old];
    free(B->b);
    free(B->t);
    B->md = md;
    B->h = h;
    B->used = lzTick;
    B->nt = nt;
    B->nn = 1;
    B->b = jb_alloc(sizeof(LzBn) * (size_t)(2 * nt + 2));
    B->t = jb_alloc(sizeof *B->t * (size_t)nt);
    int k = 0;
    for (int p = 0; p < md->np; p++)
        for (int t = 0; t < md->p[p].ntri; t++) {
            B->t[k][0] = p;
            B->t[k++][1] = t;
        }
    LZ_SM = md;
    lzNode(B, 0, 0, nt);
    return B;
}

typedef struct {
    double t, u, v;
    int p, k;
} LzH;

static void lzHitTri(const Model3 *md, int p, int k, const double *o, const double *d, double tmin, LzH *h) {
    const int *t = md->p[p].t[k];
    const double *A = md->v[t[0]], *B = md->v[t[1]], *C = md->v[t[2]];
    double e1[3], e2[3], s[3];
    for (int q = 0; q < 3; q++) {
        e1[q] = B[q] - A[q];
        e2[q] = C[q] - A[q];
        s[q] = o[q] - A[q];
    }
    double pv[3] = {d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]},
           det = dot3(e1, pv);
    if (fabs(det) < 1e-14) return;
    det = 1 / det;
    double u = dot3(s, pv) * det;
    if (u < -1e-9 || u > 1 + 1e-9) return;
    double qv[3] = {s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0]},
           v = dot3(d, qv) * det;
    if (v < -1e-9 || u + v > 1 + 1e-9) return;
    double x = dot3(e2, qv) * det;
    if (x > tmin && x < h->t) {
        h->t = x;
        h->u = u;
        h->v = v;
        h->p = p;
        h->k = k;
    }
}

static int lzBox(const LzBn *b, const double *o, const double *iv, double tm) {
    double a = 0, z = tm;
    for (int q = 0; q < 3; q++) {
        double u = (b->lo[q] - o[q]) * iv[q], v = (b->hi[q] - o[q]) * iv[q];
        if (u > v) {
            double w = u;
            u = v;
            v = w;
        }
        if (u > a) a = u;
        if (v < z) z = v;
    }
    return a <= z;
}

/* 물체 하나와 만나는 가장 가까운 곳 — n = 세계 법선 (굽은 면은 이어진 법선) */
static int lzObjP(const LzO *O, const double *o, const double *d, double *tb, double *n, int *part) {
    double e[3] = {O->P[0] - o[0], O->P[1] - o[1], O->P[2] - o[2]}, tc = dot3(e, d);
    if (tc < -O->R || tc > *tb + O->R || dot3(e, e) - tc * tc > O->R * O->R) return 0;
    double lo[3], ld[3];
    for (int q = 0; q < 3; q++) {
        lo[q] = -(O->M[0][q] * e[0] + O->M[1][q] * e[1] + O->M[2][q] * e[2]) / O->s[q];
        ld[q] = (O->M[0][q] * d[0] + O->M[1][q] * d[1] + O->M[2][q] * d[2]) / O->s[q];
    }
    const Model3 *md = O->md;
    LzH h = {*tb, 0, 0, -1, 0};
    LzB *B = O->tr;
    if (B) {
        double iv[3];
        for (int q = 0; q < 3; q++) iv[q] = 1 / (fabs(ld[q]) < 1e-12 ? 1e-12 : ld[q]);
        int st[64], sp = 0;
        st[sp++] = 0;
        while (sp) {
            const LzBn *b = &B->b[st[--sp]];
            if (!lzBox(b, lo, iv, h.t)) continue;
            if (b->n) {
                for (int k = b->l; k < b->l + b->n; k++) lzHitTri(md, B->t[k][0], B->t[k][1], lo, ld, 1e-4, &h);
            } else if (sp < 62) {
                st[sp++] = b->l;
                st[sp++] = b->l + 1;
            }
        }
    } else
        for (int p = 0; p < md->np; p++)
            for (int k = 0; k < md->p[p].ntri; k++) lzHitTri(md, p, k, lo, ld, 1e-4, &h);
    if (h.p < 0) return 0;
    *part = h.p;
    *tb = h.t;
    const int *t = md->p[h.p].t[h.k];
    double e1[3], e2[3], g[3], m[3];
    for (int q = 0; q < 3; q++) {
        e1[q] = md->v[t[1]][q] - md->v[t[0]][q];
        e2[q] = md->v[t[2]][q] - md->v[t[0]][q];
    }
    g[0] = e1[1] * e2[2] - e1[2] * e2[1];
    g[1] = e1[2] * e2[0] - e1[0] * e2[2];
    g[2] = e1[0] * e2[1] - e1[1] * e2[0];
    double gl = sqrt(dot3(g, g));
    if (gl < 1e-20) return 0;
    for (int q = 0; q < 3; q++) g[q] /= gl;
    memcpy(m, g, sizeof m);
    if (md->shape && !strcmp(md->shape, "sphere")) {
        double w = 0;
        for (int q = 0; q < 3; q++) {
            m[q] = lo[q] + ld[q] * h.t;
            w += m[q] * m[q];
        }
        if (w > 1e-12 && dot3(m, g) / sqrt(w) > 0.7) {
            w = sqrt(w);
            for (int q = 0; q < 3; q++) m[q] /= w;
        } else memcpy(m, g, sizeof m);
    } else if (md->p[h.p].nrm) {
        const float *f = md->p[h.p].nrm[h.k];
        double w = 0, r[3];
        for (int q = 0; q < 3; q++) {
            r[q] = f[q] * (1 - h.u - h.v) + f[3 + q] * h.u + f[6 + q] * h.v;
            w += r[q] * r[q];
        }
        w = sqrt(w);
        double k = w > 1e-9 ? dot3(r, g) / w : 0;
        if (fabs(k) > 0.5)
            for (int q = 0; q < 3; q++) m[q] = r[q] / w;
    }
    double wn[3], l = 0;
    for (int q = 0; q < 3; q++) {
        double x = 0;
        for (int j = 0; j < 3; j++) x += O->M[q][j] * m[j] / O->s[j];
        wn[q] = x;
        l += x * x;
    }
    l = sqrt(l);
    for (int q = 0; q < 3; q++) n[q] = wn[q] / l;
    return 1;
}

static int lzObj(const LzO *O, const double *o, const double *d, double *tb, double *n) {
    int p;
    return lzObjP(O, o, d, tb, n, &p);
}

/* 광선이 맞을 수 있는 물체면 채움 (자리 · 크기 · 회전 · 종류 · 색) */
static int lzMake(LzO *O, Obj *o) {
    if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->off || o->ter || o->gas || o->alpha == 0) return 0;
    M3 *m = o->m3;
    Model3 *md = m->model;
    if (md->cave || md->liq || md->wat || md->nv < 3) return 0;
    /* 보통 반투명은 지나감 */
    int gls = m->rtr && OPX_SHADER,
        met = !gls && ((m->metal > 0.4) || (m->pb && m->pbM > 0.6 && m->pbR >= 0 && m->pbR < 0.3));
    if (!gls && o->alpha > 0 && o->alpha < 200) return 0;
    if (!o->scale[0] || !o->scale[1] || !m->sz) return 0;
    if (md->rad <= 0) {
        double r2 = 0;
        for (int v = 0; v < md->nv; v++) r2 = fmax(r2, dot3(md->v[v], md->v[v]));
        md->rad = sqrt(r2);
    }
    memset(O, 0, sizeof *O);
    O->o = o;
    O->md = md;
    O->P[0] = o->pos[0];
    O->P[1] = o->pos[1];
    O->P[2] = m->z;
    O->s[0] = o->scale[0];
    O->s[1] = o->scale[1];
    O->s[2] = m->sz;
    O->R = md->rad * fmax(fabs(O->s[0]), fmax(fabs(O->s[1]), fabs(O->s[2]))) * (md->sk ? 1.6 : 1.001) + 1e-6;
    double D = M_PI / 180, cx = cos(m->rot[0] * D), sx = sin(m->rot[0] * D), cy = cos(m->rot[1] * D),
           sy = sin(m->rot[1] * D), cz = cos(m->rot[2] * D), sz = sin(m->rot[2] * D);
    for (int k = 0; k < 3; k++) {
        double x = k == 0, y = k == 1, z = k == 2, t;
        t = x * cz - y * sz;
        y = x * sz + y * cz;
        x = t;
        t = y * cx - z * sx;
        z = y * sx + z * cx;
        y = t;
        t = x * cy + z * sy;
        z = -x * sy + z * cy;
        x = t;
        O->M[0][k] = x;
        O->M[1][k] = y;
        O->M[2][k] = z;
    }
    int R_, G_, B_;
    hexRGB(ocol(o), &R_, &G_, &B_);
    O->mc[0] = R_ / 255.f;
    O->mc[1] = G_ / 255.f;
    O->mc[2] = B_ / 255.f;
    if (gls) {
        O->kind = 1;
        int nr = m->refr == 2 || (!OPX_REFR && m->refr != 1);
        O->ior = nr ? 1.f : m->ior > 0 ? m->ior : 1.4f;
        int al = o->alpha < 0 ? 255 : o->alpha;
        O->sg = (float)(-log(1 - fmin(al, 247) / 255.0) / fmax(1e-3, O->R));
    } else if (met) {
        O->kind = 2;
        O->mt = (float)(m->metal > 0.4 ? m->metal : m->pbM);
        if (m->metal > 0.4)
            for (int q = 0; q < 3; q++) O->mc[q] = (float)m->metalC[q];
    }
    return 1;
}

static void lzScene(DrawList *dl) {
    nLZO = 0;
    lzTick++;
    for (int i = 0; i < dl->n; i++) {
        if (nLZO == capLZO) {
            capLZO = capLZO ? capLZO * 2 : 128;
            LZO = jb_realloc(LZO, sizeof(LzO) * (size_t)capLZO);
        }
        LzO *O = &LZO[nLZO];
        if (!lzMake(O, dl->v[i])) continue;
        O->tr = lzTree(O->md);
        nLZO++;
    }
}

/* 지형 · 동굴: 막혔는지만 알 수 있으므로 절반씩 좁힘 */
static double lzGround(const double *o, const double *d, double L) {
    for (int c = 0; c < nCAVES; c++) {
        double p[3], h;
        if (!cave_ray(CAVES[c], o, d, L, p)) continue;
        h = (p[0] - o[0]) * d[0] + (p[1] - o[1]) * d[1] + (p[2] - o[2]) * d[2];
        if (h > 0 && h < L) L = h;
    }
    for (int t = 0; t < nTERS; t++) {
        Terra *T = TERS[t];
        if (!T || !T->o || T->o->dead || T->o->off) continue;
        double e[3];
        for (int q = 0; q < 3; q++) e[q] = o[q] + d[q] * L;
        if (!ter_occluded(T, o, e)) continue;
        double lo = 0, hi = L;
        for (int k = 0; k < 14; k++) {
            double m = (lo + hi) / 2;
            for (int q = 0; q < 3; q++) e[q] = o[q] + d[q] * m;
            if (ter_occluded(T, o, e)) hi = m;
            else lo = m;
        }
        L = hi;
    }
    return L;
}

typedef struct {
    double a[3], b[3], fog;
    float e[3];
    unsigned long long sig;
    int hit, in, end;
} LzN;

typedef struct {
    double p[3], d[3], fog;
    float e[3];
    unsigned long long sig;
    int in, dep;
} LzR;

/* 파장 하나 (x = −1 빨강 … 1 보라) 의 길 */
static int lzTrace(const double *p, const double *d, double x, LzN *N) {
    LzR st[24];
    int sp = 0, n = 0;
    LzR r;
    memset(&r, 0, sizeof r);
    memcpy(r.p, p, sizeof r.p);
    memcpy(r.d, d, sizeof r.d);
    r.e[0] = r.e[1] = r.e[2] = 1;
    r.sig = 1;
    r.in = -1;
    st[sp++] = r;
    while (sp && n < LZ_NODE) {
        r = st[--sp];
        double L = fmax(0, LZ_LEN - r.fog), nr[3] = {0, 0, 0}, nn[3];
        int h = -1;
        if (L < 1e-3) continue;
        if (r.in < 0) L = lzGround(r.p, r.d, L);
        double Lg = L;
        for (int i = 0; i < nLZO; i++)
            if ((r.in < 0 || i == r.in) && lzObj(&LZO[i], r.p, r.d, &L, nn)) {
                h = i;
                memcpy(nr, nn, sizeof nr);
            }
        LzN *q = &N[n++];
        memcpy(q->a, r.p, sizeof q->a);
        for (int k = 0; k < 3; k++) q->b[k] = r.p[k] + r.d[k] * L;
        q->fog = r.fog;
        memcpy(q->e, r.e, sizeof q->e);
        q->sig = r.sig;
        q->hit = h;
        q->in = r.in >= 0;
        q->end = h >= 0 || (r.in < 0 && Lg < LZ_LEN - r.fog - 1e-6);
        if (h < 0 || r.dep >= 9) continue;
        const LzO *O = &LZO[h];
        double c = dot3(r.d, nr);
        if (O->kind == 0) continue;
        if (c > 0) {
            for (int k = 0; k < 3; k++) nr[k] = -nr[k];
        } else c = -c;
        q->end = 0;
        if (r.in >= 0)
            for (int k = 0; k < 3; k++) r.e[k] *= expf(-O->sg * (float)L * (1 - O->mc[k]));
        LzR s = r;
        memcpy(s.p, q->b, sizeof s.p);
        s.fog = r.fog + (r.in >= 0 ? 0 : L);
        s.dep++;
        double rf = 1;
        if (O->kind == 1) {
            double ior = O->ior + (O->ior - 1) * 0.11 * x, eta = r.in >= 0 ? ior : 1 / ior,
                   k2 = 1 - eta * eta * (1 - c * c);
            if (k2 > 0) {
                double ct = sqrt(k2), rs = (eta * c - ct) / (eta * c + ct), rp = (c - eta * ct) / (c + eta * ct);
                rf = (rs * rs + rp * rp) / 2;
                LzR u = s;
                for (int k = 0; k < 3; k++) u.d[k] = eta * r.d[k] + (eta * c - ct) * nr[k];
                double l = sqrt(dot3(u.d, u.d));
                for (int k = 0; k < 3; k++) {
                    u.d[k] /= l;
                    u.e[k] *= (float)(1 - rf);
                }
                u.in = r.in >= 0 ? -1 : h;
                u.sig = r.sig * 4 + 1;
                for (int k = 0; k < 3; k++) {
                    s.e[k] *= (float)rf;
                    s.d[k] = r.d[k] + 2 * c * nr[k];
                }
                s.sig = r.sig * 4 + 2;
                if (fmaxf(s.e[0], fmaxf(s.e[1], s.e[2])) > 0.03f && sp < 22) st[sp++] = s;
                if (fmaxf(u.e[0], fmaxf(u.e[1], u.e[2])) > 0.03f && sp < 23) st[sp++] = u;
                continue;
            }
        } else
            for (int k = 0; k < 3; k++) s.e[k] *= O->mt * O->mc[k];
        for (int k = 0; k < 3; k++) s.d[k] = r.d[k] + 2 * c * nr[k];
        s.sig = r.sig * 4 + 2;
        if (fmaxf(s.e[0], fmaxf(s.e[1], s.e[2])) > 0.03f && sp < 23) st[sp++] = s;
    }
    return n;
}

static double lzD(const double *a, const double *b) {
    double d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return sqrt(dot3(d, d));
}

static float LZ_GP = 1; /* 번진 빛의 몫 (퍼지는 빛은 줄기만 밝힘) */

static void lzPush(const LzN *A, const LzN *B, const float *c, double w, double st) {
    if (nLZS >= LZ_SEG || fmaxf(c[0], fmaxf(c[1], c[2])) < 0.01f) return;
    LzSeg *S = &LZS[nLZS];
    memset(S, 0, sizeof *S);
    memcpy(S->a[0], A->a, 24);
    memcpy(S->a[1], B->a, 24);
    memcpy(S->b[0], A->b, 24);
    memcpy(S->b[1], B->b, 24);
    if (lzD(A->a, A->b) < 1e-4 && lzD(B->a, B->b) < 1e-4) return;
    memcpy(S->c, c, sizeof S->c);
    S->t0 = (float)exp(-st * A->fog);
    S->t1 = (float)exp(-st * (A->fog + (A->in ? 0 : lzD(A->a, A->b))));
    S->w = S->w2 = (float)w;
    S->gp = LZ_GP;
    S->end = A->end || B->end;
    S->in = A->in;
    S->gm = !A->in;
    nLZS++;
}

/* 색 갈래 k 의 몫 (더하면 1, 1, 1) */
static void lzBand(int k, float *c) {
    static float T[LZ_K][3];
    static int ok;
    if (!ok) {
        float s[3] = {0, 0, 0};
        for (int i = 0; i < LZ_K; i++) {
            double x = (i + 0.5) / LZ_K;
            T[i][0] = (float)(exp(-pow((x - 0.16) / 0.19, 2)) + 0.38 * exp(-pow((x - 0.97) / 0.10, 2)));
            T[i][1] = (float)exp(-pow((x - 0.46) / 0.17, 2));
            T[i][2] = (float)exp(-pow((x - 0.78) / 0.17, 2));
            for (int q = 0; q < 3; q++) s[q] += T[i][q];
        }
        for (int i = 0; i < LZ_K; i++)
            for (int q = 0; q < 3; q++) T[i][q] /= s[q];
        ok = 1;
    }
    memcpy(c, T[k], 12);
}

/* 퍼지는 빛 (opx.setLaser 의 [가로, 세로] 각도): 부채꼴 = 이웃한 두 광선 사이가 한 조각 (물체 가장자리는 반씩 좁혀
 *   광선을 더 보냄)
 *   원뿔 = 벌집 모양으로 보낸 광선마다 이웃과의 간격만큼 굵어지는 빛 → 더하면 매끈한 원뿔 */
#define LZ_WR 72
static LzN LZWN[LZ_WR][LZ_NODE];
static int LZWc[LZ_WR];

static void lzDir(const double *d, const double *r, const double *u, double x, double y, double *o) {
    double tx = tan(x), ty = tan(y), l = 0;
    for (int q = 0; q < 3; q++) {
        o[q] = d[q] + r[q] * tx + u[q] * ty;
        l += o[q] * o[q];
    }
    l = sqrt(l);
    for (int q = 0; q < 3; q++) o[q] /= l;
}

static const LzN *lzSame(int ray, unsigned long long sig) {
    for (int g = 0; g < LZWc[ray]; g++)
        if (LZWN[ray][g].sig == sig) return &LZWN[ray][g];
    return NULL;
}

static int lzAlike(int a, int b) {
    if (LZWc[a] != LZWc[b]) return 0;
    for (int g = 0; g < LZWc[a]; g++) {
        const LzN *q = lzSame(b, LZWN[a][g].sig);
        if (!q || q->hit != LZWN[a][g].hit) return 0;
    }
    return 1;
}

static void lzWide(const OpxLaser *Z, const double *d, double st) {
    double r[3] = {d[2], 0, -d[0]}, u[3], l = sqrt(dot3(r, r));
    if (l < 1e-6) {
        r[0] = 1;
        r[1] = r[2] = 0;
        l = 1;
    }
    for (int q = 0; q < 3; q++) r[q] /= l;
    u[0] = d[1] * r[2] - d[2] * r[1];
    u[1] = d[2] * r[0] - d[0] * r[2];
    u[2] = d[0] * r[1] - d[1] * r[0];
    double hx = Z->sp[0] * M_PI / 360, hy = Z->sp[1] * M_PI / 360, D[3];
    /* 세기: 넓게 퍼질수록 옅어지되, 1 이면 눈에 보이게 (거리 1 에서의 너비와 굵기의 비의 제곱근만큼 밝힘) */
    double bx = fmax(1, 2 * tan(hx) / (2.5 * Z->w)), by = fmax(1, 2 * tan(hy) / (2.5 * Z->w)),
           ba = fmin(6, sqrt(bx * by)), am = ba * Z->s;
    LZ_GP = (float)(fmin(ba, 1.5) / ba);
    if (hx <= 0 || hy <= 0) {
        double H = hx > 0 ? hx : hy, T[LZ_WR];
        int ord[LZ_WR], n = (int)ceil(2 * H * 180 / M_PI / 1.5) + 1;
        n = n < 9 ? 9 : n > 33 ? 33 : n;
        for (int k = 0; k < n; k++) {
            T[k] = -H + 2 * H * k / (n - 1);
            ord[k] = k;
            lzDir(d, r, u, hx > 0 ? T[k] : 0, hx > 0 ? 0 : T[k], D);
            LZWc[k] = lzTrace(Z->p, D, 0, LZWN[k]);
        }
        int tot = n;
        for (int k = 0; k + 1 < n; k++) {
            int a = ord[k], b = ord[k + 1];
            if (tot >= LZ_WR || lzAlike(a, b) || fabs(T[b] - T[a]) < 0.0012) continue;
            int c = tot++;
            T[c] = (T[a] + T[b]) / 2;
            lzDir(d, r, u, hx > 0 ? T[c] : 0, hx > 0 ? 0 : T[c], D);
            LZWc[c] = lzTrace(Z->p, D, 0, LZWN[c]);
            memmove(ord + k + 2, ord + k + 1, sizeof(int) * (size_t)(n - k - 1));
            ord[k + 1] = c;
            n++;
            k--;
        }
        for (int k = 0; k + 1 < n; k++) {
            int a = ord[k], b = ord[k + 1];
            double f = am * (T[b] - T[a]) / (2 * H);
            for (int g = 0; g < LZWc[a]; g++) {
                const LzN *A = &LZWN[a][g], *B = lzSame(b, A->sig);
                if (!B || B->hit != A->hit) continue;
                float c[3];
                for (int q = 0; q < 3; q++) c[q] = (float)(Z->c[q] * f * (A->e[q] + B->e[q]) / 2);
                lzPush(A, B, c, Z->w, st);
            }
        }
        return;
    }
    int RN = lzPx() ? 4 : 2;
    double X[LZ_WR][2];
    int n = 0;
    for (int j = -RN; j <= RN; j++)
        for (int i = -RN; i <= RN; i++) {
            double x = i + j * 0.5, y = j * 0.8660254;
            if (x * x + y * y > (RN + 0.1) * (RN + 0.1) || n >= LZ_WR) continue;
            X[n][0] = x;
            X[n][1] = y;
            lzDir(d, r, u, hx * x / (RN + 0.5), hy * y / (RN + 0.5), D);
            LZWc[n] = lzTrace(Z->p, D, 0, LZWN[n]);
            n++;
        }
    for (int k = 0; k < n; k++)
        for (int g = 0; g < LZWc[k]; g++) {
            const LzN *A = &LZWN[k][g];
            double sa = 0, sb = 0;
            int m = 0;
            for (int j = 0; j < n; j++) {
                double dx = X[j][0] - X[k][0], dy = X[j][1] - X[k][1];
                if (j == k || dx * dx + dy * dy > 1.1) continue;
                const LzN *B = lzSame(j, A->sig);
                if (!B || B->hit != A->hit) continue;
                sa += lzD(A->a, B->a);
                sb += lzD(A->b, B->b);
                m++;
            }
            if (m) {
                sa /= m;
                sb /= m;
            } else {
                sb = lzD(A->a, A->b) * sqrt(tan(hx) * tan(hy)) / RN;
                sa = 0;
            }
            float c[3];
            for (int q = 0; q < 3; q++) c[q] = (float)(Z->c[q] * am * A->e[q] / n);
            int was = nLZS;
            lzPush(A, A, c, Z->w, st);
            if (nLZS > was) {
                LzSeg *S = &LZS[was];
                double wa = hypot(Z->w, 0.6 * sa), wb = hypot(Z->w, 0.6 * sb);
                S->w = (float)wa;
                S->w2 = (float)wb;
                for (int q = 0; q < 3; q++) S->c[q] *= (float)(Z->w / wa);
                S->w0 = (float)Z->w;
            }
        }
}

static void lzRays(DrawList *dl) {
    static LzN N[LZ_K + 1][LZ_NODE];
    int n[LZ_K + 1];
    double st = 0.015 * OPX_AIR;
    nLZS = 0;
    lzScene(dl);
    for (int i = 0; i < nLZR; i++) {
        const OpxLaser *Z = &LZR[i];
        double d[3] = {Z->d[0], Z->d[1], Z->d[2]};
        if (Z->aim[0]) {
            double p[3];
            if (!gfx_obj_pos3(Z->aim, p)) continue;
            for (int q = 0; q < 3; q++) d[q] = p[q] - Z->p[q];
            double l = sqrt(dot3(d, d));
            if (l < 1e-6) continue;
            for (int q = 0; q < 3; q++) d[q] /= l;
        }
        if (Z->sp[0] > 0 || Z->sp[1] > 0) {
            lzWide(Z, d, st);
            LZ_GP = 1;
            continue;
        }
        for (int k = 0; k <= LZ_K; k++) n[k] = lzTrace(Z->p, d, k * 2.0 / LZ_K - 1, N[k]);
        unsigned char used[LZ_K][LZ_NODE];
        memset(used, 0, sizeof used);
        for (int k = 0; k < LZ_K; k++)
            for (int j = 0; j < n[k]; j++) {
                if (used[k][j]) continue;
                const LzN *A = &N[k][j], *B = NULL;
                int b = k;
                float c[3] = {0, 0, 0}, t[3];
                const LzN *E = A;
                LzN FA, FB;
                /* 같은 길을 가는 이웃 갈래: 벌어짐이 굵기보다 훨씬 좁으면 한 줄로 합침 */
                for (int m = k; m < LZ_K; m++) {
                    int e = -1;
                    for (int g = 0; g < n[m + 1]; g++)
                        if (N[m + 1][g].sig == A->sig) {
                            e = g;
                            break;
                        }
                    if (e < 0) break;
                    const LzN *Q = &N[m + 1][e];
                    if (Q->hit != A->hit ||
                        fmax(lzD(Q->a, Q->b), lzD(A->a, A->b)) > 2 * fmin(lzD(Q->a, Q->b), lzD(A->a, A->b)) + 0.5) {
                        if (m > k) break;
                        double la = lzD(A->a, A->b), lq = lzD(Q->a, Q->b), l = fmin(la, lq);
                        FA = *A;
                        FB = *Q;
                        for (int c_ = 0; c_ < 3; c_++) {
                            FA.b[c_] = A->a[c_] + (A->b[c_] - A->a[c_]) * (la > 0 ? l / la : 0);
                            FB.b[c_] = Q->a[c_] + (Q->b[c_] - Q->a[c_]) * (lq > 0 ? l / lq : 0);
                        }
                        if (la > l + 0.01) FA.end = 0;
                        if (lq > l + 0.01) FB.end = 0;
                        A = E = &FA;
                        Q = &FB;
                    }
                    double sp = fmax(lzD(A->a, Q->a), lzD(A->b, Q->b));
                    if (m > k && sp > 0.35 * Z->w) break;
                    lzBand(m, t);
                    for (int q = 0; q < 3; q++) c[q] += t[q] * (E->e[q] + Q->e[q]) / 2;
                    B = Q;
                    b = m;
                    E = Q;
                    for (int g = 0; g < n[m]; g++)
                        if (N[m][g].sig == A->sig) used[m][g] = 1;
                    if (sp > 0.35 * Z->w) break;
                }
                /* 두 갈래의 길이 다름 (유리 모서리) → 반씩 */
                if (!B) {
                    B = A;
                    lzBand(k, t);
                    for (int q = 0; q < 3; q++) c[q] = t[q] * A->e[q] * 0.5f;
                    for (int q = 0; q < 3; q++) c[q] *= (float)(Z->c[q] * Z->s);
                    lzPush(A, A, c, Z->w, st);
                    continue;
                }
                (void)b;
                for (int q = 0; q < 3; q++) c[q] *= (float)(Z->c[q] * Z->s);
                lzPush(A, B, c, Z->w, st);
            }
        for (int k = 1; k <= LZ_K; k++)
            for (int j = 0; j < n[k]; j++) {
                const LzN *A = &N[k][j];
                int f = 0;
                for (int g = 0; g < n[k - 1]; g++)
                    if (N[k - 1][g].sig == A->sig) f = 1;
                if (f) continue;
                float c[3];
                lzBand(k - 1, c);
                for (int q = 0; q < 3; q++) c[q] *= (float)(A->e[q] * 0.5 * Z->c[q] * Z->s);
                lzPush(A, A, c, Z->w, st);
            }
    }
}
