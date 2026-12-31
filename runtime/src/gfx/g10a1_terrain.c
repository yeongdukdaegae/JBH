/* gfx/g10a1_terrain.c — Terra 지형 명령
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---------- Terra (Use Terra call tra; · 지형 · 데이터와 계산은 terra.c · 그림은 render.c) ---------- */
static Terra *terOf(const char *in) {
    Obj *o = obj_get(in);
    if (!o || o->dead) return NULL;
    for (int i = 0; i < nTERS; i++)
        if (TERS[i]->id == in && TERS[i]->o == o) return TERS[i];
    return NULL;
}

static void terLayerN(Node *c, Env *env, Terra *T, int *k) {
    double n = numArg(c->args.v[1], env);
    if (!(n >= 1 && n <= 8)) RT(c->args.v[1], "겹 번호는 1 ~ 8 입니다 (받은 값: %g)", n);
    *k = (int)n - 1;
    (void)T;
}

static int scatCall(Node *c, Env *env, const char *n, Terra *T);
static int caveCall(Node *c, Env *env, const char *n);
static int wlDef(Node *c, Env *env, const char *n);
static int wlCall(Node *c, Env *env, const char *n, const char *in);
static Value wlQuery(Node *e, Env *env, const char *in);
static void wlTick(void);
static int wlIs(const char *id);
static int terHoleAt(const Terra *T, double x, double z);
static int polCall(Node *c, Env *env, const char *n);
void gfx_cave_terchanged(Terra *T, Node *c);
SkyBody SKY_SUN, SKY_MOON;
SkyCloud SKY_CLOUD;
static int scatMipCmd(Node *c, Env *env);
static int seaCall(Node *c, Env *env, const char *n);

static int terCall(Node *c, Env *env, const char *n) {
    needObj(c);
    if (IS("setQuality") || IS("setWaterPattern") || IS("setSea") || IS("setLake") || IS("setWave") ||
        IS("setSplash") || IS("AutoMipMap") || IS("setLakeAuto") || IS("refillLake") || IS("setLakeLevel"))
        return seaCall(c, env, n);
    if (IS("setPoliageMipmap")) return scatMipCmd(c, env);
    if (IS("setPoliage") || IS("setPoliagePoint")) return polCall(c, env, n);
    /* 하늘 · 시간대: 각도 (0 = 동쪽 지평선 · 90 = 가장 높이 · 180 = 서쪽 · 그 너머 = 지평선 아래) · 원반 반지름
     * (각도) · 빛 세기 · 그림 (없어도 됨) · 비우면 없앰 */
    if (IS("setSun") || IS("setMoon")) {
        SkyBody *b = IS("setSun") ? &SKY_SUN : &SKY_MOON;
        if (c->args.n == 0) {
            b->on = 0;
            redraw();
            return S_OK;
        }
        double a = numArg(c->args.v[0], env), r = numArg(c->args.v[1], env), s = numArg(c->args.v[2], env);
        if (!isfinite(a)) RT(c->args.v[0], "각도가 숫자가 아닙니다");
        if (!(r >= 0 && r <= 45)) RT(c->args.v[1], "원반 반지름은 0 ~ 45 도입니다 (받은 값: %g)", r);
        if (!(s >= 0 && s <= 10)) RT(c->args.v[2], "빛 세기는 0 ~ 10 입니다 (받은 값: %g)", s);
        b->ang = fmod(a, 360);
        if (b->ang < 0) b->ang += 360;
        b->rad = r;
        b->str = s;
        b->tex[0] = 0;
        if (c->args.n >= 4) {
            char *p = strArg(c->args.v[3], env);
            snprintf(b->tex, sizeof b->tex, "%s", p);
            free(p);
        }
        b->on = 1;
        redraw();
        return S_OK;
    }
    /* tra.setUltCloud(bit) — 구름을 부피 있는 3D 안개 구름으로 · setCloud 를 안 했으면 기본 구름 (높이 260) */
    if (IS("setUltCloud")) {
        int on = numArg(c->args.v[0], env) != 0;
        SKY_CLOUD.ult = on;
        if (on && !SKY_CLOUD.on) {
            snprintf(SKY_CLOUD.tex, sizeof SKY_CLOUD.tex, "terra/cloud.png");
            SKY_CLOUD.h = 260;
            SKY_CLOUD.dir[0] = 0.94;
            SKY_CLOUD.dir[1] = 0.34;
            SKY_CLOUD.rate = 4;
            SKY_CLOUD.on = 1;
        }
        redraw();
        return S_OK;
    }
    if (IS("setCloud")) { /* tra.setCloud("그림", 높이, 방향, 빠르기) — 하늘 구름층 (높이 y 의 평면 · 아래에서 봄) · 방향 = 각도 (0 = +x · 90 = +z) 또는 [x, z] · 빠르기 = 단위/초 · 그림 "" 또는 값 없음 = 없앰 */
        if (c->args.n == 0) {
            SKY_CLOUD.on = 0;
            redraw();
            return S_OK;
        }
        char *p = strArg(c->args.v[0], env);
        if (!p[0]) {
            free(p);
            SKY_CLOUD.on = 0;
            redraw();
            return S_OK;
        }
        /* 3D 구름 모양 (setUltCloud) */
        {
            const char *x = strrchr(p, '.');
            static const char *X[] = {".glb", ".gltf", ".obj", ".stl", ".ply"};
            for (int i = 0; x && i < 5; i++)
                if (!strcasecmp(x, X[i]) && !proj_file(p)) {
                    char b[256];
                    snprintf(b, sizeof b, "%s", p);
                    free(p);
                    RT(c->args.v[0], "구름 모델 '%s' 이(가) 프로젝트에 없습니다", b);
                }
        }
        double h = numArg(c->args.v[1], env), rt = numArg(c->args.v[3], env), d[2] = {1, 0};
        if (!(isfinite(h))) {
            free(p);
            RT(c->args.v[1], "구름 높이가 숫자가 아닙니다");
        }
        if (!(isfinite(rt) && fabs(rt) <= 1e5)) {
            free(p);
            RT(c->args.v[3], "빠르기는 -100000 ~ 100000 입니다 (단위/초 · 받은 값: %g)", rt);
        }
        Value v = ev(c->args.v[2], env);
        if (v.k == V_MAT && v.u.m->r == 1 && (v.u.m->c == 2 || v.u.m->c == 3)) {
            d[0] = v.u.m->d[0];
            d[1] = v.u.m->d[v.u.m->c - 1];
            double l = hypot(d[0], d[1]);
            if (l < 1e-9) {
                v_free(&v);
                free(p);
                RT(c->args.v[2], "방향 [x, z] 가 0 입니다");
            }
            d[0] /= l;
            d[1] /= l;
        } else if (v.k == V_NUM) {
            double a = v.u.n * D2R;
            d[0] = cos(a);
            d[1] = sin(a);
        } else {
            char *k = kind_txt(v);
            v_free(&v);
            free(p);
            RT(c->args.v[2], "방향에는 각도 (숫자 · 0 = +x · 90 = +z) 나 [x, z] 를 넣습니다 (받은 값: %s)", k);
        }
        v_free(&v);
        snprintf(SKY_CLOUD.tex, sizeof SKY_CLOUD.tex, "%s", p);
        free(p);
        SKY_CLOUD.h = h;
        SKY_CLOUD.dir[0] = d[0];
        SKY_CLOUD.dir[1] = d[1];
        SKY_CLOUD.rate = rt;
        SKY_CLOUD.on = 1;
        redraw();
        return S_OK;
    }
    static int hw = -1;
    if (hw < 0) hw = getenv("JDH_HPAUSE") != NULL;
    /* 지형을 바꾸는 명령: 뒤 스레드 굽기가 끝나길 기다리고 멈춤 (다음 그리기에서 풀림) */
    if (!(IS("waveAt") || IS("heightAt") || IS("slopeAt") || IS("scatterCount") || IS("caveAt") ||
          (!hw && (IS("setHeight") || IS("raise") || IS("flatten") || IS("smooth")))))
        /* 높이만 바꾸는 명령은 뒤 굽기를 멈추지 않음 (배열 크기 그대로 · 바뀐 조각은 ver 로 다시 구움) · JDH_HPAUSE=1
         * = 예전 */
        ter_bake_pause();
    /* tra.setSquareMode(bit) — 겹 그림 경계를 칸 단위 네모로 (전역 · 이미 만든 지형도 다시 구움) */
    if (IS("setSquareMode")) {
        extern int TER_SQUARE;
        int v = numArg(c->args.v[0], env) != 0;
        if (v != TER_SQUARE) {
            TER_SQUARE = v;
            for (int i = 0; i < nTERS; i++) ter_retex(TERS[i]);
            redraw();
        }
        return S_OK;
    }
    if (IS("setTerrainWater")) { /* 지형 물 (fl.setMode "visual" 액체) 이 몸에 주는 힘: 부력 몫 · 끌림 몫 (0 ~ 1 · 1 = height 방식과 같음) */
        extern double TW_B, TW_R;
        double b = numArg(c->args.v[0], env), r = numArg(c->args.v[1], env);
        if (!(b >= 0 && b <= 1)) RT(c->args.v[0], "부력 몫은 0 ~ 1 입니다 (받은 값: %g)", b);
        if (!(r >= 0 && r <= 1)) RT(c->args.v[1], "끌림 몫은 0 ~ 1 입니다 (받은 값: %g)", r);
        TW_B = b;
        TW_R = r;
        return S_OK;
    }
    if (IS("setTerrainLimit")) { /* 한 변의 꼭짓점 (= 높이 그림 픽셀) 수 한도 · 기본 1025 · 이미 만든 지형은 그대로 */
        double v = numArg(c->args.v[0], env);
        if (!(v >= 17 && v <= TER_LIMMAX))
            RT(c->args.v[0], "지형 한도는 17 ~ %d 입니다 (한 변의 꼭짓점 수 · 기본 %d · 받은 값: %g)", TER_LIMMAX,
               TER_MAXV, v);
        TER_LIM = (int)v;
        return S_OK;
    }
    if (IS("setWorld") || IS("setWorldNoise")) return wlDef(c, env, n); /* 오픈월드 (타일 스트리밍) */
    if (IS("setTerrain") || IS("setTerrainNoise") || IS("setTerrainFlat")) {
        double p[3], sz[3];
        mat13(c->args.v[0], env, p);
        mat13(c->args.v[1], env, sz);
        double cell = 0;
        if (IS("setTerrain") && c->args.n >= 5) {
            cell = numArg(c->args.v[4], env);
            if (!(cell > 0))
                RT(c->args.v[4], "칸 크기는 0 보다 커야 합니다 (그림 픽셀 하나가 덮는 세계 단위 · 받은 값: %g)", cell);
        }
        if (!((cell > 0 || (sz[0] > 0 && sz[2] > 0)) && sz[1] >= 0))
            RT(c->args.v[1], "크기 [가로, 높이, 깊이] 는 가로 · 깊이가 0 보다 크고 높이가 0 이상입니다");
        const char *in = jb_in(idArg(c, 2, env));
        int nx = 2, nz = 2;
        const unsigned char *b = NULL;
        size_t len = 0;
        if (IS("setTerrain")) {
            char *path = strArg(c->args.v[3], env);
            b = proj_bytes(path, &len);
            if (!b) {
                char m[300];
                snprintf(m, sizeof m, "%s", path);
                free(path);
                RT(c->args.v[3], "높이 그림 '%s' 을(를) 찾을 수 없습니다", m);
            }
            free(path);
            int w, h;
            if (!ter_png_size(b, len, &w, &h)) RT(c->args.v[3], "높이 그림을 읽을 수 없습니다 (PNG · JPG 회색 그림)");
            nx = w > TER_LIM ? TER_LIM : w;
            nz = h > TER_LIM ? TER_LIM : h;
            /* 가로 · 깊이 = 그림 크기 × 칸 크기 ([가로, 높이, 깊이] 의 가로 · 깊이는 무시 · 높이 = 흰색일 때 높이) */
            if (cell > 0) {
                sz[0] = (w > 1 ? w - 1 : 1) * cell;
                sz[2] = (h > 1 ? h - 1 : 1) * cell;
            }
        } else {
            double g[2];
            mat12(c->args.v[3], env, g);
            for (int a = 0; a < 2; a++)
                if (!(g[a] >= 1 && g[a] <= TER_LIM - 1))
                    RT(c->args.v[3], "격자 [칸 x, 칸 z] 는 1 ~ %d 칸입니다 (한도는 tra.setTerrainLimit · 받은 값: %g)",
                       TER_LIM - 1, g[a]);
            nx = (int)lround(g[0]) + 1;
            nz = (int)lround(g[1]) + 1;
        }
        double seed = 0, rough = 0.5;
        if (IS("setTerrainNoise")) {
            seed = numArg(c->args.v[4], env);
            rough = numArg(c->args.v[5], env);
            if (!(rough >= 0 && rough <= 1)) RT(c->args.v[5], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", rough);
        }
        Model3 *md = jb_calloc(sizeof(Model3));
        md->name = "terra";
        md->rad = 1e-9;
        /* jook 에서는 움직이지 않는 몸 */
        double one[3] = {1, 1, 1};
        Obj *o = modelPut(in, md, p, one, "#ffffff", c);
        o->m3->banch = 1;
        Terra *T = ter_new(in, p, sz, nx, nz);
        T->o = o;
        o->ter = T;
        if (b && !ter_png(T, b, len)) RT(c->args.v[3], "높이 그림을 읽을 수 없습니다");
        if (IS("setTerrainNoise")) ter_noise(T, (int)seed, rough);
        redraw();
        return S_OK;
    }
    /* 동굴 */
    if (IS("addCave") || IS("caveTunnel") || IS("caveRoom") || IS("cavePiece") || IS("caveCarve") ||
        IS("setCaveTexture") || IS("loadCave") || IS("caveSystem") || IS("addRockCave") || IS("caveSpikes") ||
        IS("saveCave") || IS("dropCave"))
        return caveCall(c, env, n);
    const char *in = jb_in(idArg(c, 0, env));
    Terra *T = terOf(in);
    if (!T && wlCall(c, env, n, in)) return S_OK; /* 월드 id: 지금 있는 타일에 걸고 기록 (새 타일마다 다시) */
    if (!T)
        RT(c->args.v[0],
           "지형 '%s' 이(가) 없습니다 (tra.setTerrain · setTerrainNoise · setTerrainFlat 로 먼저 만드십시오)", in);
    if (IS("raise") || IS("flatten") || IS("smooth")) {
        double xz[2];
        mat12(c->args.v[1], env, xz);
        double r = numArg(c->args.v[2], env), v = numArg(c->args.v[3], env);
        if (!(r > 0)) RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        if (!isfinite(v)) RT(c->args.v[3], "값이 숫자가 아닙니다");
        if (IS("raise")) ter_raise(T, xz[0], xz[1], r, v);
        else if (IS("flatten")) ter_flatten(T, xz[0], xz[1], r, v);
        else {
            if (!(v >= 0 && v <= 1)) RT(c->args.v[3], "세기는 0 ~ 1 입니다 (받은 값: %g)", v);
            ter_smooth(T, xz[0], xz[1], r, v);
        }
        gfx_cave_terchanged(T, c);
        redraw();
        return S_OK;
    }
    if (IS("setHeight")) {
        double xz[2];
        mat12(c->args.v[1], env, xz);
        double y = numArg(c->args.v[2], env);
        if (!isfinite(y)) RT(c->args.v[2], "높이가 숫자가 아닙니다");
        ter_set(T, xz[0], xz[1], y);
        gfx_cave_terchanged(T, c);
        redraw();
        return S_OK;
    }
    if (IS("addLayer")) {
        int k;
        terLayerN(c, env, T, &k);
        char *img = strArg(c->args.v[2], env);
        double tile = numArg(c->args.v[3], env);
        size_t len;
        if (!proj_bytes(img, &len)) {
            char m[300];
            snprintf(m, sizeof m, "%s", img);
            free(img);
            RT(c->args.v[2], "그림 '%s' 을(를) 찾을 수 없습니다", m);
        }
        if (!(tile > 0)) {
            free(img);
            RT(c->args.v[3], "반복 크기는 0 보다 큽니다 (그림 한 장이 덮는 세계 단위 · 받은 값: %g)", tile);
        }
        TerLay *L = &T->L[k];
        ter_lay_free(L);
        L->tried = 0;
        L->img = jb_in(img);
        L->tile = tile;
        free(img);
        if (k + 1 > T->nl) T->nl = k + 1;
        ter_retex(T);
        redraw();
        return S_OK;
    }
    if (IS("setLayerRule")) {
        int k;
        terLayerN(c, env, T, &k);
        double hr[2], sr[2];
        mat12(c->args.v[2], env, hr);
        mat12(c->args.v[3], env, sr);
        if (!T->L[k].img) RT(c->args.v[1], "겹 %d 이(가) 없습니다 (tra.addLayer 로 먼저 만드십시오)", k + 1);
        for (int a = 0; a < 2; a++)
            if (!(sr[a] >= 0 && sr[a] <= 90)) RT(c->args.v[3], "경사는 0 ~ 90 (도) 입니다 (받은 값: %g)", sr[a]);
        TerLay *L = &T->L[k];
        L->rule = 1;
        L->h0 = hr[0];
        L->h1 = hr[1];
        L->s0 = sr[0];
        L->s1 = sr[1];
        ter_retex(T);
        redraw();
        return S_OK;
    }
    if (IS("setCliffTexture")) { /* tra.setCliffTexture("id", "그림", 경사) — 절벽 · 벽 (경사 이상) 에 그 그림 · "" = 끔 */
        char *img = strArg(c->args.v[1], env);
        double sl = numArg(c->args.v[2], env);
        if (!(sl >= 0 && sl <= 90)) {
            free(img);
            RT(c->args.v[2], "경사는 0 ~ 90 (도) 입니다 (받은 값: %g)", sl);
        }
        if (!*img) {
            if (T->cliff1) {
                ter_lay_free(&T->L[T->cliff1 - 1]);
                T->L[T->cliff1 - 1].img = NULL;
                T->cliff1 = 0;
            }
            free(img);
            ter_retex(T);
            redraw();
            return S_OK;
        }
        size_t len;
        if (!proj_bytes(img, &len)) {
            char m[300];
            snprintf(m, sizeof m, "%s", img);
            free(img);
            RT(c->args.v[1], "그림 '%s' 을(를) 찾을 수 없습니다", m);
        }
        int k = T->cliff1 - 1;
        if (k < 0)
            for (int q = 7; q >= 0; q--)
                if (!T->L[q].img) {
                    k = q;
                    break;
                }
        if (k < 0) {
            free(img);
            RT(c, "겹 8 개가 모두 차 있어 절벽 그림을 넣을 수 없습니다");
        }
        double tile = -1;
        for (int q = 0; q < 8; q++)
            if (T->L[q].img && q != k) {
                tile = T->L[q].tile;
                break;
            }
        if (tile < 0) {
            free(img);
            RT(c, "절벽 그림 아래에 깔 바닥 겹이 없습니다 — tra.addLayer 로 먼저 겹을 만드십시오");
        }
        TerLay *L = &T->L[k];
        ter_lay_free(L);
        L->tried = 0;
        L->img = jb_in(img);
        L->tile = tile;
        L->rule = 0;
        free(img);
        T->cliff1 = k + 1;
        T->cliffS = sl;
        if (k + 1 > T->nl) T->nl = k + 1;
        ter_retex(T);
        redraw();
        return S_OK;
    }
    if (IS("setSplatMap")) {
        char *path = strArg(c->args.v[1], env);
        size_t len;
        const unsigned char *b = proj_bytes(path, &len);
        if (!b) {
            char m[300];
            snprintf(m, sizeof m, "%s", path);
            free(path);
            RT(c->args.v[1], "스플랫 그림 '%s' 을(를) 찾을 수 없습니다", m);
        }
        free(path);
        if (!ter_splat(T, b, len)) RT(c->args.v[1], "스플랫 그림을 읽을 수 없습니다");
        ter_retex(T);
        redraw();
        return S_OK;
    }
    if (IS("paint")) {
        int k;
        terLayerN(c, env, T, &k);
        double xz[2];
        mat12(c->args.v[2], env, xz);
        double r = numArg(c->args.v[3], env), v = numArg(c->args.v[4], env);
        if (!T->L[k].img) RT(c->args.v[1], "겹 %d 이(가) 없습니다 (tra.addLayer 로 먼저 만드십시오)", k + 1);
        if (!(r > 0)) RT(c->args.v[3], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        if (!(v >= 0 && v <= 1)) RT(c->args.v[4], "세기는 0 ~ 1 입니다 (받은 값: %g)", v);
        ter_paint(T, k, xz[0], xz[1], r, v);
        redraw();
        return S_OK;
    }
    if (IS("setTerrainColor")) {
        colorArg(c->args.v[1], env, T->color);
        ter_retex(T);
        redraw();
        return S_OK;
    }
    if (IS("addGrass")) { /* tra.addGrass("id", 겹, "풀.png" ("" = 기본 풀잎), 촘촘함, [키 min, max]) — 겹의 몫만큼 자람 · 같은 겹을 또 부르면 바꿈 · 촘촘함 0 = 뺌 */
        int k;
        terLayerN(c, env, T, &k);
        char *img = strArg(c->args.v[2], env);
        double d = numArg(c->args.v[3], env), hr[2];
        mat12(c->args.v[4], env, hr);
        if (*img && !proj_bytes(img, &(size_t){0})) {
            char m[300];
            snprintf(m, sizeof m, "%s", img);
            free(img);
            RT(c->args.v[2], "풀 그림 '%s' 을(를) 찾을 수 없습니다 (\"\" = 기본 풀잎)", m);
        }
        if (!(d >= 0 && d <= 50)) {
            free(img);
            RT(c->args.v[3], "촘촘함은 0 ~ 50 입니다 (1 제곱 단위마다 포기 수 · 받은 값: %g)", d);
        }
        if (!(hr[0] > 0 && hr[1] > 0)) {
            free(img);
            RT(c->args.v[4], "풀 키 [min, max] 는 0 보다 큽니다");
        }
        int at = -1;
        for (int g = 0; g < 8; g++)
            if (T->G[g].dens > 0 && T->G[g].layer == k) at = g;
        if (at < 0)
            for (int g = 0; g < 8; g++)
                if (!(T->G[g].dens > 0)) {
                    at = g;
                    break;
                }
        TerGrass *G = &T->G[at];
        free(G->px);
        G->px = NULL;
        G->tried = 0;
        if (G->tex) rd_ter_gone_grass(G);
        G->layer = k;
        G->img = jb_in(img);
        free(img);
        G->dens = d;
        G->h0 = fmin(hr[0], hr[1]);
        G->h1 = fmax(hr[0], hr[1]);
        T->ng = 0;
        for (int g = 0; g < 8; g++)
            if (T->G[g].dens > 0) T->ng++;
        T->gver++;
        ter_retex(T);
        redraw();
        return S_OK; /* 땅 색도 풀 쪽으로 다시 구움 */
    }
    if (IS("setGrassWind")) {
        double w[2];
        mat12(c->args.v[1], env, w);
        double k = numArg(c->args.v[2], env);
        if (!(k >= 0 && k <= 1)) RT(c->args.v[2], "바람 세기는 0 ~ 1 입니다 (0 = 멈춤 · 받은 값: %g)", k);
        T->gwind[0] = w[0];
        T->gwind[1] = w[1];
        T->gwk = k;
        redraw();
        return S_OK;
    }
    if (IS("setGrassRange")) {
        double r = numArg(c->args.v[1], env);
        if (!(r > 0)) RT(c->args.v[1], "풀이 보이는 거리는 0 보다 큽니다 (받은 값: %g)", r);
        T->grange = r;
        redraw();
        return S_OK;
    }
    if (IS("setGrassColor") ||
        IS("setGrassHeight")) { /* 겹 하나의 풀 전체: 색 (곱 · 흰색 = 그림 그대로) · 키 [min, max] */
        int k;
        terLayerN(c, env, T, &k);
        TerGrass *G = NULL;
        for (int g = 0; g < 8; g++)
            if (T->G[g].dens > 0 && T->G[g].layer == k) G = &T->G[g];
        if (!G) RT(c->args.v[1], "겹 %d 에 풀이 없습니다 (tra.addGrass 로 먼저 심으십시오)", k + 1);
        if (IS("setGrassColor")) {
            char cl[16];
            colorArg(c->args.v[2], env, cl);
            unsigned r = 255, g = 255, b = 255;
            sscanf(cl[0] == '#' ? cl + 1 : cl, "%02x%02x%02x", &r, &g, &b);
            G->tint[0] = (unsigned char)r;
            G->tint[1] = (unsigned char)g;
            G->tint[2] = (unsigned char)b;
            G->tset = 1;
            ter_retex(T);
        } else {
            double hr[2];
            mat12(c->args.v[2], env, hr);
            if (!(hr[0] > 0 && hr[1] > 0)) RT(c->args.v[2], "풀 키 [min, max] 는 0 보다 큽니다");
            G->h0 = fmin(hr[0], hr[1]);
            G->h1 = fmax(hr[0], hr[1]);
            T->gver++;
        }
        redraw();
        return S_OK;
    }
    /* 그 자리 (반지름 · 가장자리는 부드럽게) 의 풀만: 색 쪽으로 세기만큼 · 키 배율 쪽으로 */
    if (IS("tintGrass") || IS("scaleGrass")) {
        double xz[2];
        mat12(c->args.v[1], env, xz);
        double r = numArg(c->args.v[2], env);
        if (!(r > 0)) RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        if (IS("tintGrass")) {
            char cl[16];
            colorArg(c->args.v[3], env, cl);
            unsigned u3[3] = {255, 255, 255};
            sscanf(cl[0] == '#' ? cl + 1 : cl, "%02x%02x%02x", &u3[0], &u3[1], &u3[2]);
            int rgb[3] = {(int)u3[0], (int)u3[1], (int)u3[2]};
            double v = numArg(c->args.v[4], env);
            if (!(v >= 0 && v <= 1)) RT(c->args.v[4], "세기는 0 ~ 1 입니다 (받은 값: %g)", v);
            ter_grass_tint(T, xz[0], xz[1], r, rgb, v);
        } else {
            double s = numArg(c->args.v[3], env);
            if (!(s >= 0 && s <= 4))
                RT(c->args.v[3], "키 배율은 0 ~ 4 입니다 (0 = 풀 없음 · 1 = 그대로 · 받은 값: %g)", s);
            ter_grass_scale(T, xz[0], xz[1], r, s);
        }
        redraw();
        return S_OK;
    }
    if (IS("polyBrush") || IS("clearArea") || IS("addScatter") || IS("setScatterRule") || IS("setScatterCollider") ||
        IS("plant") || IS("clearScatter"))
        return scatCall(c, env, n, T);
    RT(c, "Terra 에 '%s' 명령어가 없습니다", c->name);
    return S_OK;
}
