/* g10a3_cave.c — Terra 동굴
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- Terra 동굴 — tra.addCave · caveTunnel · caveRoom · cavePiece · caveCarve · setCaveTexture · loadCave · caveAt
 *   조각마다 3D 모델 오브젝트 "<동굴>_<i>_<j>_<k>" (음수는 m) · 면 = 벽 · 바닥 · 천장 (_1 · _2 · _3) · jook 폴리곤 몸
 *     (삼각형 그대로 · 움직이지 않음) */
static int terHoleAt(const Terra *T, double x, double z) {
    if (!T->hole) return 0;
    double fx = (x - T->lo[0]) / T->dx, fz = (z - T->lo[2]) / T->dz;
    if (!(fx >= 0 && fz >= 0)) return 0;
    int i = (int)fx, j = (int)fz;
    if (i >= T->nx - 1 || j >= T->nz - 1) return 0;
    return T->hole[(size_t)j * (T->nx - 1) + i];
}

static const char *caveOid(Cave *C, CaveCh *h) {
    if (!h->oid) {
        char b[300], n[3][16];
        int v[3] = {h->ci, h->cj, h->ck};
        for (int a = 0; a < 3; a++) snprintf(n[a], 16, v[a] < 0 ? "m%d" : "%d", v[a] < 0 ? -v[a] : v[a]);
        snprintf(b, sizeof b, "%s_%s_%s_%s", C->id, n[0], n[1], n[2]);
        h->oid = jb_in(b);
    }
    return h->oid;
}

static void caveTex(Cave *C, Obj *o, Node *c) {
    for (int k = 0; k < 3 && k < o->m3->nf; k++) {
        Obj *f = obj_get(o->m3->fids[k]);
        if (!f || f->kind != OK_F3D) continue;
        if (!C->tex[k] || !*C->tex[k]) {
            f->hasTex = 0;
            continue;
        }
        ImgE *e = imgOf(C->tex[k], c);
        f->hasTex = 1;
        f->tex.ref = e->img;
        f->tex.path = C->tex[k];
        f->tex.tid = NULL;
        f->tex.x1 = 0;
        f->tex.y1 = 0;
        f->tex.x2 = e->w;
        f->tex.y2 = e->h;
    }
}

/* 바뀐 조각: 구멍 → 하늘빛 → 메쉬 · 몸 · 텍스쳐 → 남은 조각의 하늘빛 · 구멍 칸의 풀 · 흩뿌린 것 */
static void caveSync(Cave *C, Node *c, int all) {
    Terra *T = C->T;
    if (all)
        for (int m = 0; m < C->nch; m++) C->ch[m]->dirty = 1;
    int nh = T ? cave_holes(T) : 0;
    cave_light(C);
    for (int m = 0; m < C->nch; m++) {
        CaveCh *h = C->ch[m];
        const char *id = caveOid(C, h);
        Obj *o = obj_get(id);
        if (!h->dirty) {
            if (o && o->m3 && o->m3->model && o->m3->model->sky) {
                double org[3] = {o->pos[0], o->pos[1], o->m3->z};
                cave_sky_mesh(C, o->m3->model, org);
                o->m3->model->cvsky = h->skymax / 255.0f;
            }
            continue;
        }
        h->dirty = 0;
        double org[3];
        Model3 *md = cave_mesh(C, h, org);
        if (!md) {
            if (o) scatDelObj(id);
            continue;
        }
        md->cvsky = h->skymax / 255.0f;
        double one[3] = {1, 1, 1};
        o = modelPut(id, md, org, one, "#ffffff", c);
        o->m3->smo = 1;
        o->m3->banch = 1;
        caveTex(C, o, c);
        gfx_poly_set(o, 4);
    }
    if (T && nh) { /* 입구: 풀 없앰 · 그 칸의 흩뿌린 것 지움 */
        if (!T->gsc) {
            size_t n = (size_t)T->nx * T->nz;
            T->gsc = jb_alloc(n * sizeof(float));
            for (size_t q = 0; q < n; q++) T->gsc[q] = 1;
        }
        for (int j = 0; j < T->nz - 1; j++)
            for (int i = 0; i < T->nx - 1; i++)
                if (T->hole[(size_t)j * (T->nx - 1) + i]) {
                    T->gsc[(size_t)j * T->nx + i] = T->gsc[(size_t)j * T->nx + i + 1] =
                        T->gsc[(size_t)(j + 1) * T->nx + i] = T->gsc[(size_t)(j + 1) * T->nx + i + 1] = 0;
                }
        T->gver++;
        for (int s = 0; s < nTSC; s++) {
            TerScat *S = TSC[s];
            if (S->ter != T->id) continue;
            int w = 0;
            for (int i = 0; i < S->n; i++) {
                Obj *o = obj_get(S->ids[i]);
                if (o && o->m3 && terHoleAt(T, o->pos[0], o->m3->z)) scatDelObj(S->ids[i]);
                else S->ids[w++] = S->ids[i];
            }
            S->n = w;
        }
    }
    redraw();
}

typedef struct {
    double c[3], r;
} CBall;

static double sdBall(const void *u, const double *p) {
    const CBall *B = u;
    double d[3] = {p[0] - B->c[0], p[1] - B->c[1], p[2] - B->c[2]};
    return B->r - sqrt(dot3g(d, d));
}

/* Emulator 붓 — 그 자리 (지형 안) 의 동굴에 공 모양으로 파기 · 메우기 */
void gfx_cave_brush(const double *p, double r, int fill) {
    Cave *C = NULL;
    for (int n = 0; n < nCAVES; n++) {
        Cave *K = CAVES[n];
        /* 바위 덩어리: 상자 둘레 안 */
        if (K->solid) {
            if (cave_base(K, p[0], p[1], p[2]) > -r) {
                C = K;
                break;
            }
            continue;
        }
        if (!K->T || !K->T->o || K->T->o->dead) continue;
        Terra *T = K->T;
        if (p[0] >= T->lo[0] && p[0] <= T->lo[0] + T->ext[0] && p[2] >= T->lo[2] && p[2] <= T->lo[2] + T->ext[2]) {
            C = K;
            break;
        }
    }
    if (!C) return;
    CBall B = {{p[0], p[1], p[2]}, r};
    double lo[3] = {p[0] - r, p[1] - r, p[2] - r}, hi[3] = {p[0] + r, p[1] + r, p[2] + r};
    cave_apply(C, lo, hi, sdBall, &B, fill, 0.35, r, 0);
    caveSync(C, NULL, 0);
}

/* 지형 높이가 바뀌면 동굴 메쉬 다시 */
void gfx_cave_terchanged(Terra *T, Node *c) {
    for (int n = 0; n < nCAVES; n++)
        if (CAVES[n]->T == T && CAVES[n]->nch) caveSync(CAVES[n], c, 1);
}

/* 모양들 (안 = 양수) */
typedef struct {
    double *p;
    int n;
    double r;
} CTun;

static double sdTun(const void *u, const double *p) {
    const CTun *t = u;
    double best = -1e9;
    for (int s = 0; s + 1 < (t->n > 1 ? t->n : 2); s++) {
        const double *a = t->p + 3 * s, *b = t->n > 1 ? t->p + 3 * (s + 1) : a;
        double ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, ap[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]},
               L = dot3g(ab, ab);
        double k = L > 1e-12 ? fmax(0, fmin(1, dot3g(ap, ab) / L)) : 0,
               q[3] = {a[0] + ab[0] * k, a[1] + ab[1] * k, a[2] + ab[2] * k},
               d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]};
        double s1 =
            fmin(t->r - sqrt(dot3g(d, d)), p[1] - (q[1] - 0.7 * t->r)); /* 바닥은 평평하게 (반지름의 0.7 아래) */
        if (s1 > best) best = s1;
    }
    return best;
}

typedef struct {
    double c[3], r[3];
} CRoom;

static double sdRoom(const void *u, const double *p) {
    const CRoom *R = u;
    double q[3];
    for (int a = 0; a < 3; a++) q[a] = (p[a] - R->c[a]) / R->r[a];
    double s = (1 - sqrt(dot3g(q, q))) * fmin(R->r[0], fmin(R->r[1], R->r[2]));
    return fmin(s, p[1] - (R->c[1] - 0.75 * R->r[1]));
}

/* kind: 0 room 1 hall 2 tunnel 3 shaft 4 ramp 5 dome 6 pillar 7 box */
typedef struct {
    int kind;
    double c[3], h[3], cy, sy;
} CPiece;

static double sdPiece(const void *u, const double *p) {
    const CPiece *P = u;
    double dx = p[0] - P->c[0], dz = p[2] - P->c[2], x = dx * P->cy - dz * P->sy, z = dx * P->sy + dz * P->cy,
           y = p[1] - P->c[1];
    double hw = P->h[0], hh = P->h[1], hd = P->h[2], mn = fmin(hw, fmin(hh, hd));
    switch (P->kind) {
        case 0: {
            double q[3] = {x / hw, y / hh, z / hd};
            return fmin((1 - sqrt(dot3g(q, q))) * mn, y + 0.75 * hh);
        }
        case 1: {
            double L = pow(pow(fabs(x / hw), 4) + pow(fabs(y / hh), 4) + pow(fabs(z / hd), 4), 0.25);
            return fmin((1 - L) * mn, y + 0.8 * hh);
        }
        case 2: {
            double m = fmin(hw, hh), zz = fmax(fabs(z) - (hd - m), 0), q[3] = {x / hw, y / hh, zz / m};
            return fmin((1 - sqrt(dot3g(q, q))) * m, y + 0.7 * hh);
        }
        case 3:
        case 6: {
            double q = sqrt((x / hw) * (x / hw) + (z / hd) * (z / hd));
            return fmin((1 - q) * fmin(hw, hd), hh - fabs(y));
        }
        case 4: {
            double cl = hw;
            return fmin(fmin(hw - fabs(x), hd - fabs(z)), cl - fabs(y - z * hh / hd));
        }
        case 5: {
            double q[3] = {x / hw, y / hh, z / hd};
            return fmin((1 - sqrt(dot3g(q, q))) * mn, y);
        }
        default: return fmin(hw - fabs(x), fmin(hh - fabs(y), hd - fabs(z)));
    }
}

typedef struct {
    const double (*t)[9];
    int nt;
    float (*bb)[6];
    double band;
} CMesh;

static double triDist(const double *p, const double *t) { /* 점 – 삼각형 거리 (Ericson) */
    const double *a = t, *b = t + 3, *c = t + 6;
    double ab[3], ac[3], ap[3], q[3];
    for (int k = 0; k < 3; k++) {
        ab[k] = b[k] - a[k];
        ac[k] = c[k] - a[k];
        ap[k] = p[k] - a[k];
    }
    double d1 = dot3g(ab, ap), d2 = dot3g(ac, ap);
    if (d1 <= 0 && d2 <= 0) memcpy(q, a, sizeof q);
    else {
        double bp[3] = {p[0] - b[0], p[1] - b[1], p[2] - b[2]}, d3 = dot3g(ab, bp), d4 = dot3g(ac, bp);
        if (d3 >= 0 && d4 <= d3) memcpy(q, b, sizeof q);
        else {
            double vc = d1 * d4 - d3 * d2;
            if (vc <= 0 && d1 >= 0 && d3 <= 0) {
                double v = d1 / (d1 - d3);
                for (int k = 0; k < 3; k++) q[k] = a[k] + v * ab[k];
            } else {
                double cp[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]}, d5 = dot3g(ab, cp), d6 = dot3g(ac, cp);
                if (d6 >= 0 && d5 <= d6) memcpy(q, c, sizeof q);
                else {
                    double vb = d5 * d2 - d1 * d6;
                    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
                        double w = d2 / (d2 - d6);
                        for (int k = 0; k < 3; k++) q[k] = a[k] + w * ac[k];
                    } else {
                        double va = d3 * d6 - d5 * d4;
                        if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
                            double w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
                            for (int k = 0; k < 3; k++) q[k] = b[k] + w * (c[k] - b[k]);
                        } else {
                            double den = 1 / (va + vb + vc), v = vb * den, w = vc * den;
                            for (int k = 0; k < 3; k++) q[k] = a[k] + ab[k] * v + ac[k] * w;
                        }
                    }
                }
            }
        }
    }
    double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]};
    return sqrt(dot3g(d, d));
}

static double sdMesh(const void *u, const double *p) {
    const CMesh *M = u;
    int cross = 0;
    double dmin = M->band;
    for (int k = 0; k < M->nt; k++) {
        const float *b = M->bb[k];
        const double *t = M->t[k];
        /* 위로 쏜 선이 삼각형을 지나는지 (xz 안 · 높이 위) */
        if (p[0] >= b[0] && p[0] <= b[3] && p[2] >= b[2] && p[2] <= b[5] && p[1] < b[4]) {
            double x0 = t[0], z0 = t[2], x1 = t[3], z1 = t[5], x2 = t[6], z2 = t[8],
                   den = (z1 - z2) * (x0 - x2) + (x2 - x1) * (z0 - z2);
            if (fabs(den) > 1e-15) {
                double l0 = ((z1 - z2) * (p[0] - x2) + (x2 - x1) * (p[2] - z2)) / den,
                       l1 = ((z2 - z0) * (p[0] - x2) + (x0 - x2) * (p[2] - z2)) / den, l2 = 1 - l0 - l1;
                if (l0 >= 0 && l1 >= 0 && l2 > 0 && l0 * t[1] + l1 * t[4] + l2 * t[7] > p[1]) cross++;
            }
        }
        if (p[0] < b[0] - dmin || p[0] > b[3] + dmin || p[1] < b[1] - dmin || p[1] > b[4] + dmin ||
            p[2] < b[2] - dmin || p[2] > b[5] + dmin)
            continue;
        double d = triDist(p, t);
        if (d < dmin) dmin = d;
    }
    return cross & 1 ? dmin : -dmin;
}

typedef struct {
    double b[3], L, r;
    int dir;
} CCone; /* 종유석 (dir −1: 밑동 b 에서 아래로 L) · 석순 (dir +1: 위로) */

static double sdCone(const void *u, const double *p) {
    const CCone *K = u;
    double t = (p[1] - K->b[1]) * K->dir, dx = p[0] - K->b[0], dz = p[2] - K->b[2], d = sqrt(dx * dx + dz * dz);
    double f = 1 - t / K->L;
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    double r = K->r * pow(f, 0.75); /* 밑동은 굵고 끝은 뾰족 */
    return fmin(r - d, fmin(K->L - t, t + 2 * K->r)); /* 밑동 쪽은 바위 속으로 2 반지름 */
}

/* saveCave 로 쓴 파일 (같은 실행에서 loadCave 가 바로 읽게) */
typedef struct {
    char *path;
    unsigned char *b;
    size_t n;
} CaveMem;

static CaveMem *CMEM;
static int nCMEM;

static void caveMemPut(const char *path, unsigned char *b, size_t n) {
    for (int i = 0; i < nCMEM; i++)
        if (!strcmp(CMEM[i].path, path)) {
            free(CMEM[i].b);
            CMEM[i].b = b;
            CMEM[i].n = n;
            return;
        }
    CMEM = jb_realloc(CMEM, sizeof(CaveMem) * (nCMEM + 1));
    CMEM[nCMEM].path = jb_strdup(path);
    CMEM[nCMEM].b = b;
    CMEM[nCMEM].n = n;
    nCMEM++;
}

static const unsigned char *caveMemGet(const char *raw, const char *from, size_t *n) {
    char *p = path_resolve(raw, from);
    if (!p) return NULL;
    for (int i = 0; i < nCMEM; i++)
        if (!strcmp(CMEM[i].path, p)) {
            free(p);
            *n = CMEM[i].n;
            return CMEM[i].b;
        }
    free(p);
    return NULL;
}

static double caveRnd(unsigned *st);

static Cave *caveArg(Node *c, Env *env) {
    char *id = strArg(c->args.v[0], env);
    const char *in = jb_in(id);
    free(id);
    Cave *C = cave_of(in);
    if (!C || (C->T ? !C->T->o || C->T->o->dead : !C->solid))
        RT(c->args.v[0],
           "동굴 '%s' 이(가) 없습니다 (tra.addCave(\"지형\", \"%s\", 칸 크기) · tra.addRockCave 로 먼저 만드십시오)",
           in, in);
    return C;
}

static void caveBig(Node *c, Cave *C, const double *lo, const double *hi) {
    double v = 1;
    for (int a = 0; a < 3; a++) v *= (hi[a] - lo[a]) / C->cs + 10;
    if (v > 2.5e7)
        RT(c, "동굴 모양이 너무 큽니다 (칸 %.0f 개 · 한 번에 2500 만 칸까지 · 칸 크기를 키우거나 나누어 파십시오)", v);
}

/* caveSystem 씨앗 난수 */
static double caveRnd(unsigned *st) {
    *st = *st * 1664525u + 1013904223u;
    return (*st >> 8) / 16777216.0;
}

static int caveCall(Node *c, Env *env, const char *n) {
    if (IS("addRockCave")) { /* tra.addRockCave("동굴", [가운데], [w, h, d], 칸 크기) — 지형 없이 순수한 바위 덩어리 (상자 안 = 바위 · 파낸 곳만 보임) */
        char *ci = strArg(c->args.v[0], env);
        const char *in = jb_in(ci);
        free(ci);
        if (!*in || strchr(in, '<') || strchr(in, '>') || strchr(in, ' '))
            RT(c->args.v[0], "동굴 id 는 빈칸 · < > 없이 씁니다");
        double bc[3], sz[3];
        mat13(c->args.v[1], env, bc);
        mat13(c->args.v[2], env, sz);
        for (int a = 0; a < 3; a++)
            if (!(sz[a] > 0)) RT(c->args.v[2], "크기 [w, h, d] 는 0 보다 큽니다");
        double cs = numArg(c->args.v[3], env);
        if (!(cs >= 0.1 && cs <= 8)) RT(c->args.v[3], "칸 크기는 0.1 ~ 8 (세계 단위) 입니다 (받은 값: %g)", cs);
        Cave *old = cave_of(in);
        Terra *oT = old ? old->T : NULL;
        if (old) {
            for (int m = 0; m < old->nch; m++)
                if (obj_get(caveOid(old, old->ch[m]))) scatDelObj(caveOid(old, old->ch[m]));
        }
        Cave *C = cave_new(in, NULL, cs);
        C->solid = 1;
        for (int a = 0; a < 3; a++) {
            C->bc[a] = bc[a];
            C->bh[a] = sz[a] / 2;
        }
        for (int p = 0; p < 3; p++) {
            double m = fmax(1, round(C->tile[p] / cs));
            C->tile[p] = m * cs;
        }
        if (oT) cave_holes(oT);
        redraw();
        return S_OK;
    }
    if (IS("addCave")) { /* tra.addCave("지형", "동굴", 칸 크기) — 같은 id 로 다시 부르면 비움 */
        char *ti = strArg(c->args.v[0], env);
        int rock = !*ti;
        Terra *T = rock ? NULL : terOf(jb_in(ti));
        free(ti); /* 지형 "" = 바위 월드 (지형 없이 어디나 바위 · 안을 파냄) */
        if (!T && !rock)
            RT(c->args.v[0],
               "지형이 없습니다 (tra.setTerrain · setTerrainNoise · setTerrainFlat 로 먼저 만드십시오 · 지형 없이 바위 월드는 \"\")");
        char *ci = strArg(c->args.v[1], env);
        const char *in = jb_in(ci);
        free(ci);
        if (!*in || strchr(in, '<') || strchr(in, '>') || strchr(in, ' '))
            RT(c->args.v[1], "동굴 id 는 빈칸 · < > 없이 씁니다");
        double cs = numArg(c->args.v[2], env);
        if (!(cs >= 0.1 && cs <= 8)) RT(c->args.v[2], "칸 크기는 0.1 ~ 8 (세계 단위) 입니다 (받은 값: %g)", cs);
        Cave *old = cave_of(in);
        if (old) {
            for (int m = 0; m < old->nch; m++)
                if (obj_get(caveOid(old, old->ch[m]))) scatDelObj(caveOid(old, old->ch[m]));
        }
        Cave *C = cave_new(in, T, cs);
        if (rock) C->solid = 2;
        for (int p = 0; p < 3; p++) {
            double m = fmax(1, round(C->tile[p] / cs));
            C->tile[p] = m * cs;
        }
        if (old && old->T) cave_holes(old->T);
        if (T) cave_holes(T);
        redraw();
        return S_OK;
    }
    Cave *C = caveArg(c, env);
    if (IS("caveTunnel")) { /* ("동굴", [[x, y, z], …], 반지름, 거칠기) */
        int np;
        double *pts = rowsArg(c->args.v[1], env, 3, &np, "굴 길 점은 [[x, y, z], …]");
        double r = numArg(c->args.v[2], env), ro = numArg(c->args.v[3], env);
        if (np < 1) {
            free(pts);
            RT(c->args.v[1], "굴 길에 점이 하나 이상 필요합니다");
        }
        if (!(r > 0)) {
            free(pts);
            RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        }
        if (!(ro >= 0 && ro <= 1)) {
            free(pts);
            RT(c->args.v[3], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", ro);
        }
        double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300};
        for (int i = 0; i < np; i++)
            for (int a = 0; a < 3; a++) {
                lo[a] = fmin(lo[a], pts[3 * i + a] - r);
                hi[a] = fmax(hi[a], pts[3 * i + a] + r);
            }
        caveBig(c, C, lo, hi);
        CTun t = {pts, np, r};
        cave_apply(C, lo, hi, sdTun, &t, 0, ro, r, 0);
        free(pts);
        caveSync(C, c, 0);
        return S_OK;
    }
    if (IS("caveSystem")) { /* ("동굴", [가운데], [w, h, d], 씨앗, [큰 방 수, 갈래 수], [굴 반지름 min, max]) — 거대 동굴: 큰 방들을 구불구불한 굴로 잇고 (최소 신장 나무 + 고리 몇 개) 막다른 갈래 · 큰 방에는 돌기둥 */
        double cc[3], sz[3], nr[2], rr[2];
        mat13(c->args.v[1], env, cc);
        mat13(c->args.v[2], env, sz);
        int seed = (int)numArg(c->args.v[3], env);
        mat12(c->args.v[4], env, nr);
        mat12(c->args.v[5], env, rr);
        for (int a = 0; a < 3; a++)
            if (!(sz[a] > 0)) RT(c->args.v[2], "크기 [w, h, d] 는 0 보다 큽니다");
        int NRm = (int)nr[0], NB = (int)nr[1];
        if (NRm < 1 || NRm > 64) RT(c->args.v[4], "큰 방 수는 1 ~ 64 입니다 (받은 값: %d)", NRm);
        if (NB < 0 || NB > 128) RT(c->args.v[4], "갈래 수는 0 ~ 128 입니다 (받은 값: %d)", NB);
        if (!(rr[0] > 0 && rr[1] >= rr[0])) RT(c->args.v[5], "굴 반지름 [min, max] 는 0 < min ≤ max 입니다");
        if (rr[1] < C->cs * 1.5)
            RT(c->args.v[5], "굴 반지름이 칸 (%g) 에 비해 너무 작습니다 (칸의 1.5 배 이상)", C->cs);
        unsigned st = (unsigned)seed * 2654435761u + 12345u;
#define RND() caveRnd(&st)
        double RC[64][3], RR[64][3];
        for (int i = 0; i < NRm; i++) {
            double big = rr[1] * (2.5 + 3.5 * RND()); /* 큰 방 반지름 = 굴의 2.5 ~ 6 배 */
            RR[i][0] = big * (0.8 + 0.6 * RND());
            RR[i][2] = big * (0.8 + 0.6 * RND());
            RR[i][1] = fmin(big * (0.45 + 0.35 * RND()), sz[1] * 0.45);
            for (int a = 0; a < 3; a++) {
                double m = fmin(RR[i][a], sz[a] * 0.45);
                RC[i][a] = cc[a] - sz[a] / 2 + m + (sz[a] - 2 * m) * RND();
            }
            if (!i) memcpy(RC[0], cc, 24);
        } /* 첫 큰 방 = 가운데 (입구 · 시작 자리를 놓기 쉽게) */
        if (getenv("JDH_CAVEDBG"))
            for (int i = 0; i < NRm; i++)
                fprintf(stderr, "[cave] room %d %.1f %.1f %.1f r %.1f %.1f %.1f\n", i, RC[i][0], RC[i][1], RC[i][2],
                        RR[i][0], RR[i][1], RR[i][2]);
        double *seg = NULL;
        int nseg = 0, cseg = 0; /* 굴 마디 (a xyz · b xyz · r) */
#define SEG(A_, B_, R_) \
    do { \
        if (nseg == cseg) { \
            cseg = cseg ? cseg * 2 : 256; \
            seg = jb_realloc(seg, sizeof(double) * 7 * cseg); \
        } \
        double *q_ = seg + 7 * nseg++; \
        memcpy(q_, A_, 24); \
        memcpy(q_ + 3, B_, 24); \
        q_[6] = R_; \
    } while (0)
/* 구불구불한 굴: 곧은 선에 옆으로 두 번 휜 사인 + 마디마다 조금씩 흔들림 · 반지름도 조금씩 바뀜 */
#define WORM(A_, B_) \
    do { \
        double d_[3] = {B_[0] - A_[0], B_[1] - A_[1], B_[2] - A_[2]}, L_ = sqrt(dot3g(d_, d_)); \
        double r_ = rr[0] + (rr[1] - rr[0]) * RND(); \
        int n_ = (int)fmax(2, L_ / (1.6 * r_)); \
        double s1_[3] = {-d_[2], 0, d_[0]}, l1_ = sqrt(dot3g(s1_, s1_)); \
        if (l1_ < 1e-9) { \
            s1_[0] = 1; \
            l1_ = 1; \
        } \
        for (int a_ = 0; a_ < 3; a_++) s1_[a_] /= l1_; \
        double am1_ = L_ * (0.08 + 0.12 * RND()) * (RND() < 0.5 ? -1 : 1), \
               am2_ = fmin(L_ * 0.06, sz[1] * 0.1) * (RND() < 0.5 ? -1 : 1), ph_ = RND() * 3.14159; \
        double prev_[3]; \
        memcpy(prev_, A_, 24); \
        for (int k_ = 1; k_ <= n_; k_++) { \
            double t_ = (double)k_ / n_, w_ = sin(3.14159 * t_), p_[3]; \
            for (int a_ = 0; a_ < 3; a_++) \
                p_[a_] = A_[a_] + d_[a_] * t_ + s1_[a_] * am1_ * w_ * sin(3.14159 * t_ * 1.5 + ph_) + \
                         (k_ < n_ ? (RND() - 0.5) * r_ * 0.6 : 0); \
            if (k_ < n_) p_[1] += am2_ * w_; \
            double rk_ = r_ * (0.8 + 0.4 * RND()); \
            SEG(prev_, p_, rk_); \
            memcpy(prev_, p_, 24); \
        } \
    } while (0)
        int in[64] = {0};
        in[0] = 1; /* 최소 신장 나무 (Prim) */
        for (int e = 1; e < NRm; e++) {
            int ba = -1, bb = -1;
            double bd = 1e300;
            for (int a = 0; a < NRm; a++)
                if (in[a])
                    for (int b = 0; b < NRm; b++)
                        if (!in[b]) {
                            double d[3] = {RC[a][0] - RC[b][0], RC[a][1] - RC[b][1], RC[a][2] - RC[b][2]},
                                   dd = dot3g(d, d);
                            if (dd < bd) {
                                bd = dd;
                                ba = a;
                                bb = b;
                            }
                        }
            in[bb] = 1;
            WORM(RC[ba], RC[bb]);
        }
        /* 고리 */
        for (int e = 0; e < NRm / 4; e++) {
            int a = (int)(RND() * NRm) % NRm, b = (int)(RND() * NRm) % NRm;
            if (a != b) WORM(RC[a], RC[b]);
        }
        /* 막다른 갈래 */
        for (int e = 0; e < NB; e++) {
            int a = (int)(RND() * NRm) % NRm;
            double th = RND() * 6.28318, L = rr[1] * (6 + 10 * RND()),
                   B[3] = {RC[a][0] + cos(th) * (RR[a][0] + L), RC[a][1] + (RND() - 0.5) * sz[1] * 0.3,
                           RC[a][2] + sin(th) * (RR[a][2] + L)};
            for (int q = 0; q < 3; q++) B[q] = fmax(cc[q] - sz[q] / 2 + rr[1], fmin(cc[q] + sz[q] / 2 - rr[1], B[q]));
            WORM(RC[a], B);
        }
        for (int i = 0; i < nseg; i++) {
            double *q = seg + 7 * i, pts[6];
            memcpy(pts, q, 48);
            double r = q[6], lo[3], hi[3];
            for (int a = 0; a < 3; a++) {
                lo[a] = fmin(pts[a], pts[3 + a]) - r;
                hi[a] = fmax(pts[a], pts[3 + a]) + r;
            }
            CTun t = {pts, 2, r};
            cave_apply(C, lo, hi, sdTun, &t, 0, 0.4, r, r * 0.5);
        }
        for (int i = 0; i < NRm; i++) {
            CRoom R;
            memcpy(R.c, RC[i], 24);
            memcpy(R.r, RR[i], 24);
            double lo[3], hi[3];
            cave_room_add(C, R.c, R.r);
            for (int a = 0; a < 3; a++) {
                lo[a] = R.c[a] - R.r[a];
                hi[a] = R.c[a] + R.r[a];
            }
            caveBig(c, C, lo, hi);
            cave_apply(C, lo, hi, sdRoom, &R, 0, 0.5, fmin(R.r[0], fmin(R.r[1], R.r[2])), rr[0]);
            int np = R.r[0] > 3 * rr[1] ? 1 + (int)(RND() * 3) : 0; /* 넓은 방: 돌기둥 (종유석과 석순이 이어진 것) */
            for (int k = 0; k < np; k++) {
                double th = RND() * 6.28318, f = 0.3 + 0.4 * RND(), pr = rr[0] * (0.5 + 0.6 * RND());
                CPiece P = {6,
                            {R.c[0] + cos(th) * R.r[0] * f, R.c[1], R.c[2] + sin(th) * R.r[2] * f},
                            {pr, R.r[1] * 1.2, pr},
                            1,
                            0};
                double plo[3] = {P.c[0] - pr, P.c[1] - P.h[1], P.c[2] - pr},
                       phi[3] = {P.c[0] + pr, P.c[1] + P.h[1], P.c[2] + pr};
                cave_apply(C, plo, phi, sdPiece, &P, 1, 0.3, pr, pr);
            }
        }
#undef WORM
#undef SEG
#undef RND
        free(seg);
        caveSync(C, c, 0);
        return S_OK;
    }
    if (IS("caveRoom")) { /* ("동굴", [x, y, z], [rx, ry, rz], 거칠기) — 바닥은 평평 */
        CRoom R;
        mat13(c->args.v[1], env, R.c);
        mat13(c->args.v[2], env, R.r);
        double ro = numArg(c->args.v[3], env);
        for (int a = 0; a < 3; a++)
            if (!(R.r[a] > 0)) RT(c->args.v[2], "반지름 [rx, ry, rz] 는 0 보다 큽니다");
        if (!(ro >= 0 && ro <= 1)) RT(c->args.v[3], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", ro);
        double lo[3], hi[3];
        for (int a = 0; a < 3; a++) {
            lo[a] = R.c[a] - R.r[a];
            hi[a] = R.c[a] + R.r[a];
        }
        caveBig(c, C, lo, hi);
        cave_apply(C, lo, hi, sdRoom, &R, 0, ro, fmin(R.r[0], fmin(R.r[1], R.r[2])), 0);
        cave_room_add(C, R.c, R.r);
        caveSync(C, c, 0);
        return S_OK;
    }
    if (IS("cavePiece")) { /* ("동굴", "종류", [x, y, z], [w, h, d], 돌림 y) — 미리 만든 조각 */
        static const char *K[] = {"room", "hall", "tunnel", "shaft", "ramp", "dome", "pillar", "box"};
        char *k = strArg(c->args.v[1], env);
        int kind = -1;
        for (int i = 0; i < 8; i++)
            if (!strcmp(k, K[i])) kind = i;
        if (kind < 0) {
            char m[80];
            snprintf(m, sizeof m, "%s", k);
            free(k);
            RT(c->args.v[1],
               "조각 종류는 \"room\" · \"hall\" · \"tunnel\" · \"shaft\" · \"ramp\" · \"dome\" · \"pillar\" · \"box\" 중 하나입니다 (받은 값: \"%s\")",
               m);
        }
        free(k);
        CPiece P;
        P.kind = kind;
        double sz[3];
        mat13(c->args.v[2], env, P.c);
        mat13(c->args.v[3], env, sz);
        double ry = numArg(c->args.v[4], env) * M_PI / 180;
        for (int a = 0; a < 3; a++) {
            if (!(sz[a] > 0)) RT(c->args.v[3], "크기 [w, h, d] 는 0 보다 큽니다");
            P.h[a] = sz[a] / 2;
        }
        P.cy = cos(ry);
        P.sy = sin(ry);
        double R = hypot(P.h[0], P.h[2]) + (kind == 4 ? P.h[0] : 0), H = P.h[1] + (kind == 4 ? P.h[0] : 0),
               lo[3] = {P.c[0] - R, P.c[1] - H, P.c[2] - R}, hi[3] = {P.c[0] + R, P.c[1] + H, P.c[2] + R};
        caveBig(c, C, lo, hi);
        cave_apply(C, lo, hi, sdPiece, &P, kind == 6, 0, 0, 0);
        if (kind == 0 || kind == 1 || kind == 5) cave_room_add(C, P.c, P.h);
        caveSync(C, c, 0);
        return S_OK;
    }
    if (IS("caveCarve")) { /* ("동굴", "오브젝트", "cut | fill", 부드러움 0 ~ 1) — obJector 오브젝트 모양으로 파기 / 메우기 (오브젝트는 그대로) */
        char *oid = strArg(c->args.v[1], env), *ty = strArg(c->args.v[2], env);
        const char *ID = jb_in(oid);
        free(oid);
        int fill = !strcmp(ty, "fill"), cut = !strcmp(ty, "cut");
        free(ty);
        if (!fill && !cut) RT(c->args.v[2], "종류는 \"cut\" (파기) · \"fill\" (메우기) 입니다");
        double sf = numArg(c->args.v[3], env);
        if (!(sf >= 0 && sf <= 1)) RT(c->args.v[3], "부드러움은 0 ~ 1 입니다 (받은 값: %g)", sf);
        Obj *o = obj_get(ID);
        if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->model)
            RT(c->args.v[1], "'%s' 은(는) obJector 3D 오브젝트가 아닙니다", ID);
        M3 *m = o->m3;
        JPoly *P = jp_new_mesh(m->model);
        if (!P || P->nt <= 0) {
            jp_free(P);
            RT(c->args.v[1], "'%s' 에 삼각형이 없습니다", ID);
        }
        double pos[3] = {o->pos[0], o->pos[1], m->z}, sc[3] = {o->scale[0], o->scale[1], m->sz};
        jp_update(P, pos, m->rot, sc);
        CMesh M = {(const double(*)[9])P->t, P->nt, jb_alloc(sizeof(float) * 6 * P->nt), 4 * C->cs + sf * 3 * C->cs};
        double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300};
        for (int k = 0; k < P->nt; k++) {
            for (int a = 0; a < 3; a++) {
                M.bb[k][a] = 1e30f;
                M.bb[k][a + 3] = -1e30f;
            }
            for (int e = 0; e < 3; e++)
                for (int a = 0; a < 3; a++) {
                    double v = P->t[k][3 * e + a];
                    M.bb[k][a] = (float)fmin(M.bb[k][a], v);
                    M.bb[k][a + 3] = (float)fmax(M.bb[k][a + 3], v);
                    lo[a] = fmin(lo[a], v);
                    hi[a] = fmax(hi[a], v);
                }
        }
        double v = (double)P->nt;
        for (int a = 0; a < 3; a++) v *= (hi[a] - lo[a]) / C->cs + 10;
        if (v > 4e9) {
            free(M.bb);
            jp_free(P);
            RT(c->args.v[1], "오브젝트가 너무 크거나 삼각형이 너무 많습니다 (칸 수 × 삼각형 수 %.0f · 40 억까지)", v);
        }
        caveBig(c, C, lo, hi);
        cave_apply(C, lo, hi, sdMesh, &M, fill, 0, 0, sf * 3 * C->cs);
        free(M.bb);
        jp_free(P);
        caveSync(C, c, 0);
        return S_OK;
    }
    if (IS("setCaveTexture")) { /* ("동굴", "wall | floor | ceiling", "그림" ("" = 색만), 반복 크기) */
        char *w = strArg(c->args.v[1], env), *img = strArg(c->args.v[2], env);
        int p = !strcmp(w, "wall") ? 0 : !strcmp(w, "floor") ? 1 : !strcmp(w, "ceiling") ? 2 : -1;
        free(w);
        if (p < 0) {
            free(img);
            RT(c->args.v[1], "자리는 \"wall\" (벽) · \"floor\" (바닥) · \"ceiling\" (천장) 중 하나입니다");
        }
        double tl = numArg(c->args.v[3], env);
        if (!(tl > 0)) {
            free(img);
            RT(c->args.v[3], "반복 크기는 0 보다 큽니다 (그림 한 장이 덮는 세계 단위 · 받은 값: %g)", tl);
        }
        if (*img && !proj_bytes(img, &(size_t){0})) {
            char m[300];
            snprintf(m, sizeof m, "%s", img);
            free(img);
            RT(c->args.v[2], "그림 '%s' 을(를) 찾을 수 없습니다", m);
        }
        /* 칸 크기의 배수 (삼각형이 그림 경계에 걸치지 않게) */
        C->tex[p] = jb_in(img);
        free(img);
        C->tile[p] = fmax(1, round(tl / C->cs)) * C->cs;
        caveSync(C, c, 1);
        return S_OK;
    }
    if (IS("loadCave")) { /* ("동굴", "terrain/동굴.cave") — Emulator 「지형 저장」 · tra.saveCave 가 만든 파일 · 파일에 든 조각은 파일 값으로 */
        char *path = strArg(c->args.v[1], env);
        size_t len;
        const unsigned char *b = caveMemGet(path, c->file, &len);
        if (!b) b = proj_bytes(path, &len);
        if (!b) {
            char m[300];
            snprintf(m, sizeof m, "%s", path);
            free(path);
            RT(c->args.v[1], "동굴 파일 '%s' 을(를) 찾을 수 없습니다", m);
        }
        free(path);
        if (!cave_load(C, b, len)) RT(c->args.v[1], "동굴 파일을 읽을 수 없습니다 (.cave)");
        caveSync(C, c, 1);
        return S_OK;
    }
    if (IS("saveCave")) { /* ("동굴", "파일.cave", [lo x, y, z], [hi x, y, z]) — 상자와 겹치는 조각만 파일로 (나눠 저장) · 같은 실행에서 loadCave 로 다시 읽을 수 있음 */
        char *raw = strArg(c->args.v[1], env);
        double lo[3], hi[3];
        mat13(c->args.v[2], env, lo);
        mat13(c->args.v[3], env, hi);
        for (int a = 0; a < 3; a++)
            if (lo[a] > hi[a]) {
                double t = lo[a];
                lo[a] = hi[a];
                hi[a] = t;
            }
        size_t len;
        unsigned char *b = cave_pack(C, lo, hi, &len);
        char *path = NULL;
        if (!jb_write_proj(raw, c->file, b, len, &path)) {
            free(b);
            char m[300];
            snprintf(m, sizeof m, "%s", raw);
            free(raw);
            RT(c->args.v[1], "쓸 수 없는 경로입니다 (받은 값: \"%s\")", m);
        }
        caveMemPut(path, b, len);
        free(path);
        free(raw);
        return S_OK;
    }
    if (IS("dropCave")) { /* ("동굴", [lo], [hi]) — 상자와 겹치는 조각을 비움 (손대지 않은 바위로 · 먼 구역 내려놓기 → 나중에 loadCave) */
        double lo[3], hi[3];
        mat13(c->args.v[1], env, lo);
        mat13(c->args.v[2], env, hi);
        for (int a = 0; a < 3; a++)
            if (lo[a] > hi[a]) {
                double t = lo[a];
                lo[a] = hi[a];
                hi[a] = t;
            }
        for (int m = 0; m < C->nch; m++) {
            const char *id = caveOid(C, C->ch[m]);
            if (obj_get(id)) scatDelObj(id);
        }
        cave_drop(C, lo, hi);
        caveSync(C, c, 1);
        return S_OK;
    }
    if (IS("caveSpikes")) { /* ("동굴", 씨앗, 개수, [길이 min, max]) — 종유석 (천장) · 석순 (바닥) · 서로 닿으면 돌기둥 · 같은 씨앗 = 같은 자리 */
        int seed = (int)numArg(c->args.v[1], env), cnt = (int)numArg(c->args.v[2], env);
        double Lr[2];
        mat12(c->args.v[3], env, Lr);
        if (cnt < 0 || cnt > 5000) RT(c->args.v[2], "개수는 0 ~ 5000 입니다 (받은 값: %d)", cnt);
        if (!(Lr[0] > 0 && Lr[1] >= Lr[0])) RT(c->args.v[3], "길이 [min, max] 는 0 < min ≤ max 입니다");
        if (!C->nch || !cnt) return S_OK;
        unsigned st = (unsigned)seed * 2246822519u + 3266489917u;
        double cs = C->cs;
        int made = 0, tries = 0;
        double(*put)[4] = jb_alloc(sizeof(double) * 4 * (cnt * 2 + 2));
        int nput = 0;
        while (made < cnt && tries < cnt * 60 + 200) {
            tries++;
            CaveCh *h = C->ch[(int)(caveRnd(&st) * C->nch) % C->nch];
            double p[3] = {(h->ci * 16 + caveRnd(&st) * 16) * cs, (h->cj * 16 + caveRnd(&st) * 16) * cs,
                           (h->ck * 16 + caveRnd(&st) * 16) * cs};
            /* 파낸 공기 안에서만 */
            if (cave_val(C, p[0], p[1], p[2]) <= 0 ||
                cave_den(C, cave_base(C, p[0], p[1], p[2]), cave_val(C, p[0], p[1], p[2])) > -0.5 * cs)
                continue;
            double up = -1e30, dn = -1e30, lim = Lr[1] * 4 + 8 * cs;
            int gu = 0, gd = 0;
            for (double t = cs * 0.5; t < lim; t += cs * 0.5) {
                double y = p[1] + t;
                if (cave_den(C, cave_base(C, p[0], y, p[2]), cave_val(C, p[0], y, p[2])) > 0) {
                    up = y;
                    gu = 1;
                    break;
                }
                if (cave_base(C, p[0], y, p[2]) < 0) break;
            }
            for (double t = cs * 0.5; t < lim; t += cs * 0.5) {
                double y = p[1] - t;
                if (cave_den(C, cave_base(C, p[0], y, p[2]), cave_val(C, p[0], y, p[2])) > 0) {
                    dn = y;
                    gd = 1;
                    break;
                }
            }
            if (!gu || !gd || up - dn < Lr[0] * 1.3) continue;
            double gap = up - dn, L = Lr[0] + (Lr[1] - Lr[0]) * caveRnd(&st);
            L = fmin(L, gap * 0.55);
            double rb = fmax(0.9 * cs, L * (0.13 + 0.09 * caveRnd(&st)));
            int near = 0;
            for (int q = 0; q < nput && !near; q++) {
                double dx = put[q][0] - p[0], dz = put[q][2] - p[2];
                if (dx * dx + dz * dz < pow((put[q][3] + rb) * 1.6, 2) && fabs(put[q][1] - up) < gap) near = 1;
            }
            if (near) continue;
            int both = caveRnd(&st) < 0.6;
            double L2 = both ? L * (0.45 + 0.45 * caveRnd(&st)) : 0;
            if (both && L + L2 > gap - cs) {
                L = gap * 0.6;
                L2 = gap * 0.6;
            } /* 닿음 = 돌기둥 */
            CCone K = {{p[0], up, p[2]}, L, rb, -1};
            double lo[3] = {p[0] - rb, up - L, p[2] - rb}, hi[3] = {p[0] + rb, up + rb * 2, p[2] + rb};
            cave_apply(C, lo, hi, sdCone, &K, 1, 0.25, rb, 0);
            if (both) {
                CCone G = {{p[0], dn, p[2]}, L2, rb * 1.25, 1};
                double l2[3] = {p[0] - rb * 1.25, dn - rb * 2, p[2] - rb * 1.25},
                       h2[3] = {p[0] + rb * 1.25, dn + L2, p[2] + rb * 1.25};
                cave_apply(C, l2, h2, sdCone, &G, 1, 0.25, rb, 0);
            }
            put[nput][0] = p[0];
            put[nput][1] = up;
            put[nput][2] = p[2];
            put[nput][3] = rb;
            nput++;
            made++;
        }
        free(put);
        if (getenv("JDH_CAVEDBG")) fprintf(stderr, "[cave] spikes %d / %d tries\n", made, tries);
        caveSync(C, c, 0);
        return S_OK;
    }
    RT(c, "Terra 에 '%s' 명령어가 없습니다", c->name);
    return S_OK;
}

Value ter_query(Node *e,
                Env *env) { /* tra.heightAt("id", [x, z]) = 세계 y · slopeAt = 경사 (도) — 지형 밖은 가장자리에 맞춤 */
    /* tra.cave.id.rooms · roomSizes · roomCount — 큰 방 (caveRoom · cavePiece room/hall/dome · caveSystem) */
    if (!strncmp(e->name, "cave.", 5)) {
        char *id = strArg(e->args.v[0], env);
        Cave *C = cave_of(jb_in(id));
        free(id);
        if (!strcmp(e->name, "cave.roomCount")) return v_num(C ? C->nrooms : 0);
        int off = !strcmp(e->name, "cave.roomSizes") ? 3 : 0;
        Value L = v_list(0);
        for (int i = 0; C && i < C->nrooms; i++) {
            Value m = v_mat(1, 3);
            for (int a = 0; a < 3; a++) m.u.m->d[a] = C->rooms[i][off + a];
            list_push(L.u.l, m);
        }
        return L;
    }
    if (!strcmp(e->name, "isIKReached")) return ik_query(e, env);
    if (!strcmp(e->name, "isColSoaked")) {
        extern Value soak_query(Node * e, Env * env, int flu);
        return soak_query(e, env, 0);
    }
    if (!strcmp(e->name, "waveAt")) {
        extern Value sea_query(Node * e, Env * env);
        return sea_query(e, env);
    }
    if (!strcmp(e->name, "caveAt")) { /* tra.caveAt("동굴", [x, y, z]) → 1 = 파낸 공기 안 */
        char *id = strArg(e->args.v[0], env);
        Cave *C = cave_of(jb_in(id));
        free(id);
        double p[3];
        mat13(e->args.v[1], env, p);
        if (!C || !C->nch) return v_num(0);
        double cv = cave_val(C, p[0], p[1], p[2]), D = cave_den(C, cave_base(C, p[0], p[1], p[2]), cv);
        return v_num(cv > 0 && D < 0 ? 1 : 0);
    }
    char *id = strArg(e->args.v[0], env);
    Terra *T = terOf(jb_in(id));
    if (!T && wlIs(jb_in(id))) {
        Value v = wlQuery(e, env, jb_in(id));
        free(id);
        return v;
    }
    free(id);
    if (!strcmp(e->name, "scatterCount")) {
        char *k = strArg(e->args.v[1], env);
        TerScat *S = T ? scatOf(T->id, jb_in(k)) : NULL;
        free(k);
        return v_num(S ? S->n : 0);
    }
    double xz[2];
    mat12(e->args.v[1], env, xz);
    if (!T) return v_num(0);
    double x = fmax(T->lo[0], fmin(T->lo[0] + T->ext[0], xz[0])), z = fmax(T->lo[2], fmin(T->lo[2] + T->ext[2], xz[1])),
           y = 0, nn[3] = {0, 1, 0};
    ter_at(T, x, z, &y, nn);
    if (!strcmp(e->name, "slopeAt")) return v_num(acos(fmin(1, fmax(-1, nn[1]))) * 180 / M_PI);
    return v_num(y);
}
