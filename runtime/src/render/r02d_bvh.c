/* r02d_bvh.c — 광선 나무 · 그림자 · 둘레 가림 · 조각 면
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- opx.setRayTrace(1): 그림자 광선 — 빛 → 점 선분이 동굴 바위 · 지형 · 3D 모델 삼각형에 막히는지
   최적화 (켰을 때 기준): 빛이 닿는 거리 안의 모델만 · 균일 격자 + 3D DDA + 메일박스 · 가리개가 그대로면 격자 다시
     쓰기 · 결과는 꼭짓점마다 캐시 (빛 · 가리개 · 동굴이 바뀔 때만) ---- */
typedef struct {
    float a[3], e1[3], e2[3];
} RTri;

static unsigned RTgen = 1;
static RTri *RTT;
static int RTn, RTcap;
static unsigned *RTmb, RTstamp;
static int *RTcs, *RTci, RTnc, RTnci, RTnciCap;
static int RTg[3];
static double RTo[3], RTh;
static unsigned RTKEY, SHKEY;
static int DBG_SV, DBG_SL, DBG_DV, DBG_PL;
static double DBG_T[4];

static void rtAdd(const double *A, const double *B, const double *C) {
    if (RTn == RTcap) {
        RTcap = RTcap ? RTcap * 2 : 4096;
        RTT = jb_realloc(RTT, sizeof(RTri) * RTcap);
    }
    RTri *t = &RTT[RTn++];
    for (int q = 0; q < 3; q++) {
        t->a[q] = (float)A[q];
        t->e1[q] = (float)(B[q] - A[q]);
        t->e2[q] = (float)(C[q] - A[q]);
    }
}

/* 움직이는 가리개 (최근 20 프레임 안에 자리 · 회전 · 크기가 바뀐 모델) 는 격자에 넣지 않고 따로: 공 둘레로 먼저 거른
 * 뒤 삼각형 — 멈춘 것들의 캐시를 깨지 않음 */
/* c · r = 이 프레임 공 둘레 · sc · sr = 움직이는 범위 (미리 잡음) */
typedef struct {
    double c[3], r, sc[3], sr;
    int t0, t1;
} RDy;

static unsigned DYNGEN;
static int DYNON = 1;
static RDy *RDY;
static int nRDY, capRDY;
static RTri *RDT;
static int nRDT, capRDT;

/* 바뀐 가리개 기록 (멈춘 무리에 들어오거나 나감 · 공 둘레) — 캐시는 그 둘레를 지나는 꼭짓점 · 빛만 다시 셈 (전부
 * 다시는 빛 · 동굴이 바뀔 때만) */
typedef struct {
    double c[3], r;
} REv;

static REv REV[64];
static unsigned REVN, RTFULL;
static int RTprevNos;

static void rtEvent(const double *c, double r) {
    REv *e = &REV[REVN % 64];
    memcpy(e->c, c, sizeof e->c);
    e->r = r;
    REVN++;
}

/* from 뒤의 기록 중 선분 a → b 가 지나는 것이 있는지 (-1 = 너무 많음) */
static int rtEvHits(unsigned from, const double *a, const double *b) {
    if (REVN - from > 64) return -1;
    double ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, ll = dot3(ab, ab) + 1e-12;
    for (unsigned k = from; k != REVN; k++) {
        const REv *e = &REV[k % 64];
        double ac[3] = {e->c[0] - a[0], e->c[1] - a[1], e->c[2] - a[2]}, t = fmax(0, fmin(1, dot3(ac, ab) / ll)),
               d[3] = {ac[0] - ab[0] * t, ac[1] - ab[1] * t, ac[2] - ab[2] * t};
        if (dot3(d, d) < e->r * e->r) return 1;
    }
    return 0;
}

#define RT_STILL 300 /* ms — 이만큼 그대로면 멈춘 가리개 (격자 · 캐시) */

static void rtBuild(DrawList *dl) {
    nRDY = 0;
    nRDT = 0;
    DYNGEN = 2166136261u;
    if (!OPX_RT || !nOLV) {
        RTn = 0;
        SHKEY = OLKEY;
        return;
    }
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int L = 0; L < nOLV; L++) {
        double r = sqrt(OLV[L].r2);
        for (int q = 0; q < 3; q++) {
            lo[q] = fmin(lo[q], OLV[L].p[q] - r);
            hi[q] = fmax(hi[q], OLV[L].p[q] + r);
        }
    }
    unsigned key = 2166136261u;
    static Obj **OS;
    static int osCap;
    int nos = 0, joins = 0;
    for (int i = 0; i < dl->n; i++) {
        Obj *o = dl->v[i];
        if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->off || o->alpha == 0 || o->ter || o->gas ||
            o->m3->model->cave || o->m3->model->nv < 3)
            continue;
        /* 반지름이 없는 모델 (기본 도형 등) */
        M3 *m = o->m3;
        if (m->model->rad <= 0) {
            double r2 = 0;
            for (int v = 0; v < m->model->nv; v++) r2 = fmax(r2, dot3(m->model->v[v], m->model->v[v]));
            m->model->rad = sqrt(r2);
        }
        double s3[3] = {o->scale[0], o->scale[1], m->sz}, P[3] = {o->pos[0], o->pos[1], m->z},
               R = m->model->rad * fmax(fabs(s3[0]), fmax(fabs(s3[1]), fabs(s3[2])));
        int in = 1;
        for (int q = 0; q < 3; q++)
            if (P[q] + R < lo[q] || P[q] - R > hi[q]) in = 0;
        if (!in) continue;
        double h[10] = {P[0],  P[1],      P[2],      s3[0],     s3[1],
                        s3[2], m->rot[0], m->rot[1], m->rot[2], (double)(size_t)m->model};
        unsigned hh = 2166136261u;
        const unsigned char *b = (const unsigned char *)h;
        for (size_t q = 0; q < sizeof h; q++) hh = (hh ^ b[q]) * 16777619u;
        int nowMs = (int)(long long)perf_now();
        if (hh != m->rtH) {
            m->rtH = hh;
            m->rtStill = nowMs;
        }
        int mov = nowMs - m->rtStill < RT_STILL;
        /* 멈춘 무리에서 나감 */
        if (mov && m->rtIn) {
            double c[3] = {m->rtS[0], m->rtS[1], m->rtS[2]};
            rtEvent(c, m->rtS[3]);
            m->rtIn = 0;
            joins--;
        }
        /* 들어옴 */
        if (!mov && !m->rtIn) {
            rtEvent(P, R * 1.01 + 1e-6);
            m->rtIn = 1;
            for (int q = 0; q < 3; q++) m->rtS[q] = (float)P[q];
            m->rtS[3] = (float)(R * 1.01 + 1e-6);
            joins++;
        }
        if (mov) { /* 움직이는 중: 따로 (이 프레임 삼각형) */
            Model3 *md = m->model;
            if (nRDY == capRDY) {
                capRDY = capRDY ? capRDY * 2 : 32;
                RDY = jb_realloc(RDY, sizeof(RDy) * capRDY);
            }
            RDy *y = &RDY[nRDY++];
            memcpy(y->c, P, sizeof y->c);
            y->r = R * 1.01 + 1e-6;
            y->t0 = nRDT;
            /* 움직이는 범위: 지난 프레임 이동으로 앞을 내다봐 공 하나 · 벗어날 때만 다시 (그동안 그림자 꼭짓점 목록을
             * 그대로 씀) */
            {
                /* 처음 · 순간이동은 속도 없음 */
                double v[3] = {P[0] - m->swP[0], P[1] - m->swP[1], P[2] - m->swP[2]}, sp = sqrt(dot3(v, v));
                if (m->swR <= 0 || sp > R + 2) sp = 0, v[0] = v[1] = v[2] = 0;
                memcpy(m->swP, P, sizeof m->swP);
                double e[3] = {P[0] - m->swC[0], P[1] - m->swC[1], P[2] - m->swC[2]};
                /* 벗어남: 앞으로 갈 공 (이동 × 6 프레임 앞) 과 지금까지의 범위를 합쳐 키움 — 왔다갔다 하는 움직임은
                 * 곧 범위 안에 머묾 · 너무 커지면 (24 넘게) 새로 */
                if (m->swR <= 0 || sqrt(dot3(e, e)) + R * 1.01 > m->swR) {
                    double nc[3], nr = R * 1.05 + fmin(sp * 12, R + 4) + 0.3;
                    for (int q = 0; q < 3; q++) nc[q] = P[q] + v[q] * 6;
                    if (m->swR > 0) {
                        double dd[3] = {nc[0] - m->swC[0], nc[1] - m->swC[1], nc[2] - m->swC[2]},
                               dl = sqrt(dot3(dd, dd));
                        if (dl + nr > m->swR) {
                            double ur = (dl + nr + m->swR) / 2;
                            if (ur <= 3 * R + 6) {
                                double f = dl > 1e-12 ? (ur - m->swR) / dl : 0;
                                for (int q = 0; q < 3; q++) nc[q] = m->swC[q] + dd[q] * f;
                                nr = ur;
                            }
                        } else {
                            memcpy(nc, m->swC, sizeof nc);
                            nr = m->swR;
                        }
                    }
                    memcpy(m->swC, nc, sizeof nc);
                    m->swR = nr;
                    m->swG++;
                }
                memcpy(y->sc, m->swC, sizeof y->sc);
                y->sr = m->swR;
                DYNGEN = (DYNGEN ^ (unsigned)(size_t)m ^ m->swG * 2654435761u) * 16777619u;
            }
            double D = M_PI / 180, cx = cos(m->rot[0] * D), sx = sin(m->rot[0] * D), cy = cos(m->rot[1] * D),
                   sy = sin(m->rot[1] * D), cz = cos(m->rot[2] * D), sz = sin(m->rot[2] * D);
            static double(*DV)[3];
            static int dvCap;
            if (md->nv > dvCap) {
                dvCap = md->nv + 256;
                DV = jb_realloc(DV, sizeof(double) * 3 * dvCap);
            }
            for (int v = 0; v < md->nv; v++) {
                double x = md->v[v][0] * s3[0], yy = md->v[v][1] * s3[1], z = md->v[v][2] * s3[2], t;
                t = x * cz - yy * sz;
                yy = x * sz + yy * cz;
                x = t;
                t = yy * cx - z * sx;
                z = yy * sx + z * cx;
                yy = t;
                t = x * cy + z * sy;
                z = -x * sy + z * cy;
                x = t;
                DV[v][0] = x + P[0];
                DV[v][1] = yy + P[1];
                DV[v][2] = z + P[2];
            }
            for (int pp = 0; pp < md->np; pp++) {
                Part3 *pt = &md->p[pp];
                for (int t = 0; t < pt->ntri; t++) {
                    if (nRDT == capRDT) {
                        capRDT = capRDT ? capRDT * 2 : 1024;
                        RDT = jb_realloc(RDT, sizeof(RTri) * capRDT);
                    }
                    RTri *T = &RDT[nRDT++];
                    const double *A = DV[pt->t[t][0]], *B = DV[pt->t[t][1]], *C = DV[pt->t[t][2]];
                    for (int q = 0; q < 3; q++) {
                        T->a[q] = (float)A[q];
                        T->e1[q] = (float)(B[q] - A[q]);
                        T->e2[q] = (float)(C[q] - A[q]);
                    }
                }
            }
            y->t1 = nRDT;
            continue;
        }
        key = (key ^ hh) * 16777619u;
        if (nos == osCap) {
            osCap = osCap ? osCap * 2 : 256;
            OS = jb_realloc(OS, sizeof(Obj *) * osCap);
        }
        OS[nos++] = o;
    }
    key ^= (unsigned)nos * 2246822519u;
    if (nos != RTprevNos + joins) RTFULL++; /* 기록되지 않은 변화 (지워짐 · 빛 범위 밖으로) → 전부 다시 */
    RTprevNos = nos;
    SHKEY = (OLKEY * 31u) ^ (RTFULL * 0x9e3779b9u) ^ 0x5bd1e995u;
    if (!SHKEY) SHKEY = 1;
    if (key == RTKEY && RTn) return;
    RTKEY = key;
    RTn = 0;
    static double(*WV)[3];
    static int wvCap;
    double blo[3] = {1e30, 1e30, 1e30}, bhi[3] = {-1e30, -1e30, -1e30};
    for (int k = 0; k < nos; k++) {
        Obj *o = OS[k];
        M3 *m = o->m3;
        Model3 *md = m->model;
        if (md->nv > wvCap) {
            wvCap = md->nv + 1024;
            WV = jb_realloc(WV, sizeof(double) * 3 * wvCap);
        }
        double s3[3] = {o->scale[0], o->scale[1], m->sz}, D = M_PI / 180, cx = cos(m->rot[0] * D),
               sx = sin(m->rot[0] * D), cy = cos(m->rot[1] * D), sy = sin(m->rot[1] * D), cz = cos(m->rot[2] * D),
               sz = sin(m->rot[2] * D);
        for (int v = 0; v < md->nv; v++) {
            double x = md->v[v][0] * s3[0], y = md->v[v][1] * s3[1], z = md->v[v][2] * s3[2], t;
            t = x * cz - y * sz;
            y = x * sz + y * cz;
            x = t;
            t = y * cx - z * sx;
            z = y * sx + z * cx;
            y = t;
            t = x * cy + z * sy;
            z = -x * sy + z * cy;
            x = t;
            WV[v][0] = x + o->pos[0];
            WV[v][1] = y + o->pos[1];
            WV[v][2] = z + m->z;
            for (int q = 0; q < 3; q++) {
                blo[q] = fmin(blo[q], WV[v][q]);
                bhi[q] = fmax(bhi[q], WV[v][q]);
            }
        }
        for (int p = 0; p < md->np; p++) {
            Part3 *pt = &md->p[p];
            for (int t = 0; t < pt->ntri; t++) rtAdd(WV[pt->t[t][0]], WV[pt->t[t][1]], WV[pt->t[t][2]]);
        }
    }
    if (!RTn) return;
    for (int q = 0; q < 3; q++) {
        blo[q] = fmax(blo[q], lo[q]) - 0.01;
        bhi[q] = fmin(bhi[q], hi[q]) + 0.01;
        if (bhi[q] <= blo[q]) bhi[q] = blo[q] + 0.02;
    }
    double ext = fmax(bhi[0] - blo[0], fmax(bhi[1] - blo[1], bhi[2] - blo[2]));
    /* 칸 하나에 삼각형 몇 개 · 한 축 64 칸까지 */
    RTh = fmax(ext / 64, cbrt((bhi[0] - blo[0]) * (bhi[1] - blo[1]) * (bhi[2] - blo[2]) / (RTn * 2.0 + 1)));
    for (int q = 0; q < 3; q++) {
        RTo[q] = blo[q];
        RTg[q] = (int)ceil((bhi[q] - blo[q]) / RTh);
        if (RTg[q] < 1) RTg[q] = 1;
        if (RTg[q] > 64) RTg[q] = 64;
    }
    RTnc = RTg[0] * RTg[1] * RTg[2];
    RTcs = jb_realloc(RTcs, sizeof(int) * (RTnc + 1));
    memset(RTcs, 0, sizeof(int) * (RTnc + 1));
    for (int pass = 0; pass < 2; pass++) {
        if (pass) {
            for (int c = 0; c < RTnc; c++) RTcs[c + 1] += RTcs[c];
            RTnci = RTcs[RTnc];
            if (RTnci > RTnciCap) {
                RTnciCap = RTnci + 4096;
                RTci = jb_realloc(RTci, sizeof(int) * RTnciCap);
            }
        }
        static int *fill;
        static int fillCap;
        if (pass) {
            if (RTnc > fillCap) {
                fillCap = RTnc + 256;
                fill = jb_realloc(fill, sizeof(int) * fillCap);
            }
            memcpy(fill, RTcs, sizeof(int) * RTnc);
        }
        for (int t = 0; t < RTn; t++) {
            RTri *T = &RTT[t];
            int c0[3], c1[3];
            for (int q = 0; q < 3; q++) {
                double a = T->a[q], b = a + T->e1[q], c = a + T->e2[q], mn = fmin(a, fmin(b, c)),
                       mx = fmax(a, fmax(b, c));
                c0[q] = (int)floor((mn - RTo[q]) / RTh);
                c1[q] = (int)floor((mx - RTo[q]) / RTh);
                if (c0[q] < 0) c0[q] = 0;
                if (c1[q] >= RTg[q]) c1[q] = RTg[q] - 1;
                if (c1[q] < c0[q]) goto next;
            }
            for (int k = c0[2]; k <= c1[2]; k++)
                for (int j = c0[1]; j <= c1[1]; j++)
                    for (int i = c0[0]; i <= c1[0]; i++) {
                        int c = i + RTg[0] * (j + RTg[1] * k);
                        if (pass) RTci[fill[c]++] = t;
                        else RTcs[c + 1]++;
                    }
        next:;
        }
    }
    RTmb = jb_realloc(RTmb, sizeof(unsigned) * RTn);
    memset(RTmb, 0, sizeof(unsigned) * RTn);
    RTstamp = 0;
    RTgen++;
}

static int rtTri(const RTri *T, const double *o, const double *d, double tmin, double tmax) { /* Möller–Trumbore */
    double p[3] = {d[1] * T->e2[2] - d[2] * T->e2[1], d[2] * T->e2[0] - d[0] * T->e2[2],
                   d[0] * T->e2[1] - d[1] * T->e2[0]},
           det = T->e1[0] * p[0] + T->e1[1] * p[1] + T->e1[2] * p[2];
    if (fabs(det) < 1e-12) return 0;
    double inv = 1 / det, s[3] = {o[0] - T->a[0], o[1] - T->a[1], o[2] - T->a[2]},
           u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) * inv;
    if (u < 0 || u > 1) return 0;
    double q[3] = {s[1] * T->e1[2] - s[2] * T->e1[1], s[2] * T->e1[0] - s[0] * T->e1[2],
                   s[0] * T->e1[1] - s[1] * T->e1[0]},
           v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * inv;
    if (v < 0 || u + v > 1) return 0;
    double t = (T->e2[0] * q[0] + T->e2[1] * q[1] + T->e2[2] * q[2]) * inv;
    return t > tmin && t < tmax;
}

/* 삼각형 우편함 = 스레드마다 (그림자 광선을 여러 스레드로) */
static JB_TLS unsigned *tlMb, tlSt, tlMbG;
static JB_TLS int tlMbN;

/* a = 빛 (빛 둘레 0.3 안은 무시 · 횃불 모델 안의 빛) · b = 점 (끝 0.03 무시) */
static int rtHit(const double *a, const double *b) {
    if (!RTn) return 0;
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L = sqrt(dot3(d, d));
    if (L < 0.35) return 0;
    for (int q = 0; q < 3; q++) d[q] /= L;
    double t0 = 0.3, t1 = L - 0.03, ta = t0, tb = t1; /* 격자 상자와 자름 */
    for (int q = 0; q < 3; q++) {
        double lo = RTo[q], hi = RTo[q] + RTg[q] * RTh;
        if (fabs(d[q]) < 1e-12) {
            if (a[q] < lo || a[q] > hi) return 0;
            continue;
        }
        double u = (lo - a[q]) / d[q], v = (hi - a[q]) / d[q];
        if (u > v) {
            double w = u;
            u = v;
            v = w;
        }
        if (u > ta) ta = u;
        if (v < tb) tb = v;
    }
    if (ta > tb) return 0;
    if (tlMbN < RTn || tlMbG != RTgen) {
        tlMb = jb_realloc(tlMb, sizeof(unsigned) * (RTn ? RTn : 1));
        memset(tlMb, 0, sizeof(unsigned) * (RTn ? RTn : 1));
        tlMbN = RTn;
        tlMbG = RTgen;
        tlSt = 0;
    }
    if (++tlSt == 0) {
        memset(tlMb, 0, sizeof(unsigned) * RTn);
        tlSt = 1;
    }
    unsigned *mb = tlMb, stp = tlSt;
    double p[3];
    int c[3], st[3];
    double tM[3], tD[3];
    for (int q = 0; q < 3; q++) {
        p[q] = a[q] + d[q] * (ta + 1e-9);
        c[q] = (int)floor((p[q] - RTo[q]) / RTh);
        if (c[q] < 0) c[q] = 0;
        if (c[q] >= RTg[q]) c[q] = RTg[q] - 1;
        st[q] = d[q] > 0 ? 1 : -1;
        double nb = RTo[q] + (c[q] + (d[q] > 0)) * RTh;
        tM[q] = fabs(d[q]) < 1e-12 ? 1e30 : (nb - a[q]) / d[q];
        tD[q] = fabs(d[q]) < 1e-12 ? 1e30 : RTh / fabs(d[q]);
    }
    for (int guard = 0; guard < 512; guard++) {
        int cell = c[0] + RTg[0] * (c[1] + RTg[1] * c[2]);
        for (int k = RTcs[cell]; k < RTcs[cell + 1]; k++) {
            int t = RTci[k];
            if (mb[t] == stp) continue;
            mb[t] = stp;
            if (rtTri(&RTT[t], a, d, t0, t1)) return 1;
        }
        int ax = tM[0] < tM[1] ? (tM[0] < tM[2] ? 0 : 2) : (tM[1] < tM[2] ? 1 : 2);
        if (tM[ax] > tb) break;
        c[ax] += st[ax];
        if (c[ax] < 0 || c[ax] >= RTg[ax]) break;
        tM[ax] += tD[ax];
    }
    return 0;
}

static int rtDyn(const double *a,
                 const double *b) { /* 움직이는 가리개: 선분 a (빛) → b 가 공 둘레에 닿을 때만 삼각형 */
    if (!nRDY) return 0;
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L = sqrt(dot3(d, d));
    if (L < 0.35) return 0;
    for (int q = 0; q < 3; q++) d[q] /= L;
    for (int k = 0; k < nRDY; k++) {
        const RDy *y = &RDY[k];
        double e[3] = {y->c[0] - a[0], y->c[1] - a[1], y->c[2] - a[2]}, t = dot3(e, d);
        if (t < -y->r || t > L + y->r) continue;
        double c2 = dot3(e, e) - t * t;
        if (c2 > y->r * y->r) continue;
        for (int i = y->t0; i < y->t1; i++)
            if (rtTri(&RDT[i], a, d, 0.3, L - 0.03)) return 1;
    }
    return 0;
}

/* 꼭짓점 v 의 빛 L 보임 = 캐시 (멈춘 것) && 움직이는 가리개 없음 */
static inline float opxVb(const unsigned long long *bits, int v, int L, const double *w) {
    if (!((bits[v] >> L) & 1)) return 0;
    if (nRDY && DYNON) {
        double a[3], d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, l = sqrt(dot3(d, d)) + 1e-12;
        for (int q = 0; q < 3; q++) a[q] = w[q] + d[q] / l * 0.08;
        if (rtDyn(OLV[L].p, a)) return 0;
    }
    return 1;
}

static int opxShadow(const OLx *L, const double *p) { /* 1 = 그림자 */
    if (nCAVES && cave_blocked(L->p, p)) return 1;
    for (int t = 0; t < nTERS; t++) {
        Terra *T = TERS[t];
        if (T && T->o && !T->o->dead && ter_occluded(T, L->p, p)) return 1;
    }
    return rtHit(L->p, p);
}

static void m3vn(Model3 *md) { /* 꼭짓점 법선 (면 법선 평균 · 한 번) */
    if (md->vn) return;
    md->vn = jb_calloc(sizeof(float) * 3 * (md->nv ? md->nv : 1));
    for (int pp = 0; pp < md->np; pp++) {
        Part3 *pt = &md->p[pp];
        if (!pt->nrm) continue;
        for (int t = 0; t < pt->ntri; t++)
            for (int e = 0; e < 3; e++)
                for (int q = 0; q < 3; q++) md->vn[pt->t[t][e]][q] += pt->nrm[t][e * 3 + q];
    }
    for (int v = 0; v < md->nv; v++) {
        double l = sqrt((double)md->vn[v][0] * md->vn[v][0] + (double)md->vn[v][1] * md->vn[v][1] +
                        (double)md->vn[v][2] * md->vn[v][2]);
        if (l > 1e-9)
            for (int q = 0; q < 3; q++) md->vn[v][q] = (float)(md->vn[v][q] / l);
    }
}

/* 같은 자리 꼭짓점 묶기 (동굴 조각처럼 삼각형마다 꼭짓점을 따로 둔 모델 · 광선을 자리마다 한 번) */
static void m3uq(Model3 *md) {
    if (md->uq) return;
    int n = md->nv;
    md->uq = jb_alloc(sizeof(int) * (n ? n : 1));
    md->uqS = jb_calloc(sizeof(int) * (n + 1));
    md->uqL = jb_alloc(sizeof(int) * (n ? n : 1));
    int cap = 64;
    while (cap < n * 2) cap <<= 1;
    int *ht = jb_alloc(sizeof(int) * cap);
    for (int i = 0; i < cap; i++) ht[i] = -1;
    double sc = md->rad > 0 ? 1e5 / md->rad : 1e5;
    for (int v = 0; v < n; v++) {
        long long kx = llround(md->v[v][0] * sc), ky = llround(md->v[v][1] * sc), kz = llround(md->v[v][2] * sc);
        unsigned long long h = ((unsigned long long)kx * 73856093ull) ^ ((unsigned long long)ky * 19349663ull) ^
                               ((unsigned long long)kz * 83492791ull);
        unsigned q = (unsigned)(h ^ h >> 29) & (cap - 1);
        int r = v;
        while (ht[q] >= 0) {
            int u = ht[q];
            if (llround(md->v[u][0] * sc) == kx && llround(md->v[u][1] * sc) == ky && llround(md->v[u][2] * sc) == kz) {
                r = u;
                break;
            }
            q = (q + 1) & (cap - 1);
        }
        if (r == v) ht[q] = v;
        md->uq[v] = r;
        md->uqS[r + 1]++;
    }
    free(ht);
    for (int v = 0; v < n; v++) md->uqS[v + 1] += md->uqS[v];
    /* 무리 = uqL[uqS[r] .. uqS[r + 1]) (대표 r 이 첫째) */
    int *at = jb_alloc(sizeof(int) * (n ? n : 1));
    memcpy(at, md->uqS, sizeof(int) * (n ? n : 1));
    for (int v = 0; v < n; v++) md->uqL[at[md->uq[v]]++] = v;
    free(at);
}

/* 대표 r 의 무리: 빛마다 광선 한 번 (무리 중 하나라도 빛을 향할 때만) · 꼭짓점마다 자기 법선으로 거름 */
static void opxVisGrp(const Model3 *md, int r, double (*W)[3], const double *s, int useN, unsigned long long *out) {
    const int *g = md->uqL + md->uqS[r];
    int ng = md->uqS[r + 1] - md->uqS[r];
    const double *w = W[r];
    for (int k = 0; k < ng; k++) out[g[k]] = 0;
    for (int L = 0; L < nOLV; L++) {
        double d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, dd = dot3(d, d);
        if (dd > OLV[L].r2) continue;
        unsigned long long face = 0;
        int anyF = 0; /* face 비트 = 무리 안 k 번째가 빛을 향함 (64 개까지 · 넘으면 모두) */
        for (int k = 0; k < ng; k++) {
            int v = g[k];
            int f = !useN || d[0] * md->vn[v][0] / s[0] + d[1] * md->vn[v][1] / s[1] + d[2] * md->vn[v][2] / s[2] > 0;
            if (f) {
                anyF = 1;
                if (k < 64) face |= 1ull << k;
            }
        }
        if (!anyF) continue;
        double dl = sqrt(dd), a[3];
        for (int q = 0; q < 3; q++) a[q] = w[q] + d[q] / (dl + 1e-12) * 0.08;
        if (opxShadow(&OLV[L], a)) continue;
        for (int k = 0; k < ng; k++)
            if (k >= 64 || (face >> k & 1)) out[g[k]] |= 1ull << L;
    }
}

typedef struct {
    const Model3 *md;
    double (*W)[3];
    const double *s;
    int useN;
    unsigned long long *out;
} VGx;

#define VG_S 256 /* 대표를 VG_S 갈래로 엇갈려 나눔 (광선 비용이 고르지 않아서) */

static void vgRun(void *cx, int b0, int b1) {
    VGx *X = cx;
    const Model3 *md = X->md;
    for (int b = b0; b < b1; b++)
        for (int v = b; v < md->nv; v += VG_S)
            if (md->uq[v] == v) opxVisGrp(md, v, X->W, X->s, X->useN, X->out);
}

/* 모델 전체 보임 비트 · 꼭짓점이 많으면 일꾼 스레드로 */
static void opxVisAll(Model3 *md, double (*W)[3], const double *s, int useN, unsigned long long *out) {
    if (useN) m3vn(md);
    m3uq(md);
    VGx X = {md, W, s, useN, out};
    if (md->nv * nOLV < 400) vgRun(&X, 0, VG_S);
    else jb_pfor(VG_S, vgRun, &X, 1);
}

/* 부드러운 모델: 빛을 등진 꼭짓점 (n·l ≤ 0 → 어차피 빛 0) 은 광선 없이 0 */
static void opxVisPtN(const double *w, const float *vn, float *vis) {
    for (int L = 0; L < nOLV; L++) {
        double d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, dd = dot3(d, d);
        if (dd > OLV[L].r2 || d[0] * vn[0] + d[1] * vn[1] + d[2] * vn[2] <= 0) {
            vis[L] = 0;
            continue;
        }
        double dl = sqrt(dd), a[3];
        for (int q = 0; q < 3; q++) a[q] = w[q] + d[q] / (dl + 1e-12) * 0.08;
        vis[L] = opxShadow(&OLV[L], a) ? 0 : 1;
    }
}

/* 점 하나의 빛마다 보임 (0 · 1) · n = 띄울 방향 (없으면 빛 쪽으로) */
static void opxVisPt(const double *w, const double *n, float *vis) {
    for (int L = 0; L < nOLV; L++) {
        double d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, dd = dot3(d, d);
        if (dd > OLV[L].r2) {
            vis[L] = 0;
            continue;
        }
        double dl = sqrt(dd), a[3];
        for (int q = 0; q < 3; q++) a[q] = w[q] + (n ? n[q] * 0.08 : d[q] / (dl + 1e-12) * 0.08);
        vis[L] = opxShadow(&OLV[L], a) ? 0 : 1;
    } /* 멈춘 가리개만 (움직이는 것은 opxVb 에서) */
}

/* 지형 꼭짓점: 빛 보임 캐시 (꼭짓점마다 열쇠 · 닿는 거리 안만 셈) */
static void opxTerVis(const Terra *T, int q, const double *w, const double *n, float *vis) {
    static struct {
        const Terra *T;
        unsigned long long *m;
        unsigned *k, *e;
        size_t n;
    } C[8];

    int c = -1;
    size_t N = (size_t)T->nx * T->nz;
    for (int i = 0; i < 8; i++)
        if (C[i].T == T && C[i].n == N) {
            c = i;
            break;
        }
    if (c < 0) {
        for (int i = 0; i < 8; i++)
            if (!C[i].T || C[i].n != (size_t)C[i].T->nx * C[i].T->nz) {
                c = i;
                break;
            }
        if (c < 0) c = 0;
        free(C[c].m);
        free(C[c].k);
        free(C[c].e);
        C[c].T = T;
        C[c].n = N;
        C[c].m = jb_alloc(sizeof(unsigned long long) * N);
        C[c].k = jb_calloc(sizeof(unsigned) * N);
        C[c].e = jb_calloc(sizeof(unsigned) * N);
    }
    int redo = C[c].k[q] != SHKEY;
    if (!redo && C[c].e[q] != REVN) {
        for (int L = 0; L < nOLV && !redo; L++)
            if (rtEvHits(C[c].e[q], OLV[L].p, w)) redo = 1;
        if (!redo) C[c].e[q] = REVN;
    }
    if (redo) {
        C[c].e[q] = REVN;
        opxVisPt(w, n, vis);
        unsigned long long b = 0;
        for (int L = 0; L < nOLV; L++)
            if (vis[L] > 0) b |= 1ull << L;
        C[c].m[q] = b;
        C[c].k[q] = SHKEY;
    }
    for (int L = 0; L < nOLV; L++) vis[L] = opxVb(&C[c].m[q], 0, L, w);
}
