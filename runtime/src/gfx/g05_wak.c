/* gfx/g05_wak.c — wakppuBall 1 · 2 단계 (말랑함 · 격자 용수철)
 * gfx.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- wakppuBall — 말랑함 (Use wakppuBall call wak; · DisPlayer · obJector 하위) ----------
 *   머티리얼 다섯째 칸 [분할, 블렌딩, 강성, 감쇠] → setObjMaterialAs 가 그 오브젝트를 분할 × 분할 (3D 는 × 분할) 칸의
 *     격자 파츠로 나눔
 *   마디마다 용수철 둘: 원래 자리로 (강성) · 이웃 마디와 (가로 · 세로 · 깊이) — 부딪힌 쪽 마디가 충격만큼 밀려
 *     들어가고 옆으로 퍼졌다가 출렁이며 돌아옴
 *   그리기에만 (충돌 모양은 단단한 그대로 · 진짜 소프트바디는 다음 단계) · 3D 꼭짓점 · 2D 칸은 블렌딩대로 마디를
 *     따라감 (0 = 가장 가까운 파츠만 · 1 = 부드럽게 섞음) */
static void softFree(Obj *o) {
    if (o && o->soft) {
        sbFree(o->soft);
        free(o->soft->vul);
        free(o->soft->r);
        free(o->soft->u);
        free(o->soft->v);
        free(o->soft);
        o->soft = NULL;
    }
}

static Soft *softDup(const Soft *s) {
    if (!s) return NULL;
    Soft *d = jb_alloc(sizeof(Soft));
    *d = *s;
    d->sb = NULL;
    d->comp = NULL;
    d->ncomp = 0;
    d->cgone = NULL;
    d->u = jb_calloc(sizeof(float) * 3 * s->nn);
    d->v = jb_calloc(sizeof(float) * 3 * s->nn);
    d->idle = 1;
    if (s->vul) {
        d->vul = jb_alloc(sizeof(double) * s->nn);
        memcpy(d->vul, s->vul, sizeof(double) * s->nn);
    }
    /* 가변체: 눌린 모양도 복사 */
    if (s->r) {
        d->r = jb_alloc(sizeof(float) * 3 * s->nn);
        memcpy(d->r, s->r, sizeof(float) * 3 * s->nn);
        memcpy(d->u, s->r, sizeof(float) * 3 * s->nn);
    }
    memcpy(d->bu, s->brr, sizeof d->bu);
    memset(d->bvb, 0, sizeof d->bvb);
    return d;
}

static void softBox(Obj *o) { /* 3D: 모델 꼭짓점의 상자 (모델이 바뀌면 다시) */
    Soft *s = o->soft;
    if (!s) return;
    if (s->dim == 2) {
        for (int a = 0; a < 3; a++) {
            s->lo[a] = -0.5;
            s->ext[a] = 1;
        }
        return;
    }
    Model3 *md = o->m3 ? o->m3->model : NULL;
    if (!md || md == s->model) return;
    s->model = md;
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int k = 0; k < md->nv; k++)
        for (int a = 0; a < 3; a++) {
            lo[a] = fmin(lo[a], md->v[k][a]);
            hi[a] = fmax(hi[a], md->v[k][a]);
        }
    if (!md->nv)
        for (int a = 0; a < 3; a++) {
            lo[a] = -0.5;
            hi[a] = 0.5;
        }
    for (int a = 0; a < 3; a++) {
        s->lo[a] = lo[a];
        s->ext[a] = fmax(hi[a] - lo[a], 1e-6);
    }
}

static void sbOff(Obj *o);

static void softRigid(Obj *o) { /* 강체로: 입자 끔 · 눌린 모양 · 뼈 · 출렁임을 모두 원래대로 */
    Soft *s = o->soft;
    if (s->sb) sbOff(o);
    memset(s->u, 0, sizeof(float) * 3 * s->nn);
    memset(s->v, 0, sizeof(float) * 3 * s->nn);
    if (s->r) memset(s->r, 0, sizeof(float) * 3 * s->nn);
    for (int k = 0; k < s->nb; k++)
        for (int a = 0; a < 3; a++) {
            s->bu[k][a] = s->brr[k][a];
            s->bvb[k][a] = 0;
        }
    s->idle = 1;
}

static void softAttach(Obj *o, const PhysMat *t) {
    if (t->wn < 2) {
        softFree(o);
        return;
    }
    int dim = o->kind == OK_M3D ? 3 : 2, n = t->wn, na[3] = {n, n, dim == 3 ? n : 0};
    /* setAdvMate 촘촘함 = 단위당 칸 (분할을 대신함) — 축마다 따로 (얇은 판자는 두께 쪽 1 ~ 2 칸 · 넓은 쪽은 촘촘히 ·
     * 마디 ≤ 6000) */
    if (dim == 3 && t->adv && t->aden > 0 && o->m3) {
        M3 *m = o->m3;
        double ex[3];
        for (int a = 0; a < 3; a++)
            ex[a] = m->body == 2   ? 2 * m->brad
                    : m->body == 1 ? m->bsize[a]
                                   : fabs(a == 0   ? o->scale[0]
                                          : a == 1 ? o->scale[1]
                                                   : m->sz);
        double sc = 1;
        for (int tr = 0; tr < 40; tr++) {
            long tot = 1;
            n = 0;
            for (int a = 0; a < 3; a++) {
                int k = (int)lround(ex[a] * t->aden * sc);
                if (k < 1) k = 1;
                if (k > 32) k = 32;
                na[a] = k;
                if (k > n) n = k;
                tot *= k + 1;
            }
            if (m->body == 2) {
                int k = n < 2 ? 2 : n > 16 ? 16 : n;
                na[0] = na[1] = na[2] = n = k;
                tot = (long)(k + 1) * (k + 1) * (k + 1);
            }
            if (n < 2) {
                for (int a = 0; a < 3; a++)
                    if (na[a] == n) na[a] = 2;
                n = 2;
                tot = (long)(na[0] + 1) * (na[1] + 1) * (na[2] + 1);
            }
            if (tot <= 6000) break;
            sc *= 0.9;
        }
    }
    int nn = (na[0] + 1) * (na[1] + 1) * (dim == 3 ? na[2] + 1 : 1);
    if (o->kind == OK_TEXT) return; /* 글자는 말랑하지 않음 */
    if (!o->soft || o->soft->n != n || o->soft->dim != dim || memcmp(o->soft->na, na, sizeof na)) {
        int inv = o->soft ? o->soft->inv : 0, sqk = o->soft ? o->soft->squash : 0, wnt = o->soft ? o->soft->want : 0,
            dfm = o->soft ? o->soft->deform : 0, dnc = o->soft ? o->soft->dnocol : 0;
        double dlf = o->soft ? o->soft->dlife : 0;
        int nb = o->soft && o->soft->dim == dim ? o->soft->nb : 0;
        double bq[SOFT_BONES][3], br[SOFT_BONES][3];
        float brr[SOFT_BONES][3];
        /* 머티리얼을 다시 입혀도 가변체 · 뼈는 그대로 (눌린 모양은 격자가 바뀌면 처음부터) */
        if (nb) {
            memcpy(bq, o->soft->bq, sizeof bq);
            memcpy(br, o->soft->brad, sizeof br);
            memcpy(brr, o->soft->brr, sizeof brr);
        }
        softFree(o);
        Soft *s = jb_calloc(sizeof(Soft));
        s->n = n;
        memcpy(s->na, na, sizeof na);
        s->dim = dim;
        s->nn = nn;
        s->idle = 1;
        s->deform = dfm;
        s->nb = nb;
        if (nb) {
            memcpy(s->bq, bq, sizeof bq);
            memcpy(s->brad, br, sizeof br);
            memcpy(s->brr, brr, sizeof brr);
            memcpy(s->bu, brr, sizeof brr);
            s->shaped = 1;
        }
        if (dfm) s->r = jb_calloc(sizeof(float) * 3 * nn);
        s->u = jb_calloc(sizeof(float) * 3 * nn);
        s->v = jb_calloc(sizeof(float) * 3 * nn);
        softAny = 1;
        o->soft = s;
        s->squash = sqk;
        s->want = wnt;
        s->dlife = dlf;
        s->dnocol = dnc;
        s->inv = inv;
        for (int a = 0; a < 3; a++) {
            s->lo[a] = -0.5;
            s->ext[a] = 1;
        }
    }
    o->soft->blend = t->wb;
    o->soft->k = t->wk;
    o->soft->damp = t->wd;
    softBox(o);
    o->soft->rigid = 0;
    o->soft->el = 1;
    o->soft->yf = 0;
    /* 변형 경향성 · 탄성 · 변형 마찰 (다섯째 칸 5 ~ 7번째 · 있으면 강성 대신 1 − 경향성) — 경향성 0 = 그냥 강체
     * (찌그러지지 않음) */
    if (t->wx) {
        o->soft->k = 1 - t->wt;
        o->soft->rigid = t->wt <= 0;
        o->soft->el = t->we;
        o->soft->yf = t->wf;
    }
    /* setSelfResist 0 = 불변 강체 (머티리얼을 다시 입혀도 그대로) */
    o->soft->mrig = o->soft->rigid;
    if (o->soft->inv) o->soft->rigid = 1;
    if (o->soft->rigid) softRigid(o);
    o->soft->conn = t->adv ? t->acon : 0;
    o->soft->rup = t->adv && t->rup;
    o->soft->lim = t->alim;
    /* 압축 한계: 넷째 칸 · 없으면 밀도로 (밀도 1 = 0.4 · 2.8 = 0.59) */
    o->soft->cmin = !t->adv ? 0 : t->acmp >= 0 ? t->acmp : 0.8 * (t->d > 0 ? t->d : 1) / ((t->d > 0 ? t->d : 1) + 1);
    /* 소성 몸은 짓눌려 납작해지지 않음 (부피) — 누른 곳의 마디는 옆으로 밀려남 (가장자리가 솟음 · 도넛) */
    if (t->wx && t->we < 1 && o->soft->cmin <= 0) o->soft->cmin = 0.5;
    /* 강체 (경향성 0) 였다가 말랑한 머티리얼을 다시 입히면 켜 둔 소프트바디가 살아남 */
    if (!o->soft->rigid && o->soft->want && !o->soft->deform && !o->soft->sb && dim == 3 && o->m3 && o->m3->body &&
        !o->m3->btrig)
        sbOn(o);
}

/* 블렌딩: 칸 안 자리 t (0 ~ 1) 를 날카롭게 — 1 = 그대로 (부드럽게 섞음) · 0 = 계단 (가장 가까운 마디) */
static double softSharp(double t, double b) {
    if (b >= 1) return t;
    double w = b < 1e-3 ? 1e-3 : b, r = (t - 0.5) / w + 0.5;
    return r < 0 ? 0 : r > 1 ? 1 : r;
}

/* 칸 찾기: 모서리 (2^dim 개) 의 마디 번호와 무게를 한 번에 — 축마다 곱하던 softN 을 모서리마다 다시 하지 않음 */
static inline int softCell(const Soft *s, const double *q, int *idx, double *w) {
    int base = 0, mul = 1, st[3] = {0, 0, 0};
    double t[3] = {0, 0, 0};
    for (int a = 0; a < s->dim; a++) {
        int n = s->na[a];
        double g = q[a] * n;
        if (!(g > 0)) g = 0;
        if (g > n) g = n;
        int k = (int)floor(g);
        if (k >= n) k = n - 1;
        t[a] = softSharp(g - k, s->blend);
        base += k * mul;
        st[a] = mul;
        mul *= softN(s, a);
    }
    if (s->dim == 3) {
        double x0 = 1 - t[0], x1 = t[0], y0 = 1 - t[1], y1 = t[1], z0 = 1 - t[2], z1 = t[2];
        w[0] = x0 * y0 * z0;
        w[1] = x1 * y0 * z0;
        w[2] = x0 * y1 * z0;
        w[3] = x1 * y1 * z0;
        w[4] = x0 * y0 * z1;
        w[5] = x1 * y0 * z1;
        w[6] = x0 * y1 * z1;
        w[7] = x1 * y1 * z1;
        for (int c = 0; c < 8; c++) idx[c] = base + (c & 1 ? st[0] : 0) + (c & 2 ? st[1] : 0) + (c & 4 ? st[2] : 0);
        return 8;
    }
    double x0 = 1 - t[0], x1 = t[0], y0 = 1 - t[1], y1 = t[1];
    w[0] = x0 * y0;
    w[1] = x1 * y0;
    w[2] = x0 * y1;
    w[3] = x1 * y1;
    for (int c = 0; c < 4; c++) idx[c] = base + (c & 1 ? st[0] : 0) + (c & 2 ? st[1] : 0);
    return 4;
}

static void softAtC(const Soft *s, const double *q, int want, double *d, const int *idx, const double *wc, int corners);

void soft_at(const Soft *s, const double *q, double *d) {
    int idx[8];
    double wc[8];
    int corners = softCell(s, q, idx, wc);
    d[0] = d[1] = d[2] = 0;
    if (s->comp) { /* 갈라졌으면 가장 가까운 마디의 조각에 속한 모서리만 섞음 (다른 조각으로 늘어나지 않게) */
        double bw = -1;
        int want = -1;
        for (int c = 0; c < corners; c++)
            if (wc[c] > bw) {
                bw = wc[c];
                want = s->comp[idx[c]];
            }
        softAtC(s, q, want, d, idx, wc, corners);
        return;
    }
    const float *u = s->u;
    for (int c = 0; c < corners; c++) {
        double w = wc[c];
        if (w == 0) continue;
        const float *v = &u[idx[c] * 3];
        d[0] += w * v[0];
        d[1] += w * v[1];
        d[2] += w * v[2];
    }
    if (s->dim < 3) d[2] = 0;
    if (s->nb) { /* 사용자 뼈: 반지름 안의 꼭짓점이 뼈를 따라감 (가중치 (1 − 거리²)² · 겹치면 나눔) */
        double bw = 0, bd[3] = {0, 0, 0};
        for (int b = 0; b < s->nb; b++) {
            double dd = 0;
            for (int a = 0; a < s->dim; a++) {
                double e = (q[a] - s->bq[b][a]) / s->brad[b][a];
                dd += e * e;
            }
            if (dd >= 1) continue;
            double w = (1 - dd) * (1 - dd);
            bw += w;
            for (int a = 0; a < s->dim; a++) bd[a] += w * s->bu[b][a];
        }
        if (bw > 1) bw = 1 / bw;
        else bw = 1;
        for (int a = 0; a < s->dim; a++) d[a] += bd[a] * bw;
    }
}

static void softAtC(const Soft *s, const double *q, int want, double *d, const int *idx, const double *wc,
                    int corners) {
    double ws = 0;
    d[0] = d[1] = d[2] = 0;
    for (int c = 0; c < corners; c++) {
        if (s->comp && s->comp[idx[c]] != want) continue;
        double w = wc[c];
        if (w < 1e-9) w = 1e-9; /* 칸 끝 (t = 0 · 1) 에서도 그 조각 마디가 있으면 씀 */
        ws += w;
        for (int a = 0; a < s->dim; a++) d[a] += w * s->u[idx[c] * 3 + a];
    }
    if (ws > 1e-12) {
        for (int a = 0; a < s->dim; a++) d[a] /= ws;
        return;
    }
    if (!s->comp) return;
    double best = 1e30;
    int bi = -1; /* 이 칸에 그 조각 마디가 없음 → 가장 가까운 그 조각 마디 */
    for (int k = 0; k < s->nn; k++) {
        if (s->comp[k] != want) continue;
        int x = k;
        double dd = 0;
        for (int a = 0; a < s->dim; a++) {
            int N = softN(s, a);
            double e = (double)(x % N) / s->na[a] - q[a];
            dd += e * e;
            x /= N;
        }
        if (dd < best) {
            best = dd;
            bi = k;
        }
    }
    if (bi >= 0)
        for (int a = 0; a < s->dim; a++) d[a] = s->u[bi * 3 + a];
}

void soft_at_c(const Soft *s, const double *q, int want, double *d) {
    int idx[8];
    double wc[8];
    int corners = softCell(s, q, idx, wc);
    softAtC(s, q, want, d, idx, wc, corners);
}

int soft_comp(const Soft *s, const double *q) { /* 그 자리에서 가장 가까운 마디의 조각 */
    if (!s->comp) return 0;
    int idx = 0, mul = 1;
    for (int a = 0; a < s->dim; a++) {
        int n = s->na[a];
        double g = q[a] * n;
        if (!(g > 0)) g = 0;
        if (g > n) g = n;
        idx += (int)lround(g) * mul;
        mul *= n + 1;
    }
    return s->comp[idx];
}

static void softNodeP(const Soft *s, int idx, double *p) { /* 마디 자리 (정규화 · 가운데 0 · -0.5 ~ 0.5) */
    for (int a = 0; a < 3; a++) {
        int N = softN(s, a);
        p[a] = a < s->dim ? (double)(idx % N) / s->na[a] - 0.5 : 0;
        idx /= N;
    }
}

/* 부딪힘 · 누름: q = 닿은 자리 (정규화 · 가운데 0) · dv = 마디를 미는 속도 (정규화 단위/초 · 오브젝트가 밀려 가는 방향) */
static void softDent(Soft *s, const double *q, const double *dv);

static void softKick(Soft *s, const double *q, const double *dv) {
    if (s->rigid) return; /* 변형 경향성 0 = 강체 */
    if (s->deform) {
        softDent(s, q, dv);
        return;
    }
    double sp = sqrt(dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2]);
    if (sp < 0.15) return;
    if (sp > 8) sp = 8;
    double h[3] = {dv[0], dv[1], dv[2]}, L = sqrt(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]);
    for (int a = 0; a < 3; a++) h[a] /= L;
    /* 눌리는 변형률 속도 = g (닿은 쪽 마디는 미는 방향 · 반대쪽은 거꾸로) · 옆으로 퍼짐 = 그 1/(차원-1) (부피를
     * 지키는 듯이) */
    double g = 0.8 * sp, spread = s->dim == 3 ? 0.5 : 1;
    for (int i = 0; i < s->nn; i++) {
        double p[3];
        softNodeP(s, i, p);
        double al = p[0] * h[0] + p[1] * h[1] + p[2] * h[2], r2 = 0;
        for (int a = 0; a < s->dim; a++) r2 += (p[a] - q[a]) * (p[a] - q[a]);
        double dent = 0.6 * exp(-r2 / 0.12); /* 닿은 자리 둘레는 더 움푹 */
        for (int a = 0; a < s->dim; a++) {
            double tg = p[a] - al * h[a];
            s->v[i * 3 + a] += (float)(g * (-al * h[a] + spread * tg + dent * h[a]));
        }
    }
    s->idle = 0;
}

/* 가변체 (리깅) 누름: 닿은 자리 둘레 마디 (+ 뼈) 가 미는 방향으로 움푹 들어가고, 그 부피만큼 둘레 마디가 옆 ·
 *   바깥으로 밀려 솟음
 *   깊이 A = 변형 경향성 × 빠르기 (정규화) · 변형 마찰만큼 덜 (그 아래는 탄성으로만) · 소성 몫 (1 − 탄성) 은 쉬는
 *     자리 r 로 (남음) · 탄성 몫은 속도로 (출렁이며 돌아옴) */
static void softDentAt(Soft *s, const double *p, const double *q, const double *h, double A, double sg, double *o) {
    double rel[3], al = 0, tg[3], rt = 0;
    for (int a = 0; a < 3; a++) {
        rel[a] = a < s->dim ? p[a] - q[a] : 0;
        al += rel[a] * h[a];
    }
    for (int a = 0; a < 3; a++) {
        tg[a] = rel[a] - al * h[a];
        rt += tg[a] * tg[a];
    }
    rt = sqrt(rt);
    double dp = exp(-fmax(0, al) / (1.5 * sg)), r2 = rt / sg, g = exp(-r2 * r2) * dp, ring = r2 * exp(-r2 * r2) * dp;
    /* 가운데 = 들어감 · 둘레 = 옆으로 밀리고 바깥 (미는 반대 쪽) 으로 솟음 */
    for (int a = 0; a < 3; a++) o[a] = A * (g * h[a] + (rt > 1e-9 ? 0.6 * ring * tg[a] / rt : 0) - 0.8 * ring * h[a]);
}

static void softDent(Soft *s, const double *q, const double *dv) {
    double sp = sqrt(dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2]);
    if (sp < 0.3) return;
    double h[3] = {dv[0] / sp, dv[1] / sp, s->dim == 3 ? dv[2] / sp : 0}, tend = 1 - s->k, A = tend * 0.014 * sp;
    if (A > 0.3) A = 0.3;
    double Ae = A, Ap = fmax(0, A - s->yf * 0.03) * (1 - s->el); /* 소성 몫 (변형 마찰 아래는 돌아옴) */
    Ae = A - Ap;
    double sg = 0.22 + 0.6 * A, f = 0.8 + 7.2 * s->k, om = 2 * M_PI * f;
    for (int i = 0; i < s->nn; i++) {
        double p[3], d[3];
        softNodeP(s, i, p);
        softDentAt(s, p, q, h, 1, sg, d);
        for (int a = 0; a < s->dim; a++) {
            float pl = (float)(Ap * d[a]);
            if (s->r) {
                float r0 = s->r[i * 3 + a], r1 = r0 + pl;
                r1 = r1 > 0.45f ? 0.45f : r1 < -0.45f ? -0.45f : r1;
                s->r[i * 3 + a] = r1;
                s->u[i * 3 + a] += r1 - r0;
            }
            s->v[i * 3 + a] += (float)(Ae * d[a] * om);
        }
    }
    for (int b = 0; b < s->nb; b++) {
        double p[3] = {s->bq[b][0] - 0.5, s->bq[b][1] - 0.5, s->bq[b][2] - 0.5}, d[3];
        softDentAt(s, p, q, h, 1, sg, d);
        for (int a = 0; a < s->dim; a++) {
            float pl = (float)(Ap * d[a]);
            s->brr[b][a] += pl;
            s->bu[b][a] += pl;
            s->bvb[b][a] += (float)(Ae * d[a] * om);
        }
    }
    if (Ap > 0) s->shaped = 1;
    s->idle = 0;
}

/* 세계 → 오브젝트 정규화 좌표 (2D: 돌림을 풀고 크기로 나눔 · 3D: Y → X → Z 순으로 풀고 크기 · 모델 상자로) */
static void softLocal(Obj *o, const double *w, int vec, double *out) {
    Soft *s = o->soft;
    if (s->dim == 2) {
        double x = w[0] - (vec ? 0 : o->pos[0]), y = w[1] - (vec ? 0 : o->pos[1]), r = -o->angle * D2R, c = cos(r),
               sn = sin(r);
        double lx = x * c - y * sn, ly = x * sn + y * c, sw = fabs(o->scale[0]) > 1e-9 ? fabs(o->scale[0]) : 1,
               sh = fabs(o->scale[1]) > 1e-9 ? fabs(o->scale[1]) : 1;
        out[0] = lx / sw;
        out[1] = ly / sh;
        out[2] = 0;
        return;
    }
    M3 *m = o->m3;
    softBox(o);
    double x = w[0] - (vec ? 0 : o->pos[0]), y = w[1] - (vec ? 0 : o->pos[1]), z = w[2] - (vec ? 0 : m->z), t;
    double rx = -m->rot[0] * D2R, ry = -m->rot[1] * D2R, rz = -m->rot[2] * D2R;
    t = x * cos(ry) + z * sin(ry);
    z = -x * sin(ry) + z * cos(ry);
    x = t;
    t = y * cos(rx) - z * sin(rx);
    z = y * sin(rx) + z * cos(rx);
    y = t;
    t = x * cos(rz) - y * sin(rz);
    y = x * sin(rz) + y * cos(rz);
    x = t;
    double sc[3] = {o->scale[0], o->scale[1], m->sz}, v[3] = {x, y, z};
    for (int a = 0; a < 3; a++) {
        double k = fabs(sc[a]) > 1e-9 ? sc[a] : 1;
        v[a] /= k;
        out[a] = vec ? v[a] / s->ext[a] : (v[a] - s->lo[a]) / s->ext[a] - 0.5;
    }
}

static void softHit(Obj *o, const double *dir, double speed, const double *pt) {
    if (!o || !o->soft || o->soft->sb || speed <= 0) return;
    double q[3], d[3], dw[3] = {dir[0] * speed, dir[1] * speed, o->soft->dim == 3 ? dir[2] * speed : 0};
    softLocal(o, pt, 0, q);
    softLocal(o, dw, 1, d);
    softKick(o->soft, q, d);
}

static double softLast;

static void softStep(void) {
    double now = perf_now(), dt = (now - softLast) / 1000;
    softLast = now;
    if (!softAny) return; /* 말랑 몸이 없으면 틱마다 모든 오브젝트를 훑지 않음 */
    if (!(dt > 0)) return;
    if (dt > 0.05) dt = 0.05;
    FOR_OBJ(o) {
        Soft *s = o->soft;
        if (!s || s->sb || s->idle || o->dead) continue;
        double f = 0.8 + 7.2 * s->k, k0 = 4 * M_PI * M_PI * f * f, kc = 0.8 * k0, zeta = 0.04 + 0.96 * s->damp,
               cd = 2 * zeta * sqrt(k0);
        int steps = (int)ceil(dt * 480);
        if (steps < 1) steps = 1;
        if (steps > 40) steps = 40;
        double h = dt / steps;
        int N0 = softN(s, 0), N1 = softN(s, 1), D = s->dim, st[3] = {1, N0, N0 * N1};
        const float *R = s->r;
        for (int it = 0; it < steps; it++) {
            for (int i = 0; i < s->nn; i++) {
                int c[3] = {i % N0, (i / N0) % N1, i / (N0 * N1)};
                for (int a = 0; a < D; a++) {
#define SR(j) (R ? R[(j) * 3 + a] : 0)
                    /* 가변체: 눌린 모양 (r) 이 쉬는 자리 */
                    double u = s->u[i * 3 + a] - SR(i), acc = -k0 * u - cd * s->v[i * 3 + a];
                    for (int b = 0; b < D; b++) {
                        if (c[b] > 0) acc += kc * (s->u[(i - st[b]) * 3 + a] - SR(i - st[b]) - u);
                        if (c[b] < s->na[b]) acc += kc * (s->u[(i + st[b]) * 3 + a] - SR(i + st[b]) - u);
                    }
#undef SR
                    s->v[i * 3 + a] += (float)(acc * h);
                }
            }
            for (int i = 0; i < s->nn * 3; i++) {
                float r = R ? R[i] : 0, u = s->u[i] + (float)(s->v[i] * h) - r;
                s->u[i] = r + (u > 0.45f ? 0.45f : u < -0.45f ? -0.45f : u);
            }
            /* 뼈: 쉬는 자리 (moveBone · 눌린 모양) 로 용수철 */
            for (int b = 0; b < s->nb; b++)
                for (int a = 0; a < D; a++) {
                    double e = s->bu[b][a] - s->brr[b][a];
                    s->bvb[b][a] += (float)((-k0 * e - cd * s->bvb[b][a]) * h);
                    s->bu[b][a] += (float)(s->bvb[b][a] * h);
                }
        }
        double mx = 0;
        for (int i = 0; i < s->nn * 3; i++) mx = fmax(mx, fmax(fabs(s->u[i] - (R ? R[i] : 0)), fabs(s->v[i]) * 0.05));
        for (int b = 0; b < s->nb; b++)
            for (int a = 0; a < 3; a++)
                mx = fmax(mx, fmax(fabs(s->bu[b][a] - s->brr[b][a]), fabs(s->bvb[b][a]) * 0.05));
        if (mx < 2e-4) {
            if (R) memcpy(s->u, R, sizeof(float) * 3 * s->nn);
            else memset(s->u, 0, sizeof(float) * 3 * s->nn);
            memset(s->v, 0, sizeof(float) * 3 * s->nn);
            memcpy(s->bu, s->brr, sizeof s->bu);
            memset(s->bvb, 0, sizeof s->bvb);
            s->idle = 1;
        }
        redraw();
    }
}

/* sq 0 = setSoftBody (말랑한 jook 몸을 진짜 소프트바디로 · 0 = 다시 단단한 몸) · 1 = setSquashable (찌그러지면 그대로
 * 남음 · 0 = 다시 펴짐 · 처음 0) */
static void wakSet(Obj *o, int on, int sq, Node *c) {
    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    if (!o->soft || o->soft->dim != 3)
        RT(c,
           "'%s' 은(는) 말랑한 3D 몸이 아닙니다 — 다섯째 칸이 있는 머티리얼을 jook.setObjMaterialAs 로 먼저 입히십시오",
           o->id);
    if (sq) {
        o->soft->squash = on;
        return;
    }
    if (o->kind != OK_M3D || !o->m3 || !o->m3->body || o->m3->btrig)
        RT(c, "'%s' 에 jook 몸 (setBox · setBall) 이 없습니다 — 소프트바디는 jook 몸에 붙습니다", o->id);
    if (on && o->soft->deform) wakDeform(o, 0, c); /* 소프트바디 (입자) 와 가변체 (리깅) 는 함께 쓰지 않음 */
    o->soft->want = on;
    if (on && o->soft->rigid) {
        redraw();
        return;
    } /* 변형 경향성 0 = 강체 그대로 (켜 둔 것만 기억) */
    if (on && !o->soft->sb) sbOn(o);
    else if (!on && o->soft->sb) sbOff(o);
    redraw();
}

/* 가변체 (리깅)
 *   wak.setDeformable("id", bit) — 말랑한 머티리얼을 입힌 오브젝트를 가변체로: 충돌 · 움직임은 단단한 몸 그대로 (jook
 *     · colliders) 이고,
 *   격자 마디 (자동 뼈대) 와 wak.addBone 뼈가 리그가 되어 폴리곤 (꼭짓점) 이 그것을 따라 움직임 · 맞으면 리그가 눌려
 *     남음 (탄성 · 변형 마찰대로) */
static void wakDeform(Obj *o, int on, Node *c) {
    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    if (!o->soft)
        RT(c, "'%s' 은(는) 말랑하지 않습니다 — 다섯째 칸이 있는 머티리얼을 setObjMaterialAs 로 먼저 입히십시오", o->id);
    Soft *s = o->soft;
    if (on == s->deform) return;
    if (on) {
        if (s->sb) sbOff(o);
        s->deform = 1;
        if (!s->r) s->r = jb_calloc(sizeof(float) * 3 * s->nn);
    }
    /* 끄면 눌린 모양은 펴짐 (켜 둔 소프트바디는 살아남) */
    else {
        s->deform = 0;
        free(s->r);
        s->r = NULL;
        s->shaped = s->nb > 0;
        s->idle = 0;
        if (s->want && !s->rigid && s->dim == 3 && o->m3 && o->m3->body && !o->m3->btrig) sbOn(o);
    }
    redraw();
}

static Obj *boneObj(Node *c, Env *env) {
    Obj *o = objOf(idArg(c, 0, env), c);
    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    if (!o->soft || !o->soft->deform)
        RT(c, "'%s' 은(는) 가변체가 아닙니다 — wak.setDeformable(\"%s\", true); 를 먼저 하십시오", o->id, o->id);
    softBox(o);
    return o;
}

static void boneScale(Obj *o, double *k) { /* 단위 → 상자 단위 (축마다) */
    Soft *s = o->soft;
    double sc[3] = {o->scale[0], o->scale[1], o->m3 ? o->m3->sz : 1};
    for (int a = 0; a < 3; a++) {
        double v = fabs(sc[a]) > 1e-9 ? fabs(sc[a]) : 1;
        k[a] = 1 / (v * (s->dim == 3 ? s->ext[a] : 1));
    }
}

static double *vulAt(Node *c, Node *pa, Env *env, const char *id, int make);
static int membSelf(Node *c, const char *in, double f);

static int wakCall(Node *c, Env *env, const char *n) {
    /* 파열 (취약점 · 떨어진 조각) 만을 위한 명령 */
    if (ARCADE && (IS("setVunerable") || IS("setVulnerable") || IS("setDebrisLife") || IS("setDebrisCollide")))
        return arcSkip(c, n);
    if (IS("setMembrane")) {
        needObj(c);
        setMembrane(c, env);
        return S_OK;
    }
    if (IS("setAdvMate")) { /* wak.setAdvMate("머티리얼", 파열 bit, [장력 한계, 촘촘함, 연결부 수]) */
        PhysMat *t = matOf(c, env, 0);
        int on = evn(c->args.v[1], env) != 0;
        Value L = ev(c->args.v[2], env);
        Node *a = c->args.v[2];
        double w[3];
        if (L.k != V_LIST || (L.u.l->n != 3 && L.u.l->n != 4)) {
            v_free(&L);
            RT(a, "셋째 칸은 [장력 한계, 촘촘함, 연결부 수(, 압축 한계)] 입니다");
        }
        int nL = L.u.l->n;
        double cm = -1;
        if (nL == 4) {
            Value x = L.u.l->items[3];
            if (x.k != V_NUM || !(x.u.n >= 0 && x.u.n < 1)) {
                v_free(&L);
                RT(a, "압축 한계는 0 ~ 1 미만입니다 (원래 길이의 몇 배까지 눌리는지 · 0 = 없음)");
            }
            cm = x.u.n;
        }
        for (int q = 0; q < 3; q++) {
            Value x = L.u.l->items[q];
            if (x.k != V_NUM || !isfinite(x.u.n)) {
                v_free(&L);
                RT(a, "[장력 한계, 촘촘함, 연결부 수] 의 %d번째가 수가 아닙니다", q + 1);
            }
            w[q] = x.u.n;
        }
        v_free(&L);
        if (!(w[0] > 1))
            RT(a, "장력 한계는 1 보다 큽니다 (원래 길이의 몇 배까지 늘어나면 끊어지는지 · 받은 값: %g)", w[0]);
        if (!(w[1] >= 0 && w[1] <= 64))
            RT(a, "촘촘함은 0 ~ 64 입니다 (단위 길이당 격자 점 · 0 = 기본 · 받은 값: %g)", w[1]);
        int cn = (int)w[2];
        if (w[2] != cn || (cn && cn != 4 && cn != 6 && cn != 8 && cn != 18 && cn != 26))
            RT(a, "연결부 수는 0 (기본) · 4 · 6 · 8 (고무막) · 6 · 18 · 26 (말랑한 몸) 입니다 (받은 값: %g)", w[2]);
        t->adv = 1;
        t->rup = on;
        t->alim = w[0];
        t->aden = w[1];
        t->acon = cn;
        t->acmp = cm;
        return S_OK;
    }
    if (IS("setDebrisLife") ||
        IS("setDebrisCollide")) { /* wak.setDebrisLife("id", ms) — 떨어져 나간 조각이 사라지기까지 (0 = 그대로 둠) · wak.setDebrisCollide("id", bit) — 그 조각이 부딪히는지 (기본 1) */
        Obj *o = objOf(idArg(c, 0, env), c);
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (!o->soft || o->soft->dim != 3)
            RT(c,
               "'%s' 은(는) 말랑한 3D 몸이 아닙니다 (먼저 다섯째 칸이 있는 머티리얼을 setObjMaterialAs 로 입히십시오)",
               o->id);
        if (IS("setDebrisCollide")) {
            o->soft->dnocol = evn(c->args.v[1], env) == 0;
            return S_OK;
        }
        double ms = numArg(c->args.v[1], env);
        if (!(ms >= 0) || !isfinite(ms))
            RT(c->args.v[1], "시간은 0 이상의 ms 입니다 (0 = 사라지지 않음 · 받은 값: %g)", ms);
        o->soft->dlife = ms;
        return S_OK;
    }
    if (IS("setSelfResist")) { /* wak.setSelfResist("id", Force) — 물체 전체의 Force 한계 (연결부가 이보다 큰 힘을 받으면 끊어짐 · 자기 무게를 못 이기면 스스로 찢어짐 · 0 = 없음) */
        const char *in = jb_in(idArg(c, 0, env));
        double f = numArg(c->args.v[1], env);
        if (!(f >= 0) || !isfinite(f)) RT(c->args.v[1], "Force 는 0 이상입니다 (0 = 한계 없음 · 받은 값: %g)", f);
        if (membSelf(c, in, f)) return S_OK;
        Obj *o = objOf(in, c);
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (!o->soft || o->soft->dim != 3) RT(c, "'%s' 은(는) 고무막도 말랑한 3D 몸도 아닙니다", o->id);
        Soft *s = o->soft;
        s->selfRes = f;
        s->inv = f == 0; /* 0 = 불변 강체 (찢어지지도 찌그러지지도 않음) */
        if (s->inv) {
            s->rigid = 1;
            softRigid(o);
        } else if (s->rigid && !s->mrig) {
            s->rigid = 0;
            if (s->want && !s->deform && !s->sb && o->m3 && o->m3->body && !o->m3->btrig) sbOn(o);
        }
        redraw();
        return S_OK;
    }
    if (IS("setVunerable") ||
        IS("setVulnerable")) { /* wak.setVunerable([x, y, z], Force, "id") — 취약점: 그 점에 붙은 연결부의 Force 한계 (유독 작은 한계) */
        char *id = strArg(c->args.v[2], env);
        double *v = vulAt(c, c->args.v[0], env, id, 1);
        free(id);
        double f = evn(c->args.v[1], env);
        if (!(f >= 0) || !isfinite(f)) RT(c->args.v[1], "Force 는 0 이상입니다 (0 = 취약점 없음 · 받은 값: %g)", f);
        *v = f;
        return S_OK;
    }
    if (IS("setDeformable")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        wakDeform(o, evn(c->args.v[1], env) != 0, c);
        return S_OK;
    } /* wak.setDeformable("id", bit) */
    if (IS("addBone")) { /* wak.addBone("id", [x, y(, z)], 반지름) — 오브젝트 가운데에서 (돌리기 전) 그 자리에 뼈 · 반지름 안의 꼭짓점이 따라감 */
        Obj *o = boneObj(c, env);
        Soft *s = o->soft;
        double p[3] = {0, 0, 0}, k[3], R = numArg(c->args.v[2], env);
        if (s->dim == 3) mat13(c->args.v[1], env, p);
        else mat12(c->args.v[1], env, p);
        if (!(R > 0) || !isfinite(R)) RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", R);
        if (s->nb >= SOFT_BONES) RT(c, "뼈는 오브젝트마다 %d 개까지입니다", SOFT_BONES);
        boneScale(o, k);
        int b = s->nb++;
        /* 2D: 상자 = 가운데 0 ± 0.5 */
        for (int a = 0; a < 3; a++) {
            s->bq[b][a] = a < s->dim ? p[a] * k[a] + 0.5 : 0.5;
            s->brad[b][a] = R * k[a];
            s->bu[b][a] = s->bvb[b][a] = s->brr[b][a] = 0;
        }
        if (s->dim == 3)
            for (int a = 0; a < 3; a++) {
                double sc = a == 0 ? o->scale[0] : a == 1 ? o->scale[1] : o->m3->sz;
                sc = fabs(sc) > 1e-9 ? sc : 1;
                s->bq[b][a] = (p[a] / sc - s->lo[a]) / s->ext[a];
            }
        s->shaped = 1;
        return S_OK;
    }
    if (IS("moveBone")) { /* wak.moveBone("id", 번호, [dx, dy(, dz)]) — 그 뼈의 쉬는 자리를 원래 자리에서 이만큼 옮김 (단위 · 돌리기 전 · 용수철로 따라감) */
        Obj *o = boneObj(c, env);
        Soft *s = o->soft;
        double n = numArg(c->args.v[1], env), p[3] = {0, 0, 0}, k[3];
        if (n != floor(n) || n < 1 || n > s->nb)
            RT(c->args.v[1], "뼈 번호는 1 ~ %d 입니다 (addBone 한 차례 · 받은 값: %g)", s->nb, n);
        if (s->dim == 3) mat13(c->args.v[2], env, p);
        else mat12(c->args.v[2], env, p);
        boneScale(o, k);
        int b = (int)n - 1;
        for (int a = 0; a < s->dim; a++) s->brr[b][a] = (float)(p[a] * k[a]);
        s->shaped = 1;
        s->idle = 0;
        redraw();
        return S_OK;
    }
    if (IS("clearBones")) {
        Obj *o = boneObj(c, env);
        o->soft->nb = 0;
        o->soft->idle = 0;
        redraw();
        return S_OK;
    }
    if (IS("setSoftBody") || IS("setSquashable")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        wakSet(o, evn(c->args.v[1], env) != 0, IS("setSquashable"), c);
        return S_OK;
    } /* wak.setSoftBody("id", bit) · wak.setSquashable("id", bit) */
    if (IS("poke") && c->args.n >= 1) { /* 고무막 · 소프트바디 누르기 */
        const char *pid = jb_in(idArg(c, 0, env));
        Obj *po = obj_get(pid);
        if (po && po->kind == OK_F3D && po->m3) {
            pid = po->m3->owner;
            po = obj_get(pid);
        }
        if (membOf(pid) || (po && po->soft && po->soft->sb)) {
            double p[3] = {0, 0, 0}, f = numArg(c->args.v[2], env);
            mat13(c->args.v[1], env, p);
            if (!isfinite(f) || f < 0) RT(c->args.v[2], "힘은 0 이상입니다");
            if (membOf(pid)) wakPokeMemb(pid, p, f);
            else wakPokeSB(po, p, f);
            return S_OK;
        }
    }
    if (IS("poke")) { /* wak.poke("id", [x, y(, z)], 힘) — 그 자리를 꾹 누름 (오브젝트 가운데 쪽으로 · 힘 = 단위/초) */
        Obj *o = objOf(idArg(c, 0, env), c);
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (!o->soft)
            RT(c,
               "'%s' 은(는) 말랑하지 않습니다 — 다섯째 칸이 있는 머티리얼을 setObjMaterialAs 로 입히십시오 (col 또는 jook.setMaterial(\"id\", 마찰, 밀도, 반발, [분할, 블렌딩, 강성, 감쇠]))",
               o->id);
        double p[3] = {0, 0, 0}, f = numArg(c->args.v[2], env);
        if (o->soft->dim == 3) mat13(c->args.v[1], env, p);
        else mat12(c->args.v[1], env, p);
        if (!isfinite(f) || f < 0) RT(c->args.v[2], "힘은 0 이상입니다");
        double ctr[3] = {o->pos[0], o->pos[1], o->m3 ? o->m3->z : 0}, d[3];
        for (int a = 0; a < 3; a++) d[a] = ctr[a] - p[a];
        if (o->soft->dim == 2) d[2] = 0;
        double L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (L < 1e-9) {
            d[0] = 0;
            d[1] = -1;
            d[2] = 0;
            L = 1;
        }
        for (int a = 0; a < 3; a++) d[a] /= L;
        softHit(o, d, f, p);
        return S_OK;
    }
    RT(c, "wakppuBall 에 '%s' 명령어가 없습니다", c->name);
    return S_OK;
}

static int JOOK_ROT, JOOK_HID = 1;

int gfx_jook_rot(void) { return JOOK_ROT; }

int BOX_VIS;
static int boxOn;
static double boxGrav = 1, boxLast;
#define BOX_G 9.8

/* 돌림 행렬 (render.c 와 같은 차례: 크기 → Z → X → Y) · 세계 = R × 모델 · R[행 * 3 + 열] */
static void rotMat(const double *rot, double *R) {
    double x = rot[0] * D2R, y = rot[1] * D2R, z = rot[2] * D2R, cx = cos(x), sx = sin(x), cy = cos(y), sy = sin(y),
           cz = cos(z), sz = sin(z);
    double A[9] = {cy, sy * sx, sy * cx, 0, cx, -sx, -sy, cy * sx, cy * cx}, Z[9] = {cz, -sz, 0, sz, cz, 0, 0, 0, 1};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) R[i * 3 + j] = A[i * 3] * Z[j] + A[i * 3 + 1] * Z[3 + j] + A[i * 3 + 2] * Z[6 + j];
}

static void rotEul(const double *R, double *rot) { /* R = Ry · Rx · Rz 를 각도 (도) 로 */
    double sx = -R[5];
    if (sx > 1) sx = 1;
    if (sx < -1) sx = -1;
    if (fabs(sx) < 0.999999) {
        rot[0] = asin(sx) / D2R;
        rot[1] = atan2(R[2], R[8]) / D2R;
        rot[2] = atan2(R[3], R[4]) / D2R;
    } else {
        rot[0] = (sx > 0 ? 90 : -90);
        rot[2] = 0;
        rot[1] = atan2(-R[6], R[0]) / D2R;
    }
}

static void mvR(const double *R, const double *v, double *o) {
    for (int i = 0; i < 3; i++) o[i] = R[i * 3] * v[0] + R[i * 3 + 1] * v[1] + R[i * 3 + 2] * v[2];
}

static void mvRT(const double *R, const double *v, double *o) {
    for (int i = 0; i < 3; i++) o[i] = R[i] * v[0] + R[3 + i] * v[1] + R[6 + i] * v[2];
}
