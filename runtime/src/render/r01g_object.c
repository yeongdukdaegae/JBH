/* r01g_object.c — 오브젝트 하나 그리기 · 라이브러리가 그리는 창구
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* mag.rotateTexture: 텍스쳐 칸 ([x1, y1] ~ [x2, y2] · 반전 포함) 을 그 각도만큼 돌린 그림 (같은 크기 · 가운데 기준 ·
 *   밖으로 나간 모서리는 잘림 · 빈 곳은 투명)
 *   오브젝트마다 하나 기억 (원본 · 칸 · 각도가 같으면 다시 만들지 않음) · 그 뒤로는 칸 = 그림 전체로 보통처럼 그림 */
static Img *rotImg(Obj *o, Img *im) {
    RC *rc = rcOf(o);
    Img *R = &rc->rot;
    if (R->px && rc->rk.src == im && rc->rk.ver == im->ver && rc->rk.x1 == o->tex.x1 && rc->rk.y1 == o->tex.y1 &&
        rc->rk.x2 == o->tex.x2 && rc->rk.y2 == o->tex.y2 && rc->rk.ang == o->texRot)
        return R;
    if (R->tex) SDL_DestroyTexture(R->tex);
    if (R->sil) SDL_DestroyTexture(R->sil);
    if (R->up) SDL_DestroyTexture(R->up);
    imgLodFree(R);
    free(R->px);
    memset(R, 0, sizeof *R);
    double sx = fmin(o->tex.x1, o->tex.x2), sy = fmin(o->tex.y1, o->tex.y2), rw = fabs(o->tex.x2 - o->tex.x1),
           rh = fabs(o->tex.y2 - o->tex.y1);
    int fx = o->tex.x2 < o->tex.x1, fy = o->tex.y2 < o->tex.y1;
    int W = (int)ceil(rw), H = (int)ceil(rh);
    if (W < 1 || H < 1 || W > 8192 || H > 8192) return NULL;
    R->px = jb_calloc((size_t)W * H * 4);
    R->w = W;
    R->h = H;
    R->loaded = 1;
    R->path = im->path;
    double a = o->texRot * D2R, c = cos(a), sn = sin(a), cx = W / 2.0, cy = H / 2.0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            /* 화면은 위가 + 인데 그림은 아래가 + → 시계 반대 방향으로 보이게 거꾸로 돌려 원본 자리를 찾음 */
            double dx = x + 0.5 - cx, dy = y + 0.5 - cy, ux = dx * c - dy * sn, uy = dx * sn + dy * c;
            double u = ux + cx, v = uy + cy;
            if (u < 0 || v < 0 || u >= rw || v >= rh) continue;
            if (fx) u = rw - u;
            if (fy) v = rh - v;
            int ix = (int)floor(sx + u), iy = (int)floor(sy + v);
            if (ix < 0 || iy < 0 || ix >= im->w || iy >= im->h) continue;
            memcpy(R->px + ((size_t)y * W + x) * 4, im->px + ((size_t)iy * im->w + ix) * 4, 4);
        }
    rc->rk.src = im;
    rc->rk.x1 = o->tex.x1;
    rc->rk.y1 = o->tex.y1;
    rc->rk.x2 = o->tex.x2;
    rc->rk.y2 = o->tex.y2;
    rc->rk.ang = o->texRot;
    return R;
}

static void strokeBox(Obj *o, const double *off, const double *size, SDL_Color c) {
    double w = fabs(size[0]), h = fabs(size[1]), r = o->angle * D2R;
    double cs[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
    SDL_FPoint p[5];
    for (int i = 0; i < 5; i++) {
        double x = off[0] + cs[i][0] * w / 2, y = off[1] + cs[i][1] * h / 2, X = o->pos[0] + x * cos(r) - y * sin(r),
               Y = o->pos[1] + x * sin(r) + y * cos(r);
        w2s(X, Y, &p[i].x, &p[i].y);
    }
    SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
    SDL_RenderDrawLinesF(ren, p, 5);
}

/* ---------- 사용자 라이브러리 (JDH) 의 그리기 층 — "draw" (에디터의 JBEXT 와 같은 뜻) ----------
 *   라이브러리마다 하나 · 지울 때까지 남음 · 화면 단위
 *   놓이는 곳 (jdh_draw_layer · 그 뒤에 그리는 것부터): 0 = 자체 (오브젝트 위 · UI 아래 · 기본) · 1 = 오브젝트
 *     (레이어 번호 n 의 오브젝트들 바로 위 — dis.setObjLayer 와 같은 번호)
 *     · 2 = UI (화면에 고정: 카메라를 따르지 않음 · 배율 1 · UI 오브젝트 위) */
enum { XD_RECT, XD_CIRCLE, XD_LINE, XD_TEXT };

enum { XW_OWN, XW_OBJ, XW_UI };

typedef struct {
    int k;
    double a[5];
    char color[8];
    char *text;
    TextImg ti;
    int where, ln;
} XItem;

typedef struct {
    const char *lib;
    XItem *v;
    int n, cap;
    int where, ln;
} XLayer;

static XLayer *XL;
static int NXL;
static int XN[3]; /* 놓이는 곳마다 지금 있는 개수 */
#define XD_MAX 20000 /* 층 하나에 그릴 수 있는 것 */
extern const char *jdh__cur(void);
extern void jdh__fail(const char *fmt, ...);
extern void jdh__redraw(void);
extern int jb_hex_ok(const char *);

static XLayer *xlayer(void) {
    const char *id = jdh__cur();
    for (int i = 0; i < NXL; i++)
        if (!strcmp(XL[i].lib, id)) return &XL[i];
    XL = jb_realloc(XL, sizeof(XLayer) * (NXL + 1));
    memset(&XL[NXL], 0, sizeof(XLayer));
    XL[NXL].lib = id;
    return &XL[NXL++];
}

static void xcolor(const char *c, char out[8]) {
    if (!c || !jb_hex_ok(c)) jdh__fail("색은 헥스코드여야 합니다 (예: \"#ff8800\") — 받은 값: \"%s\"", c ? c : "");
    const char *h = c[0] == '#' ? c + 1 : c;
    if (strlen(h) == 3) snprintf(out, 8, "#%c%c%c%c%c%c", h[0], h[0], h[1], h[1], h[2], h[2]);
    else snprintf(out, 8, "#%s", h);
}

static XItem *xadd(int k, const char *color) {
    XLayer *L = xlayer();
    if (L->n >= XD_MAX)
        jdh__fail("그리기 층에 그린 것이 너무 많습니다 (%d개까지 · jdh_draw_clear 로 지우세요)", XD_MAX);
    if (L->n == L->cap) {
        L->cap = L->cap ? L->cap * 2 : 64;
        L->v = jb_realloc(L->v, sizeof(XItem) * L->cap);
    }
    XItem *it = &L->v[L->n++];
    memset(it, 0, sizeof *it);
    it->k = k;
    xcolor(color, it->color);
    it->where = L->where;
    it->ln = L->ln;
    XN[it->where]++;
    jdh__redraw();
    return it;
}

static void xfree(XItem *it) {
    free(it->text);
    free(it->ti.key);
    if (it->ti.tex) SDL_DestroyTexture(it->ti.tex);
}

void jdh_draw_clear(void) {
    XLayer *L = xlayer();
    if (!L->n) return;
    for (int i = 0; i < L->n; i++) {
        XN[L->v[i].where]--;
        xfree(&L->v[i]);
    }
    L->n = 0;
    jdh__redraw();
}

void jdh_draw_layer(int kind, int n) {
    if (kind < XW_OWN || kind > XW_UI)
        jdh__fail("jdh_draw_layer 의 층은 JDH_LAYER_OWN · JDH_LAYER_OBJECT · JDH_LAYER_UI 중 하나입니다 (받은 값: %d)",
                  kind);
    XLayer *L = xlayer();
    L->where = kind;
    L->ln = kind == XW_OBJ ? n : 0;
}

static int fin(double a, double b, double c, double d) {
    return isfinite(a) && isfinite(b) && isfinite(c) && isfinite(d);
}

void jdh_draw_rect(double x, double y, double w, double h, const char *color) {
    if (!fin(x, y, w, h)) return;
    XItem *it = xadd(XD_RECT, color);
    it->a[0] = x;
    it->a[1] = y;
    it->a[2] = w;
    it->a[3] = h;
}

void jdh_draw_circle(double x, double y, double w, double h, const char *color) {
    if (!fin(x, y, w, h)) return;
    XItem *it = xadd(XD_CIRCLE, color);
    it->a[0] = x;
    it->a[1] = y;
    it->a[2] = w;
    it->a[3] = h;
}

void jdh_draw_line(double x1, double y1, double x2, double y2, double width, const char *color) {
    if (!fin(x1, y1, x2, y2) || !isfinite(width)) return;
    XItem *it = xadd(XD_LINE, color);
    it->a[0] = x1;
    it->a[1] = y1;
    it->a[2] = x2;
    it->a[3] = y2;
    it->a[4] = width;
}

void jdh_draw_text(double x, double y, double size, const char *text, const char *color) {
    if (!fin(x, y, size, 0)) return;
    XItem *it = xadd(XD_TEXT, color);
    it->a[0] = x;
    it->a[1] = y;
    it->a[2] = size;
    it->text = jb_strdup(text ? text : "");
}

static void xdraw(XItem *it, double sc) {
    {
        SDL_Color c = col(it->color, 1);
        double *a = it->a;
        if (it->k == XD_RECT) fillRectW(a[0], a[1], fabs(a[2]), fabs(a[3]), 0, c);
        else if (it->k == XD_CIRCLE) fillEllipse(a[0], a[1], fabs(a[2]), fabs(a[3]), 0, c);
        else if (it->k == XD_LINE) { /* 굵기만큼의 사각형 (끝은 자른 꼴) */
            double dx = a[2] - a[0], dy = a[3] - a[1], L = hypot(dx, dy), hw = fabs(a[4]) / 2;
            if (L <= 0 || hw <= 0) return;
            double nx = -dy / L * hw, ny = dx / L * hw,
                   p[4][2] = {
                       {a[0] + nx, a[1] + ny}, {a[2] + nx, a[3] + ny}, {a[2] - nx, a[3] - ny}, {a[0] - nx, a[1] - ny}};
            fillPoly((const double(*)[2])p, 4, c);
        } else if (it->k == XD_TEXT && it->text && *it->text) {
            textImgMake(&it->ti, it->text, fabs(a[2]), it->color, 0, sc, 0);
            if (it->ti.tex) drawTexQuad(it->ti.tex, a[0], a[1], it->ti.w, it->ti.h, 0, 255);
        }
    }
}

static void xpaint(int where, double sc) { /* 자체 · UI 층: 라이브러리 순서 · 그린 순서대로 */
    if (!XN[where]) return;
    for (int l = 0; l < NXL; l++)
        for (int i = 0; i < XL[l].n; i++)
            if (XL[l].v[i].where == where) xdraw(&XL[l].v[i], sc);
}

/* 오브젝트 층: 레이어 번호 순 (같은 번호는 라이브러리 순서 · 그린 순서) 으로 늘어놓음 */
static XItem **XO;
static int XOcap;

static int xobjList(void) {
    int n = 0;
    if (XOcap < XN[XW_OBJ]) {
        XOcap = XN[XW_OBJ] + 64;
        XO = jb_realloc(XO, sizeof(XItem *) * XOcap);
    }
    for (int l = 0; l < NXL; l++)
        for (int i = 0; i < XL[l].n; i++)
            if (XL[l].v[i].where == XW_OBJ) XO[n++] = &XL[l].v[i];
    /* 안정 정렬 (대개 이미 순서대로) */
    for (int i = 1; i < n; i++) {
        XItem *x = XO[i];
        int j = i - 1;
        while (j >= 0 && XO[j]->ln > x->ln) {
            XO[j + 1] = XO[j];
            j--;
        }
        XO[j + 1] = x;
    }
    return n;
}

/* ================= obJector (3D · 0.9.2) — 모델의 삼각형을 투영해 2D 삼각형으로 그림 (깊이 버퍼 없음 · 삼각형마다
 * 깊이 정렬) ================= */
/* 단위 큐브 (가운데 [0, 0, 0] · 한 변 1) — 부분 1 = 윗면 (+Y) · 2 = +X · 3 = -Z · 4 = -X · 5 = +Z (옆면은 위에서 볼
 *   때 시계 반대) · 6 = 밑면
 *   면마다 [왼쪽 위, 오른쪽 위, 오른쪽 아래, 왼쪽 아래] = 밖에서 볼 때 그림이 바로 서는 차례 (윗면은 그림 위쪽 = -Z ·
 *     밑면은 +Z) */
Model3 *m3_cube(void) {
    static Model3 M;
    if (M.nv) return &M;
    static const double F[6][4][3] = {
        {{-.5, .5, -.5}, {.5, .5, -.5}, {.5, .5, .5}, {-.5, .5, .5}}, /* 1 위 */
        {{.5, .5, .5}, {.5, .5, -.5}, {.5, -.5, -.5}, {.5, -.5, .5}}, /* 2 +X */
        {{.5, .5, -.5}, {-.5, .5, -.5}, {-.5, -.5, -.5}, {.5, -.5, -.5}}, /* 3 -Z */
        {{-.5, .5, -.5}, {-.5, .5, .5}, {-.5, -.5, .5}, {-.5, -.5, -.5}}, /* 4 -X */
        {{-.5, .5, .5}, {.5, .5, .5}, {.5, -.5, .5}, {-.5, -.5, .5}}, /* 5 +Z */
        {{-.5, -.5, .5}, {.5, -.5, .5}, {.5, -.5, -.5}, {-.5, -.5, -.5}} /* 6 아래 */
    };
    M.name = "cube";
    M.nv = 24;
    M.v = jb_alloc(sizeof(double) * 3 * 24);
    M.np = 6;
    M.p = jb_calloc(sizeof(Part3) * 6);
    for (int f = 0; f < 6; f++) {
        for (int k = 0; k < 4; k++) memcpy(M.v[f * 4 + k], F[f][k], sizeof(double) * 3);
        Part3 *p = &M.p[f];
        p->ntri = 2;
        p->t = jb_alloc(sizeof(int) * 6);
        p->uv = jb_alloc(sizeof(float) * 12);
        int b = f * 4; /* (왼위, 왼아래, 오른아래) · (왼위, 오른아래, 오른위) — 밖에서 볼 때 시계 반대 */
        p->t[0][0] = b;
        p->t[0][1] = b + 3;
        p->t[0][2] = b + 2;
        p->t[1][0] = b;
        p->t[1][1] = b + 2;
        p->t[1][2] = b + 1;
        float u0[6] = {0, 0, 0, 1, 1, 1}, u1[6] = {0, 0, 1, 1, 1, 0};
        memcpy(p->uv[0], u0, sizeof u0);
        memcpy(p->uv[1], u1, sizeof u1);
    }
    return &M;
}
