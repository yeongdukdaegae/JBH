/* g03a2_values.c — 값 읽기 · 값 넣기 · 타일맵 · 스피커 · 인자
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static const char *skAnimName(Obj *o);
static int skAnimEnd(Obj *o);

static Value gfxValue0(Node *e, Env *env) {
    switch (e->k) {
        case N_OBJPROP: {
            Obj *o = objT(e, env);
            if (o->kind == OK_TEXT) fitText(o);
            switch (e->key) {
                case K_ISTRIG:
                    if (o->kind == OK_M3D && o->m3 && o->m3->btrig) return v_num(o->m3->bisTrig);
                    return v_num(trigOf(o, e)->isTrig);
                case K_TRIGID:
                    if (o->kind == OK_M3D && o->m3 && o->m3->btrig) return v_str(o->m3->btrigId ? o->m3->btrigId : "");
                    return v_str(trigOf(o, e)->trigId ? o->trigId : "");
                case K_ZVEL: return v_num(o->m3 && o->kind == OK_M3D ? o->m3->bvel[2] : 0);
                case K_ANGLE:
                    return v_num(o->angle); /* 2D 각도 (도 · 반시계 +) */
                /* jook.obj.id.angle.X · Y · Z (3D 모델 회전 · 도 · 처음 0) */
                case K_ROTX:
                case K_ROTY:
                case K_ROTZ: {
                    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e);
                    return v_num(o->m3 && o->kind == OK_M3D ? o->m3->rot[e->key - K_ROTX] : 0);
                }
                /* wak.obj.id.pieces — 남은 조각 수 (사라진 조각은 빼고 · 말랑하지 않으면 0 · 하나면 1) */
                case K_WPC: {
                    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e);
                    Soft *sf = o->soft;
                    int k = !sf ? 0 : sf->comp ? sf->ncomp : 1;
                    if (sf && sf->comp && sf->cgone)
                        for (int c = 0; c < sf->ncomp; c++) k -= sf->cgone[c];
                    return v_num(k);
                }
                /* wak.obj.id.deformable */
                case K_WDF: {
                    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e);
                    return v_num(o->soft && o->soft->deform);
                }
                /* wak.obj.id.squashable · softBody */
                case K_WSQ:
                case K_WSB: {
                    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e);
                    return v_num(!o->soft          ? 0
                                 : e->key == K_WSQ ? o->soft->squash
                                                   : o->soft->sb != NULL || o->soft->want);
                }
                /* 뼈 동작 이름 · 끝났는지 */
                case K_ANIM:
                case K_ANIMEND:
                    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e);
                    return e->key == K_ANIM ? v_str(skAnimName(o)) : v_num(skAnimEnd(o));
                case K_ANIFR: return v_num(o->an ? o->an->k + 1 : -1);
                /* 지난 화면 프레임부터 지금까지의 걸음 어디서든 */
                case K_ISCOL:
                    if (o->kind == OK_M3D && o->m3) return v_num(o->m3->body && o->m3->bcolN == boxN ? 1 : 0);
                    return v_num(o->hasCol && o->colN && o->colN >= physF0 ? 1 : 0);
                case K_COLID:
                    if (o->kind == OK_M3D && o->m3) return v_str(o->m3->body && o->m3->bcolWith ? o->m3->bcolWith : "");
                    return v_str(o->hasCol && o->colWith ? o->colWith : "");
                /* collidedObjId · collidedPointX/Y/Z (.번호 · 없으면 가운데에 가장 가까운 것) */
                case K_COLOID:
                case K_COLPX:
                case K_COLPY:
                case K_COLPZ: {
                    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e);
                    Hits *H = o->hits;
                    int k = H && (o->kind == OK_M3D ? H->n == (long)boxN : H->n && H->n >= physF0) ? H->k : 0,
                        w = e->hitK ? e->hitK : 1, ord[HITS_N];
                    if (w > k) return e->key == K_COLOID ? v_str("") : v_num(0);
                    for (int i = 0; i < k; i++) {
                        int j = i;
                        double d = hitD2(H->h[i].p);
                        while (j > 0 && hitD2(H->h[ord[j - 1]].p) > d) {
                            ord[j] = ord[j - 1];
                            j--;
                        }
                        ord[j] = i;
                    }
                    int i = ord[w - 1];
                    return e->key == K_COLOID ? v_str(H->h[i].id) : v_num(H->h[i].p[e->key - K_COLPX]);
                }
                case K_COLOR: return v_str(o->color);
                case K_TEXT: return v_str(textOf(o, e));
                case K_ZPOS: return v_num(o->m3 && o->kind == OK_M3D ? o->m3->z : 0);
                case K_ZSCALE: return v_num(o->m3 && o->kind == OK_M3D ? o->m3->sz : 0);
                default: return matv(propMat(o, e->key));
            }
        }
        case N_OBJKEEP: {
            Obj *o = C.curObj ? C.curObj : env_self(env) ? selfObj(env, e) : NULL;
            if (!o) {
                Module *m = task_by_path(e->file);
                if (m && m->bound)
                    RT(e,
                       "obj.%s 처럼 id 없이 쓰려면 이 실행이 오브젝트에 귀속되어 있어야 합니다 — 아직 귀속되지 않았습니다 (dis.BelongObj(\"id\"); 줄을 먼저 실행하세요 · 클래스는 jaw.hookClass 로 붙인 것만)",
                       e->name);
                RT(e, "obj.%s 은(는) 이미 있는 오브젝트를 바꿀 때만 쓸 수 있습니다", e->name);
            }
            if (o->kind == OK_TEXT) fitText(o);
            return v_num(propMat(o, e->keepK)[e->keepI]);
        }
        case N_CANOBJ: {
            Obj *o = e->id ? objOf(e->id, e) : selfObj(env, e);
            /* jook.obj.id.isTouched — 마우스가 올라가 있거나 손가락이 닿아 있음 (가장 앞의 면 · 묶음이면 그 부분
         * 아무것이나) */
            if (e->btn == 't') {
                if (!rd_is_open() || !live(o)) return v_num(0);
                double(*pp)[3];
                int np = in_pointers(0, &pp), hit = 0;
                for (int q = -1; q < np && !hit; q++) {
                    double sx, sy, wx, wy;
                    if (q < 0) {
                        if (!in_mouse_in()) continue;
                        in_mouse(&sx, &sy);
                    } else {
                        sx = pp[q][1];
                        sy = pp[q][2];
                    }
                    toW(sx, sy, &wx, &wy);
                    hit = touchHit(o, wx, wy);
                }
                return v_num(hit);
            }
            if (e->btn) {
                if (!o->btn) RT(e, "'%s' 은(는) 버튼이 아닙니다 (먼저 can.setasButton(\"%s\");)", o->id, o->id);
                if (!rd_is_open() || !live(o)) return v_num(0);
                if (o->kind == OK_TEXT) fitText(o);
                double now = perf_now();
                int rb = e->btn < 'a', kd = e->btn | 32; /* 대문자 = 오른쪽 단추 */
                if (kd == 'p') {
                    btnTrack(o, rb);
                    for (int q = 0; q < o->bst[rb]->nheld; q++)
                        if (o->bst[rb]->held[q].on) return v_num(1);
                    Click *ck;
                    int nc = in_clicks(rb, &ck);
                    for (int q = 0; q < nc; q++)
                        if (RT_FRAME <= ck[q].f + 1 && (ck[q].df < 0 || ck[q].f - ck[q].df <= 1)) {
                            double wx, wy;
                            toW(ck[q].dx, ck[q].dy, &wx, &wy);
                            if (inObj(o, wx, wy)) return v_num(1);
                        }
                    return v_num(0);
                }
                if (kd == 'r') {
                    btnTrack(o, rb);
                    BtnSt *b = o->bst[rb];
                    while (b->nrel && now - b->rel[0] > 500) {
                        memmove(b->rel, b->rel + 1, sizeof(double) * --b->nrel);
                    }
                    if (b->nrel) {
                        memmove(b->rel, b->rel + 1, sizeof(double) * --b->nrel);
                        return v_num(1);
                    }
                    return v_num(0);
                }
                Click *ck;
                int nc = in_clicks(rb, &ck);
                for (int q = 0; q < nc; q++) {
                    if (ck[q].t <= o->btnSeen[rb] || now - ck[q].t > 500) continue;
                    double dx, dy, ux, uy;
                    toW(ck[q].dx, ck[q].dy, &dx, &dy);
                    toW(ck[q].ux, ck[q].uy, &ux, &uy);
                    if (inObj(o, dx, dy) && inObj(o, ux, uy)) {
                        o->btnSeen[rb] = ck[q].t;
                        return v_num(1);
                    }
                }
                return v_num(0);
            }
            if (!in_mouse_in() || !live(o)) return v_num(0);
            if (o->kind == OK_TEXT) fitText(o);
            double mx, my, wx, wy;
            in_mouse(&mx, &my);
            toW(mx, my, &wx, &wy);
            return v_num(inObj(o, wx, wy));
        }
        case N_MEMBER:
            if (e->target == M_CAN) {
                if (!strcmp(e->name, "SceneName")) {
                    if (!sceneOn) return v_str("");
                    return v_str(curScene < nSceneNames && sceneNames[curScene] ? sceneNames[curScene] : "");
                }
                if (!strcmp(e->name, "ScreenClicked")) return v_num(in_clicked(0));
                if (!strcmp(e->name, "ScreenRightClicked")) return v_num(in_clicked(1));
                if (!strcmp(e->name, "Wheel")) return v_num(in_wheel());
                if (!strcmp(e->name, "MoveX") || !strcmp(e->name, "MoveY")) return v_num(in_move(e->name[4] == 'Y'));
                if (!strcmp(e->name, "MouseLocked")) return v_num(rd_locked());
                if (!strcmp(e->name, "TouchCount")) return v_num(in_touch(-1, NULL, NULL));
                if (!strcmp(e->name, "FocusedInput")) {
                    InBox *b = gfx_inb_focus();
                    return v_str(b ? b->o->id : "");
                } /* 지금 고른 입력칸 id (없으면 "") */
                if (!strcmp(
                        e->name,
                        "TouchedObj")) { /* 손가락 (첫째) 또는 마우스 밑의 오브젝트 id — UI 위부터 · 3D 는 모델 id · 없으면 "" */
                    double ux, uy, wx, wy;
                    if (!in_touch(0, &ux, &uy)) {
                        if (!in_mouse_in()) return v_str("");
                        in_mouse(&ux, &uy);
                    }
                    toW(ux, uy, &wx, &wy);
                    DrawList dl;
                    gfx_draw_list(&dl);
                    Obj *hit = NULL;
                    for (int pass = 0; pass < 2 && !hit; pass++) {
                        if (pass == 1 && gfx_oje()) {
                            Obj *m = NULL, *f = rd_pick3d(ux, uy, &m);
                            hit = m ? m : f;
                            if (hit) break;
                        }
                        for (int i = dl.n - 1; i >= 0 && !hit; i--) {
                            Obj *o = dl.v[i];
                            if (o->kind >= OK_M3D || o->kind == OK_NONE || !live(o) || (o->ui != 0) != (pass == 0))
                                continue;
                            if (o->kind == OK_TEXT) fitText(o);
                            if (inObj(o, o->ui ? ux : wx, o->ui ? uy : wy)) hit = o;
                        }
                    }
                    return v_str(hit ? hit->id : "");
                }
                /* Touch1X · Touch1Y · Touch2X · Touch2Y — 닿은 차례로 첫째 · 둘째 손가락 (없으면 0) */
                if (!strncmp(e->name, "Touch", 5)) {
                    double tx, ty, wx, wy;
                    if (!in_touch(e->name[5] - '1', &tx, &ty)) return v_num(0);
                    toW(tx, ty, &wx, &wy);
                    return v_num(e->name[6] == 'X' ? wx : wy);
                }
                double mx, my, wx, wy;
                in_mouse(&mx, &my);
                toW(mx, my, &wx, &wy);
                return v_num(!strcmp(e->name, "MouseX") ? wx : wy);
            }
            if (e->target == M_DIS) {
                if (!disOn) return v_num(0);
                if (e->key >= 100) return v_num(gfx_cam_val(e->key - 100));
                double w, h;
                rd_size(&w, &h);
                if (!strcmp(e->name, "idWidthmode")) return v_num(w >= h ? 1 : 0);
                return v_num(!strcmp(e->name, "displayX") ? w : h);
            }
    }
    return v_num(0);
}

int gfx_oassign(Node *s, Env *env) {
    Node *tg = s->a;
    if (tg->k == N_OBJVAR) {
        Slot *sl = gfx_ovslot(tg, env);
        Value v = co_move(ev(s->expr, env), sl->ty);
        sl = gfx_ovslot(tg, env);
        v_free(&sl->v);
        sl->v = v;
        return S_OK;
    }
    Obj *o = objT(tg, env);
    Value v = ev(s->expr, env);
    if (tg->key == K_ZPOS || tg->key == K_ZSCALE) {
        if (o->kind != OK_M3D)
            RT(s, "'%s' 은(는) 3D 모델이 아니라 %s 이(가) 없습니다 (oje.setCube 등으로 만든 것만)", o->id,
               tg->key == K_ZPOS ? "Zpos" : "Zscale");
        double d = v.k == V_NUM ? v.u.n : 0;
        v_free(&v);
        if (tg->key == K_ZPOS) o->m3->z = d;
        else o->m3->sz = d;
        redraw();
        return S_OK;
    }
    if (tg->key >= K_ROTX && tg->key <= K_ROTZ) { /* jook.obj.id.angle.X = 각도; — 그 축의 회전을 바꿈 (도) */
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, s);
        if (o->kind != OK_M3D)
            RT(s, "'%s' 은(는) 3D 모델이 아니라 angle.X · Y · Z 가 없습니다 (oje.setCube 등으로 만든 것만)", o->id);
        double d = v.k == V_NUM ? v.u.n : 0;
        v_free(&v);
        if (!isfinite(d)) RT(s, "각도가 수가 아닙니다");
        o->m3->rot[tg->key - K_ROTX] = d;
        redraw();
        return S_OK;
    }
    if (tg->key == K_ANIM || tg->key == K_ANIMEND) {
        v_free(&v);
        RT(s, "anim · animEnd 는 읽기 전용입니다");
    }
    if (tg->key == K_WPC) {
        v_free(&v);
        RT(s, "pieces 는 읽기 전용입니다");
    }
    /* wak.obj.id.deformable = bit; */
    if (tg->key == K_WDF) {
        int on = v.k == V_NUM && v.u.n != 0;
        v_free(&v);
        wakDeform(o, on, s);
        return S_OK;
    }
    /* wak.obj.id.squashable = bit; · softBody = bit; */
    if (tg->key == K_WSQ || tg->key == K_WSB) {
        int on = v.k == V_NUM && v.u.n != 0;
        v_free(&v);
        wakSet(o, on, tg->key == K_WSQ, s);
        return S_OK;
    }
    if (tg->key == K_ZVEL) {
        if (o->kind != OK_M3D) RT(s, "'%s' 은(는) 3D 모델이 아니라 Zvel 이 없습니다", o->id);
        o->m3->bvel[2] = v.k == V_NUM ? v.u.n : 0;
        v_free(&v);
        return S_OK;
    }
    if (tg->key == K_ISTRIG && o->kind == OK_M3D && o->m3 && o->m3->btrig) {
        o->m3->bisTrig = v.u.n != 0;
        if (!o->m3->bisTrig) o->m3->btrigId = "";
        v_free(&v);
        return S_OK;
    }
    if (tg->key == K_ISTRIG) {
        trigOf(o, s);
        o->isTrig = v.u.n != 0 ? 1 : 0;
        if (!o->isTrig) o->trigId = "";
        return S_OK;
    }
    if (tg->key == K_COLOR) {
        char cl[8];
        parseColor(v, s->expr, cl);
        v_free(&v);
        if (o->kind != OK_M3D && !strcmp(cl, o->color)) return S_OK;
        colPut(o, cl);
    } else if (tg->key == K_TEXT) {
        textOf(o, s);
        char *t = v.k == V_STR ? v.u.s : fmt_any(v);
        if (!strcmp(o->text, t)) {
            if (t != v.u.s) free(t);
            v_free(&v);
            return S_OK;
        }
        free(o->text);
        o->text = jb_strdup(t);
        if (t != v.u.s) free(t);
        v_free(&v);
    } else if (tg->key == K_VEL && o->kind == OK_M3D && o->m3) {
        o->m3->bvel[0] = v.u.m->d[0];
        o->m3->bvel[1] = v.u.m->d[1];
        v_free(&v);
        return S_OK;
    } else if (tg->key == K_VEL) {
        o->vel[0] = v.u.m->d[0];
        o->vel[1] = v.u.m->d[1];
        v_free(&v);
        physKick(o);
        return S_OK;
    } else {
        double m[2] = {v.u.m->d[0], v.u.m->d[1]};
        v_free(&v);
        if (tg->key == K_POS) setPos(o, m);
        else setScale(o, m);
        return S_OK;
    }
    redraw();
    return S_OK;
}

/* ---------- 타일맵 (.tl) ---------- */
typedef struct {
    int w, h;
    double ts;
    int ntex;
    char **texData;
    int *texCol, *texClimb;
    char **texName;
    int nl;
    int *lvis;
    int **ltiles;
    int hasZero, zero[2];
    Img **layerImg;
    unsigned char **texPx;
    int *texW, *texH;
    unsigned char *texAny;
} TL;

static HM tlCache, tlPlaced; /* 경로 → TL · 타일맵 id → IdSet */
extern TL *tl_parse(const char *path, const char *text, char *err, size_t en);
extern Img *rd_tilemap_layer(TL *t, int li, const char *key);

static int tlRectCmp(const void *a, const void *b) {
    const int *p = a, *q = b;
    return p[1] != q[1] ? p[1] - q[1] : p[0] - q[0];
}

static void tlSolid(TL *t, int **outR, int *nout) {
    int w = t->w, h = t->h;
    unsigned char *solid = jb_calloc(w * h), *climb = jb_calloc(w * h);
    for (int l = 0; l < t->nl; l++) {
        if (!t->lvis[l]) continue;
        for (int i = 0; i < w * h; i++) {
            int v = t->ltiles[l][i];
            if (v < 0) continue;
            if (t->texClimb[v]) climb[i] = 1;
            else if (t->texCol[v]) solid[i] = 1;
        }
    }
    for (int i = 0; i < w * h; i++)
        if (climb[i]) solid[i] = 0;

    /* 줄마다 이어진 칸 → 아래로 같은 칸이 이어지면 합침 (at[x] = x 에서 시작해 아직 이어지는 묶음 + 1 · 줄마다 그
     * 줄의 것만 봄) */
    typedef struct {
        int x, len, y, rows;
    } R;

    R *open = jb_alloc(sizeof(R) * (w / 2 + 2)), *next = jb_alloc(sizeof(R) * (w / 2 + 2));
    int nopen = 0;
    int *out = NULL, no = 0, cap = 0;
    for (int y = 0; y <= h; y++) {
        int nn = 0, oi = 0, no0 = no;
#define SHUT(r_) \
    do { \
        if (no == cap) { \
            cap = cap ? cap * 2 : 64; \
            out = jb_realloc(out, sizeof(int) * 4 * cap); \
        } \
        R *r__ = (r_); \
        out[no * 4] = r__->x; \
        out[no * 4 + 1] = r__->y; \
        out[no * 4 + 2] = r__->len; \
        out[no * 4 + 3] = r__->rows; \
        no++; \
    } while (0)
        if (y < h)
            for (int x = 0; x < w;) { /* open 과 이 줄의 이어진 칸은 둘 다 왼쪽부터 */
                if (!solid[y * w + x]) {
                    x++;
                    continue;
                }
                int e = x;
                while (e < w && solid[y * w + e]) e++;
                while (oi < nopen && open[oi].x < x) {
                    SHUT(&open[oi]);
                    oi++;
                }
                if (oi < nopen && open[oi].x == x && open[oi].len == e - x) {
                    next[nn] = open[oi++];
                    next[nn++].rows++;
                } else {
                    if (oi < nopen && open[oi].x == x) {
                        SHUT(&open[oi]);
                        oi++;
                    }
                    next[nn].x = x;
                    next[nn].len = e - x;
                    next[nn].y = y;
                    next[nn++].rows = 1;
                }
                x = e;
            }
        while (oi < nopen) {
            SHUT(&open[oi]);
            oi++;
        }
#undef SHUT
        /* 같은 줄에서 끝난 것은 시작한 차례로 (벽의 번호가 그대로) */
        if (no - no0 > 1) qsort(out + no0 * 4, no - no0, sizeof(int) * 4, tlRectCmp);
        R *t_ = open;
        open = next;
        next = t_;
        nopen = nn;
    }
    free(next);
    free(open);
    free(solid);
    free(climb);
    *outR = out;
    *nout = no;
}

static int tilemapPlace(const char *id, const char *path, double x, double y, Node *n) {
    TL *t = hm_get(&tlCache, path);
    if (!t) {
        char err[512];
        t = tl_parse(path, proj_text(path), err, sizeof err);
        if (!t) RT(n, "%s", err);
        hm_put(&tlCache, path, t);
    }
    double W = t->w * t->ts, H = t->h * t->ts;
    double cx = t->hasZero ? x - ((t->zero[0] + 0.5) * t->ts - W / 2) : x,
           cy = t->hasZero ? y - (H / 2 - (t->zero[1] + 0.5) * t->ts) : y;
    const char *iid = jb_in(id);
    IdSet *old = setOf(&tlPlaced, iid, 0);
    if (old)
        for (int i = 0; i < old->n; i++) {
            if (obj_has(old->v[i])) {
                obj_delete(old->v[i]);
                unlinkAll(old->v[i]);
            }
        }
    IdSet *made = jb_calloc(sizeof(IdSet));
    int nLayer = 0, nCol = 0;
    for (int li = 0; li < t->nl; li++) {
        if (!t->lvis[li]) continue;
        Obj *o = obj_new(jb_in(jb_fmt("%s.layer%d", id, li)), OK_RECT);
        o->pos[0] = cx;
        o->pos[1] = cy;
        o->scale[0] = W;
        o->scale[1] = H;
        strcpy(o->color, "#ffffff");
        o->alpha = 0;
        o->layer = -1000 + li;
        o->hasLayer = 1;
        obj_set(o);
        born(o, n);
        is_push(made, o->id);
        nLayer++;
    }
    int *rs, nr;
    tlSolid(t, &rs, &nr);
    for (int i = 0; i < nr; i++) {
        int rx = rs[i * 4], ry = rs[i * 4 + 1], cw = rs[i * 4 + 2], ch = rs[i * 4 + 3];
        Obj *o = obj_new(jb_in(jb_fmt("%s.col%d", id, made->n)), OK_NONE);
        o->scale[0] = o->colSize[0] = cw * t->ts;
        o->scale[1] = o->colSize[1] = ch * t->ts;
        o->pos[0] = cx - W / 2 + (rx + cw / 2.0) * t->ts;
        o->pos[1] = cy + H / 2 - (ry + ch / 2.0) * t->ts;
        o->hasCol = 1;
        obj_set(o);
        born(o, n);
        is_push(made, o->id);
        colOn = 1;
        nCol++;
    }
    free(rs);
    hm_put(&tlPlaced, iid, made);
    layerOn = 1;
    rt_sys("🗺 타일맵 '%s' (%d × %d 칸 · 타일 %g) — 레이어 %d장 · 콜라이더 %d개", id, t->w, t->h, t->ts, nLayer, nCol);
    if (colOn) physStart();
    redraw();
    /* 레이어 이미지 (한 장씩 미리 그림) */
    for (int li = 0; li < t->nl; li++) {
        if (!t->lvis[li]) continue;
        Obj *o = obj_get(jb_in(jb_fmt("%s.layer%d", id, li)));
        if (!o) continue;
        char *key = jb_fmt("tilemap:%s#%d", path, li);
        Img *im = rd_tilemap_layer(t, li, key);
        if (im) {
            o->hasTex = 1;
            o->tex.ref = im;
            o->tex.path = jb_in(key);
            o->tex.tid = NULL;
            o->tex.x1 = 0;
            o->tex.y1 = 0;
            o->tex.x2 = round(W) < 1 ? 1 : round(W);
            o->tex.y2 = round(H) < 1 ? 1 : round(H);
            o->alpha = 255;
        }
        free(key);
    }
    redraw();
    return S_OK;
}

/* ---------- 스피커 ---------- */
typedef struct SpkE {
    const char *id, *oid;
    Spk *k;
    const char *obj;
} SpkE;

static HM spks;
static SpkE **spkList;
static int nSpk;

static void spatial(void) {
    double cx = 0, cy = 0, cz = 1;
    int k = camNow(&cx, &cy, &cz);
    if (!k) {
        cx = cy = 0;
        cz = 1;
    }
    double w, h;
    rd_size(&w, &h);
    if (!w) w = 800;
    double hw = fmax(1, w / 2 / cz);
    for (int i = 0; i < nSpk; i++) {
        SpkE *s = spkList[i];
        double g = 1, pn = 0;
        Obj *so = obj_get(s->oid);
        if (!so || !live(so) || (s->obj && !obj_has(s->obj))) g = 0;
        /* obJector: 3D — 듣는 곳 = 3D 카메라 · 거리 (단위 4 마다 반) · 좌우 = 카메라 오른쪽 방향 */
        else if (s->obj && (*skf(SCN) & 8)) {
            Obj *t = obj_get(s->obj);
            if (t && t->kind == OK_F3D && t->m3) t = obj_get(t->m3->owner);
            double z = t && t->kind == OK_M3D && t->m3 ? t->m3->z : 0, px = t ? t->pos[0] : so->pos[0],
                   py = t ? t->pos[1] : so->pos[1];
            double d[3] = {px - CAM3.eye[0], py - CAM3.eye[1], z - CAM3.eye[2]},
                   f[3] = {CAM3.at[0] - CAM3.eye[0], CAM3.at[1] - CAM3.eye[1], CAM3.at[2] - CAM3.eye[2]};
            double r[3] = {-f[2], 0, f[0]}, rl = hypot(r[0], r[2]), dl = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            double D = dl / 4;
            g = 1 / (1 + D * D);
            pn = rl > 1e-9 && dl > 1e-9 ? fmax(-1, fmin(1, (d[0] * r[0] + d[2] * r[2]) / rl / dl)) : 0;
        } else if (s->obj) {
            double dx = so->pos[0] - cx, dy = so->pos[1] - cy, d = hypot(dx, dy) / hw;
            g = 1 / (1 + d * d);
            pn = fmax(-1, fmin(1, dx / hw));
        }
        au_spatial(s->k, g, pn);
    }
}

static SpkE *spkOf(const char *id, Node *n) {
    SpkE *s = hm_get(&spks, jb_in(id));
    if (!s) RT(n, "스피커 '%s' 이(가) 없습니다 (sou.setSpeaker(\"%s\"); 로 먼저 만드세요)", id, id);
    return s;
}

static const char *sndPath(const char *fid, Node *n) {
    const char *path = hm_get(&imgAlias, jb_in(fid));
    if (!path || !jb_is_aud(path))
        RT(n,
           "'%s' 은(는) 소리 이름이 아닙니다 (mag.importFile(\"소리.wav\") save as (\"%s\"); 로 먼저 이름을 붙이세요)",
           fid, fid);
    return path;
}

/* ---------- id 인자 ("<태그>" · "" = 자기 자신) ---------- */
static int tagArg(const char *name) { /* TAG_ARG — id 가 몇 번째 값인지 (-1 = 없음) */

    static const struct {
        const char *n;
        int k;
    } T_[] = {{"setTextNudge", 0},
              {"setObjNudge", 0},
              {"setObjPivot", 0},
              {"setObject", 1},
              {"setText", 2},
              {"setObjScale", 0},
              {"setObjPos", 0},
              {"moveObj", 0},
              {"moveEase", 0},
              {"nudgeObj", 0},
              {"removeObj", 0},
              {"escParent", 0},
              {"splitParent", 0},
              {"setObjLayer", 0},
              {"ascendObjLayer", 0},
              {"tagObj", 0},
              {"getVar", 0},
              {"setObjCyl", 1},
              {"setObjFan", 1},
              {"setFanAngle", 0},
              {"setFanPivot", 0},
              {"setObjAlpha", 0},
              {"setObjColor", 0},
              {"setObjOverlay", 0},
              {"setObjHue", 0},
              {"setObjSat", 0},
              {"setObjBright", 0},
              {"setGlow", 0},
              {"rotateObj", 0},
              {"setObjTexture", 0},
              {"wearTexture", 0},
              {"rotateTexture", 0},
              {"setModelPos", 0},
              {"moveModel", 0},
              {"rotateModel", 0},
              {"setRotation", 0},
              {"setModelScale", 0},
              {"applyAnime", 0},
              {"runAnime", 0},
              {"breakAnime", 0},
              {"setTxtContent", 0},
              {"disableObj", 0},
              {"enableObj", 0},
              {"setObjRenderable", 0},
              {"setObjRenderableOut", 0},
              {"setExistableScene", 1},
              {"setasButton", 0},
              {"setUi", 0},
              {"bindInput", 0},
              {"setLink", 0},
              {"setVelocity", 0},
              {"setVelocityX", 0},
              {"setVelocityY", 0},
              {"setAnchor", 0},
              {"setCollider", 2},
              {"setColider", 2},
              {"setTrigger", 2},
              {"setObjMaterialAs", 0},
              {"setCenter", 0},
              {"setMassCenter", 0},
              {"setMass", 0},
              {"push", 0},
              {"setSpin", 0},
              {NULL, 0}};

    for (int i = 0; T_[i].n; i++)
        if (!strcmp(T_[i].n, name)) return T_[i].k;
    return -1;
}

static const char *rid(const char *v) {
    return (!*v || (v[0] == '&' && !v[1])) && C.selfNow ? C.selfNow : jb_in(v);
} /* "" · "&" = 붙은 오브젝트 */

static const char *idArg(Node *c, int k, Env *env) {
    if (C.idOvNode == c->args.v[k]) return C.idOv;
    char *s = evs(c->args.v[k], env);
    const char *r = rid(s);
    free(s);
    return r;
}

static int isTagId(const char *v) {
    size_t L = strlen(v);
    return L > 2 && v[0] == '<' && v[L - 1] == '>';
}

static int gfxCallInner(Node *c, Env *env);

static int forTag(Node *c, Env *env, int k, const char *v) {
    if (!objOn) RT(c, "%s", NOOBJ);
    if (!strcmp(c->name, "getVar")) RT(c, "getVar 는 오브젝트 하나만 읽습니다 — 태그 %s 는 쓸 수 없습니다", v);
    const char *tag = jb_intern(v + 1, strlen(v) - 2);
    Obj **list = jb_alloc(sizeof(Obj *) * (NORD + 1));
    int n = 0;
    FOR_OBJ(o) for (int q = 0; q < o->ntags; q++) if (o->tags[q] == tag) {
        list[n++] = o;
        break;
    }
    Node *pn = C.idOvNode;
    const char *pv = C.idOv;
    int r = S_OK;
    for (int i = 0; i < n; i++) {
        if (obj_get(list[i]->id) != list[i]) continue;
        C.idOvNode = c->args.v[k];
        C.idOv = list[i]->id;
        r = gfxCallInner(c, env);
        C.idOvNode = pn;
        C.idOv = pv;
        if (r != S_OK) break;
    }
    free(list);
    return r;
}

static void needObj(Node *c) {
    if (!objOn) RT(c, "%s", NOOBJ);
}

static void mat12(Node *a, Env *env, double *out) {
    Value v = ev(a, env);
    if (a->chk == TY_MATRIX && (v.k != V_MAT || v.u.m->r != 1 || v.u.m->c != 2)) {
        char *k = kind_txt(v);
        RT(a, "matrix[1, 2] 행렬이 필요합니다 (항목: %s)", k);
    }
    if (v.k != V_MAT) RT(a, "matrix[1, 2] 행렬이 필요합니다");
    out[0] = v.u.m->d[0];
    out[1] = v.u.m->d[1];
    v_free(&v);
}

static double numArg(Node *a, Env *env) {
    Value v = ev(a, env);
    if (a->chk && v.k != V_NUM) {
        char *k = kind_txt(v);
        RT(a, "리스트 항목이 숫자가 아닙니다 (값: %s)", k);
    }
    double r = v.k == V_NUM ? v.u.n : NAN;
    if (a->chk == TY_INT) r = trunc(r);
    v_free(&v);
    return r;
}

static char *strArg(Node *a, Env *env) { return evs(a, env); }

static double tweenMs(Node *c, Env *env) {
    if (!c->forExpr) return 0;
    double ms = numArg(c->forExpr, env);
    if (ms < 0) {
        char *s = fmt_any(v_num(ms));
        RT(c->forExpr, "바뀌는 시간은 0 이상이어야 합니다 (받은 값: %s)", s);
    }
    return ms;
}

/* moveEase · oje.rotateObj 의 이징 종류 0 ~ 6 → 0 (이징 없음 · 고른 빠르기) · jb_ease 11 ~ 16 */
static int easeTypeAt(Node *c, Env *env, int k) {
    double e = numArg(c->args.v[k], env);
    if (!(e >= 0 && e <= 6 && e == (int)e)) {
        char *s = fmt_any(v_num(e));
        RT(c->args.v[k], "%s 의 이징 종류는 0 ~ 6 입니다 (0 = 이징 없음 · 받은 값: %s)", c->name, s);
    }
    return e == 0 ? 0 : 10 + (int)e;
}

static int easeTypeArg(Node *c, Env *env) { return easeTypeAt(c, env, 2); }

static double easeMs(Node *c, Env *env) {
    double ms = c->forExpr ? numArg(c->forExpr, env) : 1000;
    if (ms < 0) {
        char *s = fmt_any(v_num(ms));
        RT(c->forExpr, "이동 시간은 0 이상이어야 합니다 (받은 값: %s)", s);
    }
    return ms;
}

static int easeOf(Node *c, Env *env) {
    if (!c->easeExpr) return 0;
    char *v = strArg(c->easeExpr, env);
    int id = jb_ease_id(v);
    if (id < 0)
        RT(c->easeExpr, "ease 이름은 \"linear\" · \"sin\" · \"sinleft\" · \"sinright\" 중 하나입니다 (받은 값: \"%s\")",
           v);
    free(v);
    return id;
}

static void setLink(Node *c, Env *env) {
    Obj *a = objOf(idArg(c, 0, env), c);
    char *bid = strArg(c->args.v[1], env);
    if (!*bid) {
        unlinkAll(a->id);
        free(bid);
        return;
    }
    Obj *b = objOf(bid, c->args.v[1]);
    free(bid);
    if (a == b) RT(c, "오브젝트를 자기 자신과 묶을 수는 없습니다 ('%s')", a->id);
    is_add(setOf(&links, a->id, 1), b->id);
    is_add(setOf(&links, b->id, 1), a->id);
}

static int waitFrames(double n0, Env *env, Node *c) {
    int n = i32(n0);
    if (n <= 0) return S_OK;
    rt_need_async(c);
    while (n > 0) {
        rt_wait_frame();
        if (env->tk && tk_dead(env->tk)) return S_DEAD;
        if (rt_frozen_env(env->tk, env)) continue;
        n--;
    }
    C.sliceT = rt_mono();
    return S_OK;
}

static int popClosed(void *p) { return ((Pop *)p)->closed; }

static int gfxCall0(Node *c, Env *env) {
    C.selfNow = env_self(env);
    if (c->target == M_DIS || c->target == M_COL || c->target == M_MAG || c->target == M_CAN) {
        int k = tagArg(c->name);
        if (k >= 0 && k < c->args.n && C.idOvNode != c->args.v[k]) {
            char *v = evs(c->args.v[k], env);
            if (isTagId(v)) {
                int r = forTag(c, env, k, v);
                free(v);
                return r;
            }
            Node *pn = C.idOvNode;
            const char *pv = C.idOv;
            C.idOvNode = c->args.v[k];
            C.idOv = rid(v);
            free(v);
            int r = gfxCallInner(c, env);
            C.idOvNode = pn;
            C.idOv = pv;
            return r;
        }
    }
    return gfxCallInner(c, env);
}

#define IS(nm) (!strcmp(n, nm))
