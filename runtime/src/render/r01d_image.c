/* r01d_image.c — 채우기 · 이미지와 도형 텍스쳐
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void fillRectW(double px, double py, double sw, double sh, double rot, SDL_Color c) {
    if (!rot) {
        float x0, y0, x1, y1;
        w2s(px - sw / 2, py + sh / 2, &x0, &y0);
        w2s(px + sw / 2, py - sh / 2, &x1, &y1);
        SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
        SDL_FRect r = {x0, y0, x1 - x0, y1 - y0};
        SDL_RenderFillRectF(ren, &r);
        return;
    }
    double p[4][2];
    double cs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    for (int i = 0; i < 4; i++) rotPt(px, py, rot, px + cs[i][0] * sw / 2, py + cs[i][1] * sh / 2, &p[i][0], &p[i][1]);
    fillPoly((const double(*)[2])p, 4, c);
}

static void fillEllipse(double px, double py, double sw, double sh, double rot, SDL_Color c) {
    int seg = (int)fmin(256, fmax(24, (sw + sh) * TX_d * TX_z / 4));
    double(*p)[2] = jb_alloc(sizeof(double) * 2 * seg);
    for (int i = 0; i < seg; i++) {
        double a = 2 * M_PI * i / seg;
        rotPt(px, py, rot, px + cos(a) * sw / 2, py + sin(a) * sh / 2, &p[i][0], &p[i][1]);
    }
    fillPoly((const double(*)[2])p, seg, c);
    free(p);
}
#ifndef JB_WASM
extern double RT_FLR[8];
/* JDH_FRAMELOG: 0 텍스쳐 올림 바이트 · 1 밉맵 수 · 2 밉맵 바이트 · 3 붙박이 버퍼 바이트 · 4 텍스쳐 만들기 · 5 흘림
 * 버퍼 바이트 · 6 굽기 수 · 7 먼 나무 그림 굽기 */
static double FL_PRES, RD_PIN[4];
static int FL_ON = -1, FL_RIT;
static long FLC[8];
#define MIP_DIRTY(t) SDL_SetTextureUserData((t), NULL) /* GL 밉맵을 다시 만들게 (텍스쳐 내용이 바뀜) */
#else
#define MIP_DIRTY(t) ((void)0)
static double FL_PRES, RD_PIN[4];
static int FL_ON = -1, FL_RIT;
static long FLC[8];
#endif
typedef struct {
    unsigned char *p, *m, *m2;
    const int *F;
    int w, h;
} BldCx;

static void bleedEdge(void *cx, int y0, int y1) { /* 보이는 칸과 닿은 투명한 칸을 m2 에 표시 */
    const BldCx *Q = cx;
    const unsigned char *m = Q->m;
    int w = Q->w, h = Q->h;
    for (int y = y0; y < y1; y++)
        for (int x = 0; x < w; x++) {
            size_t i = (size_t)y * w + x;
            if (m[i]) continue;
            for (int yy = y > 0 ? y - 1 : 0; yy <= y + 1 && yy < h && !Q->m2[i]; yy++)
                for (int xx = x > 0 ? x - 1 : 0; xx <= x + 1 && xx < w; xx++)
                    if (m[(size_t)yy * w + xx]) {
                        Q->m2[i] = 1;
                        break;
                    }
        }
}

static void bleedFill(void *cx, int q0, int q1) { /* 이번 바퀴의 칸 = 지난 바퀴까지 채운 이웃의 평균 */
    const BldCx *Q = cx;
    const unsigned char *m = Q->m;
    unsigned char *p = Q->p;
    int w = Q->w, h = Q->h;
    for (int q = q0; q < q1; q++) {
        int i = Q->F[q], x = i % w, y = i / w, s3[3] = {0, 0, 0}, k = 0;
        for (int yy = y > 0 ? y - 1 : 0; yy <= y + 1 && yy < h; yy++)
            for (int xx = x > 0 ? x - 1 : 0; xx <= x + 1 && xx < w; xx++) {
                size_t t = (size_t)yy * w + xx;
                if (!m[t]) continue;
                for (int c = 0; c < 3; c++) s3[c] += p[t * 4 + c];
                k++;
            }
        if (k)
            for (int c = 0; c < 3; c++) p[(size_t)i * 4 + c] = (unsigned char)(s3[c] / k);
    }
}

/* 투명한 칸의 색을 옆의 보이는 칸 색으로 채움 (알파는 그대로) — 선형 필터 · 밉맵에서 잎 · 풀 테두리에 흰 · 검은 테가
 * 끼지 않게 */
static unsigned char *rgbBleed(const unsigned char *src, int w, int h) {
    size_t n = (size_t)w * h;
    int any = 0;
    for (size_t i = 0; i < n && !any; i++) any = src[i * 4 + 3] < 255;
    if (!any) return NULL;
    unsigned char *p = jb_alloc(n * 4), *m = jb_alloc(n), *m2 = jb_alloc(n);
    memcpy(p, src, n * 4);
    double av[3] = {0, 0, 0}, aw = 0;
    for (size_t i = 0; i < n; i++) {
        m[i] = src[i * 4 + 3] > 8;
        if (m[i]) {
            double a = src[i * 4 + 3];
            for (int c = 0; c < 3; c++) av[c] += src[i * 4 + c] * a;
            aw += a;
        }
    }
    /* 첫 바퀴만 그림 전체를 훑고 · 그 뒤는 방금 채운 칸의 이웃만 (m2 = 이미 후보에 넣음) — 채운 색은 전체를 훑을 때와 같음 */
    int *F = jb_alloc(sizeof(int) * n), *F2 = jb_alloc(sizeof(int) * n), nf = 0;
    memset(m2, 0, n);
    BldCx B = {p, m, m2, NULL, w, h};
    jb_pfor(h, bleedEdge, &B, n > 60000 ? 32 : 1 << 30);
    for (size_t i = 0; i < n; i++)
        if (m2[i]) F[nf++] = (int)i;
    for (int it = 0; it < 16 && nf; it++) {
        B.F = F;
        jb_pfor(nf, bleedFill, &B, 4000);
        for (int q = 0; q < nf; q++) m[F[q]] = 1;
        int nn = 0;
        for (int q = 0; q < nf; q++) {
            int i = F[q], x = i % w, y = i / w;
            for (int yy = y > 0 ? y - 1 : 0; yy <= y + 1 && yy < h; yy++)
                for (int xx = x > 0 ? x - 1 : 0; xx <= x + 1 && xx < w; xx++) {
                    size_t t = (size_t)yy * w + xx;
                    if (!m[t] && !m2[t]) {
                        m2[t] = 1;
                        F2[nn++] = (int)t;
                    }
                }
        }
        int *t = F;
        F = F2;
        F2 = t;
        nf = nn;
    }
    free(F);
    free(F2);
    for (size_t i = 0; i < n; i++)
        if (!m[i])
            for (int c = 0; c < 3; c++) p[i * 4 + c] = (unsigned char)(aw > 0 ? av[c] / aw : 128);
    free(m);
    free(m2);
    return p;
}
#ifndef JB_WASM
/* 소프트웨어 깊이 버퍼: 3D 삼각형을 CPU 로 칠하려면 텍스쳐 픽셀이 필요 — SDL 텍스쳐는 GPU 에만 있으므로 올릴 때
 * 사본을 둠 (GLManager 가 켜져 있으면 두지 않음) */
#define DBMIPS 10

/* mip = 반씩 줄인 그림들 (이어 붙임 · nm 개 · 불투명한 큰 그림만 · dbMips) · upd = 바뀐 프레임 */
typedef struct {
    SDL_Texture *t;
    int w, h;
    uint32_t *px;
    signed char opq;
    unsigned char use, nm;
    unsigned upd;
    uint32_t *mip;
} DbMir;

static unsigned DBFR; /* opq = 모든 화소가 불투명한지 (0 모름 · 1 불투명 · -1 비침) */
static DbMir *DBM;
static int DBMcap, DBMn;
static int DB_ON = -1; /* -1 = 아직 모름 · JDH_NODEPTH=1 이면 0 */

static int dbOn(void) {
    if (DB_ON < 0) DB_ON = getenv("JDH_NODEPTH") ? 0 : 1;
    return DB_ON && !GLON;
}

static unsigned dbHash(const void *t) {
    uintptr_t k = (uintptr_t)t;
    k ^= k >> 17;
    k *= 0x9E3779B1u;
    return (unsigned)(k ^ (k >> 15));
}

static DbMir *dbFind(SDL_Texture *t) {
    if (!DBMcap || !t) return NULL;
    for (unsigned h = dbHash(t) & (DBMcap - 1);; h = (h + 1) & (DBMcap - 1)) {
        if (DBM[h].t == t) return &DBM[h];
        if (!DBM[h].t) return NULL;
    }
}

static DbMir *dbSlot(SDL_Texture *t) {
    if ((DBMn + 1) * 2 > DBMcap) {
        int oc = DBMcap;
        DbMir *o = DBM;
        DBMcap = oc ? oc * 2 : 256;
        DBM = jb_calloc((size_t)DBMcap * sizeof(DbMir));
        DBMn = 0;
        for (int i = 0; i < oc; i++)
            if (o[i].t && o[i].t != (SDL_Texture *)1) {
                DbMir *d = dbSlot(o[i].t);
                *d = o[i];
            }
        free(o);
    }
    unsigned h = dbHash(t) & (DBMcap - 1);
    while (DBM[h].t && DBM[h].t != t) h = (h + 1) & (DBMcap - 1);
    if (!DBM[h].t) {
        DBM[h].t = t;
        DBMn++;
    }
    return &DBM[h];
}

static int dbUpd(SDL_Texture *t, const SDL_Rect *rc, const void *px, int pitch) {
    if (t && px && dbOn()) {
        Uint32 f;
        int a, w, h;
        if (!SDL_QueryTexture(t, &f, &a, &w, &h) && f == SDL_PIXELFORMAT_ABGR8888 && w > 0 && h > 0) {
            DbMir *m = dbSlot(t);
            m->opq = 0;
            free(m->mip);
            m->mip = NULL;
            m->nm = 0;
            m->upd = DBFR;
            if (!m->px || m->w != w || m->h != h) {
                free(m->px);
                m->px = jb_calloc((size_t)w * h * 4);
                m->w = w;
                m->h = h;
            }
            int x0 = rc ? rc->x : 0, y0 = rc ? rc->y : 0, rw = rc ? rc->w : w, rh = rc ? rc->h : h;
            if (x0 >= 0 && y0 >= 0 && x0 + rw <= w && y0 + rh <= h)
                for (int y = 0; y < rh; y++)
                    memcpy(m->px + (size_t)(y0 + y) * w + x0, (const char *)px + (size_t)y * pitch, (size_t)rw * 4);
        }
    }
    return SDL_UpdateTexture(t, rc, px, pitch);
}

static void dbDel(SDL_Texture *t) {
    DbMir *m = dbFind(t);
    if (m) { /* 지운 칸 뒤의 이어진 칸을 다시 넣음 (열린 주소법) */
        free(m->px);
        free(m->mip);
        unsigned h = (unsigned)(m - DBM);
        DBM[h].t = NULL;
        DBM[h].px = NULL;
        DBM[h].mip = NULL;
        DBM[h].nm = 0;
        DBMn--;
        for (unsigned j = (h + 1) & (DBMcap - 1); DBM[j].t; j = (j + 1) & (DBMcap - 1)) {
            DbMir e = DBM[j];
            DBM[j].t = NULL;
            DBM[j].px = NULL;
            DBM[j].mip = NULL;
            DBM[j].nm = 0;
            DBMn--;
            DbMir *d = dbSlot(e.t);
            *d = e;
        }
    }
    SDL_DestroyTexture(t);
}

#define SDL_UpdateTexture(t, r, p, q) dbUpd((t), (r), (p), (q))
#define SDL_DestroyTexture(t) dbDel(t)
static int dbDraw(void);
#endif
static SDL_Texture *imgTex(Img *im) {
    if (im->tex) return im->tex;
    if (!imgLoad(im)) return NULL;
    im->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, im->w, im->h);
    if (!im->tex) return NULL;
    {
        unsigned char *bl = im->raw ? NULL : rgbBleed(im->px, im->w, im->h);
        SDL_UpdateTexture(im->tex, NULL, bl ? bl : im->px, im->w * 4);
        free(bl);
    }
    SDL_SetTextureBlendMode(im->tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(im->tex, SDL_ScaleModeNearest);
    return im->tex;
}

/* 3D 면용 텍스쳐: 픽셀을 정수 배 (가장 긴 변 2048 까지 · 최대 8 배) 로 그대로 키운 뒤 부드럽게 (선형) 그림 —
 *   칸 (텍셀) 은 선명하게 · 칸 경계만 1/배 텍셀 폭으로 매끈하게 (가장 가까운 픽셀 = 계단 · 그냥 선형 = 흐림 · 둘 다 피함) */
static SDL_Texture *imgTexUp(Img *im) {
    if (im->up) return im->up;
    if (!imgLoad(im)) return NULL;
    int M = im->w > im->h ? im->w : im->h, k = M > 0 ? 2048 / M : 1;
    if (k > 8) k = 8;
    if (k <= 1 || im->hot) {
        SDL_Texture *t = imgTex(im);
        if (t) SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
        return t;
    }
    int W = im->w * k, H = im->h * k;
    uint32_t *p = jb_alloc((size_t)W * H * 4);
    unsigned char *bl = rgbBleed(im->px, im->w, im->h);
    const uint32_t *s0 = (const uint32_t *)(bl ? bl : im->px);
    for (int y = 0; y < im->h; y++) {
        const uint32_t *row = s0 + (size_t)y * im->w;
        uint32_t *d = p + (size_t)y * k * W, *e = d;
        for (int x = 0; x < im->w; x++) {
            uint32_t c = row[x];
            for (int q = 0; q < k; q++) *e++ = c;
        }
        for (int q = 1; q < k; q++) memcpy(d + (size_t)q * W, d, (size_t)W * 4);
    }
    im->up = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H);
    if (im->up) {
        SDL_UpdateTexture(im->up, NULL, p, W * 4);
        SDL_SetTextureBlendMode(im->up, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(im->up, SDL_ScaleModeLinear);
    }
    free(p);
    free(bl);
    return im->up;
}

/* oje.setExRender: 멀리 있는 면의 흐린 텍스쳐 — 단계 L (1 ~ 4) = 가로세로 1/2^L 로 평균내어 줄인 뒤 쌍선형으로 다시
 *   키운 그림 (뭉개짐)
 *   작은 그림을 그대로 쓰면 렌더러에 따라 (선형 필터를 안 쓰는 소프트웨어 렌더러 등) 줄무늬가 생기므로 늘 보통 크기
 *     (긴 변 ≤ 512) 로 만듦 */
static SDL_Texture *pxTexLod(const unsigned char *src, int iw, int ih, int L);

/* tra.setPoliageMipmap: 그림 im 의 밉맵 단계 lv 부터 사용자 그림 u 를 씀 (GL = 그 단계 이하를 u 로 채움 · 기본 그리기
 * = 흐린 단계 대신 u) */
typedef struct {
    Img *im, *u;
    int lv;
} UMip;

static UMip UMP[64];
static int nUMP, IMP_DIRTY;
static SDL_Texture *imgTexLod(Img *im, int L);

static const UMip *umipOf(const Img *im) {
    for (int i = 0; i < nUMP; i++)
        if (UMP[i].im == im) return &UMP[i];
    return NULL;
}

void rd_user_mip(void *img, int lv, void *user) {
    Img *im = img, *u = user;
    if (!im || !u || lv < 1) return;
    int i = 0;
    while (i < nUMP && UMP[i].im != im) i++;
    if (i == nUMP) {
        if (nUMP >= 64) return;
        nUMP++;
    }
    UMP[i].im = im;
    UMP[i].u = u;
    UMP[i].lv = lv;
    IMP_DIRTY = 1;
    if (im->tex) MIP_DIRTY(im->tex);
    if (im->up) MIP_DIRTY(im->up); /* GL 밉맵 다시 */
    for (int L = lv; L <= 4; L++)
        if (im->lod[L - 1]) {
            SDL_DestroyTexture(im->lod[L - 1]);
            im->lod[L - 1] = NULL;
        }
}

static SDL_Texture *imgTexLod(Img *im, int L) {
    {
        const UMip *q = nUMP ? umipOf(im) : NULL;
        if (q && L >= q->lv && q->u != im) return imgTexLod(q->u, L - q->lv);
    }
    if (L < 1) return imgTexUp(im);
    if (L > 4) L = 4;
    if (im->lod[L - 1]) return im->lod[L - 1];
    if (!imgLoad(im) || !im->px) return imgTexUp(im);
    SDL_Texture *t = pxTexLod(im->px, im->w, im->h, L);
    im->lod[L - 1] = t;
    return t ? t : imgTexUp(im);
}

/* 그림 (RGBA) 을 1/2^L 로 평균내어 줄인 뒤 다시 키운 흐린 텍스쳐 */
static SDL_Texture *pxTexLod(const unsigned char *src, int iw, int ih, int L) {
    struct {
        const unsigned char *px;
        int w, h;
    } I_ = {src, iw, ih}, *im = &I_;

    int k = 1 << L, w = (im->w + k - 1) / k, h = (im->h + k - 1) / k;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    float *q = jb_alloc((size_t)w * h * 4 * sizeof(float)); /* 줄인 그림 (색은 알파를 곱해 둠) */
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            double s4[4] = {0, 0, 0, 0};
            int n = 0;
            for (int yy = y * k; yy < y * k + k && yy < im->h; yy++)
                for (int xx = x * k; xx < x * k + k && xx < im->w; xx++) {
                    const unsigned char *c = im->px + ((size_t)yy * im->w + xx) * 4;
                    double a = c[3] / 255.0;
                    s4[0] += c[0] * a;
                    s4[1] += c[1] * a;
                    s4[2] += c[2] * a;
                    s4[3] += c[3];
                    n++;
                }
            float *d = q + ((size_t)y * w + x) * 4;
            for (int c = 0; c < 4; c++) d[c] = (float)(n ? s4[c] / n : 0);
        }
    int M = im->w > im->h ? im->w : im->h, W = im->w, H = im->h;
    if (M > 512) {
        W = (int)((double)im->w * 512 / M + 0.5);
        H = (int)((double)im->h * 512 / M + 0.5);
        if (W < 1) W = 1;
        if (H < 1) H = 1;
    }
    unsigned char *p = jb_alloc((size_t)W * H * 4);
    for (int y = 0; y < H; y++) {
        double fy = (y + 0.5) * h / H - 0.5;
        if (fy < 0) fy = 0;
        int y0 = (int)fy, y1 = y0 + 1 < h ? y0 + 1 : y0;
        double ty = fy - y0;
        for (int x = 0; x < W; x++) {
            double fx = (x + 0.5) * w / W - 0.5;
            if (fx < 0) fx = 0;
            int x0 = (int)fx, x1 = x0 + 1 < w ? x0 + 1 : x0;
            double tx = fx - x0;
            const float *A = q + ((size_t)y0 * w + x0) * 4, *B = q + ((size_t)y0 * w + x1) * 4,
                        *C = q + ((size_t)y1 * w + x0) * 4, *D = q + ((size_t)y1 * w + x1) * 4;
            double v[4];
            for (int c = 0; c < 4; c++)
                v[c] = (A[c] * (1 - tx) + B[c] * tx) * (1 - ty) + (C[c] * (1 - tx) + D[c] * tx) * ty;
            unsigned char *o = p + ((size_t)y * W + x) * 4;
            double a = v[3] / 255.0;
            for (int c = 0; c < 3; c++) {
                double z = a > 1e-6 ? v[c] / a : 0;
                o[c] = (unsigned char)(z > 255 ? 255 : z + 0.5);
            }
            o[3] = (unsigned char)(v[3] > 255 ? 255 : v[3] + 0.5);
        }
    }
    free(q);
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H);
    if (t) {
        SDL_UpdateTexture(t, NULL, p, W * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    }
    free(p);
    return t;
}

static void imgLodFree(Img *im) {
    for (int i = 0; i < 4; i++)
        if (im->lod[i]) {
            SDL_DestroyTexture(im->lod[i]);
            im->lod[i] = NULL;
        }
}

#include "r01c_coladj.c" /* 오브젝트의 색조 · 채도 · 명도 */

static SDL_Texture *imgSil(Img *im) { /* 모양 (불투명한 곳) 만 흰색 — 오버레이 · 빛 번짐 */
    if (im->sil) return im->sil;
    if (!imgLoad(im)) return NULL;
    unsigned char *p = jb_alloc((size_t)im->w * im->h * 4);
    for (int i = 0; i < im->w * im->h; i++) {
        p[i * 4] = p[i * 4 + 1] = p[i * 4 + 2] = 255;
        p[i * 4 + 3] = im->px[i * 4 + 3];
    }
    im->sil = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, im->w, im->h);
    if (im->sil) {
        SDL_UpdateTexture(im->sil, NULL, p, im->w * 4);
        SDL_SetTextureBlendMode(im->sil, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(im->sil, SDL_ScaleModeNearest);
    }
    free(p);
    return im->sil;
}

static void tlDraw(Obj *o, Img *im, double px, double py, double sw, double sh, double rot, double al, int ov,
                   double oa, double vx, double vy, double vw, double vh);

/* 텍스쳐를 삼각형으로 그림 — 색 효과 · 투명도는 정점 색으로 (SDL 2 의 RenderGeometry 는 텍스쳐의 ColorMod · AlphaMod
 * 를 쓰지 않음 · wasm 판은 씀 → 텍스쳐 쪽은 흰색으로 두어 둘 다 한 번만 곱함) */
static void geomTex(SDL_Texture *t, SDL_Vertex *v, int nv, const int *idx, int ni, SDL_Color mod) {
    for (int i = 0; i < nv; i++) v[i].color = mod;
    SDL_SetTextureColorMod(t, 255, 255, 255);
    SDL_SetTextureAlphaMod(t, 255);
    SDL_RenderGeometry(ren, t, v, nv, idx, ni);
    SDL_SetTextureColorMod(t, mod.r, mod.g, mod.b);
    SDL_SetTextureAlphaMod(t, mod.a);
}

/* 다각형의 텍스쳐
 *   꼭짓점 4개 = 그 모양으로 찌그러뜨림 — 1번째 꼭짓점 = 이미지 왼쪽 위 · 2번째 = 오른쪽 위 · 3번째 = 오른쪽 아래 ·
 *     4번째 = 왼쪽 아래
 *     볼록하면 원근 (네 점을 지나는 사영 변환 · 평면 사각형을 비스듬히 본 모양 = 3D 면) · 오목 · 꼬임이면 쌍선형 —
 *       칸으로 나눠 삼각형으로 (SDL_RenderGeometry)
 *   꼭짓점 3개 = 그 모양으로 자름 (임시) — 이미지를 꼭짓점을 감싸는 사각형에 펴고 삼각형 밖은 버림 */
static void polyTex(Obj *o, double px, double py, double rot, SDL_Texture *t, double sx, double sy, double rw,
                    double rh, int fx, int fy, int iw, int ih, SDL_Color mod) {
    double kx = o->scale[0] / o->pbase[0], ky = o->scale[1] / o->pbase[1], P[4][2];
    int n = o->npts > 4 ? 4 : o->npts;
    for (int i = 0; i < n; i++) {
        double x = px + o->pts[i][0] * kx, y = py + o->pts[i][1] * ky;
        if (rot) rotPt(px, py, rot, x, y, &x, &y);
        P[i][0] = x;
        P[i][1] = y;
    }
#define TUV(vx, u, v) \
    do { \
        double tu_ = (u), tv_ = (v); \
        if (fx) tu_ = 1 - tu_; \
        if (fy) tv_ = 1 - tv_; \
        (vx).tex_coord.x = (float)((sx + tu_ * rw) / iw); \
        (vx).tex_coord.y = (float)((sy + tv_ * rh) / ih); \
        (vx).color.r = (vx).color.g = (vx).color.b = (vx).color.a = 255; \
    } while (0)
    if (n == 3) {
        SDL_Vertex v[3];
        int idx[3] = {0, 1, 2};
        for (int i = 0; i < 3; i++) {
            w2s(P[i][0], P[i][1], &v[i].position.x, &v[i].position.y);
            TUV(v[i], o->pts[i][0] / o->pbase[0] + 0.5, 0.5 - o->pts[i][1] / o->pbase[1]);
        }
        geomTex(t, v, 3, idx, 3, mod);
        return;
    }
    /* 화면 좌표에서 계산 (원근은 보이는 모양대로) */
    float S[4][2];
    for (int i = 0; i < 4; i++) w2s(P[i][0], P[i][1], &S[i][0], &S[i][1]);
    /* 볼록한지: 네 모서리의 외적 부호가 모두 같음 */
    int pos = 0, neg = 0;
    for (int i = 0; i < 4; i++) {
        const float *a = S[i], *b = S[(i + 1) & 3], *c = S[(i + 2) & 3];
        double z = (double)(b[0] - a[0]) * (c[1] - b[1]) - (double)(b[1] - a[1]) * (c[0] - b[0]);
        if (z > 1e-9) pos++;
        else if (z < -1e-9) neg++;
    }
    int convex = !(pos && neg) && (pos + neg) >= 3;
    /* 단위 사각형 → 사각형 사영 변환 (Heckbert): (0,0)→S0 (1,0)→S1 (1,1)→S2 (0,1)→S3 */
    double x0 = S[0][0], y0 = S[0][1], x1 = S[1][0], y1 = S[1][1], x2 = S[2][0], y2 = S[2][1], x3 = S[3][0],
           y3 = S[3][1];
    double A = 0, B = 0, Cc = x0, D = 0, E = 0, F = y0, G = 0, H = 0;
    if (convex) {
        double dx1 = x1 - x2, dx2 = x3 - x2, dx3 = x0 - x1 + x2 - x3, dy1 = y1 - y2, dy2 = y3 - y2,
               dy3 = y0 - y1 + y2 - y3, den = dx1 * dy2 - dx2 * dy1;
        if (fabs(dx3) < 1e-9 && fabs(dy3) < 1e-9) {
            A = x1 - x0;
            B = x2 - x1;
            D = y1 - y0;
            E = y2 - y1;
        } else if (fabs(den) > 1e-12) {
            G = (dx3 * dy2 - dx2 * dy3) / den;
            H = (dx1 * dy3 - dx3 * dy1) / den;
            A = x1 - x0 + G * x1;
            B = x3 - x0 + H * x3;
            D = y1 - y0 + G * y1;
            E = y3 - y0 + H * y3;
        } else convex = 0;
        if (convex && (1 + G <= 1e-6 || 1 + H <= 1e-6 || 1 + G + H <= 1e-6)) convex = 0;
    }
    /* 칸 수: 화면에서 가장 긴 변 32 픽셀마다 하나 (4 ~ 24) */
    double L = 0;
    for (int i = 0; i < 4; i++) L = fmax(L, hypot(S[(i + 1) & 3][0] - S[i][0], S[(i + 1) & 3][1] - S[i][1]));
    int N = (int)fmin(24, fmax(4, L / 32));
    SDL_Vertex *v = jb_alloc(sizeof(SDL_Vertex) * (N + 1) * (N + 1));
    int *idx = jb_alloc(sizeof(int) * N * N * 6), k = 0;
    for (int j = 0; j <= N; j++)
        for (int i = 0; i <= N; i++) {
            double u = (double)i / N, w = (double)j / N, X, Y;
            if (convex) {
                double q = G * u + H * w + 1;
                X = (A * u + B * w + Cc) / q;
                Y = (D * u + E * w + F) / q;
            } else {
                X = (1 - w) * ((1 - u) * x0 + u * x1) + w * ((1 - u) * x3 + u * x2);
                Y = (1 - w) * ((1 - u) * y0 + u * y1) + w * ((1 - u) * y3 + u * y2);
            }
            SDL_Vertex *e = &v[j * (N + 1) + i];
            e->position.x = (float)X;
            e->position.y = (float)Y;
            TUV(*e, u, w);
        }
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            int a = j * (N + 1) + i;
            idx[k++] = a;
            idx[k++] = a + 1;
            idx[k++] = a + N + 2;
            idx[k++] = a;
            idx[k++] = a + N + 2;
            idx[k++] = a + N + 1;
        }
    geomTex(t, v, (N + 1) * (N + 1), idx, k, mod);
    free(v);
    free(idx);
#undef TUV
}
