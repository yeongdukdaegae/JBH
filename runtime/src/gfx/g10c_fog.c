/* 점 안개 — oje.setFog / dis.setFog (점에서 뿜는 안개 덩어리 · 바람 · 뜨고 가라앉음 · 땅을 타고 흐름) */
typedef struct {
    const char *id;
    int dim, on;
    double P[3];
    const char *fol;
    double d[3], ang, rad, str, gen, life, rise, acc;
    unsigned char c[3];
    void *img;
    float uv[4];
} FogE;

#define FOGE_MAX 64
static FogE FOGE[FOGE_MAX];
static int nFOGE;
static double FOG_WIND[2][3]; /* [0] = 2D · [1] = 3D */
FogP FOGP[FOGP_MAX];
int nFOGP;
static unsigned FOG_RS = 12345u;

static double fogRnd(void) {
    FOG_RS = FOG_RS * 1664525u + 1013904223u;
    return (FOG_RS >> 8) / 16777216.0;
}

static FogE *fogOf(const char *id) {
    for (int i = 0; i < nFOGE; i++)
        if (FOGE[i].id == id) return &FOGE[i];
    return NULL;
}

static void fogEmit(FogE *E) {
    double P[3];
    memcpy(P, E->P, sizeof P);
    if (E->fol) {
        Obj *o = gfx_obj(E->fol);
        if (!o || o->dead) return;
        P[0] = o->pos[0];
        P[1] = o->pos[1];
        P[2] = o->m3 ? o->m3->z : 0;
    }
    double sp = sqrt(E->d[0] * E->d[0] + E->d[1] * E->d[1] + E->d[2] * E->d[2]), u[3] = {0, 1, 0};
    if (sp > 1e-9)
        for (int k = 0; k < 3; k++) u[k] = E->d[k] / sp;
    double a = E->ang * M_PI / 180 / 2, dir[3]; /* 원뿔 안 고른 방향 (각 360 = 사방) */
    if (E->dim == 3) {
        double ca = cos(fmin(M_PI, a)), z = 1 - fogRnd() * (1 - ca), ph = fogRnd() * 2 * M_PI,
               rr = sqrt(fmax(0, 1 - z * z));
        double t1[3] = {fabs(u[1]) < 0.9 ? -u[2] : 1, fabs(u[1]) < 0.9 ? 0 : 0, fabs(u[1]) < 0.9 ? u[0] : 0};
        if (fabs(u[1]) >= 0.9) {
            t1[0] = 1;
            t1[1] = 0;
            t1[2] = 0;
        }
        double l = sqrt(t1[0] * t1[0] + t1[1] * t1[1] + t1[2] * t1[2]);
        for (int k = 0; k < 3; k++) t1[k] /= l;
        double t2[3] = {u[1] * t1[2] - u[2] * t1[1], u[2] * t1[0] - u[0] * t1[2], u[0] * t1[1] - u[1] * t1[0]};
        for (int k = 0; k < 3; k++) dir[k] = u[k] * z + (t1[k] * cos(ph) + t2[k] * sin(ph)) * rr;
    } else {
        double b = atan2(u[1], u[0]) + (fogRnd() * 2 - 1) * fmin(M_PI, a);
        dir[0] = cos(b);
        dir[1] = sin(b);
        dir[2] = 0;
    }
    FogP *q = nFOGP < FOGP_MAX ? &FOGP[nFOGP++] : &FOGP[(int)(fogRnd() * FOGP_MAX) % FOGP_MAX];
    double s = sp * (0.6 + 0.4 * fogRnd());
    for (int k = 0; k < 3; k++) {
        q->p[k] = (float)(P[k] + dir[k] * E->rad * 0.2 * fogRnd());
        q->v[k] = (float)(dir[k] * s);
    }
    q->age = 0;
    q->life = (float)(E->life / 1000.0 * (0.75 + 0.5 * fogRnd()));
    q->r0 = (float)(E->rad * (0.7 + 0.6 * fogRnd()));
    q->a = (float)(E->str * 0.35);
    q->rs = (float)E->rise;
    memcpy(q->c, E->c, 3);
    q->dim = (unsigned char)E->dim;
    q->img = E->img;
    memcpy(q->uv, E->uv, sizeof q->uv);
}

static int fogNo2D(void) {
    static int v = -1;
    if (v < 0) v = getenv("JDH_NOFOG2DCOL") != NULL;
    return v;
}

static void fogPush2(FogP *q) { /* 2D: 충돌체 (바닥 · 벽) 를 뚫지 않고 면을 따라 흐름 */
    double r = q->r0 * (0.6 + 0.8 * q->age / q->life), pad = r * 0.35;
    for (int j = 0; j < NORD; j++) {
        Obj *o = ORD[j];
        if (!o || o->dead || o->off || !o->hasCol || o->m3 || o->isTrig) continue;
        double a = o->angle * 0.017453292519943295, cs = cos(a), sn = sin(a), cx = o->pos[0] + o->colOff[0],
               cy = o->pos[1] + o->colOff[1];
        double hx = fabs(o->colSize[0]) / 2 + pad, hy = fabs(o->colSize[1]) / 2 + pad, dx = q->p[0] - cx,
               dy = q->p[1] - cy;
        double lx = cs * dx + sn * dy, ly = -sn * dx + cs * dy;
        if (fabs(lx) >= hx || fabs(ly) >= hy) continue;
        double ox = hx - fabs(lx), oy = hy - fabs(ly), nx, ny; /* 가까운 면으로 밀어냄 */
        if (ox < oy) {
            lx = lx < 0 ? -hx : hx;
            nx = lx < 0 ? -1 : 1;
            ny = 0;
        } else {
            ly = ly < 0 ? -hy : hy;
            nx = 0;
            ny = ly < 0 ? -1 : 1;
        }
        q->p[0] = (float)(cx + cs * lx - sn * ly);
        q->p[1] = (float)(cy + sn * lx + cs * ly);
        double wx = cs * nx - sn * ny, wy = sn * nx + cs * ny, vn = q->v[0] * wx + q->v[1] * wy;
        /* 들어가던 힘 절반은 옆으로 퍼짐 */
        if (vn < 0) {
            double tx = -wy, ty = wx, vt = q->v[0] * tx + q->v[1] * ty, sp = -vn * 0.5 * (vt >= 0 ? 1 : -1);
            q->v[0] = (float)((vt + sp) * tx);
            q->v[1] = (float)((vt + sp) * ty);
        }
    }
}

void gfx_fog_step(int dim, double dt) {
    if (dt <= 0) return;
    if (dt > 0.1) dt = 0.1;
    for (int i = 0; i < nFOGE; i++) {
        FogE *E = &FOGE[i];
        if (E->dim != dim || !E->on) continue;
        E->acc += dt * 1000;
        int n = 0;
        while (E->acc >= E->gen && n < 64) {
            E->acc -= E->gen;
            fogEmit(E);
            n++;
        }
        if (E->acc > E->gen) E->acc = 0;
    }
    const double *W = FOG_WIND[dim == 3];
    double kw = 1 - exp(-0.8 * dt), t = perf_now() / 1000.0;
    int w = 0;
    for (int i = 0; i < nFOGP; i++) {
        FogP *q = &FOGP[i];
        if (q->dim == dim) {
            q->age += (float)dt;
            if (q->age >= q->life) continue;
            for (int k = 0; k < 3; k++) q->v[k] += (float)((W[k] - q->v[k]) * kw); /* 바람 쪽으로 천천히 */
            q->v[1] += (float)(q->rs * dt); /* setFogRise: + 뜸 · − 가라앉음 (바람과 맞서 끝 빠르기 ≈ 세기 ÷ 0.8) */
            /* 꿈틀거림 */
            double wb = q->r0 * 0.25;
            q->v[0] += (float)(sin(t * 0.9 + i * 1.7) * wb * dt);
            if (dim == 3) q->v[2] += (float)(cos(t * 0.8 + i * 2.3) * wb * dt);
            else q->v[1] += (float)(cos(t * 0.8 + i * 2.3) * wb * dt);
            for (int k = 0; k < 3; k++) q->p[k] += q->v[k] * (float)dt;
            /* 땅에 닿음 → 위로 올리고 땅을 따라 옆으로 흐름 */
            if (dim == 3) {
                double y, r = q->r0 * (0.6 + 0.8 * q->age / q->life);
                if (terYAny(q->p[0], q->p[2], &y) && q->p[1] < y + r * 0.35) {
                    double gx0, gx1, gz0, gz1;
                    terYAny(q->p[0] + 0.5, q->p[2], &gx1);
                    terYAny(q->p[0] - 0.5, q->p[2], &gx0);
                    terYAny(q->p[0], q->p[2] + 0.5, &gz1);
                    terYAny(q->p[0], q->p[2] - 0.5, &gz0);
                    q->p[1] = (float)(y + r * 0.35);
                    if (q->v[1] < 0) {
                        q->v[0] -= (float)((gx1 - gx0) * 0.5 * -q->v[1]);
                        q->v[2] -= (float)((gz1 - gz0) * 0.5 * -q->v[1]);
                        q->v[1] = 0;
                    }
                }
            }
            if (dim == 2 && !fogNo2D()) fogPush2(q);
        }
        if (w != i) FOGP[w] = *q;
        w++;
    }
    nFOGP = w;
}

/* 카메라가 덩어리 안 → 그 진하기를 더해 화면을 덮음 (가운데 1 · 겉 0) */
double gfx_fog_inside(const double *eye, float *rgb) {
    double A = 0, cs[3] = {0, 0, 0};
    for (int i = 0; i < nFOGP; i++) {
        const FogP *q = &FOGP[i];
        if (q->dim != 3) continue;
        double r = q->r0 * (0.6 + 0.8 * q->age / q->life), d2 = 0;
        for (int k = 0; k < 3; k++) {
            double d = q->p[k] - eye[k];
            d2 += d * d;
        }
        if (d2 >= r * r) continue;
        double t = q->age / q->life,
               f = t < 0.15  ? t / 0.15
                   : t > 0.6 ? fmax(0, 1 - (t - 0.6) / 0.4)
                             : 1,
               a = q->a * f * (1 - sqrt(d2) / r) * 0.6;
        for (int k = 0; k < 3; k++) cs[k] += q->c[k] * a;
        A += a;
    }
    if (A <= 0) return 0;
    for (int k = 0; k < 3; k++) rgb[k] = (float)(cs[k] / A);
    return fmin(0.92, 1 - exp(-A));
}

static int fogCmd(Node *c, Env *env, const char *n, int dim) { /* oje. (dim 3) · dis. (dim 2) 안개 명령 — 처리하면 1 */
    if (IS("setFog")) { /* setFog([x, y, z] 또는 "오브젝트 id", [dx, dy, dz], 퍼짐 각, #색, 반지름, 진하기, 뿜는 간격 ms, 수명 ms, "안개 id") */
        FogE E;
        memset(&E, 0, sizeof E);
        E.dim = dim;
        E.on = 1;
        Value v = ev(c->args.v[0], env);
        if (v.k == V_STR) {
            objOf(v.u.s, c->args.v[0]);
            E.fol = jb_in(v.u.s);
        } else if (v.k == V_MAT && v.u.m->r == 1 && v.u.m->c == dim) {
            for (int k = 0; k < dim; k++) E.P[k] = v.u.m->d[k];
        } else {
            char *k = kind_txt(v);
            v_free(&v);
            RT(c->args.v[0],
               dim == 3 ? "자리에는 [x, y, z] 나 오브젝트 id (문자열) 를 넣습니다 (받은 값: %s)"
                        : "자리에는 [x, y] 나 오브젝트 id (문자열) 를 넣습니다 (받은 값: %s)",
               k);
        }
        v_free(&v);
        if (dim == 3) mat13(c->args.v[1], env, E.d);
        else mat12(c->args.v[1], env, E.d);
        E.ang = numArg(c->args.v[2], env);
        char cc[8];
        colorArg(c->args.v[3], env, cc);
        double q3[3];
        hexRgb(cc, q3);
        for (int k = 0; k < 3; k++) E.c[k] = (unsigned char)q3[k];
        E.rad = numArg(c->args.v[4], env);
        E.str = numArg(c->args.v[5], env);
        E.gen = numArg(c->args.v[6], env);
        E.life = numArg(c->args.v[7], env);
        E.id = idArg(c, 8, env);
        if (!(E.ang >= 0 && E.ang <= 360)) RT(c->args.v[2], "퍼짐 각은 0 ~ 360 (도) 이어야 합니다 (받은 값 %g)", E.ang);
        if (!(E.rad > 0)) RT(c->args.v[4], "반지름은 0 보다 커야 합니다 (받은 값 %g)", E.rad);
        if (!(E.str >= 0 && E.str <= 1)) RT(c->args.v[5], "진하기는 0 ~ 1 이어야 합니다 (받은 값 %g)", E.str);
        if (!(E.gen >= 5)) RT(c->args.v[6], "뿜는 간격은 5 ms 이상이어야 합니다 (받은 값 %g)", E.gen);
        if (!(E.life >= 50)) RT(c->args.v[7], "수명은 50 ms 이상이어야 합니다 (받은 값 %g)", E.life);
        E.uv[2] = E.uv[3] = 1;
        FogE *o = fogOf(E.id);
        if (o) {
            E.img = o->img;
            memcpy(E.uv, o->uv, sizeof E.uv);
            E.rise = o->rise;
            E.acc = o->acc;
            *o = E;
        } else {
            if (nFOGE >= FOGE_MAX)
                RT(c, "안개는 %d 개까지 만들 수 있습니다 (offFog · clearFog 로 지우십시오)", FOGE_MAX);
            FOGE[nFOGE++] = E;
        }
        redraw();
        return 1;
    }
    if (IS("setFogTexture")) { /* setFogTexture("안개 id", "텍스쳐 이름") — "" = 기본 (부드러운 구름 덩어리) */
        FogE *E = fogOf(jb_in(idArg(c, 0, env)));
        if (!E) RT(c->args.v[0], "안개 '%s' 이(가) 없습니다 (setFog 로 먼저 만드십시오)", idArg(c, 0, env));
        char *tid = strArg(c->args.v[1], env);
        E->img = NULL;
        E->uv[0] = E->uv[1] = 0;
        E->uv[2] = E->uv[3] = 1;
        if (*tid) {
            TexDef *d = hm_get(&texDefs, jb_in(tid));
            if (!d) {
                const char *ti = jb_in(tid);
                free(tid);
                RT(c->args.v[1], "'%s' 은(는) 텍스쳐 이름이 아닙니다 (mag.setasTexture 로 만든 이름 · 기본은 \"\")",
                   ti);
            }
            ImgE *e = imgOf(d->path, c);
            E->img = e->img;
            if (e->w > 0 && e->h > 0) {
                E->uv[0] = (float)(fmin(d->x1, d->x2) / e->w);
                E->uv[1] = (float)(fmin(d->y1, d->y2) / e->h);
                E->uv[2] = (float)(fmax(d->x1, d->x2) / e->w);
                E->uv[3] = (float)(fmax(d->y1, d->y2) / e->h);
            }
        }
        free(tid);
        redraw();
        return 1;
    }
    if (IS("setFogRise")) { /* setFogRise("안개 id", 세기) — + 뜸 (김 · 연기) · − 가라앉아 땅을 따라 흐름 (드라이아이스 · 새벽 안개) */
        FogE *E = fogOf(jb_in(idArg(c, 0, env)));
        if (!E) RT(c->args.v[0], "안개 '%s' 이(가) 없습니다 (setFog 로 먼저 만드십시오)", idArg(c, 0, env));
        E->rise = numArg(c->args.v[1], env);
        return 1;
    }
    /* 모든 안개를 미는 바람 [x, y, z] (단위/초) */
    if (IS("setFogWind")) {
        double w[3] = {0, 0, 0};
        if (dim == 3) mat13(c->args.v[0], env, w);
        else mat12(c->args.v[0], env, w);
        memcpy(FOG_WIND[dim == 3], w, sizeof w);
        return 1;
    }
    if (IS("offFog")) { /* 그만 뿜음 · 이미 나온 덩어리는 수명대로 흩어짐 */
        const char *id = jb_in(idArg(c, 0, env));
        for (int i = 0; i < nFOGE; i++)
            if (FOGE[i].id == id) {
                FOGE[i] = FOGE[--nFOGE];
                break;
            }
        return 1;
    }
    /* 이 차원 안개 모두 지움 (덩어리도 바로) */
    if (IS("clearFog")) {
        int k = 0;
        for (int i = 0; i < nFOGE; i++)
            if (FOGE[i].dim != dim) FOGE[k++] = FOGE[i];
        nFOGE = k;
        k = 0;
        for (int i = 0; i < nFOGP; i++)
            if (FOGP[i].dim != dim) FOGP[k++] = FOGP[i];
        nFOGP = k;
        redraw();
        return 1;
    }
    return 0;
}
