/* run/u04a_exec.c — 문장 실행 · 디버거 (exec)
 * run.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---------- 문장 ---------- */
static void slice(void) {
    if ((++C.ops & 127) != 0) return;
    if (C.sync > 0) {
        if (perf_now() - C.syncStart > 8000)
            RT(C.syncNode, "값을 돌려주는 함수가 8초 넘게 끝나지 않습니다 (무한 반복?)");
        return;
    }
    if (rt_mono() - C.sliceT > 4) gil_yield();
}

void jbc_slice(void) { slice(); } /* 컴파일된 함수 (cgen.c) 의 반복 — 8초 감시 */

int rt_frozen_env(Tk *tk, Env *env);

/* ---- 디버거 (--debug · JawBreaker Dev.) — 웹 판의 makeDbg 와 같은 규칙
 *   표준 입력: 시작 전에 "bp <파일> <줄>" … 다음 "go" · 멈춘 뒤 "run" · "over" · "into" · "out" · "stop" · 언제든
 *     "bp" · "unbp" · "clear"
 *   표준 출력: "@@JBDBG pause <파일>\t<줄>" · "@@JBDBG var <이름>\t<형식>\t<값>" (안쪽 환경부터 · 300자) · "@@JBDBG
 *     wait" (명령을 기다림)
 *   멈춘 동안은 GIL 을 놓음 (다른 run · 화면은 계속) · 값을 돌려주는 함수 안 (C.sync) 에서는 멈추지 않음 */
typedef struct {
    const char *file;
    int line;
} Bp;

static Bp *BPS_;
static int NBPS_;
static int DBG_MODE;
static Dc *DBG_DC;
static int DBG_DEPTH;
static pthread_mutex_t DBG_MU = PTHREAD_MUTEX_INITIALIZER;

static int dbgReadLine(char *b, int n) {
    if (!fgets(b, n, stdin)) return 0;
    size_t L = strlen(b);
    while (L && (b[L - 1] == '\n' || b[L - 1] == '\r')) b[--L] = 0;
    return 1;
}

static void dbgBp(const char *ln, int on) { /* "bp 파일 줄" — 파일은 프로젝트 기준 (공백 없음 · \ 도 /) */
    char f[512];
    int line = 0;
    if (sscanf(ln, "%511s %d", f, &line) != 2) return;
    for (char *q = f; *q; q++)
        if (*q == '\\') *q = '/';
    const char *in = jb_in(f);
    for (int i = 0; i < NBPS_; i++)
        if (BPS_[i].file == in && BPS_[i].line == line) {
            if (!on) BPS_[i] = BPS_[--NBPS_];
            return;
        }
    if (on) {
        BPS_ = jb_realloc(BPS_, sizeof(Bp) * (NBPS_ + 1));
        BPS_[NBPS_].file = in;
        BPS_[NBPS_].line = line;
        NBPS_++;
    }
}

static int dbgCmd(const char *ln) { /* 0 = 계속 기다림 · 1 = 이어 감 */
    if (!strncmp(ln, "bp ", 3)) {
        dbgBp(ln + 3, 1);
        return 0;
    }
    if (!strncmp(ln, "unbp ", 5)) {
        dbgBp(ln + 5, 0);
        return 0;
    }
    if (!strcmp(ln, "clear")) {
        NBPS_ = 0;
        return 0;
    }
    if (!strcmp(ln, "go") || !strcmp(ln, "run")) {
        DBG_MODE = 0;
        return 1;
    }
    if (!strcmp(ln, "into")) {
        DBG_MODE = 1;
        return 1;
    }
    if (!strcmp(ln, "over")) {
        DBG_MODE = 2;
        return 1;
    }
    if (!strcmp(ln, "out")) {
        DBG_MODE = 3;
        return 1;
    }
    if (!strcmp(ln, "stop")) {
        extern void comp_release_all(void);
        comp_release_all();
        fflush(stdout);
        _exit(0);
    }
    return 0;
}

void rt_debug_start(void) { /* 시작 전: 중단점을 받고 "go" 까지 */
    if (!RT_OPT.debug) return;
    printf("@@JBDBG ready\n");
    fflush(stdout);
    char b[1024];
    while (dbgReadLine(b, sizeof b))
        if (dbgCmd(b)) break;
}

static Dc *dcFind(Env *env) {
    for (Env *e = env; e; e = e->p)
        if (e->dc) return e->dc;
    return NULL;
}

static int dbgHit(Node *st, Env *env) {
    if (!st->line || !st->file) return 0;
    for (int i = 0; i < NBPS_; i++)
        if (BPS_[i].line == st->line && !strcmp(BPS_[i].file, st->file)) return 1;
    if (!DBG_MODE) return 0;
    Dc *dc = dcFind(env);
    int n = dc ? dc->n : 0;
    if (DBG_MODE == 1) return 1;
    if (DBG_MODE == 2) return dc == DBG_DC && n <= DBG_DEPTH;
    return dc == DBG_DC && n < DBG_DEPTH;
}

static void dbgPause(Node *st, Env *env) {
    /* 1) GIL 을 잡은 채로 알릴 글을 모두 만듦 (변수) 2) GIL 을 놓고 디버그 잠금 (여러 run 이 같이 멈추면 차례로 — GIL
     * 과 잠금이 엇갈려 굳지 않게) 3) 명령을 기다림 */
    size_t cap = 4096, len = 0;
    char *out = jb_alloc(cap);
    out[0] = 0;
#define PUT(...) \
    do { \
        int k_ = snprintf(NULL, 0, __VA_ARGS__); \
        if (len + k_ + 1 > cap) { \
            cap = (len + k_ + 1) * 2; \
            out = jb_realloc(out, cap); \
        } \
        snprintf(out + len, cap - len, __VA_ARGS__); \
        len += k_; \
    } while (0)
    PUT("@@JBDBG pause %s\t%d\n", st->file, st->line);
    const char *seen[512];
    int ns = 0;
    for (Env *e = env; e; e = e->p)
        for (int i = e->n - 1; i >= 0; i--) {
            Slot *sl = e->s[i];
            int dup = 0;
            for (int k = 0; k < ns; k++)
                if (seen[k] == sl->name) dup = 1;
            if (dup || ns >= 512) continue;
            seen[ns++] = sl->name;
            char *t = fmt_any(sl->v);
            size_t L = strlen(t);
            for (size_t q = 0; q < L; q++)
                if (t[q] == '\n' || t[q] == '\r' || t[q] == '\t') t[q] = ' ';
            PUT("@@JBDBG var %s\t%s\t%.300s%s\n", sl->name, ty_name(sl->ty), t, L > 300 ? "…" : "");
            free(t);
        }
    PUT("@@JBDBG wait\n");
#undef PUT
    Dc *dc = dcFind(env);
    gil_unlock();
    pthread_mutex_lock(&DBG_MU);
    fputs(out, stdout);
    fflush(stdout);
    free(out);
    char b[1024];
    int go = 0;
    while (!go && dbgReadLine(b, sizeof b)) go = dbgCmd(b);
    DBG_DC = dc;
    DBG_DEPTH = dc ? dc->n : 0;
    printf("@@JBDBG resume\n");
    fflush(stdout);
    pthread_mutex_unlock(&DBG_MU);
    gil_lock();
}

/* 문장마다 먼저 — 멈춤 (terminateThis) · 일시 정지 · 귀속 오브젝트의 차례 (컴파일된 몸통도 같은 것을 부름 · jbc_gate) */
static inline int seqGate(Env *env) {
    if (env->tk && tk_dead(env->tk)) return S_DEAD;
    if (env->tk && tk_paused(env->tk)) { /* 팝업 장면 · jaw.freezeRun */
        while (tk_paused(env->tk) && !tk_dead(env->tk)) rt_wait_frame();
        if (tk_dead(env->tk)) return S_DEAD;
    }
    if (RT_PAUSE && C.sync == 0) { /* 일시 정지 — 다른 run · 화면은 그대로 (GIL 을 놓고 기다림) */
        while (RT_PAUSE && !(env->tk && tk_dead(env->tk))) rt_wait_frame();
        if (env->tk && tk_dead(env->tk)) return S_DEAD;
    }
    if (C.sync == 0 && env_self(env)) {
        int g = gfx_seq_gate(env);
        if (g != S_OK) return g;
    }
    return S_OK;
}

int jbc_gate(void *env) { return seqGate(env); }

/* (3단계) 컴파일된 몸통의 문 — 귀속 여부를 몸통마다 기억 (env_self 를 문장마다 끝까지 따라가지 않음 · 실행 중
 * BelongObj 하면 JBC_BGEN 이 바뀌어 다시 봄) */
int JBC_BGEN;

int jbc_gate2(void *ev, int *bd) {
    Env *env = ev;
    if (*bd != -2 && *bd != JBC_BGEN) *bd = env_self(env) ? -2 : JBC_BGEN;
    if (*bd == -2) return seqGate(env);
    if (env->tk && tk_dead(env->tk)) return S_DEAD;
    if (env->tk && tk_paused(env->tk)) {
        while (tk_paused(env->tk) && !tk_dead(env->tk)) rt_wait_frame();
        if (tk_dead(env->tk)) return S_DEAD;
    }
    if (RT_PAUSE && C.sync == 0) {
        while (RT_PAUSE && !(env->tk && tk_dead(env->tk))) rt_wait_frame();
        if (env->tk && tk_dead(env->tk)) return S_DEAD;
    }
    return S_OK;
}

/* (3단계) 리스트 빠른 길 — 숫자 항목이면 바로 · 아니면 *ok = 0 (오류를 내지 않음: 컴파일된 쪽이 그 식 · 문장을
 * 실행기로 다시) */
extern Node *jbc_nd(int i);

static int jbcChkN(int w, double *x) { /* dynChk 의 숫자 쪽 (w = 0 이면 확인 없음) */
    if (!w || w == TY_FLOAT || w == TY_BIT || w == -1) return 1;
    if (w == TY_INT) {
        *x = trunc(*x);
        return 1;
    }
    return 0;
}

double jbc_lget(int i, void *env, double ix, int *ok) {
    if (!*ok) return 0;
    Node *e = jbc_nd(i);
    Value *L = ev_ref(e->a, env);
    if (L && ROWMAT(L) && ix >= 1 && ix < L->u.m->c + 1) {
        double x = L->u.m->d[(int)ix - 1];
        if (!jbcChkN(e->chk, &x)) *ok = 0;
        return x;
    }
    if (!L || L->k != V_LIST || !(ix >= 1 && ix <= L->u.l->n)) {
        *ok = 0;
        return 0;
    }
    Value *it = &L->u.l->items[(int)ix - 1];
    if (it->k != V_NUM) {
        *ok = 0;
        return 0;
    }
    double x = it->u.n;
    if (!jbcChkN(e->chk, &x)) {
        *ok = 0;
        return 0;
    }
    return x;
}

double jbc_chkn(int i, double x, int *ok) {
    if (*ok && !jbcChkN(jbc_nd(i)->chk, &x)) *ok = 0;
    return x;
}

int jbc_lset(int i, void *env, double ix, double x) {
    Node *s = jbc_nd(i);
    Value *L = ev_refw(s->a, env);
    if (L && ROWMAT(L) && ix >= 1 && ix < L->u.m->c + 1) {
        if (!jbcChkN(s->expr->chk, &x)) return 0;
        L->u.m->d[(int)ix - 1] = x;
        return 1;
    }
    if (!L || L->k != V_LIST || !(ix >= 1 && isfinite(ix) && ix <= L->u.l->n)) return 0;
    if (!jbcChkN(s->expr->chk, &x)) return 0;
    l_mut(L);
    Value *it = &L->u.l->items[(int)ix - 1];
    v_free(it);
    *it = v_num(x);
    return 1;
}

static double *jbcMat(Node *a, void *env, double r, double c) { /* 행렬 칸 (범위 밖 · 행렬 아님 = NULL) */
    Value *m = ev_ref(a, env);
    if (!m || m->k != V_MAT) return NULL;
    if (!(r >= 1 && r <= m->u.m->r && c >= 1 && c <= m->u.m->c)) return NULL;
    return &m->u.m->d[((int)r - 1) * m->u.m->c + (int)c - 1];
}

double jbc_mget(int i, void *env, double r, double c, int *ok) {
    if (!*ok) return 0;
    Node *e = jbc_nd(i);
    double *p = jbcMat(e->a, env, r, c);
    if (!p) {
        *ok = 0;
        return 0;
    }
    double x = *p;
    if (!jbcChkN(e->chk, &x)) {
        *ok = 0;
        return 0;
    }
    return x;
}

int jbc_mset(int i, void *env, double r, double c, double x) {
    Node *s = jbc_nd(i);
    if (!jbcChkN(s->expr->chk, &x)) return 0;
    double *p = jbcMat(s->a, env, r, c);
    if (!p) return 0;
    *p = x;
    return 1;
}

void *jbc_lzs(void *env, int i, double x) { /* sp = 2 변수: 실행기가 읽을 칸을 지금 환경에 (있으면 값만) */
    Node *d = jbc_nd(i);
    Slot *s = env_own((Env *)env, d->name);
    if (s) {
        v_free(&s->v);
        s->v = v_num(x);
        return s;
    }
    return env_def((Env *)env, d->name, d->ty, NULL, v_num(x));
}

int jbc_goto(int li) { /* seq 의 S_GOTO 와 같음: 이 목록에서 그 줄 (같은 파일) 을 찾으면 그 번호 · 없으면 -1 */
    extern NodeList *jbc_nl(int i);
    NodeList *l = jbc_nl(li);
    for (int q = 0; q < l->n; q++)
        if (l->v[q]->line == C.gotoLine && l->v[q]->file == C.gotoFile) {
            slice();
            return q;
        }
    return -1;
}

void *jbc_take(void *env) { return env_take(env); }

void jbc_give(void *env) { env_give(env); }

double jbc_perf(void) { return perf_now(); }

int seq(NodeList *l, int i, Env *env) {
    /* 컴파일된 몸통 (cgen.c 2단계) — 함수 포인터가 아닌 직접 부르기 (wasm Asyncify 는 함수 포인터 안에서 멈추지 못함)
     * */
    if (i == 0 && l->cb) {
        extern int jbc_body(int k, void *env);
        return jbc_body(l->cb - 1, env);
    }
    for (; i < l->n; i++) {
        {
            int g = seqGate(env);
            if (g != S_OK) return g;
        }
        if (RT_OPT.debug && C.sync == 0 && dbgHit(l->v[i], env)) dbgPause(l->v[i], env); /* 디버거 (--debug 일 때만) */
        int r = exec(l->v[i], env);
        /* 식 안에서 부른 값 함수의 sendto · terminateThis · 귀속 해제 (문장 끝에서) */
        if (r == S_OK && C.sig) {
            r = C.sig;
            C.sig = 0;
        }
        if (r == S_GOTO) {
            int g = -1;
            for (int q = 0; q < l->n; q++)
                if (l->v[q]->line == C.gotoLine && l->v[q]->file == C.gotoFile) {
                    g = q;
                    break;
                }
            if (g < 0) return r;
            slice();
            i = g - 1;
            continue;
        }
        if (r != S_OK) return r;
    }
    return S_OK;
}

/* 블록: var 가 없으면 새 환경 없이 (반복마다 만들고 지우지 않음) — 이 블록에서 새 변수가 생기지 않으므로 같음 */
int block(NodeList *l, Env *env) {
    if (!l->decl) {
        l->decl = 1;
        for (int i = 0; i < l->n; i++)
            if (l->v[i]->k == N_VAR && !l->v[i]->pub) {
                l->decl = 2;
                break;
            }
    }
    if (l->decl == 1) return seq(l, 0, env);
    Env *b = env_take(env);
    int r = seq(l, 0, b);
    env_give(b);
    return r;
}

/* try { } catch { }: 안에서 난 오류를 잡아 catch 로 — 오류 글은 e 로 (부른 함수 안의 오류도) */
static int runCatch(Node *s, Env *env, const char *msg) {
    if (!s->name) return block(&s->els, env);
    Env *e2 = env_new(env);
    env_def(e2, s->name, TY_STRING, NULL, v_str(msg));
    return seq(&s->els, 0, e2);
}

typedef struct { /* 오류로 건너뛴 뒤 되돌릴 것 */
    int sync, dn;
    Node *syncNode, *idOvNode;
    const char *selfNow, *idOv;
    struct Obj *curObj;
    Dc *dc;
} TryKeep;

static TryKeep tryKeep(Env *env) {
    Dc *d = dcOf(env);
    TryKeep k = {C.sync, d->n, C.syncNode, C.idOvNode, C.selfNow, C.idOv, C.curObj, d};
    return k;
}

static void tryBack(const TryKeep *k) {
    C.sync = k->sync;
    C.syncNode = k->syncNode;
    C.idOvNode = k->idOvNode;
    C.idOv = k->idOv;
    C.selfNow = k->selfNow;
    C.curObj = k->curObj;
    C.sig = 0;
    k->dc->n = k->dn;
}

#ifndef JB_WASM
extern __thread jmp_buf *JB_CATCH;
extern __thread char JB_CATCH_MSG[1024];

static int runTry(Node *s, Env *env) {
    TryKeep k = tryKeep(env);
    jmp_buf jb, *prev = JB_CATCH;
    JB_CATCH = &jb;
    if (!setjmp(jb)) {
        int r = block(&s->then, env);
        JB_CATCH = prev;
        return r;
    }
    JB_CATCH = prev;
    tryBack(&k);
    char m[1024];
    snprintf(m, sizeof m, "%s", JB_CATCH_MSG);
    return runCatch(s, env, m);
}
#else
/* wasm: 기다릴 수 있는 자리에서는 try 의 몸통을 코루틴으로 따로 돌리고 끝나기를 기다림 (JS 예외는 멈췄다 이어 가는
 * 자리를 지나지 못함) · 값을 돌려주는 함수 안 (기다리지 않음) 에서는 JS 의 try 로 바로 */
extern char JB_CATCH_MSG[1024];
void co_catch(void (*fn)(void *), void *ud);
int jbw_try_sync(Node *s, Env *env, int *r); /* wasm.c · 0 = 오류 */
void co_wait_ctr(volatile long *ctr);
void gfx_pip_mark(int m[3]);
void gfx_pip_back(const int m[3]);

typedef struct {
    Node *s;
    Env *env;
    int r, bad, pip[3];
    volatile long done;
    Ctl c;
    char msg[1024];
} TryCo;

static void tryCaught(void *a) {
    TryCo *t = a;
    t->bad = 1;
    gfx_pip_back(t->pip);
    snprintf(t->msg, sizeof t->msg, "%s", JB_CATCH_MSG);
    t->done++;
}

static void tryBody(void *a) {
    TryCo *t = a;
    double st = C.sliceT;
    C = t->c;
    C.sliceT = st;
    co_catch(tryCaught, t);
    t->r = block(&t->s->then, t->env);
    co_catch(NULL, NULL);
    t->c = C;
    t->done++;
}

static int runTry(Node *s, Env *env) {
    TryKeep k = tryKeep(env);
    if (C.sync > 0) {
        int r = S_OK, pip[3];
        gfx_pip_mark(pip);
        if (jbw_try_sync(s, env, &r)) return r;
        gfx_pip_back(pip);
        tryBack(&k);
        char m[1024];
        snprintf(m, sizeof m, "%s", JB_CATCH_MSG);
        return runCatch(s, env, m);
    }
    TryCo *t = jb_calloc(sizeof *t);
    t->s = s;
    t->env = env;
    t->c = C;
    gfx_pip_mark(t->pip);
    rt_spawn_now(tryBody, t);
    while (!t->done) co_wait_ctr(&t->done);
    int r = t->r;
    if (t->bad) {
        tryBack(&k);
        r = runCatch(s, env, t->msg);
    } else {
        double st = C.sliceT;
        C = t->c;
        C.sliceT = st;
    }
    free(t);
    return r;
}

int rt_try_body(Node *s, Env *env) { return block(&s->then, env); }
#endif

static int runIf(Node *s, Env *env) {
    if (s->isTry) return runTry(s, env);
    for (;;) {
        int r;
        if (evn(s->expr, env) != 0) r = block(&s->then, env);
        else if (s->hasEls) r = s->elseIf ? exec(s->els.v[0], env) : block(&s->els, env);
        else r = S_OK;
        if ((r == S_BREAK || r == S_CONT) && C.jump == s) {
            if (r == S_BREAK) return S_OK;
            slice();
            continue;
        }
        return r;
    }
}

static int runLoop(Node *s, Env *env) {
    double end = -1, cnt = 0, k = 0;
    if (s->ms) end = perf_now() + evn(s->ms, env);
    if (s->a) cnt = floor(evn(s->a, env)); /* loop [for (횟수)] — 처음에 한 번 읽음 · 0 이하 = 돌지 않음 */
    for (;;) {
        if (s->a && k++ >= cnt) return S_OK;
        if (end >= 0 && perf_now() >= end) return S_OK;
        if (s->expr && evn(s->expr, env) == 0) return S_OK;
        int r = block(&s->body, env);
        if ((r == S_BREAK || r == S_CONT) && C.jump == s) {
            if (r == S_BREAK) return S_OK;
            r = S_OK;
        }
        if (r != S_OK) return r;
        slice();
    }
}

int exec(Node *s, Env *env) {
    switch (s->k) {
        case N_USE:
        case N_LIB:
        case N_FUNC:
        case N_TYPE: return S_OK;
        case N_FASSIGN: { /* 값.필드 = 식; — 식을 먼저 (식이 변수를 바꿀 수 있음) 그다음 자리를 찾음 */
            Value v = dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->a->hasDims ? s->a->dims : NULL);
            Value *p = ev_refw(s->a, env);
            if (!p) {
                v_free(&v);
                RT(s, "값을 넣을 수 있는 변수가 아닙니다");
            }
            v_free(p);
            *p = v;
            return S_OK;
        }
        case N_VAR:
            if (s->pub) return S_OK;
            if (s->house) { /* var house: 같은 이름 · 같은 형식이면 같은 자리를 다시 씀 (값 그대로 · 초기값은 처음 한 번) */
                if (!HOUSE)
                    RT(s, "house 변수 '%s' 을(를) 만들기 전에 jaw.setVarHouse(공유 버퍼); 가 필요합니다", s->name);
                int r = s->ty == TY_MATRIX ? s->dims[0] : 1, c = s->ty == TY_MATRIX ? s->dims[1] : 1, hi = -1;
                for (int i = 0; i < NHV; i++)
                    if (!strcmp(HV[i].name, s->name)) hi = i;
                if (hi >= 0 && (HV[hi].ty != s->ty || HV[hi].r != r || HV[hi].c != c))
                    RT(s, "집에 이미 '%s' 이(가) 다른 형식으로 있습니다 (%s) — 같은 이름은 같은 형식으로만 씁니다",
                       s->name, ty_name(HV[hi].ty));
                if (hi < 0) {
                    int sz = s->ty == TY_INT ? 4 : s->ty == TY_BIT ? 1 : 8 * r * c, off = (HTOP + 7) & ~7;
                    if ((size_t)off + sz > HOUSE->n)
                        RT(s,
                           "변수 집이 가득 찼습니다 (%zu 바이트) — jaw.share 의 크기를 늘립니다 ('%s' 에 %d 바이트가 더 필요)",
                           HOUSE->n, s->name, (int)((size_t)off + sz - HOUSE->n));
                    HV = jb_realloc(HV, sizeof(HVar) * (NHV + 1));
                    HV[NHV] = (HVar){jb_in(s->name), s->ty, r, c, off};
                    hi = NHV++;
                    HTOP = off + sz;
                    Value v0 = s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->hasDims ? s->dims : NULL)
                                       : dflt(s->ty, s->dims);
                    for (int i = 0; i < r * c; i++)
                        hvPut(&HV[hi], i, v0.k == V_MAT ? v0.u.m->d[i] : v0.k == V_NUM ? v0.u.n : 0);
                    v_free(&v0);
                }
                Value v = s->ty == TY_MATRIX ? v_mat(r, c) : v_num(0);
                Slot *sl = env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL, v);
                if (sl->house) houseUnreg(sl);
                if (NHR == HRCAP) {
                    HRCAP = HRCAP ? HRCAP * 2 : 16;
                    HR = jb_realloc(HR, sizeof(HReg) * HRCAP);
                }
                HR[NHR] = (HReg){sl, hi, jb_alloc(sizeof(double) * r * c)};
                sl->house = ++NHR;
                for (int i = 0; i < r * c; i++) {
                    double x = hvGet(&HV[hi], i);
                    HR[NHR - 1].sh[i] = x;
                    slotSetNum(sl, i, x);
                }
                return S_OK;
            }
            if (s->priv) { /* var private: 같은 run 에서 이 선언이 다시 실행되면 오류 (반복문 · goTo) */
                Tk *t = env->tk;
                while (t && !t->runId) t = t->up;
                if (t) {
                    for (int q = 0; q < t->nprivDone; q++)
                        if (t->privDone[q] == s)
                            RT(s,
                               "private 변수 '%s' 은(는) 한 run 에서 한 번만 선언합니다 — 이 줄이 다시 실행되었습니다 (반복문 · goTo 밖으로 옮깁니다)",
                               s->name);
                    t->privDone = jb_realloc(t->privDone, sizeof(Node *) * (t->nprivDone + 1));
                    t->privDone[t->nprivDone++] = s;
                }
                PrivSeed *sd = NULL; /* 복제본: 원본의 값 이어받기 (같은 선언 먼저 · 없으면 같은 이름 · 형식) */
                if (t && t->up && t->up->nseed && !isRec(s->ty))
                    for (int k = 0; k < t->up->nseed; k++) {
                        PrivSeed *z = &t->up->seed[k];
                        if (z->name != s->name || z->ty != s->ty ||
                            (s->hasDims && (z->dims[0] != s->dims[0] || z->dims[1] != s->dims[1])))
                            continue;
                        if (z->n == s) {
                            sd = z;
                            break;
                        }
                        if (!sd) sd = z;
                    }
                if (sd) {
                    Slot *sl = env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL, v_copy(sd->v));
                    sl->priv = 1;
                    return S_OK;
                }
                Slot *sl = env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL,
                                   s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->hasDims ? s->dims : NULL)
                                           : dflt(s->ty, s->dims));
                if (isRec(s->ty)) fnBind(&sl->v, env);
                sl->priv = 1;
                return S_OK;
            }
            if (isRec(s->ty)) {
                Value v = s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, NULL) : dflt(s->ty, s->dims);
                fnBind(&v, env);
                env_def(env, s->name, s->ty, NULL, v);
                return S_OK;
            }
            env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL,
                    s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->hasDims ? s->dims : NULL)
                            : dflt(s->ty, s->dims));
            return S_OK;
        case N_DSET: { /* data.이름.setPart(시작, 끝, 값); — 장치에 귀속돼 있으면 먼저 풂 (그 순간의 바이트를 고침) */
            /* setF64 · setI32 · setU8 — 그 자리를 고침 (공유 버퍼면 같이 쓰는 모두가 봄 · 아니면 나눠 쓰는 중일 때 새로
         * 만듦) */
            if (s->str) {
                Slot *sl = slot_of(s->info, s->name, env, s);
                Data *d = sl->v.u.dt;
                int w = s->str[3] == 'F' ? 8 : s->str[3] == 'I' ? 4 : 1;
                double ix = dIdx(s->args.v[0], env);
                if (ix < 0 || (ix + 1) * w > (double)d->n)
                    RT(s, "data.%s.%s(%.0f, …): 번호가 범위 밖입니다 (0 ~ %zu)", s->name, s->str, ix,
                       d->n / w ? d->n / w - 1 : 0);
                Value x = chkd(ev(s->args.v[1], env), s->args.v[1]);
                double xv = x.k == V_NUM ? x.u.n : 0;
                v_free(&x);
                if (d->rc > 1 && !d->shared) {
                    unsigned char *o = jb_alloc(d->n ? d->n : 1);
                    memcpy(o, d->b, d->n);
                    size_t n = d->n;
                    v_free(&sl->v);
                    sl->v = v_data_own(o, n);
                    d = sl->v.u.dt;
                }
                size_t o = (size_t)ix * w;
                if (d == HOUSE) house_flush();
                if (w == 8) memcpy(d->b + o, &xv, 8);
                else if (w == 4) {
                    int32_t y = (int32_t)(xv != xv             ? 0
                                          : xv > 2147483647.0  ? 2147483647
                                          : xv < -2147483648.0 ? (-2147483647 - 1)
                                                               : (int64_t)xv);
                    memcpy(d->b + o, &y, 4);
                } else d->b[o] = (unsigned char)((int64_t)xv & 255);
                if (d == HOUSE) house_load(); /* 집 버퍼를 직접 고침: 집 변수에 바로 보이게 */
                return S_OK;
            }
            Value t = ev(s->args.v[2], env), v = to_data(t);
            v_free(&t);
            Slot *sl = slot_of(s->info, s->name, env, s);
            Data *d = sl->v.u.dt;
            size_t a, e;
            dRange(s, env, d->n, &a, &e);
            size_t k = v.u.dt->n, m = a + k + (d->n - e);
            if (d->shared) { /* 공유 버퍼: 크기 고정 · 같은 자리에 씀 */
                if (d == HOUSE) house_flush();
                if (m != d->n) {
                    v_free(&v);
                    RT(s,
                       "data.%s 은(는) 공유 버퍼 (jaw.share) 라 크기를 바꿀 수 없습니다 — setPart 는 같은 길이로만 씁니다 (%zu 바이트 자리에 %zu 바이트)",
                       s->name, e - a, k);
                }
                if (k) memcpy(d->b + a, v.u.dt->b, k);
                if (d == HOUSE) house_load();
                v_free(&v);
                return S_OK;
            }
            if (d->rc == 1 && v.u.dt != d) { /* 혼자 쓰는 바이트: 그 자리에서 고침 (같은 길이면 복사 없음) */
                if (m > d->n) d->b = jb_realloc(d->b, m);
                if (m != d->n) memmove(d->b + a + k, d->b + e, d->n - e);
                if (k) memcpy(d->b + a, v.u.dt->b, k);
                d->n = m;
            } else { /* 다른 값과 나눠 쓰는 중: 새로 만듦 */
                unsigned char *o = jb_alloc(m ? m : 1);
                memcpy(o, d->b, a);
                if (k) memcpy(o + a, v.u.dt->b, k);
                memcpy(o + a + k, d->b + e, d->n - e);
                v_free(&sl->v);
                sl->v = v_data_own(o, m);
            }
            v_free(&v);
            return S_OK;
        }
        case N_ASSIGN: {
            Slot *sl = slot_of(s->info, s->name, env, s);
            { /* s = s + "글자" (· 숫자 · 다른 변수): 그 자리에 이어 붙임 (매번 통째로 복사하지 않음) — 오른쪽이 부작용 없는 것일 때만 */
                Node *x = s->expr;
                if (x->k == N_BIN && x->op == '+' && x->ty == TY_STRING && !x->chk && x->a->k == N_ID &&
                    x->a->name == s->name && x->a->info == s->info && !x->a->chk &&
                    (x->b->k == N_STR || x->b->k == N_NUM || (x->b->k == N_ID && !x->b->chk)) && sl->ty == TY_STRING &&
                    sl->v.k == V_STR) {
                    Value b = ev(x->b, env);
                    char *y = fmt_val(b, x->b->ty);
                    v_free(&b);
#ifdef JB_WASM /* wasm: strlen 이 느려서 길이를 기억 (value.c 의 JB_SLEN_*) · realloc 은 제자리로 못 늘리면 통째로 복사 → 칸을 1.5배씩 */
                    extern const char *JB_SLEN_P;
                    extern size_t JB_SLEN_N;
                    size_t la = sl->v.u.s == JB_SLEN_P ? JB_SLEN_N : strlen(sl->v.u.s), lb = strlen(y);
                    if (la + lb + 1 > malloc_usable_size(sl->v.u.s))
                        sl->v.u.s = jb_realloc(sl->v.u.s, (la + lb + 1) * 3 / 2 + 16);
                    JB_SLEN_P = sl->v.u.s;
                    JB_SLEN_N = la + lb;
#else
                    size_t la = strlen(sl->v.u.s), lb = strlen(y);
                    sl->v.u.s = jb_realloc(sl->v.u.s, la + lb + 1);
#endif
                    memcpy(sl->v.u.s + la, y, lb + 1);
                    free(y);
                    return S_OK;
                }
            }
            /* 숫자 → 숫자 변수: 값을 만들지 않고 (dco · co 와 같은 변환) */
            if (numTy(sl->ty) && numTy(s->expr->ty) && !s->expr->chk && sl->v.k == V_NUM) {
                double x = evn(s->expr, env);
                sl = slot_of(s->info, s->name, env, s);
                sl->v.u.n = sl->ty == TY_INT ? i32(x) : sl->ty == TY_BIT ? (x != 0) : x;
                return S_OK;
            }
            int sk;
            Value v = dco(chkd(ev(s->expr, env), s->expr), sl->ty, sl->dims, &sk);
            if (sk) return S_OK; /* data 가 이 형식에 맞지 않음 → 그대로 둠 */
            sl = slot_of(s->info, s->name, env, s);
            v_free(&sl->v);
            sl->v = v;
            return S_OK;
        }
        case N_EASSIGN: {
            if (s->isList) {
                Value *L = ev_refw(s->a, env);
                Value tmp;
                int own = 0;
                if (!L) {
                    tmp = ev(s->a, env);
                    L = &tmp;
                    own = 1;
                }
                if (s->anyBase &&
                    ROWMAT(L)) { /* 숫자만 든 줄: 그 칸이면 바로 · 글자를 넣거나 늘리면 compound 로 바꿔서 */
                    double i = s->strKey ? 0 : chkd(ev(s->b, env), s->b).u.n;
                    Value v = s->strKey ? v_num(0) : chkd(ev(s->expr, env), s->expr);
                    if (!own) L = ev_refw(s->a, env);
                    if (!s->strKey && v.k == V_NUM && i >= 1 && i < L->u.m->c + 1) {
                        L->u.m->d[(int)i - 1] = v.u.n;
                        if (own) v_free(&tmp);
                        return S_OK;
                    }
                    Value l = v_list(1);
                    for (int q = 0; q < L->u.m->c; q++) list_push(l.u.l, v_num(L->u.m->d[q]));
                    v_free(L);
                    *L = l;
                    if (!s->strKey) {
                        if (!(i >= 1) || i > 1e6) {
                            char *t = fmt_any(v_num(i));
                            RT(s->b, "리스트 번호는 1 ~ 1000000 이어야 합니다 (받은 값: %s)", t);
                        }
                        while (L->u.l->n < (int)i) list_push(L->u.l, v_num(0));
                        v_free(&L->u.l->items[(int)i - 1]);
                        L->u.l->items[(int)i - 1] = v;
                        if (own) v_free(&tmp);
                        return S_OK;
                    }
                    v_free(&v);
                }
                if (s->anyBase && L->k != V_LIST) {
                    char *k = kind_txt(*L);
                    RT(s, "[번호] 는 리스트 · compound 에만 쓸 수 있습니다 (값: %s)", k);
                }
                if (s->strKey) { /* c["이름"] = 값; — 있으면 바꾸고 없으면 [이름, 값] 을 덧붙임 */
                    char *k = evs(s->b, env);
                    Value v = chkd(ev(s->expr, env), s->expr);
                    if (!own) L = ev_refw(s->a, env);
                    l_mut(L);
                    Value *p = keyOf(L->u.l, k);
                    if (p) {
                        v_free(p);
                        *p = v;
                    } else {
                        Value pr = v_list(1);
                        list_push(pr.u.l, v_str(k));
                        list_push(pr.u.l, v);
                        list_push(L->u.l, pr);
                    }
                    free(k);
                    if (own) v_free(&tmp);
                    return S_OK;
                }
                double i = chkd(ev(s->b, env), s->b).u.n;
                if (!(i >= 1) || !isfinite(i)) {
                    char *t = fmt_any(v_num(i));
                    RT(s->b, "리스트 번호는 1 이상이어야 합니다 (받은 값: %s)", t);
                }
                if (!own) L = ev_refw(s->a, env);
                if (i > L->u.l->n && i > 1e6) {
                    char *t = fmt_any(v_num(i));
                    RT(s->b, "리스트 번호 %s 이(가) 너무 큽니다 (최대 1000000)", t);
                }
                l_mut(L);
                while (L->u.l->n < (int)trunc(i)) list_push(L->u.l, v_num(0));
                int k = lix(i, L->u.l, s, 0);
                Value v = chkd(ev(s->expr, env), s->expr);
                if (!own) L = ev_refw(s->a, env);
                if (!L->u.l->comp && (v.k == V_LIST || v.k == V_MAT)) {
                    char *kt = kind_txt(v);
                    RT(s->expr, "리스트에는 숫자나 문자열만 넣을 수 있습니다 (받은 값: %s) — compound 를 쓰세요", kt);
                }
                if (k >= L->u.l->n) k = L->u.l->n - 1;
                l_mut(L);
                v_free(&L->u.l->items[k]);
                L->u.l->items[k] = v;
                if (own) v_free(&tmp);
                return S_OK;
            }
            int r = 0, cc = 0;
            double *d;
            Value *m = NULL;
            if (s->a->k == N_OBJPROP) d = gfx_objmat(s->a, env, &r, &cc);
            else {
                m = ev_refw(s->a, env);
                if (!m) RT(s, "값을 넣을 수 있는 변수가 아닙니다");
                if (s->anyMat && m->k != V_MAT) {
                    char *k = kind_txt(*m);
                    RT(s, "[행, 열] 은 행렬에만 쓸 수 있습니다 (값: %s)", k);
                }
                d = m->u.m->d;
                r = m->u.m->r;
                cc = m->u.m->c;
            }
            double vi = evn(s->b, env), vj = evn(s->c, env);
            double v = chkd(ev(s->expr, env), s->expr).u.n;
            if (s->a->k == N_OBJPROP) d = gfx_objmat(s->a, env, &r, &cc);
            else {
                m = ev_refw(s->a, env);
                d = m->u.m->d;
            }
            int k = ix(vi, r, "행", s) * cc + ix(vj, cc, "열", s);
            if (d[k] == v) return S_OK;
            double old = d[k];
            d[k] = v;
            if (s->a->k == N_OBJPROP) gfx_eassign_obj(s->a, env, k, v, old);
            return S_OK;
        }
        case N_OASSIGN: return gfx_oassign(s, env);
        case N_IF: return runIf(s, env);
        case N_LOOP: return runLoop(s, env);
        case N_RUN: return block(&s->body, env);
        case N_CALL: {
            int r;
            if (s->target == M_JAW || s->target == M_LIST) r = jaw_call(s, env);
            else if (s->target == M_EXT) r = ext_call(s, env);
            else if (s->target == M_USER) {
                Node *def = s->tdef;
                Dc *dc = dcOf(env);
                if (s->cross) {
                    r = loadedCall(s, s->tmod, def, env);
                    if (r == S_OK && C.sig) {
                        r = C.sig;
                        C.sig = 0;
                    }
                    return r;
                }
                if (dc->n >= 200) RT(s, "함수 호출이 너무 깊습니다 (무한 재귀?)");
                /* .jb 의 func 는 그 파일 (그 오브젝트) 의 변수 위에서 */
                Env *fenv = env_take(s->tmod->isLib ? lib_env(s->tmod->name) : envRoot(env));
                fenv->dc = dc;
                fenv->tk = env->tk;
                for (int i = 0; i < def->nparams; i++)
                    env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims,
                            dcoD(chkd(ev(s->args.v[i], env), s->args.v[i]), def->params[i].ty, def->params[i].dims));
                dc->n++;
                r = seq(&def->body, 0, fenv);
                dc->n--;
                if (r == S_RET) {
                    v_free(&C.ret);
                    r = S_OK;
                }
                if (r == S_GOTO)
                    jb_fail(
                        C.gotoFile, C.gotoAt,
                        "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)",
                        C.gotoLine, C.gotoLine);
                env_give(fenv);
            } else if (s->target == M_METH) r = methCall(s, env, NULL);
            else if (s->target == M_FNV) r = fnvRun(s, env, NULL);
            else if (s->target == M_BELONG) r = gfx_belong(s, env);
            else if (s->target == M_GLM) r = S_OK; /* glm.setGL(); 은 검사 때 정함 (P.gl) */
            else r = gfx_call(s, env);
            if (r == S_OK && C.sig) {
                r = C.sig;
                C.sig = 0;
            } /* 값 함수 안의 sendto · 귀속 해제 */
            return r;
        }
    }
    RT(s, "알 수 없는 문장입니다");
    return S_OK;
}
