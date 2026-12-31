/* g01b_move.c — 색 · 부모와 자식 · 움직임 · 그림 바꾸기
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- 공통 ---------- */
static const char *NOOBJ = "오브젝트 기능이 꺼져 있습니다 — 먼저 dis.setupObject(); 를 실행하세요";
static const char *NOSCENE = "장면 기능이 꺼져 있습니다 — 먼저 can.setUpScene(); 을 실행하세요";

static Obj *objOf(const char *id, Node *n) {
    if (!objOn) RT(n, "%s", NOOBJ);
    if (id[0] == '&' && !id[1]) {
        if (!C.selfNow)
            RT(n, "\"&\" 는 후킹된 클래스 (jaw.hookClass) 나 귀속된 run 안에서만 붙은 오브젝트를 가리킵니다");
        id = C.selfNow;
    } /* "&" = 붙은 오브젝트 */
    if (!*id && C.selfNow) id = C.selfNow;
    Obj *o = obj_get(jb_in(id));
    if (!o) RT(n, "오브젝트 '%s' 이(가) 없습니다 (dis.setObject 로 먼저 만드세요)", id);
    return o;
}

static void parseColor(Value v, Node *n, char out[8]) {
    if (v.k == V_STR && jb_hex_ok(v.u.s)) {
        const char *h = v.u.s[0] == '#' ? v.u.s + 1 : v.u.s;
        if (strlen(h) == 3) snprintf(out, 8, "#%c%c%c%c%c%c", h[0], h[0], h[1], h[1], h[2], h[2]);
        else snprintf(out, 8, "#%s", h);
        return;
    }
    if (v.k == V_NUM) {
        char raw[40];
        if (n && n->k == N_NUM && !n->isFloat) snprintf(raw, sizeof raw, "%s", n->raw);
        else {
            char *s = fmt_any(v);
            snprintf(raw, sizeof raw, "%s", s);
            free(s);
        }
        size_t L = strlen(raw);
        int dig = 1;
        for (size_t i = 0; i < L; i++)
            if (!isdigit((unsigned char)raw[i])) dig = 0;
        if (dig && (L == 3 || L == 6)) {
            if (L == 3) snprintf(out, 8, "#%c%c%c%c%c%c", raw[0], raw[0], raw[1], raw[1], raw[2], raw[2]);
            else snprintf(out, 8, "#%s", raw);
            return;
        }
        RT(n, "색은 헥스코드여야 합니다 (예: \"#ff8800\" 또는 114514) — 받은 값: %s", raw);
    }
    if (v.k == V_STR) RT(n, "색은 헥스코드여야 합니다 (예: \"#ff8800\" 또는 114514) — 받은 값: \"%s\"", v.u.s);
    RT(n, "색은 헥스코드여야 합니다 (예: \"#ff8800\" 또는 114514)");
}

static void colorArg(Node *a, Env *env, char out[8]) {
    Value v = ev(a, env);
    if (a->chk == TY_STRING && v.k != V_STR) {
        char *k = kind_txt(v);
        RT(a, "리스트 항목이 문자열이 아닙니다 (값: %s)", k);
    }
    parseColor(v, a, out);
    v_free(&v);
}

static double textH(Obj *o) {
    int lines = 1;
    for (const char *p = o->text; p && *p; p++)
        if (*p == '\n') lines++;
    return fabs(o->scale[1]) * (1 + 1.2 * (lines - 1));
}

static double nudX(Obj *o) { return o->hasNud ? o->nud[0] * fabs(o->scale[0]) / 2 : 0; }

static double nudY(Obj *o) {
    return o->hasNud ? o->nud[1] * (o->kind == OK_TEXT ? textH(o) : fabs(o->scale[1])) / 2 : 0;
}

static double measure(const char *t, double size) {
    if (!strchr(t, '\n')) return rd_measure(t, size);
    double m = 0;
    const char *p = t;
    for (;;) {
        const char *e = strchr(p, '\n');
        char *l = jb_strndup(p, e ? (size_t)(e - p) : strlen(p));
        double w = rd_measure(l, size);
        free(l);
        if (w > m) m = w;
        if (!e) break;
        p = e + 1;
    }
    return m;
}

static void fitText(Obj *o) {
    if (o->kind != OK_TEXT) return;
    double size = fabs(o->scale[1]);
    if (!size) size = o->size;
    if (o->fitOk && o->fitT && !strcmp(o->fitT, o->text) && o->fitS == size && o->scale[0] == o->fitW) return;
    o->size = size;
    free(o->fitT);
    o->fitT = jb_strdup(o->text);
    o->fitS = size;
    o->fitW = o->scale[0] = measure(o->text, size);
    o->scale[1] = size;
    o->fitOk = 1;
}

void gfx_font_changed(void) { FOR_OBJ(o) if (o->kind == OK_TEXT) o->fitOk = 0; }

static int needRedraw;

static void redraw(void) { needRedraw = 1; }

/* ---------- 부모 · 자식 · 묶음 · 회전 ---------- */
static void shiftKids(const char *id, double dx, double dy, IdSet *seen) {
    IdSet *ks = setOf(&kids, id, 0), *fw = setOf(&links, id, 0);
    if ((!ks || !ks->n) && (!fw || !fw->n)) return;
    if (dx == 0 && dy == 0) return;
    IdSet local = {0};
    int mine = 0;
    if (!seen) {
        seen = &local;
        is_add(seen, id);
        mine = 1;
    }
    for (int pass = 0; pass < 2; pass++) {
        IdSet *S_ = pass ? fw : ks;
        if (!S_) continue;
        for (int i = 0; i < S_->n; i++) {
            const char *k = S_->v[i];
            if (is_has(seen, k)) continue;
            is_add(seen, k);
            Obj *c = obj_get(k);
            if (!c) continue;
            c->pos[0] += dx;
            c->pos[1] += dy;
            shiftKids(k, dx, dy, seen);
        }
    }
    if (mine) free(local.v);
}

static void unlinkAll(const char *id) {
    IdSet *L = setOf(&links, id, 0);
    if (!L) return;
    for (int i = 0; i < L->n; i++) {
        IdSet *o = setOf(&links, L->v[i], 0);
        if (o) {
            is_del(o, id);
            if (!o->n) hm_del(&links, L->v[i]);
        }
    }
    hm_del(&links, id);
}

static void movePos(Obj *o, double x, double y) {
    if (o->pln) plDirty = 1;
    double dx = x - o->pos[0], dy = y - o->pos[1];
    o->pos[0] = x;
    o->pos[1] = y;
    shiftKids(o->id, dx, dy, NULL);
}

static int isAncestor(const char *a, const char *b) {
    int n = 0;
    for (Obj *x = obj_get(b); x && x->parent && n < 1000; x = obj_get(x->parent), n++)
        if (x->parent == a) return 1;
    return 0;
}

static void rotGroup(Obj *o, double da) {
    if (!da) return;
    double px = o->pos[0], py = o->pos[1];
    IdSet *L0 = setOf(&links, o->id, 0);
    if (L0 && L0->n) {
        IdSet g = {0}, st = {0};
        is_add(&g, o->id);
        is_add(&st, o->id);
        while (st.n) {
            const char *x = st.v[--st.n];
            IdSet *L = setOf(&links, x, 0);
            if (L)
                for (int i = 0; i < L->n; i++)
                    if (!is_has(&g, L->v[i]) && obj_has(L->v[i])) {
                        is_add(&g, L->v[i]);
                        if (st.n == st.cap) {
                            st.cap = st.cap ? st.cap * 2 : 4;
                            st.v = jb_realloc(st.v, sizeof(char *) * st.cap);
                        }
                        st.v[st.n++] = L->v[i];
                    }
        }
        px = 0;
        py = 0;
        for (int i = 0; i < g.n; i++) {
            Obj *m = obj_get(g.v[i]);
            px += m->pos[0];
            py += m->pos[1];
        }
        px /= g.n;
        py /= g.n;
        free(g.v);
        free(st.v);
    }
    /* 회전축을 정한 오브젝트: 그 점을 축으로 (묶인 것 · 자식도 같이) — 기준점 (setObjNudge) 만큼 옮긴 가운데에서 잼
     * */
    if (o->hasPiv) {
        double w = o->angle * D2R, pc = cos(w), ps = sin(w), nx = nudX(o), ny = nudY(o);
        px = o->pos[0] + nx + o->piv[0] * pc - o->piv[1] * ps;
        py = o->pos[1] + ny + o->piv[0] * ps + o->piv[1] * pc;
    }
    IdSet seen = {0};
    is_add(&seen, o->id);
    Obj **all = jb_alloc(sizeof(Obj *) * 8);
    int na = 0, ca = 8;
    all[na++] = o;
    for (int qi = 0; qi < na; qi++) { /* 너비 우선 대신 깊이 우선 (편집기 walk 와 같은 결과) */
        Obj *cur = all[qi];
        for (int pass = 0; pass < 2; pass++) {
            IdSet *S_ = setOf(pass ? &links : &kids, cur->id, 0);
            if (!S_) continue;
            for (int i = 0; i < S_->n; i++)
                if (!is_has(&seen, S_->v[i])) {
                    is_add(&seen, S_->v[i]);
                    Obj *m = obj_get(S_->v[i]);
                    if (m) {
                        if (na == ca) {
                            ca *= 2;
                            all = jb_realloc(all, sizeof(Obj *) * ca);
                        }
                        all[na++] = m;
                    }
                }
        }
    }
    double r = da * D2R, c = cos(r), sn = sin(r);
    for (int i = 0; i < na; i++) {
        Obj *m = all[i];
        double ox = o->hasPiv ? nudX(m) : 0, oy = o->hasPiv ? nudY(m) : 0, x = m->pos[0] + ox - px,
               y = m->pos[1] + oy - py;
        m->pos[0] = px + x * c - y * sn - ox;
        m->pos[1] = py + x * sn + y * c - oy;
        m->angle += da;
    }
    free(all);
    free(seen.v);
}

static void setAng(Obj *o, double a) {
    rotGroup(o, a - o->angle);
    o->angle = a;
}

static void uiTree(Obj *o) {
    o->ui = 1;
    IdSet *ks = setOf(&kids, o->id, 0);
    if (ks)
        for (int i = 0; i < ks->n; i++) {
            Obj *c = obj_get(ks->v[i]);
            if (c && !c->ui) uiTree(c);
        }
}

/* ---------- moveObj · tween ---------- */
static An *animOf(const char *id) {
    for (int i = 0; i < nAn; i++)
        if (anims[i]->active && anims[i]->o->id == id) return anims[i];
    return NULL;
}

static void animEnd(An *a) {
    a->active = 0;
    a->started = 1;
    a->done = 1;
}

static void animBlock(Obj *o) {
    An *a = animOf(o->id);
    if (a && a->o == o) animEnd(a);
    else if (a) animEnd(a);
}

static Tw *twOf(Obj *o, int prop) {
    for (int i = 0; i < nTw; i++)
        if (tweens[i]->active && tweens[i]->o->id == o->id && tweens[i]->prop == prop) return tweens[i];
    return NULL;
}

static void caTwin(Obj *o, int k, int on);

static void twEnd(Tw *w) {
    if (w->prop >= 10 && w->prop <= 12) caTwin(w->o, w->prop - 10, 0);
    w->active = 0;
    w->started = 1;
    w->done = 1;
}

/* 무덤의 오브젝트를 놓음 — run.c 의 주 반복이 화면 그리기 직전에 (GIL 안 · 그리기 · 누르기 기록은 그 프레임에 새로 만듦).
 *   tween · 이동 · 애니메이션 목록이 아직 가리키면 다음 번으로 미룸 (그 목록이 다음 틱에 스스로 뺌).
 *   그 오브젝트만의 것만 놓음: 그리기 캐시 · 글자 · 꼭짓점 · 맞춤 글자 — 태그 · 장면 · 귀속 · 버튼 상태 · 3D 는 다시
 *     만든 오브젝트가 이어받아 같이 쓸 수 있어 그대로 */
void rd_obj_gone(Obj *o);
void rd_drop_hits(void);
volatile int RT_GC_REQ;

void gfx_gc(void) {
    gfx_reap();
    /* 지난 그림에서 화면 밖이던 것 (다시 보이면 그때 만듦) */
    FOR_OBJ(o) if (!o->dead && o->rc && o->frz > 0) {
        rd_obj_gone(o);
        o->frz = 0;
    }
    rd_gc_caches();
}

static void saFree(SkAnim *A);

void gfx_reap(void) {
    if (!nGrave) return;
    int w_ = 0, freed = 0;
    for (int i = 0; i < nGrave; i++) {
        Obj *o = GRAVE[i];
        int busy = 0;
        for (int q = 0; q < nTw && !busy; q++)
            if (tweens[q]->o == o) busy = 1;
        for (int q = 0; q < nAn && !busy; q++)
            if (anims[q]->o == o) busy = 1;
        for (int q = 0; q < nAnimObjs && !busy; q++)
            if (animObjs[q] == o) busy = 1;
        /* 다시 들어갔으면 (드묾) 놓지 않음 — 전체를 훑지 않고 id 로 */
        if (!busy) {
            intptr_t q = (intptr_t)hm_get(&OIDX, o->id);
            if (q && ORD[q - 1] == o) busy = 1;
        }
        if (busy) {
            GRAVE[w_++] = o;
            continue;
        }
        if (!freed) {
            rd_drop_hits();
            freed = 1;
        }
        rd_obj_gone(o);
        if (o->ter) {
            ter_free(o->ter);
            o->ter = NULL;
        }
        if (o->inb) inbGone(o);
        if (o->sld) sldGone(o);
        if (o->vid) vidGone(o);
        if (o->tbl) tblFree(o);
        free(o->text);
        free(o->fitT);
        free(o->pts);
        softFree(o);
        free(o->hits);
        /* 3D 기록 (전에는 놓지 않아 다시 만들 때마다 새어 나감) — 면 · 모양 · 빛 캐시는 함께 쓰는 것이라 두고, 이
         * 오브젝트 것만 */
        if (o->m3 && o->m3 != &JMM0) {
            M3 *m = o->m3;
            free((void *)m->fids);
            free(m->svm);
            free(m->slc);
            free(m->dvl);
            free(m->dvf);
            free(m->fco);
            saFree(m->sa);
            free(m);
            o->m3 = NULL;
        }
        if (o->an) free(o->an);
        free(o);
    }
    if (freed) OBJ_GEN++; /* 목록 캐시가 놓은 오브젝트를 들고 있지 않게 */
    nGrave = w_;
}

static void hexRgb(const char *h, double *rgb) {
    const char *x = h[0] == '#' ? h + 1 : h;
    char b[7];
    if (strlen(x) == 3) {
        b[0] = b[1] = x[0];
        b[2] = b[3] = x[1];
        b[4] = b[5] = x[2];
        b[6] = 0;
    } else {
        snprintf(b, sizeof b, "%s", x);
    }
    long n = strtol(b, NULL, 16);
    rgb[0] = n >> 16 & 255;
    rgb[1] = n >> 8 & 255;
    rgb[2] = n & 255;
}

static void rgbHex(const double *v, char out[8]) {
    int c[3];
    for (int i = 0; i < 3; i++) {
        double x = floor(v[i] + 0.5);
        c[i] = x < 0 ? 0 : x > 255 ? 255 : (int)x;
    }
    snprintf(out, 8, "#%02x%02x%02x", c[0], c[1], c[2]);
}

static int waitFlag(void *p) { return *(volatile int *)p; }

/* 지금 값 → to 로 ms 동안 — 바뀌기 시작하면 (첫 프레임) 다음 줄 */
static int TW_EASE; /* 다음 tween 의 이징 (jb_ease id · 0 = 고른 빠르기) */
static void fanBuild(Obj *o);
/* 색조 (k 0) · 채도 (1) · 명도 (2) — 모델에 쓰면 그 면 모두에 · 면에 쓰면 그 면만 */
static const float CA0[3] = {0, 1, 1};

static void caPut1(Obj *o, int k, double v, int set) {
    if (!o->caOn) {
        memcpy(o->ca, CA0, sizeof o->ca);
        o->caM = 0;
    }
    o->ca[k] = (float)v;
    if (set) o->caM |= 1 << k;
    else o->caM &= ~(1 << k);
    o->caOn = o->caM || memcmp(o->ca, CA0, sizeof o->ca) != 0;
}

static void caPut(Obj *o, int k, double v, int set) {
    caPut1(o, k, v, set);
    if (o->kind == OK_M3D && o->m3)
        for (int i = 0; i < o->m3->nf; i++) {
            Obj *f = obj_get(o->m3->fids[i]);
            if (f) caPut1(f, k, v, set);
        }
}

static void caTw1(Obj *o, int k, int on) {
    if (on) o->caTw |= 1 << k;
    else o->caTw &= ~(1 << k);
}

static void caTwin(Obj *o, int k, int on) {
    if (((o->caTw >> k) & 1) == on) return;
    caTw1(o, k, on);
    if (o->kind == OK_M3D && o->m3)
        for (int i = 0; i < o->m3->nf; i++) {
            Obj *f = obj_get(o->m3->fids[i]);
            if (f) caTw1(f, k, on);
        }
}

static void caCopy(Obj *d, const Obj *s) {
    d->caOn = s->caOn;
    d->caM = s->caM;
    d->caTw = 0;
    memcpy(d->ca, s->ca, sizeof d->ca);
}

static double caFrom(Obj *o, int k, int set) { /* 서서히 바꿀 때의 처음 값 */
    if (o->caOn && ((o->caM >> k) & 1) == set) return o->ca[k];
    if (!set) return CA0[k];
    double c[3];
    hexRgb(o->color, c);
    rd_adj_rgb(o, c);
    double mx = fmax(c[0], fmax(c[1], c[2])), D = mx - fmin(c[0], fmin(c[1], c[2]));
    if (k == 2) return mx / 255;
    if (k == 1) return mx > 0 ? D / mx : 0;
    if (D <= 0) return 0;
    double h = mx == c[0] ? (c[1] - c[2]) / D : mx == c[1] ? 2 + (c[2] - c[0]) / D : 4 + (c[0] - c[1]) / D;
    return h < 0 ? h * 60 + 360 : h * 60;
}

/* 색 바꾸기 — 3D 모델이면 모든 면도 같이 (면 하나는 "id_번호" 로) */
static void colPut(Obj *o, const char *hex) {
    strcpy(o->color, hex);
    if (o->kind != OK_M3D || !o->m3) return;
    for (int k = 0; k < o->m3->nf; k++) {
        Obj *f = obj_get(o->m3->fids[k]);
        if (f && f->kind == OK_F3D) strcpy(f->color, hex);
    }
}

static int tween(Obj *o, int prop, const double *to, int nv, double ms, Env *env, Node *c) {
    rt_need_async(c);
    Tw *prev = twOf(o, prop);
    if (prev) twEnd(prev);
    Tw *w = jb_calloc(sizeof(Tw));
    w->o = o;
    w->prop = prop;
    w->nv = nv;
    w->ms = ms;
    w->start = perf_now();
    w->active = 1;
    w->ease = TW_EASE;
    TW_EASE = 0;
    if (prop == 1) {
        w->from[0] = o->scale[0];
        w->from[1] = o->scale[1];
    } else if (prop == 2) w->from[0] = o->alpha < 0 ? 255 : o->alpha;
    else if (prop == 3) w->from[0] = o->angle;
    else if (prop == 4) {
        hexRgb(o->ovColor, w->from);
        w->from[3] = o->ovA;
    } else if (prop == 8 || prop == 9) w->from[0] = o->fan[prop - 7]; /* 부채꼴 벌어진 각 · 가운데 방향 */
    /* 색조 · 채도 · 명도 · 둘째 값 = 절댓값인지 */
    else if (prop >= 10 && prop <= 12) {
        w->from[0] = caFrom(o, prop - 10, to[1] > 0);
        w->from[1] = to[1];
        caTwin(o, prop - 10, 1);
    } else hexRgb(o->color, w->from);
    memcpy(w->to, to, sizeof(double) * nv);
    if (nTw == capTw) {
        capTw = capTw ? capTw * 2 : 16;
        tweens = jb_realloc(tweens, sizeof(Tw *) * capTw);
    }
    tweens[nTw++] = w;
    physStart();
    int r = rt_wait_until(waitFlag, (void *)&w->started, env, 0);
    C.sliceT = rt_mono();
    return r;
}

static void tweenStep(double now) {
    int w_ = 0;
    for (int i = 0; i < nTw; i++) {
        Tw *w = tweens[i];
        if (!w->active) continue;
        if (obj_get(w->o->id) != w->o) {
            twEnd(w);
            continue;
        }
        if (nPop && !live(w->o)) {
            tweens[w_++] = w;
            continue;
        }
        double k = (now - w->start) / w->ms;
        if (k > 1) k = 1;
        double ke = w->ease > 0 && k < 1 ? jb_ease(w->ease, k) : k;
        double v[4];
        for (int q = 0; q < w->nv; q++) v[q] = w->from[q] + (w->to[q] - w->from[q]) * ke;
        if (w->prop == 1) {
            w->o->scale[0] = v[0];
            w->o->scale[1] = v[1];
        } else if (w->prop == 2) w->o->alpha = (int)floor(v[0] + 0.5);
        else if (w->prop == 3) setAng(w->o, v[0]);
        else if (w->prop == 8 || w->prop == 9) {
            w->o->fan[w->prop - 7] = w->prop == 8 ? fmin(360, fmax(0, v[0])) : v[0];
            fanBuild(w->o);
        } else if (w->prop == 4) {
            rgbHex(v, w->o->ovColor);
            double a = floor(v[3] + 0.5);
            w->o->ovA = a < 0 ? 0 : a > 255 ? 255 : (int)a;
            w->o->hasOv = 1;
        } else if (w->prop >= 10 && w->prop <= 12) {
            if (k >= 1) caTwin(w->o, w->prop - 10, 0);
            caPut(w->o, w->prop - 10, v[0], v[1] > 0);
        } else {
            char hx[8];
            rgbHex(v, hx);
            colPut(w->o, hx);
        }
        w->started = 1;
        if (k >= 1) {
            twEnd(w);
            continue;
        }
        tweens[w_++] = w;
    }
    nTw = w_;
}

static int pathBlocked(Obj *o, const double *to) {
    if (!colOn || !o->hasCol || !live(o) || o->ui) return 0;
    double hw = fabs(o->colSize[0]) / 2, hh = fabs(o->colSize[1]) / 2, E = 1e-6;
    double sx = o->pos[0] + o->colOff[0], sy = o->pos[1] + o->colOff[1], ex = to[0] + o->colOff[0],
           ey = to[1] + o->colOff[1];
    double x0 = fmin(sx, ex) - hw, x1 = fmax(sx, ex) + hw, y0 = fmin(sy, ey) - hh, y1 = fmax(sy, ey) + hh;
    IdSet *lk = setOf(&links, o->id, 0);
    FOR_OBJ(b) {
        if (b == o || !b->hasCol || !live(b) || b->ui) continue;
        if ((o->parent || b->parent) && (isAncestor(o->id, b->id) || isAncestor(b->id, o->id))) continue;
        if (lk && is_has(lk, b->id)) continue;
        double bx = b->pos[0] + b->colOff[0], by = b->pos[1] + b->colOff[1], bw = fabs(b->colSize[0]) / 2,
               bh = fabs(b->colSize[1]) / 2;
        if (fabs(bx - sx) < bw + hw - E && fabs(by - sy) < bh + hh - E) continue;
        if (bx - bw < x1 - E && bx + bw > x0 + E && by - bh < y1 - E && by + bh > y0 + E) return 1;
    }
    return 0;
}

static int moveAnim(Obj *o, const double *to, double ms, int startOnly, int ease, Env *env, Node *c) {
    if (pathBlocked(o, to)) {
        An *p = animOf(o->id);
        if (p) animEnd(p);
        return S_OK;
    }
    rt_need_async(c);
    An *p = animOf(o->id);
    if (p) animEnd(p);
    An *a = jb_calloc(sizeof(An));
    a->o = o;
    a->id = o->id;
    a->ease = ease;
    a->from[0] = o->pos[0];
    a->from[1] = o->pos[1];
    a->to[0] = to[0];
    a->to[1] = to[1];
    a->start = perf_now();
    a->ms = ms;
    a->startOnly = startOnly;
    a->active = 1;
    if (nAn == capAn) {
        capAn = capAn ? capAn * 2 : 16;
        anims = jb_realloc(anims, sizeof(An *) * capAn);
    }
    anims[nAn++] = a;
    physStart();
    int r = rt_wait_until(waitFlag, startOnly ? (void *)&a->started : (void *)&a->done, env, 0);
    C.sliceT = rt_mono();
    return r;
}

/* ---------- 텍스쳐 · 애니메이션 ---------- */
typedef struct {
    Img *img;
    int w, h, failed;
    const char *path;
} ImgE;

static HM imgCache;

static ImgE *imgOf(const char *path, Node *n) {
    ImgE *e = hm_get(&imgCache, path);
    if (!e) {
        e = jb_calloc(sizeof(ImgE));
        e->path = path;
        hm_put(&imgCache, path, e);
        e->img = rd_image(path, &e->w, &e->h, &e->failed);
        if (e->failed) RT(n, "이미지 '%s' 을(를) 읽지 못했습니다 (손상되었거나 지원하지 않는 형식)", path);
    }
    return e;
}

static void showTex(Obj *o, const char *tid, Node *n) {
    TexDef *d = hm_get(&texDefs, tid);
    if (!o->hasTex) strcpy(o->color, "#ffffff");
    ImgE *e = imgOf(d->path, n ? n : d->n);
    o->hasTex = 1;
    o->tex.ref = e->img;
    o->tex.tid = d->img;
    o->tex.path = d->path;
    o->tex.x1 = d->x1;
    o->tex.y1 = d->y1;
    o->tex.x2 = d->x2;
    o->tex.y2 = d->y2;
    redraw();
}

static void animObjAdd(Obj *o) {
    for (int i = 0; i < nAnimObjs; i++)
        if (animObjs[i] == o) return;
    if (nAnimObjs == capAnimObjs) {
        capAnimObjs = capAnimObjs ? capAnimObjs * 2 : 16;
        animObjs = jb_realloc(animObjs, sizeof(Obj *) * capAnimObjs);
    }
    animObjs[nAnimObjs++] = o;
}

static void animObjDel(Obj *o) {
    for (int i = 0; i < nAnimObjs; i++)
        if (animObjs[i] == o) {
            animObjs[i] = animObjs[--nAnimObjs];
            return;
        }
}

static void animeStart(Obj *o, const char *aid, double sp, double t0, Node *n) {
    AnimeDef *A = hm_get(&animes, aid);
    Anime *an = o->an ? o->an : jb_calloc(sizeof(Anime));
    an->id = aid;
    an->frames = A->frames;
    an->nframes = A->n;
    an->dur = A->ms / sp;
    an->start = t0;
    an->k = 0;
    an->hasNext = 0;
    an->n = n;
    o->an = an;
    showTex(o, A->frames[0], n);
    animObjAdd(o);
    physStart();
}

static void animeStop(Obj *o) {
    if (o->an) {
        free(o->an);
        o->an = NULL;
        animObjDel(o);
    }
}

static void animeStep(double now) {
    for (int i = 0; i < nAnimObjs; i++) {
        Obj *o = animObjs[i];
        if (obj_get(o->id) != o || !o->an) {
            animObjs[i--] = animObjs[--nAnimObjs];
            continue;
        }
        if (nPop && !live(o)) continue;
        Anime *A = o->an;
        long k = (long)floor((now - A->start) / A->dur);
        if (k >= A->nframes) {
            if (A->hasNext) animeStart(o, A->nextId, A->nextSp, A->start + A->dur * A->nframes, A->n);
            else {
                free(o->an);
                o->an = NULL;
                animObjs[i--] = animObjs[--nAnimObjs];
            }
            continue;
        }
        if (k != A->k && k >= 0) {
            A->k = (int)k;
            showTex(o, A->frames[k], A->n);
        }
    }
}
