/* gfx/g04c_ik.c — 뼈 IK (oje.setBoneIK · setIKBend · setFootIK · isIKReached · kef 종류 5)
 *   차례: 동작 · 층 · 키프레임 → 키프레임 자리 (종류 5) → 발을 땅에 → setBoneIK → 겨누기 (skEval 이 부름)
 *   모두 모델 축 (크기 · 돌림 전) 에서 풂 · 뼈 길이는 그대로 · 손발 끝은 동작의 방향을 지킴 */
static void axRot(const double *ax, double th, double *Q) {
    double cs = cos(th), sn = sin(th), k = 1 - cs;
    const double M[9] = {cs + ax[0] * ax[0] * k,         ax[0] * ax[1] * k - ax[2] * sn, ax[0] * ax[2] * k + ax[1] * sn,
                         ax[1] * ax[0] * k + ax[2] * sn, cs + ax[1] * ax[1] * k,         ax[1] * ax[2] * k - ax[0] * sn,
                         ax[2] * ax[0] * k - ax[1] * sn, ax[2] * ax[1] * k + ax[0] * sn, cs + ax[2] * ax[2] * k};
    memcpy(Q, M, sizeof M);
}

static double v3n(double *v) {
    double l = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-12)
        for (int q = 0; q < 3; q++) v[q] /= l;
    return l;
}

static void v3x(const double *a, const double *b, double *o) {
    double t[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    memcpy(o, t, sizeof t);
}

static double v3dt(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

/* 단위 a → 단위 b 의 가장 짧은 돌림 (mx 까지) */
static void toRot(const double *a, const double *b, double mx, double *Q) {
    double x[3], c = fmax(-1, fmin(1, v3dt(a, b)));
    v3x(a, b, x);
    double s = v3n(x);
    if (s < 1e-12) {
        if (c > 0) {
            x[0] = 1;
            x[1] = x[2] = 0;
        } else {
            double e[3] = {fabs(a[0]) < 0.9, fabs(a[0]) >= 0.9, 0};
            v3x(a, e, x);
            v3n(x);
        }
    }
    double th = atan2(s, c);
    axRot(x, th > mx ? mx : th, Q);
}

/* 마디 b 와 그 아래를 pv 둘레로 Q 만큼 (+ mv) */
static void ikSpin(const Skel *S, SkSt *s, int b, const double *Q, const double *pv, const double *mv) {
    for (int z = 0; z < S->nn; z++) {
        int j = S->ord[z], a = j;
        while (a >= 0 && a != b) a = S->n[a].par;
        if (a < 0) continue;
        double *H = s->G[j];
        for (int col = 0; col < 4; col++) {
            double v[3] = {H[col * 4], H[col * 4 + 1], H[col * 4 + 2]}, w[3];
            if (col == 3)
                for (int q = 0; q < 3; q++) v[q] -= pv[q];
            mvR(Q, v, w);
            for (int q = 0; q < 3; q++) H[col * 4 + q] = w[q] + (col == 3 ? pv[q] + (mv ? mv[q] : 0) : 0);
        }
    }
}

static void ikToModel(Obj *o, const double *w, double *m) {
    double R[9], d[3] = {w[0] - o->pos[0], w[1] - o->pos[1], w[2] - o->m3->z};
    const double sc[3] = {o->scale[0], o->scale[1], o->m3->sz};
    rotMat(o->m3->rot, R);
    mvRT(R, d, m);
    for (int q = 0; q < 3; q++)
        if (sc[q]) m[q] /= sc[q];
}

static void ikToWorld(Obj *o, const double *m, double *w) {
    double R[9], d[3] = {m[0] * o->scale[0], m[1] * o->scale[1], m[2] * o->m3->sz};
    rotMat(o->m3->rot, R);
    mvR(R, d, w);
    w[0] += o->pos[0];
    w[1] += o->pos[1];
    w[2] += o->m3->z;
}

static int ikUp(const Skel *S, int b) {
    int n = 0;
    while (b >= 0 && (b = S->n[b].par) >= 0) n++;
    return n;
}

/* 끝 마디 end 를 자리 T (모델 축) 로 — 위쪽 n 개 뼈가 굽음 · 닿으면 1 */
static int ikSolve(const Skel *S, SkSt *s, int end, int n, const double *T) {
    int B[IK_CH + 1];
    double P[IK_CH + 1][3], L[IK_CH], N[IK_CH + 1][3], sum = 0;
    B[n] = end;
    for (int i = n; i > 0; i--)
        if ((B[i - 1] = S->n[B[i]].par) < 0) return 0;
    for (int i = 0; i <= n; i++) memcpy(P[i], &s->G[B[i]][12], sizeof P[i]);
    for (int i = 0; i < n; i++) {
        double d[3] = {P[i + 1][0] - P[i][0], P[i + 1][1] - P[i][1], P[i + 1][2] - P[i][2]};
        sum += L[i] = v3n(d);
    }
    if (sum < 1e-9) return 0;
    double dir[3], was[3], pole[3], D;
    for (int q = 0; q < 3; q++) {
        dir[q] = T[q] - P[0][q];
        was[q] = P[n][q] - P[0][q];
    }
    D = v3n(dir);
    double wl = v3n(was);
    if (D < 1e-9) memcpy(dir, was, sizeof dir);
    if (wl < 1e-9) memcpy(was, dir, sizeof was);
    if (v3n(dir) < 1e-9) {
        dir[0] = dir[2] = 0;
        dir[1] = -1;
        memcpy(was, dir, sizeof was);
    }
    /* 굽는 쪽: 정한 값 → 지금 굽은 쪽 → 기본 자세에서 굽은 쪽 → 모델의 앞 (+Z) */
    const double *bd = NULL;
    for (int i = 0; i < s->nb; i++)
        if (s->bend[i].node == end) bd = s->bend[i].v;
    double Q[9];
    toRot(was, dir, 10, Q);
    int have = 0;
    for (int pass = bd ? 0 : 1; pass < 4 && !have; pass++) {
        if (pass == 0) memcpy(pole, bd, sizeof pole);
        else if (pass == 3) {
            pole[0] = pole[1] = 0;
            pole[2] = 1;
            if (fabs(dir[2]) > 0.95) {
                pole[1] = 1;
                pole[2] = 0;
            }
        } else {
            double best = 0, v[3] = {0, 0, 0}, A[3], E[3], X[3];
            for (int q = 0; q < 3; q++) {
                A[q] = pass == 1 ? P[0][q] : S->rg[B[0]][12 + q];
                E[q] = (pass == 1 ? P[n][q] : S->rg[end][12 + q]) - A[q];
            }
            v3n(E);
            for (int i = 1; i < n; i++) {
                for (int q = 0; q < 3; q++) X[q] = (pass == 1 ? P[i][q] : S->rg[B[i]][12 + q]) - A[q];
                double k = v3dt(X, E);
                for (int q = 0; q < 3; q++) X[q] -= E[q] * k;
                double l = v3dt(X, X);
                if (l > best) {
                    best = l;
                    memcpy(v, X, sizeof v);
                }
            }
            if (best < 1e-6 * sum * sum) continue;
            mvR(Q, v, pole);
        }
        double k = v3dt(pole, dir);
        for (int q = 0; q < 3; q++) pole[q] -= dir[q] * k;
        have = v3n(pole) > 1e-6;
    }
    memcpy(N[0], P[0], sizeof N[0]);
    int hit = D <= sum * 1.0001;
    if (n == 1) {
        for (int q = 0; q < 3; q++) N[1][q] = P[0][q] + dir[q] * L[0];
        hit = fabs(D - L[0]) <= 0.01 * L[0];
    }
    /* 못 닿음 = 그쪽으로 곧게 뻗음 */
    else if (D >= sum)
        for (int i = 0; i < n; i++)
            for (int q = 0; q < 3; q++) N[i + 1][q] = N[i][q] + dir[q] * L[i];
    else if (n == 2) {
        double lo = fabs(L[0] - L[1]), d = D < lo ? hit = 0, lo : D,
               x = d > 1e-9 ? (L[0] * L[0] - L[1] * L[1] + d * d) / (2 * d) : 0, h = sqrt(fmax(0, L[0] * L[0] - x * x));
        for (int q = 0; q < 3; q++) {
            N[1][q] = P[0][q] + dir[q] * x + pole[q] * h;
            N[2][q] = P[0][q] + dir[q] * d;
        }
    } else { /* 셋 이상: 양쪽에서 번갈아 당김 (FABRIK) */
        for (int i = 1; i <= n; i++) {
            double v[3], w[3];
            for (int q = 0; q < 3; q++) v[q] = P[i][q] - P[0][q];
            mvR(Q, v, w);
            double k = v3dt(w, dir), h = 0;
            for (int q = 0; q < 3; q++) h += (w[q] - dir[q] * k) * (w[q] - dir[q] * k);
            h = sqrt(h);
            if (i < n && (bd || h < 0.02 * sum)) {
                h = fmax(h, 0.05 * sum);
                for (int q = 0; q < 3; q++) w[q] = dir[q] * k + pole[q] * h;
            }
            for (int q = 0; q < 3; q++) N[i][q] = P[0][q] + w[q];
        }
        for (int it = 0; it < 60; it++) {
            memcpy(N[n], T, sizeof N[n]);
            for (int i = n - 1; i >= 0; i--) {
                double d[3];
                for (int q = 0; q < 3; q++) d[q] = N[i][q] - N[i + 1][q];
                if (v3n(d) < 1e-12) memcpy(d, pole, sizeof d);
                for (int q = 0; q < 3; q++) N[i][q] = N[i + 1][q] + d[q] * L[i];
            }
            memcpy(N[0], P[0], sizeof N[0]);
            for (int i = 0; i < n; i++) {
                double d[3];
                for (int q = 0; q < 3; q++) d[q] = N[i + 1][q] - N[i][q];
                if (v3n(d) < 1e-12) memcpy(d, pole, sizeof d);
                for (int q = 0; q < 3; q++) N[i + 1][q] = N[i][q] + d[q] * L[i];
            }
            double e = 0;
            for (int q = 0; q < 3; q++) e += (N[n][q] - T[q]) * (N[n][q] - T[q]);
            if (e < 1e-8 * sum * sum) break;
        }
        double e = 0;
        for (int q = 0; q < 3; q++) e += (N[n][q] - T[q]) * (N[n][q] - T[q]);
        hit = sqrt(e) <= 0.01 * sum;
    }
    double acc[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (int i = 0; i < n; i++) {
        double pv[3], a[3], b[3], R[9], t[9];
        memcpy(pv, &s->G[B[i]][12], sizeof pv);
        for (int q = 0; q < 3; q++) {
            a[q] = s->G[B[i + 1]][12 + q] - pv[q];
            b[q] = N[i + 1][q] - pv[q];
        }
        if (v3n(a) < 1e-12 || v3n(b) < 1e-12) continue;
        toRot(a, b, 10, R);
        ikSpin(S, s, B[i], R, pv, NULL);
        m9mul(R, acc, t);
        memcpy(acc, t, sizeof acc);
    }
    /* 끝은 동작의 방향 그대로 */
    {
        double iv[9], pv[3];
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) iv[r * 3 + c] = acc[c * 3 + r];
        memcpy(pv, &s->G[end][12], sizeof pv);
        ikSpin(S, s, end, iv, pv, NULL);
    }
    return hit;
}

/* ---- 땅: Terra 땅 · 동굴 · jook 콜라이더 (트리거 · 자기 몸 · 이어진 몸은 뺌) 의 가장 높은 윗면 ---- */
static int terGround(double x, double z, double *y, double *n, const char **id);
static void polyUpd(Obj *p);
static void bodyC(Obj *o, double *c);
static void bodyR(Obj *o, double *R);

static int ikKin(Obj *a, Obj *b) { /* 같은 몸이거나 부모 자식 · 묶음 · 뼈에 붙은 것 */
    if (a == b) return 1;
    for (Obj *p = a; p && p->parent;) {
        if (p->parent == b->id) return 1;
        p = obj_get(p->parent);
    }
    for (Obj *p = b; p && p->parent;) {
        if (p->parent == a->id) return 1;
        p = obj_get(p->parent);
    }
    for (int i = 0; i < nSKB; i++)
        if (SKB[i].par == a->id && SKB[i].kid == b->id) return 1;
    Obj *g = a, *h = b;
    while (g->m3->gpar) g = g->m3->gpar;
    while (h->m3->gpar) h = h->m3->gpar;
    return g == h && g != a;
}

static void ikTop(double y, const double *n, double y0, double y1, double *by, double *bn, int *got) {
    if (y <= y0 && y >= y1 && (!*got || y > *by)) {
        *by = y;
        memcpy(bn, n, sizeof(double) * 3);
        if (bn[1] < 0)
            for (int q = 0; q < 3; q++) bn[q] = -bn[q];
        *got = 1;
    }
}

static int ikGround(Obj *self, double x, double z, double y0, double y1, double *by, double *bn) {
    int got = 0;
    double y, n[3];
    if (terGround(x, z, &y, n, NULL)) ikTop(y, n, y0, y1, by, bn, &got);
    for (int i = 0; i < nCAVES; i++) {
        Cave *C = CAVES[i];
        if (!C->nch) continue;
        const Terra *T = C->T;
        if (T && (x < T->lo[0] || x > T->lo[0] + T->ext[0] || z < T->lo[2] || z > T->lo[2] + T->ext[2])) continue;
        if (!T && (!C->solid || fabs(x - C->bc[0]) > C->bh[0] || fabs(z - C->bc[2]) > C->bh[2])) continue;
        double o[3] = {x, y0, z}, d[3] = {0, -1, 0}, h[3], hx[3], hz[3];
        if (!cave_ray(C, o, d, y0 - y1, h) || (got && h[1] <= *by + C->cs)) continue;
        double e = C->cs, ox[3] = {x + e, y0, z}, oz[3] = {x, y0, z + e};
        n[0] = n[2] = 0;
        n[1] = 1;
        if (cave_ray(C, ox, d, y0 - y1, hx) && cave_ray(C, oz, d, y0 - y1, hz)) {
            n[0] = (h[1] - hx[1]) / e;
            n[2] = (h[1] - hz[1]) / e;
            v3n(n);
        }
        ikTop(h[1], n, y0, y1, by, bn, &got);
    }
    static Obj **L;
    static int nL, cap;
    static unsigned gen;
    if (gen != OBJ_GEN || !L) {
        nL = 0;
        FOR_OBJ(b) if (b->kind == OK_M3D && b->m3 && b->m3->body && b->m3->body != 3) {
            if (nL == cap) {
                cap = cap ? cap * 2 : 64;
                L = jb_realloc(L, sizeof(Obj *) * cap);
            }
            L[nL++] = b;
        }
        gen = OBJ_GEN;
    }
    for (int i = 0; i < nL; i++) {
        Obj *b = L[i];
        M3 *m;
        if (b->dead || !(m = b->m3) || !m->body || m->btrig || m->bisTrig || !live(b) || ikKin(self, b)) continue;
        if (m->body == 1) {
            double c[3], R[9], o[3], d[3], v[3], t0 = -1e300, t1 = 1e300;
            int ax = -1, sg = 1;
            bodyC(b, c);
            bodyR(b, R);
            double w[3] = {x - c[0], y0 - c[1], z - c[2]}, dn[3] = {0, -1, 0};
            mvRT(R, w, o);
            mvRT(R, dn, d);
            for (int q = 0; q < 3; q++) {
                double h = m->bsize[q] / 2;
                if (fabs(d[q]) < 1e-9) {
                    if (fabs(o[q]) > h) t1 = -1e300;
                    continue;
                }
                double a = (-h - o[q]) / d[q], e = (h - o[q]) / d[q];
                int s = -1;
                if (a > e) {
                    double t = a;
                    a = e;
                    e = t;
                    s = 1;
                }
                if (a > t0) {
                    t0 = a;
                    ax = q;
                    sg = s;
                }
                if (e < t1) t1 = e;
            }
            if (ax < 0 || t0 > t1 || t0 < 0) continue;
            v[0] = v[1] = v[2] = 0;
            v[ax] = sg;
            mvR(R, v, n);
            ikTop(y0 - t0, n, y0, y1, by, bn, &got);
        } else if (m->body == 2) {
            double c[3];
            bodyC(b, c);
            double dx = x - c[0], dz = z - c[2], h = m->brad * m->brad - dx * dx - dz * dz;
            if (h <= 0) continue;
            h = sqrt(h);
            n[0] = dx / m->brad;
            n[1] = h / m->brad;
            n[2] = dz / m->brad;
            ikTop(c[1] + h, n, y0, y1, by, bn, &got);
        } else if (m->body == 4 && m->poly) {
            JPoly *P = m->poly;
            polyUpd(b);
            if (x < P->lo[0] || x > P->hi[0] || z < P->lo[2] || z > P->hi[2] || P->hi[1] < y1 || P->lo[1] > y0)
                continue;
            for (int k = 0; k < P->nh; k++) {
                const JHull *H = &P->h[k];
                double top = 1e300, bot = -1e300, nn[3] = {0, 1, 0};
                int out = 0;
                for (int t = 0; t < H->nt && !out; t++) {
                    const double *p = H->pl[t];
                    double r = p[3] - p[0] * x - p[2] * z;
                    if (fabs(p[1]) < 1e-9) {
                        if (r < 0) out = 1;
                    } else if (p[1] > 0) {
                        if (r / p[1] < top) {
                            top = r / p[1];
                            memcpy(nn, p, sizeof nn);
                        }
                    } else if (r / p[1] > bot) bot = r / p[1];
                }
                if (!out && top >= bot && top < 1e299) ikTop(top, nn, y0, y1, by, bn, &got);
            }
            for (int k = 0; k < P->ns; k++) {
                const double *c = P->s[k];
                double dx = x - c[0], dz = z - c[2], h = c[3] * c[3] - dx * dx - dz * dz;
                if (h <= 0) continue;
                h = sqrt(h);
                n[0] = dx / c[3];
                n[1] = h / c[3];
                n[2] = dz / c[3];
                ikTop(c[1] + h, n, y0, y1, by, bn, &got);
            }
            for (int k = 0; k < P->nt; k++) {
                const float *bb = P->tb[k];
                if (x < bb[0] || x > bb[3] || z < bb[2] || z > bb[5]) continue;
                const double *t = P->t[k];
                double e1[3] = {t[3] - t[0], t[4] - t[1], t[5] - t[2]}, e2[3] = {t[6] - t[0], t[7] - t[1], t[8] - t[2]},
                       den = e1[0] * e2[2] - e1[2] * e2[0];
                if (fabs(den) < 1e-14) continue;
                double px = x - t[0], pz = z - t[2], u = (px * e2[2] - pz * e2[0]) / den,
                       w = (e1[0] * pz - e1[2] * px) / den;
                if (u < -1e-9 || w < -1e-9 || u + w > 1 + 1e-9) continue;
                v3x(e1, e2, n);
                if (v3n(n) < 1e-12) continue;
                ikTop(t[1] + u * e1[1] + w * e2[1], n, y0, y1, by, bn, &got);
            }
        }
    }
    return got;
}

static void ikFeet(Obj *o, const Skel *S, SkSt *s) {
    double k = 1 - exp(-s->edt * 14), R[9], low = 0, fw[8][3];
    const double sc[3] = {o->scale[0], o->scale[1], o->m3->sz};
    rotMat(o->m3->rot, R);
    double org[3] = {0, s->sole, 0}, pl[3];
    ikToWorld(o, org, pl);
    s->fw += (s->fon - s->fw) * k;
    if (!s->fon && s->fw < 0.004) {
        s->nf = 0;
        s->fw = s->pel = 0;
        return;
    }
    for (int i = 0; i < s->nf; i++) {
        SkFoot *F = &s->foot[i];
        double y = 0, n[3] = {0, 1, 0};
        ikToWorld(o, &s->G[F->node][12], fw[i]);
        int g = ikGround(o, fw[i][0], fw[i][2], pl[1] + s->fmx, pl[1] - s->fmx, &y, n);
        double d = g ? y - pl[1] : 0;
        if (!g) {
            n[0] = n[2] = 0;
            n[1] = 1;
        }
        F->d += (d - F->d) * k;
        for (int q = 0; q < 3; q++) F->n[q] += (n[q] - F->n[q]) * k;
        low = fmin(low, d);
    }
    s->pel += (low - s->pel) * k;
    /* 골반: 낮은 발에 맞춰 내려감 */
    {
        double w[3] = {0, s->pel * s->fw, 0}, m[3];
        mvRT(R, w, m);
        for (int j = 0; j < S->nn; j++)
            for (int q = 0; q < 3; q++) s->G[j][12 + q] += sc[q] ? m[q] / sc[q] : 0;
    }
    /* setBoneIK 가 먼저 */
    for (int i = 0; i < s->nf; i++) {
        SkFoot *F = &s->foot[i];
        int own = 0;
        for (int j = 0; j < s->ni; j++)
            if (s->ik[j].node == F->node) own = 1;
        if (own) continue;
        double T[3], t[3] = {fw[i][0], fw[i][1] + F->d * s->fw, fw[i][2]},
                     r0[3] = {S->rg[F->node][12], S->rg[F->node][13], S->rg[F->node][14]}, rw[3];
        ikToModel(o, t, T);
        ikSolve(S, s, F->node, 2, T);
        /* 든 발은 덜 기움 */
        ikToWorld(o, r0, rw);
        double up = 1 - fmin(1, fmax(0, (fw[i][1] - rw[1]) / s->fmx)), n[3], u[3] = {0, 1, 0}, a[3], b[3], Q[9], pv[3];
        memcpy(n, F->n, sizeof n);
        v3n(n);
        for (int q = 0; q < 3; q++) n[q] = u[q] + (n[q] - u[q]) * up * s->fw;
        v3n(n);
        mvRT(R, u, a);
        mvRT(R, n, b);
        toRot(a, b, 40 * D2R, Q);
        memcpy(pv, &s->G[F->node][12], sizeof pv);
        ikSpin(S, s, F->node, Q, pv, NULL);
    }
}

static int ikTgt(SkIk *K, double *p) { /* 지금 목표 (오브젝트면 그 자리 · 없어졌으면 마지막 자리) */
    if (K->ref) {
        Obj *r = obj_get(K->ref);
        if (r && r->m3 && r->kind == OK_M3D) {
            K->at[0] = r->pos[0];
            K->at[1] = r->pos[1];
            K->at[2] = r->m3->z;
        }
    }
    double u = K->tms > 0 ? fmin(1, K->tel / K->tms) : 1;
    int full = u >= 1;
    u = u * u * (3 - 2 * u);
    for (int q = 0; q < 3; q++) p[q] = K->from[q] + (K->at[q] - K->from[q]) * u;
    return full;
}

static void skIkAll(Obj *o, const Skel *S, SkSt *s) {
    if (s->nkf)
        for (int z = 0; z < S->nn; z++) {
            int b = S->ord[z];
            SkKef *K = &s->kf[b];
            if (!K->on || !K->ik) continue;
            int own = 0;
            for (int j = 0; j < s->ni; j++)
                if (s->ik[j].node == b) own = 1;
            if (!own) K->hit = ikSolve(S, s, b, 2, K->at);
        }
    if (s->nf) ikFeet(o, S, s);
    /* 위 마디부터 */
    for (int z = 0; z < S->nn && s->ni; z++)
        for (int i = 0; i < s->ni; i++) {
            SkIk *K = &s->ik[i];
            if (K->node != S->ord[z]) continue;
            double w[3], T[3];
            int full = ikTgt(K, w);
            ikToModel(o, w, T);
            const double *G = s->G[K->node];
            double k = K->w * K->w * (3 - 2 * K->w);
            for (int q = 0; q < 3; q++) T[q] = G[12 + q] + (T[q] - G[12 + q]) * k;
            int h = ikSolve(S, s, K->node, K->n, T);
            K->hit = h && full && K->w >= 1 && K->w1 > 0;
        }
}

static int skIkStep(SkSt *s, double ms) { /* 시각을 흘림 — 자세를 다시 풀어야 하면 1 */
    s->edt = ms / 1000;
    int ch = s->ni || s->nf;
    for (int i = 0; i < s->ni; i++) {
        SkIk *K = &s->ik[i];
        K->tel += ms;
        K->el += ms;
        double u = K->ms > 0 ? fmin(1, K->el / K->ms) : 1;
        K->w = K->w0 + (K->w1 - K->w0) * u;
        if (u >= 1 && K->w1 <= 0) {
            s->ik[i--] = s->ik[--s->ni];
            s->dirty = 1;
        }
    }
    return ch;
}

static SkAnim *skGet(Obj *o, Node *c);
static Obj *skObj(Node *c, Env *env);
static double skMs(Node *c, Env *env);
static int skFind(const Skel *S, int bones, const char *nm, Node *a);
static void skEval(Obj *o);
static void kStrList(Node *a, Env *env, const char **out, int cap, int *n, Node *c, int want);

static int ikBone(const Skel *S, Node *a, Env *env, int need) {
    char *bn = strArg(a, env);
    int b = skFind(S, 1, bn, a);
    free(bn);
    int up = ikUp(S, b);
    if (up < need)
        RT(a,
           "뼈 '%s' 위에는 뼈가 %d 개뿐이라 %d 개를 함께 굽힐 수 없습니다 (oje.setBoneIK 의 넷째 값으로 줄이거나 더 아래 뼈를 고르십시오)",
           S->n[b].name, up, need);
    return b;
}

static int ikCmd(Node *c, Env *env, const char *n) {
    if (IS("setBoneIK")) { /* ("id", "뼈", [x, y, z] 또는 "오브젝트", 뼈 수) for ms · 두 값이면 그만 */
        Obj *o = skObj(c, env);
        SkAnim *A = skGet(o, c);
        SkSt *s = A->st;
        const Skel *S = A->md->sk;
        double num = c->args.n > 3 ? numArg(c->args.v[3], env) : 2;
        if (!(num >= 1 && num <= IK_CH && num == floor(num)))
            RT(c->args.v[3], "함께 굽는 뼈 수는 1 ~ %d 입니다 (받은 값: %g)", IK_CH, num);
        int off = c->args.n == 2, b = ikBone(S, c->args.v[1], env, off ? 0 : (int)num), k = 0;
        double ms = skMs(c, env);
        while (k < s->ni && s->ik[k].node != b) k++;
        if (off) {
            if (k == s->ni) return 1;
            SkIk *K = &s->ik[k];
            if (ms > 0) {
                K->w0 = K->w;
                K->w1 = 0;
                K->el = 0;
                K->ms = ms;
                K->hit = 0;
            } else s->ik[k] = s->ik[--s->ni];
            s->dirty = 1;
            redraw();
            return 1;
        }
        Value v = ev(c->args.v[2], env);
        double at[3];
        const char *ref = NULL;
        if (v.k == V_STR) {
            Obj *r = objOf(rid(v.u.s), c->args.v[2]);
            if (r->kind != OK_M3D || !r->m3) RT(c->args.v[2], "'%s' 은(는) 3D 모델이 아닙니다", r->id);
            if (r == o) RT(c->args.v[2], "자기 자신을 따라갈 수 없습니다");
            ref = r->id;
            at[0] = r->pos[0];
            at[1] = r->pos[1];
            at[2] = r->m3->z;
            v_free(&v);
        } else {
            v_free(&v);
            mat13(c->args.v[2], env, at);
        }
        if (k == s->ni) {
            if (s->ni == 8)
                RT(c, "IK 는 모델마다 뼈 8 개까지입니다 (oje.setBoneIK(\"%s\", \"뼈\") 로 하나를 끄세요)", o->id);
            memset(&s->ik[s->ni++], 0, sizeof(SkIk));
        }
        SkIk *K = &s->ik[k];
        if (K->w > 0 && ms > 0) {
            double p[3];
            ikTgt(K, p);
            memcpy(K->from, p, sizeof p);
            K->tms = ms;
        } else {
            memcpy(K->from, at, sizeof at);
            K->tms = 0;
        }
        K->tel = 0;
        K->node = b;
        K->n = (int)num;
        K->ref = ref;
        memcpy(K->at, at, sizeof at);
        K->w0 = ms > 0 ? K->w : 1;
        K->w1 = 1;
        K->el = 0;
        K->ms = ms;
        if (ms <= 0) K->w = 1;
        s->edt = 0;
        skEval(o);
        redraw();
        return 1;
    }
    if (IS("setIKBend")) { /* ("id", "뼈", [x, y, z]) — 무릎 · 팔꿈치가 굽는 쪽 (모델 축) · 두 값이면 저절로 */
        Obj *o = skObj(c, env);
        SkAnim *A = skGet(o, c);
        SkSt *s = A->st;
        int b = ikBone(A->md->sk, c->args.v[1], env, 0), k = 0;
        while (k < s->nb && s->bend[k].node != b) k++;
        if (c->args.n == 2) {
            if (k < s->nb) s->bend[k] = s->bend[--s->nb];
            s->dirty = 1;
            return 1;
        }
        double v[3];
        mat13(c->args.v[2], env, v);
        if (v3n(v) < 1e-9) RT(c->args.v[2], "굽는 쪽이 [0, 0, 0] 입니다 (예: 앞으로 = [0, 0, 1])");
        if (k == s->nb) {
            if (s->nb == 8) RT(c, "굽는 쪽은 모델마다 뼈 8 개까지 정합니다");
            s->nb++;
        }
        s->bend[k].node = b;
        memcpy(s->bend[k].v, v, sizeof v);
        s->dirty = 1;
        redraw();
        return 1;
    }
    if (IS("setFootIK")) { /* ("id", ["발", …], 높낮이) · 한 값이면 끔 */
        Obj *o = skObj(c, env);
        SkAnim *A = skGet(o, c);
        SkSt *s = A->st;
        const Skel *S = A->md->sk;
        if (c->args.n == 1) {
            s->fon = 0;
            s->dirty = 1;
            return 1;
        }
        const char *L[9];
        int nl;
        kStrList(c->args.v[1], env, L, 9, &nl, c, 0);
        if (nl < 1 || nl > 8) RT(c->args.v[1], "발 뼈는 1 ~ 8 개입니다 (받은 값: %d개)", nl);
        double mx = numArg(c->args.v[2], env);
        if (!(mx > 0)) RT(c->args.v[2], "높낮이는 0 보다 커야 합니다 (받은 값: %g)", mx);
        SkFoot F[8];
        for (int i = 0; i < nl; i++) {
            int b = skFind(S, 1, L[i], c->args.v[1]);
            if (ikUp(S, b) < 2) RT(c->args.v[1], "발 뼈 '%s' 위에는 뼈가 두 개 (정강이 · 허벅지) 있어야 합니다", L[i]);
            memset(&F[i], 0, sizeof F[i]);
            F[i].node = b;
            F[i].n[1] = 1;
            for (int j = 0; j < s->nf; j++)
                if (s->foot[j].node == b) F[i] = s->foot[j];
        }
        memcpy(s->foot, F, sizeof(SkFoot) * nl);
        s->nf = nl;
        s->fmx = mx;
        s->fon = 1;
        const Model3 *B = S->bind;
        double lo = 1e300;
        for (int i = 0; B && i < B->nv; i++) lo = fmin(lo, B->v[i][1]);
        s->sole = lo < 1e299 ? lo : 0;
        s->dirty = 1;
        redraw();
        return 1;
    }
    return 0;
}

Value ik_query(Node *e, Env *env) { /* oje.isIKReached("id", "뼈") */
    char *id = strArg(e->args.v[0], env);
    Obj *o = objOf(rid(id), e);
    free(id);
    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e);
    if (o->kind != OK_M3D || !o->m3->model || !o->m3->model->sk)
        RT(e->args.v[0], "'%s' 의 모델에는 뼈가 없습니다", o->id);
    char *bn = strArg(e->args.v[1], env);
    int b = skFind(o->m3->model->sk, 1, bn, e->args.v[1]);
    free(bn);
    SkAnim *A = SKA(o->m3);
    if (!A) return v_num(0);
    SkSt *s = A->st;
    for (int i = 0; i < s->ni; i++)
        if (s->ik[i].node == b) return v_num(s->ik[i].hit);
    return v_num(s->nkf && s->kf[b].on && s->kf[b].ik && s->kf[b].hit);
}
