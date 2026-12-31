/* g11b_box.c — 붙은 상자 묶기 · 상자 물리 명령
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- 붙은 상자 묶기 (타일맵처럼 · 물리만) — 움직이지 않는 축 정렬 상자 중 머티리얼이 같고 면이 딱 붙은 것을 큰 상자
 *   하나로 셈
 *   짝 검사가 줄고 (n² → 몇 개) 이음매에 걸리지 않음 (타일 사이 모서리에 미끄러지던 몸이 턱 걸리던 것) · 부딪힌 상대
 *     (collidedObj) 는 가장 가까운 원래 타일로 돌려 줌
 *   하나짜리 묶음은 원래 오브젝트 그대로 (차례 · 결과가 예전과 같음) · JDH_NO_COL_MERGE=1 = 끔 (시험용) */
/* 3D (jook): 묶은 몸 목록 — 원래 몸 (묶이지 않은 것 · 하나짜리) 은 원래 차례 · 묶인 것은 큰 상자 하나 (가짜 오브젝트)
 * 로 끝에 */
static Obj **JMO;
static Obj *JMS;
static M3 *JMM;
static int nJMS;
static MGrp *JMG;
static unsigned long long JMSig = 1;

static int jookMerged(Obj **B, int nb, Obj ***out) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NO_COL_MERGE") != NULL;
    int ns = 0;
    unsigned long long sig = 1469598103934665603ULL;
    char *st = jb_calloc(nb ? nb : 1);
    for (int i = 0; i < nb; i++) {
        M3 *m = B[i]->m3;
        if (off || m->body != 1 || m->gpar || m->btrig || m->bkin || bodyInvM(B[i]) != 0 || B[i]->soft ||
            (m->brot && (m->rot[0] != 0 || m->rot[1] != 0 || m->rot[2] != 0)))
            continue;
        st[i] = 1;
        ns++;
        double c[3];
        bodyC(B[i], c);
        double v[8] = {c[0], c[1], c[2], m->bsize[0], m->bsize[1], m->bsize[2], m->be, m->bfricSet ? m->bfric : -1};
        sig ^= (unsigned long long)(uintptr_t)B[i];
        sig *= 1099511628211ULL;
        for (int q = 0; q < 8; q++) {
            unsigned long long u;
            memcpy(&u, &v[q], 8);
            sig ^= u;
            sig *= 1099511628211ULL;
        }
    }
    if (ns < 2) {
        free(st);
        *out = B;
        return nb;
    }
    if (sig != JMSig) { /* 바뀌었을 때만 다시 묶음 */
        JMSig = sig;
        for (int g = 0; g < nJMS; g++) free(JMG[g].mem);
        free(JMG);
        free(JMS);
        free(JMM);
        MGrp *G = jb_calloc(sizeof(MGrp) * ns);
        int n = 0;
        for (int i = 0; i < nb; i++)
            if (st[i]) {
                M3 *m = B[i]->m3;
                double c[3];
                bodyC(B[i], c);
                for (int q = 0; q < 3; q++) {
                    G[n].lo[q] = c[q] - m->bsize[q] / 2;
                    G[n].hi[q] = c[q] + m->bsize[q] / 2;
                }
                G[n].key = mgKey(m->be, m->bfricSet ? m->bfric : -1, m->bfricSet);
                if (G[n].key < 0) G[n].key = 1000 + i;
                G[n].mem = jb_alloc(sizeof(int));
                G[n].mem[0] = i;
                G[n].nm = 1;
                n++;
            }
        nJMS = mgMerge(G, n, 3);
        JMG = G;
        JMS = jb_calloc(sizeof(Obj) * nJMS);
        JMM = jb_calloc(sizeof(M3) * nJMS);
        for (int g = 0; g < nJMS; g++) {
            if (G[g].nm < 2) continue;
            Obj *f = B[G[g].mem[0]];
            JMS[g] = *f;
            JMS[g].hits = NULL;
            JMM[g] = *f->m3;
            JMS[g].m3 = &JMM[g];
            char nm[32];
            snprintf(nm, sizeof nm, "\x01jm%d", g);
            JMS[g].id = jb_in(nm);
            for (int q = 0; q < 3; q++) {
                JMM[g].bsize[q] = G[g].hi[q] - G[g].lo[q];
                JMM[g].boff[q] = 0;
                JMM[g].rot[q] = 0;
                JMM[g].bvel[q] = 0;
            }
            JMS[g].pos[0] = (G[g].lo[0] + G[g].hi[0]) / 2;
            JMS[g].pos[1] = (G[g].lo[1] + G[g].hi[1]) / 2;
            JMM[g].z = (G[g].lo[2] + G[g].hi[2]) / 2;
            JMM[g].banch = 1;
        }
    }
    JMO = jb_realloc(JMO, sizeof(Obj *) * (nb + nJMS));
    int k = 0;
    char *grouped = jb_calloc(nb ? nb : 1);
    for (int g = 0; g < nJMS; g++)
        if (JMG[g].nm >= 2)
            for (int q = 0; q < JMG[g].nm; q++)
                if (JMG[g].mem[q] < nb) grouped[JMG[g].mem[q]] = 1;
    for (int i = 0; i < nb; i++)
        if (!grouped[i]) JMO[k++] = B[i];
    for (int g = 0; g < nJMS; g++)
        if (JMG[g].nm >= 2) JMO[k++] = &JMS[g];
    free(grouped);
    free(st);
    *out = JMO;
    return k;
}

static void jookUnmerge(Obj **B, int nb) { /* 큰 상자와 부딪힌 몸: 상대를 가장 가까운 원래 상자로 */
    for (int i = 0; i < nb;
         i++) { /* collidedObjId 목록: 합친 상자 → 접점에 가장 가까운 원래 상자 (그 상자에도 이 몸을) */
        Obj *o = B[i];
        Hits *H = o->hits;
        if (o->m3->bcolN != boxN || !H || H->n != boxN) continue;
        for (int q = H->k - 1; q >= 0; q--) {
            if (H->h[q].id[0] != '\x01') continue;
            int g = atoi(H->h[q].id + 3);
            double w[3] = {o->pos[0] + H->h[q].p[0], o->pos[1] + H->h[q].p[1], o->m3->z + H->h[q].p[2]}, best = 1e300;
            Obj *bo = NULL;
            hitDel(H, q);
            if (g < 0 || g >= nJMS) continue;
            for (int r = 0; r < JMG[g].nm; r++) {
                int j = JMG[g].mem[r];
                if (j >= nb) continue;
                Obj *t = B[j];
                double tc[3], d2 = 0;
                bodyC(t, tc);
                for (int a = 0; a < 3; a++) {
                    double e = fabs(w[a] - tc[a]) - t->m3->bsize[a] / 2;
                    if (e > 0) d2 += e * e;
                }
                if (d2 < best) {
                    best = d2;
                    bo = t;
                }
            }
            if (bo) hitPair3(o, bo, w);
        }
    }
    for (int i = 0; i < nb; i++) {
        M3 *m = B[i]->m3;
        if (m->bcolN != boxN || !m->bcolWith || m->bcolWith[0] != '\x01') continue;
        int g = atoi(m->bcolWith + 3);
        if (g < 0 || g >= nJMS) continue;
        double c[3], best = 1e300;
        Obj *bo = NULL;
        bodyC(B[i], c);
        for (int q = 0; q < JMG[g].nm; q++) {
            int j = JMG[g].mem[q];
            if (j >= nb) continue;
            Obj *t = B[j];
            double tc[3], d2 = 0;
            bodyC(t, tc);
            for (int a = 0; a < 3; a++) {
                double h = t->m3->bsize[a] / 2, e = fabs(c[a] - tc[a]) - h;
                if (e > 0) d2 += e * e;
            }
            if (d2 < best) {
                best = d2;
                bo = t;
            }
        }
        if (bo) {
            m->bcolWith = bo->id;
            bo->m3->bcolN = boxN;
            bo->m3->bcolWith = B[i]->id;
        }
    }
}

/* 선분 a → b 가 축 상자 (가운데 c · 반 크기 hf) 를 지남 (끝 2% 는 뺌) */
static int segBox(const double *a, const double *b, const double *c, const double *hf) {
    double t0 = 0.0, t1 = 0.98;
    for (int k = 0; k < 3; k++) {
        double d = b[k] - a[k], lo = c[k] - hf[k], hi = c[k] + hf[k];
        if (fabs(d) < 1e-12) {
            if (a[k] < lo || a[k] > hi) return 0;
            continue;
        }
        double u = (lo - a[k]) / d, v = (hi - a[k]) / d;
        if (u > v) {
            double t = u;
            u = v;
            v = t;
        }
        if (u > t0) t0 = u;
        if (v < t1) t1 = v;
        if (t0 > t1) return 0;
    }
    return t0 > 1e-6; /* 눈이 상자 안이면 가리지 않은 것으로 */
}

/* jook.setOccludedStatic: 눈 → 몸 가운데 · 윗면이 둘 다 정적 상자 (벽) 나 지형에 막히면 가린 몸 (프레임마다 한 번) */
static void jookHidden(Obj **B, int nb) {
    static double(*SB)[6];
    static int capS;
    int ns = 0;
    for (int i = 0; i < nb; i++) {
        Obj *o = B[i];
        if (o->m3->body != 1 || bodyInvM(o) != 0 || o->m3->btrig) continue;
        if (ns == capS) {
            capS = capS ? capS * 2 : 32;
            SB = jb_realloc(SB, sizeof *SB * capS);
        }
        rwBodyBox(o, SB[ns], SB[ns] + 3);
        ns++;
    }
    for (int i = 0; i < nb; i++) {
        Obj *o = B[i];
        M3 *m = o->m3;
        m->bhid = 0;
        if (bodyInvM(o) == 0 || m->btrig || m->gpar) continue;
        double c[3], hf[3];
        rwBodyBox(o, c, hf);
        double tp[3] = {c[0], c[1] + hf[1], c[2]};
        const double *P2[2] = {c, tp};
        int hid = 1;
        for (int q = 0; q < 2 && hid; q++) {
            int blk = 0;
            for (int s = 0; s < ns && !blk; s++) blk = segBox(CAM3.eye, P2[q], SB[s], SB[s] + 3);
            /* 동굴 안: 지형 높이 대신 동굴 바위로 */
            int inC =
                nCAVES && (cave_in(CAM3.eye[0], CAM3.eye[1], CAM3.eye[2]) || cave_in(P2[q][0], P2[q][1], P2[q][2]));
            for (int t = 0; t < nTERS && !blk && !inC; t++) {
                Terra *T = TERS[t];
                if (T->o && !T->o->dead && live(T->o)) blk = ter_occluded(T, CAM3.eye, P2[q]);
            }
            if (!blk && inC) blk = cave_blocked(CAM3.eye, P2[q]);
            hid = blk;
        }
        m->bhid = (char)hid;
    }
}

static void seaForces(Obj **B, int nb, double h);

/* 부딪힐 수 있는 짝 찾기: 둘레 상자 (여유를 둠) 를 가로로 훑어 겹치는 것만 · 전에는 몸 n 개에 n² / 2 짝을 걸음마다 봄 */
typedef struct {
    int a, b;
} JPr;

typedef struct {
    double lo[3], hi[3], c[3], mg;
} JBx;

typedef struct {
    double x;
    int i;
} JSx;

static JPr *JPR;
static int capJPR;
static JBx *JBX;
static int capJBX;

static int jsxCmp(const void *a, const void *b) {
    double x = ((const JSx *)a)->x, y = ((const JSx *)b)->x;
    if (x != y) return x < y ? -1 : 1;
    return ((const JSx *)a)->i - ((const JSx *)b)->i;
}

static int jpMoved(Obj *o, int i) {
    double c[3];
    bodyC(o, c);
    const JBx *B = &JBX[i];
    for (int q = 0; q < 3; q++)
        if (!(fabs(c[q] - B->c[q]) <= B->mg)) return 1;
    return 0;
}

static int jpHit(const JBx *a, const JBx *b) {
    return a->lo[0] <= b->hi[0] && b->lo[0] <= a->hi[0] && a->lo[2] <= b->hi[2] && b->lo[2] <= a->hi[2] &&
           a->lo[1] <= b->hi[1] && b->lo[1] <= a->hi[1];
}

static int jpFind(Obj **P, int np, const char *fix) { /* 짝의 수 (JPR · 작은 번호부터) · -1 = 전부 훑는 편이 나음 */
    static int off = -1;
    if (off < 0) off = getenv("JDH_NO_JOOK_GRID") != NULL;
    if (off || np < 24) return -1;
    static JSx *D, *F;
    static JPr *T;
    static int *cnt, *big;
    static int capN, capT;
    int nD = 0, nF = 0, nB = 0, n = 0;
    double wsum = 0;
    int wn = 0;
    if (np > capJBX) {
        capJBX = np + np / 2;
        JBX = jb_realloc(JBX, sizeof(JBx) * capJBX);
    }
    if (np + 1 > capN) {
        capN = np + np / 2 + 1;
        D = jb_realloc(D, sizeof(JSx) * capN);
        F = jb_realloc(F, sizeof(JSx) * capN);
        cnt = jb_realloc(cnt, sizeof(int) * capN);
        big = jb_realloc(big, sizeof(int) * capN);
    }
    for (int i = 0; i < np; i++) {
        if (fix[i] == 2) continue;
        M3 *m = P[i]->m3;
        JBx *B = &JBX[i];
        double e[3];
        bodyC(P[i], B->c);
        if (m->body == 2) e[0] = e[1] = e[2] = m->brad;
        else if (m->brot) {
            double R[9];
            rotMat(m->rot, R);
            for (int q = 0; q < 3; q++)
                e[q] = (fabs(R[q * 3] * m->bsize[0]) + fabs(R[q * 3 + 1] * m->bsize[1]) +
                        fabs(R[q * 3 + 2] * m->bsize[2])) /
                       2;
        } else
            for (int q = 0; q < 3; q++) e[q] = fabs(m->bsize[q]) / 2;
        B->mg = fix[i] ? 1e-6 : fmin(e[0], fmin(e[1], e[2])) * 0.3 + 1e-4;
        for (int q = 0; q < 3; q++) {
            double r = e[q] + B->mg + 1e-6 * (1 + fabs(B->c[q]));
            B->lo[q] = B->c[q] - r;
            B->hi[q] = B->c[q] + r;
            if (!(B->hi[q] - B->lo[q] < 1e30)) return -1;
        }
        if (fix[i]) {
            wsum += B->hi[0] - B->lo[0];
            wn++;
        }
    }
    /* 유난히 넓은 붙박이 (바닥 등) 는 따로 — 나머지는 가로 자리로 바로 찾음 */
    double wide = wn ? wsum / wn * 4 : 0, wmax = 0;
    for (int i = 0; i < np; i++) {
        if (fix[i] == 2) continue;
        const JBx *B = &JBX[i];
        double w = B->hi[0] - B->lo[0];
        if (!fix[i]) {
            D[nD].x = B->lo[0];
            D[nD++].i = i;
        } else if (w > wide) big[nB++] = i;
        else {
            if (w > wmax) wmax = w;
            F[nF].x = B->lo[0];
            F[nF++].i = i;
        }
    }
    if (!nD) return 0;
    qsort(D, nD, sizeof(JSx), jsxCmp);
    if (nF) qsort(F, nF, sizeof(JSx), jsxCmp);
#define JPADD(x_, y_) \
    do { \
        int a_ = (x_), b_ = (y_); \
        if (n == capT) { \
            capT = capT ? capT * 2 : 512; \
            T = jb_realloc(T, sizeof(JPr) * capT); \
        } \
        T[n].a = a_ < b_ ? a_ : b_; \
        T[n++].b = a_ < b_ ? b_ : a_; \
    } while (0)
    int f0 = 0;
    for (int k = 0; k < nD; k++) {
        int i = D[k].i;
        const JBx *B = &JBX[i];
        for (int q = k + 1; q < nD && D[q].x <= B->hi[0]; q++)
            if (jpHit(B, &JBX[D[q].i])) JPADD(i, D[q].i);
        for (int q = 0; q < nB; q++)
            if (jpHit(B, &JBX[big[q]])) JPADD(i, big[q]);
        while (f0 < nF && F[f0].x < B->lo[0] - wmax) f0++;
        for (int q = f0; q < nF && F[q].x <= B->hi[0]; q++)
            if (jpHit(B, &JBX[F[q].i])) JPADD(i, F[q].i);
    }
#undef JPADD
    if (n > capJPR) {
        capJPR = n + n / 2;
        JPR = jb_realloc(JPR, sizeof(JPr) * capJPR);
    }
    memset(cnt, 0, sizeof(int) * (np + 1));
    for (int k = 0; k < n; k++) cnt[T[k].a + 1]++;
    for (int i = 0; i < np; i++) cnt[i + 1] += cnt[i];
    for (int k = 0; k < n; k++) JPR[cnt[T[k].a]++] = T[k];
    for (int k = 1; k < n; k++) {
        JPr x = JPR[k];
        int q = k - 1;
        while (q >= 0 && JPR[q].a == x.a && JPR[q].b > x.b) {
            JPR[q + 1] = JPR[q];
            q--;
        }
        JPR[q + 1] = x;
    }
    return n;
}

static void boxStep(void) {
    if (!boxOn) return;
    double now = perf_now(), dt = (now - boxLast) / 1000, rdt = dt;
    boxLast = now;
    if (dt > 0.05) dt = 0.05;
    if (dt <= 0) return;
    Obj **B = NULL;
    int nb = 0, cap = 0;
    static Obj **GS;
    static int nGS, capGS;
    nGS = 0;
    static BCt *CT;
    static int capC;
    static Obj **PL;
    static int nPL, capPL;
    nPL = 0;
    /* 몸이 있는 오브젝트 목록 — 오브젝트 · 명령이 그대로면 다시 훑지 않음 */
    static Obj **BC;
    static int nBC, capBC;
    static unsigned bcGen;
    if (bcGen != OBJ_GEN) {
        nBC = 0;
        FOR_OBJ(o) if (o->kind == OK_M3D && o->m3 && o->m3->body) {
            if (nBC == capBC) {
                capBC = capBC ? capBC * 2 : 64;
                BC = jb_realloc(BC, sizeof(Obj *) * capBC);
            }
            BC[nBC++] = o;
        }
        bcGen = OBJ_GEN;
    }
    for (int bi = 0; bi < nBC; bi++) {
        Obj *o = BC[bi];
        if (o->dead || !o->m3 || !o->m3->body || !live(o)) continue;
        /* 폴리곤 몸 (움직이지 않음) */
        if (o->m3->body == 4) {
            if (o->m3->poly) {
                if (nPL == capPL) {
                    capPL = capPL ? capPL * 2 : 32;
                    PL = jb_realloc(PL, sizeof(Obj *) * capPL);
                }
                polyUpd(o);
                PL[nPL++] = o;
            }
            continue;
        }
        /* 묶음 (맨 위만 움직임) */
        if (o->m3->body == 3) {
            if (!o->m3->gpar && o->m3->grp) {
                if (nGS == capGS) {
                    capGS = capGS ? capGS * 2 : 8;
                    GS = jb_realloc(GS, sizeof(Obj *) * capGS);
                }
                GS[nGS++] = o;
            }
            continue;
        }
        if (nb == cap) {
            cap = cap ? cap * 2 : 32;
            B = jb_realloc(B, sizeof(Obj *) * cap);
        }
        B[nb++] = o;
    }
    for (int i = 0; i < nGS; i++) { /* 코드가 묶음의 자리 · 돌림을 바꿨을 수 있음 · 회전 물리 켜고 끔 */
        M3 *m = GS[i]->m3;
        if (m->brot != JOOK_ROT) {
            m->brot = JOOK_ROT;
            if (!JOOK_ROT) m->bw[0] = m->bw[1] = m->bw[2] = 0;
        }
        grpSync(GS[i]);
    }
    /* setAnchorObj: 지난 프레임부터 코드가 옮긴 만큼이 빠르기 (2 보다 크게 뛰면 순간 이동 · 0) */
    for (int i = 0; i < nb; i++) {
        M3 *m = B[i]->m3;
        if (!m->bkin) continue;
        double c[3];
        bodyC(B[i], c);
        if (m->bkv) {
            double d[3] = {c[0] - m->bkp[0], c[1] - m->bkp[1], c[2] - m->bkp[2]};
            int tp = dot3g(d, d) > 4;
            for (int a = 0; a < 3; a++) m->bvel[a] = tp ? 0 : d[a] / rdt;
        }
        memcpy(m->bkp, c, sizeof c);
        m->bkv = 1;
    }
    /* 구역 바람 (sf.setWind 여섯 칸) */
    if (nRW && !ARCADE) {
        double *gs = nGS ? (grpVelOut(B, nb), grpSnap(B, nb)) : NULL;
        rwBodies3(B, nb, dt);
        grpTake(B, nb, gs);
    }
    /* 회전 물리 (jook.enableColRot) 를 켜고 끈 것을 몸마다 맞춤: 켜면 상자가 모델의 돌림을 따름 (붙은 간격도 모델
     * 좌표로) */
    for (int i = 0; i < nb; i++) {
        M3 *m = B[i]->m3;
        if (m->brot == JOOK_ROT) continue;
        double R[9], l[3];
        rotMat(m->rot, R);
        if (JOOK_ROT) mvRT(R, m->boff, l);
        else {
            mvR(R, m->boff, l);
            m->bw[0] = m->bw[1] = m->bw[2] = 0;
        }
        memcpy(m->boff, l, sizeof l);
        m->brot = JOOK_ROT;
    }
    int wk = wakAny(B, nb), sub = (int)ceil(dt * (wk ? 480 : 240));
    if (sub < 1) sub = 1;
    if (sub > (wk ? 24 : 12)) sub = wk ? 24 : 12;
    double h = dt / sub;
    int moved = 0;
    boxN++;
    if (wk) wakPre(B, nb);
    for (int s = 0; s < sub; s++) {
        for (int i = 0; i < nGS; i++) { /* 묶음: 중력 (중력을 받는 부분의 질량 몫) · 옮기기 · 돌리기 */
            Obj *g = GS[i];
            M3 *m = g->m3;
            if (bodyInvM(g) == 0) continue;
            m->bvel[1] -= BOX_G * boxGrav * h * m->grp->gf;
            if (m->bvel[0] != 0 || m->bvel[1] != 0 || m->bvel[2] != 0) {
                double d[3] = {m->bvel[0] * h, m->bvel[1] * h, m->bvel[2] * h};
                grpMove(g, d);
                moved = 1;
            }
            if (m->brot && (m->bw[0] != 0 || m->bw[1] != 0 || m->bw[2] != 0)) {
                grpSpin(g, h);
                moved = 1;
            }
        }
        for (int i = 0; i < nb; i++) {
            M3 *m = B[i]->m3;
            if (m->gpar || m->btrig || bodyInvM(B[i]) == 0 || sbOf(B[i])) continue;
            if (m->bgrav) m->bvel[1] -= BOX_G * boxGrav * h;
            if (m->bvel[0] != 0 || m->bvel[1] != 0 || m->bvel[2] != 0) {
                double d[3] = {m->bvel[0] * h, m->bvel[1] * h, m->bvel[2] * h};
                bodyMove(B[i], d);
                moved = 1;
            }
            if (m->brot && (m->bw[0] != 0 || m->bw[1] != 0 || m->bw[2] != 0)) {
                bodySpin(B[i], h);
                moved = 1;
            }
        }
        seaForces(B, nb, h); /* jook.setFloat (바다 · 호수) */
        int nc = 0;
        Obj **P;
        int np = jookMerged(B, nb, &P); /* 붙은 정적 상자는 큰 상자 하나로 */
        if (JOOK_HID && s == 0) jookHidden(B, nb);
        char *fix = jb_alloc(np ? np : 1);
        for (int i = 0; i < np; i++) fix[i] = P[i]->m3->btrig || sbOf(P[i]) ? 2 : bodyInvM(P[i]) == 0;
        static Obj **TG;
        static int capTG;
        if (nGS) {
            if (np > capTG) {
                capTG = np;
                TG = jb_realloc(TG, sizeof(Obj *) * np);
            }
            for (int i = 0; i < np; i++) TG[i] = P[i]->m3->gpar ? grpTop(P[i]) : NULL;
        }
        /* 가까운 짝만 (차례는 전부 훑을 때와 같음) · 묶음이 있으면 전부 */
        int nPR = nGS ? -1 : jpFind(P, np, fix), spill = 0, k0 = 0;
        for (int i = 0, j = 0;;) {
            if (nPR >= 0 && !spill) {
                if (k0 == nPR) break;
                i = JPR[k0].a;
                j = JPR[k0].b;
                k0++;
            } else {
                if (++j >= np) {
                    if (++i >= np - 1) break;
                    j = i + 1;
                }
                if (fix[i] == 2 || fix[j] == 2 || (fix[i] && fix[j])) continue;
            }
            /* 가려진 몸: 움직이는 몸끼리는 계산 안 함 */
            if (JOOK_HID && !fix[i] && !fix[j] && (P[i]->m3->bhid || P[j]->m3->bhid)) continue;
            if (nGS && TG[i] && TG[i] == TG[j]) continue; /* 같은 묶음의 부분끼리는 부딪히지 않음 */
            if (P[i]->m3->brot || P[j]->m3->brot) {
                if (nc == capC) {
                    capC = capC ? capC * 2 : 16;
                    CT = jb_realloc(CT, sizeof(BCt) * capC);
                }
                if (bodyPrep(&CT[nc], P[i], P[j], h)) nc++;
            } else bodyResolve(P[i], P[j], h);
            /* 밀려서 여유보다 멀리 감 (드묾) → 남은 짝은 전부 훑음 */
            if (nPR >= 0 && !spill && (jpMoved(P[i], i) || jpMoved(P[j], j))) spill = 1;
        }
        if (nTERS)
            for (int i = 0; i < np; i++) { /* Terra 지형 */
                if (fix[i]) continue;
                for (int t = 0; t < nTERS; t++) {
                    Terra *T = TERS[t];
                    if (!T->o || T->o->dead || !live(T->o)) continue;
                    if (nc == capC) {
                        capC = capC ? capC * 2 : 16;
                        CT = jb_realloc(CT, sizeof(BCt) * capC);
                    }
                    if (terPrep(&CT[nc], P[i], T, h)) nc++;
                }
            }
        if (nPL)
            for (int i = 0; i < np; i++) { /* 폴리곤 몸 */
                if (fix[i]) continue;
                for (int t = 0; t < nPL; t++) {
                    if (PL[t]->m3->btrig) continue;
                    if (nc == capC) {
                        capC = capC ? capC * 2 : 16;
                        CT = jb_realloc(CT, sizeof(BCt) * capC);
                    }
                    if (polyPrep(&CT[nc], P[i], PL[t], h)) nc++;
                }
            }
        free(fix);
        for (int it = 0; it < 12 && nc; it++)
            for (int k = 0; k < nc; k++) bodySolve(&CT[k]);
        if (P != B) jookUnmerge(B, nb);
        if (wk) {
            wakSub(B, nb, h);
            moved = 1;
        }
        /* 묶음도 닿음 (isCollided · collidedObj) */
        for (int i = 0; i < nb; i++)
            if (B[i]->m3->gpar && B[i]->m3->bcolN == boxN) {
                M3 *t = dm(B[i]);
                t->bcolN = boxN;
                t->bcolWith = B[i]->m3->bcolWith;
                if (!t->bfricSet) t->bfric = B[i]->m3->bfricSet ? B[i]->m3->bfric : 0.5;
            }
        /* 묶음의 구름 저항 (닿은 부분의 마찰) */
        for (int i = 0; i < nGS; i++) {
            M3 *m = GS[i]->m3;
            if (!m->brot || m->bcolN != boxN) continue;
            double k = exp(-4 * m->bfric * h);
            for (int a = 0; a < 3; a++) m->bw[a] *= k;
        }
        /* 거의 멈춘 채 닿아 있는 몸: 남은 아주 작은 돌림을 없앰 (천천히 미끄러지며 도는 것 막음) */
        for (int i = 0; i < nb; i++) {
            M3 *m = B[i]->m3;
            if (m->gpar || !m->brot || m->bcolN != boxN) continue;
            if (dot3g(m->bw, m->bw) < 0.02 * 0.02 && dot3g(m->bvel, m->bvel) < 0.03 * 0.03 && 0)
                m->bw[0] = m->bw[1] = m->bw[2] = 0;
            /* 점성 (구름 저항): 닿아 있으면 돌림이 마찰만큼 서서히 줆 (공 · 상자가 끝없이 구르지 않음) */
            {
                double mu = m->bfricSet ? m->bfric : 0.5, k = exp(-4 * mu * h);
                for (int a = 0; a < 3; a++) m->bw[a] *= k;
            }
        }
    }
    if (wk) wakSync(B, nb);
    for (int i = 0; i < nb; i++) { /* 트리거 */
        M3 *m = B[i]->m3;
        if (!m->btrig) continue;
        const char *hit = NULL;
        for (int j = 0; j < nb; j++)
            if (j != i && !B[j]->m3->btrig && bodyOverlapAABB(B[i], B[j])) {
                hit = B[j]->id;
                break;
            }
        if (hit) {
            m->bisTrig = 1;
            m->btrigId = hit;
        } else if (!m->bhold) {
            m->bisTrig = 0;
            m->btrigId = "";
        }
    }
    for (int t = 0; t < nPL; t++) { /* 폴리곤 트리거: 실제 모양과 겹치는 몸 */
        M3 *m = PL[t]->m3;
        if (!m->btrig) continue;
        const char *hit = NULL;
        for (int j = 0; j < nb && !hit; j++) {
            double n3[3], dp, pp[16][3], pq[16];
            if (!B[j]->m3->btrig && polyHit(B[j], PL[t], n3, &dp, pp, pq)) hit = B[j]->id;
        }
        if (hit) {
            m->bisTrig = 1;
            m->btrigId = hit;
        } else if (!m->bhold) {
            m->bisTrig = 0;
            m->btrigId = "";
        }
    }
    if (nGS) grpVelOut(B, nb); /* 부분의 Xvel 등 = 묶음에서 그 자리의 속도 */
    if (nFLS || nGSS) {
        double *gs = nGS ? grpSnap(B, nb) : NULL;
        if (nFLS) {
            fluStep(B, nb, dt);
            moved = 1;
        } /* Fluwery 액체 */
        if (nGSS) gasStep(3, B, nb, dt); /* SteamFunk 3D 기체 */
        if (gs) {
            grpTake(B, nb, gs);
            grpVelOut(B, nb);
        }
    }
    free(B);
    if (moved) redraw();
}

static Obj *bodyOf(Node *c, Env *env) {
    Obj *o = objOf(idArg(c, 0, env), c);
    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    if (o->kind != OK_M3D || !o->m3 || !o->m3->body)
        RT(c, "'%s' 에 jook 몸이 없습니다 (jook.setBox · setBall 로 먼저 붙이십시오)", o->id);
    return o;
}

static Obj *bodyPut(Node *c, Env *env, const char *id, const double *ctr) {
    if (!*id) RT(c, "id 가 비어 있습니다");
    Obj *o = obj_get(id);
    if (o && o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
    if (o && o->kind != OK_M3D) RT(c, "'%s' 은(는) 3D 모델이 아닙니다 (jook 는 obJector 의 3D 모델에 붙음)", id);
    if (o && o->m3 && o->m3->body == 3) RT(c, "'%s' 은(는) 묶음입니다 — 상자 · 공은 부분에 붙입니다", id);
    if (!o) {
        camName(id, c);
        o = obj_new(jb_in(id), OK_M3D);
        o->m3 = jb_calloc(sizeof(M3));
        o->pos[0] = ctr[0];
        o->pos[1] = ctr[1];
        o->m3->z = ctr[2];
        o->scale[0] = o->scale[1] = 1;
        o->m3->sz = 1;
        obj_set(o);
        born(o, c);
    }
    M3 *m = o->m3;
    m->boff[0] = ctr[0] - o->pos[0];
    m->boff[1] = ctr[1] - o->pos[1];
    m->boff[2] = ctr[2] - m->z;
    if (m->body == 4) {
        jp_free(m->poly);
        m->poly = NULL;
        m->banch = 0;
    } /* 폴리곤 몸 → 상자 · 공 */
    if (!boxOn) {
        boxOn = 1;
        boxLast = perf_now();
    }
    (void)env;
    return o;
}

static int boxCall(Node *c, Env *env, const char *n) {
    if (IS("setArcadePhysics")) {
        ARCADE = 1;
        return S_OK;
    }
    /* 유체 · 부피 · 바람 · 파열이 콜라이더에 주는 힘을 끔 (프로그램 전체) */
    if (IS("setOccludedStatic")) {
        JOOK_HID = evn(c->args.v[0], env) != 0;
        if (!JOOK_HID) FOR_OBJ(o) if (o->kind == OK_M3D && o->m3) o->m3->bhid = 0;
        return S_OK;
    } /* 카메라에서 벽 · 지형에 가린 움직이는 몸은 정적 콜라이더와만 부딪힘 (움직이는 몸끼리는 건너뜀 · 처음 켬) */
    if (IS("setGravity")) {
        boxGrav = numArg(c->args.v[0], env);
        return S_OK;
    }
    if (IS("setFloat")) { /* jook.setFloat("id", 밀도 비율) — 바다 · 호수에 뜸 (몸 밀도 ÷ 물 밀도 · 0 = 끔) */
        needObj(c);
        const char *in = jb_in(idArg(c, 0, env));
        Obj *o = obj_get(in);
        double r = numArg(c->args.v[1], env);
        if (!o || o->dead || !o->m3 || !o->m3->body)
            RT(c->args.v[0], "'%s' 은(는) jook 몸이 아닙니다 (jook.setBox · setBall 로 먼저)", in);
        if (!(r >= 0 && r <= 100))
            RT(c->args.v[1], "밀도 비율은 0 ~ 100 입니다 (0 = 끔 · 1 보다 작으면 뜸 · 받은 값: %g)", r);
        o->m3->bflt = r;
        if (!boxOn) {
            boxOn = 1;
            boxLast = perf_now();
        }
        return S_OK;
    }
    /* 모든 jook 몸의 회전 물리 켜기 · 끄기 (처음 끔) */
    if (IS("enableColRot")) {
        JOOK_ROT = evn(c->args.v[0], env) != 0;
        return S_OK;
    }
    if (IS("setBoxVisible")) {
        BOX_VIS = evn(c->args.v[0], env) != 0;
        redraw();
        return S_OK;
    }
    needObj(c);
    if (IS("setBox") || IS("setTrigger")) {
        double p[3], sz[3];
        mat13(c->args.v[0], env, p);
        mat13(c->args.v[1], env, sz);
        for (int q = 0; q < 3; q++)
            if (!(sz[q] > 0)) RT(c->args.v[1], "크기는 0 보다 커야 합니다");
        Obj *o = bodyPut(c, env, idArg(c, 2, env), p);
        M3 *m = o->m3;
        m->body = 1;
        memcpy(m->bsize, sz, sizeof sz);
        if (IS("setTrigger") && m->gpar)
            RT(c, "'%s' 은(는) 묶음 '%s' 의 부분이라 트리거로 바꿀 수 없습니다", o->id, m->gpar->id);
        if (IS("setTrigger")) {
            m->btrig = 1;
            m->bhold = evn(c->args.v[3], env) != 0;
            m->bisTrig = 0;
            m->btrigId = "";
        } else {
            double e = numArg(c->args.v[3], env);
            if (!(e >= 0 && e <= 1)) RT(c->args.v[3], "탄성계수는 0 ~ 1 입니다");
            m->be = e;
            m->bgrav = evn(c->args.v[4], env) != 0;
            m->btrig = 0;
        }
        if (m->gpar) grpCalcUp(o);
        redraw();
        return S_OK;
    }
    if (IS("setBall")) {
        double p[3];
        mat13(c->args.v[0], env, p);
        double r = numArg(c->args.v[1], env);
        if (!(r > 0)) RT(c->args.v[1], "반지름은 0 보다 커야 합니다");
        Obj *o = bodyPut(c, env, idArg(c, 2, env), p);
        M3 *m = o->m3;
        double e = numArg(c->args.v[3], env);
        if (!(e >= 0 && e <= 1)) RT(c->args.v[3], "탄성계수는 0 ~ 1 입니다");
        m->body = 2;
        m->brad = r;
        m->be = e;
        m->bgrav = evn(c->args.v[4], env) != 0;
        m->btrig = 0;
        if (m->gpar) grpCalcUp(o);
        redraw();
        return S_OK;
    }
    if (IS("setMaterial")) {
        matSet(c, env);
        return S_OK;
    }
    if (IS("setPolygon") ||
        IS("setPolyTrigger")) { /* jook.setPolygon("id", "hull" | "mesh") — 모델 모양 그대로의 움직이지 않는 몸 · setPolyTrigger = 닿음만 알림 */
        const char *id = idArg(c, 0, env);
        Obj *o = obj_get(id);
        if (o && o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
        if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->model || o->ter || o->gas || o->m3->grp || !o->m3->model->nv)
            RT(c->args.v[0], "'%s' 은(는) 모양이 있는 3D 모델이 아닙니다 (폴리곤 몸은 모델의 꼭짓점 · 삼각형으로 만듦)",
               id);
        if (o->m3->gpar)
            RT(c->args.v[0],
               "'%s' 은(는) 묶음 '%s' 의 부분이라 폴리곤 몸으로 바꿀 수 없습니다 (폴리곤 몸은 움직이지 않음)", o->id,
               o->m3->gpar->id);
        if (o->soft) RT(c->args.v[0], "'%s' 은(는) 말랑한 몸 (wakppuBall) 이라 폴리곤 몸으로 바꿀 수 없습니다", o->id);
        char *k = strArg(c->args.v[1], env);
        int mode = !strcmp(k, "hull") ? 3 : !strcmp(k, "mesh") ? 4 : 0;
        free(k);
        if (!mode)
            RT(c->args.v[1], "모양은 \"hull\" (볼록 껍질 · 사실화) 또는 \"mesh\" (삼각형 그대로 · 극사실화) 입니다");
        gfx_poly_set(o, mode);
        M3 *m = o->m3;
        if (IS("setPolyTrigger")) {
            m->btrig = 1;
            m->bhold = evn(c->args.v[2], env) != 0;
            m->bisTrig = 0;
            m->btrigId = "";
        } else m->btrig = 0;
        redraw();
        return S_OK;
    }
    /* 고무막: setAdvMate (촘촘함 · 연결부 수 · 장력 한계) */
    if (IS("setObjMaterialAs") && membOf(jb_in(idArg(c, 0, env)))) {
        membMat(c, env);
        return S_OK;
    }
    /* Fluwery 액체: 밀도 · 점성 · 표면장력 */
    if (IS("setObjMaterialAs") && fluOf(jb_in(idArg(c, 0, env)))) {
        fluMat(c, env);
        return S_OK;
    }
    if (IS("groupizeObj")) { /* jook.groupizeObj("a", "b", …) as ("묶음") — 한 몸 (복합 강체) 으로 */
        const char *gid = c->asName ? jb_in(c->asName) : NULL;
        if (!gid || !*gid)
            RT(c,
               "groupizeObj 는 묶음 id 를 as (\"id\") 로 정합니다 (예: jook.groupizeObj(\"a\", \"b\") as (\"car\");)");
        if (obj_get(gid)) RT(c, "id '%s' 은(는) 이미 있습니다 — 묶음 id 는 새 이름으로 씁니다", gid);
        int n = c->args.n;
        Obj **ch = jb_alloc(sizeof(Obj *) * (n ? n : 1));
        for (int i = 0; i < n; i++) {
            const char *id = idArg(c, i, env);
            Obj *o = obj_get(id);
            if (o && o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
            if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->body) {
                free(ch);
                RT(c->args.v[i],
                   "'%s' 에 jook 몸이 없습니다 (jook.setBox · setBall 로 먼저 붙이거나, 묶음 id 를 씁니다)", id);
            }
            if (o->m3->gpar) {
                free(ch);
                RT(c->args.v[i], "'%s' 은(는) 이미 묶음 '%s' 에 들어 있습니다 (먼저 jook.separateObj(\"%s\");)", o->id,
                   o->m3->gpar->id, o->m3->gpar->id);
            }
            if (o->m3->btrig) {
                free(ch);
                RT(c->args.v[i], "'%s' 은(는) 트리거라 묶을 수 없습니다", o->id);
            }
            if (o->m3->bkin) {
                free(ch);
                RT(c->args.v[i], "'%s' 은(는) setAnchorObj 로 코드가 움직이는 몸이라 묶을 수 없습니다", o->id);
            }
            if (o->soft) {
                free(ch);
                RT(c->args.v[i], "'%s' 은(는) 말랑한 몸 (wakppuBall) 이라 묶을 수 없습니다", o->id);
            }
            for (int j = 0; j < i; j++)
                if (ch[j] == o) {
                    free(ch);
                    RT(c->args.v[i], "'%s' 이(가) 두 번 있습니다", o->id);
                }
            ch[i] = o;
        }
        grpMake(c, gid, ch, n);
        return S_OK;
    }
    if (IS("separateObj")) { /* 묶음 풀기 — 한 겹만 (하위 묶음은 남음) */
        const char *id = idArg(c, 0, env);
        Obj *g = obj_get(id);
        if (!g || g->kind != OK_M3D || !g->m3 || g->m3->body != 3 || !g->m3->grp)
            RT(c->args.v[0], "'%s' 은(는) 묶음이 아닙니다 (jook.groupizeObj(…) as (\"id\"); 로 만든 것만 풂)", id);
        grpSplit(g);
        obj_delete(g->id);
        redraw();
        return S_OK;
    }
    Obj *o = bodyOf(c, env);
    M3 *m = o->m3;
    /* 묶인 부분: 묶음 전체를 */
    if (m->gpar && (IS("setVelocity") || IS("setSpin") || IS("setVelocityX") || IS("setVelocityY") ||
                    IS("setVelocityZ") || IS("push") || IS("setAnchor"))) {
        o = grpTop(o);
        m = o->m3;
    }
    if (m->body == 3) {
        JGrp *G = m->grp;
        if (IS("setFriction")) {
            double f = numArg(c->args.v[1], env);
            if (!(f >= 0)) RT(c->args.v[1], "마찰계수는 0 이상입니다 (0 = 미끄러움)");
            grpFric(o, f);
            return S_OK;
        }
        if (IS("setAnchor")) {
            G->uanch = evn(c->args.v[1], env) != 0;
            grpCalc(o);
            grpCalcUp(o);
            if (m->banch) m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0;
            return S_OK;
        }
        if (!IS("setVelocity") && !IS("setSpin") && !IS("setVelocityX") && !IS("setVelocityY") && !IS("setVelocityZ") &&
            !IS("push"))
            RT(c,
               "묶음 '%s' 에는 %s 를 쓸 수 없습니다 — 부분마다 쓰거나 jook.separateObj 로 푼 뒤 씁니다 (묶음에는 setVelocity · setSpin · push · setAnchor · setFriction)",
               o->id, c->name);
    }
    if (m->gpar && (IS("setAnchorObj")))
        RT(c, "'%s' 은(는) 묶음 '%s' 의 부분이라 setAnchorObj 를 쓸 수 없습니다", o->id, m->gpar->id);
    if (IS("setObjMaterialAs")) {
        PhysMat *t = matOf(c, env, 1);
        if (t->adv && t->acon && t->acon != 6 && t->acon != 18 && t->acon != 26)
            RT(c->args.v[1],
               "말랑한 몸의 연결부 수는 6 · 18 · 26 입니다 (머티리얼 '%s' 은(는) %d 입니다 — 4 · 8 은 고무막용)", t->id,
               t->acon);
        if (m->gpar && t->adv)
            RT(c->args.v[1], "'%s' 은(는) 묶음 '%s' 의 부분이라 말랑한 머티리얼을 입힐 수 없습니다", o->id,
               m->gpar->id);
        m->bfric = t->f;
        m->bfricSet = 1;
        m->bdens = t->d;
        m->bmass = 0;
        m->be = t->e;
        softAttach(o, t);
        if (m->gpar) grpCalcUp(o);
        return S_OK;
    }
    /* 무게 중심 (몸 가운데 기준 · 모델을 돌리기 전 좌표) — 회전 물리는 jook.enableColRot(true) 로 켬 */
    if (IS("setCenter") || IS("setMassCenter")) {
        double v[3];
        mat13(c->args.v[1], env, v);
        memcpy(m->bcom, v, sizeof v);
        if (m->gpar) grpCalcUp(o);
        return S_OK;
    }
    if (IS("setVelocity")) {
        mat13(c->args.v[1], env, m->bvel);
        return S_OK;
    }
    /* 각속도 (도/초 · 세계 축) — 회전 물리가 켜진 몸만 돎 */
    if (IS("setSpin")) {
        double w[3];
        mat13(c->args.v[1], env, w);
        for (int q = 0; q < 3; q++) m->bw[q] = w[q] * D2R;
        return S_OK;
    }
    if (IS("setVelocityX") || IS("setVelocityY") || IS("setVelocityZ")) {
        double v = numArg(c->args.v[1], env);
        if (!isfinite(v)) RT(c->args.v[1], "속도가 수가 아닙니다");
        m->bvel[n[11] - 'X'] = v;
        return S_OK;
    }
    /* 충격량 (질량 × 속도) — 무거우면 덜 움직임 */
    if (IS("push")) {
        double J[3];
        mat13(c->args.v[1], env, J);
        double im = bodyInvM(o);
        for (int q = 0; q < 3; q++) m->bvel[q] += J[q] * im;
        return S_OK;
    }
    if (IS("setFriction")) {
        double f = numArg(c->args.v[1], env);
        if (!(f >= 0)) RT(c->args.v[1], "마찰계수는 0 이상입니다 (0 = 미끄러움)");
        m->bfric = f;
        m->bfricSet = 1;
        return S_OK;
    }
    /* 이미 소프트바디면 입자 질량도 (setSoftBody 다음에 불러도) */
    if (IS("setMass")) {
        double ms = numArg(c->args.v[1], env);
        if (!(ms > 0)) RT(c->args.v[1], "질량은 0 보다 커야 합니다");
        m->bmass = ms;
        {
            SB *b = sbOf(o);
            if (b) b->im = bodyInvM(o) * b->np;
        }
        if (m->gpar) grpCalcUp(o);
        return S_OK;
    }
    /* 물리가 움직이지 않음 · 코드 (setModelPos · moveEase) 로 옮긴 빠르기로 다른 몸을 밂 · 끄면 그 빠르기로 날아감 */
    if (IS("setAnchorObj")) {
        int on = evn(c->args.v[1], env) != 0;
        if (on && !m->bkin) {
            m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0;
            m->bkv = 0;
        }
        m->bkin = on;
        return S_OK;
    }
    if (IS("setAnchor")) {
        m->banch = evn(c->args.v[1], env) != 0;
        if (m->banch) m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0;
        return S_OK;
    }
    return S_OK;
}
