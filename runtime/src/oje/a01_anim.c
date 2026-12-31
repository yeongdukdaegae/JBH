/* oje/a01_anim.c — glTF 의 뼈 (skins) · 동작 (animations) 읽기와 자세 계산 (oje.c 가 포함하는 조각 · 따로 컴파일하지 않음)
 *   마디 = 파일의 nodes · 팔레트 = 꼭짓점이 따라가는 행렬 (스킨의 관절마다 하나 · 뼈 없이 마디만 움직이는 메쉬는 그
 *     마디 하나)
 *   Model3.v = 기본 자세의 꼭짓점 (움직이지 않는 물체 · 부딪힘은 예전 그대로) · Skel.bv = 묶을 때의 꼭짓점 (팔레트를
 *     곱하기 전)
 *   행렬은 glTF 처럼 열 우선 (double 16) · 자세 = 마디마다 자리 3 · 사원수 4 · 크기 3 */
static void mat4mul(const double *A, const double *B, double *O);

static void trsMat(const double *p, double *L) { /* 자리 · 사원수 · 크기 (10 개) → 행렬 */
    double x = p[3], y = p[4], z = p[5], w = p[6];
    const double *s = p + 7;
    double R[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                      {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                      {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
    for (int c = 0; c < 3; c++) {
        for (int r = 0; r < 3; r++) L[c * 4 + r] = R[r][c] * s[c];
        L[c * 4 + 3] = 0;
    }
    L[12] = p[0];
    L[13] = p[1];
    L[14] = p[2];
    L[15] = 1;
}

static void qNorm(double *q) {
    double l = sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (l > 1e-12)
        for (int k = 0; k < 4; k++) q[k] /= l;
    else {
        q[0] = q[1] = q[2] = 0;
        q[3] = 1;
    }
}

static void qSlerp(const double *a, const double *b, double t, double *o) {
    double d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], s = d < 0 ? -1 : 1, u = 1 - t, v = t;
    d *= s;
    if (d < 0.9995) {
        double th = acos(d), si = sin(th);
        u = sin((1 - t) * th) / si;
        v = sin(t * th) / si;
    }
    for (int k = 0; k < 4; k++) o[k] = a[k] * u + b[k] * v * s;
    qNorm(o);
}

void sk_rest(const Skel *S, double (*p)[10]) {
    for (int i = 0; i < S->nn; i++) memcpy(p[i], S->n[i].r, sizeof p[i]);
}

void sk_lerp(double (*a)[10], const double (*b)[10], int n, double w,
             const unsigned char *mask) { /* a ← a (1 − w) + b w */
    if (w <= 0) return;
    for (int i = 0; i < n; i++) {
        if (mask && !mask[i]) continue;
        double *x = a[i];
        const double *y = b[i];
        for (int k = 0; k < 10; k++)
            if (k < 3 || k > 6) x[k] += (y[k] - x[k]) * w;
        double q[4];
        qSlerp(x + 3, y + 3, w, q);
        memcpy(x + 3, q, sizeof q);
    }
}

/* 동작 c 의 t 초 자세 — 그 동작이 움직이는 마디만 덮어씀 */
void sk_sample(const Skel *S, int c, double t, double (*p)[10]) {
    if (c < 0 || c >= S->nc) return;
    const SkClip *C = &S->c[c];
    for (int i = 0; i < C->nch; i++) {
        const SkChan *h = &C->ch[i];
        int nc = h->path == 1 ? 4 : 3, cub = h->interp == 2, st = nc * (cub ? 3 : 1);
        double *o = p[h->node] + (h->path == 0 ? 0 : h->path == 1 ? 3 : 7), v[4];
        int a = 0, b = h->nk - 1;
        const float *A;
        if (t <= h->t[0]) b = 0;
        else if (t >= h->t[b]) a = b;
        else {
            while (b - a > 1) {
                int m = (a + b) / 2;
                if (h->t[m] <= t) a = m;
                else b = m;
            }
        }
        A = h->v + (size_t)a * st + (cub ? nc : 0);
        if (a == b || b == 0 || h->interp == 0)
            for (int k = 0; k < nc; k++) v[k] = A[k];
        else {
            const float *B = h->v + (size_t)b * st + (cub ? nc : 0);
            double d = h->t[b] - h->t[a], u = d > 0 ? (t - h->t[a]) / d : 0;
            if (cub) {
                double u2 = u * u, u3 = u2 * u;
                const float *mo = A + nc, *mi = B - nc;
                for (int k = 0; k < nc; k++)
                    v[k] = (2 * u3 - 3 * u2 + 1) * A[k] + d * (u3 - 2 * u2 + u) * mo[k] + (-2 * u3 + 3 * u2) * B[k] +
                           d * (u3 - u2) * mi[k];
            } else if (nc == 4) {
                double qa[4] = {A[0], A[1], A[2], A[3]}, qb[4] = {B[0], B[1], B[2], B[3]};
                qSlerp(qa, qb, u, v);
            } else
                for (int k = 0; k < 3; k++) v[k] = A[k] + (B[k] - A[k]) * u;
        }
        if (nc == 4) qNorm(v);
        memcpy(o, v, sizeof(double) * nc);
    }
}

static void sk_glob1(const Skel *S, const double (*p)[10], double (*G)[16], int i) {
    double L[16];
    if (S->n[i].hasM) memcpy(L, S->n[i].L, sizeof L);
    else trsMat(p[i], L);
    if (S->n[i].par >= 0) mat4mul(G[S->n[i].par], L, G[i]);
    else memcpy(G[i], L, sizeof L);
}

/* ord = 부모가 먼저 */
void sk_global(const Skel *S, const double (*p)[10], double (*G)[16]) {
    for (int k = 0; k < S->nn; k++) sk_glob1(S, p, G, S->ord[k]);
}

void sk_pal(const Skel *S, const double (*G)[16], float (*pal)[12]) { /* 팔레트 = 마디 · 묶음 행렬 (행 3 개 × 4) */
    for (int k = 0; k < S->np; k++) {
        double M[16];
        mat4mul(G[S->pn[k]], S->ib[k], M);
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 4; c++) pal[k][r * 4 + c] = (float)M[c * 4 + r];
    }
}

double sk_rad(const Skel *S, const float (*pal)[12]) { /* 이 자세의 둘레 구 (모델 가운데 기준) */
    double R = 1e-9;
    for (int k = 0; k < S->np; k++) {
        const float *m = pal[k];
        const double *c = S->pc[k];
        if (c[3] < 0) continue;
        double d = 0, sc = 0;
        for (int r = 0; r < 3; r++) {
            double x = m[r * 4] * c[0] + m[r * 4 + 1] * c[1] + m[r * 4 + 2] * c[2] + m[r * 4 + 3];
            d += x * x;
            double s = 0;
            for (int q = 0; q < 3; q++) s += (double)m[q * 4 + r] * m[q * 4 + r];
            sc = fmax(sc, s);
        }
        R = fmax(R, sqrt(d) + c[3] * sqrt(sc));
    }
    return R;
}

static void skBlend(const SkVtx *v, const float (*pal)[12], double *m) {
    for (int q = 0; q < 12; q++) m[q] = 0;
    for (int k = 0; k < 4; k++)
        if (v->w[k]) {
            double w = v->w[k] / 255.0;
            const float *p = pal[v->j[k]];
            for (int q = 0; q < 12; q++) m[q] += w * p[q];
        }
}

/* CPU 로 꼭짓점 · 모서리 법선을 옮김 (기본 그리기 · GPU 에 올려 두지 못하는 물체 · 누르기) — cm->v 와 cm->p[].nrm ·
 * fnrm 은 cm 의 것 */
void sk_skin(const Skel *S, const float (*pal)[12], Model3 *cm) {
    const Model3 *B = S->bind;
    static double(*M)[12];
    static int cap;
    if (cap < B->nv) {
        cap = B->nv + 256;
        M = jb_realloc(M, sizeof *M * cap);
    }
    for (int i = 0; i < B->nv; i++) {
        skBlend(&S->sv[i], pal, M[i]);
        const double *m = M[i], *b = B->v[i];
        for (int r = 0; r < 3; r++)
            cm->v[i][r] = m[r * 4] * b[0] + m[r * 4 + 1] * b[1] + m[r * 4 + 2] * b[2] + m[r * 4 + 3];
    }
    for (int p = 0; p < B->np; p++)
        for (int w = 0; w < 2; w++) {
            float(*s)[9] = w ? B->p[p].fnrm : B->p[p].nrm, (*d)[9] = w ? cm->p[p].fnrm : cm->p[p].nrm;
            if (!s || !d || (w && d == cm->p[p].nrm)) continue;
            for (int t = 0; t < B->p[p].ntri; t++)
                for (int z = 0; z < 3; z++) {
                    const double *m = M[B->p[p].t[t][z]];
                    const float *n = s[t] + z * 3;
                    for (int r = 0; r < 3; r++)
                        d[t][z * 3 + r] = (float)(m[r * 4] * n[0] + m[r * 4 + 1] * n[1] + m[r * 4 + 2] * n[2]);
                }
        }
}

/* 묶을 때의 모양으로 된 모델 (GPU 에 한 번 올림) — 삼각형 · uv · 재질은 원본과 함께 쓰고 꼭짓점 · 법선만 따로 */
Model3 *sk_bind(Model3 *md) {
    Skel *S = md->sk;
    if (!S) return NULL;
    if (S->bind) return S->bind;
    Model3 *B = jb_calloc(sizeof *B);
    B->name = md->name;
    B->nv = md->nv;
    B->v = S->bv;
    B->np = md->np;
    B->p = jb_alloc(sizeof(Part3) * (md->np ? md->np : 1));
    memcpy(B->p, md->p, sizeof(Part3) * md->np);
    double(*P)[10] = jb_alloc(sizeof *P * S->nn), (*G)[16] = jb_alloc(sizeof *G * S->nn);
    float(*pal)[12] = jb_alloc(sizeof *pal * S->np);
    sk_rest(S, P);
    sk_global(S, (const double(*)[10])P, G);
    sk_pal(S, (const double(*)[16])G, pal);
    for (int p = 0; p < md->np; p++)
        for (int w = 0; w < 2; w++) {
            float(*s)[9] = w ? md->p[p].fnrm : md->p[p].nrm, (*d)[9];
            if (!s) continue;
            if (w && s == md->p[p].nrm) {
                B->p[p].fnrm = B->p[p].nrm;
                continue;
            }
            d = jb_alloc(sizeof *d * (md->p[p].ntri ? md->p[p].ntri : 1));
            /* 기본 자세 법선 → 전치 (되돌림) */
            for (int t = 0; t < md->p[p].ntri; t++)
                for (int z = 0; z < 3; z++) {
                    double m[12];
                    skBlend(&S->sv[md->p[p].t[t][z]], (const float(*)[12])pal, m);
                    const float *n = s[t] + z * 3;
                    for (int r = 0; r < 3; r++)
                        d[t][z * 3 + r] = (float)(m[r] * n[0] + m[4 + r] * n[1] + m[8 + r] * n[2]);
                }
            if (w) B->p[p].fnrm = d;
            else B->p[p].nrm = d;
        }
    free(P);
    free(G);
    free(pal);
    return S->bind = B;
}

/* ---- 읽기 ---- */
static void skFree(Skel *S) {
    if (!S) return;
    for (int c = 0; c < S->nc; c++) {
        for (int k = 0; k < S->c[c].nch; k++) {
            free(S->c[c].ch[k].t);
            free(S->c[c].ch[k].v);
        }
        free(S->c[c].ch);
    }
    free(S->c);
    free(S->n);
    free(S->ord);
    free(S->pn);
    free(S->ib);
    free(S->pc);
    free(S->bv);
    free(S->sv);
    free(S->rg);
    free(S->nodePal);
    free(S->skinPal);
    free(S);
}

static int skPalAdd(Skel *S, int node, const double *ib) {
    S->pn = jb_realloc(S->pn, sizeof(int) * (S->np + 1));
    S->ib = jb_realloc(S->ib, sizeof *S->ib * (S->np + 1));
    S->pn[S->np] = node;
    memcpy(S->ib[S->np], ib, sizeof *S->ib);
    return S->np++;
}

static Skel *skNew(GL *g) {
    JN *nodes = jg(g->root, "nodes"), *sks = jg(g->root, "skins"), *an = jg(g->root, "animations");
    int nn = jlen(nodes);
    if (!nn || nn > 65535 || (!jlen(sks) && !jlen(an))) return NULL;
    Skel *S = jb_calloc(sizeof *S);
    S->nn = nn;
    S->n = jb_calloc(sizeof(SkNode) * nn);
    S->ord = jb_alloc(sizeof(int) * nn);
    S->rg = jb_calloc(sizeof *S->rg * nn);
    for (int i = 0; i < nn; i++) S->n[i].par = -1;
    for (int i = 0; i < nn; i++) {
        JN *n = nodes->a[i], *ch = jg(n, "children"), *mj = jg(n, "matrix");
        SkNode *N = &S->n[i];
        const char *nm = jstr(jg(n, "name"));
        char tmp[24];
        if (!*nm) {
            snprintf(tmp, sizeof tmp, "node%d", i + 1);
            nm = tmp;
        }
        N->name = jb_in(nm);
        for (int k = 0; k < jlen(ch); k++) {
            long c = jint(ch->a[k], -1);
            if (c >= 0 && c < nn && c != i && S->n[c].par < 0) S->n[c].par = i;
        }
        JN *tj = jg(n, "translation"), *rj = jg(n, "rotation"), *sj = jg(n, "scale");
        for (int k = 0; k < 3; k++) {
            N->r[k] = jnum(ji(tj, k), 0);
            N->r[7 + k] = jnum(ji(sj, k), 1);
        }
        for (int k = 0; k < 4; k++) N->r[3 + k] = jnum(ji(rj, k), k == 3);
        qNorm(N->r + 3);
        if (jlen(mj) == 16) {
            N->hasM = 1;
            for (int k = 0; k < 16; k++) N->L[k] = jnum(mj->a[k], k % 5 == 0);
        }
    }
    { /* 부모가 먼저 오는 차례 · 고리는 끊음 */
        unsigned char *st = jb_calloc(nn);
        int *stk = jb_alloc(sizeof(int) * (nn + 1)), no = 0;
        for (int i = 0; i < nn; i++) {
            int k = 0, j = i;
            while (j >= 0 && !st[j]) {
                st[j] = 1;
                stk[k++] = j;
                int q = S->n[j].par;
                if (q >= 0 && st[q] == 1) {
                    S->n[j].par = -1;
                    q = -1;
                }
                j = q;
            }
            while (k > 0) {
                j = stk[--k];
                st[j] = 2;
                S->ord[no++] = j;
            }
        }
        free(st);
        free(stk);
    }
    double(*P)[10] = jb_alloc(sizeof *P * nn);
    sk_rest(S, P);
    sk_global(S, (const double(*)[10])P, S->rg);
    free(P);
    S->nodePal = jb_alloc(sizeof(int) * nn);
    for (int i = 0; i < nn; i++) S->nodePal[i] = -1;
    int ns = jlen(sks);
    S->skinPal = jb_alloc(sizeof(int) * (ns + 1));
    for (int i = 0; i < ns; i++) S->skinPal[i] = -1;
    for (int c = 0; c < jlen(an) && !g->bad; c++) {
        JN *a = an->a[c], *chs = jg(a, "channels"), *sas = jg(a, "samplers");
        S->c = jb_realloc(S->c, sizeof(SkClip) * (S->nc + 1));
        SkClip *C = &S->c[S->nc++];
        memset(C, 0, sizeof *C);
        const char *nm = jstr(jg(a, "name"));
        char tmp[24];
        if (!*nm) {
            snprintf(tmp, sizeof tmp, "anim%d", c + 1);
            nm = tmp;
        }
        C->name = jb_in(nm);
        C->ch = jb_calloc(sizeof(SkChan) * (jlen(chs) + 1));
        for (int k = 0; k < jlen(chs) && !g->bad; k++) {
            JN *tg = jg(chs->a[k], "target"), *sm = ji(sas, jint(jg(chs->a[k], "sampler"), -1));
            long nd = jint(jg(tg, "node"), -1);
            const char *pt = jstr(jg(tg, "path")), *ip = jstr(jg(sm, "interpolation"));
            /* 모프 (weights) 는 건너뜀 */
            int path = !strcmp(pt, "translation") ? 0 : !strcmp(pt, "rotation") ? 1 : !strcmp(pt, "scale") ? 2 : -1;
            if (path < 0 || nd < 0 || nd >= nn || !sm || S->n[nd].hasM) continue;
            int nc = path == 1 ? 4 : 3,
                in = !strcmp(ip, "STEP")          ? 0
                     : !strcmp(ip, "CUBICSPLINE") ? 2
                                                  : 1,
                st = nc * (in == 2 ? 3 : 1);
            long nt, nv;
            double *T = gAcc(g, jint(jg(sm, "input"), -1), 1, &nt),
                   *V = T ? gAcc(g, jint(jg(sm, "output"), -1), nc, &nv) : NULL;
            if (!V) {
                free(T);
                break;
            }
            if (nt < 1 || nv < nt * (in == 2 ? 3 : 1)) {
                free(T);
                free(V);
                gErr(g, "동작 '%s' 의 키 수가 맞지 않습니다", C->name);
                break;
            }
            SkChan *h = &C->ch[C->nch++];
            h->node = (int)nd;
            h->path = (char)path;
            h->interp = (char)in;
            h->nk = (int)nt;
            h->t = jb_alloc(sizeof(float) * nt);
            h->v = jb_alloc(sizeof(float) * nt * st);
            for (long i = 0; i < nt; i++) {
                h->t[i] = isfinite(T[i]) ? (float)T[i] : 0;
                if (i && h->t[i] < h->t[i - 1]) h->t[i] = h->t[i - 1];
            }
            for (long i = 0; i < nt * st; i++) h->v[i] = isfinite(V[i]) ? (float)V[i] : 0;
            if (h->t[nt - 1] > C->dur) C->dur = h->t[nt - 1];
            free(T);
            free(V);
        }
    }
    return S;
}

/* 메쉬 조각의 꼭짓점을 등록 — 스킨이면 P · NR 을 기본 자세로 옮겨 놓음 (그 뒤 조각은 변환 없이 붙음) */
static int skPrim(GL *g, JN *at, double *P, double *NR, long nv, int base, int node, int skin, double det) {
    Skel *S = g->sk;
    if (S->capv < base + nv) {
        S->capv = (int)(base + nv) * 2;
        S->bv = jb_realloc(S->bv, sizeof *S->bv * S->capv);
        S->sv = jb_realloc(S->sv, sizeof(SkVtx) * S->capv);
    }
    if (skin < 0) { /* 뼈 없는 메쉬 = 마디 하나 · 거울 변환이면 묶을 때 모양을 뒤집어 팔레트가 거울이 아니게 */
        double F[16] = {det < 0 ? -1 : 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        int k = S->nodePal[node];
        if (k < 0) k = S->nodePal[node] = skPalAdd(S, node, F);
        if (k > 65535) return gErr(g, "뼈가 너무 많습니다");
        for (long i = 0; i < nv; i++) {
            double *b = S->bv[base + i];
            b[0] = P[i * 3] * F[0];
            b[1] = P[i * 3 + 1];
            b[2] = P[i * 3 + 2];
            SkVtx *v = &S->sv[base + i];
            memset(v, 0, sizeof *v);
            v->j[0] = (unsigned short)k;
            v->w[0] = 255;
        }
        return 1;
    }
    JN *sj = ji(jg(g->root, "skins"), skin), *js = jg(sj, "joints");
    int nj = jlen(js);
    if (!nj) return gErr(g, "스킨 %d 에 관절이 없습니다", skin);
    if (S->skinPal[skin] < 0) {
        long ni = 0;
        double *IB = jg(sj, "inverseBindMatrices") ? gAcc(g, jint(jg(sj, "inverseBindMatrices"), -1), 16, &ni) : NULL;
        if (g->bad) return 0;
        for (long i = 0; IB && i < ni * 16; i++)
            if (!isfinite(IB[i])) {
                free(IB);
                return gErr(g, "스킨 %d 의 뼈 행렬이 수가 아닙니다 (NaN · 무한)", skin);
            }
        static const double ID[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        for (int k = 0; k < nj; k++) {
            long nd = jint(js->a[k], -1);
            if (nd < 0 || nd >= S->nn) {
                free(IB);
                return gErr(g, "스킨 %d 의 관절 번호가 올바르지 않습니다", skin);
            }
            int q = skPalAdd(S, (int)nd, IB && k < ni ? IB + k * 16 : ID);
            if (!k) S->skinPal[skin] = q;
        }
        free(IB);
        if (S->np > 65535) return gErr(g, "뼈가 너무 많습니다");
    }
    long a, b;
    double *J = gAcc(g, jint(jg(at, "JOINTS_0"), -1), 4, &a),
           *W = J ? gAcc(g, jint(jg(at, "WEIGHTS_0"), -1), 4, &b) : NULL;
    if (!W) {
        free(J);
        return 0;
    }
    if (a < nv || b < nv) {
        free(J);
        free(W);
        return gErr(g, "스킨 가중치의 수가 꼭짓점보다 적습니다");
    }
    int pb = S->skinPal[skin];
    double(*M)[16] = jb_alloc(sizeof *M * nj);
    for (int k = 0; k < nj; k++) mat4mul(S->rg[S->pn[pb + k]], S->ib[pb + k], M[k]);
    for (long i = 0; i < nv; i++) {
        SkVtx *v = &S->sv[base + i];
        double *w = W + i * 4, s = 0;
        memset(v, 0, sizeof *v);
        memcpy(S->bv[base + i], P + i * 3, 24);
        for (int k = 0; k < 4; k++) {
            double q = J[i * 4 + k];
            if (!(w[k] > 0) || !isfinite(w[k])) w[k] = 0;
            if (w[k] > 0 && !(q >= 0 && q < nj)) {
                free(J);
                free(W);
                free(M);
                return gErr(g, "꼭짓점 %ld 의 관절 번호 %.0f 이(가) 범위 밖입니다 (관절 %d 개)", i, q, nj);
            }
            s += w[k];
        }
        /* 합이 늘 255 */
        if (s <= 0) {
            w[0] = s = 1;
            J[i * 4] = 0;
        }
        int left = 255, big = 0;
        for (int k = 0; k < 4; k++) {
            int q = (int)(w[k] / s * 255 + 0.5);
            v->j[k] = (unsigned short)(w[k] > 0 ? pb + (int)J[i * 4 + k] : pb);
            v->w[k] = (unsigned char)q;
            left -= q;
            if (w[k] > w[big]) big = k;
        }
        v->w[big] = (unsigned char)(v->w[big] + left);
        double m[16] = {0};
        for (int k = 0; k < 4; k++)
            if (v->w[k])
                for (int q = 0; q < 16; q++) m[q] += v->w[k] / 255.0 * M[v->j[k] - pb][q];
        double *p = P + i * 3, x = p[0], y = p[1], z = p[2];
        for (int r = 0; r < 3; r++) p[r] = m[r] * x + m[4 + r] * y + m[8 + r] * z + m[12 + r];
        if (NR) {
            double *n = NR + i * 3;
            x = n[0];
            y = n[1];
            z = n[2];
            for (int r = 0; r < 3; r++) n[r] = m[r] * x + m[4 + r] * y + m[8 + r] * z;
        }
    }
    free(J);
    free(W);
    free(M);
    return 1;
}

/* 다 읽은 뒤: 팔레트마다 따라가는 꼭짓점의 둘레 구 · 파일 법선을 부드러운 음영으로 */
static void skDone(GL *g, Model3 *m) {
    Skel *S = g->sk;
    if (!S) return;
    if (g->bad || !S->np || (!S->nc && !jlen(jg(g->root, "skins")))) {
        skFree(S);
        g->sk = NULL;
        return;
    }
    double(*lo)[3] = jb_alloc(sizeof *lo * S->np), (*hi)[3] = jb_alloc(sizeof *hi * S->np);
    S->pc = jb_calloc(sizeof *S->pc * S->np);
    for (int k = 0; k < S->np; k++)
        for (int q = 0; q < 3; q++) {
            lo[k][q] = 1e300;
            hi[k][q] = -1e300;
        }
    for (int i = 0; i < m->nv; i++)
        for (int k = 0; k < 4; k++)
            if (S->sv[i].w[k]) {
                int j = S->sv[i].j[k];
                for (int q = 0; q < 3; q++) {
                    lo[j][q] = fmin(lo[j][q], S->bv[i][q]);
                    hi[j][q] = fmax(hi[j][q], S->bv[i][q]);
                }
            }
    for (int k = 0; k < S->np; k++) {
        if (lo[k][0] > hi[k][0]) {
            S->pc[k][3] = -1;
            continue;
        }
        double r = 0;
        for (int q = 0; q < 3; q++) {
            S->pc[k][q] = (lo[k][q] + hi[k][q]) / 2;
            double h = (hi[k][q] - lo[k][q]) / 2;
            r += h * h;
        }
        S->pc[k][3] = sqrt(r);
    }
    free(lo);
    free(hi);
    for (int p = 0; p < m->np; p++)
        if (m->p[p].fnrm && !m->p[p].nrm) m->p[p].nrm = m->p[p].fnrm;
    m->sk = S;
    g->sk = NULL;
}
