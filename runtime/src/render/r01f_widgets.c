/* r01f_widgets.c — 입력칸 · 슬라이더 · 표 · 동영상
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

typedef struct {
    int s, e;
} InLn;

typedef struct {
    double sz, pad, L, R, T, B, lh, px, py;
} InGeo;

static void inbGeo(const Obj *o, const InBox *b, InGeo *g) {
    double sw = fabs(o->scale[0]), sh = fabs(o->scale[1]);
    g->px = o->pos[0];
    g->py = o->pos[1];
    g->sz = b->size > 0 ? b->size : b->mode == 3 ? fmin(sh * 0.5, 24) : sh * 0.5;
    g->pad = g->sz * 0.35;
    g->L = g->px - sw / 2 + g->pad;
    g->R = g->px + sw / 2 - g->pad;
    if (g->R < g->L) g->R = g->L;
    g->T = g->py + sh / 2 - g->pad * 0.5;
    g->B = g->py - sh / 2 + g->pad * 0.5;
    g->lh = g->sz * 1.2;
}

/* 보이는 글 — 비밀번호는 ● · 조합 중 글자는 커서 자리에 끼움 · 자리는 그 글의 바이트 */
static char *inbDisp(const InBox *b, int comp, int *cur, int *a0, int *a1, int *c0, int *c1) {
    const char *t = b->t;
    int L = (int)strlen(t), cu = b->cur, s0 = b->anc < b->cur ? b->anc : b->cur, s1 = b->anc < b->cur ? b->cur : b->anc;
    char *base;
    int bc, b0, b1;
    if (b->mode == 2) {
        int n = 0;
        for (int i = 0; i < L; i++)
            if (((unsigned char)t[i] & 0xC0) != 0x80) n++;
        base = jb_alloc((size_t)n * 3 + 1);
        for (int i = 0; i < n; i++) memcpy(base + i * 3, "\xE2\x97\x8F", 3);
        base[n * 3] = 0;
#define CN(x) \
    ({ \
        int k_ = 0; \
        for (int i_ = 0; i_ < (x); i_++) \
            if (((unsigned char)t[i_] & 0xC0) != 0x80) k_++; \
        k_ * 3; \
    })
        bc = CN(cu);
        b0 = CN(s0);
        b1 = CN(s1);
#undef CN
    } else {
        base = jb_strdup(t);
        bc = cu;
        b0 = s0;
        b1 = s1;
    }
    const char *cp = comp && b->comp ? b->comp : "";
    int cl = (int)strlen(cp);
    if (!cl) {
        *cur = bc;
        *a0 = b0;
        *a1 = b1;
        *c0 = *c1 = bc;
        return base;
    }
    int bl = (int)strlen(base);
    char *o = jb_alloc((size_t)bl + cl + 1);
    memcpy(o, base, bc);
    memcpy(o + bc, cp, cl);
    memcpy(o + bc + cl, base + bc, bl - bc + 1);
    free(base);
    *c0 = bc;
    *c1 = bc + cl;
    *cur = bc + cl;
    *a0 = *a1 = *cur;
    return o;
}

static int inbLines(const char *s, double wi, double sz, InLn **out) { /* multi: \n 과 칸 폭으로 나눈 줄 */
    int cap = 8, n = 0;
    InLn *v = jb_alloc(sizeof(InLn) * cap);
    int ls = 0, i = 0;
    for (;;) {
        if (!s[i] || s[i] == '\n') {
            if (n == cap) v = jb_realloc(v, sizeof(InLn) * (cap *= 2));
            v[n].s = ls;
            v[n].e = i;
            n++;
            if (!s[i]) break;
            i++;
            ls = i;
            continue;
        }
        int j = i + 1;
        while (s[j] && ((unsigned char)s[j] & 0xC0) == 0x80) j++;
        if (j - ls > 0 && i > ls && rd_text_w(s + ls, j - ls, sz) > wi) {
            if (n == cap) v = jb_realloc(v, sizeof(InLn) * (cap *= 2));
            v[n].s = ls;
            v[n].e = i;
            n++;
            ls = i;
        }
        i = j;
    }
    *out = v;
    return n;
}

static int inbLineOf(const InLn *v, int n, int p) {
    int k = 0;
    for (int i = 0; i < n; i++)
        if (v[i].s <= p) k = i;
    return k;
}

static int inbNear(const char *s, int a, int e, double x, double sz) { /* 줄 [a, e) 에서 x 에 가장 가까운 글자 경계 */
    int best = a;
    double bd = fabs(x);
    for (int i = a; i < e;) {
        int j = i + 1;
        while (j < e && ((unsigned char)s[j] & 0xC0) == 0x80) j++;
        double w = rd_text_w(s + a, j - a, sz);
        if (fabs(w - x) < bd) {
            bd = fabs(w - x);
            best = j;
        }
        i = j;
    }
    return best;
}

static int inbToT(const InBox *b, int d) { /* 보이는 글 자리 → 실제 글 바이트 (비밀번호만 다름) */
    if (b->mode != 2) return d;
    int k = d / 3, i = 0;
    const char *t = b->t;
    while (t[i] && k > 0) {
        i++;
        while (t[i] && ((unsigned char)t[i] & 0xC0) == 0x80) i++;
        k--;
    }
    return i;
}

int rd_inb_hit(InBox *b, double ux, double uy) {
    InGeo g;
    inbGeo(b->o, b, &g);
    int cu, a0, a1, c0, c1;
    char *s = inbDisp(b, 0, &cu, &a0, &a1, &c0, &c1);
    int r;
    if (b->mode == 3) {
        InLn *v;
        int n = inbLines(s, g.R - g.L, g.sz, &v);
        int k = (int)floor((g.T - uy + b->sy) / g.lh);
        if (k < 0) k = 0;
        if (k >= n) k = n - 1;
        r = inbNear(s, v[k].s, v[k].e, ux - g.L, g.sz);
        free(v);
    } else r = inbNear(s, 0, (int)strlen(s), ux - g.L + b->sx, g.sz);
    free(s);
    return inbToT(b, r);
}

int rd_inb_vmove(InBox *b, int dir) {
    InGeo g;
    inbGeo(b->o, b, &g);
    InLn *v;
    int n = inbLines(b->t, g.R - g.L, g.sz, &v);
    int k = inbLineOf(v, n, b->cur), r;
    if (k + dir < 0) r = 0;
    else if (k + dir >= n) r = (int)strlen(b->t);
    else {
        double x = rd_text_w(b->t + v[k].s, b->cur - v[k].s, g.sz);
        r = inbNear(b->t, v[k + dir].s, v[k + dir].e, x, g.sz);
    }
    free(v);
    return r;
}

/* 글자 그림을 칸 [x0, x1] × [y0, y1] 안만 (돌리지 않은 칸) */
static void drawTexCrop(SDL_Texture *t, double cx, double cy, double w, double h, double x0, double y0, double x1,
                        double y1, Uint8 a) {
    double qx0 = cx - w / 2, qx1 = cx + w / 2, qy0 = cy - h / 2, qy1 = cy + h / 2;
    double X0 = fmax(qx0, x0), X1 = fmin(qx1, x1), Y0 = fmax(qy0, y0), Y1 = fmin(qy1, y1);
    if (X1 <= X0 || Y1 <= Y0 || w <= 0 || h <= 0) return;
    double u0 = (X0 - qx0) / w, u1 = (X1 - qx0) / w, v0 = (qy1 - Y1) / h, v1 = (qy1 - Y0) / h;
    SDL_Vertex v[4];
    int idx[6] = {0, 1, 2, 0, 2, 3};
    double P[4][4] = {{X0, Y1, u0, v0}, {X1, Y1, u1, v0}, {X1, Y0, u1, v1}, {X0, Y0, u0, v1}};
    for (int i = 0; i < 4; i++) {
        w2s(P[i][0], P[i][1], &v[i].position.x, &v[i].position.y);
        v[i].tex_coord.x = (float)P[i][2];
        v[i].tex_coord.y = (float)P[i][3];
    }
    SDL_Color m = {255, 255, 255, a};
    geomTex(t, v, 4, idx, 6, m);
}

/* 슬라이더: 둥근 막대 (옅게) · 채워진 몫 · 둥근 손잡이 */
/* 막대 방향의 a ~ b · 반지름 r · 양 끝이 둥긂 — 한 번에 그려 겹친 곳이 진해지지 않음 */
static void sldBar(double px, double py, double a, double b, double r, int hz, double rot, SDL_Color c) {
    double p[34][2];
    for (int i = 0; i < 34; i++) {
        double t = i < 17 ? M_PI / 2 + M_PI * i / 16 : -M_PI / 2 + M_PI * (i - 17) / 16,
               u = (i < 17 ? a : b) + r * cos(t), v = r * sin(t), x = px + (hz ? u : -v), y = py + (hz ? v : u);
        if (rot) rotPt(px, py, rot, x, y, &x, &y);
        p[i][0] = x;
        p[i][1] = y;
    }
    fillPoly((const double(*)[2])p, 34, c);
}

static void sldDraw(Obj *o, double px, double py, double sw, double sh, double rot, SDL_Color c) {
    const Sld *s = o->sld;
    int hz = sw >= sh;
    double R = (hz ? sh : sw) / 2, L = (hz ? sw : sh) / 2 - R, t = (s->v - s->lo) / (s->hi - s->lo), k = -L + 2 * L * t,
           r = R * 0.36, x = px + (hz ? k : 0), y = py + (hz ? 0 : k);
    if (rot) rotPt(px, py, rot, x, y, &x, &y);
    SDL_Color b = c, e = c;
    b.a = (Uint8)(c.a * 0.28);
    sldBar(px, py, -L, L, r, hz, rot, b);
    if (t > 0) sldBar(px, py, -L, k, r, hz, rot, c);
    fillEllipse(x, y, R * 2, R * 2, 0, c);
    e.r = (Uint8)(c.r + (255 - c.r) * 0.75);
    e.g = (Uint8)(c.g + (255 - c.g) * 0.75);
    e.b = (Uint8)(c.b + (255 - c.b) * 0.75);
    double q = s->ptr ? 1.1 : 1.45;
    fillEllipse(x, y, R * q, R * q, 0, e);
}

static void inbDraw(Obj *o, double al, double sc) {
    InBox *b = o->inb;
    InGeo g;
    inbGeo(o, b, &g);
    RC *rc = rcOf(o);
    InBox *F = gfx_inb_focus();
    int foc = F == b;
    const char *tc = b->hasCol ? b->tcol : NULL;
    char ac[8];
    if (!tc) {
        int r, gg, bb;
        hexRGB(ocol(o), &r, &gg, &bb);
        double lum = (0.299 * r + 0.587 * gg + 0.114 * bb) / 255;
        strcpy(ac, lum > 0.55 ? "#1b1b1b" : "#ffffff");
        tc = ac;
    }
    double cx0 = g.px - fabs(o->scale[0]) / 2 + g.pad * 0.25, cx1 = g.px + fabs(o->scale[0]) / 2 - g.pad * 0.25,
           cy0 = g.py - fabs(o->scale[1]) / 2, cy1 = g.py + fabs(o->scale[1]) / 2;
    double inset = (b->outline ? fmax(2, g.sz / 8) : 0) + 2 / sc; /* 글자 그림 왼쪽 여백 (textMask 의 ol + 2 px) */
    int cu, a0, a1, c0, c1;
    char *s = inbDisp(b, 1, &cu, &a0, &a1, &c0, &c1);
    int len = (int)strlen(s);
    SDL_Color selC = {58, 123, 213, (Uint8)(al * 110)}, txC = col(tc, al);
    double caretX = 0, caretY = g.py;
    double wi = g.R - g.L;
    if (!len && !foc && b->ph && *b->ph) { /* 안내 글 (비었고 고르지 않았을 때) */
        TM_AL = "l";
        textImgMake(&rc->ti, b->ph, g.sz, tc, 0, sc, 1);
        if (rc->ti.tex) {
            double ty = b->mode == 3 ? g.T - g.lh / 2 : g.py;
            drawTexCrop(rc->ti.tex, g.L - inset + rc->ti.w / 2, ty, rc->ti.w, rc->ti.h, cx0, cy0, cx1, cy1,
                        (Uint8)(al * 255 * 0.45));
        }
        free(s);
        return;
    }
    if (b->mode != 3) {
        double cw = rd_text_w(s, cu, g.sz), tw = rd_text_w(s, len, g.sz);
        if (cw - b->sx > wi) b->sx = cw - wi;
        if (cw - b->sx < 0) b->sx = cw;
        if (tw <= wi) b->sx = 0;
        else if (tw - b->sx < wi) b->sx = tw - wi;
        if (b->sx < 0) b->sx = 0;
        if (foc && a1 > a0) {
            double x0 = g.L + rd_text_w(s, a0, g.sz) - b->sx, x1 = g.L + rd_text_w(s, a1, g.sz) - b->sx;
            x0 = fmax(x0, cx0);
            x1 = fmin(x1, cx1);
            if (x1 > x0) fillRectW((x0 + x1) / 2, g.py, x1 - x0, g.sz * 1.2, 0, selC);
        }
        if (len) {
            TM_AL = "l";
            textImgMake(&rc->ti, s, g.sz, tc, b->outline, sc, 0);
            if (rc->ti.tex)
                drawTexCrop(rc->ti.tex, g.L - b->sx - inset + rc->ti.w / 2, g.py, rc->ti.w, rc->ti.h, cx0, cy0, cx1,
                            cy1, (Uint8)(al * 255 + 0.5));
        }
        if (c1 > c0) {
            double x0 = fmax(cx0, g.L + rd_text_w(s, c0, g.sz) - b->sx),
                   x1 = fmin(cx1, g.L + rd_text_w(s, c1, g.sz) - b->sx);
            if (x1 > x0) fillRectW((x0 + x1) / 2, g.py - g.sz * 0.58, x1 - x0, fmax(1.5 / sc, g.sz * 0.05), 0, txC);
        }
        caretX = g.L + cw - b->sx;
    } else {
        InLn *v;
        int n = inbLines(s, wi, g.sz, &v);
        int ck = inbLineOf(v, n, cu);
        double H = g.T - g.B;
        if (ck * g.lh - b->sy < 0) b->sy = ck * g.lh;
        if ((ck + 1) * g.lh - b->sy > H) b->sy = (ck + 1) * g.lh - H;
        if (n * g.lh <= H) b->sy = 0;
        else if (b->sy > n * g.lh - H) b->sy = n * g.lh - H;
        if (b->sy < 0) b->sy = 0;
        int k0 = (int)floor(b->sy / g.lh), k1 = (int)ceil((b->sy + H) / g.lh);
        if (k0 < 0) k0 = 0;
        if (k1 > n) k1 = n;
        if (k1 - k0 > 32) k1 = k0 + 32;
#define LY(k) (g.T - g.lh / 2 - ((k) * g.lh - b->sy))
        if (foc && a1 > a0)
            for (int k = k0; k < k1; k++) {
                int p0 = a0 > v[k].s ? a0 : v[k].s, p1 = a1 < v[k].e ? a1 : v[k].e;
                int nl = a1 > v[k].e && k + 1 < n;
                if (p1 < p0 || (p1 == p0 && !nl)) continue;
                double x0 = g.L + rd_text_w(s + v[k].s, p0 - v[k].s, g.sz),
                       x1 = g.L + rd_text_w(s + v[k].s, p1 - v[k].s, g.sz) + (nl ? g.sz * 0.3 : 0);
                x1 = fmin(x1, cx1);
                if (x1 > x0) {
                    double y = LY(k), ya = fmax(y - g.lh / 2, cy0), yb = fmin(y + g.lh / 2, cy1);
                    if (yb > ya) fillRectW((x0 + x1) / 2, (ya + yb) / 2, x1 - x0, yb - ya, 0, selC);
                }
            }
        if (k1 > k0) {
            size_t tot = 0;
            for (int k = k0; k < k1; k++) tot += (size_t)(v[k].e - v[k].s) + 1;
            char *blk = jb_alloc(tot + 1), al_[34];
            size_t q = 0;
            int nn = k1 - k0;
            for (int k = k0; k < k1; k++) {
                memcpy(blk + q, s + v[k].s, v[k].e - v[k].s);
                q += v[k].e - v[k].s;
                if (k + 1 < k1) blk[q++] = '\n';
            }
            blk[q] = 0;
            memset(al_, 'l', 32);
            al_[32] = 0;
            int any = 0;
            for (size_t i = 0; i < q; i++)
                if (blk[i] != '\n') any = 1;
            if (any) {
                TM_AL = al_;
                textImgMake(&rc->ti, blk, g.sz, tc, b->outline, sc, 0);
                if (rc->ti.tex) {
                    double ty = LY(k0) - (nn - 1) * g.lh / 2;
                    drawTexCrop(rc->ti.tex, g.L - inset + rc->ti.w / 2, ty, rc->ti.w, rc->ti.h, cx0, cy0, cx1, cy1,
                                (Uint8)(al * 255 + 0.5));
                }
            }
            free(blk);
        }
        if (c1 > c0) {
            int k = inbLineOf(v, n, c0);
            double x0 = g.L + rd_text_w(s + v[k].s, c0 - v[k].s, g.sz),
                   x1 = g.L + rd_text_w(s + v[k].s, (c1 < v[k].e ? c1 : v[k].e) - v[k].s, g.sz),
                   y = LY(k) - g.sz * 0.58;
            if (x1 > x0 && y > cy0 && y < cy1)
                fillRectW((x0 + x1) / 2, y, x1 - x0, fmax(1.5 / sc, g.sz * 0.05), 0, txC);
        }
        caretX = g.L + rd_text_w(s + v[ck].s, cu - v[ck].s, g.sz);
        caretY = LY(ck);
#undef LY
        free(v);
    }
    if (foc) {
        if (fmod(perf_now() - b->blink, 1000) < 500 && caretY > cy0 && caretY < cy1 && caretX >= cx0 - 1 &&
            caretX <= cx1 + 1)
            fillRectW(caretX, caretY, fmax(1.5 / sc, g.sz * 0.06), g.sz * 1.15, 0, txC);
#ifndef JB_WASM
        { /* 입력기 조합 창을 커서 밑에 */
            static int lx = -1, ly = -1;
            float sx, sy;
            w2s(caretX, caretY - g.sz * 0.6, &sx, &sy);
            int pw, ph, ww = 1, wh = 1;
            pixSize(&pw, &ph);
            if (win) SDL_GetWindowSize(win, &ww, &wh);
            int X = (int)(sx * ww / (pw ? pw : 1)), Y = (int)(sy * wh / (ph ? ph : 1));
            if (X != lx || Y != ly) {
                SDL_Rect r = {X, Y, 1, (int)(g.sz * sc * wh / (ph ? ph : 1))};
                SDL_SetTextInputRect(&r);
                lx = X;
                ly = Y;
            }
        }
#endif
    }
    free(s);
}

/* 표 (dis.setGraph): 칸 바탕은 사각형 그대로 · 강조 칸 → 선 → 칸 글 */
void rd_tbl_free(Tbl *t) {
    if (!t || !t->tic) return;
    TextImg *T = t->tic;
    for (int i = 0; i < t->ntic; i++) tiFree(&T[i]);
    free(T);
    t->tic = NULL;
    t->ntic = 0;
}

static void tblDraw(Obj *o, double px, double py, double sw, double sh, double rot, double al, double sc) {
    Tbl *t = o->tbl;
    int gx = t->gx, gy = t->gy;
    if (gx < 1 || gy < 1) return;
    double cx[TBL_MAXR + 1], sum = 0;
    for (int i = 0; i < gx; i++) sum += (t->rx && t->nrx == gx) ? t->rx[i] : 1;
    cx[0] = -sw / 2;
    for (int i = 0; i < gx; i++) cx[i + 1] = cx[i] + sw * ((t->rx && t->nrx == gx) ? t->rx[i] : 1) / sum;
    double ch = sh / gy, top = sh / 2;
#define TBP(lx, ly, ox, oy) \
    do { \
        double X_ = px + (lx), Y_ = py + (ly); \
        if (rot) rotPt(px, py, rot, X_, Y_, &X_, &Y_); \
        *(ox) = X_; \
        *(oy) = Y_; \
    } while (0)
    SDL_Color hc = col(t->hcol, al);
    for (int j = 0; j < gy; j++)
        for (int i = 0; i < gx; i++) { /* 강조: [x, y] 한 칸 · [x, 0] 열 · [0, y] 행 */
            int hl = (t->hx || t->hy) && (!t->hx || t->hx == i + 1) && (!t->hy || t->hy == j + 1);
            if (!hl) continue;
            double X, Y;
            TBP((cx[i] + cx[i + 1]) / 2, top - ch * (j + 0.5), &X, &Y);
            fillRectW(X, Y, cx[i + 1] - cx[i] + 0.5 / sc, ch + 0.5 / sc, rot, hc);
        }
    if (t->line > 0) {
        SDL_Color gc = col(t->gcol, al);
        double lw = t->line;
        for (int i = 0; i <= gx; i++) {
            double X, Y;
            TBP(cx[i], 0, &X, &Y);
            fillRectW(X, Y, lw, sh + lw, rot, gc);
        }
        for (int j = 0; j <= gy; j++) {
            double X, Y;
            TBP(0, top - ch * j, &X, &Y);
            fillRectW(X, Y, sw + lw, lw, rot, gc);
        }
    }
    if (!t->txt) return;
    if (t->ntic != gx * gy) {
        rd_tbl_free(t);
        t->tic = jb_alloc(sizeof(TextImg) * gx * gy);
        memset(t->tic, 0, sizeof(TextImg) * gx * gy);
        t->ntic = gx * gy;
    }
    TextImg *T = t->tic;
    for (int j = 0; j < gy; j++)
        for (int i = 0; i < gx; i++) {
            const char *s = t->txt[j * gx + i];
            if (!s || !*s) continue;
            int hl = (t->hx || t->hy) && (!t->hx || t->hx == i + 1) && (!t->hy || t->hy == j + 1);
            int r, g, b;
            hexRGB(hl ? t->hcol : ocol(o), &r, &g, &b);
            const char *tc = (0.299 * r + 0.587 * g + 0.114 * b) / 255 > 0.55 ? "#1b1b1b" : "#ffffff";
            double w = cx[i + 1] - cx[i], sz = fmin(ch * 0.5, w * 0.8);
            if (sz <= 0) continue;
            TextImg *ti = &T[j * gx + i];
            TM_AL = NULL;
            textImgMake(ti, s, sz, tc, 0, sc, 1);
            if (!ti->tex) continue;
            /* 긴 글은 칸 너비에 맞춰 줄임 */
            {
                double room = (w - t->line) * 0.92;
                if (ti->w > room && room > 0) {
                    TM_AL = NULL;
                    textImgMake(ti, s, sz * room / ti->w, tc, 0, sc, 1);
                    if (!ti->tex) continue;
                }
            }
            double X, Y;
            TBP((cx[i] + cx[i + 1]) / 2, top - ch * (j + 0.5), &X, &Y);
            if (!rot)
                drawTexCrop(ti->tex, X, Y, ti->w, ti->h, X - w / 2 + t->line / 2, Y - ch / 2, X + w / 2 - t->line / 2,
                            Y + ch / 2, (Uint8)(al * 255 + 0.5));
            else drawTexQuad(ti->tex, X, Y, ti->w, ti->h, rot, (Uint8)(al * 255 + 0.5));
        }
#undef TBP
}

/* 동영상 (can.setVideoPlayer): 지금 장면을 텍스쳐로 — 새 장면이 있을 때만 올림 */
#ifdef JB_WASM
int jbws_vid_adj(SDL_Texture *d, SDL_Texture *s, float h, float sa, float v, int cam); /* 셰이더로 바꾼 사본 */
int jbws_vid_tex(SDL_Texture *t, int vid); /* wasm_sdl.c — <video> 의 장면을 바로 */
#endif
static SDL_Texture *vidTex(VidO *V) { /* 지금 장면의 텍스쳐 · NULL = 아직 첫 장면 전 */
    int w = 0, h = 0;
    vid_info(V->v, NULL, NULL, NULL, &w, &h);
    if (w < 1 || h < 1) return NULL;
    SDL_Texture *t = V->tex;
    int fresh = 0;
    if (!t) {
        t = V->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!t) return NULL;
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
        fresh = 1;
    }
#ifdef JB_WASM
    if (vid_web(V->v)) {
        if (jbws_vid_tex(t, vid_web(V->v))) V->isNew = 2;
        return V->isNew == 2 ? t : NULL;
    }
#endif
    if (V->isNew == 1 || (fresh && V->isNew)) {
        SDL_UpdateTexture(t, NULL, vid_px(V->v), w * 4);
        MIP_DIRTY(t);
        V->isNew = 2;
        V->ver++;
    }
    return V->isNew ? t : NULL;
}

static SDL_Texture *vidTexO(VidO *V, Obj *o) { /* 그 오브젝트의 색조 · 채도 · 명도로 바꾼 장면 */
    SDL_Texture *t = vidTex(V);
    if (!t || !o->caOn) return t;
    int w = 0, h = 0, fresh;
    vid_info(V->v, NULL, NULL, NULL, &w, &h);
    if (w < 1 || h < 1) return t;
    AdjE *E = adjFind(o, V, NULL, "#ffffff", w, h, &fresh);
    Img *R = &E->im;
    if (!R->tex) {
        R->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!R->tex) return t;
        SDL_SetTextureBlendMode(R->tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(R->tex, SDL_ScaleModeLinear);
    }
#ifdef JB_WASM
    if (vid_web(V->v)) return jbws_vid_adj(R->tex, t, o->ca[0], o->ca[1], o->ca[2], o->caM) ? R->tex : t;
#endif
    if (fresh || E->ver != V->ver) {
        if (!R->px) R->px = jb_alloc((size_t)w * h * 4);
        adjPix(o, vid_px(V->v), R->px, w, h);
        SDL_UpdateTexture(R->tex, NULL, R->px, w * 4);
        MIP_DIRTY(R->tex);
        E->ver = V->ver;
    }
    return R->tex;
}

static SDL_Texture *vidBlack(void) { /* 3D 판의 첫 장면 전 */
    static SDL_Texture *t;
    static const uint32_t k[4] = {0xff000000u, 0xff000000u, 0xff000000u, 0xff000000u};
    if (!t && (t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, 2, 2)))
        SDL_UpdateTexture(t, NULL, k, 8);
    return t;
}

static void vidDraw(Obj *o, double px, double py, double sw, double sh, double rot, double al, int ov, double oa) {
    SDL_Texture *t = vidTexO(o->vid, o);
    if (!t) return;
    drawTexQuad(t, px, py, sw, sh, rot, (Uint8)(al * 255 + 0.5));
    if (ov) fillRectW(px, py, sw, sh, rot, col(o->ovColor, oa));
}

void rd_vid_gone(VidO *V) {
    for (int i = 0; i < nAJ; i++)
        if (AJ[i]->src == V) adjFree(i--);
    if (V->tex) {
        SDL_DestroyTexture(V->tex);
        V->tex = NULL;
    }
}

static void drawO(Obj *o, double vx, double vy, double vw, double vh, int ui) {
    if (o->gas && o->gas->dim == 2 && o->kind == OK_NONE) {
        if (o->alpha != 0 && !o->off) gasDraw2(o, o->alpha < 0 ? 1 : o->alpha / 255.0);
        return;
    }
    if (o->kind == OK_NONE || o->kind == OK_M3D || o->kind == OK_F3D || o->alpha == 0) return;
    double px = o->pos[0], py = o->pos[1], sw = fabs(o->scale[0]), sh = fabs(o->scale[1]);
    int lines = 1;
    if (o->kind == OK_TEXT)
        for (const char *p = o->text; *p; p++)
            if (*p == '\n') lines++;
    if (o->hasNud) {
        px += o->nud[0] * sw / 2;
        py += o->nud[1] * (o->kind == OK_TEXT ? sh * (1 + 1.2 * (lines - 1)) : sh) / 2;
    }
    {
        double ex = sw / 2,
               ey = (o->kind == OK_TEXT ? (fabs(o->size) ? fabs(o->size) : sh) * (1 + 1.2 * (lines - 1)) : sh) / 2;
        if (o->kind == OK_TEXT) {
            ex += fabs(o->size) * 0.4;
            ey += fabs(o->size) * 0.4;
        }
        if (o->angle || o->kind == OK_POLY) {
            double r = hypot(ex, ey);
            ex = r;
            ey = r;
        }
        if (fabs(px - vx) - ex > vw || fabs(py - vy) - ey > vh) { /* 화면 밖 */
            /* 화면 가운데 기준 가로 · 세로 2배 범위 안 (또는 dis.setObjRenderable) = 그리지는 않고 준비만 (글자 그림
             *   · 텍스쳐) — 들어올 때 끊기지 않게
             *          그 밖 = 얼림: 1 초 (60 프레임) 넘게 밖에 있으면 이 오브젝트의 그리기 캐시를 놓고 위치 · 크기
             *            같은 데이터만 남김 (다시 들어오면 새로 만듦) */
            if (o->rAny || !(fabs(px - vx) - ex > 2 * vw || fabs(py - vy) - ey > 2 * vh)) {
                o->frz = 0;
                drawPrep(o, TX_d * (ui ? 1 : TX_z));
            } else if (o->rc && ++o->frz >= 60) {
                rd_obj_gone(o);
                o->frz = 0;
            }
            return;
        }
    }
    o->frz = 0;
    double al = o->alpha < 0 ? 1 : o->alpha / 255.0;
    double rot = o->angle ? o->angle * D2R : 0;
    int ov = o->hasOv && o->ovA > 0;
    double oa = ov ? al * o->ovA / 255.0 : 0;
    double sc = TX_d * (ui ? 1 : TX_z);
    if (o->hasGlow && o->glowS > 0) glowDraw(o, px, py, sw, sh, rot, al, sc);
    if (o->soft && o->soft->dim == 2 && (!o->soft->idle || o->soft->shaped) && o->kind != OK_TEXT &&
        !(o->hasTex && o->tex.ref && o->tex.ref->tlc)) {
        softDrawO(o, px, py, sw, sh, rot, al, ov, oa);
        return;
    }
    if (o->kind == OK_TEXT) {
        RC *rc = rcOf(o);
        TM_AL = o->lal;
        textImgMake(&rc->ti, o->text, fabs(o->size), ocol(o), o->outline, sc, 0);
        if (!rc->ti.tex) return;
        drawTexQuad(rc->ti.tex, px, py, rc->ti.w, rc->ti.h, rot, (Uint8)(al * 255 + 0.5));
        if (rc->ti.nlk) linkHit(&rc->ti, px, py, rot);
        if (ov) {
            TM_AL = o->lal;
            textImgMake(&rc->tov, o->text, fabs(o->size), o->ovColor, o->outline, sc, 1);
            if (rc->tov.tex) drawTexQuad(rc->tov.tex, px, py, rc->tov.w, rc->tov.h, rot, (Uint8)(oa * 255 + 0.5));
        }
        return;
    }
    if (o->vid) {
        vidDraw(o, px, py, sw, sh, rot, al, ov, oa);
        return;
    }
    if (o->hasTex && o->tex.ref && o->tex.ref->tlc) {
        tlDraw(o, o->tex.ref, px, py, sw, sh, rot, al, ov, oa, vx, vy, vw, vh);
        return;
    }
    if (o->hasTex && o->tex.ref) {
        Img *im = adjImg(o, o->tex.ref);
        TexUse keep = o->tex;
        if (o->texRot != 0 && imgLoad(im)) { /* 돌린 텍스쳐: 돌린 그림 전체를 칸으로 */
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
            SDL_Color m = col(tcol(o), al);
            texDraw(o, px, py, sw, sh, rot, t, im, m);
            if (ov) {
                SDL_Texture *s = imgSil(im);
                if (s) {
                    SDL_Color m2 = col(o->ovColor, oa);
                    texDraw(o, px, py, sw, sh, rot, s, im, m2);
                }
            }
        }
        o->tex = keep;
        return;
    }
    for (int pv = 0; pv < (ov ? 2 : 1); pv++) {
        SDL_Color c = pv ? col(o->ovColor, oa) : col(ocol(o), al);
        if (o->kind == OK_CIRCLE) fillEllipse(px, py, sw, sh, rot, c);
        else if (o->kind == OK_POLY) {
            double fx = o->scale[0] / o->pbase[0], fy = o->scale[1] / o->pbase[1];
            double(*p)[2] = jb_alloc(sizeof(double) * 2 * o->npts);
            for (int i = 0; i < o->npts; i++) {
                double x = px + o->pts[i][0] * fx, y = py + o->pts[i][1] * fy;
                if (rot) rotPt(px, py, rot, x, y, &x, &y);
                p[i][0] = x;
                p[i][1] = y;
            }
            fillPoly((const double(*)[2])p, o->npts, c);
            free(p);
        } else if (o->sld) sldDraw(o, px, py, sw, sh, rot, c);
        else fillRectW(px, py, sw, sh, rot, c);
    }
    if (o->tbl && o->kind == OK_RECT) tblDraw(o, px, py, sw, sh, rot, al, sc); /* 표 */
    if (o->inb && o->kind == OK_RECT) inbDraw(o, al, sc); /* 입력칸: 글 · 커서 */
}
