/* gfx/g03b_pip.c — 장면 칸 (can.setPIPScene): 지금 2D 장면의 칸 안에 다른 장면 (보통 3D) 을 그림
 *   칸 장면의 run · 물리 · 애니메이션은 계속 돎 (살아 있음) · 그 run 의 명령 · 값은 칸 장면 안에서 (curScene 을 잠시
 *     바꿔 끼움)
 *   차례 (GIL) 를 내줄 때는 원래대로 돌려 두고 다시 받을 때 다시 끼움 · 칸 안을 누른 것만 그 장면의 누름 (좌표 = 칸 안) */
#ifndef JB_WASM
#include <setjmp.h>
#endif
/* 장면마다 따로인 화면 상태: 기본 카메라 · 색 보정 · 해상도 */
typedef struct {
    int has;
    double pos[2], zoom;
    const char *follow;
    ColGrade cg[2];
    int resol;
} PipSt;

typedef struct {
    int sc, owner, layer;
    double p[2], s[2];
    float r[4];
    int rok;
    Tk **tk;
    int ntk;
    PipSt st;
} Pip;

#define PIP_MAX 8
static Pip PIPS[PIP_MAX];
static int nPIP;

typedef struct {
    int cs, pi;
    char bg[8];
    PipSt st;
} PipSv;

static PipSv PIPK[16];
static int nPIPK;
static int PIP_IN = -1; /* 지금 끼워 둔 칸 (없으면 -1) */
static JB_TLS int PIPT_i = -1, PIPT_on; /* 이 스레드가 칸 장면 명령을 도는 중 (차례를 내줄 때 풀었다가 다시) */

static int pipIdx(int sc) {
    for (int i = 0; i < nPIP; i++)
        if (PIPS[i].sc == sc) return i;
    return -1;
}

static int pipLive(int s) { return nPIP && pipIdx(s) >= 0; }

static void pipCtx(void) {
    if (PIP_IN < 0) {
        rd_pip_ctx(0, NULL, 0, 0);
        return;
    }
    Pip *P_ = &PIPS[PIP_IN];
    if (P_->rok) rd_pip_ctx(1, P_->r, (int)lrintf(P_->r[2]), (int)lrintf(P_->r[3]));
    else rd_pip_ctx(0, NULL, 0, 0);
}

/* 칸 장면의 명령이 바깥 장면을 바꾸지 않게: 끼울 때 바깥 것을 맡겨 두고 칸 것을 꺼냄 · 풀 때 칸 것을 칸에 두고 바깥
 * 것을 되돌림 */
extern int rd_get_resol(void);

static void stGet(PipSt *t) {
    Obj *o = ID_CAM_DEFAULT ? obj_get(ID_CAM_DEFAULT) : NULL;
    t->has = o != NULL;
    if (o) {
        t->pos[0] = o->pos[0];
        t->pos[1] = o->pos[1];
        t->zoom = o->zoom;
        t->follow = o->follow;
    }
    memcpy(t->cg, CGR, sizeof t->cg);
    t->resol = rd_get_resol();
}

static void stPut(const PipSt *t) {
    Obj *o = ID_CAM_DEFAULT ? obj_get(ID_CAM_DEFAULT) : NULL;
    if (o && t->has) {
        if (o->pos[0] != t->pos[0] || o->pos[1] != t->pos[1]) movePos(o, t->pos[0], t->pos[1]);
        o->zoom = t->zoom;
        o->follow = t->follow;
    }
    memcpy(CGR, t->cg, sizeof t->cg);
    rd_set_resol(t->resol);
}

/* 칸 장면의 처음 상태: 카메라 가운데 · 배율 1 · 색 보정 없음 · 해상도는 바깥과 같게 */
static void stFresh(PipSt *t, const PipSt *outer) {
    t->has = outer->has;
    t->pos[0] = t->pos[1] = 0;
    t->zoom = 1;
    t->follow = NULL;
    for (int k = 0; k < 2; k++) {
        ColGrade g = {0, 1, 1, 1, 0, 1, {1, 1, 1}, 0, 0, 0.75f};
        t->cg[k] = g;
    }
    t->resol = outer->resol;
}

static void pipEnterI(int i, PipSv *sv) {
    sv->cs = curScene;
    sv->pi = PIP_IN;
    memcpy(sv->bg, bgColor, 8);
    stGet(&sv->st);
    if (sv->pi >= 0 && sv->pi < nPIP) PIPS[sv->pi].st = sv->st; /* 칸 안에서 다른 칸을 끼우면 바깥 칸 것도 그 칸에 */
    if (!PIPS[i].st.has && !PIPS[i].st.zoom) stFresh(&PIPS[i].st, &sv->st);
    curScene = PIPS[i].sc;
    PIP_IN = i;
    skf(SCN);
    snprintf(bgColor, sizeof bgColor, "%s", BGS[SCN][0] ? BGS[SCN] : "#000");
    rd_set_bg(bgColor);
    stPut(&PIPS[i].st);
    pipCtx();
}

static void pipLeaveI(const PipSv *sv) {
    /* 칸 장면에서 바꾼 배경색 · 카메라 · 색 보정 · 해상도는 그 장면 것 */
    if (PIP_IN >= 0 && PIP_IN < nPIP && PIPS[PIP_IN].sc == curScene) {
        skf(SCN);
        memcpy(BGS[SCN], bgColor, 8);
        stGet(&PIPS[PIP_IN].st);
    }
    curScene = sv->cs;
    PIP_IN = sv->pi;
    memcpy(bgColor, sv->bg, 8);
    rd_set_bg(bgColor);
    stPut(&sv->st);
    pipCtx();
}

static void pipSort(void) {
    for (int i = 1; i < nPIP; i++)
        for (int j = i; j > 0 && PIPS[j - 1].layer > PIPS[j].layer; j--) {
            Pip t = PIPS[j];
            PIPS[j] = PIPS[j - 1];
            PIPS[j - 1] = t;
        }
}

static void pipStop(int i) {
    for (int q = 0; q < PIPS[i].ntk; q++) PIPS[i].tk[q]->dead = 1;
    free(PIPS[i].tk);
    memmove(PIPS + i, PIPS + i + 1, sizeof(Pip) * (nPIP - i - 1));
    nPIP--;
    redraw();
}

static int envPipScene(Env *env) { /* 이 run 이 칸 장면의 것이면 그 장면 + 1 */
    if (!env) return 0;
    for (Tk *k = env->tk; k; k = k->up)
        if (k->scn) return k->scn;
    return 0;
}

/* 칸 장면 코드가 setup · sendto · deBug 로 띄우는 파일의 Tk — 그 장면 것이고 칸을 끄면 같이 멈춤 */
Tk *gfx_pip_child(int scn) {
    int i = pipIdx(scn - 1);
    if (i < 0) return NULL;
    Tk *t = jb_calloc(sizeof(Tk));
    t->scn = scn;
    Pip *p = &PIPS[i];
    p->tk = jb_realloc(p->tk, sizeof(Tk *) * (p->ntk + 1));
    p->tk[p->ntk++] = t;
    return t;
}

/* 차례 (GIL) — run.c gil_unlock 앞 · gil_lock 뒤 */
void gfx_pip_unlock(void) {
    if (!PIPT_on || nPIPK <= 0) return;
    pipLeaveI(&PIPK[--nPIPK]);
}

void gfx_pip_lock(void) {
    if (!PIPT_on) return;
    int i = pipIdx(PIPT_i);
    if (i < 0 || nPIPK >= 16) {
        PIPT_on = 0;
        return;
    }
    pipEnterI(i, &PIPK[nPIPK++]);
}

/* 칸 장면 run 의 명령 · 값: 그 장면을 끼우고 · 오류가 나도 원래대로 돌려 둔 뒤 그 오류를 그대로 */
#ifndef JB_WASM
extern __thread jmp_buf *JB_CATCH;
extern __thread char JB_CATCH_MSG[1024];
extern __thread const char *JB_CATCH_FILE;
extern __thread int JB_CATCH_LINE;
#endif
static int pipNeed(Env *env) {
    if (!nPIP || !sceneOn) return -1;
    int s = envPipScene(env);
    if (!s || s - 1 == curScene) return -1;
    return pipIdx(s - 1);
}

static int gfxCall0(Node *c, Env *env);
static Value gfxValue0(Node *e, Env *env);
#ifndef JB_WASM
#define PIP_WRAP(i, RET, CALL, FAIL) \
    do { \
        int pt0 = PIPT_i, po0 = PIPT_on, k0 = nPIPK; \
        if (nPIPK >= 16) return CALL; \
        PIPT_i = PIPS[i].sc; \
        PIPT_on = 1; \
        pipEnterI(i, &PIPK[nPIPK++]); \
        jmp_buf jb_; \
        jmp_buf *prev_ = JB_CATCH; \
        JB_CATCH = &jb_; \
        if (setjmp(jb_)) { \
            JB_CATCH = prev_; \
            while (nPIPK > k0) pipLeaveI(&PIPK[--nPIPK]); \
            PIPT_i = pt0; \
            PIPT_on = po0; \
            char m_[1024]; \
            snprintf(m_, sizeof m_, "%s", JB_CATCH_MSG); \
            jb_fail(JB_CATCH_FILE, JB_CATCH_LINE, "%s", m_); \
            FAIL; \
        } \
        RET = CALL; \
        JB_CATCH = prev_; \
        while (nPIPK > k0) pipLeaveI(&PIPK[--nPIPK]); \
        PIPT_i = pt0; \
        PIPT_on = po0; \
    } while (0)
#else /* wasm: 오류는 JS 예외로 끝까지 감 — 되돌리기만 */
#define PIP_WRAP(i, RET, CALL, FAIL) \
    do { \
        int pt0 = PIPT_i, po0 = PIPT_on, k0 = nPIPK; \
        if (nPIPK >= 16) return CALL; \
        PIPT_i = PIPS[i].sc; \
        PIPT_on = 1; \
        pipEnterI(i, &PIPK[nPIPK++]); \
        RET = CALL; \
        while (nPIPK > k0) pipLeaveI(&PIPK[--nPIPK]); \
        PIPT_i = pt0; \
        PIPT_on = po0; \
    } while (0)
#endif
/* try { }: 오류로 건너뛰면 끼워 둔 장면을 그 자리의 것으로 (wasm — 네이티브는 PIP_WRAP 이 되돌림) */
void gfx_pip_mark(int m[3]) {
    m[0] = nPIPK;
    m[1] = PIPT_i;
    m[2] = PIPT_on;
}

void gfx_pip_back(const int m[3]) {
    while (nPIPK > m[0]) pipLeaveI(&PIPK[--nPIPK]);
    PIPT_i = m[1];
    PIPT_on = m[2];
}

int gfx_call(Node *c, Env *env) {
    int i = pipNeed(env);
    if (i < 0) return gfxCall0(c, env);
    int r = 0;
    PIP_WRAP(i, r, gfxCall0(c, env), return 0);
    return r;
}

Value gfx_value(Node *e, Env *env) {
    int i = pipNeed(env);
    if (i < 0) return gfxValue0(e, env);
    Value r = v_num(0);
    PIP_WRAP(i, r, gfxValue0(e, env), return v_num(0));
    return r;
}

/* render.c */
int gfx_pip_n(void) { return nPIP; }

/* 지금 칸 장면 안이면 그 장면 + 1 (오브젝트에 후킹된 클래스의 run 도 그 장면 것으로) */
int gfx_pip_scn(void) { return PIP_IN >= 0 ? curScene + 1 : 0; }

int gfx_pip_layer(int i) { return i >= 0 && i < nPIP ? PIPS[i].layer : 0; }

int gfx_pip_geom(int i, int *sc, double *p, double *s) { /* 지금 장면에 보이는 칸이면 1 */
    if (i < 0 || i >= nPIP || PIPS[i].owner != curScene || PIP_IN >= 0) return 0;
    *sc = PIPS[i].sc;
    p[0] = PIPS[i].p[0];
    p[1] = PIPS[i].p[1];
    s[0] = PIPS[i].s[0];
    s[1] = PIPS[i].s[1];
    return 1;
}

int gfx_pip_info(int i, int *sc, float *r) {
    if (i < 0 || i >= nPIP || PIPS[i].owner != curScene || !PIPS[i].rok) return 0;
    *sc = PIPS[i].sc;
    memcpy(r, PIPS[i].r, sizeof PIPS[i].r);
    return 1;
}

void gfx_pip_rect(int i, const float *r) {
    if (i >= 0 && i < nPIP) {
        memcpy(PIPS[i].r, r, sizeof PIPS[i].r);
        PIPS[i].rok = 1;
    }
}

int gfx_pip_enter(int i) {
    if (i < 0 || i >= nPIP || nPIPK >= 16) return -1;
    pipEnterI(i, &PIPK[nPIPK]);
    return nPIPK++;
}

void gfx_pip_leave(int t) {
    if (t < 0) return;
    while (nPIPK > t) pipLeaveI(&PIPK[--nPIPK]);
}

/* 틱: 지금 장면이 3D 가 아니면 3D 칸 하나 (맨 위) 를 끼우고 obJector 틱 (끌어 돌리기 · 휠 · 누르기가 칸 안 좌표로) */
static int pipTick3(void) {
    if (!nPIP || (*skf(SCN) & 8)) return -1;
    for (int i = nPIP - 1; i >= 0; i--)
        if (PIPS[i].owner == curScene && (*skf(PIPS[i].sc) & 8)) return gfx_pip_enter(i);
    return -1;
}

/* 명령 */
static void runSceneCodeTo(const char *name, Tk ***L, int *n, int scn);

static int pipCmd(Node *c, Env *env, const char *n) {
    if (!sceneOn) RT(c, "장면 칸은 장면 기능을 켠 뒤에 씁니다 (can.setUpScene(); 먼저)");
    char *nm = strArg(c->args.v[0], env);
    const char *inm = jb_in(nm);
    intptr_t k = (intptr_t)hm_get(&sceneByName, inm);
    if (!k) RT(c->args.v[0], "장면 '%s' 이(가) 없습니다 (can.setScene 으로 먼저 만드세요)", nm);
    int sc = (int)k - 1, i = pipIdx(sc);
    if (!strcmp(n, "offPIPScene")) {
        free(nm);
        if (i >= 0) {
            pipStop(i);
            rt_sys("▣ 장면 칸 끔 — %s", inm);
        }
        return S_OK;
    }
    if (sc == curScene) RT(c->args.v[0], "장면 '%s' 은(는) 지금 장면입니다 — 다른 장면을 칸에 넣으세요", nm);
    if (*skf(SCN) & 8)
        RT(c,
           "장면 칸은 2D 장면에서 씁니다 — 지금 장면은 3D (obJector) 장면이라 카메라 · 빛을 칸과 같이 써서 넣을 수 없습니다");
    for (int q = 0; q < nPop; q++)
        if (popStack[q]->scene == sc) RT(c->args.v[0], "장면 '%s' 은(는) 팝업 아래에 멈춰 있습니다", nm);
    double p[2], s[2];
    mat12(c->args.v[1], env, p);
    mat12(c->args.v[2], env, s);
    if (!(s[0] > 0 && s[1] > 0)) RT(c->args.v[2], "칸 크기는 0 보다 커야 합니다 (지금 [%g, %g])", s[0], s[1]);
    free(nm);
    if (i >= 0) {
        Pip *P_ = &PIPS[i];
        P_->p[0] = p[0];
        P_->p[1] = p[1];
        P_->s[0] = s[0];
        P_->s[1] = s[1];
        P_->owner = curScene;
        redraw();
        return S_OK;
    }
    if (nPIP >= PIP_MAX) RT(c, "장면 칸은 %d 개까지입니다", PIP_MAX);
    Pip *P_ = &PIPS[nPIP++];
    memset(P_, 0, sizeof *P_);
    P_->sc = sc;
    P_->owner = curScene;
    P_->p[0] = p[0];
    P_->p[1] = p[1];
    P_->s[0] = s[0];
    P_->s[1] = s[1];
    pipSort();
    i = pipIdx(sc);
    rt_sys("▣ 장면 칸 — %s", inm);
    { /* 칸 장면 코드 시작 — 그 장면을 끼운 채로 (차례를 내주면 풀었다가 다시) */
        int pt0 = PIPT_i, po0 = PIPT_on, k0 = nPIPK;
        if (nPIPK < 16) {
            PIPT_i = sc;
            PIPT_on = 1;
            pipEnterI(i, &PIPK[nPIPK++]);
        }
        Tk **L = NULL;
        int nL = 0;
        runSceneCodeTo(inm, &L, &nL, sc + 1);
        while (nPIPK > k0) pipLeaveI(&PIPK[--nPIPK]);
        PIPT_i = pt0;
        PIPT_on = po0;
        i = pipIdx(sc);
        if (i >= 0) {
            Pip *q = &PIPS[i];
            if (nL) {
                q->tk = jb_realloc(q->tk, sizeof(Tk *) * (q->ntk + nL));
                memcpy(q->tk + q->ntk, L, sizeof(Tk *) * nL);
                q->ntk += nL;
            }
            free(L);
        } else {
            for (int q = 0; q < nL; q++) L[q]->dead = 1;
            free(L);
        }
    }
    redraw();
    physStart();
    return S_OK;
}

static int pipLayer(const char *id, int k) { /* dis.setObjLayer("장면 이름", n) */
    intptr_t q = (intptr_t)hm_get(&sceneByName, id);
    int i = q ? pipIdx((int)q - 1) : -1;
    if (i < 0) return 0;
    PIPS[i].layer = k;
    pipSort();
    redraw();
    return 1;
}
