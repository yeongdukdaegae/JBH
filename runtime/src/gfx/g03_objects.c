/* gfx/g03_objects.c — 다시 만들기 · 귀속 · 장면 · 메서드 · 팝업 · 키 · 마우스 · 값 (gfx_value) · 타일맵 · 스피커 · id 인자
 * gfx.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- 같은 id 로 다시 만들 때 ---------- */
static Obj *keepRel(Obj *old, Obj *o) {
    if (old) {
        o->parent = old->parent; o->hasCol = old->hasCol; memcpy(o->colOff, old->colOff, sizeof o->colOff); memcpy(o->colSize, old->colSize, sizeof o->colSize); o->colE = old->colE; o->colGrav = old->colGrav;
        o->anchored = old->anchored; o->hasTrig = old->hasTrig; memcpy(o->trigOff, old->trigOff, sizeof o->trigOff); memcpy(o->trigSize, old->trigSize, sizeof o->trigSize); o->trigHold = old->trigHold;
        o->isTrig = old->isTrig; o->trigId = old->trigId; o->insts = old->insts; o->ninsts = old->ninsts; o->layer = old->layer; o->hasLayer = old->hasLayer;
        o->tags = old->tags; o->ntags = old->ntags; o->alpha = old->alpha; o->hasOv = old->hasOv; memcpy(o->ovColor, old->ovColor, 8); o->ovA = old->ovA; caCopy(o, old);
        o->hasGlow = old->hasGlow; memcpy(o->glowColor, old->glowColor, 8); o->glowS = old->glowS; o->off = old->off;
        o->scenes = old->scenes; o->nscenes = old->nscenes; o->hasScenes = old->hasScenes; o->hasTex = old->hasTex; o->tex = old->tex; o->texRot = old->texRot; o->angle = old->angle;
        o->colN = old->colN; o->colWith = old->colWith; o->hits = old->hits; old->hits = NULL; o->an = old->an; if (o->an) { animObjDel(old); animObjAdd(o); } old->an = NULL;
        o->ui = old->ui; o->hasPiv = old->hasPiv; o->piv[0] = old->piv[0]; o->piv[1] = old->piv[1]; o->hasNud = old->hasNud; o->nud[0] = old->nud[0]; o->nud[1] = old->nud[1]; o->btn = old->btn; o->btnSeen = old->btnSeen; o->relSeen = old->relSeen; o->bst = old->bst;
        o->cam = old->cam; o->zoom = old->zoom; o->follow = old->follow; o->spk = old->spk; o->rAny = old->rAny;
        if (!o->soft) { o->soft = old->soft; old->soft = NULL; softBox(o); } if (o->soft) softAny = 1;
        shiftKids(o->id, o->pos[0] - old->pos[0], o->pos[1] - old->pos[1], NULL);
    }
    if (o->hasCol) physKick(o);
    return o;
}
static void velNew(Obj *o, Obj *old) { if (old) { o->vel[0] = old->vel[0]; o->vel[1] = old->vel[1]; } }
/* 부채꼴 점 — 꼭짓점 (0, 0) + 호 위의 점 (5도마다) · 반지름은 pbase 기준이라 setObjScale 로 키워도 같이 늘어남 */
static void fanBuild(Obj *o) {
    double r = o->pbase[0] / 2, a = o->fan[1], c0 = (o->fan[2] - a / 2) * D2R; int k = (int)ceil(a / 5); if (k < 2) k = 2;
    free(o->pts); o->npts = k + 2; o->pts = jb_alloc(sizeof(double) * 2 * o->npts);
    o->pts[0][0] = o->pts[0][1] = 0;
    for (int i = 0; i <= k; i++) { double t = c0 + a * D2R * i / k; o->pts[i + 1][0] = r * cos(t); o->pts[i + 1][1] = r * sin(t); }
}
static void camName(const char *id, Node *n) {
    if (!strncmp(id, "cam.", 4)) RT(n, "'cam.' 으로 시작하는 이름은 카메라 전용입니다 ('%s') — 카메라는 seo.setCam(\"이름\"); 으로 만드세요", id);
    if (!strncmp(id, "spk.", 4)) RT(n, "'spk.' 으로 시작하는 이름은 스피커 전용입니다 ('%s') — 스피커는 sou.setSpeaker(\"이름\"); 으로 만드세요", id);
}
/* cloneObj 의 새 id: 꼴 안의 %count% = 그 꼴로 만든 순서 (1 부터 · 이미 있는 id 는 건너뜀 · 지운 복제본의 번호는 다시 쓰지 않음) */
static const char *cloneId(const char *fmt) {
    static struct { const char *f; int n; } *tab; static int nt, ct;
    if (!strstr(fmt, "%count%")) return fmt;
    fmt = jb_in(fmt);
    int k = 0; while (k < nt && tab[k].f != fmt) k++;
    if (k == nt) { if (nt == ct) { ct = ct ? ct * 2 : 8; tab = realloc(tab, sizeof *tab * ct); } tab[nt].f = fmt; tab[nt++].n = 0; }
    for (;;) {
        char num[16]; snprintf(num, sizeof num, "%d", ++tab[k].n); size_t nl = strlen(num);
        char *b = jb_alloc(strlen(fmt) * 2 + 16), *w = b;   /* 숫자 (10 자리) 가 %count% (7) 보다 길 수 있음 */
        for (const char *r = fmt; *r; ) if (!strncmp(r, "%count%", 7)) { memcpy(w, num, nl); w += nl; r += 7; } else *w++ = *r++;
        *w = 0; const char *id = jb_in(b); free(b);
        if (!obj_has(id)) return id;
    }
}
static void setPos(Obj *o, const double *m) { if (o->pos[0] == m[0] && o->pos[1] == m[1]) return; movePos(o, m[0], m[1]); redraw(); }
static void setScale(Obj *o, const double *m) { if (o->scale[0] == m[0] && o->scale[1] == m[1]) return; o->scale[0] = m[0]; o->scale[1] = m[1]; redraw(); }

/* ---------- 귀속 (BelongObj) · 장면 코드 ---------- */
static void adopt(Obj *o) {
    const char *s = C.selfNow;
    if (!s || s == o->id || o->parent || !obj_has(s)) return;
    o->parent = s; is_add(setOf(&kids, s, 1), o->id);
}
static Slot *instSlot(Obj *o, const char *name) {
    for (int i = 0; i < o->ninsts; i++) {
        Inst *in = o->insts[i];
        for (int q = 0; q < in->env->n; q++) if (in->env->s[q]->name == name) return in->env->s[q];
        for (int r = 0; r < in->env->nrun; r++) { Env *re = in->env->runEnvs[r]; for (int q = 0; q < re->n; q++) if (re->s[q]->name == name && !re->s[q]->priv) return re->s[q]; }   /* private 은 obj.id 로 못 찾음 */
    }
    return NULL;
}
static Inst *initInst(Obj *o, const char *path) {
    for (int i = 0; i < o->ninsts; i++) if (!strcmp(o->insts[i]->path, path)) return NULL;
    Inst *in = jb_calloc(sizeof(Inst)); in->path = path; in->tk = jb_calloc(sizeof(Tk)); in->env = env_new(NULL);
    in->env->hasSelf = 1; in->env->self = o->id; in->env->tk = in->tk;
    o->insts = jb_realloc(o->insts, sizeof(Inst*) * (o->ninsts + 1)); o->insts[o->ninsts++] = in;
    rt_sys("⊕ %s → obj.%s", path, o->id);
    const char *prev = C.selfNow;
    Module *m = task_by_path(path);
    C.selfNow = o->id; rt_module_vars(m, in->env);   /* jaw.extends 부모의 변수부터 */
    C.selfNow = prev;
    return in;
}
typedef struct { NodeList *body; Env *env; } IR;
static void instRun(void *a) { IR r = *(IR *)a; free(a); C.selfNow = env_self(r.env); rt_run_body_thread(r.body, r.env); }
static void startInst(Obj *o, Inst *in) {
    Module *m = task_by_path(in->path); int rb = 0; for (int i = 0; i < m->ast.n; i++) if (m->ast.v[i]->k == N_RUN && m->ast.v[i]->str && *m->ast.v[i]->str) rb = 1;
    for (int i = 0; i < m->ast.n; i++) {
        Node *r = m->ast.v[i]; if (r->k != N_RUN || (r->str && !*r->str)) continue;   /* run belongClass = 클래스가 생길 때만 */
        if (r->clo && !o->clo) continue;   /* run isCloned = 복제본에서만 */
        if (rb && (!r->str || strcmp(r->str, r->clo ? o->clo : o->id))) continue;   /* run belongObj 가 있는 파일: 그 오브젝트의 run 만 (나머지 run 은 처음에 한 번) */
        Env *renv = rt_run_env(in->env, r, m); env_add_run(in->env, renv);
        IR *a = jb_alloc(sizeof *a); a->body = &r->body; a->env = renv;
        const char *prev = C.selfNow;
        rt_spawn_now(instRun, a);
        C.selfNow = prev;
    }
}
static void privSeed(Inst *in, const Inst *si) {   /* 복제: 원본의 var private 지금 값을 새 Inst 에 적어 둠 — 선언이 실행될 때 처음 값 대신 씀 (그 뒤로는 따로) */
    for (int r = 0; r < si->env->nrun; r++) { Env *e = si->env->runEnvs[r]; const Tk *t = e->tk;
        for (int q = 0; q < e->n; q++) { Slot *s = e->s[q]; if (!s || !s->priv || s->v.k == V_FN) continue;
            Node *d = NULL; for (int k = 0; t && k < t->nprivDone; k++) if (t->privDone[k]->name == s->name) d = t->privDone[k];
            in->tk->seed = jb_realloc(in->tk->seed, sizeof(PrivSeed) * (in->tk->nseed + 1));
            in->tk->seed[in->tk->nseed++] = (PrivSeed){d, s->name, s->ty, {s->dims[0], s->dims[1]}, v_copy(s->v)}; } }
}
static int spawnDepth;
static void born(Obj *o, Node *n) {
    if (n && !o->srcFile) { o->srcFile = n->file; o->srcLine = n->line; }
    if ((*skf(SCN) & 8) && o->kind < OK_M3D && !(n && !n->oje && n->target == M_DIS)) o->ui = 1;   /* obJector (3D) 장면: oje. 로 만든 2D 는 UI · dis. 로 만든 2D 는 3D 위 2D 층 (2D 장면과 같게 · 카메라 · 충돌) */
    if (sceneOn && !o->hasScenes) scenesSet1(o, curScene);
    adopt(o); rt_class_obj(o->id, 1);
    Belong *b = NULL; for (int i = 0; i < P.nbelongs; i++) if (!strcmp(P.belongs[i].id, o->id)) b = &P.belongs[i];
    if (!b) return;
    if (spawnDepth >= 64) RT(n, "귀속된 파일이 오브젝트를 너무 깊게 연달아 만들고 있습니다");
    spawnDepth++;
    Inst **made = jb_alloc(sizeof(Inst*) * (b->n + 1)); int nm = 0;
    for (int i = 0; i < b->n; i++) { Inst *in = initInst(o, b->files[i]); if (in) { if (PIP_IN >= 0) in->tk->scn = curScene + 1; made[nm++] = in; } }
    for (int i = 0; i < nm; i++) if (!made[i]->tk->dead) startInst(o, made[i]);
    free(made);
    spawnDepth--;
}
static void runSceneCodeTo(const char *name, Tk ***L, int *nL, int scn);
static void runSceneCode(const char *name) { runSceneCodeTo(name, &sceneInsts, &nSceneInsts, 0); }
static void runSceneCodeTo(const char *name, Tk ***L, int *nL, int scn) {   /* scn = 장면 칸이면 그 장면 + 1 (그 run 의 명령은 칸 장면 안에서) */
    if (!name || !*name) return;
    Belong *b = NULL; for (int i = 0; i < P.nsceneBelongs; i++) if (!strcmp(P.sceneBelongs[i].id, name)) b = &P.sceneBelongs[i];
    if (!b) return;
    for (int i = 0; i < b->n; i++) {
        Module *m = task_by_path(b->files[i]);
        Tk *tk = jb_calloc(sizeof(Tk)); tk->scn = scn; Env *env = env_new(NULL); env->tk = tk;
        *L = jb_realloc(*L, sizeof(Tk*) * (*nL + 1)); (*L)[(*nL)++] = tk;
        rt_sys("⊕ %s → 장면 %s", b->files[i], name);
        const char *prev = C.selfNow;
        rt_module_vars(m, env);
        for (int q = 0; q < m->ast.n; q++) {
            Node *r = m->ast.v[q]; if (r->k != N_RUN || r->str) continue;
            Env *renv = rt_run_env(env, r, m); free(renv->dc); renv->dc = NULL;
            IR *a = jb_alloc(sizeof *a); a->body = &r->body; a->env = renv;
            rt_spawn_now(instRun, a);
        }
        C.selfNow = prev;
        if (tk->dead) break;
    }
}
static void leaveScene(void) { for (int i = 0; i < nSceneInsts; i++) sceneInsts[i]->dead = 1; nSceneInsts = 0; }
int rt_frozen_env(Tk *tk, Env *env) {
    if (tk && tk_paused(tk)) return 1;   /* jaw.freezeRun · 팝업 장면 — 기다림 (wait) 시간도 멈춤 */
    if (!nPop) return 0;
    const char *s = env ? env_self(env) : NULL;
    if (s) { Obj *o = obj_get(s); if (o && !live(o)) return 1; }
    return 0;
}
static int liveOrGone(void *p) { Obj *o = obj_get((const char *)p); return !o || live(o); }
int gfx_seq_gate(Env *env) {
    if (!(offOn || sceneOn)) return S_OK;
    const char *s = env_self(env); if (!s) return S_OK;
    Obj *so = obj_get(s);
    if (so && !live(so)) {
        while (!liveOrGone((void *)s)) { if (env->tk && tk_dead(env->tk)) return S_DEAD; rt_wait_frame(); }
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
        Obj *po = obj_get(pid); if (!po) break;
        Slot *sl = instSlot(po, name); if (sl) return sl;
        pid = po->parent;
    }
    RT(n, "'%s' 을(를) 찾을 수 없습니다 — 부모 오브젝트들에 귀속된 파일에 이 변수가 없습니다 (지금 부모: %s)", name, me && me->parent ? me->parent : "없음");
    return NULL;
}
Slot *gfx_ovslot(Node *e, Env *env) {
    (void)env;
    Obj *o = objOf(e->id, e);
    Slot *sl = instSlot(o, e->name); if (sl) return sl;
    RT(e, "오브젝트 '%s' 에 변수 '%s' 이(가) 아직 없습니다 (귀속된 파일이 실행되지 않았거나, run{ } 안의 그 var 줄까지 아직 오지 않았습니다)", o->id, e->name);
    return NULL;
}
/* ---------- 객체지향: 메서드 (hero.iceTea() · <태그>.iceTea()) ---------- */
void gfx_need_obj(Node *c) { if (!objOn) RT(c, "%s", NOOBJ); }   /* 메서드 값 (hero.heal) 을 부를 때 */
int gfx_method_targets(Node *c, Env *env, const char ***ids) {
    (void)env;
    if (!objOn) RT(c, "%s", NOOBJ);
    if (!c->tagCall) { Obj *o = objOf(c->lib, c); *ids = jb_alloc(sizeof(char*)); (*ids)[0] = o->id; return 1; }
    const char *tag = jb_intern(c->lib + 1, strlen(c->lib) - 2);
    *ids = jb_alloc(sizeof(char*) * (NORD + 1)); int n = 0;
    FOR_OBJ(o) { if (!live(o)) continue; for (int q = 0; q < o->ntags; q++) if (o->tags[q] == tag) { (*ids)[n++] = o->id; break; } }   /* 꺼진 (disableObj · 다른 장면) 오브젝트는 건너뜀 */
    return n;
}
Env *gfx_method_find(const char *id, const char *name, Node **def) {
    Obj *o = obj_get(id); if (!o) return NULL;
    for (int i = 0; i < o->ninsts; i++) {
        Module *m = task_by_path(o->insts[i]->path); int k = 0;
        for (; m && k < 64; m = m->ext, k++) for (int q = 0; q < m->nfuncs; q++) if (!strcmp(m->funcs[q]->name, name)) { *def = m->funcs[q]; return o->insts[i]->env; }
    }
    return NULL;
}
int gfx_obj_live(const char *id) { return objOn && id && obj_get(jb_in(id)) != NULL; }
int gfx_belong(Node *c, Env *env) {
    if (strcmp(c->name, "BelongObj") || env_self(env)) return S_OK;
    if (!objOn) RT(c, "%s", NOOBJ);
    Obj *o = objOf(c->args.v[0]->str, c);
    Env *root = env; while (root->p) root = root->p;
    root->hasSelf = 1; root->self = o->id; C.selfNow = o->id; { extern int JBC_BGEN; JBC_BGEN++; }   /* (3단계) 컴파일된 몸통이 귀속을 다시 봄 */
    int has = 0; for (int i = 0; i < o->ninsts; i++) if (o->insts[i]->env == root) has = 1;
    if (!has) {
        Inst *in = jb_calloc(sizeof(Inst)); in->path = c->file; in->env = root; in->tk = jb_calloc(sizeof(Tk)); in->rt = 1;
        o->insts = jb_realloc(o->insts, sizeof(Inst*) * (o->ninsts + 1)); o->insts[o->ninsts++] = in;
    }
    rt_sys("⊕ %s → obj.%s (실행 중 귀속)", c->file, o->id);
    return S_OK;
}

/* ---------- 팝업 장면 ---------- */
static void camSave(Pop *f) { Obj *o = obj_get(ID_CAM_DEFAULT); f->hasCam = o != NULL; if (o) { f->camPos[0] = o->pos[0]; f->camPos[1] = o->pos[1]; f->camZoom = o->zoom; f->camFollow = o->follow; } }
static void camLoad(Pop *f) { Obj *o = obj_get(ID_CAM_DEFAULT); if (!o || !f->hasCam) return; movePos(o, f->camPos[0], f->camPos[1]); o->zoom = f->camZoom; o->follow = f->camFollow; }
static void camDefault(void) {
    if (!camOn) return;
    Obj *o = obj_get(ID_CAM_DEFAULT);
    if (!o) { o = obj_new(ID_CAM_DEFAULT, OK_NONE); o->cam = 1; o->zoom = 1; obj_set(o); camOrder = jb_realloc(camOrder, sizeof(char*) * (nCamOrder + 1)); memmove(camOrder + 1, camOrder, sizeof(char*) * nCamOrder); camOrder[0] = o->id; nCamOrder++; }
    An *a = animOf(o->id); if (a) animEnd(a);
    o->zoom = 1; o->follow = NULL; scenesSet1(o, -1); movePos(o, 0, 0);
}
static Pop *popOpen(int k, const char *nm) {
    Pop *f = jb_calloc(sizeof(Pop)); f->scene = curScene; f->insts = sceneInsts; f->n = nSceneInsts; f->at = perf_now(); camSave(f);
    for (int i = 0; i < f->n; i++) f->insts[i]->paused = 1;
    popStack = jb_realloc(popStack, sizeof(Pop*) * (nPop + 1)); popStack[nPop++] = f;
    sceneInsts = NULL; nSceneInsts = 0; curScene = k; camDefault(); sceneBg();
    rt_sys("⧉ 팝업 장면 %s", nm);
    redraw(); physStart(); runSceneCode(nm);
    return f;
}
static void popClose(Pop *f, int toScene) {
    double dur = perf_now() - f->at;
    leaveScene();
    for (int i = 0; i < nAn; i++) if (anims[i]->active) { Obj *o = obj_get(anims[i]->id); if (o && !live(o)) anims[i]->start += dur; }
    for (int i = 0; i < nTw; i++) if (tweens[i]->active && !live(tweens[i]->o)) tweens[i]->start += dur;
    for (int i = 0; i < nAnimObjs; i++) if (animObjs[i]->an && !live(animObjs[i])) animObjs[i]->an->start += dur;
    if (toScene) { curScene = f->scene; sceneInsts = f->insts; nSceneInsts = f->n; camLoad(f); sceneBg(); }
    for (int i = 0; i < f->n; i++) { f->insts[i]->paused = 0; if (!toScene) f->insts[i]->dead = 1; }
    f->closed = 1;
}
static void popAll(void) { while (nPop) popClose(popStack[--nPop], 0); }

/* ---------- 키 · 버튼 · 마우스 ---------- */
static IdSet vHeld; static HM vTap;   /* 키 → 프레임 + 1 */
void in_virtual_key(const char *k, int mode) {
    const char *ik = jb_in(k);
    if (mode == 0) hm_put(&vTap, ik, (void *)(intptr_t)(RT_FRAME + 1));
    else if (mode == 1) is_add(&vHeld, ik);
    else { is_del(&vHeld, ik); hm_put(&vTap, ik, NULL); }
}
static int inObj(Obj *o, double x, double y);
int key_on(const char *n0) {
    char kb[64]; key_canon(n0, kb, sizeof kb); const char *n = jb_in(kb);
    intptr_t t = (intptr_t)hm_get(&vTap, n);
    if (is_has(&vHeld, n) || (t && RT_FRAME <= t - 1 + 1)) return 1;
    if (in_key(n)) return 1;
    IdSet *bs = setOf(&keyBinds, n, 0);
    if (bs) for (int i = 0; i < bs->n; i++) {
        Obj *o = obj_get(bs->v[i]); if (!o || !live(o)) continue;
        if (o->kind == OK_TEXT) fitText(o);
        double (*pp)[3]; int np = in_pointers(&pp);
        for (int q = 0; q < np; q++) { double wx, wy; toW(pp[q][1], pp[q][2], &wx, &wy); if (inObj(o, wx, wy)) return 1; }
        Click *ck; int nc = in_clicks(&ck);
        for (int q = 0; q < nc; q++) { if (RT_FRAME > ck[q].f + 1) continue; double wx, wy; toW(ck[q].dx, ck[q].dy, &wx, &wy); if (inObj(o, wx, wy)) return 1; }
    }
    return 0;
}
struct Obj *rd_pick3d(double ux, double uy, struct Obj **model);
static int inObj(Obj *o, double x, double y);
static int touchHit(Obj *o, double x, double y) {   /* 묶음 (body 3): 누른 모델이 그 묶음 (하위 묶음 포함) 에 들어 있으면 */
    if (o->kind == OK_M3D && o->m3 && o->m3->grp) {
        double cx, cy, cz; if (camNow(&cx, &cy, &cz)) { x = (x - cx) * cz; y = (y - cy) * cz; }
        Obj *m = NULL; rd_pick3d(x, y, &m); for (; m && m->m3; m = m->m3->gpar) if (m == o) return 1;
        return 0;
    }
    return inObj(o, x, y);
}
static int inObj(Obj *o, double x, double y) {
    if (o->kind == OK_M3D || o->kind == OK_F3D) {   /* 3D: 화면 좌표로 되돌려 가장 앞의 면 (그린 삼각형) — SeongBin 카메라는 3D 카메라를 움직이므로 */
        double cx, cy, cz; if (camNow(&cx, &cy, &cz)) { x = (x - cx) * cz; y = (y - cy) * cz; }
        Obj *m = NULL, *f = rd_pick3d(x, y, &m); return f == o || m == o;
    }
    if (o->ui) { double cx, cy, cz; if (camNow(&cx, &cy, &cz)) { x = (x - cx) * cz; y = (y - cy) * cz; } }
    double dx = x - o->pos[0], dy = y - o->pos[1], hw = fabs(o->scale[0]) / 2, hh = (o->kind == OK_TEXT ? textH(o) : fabs(o->scale[1])) / 2;
    dx -= nudX(o); dy -= nudY(o);
    if (o->angle) { double r = o->angle * D2R, c = cos(r), s = sin(r), rx = dx * c + dy * s; dy = -dx * s + dy * c; dx = rx; }
    if (o->kind == OK_CIRCLE) return hw > 0 && hh > 0 && (dx * dx) / (hw * hw) + (dy * dy) / (hh * hh) <= 1;
    if (o->kind == OK_POLY) {
        double fx = o->scale[0] / o->pbase[0], fy = o->scale[1] / o->pbase[1]; int inn = 0;
        for (int i = 0, j = o->npts - 1; i < o->npts; j = i++) {
            double ax = o->pts[i][0] * fx, ay = o->pts[i][1] * fy, bx = o->pts[j][0] * fx, by = o->pts[j][1] * fy;
            if ((ay > dy) != (by > dy) && dx < (bx - ax) * (dy - ay) / (by - ay) + ax) inn = !inn;
        }
        return inn;
    }
    return fabs(dx) <= hw && fabs(dy) <= hh;
}
static void btnTrack(Obj *o) {
    if (!o->bst) o->bst = jb_calloc(sizeof(BtnSt));
    BtnSt *st = o->bst; int lv = live(o);
    PtrEv *L; int nl = in_ptrlog(&L);
    int i0 = nl; while (i0 > 0 && L[i0 - 1].s > st->s) i0--;
    for (int i = i0; i < nl; i++) {
        PtrEv *e = &L[i]; st->s = e->s;
        if (e->t <= o->relSeen) continue;
        int hi = -1; for (int q = 0; q < st->nheld; q++) if (st->held[q].id == e->id) hi = q;
        int was = hi >= 0 ? st->held[hi].on : 0, now = 0;
        if (lv) { double wx, wy; toW(e->x, e->y, &wx, &wy); now = inObj(o, wx, wy); }
        if (e->k == 'd' || e->k == 'm') {
            if (e->k == 'm' && was && !now && st->nrel < 64) st->rel[st->nrel++] = e->t;
            if (hi < 0 && st->nheld < 16) { hi = st->nheld++; st->held[hi].id = e->id; }
            if (hi >= 0) st->held[hi].on = now;
        } else {
            if (was && st->nrel < 64) st->rel[st->nrel++] = e->t;
            if (hi >= 0) { st->held[hi] = st->held[--st->nheld]; }
        }
    }
    double (*pp)[3]; int np = in_pointers(&pp);
    for (int q = 0; q < np; q++) {
        int id = (int)pp[q][0], now = 0;
        if (lv) { double wx, wy; toW(pp[q][1], pp[q][2], &wx, &wy); now = inObj(o, wx, wy); }
        int hi = -1; for (int z = 0; z < st->nheld; z++) if (st->held[z].id == id) hi = z;
        if (hi >= 0 && st->held[hi].on && !now && st->nrel < 64) st->rel[st->nrel++] = perf_now();
        if (hi < 0 && st->nheld < 16) { hi = st->nheld++; st->held[hi].id = id; }
        if (hi >= 0) st->held[hi].on = now;
    }
    for (int z = 0; z < st->nheld; z++) { int keep = 0; for (int q = 0; q < np; q++) if ((int)pp[q][0] == st->held[z].id) keep = 1; if (!keep) { st->held[z--] = st->held[--st->nheld]; } }
}
static Obj *selfObj(Env *env, Node *n) {
    const char *s = env_self(env);
    if (!s) RT(n, "id 없는 obj.속성 은 오브젝트에 귀속되어 실행될 때만 쓸 수 있습니다 — 아직 귀속되지 않았습니다 (dis.BelongObj(\"id\"); 줄을 먼저 실행하세요)");
    return objOf(s, n);
}
static Obj *objT(Node *tg, Env *env) { return tg->id ? objOf(tg->id, tg) : selfObj(env, tg); }
static const char *textOf(Obj *o, Node *n) { if (o->kind != OK_TEXT) RT(n, "'%s' 은(는) 글자 오브젝트가 아니라 Text 가 없습니다 (dis.setText 로 만든 오브젝트만)", o->id); return o->text; }
static Value matv(const double *d) { Value m = v_mat(1, 2); m.u.m->d[0] = d[0]; m.u.m->d[1] = d[1]; return m; }
static double *propMat(Obj *o, int key) { return key == K_POS ? o->pos : key == K_SCALE ? o->scale : o->kind == OK_M3D && o->m3 ? o->m3->bvel : o->vel; }   /* 3D 모델의 속도 = jook 몸의 속도 (x · y) */
double gfx_okeep(Node *e, Env *env, int i, void **co, unsigned *cg) {   /* 컴파일된 코드: obj.id.Xpos 등 — 이름 찾기를 자리마다 기억 (오브젝트 목록이 바뀌면 다시) */
    Obj *o = (Obj *)*co; unsigned g = gfx_obj_gen();
    if (!o || *cg != g) { o = objT(e, env); if (e->id && e->id[0] && strcmp(e->id, "&") && e->id[0] != '<') { *co = o; *cg = g; } }
    if (o->kind == OK_TEXT) fitText(o);
    return propMat(o, e->key)[i];
}
double *gfx_objmat(Node *e, Env *env, int *r, int *c) {
    Obj *o = objT(e, env); if (o->kind == OK_TEXT) fitText(o);
    *r = 1; *c = 2;
    if (e->key != K_POS && e->key != K_SCALE && e->key != K_VEL) RT(e, "[행, 열] 은 행렬에만 쓸 수 있습니다");
    return propMat(o, e->key);
}
void gfx_eassign_obj(Node *target, Env *env, int k, double v, double old) {
    Obj *o = objT(target, env);
    if (target->key == K_VEL) physKick(o);
    else { if (target->key == K_POS) shiftKids(o->id, k == 0 ? v - old : 0, k == 1 ? v - old : 0, NULL); redraw(); }
}
static const char *skAnimName(Obj *o); static int skAnimEnd(Obj *o);
static Value gfxValue0(Node *e, Env *env) {
    switch (e->k) {
    case N_OBJPROP: {
        Obj *o = objT(e, env); if (o->kind == OK_TEXT) fitText(o);
        switch (e->key) {
        case K_ISTRIG: if (o->kind == OK_M3D && o->m3 && o->m3->btrig) return v_num(o->m3->bisTrig); return v_num(trigOf(o, e)->isTrig);
        case K_TRIGID: if (o->kind == OK_M3D && o->m3 && o->m3->btrig) return v_str(o->m3->btrigId ? o->m3->btrigId : ""); return v_str(trigOf(o, e)->trigId ? o->trigId : "");
        case K_ZVEL: return v_num(o->m3 && o->kind == OK_M3D ? o->m3->bvel[2] : 0);
        case K_ANGLE: return v_num(o->angle);   /* 2D 각도 (도 · 반시계 +) */
        case K_ROTX: case K_ROTY: case K_ROTZ: { if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e); return v_num(o->m3 && o->kind == OK_M3D ? o->m3->rot[e->key - K_ROTX] : 0); }   /* jook.obj.id.angle.X · Y · Z (3D 모델 회전 · 도 · 처음 0) */
        case K_WPC: { if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e); Soft *sf = o->soft; int k = !sf ? 0 : sf->comp ? sf->ncomp : 1; if (sf && sf->comp && sf->cgone) for (int c = 0; c < sf->ncomp; c++) k -= sf->cgone[c]; return v_num(k); }   /* wak.obj.id.pieces — 남은 조각 수 (사라진 조각은 빼고 · 말랑하지 않으면 0 · 하나면 1) */
        case K_WDF: { if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e); return v_num(o->soft && o->soft->deform); }   /* wak.obj.id.deformable */
        case K_WSQ: case K_WSB: { if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e); return v_num(!o->soft ? 0 : e->key == K_WSQ ? o->soft->squash : o->soft->sb != NULL || o->soft->want); }   /* wak.obj.id.squashable · softBody */
        case K_ANIM: case K_ANIMEND: if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e); return e->key == K_ANIM ? v_str(skAnimName(o)) : v_num(skAnimEnd(o));   /* 뼈 동작 이름 · 끝났는지 */
        case K_ANIFR: return v_num(o->an ? o->an->k + 1 : -1);
        case K_ISCOL: if (o->kind == OK_M3D && o->m3) return v_num(o->m3->body && o->m3->bcolN == boxN ? 1 : 0); return v_num(o->hasCol && o->colN && o->colN >= physF0 ? 1 : 0);   /* 지난 화면 프레임부터 지금까지의 걸음 어디서든 */
        case K_COLID: if (o->kind == OK_M3D && o->m3) return v_str(o->m3->body && o->m3->bcolWith ? o->m3->bcolWith : ""); return v_str(o->hasCol && o->colWith ? o->colWith : "");
        case K_COLOID: case K_COLPX: case K_COLPY: case K_COLPZ: {   /* collidedObjId · collidedPointX/Y/Z (.번호 · 없으면 가운데에 가장 가까운 것) */
            if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e);
            Hits *H = o->hits; int k = H && (o->kind == OK_M3D ? H->n == (long)boxN : H->n && H->n >= physF0) ? H->k : 0, w = e->hitK ? e->hitK : 1, ord[HITS_N];
            if (w > k) return e->key == K_COLOID ? v_str("") : v_num(0);
            for (int i = 0; i < k; i++) { int j = i; double d = hitD2(H->h[i].p); while (j > 0 && hitD2(H->h[ord[j - 1]].p) > d) { ord[j] = ord[j - 1]; j--; } ord[j] = i; }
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
            if (m && m->bound) RT(e, "obj.%s 처럼 id 없이 쓰려면 이 실행이 오브젝트에 귀속되어 있어야 합니다 — 아직 귀속되지 않았습니다 (dis.BelongObj(\"id\"); 줄을 먼저 실행하세요 · 클래스는 jaw.hookClass 로 붙인 것만)", e->name);
            RT(e, "obj.%s 은(는) 이미 있는 오브젝트를 바꿀 때만 쓸 수 있습니다", e->name);
        }
        if (o->kind == OK_TEXT) fitText(o);
        return v_num(propMat(o, e->keepK)[e->keepI]);
    }
    case N_CANOBJ: {
        Obj *o = e->id ? objOf(e->id, e) : selfObj(env, e);
        if (e->btn == 't') {   /* jook.obj.id.isTouched — 마우스가 올라가 있거나 손가락이 닿아 있음 (가장 앞의 면 · 묶음이면 그 부분 아무것이나) */
            if (!rd_is_open() || !live(o)) return v_num(0);
            double (*pp)[3]; int np = in_pointers(&pp), hit = 0;
            for (int q = -1; q < np && !hit; q++) {
                double sx, sy, wx, wy;
                if (q < 0) { if (!in_mouse_in()) continue; in_mouse(&sx, &sy); } else { sx = pp[q][1]; sy = pp[q][2]; }
                toW(sx, sy, &wx, &wy); hit = touchHit(o, wx, wy);
            }
            return v_num(hit);
        }
        if (e->btn) {
            if (!o->btn) RT(e, "'%s' 은(는) 버튼이 아닙니다 (먼저 can.setasButton(\"%s\");)", o->id, o->id);
            if (!rd_is_open() || !live(o)) return v_num(0);
            if (o->kind == OK_TEXT) fitText(o);
            double now = perf_now();
            if (e->btn == 'p') {
                btnTrack(o); for (int q = 0; q < o->bst->nheld; q++) if (o->bst->held[q].on) return v_num(1);
                Click *ck; int nc = in_clicks(&ck);
                for (int q = 0; q < nc; q++) if (RT_FRAME <= ck[q].f + 1 && (ck[q].df < 0 || ck[q].f - ck[q].df <= 1)) { double wx, wy; toW(ck[q].dx, ck[q].dy, &wx, &wy); if (inObj(o, wx, wy)) return v_num(1); }
                return v_num(0);
            }
            if (e->btn == 'r') {
                btnTrack(o); BtnSt *b = o->bst;
                while (b->nrel && now - b->rel[0] > 500) { memmove(b->rel, b->rel + 1, sizeof(double) * --b->nrel); }
                if (b->nrel) { memmove(b->rel, b->rel + 1, sizeof(double) * --b->nrel); return v_num(1); }
                return v_num(0);
            }
            Click *ck; int nc = in_clicks(&ck);
            for (int q = 0; q < nc; q++) {
                if (ck[q].t <= o->btnSeen || now - ck[q].t > 500) continue;
                double dx, dy, ux, uy; toW(ck[q].dx, ck[q].dy, &dx, &dy); toW(ck[q].ux, ck[q].uy, &ux, &uy);
                if (inObj(o, dx, dy) && inObj(o, ux, uy)) { o->btnSeen = ck[q].t; return v_num(1); }
            }
            return v_num(0);
        }
        if (!in_mouse_in() || !live(o)) return v_num(0);
        if (o->kind == OK_TEXT) fitText(o);
        double mx, my, wx, wy; in_mouse(&mx, &my); toW(mx, my, &wx, &wy);
        return v_num(inObj(o, wx, wy));
    }
    case N_MEMBER:
        if (e->target == M_CAN) {
            if (!strcmp(e->name, "SceneName")) { if (!sceneOn) return v_str(""); return v_str(curScene < nSceneNames && sceneNames[curScene] ? sceneNames[curScene] : ""); }
            if (!strcmp(e->name, "ScreenClicked")) return v_num(in_clicked());
            if (!strcmp(e->name, "Wheel")) return v_num(in_wheel());
            if (!strcmp(e->name, "MoveX") || !strcmp(e->name, "MoveY")) return v_num(in_move(e->name[4] == 'Y'));
            if (!strcmp(e->name, "MouseLocked")) return v_num(rd_locked());
            if (!strcmp(e->name, "TouchCount")) return v_num(in_touch(-1, NULL, NULL));
            if (!strcmp(e->name, "FocusedInput")) { InBox *b = gfx_inb_focus(); return v_str(b ? b->o->id : ""); }   /* 지금 고른 입력칸 id (없으면 "") */
            if (!strcmp(e->name, "TouchedObj")) {   /* 손가락 (첫째) 또는 마우스 밑의 오브젝트 id — UI 위부터 · 3D 는 모델 id · 없으면 "" */
                double ux, uy, wx, wy;
                if (!in_touch(0, &ux, &uy)) { if (!in_mouse_in()) return v_str(""); in_mouse(&ux, &uy); }
                toW(ux, uy, &wx, &wy);
                DrawList dl; gfx_draw_list(&dl); Obj *hit = NULL;
                for (int pass = 0; pass < 2 && !hit; pass++) {
                    if (pass == 1 && gfx_oje()) { Obj *m = NULL, *f = rd_pick3d(ux, uy, &m); hit = m ? m : f; if (hit) break; }
                    for (int i = dl.n - 1; i >= 0 && !hit; i--) { Obj *o = dl.v[i]; if (o->kind >= OK_M3D || o->kind == OK_NONE || !live(o) || (o->ui != 0) != (pass == 0)) continue;
                        if (o->kind == OK_TEXT) fitText(o); if (inObj(o, o->ui ? ux : wx, o->ui ? uy : wy)) hit = o; }
                }
                return v_str(hit ? hit->id : "");
            }
            if (!strncmp(e->name, "Touch", 5)) {   /* Touch1X · Touch1Y · Touch2X · Touch2Y — 닿은 차례로 첫째 · 둘째 손가락 (없으면 0) */
                double tx, ty, wx, wy; if (!in_touch(e->name[5] - '1', &tx, &ty)) return v_num(0);
                toW(tx, ty, &wx, &wy); return v_num(e->name[6] == 'X' ? wx : wy);
            }
            double mx, my, wx, wy; in_mouse(&mx, &my); toW(mx, my, &wx, &wy);
            return v_num(!strcmp(e->name, "MouseX") ? wx : wy);
        }
        if (e->target == M_DIS) {
            if (!disOn) return v_num(0);
            if (e->key >= 100) return v_num(gfx_cam_val(e->key - 100));
            double w, h; rd_size(&w, &h);
            if (!strcmp(e->name, "idWidthmode")) return v_num(w >= h ? 1 : 0);
            return v_num(!strcmp(e->name, "displayX") ? w : h);
        }
    }
    return v_num(0);
}
int gfx_oassign(Node *s, Env *env) {
    Node *tg = s->a;
    if (tg->k == N_OBJVAR) { Slot *sl = gfx_ovslot(tg, env); Value v = co_move(ev(s->expr, env), sl->ty); sl = gfx_ovslot(tg, env); v_free(&sl->v); sl->v = v; return S_OK; }
    Obj *o = objT(tg, env); Value v = ev(s->expr, env);
    if (tg->key == K_ZPOS || tg->key == K_ZSCALE) {
        if (o->kind != OK_M3D) RT(s, "'%s' 은(는) 3D 모델이 아니라 %s 이(가) 없습니다 (oje.setCube 등으로 만든 것만)", o->id, tg->key == K_ZPOS ? "Zpos" : "Zscale");
        double d = v.k == V_NUM ? v.u.n : 0; v_free(&v); if (tg->key == K_ZPOS) o->m3->z = d; else o->m3->sz = d; redraw(); return S_OK;
    }
    if (tg->key >= K_ROTX && tg->key <= K_ROTZ) {   /* jook.obj.id.angle.X = 각도; — 그 축의 회전을 바꿈 (도) */
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, s);
        if (o->kind != OK_M3D) RT(s, "'%s' 은(는) 3D 모델이 아니라 angle.X · Y · Z 가 없습니다 (oje.setCube 등으로 만든 것만)", o->id);
        double d = v.k == V_NUM ? v.u.n : 0; v_free(&v); if (!isfinite(d)) RT(s, "각도가 수가 아닙니다"); o->m3->rot[tg->key - K_ROTX] = d; redraw(); return S_OK;
    }
    if (tg->key == K_ANIM || tg->key == K_ANIMEND) { v_free(&v); RT(s, "anim · animEnd 는 읽기 전용입니다"); }
    if (tg->key == K_WPC) { v_free(&v); RT(s, "pieces 는 읽기 전용입니다"); }
    if (tg->key == K_WDF) { int on = v.k == V_NUM && v.u.n != 0; v_free(&v); wakDeform(o, on, s); return S_OK; }   /* wak.obj.id.deformable = bit; */
    if (tg->key == K_WSQ || tg->key == K_WSB) { int on = v.k == V_NUM && v.u.n != 0; v_free(&v); wakSet(o, on, tg->key == K_WSQ, s); return S_OK; }   /* wak.obj.id.squashable = bit; · softBody = bit; */
    if (tg->key == K_ZVEL) { if (o->kind != OK_M3D) RT(s, "'%s' 은(는) 3D 모델이 아니라 Zvel 이 없습니다", o->id); o->m3->bvel[2] = v.k == V_NUM ? v.u.n : 0; v_free(&v); return S_OK; }
    if (tg->key == K_ISTRIG && o->kind == OK_M3D && o->m3 && o->m3->btrig) { o->m3->bisTrig = v.u.n != 0; if (!o->m3->bisTrig) o->m3->btrigId = ""; v_free(&v); return S_OK; }
    if (tg->key == K_ISTRIG) { trigOf(o, s); o->isTrig = v.u.n != 0 ? 1 : 0; if (!o->isTrig) o->trigId = ""; return S_OK; }
    if (tg->key == K_COLOR) { char cl[8]; parseColor(v, s->expr, cl); v_free(&v); if (!strcmp(cl, o->color)) return S_OK; strcpy(o->color, cl); }
    else if (tg->key == K_TEXT) { textOf(o, s); char *t = v.k == V_STR ? v.u.s : fmt_any(v); if (!strcmp(o->text, t)) { if (t != v.u.s) free(t); v_free(&v); return S_OK; } free(o->text); o->text = jb_strdup(t); if (t != v.u.s) free(t); v_free(&v); }
    else if (tg->key == K_VEL && o->kind == OK_M3D && o->m3) { o->m3->bvel[0] = v.u.m->d[0]; o->m3->bvel[1] = v.u.m->d[1]; v_free(&v); return S_OK; }
    else if (tg->key == K_VEL) { o->vel[0] = v.u.m->d[0]; o->vel[1] = v.u.m->d[1]; v_free(&v); physKick(o); return S_OK; }
    else { double m[2] = {v.u.m->d[0], v.u.m->d[1]}; v_free(&v); if (tg->key == K_POS) setPos(o, m); else setScale(o, m); return S_OK; }
    redraw(); return S_OK;
}

/* ---------- 타일맵 (.tl) ---------- */
typedef struct { int w, h; double ts; int ntex; char **texData; int *texCol, *texClimb; char **texName; int nl; int *lvis; int **ltiles; int hasZero, zero[2]; Img **layerImg; unsigned char **texPx; int *texW, *texH; unsigned char *texAny; } TL;
static HM tlCache, tlPlaced;   /* 경로 → TL · 타일맵 id → IdSet */
extern TL *tl_parse(const char *path, const char *text, char *err, size_t en);
extern Img *rd_tilemap_layer(TL *t, int li, const char *key);
static int tlRectCmp(const void *a, const void *b) { const int *p = a, *q = b; return p[1] != q[1] ? p[1] - q[1] : p[0] - q[0]; }
static void tlSolid(TL *t, int **outR, int *nout) {
    int w = t->w, h = t->h; unsigned char *solid = jb_calloc(w * h), *climb = jb_calloc(w * h);
    for (int l = 0; l < t->nl; l++) { if (!t->lvis[l]) continue; for (int i = 0; i < w * h; i++) { int v = t->ltiles[l][i]; if (v < 0) continue; if (t->texClimb[v]) climb[i] = 1; else if (t->texCol[v]) solid[i] = 1; } }
    for (int i = 0; i < w * h; i++) if (climb[i]) solid[i] = 0;
    /* 줄마다 이어진 칸 → 아래로 같은 칸이 이어지면 합침 (at[x] = x 에서 시작해 아직 이어지는 묶음 + 1 · 줄마다 그 줄의 것만 봄) */
    typedef struct { int x, len, y, rows; } R;
    R *open = jb_alloc(sizeof(R) * (w / 2 + 2)), *next = jb_alloc(sizeof(R) * (w / 2 + 2)); int nopen = 0; int *out = NULL, no = 0, cap = 0;
    for (int y = 0; y <= h; y++) {
        int nn = 0, oi = 0, no0 = no;
        #define SHUT(r_) do { if (no == cap) { cap = cap ? cap * 2 : 64; out = jb_realloc(out, sizeof(int) * 4 * cap); } R *r__ = (r_); out[no * 4] = r__->x; out[no * 4 + 1] = r__->y; out[no * 4 + 2] = r__->len; out[no * 4 + 3] = r__->rows; no++; } while (0)
        if (y < h) for (int x = 0; x < w;) {   /* open 과 이 줄의 이어진 칸은 둘 다 왼쪽부터 */
            if (!solid[y * w + x]) { x++; continue; } int e = x; while (e < w && solid[y * w + e]) e++;
            while (oi < nopen && open[oi].x < x) { SHUT(&open[oi]); oi++; }
            if (oi < nopen && open[oi].x == x && open[oi].len == e - x) { next[nn] = open[oi++]; next[nn++].rows++; }
            else { if (oi < nopen && open[oi].x == x) { SHUT(&open[oi]); oi++; } next[nn].x = x; next[nn].len = e - x; next[nn].y = y; next[nn++].rows = 1; }
            x = e;
        }
        while (oi < nopen) { SHUT(&open[oi]); oi++; }
        #undef SHUT
        if (no - no0 > 1) qsort(out + no0 * 4, no - no0, sizeof(int) * 4, tlRectCmp);   /* 같은 줄에서 끝난 것은 시작한 차례로 (벽의 번호가 그대로) */
        R *t_ = open; open = next; next = t_; nopen = nn;
    }
    free(next);
    free(open); free(solid); free(climb);
    *outR = out; *nout = no;
}
static int tilemapPlace(const char *id, const char *path, double x, double y, Node *n) {
    TL *t = hm_get(&tlCache, path);
    if (!t) { char err[512]; t = tl_parse(path, proj_text(path), err, sizeof err); if (!t) RT(n, "%s", err); hm_put(&tlCache, path, t); }
    double W = t->w * t->ts, H = t->h * t->ts;
    double cx = t->hasZero ? x - ((t->zero[0] + 0.5) * t->ts - W / 2) : x, cy = t->hasZero ? y - (H / 2 - (t->zero[1] + 0.5) * t->ts) : y;
    const char *iid = jb_in(id);
    IdSet *old = setOf(&tlPlaced, iid, 0);
    if (old) for (int i = 0; i < old->n; i++) { if (obj_has(old->v[i])) { obj_delete(old->v[i]); unlinkAll(old->v[i]); } }
    IdSet *made = jb_calloc(sizeof(IdSet)); int nLayer = 0, nCol = 0;
    for (int li = 0; li < t->nl; li++) {
        if (!t->lvis[li]) continue;
        Obj *o = obj_new(jb_in(jb_fmt("%s.layer%d", id, li)), OK_RECT);
        o->pos[0] = cx; o->pos[1] = cy; o->scale[0] = W; o->scale[1] = H; strcpy(o->color, "#ffffff"); o->alpha = 0; o->layer = -1000 + li; o->hasLayer = 1;
        obj_set(o); born(o, n); is_push(made, o->id); nLayer++;
    }
    int *rs, nr; tlSolid(t, &rs, &nr);
    for (int i = 0; i < nr; i++) {
        int rx = rs[i * 4], ry = rs[i * 4 + 1], cw = rs[i * 4 + 2], ch = rs[i * 4 + 3];
        Obj *o = obj_new(jb_in(jb_fmt("%s.col%d", id, made->n)), OK_NONE);
        o->scale[0] = o->colSize[0] = cw * t->ts; o->scale[1] = o->colSize[1] = ch * t->ts;
        o->pos[0] = cx - W / 2 + (rx + cw / 2.0) * t->ts; o->pos[1] = cy + H / 2 - (ry + ch / 2.0) * t->ts;
        o->hasCol = 1;
        obj_set(o); born(o, n); is_push(made, o->id); colOn = 1; nCol++;
    }
    free(rs);
    hm_put(&tlPlaced, iid, made); layerOn = 1;
    rt_sys("🗺 타일맵 '%s' (%d × %d 칸 · 타일 %g) — 레이어 %d장 · 콜라이더 %d개", id, t->w, t->h, t->ts, nLayer, nCol);
    if (colOn) physStart(); redraw();
    /* 레이어 이미지 (한 장씩 미리 그림) */
    for (int li = 0; li < t->nl; li++) {
        if (!t->lvis[li]) continue;
        Obj *o = obj_get(jb_in(jb_fmt("%s.layer%d", id, li))); if (!o) continue;
        char *key = jb_fmt("tilemap:%s#%d", path, li);
        Img *im = rd_tilemap_layer(t, li, key);
        if (im) { o->hasTex = 1; o->tex.ref = im; o->tex.path = jb_in(key); o->tex.tid = NULL; o->tex.x1 = 0; o->tex.y1 = 0; o->tex.x2 = round(W) < 1 ? 1 : round(W); o->tex.y2 = round(H) < 1 ? 1 : round(H); o->alpha = 255; }
        free(key);
    }
    redraw();
    return S_OK;
}

/* ---------- 스피커 ---------- */
typedef struct SpkE { const char *id, *oid; Spk *k; const char *obj; } SpkE;
static HM spks; static SpkE **spkList; static int nSpk;
static void spatial(void) {
    double cx = 0, cy = 0, cz = 1; int k = camNow(&cx, &cy, &cz); if (!k) { cx = cy = 0; cz = 1; }
    double w, h; rd_size(&w, &h); if (!w) w = 800;
    double hw = fmax(1, w / 2 / cz);
    for (int i = 0; i < nSpk; i++) {
        SpkE *s = spkList[i]; double g = 1, pn = 0;
        Obj *so = obj_get(s->oid);
        if (!so || !live(so) || (s->obj && !obj_has(s->obj))) g = 0;
        else if (s->obj && (*skf(SCN) & 8)) {   /* obJector: 3D — 듣는 곳 = 3D 카메라 · 거리 (단위 4 마다 반) · 좌우 = 카메라 오른쪽 방향 */
            Obj *t = obj_get(s->obj); if (t && t->kind == OK_F3D && t->m3) t = obj_get(t->m3->owner);
            double z = t && t->kind == OK_M3D && t->m3 ? t->m3->z : 0, px = t ? t->pos[0] : so->pos[0], py = t ? t->pos[1] : so->pos[1];
            double d[3] = {px - CAM3.eye[0], py - CAM3.eye[1], z - CAM3.eye[2]}, f[3] = {CAM3.at[0] - CAM3.eye[0], CAM3.at[1] - CAM3.eye[1], CAM3.at[2] - CAM3.eye[2]};
            double r[3] = {-f[2], 0, f[0]}, rl = hypot(r[0], r[2]), dl = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            double D = dl / 4; g = 1 / (1 + D * D); pn = rl > 1e-9 && dl > 1e-9 ? fmax(-1, fmin(1, (d[0] * r[0] + d[2] * r[2]) / rl / dl)) : 0;
        }
        else if (s->obj) { double dx = so->pos[0] - cx, dy = so->pos[1] - cy, d = hypot(dx, dy) / hw; g = 1 / (1 + d * d); pn = fmax(-1, fmin(1, dx / hw)); }
        au_spatial(s->k, g, pn);
    }
}
static SpkE *spkOf(const char *id, Node *n) { SpkE *s = hm_get(&spks, jb_in(id)); if (!s) RT(n, "스피커 '%s' 이(가) 없습니다 (sou.setSpeaker(\"%s\"); 로 먼저 만드세요)", id, id); return s; }
static const char *sndPath(const char *fid, Node *n) {
    const char *path = hm_get(&imgAlias, jb_in(fid));
    if (!path || !jb_is_aud(path)) RT(n, "'%s' 은(는) 소리 이름이 아닙니다 (mag.importFile(\"소리.wav\") save as (\"%s\"); 로 먼저 이름을 붙이세요)", fid, fid);
    return path;
}

/* ---------- id 인자 ("<태그>" · "" = 자기 자신) ---------- */
static int tagArg(const char *name) {   /* TAG_ARG — id 가 몇 번째 값인지 (-1 = 없음) */
    static const struct { const char *n; int k; } T_[] = {{"setTextNudge",0},{"setObjNudge",0},{"setObjPivot",0},{"setObject",1},{"setText",2},{"setObjScale",0},{"setObjPos",0},{"moveObj",0},{"moveEase",0},{"nudgeObj",0},{"removeObj",0},{"escParent",0},{"splitParent",0},
        {"setObjLayer",0},{"ascendObjLayer",0},{"tagObj",0},{"getVar",0},{"setObjCyl",1},{"setObjFan",1},{"setFanAngle",0},{"setFanPivot",0},{"setObjAlpha",0},{"setObjColor",0},{"setObjOverlay",0},{"setObjHue",0},{"setObjSat",0},{"setObjBright",0},{"setGlow",0},{"rotateObj",0},{"setObjTexture",0},{"wearTexture",0},{"rotateTexture",0},{"setModelPos",0},{"moveModel",0},{"rotateModel",0},{"setRotation",0},{"setModelScale",0},{"applyAnime",0},{"runAnime",0},{"breakAnime",0},
        {"setTxtContent",0},{"disableObj",0},{"enableObj",0},{"setObjRenderable",0},{"setObjRenderableOut",0},{"setExistableScene",1},{"setasButton",0},{"setUi",0},{"bindInput",0},{"setLink",0},{"setVelocity",0},{"setVelocityX",0},{"setVelocityY",0},{"setAnchor",0},{"setCollider",2},{"setColider",2},{"setTrigger",2},{"setObjMaterialAs",0},{"setCenter",0},{"setMassCenter",0},{"setMass",0},{"push",0},{"setSpin",0},{NULL,0}};
    for (int i = 0; T_[i].n; i++) if (!strcmp(T_[i].n, name)) return T_[i].k;
    return -1;
}
static const char *rid(const char *v) { return (!*v || (v[0] == '&' && !v[1])) && C.selfNow ? C.selfNow : jb_in(v); }   /* "" · "&" = 붙은 오브젝트 */
static const char *idArg(Node *c, int k, Env *env) {
    if (C.idOvNode == c->args.v[k]) return C.idOv;
    char *s = evs(c->args.v[k], env); const char *r = rid(s); free(s); return r;
}
static int isTagId(const char *v) { size_t L = strlen(v); return L > 2 && v[0] == '<' && v[L - 1] == '>'; }
static int gfxCallInner(Node *c, Env *env);
static int forTag(Node *c, Env *env, int k, const char *v) {
    if (!objOn) RT(c, "%s", NOOBJ);
    if (!strcmp(c->name, "getVar")) RT(c, "getVar 는 오브젝트 하나만 읽습니다 — 태그 %s 는 쓸 수 없습니다", v);
    const char *tag = jb_intern(v + 1, strlen(v) - 2);
    Obj **list = jb_alloc(sizeof(Obj*) * (NORD + 1)); int n = 0;
    FOR_OBJ(o) for (int q = 0; q < o->ntags; q++) if (o->tags[q] == tag) { list[n++] = o; break; }
    Node *pn = C.idOvNode; const char *pv = C.idOv; int r = S_OK;
    for (int i = 0; i < n; i++) {
        if (obj_get(list[i]->id) != list[i]) continue;
        C.idOvNode = c->args.v[k]; C.idOv = list[i]->id;
        r = gfxCallInner(c, env);
        C.idOvNode = pn; C.idOv = pv;
        if (r != S_OK) break;
    }
    free(list);
    return r;
}
static void needObj(Node *c) { if (!objOn) RT(c, "%s", NOOBJ); }
static void mat12(Node *a, Env *env, double *out) {
    Value v = ev(a, env);
    if (a->chk == TY_MATRIX && (v.k != V_MAT || v.u.m->r != 1 || v.u.m->c != 2)) { char *k = kind_txt(v); RT(a, "matrix[1, 2] 행렬이 필요합니다 (항목: %s)", k); }
    if (v.k != V_MAT) RT(a, "matrix[1, 2] 행렬이 필요합니다");
    out[0] = v.u.m->d[0]; out[1] = v.u.m->d[1]; v_free(&v);
}
static double numArg(Node *a, Env *env) { Value v = ev(a, env); if (a->chk && v.k != V_NUM) { char *k = kind_txt(v); RT(a, "리스트 항목이 숫자가 아닙니다 (값: %s)", k); } double r = v.k == V_NUM ? v.u.n : NAN; if (a->chk == TY_INT) r = trunc(r); v_free(&v); return r; }
static char *strArg(Node *a, Env *env) { return evs(a, env); }
static double tweenMs(Node *c, Env *env) { if (!c->forExpr) return 0; double ms = numArg(c->forExpr, env); if (ms < 0) { char *s = fmt_any(v_num(ms)); RT(c->forExpr, "바뀌는 시간은 0 이상이어야 합니다 (받은 값: %s)", s); } return ms; }
static int easeTypeAt(Node *c, Env *env, int k) {   /* moveEase · oje.rotateObj 의 이징 종류 0 ~ 6 → 0 (이징 없음 · 고른 빠르기) · jb_ease 11 ~ 16 */
    double e = numArg(c->args.v[k], env);
    if (!(e >= 0 && e <= 6 && e == (int)e)) { char *s = fmt_any(v_num(e)); RT(c->args.v[k], "%s 의 이징 종류는 0 ~ 6 입니다 (0 = 이징 없음 · 받은 값: %s)", c->name, s); }
    return e == 0 ? 0 : 10 + (int)e;
}
static int easeTypeArg(Node *c, Env *env) { return easeTypeAt(c, env, 2); }
static double easeMs(Node *c, Env *env) {
    double ms = c->forExpr ? numArg(c->forExpr, env) : 1000;
    if (ms < 0) { char *s = fmt_any(v_num(ms)); RT(c->forExpr, "이동 시간은 0 이상이어야 합니다 (받은 값: %s)", s); }
    return ms;
}
static int easeOf(Node *c, Env *env) {
    if (!c->easeExpr) return 0;
    char *v = strArg(c->easeExpr, env); int id = jb_ease_id(v);
    if (id < 0) RT(c->easeExpr, "ease 이름은 \"linear\" · \"sin\" · \"sinleft\" · \"sinright\" 중 하나입니다 (받은 값: \"%s\")", v);
    free(v); return id;
}
static void setLink(Node *c, Env *env) {
    Obj *a = objOf(idArg(c, 0, env), c); char *bid = strArg(c->args.v[1], env);
    if (!*bid) { unlinkAll(a->id); free(bid); return; }
    Obj *b = objOf(bid, c->args.v[1]); free(bid);
    if (a == b) RT(c, "오브젝트를 자기 자신과 묶을 수는 없습니다 ('%s')", a->id);
    is_add(setOf(&links, a->id, 1), b->id); is_add(setOf(&links, b->id, 1), a->id);
}
static int waitFrames(double n0, Env *env, Node *c) {
    int n = i32(n0); if (n <= 0) return S_OK;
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
            if (isTagId(v)) { int r = forTag(c, env, k, v); free(v); return r; }
            Node *pn = C.idOvNode; const char *pv = C.idOv;
            C.idOvNode = c->args.v[k]; C.idOv = rid(v); free(v);
            int r = gfxCallInner(c, env);
            C.idOvNode = pn; C.idOv = pv;
            return r;
        }
    }
    return gfxCallInner(c, env);
}
#define IS(nm) (!strcmp(n, nm))

