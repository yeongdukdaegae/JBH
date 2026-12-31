/* run/u05_threads.c — 실행 스레드 · run id · breakRun · deBug 항목
 * run.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
#ifndef JB_WASM /* wasm 판은 wasm.c (코루틴) */
/* ---------- 실행 (스레드) ---------- */
static pthread_mutex_t aliveM = PTHREAD_MUTEX_INITIALIZER;
static volatile int alive;

int rt_alive(void) { return alive; }

typedef struct {
    void (*fn)(void *);
    void *ud;
    int now;
} Spawn;

static volatile int handoffPending;
static pthread_cond_t handoffC = PTHREAD_COND_INITIALIZER;

static void *spawnMain(void *a) {
    Spawn s = *(Spawn *)a;
    free(a);
    if (s.now) { /* 만든 실행에게서 차례를 바로 넘겨받음 */
        pthread_mutex_lock(&Gm);
        while (!handoffPending) pthread_cond_wait(&handoffC, &Gm);
        handoffPending = 0;
        pthread_mutex_unlock(&Gm);
        C.sliceT = rt_mono();
    } else gil_lock();
    memset(&C, 0, sizeof C);
    C.sliceT = rt_mono();
    { /* 실행 오류는 이 run 만 끝냄 (main.c 의 jb_fail · RUN_CATCH) */
        extern __thread jmp_buf *RUN_CATCH;
        jmp_buf rj;
        RUN_CATCH = &rj;
        if (!setjmp(rj)) s.fn(s.ud);
        RUN_CATCH = NULL;
    }
    pthread_mutex_lock(&aliveM);
    alive--;
    pthread_mutex_unlock(&aliveM);
    fastAsleep();
    actAdd(-1);
    gil_unlock();
    return NULL;
}

static void spawnT(void (*fn)(void *), void *ud, int now);

void rt_spawn(void (*fn)(void *), void *ud) { spawnT(fn, ud, 0); }

void rt_spawn_now(void (*fn)(void *), void *ud) {
    if (C.sync > 0) {
        spawnT(fn, ud, 0);
        return;
    }
    Ctl save = C;
    spawnT(fn, ud, 1);
    /* 맨 앞에 줄 서서 새 실행이 처음 차례를 넘길 때 이어서 */
    pthread_mutex_lock(&Gm);
    if (!myW.init) {
        pthread_cond_init(&myW.c, NULL);
        myW.init = 1;
    }
    myW.go = 0;
    myW.next = qh;
    qh = &myW;
    if (!qt) qt = &myW;
    gWaiting++;
    handoffPending = 1;
    pthread_cond_signal(&handoffC);
    while (!myW.go) pthread_cond_wait(&myW.c, &Gm);
    pthread_mutex_unlock(&Gm);
    C = save;
    C.sliceT = rt_mono();
}

static void spawnT(void (*fn)(void *), void *ud, int now) {
    Spawn *s = jb_alloc(sizeof *s);
    s->fn = fn;
    s->ud = ud;
    s->now = now;
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
#ifndef JB_CONSOLE
    pthread_attr_setstacksize(&at, 32 << 20);
#endif
    pthread_mutex_lock(&aliveM);
    alive++;
    pthread_mutex_unlock(&aliveM);
    actAdd(1);
    if (pthread_create(&t, &at, spawnMain, s)) {
        fprintf(stderr, "실행(스레드)을 시작할 수 없습니다\n");
        _exit(1);
    }
    pthread_attr_destroy(&at);
}
#endif
typedef struct {
    NodeList *body;
    Env *env;
} RunArg;

static void runThread(void *a) {
    RunArg r = *(RunArg *)a;
    free(a);
    rt_run_body_thread(r.body, r.env);
}

/* run{ } 몸통을 이 스레드에서 끝까지 — sendto 면 그 파일로 넘어감 */
int rt_run_body_thread(NodeList *body, Env *env) {
    int r = seq(body, 0, env);
    if (env && env->tk && env->tk->runId) env->tk->ended = 1; /* jaw.runState = 2 */
    if (r == S_SEND) {
        const char *p = C.send;
        rt_sys("→ sendto %s", p);
        rt_sleep_ms(0);
        r = rt_run_task_up(p, rt_pip_tk(env));
    }
    if (r == S_GOTO)
        jb_fail(
            C.gotoFile, C.gotoAt,
            "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)",
            C.gotoLine, C.gotoLine);
    return r;
}

void rt_module_vars(Module *m, Env *env) {
    if (m->ext) rt_module_vars(m->ext, env); /* 부모 먼저 · 내가 같은 이름을 다시 선언하면 같은 자리에 내 값 */
    /* N_CALL = 최상위 jaw.setMaxCore */
    for (int i = 0; i < m->ast.n; i++)
        if (m->ast.v[i]->k == N_VAR || m->ast.v[i]->k == N_CALL) exec(m->ast.v[i], env);
}

static void extThread(void *a) {
    RunArg r = *(RunArg *)a;
    free(a);
    C.selfNow = env_self(r.env);
    rt_run_body_thread(r.body, r.env);
}

static void spawnRun(NodeList *body, Env *env) {
    RunArg *a = jb_alloc(sizeof *a);
    a->body = body;
    a->env = env;
    rt_spawn_now(runThread, a);
}

/* ---- run 의 id · jaw.breakRun · freezeRun · reviveRun ----
 *   run call 이름 { } = 그 이름 · 이름이 없으면 파일 경로 (프로젝트 기준) + 그 파일에서 몇 번째 run 인지로 만든 고정
 *     16진수 16자리 (xxxx-xxxx-xxxx-xxxx · 실행할 때마다 같음)
 *   run 마다 제 Tk (up = 바깥 파일 · 오브젝트 · deBug 의 Tk) — 같은 id 의 run 이 여럿 (복제한 오브젝트 · setup 을 두
 *     번) 이면 모두 */
/* env = 그 run 의 환경 (귀속은 실행 중에도 바뀜 — dis.BelongObj — 그래서 오브젝트는 그때그때 env_self) */
typedef struct {
    const char *id;
    Tk *tk;
    Env *env;
} RunReg;

static RunReg *RUNS;
static int NRUNS, CAPRUNS;

const char *rt_run_id(Node *run, Module *m) {
    if (run->name) return run->name;
    if (!run->str) {
        int k = 0;
        for (int i = 0; i < m->ast.n && m->ast.v[i] != run; i++)
            if (m->ast.v[i]->k == N_RUN) k++;
        unsigned long long h = 0xcbf29ce484222325ULL; /* FNV-1a 64 (Lite 와 같은 값) */
        const char *f = m->file ? m->file : "";
        for (const unsigned char *q = (const unsigned char *)f; *q; q++) {
            h ^= *q == '\\' ? '/' : *q;
            h *= 0x100000001b3ULL;
        }
        char ks[24];
        snprintf(ks, sizeof ks, "#%d", k);
        for (const unsigned char *q = (const unsigned char *)ks; *q; q++) {
            h ^= *q;
            h *= 0x100000001b3ULL;
        }
        char o[24];
        snprintf(o, sizeof o, "%04llx-%04llx-%04llx-%04llx", (h >> 48) & 0xffff, (h >> 32) & 0xffff, (h >> 16) & 0xffff,
                 h & 0xffff);
        /* run->str 에 넣지 않음 — 그 자리는 run belongObj 표시 (넣으면 두 번째부터 장면 · 장면 칸 run 이 건너뛰어짐)
         * */
        return jb_in(o);
    }
    return run->str;
}

Env *rt_run_env(Env *parent, Node *run, Module *m) {
    Env *renv = env_new(parent);
    renv->dc = jb_calloc(sizeof(Dc));
    Tk *t = jb_calloc(sizeof(Tk));
    t->up = parent ? parent->tk : NULL;
    t->runId = jb_in(rt_run_id(run, m));
    renv->tk = t;
    /* 멈춘 run (제 것 · 바깥 오브젝트 · 파일이 멈춤) 은 목록에서 뺌 */
    int w = 0;
    for (int i = 0; i < NRUNS; i++)
        if (!tk_dead(RUNS[i].tk)) RUNS[w++] = RUNS[i];
    NRUNS = w;
    if (NRUNS == CAPRUNS) {
        CAPRUNS = CAPRUNS ? CAPRUNS * 2 : 16;
        RUNS = jb_realloc(RUNS, sizeof(RunReg) * CAPRUNS);
    }
    RUNS[NRUNS].id = t->runId;
    RUNS[NRUNS].tk = t;
    RUNS[NRUNS].env = renv;
    NRUNS++;
    return renv;
}

static int runKnown(const char *id) { /* 프로젝트의 run 중 그 id 가 있는지 (이름 · 자동 id) */
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i];
        for (int j = 0; j < m->ast.n; j++)
            if (m->ast.v[j]->k == N_RUN && !strcmp(rt_run_id(m->ast.v[j], m), id)) return 1;
    }
    return 0;
}

/* 그 파일이 DisPlayer · obJector 를 씀 (오브젝트가 있는 코드) — 라이브러리 · 모르면 막지 않음 */
int runDisOk(const char *file) {
    Module *m = file ? task_by_path(file) : NULL;
    if (!m) return 1;
    for (int i = 0; i < m->nuses; i++)
        if (!strcmp(m->uses[i].lib, "DisPlayer") || !strcmp(m->uses[i].lib, "obJector")) return 1;
    return 0;
}

int rt_run_ctl(
    const char *full,
    int op) { /* full = "run" (일반 코드) · "run.오브젝트" (오브젝트 코드 · run id 에는 점이 없으므로 첫 점에서 나눔) */
    char id[160];
    snprintf(id, sizeof id, "%s", full);
    char *dot = strchr(id, '.');
    const char *obj = NULL;
    if (dot) {
        *dot = 0;
        obj = dot + 1;
    }
    int n = 0, st = 2;
    for (int i = 0; i < NRUNS; i++) {
        Tk *t = RUNS[i].tk;
        const char *so = env_self(RUNS[i].env);
        if (strcmp(RUNS[i].id, id) || tk_dead(t) || (obj ? (!so || strcmp(so, obj)) : so != NULL)) continue;
        /* 여럿이면 하나라도 돌면 0 · 다 얼었으면 1 */
        if (op == 3) {
            if (!t->ended) {
                int s = tk_paused(t) ? 1 : 0;
                if (s < st) st = s;
            }
            continue;
        }
        if (op == 0) t->dead = 1;
        else t->paused = op == 1;
        n++;
    }
    if (!runKnown(id)) return -1;
    return op == 3 ? st : n;
}

const char *rt_run_self(Env *env) {
    for (Tk *t = env ? env->tk : NULL; t; t = t->up)
        if (t->runId) return t->runId;
    return "";
}

/* 파일 최상위 var 를 만들고 run{ } 들을 차례로 시작 (각 run 은 첫 기다림까지 바로 실행 — 편집기와 같음) */
static int runForeign(const char *path);

Tk *rt_pip_tk(Env *env) {
    for (Tk *t = env ? env->tk : NULL; t; t = t->up)
        if (t->scn) return gfx_pip_child(t->scn);
    return NULL;
}

/* can.BelongScene 파일 — 그 장면이 열릴 때 엔진이 실행 */
int rt_scene_only(const char *path) {
    Module *m = task_by_path(path);
    return m && m->sceneBound;
}

int rt_run_task_here(const char *path) { return rt_run_task_up(path, NULL); }

int rt_run_task_up(const char *path, Tk *up) {
    /* loadedAtStart 가 있는 파일의 변수를 켜질 때 준비 */
    static int once;
    if (!once) {
        once = 1;
        for (int i = 0; i < P.ntasks; i++)
            if (P.tasks[i]->hasStart && strcmp(P.tasks[i]->file, path)) loadedEnv(P.tasks[i]);
    }
    if (rt_foreign_kind(path)) return runForeign(path); /* .py · .c · .cpp = 그 언어의 흐름 */
    Module *m = task_by_path(path);
    Env *env = env_new(NULL);
    if (up) {
        env->tk = jb_calloc(sizeof(Tk));
        env->tk->up = up;
    }
    /* 다른 파일에서 부르는 loadedAtStart 도 지금 도는 이 파일의 변수 위에서 */
    rt_module_vars(m, env);
    if (m->hasStart) m->startEnv = env;
    for (int i = 0; i < m->ast.n; i++) {
        /* run belongObj = 오브젝트가 생길 때만 · isCloned = 복제본에서만 */
        Node *r = m->ast.v[i];
        if (r->k != N_RUN || r->str || r->clo) continue;
        Env *renv = rt_run_env(env, r, m);
        env_add_run(env, renv);
        spawnRun(&r->body, renv);
    }
    return S_OK;
}

/* ---- jaw.deBug: 디버그 항목 (GIL 아래에서만 고침) ---- */
#ifndef JB_WASM
#include <setjmp.h>
extern __thread jmp_buf *JB_CATCH;
extern __thread char JB_CATCH_MSG[1024];
extern __thread const char *JB_CATCH_FILE;
extern __thread int JB_CATCH_LINE;
#else
extern char JB_CATCH_MSG[1024];
extern const char *JB_CATCH_FILE;
extern int JB_CATCH_LINE;
#endif
typedef struct Dbg {
    const char *id;
    Tk *tk;
    int running, on, line;
    char *msg, *file;
    struct Dbg *next;
} Dbg;

static Dbg *DBGS;

static Dbg *dbgOf(const char *id) {
    for (Dbg *d = DBGS; d; d = d->next)
        if (d->id == id) return d;
    return NULL;
}

static void dbgFail(Dbg *d) { /* 이 스레드에서 난 오류를 항목에 (처음 것만) · 로그에도 */
    if (!d->on) {
        d->on = 1;
        d->msg = jb_strdup(JB_CATCH_MSG);
        d->file = jb_strdup(JB_CATCH_FILE ? JB_CATCH_FILE : "");
        d->line = JB_CATCH_LINE;
    }
    printf("⚠ 디버그 '%s' — %s:%d  %s\n", d->id, jb_efile(JB_CATCH_FILE), JB_CATCH_LINE, JB_CATCH_MSG);
    fflush(stdout);
}

typedef struct {
    NodeList *body;
    Env *env;
    Dbg *d;
} DbgRun;
#ifndef JB_WASM /* wasm 판은 wasm.c (코루틴) */
static void debugRun(void *a) { /* deBug 파일의 run{ } 하나 — 오류는 잡아서 항목에 · 멈춤 (termDebug) 은 Tk.dead */
    DbgRun r = *(DbgRun *)a;
    free(a);
    jmp_buf jb;
    int sync0 = C.sync;
    Node *sn0 = C.syncNode;
    JB_CATCH = &jb;
    if (setjmp(jb)) {
        C.sync = sync0;
        C.syncNode = sn0;
        dbgFail(r.d);
    } else rt_run_body_thread(r.body, r.env);
    JB_CATCH = NULL;
    r.d->running--;
}

typedef struct {
    const char *path;
    Dbg *d;
} DbgArg;

static void debugThread(void *a) { /* 파일 최상위 var 를 만들고 (오류도 잡음) run{ } 마다 debugRun */
    DbgArg x = *(DbgArg *)a;
    free(a);
    Module *m = task_by_path(x.path);
    Env *env = env_new(NULL);
    env->tk = x.d->tk;
    jmp_buf jb;
    JB_CATCH = &jb;
    if (setjmp(jb)) {
        JB_CATCH = NULL;
        dbgFail(x.d);
        x.d->running--;
        return;
    }
    rt_module_vars(m, env);
    JB_CATCH = NULL;
    for (int i = 0; i < m->ast.n; i++) {
        Node *rn = m->ast.v[i];
        if (rn->k != N_RUN || rn->str) continue;
        Env *renv = rt_run_env(env, rn, m);
        env_add_run(env, renv);
        DbgRun *ra = jb_alloc(sizeof *ra);
        ra->body = &rn->body;
        ra->env = renv;
        ra->d = x.d;
        x.d->running++;
        rt_spawn_now(debugRun, ra);
    }
    x.d->running--;
}
#else
void co_catch(void (*fn)(void *), void *ud); /* wasm.c: 이 코루틴에서 난 오류를 잡음 (fn 이 마무리 · 그 뒤 코루틴 끝) */

static void debugRunCatch(void *a) {
    DbgRun *r = a;
    dbgFail(r->d);
    r->d->running--;
    free(r);
}

static void debugRun(void *a) {
    DbgRun *r = a;
    co_catch(debugRunCatch, r);
    rt_run_body_thread(r->body, r->env);
    co_catch(NULL, NULL);
    r->d->running--;
    free(r);
}

typedef struct {
    const char *path;
    Dbg *d;
} DbgArg;

static void debugThreadCatch(void *a) {
    DbgArg *x = a;
    dbgFail(x->d);
    x->d->running--;
    free(x);
}

static void debugThread(void *a) {
    DbgArg *x = a;
    Module *m = task_by_path(x->path);
    Env *env = env_new(NULL);
    env->tk = x->d->tk;
    co_catch(debugThreadCatch, x);
    rt_module_vars(m, env);
    co_catch(NULL, NULL);
    for (int i = 0; i < m->ast.n; i++) {
        Node *rn = m->ast.v[i];
        if (rn->k != N_RUN || rn->str) continue;
        Env *renv = rt_run_env(env, rn, m);
        env_add_run(env, renv);
        DbgRun *ra = jb_alloc(sizeof *ra);
        ra->body = &rn->body;
        ra->env = renv;
        ra->d = x->d;
        x->d->running++;
        rt_spawn_now(debugRun, ra);
    }
    x->d->running--;
    free(x);
}
#endif
void rt_debug_task(const char *path, const char *id, Tk *up) {
    Dbg *d = dbgOf(id);
    if (d) {
        d->tk->dead = 1;
        d->id = NULL;
    } /* 같은 id 로 다시: 앞의 것은 멈추고 새 항목 */
    d = jb_calloc(sizeof *d);
    d->id = id;
    d->tk = jb_calloc(sizeof(Tk));
    d->tk->up = up;
    d->running = 1;
    d->next = DBGS;
    DBGS = d;
    DbgArg *a = jb_alloc(sizeof *a);
    a->path = path;
    a->d = d;
    rt_spawn(debugThread, a);
}

/* 멈추고 항목을 지움 (돌던 스레드는 다음 문장에서 끝남) */
void rt_debug_term(const char *id) {
    Dbg *d = dbgOf(id);
    if (d) {
        d->tk->dead = 1;
        d->id = NULL;
    }
}

/* id.bugOn · bugMsg · bugLine · bugFile · running (지운 항목 · 없는 항목은 기본값) */
Value rt_debug_value(const char *id, int k) {
    Dbg *d = dbgOf(id);
    switch (k) {
        case 0: return v_num(d && d->on);
        case 1: return v_str(d && d->msg ? d->msg : "");
        case 2: return v_num(d ? d->line : 0);
        case 3: return v_str(d && d->file ? d->file : "");
        default: return v_num(d && d->running > 0 && !d->tk->dead);
    }
}

typedef struct {
    const char *path;
    Tk *up;
} SetupArg;

static void setupThread(void *a) {
    SetupArg x = *(SetupArg *)a;
    free(a);
    rt_run_task_up(x.path, x.up);
}

void rt_setup_task(const char *path, Tk *up) {
    SetupArg *a = jb_alloc(sizeof *a);
    a->path = path;
    a->up = up;
    rt_spawn(setupThread, a);
}

/* 조건이 될 때까지 (프레임마다 확인) — S_OK · S_DEAD */
int rt_wait_until(int (*pred)(void *), void *ud, Env *env, int countFrozen) {
    (void)countFrozen;
    while (!pred(ud)) {
        if (env && env->tk && tk_dead(env->tk)) return S_DEAD;
        rt_wait_tick();
    }
    return S_OK;
}
