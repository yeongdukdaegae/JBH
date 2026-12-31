/* g14b_pose.c — 키프레임: 뼈 자세 계산
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static int kRigHas(KRig *G, const char *anim) {
    for (int i = 0; i < G->nanims; i++)
        if (G->anims[i] == anim) return 1;
    return 0;
}

static void kRigAdd(KRig *G, const char *anim) {
    if (kRigHas(G, anim)) return;
    G->anims = jb_realloc(G->anims, sizeof(char *) * (G->nanims + 1));
    G->anims[G->nanims++] = anim;
}

static double kPointMs(KAnim *A, const char *p) {
    for (int i = 0; i < A->np; i++)
        if (A->pid[i] == p) return A->pms[i];
    return NAN;
}

static double kAnimMax(KAnim *A) {
    double m = 0;
    for (int i = 0; i < A->np; i++) m = fmax(m, A->pms[i]);
    return m;
}

typedef struct {
    double A[9], t[3], Rot[9], f[3], piv[3];
    int on;
} KT;

static double kEaseK(int e, double k) { return e > 0 && k > 0 && k < 1 ? jb_ease(e, k) : k; }

/* 한 파트의 값 (type ty) 을 시각 t 에서: 처음 구간 전 = base · 구간 안 = 보간 · 구간 뒤 · 사이 = 마지막 끝값 */
static int kTrackVal(KAnim *A, const char *part, int ty, double t, double *v, int dim) {
    int got = 0;
    double best = -1e300;
    for (int i = 0; i < A->ntr; i++) {
        KTrack *T = &A->tr[i];
        if (T->part != part || T->ty != ty) continue;
        double t1 = fmin(T->t1, T->t2), t2 = fmax(T->t1, T->t2);
        if (t < t1 || t1 < best) continue; /* 시작이 가장 늦은 (지금보다 앞선) 구간 */
        best = t1;
        got = 1;
        double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1;
        if (k > 1) k = 1;
        k = kEaseK(T->ease, k);
        for (int q = 0; q < dim; q++) v[q] = T->a[q] + (T->b[q] - T->a[q]) * k;
    }
    return got;
}

/* ---- 모션 클리닝: kef.setClearMotion("애님") — 재생할 때 채널 값 (위치 · 회전 각 · 크기 · 피벗) 을 시간 창 (±KCLR
 *   ms · 이항 7 점 ≈ 가우스 σ 49 ms) 으로 평균
 *   키에서 꺾이는 빠르기 · 끊기는 이음새 · 짧은 떨림이 부드러워짐 · 처음 (0) 과 끝 (마지막 포인트) 에서는 창이 줄어
 *     처음 · 끝 자세는 그대로 · 원본 키는 바뀌지 않음 (offClearMotion 으로 돌아감) */
#define KCLR 120.0
static const double KCW[7] = {1, 6, 15, 20, 15, 6, 1};

static double kClR(KAnim *A, double t) {
    if (!(A->clean > 0)) return 0;
    double mx = kAnimMax(A);
    return fmin(A->clean, fmin(t, mx - t));
}

static int kTrackValC(KAnim *A, const char *part, int ty, double t, double *v, int dim) {
    double r = kClR(A, t);
    if (!(r > 1e-6)) return kTrackVal(A, part, ty, t, v, dim);
    double base[3], acc[3] = {0, 0, 0};
    int got = 0;
    memcpy(base, v, sizeof(double) * dim);
    for (int k = 0; k < 7; k++) {
        double tmp[3];
        memcpy(tmp, base, sizeof(double) * dim);
        got |= kTrackVal(A, part, ty, t + (k - 3) * r / 3, tmp, dim);
        for (int q = 0; q < dim; q++) acc[q] += KCW[k] * tmp[q];
    }
    if (got)
        for (int q = 0; q < dim; q++) v[q] = acc[q] / 64;
    return got;
}

static void kAxisVec(KRig *G, const char *ax, double *v) {
    v[0] = v[1] = v[2] = 0;
    if (!G->d3) {
        v[2] = 1;
        return;
    }
    if (!strcmp(ax, "X") || !strcmp(ax, "x")) v[0] = 1;
    else if (!strcmp(ax, "Y") || !strcmp(ax, "y")) v[1] = 1;
    else if (!strcmp(ax, "Z") || !strcmp(ax, "z")) v[2] = 1;
    else {
        const double *w = kVecOf(ax);
        if (w) memcpy(v, w, sizeof(double) * 3);
    }
}

/* 그 축의 절대 각 — 시작 순으로: 각 구간의 시작각 = 같은 축의 앞 구간 끝각 (없으면 0) */
static double kAxAng(KAnim *A, const char *part, const char *axis, double t) {
    /* zl = 바로 앞이 길이 0 구간 (시작 각만 정함) → 같은 때 시작하는 구간을 이어서 */
    double ang = 0, prevEnd = 0, best = -1e300;
    int zl = 0;
    for (int pass = 0; pass < A->ntr; pass++) {
        KTrack *nx = NULL;
        double nt = 1e300;
        for (int i = 0; i < A->ntr; i++) {
            KTrack *T = &A->tr[i];
            if (T->part != part || T->ty != 2 || T->axis != axis) continue;
            double t1 = fmin(T->t1, T->t2), len = fabs(T->t2 - T->t1);
            if ((t1 > best || (zl && t1 == best && len > 0)) &&
                (t1 < nt || (t1 == nt && len == 0 && nx && nx->t1 != nx->t2))) {
                nt = t1;
                nx = T;
            }
        }
        if (!nx) break;
        best = nt;
        zl = nx->t1 == nx->t2;
        double t1 = fmin(nx->t1, nx->t2), t2 = fmax(nx->t1, nx->t2);
        if (t < t1) break;
        double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1;
        if (k > 1) k = 1;
        k = kEaseK(nx->ease, k);
        ang = prevEnd + (nx->ang - prevEnd) * k;
        prevEnd = nx->ang;
    }
    return ang;
}

static double kAxAngC(KAnim *A, const char *part, const char *axis, double t) {
    double r = kClR(A, t);
    if (!(r > 1e-6)) return kAxAng(A, part, axis, t);
    double acc = 0;
    for (int k = 0; k < 7; k++) acc += KCW[k] * kAxAng(A, part, axis, t + (k - 3) * r / 3);
    return acc / 64;
}

/* 축마다 (처음 나온 차례) 절대 각 보간 → 곱 */
static void kRotAt(KRig *G, KAnim *A, const char *part, double t, double *R) {
    memcpy(R, KI9, sizeof KI9);
    const char *axes[16];
    int na = 0;
    for (int i = 0; i < A->ntr && na < 16; i++) {
        KTrack *T = &A->tr[i];
        if (T->part != part || T->ty != 2) continue;
        int f = 0;
        for (int j = 0; j < na; j++)
            if (axes[j] == T->axis) f = 1;
        if (!f) axes[na++] = T->axis;
    }
    for (int j = 0; j < na; j++) {
        double ang = kAxAngC(A, part, axes[j], t), ax[3], Rj[9], T9[9];
        kAxisVec(G, axes[j], ax);
        kAxR(ax, ang, Rj);
        m9mul(Rj, R, T9);
        memcpy(R, T9, sizeof T9);
    }
}

static int kHasTrack(KAnim *A, const char *part) {
    for (int i = 0; i < A->ntr; i++)
        if (A->tr[i].part == part) return 1;
    return 0;
}

static void kOwnT(KRig *G, KAnim *A, const char *part, double t, KT *T) {
    KPart *P = kPartOf(G, part);
    memset(T, 0, sizeof *T);
    memcpy(T->A, KI9, sizeof KI9);
    memcpy(T->Rot, KI9, sizeof KI9);
    T->f[0] = T->f[1] = T->f[2] = 1;
    if (!P) return;
    double piv[3];
    memcpy(piv, P->pivDef, sizeof piv);
    double p[3];
    memcpy(p, P->o0, sizeof p);
    double sc[3] = {1, 1, 1};
    if (A) {
        kTrackValC(A, part, 4, t, piv, 3);
        kTrackValC(A, part, 1, t, p, 3);
        if (kTrackValC(A, part, 3, t, sc, 3)) {
            Obj *o = kPartObj(part);
            if (o && !P->isGrp) {
                double s0[3] = {o->scale[0], o->scale[1], o->m3 ? o->m3->sz : 1};
                KLeaf *L = &G->L[P->li[0]];
                memcpy(s0, L->s0, sizeof s0);
                for (int q = 0; q < 3; q++) sc[q] = fabs(s0[q]) > 1e-12 ? sc[q] / s0[q] : 1;
            }
        }
        kRotAt(G, A, part, t, T->Rot);
    }
    if (!G->d3) p[2] = P->o0[2];
    double pw[3];
    mvR(P->G0, piv, pw);
    for (int q = 0; q < 3; q++) T->piv[q] = P->o0[q] + pw[q];
    double D[9] = {sc[0], 0, 0, 0, sc[1], 0, 0, 0, sc[2]}, X[9], S[9];
    m9mul(P->G0, D, X);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            S[i * 3 + j] = X[i * 3] * P->G0[j * 3] + X[i * 3 + 1] * P->G0[j * 3 + 1] + X[i * 3 + 2] * P->G0[j * 3 + 2];
    m9mul(T->Rot, S, T->A);
    double Ap[3];
    mvR(T->A, T->piv, Ap);
    for (int q = 0; q < 3; q++) T->t[q] = -Ap[q] + T->piv[q] + (p[q] - P->o0[q]);
    memcpy(T->f, sc, sizeof sc);
    T->on = 1;
}

/* ---- 뼈 = 계층: 코드로 부모 파트를 옮기거나 돌리면 뼈 자식이 (강도만큼) 관절 둘레로 따라옴 · 묶음이면 안의 것 전부 ---- */
static int kBoneKids(Obj *o) {
    if (!o || !nKBN) return 0;
    for (int b = 0; b < nKBN; b++)
        if (KBN[b].k > 0 && kPartObj(KBN[b].a) == o) return 1;
    return 0;
}

/* c (묶음이면 안의 것 전부) 를 J 둘레로 Rk 만큼 돌리고 dJ 만큼 옮김 */
static void kXfLeaf(Obj *c, const double *Rk, const double *J, const double *dJ) {
    if (!c || !c->m3) return;
    if (c->m3->grp) {
        for (int i = 0; i < c->m3->grp->n; i++) kXfLeaf(c->m3->grp->ch[i], Rk, J, dJ);
        return;
    }
    double x[3] = {c->pos[0] - J[0], c->pos[1] - J[1], c->m3->z - J[2]}, y[3], R0[9], R1[9];
    mvR(Rk, x, y);
    c->pos[0] = J[0] + y[0] + dJ[0];
    c->pos[1] = J[1] + y[1] + dJ[1];
    c->m3->z = J[2] + y[2] + dJ[2];
    rotMat(c->m3->rot, R0);
    m9mul(Rk, R0, R1);
    rotEul(R1, c->m3->rot);
}

static void kBoneFollow(Obj *o, const double *p0, const double *r0, int depth) {
    if (depth > 32) return;
    double R0[9], R1[9], R0T[9], Rd[9],
        loc[3] = {o->m3->boff[0] + o->m3->bcom[0], o->m3->boff[1] + o->m3->bcom[1], o->m3->boff[2] + o->m3->bcom[2]},
        w0[3], J0[3], J1[3], d[3], e[3];
    rotMat(r0, R0);
    rotMat(o->m3->rot, R1);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) R0T[i * 3 + j] = R0[j * 3 + i];
    m9mul(R1, R0T, Rd);
    mvR(R0, loc, w0);
    for (int q = 0; q < 3; q++) J0[q] = p0[q] + w0[q]; /* 부모 피벗 (관절) 의 옛 자리 → 새 자리 */
    double p1[3] = {o->pos[0], o->pos[1], o->m3->z};
    for (int q = 0; q < 3; q++) d[q] = J0[q] - p0[q];
    mvR(Rd, d, e);
    for (int q = 0; q < 3; q++) J1[q] = p1[q] + e[q];
    for (int b = 0; b < nKBN; b++) {
        if (KBN[b].k <= 0 || kPartObj(KBN[b].a) != o) continue;
        Obj *c = kPartObj(KBN[b].b);
        if (!c || c == o || !c->m3) continue;
        double k = fmin(KBN[b].k, 1), Rk[9], dJ[3];
        kRotPow(Rd, k, Rk);
        for (int q = 0; q < 3; q++) dJ[q] = k * (J1[q] - J0[q]);
        double cp0[3] = {c->pos[0], c->pos[1], c->m3->z}, cr0[3];
        memcpy(cr0, c->m3->rot, sizeof cr0);
        kXfLeaf(c, Rk, J0, dJ);
        if (c->m3->grp) grpCalc(c);
        grpCalcUp(c->m3->grp ? c : c);
        if (kBoneKids(c)) kBoneFollow(c, cp0, cr0, depth + 1);
    }
}

static int emuUnder(Obj *o, Obj *top) {
    for (; o; o = o->m3 ? o->m3->gpar : NULL)
        if (o == top) return 1;
    return 0;
}

static void emuBones(Obj *top, char *out, int cap, int *L) {
    for (int b = 0; b < nKBN && *L < cap - 300; b++) {
        Obj *a = kPartObj(KBN[b].a), *c = kPartObj(KBN[b].b);
        if (!a || !c || !emuUnder(a, top) || !emuUnder(c, top)) continue;
        *L += snprintf(out + *L, cap - *L, "\nbone\t%s\t%s\t%g", KBN[b].a, KBN[b].b, KBN[b].k);
    }
}

static const char *kBoneParent(const char *child, double *k) {
    for (int i = 0; i < nKBN; i++)
        if (KBN[i].b == child) {
            *k = KBN[i].k;
            return KBN[i].a;
        }
    return NULL;
}

static void kCompose(const KT *P, double k, const double *J, KT *C) { /* C = P^k ∘ C (뼈: 관절 J 기준) */
    double Rk[9], TJ[3], tk[3];
    kRotPow(P->Rot, k, Rk);
    mvR(P->A, J, TJ);
    double tg[3];
    for (int q = 0; q < 3; q++) tg[q] = J[q] + k * (TJ[q] + P->t[q] - J[q]);
    double RJ[3];
    mvR(Rk, J, RJ);
    for (int q = 0; q < 3; q++) tk[q] = tg[q] - RJ[q];
    double A2[9], R2[9], t2[3];
    m9mul(Rk, C->A, A2);
    m9mul(Rk, C->Rot, R2);
    mvR(Rk, C->t, t2);
    memcpy(C->A, A2, sizeof A2);
    memcpy(C->Rot, R2, sizeof R2);
    for (int q = 0; q < 3; q++) C->t[q] = t2[q] + tk[q];
}

/* 한 애니메이션의 시각 (파트마다 pt) 에서 잎 (부분) 의 쉼 틀 자리 · 돌림 · 크기를 cb 로 */
typedef void (*KLeafCB)(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud);
static void kWriteCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud);
static void kDragWak(KRig *G, const char **parts, const KT *T, int np);

static void kEval(KRig *G, KAnim *A, const char **up, const double *pt, int nup, KLeafCB cb, void *ud) {
    const char *parts[128];
    double tt[128];
    int np = 0;
    for (int i = 0; i < nup && np < 128; i++) {
        parts[np] = up[i];
        tt[np++] = pt[i];
    }
    for (int grow = 1; grow && np < 128;) { /* 뼈로 이어진 자식 (트랙이 없어도) */
        grow = 0;
        for (int b = 0; b < nKBN && np < 128; b++) {
            int ha = -1, hb = 0;
            for (int i = 0; i < np; i++) {
                if (parts[i] == KBN[b].a) ha = i;
                if (parts[i] == KBN[b].b) hb = 1;
            }
            if (ha >= 0 && !hb) {
                parts[np] = KBN[b].b;
                tt[np++] = tt[ha];
                grow = 1;
            }
        }
    }
    KT T[128];
    for (int i = 0; i < np; i++) kOwnT(G, kHasTrack(A, parts[i]) ? A : NULL, parts[i], tt[i], &T[i]);
    int depth[128];
    for (int i = 0; i < np; i++) {
        depth[i] = 0;
        const char *c = parts[i];
        double k;
        for (int g = 0; g < 32 && (c = kBoneParent(c, &k)); g++) depth[i]++;
    }
    for (int d = 1; d < 32; d++)
        for (int i = 0; i < np; i++)
            if (depth[i] == d) {
                double k = 0;
                const char *pa = kBoneParent(parts[i], &k);
                int pi = -1;
                for (int j = 0; j < np; j++)
                    if (parts[j] == pa) pi = j;
                if (pi >= 0 && T[pi].on && k > 0) {
                    kCompose(&T[pi], fmin(k, 1), T[i].piv, &T[i]);
                    T[i].on = 1;
                }
            }
    for (int i = 0; i < np; i++) {
        KPart *P = kPartOf(G, parts[i]);
        if (!P || !T[i].on) continue;
        for (int j = 0; j < P->nli; j++) {
            KLeaf *L = &G->L[P->li[j]];
            double c[3], Q[9], s[3];
            mvR(T[i].A, L->c0, c);
            for (int q = 0; q < 3; q++) {
                c[q] += T[i].t[q];
                s[q] = L->s0[q] * T[i].f[q];
            }
            m9mul(T[i].Rot, L->Q0, Q);
            cb(G, P->li[j], c, Q, s, ud);
        }
    }
    if (cb == kWriteCB) kDragWak(G, parts, T, np);
}

static Obj *KTOUCH[256];
static int nKTOUCH;
static void kWriteCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud);

/* 뼈 강도 k < 1 인 자식이 가변체이면: 관절에서 부모를 다 따라갔을 자리와 실제 자리의 차이만큼 그 가변체의 wak.addBone 점을 끎
 *   (관절에 가까운 뼈일수록 많이 · 반대쪽 끝은 그대로) — 뿌리는 부모에 붙어 있고 몸은 휘어짐 */
static void kDragWak(KRig *G, const char **parts, const KT *T, int np) {
    for (int b = 0; b < nKBN; b++) {
        int pi = -1, ci = -1;
        for (int i = 0; i < np; i++) {
            if (parts[i] == KBN[b].a) pi = i;
            if (parts[i] == KBN[b].b) ci = i;
        }
        if (pi < 0 || ci < 0 || !T[pi].on || !T[ci].on) continue;
        KPart *P = kPartOf(G, KBN[b].b);
        if (!P) continue;
        double k = fmin(fmax(KBN[b].k, 0), 1), J[3], PJ[3], CJ[3], g[3], gw[3], Jw[3], Jr[3];
        memcpy(J, T[ci].piv, sizeof J);
        mvR(T[pi].A, J, PJ);
        mvR(T[ci].A, J, CJ);
        for (int q = 0; q < 3; q++) {
            PJ[q] += T[pi].t[q];
            CJ[q] += T[ci].t[q];
            g[q] = k >= 1 ? 0 : PJ[q] - CJ[q];
            Jr[q] = CJ[q] - G->P0[q];
        }
        mvR(G->Rw, g, gw);
        mvR(G->Rw, Jr, Jw);
        for (int q = 0; q < 3; q++) Jw[q] += G->P0[q] + G->tw[q];
        for (int j = 0; j < P->nli; j++) {
            Obj *o = obj_get(G->L[P->li[j]].id);
            Soft *sf = o ? o->soft : NULL;
            if (!sf || !sf->deform || sf->nb <= 0) continue;
            double R[9], p[3], d[3], gl[3], Jl[3], kk[3], sc[3] = {o->scale[0], o->scale[1], o->m3 ? o->m3->sz : 1},
                                                          L = 0;
            if (o->m3) rotMat(o->m3->rot, R);
            else kRz(o->angle, R);
            kObjP(o, p);
            for (int q = 0; q < 3; q++) d[q] = Jw[q] - p[q];
            mvRT(R, d, Jl);
            mvRT(R, gw, gl);
            boneScale(o, kk);
            for (int a = 0; a < sf->dim; a++) L = fmax(L, fabs(sc[a]));
            for (int bb = 0; bb < sf->nb; bb++) {
                double bp[3] = {0, 0, 0}, dd = 0;
                for (int a = 0; a < sf->dim; a++) {
                    double sa = fabs(sc[a]) > 1e-9 ? sc[a] : 1;
                    bp[a] =
                        sf->dim == 3 ? (sf->bq[bb][a] * sf->ext[a] + sf->lo[a]) * sa : (sf->bq[bb][a] - 0.5) / kk[a];
                    dd += (bp[a] - Jl[a]) * (bp[a] - Jl[a]);
                }
                double w = L > 0 ? fmax(0, 1 - sqrt(dd) / L) : 0;
                for (int a = 0; a < sf->dim; a++) sf->brr[bb][a] = (float)(w * gl[a] * kk[a]);
            }
            sf->shaped = 1;
            sf->idle = 0;
        }
    }
}

static void kWriteCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud) {
    (void)ud;
    Obj *o = obj_get(G->L[li].id);
    if (!o) return;
    double cw[3], Qw[9], d[3];
    for (int q = 0; q < 3; q++) d[q] = c[q] - G->P0[q];
    mvR(G->Rw, d, cw);
    for (int q = 0; q < 3; q++) cw[q] += G->P0[q] + G->tw[q];
    m9mul(G->Rw, Q, Qw);
    kSet(o, cw, Qw, s);
    if (nKTOUCH < 256) KTOUCH[nKTOUCH++] = o;
}

typedef struct {
    KPose *P;
} KPoseUD;

static void kPoseCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud) {
    (void)G;
    KPose *P = ((KPoseUD *)ud)->P;
    int k = -1;
    for (int i = 0; i < P->n; i++)
        if (P->li[i] == li) k = i;
    if (k < 0) {
        k = P->n++;
        P->li = jb_realloc(P->li, sizeof(int) * P->n);
        P->c = jb_realloc(P->c, sizeof(*P->c) * P->n);
        P->Q = jb_realloc(P->Q, sizeof(*P->Q) * P->n);
        P->s = jb_realloc(P->s, sizeof(*P->s) * P->n);
        P->li[k] = li;
    }
    memcpy(P->c[k], c, sizeof(double) * 3);
    memcpy(P->Q[k], Q, sizeof(double) * 9);
    memcpy(P->s[k], s, sizeof(double) * 3);
}

static void kInstParts(KInst *I) {
    KAnim *A = I->A;
    I->nup = 0;
    for (int i = 0; i < A->ntr; i++) {
        int f = 0;
        for (int j = 0; j < I->nup; j++)
            if (I->up[j] == A->tr[i].part) f = 1;
        if (!f) {
            I->up = jb_realloc(I->up, sizeof(char *) * (I->nup + 1));
            I->pt = jb_realloc(I->pt, sizeof(double) * (I->nup + 1));
            I->up[I->nup] = A->tr[i].part;
            I->pt[I->nup++] = I->t;
        }
    }
}

static void kRigFollow(KRig *G) { /* 물리 · 코드로 움직인 만큼 쉼 틀을 옮김 */
    Obj *o = obj_get(G->id);
    if (!o) return;
    double Pc[3], Rc[9], Rd[9], x[3], y[3];
    kObjP(o, Pc);
    if (o->m3) rotMat(o->m3->rot, Rc);
    else kRz(o->angle, Rc);
    m9mul(Rc,
          (double[9]){G->lastR[0], G->lastR[3], G->lastR[6], G->lastR[1], G->lastR[4], G->lastR[7], G->lastR[2],
                      G->lastR[5], G->lastR[8]},
          Rd);
    double R2[9];
    m9mul(Rd, G->Rw, R2);
    memcpy(G->Rw, R2, sizeof R2);
    for (int q = 0; q < 3; q++) x[q] = G->P0[q] + G->tw[q] - G->lastP[q];
    mvR(Rd, x, y);
    for (int q = 0; q < 3; q++) G->tw[q] = y[q] + Pc[q] - G->P0[q];
}

static void kRigMark(KRig *G) {
    Obj *o = obj_get(G->id);
    if (!o) return;
    kObjP(o, G->lastP);
    if (o->m3) rotMat(o->m3->rot, G->lastR);
    else kRz(o->angle, G->lastR);
}

static void kRegroup(void) { /* 움직인 부분이 든 묶음을 아래부터 다시 셈 (무게 중심 · 부분 자리) */
    Obj *gs[256];
    int dep[256], ng = 0;
    for (int i = 0; i < nKTOUCH; i++)
        for (Obj *p = KTOUCH[i]->m3 ? KTOUCH[i]->m3->gpar : NULL; p; p = p->m3->gpar) {
            int f = 0;
            for (int j = 0; j < ng; j++)
                if (gs[j] == p) f = 1;
            if (!f && ng < 256) {
                int d = 0;
                for (Obj *q = p->m3->gpar; q; q = q->m3->gpar) d++;
                gs[ng] = p;
                dep[ng++] = d;
            }
        }
    for (int d = 32; d >= 0; d--)
        for (int j = 0; j < ng; j++)
            if (dep[j] == d) grpCalc(gs[j]);
}

static void kAnchorSoft(KRig *G, KAnim *A) { /* setAnimAnchor: 그 파트는 가변체 출렁임을 받지 않음 */
    if (!A || !A->anchor) return;
    KPart *P = kPartOf(G, A->anchor);
    if (!P) return;
    for (int j = 0; j < P->nli; j++) {
        Obj *o = obj_get(G->L[P->li[j]].id);
        Soft *s = o ? o->soft : NULL;
        if (s && s->u && s->v) {
            memset(s->u, 0, sizeof(float) * 3 * s->nn);
            memset(s->v, 0, sizeof(float) * 3 * s->nn);
        }
    }
}

/* 파트가 glTF 뼈: 1 = 옮긴 만큼 · 2 = 관절 둘레로 돌린 각 · 3 = 배율 · 5 = 끝이 갈 자리 (IK) (모두 모델 축 · 지금
 * 동작 위에 얹음) */
static void kSkelStep(KRig *G, KAnim *A, const char *part, double t) {
    int nd = -1;
    Obj *o = kPartObj(part) ? NULL : skPart(part, &nd);
    if (!o) return;
    /* copyAnimTo: 같은 이름의 뼈 */
    if (o->id != G->id) {
        char b[256];
        snprintf(b, sizeof b, "%s%s", G->id, strrchr(part, '.'));
        o = skPart(b, &nd);
    }
    if (!o || nd < 0) return;
    double R[9], p[3] = {0, 0, 0}, s[3] = {1, 1, 1}, ik[3] = {0, 0, 0};
    kRotAt(G, A, part, t, R);
    kTrackValC(A, part, 1, t, p, 3);
    kTrackValC(A, part, 3, t, s, 3);
    int gi = kTrackValC(A, part, 5, t, ik, 3);
    skKefSet(o, nd, R, p, s, gi ? ik : NULL);
}

static void kAnimStep(double now, double dt) {
    (void)now;
    if (!nKIN) return;
    for (int g = 0; g < nKRG; g++) {
        int on = 0;
        for (int i = 0; i < nKIN; i++)
            if (KIN[i].alive && KIN[i].rig == KRG[g]) on = 1;
        if (on) kRigFollow(KRG[g]);
    }
    nKTOUCH = 0;
    for (int i = 0; i < nKIN; i++)
        if (KIN[i].alive && !KIN[i].to) skKefClear(obj_get(KIN[i].rig->id));
    for (int i = 0; i < nKIN; i++) {
        KInst *I = &KIN[i];
        if (!I->alive) continue;
        KRig *G = I->rig;
        if (I->to) { /* loadPose: 지금 → 포즈 */
            double k = I->pms > 0 ? (now - I->pt0) / I->pms : 1;
            if (k > 1) k = 1;
            for (int j = 0; j < I->to->n; j++) {
                double c[3], Q[9], s[3], Rd[9], Rk[9];
                for (int q = 0; q < 3; q++) {
                    c[q] = I->fc[j][q] + (I->to->c[j][q] - I->fc[j][q]) * k;
                    s[q] = I->fs[j][q] + (I->to->s[j][q] - I->fs[j][q]) * k;
                }
                double FT[9] = {I->fQ[j][0], I->fQ[j][3], I->fQ[j][6], I->fQ[j][1], I->fQ[j][4],
                                I->fQ[j][7], I->fQ[j][2], I->fQ[j][5], I->fQ[j][8]};
                m9mul(I->to->Q[j], FT, Rd);
                kRotPow(Rd, k, Rk);
                m9mul(Rk, I->fQ[j], Q);
                kWriteCB(G, I->to->li[j], c, Q, s, NULL);
            }
            if (k >= 1) I->alive = 0;
            continue;
        }
        /* KAN 이 늘면 (realloc) 옛 주소가 무효 → id 로 다시 */
        if (I->aid) I->A = kAnimOf(I->aid);
        KAnim *A = I->A;
        if (!A) {
            I->alive = 0;
            continue;
        }
        double mx = kAnimMax(A), t0 = I->t, sp = A->speed;
        I->t += dt * sp;
        if (I->t < 0) I->t = 0;
        if (I->t > mx) I->t = mx;
        for (int j = 0; j < I->nup; j++) {
            I->pt[j] += dt * sp * kPartSpeed(I->up[j]);
            if (I->pt[j] < 0) I->pt[j] = 0;
            if (I->pt[j] > mx) I->pt[j] = mx;
        }
        for (int p = 0; p < A->np; p++) {
            double m = A->pms[p];
            if ((I->t > t0 && m > t0 && m <= I->t) || (I->t < t0 && m < t0 && m >= I->t)) kefEmit(G->id, A->pid[p]);
        }
        for (int j = 0; j < I->nup; j++) kSkelStep(G, A, I->up[j], I->pt[j]);
        kEval(G, A, I->up, I->pt, I->nup, kWriteCB, NULL);
        kAnchorSoft(G, A);
    }
    kRegroup();
    for (int g = 0; g < nKRG; g++) kRigMark(KRG[g]);
    int w = 0;
    for (int i = 0; i < nKIN; i++)
        if (KIN[i].alive) KIN[w++] = KIN[i];
    nKIN = w;
    if (nKTOUCH) redraw();
}
