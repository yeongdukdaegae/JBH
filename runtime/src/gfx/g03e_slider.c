/* Canvas 슬라이더 — can.setSlider([x, y], [w, h], "id", 최소, 최대, 처음 값, #색) · setSliderStep · setSliderVal
 *   값: can.slider.id.value · held (끄는 중) · done (놓으면 1 · 읽으면 0)
 *   사각형 오브젝트 (o->sld) — 위치 · 크기 · 색 · 투명도 · 레이어 · 회전은 다른 오브젝트처럼 · 세로로 길면 위아래로
 *     움직임 (위 = 최대) · 손가락 여럿 가능 */
static Sld **SLDS;
static int nSLD, capSLD;

static double sldFit(const Sld *s, double v) {
    if (s->step > 0) v = s->lo + floor((v - s->lo) / s->step + 0.5) * s->step;
    return v < s->lo ? s->lo : v > s->hi ? s->hi : v;
}

static void sldAdd(Sld *s) {
    if (nSLD == capSLD) {
        capSLD = capSLD ? capSLD * 2 : 8;
        SLDS = jb_realloc(SLDS, sizeof(Sld *) * (size_t)capSLD);
    }
    SLDS[nSLD++] = s;
}

static void sldGone(Obj *o) {
    for (int i = 0; i < nSLD; i++)
        if (SLDS[i] == o->sld) {
            SLDS[i] = SLDS[--nSLD];
            break;
        }
    free(o->sld);
    o->sld = NULL;
}

static Sld *sldDup(const Obj *s, Obj *o) {
    if (!s->sld) return NULL;
    Sld *n = jb_alloc(sizeof *n);
    *n = *s->sld;
    n->o = o;
    n->ptr = n->done = 0;
    sldAdd(n);
    return n;
}

static int sldLive(const Sld *s) { return s->o && s->o->sld == s && live(s->o) && !s->o->off && s->o->alpha != 0; }

static void sldMove(Sld *s, double x, double y) { /* 누른 자리 → 값 (손잡이의 반지름만큼 안쪽이 양 끝) */
    Obj *o = s->o;
    double px = o->pos[0], py = o->pos[1], w = fabs(o->scale[0]), h = fabs(o->scale[1]), a = -o->angle * M_PI / 180, dx,
           dy;
    if (o->hasNud) {
        px += o->nud[0] * w / 2;
        py += o->nud[1] * h / 2;
    }
    dx = (x - px) * cos(a) - (y - py) * sin(a);
    dy = (x - px) * sin(a) + (y - py) * cos(a);
    double L = w >= h ? w - h : h - w, d = w >= h ? dx : dy, t = L > 1e-9 ? d / L + 0.5 : 0.5;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    double v = sldFit(s, s->lo + (s->hi - s->lo) * t);
    if (v != s->v) {
        s->v = v;
        redraw();
    }
}

int gfx_sld_held(void) {
    for (int i = 0; i < nSLD; i++)
        if (SLDS[i]->ptr) return 1;
    return 0;
}

void gfx_sld_ptr(int ph, int id, double x, double y) {
    if (ph) {
        for (int i = 0; i < nSLD; i++) {
            Sld *s = SLDS[i];
            if (s->ptr != id + 1) continue;
            if (!sldLive(s)) {
                s->ptr = 0;
                continue;
            }
            if (ph == 1) sldMove(s, x, y);
            else {
                s->ptr = 0;
                s->done = 1;
                redraw();
            }
        }
        return;
    }
    Sld *hit = NULL;
    int hl = 0;
    for (int i = 0; i < nSLD; i++) {
        Sld *s = SLDS[i];
        if (!sldLive(s) || s->ptr || !inObj(s->o, x, y)) continue;
        int ly = s->o->hasLayer ? s->o->layer : 0;
        if (!hit || ly >= hl) {
            hit = s;
            hl = ly;
        }
    }
    if (hit) {
        hit->ptr = id + 1;
        sldMove(hit, x, y);
        redraw();
    }
}

static Sld *sldOf(Node *c, Env *env, int k) {
    const char *id = idArg(c, k, env);
    Obj *o = *id && id[0] == '&' ? objOf(id, c) : obj_get(id);
    if (!o || !o->sld || !live(o))
        RT(c->args.v[k], "슬라이더 '%s' 이(가) 없습니다 (먼저 can.setSlider(…, \"%s\", 최소, 최대, 처음 값, #색);)", id,
           id);
    return o->sld;
}

static int sldCall(Node *c, Env *env) {
    const char *n = c->name;
    if (strncmp(n, "setSlider", 9)) return -1;
    if (IS("setSlider")) {
        needObj(c);
        const char *id = idArg(c, 2, env);
        if (!*id) RT(c->args.v[2], "슬라이더 id 가 비어 있습니다");
        double pos[2], sc[2];
        char color[8];
        mat12(c->args.v[0], env, pos);
        mat12(c->args.v[1], env, sc);
        double lo = numArg(c->args.v[3], env), hi = numArg(c->args.v[4], env), v = numArg(c->args.v[5], env);
        colorArg(c->args.v[6], env, color);
        if (!(sc[0] > 0) || !(sc[1] > 0)) RT(c->args.v[1], "슬라이더 크기 [가로, 세로] 는 0 보다 커야 합니다");
        if (!(hi > lo)) RT(c->args.v[4], "슬라이더의 최대 (%g) 는 최소 (%g) 보다 커야 합니다", hi, lo);
        /* 같은 슬라이더 — 자리 · 크기 · 범위 · 색 · 값을 바꿈 */
        Obj *old = obj_get(id);
        if (old && old->sld && live(old)) {
            Sld *s = old->sld;
            old->pos[0] = pos[0];
            old->pos[1] = pos[1];
            old->scale[0] = sc[0];
            old->scale[1] = sc[1];
            strcpy(old->color, color);
            s->lo = lo;
            s->hi = hi;
            if (!s->ptr) s->v = v;
            s->v = sldFit(s, s->v);
            redraw();
            return S_OK;
        }
        Obj *no = obj_new(id, OK_RECT);
        no->pos[0] = pos[0];
        no->pos[1] = pos[1];
        no->scale[0] = sc[0];
        no->scale[1] = sc[1];
        strcpy(no->color, color);
        keepRel(old, no);
        camName(id, c);
        obj_set(no);
        uiTree(no);
        Sld *s = jb_calloc(sizeof *s);
        s->lo = lo;
        s->hi = hi;
        s->o = no;
        s->v = sldFit(s, v);
        no->sld = s;
        sldAdd(s);
        redraw();
        if (!old) born(no, c);
        return S_OK;
    }
    if (IS("setSliderStep")) {
        Sld *s = sldOf(c, env, 0);
        double k = numArg(c->args.v[1], env);
        if (!(k >= 0)) RT(c->args.v[1], "슬라이더의 간격은 0 (매끄럽게) 보다 크거나 같아야 합니다 (받은 값: %g)", k);
        s->step = k;
        s->v = sldFit(s, s->v);
        redraw();
        return S_OK;
    }
    if (IS("setSliderVal")) {
        Sld *s = sldOf(c, env, 0);
        s->v = sldFit(s, numArg(c->args.v[1], env));
        redraw();
        return S_OK;
    }
    return -1;
}

static Value sldQuery(Node *e, Env *env) {
    Sld *s = sldOf(e, env, 0);
    if (!strcmp(e->name, "slider.value")) return v_num(s->v);
    if (!strcmp(e->name, "slider.held")) return v_num(s->ptr != 0);
    int d = s->done;
    s->done = 0;
    return v_num(d);
}
