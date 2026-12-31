/* g07b_step.c — 말랑한 몸: 한 걸음 (wakSub)
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* Terra 지형과 무른 몸 (소프트바디 입자 · Fluwery 입자 · SteamFunk 칸) — 그 자리 땅 높이 · 법선 (동굴 구멍 · 지형
 * 밖은 없음) */
static int terGround(double x, double z, double *y, double *n, const char **id) {
    for (int t = 0; t < nTERS; t++) {
        const Terra *T = TERS[t];
        if (!T->o || T->o->dead) continue;
        if (x < T->lo[0] || x > T->lo[0] + T->ext[0] || z < T->lo[2] || z > T->lo[2] + T->ext[2]) continue;
        if (T->hole) {
            int i = (int)((x - T->lo[0]) / T->dx), j = (int)((z - T->lo[2]) / T->dz);
            if (i >= 0 && j >= 0 && i < T->nx - 1 && j < T->nz - 1 && T->hole[(size_t)j * (T->nx - 1) + i]) continue;
        }
        double nn[3];
        if (!ter_at(T, x, z, y, n ? n : nn)) continue;
        if (id) *id = T->id;
        return 1;
    }
    return 0;
}

/* 반지름 r 인 점이 땅에 묻힌 깊이 (법선 방향) · 2 단위보다 깊으면 (땅 밑 동굴 등) 없음 */
static int terContact(const double *x, double r, double *n, double *dep, const char **id) {
    /* JDH_NOTERSOFT=1 = 예전 (땅을 지나감) */
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOTERSOFT") != NULL;
    if (off) return 0;
    double y;
    if (!nTERS || !terGround(x[0], x[2], &y, n, id)) return 0;
    double d = r - (x[1] - y) * n[1];
    if (d <= 0 || d > r + 2) return 0;
    *dep = d;
    return 1;
}

/* 땅 밖으로 · 들어오던 법선 속도 없앰 · 미끄럼은 mu 만큼 줄임 */
static void terSoftPush(double *x, double *xp, double r, double mu, const char **id) {
    double n[3], dep;
    const char *tid = NULL;
    if (!terContact(x, r, n, &dep, &tid)) return;
    if (id) *id = tid;
    double v[3];
    for (int a = 0; a < 3; a++) {
        x[a] += n[a] * dep;
        v[a] = x[a] - xp[a];
    }
    double vn = v[0] * n[0] + v[1] * n[1] + v[2] * n[2], f = fmin(1, fmax(0, mu));
    for (int a = 0; a < 3; a++) {
        double vt = v[a] - n[a] * vn;
        xp[a] += vt * f + (vn < 0 ? n[a] * vn : 0);
    }
}

static void wakSub(Obj **B, int nb, double h) {
    double g = BOX_G * boxGrav;
    /* 1. 미리 움직임 */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]);
        if (!b) continue;
        int gr = B[i]->m3->bgrav && b->im > 0;
        sbLife(b, B[i]->soft, h);
        for (int p = 0; p < b->np; p++) {
            double *x = &b->x[p * 3], *v = &b->v[p * 3];
            if (b->gone[p]) {
                memcpy(&b->xp[p * 3], x, sizeof(double) * 3);
                continue;
            }
            if (gr) v[1] -= g * h;
            for (int a = 0; a < 3; a++) {
                b->xp[p * 3 + a] = x[a];
                if (b->im > 0) x[a] += v[a] * h;
            }
        }
    }
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k];
        for (int p = 0; p < M->np; p++) {
            if (M->pin[p]) continue;
            double *x = &M->x[p * 3], *v = &M->v[p * 3];
            v[1] -= g * h;
            for (int a = 0; a < 3; a++) {
                M->xp[p * 3 + a] = x[a];
                x[a] += v[a] * h;
            }
        }
    }
    /* 1b. 소성 몸 칸 부피 (접촉보다 먼저) */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]);
        if (b && B[i]->soft->el < 1 && b->im > 0 && !ARCADE) sbCellVol(b, B[i]->soft);
    }
    /* 2. 모양 맞추기 (돌림 + 부피를 지키는 늘임을 섞음 · 강성 → 원래 모양으로 가는 빠르기 (2단계와 같은 진동수)) */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]);
        if (!b) continue;
        Soft *s = B[i]->soft;
        if (b->split) { /* 조각마다 모양 맞추기 */
            int K = b->ncomp;
            double *A = jb_calloc(sizeof(double) * 9 * K), f = 0.8 + 7.2 * s->k, om = 2 * M_PI * f,
                   al = om * h * om * h, beta = 0.45 * (1 - s->k);
            if (al > 1) al = 1;
            if (b->im <= 0) al = 1;
            memset(b->kc, 0, sizeof(double) * 3 * K);
            for (int p = 0; p < b->np; p++)
                for (int a = 0; a < 3; a++) b->kc[b->comp[p] * 3 + a] += b->x[p * 3 + a] / b->kn[b->comp[p]];
            for (int p = 0; p < b->np; p++) {
                int c = b->comp[p];
                for (int a = 0; a < 3; a++) {
                    double d = b->x[p * 3 + a] - b->kc[c * 3 + a];
                    for (int e = 0; e < 3; e++) A[c * 9 + a * 3 + e] += d * (b->r[p * 3 + e] - b->krc[c * 3 + e]);
                }
            }
            for (int c = 0; c < K; c++) {
                double *R = &b->kR[c * 9], *G = &b->kG[c * 9], T[9];
                if (b->kn[c] < 2) {
                    static const double I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
                    memcpy(R, I, sizeof I);
                    memcpy(G, I, sizeof I);
                    continue;
                }
                polarQ(&A[c * 9], &b->kq[c * 4]);
                q2m(&b->kq[c * 4], R);
                memcpy(G, R, sizeof T);
                if (beta > 0 && b->kn[c] >= 4) {
                    const double *AI = &b->kAI[c * 9];
                    for (int a = 0; a < 3; a++)
                        for (int e = 0; e < 3; e++)
                            T[a * 3 + e] = A[c * 9 + a * 3] * AI[e] + A[c * 9 + a * 3 + 1] * AI[3 + e] +
                                           A[c * 9 + a * 3 + 2] * AI[6 + e];
                    double dt = det3(T);
                    if (dt > 1e-6) {
                        double k = 1 / cbrt(dt);
                        for (int q = 0; q < 9; q++) G[q] = beta * T[q] * k + (1 - beta) * R[q];
                    }
                }
            }
            for (int p = 0; p < b->np; p++) {
                int c = b->comp[p];
                double rl[3], gp[3];
                for (int a = 0; a < 3; a++) rl[a] = b->r[p * 3 + a] - b->krc[c * 3 + a];
                mvR(&b->kG[c * 9], rl, gp);
                for (int a = 0; a < 3; a++) b->x[p * 3 + a] += (b->kc[c * 3 + a] + gp[a] - b->x[p * 3 + a]) * al;
            }
            { /* 오브젝트 틀 = 가장 큰 조각 (그 조각이 원래 자리에 있을 때의 몸 가운데) */
                int g = b->big;
                double d[3];
                memcpy(b->R, &b->kR[g * 9], sizeof b->R);
                memcpy(b->G, &b->kG[g * 9], sizeof b->G);
                mvR(b->R, &b->krc[g * 3], d);
                for (int a = 0; a < 3; a++) b->c[a] = b->kc[g * 3 + a] - d[a];
                m2q(b->R, b->q);
            }
            b->om = om;
            free(A);
            continue;
        }
        double c[3] = {0, 0, 0};
        for (int p = 0; p < b->np; p++)
            for (int a = 0; a < 3; a++) c[a] += b->x[p * 3 + a] / b->np;
        double A[9] = {0};
        for (int p = 0; p < b->np; p++) {
            double *r = &b->r[p * 3];
            for (int a = 0; a < 3; a++) {
                double d = b->x[p * 3 + a] - c[a];
                for (int e = 0; e < 3; e++) A[a * 3 + e] += d * r[e];
            }
        }
        polarQ(A, b->q);
        q2m(b->q, b->R);
        memcpy(b->c, c, sizeof c);
        double T[9], G[9], beta = 0.45 * (1 - s->k);
        memcpy(G, b->R, sizeof G);
        if (beta > 0) {
            for (int a = 0; a < 3; a++)
                for (int e = 0; e < 3; e++)
                    T[a * 3 + e] =
                        A[a * 3] * b->AqqI[e] + A[a * 3 + 1] * b->AqqI[3 + e] + A[a * 3 + 2] * b->AqqI[6 + e];
            double dt = det3(T);
            if (dt > 1e-6) {
                double k = 1 / cbrt(dt);
                for (int q = 0; q < 9; q++) G[q] = beta * T[q] * k + (1 - beta) * b->R[q];
            }
        }
        double f = 0.8 + 7.2 * s->k, om = 2 * M_PI * f, al = om * h * om * h;
        if (al > 1) al = 1;
        if (b->im <= 0) al = 1;
        for (int p = 0; p < b->np; p++) {
            double gp[3];
            mvR(G, &b->r[p * 3], gp);
            for (int a = 0; a < 3; a++) b->x[p * 3 + a] += (c[a] + gp[a] - b->x[p * 3 + a]) * al;
        }
        memcpy(b->G, G, sizeof G);
        b->om = om;
    }
    /* 3. 고무막 길이 묶음 (XPBD) */
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k];
        double at = M->alpha / (h * h);
        for (int q = 0; q < M->nc; q++) {
            if (!M->ok[q]) continue;
            int i = M->cs[q][0], j = M->cs[q][1];
            double wi = M->pin[i] ? 0 : M->im, wj = M->pin[j] ? 0 : M->im, w = wi + wj;
            if (w <= 0) continue;
            double *a = &M->x[i * 3], *b = &M->x[j * 3], d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]},
                   L = sqrt(dot3g(d, d));
            if (L < 1e-12) continue;
            if (M->inv) continue; /* 불변 강체 = 모든 마디 고정 */
            /* 장력 한계 (원래 길이의 배) 를 넘으면 끊어짐 */
            if (M->rup && !ARCADE && L > M->lim * M->cl[q] / 0.985) {
                M->ok[q] = 0;
                M->torn++;
                M->tdirty = 1;
                continue;
            }
            double dl = -(L - M->cl[q]) / (w + at) / L;
            /* Force = 이 걸음에 연결부가 당긴 힘 (XPBD λ / h² · 질량과 함께 커짐) — 물체 한계 (setSelfResist) · 양 끝
             * 취약점 (setVunerable) 을 넘으면 끊어짐 */
            if (M->rup && !ARCADE && L > M->cl[q]) {
                double F = (L - M->cl[q]) / (w + at) / (h * h), lv = M->selfRes;
                if (M->vul[i] > 0 && (lv <= 0 || M->vul[i] < lv)) lv = M->vul[i];
                if (M->vul[j] > 0 && (lv <= 0 || M->vul[j] < lv)) lv = M->vul[j];
                if (lv > 0 && F > lv) {
                    M->ok[q] = 0;
                    M->torn++;
                    M->tdirty = 1;
                    continue;
                }
            }
            for (int e = 0; e < 3; e++) {
                a[e] -= d[e] * dl * wi;
                b[e] += d[e] * dl * wj;
            }
        }
    }
    /* 4. 부딪힘 (먼저 감싸는 공끼리 멀면 건너뜀) */
    bcFill(B, nb);
    static int *near;
    static int capNear;
    if (nb > capNear) {
        capNear = nb * 2;
        near = jb_realloc(near, sizeof(int) * capNear);
    }
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]);
        if (!b) continue;
        Obj *oi = B[i];
        Soft *si = oi->soft;
        double bc[3] = {0, 0, 0}, bvc[3] = {0, 0, 0};
        int nlive = 0;
        for (int p = 0; p < b->np; p++)
            if (!sbNC(b, si, p)) {
                nlive++;
                for (int a = 0; a < 3; a++) {
                    bc[a] += b->x[p * 3 + a];
                    bvc[a] += b->v[p * 3 + a];
                }
            }
        if (!nlive) continue;
        for (int a = 0; a < 3; a++) {
            bc[a] /= nlive;
            bvc[a] /= nlive;
        }
        b->nl = oi->soft->n;
        memcpy(b->nla, oi->soft->na, sizeof b->nla);
        b->hn[0] = b->hn[1] = b->hn[2] = 0;
        if (!oi->soft->ball)
            for (int p = 0; p < b->np; p++)
                for (int a = 0; a < 3; a++) b->hn[a] = fmax(b->hn[a], fabs(b->r[p * 3 + a]));
        if (oi->soft->ball) b->nl = 0;
        double br = b->rad * 1.8 + b->pr;
        int nn = 0;
        /* 조각이 흩어지면 감싸는 공도 커짐 */
        if (b->split) {
            double r2 = 0;
            for (int p = 0; p < b->np; p++) {
                if (sbNC(b, si, p)) continue;
                double d[3] = {b->x[p * 3] - bc[0], b->x[p * 3 + 1] - bc[1], b->x[p * 3 + 2] - bc[2]};
                r2 = fmax(r2, dot3g(d, d));
            }
            br = sqrt(r2) + 2 * b->pr;
        }
        for (int j = 0; j < nb; j++) {
            BCache *k = &BCC[j];
            if (j == i || k->skip) continue;
            double d[3] = {k->c[0] - bc[0], k->c[1] - bc[1], k->c[2] - bc[2]}, rr = br + k->rad;
            if (dot3g(d, d) < rr * rr) near[nn++] = j;
        }
        int nm = 0;
        for (int k = 0; k < nMBS; k++) {
            Memb *M = MBS[k];
            if (bc[0] + br < M->x0 - M->dx || bc[0] - br > M->x0 + M->w + M->dx || bc[2] + br < M->z0 - M->dz ||
                bc[2] - br > M->z0 + M->d + M->dz || bc[1] - br > M->y0 + 0.5 * fmax(M->w, M->d))
                continue;
            nm++;
        }
        for (int q = 0; q < nn; q++) { /* 틈이 넓은 상자: 단단한 몸을 몸 틀의 상자 겉과 */
            /* 공만 (큰 바닥 상자를 공으로 치면 말랑한 몸이 퍼지지 못함) */
            BCache *k = &BCC[near[q]];
            if (!k->ball) continue;
            double rin = k->rad, mv[3];
            sbVisc(b, k->c, k->im, k->o->m3->bvel, h); /* 박혔으면 점성으로 함께 움직임 */
            if (!sbEmbOk(b, rin)) continue;
            double ib = k->im, fr = 0;
            if (!sbEmb(b, k->c, rin, ib, mv, &fr, k->o->m3->bvel, h)) continue;
            /* 자리만 옮기고 속도는 다가오던 만큼만 없앰 (mv / h 를 속도로 주면 박힌 공이 아주 빠르게 튕겨 나감) */
            if (ib > 0) {
                double L = sqrt(dot3g(mv, mv)), *bv = k->o->m3->bvel;
                if (L > 1e-12) {
                    double m[3] = {mv[0] / L, mv[1] / L, mv[2] / L},
                           ap = -((bv[0] - bvc[0]) * m[0] + (bv[1] - bvc[1]) * m[1] + (bv[2] - bvc[2]) * m[2]);
                    if (ap > 0)
                        for (int a = 0; a < 3; a++) bv[a] += m[a] * ap * fr;
                }
                for (int a = 0; a < 3; a++) k->c[a] += mv[a];
                bodyMove(k->o, mv);
            }
            b->hit = 1;
            b->hitId = k->o->id;
            k->o->m3->bcolN = boxN;
            k->o->m3->bcolWith = oi->id;
            {
                double p[3];
                for (int a = 0; a < 3; a++) p[a] = (k->c[a] + bc[a]) / 2;
                hitPair3(oi, k->o, p);
            }
        }
        for (int j = 0; j < nb; j++) { /* 틈이 넓은 상자: 다른 말랑한 몸의 겉 입자를 몸 틀의 상자 겉과 */
            /* 틈이 들어오는 몸 전체보다 넓을 때만 (입자 하나는 이웃에 묶여 있어 틈으로 못 빠짐) */
            SB *e = sbOf(B[j]);
            if (!e || j == i || !sbEmbOk(b, e->split ? e->pr : e->rad)) continue;
            {
                double dd[3] = {bc[0] - e->c[0], bc[1] - e->c[1], bc[2] - e->c[2]},
                       R2 = br + (e->split ? 1e30 : e->rad * 1.6 + e->pr);
                if (dot3g(dd, dd) > R2 * R2) continue;
            }
            for (int q = 0; q < e->np; q++) {
                if (!e->surf[q] || sbNC(e, B[j]->soft, q)) continue;
                double mv[3], *y = &e->x[q * 3], *yp = &e->xp[q * 3], yv[3];
                for (int a = 0; a < 3; a++) yv[a] = (y[a] - yp[a]) / h;
                if (sbEmb(b, y, e->pr, e->im, mv, NULL, yv, h)) {
                    for (int a = 0; a < 3; a++) y[a] += mv[a];
                    sbCapV(y, yp, mv, yv, bvc, h);
                    b->hit = e->hit = 1;
                    b->hitId = B[j]->id;
                    e->hitId = oi->id;
                    hitPair3(oi, B[j], y);
                }
            }
        }

        /* 다른 말랑한 몸의 겉 입자는 칸 해시로 (전에는 내 겉 입자 × 그 몸의 겉 입자 전부 = 새총 판자 · 점토에서 초에
         * 수천만 번) — 칸 = 닿는 거리 × 1.5 (이 걸음 안에 조금 움직여도 이웃 27 칸 안) */
        static struct {
            int *head, *nxt, *cc, T, capN, capC, on;
            double cs, lo[3], hi[3];
        } HJ[64];

        int nhj = nb < 64 ? nb : 64;
        for (int j = i + 1; j < nhj; j++) {
            HJ[j].on = 0;
            SB *e = sbOf(B[j]);
            if (!e) continue;
            double rr = b->pr + e->pr, rad = e->split ? 1e30 : e->rad * 1.6 + rr;
            {
                double dd[3] = {bc[0] - e->c[0], bc[1] - e->c[1], bc[2] - e->c[2]}, R2 = br + rad;
                if (dot3g(dd, dd) > R2 * R2) continue;
            }
            int T = 64;
            while (T < e->np * 2) T <<= 1;
            if (T > HJ[j].T) {
                HJ[j].T = T;
                HJ[j].head = jb_realloc(HJ[j].head, sizeof(int) * T);
            } else T = HJ[j].T;
            if (e->np > HJ[j].capN) {
                HJ[j].capN = e->np;
                HJ[j].nxt = jb_realloc(HJ[j].nxt, sizeof(int) * e->np);
            }
            if (e->np > HJ[j].capC) {
                HJ[j].capC = e->np;
                HJ[j].cc = jb_realloc(HJ[j].cc, sizeof(int) * 3 * e->np);
            }
            double cs = rr * 1.5, lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
            int *hd = HJ[j].head, *nx = HJ[j].nxt, *cc = HJ[j].cc, cnt = 0;
            for (int q = 0; q < T; q++) hd[q] = -1;
            for (int q = e->np - 1; q >= 0; q--) {
                if (!e->surf[q] || sbNC(e, B[j]->soft, q)) continue;
                const double *y = &e->x[q * 3];
                int *c = &cc[q * 3];
                cnt++;
                for (int a = 0; a < 3; a++) {
                    c[a] = (int)floor(y[a] / cs);
                    if (y[a] < lo[a]) lo[a] = y[a];
                    if (y[a] > hi[a]) hi[a] = y[a];
                }
                unsigned hk =
                    ((unsigned)(c[0] * 73856093) ^ (unsigned)(c[1] * 19349663) ^ (unsigned)(c[2] * 83492791)) & (T - 1);
                nx[q] = hd[hk];
                hd[hk] = q;
            }
            if (!cnt) continue;
            /* 이 상자 밖의 입자는 볼 것 없음 */
            for (int a = 0; a < 3; a++) {
                HJ[j].lo[a] = lo[a] - cs;
                HJ[j].hi[a] = hi[a] + cs;
            }
            HJ[j].cs = cs;
            HJ[j].on = 1;
        }
        for (int p = 0; p < b->np; p++) {
            if (sbNC(b, si, p)) continue;
            double *x = &b->x[p * 3], *xp = &b->xp[p * 3];
            /* 단단한 몸은 안쪽 입자와도 (겉만 보면 빠른 공이 겉을 지나 안으로 들어와 그대로 뚫고 나감) */
            for (int q = 0; q < nn; q++) {
                BCache *k = &BCC[near[q]];
                Obj *oj = k->o;
                double n[3], dep;
                if (!pbHitC(k, x, b->pr, n, &dep)) continue;
                double mu = sqrt(b->mu * (oj->m3->bfricSet ? oj->m3->bfric : 0.5));
                /* 덩어리 전체 (평균 속도) 가 다가오는 빠르기 */
                double ipp = b->im, ap = 0;
                for (int a = 0; a < 3; a++) ap -= (bvc[a] - oj->m3->bvel[a]) * n[a];
                /* 압축 한계에 닿은 마디는 그 조각 전체가 단단한 덩어리로 받침 (무거운 것도 밀어냄) — 몸 속도는
                 * 덩어리가 다가오던 만큼 + 중력 두 걸음까지만 (안 그러면 운동량이 생겨 맞은 몸이 튕겨 나감) */
                double vcap = -1;
                if (b->lk[p] && n[1] < -0.5 && ap < 1.0) { /* 위에 얹힌 몸을 천천히 받칠 때만 */
                    ipp = b->im / (b->split ? b->kn[b->comp[p]] : b->np);
                    vcap = (ap > 0 ? ap : 0) + 2 * BOX_G * boxGrav * h;
                }
                pbPush(x, xp, ipp, k, n, dep, h, mu, vcap);
                b->hit = 1;
                b->hitId = oj->id;
                for (int a = 0; a < 3; a++) b->rn[a] += n[a];
                b->rc++;
                b->rIdNow = oj->id;
                b->re = fmax(oi->m3->be, oj->m3->be);
                oj->m3->bcolN = boxN;
                oj->m3->bcolWith = oi->id;
                hitPair3(oi, oj, x);
            }
            /* Terra 땅 */
            if (nTERS) {
                const char *tid = NULL;
                terSoftPush(x, xp, b->pr, sqrt(b->mu * 0.5), &tid);
                if (tid) {
                    b->hit = 1;
                    b->hitId = tid;
                }
            }
            if (!b->surf[p]) continue;
            for (int k = 0; nm && k < nMBS; k++) {
                Memb *M = MBS[k];
                int i0, i1, j0, j1;
                double rr = b->pr + M->pr;
                mbRange(M, x, rr, &i0, &i1, &j0, &j1);
                for (int jj = j0; jj <= j1; jj++)
                    for (int ii = i0; ii <= i1; ii++) {
                        int q = ii + jj * (M->nx + 1);
                        if (ppHit(x, b->im, &M->x[q * 3], M->pin[q] ? 0 : M->im, rr)) {
                            b->hit = 1;
                            b->hitId = M->id;
                            hitAdd(oi, boxN, M->id, x[0], x[1], x[2]);
                        }
                    }
            }
            for (int j = i + 1; j < nb; j++) {
                SB *e = sbOf(B[j]);
                if (!e) continue;
                double rr = b->pr + e->pr, rad = e->split ? 1e30 : e->rad * 1.6 + rr;
                {
                    double dd[3] = {bc[0] - e->c[0], bc[1] - e->c[1], bc[2] - e->c[2]}, R2 = br + rad;
                    if (dot3g(dd, dd) > R2 * R2) continue;
                }
                double dc[3] = {x[0] - e->c[0], x[1] - e->c[1], x[2] - e->c[2]};
                if (dot3g(dc, dc) > rad * rad) continue;
                if (j < nhj) { /* 칸 해시 (q 순서는 전과 같게 · 같은 칸이 해시로 겹치면 한 번만) */
                    if (!HJ[j].on || x[0] < HJ[j].lo[0] || x[0] > HJ[j].hi[0] || x[1] < HJ[j].lo[1] ||
                        x[1] > HJ[j].hi[1] || x[2] < HJ[j].lo[2] || x[2] > HJ[j].hi[2])
                        continue;
                    double cs = HJ[j].cs;
                    int T = HJ[j].T, *hd = HJ[j].head, *nx = HJ[j].nxt, *cc = HJ[j].cc, c0 = (int)floor(x[0] / cs),
                        c1 = (int)floor(x[1] / cs), c2 = (int)floor(x[2] / cs);
                    for (int dz = -1; dz <= 1; dz++)
                        for (int dy = -1; dy <= 1; dy++)
                            for (int dx = -1; dx <= 1; dx++) {
                                int X = c0 + dx, Y = c1 + dy, Z = c2 + dz;
                                unsigned hk =
                                    ((unsigned)(X * 73856093) ^ (unsigned)(Y * 19349663) ^ (unsigned)(Z * 83492791)) &
                                    (T - 1);
                                /* 해시가 겹친 다른 칸은 건너뜀 (한 입자는 한 칸에만) */
                                for (int q = hd[hk]; q >= 0; q = nx[q])
                                    if (cc[q * 3] == X && cc[q * 3 + 1] == Y && cc[q * 3 + 2] == Z &&
                                        ppHitX(x, xp, b->im, &e->x[q * 3], &e->xp[q * 3], e->im, rr, h)) {
                                        b->hit = e->hit = 1;
                                        b->hitId = B[j]->id;
                                        e->hitId = oi->id;
                                    }
                            }
                    continue;
                }
                for (int q = 0; q < e->np; q++)
                    if (e->surf[q] && !sbNC(e, B[j]->soft, q) &&
                        ppHitX(x, xp, b->im, &e->x[q * 3], &e->xp[q * 3], e->im, rr, h)) {
                        b->hit = e->hit = 1;
                        b->hitId = B[j]->id;
                        e->hitId = oi->id;
                    }
            }
        }
        if (b->split && b->ncomp > 1) { /* 같은 몸의 다른 조각끼리 (겉 입자 · 칸 = 입자 지름 해시) */
            static int *head, *nxt, capH, capN;
            int T = 1;
            while (T < b->np * 2) T <<= 1;
            if (T > capH) {
                capH = T;
                head = jb_realloc(head, sizeof(int) * T);
            }
            if (b->np > capN) {
                capN = b->np;
                nxt = jb_realloc(nxt, sizeof(int) * capN);
            }
            for (int q = 0; q < T; q++) head[q] = -1;
            double rs = 1e30;
            for (int q = 0; q < b->nc; q++) {
                double L2 = dot3g(&b->cl[q * 3], &b->cl[q * 3]);
                if (L2 < rs) rs = L2;
            }
            /* 쉴 때 이웃 간격보다 조금 작게 (입자 지름이 간격보다 커서 처음부터 겹침) */
            double rr = fmin(2 * b->pr, 0.9 * sqrt(rs)), cs = rr;
#define HK(X, Y, Z) ((unsigned)((X) * 73856093) ^ (unsigned)((Y) * 19349663) ^ (unsigned)((Z) * 83492791))
            for (int p = 0; p < b->np; p++) {
                if (!b->surf[p] || sbNC(b, si, p)) continue;
                int c[3];
                for (int a = 0; a < 3; a++) c[a] = (int)floor(b->x[p * 3 + a] / cs);
                unsigned hk = HK(c[0], c[1], c[2]) & (T - 1);
                nxt[p] = head[hk];
                head[hk] = p;
            }
            for (int p = 0; p < b->np; p++) {
                if (!b->surf[p] || sbNC(b, si, p)) continue;
                int c[3];
                for (int a = 0; a < 3; a++) c[a] = (int)floor(b->x[p * 3 + a] / cs);
                for (int dz = -1; dz <= 1; dz++)
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++)
                            for (int q = head[HK(c[0] + dx, c[1] + dy, c[2] + dz) & (T - 1)]; q >= 0; q = nxt[q])
                                if (q > p && b->comp[q] != b->comp[p])
                                    ppHitX(&b->x[p * 3], &b->xp[p * 3], b->im, &b->x[q * 3], &b->xp[q * 3], b->im, rr,
                                           h);
            }
#undef HK
        }
    }
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k];
        for (int j = 0; j < nb; j++) {
            BCache *kc = &BCC[j];
            if (kc->skip) continue;
            Obj *oj = kc->o;
            M3 *m = oj->m3;
            double *c = kc->c, rb = kc->rad + M->pr;
            if (c[1] - rb > M->y0 + 0.5 * fmax(M->w, M->d) || c[1] + rb < M->y0 - 2 * fmax(M->w, M->d)) continue;
            if (c[0] + rb < M->x0 - M->dx || c[0] - rb > M->x0 + M->w + M->dx || c[2] + rb < M->z0 - M->dz ||
                c[2] - rb > M->z0 + M->d + M->dz)
                continue;
            int i0, i1, j0, j1;
            mbRange(M, c, rb, &i0, &i1, &j0, &j1);
            for (int jj = j0; jj <= j1; jj++)
                for (int ii = i0; ii <= i1; ii++) {
                    int q = ii + jj * (M->nx + 1);
                    double n[3], dep;
                    if (!pbHitC(kc, &M->x[q * 3], M->pr, n, &dep)) continue;
                    pbPush(&M->x[q * 3], &M->xp[q * 3], M->pin[q] ? 0 : M->im, kc, n, dep, h, 0, -1);
                    m->bcolN = boxN;
                    m->bcolWith = M->id;
                    hitAdd(oj, boxN, M->id, M->x[q * 3], M->x[q * 3 + 1], M->x[q * 3 + 2]);
                }
        }
    }
    /* 4b. 이웃 묶음 — 부딪힘 뒤에 풂 (앞에서 풀면 바닥이 밀어 올린 마디를 다음 걸음에 이웃이 한꺼번에 되밀어 계속 통통 뜀) */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]);
        if (!b) continue;
        Soft *s = B[i]->soft;
        double om = b->om, *G = b->G;
        if (s->cmin > 0)
            for (int p = 0; p < b->np; p++)
                if (b->lk[p]) b->lk[p]--;
        /* 이웃 묶음 (XPBD · 강성 = 마디 질량 × ω² × 24) — 목표 틀(G)로 돌린 원래 벡터로 당김 (길이만 지키면 안으로
         * 뒤집힌 움푹이가 그대로 남음 = setSquashable) */
        if (b->im > 0) {
            double at = b->im / (om * om * 24) / (h * h), w = 2 * b->im, k = b->im / (w + at),
                   av = b->im / (om * om * 4) / (h * h), kv = b->im / (w + av);
            /* 묶음 진동수 (ω√24) 의 감쇠비 · 감쇠 0 이어도 0.4 (아니면 바닥에서 멈추지 않고 계속 통통 뜀) */
            double zc = 0.4 + 0.6 * s->damp, kd = 0.5 * (1 - exp(-2 * zc * om * sqrt(24) * h));
            for (int q = 0; q < b->nc; q++) {
                if (!b->ok[q]) continue;
                double *u = &b->x[b->cs[q][0] * 3], *v = &b->x[b->cs[q][1] * 3], *r0 = &b->cl[q * 3];
                if (b->split) G = &b->kG[b->comp[b->cs[q][0]] * 9];
                /* 세 묶음이 같은 d · 길이를 씀 (밀어 옮기면 다시 셈) — sqrt 한 번 */
                double d[3] = {v[0] - u[0], v[1] - u[1], v[2] - u[2]}, L2 = dot3g(d, d), L = -1;
                /* 장력 한계 (늘어난 배) · Force 한계 (setSelfResist · 양 끝 setVunerable) 를 넘으면 그 연결부가
                 * 끊어짐 */
                if (s->rup && !s->inv && !ARCADE) {
                    double R2 = b->cll[q] * b->cll[q];
                    if (L2 > s->lim * s->lim * R2) {
                        b->ok[q] = 0;
                        b->cdirty = 1;
                        continue;
                    }
                    L = sqrt(L2);
                    double ex = L - b->cll[q];
                    if (ex > 0) {
                        /* 마디 질량 (1/im) × 옮긴 거리 / h² */
                        double F = ex * k / b->im / (h * h), lv = s->selfRes;
                        int ia = b->cs[q][0], ib = b->cs[q][1];
                        if (s->vul) {
                            if (s->vul[ia] > 0 && (lv <= 0 || s->vul[ia] < lv)) lv = s->vul[ia];
                            if (s->vul[ib] > 0 && (lv <= 0 || s->vul[ib] < lv)) lv = s->vul[ib];
                        }
                        if (lv > 0 && F > lv) {
                            b->ok[q] = 0;
                            b->cdirty = 1;
                            continue;
                        }
                    }
                }
                if (s->cmin >
                    0) { /* 압축 한계 (밀도) — 원래 길이의 cmin 배보다 짧아지지 않음 (더 누르면 그대로 밀어냄) */
                    if (L < 0) L = sqrt(L2);
                    double Lm = s->cmin * b->cll[q];
                    if (L < Lm * 1.02 && L > 1e-12) {
                        b->lk[b->cs[q][0]] = b->lk[b->cs[q][1]] = 2;
                        if (L < Lm) {
                            double c = (Lm - L) / L / 2;
                            for (int e = 0; e < 3; e++) {
                                u[e] -= d[e] * c;
                                v[e] += d[e] * c;
                            }
                            for (int e = 0; e < 3; e++) d[e] = v[e] - u[e];
                            L = sqrt(dot3g(d, d));
                        }
                    }
                }
                /* 길이 묶음 — 닿은 곳의 무게를 이웃으로 펴 줌 · 묶음 방향 상대 속도도 감쇠 (단단한 묶음이라 감쇠가
                 * 없으면 슈퍼볼처럼 튐) */
                {
                    if (L < 0) L = sqrt(L2);
                    if (L < 1e-12) continue;
                    double *up = &b->xp[b->cs[q][0] * 3], *vp = &b->xp[b->cs[q][1] * 3], rv = 0;
                    for (int e = 0; e < 3; e++) rv += (v[e] - vp[e] - u[e] + up[e]) * d[e];
                    double dl = -(L - b->cll[q]) / L * k - rv / (L * L) * kd;
                    for (int e = 0; e < 3; e++) {
                        u[e] -= d[e] * dl;
                        v[e] += d[e] * dl;
                    }
                }
                /* setSquashable — 길이만: 안으로 뒤집힌 움푹이도 길이가 같아 그대로 남음 (피구공) */
                if (s->squash) continue;
                /* 방향 묶음 (약하게) — 목표 틀(G)로 돌린 원래 벡터 쪽으로: 뒤집힌 움푹이를 다시 폄 */
                double ge[3];
                mvR(G, r0, ge);
                for (int e = 0; e < 3; e++) {
                    double C = (v[e] - u[e] - ge[e]) * kv;
                    u[e] += C;
                    v[e] -= C;
                }
            }
        }
        /* 연결부가 반 넘게 끊긴 마디는 통째 떨어져 나감 (부스러기) — 아니면 남은 연결부가 모양 맞추기로 끌려가 맞은
         * 구멍이 도로 닫힘 */
        if (b->cdirty) {
            int *tot = jb_calloc(sizeof(int) * 2 * b->np), *liv = tot + b->np;
            for (int q = 0; q < b->nc; q++)
                for (int e = 0; e < 2; e++) {
                    tot[b->cs[q][e]]++;
                    if (b->ok[q]) liv[b->cs[q][e]]++;
                }
            for (int q = 0; q < b->nc; q++)
                if (b->ok[q]) {
                    int ia = b->cs[q][0], ib = b->cs[q][1];
                    if (liv[ia] * 2 < tot[ia] || liv[ib] * 2 < tot[ib]) b->ok[q] = 0;
                }
            free(tot);
            sbComps(b, s); /* 조각을 다시 셈 */
        }
    }
    /* 5. 속도 = 움직인 만큼 · 감쇠 (소프트바디는 통째 움직임 (평행 + 돌림) 쪽으로 · 감쇠 → 2단계와 같은 비율) */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]);
        if (!b) continue;
        Soft *s = B[i]->soft;
        if (b->split) { /* 조각마다 통째 움직임 쪽으로 감쇠 */
            int K = b->ncomp;
            double *VC = jb_calloc(sizeof(double) * 3 * K), *CC = jb_calloc(sizeof(double) * 3 * K),
                   *LL = jb_calloc(sizeof(double) * 3 * K), *II = jb_calloc(sizeof(double) * 9 * K), vt[3] = {0, 0, 0};
            for (int p = 0; p < b->np; p++) {
                int c = b->comp[p];
                for (int a = 0; a < 3; a++) {
                    b->v[p * 3 + a] = (b->x[p * 3 + a] - b->xp[p * 3 + a]) / h;
                    VC[c * 3 + a] += b->v[p * 3 + a] / b->kn[c];
                    CC[c * 3 + a] += b->x[p * 3 + a] / b->kn[c];
                }
            }
            for (int p = 0; p < b->np; p++) {
                int c = b->comp[p];
                double r[3] = {b->x[p * 3] - CC[c * 3], b->x[p * 3 + 1] - CC[c * 3 + 1],
                               b->x[p * 3 + 2] - CC[c * 3 + 2]},
                       *v = &b->v[p * 3], *L = &LL[c * 3], *I = &II[c * 9];
                L[0] += r[1] * v[2] - r[2] * v[1];
                L[1] += r[2] * v[0] - r[0] * v[2];
                L[2] += r[0] * v[1] - r[1] * v[0];
                double r2 = dot3g(r, r);
                for (int a = 0; a < 3; a++)
                    for (int e = 0; e < 3; e++) I[a * 3 + e] += (a == e ? r2 : 0) - r[a] * r[e];
            }
            double f = 0.8 + 7.2 * s->k, z = 0.04 + 0.96 * s->damp, keep = exp(-2 * z * 2 * M_PI * f * h);
            for (int c = 0; c < K; c++) {
                double Ii[9], w[3] = {0, 0, 0};
                if (b->kn[c] >= 3 && inv3(&II[c * 9], Ii)) mvR(Ii, &LL[c * 3], w);
                memcpy(&LL[c * 3], w, sizeof w);
            }
            for (int p = 0; p < b->np; p++) {
                int c = b->comp[p];
                double *w = &LL[c * 3], r[3] = {b->x[p * 3] - CC[c * 3], b->x[p * 3 + 1] - CC[c * 3 + 1],
                                                b->x[p * 3 + 2] - CC[c * 3 + 2]};
                double vr[3] = {VC[c * 3] + w[1] * r[2] - w[2] * r[1], VC[c * 3 + 1] + w[2] * r[0] - w[0] * r[2],
                                VC[c * 3 + 2] + w[0] * r[1] - w[1] * r[0]};
                for (int a = 0; a < 3; a++) {
                    b->v[p * 3 + a] = vr[a] + (b->v[p * 3 + a] - vr[a]) * keep;
                    vt[a] += b->v[p * 3 + a] / b->np;
                }
            }
            memcpy(b->vc, &VC[b->big * 3], sizeof b->vc);
            free(VC);
            free(CC);
            free(LL);
            free(II);
            continue;
        }
        double vc[3] = {0, 0, 0}, L[3] = {0, 0, 0}, I[9] = {0}, c[3] = {0, 0, 0};
        for (int p = 0; p < b->np; p++)
            for (int a = 0; a < 3; a++) {
                b->v[p * 3 + a] = (b->x[p * 3 + a] - b->xp[p * 3 + a]) / h;
                vc[a] += b->v[p * 3 + a] / b->np;
                c[a] += b->x[p * 3 + a] / b->np;
            }
        for (int p = 0; p < b->np; p++) {
            double r[3] = {b->x[p * 3] - c[0], b->x[p * 3 + 1] - c[1], b->x[p * 3 + 2] - c[2]}, *v = &b->v[p * 3];
            L[0] += r[1] * v[2] - r[2] * v[1];
            L[1] += r[2] * v[0] - r[0] * v[2];
            L[2] += r[0] * v[1] - r[1] * v[0];
            double r2 = dot3g(r, r);
            for (int a = 0; a < 3; a++)
                for (int e = 0; e < 3; e++) I[a * 3 + e] += (a == e ? r2 : 0) - r[a] * r[e];
        }
        double Ii[9], w[3] = {0, 0, 0};
        if (inv3(I, Ii)) mvR(Ii, L, w);
        double f = 0.8 + 7.2 * s->k, z = 0.04 + 0.96 * s->damp, keep = exp(-2 * z * 2 * M_PI * f * h);
        for (int p = 0; p < b->np; p++) {
            double r[3] = {b->x[p * 3] - c[0], b->x[p * 3 + 1] - c[1], b->x[p * 3 + 2] - c[2]},
                   vr[3] = {vc[0] + w[1] * r[2] - w[2] * r[1], vc[1] + w[2] * r[0] - w[0] * r[2],
                            vc[2] + w[0] * r[1] - w[1] * r[0]};
            for (int a = 0; a < 3; a++) b->v[p * 3 + a] = vr[a] + (b->v[p * 3 + a] - vr[a]) * keep;
        }
        memcpy(b->vc, vc, sizeof vc);
    }
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]);
        if (b) sbRestit(b, B[i], h);
    } /* 5b. 반발계수 */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]);
        if (b) sbPlastic(b, B[i]->soft, h);
    } /* 6. 소성 변형 (탄성 < 1) */
    /* 사라진 마디는 그 자리에 멈춤 */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]);
        if (!b || !b->split) continue;
        for (int p = 0; p < b->np; p++)
            if (b->gone[p]) {
                memcpy(&b->x[p * 3], &b->xp[p * 3], sizeof(double) * 3);
                memset(&b->v[p * 3], 0, sizeof(double) * 3);
            }
    }
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k];
        double keep = exp(-1.2 * h);
        for (int p = 0; p < M->np; p++)
            for (int a = 0; a < 3; a++)
                M->v[p * 3 + a] = M->pin[p] ? 0 : (M->x[p * 3 + a] - M->xp[p * 3 + a]) / h * keep;
    }
}

/* 걸음 앞: 사용자가 옮기거나 (setModelPos) 속도를 바꾼 (setVelocity · push) 것을 입자에 옮김 · 지워진 고무막 정리 */
static void wakPre(Obj **B, int nb) {
    for (int k = nMBS - 1; k >= 0; k--) mbValid(k);
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]);
        if (!b) continue;
        M3 *m = B[i]->m3;
        double P[3] = {B[i]->pos[0], B[i]->pos[1], m->z};
        double dp[3] = {P[0] - b->last[0], P[1] - b->last[1], P[2] - b->last[2]},
               dv[3] = {m->bvel[0] - b->lastV[0], m->bvel[1] - b->lastV[1], m->bvel[2] - b->lastV[2]};
        if (dot3g(dp, dp) > 1e-18)
            for (int p = 0; p < b->np; p++)
                for (int a = 0; a < 3; a++) {
                    b->x[p * 3 + a] += dp[a];
                    b->xp[p * 3 + a] += dp[a];
                }
        if (dot3g(dv, dv) > 1e-18)
            for (int p = 0; p < b->np; p++)
                for (int a = 0; a < 3; a++) b->v[p * 3 + a] += dv[a];
        b->hit = 0;
    }
}

/* 걸음 뒤: 오브젝트 자리 · 돌림 · 속도 · 그리기 마디 (2단계 격자 u) · 고무막 모델 꼭짓점 */
static void wakSync(Obj **B, int nb) {
    for (int i = 0; i < nb; i++) {
        Obj *o = B[i];
        SB *b = sbOf(o);
        if (!b) continue;
        M3 *m = o->m3;
        Soft *s = o->soft;
        softBox(o);
        double d[3];
        mvR(b->R, b->bl, d);
        o->pos[0] = b->c[0] - d[0];
        o->pos[1] = b->c[1] - d[1];
        m->z = b->c[2] - d[2];
        rotEul(b->R, m->rot);
        if (m->brot) memcpy(m->boff, b->bl, sizeof b->bl);
        else memcpy(m->boff, d, sizeof d);
        memcpy(m->bvel, b->vc, sizeof b->vc);
        b->last[0] = o->pos[0];
        b->last[1] = o->pos[1];
        b->last[2] = m->z;
        memcpy(b->lastV, m->bvel, sizeof b->lastV);
        if (b->hit) {
            m->bcolN = boxN;
            m->bcolWith = b->hitId;
        }
        double sc[3] = {o->scale[0], o->scale[1], m->sz};
        for (int p = 0; p < b->np; p++) {
            double w[3] = {b->x[p * 3] - b->c[0], b->x[p * 3 + 1] - b->c[1], b->x[p * 3 + 2] - b->c[2]}, l[3];
            mvRT(b->R, w, l);
            /* 조각은 멀리 날아갈 수 있어 자르지 않음 */
            for (int a = 0; a < 3; a++) {
                double k = fabs(sc[a]) > 1e-9 ? sc[a] : 1, u = (l[a] - b->r0[p * 3 + a]) / k / s->ext[a];
                s->u[p * 3 + a] = (float)(b->split || s->el < 1 ? u : u > 1 ? 1 : u < -1 ? -1 : u);
            }
        }
        s->idle = 0;
    }
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k];
        Obj *o = obj_get(M->id);
        if (!o || !o->m3) continue;
        Model3 *md = M->md;
        double r = 1e-9;
        if (M->tdirty) {
            M->tdirty = 0;
            membTris(M);
        }
        for (int p = 0; p < M->np; p++) {
            double *v = md->v[p];
            v[0] = M->x[p * 3] - o->pos[0];
            v[1] = M->x[p * 3 + 1] - o->pos[1];
            v[2] = M->x[p * 3 + 2] - o->m3->z;
            r = fmax(r, dot3g(v, v));
        }
        md->rad = sqrt(r);
    }
}

static void membTris(Memb *M) { /* 끊어진 연결부에 걸친 삼각형을 뺌 (윗면 · 아랫면) */
    int nx = M->nx;
    for (int P = 0; P < 2 && P < M->md->np; P++) {
        Part3 *pt = &M->md->p[P];
        int n = 0;
        for (int t = 0; t < M->n0[P]; t++) {
            int cell = t / 2, i = cell % nx, j = cell / nx, a = i + j * (nx + 1), e = a + nx + 1, c = a + 1, L[3];
            if (t % 2 == 0) {
                L[0] = M->li[a * 4 + 1];
                L[1] = M->li[e * 4];
            } else {
                L[0] = M->li[a * 4];
                L[1] = M->li[c * 4 + 1];
            }
            L[2] = M->li[a * 4 + 2];
            int ok = 1;
            for (int q = 0; q < 3; q++)
                if (L[q] >= 0 && !M->ok[L[q]]) ok = 0;
            if (!ok) continue;
            memcpy(pt->t[n], M->t0[P][t], sizeof(int) * 3);
            memcpy(pt->uv[n], M->u0[P][t], sizeof(float) * 6);
            n++;
        }
        pt->ntri = n;
    }
}
