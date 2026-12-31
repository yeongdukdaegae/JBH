/* render/r09a_screen.c — 타일 · 색 조절 · 장면 칸 · 오브젝트 차례대로 그리기
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
static double errShown;

/* ---------- 격자 타일 합치기 (그릴 때만 · 0.9.3c) ----------
 *   그리기 목록에서 이어진 '평범한 사각형' (텍스쳐 · 회전 · 빛 번짐 · 덧칠 · 넛지 없음) 이 같은 레이어 · 같은 크기 ·
 *     같은 격자 (크기 간격) 에
 *   칸이 겹치지 않게 놓여 있으면 (오브젝트로 만든 타일맵) 서로 겹치지 않으므로 그리는 차례를 바꿔도 화면이 같음 →
 *   같은 색 · 투명도끼리 직사각형으로 합쳐 큰 사각형 하나로 그림. 합친 결과는 (첫 오브젝트 · 개수 · 칸 · 색의 해시)
 *     로 기억해 바뀌지 않으면 다시 셈하지 않음 */
static int plainTile(Obj *o) {
    return o->kind == OK_RECT && !o->ui && !o->bm && !o->afi && !opx2f(opx2scn())[1] && !o->soft &&
           !(o->hasTex && o->tex.ref) && o->angle == 0 && !(o->hasGlow && o->glowS > 0) && !(o->hasOv && o->ovA > 0) &&
           !o->hasNud && o->alpha != 0 && o->scale[0] != 0 && o->scale[1] != 0;
}

typedef struct {
    uint32_t c;
    int x, y, w, h;
} TRect;

typedef struct {
    uint32_t c;
    int x, y;
} TCell;

typedef struct {
    Obj *o;
    double x, y, w, h;
    char color[8];
    int alpha, layer;
} TSnap; /* 합칠 때 본 그 오브젝트의 모습 */

typedef struct {
    Obj *first;
    int n;
    TSnap *snap;
    TRect *r;
    int nr;
    unsigned age;
    int miss;
    long missF;
    long offUntil;
} TCache;

static int tileOff = -1; /* JDH_NO_TILE_MERGE=1 = 합치지 않음 (비교 시험용) */
static TCache TC[16];
static unsigned tcAge;
static long tcFrame;
static TCell *tCell;
static int capCell;
static uint64_t *tSet;
static int capSet;

static uint64_t mix64(uint64_t z) {
    z += 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static int cellCmp(const void *a, const void *b) {
    const TCell *p = a, *q = b;
    if (p->c != q->c) return p->c < q->c ? -1 : 1;
    if (p->y != q->y) return p->y < q->y ? -1 : 1;
    return (p->x > q->x) - (p->x < q->x);
}

static int spanCmp(const void *a, const void *b) {
    const TRect *p = a, *q = b;
    if (p->c != q->c) return p->c < q->c ? -1 : 1;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    if (p->w != q->w) return p->w < q->w ? -1 : 1;
    return (p->y > q->y) - (p->y < q->y);
}

static int snapSame(const TSnap *q, Obj *o) {
    return q->o == o && plainTile(o) && o->pos[0] == q->x && o->pos[1] == q->y && o->scale[0] == q->w &&
           o->scale[1] == q->h && o->alpha == q->alpha && o->layer == q->layer && !memcmp(ocol(o), q->color, 8);
}

static void tileDraw(TCache *E, double vx, double vy, double vw, double vh) {
    TSnap *f = &E->snap[0];
    double w = fabs(f->w), h = fabs(f->h), ox = f->x, oy = f->y;
    for (int k = 0; k < E->nr; k++) {
        TRect *r = &E->r[k];
        double W = r->w * w, H = r->h * h, cx = ox + (r->x + (r->w - 1) / 2.0) * w,
               cy = oy + (r->y + (r->h - 1) / 2.0) * h;
        if (fabs(cx - vx) - W / 2 > vw || fabs(cy - vy) - H / 2 > vh) continue;
        SDL_Color c = {(Uint8)(r->c >> 24), (Uint8)(r->c >> 16), (Uint8)(r->c >> 8), (Uint8)r->c};
        fillRectW(cx, cy, W, H, 0, c);
    }
}

/* 돌려줌 = 이 묶음의 끝 (i 면 묶음 아님) · *drawn = 합쳐서 그렸는지 (0 이면 부른 쪽이 i..끝-1 을 하나씩 그림 — 다음
 * 오브젝트에서 다시 셈하지 않도록) */
static int tileRun(Obj **v, int i, int n, double vx, double vy, double vw, double vh, int *drawn) {
    Obj *f = v[i];
    *drawn = 0;
    if (i + 16 > n) return i;
    /* ① 지난번 합친 것이 그대로면 (같은 오브젝트 · 같은 자리 · 크기 · 색) 그 결과로 그림 — 칸 모양을 다시 셈하지 않음 */
    TCache *E = NULL;
    for (int k = 0; k < 16; k++)
        if (TC[k].first == f && (TC[k].r || TC[k].offUntil)) {
            E = &TC[k];
            break;
        }
    /* 매 프레임 바뀌는 (움직이는) 묶음은 잠시 합치지 않음 — 지난번 길이만큼 그냥 그림 */
    if (E && E->offUntil > tcFrame) return i + E->n <= n ? i + E->n : n;
    if (E && E->r && i + E->n <= n) {
        int ok = 1;
        for (int k = 0; k < E->n; k++)
            if (!snapSame(&E->snap[k], v[i + k])) {
                ok = 0;
                break;
            }
        if (ok) {
            E->age = ++tcAge;
            E->miss = 0;
            tileDraw(E, vx, vy, vw, vh);
            *drawn = 1;
            return i + E->n;
        }
    }
    /* ② 새로 셈: 이어진 평범한 사각형 중 같은 레이어 · 크기 · 격자이고 칸이 겹치지 않는 데까지 */
    double w = fabs(f->scale[0]), h = fabs(f->scale[1]), ox = f->pos[0], oy = f->pos[1];
    int layer = f->layer;
    int lim = n - i;
    if (capCell < lim) {
        capCell = lim + 256;
        tCell = jb_realloc(tCell, sizeof(TCell) * capCell);
    }
    int ss = 64;
    while (ss < lim * 2) ss <<= 1;
    if (capSet < ss) {
        capSet = ss;
        tSet = jb_realloc(tSet, sizeof(uint64_t) * capSet);
    }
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
        while (tSet[slot]) {
            if (tSet[slot] == key) {
                dup = 1;
                break;
            }
            slot = (slot + 1) & (ss - 1);
        }
        if (dup) break; /* 같은 칸에 둘 = 겹침 → 차례가 중요하므로 여기서 끊음 */
        tSet[slot] = key;
        SDL_Color c = col(ocol(o), o->alpha < 0 ? 1 : o->alpha / 255.0);
        tCell[nc].c = (uint32_t)c.r << 24 | (uint32_t)c.g << 16 | (uint32_t)c.b << 8 | c.a;
        tCell[nc].x = ix;
        tCell[nc].y = iy;
        nc++;
    }
    if (nc < 16) return i;
    int miss = 0;
    long missF = 0;
    if (E) {
        miss = E->missF == tcFrame - 1 ? E->miss + 1 : 1;
        missF = tcFrame;
    }
    if (!E)
        for (int k = 0; k < 16; k++)
            if (!E || TC[k].age < E->age) E = &TC[k];
    free(E->r);
    free(E->snap);
    memset(E, 0, sizeof *E);
    E->first = f;
    E->miss = miss;
    E->missF = missF ? missF : tcFrame;
    E->age = ++tcAge;
    if (miss >= 4) {
        E->offUntil = tcFrame + 120;
        E->n = nc;
        return j;
    } /* 4 프레임 연속 바뀜 → 2 초 동안 그냥 그림 */
    E->n = nc;
    E->snap = jb_alloc(sizeof(TSnap) * nc);
    for (int k = 0; k < nc; k++) {
        Obj *o = v[i + k];
        TSnap *q = &E->snap[k];
        q->o = o;
        q->x = o->pos[0];
        q->y = o->pos[1];
        q->w = o->scale[0];
        q->h = o->scale[1];
        memcpy(q->color, ocol(o), 8);
        q->alpha = o->alpha;
        q->layer = o->layer;
    }
    qsort(tCell, nc, sizeof(TCell), cellCmp);
    TRect *sp = jb_alloc(sizeof(TRect) * nc);
    int ns = 0; /* 가로로 이어진 칸 */
    for (int k = 0; k < nc;) {
        int e = k + 1;
        while (e < nc && tCell[e].c == tCell[k].c && tCell[e].y == tCell[k].y && tCell[e].x == tCell[e - 1].x + 1) e++;
        sp[ns].c = tCell[k].c;
        sp[ns].x = tCell[k].x;
        sp[ns].y = tCell[k].y;
        sp[ns].w = e - k;
        sp[ns].h = 1;
        ns++;
        k = e;
    }
    qsort(sp, ns, sizeof(TRect), spanCmp); /* 같은 (색 · x · 폭) 이 세로로 이어지면 합침 */
    int nr = 0;
    for (int k = 0; k < ns; k++) {
        if (nr && sp[nr - 1].c == sp[k].c && sp[nr - 1].x == sp[k].x && sp[nr - 1].w == sp[k].w &&
            sp[nr - 1].y + sp[nr - 1].h == sp[k].y)
            sp[nr - 1].h++;
        else sp[nr++] = sp[k];
    }
    E->r = sp;
    E->nr = nr;
    tileDraw(E, vx, vy, vw, vh);
    *drawn = 1;
    return j;
}
#ifdef JB_WASM
__attribute__((import_module("jbwg"), import_name("cg"))) int jbwg_cg(const float *p);
__attribute__((import_module("jbwg"), import_name("fx"))) int jbwg_fx(int id, const char *src, int n, float t,
                                                                      char *err, int cap);
#else
static void cgCpu(const ColGrade *C) { /* 색 보정 — GPU 가 없을 때: 화면을 읽어 CPU 로 고쳐 다시 그림 */
    int w = 0, h = 0;
    SDL_Texture *tg = SDL_GetRenderTarget(ren);
    if (tg) {
        if (SDL_QueryTexture(tg, NULL, NULL, &w, &h)) return;
    } else if (SDL_GetRendererOutputSize(ren, &w, &h)) return;
    if (w < 1 || h < 1 || (long)w * h > 16L * 1024 * 1024) return;
    static unsigned char *px;
    static long cap;
    static SDL_Texture *tx;
    static int tw, th;
    if ((long)w * h * 4 > cap) {
        cap = (long)w * h * 4;
        px = jb_realloc(px, (size_t)cap);
    }
    float sx = 1, sy = 1;
    SDL_RenderGetScale(ren, &sx, &sy);
    SDL_RenderSetScale(ren, 1, 1);
    SDL_Rect vpo;
    SDL_RenderGetViewport(ren, &vpo);
    SDL_RenderSetViewport(ren, NULL);
    if (SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ABGR8888, px, w * 4)) goto out;
    {
        static float G[1024];
        static float lg = -1;
        if (lg != C->g) {
            for (int i = 0; i < 1024; i++) G[i] = powf(i / 1023.0f, 1 / C->g);
            lg = C->g;
        }
        float wr = 1 + 0.2f * C->w, wg = 1 + 0.03f * C->w, wb = 1 - 0.2f * C->w, tk = C->tk;
        for (int y = 0; y < h; y++) {
            unsigned char *p = px + (size_t)y * w * 4;
            float vy = (y + 0.5f) / h - 0.5f;
            for (int x = 0; x < w; x++, p += 4) {
                float c[3];
                for (int k = 0; k < 3; k++) c[k] = ((p[k] / 255.0f) * C->b - 0.5f) * C->c + 0.5f;
                float l = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
                for (int k = 0; k < 3; k++) c[k] = l + (c[k] - l) * C->s;
                c[0] *= wr;
                c[1] *= wg;
                c[2] *= wb;
                float v = 1;
                if (C->vk > 0) {
                    float vx = (x + 0.5f) / w - 0.5f, d = sqrtf(vx * vx + vy * vy) * 1.41421f, t = (d - C->vr) / 0.6f;
                    t = t < 0 ? 0 : t > 1 ? 1 : t;
                    v = 1 - C->vk * t * t * (3 - 2 * t);
                }
                for (int k = 0; k < 3; k++) {
                    float q = c[k] < 0 ? 0 : c[k] > 1 ? 1 : c[k];
                    q = G[(int)(q * 1023 + 0.5f)];
                    q = q + (q * C->t[k] - q) * tk;
                    q *= v;
                    p[k] = (unsigned char)(q < 0 ? 0 : q > 1 ? 255 : q * 255 + 0.5f);
                }
            }
        }
    }
    if (!tx || tw != w || th != h) {
        if (tx) SDL_DestroyTexture(tx);
        tx = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        tw = w;
        th = h;
        if (tx) SDL_SetTextureBlendMode(tx, SDL_BLENDMODE_NONE);
    }
    if (tx && !SDL_UpdateTexture(tx, NULL, px, w * 4)) SDL_RenderCopy(ren, tx, NULL, NULL);
out:
    SDL_RenderSetViewport(ren, &vpo);
    SDL_RenderSetScale(ren, sx, sy);
}
#endif
static void cgApply(const ColGrade *C) {
    if (!C->on) return;
    {
        static int off = -1;
        if (off < 0) off = getenv("JDH_NOCOLOR") != NULL;
        if (off) return;
    }
#ifdef JB_WASM
    float p[12] = {C->b, C->c, C->s, C->w, C->g, C->tk, C->vk, C->vr, C->t[0], C->t[1], C->t[2], 0};
    jbwg_cg(p);
#else
    if (GLON && G.UseProgram && cgGL(C, 0, 0)) return;
    cgCpu(C);
#endif
}

/* ---------- 사용자 셰이더 (oje.setShader("파일")) — 다 그린 3D 화면을 파일의 GLSL 함수로 한 번 고쳐 그림 (GPU
 *   그리기만) ----------
 *   파일 = vec3 shader(vec3 color, vec2 uv) { … }  (color = 그 화소 색 · uv = 0 ~ 1 · 왼쪽 아래가 0, 0)
 *   쓸 수 있는 것: screen(uv) = 화면의 다른 자리 색 · size = 화면 크기 (화소) · time = 흐른 초 (쓰면 매 프레임 다시
 *     그림) · 오류 줄 번호 = 파일의 줄 */
static void fxApply(const char *path) {
    static struct {
        const char *path;
        unsigned p;
        int bad, anim;
    } FX[16];

    static int nFX;
    if (!path || !*path) return;
    size_t len = 0;
    int k = 0;
    while (k < nFX && FX[k].path != path) k++;
    if (k == nFX) {
        const unsigned char *b = proj_bytes(path, &len);
        if (!b) return;
        if (nFX == 16) {
            nFX = 0;
            k = 0;
        }
        nFX++;
        FX[k].path = path;
        FX[k].p = 0;
        FX[k].bad = 0;
        char *u = jb_alloc(len + 1), er[1200] = "";
        memcpy(u, b, len);
        u[len] = 0;
        if ((unsigned char)u[0] == 0xEF && len >= 3) memset(u, ' ', 3);
        FX[k].anim = strstr(u, "time") != NULL;
#ifdef JB_WASM
        if (!GLON) FX[k].bad = 2;
        else if (!jbwg_fx(k, u, (int)strlen(u), 0, er, sizeof er)) FX[k].bad = 1;
#else
        if (!GLON || !G.UseProgram || !rtGLInit()) FX[k].bad = 2;
        else {
            static const char *A =
                "#version 120\nuniform sampler2D uS; uniform vec4 uVp; uniform vec2 size; "
                "uniform float time;\nvec3 screen(vec2 uv) { return texture2D(uS, clamp(uv, 0.0, 1.0)).rgb; }\n#line 0\n";
            static const char *Z = "\nvoid main() { vec2 uv = (gl_FragCoord.xy - uVp.xy) / uVp.zw; "
                                   "gl_FragColor = vec4(clamp(shader(texture2D(uS, uv).rgb, uv), 0.0, 1.0), 1.0); }\n";
            char *f = jb_alloc(strlen(A) + strlen(u) + strlen(Z) + 1);
            strcpy(f, A);
            strcat(f, u);
            strcat(f, Z);
            const char *fs = f;
            GLuint x = G.CreateShader(GL_FRAGMENT_SHADER);
            G.ShaderSource(x, 1, &fs, NULL);
            G.CompileShader(x);
            GLint ok = 0;
            G.GetShaderiv(x, GL_COMPILE_STATUS, &ok);
            if (!ok) {
                G.GetShaderInfoLog(x, sizeof er, NULL, er);
                FX[k].bad = 1;
            } else {
                FX[k].p = rtProg("#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n",
                                 f, 1);
                if (!FX[k].p) FX[k].bad = 1;
            }
            free(f);
        }
#endif
        free(u);
        if (FX[k].bad == 1) rt_sys("⚠ 셰이더 '%s' 을(를) 쓸 수 없어 셰이더 없이 그립니다\n%s", path, er);
        if (FX[k].bad == 2)
            rt_sys("⚠ 셰이더 '%s' 은(는) GPU 그리기에서만 됩니다 — glm.setGL(); 을 먼저 부르십시오", path);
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

/* ---------- 장면 칸 (can.setPIPScene) — 칸마다 그 장면을 판에 그려 두고 (rd_paint 앞) 2D 를 그릴 때 레이어 차례에
 *   붙임 ----------
 *   GL: 창의 뒤 화면 왼쪽 아래에 칸 크기로 그린 뒤 판으로 베낌 (SDL 판에 직접 그리면 GL 3D 가 위아래 뒤집힘 · 깊이
 *     버퍼도 없음) → 붙일 때 위아래 뒤집기
 *   기본 그리기: SDL 판에 바로 · HTML (wasm) 은 아직 없음 */
extern int gfx_pip_n(void);
extern int gfx_pip_layer(int i);
extern int gfx_pip_info(int i, int *sc, float *r);
extern void gfx_pip_rect(int i, const float *r);
extern int gfx_pip_enter(int i);
extern void gfx_pip_leave(int t);

static struct {
    int sc, w, h, ok, flip;
    SDL_Texture *t;
} PIPT[8];

static int PIPDRAW;

static int pipTex(int sc) {
    int f = -1;
    for (int k = 0; k < 8; k++) {
        if (PIPT[k].t && PIPT[k].sc == sc) return k;
        if (!PIPT[k].t && f < 0) f = k;
    }
    if (f >= 0) {
        PIPT[f].sc = sc;
        PIPT[f].ok = 0;
    }
    return f;
}

static void pipBlit(int i) { /* 2D 고리 안 (view 0): 칸 자리를 세계 → 화면으로 · 판이 있으면 붙임 */
    int sc;
    float r[4];
    double p[2], s[2];
    extern int gfx_pip_geom(int i, int *sc, double *p, double *s);
    if (!gfx_pip_geom(i, &sc, p, s)) return;
    float x0, y0, x1, y1;
    w2s(p[0] - s[0] / 2, p[1] + s[1] / 2, &x0, &y0);
    w2s(p[0] + s[0] / 2, p[1] - s[1] / 2, &x1, &y1);
    r[0] = fminf(x0, x1);
    r[1] = fminf(y0, y1);
    r[2] = fabsf(x1 - x0);
    r[3] = fabsf(y1 - y0);
    gfx_pip_rect(i, r);
#ifndef JB_WASM /* HTML: 칸 그리기는 아직 없음 */
    int k = pipTex(sc);
    if (k < 0 || !PIPT[k].t || !PIPT[k].ok) {
        jdh__redraw();
        return;
    }
    SDL_FRect d = {r[0], r[1], r[2], r[3]};
    SDL_SetTextureAlphaMod(PIPT[k].t, 255);
    SDL_RenderCopyExF(ren, PIPT[k].t, NULL, &d, 0, NULL, PIPT[k].flip ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE);
#endif
}

static void gamePaint(void);

static void pipPass(void) {
#ifdef JB_WASM
    return;
#else
    int n = gfx_pip_n();
    if (!n || PIPDRAW) return;
    int W, H;
    SDL_GetRendererOutputSize(ren, &W, &H);
    static void(APIENTRY * cpTex)(GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei);
    if (GLON && !cpTex) *(void **)&cpTex = SDL_GL_GetProcAddress("glCopyTexSubImage2D");
    for (int i = 0; i < n; i++) {
        int sc;
        float r[4];
        if (!gfx_pip_info(i, &sc, r)) continue;
        int w = (int)lrintf(r[2]), h = (int)lrintf(r[3]);
        if (w < 8 || h < 8) continue;
        if (w > 4096) w = 4096;
        if (h > 4096) h = 4096;
        int gl = GLON && cpTex;
        if (gl) {
            if (w > W) w = W;
            if (h > H) h = H;
        }
        int k = pipTex(sc);
        if (k < 0) continue;
        if (!PIPT[k].t || PIPT[k].w != w || PIPT[k].h != h) {
            if (PIPT[k].t) SDL_DestroyTexture(PIPT[k].t);
            PIPT[k].t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
            PIPT[k].w = w;
            PIPT[k].h = h;
            PIPT[k].ok = 0;
            if (!PIPT[k].t) continue;
            SDL_SetTextureBlendMode(PIPT[k].t, SDL_BLENDMODE_NONE);
        }
        PIPDRAW = 1;
        int t = gfx_pip_enter(i);
        if (gl) {
            SDL_Rect vp = {0, H - h, w, h};
            SDL_RenderSetViewport(ren, &vp);
            gamePaint();
            SDL_RenderFlush(ren);
            float tw, th;
            if (!SDL_GL_BindTexture(PIPT[k].t, &tw, &th)) {
                cpTex(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
                SDL_GL_UnbindTexture(PIPT[k].t);
                PIPT[k].ok = 1;
                PIPT[k].flip = 1;
            }
            SDL_RenderSetViewport(ren, NULL);
        } else if (SDL_SetRenderTarget(ren, PIPT[k].t) == 0) {
            gamePaint();
            SDL_SetRenderTarget(ren, NULL);
            PIPT[k].ok = 1;
            PIPT[k].flip = 0;
        }
        gfx_pip_leave(t);
        PIPDRAW = 0;
    }
#endif
}

static double GP_MS[4];
static int GP_N; /* JDH_R3_STATS: 그리기 목록 · 3D · 나머지 (2D) ms */

static void gamePaint(void) {
    double gpA = perf_now();
    nLH = 0;
    if (tileOff < 0) tileOff = getenv("JDH_NO_TILE_MERGE") != NULL;
    tcFrame++;
    int r, g, b;
    hexRGB(bgNow, &r, &g, &b);
    SDL_SetRenderDrawColor(ren, (Uint8)r, (Uint8)g, (Uint8)b, 255);
    SDL_RenderClear(ren);
    double gp0 = perf_now();
    DrawList dl;
    gfx_draw_list(&dl);
    afTick();
    GP_MS[0] += perf_now() - gp0;
    GPF[0] = perf_now() - gpA;
    int w, h;
    pixSize(&w, &h);
    setView(0, &dl);
    double vx = TX_cx, vy = TX_cy, vw = w / 2.0 / TX_d / TX_z, vh = h / 2.0 / TX_d / TX_z;
    int anyUi = 0;
    /* 사용자 라이브러리의 오브젝트 층: 레이어 번호가 n 인 것은 번호가 n 이하인 오브젝트를 다 그린 뒤에 */
    int xn = XN[XW_OBJ] ? xobjList() : 0, xi = 0;
    /* Emulator 자유 시점 — 그릴 때만 바꿔 끼움 (게임의 카메라 값은 그대로) */
    Cam3 camSave;
    if (EMU_CAM_ON) {
        camSave = CAM3;
        CAM3 = EMU_CAM;
    }
    /* obJector: 3D 장면 (2D 는 모두 UI 라 그 위에) */
    GPF[0] = perf_now() - gpA;
    gp0 = perf_now();
    render3d(&dl);
    GP_MS[1] += perf_now() - gp0;
    gp0 = perf_now();
    GPF[2] = gp0;
    if (BOX_VIS && gfx_oje()) boxWire(&dl); /* jook.setBoxVisible(true): jook 몸의 테두리 */
    /* Emulator 가 고른 오브젝트 테두리 (주황) */
    {
        double oc[3], oh[3], oR[9];
        int od = 0;
        if (gfx_emu_outline(oc, oh, oR, &od) && od == 3 && gfx_oje()) {
            SDL_SetRenderDrawColor(ren, 255, 159, 67, 255);
            double P[8][3];
            for (int k = 0; k < 8; k++) {
                double l[3] = {k & 1 ? oh[0] : -oh[0], k & 2 ? oh[1] : -oh[1], k & 4 ? oh[2] : -oh[2]};
                for (int a = 0; a < 3; a++)
                    P[k][a] = oc[a] + oR[a * 3] * l[0] + oR[a * 3 + 1] * l[1] + oR[a * 3 + 2] * l[2];
            }
            for (int k = 0; k < 8; k++)
                for (int b = 1; b < 8; b <<= 1)
                    if (!(k & b)) wline(P[k], P[k | b]);
        }
    }
    OVBOK = 0;
#ifndef JB_WASM
    if ((EMU_NGLOW || EMU_OVL || EMU_NMSEL) && gfx_oje()) glow3(); /* 발광 · 오버레이로 고른 것 */
#endif
    GZ.on = 0;
    if (EMU_EDIT && gfx_oje()) {
        double gp[3], gR[9], gs[3], gr[3];
        int gd = 0;
        if (gfx_emu_pivot(gp, gR, gs, gr, &gd) && (gd == 3 || gd == 4)) gzDraw3(gp, gR, gr, gd == 4);
    }
    /* 묶음의 관절 (부분 피벗) = 노란 점 */
    if (EMU_EDIT && gfx_oje()) {
        static double pv[64][3];
        int np = gfx_emu_grp_pivots(pv, 64);
        SDL_SetRenderDrawColor(ren, 255, 214, 0, 255);
        /* 편집 손잡이 */
        for (int i = 0; i < np; i++) {
            float x, y;
            if (!w3s(pv[i], &x, &y)) continue;
            for (int t = -4; t <= 4; t++) {
                float h = sqrtf((float)(16 - t * t));
                SDL_FPoint q[2] = {{x - h, y + t}, {x + h, y + t}};
                SDL_RenderDrawLinesF(ren, q, 2);
            }
        }
    }
    if (EMU_EMBED() && gfx_oje() &&
        gfx_kef_route_n()) { /* (0.9.8 KefRame) Emulator: 경로 = 초록 선 · 키프레임 = 큰 점 */
        static double rp[2048][3], kp[256][3];
        SDL_SetRenderDrawColor(ren, 77, 226, 122, 255);
        for (int r = 0; r < gfx_kef_route_n(); r++) {
            int nk = 0, n = gfx_kef_route(r, rp, 2048, kp, 256, &nk);
            SDL_FPoint L[2];
            int has = 0;
            for (int i = 0; i < n; i++) {
                float x, y;
                if (!w3s(rp[i], &x, &y)) {
                    has = 0;
                    continue;
                }
                if (has) {
                    L[1].x = x;
                    L[1].y = y;
                    SDL_RenderDrawLinesF(ren, L, 2);
                    L[0].y += 1;
                    L[1].y += 1;
                    SDL_RenderDrawLinesF(ren, L, 2);
                }
                L[0].x = x;
                L[0].y = y;
                has = 1;
            }
            for (int i = 0; i < nk; i++) {
                float x, y;
                if (!w3s(kp[i], &x, &y)) continue;
                for (int t = -6; t <= 6; t++) {
                    float h = sqrtf((float)(36 - t * t));
                    SDL_FPoint q[2] = {{x - h, y + t}, {x + h, y + t}};
                    SDL_RenderDrawLinesF(ren, q, 2);
                }
            }
        }
    }
#ifndef JB_WASM
    /* 카메라 벗어나기: 게임 카메라 = 카메라 모양 아이콘 · 카메라 키프레임 길 */
    if (EMU_CAM_ON && gfx_oje()) emuCamIcons(&camSave);
#endif
    if (EMU_CAM_ON) CAM3 = camSave;
    if (gfx_oje()) fogCover3();
    cgApply(&CGR[1]);
    fxApply(CGR[1].fx); /* oje. 색 보정 = 3D 장면만 (2D · UI 는 그 위) */
    double gs0 = perf_now();
    GPS[0] = GPF[2] ? gs0 - GPF[2] : 0;
    int plainTo = 0; /* 합치지 않기로 한 묶음의 끝 — 그 안은 다시 셈하지 않고 하나씩 그림 */
    int pn = PIPDRAW ? 0 : gfx_pip_n(), pj = 0; /* 장면 칸: 레이어 n 의 칸은 레이어 n 이하 오브젝트 뒤에 */
    for (int i = 0; i < dl.n2; i++) { /* 2D 로 그릴 것만 (dl.v2) */
        if (dl.v2[i]->ui) {
            anyUi = 1;
            continue;
        }
        while (pj < pn && gfx_pip_layer(pj) < dl.v2[i]->layer) pipBlit(pj++);
        while (xi < xn && XO[xi]->ln < dl.v2[i]->layer) xdraw(XO[xi++], TX_d * TX_z);
        if (i >= plainTo && !tileOff && plainTile(dl.v2[i])) {
            int drawn, e = tileRun(dl.v2, i, dl.n2, vx, vy, vw, vh, &drawn);
            if (drawn) {
                i = e - 1;
                continue;
            }
            plainTo = e;
        }
        drawOB(dl.v2[i], vx, vy, vw, vh, 0);
    }
    while (pj < pn) pipBlit(pj++);
    vlineDraw2();
    if (!gfx_oje()) o2Lights(&dl);
    ptcDraw2();
    fogDraw2(); /* dis.setParticle 입자 (오브젝트 위) */
    while (xi < xn) xdraw(XO[xi++], TX_d * TX_z);
    xpaint(XW_OWN, TX_d * TX_z); /* 자체 층: 오브젝트 위 · UI 아래 */
    o2Bloom(); /* optix 2D 블룸 (UI 는 번지지 않음) */
    cgApply(&CGR[0]); /* dis. 색 보정 = 오브젝트까지 (UI 는 그대로) */
    {
        double t_ = perf_now();
        GPS[1] = t_ - gs0;
        gs0 = t_;
    }
    if (anyUi || XN[XW_UI]) {
        setView(1, &dl);
        vx = 0;
        vy = 0;
        vw = w / 2.0 / TX_d;
        vh = h / 2.0 / TX_d;
        for (int i = 0; i < dl.n2; i++)
            if (dl.v2[i]->ui) drawOB(dl.v2[i], vx, vy, vw, vh, 1);
        xpaint(XW_UI, TX_d); /* UI 층: 화면에 고정 · UI 오브젝트 위 */
        setView(0, &dl);
    }
    GPS[2] = perf_now() - gs0;
    if (GFX_SHOW_COL) {
        for (int i = 0; i < dl.n; i++) {
            Obj *o = dl.v[i];
            if (o->hasCol && !o->ui) {
                SDL_Color c = {0x4d, 0xe2, 0xb4, 255};
                strokeBox(o, o->colOff, o->colSize, c);
            }
        }
        for (int i = 0; i < dl.n; i++) {
            Obj *o = dl.v[i];
            if (o->hasTrig && !o->ui) {
                SDL_Color c = {0xff, 0xd1, 0x66, (Uint8)(o->isTrig ? 255 : 153)};
                strokeBox(o, o->trigOff, o->trigSize, c);
            }
        }
    }
    /* Emulator 가 고른 2D 오브젝트 테두리 (주황) */
    {
        double oc[3], oh[3], oR[9];
        int od = 0;
        if (gfx_emu_outline(oc, oh, oR, &od) && od == 2) {
            if (oR[1]) setView(1, &dl);
            double a = oR[0] * D2R, ca = cos(a), sa = sin(a), L[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
            SDL_FPoint pt[5];
            /* 화면 px / 세계 단위 */
            float q0x, q0y, q1x, q1y;
            w2s(oc[0], oc[1], &q0x, &q0y);
            w2s(oc[0] + 1, oc[1], &q1x, &q1y);
            double kpx = fmax(1e-6, fabs(q1x - q0x));
            SDL_SetRenderDrawColor(ren, 255, 159, 67, 255);
            /* 모양 바깥 3 ~ 5 px · 반 px 씩 (같은 색 모양 위에서도 보이게 — 예전엔 1 px 가 모서리에 겹쳐 안 보임) */
            for (double t = 3; t <= 5.01; t += 0.5) {
                for (int k = 0; k < 5; k++) {
                    double x = L[k][0] * (oh[0] + t / kpx), y = L[k][1] * (oh[1] + t / kpx);
                    w2s(oc[0] + x * ca - y * sa, oc[1] + x * sa + y * ca, &pt[k].x, &pt[k].y);
                }
                SDL_RenderDrawLinesF(ren, pt, 5);
            }
            if (EMU_EDIT) {
                double gp[3], gR[9], gs[3], gr[3];
                int gd = 0;
                if (gfx_emu_pivot(gp, gR, gs, gr, &gd) && (gd == 2 || gd == 5)) {
                    float cx, cy;
                    w2s(gp[0], gp[1], &cx, &cy);
                    gzDraw2(cx, cy, TX_z * TX_d, gr[2]);
                }
            }
            if (oR[1]) setView(0, &dl);
        }
    }
#ifndef JB_WASM
    if (EMU_NGLOW || EMU_OVL || EMU_NMSEL) { /* 2D 오브젝트 발광 (돌린 네모) */
        Obj *gv[256];
        int gc[256], gn = gfx_emu_glow(gv, gc, 256);
        for (int i = 0; i < gn; i++) {
            Obj *o = gv[i];
            if (o->kind == OK_M3D || o->kind == OK_F3D) continue;
            /* 테두리와 같은 상자 (글자 높이 · 어긋남 포함) */
            double oc[3], oh[3], oR[9];
            int od = 0;
            const char *keep = EMU_OUTLINE;
            EMU_OUTLINE = o->id;
            int ok = gfx_emu_outline(oc, oh, oR, &od) && od == 2;
            EMU_OUTLINE = keep;
            if (!ok) continue;
            if (oR[1]) setView(1, &dl);
            double a = oR[0] * D2R, ca = cos(a), sa = sin(a);
            SDL_FPoint P[4];
            for (int k = 0; k < 4; k++) {
                double x = (k == 1 || k == 2 ? oh[0] : -oh[0]), y = (k >= 2 ? oh[1] : -oh[1]);
                w2s(oc[0] + x * ca - y * sa, oc[1] + x * sa + y * ca, &P[k].x, &P[k].y);
            }
            emuGlowDraw(P, 4, gc[i]);
            if (oR[1]) setView(0, &dl);
        }
    }
    if (EMU_EDIT) gtmDraw();
    ovlDraw();
#endif
    (void)errShown;
    GPF[1] = GPF[2] ? perf_now() - GPF[2] : 0;
    GPF[2] = 0;
    {
        static int st = -1;
        if (st < 0) st = getenv("JDH_R3_STATS") != NULL;
        if (st) {
            GP_MS[2] += perf_now() - gp0;
            GP_MS[3] += perf_now() - gpA;
            GP_N++;
            static double t0;
            if (!t0) t0 = gpA;
            if (gpA - t0 > 2000) {
                fprintf(stderr, "[paint] 목록 %.2f · 3D %.2f · 2D 등 %.2f · 합 %.2f ms\n", GP_MS[0] / GP_N,
                        GP_MS[1] / GP_N, GP_MS[2] / GP_N, GP_MS[3] / GP_N);
                t0 = gpA;
                GP_N = 0;
                for (int q = 0; q < 4; q++) GP_MS[q] = 0;
            }
        }
    }
}

/* ---------- PageJaw: 웹페이지를 창 안에 (EXE · Dev. ▶) — HTML · APK 는 wasm/jbw/ 가 진짜 HTML 요소로 ----------
 *   가운데 단 (최대 720 px · 양옆 24 px) · 위에서 아래로 · 휠 · 끌기 · PageUp/Down · Home/End 로 스크롤 · 단추 ·
 *     링크는 누르면
 *   addCanvas 칸 = 게임 화면 (그 칸 크기의 판에 그린 뒤 붙임 · 마우스는 그 칸 안에서만 게임으로) */
