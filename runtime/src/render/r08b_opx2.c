/* render/r08b_opx2.c — optix 의 2D (DisPlayer) 그리기: 빛 · 불꽃 · 발광 · 섞기 방식 · 블룸
 *   빛 = 이미 그린 2D 화면을 그 자리에서 곱으로 밝힘 (바탕 × (1 + 빛)) + 옅은 빛 번짐 (더하기) — 빛이 닿지 않는 곳은 그대로
 *   닿는 거리 = 300 × √세기 (화면 단위) · 네이티브는 SDL 의 섞기로 · 웹은 wasm/jbw/ 의 bm 으로 */
#ifdef JB_WASM
/* 0 보통 · 1 ~ 7 섞기 방식 · 8 빛 (곱으로 밝힘) */
__attribute__((import_module("jbwg"), import_name("bm"))) void jbwg_bm(int m);
#endif
static SDL_Texture *O2T[3]; /* 0 = 더하는 빛 · 1 = 곱하는 빛 · 2 = 불꽃 */

static int o2Init(void) {
    if (O2T[2]) return 1;

    enum { N = 128 };

    static uint32_t px[N * N];
    for (int k = 0; k < 3; k++) {
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                double dx = (x + 0.5) / N * 2 - 1, dy = (y + 0.5) / N * 2 - 1, r = sqrt(dx * dx + dy * dy),
                       a = r >= 1 ? 0 : (1 - r * r) * (1 - r * r);
                if (k == 2)
                    a = r >= 1 ? 0 : exp(-r * r * 2.6) * sqrt(1 - r) * 0.75 + (r < 0.22 ? (0.22 - r) / 0.22 : 0);
                uint32_t A = (uint32_t)(fmin(1, a) * 255 + 0.5);
#ifdef JB_WASM
                px[y * N + x] = 0x00ffffffu | A << 24;
#else
                /* SDL 의 MUL = 바탕 × 색 + 바탕 × (1 − 알파) → 알파 0 이면 바탕 × (1 + 색) */
                px[y * N + x] = k == 1 ? A | A << 8 | A << 16 : 0x00ffffffu | A << 24;
#endif
            }
        SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, N, N);
        if (!t) return 0;
        SDL_UpdateTexture(t, NULL, px, N * 4);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
#ifndef JB_WASM
        SDL_SetTextureBlendMode(t, k == 1 ? SDL_BLENDMODE_MUL : SDL_BLENDMODE_ADD);
#endif
        O2T[k] = t;
    }
    return 1;
}

static Uint8 o2b(double v) { return (Uint8)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255 + 0.5); }

/* 부채꼴 (half ≥ π = 온 동그라미) · 가장자리는 부드럽게 */
static void o2Fan(int tex, const double *p, double R, const double *c, double dir, double half) {
    enum { NS = 48 };

    SDL_Vertex v[NS * 3];
    int idx[NS * 3], full = half >= M_PI - 1e-6;
    if (full) half = M_PI;
    double w[NS + 1];
    SDL_FPoint q[NS + 1], uv[NS + 1], o;
    w2s(p[0], p[1], &o.x, &o.y);
    for (int i = 0; i <= NS; i++) {
        double t = -1 + 2.0 * i / NS, a = dir + half * t, e = full ? 1 : fmin(1, (1 - fabs(t)) / 0.35);
        w[i] = e * e * (3 - 2 * e);
        w2s(p[0] + cos(a) * R, p[1] + sin(a) * R, &q[i].x, &q[i].y);
        uv[i].x = (float)(0.5 + 0.5 * cos(a));
        uv[i].y = (float)(0.5 - 0.5 * sin(a));
    }
    for (int i = 0; i < NS; i++)
        for (int k = 0; k < 3; k++) {
            SDL_Vertex *V = &v[i * 3 + k];
            double m = k == 0 ? (w[i] + w[i + 1]) / 2 : w[i + k - 1];
            idx[i * 3 + k] = i * 3 + k;
            V->position = k ? q[i + k - 1] : o;
            if (k) V->tex_coord = uv[i + k - 1];
            else V->tex_coord.x = V->tex_coord.y = 0.5f;
            V->color.r = o2b(c[0] * m);
            V->color.g = o2b(c[1] * m);
            V->color.b = o2b(c[2] * m);
            V->color.a = 255;
        }
#ifdef JB_WASM
    jbwg_bm(tex == 1 ? 8 : 1);
#endif
    SDL_SetTextureColorMod(O2T[tex], 255, 255, 255);
    SDL_SetTextureAlphaMod(O2T[tex], 255);
    SDL_RenderGeometry(ren, O2T[tex], v, NS * 3, idx, NS * 3);
#ifdef JB_WASM
    jbwg_bm(0);
#endif
}

static void o2Light(const double *p, const double *c, double s, double dir, double half) {
    if (!(s > 0.0005)) return;
    double R = 300 * sqrt(s), k = fmin(3, sqrt(s)), m[3];
    int n = k > 1 ? 2 : 1;
    /* 화면 밖 */
    float x, y, x1, y1;
    int W, H;
    pixSize(&W, &H);
    w2s(p[0], p[1], &x, &y);
    w2s(p[0] + R, p[1], &x1, &y1);
    double r = hypot(x1 - x, y1 - y);
    if (x + r < 0 || y + r < 0 || x - r > W || y - r > H) return;
    for (int q = 0; q < 3; q++) m[q] = pow(1 + k * c[q], 1.0 / n) - 1;
    for (int i = 0; i < n; i++) o2Fan(1, p, R, m, dir, half);
    for (int q = 0; q < 3; q++) m[q] = c[q] * fmin(0.35, 0.22 * k);
    o2Fan(0, p, R, m, dir, half);
}

/* 방향 (라디안) — aim 이 있으면 지금 그 오브젝트 쪽 · 없는 오브젝트면 0 */
static int o2Dir(const double *p, const double *d, const char *aim, double *a) {
    if (!aim[0]) {
        *a = atan2(d[1], d[0]);
        return 1;
    }
    Obj *t = gfx_obj(jb_in(aim));
    if (!t || (t->pos[0] == p[0] && t->pos[1] == p[1])) return 0;
    *a = atan2(t->pos[1] - p[1], t->pos[0] - p[0]);
    return 1;
}

static void o2Lights(DrawList *dl) {
    int any = 0;
    for (int i = 0; i < nOPX2 && !any; i++) any = OPX2[i].sc == opx2scn();
    for (int i = 0; i < nSPK2 && !any; i++) any = SPK2[i].sc == opx2scn();
    if (!any)
        for (int i = 0; i < dl->n2 && !any; i++) any = dl->v2[i]->lit;
    if (!any || !o2Init()) return;
    double now = perf_now(), a;
    {
        int k = 0;
        for (int i = 0; i < nSPK2; i++)
            if (now - SPK2[i].t0 < SPK2[i].gen + SPK2[i].dem) SPK2[k++] = SPK2[i];
        nSPK2 = k;
    }
    for (int i = 0; i < nOPX2; i++) {
        const OpxL *L = &OPX2[i];
        if (L->sc != opx2scn()) continue;
        if (!L->spot) o2Light(L->p, L->c, L->s, 0, M_PI);
        else if (o2Dir(L->p, L->d, L->aim, &a)) o2Light(L->p, L->c, L->s, a, L->ang * M_PI / 360);
    }
    for (int i = 0, n = 0; i < dl->n2 && n < OGLOW_MAX; i++) {
        Obj *o = dl->v2[i];
        if (!o->lit || o->ui || !(o->litS > 0)) continue;
        int r, g, b;
        hexRGB(ocol(o), &r, &g, &b);
        double c[3] = {r / 255.0, g / 255.0, b / 255.0};
        o2Light(o->pos, c, o->litS, 0, M_PI);
        n++;
    }
    for (int i = 0; i < nSPK2; i++) {
        const OpxSpark *S = &SPK2[i];
        if (S->sc != opx2scn()) continue;
        double e0 = sparkEnv(S, now), e = e0 * fmin(1, S->str), k = fmax(1, S->str), c[3];
        if (e <= 0.002) continue;
        int dir = S->dir && o2Dir(S->p, S->d, S->aim, &a);
        double h = S->ang * M_PI / 360;
        if (dir) o2Light(S->p, S->c, S->str * e0 * 0.5, a, h);
        else o2Light(S->p, S->c, S->str * e0 * 0.5, 0, M_PI);
        for (int q = 0; q < 3; q++) c[q] = fmin(1, S->c[q] * k) * e;
        o2Fan(2, S->p, S->rad * (dir ? 0.6 : 1), c, 0, M_PI);
        if (dir) {
            for (int q = 0; q < 3; q++) c[q] *= 0.6;
            o2Fan(0, S->p, S->rad * 4, c, a, h);
        }
    }
    if (nSPK2) jdh__redraw(); /* 불꽃이 남아 있는 동안 계속 다시 그림 */
}

/* 섞기 방식 — 그 오브젝트만 빈 판에 그린 뒤 (색이 알파로 미리 곱해짐) 화면과 섞음
 *   1 더하기 · 2 곱하기 · 3 스크린 · 5 빼기 = 렌더러의 섞기 · 4 오버레이 · 6 색만 · 7 밝기만 (또는 렌더러가 못 하면)
 *     = 그 네모만 읽어 CPU 로 */
static int o2Mode(const Obj *o) { return o->bm ? (o->bm == 8 ? 0 : o->bm) : opx2f(opx2scn())[1]; }
#ifndef JB_WASM
static void o2Mix(int m, unsigned char *D, const unsigned char *P, long n) {
    for (long i = 0; i < n; i++, D += 4, P += 4) {
        float a = P[3] / 255.0f;
        if (P[3] == 0) continue;
        float d[3], s[3], r[3];
        for (int q = 0; q < 3; q++) {
            d[q] = D[q] / 255.0f;
            s[q] = P[q] / 255.0f;
        }
        if (m == 1)
            for (int q = 0; q < 3; q++) r[q] = d[q] + s[q];
        else if (m == 2)
            for (int q = 0; q < 3; q++) r[q] = d[q] * (s[q] + 1 - a);
        else if (m == 3)
            for (int q = 0; q < 3; q++) r[q] = d[q] + s[q] - d[q] * s[q];
        else if (m == 5)
            for (int q = 0; q < 3; q++) r[q] = d[q] - s[q];
        else {
            for (int q = 0; q < 3; q++) s[q] = fminf(1, s[q] / a);
            float ld = 0.299f * d[0] + 0.587f * d[1] + 0.114f * d[2],
                  ls = 0.299f * s[0] + 0.587f * s[1] + 0.114f * s[2];
            for (int q = 0; q < 3; q++) {
                r[q] = m == 4   ? (d[q] < 0.5f ? 2 * d[q] * s[q] : 1 - 2 * (1 - d[q]) * (1 - s[q]))
                       : m == 6 ? s[q] + (ld - ls)
                                : d[q] + (ls - ld);
                r[q] = d[q] + (fminf(1, fmaxf(0, r[q])) - d[q]) * a;
            }
        }
        for (int q = 0; q < 3; q++) D[q] = (unsigned char)(fminf(1, fmaxf(0, r[q])) * 255 + 0.5f);
    }
}
#endif
static void drawOB(Obj *o, double vx, double vy, double vw, double vh, int ui) {
    if (o->afi && !AF_IN) afDraw2(o, vx, vy, vw, vh, ui);
    int m = o2Mode(o);
    if (!m || o->kind == OK_M3D || o->kind == OK_F3D) {
        drawO(o, vx, vy, vw, vh, ui);
        return;
    }
#ifdef JB_WASM
    jbwg_bm(m);
    drawO(o, vx, vy, vw, vh, ui);
    jbwg_bm(0);
#else
    int W, H;
    pixSize(&W, &H);
    SDL_Rect R = {0, 0, W, H};
    if (!o->soft && !o->gas && o->kind != OK_TEXT && !o->hasNud) { /* 화면에서 차지하는 네모 (넉넉히) */
        double e = hypot(o->scale[0], o->scale[1]) / 2 + (o->hasGlow ? fabs(o->glowS) * 2 : 0);
        float x0, y0, x1, y1;
        w2s(o->pos[0] - e, o->pos[1] + e, &x0, &y0);
        w2s(o->pos[0] + e, o->pos[1] - e, &x1, &y1);
        int a = (int)fmax(0, floor(fminf(x0, x1)) - 2), b = (int)fmax(0, floor(fminf(y0, y1)) - 2),
            c = (int)fmin(W, ceil(fmaxf(x0, x1)) + 2), d = (int)fmin(H, ceil(fmaxf(y0, y1)) + 2);
        if (c <= a || d <= b) {
            drawO(o, vx, vy, vw, vh, ui);
            return;
        }
        R.x = a;
        R.y = b;
        R.w = c - a;
        R.h = d - b;
    }
    static SDL_Texture *lay, *up;
    static int lw, lh, uw, uh;
    static unsigned char *px;
    static size_t cap;
    if (!lay || lw != W || lh != H) {
        if (lay) SDL_DestroyTexture(lay);
        lay = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, W, H);
        lw = W;
        lh = H;
    }
    SDL_Texture *tg = SDL_GetRenderTarget(ren);
    SDL_Rect vp;
    SDL_RenderGetViewport(ren, &vp);
    if (!lay || SDL_SetRenderTarget(ren, lay)) {
        drawO(o, vx, vy, vw, vh, ui);
        return;
    }
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
    SDL_RenderClear(ren);
    drawO(o, vx, vy, vw, vh, ui);
    static SDL_BlendMode B[8];
    if (!B[1]) {
        B[1] = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD,
                                          SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
        B[2] = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_DST_COLOR, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                                          SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE,
                                          SDL_BLENDOPERATION_ADD);
        B[3] =
            SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR, SDL_BLENDOPERATION_ADD,
                                       SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
        B[5] = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_REV_SUBTRACT,
                                          SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    }
    if (B[m] && !SDL_SetTextureBlendMode(lay, B[m])) {
        SDL_SetRenderTarget(ren, tg);
        SDL_RenderCopy(ren, lay, &R, &R);
        return;
    }
    size_t n = (size_t)R.w * R.h;
    if (n * 8 > cap) {
        cap = n * 8;
        px = jb_realloc(px, cap);
    }
    int ok = !SDL_RenderReadPixels(ren, &R, SDL_PIXELFORMAT_ABGR8888, px + n * 4, R.w * 4);
    SDL_SetRenderTarget(ren, tg);
    SDL_Rect Q = {R.x + vp.x, R.y + vp.y, R.w, R.h};
    ok = ok && !SDL_RenderReadPixels(ren, &Q, SDL_PIXELFORMAT_ABGR8888, px, R.w * 4);
    if (ok) {
        o2Mix(m, px, px + n * 4, (long)n);
        if (!up || uw < R.w || uh < R.h) {
            if (up) SDL_DestroyTexture(up);
            uw = up && uw > R.w ? uw : R.w;
            uh = up && uh > R.h ? uh : R.h;
            up = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, uw, uh);
            if (up) SDL_SetTextureBlendMode(up, SDL_BLENDMODE_NONE);
        }
        SDL_Rect u = {0, 0, R.w, R.h};
        if (up && !SDL_UpdateTexture(up, &u, px, R.w * 4)) {
            SDL_RenderCopy(ren, up, &u, &R);
            return;
        }
    }
    SDL_SetTextureBlendMode(lay, SDL_BLENDMODE_BLEND);
    SDL_RenderCopy(ren, lay, &R, &R);
#endif
}

/* 블룸 — GL · 웹 = 3D 와 같은 것 · 그 밖 = 화면을 읽어 1/4 판부터 같은 식으로 */
#ifndef JB_WASM
static void o2BloomCpu(void) {
    int w, h;
    pixSize(&w, &h);
    if (w < 64 || h < 64 || (long)w * h > 16L * 1024 * 1024) return;
    SDL_Rect vp;
    SDL_RenderGetViewport(ren, &vp);
    static unsigned char *px;
    static size_t cap;
    if ((size_t)w * h * 4 > cap) {
        cap = (size_t)w * h * 4;
        px = jb_realloc(px, cap);
    }
    SDL_Rect Q = {vp.x, vp.y, w, h};
    if (SDL_RenderReadPixels(ren, &Q, SDL_PIXELFORMAT_ABGR8888, px, w * 4)) return;

    enum { ML = 5 };

    static float *b[ML];
    static size_t bc[ML];
    int W[ML], H[ML], L = 0;
    for (; L < ML && (w >> (L + 2)) >= 8 && (h >> (L + 2)) >= 8; L++) {
        W[L] = w >> (L + 2);
        H[L] = h >> (L + 2);
        size_t n = (size_t)W[L] * H[L] * 3 * sizeof(float);
        if (n > bc[L]) {
            bc[L] = n;
            b[L] = jb_realloc(b[L], n);
        }
    }
    if (L < 2) return;
    int any = 0;
    for (int y = 0; y < H[0]; y++)
        for (int x = 0; x < W[0]; x++) {
            float *o = b[0] + ((size_t)y * W[0] + x) * 3;
            o[0] = o[1] = o[2] = 0;
            /* 문턱 0.7 ± 0.25 (3D 와 같음) */
            for (int j = 0; j < 4; j++) {
                const unsigned char *p = px + ((size_t)(y * 4 + j) * w + x * 4) * 4;
                for (int i = 0; i < 4; i++, p += 4) {
                    int M = p[0] > p[1] ? p[0] : p[1];
                    if (p[2] > M) M = p[2];
                    if (M < 115) continue;
                    float br = M / 255.0f, sf = fminf(0.5f, br - 0.45f);
                    sf = sf * sf;
                    float k = fmaxf(sf, br - 0.7f) / br / 16 / 255;
                    o[0] += p[0] * k;
                    o[1] += p[1] * k;
                    o[2] += p[2] * k;
                    any = 1;
                }
            }
        }
    if (!any) return;
#define O2S(k, X, Y) \
    (b[k] + ((size_t)((Y) < 0       ? 0 \
                      : (Y) >= H[k] ? H[k] - 1 \
                                    : (Y)) * \
                 W[k] + \
             ((X) < 0       ? 0 \
              : (X) >= W[k] ? W[k] - 1 \
                            : (X))) * \
                3)
    for (int k = 1; k < L; k++)
        for (int y = 0; y < H[k]; y++)
            for (int x = 0; x < W[k]; x++) {
                float *o = b[k] + ((size_t)y * W[k] + x) * 3;
                o[0] = o[1] = o[2] = 0;
                static const float G[4] = {1 / 8.0f, 3 / 8.0f, 3 / 8.0f, 1 / 8.0f};
                for (int j = 0; j < 4; j++)
                    for (int i = 0; i < 4; i++) {
                        const float *s = O2S(k - 1, x * 2 + i - 1, y * 2 + j - 1);
                        float g = G[i] * G[j];
                        o[0] += s[0] * g;
                        o[1] += s[1] * g;
                        o[2] += s[2] * g;
                    }
            }
    for (int k = L - 2; k >= 0; k--)
        for (int y = 0; y < H[k]; y++)
            for (int x = 0; x < W[k]; x++) {
                float *o = b[k] + ((size_t)y * W[k] + x) * 3;
                int X = (x - 1) >> 1, Y = (y - 1) >> 1;
                float fx = x & 1 ? 0.25f : 0.75f, fy = y & 1 ? 0.25f : 0.75f;
                const float *A = O2S(k + 1, X, Y), *B = O2S(k + 1, X + 1, Y), *C = O2S(k + 1, X, Y + 1),
                            *D = O2S(k + 1, X + 1, Y + 1);
                for (int q = 0; q < 3; q++)
                    o[q] += (A[q] * (1 - fx) + B[q] * fx) * (1 - fy) + (C[q] * (1 - fx) + D[q] * fx) * fy;
            }
#undef O2S
    long n = (long)W[0] * H[0];
    for (long i = 0; i < n; i++) {
        for (int q = 0; q < 3; q++)
            px[i * 4 + q] = (unsigned char)(fminf(1, b[0][i * 3 + q] * 2 / (L + 1)) * 255 + 0.5f);
        px[i * 4 + 3] = 255;
    }
    static SDL_Texture *t;
    static int tw, th;
    if (!t || tw != W[0] || th != H[0]) {
        if (t) SDL_DestroyTexture(t);
        tw = W[0];
        th = H[0];
        t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, tw, th);
        if (t) {
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_ADD);
            SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
        }
    }
    if (t && !SDL_UpdateTexture(t, NULL, px, W[0] * 4)) {
        SDL_FRect d = {0, 0, W[0] * 4.0f, H[0] * 4.0f};
        SDL_RenderCopyF(ren, t, NULL, &d);
    }
}
#endif
static void o2Bloom(void) {
    if (gfx_oje() || !opx2f(opx2scn())[0]) return;
    int w, h;
    pixSize(&w, &h);
#ifdef JB_WASM
    px_bloom(-w, h); /* 음수 = 2D (절반 세기) */
#else
    if (!GLON || !G.UseProgram || !rtGLInit()) {
        o2BloomCpu();
        return;
    }
    SDL_RenderFlush(ren);
    GLint vp[4], prog, ab, tb, at, bf[4];
    G.GetIntegerv(GL_VIEWPORT, vp);
    G.GetIntegerv(GL_CURRENT_PROGRAM, &prog);
    G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &ab);
    G.GetIntegerv(GL_ACTIVE_TEXTURE, &at);
    /* 색 원본 · 색 바탕 · 알파 원본 · 알파 바탕 */
    static const GLenum BF[4] = {0x80C9, 0x80C8, 0x80CB, 0x80CA};
    for (int i = 0; i < 4; i++) G.GetIntegerv(BF[i], &bf[i]);
    GLboolean bl = G.IsEnabled(GL_BLEND), dt = G.IsEnabled(GL_DEPTH_TEST);
    G.ActiveTexture(GL_TEXTURE0);
    G.GetIntegerv(GL_TEXTURE_BINDING_2D, &tb);
    int keep = OPX_BLOOM;
    OPX_BLOOM = 1;
    BL_MUL = 0.5f;
    blGL(w, h);
    BL_MUL = 1;
    OPX_BLOOM = keep;
    G.DepthMask(GL_TRUE);
    G.BlendFuncSeparate((GLenum)bf[0], (GLenum)bf[1], (GLenum)bf[2], (GLenum)bf[3]);
    if (bl) G.Enable(GL_BLEND);
    else G.Disable(GL_BLEND);
    if (!dt) G.Disable(GL_DEPTH_TEST);
    G.Viewport(vp[0], vp[1], vp[2], vp[3]);
    G.BindTexture(GL_TEXTURE_2D, (GLuint)tb);
    G.ActiveTexture((GLenum)at);
    G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)ab);
    G.UseProgram((GLuint)prog);
#endif
}
