/* gfx/g02_physics2d.c — 콜라이더 · 트리거 · 2D 물리 · 틱
 * gfx.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- 콜라이더 · 트리거 · 물리 ---------- */
typedef struct { double x, y, hx, hy, c, s; } OBB;
static OBB obb(Obj *o, const double *off, const double *size) {
    double r = o->angle * D2R, c = cos(r), s = sin(r); OBB b;
    b.x = o->pos[0] + off[0] * c - off[1] * s; b.y = o->pos[1] + off[0] * s + off[1] * c; b.hx = fabs(size[0]) / 2; b.hy = fabs(size[1]) / 2; b.c = c; b.s = s; return b;
}
static int satHit(OBB *A, OBB *B, int touch, double *out) {
    double dx = A->x - B->x, dy = A->y - B->y, best = INFINITY, nx = 0, ny = 0; int bq = 0;
    double ax[4][2] = {{A->c, A->s}, {-A->s, A->c}, {B->c, B->s}, {-B->s, B->c}};
    for (int q = 0; q < 4; q++) {
        double lx = ax[q][0], ly = ax[q][1];
        double ra = A->hx * fabs(A->c * lx + A->s * ly) + A->hy * fabs(-A->s * lx + A->c * ly);
        double rb = B->hx * fabs(B->c * lx + B->s * ly) + B->hy * fabs(-B->s * lx + B->c * ly);
        double d = dx * lx + dy * ly, ov = ra + rb - fabs(d);
        if (touch ? ov < 0 : ov <= 0) return 0;
        if (q < 2 ? ov < best : ov < best * 0.95 - 0.01) { best = ov; bq = q; double sg = d < 0 ? -1 : 1; nx = lx * sg; ny = ly * sg; }   /* 거의 같으면 A 의 축 (기준 면이 단계마다 바뀌지 않게) */
    }
    out[0] = nx; out[1] = ny; out[2] = best; out[3] = bq; return 1;
}
static int pushable(Obj *o) { return !o->anchored && !animOf(o->id) && !(o->kind == OK_NONE && o->vel[0] == 0 && o->vel[1] == 0 && !o->colGrav); }
/* 질량 = 밀도 × 넓이 ÷ 10000 (100 × 100 · 밀도 1 = 1) · setMass 가 이김 · 움직이지 않는 것 = 질량 무한 (0 을 돌려줌) */
static double colInvM(Obj *o, int d) {
    if (!d) return 0;
    double m = o->cMassSet ? o->cMass : (o->cDens > 0 ? o->cDens : 1) * fabs(o->colSize[0] * o->colSize[1]) / 10000;
    return m > 1e-12 ? 1 / m : 1e12;
}
/* 관성 모멘트 = 고른 사각형 m(w² + h²)/12 + 무게 중심이 가운데에서 벗어난 만큼 m|c|² (평행축) · 회전 물리가 꺼져 있으면 0 (안 돎) */
static double colInvI(Obj *o, double im) {
    if (!o->cRot || im <= 0 || im >= 1e12) return 0;
    double m = 1 / im, w = o->colSize[0], h = o->colSize[1], I = m * (w * w + h * h) / 12 + m * (o->cCom[0] * o->cCom[0] + o->cCom[1] * o->cCom[1]);
    return I > 1e-12 ? 1 / I : 0;
}
static void colCom(Obj *o, double *p) {
    double r = o->angle * D2R, c = cos(r), s = sin(r), lx = o->colOff[0] + o->cCom[0], ly = o->colOff[1] + o->cCom[1];
    p[0] = o->pos[0] + lx * c - ly * s; p[1] = o->pos[1] + lx * s + ly * c;
}
static int clipSeg(double v[2][2], double tx, double ty, double off) {   /* t·p <= off 인 부분만 */
    double d0 = tx * v[0][0] + ty * v[0][1] - off, d1 = tx * v[1][0] + ty * v[1][1] - off;
    if (d0 > 0 && d1 > 0) return 0;
    if (d0 > 0 || d1 > 0) { double k = d0 / (d0 - d1), p[2] = {v[0][0] + (v[1][0] - v[0][0]) * k, v[0][1] + (v[1][1] - v[0][1]) * k}; if (d0 > 0) { v[0][0] = p[0]; v[0][1] = p[1]; } else { v[1][0] = p[0]; v[1][1] = p[1]; } }
    return 1;
}
/* 상자 · 상자 접점 (Box2D-lite 방식): 겹침이 가장 작은 축의 상자 = 기준 면 · 상대 상자에서 그 면을 마주 보는 모서리를 면의 폭으로 자르고, 면 안쪽에 들어온 끝점이 접점 (최대 2) */
static int obbContacts(OBB *A, OBB *B, double nx, double ny, int q, double pts[2][2], double dep[2]) {
    OBB *R = q < 2 ? A : B, *I = q < 2 ? B : A; double fx = q < 2 ? -nx : nx, fy = q < 2 ? -ny : ny;
    double ux = R->c, uy = R->s, vx = -R->s, vy = R->c, hf, ht, tx, ty;
    if (fabs(fx * ux + fy * uy) > fabs(fx * vx + fy * vy)) { hf = R->hx; ht = R->hy; tx = vx; ty = vy; } else { hf = R->hy; ht = R->hx; tx = ux; ty = uy; }
    double front = fx * R->x + fy * R->y + hf, tc = tx * R->x + ty * R->y;
    double iux = I->c, iuy = I->s, ivx = -I->s, ivy = I->c, a1 = fx * iux + fy * iuy, a2 = fx * ivx + fy * ivy, e[2][2];
    if (fabs(a1) > fabs(a2)) { double sg = a1 > 0 ? -1 : 1, cx = I->x + sg * iux * I->hx, cy = I->y + sg * iuy * I->hx; e[0][0] = cx + ivx * I->hy; e[0][1] = cy + ivy * I->hy; e[1][0] = cx - ivx * I->hy; e[1][1] = cy - ivy * I->hy; }
    else { double sg = a2 > 0 ? -1 : 1, cx = I->x + sg * ivx * I->hy, cy = I->y + sg * ivy * I->hy; e[0][0] = cx + iux * I->hx; e[0][1] = cy + iuy * I->hx; e[1][0] = cx - iux * I->hx; e[1][1] = cy - iuy * I->hx; }
    if (!clipSeg(e, tx, ty, tc + ht) || !clipSeg(e, -tx, -ty, -(tc - ht))) return 0;
    int n = 0; for (int k = 0; k < 2; k++) { double sp = fx * e[k][0] + fy * e[k][1] - front; if (sp < 0) { pts[n][0] = e[k][0]; pts[n][1] = e[k][1]; dep[n] = -sp; n++; } }
    return n;
}
/* 한 쌍의 접점: n = b 에서 a 쪽 · 겹침은 질량의 역수 비율로 밀어냄 (회전하는 쌍은 여유 0.5 를 남김) · 속도는 접점마다 충격량 (누적 충격량 ≥ 0 · 쿨롱 마찰 |jt| ≤ μ·jn)
 *   회전하는 쌍은 한 단계의 모든 접점을 모아 번갈아 여러 번 풂 (쌓인 상자가 서 있게) · 회전 없는 쌍은 바로 풂 (예전과 같은 결과) */
typedef struct { Obj *a, *b; int np; double n[2], ia, ib, s, Ia, Ib, mu, r[2][4], kn[2], kt[2], bias[2], jn[2], jt[2], za[2], zb[2], zwa, zwb; } CCt;
static void colSolve(CCt *C) {
    double *va = C->ia ? C->a->vel : C->za, *vb = C->ib ? C->b->vel : C->zb, *pwa = C->Ia ? &C->a->angVel : &C->zwa, *pwb = C->Ib ? &C->b->angVel : &C->zwb;
    double wA = *pwa, wB = *pwb, nx = C->n[0], ny = C->n[1], tx = -ny, ty = nx;
    for (int k = 0; k < C->np; k++) {
        double *r = C->r[k], vx = va[0] - wA * r[1] - (vb[0] - wB * r[3]), vy = va[1] + wA * r[0] - (vb[1] + wB * r[2]);
        double vn = vx * nx + vy * ny, nj = fmax(C->jn[k] + (C->bias[k] - vn) / C->kn[k], 0), dj = nj - C->jn[k]; C->jn[k] = nj;
        double Jx = dj * nx, Jy = dj * ny;
        if (C->mu > 0) { double vt = vx * tx + vy * ty, lim = C->mu * C->jn[k], nt = fmax(-lim, fmin(lim, C->jt[k] - vt / C->kt[k])), dt = nt - C->jt[k]; C->jt[k] = nt; Jx += dt * tx; Jy += dt * ty; }
        va[0] += Jx * C->ia; va[1] += Jy * C->ia; vb[0] -= Jx * C->ib; vb[1] -= Jy * C->ib;
        wA += C->Ia * (r[0] * Jy - r[1] * Jx); wB -= C->Ib * (r[2] * Jy - r[3] * Jx);
    }
    *pwa = wA; *pwb = wB;
}
static int colPrep(CCt *C, Obj *a, Obj *b, int da, int db, double nx, double ny, double pen, OBB *oa, OBB *ob, int q, double h) {
    double ia = colInvM(a, da), ib = colInvM(b, db), s = ia + ib; if (s <= 0) return 0;
    double Ia = colInvI(a, ia), Ib = colInvI(b, ib), pts[2][2], dep[2] = {pen, pen}; int np = 0, rot = Ia || Ib;
    if (oa) np = obbContacts(oa, ob, nx, ny, q, pts, dep);
    double ca[2], cb[2]; colCom(a, ca); colCom(b, cb);
    if (!np) { np = 1; pts[0][0] = (ca[0] + cb[0]) / 2; pts[0][1] = (ca[1] + cb[1]) / 2; dep[0] = pen; }
    /* 회전하는 쌍: 위치를 직접 옮기지 않고 접점마다 겹친 만큼 밀어내는 속도 (Baumgarte · 여유 0.5) — 기울어 박힌 모서리가 스스로 펴짐 */
    double cpen = rot ? 0 : pen, wa = ia / s, wb = ib / s;
    if (wa) movePos(a, a->pos[0] + nx * cpen * wa, a->pos[1] + ny * cpen * wa);
    if (wb) movePos(b, b->pos[0] - nx * cpen * wb, b->pos[1] - ny * cpen * wb);
    if (wa) animBlock(a); if (wb) animBlock(b);
    if (wa || wb) for (int k = 0; k < np; k++) { pts[k][0] += nx * cpen * (wa - wb) / 2; pts[k][1] += ny * cpen * (wa - wb) / 2; }
    colCom(a, ca); colCom(b, cb);
    C->a = a; C->b = b; C->np = np; C->n[0] = nx; C->n[1] = ny; C->ia = ia; C->ib = ib; C->s = s; C->Ia = Ia; C->Ib = Ib;
    C->za[0] = C->za[1] = C->zb[0] = C->zb[1] = C->zwa = C->zwb = 0;
    double fa = a->cFricSet ? a->cFric : 0, fb = b->cFricSet ? b->cFric : 0, e = fmax(a->colE, b->colE), tx = -ny, ty = nx;
    C->mu = sqrt(fa * fb);
    double *va = ia ? a->vel : C->za, *vb = ib ? b->vel : C->zb, wA = Ia ? a->angVel : 0, wB = Ib ? b->angVel : 0;
    for (int k = 0; k < np; k++) {
        double *r = C->r[k]; r[0] = pts[k][0] - ca[0]; r[1] = pts[k][1] - ca[1]; r[2] = pts[k][0] - cb[0]; r[3] = pts[k][1] - cb[1];
        double ran = r[0] * ny - r[1] * nx, rbn = r[2] * ny - r[3] * nx, rat = r[0] * ty - r[1] * tx, rbt = r[2] * ty - r[3] * tx;
        C->kn[k] = s + Ia * ran * ran + Ib * rbn * rbn; C->kt[k] = s + Ia * rat * rat + Ib * rbt * rbt;
        double vx = va[0] - wA * r[1] - (vb[0] - wB * r[3]), vy = va[1] + wA * r[0] - (vb[1] + wB * r[2]), vn = vx * nx + vy * ny;
        double nv = vn < 0 ? -vn * e : 0; if ((!ia || !ib || rot) && nv < 40) nv = 0;   /* 느리게 닿으면 (놓여 있음) 튀지 않음 — 예전 그대로 */
        if (rot && h > 0) nv = fmax(nv, 0.2 / h * fmax(0, dep[k] - 0.5));
        C->bias[k] = nv; C->jn[k] = C->jt[k] = 0;
    }
    if (a->soft || b->soft) {   /* wakppuBall: 다가오던 빠르기만큼 찌그러짐 (놓여 있는 느린 닿음은 빼고) */
        double vn = (va[0] - vb[0]) * nx + (va[1] - vb[1]) * ny;
        if (vn < -40) { double p[3] = {0, 0, 0}, na[3] = {nx, ny, 0}, nb[3] = {-nx, -ny, 0}; for (int k = 0; k < np; k++) { p[0] += pts[k][0] / np; p[1] += pts[k][1] / np; } softHit(a, na, -vn, p); softHit(b, nb, -vn, p); }
    }
    return 1;
}
static CCt *CCS; static int nCCS, capCCS;
static double colH;
static void colResolve(Obj *a, Obj *b, int da, int db, double nx, double ny, double pen, OBB *oa, OBB *ob, int q) {
    CCt one, *C = &one; int rot = (da && a->cRot) || (db && b->cRot);
    if (rot) { if (nCCS == capCCS) { capCCS = capCCS ? capCCS * 2 : 32; CCS = jb_realloc(CCS, sizeof(CCt) * capCCS); } C = &CCS[nCCS]; }
    if (!colPrep(C, a, b, da, db, nx, ny, pen, oa, ob, q, colH)) return;
    if (rot) nCCS++; else colSolve(C);   /* 회전 없음: 한 번 (예전 결과 그대로) */
}
typedef struct { double lo[3], hi[3]; int key, *mem, nm; } MGrp;
static int mgAx, mgDim;
static int mgCmp(const void *x, const void *y) {
    const MGrp *a = x, *b = y; if (a->key != b->key) return a->key < b->key ? -1 : 1;
    for (int q = 0; q < mgDim; q++) { if (q == mgAx) continue; if (fabs(a->lo[q] - b->lo[q]) > 1e-6) return a->lo[q] < b->lo[q] ? -1 : 1; if (fabs(a->hi[q] - b->hi[q]) > 1e-6) return a->hi[q] < b->hi[q] ? -1 : 1; }
    return a->lo[mgAx] < b->lo[mgAx] ? -1 : a->lo[mgAx] > b->lo[mgAx];
}
static int mgMerge(MGrp *G, int n, int dim) {   /* 축마다 한 번씩: 다른 축 범위가 같고 이 축에서 맞닿으면 합침 → 남은 묶음 수 */
    static const int ORD3[3] = {0, 2, 1}, ORD2[2] = {0, 1}; mgDim = dim;
    for (int r = 0; r < dim; r++) {
        mgAx = dim == 3 ? ORD3[r] : ORD2[r]; qsort(G, n, sizeof(MGrp), mgCmp); int m = 0;
        for (int i = 0; i < n; i++) {
            MGrp *c = m ? &G[m - 1] : NULL; int same = c && c->key == G[i].key;
            for (int q = 0; same && q < dim; q++) if (q != mgAx && (fabs(c->lo[q] - G[i].lo[q]) > 1e-6 || fabs(c->hi[q] - G[i].hi[q]) > 1e-6)) same = 0;
            if (same && G[i].lo[mgAx] <= c->hi[mgAx] + 1e-6) {
                c->hi[mgAx] = fmax(c->hi[mgAx], G[i].hi[mgAx]); c->mem = jb_realloc(c->mem, sizeof(int) * (c->nm + G[i].nm)); memcpy(c->mem + c->nm, G[i].mem, sizeof(int) * G[i].nm); c->nm += G[i].nm; free(G[i].mem);
            } else G[m++] = G[i];
        }
        n = m;
    }
    return n;
}
static int mgKey(double e, double f, int fs) {   /* 머티리얼이 같은지 (반발 · 마찰) */
    static double K[64][3]; static int nK;
    for (int i = 0; i < nK; i++) if (K[i][0] == e && K[i][1] == f && K[i][2] == fs) return i;
    if (nK < 64) { K[nK][0] = e; K[nK][1] = f; K[nK][2] = fs; return nK++; } return -1;
}
/* 2D (colliders): 같은 방식 — 서 있는 (밀리지 않는) 돌지 않은 사각 콜라이더 중 머티리얼이 같고 맞닿은 것을 큰 사각형 하나로 */
static Obj **CMO; static Obj *CMS; static int nCMS; static MGrp *CMG; static Obj **CMB; static int nCMB; static unsigned long long CMSig = 1;
static int colStatic(Obj *o) { return !(pushable(o) || (!o->anchored && animOf(o->id))); }
static int colMerged(Obj **cs, int n, Obj ***out) {
    static int off = -1; if (off < 0) off = getenv("JDH_NO_COL_MERGE") != NULL;
    *out = cs; if (off || n < 3) return n;
    int ns = 0; unsigned long long sig = 1469598103934665603ULL;
    char *st = jb_calloc(n);
    for (int i = 0; i < n; i++) {
        Obj *o = cs[i]; if (o->angle || o->cRot || o->soft || o->parent || setOf(&kids, o->id, 0) || !colStatic(o) || setOf(&links, o->id, 0)) continue;
        st[i] = 1; ns++;
        double v[7] = {o->pos[0] + o->colOff[0], o->pos[1] + o->colOff[1], fabs(o->colSize[0]), fabs(o->colSize[1]), o->colE, o->cFricSet ? o->cFric : -1, (double)i};
        sig ^= (unsigned long long)(uintptr_t)o; sig *= 1099511628211ULL; for (int q = 0; q < 7; q++) { unsigned long long u; memcpy(&u, &v[q], 8); sig ^= u; sig *= 1099511628211ULL; }
    }
    if (ns < 2) { free(st); return n; }
    if (sig != CMSig) {
        CMSig = sig; for (int g = 0; g < nCMS; g++) free(CMG[g].mem); free(CMG); free(CMS);
        MGrp *G = jb_calloc(sizeof(MGrp) * ns); int m = 0;
        for (int i = 0; i < n; i++) if (st[i]) {
            Obj *o = cs[i]; double c[2] = {o->pos[0] + o->colOff[0], o->pos[1] + o->colOff[1]};
            for (int q = 0; q < 2; q++) { G[m].lo[q] = c[q] - fabs(o->colSize[q]) / 2; G[m].hi[q] = c[q] + fabs(o->colSize[q]) / 2; }
            G[m].key = mgKey(o->colE, o->cFricSet ? o->cFric : -1, o->cFricSet); if (G[m].key < 0) G[m].key = 1000 + m;
            G[m].mem = jb_alloc(sizeof(int)); G[m].mem[0] = i; G[m].nm = 1; m++;
        }
        nCMS = mgMerge(G, m, 2); CMG = G; CMS = jb_calloc(sizeof(Obj) * nCMS);
        for (int g = 0; g < nCMS; g++) {
            if (G[g].nm < 2) continue; Obj *f = cs[G[g].mem[0]]; CMS[g] = *f; CMS[g].hits = NULL;
            char nm[32]; snprintf(nm, sizeof nm, "\x01" "cm%d", g); CMS[g].id = jb_in(nm); CMS[g].parent = NULL; CMS[g].soft = NULL;
            CMS[g].pos[0] = (G[g].lo[0] + G[g].hi[0]) / 2; CMS[g].pos[1] = (G[g].lo[1] + G[g].hi[1]) / 2;
            CMS[g].colOff[0] = CMS[g].colOff[1] = 0; CMS[g].colSize[0] = G[g].hi[0] - G[g].lo[0]; CMS[g].colSize[1] = G[g].hi[1] - G[g].lo[1];
            CMS[g].vel[0] = CMS[g].vel[1] = 0; CMS[g].angVel = 0; CMS[g].anchored = 1;
        }
    }
    CMO = jb_realloc(CMO, sizeof(Obj *) * (n + nCMS)); int k = 0;
    char *grouped = jb_calloc(n); for (int g = 0; g < nCMS; g++) if (CMG[g].nm >= 2) for (int q = 0; q < CMG[g].nm; q++) if (CMG[g].mem[q] < n) grouped[CMG[g].mem[q]] = 1;
    for (int i = 0; i < n; i++) if (!grouped[i]) CMO[k++] = cs[i];
    for (int g = 0; g < nCMS; g++) if (CMG[g].nm >= 2) CMO[k++] = &CMS[g];
    free(grouped); free(st); CMB = cs; nCMB = n; *out = CMO; return k;
}
static Obj *cmNear(int g, Obj **cs, int n, const double *c) {   /* 합친 묶음 g 에서 점 c 에 가장 가까운 원래 타일 */
    double best = 1e300; Obj *bo = NULL;
    for (int q = 0; q < CMG[g].nm; q++) {
        int j = CMG[g].mem[q]; if (j >= n) continue; Obj *t = cs[j]; double d2 = 0;
        for (int a = 0; a < 2; a++) { double e = fabs(c[a] - (t->pos[a] + t->colOff[a])) - fabs(t->colSize[a]) / 2; if (e > 0) d2 += e * e; }
        if (d2 < best) { best = d2; bo = t; }
    }
    return bo;
}
static void colUnmerge(void) {   /* 큰 사각형과 부딪힌 몸: 상대를 가장 가까운 원래 타일로 */
    Obj **cs = CMB; int n = nCMB;
    for (int i = 0; i < n; i++) {   /* collidedObjId 목록: 합친 사각형 → 접점에 가장 가까운 원래 타일 (그 타일에도 이 몸을) */
        Obj *o = cs[i]; Hits *H = o->hits; if (o->colN != physN || !H || H->n != physN) continue;
        for (int q = H->k - 1; q >= 0; q--) {
            if (H->h[q].id[0] != '\x01') continue; int g = atoi(H->h[q].id + 3); double w[2] = {o->pos[0] + H->h[q].p[0], o->pos[1] + H->h[q].p[1]};
            hitDel(H, q); if (g < 0 || g >= nCMS) continue; Obj *bo = cmNear(g, cs, n, w);
            if (bo) { hitAdd(o, physN, bo->id, w[0], w[1], 0); hitAdd(bo, physN, o->id, w[0], w[1], 0); }
        }
    }
    for (int i = 0; i < n; i++) {
        Obj *o = cs[i]; if (o->colN != physN || !o->colWith || o->colWith[0] != '\x01') continue;
        int g = atoi(o->colWith + 3); if (g < 0 || g >= nCMS) continue;
        double c[2] = {o->pos[0] + o->colOff[0], o->pos[1] + o->colOff[1]}, best = 1e300; Obj *bo = NULL;
        for (int q = 0; q < CMG[g].nm; q++) {
            int j = CMG[g].mem[q]; if (j >= n) continue; Obj *t = cs[j]; double d2 = 0;
            for (int a = 0; a < 2; a++) { double e = fabs(c[a] - (t->pos[a] + t->colOff[a])) - fabs(t->colSize[a]) / 2; if (e > 0) d2 += e * e; }
            if (d2 < best) { best = d2; bo = t; }
        }
        if (bo) { o->colWith = bo->id; bo->colN = physN; bo->colWith = o->id; }
    }
}
typedef struct { Obj *o; double x0, x1; int d; } CB;
static int cbcmp(const void *a, const void *b) { double x = ((const CB*)a)->x0, y = ((const CB*)b)->x0; return x < y ? -1 : x > y; }
static void collide(Obj **cs0, int n0) {
    if (n0 < 2) return;
    nCCS = 0;
    Obj **cs; int n = colMerged(cs0, n0, &cs);   /* 붙은 정적 타일은 큰 사각형 하나로 */
    CB *L = jb_alloc(sizeof(CB) * n);
    for (int i = 0; i < n; i++) {
        Obj *o = cs[i]; double cx, ex;
        if (o->angle) { OBB B = obb(o, o->colOff, o->colSize); cx = B.x; ex = B.hx * fabs(B.c) + B.hy * fabs(B.s); }
        else { cx = o->pos[0] + o->colOff[0]; ex = fabs(o->colSize[0]) / 2; }
        L[i].o = o; L[i].x0 = cx - ex; L[i].x1 = cx + ex; L[i].d = pushable(o) || (!o->anchored && animOf(o->id));
    }
    /* 같은 x 면 원래 순서 (안정 정렬) */
    for (int i = 1; i < n; i++) { CB x = L[i]; int j = i - 1; while (j >= 0 && L[j].x0 > x.x0) { L[j + 1] = L[j]; j--; } L[j + 1] = x; }
    /* nd[k] = k 이후 첫 '움직이는 몸' — 서 있는 A 는 움직이는 B 와만 짝을 보면 되므로 서 있는 것 (타일 바닥 등) 을 건너뜀 · 짝을 보는 순서는 그대로 */
    int *nd = jb_alloc(sizeof(int) * (n + 1)); nd[n] = n;
    for (int k = n - 1; k >= 0; k--) nd[k] = L[k].d ? k : nd[k + 1];
    for (int i = 0; i < n; i++) {
        CB *A = &L[i]; Obj *a = A->o;
        for (int k = A->d ? i + 1 : nd[i + 1]; k < n; k = A->d ? k + 1 : nd[k + 1]) {
            CB *B = &L[k]; if (B->x0 > A->x1) break;
            if (!A->d && !B->d) continue;
            Obj *b = B->o;
            if ((a->parent || b->parent) && (isAncestor(a->id, b->id) || isAncestor(b->id, a->id))) continue;
            IdSet *lk = setOf(&links, a->id, 0); if (lk && is_has(lk, b->id)) continue;
            int da = A->d, db = B->d; double nx, ny, pen, h4[4] = {0, 0, 0, 0}, cp[2]; OBB oa, ob;
            int rot = (da && a->cRot) || (db && b->cRot);
            if (a->angle || b->angle || rot) {
                oa = obb(a, a->colOff, a->colSize); ob = obb(b, b->colOff, b->colSize);
                if (!satHit(&oa, &ob, 0, h4)) continue; nx = h4[0]; ny = h4[1]; pen = h4[2];
                double pt[2][2], dp[2]; int np = obbContacts(&oa, &ob, nx, ny, (int)h4[3], pt, dp);   /* 접점 (collidedPointX/Y) — 없으면 두 가운데의 중간 */
                cp[0] = np ? (pt[0][0] + pt[np - 1][0]) / 2 : (oa.x + ob.x) / 2; cp[1] = np ? (pt[0][1] + pt[np - 1][1]) / 2 : (oa.y + ob.y) / 2;
            } else {
                double ax = a->pos[0] + a->colOff[0], ay = a->pos[1] + a->colOff[1], bx = b->pos[0] + b->colOff[0], by = b->pos[1] + b->colOff[1];
                double dx = ax - bx, dy = ay - by;
                double px = (fabs(a->colSize[0]) + fabs(b->colSize[0])) / 2 - fabs(dx); if (px <= 0) continue;
                double py = (fabs(a->colSize[1]) + fabs(b->colSize[1])) / 2 - fabs(dy); if (py <= 0) continue;
                nx = px < py ? (dx < 0 ? -1 : 1) : 0; ny = px < py ? 0 : (dy < 0 ? -1 : 1); pen = px < py ? px : py;
                cp[0] = (fmax(ax - fabs(a->colSize[0]) / 2, bx - fabs(b->colSize[0]) / 2) + fmin(ax + fabs(a->colSize[0]) / 2, bx + fabs(b->colSize[0]) / 2)) / 2;   /* 접점 ≈ 겹친 사각형의 가운데 */
                cp[1] = (fmax(ay - fabs(a->colSize[1]) / 2, by - fabs(b->colSize[1]) / 2) + fmin(ay + fabs(a->colSize[1]) / 2, by + fabs(b->colSize[1]) / 2)) / 2;
            }
            a->colN = b->colN = physN; a->colWith = b->id; b->colWith = a->id;
            hitAdd(a, physN, b->id, cp[0], cp[1], 0); hitAdd(b, physN, a->id, cp[0], cp[1], 0);
            colResolve(a, b, da, db, nx, ny, pen, rot ? &oa : NULL, &ob, (int)h4[3]);
        }
    }
    for (int it = 0; it < 12 && nCCS; it++) for (int k = 0; k < nCCS; k++) colSolve(&CCS[k]);
    free(L); free(nd);
    if (cs != cs0) colUnmerge();
}
static int boxOf(Obj *o, double *b) {
    if (o->hasCol) { b[0] = o->pos[0] + o->colOff[0]; b[1] = o->pos[1] + o->colOff[1]; b[2] = fabs(o->colSize[0]) / 2; b[3] = fabs(o->colSize[1]) / 2; return 1; }
    if (o->kind == OK_NONE) return 0;
    if (o->kind == OK_TEXT) { fitText(o); b[0] = o->pos[0] + nudX(o); b[1] = o->pos[1] + nudY(o); b[2] = fabs(o->scale[0]) / 2; b[3] = textH(o) / 2; return 1; }
    b[0] = o->pos[0] + nudX(o); b[1] = o->pos[1] + nudY(o); b[2] = fabs(o->scale[0]) / 2; b[3] = fabs(o->scale[1]) / 2; return 1;
}
static int trigTouch(Obj *t, Obj *o, double tx, double ty, double tw, double th, OBB *TB, int *hasTB) {
    double b[4]; if (!boxOf(o, b)) return 0;
    if (!t->angle && !o->angle) return fabs(b[0] - tx) <= b[2] + tw && fabs(b[1] - ty) <= b[3] + th;
    if (!*hasTB) { *TB = obb(t, t->trigOff, t->trigSize); *hasTB = 1; }
    OBB ob; if (o->hasCol) ob = obb(o, o->colOff, o->colSize);
    else { double r = o->angle * D2R; ob.x = b[0]; ob.y = b[1]; ob.hx = b[2]; ob.hy = b[3]; ob.c = cos(r); ob.s = sin(r); }
    double h[4]; return satHit(TB, &ob, 1, h);
}
static void checkTriggers(void) {
    if (!trigOn) return;
    FOR_OBJ(t) {
        if (!t->hasTrig || !live(t) || t->ui) continue;
        double tx = t->pos[0] + t->trigOff[0], ty = t->pos[1] + t->trigOff[1], tw = fabs(t->trigSize[0]) / 2, th = fabs(t->trigSize[1]) / 2;
        OBB TB; int hasTB = 0; const char *hit = NULL;
        if (t->trigId && *t->trigId && obj_has(t->trigId)) { Obj *o = obj_get(t->trigId); if (live(o) && trigTouch(t, o, tx, ty, tw, th, &TB, &hasTB)) hit = t->trigId; }
        if (!hit) for (int j = 0; j < NORD && !hit; j++) {
            Obj *o = ORD[j]; if (!o) continue;
            if (o == t || o->ui || (o->hasTrig && !o->hasCol && o->kind == OK_NONE) || !live(o) || isAncestor(o->id, t->id) || isAncestor(t->id, o->id)) continue;
            if (trigTouch(t, o, tx, ty, tw, th, &TB, &hasTB)) hit = o->id;
        }
        if (hit) { t->isTrig = 1; t->trigId = hit; trigAny = 1; }
        else if (!t->trigHold) { t->isTrig = 0; t->trigId = ""; }
    }
}
static Obj *trigOf(Obj *o, Node *n) { if (!o->hasTrig) RT(n, "'%s' 은(는) 트리거가 아닙니다 (col.setTrigger 로 만든 오브젝트만)", o->id); checkTriggers(); return o; }
static int isActive(Obj *o) { return !o->anchored && (o->vel[0] != 0 || o->vel[1] != 0 || (o->hasCol && o->colGrav) || (o->cRot && o->angVel != 0)); }
static int physOn; static double physLast, tickAcc;
static void physStart(void) { actDirty = 1; if (physOn) return; physOn = 1; physLast = perf_now(); tickAcc = 0; }
static void physKick(Obj *o) { actDirty = 1; if (isActive(o)) physStart(); }
static void fitAllText(void) {   /* 글자 오브젝트 목록은 오브젝트 목록이 바뀔 때만 다시 (전에는 매 틱 전체를 훑음) */
    if (nTextObj <= 0) return;
    static Obj **L; static int nL, capL; static unsigned g;
    if (g != OBJ_GEN) { nL = 0; for (int i = 0; i < NORD; i++) if (ORD[i] && ORD[i]->kind == OK_TEXT) { if (nL == capL) { capL = capL ? capL * 2 : 32; L = jb_realloc(L, sizeof(Obj *) * capL); } L[nL++] = ORD[i]; } g = OBJ_GEN; }
    for (int i = 0; i < nL; i++) if (L[i]->kind == OK_TEXT && !L[i]->dead) fitText(L[i]);
}
static void spatial(void);
static double spatT;
static int camFollow(void) {
    int any = 0;
    for (int i = 0; i < nCamOrder; i++) {
        Obj *k = obj_get(camOrder[i]); if (!k || !k->follow) continue;
        any = 1; Obj *t = obj_get(k->follow);
        if (t && (k->pos[0] != t->pos[0] || k->pos[1] != t->pos[1])) movePos(k, t->pos[0], t->pos[1]);
    }
    return any;
}
static int physTick(double dt) {
    physN++;
    double now = perf_now(); int any = nTw > 0 || nAnimObjs > 0, active = nAn > 0 || nTw > 0 || nAnimObjs > 0;
    if (nAnimObjs) animeStep(now);
    if (nTw) { tweenStep(now); fitAllText(); }
    if (nAn) {
        int w_ = 0;
        for (int i = 0; i < nAn; i++) {
            An *a = anims[i]; if (!a->active) continue;
            Obj *o = obj_get(a->id); if (!o) { animEnd(a); continue; }
            if (nPop && !live(o)) { anims[w_++] = a; continue; }
            double k = (now - a->start) / a->ms; if (k > 1) k = 1;
            double q = a->ease > 0 && k < 1 ? jb_ease(a->ease, k) : k;
            movePos(o, a->from[0] + (a->to[0] - a->from[0]) * q, a->from[1] + (a->to[1] - a->from[1]) * q); any = 1;
            a->started = 1;
            if (k >= 1) { animEnd(a); continue; }
            anims[w_++] = a;
        }
        nAn = w_;
    }
    static Obj **cs; static int capcs; int ncs = 0; double minH = INFINITY, maxV = 0;
    if (capcs < NORD + 1) { capcs = NORD + 64; cs = jb_realloc(cs, sizeof(Obj*) * capcs); }
    if (colOn) FOR_OBJ(o) if (o->hasCol && live(o) && !o->ui) {
        cs[ncs++] = o;
        double a = fabs(o->colSize[0]) / 2, b = fabs(o->colSize[1]) / 2;
        if (!a) a = INFINITY; if (!b) b = INFINITY;
        minH = fmin(minH, fmin(a, b));
    }
    /* 움직이는 오브젝트 목록 (만든 순서) — 카메라 따라가기만 있어도 매 틱 (250 번/초) 모든 오브젝트를 두 번씩 훑던 것을 한 번으로,
     *   지난 틱에 하나도 없었고 그 뒤로 새로 생기거나 속도를 준 것이 없으면 (actDirty) 아예 훑지 않음 */
    static Obj **act; static int capAct, nActLast;
    if (capAct < NORD + 1) { capAct = NORD + 64; act = jb_realloc(act, sizeof(Obj*) * capAct); }
    int nact = 0;
    if (actDirty || nActLast > 0 || ncs) {
        FOR_OBJ(o) if (isActive(o)) {
            act[nact++] = o;
            double g = o->hasCol && o->colGrav ? fabs(GRAVITY * gravScale) * dt : 0;
            maxV = fmax(maxV, fabs(o->vel[0]) + fabs(o->vel[1]) + g + (o->cRot ? fabs(o->angVel) * hypot(o->colSize[0], o->colSize[1]) / 2 : 0));
        }
        actDirty = 0;
    }
    nActLast = nact;
    int steps = 1;
    if (ncs && minH < INFINITY) { steps = (int)ceil(maxV * dt / fmax(1, minH)); if (steps < 1) steps = 1; if (steps > 16) steps = 16; }
    double h = dt / steps;
    for (int st = 0; st < steps; st++) {
        int moved = 0;
        /* 첫 걸음은 위 목록 · 나눈 걸음 (충돌로 새로 움직이게 된 것이 있을 수 있음) 은 전처럼 모두 */
        int nst = st == 0 ? nact : NORD;
        for (int _k = 0; _k < nst; _k++) {
            Obj *o = st == 0 ? act[_k] : ORD[_k]; if (!o) continue;
            if (!isActive(o) || animOf(o->id) || !live(o)) continue;
            active = 1;
            double *v = o->vel;
            if (o->hasCol && o->colGrav) v[1] -= GRAVITY * gravScale * h;
            if (v[0] != 0 || v[1] != 0) { movePos(o, o->pos[0] + v[0] * h, o->pos[1] + v[1] * h); moved = 1; }
            if (o->cRot && o->angVel != 0) {   /* 무게 중심을 축으로 돌림 */
                double c0[2]; colCom(o, c0); double da_ = o->angVel * h, cc = cos(da_), ss = sin(da_), dx = o->pos[0] - c0[0], dy = o->pos[1] - c0[1];
                o->angle += da_ / D2R; if (o->angle > 360 || o->angle < -360) o->angle = fmod(o->angle, 360);
                movePos(o, c0[0] + dx * cc - dy * ss, c0[1] + dx * ss + dy * cc); moved = 1;
            }
        }
        if (ncs > 1 && (moved || st == 0)) { colH = h; collide(cs, ncs); }
        any = any || moved;
    }
    if (camOn && camFollow()) { any = 1; active = 1; }
    if (any || nAn) checkTriggers();
    if (now - spatT >= 16) { spatT = now; spatial(); }
    return active;
}
#define TICK_MS 4.0
static int nRW; static void rwStep2(void);
void gfx_oje_tick(void);
static int pipTick3(void); void gfx_pip_leave(int t);
static void kefStep(void); static int kefCall(Node *c, Env *env, const char *n); static int kefDisPoint(Node *c, Env *env);   /* KefRame (맨 끝) */
void gfx_tick_loop(double dtms) {
    (void)dtms;
    vidStep();   /* 동영상 */
    kefStep();   /* KefRame: 경로 이동 · 애니메이션 (물리 앞) */
    { int pt = pipTick3(); gfx_oje_tick(); gfx_pip_leave(pt); }   /* 2D 장면의 3D 칸: 끌어 돌리기 · 누르기를 칸 안 좌표로 */
    softStep();
    if (nGSS) gasStep2();   /* SteamFunk 2D 기체 */
    if (nRW && !ARCADE) rwStep2();   /* 구역 바람 (2D colliders) */
    if (needRedraw) {
        needRedraw = 0; checkTriggers();
        fitAllText();
    }
    if (perf_now() - spatT >= 33) { spatT = perf_now(); spatial(); }
    if (!physOn) return;
    double now = perf_now(), el = now - physLast; physLast = now;
    if (el > 250) el = 250;
    tickAcc += el;
    int n = 0;
    while (tickAcc >= TICK_MS) {
        tickAcc -= TICK_MS;
        if (!physTick(TICK_MS / 1000)) { tickAcc = 0; physOn = 0; return; }
        if (++n * TICK_MS >= 250) { tickAcc = 0; break; }
    }
}
int gfx_alive_ticker(void) { return physOn; }

