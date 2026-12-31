/* render/r10_window.c — JSON · base64 · 창 · 입력 (키 · 마우스 · 터치) · Emulator 명령 · rd_* API
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
static J *jget(J *o, const char *k) { if (!o || o->t != 4) return NULL; for (int i = 0; i < o->na; i++) if (!strcmp(o->k[i], k)) return o->a[i]; return NULL; }
static unsigned char *b64dec(const char *s, size_t *len) {
    static int T[256]; static int init;
    if (!init) { for (int i = 0; i < 256; i++) T[i] = -1; const char *A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; for (int i = 0; A[i]; i++) T[(unsigned char)A[i]] = i; T['-'] = 62; T['_'] = 63; init = 1; }
    size_t L = strlen(s); unsigned char *o = jb_alloc(L * 3 / 4 + 4); size_t n = 0; uint32_t acc = 0; int bits = 0;
    for (size_t i = 0; i < L; i++) { int v = T[(unsigned char)s[i]]; if (v < 0) continue; acc = acc << 6 | (uint32_t)v; bits += 6; if (bits >= 8) { bits -= 8; o[n++] = (unsigned char)(acc >> bits & 255); } }
    *len = n; return o;
}
#define TL_CHUNK 1024
typedef struct { int w, h; double ts; int ntex; char **texData; int *texCol, *texClimb; char **texName; int nl; int *lvis; int **ltiles; int hasZero, zero[2]; Img **layerImg; unsigned char **texPx; int *texW, *texH; unsigned char *texAny; } TL;
TL *tl_parse(const char *path, const char *text, char *err, size_t en) {
    jp = text; J *j = jv();
    if (!j) { snprintf(err, en, "'%s' 은(는) 올바른 타일맵 파일이 아닙니다 (JSON 이 아님)", path); return NULL; }
    J *fmt = jget(j, "format"), *layers = jget(j, "layers"), *texs = jget(j, "textures");
    if (!fmt || fmt->t != 2 || strcmp(fmt->s, "jawbreaker-tilemap") || !layers || layers->t != 3 || !texs || texs->t != 3) { snprintf(err, en, "'%s' 은(는) 타일맵 에디터의 .tl 파일이 아닙니다", path); return NULL; }
    TL *t = jb_calloc(sizeof(TL));
    J *jw = jget(j, "width"), *jh = jget(j, "height"), *jt = jget(j, "tileSize");
    #define TLN(q) ((q) && (q)->t == 1 && (q)->n >= 1 && (q)->n <= 1e6 ? (int)(q)->n : 0)
    t->w = TLN(jw); t->h = TLN(jh);
    #undef TLN
    t->ts = jt && jt->t == 1 ? jt->n : jt && jt->t == 2 ? atof(jt->s) : 0;
    if (!(t->w > 0 && t->h > 0 && t->ts > 0) || (double)t->w * t->h > 1e8 || t->ts * t->w > 1e9 || t->ts * t->h > 1e9 || (t->ts * t->w / TL_CHUNK + 1) * (t->ts * t->h / TL_CHUNK + 1) > 1.6e7) { snprintf(err, en, "'%s' 의 크기가 올바르지 않습니다", path); return NULL; }
    t->ntex = texs->na; t->texData = jb_calloc(sizeof(char*) * (t->ntex + 1)); t->texCol = jb_calloc(sizeof(int) * (t->ntex + 1)); t->texClimb = jb_calloc(sizeof(int) * (t->ntex + 1)); t->texName = jb_calloc(sizeof(char*) * (t->ntex + 1));
    int miss = 0;
    for (int i = 0; i < t->ntex; i++) {
        J *x = texs->a[i], *d = jget(x, "data"), *c = jget(x, "collider"), *cl = jget(x, "climb"), *nm = jget(x, "name");
        t->texData[i] = d && d->t == 2 ? d->s : NULL; if (!t->texData[i]) miss++;
        t->texCol[i] = c && ((c->t == 5 || c->t == 1) ? c->n != 0 : c->t == 2 ? *c->s != 0 : c->t >= 3);
        t->texClimb[i] = cl && ((cl->t == 5 || cl->t == 1) ? cl->n != 0 : cl->t == 2 ? *cl->s != 0 : cl->t >= 3);
        t->texName[i] = nm && nm->t == 2 ? nm->s : "";
    }
    if (miss) fprintf(stderr, "⚠ %s: 이미지가 없는 텍스쳐 %d개 — 타일맵 에디터에서 다시 저장하세요\n", path, miss);
    t->nl = layers->na; t->lvis = jb_calloc(sizeof(int) * (t->nl + 1)); t->ltiles = jb_calloc(sizeof(int*) * (t->nl + 1)); t->layerImg = jb_calloc(sizeof(Img*) * (t->nl + 1));
    for (int li = 0; li < t->nl; li++) {
        J *l = layers->a[li], *v = jget(l, "visible"), *tl = jget(l, "tiles");
        t->lvis[li] = !(v && v->t == 5 && v->n == 0);
        if (!tl || tl->t != 3 || tl->na != t->w * t->h) { snprintf(err, en, "'%s' 레이어 %d 의 칸 수가 %d×%d 와 다릅니다", path, li, t->w, t->h); return NULL; }
        t->ltiles[li] = jb_alloc(sizeof(int) * t->w * t->h);
        for (int i = 0; i < t->w * t->h; i++) { J *x = tl->a[i]; double q = x->t == 1 ? x->n : -1; t->ltiles[li][i] = (q == floor(q) && q >= 0 && q < t->ntex) ? (int)q : -1; }
        free(tl->a); tl->a = NULL; tl->na = 0;
    }
    J *z = jget(j, "zero");
    if (z && z->t == 3 && z->na >= 2 && z->a[0]->t == 1 && z->a[1]->t == 1) {
        double a = z->a[0]->n, b = z->a[1]->n;
        if (a == floor(a) && b == floor(b) && a >= 0 && b >= 0 && a < t->w && b < t->h) { t->hasZero = 1; t->zero[0] = (int)a; t->zero[1] = (int)b; }
    }
    return t;
}
/* 타일맵 레이어: 전에는 레이어 하나를 (칸 수 × 타일 크기) 픽셀의 그림 한 장으로 미리 그려, 큰 맵은 메모리를 크게 쓰고
 *   GPU 그림 크기 한도 (흔히 4096 ~ 16384) 를 넘으면 맵이 안 보였음 → TL_CHUNK 픽셀 조각으로 나눠, 화면에 처음 보일 때 그 조각만 만들고 보이는 조각만 그림 (빈 조각은 건너뜀) */
typedef struct TLC { TL *t; int li, nx, ny; Img **ck; unsigned char *st; unsigned *use; } TLC;   /* st: 0 아직 · 1 만듦 · 2 비어 있음 */
static void tlDecode(TL *t) {
    if (t->texPx) return;
    t->texPx = jb_calloc(sizeof(unsigned char*) * (t->ntex + 1)); t->texW = jb_calloc(sizeof(int) * (t->ntex + 1)); t->texH = jb_calloc(sizeof(int) * (t->ntex + 1)); t->texAny = jb_calloc(t->ntex + 1);
    for (int i = 0; i < t->ntex; i++) {
        const char *d = t->texData[i]; if (!d) continue;
        const char *comma = strchr(d, ','); if (!comma) continue;
        size_t len; unsigned char *b = b64dec(comma + 1, &len); int n;
        t->texPx[i] = stbi_load_from_memory(b, (int)len, &t->texW[i], &t->texH[i], &n, 4); free(b);
        if (t->texPx[i]) for (int q = 0, m = t->texW[i] * t->texH[i]; q < m; q++) { unsigned char *c = t->texPx[i] + q * 4; if (c[3]) t->texAny[i] = 1; else c[0] = c[1] = c[2] = 0; }   /* 안 보이는 픽셀의 색은 0 (예전 조각 그림과 같게) */
    }
}
/* 만들어 둔 조각은 TL_KEEP 장까지만 — 넘으면 오래 안 보인 것부터 놓음 (넓은 맵을 돌아다니면 조각마다 8 MB 가 끝없이 쌓였음) · 다시 보이면 다시 만듦 */
#define TL_KEEP 48
static struct { TLC *k; int ci; } *TLL; static int nTLL, capTLL; static unsigned tlFrame;
static void tlTrim(void) {
    while (nTLL > TL_KEEP) {
        int b = -1; unsigned old = 0; for (int i = 0; i < nTLL; i++) { unsigned a = tlFrame - TLL[i].k->use[TLL[i].ci]; if (a > old) { old = a; b = i; } }
        if (b < 0 || old < 30) return;   /* 지금 보이는 것은 몇 장이든 그대로 */
        TLC *k = TLL[b].k; int ci = TLL[b].ci; Img *im = k->ck[ci]; TLL[b] = TLL[--nTLL];
        if (im->tex) { SDL_DestroyTexture(im->tex); im->tex = NULL; } if (im->sil) { SDL_DestroyTexture(im->sil); im->sil = NULL; } if (im->up) { SDL_DestroyTexture(im->up); im->up = NULL; } imgLodFree(im);
        free(im->px); im->px = NULL; k->st[ci] = 0;
    }
}
static Img *tlChunk(TLC *k, int cx, int cy, int W, int H) {   /* 조각 (cx, cy) 의 그림 — 픽셀은 예전 한 장 그림의 같은 자리와 똑같음 */
    int ci = cy * k->nx + cx;
    if (k->st[ci]) return k->ck[ci];
    TL *t = k->t; tlDecode(t);
    int X0 = cx * TL_CHUNK, Y0 = cy * TL_CHUNK, cw = W - X0 < TL_CHUNK ? W - X0 : TL_CHUNK, ch = H - Y0 < TL_CHUNK ? H - Y0 : TL_CHUNK;
    unsigned char *px = jb_calloc((size_t)cw * ch * 4); int any = 0;
    int tx0 = (int)floor(X0 / t->ts) - 1, tx1 = (int)ceil((X0 + cw) / t->ts) + 1, ty0 = (int)floor(Y0 / t->ts) - 1, ty1 = (int)ceil((Y0 + ch) / t->ts) + 1;
    if (tx0 < 0) tx0 = 0; if (ty0 < 0) ty0 = 0; if (tx1 > t->w) tx1 = t->w; if (ty1 > t->h) ty1 = t->h;
    int *cs = jb_alloc(sizeof(int) * (cw + 1));   /* 타일 안의 가로 자리 → 그림의 가로 자리 (줄마다 다시 계산하지 않게) */
    for (int ty = ty0; ty < ty1; ty++) for (int tx = tx0; tx < tx1; tx++) {
        int v = t->ltiles[k->li][ty * t->w + tx]; if (v < 0 || !t->texPx[v]) continue;
        const unsigned char *tp = t->texPx[v]; int tw = t->texW[v], th = t->texH[v];
        double x0 = tx * t->ts, y0 = ty * t->ts;
        int A0 = (int)floor(x0 + 0.5), B0 = (int)floor(y0 + 0.5), A1 = (int)floor(x0 + t->ts + 0.5), B1 = (int)floor(y0 + t->ts + 0.5);
        if (A0 < X0) A0 = X0; if (B0 < Y0) B0 = Y0; if (A1 > X0 + cw) A1 = X0 + cw; if (B1 > Y0 + ch) B1 = Y0 + ch;
        if (A1 <= A0 || B1 <= B0) continue;
        int line = 1;   /* 배율 1 = 한 줄을 그대로 베낌 */
        for (int x = A0; x < A1; x++) { int sx = (int)((x - x0 + 0.5) / t->ts * tw); if (sx >= tw) sx = tw - 1; if (sx < 0) sx = 0; cs[x - A0] = sx; if (sx != cs[0] + x - A0) line = 0; }
        for (int y = B0; y < B1; y++) {
            int sy = (int)((y - y0 + 0.5) / t->ts * th); if (sy >= th) sy = th - 1; if (sy < 0) sy = 0;
            const uint32_t *sp = (const uint32_t *)(tp + (size_t)sy * tw * 4); uint32_t *d = (uint32_t *)(px + ((size_t)(y - Y0) * cw + (A0 - X0)) * 4); int n = A1 - A0;   /* 칸마다 타일 하나라 아래에 깔린 것이 없음 → 그대로 옮김 */
            if (line) memcpy(d, sp + cs[0], (size_t)n * 4); else for (int x = 0; x < n; x++) d[x] = sp[cs[x]];
        }
        any |= t->texAny[v];
    }
    free(cs);
    if (!any) { free(px); k->st[ci] = 2; return NULL; }
    Img *im = k->ck[ci] ? k->ck[ci] : jb_calloc(sizeof(Img)); im->path = "tilemap-chunk"; im->px = px; im->w = cw; im->h = ch; im->loaded = 1; im->raw = 1;   /* 늘 가까운 픽셀로 그림 → 안 보이는 픽셀에 색을 번지게 할 필요 없음 */
    if (nTLL == capTLL) { capTLL = capTLL ? capTLL * 2 : 64; TLL = jb_realloc(TLL, sizeof(*TLL) * capTLL); } TLL[nTLL].k = k; TLL[nTLL++].ci = ci;
    k->ck[ci] = im; k->st[ci] = 1; return im;
}
Img *rd_tilemap_layer(TL *t, int li, const char *key) {
    if (t->layerImg[li]) return t->layerImg[li];
    int W = (int)fmax(1, floor(t->w * t->ts + 0.5)), H = (int)fmax(1, floor(t->h * t->ts + 0.5));
    TLC *k = jb_calloc(sizeof(TLC)); k->t = t; k->li = li; k->nx = (W + TL_CHUNK - 1) / TL_CHUNK; k->ny = (H + TL_CHUNK - 1) / TL_CHUNK;
    k->ck = jb_calloc(sizeof(Img*) * k->nx * k->ny); k->st = jb_calloc((size_t)k->nx * k->ny); k->use = jb_calloc(sizeof(unsigned) * k->nx * k->ny);
    Img *im = jb_calloc(sizeof(Img)); im->path = jb_in(key); im->w = W; im->h = H; im->loaded = 1; im->tlc = k;
    t->layerImg[li] = im;
    return im;
}

/* 타일맵 레이어 그리기: 조각마다 그 자리에 texDraw (회전 · 뒤집기 · 색 · 투명도 · 덧칠 그대로) · 돌리지 않았으면 화면 밖 조각은 만들지도 그리지도 않음 */
static void tlDraw(Obj *o, Img *im, double px, double py, double sw, double sh, double rot, double al, int ov, double oa, double vx, double vy, double vw, double vh) {
    TLC *k = im->tlc;
    double sx = fmin(o->tex.x1, o->tex.x2), sy = fmin(o->tex.y1, o->tex.y2), rw = fabs(o->tex.x2 - o->tex.x1), rh = fabs(o->tex.y2 - o->tex.y1);
    int fx = o->tex.x2 < o->tex.x1, fy = o->tex.y2 < o->tex.y1;
    if (rw <= 0 || rh <= 0) return;
    double L = px - sw / 2, T = py + sh / 2;   /* 그림의 왼쪽 위 (세계) */
    int cx0 = (int)floor(sx / TL_CHUNK), cx1 = (int)ceil((sx + rw) / TL_CHUNK), cy0 = (int)floor(sy / TL_CHUNK), cy1 = (int)ceil((sy + rh) / TL_CHUNK);
    if (!rot && sw > 0 && sh > 0) {   /* 화면에 걸치는 조각의 범위만 (맵이 넓으면 조각이 수백만 개) */
        double u0 = (vx - vw - L) / sw, u1 = (vx + vw - L) / sw, v0 = (T - vy - vh) / sh, v1 = (T - vy + vh) / sh, t_;
        if (fx) { t_ = 1 - u1; u1 = 1 - u0; u0 = t_; } if (fy) { t_ = 1 - v1; v1 = 1 - v0; v0 = t_; }
        cx0 = (int)fmax(cx0, floor((sx + u0 * rw) / TL_CHUNK) - 1); cx1 = (int)fmin(cx1, ceil((sx + u1 * rw) / TL_CHUNK) + 1); cy0 = (int)fmax(cy0, floor((sy + v0 * rh) / TL_CHUNK) - 1); cy1 = (int)fmin(cy1, ceil((sy + v1 * rh) / TL_CHUNK) + 1);
    }
    if (cx0 < 0) cx0 = 0; if (cy0 < 0) cy0 = 0; if (cx1 > k->nx) cx1 = k->nx; if (cy1 > k->ny) cy1 = k->ny;
    { static long rf = -1; if (rf != tcFrame) { rf = tcFrame; tlFrame++; if (nTLL > TL_KEEP) tlTrim(); } }
    for (int cy = cy0; cy < cy1; cy++) for (int cx = cx0; cx < cx1; cx++) {
        double X0 = cx * TL_CHUNK, Y0 = cy * TL_CHUNK, X1 = fmin(im->w, X0 + TL_CHUNK), Y1 = fmin(im->h, Y0 + TL_CHUNK);
        double a0 = fmax(X0, sx), a1 = fmin(X1, sx + rw), b0 = fmax(Y0, sy), b1 = fmin(Y1, sy + rh);   /* 텍스쳐 칸과 겹치는 부분 */
        if (a1 <= a0 || b1 <= b0) continue;
        double u0 = (a0 - sx) / rw, u1 = (a1 - sx) / rw, v0 = (b0 - sy) / rh, v1 = (b1 - sy) / rh;
        if (fx) { double t_ = 1 - u1; u1 = 1 - u0; u0 = t_; }
        if (fy) { double t_ = 1 - v1; v1 = 1 - v0; v0 = t_; }
        double wx0 = L + u0 * sw, wx1 = L + u1 * sw, wy0 = T - v0 * sh, wy1 = T - v1 * sh;
        double ccx = (wx0 + wx1) / 2, ccy = (wy0 + wy1) / 2, cw = wx1 - wx0, chh = wy0 - wy1;
        if (!rot && (fabs(ccx - vx) - cw / 2 > vw || fabs(ccy - vy) - chh / 2 > vh)) continue;
        k->use[cy * k->nx + cx] = tlFrame; Img *ci = tlChunk(k, cx, cy, im->w, im->h); if (!ci) continue; ci = adjImg(o, ci);
        Obj q = *o; q.pos[0] = ccx; q.pos[1] = ccy; q.kind = OK_RECT;
        q.tex.ref = ci; q.tex.x1 = fx ? a1 - X0 : a0 - X0; q.tex.x2 = fx ? a0 - X0 : a1 - X0; q.tex.y1 = fy ? b1 - Y0 : b0 - Y0; q.tex.y2 = fy ? b0 - Y0 : b1 - Y0;
        SDL_Texture *t = imgTex(ci); if (!t) continue;
        texDraw(&q, px, py, cw, chh, rot, t, ci, col(tcol(o), al));
        if (ov) { SDL_Texture *s2 = imgSil(ci); if (s2) texDraw(&q, px, py, cw, chh, rot, s2, ci, col(o->ovColor, oa)); }
    }
}

/* ---------- 입력 ---------- */
static long fN;   /* 프레임 번호 (RT_FRAME 과 같음) */
static int pDown; static long tapF = -9; static double mx, my; static int mIn; static int lkDX, lkDY; static float lkFX, lkFY;
static Click clickLog[32]; static int nClick;
static PtrEv ptrLog[256]; static int nPtr; static long pSeq;
static double ptrs[16][3]; static int nPtrs;
static double fing[16][3]; static int nFing;   /* 화면에 닿은 손가락 (id · x · y) — 닿은 차례 · can.TouchCount · Touch1X … */
static double wheelSum;                        /* can.Wheel — 휠 · 터치패드 두 손가락 누적 (위 / 오므림 반대 = +) */
static struct { int sc; char names[4][24]; int n; } held[64]; static int nHeld;
static struct { char name[24]; long f; } taps[64]; static int nTaps;
static double downAt[16][4]; static int nDown;   /* id, x, y, f */
void rd_units_win(double ux, double uy, double *x, double *y, double *k) {   /* toUnits 의 반대 (UI 단위 → 창 좌표 · k = 단위 하나의 창 픽셀) */
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph);
    int ow = pw, oh = ph; if (ren) SDL_GetRendererOutputSize(ren, &ow, &oh);
    double sx = w ? (double)ow / w : 1, sy = h ? (double)oh / h : 1, u = unitPx();
    *x = (ux * u + pw / 2.0) / sx; *y = (ph / 2.0 - uy * u) / sy; *k = u / sx;
}
static void toUnits(int x, int y, double *ux, double *uy) {
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph);
    int ow = pw, oh = ph; if (PGV.w && ren && pg_on()) SDL_GetRendererOutputSize(ren, &ow, &oh), PGV.on = 1, pixSize(&pw, &ph);   /* PageJaw 게임 칸: 창 픽셀 → 칸 안 */
    double sx = w ? (double)ow / w : 1, sy = h ? (double)oh / h : 1, u = unitPx(), X = x * sx, Y = y * sy;
    if (PGV.on) { X -= PGV.x; Y -= PGV.y; PGV.on = 0; }
    *ux = (X - pw / 2.0) / u; *uy = (ph / 2.0 - Y) / u;
}
void rd_to_units(int x, int y, double *ux, double *uy) { toUnits(x, y, ux, uy); }   /* Emulator pick */
/* Emulator 편집 모드의 마우스 — 왼쪽: 손잡이를 끌면 옮기기 · 크기 · 돌리기 / 빈 곳을 누르면 고르기 (같은 것을 또 누르면 한 단계 안쪽: 묶음 → 부분)
 *   오른쪽 끌기 = 자유 시점 돌리기 · 가운데 끌기 = 옮기기 · 휠 = 가까이 / 멀리 · Ctrl = 눈금 (15° · 0.1 배) */
static struct { int drag, axis, moved, lpick; double m0[2], last[2], p0[3], s0[3], r0[3], a0, c0[2]; } GD;
static int EMU_CAMAUTO, OVLPAUSED;   /* 멈춘 동안 돌린 시점 (계속하면 게임 카메라로) · 오버레이가 멈춤 */
static double gzSeg(double px, double py, double x0, double y0, double x1, double y1) {
    double dx = x1 - x0, dy = y1 - y0, L = dx * dx + dy * dy, t = L > 1e-9 ? ((px - x0) * dx + (py - y0) * dy) / L : 0; if (t < 0) t = 0; if (t > 1) t = 1;
    double ex = x0 + t * dx - px, ey = y0 + t * dy - py; return sqrt(ex * ex + ey * ey);
}
static int gzHit(double px, double py) {
    if (!GZ.on) return -1; int best = -1; double bd = 9;
    for (int k = 0; k < 3; k++) {
        if (GZ.dim == 2 && (EMU_TOOL == 2 ? k != 2 : k == 2)) continue;
        if (EMU_TOOL == 2) { for (int i = 0; i < 32; i++) if (GZ.rok[k][i] && GZ.rok[k][i + 1]) { double d = gzSeg(px, py, GZ.ring[k][i][0], GZ.ring[k][i][1], GZ.ring[k][i + 1][0], GZ.ring[k][i + 1][1]); if (d < bd) { bd = d; best = k; } } }
        else { if (fabs(GZ.a[k][0] - GZ.o[0]) + fabs(GZ.a[k][1] - GZ.o[1]) < 4) continue; double d = gzSeg(px, py, GZ.o[0], GZ.o[1], GZ.a[k][0], GZ.a[k][1]); if (d < bd) { bd = d; best = k; } }
    }
    return best;
}
static void emuCamInit(void) {
    if (EMU_CAM_ON) return; EMU_CAM = CAM3;
    if (CAM3.zoom > 0 && CAM3.zoom != 1) for (int q = 0; q < 3; q++) EMU_CAM.eye[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;
    EMU_CAM.zoom = 1; EMU_CAM.roll = 0; EMU_CAM_ON = 1;
}
void rd_emu_gizmo(char *out, int cap) {   /* 손잡이 (창 픽셀): "ok\t가운데 x y\t축 끝 x y ×3\t축 길이" · 없으면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph); double kx = pw ? (double)w / pw : 1, ky = ph ? (double)h / ph : 1;
    if (!GZ.on) { snprintf(out, cap, "ok"); return; }
    int L = snprintf(out, cap, "ok\t%.0f %.0f", GZ.o[0] * kx, GZ.o[1] * ky);
    for (int k = 0; k < 3 && L < cap - 40; k++) { float x = GZ.a[k][0], y = GZ.a[k][1]; if (EMU_TOOL == 2) { x = GZ.ring[k][4][0]; y = GZ.ring[k][4][1]; } L += snprintf(out + L, cap - L, "\t%.0f %.0f", x * kx, y * ky); }
    snprintf(out + L, cap - L, "\t%g", GZ.L);   /* 축 길이 (세계 단위) */
}
static void emuOvlClose(void) {   /* 오버레이 닫기: 다중 선택 풀기 · 편집 모드는 플러그인 「편집」 그대로 · 오버레이가 멈췄으면 계속 */
    EMU_OVL = 0; EMU_NMSEL = 0; EMU_EDIT = EMU_EDITP; if (!EMU_EDITP) EMU_OUTLINE = NULL; EMU_SEQ++;
    if (OVLPAUSED) { OVLPAUSED = 0; emu_pause_set(0); }
}
static void emuClick(int middle, double x, double y) {   /* 게임 화면 우클릭 = 그 모델을 오버레이로 (또 누르면 안쪽 부분) · 가운데 클릭 = 다중 선택에 넣거나 뺌 */
    if (!emu_edit_ok() && !EMU_EDIT) return;
    char cmd[64], rep[1024]; snprintf(cmd, sizeof cmd, "pick %d %d", (int)x, (int)y); gfx_emu_cmd(cmd, rep, sizeof rep);
    char *ids[16]; int n = 0; for (char *q = strchr(rep, '\t'); q && n < 16; q = strchr(q, '\t')) { *q++ = 0; ids[n++] = q; }
    for (int i = 0; i < n; i++) { char *e = strchr(ids[i], '\t'); if (e) *e = 0; }
    if (!n) { if (!middle && EMU_OVL) emuOvlClose(); emu_dirty(); return; }   /* 빈 곳 우클릭 = 닫기 */
    if (middle && EMU_OVL && EMU_OUTLINE) {
        const char *top = ids[n - 1]; for (int i = 0; i < n; i++) if (!strcmp(ids[i], EMU_OUTLINE)) return;   /* 고른 것 (또는 그 안) 은 그대로 */
        snprintf(cmd, sizeof cmd, "msel+ %s", top); gfx_emu_cmd(cmd, rep, sizeof rep); emu_dirty(); return;
    }
    int cur = -1; for (int i = 0; i < n; i++) if (EMU_OUTLINE && !strcmp(ids[i], EMU_OUTLINE)) cur = i;
    const char *pick = cur > 0 ? ids[cur - 1] : cur == 0 ? ids[0] : ids[n - 1];   /* 처음 = 가장 바깥 묶음 · 또 누르면 안쪽 */
    for (int i = 0; i < EMU_NMSEL; i++) if (!strcmp(EMU_MSEL[i], pick)) { EMU_MSEL[i] = EMU_MSEL[--EMU_NMSEL]; break; }
    snprintf(cmd, sizeof cmd, "sel %s", pick); gfx_emu_cmd(cmd, rep, sizeof rep);
    if (!EMU_OVL) { EMU_OVL = 1; EMU_EDIT = 1; if (!RT_PAUSE) { OVLPAUSED = 1; emu_pause_set(1); } }
    EMU_SEQ++; emu_dirty();
}
void rd_emu_ovl(char *out, int cap) {   /* 오버레이 단추 가운데 (창 픽셀) 6 개 · 안 보이면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph); double kx = pw ? (double)w / pw : 1, ky = ph ? (double)h / ph : 1;
    int L = snprintf(out, cap, "ok"); if (!EMU_OVL || !OVBOK) return;
    for (int i = 0; i < OVN && L < cap - 30; i++) { float x, y, s; ovlRect(i, &x, &y, &s); L += snprintf(out + L, cap - L, "\t%.0f %.0f", (x + s / 2) * kx, (y + s / 2) * ky); }
}
/* Terra 붓 — Emulator 편집 칸의 「지형 붓」: 켜면 왼쪽 끌기가 고르기 · 손잡이 대신 지형을 고침 (실행 중에만 · 코드는 「저장」 이 그림 + 줄로)
 *   TBR_MODE 0 올리기 · 1 내리기 · 2 평평하게 (누른 곳 높이) · 3 부드럽게 · 4 칠하기 (겹 TBR_L · 0 부터) */
int TBR_ON, TBR_MODE, TBR_L; double TBR_R = 4, TBR_S = 0.5; static double TBR_Y; static Terra *TBR_T; static unsigned TBR_LAST;
static int terRay(double px, double py, Terra **out, double *hit) {   /* 창 그림 픽셀 → 지난 프레임 카메라의 광선 → 가장 가까운 지형 점 */
    if (!nTERS || C3f <= 0) return 0;
    double d[3]; for (int q = 0; q < 3; q++) d[q] = C3F[q] + C3R[q] * (px - C3W / 2) / C3f + C3U[q] * (C3H / 2 - py) / C3f; norm3(d);
    double best = 1e300; int got = 0;
    for (int k = 0; k < nTERS; k++) { Terra *T = TERS[k]; if (!T || !T->o || T->o->dead) continue;
        double lo[3] = {T->lo[0], T->lo[1] - 1e-6, T->lo[2]}, hi[3] = {T->lo[0] + T->ext[0], T->lo[1] + T->ext[1] + 1e-6, T->lo[2] + T->ext[2]}, t0 = 0, t1 = 1e300;
        for (int a = 0; a < 3; a++) { if (fabs(d[a]) < 1e-12) { if (C3E[a] < lo[a] || C3E[a] > hi[a]) { t0 = 1; t1 = 0; } continue; }
            double u = (lo[a] - C3E[a]) / d[a], v = (hi[a] - C3E[a]) / d[a]; if (u > v) { double x = u; u = v; v = x; } if (u > t0) t0 = u; if (v < t1) t1 = v; }
        if (t0 > t1 || t0 >= best) continue;
        double st = fmin(T->dx, T->dz) * 0.5, prev = t0; int n = (int)((t1 - t0) / st) + 2; if (n > 40000) { n = 40000; st = (t1 - t0) / (n - 2); }
        for (int i = 0; i <= n; i++) { double t = fmin(t0 + i * st, t1), y; double p[3] = {C3E[0] + d[0] * t, C3E[1] + d[1] * t, C3E[2] + d[2] * t};
            if (ter_at(T, p[0], p[2], &y, NULL) && p[1] <= y) {   /* 넘어감 → 반으로 나눠 좁힘 */
                double a = prev, b = t; for (int r = 0; r < 24; r++) { double m = (a + b) / 2, ym; double q[3] = {C3E[0] + d[0] * m, C3E[1] + d[1] * m, C3E[2] + d[2] * m}; if (ter_at(T, q[0], q[2], &ym, NULL) && q[1] <= ym) b = m; else a = m; }
                if (b < best) { best = b; *out = T; for (int q = 0; q < 3; q++) hit[q] = C3E[q] + d[q] * b; got = 1; } break; }
            prev = t; if (t >= t1) break; }
    }
    return got;
}
static int caveRayPx(double px, double py, double *hit, double *dir) {   /* 창 픽셀 → 동굴 (지형 포함) 바위 첫 점 */
    if (!nCAVES || C3f <= 0) return 0; double d[3]; for (int q = 0; q < 3; q++) d[q] = C3F[q] + C3R[q] * (px - C3W / 2) / C3f + C3U[q] * (C3H / 2 - py) / C3f; norm3(d);
    double best = 1e300, h[3]; int got = 0;
    for (int k = 0; k < nCAVES; k++) { Cave *C = CAVES[k]; if (C->solid ? 0 : !C->T || !C->T->o || C->T->o->dead) continue;
        if (cave_ray(C, C3E, d, 400, h)) { double e[3] = {h[0] - C3E[0], h[1] - C3E[1], h[2] - C3E[2]}, L = dot3(e, e); if (L < best) { best = L; memcpy(hit, h, sizeof h); got = 1; } } }
    if (dir) memcpy(dir, d, sizeof d); return got;
}
int rd_cave_hit(double x, double y, char *out, int cap) {   /* (시험) 창 픽셀 → "ok\tx y z" · 없으면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph); double p[3];
    if (!caveRayPx(x * (w ? (double)pw / w : 1), y * (h ? (double)ph / h : 1), p, NULL)) { snprintf(out, cap, "ok"); return 0; }
    snprintf(out, cap, "ok\t%.4g %.4g %.4g", p[0], p[1], p[2]); return 1;
}
static void terBrushAt(double px, double py, int first) {
    if (TBR_MODE >= 5) {   /* 동굴 파기 · 메우기 — 누른 바위 겉에 공 (메우기는 눈 쪽으로 반지름 절반 당김) · 0.06 초에 한 번 */
        static unsigned last; unsigned now = SDL_GetTicks(); if (!first && now - last < 60) return; last = now;
        double p[3], d[3]; if (!caveRayPx(px, py, p, d)) return; extern void gfx_cave_brush(const double *p, double r, int fill);
        double r = TBR_R * (0.4 + 0.6 * TBR_S); if (TBR_MODE == 6) for (int q = 0; q < 3; q++) p[q] -= d[q] * r * 0.5;
        gfx_cave_brush(p, r, TBR_MODE == 6); EMU_SEQ++; emu_dirty(); return;
    }
    Terra *T = NULL; double p[3]; if (!terRay(px, py, &T, p)) return;
    if (first) { TBR_T = T; TBR_Y = p[1]; TBR_LAST = 0; } else if (T != TBR_T) return;
    unsigned now = SDL_GetTicks(); double dt = TBR_LAST ? fmin(0.1, (now - TBR_LAST) / 1000.0) : 1 / 30.0; TBR_LAST = now;   /* 세기 = 1 초에 (끌 때 · 움직임마다) */
    double s = TBR_S * dt * 3;
    switch (TBR_MODE) {
    case 0: case 1: ter_raise(T, p[0], p[2], TBR_R, (TBR_MODE ? -1 : 1) * s * fmax(TBR_R * 0.25, T->ext[1] * 0.05)); break;
    case 2: ter_flatten(T, p[0], p[2], TBR_R, TBR_Y); break;
    case 3: ter_smooth(T, p[0], p[2], TBR_R, fmin(1, s * 2)); break;
    default: if (TBR_L >= 0 && TBR_L < 8 && T->L[TBR_L].img) ter_paint(T, TBR_L, p[0], p[2], TBR_R, fmin(1, s)); break;
    }
    EMU_SEQ++; emu_dirty();
}
int rd_ter_hit(double x, double y, char *out, int cap) {   /* (시험) 창 픽셀 → "ok\tid\tx y z" · 없으면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph);
    Terra *T = NULL; double p[3]; if (!terRay(x * (w ? (double)pw / w : 1), y * (h ? (double)ph / h : 1), &T, p)) { snprintf(out, cap, "ok"); return 0; }
    snprintf(out, cap, "ok\t%s\t%.4g %.4g %.4g", T->id, p[0], p[1], p[2]); return 1;
}
void rd_emu_mouse(int kind, double x, double y, int fromSdl) {
    (void)fromSdl;
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph);
    double px = x * (w ? (double)pw / w : 1), py = y * (h ? (double)ph / h : 1);
#ifdef JB_WASM
    int snap = 0;   /* 편집 모드는 Emulator (EXE 실행기) 만 */
#else
    int snap = (SDL_GetModState() & KMOD_CTRL) != 0;
#endif
    if (kind == 0) {
        { int t = ovlHit(px, py); if (t >= 0) { char rep[64];   /* 오버레이 단추 */
            if (t < 4) { static const char *TN[4] = {"tool move", "tool scale", "tool rot", "tool pivot"}; gfx_emu_cmd(TN[t], rep, sizeof rep); }
            else if (t == 4) { EMU_MLREQ++; EMU_SEQ++; }
            else emuOvlClose();
            emu_dirty(); return; } }
        { int t = gtmHit(px, py); if (t >= 0) { static const char *TN[4] = {"tool move", "tool scale", "tool rot", "tool pivot"}; char rep[64]; gfx_emu_cmd(TN[t], rep, sizeof rep); emu_dirty(); return; } }
        if (TBR_ON && nTERS && gfx_oje()) { GD.drag = 6; GD.moved = 0; terBrushAt(px, py, 1); return; }   /* 지형 붓 */
        int k = gzHit(px, py); double R[9]; int gd = 0;
        if (k >= 0 && gfx_emu_pivot(GD.p0, R, GD.s0, GD.r0, &gd)) { GD.drag = 1; GD.axis = k; GD.m0[0] = px; GD.m0[1] = py; GD.a0 = atan2(-(py - GZ.o[1]), px - GZ.o[0]); return; }
        if (EMU_FREE && gfx_oje() && GD.lpick != 2) { GD.drag = 3; GD.lpick = 1; GD.moved = 0; GD.c0[0] = GD.last[0] = px; GD.c0[1] = GD.last[1] = py; return; }   /* 카메라 벗어남: 왼쪽 끌기 = 돌리기 · 그냥 누르면 (편집 중) 고르기 */
        char cmd[64], rep[1024]; snprintf(cmd, sizeof cmd, "pick %d %d", (int)x, (int)y); gfx_emu_cmd(cmd, rep, sizeof rep);
        char *ids[16]; int n = 0; for (char *q = strchr(rep, '\t'); q && n < 16; q = strchr(q, '\t')) { *q++ = 0; ids[n++] = q; }
        for (int i = 0; i < n; i++) { char *e = strchr(ids[i], '\t'); if (e) *e = 0; }
        const char *pick = NULL;
        if (n) { int cur = -1; for (int i = 0; i < n; i++) if (EMU_OUTLINE && !strcmp(ids[i], EMU_OUTLINE)) cur = i; pick = cur > 0 ? ids[cur - 1] : cur == 0 ? ids[0] : ids[n - 1]; }   /* 처음 = 가장 바깥 묶음 · 또 누르면 안쪽 */
        snprintf(cmd, sizeof cmd, "sel %s", pick ? pick : ""); gfx_emu_cmd(cmd, rep, sizeof rep); emu_dirty(); return;
    }
    if (kind == 4 || kind == 6) { int click = GD.drag == kind - 1 && !GD.moved; GD.drag = 0; if (click) emuClick(kind == 6, x, y); return; }   /* 움직이지 않고 뗌 = 누름 (우클릭 · 가운데 클릭) */
    if (kind == 2) { int click = GD.lpick && GD.drag == 3 && !GD.moved; GD.drag = 0; GD.lpick = 0; if (click && EMU_EDIT) { GD.lpick = 2; rd_emu_mouse(0, x, y, 0); GD.drag = 0; GD.lpick = 0; } return; }
    if (kind == 3 || kind == 5) { GD.drag = kind; GD.moved = 0; GD.c0[0] = GD.last[0] = px; GD.last[1] = GD.c0[1] = py; return; }   /* 시점은 끌기 시작할 때 (누르기만 하면 그대로) */
    if (kind == 7) { if (!gfx_oje() || !(EMU_EDIT || RT_PAUSE || EMU_FREE)) return; if (!EMU_CAM_ON && !EMU_EDIT) EMU_CAMAUTO = 1; emuCamInit(); double f = pow(0.88, x); for (int q = 0; q < 3; q++) EMU_CAM.eye[q] = EMU_CAM.at[q] + (EMU_CAM.eye[q] - EMU_CAM.at[q]) * f; EMU_SEQ++; emu_dirty(); return; }
    if (kind != 1 || !GD.drag) return;
    if (GD.drag == 6) { terBrushAt(px, py, 0); return; }
    if (GD.drag == 3 || GD.drag == 5) {   /* 자유 시점 */
        if (!GD.moved) { if (fabs(px - GD.c0[0]) + fabs(py - GD.c0[1]) < 5) return; if (!gfx_oje() || !(EMU_EDIT || RT_PAUSE || EMU_FREE)) { GD.drag = 0; return; }   /* 실행 중 (편집 아님) 에는 게임 카메라 그대로 */
            GD.moved = 1; if (!EMU_CAM_ON && !EMU_EDIT) EMU_CAMAUTO = 1; emuCamInit(); }
        double dx = px - GD.last[0], dy = py - GD.last[1]; GD.last[0] = px; GD.last[1] = py;
        double v[3] = {EMU_CAM.eye[0] - EMU_CAM.at[0], EMU_CAM.eye[1] - EMU_CAM.at[1], EMU_CAM.eye[2] - EMU_CAM.at[2]}, r = sqrt(dot3(v, v)); if (r < 1e-9) r = 1e-9;
        if (GD.drag == 3) {
            double yaw = atan2(v[0], v[2]) - dx * 0.006, pit = asin(fmax(-1, fmin(1, v[1] / r))) + dy * 0.006; if (pit > 1.53) pit = 1.53; if (pit < -1.53) pit = -1.53;
            EMU_CAM.eye[0] = EMU_CAM.at[0] + r * cos(pit) * sin(yaw); EMU_CAM.eye[1] = EMU_CAM.at[1] + r * sin(pit); EMU_CAM.eye[2] = EMU_CAM.at[2] + r * cos(pit) * cos(yaw);
        } else {
            double f[3] = {-v[0] / r, -v[1] / r, -v[2] / r}, up[3] = {0, 1, 0}, rt[3], u[3]; cross3(f, up, rt); norm3(rt); cross3(rt, f, u);
            double k = r * 0.0016; for (int q = 0; q < 3; q++) { double m = (-dx * rt[q] + dy * u[q]) * k; EMU_CAM.eye[q] += m; EMU_CAM.at[q] += m; }
        }
        EMU_SEQ++; emu_dirty(); return;
    }
    /* 손잡이 끌기 — 시작 값에서 마우스가 축을 따라 간 만큼 */
    int k = GD.axis; char cmd[200], rep[256]; double v[3]; const char *what;
    const char *id = EMU_OUTLINE; if (!id) { GD.drag = 0; return; }
    if (EMU_TOOL == 2) {
        double a = atan2(-(py - GZ.o[1]), px - GZ.o[0]), d = (a - GD.a0) / D2R; while (d > 180) d -= 360; while (d < -180) d += 360;
        double toward = GZ.dim == 2 ? 1 : -dot3(GZ.ax[k], C3F) >= 0 ? 1 : -1; d *= toward;   /* 축이 이쪽을 보면 화면에서 시계 반대 = + */
        memcpy(v, GD.r0, sizeof v); v[k] += d; if (snap) v[k] = round(v[k] / 15) * 15; what = "rot";
    } else {
        double Ax = GZ.a[k][0] - GZ.o[0], Ay = GZ.a[k][1] - GZ.o[1], L2 = Ax * Ax + Ay * Ay; if (L2 < 1) return;
        double t = ((px - GD.m0[0]) * Ax + (py - GD.m0[1]) * Ay) / L2;   /* 축 길이 (화면) 의 몇 배 */
        if (EMU_TOOL == 0 || EMU_TOOL == 3) { memcpy(v, GD.p0, sizeof v); double dw = t * GZ.L; for (int q = 0; q < 3; q++) v[q] += GZ.ax[k][q] * dw; if (snap) v[k] = round(v[k] * (EMU_TOOL == 3 ? 10 : 2)) / (EMU_TOOL == 3 ? 10 : 2); what = EMU_TOOL == 3 ? "cm" : "pos"; }
        else { memcpy(v, GD.s0, sizeof v); double f = 1 + t; if (snap) f = round(f * 10) / 10; if (f < 0.02) f = 0.02; v[k] = GD.s0[k] * f; what = "scale"; }
    }
    snprintf(cmd, sizeof cmd, "set %s %s %.6g %.6g %.6g", id, what, v[0], v[1], v[2]); gfx_emu_cmd(cmd, rep, sizeof rep); EMU_SEQ++; emu_dirty();
}
static void plog(int id, char k, double x, double y) {
    if (nPtr == 256) { memmove(ptrLog, ptrLog + 1, sizeof(PtrEv) * 255); nPtr--; }
    PtrEv *e = &ptrLog[nPtr++]; e->s = ++pSeq; e->id = id; e->k = k; e->x = x; e->y = y; e->t = perf_now();
}
static void keyNames(SDL_Keysym ks, char out[4][24], int *n) {
    *n = 0; const char *nm = NULL; char b[32];
    SDL_Keycode k = ks.sym;
    if (k >= 'a' && k <= 'z') { b[0] = (char)k; b[1] = 0; nm = b; }
    else if (k >= '0' && k <= '9') { b[0] = (char)k; b[1] = 0; nm = b; }
    else switch (k) {
        case SDLK_SPACE: nm = "space"; break; case SDLK_RETURN: case SDLK_KP_ENTER: nm = "enter"; break; case SDLK_ESCAPE: nm = "esc"; break;
        case SDLK_UP: nm = "up"; break; case SDLK_DOWN: nm = "down"; break; case SDLK_LEFT: nm = "left"; break; case SDLK_RIGHT: nm = "right"; break;
        case SDLK_LSHIFT: case SDLK_RSHIFT: nm = "shift"; break; case SDLK_LCTRL: case SDLK_RCTRL: nm = "ctrl"; break;
        case SDLK_LALT: case SDLK_RALT: nm = "alt"; break; case SDLK_LGUI: case SDLK_RGUI: nm = "meta"; break;
        case SDLK_TAB: nm = "tab"; break; case SDLK_BACKSPACE: nm = "backspace"; break; case SDLK_DELETE: nm = "delete"; break;
        case SDLK_HOME: nm = "home"; break; case SDLK_END: nm = "end"; break; case SDLK_PAGEUP: nm = "pageup"; break; case SDLK_PAGEDOWN: nm = "pagedown"; break;
        case SDLK_INSERT: nm = "insert"; break; case SDLK_CAPSLOCK: nm = "capslock"; break;
        default:
            if (k >= SDLK_F1 && k <= SDLK_F12) { snprintf(b, sizeof b, "f%d", (int)(k - SDLK_F1 + 1)); nm = b; }
            else if (k > 32 && k < 127) { b[0] = (char)k; b[1] = 0; nm = b; }
    }
    if (nm) snprintf(out[(*n)++], 24, "%s", nm);
#ifdef __APPLE__
    if (k == SDLK_LGUI || k == SDLK_RGUI) { snprintf(out[(*n)++], 24, "ctrl"); snprintf(out[(*n)++], 24, "cmd"); }   /* 맥: Command 도 ctrl (Control 과 둘 다) */
#endif
    /* e.code 쪽 이름 (Comma → "comma" 등) */
    static const struct { SDL_Keycode k; const char *n; } CODE[] = {{',', "comma"},{'.', "period"},{'/', "slash"},{';', "semicolon"},{'\'', "quote"},{'[', "bracketleft"},{']', "bracketright"},{'\\', "backslash"},{'-', "minus"},{'=', "equal"},{'`', "backquote"},{0, NULL}};
    for (int i = 0; CODE[i].n; i++) if (CODE[i].k == k && *n < 4) snprintf(out[(*n)++], 24, "%s", CODE[i].n);
}
static int inbTypeKey(const char *k) {   /* 입력칸을 고른 동안 게임에 0 으로 보이는 키 (글자 · 지우기 · 화살표 · Enter · Tab · Esc) */
    if (!k[0] || !k[1] || ((unsigned char)k[0] >= 0x80)) return 1;
    static const char *const T[] = {"space","backspace","delete","enter","tab","escape","left","right","up","down","home","end","comma","period","slash","semicolon","quote","bracketleft","bracketright","backslash","minus","equal","backquote",NULL};
    for (int i = 0; T[i]; i++) if (!strcmp(T[i], k)) return 1;
    return 0;
}
int in_key(const char *canon) {
    if (!opened) return 0;
    if (gfx_inb_focus() && inbTypeKey(canon)) return 0;
    for (int i = 0; i < nHeld; i++) for (int q = 0; q < held[i].n; q++) if (!strcmp(held[i].names[q], canon)) return 1;
    for (int i = 0; i < nTaps; i++) if (!strcmp(taps[i].name, canon) && RT_FRAME <= taps[i].f + 1) return 1;
    return 0;
}
/* 장면 칸 (can.setPIPScene): 칸 장면의 명령 · 틱이 도는 동안 입력을 칸 안 좌표로 (칸 안에서 누른 것만 그 장면의 누름) */
static struct { int on; double u0, w0, h0, rx, ry, rw, rh, u1, w1, h1; } IMAP; static double pSX, pSY;
static void imPx(double x, double y, double *X, double *Y) { *X = x * IMAP.u0 + IMAP.w0 / 2; *Y = IMAP.h0 / 2 - y * IMAP.u0; }
static int imIn(double x, double y) { if (!IMAP.on) return 1; double X, Y; imPx(x, y, &X, &Y); return X >= IMAP.rx && X < IMAP.rx + IMAP.rw && Y >= IMAP.ry && Y < IMAP.ry + IMAP.rh; }
static void imU(double *x, double *y) { if (!IMAP.on) return; double X, Y; imPx(*x, *y, &X, &Y); X = (X - IMAP.rx) * IMAP.w1 / IMAP.rw; Y = (Y - IMAP.ry) * IMAP.h1 / IMAP.rh; *x = (X - IMAP.w1 / 2) / IMAP.u1; *y = (IMAP.h1 / 2 - Y) / IMAP.u1; }
void rd_pip_ctx(int on, const float *r, int w, int h) {   /* r = 칸의 화면 자리 (그리기 픽셀 x y w h) · w h = 칸 판 크기 */
    if (!on) { IMAP.on = 0; PIPV.on = 0; return; }
    int pw, ph; PIPV.on = 0; pixSize(&pw, &ph); IMAP.u0 = unitPx(); IMAP.w0 = pw; IMAP.h0 = ph;
    IMAP.rx = r[0]; IMAP.ry = r[1]; IMAP.rw = r[2] > 1 ? r[2] : 1; IMAP.rh = r[3] > 1 ? r[3] : 1;
    PIPV.on = 1; PIPV.w = w > 1 ? w : 1; PIPV.h = h > 1 ? h : 1; IMAP.u1 = unitPx(); IMAP.w1 = PIPV.w; IMAP.h1 = PIPV.h; IMAP.on = 1;
}
int in_clicked(void) { return opened && (pDown > 0 || RT_FRAME <= tapF + 1) && imIn(pSX, pSY) ? 1 : 0; }
int in_mouse_in(void) { return opened && mIn; }
void in_mouse(double *x, double *y) { *x = mx; *y = my; imU(x, y); }
int in_clicks(Click **out) {
    if (!IMAP.on) { *out = clickLog; return opened ? nClick : 0; }
    static Click M[64]; int n = 0; for (int i = 0; i < nClick && n < 64; i++) { if (!imIn(clickLog[i].dx, clickLog[i].dy)) continue; M[n] = clickLog[i]; imU(&M[n].dx, &M[n].dy); imU(&M[n].ux, &M[n].uy); n++; }
    *out = M; return opened ? n : 0;
}
int in_ptrlog(PtrEv **out) {
    if (!IMAP.on) { *out = ptrLog; return opened ? nPtr : 0; }
    static PtrEv M[256]; int n = nPtr < 256 ? nPtr : 256; for (int i = 0; i < n; i++) { M[i] = ptrLog[i]; imU(&M[i].x, &M[i].y); }
    *out = M; return opened ? n : 0;
}
int in_pointers(double (**xy)[3]) {
    if (!IMAP.on) { *xy = ptrs; return opened ? nPtrs : 0; }
    static double M[16][3]; for (int i = 0; i < nPtrs; i++) { M[i][0] = ptrs[i][0]; M[i][1] = ptrs[i][1]; M[i][2] = ptrs[i][2]; imU(&M[i][1], &M[i][2]); }
    *xy = M; return opened ? nPtrs : 0;
}
double in_wheel(void) { return wheelSum; }
/* can.lockMouse — 커서를 숨기고 창에 잡아 둠 (1인칭 시점) · 움직인 양은 can.MoveX · MoveY
 *   풀림: Esc · 다른 창으로 감 · 일시 정지 · Emulator 편집 → 화면을 누르면 다시 잡힘 (그 누름은 게임에 넘기지 않음) · 휴대폰은 마지막에 닿은 손가락이 움직인 양 */
static struct { int want, on, inj; volatile int req; double ax, ay, x, y; long f; int fid; double fx, fy; } LKM;
#ifdef JB_WASM
extern __attribute__((import_module("jbwg"), import_name("mouse_lock"))) void jbwg_mouse_lock(int on);
extern __attribute__((import_module("jbwg"), import_name("mouse_locked"))) int jbwg_mouse_locked(void);
static void lkmSet(int on) { jbwg_mouse_lock(on); }   /* 브라우저는 화면을 눌러야 잡히므로 jbw.mjs 가 다음 누름에 잡음 */
static int lkmOn(void) { return jbwg_mouse_locked(); }
#else
static void lkmSet(int on) {
    if (on == LKM.on) return;
    if (on) SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_MODE_WARP, emu_embedded() || getenv("JDH_MOUSEWARP") ? "1" : "0");   /* Emulator 탭에 끼운 창은 커서를 가운데로 되돌리는 방식 */
    if (SDL_SetRelativeMouseMode(on ? SDL_TRUE : SDL_FALSE) && on) return;
    LKM.on = on; LKM.ax = LKM.ay = 0;
    if (on) EMU(emu_key("look@0;0", 1));
}
static int lkmOn(void) { return LKM.on; }
#endif
int rd_locked(void) { return LKM.want && (lkmOn() || LKM.inj); }   /* inj = 매크로 · 다시 넣기가 움직인 것도 잡힌 것으로 침 */
void rd_lock_mouse(int on) { LKM.want = on; LKM.ax = LKM.ay = LKM.x = LKM.y = 0; LKM.f = -1; LKM.inj = 0;
#ifdef JB_WASM
    lkmSet(on);
#else
    LKM.req = 1;   /* 창을 가진 스레드 (rd_poll) 에서 */
#endif
    if (on) { mx = my = 0; } }
static void lkmMove(double dx, double dy) { LKM.ax += dx; LKM.ay += dy; }
double in_move(int k) {   /* 지난번에 읽은 프레임부터 움직인 양 (화면 단위 · 위 = +) — 같은 프레임 안에서는 몇 번 읽어도 같음 */
    if (LKM.f != RT_FRAME) { LKM.f = RT_FRAME; LKM.x = LKM.ax; LKM.y = LKM.ay; LKM.ax = LKM.ay = 0; }
    return k ? LKM.y : LKM.x;
}
#ifdef JB_WASM
__attribute__((export_name("jbw_ev_look"))) void jbw_ev_look(double dx, double dy) { double x0, y0, x1, y1; toUnits(0, 0, &x0, &y0); toUnits(1000, 1000, &x1, &y1); lkmMove(dx * (x1 - x0) / 1000, dy * (y1 - y0) / 1000); }
#endif
int in_touch(int i, double *x, double *y) {
    if (!opened) return 0;
    if (i < 0) return nFing;
    if (i >= nFing) return 0;
    *x = fing[i][1]; *y = fing[i][2]; imU(x, y); return 1;
}
static void fingSet(int id, double x, double y, int kind) {   /* kind 0 움직임 · 1 닿음 · 2 뗌 */
    int fi = -1; for (int i = 0; i < nFing; i++) if ((int)fing[i][0] == id) fi = i;
    if (kind == 2) { if (fi >= 0) { memmove(fing[fi], fing[fi + 1], sizeof fing[0] * (nFing - fi - 1)); nFing--; } return; }
    if (fi < 0) { if (kind == 0 || nFing >= 16) return; fi = nFing++; }
    fing[fi][0] = id; fing[fi][1] = x; fing[fi][2] = y;
}
void in_wheel_add(double d) { wheelSum += d; }
static void keyDown(SDL_Keysym ks, int repeat) {
    char nm[4][24]; int n; keyNames(ks, nm, &n);
    int hi = -1; for (int i = 0; i < nHeld; i++) if (held[i].sc == ks.scancode) hi = i;
    if (hi < 0 && nHeld < 64) hi = nHeld++;
    if (hi >= 0) { held[hi].sc = ks.scancode; held[hi].n = n; memcpy(held[hi].names, nm, sizeof nm); }
    if (!repeat) for (int q = 0; q < n; q++) {
        int ti = -1; for (int i = 0; i < nTaps; i++) if (!strcmp(taps[i].name, nm[q])) ti = i;
        if (ti < 0 && nTaps < 64) ti = nTaps++;
        if (ti >= 0) { snprintf(taps[ti].name, 24, "%s", nm[q]); taps[ti].f = RT_FRAME; }
    }
}
static void keyUp(SDL_Keysym ks) { for (int i = 0; i < nHeld; i++) if (held[i].sc == ks.scancode) { held[i] = held[--nHeld]; return; } }
static void ptrDown(int id, double x, double y) {
    gfx_sld_ptr(0, id, x, y);
    mIn = 1; mx = x; my = y; pDown++; tapF = RT_FRAME; pSX = x; pSY = y;
    if (nDown < 16) { downAt[nDown][0] = id; downAt[nDown][1] = x; downAt[nDown][2] = y; downAt[nDown][3] = (double)RT_FRAME; nDown++; }
    int pi = -1; for (int i = 0; i < nPtrs; i++) if ((int)ptrs[i][0] == id) pi = i;
    if (pi < 0 && nPtrs < 16) pi = nPtrs++;
    if (pi >= 0) { ptrs[pi][0] = id; ptrs[pi][1] = x; ptrs[pi][2] = y; }
    plog(id, 'd', x, y);
}
static void ptrMove(int id, double x, double y) {
    gfx_sld_ptr(1, id, x, y);
    for (int i = 0; i < nPtrs; i++) if ((int)ptrs[i][0] == id) { ptrs[i][1] = x; ptrs[i][2] = y; plog(id, 'm', x, y); }
}
static void ptrUp(int id, double x, double y) {
    gfx_sld_ptr(2, id, x, y);
    int had = 0; for (int i = 0; i < nPtrs; i++) if ((int)ptrs[i][0] == id) { had = 1; ptrs[i][0] = ptrs[nPtrs - 1][0]; ptrs[i][1] = ptrs[nPtrs - 1][1]; ptrs[i][2] = ptrs[nPtrs - 1][2]; nPtrs--; break; }
    if (had) plog(id, 'u', x, y);
    pDown = pDown > 0 ? pDown - 1 : 0;
    int di = -1; for (int i = 0; i < nDown; i++) if ((int)downAt[i][0] == id) di = i;
    if (di < 0) return;
    double dx = downAt[di][1], dy = downAt[di][2]; long df = (long)downAt[di][3];
    downAt[di][0] = downAt[nDown - 1][0]; downAt[di][1] = downAt[nDown - 1][1]; downAt[di][2] = downAt[nDown - 1][2]; downAt[di][3] = downAt[nDown - 1][3]; nDown--;
    mx = x; my = y;
    if (nClick == 32) { memmove(clickLog, clickLog + 1, sizeof(Click) * 31); nClick--; }
    Click *k = &clickLog[nClick++]; k->dx = dx; k->dy = dy; k->ux = x; k->uy = y; k->t = perf_now(); k->f = RT_FRAME; k->df = df;
}
/* 입력 하나를 넣음 (--keys · Emulator 의 재생 · 매크로) — key = 키 이름 · click@x;y · move@x;y · wheel@n · text@글자 · touch@ · tmove@ */
static const char *codeAlias(const char *k) {   /* 한 글자 키의 다른 이름 (keyNames 의 CODE 와 같음) */
    static const char *const A[][2] = {{",", "comma"},{".", "period"},{"/", "slash"},{";", "semicolon"},{"'", "quote"},{"[", "bracketleft"},{"]", "bracketright"},{"-", "minus"},{"=", "equal"},{NULL, NULL}};
    for (int i = 0; A[i][0]; i++) if (!strcmp(A[i][0], k)) return A[i][1];
    return NULL;
}
void rd_inject(const char *key, int down) {
    if ((key[0] == 'p' || key[0] == 'a') && pad_inject(key, down)) return;
    if (!strncmp(key, "move@", 5)) { double x = 0, y = 0; sscanf(key + 5, "%lf;%lf", &x, &y); mIn = 1; mx = x; my = y; ptrMove(1, x, y); return; }
    if (!strncmp(key, "text@", 5)) { if (down) { if (gfx_inb_focus()) gfx_inb_text(key + 5); else ti_append(key + 5); } return; }   /* text@글자 — jaw.textInput 의 시험 (입력기 대신) */
    if (!strcmp(key, "enter") && down) { if (gfx_inb_focus()) gfx_inb_key(INK_ENTER, 0, 0); else ti_enter(); }
    if (down && gfx_inb_focus()) { static const char *const KN[] = {"left","right","up","down","home","end","backspace","delete",NULL,"tab","escape"}; for (int i = 0; i < 11; i++) if (KN[i] && !strcmp(KN[i], key)) gfx_inb_key(i + 1, 0, 0); }
    if (!strncmp(key, "look@", 5)) { double x = 0, y = 0; if (down) { sscanf(key + 5, "%lf;%lf", &x, &y); lkmMove(x, y); LKM.inj = LKM.want; } return; }   /* look@x;y — 잡은 마우스가 움직인 양 */
    if (!strncmp(key, "wheel@", 6)) { if (down) wheelSum += atof(key + 6); return; }   /* wheel@칸 — can.Wheel 의 시험 */
    if (!strncmp(key, "touch@", 6) || !strncmp(key, "tmove@", 6)) {   /* touch@번호;x;y (:d 닿음 · :u 뗌) · tmove@번호;x;y — 손가락 시험 (화면 단위) */
        int fid = 0; double x = 0, y = 0; sscanf(key + 6, "%d;%lf;%lf", &fid, &x, &y); fid += 2;
        int kind = key[0] == 't' && key[1] == 'm' ? 0 : down ? 1 : 2;
        fingSet(fid, x, y, kind);
        if (kind == 1) ptrDown(fid, x, y); else if (kind == 0) { mx = x; my = y; ptrMove(fid, x, y); } else ptrUp(fid, x, y);
        return;
    }
    if (!strncmp(key, "click@", 6)) {   /* click@x;y (화면 단위) */
        double x = 0, y = 0; sscanf(key + 6, "%lf;%lf", &x, &y);
        if (down) { gfx_inb_ptr(0, x, y); ptrDown(1, x, y); }
        else { gfx_inb_ptr(2, x, y); ptrUp(1, x, y); int pw, ph; pixSize(&pw, &ph); double u = unitPx(); linkClick(x * u + pw / 2.0, ph / 2.0 - y * u); }   /* 링크 [[…]] 도 */
        return;
    }
    int hi = -1; for (int q = 0; q < nHeld; q++) if ((held[q].n && !strcmp(held[q].names[0], key))) hi = q;
    if (down) {
        if (!strncmp(key, "esc", 3)) LKM.inj = 0;
        if (hi < 0 && nHeld < 64) hi = nHeld++;
        if (hi >= 0) { held[hi].sc = 100000 + hi; held[hi].n = 1; snprintf(held[hi].names[0], 24, "%s", key); const char *al = codeAlias(key); if (al) { snprintf(held[hi].names[1], 24, "%s", al); held[hi].n = 2; } }
        int ti = -1; for (int q = 0; q < nTaps; q++) if (!strcmp(taps[q].name, key)) ti = q;
        if (ti < 0 && nTaps < 64) ti = nTaps++;
        if (ti >= 0) { snprintf(taps[ti].name, 24, "%s", key); taps[ti].f = RT_FRAME; }
    } else if (hi >= 0) held[hi] = held[--nHeld];

}
/* 테스트용: --keys "ms:키:d|u,…" (ms = 창이 열린 때부터) */
typedef struct { double t; char key[96]; int down; int done; } KS;
static KS *ks; static int nks, ksParsed;
static void keyScript(void) {
    if (!RT_OPT.keys) return;
    if (!ksParsed) {
        ksParsed = 1; char *s = jb_strdup(RT_OPT.keys), *save = NULL;
        for (char *tok = strtok_r(s, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
            ks = jb_realloc(ks, sizeof(KS) * (nks + 1)); KS *k = &ks[nks]; memset(k, 0, sizeof *k);
            char *a = strchr(tok, ':'); if (!a) continue; *a = 0; char *b = strchr(a + 1, ':'); if (!b) continue; *b = 0;
            k->t = atof(tok); snprintf(k->key, sizeof k->key, "%s", a + 1); k->down = b[1] != 'u'; nks++;
        }
    }
    static double t0; if (!t0) t0 = perf_now();   /* 시각은 창이 열린 뒤 첫 프레임부터 (CI 에서 창이 늦게 열려도 밀린 입력이 한꺼번에 일어나지 않게) */
    double now = perf_now() - t0;
    for (int i = 0; i < nks; i++) {
        if (ks[i].done || now < ks[i].t) continue; ks[i].done = 1;
        rd_inject(ks[i].key, ks[i].down);
    }
}
static int shotDone;
void rd_poll(void) {
    (void)fN;
    if (!opened) return;
    if (wantOpen) reallyOpen();
    keyScript();
    EMU(emu_poll());
#ifndef JB_WASM
    emu_capture_guard(win, GLON);
    if (LKM.on && (RT_PAUSE || EMU_EDIT)) lkmSet(0);
    if (LKM.req) { LKM.req = 0; if (!LKM.want || (win && (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) && !RT_PAUSE && !EMU_EDIT)) lkmSet(LKM.want); }
    if (EMU_CAMAUTO && !RT_PAUSE && !EMU_EDIT && !EMU_FREE) { EMU_CAMAUTO = 0; if (EMU_CAM_ON) { EMU_CAM_ON = 0; EMU_SEQ++; } }   /* 멈춘 동안 돌린 시점 → 계속하면 게임 카메라 */
#endif
    pad_begin();
    SDL_Event e; double hs = 0;   /* JDH_FRAMELOG: 입력 시간 나눔 — SDL 펌프 (창 메시지 · 드라이버) · 이벤트 하나 처리 최대 */
    while (1) {
        double t0 = FL_ON > 0 ? perf_now() : 0; if (hs > 0 && t0 - hs > RD_PIN[2]) RD_PIN[2] = t0 - hs;
        int got = SDL_PollEvent(&e);
        if (FL_ON > 0) { hs = perf_now(); RD_PIN[1] += hs - t0; }
        if (!got) break;
        if (FL_ON > 0) { RD_PIN[0]++; if (e.type == SDL_MOUSEMOTION) RD_PIN[3]++; }
#ifndef JB_WASM
        if (pad_event(&e, !emu_live_input() ? 2 : EMU_EDIT ? 1 : 0)) continue;
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_F11 && emu_embedded() && emu_active()) { if (!e.key.repeat) { void emu_full_req(void); emu_full_req(); } continue; }   /* Emulator 탭 안: F11 = 전체화면 (게임에는 안 넘김) */
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_r && (e.key.keysym.mod & KMOD_ALT) && emu_embedded()) { if (!e.key.repeat) { void emu_rec_req(void); emu_rec_req(); } continue; }   /* Alt+R = 매크로 녹화 시작 / 끝 (게임에는 안 넘김) */
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_SPACE && (e.key.keysym.mod & KMOD_ALT)) { if (!e.key.repeat) { void emu_toggle_pause(void); emu_toggle_pause(); } continue; }   /* Alt+Space = 일시 정지 (게임에는 안 넘김) */
        if (!emu_live_input() && (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP || e.type == SDL_TEXTINPUT || e.type == SDL_TEXTEDITING || e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP || e.type == SDL_MOUSEWHEEL || e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP)) continue;   /* 지점까지 재생하는 동안은 실제 입력을 받지 않음 */
        if (!EMU_EDIT && emu_active()) {   /* 우클릭 · 가운데 클릭 (게임은 왼쪽 단추만 씀) = 오버레이 · 멈춘 동안 끌기 = 시점 돌리기 · 휠 = 가까이 */
            int b = e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP ? e.button.button : 0;
            if (b == SDL_BUTTON_RIGHT || b == SDL_BUTTON_MIDDLE) { rd_emu_mouse((b == SDL_BUTTON_RIGHT ? 3 : 5) + (e.type == SDL_MOUSEBUTTONUP), e.button.x, e.button.y, 1); continue; }
            if (e.type == SDL_MOUSEMOTION && GD.drag) { rd_emu_mouse(1, e.motion.x, e.motion.y, 1); if (GD.moved) continue; }
            if (EMU_FREE && gfx_oje() && (b == SDL_BUTTON_LEFT || (e.type == SDL_MOUSEMOTION && GD.drag))) { rd_emu_mouse(b ? (e.type == SDL_MOUSEBUTTONUP ? 2 : 0) : 1, b ? e.button.x : e.motion.x, b ? e.button.y : e.motion.y, 1); continue; }   /* 카메라 벗어남: 왼쪽은 시점 (게임에 안 넘김) */
            if (e.type == SDL_MOUSEWHEEL && (RT_PAUSE || EMU_FREE) && gfx_oje()) { double d = e.wheel.preciseY; if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d; rd_emu_mouse(7, d, 0, 1); continue; }
        }
        if (EMU_EDIT) {   /* 편집 모드: 마우스 · 키는 게임에 넘기지 않음 (W 옮기기 · E 돌리기 · R 크기 · T 피벗 · Esc 고르기 풀기 · 오른쪽 위 단추 넷도 같음) */
            int wd = 0;
            if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) { int up = e.type == SDL_MOUSEBUTTONUP, b = e.button.button; rd_emu_mouse(b == SDL_BUTTON_RIGHT ? 3 + up : b == SDL_BUTTON_MIDDLE ? 5 + up : up ? 2 : 0, e.button.x, e.button.y, 1); wd = 1; }
            else if (e.type == SDL_MOUSEMOTION) { rd_emu_mouse(1, e.motion.x, e.motion.y, 1); wd = 1; }
            else if (e.type == SDL_MOUSEWHEEL) { double d = e.wheel.preciseY; if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d; rd_emu_mouse(7, d, 0, 1); wd = 1; }
            else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE && EMU_OVL) { emuOvlClose(); emu_dirty(); wd = 1; }   /* Esc = 오버레이 닫기 */
            else if (e.type == SDL_KEYDOWN) { SDL_Keycode k = e.key.keysym.sym; const char *t = k == SDLK_w ? "tool move" : k == SDLK_e ? "tool rot" : k == SDLK_r ? "tool scale" : k == SDLK_t ? "tool pivot" : k == SDLK_ESCAPE ? "sel" : NULL; if (t) { char rep[64]; gfx_emu_cmd(t, rep, sizeof rep); emu_dirty(); } wd = 1; }
            else if (e.type == SDL_KEYUP || e.type == SDL_TEXTINPUT || e.type == SDL_TEXTEDITING || e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP) wd = 1;
            if (wd) continue;
        }
        if ((e.type == SDL_KEYDOWN && !e.key.repeat) || e.type == SDL_KEYUP) { char nm[4][24]; int n; keyNames(e.key.keysym, nm, &n); if (n) emu_key(nm[0], e.type == SDL_KEYDOWN); }   /* Emulator 입력 기록 (JDH_RUN_REC) */
        if (e.type == SDL_TEXTINPUT && (ti_on() || gfx_inb_focus()) && !(SDL_GetModState() & KMOD_CTRL)) emu_text(e.text.text);
#endif
#ifndef JB_WASM
        if (pg_on() && ren && pageEvent(&e)) continue;   /* PageJaw: 스크롤 · 단추 · 링크 (게임 칸 밖) */
#endif
        switch (e.type) {
        case SDL_QUIT: { extern void comp_release_all(void); comp_release_all(); } fflush(stdout); au_stop_all(); _exit(0);
        case SDL_KEYDOWN: keyDown(e.key.keysym, e.key.repeat);
#ifndef JB_WASM
            if (LKM.on && e.key.keysym.sym == SDLK_ESCAPE) lkmSet(0);
#endif
#ifndef JB_WASM   /* wasm 은 jbw.mjs 의 글자 칸이 맡음 */
            if (gfx_inb_focus()) {   /* Canvas 입력칸 (g03c) */
                SDL_Keycode k = e.key.keysym.sym; int ctl = (e.key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) != 0, sh = (e.key.keysym.mod & KMOD_SHIFT) != 0;
                int ik = k == SDLK_LEFT ? INK_LEFT : k == SDLK_RIGHT ? INK_RIGHT : k == SDLK_UP ? INK_UP : k == SDLK_DOWN ? INK_DOWN : k == SDLK_HOME ? INK_HOME : k == SDLK_END ? INK_END
                    : k == SDLK_BACKSPACE ? INK_BS : k == SDLK_DELETE ? INK_DEL : (k == SDLK_RETURN || k == SDLK_KP_ENTER) ? INK_ENTER : k == SDLK_TAB ? INK_TAB : k == SDLK_ESCAPE ? INK_ESC
                    : ctl && k == SDLK_a ? INK_A : ctl && k == SDLK_c ? INK_C : ctl && k == SDLK_x ? INK_X : ctl && k == SDLK_v ? INK_V : 0;
                if (ik && !(ik == INK_ENTER && e.key.repeat)) gfx_inb_key(ik, ctl, sh);
            } else if (ti_on()) {   /* jaw.textInput — Backspace · Enter · Ctrl+V · Ctrl+C (textin.c) */
                SDL_Keycode k = e.key.keysym.sym; int ctl = (e.key.keysym.mod & KMOD_CTRL) != 0;
                if (k == SDLK_BACKSPACE) ti_backspace();
                else if ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && !e.key.repeat) ti_enter();
                else if (ctl && k == SDLK_v) { extern char *jb_clip_get(Env *env, Node *c, int *st); int st; char *t = jb_clip_get(NULL, NULL, &st); for (char *q = t; *q; q++) if (*q == '\n' || *q == '\r' || *q == '\t') *q = ' '; ti_append(t); free(t); }
                else if (ctl && k == SDLK_c) { extern int jb_clip_set(const char *s); char *t = ti_text(); jb_clip_set(t); free(t); }
            }
#endif
            break;
#ifndef JB_WASM
        case SDL_TEXTINPUT: if (SDL_GetModState() & KMOD_CTRL) break; if (gfx_inb_focus()) gfx_inb_text(e.text.text); else if (ti_on()) ti_append(e.text.text); break;
        case SDL_TEXTEDITING: if (gfx_inb_focus()) gfx_inb_comp(e.edit.text); else ti_compose(e.edit.text); break;
#endif
        case SDL_KEYUP: keyUp(e.key.keysym); break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_LEAVE) mIn = 0;
            else if (e.window.event == SDL_WINDOWEVENT_ENTER) mIn = 1;
            else if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) { nHeld = 0; nTaps = 0;
#ifndef JB_WASM
                if (LKM.on) lkmSet(0);
#endif
            }
            break;
        case SDL_MOUSEMOTION: { double x, y;
#ifndef JB_WASM
            if (LKM.on) { double x0, y0; toUnits(0, 0, &x0, &y0); toUnits(e.motion.xrel * 16, e.motion.yrel * 16, &x, &y); x = (x - x0) / 16; y = (y - y0) / 16; lkmMove(x, y); mIn = 1; char k[64]; snprintf(k, sizeof k, "look@%.2f;%.2f", x, y); EMU(emu_key(k, 1)); break; }
#endif
            toUnits(e.motion.x, e.motion.y, &x, &y); EMU(emu_ptr(0, x, y)); mIn = 1; mx = x; my = y; gfx_inb_ptr(1, x, y); ptrMove(1, x, y); break; }
        case SDL_MOUSEBUTTONDOWN: if (e.button.button == SDL_BUTTON_LEFT) { double x, y; toUnits(e.button.x, e.button.y, &x, &y);
#ifndef JB_WASM
            if (LKM.want && !LKM.on) { lkmSet(1); if (LKM.on) { mx = my = 0; break; } }   /* 풀린 뒤 화면을 누름 = 다시 잡음 */
#endif
            if (rd_locked()) x = y = 0;
            EMU(emu_ptr(1, x, y)); gfx_inb_ptr(0, x, y); ptrDown(1, x, y); lkDX = e.button.x; lkDY = e.button.y; } break;
        case SDL_MOUSEBUTTONUP: if (e.button.button == SDL_BUTTON_LEFT) { double x, y; toUnits(e.button.x, e.button.y, &x, &y); if (rd_locked()) x = y = 0; EMU(emu_ptr(2, x, y)); gfx_inb_ptr(2, x, y); ptrUp(1, x, y);
            if (nLH && abs(e.button.x - lkDX) + abs(e.button.y - lkDY) < 12) { int w = 1, h = 1, pw, ph; if (win) SDL_GetWindowSize(win, &w, &h); pixSize(&pw, &ph); linkClick(e.button.x * (double)pw / (w ? w : 1), e.button.y * (double)ph / (h ? h : 1)); } } break;
        case SDL_MOUSEWHEEL: {   /* 1 = 휠 한 칸 위 (터치패드는 소수 · 뒤집힌 설정이면 되돌림) */
#ifdef JB_WASM
            double d = e.wheel.preciseY;
#else
            double d = e.wheel.preciseY; if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d;
#endif
            EMU(emu_wheel(d)); wheelSum += d; break;
        }
        case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: {
            int pw, ph; pixSize(&pw, &ph); double u = unitPx(), fx = e.tfinger.x * pw, fy = e.tfinger.y * ph;
            if (PGV.w && ren && pg_on()) { int ow, oh; SDL_GetRendererOutputSize(ren, &ow, &oh); PGV.on = 1; pixSize(&pw, &ph); u = unitPx(); PGV.on = 0; fx = e.tfinger.x * ow - PGV.x; fy = e.tfinger.y * oh - PGV.y; }   /* PageJaw 게임 칸 */
            double x = (fx - pw / 2.0) / u, y = (ph / 2.0 - fy) / u; int id = 2 + (int)(e.tfinger.fingerId & 0xffff);
            fingSet(id, x, y, e.type == SDL_FINGERDOWN ? 1 : e.type == SDL_FINGERUP ? 2 : 0);
            if (LKM.want) { if (e.type == SDL_FINGERDOWN) LKM.fid = id; else if (id == LKM.fid) lkmMove(x - LKM.fx, y - LKM.fy); if (id == LKM.fid) { LKM.fx = x; LKM.fy = y; } }
            if (e.type == SDL_FINGERDOWN) { ptrDown(id, x, y); lkFX = e.tfinger.x; lkFY = e.tfinger.y; } else if (e.type == SDL_FINGERMOTION) { mx = x; my = y; ptrMove(id, x, y); }
            else { ptrUp(id, x, y); if (nLH && fabs(e.tfinger.x - lkFX) * pw + fabs(e.tfinger.y - lkFY) * ph < 12) linkClick(e.tfinger.x * pw, e.tfinger.y * ph); }
            break;
        }
        }
    }
#ifdef JB_WASM
    pad_end(0);
#else
    pad_end(!emu_live_input() ? 2 : EMU_EDIT ? 1 : 0);
#endif
    static double shotT0; if (RT_OPT.shot && !shotT0) shotT0 = rt_mono();
#ifndef JB_WASM
    extern volatile int RT_RUNACT;   /* run 이 모두 자거나 끝난 뒤 (시작 코드가 다 그린 화면) · 계속 도는 run 이 있으면 실제 3 초 뒤 */
    int shotReady = RT_OPT.shotAt > 50 || (__atomic_load_n(&RT_RUNACT, __ATOMIC_ACQUIRE) <= 0 && RT_FRAME >= 1) || rt_mono() - shotT0 > RT_OPT.shotAt + 3000;   /* 50 ms 이하 = 시작 화면 (Emulator 미리보기) 만 · 그 밖 (시험의 --shot-at 4000 등) 은 예전 그대로 */
#else
    int shotReady = 1;
#endif
#ifndef JB_WASM
    {   /* (개발용) JDH_SEQ=폴더:시작ms:장수 — 시작 시각부터 매 프레임 그 폴더에 f0000.png … (깜빡임 · 끊김 찾기) */
        static int sq = -1, sqN, sqI; static double sqT; static char sqD[512];
        if (sq < 0) { const char *e = getenv("JDH_SEQ"); sq = 0; if (e) { const char *c1 = strchr(e, ':'); if (c1 && (size_t)(c1 - e) < sizeof sqD) { memcpy(sqD, e, c1 - e); sqD[c1 - e] = 0; sqT = atof(c1 + 1); const char *c2 = strchr(c1 + 1, ':'); sqN = c2 ? atoi(c2 + 1) : 60; sq = 1; } } }
        if (sq && sqI < sqN && perf_now() >= sqT) { char fn[600]; snprintf(fn, sizeof fn, "%s/f%04d.png", sqD, sqI++); rd_shot(fn); if (sqI >= sqN) { fflush(stdout); _exit(0); } }
    }
#endif
    if (RT_OPT.shot && !shotDone && perf_now() >= RT_OPT.shotAt && shotReady) {
        shotDone = 1; rd_paint();
        if (!rd_shot(RT_OPT.shot)) fprintf(stderr, "화면을 저장하지 못했습니다\n");
        fflush(stdout); _exit(0);
    }
}
