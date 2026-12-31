/* r01e_draw2d.c — 글자 · 네모 · 빛남 · 2D 말랑한 몸과 기체
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 텍스쳐: 이미지의 [x1, y1]~[x2, y2] 를 오브젝트 크기로 (뒤집기 · 원은 타원으로 자름) */
static void texDraw(Obj *o, double px, double py, double sw, double sh, double rot, SDL_Texture *t, Img *im,
                    SDL_Color mod) {
    double sx = fmin(o->tex.x1, o->tex.x2), sy = fmin(o->tex.y1, o->tex.y2), rw = fabs(o->tex.x2 - o->tex.x1),
           rh = fabs(o->tex.y2 - o->tex.y1);
    int fx = o->tex.x2 < o->tex.x1, fy = o->tex.y2 < o->tex.y1;
    SDL_SetTextureColorMod(t, mod.r, mod.g, mod.b);
    SDL_SetTextureAlphaMod(t, mod.a);
    double cx = px, cy = py; /* 그림 가운데 = 기준점 (setObjNudge) 을 넣은 오브젝트의 가운데 · 단색과 같음 */
    int iw = im->w, ih = im->h;
    if (o->kind == OK_CIRCLE) {
        int seg = 64;
        SDL_Vertex *v = jb_alloc(sizeof(SDL_Vertex) * (seg + 1));
        int *idx = jb_alloc(sizeof(int) * seg * 3);
        for (int i = 0; i <= seg; i++) {
            double a = i == seg ? 0 : 2 * M_PI * i / seg, ux = i == seg ? 0 : cos(a), uy = i == seg ? 0 : sin(a);
            double wx, wy;
            rotPt(px, py, rot, cx + ux * sw / 2, cy + uy * sh / 2, &wx, &wy);
            w2s(wx, wy, &v[i].position.x, &v[i].position.y);
            v[i].color.r = v[i].color.g = v[i].color.b = 255;
            v[i].color.a = 255;
            double tu = (ux + 1) / 2, tv = (1 - uy) / 2;
            if (fx) tu = 1 - tu;
            if (fy) tv = 1 - tv;
            v[i].tex_coord.x = (float)((sx + tu * rw) / iw);
            v[i].tex_coord.y = (float)((sy + tv * rh) / ih);
        }
        for (int i = 0; i < seg; i++) {
            idx[i * 3] = seg;
            idx[i * 3 + 1] = i;
            idx[i * 3 + 2] = (i + 1) % seg;
        }
        geomTex(t, v, seg + 1, idx, seg * 3, mod);
        free(v);
        free(idx);
        return;
    }
    if (o->kind == OK_POLY && o->npts >= 3) {
        polyTex(o, px, py, rot, t, sx, sy, rw, rh, fx, fy, iw, ih, mod);
        return;
    }
    double cs[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}}; /* 왼쪽 위 → 시계 방향 */
    double uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    SDL_Vertex v[4];
    int idx[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 4; i++) {
        double wx, wy;
        rotPt(px, py, rot, cx + cs[i][0] * sw / 2, cy + cs[i][1] * sh / 2, &wx, &wy);
        w2s(wx, wy, &v[i].position.x, &v[i].position.y);
        v[i].color.r = v[i].color.g = v[i].color.b = 255;
        v[i].color.a = 255;
        double tu = uv[i][0], tv = uv[i][1];
        if (fx) tu = 1 - tu;
        if (fy) tv = 1 - tv;
        v[i].tex_coord.x = (float)((sx + tu * rw) / iw);
        v[i].tex_coord.y = (float)((sy + tv * rh) / ih);
    }
    if (!rot && !fx && !fy) { /* 가장 흔한 경우: 픽셀이 칸에 맞게 */
        SDL_FRect dst = {v[0].position.x, v[0].position.y, v[2].position.x - v[0].position.x,
                         v[2].position.y - v[0].position.y};
        SDL_Rect src = {(int)sx, (int)sy, (int)ceil(rw), (int)ceil(rh)};
        if (src.x == sx && src.y == sy && src.w == rw && src.h == rh) {
            SDL_RenderCopyF(ren, t, &src, &dst);
            return;
        }
    }
    geomTex(t, v, 4, idx, 6, mod);
}

/* 링크 [[…]] 누르기: 그린 자리 (화면 픽셀 가운데 · 배율 · 돌림) 를 기억 → 마우스 · 손가락을 떼면 맞춰 보고 브라우저로 */
typedef struct {
    const TextImg *ti;
    float cx, cy;
    double f, rot;
} LinkHit;

static LinkHit *LH;
static int nLH, capLH;

static void linkHit(const TextImg *ti, double px, double py, double rot) {
    if (nLH == capLH) {
        capLH = capLH ? capLH * 2 : 16;
        LH = jb_realloc(LH, sizeof(LinkHit) * capLH);
    }
    LinkHit *h = &LH[nLH++];
    h->ti = ti;
    w2s(px, py, &h->cx, &h->cy);
    h->f = TX_z * TX_d;
    h->rot = rot;
}

void rd_open_url(const char *u) {
    if (getenv("JDH_LINK_LOG")) {
        printf("[link] %s\n", u);
        fflush(stdout);
        return;
    } /* 시험용: 열지 않고 찍음 */
#ifdef JB_WASM
    extern __attribute__((import_module("jbwg"), import_name("url"))) void jbwg_url(const char *u);
    jbwg_url(u);
#elif defined(_WIN32)
    int n = MultiByteToWideChar(CP_UTF8, 0, u, -1, NULL, 0);
    if (n <= 0) return;
    wchar_t *w = jb_alloc(sizeof(wchar_t) * n);
    MultiByteToWideChar(CP_UTF8, 0, u, -1, w, n);
    ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL);
    free(w);
#else
    pid_t p = fork(); /* 두 번 갈라 기다릴 필요 없게 (좀비 없음) */
    if (p == 0) {
        if (fork() != 0) _exit(0);
        setsid();
        execlp(
#ifdef __APPLE__
            "open", "open",
#else
            "xdg-open", "xdg-open",
#endif
            u, (char *)NULL);
        _exit(127);
    }
    if (p > 0) waitpid(p, NULL, 0);
#endif
}

static int linkClick(double sx, double sy) { /* 화면 픽셀 (렌더러 출력 단위) */
    for (int i = nLH - 1; i >= 0; i--) {
        const LinkHit *h = &LH[i];
        const TextImg *t = h->ti;
        if (!t->nlk || !t->w || !t->h) continue;
        double dx = (sx - h->cx) / h->f, dy = (h->cy - sy) / h->f, cs = cos(h->rot), sn = sin(h->rot);
        double lx = dx * cs + dy * sn, ly = -dx * sn + dy * cs;
        double X = (lx + t->w / 2) * t->W / t->w, Y = (t->h / 2 - ly) * t->H / t->h;
        for (int k = 0; k < t->nlk; k++)
            if (X >= t->lk[k].x0 && X <= t->lk[k].x1 && Y >= t->lk[k].y0 && Y <= t->lk[k].y1) {
                rd_open_url(t->lk[k].url);
                return 1;
            }
    }
    return 0;
}

/* 오브젝트 그리기 캐시 */
typedef struct {
    TextImg ti, tov;

    struct {
        SDL_Texture *t;
        char *key;
        double w, h, ox, oy;
    } glow;

    Img rot;

    struct {
        Img *src;
        unsigned ver;
        double x1, y1, x2, y2, ang;
    } rk;
} RC;

static RC *rcOf(Obj *o) {
    if (!o->rc) o->rc = jb_calloc(sizeof(RC));
    return o->rc;
}

static Img *rotImg(Obj *o, Img *im);

/* gfx.c 의 gfx_reap 이 죽은 오브젝트를 놓을 때: 그리기 캐시 (글자 그림 · 빛 번짐 · 돌린 텍스쳐) 를 놓음 */
static void tiFree(TextImg *T) {
    if (T->tex) SDL_DestroyTexture(T->tex);
    free(T->key);
    for (int i = 0; i < T->nlk; i++) free(T->lk[i].url);
    free(T->lk);
    memset(T, 0, sizeof *T);
}

void rd_obj_gone(Obj *o) {
    RC *rc = o->rc;
    if (!rc) return;
    tiFree(&rc->ti);
    tiFree(&rc->tov);
    if (o->tbl) rd_tbl_free(o->tbl);
    if (rc->glow.t) SDL_DestroyTexture(rc->glow.t);
    free(rc->glow.key);
    Img *R = &rc->rot;
    if (R->tex) SDL_DestroyTexture(R->tex);
    if (R->sil) SDL_DestroyTexture(R->sil);
    if (R->up) SDL_DestroyTexture(R->up);
    imgLodFree(R);
    free(R->px);
    free(rc);
    o->rc = NULL;
}

#define TXC_N 96

/* 글자 그림 모음 (오래된 것부터 놓음) */
static struct {
    char *key;
    SDL_Texture *tex;
    int W, H;
    double w, h;
} TXC[TXC_N];

static int nTXC;

static void tcPut(char *key, SDL_Texture *t, int W, int H, double w, double h) {
    if (nTXC == TXC_N) {
        SDL_DestroyTexture(TXC[0].tex);
        free(TXC[0].key);
        memmove(TXC, TXC + 1, sizeof(TXC[0]) * (TXC_N - 1));
        nTXC--;
    }
    TXC[nTXC].key = key;
    TXC[nTXC].tex = t;
    TXC[nTXC].W = W;
    TXC[nTXC].H = H;
    TXC[nTXC].w = w;
    TXC[nTXC].h = h;
    nTXC++;
}

/* 3D 글자 (oje.setText [x, y, z]) 의 모양 — 글자 가림 (0 ~ 1 · 아래로 y) */
float *rd_text_mask(const char *text, double px, int *W, int *H) {
    float *om = NULL;
    double bw, bh;
    float *m = textMask(text, px, 0, 1, W, H, &om, &bw, &bh, NULL, NULL, NULL);
    free(om);
    return m;
}

/* mono: 오버레이 (링크 색 없이 한 색) */
static void textImgMake(TextImg *T, const char *text, double sz, const char *color, int outline, double s, int mono) {
    const char *al = TM_AL && *TM_AL ? TM_AL : NULL;
    char als[34] = "";
    if (al) {
        size_t na = strlen(al);
        for (size_t i = 0; i < 32; i++) als[i] = i < na ? al[i] : '.';
        als[32] = 0;
    }
    TM_AL = NULL;
    char *key = jb_fmt("%s\x01%.6g\x01%s\x01%d\x01%s\x01%.6g\x01%s", text, sz, color, outline, userKey, s, als);
    if (T->tex && T->key && !strcmp(T->key, key)) {
        free(key);
        return;
    }
    /* 바뀌기 전 글자 그림은 버리지 않고 모아 둠 */
    if (T->tex && T->key && !T->nlk) tcPut(T->key, T->tex, T->W, T->H, T->w, T->h), T->key = NULL;
    else if (T->tex) SDL_DestroyTexture(T->tex);
    T->tex = NULL;
    free(T->key);
    T->key = key;
    /* 전에 그린 같은 글자 (FPS 숫자 · 구간 이름처럼 되풀이되는 것) 는 다시 그리지 않음 — 165 Hz 에서 글자를 바꾼
     * 프레임이 늦어지던 것 */
    {
        for (int i = 0; i < nTXC; i++)
            if (!strcmp(TXC[i].key, key)) {
                for (int k = 0; k < T->nlk; k++) free(T->lk[k].url);
                free(T->lk);
                T->lk = NULL;
                T->nlk = 0;
                T->tex = TXC[i].tex;
                T->W = TXC[i].W;
                T->H = TXC[i].H;
                T->w = TXC[i].w;
                T->h = TXC[i].h;
                free(TXC[i].key);
                TXC[i] = TXC[--nTXC];
                return;
            }
    }
    int W, H;
    float *om = NULL;
    double bw, bh;
    for (int i = 0; i < T->nlk; i++) free(T->lk[i].url);
    free(T->lk);
    T->lk = NULL;
    T->nlk = 0;
    unsigned *cb = NULL;
    TM_AL = al ? als : NULL;
    float *m = textMask(text, sz, outline, s, &W, &H, &om, &bw, &bh, mono ? NULL : &cb, mono ? NULL : &T->lk, &T->nlk);
    TM_AL = NULL;
    if (!m) return;
    int r, g, b;
    hexRGB(color, &r, &g, &b);
    int r0 = r, g0 = g, b0 = b;
    double lum = (0.299 * r + 0.587 * g + 0.114 * b) / 255;
    int orr = lum > 0.55 ? 0 : 255;
    unsigned char *px = jb_alloc((size_t)W * H * 4);
    for (int i = 0; i < W * H; i++) {
        float fa = m[i], oa = om ? om[i] : 0;
        /* 링크 조각의 색 */
        if (cb && cb[i]) {
            r = cb[i] >> 16 & 255;
            g = cb[i] >> 8 & 255;
            b = cb[i] & 255;
        } else if (cb) {
            r = r0;
            g = g0;
            b = b0;
        }
        /* 외곽선 위에 글자 (source-over) */
        float A = fa + oa * (1 - fa);
        float R = A > 0 ? (r * fa + orr * oa * (1 - fa)) / A : 0, G = A > 0 ? (g * fa + orr * oa * (1 - fa)) / A : 0,
              B = A > 0 ? (b * fa + orr * oa * (1 - fa)) / A : 0;
        px[i * 4] = (unsigned char)R;
        px[i * 4 + 1] = (unsigned char)G;
        px[i * 4 + 2] = (unsigned char)B;
        px[i * 4 + 3] = (unsigned char)(A * 255 + 0.5f);
    }
    T->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H);
    if (T->tex) {
        SDL_UpdateTexture(T->tex, NULL, px, W * 4);
        SDL_SetTextureBlendMode(T->tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(T->tex, SDL_ScaleModeLinear);
    }
    T->W = W;
    T->H = H;
    T->w = bw;
    T->h = bh;
    free(px);
    free(m);
    free(om);
    free(cb);
}

static void drawTexQuad(SDL_Texture *t, double px, double py, double w, double h, double rot, Uint8 a) {
    SDL_SetTextureAlphaMod(t, a);
    SDL_SetTextureColorMod(t, 255, 255, 255);
    if (!rot) {
        float x0, y0, x1, y1;
        w2s(px - w / 2, py + h / 2, &x0, &y0);
        w2s(px + w / 2, py - h / 2, &x1, &y1);
        SDL_FRect d = {x0, y0, x1 - x0, y1 - y0};
        SDL_RenderCopyF(ren, t, NULL, &d);
        return;
    }
    double cs[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}}, uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    SDL_Vertex v[4];
    int idx[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 4; i++) {
        double wx, wy;
        rotPt(px, py, rot, px + cs[i][0] * w / 2, py + cs[i][1] * h / 2, &wx, &wy);
        w2s(wx, wy, &v[i].position.x, &v[i].position.y);
        v[i].tex_coord.x = (float)uv[i][0];
        v[i].tex_coord.y = (float)uv[i][1];
    }
    SDL_Color m = {255, 255, 255, a};
    geomTex(t, v, 4, idx, 6, m);
}

/* 빛 번짐: 모양의 가림을 화면 픽셀로 만들어 흐리게 (σ = B / 2) 하고 그 색으로 두 번 */
static void boxBlur(float *a, float *tmp, int W, int H, int r) {
    if (r < 1) return;
    for (int y = 0; y < H; y++) {
        float acc = 0;
        float *row = a + y * W, *o = tmp + y * W;
        for (int x = -r; x < W + r; x++) {
            if (x + r < W && x + r >= 0) acc += row[x + r];
            if (x - r - 1 >= 0 && x - r - 1 < W) acc -= row[x - r - 1];
            if (x >= 0 && x < W) o[x] = acc / (2 * r + 1);
        }
    }
    for (int x = 0; x < W; x++) {
        float acc = 0;
        for (int y = -r; y < H + r; y++) {
            if (y + r < H && y + r >= 0) acc += tmp[(y + r) * W + x];
            if (y - r - 1 >= 0 && y - r - 1 < H) acc -= tmp[(y - r - 1) * W + x];
            if (y >= 0 && y < H) a[y * W + x] = acc / (2 * r + 1);
        }
    }
}

static void glowDraw(Obj *o, double px, double py, double sw, double sh, double rot, double al, double sc) {
    RC *rc = rcOf(o);
    double B = fmin(600, o->glowS * sc * 2 / 3), sigma = B / 2;
    char *key = jb_fmt("%d|%.4f|%.4f|%.4f|%.4f|%s|%.3f|%s|%s|%.3f,%.3f,%.3f,%.3f|%d|%s", o->kind, sw, sh, rot, sc,
                       o->glowColor, o->glowS, o->text ? o->text : "", o->hasTex && o->tex.path ? o->tex.path : "",
                       o->tex.x1, o->tex.y1, o->tex.x2, o->tex.y2, o->npts, o->color);
    if (!rc->glow.t || strcmp(rc->glow.key, key)) {
        if (rc->glow.t) SDL_DestroyTexture(rc->glow.t);
        rc->glow.t = NULL;
        free(rc->glow.key);
        rc->glow.key = key;
        key = NULL;
        /* 모양의 화면 픽셀 범위 */
        double ex = sw / 2, ey = sh / 2;
        double textW = 0, textH = 0;
        float *tm = NULL;
        int TW = 0, TH = 0;
        if (o->kind == OK_TEXT) {
            double bw, bh;
            tm = textMask(o->text, fabs(o->size), o->outline, sc, &TW, &TH, NULL, &bw, &bh, NULL, NULL, NULL);
            textW = bw;
            textH = bh;
            ex = bw / 2;
            ey = bh / 2;
        }
        double r = (rot || o->kind == OK_POLY) ? hypot(ex, ey) : 0;
        if (r) {
            ex = ey = r;
        }
        int pad = (int)ceil(sigma * 3) + 2;
        int W = (int)ceil(ex * 2 * sc) + pad * 2, H = (int)ceil(ey * 2 * sc) + pad * 2;
        if ((double)W * H > 8e6) {
            free(tm);
            return;
        }
        float *m = jb_calloc(sizeof(float) * W * H), *tmp = jb_alloc(sizeof(float) * W * H);
        double ox = W / 2.0, oy = H / 2.0; /* 가운데 = 오브젝트 위치 */
        double c = cos(rot), s_ = sin(rot);
        Img *im = o->hasTex ? o->tex.ref : NULL;
        if (im) imgLoad(im);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                double wx = (x + 0.5 - ox) / sc, wy = (oy - y - 0.5) / sc; /* 오브젝트 기준 (위쪽 +) */
                double lx = wx * c + wy * s_, ly = -wx * s_ + wy * c; /* 돌림 되돌림 */
                float v = 0;
                if (o->kind == OK_TEXT) {
                    int X = (int)floor((lx + textW / 2) * sc), Y = (int)floor((textH / 2 - ly) * sc);
                    if (X >= 0 && Y >= 0 && X < TW && Y < TH) v = tm[Y * TW + X];
                } else if (im && !im->failed) {
                    if (fabs(lx) <= sw / 2 && fabs(ly) <= sh / 2 &&
                        (o->kind != OK_CIRCLE || (lx * lx) / (sw * sw / 4) + (ly * ly) / (sh * sh / 4) <= 1)) {
                        double tu = (lx + sw / 2) / sw, tv = (sh / 2 - ly) / sh;
                        if (o->tex.x2 < o->tex.x1) tu = 1 - tu;
                        if (o->tex.y2 < o->tex.y1) tv = 1 - tv;
                        int X = (int)floor(fmin(o->tex.x1, o->tex.x2) + tu * fabs(o->tex.x2 - o->tex.x1)),
                            Y = (int)floor(fmin(o->tex.y1, o->tex.y2) + tv * fabs(o->tex.y2 - o->tex.y1));
                        if (X >= 0 && Y >= 0 && X < im->w && Y < im->h) v = im->px[(Y * im->w + X) * 4 + 3] / 255.0f;
                    }
                } else if (o->kind == OK_CIRCLE) {
                    if (sw > 0 && sh > 0 && (lx * lx) / (sw * sw / 4) + (ly * ly) / (sh * sh / 4) <= 1) v = 1;
                } else if (o->kind == OK_POLY) {
                    double fx = o->scale[0] / o->pbase[0], fy = o->scale[1] / o->pbase[1];
                    int inn = 0;
                    for (int i = 0, j = o->npts - 1; i < o->npts; j = i++) {
                        double ax = o->pts[i][0] * fx, ay = o->pts[i][1] * fy, bx = o->pts[j][0] * fx,
                               by = o->pts[j][1] * fy;
                        if ((ay > wy) != (by > wy) && wx < (bx - ax) * (wy - ay) / (by - ay) + ax) inn = !inn;
                    }
                    v = inn;
                } else if (fabs(lx) <= sw / 2 && fabs(ly) <= sh / 2) v = 1;
                m[y * W + x] = v;
            }
        /* 가우스 ≈ 상자 흐림 3 번 */
        int br = (int)floor(sqrt(12 * sigma * sigma / 3 + 1) / 2);
        for (int k = 0; k < 3; k++) boxBlur(m, tmp, W, H, br);
        int R, G, Bc;
        hexRGB(o->glowColor, &R, &G, &Bc);
        unsigned char *pxs = jb_alloc((size_t)W * H * 4);
        for (int i = 0; i < W * H; i++) {
            pxs[i * 4] = (unsigned char)R;
            pxs[i * 4 + 1] = (unsigned char)G;
            pxs[i * 4 + 2] = (unsigned char)Bc;
            float a = m[i];
            pxs[i * 4 + 3] = (unsigned char)(fmin(1, a) * 255 + 0.5f);
        }
        rc->glow.t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H);
        if (rc->glow.t) {
            SDL_UpdateTexture(rc->glow.t, NULL, pxs, W * 4);
            SDL_SetTextureBlendMode(rc->glow.t, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(rc->glow.t, SDL_ScaleModeLinear);
        }
        rc->glow.w = W / sc;
        rc->glow.h = H / sc;
        free(pxs);
        free(m);
        free(tmp);
        free(tm);
    }
    free(key);
    if (!rc->glow.t) return;
    for (int k = 0; k < 2; k++)
        drawTexQuad(rc->glow.t, px, py, rc->glow.w, rc->glow.h, 0, (Uint8)fmax(0, fmin(255, al * 255 + 0.5)));
}

/* 화면 밖 · 2배 범위 안의 오브젝트: 그리기에 쓸 것만 미리 만들어 둠 (글자 그림 · 텍스쳐 · 돌린 텍스쳐) */
static void drawPrep(Obj *o, double sc) {
    if (o->kind == OK_TEXT) {
        if (!o->text || !*o->text) return;
        RC *rc = rcOf(o);
        TM_AL = o->lal;
        textImgMake(&rc->ti, o->text, fabs(o->size), ocol(o), o->outline, sc, 0);
        if (o->hasOv && o->ovA > 0) {
            TM_AL = o->lal;
            textImgMake(&rc->tov, o->text, fabs(o->size), o->ovColor, o->outline, sc, 1);
        }
        return;
    }
    if (o->hasTex && o->tex.ref && !o->tex.ref->tlc) {
        Img *im = adjImg(o, o->tex.ref);
        if (o->texRot != 0 && imgLoad(im)) {
            Img *R = rotImg(o, im);
            if (R) im = R;
        }
        imgTex(im);
    }
}

/* wakppuBall (2D): 사각형 · 원 · 다각형을 잘게 나눈 삼각형으로 — 꼭짓점마다 격자 마디의 벗어난 양을 더해 그림
 * (텍스쳐는 오브젝트 상자에 폄) */
static void softDraw2(Obj *o, double cx, double cy, double px, double py, double sw, double sh, double rot,
                      SDL_Texture *t, Img *im, SDL_Color mod) {
    const Soft *sf = o->soft;
    int G = sf->n * 4;
    if (G < 8) G = 8;
    if (G > 32) G = 32;
    int cap = 0, nv = 0, ni = 0;
    double(*L)[2] = NULL;
    int *idx = NULL;
#define PUSHV(x_, y_) \
    do { \
        if (nv == cap) { \
            cap = cap ? cap * 2 : 256; \
            L = jb_realloc(L, sizeof(double) * 2 * cap); \
        } \
        L[nv][0] = (x_); \
        L[nv][1] = (y_); \
        nv++; \
    } while (0)
#define PUSHI(a_, b_, c_) \
    do { \
        idx = jb_realloc(idx, sizeof(int) * (ni + 3)); \
        idx[ni++] = (a_); \
        idx[ni++] = (b_); \
        idx[ni++] = (c_); \
    } while (0)
    /* 정사각 격자를 원으로 폄 (가운데에 아주 작은 삼각형이 몰리지 않게 · 정수 픽셀에 맞춰도 구멍이 안 남) */
    if (o->kind == OK_CIRCLE) {
        for (int j = 0; j <= G; j++)
            for (int i = 0; i <= G; i++) {
                double x = 2.0 * i / G - 1, y = 1 - 2.0 * j / G;
                PUSHV(0.5 * x * sqrt(1 - y * y / 2), 0.5 * y * sqrt(1 - x * x / 2));
            }
        for (int j = 0; j < G; j++)
            for (int i = 0; i < G; i++) {
                int a = j * (G + 1) + i;
                PUSHI(a, a + 1, a + G + 2);
                PUSHI(a, a + G + 2, a + G + 1);
            }
    } else if (o->kind == OK_POLY && o->npts >= 3) {
        int k = sf->n * 2;
        if (k < 2) k = 2;
        for (int f = 1; f + 1 < o->npts; f++) { /* fillPoly 처럼 첫 꼭짓점에서 부채꼴 · 삼각형마다 k × k 로 */
            double A[2] = {o->pts[0][0] / o->pbase[0], o->pts[0][1] / o->pbase[1]},
                   B[2] = {o->pts[f][0] / o->pbase[0], o->pts[f][1] / o->pbase[1]},
                   C[2] = {o->pts[f + 1][0] / o->pbase[0], o->pts[f + 1][1] / o->pbase[1]};
            if (o->scale[0] < 0) {
                A[0] = -A[0];
                B[0] = -B[0];
                C[0] = -C[0];
            }
            if (o->scale[1] < 0) {
                A[1] = -A[1];
                B[1] = -B[1];
                C[1] = -C[1];
            }
            int base = nv;
            for (int i = 0; i <= k; i++)
                for (int j = 0; j <= k - i; j++) {
                    double a = (double)i / k, b = (double)j / k;
                    PUSHV(A[0] + (B[0] - A[0]) * a + (C[0] - A[0]) * b, A[1] + (B[1] - A[1]) * a + (C[1] - A[1]) * b);
                }
#define SIX(i, j) (base + (i) * (k + 1) - (i) * ((i) - 1) / 2 + (j))
            for (int i = 0; i < k; i++)
                for (int j = 0; j < k - i; j++) {
                    PUSHI(SIX(i, j), SIX(i + 1, j), SIX(i, j + 1));
                    if (j < k - 1 - i) PUSHI(SIX(i + 1, j), SIX(i + 1, j + 1), SIX(i, j + 1));
                }
#undef SIX
        }
    } else {
        for (int j = 0; j <= G; j++)
            for (int i = 0; i <= G; i++) PUSHV((double)i / G - 0.5, 0.5 - (double)j / G);
        for (int j = 0; j < G; j++)
            for (int i = 0; i < G; i++) {
                int a = j * (G + 1) + i;
                PUSHI(a, a + 1, a + G + 2);
                PUSHI(a, a + G + 2, a + G + 1);
            }
    }
#undef PUSHV
#undef PUSHI
    double sx = 0, sy = 0, rw = 1, rh = 1;
    int fx = 0, fy = 0;
    if (t) {
        sx = fmin(o->tex.x1, o->tex.x2);
        sy = fmin(o->tex.y1, o->tex.y2);
        rw = fabs(o->tex.x2 - o->tex.x1);
        rh = fabs(o->tex.y2 - o->tex.y1);
        fx = o->tex.x2 < o->tex.x1;
        fy = o->tex.y2 < o->tex.y1;
    }
    SDL_Vertex *v = jb_alloc(sizeof(SDL_Vertex) * (nv ? nv : 1));
    for (int i = 0; i < nv; i++) {
        double q[3] = {L[i][0] + 0.5, L[i][1] + 0.5, 0}, d[3];
        soft_at(sf, q, d);
        double x = cx + (L[i][0] + d[0]) * sw, y = cy + (L[i][1] + d[1]) * sh;
        if (rot) rotPt(px, py, rot, x, y, &x, &y);
        w2s(x, y, &v[i].position.x, &v[i].position.y);
        v[i].color = mod;
        /* 정수 픽셀에 맞춤 — 잘게 나눈 삼각형 사이에 금 (틈) 이 생기지 않게 (SDL 소프트웨어 렌더러는 소수 좌표의 이웃
         * 삼각형 사이를 비움) */
        v[i].position.x = roundf(v[i].position.x);
        v[i].position.y = roundf(v[i].position.y);
        double tu = q[0], tv = 1 - q[1];
        if (fx) tu = 1 - tu;
        if (fy) tv = 1 - tv;
        v[i].tex_coord.x = t ? (float)((sx + tu * rw) / im->w) : 0;
        v[i].tex_coord.y = t ? (float)((sy + tv * rh) / im->h) : 0;
    }
    if (t) geomTex(t, v, nv, idx, ni, mod);
    else SDL_RenderGeometry(ren, NULL, v, nv, idx, ni);
    free(v);
    free(L);
    free(idx);
}

static void softDrawO(Obj *o, double px, double py, double sw, double sh, double rot, double al, int ov, double oa) {
    if (o->hasTex && o->tex.ref) {
        Img *im = adjImg(o, o->tex.ref);
        TexUse keep = o->tex;
        if (o->texRot != 0 && imgLoad(im)) {
            Img *R = rotImg(o, im);
            if (R) {
                im = R;
                o->tex.x1 = 0;
                o->tex.y1 = 0;
                o->tex.x2 = R->w;
                o->tex.y2 = R->h;
            }
        }
        SDL_Texture *t = imgTex(im);
        if (t) {
            softDraw2(o, px, py, px, py, sw, sh, rot, t, im, col(tcol(o), al));
            if (ov) {
                SDL_Texture *s2 = imgSil(im);
                if (s2) softDraw2(o, px, py, px, py, sw, sh, rot, s2, im, col(o->ovColor, oa));
            }
        }
        o->tex = keep;
        return;
    }
    softDraw2(o, px, py, px, py, sw, sh, rot, NULL, NULL, col(ocol(o), al));
    if (ov) softDraw2(o, px, py, px, py, sw, sh, rot, NULL, NULL, col(o->ovColor, oa));
}

/* SteamFunk 2D 기체: 칸 하나 = 화소 하나인 텍스쳐 (투명도 = 1 − e^(−밀도 × 짙기) · 색 = 기본색 ↔ 뜨거운 색 (온도)) 를
 * 상자 크기로 늘려 (선형) 그림 */
static void gasPix(Gas *g, int r0, int g0, int b0, int r1, int g1, int b1, int i, int j, unsigned char *q) {
    int c = i + g->N[0] * j;
    double d = g->d[c], T = g->T[c], a = 1 - exp(-d * g->opac), h = g->hasHot ? fmin(1, T * 1.2) : 0;
    q[0] = (unsigned char)(r0 + (r1 - r0) * h);
    q[1] = (unsigned char)(g0 + (g1 - g0) * h);
    q[2] = (unsigned char)(b0 + (b1 - b0) * h);
    if (g->hasHot && T > 0.05) a = fmin(1, a + 0.35 * fmin(1, T)); /* 뜨거운 곳은 연기가 옅어도 보임 (불꽃) */
    q[3] = (unsigned char)(fmax(0, fmin(1, a)) * 255 + 0.5);
}

static void gasDraw2(Obj *o, double al) {
    Gas *g = o->gas;
    int W = g->N[0], H = g->N[1];
    if (!g->px) {
        g->px = jb_alloc((size_t)W * H * 4);
        g->dirty = 1;
    }
    if (!g->tex) {
        SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H);
        if (!t) return;
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
        g->tex = t;
        g->dirty = 1;
    }
    if (g->dirty) {
        int r0, g0, b0, r1, g1, b1;
        hexRGB(g->color, &r0, &g0, &b0);
        if (g->hasHot) hexRGB(g->hot, &r1, &g1, &b1);
        else {
            r1 = r0;
            g1 = g0;
            b1 = b0;
        }
        /* 세계 y 는 위로 · 텍스쳐 줄 0 = 위 */
        for (int j = 0; j < H; j++)
            for (int i = 0; i < W; i++)
                gasPix(g, r0, g0, b0, r1, g1, b1, i, j, g->px + ((size_t)(H - 1 - j) * W + i) * 4);
        SDL_UpdateTexture((SDL_Texture *)g->tex, NULL, g->px, W * 4);
        g->dirty = 0;
    }
    double ew = W * g->cs, eh = H * g->cs;
    drawTexQuad((SDL_Texture *)g->tex, g->lo[0] + ew / 2, g->lo[1] + eh / 2, ew, eh, 0, (Uint8)(al * 255 + 0.5));
}

void rd_gas_gone(Gas *g) {
    if (g->tex) SDL_DestroyTexture((SDL_Texture *)g->tex);
    g->tex = NULL;
}

/* ---------- Canvas 입력칸 (can.setInputBox) — 글 · 커서 · 선택 · 조합 중 밑줄 · 안내 글 (칸 안으로 잘라 그림) ---------- */
double rd_text_w(const char *s, int n, double size) { /* 앞 n 바이트의 폭 (세계 단위 · 글자 크기 size) */
    if (n <= 0 || !s || !*s) return 0;
    char sb[256];
    char *b = n < (int)sizeof sb ? sb : jb_alloc((size_t)n + 1);
    memcpy(b, s, n);
    b[n] = 0;
    FK fk = fontK();
    double w = lineMeasure(b, size / fk.k).width;
    if (b != sb) free(b);
    return w;
}
