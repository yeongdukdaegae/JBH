/* 실행기 — 편집기의 execProgram (ev · exec · seq · runIf · runLoop · callFn · callValue · runTask) 를 옮김
 *   run{ } 하나 = 스레드 하나. 한 번에 하나만 실행 (차례표) · 기다리는 동안 · 오래 돌면 차례를 넘김
 */
#define _GNU_SOURCE
#include "../rt.h"
#ifndef JB_WASM
#include <setjmp.h>
#endif
#ifdef JB_WASM
#include <malloc.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <errno.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#define mkdir(p, m) _mkdir(p)
#endif

RtOpt RT_OPT = {1280, 720, 0, 0, 0, 0, NULL, 0, NULL, 0};
__thread Ctl C;
double RT_T0;

static double monoMs(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6 - RT_T0;
}

/* 게임 시계 (Emulator · 0.9.3): 일시 정지 · 재생 배속 — 게임 시각 = 기준 게임 시각 + (지금 실제 − 기준 실제) × 배속 ·
 *   멈춘 동안은 멈춘 순간의 값
 *   배속 · 멈춤을 바꿀 때마다 기준을 지금으로 옮김 (끊김 없이) · 읽기는 순번 잠금 (seqlock — 쓰는 쪽은 Emulator 제어
 *     · Alt+Space 뿐이라 드묾) */
volatile int RT_PAUSE;
static volatile double gBase, mBase, gSpeed = 1, gFrozen;
static volatile unsigned gSeq;
#ifndef JB_WASM
static pthread_mutex_t gClkMu = PTHREAD_MUTEX_INITIALIZER;
#define CLK_LOCK() pthread_mutex_lock(&gClkMu)
#define CLK_UNLOCK() pthread_mutex_unlock(&gClkMu)
#else
#define CLK_LOCK() ((void)0)
#define CLK_UNLOCK() ((void)0)
#endif
/* 빨리 감기 (Emulator 지점 불러오기 · 시점 슬라이더): 게임 시계를 실제 시간과 떼어 놓음 — 주 반복 한 바퀴마다 4 ms 씩
 *   (rt_fast_step)
 *   기다리는 run 은 실제로 자지 않고 다음 바퀴를 기다림 (rt_sleep_ms) · 그리지 않음 → 컴퓨터가 낼 수 있는 가장 빠른
 *     속도로 지점까지 (물리 한 걸음도 4 ms 그대로) */
volatile int RT_FAST;
static volatile double gFastT;

static double clkRaw(double m) { return RT_PAUSE ? gFrozen : RT_FAST ? gFastT : gBase + (m - mBase) * gSpeed; }

double rt_mono(void) { return monoMs(); } /* 실제 시각 (실행 조각 나누기용 — 게임 시계가 멈추거나 빨리 가도 그대로) */

double perf_now(void) {
    for (;;) {
        unsigned s0 = __atomic_load_n(&gSeq, __ATOMIC_ACQUIRE);
        if (s0 & 1) continue;
        double v = clkRaw(monoMs());
        if (__atomic_load_n(&gSeq, __ATOMIC_ACQUIRE) == s0) return v;
    }
}

static void clkSet3(int pause, double speed, int fast) { /* 기준을 지금으로 옮기고 바꿈 */
    CLK_LOCK();
    __atomic_add_fetch(&gSeq, 1, __ATOMIC_ACQ_REL);
    double m = monoMs(), g = clkRaw(m);
    gBase = g;
    mBase = m;
    gFrozen = g;
    gFastT = g;
    gSpeed = speed;
    RT_PAUSE = pause;
    RT_FAST = fast;
    __atomic_add_fetch(&gSeq, 1, __ATOMIC_ACQ_REL);
    CLK_UNLOCK();
}

static void clkSet(int pause, double speed) { clkSet3(pause, speed, RT_FAST); }

static void rt_fast_step(double ms) { /* 빨리 감는 중: 게임 시계를 한 걸음 */
    if (!RT_FAST || RT_PAUSE) return;
    CLK_LOCK();
    __atomic_add_fetch(&gSeq, 1, __ATOMIC_ACQ_REL);
    gFastT += ms;
    __atomic_add_fetch(&gSeq, 1, __ATOMIC_ACQ_REL);
    CLK_UNLOCK();
}

void rt_fast(int on) { /* 켜면 걸음 시계 · 끄면 실제 시간 (배속 그대로) · 그 시각부터 이어짐 */
    on = on ? 1 : 0;
    if (on == RT_FAST) return;
    clkSet3(RT_PAUSE, gSpeed, on);
    au_pause(on || RT_PAUSE); /* 빨리 감는 동안 소리는 멈춤 */
}

void rt_pause(int on) {
    on = on ? 1 : 0;
    if (on == RT_PAUSE) return;
    clkSet(on, gSpeed);
    au_pause(on || RT_FAST);
}

/* 재생 배속 (1 = 그대로 · 빨리 감는 동안은 쓰지 않고 기억만) */
void rt_speed(double k) {
    if (k < 0.05) k = 0.05;
    if (k > 16) k = 16;
    if (k == gSpeed) return;
    clkSet(RT_PAUSE, k);
}

double rt_speed_now(void) { return gSpeed; }

static const char *const JAW_NOW_N[] = {"nowYear",   "nowMonth",  "nowDate",  "nowDay",  "nowHour",
                                        "nowMinute", "nowSecond", "nowMilli", "nowTime", "nowUtc"};

int jaw_now_key(const char *name) {
    for (int i = 0; i < 10; i++)
        if (!strcmp(name, JAW_NOW_N[i])) return i;
    return -1;
}

/* jaw.setFps(n): 초당 프레임 (그리기 · 프레임 기다리기 · 누름 판정이 모두 이 빠르기) · 기본 60 · 화면 주사율 (vsync)
 * 이 위 한도 */
double RT_FPS = 60;
/* 시간대: jaw.timeSetUtc(시간) 를 하면 nowYear ~ nowSecond · nowDay 가 UTC+시간 · 안 하면 이 컴퓨터의 시간대
 * (jaw.nowUtc = 지금 쓰는 시차) */
static volatile int UTC_SET;
static volatile double UTC_OFF;
#ifdef JB_WASM
/* 브라우저의 시간대 (분 · 동쪽 +) — wasi 의 localtime 은 늘 UTC */
__attribute__((import_module("jbw"), import_name("tzoff"))) double jbw_tzoff(void);
#endif
static double localOff(time_t t) { /* 이 컴퓨터의 시차 (시간 · 그때의 서머타임 포함) */
#ifdef JB_WASM
    (void)t;
    return jbw_tzoff() / 60.0;
#else
    struct tm lt, gt;
#ifdef _WIN32
    {
        struct tm *q = localtime(&t);
        if (!q) return 0;
        lt = *q;
        q = gmtime(&t);
        if (!q) return 0;
        gt = *q;
    }
#else
    if (!localtime_r(&t, &lt) || !gmtime_r(&t, &gt)) return 0;
#endif
    gt.tm_isdst = lt.tm_isdst;
    return difftime(mktime(&lt), mktime(&gt)) / 3600.0;
#endif
}

void jaw_time_set_utc(double h) {
    UTC_OFF = h;
    UTC_SET = 1;
}

double jaw_now(int k) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    long ms = ts.tv_nsec / 1000000;
#ifndef JB_WASM
    /* 녹화 중 = 게임 시계 (걸음 시계로 빨리 그려도 영상 속 시간이 맞게) */
    if (k == 8 && RT_REC) {
        static double rb = -1;
        if (rb < 0) rb = ts.tv_sec + ts.tv_nsec / 1e9 - perf_now() / 1000;
        return rb + perf_now() / 1000;
    }
#endif
    /* 처음 한 번 잰 실제 시각 + 단조 시계 (마이크로초 아래까지) — 밀리초로 자르면 165 Hz 에서 프레임 간격이 6 · 7 ms
     * 로 번갈아 움직임이 떨리고, Windows 의 실제 시각은 더 거칠 수 있음 */
    if (k == 8) {
        static double base = -1, m0;
        struct timespec mt;
        clock_gettime(CLOCK_MONOTONIC, &mt);
        double m = mt.tv_sec + mt.tv_nsec / 1e9;
        /* 시계를 고친 경우 (1 초 넘게 어긋남) 다시 맞춤 */
        if (base < 0 || fabs(base + (m - m0) - (ts.tv_sec + ts.tv_nsec / 1e9)) > 1.0) {
            base = ts.tv_sec + ts.tv_nsec / 1e9;
            m0 = m;
        }
        return base + (m - m0);
    }
    if (k == 7) return (double)ms;
    time_t t = ts.tv_sec;
    struct tm m;
    if (k == 9) return UTC_SET ? UTC_OFF : localOff(t);
    double off = UTC_SET ? UTC_OFF : localOff(t);
    time_t t2 = t + (time_t)llround(off * 3600); /* UTC + 시차 → gmtime 으로 나눔 */
#ifdef _WIN32
    {
        struct tm *q = gmtime(&t2);
        if (!q) return 0;
        m = *q;
    } /* Windows CRT 는 스레드마다 따로 */
#else
    if (!gmtime_r(&t2, &m)) return 0;
#endif
    switch (k) {
        case 0: return m.tm_year + 1900;
        case 1: return m.tm_mon + 1;
        case 2: return m.tm_mday;
        case 3: return m.tm_wday;
        case 4: return m.tm_hour;
        case 5: return m.tm_min;
        default: return m.tm_sec;
    }
}

double jb_now(void) { return perf_now(); }

void rt_sys(const char *fmt, ...) {
    if (!RT_OPT.sysLog) return;
    va_list ap;
    va_start(ap, fmt);
    fputs("· ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

static Value chkd(Value v, Node *n);

typedef struct {
    char *path;
    char *text;
    size_t len;
} Out; /* text 는 끝에 0 이 붙은 바이트 (len = 길이) */

static const Out *outOf(const char *path);

/* getPart · setPart 의 구간: 0 부터 · 끝은 빠짐 · 범위 밖은 잘라 냄 (끝 < 시작 이면 빈 구간) */
static double dIdx(Node *a, Env *env) {
    Value v = chkd(ev(a, env), a);
    double x = v.k == V_NUM ? trunc(v.u.n) : 0;
    v_free(&v);
    return isfinite(x) ? x : 0;
}

static void dRange(Node *c, Env *env, size_t n, size_t *s, size_t *e) {
    double a = dIdx(c->args.v[0], env), b = dIdx(c->args.v[1], env);
    if (a < 0) a = 0;
    if (a > (double)n) a = (double)n;
    if (b > (double)n) b = (double)n;
    if (b < a) b = a;
    *s = (size_t)a;
    *e = (size_t)b;
}

static Data *HOUSE; /* 변수 집 (아래 house_*) */
#ifndef JB_WASM /* wasm 판은 wasm.c (코루틴) */
/* ---------- 차례 (FIFO) ---------- */
static pthread_mutex_t Gm = PTHREAD_MUTEX_INITIALIZER;

typedef struct GW {
    pthread_cond_t c;
    struct GW *next;
    int go;
    int init;
    int g;
} GW;

static GW *qh, *qt;
static int gOwned;
static int gWaiting;
static __thread GW myW;
/* 코어 몫 (jaw.setCoreShare · run setVirtualCore): 몫이 정해지면 차례를 FIFO 대신 "몫 대비 덜 쓴 무리" 에게 줌
 *   (stride scheduling)
 *   무리 g = run setVirtualCore(k) 의 k (0 …) · -1 = 등록 안 한 run · -2 = 엔진 (그리기 · 본 루프 — 늘 먼저)
 *   g 의 가상 시간 VT[g] += 쓴 ms / 몫 → 기다리는 무리 중 VT 가 가장 작은 쪽 · 오래 쉰 무리는 지금 기준으로 당겨 와
 *     한꺼번에 몰아 받지 않음
 *   몫이 없으면 (자동) 예전처럼 FIFO */
#define VC_MAX 64
/* [0] = 등록 안 한 run · [k + 1] = 가상 코어 k */
static double VC_SH[VC_MAX + 1], VC_VT[VC_MAX + 1], VC_NOW;
static int VC_N;
static __thread int myG = -1;
static __thread double myT0;

static double vcW(int g) { return g < 0 ? VC_SH[0] : VC_SH[g + 1]; }

static void vcCharge(void) { /* Gm 잡은 채 · 지금 주인이 쓴 시간 */
    if (!VC_N || myG < -1) return;
    double dt = rt_mono() - myT0;
    if (dt < 0) dt = 0;
    int i = myG < 0 ? 0 : myG + 1;
    VC_VT[i] += dt / vcW(myG);
}

static GW *vcPick(void) { /* Gm 잡은 채 · 기다리는 것 중 하나를 빼서 돌려줌 */
    GW *best = NULL, *bp = NULL, *p = NULL;
    double bv = 0;
    for (GW *w = qh; w; p = w, w = w->next) {
        if (w->g < -1) {
            best = w;
            bp = p;
            break;
        } /* 엔진 먼저 */
        int i = w->g < 0 ? 0 : w->g + 1;
        double v = VC_VT[i];
        if (!best || v < bv) {
            best = w;
            bp = p;
            bv = v;
        }
    }
    if (!best) return NULL;
    if (bp) bp->next = best->next;
    else qh = best->next;
    if (qt == best) qt = bp;
    /* 기준 = 지금 차례를 받은 (가장 덜 쓴) 무리 */
    if (best->g >= -1) {
        int i = best->g < 0 ? 0 : best->g + 1;
        VC_NOW = VC_VT[i];
    }
    return best;
}

void rt_vcore_set(int k) { myG = k; } /* run setVirtualCore(k) · -2 = 엔진 스레드 */

double RT_FLR[8]; /* JDH_FRAMELOG: 0 입력 · 1 물리 틱 · 2 run 기다림 (settle) · 3 GIL 기다림 · 4 잠 · 5 잠 넘침 최대 */
static void gil_lock_(void);

/* 차례를 받으면 집 변수를 버퍼에서 다시 읽음 (다른 흐름 · C · 파이썬이 고쳤을 수 있음) */
void gil_lock(void) {
    gil_lock_();
    if (HOUSE) house_load();
    gfx_pip_lock();
}

static void gil_lock_(void) {
    pthread_mutex_lock(&Gm);
    if (!gOwned && !qh) {
        gOwned = 1;
        pthread_mutex_unlock(&Gm);
        C.sliceT = myT0 = rt_mono();
        return;
    }
    if (!myW.init) {
        pthread_cond_init(&myW.c, NULL);
        myW.init = 1;
    }
    myW.go = 0;
    myW.next = NULL;
    myW.g = myG;
    /* 쉬다 온 무리: 8 ms 몫 이상 몰아 받지 않게 */
    if (VC_N && myG >= -1) {
        int i = myG < 0 ? 0 : myG + 1;
        if (VC_VT[i] < VC_NOW - 8 / vcW(myG)) VC_VT[i] = VC_NOW - 8 / vcW(myG);
    }
    if (qt) qt->next = &myW;
    else qh = &myW;
    qt = &myW;
    gWaiting++;
    while (!myW.go) pthread_cond_wait(&myW.c, &Gm);
    pthread_mutex_unlock(&Gm);
    C.sliceT = myT0 = rt_mono();
}

void gil_unlock(void) {
    gfx_pip_unlock(); /* 장면 칸 run: 끼워 둔 장면을 풀어 두고 차례를 놓음 (다시 받으면 gil_lock 이 다시 끼움) */
    if (HOUSE) house_flush(); /* 차례를 놓기 전에 고친 집 변수를 버퍼에 씀 */
    pthread_mutex_lock(&Gm);
    vcCharge();
    if (qh) {
        GW *w;
        if (VC_N) w = vcPick();
        else {
            w = qh;
            qh = w->next;
            if (!qh) qt = NULL;
        }
        gWaiting--;
        w->go = 1;
        pthread_cond_signal(&w->c);
    } else gOwned = 0;
    pthread_mutex_unlock(&Gm);
}

void rt_core_share(const double *sh,
                   int n) { /* jaw.setCoreShare — sh[k] = 가상 코어 k 의 몫 · n = 0 이면 자동 (FIFO) */
    pthread_mutex_lock(&Gm);
    double sum = 0;
    for (int k = 0; k < n && k < VC_MAX; k++) sum += sh[k];
    VC_N = n > VC_MAX ? VC_MAX : n;
    for (int k = 0; k < VC_N; k++) VC_SH[k + 1] = sh[k] > 0.5 ? sh[k] : 0.5; /* 0 = 아주 작은 몫 (굶지는 않음) */
    VC_SH[0] = 100 - sum >= 5 ? 100 - sum : 5; /* 등록 안 한 run = 남는 몫 (없으면 5) */
    for (int k = 0; k <= VC_MAX; k++) VC_VT[k] = 0;
    VC_NOW = 0;
    pthread_mutex_unlock(&Gm);
}

int rt_core_share_n(void) { return VC_N; }

int gil_waiters(void) { return gWaiting; }

void gil_yield(void) {
    if (!gWaiting) {
        C.sliceT = rt_mono();
        return;
    }
    gil_unlock();
    gil_lock();
}

/* 틱 · 프레임 신호 */
static pthread_mutex_t Tm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t Tc = PTHREAD_COND_INITIALIZER, Fc = PTHREAD_COND_INITIALIZER;
static volatile long tickNo;
volatile long RT_FRAME;
/* 빨리 감기의 잠: 자는 run 은 깰 시각 (FNEXT) 을 알리고 다음 걸음을 기다림 · 주 반복은 그 시각까지만 시계를 옮기고
 *   (실제 시간처럼 정확히)
 *   깨운 run 이 모두 GIL 을 한 번씩 잡을 때까지 (FPEND) 기다린 뒤 다음 걸음 — 실행 차례가 실제 시간과 같아 지점 ·
 *     시점 슬라이더가 원래 실행과 같은 상태 */
/* tAwake = 이 run 이 깨어나 아직 다시 자지 않음 */
static int FSLEEP;
static volatile int FPEND, FAWAKE;
static double FNEXT = 1e300;
static __thread int tAwake;
volatile int RT_RUNACT; /* 자지 않고 도는 run 수 — 미리보기 (--shot) 는 0 이 된 뒤 찍음 (시작 코드가 다 그린 첫 화면) */

static void actAdd(int d) { __atomic_add_fetch(&RT_RUNACT, d, __ATOMIC_ACQ_REL); }

static int FRW_N;
static volatile int FRW_PEND;
static __thread int tFrAwake;
/* 프레임 차례가 끝남 (rt_frame_settle 이 잠들어 기다림 — 전에는 sched_yield 로 헛돌아 스크립트가 도는 동안 한 코어를
 * 씀) */
static pthread_cond_t FRW_C = PTHREAD_COND_INITIALIZER;

static void frAsleep(void) {
    if (tFrAwake) {
        tFrAwake = 0;
        if (__atomic_load_n(&FRW_PEND, __ATOMIC_ACQUIRE) > 0 &&
            __atomic_sub_fetch(&FRW_PEND, 1, __ATOMIC_ACQ_REL) == 0) {
            pthread_mutex_lock(&Tm);
            pthread_cond_broadcast(&FRW_C);
            pthread_mutex_unlock(&Tm);
        }
    }
}

static void fastAsleep(void) {
    frAsleep();
    if (tAwake) {
        tAwake = 0;
        __atomic_sub_fetch(&FAWAKE, 1, __ATOMIC_ACQ_REL);
    }
}

void rt_tick_signal(void) {
    pthread_mutex_lock(&Tm);
    tickNo++;
    if (RT_FAST) {
        FPEND = FSLEEP;
        FNEXT = 1e300;
    }
    pthread_cond_broadcast(&Tc);
    pthread_mutex_unlock(&Tm);
}

static void fastWait(double ms) {
    fastAsleep();
    actAdd(-1);
    double end = perf_now() + ms;
    pthread_mutex_lock(&Tm);
    long t0 = tickNo;
    FSLEEP++;
    if (end < FNEXT) FNEXT = end;
    pthread_mutex_unlock(&Tm);
    gil_unlock();
    pthread_mutex_lock(&Tm);
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    long ns = ts.tv_nsec + 50000000L;
    ts.tv_sec += ns / 1000000000L;
    ts.tv_nsec = ns % 1000000000L;
    while (tickNo == t0) {
        if (pthread_cond_timedwait(&Tc, &Tm, &ts) == ETIMEDOUT) break;
    }
    FSLEEP--;
    int woke = tickNo != t0;
    pthread_mutex_unlock(&Tm);
    actAdd(1);
    gil_lock();
    if (woke) {
        tAwake = 1;
        __atomic_add_fetch(&FAWAKE, 1, __ATOMIC_ACQ_REL);
        if (__atomic_load_n(&FPEND, __ATOMIC_ACQUIRE) > 0) __atomic_sub_fetch(&FPEND, 1, __ATOMIC_ACQ_REL);
    }
}

double rt_fast_next(double now) { /* 다음 걸음 (ms) — 가장 먼저 깰 run 의 시각까지 · 최대 4 */
    pthread_mutex_lock(&Tm);
    double t = FNEXT;
    pthread_mutex_unlock(&Tm);
    double d = t - now;
    return d > 4 || d <= 0 ? 4 : d < 0.05 ? 0.05 : d;
}

/* 깨운 run 이 모두 돌고 다시 잘 때까지 (print 처럼 GIL 을 잠깐 놓아도 기다림 · 실제 1.5 ms 까지 — 기다리지 않고 계속
 * 도는 run 이 있어도 멈추지 않게) */
void rt_fast_settle(void) {
    double t0 = rt_mono();
    /* 녹화: 코드가 한 바퀴를 마치기 전에 게임 시계가 가면 시계를 읽는 줄 사이의 시간이 사라져 영상이 느려짐 → 더 오래
     * 기다림 */
    while ((__atomic_load_n(&FPEND, __ATOMIC_ACQUIRE) > 0 || __atomic_load_n(&FAWAKE, __ATOMIC_ACQUIRE) > 0 ||
            (RT_REC && __atomic_load_n(&RT_RUNACT, __ATOMIC_ACQUIRE) > 0)) &&
           rt_mono() - t0 < (RT_REC ? 40 : 1.5))
        sched_yield();
}

/* 프레임 차례: 프레임을 기다리던 run (waitF 등) 을 깨운 뒤, 그 run 들이 한 바퀴 돌고 다시 기다릴 때까지 주 반복이 GIL
 *   을 먼저 잡지 않음
 *   (전에는 vsync 로 내보내기가 길면 주 반복이 바로 다음 그리기를 하느라 run 이 프레임을 건너뜀 → 화면은 165 인데
 *     반복은 105) */
void rt_frame_signal(void) {
    pthread_mutex_lock(&Tm);
    RT_FRAME++;
    __atomic_store_n(&FRW_PEND, FRW_N, __ATOMIC_RELEASE);
    pthread_cond_broadcast(&Fc);
    pthread_mutex_unlock(&Tm);
}

void rt_frame_settle(double maxMs) {
    if (__atomic_load_n(&FRW_PEND, __ATOMIC_ACQUIRE) <= 0) return;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    long ns = ts.tv_nsec + (long)(maxMs * 1e6);
    ts.tv_sec += ns / 1000000000L;
    ts.tv_nsec = ns % 1000000000L;
    pthread_mutex_lock(&Tm);
    while (__atomic_load_n(&FRW_PEND, __ATOMIC_ACQUIRE) > 0)
        if (pthread_cond_timedwait(&FRW_C, &Tm, &ts) == ETIMEDOUT) break;
    pthread_mutex_unlock(&Tm);
}

static void fastAsleep(void);

static void tswait(pthread_cond_t *cv, volatile long *ctr, double maxMs) {
    fastAsleep();
    actAdd(-1);
    gil_unlock();
    pthread_mutex_lock(&Tm);
    long t0 = *ctr;
    int fr = cv == &Fc;
    if (fr) FRW_N++;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    long ns = ts.tv_nsec + (long)(maxMs * 1e6);
    ts.tv_sec += ns / 1000000000L;
    ts.tv_nsec = ns % 1000000000L;
    while (*ctr == t0) {
        if (pthread_cond_timedwait(cv, &Tm, &ts) == ETIMEDOUT) break;
    }
    if (fr) {
        FRW_N--;
        if (*ctr != t0) tFrAwake = 1;
    }
    pthread_mutex_unlock(&Tm);
    actAdd(1);
    gil_lock();
}

void rt_wait_tick(void) { tswait(&Tc, &tickNo, 20); }

void rt_wait_frame(void) { tswait(&Fc, &RT_FRAME, 100); }

/* 정밀하게 쉼 — Windows 는 nanosleep 이 짧은 쉼도 타이머 한 칸 (최대 약 15 ms) 까지 늘려
   그릴 것이 적은 장면이 64 fps 에 묶였음 (기록: 잠 13.7 · 넘침 최대 11.8 ms). 고해상도 대기 타이머로 목표 1 ms 앞까지
     자고 나머지는 양보하며 기다림 · JDH_NOPSLEEP=1 = 예전 */
static void psleep(double ms) {
    if (ms <= 0) return;
#ifdef _WIN32
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOPSLEEP") != NULL;
    /* Emulator 탭에 끼운 창은 예전처럼 (Windows 는 다른 프로세스의 부모 창과 입력 대기열을 함께 써서 · 바쁜 기다림이
     * Dev. 쪽 메시지를 붙잡아 CI 의 Emulator 시험이 멈췄음) */
    if (!off && !emu_embedded()) {
        static __thread HANDLE tm;
        static __thread int tried;
        if (!tm && !tried) {
            tried = 1;
            tm = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */,
                                        0x1F0003 /* TIMER_ALL_ACCESS */);
            if (!tm) tm = CreateWaitableTimerW(NULL, TRUE, NULL);
        }
        double end = perf_now() + ms, lead = ms - 1.0;
        if (tm && lead > 0) {
            LARGE_INTEGER due;
            due.QuadPart = -(LONGLONG)(lead * 10000.0);
            if (SetWaitableTimer(tm, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(tm, (DWORD)(lead + 20));
        }
        /* 남은 1 ms 이하만 (Sleep(0) = 같은 우선순위의 다른 스레드에 양보) */
        while (perf_now() < end) {
            if (end - perf_now() > 0.3) Sleep(0);
            else YieldProcessor();
        }
        return;
    }
#endif
    struct timespec t = {(time_t)(ms / 1000), (long)(fmod(ms, 1000) * 1e6)};
    nanosleep(&t, NULL);
}

void rt_sleep_ms(double ms) {
    if (RT_FAST && ms > 0 && !RT_PAUSE) {
        fastWait(ms);
        return;
    } /* 빨리 감는 중: 깰 시각을 알리고 다음 걸음까지 */
    fastAsleep();
    if (ms > 0) actAdd(-1);
    gil_unlock();
    if (ms > 0) {
        struct timespec t;
        t.tv_sec = (time_t)(ms / 1000);
        t.tv_nsec = (long)(fmod(ms, 1000) * 1e6);
        while (nanosleep(&t, &t) && errno == EINTR);
    } else sched_yield();
    if (ms > 0) actAdd(1);
    gil_lock();
}

#endif
/* ---------- 변수 집 — jaw.setVarHouse 의 공유 버퍼 안에 사는 변수 (var house)
 *   JB 쪽은 보통 칸 (Slot.v) 을 그대로 쓰고, C · 파이썬을 부르기 전 · 뒤와 차례 (GIL) 가 바뀔 때 버퍼와 맞춤
 *     (house_flush · house_load)
 *   버퍼 자리: int = 4바이트 정수 · float = 8바이트 실수 · bit = 1바이트 · matrix[r, c] = 실수 r×c 개 (행 순서) —
 *     8바이트 맞춤 */
typedef struct {
    const char *name;
    int ty, r, c, off;
} HVar;

typedef struct {
    Slot *s;
    int v;
    double *sh;
} HReg; /* sh = 마지막으로 맞춘 값 (바뀐 칸만 버퍼에 씀) */

static HVar *HV;
static int NHV, HTOP;
static HReg *HR;
static int NHR, HRCAP;

static int hvN(const HVar *h) { return h->ty == TY_MATRIX ? h->r * h->c : 1; }

static double hvGet(const HVar *h, int i) {
    unsigned char *p = HOUSE->b + h->off;
    if (h->ty == TY_INT) {
        int32_t x;
        memcpy(&x, p, 4);
        return x;
    }
    if (h->ty == TY_BIT) return p[0] != 0;
    double x;
    memcpy(&x, p + 8 * i, 8);
    return x;
}

static void hvPut(const HVar *h, int i, double x) {
    unsigned char *p = HOUSE->b + h->off;
    if (h->ty == TY_INT) {
        int32_t y = (int32_t)(x != x              ? 0
                              : x > 2147483647.0  ? 2147483647
                              : x < -2147483648.0 ? (-2147483647 - 1)
                                                  : (int64_t)x);
        memcpy(p, &y, 4);
    } else if (h->ty == TY_BIT) p[0] = x != 0 && x == x;
    else memcpy(p + 8 * i, &x, 8);
}

static double slotNum(Slot *s, int i) { return s->v.k == V_MAT ? s->v.u.m->d[i] : s->v.k == V_NUM ? s->v.u.n : 0; }

static void slotSetNum(Slot *s, int i, double x) {
    if (s->v.k == V_MAT) s->v.u.m->d[i] = x;
    else s->v.u.n = x;
}

void house_flush(void) {
    for (int k = 0; k < NHR; k++) {
        HReg *r = &HR[k];
        if (!r->s) continue;
        HVar *h = &HV[r->v];
        int n = hvN(h);
        if (r->s->v.k == V_MAT && r->s->v.u.m->r * r->s->v.u.m->c != n) continue;
        for (int i = 0; i < n; i++) {
            double x = slotNum(r->s, i);
            if (memcmp(&x, &r->sh[i], 8)) {
                hvPut(h, i, x);
                r->sh[i] = hvGet(h, i);
            }
        }
    }
}

void house_load(void) {
    for (int k = 0; k < NHR; k++) {
        HReg *r = &HR[k];
        if (!r->s) continue;
        HVar *h = &HV[r->v];
        int n = hvN(h);
        if (r->s->v.k == V_MAT && r->s->v.u.m->r * r->s->v.u.m->c != n) continue;
        for (int i = 0; i < n; i++) {
            double x = hvGet(h, i);
            r->sh[i] = x;
            slotSetNum(r->s, i, x);
        }
    }
}

int house_find(const char *name, int *ty, int *r, int *c, void **p) {
    for (int i = 0; i < NHV; i++)
        if (!strcmp(HV[i].name, name)) {
            if (ty) *ty = HV[i].ty;
            if (r) *r = HV[i].r;
            if (c) *c = HV[i].c;
            if (p) *p = HOUSE->b + HV[i].off;
            return 1;
        }
    return 0;
}

/* 놓기 전에 고친 값을 쓰고, 같은 이름의 다른 칸을 새 값으로 */
static void houseUnreg(Slot *s) {
    int k = s->house - 1;
    if (k >= 0 && k < NHR && HR[k].s == s) {
        house_flush();
        HR[k].s = NULL;
        free(HR[k].sh);
        HR[k].sh = NULL;
        house_load();
    }
    s->house = 0;
}

/* ---------- 환경 ---------- */
static unsigned long ENV_ID;

Env *env_new(Env *p) {
    Env *e = jb_calloc(sizeof(Env));
    e->p = p;
    e->tk = p ? p->tk : NULL;
    e->id = ++ENV_ID;
    return e;
}

static void env_free(Env *e) {
    for (int i = 0; i < e->n; i++) {
        if (e->s[i]->house) houseUnreg(e->s[i]);
        if (e->s[i]->pins > 0) {
            e->s[i]->orphan = 1;
            if (i < e->nalloc) e->s[i] = NULL;
            continue;
        }
        v_free(&e->s[i]->v);
    } /* ref 로 붙잡힌 칸은 클로저에 넘김 (환경만 놓음) */
    for (int i = 0; i < e->nalloc; i++) free(e->s[i]);
    free(e->s);
    free(e->runEnvs);
    free(e);
}

/* 환경 풀 (함수 부르기 · var 가 있는 블록) — 부를 때마다 calloc · free 하던 Env · Slot 을 스레드 (run) 마다 모아 두고 다시 씀
 *   다시 쓸 때 새 id 를 받으므로 변수 자리 캐시 (cId) 는 예전 환경과 섞이지 않음 · 값은 돌려줄 때 모두 놓음 */
static __thread Env *EPOOL;
static __thread int EPOOL_N;

static Env *env_take(Env *p) {
    Env *e = EPOOL;
    if (!e) return env_new(p);
    EPOOL = e->p;
    EPOOL_N--;
    e->p = p;
    e->tk = p ? p->tk : NULL;
    e->id = ++ENV_ID;
    e->n = 0;
    e->hasSelf = 0;
    e->self = NULL;
    e->dc = NULL;
    e->nrun = 0;
    return e;
}

static void env_give(Env *e) {
    if (EPOOL_N >= 256 || e->cap > 64) {
        env_free(e);
        return;
    }
    /* ref 로 붙잡힌 칸은 클로저에 넘기고 새 칸으로 (다시 쓸 때 클로저의 값을 덮지 않게) */
    for (int i = 0; i < e->n; i++) {
        if (e->s[i]->house) houseUnreg(e->s[i]);
        if (e->s[i]->pins > 0) {
            e->s[i]->orphan = 1;
            e->s[i] = jb_calloc(sizeof(Slot));
            continue;
        }
        v_free(&e->s[i]->v);
    }
    e->n = 0;
    e->p = EPOOL;
    EPOOL = e;
    EPOOL_N++;
}

Slot *env_get(Env *e, const char *n) {
    for (; e; e = e->p)
        for (int i = e->n - 1; i >= 0; i--)
            if (e->s[i]->name == n) return e->s[i];
    return NULL;
}

static Slot *env_own(Env *e, const char *n) {
    for (int i = 0; i < e->n; i++)
        if (e->s[i]->name == n) return e->s[i];
    return NULL;
}

Slot *env_def(Env *e, const char *n, int ty, const int *dims, Value v) {
    Slot *s = env_own(e, n);
    if (s) {
        v_free(&s->v);
        s->ty = ty;
        s->v = v;
        return s;
    }
    if (e->n == e->cap) {
        e->cap = e->cap ? e->cap * 2 : 8;
        e->s = jb_realloc(e->s, sizeof(Slot *) * e->cap);
    }
    if (e->n < e->nalloc) {
        s = e->s[e->n];
        memset(s, 0, sizeof *s);
    } /* 풀에서 온 환경: 만들어 둔 칸 */
    else {
        s = jb_calloc(sizeof(Slot));
        e->nalloc++;
    }
    s->name = n;
    s->ty = ty;
    s->v = v;
    if (dims) {
        s->dims[0] = dims[0];
        s->dims[1] = dims[1];
    }
    e->s[e->n++] = s;
    return s;
}

const char *env_self(Env *e) {
    for (; e; e = e->p)
        if (e->hasSelf) return e->self;
    return NULL;
}

void env_add_run(Env *e, Env *r) {
    if (e->nrun == e->caprun) {
        e->caprun = e->caprun ? e->caprun * 2 : 4;
        e->runEnvs = jb_realloc(e->runEnvs, sizeof(Env *) * e->caprun);
    }
    e->runEnvs[e->nrun++] = r;
}

static Dc dc0;

static Dc *dcOf(Env *e) {
    for (; e; e = e->p)
        if (e->dc) return e->dc;
    return &dc0;
}

Env *PUB;
Env **LIB_ENVS;
Module **LIB_MODS;
int NLIB_ENVS;

Env *lib_env(const char *mod) {
    for (int i = 0; i < NLIB_ENVS; i++)
        if (LIB_MODS[i]->name == mod || !strcmp(LIB_MODS[i]->name, mod)) return LIB_ENVS[i];
    return NULL;
}

Slot *slot_of_slow(Info *info, const char *name, Env *env, Node *n) {
    if (info && info->kind == VK_PUBLIC) return env_get(PUB, name);
    if (info && info->kind == VK_PVAR) return gfx_pslot(name, env, n);
    /* 캐시: 같은 환경에서 변수 수가 그대로면 같은 자리 (바깥 환경은 안쪽이 도는 동안 멈춰 있어 새 변수가 생기지 않음) */
    if (n && n->cId == env->id && n->cN == env->n) return (Slot *)n->cSlot;
    /* 맨 안쪽 환경의 같은 칸 (이름은 한 환경에 하나 → env_get 과 같은 답) */
    if (n && n->cIdx > 0 && n->cIdx <= env->n && env->s[n->cIdx - 1]->name == name) {
        Slot *s = env->s[n->cIdx - 1];
        n->cId = env->id;
        n->cN = env->n;
        n->cSlot = s;
        return s;
    }
    Slot *s = env_get(env, name);
    if (!s) RT(n, "변수 '%s' 을(를) 찾을 수 없습니다", name);
    if (n) {
        n->cId = env->id;
        n->cN = env->n;
        n->cSlot = s;
        for (int i = 0; i < env->n; i++)
            if (env->s[i] == s) {
                n->cIdx = i + 1;
                break;
            }
    }
    return s;
}

/* ---------- 값 ---------- */
static int32_t i32(double x) {
    /* 범위 안 (대부분): 소수점 아래만 버림 — 아래와 같은 값 */
    if (x > -2147483649.0 && x < 2147483648.0) return (int32_t)x;
    if (!isfinite(x)) return 0;
    double t = fmod(trunc(x), 4294967296.0);
    if (t < 0) t += 4294967296.0;
    return (int32_t)(uint32_t)t;
}

Value co(Value v, int ty) {
    switch (ty) {
        case TY_INT: return v_num(v.k == V_NUM ? i32(v.u.n) : 0);
        case TY_BIT: return v_num(v.k == V_NUM ? (v.u.n != 0) : 1);
        case TY_MATRIX:
        case TY_COMPOUND: return v_copy(v);
        case TY_LIST: {
            Value r = v_copy(v);
            if (r.k == V_LIST) {
                l_mut(&r);
                r.u.l->comp = 0;
            }
            return r;
        }
        case TY_STRING: return v_copy(v);
    }
    return v_copy(v);
}

/* co 와 같은 변환이지만 v 를 가져감 (ev 가 만든 값) — 복사 없이 넘기고, 숫자로 바꿀 때는 원래 값을 놓음.
 *   전에는 dco 가 co(v) (= 복사) 만 하고 v 를 놓지 않아, 문자열 · 리스트 · 행렬 대입 · 선언 · 매개변수마다 값 하나씩
 *     새었음 */
Value co_move(Value v, int ty) {
    switch (ty) {
        case TY_INT:
        case TY_BIT: {
            Value r = co(v, ty);
            v_free(&v);
            return r;
        }
        case TY_LIST:
            if (v.k == V_LIST) {
                l_mut(&v);
                v.u.l->comp = 0;
            }
            return v;
    }
    return v;
}

Value rec_new(int ty);

Value dflt(int ty, const int *dims) {
    if (isRec(ty)) return rec_new(ty);
    switch (ty) {
        case TY_DATA: return v_data(NULL, 0);
        case TY_STRING: return v_str("");
        case TY_MATRIX: return v_mat(dims ? dims[0] : 1, dims ? dims[1] : 1);
        case TY_LIST: return v_list(0);
        case TY_COMPOUND: return v_list(1);
    }
    return v_num(0);
}

/* 꺼낸 항목을 받는 형식으로 — 뜻이 같은 것끼리만: 숫자만 든 [1, 2, 3] 은 행렬 · 리스트 · compound 어느 것으로도 받음
 * (네트워크 · JSON · Store 로 온 [x, y, z] 는 compound 라서 그대로는 위치 자리 · matrix 변수에 못 넣었음) */
static Value itemConv(Value v, int w) {
    if (w == TY_MATRIX && v.k == V_LIST && !v.u.l->rec && v.u.l->n) {
        List *l = v.u.l;
        int r = 1, c = l->n, ok = 1;
        if (l->items[0].k != V_NUM) { /* [[1, 2], [3, 4]] = 두 줄 */
            r = l->n;
            c = l->items[0].k == V_LIST                             ? l->items[0].u.l->n
                : l->items[0].k == V_MAT && l->items[0].u.m->r == 1 ? l->items[0].u.m->c
                                                                    : 0;
            ok = c > 0;
            for (int i = 0; i < r && ok; i++) {
                Value *y = &l->items[i];
                if (y->k == V_MAT) ok = y->u.m->r == 1 && y->u.m->c == c;
                else if (y->k == V_LIST && !y->u.l->rec && y->u.l->n == c) {
                    for (int j = 0; j < c && ok; j++) ok = y->u.l->items[j].k == V_NUM;
                } else ok = 0;
            }
        } else
            for (int j = 0; j < c && ok; j++) ok = l->items[j].k == V_NUM;
        if (!ok) return v;
        Value m = v_mat(r, c);
        for (int i = 0; i < r; i++)
            for (int j = 0; j < c; j++) {
                Value *y = &l->items[l->items[0].k == V_NUM ? j : i];
                m.u.m->d[i * c + j] = y->k == V_NUM ? y->u.n : y->k == V_MAT ? y->u.m->d[j] : y->u.l->items[j].u.n;
            }
        v_free(&v);
        return m;
    }
    if ((w == TY_LIST || w == TY_COMPOUND) && v.k == V_MAT && v.u.m->r == 1) {
        Value l = v_list(w == TY_COMPOUND);
        for (int j = 0; j < v.u.m->c; j++) list_push(l.u.l, v_num(v.u.m->d[j]));
        v_free(&v);
        return l;
    }
    if (w == TY_LIST && v.k == V_LIST && v.u.l->comp && !v.u.l->rec) {
        for (int i = 0; i < v.u.l->n; i++)
            if (v.u.l->items[i].k != V_NUM && v.u.l->items[i].k != V_STR) return v;
        l_mut(&v);
        v.u.l->comp = 0;
        return v;
    }
    if (w == TY_COMPOUND && v.k == V_LIST && !v.u.l->comp) {
        l_mut(&v);
        v.u.l->comp = 1;
        return v;
    }
    return v;
}

static Value dynChk(Value v, Node *n) {
    int w = n->chk;
    if (w == TY_MATRIX || w == TY_LIST || w == TY_COMPOUND) v = itemConv(v, w);
    if (isRec(w)) { /* 항목 → 타입: 같은 타입 · compound 의 [이름, 값] 짝 */
        Value r;
        if (rec_from(v, w, &r)) {
            v_free(&v);
            return r;
        }
        char *k = kind_txt(v);
        RT(n, "항목이 %s 이(가) 아닙니다 (값: %s)", ty_name(w), k);
    }
    if (w == TY_STRING) {
        if (v.k != V_STR) {
            char *k = kind_txt(v);
            RT(n, "리스트 항목이 문자열이 아닙니다 (값: %s)", k);
        }
        return v;
    }
    if (w == -1) {
        if (v.k == V_MAT || v.k == V_LIST) {
            char *k = kind_txt(v);
            RT(n, "리스트에는 숫자나 문자열만 넣을 수 있습니다 (받은 값: %s) — compound 를 쓰세요", k);
        }
        return v;
    }
    if (w == TY_MATRIX) {
        if (v.k != V_MAT) {
            char *k = kind_txt(v);
            RT(n, "항목이 행렬이 아닙니다 (값: %s)", k);
        }
        if (n->hasChkDims && (v.u.m->r != n->chkDims[0] || v.u.m->c != n->chkDims[1]))
            RT(n, "matrix[%d, %d] 행렬이 필요합니다 (항목: matrix[%d, %d])", n->chkDims[0], n->chkDims[1], v.u.m->r,
               v.u.m->c);
        return v;
    }
    if (w == TY_LIST) {
        if (v.k != V_LIST || v.u.l->comp) {
            char *k = kind_txt(v);
            RT(n, "항목이 리스트가 아닙니다 (값: %s)", k);
        }
        return v;
    }
    if (w == TY_COMPOUND) {
        if (v.k != V_LIST || !v.u.l->comp) {
            char *k = kind_txt(v);
            RT(n, "항목이 compound 가 아닙니다 (값: %s)", k);
        }
        return v;
    }
    if (v.k == V_STR) RT(n, "리스트 항목이 숫자가 아닙니다 (값: \"%s\")", v.u.s);
    if (v.k != V_NUM) {
        char *k = kind_txt(v);
        RT(n, "항목이 숫자가 아닙니다 (값: %s)", k);
    }
    if (w == TY_INT) v.u.n = trunc(v.u.n);
    return v;
}

static Value chkd(Value v, Node *n) { return n->chk ? dynChk(v, n) : v; }

/* data ↔ 다른 형식 (편집기의 dco 와 같음): 넣을 때 바이트로 · 꺼낼 때 억지로 읽고 안 맞으면 *skip = 1 */
static Value dco(Value v, int ty, const int *dims, int *skip) {
    *skip = 0;
    /* v 는 ev 가 만든 값 (다 쓰면 놓음 — 나눠 쓰는 횟수가 남지 않게) */
    if (ty == TY_DATA) {
        Value r = to_data(v);
        v_free(&v);
        return r;
    }
    if (v.k == V_DATA) {
        Value r;
        int ok = from_data(v, ty, dims, &r);
        v_free(&v);
        if (!ok) {
            *skip = 1;
            return v_num(0);
        }
        if (ty == TY_MATRIX) return r;
        return co_move(r, ty);
    }
    return co_move(v, ty);
}

/* 변수 · 매개변수 · 돌려줄 값: 안 맞으면 기본값 */
static Value dcoD(Value v, int ty, const int *dims) {
    int sk;
    Value r = dco(v, ty, dims, &sk);
    return sk ? dflt(ty, dims) : r;
}
