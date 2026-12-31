/* render/r01c_coladj.c — 오브젝트의 색조 · 채도 · 명도 (dis · oje.setObjHue · setObjSat · setObjBright)
 *   Obj.ca = [색조, 채도, 명도] · Obj.caM 의 비트 k = 그 값이 절댓값 ("set") · 없으면 원래 색 기준 ("mul": 색조는
 *     더하는 각도 · 나머지는 배율)
 *   단색 = ocol(o) · 그림 = adjImg (바꾼 사본 · 같은 그림 + 같은 값은 함께 씀) · 동영상 = vidTex 가 장면마다 adjPix */
typedef struct {
    float ca[3];
    int cam;
    const unsigned char *src;
    unsigned char *dst;
    int w;
} AdjQ;

/* 차례: 색조 → 채도 → 명도. "mul" 의 채도 · 명도는 화면 전체의 dis.setSaturation · setBright 와 같은 식 (0 = 밝기를
 * 지킨 흑백) · "set" 은 HSV 의 S · V */
static inline void adjPx(const AdjQ *Q, const unsigned char *s, unsigned char *d) {
    float c[3] = {s[0], s[1], s[2]}, mx = fmaxf(c[0], fmaxf(c[1], c[2])), mn = fminf(c[0], fminf(c[1], c[2])),
          D = mx - mn;
    d[3] = s[3];
    if (D > 0 && ((Q->cam & 1) || Q->ca[0] != 0)) {
        float h = mx == c[0] ? (c[1] - c[2]) / D : mx == c[1] ? 2 + (c[2] - c[0]) / D : 4 + (c[0] - c[1]) / D;
        h = Q->cam & 1 ? Q->ca[0] / 60 : h + Q->ca[0] / 60;
        h -= 6 * floorf(h / 6);
        c[0] = mn + D * fmaxf(0, fminf(1, fabsf(h - 3) - 1));
        c[1] = mn + D * fmaxf(0, fminf(1, 2 - fabsf(h - 2)));
        c[2] = mn + D * fmaxf(0, fminf(1, 2 - fabsf(h - 4)));
    }
    if (Q->cam & 2) {
        if (D > 0) {
            float k = Q->ca[1] * mx / D;
            for (int q = 0; q < 3; q++) c[q] = mx - (mx - c[q]) * k;
        }
    } else if (Q->ca[1] != 1) {
        float L = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
        mx = 0;
        for (int q = 0; q < 3; q++) {
            c[q] = fmaxf(0, fminf(255, L + (c[q] - L) * Q->ca[1]));
            mx = fmaxf(mx, c[q]);
        }
    }
    if (Q->cam & 4) {
        float v = Q->ca[2] * 255;
        if (mx > 0)
            for (int q = 0; q < 3; q++) c[q] *= v / mx;
        else c[0] = c[1] = c[2] = v;
    } else
        for (int q = 0; q < 3; q++) c[q] *= Q->ca[2];
    for (int q = 0; q < 3; q++) d[q] = (unsigned char)(fmaxf(0, fminf(255, c[q])) + 0.5f);
}

static void adjRows(void *cx, int a, int b) {
    const AdjQ *Q = cx;
    for (long i = (long)a * Q->w; i < (long)b * Q->w; i++) adjPx(Q, Q->src + i * 4, Q->dst + i * 4);
}

static void adjPix(const Obj *o, const unsigned char *src, unsigned char *dst, int w, int h) {
    AdjQ Q;
    memcpy(Q.ca, o->ca, sizeof Q.ca);
    Q.cam = o->caM;
    Q.src = src;
    Q.dst = dst;
    Q.w = w;
    jb_pfor(h, adjRows, &Q, 1 + 40000 / (w > 0 ? w : 1));
}

void rd_adj_rgb(const Obj *o, double *rgb) { /* 0 ~ 255 */
    if (!o->caOn) return;
    AdjQ Q;
    memcpy(Q.ca, o->ca, sizeof Q.ca);
    Q.cam = o->caM;
    unsigned char p[4] = {0, 0, 0, 255};
    for (int q = 0; q < 3; q++) p[q] = (unsigned char)fmax(0, fmin(255, rgb[q] + 0.5));
    adjPx(&Q, p, p);
    for (int q = 0; q < 3; q++) rgb[q] = p[q];
}

static const char *adjHex(Obj *o, const char *hex) { /* 색 글자 → 바꾼 색 (다음에 부를 때까지) */
    if (!o->caOn) return hex;
    int r, g, b;
    hexRGB(hex, &r, &g, &b);
    double c[3] = {r, g, b};
    rd_adj_rgb(o, c);
    snprintf(o->cc, sizeof o->cc, "#%02x%02x%02x", (int)c[0] & 255, (int)c[1] & 255, (int)c[2] & 255);
    return o->cc;
}

static const char *ocol(Obj *o) { return o->caOn ? adjHex(o, o->color) : o->color; }

/* 그림을 입힌 것의 덧색 — 바꾼 사본에는 이미 곱해져 있음 */
static const char *tcol(Obj *o) { return o->caOn ? "#ffffff" : o->color; }

static int caSame(const Obj *a, const Obj *b) {
    return a->caOn == b->caOn && (!a->caOn || (a->caM == b->caM && !memcmp(a->ca, b->ca, sizeof a->ca)));
}

typedef struct {
    Img im;
    const void *src;
    const unsigned char *spx;
    float ca[3];
    int cam;
    char col[8];
    long last;
    unsigned ver;
} AdjE;

static AdjE **AJ;
static int nAJ, capAJ;
static unsigned AJ_VER;
static double AJ_GC;

static void adjFree(int i) {
    Img *R = &AJ[i]->im;
    if (R->up) SDL_DestroyTexture(R->up);
    imgLodFree(R);
    if (R->tex) SDL_DestroyTexture(R->tex);
    if (R->sil) SDL_DestroyTexture(R->sil);
    free(R->px);
    free(AJ[i]);
    AJ[i] = AJ[--nAJ];
}

/* 원본 src 의 이 값짜리 사본 · fresh = 내용을 새로 채워야 함
 *   서서히 바뀌는 중에는 지난 프레임보다 전에 쓴 사본을 다시 씀 (직전 프레임 것은 아직 그리는 중일 수 있음) */
static AdjE *adjFind(Obj *o, const void *src, const unsigned char *spx, const char *color, int w, int h, int *fresh) {
    AdjE *E = NULL, *F = NULL;
    *fresh = 0;
    for (int i = 0; i < nAJ && !E; i++) {
        AdjE *a = AJ[i];
        if (a->src != src || a->spx != spx || a->im.w != w || a->im.h != h) continue;
        if (a->cam == o->caM && !memcmp(a->ca, o->ca, sizeof a->ca) && !strcmp(a->col, color)) E = a;
        else if (labs(RT_FRAME - a->last) > 1) F = a;
    }
    if (E) {
        E->last = RT_FRAME;
        return E;
    }
    double now = SDL_GetTicks();
    if (now - AJ_GC > 2000) {
        AJ_GC = now;
        for (int i = 0; i < nAJ; i++)
            if (AJ[i] != F && labs(RT_FRAME - AJ[i]->last) > 600) adjFree(i--);
    }
    if (!F) {
        if (nAJ == capAJ) {
            capAJ = capAJ ? capAJ * 2 : 16;
            AJ = jb_realloc(AJ, sizeof *AJ * capAJ);
        }
        F = AJ[nAJ++] = jb_calloc(sizeof *F);
        F->im.w = w;
        F->im.h = h;
        F->im.loaded = 1;
        F->src = src;
        F->spx = spx;
    }
    memcpy(F->ca, o->ca, sizeof F->ca);
    F->cam = o->caM;
    snprintf(F->col, sizeof F->col, "%s", color);
    F->last = RT_FRAME;
    F->im.ver = ++AJ_VER;
    *fresh = 1;
    return F;
}

static Img *adjImg(Obj *o, Img *im) { /* 바꾼 그림 (바꿀 것이 없으면 원래 그림) */
    if (!o->caOn || im->tlc || !imgLoad(im) || !im->px) return im;
    int fresh;
    AdjE *E = adjFind(o, im, im->px, o->color, im->w, im->h, &fresh);
    Img *R = &E->im;
    if (!fresh) {
        if (!o->caTw) R->hot = 0;
        return R;
    }
    R->path = im->path;
    R->hot = o->caTw != 0;
    if (R->up) {
        SDL_DestroyTexture(R->up);
        R->up = NULL;
    }
    imgLodFree(R);
    size_t n = (size_t)im->w * im->h * 4;
    if (!R->px) R->px = jb_alloc(n);
    const unsigned char *s = im->px;
    int r, g, b;
    hexRGB(o->color, &r, &g, &b);
    if (r < 255 || g < 255 || b < 255) {
        for (size_t i = 0; i < n; i += 4) {
            R->px[i] = (unsigned char)(s[i] * r / 255);
            R->px[i + 1] = (unsigned char)(s[i + 1] * g / 255);
            R->px[i + 2] = (unsigned char)(s[i + 2] * b / 255);
            R->px[i + 3] = s[i + 3];
        }
        s = R->px;
    }
    adjPix(o, s, R->px, im->w, im->h);
    if (R->tex) {
        unsigned char *bl = rgbBleed(R->px, R->w, R->h);
        SDL_UpdateTexture(R->tex, NULL, bl ? bl : R->px, R->w * 4);
        free(bl);
        MIP_DIRTY(R->tex);
    }
    return R;
}
