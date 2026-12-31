/* wasm 판 (HTML · APK 게임) — 스레드 대신 코루틴
 *   EXE 는 run 마다 스레드 + GIL (run.c) · wasm 에는 스레드가 없어 run 마다 코루틴으로 돌린다.
 *   멈춤 · 이어 감은 Asyncify (빌드 때 wasm-opt --asyncify · 멈추는 곳은 jbw_yield 하나):
 *     코루틴마다 C 스택 (stack) 과 Asyncify 저장 칸 (abuf) 이 따로 있고, JS (runtime/wasm/wasm/jbw/) 가
 *     jbw_next 로 다음 차례를 묻고 → jbw_run 으로 돌리다 → jbw_yield 에서 풀어 (unwind) 돌아오고 → 다음 차례에 되감음
 *       (rewind).
 *   차례는 EXE 의 GIL 과 같은 줄 (FIFO) · spawn_now 는 새 run 이 첫 기다림까지 먼저 · 부른 쪽은 그 다음.
 *   오류 (jb_fail): setjmp 대신 JS 예외 (jbw_throw) — 그 코루틴에 co_catch 가 있으면 그것으로 마무리 (jaw.deBug) ·
 *     없으면 전체 멈춤.
 */
#ifdef JB_WASM
#include "jb.h"
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#define WIMPORT(n) __attribute__((import_module("jbw"), import_name(n)))
#define WEXPORT(n) __attribute__((export_name(n)))
WIMPORT("yield") void jbw_yield(void); /* Asyncify 로 감싼 유일한 가져오기 */
/* 0 = 전체 멈춤 · 1 = 이 코루틴이 잡음 (jaw.deBug) · 2 = jb_try_parse · 3 = run 안의 실행 오류 (그 run 만 끝 · ✖ 줄은
 * 이미 냄) · 4 = 파이썬 jb.call 안 */
WIMPORT("throw") _Noreturn void jbw_throw(int kind);
WIMPORT("try_parse") int jbw_try_parse(const char *path, int isLib, NodeList *out);

/* ---------- 오류 ---------- */
char JB_CATCH_MSG[1024];
const char *JB_CATCH_FILE;
int JB_CATCH_LINE;
static int TRY;
static int TRYB; /* jbw_try_body 안 */
typedef struct Co Co;
static Co *CUR;
static int co_has_catch(void);

void jb_fail(const char *file, int line, const char *fmt, ...) {
    va_list ap;
    if (TRY) jbw_throw(2);
    extern int PY_TRY;
    /* 파이썬 jb.call 안 (run.c · wasm/jbw/ 가 잡음) */
    if (PY_TRY) {
        va_start(ap, fmt);
        vsnprintf(JB_CATCH_MSG, sizeof JB_CATCH_MSG, fmt, ap);
        va_end(ap);
        JB_CATCH_FILE = file;
        JB_CATCH_LINE = line;
        jbw_throw(4);
    }
    if (TRYB || co_has_catch()) {
        va_start(ap, fmt);
        vsnprintf(JB_CATCH_MSG, sizeof JB_CATCH_MSG, fmt, ap);
        va_end(ap);
        JB_CATCH_FILE = file;
        JB_CATCH_LINE = line;
        jbw_throw(TRYB ? 5 : 1);
    }
    fflush(stdout);
    char msg[4096];
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    jb_hide_names(msg, sizeof msg);
    file = jb_efile(file);
    if (file && *file) fprintf(stderr, "✖ %s:%d  %s\n", file, line, msg);
    else fprintf(stderr, "✖ %s\n", msg);
    fflush(stderr);
    jbw_throw(CUR ? 3 : 0); /* run 안 = 실패 신호만 내고 그 run 만 끝 (EXE 의 RUN_CATCH 와 같음) · run 밖 = 전체 멈춤 */
}

int jb_try_parse(const char *path, int isLib, NodeList *out) { return jbw_try_parse(path, isLib, out); }

/* 값을 돌려주는 함수 안의 try { }: JS 의 try 안에서 바로 돌림 (이 안에서는 멈추지 않음) */
WIMPORT("try_body") int jbw_try_body(void *s, void *env, int *r);
int rt_try_body(Node *s, struct Env *env);

WEXPORT("jbw_try_body_impl") int jbw_try_body_impl(void *s, void *env) {
    int n = TRYB++, r = rt_try_body(s, env);
    TRYB = n;
    return r;
}

int jbw_try_sync(Node *s, struct Env *env, int *r) {
    int n = TRYB, ok = jbw_try_body(s, env, r);
    TRYB = n;
    return ok;
}

WEXPORT("jbw_try_parse_impl") void jbw_try_parse_impl(const char *path, int isLib, NodeList *out) {
    TRY++;
    SrcFile *f = proj_file(path);
    int nt;
    Tok *t = jb_lex(f->text, f->path, &nt);
    *out = jb_parse(t, nt, f->path, isLib);
    TRY--;
}

WEXPORT("jbw_try_reset") void jbw_try_reset(void) { TRY = 0; }

/* ---------- 코루틴 ---------- */
#define CO_STACK (1 << 20) /* C 스택 1MB */
#define CO_ABUF (1 << 20) /* Asyncify 저장 칸 1MB (멈춘 동안의 wasm 지역 변수) */

struct Co {
    int id;
    void (*fn)(void *);
    void *ud;
    void (*catchFn)(void *);
    void *catchUd;
    Ctl ctl;
    char *stack;
    char *abuf;
    uint32_t sp;
    int started;
    double wakeAt;
    volatile long *ctr;
    long ctrVal; /* 기다림: 시각 (−1 = 없음) · 셈 (NULL = 없음) */
    Co *next; /* 줄 (ready) 또는 기다림 목록 (wait) */
};

static Co *RQH, *RQT, *WAITQ;
static int NEXTID = 1, ALIVE;
static Co *BYID[8192];
static int NBY;
static double TURN0; /* 이번에 JS 에서 들어온 시각 — 오래 돌면 브라우저에 돌려줌 */
#define TURN_MS 12

static int co_has_catch(void) { return CUR && CUR->catchFn; }

void co_catch(void (*fn)(void *), void *ud) {
    if (CUR) {
        CUR->catchFn = fn;
        CUR->catchUd = ud;
    }
}

static void rq_push_tail(Co *c) {
    c->next = NULL;
    if (RQT) RQT->next = c;
    else RQH = c;
    RQT = c;
}

static void rq_push_head(Co *c) {
    c->next = RQH;
    RQH = c;
    if (!RQT) RQT = c;
}

static Co *rq_pop(void) {
    Co *c = RQH;
    if (c) {
        RQH = c->next;
        if (!RQH) RQT = NULL;
        c->next = NULL;
    }
    return c;
}

static Co *co_new(void (*fn)(void *), void *ud) {
    Co *c = jb_calloc(sizeof *c);
    c->id = NEXTID++;
    c->fn = fn;
    c->ud = ud;
    c->wakeAt = -1;
    c->stack = jb_alloc(CO_STACK);
    c->abuf = jb_alloc(CO_ABUF);
    c->sp = (uint32_t)(uintptr_t)(c->stack + CO_STACK) & ~15u;
    int slot = -1;
    for (int i = 0; i < NBY; i++)
        if (!BYID[i]) {
            slot = i;
            break;
        }
    if (slot < 0) {
        if (NBY >= 8192) jb_fail("", 0, "실행이 너무 많습니다");
        slot = NBY++;
    }
    BYID[slot] = c;
    ALIVE++;
    return c;
}

static Co *co_of(int id) {
    for (int i = 0; i < NBY; i++)
        if (BYID[i] && BYID[i]->id == id) return BYID[i];
    return NULL;
}

/* 차례를 넘김 — 돌아오면 (되감기 뒤) 내 Ctl 을 되살림 */
static void co_switch(void) {
    Co *me = CUR;
    me->ctl = C;
    jbw_yield();
    CUR = me;
    C = me->ctl;
    C.sliceT = rt_mono();
}

int rt_alive(void) { return ALIVE; }

void rt_spawn(void (*fn)(void *), void *ud) { rq_push_tail(co_new(fn, ud)); }

void rt_spawn_now(void (*fn)(void *), void *ud) {
    Co *c = co_new(fn, ud);
    if (!CUR || C.sync > 0) {
        if (CUR) rq_push_tail(c);
        else rq_push_head(c);
        return;
    }
    rq_push_head(CUR);
    rq_push_head(c); /* 새 run 먼저 · 그 다음 나 */
    co_switch();
}

/* GIL 자리 — 코루틴은 한 번에 하나만 돌므로 잠금은 없음 */
void gil_lock(void) {}

void gil_unlock(void) {}

int gil_waiters(void) { return RQH != NULL; }

void gil_yield(void) {
    if (!CUR) return;
    if (!RQH && perf_now() - TURN0 < TURN_MS) {
        C.sliceT = rt_mono();
        return;
    }
    rq_push_tail(CUR);
    co_switch();
}

static volatile long tickNo;
volatile long RT_FRAME;

void rt_tick_signal(void) { tickNo++; }

void rt_frame_signal(void) { RT_FRAME++; }

static void co_wait(double ms, volatile long *ctr) {
    if (!CUR) return;
    Co *me = CUR;
    me->wakeAt = ms >= 0 ? perf_now() + ms : -1;
    me->ctr = ctr;
    me->ctrVal = ctr ? *ctr : 0;
    me->next = WAITQ;
    WAITQ = me;
    co_switch();
}

void co_wait_ctr(volatile long *ctr) { co_wait(-1, ctr); }

void rt_wait_tick(void) { co_wait(20, &tickNo); }

void rt_wait_frame(void) { co_wait(100, &RT_FRAME); }

void rt_sleep_ms(double ms) {
    if (!CUR) return;
    if (ms > 0) co_wait(ms, NULL);
    else {
        rq_push_tail(CUR);
        co_switch();
    }
}

void rt_co_entry(void (*fn)(void *), void *ud); /* run.c */

/* ---------- JS 가 부르는 것 ---------- */
WEXPORT("jbw_alloc") void *jbw_alloc(int n) { return jb_alloc((size_t)n); }

WEXPORT("jbw_free") void jbw_free(void *p) { free(p); }

/* 다음 차례: 기다림이 끝난 것을 줄 끝에 (먼저 들어간 순서) → 줄 앞 · 돌려줌: id · 0 = 지금 돌 것 없음 · −1 = 모두 끝 */
WEXPORT("jbw_next") int jbw_next(void) {
    lm_tick(); /* Locmitt: 방장이 받은 것을 전함 (wasm 은 스레드가 없음) */
    double now = perf_now();
    Co *keep = NULL, *done = NULL;
    for (Co *c = WAITQ, *nx; c; c = nx) { /* WAITQ 는 나중 것이 앞 → 뒤집어 차례대로 */
        nx = c->next;
        int ok = (c->wakeAt >= 0 && now >= c->wakeAt) || (c->ctr && *c->ctr != c->ctrVal);
        if (ok) {
            c->next = done;
            done = c;
        } else {
            c->next = keep;
            keep = c;
        }
    }
    /* 원래 차례 그대로 */
    {
        Co *r = NULL;
        for (Co *c = keep, *nx; c; c = nx) {
            nx = c->next;
            c->next = r;
            r = c;
        }
        WAITQ = r;
    }
    for (Co *c = done, *nx; c; c = nx) {
        nx = c->next;
        c->wakeAt = -1;
        c->ctr = NULL;
        rq_push_tail(c);
    }
    Co *c = rq_pop();
    if (c) return c->id;
    return ALIVE ? 0 : -1;
}

/* 다음에 깨어날 때까지 ms (기다림만 있을 때 JS 가 쉬는 시간) · −1 = 셈을 기다림 (다음 step 뒤에 다시 물음) */
WEXPORT("jbw_idle_ms") double jbw_idle_ms(void) {
    double now = perf_now(), m = 1e9;
    int ctr = 0;
    for (Co *c = WAITQ; c; c = c->next) {
        if (c->ctr) ctr = 1;
        if (c->wakeAt >= 0 && c->wakeAt - now < m) m = c->wakeAt - now;
    }
    if (ctr) return -1;
    return m < 0 ? 0 : m;
}

WEXPORT("jbw_turn") void jbw_turn(void) { TURN0 = perf_now(); } /* JS 가 차례를 돌리기 시작할 때 */

WEXPORT("jbw_co_sp") uint32_t jbw_co_sp(int id) {
    Co *c = co_of(id);
    return c ? c->sp : 0;
}

WEXPORT("jbw_co_abuf") uint32_t jbw_co_abuf(int id) {
    Co *c = co_of(id);
    return c ? (uint32_t)(uintptr_t)c->abuf : 0;
}

WEXPORT("jbw_co_abuf_size") int jbw_co_abuf_size(void) { return CO_ABUF; }

WEXPORT("jbw_co_save_sp") void jbw_co_save_sp(int id, uint32_t sp) {
    Co *c = co_of(id);
    if (c) c->sp = sp;
}

WEXPORT("jbw_co_started") int jbw_co_started(int id) {
    Co *c = co_of(id);
    return c ? c->started : 0;
}

/* 돌림 (처음 · 되감기 모두 같은 길) — 돌아오면: 끝났거나 (jbw_co_done) 풀렸거나 (JS 가 압) */
WEXPORT("jbw_run") void jbw_run(int id) {
    Co *c = co_of(id);
    if (!c->started) {
        c->started = 1;
        memset(&C, 0, sizeof C);
        C.sliceT = rt_mono();
    }
    CUR = c;
    rt_co_entry(c->fn, c->ud);
    CUR = NULL;
}

/* 이 코루틴에서 잡을 수 있는 오류가 났음 → 마무리 (그 코루틴은 끝) */
WEXPORT("jbw_caught") void jbw_caught(int id) {
    Co *c = co_of(id);
    if (!c || !c->catchFn) return;
    CUR = c;
    void (*f)(void *) = c->catchFn;
    void *u = c->catchUd;
    c->catchFn = NULL;
    f(u);
    CUR = NULL;
}

WEXPORT("jbw_co_done") void jbw_co_done(int id) {
    for (int i = 0; i < NBY; i++)
        if (BYID[i] && BYID[i]->id == id) {
            Co *c = BYID[i];
            BYID[i] = NULL;
            ALIVE--;
            free(c->stack);
            free(c->abuf);
            free(c);
            while (NBY && !BYID[NBY - 1]) NBY--;
            return;
        }
}

WEXPORT("jbw_cur_ctl_sync") int jbw_cur_ctl_sync(void) { return C.sync; }
#endif
