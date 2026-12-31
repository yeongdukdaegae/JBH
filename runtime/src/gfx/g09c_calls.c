/* g09c_calls.c — 액체 고르기 · Fluwery 명령
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static double fluCamDist(const Flu *F) { /* 메인 카메라 눈에서 액체 상자 (바닥 넓이 × 높이) 까지 */
    double top = F->y0 + (F->emode == FM_PART ? F->lny * F->sp : F->vol / (F->fw * F->fd)),
           lo[3] = {F->fx0, F->y0, F->fz0}, hi[3] = {F->fx0 + F->fw, top, F->fz0 + F->fd}, d2 = 0;
    for (int a = 0; a < 3; a++) {
        double e = CAM3.eye[a], d = e < lo[a] ? lo[a] - e : e > hi[a] ? e - hi[a] : 0;
        d2 += d * d;
    }
    return sqrt(d2);
}

/* 거리 단순화: 멀면 한 단계 (> D) · 두 단계 (> 2D) 아래 · 돌아올 때는 0.9 배 안으로 (경계에서 오락가락하지 않게) */
static void fluAuto(Flu *F) {
    double D = F->asd >= 0 ? F->asd : FLU_AUTO;
    int l = 0;
    if (D > 0 && F->lnx > 0 && F->lnz > 0) {
        double d = fluCamDist(F);
        l = d > 2 * D ? 2 : d > D ? 1 : 0;
        if (l < F->lvl) {
            double d9 = d / 0.9;
            l = d9 > 2 * D ? 2 : d9 > D ? 1 : 0;
        }
    }
    F->lvl = l;
    int m = F->mode + l;
    if (m > FM_VIS) m = FM_VIS;
    fluSetEMode(F, m);
}

static Flu *fluValid(int k) { /* 액체 오브젝트가 지워졌거나 다른 모델로 바뀌면 액체도 없앰 */
    Flu *F = FLS[k];
    Obj *o = obj_get(F->id);
    if (o && !o->dead && o->kind == OK_M3D && o->m3 && o->m3->model == F->md) return F;
    fluFree(F);
    FLS[k] = FLS[--nFLS];
    return NULL;
}

static void fluStep(Obj **B, int nb, double dt) { /* boxStep 끝에서: 1/60 초씩 (한 프레임 ≤ 4) */
    for (int k = nFLS - 1; k >= 0; k--) fluValid(k);
    if (!nFLS) return;
    static double HZ, acc;
    if (!HZ) {
        const char *e = getenv("JDH_FLU_HZ");
        HZ = e ? atof(e) : 60;
    }
    /* 고정 걸음 (1/60 초 · 남은 시간은 다음 프레임으로) · 한 프레임 ≤ 4 (느리면 액체만 느려짐) */
    acc += dt;
    int sub = (int)floor(acc * HZ + 1e-9);
    if (sub > 4) {
        sub = 4;
        acc = 4 / HZ;
    }
    acc -= sub / HZ;
    double h = 1 / HZ;
    if (!sub) return;
    static int st = -1;
    static double tS, tM, t0;
    static int nS, nM;
    if (st < 0) st = getenv("JDH_FLU_STATS") != NULL;
    double a0 = st ? perf_now() : 0;
    for (int k = 0; k < nFLS; k++) fluAuto(FLS[k]); /* 거리 단순화 (프레임마다 · 카메라에서 멀면 한 단계 아래) */
    /* 표면장력이 세면 (수은) 반 걸음씩 둘 (한 번에 당기면 덩어리가 터지듯 갈라짐) */
    for (int s = 0; s < sub; s++) {
        bcFill(B, nb);
        for (int k = 0; k < nFLS; k++) {
            Flu *F = FLS[k];
            if (F->emode != FM_PART) {
                flhSub(F, B, nb, h);
                continue;
            }
            int m = F->ten * F->sp / 0.12 > 0.5 ? 2 : 1;
            for (int q = 0; q < m; q++) fluSub(F, B, nb, h / m);
        }
    }
    double a1 = st ? perf_now() : 0;
    for (int k = 0; k < nFLS; k++) fluDraw(FLS[k]);
    if (st) { /* JDH_FLU_STATS=1: 2 초마다 걸음 · 표면 평균 ms (stderr) */
        tS += a1 - a0;
        nS += sub;
        tM += perf_now() - a1;
        nM++;
        if (!t0) t0 = a0;
        if (a0 - t0 > 2000) {
            int zz = 0;
            if (nFLS)
                for (int i = 0; i < FLS[0]->n; i++) zz += FLS[0]->slp[i] >= FLU_ZZ;
            fprintf(stderr,
                    "[flu] %s · 입자 %d (잠 %d) · 걸음 %.3f ms × %.0f/s · 표면 %.3f ms · 삼각형 %d · 화면 %.0f/s\n",
                    nFLS ? FM_NAME[FLS[0]->emode] : "-", nFLS ? FLS[0]->n : 0, zz, tS / nS, nS * 1000 / (a0 - t0),
                    tM / nM, nFLS ? FLS[0]->md->p[0].ntri : 0, nM * 1000 / (a0 - t0));
            tS = tM = 0;
            nS = nM = 0;
            t0 = a0;
        }
    }
}

static void fluMake(Node *c, const char *in, const double *p, const double *sz, const char *color) {
    Flu *F = fluOf(in);
    if (!F) {
        F = jb_calloc(sizeof(Flu));
        F->id = in;
        F->visc = 0.02;
        F->ten = 0.6; /* 머티리얼이 없으면 물 */
        F->mode = F->emode = FM_HEIGHT;
        F->asd = -1; /* 0.9.6: 기본 = 높이장 · 거리 단순화 = 전체 값 */
        Model3 *md = jb_calloc(sizeof(Model3));
        md->name = "liquid";
        md->wat = 1;
        md->np = 1;
        md->p = jb_calloc(sizeof(Part3));
        F->md = md;
        FLS = jb_realloc(FLS, sizeof(Flu *) * (nFLS + 1));
        FLS[nFLS++] = F;
        F->dens = 1; /* 머티리얼이 없으면 밀도 1 (물) */
        F->of0 = 0.02;
        F->ofm = 1;
        md->wat = 1;
        md->wf0 = 0.02f; /* 빛 · 거품은 물 (비침은 setClarity 또는 머티리얼 "water") */
    }
    /* 입자 하나의 질량 = 밀도 × 간격³ (jook 의 질량 = 밀도 × 부피 와 같은 단위) */
    F->sp = FLU_SP;
    fluCalib(F);
    F->mass = F->dens * F->sp * F->sp * F->sp;
    double one[3] = {1, 1, 1};
    memcpy(F->P, p, sizeof F->P);
    snprintf(F->color, sizeof F->color, "%s", color);
    Obj *o = modelPut(in, F->md, p, one, color, c);
    if (o && o->m3) o->m3->smo = 1; /* 부드러운 음영 (꼭짓점 법선) */
    F->n = 0;
    F->pour = 0;
    F->acc = 0;
    F->vol = 0;
    F->nrp = 0;
    F->tv = 0;
    int nx = (int)floor(sz[0] / F->sp + 1e-9), ny = (int)floor(sz[1] / F->sp + 1e-9),
        nz = (int)floor(sz[2] / F->sp + 1e-9);
    F->lnx = nx;
    F->lny = ny;
    F->lnz = nz;
    F->fx0 = p[0] - sz[0] / 2;
    F->fz0 = p[2] - sz[2] / 2;
    F->y0 = p[1] - sz[1] / 2;
    F->fw = nx * F->sp;
    F->fd = nz * F->sp;
    int em = F->mode + F->lvl;
    if (em > FM_VIS) em = FM_VIS;
    if (nx <= 0 || nz <= 0) em = FM_PART;
    long want = (long)nx * ny * nz;
    if (want > FLU_MAX && F->mode == FM_PART)
        RT(c->args.v[1],
           "입자가 너무 많습니다 (%ld 개 · 한도 %d) — 상자를 줄이거나 fl.setSpacing 을 키우십시오 (fl.setMode 가 \"height\" · \"visual\" 이면 한도 없음)",
           want, FLU_MAX);
    F->emode = em;
    if (em != FM_PART) { /* 높이장 · visual: 칸마다 같은 높이 (부피 = 입자로 채울 때와 같음 → fl.count 같음) */
        flhGrid(F);
        double hy = ny * F->sp;
        for (int q = 0; q < F->gx * F->gz; q++) F->hh[q] = hy;
        F->vol = (double)want * F->sp * F->sp * F->sp;
        fluDraw(F);
        if (!boxOn) {
            boxOn = 1;
            boxLast = perf_now();
        }
        return;
    }
    fluGrow(F, (int)(want > 0 ? want : 1));
    for (int z = 0; z < nz; z++)
        for (int y = 0; y < ny; y++)
            for (int x = 0; x < nx; x++) {
                int i = F->n++;
                double *q = &F->x[i * 3];
                q[0] = p[0] - sz[0] / 2 + (x + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp;
                q[1] = p[1] - sz[1] / 2 + (y + 0.5) * F->sp;
                q[2] = p[2] - sz[2] / 2 + (z + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp;
                F->v[i * 3] = F->v[i * 3 + 1] = F->v[i * 3 + 2] = 0;
                F->nn[i] = 30;
                F->slp[i] = 0;
            }
    F->nbAll = 1;
    fluDraw(F);
    if (!boxOn) {
        boxOn = 1;
        boxLast = perf_now();
    }
}

/* 실제 액체 (머티리얼을 만들지 않고 이름으로 · 같은 이름의 머티리얼을 만들면 그것이 먼저)
 *   밀도 = g/cm³ · 점성 = log10(점도 mPa·s) / 4 (물 1 → 0 · 꿀 10⁴ → 1) 에 가깝게 · 표면장력 = 물 72 mN/m → 0.6 ·
 *     수은 485 → 1 (그 사이 로그) */
/* 빛: f0 = 바로 볼 때 반사 ((n − 1) / (n + 1))² (물 n 1.333 → 0.02 · 기름 1.47 → 0.036) · clar = 보이는 거리 (m · 0 =
 *   안 비침: 우유 · 피 · 수은)
 *   fm = 거품 (물 1 · 끈적이거나 금속이면 0) · met = 금속 (수은: 거의 거울 · 반사 0.75) */
typedef struct {
    const char *en, *ko;
    double d, v, t, f0, clar, fm;
    int met;
} FluKind;

static const FluKind FLK[] = {{"water", "물", 1.0, 0.02, 0.45, 0.02, 3.0, 1.0, 0},
                              {"seawater", "바닷물", 1.025, 0.03, 0.46, 0.021, 1.2, 1.3, 0},
                              {"oil", "기름", 0.92, 0.45, 0.32, 0.036, 0.6, 0.15, 0},
                              {"honey", "꿀", 1.42, 0.95, 0.55, 0.04, 0.12, 0, 0},
                              {"mercury", "수은", 13.53, 0.03, 1.0, 0.75, 0, 0, 1},
                              {"milk", "우유", 1.03, 0.08, 0.5, 0.022, 0, 0.5, 0},
                              {"alcohol", "알코올", 0.79, 0.03, 0.22, 0.023, 3.0, 0.4, 0},
                              {"glycerin", "글리세린", 1.26, 0.8, 0.6, 0.036, 2.0, 0.05, 0},
                              {"blood", "피", 1.06, 0.15, 0.55, 0.025, 0, 0.3, 0},
                              {NULL, NULL, 0, 0, 0, 0, 0, 0, 0}};

static void fluOpt(Flu *F, double f0, double clar, double fm, int met) { /* 머티리얼의 빛 · 거품 → 모델 (그림이 읽음) */
    /* oclr = 실제 보이는 거리 (지금은 기록만 · 비침은 setClarity 로 켬) */
    F->of0 = f0;
    F->oclr = clar;
    F->ofm = fm;
    F->omet = met;
    if (F->md) {
        F->md->wat = met ? 2 : 1;
        F->md->wf0 = (float)f0;
    }
}

static void fluMat(Node *c, Env *env) { /* jook.setObjMaterialAs("액체", "머티리얼") — 밀도 · 점성 · 표면장력 */
    Flu *F = fluOf(jb_in(idArg(c, 0, env)));
    char *nm = strArg(c->args.v[1], env);
    const char *in = jb_in(nm);
    int user = 0;
    for (int i = 0; i < nPMats; i++)
        if (PMATS[i].id == in) user = 1;
    if (!user)
        for (const FluKind *k = FLK; k->en; k++)
            if (!strcmp(nm, k->en) || !strcmp(nm, k->ko)) {
                F->visc = k->v;
                F->ten = k->t;
                F->dens = k->d;
                F->mass = k->d * F->sp * F->sp * F->sp;
                fluOpt(F, k->f0, k->clar, k->fm, k->met);
                free(nm);
                return;
            }
    free(nm);
    PhysMat *t = matOf(c, env, 1);
    F->visc = t->fl ? t->fvisc : 0.02;
    F->ten = t->fl ? t->ften : 0.6;
    /* 직접 만든 머티리얼: 거품은 묽을수록 · 비침은 setClarity 로 */
    F->dens = t->d;
    F->mass = t->d * F->sp * F->sp * F->sp;
    fluOpt(F, 0.03, F->uclar ? F->clar : 0, fmax(0, 1 - F->visc * 1.5), 0);
}

static int fluCall(Node *c, Env *env, const char *n) {
    needObj(c);
    if (IS("setLiquid")) {
        double p[3], sz[3];
        mat13(c->args.v[0], env, p);
        mat13(c->args.v[1], env, sz);
        if (!(sz[0] >= 0 && sz[1] >= 0 && sz[2] >= 0)) RT(c->args.v[1], "크기는 0 이상입니다");
        const char *in = jb_in(idArg(c, 2, env));
        char color[8];
        colorArg(c->args.v[3], env, color);
        fluMake(c, in, p, sz, color);
        return S_OK;
    }
    if (IS("setSpacing")) {
        double s = numArg(c->args.v[0], env);
        if (!(s >= 0.01 && s <= 1)) RT(c->args.v[0], "입자 간격은 0.01 ~ 1 입니다 (받은 값: %g)", s);
        FLU_SP = s;
        return S_OK;
    }
    if (IS("setFluidMate")) {
        PhysMat *t = matOf(c, env, 0);
        double v = numArg(c->args.v[1], env), s = numArg(c->args.v[2], env);
        if (!(v >= 0 && v <= 1)) RT(c->args.v[1], "점성은 0 ~ 1 입니다 (받은 값: %g)", v);
        if (!(s >= 0 && s <= 1)) RT(c->args.v[2], "표면장력은 0 ~ 1 입니다 (받은 값: %g)", s);
        t->fl = 1;
        t->fvisc = v;
        t->ften = s;
        return S_OK;
    }
    if (IS("setAutoSimplify") && c->args.n == 1) { /* 전체 (모든 액체 · id 마다 값이 없으면) */
        double d = numArg(c->args.v[0], env);
        if (!(d >= 0)) RT(c->args.v[0], "거리는 0 이상입니다 (0 = 끔 · 받은 값: %g)", d);
        FLU_AUTO = d;
        return S_OK;
    }
    const char *in = jb_in(idArg(c, 0, env));
    Flu *F = fluOf(in);
    if (!F)
        RT(c->args.v[0], "액체 '%s' 이(가) 없습니다 (fl.setLiquid 로 먼저 만드십시오 · 빈 액체 = 크기 [0, 0, 0])", in);
    if (IS("pour")) {
        mat13(c->args.v[1], env, F->ep);
        mat13(c->args.v[2], env, F->ev);
        double r = numArg(c->args.v[3], env);
        if (!(r > 0 && r <= 20000)) RT(c->args.v[3], "초당 개수는 0 보다 크고 20000 이하입니다 (받은 값: %g)", r);
        F->rate = r;
        F->pour = 1;
        if (!boxOn) {
            boxOn = 1;
            boxLast = perf_now();
        }
        return S_OK;
    }
    if (IS("stopPour")) {
        F->pour = 0;
        F->acc = 0;
        return S_OK;
    }
    if (IS("setMode")) { /* "height" (기본) · "particle" · "visual" — 바로 바꿈 (부피 그대로) */
        char *m = strArg(c->args.v[1], env);
        int k = -1;
        for (int q = 0; q < 3; q++)
            if (!strcmp(m, FM_NAME[q])) k = q;
        if (k < 0) {
            char b[64];
            snprintf(b, sizeof b, "%s", m);
            free(m);
            RT(c->args.v[1], "액체 방식은 \"height\" · \"particle\" · \"visual\" 중 하나입니다 (받은 값: \"%s\")", b);
        }
        free(m);
        F->mode = k;
        int em = k + F->lvl;
        if (em > FM_VIS) em = FM_VIS;
        fluSetEMode(F, em);
        fluDraw(F);
        return S_OK;
    }
    /* 유체 투명도: 물속을 지나는 길이만큼 물색으로 흐려짐 (보이는 거리 = 바닥이 거의 안 보이는 길이 · 0 = 끔) + 물속
     * 안개 */
    if (IS("setClarity")) {
        double d = numArg(c->args.v[1], env);
        if (!(d >= 0)) RT(c->args.v[1], "보이는 거리는 0 이상입니다 (0 = 끔 · 받은 값: %g)", d);
        F->clar = d;
        F->uclar = 1;
        redraw();
        return S_OK;
    }
    if (IS("setAutoSimplify")) {
        double d = numArg(c->args.v[1], env);
        if (!(d >= 0)) RT(c->args.v[1], "거리는 0 이상입니다 (0 = 끔 · 받은 값: %g)", d);
        F->asd = d;
        return S_OK;
    }
    RT(c, "Fluwery 에 '%s' 명령어가 없습니다", c->name);
    return S_OK;
}

Value flu_query(
    Node *e,
    Env *
        env) { /* fl.count("id") = 입자 수 (height · visual = 부피 ÷ 간격³ + 날고 있는 물방울) · fl.mode("id") = 지금 쓰는 방식 */
    if (!strcmp(e->name, "isColSoaked")) {
        extern Value soak_query(Node * e, Env * env, int flu);
        return soak_query(e, env, 1);
    }
    char *id = strArg(e->args.v[0], env);
    Flu *F = fluOf(jb_in(id));
    free(id);
    if (!strcmp(e->name, "mode")) return v_str(F ? FM_NAME[F->emode] : "");
    return v_num(F ? (double)(F->n + lround(F->vol / (F->sp * F->sp * F->sp))) : 0);
}

/* render.c 가 프레임마다 읽음: setClarity 가 켜진 액체 — [x0, x1, z0, z1, 수면 높이, 흡수 (3 / 보이는 거리), r, g, b]
 * + 모델 */
int flu_waters(double (*w)[9], const Model3 **md, int max) {
    int n = 0;
    for (int q = 0; q < nFLS && n < max; q++) {
        Flu *F = FLS[q];
        if (F->clar <= 0 || F->fw <= 0 || F->fd <= 0) continue;
        Obj *o = obj_get(F->id);
        if (!o || o->dead || o->off || !o->m3 || o->m3->model != F->md) continue;
        double A = F->fw * F->fd, lv = F->y0 + (F->emode == FM_PART ? F->n * F->sp * F->sp * F->sp : F->vol) / A +
                                       (F->emode == FM_HEIGHT ? F->hg : 0);
        unsigned r = 60, g = 120, b = 160;
        if (F->color[0] == '#') sscanf(F->color + 1, "%02x%02x%02x", &r, &g, &b);
        double *W = w[n];
        W[0] = F->fx0;
        W[1] = F->fx0 + F->fw;
        W[2] = F->fz0;
        W[3] = F->fz0 + F->fd;
        W[4] = lv;
        W[5] = 3 / F->clar;
        W[6] = r;
        W[7] = g;
        W[8] = b;
        md[n] = F->md;
        n++;
    }
    /* 바다 · 호수 */
    {
        extern int sea_waters(double(*w)[9], const Model3 **md, int max);
        n += sea_waters(w + n, md + n, max - n);
    }
    return n;
}

extern const unsigned char *proj_bytes(const char *path, size_t *len);
