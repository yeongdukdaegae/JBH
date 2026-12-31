/* render/r05e_after.c — 잔상 (opx.setObjAfI("id", 켬, 진하기, 남는 시간, 간격))
 *   마지막으로 찍은 모습에서 간격 (화면 픽셀) 만큼 움직일 때마다 그 모습을 찍어 두고, 나이가 들수록 옅은 사본으로
 *     그림 (그림자 · 충돌 없음)
 *   한 프레임에 간격보다 많이 움직이면 지난 프레임과 지금 사이를 이어 간격마다 찍음 — 빨라도 느려도 사이가 같음
 *   잰 거리 = 자리를 옮기는 동안은 자리만 · 제자리에서는 돌림 (가장자리가 움직인 거리) · 크기 · 뼈 가운데 가장 큰 것
 *     · 3D 는 그 물체의 거리에서 화면에 보이는 픽셀
 *   2D = 오브젝트의 자세를 잠깐 바꿔 원래 그리기를 그대로 부름 · 3D = 사본 Obj · M3 (캐시는 사본 것) 를 그리기 고리
 *     끝에 더함 */
#define AF_N 64
#define AF_JUMP 400 /* 한 프레임에 이보다 멀리 (픽셀) 옮기면 순간 이동 — 사이를 잇지 않음 */
#define AF_BASE 0x10000000

/* p = x y z · 크기 셋 · 2D 각도 · 3D 각도 셋 · q = 뼈 팔레트 (np × 12) + 관절 자리 (nj × 3) */
typedef struct {
    double t, p[10], rad;
    float *q;
    int np, nj;
} AfP;

typedef struct {
    AfP p;
    Obj *g;
    int up;
} AfS; /* g = 3D 사본 (자리가 바뀌어도 같이 옮김) · up = 팔레트를 사본에 옮겨 둠 */

/* s = 오래된 것부터 · last = 마지막에 찍은 모습 · prev = 지난 프레임 */
typedef struct AfI {
    const char *id;
    double str, sec;
    int gap;
    AfP last, prev;
    int has, n;
    AfS s[AF_N];
} AfI;

static Obj **AFO;
static int nAF, capAF, AF_IN;
static Obj **AFV;
static int nAFV, capAFV;

void rd_afi_get(const Obj *o, double *v) {
    v[0] = o->afi ? o->afi->str : 0;
    v[1] = o->afi ? o->afi->sec : 0;
    v[2] = o->afi ? o->afi->gap : 0;
}

static void afFreeG(Obj *g) {
    if (!g) return;
    M3 *m = g->m3;
    if (m) {
        free(m->fco);
        free(m->svm);
        free(m->slc);
        free(m->dvl);
        free(m->dvf);
        SkAnim *a = m->sa;
        if (a) {
            for (int p = 0; p < a->cm.np && a->cm.p; p++) {
                if (a->cm.p[p].fnrm != a->cm.p[p].nrm) free(a->cm.p[p].fnrm);
                free(a->cm.p[p].nrm);
            }
            free(a->cm.p);
            free(a->cm.v);
            free(a->cm.vn);
            free(a->cm.uq);
            free(a->cm.uqS);
            free(a->cm.uqL);
            free(a->pal);
            free(a);
        }
        free(m);
    }
    free(g);
}

static void afDrop(AfI *A) {
    for (int i = 0; i < AF_N; i++) {
        free(A->s[i].p.q);
        afFreeG(A->s[i].g);
    }
    free(A->last.q);
    free(A->prev.q);
    free(A);
}

void rd_afi_set(Obj *o, double str, double sec, int gap) {
    if (str <= 0) {
        if (o->afi) {
            for (int i = 0; i < nAF; i++)
                if (AFO[i] == o) {
                    AFO[i] = AFO[--nAF];
                    break;
                }
            afDrop(o->afi);
            o->afi = NULL;
        }
        return;
    }
    if (!o->afi) {
        o->afi = jb_calloc(sizeof(AfI));
        o->afi->id = o->id;
        if (nAF == capAF) {
            capAF = capAF ? capAF * 2 : 16;
            AFO = jb_realloc(AFO, sizeof(Obj *) * capAF);
        }
        AFO[nAF++] = o;
    }
    o->afi->str = str;
    o->afi->sec = sec;
    o->afi->gap = gap;
}

static void afTake(const Obj *o, AfP *d, double now) { /* 지금 모습 */
    const M3 *m = o->kind == OK_M3D ? o->m3 : NULL;
    const SkAnim *a = m ? SKA(m) : NULL;
    double *p = d->p;
    d->t = now;
    memset(p, 0, sizeof d->p);
    p[0] = o->pos[0];
    p[1] = o->pos[1];
    p[3] = o->scale[0];
    p[4] = o->scale[1];
    p[6] = o->angle;
    if (m) {
        p[2] = m->z;
        p[5] = m->sz;
        for (int q = 0; q < 3; q++) p[7 + q] = m->rot[q];
    }
    d->rad = m ? (m->model ? a ? a->cm.rad : m->model->rad : 0) : 0;
    int np = a ? a->md->sk->np : 0, nj = a ? gfx_sk_joints(a, NULL) : 0;
    if (np != d->np || nj != d->nj) {
        free(d->q);
        d->q = np ? jb_alloc(sizeof(float) * (np * 12 + nj * 3)) : NULL;
        d->np = np;
        d->nj = nj;
    }
    if (np) {
        memcpy(d->q, a->pal, sizeof(float) * 12 * np);
        gfx_sk_joints(a, d->q + np * 12);
    }
}

static void afLerp(AfP *d, const AfP *a, const AfP *b, double u) { /* d = a → b 의 u (뼈 구성이 다르면 b) */
    d->t = a->t + (b->t - a->t) * u;
    d->rad = b->rad;
    for (int k = 0; k < 10; k++)
        d->p[k] = a->p[k] + (k < 6 ? b->p[k] - a->p[k] : remainder(b->p[k] - a->p[k], 360)) * u;
    if (b->np != d->np || b->nj != d->nj) {
        free(d->q);
        d->q = b->np ? jb_alloc(sizeof(float) * (b->np * 12 + b->nj * 3)) : NULL;
        d->np = b->np;
        d->nj = b->nj;
    }
    int n = b->np * 12 + b->nj * 3, sm = a->np == b->np && a->nj == b->nj;
    for (int k = 0; k < n; k++) d->q[k] = sm ? (float)(a->q[k] + (b->q[k] - a->q[k]) * u) : b->q[k];
}

/* 두 모습 사이 (화면 픽셀) · k = 단위 하나의 픽셀 */
static double afDist(const AfP *a, const AfP *b, int d3, double k, int posOnly) {
    const double *p = a->p, *q = b->p, r = d3 ? (b->rad > 0 ? b->rad : 0.866) : 0.5;
    double sx = fabs(q[3]), sy = fabs(q[4]), sz = d3 ? fabs(q[5]) : 0,
           R = d3 ? r * fmax(sx, fmax(sy, sz)) : r * hypot(sx, sy);
    double mv = sqrt((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]));
    if (posOnly) return mv * k;
    double an = 0;
    for (int i = 6; i < 10; i++) {
        double e = remainder(q[i] - p[i], 360) * D2R;
        an += e * e;
    }
    mv = fmax(mv, 2 * sin(fmin(sqrt(an), 3.14159) / 2) * R);
    for (int i = 3; i < 6; i++) mv = fmax(mv, fabs(p[i] - q[i]) * r);
    if (a->nj && a->nj == b->nj) {
        const float *x = a->q + a->np * 12, *y = b->q + b->np * 12;
        double e2 = 0;
        for (int i = 0; i < a->nj * 3; i += 3) {
            double e = 0;
            for (int c = 0; c < 3; c++) {
                double v = (x[i + c] - y[i + c]) * q[3 + c];
                e += v * v;
            }
            if (e > e2) e2 = e;
        }
        mv = fmax(mv, sqrt(e2));
    }
    return mv * k;
}

/* 그 물체 자리의 단위 하나 = 화면 픽셀 몇 개 (3D 는 멀수록 작음 · 눈 뒤는 가장 가까운 거리로) */
static double afPx(const Obj *o) {
    if (o->kind != OK_M3D) return 1;
    double d[3] = {o->pos[0] - C3E[0], o->pos[1] - C3E[1], o->m3->z - C3E[2]}, z = dot3(d, C3F);
    return C3f / fmax(z, NEAR3) / (TX_d > 0 ? TX_d : 1);
}

static void afPop(AfI *A, int d) { /* 오래된 d 개를 뺌 — 3D 사본은 뒤로 돌려 다시 씀 */
    if (d <= 0) return;
    static AfS tmp[AF_N];
    for (int i = 0; i < d; i++) {
        free(A->s[i].p.q);
        memset(&A->s[i].p, 0, sizeof(AfP));
        A->s[i].up = 0;
    }
    memcpy(tmp, A->s, sizeof(AfS) * d);
    memmove(A->s, A->s + d, sizeof(AfS) * (AF_N - d));
    memcpy(A->s + AF_N - d, tmp, sizeof(AfS) * d);
    A->n -= d;
}

/* 프레임마다: 지워진 오브젝트를 빼고 · 다 옅어진 것을 버리고 · 간격만큼 움직인 자리마다 찍음 */
static void afTick(void) {
    static double last;
    double now = perf_now();
    if (!nAF || now == last) return;
    last = now;
    int busy = 0;
    for (int i = 0; i < nAF; i++) {
        Obj *o = AFO[i];
        AfI *A = o->afi;
        int d3 = o->kind == OK_M3D;
        if (o->dead || gfx_obj(A->id) != o) {
            afDrop(A);
            o->afi = NULL;
            AFO[i--] = AFO[--nAF];
            continue;
        }
        int d = 0;
        while (d < A->n && now - A->s[d].p.t >= A->sec * 1000) d++;
        afPop(A, d);
        if (!gfx_shown(o) || o->soft || o->gas || o->ter || o->alpha == 0 || (d3 && (!o->m3 || !o->m3->model)))
            A->has = 0;
        /* 무거운 모델은 사본 수를 줄임 */
        else {
            static AfP cur, mid;
            afTake(o, &cur, now);
            double k = afPx(o);
            int nv = d3 ? o->m3->model->nv : 0, mx = nv > 60000 ? 6 : nv > 15000 ? 12 : nv > 4000 ? 32 : AF_N;
            if (!A->has || afDist(&A->prev, &cur, d3, k, 1) > AF_JUMP) {
                afTake(o, &A->last, now);
                A->has = 1;
            } else {
                int po = afDist(&A->prev, &cur, d3, k, 1) >= 0.25;
                double u0 = 0;
                for (int c = 0; c < AF_N && afDist(&A->last, &cur, d3, k, po) >= A->gap; c++) {
                    double lo = u0, hi = 1;
                    for (int b = 0; b < 12; b++) {
                        double u = (lo + hi) / 2;
                        afLerp(&mid, &A->prev, &cur, u);
                        if (afDist(&A->last, &mid, d3, k, po) >= A->gap) hi = u;
                        else lo = u;
                    }
                    u0 = hi;
                    afLerp(&A->last, &A->prev, &cur, u0);
                    if (A->n >= mx) afPop(A, A->n - mx + 1);
                    AfS *s = &A->s[A->n++];
                    afLerp(&s->p, &A->prev, &cur, u0);
                    s->up = 0;
                }
            }
            afTake(o, &A->prev, now);
        }
        if (A->n) busy = 1;
    }
    if (busy) jdh__redraw(); /* 옅어지는 동안 계속 다시 그림 */
}

static int afAlpha(const Obj *o, const AfP *s, double now) {
    double a = o->afi->str * (1 - (now - s->t) / (o->afi->sec * 1000));
    return a <= 0 ? 0 : (int)((o->alpha < 0 ? 255 : o->alpha) * fmin(1, a) + 0.5);
}

static void drawOB(Obj *o, double vx, double vy, double vw, double vh, int ui);

static void afDraw2(Obj *o, double vx, double vy, double vw, double vh, int ui) {
    if (o->kind >= OK_M3D || o->off) return;
    double now = perf_now();
    AF_IN = 1;
    const AfP *c = &o->afi->prev;
    double p0 = o->pos[0], p1 = o->pos[1], s0 = o->scale[0], s1 = o->scale[1], an = o->angle;
    int al = o->alpha, gl = o->hasGlow, fz = o->frz;
    for (int i = 0; i < o->afi->n; i++) {
        const AfP *s = &o->afi->s[i].p;
        if (afDist(s, c, 0, 1, 0) < 0.5) continue;
        o->alpha = al;
        int a = afAlpha(o, s, now);
        if (a < 2) continue;
        o->pos[0] = s->p[0];
        o->pos[1] = s->p[1];
        if (o->kind != OK_TEXT) {
            o->scale[0] = s->p[3];
            o->scale[1] = s->p[4];
        }
        o->angle = s->p[6];
        o->alpha = a;
        o->hasGlow = 0;
        drawOB(o, vx, vy, vw, vh, ui);
        o->pos[0] = p0;
        o->pos[1] = p1;
        o->scale[0] = s0;
        o->scale[1] = s1;
        o->angle = an;
        o->alpha = al;
        o->hasGlow = gl;
    }
    o->frz = fz;
    AF_IN = 0;
}

static void afGather3(void) { /* AFV = 이번 프레임에 그릴 3D 사본들 */
    nAFV = 0;
    double now = perf_now();
    for (int i = 0; i < nAF; i++) {
        Obj *o = AFO[i];
        if (o->kind != OK_M3D || !o->m3 || !o->m3->model || !gfx_shown(o)) continue;
        AfI *A = o->afi;
        double k = afPx(o);
        for (int n = 0; n < A->n; n++) {
            AfS *e = &A->s[n];
            const AfP *s = &e->p;
            if (afDist(s, &A->prev, 1, k, 0) < 0.5) continue;
            int a = afAlpha(o, s, now);
            if (a < 2) continue;
            Obj *g = e->g;
            if (!g) {
                g = e->g = jb_calloc(sizeof(Obj));
                g->m3 = jb_calloc(sizeof(M3));
            }
            M3 *m = g->m3, K = *m;
            *g = *o;
            g->m3 = m;
            *m = *o->m3;
            int same = K.model == m->model && K.fids == m->fids && K.nf == m->nf;
            m->svm = K.svm;
            m->svN = K.svN;
            m->svKey = same ? K.svKey : 0;
            m->fco = K.fco;
            m->fcg = same ? K.fcg : 0;
            m->slc = K.slc;
            m->slcKey = 0;
            m->dvl = K.dvl;
            m->ndvl = K.ndvl;
            m->cdvl = K.cdvl;
            m->dvf = K.dvf;
            m->dvKey = 0;
            m->lodCur = m->lodPrev = 0;
            m->sa = K.sa;
            g->afi = NULL;
            g->rc = NULL;
            g->alpha = a;
            g->pos[0] = s->p[0];
            g->pos[1] = s->p[1];
            m->z = s->p[2];
            g->scale[0] = s->p[3];
            g->scale[1] = s->p[4];
            m->sz = s->p[5];
            for (int q = 0; q < 3; q++) m->rot[q] = s->p[7 + q];
            m->lightK = 0;
            m->rtr = m->refr = 0;
            m->metal = 0;
            m->body = 0;
            if (!same) {
                free(m->fco);
                m->fco = NULL;
                free(m->svm);
                m->svm = NULL;
                m->svN = 0;
                free(m->slc);
                m->slc = NULL;
                free(m->dvl);
                m->dvl = NULL;
                m->ndvl = m->cdvl = 0;
                free(m->dvf);
                m->dvf = NULL;
            }
            const SkAnim *b = SKA(o->m3);
            if (s->np && b && b->md->sk->np == s->np) {
                SkAnim *x = m->sa;
                size_t pb = sizeof *x->pal * s->np;
                if (!x || x->md != b->md) {
                    x = jb_calloc(sizeof *x);
                    x->md = b->md;
                    x->cm.name = b->cm.name;
                    x->cm.nv = b->cm.nv;
                    x->cm.np = b->cm.np;
                    x->pal = jb_alloc(pb);
                    m->sa = x;
                    e->up = 0;
                }
                if (!e->up) {
                    memcpy(x->pal, s->q, pb);
                    x->cm.rad = s->rad;
                    x->gen++;
                    gfx_sk_model(x, 1);
                    e->up = 1;
                }
            }
            if (nAFV == capAFV) {
                capAFV = capAFV ? capAFV * 2 : 32;
                AFV = jb_realloc(AFV, sizeof(Obj *) * capAFV);
            }
            AFV[nAFV++] = g;
        }
    }
}
