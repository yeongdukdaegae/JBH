/* gfx/g03a1_scene.c — 다시 만들기 · 복제 · 귀속 · 장면 · 팝업 · 키 · 마우스
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---------- 같은 id 로 다시 만들 때 ---------- */
static Obj *keepRel(Obj *old, Obj *o) {
    if (old) {
        o->parent = old->parent;
        o->hasCol = old->hasCol;
        memcpy(o->colOff, old->colOff, sizeof o->colOff);
        memcpy(o->colSize, old->colSize, sizeof o->colSize);
        o->colE = old->colE;
        o->colGrav = old->colGrav;
        o->anchored = old->anchored;
        o->hasTrig = old->hasTrig;
        memcpy(o->trigOff, old->trigOff, sizeof o->trigOff);
        memcpy(o->trigSize, old->trigSize, sizeof o->trigSize);
        o->trigHold = old->trigHold;
        o->isTrig = old->isTrig;
        o->trigId = old->trigId;
        o->insts = old->insts;
        o->ninsts = old->ninsts;
        o->layer = old->layer;
        o->hasLayer = old->hasLayer;
        o->tags = old->tags;
        o->ntags = old->ntags;
        o->alpha = old->alpha;
        o->hasOv = old->hasOv;
        memcpy(o->ovColor, old->ovColor, 8);
        o->ovA = old->ovA;
        caCopy(o, old);
        o->hasGlow = old->hasGlow;
        memcpy(o->glowColor, old->glowColor, 8);
        o->glowS = old->glowS;
        o->off = old->off;
        o->scenes = old->scenes;
        o->nscenes = old->nscenes;
        o->hasScenes = old->hasScenes;
        o->hasTex = old->hasTex;
        o->tex = old->tex;
        o->texRot = old->texRot;
        o->angle = old->angle;
        o->colN = old->colN;
        o->colWith = old->colWith;
        o->hits = old->hits;
        old->hits = NULL;
        o->an = old->an;
        if (o->an) {
            animObjDel(old);
            animObjAdd(o);
        }
        old->an = NULL;
        o->ui = old->ui;
        o->hasPiv = old->hasPiv;
        o->piv[0] = old->piv[0];
        o->piv[1] = old->piv[1];
        o->hasNud = old->hasNud;
        o->nud[0] = old->nud[0];
        o->nud[1] = old->nud[1];
        o->btn = old->btn;
        memcpy(o->btnSeen, old->btnSeen, sizeof o->btnSeen);
        o->relSeen = old->relSeen;
        memcpy(o->bst, old->bst, sizeof o->bst);
        o->cam = old->cam;
        o->zoom = old->zoom;
        o->follow = old->follow;
        o->spk = old->spk;
        o->rAny = old->rAny;
        if (!o->soft) {
            o->soft = old->soft;
            old->soft = NULL;
            softBox(o);
        }
        if (o->soft) softAny = 1;
        shiftKids(o->id, o->pos[0] - old->pos[0], o->pos[1] - old->pos[1], NULL);
    }
    if (o->hasCol) physKick(o);
    return o;
}

static void velNew(Obj *o, Obj *old) {
    if (old) {
        o->vel[0] = old->vel[0];
        o->vel[1] = old->vel[1];
    }
}

/* 부채꼴 점 — 꼭짓점 (0, 0) + 호 위의 점 (5도마다) · 반지름은 pbase 기준이라 setObjScale 로 키워도 같이 늘어남 */
static void fanBuild(Obj *o) {
    double r = o->pbase[0] / 2, a = o->fan[1], c0 = (o->fan[2] - a / 2) * D2R;
    int k = (int)ceil(a / 5);
    if (k < 2) k = 2;
    free(o->pts);
    o->npts = k + 2;
    o->pts = jb_alloc(sizeof(double) * 2 * o->npts);
    o->pts[0][0] = o->pts[0][1] = 0;
    for (int i = 0; i <= k; i++) {
        double t = c0 + a * D2R * i / k;
        o->pts[i + 1][0] = r * cos(t);
        o->pts[i + 1][1] = r * sin(t);
    }
}

static void camName(const char *id, Node *n) {
    if (!strncmp(id, "cam.", 4))
        RT(n, "'cam.' 으로 시작하는 이름은 카메라 전용입니다 ('%s') — 카메라는 seo.setCam(\"이름\"); 으로 만드세요",
           id);
    if (!strncmp(id, "spk.", 4))
        RT(n, "'spk.' 으로 시작하는 이름은 스피커 전용입니다 ('%s') — 스피커는 sou.setSpeaker(\"이름\"); 으로 만드세요",
           id);
}

/* cloneObj 의 새 id: 꼴 안의 %count% = 그 꼴로 만든 순서 (1 부터 · 이미 있는 id 는 건너뜀 · 지운 복제본의 번호는 다시
 * 쓰지 않음) */
static const char *cloneId(const char *fmt) {
    static struct {
        const char *f;
        int n;
    } *tab;

    static int nt, ct;
    if (!strstr(fmt, "%count%")) return fmt;
    fmt = jb_in(fmt);
    int k = 0;
    while (k < nt && tab[k].f != fmt) k++;
    if (k == nt) {
        if (nt == ct) {
            ct = ct ? ct * 2 : 8;
            tab = realloc(tab, sizeof *tab * ct);
        }
        tab[nt].f = fmt;
        tab[nt++].n = 0;
    }
    for (;;) {
        char num[16];
        snprintf(num, sizeof num, "%d", ++tab[k].n);
        size_t nl = strlen(num);
        char *b = jb_alloc(strlen(fmt) * 2 + 16), *w = b; /* 숫자 (10 자리) 가 %count% (7) 보다 길 수 있음 */
        for (const char *r = fmt; *r;)
            if (!strncmp(r, "%count%", 7)) {
                memcpy(w, num, nl);
                w += nl;
                r += 7;
            } else *w++ = *r++;
        *w = 0;
        const char *id = jb_in(b);
        free(b);
        if (!obj_has(id)) return id;
    }
}

static void setPos(Obj *o, const double *m) {
    if (o->pos[0] == m[0] && o->pos[1] == m[1]) return;
    movePos(o, m[0], m[1]);
    redraw();
}

static void setScale(Obj *o, const double *m) {
    if (o->scale[0] == m[0] && o->scale[1] == m[1]) return;
    o->scale[0] = m[0];
    o->scale[1] = m[1];
    redraw();
}

/* ---------- 귀속 (BelongObj) · 장면 코드 ---------- */
static void adopt(Obj *o) {
    const char *s = C.selfNow;
    if (!s || s == o->id || o->parent || !obj_has(s)) return;
    o->parent = s;
    is_add(setOf(&kids, s, 1), o->id);
}

static Slot *instSlot(Obj *o, const char *name) {
    for (int i = 0; i < o->ninsts; i++) {
        Inst *in = o->insts[i];
        for (int q = 0; q < in->env->n; q++)
            if (in->env->s[q]->name == name) return in->env->s[q];
        /* private 은 obj.id 로 못 찾음 */
        for (int r = 0; r < in->env->nrun; r++) {
            Env *re = in->env->runEnvs[r];
            for (int q = 0; q < re->n; q++)
                if (re->s[q]->name == name && !re->s[q]->priv) return re->s[q];
        }
    }
    return NULL;
}

static Inst *initInst(Obj *o, const char *path) {
    for (int i = 0; i < o->ninsts; i++)
        if (!strcmp(o->insts[i]->path, path)) return NULL;
    Inst *in = jb_calloc(sizeof(Inst));
    in->path = path;
    in->tk = jb_calloc(sizeof(Tk));
    in->env = env_new(NULL);
    in->env->hasSelf = 1;
    in->env->self = o->id;
    in->env->tk = in->tk;
    o->insts = jb_realloc(o->insts, sizeof(Inst *) * (o->ninsts + 1));
    o->insts[o->ninsts++] = in;
    rt_sys("⊕ %s → obj.%s", path, o->id);
    const char *prev = C.selfNow;
    Module *m = task_by_path(path);
    C.selfNow = o->id;
    rt_module_vars(m, in->env); /* jaw.extends 부모의 변수부터 */
    C.selfNow = prev;
    return in;
}

typedef struct {
    NodeList *body;
    Env *env;
} IR;

static void instRun(void *a) {
    IR r = *(IR *)a;
    free(a);
    C.selfNow = env_self(r.env);
    rt_run_body_thread(r.body, r.env);
}

static void startInst(Obj *o, Inst *in) {
    Module *m = task_by_path(in->path);
    int rb = 0;
    for (int i = 0; i < m->ast.n; i++)
        if (m->ast.v[i]->k == N_RUN && m->ast.v[i]->str && *m->ast.v[i]->str) rb = 1;
    for (int i = 0; i < m->ast.n; i++) {
        /* run belongClass = 클래스가 생길 때만 */
        Node *r = m->ast.v[i];
        if (r->k != N_RUN || (r->str && !*r->str)) continue;
        if (r->clo && !o->clo) continue; /* run isCloned = 복제본에서만 */
        /* run belongObj 가 있는 파일: 그 오브젝트의 run 만 (나머지 run 은 처음에 한 번) */
        if (rb && (!r->str || strcmp(r->str, r->clo ? o->clo : o->id))) continue;
        Env *renv = rt_run_env(in->env, r, m);
        env_add_run(in->env, renv);
        IR *a = jb_alloc(sizeof *a);
        a->body = &r->body;
        a->env = renv;
        const char *prev = C.selfNow;
        rt_spawn_now(instRun, a);
        C.selfNow = prev;
    }
}

/* 복제: 원본의 var private 지금 값을 새 Inst 에 적어 둠 — 선언이 실행될 때 처음 값 대신 씀 (그 뒤로는 따로) */
static void privSeed(Inst *in, const Inst *si) {
    for (int r = 0; r < si->env->nrun; r++) {
        Env *e = si->env->runEnvs[r];
        const Tk *t = e->tk;
        for (int q = 0; q < e->n; q++) {
            Slot *s = e->s[q];
            if (!s || !s->priv || s->v.k == V_FN) continue;
            Node *d = NULL;
            for (int k = 0; t && k < t->nprivDone; k++)
                if (t->privDone[k]->name == s->name) d = t->privDone[k];
            in->tk->seed = jb_realloc(in->tk->seed, sizeof(PrivSeed) * (in->tk->nseed + 1));
            in->tk->seed[in->tk->nseed++] = (PrivSeed){d, s->name, s->ty, {s->dims[0], s->dims[1]}, v_copy(s->v)};
        }
    }
}

static int spawnDepth;

static void born(Obj *o, Node *n) {
    if (n && !o->srcFile) {
        o->srcFile = n->file;
        o->srcLine = n->line;
    }
    /* obJector (3D) 장면: oje. 로 만든 2D 는 UI · dis. 로 만든 2D 는 3D 위 2D 층 (2D 장면과 같게 · 카메라 · 충돌) */
    if ((*skf(SCN) & 8) && o->kind < OK_M3D && !(n && !n->oje && n->target == M_DIS)) o->ui = 1;
    if (sceneOn && !o->hasScenes) scenesSet1(o, curScene);
    adopt(o);
    rt_class_obj(o->id, 1);
    Belong *b = NULL;
    for (int i = 0; i < P.nbelongs; i++)
        if (!strcmp(P.belongs[i].id, o->id)) b = &P.belongs[i];
    if (!b) return;
    if (spawnDepth >= 64) RT(n, "귀속된 파일이 오브젝트를 너무 깊게 연달아 만들고 있습니다");
    spawnDepth++;
    Inst **made = jb_alloc(sizeof(Inst *) * (b->n + 1));
    int nm = 0;
    for (int i = 0; i < b->n; i++) {
        Inst *in = initInst(o, b->files[i]);
        if (in) {
            if (PIP_IN >= 0) in->tk->scn = curScene + 1;
            made[nm++] = in;
        }
    }
    for (int i = 0; i < nm; i++)
        if (!made[i]->tk->dead) startInst(o, made[i]);
    free(made);
    spawnDepth--;
}

static void runSceneCodeTo(const char *name, Tk ***L, int *nL, int scn);

static void runSceneCode(const char *name) { runSceneCodeTo(name, &sceneInsts, &nSceneInsts, 0); }

/* scn = 장면 칸이면 그 장면 + 1 (그 run 의 명령은 칸 장면 안에서) */
static void runSceneCodeTo(const char *name, Tk ***L, int *nL, int scn) {
    if (!name || !*name) return;
    Belong *b = NULL;
    for (int i = 0; i < P.nsceneBelongs; i++)
        if (!strcmp(P.sceneBelongs[i].id, name)) b = &P.sceneBelongs[i];
    if (!b) return;
    for (int i = 0; i < b->n; i++) {
        Module *m = task_by_path(b->files[i]);
        Tk *tk = jb_calloc(sizeof(Tk));
        tk->scn = scn;
        Env *env = env_new(NULL);
        env->tk = tk;
        *L = jb_realloc(*L, sizeof(Tk *) * (*nL + 1));
        (*L)[(*nL)++] = tk;
        rt_sys("⊕ %s → 장면 %s", b->files[i], name);
        const char *prev = C.selfNow;
        rt_module_vars(m, env);
        for (int q = 0; q < m->ast.n; q++) {
            Node *r = m->ast.v[q];
            if (r->k != N_RUN || r->str) continue;
            Env *renv = rt_run_env(env, r, m);
            free(renv->dc);
            renv->dc = NULL;
            IR *a = jb_alloc(sizeof *a);
            a->body = &r->body;
            a->env = renv;
            rt_spawn_now(instRun, a);
        }
        C.selfNow = prev;
        if (tk->dead) break;
    }
}

static void leaveScene(void) {
    for (int i = 0; i < nSceneInsts; i++) sceneInsts[i]->dead = 1;
    nSceneInsts = 0;
}

int rt_frozen_env(Tk *tk, Env *env) {
    if (tk && tk_paused(tk)) return 1; /* jaw.freezeRun · 팝업 장면 — 기다림 (wait) 시간도 멈춤 */
    if (!nPop) return 0;
    const char *s = env ? env_self(env) : NULL;
    if (s) {
        Obj *o = obj_get(s);
        if (o && !live(o)) return 1;
    }
    return 0;
}

static int liveOrGone(void *p) {
    Obj *o = obj_get((const char *)p);
    return !o || live(o);
}

int gfx_seq_gate(Env *env) {
    if (!(offOn || sceneOn)) return S_OK;
    const char *s = env_self(env);
    if (!s) return S_OK;
    Obj *so = obj_get(s);
    if (so && !live(so)) {
        while (!liveOrGone((void *)s)) {
            if (env->tk && tk_dead(env->tk)) return S_DEAD;
            rt_wait_frame();
        }
        C.sliceT = rt_mono();
    }
    return S_OK;
}

Slot *gfx_pslot(const char *name, Env *env, Node *n) {
    const char *self = env_self(env);
    if (!self) RT(n, "부모 변수 '%s' 은(는) 오브젝트에 귀속되어 실행될 때만 쓸 수 있습니다", name);
    Obj *me = obj_get(self);
    int k = 0;
    for (const char *pid = me ? me->parent : NULL; pid && k < 256; k++) {
        Obj *po = obj_get(pid);
        if (!po) break;
        Slot *sl = instSlot(po, name);
        if (sl) return sl;
        pid = po->parent;
    }
    RT(n, "'%s' 을(를) 찾을 수 없습니다 — 부모 오브젝트들에 귀속된 파일에 이 변수가 없습니다 (지금 부모: %s)", name,
       me && me->parent ? me->parent : "없음");
    return NULL;
}

Slot *gfx_ovslot(Node *e, Env *env) {
    (void)env;
    Obj *o = objOf(e->id, e);
    Slot *sl = instSlot(o, e->name);
    if (sl) return sl;
    RT(e,
       "오브젝트 '%s' 에 변수 '%s' 이(가) 아직 없습니다 (귀속된 파일이 실행되지 않았거나, run{ } 안의 그 var 줄까지 아직 오지 않았습니다)",
       o->id, e->name);
    return NULL;
}

/* ---------- 객체지향: 메서드 (hero.iceTea() · <태그>.iceTea()) ---------- */
void gfx_need_obj(Node *c) {
    if (!objOn) RT(c, "%s", NOOBJ);
} /* 메서드 값 (hero.heal) 을 부를 때 */

int gfx_method_targets(Node *c, Env *env, const char ***ids) {
    (void)env;
    if (!objOn) RT(c, "%s", NOOBJ);
    if (!c->tagCall) {
        Obj *o = objOf(c->lib, c);
        *ids = jb_alloc(sizeof(char *));
        (*ids)[0] = o->id;
        return 1;
    }
    const char *tag = jb_intern(c->lib + 1, strlen(c->lib) - 2);
    *ids = jb_alloc(sizeof(char *) * (NORD + 1));
    int n = 0;
    /* 꺼진 (disableObj · 다른 장면) 오브젝트는 건너뜀 */
    FOR_OBJ(o) {
        if (!live(o)) continue;
        for (int q = 0; q < o->ntags; q++)
            if (o->tags[q] == tag) {
                (*ids)[n++] = o->id;
                break;
            }
    }
    return n;
}

Env *gfx_method_find(const char *id, const char *name, Node **def) {
    Obj *o = obj_get(id);
    if (!o) return NULL;
    for (int i = 0; i < o->ninsts; i++) {
        Module *m = task_by_path(o->insts[i]->path);
        int k = 0;
        for (; m && k < 64; m = m->ext, k++)
            for (int q = 0; q < m->nfuncs; q++)
                if (!strcmp(m->funcs[q]->name, name)) {
                    *def = m->funcs[q];
                    return o->insts[i]->env;
                }
    }
    return NULL;
}

int gfx_obj_live(const char *id) { return objOn && id && obj_get(jb_in(id)) != NULL; }

int gfx_belong(Node *c, Env *env) {
    if (strcmp(c->name, "BelongObj") || env_self(env)) return S_OK;
    if (!objOn) RT(c, "%s", NOOBJ);
    Obj *o = objOf(c->args.v[0]->str, c);
    Env *root = env;
    while (root->p) root = root->p;
    /* (3단계) 컴파일된 몸통이 귀속을 다시 봄 */
    root->hasSelf = 1;
    root->self = o->id;
    C.selfNow = o->id;
    {
        extern int JBC_BGEN;
        JBC_BGEN++;
    }
    int has = 0;
    for (int i = 0; i < o->ninsts; i++)
        if (o->insts[i]->env == root) has = 1;
    if (!has) {
        Inst *in = jb_calloc(sizeof(Inst));
        in->path = c->file;
        in->env = root;
        in->tk = jb_calloc(sizeof(Tk));
        in->rt = 1;
        o->insts = jb_realloc(o->insts, sizeof(Inst *) * (o->ninsts + 1));
        o->insts[o->ninsts++] = in;
    }
    rt_sys("⊕ %s → obj.%s (실행 중 귀속)", c->file, o->id);
    return S_OK;
}

/* ---------- 팝업 장면 ---------- */
static void camSave(Pop *f) {
    Obj *o = obj_get(ID_CAM_DEFAULT);
    f->hasCam = o != NULL;
    if (o) {
        f->camPos[0] = o->pos[0];
        f->camPos[1] = o->pos[1];
        f->camZoom = o->zoom;
        f->camFollow = o->follow;
    }
}

static void camLoad(Pop *f) {
    Obj *o = obj_get(ID_CAM_DEFAULT);
    if (!o || !f->hasCam) return;
    movePos(o, f->camPos[0], f->camPos[1]);
    o->zoom = f->camZoom;
    o->follow = f->camFollow;
}

static void camDefault(void) {
    if (!camOn) return;
    Obj *o = obj_get(ID_CAM_DEFAULT);
    if (!o) {
        o = obj_new(ID_CAM_DEFAULT, OK_NONE);
        o->cam = 1;
        o->zoom = 1;
        obj_set(o);
        camOrder = jb_realloc(camOrder, sizeof(char *) * (nCamOrder + 1));
        memmove(camOrder + 1, camOrder, sizeof(char *) * nCamOrder);
        camOrder[0] = o->id;
        nCamOrder++;
    }
    An *a = animOf(o->id);
    if (a) animEnd(a);
    o->zoom = 1;
    o->follow = NULL;
    scenesSet1(o, -1);
    movePos(o, 0, 0);
}

static Pop *popOpen(int k, const char *nm) {
    Pop *f = jb_calloc(sizeof(Pop));
    f->scene = curScene;
    f->insts = sceneInsts;
    f->n = nSceneInsts;
    f->at = perf_now();
    camSave(f);
    for (int i = 0; i < f->n; i++) f->insts[i]->paused = 1;
    popStack = jb_realloc(popStack, sizeof(Pop *) * (nPop + 1));
    popStack[nPop++] = f;
    sceneInsts = NULL;
    nSceneInsts = 0;
    curScene = k;
    camDefault();
    sceneBg();
    rt_sys("⧉ 팝업 장면 %s", nm);
    redraw();
    physStart();
    runSceneCode(nm);
    return f;
}

static void popClose(Pop *f, int toScene) {
    double dur = perf_now() - f->at;
    leaveScene();
    for (int i = 0; i < nAn; i++)
        if (anims[i]->active) {
            Obj *o = obj_get(anims[i]->id);
            if (o && !live(o)) anims[i]->start += dur;
        }
    for (int i = 0; i < nTw; i++)
        if (tweens[i]->active && !live(tweens[i]->o)) tweens[i]->start += dur;
    for (int i = 0; i < nAnimObjs; i++)
        if (animObjs[i]->an && !live(animObjs[i])) animObjs[i]->an->start += dur;
    if (toScene) {
        curScene = f->scene;
        sceneInsts = f->insts;
        nSceneInsts = f->n;
        camLoad(f);
        sceneBg();
    }
    for (int i = 0; i < f->n; i++) {
        f->insts[i]->paused = 0;
        if (!toScene) f->insts[i]->dead = 1;
    }
    f->closed = 1;
}

static void popAll(void) {
    while (nPop) popClose(popStack[--nPop], 0);
}

/* ---------- 키 · 버튼 · 마우스 ---------- */
static IdSet vHeld;
static HM vTap; /* 키 → 프레임 + 1 */

void in_virtual_key(const char *k, int mode) {
    const char *ik = jb_in(k);
    if (mode == 0) hm_put(&vTap, ik, (void *)(intptr_t)(RT_FRAME + 1));
    else if (mode == 1) is_add(&vHeld, ik);
    else {
        is_del(&vHeld, ik);
        hm_put(&vTap, ik, NULL);
    }
}

static int inObj(Obj *o, double x, double y);

int key_on(const char *n0) {
    char kb[64];
    key_canon(n0, kb, sizeof kb);
    const char *n = jb_in(kb);
    intptr_t t = (intptr_t)hm_get(&vTap, n);
    if (is_has(&vHeld, n) || (t && RT_FRAME <= t - 1 + 1)) return 1;
    if (in_key(n)) return 1;
    IdSet *bs = setOf(&keyBinds, n, 0);
    if (bs)
        for (int i = 0; i < bs->n; i++) {
            Obj *o = obj_get(bs->v[i]);
            if (!o || !live(o)) continue;
            if (o->kind == OK_TEXT) fitText(o);
            double(*pp)[3];
            int np = in_pointers(0, &pp);
            for (int q = 0; q < np; q++) {
                double wx, wy;
                toW(pp[q][1], pp[q][2], &wx, &wy);
                if (inObj(o, wx, wy)) return 1;
            }
            Click *ck;
            int nc = in_clicks(0, &ck);
            for (int q = 0; q < nc; q++) {
                if (RT_FRAME > ck[q].f + 1) continue;
                double wx, wy;
                toW(ck[q].dx, ck[q].dy, &wx, &wy);
                if (inObj(o, wx, wy)) return 1;
            }
        }
    return 0;
}
struct Obj *rd_pick3d(double ux, double uy, struct Obj **model);
static int inObj(Obj *o, double x, double y);

static int touchHit(Obj *o, double x,
                    double y) { /* 묶음 (body 3): 누른 모델이 그 묶음 (하위 묶음 포함) 에 들어 있으면 */
    if (o->kind == OK_M3D && o->m3 && o->m3->grp) {
        double cx, cy, cz;
        if (camNow(&cx, &cy, &cz)) {
            x = (x - cx) * cz;
            y = (y - cy) * cz;
        }
        Obj *m = NULL;
        rd_pick3d(x, y, &m);
        for (; m && m->m3; m = m->m3->gpar)
            if (m == o) return 1;
        return 0;
    }
    return inObj(o, x, y);
}

static int inObj(Obj *o, double x, double y) {
    /* 3D: 화면 좌표로 되돌려 가장 앞의 면 (그린 삼각형) — SeongBin 카메라는 3D 카메라를 움직이므로 */
    if (o->kind == OK_M3D || o->kind == OK_F3D) {
        double cx, cy, cz;
        if (camNow(&cx, &cy, &cz)) {
            x = (x - cx) * cz;
            y = (y - cy) * cz;
        }
        Obj *m = NULL, *f = rd_pick3d(x, y, &m);
        return f == o || m == o;
    }
    if (o->ui) {
        double cx, cy, cz;
        if (camNow(&cx, &cy, &cz)) {
            x = (x - cx) * cz;
            y = (y - cy) * cz;
        }
    }
    double dx = x - o->pos[0], dy = y - o->pos[1], hw = fabs(o->scale[0]) / 2,
           hh = (o->kind == OK_TEXT ? textH(o) : fabs(o->scale[1])) / 2;
    dx -= nudX(o);
    dy -= nudY(o);
    if (o->angle) {
        double r = o->angle * D2R, c = cos(r), s = sin(r), rx = dx * c + dy * s;
        dy = -dx * s + dy * c;
        dx = rx;
    }
    if (o->kind == OK_CIRCLE) return hw > 0 && hh > 0 && (dx * dx) / (hw * hw) + (dy * dy) / (hh * hh) <= 1;
    if (o->kind == OK_POLY) {
        double fx = o->scale[0] / o->pbase[0], fy = o->scale[1] / o->pbase[1];
        int inn = 0;
        for (int i = 0, j = o->npts - 1; i < o->npts; j = i++) {
            double ax = o->pts[i][0] * fx, ay = o->pts[i][1] * fy, bx = o->pts[j][0] * fx, by = o->pts[j][1] * fy;
            if ((ay > dy) != (by > dy) && dx < (bx - ax) * (dy - ay) / (by - ay) + ax) inn = !inn;
        }
        return inn;
    }
    return fabs(dx) <= hw && fabs(dy) <= hh;
}

static void btnTrack(Obj *o, int b) { /* b: 0 왼쪽 · 1 오른쪽 단추 */
    if (!o->bst[b]) o->bst[b] = jb_calloc(sizeof(BtnSt));
    BtnSt *st = o->bst[b];
    int lv = live(o);
    PtrEv *L;
    int nl = in_ptrlog(b, &L);
    int i0 = nl;
    while (i0 > 0 && L[i0 - 1].s > st->s) i0--;
    for (int i = i0; i < nl; i++) {
        PtrEv *e = &L[i];
        st->s = e->s;
        if (e->t <= o->relSeen) continue;
        int hi = -1;
        for (int q = 0; q < st->nheld; q++)
            if (st->held[q].id == e->id) hi = q;
        int was = hi >= 0 ? st->held[hi].on : 0, now = 0;
        if (lv) {
            double wx, wy;
            toW(e->x, e->y, &wx, &wy);
            now = inObj(o, wx, wy);
        }
        if (e->k == 'd' || e->k == 'm') {
            if (e->k == 'm' && was && !now && st->nrel < 64) st->rel[st->nrel++] = e->t;
            if (hi < 0 && st->nheld < 16) {
                hi = st->nheld++;
                st->held[hi].id = e->id;
            }
            if (hi >= 0) st->held[hi].on = now;
        } else {
            if (was && st->nrel < 64) st->rel[st->nrel++] = e->t;
            if (hi >= 0) {
                st->held[hi] = st->held[--st->nheld];
            }
        }
    }
    double(*pp)[3];
    int np = in_pointers(b, &pp);
    for (int q = 0; q < np; q++) {
        int id = (int)pp[q][0], now = 0;
        if (lv) {
            double wx, wy;
            toW(pp[q][1], pp[q][2], &wx, &wy);
            now = inObj(o, wx, wy);
        }
        int hi = -1;
        for (int z = 0; z < st->nheld; z++)
            if (st->held[z].id == id) hi = z;
        if (hi >= 0 && st->held[hi].on && !now && st->nrel < 64) st->rel[st->nrel++] = perf_now();
        if (hi < 0 && st->nheld < 16) {
            hi = st->nheld++;
            st->held[hi].id = id;
        }
        if (hi >= 0) st->held[hi].on = now;
    }
    for (int z = 0; z < st->nheld; z++) {
        int keep = 0;
        for (int q = 0; q < np; q++)
            if ((int)pp[q][0] == st->held[z].id) keep = 1;
        if (!keep) {
            st->held[z--] = st->held[--st->nheld];
        }
    }
}

static Obj *selfObj(Env *env, Node *n) {
    const char *s = env_self(env);
    if (!s)
        RT(n,
           "id 없는 obj.속성 은 오브젝트에 귀속되어 실행될 때만 쓸 수 있습니다 — 아직 귀속되지 않았습니다 (dis.BelongObj(\"id\"); 줄을 먼저 실행하세요)");
    return objOf(s, n);
}

static Obj *objT(Node *tg, Env *env) { return tg->id ? objOf(tg->id, tg) : selfObj(env, tg); }

static const char *textOf(Obj *o, Node *n) {
    if (o->kind != OK_TEXT)
        RT(n, "'%s' 은(는) 글자 오브젝트가 아니라 Text 가 없습니다 (dis.setText 로 만든 오브젝트만)", o->id);
    return o->text;
}

static Value matv(const double *d) {
    Value m = v_mat(1, 2);
    m.u.m->d[0] = d[0];
    m.u.m->d[1] = d[1];
    return m;
}

/* 3D 모델의 속도 = jook 몸의 속도 (x · y) */
static double *propMat(Obj *o, int key) {
    return key == K_POS ? o->pos : key == K_SCALE ? o->scale : o->kind == OK_M3D && o->m3 ? o->m3->bvel : o->vel;
}

/* 컴파일된 코드: obj.id.Xpos 등 — 이름 찾기를 자리마다 기억 (오브젝트 목록이 바뀌면 다시) */
double gfx_okeep(Node *e, Env *env, int i, void **co, unsigned *cg) {
    Obj *o = (Obj *)*co;
    unsigned g = gfx_obj_gen();
    if (!o || *cg != g) {
        o = objT(e, env);
        if (e->id && e->id[0] && strcmp(e->id, "&") && e->id[0] != '<') {
            *co = o;
            *cg = g;
        }
    }
    if (o->kind == OK_TEXT) fitText(o);
    return propMat(o, e->key)[i];
}

double *gfx_objmat(Node *e, Env *env, int *r, int *c) {
    Obj *o = objT(e, env);
    if (o->kind == OK_TEXT) fitText(o);
    *r = 1;
    *c = 2;
    if (e->key != K_POS && e->key != K_SCALE && e->key != K_VEL) RT(e, "[행, 열] 은 행렬에만 쓸 수 있습니다");
    return propMat(o, e->key);
}

void gfx_eassign_obj(Node *target, Env *env, int k, double v, double old) {
    Obj *o = objT(target, env);
    if (target->key == K_VEL) physKick(o);
    else {
        if (target->key == K_POS) shiftKids(o->id, k == 0 ? v - old : 0, k == 1 ? v - old : 0, NULL);
        redraw();
    }
}
