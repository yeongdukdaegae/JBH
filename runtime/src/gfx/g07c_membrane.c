/* g07c_membrane.c — 고무막 · 누르기
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static PhysMat *matFind(const char *in) {
    for (int i = 0; in && i < nPMats; i++)
        if (PMATS[i].id == in) return &PMATS[i];
    return NULL;
}

static void membMake(Node *c, const char *in, const double *p, const double *wd, double k, const char *color,
                     const char *mat) {
    PhysMat *t = matFind(mat);
    int adv = t && t->adv;
    double den = adv && t->aden > 0 ? t->aden : 1 / 0.22;
    int lo = adv && t->aden > 0 ? 2 : 6, hi = adv && t->aden > 0 ? 64 : 40;
    int nx = (int)lround(wd[0] * den), nz = (int)lround(wd[1] * den);
    if (nx < lo) nx = lo;
    if (nz < lo) nz = lo;
    if (nx > hi) nx = hi;
    if (nz > hi) nz = hi;
    int conn = adv && t->acon ? t->acon : 8;
    Memb *M = membOf(in);
    int inv = M ? M->inv : 0;
    double sres = M ? M->selfRes : 0;
    if (M &&
        (M->nx != nx || M->nz != nz || M->conn != conn || fabs(M->w - wd[0]) > 1e-9 || fabs(M->d - wd[1]) > 1e-9)) {
        for (int q = 0; q < nMBS; q++)
            if (MBS[q] == M) {
                mbFree(M);
                MBS[q] = MBS[--nMBS];
                break;
            }
        M = NULL;
    }
    Model3 *md = M ? M->md : m3_grid(nx, nz, wd[0] / nx, wd[1] / nz);
    double one[3] = {1, 1, 1};
    modelPut(in, md, p, one, color, c);
    if (!M) {
        M = jb_calloc(sizeof(Memb));
        M->id = in;
        M->md = md;
        M->nx = nx;
        M->nz = nz;
        M->np = (nx + 1) * (nz + 1);
        M->w = wd[0];
        M->d = wd[1];
        M->conn = conn;
        M->x = jb_alloc(sizeof(double) * 3 * M->np);
        M->xp = jb_alloc(sizeof(double) * 3 * M->np);
        M->v = jb_calloc(sizeof(double) * 3 * M->np);
        M->pin = jb_calloc(M->np);
        int cap = 4 * M->np;
        M->cs = jb_alloc(sizeof(int) * 2 * cap);
        M->cl = jb_alloc(sizeof(double) * cap);
        M->li = jb_alloc(sizeof(int) * 4 * M->np);
        M->vul = jb_calloc(sizeof(double) * M->np);
        for (int q = 0; q < 4 * M->np; q++) M->li[q] = -1;
        /* 조금 짧게 = 팽팽하게 당겨 둠 */
        double dx = wd[0] / nx, dz = wd[1] / nz, dg = sqrt(dx * dx + dz * dz), pre = 0.985;
        /* 연결부 수: 4 = 가로 · 세로 · 6 = + 대각선 하나 · 8 = + 대각선 둘 (기본) */
        for (int j = 0; j <= nz; j++)
            for (int i = 0; i <= nx; i++) {
                int a = i + j * (nx + 1);
                if (i < nx) {
                    M->li[a * 4] = M->nc;
                    M->cs[M->nc][0] = a;
                    M->cs[M->nc][1] = a + 1;
                    M->cl[M->nc++] = dx * pre;
                }
                if (j < nz) {
                    M->li[a * 4 + 1] = M->nc;
                    M->cs[M->nc][0] = a;
                    M->cs[M->nc][1] = a + nx + 1;
                    M->cl[M->nc++] = dz * pre;
                }
                if (i < nx && j < nz && conn >= 6) {
                    M->li[a * 4 + 2] = M->nc;
                    M->cs[M->nc][0] = a;
                    M->cs[M->nc][1] = a + nx + 2;
                    M->cl[M->nc++] = dg * pre;
                }
                if (i < nx && j < nz && conn >= 8) {
                    M->li[a * 4 + 3] = M->nc;
                    M->cs[M->nc][0] = a + 1;
                    M->cs[M->nc][1] = a + nx + 1;
                    M->cl[M->nc++] = dg * pre;
                }
            }
        M->ok = jb_alloc(M->nc ? M->nc : 1);
        for (int P = 0; P < 2 && P < md->np; P++) {
            Part3 *pt = &md->p[P];
            M->n0[P] = pt->ntri;
            M->t0[P] = jb_alloc(sizeof(int) * 3 * (pt->ntri + 1));
            M->u0[P] = jb_alloc(sizeof(float) * 6 * (pt->ntri + 1));
            memcpy(M->t0[P], pt->t, sizeof(int) * 3 * pt->ntri);
            memcpy(M->u0[P], pt->uv, sizeof(float) * 6 * pt->ntri);
        }
        MBS = jb_realloc(MBS, sizeof(Memb *) * (nMBS + 1));
        MBS[nMBS++] = M;
        M->inv = inv;
        M->selfRes = sres;
    }
    /* 같은 id 로 다시 = 평평하게 · 찢어진 것도 다시 붙음 */
    memset(M->ok, 1, M->nc ? M->nc : 1);
    M->torn = 0;
    M->tdirty = 1;
    M->mat = t ? t->id : NULL;
    M->rup = adv && t->rup;
    M->lim = adv ? t->alim : 0;
    M->k = k;
    memcpy(M->P, p, sizeof M->P);
    snprintf(M->color, sizeof M->color, "%s", color);
    M->dx = wd[0] / nx;
    M->dz = wd[1] / nz;
    M->x0 = p[0] - wd[0] / 2;
    M->z0 = p[2] - wd[1] / 2;
    M->y0 = p[1];
    M->pr = 0.6 * fmax(M->dx, M->dz);
    M->im = M->np / (0.25 * wd[0] * wd[1]);
    M->alpha = 8e-3 * pow(10, 1 - 2 * k); /* 강성 0 = 아주 늘어남 · 1 = 팽팽함 */
    for (int j = 0; j <= nz; j++)
        for (int i = 0; i <= nx; i++) {
            int a = i + j * (nx + 1);
            double *x = &M->x[a * 3];
            x[0] = M->x0 + i * M->dx;
            x[1] = p[1];
            x[2] = M->z0 + j * M->dz;
            memcpy(&M->xp[a * 3], x, sizeof(double) * 3);
            M->v[a * 3] = M->v[a * 3 + 1] = M->v[a * 3 + 2] = 0;
            /* setSelfResist 0 = 불변 강체: 모든 마디를 고정 (평평한 판 그대로) */
            M->pin[a] = M->inv || i == 0 || j == 0 || i == nx || j == nz;
        }
    for (int q = 0; q < M->np; q++) {
        md->v[q][0] = M->x[q * 3] - p[0];
        md->v[q][1] = 0;
        md->v[q][2] = M->x[q * 3 + 2] - p[2];
    }
    md->bbV = NULL;
    md->rad = 0;
    if (!boxOn) {
        boxOn = 1;
        boxLast = perf_now();
    }
}

static void setMembrane(Node *c, Env *env) {
    double p[3], wd[2];
    mat13(c->args.v[0], env, p);
    mat12(c->args.v[1], env, wd);
    if (!(wd[0] > 0 && wd[1] > 0)) RT(c->args.v[1], "크기는 0 보다 커야 합니다");
    const char *id = idArg(c, 2, env);
    double k = numArg(c->args.v[3], env);
    if (!(k >= 0 && k <= 1)) RT(c->args.v[3], "강성은 0 ~ 1 입니다");
    char color[8];
    colorArg(c->args.v[4], env, color);
    const char *in = jb_in(id);
    Memb *M = membOf(in);
    membMake(c, in, p, wd, k, color, M ? M->mat : NULL);
}

static void membMat(
    Node *c, Env *env) { /* jook.setObjMaterialAs("고무막", "머티리얼") — setAdvMate 를 고무막에 (격자를 다시 만듦) */
    const char *in = jb_in(idArg(c, 0, env));
    Memb *M = membOf(in);
    PhysMat *t = matOf(c, env, 1);
    if (t->adv && t->acon && t->acon != 4 && t->acon != 6 && t->acon != 8)
        RT(c->args.v[1],
           "고무막의 연결부 수는 4 · 6 · 8 입니다 (머티리얼 '%s' 은(는) %d 입니다 — 18 · 26 은 말랑한 몸용)", t->id,
           t->acon);
    double p[3], wd[2] = {M->w, M->d}, k = M->k;
    char color[8];
    memcpy(p, M->P, sizeof p);
    memcpy(color, M->color, sizeof color);
    membMake(c, in, p, wd, k, color, t->id);
}

static Memb *membOf(const char *id) {
    for (int q = 0; q < nMBS; q++)
        if (MBS[q]->id == id) return MBS[q];
    return NULL;
}

static void membMake(Node *c, const char *in, const double *p, const double *wd, double k, const char *color,
                     const char *mat);

/* 0 = 불변 강체 (평평하게 되돌리고 모든 마디 고정 · 찢어지지 않음) */
static int membSelf(Node *c, const char *in, double f) {
    Memb *M = membOf(in);
    if (!M) return 0;
    int was = M->inv;
    M->selfRes = f;
    M->inv = f == 0;
    if (M->inv != was) {
        double p[3], wd[2] = {M->w, M->d};
        char color[8];
        memcpy(p, M->P, sizeof p);
        memcpy(color, M->color, sizeof color);
        membMake(c, in, p, wd, M->k, color, M->mat);
    }
    return 1;
}

/* 격자 점 [x, y, z] (처음 만들 때 맨 왼쪽 아래 = [0, 0, 0] · 고무막은 [x, 0, z]) → 마디 번호 */
static double *vulAt(Node *c, Node *pa, Env *env, const char *id, int make) {
    const char *in = jb_in(id);
    Memb *M = membOf(in);
    double p[3];
    mat13(pa, env, p);
    int g[3];
    for (int a = 0; a < 3; a++) {
        if (p[a] != floor(p[a])) RT(pa, "격자 점은 정수입니다 (받은 값: [%g, %g, %g])", p[0], p[1], p[2]);
        g[a] = (int)p[a];
    }
    if (M) {
        if (g[1] != 0 || g[0] < 0 || g[2] < 0 || g[0] > M->nx || g[2] > M->nz)
            RT(pa, "고무막 '%s' 의 격자 점은 [0 ~ %d, 0, 0 ~ %d] 입니다 (받은 값: [%d, %d, %d])", id, M->nx, M->nz,
               g[0], g[1], g[2]);
        return &M->vul[g[0] + g[2] * (M->nx + 1)];
    }
    Obj *o = objOf(id, c);
    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    Soft *s = o->soft;
    if (!s || s->dim != 3)
        RT(c, "'%s' 은(는) 고무막도 말랑한 3D 몸도 아닙니다 (setMembrane · 다섯째 칸이 있는 머티리얼)", id);
    int N0 = softN(s, 0), N1 = softN(s, 1);
    for (int a = 0; a < 3; a++)
        if (g[a] < 0 || g[a] > s->na[a])
            RT(pa, "'%s' 의 격자 점은 [0 ~ %d, 0 ~ %d, 0 ~ %d] 입니다 (받은 값: [%d, %d, %d])", id, s->na[0], s->na[1],
               s->na[2], g[0], g[1], g[2]);
    if (!s->vul) {
        if (!make) return NULL;
        s->vul = jb_calloc(sizeof(double) * s->nn);
    }
    return &s->vul[g[0] + g[1] * N0 + g[2] * N0 * N1];
}

Value wak_query(Node *e, Env *env) { /* wak.getVunerable([x, y, z], "id") */
    char *id = strArg(e->args.v[1], env);
    double *v = vulAt(e, e->args.v[0], env, id, 0);
    free(id);
    return v_num(v ? *v : 0);
}

/* 누르기 (3단계): 그 자리 둘레 입자에 속도 (단위/초 = 힘 / 100 · 가운데 쪽으로 · 고무막은 아래로) */
static void wakPokeSB(Obj *o, const double *p, double f) {
    SB *b = sbOf(o);
    if (!b) return;
    double d[3] = {b->c[0] - p[0], b->c[1] - p[1], b->c[2] - p[2]}, L = sqrt(dot3g(d, d)),
           sg = fmax(b->rad, 0.05) * 0.6;
    if (L < 1e-9) {
        d[0] = d[2] = 0;
        d[1] = -1;
        L = 1;
    }
    for (int i = 0; i < b->np; i++) {
        double *x = &b->x[i * 3], e[3] = {x[0] - p[0], x[1] - p[1], x[2] - p[2]},
               w = exp(-dot3g(e, e) / (sg * sg)) * f / 100;
        for (int a = 0; a < 3; a++) b->v[i * 3 + a] += d[a] / L * w;
    }
}

static int wakPokeMemb(const char *id, const double *p, double f) {
    Memb *M = membOf(id);
    if (!M) return 0;
    double sg = 3 * fmax(M->dx, M->dz);
    for (int i = 0; i < M->np; i++) {
        if (M->pin[i]) continue;
        double *x = &M->x[i * 3], e[3] = {x[0] - p[0], 0, x[2] - p[2]};
        M->v[i * 3 + 1] -= exp(-dot3g(e, e) / (sg * sg)) * f / 100;
    }
    return 1;
}
