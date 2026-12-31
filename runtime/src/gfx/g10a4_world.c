/* g10a4_world.c — Terra 넓은 세계 나눠 읽기
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- Terra 월드 (오픈월드 · 타일 스트리밍)
 *   tra.setWorld("id", [x0, z0], 타일 크기, 높이, "terrain/w_{x}_{z}.png", 반경) — 타일마다 높이 그림 (없는 타일은
 *     잡음 월드면 잡음 · 아니면 평평)
 *   tra.setWorldNoise("id", 타일 크기, 높이, 씨앗, 거칠기, 반경) — 파일 없이 끝없는 잡음 땅 (세계 좌표 그대로라
 *     경계가 이어짐)
 *   타일 (ix, iz) = 지형 "<id>_<ix>_<iz>" · x0 + ix × 크기 ~ x0 + (ix + 1) × 크기 · 카메라 (x, z) 에서 반경 안에 걸친
 *     타일만 만들고 반경 + 크기 / 2 너머는 내림
 *   월드 id 로 부른 Terra 명령은 기록해 두었다가 새 타일마다 그대로 다시 (겹 · 규칙 · 풀 · 흩뿌리기 · 붓) — 자리가
 *     있는 붓은 그 자리에 걸친 타일만 · polyBrush 는 지금 있는 타일만 */
typedef struct {
    Node *n;
    Env *e;
    const char *nm;
    int seedK;
    double seed;
    int bb;
    double b[4];
} TwCmd;

typedef struct {
    int ix, iz;
    const char *tid;
} TwTile;

typedef struct TWorld {
    const char *id;
    Node *mk;
    int file, noise, seed, res;
    double x0, z0, ts, hgt, rough, rad;
    char pat[256];
    TwCmd *cmd;
    int ncmd, capcmd;
    TwTile *t;
    int nt, capt;
} TWorld;

static TWorld **TWS;
static int nTWS;
static double TW_LAST, STRM_LAST;
static double wlFq(const void *w);

static TWorld *wlOf(const char *id) {
    for (int i = 0; i < nTWS; i++)
        if (TWS[i]->id == id) return TWS[i];
    return NULL;
}

static const char *wlArg(int k) {
    static const char *A[16];
    if (!A[k]) {
        char b[16];
        snprintf(b, sizeof b, "__tw%d", k);
        A[k] = jb_in(b);
    }
    return A[k];
}

static void wlRect(const TWorld *W, int ix, int iz, double *r) {
    r[0] = W->x0 + ix * W->ts;
    r[1] = W->z0 + iz * W->ts;
    r[2] = r[0] + W->ts;
    r[3] = r[1] + W->ts;
}

static double wlDist(const TWorld *W, int ix, int iz, double x, double z) {
    double r[4];
    wlRect(W, ix, iz, r);
    double dx = fmax(0, fmax(r[0] - x, x - r[2])), dz = fmax(0, fmax(r[1] - z, z - r[3]));
    return sqrt(dx * dx + dz * dz);
}

static int wlFind(const TWorld *W, int ix, int iz) {
    for (int k = 0; k < W->nt; k++)
        if (W->t[k].ix == ix && W->t[k].iz == iz) return k;
    return -1;
}

/* 그 자리 높이 — 불러온 타일 → 잡음 → 없음 (ok = 0) */
static double wlH(const TWorld *W, double x, double z, int *ok) {
    int ix = (int)floor((x - W->x0) / W->ts), iz = (int)floor((z - W->z0) / W->ts);
    double y;
    for (int di = -1; di <= 1; di++)
        for (int dj = -1; dj <= 1; dj++) {
            int k = wlFind(W, ix + di, iz + dj);
            if (k < 0) continue;
            Terra *T = terOf(W->t[k].tid);
            if (T && ter_at(T, x, z, &y, NULL)) {
                *ok = 1;
                return y;
            }
        }
    if (W->noise) {
        *ok = 1;
        return W->hgt * ter_wnoise(W->seed, W->rough, wlFq(W), x, z);
    }
    *ok = 0;
    return 0;
}

/* 가장자리 꼭짓점의 법선을 이웃 타일 (없으면 잡음) 까지 보고 다시 — 타일 경계에 빛 줄이 생기지 않게 */
static void wlEdge(const TWorld *W, Terra *T) {
    int bump = 0;
    for (int j = 0; j < T->nz; j++)
        for (int i = 0; i < T->nx; i++) {
            if (i && j && i < T->nx - 1 && j < T->nz - 1) continue;
            double x = T->lo[0] + i * T->dx, z = T->lo[2] + j * T->dz;
            int a, b, c2, d;
            double hl = wlH(W, x - T->dx, z, &a), hr = wlH(W, x + T->dx, z, &b), hd = wlH(W, x, z - T->dz, &c2),
                   hu = wlH(W, x, z + T->dz, &d);
            if (!(a && b && c2 && d)) continue;
            double gx = (hr - hl) / (2 * T->dx), gz = (hu - hd) / (2 * T->dz), L = sqrt(gx * gx + 1 + gz * gz);
            float *n = T->n[(size_t)j * T->nx + i];
            n[0] = (float)(-gx / L);
            n[1] = (float)(1 / L);
            n[2] = (float)(-gz / L);
            bump = 1;
        }
    if (bump)
        for (int r = 0; r < T->cnz; r++)
            for (int c = 0; c < T->cnx; c++)
                if (!r || !c || r == T->cnz - 1 || c == T->cnx - 1) T->ch[r * T->cnx + c].ver++;
}

static int terCall(Node *c, Env *env, const char *n);

static void wlRun(TWorld *W, TwCmd *K, const TwTile *t) {
    if (!terOf(t->tid)) return;
    if (K->bb) {
        double r[4];
        wlRect(W, t->ix, t->iz, r);
        if (K->b[2] < r[0] || K->b[0] > r[2] || K->b[3] < r[1] || K->b[1] > r[3]) return;
    }
    env_def(K->e, wlArg(0), TY_STRING, NULL, v_str(t->tid));
    /* 흩뿌리기: 타일마다 다른 씨앗 (같은 타일 = 늘 같은 자리) */
    if (K->seedK)
        env_def(K->e, wlArg(K->seedK), TY_INT, NULL,
                v_num(K->seed + (double)(((unsigned)(t->ix * 73856093) ^ (unsigned)(t->iz * 19349663)) % 100000u)));
    terCall(K->n, K->e, K->nm);
}

/* 명령을 값째 붙잡음 (변수가 나중에 바뀌어도 그때 값) · 첫 값 (지형 id) 은 타일마다 바꿔 넣음 */
static TwCmd wlSnap(Node *c, Env *env, const char *n) {
    TwCmd K;
    memset(&K, 0, sizeof K);
    K.nm = jb_in(n);
    K.e = env_new(NULL);
    Node *m = jb_calloc(sizeof(Node));
    *m = *c;
    m->args.v = jb_calloc(sizeof(Node *) * (c->args.n ? c->args.n : 1));
    m->args.cap = m->args.n = c->args.n;
    m->cId = 0;
    m->cIdx = 0;
    m->cSlot = NULL;
    m->cfn = NULL;
    for (int k = 0; k < c->args.n && k < 16; k++) {
        Node *o = c->args.v[k], *a = node_new(N_ID, o->line, o->file);
        a->name = wlArg(k);
        a->ty = o->ty;
        a->hasDims = o->hasDims;
        a->dims[0] = o->dims[0];
        a->dims[1] = o->dims[1];
        m->args.v[k] = a;
        if (k) {
            Value v = ev(o, env);
            env_def(K.e, a->name, o->ty, o->hasDims ? o->dims : NULL, v_copy(v));
            v_free(&v);
        }
    }
    K.n = m;
    if (!strcmp(n, "addScatter") && c->args.n >= 5) {
        K.seedK = 4;
        K.seed = numArg(c->args.v[4], env);
    }
    int xa = -1, ra = -1;
    double r0 = 0;
    if (!strcmp(n, "raise") || !strcmp(n, "flatten") || !strcmp(n, "smooth") || !strcmp(n, "tintGrass") ||
        !strcmp(n, "scaleGrass") || !strcmp(n, "clearArea")) {
        xa = 1;
        ra = 2;
    } else if (!strcmp(n, "paint")) {
        xa = 2;
        ra = 3;
    } else if (!strcmp(n, "setHeight")) xa = 1;
    else if (!strcmp(n, "plant")) xa = 2;
    if (xa >= 0) {
        double xz[2];
        mat12(c->args.v[xa], env, xz);
        if (ra >= 0) r0 = fabs(numArg(c->args.v[ra], env));
        r0 += 1;
        K.bb = 1;
        K.b[0] = xz[0] - r0;
        K.b[1] = xz[1] - r0;
        K.b[2] = xz[0] + r0;
        K.b[3] = xz[1] + r0;
    }
    return K;
}

static void wlMake(TWorld *W, int ix, int iz) {
    double t0 = perf_now();
    ter_bake_pause();
    char *s = jb_fmt("%s_%d_%d", W->id, ix, iz);
    const char *tid = jb_in(s);
    free(s);
    double p[3] = {W->x0 + (ix + 0.5) * W->ts, W->hgt / 2, W->z0 + (iz + 0.5) * W->ts}, sz[3] = {W->ts, W->hgt, W->ts},
           one[3] = {1, 1, 1};
    const unsigned char *b = NULL;
    size_t len = 0;
    int nx = W->res, nz = W->res;
    if (W->file) {
        char path[600];
        int q = 0;
        for (const char *c = W->pat; *c && q < (int)sizeof path - 16; c++) {
            if (c[0] == '%' && (c[1] == 'x' || c[1] == 'z')) {
                q += snprintf(path + q, sizeof path - q, "%d", c[1] == 'x' ? ix : iz);
                c++;
            } else if (c[0] == '{' && (c[1] == 'x' || c[1] == 'z') && c[2] == '}') {
                q += snprintf(path + q, sizeof path - q, "%d", c[1] == 'x' ? ix : iz);
                c += 2;
            } else path[q++] = *c;
        }
        path[q] = 0;
        b = proj_bytes(path, &len);
        int w, h;
        if (b && ter_png_size(b, len, &w, &h)) {
            nx = w;
            nz = h;
        } else b = NULL;
    }
    if (!b && !W->noise) nx = nz = 17; /* 그림도 잡음도 없음 = 평평 */
    Model3 *md = jb_calloc(sizeof(Model3));
    md->name = "terra";
    md->rad = 1e-9;
    Obj *o = modelPut(tid, md, p, one, "#ffffff", W->mk);
    o->m3->banch = 1;
    Terra *T = ter_new(tid, p, sz, nx, nz);
    T->o = o;
    o->ter = T;
    if (b) ter_png(T, b, len);
    else if (W->noise) {
        for (int j = 0; j < T->nz; j++)
            for (int i = 0; i < T->nx; i++)
                T->h[(size_t)j * T->nx + i] = (float)(W->hgt * ter_wnoise(W->seed, W->rough, wlFq(W),
                                                                          T->lo[0] + i * T->dx, T->lo[2] + j * T->dz));
        ter_dirty(T, 0, 0, T->nx - 1, T->nz - 1);
    }
    if (W->nt == W->capt) {
        W->capt = W->capt ? W->capt * 2 : 16;
        W->t = jb_realloc(W->t, sizeof(TwTile) * W->capt);
    }
    W->t[W->nt].ix = ix;
    W->t[W->nt].iz = iz;
    W->t[W->nt].tid = tid;
    W->nt++;
    TwTile t = W->t[W->nt - 1];
    for (int k = 0; k < W->ncmd; k++) wlRun(W, &W->cmd[k], &t);
    wlEdge(W, T);
    for (int d = 0; d < 4; d++) {
        int k = wlFind(W, ix + (d == 0) - (d == 1), iz + (d == 2) - (d == 3));
        if (k >= 0) {
            Terra *N = terOf(W->t[k].tid);
            if (N) wlEdge(W, N);
        }
    }
    if (getenv("JDH_WORLDDBG"))
        fprintf(stderr, "[world] + %s (%d x %d)%s %.1f ms\n", tid, nx, nz,
                b          ? " file"
                : W->noise ? " noise"
                           : " flat",
                perf_now() - t0);
    redraw();
}

static void wlDrop(TWorld *W, int k) {
    ter_bake_pause();
    const char *tid = W->t[k].tid;
    /* 흩뿌린 것 지움 (종류 기록 · 함께 쓰는 면은 남겨 다시 불러올 때 씀) */
    for (int s = 0; s < nTSC; s++)
        if (TSC[s]->ter == tid) scatClear(TSC[s]);
    for (int i = 0; i < nTCL;)
        if (TCL[i].ter == tid) TCL[i] = TCL[--nTCL];
        else i++;
    Obj *o = obj_get(tid);
    if (o && !o->dead && o->ter) obj_delete(tid);
    if (getenv("JDH_WORLDDBG")) fprintf(stderr, "[world] - %s\n", tid);
    W->t[k] = W->t[--W->nt];
    redraw();
}

static void wlStream(TWorld *W, int all) {
    double cx = CAM3.eye[0], cz = CAM3.eye[2];
    for (int k = 0; k < W->nt;) {
        if (wlDist(W, W->t[k].ix, W->t[k].iz, cx, cz) > W->rad + W->ts * 0.5) wlDrop(W, k);
        else k++;
    }
    int i0 = (int)floor((cx - W->rad - W->x0) / W->ts), i1 = (int)floor((cx + W->rad - W->x0) / W->ts),
        j0 = (int)floor((cz - W->rad - W->z0) / W->ts), j1 = (int)floor((cz + W->rad - W->z0) / W->ts);
    for (;;) {
        int bi = 0, bj = 0;
        double bd = 1e300;
        for (int j = j0; j <= j1; j++)
            for (int i = i0; i <= i1; i++) {
                double d = wlDist(W, i, j, cx, cz);
                if (d <= W->rad && d < bd && wlFind(W, i, j) < 0) {
                    bd = d;
                    bi = i;
                    bj = j;
                }
            }
        if (bd > 1e299) break;
        wlMake(W, bi, bj);
        if (!all) break; /* 한 번에 하나 (가까운 것부터 · 프레임이 끊기지 않게) */
    }
}

static void wlDropAll(TWorld *W) {
    while (W->nt) wlDrop(W, W->nt - 1);
}

static int wlDef(Node *c, Env *env, const char *n) {
    const char *in = jb_in(idArg(c, 0, env));
    TWorld *W = wlOf(in);
    if (terOf(in)) RT(c->args.v[0], "'%s' 은(는) 이미 지형 id 입니다 (월드는 다른 id 로)", in);
    double ts, h, r;
    if (IS("setWorld")) {
        double o[2];
        mat12(c->args.v[1], env, o);
        ts = numArg(c->args.v[2], env);
        h = numArg(c->args.v[3], env);
        r = numArg(c->args.v[5], env);
        char *pat = strArg(c->args.v[4], env);
        if (!(strstr(pat, "%x") || strstr(pat, "{x}")) || !(strstr(pat, "%z") || strstr(pat, "{z}"))) {
            char m[300];
            snprintf(m, sizeof m, "%s", pat);
            free(pat);
            RT(c->args.v[4],
               "타일 그림 경로에는 {x} 와 {z} 가 들어갑니다 (타일 번호 · 예: \"terrain/w_{x}_{z}.png\" · 받은 값: %s)",
               m);
        }
        if (!(ts >= 4 && ts <= 100000)) {
            free(pat);
            RT(c->args.v[2], "타일 크기는 4 ~ 100000 입니다 (받은 값: %g)", ts);
        }
        if (!W) {
            W = jb_calloc(sizeof(TWorld));
            W->id = in;
            W->rough = 0.5;
            TWS = jb_realloc(TWS, sizeof(TWorld *) * (nTWS + 1));
            TWS[nTWS++] = W;
        }
        wlDropAll(W);
        W->x0 = o[0];
        W->z0 = o[1];
        W->file = 1;
        snprintf(W->pat, sizeof W->pat, "%s", pat);
        free(pat);
    } else {
        ts = numArg(c->args.v[1], env);
        h = numArg(c->args.v[2], env);
        double sd = numArg(c->args.v[3], env), rg = numArg(c->args.v[4], env);
        r = numArg(c->args.v[5], env);
        if (!(ts >= 4 && ts <= 100000)) RT(c->args.v[1], "타일 크기는 4 ~ 100000 입니다 (받은 값: %g)", ts);
        if (!(rg >= 0 && rg <= 1)) RT(c->args.v[4], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", rg);
        if (!W) {
            W = jb_calloc(sizeof(TWorld));
            W->id = in;
            TWS = jb_realloc(TWS, sizeof(TWorld *) * (nTWS + 1));
            TWS[nTWS++] = W;
        }
        wlDropAll(W);
        W->noise = 1;
        W->seed = (int)sd;
        W->rough = rg;
    }
    if (!(h >= 0 && isfinite(h))) RT(c->args.v[IS("setWorld") ? 3 : 2], "높이는 0 이상입니다 (받은 값: %g)", h);
    if (!(r > 0 && r <= 1e6))
        RT(c->args.v[5], "반경은 0 보다 크고 1000000 이하입니다 (카메라에서 이 거리 안의 타일만 불러옴 · 받은 값: %g)",
           r);
    W->ts = ts;
    W->hgt = h;
    W->rad = r;
    W->mk = c;
    /* 잡음 타일: 칸 약 2 단위 · 한 변 257 꼭짓점까지 */
    int cells = (int)lround(ts / 2);
    int mx = TER_LIM - 1 < 256 ? TER_LIM - 1 : 256;
    if (cells > mx) cells = mx;
    if (cells < 16) cells = 16;
    W->res = cells + 1;
    /* 지금 카메라 둘레를 바로 만듦 — 이어 부르는 규칙 명령이 타일에 바로 걸림 (틀린 값은 그 줄에서 오류) */
    wlStream(W, 1);
    return S_OK;
}

static int wlCall(Node *c, Env *env, const char *n, const char *in) {
    TWorld *W = wlOf(in);
    if (!W) return 0;
    TwCmd K = wlSnap(c, env, n);
    for (int k = 0; k < W->nt; k++) {
        TwTile t = W->t[k];
        wlRun(W, &K, &t);
    }
    if (IS("polyBrush")) return 1; /* 오브젝트 모양이라 지금 있는 타일만 */
    if (W->ncmd == W->capcmd) {
        W->capcmd = W->capcmd ? W->capcmd * 2 : 16;
        W->cmd = jb_realloc(W->cmd, sizeof(TwCmd) * W->capcmd);
    }
    W->cmd[W->ncmd++] = K;
    return 1;
}

static Value wlQuery(Node *e, Env *env, const char *in) { /* tra.heightAt · slopeAt · scatterCount 를 월드 id 로 */
    TWorld *W = wlOf(in);
    if (!W) return v_num(0);
    if (!strcmp(e->name, "scatterCount")) {
        char *k = strArg(e->args.v[1], env);
        const char *kin = jb_in(k);
        free(k);
        int s = 0;
        for (int i = 0; i < W->nt; i++) {
            TerScat *S = scatOf(W->t[i].tid, kin);
            if (S) s += S->n;
        }
        return v_num(s);
    }
    double xz[2];
    mat12(e->args.v[1], env, xz);
    int ok;
    double y = wlH(W, xz[0], xz[1], &ok);
    if (!strcmp(e->name, "slopeAt")) {
        int a, b, c2, d;
        double g = W->ts / 256, hl = wlH(W, xz[0] - g, xz[1], &a), hr = wlH(W, xz[0] + g, xz[1], &b),
               hd = wlH(W, xz[0], xz[1] - g, &c2), hu = wlH(W, xz[0], xz[1] + g, &d);
        if (!(a && b && c2 && d)) return v_num(0);
        double gx = (hr - hl) / (2 * g), gz = (hu - hd) / (2 * g);
        return v_num(atan(sqrt(gx * gx + gz * gz)) * 180 / M_PI);
    }
    return v_num(y);
}

/* 틱마다 (주 스레드 · GIL 안): 월드 타일 불러오기 · 내리기 (50 ms 마다 · 한 번에 하나) · oje.setStream 오브젝트
 * 잠들기 (200 ms 마다) */
static void wlTick(void) {
    double now = perf_now();
    if (nTWS && now - TW_LAST >= 50) {
        TW_LAST = now;
        for (int i = 0; i < nTWS; i++) wlStream(TWS[i], 0);
    }
    if (now - STRM_LAST >= 200) {
        STRM_LAST = now;
        double R = 0;
        for (int i = 0; i < nTWS; i++) R = fmax(R, TWS[i]->rad);
        if (R <= 0) R = 500;
        for (int i = 0; i < NORD; i++) {
            Obj *o = ORD[i];
            if (!o || o->dead || !(o->strm || o->slp)) continue;
            double px = o->pos[0], pz = o->m3 ? o->m3->z : 0, dx = px - CAM3.eye[0], dz = pz - CAM3.eye[2];
            int want = o->strm && dx * dx + dz * dz > R * R;
            if (want == o->slp) continue;
            o->slp = want;
            if (want) {
                if (!o->off) {
                    o->off = 1;
                    o->slpOff = 1;
                    offOn = 1;
                }
            } else if (o->slpOff) {
                o->off = 0;
                o->slpOff = 0;
                physStart();
            }
            redraw();
        }
    }
}

static int wlIs(const char *id) { return wlOf(id) != NULL; }

/* 잡음 바탕 주기 = 타일 1.5 배 · 높이 6 배 중 큰 쪽 (가파름이 높이와 상관없이 비슷) */
static double wlFq(const void *w) {
    const TWorld *W = w;
    return 1.0 / fmax(W->ts * 1.5, W->hgt * 6);
}
