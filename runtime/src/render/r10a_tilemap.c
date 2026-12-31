/* render/r10a_tilemap.c — JSON · base64 · 타일맵
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
static J *jget(J *o, const char *k) {
    if (!o || o->t != 4) return NULL;
    for (int i = 0; i < o->na; i++)
        if (!strcmp(o->k[i], k)) return o->a[i];
    return NULL;
}

static unsigned char *b64dec(const char *s, size_t *len) {
    static int T[256];
    static int init;
    if (!init) {
        for (int i = 0; i < 256; i++) T[i] = -1;
        const char *A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; A[i]; i++) T[(unsigned char)A[i]] = i;
        T['-'] = 62;
        T['_'] = 63;
        init = 1;
    }
    size_t L = strlen(s);
    unsigned char *o = jb_alloc(L * 3 / 4 + 4);
    size_t n = 0;
    uint32_t acc = 0;
    int bits = 0;
    for (size_t i = 0; i < L; i++) {
        int v = T[(unsigned char)s[i]];
        if (v < 0) continue;
        acc = acc << 6 | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            o[n++] = (unsigned char)(acc >> bits & 255);
        }
    }
    *len = n;
    return o;
}

#define TL_CHUNK 1024

typedef struct {
    int w, h;
    double ts;
    int ntex;
    char **texData;
    int *texCol, *texClimb;
    char **texName;
    int nl;
    int *lvis;
    int **ltiles;
    int hasZero, zero[2];
    Img **layerImg;
    unsigned char **texPx;
    int *texW, *texH;
    unsigned char *texAny;
} TL;

TL *tl_parse(const char *path, const char *text, char *err, size_t en) {
    jp = text;
    J *j = jv();
    if (!j) {
        snprintf(err, en, "'%s' 은(는) 올바른 타일맵 파일이 아닙니다 (JSON 이 아님)", path);
        return NULL;
    }
    J *fmt = jget(j, "format"), *layers = jget(j, "layers"), *texs = jget(j, "textures");
    if (!fmt || fmt->t != 2 || strcmp(fmt->s, "jawbreaker-tilemap") || !layers || layers->t != 3 || !texs ||
        texs->t != 3) {
        snprintf(err, en, "'%s' 은(는) 타일맵 에디터의 .tl 파일이 아닙니다", path);
        return NULL;
    }
    TL *t = jb_calloc(sizeof(TL));
    J *jw = jget(j, "width"), *jh = jget(j, "height"), *jt = jget(j, "tileSize");
#define TLN(q) ((q) && (q)->t == 1 && (q)->n >= 1 && (q)->n <= 1e6 ? (int)(q)->n : 0)
    t->w = TLN(jw);
    t->h = TLN(jh);
#undef TLN
    t->ts = jt && jt->t == 1 ? jt->n : jt && jt->t == 2 ? atof(jt->s) : 0;
    if (!(t->w > 0 && t->h > 0 && t->ts > 0) || (double)t->w * t->h > 1e8 || t->ts * t->w > 1e9 || t->ts * t->h > 1e9 ||
        (t->ts * t->w / TL_CHUNK + 1) * (t->ts * t->h / TL_CHUNK + 1) > 1.6e7) {
        snprintf(err, en, "'%s' 의 크기가 올바르지 않습니다", path);
        return NULL;
    }
    t->ntex = texs->na;
    t->texData = jb_calloc(sizeof(char *) * (t->ntex + 1));
    t->texCol = jb_calloc(sizeof(int) * (t->ntex + 1));
    t->texClimb = jb_calloc(sizeof(int) * (t->ntex + 1));
    t->texName = jb_calloc(sizeof(char *) * (t->ntex + 1));
    int miss = 0;
    for (int i = 0; i < t->ntex; i++) {
        J *x = texs->a[i], *d = jget(x, "data"), *c = jget(x, "collider"), *cl = jget(x, "climb"),
          *nm = jget(x, "name");
        t->texData[i] = d && d->t == 2 ? d->s : NULL;
        if (!t->texData[i]) miss++;
        t->texCol[i] = c && ((c->t == 5 || c->t == 1) ? c->n != 0 : c->t == 2 ? *c->s != 0 : c->t >= 3);
        t->texClimb[i] = cl && ((cl->t == 5 || cl->t == 1) ? cl->n != 0 : cl->t == 2 ? *cl->s != 0 : cl->t >= 3);
        t->texName[i] = nm && nm->t == 2 ? nm->s : "";
    }
    if (miss) fprintf(stderr, "⚠ %s: 이미지가 없는 텍스쳐 %d개 — 타일맵 에디터에서 다시 저장하세요\n", path, miss);
    t->nl = layers->na;
    t->lvis = jb_calloc(sizeof(int) * (t->nl + 1));
    t->ltiles = jb_calloc(sizeof(int *) * (t->nl + 1));
    t->layerImg = jb_calloc(sizeof(Img *) * (t->nl + 1));
    for (int li = 0; li < t->nl; li++) {
        J *l = layers->a[li], *v = jget(l, "visible"), *tl = jget(l, "tiles");
        t->lvis[li] = !(v && v->t == 5 && v->n == 0);
        if (!tl || tl->t != 3 || tl->na != t->w * t->h) {
            snprintf(err, en, "'%s' 레이어 %d 의 칸 수가 %d×%d 와 다릅니다", path, li, t->w, t->h);
            return NULL;
        }
        t->ltiles[li] = jb_alloc(sizeof(int) * t->w * t->h);
        for (int i = 0; i < t->w * t->h; i++) {
            J *x = tl->a[i];
            double q = x->t == 1 ? x->n : -1;
            t->ltiles[li][i] = (q == floor(q) && q >= 0 && q < t->ntex) ? (int)q : -1;
        }
        free(tl->a);
        tl->a = NULL;
        tl->na = 0;
    }
    J *z = jget(j, "zero");
    if (z && z->t == 3 && z->na >= 2 && z->a[0]->t == 1 && z->a[1]->t == 1) {
        double a = z->a[0]->n, b = z->a[1]->n;
        if (a == floor(a) && b == floor(b) && a >= 0 && b >= 0 && a < t->w && b < t->h) {
            t->hasZero = 1;
            t->zero[0] = (int)a;
            t->zero[1] = (int)b;
        }
    }
    return t;
}

/* 타일맵 레이어: 전에는 레이어 하나를 (칸 수 × 타일 크기) 픽셀의 그림 한 장으로 미리 그려, 큰 맵은 메모리를 크게 쓰고
 *   GPU 그림 크기 한도 (흔히 4096 ~ 16384) 를 넘으면 맵이 안 보였음 → TL_CHUNK 픽셀 조각으로 나눠, 화면에 처음 보일
 *     때 그 조각만 만들고 보이는 조각만 그림 (빈 조각은 건너뜀) */
/* st: 0 아직 · 1 만듦 · 2 비어 있음 */
typedef struct TLC {
    TL *t;
    int li, nx, ny;
    Img **ck;
    unsigned char *st;
    unsigned *use;
} TLC;

static void tlDecode(TL *t) {
    if (t->texPx) return;
    t->texPx = jb_calloc(sizeof(unsigned char *) * (t->ntex + 1));
    t->texW = jb_calloc(sizeof(int) * (t->ntex + 1));
    t->texH = jb_calloc(sizeof(int) * (t->ntex + 1));
    t->texAny = jb_calloc(t->ntex + 1);
    for (int i = 0; i < t->ntex; i++) {
        const char *d = t->texData[i];
        if (!d) continue;
        const char *comma = strchr(d, ',');
        if (!comma) continue;
        size_t len;
        unsigned char *b = b64dec(comma + 1, &len);
        int n;
        t->texPx[i] = stbi_load_from_memory(b, (int)len, &t->texW[i], &t->texH[i], &n, 4);
        free(b);
        /* 안 보이는 픽셀의 색은 0 (예전 조각 그림과 같게) */
        if (t->texPx[i])
            for (int q = 0, m = t->texW[i] * t->texH[i]; q < m; q++) {
                unsigned char *c = t->texPx[i] + q * 4;
                if (c[3]) t->texAny[i] = 1;
                else c[0] = c[1] = c[2] = 0;
            }
    }
}

/* 만들어 둔 조각은 TL_KEEP 장까지만 — 넘으면 오래 안 보인 것부터 놓음 (넓은 맵을 돌아다니면 조각마다 8 MB 가 끝없이
 * 쌓였음) · 다시 보이면 다시 만듦 */
#define TL_KEEP 48

static struct {
    TLC *k;
    int ci;
} *TLL;

static int nTLL, capTLL;
static unsigned tlFrame;

static void tlTrim(void) {
    while (nTLL > TL_KEEP) {
        int b = -1;
        unsigned old = 0;
        for (int i = 0; i < nTLL; i++) {
            unsigned a = tlFrame - TLL[i].k->use[TLL[i].ci];
            if (a > old) {
                old = a;
                b = i;
            }
        }
        if (b < 0 || old < 30) return; /* 지금 보이는 것은 몇 장이든 그대로 */
        TLC *k = TLL[b].k;
        int ci = TLL[b].ci;
        Img *im = k->ck[ci];
        TLL[b] = TLL[--nTLL];
        if (im->tex) {
            SDL_DestroyTexture(im->tex);
            im->tex = NULL;
        }
        if (im->sil) {
            SDL_DestroyTexture(im->sil);
            im->sil = NULL;
        }
        if (im->up) {
            SDL_DestroyTexture(im->up);
            im->up = NULL;
        }
        imgLodFree(im);
        free(im->px);
        im->px = NULL;
        k->st[ci] = 0;
    }
}

/* 조각 (cx, cy) 의 그림 — 픽셀은 예전 한 장 그림의 같은 자리와 똑같음 */
static Img *tlChunk(TLC *k, int cx, int cy, int W, int H) {
    int ci = cy * k->nx + cx;
    if (k->st[ci]) return k->ck[ci];
    TL *t = k->t;
    tlDecode(t);
    int X0 = cx * TL_CHUNK, Y0 = cy * TL_CHUNK, cw = W - X0 < TL_CHUNK ? W - X0 : TL_CHUNK,
        ch = H - Y0 < TL_CHUNK ? H - Y0 : TL_CHUNK;
    unsigned char *px = jb_calloc((size_t)cw * ch * 4);
    int any = 0;
    int tx0 = (int)floor(X0 / t->ts) - 1, tx1 = (int)ceil((X0 + cw) / t->ts) + 1, ty0 = (int)floor(Y0 / t->ts) - 1,
        ty1 = (int)ceil((Y0 + ch) / t->ts) + 1;
    if (tx0 < 0) tx0 = 0;
    if (ty0 < 0) ty0 = 0;
    if (tx1 > t->w) tx1 = t->w;
    if (ty1 > t->h) ty1 = t->h;
    int *cs = jb_alloc(sizeof(int) * (cw + 1)); /* 타일 안의 가로 자리 → 그림의 가로 자리 (줄마다 다시 계산하지 않게) */
    for (int ty = ty0; ty < ty1; ty++)
        for (int tx = tx0; tx < tx1; tx++) {
            int v = t->ltiles[k->li][ty * t->w + tx];
            if (v < 0 || !t->texPx[v]) continue;
            const unsigned char *tp = t->texPx[v];
            int tw = t->texW[v], th = t->texH[v];
            double x0 = tx * t->ts, y0 = ty * t->ts;
            int A0 = (int)floor(x0 + 0.5), B0 = (int)floor(y0 + 0.5), A1 = (int)floor(x0 + t->ts + 0.5),
                B1 = (int)floor(y0 + t->ts + 0.5);
            if (A0 < X0) A0 = X0;
            if (B0 < Y0) B0 = Y0;
            if (A1 > X0 + cw) A1 = X0 + cw;
            if (B1 > Y0 + ch) B1 = Y0 + ch;
            if (A1 <= A0 || B1 <= B0) continue;
            int line = 1; /* 배율 1 = 한 줄을 그대로 베낌 */
            for (int x = A0; x < A1; x++) {
                int sx = (int)((x - x0 + 0.5) / t->ts * tw);
                if (sx >= tw) sx = tw - 1;
                if (sx < 0) sx = 0;
                cs[x - A0] = sx;
                if (sx != cs[0] + x - A0) line = 0;
            }
            for (int y = B0; y < B1; y++) {
                int sy = (int)((y - y0 + 0.5) / t->ts * th);
                if (sy >= th) sy = th - 1;
                if (sy < 0) sy = 0;
                /* 칸마다 타일 하나라 아래에 깔린 것이 없음 → 그대로 옮김 */
                const uint32_t *sp = (const uint32_t *)(tp + (size_t)sy * tw * 4);
                uint32_t *d = (uint32_t *)(px + ((size_t)(y - Y0) * cw + (A0 - X0)) * 4);
                int n = A1 - A0;
                if (line) memcpy(d, sp + cs[0], (size_t)n * 4);
                else
                    for (int x = 0; x < n; x++) d[x] = sp[cs[x]];
            }
            any |= t->texAny[v];
        }
    free(cs);
    if (!any) {
        free(px);
        k->st[ci] = 2;
        return NULL;
    }
    /* 늘 가까운 픽셀로 그림 → 안 보이는 픽셀에 색을 번지게 할 필요 없음 */
    Img *im = k->ck[ci] ? k->ck[ci] : jb_calloc(sizeof(Img));
    im->path = "tilemap-chunk";
    im->px = px;
    im->w = cw;
    im->h = ch;
    im->loaded = 1;
    im->raw = 1;
    if (nTLL == capTLL) {
        capTLL = capTLL ? capTLL * 2 : 64;
        TLL = jb_realloc(TLL, sizeof(*TLL) * capTLL);
    }
    TLL[nTLL].k = k;
    TLL[nTLL++].ci = ci;
    k->ck[ci] = im;
    k->st[ci] = 1;
    return im;
}

Img *rd_tilemap_layer(TL *t, int li, const char *key) {
    if (t->layerImg[li]) return t->layerImg[li];
    int W = (int)fmax(1, floor(t->w * t->ts + 0.5)), H = (int)fmax(1, floor(t->h * t->ts + 0.5));
    TLC *k = jb_calloc(sizeof(TLC));
    k->t = t;
    k->li = li;
    k->nx = (W + TL_CHUNK - 1) / TL_CHUNK;
    k->ny = (H + TL_CHUNK - 1) / TL_CHUNK;
    k->ck = jb_calloc(sizeof(Img *) * k->nx * k->ny);
    k->st = jb_calloc((size_t)k->nx * k->ny);
    k->use = jb_calloc(sizeof(unsigned) * k->nx * k->ny);
    Img *im = jb_calloc(sizeof(Img));
    im->path = jb_in(key);
    im->w = W;
    im->h = H;
    im->loaded = 1;
    im->tlc = k;
    t->layerImg[li] = im;
    return im;
}

/* 타일맵 레이어 그리기: 조각마다 그 자리에 texDraw (회전 · 뒤집기 · 색 · 투명도 · 덧칠 그대로) · 돌리지 않았으면 화면
 * 밖 조각은 만들지도 그리지도 않음 */
static void tlDraw(Obj *o, Img *im, double px, double py, double sw, double sh, double rot, double al, int ov,
                   double oa, double vx, double vy, double vw, double vh) {
    TLC *k = im->tlc;
    double sx = fmin(o->tex.x1, o->tex.x2), sy = fmin(o->tex.y1, o->tex.y2), rw = fabs(o->tex.x2 - o->tex.x1),
           rh = fabs(o->tex.y2 - o->tex.y1);
    int fx = o->tex.x2 < o->tex.x1, fy = o->tex.y2 < o->tex.y1;
    if (rw <= 0 || rh <= 0) return;
    double L = px - sw / 2, T = py + sh / 2; /* 그림의 왼쪽 위 (세계) */
    int cx0 = (int)floor(sx / TL_CHUNK), cx1 = (int)ceil((sx + rw) / TL_CHUNK), cy0 = (int)floor(sy / TL_CHUNK),
        cy1 = (int)ceil((sy + rh) / TL_CHUNK);
    if (!rot && sw > 0 && sh > 0) { /* 화면에 걸치는 조각의 범위만 (맵이 넓으면 조각이 수백만 개) */
        double u0 = (vx - vw - L) / sw, u1 = (vx + vw - L) / sw, v0 = (T - vy - vh) / sh, v1 = (T - vy + vh) / sh, t_;
        if (fx) {
            t_ = 1 - u1;
            u1 = 1 - u0;
            u0 = t_;
        }
        if (fy) {
            t_ = 1 - v1;
            v1 = 1 - v0;
            v0 = t_;
        }
        cx0 = (int)fmax(cx0, floor((sx + u0 * rw) / TL_CHUNK) - 1);
        cx1 = (int)fmin(cx1, ceil((sx + u1 * rw) / TL_CHUNK) + 1);
        cy0 = (int)fmax(cy0, floor((sy + v0 * rh) / TL_CHUNK) - 1);
        cy1 = (int)fmin(cy1, ceil((sy + v1 * rh) / TL_CHUNK) + 1);
    }
    if (cx0 < 0) cx0 = 0;
    if (cy0 < 0) cy0 = 0;
    if (cx1 > k->nx) cx1 = k->nx;
    if (cy1 > k->ny) cy1 = k->ny;
    {
        static long rf = -1;
        if (rf != tcFrame) {
            rf = tcFrame;
            tlFrame++;
            if (nTLL > TL_KEEP) tlTrim();
        }
    }
    for (int cy = cy0; cy < cy1; cy++)
        for (int cx = cx0; cx < cx1; cx++) {
            double X0 = cx * TL_CHUNK, Y0 = cy * TL_CHUNK, X1 = fmin(im->w, X0 + TL_CHUNK),
                   Y1 = fmin(im->h, Y0 + TL_CHUNK);
            /* 텍스쳐 칸과 겹치는 부분 */
            double a0 = fmax(X0, sx), a1 = fmin(X1, sx + rw), b0 = fmax(Y0, sy), b1 = fmin(Y1, sy + rh);
            if (a1 <= a0 || b1 <= b0) continue;
            double u0 = (a0 - sx) / rw, u1 = (a1 - sx) / rw, v0 = (b0 - sy) / rh, v1 = (b1 - sy) / rh;
            if (fx) {
                double t_ = 1 - u1;
                u1 = 1 - u0;
                u0 = t_;
            }
            if (fy) {
                double t_ = 1 - v1;
                v1 = 1 - v0;
                v0 = t_;
            }
            double wx0 = L + u0 * sw, wx1 = L + u1 * sw, wy0 = T - v0 * sh, wy1 = T - v1 * sh;
            double ccx = (wx0 + wx1) / 2, ccy = (wy0 + wy1) / 2, cw = wx1 - wx0, chh = wy0 - wy1;
            if (!rot && (fabs(ccx - vx) - cw / 2 > vw || fabs(ccy - vy) - chh / 2 > vh)) continue;
            k->use[cy * k->nx + cx] = tlFrame;
            Img *ci = tlChunk(k, cx, cy, im->w, im->h);
            if (!ci) continue;
            ci = adjImg(o, ci);
            Obj q = *o;
            q.pos[0] = ccx;
            q.pos[1] = ccy;
            q.kind = OK_RECT;
            q.tex.ref = ci;
            q.tex.x1 = fx ? a1 - X0 : a0 - X0;
            q.tex.x2 = fx ? a0 - X0 : a1 - X0;
            q.tex.y1 = fy ? b1 - Y0 : b0 - Y0;
            q.tex.y2 = fy ? b0 - Y0 : b1 - Y0;
            SDL_Texture *t = imgTex(ci);
            if (!t) continue;
            texDraw(&q, px, py, cw, chh, rot, t, ci, col(tcol(o), al));
            if (ov) {
                SDL_Texture *s2 = imgSil(ci);
                if (s2) texDraw(&q, px, py, cw, chh, rot, s2, ci, col(o->ovColor, oa));
            }
        }
}
