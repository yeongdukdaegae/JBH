/* render/r05f_laser.c — 안개 속 레이저 (opx.setLaser · opx.setAirFog)
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음)
 *   방법: Mykhailo Moroz, "Fast real-time volumetric fog caustics: R3V" — 빛줄기 둘레의 번진 빛 (거리 h 에 1/h) 을 둘로 나눔
 *     · 흐린 몫 K(h) = 세계에 붙은 격자 (반지름 R = 3 칸으로 흐림 · 칸이 커도 됨)
 *     · 나머지 1/h − K(h) = 화소마다 식으로 적분 (R 밖은 정확히 0) · 빛줄기 자체 = 가우스를 시선으로 적분 (erf)
 *   빛의 길은 CPU 에서 정해진 광선만 따라감 (무작위 없음): 사실적 투명 물체 = 굴절 · 반사 (프레넬) · 금속 = 반사 · 그 밖 = 멈춤
 *   무지개: 파장 경계 LZ_K + 1 개의 광선 → 이웃한 두 광선 사이가 한 색의 부채꼴
 *   기본 그리기 · 거울 속 = 빛줄기만 (카메라를 보는 띠) */
#define LZ_K 10
#define LZ_SEG 480
#define LZ_NODE 20
#define LZ_LEN 120.0
typedef struct { double a[2][3], b[2][3]; float c[3], t0, t1, w, w2, w0, gp; int end, in, gm; } LzSeg;   /* 두 가장자리 광선 · 색 (세기 포함) · 양 끝에 남은 빛 · 굵기 · end = 물체에 닿음 · gm = 격자에 넣음 */
static double LZ_MS, LZ_GMS; static LzSeg LZS[LZ_SEG]; static int nLZS; static unsigned LZ_VER;
typedef struct { Obj *o; const Model3 *md; double P[3], s[3], M[3][3], R; int kind; float ior, sg, mt, mc[3]; struct LzB_ *tr; } LzO;   /* kind 0 막음 · 1 유리 · 2 금속 */
static LzO *LZO; static int nLZO, capLZO;
/* 모델 하나의 삼각형 나무 (멈춘 모양만 · 모델 좌표) */
typedef struct { float lo[3], hi[3]; int l, n; } LzBn;   /* n > 0 = 잎 (l = 첫 자리) · 아니면 자식 l · l + 1 */
typedef struct LzB_ { const Model3 *md; unsigned h, used; int nn, nt; LzBn *b; int (*t)[2]; } LzB;
static LzB LZB[24]; static unsigned lzTick;
static const int *lzTri(const Model3 *md, const int *q) { return md->p[q[0]].t[q[1]]; }
static unsigned lzHash(const Model3 *md) { unsigned h = 2166136261u ^ (unsigned)md->nv; h = (h * 16777619u) ^ (unsigned)(size_t)md->v; for (int p = 0; p < md->np; p++) h = (h ^ (unsigned)md->p[p].ntri) * 16777619u; int st = md->nv / 64 + 1; for (int i = 0; i < md->nv; i += st) { const unsigned char *p = (const unsigned char *)md->v[i]; for (int k = 0; k < 24; k++) h = (h ^ p[k]) * 16777619u; } return h ? h : 1; }
static const Model3 *LZ_SM; static int LZ_SA;
static int lzCmp(const void *x, const void *y) { const int *a = lzTri(LZ_SM, x), *b = lzTri(LZ_SM, y); double u = 0, v = 0; for (int k = 0; k < 3; k++) { u += LZ_SM->v[a[k]][LZ_SA]; v += LZ_SM->v[b[k]][LZ_SA]; } return u < v ? -1 : u > v; }
static void lzNode(LzB *B, int i, int s, int n) {
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int k = s; k < s + n; k++) { const int *t = lzTri(B->md, B->t[k]); for (int c = 0; c < 3; c++) for (int q = 0; q < 3; q++) { lo[q] = fmin(lo[q], B->md->v[t[c]][q]); hi[q] = fmax(hi[q], B->md->v[t[c]][q]); } }
    for (int q = 0; q < 3; q++) { double e = 1e-5 * (1 + fabs(lo[q]) + fabs(hi[q])); B->b[i].lo[q] = (float)(lo[q] - e); B->b[i].hi[q] = (float)(hi[q] + e); }
    if (n <= 6) { B->b[i].l = s; B->b[i].n = n; return; }
    LZ_SA = hi[0] - lo[0] > hi[1] - lo[1] ? (hi[0] - lo[0] > hi[2] - lo[2] ? 0 : 2) : (hi[1] - lo[1] > hi[2] - lo[2] ? 1 : 2);
    qsort(B->t + s, (size_t)n, sizeof *B->t, lzCmp); int c = B->nn; B->nn += 2; B->b[i].l = c; B->b[i].n = 0; lzNode(B, c, s, n / 2); lzNode(B, c + 1, s + n / 2, n - n / 2);
}
static LzB *lzTree(const Model3 *md) {
    if (md->sk || md->cave) return NULL; int nt = 0; for (int p = 0; p < md->np; p++) nt += md->p[p].ntri; if (nt <= 48) return NULL;
    unsigned h = lzHash(md); int old = -1; for (int i = 0; i < 24; i++) { if (LZB[i].md == md && LZB[i].h == h) { LZB[i].used = lzTick; return &LZB[i]; } if (LZB[i].md == md) { old = i; break; } if (LZB[i].used != lzTick && (old < 0 || LZB[i].used < LZB[old].used)) old = i; }
    if (old < 0) return NULL;   /* 이번 프레임에 쓰는 나무는 버리지 않음 */
    LzB *B = &LZB[old]; free(B->b); free(B->t); B->md = md; B->h = h; B->used = lzTick; B->nt = nt; B->nn = 1; B->b = jb_alloc(sizeof(LzBn) * (size_t)(2 * nt + 2)); B->t = jb_alloc(sizeof *B->t * (size_t)nt);
    int k = 0; for (int p = 0; p < md->np; p++) for (int t = 0; t < md->p[p].ntri; t++) { B->t[k][0] = p; B->t[k++][1] = t; } LZ_SM = md; lzNode(B, 0, 0, nt); return B;
}
typedef struct { double t, u, v; int p, k; } LzH;
static void lzHitTri(const Model3 *md, int p, int k, const double *o, const double *d, double tmin, LzH *h) {
    const int *t = md->p[p].t[k]; const double *A = md->v[t[0]], *B = md->v[t[1]], *C = md->v[t[2]]; double e1[3], e2[3], s[3]; for (int q = 0; q < 3; q++) { e1[q] = B[q] - A[q]; e2[q] = C[q] - A[q]; s[q] = o[q] - A[q]; }
    double pv[3] = {d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]}, det = dot3(e1, pv); if (fabs(det) < 1e-14) return; det = 1 / det;
    double u = dot3(s, pv) * det; if (u < -1e-9 || u > 1 + 1e-9) return; double qv[3] = {s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0]}, v = dot3(d, qv) * det; if (v < -1e-9 || u + v > 1 + 1e-9) return;
    double x = dot3(e2, qv) * det; if (x > tmin && x < h->t) { h->t = x; h->u = u; h->v = v; h->p = p; h->k = k; }
}
static int lzBox(const LzBn *b, const double *o, const double *iv, double tm) { double a = 0, z = tm; for (int q = 0; q < 3; q++) { double u = (b->lo[q] - o[q]) * iv[q], v = (b->hi[q] - o[q]) * iv[q]; if (u > v) { double w = u; u = v; v = w; } if (u > a) a = u; if (v < z) z = v; } return a <= z; }
/* 물체 하나와 만나는 가장 가까운 곳 — n = 세계 법선 (굽은 면은 이어진 법선) */
static int lzObj(const LzO *O, const double *o, const double *d, double *tb, double *n) {
    double e[3] = {O->P[0] - o[0], O->P[1] - o[1], O->P[2] - o[2]}, tc = dot3(e, d); if (tc < -O->R || tc > *tb + O->R || dot3(e, e) - tc * tc > O->R * O->R) return 0;
    double lo[3], ld[3]; for (int q = 0; q < 3; q++) { lo[q] = -(O->M[0][q] * e[0] + O->M[1][q] * e[1] + O->M[2][q] * e[2]) / O->s[q]; ld[q] = (O->M[0][q] * d[0] + O->M[1][q] * d[1] + O->M[2][q] * d[2]) / O->s[q]; }
    const Model3 *md = O->md; LzH h = {*tb, 0, 0, -1, 0}; LzB *B = O->tr;
    if (B) { double iv[3]; for (int q = 0; q < 3; q++) iv[q] = 1 / (fabs(ld[q]) < 1e-12 ? 1e-12 : ld[q]); int st[64], sp = 0; st[sp++] = 0;
        while (sp) { const LzBn *b = &B->b[st[--sp]]; if (!lzBox(b, lo, iv, h.t)) continue; if (b->n) { for (int k = b->l; k < b->l + b->n; k++) lzHitTri(md, B->t[k][0], B->t[k][1], lo, ld, 1e-4, &h); } else if (sp < 62) { st[sp++] = b->l; st[sp++] = b->l + 1; } } }
    else for (int p = 0; p < md->np; p++) for (int k = 0; k < md->p[p].ntri; k++) lzHitTri(md, p, k, lo, ld, 1e-4, &h);
    if (h.p < 0) return 0; *tb = h.t; const int *t = md->p[h.p].t[h.k]; double e1[3], e2[3], g[3], m[3];
    for (int q = 0; q < 3; q++) { e1[q] = md->v[t[1]][q] - md->v[t[0]][q]; e2[q] = md->v[t[2]][q] - md->v[t[0]][q]; } g[0] = e1[1] * e2[2] - e1[2] * e2[1]; g[1] = e1[2] * e2[0] - e1[0] * e2[2]; g[2] = e1[0] * e2[1] - e1[1] * e2[0];
    double gl = sqrt(dot3(g, g)); if (gl < 1e-20) return 0; for (int q = 0; q < 3; q++) g[q] /= gl; memcpy(m, g, sizeof m);
    if (md->shape && !strcmp(md->shape, "sphere")) { double w = 0; for (int q = 0; q < 3; q++) { m[q] = lo[q] + ld[q] * h.t; w += m[q] * m[q]; } if (w > 1e-12 && dot3(m, g) / sqrt(w) > 0.7) { w = sqrt(w); for (int q = 0; q < 3; q++) m[q] /= w; } else memcpy(m, g, sizeof m); }
    else if (md->p[h.p].nrm) { const float *f = md->p[h.p].nrm[h.k]; double w = 0, r[3]; for (int q = 0; q < 3; q++) { r[q] = f[q] * (1 - h.u - h.v) + f[3 + q] * h.u + f[6 + q] * h.v; w += r[q] * r[q]; } w = sqrt(w); double k = w > 1e-9 ? dot3(r, g) / w : 0; if (fabs(k) > 0.5) for (int q = 0; q < 3; q++) m[q] = r[q] / w; }
    double wn[3], l = 0; for (int q = 0; q < 3; q++) { double x = 0; for (int j = 0; j < 3; j++) x += O->M[q][j] * m[j] / O->s[j]; wn[q] = x; l += x * x; } l = sqrt(l); for (int q = 0; q < 3; q++) n[q] = wn[q] / l; return 1;
}
static void lzScene(DrawList *dl) {
    nLZO = 0; lzTick++;
    for (int i = 0; i < dl->n; i++) { Obj *o = dl->v[i]; if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->off || o->ter || o->gas || o->alpha == 0) continue; M3 *m = o->m3; Model3 *md = m->model; if (md->cave || md->liq || md->wat || md->nv < 3) continue;
        int gls = m->rtr && OPX_SHADER, met = !gls && ((m->metal > 0.4) || (m->pb && m->pbM > 0.6 && m->pbR >= 0 && m->pbR < 0.3)); if (!gls && o->alpha > 0 && o->alpha < 200) continue;   /* 보통 반투명은 지나감 */
        if (!o->scale[0] || !o->scale[1] || !m->sz) continue; if (md->rad <= 0) { double r2 = 0; for (int v = 0; v < md->nv; v++) r2 = fmax(r2, dot3(md->v[v], md->v[v])); md->rad = sqrt(r2); }
        if (nLZO == capLZO) { capLZO = capLZO ? capLZO * 2 : 128; LZO = jb_realloc(LZO, sizeof(LzO) * (size_t)capLZO); } LzO *O = &LZO[nLZO++]; memset(O, 0, sizeof *O);
        O->o = o; O->md = md; O->tr = lzTree(md); O->P[0] = o->pos[0]; O->P[1] = o->pos[1]; O->P[2] = m->z; O->s[0] = o->scale[0]; O->s[1] = o->scale[1]; O->s[2] = m->sz; O->R = md->rad * fmax(fabs(O->s[0]), fmax(fabs(O->s[1]), fabs(O->s[2]))) * (md->sk ? 1.6 : 1.001) + 1e-6;
        double D = M_PI / 180, cx = cos(m->rot[0] * D), sx = sin(m->rot[0] * D), cy = cos(m->rot[1] * D), sy = sin(m->rot[1] * D), cz = cos(m->rot[2] * D), sz = sin(m->rot[2] * D);
        for (int k = 0; k < 3; k++) { double x = k == 0, y = k == 1, z = k == 2, t; t = x * cz - y * sz; y = x * sz + y * cz; x = t; t = y * cx - z * sx; z = y * sx + z * cx; y = t; t = x * cy + z * sy; z = -x * sy + z * cy; x = t; O->M[0][k] = x; O->M[1][k] = y; O->M[2][k] = z; }
        int R_, G_, B_; hexRGB(ocol(o), &R_, &G_, &B_); O->mc[0] = R_ / 255.f; O->mc[1] = G_ / 255.f; O->mc[2] = B_ / 255.f;
        if (gls) { O->kind = 1; int nr = m->refr == 2 || (!OPX_REFR && m->refr != 1); O->ior = nr ? 1.f : m->ior > 0 ? m->ior : 1.4f; int al = o->alpha < 0 ? 255 : o->alpha; O->sg = (float)(-log(1 - fmin(al, 247) / 255.0) / fmax(1e-3, O->R)); }
        else if (met) { O->kind = 2; O->mt = (float)(m->metal > 0.4 ? m->metal : m->pbM); if (m->metal > 0.4) for (int q = 0; q < 3; q++) O->mc[q] = (float)m->metalC[q]; }
    }
}
/* 지형 · 동굴: 막혔는지만 알 수 있으므로 절반씩 좁힘 */
static double lzGround(const double *o, const double *d, double L) {
    for (int c = 0; c < nCAVES; c++) { double h = 0; if (cave_ray(CAVES[c], o, d, L, &h) && h > 0 && h < L) L = h; }
    for (int t = 0; t < nTERS; t++) { Terra *T = TERS[t]; if (!T || !T->o || T->o->dead || T->o->off) continue; double e[3]; for (int q = 0; q < 3; q++) e[q] = o[q] + d[q] * L; if (!ter_occluded(T, o, e)) continue;
        double lo = 0, hi = L; for (int k = 0; k < 14; k++) { double m = (lo + hi) / 2; for (int q = 0; q < 3; q++) e[q] = o[q] + d[q] * m; if (ter_occluded(T, o, e)) hi = m; else lo = m; } L = hi; }
    return L;
}
typedef struct { double a[3], b[3], fog; float e[3]; unsigned long long sig; int hit, in, end; } LzN;
typedef struct { double p[3], d[3], fog; float e[3]; unsigned long long sig; int in, dep; } LzR;
/* 파장 하나 (x = −1 빨강 … 1 보라) 의 길 */
static int lzTrace(const double *p, const double *d, double x, LzN *N) {
    LzR st[24]; int sp = 0, n = 0; LzR r; memset(&r, 0, sizeof r); memcpy(r.p, p, sizeof r.p); memcpy(r.d, d, sizeof r.d); r.e[0] = r.e[1] = r.e[2] = 1; r.sig = 1; r.in = -1; st[sp++] = r;
    while (sp && n < LZ_NODE) { r = st[--sp]; double L = fmax(0, LZ_LEN - r.fog), nr[3] = {0, 0, 0}, nn[3]; int h = -1; if (L < 1e-3) continue; if (r.in < 0) L = lzGround(r.p, r.d, L); double Lg = L;
        for (int i = 0; i < nLZO; i++) if ((r.in < 0 || i == r.in) && lzObj(&LZO[i], r.p, r.d, &L, nn)) { h = i; memcpy(nr, nn, sizeof nr); }
        LzN *q = &N[n++]; memcpy(q->a, r.p, sizeof q->a); for (int k = 0; k < 3; k++) q->b[k] = r.p[k] + r.d[k] * L; q->fog = r.fog; memcpy(q->e, r.e, sizeof q->e); q->sig = r.sig; q->hit = h; q->in = r.in >= 0; q->end = h >= 0 || (r.in < 0 && Lg < LZ_LEN - r.fog - 1e-6);
        if (h < 0 || r.dep >= 9) continue; const LzO *O = &LZO[h]; double c = dot3(r.d, nr); if (O->kind == 0) continue; if (c > 0) { for (int k = 0; k < 3; k++) nr[k] = -nr[k]; } else c = -c;
        q->end = 0; if (r.in >= 0) for (int k = 0; k < 3; k++) r.e[k] *= expf(-O->sg * (float)L * (1 - O->mc[k]));
        LzR s = r; memcpy(s.p, q->b, sizeof s.p); s.fog = r.fog + (r.in >= 0 ? 0 : L); s.dep++;
        double rf = 1; if (O->kind == 1) { double ior = O->ior + (O->ior - 1) * 0.11 * x, eta = r.in >= 0 ? ior : 1 / ior, k2 = 1 - eta * eta * (1 - c * c);
            if (k2 > 0) { double ct = sqrt(k2), rs = (eta * c - ct) / (eta * c + ct), rp = (c - eta * ct) / (c + eta * ct); rf = (rs * rs + rp * rp) / 2; LzR u = s; for (int k = 0; k < 3; k++) u.d[k] = eta * r.d[k] + (eta * c - ct) * nr[k]; double l = sqrt(dot3(u.d, u.d)); for (int k = 0; k < 3; k++) { u.d[k] /= l; u.e[k] *= (float)(1 - rf); }
                u.in = r.in >= 0 ? -1 : h; u.sig = r.sig * 4 + 1; 
                for (int k = 0; k < 3; k++) { s.e[k] *= (float)rf; s.d[k] = r.d[k] + 2 * c * nr[k]; } s.sig = r.sig * 4 + 2; if (fmaxf(s.e[0], fmaxf(s.e[1], s.e[2])) > 0.03f && sp < 22) st[sp++] = s; if (fmaxf(u.e[0], fmaxf(u.e[1], u.e[2])) > 0.03f && sp < 23) st[sp++] = u; continue; } }
        else for (int k = 0; k < 3; k++) s.e[k] *= O->mt * O->mc[k];
        for (int k = 0; k < 3; k++) s.d[k] = r.d[k] + 2 * c * nr[k]; s.sig = r.sig * 4 + 2; if (fmaxf(s.e[0], fmaxf(s.e[1], s.e[2])) > 0.03f && sp < 23) st[sp++] = s; }
    return n;
}
static double lzD(const double *a, const double *b) { double d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; return sqrt(dot3(d, d)); }
static float LZ_GP = 1;   /* 번진 빛의 몫 (퍼지는 빛은 줄기만 밝힘) */
static void lzPush(const LzN *A, const LzN *B, const float *c, double w, double st) {
    if (nLZS >= LZ_SEG || fmaxf(c[0], fmaxf(c[1], c[2])) < 0.01f) return; LzSeg *S = &LZS[nLZS]; memset(S, 0, sizeof *S);
    memcpy(S->a[0], A->a, 24); memcpy(S->a[1], B->a, 24); memcpy(S->b[0], A->b, 24); memcpy(S->b[1], B->b, 24); if (lzD(A->a, A->b) < 1e-4 && lzD(B->a, B->b) < 1e-4) return;
    memcpy(S->c, c, sizeof S->c); S->t0 = (float)exp(-st * A->fog); S->t1 = (float)exp(-st * (A->fog + (A->in ? 0 : lzD(A->a, A->b)))); S->w = S->w2 = (float)w; S->gp = LZ_GP; S->end = A->end || B->end; S->in = A->in; S->gm = !A->in; nLZS++;
}
/* 색 갈래 k 의 몫 (더하면 1, 1, 1) */
static void lzBand(int k, float *c) { static float T[LZ_K][3]; static int ok; if (!ok) { float s[3] = {0, 0, 0}; for (int i = 0; i < LZ_K; i++) { double x = (i + 0.5) / LZ_K; T[i][0] = (float)(exp(-pow((x - 0.16) / 0.19, 2)) + 0.38 * exp(-pow((x - 0.97) / 0.10, 2))); T[i][1] = (float)exp(-pow((x - 0.46) / 0.17, 2)); T[i][2] = (float)exp(-pow((x - 0.78) / 0.17, 2)); for (int q = 0; q < 3; q++) s[q] += T[i][q]; } for (int i = 0; i < LZ_K; i++) for (int q = 0; q < 3; q++) T[i][q] /= s[q]; ok = 1; } memcpy(c, T[k], 12); }
/* 퍼지는 빛 (opx.setLaser 의 [가로, 세로] 각도): 부채꼴 = 이웃한 두 광선 사이가 한 조각 (물체 가장자리는 반씩 좁혀 광선을 더 보냄)
 *   원뿔 = 벌집 모양으로 보낸 광선마다 이웃과의 간격만큼 굵어지는 빛 → 더하면 매끈한 원뿔 */
#define LZ_WR 72
static LzN LZWN[LZ_WR][LZ_NODE]; static int LZWc[LZ_WR];
static void lzDir(const double *d, const double *r, const double *u, double x, double y, double *o) { double tx = tan(x), ty = tan(y), l = 0; for (int q = 0; q < 3; q++) { o[q] = d[q] + r[q] * tx + u[q] * ty; l += o[q] * o[q]; } l = sqrt(l); for (int q = 0; q < 3; q++) o[q] /= l; }
static const LzN *lzSame(int ray, unsigned long long sig) { for (int g = 0; g < LZWc[ray]; g++) if (LZWN[ray][g].sig == sig) return &LZWN[ray][g]; return NULL; }
static int lzAlike(int a, int b) { if (LZWc[a] != LZWc[b]) return 0; for (int g = 0; g < LZWc[a]; g++) { const LzN *q = lzSame(b, LZWN[a][g].sig); if (!q || q->hit != LZWN[a][g].hit) return 0; } return 1; }
static void lzWide(const OpxLaser *Z, const double *d, double st) {
    double r[3] = {d[2], 0, -d[0]}, u[3], l = sqrt(dot3(r, r)); if (l < 1e-6) { r[0] = 1; r[1] = r[2] = 0; l = 1; } for (int q = 0; q < 3; q++) r[q] /= l;
    u[0] = d[1] * r[2] - d[2] * r[1]; u[1] = d[2] * r[0] - d[0] * r[2]; u[2] = d[0] * r[1] - d[1] * r[0]; double hx = Z->sp[0] * M_PI / 360, hy = Z->sp[1] * M_PI / 360, D[3];
    /* 세기: 넓게 퍼질수록 옅어지되, 1 이면 눈에 보이게 (거리 1 에서의 너비와 굵기의 비의 제곱근만큼 밝힘) */
    double bx = fmax(1, 2 * tan(hx) / (2.5 * Z->w)), by = fmax(1, 2 * tan(hy) / (2.5 * Z->w)), ba = fmin(6, sqrt(bx * by)), am = ba * Z->s; LZ_GP = (float)(fmin(ba, 1.5) / ba);
    if (hx <= 0 || hy <= 0) { double H = hx > 0 ? hx : hy, T[LZ_WR]; int ord[LZ_WR], n = (int)ceil(2 * H * 180 / M_PI / 1.5) + 1; n = n < 9 ? 9 : n > 33 ? 33 : n;
        for (int k = 0; k < n; k++) { T[k] = -H + 2 * H * k / (n - 1); ord[k] = k; lzDir(d, r, u, hx > 0 ? T[k] : 0, hx > 0 ? 0 : T[k], D); LZWc[k] = lzTrace(Z->p, D, 0, LZWN[k]); }
        int tot = n; for (int k = 0; k + 1 < n; k++) { int a = ord[k], b = ord[k + 1]; if (tot >= LZ_WR || lzAlike(a, b) || fabs(T[b] - T[a]) < 0.0012) continue; int c = tot++; T[c] = (T[a] + T[b]) / 2; lzDir(d, r, u, hx > 0 ? T[c] : 0, hx > 0 ? 0 : T[c], D); LZWc[c] = lzTrace(Z->p, D, 0, LZWN[c]); memmove(ord + k + 2, ord + k + 1, sizeof(int) * (size_t)(n - k - 1)); ord[k + 1] = c; n++; k--; }
        for (int k = 0; k + 1 < n; k++) { int a = ord[k], b = ord[k + 1]; double f = am * (T[b] - T[a]) / (2 * H);
            for (int g = 0; g < LZWc[a]; g++) { const LzN *A = &LZWN[a][g], *B = lzSame(b, A->sig); if (!B || B->hit != A->hit) continue; float c[3]; for (int q = 0; q < 3; q++) c[q] = (float)(Z->c[q] * f * (A->e[q] + B->e[q]) / 2); lzPush(A, B, c, Z->w, st); } }
        return; }
    int RN = lzPx() ? 4 : 2; double X[LZ_WR][2]; int n = 0; for (int j = -RN; j <= RN; j++) for (int i = -RN; i <= RN; i++) { double x = i + j * 0.5, y = j * 0.8660254; if (x * x + y * y > (RN + 0.1) * (RN + 0.1) || n >= LZ_WR) continue; X[n][0] = x; X[n][1] = y; lzDir(d, r, u, hx * x / (RN + 0.5), hy * y / (RN + 0.5), D); LZWc[n] = lzTrace(Z->p, D, 0, LZWN[n]); n++; }
    for (int k = 0; k < n; k++) for (int g = 0; g < LZWc[k]; g++) { const LzN *A = &LZWN[k][g]; double sa = 0, sb = 0; int m = 0; for (int j = 0; j < n; j++) { double dx = X[j][0] - X[k][0], dy = X[j][1] - X[k][1]; if (j == k || dx * dx + dy * dy > 1.1) continue; const LzN *B = lzSame(j, A->sig); if (!B || B->hit != A->hit) continue; sa += lzD(A->a, B->a); sb += lzD(A->b, B->b); m++; }
        if (m) { sa /= m; sb /= m; } else { sb = lzD(A->a, A->b) * sqrt(tan(hx) * tan(hy)) / RN; sa = 0; }
        float c[3]; for (int q = 0; q < 3; q++) c[q] = (float)(Z->c[q] * am * A->e[q] / n); int was = nLZS; lzPush(A, A, c, Z->w, st); if (nLZS > was) { LzSeg *S = &LZS[was]; double wa = hypot(Z->w, 0.6 * sa), wb = hypot(Z->w, 0.6 * sb); S->w = (float)wa; S->w2 = (float)wb; for (int q = 0; q < 3; q++) S->c[q] *= (float)(Z->w / wa); S->w0 = (float)Z->w; } }
}
static void lzRays(DrawList *dl) {
    static LzN N[LZ_K + 1][LZ_NODE]; int n[LZ_K + 1]; double st = 0.015 * OPX_AIR; nLZS = 0; lzScene(dl);
    for (int i = 0; i < nLZR; i++) { const OpxLaser *Z = &LZR[i]; double d[3] = {Z->d[0], Z->d[1], Z->d[2]}; if (Z->aim[0]) { double p[3]; if (!gfx_obj_pos3(Z->aim, p)) continue; for (int q = 0; q < 3; q++) d[q] = p[q] - Z->p[q]; double l = sqrt(dot3(d, d)); if (l < 1e-6) continue; for (int q = 0; q < 3; q++) d[q] /= l; }
        if (Z->sp[0] > 0 || Z->sp[1] > 0) { lzWide(Z, d, st); LZ_GP = 1; continue; }
        for (int k = 0; k <= LZ_K; k++) n[k] = lzTrace(Z->p, d, k * 2.0 / LZ_K - 1, N[k]);
        unsigned char used[LZ_K][LZ_NODE]; memset(used, 0, sizeof used);
        for (int k = 0; k < LZ_K; k++) for (int j = 0; j < n[k]; j++) { if (used[k][j]) continue; const LzN *A = &N[k][j], *B = NULL; int b = k; float c[3] = {0, 0, 0}, t[3]; const LzN *E = A; LzN FA, FB;
            /* 같은 길을 가는 이웃 갈래: 벌어짐이 굵기보다 훨씬 좁으면 한 줄로 합침 */
            for (int m = k; m < LZ_K; m++) { int e = -1; for (int g = 0; g < n[m + 1]; g++) if (N[m + 1][g].sig == A->sig) { e = g; break; } if (e < 0) break; const LzN *Q = &N[m + 1][e]; if (Q->hit != A->hit || fmax(lzD(Q->a, Q->b), lzD(A->a, A->b)) > 2 * fmin(lzD(Q->a, Q->b), lzD(A->a, A->b)) + 0.5) { if (m > k) break; double la = lzD(A->a, A->b), lq = lzD(Q->a, Q->b), l = fmin(la, lq); FA = *A; FB = *Q; for (int c_ = 0; c_ < 3; c_++) { FA.b[c_] = A->a[c_] + (A->b[c_] - A->a[c_]) * (la > 0 ? l / la : 0); FB.b[c_] = Q->a[c_] + (Q->b[c_] - Q->a[c_]) * (lq > 0 ? l / lq : 0); } if (la > l + 0.01) FA.end = 0; if (lq > l + 0.01) FB.end = 0; A = E = &FA; Q = &FB; } double sp = fmax(lzD(A->a, Q->a), lzD(A->b, Q->b)); if (m > k && sp > 0.35 * Z->w) break;
                lzBand(m, t); for (int q = 0; q < 3; q++) c[q] += t[q] * (E->e[q] + Q->e[q]) / 2; B = Q; b = m; E = Q; for (int g = 0; g < n[m]; g++) if (N[m][g].sig == A->sig) used[m][g] = 1; if (sp > 0.35 * Z->w) break; }
            if (!B) { B = A; lzBand(k, t); for (int q = 0; q < 3; q++) c[q] = t[q] * A->e[q] * 0.5f;   /* 두 갈래의 길이 다름 (유리 모서리) → 반씩 */
                for (int q = 0; q < 3; q++) c[q] *= (float)(Z->c[q] * Z->s); lzPush(A, A, c, Z->w, st); continue; }
            (void)b; for (int q = 0; q < 3; q++) c[q] *= (float)(Z->c[q] * Z->s); lzPush(A, B, c, Z->w, st); }
        for (int k = 1; k <= LZ_K; k++) for (int j = 0; j < n[k]; j++) { const LzN *A = &N[k][j]; int f = 0; for (int g = 0; g < n[k - 1]; g++) if (N[k - 1][g].sig == A->sig) f = 1; if (f) continue; float c[3]; lzBand(k - 1, c); for (int q = 0; q < 3; q++) c[q] *= (float)(A->e[q] * 0.5 * Z->c[q] * Z->s); lzPush(A, A, c, Z->w, st); }
    }
}
/* ---- 기본 그리기: 빛줄기 띠 ---- */
static SDL_Texture *LZT;
static void lzQuad(double P[4][3], const float *c, double a0, double a1, double u0, double u1) {   /* u 0 ~ 0.5 = 빛줄기 (가운데 0.25) · 0.5 ~ 1 = 둥근 자리 */
    if (!LZT) { enum { W = 64 }; static uint32_t px[W * W * 2]; for (int y = 0; y < W; y++) for (int x = 0; x < W * 2; x++) { double u = (x % W + 0.5) / W * 2 - 1, v = (y + 0.5) / W * 2 - 1, r2 = x < W ? u * u : u * u + v * v, a = fmax(0, exp(-r2 * 3.4) - exp(-3.4)) / (1 - exp(-3.4)); px[y * W * 2 + x] = 0x00FFFFFFu | ((uint32_t)(a * 255 + 0.5) << 24); }
        LZT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W * 2, W); if (!LZT) return; SDL_UpdateTexture(LZT, NULL, px, W * 8); }
    double mx = fmaxf(c[0], fmaxf(c[1], c[2])), am = (a0 + a1) / 2 * mx, wh = fmin(1, fmax(0, am - 1) * 0.35); if (mx <= 0) return; SDL_Color k = {0, 0, 0, (Uint8)(fmin(1, am) * 255)}; Uint8 *kk[3] = {&k.r, &k.g, &k.b}; for (int q = 0; q < 3; q++) { double v = c[q] / mx; *kk[q] = (Uint8)(255 * (v + (1 - v) * wh)); }
    CV a = terCV(P[0], u0, 0.02), b = terCV(P[1], u1, 0.02), d = terCV(P[2], u1, 0.98), e = terCV(P[3], u0, 0.98); triEmit(a, b, d, k, LZT, NULL); triEmit(a, d, e, k, LZT, NULL); triEmit(a, d, b, k, LZT, NULL); triEmit(a, e, d, k, LZT, NULL);
}
static void lzSide(const double *p, const double *d, const LzSeg *S, double w, double *s, double *hw, const double *sp) {   /* 가운데 p 에서 옆 방향과 반 너비 */
    double e[3] = {p[0] - C3E[0], p[1] - C3E[1], p[2] - C3E[2]}, z = fmax(0.05, dot3(e, C3F)), l; (void)S; s[0] = d[1] * e[2] - d[2] * e[1]; s[1] = d[2] * e[0] - d[0] * e[2]; s[2] = d[0] * e[1] - d[1] * e[0]; l = sqrt(dot3(s, s)); if (l < 1e-9) { memcpy(s, C3R, sizeof(double) * 3); l = 1; } for (int q = 0; q < 3; q++) s[q] /= l;
    double pr = fabs(dot3(s, sp)) / 2; hw[0] = fmax(2.2 * w, 1.6 * z / C3f); if (pr > 0.5 * hw[0]) hw[0] = fmin(hw[0], fmax(1.6 * z / C3f, 0.5 * pr)); hw[1] = fmax(0, pr - hw[0]); hw[0] += pr;   /* 바깥 · 고른 안쪽 — 이웃 갈래의 반쪽끼리 겹쳐 이어짐 */
}
static void lzRibbons(void) {
    int fr = T3_FR, sm = T3_SM; Img *im = T3_IMG; T3_FR = 0; T3_SM = 0; T3_IMG = NULL; T3_RTR = 0; T3_DF = 0; T3_BL = 1; double air = fmin(1.6, OPX_AIR);
    for (int i = 0; i < nLZS; i++) { const LzSeg *S = &LZS[i]; double A[3], B[3], d[3], sa[3], sb[3]; for (int q = 0; q < 3; q++) { A[q] = (S->a[0][q] + S->a[1][q]) / 2; B[q] = (S->b[0][q] + S->b[1][q]) / 2; sa[q] = S->a[1][q] - S->a[0][q]; sb[q] = S->b[1][q] - S->b[0][q]; d[q] = B[q] - A[q]; }
        double L = sqrt(dot3(d, d)); if (L < 1e-5) continue; for (int q = 0; q < 3; q++) d[q] /= L; float c[3]; for (int q = 0; q < 3; q++) c[q] = S->c[q] * OPX_AIRC[q]; int ns = L > 12 ? 8 : L > 3 ? 4 : 1, wd = S->w2 > S->w * 1.5 || fabs(lzD(S->a[0], S->a[1]) - lzD(S->b[0], S->b[1])) > 4 * S->w; if (wd) ns = L > 3 ? 14 : 8;
        for (int k = 0; k < ns; k++) { double t[2] = {wd ? pow(k / (double)ns, 1.6) : k / (double)ns, wd ? pow((k + 1) / (double)ns, 1.6) : (k + 1) / (double)ns}, C[2][3], sd[2][3], hw[2][2], am[2]; for (int e = 0; e < 2; e++) { double sp[3]; for (int q = 0; q < 3; q++) { C[e][q] = A[q] + (B[q] - A[q]) * t[e]; sp[q] = sa[q] + (sb[q] - sa[q]) * t[e]; } double we = S->w + (S->w2 - S->w) * t[e]; lzSide(C[e], d, S, we, sd[e], hw[e], sp);
                am[e] = air * (S->t0 + (S->t1 - S->t0) * t[e]) * (S->in ? 0.5 : 1) * sqrt(2.2 * S->w / hw[e][0]) * (we > S->w ? S->w / we : 1); }
            if (air > 0) for (int g = 0; g < 3; g++) { if (g == 1 && hw[0][1] <= 0 && hw[1][1] <= 0) continue; double Q[4][3], h[2][2]; for (int e = 0; e < 2; e++) { h[e][0] = g == 0 ? -hw[e][0] : g == 1 ? -hw[e][1] : hw[e][1]; h[e][1] = g == 0 ? -hw[e][1] : g == 1 ? hw[e][1] : hw[e][0]; }
                for (int q = 0; q < 3; q++) { Q[0][q] = C[0][q] + sd[0][q] * h[0][0]; Q[1][q] = C[0][q] + sd[0][q] * h[0][1]; Q[2][q] = C[1][q] + sd[1][q] * h[1][1]; Q[3][q] = C[1][q] + sd[1][q] * h[1][0]; } lzQuad(Q, c, am[0], am[1], g == 0 ? 0.005 : 0.25, g == 2 ? 0.495 : 0.25); } }
        if (S->end) { double r = S->w2 * 5, e[3], Q[4][3], z; for (int q = 0; q < 3; q++) e[q] = B[q] - C3E[q]; z = sqrt(dot3(e, e)); r = fmax(r, 2.5 * z / C3f); static const double sx[4] = {-1, 1, 1, -1}, sy[4] = {1, 1, -1, -1}; double hs = r + sqrt(dot3(sb, sb)) / 2; for (int k = 0; k < 4; k++) for (int q = 0; q < 3; q++) Q[k][q] = B[q] - e[q] / fmax(z, 1e-6) * hs * 0.8 + (C3R[q] * sx[k] + C3U[q] * sy[k]) * hs; double a = S->t1 * r / hs * (S->w2 > S->w ? 0.6 * S->w / S->w2 : 1); lzQuad(Q, S->c, a, a, 0.505, 0.995); } }
    T3_FR = fr; T3_SM = sm; T3_IMG = im; T3_BL = 0;
}
/* ---- 번진 빛의 격자 ---- */
#define LZ_G 32
static float *LZG; static int LZGn[3]; static double LZGo[3], LZGc; typedef struct { float a[3], u[3], L, c[3], hw; } LzL; static LzL LZL[LZ_SEG]; static int nLZL;
/* 벽: 격자의 이웃한 두 점 사이를 물체가 막는지 (1 = +x · 2 = +y · 4 = +z 쪽) — 번진 빛이 벽을 넘지 않게 */
static unsigned char *LZW_; static int LZN_, LZWany; static unsigned long long LZWk; static unsigned LZWv;
static int lzBlk(const double *a, const double *d, double L) {
    for (int i = 0; i < nLZO; i++) { double t = L, n[3]; if (LZO[i].kind != 1 && lzObj(&LZO[i], a, d, &t, n)) return 1; }
    return (nTERS || nCAVES) && lzGround(a, d, L) < L - 1e-9;
}
static void lzWallRun(void *cx, int s, int e) {
    (void)cx; int nx = LZGn[0], ny = LZGn[1], nz = LZGn[2]; static const double D[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int k = s; k < e; k++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) { double p[3] = {LZGo[0] + i * LZGc, LZGo[1] + j * LZGc, LZGo[2] + k * LZGc}; int f = 0; if (i + 1 < nx && lzBlk(p, D[0], LZGc)) f |= 1; if (j + 1 < ny && lzBlk(p, D[1], LZGc)) f |= 2; if (k + 1 < nz && lzBlk(p, D[2], LZGc)) f |= 4; LZW_[(k * ny + j) * nx + i] = (unsigned char)f; }
}
static unsigned long long lzMix(unsigned long long h, const void *p, size_t n) { const unsigned char *b = p; for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull; return h; }
static unsigned long long lzGeoSig(void) {
    unsigned long long h = 14695981039346656037ull; for (int i = 0; i < nLZO; i++) { const LzO *O = &LZO[i]; if (O->kind == 1) continue; h = lzMix(h, O->P, sizeof O->P); h = lzMix(h, O->s, sizeof O->s); h = lzMix(h, O->M, sizeof O->M); unsigned m = O->tr ? O->tr->h : lzHash(O->md); h = lzMix(h, &m, sizeof m); }
    return h;
}
static void lzWalls(void) {
    unsigned long long k = lzGeoSig(); k = lzMix(k, LZGn, sizeof LZGn); k = lzMix(k, LZGo, sizeof LZGo); k = lzMix(k, &LZGc, sizeof LZGc); if (k == LZWk && LZW_) return; LZWk = k; LZWv++;
    static int cap; LZN_ = LZGn[0] * LZGn[1] * LZGn[2]; if (LZN_ > cap) { cap = LZN_; LZW_ = jb_realloc(LZW_, (size_t)cap); }
    jb_pfor(LZGn[2], lzWallRun, NULL, 1); LZWany = 0; for (int i = 0; i < LZN_; i++) if (LZW_[i]) { LZWany = 1; break; }
}
/* 점 하나에서 격자 전체가 보이는 정도 (0 ~ 1): 바깥으로 한 점씩, 광원 쪽 이웃 셋의 값을 방향만큼 섞음 (막힌 쪽은 0) */
static void lzSpread(const unsigned char *W, const int *g, const int *c, float *V) {
    int nx = g[0], ny = g[1], nz = g[2], sy = nx, sz = nx * ny;
    for (int a = 0; a < nz; a++) { int k = a < nz - c[2] ? c[2] + a : nz - 1 - a, dk = k - c[2];
        for (int b = 0; b < ny; b++) { int j = b < ny - c[1] ? c[1] + b : ny - 1 - b, dj = j - c[1], q = (k * ny + j) * nx;
            for (int m = 0; m < nx; m++) { int i = m < nx - c[0] ? c[0] + m : nx - 1 - m, di = i - c[0], n = q + i, w = abs(di) + abs(dj) + abs(dk); if (!w) { V[n] = 1; continue; } float v = 0;
                if (di > 0) { if (!(W[n - 1] & 1)) v += di * V[n - 1]; } else if (di < 0 && !(W[n] & 1)) v -= di * V[n + 1];
                if (dj > 0) { if (!(W[n - sy] & 2)) v += dj * V[n - sy]; } else if (dj < 0 && !(W[n] & 2)) v -= dj * V[n + sy];
                if (dk > 0) { if (!(W[n - sz] & 4)) v += dk * V[n - sz]; } else if (dk < 0 && !(W[n] & 4)) v -= dk * V[n + sz];
                V[n] = v / w; } } }
}
/* 점 p 와 같은 쪽 (벽에 가리지 않음) 에 있는 가까운 격자점 */
static void lzNear(const double *p, int *c) {
    int b[3]; double f[3], best = 1e9; for (int q = 0; q < 3; q++) { f[q] = (p[q] - LZGo[q]) / LZGc; b[q] = (int)floor(f[q]); c[q] = (int)fmin(LZGn[q] - 1, fmax(0, floor(f[q] + 0.5))); }
    for (int m = 0; m < 8; m++) { int g[3]; double d[3], l = 0; int ok = 1; for (int q = 0; q < 3; q++) { g[q] = b[q] + (m >> q & 1); if (g[q] < 0 || g[q] >= LZGn[q]) ok = 0; d[q] = (g[q] - f[q]) * LZGc; l += d[q] * d[q]; } if (!ok || l >= best) continue; l = sqrt(l); if (l > 1e-9) { for (int q = 0; q < 3; q++) d[q] /= l; if (LZWany && lzBlk(p, d, l)) continue; } best = l * l; memcpy(c, g, sizeof g); }
}
#ifdef JB_WASM
#define LZ_LOCK()
#define LZ_UNLOCK()
#else
static SDL_SpinLock LZlk;
#define LZ_LOCK() SDL_AtomicLock(&LZlk)
#define LZ_UNLOCK() SDL_AtomicUnlock(&LZlk)
#endif
static float *LZF;   /* LZF = 점마다 빛 셋 (펴 놓은 차례) */
static void lzGridRun(void *cx, int s, int e) {
    int per = *(int *)cx, nx = LZGn[0], ny = LZGn[1]; float R = (float)(3 * LZGc), iR = 1 / R; float *A = jb_calloc(sizeof(float) * 3 * (size_t)LZN_), *V = LZWany ? jb_alloc(sizeof(float) * (size_t)LZN_ * (size_t)per) : NULL;
    for (int l = s; l < e; l++) { const LzL *Q = &LZL[l]; int ns = (int)ceil(Q->L / (2.5 * LZGc)); if (ns > per) ns = per; if (ns < 1) ns = 1;
        if (V) for (int m = 0; m < ns; m++) { double p[3]; for (int q = 0; q < 3; q++) p[q] = Q->a[q] + Q->u[q] * Q->L * (m + 0.5) / ns; int c[3]; lzNear(p, c); lzSpread(LZW_, LZGn, c, V + (size_t)LZN_ * m); }
        for (int n = 0; n < LZN_; n++) { int i = n % nx, j = n / nx % ny, k = n / nx / ny; float d[3] = {(float)(LZGo[0] + i * LZGc) - Q->a[0], (float)(LZGo[1] + j * LZGc) - Q->a[1], (float)(LZGo[2] + k * LZGc) - Q->a[2]}, z = d[0] * Q->u[0] + d[1] * Q->u[1] + d[2] * Q->u[2], h2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2] - z * z, h = sqrtf(h2 > 1e-10f ? h2 : 1e-10f), u = h2 * iR * iR, K = u < 1 ? (3.75f - 5 * u + 2.25f * u * u) * iR : 1 / h, t0 = atanf(-z / h), th = atanf((Q->L - z) / h) - t0;
            if (V && u > 1) { float a = t0, g = 0; for (int m = 0; m < ns; m++) { float b = atanf((Q->L * (m + 1) / ns - z) / h); g += (b - a) * V[(size_t)LZN_ * m + n]; a = b; } float f = fminf(1, (h * iR - 1) / 0.6f); f = f * f * (3 - 2 * f); th += (g - th) * f; }   /* 3 칸 안은 화소마다 빼는 몫과 맞아야 하므로 그대로 */
            float v = K * th; for (int q = 0; q < 3; q++) A[n * 3 + q] += v * Q->c[q]; } }
    LZ_LOCK(); for (int n = 0; n < LZN_ * 3; n++) LZF[n] += A[n]; LZ_UNLOCK(); free(A); free(V);
}
/* 끝없이 퍼지는 빛: 격자에 담긴 빛을 다시 광원으로 — 4 칸 덩어리끼리 값이 멎을 때까지 되풀이한 뒤 두 칸마다 모음 */
static float *LZT_, *LZD_; static unsigned char *LZCw; static int LZB_, LZC_, LZBn[3], LZCn[3];
static void lzLinkRun(void *cx, int s, int e) {
    (void)cx; float *V = jb_alloc(sizeof(float) * (size_t)LZC_);
    for (int b = s; b < e; b++) { int c[3] = {b % LZBn[0] * 2 + 1, b / LZBn[0] % LZBn[1] * 2 + 1, b / LZBn[0] / LZBn[1] * 2 + 1}; for (int q = 0; q < 3; q++) if (c[q] > LZCn[q] - 1) c[q] = LZCn[q] - 1; if (LZWany) lzSpread(LZCw, LZCn, c, V);
        float *T = LZT_ + (size_t)b * LZC_; int r = 0; for (int k = 0; k < LZCn[2]; k++) for (int j = 0; j < LZCn[1]; j++) { int d0 = (k - c[2]) * (k - c[2]) + (j - c[1]) * (j - c[1]); for (int i = 0; i < LZCn[0]; i++, r++) T[r] = LZD_[d0 + (i - c[0]) * (i - c[0])] * (LZWany ? V[r] : 1); } }
    free(V);
}
static void lzLinks(double sg) {
    static int cap, cw; for (int q = 0; q < 3; q++) { LZBn[q] = (LZGn[q] + 3) / 4; LZCn[q] = LZGn[q] / 2; } LZB_ = LZBn[0] * LZBn[1] * LZBn[2]; LZC_ = LZCn[0] * LZCn[1] * LZCn[2]; int n = LZB_ * LZC_; if (n > cap) { cap = n; LZT_ = jb_realloc(LZT_, sizeof(float) * (size_t)n); } if (LZC_ > cw) { cw = LZC_; LZCw = jb_realloc(LZCw, (size_t)cw); }
    for (int k = 0; k < LZCn[2]; k++) for (int j = 0; j < LZCn[1]; j++) for (int i = 0; i < LZCn[0]; i++) { int f = (2 * k * LZGn[1] + 2 * j) * LZGn[0] + 2 * i; LZCw[(k * LZCn[1] + j) * LZCn[0] + i] = (unsigned char)((LZW_[f] | (LZW_[f + 1] & 1) | (LZW_[f + LZGn[0]] & 2) | (LZW_[f + LZGn[0] * LZGn[1]] & 4))); }
    int nd = 3 * (LZ_G / 2) * (LZ_G / 2) + 1; if (!LZD_) LZD_ = jb_alloc(sizeof(float) * (size_t)nd); double h = 2 * LZGc, bs = 2 * h, vol = bs * bs * bs; for (int i = 0; i < nd; i++) LZD_[i] = (float)(sg * vol * exp(-sg * h * sqrt(i)) / (4 * M_PI * (i * h * h + 0.36 * bs * bs)));
    jb_pfor(LZB_, lzLinkRun, NULL, 1);
}
static int lzBC(int b) { int c[3] = {b % LZBn[0] * 2 + 1, b / LZBn[0] % LZBn[1] * 2 + 1, b / LZBn[0] / LZBn[1] * 2 + 1}; for (int q = 0; q < 3; q++) if (c[q] > LZCn[q] - 1) c[q] = LZCn[q] - 1; return (c[2] * LZCn[1] + c[1]) * LZCn[0] + c[0]; }
static void lzBounce(void) {
    static unsigned v = ~0u; static double sgo = -1; static float D[1536], B[1536], N[1536], *G; static int cg, bc[512]; double sg = 0.138 * OPX_AIR / (0.4 + OPX_AIR); int nx = LZGn[0], ny = LZGn[1], nz = LZGn[2];   /* 덩어리는 많아야 8 × 8 × 8 */
    if (v != LZWv || sgo != sg) { v = LZWv; sgo = sg; lzLinks(sg); if (LZC_ > cg) { cg = LZC_; G = jb_realloc(G, sizeof(float) * 3 * (size_t)cg); } for (int b = 0; b < LZB_; b++) bc[b] = lzBC(b); }
    memset(D, 0, sizeof D); for (int k = 0; k < nz; k++) for (int j = 0; j < ny; j++) { int b = (k / 4 * LZBn[1] + j / 4) * LZBn[0], n = (k * ny + j) * nx; for (int i = 0; i < nx; i++) for (int q = 0; q < 3; q++) D[(b + i / 4) * 3 + q] += LZF[(n + i) * 3 + q] / 64; }
    memcpy(B, D, sizeof B);
    for (int it = 0; it < 24; it++) { memset(N, 0, sizeof N); for (int b = 0; b < LZB_; b++) { const float *T = LZT_ + (size_t)b * LZC_; float r = B[b * 3], g = B[b * 3 + 1], u = B[b * 3 + 2]; if (r + g + u <= 0) continue; for (int c = 0; c < LZB_; c++) { float t = T[bc[c]]; N[c * 3] += t * r; N[c * 3 + 1] += t * g; N[c * 3 + 2] += t * u; } }
        float df = 0, mx = 1e-9f; for (int c = 0; c < LZB_ * 3; c++) { float n = D[c] + N[c]; df = fmaxf(df, fabsf(n - B[c])); mx = fmaxf(mx, n); B[c] = n; } if (df < 0.004f * mx) break; }
    memset(G, 0, sizeof(float) * 3 * (size_t)LZC_); for (int b = 0; b < LZB_; b++) { const float *T = LZT_ + (size_t)b * LZC_; float r = B[b * 3], g = B[b * 3 + 1], u = B[b * 3 + 2]; for (int c = 0; c < LZC_; c++) { G[c * 3] += T[c] * r; G[c * 3 + 1] += T[c] * g; G[c * 3 + 2] += T[c] * u; } }
    const float *C = G;   /* 두 칸 격자 → 점마다 (벽 너머의 이웃은 빼고 섞음) */
    for (int k = 0; k < nz; k++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) { int n = (k * ny + j) * nx + i; float a[3] = {0, 0, 0}, w = 0; for (int m = 0; m < 8; m++) { int x = i, y = j, z = k, ok = 1, nn = n; if (!(i & 1) && (m & 1)) continue; if (!(j & 1) && (m & 2)) continue; if (!(k & 1) && (m & 4)) continue;
                if (i & 1) { if (m & 1) { if (LZW_[nn] & 1) ok = 0; x++; nn++; if (x / 2 >= LZCn[0]) continue; } else { x--; nn--; if (LZW_[nn] & 1) ok = 0; } }
                if (j & 1) { if (m & 2) { if (LZW_[nn] & 2) ok = 0; y++; nn += nx; if (y / 2 >= LZCn[1]) continue; } else { y--; nn -= nx; if (LZW_[nn] & 2) ok = 0; } }
                if (k & 1) { if (m & 4) { if (LZW_[nn] & 4) ok = 0; z++; if (z / 2 >= LZCn[2]) continue; } else { z--; nn -= nx * ny; if (LZW_[nn] & 4) ok = 0; } }
                float f = ok ? 1 : 1e-4f; const float *c = C + 3 * ((z / 2 * LZCn[1] + y / 2) * LZCn[0] + x / 2); for (int q = 0; q < 3; q++) a[q] += f * c[q]; w += f; }
            if (w > 0) for (int q = 0; q < 3; q++) LZF[n * 3 + q] += a[q] / w; }
}
static void lzGrid(void) {   /* 빛줄기가 바뀔 때만 */
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}; nLZL = 0;
    double sp = 0; for (int i = 0; i < nLZS; i++) { const LzSeg *S = &LZS[i]; if (!S->gm) continue; for (int e = 0; e < 2; e++) for (int q = 0; q < 3; q++) { lo[q] = fmin(lo[q], S->a[e][q]); hi[q] = fmax(hi[q], S->a[e][q]); if (S->end) { lo[q] = fmin(lo[q], S->b[e][q]); hi[q] = fmax(hi[q], S->b[e][q]); } } }
    for (int q = 0; q < 3; q++) sp = fmax(sp, hi[q] - lo[q]); sp = fmax(6, sp * 0.5);   /* 아무 데도 닿지 않고 뻗는 빛은 여기까지만 (격자가 커져 번짐이 뭉개지지 않게) */
    for (int i = 0; i < nLZS; i++) { const LzSeg *S = &LZS[i]; if (!S->gm || S->end) continue; double L = lzD(S->a[0], S->b[0]), k = L > sp ? sp / L : 1; for (int q = 0; q < 3; q++) { double x = S->a[0][q] + (S->b[0][q] - S->a[0][q]) * k; lo[q] = fmin(lo[q], x); hi[q] = fmax(hi[q], x); } }
    LZGn[0] = 0; if (hi[0] < lo[0]) return; double mx = fmax(hi[0] - lo[0], fmax(hi[1] - lo[1], hi[2] - lo[2])); static double gk = 0; if (!gk) { const char *e = getenv("JDH_LASERCELL"); gk = e ? atof(e) : 1; } LZGc = fmax(0.02, mx * 1.35 / (LZ_G - 9)); LZGc = pow(1.12, ceil(log(LZGc) / log(1.12) - 1e-6)) * gk;   /* 빛이 조금 움직여도 격자는 제자리 (벽을 다시 재지 않음) */
    double pad = 4 * LZGc + mx * 0.17;
    for (int q = 0; q < 3; q++) { LZGn[q] = (int)ceil((hi[q] - lo[q] + 2 * pad) / LZGc) + 1; if (LZGn[q] > LZ_G) LZGn[q] = LZ_G; if (LZGn[q] < 8) LZGn[q] = 8; LZGn[q] = LZGn[q] + 3 < LZ_G ? (LZGn[q] + 3) & ~3 : LZ_G; LZGo[q] = floor(((lo[q] + hi[q]) / 2 - (LZGn[q] - 1) * LZGc / 2) / (2 * LZGc) + 0.5) * 2 * LZGc + 0.37 * LZGc; }
    for (int i = 0; i < nLZS; i++) { const LzSeg *S = &LZS[i]; if (!S->gm) continue; double A[3], B[3]; for (int q = 0; q < 3; q++) { A[q] = (S->a[0][q] + S->a[1][q]) / 2; B[q] = (S->b[0][q] + S->b[1][q]) / 2; } double L = lzD(A, B); if (L < 1e-5) continue; float am = (S->t0 + S->t1) / 2;
        int j = 0; for (; j < nLZL; j++) { LzL *Q = &LZL[j]; double e[3] = {Q->a[0] + Q->u[0] * Q->L, Q->a[1] + Q->u[1] * Q->L, Q->a[2] + Q->u[2] * Q->L}, a[3] = {Q->a[0], Q->a[1], Q->a[2]}; if (lzD(a, A) < 0.5 * LZGc && lzD(e, B) < 0.5 * LZGc) { Q->hw = fmaxf(Q->hw, (float)((lzD(a, A) + lzD(e, B)) / 2)); break; } }   /* 격자로는 구별되지 않는 이웃은 합침 */
        LzL *Q = &LZL[j]; if (j == nLZL) { nLZL++; for (int q = 0; q < 3; q++) { Q->a[q] = (float)A[q]; Q->u[q] = (float)((B[q] - A[q]) / L); Q->c[q] = 0; } Q->L = (float)L; Q->hw = 0; } Q->hw = fmaxf(Q->hw, (float)((lzD(S->a[0], S->a[1]) + lzD(S->b[0], S->b[1])) / 4)); if (S->w2 > S->w) Q->hw = fmaxf(Q->hw, 0.85f * (S->w + S->w2)); for (int q = 0; q < 3; q++) Q->c[q] += S->c[q] * am * S->gp * (S->w2 > S->w ? S->w / S->w0 : 1); }
    static int cap; int ty = (LZGn[2] + 7) / 8, n = LZGn[0] * 8 * LZGn[1] * ty * 4; if (n > cap) { cap = n; LZG = jb_realloc(LZG, sizeof(float) * (size_t)cap); } memset(LZG, 0, sizeof(float) * (size_t)n);
    double T_[4]; T_[0] = perf_now(); lzWalls(); T_[1] = perf_now(); static int fc; if (LZN_ > fc) { fc = LZN_; LZF = jb_realloc(LZF, sizeof(float) * 3 * (size_t)fc); } memset(LZF, 0, sizeof(float) * 3 * (size_t)LZN_); int per = nLZL ? 160 / nLZL : 1; per = per > 8 ? 8 : per < 1 ? 1 : per; jb_pfor(nLZL, lzGridRun, &per, 1); static int nob = -1; if (nob < 0) nob = getenv("JDH_LASER1") != NULL; T_[2] = perf_now(); if (!nob) lzBounce(); T_[3] = perf_now(); if (getenv("JDH_LZT")) fprintf(stderr, "[lzt] n %d lines %d wall %.1f run %.1f bounce %.1f\n", LZN_, nLZL, T_[1] - T_[0], T_[2] - T_[1], T_[3] - T_[2]);
    for (int m = 0; m < LZN_; m++) { int i = m % LZGn[0], j = m / LZGn[0] % LZGn[1], k = m / LZGn[0] / LZGn[1]; float *g = LZG + 4 * (((k / 8) * LZGn[1] + j) * LZGn[0] * 8 + (k % 8) * LZGn[0] + i); g[0] = LZF[m * 3]; g[1] = LZF[m * 3 + 1]; g[2] = LZF[m * 3 + 2]; g[3] = 1; }
}
/* ---- 한 프레임 ---- */
static void lzFrame(DrawList *dl) {
    if (!nLZR) { if (nLZS) { nLZS = 0; } return; }
    if (!MIRP && !ENV_CAP) { static LzSeg old[LZ_SEG]; static int no = -1; double t0 = perf_now(); lzRays(dl); LZ_MS = perf_now() - t0; if (no != nLZS || memcmp(old, LZS, sizeof(LzSeg) * (size_t)nLZS)) { no = nLZS; memcpy(old, LZS, sizeof(LzSeg) * (size_t)nLZS); LZ_VER++; }
        static int dbg = -1; if (dbg < 0) { const char *e = getenv("JDH_LASERLOG"); dbg = e ? atoi(e) : 0; } if (dbg) { fprintf(stderr, "[laser] %d", nLZS); if (dbg == 2) { fprintf(stderr, " 길 %.2f ms 격자 %.2f ms\n", LZ_MS, LZ_GMS); goto drw; } for (int i = 0; i < nLZS; i++) fprintf(stderr, " | %.3f %.3f %.3f > %.3f %.3f %.3f c %.3f %.3f %.3f%s%s", LZS[i].a[0][0], LZS[i].a[0][1], LZS[i].a[0][2], LZS[i].b[0][0], LZS[i].b[0][1], LZS[i].b[0][2], LZS[i].c[0], LZS[i].c[1], LZS[i].c[2], LZS[i].in ? " in" : "", LZS[i].end ? " end" : ""); fputc('\n', stderr); } }
drw:
    if (!lzPx()) lzRibbons();
}
/* GPU: 격자 + 토막마다 식 → 16 비트 판에 모아 (모자란 몫은 음수) 화면에 더함 */
static void lzCam(const double *p, float *o) { double d[3] = {p[0] - C3E[0], p[1] - C3E[1], p[2] - C3E[2]}; o[0] = (float)dot3(d, C3R); o[1] = (float)dot3(d, C3U); o[2] = (float)dot3(d, C3F); }
static void lzOne(int w, int h, float P[4][3], float *O, double pad) {   /* 토막 하나 — 둘레 pad 안의 칸만 */
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9; int all = 0;
    for (int e = 0; e < 2; e++) { double q[2][3]; for (int k = 0; k < 2; k++) for (int j = 0; j < 3; j++) q[k][j] = P[e * 2 + k][j]; if (q[0][2] < -pad && q[1][2] < -pad) continue; double nz = pad * 1.2 + 0.05;
        for (int k = 0; k < 2; k++) if (q[k][2] < nz) { if (q[1 - k][2] <= nz) { all = 1; break; } double t = (nz - q[k][2]) / (q[1 - k][2] - q[k][2]); for (int j = 0; j < 3; j++) q[k][j] += (q[1 - k][j] - q[k][j]) * t; if (P[e * 2 + k][2] > -pad) { all = 1; break; } }   /* 눈 바로 옆을 지나면 화면 전체 */
        if (all) break;
        for (int k = 0; k < 2; k++) { double z = q[k][2] - pad * 0.7, r = pad * C3f / z + 4, x = q[k][0] * C3f / q[k][2] + w / 2.0, y = q[k][1] * C3f / q[k][2] + h / 2.0; x0 = fmin(x0, x - r); x1 = fmax(x1, x + r); y0 = fmin(y0, y - r); y1 = fmax(y1, y + r); } }
    if (all) { x0 = y0 = 0; x1 = w; y1 = h; } x0 = fmax(0, floor(x0)); y0 = fmax(0, floor(y0)); x1 = fmin(w, ceil(x1)); y1 = fmin(h, ceil(y1)); if (x1 <= x0 || y1 <= y0) return;
    for (int k = 0; k < 3; k++) { O[k] = P[0][k]; O[4 + k] = P[1][k]; O[8 + k] = P[2][k]; O[12 + k] = P[3][k]; }
    px_rect((int)x0, (int)y0, (int)(x1 - x0), (int)(y1 - y0)); px_draw(PX_LZB, PXT_DEPTH, PXT_NONE, PXT_NONE, PXT_LB, w, h, 2, PXV, O, 7);
}
static void lzGL(int w, int h) {
    double LZW = 1e9; for (int i = 0; i < nLZS; i++) LZW = fmin(LZW, LZS[i].w);
    static unsigned up; double st = 0.015 * OPX_AIR, glow = 0.011 * OPX_AIR * OPX_AIR / (0.4 + OPX_AIR); px_tex(PXT_LB, w, h, 1);
    static unsigned long long gs; static double ga; unsigned long long g_ = lzGeoSig(); if (up != LZ_VER || gs != g_ || ga != OPX_AIR) { double t0 = perf_now(); up = LZ_VER; gs = g_; ga = OPX_AIR; lzGrid(); LZ_GMS = perf_now() - t0; if (LZGn[0]) px_up(PXT_LG, LZGn[0] * 8, LZGn[1] * ((LZGn[2] + 7) / 8), LZG); }
    pxDst(w, h); int gr = LZGn[0] > 0 && glow > 0; double c = gr ? LZGc : 1;
    pxV(7, (C3E[0] - LZGo[0]) / c, (C3E[1] - LZGo[1]) / c, (C3E[2] - LZGo[2]) / c, 0); pxV(8, C3R[0] / c, C3R[1] / c, C3R[2] / c, 0); pxV(9, C3U[0] / c, C3U[1] / c, C3U[2] / c, 0); pxV(10, C3F[0] / c, C3F[1] / c, C3F[2] / c, 0);
    if (gr) pxV(11, LZGn[0], LZGn[1], LZGn[2], (LZGn[2] + 7) / 8); else pxV(11, 1, 1, 1, 1); pxV(12, gr ? glow : 0, st, 0, 0); 
    int lw = (w + 1) / 2, lh = (h + 1) / 2; pxV(13, lw, lh, 1.0 / lw, 1.0 / lh); px_tex(PXT_LH, lw, lh, 1);
    pxDst(lw, lh); px_draw(PX_LZG, PXT_DEPTH, gr ? PXT_LG : PXT_NONE, PXT_NONE, PXT_LH, lw, lh, 0, PXV, NULL, 0);
    pxDst(w, h); px_draw(PX_LZU, PXT_DEPTH, PXT_LH, PXT_NONE, PXT_LB, w, h, 0, PXV, NULL, 0);
    for (int i = 0; i < nLZS; i++) { const LzSeg *S = &LZS[i]; float P[4][3], O[28]; lzCam(S->a[0], P[0]); lzCam(S->b[0], P[1]); lzCam(S->a[1], P[2]); lzCam(S->b[1], P[3]); memset(O, 0, sizeof O);
        for (int k = 0; k < 3; k++) O[16 + k] = (float)(S->c[k] * OPX_AIRC[k]);
        O[3] = S->w; O[7] = S->end ? S->t1 * 1.2f * S->w / S->w2 : 0; O[11] = S->t0; O[15] = S->t1; O[19] = (float)(OPX_AIR * (S->in ? 0.5 : 1)); O[22] = (float)st; O[24] = S->w2; if (O[19] > 0 || O[7] > 0) lzOne(w, h, P, O, fmaxf(S->w, S->w2) * 4.5); }
    if (gr) for (int i = 0; i < nLZL; i++) { const LzL *Q = &LZL[i]; float P[4][3], O[28]; if (0.35 * Q->hw * Q->hw > 9 * LZGc * LZGc) continue;   /* 3 칸보다 넓은 빛은 격자만으로 맞음 */ double a[3], b[3]; for (int k = 0; k < 3; k++) { a[k] = Q->a[k]; b[k] = Q->a[k] + Q->u[k] * Q->L; } lzCam(a, P[0]); lzCam(b, P[1]); memcpy(P[2], P[0], 12); memcpy(P[3], P[1], 12); memset(O, 0, sizeof O);
        for (int k = 0; k < 3; k++) O[16 + k] = (float)(Q->c[k] * OPX_AIRC[k]); double m = fmax(O[16], fmax(O[17], O[18])) * glow; if (m < 0.0004) continue;   /* 번짐이 화면 밝기 한 단계에도 못 미침 */
        O[3] = O[24] = (float)LZW; O[11] = O[15] = 1; O[20] = (float)(3 * LZGc); O[21] = (float)glow; O[22] = (float)st; O[23] = Q->hw; lzOne(w, h, P, O, 3 * LZGc); }
    px_rect(0, 0, 0, 0); px_draw(PX_LZC, PXT_LB, PXT_NONE, PXT_NONE, PX_SCR, w, h, 2, PXV, NULL, 0);
}
