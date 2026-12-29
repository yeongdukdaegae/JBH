/* gfx/g10_terra.c — Terra 지형 명령 · 흩뿌리기 · 동굴
 * gfx.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- Terra (Use Terra call tra; · 지형 · 데이터와 계산은 terra.c · 그림은 render.c) ---------- */
static Terra *terOf(const char *in) { Obj *o = obj_get(in); if (!o || o->dead) return NULL; for (int i = 0; i < nTERS; i++) if (TERS[i]->id == in && TERS[i]->o == o) return TERS[i]; return NULL; }
static void terLayerN(Node *c, Env *env, Terra *T, int *k) {
    double n = numArg(c->args.v[1], env); if (!(n >= 1 && n <= 8)) RT(c->args.v[1], "겹 번호는 1 ~ 8 입니다 (받은 값: %g)", n);
    *k = (int)n - 1; (void)T;
}
static int scatCall(Node *c, Env *env, const char *n, Terra *T);
static int caveCall(Node *c, Env *env, const char *n);
static int wlDef(Node *c, Env *env, const char *n); static int wlCall(Node *c, Env *env, const char *n, const char *in); static Value wlQuery(Node *e, Env *env, const char *in); static void wlTick(void); static int wlIs(const char *id);
static int terHoleAt(const Terra *T, double x, double z);
static int polCall(Node *c, Env *env, const char *n);
void gfx_cave_terchanged(Terra *T, Node *c);
SkyBody SKY_SUN, SKY_MOON; SkyCloud SKY_CLOUD;
static int scatMipCmd(Node *c, Env *env);
static int seaCall(Node *c, Env *env, const char *n);
static int terCall(Node *c, Env *env, const char *n) {
    needObj(c);
    if (IS("setQuality") || IS("setWaterPattern") || IS("setSea") || IS("setLake") || IS("setWave") || IS("setSplash") || IS("AutoMipMap") || IS("setLakeAuto") || IS("refillLake") || IS("setLakeLevel")) return seaCall(c, env, n);
    if (IS("setPoliageMipmap")) return scatMipCmd(c, env);
    if (IS("setPoliage") || IS("setPoliagePoint")) return polCall(c, env, n);
    if (IS("setSun") || IS("setMoon")) {   /* 하늘 · 시간대: 각도 (0 = 동쪽 지평선 · 90 = 가장 높이 · 180 = 서쪽 · 그 너머 = 지평선 아래) · 원반 반지름 (각도) · 빛 세기 · 그림 (없어도 됨) · 비우면 없앰 */
        SkyBody *b = IS("setSun") ? &SKY_SUN : &SKY_MOON;
        if (c->args.n == 0) { b->on = 0; redraw(); return S_OK; }
        double a = numArg(c->args.v[0], env), r = numArg(c->args.v[1], env), s = numArg(c->args.v[2], env);
        if (!isfinite(a)) RT(c->args.v[0], "각도가 숫자가 아닙니다");
        if (!(r >= 0 && r <= 45)) RT(c->args.v[1], "원반 반지름은 0 ~ 45 도입니다 (받은 값: %g)", r);
        if (!(s >= 0 && s <= 10)) RT(c->args.v[2], "빛 세기는 0 ~ 10 입니다 (받은 값: %g)", s);
        b->ang = fmod(a, 360); if (b->ang < 0) b->ang += 360; b->rad = r; b->str = s; b->tex[0] = 0;
        if (c->args.n >= 4) { char *p = strArg(c->args.v[3], env); snprintf(b->tex, sizeof b->tex, "%s", p); free(p); }
        b->on = 1; redraw(); return S_OK;
    }
    if (IS("setUltCloud")) {   /* tra.setUltCloud(bit) — 구름을 부피 있는 3D 안개 구름으로 · setCloud 를 안 했으면 기본 구름 (높이 260) */
        int on = numArg(c->args.v[0], env) != 0; SKY_CLOUD.ult = on;
        if (on && !SKY_CLOUD.on) { snprintf(SKY_CLOUD.tex, sizeof SKY_CLOUD.tex, "terra/cloud.png"); SKY_CLOUD.h = 260; SKY_CLOUD.dir[0] = 0.94; SKY_CLOUD.dir[1] = 0.34; SKY_CLOUD.rate = 4; SKY_CLOUD.on = 1; }
        redraw(); return S_OK;
    }
    if (IS("setCloud")) {   /* tra.setCloud("그림", 높이, 방향, 빠르기) — 하늘 구름층 (높이 y 의 평면 · 아래에서 봄) · 방향 = 각도 (0 = +x · 90 = +z) 또는 [x, z] · 빠르기 = 단위/초 · 그림 "" 또는 값 없음 = 없앰 */
        if (c->args.n == 0) { SKY_CLOUD.on = 0; redraw(); return S_OK; }
        char *p = strArg(c->args.v[0], env); if (!p[0]) { free(p); SKY_CLOUD.on = 0; redraw(); return S_OK; }
        { const char *x = strrchr(p, '.'); static const char *X[] = {".glb", ".gltf", ".obj", ".stl", ".ply"}; for (int i = 0; x && i < 5; i++) if (!strcasecmp(x, X[i]) && !proj_file(p)) { char b[256]; snprintf(b, sizeof b, "%s", p); free(p); RT(c->args.v[0], "구름 모델 '%s' 이(가) 프로젝트에 없습니다", b); } }   /* 3D 구름 모양 (setUltCloud) */
        double h = numArg(c->args.v[1], env), rt = numArg(c->args.v[3], env), d[2] = {1, 0};
        if (!(isfinite(h))) { free(p); RT(c->args.v[1], "구름 높이가 숫자가 아닙니다"); }
        if (!(isfinite(rt) && fabs(rt) <= 1e5)) { free(p); RT(c->args.v[3], "빠르기는 -100000 ~ 100000 입니다 (단위/초 · 받은 값: %g)", rt); }
        Value v = ev(c->args.v[2], env);
        if (v.k == V_MAT && v.u.m->r == 1 && (v.u.m->c == 2 || v.u.m->c == 3)) { d[0] = v.u.m->d[0]; d[1] = v.u.m->d[v.u.m->c - 1]; double l = hypot(d[0], d[1]); if (l < 1e-9) { v_free(&v); free(p); RT(c->args.v[2], "방향 [x, z] 가 0 입니다"); } d[0] /= l; d[1] /= l; }
        else if (v.k == V_NUM) { double a = v.u.n * D2R; d[0] = cos(a); d[1] = sin(a); }
        else { char *k = kind_txt(v); v_free(&v); free(p); RT(c->args.v[2], "방향에는 각도 (숫자 · 0 = +x · 90 = +z) 나 [x, z] 를 넣습니다 (받은 값: %s)", k); }
        v_free(&v);
        snprintf(SKY_CLOUD.tex, sizeof SKY_CLOUD.tex, "%s", p); free(p); SKY_CLOUD.h = h; SKY_CLOUD.dir[0] = d[0]; SKY_CLOUD.dir[1] = d[1]; SKY_CLOUD.rate = rt; SKY_CLOUD.on = 1; redraw(); return S_OK;
    }
    static int hw = -1; if (hw < 0) hw = getenv("JDH_HPAUSE") != NULL;
    if (!(IS("waveAt") || IS("heightAt") || IS("slopeAt") || IS("scatterCount") || IS("caveAt") || (!hw && (IS("setHeight") || IS("raise") || IS("flatten") || IS("smooth"))))) ter_bake_pause();   /* 높이만 바꾸는 명령은 뒤 굽기를 멈추지 않음 (배열 크기 그대로 · 바뀐 조각은 ver 로 다시 구움) · JDH_HPAUSE=1 = 예전 */   /* 지형을 바꾸는 명령: 뒤 스레드 굽기가 끝나길 기다리고 멈춤 (다음 그리기에서 풀림) */
    if (IS("setSquareMode")) {   /* tra.setSquareMode(bit) — 겹 그림 경계를 칸 단위 네모로 (전역 · 이미 만든 지형도 다시 구움) */
        extern int TER_SQUARE; int v = numArg(c->args.v[0], env) != 0; if (v != TER_SQUARE) { TER_SQUARE = v; for (int i = 0; i < nTERS; i++) ter_retex(TERS[i]); redraw(); } return S_OK;
    }
    if (IS("setTerrainWater")) {   /* 지형 물 (fl.setMode "visual" 액체) 이 몸에 주는 힘: 부력 몫 · 끌림 몫 (0 ~ 1 · 1 = height 방식과 같음) */
        extern double TW_B, TW_R; double b = numArg(c->args.v[0], env), r = numArg(c->args.v[1], env);
        if (!(b >= 0 && b <= 1)) RT(c->args.v[0], "부력 몫은 0 ~ 1 입니다 (받은 값: %g)", b);
        if (!(r >= 0 && r <= 1)) RT(c->args.v[1], "끌림 몫은 0 ~ 1 입니다 (받은 값: %g)", r);
        TW_B = b; TW_R = r; return S_OK;
    }
    if (IS("setTerrainLimit")) {   /* 한 변의 꼭짓점 (= 높이 그림 픽셀) 수 한도 · 기본 1025 · 이미 만든 지형은 그대로 */
        double v = numArg(c->args.v[0], env); if (!(v >= 17 && v <= TER_LIMMAX)) RT(c->args.v[0], "지형 한도는 17 ~ %d 입니다 (한 변의 꼭짓점 수 · 기본 %d · 받은 값: %g)", TER_LIMMAX, TER_MAXV, v);
        TER_LIM = (int)v; return S_OK;
    }
    if (IS("setWorld") || IS("setWorldNoise")) return wlDef(c, env, n);   /* 오픈월드 (타일 스트리밍) */
    if (IS("setTerrain") || IS("setTerrainNoise") || IS("setTerrainFlat")) {
        double p[3], sz[3]; mat13(c->args.v[0], env, p); mat13(c->args.v[1], env, sz);
        double cell = 0; if (IS("setTerrain") && c->args.n >= 5) { cell = numArg(c->args.v[4], env); if (!(cell > 0)) RT(c->args.v[4], "칸 크기는 0 보다 커야 합니다 (그림 픽셀 하나가 덮는 세계 단위 · 받은 값: %g)", cell); }
        if (!((cell > 0 || (sz[0] > 0 && sz[2] > 0)) && sz[1] >= 0)) RT(c->args.v[1], "크기 [가로, 높이, 깊이] 는 가로 · 깊이가 0 보다 크고 높이가 0 이상입니다");
        const char *in = jb_in(idArg(c, 2, env)); int nx = 2, nz = 2; const unsigned char *b = NULL; size_t len = 0;
        if (IS("setTerrain")) {
            char *path = strArg(c->args.v[3], env); b = proj_bytes(path, &len);
            if (!b) { char m[300]; snprintf(m, sizeof m, "%s", path); free(path); RT(c->args.v[3], "높이 그림 '%s' 을(를) 찾을 수 없습니다", m); }
            free(path); int w, h; if (!ter_png_size(b, len, &w, &h)) RT(c->args.v[3], "높이 그림을 읽을 수 없습니다 (PNG · JPG 회색 그림)");
            nx = w > TER_LIM ? TER_LIM : w; nz = h > TER_LIM ? TER_LIM : h;
            if (cell > 0) { sz[0] = (w > 1 ? w - 1 : 1) * cell; sz[2] = (h > 1 ? h - 1 : 1) * cell; }   /* 가로 · 깊이 = 그림 크기 × 칸 크기 ([가로, 높이, 깊이] 의 가로 · 깊이는 무시 · 높이 = 흰색일 때 높이) */
        } else {
            double g[2]; mat12(c->args.v[3], env, g);
            for (int a = 0; a < 2; a++) if (!(g[a] >= 1 && g[a] <= TER_LIM - 1)) RT(c->args.v[3], "격자 [칸 x, 칸 z] 는 1 ~ %d 칸입니다 (한도는 tra.setTerrainLimit · 받은 값: %g)", TER_LIM - 1, g[a]);
            nx = (int)lround(g[0]) + 1; nz = (int)lround(g[1]) + 1;
        }
        double seed = 0, rough = 0.5;
        if (IS("setTerrainNoise")) { seed = numArg(c->args.v[4], env); rough = numArg(c->args.v[5], env); if (!(rough >= 0 && rough <= 1)) RT(c->args.v[5], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", rough); }
        Model3 *md = jb_calloc(sizeof(Model3)); md->name = "terra"; md->rad = 1e-9;
        double one[3] = {1, 1, 1}; Obj *o = modelPut(in, md, p, one, "#ffffff", c); o->m3->banch = 1;   /* jook 에서는 움직이지 않는 몸 */
        Terra *T = ter_new(in, p, sz, nx, nz); T->o = o; o->ter = T;
        if (b && !ter_png(T, b, len)) RT(c->args.v[3], "높이 그림을 읽을 수 없습니다");
        if (IS("setTerrainNoise")) ter_noise(T, (int)seed, rough);
        redraw(); return S_OK;
    }
    if (IS("addCave") || IS("caveTunnel") || IS("caveRoom") || IS("cavePiece") || IS("caveCarve") || IS("setCaveTexture") || IS("loadCave") || IS("caveSystem") || IS("addRockCave") || IS("caveSpikes") || IS("saveCave") || IS("dropCave")) return caveCall(c, env, n);   /* 동굴 */
    const char *in = jb_in(idArg(c, 0, env)); Terra *T = terOf(in);
    if (!T && wlCall(c, env, n, in)) return S_OK;   /* 월드 id: 지금 있는 타일에 걸고 기록 (새 타일마다 다시) */
    if (!T) RT(c->args.v[0], "지형 '%s' 이(가) 없습니다 (tra.setTerrain · setTerrainNoise · setTerrainFlat 로 먼저 만드십시오)", in);
    if (IS("raise") || IS("flatten") || IS("smooth")) {
        double xz[2]; mat12(c->args.v[1], env, xz); double r = numArg(c->args.v[2], env), v = numArg(c->args.v[3], env);
        if (!(r > 0)) RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        if (!isfinite(v)) RT(c->args.v[3], "값이 숫자가 아닙니다");
        if (IS("raise")) ter_raise(T, xz[0], xz[1], r, v);
        else if (IS("flatten")) ter_flatten(T, xz[0], xz[1], r, v);
        else { if (!(v >= 0 && v <= 1)) RT(c->args.v[3], "세기는 0 ~ 1 입니다 (받은 값: %g)", v); ter_smooth(T, xz[0], xz[1], r, v); }
        gfx_cave_terchanged(T, c); redraw(); return S_OK;
    }
    if (IS("setHeight")) { double xz[2]; mat12(c->args.v[1], env, xz); double y = numArg(c->args.v[2], env); if (!isfinite(y)) RT(c->args.v[2], "높이가 숫자가 아닙니다"); ter_set(T, xz[0], xz[1], y); gfx_cave_terchanged(T, c); redraw(); return S_OK; }
    if (IS("addLayer")) {
        int k; terLayerN(c, env, T, &k); char *img = strArg(c->args.v[2], env); double tile = numArg(c->args.v[3], env);
        size_t len; if (!proj_bytes(img, &len)) { char m[300]; snprintf(m, sizeof m, "%s", img); free(img); RT(c->args.v[2], "그림 '%s' 을(를) 찾을 수 없습니다", m); }
        if (!(tile > 0)) { free(img); RT(c->args.v[3], "반복 크기는 0 보다 큽니다 (그림 한 장이 덮는 세계 단위 · 받은 값: %g)", tile); }
        TerLay *L = &T->L[k]; ter_lay_free(L); L->tried = 0; L->img = jb_in(img); L->tile = tile; free(img);
        if (k + 1 > T->nl) T->nl = k + 1; ter_retex(T); redraw(); return S_OK;
    }
    if (IS("setLayerRule")) {
        int k; terLayerN(c, env, T, &k); double hr[2], sr[2]; mat12(c->args.v[2], env, hr); mat12(c->args.v[3], env, sr);
        if (!T->L[k].img) RT(c->args.v[1], "겹 %d 이(가) 없습니다 (tra.addLayer 로 먼저 만드십시오)", k + 1);
        for (int a = 0; a < 2; a++) if (!(sr[a] >= 0 && sr[a] <= 90)) RT(c->args.v[3], "경사는 0 ~ 90 (도) 입니다 (받은 값: %g)", sr[a]);
        TerLay *L = &T->L[k]; L->rule = 1; L->h0 = hr[0]; L->h1 = hr[1]; L->s0 = sr[0]; L->s1 = sr[1]; ter_retex(T); redraw(); return S_OK;
    }
    if (IS("setCliffTexture")) {   /* tra.setCliffTexture("id", "그림", 경사) — 절벽 · 벽 (경사 이상) 에 그 그림 · "" = 끔 */
        char *img = strArg(c->args.v[1], env); double sl = numArg(c->args.v[2], env);
        if (!(sl >= 0 && sl <= 90)) { free(img); RT(c->args.v[2], "경사는 0 ~ 90 (도) 입니다 (받은 값: %g)", sl); }
        if (!*img) { if (T->cliff1) { ter_lay_free(&T->L[T->cliff1 - 1]); T->L[T->cliff1 - 1].img = NULL; T->cliff1 = 0; } free(img); ter_retex(T); redraw(); return S_OK; }
        size_t len; if (!proj_bytes(img, &len)) { char m[300]; snprintf(m, sizeof m, "%s", img); free(img); RT(c->args.v[1], "그림 '%s' 을(를) 찾을 수 없습니다", m); }
        int k = T->cliff1 - 1; if (k < 0) for (int q = 7; q >= 0; q--) if (!T->L[q].img) { k = q; break; }
        if (k < 0) { free(img); RT(c, "겹 8 개가 모두 차 있어 절벽 그림을 넣을 수 없습니다"); }
        double tile = -1; for (int q = 0; q < 8; q++) if (T->L[q].img && q != k) { tile = T->L[q].tile; break; }
        if (tile < 0) { free(img); RT(c, "절벽 그림 아래에 깔 바닥 겹이 없습니다 — tra.addLayer 로 먼저 겹을 만드십시오"); }
        TerLay *L = &T->L[k]; ter_lay_free(L); L->tried = 0; L->img = jb_in(img); L->tile = tile; L->rule = 0; free(img);
        T->cliff1 = k + 1; T->cliffS = sl; if (k + 1 > T->nl) T->nl = k + 1; ter_retex(T); redraw(); return S_OK;
    }
    if (IS("setSplatMap")) {
        char *path = strArg(c->args.v[1], env); size_t len; const unsigned char *b = proj_bytes(path, &len);
        if (!b) { char m[300]; snprintf(m, sizeof m, "%s", path); free(path); RT(c->args.v[1], "스플랫 그림 '%s' 을(를) 찾을 수 없습니다", m); }
        free(path); if (!ter_splat(T, b, len)) RT(c->args.v[1], "스플랫 그림을 읽을 수 없습니다");
        ter_retex(T); redraw(); return S_OK;
    }
    if (IS("paint")) {
        int k; terLayerN(c, env, T, &k); double xz[2]; mat12(c->args.v[2], env, xz); double r = numArg(c->args.v[3], env), v = numArg(c->args.v[4], env);
        if (!T->L[k].img) RT(c->args.v[1], "겹 %d 이(가) 없습니다 (tra.addLayer 로 먼저 만드십시오)", k + 1);
        if (!(r > 0)) RT(c->args.v[3], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        if (!(v >= 0 && v <= 1)) RT(c->args.v[4], "세기는 0 ~ 1 입니다 (받은 값: %g)", v);
        ter_paint(T, k, xz[0], xz[1], r, v); redraw(); return S_OK;
    }
    if (IS("setTerrainColor")) { colorArg(c->args.v[1], env, T->color); ter_retex(T); redraw(); return S_OK; }
    if (IS("addGrass")) {   /* tra.addGrass("id", 겹, "풀.png" ("" = 기본 풀잎), 촘촘함, [키 min, max]) — 겹의 몫만큼 자람 · 같은 겹을 또 부르면 바꿈 · 촘촘함 0 = 뺌 */
        int k; terLayerN(c, env, T, &k); char *img = strArg(c->args.v[2], env); double d = numArg(c->args.v[3], env), hr[2]; mat12(c->args.v[4], env, hr);
        if (*img && !proj_bytes(img, &(size_t){0})) { char m[300]; snprintf(m, sizeof m, "%s", img); free(img); RT(c->args.v[2], "풀 그림 '%s' 을(를) 찾을 수 없습니다 (\"\" = 기본 풀잎)", m); }
        if (!(d >= 0 && d <= 50)) { free(img); RT(c->args.v[3], "촘촘함은 0 ~ 50 입니다 (1 제곱 단위마다 포기 수 · 받은 값: %g)", d); }
        if (!(hr[0] > 0 && hr[1] > 0)) { free(img); RT(c->args.v[4], "풀 키 [min, max] 는 0 보다 큽니다"); }
        int at = -1; for (int g = 0; g < 8; g++) if (T->G[g].dens > 0 && T->G[g].layer == k) at = g;
        if (at < 0) for (int g = 0; g < 8; g++) if (!(T->G[g].dens > 0)) { at = g; break; }
        TerGrass *G = &T->G[at]; free(G->px); G->px = NULL; G->tried = 0; if (G->tex) rd_ter_gone_grass(G);
        G->layer = k; G->img = jb_in(img); free(img); G->dens = d; G->h0 = fmin(hr[0], hr[1]); G->h1 = fmax(hr[0], hr[1]);
        T->ng = 0; for (int g = 0; g < 8; g++) if (T->G[g].dens > 0) T->ng++;
        T->gver++; ter_retex(T); redraw(); return S_OK;   /* 땅 색도 풀 쪽으로 다시 구움 */
    }
    if (IS("setGrassWind")) { double w[2]; mat12(c->args.v[1], env, w); double k = numArg(c->args.v[2], env); if (!(k >= 0 && k <= 1)) RT(c->args.v[2], "바람 세기는 0 ~ 1 입니다 (0 = 멈춤 · 받은 값: %g)", k); T->gwind[0] = w[0]; T->gwind[1] = w[1]; T->gwk = k; redraw(); return S_OK; }
    if (IS("setGrassRange")) { double r = numArg(c->args.v[1], env); if (!(r > 0)) RT(c->args.v[1], "풀이 보이는 거리는 0 보다 큽니다 (받은 값: %g)", r); T->grange = r; redraw(); return S_OK; }
    if (IS("setGrassColor") || IS("setGrassHeight")) {   /* 겹 하나의 풀 전체: 색 (곱 · 흰색 = 그림 그대로) · 키 [min, max] */
        int k; terLayerN(c, env, T, &k); TerGrass *G = NULL; for (int g = 0; g < 8; g++) if (T->G[g].dens > 0 && T->G[g].layer == k) G = &T->G[g];
        if (!G) RT(c->args.v[1], "겹 %d 에 풀이 없습니다 (tra.addGrass 로 먼저 심으십시오)", k + 1);
        if (IS("setGrassColor")) { char cl[16]; colorArg(c->args.v[2], env, cl); unsigned r = 255, g = 255, b = 255; sscanf(cl[0] == '#' ? cl + 1 : cl, "%02x%02x%02x", &r, &g, &b); G->tint[0] = (unsigned char)r; G->tint[1] = (unsigned char)g; G->tint[2] = (unsigned char)b; G->tset = 1; ter_retex(T); }
        else { double hr[2]; mat12(c->args.v[2], env, hr); if (!(hr[0] > 0 && hr[1] > 0)) RT(c->args.v[2], "풀 키 [min, max] 는 0 보다 큽니다"); G->h0 = fmin(hr[0], hr[1]); G->h1 = fmax(hr[0], hr[1]); T->gver++; }
        redraw(); return S_OK;
    }
    if (IS("tintGrass") || IS("scaleGrass")) {   /* 그 자리 (반지름 · 가장자리는 부드럽게) 의 풀만: 색 쪽으로 세기만큼 · 키 배율 쪽으로 */
        double xz[2]; mat12(c->args.v[1], env, xz); double r = numArg(c->args.v[2], env); if (!(r > 0)) RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        if (IS("tintGrass")) { char cl[16]; colorArg(c->args.v[3], env, cl); unsigned u3[3] = {255, 255, 255}; sscanf(cl[0] == '#' ? cl + 1 : cl, "%02x%02x%02x", &u3[0], &u3[1], &u3[2]); int rgb[3] = {(int)u3[0], (int)u3[1], (int)u3[2]}; double v = numArg(c->args.v[4], env);
            if (!(v >= 0 && v <= 1)) RT(c->args.v[4], "세기는 0 ~ 1 입니다 (받은 값: %g)", v); ter_grass_tint(T, xz[0], xz[1], r, rgb, v); }
        else { double s = numArg(c->args.v[3], env); if (!(s >= 0 && s <= 4)) RT(c->args.v[3], "키 배율은 0 ~ 4 입니다 (0 = 풀 없음 · 1 = 그대로 · 받은 값: %g)", s); ter_grass_scale(T, xz[0], xz[1], r, s); }
        redraw(); return S_OK;
    }
    if (IS("polyBrush") || IS("clearArea") || IS("addScatter") || IS("setScatterRule") || IS("setScatterCollider") || IS("plant") || IS("clearScatter")) return scatCall(c, env, n, T);
    RT(c, "Terra 에 '%s' 명령어가 없습니다", c->name); return S_OK;
}
/* ---- Terra 흩뿌리기 (나무 · 바위 · 덤불) — 하나하나가 보통 3D 모델 오브젝트 "<지형>_<종류>_<n>" (그림 · 누르기 · obj.id.* 그대로)
 *   모델 = 기본 ("pine" · "oak" · "bush" · "rock") · 이미 있는 3D 모델 id (그 모양 · 크기 · 면 색 · 텍스쳐를 본뜸) · 모델 파일 · 자리 = 같은 seed 면 늘 같음
 *   규칙 (높이 · 경사 · 크기) 을 바꾸면 그 seed 로 다시 심음 · 콜라이더 = jook 폴리곤 몸 (0 없음 · 1 단순화 · 2 약한 단순화 · 3 사실화 · 4 극사실화) */
typedef struct TerScat { const char *ter, *kind, *tmpl, *mname; Model3 *md; int builtin; double base[3], ymin, ymax, rad;
    int count, seed, col, serial, n, cap; double h0, h1, s0, s1, k0, k1; unsigned rs; const char **ids; Model3 *pmd; const char *pmn; Obj ***pv; } TerScat;   /* pv = 함께 쓰는 면 (색 칸 SCB 개 · 칸마다 md->np 개) */
static TerScat **TSC; static int nTSC;
typedef struct { const char *ter; double x, z, r; } TerClr;   /* tra.clearArea 공터 — 흩뿌리기가 비워 둠 */
static TerClr *TCL; static int nTCL;
static int scatInClr(const char *ter, double x, double z, double reach) { for (int i = 0; i < nTCL; i++) if (TCL[i].ter == ter) { double dx = x - TCL[i].x, dz = z - TCL[i].z, m = TCL[i].r + reach; if (dx * dx + dz * dz < m * m) return 1; } return 0; }
static TerScat *scatOf(const char *ter, const char *kind) { for (int i = 0; i < nTSC; i++) if (TSC[i]->ter == ter && TSC[i]->kind == kind) return TSC[i]; return NULL; }
/* 직접 만든 나무 · 풀숲 (모델 파일 · 본뜬 모델) 도 기본 나무처럼: 멀면 그림 나무 (임포스터 · GPU 묶음) · 단계 바뀔 때 섞기 — lod 를 자기 자신으로
 *   본뜬 모델은 면 색 · 텍스쳐가 면 오브젝트에 있어서, 그 색 · 그림을 부분에 옮긴 사본을 씀 (그림 나무를 구울 때 부분 색 · texPath 를 봄) · JDH_NOSCATLOD=1 = 예전 */
static void scatLod(TerScat *S) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOSCATLOD") != NULL; if (off || S->builtin || !S->md || S->md->lod) return;
    if (!S->tmpl) { S->md->lod = S->md; return; }
    Obj *t = obj_get(S->tmpl); if (!t || !t->m3) return;
    Model3 *cp = jb_alloc(sizeof(Model3)); *cp = *S->md; cp->p = jb_alloc(sizeof(Part3) * (cp->np ? cp->np : 1)); memcpy(cp->p, S->md->p, sizeof(Part3) * cp->np);
    cp->rad = 0; cp->bbN = 0; cp->bbV = NULL; cp->sky = NULL; cp->cvs = NULL; cp->ncvs = 0; cp->opl = NULL; cp->oplKey = 0; cp->vn = NULL; cp->uq = cp->uqS = cp->uqL = NULL; cp->cvBBv = 0; cp->relive = 0; cp->name = NULL;
    for (int k = 0; k < cp->np && k < t->m3->nf; k++) { Obj *g = obj_get(t->m3->fids[k]); if (!g) continue;
        snprintf(cp->p[k].color, sizeof cp->p[k].color, "%s", g->color); cp->p[k].texPath = g->hasTex && g->tex.path ? g->tex.path : NULL; }
    cp->lod = cp; S->md = cp;
}
/* tra.setPoliageMipmap("종류 또는 그림", 단계, "그림"): 멀어져 밉맵 단계가 그 이상이 되면 (GL 1 = 가로세로 1/2 · 기본 그리기 = 흐린 단계) 지정한 그림으로 */
static const char *imgPathOf(const char *s) { const char *p = hm_get(&imgAlias, jb_in(s)); if (p) return p; while (s[0] == '.' && s[1] == '/') s += 2; return jb_in(s); }
static int scatMipCmd(Node *c, Env *env) {
    char *id = strArg(c->args.v[0], env); double lv = numArg(c->args.v[1], env); char *tx = strArg(c->args.v[2], env);
    if (!(lv >= 1 && lv <= 12)) { free(id); free(tx); RT(c->args.v[1], "밉맵 단계는 1 ~ 12 입니다 (받은 값: %g · 1 = 가로세로 1/2 크기부터)", lv); }
    const char *up = imgPathOf(tx); free(tx);
    if (!proj_file(up)) { char m[200]; snprintf(m, sizeof m, "%s", up); free(id); RT(c->args.v[2], "그림 '%s' 이(가) 프로젝트에 없습니다", m); }
    ImgE *ue = imgOf(up, c->args.v[2]); if (ue->failed) { free(id); return S_OK; }
    Img *tg[64]; int nt = 0; const char *kin = jb_in(id);
    #define TG_ADD(I) do { Img *I_ = (I); int d_ = 0; for (int q_ = 0; q_ < nt; q_++) d_ |= tg[q_] == I_; if (I_ && !d_ && nt < 64) tg[nt++] = I_; } while (0)
    for (int i = 0; i < nTSC; i++) { TerScat *S = TSC[i]; if (S->kind != kin || !S->md) continue;
        for (int k = 0; k < S->md->np; k++) if (S->md->p[k].texPath && proj_file(S->md->p[k].texPath)) TG_ADD(imgOf(S->md->p[k].texPath, c)->img);
        Obj *t = S->tmpl ? obj_get(S->tmpl) : NULL;
        if (t && t->m3) for (int k = 0; k < t->m3->nf; k++) { Obj *g = obj_get(t->m3->fids[k]); if (g && g->hasTex) TG_ADD((Img *)g->tex.ref); }
    }
    int scat = 0; for (int i = 0; i < nTSC; i++) scat |= TSC[i]->kind == kin;
    if (!nt && !scat) { const char *ip = imgPathOf(id); if (proj_file(ip)) TG_ADD(imgOf(ip, c->args.v[0])->img); }
    #undef TG_ADD
    if (!nt) { char m[200]; snprintf(m, sizeof m, "%s", id); free(id); RT(c->args.v[0], scat ? "흩뿌림 종류 '%s' 에 텍스쳐가 없습니다 (텍스쳐를 입힌 모델만 밉맵을 바꿀 수 있습니다)" : "'%s' 은(는) tra.addScatter 의 종류도 프로젝트 그림도 아닙니다", m); }
    free(id);
    for (int i = 0; i < nt; i++) rd_user_mip(tg[i], (int)lv, ue->img);
    redraw(); return S_OK;
}
static unsigned scRnd(unsigned *s) { unsigned x = *s ? *s : 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
static double scUni(unsigned *s) { return (scRnd(s) & 0xffffff) / 16777216.0; }
static void scatDelObj(const char *id) {
    Obj *o = obj_get(id); if (!o || o->kind != OK_M3D || !o->m3) return;
    for (int k = 0; k < o->m3->nf; k++) { Obj *f = obj_get(o->m3->fids[k]); if (f && f->kind == OK_F3D) { IdSet *fk = setOf(&kids, o->id, 0); if (fk) is_del(fk, f->id); obj_delete(f->id); } }
    if (o->m3->body == 4) gfx_poly_set(o, 0);
    hm_del(&kids, o->id); obj_delete(o->id);
}
static void scatClear(TerScat *S) { for (int i = 0; i < S->n; i++) scatDelObj(S->ids[i]); S->n = 0; }
static void scatTint(Obj *o, TerScat *S, unsigned *rs) {   /* JDH_SCATFACE=1 (전 방식 · 비교용): 나무마다 면 색을 조금씩 (밝기 ±18% · 잎 색) */
    double k = 0.82 + 0.36 * scUni(rs), y = scUni(rs) - 0.5;
    for (int p = 0; p < o->m3->nf; p++) {
        Obj *f = obj_get(o->m3->fids[p]); if (!f || f->kind != OK_F3D) continue;
        double q[3]; hexRgb(f->color, q); int leaf = S->md->np > 1 ? p == 1 : strcmp(S->mname, "rock") != 0;
        double r = q[0] * k * (leaf ? 1 + 0.38 * y : 1), g = q[1] * k * (leaf ? 1 + 0.06 * y : 1), b = q[2] * k * (leaf ? 1 - 0.3 * y : 1);
        snprintf(f->color, sizeof f->color, "#%02x%02x%02x", (int)fmin(255, r), (int)fmin(255, g), (int)fmin(255, b));
    }
}
static int JDH_SCATFACE = -1;
#define SCB_K 32
#define SCB_Y 16
/* 심은 나무의 면 — 나무마다 면 오브젝트 (Obj + M3 ≈ 1.4 KB) 를 만들지 않고, 색 칸 (밝기 32 × 잎 색 16) 마다 한 벌을 만들어 함께 씀 */
static Obj **scatFaces(TerScat *S, int b, double k, double y, Node *c) {
    if (S->pmd != S->md || S->pmn != S->mname) { S->pv = jb_calloc(sizeof(Obj **) * SCB_K * SCB_Y); S->pmd = S->md; S->pmn = S->mname; }   /* 모델이 바뀜 → 새 벌 (전 벌은 아직 남은 나무가 쓸 수 있어 둠) */
    if (S->pv[b]) return S->pv[b];
    Model3 *md = S->md; int np = md->np ? md->np : 1; Obj **v = jb_calloc(sizeof(Obj *) * np);
    for (int p = 0; p < md->np; p++) {
        char *t = jb_fmt("%s_%s_face%d_%d", S->ter, S->kind, b, p + 1); Obj *f = obj_new(jb_in(t), OK_F3D); free(t);
        f->m3 = jb_calloc(sizeof(M3)); f->m3->part = p; f->m3->model = md;
        snprintf(f->color, sizeof f->color, "%s", md->p[p].color[0] ? md->p[p].color : "#ffffff");
        if (S->builtin) {
            double q[3]; hexRgb(f->color, q); int leaf = md->np > 1 ? p == 1 : strcmp(S->mname, "rock") != 0;
            double r = q[0] * k * (leaf ? 1 + 0.38 * y : 1), g = q[1] * k * (leaf ? 1 + 0.06 * y : 1), bb = q[2] * k * (leaf ? 1 - 0.3 * y : 1);
            snprintf(f->color, sizeof f->color, "#%02x%02x%02x", (int)fmin(255, r), (int)fmin(255, g), (int)fmin(255, bb));
        }
        if (md->p[p].texPath && proj_file(md->p[p].texPath)) { ImgE *e = imgOf(md->p[p].texPath, c);
            f->hasTex = 1; f->tex.ref = e->img; f->tex.path = md->p[p].texPath; f->tex.tid = NULL; f->tex.x1 = 0; f->tex.y1 = 0; f->tex.x2 = e->w; f->tex.y2 = e->h; }
        v[p] = f;
    }
    return S->pv[b] = v;
}
static Obj *scatPut(Node *c, TerScat *S, Terra *T, double x, double z, double k, unsigned *rs) {
    double y, n[3]; if (!ter_at(T, x, z, &y, n)) return NULL;
    double sc[3] = {S->base[0] * k, S->base[1] * k, S->base[2] * k}, H = (S->ymax - S->ymin) * fabs(sc[1]);
    double pos[3] = {x, y - S->ymin * sc[1] - 0.03 * H, z};   /* 밑동이 땅에 조금 묻힘 (비탈에서 뜨지 않게) */
    char *id = jb_fmt("%s_%s_%d", S->ter, S->kind, ++S->serial); const char *in = jb_in(id); free(id);
    if (obj_get(in)) scatDelObj(in);
    if (JDH_SCATFACE < 0) { const char *e = getenv("JDH_SCATFACE"); JDH_SCATFACE = e && *e == '1'; }
    MP_NOFACE = !S->tmpl && !JDH_SCATFACE; Obj *o = modelPut(in, S->md, pos, sc, "#ffffff", c); MP_NOFACE = 0;
    o->m3->rot[1] = scUni(rs) * 360;
    if (!strcmp(S->mname, "rock") && S->builtin) { o->m3->rot[0] = (scUni(rs) - 0.5) * 24; o->m3->rot[2] = (scUni(rs) - 0.5) * 24; }
    if (!o->m3->fids) {   /* 함께 쓰는 면: 기본 모델은 색 칸 (전과 같은 난수 두 개) */
        int b = 0; double k = 1, y = 0;
        if (S->builtin) { double u1 = scUni(rs), u2 = scUni(rs); int kb = (int)(u1 * SCB_K), yb = (int)(u2 * SCB_Y); if (kb >= SCB_K) kb = SCB_K - 1; if (yb >= SCB_Y) yb = SCB_Y - 1;
            b = kb * SCB_Y + yb; k = 0.82 + 0.36 * (kb + 0.5) / SCB_K; y = (yb + 0.5) / SCB_Y - 0.5; }
        o->m3->vf = scatFaces(S, b, k, y, c); o->m3->nvf = S->md->np;   /* 먼 모델은 부분이 더 많을 수 있어 개수를 같이 둠 */
    } else if (S->tmpl) {   /* 본뜬 모델의 면 색 · 투명도 · 텍스쳐 */
        Obj *t = obj_get(S->tmpl);
        if (t && t->m3) for (int p = 0; p < o->m3->nf && p < t->m3->nf; p++) {
            Obj *f = obj_get(o->m3->fids[p]), *g = obj_get(t->m3->fids[p]); if (!f || !g) continue;
            strcpy(f->color, g->color); f->alpha = g->alpha; f->hasTex = g->hasTex; f->tex = g->tex; f->texRot = g->texRot;
        }
    } else if (S->builtin) { scatTint(o, S, rs); modelTex(o, S->md, S->mname, c); }   /* 현실적인 나무 = 내장 텍스쳐 (terra/bark.png …) */
    else modelTex(o, S->md, S->mname, c);
    if (S->col) gfx_poly_set(o, S->col);
    if (S->n == S->cap) { S->cap = S->cap ? S->cap * 2 : 64; S->ids = jb_realloc(S->ids, sizeof(char *) * S->cap); }
    S->ids[S->n++] = in; return o;
}
static void scatPlace(Node *c, TerScat *S, Terra *T) {   /* 그 seed 로 처음부터 다시 심음 — 규칙 (높이 · 경사) 안 · 서로 겹치지 않게 (수평 반지름 × 크기) */
    scatClear(S); S->serial = 0; unsigned rs = (unsigned)S->seed * 2654435761u + 0x9e3779b9u; if (!rs) rs = 1;
    double (*pt)[3] = jb_alloc(sizeof(double) * 3 * (S->count ? S->count : 1)); int np = 0, tries = S->count * 30 + 50;
    double hr = S->rad * fmax(fabs(S->base[0]), fabs(S->base[2]));
    while (np < S->count && tries-- > 0) {
        double x = T->lo[0] + scUni(&rs) * T->ext[0], z = T->lo[2] + scUni(&rs) * T->ext[2], k = S->k0 + (S->k1 - S->k0) * scUni(&rs), y, n[3];
        if (!ter_at(T, x, z, &y, n)) continue;
        double sl = acos(fmin(1, fmax(-1, n[1]))) * 180 / M_PI; if (y < S->h0 || y > S->h1 || sl < S->s0 || sl > S->s1) continue;
        if (scatInClr(S->ter, x, z, k * hr * 0.5) || (T->hole && terHoleAt(T, x, z))) continue;   /* 공터 (가지가 반쯤 걸치는 것까지 비움) */
        int ok = 1; for (int i = 0; i < np && ok; i++) { double dx = pt[i][0] - x, dz = pt[i][1] - z, m = (pt[i][2] + k) * hr * 0.9; if (dx * dx + dz * dz < m * m) ok = 0; }
        if (!ok) continue;
        pt[np][0] = x; pt[np][1] = z; pt[np][2] = k; np++;
    }
    for (int i = 0; i < np; i++) scatPut(c, S, T, pt[i][0], pt[i][1], pt[i][2], &rs);
    free(pt); S->rs = rs ^ 0x5bd1e995u; redraw();
}
static void scatModel(Node *c, Node *an, TerScat *S, char *mn) {   /* 모델 (기본 · 3D 모델 id · 모델 파일) 을 읽어 S 에 · mn 은 여기서 free */
        Obj *t = obj_get(jb_in(mn));   /* id 는 jb_in 으로 (OIDX 는 같은 포인터로 찾음) — setMesh · setCube 등 직접 만든 모델도 본으로 */
        if (t && t->kind == OK_F3D && t->m3) t = obj_get(t->m3->owner);
        S->tmpl = NULL; S->builtin = 0; S->base[0] = S->base[1] = S->base[2] = 1;
        if (t && t->kind == OK_M3D && t->m3 && t->m3->model && !t->ter && !t->gas && t->m3->model->nv) { S->md = t->m3->model; S->tmpl = t->id; S->base[0] = t->scale[0]; S->base[1] = t->scale[1]; S->base[2] = t->m3->sz; }
        else if ((S->md = m3_builtin(mn))) S->builtin = 1;
        else {
            const char *path = hm_get(&imgAlias, jb_in(mn)); if (!path) { const char *q = mn; while (q[0] == '.' && q[1] == '/') q += 2; path = jb_in(q); }
            extern int jb_is_obj(const char *);
            if (!jb_is_obj(path)) { char m[200]; snprintf(m, sizeof m, "%s", mn); free(mn); RT(an, "'%s' 은(는) 기본 모델 (\"pine\" · \"oak\" · \"bush\" · \"rock\" · \"realoak\" · \"realbirch\" · \"realpine\" · \"realbush\") · 3D 모델 id · 모델 파일 (.obj · .gltf · .glb · .stl · .ply) 이 아닙니다", m); }
            S->md = modelFile(c, an, path); mn = (free(mn), jb_strdup(path));
        }
        S->mname = jb_in(mn); free(mn); scatLod(S);
        S->ymin = 1e300; S->ymax = -1e300; S->rad = 0;
        for (int i = 0; i < S->md->nv; i++) { double *v = S->md->v[i]; S->ymin = fmin(S->ymin, v[1]); S->ymax = fmax(S->ymax, v[1]); S->rad = fmax(S->rad, sqrt(v[0] * v[0] + v[2] * v[2])); }
        if (!(S->ymax >= S->ymin)) { S->ymin = S->ymax = 0; }
}
/* ---- 식물 — tra.setPoliage("id", "모델", [최소, 최대 크기], 콜라이더 0 ~ 4, 최대 경사) 로 종류를 정하고
 *   tra.setPoliagePoint([x, z], 평균 개수, 반지름, "id") 로 그 둘레에 심음 (지형 상관없이 · 그 자리를 덮는 지형마다 흩뿌리기 종류 "id")
 *   평균 개수 = 절댓값 · 정수 부분 + 남은 몫의 확률로 하나 더 · 반지름 안 고르게 · 서로 겹치지 않게 · 경사 · 공터 · 동굴 구멍은 건너뜀 */
typedef struct { const char *id; char *mn; double k0, k1, smax; int col; } PolDef;
static PolDef *POL; static int nPOL; static unsigned POL_RS = 0x2545f491u;
static PolDef *polOf(const char *id) { for (int i = 0; i < nPOL; i++) if (POL[i].id == id) return &POL[i]; return NULL; }
static int polCall(Node *c, Env *env, const char *n) {
    if (IS("setPoliage")) {
        char *id = strArg(c->args.v[0], env), *mn = strArg(c->args.v[1], env); double kr[2]; mat12(c->args.v[2], env, kr); double col = numArg(c->args.v[3], env), sm = numArg(c->args.v[4], env);
        if (!*id || strchr(id, ' ') || strchr(id, '<') || strchr(id, '>')) { free(id); free(mn); RT(c->args.v[0], "식물 id 는 빈칸 · < > 없이 씁니다 (예: \"pine\")"); }
        for (int a = 0; a < 2; a++) if (!(kr[a] > 0)) { free(id); free(mn); RT(c->args.v[2], "크기 배율은 0 보다 큽니다 (받은 값: %g)", kr[a]); }
        if (!(col >= 0 && col <= 4 && col == floor(col))) { free(id); free(mn); RT(c->args.v[3], "콜라이더 종류는 0 ~ 4 입니다 (0 없음 · 1 단순화 · 2 약한 단순화 · 3 사실화 · 4 극사실화 · 받은 값: %g)", col); }
        if (!(sm >= 0 && sm <= 90)) { free(id); free(mn); RT(c->args.v[4], "최대 경사는 0 ~ 90 (도) 입니다 (받은 값: %g)", sm); }
        TerScat tmp = {0}; scatModel(c, c->args.v[1], &tmp, jb_strdup(mn));   /* 모델이 맞는지 먼저 봄 (틀리면 여기서 오류) */
        const char *in = jb_in(id); free(id); PolDef *P = polOf(in);
        if (!P) { POL = jb_realloc(POL, sizeof(PolDef) * (nPOL + 1)); P = &POL[nPOL++]; memset(P, 0, sizeof *P); P->id = in; }
        free(P->mn); P->mn = mn; P->k0 = fmin(kr[0], kr[1]); P->k1 = fmax(kr[0], kr[1]); P->col = (int)col; P->smax = sm;
        for (int i = 0; i < nTSC; i++) if (TSC[i]->kind == in) { TerScat *S = TSC[i];   /* 이미 심은 것: 콜라이더 · 모델은 새로 심는 것부터 */
            S->col = P->col; for (int j = 0; j < S->n; j++) { Obj *o = obj_get(S->ids[j]); if (o && o->m3) gfx_poly_set(o, S->col); } scatModel(c, c->args.v[1], S, jb_strdup(mn)); S->k0 = P->k0; S->k1 = P->k1; S->s1 = P->smax; }
        return S_OK;
    }
    double xz[2]; mat12(c->args.v[0], env, xz); double av = fabs(numArg(c->args.v[1], env)), r = numArg(c->args.v[2], env); char *id = strArg(c->args.v[3], env);
    const char *in = jb_in(id); PolDef *P = polOf(in);
    if (!P) { char m[200]; snprintf(m, sizeof m, "%s", id); free(id); RT(c->args.v[3], "식물 '%s' 이(가) 없습니다 (tra.setPoliage 로 먼저)", m); }
    free(id);
    if (!isfinite(av) || av > 5000) RT(c->args.v[1], "평균 개수는 0 ~ 5000 입니다 (받은 값: %g)", av);
    if (!(r >= 0)) RT(c->args.v[2], "반지름은 0 이상입니다 (받은 값: %g)", r);
    unsigned rs = POL_RS; int cnt = (int)floor(av); if (scUni(&rs) < av - floor(av)) cnt++;
    for (int q = 0, tries = cnt * 20 + 10; q < cnt && tries-- > 0; ) {
        double a = scUni(&rs) * 2 * M_PI, d = r * sqrt(scUni(&rs)), x = xz[0] + cos(a) * d, z = xz[1] + sin(a) * d, k = P->k0 + (P->k1 - P->k0) * scUni(&rs), y, nn[3];
        Terra *T = NULL; for (int t = 0; t < nTERS && !T; t++) if (ter_at(TERS[t], x, z, &y, nn)) T = TERS[t];
        if (!T) continue;
        if (acos(fmin(1, fmax(-1, nn[1]))) * 180 / M_PI > P->smax || (T->hole && terHoleAt(T, x, z))) continue;
        TerScat *S = scatOf(T->id, in);
        if (!S) { S = jb_calloc(sizeof(TerScat)); S->ter = T->id; S->kind = in; S->h0 = -1e300; S->h1 = 1e300; S->s0 = 0; S->s1 = P->smax; S->k0 = P->k0; S->k1 = P->k1; S->col = P->col;
            TSC = jb_realloc(TSC, sizeof(TerScat *) * (nTSC + 1)); TSC[nTSC++] = S; scatModel(c, c->args.v[3], S, jb_strdup(P->mn)); }
        double hr = S->rad * fmax(fabs(S->base[0]), fabs(S->base[2]));
        if (scatInClr(T->id, x, z, k * hr * 0.5)) continue;
        int ok = 1; for (int i = 0; i < S->n && ok; i++) { Obj *o = obj_get(S->ids[i]); if (!o || !o->m3) continue; double dx = o->pos[0] - x, dz = o->m3->z - z, m = (fabs(o->scale[0]) / fmax(1e-9, fabs(S->base[0])) + k) * hr * 0.45; if (dx * dx + dz * dz < m * m) ok = 0; }
        if (!ok) continue;
        scatPut(c, S, T, x, z, k, &rs); q++;
    }
    POL_RS = rs ? rs : 1; redraw(); return S_OK;
}
static int scatCall(Node *c, Env *env, const char *n, Terra *T) {
    if (IS("polyBrush")) {   /* tra.polyBrush("지형", "오브젝트", "cut | fill | seat | stamp | set", [폭, 값], 부드러움, "곡선") — 오브젝트 모양으로 깎기 */
        char *oid = strArg(c->args.v[1], env), *ty = strArg(c->args.v[2], env), *es = strArg(c->args.v[5], env); const char *ID = jb_in(oid); free(oid);
        static const char *TY[] = {"cut", "fill", "seat", "stamp", "set"}, *EA[] = {"linear", "smooth", "in", "out", "round"}; int t = -1, ea = -1;
        for (int k = 0; k < 5; k++) if (!strcmp(ty, TY[k])) t = k; for (int k = 0; k < 5; k++) if (!strcmp(es, EA[k])) ea = k;
        if (t < 0) { RT(c->args.v[2], "종류는 \"cut\" (파기) · \"fill\" (쌓기) · \"seat\" (앉히기) · \"stamp\" (찍기) · \"set\" (맞추기) 중 하나입니다 (받은 값: \"%s\")", ty); }
        if (ea < 0) { RT(c->args.v[5], "곡선은 \"linear\" · \"smooth\" · \"in\" · \"out\" · \"round\" 중 하나입니다 (받은 값: \"%s\")", es); }
        free(ty); free(es);
        double pv[2]; mat12(c->args.v[3], env, pv); double sf = numArg(c->args.v[4], env);
        if (!(pv[0] >= 0 && pv[0] <= 10000)) RT(c->args.v[3], "[폭, 값] 의 폭은 0 이상입니다 (받은 값: %g)", pv[0]);
        if (!isfinite(pv[1])) RT(c->args.v[3], "[폭, 값] 의 값이 숫자가 아닙니다");
        if (!(sf >= 0 && sf <= 1)) RT(c->args.v[4], "부드러움은 0 (직각) ~ 1 (부드러움) 입니다 (받은 값: %g)", sf);
        Obj *o = obj_get(ID); if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->model) RT(c->args.v[1], "'%s' 은(는) obJector 3D 오브젝트가 아닙니다", ID);
        M3 *m = o->m3; JPoly *P = jp_new_mesh(m->model); if (!P || P->nt <= 0) { jp_free(P); RT(c->args.v[1], "'%s' 에 삼각형이 없습니다", ID); }
        double pos[3] = {o->pos[0], o->pos[1], m->z}, sc[3] = {o->scale[0], o->scale[1], m->sz}; jp_update(P, pos, m->rot, sc);
        /* 흩뿌린 것: 바뀌기 전 땅 높이를 기억 → 발자국 안은 지움 · 밖은 땅을 따라 옮김 */
        double bx0 = 1e300, bx1 = -1e300, bz0 = 1e300, bz1 = -1e300; for (int k = 0; k < P->nt; k++) for (int e = 0; e < 3; e++) { bx0 = fmin(bx0, P->t[k][3 * e]); bx1 = fmax(bx1, P->t[k][3 * e]); bz0 = fmin(bz0, P->t[k][3 * e + 2]); bz1 = fmax(bz1, P->t[k][3 * e + 2]); }
        double reach = pv[0] + 3 * fmax(T->dx, T->dz); int nS = 0, capS = 0; Obj **SO = NULL; double *SY = NULL;
        for (int s = 0; s < nTSC; s++) { TerScat *S = TSC[s]; if (S->ter != T->id) continue;
            for (int i = 0; i < S->n; i++) { Obj *so = obj_get(S->ids[i]); if (!so || !so->m3) continue; double x = so->pos[0], z = so->m3->z;
                if (x < bx0 - reach || x > bx1 + reach || z < bz0 - reach || z > bz1 + reach) continue;
                if (nS == capS) { capS = capS ? capS * 2 : 64; SO = jb_realloc(SO, capS * sizeof *SO); SY = jb_realloc(SY, capS * sizeof *SY); }
                double y = 0, nn[3]; ter_at(T, x, z, &y, nn); SO[nS] = so; SY[nS++] = y; } }
        int box[4]; unsigned char *mk = NULL; ter_poly_brush(T, (const double (*)[9])P->t, P->nt, t, pv[0], pv[1], sf, ea, box, &mk); jp_free(P); gfx_cave_terchanged(T, c);
        int W = box[2] - box[0] + 1;
        for (int i = 0; i < nS; i++) { Obj *so = SO[i]; double x = so->pos[0], z = so->m3->z, y = 0, nn[3];
            int gi = (int)floor((x - T->lo[0]) / T->dx + 0.5) - box[0], gj = (int)floor((z - T->lo[2]) / T->dz + 0.5) - box[1];
            if (t != 3 && mk && gi >= 0 && gj >= 0 && gi < W && gj <= box[3] - box[1] && mk[(size_t)gj * W + gi]) { so->pos[0] = -1e7; continue; }   /* 발자국 안 → 아래에서 지움 */
            ter_at(T, x, z, &y, nn); if (fabs(y - SY[i]) > 1e-9) { double np[3] = {x, so->pos[1] + y - SY[i], z}; m3Set(so, 0, np); } }
        for (int s = 0; s < nTSC; s++) { TerScat *S = TSC[s]; if (S->ter != T->id) continue; int w = 0;
            for (int i = 0; i < S->n; i++) { Obj *so = obj_get(S->ids[i]); if (so && so->pos[0] == -1e7) { scatDelObj(S->ids[i]); continue; } S->ids[w++] = S->ids[i]; } S->n = w; }
        free(SO); free(SY); redraw(); return S_OK;
    }
    const char *ter = T->id;
    if (IS("clearArea")) {   /* 공터: 그 안의 흩뿌린 것 (모든 종류) 을 지우고 풀을 없앰 · 뒤에 다시 심어도 비워 둠 */
        double xz[2]; mat12(c->args.v[1], env, xz); double r = numArg(c->args.v[2], env);
        if (!(r > 0)) RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        TCL = jb_realloc(TCL, sizeof(TerClr) * (nTCL + 1)); TCL[nTCL++] = (TerClr){ter, xz[0], xz[1], r};
        for (int s = 0; s < nTSC; s++) { TerScat *S = TSC[s]; if (S->ter != ter) continue; int w = 0;
            for (int i = 0; i < S->n; i++) { Obj *o = obj_get(S->ids[i]); double reach = o && o->m3 ? S->rad * fabs(o->scale[0]) * 0.5 : 0;
                if (o && o->m3 && scatInClr(ter, o->pos[0], o->m3->z, reach)) scatDelObj(S->ids[i]); else S->ids[w++] = S->ids[i]; }
            S->n = w; }
        ter_grass_clear(T, xz[0], xz[1], r); T->gver++; redraw(); return S_OK;
    }
    if (IS("addScatter")) {
        char *kind = strArg(c->args.v[1], env), *mn = strArg(c->args.v[2], env); double cnt = numArg(c->args.v[3], env), seed = numArg(c->args.v[4], env);
        if (!*kind || strchr(kind, ' ') || strchr(kind, '<') || strchr(kind, '>')) { free(kind); free(mn); RT(c->args.v[1], "종류 이름은 빈칸 · < > 없이 씁니다 (예: \"tree\")"); }
        if (!(cnt >= 0 && cnt <= 5000)) { free(kind); free(mn); RT(c->args.v[3], "개수는 0 ~ 5000 입니다 (받은 값: %g)", cnt); }
        const char *kin = jb_in(kind); free(kind);
        TerScat *S = scatOf(ter, kin);
        if (!S) { S = jb_calloc(sizeof(TerScat)); S->ter = ter; S->kind = kin; S->h0 = -1e300; S->h1 = 1e300; S->s0 = 0; S->s1 = 35; S->k0 = 0.8; S->k1 = 1.2; S->col = 1; TSC = jb_realloc(TSC, sizeof(TerScat *) * (nTSC + 1)); TSC[nTSC++] = S; }
        scatModel(c, c->args.v[2], S, mn);
        S->count = (int)cnt; S->seed = (int)seed; scatPlace(c, S, T); return S_OK;
    }
    char *kind = strArg(c->args.v[1], env); TerScat *S = scatOf(ter, jb_in(kind));
    if (!S) { char m[200]; snprintf(m, sizeof m, "%s", kind); free(kind); RT(c->args.v[1], "지형 '%s' 에 흩뿌린 '%s' 이(가) 없습니다 (tra.addScatter 로 먼저)", ter, m); }
    free(kind);
    if (IS("setScatterRule")) {
        double hr[2], sr[2], kr[2]; mat12(c->args.v[2], env, hr); mat12(c->args.v[3], env, sr); mat12(c->args.v[4], env, kr);
        for (int a = 0; a < 2; a++) if (!(sr[a] >= 0 && sr[a] <= 90)) RT(c->args.v[3], "경사는 0 ~ 90 (도) 입니다 (받은 값: %g)", sr[a]);
        for (int a = 0; a < 2; a++) if (!(kr[a] > 0)) RT(c->args.v[4], "크기 배율은 0 보다 큽니다 (받은 값: %g)", kr[a]);
        S->h0 = fmin(hr[0], hr[1]); S->h1 = fmax(hr[0], hr[1]); S->s0 = fmin(sr[0], sr[1]); S->s1 = fmax(sr[0], sr[1]); S->k0 = fmin(kr[0], kr[1]); S->k1 = fmax(kr[0], kr[1]);
        scatPlace(c, S, T); return S_OK;
    }
    if (IS("setScatterCollider")) {
        double ty = numArg(c->args.v[2], env); if (!(ty >= 0 && ty <= 4 && ty == floor(ty))) RT(c->args.v[2], "콜라이더 종류는 0 ~ 4 입니다 (0 없음 · 1 단순화 · 2 약한 단순화 · 3 사실화 · 4 극사실화 · 받은 값: %g)", ty);
        S->col = (int)ty; for (int i = 0; i < S->n; i++) { Obj *o = obj_get(S->ids[i]); if (o && o->m3) gfx_poly_set(o, S->col); }
        return S_OK;
    }
    if (IS("plant")) {
        double xz[2]; mat12(c->args.v[2], env, xz);
        if (xz[0] < T->lo[0] || xz[0] > T->lo[0] + T->ext[0] || xz[1] < T->lo[2] || xz[1] > T->lo[2] + T->ext[2]) RT(c->args.v[2], "[%g, %g] 은(는) 지형 '%s' 밖입니다", xz[0], xz[1], ter);
        unsigned rs = S->rs ? S->rs : 1; scatPut(c, S, T, xz[0], xz[1], S->k0 + (S->k1 - S->k0) * scUni(&rs), &rs); S->rs = rs; redraw(); return S_OK;
    }
    if (IS("clearScatter")) { scatClear(S); redraw(); return S_OK; }
    return -1;
}
/* ---- Terra 동굴 — tra.addCave · caveTunnel · caveRoom · cavePiece · caveCarve · setCaveTexture · loadCave · caveAt
 *   조각마다 3D 모델 오브젝트 "<동굴>_<i>_<j>_<k>" (음수는 m) · 면 = 벽 · 바닥 · 천장 (_1 · _2 · _3) · jook 폴리곤 몸 (삼각형 그대로 · 움직이지 않음) */
static int terHoleAt(const Terra *T, double x, double z) {
    if (!T->hole) return 0; double fx = (x - T->lo[0]) / T->dx, fz = (z - T->lo[2]) / T->dz; if (!(fx >= 0 && fz >= 0)) return 0;
    int i = (int)fx, j = (int)fz; if (i >= T->nx - 1 || j >= T->nz - 1) return 0; return T->hole[(size_t)j * (T->nx - 1) + i];
}
static const char *caveOid(Cave *C, CaveCh *h) {
    if (!h->oid) { char b[300], n[3][16]; int v[3] = {h->ci, h->cj, h->ck}; for (int a = 0; a < 3; a++) snprintf(n[a], 16, v[a] < 0 ? "m%d" : "%d", v[a] < 0 ? -v[a] : v[a]);
        snprintf(b, sizeof b, "%s_%s_%s_%s", C->id, n[0], n[1], n[2]); h->oid = jb_in(b); }
    return h->oid;
}
static void caveTex(Cave *C, Obj *o, Node *c) {
    for (int k = 0; k < 3 && k < o->m3->nf; k++) { Obj *f = obj_get(o->m3->fids[k]); if (!f || f->kind != OK_F3D) continue;
        if (!C->tex[k] || !*C->tex[k]) { f->hasTex = 0; continue; }
        ImgE *e = imgOf(C->tex[k], c); f->hasTex = 1; f->tex.ref = e->img; f->tex.path = C->tex[k]; f->tex.tid = NULL; f->tex.x1 = 0; f->tex.y1 = 0; f->tex.x2 = e->w; f->tex.y2 = e->h; }
}
static void caveSync(Cave *C, Node *c, int all) {   /* 바뀐 조각: 구멍 → 하늘빛 → 메쉬 · 몸 · 텍스쳐 → 남은 조각의 하늘빛 · 구멍 칸의 풀 · 흩뿌린 것 */
    Terra *T = C->T; if (all) for (int m = 0; m < C->nch; m++) C->ch[m]->dirty = 1;
    int nh = T ? cave_holes(T) : 0; cave_light(C);
    for (int m = 0; m < C->nch; m++) { CaveCh *h = C->ch[m]; const char *id = caveOid(C, h); Obj *o = obj_get(id);
        if (!h->dirty) { if (o && o->m3 && o->m3->model && o->m3->model->sky) { double org[3] = {o->pos[0], o->pos[1], o->m3->z}; cave_sky_mesh(C, o->m3->model, org); o->m3->model->cvsky = h->skymax / 255.0f; } continue; }
        h->dirty = 0; double org[3]; Model3 *md = cave_mesh(C, h, org);
        if (!md) { if (o) scatDelObj(id); continue; }
        md->cvsky = h->skymax / 255.0f;
        double one[3] = {1, 1, 1}; o = modelPut(id, md, org, one, "#ffffff", c); o->m3->smo = 1; o->m3->banch = 1;
        caveTex(C, o, c); gfx_poly_set(o, 4);
    }
    if (T && nh) {   /* 입구: 풀 없앰 · 그 칸의 흩뿌린 것 지움 */
        if (!T->gsc) { size_t n = (size_t)T->nx * T->nz; T->gsc = jb_alloc(n * sizeof(float)); for (size_t q = 0; q < n; q++) T->gsc[q] = 1; }
        for (int j = 0; j < T->nz - 1; j++) for (int i = 0; i < T->nx - 1; i++) if (T->hole[(size_t)j * (T->nx - 1) + i]) { T->gsc[(size_t)j * T->nx + i] = T->gsc[(size_t)j * T->nx + i + 1] = T->gsc[(size_t)(j + 1) * T->nx + i] = T->gsc[(size_t)(j + 1) * T->nx + i + 1] = 0; }
        T->gver++;
        for (int s = 0; s < nTSC; s++) { TerScat *S = TSC[s]; if (S->ter != T->id) continue; int w = 0;
            for (int i = 0; i < S->n; i++) { Obj *o = obj_get(S->ids[i]); if (o && o->m3 && terHoleAt(T, o->pos[0], o->m3->z)) scatDelObj(S->ids[i]); else S->ids[w++] = S->ids[i]; }
            S->n = w; }
    }
    redraw();
}
typedef struct { double c[3], r; } CBall;
static double sdBall(const void *u, const double *p) { const CBall *B = u; double d[3] = {p[0] - B->c[0], p[1] - B->c[1], p[2] - B->c[2]}; return B->r - sqrt(dot3g(d, d)); }
void gfx_cave_brush(const double *p, double r, int fill) {   /* Emulator 붓 — 그 자리 (지형 안) 의 동굴에 공 모양으로 파기 · 메우기 */
    Cave *C = NULL; for (int n = 0; n < nCAVES; n++) { Cave *K = CAVES[n];
        if (K->solid) { if (cave_base(K, p[0], p[1], p[2]) > -r) { C = K; break; } continue; }   /* 바위 덩어리: 상자 둘레 안 */
        if (!K->T || !K->T->o || K->T->o->dead) continue; Terra *T = K->T;
        if (p[0] >= T->lo[0] && p[0] <= T->lo[0] + T->ext[0] && p[2] >= T->lo[2] && p[2] <= T->lo[2] + T->ext[2]) { C = K; break; } }
    if (!C) return; CBall B = {{p[0], p[1], p[2]}, r}; double lo[3] = {p[0] - r, p[1] - r, p[2] - r}, hi[3] = {p[0] + r, p[1] + r, p[2] + r};
    cave_apply(C, lo, hi, sdBall, &B, fill, 0.35, r, 0); caveSync(C, NULL, 0);
}
void gfx_cave_terchanged(Terra *T, Node *c) { for (int n = 0; n < nCAVES; n++) if (CAVES[n]->T == T && CAVES[n]->nch) caveSync(CAVES[n], c, 1); }   /* 지형 높이가 바뀌면 동굴 메쉬 다시 */
/* 모양들 (안 = 양수) */
typedef struct { double *p; int n; double r; } CTun;
static double sdTun(const void *u, const double *p) {
    const CTun *t = u; double best = -1e9;
    for (int s = 0; s + 1 < (t->n > 1 ? t->n : 2); s++) {
        const double *a = t->p + 3 * s, *b = t->n > 1 ? t->p + 3 * (s + 1) : a; double ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, ap[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]}, L = dot3g(ab, ab);
        double k = L > 1e-12 ? fmax(0, fmin(1, dot3g(ap, ab) / L)) : 0, q[3] = {a[0] + ab[0] * k, a[1] + ab[1] * k, a[2] + ab[2] * k}, d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]};
        double s1 = fmin(t->r - sqrt(dot3g(d, d)), p[1] - (q[1] - 0.7 * t->r));   /* 바닥은 평평하게 (반지름의 0.7 아래) */
        if (s1 > best) best = s1;
    }
    return best;
}
typedef struct { double c[3], r[3]; } CRoom;
static double sdRoom(const void *u, const double *p) {
    const CRoom *R = u; double q[3]; for (int a = 0; a < 3; a++) q[a] = (p[a] - R->c[a]) / R->r[a];
    double s = (1 - sqrt(dot3g(q, q))) * fmin(R->r[0], fmin(R->r[1], R->r[2])); return fmin(s, p[1] - (R->c[1] - 0.75 * R->r[1]));
}
typedef struct { int kind; double c[3], h[3], cy, sy; } CPiece;   /* kind: 0 room 1 hall 2 tunnel 3 shaft 4 ramp 5 dome 6 pillar 7 box */
static double sdPiece(const void *u, const double *p) {
    const CPiece *P = u; double dx = p[0] - P->c[0], dz = p[2] - P->c[2], x = dx * P->cy - dz * P->sy, z = dx * P->sy + dz * P->cy, y = p[1] - P->c[1];
    double hw = P->h[0], hh = P->h[1], hd = P->h[2], mn = fmin(hw, fmin(hh, hd));
    switch (P->kind) {
    case 0: { double q[3] = {x / hw, y / hh, z / hd}; return fmin((1 - sqrt(dot3g(q, q))) * mn, y + 0.75 * hh); }
    case 1: { double L = pow(pow(fabs(x / hw), 4) + pow(fabs(y / hh), 4) + pow(fabs(z / hd), 4), 0.25); return fmin((1 - L) * mn, y + 0.8 * hh); }
    case 2: { double m = fmin(hw, hh), zz = fmax(fabs(z) - (hd - m), 0), q[3] = {x / hw, y / hh, zz / m}; return fmin((1 - sqrt(dot3g(q, q))) * m, y + 0.7 * hh); }
    case 3: case 6: { double q = sqrt((x / hw) * (x / hw) + (z / hd) * (z / hd)); return fmin((1 - q) * fmin(hw, hd), hh - fabs(y)); }
    case 4: { double cl = hw; return fmin(fmin(hw - fabs(x), hd - fabs(z)), cl - fabs(y - z * hh / hd)); }
    case 5: { double q[3] = {x / hw, y / hh, z / hd}; return fmin((1 - sqrt(dot3g(q, q))) * mn, y); }
    default: return fmin(hw - fabs(x), fmin(hh - fabs(y), hd - fabs(z)));
    }
}
typedef struct { const double (*t)[9]; int nt; float (*bb)[6]; double band; } CMesh;
static double triDist(const double *p, const double *t) {   /* 점 – 삼각형 거리 (Ericson) */
    const double *a = t, *b = t + 3, *c = t + 6; double ab[3], ac[3], ap[3], q[3];
    for (int k = 0; k < 3; k++) { ab[k] = b[k] - a[k]; ac[k] = c[k] - a[k]; ap[k] = p[k] - a[k]; }
    double d1 = dot3g(ab, ap), d2 = dot3g(ac, ap);
    if (d1 <= 0 && d2 <= 0) memcpy(q, a, sizeof q);
    else { double bp[3] = {p[0] - b[0], p[1] - b[1], p[2] - b[2]}, d3 = dot3g(ab, bp), d4 = dot3g(ac, bp);
        if (d3 >= 0 && d4 <= d3) memcpy(q, b, sizeof q);
        else { double vc = d1 * d4 - d3 * d2;
            if (vc <= 0 && d1 >= 0 && d3 <= 0) { double v = d1 / (d1 - d3); for (int k = 0; k < 3; k++) q[k] = a[k] + v * ab[k]; }
            else { double cp[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]}, d5 = dot3g(ab, cp), d6 = dot3g(ac, cp);
                if (d6 >= 0 && d5 <= d6) memcpy(q, c, sizeof q);
                else { double vb = d5 * d2 - d1 * d6;
                    if (vb <= 0 && d2 >= 0 && d6 <= 0) { double w = d2 / (d2 - d6); for (int k = 0; k < 3; k++) q[k] = a[k] + w * ac[k]; }
                    else { double va = d3 * d6 - d5 * d4;
                        if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { double w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); for (int k = 0; k < 3; k++) q[k] = b[k] + w * (c[k] - b[k]); }
                        else { double den = 1 / (va + vb + vc), v = vb * den, w = vc * den; for (int k = 0; k < 3; k++) q[k] = a[k] + ab[k] * v + ac[k] * w; } } } } } }
    double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}; return sqrt(dot3g(d, d));
}
static double sdMesh(const void *u, const double *p) {
    const CMesh *M = u; int cross = 0; double dmin = M->band;
    for (int k = 0; k < M->nt; k++) { const float *b = M->bb[k]; const double *t = M->t[k];
        if (p[0] >= b[0] && p[0] <= b[3] && p[2] >= b[2] && p[2] <= b[5] && p[1] < b[4]) {   /* 위로 쏜 선이 삼각형을 지나는지 (xz 안 · 높이 위) */
            double x0 = t[0], z0 = t[2], x1 = t[3], z1 = t[5], x2 = t[6], z2 = t[8], den = (z1 - z2) * (x0 - x2) + (x2 - x1) * (z0 - z2);
            if (fabs(den) > 1e-15) { double l0 = ((z1 - z2) * (p[0] - x2) + (x2 - x1) * (p[2] - z2)) / den, l1 = ((z2 - z0) * (p[0] - x2) + (x0 - x2) * (p[2] - z2)) / den, l2 = 1 - l0 - l1;
                if (l0 >= 0 && l1 >= 0 && l2 > 0 && l0 * t[1] + l1 * t[4] + l2 * t[7] > p[1]) cross++; } }
        if (p[0] < b[0] - dmin || p[0] > b[3] + dmin || p[1] < b[1] - dmin || p[1] > b[4] + dmin || p[2] < b[2] - dmin || p[2] > b[5] + dmin) continue;
        double d = triDist(p, t); if (d < dmin) dmin = d;
    }
    return cross & 1 ? dmin : -dmin;
}
typedef struct { double b[3], L, r; int dir; } CCone;   /* 종유석 (dir −1: 밑동 b 에서 아래로 L) · 석순 (dir +1: 위로) */
static double sdCone(const void *u, const double *p) {
    const CCone *K = u; double t = (p[1] - K->b[1]) * K->dir, dx = p[0] - K->b[0], dz = p[2] - K->b[2], d = sqrt(dx * dx + dz * dz);
    double f = 1 - t / K->L; if (f < 0) f = 0; if (f > 1) f = 1; double r = K->r * pow(f, 0.75);   /* 밑동은 굵고 끝은 뾰족 */
    return fmin(r - d, fmin(K->L - t, t + 2 * K->r));   /* 밑동 쪽은 바위 속으로 2 반지름 */
}
typedef struct { char *path; unsigned char *b; size_t n; } CaveMem;   /* saveCave 로 쓴 파일 (같은 실행에서 loadCave 가 바로 읽게) */
static CaveMem *CMEM; static int nCMEM;
static void caveMemPut(const char *path, unsigned char *b, size_t n) {
    for (int i = 0; i < nCMEM; i++) if (!strcmp(CMEM[i].path, path)) { free(CMEM[i].b); CMEM[i].b = b; CMEM[i].n = n; return; }
    CMEM = jb_realloc(CMEM, sizeof(CaveMem) * (nCMEM + 1)); CMEM[nCMEM].path = jb_strdup(path); CMEM[nCMEM].b = b; CMEM[nCMEM].n = n; nCMEM++;
}
static const unsigned char *caveMemGet(const char *raw, const char *from, size_t *n) {
    char *p = path_resolve(raw, from); if (!p) return NULL;
    for (int i = 0; i < nCMEM; i++) if (!strcmp(CMEM[i].path, p)) { free(p); *n = CMEM[i].n; return CMEM[i].b; }
    free(p); return NULL;
}
static double caveRnd(unsigned *st);
static Cave *caveArg(Node *c, Env *env) {
    char *id = strArg(c->args.v[0], env); const char *in = jb_in(id); free(id); Cave *C = cave_of(in);
    if (!C || (C->T ? !C->T->o || C->T->o->dead : !C->solid)) RT(c->args.v[0], "동굴 '%s' 이(가) 없습니다 (tra.addCave(\"지형\", \"%s\", 칸 크기) · tra.addRockCave 로 먼저 만드십시오)", in, in);
    return C;
}
static void caveBig(Node *c, Cave *C, const double *lo, const double *hi) {
    double v = 1; for (int a = 0; a < 3; a++) v *= (hi[a] - lo[a]) / C->cs + 10;
    if (v > 2.5e7) RT(c, "동굴 모양이 너무 큽니다 (칸 %.0f 개 · 한 번에 2500 만 칸까지 · 칸 크기를 키우거나 나누어 파십시오)", v);
}
static double caveRnd(unsigned *st) { *st = *st * 1664525u + 1013904223u; return (*st >> 8) / 16777216.0; }   /* caveSystem 씨앗 난수 */
static int caveCall(Node *c, Env *env, const char *n) {
    if (IS("addRockCave")) {   /* tra.addRockCave("동굴", [가운데], [w, h, d], 칸 크기) — 지형 없이 순수한 바위 덩어리 (상자 안 = 바위 · 파낸 곳만 보임) */
        char *ci = strArg(c->args.v[0], env); const char *in = jb_in(ci); free(ci);
        if (!*in || strchr(in, '<') || strchr(in, '>') || strchr(in, ' ')) RT(c->args.v[0], "동굴 id 는 빈칸 · < > 없이 씁니다");
        double bc[3], sz[3]; mat13(c->args.v[1], env, bc); mat13(c->args.v[2], env, sz);
        for (int a = 0; a < 3; a++) if (!(sz[a] > 0)) RT(c->args.v[2], "크기 [w, h, d] 는 0 보다 큽니다");
        double cs = numArg(c->args.v[3], env); if (!(cs >= 0.1 && cs <= 8)) RT(c->args.v[3], "칸 크기는 0.1 ~ 8 (세계 단위) 입니다 (받은 값: %g)", cs);
        Cave *old = cave_of(in); Terra *oT = old ? old->T : NULL; if (old) { for (int m = 0; m < old->nch; m++) if (obj_get(caveOid(old, old->ch[m]))) scatDelObj(caveOid(old, old->ch[m])); }
        Cave *C = cave_new(in, NULL, cs); C->solid = 1; for (int a = 0; a < 3; a++) { C->bc[a] = bc[a]; C->bh[a] = sz[a] / 2; }
        for (int p = 0; p < 3; p++) { double m = fmax(1, round(C->tile[p] / cs)); C->tile[p] = m * cs; }
        if (oT) cave_holes(oT); redraw(); return S_OK;
    }
    if (IS("addCave")) {   /* tra.addCave("지형", "동굴", 칸 크기) — 같은 id 로 다시 부르면 비움 */
        char *ti = strArg(c->args.v[0], env); int rock = !*ti; Terra *T = rock ? NULL : terOf(jb_in(ti)); free(ti);   /* 지형 "" = 바위 월드 (지형 없이 어디나 바위 · 안을 파냄) */
        if (!T && !rock) RT(c->args.v[0], "지형이 없습니다 (tra.setTerrain · setTerrainNoise · setTerrainFlat 로 먼저 만드십시오 · 지형 없이 바위 월드는 \"\")");
        char *ci = strArg(c->args.v[1], env); const char *in = jb_in(ci); free(ci);
        if (!*in || strchr(in, '<') || strchr(in, '>') || strchr(in, ' ')) RT(c->args.v[1], "동굴 id 는 빈칸 · < > 없이 씁니다");
        double cs = numArg(c->args.v[2], env); if (!(cs >= 0.1 && cs <= 8)) RT(c->args.v[2], "칸 크기는 0.1 ~ 8 (세계 단위) 입니다 (받은 값: %g)", cs);
        Cave *old = cave_of(in); if (old) { for (int m = 0; m < old->nch; m++) if (obj_get(caveOid(old, old->ch[m]))) scatDelObj(caveOid(old, old->ch[m])); }
        Cave *C = cave_new(in, T, cs); if (rock) C->solid = 2; for (int p = 0; p < 3; p++) { double m = fmax(1, round(C->tile[p] / cs)); C->tile[p] = m * cs; }
        if (old && old->T) cave_holes(old->T); if (T) cave_holes(T); redraw(); return S_OK;
    }
    Cave *C = caveArg(c, env);
    if (IS("caveTunnel")) {   /* ("동굴", [[x, y, z], …], 반지름, 거칠기) */
        int np; double *pts = rowsArg(c->args.v[1], env, 3, &np, "굴 길 점은 [[x, y, z], …]"); double r = numArg(c->args.v[2], env), ro = numArg(c->args.v[3], env);
        if (np < 1) { free(pts); RT(c->args.v[1], "굴 길에 점이 하나 이상 필요합니다"); }
        if (!(r > 0)) { free(pts); RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r); }
        if (!(ro >= 0 && ro <= 1)) { free(pts); RT(c->args.v[3], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", ro); }
        double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300}; for (int i = 0; i < np; i++) for (int a = 0; a < 3; a++) { lo[a] = fmin(lo[a], pts[3 * i + a] - r); hi[a] = fmax(hi[a], pts[3 * i + a] + r); }
        caveBig(c, C, lo, hi); CTun t = {pts, np, r}; cave_apply(C, lo, hi, sdTun, &t, 0, ro, r, 0); free(pts);
        caveSync(C, c, 0); return S_OK;
    }
    if (IS("caveSystem")) {   /* ("동굴", [가운데], [w, h, d], 씨앗, [큰 방 수, 갈래 수], [굴 반지름 min, max]) — 거대 동굴: 큰 방들을 구불구불한 굴로 잇고 (최소 신장 나무 + 고리 몇 개) 막다른 갈래 · 큰 방에는 돌기둥 */
        double cc[3], sz[3], nr[2], rr[2]; mat13(c->args.v[1], env, cc); mat13(c->args.v[2], env, sz); int seed = (int)numArg(c->args.v[3], env); mat12(c->args.v[4], env, nr); mat12(c->args.v[5], env, rr);
        for (int a = 0; a < 3; a++) if (!(sz[a] > 0)) RT(c->args.v[2], "크기 [w, h, d] 는 0 보다 큽니다");
        int NRm = (int)nr[0], NB = (int)nr[1]; if (NRm < 1 || NRm > 64) RT(c->args.v[4], "큰 방 수는 1 ~ 64 입니다 (받은 값: %d)", NRm); if (NB < 0 || NB > 128) RT(c->args.v[4], "갈래 수는 0 ~ 128 입니다 (받은 값: %d)", NB);
        if (!(rr[0] > 0 && rr[1] >= rr[0])) RT(c->args.v[5], "굴 반지름 [min, max] 는 0 < min ≤ max 입니다");
        if (rr[1] < C->cs * 1.5) RT(c->args.v[5], "굴 반지름이 칸 (%g) 에 비해 너무 작습니다 (칸의 1.5 배 이상)", C->cs);
        unsigned st = (unsigned)seed * 2654435761u + 12345u;
        #define RND() caveRnd(&st)
        double RC[64][3], RR[64][3];
        for (int i = 0; i < NRm; i++) { double big = rr[1] * (2.5 + 3.5 * RND());   /* 큰 방 반지름 = 굴의 2.5 ~ 6 배 */
            RR[i][0] = big * (0.8 + 0.6 * RND()); RR[i][2] = big * (0.8 + 0.6 * RND()); RR[i][1] = fmin(big * (0.45 + 0.35 * RND()), sz[1] * 0.45);
            for (int a = 0; a < 3; a++) { double m = fmin(RR[i][a], sz[a] * 0.45); RC[i][a] = cc[a] - sz[a] / 2 + m + (sz[a] - 2 * m) * RND(); }
            if (!i) memcpy(RC[0], cc, 24); }   /* 첫 큰 방 = 가운데 (입구 · 시작 자리를 놓기 쉽게) */
        if (getenv("JDH_CAVEDBG")) for (int i = 0; i < NRm; i++) fprintf(stderr, "[cave] room %d %.1f %.1f %.1f r %.1f %.1f %.1f\n", i, RC[i][0], RC[i][1], RC[i][2], RR[i][0], RR[i][1], RR[i][2]);
        double *seg = NULL; int nseg = 0, cseg = 0;   /* 굴 마디 (a xyz · b xyz · r) */
        #define SEG(A_, B_, R_) do { if (nseg == cseg) { cseg = cseg ? cseg * 2 : 256; seg = jb_realloc(seg, sizeof(double) * 7 * cseg); } double *q_ = seg + 7 * nseg++; memcpy(q_, A_, 24); memcpy(q_ + 3, B_, 24); q_[6] = R_; } while (0)
        /* 구불구불한 굴: 곧은 선에 옆으로 두 번 휜 사인 + 마디마다 조금씩 흔들림 · 반지름도 조금씩 바뀜 */
        #define WORM(A_, B_) do { double d_[3] = {B_[0] - A_[0], B_[1] - A_[1], B_[2] - A_[2]}, L_ = sqrt(dot3g(d_, d_)); double r_ = rr[0] + (rr[1] - rr[0]) * RND(); int n_ = (int)fmax(2, L_ / (1.6 * r_)); \
            double s1_[3] = {-d_[2], 0, d_[0]}, l1_ = sqrt(dot3g(s1_, s1_)); if (l1_ < 1e-9) { s1_[0] = 1; l1_ = 1; } for (int a_ = 0; a_ < 3; a_++) s1_[a_] /= l1_; \
            double am1_ = L_ * (0.08 + 0.12 * RND()) * (RND() < 0.5 ? -1 : 1), am2_ = fmin(L_ * 0.06, sz[1] * 0.1) * (RND() < 0.5 ? -1 : 1), ph_ = RND() * 3.14159; double prev_[3]; memcpy(prev_, A_, 24); \
            for (int k_ = 1; k_ <= n_; k_++) { double t_ = (double)k_ / n_, w_ = sin(3.14159 * t_), p_[3]; \
                for (int a_ = 0; a_ < 3; a_++) p_[a_] = A_[a_] + d_[a_] * t_ + s1_[a_] * am1_ * w_ * sin(3.14159 * t_ * 1.5 + ph_) + (k_ < n_ ? (RND() - 0.5) * r_ * 0.6 : 0); \
                if (k_ < n_) p_[1] += am2_ * w_; double rk_ = r_ * (0.8 + 0.4 * RND()); SEG(prev_, p_, rk_); memcpy(prev_, p_, 24); } } while (0)
        int in[64] = {0}; in[0] = 1;   /* 최소 신장 나무 (Prim) */
        for (int e = 1; e < NRm; e++) { int ba = -1, bb = -1; double bd = 1e300;
            for (int a = 0; a < NRm; a++) if (in[a]) for (int b = 0; b < NRm; b++) if (!in[b]) { double d[3] = {RC[a][0] - RC[b][0], RC[a][1] - RC[b][1], RC[a][2] - RC[b][2]}, dd = dot3g(d, d); if (dd < bd) { bd = dd; ba = a; bb = b; } }
            in[bb] = 1; WORM(RC[ba], RC[bb]); }
        for (int e = 0; e < NRm / 4; e++) { int a = (int)(RND() * NRm) % NRm, b = (int)(RND() * NRm) % NRm; if (a != b) WORM(RC[a], RC[b]); }   /* 고리 */
        for (int e = 0; e < NB; e++) { int a = (int)(RND() * NRm) % NRm; double th = RND() * 6.28318, L = rr[1] * (6 + 10 * RND()), B[3] = {RC[a][0] + cos(th) * (RR[a][0] + L), RC[a][1] + (RND() - 0.5) * sz[1] * 0.3, RC[a][2] + sin(th) * (RR[a][2] + L)};   /* 막다른 갈래 */
            for (int q = 0; q < 3; q++) B[q] = fmax(cc[q] - sz[q] / 2 + rr[1], fmin(cc[q] + sz[q] / 2 - rr[1], B[q])); WORM(RC[a], B); }
        for (int i = 0; i < nseg; i++) { double *q = seg + 7 * i, pts[6]; memcpy(pts, q, 48); double r = q[6], lo[3], hi[3];
            for (int a = 0; a < 3; a++) { lo[a] = fmin(pts[a], pts[3 + a]) - r; hi[a] = fmax(pts[a], pts[3 + a]) + r; }
            CTun t = {pts, 2, r}; cave_apply(C, lo, hi, sdTun, &t, 0, 0.4, r, r * 0.5); }
        for (int i = 0; i < NRm; i++) { CRoom R; memcpy(R.c, RC[i], 24); memcpy(R.r, RR[i], 24); double lo[3], hi[3]; cave_room_add(C, R.c, R.r); for (int a = 0; a < 3; a++) { lo[a] = R.c[a] - R.r[a]; hi[a] = R.c[a] + R.r[a]; }
            caveBig(c, C, lo, hi); cave_apply(C, lo, hi, sdRoom, &R, 0, 0.5, fmin(R.r[0], fmin(R.r[1], R.r[2])), rr[0]);
            int np = R.r[0] > 3 * rr[1] ? 1 + (int)(RND() * 3) : 0;   /* 넓은 방: 돌기둥 (종유석과 석순이 이어진 것) */
            for (int k = 0; k < np; k++) { double th = RND() * 6.28318, f = 0.3 + 0.4 * RND(), pr = rr[0] * (0.5 + 0.6 * RND());
                CPiece P = {6, {R.c[0] + cos(th) * R.r[0] * f, R.c[1], R.c[2] + sin(th) * R.r[2] * f}, {pr, R.r[1] * 1.2, pr}, 1, 0};
                double plo[3] = {P.c[0] - pr, P.c[1] - P.h[1], P.c[2] - pr}, phi[3] = {P.c[0] + pr, P.c[1] + P.h[1], P.c[2] + pr}; cave_apply(C, plo, phi, sdPiece, &P, 1, 0.3, pr, pr); } }
        #undef WORM
        #undef SEG
        #undef RND
        free(seg); caveSync(C, c, 0); return S_OK;
    }
    if (IS("caveRoom")) {   /* ("동굴", [x, y, z], [rx, ry, rz], 거칠기) — 바닥은 평평 */
        CRoom R; mat13(c->args.v[1], env, R.c); mat13(c->args.v[2], env, R.r); double ro = numArg(c->args.v[3], env);
        for (int a = 0; a < 3; a++) if (!(R.r[a] > 0)) RT(c->args.v[2], "반지름 [rx, ry, rz] 는 0 보다 큽니다");
        if (!(ro >= 0 && ro <= 1)) RT(c->args.v[3], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", ro);
        double lo[3], hi[3]; for (int a = 0; a < 3; a++) { lo[a] = R.c[a] - R.r[a]; hi[a] = R.c[a] + R.r[a]; }
        caveBig(c, C, lo, hi); cave_apply(C, lo, hi, sdRoom, &R, 0, ro, fmin(R.r[0], fmin(R.r[1], R.r[2])), 0); cave_room_add(C, R.c, R.r); caveSync(C, c, 0); return S_OK;
    }
    if (IS("cavePiece")) {   /* ("동굴", "종류", [x, y, z], [w, h, d], 돌림 y) — 미리 만든 조각 */
        static const char *K[] = {"room", "hall", "tunnel", "shaft", "ramp", "dome", "pillar", "box"};
        char *k = strArg(c->args.v[1], env); int kind = -1; for (int i = 0; i < 8; i++) if (!strcmp(k, K[i])) kind = i;
        if (kind < 0) { char m[80]; snprintf(m, sizeof m, "%s", k); free(k); RT(c->args.v[1], "조각 종류는 \"room\" · \"hall\" · \"tunnel\" · \"shaft\" · \"ramp\" · \"dome\" · \"pillar\" · \"box\" 중 하나입니다 (받은 값: \"%s\")", m); }
        free(k); CPiece P; P.kind = kind; double sz[3]; mat13(c->args.v[2], env, P.c); mat13(c->args.v[3], env, sz); double ry = numArg(c->args.v[4], env) * M_PI / 180;
        for (int a = 0; a < 3; a++) { if (!(sz[a] > 0)) RT(c->args.v[3], "크기 [w, h, d] 는 0 보다 큽니다"); P.h[a] = sz[a] / 2; }
        P.cy = cos(ry); P.sy = sin(ry);
        double R = hypot(P.h[0], P.h[2]) + (kind == 4 ? P.h[0] : 0), H = P.h[1] + (kind == 4 ? P.h[0] : 0), lo[3] = {P.c[0] - R, P.c[1] - H, P.c[2] - R}, hi[3] = {P.c[0] + R, P.c[1] + H, P.c[2] + R};
        caveBig(c, C, lo, hi); cave_apply(C, lo, hi, sdPiece, &P, kind == 6, 0, 0, 0); if (kind == 0 || kind == 1 || kind == 5) cave_room_add(C, P.c, P.h); caveSync(C, c, 0); return S_OK;
    }
    if (IS("caveCarve")) {   /* ("동굴", "오브젝트", "cut | fill", 부드러움 0 ~ 1) — obJector 오브젝트 모양으로 파기 / 메우기 (오브젝트는 그대로) */
        char *oid = strArg(c->args.v[1], env), *ty = strArg(c->args.v[2], env); const char *ID = jb_in(oid); free(oid); int fill = !strcmp(ty, "fill"), cut = !strcmp(ty, "cut"); free(ty);
        if (!fill && !cut) RT(c->args.v[2], "종류는 \"cut\" (파기) · \"fill\" (메우기) 입니다");
        double sf = numArg(c->args.v[3], env); if (!(sf >= 0 && sf <= 1)) RT(c->args.v[3], "부드러움은 0 ~ 1 입니다 (받은 값: %g)", sf);
        Obj *o = obj_get(ID); if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->model) RT(c->args.v[1], "'%s' 은(는) obJector 3D 오브젝트가 아닙니다", ID);
        M3 *m = o->m3; JPoly *P = jp_new_mesh(m->model); if (!P || P->nt <= 0) { jp_free(P); RT(c->args.v[1], "'%s' 에 삼각형이 없습니다", ID); }
        double pos[3] = {o->pos[0], o->pos[1], m->z}, sc[3] = {o->scale[0], o->scale[1], m->sz}; jp_update(P, pos, m->rot, sc);
        CMesh M = {(const double (*)[9])P->t, P->nt, jb_alloc(sizeof(float) * 6 * P->nt), 4 * C->cs + sf * 3 * C->cs};
        double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300};
        for (int k = 0; k < P->nt; k++) { for (int a = 0; a < 3; a++) { M.bb[k][a] = 1e30f; M.bb[k][a + 3] = -1e30f; }
            for (int e = 0; e < 3; e++) for (int a = 0; a < 3; a++) { double v = P->t[k][3 * e + a]; M.bb[k][a] = (float)fmin(M.bb[k][a], v); M.bb[k][a + 3] = (float)fmax(M.bb[k][a + 3], v); lo[a] = fmin(lo[a], v); hi[a] = fmax(hi[a], v); } }
        double v = (double)P->nt; for (int a = 0; a < 3; a++) v *= (hi[a] - lo[a]) / C->cs + 10;
        if (v > 4e9) { free(M.bb); jp_free(P); RT(c->args.v[1], "오브젝트가 너무 크거나 삼각형이 너무 많습니다 (칸 수 × 삼각형 수 %.0f · 40 억까지)", v); }
        caveBig(c, C, lo, hi); cave_apply(C, lo, hi, sdMesh, &M, fill, 0, 0, sf * 3 * C->cs); free(M.bb); jp_free(P);
        caveSync(C, c, 0); return S_OK;
    }
    if (IS("setCaveTexture")) {   /* ("동굴", "wall | floor | ceiling", "그림" ("" = 색만), 반복 크기) */
        char *w = strArg(c->args.v[1], env), *img = strArg(c->args.v[2], env); int p = !strcmp(w, "wall") ? 0 : !strcmp(w, "floor") ? 1 : !strcmp(w, "ceiling") ? 2 : -1; free(w);
        if (p < 0) { free(img); RT(c->args.v[1], "자리는 \"wall\" (벽) · \"floor\" (바닥) · \"ceiling\" (천장) 중 하나입니다"); }
        double tl = numArg(c->args.v[3], env); if (!(tl > 0)) { free(img); RT(c->args.v[3], "반복 크기는 0 보다 큽니다 (그림 한 장이 덮는 세계 단위 · 받은 값: %g)", tl); }
        if (*img && !proj_bytes(img, &(size_t){0})) { char m[300]; snprintf(m, sizeof m, "%s", img); free(img); RT(c->args.v[2], "그림 '%s' 을(를) 찾을 수 없습니다", m); }
        C->tex[p] = jb_in(img); free(img); C->tile[p] = fmax(1, round(tl / C->cs)) * C->cs;   /* 칸 크기의 배수 (삼각형이 그림 경계에 걸치지 않게) */
        caveSync(C, c, 1); return S_OK;
    }
    if (IS("loadCave")) {   /* ("동굴", "terrain/동굴.cave") — Emulator 「지형 저장」 · tra.saveCave 가 만든 파일 · 파일에 든 조각은 파일 값으로 */
        char *path = strArg(c->args.v[1], env); size_t len; const unsigned char *b = caveMemGet(path, c->file, &len); if (!b) b = proj_bytes(path, &len);
        if (!b) { char m[300]; snprintf(m, sizeof m, "%s", path); free(path); RT(c->args.v[1], "동굴 파일 '%s' 을(를) 찾을 수 없습니다", m); }
        free(path); if (!cave_load(C, b, len)) RT(c->args.v[1], "동굴 파일을 읽을 수 없습니다 (.cave)");
        caveSync(C, c, 1); return S_OK;
    }
    if (IS("saveCave")) {   /* ("동굴", "파일.cave", [lo x, y, z], [hi x, y, z]) — 상자와 겹치는 조각만 파일로 (나눠 저장) · 같은 실행에서 loadCave 로 다시 읽을 수 있음 */
        char *raw = strArg(c->args.v[1], env); double lo[3], hi[3]; mat13(c->args.v[2], env, lo); mat13(c->args.v[3], env, hi);
        for (int a = 0; a < 3; a++) if (lo[a] > hi[a]) { double t = lo[a]; lo[a] = hi[a]; hi[a] = t; }
        size_t len; unsigned char *b = cave_pack(C, lo, hi, &len); char *path = NULL;
        if (!jb_write_proj(raw, c->file, b, len, &path)) { free(b); char m[300]; snprintf(m, sizeof m, "%s", raw); free(raw); RT(c->args.v[1], "쓸 수 없는 경로입니다 (받은 값: \"%s\")", m); }
        caveMemPut(path, b, len); free(path); free(raw); return S_OK;
    }
    if (IS("dropCave")) {   /* ("동굴", [lo], [hi]) — 상자와 겹치는 조각을 비움 (손대지 않은 바위로 · 먼 구역 내려놓기 → 나중에 loadCave) */
        double lo[3], hi[3]; mat13(c->args.v[1], env, lo); mat13(c->args.v[2], env, hi);
        for (int a = 0; a < 3; a++) if (lo[a] > hi[a]) { double t = lo[a]; lo[a] = hi[a]; hi[a] = t; }
        for (int m = 0; m < C->nch; m++) { const char *id = caveOid(C, C->ch[m]); if (obj_get(id)) scatDelObj(id); }
        cave_drop(C, lo, hi); caveSync(C, c, 1); return S_OK;
    }
    if (IS("caveSpikes")) {   /* ("동굴", 씨앗, 개수, [길이 min, max]) — 종유석 (천장) · 석순 (바닥) · 서로 닿으면 돌기둥 · 같은 씨앗 = 같은 자리 */
        int seed = (int)numArg(c->args.v[1], env), cnt = (int)numArg(c->args.v[2], env); double Lr[2]; mat12(c->args.v[3], env, Lr);
        if (cnt < 0 || cnt > 5000) RT(c->args.v[2], "개수는 0 ~ 5000 입니다 (받은 값: %d)", cnt);
        if (!(Lr[0] > 0 && Lr[1] >= Lr[0])) RT(c->args.v[3], "길이 [min, max] 는 0 < min ≤ max 입니다");
        if (!C->nch || !cnt) return S_OK;
        unsigned st = (unsigned)seed * 2246822519u + 3266489917u; double cs = C->cs; int made = 0, tries = 0;
        double (*put)[4] = jb_alloc(sizeof(double) * 4 * (cnt * 2 + 2)); int nput = 0;
        while (made < cnt && tries < cnt * 60 + 200) { tries++;
            CaveCh *h = C->ch[(int)(caveRnd(&st) * C->nch) % C->nch];
            double p[3] = {(h->ci * 16 + caveRnd(&st) * 16) * cs, (h->cj * 16 + caveRnd(&st) * 16) * cs, (h->ck * 16 + caveRnd(&st) * 16) * cs};
            if (cave_val(C, p[0], p[1], p[2]) <= 0 || cave_den(C, cave_base(C, p[0], p[1], p[2]), cave_val(C, p[0], p[1], p[2])) > -0.5 * cs) continue;   /* 파낸 공기 안에서만 */
            double up = -1e30, dn = -1e30, lim = Lr[1] * 4 + 8 * cs; int gu = 0, gd = 0;
            for (double t = cs * 0.5; t < lim; t += cs * 0.5) { double y = p[1] + t; if (cave_den(C, cave_base(C, p[0], y, p[2]), cave_val(C, p[0], y, p[2])) > 0) { up = y; gu = 1; break; } if (cave_base(C, p[0], y, p[2]) < 0) break; }
            for (double t = cs * 0.5; t < lim; t += cs * 0.5) { double y = p[1] - t; if (cave_den(C, cave_base(C, p[0], y, p[2]), cave_val(C, p[0], y, p[2])) > 0) { dn = y; gd = 1; break; } }
            if (!gu || !gd || up - dn < Lr[0] * 1.3) continue;
            double gap = up - dn, L = Lr[0] + (Lr[1] - Lr[0]) * caveRnd(&st); L = fmin(L, gap * 0.55);
            double rb = fmax(0.9 * cs, L * (0.13 + 0.09 * caveRnd(&st))); int near = 0;
            for (int q = 0; q < nput && !near; q++) { double dx = put[q][0] - p[0], dz = put[q][2] - p[2]; if (dx * dx + dz * dz < pow((put[q][3] + rb) * 1.6, 2) && fabs(put[q][1] - up) < gap) near = 1; }
            if (near) continue;
            int both = caveRnd(&st) < 0.6; double L2 = both ? L * (0.45 + 0.45 * caveRnd(&st)) : 0;
            if (both && L + L2 > gap - cs) { L = gap * 0.6; L2 = gap * 0.6; }   /* 닿음 = 돌기둥 */
            CCone K = {{p[0], up, p[2]}, L, rb, -1}; double lo[3] = {p[0] - rb, up - L, p[2] - rb}, hi[3] = {p[0] + rb, up + rb * 2, p[2] + rb};
            cave_apply(C, lo, hi, sdCone, &K, 1, 0.25, rb, 0);
            if (both) { CCone G = {{p[0], dn, p[2]}, L2, rb * 1.25, 1}; double l2[3] = {p[0] - rb * 1.25, dn - rb * 2, p[2] - rb * 1.25}, h2[3] = {p[0] + rb * 1.25, dn + L2, p[2] + rb * 1.25}; cave_apply(C, l2, h2, sdCone, &G, 1, 0.25, rb, 0); }
            put[nput][0] = p[0]; put[nput][1] = up; put[nput][2] = p[2]; put[nput][3] = rb; nput++; made++;
        }
        free(put); if (getenv("JDH_CAVEDBG")) fprintf(stderr, "[cave] spikes %d / %d tries\n", made, tries);
        caveSync(C, c, 0); return S_OK;
    }
    RT(c, "Terra 에 '%s' 명령어가 없습니다", c->name); return S_OK;
}
Value ter_query(Node *e, Env *env) {   /* tra.heightAt("id", [x, z]) = 세계 y · slopeAt = 경사 (도) — 지형 밖은 가장자리에 맞춤 */
    if (!strncmp(e->name, "cave.", 5)) {   /* tra.cave.id.rooms · roomSizes · roomCount — 큰 방 (caveRoom · cavePiece room/hall/dome · caveSystem) */
        char *id = strArg(e->args.v[0], env); Cave *C = cave_of(jb_in(id)); free(id);
        if (!strcmp(e->name, "cave.roomCount")) return v_num(C ? C->nrooms : 0);
        int off = !strcmp(e->name, "cave.roomSizes") ? 3 : 0; Value L = v_list(0);
        for (int i = 0; C && i < C->nrooms; i++) { Value m = v_mat(1, 3); for (int a = 0; a < 3; a++) m.u.m->d[a] = C->rooms[i][off + a]; list_push(L.u.l, m); }
        return L;
    }
    if (!strcmp(e->name, "isIKReached")) return ik_query(e, env);
    if (!strcmp(e->name, "isColSoaked")) { extern Value soak_query(Node *e, Env *env, int flu); return soak_query(e, env, 0); }
    if (!strcmp(e->name, "waveAt")) { extern Value sea_query(Node *e, Env *env); return sea_query(e, env); }
    if (!strcmp(e->name, "caveAt")) {   /* tra.caveAt("동굴", [x, y, z]) → 1 = 파낸 공기 안 */
        char *id = strArg(e->args.v[0], env); Cave *C = cave_of(jb_in(id)); free(id); double p[3]; mat13(e->args.v[1], env, p);
        if (!C || !C->nch) return v_num(0); double cv = cave_val(C, p[0], p[1], p[2]), D = cave_den(C, cave_base(C, p[0], p[1], p[2]), cv);
        return v_num(cv > 0 && D < 0 ? 1 : 0);
    }
    char *id = strArg(e->args.v[0], env); Terra *T = terOf(jb_in(id));
    if (!T && wlIs(jb_in(id))) { Value v = wlQuery(e, env, jb_in(id)); free(id); return v; } free(id);
    if (!strcmp(e->name, "scatterCount")) { char *k = strArg(e->args.v[1], env); TerScat *S = T ? scatOf(T->id, jb_in(k)) : NULL; free(k); return v_num(S ? S->n : 0); }
    double xz[2]; mat12(e->args.v[1], env, xz); if (!T) return v_num(0);
    double x = fmax(T->lo[0], fmin(T->lo[0] + T->ext[0], xz[0])), z = fmax(T->lo[2], fmin(T->lo[2] + T->ext[2], xz[1])), y = 0, nn[3] = {0, 1, 0};
    ter_at(T, x, z, &y, nn);
    if (!strcmp(e->name, "slopeAt")) return v_num(acos(fmin(1, fmax(-1, nn[1]))) * 180 / M_PI);
    return v_num(y);
}
/* ---------- Terra 월드 (오픈월드 · 타일 스트리밍)
 *   tra.setWorld("id", [x0, z0], 타일 크기, 높이, "terrain/w_{x}_{z}.png", 반경) — 타일마다 높이 그림 (없는 타일은 잡음 월드면 잡음 · 아니면 평평)
 *   tra.setWorldNoise("id", 타일 크기, 높이, 씨앗, 거칠기, 반경) — 파일 없이 끝없는 잡음 땅 (세계 좌표 그대로라 경계가 이어짐)
 *   타일 (ix, iz) = 지형 "<id>_<ix>_<iz>" · x0 + ix × 크기 ~ x0 + (ix + 1) × 크기 · 카메라 (x, z) 에서 반경 안에 걸친 타일만 만들고 반경 + 크기 / 2 너머는 내림
 *   월드 id 로 부른 Terra 명령은 기록해 두었다가 새 타일마다 그대로 다시 (겹 · 규칙 · 풀 · 흩뿌리기 · 붓) — 자리가 있는 붓은 그 자리에 걸친 타일만 · polyBrush 는 지금 있는 타일만 */
typedef struct { Node *n; Env *e; const char *nm; int seedK; double seed; int bb; double b[4]; } TwCmd;
typedef struct { int ix, iz; const char *tid; } TwTile;
typedef struct TWorld { const char *id; Node *mk; int file, noise, seed, res; double x0, z0, ts, hgt, rough, rad; char pat[256];
    TwCmd *cmd; int ncmd, capcmd; TwTile *t; int nt, capt; } TWorld;
static TWorld **TWS; static int nTWS; static double TW_LAST, STRM_LAST;
static double wlFq(const void *w);
static TWorld *wlOf(const char *id) { for (int i = 0; i < nTWS; i++) if (TWS[i]->id == id) return TWS[i]; return NULL; }
static const char *wlArg(int k) { static const char *A[16]; if (!A[k]) { char b[16]; snprintf(b, sizeof b, "__tw%d", k); A[k] = jb_in(b); } return A[k]; }
static void wlRect(const TWorld *W, int ix, int iz, double *r) { r[0] = W->x0 + ix * W->ts; r[1] = W->z0 + iz * W->ts; r[2] = r[0] + W->ts; r[3] = r[1] + W->ts; }
static double wlDist(const TWorld *W, int ix, int iz, double x, double z) { double r[4]; wlRect(W, ix, iz, r); double dx = fmax(0, fmax(r[0] - x, x - r[2])), dz = fmax(0, fmax(r[1] - z, z - r[3])); return sqrt(dx * dx + dz * dz); }
static int wlFind(const TWorld *W, int ix, int iz) { for (int k = 0; k < W->nt; k++) if (W->t[k].ix == ix && W->t[k].iz == iz) return k; return -1; }
/* 그 자리 높이 — 불러온 타일 → 잡음 → 없음 (ok = 0) */
static double wlH(const TWorld *W, double x, double z, int *ok) {
    int ix = (int)floor((x - W->x0) / W->ts), iz = (int)floor((z - W->z0) / W->ts); double y;
    for (int di = -1; di <= 1; di++) for (int dj = -1; dj <= 1; dj++) { int k = wlFind(W, ix + di, iz + dj); if (k < 0) continue; Terra *T = terOf(W->t[k].tid); if (T && ter_at(T, x, z, &y, NULL)) { *ok = 1; return y; } }
    if (W->noise) { *ok = 1; return W->hgt * ter_wnoise(W->seed, W->rough, wlFq(W), x, z); }
    *ok = 0; return 0;
}
static void wlEdge(const TWorld *W, Terra *T) {   /* 가장자리 꼭짓점의 법선을 이웃 타일 (없으면 잡음) 까지 보고 다시 — 타일 경계에 빛 줄이 생기지 않게 */
    int bump = 0;
    for (int j = 0; j < T->nz; j++) for (int i = 0; i < T->nx; i++) {
        if (i && j && i < T->nx - 1 && j < T->nz - 1) continue;
        double x = T->lo[0] + i * T->dx, z = T->lo[2] + j * T->dz; int a, b, c2, d; double hl = wlH(W, x - T->dx, z, &a), hr = wlH(W, x + T->dx, z, &b), hd = wlH(W, x, z - T->dz, &c2), hu = wlH(W, x, z + T->dz, &d);
        if (!(a && b && c2 && d)) continue;
        double gx = (hr - hl) / (2 * T->dx), gz = (hu - hd) / (2 * T->dz), L = sqrt(gx * gx + 1 + gz * gz); float *n = T->n[(size_t)j * T->nx + i];
        n[0] = (float)(-gx / L); n[1] = (float)(1 / L); n[2] = (float)(-gz / L); bump = 1;
    }
    if (bump) for (int r = 0; r < T->cnz; r++) for (int c = 0; c < T->cnx; c++) if (!r || !c || r == T->cnz - 1 || c == T->cnx - 1) T->ch[r * T->cnx + c].ver++;
}
static int terCall(Node *c, Env *env, const char *n);
static void wlRun(TWorld *W, TwCmd *K, const TwTile *t) {
    if (!terOf(t->tid)) return;
    if (K->bb) { double r[4]; wlRect(W, t->ix, t->iz, r); if (K->b[2] < r[0] || K->b[0] > r[2] || K->b[3] < r[1] || K->b[1] > r[3]) return; }
    env_def(K->e, wlArg(0), TY_STRING, NULL, v_str(t->tid));
    if (K->seedK) env_def(K->e, wlArg(K->seedK), TY_INT, NULL, v_num(K->seed + (double)(((unsigned)(t->ix * 73856093) ^ (unsigned)(t->iz * 19349663)) % 100000u)));   /* 흩뿌리기: 타일마다 다른 씨앗 (같은 타일 = 늘 같은 자리) */
    terCall(K->n, K->e, K->nm);
}
static TwCmd wlSnap(Node *c, Env *env, const char *n) {   /* 명령을 값째 붙잡음 (변수가 나중에 바뀌어도 그때 값) · 첫 값 (지형 id) 은 타일마다 바꿔 넣음 */
    TwCmd K; memset(&K, 0, sizeof K); K.nm = jb_in(n); K.e = env_new(NULL);
    Node *m = jb_calloc(sizeof(Node)); *m = *c; m->args.v = jb_calloc(sizeof(Node *) * (c->args.n ? c->args.n : 1)); m->args.cap = m->args.n = c->args.n; m->cId = 0; m->cIdx = 0; m->cSlot = NULL; m->cfn = NULL;
    for (int k = 0; k < c->args.n && k < 16; k++) {
        Node *o = c->args.v[k], *a = node_new(N_ID, o->line, o->file); a->name = wlArg(k); a->ty = o->ty; a->hasDims = o->hasDims; a->dims[0] = o->dims[0]; a->dims[1] = o->dims[1]; m->args.v[k] = a;
        if (k) { Value v = ev(o, env); env_def(K.e, a->name, o->ty, o->hasDims ? o->dims : NULL, v_copy(v)); v_free(&v); }
    }
    K.n = m;
    if (!strcmp(n, "addScatter") && c->args.n >= 5) { K.seedK = 4; K.seed = numArg(c->args.v[4], env); }
    int xa = -1, ra = -1; double r0 = 0;
    if (!strcmp(n, "raise") || !strcmp(n, "flatten") || !strcmp(n, "smooth") || !strcmp(n, "tintGrass") || !strcmp(n, "scaleGrass") || !strcmp(n, "clearArea")) { xa = 1; ra = 2; }
    else if (!strcmp(n, "paint")) { xa = 2; ra = 3; } else if (!strcmp(n, "setHeight")) xa = 1; else if (!strcmp(n, "plant")) xa = 2;
    if (xa >= 0) { double xz[2]; mat12(c->args.v[xa], env, xz); if (ra >= 0) r0 = fabs(numArg(c->args.v[ra], env)); r0 += 1; K.bb = 1; K.b[0] = xz[0] - r0; K.b[1] = xz[1] - r0; K.b[2] = xz[0] + r0; K.b[3] = xz[1] + r0; }
    return K;
}
static void wlMake(TWorld *W, int ix, int iz) {
    double t0 = perf_now(); ter_bake_pause();
    char *s = jb_fmt("%s_%d_%d", W->id, ix, iz); const char *tid = jb_in(s); free(s);
    double p[3] = {W->x0 + (ix + 0.5) * W->ts, W->hgt / 2, W->z0 + (iz + 0.5) * W->ts}, sz[3] = {W->ts, W->hgt, W->ts}, one[3] = {1, 1, 1};
    const unsigned char *b = NULL; size_t len = 0; int nx = W->res, nz = W->res;
    if (W->file) {
        char path[600]; int q = 0; for (const char *c = W->pat; *c && q < (int)sizeof path - 16; c++) {
            if (c[0] == '%' && (c[1] == 'x' || c[1] == 'z')) { q += snprintf(path + q, sizeof path - q, "%d", c[1] == 'x' ? ix : iz); c++; }
            else if (c[0] == '{' && (c[1] == 'x' || c[1] == 'z') && c[2] == '}') { q += snprintf(path + q, sizeof path - q, "%d", c[1] == 'x' ? ix : iz); c += 2; } else path[q++] = *c;
        }
        path[q] = 0; b = proj_bytes(path, &len); int w, h;
        if (b && ter_png_size(b, len, &w, &h)) { nx = w; nz = h; } else b = NULL;
    }
    if (!b && !W->noise) nx = nz = 17;   /* 그림도 잡음도 없음 = 평평 */
    Model3 *md = jb_calloc(sizeof(Model3)); md->name = "terra"; md->rad = 1e-9;
    Obj *o = modelPut(tid, md, p, one, "#ffffff", W->mk); o->m3->banch = 1;
    Terra *T = ter_new(tid, p, sz, nx, nz); T->o = o; o->ter = T;
    if (b) ter_png(T, b, len);
    else if (W->noise) {
        for (int j = 0; j < T->nz; j++) for (int i = 0; i < T->nx; i++) T->h[(size_t)j * T->nx + i] = (float)(W->hgt * ter_wnoise(W->seed, W->rough, wlFq(W), T->lo[0] + i * T->dx, T->lo[2] + j * T->dz));
        ter_dirty(T, 0, 0, T->nx - 1, T->nz - 1);
    }
    if (W->nt == W->capt) { W->capt = W->capt ? W->capt * 2 : 16; W->t = jb_realloc(W->t, sizeof(TwTile) * W->capt); }
    W->t[W->nt].ix = ix; W->t[W->nt].iz = iz; W->t[W->nt].tid = tid; W->nt++;
    TwTile t = W->t[W->nt - 1];
    for (int k = 0; k < W->ncmd; k++) wlRun(W, &W->cmd[k], &t);
    wlEdge(W, T);
    for (int d = 0; d < 4; d++) { int k = wlFind(W, ix + (d == 0) - (d == 1), iz + (d == 2) - (d == 3)); if (k >= 0) { Terra *N = terOf(W->t[k].tid); if (N) wlEdge(W, N); } }
    if (getenv("JDH_WORLDDBG")) fprintf(stderr, "[world] + %s (%d x %d)%s %.1f ms\n", tid, nx, nz, b ? " file" : W->noise ? " noise" : " flat", perf_now() - t0);
    redraw();
}
static void wlDrop(TWorld *W, int k) {
    ter_bake_pause();
    const char *tid = W->t[k].tid;
    for (int s = 0; s < nTSC; s++) if (TSC[s]->ter == tid) scatClear(TSC[s]);   /* 흩뿌린 것 지움 (종류 기록 · 함께 쓰는 면은 남겨 다시 불러올 때 씀) */
    for (int i = 0; i < nTCL; ) if (TCL[i].ter == tid) TCL[i] = TCL[--nTCL]; else i++;
    Obj *o = obj_get(tid); if (o && !o->dead && o->ter) obj_delete(tid);
    if (getenv("JDH_WORLDDBG")) fprintf(stderr, "[world] - %s\n", tid);
    W->t[k] = W->t[--W->nt]; redraw();
}
static void wlStream(TWorld *W, int all) {
    double cx = CAM3.eye[0], cz = CAM3.eye[2];
    for (int k = 0; k < W->nt; ) { if (wlDist(W, W->t[k].ix, W->t[k].iz, cx, cz) > W->rad + W->ts * 0.5) wlDrop(W, k); else k++; }
    int i0 = (int)floor((cx - W->rad - W->x0) / W->ts), i1 = (int)floor((cx + W->rad - W->x0) / W->ts), j0 = (int)floor((cz - W->rad - W->z0) / W->ts), j1 = (int)floor((cz + W->rad - W->z0) / W->ts);
    for (;;) {
        int bi = 0, bj = 0; double bd = 1e300;
        for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) { double d = wlDist(W, i, j, cx, cz); if (d <= W->rad && d < bd && wlFind(W, i, j) < 0) { bd = d; bi = i; bj = j; } }
        if (bd > 1e299) break;
        wlMake(W, bi, bj); if (!all) break;   /* 한 번에 하나 (가까운 것부터 · 프레임이 끊기지 않게) */
    }
}
static void wlDropAll(TWorld *W) { while (W->nt) wlDrop(W, W->nt - 1); }
static int wlDef(Node *c, Env *env, const char *n) {
    const char *in = jb_in(idArg(c, 0, env)); TWorld *W = wlOf(in);
    if (terOf(in)) RT(c->args.v[0], "'%s' 은(는) 이미 지형 id 입니다 (월드는 다른 id 로)", in);
    double ts, h, r;
    if (IS("setWorld")) {
        double o[2]; mat12(c->args.v[1], env, o); ts = numArg(c->args.v[2], env); h = numArg(c->args.v[3], env); r = numArg(c->args.v[5], env);
        char *pat = strArg(c->args.v[4], env);
        if (!(strstr(pat, "%x") || strstr(pat, "{x}")) || !(strstr(pat, "%z") || strstr(pat, "{z}"))) { char m[300]; snprintf(m, sizeof m, "%s", pat); free(pat); RT(c->args.v[4], "타일 그림 경로에는 {x} 와 {z} 가 들어갑니다 (타일 번호 · 예: \"terrain/w_{x}_{z}.png\" · 받은 값: %s)", m); }
        if (!(ts >= 4 && ts <= 100000)) { free(pat); RT(c->args.v[2], "타일 크기는 4 ~ 100000 입니다 (받은 값: %g)", ts); }
        if (!W) { W = jb_calloc(sizeof(TWorld)); W->id = in; W->rough = 0.5; TWS = jb_realloc(TWS, sizeof(TWorld *) * (nTWS + 1)); TWS[nTWS++] = W; }
        wlDropAll(W); W->x0 = o[0]; W->z0 = o[1]; W->file = 1; snprintf(W->pat, sizeof W->pat, "%s", pat); free(pat);
    } else {
        ts = numArg(c->args.v[1], env); h = numArg(c->args.v[2], env); double sd = numArg(c->args.v[3], env), rg = numArg(c->args.v[4], env); r = numArg(c->args.v[5], env);
        if (!(ts >= 4 && ts <= 100000)) RT(c->args.v[1], "타일 크기는 4 ~ 100000 입니다 (받은 값: %g)", ts);
        if (!(rg >= 0 && rg <= 1)) RT(c->args.v[4], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", rg);
        if (!W) { W = jb_calloc(sizeof(TWorld)); W->id = in; TWS = jb_realloc(TWS, sizeof(TWorld *) * (nTWS + 1)); TWS[nTWS++] = W; }
        wlDropAll(W); W->noise = 1; W->seed = (int)sd; W->rough = rg;
    }
    if (!(h >= 0 && isfinite(h))) RT(c->args.v[IS("setWorld") ? 3 : 2], "높이는 0 이상입니다 (받은 값: %g)", h);
    if (!(r > 0 && r <= 1e6)) RT(c->args.v[5], "반경은 0 보다 크고 1000000 이하입니다 (카메라에서 이 거리 안의 타일만 불러옴 · 받은 값: %g)", r);
    W->ts = ts; W->hgt = h; W->rad = r; W->mk = c;
    int cells = (int)lround(ts / 2); int mx = TER_LIM - 1 < 256 ? TER_LIM - 1 : 256; if (cells > mx) cells = mx; if (cells < 16) cells = 16; W->res = cells + 1;   /* 잡음 타일: 칸 약 2 단위 · 한 변 257 꼭짓점까지 */
    wlStream(W, 1); return S_OK;   /* 지금 카메라 둘레를 바로 만듦 — 이어 부르는 규칙 명령이 타일에 바로 걸림 (틀린 값은 그 줄에서 오류) */
}
static int wlCall(Node *c, Env *env, const char *n, const char *in) {
    TWorld *W = wlOf(in); if (!W) return 0;
    TwCmd K = wlSnap(c, env, n);
    for (int k = 0; k < W->nt; k++) { TwTile t = W->t[k]; wlRun(W, &K, &t); }
    if (IS("polyBrush")) return 1;   /* 오브젝트 모양이라 지금 있는 타일만 */
    if (W->ncmd == W->capcmd) { W->capcmd = W->capcmd ? W->capcmd * 2 : 16; W->cmd = jb_realloc(W->cmd, sizeof(TwCmd) * W->capcmd); }
    W->cmd[W->ncmd++] = K; return 1;
}
static Value wlQuery(Node *e, Env *env, const char *in) {   /* tra.heightAt · slopeAt · scatterCount 를 월드 id 로 */
    TWorld *W = wlOf(in); if (!W) return v_num(0);
    if (!strcmp(e->name, "scatterCount")) { char *k = strArg(e->args.v[1], env); const char *kin = jb_in(k); free(k); int s = 0; for (int i = 0; i < W->nt; i++) { TerScat *S = scatOf(W->t[i].tid, kin); if (S) s += S->n; } return v_num(s); }
    double xz[2]; mat12(e->args.v[1], env, xz); int ok; double y = wlH(W, xz[0], xz[1], &ok);
    if (!strcmp(e->name, "slopeAt")) { int a, b, c2, d; double g = W->ts / 256, hl = wlH(W, xz[0] - g, xz[1], &a), hr = wlH(W, xz[0] + g, xz[1], &b), hd = wlH(W, xz[0], xz[1] - g, &c2), hu = wlH(W, xz[0], xz[1] + g, &d);
        if (!(a && b && c2 && d)) return v_num(0); double gx = (hr - hl) / (2 * g), gz = (hu - hd) / (2 * g); return v_num(atan(sqrt(gx * gx + gz * gz)) * 180 / M_PI); }
    return v_num(y);
}
/* 틱마다 (주 스레드 · GIL 안): 월드 타일 불러오기 · 내리기 (50 ms 마다 · 한 번에 하나) · oje.setStream 오브젝트 잠들기 (200 ms 마다) */
static void wlTick(void) {
    double now = perf_now();
    if (nTWS && now - TW_LAST >= 50) { TW_LAST = now; for (int i = 0; i < nTWS; i++) wlStream(TWS[i], 0); }
    if (now - STRM_LAST >= 200) {
        STRM_LAST = now; double R = 0; for (int i = 0; i < nTWS; i++) R = fmax(R, TWS[i]->rad); if (R <= 0) R = 500;
        for (int i = 0; i < NORD; i++) { Obj *o = ORD[i]; if (!o || o->dead || !(o->strm || o->slp)) continue;
            double px = o->pos[0], pz = o->m3 ? o->m3->z : 0, dx = px - CAM3.eye[0], dz = pz - CAM3.eye[2]; int want = o->strm && dx * dx + dz * dz > R * R;
            if (want == o->slp) continue;
            o->slp = want;
            if (want) { if (!o->off) { o->off = 1; o->slpOff = 1; offOn = 1; } }
            else if (o->slpOff) { o->off = 0; o->slpOff = 0; physStart(); }
            redraw();
        }
    }
}
static int wlIs(const char *id) { return wlOf(id) != NULL; }
static double wlFq(const void *w) { const TWorld *W = w; return 1.0 / fmax(W->ts * 1.5, W->hgt * 6); }   /* 잡음 바탕 주기 = 타일 1.5 배 · 높이 6 배 중 큰 쪽 (가파름이 높이와 상관없이 비슷) */
