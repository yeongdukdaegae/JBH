/* r09b_page.c — PageJaw (웹페이지) 그리기와 입력
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 줄 하나 · 단추 · 그림 · 칸 (페이지 좌표 px) */
typedef struct {
    int it, kind;
    char *t, *url, *id;
    double x, y, w, h, em;
    char col[16];
} PgBox;

static PgBox *PB;
static int NPB;
static int pbSeq = -1, pbW = -1;
static double pgScroll, pgH, pgDragY, pgDragS;
static int pgDrag, pgPress = -1, pgCap, pgScrollSeq;

static struct {
    char *key;
    TextImg ti;
} *PTC;

static int NPTC; /* 글자 그림 캐시 */

static struct {
    char *path;
    Img *im;
} *PIC;

static int NPIC; /* 그림 캐시 */
static SDL_Texture *PCVT;
static int PCVW, PCVH;
static char *pgTitleNow;

static void pbClear(void) {
    for (int i = 0; i < NPB; i++) {
        free(PB[i].t);
        free(PB[i].url);
        free(PB[i].id);
    }
    NPB = 0;
    for (int i = 0; i < NPTC; i++) {
        free(PTC[i].key);
        tiFree(&PTC[i].ti);
    }
    NPTC = 0;
}

static PgBox *pbAdd(void) {
    static int cap;
    if (NPB == cap) {
        cap = cap ? cap * 2 : 64;
        PB = jb_realloc(PB, sizeof(PgBox) * cap);
    }
    PgBox *b = &PB[NPB++];
    memset(b, 0, sizeof *b);
    b->it = -1;
    return b;
}

static double pgTextW(const char *t, double em) { return lineMeasure(t, em).width; }

static Img *pgImg(const char *path) {
    for (int i = 0; i < NPIC; i++)
        if (!strcmp(PIC[i].path, path)) return PIC[i].im;
    PIC = jb_realloc(PIC, sizeof(*PIC) * (NPIC + 1));
    PIC[NPIC].path = jb_strdup(path);
    int w = 0, h = 0, f = 0;
    PIC[NPIC].im = rd_image(PIC[NPIC].path, &w, &h, &f);
    return PIC[NPIC++].im;
}

static void pgWrap(int it, int kind, const char *text, const char *url, const char *id, const char *color, double x0,
                   double colW, double *y, double em, double lh) {
    const char *p = text;
    if (!*p) {
        *y += lh;
        return;
    }
    while (*p) { /* 줄바꿈 (\n) · 띄어쓰기에서 자름 · 띄어쓰기 없이 길면 글자에서 */
        const char *nl = strchr(p, '\n');
        size_t para = nl ? (size_t)(nl - p) : strlen(p);
        const char *e = p + para;
        const char *q = p;
        do {
            const char *best = NULL, *r = q;
            char *buf = NULL;
            while (r < e) { /* 다음 띄어쓰기까지 */
                const char *sp = r;
                while (sp < e && *sp != ' ') sp++;
                buf = jb_strndup(q, (size_t)(sp - q));
                double w = pgTextW(buf, em);
                free(buf);
                if (w <= colW || !best) {
                    if (w > colW && !best) { /* 한 낱말이 단보다 김: 글자에서 자름 */
                        const char *c = q, *last = q;
                        while (c < sp) {
                            const char *c2 = c;
                            u8next(&c2);
                            char *b2 = jb_strndup(q, (size_t)(c2 - q));
                            double w2 = pgTextW(b2, em);
                            free(b2);
                            if (w2 > colW && last > q) break;
                            last = c2;
                            c = c2;
                        }
                        best = last;
                        break;
                    }
                    best = sp;
                    r = sp < e ? sp + 1 : sp;
                    if (sp >= e) break;
                } else break;
            }
            if (!best || best == q) best = e;
            PgBox *b = pbAdd();
            b->it = it;
            b->kind = kind;
            b->t = jb_strndup(q, (size_t)(best - q));
            b->url = url ? jb_strdup(url) : NULL;
            b->id = id ? jb_strdup(id) : NULL;
            snprintf(b->col, sizeof b->col, "%s", color);
            b->em = em;
            b->x = x0;
            b->y = *y;
            b->w = pgTextW(b->t, em);
            b->h = lh;
            *y += lh;
            q = best;
            while (q < e && *q == ' ') q++;
        } while (q < e);
        p = nl ? nl + 1 : e;
        if (nl && !*p) *y += lh;
    }
}

static void pgLayout(int W, double k) { /* 잠근 채로 (pg_lock) */
    pbClear();
    int n;
    PgItem *it = pg_items(&n);
    double colW = fmin(W - 48 * k, 720 * k), x0 = (W - colW) / 2, y = 32 * k;
    if (colW < 40 * k) {
        colW = W - 8 * k;
        x0 = 4 * k;
    }
    for (int i = 0; i < n; i++) {
        PgItem *I = &it[i];
        const char *fg = I->color ? I->color : pg_fg();
        if (I->k == PG_TITLE) {
            pgWrap(i, PG_TITLE, I->text ? I->text : "", NULL, I->id, fg, x0, colW, &y, 32 * k, 44 * k);
            y += 12 * k;
        } else if (I->k == PG_TEXT) {
            pgWrap(i, PG_TEXT, I->text ? I->text : "", NULL, I->id, fg, x0, colW, &y, 17 * k, 27 * k);
            y += 12 * k;
        } else if (I->k == PG_LINK) {
            pgWrap(i, PG_LINK, I->text ? I->text : "", I->url, I->id, I->color ? I->color : "#0969da", x0, colW, &y,
                   17 * k, 27 * k);
            y += 12 * k;
        } else if (I->k == PG_BUTTON) {
            double em = 16 * k, tw = pgTextW(I->text ? I->text : "", em);
            PgBox *b = pbAdd();
            b->it = i;
            b->kind = PG_BUTTON;
            b->t = jb_strdup(I->text ? I->text : "");
            b->id = jb_strdup(I->id);
            snprintf(b->col, sizeof b->col, "%s", I->color ? I->color : "#2f81f7");
            b->em = em;
            b->x = x0;
            b->y = y;
            b->w = fmin(colW, tw + 36 * k);
            b->h = 40 * k;
            y += 40 * k + 14 * k;
        } else if (I->k == PG_SPACE) y += I->h * k;
        else if (I->k == PG_IMAGE) {
            Img *im = pgImg(I->url);
            double iw = im && !im->failed ? im->w : 320, ih = im && !im->failed ? im->h : 60;
            double w = (I->w > 0 ? I->w : iw) * k;
            if (w > colW) w = colW;
            double h = ih * w / fmax(1, iw);
            PgBox *b = pbAdd();
            b->it = i;
            b->kind = PG_IMAGE;
            b->url = jb_strdup(I->url);
            b->x = x0;
            b->y = y;
            b->w = w;
            b->h = h;
            y += h + 14 * k;
        } else if (I->k == PG_CANVAS) {
            double w = I->w * k, h = I->h * k;
            if (w > colW) {
                h *= colW / w;
                w = colW;
            }
            PgBox *b = pbAdd();
            b->it = i;
            b->kind = PG_CANVAS;
            b->id = jb_strdup(I->id);
            b->x = x0 + (colW - w) / 2;
            b->y = y;
            b->w = w;
            b->h = h;
            y += h + 14 * k;
        }
    }
    pgH = y + 32 * k;
}

static TextImg *pgText(const char *t, double em, const char *color) {
    FK fk = fontK();
    char *key = jb_fmt("%s\x01%.3f\x01%s", t, em, color);
    for (int i = 0; i < NPTC; i++)
        if (!strcmp(PTC[i].key, key)) {
            free(key);
            return &PTC[i].ti;
        }
    PTC = jb_realloc(PTC, sizeof(*PTC) * (NPTC + 1));
    PTC[NPTC].key = key;
    memset(&PTC[NPTC].ti, 0, sizeof(TextImg));
    textImgMake(&PTC[NPTC].ti, t, em * fk.k, color, 0, 1, 1);
    return &PTC[NPTC++].ti;
}

static void pgTextDraw(const PgBox *b, double sy, const char *color) {
    TextImg *T = pgText(b->t, b->em, color);
    if (!T->tex) return;
    double cx = b->x + b->w / 2, cy = b->y - sy + b->h / 2;
    SDL_FRect d = {(float)(cx - T->W / 2.0), (float)(cy - T->H / 2.0), (float)T->W, (float)T->H};
    SDL_SetTextureAlphaMod(T->tex, 255);
    SDL_SetTextureColorMod(T->tex, 255, 255, 255);
    SDL_RenderCopyF(ren, T->tex, NULL, &d);
}

static int pgHit(double x, double y) { /* 창 픽셀 → 누를 수 있는 것 (단추 · 링크 · 게임 칸) */
    for (int i = 0; i < NPB; i++) {
        PgBox *b = &PB[i];
        if (b->kind != PG_BUTTON && b->kind != PG_LINK && b->kind != PG_CANVAS) continue;
        if (x >= b->x && x < b->x + b->w && y >= b->y - pgScroll && y < b->y - pgScroll + b->h) return i;
    }
    return -1;
}

static double pgMaxScroll(void) {
    int ow, oh;
    SDL_GetRendererOutputSize(ren, &ow, &oh);
    return fmax(0, pgH - oh);
}

static void pgScrollBy(double d) { pgScroll = fmax(0, fmin(pgMaxScroll(), pgScroll + d)); }

/* 페이지 좌표 (pcd · 페이지 px · 맨 위 · 왼쪽 = 0 · 아래로 +) ↔ 게임 칸 화면 단위: 페이지 x = A + B · 단위 x · y = C
 *   − B · 단위 y
 *   rd_pcd(m): m[0..2] = 화면 단위 (UI) A B C · m[3..5] = 세계 (카메라 반영) · Emulator · LayerCake 가 「페이지
 *     좌표」 로 보여 줄 때 씀 */
static struct {
    int on;
    double x, y, w, h, k, u;
    char last[200];
} PCD;

int gfx_cam_now(double *x, double *y, double *z);

int rd_pcd(double *m) {
    if (!PCD.on) return 0;
    double B = PCD.u / PCD.k, A = (PCD.x + PCD.w / 2) / PCD.k, C = (PCD.y + PCD.h / 2) / PCD.k, cx = 0, cy = 0, cz = 1;
    if (!gfx_cam_now(&cx, &cy, &cz)) {
        cx = cy = 0;
        cz = 1;
    }
    m[0] = A;
    m[1] = B;
    m[2] = C;
    m[3] = A - cx * cz * B;
    m[4] = cz * B;
    m[5] = C + cy * cz * B;
    return 1;
}

/* Dev. 에서 띄운 게임만 (JDH_RUN_PCD · Emulator 가 넣음): LayerCake 가 실행을 마친 뒤에도 페이지 좌표로 보여 줄 수
 * 있게 — 바뀔 때만 씀 */
static void pcdFile(void) {
    static const char *f;
    static int got;
    if (!got) {
        got = 1;
        f = getenv("JDH_RUN_PCD");
    }
    if (!f || !*f) return;
    double m[6];
    if (!rd_pcd(m)) return;
    char b[200];
    snprintf(b, sizeof b, "pcd 1\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\n", m[0], m[1], m[2], m[3], m[4], m[5]);
    if (!strcmp(b, PCD.last)) return;
    snprintf(PCD.last, sizeof PCD.last, "%s", b);
    FILE *o = fopen(f, "wb");
    if (o) {
        fputs(b, o);
        fclose(o);
    }
}

static void pagePaint(void) {
    int W, H;
    SDL_GetRendererOutputSize(ren, &W, &H);
    double k = dpiScale();
    pg_lock();
    if (pg_seq() != pbSeq || W != pbW) {
        pgLayout(W, k);
        pbSeq = pg_seq();
        pbW = W;
    }
    {
        const char *t = pg_title();
        if (t && win && (!pgTitleNow || strcmp(t, pgTitleNow))) {
            free(pgTitleNow);
            pgTitleNow = jb_strdup(t);
            SDL_SetWindowTitle(win, t);
        }
    }
    {
        int sq;
        const char *sid = pg_scroll_req(&sq);
        if (sq != pgScrollSeq) {
            pgScrollSeq = sq;
            for (int i = 0; sid && i < NPB; i++)
                if (PB[i].id && !strcmp(PB[i].id, sid)) {
                    pgScroll = 0;
                    pgScrollBy(PB[i].y - 16 * k);
                    break;
                }
        }
    }
    pgScroll = fmax(0, fmin(pgMaxScroll(), pgScroll));
    /* pj.viewingY = 스크롤 / 창 높이 · pcdY = 스크롤 (페이지 px) — 가로 스크롤은 없음 → X 0 */
    pg_view_set(0, H > 0 ? pgScroll / H : 0, 0, (int)lround(pgScroll / k));
    PgBox *cv = NULL;
    for (int i = 0; i < NPB; i++)
        if (PB[i].kind == PG_CANVAS) cv = &PB[i];
    if (cv) { /* 게임 화면: 칸 크기의 판에 그림 */
        int cw = (int)fmax(16, cv->w + .5), ch = (int)fmax(16, cv->h + .5);
        if (!PCVT || PCVW != cw || PCVH != ch) {
            if (PCVT) SDL_DestroyTexture(PCVT);
            PCVT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, cw, ch);
            PCVW = cw;
            PCVH = ch;
        }
        PGV.x = (int)cv->x;
        PGV.y = (int)(cv->y - pgScroll);
        PGV.w = cw;
        PGV.h = ch;
        if (PCVT && SDL_SetRenderTarget(ren, PCVT) == 0) {
            PGV.on = 1;
            gamePaint();
            PGV.on = 0;
            SDL_SetRenderTarget(ren, NULL);
        }
        PGV.on = 1;
        PCD.u = unitPx();
        PGV.on = 0;
        PCD.x = cv->x;
        PCD.y = cv->y;
        PCD.w = cw;
        PCD.h = ch;
        PCD.k = k;
        PCD.on = 1;
        pcdFile();
    } else PCD.on = 0;
    int r, g, b;
    hexRGB(pg_bg(), &r, &g, &b);
    SDL_SetRenderDrawColor(ren, (Uint8)r, (Uint8)g, (Uint8)b, 255);
    SDL_RenderClear(ren);
    for (int i = 0; i < NPB; i++) {
        PgBox *B = &PB[i];
        double y = B->y - pgScroll;
        if (y + B->h < 0 || y > H) continue;
        if (B->kind == PG_BUTTON) {
            SDL_Color c = col(B->col, 1);
            int hot = i == pgPress;
            SDL_SetRenderDrawColor(ren, (Uint8)(c.r * (hot ? .8 : 1)), (Uint8)(c.g * (hot ? .8 : 1)),
                                   (Uint8)(c.b * (hot ? .8 : 1)), 255);
            SDL_FRect R = {(float)B->x, (float)y, (float)B->w, (float)B->h};
            SDL_RenderFillRectF(ren, &R);
            PgBox t = *B;
            t.w = pgTextW(B->t, B->em);
            t.x = B->x + (B->w - t.w) / 2;
            double lum = (0.299 * c.r + 0.587 * c.g + 0.114 * c.b) / 255;
            pgTextDraw(&t, pgScroll, lum > 0.6 ? "#1f2328" : "#ffffff");
        } else if (B->kind == PG_IMAGE) {
            Img *im = pgImg(B->url);
            SDL_Texture *t = im ? imgTex(im) : NULL;
            SDL_FRect R = {(float)B->x, (float)y, (float)B->w, (float)B->h};
            if (t) {
                SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
                SDL_SetTextureAlphaMod(t, 255);
                SDL_SetTextureColorMod(t, 255, 255, 255);
                SDL_RenderCopyF(ren, t, NULL, &R);
            } else {
                SDL_SetRenderDrawColor(ren, 200, 200, 200, 255);
                SDL_RenderDrawRectF(ren, &R);
            }
        } else if (B->kind == PG_CANVAS) {
            SDL_FRect R = {(float)B->x, (float)y, (float)B->w, (float)B->h};
            if (PCVT) SDL_RenderCopyF(ren, PCVT, NULL, &R);
        } else {
            pgTextDraw(B, pgScroll, B->col);
            if (B->kind == PG_LINK) {
                SDL_Color c = col(B->col, 1);
                SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255);
                SDL_FRect U = {(float)B->x, (float)(y + B->h * .82), (float)B->w, (float)fmax(1, k)};
                SDL_RenderFillRectF(ren, &U);
            }
        }
    }
    if (pgH > H) { /* 스크롤 막대 */
        double th = fmax(24 * k, H * H / pgH), ty = (H - th) * pgScroll / fmax(1, pgH - H);
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ren, 128, 128, 128, 140);
        SDL_FRect R = {(float)(W - 8 * k), (float)ty, (float)(5 * k), (float)th};
        SDL_RenderFillRectF(ren, &R);
    }
    pg_unlock();
}

/* 페이지 모드의 입력: 1 = 페이지가 씀 (게임에 안 넘김) · 0 = 게임으로 (게임 칸 안 · 키보드) */
static int pageEvent(SDL_Event *e) {
    int ww = 1, wh = 1, ow, oh;
    if (win) SDL_GetWindowSize(win, &ww, &wh);
    SDL_GetRendererOutputSize(ren, &ow, &oh);
    double sx = (double)ow / (ww ? ww : 1), sy = (double)oh / (wh ? wh : 1), k = dpiScale();
    int r = 0;
    pg_lock();
    if (e->type == SDL_MOUSEWHEEL) {
        int mx0, my0;
        SDL_GetMouseState(&mx0, &my0);
        int h = pgHit(mx0 * sx, my0 * sy);
        if (h >= 0 && PB[h].kind == PG_CANVAS) r = 0;
        else {
            double d = e->wheel.preciseY;
            if (e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d;
            pgScrollBy(-d * 60 * k);
            r = 1;
        }
    } else if (e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP || e->type == SDL_MOUSEMOTION) {
        double x = (e->type == SDL_MOUSEMOTION ? e->motion.x : e->button.x) * sx,
               y = (e->type == SDL_MOUSEMOTION ? e->motion.y : e->button.y) * sy;
        int h = pgHit(x, y);
        int inCv = h >= 0 && PB[h].kind == PG_CANVAS;
        if (e->type == SDL_MOUSEBUTTONDOWN) {
            if (inCv) {
                pgCap = 1;
                r = 0;
            } else {
                r = 1;
                if (e->button.button == SDL_BUTTON_LEFT) {
                    pgPress = h;
                    pgDrag = 1;
                    pgDragY = y;
                    pgDragS = pgScroll;
                }
            }
        } else if (e->type == SDL_MOUSEMOTION) {
            if (pgCap || (inCv && !pgDrag)) r = 0;
            else {
                r = 1;
                if (pgDrag && (e->motion.state & SDL_BUTTON_LMASK)) {
                    if (fabs(y - pgDragY) > 6 * k) pgPress = -1;
                    pgScroll = pgDragS;
                    pgScrollBy(pgDragY - y);
                }
            }
        } else {
            if (pgCap) {
                pgCap = 0;
                r = 0;
            } else {
                r = 1;
                if (e->button.button == SDL_BUTTON_LEFT && pgPress >= 0 && pgPress == h) {
                    PgBox *B = &PB[h];
                    char *id = B->id ? jb_strdup(B->id) : NULL, *url = B->url ? jb_strdup(B->url) : NULL;
                    int kd = B->kind;
                    pg_unlock();
                    if (kd == PG_BUTTON && id) pg_click(id);
                    else if (kd == PG_LINK && url) rd_open_url(url);
                    free(id);
                    free(url);
                    pg_lock();
                }
                pgPress = -1;
                pgDrag = 0;
            }
        }
    } else if (e->type == SDL_FINGERDOWN || e->type == SDL_FINGERMOTION || e->type == SDL_FINGERUP) {
        double x = e->tfinger.x * ow, y = e->tfinger.y * oh;
        int h = pgHit(x, y), inCv = h >= 0 && PB[h].kind == PG_CANVAS;
        if (e->type == SDL_FINGERDOWN) {
            if (inCv) {
                pgCap = 1;
                r = 0;
            } else {
                pgDrag = 2;
                pgDragY = y;
                pgDragS = pgScroll;
                r = 1;
            }
        } else if (pgDrag == 2) {
            pgScroll = pgDragS;
            pgScrollBy(pgDragY - y);
            if (e->type == SDL_FINGERUP) pgDrag = 0;
            r = 1;
        } else {
            r = 0;
            if (e->type == SDL_FINGERUP) pgCap = 0;
        }
    } else if (e->type == SDL_KEYDOWN) {
        SDL_Keycode kc = e->key.keysym.sym;
        double pgStep = oh * .9;
        if (kc == SDLK_PAGEDOWN) {
            pgScrollBy(pgStep);
            r = 1;
        } else if (kc == SDLK_PAGEUP) {
            pgScrollBy(-pgStep);
            r = 1;
        }
    }
    pg_unlock();
    return r;
}
