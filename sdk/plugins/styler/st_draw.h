/* st_draw.h — 그리기
 * styler.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------------------------------------------------------------- 그리기 (OS 공통 cv* · 0.10.1) */
#ifndef GetRValue
#define GetRValue(c) ((int)((c) & 255))
#define GetGValue(c) ((int)(((c) >> 8) & 255))
#define GetBValue(c) ((int)(((c) >> 16) & 255))
#endif
typedef JdhColor Col;
static JdhCanvas *CV; /* 그리는 중인 대상 (그리기 함수 안에서만) */
static double DZ = 1;
static int DOX, DOY; /* 지금 변환: 화면 = 그림 × DZ + (DOX, DOY) — 확대 · 축소 · 스크롤 */

static int X_(double x) { return (int)floor(x * DZ + DOX + 0.5); }

static int Y_(double y) { return (int)floor(y * DZ + DOY + 0.5); }

static int L_(double v) {
    int r = (int)floor(v * DZ + 0.5);
    return r;
}

static int fid(Fnt f) {
    int px = (int)(S(f.px) * DZ + 0.5);
    if (px < 5) px = 5;
    return H->cvFont(f.kind, px);
}

/* 100 % 크기의 글 너비 */
static int tw(Fnt f, const wchar_t *s) {
    char *u = jpW2U(s);
    int w = u ? H->cvTextW(CV, u, H->cvFont(f.kind, S(f.px))) : 0;
    free(u);
    return w;
}

enum {
    TL = 0,
    TC = 1,
    TR = 2,
    TV = 4,
    TE = 8,
    TWB = 16
}; /* 글 놓기: 가운데 · 오른쪽 · 세로 가운데 · 넘치면 … · 줄 바꿈 */

static int hasSurr(const wchar_t *s) {
    (void)s;
    return 0;
}

static void text(Fnt f, Col c, double x, double y, double w, double h, const wchar_t *s, int fl) {
    if (!s || !*s) return;
    int id = fid(f), X = X_(x), Y = Y_(y), Wd = L_(w), Ht = L_(h), lh = H->cvLineH(CV, id);
    (void)hasSurr;
    if (fl & TWB) { /* 낱말 단위 줄 바꿈 */
        char *u = jpW2U(s);
        if (!u) return;
        int yy = Y;
        char *p = u;
        while (*p && yy < Y + Ht) {
            char *best = NULL, *q = p;
            char save;
            for (;;) {
                char *sp = strchr(q, ' ');
                char *end = sp ? sp : q + strlen(q);
                save = *end;
                *end = 0;
                int ww = H->cvTextW(CV, p, id);
                *end = save;
                if (ww <= Wd || !best) best = end;
                if (ww > Wd || !sp) break;
                q = sp + 1;
            }
            save = *best;
            *best = 0;
            H->cvText(CV, X, yy, p, c, id);
            *best = save;
            yy += lh;
            p = best;
            while (*p == ' ') p++;
        }
        free(u);
        return;
    }
    char *u = jpW2U(s);
    if (!u) return;
    int ww = H->cvTextW(CV, u, id);
    if ((fl & TE) && ww > Wd) { /* 넘치면 줄이고 … */
        size_t n = strlen(u);
        char *b = malloc(n + 4);
        if (!b) {
            free(u);
            return;
        }
        size_t lo = 0, hi = n;
        while (lo < hi) {
            size_t m = (lo + hi + 1) / 2;
            while (m > 0 && ((unsigned char)u[m] & 0xC0) == 0x80) m--;
            memcpy(b, u, m);
            memcpy(b + m, "\xE2\x80\xA6", 4);
            if (H->cvTextW(CV, b, id) <= Wd) {
                if (m == lo) break;
                lo = m;
            } else {
                if (m == 0) break;
                hi = m - 1;
                while (hi > 0 && ((unsigned char)u[hi] & 0xC0) == 0x80) hi--;
            }
        }
        memcpy(b, u, lo);
        memcpy(b + lo, "\xE2\x80\xA6", 4);
        free(u);
        u = b;
        ww = H->cvTextW(CV, u, id);
    }
    int tx = fl & TC ? X + (Wd - ww) / 2 : fl & TR ? X + Wd - ww : X, ty = fl & TV ? Y + (Ht - lh) / 2 : Y;
    H->cvText(CV, tx, ty, u, c, id);
    free(u);
}

static Col C(int w) { return H->color(w); }

static Col mixC(Col a, Col b, int pct) {
    return RGB((GetRValue(a) * (100 - pct) + GetRValue(b) * pct) / 100,
               (GetGValue(a) * (100 - pct) + GetGValue(b) * pct) / 100,
               (GetBValue(a) * (100 - pct) + GetBValue(b) * pct) / 100);
}

static void box(double x, double y, double w, double h, Col fill, Col ln, int r) {
    H->cvRound(CV, X_(x), Y_(y), L_(w), L_(h), L_(r) / 2, fill, ln);
}

static void fillR(double x, double y, double w, double h, Col c) { H->cvFill(CV, X_(x), Y_(y), L_(w), L_(h), c); }

enum { LS_SOLID, LS_DASH, LS_DOT };

static void line(double x1, double y1, double x2, double y2, Col c, int style, int wd) {
    int a = X_(x1), b = Y_(y1), e = X_(x2), f = Y_(y2), w = L_(wd);
    if (w < 1) w = 1;
    if (style == LS_SOLID) {
        if (w == 1) H->cvLine(CV, a, b, e, f, c);
        else H->cvLineT(CV, a, b, e, f, w, c);
        return;
    }
    double dx = e - a, dy = f - b, L = sqrt(dx * dx + dy * dy);
    if (L < 1) return;
    double on = style == LS_DASH ? S(6) : S(1) + 1, off = style == LS_DASH ? S(4) : S(2);
    for (double t = 0; t < L; t += on + off) {
        double t2 = t + on > L ? L : t + on;
        H->cvLineT(CV, (int)(a + dx * t / L), (int)(b + dy * t / L), (int)(a + dx * t2 / L), (int)(b + dy * t2 / L), w,
                   c);
    }
}

static void tri(double x0, double y0, double x1, double y1, double x2, double y2, Col c) {
    int p[6] = {X_(x0), Y_(y0), X_(x1), Y_(y1), X_(x2), Y_(y2)};
    H->cvPoly(CV, p, 3, c, c);
}

static void arrowHead(double x, double y, int dir, Col c) { /* dir 0 = 아래 · 1 = 왼쪽 · 2 = 오른쪽 */
    double a = S(4);
    if (dir == 0) tri(x - a, y - a - 1, x + a, y - a - 1, x, y, c);
    else if (dir == 1) tri(x + a + 1, y - a, x + a + 1, y + a, x, y, c);
    else tri(x - a - 1, y - a, x - a - 1, y + a, x, y, c);
}

static void arrowAt(double x, double y, double ux, double uy, Col c) {
    double a = S(4);
    tri(x - ux * a * 2 - uy * a, y - uy * a * 2 + ux * a, x - ux * a * 2 + uy * a, y - uy * a * 2 - ux * a, x, y, c);
}

static int contH(void) { return (int)(CONTH * Z); } /* 화면 픽셀로 본 그림 크기 (확대 배율 곱) */

static int contW(void) { return (int)(CONTW * Z); }

static int viewW(void) { return VWW - SBW; }

static int viewH(void) { return VHH - S(64) - (contW() > VWW - SBW ? SBW : 0); }

static void rset(RECT *r, int l, int t, int rr, int b) {
    r->left = l;
    r->top = t;
    r->right = rr;
    r->bottom = b;
}

static int inR(const RECT *r, int x, int y) { return x >= r->left && x < r->right && y >= r->top && y < r->bottom; }

static int sbRects(RECT *track, RECT *thumb) { /* 세로 스크롤 막대의 홈 · 손잡이 (창 좌표) · 넘치지 않으면 0 */
    int top = S(64), vis = viewH(), ch = contH();
    if (vis <= 0 || ch <= vis) return 0;
    rset(track, VWW - SBW, top, VWW, top + vis);
    int th = (int)((long long)vis * vis / ch);
    if (th < S(24)) th = S(24);
    int span = vis - th, mx = ch - vis, ty = top + (mx > 0 ? (int)((long long)span * TOP / mx) : 0);
    rset(thumb, VWW - SBW, ty, VWW, ty + th);
    return 1;
}

static int sbRectsH(RECT *track, RECT *thumb) { /* 가로 스크롤 막대 (그림이 옆으로 넘칠 때) */
    int vis = viewW(), cw = contW();
    if (vis <= 0 || cw <= vis) return 0;
    rset(track, 0, VHH - SBW, vis, VHH);
    int t = (int)((long long)vis * vis / cw);
    if (t < S(24)) t = S(24);
    int span = vis - t, mx = cw - vis, tx = mx > 0 ? (int)((long long)span * LEFT / mx) : 0;
    rset(thumb, tx, VHH - SBW, tx + t, VHH);
    return 1;
}

static void relCompute(void) {
    memset(REL, 0, sizeof REL);
    if (HOV < 0) return;
    for (int e = 0; e < NE; e++) {
        if (E[e].a == HOV) REL[E[e].b] = 1;
        else if (E[e].b == HOV) REL[E[e].a] = 1;
    }
    if (MODE == 1)
        for (int e = 0; e < NUE; e++) {
            if (UE[e].a == HOV) REL[UE[e].b] = 1;
            else if (UE[e].b == HOV) REL[UE[e].a] = 1;
        }
}

/* 상자 가운데에서 (dx, dy) 쪽으로 나가는 테두리 점 */
static void boxExit(const Node *n, double dx, double dy, double *ox, double *oy) {
    double hw = n->w / 2.0 + S(3), hh = n->h / 2.0 + S(3), t = 1e9;
    if (dx != 0) {
        double k = hw / fabs(dx);
        if (k < t) t = k;
    }
    if (dy != 0) {
        double k = hh / fabs(dy);
        if (k < t) t = k;
    }
    if (t > 1e8) t = 0;
    *ox = n->x + n->w / 2.0 + dx * t;
    *oy = n->y + n->h / 2.0 + dy * t;
}

static void drawGroups(void) { /* //styler.group = 이름 — 같은 이름의 노드를 사각형으로 */
    static const int pal[5] = {JDH_C_ACCENT, JDH_C_TYPE, JDH_C_STRING, JDH_C_NUMBER, JDH_C_KEYWORD};
    Col bg = C(JDH_C_BG);
    int ng = 0;
    for (int i = 0; i < NN; i++) {
        if (!N[i].grp[0] || N[i].y < -50000) continue;
        int first = 1;
        for (int j = 0; j < i; j++)
            if (N[j].y > -50000 && !wcscmp(N[j].grp, N[i].grp)) {
                first = 0;
                break;
            }
        if (!first) continue;
        int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
        for (int j = i; j < NN; j++)
            if (N[j].y > -50000 && !wcscmp(N[j].grp, N[i].grp)) {
                if (N[j].x < x0) x0 = N[j].x;
                if (N[j].y < y0) y0 = N[j].y;
                if (N[j].x + N[j].w > x1) x1 = N[j].x + N[j].w;
                if (N[j].y + N[j].h > y1) y1 = N[j].y + N[j].h;
            }
        Col c = C(pal[ng++ % 5]);
        int pd = S(8), top = S(18);
        if (y1 + pd < VIS0 || y0 - pd - top > VIS1) continue;
        double gx = x0 - pd, gy = y0 - pd - top, gw = x1 - x0 + 2 * pd, gh = y1 - y0 + 2 * pd + top;
        box(gx, gy, gw, gh, mixC(bg, c, 7), JDH_NOCOLOR, S(10));
        Col dc = mixC(bg, c, 70);
        line(gx, gy, gx + gw, gy, dc, LS_DASH, 1);
        line(gx, gy + gh, gx + gw, gy + gh, dc, LS_DASH, 1);
        line(gx, gy, gx, gy + gh, dc, LS_DASH, 1);
        line(gx + gw, gy, gx + gw, gy + gh, dc, LS_DASH, 1);
        text(FS, c, gx + S(8), gy, gw - S(16), top, N[i].grp, TV | TE);
    }
}

/* 노드 우클릭: 위치는 그대로 · 그 노드와 바로 이어진 노드 밖은 흐리게 (FON = 1 이어짐) */
static unsigned char FON[MAXN];
static int FOCI = -1;

static int focOff(int i) { return FOCI >= 0 && !FON[i]; }

static int focEdgeOff(int a, int b) { return FOCI >= 0 && a != FOCI && b != FOCI; }

static void focDim(int y0) { /* 이어지지 않은 상자 위에 바탕색을 90 % 로 덮음 */
    if (FOCI < 0) return;
    for (int i = 0; i < NN; i++) {
        if (!focOff(i)) continue;
        Node *n = &N[i];
        int y = n->y + y0;
        if (n->y < -50000 || y > VIS1 || y + n->h < VIS0) continue;
        H->cvAlpha(CV, X_(n->x - 1), Y_(y - 1), L_(n->w + 2), L_(n->h + 2), C(JDH_C_BG), 230);
    }
}

/* HOV = 상자 · -1 = 없음 · -2 - i = Use 이름표 i */
static int related(int e) { return HOV >= 0 && (E[e].a == HOV || E[e].b == HOV); }

/* pass 0 = 상자 밑 (우클릭한 노드의 줄은 건너뜀) · pass 1 = 흐리게 덮은 뒤 그 줄만 강조색 · 굵게 맨 위로 */
static int focEdge(int e) { return FOCI >= 0 && (E[e].a == FOCI || E[e].b == FOCI); }

static void codeEdges(int W, int y0, int pass) {
    Col bg = C(JDH_C_BG), dm = C(JDH_C_DIM);
    int laneX0 = W - S(30);
    for (int e = 0; e < NE; e++) {
        if (focEdge(e) != pass) continue;
        Node *a = &N[E[e].a], *b = &N[E[e].b];
        int lx = laneX0 + (e % 5) * S(5);
        Col c = related(e) || pass ? C(JDH_C_KEYWORD) : mixC(bg, dm, 55);
        int wd = related(e) || pass ? S(2) : 1;
        if (!pass && HLON && !related(e) && !(HLN[E[e].a] && HLN[E[e].b])) c = mixC(bg, dm, 22);
        if (focEdgeOff(E[e].a, E[e].b)) c = mixC(bg, c, 20);
        int ya = a->y + y0 + S(15) + (e % 3) * S(4), yb = b->y + y0 + S(15);
        line(a->x + a->w, ya, lx, ya, c, LS_SOLID, wd);
        line(lx, ya, lx, yb, c, LS_SOLID, wd);
        line(lx, yb, b->x + b->w + S(5), yb, c, LS_SOLID, wd);
        arrowHead(b->x + b->w + 1, yb, 1, c);
    }
}

static void projEdges(int y0, int pass) {
    Col bg = C(JDH_C_BG), dm = C(JDH_C_DIM);
    for (int e = 0; e < NE; e++) {
        if (focEdge(e) != pass) continue;
        Node *a = &N[E[e].a], *b = &N[E[e].b];
        if (a->y < -50000 || b->y < -50000) continue;
        int rel = related(e) || pass;
        Col c = rel ? C(JDH_C_ACCENT) : mixC(bg, dm, 50);
        int wd = rel ? S(2) : 1;
        if (E[e].kind == 4) {
            c = rel ? C(JDH_C_STRING) : mixC(bg, C(JDH_C_STRING), 70);
        } /* 변수를 퍼옴 = 노랑 */
        if (HLON && !rel) {
            c = mixC(bg, dm, 22);
            wd = 1;
        } /* 라이브러리 강조 중: 나머지 줄은 흐리게 */
        if (focEdgeOff(E[e].a, E[e].b)) c = mixC(bg, c, 20);
        int st = E[e].kind == 1 ? LS_DASH : E[e].kind == 2 ? LS_DOT : LS_SOLID;
        double ax = a->x + a->w / 2.0, ay = a->y + a->h / 2.0 + y0, bx = b->x + b->w / 2.0, by = b->y + b->h / 2.0 + y0,
               dx = bx - ax, dy = by - ay, L = sqrt(dx * dx + dy * dy);
        if (L < 1) continue;
        dx /= L;
        dy /= L;
        double x1, y1, x2, y2;
        boxExit(a, dx, dy, &x1, &y1);
        boxExit(b, -dx, -dy, &x2, &y2);
        y1 += y0;
        y2 += y0;
        if ((x2 - x1) * dx + (y2 - y1) * dy <= 0) continue; /* 상자가 겹침 */
        line((int)x1, (int)y1, (int)(x2 - dx * S(6)), (int)(y2 - dy * S(6)), c, st, wd);
        arrowAt(x2, y2, dx, dy, c);
    }
}

static void drawCode(int W) {
    Col bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM), ln = C(JDH_C_LINE);
    int y0 = -TOP;
    if (NLIB) {
        text(FS, dm, S(12), S(8) + y0, W, S(16), L"Use", TL);
        int cx = S(12), cy = S(26) + y0, x = S(12), w = W - S(12) - S(34);
        for (int i = 0; i < NLIB; i++) {
            int bw = tw(FS, LIBS[i]) + S(14);
            if (cx + bw > x + w && cx > x) {
                cx = x;
                cy += S(24);
            }
            int hv = HOV == -2 - i || (LIBHLM == 0 && !jpIcmp(LIBHL, LIBA[i][0] ? LIBA[i] : LIBS[i]));
            rset(&CHIP[i], cx, cy - y0, cx + bw, cy - y0 + S(20));
            box(cx, cy, bw, S(20), hv ? mixC(pn, C(JDH_C_ACCENT), 15) : pn, hv ? C(JDH_C_ACCENT) : ln, S(4));
            text(FS, C(JDH_C_TYPE), cx, cy, bw, S(20), LIBS[i], TC | TV);
            cx += bw + S(6);
        }
    }
    drawGroups();
    /* 부르기 줄: 오른쪽 가장자리에서 카드끼리 (부르는 쪽 → 불리는 쪽) */
    codeEdges(W, y0, 0);
    for (int i = 0; i < NN; i++) {
        Node *n = &N[i];
        int y = n->y + y0;
        if (y > VIS1 || y + n->h < VIS0) continue;
        int hov = HOV == i || FIND == i, rel = REL[i], dim = HLON && !HLN[i], hl = HLON && HLN[i];
        Col ctx = dim ? mixC(bg, tx, 35) : tx, cdm = dim ? mixC(bg, dm, 40) : dm;
        box(n->x, y, n->w, n->h,
            hl || rel ? mixC(pn, C(JDH_C_ACCENT), hl ? 16 : 9)
            : dim     ? mixC(bg, pn, 50)
                      : pn,
            hov || rel || hl ? C(JDH_C_ACCENT) : ln, S(6));
        /* 머리: 종류 · 이름 · 줄 번호 */
        const wchar_t *tag = n->kind == K_RUN ? L"run" : n->kind == K_CLASS ? L"class" : L"func";
        Col tc = n->kind == K_RUN ? C(JDH_C_KEYWORD) : n->kind == K_CLASS ? C(JDH_C_TYPE) : C(JDH_C_NUMBER);
        if (dim) tc = mixC(bg, tc, 35);
        { fillR(n->x + 1, y + S(6), (n->x + S(4)) - (n->x + 1), (y + S(24)) - (y + S(6)), tc); }
        text(FC, tc, n->x + S(12), y + S(6), S(44), S(18), tag, TV);
        wchar_t ln_[24];
        swprintf(ln_, 24, L"%d", n->line + 1);
        text(FS, cdm, n->x, y + S(6), n->w - S(10), S(18), ln_, TR | TV);
        if (n->kind != K_RUN) text(FB, ctx, n->x + S(12) + S(40), y + S(6), n->w - S(100), S(18), n->name, TV | TE);
        else {
            wchar_t t[48];
            swprintf(t, 48, T(L"LINES"), n->end - n->line + 1);
            text(FS, cdm, n->x + S(12) + S(40), y + S(6), n->w - S(100), S(18), t, TV);
        }
        int ry = y + S(28);
        if (n->sig[0]) {
            text(FC, cdm, n->x + S(12), ry - S(2), n->w - S(20), S(18), n->sig, TV | TE);
            ry += S(18);
        }
        if (n->nrow) {
            line(n->x + S(8), ry, n->x + n->w - S(8), ry, ln, LS_SOLID, 1);
            ry += S(4);
        }
        /* goTo 화살표 자리 (오른쪽 안) */
        int gres = 0;
        for (int k = 0; k < n->nrow; k++)
            if (R[n->row0 + k].kind == 1 && R[n->row0 + k].tgt >= 0 && gres < S(16) + S(5) * 4)
                gres = gres ? gres + S(5) : S(16);
        for (int k = 0; k < n->nrow; k++) {
            Row *r = &R[n->row0 + k];
            int ix = n->x + S(14) + r->depth * S(14);
            /* 들여쓰기 안내선 */
            for (int d = 0; d < r->depth && d < 10; d++)
                line(n->x + S(18) + d * S(14), ry, n->x + S(18) + d * S(14), ry + S(19), mixC(pn, cdm, 40), LS_SOLID,
                     1);
            Col kc = ctx;
            if (!wcsncmp(r->txt, L"jaw.", 4) || wcsstr(r->txt, L"Scene")) kc = C(JDH_C_TYPE);
            else kc = C(JDH_C_KEYWORD);
            if (dim) kc = mixC(bg, kc, 35);
            /* 첫 낱말만 색 · 나머지는 흐리게 */
            int kw = 0;
            while (r->txt[kw] && (isId(r->txt[kw]) || r->txt[kw] == L'.')) kw++;
            wchar_t a[96];
            wcsncpy(a, r->txt, kw);
            a[kw] = 0;

            struct {
                int cx;
            } z = {tw(FC, a)};

            text(FC, kc, ix, ry, n->w, S(19), a, TV);
            int tx0 = ix + z.cx, txMax = n->x + n->w - S(10) - gres;
            const wchar_t *rest = r->txt + kw;
            const wchar_t *q0 = r->ext >= 0 ? wcschr(rest, L'"') : NULL, *q1 = q0 ? wcschr(q0 + 1, L'"') : NULL;
            if (q0 && q1 &&
                q1 >
                    q0 +
                        1) { /* 바깥 파일 (setup · deBug · sendto · extends "파일"): 코드 안의 경로에 밑줄 · 강조 + 줄 끝에서 카드 밖으로 점선 화살표 · 경로를 누르면 그 파일 */
                int ok = EXTP[r->ext][0] != 0, hv = HOV == -100000 - (int)(r - R);
                Col xc = ok ? C(JDH_C_STRING) : C(JDH_C_DIM);
                if (dim) xc = mixC(bg, xc, 40);
                if (hv) xc = C(JDH_C_ACCENT);
                int la = (int)(q0 + 1 - rest), lb = (int)(q1 - q0 - 1);

                struct {
                    int cx;
                } za, zb, zc;

                {
                    wchar_t t_[MAX_PATH];
                    int k_ = la < MAX_PATH - 1 ? la : MAX_PATH - 1;
                    wcsncpy(t_, rest, k_);
                    t_[k_] = 0;
                    za.cx = tw(FC, t_);
                    k_ = lb < MAX_PATH - 1 ? lb : MAX_PATH - 1;
                    wcsncpy(t_, q0 + 1, k_);
                    t_[k_] = 0;
                    zb.cx = tw(FC, t_);
                    zc.cx = tw(FC, rest);
                }
                text(FC, cdm, tx0, ry, txMax - tx0, S(19), rest, TV | TE);
                int px = tx0 + za.cx, pw = zb.cx;
                if (px + pw > txMax) pw = txMax - px;
                if (pw > 0) {
                    fillR(px - S(1), ry + S(2), (px + pw + S(1)) - (px - S(1)), (ry + S(17)) - (ry + S(2)),
                          hv ? mixC(pn, xc, 24) : mixC(pn, xc, 10));
                    wchar_t pb[MAX_PATH];
                    wcsncpy(pb, q0 + 1, lb);
                    pb[lb] = 0;
                    text(FC, xc, px, ry, pw, S(19), pb, TV | TE);
                    line(px, ry + S(16), px + pw, ry + S(16), xc, LS_SOLID, hv ? S(2) : 1);
                    rset(&r->xr, px - S(1), ry + S(2) - y0, px + pw + S(1), ry + S(17) - y0);
                }
                int ex = tx0 + zc.cx + S(6), ya = ry + S(10);
                if (ex > txMax) ex = txMax;
                line(ex, ya, n->x + n->w + S(14), ya, xc, LS_DASH, 1);
                arrowHead(n->x + n->w + S(18), ya, 2, xc);
            } else text(FC, cdm, tx0, ry, txMax - tx0, S(19), rest, TV | TE);
            ry += S(19);
        }
        /* goTo 화살표: 카드 오른쪽 안에서 돌아 대상 줄로 (여럿이면 한 칸씩 안으로) · 오른쪽 바깥은 부르기 줄 자리 */
        int ry0 = y + S(28) + (n->sig[0] ? S(18) : 0) + S(4), lane = 0;
        for (int k = 0; k < n->nrow; k++) {
            Row *r = &R[n->row0 + k];
            if (r->kind != 1 || r->tgt < 0) continue;
            Col gc = dim ? mixC(bg, C(JDH_C_ACCENT), 40) : C(JDH_C_ACCENT);
            int xr = n->x + n->w - S(7) - lane * S(5), xs = n->x + n->w - S(8) - gres, ya = ry0 + k * S(19) + S(9),
                yb = ry0 + r->tgt * S(19) + S(9), pw = S(1) < 1 ? 1 : S(1);
            line(xs, ya, xr, ya, gc, LS_SOLID, pw);
            line(xr, ya, xr, yb, gc, LS_SOLID, pw);
            line(xr, yb, xs + S(5), yb, gc, LS_SOLID, pw);
            arrowHead(xs, yb, 1, gc);
            if (lane < 4) lane++;
        }
    }
    focDim(y0);
    codeEdges(W, y0, 1);
}

static void drawProject(int W) {
    Col bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM), ln = C(JDH_C_LINE);
    int y0 = -TOP;
    drawGroups();
    /* 연결 먼저 (상자 밑으로) — 사방 배치: 상자 테두리에서 테두리로 곧게 · 끝에 화살 */
    projEdges(y0, 0);
    int heads[2] = {0, 0};
    for (int i = 0; i < NN; i++) { /* 칸 머리: 그 칸의 첫 상자 (가장 위 · 왼쪽) 위에 */
        Node *n = &N[i];
        if (n->depth >= 0 || n->y < -1000) continue;
        int s2 = n->depth == -2 ? 0 : 1;
        if (!heads[s2] || n->y < N[heads[s2] - 1].y) heads[s2] = i + 1;
    }
    for (int s2 = 0; s2 < 2; s2++)
        if (heads[s2]) {
            int y = N[heads[s2] - 1].y + y0;
            const wchar_t *t = s2 ? T(L"LONE") : T(L"LIBS");

            struct {
                int cx;
            } z = {tw(FS, t)};

            text(FS, dm, S(12), y - S(24), W, S(18), t, TV);
            line(S(20) + z.cx, y - S(15), W - S(12), y - S(15), ln, LS_SOLID, 1);
        }
    for (int i = 0; i < NN; i++) {
        Node *n = &N[i];
        int y = n->y + y0;
        if (n->y < -50000 || y > VIS1 || y + n->h < VIS0) continue;
        int hov = HOV == i || FIND == i, mn = i == MAINN, rel = REL[i], dim = HLON && !HLN[i], hl = HLON && HLN[i];
        Col ntx = dim ? mixC(bg, tx, 35) : tx, ndm = dim ? mixC(bg, dm, 40) : dm;
        box(n->x, y, n->w, n->h,
            hov || rel || hl ? mixC(pn, C(JDH_C_ACCENT),
                                    hov                      ? 12
                                    : hl == 2 || HLN[i] == 2 ? 22
                                                             : 9)
            : dim            ? mixC(bg, pn, 50)
                             : pn,
            hov || mn || rel || hl ? C(JDH_C_ACCENT) : ln, S(6));
        int lang = langOf(n->name);
        Col tc = lang == 0   ? (wcsstr(n->name, L".jbl") ? C(JDH_C_TYPE) : C(JDH_C_KEYWORD))
                 : lang == 2 ? C(JDH_C_STRING)
                             : C(JDH_C_NUMBER);
        if (dim) tc = mixC(bg, tc, 35);
        { fillR(n->x + 1, y + S(8), (n->x + S(4)) - (n->x + 1), (y + n->h - S(8)) - (y + S(8)), tc); }
        text(FB, ntx, n->x + S(12), y + S(6), n->w - S(18), S(20), n->name, TV | TE);
        wchar_t us[24] = L"";
        if (n->nuse && O_LIB) swprintf(us, 24, L"  Use %d", n->nuse);
        wchar_t info[200];
        swprintf(info, 200, T(L"INFO"), n->sig[0] ? n->sig : L"", n->sig[0] ? L"  " : L"", n->nlines, us,
                 mn ? L"  main" : L"");
        text(FS, ndm, n->x + S(12), y + S(26), n->w - S(18), S(18), info, TV | TE);
    }
    focDim(y0);
    projEdges(y0, 1);
}

static void drawOpt(int W, int Hh);

static void paintView(JdhCanvas *cv, int W, int Hh) {
    CV = cv;
    DZ = 1;
    DOX = DOY = 0;
    Col bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM), ln = C(JDH_C_LINE);
    fillR(0, 0, W, Hh, bg);
    int barH = S(64);
    /* 그림 (머리 줄 밑) — 확대 · 축소 · 좌우 이동은 변환으로 (그리는 코드는 그림 좌표 그대로) */
    H->cvClip(CV, 0, barH, W, Hh - barH);
    if (NOTE[0] && !NN) {
        DOY = barH;
        text(FN, dm, S(16), S(16), W - S(32), S(80), NOTE, TWB);
        DOY = 0;
    } else {
        int st = TOP;
        DZ = Z;
        DOX = -LEFT;
        DOY = barH - st;
        VIS0 = st / Z - S(20);
        VIS1 = (st + Hh) / Z + S(20);
        TOP = 0;
        if (MODE == 0) drawCode(LAYW);
        else drawProject(CONTW);
        TOP = st;
        DZ = 1;
        DOX = DOY = 0;
    }
    H->cvClip(CV, 0, 0, -1, -1);
    { /* 스크롤 막대 (그림이 넘칠 때만) — 홈을 누르면 그 자리로 · 손잡이를 끌기 */
        RECT tr, th;
        if (sbRects(&tr, &th)) {
            fillR(tr.left, tr.top, tr.right - tr.left, tr.bottom - tr.top, mixC(bg, pn, 50));
            box(th.left + S(2), th.top, th.right - th.left - S(4), th.bottom - th.top,
                SBDRAG >= 0 ? dm : mixC(bg, dm, 55), SBDRAG >= 0 ? dm : mixC(bg, dm, 55), S(6));
        }
        if (sbRectsH(&tr, &th)) {
            fillR(tr.left, tr.top, tr.right - tr.left, tr.bottom - tr.top, mixC(bg, pn, 50));
            box(th.left, th.top + S(2), th.right - th.left, th.bottom - th.top - S(4),
                SBDRAGH >= 0 ? dm : mixC(bg, dm, 55), SBDRAGH >= 0 ? dm : mixC(bg, dm, 55), S(6));
        }
    }
    /* 머리 줄: 「코드 | 프로젝트」 + 파일 이름 · 셈 */
    fillR(0, 0, W, barH, pn);
    line(0, barH - 1, W, barH - 1, ln, LS_SOLID, 1);
    int sx = S(10), sw = S(76), sy = S(8), sh = S(24);
    box(sx, sy, sw * 2, sh, bg, ln, S(5));
    box(sx + MODE * sw + S(2), sy + S(2), sw - S(4), sh - S(4), C(JDH_C_ACCENT2), C(JDH_C_ACCENT2), S(4));
    text(FN, MODE == 0 ? tx : dm, sx, sy, sw, sh, T(L"TAB_CODE"), TC | TV);
    text(FN, MODE == 1 ? tx : dm, sx + sw, sy, sw, sh, T(L"TAB_PROJECT"), TC | TV);
    int srchL;
    { /* 오른쪽 구석 「표시」: 검색 · 숨기기 칸 (걸러 낸 것이 있으면 강조색) */
        const wchar_t *vt = T(L"VIEW");
        int bw = tw(FN, vt) + S(20), act = FILTER[0] || NHID[MODE] || HLON || FOC[MODE][0];
        rset(&OPTBTN, W - S(10) - bw, sy, W - S(10), sy + sh);
        box(OPTBTN.left, sy, bw, sh, act || OPTON ? mixC(pn, C(JDH_C_ACCENT), 18) : bg,
            act || OPTON ? C(JDH_C_ACCENT) : ln, S(5));
        text(FN, act ? tx : dm, OPTBTN.left, sy, bw, sh, vt, TC | TV);
        /* 확대 배율 · 누르면 100% + main 으로 */
        wchar_t zt[16];
        swprintf(zt, 16, L"%d%%", (int)(Z * 100 + 0.5f));
        int zw = S(50);
        rset(&ZBTN, OPTBTN.left - S(6) - zw, sy, OPTBTN.left - S(6), sy + sh);
        box(ZBTN.left, sy, zw, sh, bg, ln, S(5));
        text(FS, Z != 1.0f ? tx : dm, ZBTN.left, sy, zw, sh, zt, TC | TV);
        /* 검색 칸 = 「100%」 왼쪽 (좁으면 줄이고 · 너무 좁으면 숨김) · 누르면 입력 상자 · 같은 글로 다시 = 다음 */
        int r0 = ZBTN.left - S(6), l0 = sx + sw * 2 + S(10), ww = r0 - l0;
        if (ww > S(170)) ww = S(170);
        if (ww >= S(70)) {
            rset(&SRCHR, r0 - ww, sy, r0, sy + sh);
            box(r0 - ww, sy, ww, sh, bg, FIND >= 0 ? C(JDH_C_ACCENT) : ln, S(5));
            text(FS, SQ[0] ? tx : dm, r0 - ww + S(8), sy, ww - S(14), sh, SQ[0] ? SQ : T(L"FIND"), TV | TE);
            srchL = r0 - ww;
        } else {
            rset(&SRCHR, 0, 0, 0, 0);
            srchL = r0;
        }
    }
    {
        wchar_t hd[260];
        wcsncpy(hd, HEAD, 259);
        hd[259] = 0;
        if (NALL > NN) {
            wchar_t f[80];
            swprintf(f, 80, T(L"SHOWN"), NN, NALL);
            f[79] = 0;
            wcsncat(hd, f, 259 - wcslen(hd));
        }
        text(FS, dm, S(12), S(36), W - S(24), S(22), hd, TV | TE);
    }
    if (MODE == 1 && NN) { /* 선 모양 = 연결 종류 (작게) */
        int lx = sx + sw * 2 + S(12);
        if (lx + S(190) < srchL - S(8)) {
            line(lx, sy + sh / 2, lx + S(14), sy + sh / 2, mixC(bg, C(JDH_C_STRING), 70), LS_SOLID, 2);
            text(FS, dm, lx + S(18), sy, S(30), sh, T(L"LEG_VAR"), TV);
            line(lx + S(52), sy + sh / 2, lx + S(66), sy + sh / 2, mixC(bg, dm, 60), LS_DASH, 1);
            text(FS, dm, lx + S(70), sy, S(44), sh, L"setup", TV);
            line(lx + S(112), sy + sh / 2, lx + S(126), sy + sh / 2, mixC(bg, dm, 60), LS_DOT, 1);
            text(FS, dm, lx + S(130), sy, S(60), sh, L"import", TV);
        }
    }
    if (NOTE[0] && NN) text(FS, dm, S(12), Hh - S(22), W - S(24), S(20), NOTE, TV | TE);
    if (OPTON) drawOpt(W, Hh);
}
