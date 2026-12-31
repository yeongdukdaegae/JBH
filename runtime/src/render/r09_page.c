/* render/r09_page.c — 타일 · 글자 맞춤 · PageJaw (웹페이지) · rd_paint (한 프레임)
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
static double errShown;
/* ---------- 격자 타일 합치기 (그릴 때만 · 0.9.3c) ----------
 *   그리기 목록에서 이어진 '평범한 사각형' (텍스쳐 · 회전 · 빛 번짐 · 덧칠 · 넛지 없음) 이 같은 레이어 · 같은 크기 · 같은 격자 (크기 간격) 에
 *   칸이 겹치지 않게 놓여 있으면 (오브젝트로 만든 타일맵) 서로 겹치지 않으므로 그리는 차례를 바꿔도 화면이 같음 →
 *   같은 색 · 투명도끼리 직사각형으로 합쳐 큰 사각형 하나로 그림. 합친 결과는 (첫 오브젝트 · 개수 · 칸 · 색의 해시) 로 기억해 바뀌지 않으면 다시 셈하지 않음 */
static int plainTile(Obj *o) {
    return o->kind == OK_RECT && !o->ui && !o->bm && !o->afi && !opx2f(opx2scn())[1] && !o->soft && !(o->hasTex && o->tex.ref) && o->angle == 0 && !(o->hasGlow && o->glowS > 0) && !(o->hasOv && o->ovA > 0) && !o->hasNud && o->alpha != 0 && o->scale[0] != 0 && o->scale[1] != 0;
}
typedef struct { uint32_t c; int x, y, w, h; } TRect;
typedef struct { uint32_t c; int x, y; } TCell;
typedef struct { Obj *o; double x, y, w, h; char color[8]; int alpha, layer; } TSnap;   /* 합칠 때 본 그 오브젝트의 모습 */
typedef struct { Obj *first; int n; TSnap *snap; TRect *r; int nr; unsigned age; int miss; long missF; long offUntil; } TCache;
static int tileOff = -1;   /* JDH_NO_TILE_MERGE=1 = 합치지 않음 (비교 시험용) */
static TCache TC[16]; static unsigned tcAge; static long tcFrame;
static TCell *tCell; static int capCell; static uint64_t *tSet; static int capSet;
static uint64_t mix64(uint64_t z) { z += 0x9e3779b97f4a7c15ULL; z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static int cellCmp(const void *a, const void *b) { const TCell *p = a, *q = b; if (p->c != q->c) return p->c < q->c ? -1 : 1; if (p->y != q->y) return p->y < q->y ? -1 : 1; return (p->x > q->x) - (p->x < q->x); }
static int spanCmp(const void *a, const void *b) { const TRect *p = a, *q = b; if (p->c != q->c) return p->c < q->c ? -1 : 1; if (p->x != q->x) return p->x < q->x ? -1 : 1; if (p->w != q->w) return p->w < q->w ? -1 : 1; return (p->y > q->y) - (p->y < q->y); }
static int snapSame(const TSnap *q, Obj *o) { return q->o == o && plainTile(o) && o->pos[0] == q->x && o->pos[1] == q->y && o->scale[0] == q->w && o->scale[1] == q->h && o->alpha == q->alpha && o->layer == q->layer && !memcmp(ocol(o), q->color, 8); }
static void tileDraw(TCache *E, double vx, double vy, double vw, double vh) {
    TSnap *f = &E->snap[0]; double w = fabs(f->w), h = fabs(f->h), ox = f->x, oy = f->y;
    for (int k = 0; k < E->nr; k++) {
        TRect *r = &E->r[k]; double W = r->w * w, H = r->h * h, cx = ox + (r->x + (r->w - 1) / 2.0) * w, cy = oy + (r->y + (r->h - 1) / 2.0) * h;
        if (fabs(cx - vx) - W / 2 > vw || fabs(cy - vy) - H / 2 > vh) continue;
        SDL_Color c = {(Uint8)(r->c >> 24), (Uint8)(r->c >> 16), (Uint8)(r->c >> 8), (Uint8)r->c};
        fillRectW(cx, cy, W, H, 0, c);
    }
}
/* 돌려줌 = 이 묶음의 끝 (i 면 묶음 아님) · *drawn = 합쳐서 그렸는지 (0 이면 부른 쪽이 i..끝-1 을 하나씩 그림 — 다음 오브젝트에서 다시 셈하지 않도록) */
static int tileRun(Obj **v, int i, int n, double vx, double vy, double vw, double vh, int *drawn) {
    Obj *f = v[i]; *drawn = 0;
    if (i + 16 > n) return i;
    /* ① 지난번 합친 것이 그대로면 (같은 오브젝트 · 같은 자리 · 크기 · 색) 그 결과로 그림 — 칸 모양을 다시 셈하지 않음 */
    TCache *E = NULL;
    for (int k = 0; k < 16; k++) if (TC[k].first == f && (TC[k].r || TC[k].offUntil)) { E = &TC[k]; break; }
    if (E && E->offUntil > tcFrame) return i + E->n <= n ? i + E->n : n;   /* 매 프레임 바뀌는 (움직이는) 묶음은 잠시 합치지 않음 — 지난번 길이만큼 그냥 그림 */
    if (E && E->r && i + E->n <= n) {
        int ok = 1; for (int k = 0; k < E->n; k++) if (!snapSame(&E->snap[k], v[i + k])) { ok = 0; break; }
        if (ok) { E->age = ++tcAge; E->miss = 0; tileDraw(E, vx, vy, vw, vh); *drawn = 1; return i + E->n; }
    }
    /* ② 새로 셈: 이어진 평범한 사각형 중 같은 레이어 · 크기 · 격자이고 칸이 겹치지 않는 데까지 */
    double w = fabs(f->scale[0]), h = fabs(f->scale[1]), ox = f->pos[0], oy = f->pos[1]; int layer = f->layer;
    int lim = n - i; if (capCell < lim) { capCell = lim + 256; tCell = jb_realloc(tCell, sizeof(TCell) * capCell); }
    int ss = 64; while (ss < lim * 2) ss <<= 1;
    if (capSet < ss) { capSet = ss; tSet = jb_realloc(tSet, sizeof(uint64_t) * capSet); }
    memset(tSet, 0, sizeof(uint64_t) * ss);
    int j = i, nc = 0;
    for (; j < n; j++) {
        Obj *o = v[j];
        if (!plainTile(o) || o->layer != layer || fabs(o->scale[0]) != w || fabs(o->scale[1]) != h) break;
        double fx = (o->pos[0] - ox) / w, fy = (o->pos[1] - oy) / h;
        if (fabs(fx) > 1e8 || fabs(fy) > 1e8) break;
        double rx = floor(fx + 0.5), ry = floor(fy + 0.5);
        if (fabs(fx - rx) > 1e-6 || fabs(fy - ry) > 1e-6) break;
        int ix = (int)rx, iy = (int)ry;
        uint64_t key = ((uint64_t)(uint32_t)ix << 32 | (uint32_t)iy) + 1;
        int slot = (int)(mix64(key) & (uint64_t)(ss - 1)), dup = 0;
        while (tSet[slot]) { if (tSet[slot] == key) { dup = 1; break; } slot = (slot + 1) & (ss - 1); }
        if (dup) break;   /* 같은 칸에 둘 = 겹침 → 차례가 중요하므로 여기서 끊음 */
        tSet[slot] = key;
        SDL_Color c = col(ocol(o), o->alpha < 0 ? 1 : o->alpha / 255.0);
        tCell[nc].c = (uint32_t)c.r << 24 | (uint32_t)c.g << 16 | (uint32_t)c.b << 8 | c.a; tCell[nc].x = ix; tCell[nc].y = iy; nc++;
    }
    if (nc < 16) return i;
    int miss = 0; long missF = 0;
    if (E) { miss = E->missF == tcFrame - 1 ? E->miss + 1 : 1; missF = tcFrame; }
    if (!E) for (int k = 0; k < 16; k++) if (!E || TC[k].age < E->age) E = &TC[k];
    free(E->r); free(E->snap); memset(E, 0, sizeof *E);
    E->first = f; E->miss = miss; E->missF = missF ? missF : tcFrame; E->age = ++tcAge;
    if (miss >= 4) { E->offUntil = tcFrame + 120; E->n = nc; return j; }   /* 4 프레임 연속 바뀜 → 2 초 동안 그냥 그림 */
    E->n = nc; E->snap = jb_alloc(sizeof(TSnap) * nc);
    for (int k = 0; k < nc; k++) { Obj *o = v[i + k]; TSnap *q = &E->snap[k]; q->o = o; q->x = o->pos[0]; q->y = o->pos[1]; q->w = o->scale[0]; q->h = o->scale[1]; memcpy(q->color, ocol(o), 8); q->alpha = o->alpha; q->layer = o->layer; }
    qsort(tCell, nc, sizeof(TCell), cellCmp);
    TRect *sp = jb_alloc(sizeof(TRect) * nc); int ns = 0;   /* 가로로 이어진 칸 */
    for (int k = 0; k < nc;) { int e = k + 1; while (e < nc && tCell[e].c == tCell[k].c && tCell[e].y == tCell[k].y && tCell[e].x == tCell[e - 1].x + 1) e++; sp[ns].c = tCell[k].c; sp[ns].x = tCell[k].x; sp[ns].y = tCell[k].y; sp[ns].w = e - k; sp[ns].h = 1; ns++; k = e; }
    qsort(sp, ns, sizeof(TRect), spanCmp);   /* 같은 (색 · x · 폭) 이 세로로 이어지면 합침 */
    int nr = 0;
    for (int k = 0; k < ns; k++) { if (nr && sp[nr - 1].c == sp[k].c && sp[nr - 1].x == sp[k].x && sp[nr - 1].w == sp[k].w && sp[nr - 1].y + sp[nr - 1].h == sp[k].y) sp[nr - 1].h++; else sp[nr++] = sp[k]; }
    E->r = sp; E->nr = nr;
    tileDraw(E, vx, vy, vw, vh); *drawn = 1;
    return j;
}
#ifdef JB_WASM
__attribute__((import_module("jbwg"), import_name("cg"))) int jbwg_cg(const float *p);
__attribute__((import_module("jbwg"), import_name("fx"))) int jbwg_fx(int id, const char *src, int n, float t, char *err, int cap);
#else
static void cgCpu(const ColGrade *C) {   /* 색 보정 — GPU 가 없을 때: 화면을 읽어 CPU 로 고쳐 다시 그림 */
    int w = 0, h = 0; SDL_Texture *tg = SDL_GetRenderTarget(ren);
    if (tg) { if (SDL_QueryTexture(tg, NULL, NULL, &w, &h)) return; } else if (SDL_GetRendererOutputSize(ren, &w, &h)) return;
    if (w < 1 || h < 1 || (long)w * h > 16L * 1024 * 1024) return;
    static unsigned char *px; static long cap; static SDL_Texture *tx; static int tw, th;
    if ((long)w * h * 4 > cap) { cap = (long)w * h * 4; px = jb_realloc(px, (size_t)cap); }
    float sx = 1, sy = 1; SDL_RenderGetScale(ren, &sx, &sy); SDL_RenderSetScale(ren, 1, 1); SDL_Rect vpo; SDL_RenderGetViewport(ren, &vpo); SDL_RenderSetViewport(ren, NULL);
    if (SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ABGR8888, px, w * 4)) goto out;
    { static float G[1024]; static float lg = -1; if (lg != C->g) { for (int i = 0; i < 1024; i++) G[i] = powf(i / 1023.0f, 1 / C->g); lg = C->g; }
      float wr = 1 + 0.2f * C->w, wg = 1 + 0.03f * C->w, wb = 1 - 0.2f * C->w, tk = C->tk;
      for (int y = 0; y < h; y++) { unsigned char *p = px + (size_t)y * w * 4; float vy = (y + 0.5f) / h - 0.5f;
        for (int x = 0; x < w; x++, p += 4) { float c[3];
            for (int k = 0; k < 3; k++) c[k] = ((p[k] / 255.0f) * C->b - 0.5f) * C->c + 0.5f;
            float l = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2]; for (int k = 0; k < 3; k++) c[k] = l + (c[k] - l) * C->s;
            c[0] *= wr; c[1] *= wg; c[2] *= wb;
            float v = 1; if (C->vk > 0) { float vx = (x + 0.5f) / w - 0.5f, d = sqrtf(vx * vx + vy * vy) * 1.41421f, t = (d - C->vr) / 0.6f; t = t < 0 ? 0 : t > 1 ? 1 : t; v = 1 - C->vk * t * t * (3 - 2 * t); }
            for (int k = 0; k < 3; k++) { float q = c[k] < 0 ? 0 : c[k] > 1 ? 1 : c[k]; q = G[(int)(q * 1023 + 0.5f)]; q = q + (q * C->t[k] - q) * tk; q *= v; p[k] = (unsigned char)(q < 0 ? 0 : q > 1 ? 255 : q * 255 + 0.5f); } } } }
    if (!tx || tw != w || th != h) { if (tx) SDL_DestroyTexture(tx); tx = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h); tw = w; th = h; if (tx) SDL_SetTextureBlendMode(tx, SDL_BLENDMODE_NONE); }
    if (tx && !SDL_UpdateTexture(tx, NULL, px, w * 4)) SDL_RenderCopy(ren, tx, NULL, NULL);
out:
    SDL_RenderSetViewport(ren, &vpo); SDL_RenderSetScale(ren, sx, sy);
}
#endif
static void cgApply(const ColGrade *C) {
    if (!C->on) return;
    { static int off = -1; if (off < 0) off = getenv("JDH_NOCOLOR") != NULL; if (off) return; }
#ifdef JB_WASM
    float p[12] = {C->b, C->c, C->s, C->w, C->g, C->tk, C->vk, C->vr, C->t[0], C->t[1], C->t[2], 0}; jbwg_cg(p);
#else
    if (GLON && G.UseProgram && cgGL(C, 0, 0)) return;
    cgCpu(C);
#endif
}
/* ---------- 사용자 셰이더 (oje.setShader("파일")) — 다 그린 3D 화면을 파일의 GLSL 함수로 한 번 고쳐 그림 (GPU 그리기만) ----------
 *   파일 = vec3 shader(vec3 color, vec2 uv) { … }  (color = 그 화소 색 · uv = 0 ~ 1 · 왼쪽 아래가 0, 0)
 *   쓸 수 있는 것: screen(uv) = 화면의 다른 자리 색 · size = 화면 크기 (화소) · time = 흐른 초 (쓰면 매 프레임 다시 그림) · 오류 줄 번호 = 파일의 줄 */
static void fxApply(const char *path) {
    static struct { const char *path; unsigned p; int bad, anim; } FX[16]; static int nFX;
    if (!path || !*path) return;
    size_t len = 0; int k = 0; while (k < nFX && FX[k].path != path) k++;
    if (k == nFX) {
        const unsigned char *b = proj_bytes(path, &len); if (!b) return;
        if (nFX == 16) { nFX = 0; k = 0; } nFX++; FX[k].path = path; FX[k].p = 0; FX[k].bad = 0;
        char *u = jb_alloc(len + 1), er[1200] = ""; memcpy(u, b, len); u[len] = 0; if ((unsigned char)u[0] == 0xEF && len >= 3) memset(u, ' ', 3);
        FX[k].anim = strstr(u, "time") != NULL;
#ifdef JB_WASM
        if (!GLON) FX[k].bad = 2; else if (!jbwg_fx(k, u, (int)strlen(u), 0, er, sizeof er)) FX[k].bad = 1;
#else
        if (!GLON || !G.UseProgram || !rtGLInit()) FX[k].bad = 2;
        else {
            static const char *A = "#version 120\nuniform sampler2D uS; uniform vec4 uVp; uniform vec2 size; uniform float time;\nvec3 screen(vec2 uv) { return texture2D(uS, clamp(uv, 0.0, 1.0)).rgb; }\n#line 0\n";
            static const char *Z = "\nvoid main() { vec2 uv = (gl_FragCoord.xy - uVp.xy) / uVp.zw; gl_FragColor = vec4(clamp(shader(texture2D(uS, uv).rgb, uv), 0.0, 1.0), 1.0); }\n";
            char *f = jb_alloc(strlen(A) + strlen(u) + strlen(Z) + 1); strcpy(f, A); strcat(f, u); strcat(f, Z); const char *fs = f;
            GLuint x = G.CreateShader(GL_FRAGMENT_SHADER); G.ShaderSource(x, 1, &fs, NULL); G.CompileShader(x); GLint ok = 0; G.GetShaderiv(x, GL_COMPILE_STATUS, &ok);
            if (!ok) { G.GetShaderInfoLog(x, sizeof er, NULL, er); FX[k].bad = 1; }
            else { FX[k].p = rtProg("#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n", f, 1); if (!FX[k].p) FX[k].bad = 1; }
            free(f);
        }
#endif
        free(u);
        if (FX[k].bad == 1) rt_sys("⚠ 셰이더 '%s' 을(를) 쓸 수 없어 셰이더 없이 그립니다\n%s", path, er);
        if (FX[k].bad == 2) rt_sys("⚠ 셰이더 '%s' 은(는) GPU 그리기에서만 됩니다 — glm.setGL(); 을 먼저 부르십시오", path);
    }
    if (FX[k].bad) return;
    float t = (float)fmod(perf_now() / 1000, 3600);
#ifdef JB_WASM
    jbwg_fx(k, NULL, 0, t, NULL, 0);
#else
    cgGL(NULL, FX[k].p, t);
#endif
    if (FX[k].anim) jdh__redraw();
}
/* ---------- 장면 칸 (can.setPIPScene) — 칸마다 그 장면을 판에 그려 두고 (rd_paint 앞) 2D 를 그릴 때 레이어 차례에 붙임 ----------
 *   GL: 창의 뒤 화면 왼쪽 아래에 칸 크기로 그린 뒤 판으로 베낌 (SDL 판에 직접 그리면 GL 3D 가 위아래 뒤집힘 · 깊이 버퍼도 없음) → 붙일 때 위아래 뒤집기
 *   기본 그리기: SDL 판에 바로 · HTML (wasm) 은 아직 없음 */
extern int gfx_pip_n(void); extern int gfx_pip_layer(int i); extern int gfx_pip_info(int i, int *sc, float *r); extern void gfx_pip_rect(int i, const float *r); extern int gfx_pip_enter(int i); extern void gfx_pip_leave(int t);
static struct { int sc, w, h, ok, flip; SDL_Texture *t; } PIPT[8]; static int PIPDRAW;
static int pipTex(int sc) {
    int f = -1; for (int k = 0; k < 8; k++) { if (PIPT[k].t && PIPT[k].sc == sc) return k; if (!PIPT[k].t && f < 0) f = k; }
    if (f >= 0) { PIPT[f].sc = sc; PIPT[f].ok = 0; } return f;
}
static void pipBlit(int i) {   /* 2D 고리 안 (view 0): 칸 자리를 세계 → 화면으로 · 판이 있으면 붙임 */
    int sc; float r[4]; double p[2], s[2]; extern int gfx_pip_geom(int i, int *sc, double *p, double *s); if (!gfx_pip_geom(i, &sc, p, s)) return;
    float x0, y0, x1, y1; w2s(p[0] - s[0] / 2, p[1] + s[1] / 2, &x0, &y0); w2s(p[0] + s[0] / 2, p[1] - s[1] / 2, &x1, &y1);
    r[0] = fminf(x0, x1); r[1] = fminf(y0, y1); r[2] = fabsf(x1 - x0); r[3] = fabsf(y1 - y0); gfx_pip_rect(i, r);
#ifndef JB_WASM   /* HTML: 칸 그리기는 아직 없음 */
    int k = pipTex(sc); if (k < 0 || !PIPT[k].t || !PIPT[k].ok) { jdh__redraw(); return; }
    SDL_FRect d = {r[0], r[1], r[2], r[3]}; SDL_SetTextureAlphaMod(PIPT[k].t, 255); SDL_RenderCopyExF(ren, PIPT[k].t, NULL, &d, 0, NULL, PIPT[k].flip ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE);
#endif
}
static void gamePaint(void);
static void pipPass(void) {
#ifdef JB_WASM
    return;
#else
    int n = gfx_pip_n(); if (!n || PIPDRAW) return;
    int W, H; SDL_GetRendererOutputSize(ren, &W, &H);
    static void (APIENTRY *cpTex)(GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei); if (GLON && !cpTex) *(void **)&cpTex = SDL_GL_GetProcAddress("glCopyTexSubImage2D");
    for (int i = 0; i < n; i++) {
        int sc; float r[4]; if (!gfx_pip_info(i, &sc, r)) continue;
        int w = (int)lrintf(r[2]), h = (int)lrintf(r[3]); if (w < 8 || h < 8) continue; if (w > 4096) w = 4096; if (h > 4096) h = 4096;
        int gl = GLON && cpTex; if (gl) { if (w > W) w = W; if (h > H) h = H; }
        int k = pipTex(sc); if (k < 0) continue;
        if (!PIPT[k].t || PIPT[k].w != w || PIPT[k].h != h) { if (PIPT[k].t) SDL_DestroyTexture(PIPT[k].t); PIPT[k].t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h); PIPT[k].w = w; PIPT[k].h = h; PIPT[k].ok = 0; if (!PIPT[k].t) continue; SDL_SetTextureBlendMode(PIPT[k].t, SDL_BLENDMODE_NONE); }
        PIPDRAW = 1; int t = gfx_pip_enter(i);
        if (gl) {
            SDL_Rect vp = {0, H - h, w, h}; SDL_RenderSetViewport(ren, &vp);
            gamePaint(); SDL_RenderFlush(ren);
            float tw, th; if (!SDL_GL_BindTexture(PIPT[k].t, &tw, &th)) { cpTex(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h); SDL_GL_UnbindTexture(PIPT[k].t); PIPT[k].ok = 1; PIPT[k].flip = 1; }
            SDL_RenderSetViewport(ren, NULL);
        } else if (SDL_SetRenderTarget(ren, PIPT[k].t) == 0) { gamePaint(); SDL_SetRenderTarget(ren, NULL); PIPT[k].ok = 1; PIPT[k].flip = 0; }
        gfx_pip_leave(t); PIPDRAW = 0;
    }
#endif
}
static double GP_MS[4]; static int GP_N;   /* JDH_R3_STATS: 그리기 목록 · 3D · 나머지 (2D) ms */
static void gamePaint(void) {
    double gpA = perf_now();
    nLH = 0;
    if (tileOff < 0) tileOff = getenv("JDH_NO_TILE_MERGE") != NULL;
    tcFrame++;
    int r, g, b; hexRGB(bgNow, &r, &g, &b);
    SDL_SetRenderDrawColor(ren, (Uint8)r, (Uint8)g, (Uint8)b, 255); SDL_RenderClear(ren);
    double gp0 = perf_now(); DrawList dl; gfx_draw_list(&dl); afTick(); GP_MS[0] += perf_now() - gp0; GPF[0] = perf_now() - gpA;
    int w, h; pixSize(&w, &h);
    setView(0, &dl);
    double vx = TX_cx, vy = TX_cy, vw = w / 2.0 / TX_d / TX_z, vh = h / 2.0 / TX_d / TX_z;
    int anyUi = 0;
    /* 사용자 라이브러리의 오브젝트 층: 레이어 번호가 n 인 것은 번호가 n 이하인 오브젝트를 다 그린 뒤에 */
    int xn = XN[XW_OBJ] ? xobjList() : 0, xi = 0;
    Cam3 camSave; if (EMU_CAM_ON) { camSave = CAM3; CAM3 = EMU_CAM; }   /* Emulator 자유 시점 — 그릴 때만 바꿔 끼움 (게임의 카메라 값은 그대로) */
    GPF[0] = perf_now() - gpA; gp0 = perf_now(); render3d(&dl); GP_MS[1] += perf_now() - gp0; gp0 = perf_now(); GPF[2] = gp0;   /* obJector: 3D 장면 (2D 는 모두 UI 라 그 위에) */
    if (BOX_VIS && gfx_oje()) boxWire(&dl);   /* jook.setBoxVisible(true): jook 몸의 테두리 */
    { double oc[3], oh[3], oR[9]; int od = 0; if (gfx_emu_outline(oc, oh, oR, &od) && od == 3 && gfx_oje()) {   /* Emulator 가 고른 오브젝트 테두리 (주황) */
        SDL_SetRenderDrawColor(ren, 255, 159, 67, 255); double P[8][3];
        for (int k = 0; k < 8; k++) { double l[3] = {k & 1 ? oh[0] : -oh[0], k & 2 ? oh[1] : -oh[1], k & 4 ? oh[2] : -oh[2]}; for (int a = 0; a < 3; a++) P[k][a] = oc[a] + oR[a * 3] * l[0] + oR[a * 3 + 1] * l[1] + oR[a * 3 + 2] * l[2]; }
        for (int k = 0; k < 8; k++) for (int b = 1; b < 8; b <<= 1) if (!(k & b)) wline(P[k], P[k | b]);
    } }
    OVBOK = 0;
#ifndef JB_WASM
    if ((EMU_NGLOW || EMU_OVL || EMU_NMSEL) && gfx_oje()) glow3();   /* 발광 · 오버레이로 고른 것 */
#endif
    GZ.on = 0;
    if (EMU_EDIT && gfx_oje()) { double gp[3], gR[9], gs[3], gr[3]; int gd = 0; if (gfx_emu_pivot(gp, gR, gs, gr, &gd) && (gd == 3 || gd == 4)) gzDraw3(gp, gR, gr, gd == 4); }
    if (EMU_EDIT && gfx_oje()) { static double pv[64][3]; int np = gfx_emu_grp_pivots(pv, 64); SDL_SetRenderDrawColor(ren, 255, 214, 0, 255);   /* 묶음의 관절 (부분 피벗) = 노란 점 */
        for (int i = 0; i < np; i++) { float x, y; if (!w3s(pv[i], &x, &y)) continue; for (int t = -4; t <= 4; t++) { float h = sqrtf((float)(16 - t * t)); SDL_FPoint q[2] = {{x - h, y + t}, {x + h, y + t}}; SDL_RenderDrawLinesF(ren, q, 2); } } }   /* 편집 손잡이 */
    if (EMU_EMBED() && gfx_oje() && gfx_kef_route_n()) {   /* (0.9.8 KefRame) Emulator: 경로 = 초록 선 · 키프레임 = 큰 점 */
        static double rp[2048][3], kp[256][3]; SDL_SetRenderDrawColor(ren, 77, 226, 122, 255);
        for (int r = 0; r < gfx_kef_route_n(); r++) { int nk = 0, n = gfx_kef_route(r, rp, 2048, kp, 256, &nk); SDL_FPoint L[2]; int has = 0;
            for (int i = 0; i < n; i++) { float x, y; if (!w3s(rp[i], &x, &y)) { has = 0; continue; } if (has) { L[1].x = x; L[1].y = y; SDL_RenderDrawLinesF(ren, L, 2); L[0].y += 1; L[1].y += 1; SDL_RenderDrawLinesF(ren, L, 2); } L[0].x = x; L[0].y = y; has = 1; }
            for (int i = 0; i < nk; i++) { float x, y; if (!w3s(kp[i], &x, &y)) continue; for (int t = -6; t <= 6; t++) { float h = sqrtf((float)(36 - t * t)); SDL_FPoint q[2] = {{x - h, y + t}, {x + h, y + t}}; SDL_RenderDrawLinesF(ren, q, 2); } } }
    }
#ifndef JB_WASM
    if (EMU_CAM_ON && gfx_oje()) emuCamIcons(&camSave);   /* 카메라 벗어나기: 게임 카메라 = 카메라 모양 아이콘 · 카메라 키프레임 길 */
#endif
    if (EMU_CAM_ON) CAM3 = camSave;
    if (gfx_oje()) fogCover3();
    cgApply(&CGR[1]); fxApply(CGR[1].fx);   /* oje. 색 보정 = 3D 장면만 (2D · UI 는 그 위) */
    double gs0 = perf_now(); GPS[0] = GPF[2] ? gs0 - GPF[2] : 0;
    int plainTo = 0;   /* 합치지 않기로 한 묶음의 끝 — 그 안은 다시 셈하지 않고 하나씩 그림 */
    int pn = PIPDRAW ? 0 : gfx_pip_n(), pj = 0;   /* 장면 칸: 레이어 n 의 칸은 레이어 n 이하 오브젝트 뒤에 */
    for (int i = 0; i < dl.n2; i++) {   /* 2D 로 그릴 것만 (dl.v2) */
        if (dl.v2[i]->ui) { anyUi = 1; continue; }
        while (pj < pn && gfx_pip_layer(pj) < dl.v2[i]->layer) pipBlit(pj++);
        while (xi < xn && XO[xi]->ln < dl.v2[i]->layer) xdraw(XO[xi++], TX_d * TX_z);
        if (i >= plainTo && !tileOff && plainTile(dl.v2[i])) {
            int drawn, e = tileRun(dl.v2, i, dl.n2, vx, vy, vw, vh, &drawn);
            if (drawn) { i = e - 1; continue; }
            plainTo = e;
        }
        drawOB(dl.v2[i], vx, vy, vw, vh, 0);
    }
    while (pj < pn) pipBlit(pj++);
    vlineDraw2(); if (!gfx_oje()) o2Lights(&dl); ptcDraw2(); fogDraw2();   /* dis.setParticle 입자 (오브젝트 위) */
    while (xi < xn) xdraw(XO[xi++], TX_d * TX_z);
    xpaint(XW_OWN, TX_d * TX_z);   /* 자체 층: 오브젝트 위 · UI 아래 */
    o2Bloom();   /* optix 2D 블룸 (UI 는 번지지 않음) */
    cgApply(&CGR[0]);   /* dis. 색 보정 = 오브젝트까지 (UI 는 그대로) */
    { double t_ = perf_now(); GPS[1] = t_ - gs0; gs0 = t_; }
    if (anyUi || XN[XW_UI]) {
        setView(1, &dl); vx = 0; vy = 0; vw = w / 2.0 / TX_d; vh = h / 2.0 / TX_d;
        for (int i = 0; i < dl.n2; i++) if (dl.v2[i]->ui) drawOB(dl.v2[i], vx, vy, vw, vh, 1);
        xpaint(XW_UI, TX_d);   /* UI 층: 화면에 고정 · UI 오브젝트 위 */
        setView(0, &dl);
    }
    GPS[2] = perf_now() - gs0;
    if (GFX_SHOW_COL) {
        for (int i = 0; i < dl.n; i++) { Obj *o = dl.v[i]; if (o->hasCol && !o->ui) { SDL_Color c = {0x4d, 0xe2, 0xb4, 255}; strokeBox(o, o->colOff, o->colSize, c); } }
        for (int i = 0; i < dl.n; i++) { Obj *o = dl.v[i]; if (o->hasTrig && !o->ui) { SDL_Color c = {0xff, 0xd1, 0x66, (Uint8)(o->isTrig ? 255 : 153)}; strokeBox(o, o->trigOff, o->trigSize, c); } }
    }
    { double oc[3], oh[3], oR[9]; int od = 0; if (gfx_emu_outline(oc, oh, oR, &od) && od == 2) {   /* Emulator 가 고른 2D 오브젝트 테두리 (주황) */
        if (oR[1]) setView(1, &dl);
        double a = oR[0] * D2R, ca = cos(a), sa = sin(a), L[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}}; SDL_FPoint pt[5];
        float q0x, q0y, q1x, q1y; w2s(oc[0], oc[1], &q0x, &q0y); w2s(oc[0] + 1, oc[1], &q1x, &q1y); double kpx = fmax(1e-6, fabs(q1x - q0x));   /* 화면 px / 세계 단위 */
        SDL_SetRenderDrawColor(ren, 255, 159, 67, 255);
        for (double t = 3; t <= 5.01; t += 0.5) {   /* 모양 바깥 3 ~ 5 px · 반 px 씩 (같은 색 모양 위에서도 보이게 — 예전엔 1 px 가 모서리에 겹쳐 안 보임) */
            for (int k = 0; k < 5; k++) { double x = L[k][0] * (oh[0] + t / kpx), y = L[k][1] * (oh[1] + t / kpx); w2s(oc[0] + x * ca - y * sa, oc[1] + x * sa + y * ca, &pt[k].x, &pt[k].y); }
            SDL_RenderDrawLinesF(ren, pt, 5); }
        if (EMU_EDIT) { double gp[3], gR[9], gs[3], gr[3]; int gd = 0; if (gfx_emu_pivot(gp, gR, gs, gr, &gd) && (gd == 2 || gd == 5)) { float cx, cy; w2s(gp[0], gp[1], &cx, &cy); gzDraw2(cx, cy, TX_z * TX_d, gr[2]); } }
        if (oR[1]) setView(0, &dl);
    } }
#ifndef JB_WASM
    if (EMU_NGLOW || EMU_OVL || EMU_NMSEL) {   /* 2D 오브젝트 발광 (돌린 네모) */
        Obj *gv[256]; int gc[256], gn = gfx_emu_glow(gv, gc, 256);
        for (int i = 0; i < gn; i++) { Obj *o = gv[i]; if (o->kind == OK_M3D || o->kind == OK_F3D) continue;
            double oc[3], oh[3], oR[9]; int od = 0; const char *keep = EMU_OUTLINE; EMU_OUTLINE = o->id; int ok = gfx_emu_outline(oc, oh, oR, &od) && od == 2; EMU_OUTLINE = keep; if (!ok) continue;   /* 테두리와 같은 상자 (글자 높이 · 어긋남 포함) */
            if (oR[1]) setView(1, &dl);
            double a = oR[0] * D2R, ca = cos(a), sa = sin(a); SDL_FPoint P[4];
            for (int k = 0; k < 4; k++) { double x = (k == 1 || k == 2 ? oh[0] : -oh[0]), y = (k >= 2 ? oh[1] : -oh[1]); w2s(oc[0] + x * ca - y * sa, oc[1] + x * sa + y * ca, &P[k].x, &P[k].y); }
            emuGlowDraw(P, 4, gc[i]);
            if (oR[1]) setView(0, &dl);
        }
    }
    if (EMU_EDIT) gtmDraw();
    ovlDraw();
#endif
    (void)errShown; GPF[1] = GPF[2] ? perf_now() - GPF[2] : 0; GPF[2] = 0;
    { static int st = -1; if (st < 0) st = getenv("JDH_R3_STATS") != NULL;
      if (st) { GP_MS[2] += perf_now() - gp0; GP_MS[3] += perf_now() - gpA; GP_N++; static double t0; if (!t0) t0 = gpA;
        if (gpA - t0 > 2000) { fprintf(stderr, "[paint] 목록 %.2f · 3D %.2f · 2D 등 %.2f · 합 %.2f ms\n", GP_MS[0] / GP_N, GP_MS[1] / GP_N, GP_MS[2] / GP_N, GP_MS[3] / GP_N); t0 = gpA; GP_N = 0; for (int q = 0; q < 4; q++) GP_MS[q] = 0; } } }
}
/* ---------- PageJaw: 웹페이지를 창 안에 (EXE · Dev. ▶) — HTML · APK 는 jbw.mjs 가 진짜 HTML 요소로 ----------
 *   가운데 단 (최대 720 px · 양옆 24 px) · 위에서 아래로 · 휠 · 끌기 · PageUp/Down · Home/End 로 스크롤 · 단추 · 링크는 누르면
 *   addCanvas 칸 = 게임 화면 (그 칸 크기의 판에 그린 뒤 붙임 · 마우스는 그 칸 안에서만 게임으로) */
#ifndef JB_WASM
typedef struct { int it, kind; char *t, *url, *id; double x, y, w, h, em; char col[16]; } PgBox;   /* 줄 하나 · 단추 · 그림 · 칸 (페이지 좌표 px) */
static PgBox *PB; static int NPB; static int pbSeq = -1, pbW = -1; static double pgScroll, pgH, pgDragY, pgDragS; static int pgDrag, pgPress = -1, pgCap, pgScrollSeq;
static struct { char *key; TextImg ti; } *PTC; static int NPTC;   /* 글자 그림 캐시 */
static struct { char *path; Img *im; } *PIC; static int NPIC;     /* 그림 캐시 */
static SDL_Texture *PCVT; static int PCVW, PCVH; static char *pgTitleNow;
static void pbClear(void) { for (int i = 0; i < NPB; i++) { free(PB[i].t); free(PB[i].url); free(PB[i].id); } NPB = 0; for (int i = 0; i < NPTC; i++) { free(PTC[i].key); tiFree(&PTC[i].ti); } NPTC = 0; }
static PgBox *pbAdd(void) { static int cap; if (NPB == cap) { cap = cap ? cap * 2 : 64; PB = jb_realloc(PB, sizeof(PgBox) * cap); } PgBox *b = &PB[NPB++]; memset(b, 0, sizeof *b); b->it = -1; return b; }
static double pgTextW(const char *t, double em) { return lineMeasure(t, em).width; }
static Img *pgImg(const char *path) {
    for (int i = 0; i < NPIC; i++) if (!strcmp(PIC[i].path, path)) return PIC[i].im;
    PIC = jb_realloc(PIC, sizeof(*PIC) * (NPIC + 1)); PIC[NPIC].path = jb_strdup(path); int w = 0, h = 0, f = 0; PIC[NPIC].im = rd_image(PIC[NPIC].path, &w, &h, &f); return PIC[NPIC++].im;
}
static void pgWrap(int it, int kind, const char *text, const char *url, const char *id, const char *color, double x0, double colW, double *y, double em, double lh) {
    const char *p = text; if (!*p) { *y += lh; return; }
    while (*p) {   /* 줄바꿈 (\n) · 띄어쓰기에서 자름 · 띄어쓰기 없이 길면 글자에서 */
        const char *nl = strchr(p, '\n'); size_t para = nl ? (size_t)(nl - p) : strlen(p);
        const char *e = p + para; const char *q = p;
        do {
            const char *best = NULL, *r = q; char *buf = NULL;
            while (r < e) {   /* 다음 띄어쓰기까지 */
                const char *sp = r; while (sp < e && *sp != ' ') sp++;
                buf = jb_strndup(q, (size_t)(sp - q)); double w = pgTextW(buf, em); free(buf);
                if (w <= colW || !best) { if (w > colW && !best) { /* 한 낱말이 단보다 김: 글자에서 자름 */
                        const char *c = q, *last = q; while (c < sp) { const char *c2 = c; u8next(&c2); char *b2 = jb_strndup(q, (size_t)(c2 - q)); double w2 = pgTextW(b2, em); free(b2); if (w2 > colW && last > q) break; last = c2; c = c2; }
                        best = last; break; }
                    best = sp; r = sp < e ? sp + 1 : sp; if (sp >= e) break; }
                else break;
            }
            if (!best || best == q) best = e;
            PgBox *b = pbAdd(); b->it = it; b->kind = kind; b->t = jb_strndup(q, (size_t)(best - q)); b->url = url ? jb_strdup(url) : NULL; b->id = id ? jb_strdup(id) : NULL;
            snprintf(b->col, sizeof b->col, "%s", color); b->em = em; b->x = x0; b->y = *y; b->w = pgTextW(b->t, em); b->h = lh; *y += lh;
            q = best; while (q < e && *q == ' ') q++;
        } while (q < e);
        p = nl ? nl + 1 : e; if (nl && !*p) *y += lh;
    }
}
static void pgLayout(int W, double k) {   /* 잠근 채로 (pg_lock) */
    pbClear(); int n; PgItem *it = pg_items(&n);
    double colW = fmin(W - 48 * k, 720 * k), x0 = (W - colW) / 2, y = 32 * k;
    if (colW < 40 * k) { colW = W - 8 * k; x0 = 4 * k; }
    for (int i = 0; i < n; i++) {
        PgItem *I = &it[i]; const char *fg = I->color ? I->color : pg_fg();
        if (I->k == PG_TITLE) { pgWrap(i, PG_TITLE, I->text ? I->text : "", NULL, I->id, fg, x0, colW, &y, 32 * k, 44 * k); y += 12 * k; }
        else if (I->k == PG_TEXT) { pgWrap(i, PG_TEXT, I->text ? I->text : "", NULL, I->id, fg, x0, colW, &y, 17 * k, 27 * k); y += 12 * k; }
        else if (I->k == PG_LINK) { pgWrap(i, PG_LINK, I->text ? I->text : "", I->url, I->id, I->color ? I->color : "#0969da", x0, colW, &y, 17 * k, 27 * k); y += 12 * k; }
        else if (I->k == PG_BUTTON) {
            double em = 16 * k, tw = pgTextW(I->text ? I->text : "", em); PgBox *b = pbAdd(); b->it = i; b->kind = PG_BUTTON; b->t = jb_strdup(I->text ? I->text : ""); b->id = jb_strdup(I->id);
            snprintf(b->col, sizeof b->col, "%s", I->color ? I->color : "#2f81f7"); b->em = em; b->x = x0; b->y = y; b->w = fmin(colW, tw + 36 * k); b->h = 40 * k; y += 40 * k + 14 * k;
        } else if (I->k == PG_SPACE) y += I->h * k;
        else if (I->k == PG_IMAGE) {
            Img *im = pgImg(I->url); double iw = im && !im->failed ? im->w : 320, ih = im && !im->failed ? im->h : 60;
            double w = (I->w > 0 ? I->w : iw) * k; if (w > colW) w = colW; double h = ih * w / fmax(1, iw);
            PgBox *b = pbAdd(); b->it = i; b->kind = PG_IMAGE; b->url = jb_strdup(I->url); b->x = x0; b->y = y; b->w = w; b->h = h; y += h + 14 * k;
        } else if (I->k == PG_CANVAS) {
            double w = I->w * k, h = I->h * k; if (w > colW) { h *= colW / w; w = colW; }
            PgBox *b = pbAdd(); b->it = i; b->kind = PG_CANVAS; b->id = jb_strdup(I->id); b->x = x0 + (colW - w) / 2; b->y = y; b->w = w; b->h = h; y += h + 14 * k;
        }
    }
    pgH = y + 32 * k;
}
static TextImg *pgText(const char *t, double em, const char *color) {
    FK fk = fontK(); char *key = jb_fmt("%s\x01%.3f\x01%s", t, em, color);
    for (int i = 0; i < NPTC; i++) if (!strcmp(PTC[i].key, key)) { free(key); return &PTC[i].ti; }
    PTC = jb_realloc(PTC, sizeof(*PTC) * (NPTC + 1)); PTC[NPTC].key = key; memset(&PTC[NPTC].ti, 0, sizeof(TextImg));
    textImgMake(&PTC[NPTC].ti, t, em * fk.k, color, 0, 1, 1); return &PTC[NPTC++].ti;
}
static void pgTextDraw(const PgBox *b, double sy, const char *color) {
    TextImg *T = pgText(b->t, b->em, color); if (!T->tex) return;
    double cx = b->x + b->w / 2, cy = b->y - sy + b->h / 2; SDL_FRect d = {(float)(cx - T->W / 2.0), (float)(cy - T->H / 2.0), (float)T->W, (float)T->H};
    SDL_SetTextureAlphaMod(T->tex, 255); SDL_SetTextureColorMod(T->tex, 255, 255, 255); SDL_RenderCopyF(ren, T->tex, NULL, &d);
}
static int pgHit(double x, double y) {   /* 창 픽셀 → 누를 수 있는 것 (단추 · 링크 · 게임 칸) */
    for (int i = 0; i < NPB; i++) { PgBox *b = &PB[i]; if (b->kind != PG_BUTTON && b->kind != PG_LINK && b->kind != PG_CANVAS) continue;
        if (x >= b->x && x < b->x + b->w && y >= b->y - pgScroll && y < b->y - pgScroll + b->h) return i; }
    return -1;
}
static double pgMaxScroll(void) { int ow, oh; SDL_GetRendererOutputSize(ren, &ow, &oh); return fmax(0, pgH - oh); }
static void pgScrollBy(double d) { pgScroll = fmax(0, fmin(pgMaxScroll(), pgScroll + d)); }
/* 페이지 좌표 (pcd · 페이지 px · 맨 위 · 왼쪽 = 0 · 아래로 +) ↔ 게임 칸 화면 단위: 페이지 x = A + B · 단위 x · y = C − B · 단위 y
 *   rd_pcd(m): m[0..2] = 화면 단위 (UI) A B C · m[3..5] = 세계 (카메라 반영) · Emulator · LayerCake 가 「페이지 좌표」 로 보여 줄 때 씀 */
static struct { int on; double x, y, w, h, k, u; char last[200]; } PCD;
int gfx_cam_now(double *x, double *y, double *z);
int rd_pcd(double *m) {
    if (!PCD.on) return 0;
    double B = PCD.u / PCD.k, A = (PCD.x + PCD.w / 2) / PCD.k, C = (PCD.y + PCD.h / 2) / PCD.k, cx = 0, cy = 0, cz = 1;
    if (!gfx_cam_now(&cx, &cy, &cz)) { cx = cy = 0; cz = 1; }
    m[0] = A; m[1] = B; m[2] = C; m[3] = A - cx * cz * B; m[4] = cz * B; m[5] = C + cy * cz * B; return 1;
}
static void pcdFile(void) {   /* Dev. 에서 띄운 게임만 (JDH_RUN_PCD · Emulator 가 넣음): LayerCake 가 실행을 마친 뒤에도 페이지 좌표로 보여 줄 수 있게 — 바뀔 때만 씀 */
    static const char *f; static int got; if (!got) { got = 1; f = getenv("JDH_RUN_PCD"); } if (!f || !*f) return;
    double m[6]; if (!rd_pcd(m)) return; char b[200]; snprintf(b, sizeof b, "pcd 1\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\n", m[0], m[1], m[2], m[3], m[4], m[5]);
    if (!strcmp(b, PCD.last)) return; snprintf(PCD.last, sizeof PCD.last, "%s", b); FILE *o = fopen(f, "wb"); if (o) { fputs(b, o); fclose(o); }
}
static void pagePaint(void) {
    int W, H; SDL_GetRendererOutputSize(ren, &W, &H); double k = dpiScale();
    pg_lock();
    if (pg_seq() != pbSeq || W != pbW) { pgLayout(W, k); pbSeq = pg_seq(); pbW = W; }
    { const char *t = pg_title(); if (t && win && (!pgTitleNow || strcmp(t, pgTitleNow))) { free(pgTitleNow); pgTitleNow = jb_strdup(t); SDL_SetWindowTitle(win, t); } }
    { int sq; const char *sid = pg_scroll_req(&sq); if (sq != pgScrollSeq) { pgScrollSeq = sq; for (int i = 0; sid && i < NPB; i++) if (PB[i].id && !strcmp(PB[i].id, sid)) { pgScroll = 0; pgScrollBy(PB[i].y - 16 * k); break; } } }
    pgScroll = fmax(0, fmin(pgMaxScroll(), pgScroll));
    pg_view_set(0, H > 0 ? pgScroll / H : 0, 0, (int)lround(pgScroll / k));   /* pj.viewingY = 스크롤 / 창 높이 · pcdY = 스크롤 (페이지 px) — 가로 스크롤은 없음 → X 0 */
    PgBox *cv = NULL; for (int i = 0; i < NPB; i++) if (PB[i].kind == PG_CANVAS) cv = &PB[i];
    if (cv) {   /* 게임 화면: 칸 크기의 판에 그림 */
        int cw = (int)fmax(16, cv->w + .5), ch = (int)fmax(16, cv->h + .5);
        if (!PCVT || PCVW != cw || PCVH != ch) { if (PCVT) SDL_DestroyTexture(PCVT); PCVT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, cw, ch); PCVW = cw; PCVH = ch; }
        PGV.x = (int)cv->x; PGV.y = (int)(cv->y - pgScroll); PGV.w = cw; PGV.h = ch;
        if (PCVT && SDL_SetRenderTarget(ren, PCVT) == 0) { PGV.on = 1; gamePaint(); PGV.on = 0; SDL_SetRenderTarget(ren, NULL); }
        PGV.on = 1; PCD.u = unitPx(); PGV.on = 0; PCD.x = cv->x; PCD.y = cv->y; PCD.w = cw; PCD.h = ch; PCD.k = k; PCD.on = 1; pcdFile();
    } else PCD.on = 0;
    int r, g, b; hexRGB(pg_bg(), &r, &g, &b); SDL_SetRenderDrawColor(ren, (Uint8)r, (Uint8)g, (Uint8)b, 255); SDL_RenderClear(ren);
    for (int i = 0; i < NPB; i++) {
        PgBox *B = &PB[i]; double y = B->y - pgScroll; if (y + B->h < 0 || y > H) continue;
        if (B->kind == PG_BUTTON) {
            SDL_Color c = col(B->col, 1); int hot = i == pgPress; SDL_SetRenderDrawColor(ren, (Uint8)(c.r * (hot ? .8 : 1)), (Uint8)(c.g * (hot ? .8 : 1)), (Uint8)(c.b * (hot ? .8 : 1)), 255);
            SDL_FRect R = {(float)B->x, (float)y, (float)B->w, (float)B->h}; SDL_RenderFillRectF(ren, &R);
            PgBox t = *B; t.w = pgTextW(B->t, B->em); t.x = B->x + (B->w - t.w) / 2; double lum = (0.299 * c.r + 0.587 * c.g + 0.114 * c.b) / 255; pgTextDraw(&t, pgScroll, lum > 0.6 ? "#1f2328" : "#ffffff");
        } else if (B->kind == PG_IMAGE) {
            Img *im = pgImg(B->url); SDL_Texture *t = im ? imgTex(im) : NULL; SDL_FRect R = {(float)B->x, (float)y, (float)B->w, (float)B->h};
            if (t) { SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); SDL_SetTextureAlphaMod(t, 255); SDL_SetTextureColorMod(t, 255, 255, 255); SDL_RenderCopyF(ren, t, NULL, &R); }
            else { SDL_SetRenderDrawColor(ren, 200, 200, 200, 255); SDL_RenderDrawRectF(ren, &R); }
        } else if (B->kind == PG_CANVAS) {
            SDL_FRect R = {(float)B->x, (float)y, (float)B->w, (float)B->h}; if (PCVT) SDL_RenderCopyF(ren, PCVT, NULL, &R);
        } else {
            pgTextDraw(B, pgScroll, B->col);
            if (B->kind == PG_LINK) { SDL_Color c = col(B->col, 1); SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255); SDL_FRect U = {(float)B->x, (float)(y + B->h * .82), (float)B->w, (float)fmax(1, k)}; SDL_RenderFillRectF(ren, &U); }
        }
    }
    if (pgH > H) {   /* 스크롤 막대 */
        double th = fmax(24 * k, H * H / pgH), ty = (H - th) * pgScroll / fmax(1, pgH - H);
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND); SDL_SetRenderDrawColor(ren, 128, 128, 128, 140); SDL_FRect R = {(float)(W - 8 * k), (float)ty, (float)(5 * k), (float)th}; SDL_RenderFillRectF(ren, &R);
    }
    pg_unlock();
}
/* 페이지 모드의 입력: 1 = 페이지가 씀 (게임에 안 넘김) · 0 = 게임으로 (게임 칸 안 · 키보드) */
static int pageEvent(SDL_Event *e) {
    int ww = 1, wh = 1, ow, oh; if (win) SDL_GetWindowSize(win, &ww, &wh); SDL_GetRendererOutputSize(ren, &ow, &oh); double sx = (double)ow / (ww ? ww : 1), sy = (double)oh / (wh ? wh : 1), k = dpiScale();
    int r = 0; pg_lock();
    if (e->type == SDL_MOUSEWHEEL) { int mx0, my0; SDL_GetMouseState(&mx0, &my0); int h = pgHit(mx0 * sx, my0 * sy); if (h >= 0 && PB[h].kind == PG_CANVAS) r = 0; else { double d = e->wheel.preciseY; if (e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d; pgScrollBy(-d * 60 * k); r = 1; } }
    else if (e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP || e->type == SDL_MOUSEMOTION) {
        double x = (e->type == SDL_MOUSEMOTION ? e->motion.x : e->button.x) * sx, y = (e->type == SDL_MOUSEMOTION ? e->motion.y : e->button.y) * sy; int h = pgHit(x, y);
        int inCv = h >= 0 && PB[h].kind == PG_CANVAS;
        if (e->type == SDL_MOUSEBUTTONDOWN) { if (inCv) { pgCap = 1; r = 0; } else { r = 1; if (e->button.button == SDL_BUTTON_LEFT) { pgPress = h; pgDrag = 1; pgDragY = y; pgDragS = pgScroll; } } }
        else if (e->type == SDL_MOUSEMOTION) { if (pgCap || (inCv && !pgDrag)) r = 0; else { r = 1; if (pgDrag && (e->motion.state & SDL_BUTTON_LMASK)) { if (fabs(y - pgDragY) > 6 * k) pgPress = -1; pgScroll = pgDragS; pgScrollBy(pgDragY - y); } } }
        else { if (pgCap) { pgCap = 0; r = 0; } else { r = 1;
                if (e->button.button == SDL_BUTTON_LEFT && pgPress >= 0 && pgPress == h) { PgBox *B = &PB[h]; char *id = B->id ? jb_strdup(B->id) : NULL, *url = B->url ? jb_strdup(B->url) : NULL; int kd = B->kind; pg_unlock();
                    if (kd == PG_BUTTON && id) pg_click(id); else if (kd == PG_LINK && url) rd_open_url(url); free(id); free(url); pg_lock(); }
                pgPress = -1; pgDrag = 0; } }
    } else if (e->type == SDL_FINGERDOWN || e->type == SDL_FINGERMOTION || e->type == SDL_FINGERUP) {
        double x = e->tfinger.x * ow, y = e->tfinger.y * oh; int h = pgHit(x, y), inCv = h >= 0 && PB[h].kind == PG_CANVAS;
        if (e->type == SDL_FINGERDOWN) { if (inCv) { pgCap = 1; r = 0; } else { pgDrag = 2; pgDragY = y; pgDragS = pgScroll; r = 1; } }
        else if (pgDrag == 2) { pgScroll = pgDragS; pgScrollBy(pgDragY - y); if (e->type == SDL_FINGERUP) pgDrag = 0; r = 1; }
        else { r = 0; if (e->type == SDL_FINGERUP) pgCap = 0; }
    } else if (e->type == SDL_KEYDOWN) {
        SDL_Keycode kc = e->key.keysym.sym; double pgStep = oh * .9;
        if (kc == SDLK_PAGEDOWN) { pgScrollBy(pgStep); r = 1; } else if (kc == SDLK_PAGEUP) { pgScrollBy(-pgStep); r = 1; }
    }
    pg_unlock(); return r;
}
#endif
void rd_paint(void) {
#ifndef JB_WASM
    if (FS_PEND && win) { FS_PEND = 0; SDL_SetWindowFullscreen(win, RT_OPT.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); }
#endif
    if (!opened || !ren) return;
#ifndef JB_WASM
    if (pg_on()) { pagePaint(); return; }
#endif
#ifndef JB_WASM
    {   /* 개발용 JDH_CPULOG=파일: 프레임마다 "시각 · 그리기 전체 ms · 그중 GL ms · 3D 시작까지 ms" (끊기는 프레임 찾기) */
        static int on = -1; static FILE *cf; if (on < 0) { const char *e = getenv("JDH_CPULOG"); on = e && *e && (cf = fopen(e, "w")) ? 1 : 0; }
        if (on) { double t0 = perf_now(); R3_MS[2] = 0; memset(TT, 0, sizeof TT); gamePaint(); fprintf(cf, "%.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f\n", t0, perf_now() - t0, R3_MS[2], R3_MS[0], R3_MS[1], SPK[1], SPK[2], SPK[3], TT[0], TT[1], TT[2], TT[3], TT[4], TT[5]); return; }
    }
#endif
    {   /* Emulator 장면 보기: 그림만 고른 장면으로 · 지금 켜진 장면이 아니면 왼쪽 위에 「장면 멈춤」 */
        extern int gfx_view_begin(void); extern void gfx_view_end(int); extern const char *gfx_view_frozen(void);
        const char *fz = gfx_view_frozen(); int vk = gfx_view_begin();
        if (vk < 0) pipPass();   /* 장면 칸들을 먼저 판에 (Emulator 장면 보기 중에는 그대로) */
        gamePaint();
        gfx_view_end(vk);
#ifndef JB_WASM
        if (fz) { static TextImg ti; char *t = jb_fmt("■ 장면 멈춤 — %s", fz); textImgMake(&ti, t, 18, "#ffffff", 0, 1, 1); free(t);
            if (ti.tex) { int pw, ph; pixSize(&pw, &ph); (void)ph; float k = (float)fmax(1, pw / 1280.0), x = 8 * k, y = 8 * k;
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND); SDL_SetRenderDrawColor(ren, 40, 90, 170, 215); SDL_FRect b = {x, y, (float)ti.W + 16 * k, (float)ti.H + 8 * k}; SDL_RenderFillRectF(ren, &b);
                SDL_FRect d = {x + 8 * k, y + 4 * k, (float)ti.W, (float)ti.H}; SDL_SetTextureAlphaMod(ti.tex, 255); SDL_RenderCopyF(ren, ti.tex, NULL, &d); } }
#endif
    }
}
void rd_present(void) { if (opened && ren) { double t = FL_ON > 0 ? perf_now() : 0; SDL_RenderPresent(ren);
#if defined(_WIN32) && !defined(JB_WASM)
    /* JDH_DWMFLUSH=1: 창 모드에서 GL vsync 대신 Windows 화면 합성기 (DWM) 박자에 맞춤 — GL vsync 와 DWM 합성이 따로 놀아 가끔 한 번 더 기다리는 것 시험용 */
    { static int dm = -1; static HRESULT (WINAPI *dwmFlush)(void); if (dm < 0) { dm = getenv("JDH_DWMFLUSH") != NULL; if (dm) { HMODULE h = LoadLibraryA("dwmapi.dll"); dwmFlush = h ? (HRESULT (WINAPI *)(void))GetProcAddress(h, "DwmFlush") : NULL; if (!dwmFlush) dm = 0; else SDL_RenderSetVSync(ren, 0); } }
      if (dm && !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN)) dwmFlush(); }
#endif
    if (FL_ON > 0) FL_PRES += perf_now() - t; } }
unsigned char *rd_read_pixels(int *pw, int *ph) {
    if (!opened || !ren) return NULL;
    int w, h; SDL_GetRendererOutputSize(ren, &w, &h); if (w <= 0 || h <= 0) return NULL;
    unsigned char *px = jb_alloc((size_t)w * h * 4);
    if (SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ABGR8888, px, w * 4)) { free(px); return NULL; }
    *pw = w; *ph = h; return px;
}
int rd_shot(const char *png) {
    if (!opened || !ren) return 0;
    int w, h; SDL_GetRendererOutputSize(ren, &w, &h);   /* 창 전체 (PageJaw 게임 칸이 있어도) */
    unsigned char *px = jb_alloc((size_t)w * h * 4);
    if (SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ABGR8888, px, w * 4)) { free(px); return 0; }
    size_t L = strlen(png); int bmp = L > 4 && (!strcmp(png + L - 4, ".bmp") || !strcmp(png + L - 4, ".BMP"));   /* .bmp = BMP (Emulator 플러그인이 LoadImage 로 읽음) */
    if (bmp) {   /* 24비트 (stb 의 32비트 BMP 는 V4 머리라 Windows LoadImage 가 못 읽음) */
        for (int i = 0, n = w * h; i < n; i++) { px[i * 3] = px[i * 4]; px[i * 3 + 1] = px[i * 4 + 1]; px[i * 3 + 2] = px[i * 4 + 2]; }
        int ok = stbi_write_bmp(png, w, h, 3, px); free(px); return ok;
    }
    int ok = stbi_write_png(png, w, h, 4, px, w * 4); free(px); return ok;
}
void rd_quit(void) { if (sdlInit) SDL_Quit(); }
/* 오류: 창이 있거나 묶은 게임(EXE)이면 메시지 상자로도 보여 줌 */
void rt_show_error(const char *file, int line, const char *msg) {
    if (!RT_OPT.box && !win) return;
    char *t = file && *file ? jb_fmt("%s:%d\n%s", file, line, msg) : jb_strdup(msg);
#ifdef JB_CONSOLE
    jbp_error(P.name && *P.name ? P.name : "Jawbreaker", t); return;
#endif
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, P.name && *P.name ? P.name : "Jawbreaker", t, win);
}

/* ---------- 타일맵 (.tl JSON) ---------- */
typedef struct J { int t; double n; char *s; struct J **a; char **k; int na; } J;   /* t: 0 null 1 num 2 str 3 arr 4 obj 5 bool */
static const char *jp;
static void jws(void) { while (*jp == ' ' || *jp == '\t' || *jp == '\n' || *jp == '\r') jp++; }
static J *jv(void);
static char *jstr(void) {
    if (*jp != '"') return NULL; jp++;
    size_t cap = 64, n = 0; char *s = jb_alloc(cap);
    while (*jp && *jp != '"') {
        if (n + 8 > cap) { cap *= 2; s = jb_realloc(s, cap); }
        if (*jp == '\\') { jp++; if (!*jp) break; char e = *jp++; if (e == 'n') s[n++] = '\n'; else if (e == 't') s[n++] = '\t'; else if (e == 'u') { for (int k = 0; k < 4 && *jp && *jp != '"'; k++) jp++; s[n++] = '?'; } else s[n++] = e; }
        else s[n++] = *jp++;
    }
    if (*jp == '"') jp++;
    s[n] = 0; return s;
}
static int jdeep;   /* 겹친 깊이 — 깨진 파일의 [[[[… 이 스택을 넘기지 않게 */
static J *jv1(void);
static J *jv(void) { if (jdeep >= 200) return NULL; jdeep++; J *j = jv1(); jdeep--; return j; }
static J *jv1(void) {
    jws(); J *j = jb_calloc(sizeof(J));
    if (*jp == '{') {
        jp++; j->t = 4; jws();
        if (*jp == '}') { jp++; return j; }
        for (;;) {
            jws(); char *k = jstr(); if (!k) return NULL; jws(); if (*jp != ':') return NULL; jp++;
            J *v = jv(); if (!v) return NULL;
            j->a = jb_realloc(j->a, sizeof(J*) * (j->na + 1)); j->k = jb_realloc(j->k, sizeof(char*) * (j->na + 1)); j->a[j->na] = v; j->k[j->na] = k; j->na++;
            jws(); if (*jp == ',') { jp++; continue; } if (*jp == '}') { jp++; break; } return NULL;
        }
        return j;
    }
    if (*jp == '[') {
        jp++; j->t = 3; jws();
        if (*jp == ']') { jp++; return j; }
        int cap = 0;
        for (;;) {
            J *v = NULL; const char *q = jp; while (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
            int neg = *q == '-', num = 0, nd = 0; const char *d = q + neg; while (*d >= '0' && *d <= '9' && nd < 5) { num = num * 10 + *d++ - '0'; nd++; }
            if (nd && nd < 5 && num < 1024 && !(neg && num != 1) && (*d == ',' || *d == ']')) {   /* 타일 번호 (-1 ~ 1023) 는 같은 값을 나눠 씀 — 칸마다 하나씩 만들면 큰 맵이 수백 MB */
                static J small[1025]; v = &small[neg ? 0 : num + 1]; v->t = 1; v->n = neg ? -1 : num; jp = d;
            } else v = jv();
            if (!v) return NULL; if (j->na == cap) { cap = cap ? cap * 2 : 4; j->a = jb_realloc(j->a, sizeof(J*) * cap); } j->a[j->na++] = v; jws(); if (*jp == ',') { jp++; continue; } if (*jp == ']') { jp++; break; } return NULL; }
        return j;
    }
    if (*jp == '"') { j->t = 2; j->s = jstr(); return j->s ? j : NULL; }
    if (!strncmp(jp, "true", 4)) { jp += 4; j->t = 5; j->n = 1; return j; }
    if (!strncmp(jp, "false", 5)) { jp += 5; j->t = 5; j->n = 0; return j; }
    if (!strncmp(jp, "null", 4)) { jp += 4; j->t = 0; return j; }
    char *e; j->n = strtod(jp, &e); if (e == jp) return NULL; jp = e; j->t = 1; return j;
}
