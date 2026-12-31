/* rt/h1_run.h — 옵션 · 실행 상태 · 서버와 통신
 * rt.h 가 차례대로 포함함 */

/* ---------- 옵션 ---------- */
/* debug = --debug (JawBreaker Dev. 의 디버거 · run.c 의 dbgCheck) */
typedef struct {
    int winW, winH, fullscreen, checkOnly, mute, sysLog;
    const char *shot;
    double shotAt;
    const char *keys;
    int box, debug, hide;
} RtOpt;

extern RtOpt RT_OPT;
void rt_show_error(const char *file, int line, const char *msg);
void rt_sys(const char *fmt, ...); /* 시스템 메시지 (--log 일 때만) */
const char *jb_win_ui_lang(void); /* Windows 표시 언어 코드 (winpick.c) */
int jb_win_pick(int save, const char *defName, char *out, size_t outn); /* Windows 저장 · 열기 창 (winpick.c) */
extern const char *jb_pick_exts; /* 열기 창 종류 ("png|jpg") — jaw.openExFile 이 잠깐 정함 */

/* ---------- 차례 (한 번에 하나의 실행만 · 메인 스레드도 같이 줄 섬) ---------- */
void gil_lock(void);
void gil_unlock(void);
int gil_waiters(void);
void gil_yield(void);
/* 변수 집: JB 칸 → 버퍼 · 버퍼 → JB 칸 (C · 파이썬을 부르기 전 · 뒤 · 차례가 바뀔 때) */
void house_flush(void);
void house_load(void);
int house_find(const char *name, int *ty, int *r, int *c, void **p); /* 집 변수의 자리 (없으면 0) */
void rt_wait_tick(void); /* 다음 내부 틱 (4ms) 까지 쉼 */
void rt_wait_frame(void); /* 다음 화면 프레임까지 쉼 */
void rt_sleep_ms(double ms); /* 최대 ms 쉼 */
void rt_tick_signal(void);
void rt_frame_signal(void);
void rt_frame_settle(double maxMs);
extern volatile long RT_FRAME; /* 화면 프레임 번호 (fN) */

/* ---------- 실행 ---------- */
/* up = 바깥 (파일 · 오브젝트 · deBug) · runId = run{ } 하나의 것 (jaw.breakRun · freezeRun · reviveRun) */
typedef struct Tk {
    volatile int dead, paused, ended;
    struct Tk *up;
    const char *runId;
    struct Node **privDone;
    int nprivDone;
    int scn;
    struct PrivSeed *seed;
    int nseed;
} Tk; /* privDone = 이 run 에서 이미 실행한 var private 선언 */ /* ended = run 몸통이 끝남 (jaw.runState) */

static inline int tk_dead(const Tk *t) {
    for (; t; t = t->up)
        if (t->dead) return 1;
    return 0;
}

static inline int tk_paused(const Tk *t) {
    for (; t; t = t->up)
        if (t->paused) return 1;
    return 0;
}

/* pins = ref 로 이 칸을 붙잡은 클로저 수 · orphan = 환경은 놓였고 클로저만 이 칸을 가짐 */
typedef struct Slot {
    const char *name;
    int ty;
    int dims[2];
    Value v;
    int pins, orphan, priv, house;
} Slot; /* house = var house 칸 번호 + 1 (0 = 아님) */ /* priv = var private (obj.id 로 못 찾음) */

/* 복제본의 var private 처음 값 = 복제한 순간 원본의 값 (Tk.seed · 귀속 파일마다) */
typedef struct PrivSeed {
    struct Node *n;
    const char *name;
    int ty, dims[2];
    Value v;
} PrivSeed;

typedef struct Dc {
    int n;
} Dc;

typedef struct Env {
    struct Env *p;
    Slot **s;
    int n, cap, nalloc; /* nalloc = s[0 .. nalloc) 의 Slot 은 만들어 둔 것 (풀에서 다시 쓸 때 그대로 씀) */
    int hasSelf;
    const char *self; /* 귀속된 오브젝트 id */
    Tk *tk;
    Dc *dc;
    struct Env **runEnvs;
    int nrun, caprun;
    unsigned long id; /* 만들 때마다 새 번호 — 변수 자리 캐시 (Node.cId) 가 같은 환경인지 */
} Env;

Env *env_new(Env *p);
Slot *env_get(Env *e, const char *n);
Slot *env_def(Env *e, const char *n, int ty, const int *dims, Value v);
const char *env_self(Env *e); /* NULL = 귀속 안 됨 */
void env_add_run(Env *e, Env *r);

/* 실행 신호 */
enum { S_OK, S_BREAK, S_CONT, S_RET, S_GOTO, S_SEND, S_DEAD };

typedef struct {
    int sig;
    Node *jump;
    int gotoLine, gotoAt;
    const char *gotoFile;
    Value ret;
    const char *send;
    int sync;
    Node *syncNode;
    double syncStart;
    long ops;
    double sliceT;
    const char *selfNow;
    Node *idOvNode;
    const char *idOv;
    struct Obj *curObj;
} Ctl;

extern __thread Ctl C;

#if defined(__wasm__) || defined(__EMSCRIPTEN__)
#define JB_TLS
#else
#define JB_TLS _Thread_local /* 스레드마다 따로 (그림자 광선 캐시 등) */
#endif
/* gfx.c 일꾼 스레드로 [0, n) 나눠 돌림 · mn 보다 적으면 한 스레드 */
void jb_pfor(int n, void (*fn)(void *, int, int), void *cx, int mn);
int jb_max_core(void); /* 나눠 쓰는 코어 수 (HTML 은 1) */
int cgen_write(const char *path);
void cgen_link(void); /* cgen.c — 컴파일러 1단계 */
#define RT(n, ...) jb_fail((n)->file, (n)->line, __VA_ARGS__)
Value ev(Node *e, Env *env);
Value *ev_refw(Node *e, Env *env); /* 바꾸려고 찾음 — 길의 리스트를 혼자 쓰게 (복사 지연) */
Value *ev_ref(Node *e, Env *env); /* 복사하지 않고 읽음 (없으면 NULL) */
double evn(Node *e, Env *env); /* 숫자 */
char *evs(Node *e, Env *env); /* String(값) — malloc */
int exec(Node *s, Env *env);
int seq(NodeList *l, int i, Env *env);
int block(NodeList *l, Env *env);
Value co(Value v, int ty);
Value co_move(Value v, int ty); /* co 와 같지만 v 를 가져감 (복사 없음) */
Value dflt(int ty, const int *dims);
Slot *slot_of_slow(Info *info, const char *name, Env *env, Node *n);

/* 빠른 길: 노드의 자리 캐시 (공용 · pvar 는 캐시를 채우지 않으므로 cId 가 0 = 맞지 않음 · 환경 id 는 1 부터) */
static inline Slot *slot_of(Info *info, const char *name, Env *env, Node *n) {
    if (n && n->cId == env->id && n->cN == env->n) return (Slot *)n->cSlot;
    /* 순번 캐시 (함수 부르기마다 새 환경) */
    if (n && n->cIdx > 0 && n->cIdx <= env->n && env->s[n->cIdx - 1]->name == name &&
        (!info || (info->kind != VK_PUBLIC && info->kind != VK_PVAR)))
        return env->s[n->cIdx - 1];
    return slot_of_slow(info, name, env, n);
}

/* 밖의 프로그램 (백엔드) — peer.c */
int peer_stmt(Node *c, Env *env, int *st);
Env *rt_run_env(Env *parent, Node *run, Module *m); /* run{ } 하나의 환경 — 제 Tk (바깥에 이어짐) · id 등록 */
int rt_run_ctl(const char *id, int op);
int runDisOk(const char *file);
/* 그 파일이 DisPlayer · obJector 를 씀 ("run.오브젝트" 꼴) */ /* 0 break · 1 freeze · 2 revive · 3 상태 (0 돎 · 1 얼림 · 2 끝남) → 0 ~ 2 이 바꾼 run 수 · (-1 = 그런 run 이 없음) · id = "run" (일반 코드의 run) · "run.오브젝트" (그 오브젝트에 귀속된 run · 첫 점에서 나눔) */
const char *rt_run_self(Env *env); /* 지금 run 의 id ("" = run 밖) */
/* jaw.deBug · termDebug · id.bug… (run.c) */
void rt_debug_task(const char *path, const char *id, Tk *up);
void rt_debug_term(const char *id);
Value rt_debug_value(const char *id, int k);
int store_stmt(Node *c, Env *env, int *st); /* Use Store call db; (store.c) */
Value store_query(Node *e, Env *env);
