/* gfx/g06_jook.c — jook 묶음 (groupize) · 회전 물리
 * gfx.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---- (0.9.6b) 묶음 (jook.groupizeObj(…) as ("id")) — 복합 강체 ----
 *   묶음 = 모델 없는 3D 오브젝트 (body 3) · 자리 = 무게 중심 · rot = 묶음의 돌림 · bvel · bw = 묶음 전체의 속도 · 각속도
 *   부분 (상자 · 공 · 하위 묶음) 은 묶음 틀 안의 자리 l · 돌림 Q 를 지키며 따라감 (grpSync) · 충돌은 부분 모양 그대로 · 같은 묶음의 부분끼리는 부딪히지 않음
 *   질량 = 부분 질량의 합 · 무게 중심 = 질량 가중 평균 · 관성 = 부분 관성 + 평행축 정리 · 하나라도 고정 (setAnchor · 모델 없음) 이면 묶음 전체가 고정 */
typedef struct JGrp { int n; Obj **ch; double (*l)[3], (*Q)[9]; double ms, gf, I[9], Il[9]; int uanch; } JGrp;
static Obj *grpTop(Obj *o) { while (o->m3->gpar) o = o->m3->gpar; return o; }
static M3 *dm(Obj *o) { return o->m3->gpar ? grpTop(o)->m3 : o->m3; }   /* 속도 · 각속도를 가진 몸 (묶인 부분 = 맨 위 묶음) */
static double bodyMass0(const M3 *m) { return m->bmass > 0 ? m->bmass : (m->bdens > 0 ? m->bdens : 1) * (m->body == 2 ? 4.18879 * m->brad * m->brad * m->brad : m->bsize[0] * m->bsize[1] * m->bsize[2]); }
static void grpMove(Obj *g, const double *d) {
    g->pos[0] += d[0]; g->pos[1] += d[1]; g->m3->z += d[2]; JGrp *G = g->m3->grp;
    for (int i = 0; i < G->n; i++) { Obj *c = G->ch[i]; if (c->m3->grp) grpMove(c, d); else { c->pos[0] += d[0]; c->pos[1] += d[1]; c->m3->z += d[2]; } }
}
static void bodyR(Obj *o, double *R) { if (o->m3->brot) rotMat(o->m3->rot, R); else { static const double I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; memcpy(R, I, sizeof I); } }
static void bodyC(Obj *o, double *c) {
    double d[3]; if (o->m3->brot) { double R[9]; rotMat(o->m3->rot, R); mvR(R, o->m3->boff, d); } else memcpy(d, o->m3->boff, sizeof d);
    c[0] = o->pos[0] + d[0]; c[1] = o->pos[1] + d[1]; c[2] = o->m3->z + d[2];
}
static void bodyC(Obj *o, double *c);
static void bodyMid(Obj *a, Obj *b, double *p) { double x[3], y[3]; bodyC(a, x); bodyC(b, y); for (int q = 0; q < 3; q++) p[q] = (x[q] + y[q]) / 2; }
static void bodyCom0(Obj *o, double *c) {   /* 무게 중심 (세계) = 몸 가운데 + R × bcom */
    bodyC(o, c); if (!o->m3->brot) return;
    double R[9], d[3]; rotMat(o->m3->rot, R); mvR(R, o->m3->bcom, d); for (int q = 0; q < 3; q++) c[q] += d[q];
}
static void bodyCom(Obj *o, double *c) { if (o->m3->gpar || o->m3->body == 3) { Obj *t = grpTop(o); c[0] = t->pos[0]; c[1] = t->pos[1]; c[2] = t->m3->z; return; } bodyCom0(o, c); }
static void bodyMove(Obj *o, const double *d) { if (o->m3->gpar || o->m3->body == 3) { grpMove(grpTop(o), d); return; } o->pos[0] += d[0]; o->pos[1] += d[1]; o->m3->z += d[2]; }
static double bodyInvM(Obj *o) {
    if (o->m3->gpar) o = grpTop(o);
    M3 *m = o->m3; if (m->body == 3) return m->banch || !m->grp || !(m->grp->ms > 1e-12) ? 0 : 1 / m->grp->ms;
    if (m->banch || m->bkin || !m->model) return 0;
    double ms = bodyMass0(m);
    return ms > 1e-12 ? 1 / ms : 1e12;
}
/* a 에서 b 쪽 방향 n · 겹친 깊이 — 겹치면 1 */
static int bodyHit(Obj *a, Obj *b, double *n, double *depth) {
    double ca[3], cb[3]; bodyC(a, ca); bodyC(b, cb);
    M3 *A = a->m3, *B = b->m3; int flip = 0;
    if (A->body == 1 && B->body == 2) { Obj *t = a; a = b; b = t; M3 *u = A; A = B; B = u; double w[3]; memcpy(w, ca, sizeof w); memcpy(ca, cb, sizeof w); memcpy(cb, w, sizeof w); flip = 1; }
    if (A->body == 1 && B->body == 1) {   /* 상자 · 상자: 가장 적게 겹친 축으로 */
        double best = 1e300; int ax = -1;
        for (int q = 0; q < 3; q++) { double d = cb[q] - ca[q], o = (A->bsize[q] + B->bsize[q]) / 2 - fabs(d); if (o <= 0) return 0; if (o < best) { best = o; ax = q; } }
        n[0] = n[1] = n[2] = 0; n[ax] = cb[ax] >= ca[ax] ? 1 : -1; *depth = best;
    } else if (A->body == 2 && B->body == 2) {   /* 공 · 공 */
        double d[3] = {cb[0] - ca[0], cb[1] - ca[1], cb[2] - ca[2]}, L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), o = A->brad + B->brad - L;
        if (o <= 0) return 0;
        if (L < 1e-9) { n[0] = 0; n[1] = 1; n[2] = 0; } else for (int q = 0; q < 3; q++) n[q] = d[q] / L;
        *depth = o;
    } else {   /* 공 (a) · 상자 (b): 상자에서 공 가운데에 가장 가까운 점 */
        double q3[3], inside = 1; for (int q = 0; q < 3; q++) { double h = B->bsize[q] / 2, lo = cb[q] - h, hi = cb[q] + h; q3[q] = fmax(lo, fmin(hi, ca[q])); if (ca[q] < lo || ca[q] > hi) inside = 0; }
        if (!inside) {
            double d[3] = {q3[0] - ca[0], q3[1] - ca[1], q3[2] - ca[2]}, L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (L >= A->brad || L < 1e-12) return 0;
            for (int q = 0; q < 3; q++) n[q] = d[q] / L; *depth = A->brad - L;
        } else {   /* 가운데가 상자 안: 가장 가까운 면 쪽으로 */
            double best = 1e300; int ax = 0, sg = 1;
            for (int q = 0; q < 3; q++) { double h = B->bsize[q] / 2, dl = ca[q] - (cb[q] - h), dh = (cb[q] + h) - ca[q]; if (dl < best) { best = dl; ax = q; sg = 1; } if (dh < best) { best = dh; ax = q; sg = -1; } }
            n[0] = n[1] = n[2] = 0; n[ax] = sg; *depth = best + A->brad;
        }
    }
    if (flip) for (int q = 0; q < 3; q++) n[q] = -n[q];
    return 1;
}
static void hitPair3(Obj *a, Obj *b, const double *p) { hitAdd(a, boxN, b->id, p[0], p[1], p[2]); hitAdd(b, boxN, a->id, p[0], p[1], p[2]); }
static void bodyCp(Obj *a, Obj *b, const double *n, double dep, double *p) {   /* 접점 (collidedPointX/Y/Z): 공은 겉 (겹친 깊이의 가운데) · 상자 · 상자는 겹친 상자의 가운데 */
    double ca[3], cb[3]; bodyC(a, ca); bodyC(b, cb); M3 *A = a->m3, *B = b->m3;
    for (int q = 0; q < 3; q++) {
        if (A->body == 2) p[q] = ca[q] + n[q] * (A->brad - dep / 2);
        else if (B->body == 2) p[q] = cb[q] - n[q] * (B->brad - dep / 2);
        else p[q] = (fmax(ca[q] - A->bsize[q] / 2, cb[q] - B->bsize[q] / 2) + fmin(ca[q] + A->bsize[q] / 2, cb[q] + B->bsize[q] / 2)) / 2;
    }
}
/* KefRame: 애니메이션이 움직이는 리그 (묶음 맨 위) — 움직이는 다른 몸과는 밀기만 함 (밀려나지 않음) · 고정된 몸에 닿으면 리그 전체 (부모) 가 끌려감 */
static Obj *KDRV[64]; static int nKDRV;
static int kefDriven(Obj *o) { if (!nKDRV) return 0; if (o->m3 && o->m3->gpar) o = grpTop(o); for (int i = 0; i < nKDRV; i++) if (KDRV[i] == o) return 1; return 0; }
static void kefMass(Obj *a, Obj *b, double *ia, double *ib) {
    if (!nKDRV || *ia <= 0 || *ib <= 0) return; int da = kefDriven(a), db = kefDriven(b);
    if (da && !db) *ia = 0; else if (db && !da) *ib = 0;
}
static void bodyResolve(Obj *a, Obj *b, double h) {
    double n[3], dep; if (!bodyHit(a, b, n, &dep)) return;
    double ia = bodyInvM(a), ib = bodyInvM(b), s; kefMass(a, b, &ia, &ib); s = ia + ib;
    a->m3->bcolN = boxN; a->m3->bcolWith = b->id; b->m3->bcolN = boxN; b->m3->bcolWith = a->id;
    { double p[3]; bodyCp(a, b, n, dep, p); hitPair3(a, b, p); }
    if (s <= 0) return;
    double da[3], db[3]; for (int q = 0; q < 3; q++) { da[q] = -n[q] * dep * ia / s; db[q] = n[q] * dep * ib / s; }
    bodyMove(a, da); bodyMove(b, db);
    double *va = dm(a)->bvel, *vb = dm(b)->bvel, vn = (vb[0] - va[0]) * n[0] + (vb[1] - va[1]) * n[1] + (vb[2] - va[2]) * n[2];
    if (vn >= 0) return;
    double e = fmax(a->m3->be, b->m3->be); if (-vn < BOX_G * fabs(boxGrav) * h * 4 + 0.05) e = 0;
    else if (a->soft || b->soft) { double na[3] = {-n[0], -n[1], -n[2]}, p[3]; bodyMid(a, b, p); softHit(a, na, -vn, p); softHit(b, n, -vn, p); }   /* 아주 느린 부딪힘 (놓여 있음) 은 튀지 않음 */
    double j = -(1 + e) * vn / s; for (int q = 0; q < 3; q++) { va[q] -= j * ia * n[q]; vb[q] += j * ib * n[q]; }
    /* 마찰 (쿨롱): 미끄러지는 방향 (접선) 의 속도를 줄이는 충격량 · 크기는 마찰계수 × 수직 충격량까지 · 두 몸의 마찰계수는 기하 평균 */
    double fa = a->m3->bfricSet ? a->m3->bfric : 0.5, fb = b->m3->bfricSet ? b->m3->bfric : 0.5, mu = sqrt(fa * fb);
    if (mu > 0) {
        double rv[3] = {vb[0] - va[0], vb[1] - va[1], vb[2] - va[2]}, rn = rv[0] * n[0] + rv[1] * n[1] + rv[2] * n[2], t[3] = {rv[0] - rn * n[0], rv[1] - rn * n[1], rv[2] - rn * n[2]};
        double tl = sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        if (tl > 1e-9) { double jt = fmin(tl / s, mu * j); for (int q = 0; q < 3; q++) { double d = t[q] / tl * jt; va[q] += d * ia; vb[q] -= d * ib; } }
    }
}
/* ---- 회전 물리 (jook.enableColRot(true) 일 때 모든 몸) ----
 *   관성 = 고른 상자 m(h² + d²)/12 … · 공 2/5 m r² + 무게 중심이 벗어난 만큼 m|c|² (각 축에 똑같이 · 근사) · 세계 관성의 역 = R · diag(1/I) · Rᵀ
 *   접점: 상자 · 상자 = 분리축 15 개로 겹침이 가장 작은 축 (법선) + 서로의 안에 들어간 꼭짓점들 (모서리끼리만 닿으면 두 상자에서 가장 가까운 점의 가운데 하나 — 근사)
 *         공 · 상자 = 상자 좌표에서 가장 가까운 점 · 공 · 공 = 가운데를 잇는 선 */
static void bodyIinv(Obj *o, double im, const double *R, double *Iw) {   /* Iw = 세계 관성의 역 (3×3) · 안 돌면 0 */
    memset(Iw, 0, sizeof(double) * 9); M3 *m = o->m3;
    if (m->gpar || m->body == 3) {   /* 묶음: R · Il · Rᵀ (Il = 묶음 틀의 관성의 역) */
        M3 *g = grpTop(o)->m3; if (!g->brot || im <= 0 || im >= 1e12 || !g->grp) return;
        double Rg[9], T[9]; rotMat(g->rot, Rg);
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) T[i * 3 + j] = Rg[i * 3] * g->grp->Il[j] + Rg[i * 3 + 1] * g->grp->Il[3 + j] + Rg[i * 3 + 2] * g->grp->Il[6 + j];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Iw[i * 3 + j] = T[i * 3] * Rg[j * 3] + T[i * 3 + 1] * Rg[j * 3 + 1] + T[i * 3 + 2] * Rg[j * 3 + 2];
        (void)R; return;
    }
    if (!m->brot || im <= 0 || im >= 1e12) return;
    double ms = 1 / im, c2 = m->bcom[0] * m->bcom[0] + m->bcom[1] * m->bcom[1] + m->bcom[2] * m->bcom[2], I[3];
    if (m->body == 2) I[0] = I[1] = I[2] = 0.4 * ms * m->brad * m->brad;
    else { double w = m->bsize[0], h = m->bsize[1], d = m->bsize[2]; I[0] = ms * (h * h + d * d) / 12; I[1] = ms * (w * w + d * d) / 12; I[2] = ms * (w * w + h * h) / 12; }
    for (int q = 0; q < 3; q++) I[q] = 1 / (I[q] + ms * c2 + 1e-12);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Iw[i * 3 + j] = R[i * 3] * I[0] * R[j * 3] + R[i * 3 + 1] * I[1] * R[j * 3 + 1] + R[i * 3 + 2] * I[2] * R[j * 3 + 2];
}
static void cross3(const double *a, const double *b, double *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static double dot3g(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static int inBox(const double *p, const double *C, const double *R, const double *h, double eps) {
    double d[3] = {p[0] - C[0], p[1] - C[1], p[2] - C[2]}, l[3]; mvRT(R, d, l);
    return fabs(l[0]) <= h[0] + eps && fabs(l[1]) <= h[1] + eps && fabs(l[2]) <= h[2] + eps;
}
static void boxClamp(const double *p, const double *C, const double *R, const double *h, double *o) {
    double d[3] = {p[0] - C[0], p[1] - C[1], p[2] - C[2]}, l[3], w[3]; mvRT(R, d, l);
    for (int q = 0; q < 3; q++) l[q] = fmax(-h[q], fmin(h[q], l[q]));
    mvR(R, l, w); for (int q = 0; q < 3; q++) o[q] = C[q] + w[q];
}
/* n = a 에서 b 쪽 · 접점 pts (최대 16) */
static int bodyContacts(Obj *a, Obj *b, double *n, double *dep, double (*pts)[3], double *pd) {
    M3 *A = a->m3, *B = b->m3; double ca[3], cb[3], Ra[9], Rb[9]; bodyC(a, ca); bodyC(b, cb); bodyR(a, Ra); bodyR(b, Rb);
    if (A->body == 2 && B->body == 2) {
        double d[3] = {cb[0] - ca[0], cb[1] - ca[1], cb[2] - ca[2]}, L = sqrt(dot3g(d, d)), o = A->brad + B->brad - L; if (o <= 0) return 0;
        if (L < 1e-9) { n[0] = 0; n[1] = 1; n[2] = 0; } else for (int q = 0; q < 3; q++) n[q] = d[q] / L;
        *dep = o; pd[0] = o; for (int q = 0; q < 3; q++) pts[0][q] = ca[q] + n[q] * (A->brad - o / 2); return 1;
    }
    if (A->body == 2 || B->body == 2) {   /* 공 · 상자 */
        int flip = A->body == 1; M3 *S = flip ? B : A, *X = flip ? A : B; double *cs = flip ? cb : ca, *cx = flip ? ca : cb, *Rx = flip ? Ra : Rb, h[3] = {X->bsize[0] / 2, X->bsize[1] / 2, X->bsize[2] / 2};
        double d[3] = {cs[0] - cx[0], cs[1] - cx[1], cs[2] - cx[2]}, l[3], q3[3]; mvRT(Rx, d, l); int inside = 1;
        for (int q = 0; q < 3; q++) { q3[q] = fmax(-h[q], fmin(h[q], l[q])); if (q3[q] != l[q]) inside = 0; }
        double nl[3];
        if (!inside) { double e[3] = {q3[0] - l[0], q3[1] - l[1], q3[2] - l[2]}, L = sqrt(dot3g(e, e)); if (L >= S->brad || L < 1e-12) return 0; for (int q = 0; q < 3; q++) nl[q] = e[q] / L; *dep = S->brad - L; }
        else { double best = 1e300; int ax = 0, sg = 1; for (int q = 0; q < 3; q++) { double dl = l[q] + h[q], dh = h[q] - l[q]; if (dl < best) { best = dl; ax = q; sg = 1; } if (dh < best) { best = dh; ax = q; sg = -1; } } nl[0] = nl[1] = nl[2] = 0; nl[ax] = sg; *dep = best + S->brad; q3[ax] = sg > 0 ? -h[ax] : h[ax]; }
        mvR(Rx, nl, n); double w[3]; mvR(Rx, q3, w); for (int q = 0; q < 3; q++) pts[0][q] = cx[q] + w[q];   /* n = 공에서 상자 쪽 */
        if (flip) for (int q = 0; q < 3; q++) n[q] = -n[q];
        pd[0] = *dep; return 1;
    }
    double ha[3] = {A->bsize[0] / 2, A->bsize[1] / 2, A->bsize[2] / 2}, hb[3] = {B->bsize[0] / 2, B->bsize[1] / 2, B->bsize[2] / 2}, d[3] = {cb[0] - ca[0], cb[1] - ca[1], cb[2] - ca[2]};
    double ax[15][3]; int na = 0;
    for (int i = 0; i < 3; i++) { ax[na][0] = Ra[i]; ax[na][1] = Ra[3 + i]; ax[na][2] = Ra[6 + i]; na++; }
    for (int i = 0; i < 3; i++) { ax[na][0] = Rb[i]; ax[na][1] = Rb[3 + i]; ax[na][2] = Rb[6 + i]; na++; }
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { cross3(ax[i], ax[3 + j], ax[na]); double L = sqrt(dot3g(ax[na], ax[na])); if (L < 1e-6) continue; for (int q = 0; q < 3; q++) ax[na][q] /= L; na++; }
    double best = 1e300; int bi = -1;
    for (int k = 0; k < na; k++) {
        double ra = 0, rb = 0; for (int q = 0; q < 3; q++) { ra += ha[q] * fabs(ax[q][0] * ax[k][0] + ax[q][1] * ax[k][1] + ax[q][2] * ax[k][2]); rb += hb[q] * fabs(ax[3 + q][0] * ax[k][0] + ax[3 + q][1] * ax[k][1] + ax[3 + q][2] * ax[k][2]); }
        double dd = dot3g(d, ax[k]), ov = ra + rb - fabs(dd); if (ov <= 0) return 0;
        if (k >= 6 ? ov < best * 0.95 - 1e-6 : ov < best) { best = ov; bi = k; }
    }
    double sg = dot3g(d, ax[bi]) < 0 ? -1 : 1; for (int q = 0; q < 3; q++) n[q] = ax[bi][q] * sg; *dep = best;
    int np = 0;
    if (bi < 6) {   /* 면 접촉: 기준 면 (겹침이 가장 작은 면) 에 상대 상자의 마주 보는 면 (사각형) 을 기준 면의 네 옆면으로 자르고, 기준 면 안쪽에 들어간 점이 접점 */
        int ra_ = bi < 3; double *Cr = ra_ ? ca : cb, *Rr = ra_ ? Ra : Rb, *hr = ra_ ? ha : hb, *Ci = ra_ ? cb : ca, *Ri = ra_ ? Rb : Ra, *hi = ra_ ? hb : ha;
        int ax = bi % 3; double nf[3]; for (int q = 0; q < 3; q++) nf[q] = ra_ ? n[q] : -n[q];   /* 기준 → 상대 */
        double nl[3]; mvRT(Rr, nf, nl); double sgr = nl[ax] < 0 ? -1 : 1;
        double ni[3]; mvRT(Ri, nf, ni); int fa = 0; for (int q = 1; q < 3; q++) if (fabs(ni[q]) > fabs(ni[fa])) fa = q;
        double sgi = ni[fa] > 0 ? -1 : 1; int u = (fa + 1) % 3, v = (fa + 2) % 3;
        double poly[16][3], tmp[16][3]; int pn = 4;
        for (int k = 0; k < 4; k++) {   /* 상대 면의 네 꼭짓점 → 기준 상자 좌표 */
            double l[3]; l[fa] = sgi * hi[fa]; l[u] = (k == 0 || k == 3 ? -1 : 1) * hi[u]; l[v] = (k < 2 ? -1 : 1) * hi[v];
            double w[3], d2[3]; mvR(Ri, l, w); for (int q = 0; q < 3; q++) d2[q] = Ci[q] + w[q] - Cr[q]; mvRT(Rr, d2, poly[k]);
        }
        for (int pl = 0; pl < 4 && pn; pl++) {   /* 옆면 4 개: 축 a 의 ±h */
            int a2 = (ax + 1 + pl / 2) % 3; double sg = pl % 2 ? -1 : 1, lim = hr[a2]; int m = 0;
            for (int k = 0; k < pn; k++) {
                double *P = poly[k], *Q = poly[(k + 1) % pn], dp = sg * P[a2] - lim, dq = sg * Q[a2] - lim;
                if (dp <= 0) { memcpy(tmp[m], P, sizeof(double) * 3); m++; }
                if ((dp < 0) != (dq < 0) && m < 16) { double t = dp / (dp - dq); for (int q = 0; q < 3; q++) tmp[m][q] = P[q] + (Q[q] - P[q]) * t; m++; }
            }
            pn = m; memcpy(poly, tmp, sizeof(double) * 3 * m);
        }
        for (int k = 0; k < pn && np < 16; k++) {
            if (sgr * poly[k][ax] - hr[ax] > 1e-6) continue;   /* 기준 면 바깥 = 닿지 않음 */
            double w[3]; mvR(Rr, poly[k], w); for (int q = 0; q < 3; q++) pts[np][q] = Cr[q] + w[q]; pd[np] = hr[ax] - sgr * poly[k][ax]; np++;
        }
    }
    if (!np) { double p1[3], p2[3]; boxClamp(cb, ca, Ra, ha, p1); boxClamp(ca, cb, Rb, hb, p2); for (int q = 0; q < 3; q++) pts[0][q] = (p1[q] + p2[q]) / 2; pd[0] = best; np = 1; }
    return np;
}
/* 접점 묶음 (한 쌍) — 한 단계에서 모든 쌍을 모아 겹침을 밀어낸 뒤, 속도를 모든 접점에 대해 여러 번 번갈아 품 (쌓인 상자가 서 있게) */
typedef struct {
    Obj *a, *b; int np; double n[3], ia, ib, s, Ia[9], Ib[9], mu, za[3], zb[3], zwa[3], zwb[3];
    double ra[16][3], rb[16][3], kn[16], bias[16], jn[16], jt[16][3];
} BCt;
static int bodyPrepPts(BCt *C, Obj *a, Obj *b, double h, double dep, double (*pts)[3], double *pd, int np);
static int bodyPrep(BCt *C, Obj *a, Obj *b, double h) {
    double dep, pts[16][3], pd[16]; int np = bodyContacts(a, b, C->n, &dep, pts, pd); if (!np) return 0;
    return bodyPrepPts(C, a, b, h, dep, pts, pd, np);
}
/* (0.10.1) Terra: 몸 (상자 = 꼭짓점 8 + 면 가운데 6 · 공 = 가운데 아래) 이 지형 아래로 들어간 점들 — n = 몸에서 지형 쪽 (지형 법선의 반대) */
static int terPrep(BCt *C, Obj *a, Terra *T, double h) {
    M3 *A = a->m3; double c[3], R[9], pts[16][3], pd[16], N[3] = {0, 0, 0}, dep = 0; int np = 0; bodyC(a, c); bodyR(a, R);
    if (A->body == 2) {
        double y, n[3]; if (!ter_at(T, c[0], c[2], &y, n)) return 0;
        double dist = (c[1] - y) * n[1]; if (dist >= A->brad) return 0;
        if (nCAVES && cave_skip_ter(T, c)) return 0;   /* (0.10.1) 동굴 안 · 입구 = 동굴 메쉬 몸이 맡음 */
        for (int q = 0; q < 3; q++) { pts[0][q] = c[q] - n[q] * dist; N[q] = n[q]; } pd[0] = dep = A->brad - dist; np = 1;
    } else if (A->body == 1) {
        double hs[3] = {A->bsize[0] / 2, A->bsize[1] / 2, A->bsize[2] / 2};
        for (int k = 0; k < 14; k++) {
            double l[3], w[3];
            if (k < 8) { l[0] = k & 1 ? hs[0] : -hs[0]; l[1] = k & 2 ? hs[1] : -hs[1]; l[2] = k & 4 ? hs[2] : -hs[2]; }
            else { int ax = (k - 8) / 2; l[0] = l[1] = l[2] = 0; l[ax] = (k & 1) ? hs[ax] : -hs[ax]; }
            mvR(R, l, w); double p[3] = {c[0] + w[0], c[1] + w[1], c[2] + w[2]}, y, n[3];
            if (!ter_at(T, p[0], p[2], &y, n) || p[1] >= y) continue;
            if (nCAVES && cave_skip_ter(T, p)) continue;
            double d = (y - p[1]) * n[1]; memcpy(pts[np], p, sizeof p); pd[np] = d; for (int q = 0; q < 3; q++) N[q] += n[q] * (d + 1e-6); if (d > dep) dep = d; np++;
        }
        if (!np) return 0;
        double L = sqrt(dot3g(N, N)); if (L < 1e-12) { N[0] = N[2] = 0; N[1] = 1; } else for (int q = 0; q < 3; q++) N[q] /= L;
    } else return 0;
    for (int q = 0; q < 3; q++) C->n[q] = -N[q];
    return bodyPrepPts(C, a, T->o, h, dep, pts, pd, np);
}
/* (0.10.1) 폴리곤 몸 (body 4 · 움직이지 않음) 과 움직이는 상자 · 공 */
static void polyUpd(Obj *p) { M3 *m = p->m3; double pos[3] = {p->pos[0], p->pos[1], m->z}, sc[3] = {p->scale[0], p->scale[1], m->sz}; jp_update(m->poly, pos, m->rot, sc); }
static int polyHit(Obj *a, Obj *p, double *n, double *dep, double (*pts)[3], double *pd) {
    M3 *A = a->m3; if (!p->m3->poly || (A->body != 1 && A->body != 2)) return 0;
    double c[3], R[9], hs[3] = {A->bsize[0] / 2, A->bsize[1] / 2, A->bsize[2] / 2}; bodyC(a, c); bodyR(a, R);
    return jp_contacts(p->m3->poly, A->body, c, R, hs, A->brad, n, dep, pts, pd);
}
static int polyPrep(BCt *C, Obj *a, Obj *p, double h) {
    double pts[16][3], pd[16], dep; int np = polyHit(a, p, C->n, &dep, pts, pd); if (!np) return 0;
    return bodyPrepPts(C, a, p, h, dep, pts, pd, np);
}
static int bodyPrepPts(BCt *C, Obj *a, Obj *b, double h, double dep, double (*pts)[3], double *pd, int np) {
    double ia = bodyInvM(a), ib = bodyInvM(b), s, *n = C->n; kefMass(a, b, &ia, &ib); s = ia + ib;
    a->m3->bcolN = boxN; a->m3->bcolWith = b->id; b->m3->bcolN = boxN; b->m3->bcolWith = a->id;
    { double p[3] = {0, 0, 0}; for (int k = 0; k < np; k++) for (int q = 0; q < 3; q++) p[q] += pts[k][q] / np; hitPair3(a, b, p); }   /* 접점 = 접점들의 평균 */
    if (s <= 0) return 0;
    C->a = a; C->b = b; C->np = np; C->ia = ia; C->ib = ib; C->s = s;
    double Ra[9], Rb[9]; bodyR(a, Ra); bodyR(b, Rb); bodyIinv(a, ia, Ra, C->Ia); bodyIinv(b, ib, Rb, C->Ib);
    double cd = fmax(0, dep - 0.05) * 0.8;   /* 크게 겹친 것만 바로 옮김 · 작은 겹침은 아래에서 접점마다 밀어내는 속도로 (Baumgarte · 여유 0.004) — 기울어 박힌 모서리가 스스로 펴짐 */
    double da[3], db[3]; for (int q = 0; q < 3; q++) { da[q] = -n[q] * cd * ia / s; db[q] = n[q] * cd * ib / s; }
    bodyMove(a, da); bodyMove(b, db);
    double ga[3], gb[3]; bodyCom(a, ga); bodyCom(b, gb);
    memset(C->za, 0, sizeof C->za); memset(C->zb, 0, sizeof C->zb); if (a->m3->bkin) memcpy(C->za, a->m3->bvel, sizeof C->za); if (b->m3->bkin) memcpy(C->zb, b->m3->bvel, sizeof C->zb);   /* setAnchorObj: 코드로 움직이는 몸은 그 빠르기로 밂 */ memset(C->zwa, 0, sizeof C->zwa); memset(C->zwb, 0, sizeof C->zwb);
    double *va = ia ? dm(a)->bvel : C->za, *wa = ia ? dm(a)->bw : C->zwa, *vb = ib ? dm(b)->bvel : C->zb, *wb = ib ? dm(b)->bw : C->zwb;   /* 배열이 늘면 옮겨지므로 저장하지 않음 */
    double fa = a->m3->bfricSet ? a->m3->bfric : 0.5, fb = b->m3->bfricSet ? b->m3->bfric : 0.5, e0 = fmax(a->m3->be, b->m3->be); C->mu = sqrt(fa * fb);
    if (a->soft || b->soft) {   /* wakppuBall: 무게 중심끼리 다가오던 빠르기만큼 찌그러짐 */
        double vn = (vb[0] - va[0]) * n[0] + (vb[1] - va[1]) * n[1] + (vb[2] - va[2]) * n[2];
        if (-vn > BOX_G * fabs(boxGrav) * h * 4 + 0.05) { double p[3] = {0, 0, 0}, na[3] = {-n[0], -n[1], -n[2]}; for (int k = 0; k < np; k++) for (int q = 0; q < 3; q++) p[q] += pts[k][q] / np; softHit(a, na, -vn, p); softHit(b, n, -vn, p); }
    }
    for (int k = 0; k < np; k++) {
        for (int q = 0; q < 3; q++) { double p = pts[k][q] + (da[q] * ia + db[q] * ib) / s; C->ra[k][q] = p - ga[q]; C->rb[k][q] = p - gb[q]; }
        double c1[3], c2[3], t1[3], t2[3], x1[3], x2[3]; cross3(C->ra[k], n, c1); cross3(C->rb[k], n, c2); mvR(C->Ia, c1, t1); mvR(C->Ib, c2, t2); cross3(t1, C->ra[k], x1); cross3(t2, C->rb[k], x2);
        C->kn[k] = s + dot3g(n, x1) + dot3g(n, x2);
        double u1[3], u2[3], rv[3]; cross3(wa, C->ra[k], u1); cross3(wb, C->rb[k], u2);
        for (int q = 0; q < 3; q++) rv[q] = vb[q] + u2[q] - va[q] - u1[q];
        double vn = dot3g(rv, n), e = e0; if (-vn < BOX_G * fabs(boxGrav) * h * 4 + 0.05) e = 0;   /* 음수 = 다가옴 · 아주 느리면 튀지 않음 */
        C->bias[k] = fmax(vn < 0 ? -e * vn : 0, 0.2 / h * fmax(0, pd[k] - cd - 0.004)); C->jn[k] = 0; C->jt[k][0] = C->jt[k][1] = C->jt[k][2] = 0;
    }
    return 1;
}
static void bodySolve(BCt *C) {
    double *n = C->n, s = C->s, *va = C->ia ? dm(C->a)->bvel : C->za, *wa = C->ia ? dm(C->a)->bw : C->zwa, *vb = C->ib ? dm(C->b)->bvel : C->zb, *wb = C->ib ? dm(C->b)->bw : C->zwb;
    for (int k = 0; k < C->np; k++) {
        double *ra = C->ra[k], *rb = C->rb[k], u1[3], u2[3], rv[3]; cross3(wa, ra, u1); cross3(wb, rb, u2);
        for (int q = 0; q < 3; q++) rv[q] = vb[q] + u2[q] - va[q] - u1[q];
        double vn = dot3g(rv, n), nj = fmax(C->jn[k] + (C->bias[k] - vn) / C->kn[k], 0), dj = nj - C->jn[k]; C->jn[k] = nj;
        double J[3] = {n[0] * dj, n[1] * dj, n[2] * dj};
        if (C->mu > 0) {   /* 접선 속도를 없애는 충격량 · 누적 크기 ≤ μ·jn (쿨롱) */
            double t[3] = {rv[0] - vn * n[0], rv[1] - vn * n[1], rv[2] - vn * n[2]}, tl = sqrt(dot3g(t, t));
            if (tl > 1e-9) {
                double tu[3] = {t[0] / tl, t[1] / tl, t[2] / tl}, c1[3], c2[3], t1[3], t2[3], x1[3], x2[3]; cross3(ra, tu, c1); cross3(rb, tu, c2); mvR(C->Ia, c1, t1); mvR(C->Ib, c2, t2); cross3(t1, ra, x1); cross3(t2, rb, x2);
                double kt = s + dot3g(tu, x1) + dot3g(tu, x2), nt[3], lim = C->mu * C->jn[k];
                for (int q = 0; q < 3; q++) nt[q] = C->jt[k][q] - tu[q] * tl / kt;
                double L = sqrt(dot3g(nt, nt)); if (L > lim) for (int q = 0; q < 3; q++) nt[q] *= lim / L;
                for (int q = 0; q < 3; q++) { J[q] += nt[q] - C->jt[k][q]; C->jt[k][q] = nt[q]; }
            }
        }
        double c1[3], c2[3], t1[3], t2[3]; cross3(ra, J, c1); cross3(rb, J, c2); mvR(C->Ia, c1, t1); mvR(C->Ib, c2, t2);   /* b 는 +J · a 는 −J */
        for (int q = 0; q < 3; q++) { va[q] -= J[q] * C->ia; vb[q] += J[q] * C->ib; wa[q] -= t1[q]; wb[q] += t2[q]; }
    }
}
/* 돌기: ω (rad/s · 세계) 만큼 무게 중심을 축으로 */
static void bodySpin(Obj *o, double h) {
    M3 *m = o->m3; double w = sqrt(dot3g(m->bw, m->bw)); if (w < 1e-9) return;
    double g0[3]; bodyCom(o, g0);
    double ang = w * h, k[3] = {m->bw[0] / w, m->bw[1] / w, m->bw[2] / w}, c = cos(ang), s_ = sin(ang), t = 1 - c;
    double dR[9] = {t * k[0] * k[0] + c, t * k[0] * k[1] - s_ * k[2], t * k[0] * k[2] + s_ * k[1],
                    t * k[0] * k[1] + s_ * k[2], t * k[1] * k[1] + c, t * k[1] * k[2] - s_ * k[0],
                    t * k[0] * k[2] - s_ * k[1], t * k[1] * k[2] + s_ * k[0], t * k[2] * k[2] + c}, R[9], Rn[9];
    rotMat(m->rot, R);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Rn[i * 3 + j] = dR[i * 3] * R[j] + dR[i * 3 + 1] * R[3 + j] + dR[i * 3 + 2] * R[6 + j];
    rotEul(Rn, m->rot);
    double off[3] = {m->boff[0] + m->bcom[0], m->boff[1] + m->bcom[1], m->boff[2] + m->bcom[2]}, wv[3]; rotMat(m->rot, R); mvR(R, off, wv);
    o->pos[0] = g0[0] - wv[0]; o->pos[1] = g0[1] - wv[1]; m->z = g0[2] - wv[2];
    double damp = 1 - 0.05 * h; for (int q = 0; q < 3; q++) m->bw[q] *= damp;   /* 아주 작은 감쇠 (끝없이 흔들리지 않게) */
}
/* ---- (0.9.6b) 묶음 계산 ---- */
static void m9mul(const double *A, const double *B, double *O) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) O[i * 3 + j] = A[i * 3] * B[j] + A[i * 3 + 1] * B[3 + j] + A[i * 3 + 2] * B[6 + j]; }
static void m9tmul(const double *A, const double *B, double *O) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) O[i * 3 + j] = A[i] * B[j] + A[3 + i] * B[3 + j] + A[6 + i] * B[6 + j]; }   /* Aᵀ · B */
static int m9inv(const double *A, double *O) {
    double d = A[0] * (A[4] * A[8] - A[5] * A[7]) - A[1] * (A[3] * A[8] - A[5] * A[6]) + A[2] * (A[3] * A[7] - A[4] * A[6]);
    if (!(fabs(d) > 1e-18)) { memset(O, 0, sizeof(double) * 9); return 0; }
    O[0] = (A[4] * A[8] - A[5] * A[7]) / d; O[1] = (A[2] * A[7] - A[1] * A[8]) / d; O[2] = (A[1] * A[5] - A[2] * A[4]) / d;
    O[3] = (A[5] * A[6] - A[3] * A[8]) / d; O[4] = (A[0] * A[8] - A[2] * A[6]) / d; O[5] = (A[2] * A[3] - A[0] * A[5]) / d;
    O[6] = (A[3] * A[7] - A[4] * A[6]) / d; O[7] = (A[1] * A[6] - A[0] * A[7]) / d; O[8] = (A[0] * A[4] - A[1] * A[3]) / d; return 1;
}
static void leafI(Obj *o, double ms, double *Iw) {   /* 부분 하나의 세계 관성 (자기 무게 중심 기준) */
    M3 *m = o->m3; double I[3], R[9];
    if (m->body == 2) I[0] = I[1] = I[2] = 0.4 * ms * m->brad * m->brad;
    else { double w = m->bsize[0], h = m->bsize[1], d = m->bsize[2]; I[0] = ms * (h * h + d * d) / 12; I[1] = ms * (w * w + d * d) / 12; I[2] = ms * (w * w + h * h) / 12; }
    bodyR(o, R);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Iw[i * 3 + j] = R[i * 3] * I[0] * R[j * 3] + R[i * 3 + 1] * I[1] * R[j * 3 + 1] + R[i * 3 + 2] * I[2] * R[j * 3 + 2];
}
typedef struct { double ms, gm, c[3], S[9]; int anch; } GAcc;   /* S = Σ (Iᵢ + mᵢ (cᵢ·cᵢ E − cᵢcᵢᵀ)) (원점 기준 · 뒤에 무게 중심으로 옮김) */
static void grpAcc(Obj *g, GAcc *A) {
    JGrp *G = g->m3->grp;
    for (int i = 0; i < G->n; i++) {
        Obj *c = G->ch[i]; M3 *k = c->m3; if (k->grp) { grpAcc(c, A); continue; }
        double ms = bodyMass0(k), p[3], Iw[9]; bodyCom0(c, p); leafI(c, ms, Iw);
        if (k->banch || k->bkin || !k->model) A->anch = 1;
        A->ms += ms; if (k->bgrav) A->gm += ms;
        double pp = dot3g(p, p);
        for (int a = 0; a < 3; a++) { A->c[a] += ms * p[a]; for (int b = 0; b < 3; b++) A->S[a * 3 + b] += Iw[a * 3 + b] + ms * ((a == b ? pp : 0) - p[a] * p[b]); }
    }
}
/* 질량 · 무게 중심 · 관성 · 부분의 자리 (지금 세계 자리에서) — 묶음의 돌림 (rot) 은 그대로 · 자리는 새 무게 중심으로 */
static void grpCalc(Obj *g) {
    M3 *m = g->m3; JGrp *G = m->grp; GAcc A; memset(&A, 0, sizeof A); grpAcc(g, &A);
    double C[3] = {g->pos[0], g->pos[1], m->z};
    if (A.ms > 1e-12) for (int a = 0; a < 3; a++) C[a] = A.c[a] / A.ms;
    double cc = dot3g(C, C), Iw[9], R[9];
    for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) Iw[a * 3 + b] = A.S[a * 3 + b] - A.ms * ((a == b ? cc : 0) - C[a] * C[b]);   /* 평행축 정리 (원점 → 무게 중심) */
    rotMat(m->rot, R); double T[9]; m9tmul(R, Iw, T); m9mul(T, R, G->I); m9inv(G->I, G->Il);   /* 묶음 틀: Rᵀ I R */
    G->ms = A.ms; G->gf = A.ms > 1e-12 ? A.gm / A.ms : 0; m->banch = A.anch || G->uanch;
    g->pos[0] = C[0]; g->pos[1] = C[1]; m->z = C[2];
    for (int i = 0; i < G->n; i++) {
        Obj *c = G->ch[i]; double ref[3], d[3], Rc[9];
        if (c->m3->grp) { ref[0] = c->pos[0]; ref[1] = c->pos[1]; ref[2] = c->m3->z; } else bodyC(c, ref);
        for (int a = 0; a < 3; a++) d[a] = ref[a] - C[a];
        mvRT(R, d, G->l[i]); rotMat(c->m3->rot, Rc); m9tmul(R, Rc, G->Q[i]);
    }
}
static void grpCalcUp(Obj *o) { for (Obj *p = o->m3->gpar; p; p = p->m3->gpar) grpCalc(p); }
/* 부분을 묶음의 자리 · 돌림에 맞춤 */
static void grpSync(Obj *g) {
    M3 *m = g->m3; JGrp *G = m->grp; double R[9], C[3] = {g->pos[0], g->pos[1], m->z}; rotMat(m->rot, R);
    for (int i = 0; i < G->n; i++) {
        Obj *c = G->ch[i]; M3 *k = c->m3; double w[3], Rc[9], R0[9]; mvR(R, G->l[i], w); m9mul(R, G->Q[i], Rc);
        rotMat(k->rot, R0); double df = 0; for (int q = 0; q < 9; q++) df = fmax(df, fabs(R0[q] - Rc[q]));
        if (df > 1e-12) rotEul(Rc, k->rot); else memcpy(Rc, R0, sizeof Rc);   /* 안 돌았으면 각도 표기를 그대로 (angle.X 가 바뀌지 않게) */
        double ref[3] = {C[0] + w[0], C[1] + w[1], C[2] + w[2]};
        if (k->grp) { c->pos[0] = ref[0]; c->pos[1] = ref[1]; k->z = ref[2]; grpSync(c); continue; }
        double d[3]; if (k->brot) mvR(Rc, k->boff, d); else memcpy(d, k->boff, sizeof d);
        c->pos[0] = ref[0] - d[0]; c->pos[1] = ref[1] - d[1]; k->z = ref[2] - d[2];
    }
}
static void grpSpin(Obj *g, double h) {   /* bodySpin 과 같음 · 자리 = 무게 중심이라 돌리기만 */
    M3 *m = g->m3; double w = sqrt(dot3g(m->bw, m->bw)); if (w < 1e-9) return;
    double ang = w * h, k[3] = {m->bw[0] / w, m->bw[1] / w, m->bw[2] / w}, c = cos(ang), s_ = sin(ang), t = 1 - c;
    double dR[9] = {t * k[0] * k[0] + c, t * k[0] * k[1] - s_ * k[2], t * k[0] * k[2] + s_ * k[1],
                    t * k[0] * k[1] + s_ * k[2], t * k[1] * k[1] + c, t * k[1] * k[2] - s_ * k[0],
                    t * k[0] * k[2] - s_ * k[1], t * k[1] * k[2] + s_ * k[0], t * k[2] * k[2] + c}, R[9], Rn[9];
    rotMat(m->rot, R); m9mul(dR, R, Rn); rotEul(Rn, m->rot);
    double damp = 1 - 0.05 * h; for (int q = 0; q < 3; q++) m->bw[q] *= damp;
    grpSync(g);
}
static void grpChildVel(Obj *c, double *v) { if (c->m3->gpar) { Obj *t = grpTop(c); double r[3], p[3], u[3]; if (c->m3->grp) { p[0] = c->pos[0]; p[1] = c->pos[1]; p[2] = c->m3->z; } else bodyCom0(c, p); r[0] = p[0] - t->pos[0]; r[1] = p[1] - t->pos[1]; r[2] = p[2] - t->m3->z; cross3(t->m3->bw, r, u); for (int a = 0; a < 3; a++) v[a] = t->m3->bvel[a] + u[a]; } else memcpy(v, c->m3->bvel, sizeof(double) * 3); }
/* 묶음 풀기: 부분이 그 자리의 속도 (v + ω × r) · 각속도를 이어받음 · 하위 묶음은 남음 · 위 묶음이 있으면 부분이 그 위 묶음으로 들어감 */
static void grpSplit(Obj *g) {
    M3 *m = g->m3; JGrp *G = m->grp; if (!G) return; Obj *p = m->gpar;
    if (p) {
        JGrp *P = p->m3->grp; int at = -1; for (int i = 0; i < P->n; i++) if (P->ch[i] == g) at = i;
        if (at >= 0) {
            int nn = P->n - 1 + G->n; Obj **ch = jb_alloc(sizeof(Obj *) * (nn ? nn : 1)); int k = 0;
            for (int i = 0; i < P->n; i++) if (i != at) ch[k++] = P->ch[i];
            for (int i = 0; i < G->n; i++) { ch[k++] = G->ch[i]; G->ch[i]->m3->gpar = p; }
            free(P->ch); free(P->l); free(P->Q); P->ch = ch; P->n = nn; P->l = jb_alloc(sizeof(double) * 3 * (nn ? nn : 1)); P->Q = jb_alloc(sizeof(double) * 9 * (nn ? nn : 1));
            grpCalc(p); grpCalcUp(p);
        }
    } else {
        for (int i = 0; i < G->n; i++) {
            Obj *c = G->ch[i]; double v[3]; grpChildVel(c, v); c->m3->gpar = NULL;
            memcpy(c->m3->bvel, v, sizeof v); if (m->brot) memcpy(c->m3->bw, m->bw, sizeof v); else memset(c->m3->bw, 0, sizeof v);
            if (c->m3->grp) grpCalc(c);
        }
    }
    free(G->ch); free(G->l); free(G->Q); free(G); m->grp = NULL; m->gpar = NULL;
}
static void grpGone(Obj *o) {
    M3 *m = o->m3;
    if (m->grp) { grpSplit(o); return; }
    Obj *p = m->gpar; JGrp *P = p->m3->grp; m->gpar = NULL; if (!P) return;
    for (int i = 0; i < P->n; i++) if (P->ch[i] == o) { memmove(&P->ch[i], &P->ch[i + 1], sizeof(Obj *) * (P->n - 1 - i)); P->n--; break; }
    if (!P->n) { obj_delete(p->id); return; }   /* 빈 묶음은 지움 */
    grpCalc(p); grpCalcUp(p);
}
/* 부분의 속도를 묶음에서 (읽기 · 바람 · 액체가 밀기 전) */
static void grpVelOut(Obj **B, int nb) { for (int i = 0; i < nb; i++) if (B[i]->m3->gpar) { M3 *t = dm(B[i]); grpChildVel(B[i], B[i]->m3->bvel); memcpy(B[i]->m3->bw, t->bw, sizeof t->bw); } }
/* 바람 · 액체 · 기체가 부분에 준 속도 변화를 묶음으로 (운동량: mᵢ Δvᵢ / M · 각운동량은 근사로 뺌) */
static double *grpSnap(Obj **B, int nb) { double *s = NULL; for (int i = 0; i < nb; i++) if (B[i]->m3->gpar) { if (!s) s = jb_alloc(sizeof(double) * 3 * nb); memcpy(s + 3 * i, B[i]->m3->bvel, sizeof(double) * 3); } return s; }
static void grpTake(Obj **B, int nb, double *s) {
    if (!s) return;
    for (int i = 0; i < nb; i++) if (B[i]->m3->gpar) { Obj *t = grpTop(B[i]); double im = bodyInvM(t); if (im <= 0) continue; double f = bodyMass0(B[i]->m3) * im; for (int a = 0; a < 3; a++) t->m3->bvel[a] += (B[i]->m3->bvel[a] - s[3 * i + a]) * f; }
    free(s);
}
static void grpFric(Obj *g, double f) { JGrp *G = g->m3->grp; for (int i = 0; i < G->n; i++) { M3 *k = G->ch[i]->m3; if (k->grp) grpFric(G->ch[i], f); else { k->bfric = f; k->bfricSet = 1; } } }
static Obj *grpMake(Node *c, const char *gid, Obj **ch, int n) {
    camName(gid, c);
    Obj *g = obj_new(gid, OK_M3D); g->m3 = jb_calloc(sizeof(M3)); g->scale[0] = g->scale[1] = 1; g->m3->sz = 1;
    M3 *m = g->m3; m->body = 3; m->brot = JOOK_ROT; m->bgrav = 1;
    JGrp *G = jb_calloc(sizeof(JGrp)); G->n = n; G->ch = ch; G->l = jb_alloc(sizeof(double) * 3 * n); G->Q = jb_alloc(sizeof(double) * 9 * n); m->grp = G;
    /* 운동량 보존: 묶기 전 부분들의 운동량 · 각운동량 (무게 중심 기준) */
    double P[3] = {0, 0, 0}, L[3] = {0, 0, 0}, M = 0;
    for (int i = 0; i < n; i++) { ch[i]->m3->gpar = g; }
    g->pos[0] = g->pos[1] = m->z = 0; grpCalc(g);
    for (int i = 0; i < n; i++) {
        Obj *k = ch[i]; M3 *q = k->m3; double ms, p[3], Iw[9];
        if (q->grp) { ms = q->grp->ms; p[0] = k->pos[0]; p[1] = k->pos[1]; p[2] = q->z; double R[9], T[9]; rotMat(q->rot, R); m9mul(R, q->grp->I, T); for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) Iw[a * 3 + b] = T[a * 3] * R[b * 3] + T[a * 3 + 1] * R[b * 3 + 1] + T[a * 3 + 2] * R[b * 3 + 2]; }
        else { ms = bodyMass0(q); bodyCom0(k, p); leafI(k, ms, Iw); }
        double r[3] = {p[0] - g->pos[0], p[1] - g->pos[1], p[2] - m->z}, mv[3] = {ms * q->bvel[0], ms * q->bvel[1], ms * q->bvel[2]}, x[3], iw[3]; cross3(r, mv, x); mvR(Iw, q->bw, iw);
        for (int a = 0; a < 3; a++) { P[a] += mv[a]; L[a] += x[a] + (q->brot ? iw[a] : 0); } M += ms;
        memset(q->bw, 0, sizeof q->bw);
    }
    if (!m->banch && M > 1e-12) {
        for (int a = 0; a < 3; a++) m->bvel[a] = P[a] / M;
        if (m->brot) { double Iwi[9], w[3]; bodyIinv(g, 1 / M, NULL, Iwi); mvR(Iwi, L, w); memcpy(m->bw, w, sizeof w); }   /* ω = I⁻¹ L */
    }
    obj_set(g); born(g, c);
    if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
    grpVelOut(ch, n); redraw(); return g;
}
/* (0.10.1) 폴리곤 몸 붙이기 — type 0 = 뗌 · 1 = 상자/공 하나 · 2 = 여러 개 · 3 = 볼록 껍질 · 4 = 삼각형 그대로 (Terra 콜라이더 종류와 같은 번호) */
void gfx_poly_set(Obj *o, int type) {
    M3 *m = o->m3; if (!m) return;
    if (m->body == 4) { jp_free(m->poly); m->poly = NULL; m->body = 0; m->banch = 0; }
    if (type <= 0 || !m->model) return;
    const Model3 *cm = m->model->col ? m->model->col : m->model;   /* 현실적인 나무 = 줄기만 */
    m->poly = type == 4 ? jp_new_mesh(cm) : type == 3 ? jp_new_hull(cm, 64) : jp_new_parts(cm, type == 2);
    m->body = 4; m->banch = 1; m->btrig = 0; m->bvel[0] = m->bvel[1] = m->bvel[2] = 0; m->boff[0] = m->boff[1] = m->boff[2] = 0;
    polyUpd(o); for (int q = 0; q < 3; q++) m->bsize[q] = m->poly->hi[q] - m->poly->lo[q];
    if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
}
static int bodyOverlapAABB(Obj *a, Obj *b) {   /* 트리거 판정 (둘레 상자끼리) */
    double ca[3], cb[3]; bodyC(a, ca); bodyC(b, cb);
    for (int q = 0; q < 3; q++) { double ha = a->m3->body == 2 ? a->m3->brad : a->m3->bsize[q] / 2, hb = b->m3->body == 2 ? b->m3->brad : b->m3->bsize[q] / 2; if (fabs(cb[q] - ca[q]) > ha + hb) return 0; }
    return 1;
}

/* ---- (0.10.2) 입자 · 콜라이더 (setParticle 의 interferedWithCollider) ----
 * 3D: jook 몸 (상자 1 · 공 2 · 폴리곤 4 = 감싸는 상자) + Terra 지형 · 2D: colliders 사각형 (돌린 각도 포함)
 * 이번 프레임에 지나간 선분 (p − v·dt → p) 으로 검사 — 빠른 불티가 얇은 바닥을 뚫지 않게
 * 닿으면 그 면 바로 밖으로 놓고, 면 방향 속도는 0.35 로 튕기고 옆 속도는 0.6 (마찰) · 입자 전체를 감싸는 상자와 닿는 물체만 봄 */
static void ptcBounce(float *v, const double *n) {
    double vn = v[0] * n[0] + v[1] * n[1] + v[2] * n[2]; if (vn >= 0) return;
    for (int k = 0; k < 3; k++) { double t = v[k] - vn * n[k]; v[k] = (float)(t * 0.6 - vn * n[k] * 0.35); }
}
/* 선분 a → b (몸 안 좌표) 과 상자 [-h, h] — 처음 닿는 t · 면 축 · 부호 (a 가 이미 안이면 가장 얕은 면) */
static int ptcSegBox(const double *a, const double *b, const double *h, double *tOut, int *axOut, double *sgOut) {
    double t0 = 0, t1 = 1; int ax = -1; double sg = 0;
    for (int k = 0; k < 3; k++) { double d = b[k] - a[k];
        if (fabs(d) < 1e-12) { if (a[k] < -h[k] || a[k] > h[k]) return 0; continue; }
        double u0 = (-h[k] - a[k]) / d, u1 = (h[k] - a[k]) / d, s = -1; if (u0 > u1) { double w = u0; u0 = u1; u1 = w; s = 1; }
        if (u0 > t0) { t0 = u0; ax = k; sg = d > 0 ? -1 : 1; (void)s; } if (u1 < t1) t1 = u1; if (t0 > t1) return 0; }
    if (ax < 0) {   /* 처음부터 안: 가장 얕은 면 밖으로 */
        double best = 1e30; for (int k = 0; k < 3; k++) { double e = h[k] - fabs(b[k]); if (e < best) { best = e; ax = k; sg = b[k] < 0 ? -1 : 1; } }
        *tOut = -1; *axOut = ax; *sgOut = sg; return 1; }
    *tOut = t0; *axOut = ax; *sgOut = sg; return 1;
}
void gfx_ptc_collide(int dim, double dt) {
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; int any = 0;
    for (int i = 0; i < nPTCL; i++) { const Ptc *q = &PTCL[i]; if (q->dim != dim || !q->col) continue; any = 1;
        for (int k = 0; k < 3; k++) { float a = q->p[k], b = q->p[k] - q->v[k] * (float)dt; float l = a < b ? a : b, u = a < b ? b : a; if (l < lo[k]) lo[k] = l; if (u > hi[k]) hi[k] = u; } }
    if (!any) return;
    static Obj **C; static int capC; int nC = 0;
    for (int j = 0; j < NORD; j++) { Obj *o = ORD[j]; if (!o || o->dead || o->off) continue;
        if (dim == 3) { M3 *m = o->m3; if (o->kind != OK_M3D || !m || !(m->body == 1 || m->body == 2 || m->body == 4) || m->btrig || m->bisTrig) continue;
            if (m->body == 4) { if (!m->poly) continue; if (m->poly->lo[0] > hi[0] || m->poly->hi[0] < lo[0] || m->poly->lo[1] > hi[1] || m->poly->hi[1] < lo[1] || m->poly->lo[2] > hi[2] || m->poly->hi[2] < lo[2]) continue; }
            else { double r = m->body == 2 ? m->brad : 0.5 * sqrt(m->bsize[0] * m->bsize[0] + m->bsize[1] * m->bsize[1] + m->bsize[2] * m->bsize[2]);
                double c[3] = {o->pos[0], o->pos[1], m->z}, rr = r + sqrt(m->boff[0] * m->boff[0] + m->boff[1] * m->boff[1] + m->boff[2] * m->boff[2]);
                if (c[0] - rr > hi[0] || c[0] + rr < lo[0] || c[1] - rr > hi[1] || c[1] + rr < lo[1] || c[2] - rr > hi[2] || c[2] + rr < lo[2]) continue; } }
        else { if (!o->hasCol || o->m3) continue; double cx = o->pos[0] + o->colOff[0], cy = o->pos[1] + o->colOff[1], rr = 0.5 * hypot(o->colSize[0], o->colSize[1]);
            if (cx - rr > hi[0] || cx + rr < lo[0] || cy - rr > hi[1] || cy + rr < lo[1]) continue; }
        if (nC == capC) { capC = capC ? capC * 2 : 64; C = realloc(C, sizeof *C * capC); } C[nC++] = o; }
    int ter = dim == 3 && nTERS > 0; if (!nC && !ter) return;
    for (int i = 0; i < nPTCL; i++) { Ptc *q = &PTCL[i]; if (q->dim != dim || !q->col) continue; float *p = q->p, *v = q->v;
        double pa[3] = {p[0] - v[0] * dt, p[1] - v[1] * dt, p[2] - v[2] * dt};   /* 이번 프레임 시작 위치 */
        for (int j = 0; j < nC; j++) { Obj *o = C[j]; M3 *m = o->m3;
            if (dim == 3 && m->body == 2) { double c[3] = {o->pos[0] + m->boff[0], o->pos[1] + m->boff[1], m->z + m->boff[2]}, d[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]}, L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                if (L >= m->brad || L < 1e-9) continue; double n[3] = {d[0] / L, d[1] / L, d[2] / L}; for (int k = 0; k < 3; k++) p[k] = (float)(c[k] + n[k] * (m->brad + 1e-4)); ptcBounce(v, n); continue; }
            double R[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, ctr[3], hs[3];
            if (dim == 2) { double a = o->angle * 0.017453292519943295, cs = cos(a), sn = sin(a); R[0] = cs; R[1] = -sn; R[3] = sn; R[4] = cs;
                ctr[0] = o->pos[0] + o->colOff[0]; ctr[1] = o->pos[1] + o->colOff[1]; ctr[2] = 0; hs[0] = fabs(o->colSize[0]) / 2; hs[1] = fabs(o->colSize[1]) / 2; hs[2] = 1e9; }
            else if (m->body == 4) { for (int k = 0; k < 3; k++) { ctr[k] = (m->poly->lo[k] + m->poly->hi[k]) / 2; hs[k] = (m->poly->hi[k] - m->poly->lo[k]) / 2; } }
            else { rotMat(m->rot, R); double w[3]; mvR(R, m->boff, w); ctr[0] = o->pos[0] + w[0]; ctr[1] = o->pos[1] + w[1]; ctr[2] = m->z + w[2]; for (int k = 0; k < 3; k++) hs[k] = fabs(m->bsize[k]) / 2; }
            double la[3], lb[3], da[3] = {pa[0] - ctr[0], pa[1] - ctr[1], pa[2] - ctr[2]}, db[3] = {p[0] - ctr[0], p[1] - ctr[1], p[2] - ctr[2]};
            for (int k = 0; k < 3; k++) { la[k] = R[k] * da[0] + R[3 + k] * da[1] + R[6 + k] * da[2]; lb[k] = R[k] * db[0] + R[3 + k] * db[1] + R[6 + k] * db[2]; }   /* Rᵀ · d */
            double t; int ax; double sg; if (!ptcSegBox(la, lb, hs, &t, &ax, &sg)) continue;
            double hp[3]; if (t < 0) memcpy(hp, lb, sizeof hp); else for (int k = 0; k < 3; k++) hp[k] = la[k] + (lb[k] - la[k]) * t;
            hp[ax] = sg * (hs[ax] + 1e-4);   /* 면 바로 밖 */
            double w[3]; mvR(R, hp, w); for (int k = 0; k < 3; k++) { p[k] = (float)(ctr[k] + w[k]); pa[k] = p[k]; }
            double n[3] = {R[ax] * sg, R[3 + ax] * sg, R[6 + ax] * sg}; ptcBounce(v, n); }
        if (ter) for (int t = 0; t < nTERS; t++) { double y, n[3]; if (!ter_at(TERS[t], p[0], p[2], &y, n)) continue; if (p[1] >= y) continue;
            double L = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (L < 1e-9) { n[0] = n[2] = 0; n[1] = 1; L = 1; } for (int k = 0; k < 3; k++) n[k] /= L;
            p[1] = (float)y; ptcBounce(v, n); }
    }
}
