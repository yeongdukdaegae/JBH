/* 표 (dis.setGraph) — 사각형 오브젝트 (o->tbl) 를 칸으로 나눈 것
 *   o->color = 칸 바탕색 · 줄 색 · 강조 칸 색 · 칸 글은 Tbl 에 · 그리기는 render (r01 tblDraw)
 *   칸 번호는 1 부터 · 가로 = 왼쪽부터 · 세로 = 위부터 · 강조 [x, 0] = 그 열 전체 · [0, y] = 그 줄 전체 · [0, 0] = 없음 */
#define TBL_MAX TBL_MAXR

static void tblFree(Obj *o) { /* 오브젝트를 놓을 때 (gfx_reap) */
    Tbl *t = o->tbl;
    if (!t) return;
    rd_tbl_free(t);
    for (int i = 0; i < t->gx * t->gy; i++) free(t->txt[i]);
    free(t->txt);
    free(t->rx);
    free(t);
    o->tbl = NULL;
}

static Tbl *tblDup(const Tbl *s) { /* dis.cloneObj */
    if (!s) return NULL;
    Tbl *t = jb_calloc(sizeof(Tbl));
    *t = *s;
    t->tic = NULL;
    t->ntic = 0;
    t->rx = s->nrx ? jb_alloc(sizeof(double) * s->nrx) : NULL;
    if (s->nrx) memcpy(t->rx, s->rx, sizeof(double) * s->nrx);
    t->txt = jb_calloc(sizeof(char *) * (s->gx * s->gy > 0 ? s->gx * s->gy : 1));
    for (int i = 0; i < s->gx * s->gy; i++) t->txt[i] = s->txt[i] ? jb_strdup(s->txt[i]) : NULL;
    return t;
}

static void tblGrid(Node *a, Env *env, int *gx, int *gy) {
    double g[2];
    mat12(a, env, g);
    if (!(g[0] >= 1 && g[0] <= TBL_MAX && g[0] == floor(g[0]) && g[1] >= 1 && g[1] <= TBL_MAX && g[1] == floor(g[1]))) {
        char *s = fmt_any(v_num(g[0])), *s2 = fmt_any(v_num(g[1]));
        RT(a, "칸 수 [가로, 세로] 는 1 ~ %d 의 정수입니다 (받은 값: [%s, %s])", TBL_MAX, s, s2);
    }
    *gx = (int)g[0];
    *gy = (int)g[1];
}

static void tblResize(Tbl *t, int gx, int gy) { /* 칸 수가 바뀌면 남는 칸의 글은 그대로 */
    if (t->gx == gx && t->gy == gy && t->txt) return;
    char **nt = jb_calloc(sizeof(char *) * gx * gy);
    for (int y = 0; y < t->gy; y++)
        for (int x = 0; x < t->gx; x++) {
            char *s = t->txt ? t->txt[y * t->gx + x] : NULL;
            if (x < gx && y < gy) nt[y * gx + x] = s;
            else free(s);
        }
    free(t->txt);
    t->txt = nt;
    t->gx = gx;
    t->gy = gy;
    rd_tbl_free(t);
    if (t->nrx && t->nrx != gx) {
        free(t->rx);
        t->rx = NULL;
        t->nrx = 0;
    } /* 비율 길이가 맞지 않으면 같은 너비로 */
}

static void tblRatio(Tbl *t, Node *a, Env *env) {
    double r[TBL_MAX];
    int n = numsArg(a, env, r, TBL_MAX);
    if (n == 0) {
        free(t->rx);
        t->rx = NULL;
        t->nrx = 0;
        return;
    } /* [] = 같은 너비 */
    if (n != t->gx) RT(a, "칸 너비 비율은 가로 칸 수만큼 씁니다 (가로 %d칸 · 받은 값 %d개)", t->gx, n);
    for (int i = 0; i < n; i++)
        if (!(r[i] > 0) || !isfinite(r[i])) {
            char *s = fmt_any(v_num(r[i]));
            RT(a, "칸 너비 비율은 0 보다 커야 합니다 (%d번째 · 받은 값: %s)", i + 1, s);
        }
    free(t->rx);
    t->rx = jb_alloc(sizeof(double) * n);
    memcpy(t->rx, r, sizeof(double) * n);
    t->nrx = n;
}

static void tblHl(Tbl *t, Node *a, Env *env) {
    double h[2];
    mat12(a, env, h);
    if (!(h[0] >= 0 && h[0] <= t->gx && h[0] == floor(h[0]) && h[1] >= 0 && h[1] <= t->gy && h[1] == floor(h[1]))) {
        char *s = fmt_any(v_num(h[0])), *s2 = fmt_any(v_num(h[1]));
        RT(a,
           "강조 칸 [가로, 세로] 는 0 ~ 칸 수의 정수입니다 (%d × %d 칸 · 0 = 그 줄 · 열 전체 · [0, 0] = 없음 · 받은 값: [%s, %s])",
           t->gx, t->gy, s, s2);
    }
    t->hx = (int)h[0];
    t->hy = (int)h[1];
}

static double tblLine(Node *a, Env *env) {
    double v = numArg(a, env);
    if (!(v >= 0) || !isfinite(v)) {
        char *s = fmt_any(v_num(v));
        RT(a, "줄 굵기는 0 이상입니다 (0 = 줄 없음 · 받은 값: %s)", s);
    }
    return v;
}

static Tbl *tblOf(Node *c, Env *env, Obj **op) {
    Obj *o = objOf(idArg(c, 0, env), c);
    if (!o->tbl) RT(c->args.v[0], "'%s' 은(는) 표가 아닙니다 (먼저 dis.setGraph(…, \"%s\", …);)", o->id, o->id);
    if (op) *op = o;
    return o->tbl;
}

static int tblCall(Node *c, Env *env) { /* 표 명령이 아니면 -1 */
    const char *n = c->name;
    if (IS("setGraph")) { /* ([x, y], [가로, 세로], "id", [칸 가로, 칸 세로], (칸 너비 비율), 줄 굵기, [강조 x, y], #줄, #칸, #강조 칸) — 값 4 · 5 · 9 · 10개 */
        needObj(c);
        const char *id = idArg(c, 2, env);
        if (!*id) RT(c->args.v[2], "표 id 가 비어 있습니다");
        int na = c->args.n, hr = na == 5 || na == 10, k = 4 + hr;
        double pos[2], sc[2];
        mat12(c->args.v[0], env, pos);
        mat12(c->args.v[1], env, sc);
        if (!(sc[0] > 0) || !(sc[1] > 0)) RT(c->args.v[1], "표 크기 [가로, 세로] 는 0 보다 커야 합니다");
        int gx, gy;
        tblGrid(c->args.v[3], env, &gx, &gy);
        Obj *old = obj_get(id);
        Tbl *t;
        Obj *o;
        if (old && old->tbl && live(old)) {
            o = old;
            t = old->tbl;
        } /* 같은 표 — 칸 글은 그대로 */
        else {
            o = obj_new(id, OK_RECT);
            strcpy(o->color, "#1e1e1e");
            t = jb_calloc(sizeof(Tbl));
            t->line = 2;
            strcpy(t->gcol, "#8a8a8a");
            strcpy(t->hcol, "#3a7bd5");
            o->tbl = t;
        }
        o->pos[0] = pos[0];
        o->pos[1] = pos[1];
        o->scale[0] = sc[0];
        o->scale[1] = sc[1];
        tblResize(t, gx, gy);
        if (hr) tblRatio(t, c->args.v[4], env);
        if (na >= 9) {
            t->line = tblLine(c->args.v[k], env);
            tblHl(t, c->args.v[k + 1], env);
            colorArg(c->args.v[k + 2], env, t->gcol);
            colorArg(c->args.v[k + 3], env, o->color);
            colorArg(c->args.v[k + 4], env, t->hcol);
        }
        if (t->hx > gx) t->hx = 0;
        if (t->hy > gy) t->hy = 0;
        if (o != old) {
            keepRel(old, o);
            camName(id, c);
            obj_set(o);
            redraw();
            if (!old) born(o, c);
        } else redraw();
        return S_OK;
    }
    if (IS("setGraphGrid")) {
        Obj *o;
        Tbl *t = tblOf(c, env, &o);
        int gx, gy;
        tblGrid(c->args.v[1], env, &gx, &gy);
        tblResize(t, gx, gy);
        if (t->hx > gx) t->hx = 0;
        if (t->hy > gy) t->hy = 0;
        redraw();
        return S_OK;
    }
    if (IS("setGraphRatio")) {
        Tbl *t = tblOf(c, env, NULL);
        tblRatio(t, c->args.v[1], env);
        redraw();
        return S_OK;
    }
    if (IS("setGraphLine")) {
        Tbl *t = tblOf(c, env, NULL);
        t->line = tblLine(c->args.v[1], env);
        redraw();
        return S_OK;
    }
    if (IS("setGraphHighlight")) {
        Tbl *t = tblOf(c, env, NULL);
        tblHl(t, c->args.v[1], env);
        redraw();
        return S_OK;
    }
    if (IS("setGraphColor")) {
        Obj *o;
        Tbl *t = tblOf(c, env, &o);
        colorArg(c->args.v[1], env, t->gcol);
        colorArg(c->args.v[2], env, o->color);
        colorArg(c->args.v[3], env, t->hcol);
        redraw();
        return S_OK;
    }
    if (IS("setGraphText")) { /* ("id", [가로, 세로], "글") — 칸 글 ("" = 지움) */
        Tbl *t = tblOf(c, env, NULL);
        double p[2];
        mat12(c->args.v[1], env, p);
        if (!(p[0] >= 1 && p[0] <= t->gx && p[0] == floor(p[0]) && p[1] >= 1 && p[1] <= t->gy && p[1] == floor(p[1]))) {
            char *s = fmt_any(v_num(p[0])), *s2 = fmt_any(v_num(p[1]));
            RT(c->args.v[1], "칸 [가로, 세로] 는 1 ~ 칸 수의 정수입니다 (%d × %d 칸 · 받은 값: [%s, %s])", t->gx, t->gy,
               s, s2);
        }
        char *s = strArg(c->args.v[2], env);
        int i = ((int)p[1] - 1) * t->gx + (int)p[0] - 1;
        if (t->txt[i] && !strcmp(t->txt[i], s)) {
            free(s);
            return S_OK;
        }
        free(t->txt[i]);
        t->txt[i] = *s ? s : (free(s), NULL);
        redraw();
        return S_OK;
    }
    if (IS("setGphCont")) { /* ("id", 행렬 또는 [[…], …], ([시작 칸 x, y])) — 칸 수는 그대로 · 행렬 [1, 1] 이 시작 칸 (기본 [1, 1] = 왼쪽 위) · 넘치면 오류 · 숫자는 print 처럼 글로 */
        Tbl *t = tblOf(c, env, NULL);
        int sx = 1, sy = 1;
        if (c->args.n >= 3) {
            double p[2];
            mat12(c->args.v[2], env, p);
            if (!(p[0] >= 1 && p[0] <= t->gx && p[0] == floor(p[0]) && p[1] >= 1 && p[1] <= t->gy &&
                  p[1] == floor(p[1]))) {
                char *s = fmt_any(v_num(p[0])), *s2 = fmt_any(v_num(p[1]));
                RT(c->args.v[2], "시작 칸 [가로, 세로] 는 1 ~ 칸 수의 정수입니다 (%d × %d 칸 · 받은 값: [%s, %s])",
                   t->gx, t->gy, s, s2);
            }
            sx = (int)p[0];
            sy = (int)p[1];
        }
        Value v = ev(c->args.v[1], env);
        int r = 0, w = 0;
        if (v.k == V_MAT) {
            r = v.u.m->r;
            w = v.u.m->c;
        } else if (v.k == V_LIST && v.u.l->n > 0) {
            r = v.u.l->n;
            for (int y = 0; y < r; y++) {
                Value *it = &v.u.l->items[y];
                if (it->k != V_LIST) {
                    v_free(&v);
                    RT(c->args.v[1], "표 내용은 행렬이나 줄 목록 [[…], […]] 입니다 (%d번째 줄이 목록이 아님)", y + 1);
                }
                if (it->u.l->n > w) w = it->u.l->n;
            }
        } else {
            char *k = kind_txt(v);
            v_free(&v);
            RT(c->args.v[1], "표 내용은 행렬이나 줄 목록 [[…], […]] 입니다 (받은 값: %s)", k);
        }
        if (w < 1) {
            v_free(&v);
            RT(c->args.v[1], "표 내용이 비어 있습니다");
        }
        if (sx + w - 1 > t->gx || sy + r - 1 > t->gy) {
            v_free(&v);
            RT(c->args.v[1],
               "표 내용이 표보다 큽니다 (%d 줄 × %d 열 · 시작 칸 [%d, %d] 부터 남은 칸 %d 줄 × %d 열 · 표 %d × %d 칸)",
               r, w, sx, sy, t->gy - sy + 1, t->gx - sx + 1, t->gx, t->gy);
        }
        for (int y = 0; y < r; y++)
            for (int x = 0; x < w; x++) {
                char *s;
                if (v.k == V_MAT) s = fmt_any(v_num(v.u.m->d[y * w + x]));
                else {
                    List *L = v.u.l->items[y].u.l;
                    s = x < L->n ? fmt_any(L->items[x]) : jb_strdup("");
                }
                int i = (sy - 1 + y) * t->gx + (sx - 1 + x);
                free(t->txt[i]);
                t->txt[i] = *s ? s : (free(s), NULL);
            }
        v_free(&v);
        rd_tbl_free(t);
        redraw();
        return S_OK;
    }
    return -1;
}
