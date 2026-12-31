/* p04_draw.c — API: 그리기 (cv*)
 * jbdev_plug.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 그리기 더 · 타이머 · 메뉴 · 입력 · 클립보드 (OS 공통) */
static void cvClipTo(JdhCanvas *cv, int x, int y, int w, int h) { /* 그 cv 안으로만 */
    int x0 = cv->x, y0 = cv->y, x1 = cv->x + cv->w, y1 = cv->y + cv->h;
    if (w >= 0) {
        if (cv->x + x > x0) x0 = cv->x + x;
        if (cv->y + y > y0) y0 = cv->y + y;
        if (cv->x + x + w < x1) x1 = cv->x + x + w;
        if (cv->y + y + h < y1) y1 = cv->y + y + h;
    }
    clip(x0, y0, x1 - x0 < 0 ? 0 : x1 - x0, y1 - y0 < 0 ? 0 : y1 - y0);
}

static void polyFill(const int *xy, int n, uint32_t c) { /* 짝수-홀수 규칙 · 줄마다 */
    int ymin = 1 << 30, ymax = -(1 << 30);
    for (int i = 0; i < n; i++) {
        if (xy[2 * i + 1] < ymin) ymin = xy[2 * i + 1];
        if (xy[2 * i + 1] > ymax) ymax = xy[2 * i + 1];
    }
    if (ymin < CLY0) ymin = CLY0;
    if (ymax >= CLY1) ymax = CLY1 - 1;
    for (int y = ymin; y <= ymax; y++) {
        double yc = y + 0.5, xs[512];
        int k = 0;
        for (int i = 0; i < n && k < 510; i++) {
            double ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * ((i + 1) % n)], by = xy[2 * ((i + 1) % n) + 1];
            if ((ay <= yc && by > yc) || (by <= yc && ay > yc)) xs[k++] = ax + (yc - ay) * (bx - ax) / (by - ay);
        }
        for (int a = 1; a < k; a++) {
            double v = xs[a];
            int b = a - 1;
            while (b >= 0 && xs[b] > v) {
                xs[b + 1] = xs[b];
                b--;
            }
            xs[b + 1] = v;
        }
        for (int a = 0; a + 1 < k; a += 2) {
            int x0 = (int)(xs[a] + 0.5), x1 = (int)(xs[a + 1] + 0.5);
            if (x1 > x0) fill(x0, y, x1 - x0, 1, c);
        }
    }
}

static void phCvPoly(JdhCanvas *cv, const int *xy, int n, JdhColor f, JdhColor e) {
    if (!cv || !xy || n < 2) return;
    if (n > 256) n = 256;
    int p[512];
    for (int i = 0; i < n; i++) {
        p[2 * i] = cv->x + xy[2 * i];
        p[2 * i + 1] = cv->y + xy[2 * i + 1];
    }
    if (n >= 3 && f != JDH_NOCOLOR) polyFill(p, n, crPx(f));
    if (e != JDH_NOCOLOR)
        for (int i = 0; i < (n == 2 ? 1 : n); i++)
            line(p[2 * i], p[2 * i + 1], p[2 * ((i + 1) % n)], p[2 * ((i + 1) % n) + 1], 1, crPx(e));
}

static void ellFill(int x, int y, int w, int h, uint32_t c) {
    if (w <= 0 || h <= 0) return;
    double rx = w / 2.0, ry = h / 2.0, cx = x + rx, cy = y + ry;
    for (int j = 0; j < h; j++) {
        double dy = (y + j + 0.5 - cy) / ry, d = 1 - dy * dy;
        if (d < 0) continue;
        double hw = rx * __builtin_sqrt(d);
        int x0 = (int)(cx - hw + 0.5), x1 = (int)(cx + hw + 0.5);
        if (x1 > x0) fill(x0, y + j, x1 - x0, 1, c);
    }
}

static void phCvEllipse(JdhCanvas *cv, int x, int y, int w, int h, JdhColor f, JdhColor e) {
    if (!cv) return;
    x += cv->x;
    y += cv->y;
    if (f != JDH_NOCOLOR) ellFill(x, y, w, h, crPx(f));
    if (e != JDH_NOCOLOR && w > 0 && h > 0) { /* 테두리만 (안은 그대로) — 48 각 꺾은선 */
        double rx = (w - 1) / 2.0, ry = (h - 1) / 2.0, cx = x + rx, cy = y + ry;
        int px = (int)(cx + rx + .5), py = (int)(cy + .5);
        for (int i = 1; i <= 48; i++) {
            double a = i * 2 * M_PI / 48;
            int qx = (int)(cx + rx * cos(a) + .5), qy = (int)(cy + ry * sin(a) + .5);
            line(px, py, qx, qy, 1, crPx(e));
            px = qx;
            py = qy;
        }
    }
}

static void phCvRound(JdhCanvas *cv, int x, int y, int w, int h, int r, JdhColor f, JdhColor e) {
    if (!cv || w <= 0 || h <= 0) return;
    x += cv->x;
    y += cv->y;
    if (e != JDH_NOCOLOR && f != JDH_NOCOLOR) {
        roundRect(x, y, w, h, r, crPx(e));
        roundRect(x + 1, y + 1, w - 2, h - 2, r > 0 ? r - 1 : 0, crPx(f));
    } else if (f != JDH_NOCOLOR) roundRect(x, y, w, h, r, crPx(f));
    else if (e != JDH_NOCOLOR) { /* 테두리만: 곧은 변 + 모서리 꺾은선 */ uint32_t c = crPx(e);
        if (r * 2 > w) r = w / 2;
        if (r * 2 > h) r = h / 2;
        fill(x + r, y, w - 2 * r, 1, c);
        fill(x + r, y + h - 1, w - 2 * r, 1, c);
        fill(x, y + r, 1, h - 2 * r, c);
        fill(x + w - 1, y + r, 1, h - 2 * r, c);
        for (int q = 0; q < 4 && r > 0; q++) {
            double cx = q & 1 ? x + w - 1 - r : x + r, cy = q & 2 ? y + h - 1 - r : y + r,
                   a0 = (q == 0   ? 2
                         : q == 1 ? 3
                         : q == 2 ? 1
                                  : 0) *
                        M_PI / 2;
            int px = (int)(cx + r * cos(a0) + .5), py = (int)(cy + r * sin(a0) + .5);
            for (int i = 1; i <= 6; i++) {
                double a = a0 + i * (M_PI / 2) / 6;
                int qx = (int)(cx + r * cos(a) + .5), qy = (int)(cy + r * sin(a) + .5);
                line(px, py, qx, qy, 1, c);
                px = qx;
                py = qy;
            }
        }
    }
}

static void phCvAlpha(JdhCanvas *cv, int x, int y, int w, int h, JdhColor col, int a) {
    if (!cv || a <= 0) return;
    if (a > 255) a = 255;
    uint32_t c = crPx(col);
    int x0 = cv->x + x, y0 = cv->y + y, x1 = x0 + w, y1 = y0 + h;
    if (x0 < CLX0) x0 = CLX0;
    if (y0 < CLY0) y0 = CLY0;
    if (x1 > CLX1) x1 = CLX1;
    if (y1 > CLY1) y1 = CLY1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    for (int j = y0; j < y1; j++) {
        uint32_t *p = fb + (size_t)j * W;
        for (int i = x0; i < x1; i++) p[i] = mix(p[i], c, a);
    }
}

static void phCvLineT(JdhCanvas *cv, int x0, int y0, int x1, int y1, int wd, JdhColor c) {
    if (!cv) return;
    line(cv->x + x0, cv->y + y0, cv->x + x1, cv->y + y1, wd < 1 ? 1 : wd, crPx(c));
}

static void phCvClip(JdhCanvas *cv, int x, int y, int w, int h) {
    if (cv) cvClipTo(cv, x, y, w, h);
}

/* 가까운 점으로 늘림 */
static void phCvImage(JdhCanvas *cv, int x, int y, int w, int h, const uint32_t *px, int pw, int ph) {
    if (!cv || !px || pw <= 0 || ph <= 0 || w <= 0 || h <= 0) return;
    int X0 = cv->x + x, Y0 = cv->y + y;
    for (int j = 0; j < h; j++) {
        int yy = Y0 + j;
        if (yy < CLY0 || yy >= CLY1 || yy < 0 || yy >= H) continue;
        const uint32_t *row = px + (size_t)(j * ph / h) * pw;
        uint32_t *d = fb + (size_t)yy * W;
        for (int i = 0; i < w; i++) {
            int xx = X0 + i;
            if (xx < CLX0 || xx >= CLX1 || xx < 0 || xx >= W) continue;
            d[xx] = row[i * pw / w] & 0xFFFFFF;
        }
    }
}

static int phCvScale(void) { return 100; }

typedef struct {
    int ms;
    double next;
    JdhCmdFn fn;
    void *ud;
} LTm;

static LTm LTM[32];
static int NLTM;

static int uTimerL(int ms, JdhCmdFn fn, void *ud) {
    if (!fn) return 0;
    int k = -1;
    for (int i = 0; i < NLTM; i++)
        if (!LTM[i].fn) k = i;
    if (k < 0) {
        if (NLTM >= 32) return 0;
        k = NLTM++;
    }
    LTM[k] = (LTm){ms < 10 ? 10 : ms, nowMs() + (ms < 10 ? 10 : ms), fn, ud};
    return k + 1;
}

static void uTimerStopL(int id) {
    if (id >= 1 && id <= NLTM) LTM[id - 1].fn = NULL;
}

static double plTimerLeft(void) {
    double m = 1e9, t = nowMs();
    for (int i = 0; i < NLTM; i++)
        if (LTM[i].fn && LTM[i].next - t < m) m = LTM[i].next - t;
    return m < 0 ? 0 : m;
}

static void plTimerRun(void) {
    double t = nowMs();
    for (int i = 0; i < NLTM; i++)
        if (LTM[i].fn && t >= LTM[i].next) {
            LTM[i].next = t + LTM[i].ms;
            CVBUSY = 0;
            LTM[i].fn(LTM[i].ud);
        }
    if (CVPEND) {
        CVPEND = 0;
        paintAll();
    }
}
