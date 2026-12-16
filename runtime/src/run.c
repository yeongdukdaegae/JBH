/* 실행기 — 편집기의 execProgram (ev · exec · seq · runIf · runLoop · callFn · callValue · runTask) 를 옮김
 *   run{ } 하나 = 스레드 하나. 한 번에 하나만 실행 (차례표) · 기다리는 동안 · 오래 돌면 차례를 넘김
 */
#define _GNU_SOURCE
#include "rt.h"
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
static double monoMs(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6 - RT_T0; }
/* 게임 시계 (Emulator · 0.9.3): 일시 정지 · 재생 배속 — 게임 시각 = 기준 게임 시각 + (지금 실제 − 기준 실제) × 배속 · 멈춘 동안은 멈춘 순간의 값
 *   배속 · 멈춤을 바꿀 때마다 기준을 지금으로 옮김 (끊김 없이) · 읽기는 순번 잠금 (seqlock — 쓰는 쪽은 Emulator 제어 · Alt+Space 뿐이라 드묾) */
volatile int RT_PAUSE; static volatile double gBase, mBase, gSpeed = 1, gFrozen; static volatile unsigned gSeq;
#ifndef JB_WASM
static pthread_mutex_t gClkMu = PTHREAD_MUTEX_INITIALIZER;
#define CLK_LOCK() pthread_mutex_lock(&gClkMu)
#define CLK_UNLOCK() pthread_mutex_unlock(&gClkMu)
#else
#define CLK_LOCK() ((void)0)
#define CLK_UNLOCK() ((void)0)
#endif
/* (0.9.6b) 빨리 감기 (Emulator 지점 불러오기 · 시점 슬라이더): (0.9.7a) 게임 시계를 실제 시간과 떼어 놓음 — 주 반복 한 바퀴마다 4 ms 씩 (rt_fast_step)
 *   기다리는 run 은 실제로 자지 않고 다음 바퀴를 기다림 (rt_sleep_ms) · 그리지 않음 → 컴퓨터가 낼 수 있는 가장 빠른 속도로 지점까지 (물리 한 걸음도 4 ms 그대로) */
volatile int RT_FAST; static volatile double gFastT;
static double clkRaw(double m) { return RT_PAUSE ? gFrozen : RT_FAST ? gFastT : gBase + (m - mBase) * gSpeed; }
double rt_mono(void) { return monoMs(); }   /* 실제 시각 (실행 조각 나누기용 — 게임 시계가 멈추거나 빨리 가도 그대로) */
double perf_now(void) {
    for (;;) {
        unsigned s0 = __atomic_load_n(&gSeq, __ATOMIC_ACQUIRE); if (s0 & 1) continue;
        double v = clkRaw(monoMs());
        if (__atomic_load_n(&gSeq, __ATOMIC_ACQUIRE) == s0) return v;
    }
}
static void clkSet3(int pause, double speed, int fast) {   /* 기준을 지금으로 옮기고 바꿈 */
    CLK_LOCK();
    __atomic_add_fetch(&gSeq, 1, __ATOMIC_ACQ_REL);
    double m = monoMs(), g = clkRaw(m);
    gBase = g; mBase = m; gFrozen = g; gFastT = g; gSpeed = speed; RT_PAUSE = pause; RT_FAST = fast;
    __atomic_add_fetch(&gSeq, 1, __ATOMIC_ACQ_REL);
    CLK_UNLOCK();
}
static void clkSet(int pause, double speed) { clkSet3(pause, speed, RT_FAST); }
static void rt_fast_step(double ms) {   /* 빨리 감는 중: 게임 시계를 한 걸음 */
    if (!RT_FAST || RT_PAUSE) return;
    CLK_LOCK(); __atomic_add_fetch(&gSeq, 1, __ATOMIC_ACQ_REL); gFastT += ms; __atomic_add_fetch(&gSeq, 1, __ATOMIC_ACQ_REL); CLK_UNLOCK();
}
void rt_fast(int on) {   /* 켜면 걸음 시계 · 끄면 실제 시간 (배속 그대로) · 그 시각부터 이어짐 */
    on = on ? 1 : 0; if (on == RT_FAST) return;
    clkSet3(RT_PAUSE, gSpeed, on);
    au_pause(on || RT_PAUSE);   /* 빨리 감는 동안 소리는 멈춤 */
}
void rt_pause(int on) { on = on ? 1 : 0; if (on == RT_PAUSE) return; clkSet(on, gSpeed); au_pause(on || RT_FAST); }
void rt_speed(double k) { if (k < 0.05) k = 0.05; if (k > 16) k = 16; if (k == gSpeed) return; clkSet(RT_PAUSE, k); }   /* 재생 배속 (1 = 그대로 · 빨리 감는 동안은 쓰지 않고 기억만) */
double rt_speed_now(void) { return gSpeed; }
static const char *const JAW_NOW_N[] = { "nowYear", "nowMonth", "nowDate", "nowDay", "nowHour", "nowMinute", "nowSecond", "nowMilli", "nowTime", "nowUtc" };
int jaw_now_key(const char *name) { for (int i = 0; i < 10; i++) if (!strcmp(name, JAW_NOW_N[i])) return i; return -1; }
double RT_FPS = 60;   /* (0.10.1) jaw.setFps(n): 초당 프레임 (그리기 · 프레임 기다리기 · 누름 판정이 모두 이 빠르기) · 기본 60 · 화면 주사율 (vsync) 이 위 한도 */
/* 시간대 (0.9.1): jaw.timeSetUtc(시간) 를 하면 nowYear ~ nowSecond · nowDay 가 UTC+시간 · 안 하면 이 컴퓨터의 시간대 (jaw.nowUtc = 지금 쓰는 시차) */
static volatile int UTC_SET; static volatile double UTC_OFF;
#ifdef JB_WASM
__attribute__((import_module("jbw"), import_name("tzoff"))) double jbw_tzoff(void);   /* 브라우저의 시간대 (분 · 동쪽 +) — wasi 의 localtime 은 늘 UTC */
#endif
static double localOff(time_t t) {   /* 이 컴퓨터의 시차 (시간 · 그때의 서머타임 포함) */
#ifdef JB_WASM
    (void)t; return jbw_tzoff() / 60.0;
#else
    struct tm lt, gt;
# ifdef _WIN32
    { struct tm *q = localtime(&t); if (!q) return 0; lt = *q; q = gmtime(&t); if (!q) return 0; gt = *q; }
# else
    if (!localtime_r(&t, &lt) || !gmtime_r(&t, &gt)) return 0;
# endif
    gt.tm_isdst = lt.tm_isdst;
    return difftime(mktime(&lt), mktime(&gt)) / 3600.0;
#endif
}
void jaw_time_set_utc(double h) { UTC_OFF = h; UTC_SET = 1; }
double jaw_now(int k) {
    struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
    long ms = ts.tv_nsec / 1000000;
    if (k == 8) {   /* (0.10.1) 처음 한 번 잰 실제 시각 + 단조 시계 (마이크로초 아래까지) — 밀리초로 자르면 165 Hz 에서 프레임 간격이 6 · 7 ms 로 번갈아 움직임이 떨리고, Windows 의 실제 시각은 더 거칠 수 있음 */
        static double base = -1, m0; struct timespec mt; clock_gettime(CLOCK_MONOTONIC, &mt); double m = mt.tv_sec + mt.tv_nsec / 1e9;
        if (base < 0 || fabs(base + (m - m0) - (ts.tv_sec + ts.tv_nsec / 1e9)) > 1.0) { base = ts.tv_sec + ts.tv_nsec / 1e9; m0 = m; }   /* 시계를 고친 경우 (1 초 넘게 어긋남) 다시 맞춤 */
        return base + (m - m0); }
    if (k == 7) return (double)ms;
    time_t t = ts.tv_sec; struct tm m;
    if (k == 9) return UTC_SET ? UTC_OFF : localOff(t);
    double off = UTC_SET ? UTC_OFF : localOff(t);
    time_t t2 = t + (time_t)llround(off * 3600);   /* UTC + 시차 → gmtime 으로 나눔 */
#ifdef _WIN32
    { struct tm *q = gmtime(&t2); if (!q) return 0; m = *q; }   /* Windows CRT 는 스레드마다 따로 */
#else
    if (!gmtime_r(&t2, &m)) return 0;
#endif
    switch (k) { case 0: return m.tm_year + 1900; case 1: return m.tm_mon + 1; case 2: return m.tm_mday; case 3: return m.tm_wday; case 4: return m.tm_hour; case 5: return m.tm_min; default: return m.tm_sec; }
}
double jb_now(void) { return perf_now(); }
void rt_sys(const char *fmt, ...) {
    if (!RT_OPT.sysLog) return;
    va_list ap; va_start(ap, fmt); fputs("· ", stderr); vfprintf(stderr, fmt, ap); fputc('\n', stderr); va_end(ap);
}

static Value chkd(Value v, Node *n);
typedef struct { char *path; char *text; size_t len; } Out;   /* text 는 끝에 0 이 붙은 바이트 (len = 길이) */
static const Out *outOf(const char *path);
/* getPart · setPart 의 구간: 0 부터 · 끝은 빠짐 · 범위 밖은 잘라 냄 (끝 < 시작 이면 빈 구간) */
static double dIdx(Node *a, Env *env) { Value v = chkd(ev(a, env), a); double x = v.k == V_NUM ? trunc(v.u.n) : 0; v_free(&v); return isfinite(x) ? x : 0; }
static void dRange(Node *c, Env *env, size_t n, size_t *s, size_t *e) {
    double a = dIdx(c->args.v[0], env), b = dIdx(c->args.v[1], env);
    if (a < 0) a = 0; if (a > (double)n) a = (double)n; if (b > (double)n) b = (double)n; if (b < a) b = a;
    *s = (size_t)a; *e = (size_t)b;
}
static Data *HOUSE;   /* (0.10.2) 변수 집 (아래 house_*) */
#ifndef JB_WASM   /* wasm 판은 wasm.c (코루틴) */
/* ---------- 차례 (FIFO) ---------- */
static pthread_mutex_t Gm = PTHREAD_MUTEX_INITIALIZER;
typedef struct GW { pthread_cond_t c; struct GW *next; int go; int init; int g; } GW;
static GW *qh, *qt; static int gOwned; static int gWaiting;
static __thread GW myW;
/* (0.10.1) 코어 몫 (jaw.setCoreShare · run setVirtualCore): 몫이 정해지면 차례를 FIFO 대신 "몫 대비 덜 쓴 무리" 에게 줌 (stride scheduling)
 *   무리 g = run setVirtualCore(k) 의 k (0 …) · -1 = 등록 안 한 run · -2 = 엔진 (그리기 · 본 루프 — 늘 먼저)
 *   g 의 가상 시간 VT[g] += 쓴 ms / 몫 → 기다리는 무리 중 VT 가 가장 작은 쪽 · 오래 쉰 무리는 지금 기준으로 당겨 와 한꺼번에 몰아 받지 않음
 *   몫이 없으면 (자동) 예전처럼 FIFO */
#define VC_MAX 64
static double VC_SH[VC_MAX + 1], VC_VT[VC_MAX + 1], VC_NOW; static int VC_N;   /* [0] = 등록 안 한 run · [k + 1] = 가상 코어 k */
static __thread int myG = -1; static __thread double myT0;
static double vcW(int g) { return g < 0 ? VC_SH[0] : VC_SH[g + 1]; }
static void vcCharge(void) {   /* Gm 잡은 채 · 지금 주인이 쓴 시간 */
    if (!VC_N || myG < -1) return; double dt = rt_mono() - myT0; if (dt < 0) dt = 0;
    int i = myG < 0 ? 0 : myG + 1; VC_VT[i] += dt / vcW(myG);
}
static GW *vcPick(void) {   /* Gm 잡은 채 · 기다리는 것 중 하나를 빼서 돌려줌 */
    GW *best = NULL, *bp = NULL, *p = NULL; double bv = 0;
    for (GW *w = qh; w; p = w, w = w->next) {
        if (w->g < -1) { best = w; bp = p; break; }   /* 엔진 먼저 */
        int i = w->g < 0 ? 0 : w->g + 1; double v = VC_VT[i];
        if (!best || v < bv) { best = w; bp = p; bv = v; }
    }
    if (!best) return NULL;
    if (bp) bp->next = best->next; else qh = best->next;
    if (qt == best) qt = bp;
    if (best->g >= -1) { int i = best->g < 0 ? 0 : best->g + 1; VC_NOW = VC_VT[i]; }   /* 기준 = 지금 차례를 받은 (가장 덜 쓴) 무리 */
    return best;
}
void rt_vcore_set(int k) { myG = k; }   /* run setVirtualCore(k) · -2 = 엔진 스레드 */
double RT_FLR[8];   /* JDH_FRAMELOG: 0 입력 · 1 물리 틱 · 2 run 기다림 (settle) · 3 GIL 기다림 · 4 잠 · 5 잠 넘침 최대 */
static void gil_lock_(void);
void gil_lock(void) { gil_lock_(); if (HOUSE) house_load(); }   /* (0.10.2) 차례를 받으면 집 변수를 버퍼에서 다시 읽음 (다른 흐름 · C · 파이썬이 고쳤을 수 있음) */
static void gil_lock_(void) {
    pthread_mutex_lock(&Gm);
    if (!gOwned && !qh) { gOwned = 1; pthread_mutex_unlock(&Gm); C.sliceT = myT0 = rt_mono(); return; }
    if (!myW.init) { pthread_cond_init(&myW.c, NULL); myW.init = 1; }
    myW.go = 0; myW.next = NULL; myW.g = myG;
    if (VC_N && myG >= -1) { int i = myG < 0 ? 0 : myG + 1; if (VC_VT[i] < VC_NOW - 8 / vcW(myG)) VC_VT[i] = VC_NOW - 8 / vcW(myG); }   /* 쉬다 온 무리: 8 ms 몫 이상 몰아 받지 않게 */
    if (qt) qt->next = &myW; else qh = &myW;
    qt = &myW; gWaiting++;
    while (!myW.go) pthread_cond_wait(&myW.c, &Gm);
    pthread_mutex_unlock(&Gm);
    C.sliceT = myT0 = rt_mono();
}
void gil_unlock(void) {
    if (HOUSE) house_flush();   /* (0.10.2) 차례를 놓기 전에 고친 집 변수를 버퍼에 씀 */
    pthread_mutex_lock(&Gm);
    vcCharge();
    if (qh) { GW *w; if (VC_N) w = vcPick(); else { w = qh; qh = w->next; if (!qh) qt = NULL; } gWaiting--; w->go = 1; pthread_cond_signal(&w->c); }
    else gOwned = 0;
    pthread_mutex_unlock(&Gm);
}
void rt_core_share(const double *sh, int n) {   /* jaw.setCoreShare — sh[k] = 가상 코어 k 의 몫 · n = 0 이면 자동 (FIFO) */
    pthread_mutex_lock(&Gm);
    double sum = 0; for (int k = 0; k < n && k < VC_MAX; k++) sum += sh[k];
    VC_N = n > VC_MAX ? VC_MAX : n;
    for (int k = 0; k < VC_N; k++) VC_SH[k + 1] = sh[k] > 0.5 ? sh[k] : 0.5;   /* 0 = 아주 작은 몫 (굶지는 않음) */
    VC_SH[0] = 100 - sum >= 5 ? 100 - sum : 5;   /* 등록 안 한 run = 남는 몫 (없으면 5) */
    for (int k = 0; k <= VC_MAX; k++) VC_VT[k] = 0; VC_NOW = 0;
    pthread_mutex_unlock(&Gm);
}
int rt_core_share_n(void) { return VC_N; }
int gil_waiters(void) { return gWaiting; }
void gil_yield(void) { if (!gWaiting) { C.sliceT = rt_mono(); return; } gil_unlock(); gil_lock(); }
/* 틱 · 프레임 신호 */
static pthread_mutex_t Tm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t Tc = PTHREAD_COND_INITIALIZER, Fc = PTHREAD_COND_INITIALIZER;
static volatile long tickNo;
volatile long RT_FRAME;
/* (0.9.7a) 빨리 감기의 잠: 자는 run 은 깰 시각 (FNEXT) 을 알리고 다음 걸음을 기다림 · 주 반복은 그 시각까지만 시계를 옮기고 (실제 시간처럼 정확히)
 *   깨운 run 이 모두 GIL 을 한 번씩 잡을 때까지 (FPEND) 기다린 뒤 다음 걸음 — 실행 차례가 실제 시간과 같아 지점 · 시점 슬라이더가 원래 실행과 같은 상태 */
static int FSLEEP; static volatile int FPEND, FAWAKE; static double FNEXT = 1e300; static __thread int tAwake;   /* tAwake = 이 run 이 깨어나 아직 다시 자지 않음 */
volatile int RT_RUNACT;   /* (0.9.7a) 자지 않고 도는 run 수 — 미리보기 (--shot) 는 0 이 된 뒤 찍음 (시작 코드가 다 그린 첫 화면) */
static void actAdd(int d) { __atomic_add_fetch(&RT_RUNACT, d, __ATOMIC_ACQ_REL); }
static int FRW_N; static volatile int FRW_PEND; static __thread int tFrAwake;
static pthread_cond_t FRW_C = PTHREAD_COND_INITIALIZER;   /* (0.10.1) 프레임 차례가 끝남 (rt_frame_settle 이 잠들어 기다림 — 전에는 sched_yield 로 헛돌아 스크립트가 도는 동안 한 코어를 씀) */
static void frAsleep(void) { if (tFrAwake) { tFrAwake = 0; if (__atomic_load_n(&FRW_PEND, __ATOMIC_ACQUIRE) > 0 && __atomic_sub_fetch(&FRW_PEND, 1, __ATOMIC_ACQ_REL) == 0) { pthread_mutex_lock(&Tm); pthread_cond_broadcast(&FRW_C); pthread_mutex_unlock(&Tm); } } }
static void fastAsleep(void) { frAsleep(); if (tAwake) { tAwake = 0; __atomic_sub_fetch(&FAWAKE, 1, __ATOMIC_ACQ_REL); } }
void rt_tick_signal(void) { pthread_mutex_lock(&Tm); tickNo++; if (RT_FAST) { FPEND = FSLEEP; FNEXT = 1e300; } pthread_cond_broadcast(&Tc); pthread_mutex_unlock(&Tm); }
static void fastWait(double ms) {
    fastAsleep(); actAdd(-1); double end = perf_now() + ms;
    pthread_mutex_lock(&Tm); long t0 = tickNo; FSLEEP++; if (end < FNEXT) FNEXT = end; pthread_mutex_unlock(&Tm);
    gil_unlock();
    pthread_mutex_lock(&Tm);
    struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); long ns = ts.tv_nsec + 50000000L; ts.tv_sec += ns / 1000000000L; ts.tv_nsec = ns % 1000000000L;
    while (tickNo == t0) { if (pthread_cond_timedwait(&Tc, &Tm, &ts) == ETIMEDOUT) break; }
    FSLEEP--; int woke = tickNo != t0;
    pthread_mutex_unlock(&Tm);
    actAdd(1); gil_lock();
    if (woke) { tAwake = 1; __atomic_add_fetch(&FAWAKE, 1, __ATOMIC_ACQ_REL); if (__atomic_load_n(&FPEND, __ATOMIC_ACQUIRE) > 0) __atomic_sub_fetch(&FPEND, 1, __ATOMIC_ACQ_REL); }
}
double rt_fast_next(double now) {   /* 다음 걸음 (ms) — 가장 먼저 깰 run 의 시각까지 · 최대 4 */
    pthread_mutex_lock(&Tm); double t = FNEXT; pthread_mutex_unlock(&Tm);
    double d = t - now; return d > 4 || d <= 0 ? 4 : d < 0.05 ? 0.05 : d;
}
void rt_fast_settle(void) {   /* 깨운 run 이 모두 돌고 다시 잘 때까지 (print 처럼 GIL 을 잠깐 놓아도 기다림 · 실제 1.5 ms 까지 — 기다리지 않고 계속 도는 run 이 있어도 멈추지 않게) */
    double t0 = rt_mono();
    while ((__atomic_load_n(&FPEND, __ATOMIC_ACQUIRE) > 0 || __atomic_load_n(&FAWAKE, __ATOMIC_ACQUIRE) > 0) && rt_mono() - t0 < 1.5) sched_yield();
}
/* (0.10.1) 프레임 차례: 프레임을 기다리던 run (waitF 등) 을 깨운 뒤, 그 run 들이 한 바퀴 돌고 다시 기다릴 때까지 주 반복이 GIL 을 먼저 잡지 않음
 *   (전에는 vsync 로 내보내기가 길면 주 반복이 바로 다음 그리기를 하느라 run 이 프레임을 건너뜀 → 화면은 165 인데 반복은 105) */
void rt_frame_signal(void) { pthread_mutex_lock(&Tm); RT_FRAME++; __atomic_store_n(&FRW_PEND, FRW_N, __ATOMIC_RELEASE); pthread_cond_broadcast(&Fc); pthread_mutex_unlock(&Tm); }
void rt_frame_settle(double maxMs) {
    if (__atomic_load_n(&FRW_PEND, __ATOMIC_ACQUIRE) <= 0) return;
    struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); long ns = ts.tv_nsec + (long)(maxMs * 1e6); ts.tv_sec += ns / 1000000000L; ts.tv_nsec = ns % 1000000000L;
    pthread_mutex_lock(&Tm);
    while (__atomic_load_n(&FRW_PEND, __ATOMIC_ACQUIRE) > 0) if (pthread_cond_timedwait(&FRW_C, &Tm, &ts) == ETIMEDOUT) break;
    pthread_mutex_unlock(&Tm);
}
static void fastAsleep(void);
static void tswait(pthread_cond_t *cv, volatile long *ctr, double maxMs) {
    fastAsleep(); actAdd(-1);
    gil_unlock();
    pthread_mutex_lock(&Tm);
    long t0 = *ctr; int fr = cv == &Fc; if (fr) FRW_N++;
    struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
    long ns = ts.tv_nsec + (long)(maxMs * 1e6); ts.tv_sec += ns / 1000000000L; ts.tv_nsec = ns % 1000000000L;
    while (*ctr == t0) { if (pthread_cond_timedwait(cv, &Tm, &ts) == ETIMEDOUT) break; }
    if (fr) { FRW_N--; if (*ctr != t0) tFrAwake = 1; }
    pthread_mutex_unlock(&Tm);
    actAdd(1); gil_lock();
}
void rt_wait_tick(void) { tswait(&Tc, &tickNo, 20); }
void rt_wait_frame(void) { tswait(&Fc, &RT_FRAME, 100); }
/* (0.10.1 · 사용자 frame.txt: 「사막 120 · 드문드문 드롭」) 정밀하게 쉼 — Windows 는 nanosleep 이 짧은 쉼도 타이머 한 칸 (최대 약 15 ms) 까지 늘려
   그릴 것이 적은 장면이 64 fps 에 묶였음 (기록: 잠 13.7 · 넘침 최대 11.8 ms). 고해상도 대기 타이머로 목표 1 ms 앞까지 자고 나머지는 양보하며 기다림 · JDH_NOPSLEEP=1 = 예전 */
static void psleep(double ms) {
    if (ms <= 0) return;
#ifdef _WIN32
    static int off = -1; if (off < 0) off = getenv("JDH_NOPSLEEP") != NULL;
    /* (0.10.1) Emulator 탭에 끼운 창은 예전처럼 (Windows 는 다른 프로세스의 부모 창과 입력 대기열을 함께 써서 · 바쁜 기다림이 Dev. 쪽 메시지를 붙잡아 CI 의 Emulator 시험이 멈췄음) */
    if (!off && !emu_embedded()) {
        static __thread HANDLE tm; static __thread int tried;
        if (!tm && !tried) { tried = 1; tm = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, 0x1F0003 /* TIMER_ALL_ACCESS */); if (!tm) tm = CreateWaitableTimerW(NULL, TRUE, NULL); }
        double end = perf_now() + ms, lead = ms - 1.0;
        if (tm && lead > 0) { LARGE_INTEGER due; due.QuadPart = -(LONGLONG)(lead * 10000.0); if (SetWaitableTimer(tm, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(tm, (DWORD)(lead + 20)); }
        while (perf_now() < end) { if (end - perf_now() > 0.3) Sleep(0); else YieldProcessor(); }   /* 남은 1 ms 이하만 (Sleep(0) = 같은 우선순위의 다른 스레드에 양보) */
        return;
    }
#endif
    struct timespec t = {(time_t)(ms / 1000), (long)(fmod(ms, 1000) * 1e6)}; nanosleep(&t, NULL);
}
void rt_sleep_ms(double ms) {
    if (RT_FAST && ms > 0 && !RT_PAUSE) { fastWait(ms); return; }   /* (0.9.7a) 빨리 감는 중: 깰 시각을 알리고 다음 걸음까지 */
    fastAsleep(); if (ms > 0) actAdd(-1); gil_unlock();
    if (ms > 0) { struct timespec t; t.tv_sec = (time_t)(ms / 1000); t.tv_nsec = (long)(fmod(ms, 1000) * 1e6); while (nanosleep(&t, &t) && errno == EINTR); }
    else sched_yield();
    if (ms > 0) actAdd(1); gil_lock();
}

#endif
/* ---------- (0.10.2) 변수 집 — jaw.setVarHouse 의 공유 버퍼 안에 사는 변수 (var house)
 *   JB 쪽은 보통 칸 (Slot.v) 을 그대로 쓰고, C · 파이썬을 부르기 전 · 뒤와 차례 (GIL) 가 바뀔 때 버퍼와 맞춤 (house_flush · house_load)
 *   버퍼 자리: int = 4바이트 정수 · float = 8바이트 실수 · bit = 1바이트 · matrix[r, c] = 실수 r×c 개 (행 순서) — 8바이트 맞춤 */
typedef struct { const char *name; int ty, r, c, off; } HVar;
typedef struct { Slot *s; int v; double *sh; } HReg;   /* sh = 마지막으로 맞춘 값 (바뀐 칸만 버퍼에 씀) */
static HVar *HV; static int NHV, HTOP; static HReg *HR; static int NHR, HRCAP;
static int hvN(const HVar *h) { return h->ty == TY_MATRIX ? h->r * h->c : 1; }
static double hvGet(const HVar *h, int i) {
    unsigned char *p = HOUSE->b + h->off;
    if (h->ty == TY_INT) { int32_t x; memcpy(&x, p, 4); return x; }
    if (h->ty == TY_BIT) return p[0] != 0;
    double x; memcpy(&x, p + 8 * i, 8); return x;
}
static void hvPut(const HVar *h, int i, double x) {
    unsigned char *p = HOUSE->b + h->off;
    if (h->ty == TY_INT) { int32_t y = (int32_t)(x != x ? 0 : x > 2147483647.0 ? 2147483647 : x < -2147483648.0 ? (-2147483647 - 1) : (int64_t)x); memcpy(p, &y, 4); }
    else if (h->ty == TY_BIT) p[0] = x != 0 && x == x;
    else memcpy(p + 8 * i, &x, 8);
}
static double slotNum(Slot *s, int i) { return s->v.k == V_MAT ? s->v.u.m->d[i] : s->v.k == V_NUM ? s->v.u.n : 0; }
static void slotSetNum(Slot *s, int i, double x) { if (s->v.k == V_MAT) s->v.u.m->d[i] = x; else s->v.u.n = x; }
void house_flush(void) {
    for (int k = 0; k < NHR; k++) { HReg *r = &HR[k]; if (!r->s) continue; HVar *h = &HV[r->v]; int n = hvN(h);
        if (r->s->v.k == V_MAT && r->s->v.u.m->r * r->s->v.u.m->c != n) continue;
        for (int i = 0; i < n; i++) { double x = slotNum(r->s, i); if (memcmp(&x, &r->sh[i], 8)) { hvPut(h, i, x); r->sh[i] = hvGet(h, i); } } }
}
void house_load(void) {
    for (int k = 0; k < NHR; k++) { HReg *r = &HR[k]; if (!r->s) continue; HVar *h = &HV[r->v]; int n = hvN(h);
        if (r->s->v.k == V_MAT && r->s->v.u.m->r * r->s->v.u.m->c != n) continue;
        for (int i = 0; i < n; i++) { double x = hvGet(h, i); r->sh[i] = x; slotSetNum(r->s, i, x); } }
}
int house_find(const char *name, int *ty, int *r, int *c, void **p) {
    for (int i = 0; i < NHV; i++) if (!strcmp(HV[i].name, name)) { if (ty) *ty = HV[i].ty; if (r) *r = HV[i].r; if (c) *c = HV[i].c; if (p) *p = HOUSE->b + HV[i].off; return 1; }
    return 0;
}
static void houseUnreg(Slot *s) { int k = s->house - 1; if (k >= 0 && k < NHR && HR[k].s == s) { house_flush();  HR[k].s = NULL; free(HR[k].sh); HR[k].sh = NULL; house_load(); } s->house = 0; }   /* 놓기 전에 고친 값을 쓰고, 같은 이름의 다른 칸을 새 값으로 */
/* ---------- 환경 ---------- */
static unsigned long ENV_ID;
Env *env_new(Env *p) { Env *e = jb_calloc(sizeof(Env)); e->p = p; e->tk = p ? p->tk : NULL; e->id = ++ENV_ID; return e; }
static void env_free(Env *e) {
    for (int i = 0; i < e->n; i++) { if (e->s[i]->house) houseUnreg(e->s[i]); if (e->s[i]->pins > 0) { e->s[i]->orphan = 1; if (i < e->nalloc) e->s[i] = NULL; continue; } v_free(&e->s[i]->v); }   /* (0.10.1) ref 로 붙잡힌 칸은 클로저에 넘김 (환경만 놓음) */ for (int i = 0; i < e->nalloc; i++) free(e->s[i]); free(e->s); free(e->runEnvs); free(e); }
/* 환경 풀 (0.10.0b · 함수 부르기 · var 가 있는 블록) — 부를 때마다 calloc · free 하던 Env · Slot 을 스레드 (run) 마다 모아 두고 다시 씀
 *   다시 쓸 때 새 id 를 받으므로 변수 자리 캐시 (cId) 는 예전 환경과 섞이지 않음 · 값은 돌려줄 때 모두 놓음 */
static __thread Env *EPOOL; static __thread int EPOOL_N;
static Env *env_take(Env *p) {
    Env *e = EPOOL;
    if (!e) return env_new(p);
    EPOOL = e->p; EPOOL_N--;
    e->p = p; e->tk = p ? p->tk : NULL; e->id = ++ENV_ID;
    e->n = 0; e->hasSelf = 0; e->self = NULL; e->dc = NULL; e->nrun = 0;
    return e;
}
static void env_give(Env *e) {
    if (EPOOL_N >= 256 || e->cap > 64) { env_free(e); return; }
    for (int i = 0; i < e->n; i++) { if (e->s[i]->house) houseUnreg(e->s[i]); if (e->s[i]->pins > 0) { e->s[i]->orphan = 1; e->s[i] = jb_calloc(sizeof(Slot)); continue; } v_free(&e->s[i]->v); }   /* (0.10.1) ref 로 붙잡힌 칸은 클로저에 넘기고 새 칸으로 (다시 쓸 때 클로저의 값을 덮지 않게) */
    e->n = 0; e->p = EPOOL; EPOOL = e; EPOOL_N++;
}
Slot *env_get(Env *e, const char *n) {
    for (; e; e = e->p) for (int i = e->n - 1; i >= 0; i--) if (e->s[i]->name == n) return e->s[i];
    return NULL;
}
static Slot *env_own(Env *e, const char *n) { for (int i = 0; i < e->n; i++) if (e->s[i]->name == n) return e->s[i]; return NULL; }
Slot *env_def(Env *e, const char *n, int ty, const int *dims, Value v) {
    Slot *s = env_own(e, n);
    if (s) { v_free(&s->v); s->ty = ty; s->v = v; return s; }
    if (e->n == e->cap) { e->cap = e->cap ? e->cap * 2 : 8; e->s = jb_realloc(e->s, sizeof(Slot*) * e->cap); }
    if (e->n < e->nalloc) { s = e->s[e->n]; memset(s, 0, sizeof *s); }   /* 풀에서 온 환경: 만들어 둔 칸 */
    else { s = jb_calloc(sizeof(Slot)); e->nalloc++; }
    s->name = n; s->ty = ty; s->v = v; if (dims) { s->dims[0] = dims[0]; s->dims[1] = dims[1]; }
    e->s[e->n++] = s; return s;
}
const char *env_self(Env *e) { for (; e; e = e->p) if (e->hasSelf) return e->self; return NULL; }
void env_add_run(Env *e, Env *r) { if (e->nrun == e->caprun) { e->caprun = e->caprun ? e->caprun * 2 : 4; e->runEnvs = jb_realloc(e->runEnvs, sizeof(Env*) * e->caprun); } e->runEnvs[e->nrun++] = r; }
static Dc dc0;
static Dc *dcOf(Env *e) { for (; e; e = e->p) if (e->dc) return e->dc; return &dc0; }
Env *PUB;
Env **LIB_ENVS; Module **LIB_MODS; int NLIB_ENVS;
Env *lib_env(const char *mod) { for (int i = 0; i < NLIB_ENVS; i++) if (LIB_MODS[i]->name == mod || !strcmp(LIB_MODS[i]->name, mod)) return LIB_ENVS[i]; return NULL; }

Slot *slot_of_slow(Info *info, const char *name, Env *env, Node *n) {
    if (info && info->kind == VK_PUBLIC) return env_get(PUB, name);
    if (info && info->kind == VK_PVAR) return gfx_pslot(name, env, n);
    /* 캐시: 같은 환경에서 변수 수가 그대로면 같은 자리 (바깥 환경은 안쪽이 도는 동안 멈춰 있어 새 변수가 생기지 않음) */
    if (n && n->cId == env->id && n->cN == env->n) return (Slot *)n->cSlot;
    if (n && n->cIdx > 0 && n->cIdx <= env->n && env->s[n->cIdx - 1]->name == name) {   /* 맨 안쪽 환경의 같은 칸 (이름은 한 환경에 하나 → env_get 과 같은 답) */
        Slot *s = env->s[n->cIdx - 1]; n->cId = env->id; n->cN = env->n; n->cSlot = s; return s;
    }
    Slot *s = env_get(env, name);
    if (!s) RT(n, "변수 '%s' 을(를) 찾을 수 없습니다", name);
    if (n) {
        n->cId = env->id; n->cN = env->n; n->cSlot = s;
        for (int i = 0; i < env->n; i++) if (env->s[i] == s) { n->cIdx = i + 1; break; }
    }
    return s;
}

/* ---------- 값 ---------- */
static int32_t i32(double x) {
    if (x > -2147483649.0 && x < 2147483648.0) return (int32_t)x;   /* 범위 안 (대부분): 소수점 아래만 버림 — 아래와 같은 값 */
    if (!isfinite(x)) return 0; double t = fmod(trunc(x), 4294967296.0); if (t < 0) t += 4294967296.0; return (int32_t)(uint32_t)t;
}
Value co(Value v, int ty) {
    switch (ty) {
    case TY_INT: return v_num(v.k == V_NUM ? i32(v.u.n) : 0);
    case TY_BIT: return v_num(v.k == V_NUM ? (v.u.n != 0) : 1);
    case TY_MATRIX: case TY_COMPOUND: return v_copy(v);
    case TY_LIST: { Value r = v_copy(v); if (r.k == V_LIST) r.u.l->comp = 0; return r; }
    case TY_STRING: return v_copy(v);
    }
    return v_copy(v);
}
/* co 와 같은 변환이지만 v 를 가져감 (ev 가 만든 값) — 복사 없이 넘기고, 숫자로 바꿀 때는 원래 값을 놓음.
 *   전에는 dco 가 co(v) (= 복사) 만 하고 v 를 놓지 않아, 문자열 · 리스트 · 행렬 대입 · 선언 · 매개변수마다 값 하나씩 새었음 */
Value co_move(Value v, int ty) {
    switch (ty) {
    case TY_INT: case TY_BIT: { Value r = co(v, ty); v_free(&v); return r; }
    case TY_LIST: if (v.k == V_LIST) v.u.l->comp = 0; return v;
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
static Value dynChk(Value v, Node *n) {
    int w = n->chk;
    if (isRec(w)) {   /* (0.10.1) 항목 → 타입: 같은 타입 · compound 의 [이름, 값] 짝 */
        Value r; if (rec_from(v, w, &r)) { v_free(&v); return r; }
        char *k = kind_txt(v); RT(n, "항목이 %s 이(가) 아닙니다 (값: %s)", ty_name(w), k);
    }
    if (w == TY_STRING) { if (v.k != V_STR) { char *k = kind_txt(v); RT(n, "리스트 항목이 문자열이 아닙니다 (값: %s)", k); } return v; }
    if (w == -1) { if (v.k == V_MAT || v.k == V_LIST) { char *k = kind_txt(v); RT(n, "리스트에는 숫자나 문자열만 넣을 수 있습니다 (받은 값: %s) — compound 를 쓰세요", k); } return v; }
    if (w == TY_MATRIX) {
        if (v.k != V_MAT) { char *k = kind_txt(v); RT(n, "항목이 행렬이 아닙니다 (값: %s)", k); }
        if (n->hasChkDims && (v.u.m->r != n->chkDims[0] || v.u.m->c != n->chkDims[1])) RT(n, "matrix[%d, %d] 행렬이 필요합니다 (항목: matrix[%d, %d])", n->chkDims[0], n->chkDims[1], v.u.m->r, v.u.m->c);
        return v;
    }
    if (w == TY_LIST) { if (v.k != V_LIST || v.u.l->comp) { char *k = kind_txt(v); RT(n, "항목이 리스트가 아닙니다 (값: %s)", k); } return v; }
    if (w == TY_COMPOUND) { if (v.k != V_LIST || !v.u.l->comp) { char *k = kind_txt(v); RT(n, "항목이 compound 가 아닙니다 (값: %s)", k); } return v; }
    if (v.k == V_STR) RT(n, "리스트 항목이 숫자가 아닙니다 (값: \"%s\")", v.u.s);
    if (v.k != V_NUM) { char *k = kind_txt(v); RT(n, "항목이 숫자가 아닙니다 (값: %s)", k); }
    if (w == TY_INT) v.u.n = trunc(v.u.n);
    return v;
}
static Value chkd(Value v, Node *n) { return n->chk ? dynChk(v, n) : v; }
/* data ↔ 다른 형식 (편집기의 dco 와 같음): 넣을 때 바이트로 · 꺼낼 때 억지로 읽고 안 맞으면 *skip = 1 */
static Value dco(Value v, int ty, const int *dims, int *skip) {
    *skip = 0;
    if (ty == TY_DATA) { Value r = to_data(v); v_free(&v); return r; }   /* v 는 ev 가 만든 값 (다 쓰면 놓음 — 나눠 쓰는 횟수가 남지 않게) */
    if (v.k == V_DATA) {
        Value r; int ok = from_data(v, ty, dims, &r); v_free(&v);
        if (!ok) { *skip = 1; return v_num(0); }
        if (ty == TY_MATRIX) return r;
        return co_move(r, ty);
    }
    return co_move(v, ty);
}
/* 변수 · 매개변수 · 돌려줄 값: 안 맞으면 기본값 */
static Value dcoD(Value v, int ty, const int *dims) { int sk; Value r = dco(v, ty, dims, &sk); return sk ? dflt(ty, dims) : r; }

/* ---------- 사용자 라이브러리 (JDH) — 실행기와 함께 컴파일된 C 구현 ---------- */
#include "jdh_native.h"
static const char *EXT_CUR = "";   /* 지금 불리고 있는 라이브러리 (jdh_log · jdh_error 가 누구 것인지) */
static Node *EXT_NODE = NULL;
static const JdhCmd *EXT_CMD; static int EXT_NA;   /* py.c 가 어떤 def 인지 · 인자 몇 개인지 알 때 */
const JdhCmd *jdh__cmd(void) { return EXT_CMD; }
int jdh__nargs(void) { return EXT_NA; }
void jdh__raw_fail(const char *text) { if (EXT_NODE) jb_fail(EXT_NODE->file, EXT_NODE->line, "%s", text); jb_fail("", 0, "%s", text); }
/* 디버그 로그: print 와 같은 곳 (표준 출력) — 내보낸 EXE 는 창 프로그램이라 화면에는 안 보이고,  game.exe > log.txt  처럼 받아야 보임 */
/* 링크 [[주소|색]] = "\x1d주소\x1f#rrggbb\x1e" (lex.c) — 여는 주소: 방식이 없으면 https:// · http · https · mailto 만 */
int RT_LINK_VT = 1;
char *jb_link_href(const char *u, size_t n) {
    size_t k = 0; while (k < n && (isalnum((unsigned char)u[k]) || u[k] == '+' || u[k] == '.' || u[k] == '-')) k++;
    int hasScheme = k > 0 && k < n && u[k] == ':' && isalpha((unsigned char)u[0]);
    if (!hasScheme) return jb_fmt("https://%.*s", (int)n, u);
    if ((k == 4 && !strncasecmp(u, "http", 4)) || (k == 5 && !strncasecmp(u, "https", 5)) || (k == 6 && !strncasecmp(u, "mailto", 6))) return jb_fmt("%.*s", (int)n, u);
    return NULL;
}
/* 콘솔 · 로그 칸으로: ESC]8;;주소 ESC\ + 24비트 색 + 밑줄 + 글자 + 되돌림 (VT 가 없는 콘솔이면 주소만) */
char *jb_link_term(const char *s) {
    size_t cap = strlen(s) * 2 + 64, n = 0; char *o = jb_alloc(cap);
#define PUT(p_, l_) do { size_t L_ = (l_); while (n + L_ + 1 > cap) { cap *= 2; o = jb_realloc(o, cap); } memcpy(o + n, (p_), L_); n += L_; } while (0)
    for (const char *p = s; *p;) {
        const char *a = strchr(p, 0x1d), *b = a ? strchr(a, 0x1f) : NULL, *e = b ? strchr(b, 0x1e) : NULL;
        if (!e) { PUT(p, strlen(p)); break; }
        PUT(p, (size_t)(a - p));
        int uo = a[1] == 0x1c;   /* 밑줄만 (주소 없음 · render.c 의 linkLine 과 같음) */
        const char *u = a + 1 + uo; size_t un = (size_t)(b - u);
        if (!RT_LINK_VT) PUT(u, un);
        else if (uo && e - b != 8) { PUT("\x1b[4m", 4); PUT(u, un); PUT("\x1b[24m", 5); }
        else {
            int r = 0xff, g = 0xd1, bl = 0x66; if (e - b == 8) { long v = strtol(b + 2, NULL, 16); r = v >> 16 & 255; g = v >> 8 & 255; bl = v & 255; }
            char *h = uo ? NULL : jb_link_href(u, un); char *x;
            if (h) { x = jb_fmt("\x1b]8;;%s\x1b\\", h); PUT(x, strlen(x)); free(x); }
            x = jb_fmt("\x1b[38;2;%d;%d;%dm\x1b[4m", r, g, bl); PUT(x, strlen(x)); free(x);
            PUT(u, un); PUT("\x1b[24m\x1b[39m", 10);
            if (h) { PUT("\x1b]8;;\x1b\\", 7); free(h); }
        }
        p = e + 1;
    }
    o[n] = 0; return o;
#undef PUT
}
void jdh_log(const char *text) { printf("[%s] %s\n", EXT_CUR, text ? text : ""); fflush(stdout); }
void jdh_error(const char *text) {
    if (EXT_NODE) jb_fail(EXT_NODE->file, EXT_NODE->line, "라이브러리 '%s': %s", EXT_CUR, text ? text : "");
    jb_fail("", 0, "라이브러리 '%s': %s", EXT_CUR, text ? text : "");
}
/* (0.10.0) jaw.Lang — 게임을 켠 사람 (접속한 사람) 의 언어: JDH_LANG (Dev. 에서 띄우면 Dev. 의 언어 · HTML · APK = 브라우저 언어) · 없으면 시스템 언어
 *   → ko · en · ja · zh-CN · zh-TW · 그 밖은 앞 부분 소문자 (fr · de …) · 모르면 en — Lite 의 jawLang 과 같게 */
#if !defined(JB_WASM)
void jb_sys_lang(char *out, int n);
#endif
const char *jaw_lang(void) {
    static char c[16]; if (c[0]) return c;
    char raw[64] = ""; const char *e = getenv("JDH_LANG");
    if (e && *e) snprintf(raw, sizeof raw, "%s", e);
#if !defined(JB_WASM)
    else jb_sys_lang(raw, sizeof raw);
#endif
    char p[16]; int i = 0; for (; raw[i] && raw[i] != '-' && raw[i] != '_' && raw[i] != '.' && raw[i] != '@' && i < 15; i++) p[i] = (char)tolower((unsigned char)raw[i]); p[i] = 0;
    for (int k = 0; p[k]; k++) if (p[k] < 'a' || p[k] > 'z') { p[0] = 0; break; }
    if (!p[0] || !strcmp(p, "c") || !strcmp(p, "posix")) strcpy(p, "en");
    if (!strcmp(p, "zh")) snprintf(c, sizeof c, "%s", strstr(raw, "TW") || strstr(raw, "tw") || strstr(raw, "HK") || strstr(raw, "hk") || strstr(raw, "MO") || strstr(raw, "Hant") ? "zh-TW" : "zh-CN");
    else snprintf(c, sizeof c, "%s", p);
    return c;
}
/* 보이는 글의 언어 (0.9.5 · jdh.h 의 jdh_lang · jdh_tr) — JDH_LANG (Dev. · jdh · 웹은 브라우저 언어) · 없으면 Windows 언어 · 그 밖은 en */
static const char *jdh__langCode(void) {
    static char c[8];
    if (c[0]) return c;
    const char *e = getenv("JDH_LANG"), *r = "en";
    if (e && *e) {
        if (!strncmp(e, "ko", 2)) r = "ko"; else if (!strncmp(e, "ja", 2)) r = "ja";
        else if (!strncmp(e, "zh", 2)) r = (strstr(e, "TW") || strstr(e, "tw") || strstr(e, "HK") || strstr(e, "hk") || strstr(e, "Hant")) ? "zh-TW" : "zh-CN";
    }
#if !defined(JB_WASM)
    else r = jb_win_ui_lang();   /* Windows 표시 언어 · 리눅스 LANG */
#endif
    snprintf(c, sizeof c, "%s", r); return c;
}
static int jdh__out(const char *s, size_t n, char *out, int cap) {
    if (out && cap > 0) { size_t k = n < (size_t)cap - 1 ? n : (size_t)cap - 1; memcpy(out, s, k); out[k] = 0; }
    return (int)n;
}
int jdh_lang(char *out, int n) { const char *c = jdh__langCode(); return jdh__out(c, strlen(c), out, n); }
/* 평평한 JSON {"키": "글"} 에서 키의 글을 풀어 b 에 (\n \" \\ \uXXXX) — 없으면 -1 */
static int jdh__jsonGet(const char *j, const char *key, char **b) {
    size_t kl = strlen(key); const char *p = j;
    while ((p = strchr(p, '"'))) {
        const char *k = ++p; while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; }
        if (!*p) return -1;
        size_t n = (size_t)(p - k); p++;
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p != ':') continue;   /* 값 쪽의 글자였음 */
        p++; while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p != '"') continue;
        const char *v = ++p; while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; }
        if (!*p) return -1;
        if (n != kl || memcmp(k, key, kl)) { p++; continue; }
        char *o = malloc((size_t)(p - v) * 3 + 1); size_t w = 0;
        for (const char *q = v; q < p; q++) {
            if (*q != '\\') { o[w++] = *q; continue; }
            q++;
            switch (*q) {
            case 'n': o[w++] = '\n'; break; case 't': o[w++] = '\t'; break; case 'r': o[w++] = '\r'; break;
            case 'b': o[w++] = '\b'; break; case 'f': o[w++] = '\f'; break;
            case 'u': { unsigned u = 0; int ok = 1; for (int i = 1; i <= 4; i++) { char h = q[i]; u <<= 4; if (h >= '0' && h <= '9') u |= h - '0'; else if (h >= 'a' && h <= 'f') u |= h - 'a' + 10; else if (h >= 'A' && h <= 'F') u |= h - 'A' + 10; else ok = 0; }
                if (!ok) { o[w++] = 'u'; break; }
                q += 4;
                if (u >= 0xD800 && u < 0xDC00 && q[1] == '\\' && q[2] == 'u') { unsigned l = (unsigned)strtoul((char[5]){q[3], q[4], q[5], q[6], 0}, NULL, 16); if (l >= 0xDC00 && l < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00); q += 6; } }
                if (u < 0x80) o[w++] = (char)u;
                else if (u < 0x800) { o[w++] = (char)(0xC0 | u >> 6); o[w++] = (char)(0x80 | (u & 63)); }
                else if (u < 0x10000) { o[w++] = (char)(0xE0 | u >> 12); o[w++] = (char)(0x80 | (u >> 6 & 63)); o[w++] = (char)(0x80 | (u & 63)); }
                else { o[w++] = (char)(0xF0 | u >> 18); o[w++] = (char)(0x80 | (u >> 12 & 63)); o[w++] = (char)(0x80 | (u >> 6 & 63)); o[w++] = (char)(0x80 | (u & 63)); }
                break; }
            default: o[w++] = *q;
            }
        }
        o[w] = 0; *b = o; return (int)w;
    }
    return -1;
}
int jdh_tr(const char *key, char *out, int n) {
    if (!key) key = "";
    const JdhLib *L = NULL; for (int i = 0; i < JDH_NLIBS; i++) if (!strcmp(JDH_LIBS[i].id, EXT_CUR)) { L = &JDH_LIBS[i]; break; }
    if (L && L->lang) {
        const char *want[3] = { jdh__langCode(), "en", "ko" };
        for (int w = 0; w < 3; w++) for (int i = 0; L->lang[i] && L->lang[i + 1]; i += 2) if (!strcmp(L->lang[i], want[w])) {
            char *v; int k = jdh__jsonGet(L->lang[i + 1], key, &v);
            if (k >= 0) { int r = jdh__out(v, (size_t)k, out, n); free(v); return r; }
        }
    }
    return jdh__out(key, strlen(key), out, n);
}
/* host 함수 쪽 (gfx.c · render.c) 에서: 지금 불리고 있는 라이브러리 · 그 라이브러리 이름으로 오류 */
const char *jdh__cur(void) { return EXT_CUR; }
void jdh__fail(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); char b[600]; vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    jdh_error(b);
}
/* 사용자 라이브러리 파일 (lib 폴더의 .jbx · 예전 자리 ext/) — 라이브러리 · 코드가 읽지 못함 */
static int jbxPath(const char *p) { size_t L = p ? strlen(p) : 0; return !p || !strncmp(p, "ext/", 4) || (L >= 4 && !strcasecmp(p + L - 4, ".jbx")); }
/* "files.read": 이 프로젝트의 파일 (사용자 라이브러리 .jbx 와 프로젝트 밖은 안 됨) — 텍스트 파일은 에디터처럼 줄바꿈이 \n */
extern const unsigned char *proj_bytes(const char *path, size_t *len);
static const unsigned char *xfile(const char *path, size_t *len) {
    if (!path || !*path || path[0] == '/' || path[0] == '\\' || strstr(path, "..") || strchr(path, ':') || jbxPath(path)) return NULL;
    return proj_bytes(path, len);
}
int jdh_file_size(const char *path) { size_t n; const unsigned char *b = xfile(path, &n); return b ? (int)(n > 0x7fffffff ? 0x7fffffff : n) : -1; }
int jdh_file_read(const char *path, void *buf, int n) {
    size_t L; const unsigned char *b = xfile(path, &L); if (!b) return -1;
    if (n < 0) n = 0; size_t k = L < (size_t)n ? L : (size_t)n;
    if (k && buf) memcpy(buf, b, k);
    return (int)k;
}
/* 리스트 · 행렬 인자 — 에디터의 jbxArg 와 같은 검사 · 같은 문구 */
static const char *xtyName(int t) { return t == JDH_T_INT ? "int" : t == JDH_T_FLOAT ? "float" : t == JDH_T_STRING ? "string" : "bit"; }
static int xint(double x) { return x != x ? 0 : x >= 2147483647.0 ? 2147483647 : x <= -2147483648.0 ? (-2147483647 - 1) : (int)x; }   /* 소수점 아래는 버림 */
static void xitem(Node *n, const char *cmd, int ai, int ii, int t, Value it, JdhArg *out, char **sOut) {
    if (t == JDH_T_STRING ? it.k != V_STR : it.k != V_NUM) {
        char *k = kind_txt(it);
        RT(n, "'%s' 의 %d번째 값의 %d번째 항목은 %s 형식이어야 합니다 (받은 값: %s)", cmd, ai + 1, ii + 1, xtyName(t), k);
    }
    if (t == JDH_T_STRING) *sOut = it.u.s;
    else if (t == JDH_T_FLOAT) out->d = it.u.n;
    else if (t == JDH_T_BIT) out->i = it.u.n != 0 && it.u.n == it.u.n;
    else out->i = xint(it.u.n);
}
/* 사용자 라이브러리 명령 부르기 — ret 이 있으면 돌려준 값을 넣음 */
static Value ext_ret(Node *c, const char *lib, const char *name, int ty, JdhArg o);
static void ext_invoke(Node *c, Env *env, Value *ret) {
    const JdhCmd *cm = c->ext; JdhArg a[JDH_MAXSLOT + 8]; Value keep[8]; int nk = 0; void *heap[8]; int nh = 0; char *tmp[JDH_MAXSLOT + 8]; int nt = 0, k = 0;
    static const JdhPT ANYPT = {JDH_T_ANY};
    int na = cm->py ? c->args.n : cm->np;   /* 파이썬: 기본값 · *args 때문에 받은 개수만큼 */
    a[0].i = 0;
    for (int i = 0; i < na; i++) {
        const JdhPT *pt = i < cm->np ? &cm->p[i] : &ANYPT; Node *an = c->args.v[i];
        Value v = chkd(ev(an, env), an);
        switch (pt->t) {
            case JDH_T_ANY: {   /* 파이썬의 아무 값 — JSON (int / float 는 검사 형식으로 · data = {"\u0001d": 16진수}) */
                char *j;
                if (v.k == V_NUM) { int ty = an->chk ? an->chk : an->ty; double d = v.u.n;
                    if (ty == TY_BIT) j = jb_strdup(d != 0 ? "true" : "false");
                    else if (ty == TY_FLOAT || d != d || d - floor(d) != 0 || fabs(d) > 9e15) { j = isfinite(d) ? jb_fmt("%.17g", d) : jb_strdup(d != d ? "NaN" : d > 0 ? "Infinity" : "-Infinity"); if (isfinite(d) && !strpbrk(j, ".eE")) { char *x = jb_fmt("%s.0", j); free(j); j = x; } }
                    else j = jb_fmt("%.0f", d); }
#ifndef JB_WASM
                else if (v.k == V_DATA && v.u.dt->shared) j = jb_fmt("{\"\\u0001m\":[%.0f,%d]}", (double)(uintptr_t)v.u.dt->b, (int)v.u.dt->n);   /* (0.10.2) 공유 버퍼 = 같은 메모리 (파이썬 memoryview · JS ArrayBuffer) */
#endif
                else if (v.k == V_DATA) { char *h = data_hex_all(v); j = jb_fmt("{\"\\u0001d\":\"%s\"}", h); free(h); }
                else j = json_of(v);
                v_free(&v); tmp[nt] = j; a[k++].s = tmp[nt++]; break;
            }
            case JDH_T_INT: a[k++].i = v.k == V_NUM ? (int)v.u.n : 0; v_free(&v); break;
            case JDH_T_BIT: a[k++].i = v.k == V_NUM && v.u.n != 0; v_free(&v); break;
            case JDH_T_FLOAT: a[k++].d = v.k == V_NUM ? v.u.n : 0; v_free(&v); break;
            case JDH_T_MAT12: a[k].d = v.k == V_MAT ? v.u.m->d[0] : 0; a[k + 1].d = v.k == V_MAT ? v.u.m->d[1] : 0; k += 2; v_free(&v); break;
            case JDH_T_LIST: {
                if (v.k != V_LIST) { char *kt = kind_txt(v); RT(an, "'%s' 의 %d번째 값은 리스트여야 합니다 (받은 값: %s)", c->name, i + 1, kt); }
                List *L = v.u.l;
                if (!pt->var) {
                    if (L->n != pt->n) RT(an, "'%s' 의 %d번째 값은 항목이 %d개인 리스트여야 합니다 (받은 것: %d개)", c->name, i + 1, pt->n, L->n);
                    for (int q = 0; q < pt->n; q++) { char *so = NULL; xitem(an, c->name, i, q, pt->el[q], L->items[q], &a[k], &so); if (so) a[k].s = so; k++; }
                } else {
                    int t = pt->el[0], n = L->n; void *arr;
                    if (t == JDH_T_FLOAT) { double *d = jb_alloc(sizeof(double) * (n ? n : 1)); for (int q = 0; q < n; q++) { JdhArg o; xitem(an, c->name, i, q, t, L->items[q], &o, NULL); d[q] = o.d; } arr = d; }
                    else if (t == JDH_T_STRING) { const char **ss = jb_alloc(sizeof(char *) * (n ? n : 1)); for (int q = 0; q < n; q++) { char *so = NULL; xitem(an, c->name, i, q, t, L->items[q], NULL, &so); ss[q] = so; } arr = (void *)ss; }
                    else { int *d = jb_alloc(sizeof(int) * (n ? n : 1)); for (int q = 0; q < n; q++) { JdhArg o; xitem(an, c->name, i, q, t, L->items[q], &o, NULL); d[q] = o.i; } arr = d; }
                    heap[nh++] = arr; a[k++].p = arr; a[k++].i = n;
                }
                keep[nk++] = v;   /* 글자 항목은 리스트 안의 것을 그대로 넘기므로 명령이 끝날 때까지 둠 */
                break;
            }
            case JDH_T_MAT: {
                if (v.k != V_MAT) { char *kt = kind_txt(v); RT(an, "'%s' 의 %d번째 값은 행렬이어야 합니다 (받은 값: %s)", c->name, i + 1, kt); }
                Mat *m = v.u.m;
                if ((pt->r && m->r != pt->r) || (pt->c && m->c != pt->c)) {
                    char want[64]; snprintf(want, sizeof want, "matrix[%s%.0d, %s%.0d]", pt->r ? "" : "...", pt->r, pt->c ? "" : "...", pt->c);
                    RT(an, "'%s' 의 %d번째 값은 %s 행렬이어야 합니다 (받은 값: matrix[%d, %d])", c->name, i + 1, want, m->r, m->c);
                }
                a[k++].p = m->d; if (!pt->r) a[k++].i = m->r; if (!pt->c) a[k++].i = m->c;
                keep[nk++] = v; break;
            }
            case JDH_T_BUF: {   /* (0.10.2) 공유 버퍼 — C: 주소 · 바이트 수 (복사 없음) · 파이썬: memoryview (꼬리표 JSON 에 주소) */
                if (v.k != V_DATA || !v.u.dt->shared) { char *kt = v.k == V_DATA ? jb_strdup("일반 data (복사본이라 고친 것이 안 보임)") : kind_txt(v); RT(an, "'%s' 의 %d번째 값은 공유 버퍼 (jaw.share 로 만든 data) 여야 합니다 (받은 값: %s)", c->name, i + 1, kt); }
                if (v.u.dt->n > 2147483647u) RT(an, "'%s' 의 %d번째 공유 버퍼가 2GB 를 넘습니다", c->name, i + 1);
#ifdef JB_WASM   /* HTML · APK 의 Pyodide: 아직 복사 (bytes) */
                if (cm->py) { char *h = data_hex_all(v); tmp[nt] = jb_fmt("{\"\\u0001d\":\"%s\"}", h); free(h); a[k++].s = tmp[nt++]; }
#else
                if (cm->py) { tmp[nt] = jb_fmt("{\"\\u0001m\":[%.0f,%d]}", (double)(uintptr_t)v.u.dt->b, (int)v.u.dt->n); a[k++].s = tmp[nt++]; }
#endif
                else { a[k].p = v.u.dt->b; a[k + 1].i = (int)v.u.dt->n; k += 2; }
                v_free(&v); break;   /* 공유 버퍼는 안 지워지므로 주소가 계속 맞음 */
            }
            case JDH_T_COMPOUND:   /* compound 인자 (엔진 1.8) — C 에는 JSON 글자 */
                if (v.k != V_LIST) { char *kt = kind_txt(v); RT(an, "'%s' 의 %d번째 값은 compound 여야 합니다 (받은 값: %s)", c->name, i + 1, kt); }
                tmp[nt] = json_of(v); a[k++].s = tmp[nt++]; v_free(&v); break;
            default:
                if (v.k == V_STR) { tmp[nt] = v.u.s; a[k++].s = tmp[nt++]; }
                else { v_free(&v); a[k++].s = ""; }
        }
    }
    JdhArg o; memset(&o, 0, sizeof o);
    EXT_CUR = c->extLib; EXT_NODE = c; EXT_CMD = cm; EXT_NA = na;
    if (HOUSE) house_flush();
    cm->call(a, &o);
    if (HOUSE) house_load();   /* C · 파이썬이 고친 집 변수 */
    if (ret) *ret = ext_ret(c, c->extLib, cm->name, cm->rt, o);   /* 인자를 풀기 전에 (받은 글자를 그대로 돌려줄 수 있음) */
    EXT_NODE = NULL;
    for (int i = 0; i < nt; i++) free(tmp[i]);
    for (int i = 0; i < nh; i++) free(heap[i]);
    for (int i = 0; i < nk; i++) v_free(&keep[i]);
}
static int ext_call(Node *c, Env *env) { ext_invoke(c, env, NULL); return S_OK; }
static Value ext_value(Node *e) {
    const JdhVal *xv = e->ext; JdhArg o; memset(&o, 0, sizeof o);
    EXT_CUR = e->extLib; EXT_NODE = e;
    xv->get(&o);
    EXT_NODE = NULL;
    return ext_ret(e, e->extLib, xv->name, xv->ty, o);
}
/* 라이브러리가 돌려준 값 (값 · 명령어의 returns) → 엔진 값 */
static Value ext_ret(Node *e, const char *lib, const char *name, int ty, JdhArg o) {
    if (ty == JDH_T_ANY) {   /* 파이썬이 돌려준 꼬리표 글자 (py.c) → 값 · 받는 쪽 형식은 chkd 가 봄 */
        const char *s = o.s ? o.s : "n", *v = s + 1; int w = e->chk;
        if (w && s[0] != 'n') {   /* 받는 형식과 안 맞으면 파이썬 쪽 문구로 */
            int num = s[0] == 'i' || s[0] == 'f' || s[0] == 'b';
            int ok = w == TY_STRING ? s[0] == 's' : (w == TY_INT || w == TY_FLOAT || w == TY_BIT) ? num : (w == TY_LIST || w == TY_COMPOUND) ? 1 : w == TY_DATA ? s[0] == 'd' : 1;
            if (!ok) RT(e, "파이썬 '%s' 이(가) %s 을(를) 돌려주어 %s 에 넣을 수 없습니다", name, s[0] == 's' ? "str" : num ? "숫자" : s[0] == 'd' ? "bytes" : "list / dict", ty_name(w));
        }
        switch (s[0]) {
        case 'i': case 'f': return v_num(strtod(v, NULL));
        case 'b': return v_num(v[0] == '1');
        case 's': return v_str(v);
        case 'd': { size_t n = strlen(v) / 2; unsigned char *b = jb_alloc(n ? n : 1); for (size_t q = 0; q < n; q++) { unsigned x = 0; sscanf(v + q * 2, "%2x", &x); b[q] = (unsigned char)x; } return v_data_own(b, n); }
        case 'j': { Value r; int ok = json_parse(v, &r); if (ok <= 0) RT(e, "파이썬 '%s' 이(가) 돌려준 값을 읽지 못했습니다", name); if (r.k != V_LIST) { Value l = v_list(1); list_push(l.u.l, r); r = l; } return r; }
        default: return dflt(e->chk ? e->chk : TY_INT, e->hasChkDims ? e->chkDims : NULL);   /* None = 받는 형식의 기본값 */
        }
    }
    if (ty == JDH_T_STRING) return v_str(o.s ? o.s : "");
    if (ty == JDH_T_COMPOUND) {   /* JSON → compound (jaw.loadJson 과 같은 규칙 · 빈 글자 = []) — 에디터의 JBEXT.val 과 같은 문구 */
        const char *s = o.s ? o.s : ""; const char *p = s; while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
        if (!*p) return v_list(1);
        Value v; int ok = json_parse(s, &v);
        if (ok == 0) RT(e, "라이브러리 '%s' 의 값 '%s' 이(가) 올바른 JSON 이 아닙니다", lib, name);
        if (ok < 0) RT(e, "라이브러리 '%s' 의 값 '%s' 에 { } (객체)가 있습니다 — compound 값은 [ ] · 숫자 · 문자열 · true/false · null 만 씁니다", lib, name);
        if (v.k != V_LIST) { Value l = v_list(1); list_push(l.u.l, v); v = l; }
        return v;
    }
    if (ty == JDH_T_FLOAT) return v_num(o.d);
    return v_num(ty == JDH_T_BIT ? (o.i != 0) : o.i);
}
void py_start(void); void js_start(void);
static void ext_init_all(void) { py_start(); js_start(); for (int i = 0; i < JDH_NLIBS; i++) if (JDH_LIBS[i].init) { EXT_CUR = JDH_LIBS[i].id; JDH_LIBS[i].init(); } }
static void ext_frame_all(double now) {
    static double last = -1; double dt = last < 0 ? 0 : now - last; last = now;
    for (int i = 0; i < JDH_NLIBS; i++) if (JDH_LIBS[i].frame) { EXT_CUR = JDH_LIBS[i].id; JDH_LIBS[i].frame(dt); }
}
static void ext_stop_all(void) { for (int i = 0; i < JDH_NLIBS; i++) if (JDH_LIBS[i].stop) { EXT_CUR = JDH_LIBS[i].id; JDH_LIBS[i].stop(); } }

/* compound["이름"]: 항목 중 [이름, 값] 짝 (첫 칸이 그 글자인 목록) 의 값 자리 · 없으면 NULL — 서버가 보낸 { } 는 이 꼴로 옴 */
static Value *keyOf(List *L, const char *k) {
    for (int i = 0; i < L->n; i++) { Value *it = &L->items[i]; if (it->k == V_LIST && it->u.l->n >= 2 && it->u.l->items[0].k == V_STR && !strcmp(it->u.l->items[0].u.s, k)) return &it->u.l->items[1]; }
    return NULL;
}
static Value *keyNeed(List *L, const char *k, Node *n) { Value *v = keyOf(L, k); if (!v) RT(n, "\"%s\" 이(가) 없습니다 — compound 에 [\"%s\", 값] 짝이 없음", k, k); return v; }
static int lix(double i, List *L, Node *n, int extra) {
    int len = L->n + extra;
    if (!len) RT(n, "리스트가 비어 있습니다");
    if (!(i >= 1 && i <= len)) { char *s = fmt_any(v_num(i)); RT(n, "리스트 번호 %s 이(가) 범위(1~%d)를 벗어났습니다", s, len); }
    return (int)i - 1;
}
static int ix(double v, int n, const char *w, Node *node) {
    if (!(v >= 1 && v <= n)) { char *s = fmt_any(v_num(v)); RT(node, "행렬의 %s 번호 %s 이(가) 범위(1~%d)를 벗어났습니다", w, s, n); }
    return (int)v - 1;
}
static inline int numTy(int t) { return t == TY_INT || t == TY_FLOAT || t == TY_BIT; }
static double binNum(Node *e, double x, double y);
/* 숫자 식은 값을 만들지 않고 바로 (변수는 복사 없이 읽음) — 결과는 ev 와 같음 */
double evn(Node *e, Env *env) {
    switch (e->k) {
    case N_NUM: return e->num;
    case N_ID: if (!e->chk) { Slot *s = slot_of(e->info, e->name, env, e); if (s->v.k == V_NUM) return s->v.u.n; } break;
    case N_BIN:
        if (e->ty != TY_ANY && e->op != '&' && e->op != '|' && numTy(e->a->ty) && numTy(e->b->ty) && !e->a->chk && !e->b->chk && !e->chk)
            { double x = evn(e->a, env), y = evn(e->b, env); return binNum(e, x, y); }
        break;
    }
    Value v = ev(e, env); double r = v.k == V_NUM ? v.u.n : (v_free(&v), NAN); return r;
}
char *evs(Node *e, Env *env) {
    Value v = ev(e, env);
    if (v.k == V_STR) return v.u.s;
    char *s = fmt_any(v); v_free(&v); return s;
}
static Env *envRoot(Env *e) { while (e->p) e = e->p; return e; }
static Value callValue(Node *c, Env *env);
/* (0.10.1) 함수 값: 라이브러리 함수는 그 라이브러리 변수 위 · .jb 의 함수는 값을 만든 자리의 파일 (오브젝트) 변수 위 (직접 부른 것과 같음) */
static Env *fnEnv(const FnRef *R, Env *caller) { return R->rc > 0 ? (Env *)R->env : R->mod->isLib ? lib_env(R->mod->name) : R->env ? (Env *)R->env : envRoot(caller); }   /* 클로저 = 붙잡은 칸 (그 위 = 파일 · 라이브러리) */
/* (0.10.1) 클로저 만들기: 붙잡은 칸 = 새 환경 (위 = 파일 · 라이브러리) · 값 복사는 제 칸 · ref 는 바깥 칸을 그대로 (그 환경을 붙잡아 둠) */
static Slot *slotWhere(Env *e, const char *n, Env **owner) { for (; e; e = e->p) for (int i = e->n - 1; i >= 0; i--) if (e->s[i]->name == n) { *owner = e; return e->s[i]; } return NULL; }
static void cloFree(FnRef *r);
static Value cloMake(Node *e, Env *env) {
    JB_CLO_FREE = cloFree;
    Node *f = e->tdef; Env *base = e->tmod->isLib ? lib_env(e->tmod->name) : envRoot(env);
    Env *ce = env_new(base); ce->tk = NULL;
    for (int i = 0; i < f->ncap; i++) if (!f->capRef[i]) {
        Env *ow; Slot *s = slotWhere(env, f->capN[i], &ow); if (!s) RT(e, "익명 함수가 붙잡을 바깥 변수 '%s' 를 찾지 못했습니다", f->capN[i]);
        env_def(ce, f->capN[i], s->ty, s->dims, v_copy(s->v));
    }
    int np = 0; void **pins = NULL;
    for (int i = 0; i < f->ncap; i++) if (f->capRef[i]) {
        Env *ow; Slot *s = slotWhere(env, f->capN[i], &ow); if (!s) RT(e, "익명 함수가 ref 로 붙잡을 바깥 변수 '%s' 를 찾지 못했습니다", f->capN[i]);
        if (ce->n == ce->cap) { ce->cap = ce->cap ? ce->cap * 2 : 8; ce->s = jb_realloc(ce->s, sizeof(Slot *) * ce->cap); }
        ce->s[ce->n++] = s; s->pins++; (void)ow;   /* 바깥 칸을 함께 씀 (ce->nalloc 밖 = 이 환경의 것이 아님) */
        pins = jb_realloc(pins, sizeof(void *) * (np + 1)); pins[np++] = s;
    }
    Value v; v.k = V_FN; v.u.n = fn_clo(f, e->tmod, ce, e->ty, pins, np); return v;
}
static void cloFree(FnRef *r) {   /* fn_release 가 rc 0 에서 부름 */
    Env *ce = r->env;
    if (ce) { for (int i = 0; i < ce->nalloc && i < ce->n; i++) v_free(&ce->s[i]->v); for (int i = 0; i < ce->nalloc; i++) free(ce->s[i]); free(ce->s); free(ce); }
    for (int i = 0; i < r->npins; i++) { Slot *s = r->pins[i]; if (--s->pins == 0 && s->orphan) { v_free(&s->v); free(s); } }   /* 마지막 클로저가 놓으면 그 칸도 */
    free(r->pins);
}
static void fnBind(Value *v, Env *env) {   /* 타입 필드의 기본값 (환경 없이 만든 .jb 함수 값) → 이 자리의 파일 */
    if (!env) return;
    if (v->k == V_FN) { int i = (int)v->u.n; if (i >= 0 && !JB_FNS[i].env && !JB_FNS[i].obj && !JB_FNS[i].mod->isLib) { Node *d = JB_FNS[i].def; Module *m = JB_FNS[i].mod; int sg = JB_FNS[i].sig; v->u.n = fn_ref(d, m, envRoot(env), sg, NULL); } return; }
    if (v->k == V_LIST && v->u.l->rec) for (int q = 0; q < v->u.l->n; q++) fnBind(&v->u.l->items[q], env);
}
static int fnvRun(Node *c, Env *env, Value *out);
static int methCall(Node *c, Env *env, Value *out);
/* 복사하지 않고 읽기 — 변수 · 라이브러리 변수 · obj.id.변수 · 리스트 항목 */
Value *ev_ref(Node *e, Env *env) {
    switch (e->k) {
    case N_ID: return &slot_of(e->info, e->name, env, e)->v;
    case N_OBJVAR: return &gfx_ovslot(e, env)->v;
    case N_MEMBER:
        if (e->lnode || e->target == M_CAN || e->target == M_DIS || e->target == M_EXT || e->target == M_JAW) return NULL;
        if (e->info && e->info->kind == VK_PUBLIC) return &env_get(PUB, e->name)->v;
        { Env *le = lib_env(e->info->mod); Slot *s = le ? env_own(le, e->name) : NULL; return s ? &s->v : NULL; }
    case N_FIELD: { Value *L = ev_ref(e->a, env); return L ? &L->u.l->items[e->fld] : NULL; }   /* (0.10.1) */
    case N_IDX:
        if (!e->c) {
            Value *L = ev_ref(e->a, env); if (!L) return NULL;
            if (e->anyBase && L->k != V_LIST) { char *k = kind_txt(*L); RT(e, "[번호] 는 리스트 · compound 에만 쓸 수 있습니다 (값: %s)", k); }
            if (e->chk) return NULL;   /* 확인이 필요하면 복사본으로 */
            if (e->strKey) { char *k = evs(e->b, env); L = ev_ref(e->a, env); Value *r = keyNeed(L->u.l, k, e); free(k); return r; }
            double i = evn(e->b, env);
            L = ev_ref(e->a, env);
            return &L->u.l->items[lix(i, L->u.l, e, 0)];
        }
        return NULL;
    }
    return NULL;
}
/* 숫자 두 개의 계산 — ev 의 N_BIN 아래쪽과 같은 규칙 (== · != 는 v_eq 의 숫자 비교와 같음) */
static double binNum(Node *e, double x, double y) {
    int isI = e->ty == TY_INT;
    switch (e->op) {
    case '+': return isI ? i32(x + y) : x + y;
    case '-': return isI ? i32(x - y) : x - y;
    case '*': return isI ? (double)(int32_t)((uint32_t)i32(x) * (uint32_t)i32(y)) : x * y;
    case '/': if (isI) { if (y == 0) RT(e, "0으로 나눌 수 없습니다"); return i32(trunc(x / y)); } return x / y;
    case '%': if (y == 0) RT(e, "0으로 나눈 나머지는 구할 수 없습니다"); return fmod(x, y);
    case '<': return x < y; case '>': return x > y; case 'l': return x <= y; case 'g': return x >= y;
    case 'e': return x == y; case 'n': return x != y;
    }
    return 0;
}
static char *tmTyNorm(const char *ty, const char *who); static Value tmDecode(Node *e, const char *ty, const char *txt);   /* (0.10.2) 전송 */
Value ev(Node *e, Env *env) {
    switch (e->k) {
    case N_NUM: return v_num(e->num);
    case N_STR: return v_str(e->str);
    case N_BOOL: return v_num(e->num ? 1 : 0);
    case N_ID: return v_copy(slot_of(e->info, e->name, env, e)->v);
    case N_DPART: {   /* data.이름.getPart(시작, 끝) */
        Slot *sl = slot_of(e->info, e->name, env, e);
        if (e->str) {   /* (0.10.2) f64 · i32 · u8 · size — 번호 = 몇 번째 값 (바이트 = 번호 × 크기 · 그 기계의 바이트 차례) */
            Data *d = sl->v.u.dt; if (d == HOUSE) house_flush();   /* 집 버퍼를 직접 읽음: 고친 집 변수를 먼저 씀 */
            if (!strcmp(e->str, "size")) return v_num((double)d->n);
            int w = e->str[0] == 'f' ? 8 : e->str[0] == 'i' ? 4 : 1; double ix = dIdx(e->args.v[0], env);
            if (ix < 0 || (ix + 1) * w > (double)d->n) RT(e, "data.%s.%s(%.0f): 번호가 범위 밖입니다 (0 ~ %zu)", e->name, e->str, ix, d->n / w ? d->n / w - 1 : 0);
            size_t o = (size_t)ix * w;
            if (w == 8) { double x; memcpy(&x, d->b + o, 8); return v_num(x); }
            if (w == 4) { int32_t x; memcpy(&x, d->b + o, 4); return v_num(x); }
            return v_num(d->b[o]);
        } size_t n; int own; unsigned char *b = data_bytes(sl->v, &n, &own);
        size_t s0, e0; dRange(e, env, n, &s0, &e0); Value r = v_data(b + s0, e0 - s0); if (own) free(b); return r;
    }
    case N_MAT: {
        if (e->asList) { Value l = v_list(e->comp); for (int i = 0; i < e->args.n; i++) list_push(l.u.l, v_own(ev(e->args.v[i], env))); return l; }
        Value m = v_mat(e->dims[0], e->dims[1]);
        for (int i = 0; i < e->args.n; i++) { Value x = chkd(ev(e->args.v[i], env), e->args.v[i]); m.u.m->d[i] = x.k == V_NUM ? x.u.n : NAN; v_free(&x); }
        return m;
    }
    case N_IDX: {
        if (!e->c) {
            Value tmp; int own = 0; Value *L = ev_ref(e->a, env);
            if (!L) { tmp = ev(e->a, env); L = &tmp; own = 1; }
            if (e->anyBase && L->k != V_LIST) { char *k = kind_txt(*L); RT(e, "[번호] 는 리스트 · compound 에만 쓸 수 있습니다 (값: %s)", k); }
            if (e->strKey) { char *k = evs(e->b, env); if (!own) L = ev_ref(e->a, env); Value v = v_copy(*keyNeed(L->u.l, k, e)); free(k); if (own) v_free(&tmp); return chkd(v, e); }
            double i = evn(e->b, env);
            if (!own) { L = ev_ref(e->a, env); }
            Value v = v_copy(L->u.l->items[lix(i, L->u.l, e, 0)]);
            if (own) v_free(&tmp);
            return chkd(v, e);
        }
        Value tmp; int own = 0; Value *m = NULL;
        int r = 0, cc = 0; double *d = NULL;
        if (e->a->k == N_OBJPROP) d = gfx_objmat(e->a, env, &r, &cc);
        else {
            m = ev_ref(e->a, env);
            if (!m) { tmp = ev(e->a, env); m = &tmp; own = 1; }
            if (e->anyBase && m->k != V_MAT) { char *k = kind_txt(*m); RT(e, "[행, 열] 은 행렬에만 쓸 수 있습니다 (값: %s)", k); }
            d = m->u.m->d; r = m->u.m->r; cc = m->u.m->c;
        }
        double vi = evn(e->b, env), vj = evn(e->c, env);
        if (e->a->k == N_OBJPROP) d = gfx_objmat(e->a, env, &r, &cc);
        else if (!own) { m = ev_ref(e->a, env); d = m->u.m->d; }
        double v = d[ix(vi, r, "행", e) * cc + ix(vj, cc, "열", e)];
        if (own) v_free(&tmp);
        return v_num(v);
    }
    case N_FNREF: { if (e->tdef && e->tdef->ncap) return cloMake(e, env);   /* (0.10.1) 클로저 */
        Value v; v.k = V_FN; v.u.n = fn_ref(e->tdef, e->tmod, e->tmod->isLib || e->fnObj || !env ? NULL : envRoot(env), e->ty, e->fnObj); return v; }   /* (0.10.1) 함수 이름 = 함수 값 */
    case N_FIELD: {   /* (0.10.1) 값.필드 */
        Value *L = ev_ref(e->a, env);
        if (L) return v_copy(L->u.l->items[e->fld]);
        Value t = ev(e->a, env), r = t.u.l->items[e->fld]; t.u.l->items[e->fld] = v_num(0); v_free(&t); return r;
    }
    case N_CALL: {
        if (e->recCtor) {   /* (0.10.1) 타입이름(필드 값, …) */
            if (e->strKey) {   /* 타입이름(compound) — [이름, 값] 짝을 이름으로 */
                Value c = ev(e->args.v[0], env), r;
                if (!rec_from(c, e->recCtor, &r)) { char *k = kind_txt(c); RT(e, "%s(…) — 이 값으로 %s 을(를) 만들 수 없습니다 (값: %s · 필드 이름과 형식이 맞는 [이름, 값] 짝이 필요)", ty_name(e->recCtor), ty_name(e->recCtor), k); }
                v_free(&c); fnBind(&r, env); return r;
            }
            RecType *R = &JB_RECS[e->recCtor - TY_REC]; Value r = rec_new(e->recCtor);
            for (int i = 0; i < e->args.n; i++) {
                Value x = dcoD(chkd(ev(e->args.v[i], env), e->args.v[i]), R->f[i].ty, R->f[i].dims);
                v_free(&r.u.l->items[i]); r.u.l->items[i] = x;
            }
            fnBind(&r, env); return r;
        }
        if (e->target == M_EXT) { Value r = v_num(0); ext_invoke(e, env, &r); return r; }   /* 라이브러리 명령어의 돌려주는 값 */
        if (e->lfind) {
            Value *L = ev_ref(e->lnode, env); Value x = ev(e->args.v[0], env); int r = 0;
            for (int i = 0; i < L->u.l->n; i++) {
                Value y = L->u.l->items[i];
                if (x.k == V_MAT || x.k == V_LIST || L->u.l->comp) { if (v_eq(y, x)) { r = i + 1; break; } }
                else if (y.k == x.k && (x.k == V_NUM ? y.u.n == x.u.n : !strcmp(y.u.s, x.u.s))) { r = i + 1; break; }
            }
            v_free(&x); return v_num(r);
        }
        if (e->canKey) { char *k = evs(e->args.v[0], env); int r = key_on(k); free(k); return v_num(r); }
        if (e->storeQ) return store_query(e, env);
        if (e->pageQ) return page_query(e, env);
        if (e->peerQ) return peer_query(e, env);
        if (e->wakQ) return wak_query(e, env);
        if (e->flQ) return flu_query(e, env);
        if (e->traQ) return ter_query(e, env);
        if (e->sfQ) return sfk_query(e, env);
        if (e->kefQ) return kef_query(e, env);
        if (e->fileEx) {
            char *raw = evs(e->args.v[0], env); char *path = path_resolve(raw, e->file); free(raw);
            extern int rt_file_exists(const char *path);
            int r = path ? rt_file_exists(path) : 0; free(path); return v_num(r);
        }
        if (e->isStrf && !strcmp(e->name, "fromJson")) {   /* JSON 글자 → compound ({ } → 짝 · 맨 바깥이 배열이 아니면 [값]) */
            char *t = evs(e->args.v[0], env); char *o = jb_obj_pairs(t); Value v;
            int ok = json_parse(o ? o : t, &v) > 0; free(o);
            if (!ok) { char sh[48]; snprintf(sh, sizeof sh, "%.40s", t); RT(e, "fromJson: JSON 이 아닙니다 (\"%s\")", sh); }
            free(t);
            if (v.k != V_LIST) { Value l = v_list(1); list_push(l.u.l, v); v = l; }
            v.u.l->comp = 1; return v;
        }
        if (e->isStrf && !strcmp(e->name, "share")) {   /* (0.10.2) 공유 버퍼 — 0 으로 채운 고정 크기 · 16바이트 맞춤 */
            double n = evn(e->args.v[0], env); if (!(n >= 1 && n <= 1073741824)) RT(e, "share 의 크기는 1 ~ 1073741824 바이트 (1GB) 입니다 (받은 값: %.0f)", n);
            Value v = v_data_own(jb_calloc((size_t)n), (size_t)n); v.u.dt->shared = 1; return v;
        }
        if (e->isStrf && (!strcmp(e->name, "isTmed") || !strcmp(e->name, "TmCn"))) {   /* (0.10.2) 전송 받기 */
            char *id = evs(e->args.v[0], env);
            if (e->name[0] == 'i') { Value v = v_num(jdh_jaw_tmed(id)); free(id); return v; }
            if (e->args.n == 2) { const char *ty = e->args.v[1]->str; char *w = tmTyNorm(ty, "TmCn"), sh[80]; const char *have = jdh_jaw_tmty(id); snprintf(sh, sizeof sh, "%.70s", id);
                if (!*have) { free(id); free(w); RT(e, "TmCn(\"%s\"): 아직 온 것이 없습니다 (jaw.isTmed 로 먼저 확인)", sh); }
                if (strcmp(have, w)) { char hv[40]; snprintf(hv, sizeof hv, "%s", have); free(id); RT(e, "TmCn(\"%s\"): %s 로 왔습니다 (%s 로 받으려 함)", sh, hv, w); }
                const char *txt = jdh_jaw_tmcn(id, w); free(id); Value v = tmDecode(e, w, txt); free(w); return v; }
            Value v = v_str(jdh_jaw_tmcn(id, NULL)); free(id); return v;
        }
        if (e->isStrf && !strcmp(e->name, "runId")) return v_str(rt_run_self(env));   /* (0.10.1) 지금 run 의 id */
        if (e->isStrf && !strcmp(e->name, "runState")) {   /* (0.10.1) jaw.runState("id" · "id.오브젝트") — 0 돎 · 1 얼림 · 2 끝남 (끊김 · 끝까지 감 · 아직 시작 안 함) */
            char *id = evs(e->args.v[0], env);
            if (strchr(id, '.') && !runDisOk(e->file)) { free(id); RT(e, "runState: \"run.오브젝트\" 꼴은 Use DisPlayer (또는 obJector) 가 있는 파일에서만 씁니다"); }
            int r = rt_run_ctl(id, 3);
            if (r < 0) { char sh[80]; snprintf(sh, sizeof sh, "%.70s", id); free(id); RT(e, "runState: \"%s\" 라는 id 의 run 이 없습니다", sh); }
            free(id); return v_num(r);
        }
        if (e->isStrf && !strcmp(e->name, "randomToken")) {
            double n = evn(e->args.v[0], env); if (!(n >= 1 && n <= 1024)) RT(e, "randomToken 의 글자 수는 1 ~ 1024 입니다 (받은 값: %d)", (int)n);
            return v_strown(jb_rand_token((int)n));
        }
        if (e->isStrf) {
            Value a[3]; for (int i = 0; i < e->args.n; i++) a[i] = chkd(ev(e->args.v[i], env), e->args.v[i]);
            Value r = strf_call(e->name, a);
            for (int i = 0; i < e->args.n; i++) v_free(&a[i]);
            return r;
        }
        if (e->target == M_FNV) { Value out; fnvRun(e, env, &out); return out; }
        if (!e->isMath) return callValue(e, env);
        double xs[2] = {0, 0};
        for (int i = 0; i < e->args.n; i++) xs[i] = evn(e->args.v[i], env);
        double v = math_call(e->name, xs);
        if (!isfinite(v)) {
            char b[256] = ""; for (int i = 0; i < e->args.n; i++) { char *s = fmt_float(xs[i]); if (i) strcat(b, ", "); strncat(b, s, 60); free(s); }
            RT(e, "%s(%s) 은(는) 계산할 수 없습니다 (범위를 벗어난 값)", e->name, b);
        }
        return v_num(e->ty == TY_INT ? i32(v) : v);
    }
    case N_OBJPROP: case N_OBJKEEP: case N_CANOBJ: return gfx_value(e, env);
    case N_OBJVAR: return v_copy(gfx_ovslot(e, env)->v);
    case N_MEMBER:
        if (e->lnode) return v_num(ev_ref(e->lnode, env)->u.l->n);
        if (e->target == M_CAN || e->target == M_DIS) return gfx_value(e, env);
        if (e->target == M_EXT) return ext_value(e);
        if (e->target == M_JAW && e->key >= 200) return lm_value(e->key - 200);   /* lm.on … (locmitt.c) */
        if (e->target == M_JAW && e->key >= 100) return rt_debug_value(jb_in(e->lib), e->key - 100);
        if (e->target == M_JAW && e->key == 10) return v_strown(ti_text());   /* jaw.inputText */
        if (e->target == M_JAW && e->key == 11) return v_num(ti_done());     /* jaw.inputDone */
        if (e->target == M_JAW && e->key >= 14 && e->key <= 17) return v_num(pg_view(e->key - 14));   /* (0.10.0a) pj.viewingX · viewingY · pcdX · pcdY */
        if (e->target == M_JAW && e->key == 13) return v_str(jaw_lang());   /* (0.10.0) jaw.Lang */
        if (e->target == M_JAW && e->key == 18) { extern int jb_max_core(void); return v_num(jb_max_core()); }   /* (0.10.1) jaw.maxCore */
        if (e->target == M_JAW && e->key == 12) { extern int gfx_jook_rot(void); return v_num(gfx_jook_rot()); }   /* jook.isColRotEnabled */
        if (e->target == M_JAW) return v_num(jaw_now(e->key));
        if (e->info && e->info->kind == VK_PUBLIC) return v_copy(env_get(PUB, e->name)->v);
        { Env *le = lib_env(e->info->mod); Slot *s = le ? env_own(le, e->name) : NULL; if (!s) RT(e, "라이브러리 변수 '%s' 이(가) 아직 없습니다", e->name); return v_copy(s->v); }
    case N_UN: {
        Value v = chkd(ev(e->a, env), e->a);
        double x = v.k == V_NUM ? v.u.n : NAN; v_free(&v);
        if (e->op == '!') return v_num(x == 0 ? 1 : 0);
        return v_num(e->ty == TY_INT ? i32(-x) : -x);
    }
    case N_BIN: {
        int op = e->op;
        if (e->ty == TY_ANY) {
            Value a = chkd(ev(e->a, env), e->a), b = chkd(ev(e->b, env), e->b), v;
            if (a.k == V_STR || b.k == V_STR) {
                char *x = fmt_val(a, e->a->ty), *y = fmt_val(b, e->b->ty);
                v = v_strown(jb_fmt("%s%s", x, y)); free(x); free(y);
            } else if (a.k != V_NUM || b.k != V_NUM) RT(e, "행렬 · 리스트 항목에는 '+' 를 쓸 수 없습니다 (문자열과 이어 붙이기만 됨)");
            else v = v_num(a.u.n + b.u.n);
            v_free(&a); v_free(&b);
            return chkd(v, e);
        }
        if (op == '&') { double a = evn(e->a, env); if (a == 0) return v_num(0); return v_num(evn(e->b, env) != 0); }
        if (op == '|') { double a = evn(e->a, env); if (a != 0) return v_num(1); return v_num(evn(e->b, env) != 0); }
        if (numTy(e->a->ty) && numTy(e->b->ty) && !e->a->chk && !e->b->chk) { double x = evn(e->a, env), y = evn(e->b, env); return v_num(binNum(e, x, y)); }   /* 숫자끼리: 복사 없이 */
        Value a = chkd(ev(e->a, env), e->a), b = chkd(ev(e->b, env), e->b);
        int isI = e->ty == TY_INT; Value r;
        if (op == '+' && e->ty == TY_STRING) {
            char *x = fmt_val(a, e->a->ty), *y = fmt_val(b, e->b->ty);
            size_t lx = strlen(x), ly = strlen(y); char *s = jb_alloc(lx + ly + 1); memcpy(s, x, lx); memcpy(s + lx, y, ly + 1); free(x); free(y);
            v_free(&a); v_free(&b); return v_strown(s);
        }
        if (op == 'e' || op == 'n') { int q = v_eq(a, b); v_free(&a); v_free(&b); return v_num(op == 'e' ? q : !q); }
        double x = a.k == V_NUM ? a.u.n : NAN, y = b.k == V_NUM ? b.u.n : NAN;
        if (a.k == V_STR && b.k == V_STR && (op == '<' || op == '>' || op == 'l' || op == 'g')) {
            int c = strcmp(a.u.s, b.u.s); v_free(&a); v_free(&b);
            return v_num(op == '<' ? c < 0 : op == '>' ? c > 0 : op == 'l' ? c <= 0 : c >= 0);
        }
        v_free(&a); v_free(&b);
        switch (op) {
        case '+': r = v_num(isI ? i32(x + y) : x + y); break;
        case '-': r = v_num(isI ? i32(x - y) : x - y); break;
        case '*': r = v_num(isI ? (double)(int32_t)((uint32_t)i32(x) * (uint32_t)i32(y)) : x * y); break;
        case '/': if (isI) { if (y == 0) RT(e, "0으로 나눌 수 없습니다"); r = v_num(i32(trunc(x / y))); } else r = v_num(x / y); break;
        case '%': if (y == 0) RT(e, "0으로 나눈 나머지는 구할 수 없습니다"); r = v_num(fmod(x, y)); break;
        case '<': r = v_num(x < y); break; case '>': r = v_num(x > y); break;
        case 'l': r = v_num(x <= y); break; case 'g': r = v_num(x >= y); break;
        default: r = v_num(0);
        }
        return r;
    }
    }
    RT(e, "계산할 수 없는 식입니다");
    return v_num(0);
}

/* ---------- 문장 ---------- */
static void slice(void) {
    if ((++C.ops & 127) != 0) return;
    if (C.sync > 0) {
        if (perf_now() - C.syncStart > 8000) RT(C.syncNode, "값을 돌려주는 함수가 8초 넘게 끝나지 않습니다 (무한 반복?)");
        return;
    }
    if (rt_mono() - C.sliceT > 4) gil_yield();
}
void jbc_slice(void) { slice(); }   /* 컴파일된 함수 (cgen.c) 의 반복 — 8초 감시 */
int rt_frozen_env(Tk *tk, Env *env);
/* ---- 디버거 (--debug · JawBreaker Dev.) — 웹 판의 makeDbg 와 같은 규칙
 *   표준 입력: 시작 전에 "bp <파일> <줄>" … 다음 "go" · 멈춘 뒤 "run" · "over" · "into" · "out" · "stop" · 언제든 "bp" · "unbp" · "clear"
 *   표준 출력: "@@JBDBG pause <파일>\t<줄>" · "@@JBDBG var <이름>\t<형식>\t<값>" (안쪽 환경부터 · 300자) · "@@JBDBG wait" (명령을 기다림)
 *   멈춘 동안은 GIL 을 놓음 (다른 run · 화면은 계속) · 값을 돌려주는 함수 안 (C.sync) 에서는 멈추지 않음 */
typedef struct { const char *file; int line; } Bp;
static Bp *BPS_; static int NBPS_; static int DBG_MODE; static Dc *DBG_DC; static int DBG_DEPTH; static pthread_mutex_t DBG_MU = PTHREAD_MUTEX_INITIALIZER;
static int dbgReadLine(char *b, int n) { if (!fgets(b, n, stdin)) return 0; size_t L = strlen(b); while (L && (b[L - 1] == '\n' || b[L - 1] == '\r')) b[--L] = 0; return 1; }
static void dbgBp(const char *ln, int on) {   /* "bp 파일 줄" — 파일은 프로젝트 기준 (공백 없음 · \ 도 /) */
    char f[512]; int line = 0; if (sscanf(ln, "%511s %d", f, &line) != 2) return;
    for (char *q = f; *q; q++) if (*q == '\\') *q = '/';
    const char *in = jb_in(f);
    for (int i = 0; i < NBPS_; i++) if (BPS_[i].file == in && BPS_[i].line == line) { if (!on) BPS_[i] = BPS_[--NBPS_]; return; }
    if (on) { BPS_ = jb_realloc(BPS_, sizeof(Bp) * (NBPS_ + 1)); BPS_[NBPS_].file = in; BPS_[NBPS_].line = line; NBPS_++; }
}
static int dbgCmd(const char *ln) {   /* 0 = 계속 기다림 · 1 = 이어 감 */
    if (!strncmp(ln, "bp ", 3)) { dbgBp(ln + 3, 1); return 0; }
    if (!strncmp(ln, "unbp ", 5)) { dbgBp(ln + 5, 0); return 0; }
    if (!strcmp(ln, "clear")) { NBPS_ = 0; return 0; }
    if (!strcmp(ln, "go") || !strcmp(ln, "run")) { DBG_MODE = 0; return 1; }
    if (!strcmp(ln, "into")) { DBG_MODE = 1; return 1; }
    if (!strcmp(ln, "over")) { DBG_MODE = 2; return 1; }
    if (!strcmp(ln, "out")) { DBG_MODE = 3; return 1; }
    if (!strcmp(ln, "stop")) { fflush(stdout); _exit(0); }
    return 0;
}
void rt_debug_start(void) {   /* 시작 전: 중단점을 받고 "go" 까지 */
    if (!RT_OPT.debug) return;
    printf("@@JBDBG ready\n"); fflush(stdout);
    char b[1024]; while (dbgReadLine(b, sizeof b)) if (dbgCmd(b)) break;
}
static Dc *dcFind(Env *env) { for (Env *e = env; e; e = e->p) if (e->dc) return e->dc; return NULL; }
static int dbgHit(Node *st, Env *env) {
    if (!st->line || !st->file) return 0;
    for (int i = 0; i < NBPS_; i++) if (BPS_[i].line == st->line && !strcmp(BPS_[i].file, st->file)) return 1;
    if (!DBG_MODE) return 0;
    Dc *dc = dcFind(env); int n = dc ? dc->n : 0;
    if (DBG_MODE == 1) return 1;
    if (DBG_MODE == 2) return dc == DBG_DC && n <= DBG_DEPTH;
    return dc == DBG_DC && n < DBG_DEPTH;
}
static void dbgPause(Node *st, Env *env) {
    /* 1) GIL 을 잡은 채로 알릴 글을 모두 만듦 (변수) 2) GIL 을 놓고 디버그 잠금 (여러 run 이 같이 멈추면 차례로 — GIL 과 잠금이 엇갈려 굳지 않게) 3) 명령을 기다림 */
    size_t cap = 4096, len = 0; char *out = jb_alloc(cap); out[0] = 0;
    #define PUT(...) do { int k_ = snprintf(NULL, 0, __VA_ARGS__); if (len + k_ + 1 > cap) { cap = (len + k_ + 1) * 2; out = jb_realloc(out, cap); } snprintf(out + len, cap - len, __VA_ARGS__); len += k_; } while (0)
    PUT("@@JBDBG pause %s\t%d\n", st->file, st->line);
    const char *seen[512]; int ns = 0;
    for (Env *e = env; e; e = e->p) for (int i = e->n - 1; i >= 0; i--) {
        Slot *sl = e->s[i]; int dup = 0; for (int k = 0; k < ns; k++) if (seen[k] == sl->name) dup = 1;
        if (dup || ns >= 512) continue; seen[ns++] = sl->name;
        char *t = fmt_any(sl->v); size_t L = strlen(t); for (size_t q = 0; q < L; q++) if (t[q] == '\n' || t[q] == '\r' || t[q] == '\t') t[q] = ' ';
        PUT("@@JBDBG var %s\t%s\t%.300s%s\n", sl->name, ty_name(sl->ty), t, L > 300 ? "…" : ""); free(t);
    }
    PUT("@@JBDBG wait\n");
    #undef PUT
    Dc *dc = dcFind(env);
    gil_unlock();
    pthread_mutex_lock(&DBG_MU);
    fputs(out, stdout); fflush(stdout); free(out);
    char b[1024]; int go = 0;
    while (!go && dbgReadLine(b, sizeof b)) go = dbgCmd(b);
    DBG_DC = dc; DBG_DEPTH = dc ? dc->n : 0;
    printf("@@JBDBG resume\n"); fflush(stdout);
    pthread_mutex_unlock(&DBG_MU);
    gil_lock();
}
/* 문장마다 먼저 — 멈춤 (terminateThis) · 일시 정지 · 귀속 오브젝트의 차례 (컴파일된 몸통도 같은 것을 부름 · jbc_gate) */
static inline int seqGate(Env *env) {
    if (env->tk && tk_dead(env->tk)) return S_DEAD;
    if (env->tk && tk_paused(env->tk)) {   /* 팝업 장면 · jaw.freezeRun */
        while (tk_paused(env->tk) && !tk_dead(env->tk)) rt_wait_frame();
        if (tk_dead(env->tk)) return S_DEAD;
    }
    if (RT_PAUSE && C.sync == 0) {   /* 일시 정지 — 다른 run · 화면은 그대로 (GIL 을 놓고 기다림) */
        while (RT_PAUSE && !(env->tk && tk_dead(env->tk))) rt_wait_frame();
        if (env->tk && tk_dead(env->tk)) return S_DEAD;
    }
    if (C.sync == 0 && env_self(env)) { int g = gfx_seq_gate(env); if (g != S_OK) return g; }
    return S_OK;
}
int jbc_gate(void *env) { return seqGate(env); }
void *jbc_take(void *env) { return env_take(env); }
void jbc_give(void *env) { env_give(env); }
double jbc_perf(void) { return perf_now(); }
int seq(NodeList *l, int i, Env *env) {
    if (i == 0 && l->cb) { extern int jbc_body(int k, void *env); return jbc_body(l->cb - 1, env); }   /* 컴파일된 몸통 (cgen.c 2단계) — 함수 포인터가 아닌 직접 부르기 (wasm Asyncify 는 함수 포인터 안에서 멈추지 못함) */
    for (; i < l->n; i++) {
        { int g = seqGate(env); if (g != S_OK) return g; }
        if (RT_OPT.debug && C.sync == 0 && dbgHit(l->v[i], env)) dbgPause(l->v[i], env);   /* 디버거 (--debug 일 때만) */
        int r = exec(l->v[i], env);
        if (r == S_OK && C.sig) { r = C.sig; C.sig = 0; }   /* 식 안에서 부른 값 함수의 sendto · terminateThis · 귀속 해제 (문장 끝에서) */
        if (r == S_GOTO) {
            int g = -1; for (int q = 0; q < l->n; q++) if (l->v[q]->line == C.gotoLine && l->v[q]->file == C.gotoFile) { g = q; break; }
            if (g < 0) return r;
            slice();
            i = g - 1; continue;
        }
        if (r != S_OK) return r;
    }
    return S_OK;
}
/* 블록: var 가 없으면 새 환경 없이 (반복마다 만들고 지우지 않음) — 이 블록에서 새 변수가 생기지 않으므로 같음 */
int block(NodeList *l, Env *env) {
    if (!l->decl) { l->decl = 1; for (int i = 0; i < l->n; i++) if (l->v[i]->k == N_VAR && !l->v[i]->pub) { l->decl = 2; break; } }
    if (l->decl == 1) return seq(l, 0, env);
    Env *b = env_take(env); int r = seq(l, 0, b); env_give(b); return r;
}
static int runIf(Node *s, Env *env) {
    for (;;) {
        int r;
        if (evn(s->expr, env) != 0) r = block(&s->then, env);
        else if (s->hasEls) r = s->elseIf ? exec(s->els.v[0], env) : block(&s->els, env);
        else r = S_OK;
        if ((r == S_BREAK || r == S_CONT) && C.jump == s) { if (r == S_BREAK) return S_OK; slice(); continue; }
        return r;
    }
}
static int runLoop(Node *s, Env *env) {
    double end = -1, cnt = 0, k = 0;
    if (s->ms) end = perf_now() + evn(s->ms, env);
    if (s->a) cnt = floor(evn(s->a, env));   /* loop [for (횟수)] — 처음에 한 번 읽음 · 0 이하 = 돌지 않음 */
    for (;;) {
        if (s->a && k++ >= cnt) return S_OK;
        if (end >= 0 && perf_now() >= end) return S_OK;
        if (s->expr && evn(s->expr, env) == 0) return S_OK;
        int r = block(&s->body, env);
        if ((r == S_BREAK || r == S_CONT) && C.jump == s) { if (r == S_BREAK) return S_OK; r = S_OK; }
        if (r != S_OK) return r;
        slice();
    }
}
int exec(Node *s, Env *env) {
    switch (s->k) {
    case N_USE: case N_LIB: case N_FUNC: case N_TYPE: return S_OK;
    case N_FASSIGN: {   /* (0.10.1) 값.필드 = 식; — 식을 먼저 (식이 변수를 바꿀 수 있음) 그다음 자리를 찾음 */
        Value v = dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->a->hasDims ? s->a->dims : NULL);
        Value *p = ev_ref(s->a, env);
        if (!p) { v_free(&v); RT(s, "값을 넣을 수 있는 변수가 아닙니다"); }
        v_free(p); *p = v; return S_OK;
    }
    case N_VAR:
        if (s->pub) return S_OK;
        if (s->house) {   /* (0.10.2) var house: 같은 이름 · 같은 형식이면 같은 자리를 다시 씀 (값 그대로 · 초기값은 처음 한 번) */
            if (!HOUSE) RT(s, "house 변수 '%s' 을(를) 만들기 전에 jaw.setVarHouse(공유 버퍼); 가 필요합니다", s->name);
            int r = s->ty == TY_MATRIX ? s->dims[0] : 1, c = s->ty == TY_MATRIX ? s->dims[1] : 1, hi = -1;
            for (int i = 0; i < NHV; i++) if (!strcmp(HV[i].name, s->name)) hi = i;
            if (hi >= 0 && (HV[hi].ty != s->ty || HV[hi].r != r || HV[hi].c != c)) RT(s, "집에 이미 '%s' 이(가) 다른 형식으로 있습니다 (%s) — 같은 이름은 같은 형식으로만 씁니다", s->name, ty_name(HV[hi].ty));
            if (hi < 0) {
                int sz = s->ty == TY_INT ? 4 : s->ty == TY_BIT ? 1 : 8 * r * c, off = (HTOP + 7) & ~7;
                if ((size_t)off + sz > HOUSE->n) RT(s, "변수 집이 가득 찼습니다 (%zu 바이트) — jaw.share 의 크기를 늘립니다 ('%s' 에 %d 바이트가 더 필요)", HOUSE->n, s->name, (int)((size_t)off + sz - HOUSE->n));
                HV = jb_realloc(HV, sizeof(HVar) * (NHV + 1)); HV[NHV] = (HVar){jb_in(s->name), s->ty, r, c, off}; hi = NHV++; HTOP = off + sz;
                Value v0 = s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->hasDims ? s->dims : NULL) : dflt(s->ty, s->dims);
                for (int i = 0; i < r * c; i++) hvPut(&HV[hi], i, v0.k == V_MAT ? v0.u.m->d[i] : v0.k == V_NUM ? v0.u.n : 0);
                v_free(&v0);
            }
            Value v = s->ty == TY_MATRIX ? v_mat(r, c) : v_num(0);
            Slot *sl = env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL, v);
            if (sl->house) houseUnreg(sl);
            if (NHR == HRCAP) { HRCAP = HRCAP ? HRCAP * 2 : 16; HR = jb_realloc(HR, sizeof(HReg) * HRCAP); }
            HR[NHR] = (HReg){sl, hi, jb_alloc(sizeof(double) * r * c)}; sl->house = ++NHR;
            for (int i = 0; i < r * c; i++) { double x = hvGet(&HV[hi], i); HR[NHR - 1].sh[i] = x; slotSetNum(sl, i, x); }
            return S_OK;
        }
        if (s->priv) {   /* (0.10.1) var private: 같은 run 에서 이 선언이 다시 실행되면 오류 (반복문 · goTo) */
            Tk *t = env->tk; while (t && !t->runId) t = t->up;
            if (t) { for (int q = 0; q < t->nprivDone; q++) if (t->privDone[q] == s) RT(s, "private 변수 '%s' 은(는) 한 run 에서 한 번만 선언합니다 — 이 줄이 다시 실행되었습니다 (반복문 · goTo 밖으로 옮깁니다)", s->name);
                t->privDone = jb_realloc(t->privDone, sizeof(Node *) * (t->nprivDone + 1)); t->privDone[t->nprivDone++] = s; }
            Slot *sl = env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL, s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->hasDims ? s->dims : NULL) : dflt(s->ty, s->dims));
            if (isRec(s->ty)) fnBind(&sl->v, env);
            sl->priv = 1; return S_OK;
        }
        if (isRec(s->ty)) { Value v = s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, NULL) : dflt(s->ty, s->dims); fnBind(&v, env); env_def(env, s->name, s->ty, NULL, v); return S_OK; }
        env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL, s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->hasDims ? s->dims : NULL) : dflt(s->ty, s->dims));
        return S_OK;
    case N_DSET: {   /* data.이름.setPart(시작, 끝, 값); — 장치에 귀속돼 있으면 먼저 풂 (그 순간의 바이트를 고침) */
        if (s->str) {   /* (0.10.2) setF64 · setI32 · setU8 — 그 자리를 고침 (공유 버퍼면 같이 쓰는 모두가 봄 · 아니면 나눠 쓰는 중일 때 새로 만듦) */
            Slot *sl = slot_of(s->info, s->name, env, s); Data *d = sl->v.u.dt;
            int w = s->str[3] == 'F' ? 8 : s->str[3] == 'I' ? 4 : 1; double ix = dIdx(s->args.v[0], env);
            if (ix < 0 || (ix + 1) * w > (double)d->n) RT(s, "data.%s.%s(%.0f, …): 번호가 범위 밖입니다 (0 ~ %zu)", s->name, s->str, ix, d->n / w ? d->n / w - 1 : 0);
            Value x = chkd(ev(s->args.v[1], env), s->args.v[1]); double xv = x.k == V_NUM ? x.u.n : 0; v_free(&x);
            if (d->rc > 1 && !d->shared) { unsigned char *o = jb_alloc(d->n ? d->n : 1); memcpy(o, d->b, d->n); size_t n = d->n; v_free(&sl->v); sl->v = v_data_own(o, n); d = sl->v.u.dt; }
            size_t o = (size_t)ix * w;
            if (d == HOUSE) house_flush();
            if (w == 8) memcpy(d->b + o, &xv, 8);
            else if (w == 4) { int32_t y = (int32_t)(xv != xv ? 0 : xv > 2147483647.0 ? 2147483647 : xv < -2147483648.0 ? (-2147483647 - 1) : (int64_t)xv); memcpy(d->b + o, &y, 4); }
            else d->b[o] = (unsigned char)((int64_t)xv & 255);
            if (d == HOUSE) house_load();   /* 집 버퍼를 직접 고침: 집 변수에 바로 보이게 */
            return S_OK;
        }
        Value t = ev(s->args.v[2], env), v = to_data(t); v_free(&t);
        Slot *sl = slot_of(s->info, s->name, env, s);
        Data *d = sl->v.u.dt; size_t a, e; dRange(s, env, d->n, &a, &e);
        size_t k = v.u.dt->n, m = a + k + (d->n - e);
        if (d->shared) {   /* 공유 버퍼: 크기 고정 · 같은 자리에 씀 */
            if (d == HOUSE) house_flush();
            if (m != d->n) { v_free(&v); RT(s, "data.%s 은(는) 공유 버퍼 (jaw.share) 라 크기를 바꿀 수 없습니다 — setPart 는 같은 길이로만 씁니다 (%zu 바이트 자리에 %zu 바이트)", s->name, e - a, k); }
            if (k) memcpy(d->b + a, v.u.dt->b, k);
            if (d == HOUSE) house_load();
            v_free(&v); return S_OK;
        }
        if (d->rc == 1 && v.u.dt != d) {   /* 혼자 쓰는 바이트: 그 자리에서 고침 (같은 길이면 복사 없음) */
            if (m > d->n) d->b = jb_realloc(d->b, m);
            if (m != d->n) memmove(d->b + a + k, d->b + e, d->n - e);
            if (k) memcpy(d->b + a, v.u.dt->b, k);
            d->n = m;
        } else {   /* 다른 값과 나눠 쓰는 중: 새로 만듦 */
            unsigned char *o = jb_alloc(m ? m : 1);
            memcpy(o, d->b, a); if (k) memcpy(o + a, v.u.dt->b, k); memcpy(o + a + k, d->b + e, d->n - e);
            v_free(&sl->v); sl->v = v_data_own(o, m);
        }
        v_free(&v); return S_OK;
    }
    case N_ASSIGN: {
        Slot *sl = slot_of(s->info, s->name, env, s);
        {   /* s = s + "글자" (· 숫자 · 다른 변수): 그 자리에 이어 붙임 (매번 통째로 복사하지 않음) — 오른쪽이 부작용 없는 것일 때만 */
            Node *x = s->expr;
            if (x->k == N_BIN && x->op == '+' && x->ty == TY_STRING && !x->chk && x->a->k == N_ID && x->a->name == s->name && x->a->info == s->info && !x->a->chk
                && (x->b->k == N_STR || x->b->k == N_NUM || (x->b->k == N_ID && !x->b->chk)) && sl->ty == TY_STRING && sl->v.k == V_STR) {
                Value b = ev(x->b, env); char *y = fmt_val(b, x->b->ty); v_free(&b);
#ifdef JB_WASM   /* wasm: strlen 이 느려서 길이를 기억 (value.c 의 JB_SLEN_*) · realloc 은 제자리로 못 늘리면 통째로 복사 → 칸을 1.5배씩 */
                extern const char *JB_SLEN_P; extern size_t JB_SLEN_N;
                size_t la = sl->v.u.s == JB_SLEN_P ? JB_SLEN_N : strlen(sl->v.u.s), lb = strlen(y);
                if (la + lb + 1 > malloc_usable_size(sl->v.u.s)) sl->v.u.s = jb_realloc(sl->v.u.s, (la + lb + 1) * 3 / 2 + 16);
                JB_SLEN_P = sl->v.u.s; JB_SLEN_N = la + lb;
#else
                size_t la = strlen(sl->v.u.s), lb = strlen(y);
                sl->v.u.s = jb_realloc(sl->v.u.s, la + lb + 1);
#endif
                memcpy(sl->v.u.s + la, y, lb + 1); free(y);
                return S_OK;
            }
        }
        if (numTy(sl->ty) && numTy(s->expr->ty) && !s->expr->chk && sl->v.k == V_NUM) {   /* 숫자 → 숫자 변수: 값을 만들지 않고 (dco · co 와 같은 변환) */
            double x = evn(s->expr, env);
            sl = slot_of(s->info, s->name, env, s);
            sl->v.u.n = sl->ty == TY_INT ? i32(x) : sl->ty == TY_BIT ? (x != 0) : x; return S_OK;
        }
        int sk; Value v = dco(chkd(ev(s->expr, env), s->expr), sl->ty, sl->dims, &sk);
        if (sk) return S_OK;   /* data 가 이 형식에 맞지 않음 → 그대로 둠 */
        sl = slot_of(s->info, s->name, env, s);
        v_free(&sl->v); sl->v = v; return S_OK;
    }
    case N_EASSIGN: {
        if (s->isList) {
            Value *L = ev_ref(s->a, env); Value tmp; int own = 0;
            if (!L) { tmp = ev(s->a, env); L = &tmp; own = 1; }
            if (s->anyBase && L->k != V_LIST) { char *k = kind_txt(*L); RT(s, "[번호] 는 리스트 · compound 에만 쓸 수 있습니다 (값: %s)", k); }
            if (s->strKey) {   /* c["이름"] = 값; — 있으면 바꾸고 없으면 [이름, 값] 을 덧붙임 */
                char *k = evs(s->b, env); Value v = chkd(ev(s->expr, env), s->expr);
                if (!own) L = ev_ref(s->a, env);
                Value *p = keyOf(L->u.l, k);
                if (p) { v_free(p); *p = v; }
                else { Value pr = v_list(1); list_push(pr.u.l, v_str(k)); list_push(pr.u.l, v); list_push(L->u.l, pr); }
                free(k); if (own) v_free(&tmp); return S_OK;
            }
            double i = chkd(ev(s->b, env), s->b).u.n;
            if (!(i >= 1) || !isfinite(i)) { char *t = fmt_any(v_num(i)); RT(s->b, "리스트 번호는 1 이상이어야 합니다 (받은 값: %s)", t); }
            if (!own) L = ev_ref(s->a, env);
            if (i > L->u.l->n && i > 1e6) { char *t = fmt_any(v_num(i)); RT(s->b, "리스트 번호 %s 이(가) 너무 큽니다 (최대 1000000)", t); }
            while (L->u.l->n < (int)trunc(i)) list_push(L->u.l, v_num(0));
            int k = lix(i, L->u.l, s, 0);
            Value v = chkd(ev(s->expr, env), s->expr);
            if (!own) L = ev_ref(s->a, env);
            if (!L->u.l->comp && (v.k == V_LIST || v.k == V_MAT)) { char *kt = kind_txt(v); RT(s->expr, "리스트에는 숫자나 문자열만 넣을 수 있습니다 (받은 값: %s) — compound 를 쓰세요", kt); }
            if (k >= L->u.l->n) k = L->u.l->n - 1;
            v_free(&L->u.l->items[k]); L->u.l->items[k] = v;
            if (own) v_free(&tmp);
            return S_OK;
        }
        int r = 0, cc = 0; double *d;
        Value *m = NULL;
        if (s->a->k == N_OBJPROP) d = gfx_objmat(s->a, env, &r, &cc);
        else {
            m = ev_ref(s->a, env);
            if (!m) RT(s, "값을 넣을 수 있는 변수가 아닙니다");
            if (s->anyMat && m->k != V_MAT) { char *k = kind_txt(*m); RT(s, "[행, 열] 은 행렬에만 쓸 수 있습니다 (값: %s)", k); }
            d = m->u.m->d; r = m->u.m->r; cc = m->u.m->c;
        }
        double vi = evn(s->b, env), vj = evn(s->c, env);
        double v = chkd(ev(s->expr, env), s->expr).u.n;
        if (s->a->k == N_OBJPROP) d = gfx_objmat(s->a, env, &r, &cc); else { m = ev_ref(s->a, env); d = m->u.m->d; }
        int k = ix(vi, r, "행", s) * cc + ix(vj, cc, "열", s);
        if (d[k] == v) return S_OK;
        double old = d[k]; d[k] = v;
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
            Node *def = s->tdef; Dc *dc = dcOf(env);
            if (dc->n >= 200) RT(s, "함수 호출이 너무 깊습니다 (무한 재귀?)");
            Env *fenv = env_take(s->tmod->isLib ? lib_env(s->tmod->name) : envRoot(env)); fenv->dc = dc; fenv->tk = env->tk;   /* .jb 의 func 는 그 파일 (그 오브젝트) 의 변수 위에서 */
            for (int i = 0; i < def->nparams; i++) env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims, dcoD(chkd(ev(s->args.v[i], env), s->args.v[i]), def->params[i].ty, def->params[i].dims));
            dc->n++;
            r = seq(&def->body, 0, fenv);
            dc->n--;
            if (r == S_RET) { v_free(&C.ret); r = S_OK; }
            if (r == S_GOTO) jb_fail(C.gotoFile, C.gotoAt, "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", C.gotoLine, C.gotoLine);
            env_give(fenv);
        }
        else if (s->target == M_METH) r = methCall(s, env, NULL);
        else if (s->target == M_FNV) r = fnvRun(s, env, NULL);
        else if (s->target == M_BELONG) r = gfx_belong(s, env);
        else if (s->target == M_GLM) r = S_OK;   /* glm.setGL(); 은 검사 때 정함 (P.gl) */
        else r = gfx_call(s, env);
        if (r == S_OK && C.sig) { r = C.sig; C.sig = 0; }   /* 값 함수 안의 sendto · 귀속 해제 */
        return r;
    }
    }
    RT(s, "알 수 없는 문장입니다");
    return S_OK;
}
/* 오브젝트의 메서드 — hero.iceTea(…) · <태그>.iceTea(…) (태그면 그 메서드가 있는 오브젝트마다 · 없는 것은 건너뜀)
 *   그 오브젝트의 귀속 파일 (jaw.extends 부모 포함 · 내 것이 먼저) 의 func 를 그 오브젝트의 변수 · obj. (자기 자신) 위에서 · 인자는 한 번만 계산 */
static int methCall(Node *c, Env *env, Value *out) {
    Node *d0 = c->tdef; int np = c->args.n;
    Value *av = jb_alloc(sizeof(Value) * (np + 1));
    for (int i = 0; i < np; i++) av[i] = chkd(ev(c->args.v[i], env), c->args.v[i]);
    if (out) *out = dflt(d0->retTy, d0->retDims);
    const char **ids = NULL; int n = gfx_method_targets(c, env, &ids), r = S_OK;
    for (int k = 0; k < n; k++) {
        Node *def = NULL; Env *ie = gfx_method_find(ids[k], c->name, &def);
        if (!ie) { if (c->tagCall) continue; RT(c, "오브젝트 '%s' 에 귀속된 파일에 메서드 '%s' 이(가) 없습니다", ids[k], c->name); }
        Dc *dc = dcOf(env); if (dc->n >= 200) RT(c, "함수 호출이 너무 깊습니다 (무한 재귀?)");
        Env *fenv = env_new(ie); fenv->dc = dc; fenv->tk = out ? NULL : env->tk;
        for (int i = 0; i < def->nparams; i++) env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims, dcoD(v_copy(av[i]), def->params[i].ty, def->params[i].dims));
        const char *ps = C.selfNow; C.selfNow = ids[k];
        dc->n++;
        if (out && C.sync++ == 0) { C.syncNode = c; C.syncStart = perf_now(); }
        int rr = seq(&def->body, 0, fenv);
        dc->n--; if (out) C.sync--; C.selfNow = ps;
        if (rr == S_GOTO) jb_fail(C.gotoFile, C.gotoAt, "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", C.gotoLine, C.gotoLine);
        if (rr == S_RET) { if (out) { v_free(out); *out = C.ret; } else v_free(&C.ret); C.ret = v_num(0); rr = S_OK; }
        env_free(fenv);
        if (rr != S_OK) { if (out) { if (rr == S_SEND || rr == S_DEAD) C.sig = rr; } else r = rr; break; }
    }
    for (int i = 0; i < np; i++) v_free(&av[i]);
    free(av); free(ids);
    return r;
}
/* (0.10.1) 함수 형식 변수로 부르기 — 문장 (out = NULL · 기다리는 명령 가능) · 식 (out · 값 함수처럼 기다리지 못함) */
static int fnvRun(Node *c, Env *env, Value *out) {
    Slot *sl = slot_of(c->info, c->name, env, c); int fi = sl->v.k == V_FN ? (int)sl->v.u.n : -1;
    if (fi < 0 || fi >= JB_NFNS) RT(c, "'%s' 에 함수가 들어 있지 않습니다", c->name);
    int n = c->args.n; Value *av = jb_alloc(sizeof(Value) * (n + 1));
    for (int i = 0; i < n; i++) av[i] = chkd(ev(c->args.v[i], env), c->args.v[i]);
    int r = rt_fn_invoke(fi, c, av, n, env, out);
    free(av); return r;
}
/* 함수 값 하나를 부름 — 값은 av (가져감) · 메서드 값은 그 오브젝트 (지금 귀속된 파일의 같은 이름 메서드) 위에서 */
int rt_fn_invoke(int fi, Node *c, Value *av, int n, Env *env, Value *out) {
    fn_retain(fi);   /* (0.10.1) 도는 동안 클로저가 지워지지 않게 (몸통이 그 변수를 바꿔도) */
    FnRef R = JB_FNS[fi]; Node *def = R.def; Dc *dc = dcOf(env); Env *base;
    if (dc->n >= 200) RT(c, "함수 호출이 너무 깊습니다 (무한 재귀?)");
    if (R.obj) {
        gfx_need_obj(c);   /* methCall 과 같은 오류 */
        Node *d2 = NULL; base = gfx_method_find(R.obj, def->name, &d2);
        if (!base) RT(c, "오브젝트 '%s' 에 귀속된 파일에 메서드 '%s' 이(가) 없습니다", R.obj, def->name);
        def = d2;
    } else base = fnEnv(&R, env);
    Env *fenv = env_new(base); fenv->dc = dc; fenv->tk = out ? NULL : env->tk;
    for (int i = 0; i < def->nparams && i < n; i++) env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims, dcoD(av[i], def->params[i].ty, def->params[i].dims));
    const char *prevSelf = C.selfNow; if (R.obj) C.selfNow = R.obj;
    dc->n++;
    if (out && C.sync++ == 0) { C.syncNode = c; C.syncStart = perf_now(); }
    int r = seq(&def->body, 0, fenv);
    dc->n--; if (out) C.sync--; C.selfNow = prevSelf;
    if (r == S_GOTO) jb_fail(C.gotoFile, C.gotoAt, "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", C.gotoLine, C.gotoLine);
    if (out) {
        if (r == S_RET) *out = C.ret;
        else { if (r == S_SEND || r == S_DEAD) C.sig = r; *out = dflt(def->retTy, def->retDims); }
        C.ret = v_num(0); r = S_OK;
        fnBind(out, env);
    } else if (r == S_RET) { v_free(&C.ret); r = S_OK; }
    env_free(fenv);
    fn_release(fi);
    return r;
}
static Value callValue(Node *c, Env *env) {
    Node *def = c->tdef; Dc *dc = dcOf(env);
    if (dc->n >= 200) RT(c, "함수 호출이 너무 깊습니다 (무한 재귀?)");
    if (c->target == M_METH) { Value out; methCall(c, env, &out); return out; }
    if (def->cfn) {   /* 컴파일된 함수 (cgen.c) — 인자 · 깊이 · 8초 감시는 아래와 같게 */
        double sa[16], *a = def->nparams > 16 ? jb_alloc(sizeof(double) * def->nparams) : sa;
        for (int i = 0; i < def->nparams; i++) { Value v = dcoD(chkd(ev(c->args.v[i], env), c->args.v[i]), def->params[i].ty, def->params[i].dims); a[i] = v.k == V_NUM ? v.u.n : 0; v_free(&v); }
        dc->n++;
        if (C.sync++ == 0) { C.syncNode = c; C.syncStart = perf_now(); }
        extern __thread int *JBC_DN; int *pdn = JBC_DN; JBC_DN = &dc->n;
        double r = ((double (*)(const double *))def->cfn)(a);
        JBC_DN = pdn; dc->n--; C.sync--;
        if (a != sa) free(a);
        return v_num(r);
    }
    Env *fenv = env_take(c->tmod->isLib ? lib_env(c->tmod->name) : envRoot(env)); fenv->dc = dc; fenv->tk = NULL;
    for (int i = 0; i < def->nparams; i++) env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims, dcoD(chkd(ev(c->args.v[i], env), c->args.v[i]), def->params[i].ty, def->params[i].dims));
    const char *prevSelf = C.selfNow;
    dc->n++;
    if (C.sync++ == 0) { C.syncNode = c; C.syncStart = perf_now(); }
    int r = seq(&def->body, 0, fenv);
    dc->n--; C.sync--; C.selfNow = prevSelf;
    Value out;
    if (r == S_RET) out = C.ret;
    else {
        if (r == S_GOTO) jb_fail(C.gotoFile, C.gotoAt, "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", C.gotoLine, C.gotoLine);
        if (r == S_SEND || r == S_DEAD) C.sig = r;
        out = dflt(def->retTy, def->retDims);
    }
    C.ret = v_num(0);
    env_give(fenv);
    return out;
}

/* C · C++ · .jbx 에서 JB 함수 부르기 (엔진 1.8 · jdh.h 의 jdh_call) — "라이브러리id.함수" · 인자 JSON 배열 → 돌려준 값 JSON
 *   JB 가 부른 명령 · 값 안에서만 (EXT_NODE · 같은 스레드) · 값 함수처럼 그 안에서는 기다리는 명령을 못 씀 — 에디터의 jbCallJson 과 같은 문구 */
static char *callDup(const char *fn, const char *args) {   /* → malloc 한 JSON · 없는 함수 = NULL */
    if (!EXT_NODE) jdh_error("jdh_call 은 JB 가 부른 명령 · 값 안에서만 쓸 수 있습니다 (JDH_INIT · JDH_FRAME 에서는 안 됨)");
    const char *dot = fn ? strrchr(fn, '.') : NULL; if (!dot || dot == fn) return NULL;
    char lib[256]; snprintf(lib, sizeof lib, "%.*s", (int)(dot - fn), fn);
    Module *m = NULL; for (int i = 0; i < NLIB_ENVS; i++) if (!strcmp(LIB_MODS[i]->name, lib)) m = LIB_MODS[i];
    Node *def = NULL; if (m) for (int i = 0; i < m->nfuncs; i++) if (!strcmp(m->funcs[i]->name, dot + 1)) def = m->funcs[i];
    if (!def) return NULL;
    Value a; int ok = args && *args ? json_parse(args, &a) : (a = v_list(1), 1);
    if (ok <= 0) jdh_error("jdh_call 의 인자는 JSON 배열이어야 합니다 (예: \"[1, \\\"a\\\"]\")");
    if (a.k != V_LIST) { Value l = v_list(1); list_push(l.u.l, a); a = l; }
    Node *at = EXT_NODE;
    if (a.u.l->n != def->nparams) RT(at, "'%s' 은(는) 값 %d개가 필요합니다 (jdh_call 이 넘긴 값: %d개)", fn, def->nparams, a.u.l->n);
    Dc *dc = &dc0; if (dc->n >= 200) RT(at, "함수 호출이 너무 깊습니다 (무한 재귀?)");
    Env *fenv = env_new(lib_env(m->name)); fenv->dc = dc; fenv->tk = NULL;
    for (int i = 0; i < def->nparams; i++) {
        Value x = v_copy(a.u.l->items[i]); int ty = def->params[i].ty;
        int okt = ty == TY_STRING ? x.k == V_STR : (ty == TY_INT || ty == TY_FLOAT || ty == TY_BIT) ? x.k == V_NUM : (ty == TY_LIST || ty == TY_COMPOUND) ? x.k == V_LIST : ty == TY_DATA || ty == TY_ANY;
        if (!okt) { char *j = json_of(x); RT(at, "jdh_call: '%s' 의 %d번째 값 %s 은(는) %s 형식이 아닙니다", fn, i + 1, j, ty_name(ty)); }
        if (x.k == V_LIST) x.u.l->comp = ty == TY_COMPOUND;
        env_def(fenv, def->params[i].name, ty, def->params[i].dims, dcoD(x, ty, def->params[i].dims));
    }
    v_free(&a);
    const char *prevSelf = C.selfNow; const char *pc = EXT_CUR;
    dc->n++;
    if (C.sync++ == 0) { C.syncNode = at; C.syncStart = perf_now(); }
    int r = seq(&def->body, 0, fenv);
    dc->n--; C.sync--; C.selfNow = prevSelf; EXT_CUR = pc; EXT_NODE = at;
    Value res = r == S_RET ? C.ret : dflt(def->retTy, def->retDims); C.ret = v_num(0);
    env_free(fenv);
    char *j = def->retTy ? json_of(res) : jb_strdup("0"); v_free(&res);
    return j;
}
/* ---- (0.10.2) JawHelper: C · 파이썬 파일을 .jb 처럼 실행 (jaw.setup · sendto · setUpJaw · sendJaw) ----
 *   흐름 하나 = 스레드 하나 (run 과 같음 · 전역 잠금 아래) · C 는 JAW_MAIN 함수 · 파이썬은 파일 맨 위부터
 *   sendJaw: 이 흐름은 여기서 끝나고 그 파일로 넘어감 (C 는 setjmp · longjmp · 파이썬은 예외) */
int rt_foreign_kind(const char *p) {
    size_t L = p ? strlen(p) : 0;
    if (L > 3 && !strcmp(p + L - 3, ".py")) return 1;
    if ((L > 2 && !strcmp(p + L - 2, ".c")) || (L > 4 && !strcmp(p + L - 4, ".cpp"))) return 2;
    if (L > 3 && (!strcmp(p + L - 3, ".js") || !strcmp(p + L - 4, ".mjs"))) return 3;   /* (0.10.2) JS (QuickJS · js.c) */
    return 0;
}
static const JdhLib *cflowLib(const char *path) {   /* jdh 가 정한 이름 (src_ + 경로의 영문 · 숫자 밖은 _) */
    char *id = jb_fmt("src_%s", path); for (char *q = id + 4; *q; q++) if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9'))) *q = '_';
    const JdhLib *r = NULL; for (int i = 0; i < JDH_NLIBS; i++) if (!strcmp(JDH_LIBS[i].id, id)) r = &JDH_LIBS[i];
    free(id); return r;
}
#ifndef JB_WASM
#include <setjmp.h>
static __thread jmp_buf *CFLOW_J; static __thread const char *CFLOW_TO;
#endif
static int runForeign(const char *path) {
    for (;;) {
        const char *next = NULL;
        if (rt_foreign_kind(path) == 1) next = py_flow(path);
        else if (rt_foreign_kind(path) == 3) { extern const char *js_flow(const char *); next = js_flow(path); }
        else {
#ifdef JB_WASM
            jb_fail(path, 0, "C 파일을 흐름으로 실행하는 것 (JAW_MAIN) 은 아직 EXE 에서만 됩니다");
#else
            const JdhLib *L = cflowLib(path);
            if (!L || !L->main) jb_fail(path, 0, "C 파일 '%s' 을(를) 실행할 수 없습니다 — JAW_MAIN { } 이 있어야 하고, jdh run (· build) 으로 실행해야 EXE 에 컴파일되어 들어갑니다", path);
            jmp_buf j; jmp_buf *sv = CFLOW_J; CFLOW_J = &j; const char *svc = EXT_CUR;
            if (!setjmp(j)) { EXT_CUR = L->id; L->main(); } else next = CFLOW_TO;
            CFLOW_J = sv; EXT_CUR = svc;
#endif
        }
        if (!next) return S_OK;
        rt_sys("→ sendJaw %s", next);
        if (!rt_foreign_kind(next)) return rt_run_task_here(next);
        path = next;
    }
}
/* C · 파이썬이 준 경로 → 프로젝트 파일 (프로젝트 맨 위 기준 · .jb 는 검사 때 읽어 둔 것만) */
static const char *flowPath(const char *raw, const char *what) {
    char *n = path_resolve(raw ? raw : "", "");
    if (!n || !proj_file(n)) { char sh[200]; snprintf(sh, sizeof sh, "%.180s", raw ? raw : ""); free(n); jb_fail("", 0, "%s: 프로젝트에 '%s' 파일이 없습니다", what, sh); }
    const char *p = proj_file(n)->path; free(n);
    if (!rt_foreign_kind(p)) {
        size_t L = strlen(p); if (L < 3 || strcmp(p + L - 3, ".jb")) jb_fail("", 0, "%s: .jb · .py · .c · .cpp 파일만 실행할 수 있습니다 (%s)", what, p);
        if (!task_by_path(p)) jb_fail("", 0, "%s(\"%s\"): 검사 때 찾지 못한 .jb 파일입니다 — 경로를 따옴표 안의 글자 상수로 적어야 실행 전에 검사됩니다", what, p);
    }
    return p;
}
void jdh_jaw_setup(const char *raw) {
    const char *p = flowPath(raw, "setUpJaw");
    if (rt_alive() >= 4096) jb_fail("", 0, "setUpJaw 으로 동시에 실행 중인 파일이 너무 많습니다");
    rt_sys("⇉ setUpJaw %s", p); rt_setup_task(p);
}
void jdh_jaw_send(const char *raw) {
    const char *p = flowPath(raw, "sendJaw");
#ifndef JB_WASM
    if (!CFLOW_J) jb_fail("", 0, "sendJaw 는 jaw.setup · sendto 로 실행한 C 파일 (JAW_MAIN) 의 흐름 안에서만 씁니다 — JB 가 부른 C 함수 안에서는 못 씀");
    CFLOW_TO = p; longjmp(*CFLOW_J, 1);
#else
    (void)p; jb_fail("", 0, "sendJaw 는 아직 EXE 에서만 됩니다");
#endif
}
/* (0.10.2) 전송 — jaw.transmittToOther("id", 값[, 형식]) · 모든 언어 (JB · C · 파이썬 · JS) 가 같은 우편함 (전역 잠금 안)
 *   내용은 글자로 둠: string = 그대로 · 다른 형식 = JSON · 형식 = "int" · "float" · "bit" · "string" · "matrix[행, 열]" · "list" · "compound"
 *   받기: isTransmitted / jaw.isTmed (bit) = 아직 읽지 않은 것이 있음 · transmittContent / jaw.TmCn = 가장 최근 내용 (형식을 적으면 그 형식으로 · 다르면 오류) · 읽으면 isTmed = 0 */
typedef struct { char *id, *msg, *rd, *ty; int fresh; } TmBox;
static TmBox *TMS; static int NTM, CTM;
static TmBox *tmFind(const char *id, int make) {
    for (int i = 0; i < NTM; i++) if (!strcmp(TMS[i].id, id)) return &TMS[i];
    if (!make) return NULL;
    if (NTM >= 65536) jb_fail("", 0, "transmittToOther: 전송 id 가 너무 많습니다 (65536 개까지)");
    if (NTM == CTM) { CTM = CTM ? CTM * 2 : 16; TMS = realloc(TMS, sizeof *TMS * CTM); }
    TmBox *t = &TMS[NTM++]; t->id = jb_strdup(id); t->msg = NULL; t->rd = NULL; t->ty = NULL; t->fresh = 0; return t;
}
static char *tmTyNorm(const char *ty, const char *who) {   /* 형식 글자를 한 꼴로 ("matrix[2,3]" → "matrix[2, 3]") · 모르는 형식 = 오류 */
    if (!ty || !*ty) return jb_strdup("string");
    static const char *K[] = {"int", "float", "bit", "string", "list", "compound"};
    for (int i = 0; i < 6; i++) if (!strcmp(ty, K[i])) return jb_strdup(K[i]);
    if (!strcmp(ty, "double")) return jb_strdup("float");
    int r, c; if (!strncmp(ty, "matrix[", 7) && sscanf(ty + 7, "%d ,%d", &r, &c) == 2 && r >= 1 && c >= 1 && strchr(ty, ']')) return jb_fmt("matrix[%d, %d]", r, c);
    char sh[60]; snprintf(sh, sizeof sh, "%.50s", ty);
    jb_fail("", 0, "%s: 형식 \"%s\" 은(는) 쓸 수 없습니다 (int · float · bit · string · matrix[행, 열] · list · compound)", who, sh); return NULL;
}
void jdh_jaw_transmit(const char *id, const char *msg, const char *ty) {
    if (!id || !*id) jb_fail("", 0, "transmittToOther: 전송 id 가 비었습니다");
    char *t = tmTyNorm(ty, "transmittToOther"); const char *m = msg ? msg : "";
    if (strcmp(t, "string")) {   /* C · 파이썬 · JS 가 보낸 글자가 그 형식인지 */
        int ok; if (!strcmp(t, "int") || !strcmp(t, "float") || !strcmp(t, "bit")) { char *e; strtod(m, &e); while (*e == ' ') e++; ok = *m && !*e; }
        else { Value v; ok = json_parse(m, &v) > 0; if (ok) { ok = v.k == V_LIST; v_free(&v); } }
        if (!ok) { char sh[60]; snprintf(sh, sizeof sh, "%.50s", m); char *tt = t; jb_fail("", 0, "transmittToOther(\"%s\"): 내용 \"%s\" 은(는) %s 가 아닙니다 (string 이 아니면 JSON 글자로 보냅니다)", id, sh, tt); }
    }
    TmBox *b = tmFind(id, 1); free(b->msg); free(b->ty); b->msg = jb_strdup(m); b->ty = t; b->fresh = 1;
}
int jdh_jaw_tmed(const char *id) { TmBox *t = id ? tmFind(id, 0) : NULL; return t && t->fresh; }
const char *jdh_jaw_tmty(const char *id) { TmBox *t = id ? tmFind(id, 0) : NULL; return t && t->ty ? t->ty : ""; }   /* 온 형식 ("" = 온 적 없음) */
const char *jdh_jaw_tmcn(const char *id, const char *want) {   /* 돌려준 글자는 같은 id 를 다시 읽을 때까지 그대로 · want = 받을 형식 (NULL · "" = 검사 안 함) */
    TmBox *t = id ? tmFind(id, 0) : NULL;
    if (want && *want) {
        char *w = tmTyNorm(want, "transmittContent");
        if (!t) { free(w); jb_fail("", 0, "TmCn(\"%s\"): 아직 온 것이 없습니다 (isTmed 로 먼저 확인)", id ? id : ""); }
        if (strcmp(w, t->ty)) { char sh[160]; snprintf(sh, sizeof sh, "TmCn(\"%.60s\"): %s 로 왔습니다 (%s 로 받으려 함)", id, t->ty, w); free(w); jb_fail("", 0, "%s", sh); }
        free(w);
    }
    if (!t) return "";
    free(t->rd); t->rd = jb_strdup(t->msg ? t->msg : ""); t->fresh = 0; return t->rd;
}
static Value tmDecode(Node *e, const char *ty, const char *txt) {   /* JB 의 jaw.TmCn("id", 형식) → 값 */
    if (!strcmp(ty, "string")) return v_str(txt);
    if (!strcmp(ty, "int") || !strcmp(ty, "float") || !strcmp(ty, "bit")) return v_num(strtod(txt, NULL));
    char *o = jb_obj_pairs(txt); Value v; int ok = json_parse(o ? o : txt, &v) > 0; free(o);
    if (!ok || v.k != V_LIST) RT(e, "TmCn: %s 로 바꿀 수 없는 내용입니다", ty);
    if (!strncmp(ty, "matrix[", 7)) {
        int r = 0, c = 0; sscanf(ty + 7, "%d, %d", &r, &c); Value m = v_mat(r, c); List *L = v.u.l; int bad = 0;
        if (r == 1 && L->n == c && (c == 0 || L->items[0].k == V_NUM)) { for (int j = 0; j < c; j++) { if (L->items[j].k != V_NUM) bad = 1; else m.u.m->d[j] = L->items[j].u.n; } }
        else if (L->n == r) { for (int i = 0; i < r && !bad; i++) { Value row = L->items[i]; if (row.k != V_LIST || row.u.l->n != c) { bad = 1; break; } for (int j = 0; j < c; j++) { if (row.u.l->items[j].k != V_NUM) bad = 1; else m.u.m->d[i * c + j] = row.u.l->items[j].u.n; } } }
        else bad = 1;
        v_free(&v); if (bad) { v_free(&m); RT(e, "TmCn: 내용이 %s 모양이 아닙니다", ty); } return m;
    }
    v.u.l->comp = !strcmp(ty, "compound"); return v;
}
void jdh_jaw_wait(double ms) { if (!(ms >= 0)) ms = 0; rt_sleep_ms(ms); }   /* 차례를 놓고 기다림 (jaw.wait 와 같음 · 집 변수는 놓을 때 · 받을 때 맞춤) */
void *jdh_jaw_var(const char *name, int kind, int rows, int cols) {   /* kind: 1 int · 2 float · 3 bit · 4 matrix */
    static const char *KN[] = {"", "int", "float", "bit", "matrix"};
    int ty, r, c; void *p;
    if (!HOUSE) jb_fail("", 0, "jawVar(\"%s\"): 변수 집이 없습니다 — JB 에서 jaw.setVarHouse(공유 버퍼); 를 먼저 씁니다", name ? name : "");
    if (!name || !house_find(name, &ty, &r, &c, &p)) jb_fail("", 0, "jawVar(\"%s\"): 집에 그 변수가 없습니다 — JB 의 var house … call %s 이 먼저 실행되어야 합니다", name ? name : "", name ? name : "");
    int want = ty == TY_INT ? 1 : ty == TY_FLOAT ? 2 : ty == TY_BIT ? 3 : 4;
    if (kind && kind != want) jb_fail("", 0, "jawVar(\"%s\"): 집의 '%s' 은(는) %s 입니다 (%s 로 가져오려 함)", name, name, ty == TY_MATRIX ? "matrix" : KN[want], kind >= 1 && kind <= 4 ? KN[kind] : "?");
    if (want == 4 && (rows || cols) && (rows != r || cols != c)) jb_fail("", 0, "jawVar(\"%s\"): 집의 '%s' 은(는) matrix[%d, %d] 입니다 (matrix[%d, %d] 로 가져오려 함)", name, name, r, c, rows, cols);
    return p;
}
void *jdh_jaw_house(int bytes, int *n) {   /* 집이 없으면 만듦 (파이썬 · C 가 시작 파일일 때) · 있으면 그것 */
    if (!HOUSE) {
        if (!(bytes >= 1 && bytes <= 1073741824)) jb_fail("", 0, "jawHouse 의 크기는 1 ~ 1073741824 바이트입니다 (받은 값: %d)", bytes);
        Value v = v_data_own(jb_calloc((size_t)bytes), (size_t)bytes); v.u.dt->shared = 1; HOUSE = v.u.dt;
    }
    if (n) *n = (int)HOUSE->n;
    return HOUSE->b;
}
int jdh_call(const char *fn, const char *args, char *out, int n) {
    char *j = callDup(fn, args); if (!j) return -1;
    int L = (int)strlen(j); if (out && n > 0) { int k = L < n - 1 ? L : n - 1; memcpy(out, j, k); out[k] = 0; }
    free(j); return L;
}
/* 파이썬 jb.call (py.c) — 오류가 나도 파이썬 안에서 멈추지 않게 잡아 "e글" 로 돌려줌 · 성공 = "j" + JSON */
typedef struct { int dcn, sync; const char *self, *cur; Node *node; } CallSave;
static CallSave CSV;
static void callSave(void) { CSV.dcn = dc0.n; CSV.sync = C.sync; CSV.self = C.selfNow; CSV.cur = EXT_CUR; CSV.node = EXT_NODE; }
void jdh__save(void);
void jdh__restore(void);
static void callRestore(void) { dc0.n = CSV.dcn; C.sync = CSV.sync; C.selfNow = CSV.self; EXT_CUR = CSV.cur; EXT_NODE = CSV.node; }
void jdh__save(void) { callSave(); }   /* (0.10.2) 파이썬 · JS 의 JawHelper 가 오류를 그 언어의 예외로 바꿀 때 */
void jdh__restore(void) { callRestore(); }
static char *callRes(const char *fn, char *j) {
    if (!j) return jb_fmt("eJB 함수 '%s' 이(가) 없습니다 (Use 한 .jbl 의 '별칭.함수' 꼴로 적습니다)", fn ? fn : "");
    char *r = jb_fmt("j%s", j); free(j); return r;
}
#ifndef JB_WASM
#include <setjmp.h>
extern __thread jmp_buf *JB_CATCH; extern __thread char JB_CATCH_MSG[1024]; extern __thread const char *JB_CATCH_FILE; extern __thread int JB_CATCH_LINE;
#else
extern char JB_CATCH_MSG[1024]; extern const char *JB_CATCH_FILE; extern int JB_CATCH_LINE;
#endif
static char *callErr(void) {
    if (JB_CATCH_FILE && *JB_CATCH_FILE) return jb_fmt("e%s (%s:%d)", JB_CATCH_MSG, JB_CATCH_FILE, JB_CATCH_LINE);
    return jb_fmt("e%s", JB_CATCH_MSG);
}
#ifndef JB_WASM
char *jdh__call_safe(const char *fn, const char *args) {
    callSave(); jmp_buf jb; jmp_buf *prev = JB_CATCH; JB_CATCH = &jb;
    if (setjmp(jb)) { JB_CATCH = prev; callRestore(); return callErr(); }
    char *j = callDup(fn, args); JB_CATCH = prev;
    return callRes(fn, j);
}
#else
int PY_TRY;   /* wasm.c 의 jb_fail: 켜져 있으면 글을 남기고 jbw_throw(4) → jbw.mjs 가 잡아 jbw_py_fail */
__attribute__((export_name("jbw_py_call"))) char *jbw_py_call(const char *fn, const char *args) {
    callSave(); PY_TRY = 1;
    char *j = callDup(fn, args); PY_TRY = 0;
    return callRes(fn, j);
}
__attribute__((export_name("jbw_py_fail"))) char *jbw_py_fail(void) { PY_TRY = 0; callRestore(); return callErr(); }
#endif
/* ---- (0.10.2) JawHelper 의 jawCall — C · 파이썬이 엔진 명령을 바로 ("라이브러리.명령", JSON 인자) ----
 *   "DisPlayer.setObjPos" · 별칭 ("dis.setObjPos" — jawUse("DisPlayer", "dis") 로 정한 것)
 *   인자 형식 (JSON 글자에서): 따옴표 = string · true / false = bit · 점 · e 가 없는 숫자 = int · 있으면 float · 숫자 배열 = matrix[1, n] · 숫자 배열의 배열 = matrix[r, c] · 그 밖 = compound
 *   명령 + 인자 형식마다 한 번만 검사 (JB 코드 조각) 하고 다시 씀 — 값을 돌려주는 명령이면 그 값을 JSON 으로 */
typedef struct { const char *id, *al; } JUse;
static JUse *JUSES; static int NJUSE;
void jdh_jaw_use(const char *id, const char *alias) {
    if (!id || !alias || !*id || !*alias) return;
    for (int i = 0; i < NJUSE; i++) if (!strcmp(JUSES[i].al, alias)) { JUSES[i].id = jb_in(id); return; }
    JUSES = jb_realloc(JUSES, sizeof(JUse) * (NJUSE + 1)); JUSES[NJUSE].id = jb_in(id); JUSES[NJUSE].al = jb_in(alias); NJUSE++;
}
typedef struct { const char *key; Module *m; int val, na; } Snip;
static Snip *SNIPS; static int NSNIP;
static const char *jsSkip(const char *p) {   /* 값 하나 건너뜀 */
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p == '"') { p++; while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; } return *p ? p + 1 : p; }
    if (*p == '[' || *p == '{') { int d = 0; char q = 0; for (; *p; p++) { if (q) { if (*p == '\\' && p[1]) p++; else if (*p == '"') q = 0; continue; } if (*p == '"') q = 1; else if (*p == '[' || *p == '{') d++; else if (*p == ']' || *p == '}') { if (--d == 0) return p + 1; } } return p; }
    while (*p && *p != ',' && *p != ']') p++; return p;
}
static void jsType(const char *a, const char *e, char *o, size_t on) {   /* 값 하나의 JB 형식 */
    while (a < e && (*a == ' ' || *a == '\t' || *a == '\n' || *a == '\r')) a++;
    if (*a == '"') { snprintf(o, on, "string"); return; }
    if (*a == 't' || *a == 'f') { snprintf(o, on, "bit"); return; }
    if (*a == '[') {   /* 숫자만 → 행렬 · 아니면 compound */
        int rows = 0, cols = -1, cur = 0, depth = 0, nested = 0, ok = 1, any = 0;
        for (const char *p = a; p < e && ok; p++) {
            if (*p == '[') { depth++; if (depth == 2) { nested = 1; cur = 0; any = 0; } if (depth > 2) ok = 0; }
            else if (*p == ']') { if (depth == 2) { cur += any; if (cols < 0) cols = cur; else if (cols != cur) ok = 0; rows++; } else if (depth == 1 && !nested) { cur += any; rows = 1; cols = cur; } depth--; }
            else if (*p == ',') { if ((depth == 2) || (depth == 1 && !nested)) { cur += any; any = 0; } }
            else if (*p == '-' || *p == '.' || (*p >= '0' && *p <= '9') || *p == 'e' || *p == 'E' || *p == '+') any = 1;
            else if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') ok = 0;
        }
        if (ok && rows > 0 && cols > 0) snprintf(o, on, "matrix[%d, %d]", rows, cols); else snprintf(o, on, "compound");
        return;
    }
    for (const char *p = a; p < e; p++) if (*p == '.' || *p == 'e' || *p == 'E') { snprintf(o, on, "float"); return; }
    snprintf(o, on, "int");
}
static Snip *snipOf(const char *cmd, const char *args) {
    const char *dot = strchr(cmd, '.');
    if (!dot || dot == cmd) jb_fail("", 0, "jawCall(\"%s\"): \"라이브러리.명령\" 꼴로 적습니다 (예: \"DisPlayer.setObjPos\")", cmd);
    char lib[128]; snprintf(lib, sizeof lib, "%.*s", (int)(dot - cmd), cmd);
    const char *id = lib; for (int i = 0; i < NJUSE; i++) if (!strcmp(JUSES[i].al, lib)) id = JUSES[i].id;
    char *tys = jb_strdup(""), *decl = jb_strdup(""), *call = jb_strdup(""); int na = 0;
    const char *p = args; while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p == '[') { p++;
        for (;;) { while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; if (!*p || *p == ']') break;
            const char *e = jsSkip(p); char ty[48]; jsType(p, e, ty, sizeof ty);
            char *t2 = jb_fmt("%s%s;", tys, ty); free(tys); tys = t2;
            t2 = jb_fmt("%svar %s call __a%d;\n", decl, ty, na); free(decl); decl = t2;
            t2 = jb_fmt("%s%s__a%d", call, na ? ", " : "", na); free(call); call = t2; na++;
            p = e; while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; if (*p == ',') p++; }
    }
    char *key = jb_fmt("%s|%s(%s)", id, dot + 1, tys); free(tys);
    for (int i = 0; i < NSNIP; i++) if (!strcmp(SNIPS[i].key, key)) { free(key); free(decl); free(call); return &SNIPS[i]; }
    Module *m = NULL; int val = 1;
    {   /* 값을 돌려주는 명령인지 먼저 (안 되면 문장으로) */
        char *src = jb_fmt("Use %s call __L;\n%srun{ var compound call __jr = [__L.%s(%s)]; }\n", id, decl, dot + 1, call);
#ifndef JB_WASM
        jmp_buf jb; jmp_buf *prev = JB_CATCH; JB_CATCH = &jb;
        if (!setjmp(jb)) m = jb_snippet(src);
        JB_CATCH = prev;
#endif
        free(src);
    }
    if (!m) { val = 0; char *src = jb_fmt("Use %s call __L;\n%srun{ __L.%s(%s); }\n", id, decl, dot + 1, call); m = jb_snippet(src); free(src); }
    free(decl); free(call);
    SNIPS = jb_realloc(SNIPS, sizeof(Snip) * (NSNIP + 1)); SNIPS[NSNIP] = (Snip){key, m, val, na}; return &SNIPS[NSNIP++];
}
static Value jsToTy(Value v, int ty) {   /* JSON 값 → 그 칸의 형식 (행렬은 리스트에서) */
    if (ty != TY_MATRIX || v.k != V_LIST) return v;
    List *L = v.u.l; int r = L->n, c = 1, nested = r && L->items[0].k == V_LIST;
    if (nested) c = L->items[0].u.l->n; else { c = r; r = 1; }
    Value m = v_mat(r, c);
    for (int i = 0; i < r; i++) for (int j = 0; j < c; j++) {
        Value x = nested ? (L->items[i].k == V_LIST && j < L->items[i].u.l->n ? L->items[i].u.l->items[j] : v_num(0)) : L->items[j];
        m.u.m->d[i * c + j] = x.k == V_NUM ? x.u.n : 0;
    }
    v_free(&v); return m;
}
char *rt_jaw_call(const char *cmd, const char *args) {   /* → JSON (값) 또는 NULL (문장) · 오류는 jb_fail */
    Snip *s = snipOf(cmd ? cmd : "", args && *args ? args : "[]");
    Env *env = env_new(NULL); rt_module_vars(s->m, env);
    if (s->na) {
        Value a; if (json_parse(args, &a) <= 0 || a.k != V_LIST) jb_fail("", 0, "jawCall(\"%s\"): 인자는 JSON 배열입니다 (받은 것: %.60s)", cmd, args);
        for (int i = 0; i < s->na && i < a.u.l->n; i++) {
            char nm[16]; snprintf(nm, sizeof nm, "__a%d", i); Slot *sl = env_get(env, jb_in(nm)); if (!sl) continue;
            Value x = jsToTy(v_copy(a.u.l->items[i]), sl->ty);
            if (sl->ty == TY_BIT && x.k == V_NUM) x.u.n = x.u.n != 0;
            v_free(&sl->v); sl->v = x;
        }
        v_free(&a);
    }
    Node *run = NULL; for (int i = 0; i < s->m->ast.n; i++) if (s->m->ast.v[i]->k == N_RUN) run = s->m->ast.v[i];
    Env *renv = env_new(env); renv->tk = NULL;
    const char *svExt = EXT_CUR; seq(&run->body, 0, renv); EXT_CUR = svExt;
    char *out = NULL;
    if (s->val) { Slot *r = env_get(renv, jb_in("__jr")); if (r && r->v.k == V_LIST && r->v.u.l->n) out = json_of(r->v.u.l->items[0]); }
    env_free(renv); env_free(env);
    return out;
}
int jdh_jaw_cmd(const char *cmd, const char *args, char *out, int n) {   /* C: 오류는 게임 오류 · 돌려준 값 (JSON) 을 out 에 · 길이 (없으면 0) */
    char *j = rt_jaw_call(cmd, args); int L = j ? (int)strlen(j) : 0;
    if (out && n > 0) { snprintf(out, (size_t)n, "%s", j ? j : ""); }
    free(j); return L;
}
#ifndef JB_WASM
char *jdh__jawcall_safe(const char *cmd, const char *args) {   /* 파이썬: 오류를 "e…" 로 */
    callSave(); jmp_buf jb; jmp_buf *prev = JB_CATCH; JB_CATCH = &jb;
    if (setjmp(jb)) { JB_CATCH = prev; callRestore(); return callErr(); }
    char *j = rt_jaw_call(cmd, args); JB_CATCH = prev;
    if (!j) return jb_strdup("n");
    char *r = jb_fmt("j%s", j); free(j); return r;
}
#endif

#ifndef JB_WASM   /* wasm 판은 wasm.c (코루틴) */
/* ---------- 실행 (스레드) ---------- */
static pthread_mutex_t aliveM = PTHREAD_MUTEX_INITIALIZER;
static volatile int alive;
int rt_alive(void) { return alive; }
typedef struct { void (*fn)(void *); void *ud; int now; } Spawn;
static volatile int handoffPending;
static pthread_cond_t handoffC = PTHREAD_COND_INITIALIZER;
static void *spawnMain(void *a) {
    Spawn s = *(Spawn *)a; free(a);
    if (s.now) {   /* 만든 실행에게서 차례를 바로 넘겨받음 */
        pthread_mutex_lock(&Gm); while (!handoffPending) pthread_cond_wait(&handoffC, &Gm); handoffPending = 0; pthread_mutex_unlock(&Gm);
        C.sliceT = rt_mono();
    } else gil_lock();
    memset(&C, 0, sizeof C); C.sliceT = rt_mono();
    {   /* 실행 오류는 이 run 만 끝냄 (main.c 의 jb_fail · RUN_CATCH) */
        extern __thread jmp_buf *RUN_CATCH;
        jmp_buf rj; RUN_CATCH = &rj;
        if (!setjmp(rj)) s.fn(s.ud);
        RUN_CATCH = NULL;
    }
    pthread_mutex_lock(&aliveM); alive--; pthread_mutex_unlock(&aliveM);
    fastAsleep(); actAdd(-1); gil_unlock();
    return NULL;
}
static void spawnT(void (*fn)(void *), void *ud, int now);
void rt_spawn(void (*fn)(void *), void *ud) { spawnT(fn, ud, 0); }
void rt_spawn_now(void (*fn)(void *), void *ud) {
    if (C.sync > 0) { spawnT(fn, ud, 0); return; }
    Ctl save = C;
    spawnT(fn, ud, 1);
    /* 맨 앞에 줄 서서 새 실행이 처음 차례를 넘길 때 이어서 */
    pthread_mutex_lock(&Gm);
    if (!myW.init) { pthread_cond_init(&myW.c, NULL); myW.init = 1; }
    myW.go = 0; myW.next = qh; qh = &myW; if (!qt) qt = &myW; gWaiting++;
    handoffPending = 1; pthread_cond_signal(&handoffC);
    while (!myW.go) pthread_cond_wait(&myW.c, &Gm);
    pthread_mutex_unlock(&Gm);
    C = save; C.sliceT = rt_mono();
}
static void spawnT(void (*fn)(void *), void *ud, int now) {
    Spawn *s = jb_alloc(sizeof *s); s->fn = fn; s->ud = ud; s->now = now;
    pthread_t t; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&at, 32 << 20);
    pthread_mutex_lock(&aliveM); alive++; pthread_mutex_unlock(&aliveM);
    actAdd(1);
    if (pthread_create(&t, &at, spawnMain, s)) { fprintf(stderr, "실행(스레드)을 시작할 수 없습니다\n"); _exit(1); }
    pthread_attr_destroy(&at);
}
#endif
typedef struct { NodeList *body; Env *env; } RunArg;
static void runThread(void *a) {
    RunArg r = *(RunArg *)a; free(a);
    rt_run_body_thread(r.body, r.env);
}
/* run{ } 몸통을 이 스레드에서 끝까지 — sendto 면 그 파일로 넘어감 */
int rt_run_body_thread(NodeList *body, Env *env) {
    int r = seq(body, 0, env);
    if (env && env->tk && env->tk->runId) env->tk->ended = 1;   /* (0.10.1) jaw.runState = 2 */
    if (r == S_SEND) {
        const char *p = C.send;
        rt_sys("→ sendto %s", p);
        rt_sleep_ms(0);
        r = rt_run_task_here(p);
    }
    if (r == S_GOTO) jb_fail(C.gotoFile, C.gotoAt, "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", C.gotoLine, C.gotoLine);
    return r;
}
void rt_module_vars(Module *m, Env *env) {
    if (m->ext) rt_module_vars(m->ext, env);   /* 부모 먼저 · 내가 같은 이름을 다시 선언하면 같은 자리에 내 값 */
    for (int i = 0; i < m->ast.n; i++) if (m->ast.v[i]->k == N_VAR || m->ast.v[i]->k == N_CALL) exec(m->ast.v[i], env);   /* N_CALL = 최상위 jaw.setMaxCore (0.10.1) */
}
static void extThread(void *a) { RunArg r = *(RunArg *)a; free(a); C.selfNow = env_self(r.env); rt_run_body_thread(r.body, r.env); }
static void spawnRun(NodeList *body, Env *env) { RunArg *a = jb_alloc(sizeof *a); a->body = body; a->env = env; rt_spawn_now(runThread, a); }
/* ---- (0.10.1) run 의 id · jaw.breakRun · freezeRun · reviveRun ----
 *   run call 이름 { } = 그 이름 · 이름이 없으면 파일 경로 (프로젝트 기준) + 그 파일에서 몇 번째 run 인지로 만든 고정 16진수 16자리 (xxxx-xxxx-xxxx-xxxx · 실행할 때마다 같음)
 *   run 마다 제 Tk (up = 바깥 파일 · 오브젝트 · deBug 의 Tk) — 같은 id 의 run 이 여럿 (복제한 오브젝트 · setup 을 두 번) 이면 모두 */
typedef struct { const char *id; Tk *tk; Env *env; } RunReg;   /* env = 그 run 의 환경 (귀속은 실행 중에도 바뀜 — dis.BelongObj — 그래서 오브젝트는 그때그때 env_self) */
static RunReg *RUNS; static int NRUNS, CAPRUNS;
const char *rt_run_id(Node *run, Module *m) {
    if (run->name) return run->name;
    if (!run->str) {
        int k = 0; for (int i = 0; i < m->ast.n && m->ast.v[i] != run; i++) if (m->ast.v[i]->k == N_RUN) k++;
        unsigned long long h = 0xcbf29ce484222325ULL;   /* FNV-1a 64 (Lite 와 같은 값) */ const char *f = m->file ? m->file : "";
        for (const unsigned char *q = (const unsigned char *)f; *q; q++) { h ^= *q == '\\' ? '/' : *q; h *= 0x100000001b3ULL; }
        char ks[24]; snprintf(ks, sizeof ks, "#%d", k); for (const unsigned char *q = (const unsigned char *)ks; *q; q++) { h ^= *q; h *= 0x100000001b3ULL; }
        char o[24]; snprintf(o, sizeof o, "%04llx-%04llx-%04llx-%04llx", (h >> 48) & 0xffff, (h >> 32) & 0xffff, (h >> 16) & 0xffff, h & 0xffff);
        run->str = jb_strdup(o);
    }
    return run->str;
}
Env *rt_run_env(Env *parent, Node *run, Module *m) {
    Env *renv = env_new(parent); renv->dc = jb_calloc(sizeof(Dc));
    Tk *t = jb_calloc(sizeof(Tk)); t->up = parent ? parent->tk : NULL; t->runId = jb_in(rt_run_id(run, m)); renv->tk = t;
    int w = 0; for (int i = 0; i < NRUNS; i++) if (!tk_dead(RUNS[i].tk)) RUNS[w++] = RUNS[i]; NRUNS = w;   /* 멈춘 run (제 것 · 바깥 오브젝트 · 파일이 멈춤) 은 목록에서 뺌 */
    if (NRUNS == CAPRUNS) { CAPRUNS = CAPRUNS ? CAPRUNS * 2 : 16; RUNS = jb_realloc(RUNS, sizeof(RunReg) * CAPRUNS); }
    RUNS[NRUNS].id = t->runId; RUNS[NRUNS].tk = t; RUNS[NRUNS].env = renv; NRUNS++;
    return renv;
}
static int runKnown(const char *id) {   /* 프로젝트의 run 중 그 id 가 있는지 (이름 · 자동 id) */
    for (int i = 0; i < P.ntasks; i++) { Module *m = P.tasks[i]; for (int j = 0; j < m->ast.n; j++) if (m->ast.v[j]->k == N_RUN && !strcmp(rt_run_id(m->ast.v[j], m), id)) return 1; }
    return 0;
}
int runDisOk(const char *file) {   /* 그 파일이 DisPlayer · obJector 를 씀 (오브젝트가 있는 코드) — 라이브러리 · 모르면 막지 않음 */
    Module *m = file ? task_by_path(file) : NULL; if (!m) return 1;
    for (int i = 0; i < m->nuses; i++) if (!strcmp(m->uses[i].lib, "DisPlayer") || !strcmp(m->uses[i].lib, "obJector")) return 1;
    return 0;
}
int rt_run_ctl(const char *full, int op) {   /* full = "run" (일반 코드) · "run.오브젝트" (오브젝트 코드 · run id 에는 점이 없으므로 첫 점에서 나눔) */
    char id[160]; snprintf(id, sizeof id, "%s", full); char *dot = strchr(id, '.'); const char *obj = NULL; if (dot) { *dot = 0; obj = dot + 1; }
    int n = 0, st = 2;
    for (int i = 0; i < NRUNS; i++) { Tk *t = RUNS[i].tk; const char *so = env_self(RUNS[i].env); if (strcmp(RUNS[i].id, id) || tk_dead(t) || (obj ? (!so || strcmp(so, obj)) : so != NULL)) continue;
        if (op == 3) { if (!t->ended) { int s = tk_paused(t) ? 1 : 0; if (s < st) st = s; } continue; }   /* 여럿이면 하나라도 돌면 0 · 다 얼었으면 1 */
        if (op == 0) t->dead = 1; else t->paused = op == 1; n++; }
    if (!runKnown(id)) return -1;
    return op == 3 ? st : n;
}
const char *rt_run_self(Env *env) { for (Tk *t = env ? env->tk : NULL; t; t = t->up) if (t->runId) return t->runId; return ""; }
/* 파일 최상위 var 를 만들고 run{ } 들을 차례로 시작 (각 run 은 첫 기다림까지 바로 실행 — 편집기와 같음) */
static int runForeign(const char *path);
int rt_run_task_here(const char *path) {
    if (rt_foreign_kind(path)) return runForeign(path);   /* (0.10.2) .py · .c · .cpp = 그 언어의 흐름 */
    Module *m = task_by_path(path);
    Env *env = env_new(NULL);
    rt_module_vars(m, env);
    for (int i = 0; i < m->ast.n; i++) {
        Node *r = m->ast.v[i]; if (r->k != N_RUN || r->str) continue;   /* (0.10.2) run belongObj = 오브젝트가 생길 때만 */
        Env *renv = rt_run_env(env, r, m); env_add_run(env, renv);
        spawnRun(&r->body, renv);
    }
    return S_OK;
}
/* ---- jaw.deBug: 디버그 항목 (GIL 아래에서만 고침) ---- */
#ifndef JB_WASM
#include <setjmp.h>
extern __thread jmp_buf *JB_CATCH; extern __thread char JB_CATCH_MSG[1024]; extern __thread const char *JB_CATCH_FILE; extern __thread int JB_CATCH_LINE;
#else
extern char JB_CATCH_MSG[1024]; extern const char *JB_CATCH_FILE; extern int JB_CATCH_LINE;
#endif
typedef struct Dbg { const char *id; Tk *tk; int running, on, line; char *msg, *file; struct Dbg *next; } Dbg;
static Dbg *DBGS;
static Dbg *dbgOf(const char *id) { for (Dbg *d = DBGS; d; d = d->next) if (d->id == id) return d; return NULL; }
static void dbgFail(Dbg *d) {   /* 이 스레드에서 난 오류를 항목에 (처음 것만) · 로그에도 */
    if (!d->on) { d->on = 1; d->msg = jb_strdup(JB_CATCH_MSG); d->file = jb_strdup(JB_CATCH_FILE ? JB_CATCH_FILE : ""); d->line = JB_CATCH_LINE; }
    printf("⚠ 디버그 '%s' — %s:%d  %s\n", d->id, JB_CATCH_FILE ? JB_CATCH_FILE : "", JB_CATCH_LINE, JB_CATCH_MSG); fflush(stdout);
}
typedef struct { NodeList *body; Env *env; Dbg *d; } DbgRun;
#ifndef JB_WASM   /* wasm 판은 wasm.c (코루틴) */
static void debugRun(void *a) {   /* deBug 파일의 run{ } 하나 — 오류는 잡아서 항목에 · 멈춤 (termDebug) 은 Tk.dead */
    DbgRun r = *(DbgRun *)a; free(a);
    jmp_buf jb; int sync0 = C.sync; Node *sn0 = C.syncNode;
    JB_CATCH = &jb;
    if (setjmp(jb)) { C.sync = sync0; C.syncNode = sn0; dbgFail(r.d); }
    else rt_run_body_thread(r.body, r.env);
    JB_CATCH = NULL; r.d->running--;
}
typedef struct { const char *path; Dbg *d; } DbgArg;
static void debugThread(void *a) {   /* 파일 최상위 var 를 만들고 (오류도 잡음) run{ } 마다 debugRun */
    DbgArg x = *(DbgArg *)a; free(a);
    Module *m = task_by_path(x.path); Env *env = env_new(NULL); env->tk = x.d->tk;
    jmp_buf jb; JB_CATCH = &jb;
    if (setjmp(jb)) { JB_CATCH = NULL; dbgFail(x.d); x.d->running--; return; }
    rt_module_vars(m, env);
    JB_CATCH = NULL;
    for (int i = 0; i < m->ast.n; i++) {
        Node *rn = m->ast.v[i]; if (rn->k != N_RUN || rn->str) continue;
        Env *renv = rt_run_env(env, rn, m); env_add_run(env, renv);
        DbgRun *ra = jb_alloc(sizeof *ra); ra->body = &rn->body; ra->env = renv; ra->d = x.d; x.d->running++;
        rt_spawn_now(debugRun, ra);
    }
    x.d->running--;
}
#else
void co_catch(void (*fn)(void *), void *ud);   /* wasm.c: 이 코루틴에서 난 오류를 잡음 (fn 이 마무리 · 그 뒤 코루틴 끝) */
static void debugRunCatch(void *a) { DbgRun *r = a; dbgFail(r->d); r->d->running--; free(r); }
static void debugRun(void *a) {
    DbgRun *r = a;
    co_catch(debugRunCatch, r);
    rt_run_body_thread(r->body, r->env);
    co_catch(NULL, NULL); r->d->running--; free(r);
}
typedef struct { const char *path; Dbg *d; } DbgArg;
static void debugThreadCatch(void *a) { DbgArg *x = a; dbgFail(x->d); x->d->running--; free(x); }
static void debugThread(void *a) {
    DbgArg *x = a;
    Module *m = task_by_path(x->path); Env *env = env_new(NULL); env->tk = x->d->tk;
    co_catch(debugThreadCatch, x);
    rt_module_vars(m, env);
    co_catch(NULL, NULL);
    for (int i = 0; i < m->ast.n; i++) {
        Node *rn = m->ast.v[i]; if (rn->k != N_RUN || rn->str) continue;
        Env *renv = rt_run_env(env, rn, m); env_add_run(env, renv);
        DbgRun *ra = jb_alloc(sizeof *ra); ra->body = &rn->body; ra->env = renv; ra->d = x->d; x->d->running++;
        rt_spawn_now(debugRun, ra);
    }
    x->d->running--; free(x);
}
#endif
void rt_debug_task(const char *path, const char *id) {
    Dbg *d = dbgOf(id);
    if (d) { d->tk->dead = 1; d->id = NULL; }   /* 같은 id 로 다시: 앞의 것은 멈추고 새 항목 */
    d = jb_calloc(sizeof *d); d->id = id; d->tk = jb_calloc(sizeof(Tk)); d->running = 1; d->next = DBGS; DBGS = d;
    DbgArg *a = jb_alloc(sizeof *a); a->path = path; a->d = d; rt_spawn(debugThread, a);
}
void rt_debug_term(const char *id) { Dbg *d = dbgOf(id); if (d) { d->tk->dead = 1; d->id = NULL; } }   /* 멈추고 항목을 지움 (돌던 스레드는 다음 문장에서 끝남) */
Value rt_debug_value(const char *id, int k) {   /* id.bugOn · bugMsg · bugLine · bugFile · running (지운 항목 · 없는 항목은 기본값) */
    Dbg *d = dbgOf(id);
    switch (k) {
    case 0: return v_num(d && d->on);
    case 1: return v_str(d && d->msg ? d->msg : "");
    case 2: return v_num(d ? d->line : 0);
    case 3: return v_str(d && d->file ? d->file : "");
    default: return v_num(d && d->running > 0 && !d->tk->dead);
    }
}
typedef struct { const char *path; } SetupArg;
static void setupThread(void *a) { const char *p = ((SetupArg *)a)->path; free(a); rt_run_task_here(p); }
void rt_setup_task(const char *path) { SetupArg *a = jb_alloc(sizeof *a); a->path = path; rt_spawn(setupThread, a); }

/* 조건이 될 때까지 (프레임마다 확인) — S_OK · S_DEAD */
int rt_wait_until(int (*pred)(void *), void *ud, Env *env, int countFrozen) {
    (void)countFrozen;
    while (!pred(ud)) {
        if (env && env->tk && tk_dead(env->tk)) return S_DEAD;
        rt_wait_tick();
    }
    return S_OK;
}

/* ---------- jawbreaker · 리스트 명령 ---------- */
static Out *outs; static int nouts;
static struct { const char *id; Value v; } *jsons; static int njsons;
static const char *outText(const char *path) { for (int i = 0; i < nouts; i++) if (!strcmp(outs[i].path, path)) return outs[i].text; return NULL; }
int rt_file_exists(const char *path) {
    if (outText(path) || proj_file(path)) return 1;
    size_t L = strlen(path);
    for (int i = 0; i < nouts; i++) if (!strncmp(outs[i].path, path, L) && outs[i].path[L] == '/') return 1;
    for (int i = 0; i < P.nfiles; i++) if (!strncmp(P.files[i].path, path, L) && P.files[i].path[L] == '/') return 1;
    return 0;
}
static int jsonPathOk(const char *p) {   /* ^([\p{L}\p{N}_-]+/)*[\p{L}\p{N}_-]+\.json$ */
    size_t L = strlen(p); if (L < 6 || strcmp(p + L - 5, ".json")) return 0;
    const char *seg = p;
    for (const char *q = p; ; q++) {
        if (*q == '/' || q == p + L - 5) {
            if (q == seg) return 0;
            if (q == p + L - 5) break;
            seg = q + 1; continue;
        }
        unsigned char c = (unsigned char)*q;
        if (!(c == '_' || c == '-' || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0x80)) return 0;
    }
    return 1;
}
/* jaw.overWriteFile 로 쓸 수 없는 프로젝트 경로 (코드 · 프로젝트 파일 · 사용자 라이브러리) — 편집기의 noWritePath 와 같음 */
static int noWritePath(const char *p) {
    if (!p || !strncmp(p, "ext/", 4)) return 1;
    const char *x = strrchr(p, '.'); if (!x || strchr(x, '/')) return 0;
    return !strcasecmp(x, ".jb") || !strcasecmp(x, ".jbl") || !strcasecmp(x, ".jbs") || !strcasecmp(x, ".jbx");
}
static int writeOutB(const char *path, const unsigned char *b, size_t n) {   /* 1 = 파일에 씀 */
    int k = -1; for (int i = 0; i < nouts; i++) if (!strcmp(outs[i].path, path)) k = i;
    if (k < 0) { outs = jb_realloc(outs, sizeof(Out) * (nouts + 1)); k = nouts++; outs[k].path = jb_strdup(path); outs[k].text = NULL; }
    free(outs[k].text); outs[k].text = jb_alloc(n + 1); if (n) memcpy(outs[k].text, b, n); outs[k].text[n] = 0; outs[k].len = n;
    char *full = jb_fmt("%s/%s", P.root, path);
    for (char *q = full + strlen(P.root) + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(full, 0755); *q = '/'; }
    FILE *f = fopen(full, "wb"); int ok = 0; if (f) { ok = fwrite(b, 1, n, f) == n; ok &= fclose(f) == 0; }
    free(full); return ok;
}
int jb_write_proj(const char *raw, const char *from, const unsigned char *b, size_t n, char **outPath) {
    char *path = path_resolve(raw, from); if (!path || noWritePath(path)) { free(path); return 0; }
    writeOutB(path, b, n); if (outPath) *outPath = path; else free(path); return 1;
}
static void writeOut(const char *path, const char *text) { writeOutB(path, (const unsigned char *)text, strlen(text)); }
static const Out *outOf(const char *path) { for (int i = 0; i < nouts; i++) if (!strcmp(outs[i].path, path)) return &outs[i]; return NULL; }
/* 난독화 (jaw.exportFile · openFile): xorshift 키 · base64 · 뒤집기 · "JBX1" */
static void keyStream(unsigned char *k, size_t n) { uint32_t x = 0x6A62786Bu; for (size_t i = 0; i < n; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; k[i] = (unsigned char)((x ^ (uint32_t)(i * 131)) & 255); } }
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static char *obf(const char *t) {
    size_t n = strlen(t); unsigned char *k = jb_alloc(n + 1), *b = jb_alloc(n + 1); keyStream(k, n);
    for (size_t i = 0; i < n; i++) b[i] = (unsigned char)t[i] ^ k[i];
    size_t on = 4 * ((n + 2) / 3); char *o = jb_alloc(on + 5); size_t q = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = b[i] << 16 | (i + 1 < n ? b[i+1] << 8 : 0) | (i + 2 < n ? b[i+2] : 0);
        o[q++] = B64[v >> 18 & 63]; o[q++] = B64[v >> 12 & 63]; o[q++] = i + 1 < n ? B64[v >> 6 & 63] : '='; o[q++] = i + 2 < n ? B64[v & 63] : '=';
    }
    char *r = jb_alloc(on + 5); memcpy(r, "JBX1", 4); for (size_t i = 0; i < q; i++) r[4 + i] = o[q - 1 - i]; r[4 + q] = 0;
    free(k); free(b); free(o); return r;
}
static char *deobf(const char *t0) {
    while (*t0 == ' ' || *t0 == '\n' || *t0 == '\r' || *t0 == '\t') t0++;
    if (strncmp(t0, "JBX1", 4)) return jb_strdup(t0);
    char *s = jb_strdup(t0 + 4); size_t L = strlen(s); while (L && (s[L-1] == ' ' || s[L-1] == '\n' || s[L-1] == '\r')) s[--L] = 0;
    for (size_t i = 0; i < L / 2; i++) { char c = s[i]; s[i] = s[L-1-i]; s[L-1-i] = c; }
    unsigned char *b = jb_alloc(L + 1); size_t n = 0; uint32_t acc = 0; int bits = 0;
    for (size_t i = 0; i < L; i++) { const char *p = strchr(B64, s[i]); if (!p || !s[i]) continue; acc = acc << 6 | (uint32_t)(p - B64); bits += 6; if (bits >= 8) { bits -= 8; b[n++] = (unsigned char)(acc >> bits & 255); } }
    unsigned char *k = jb_alloc(n + 1); keyStream(k, n);
    for (size_t i = 0; i < n; i++) b[i] ^= k[i];
    b[n] = 0; free(k); free(s); return (char *)b;
}
static int needAsync(Node *c) {
    if (C.sync > 0) RT(c, "값을 돌려주는 함수 안에서는 기다리는 명령(wait · dis.waitF · moveObj … for · sendto)을 쓸 수 없습니다");
    return 1;
}
int rt_need_async(Node *c) { return needAsync(c); }
static double SLEEP_MIN = 0;
static int doSleep(double ms, Env *env, Node *c) {
    needAsync(c);
    double end = perf_now() + (ms > 0 ? (double)i32(ms) : 0), last = perf_now(); int waited = 0;
    if (ms > 0 && (double)i32(ms) < 0) end = perf_now();
    for (;;) {
        if (env->tk && tk_dead(env->tk)) return S_DEAD;
        double now = perf_now(); if (rt_frozen_env(env->tk, env)) end += now - last; last = now;
        double rem = end - perf_now(); if (rem <= 0 && waited) break;
        double w = rem < 0 ? 0 : rem > 50 ? 50 : rem; if (w < SLEEP_MIN) w = SLEEP_MIN;
        rt_sleep_ms(w); waited = 1;
    }
    C.sliceT = rt_mono();
    return S_OK;
}
int rt_peer_sleep(double ms, Env *env, Node *c) { return doSleep(ms, env, c); }
int jaw_call(Node *c, Env *env) {
    C.selfNow = env_self(env);
    const char *n = c->name;
    if (c->store) { int st = S_OK; if (store_stmt(c, env, &st)) return S_OK; }   /* Use Store call db; */
    if (c->page) { int st = S_OK; if (page_stmt(c, env, &st)) return S_OK; }   /* Use PageJaw call pj; (0.10.0a) */
    if (c->lm) { int st = S_OK; if (lm_stmt(c, env, &st)) return st; RT(c, "Locmitt 에 '%s' 명령어가 없습니다", n); }   /* Use Locmitt call lm; (locmitt.c) */
    if (c->target == M_JAW) {   /* break() · return() 은 아래의 긴 이름 비교를 거치지 않음 (뜻은 아래와 같음) */
        if (!c->jawJump) c->jawJump = !strcmp(n, "break") ? 1 : !strcmp(n, "return") ? 2 : 3;
        if (c->jawJump < 3) {
            if (c->ret) { C.ret = dcoD(chkd(ev(c->args.v[0], env), c->args.v[0]), c->retTy, c->retDims); return S_RET; }
            C.jump = c->jump; return c->jawJump == 1 ? S_BREAK : S_CONT;
        }
    }
    if (c->target == M_JAW && !c->notPeer) { int st; if (peer_stmt(c, env, &st)) return st; c->notPeer = 1; }   /* 밖의 프로그램 (백엔드) */
    if (c->target == M_LIST) {
        Value *L = ev_ref(c->lnode, env);
        if (!strcmp(n, "add")) { Value v = v_own(chkd(ev(c->args.v[0], env), c->args.v[0])); L = ev_ref(c->lnode, env); list_push(L->u.l, v); return S_OK; }
        if (!strcmp(n, "insert")) {
            double i = chkd(ev(c->args.v[0], env), c->args.v[0]).u.n; L = ev_ref(c->lnode, env);
            int k = lix(i, L->u.l, c, 1);
            Value v = v_own(chkd(ev(c->args.v[1], env), c->args.v[1])); L = ev_ref(c->lnode, env);
            list_push(L->u.l, v_num(0)); if (k > L->u.l->n - 1) k = L->u.l->n - 1;
            memmove(&L->u.l->items[k + 1], &L->u.l->items[k], sizeof(Value) * (L->u.l->n - 1 - k)); L->u.l->items[k] = v;
            return S_OK;
        }
        if (!strcmp(n, "remove")) {
            double i = chkd(ev(c->args.v[0], env), c->args.v[0]).u.n; L = ev_ref(c->lnode, env);
            int k = lix(i, L->u.l, c, 0);
            v_free(&L->u.l->items[k]); memmove(&L->u.l->items[k], &L->u.l->items[k + 1], sizeof(Value) * (L->u.l->n - 1 - k)); L->u.l->n--;
            return S_OK;
        }
        if (!strcmp(n, "clear")) { for (int i = 0; i < L->u.l->n; i++) v_free(&L->u.l->items[i]); L->u.l->n = 0; return S_OK; }
        return S_OK;
    }
    if (!strcmp(n, "log") || !strcmp(n, "print")) {
        Value *r = ev_ref(c->args.v[0], env); char *s;
        if (r && !c->args.v[0]->chk) s = fmt_val(*r, c->args.v[0]->ty);
        else { Value v = chkd(ev(c->args.v[0], env), c->args.v[0]); s = fmt_val(v, c->args.v[0]->ty); v_free(&v); }
        if (strchr(s, 0x1d)) { char *t = jb_link_term(s); free(s); s = t; }   /* 링크 [[…]] → 터미널 링크 (OSC 8) + 색 */
        gil_unlock(); fputs(s, stdout); fputc('\n', stdout); fflush(stdout); gil_lock();
        free(s); return S_OK;
    }
    if (!strcmp(n, "setVarHouse")) {   /* (0.10.2) 이 공유 버퍼를 변수 집으로 (한 번만 · 같은 버퍼는 다시 써도 됨) */
        Value v = chkd(ev(c->args.v[0], env), c->args.v[0]);
        if (v.k != V_DATA || !v.u.dt->shared) { v_free(&v); RT(c, "setVarHouse 에는 공유 버퍼 (jaw.share 로 만든 data) 만 넣습니다 — 일반 data 는 자리가 바뀔 수 있어 C · 파이썬과 나눌 수 없습니다"); }
        if (HOUSE && HOUSE != v.u.dt) { v_free(&v); RT(c, "변수 집은 하나만 씁니다 — 이미 다른 공유 버퍼가 집입니다"); }
        if (!HOUSE) { HOUSE = v.u.dt; HOUSE->rc++; }
        v_free(&v); return S_OK;
    }
    if (!strcmp(n, "wait")) { double ms = chkd(ev(c->args.v[0], env), c->args.v[0]).u.n; return doSleep(ms, env, c); }
    if (!strcmp(n, "keyClick") || !strcmp(n, "keyPush") || !strcmp(n, "keyRlse")) {
        char *k = evs(c->args.v[0], env); char kb[64]; key_canon(k, kb, sizeof kb); free(k);
        if (!*kb) RT(c->args.v[0], "키 이름이 비어 있습니다");
        extern void in_virtual_key(const char *k, int mode);
        in_virtual_key(kb, !strcmp(n, "keyClick") ? 0 : !strcmp(n, "keyPush") ? 1 : 2);
        return S_OK;
    }
    if (!strcmp(n, "setJson")) {
        char *id = evs(c->args.v[0], env);
        if (!*id) RT(c->args.v[0], "JSON id 가 비어 있습니다");
        Value v = ev(c->args.v[1], env); const char *iid = jb_in(id); free(id);
        for (int i = 0; i < njsons; i++) if (jsons[i].id == iid) { v_free(&jsons[i].v); jsons[i].v = v; return S_OK; }
        jsons = jb_realloc(jsons, sizeof(*jsons) * (njsons + 1)); jsons[njsons].id = iid; jsons[njsons].v = v; njsons++;
        return S_OK;
    }
    if (!strcmp(n, "genJson")) {
        char *raw = evs(c->args.v[0], env), *id = evs(c->args.v[1], env), *path = path_resolve(raw, c->file);
        if (!path || !jsonPathOk(path)) RT(c->args.v[0], "genJson 의 경로는 이름.json 형태여야 합니다 (폴더/이름.json 가능 · 받은 값: \"%s\")", raw);
        const char *iid = jb_in(id); int k = -1; for (int i = 0; i < njsons; i++) if (jsons[i].id == iid) k = i;
        if (k < 0) RT(c->args.v[1], "JSON '%s' 이(가) 없습니다 (먼저 jaw.setJson(\"%s\", 값);)", id, id);
        char *txt = json_of(jsons[k].v); writeOut(path, txt); free(txt);
        rt_sys("💾 %s ← JSON '%s'", path, id);
        free(raw); free(id); free(path); return S_OK;
    }
    if (!strcmp(n, "exportFile")) {
        char *raw = evs(c->args.v[0], env), *name = evs(c->args.v[1], env), *path = path_resolve(raw, c->file);
        if (!*name) { free(name); name = jb_strdup("file.jbx"); }
        if (!path || !jsonPathOk(path)) RT(c->args.v[0], "exportFile 의 경로는 이름.json 형태여야 합니다 (받은 값: \"%s\")", raw);
        const char *txt = outText(path); if (!txt) txt = proj_text(path);
        if (!txt) RT(c->args.v[0], "프로젝트에 '%s' 파일이 없습니다", path);
        char *o = obf(txt);
        const char *b = strrchr(name, '/'); b = b ? b + 1 : name;   /* 내려받기 = 지금 폴더에 그 이름으로 */
#ifndef JB_WASM
        /* 저장 창 (취소하면 저장 안 함 · 리눅스에서 고르기 창이 없으면 지금 폴더에 그 이름으로) */
        char sp[4096]; gil_unlock(); int picked = jb_win_pick(1, b, sp, sizeof sp); gil_lock();
        if (!picked) { rt_sys("📤 %s 저장 취소", b); free(o); free(raw); free(name); free(path); return S_OK; }
        if (picked > 0) b = sp;
#endif
        FILE *f = fopen(b, "wb"); if (f) { fputs(o, f); fclose(f); }
        rt_sys("📤 %s → %s (난독화)", path, b);
        free(o); free(raw); free(name); free(path); return S_OK;
    }
    if (!strcmp(n, "copyFileData")) {   /* jaw.copyFileData("경로") as ("data 변수") — 프로젝트 파일의 바이트 (이번 실행에서 쓴 것도) */
        char *raw = evs(c->args.v[0], env); Value d;
        {
            char *path = path_resolve(raw, c->file); int ok = path && !jbxPath(path);
            const Out *o = ok ? outOf(path) : NULL; size_t n = 0; const unsigned char *b = NULL;
            if (o) d = v_data((const unsigned char *)o->text, o->len);
            else if (ok && (b = proj_bytes(path, &n))) d = v_data(b, n);
            else RT(c->args.v[0], "프로젝트에 '%s' 파일이 없습니다", path ? path : raw);
            free(path);
        }
        Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = d;
        free(raw); return S_OK;
    }
    if (!strcmp(n, "overWriteFile")) {   /* jaw.overWriteFile(값, "경로") — 값의 바이트로 덮어씀 (genJson 과 같은 곳) */
        Value t = ev(c->args.v[0], env), v = to_data(t); v_free(&t); char *raw = evs(c->args.v[1], env);
        char *path = path_resolve(raw, c->file);
        if (noWritePath(path))
            RT(c->args.v[1], "overWriteFile 로 쓸 수 없는 경로입니다 — 코드 (.jb · .jbl) · project.jbs · 라이브러리 (.jbx) 는 안 됨 (받은 값: \"%s\")", raw);
        writeOutB(path, v.u.dt->b, v.u.dt->n);
        rt_sys("💾 %s ← %zu B", path, v.u.dt->n);
        v_free(&v); free(raw); free(path); return S_OK;
    }
    if (!strcmp(n, "openFile")) {
        char *raw = evs(c->args.v[0], env), *path = path_resolve(raw, c->file);
        if (!path || !jsonPathOk(path)) RT(c->args.v[0], "openFile 의 경로는 이름.json 형태여야 합니다 (받은 값: \"%s\")", raw);
        needAsync(c);
        /* 파일 고르기: 터미널에서 경로를 입력 (없으면 취소) — 환경 변수 JB_OPEN_FILE 이 있으면 그 파일 */
        char line[4096] = "";
        const char *envp = getenv("JB_OPEN_FILE");
        gil_unlock();
        if (envp) snprintf(line, sizeof line, "%s", envp);
#ifdef _WIN32
        else if (!jb_win_pick(0, NULL, line, sizeof line)) line[0] = 0;   /* Windows: 열기 창 */
#elif !defined(JB_WASM)
        else { int pk = jb_win_pick(0, NULL, line, sizeof line);   /* 리눅스: 포털 · zenity · kdialog — 없으면 터미널에서 경로 입력 */
            if (pk == 0) line[0] = 0;
            else if (pk < 0) { line[0] = 0; if (isatty(0)) { fprintf(stderr, "📥 jaw.openFile(\"%s\") — 열 파일 경로 (빈 줄 = 취소): ", path); fflush(stderr); if (!fgets(line, sizeof line, stdin)) line[0] = 0; } } }
#else
        else if (isatty(0)) { fprintf(stderr, "📥 jaw.openFile(\"%s\") — 열 파일 경로 (빈 줄 = 취소): ", path); fflush(stderr); if (!fgets(line, sizeof line, stdin)) line[0] = 0; }
#endif
        gil_lock();
        size_t L = strlen(line); while (L && (line[L-1] == '\n' || line[L-1] == '\r')) line[--L] = 0;
        if (*line) {
            FILE *f = fopen(line, "rb");
            if (f) {
                fseek(f, 0, SEEK_END); long fl = ftell(f); fseek(f, 0, SEEK_SET);
                char *b = jb_alloc(fl + 1); size_t rr = fread(b, 1, fl, f); b[rr] = 0; fclose(f);
                char *t = deobf(b); Value tmp; int ok = json_parse(t, &tmp);
                if (ok == 1) { v_free(&tmp); writeOut(path, t); rt_sys("📥 %s → %s", line, path); }
                else if (ok == -1) { writeOut(path, t); rt_sys("📥 %s → %s", line, path); }
                else rt_sys("📥 %s: 읽을 수 없는 파일 (JSON 이 아님)", line);
                free(t); free(b);
            }
        }
        free(raw); free(path); return S_OK;
    }
    if (!strcmp(n, "loadJson")) {
        char *raw = evs(c->args.v[0], env), *path = path_resolve(raw, c->file);
        if (!path || !jsonPathOk(path)) RT(c->args.v[0], "loadJson 의 경로는 이름.json 형태여야 합니다 (받은 값: \"%s\")", raw);
        const char *txt = outText(path); if (!txt) txt = proj_text(path);
        if (!txt) RT(c->args.v[0], "프로젝트에 '%s' 파일이 없습니다", path);
        Value v; int ok = json_parse(txt, &v);
        if (ok == 0) RT(c->args.v[0], "'%s' 은(는) 올바른 JSON 이 아닙니다", path);
        if (ok < 0) RT(c->args.v[0], "'%s' 에 { } (객체)가 있습니다 — loadJson 은 [ ] · 숫자 · 문자열 · true/false · null 만 읽습니다", path);
        if (v.k != V_LIST) { Value l = v_list(1); list_push(l.u.l, v); v = l; }
        Slot *sl = slot_of(c->jinfo, c->jname, env, c);
        v_free(&sl->v); sl->v = v;
        rt_sys("📂 %s → %s", path, c->jname);
        free(raw); free(path); return S_OK;
    }
    if (!strcmp(n, "terminate")) { fflush(stdout); au_stop_all(); _exit(0); }
    if (!strcmp(n, "collectGarbage")) { RT_GC_REQ = 1; return S_OK; }   /* 다음 그리기 직전에 정리 (그리는 스레드에서 · 텍스쳐는 그 스레드만 지울 수 있음) */
    if (!strcmp(n, "terminateThis")) return S_DEAD;   /* 이 run{ } 하나만 끝 (0.9.3b · 함수 안이면 C.sig 로 run 까지 올라감 · 다른 run · 화면은 계속) */
    if (!strcmp(n, "sendto")) { C.send = c->taskPath; return S_SEND; }
    if (!strcmp(n, "goTo")) { C.gotoLine = i32(evn(c->args.v[0], env)); C.gotoFile = c->file; C.gotoAt = c->line; return S_GOTO; }
    if (!strcmp(n, "label")) return S_OK;
    if (!strcmp(n, "break") || !strcmp(n, "return")) {
        if (c->ret) { C.ret = dcoD(chkd(ev(c->args.v[0], env), c->args.v[0]), c->retTy, c->retDims); return S_RET; }
        C.jump = c->jump; return !strcmp(n, "break") ? S_BREAK : S_CONT;
    }
    if (!strcmp(n, "textInput")) { ti_enable(evn(c->args.v[0], env) != 0); return S_OK; }   /* jaw.textInput(1); — 글자 입력 켜기 (휴대폰 = 화면 키보드) */
    if (!strcmp(n, "setInput")) { char *t = evs(c->args.v[0], env); ti_set(t); free(t); return S_OK; }   /* jaw.setInput("글자"); — 입력 줄을 바꿈 · inputDone 을 0 으로 */
    if (!strcmp(n, "copyText")) {   /* jaw.copyText("글자"); — 클립보드에 (clip.c · 못 넣어도 멈추지 않음) */
        char *t = evs(c->args.v[0], env); extern int jb_clip_set(const char *s); jb_clip_set(t); free(t); return S_OK;
    }
    if (!strcmp(n, "pasteText")) {   /* jaw.pasteText() as ("s"); — 클립보드의 글자 (없거나 못 읽으면 "" · HTML 은 브라우저가 허락을 물음) */
        rt_need_async(c);
        extern char *jb_clip_get(Env *env, Node *c, int *st); int st = S_OK; char *t = jb_clip_get(env, c, &st);
        if (st != S_OK) { free(t); return st; }
        Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = v_strown(t); return S_OK;
    }
    if (!strcmp(n, "__runCore") || !strcmp(n, "__runCores")) {   /* (0.10.1) run setCore(n){ } · run setMultiCore([…]){ } — 이 run 의 스레드를 그 코어에 묶음 (0 부터 · PC 코어 밖 = 로그 + 자동) */
        Value v = ev(c->args.v[0], env); int want[256], nw = 0, bad = 0, autoAll = 0, one = n[8] == 'e' && n[9] == 0;   /* "__runCore" · setMultiCore 목록에 -1 = 자동 배정 */
        int nc = jb_core_count();
        #define CORE_ADD(x) do { double q_ = (x); if (isfinite(q_) && q_ >= 0 && q_ < nc && q_ == floor(q_)) { if (nw < 256) want[nw++] = (int)q_; } else bad++; } while (0)
        if (v.k == V_NUM) CORE_ADD(v.u.n);
        else if (v.k == V_MAT) for (int i = 0; i < v.u.m->r * v.u.m->c; i++) { if (v.u.m->d[i] == -1) autoAll = 1; else CORE_ADD(v.u.m->d[i]); }
        else if (v.k == V_LIST) for (int i = 0; i < v.u.l->n; i++) { if (v.u.l->items[i].k == V_NUM && v.u.l->items[i].u.n == -1) autoAll = 1; else if (v.u.l->items[i].k == V_NUM) CORE_ADD(v.u.l->items[i].u.n); else bad++; }
        else bad++;
        #undef CORE_ADD
        v_free(&v);
        if (autoAll) { jb_pin_thread(NULL, 0); return S_OK; }   /* 목록에 -1 → 이 run 은 자동 (다른 번호 · 잘못된 번호는 보지 않음) */
        if (bad) { printf("⚠ %s:%d  %s — PC 코어는 0 ~ %d 입니다 · %s\n", c->file ? c->file : "", c->line, one ? "setCore 의 코어 번호가 PC 코어 밖입니다" : "setMultiCore 의 코어 번호 중 PC 코어 밖 (또는 숫자가 아닌) 것을 뺐습니다", nc - 1, nw ? "남은 코어에 묶습니다" : "자동 배정합니다"); fflush(stdout); }
        jb_pin_thread(want, nw); return S_OK;
    }
    if (!strcmp(n, "__runVCore")) {   /* (0.10.1) run setVirtualCore(k){ } — 이 run 은 jaw.setCoreShare 의 k 번 몫으로 차례를 받음 (몫 밖의 번호 = 로그 + 등록 안 함) */
        double f = evn(c->args.v[0], env);
#ifndef JB_WASM
        extern void rt_vcore_set(int); extern int rt_core_share_n(void); int nv = rt_core_share_n();
        if (!isfinite(f) || f < 0 || f != floor(f) || (nv && f >= nv) || f >= 64) { printf("⚠ %s:%d  setVirtualCore 의 번호가 jaw.setCoreShare 의 몫 밖입니다 (0 ~ %d) · 이 run 은 등록하지 않습니다 (남는 몫)\n", c->file ? c->file : "", c->line, (nv ? nv : 64) - 1); fflush(stdout); rt_vcore_set(-1); }
        else rt_vcore_set((int)f);
#else
        (void)f;
#endif
        return S_OK;
    }
    if (!strcmp(n, "setCoreShare")) {   /* (0.10.1) jaw.setCoreShare([70, 20, 10]); — 가상 코어 0, 1, 2 … 의 몫 (합 100 기준 · 남으면 등록 안 한 run 몫) · [] = 자동 */
        Value v = ev(c->args.v[0], env); double sh[64]; int ns = 0, bad = 0;
        if (v.k == V_NUM) { if (ns < 64) sh[ns++] = v.u.n; }
        else if (v.k == V_MAT) for (int i = 0; i < v.u.m->r * v.u.m->c && ns < 64; i++) sh[ns++] = v.u.m->d[i];
        else if (v.k == V_LIST) for (int i = 0; i < v.u.l->n && ns < 64; i++) { if (v.u.l->items[i].k == V_NUM) sh[ns++] = v.u.l->items[i].u.n; else bad = 1; }
        else bad = 1;
        v_free(&v);
        for (int i = 0; i < ns; i++) if (!isfinite(sh[i]) || sh[i] < 0) bad = 1;
        if (bad) RT(c->args.v[0], "코어 몫은 0 이상 숫자의 목록입니다 (예: [70, 20, 10] · 빈 목록 = 자동)");
#ifndef JB_WASM
        extern void rt_core_share(const double *, int); rt_core_share(sh, ns);
#endif
        return S_OK;
    }
    if (!strcmp(n, "setMaxCore")) {   /* (0.10.1) jaw.setMaxCore(n); — 엔진이 나눠 쓰는 코어 수 (본 스레드 포함) · 0 = 자동 · PC 코어보다 크면 PC 코어 수 */
        double f = evn(c->args.v[0], env); extern void jb_set_max_core(int);
        if (!isfinite(f) || f < 0) RT(c->args.v[0], "코어 수는 0 (자동) 이상입니다 (받은 값: %g)", f);
        jb_set_max_core(f > 4096 ? 4096 : (int)f); return S_OK;
    }
    if (!strcmp(n, "setFps")) {   /* (0.10.1) jaw.setFps(n); — 초당 프레임 (1 ~ 1000 · 기본 60) · 모니터 주사율보다 높이면 주사율까지 (vsync) */
        double f = evn(c->args.v[0], env);
        if (!isfinite(f) || f < 1 || f > 1000) RT(c->args.v[0], "초당 프레임은 1 ~ 1000 입니다 (받은 값: %g)", f);
        RT_FPS = f; return S_OK;
    }
    if (!strcmp(n, "timeSetUtc")) {   /* jaw.timeSetUtc(시간); — 그 뒤의 jaw.now… 를 UTC+시간 으로 (예: 9 = 한국 · 5.5 = 인도) */
        extern void jaw_time_set_utc(double h);
        double h = evn(c->args.v[0], env);
        if (!isfinite(h) || h < -14 || h > 14) RT(c->args.v[0], "시차는 -14 ~ 14 시간입니다 (받은 값: %g)", h);
        jaw_time_set_utc(h); return S_OK;
    }
    if (!strcmp(n, "throw")) { char *m = evs(c->args.v[0], env); RT(c, "%s", m); }   /* throw("메시지"); — 일부러 오류 (deBug 로 띄운 파일이면 그 항목에 남음) */
    if (!strcmp(n, "deBug")) {   /* jaw.deBug("파일.jb") save as ("id"); — setup 처럼 띄우되 오류가 나도 전체를 멈추지 않고 id 에 남김 */
        if (rt_alive() >= 4096) RT(c, "setup 으로 동시에 실행 중인 파일이 너무 많습니다");
        rt_sys("⇉ deBug %s (%s)", c->taskPath, c->saveAs->str);
        rt_debug_task(c->taskPath, jb_in(c->saveAs->str));
        return S_OK;
    }
    if (!strcmp(n, "transmittToOther")) {   /* (0.10.2) jaw.transmittToOther("id", "내용"); — C · 파이썬 · JS · 다른 JB 파일이 isTmed · TmCn 으로 받음 */
        char *id = evs(c->args.v[0], env);
        if (!*id) { free(id); RT(c, "transmittToOther: 전송 id 가 비었습니다"); }
        const char *ty = c->args.n == 3 ? c->args.v[2]->str : "string"; char *m;
        if (!strcmp(ty, "string")) m = evs(c->args.v[1], env); else { Value v = ev(c->args.v[1], env); m = json_of(v); v_free(&v); }
        jdh_jaw_transmit(id, m, ty); free(id); free(m); return S_OK;
    }
    if (!strcmp(n, "breakRun") || !strcmp(n, "freezeRun") || !strcmp(n, "reviveRun")) {   /* (0.10.1) jaw.breakRun("id") 멈춤 · freezeRun 얼림 · reviveRun 되살림 (얼린 것만 · 멈춘 run 은 되살리지 않음) */
        char *id = evs(c->args.v[0], env);
        if (strchr(id, '.') && !runDisOk(c->file)) { free(id); RT(c, "%s: \"run.오브젝트\" 꼴은 Use DisPlayer (또는 obJector) 가 있는 파일에서만 씁니다", n); }
        int r = rt_run_ctl(id, n[0] == 'b' ? 0 : n[0] == 'f' ? 1 : 2);
        if (r < 0) { char sh[80]; snprintf(sh, sizeof sh, "%.70s", id); free(id); RT(c, "%s: \"%s\" 라는 id 의 run 이 없습니다 (run call 이름 { } 또는 jaw.runId())", n, sh); }
        free(id); return S_OK;
    }
    if (!strcmp(n, "termDebug")) { char *id = evs(c->args.v[0], env); rt_debug_term(jb_in(id)); free(id); return S_OK; }
    if (!strcmp(n, "extends")) {   /* jaw.extends("부모.jb"); — run{ } 맨 위 · 부모 파일의 run{ } 들도 이 파일 (이 오브젝트) 의 변수 위에서 시작 (변수 · 함수는 검사 · 시작 때 이미 물려받음) */
        Module *pm = task_by_path(c->taskPath); Env *root = envRoot(env);
        for (int i = 0; i < pm->ast.n; i++) {
            Node *rn = pm->ast.v[i]; if (rn->k != N_RUN || rn->str) continue;
            Env *renv = rt_run_env(root, rn, pm); env_add_run(root, renv);
            RunArg *a = jb_alloc(sizeof *a); a->body = &rn->body; a->env = renv; rt_spawn_now(extThread, a);
        }
        return S_OK;
    }
    if (!strcmp(n, "setup")) {
        if (rt_alive() >= 4096) RT(c, "setup 으로 동시에 실행 중인 파일이 너무 많습니다");
        rt_sys("⇉ setup %s", c->taskPath);
        rt_setup_task(c->taskPath);
        return S_OK;
    }
    return S_OK;
}

/* ---------- 시작 ---------- */
static void mainTask(void *ud) { (void)ud; rt_run_task_here(P.main); }
#ifndef JB_WASM
int emu_repaint(void);
void jb_run(void) {
#ifndef JB_WASM
    rt_vcore_set(-2);   /* (0.10.1) 본 루프 (그리기 · 틱) = 엔진 — 코어 몫과 상관없이 늘 먼저 */
#endif
    rt_debug_start();
    { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); RT_T0 = t.tv_sec * 1000.0 + t.tv_nsec / 1e6; gBase = mBase = gFrozen = 0; }   /* (0.9.6b) 게임 시계 기준도 0 으로 (emu_init 의 빨리 감기 · 배속이 RT_T0 전에 기준을 잡아 시계가 음수로 굳던 것) */
    srand((unsigned)time(NULL));
    gil_lock();
    memset(&C, 0, sizeof C);
    PUB = env_new(NULL);
    for (int i = 0; i < P.npublics; i++) env_def(PUB, P.publics[i]->name, P.publics[i]->ty, P.publics[i]->hasDims ? P.publics[i]->dims : NULL, dflt(P.publics[i]->ty, P.publics[i]->dims));
    NLIB_ENVS = P.nlibs; LIB_ENVS = jb_calloc(sizeof(Env*) * (P.nlibs + 1)); LIB_MODS = jb_calloc(sizeof(Module*) * (P.nlibs + 1));
    for (int i = 0; i < P.nlibs; i++) {
        Module *m = P.libs[i]; LIB_MODS[i] = m;
        LIB_ENVS[i] = env_new(m->parentId ? lib_env(m->parentId) : NULL);
    }
    gfx_init();
    ext_init_all();
    for (int i = 0; i < P.nlibs; i++) for (int q = 0; q < P.libs[i]->ast.n; q++) if (P.libs[i]->ast.v[q]->k == N_VAR) exec(P.libs[i]->ast.v[q], LIB_ENVS[i]);
    rt_spawn(mainTask, NULL);
    /* 메인 스레드: 입력 · 내부 틱 (250 tps) · 화면 (60 fps) */
    double last = perf_now(), nextFrame = perf_now();
    int flr = getenv("JDH_FRAMELOG") && *getenv("JDH_FRAMELOG"); double fq;
    if (getenv("JDH_DRAWPRIO")) jb_thread_prio(1);   /* (0.10.1) 그리는 (주) 스레드를 높이는 것은 JDH_DRAWPRIO=1 일 때만 — 화면이 vsync 로 기다리지 않으면 (CI · 헤드리스 · 코어 2 개) 스크립트 · 물리 스레드를 굶겨 시간이 크게 튀고 물체가 땅을 뚫음 · 뒤 일 (지형 굽기 · 일꾼) 을 낮추는 것은 그대로 */   /* (0.10.1) JDH_FRAMELOG: 그리기 밖 시간 나눔 → RT_FLR */
    /* JDH_FRAME_STATS=1: 2 초마다 프레임 수 · 틱 · 그리기 (GIL 안) · 내보내기 평균 ms 를 stderr 로 (성능 재기용) */
    int fst = getenv("JDH_FRAME_STATS") != NULL; double fsT = perf_now(), fsTick = 0, fsPaint = 0, fsPres = 0; int fsN = 0;
    for (;;) {
        double now = perf_now();
        if (flr) fq = perf_now(); rd_poll(); if (flr) { RT_FLR[0] += perf_now() - fq; fq = perf_now(); }
        gfx_tick_loop(now - last); last = now; if (flr) RT_FLR[1] += perf_now() - fq;
        if (fst) fsTick += perf_now() - now;
        rt_tick_signal();
        if (now >= nextFrame || emu_repaint()) {
            double p0 = fst ? perf_now() : 0;
            if (flr) fq = perf_now();
            ext_frame_all(now);
            if (RT_GC_REQ) { RT_GC_REQ = 0; gfx_gc(); } else gfx_reap();   /* 죽은 오브젝트를 놓음 (그리기 직전 · GIL 안) · jaw.collectGarbage 면 캐시까지 */
            int fast = RT_FAST;   /* 빨리 감는 동안은 그리지 않음 (도착하면 그 다음 프레임부터) */
            if (flr) { RT_FLR[6] += perf_now() - fq; fq = perf_now(); }
            if (rd_is_open() && !fast) rd_paint();
            if (flr) RT_FLR[7] += perf_now() - fq;
            /* (0.10.1 · 사용자: 「165 ↔ 120 널뛰기 · 사막」) vsync 켠 빠른 모니터면 그리는 간격을 모니터 주기보다 짧게 잡지 않음 — jaw.setFps(240) 의 4.2 ms 박자와 165 Hz 의 6.1 ms 가 어긋나 가끔 화면 갱신을 놓치던 것 · JDH_NOVSYNCPACE=1 끔 */
            static int vpOff = -1; if (vpOff < 0) vpOff = getenv("JDH_NOVSYNCPACE") != NULL;
            extern double rd_refresh_ms(void); double rms = vpOff ? 0 : rd_refresh_ms(), per = 1000.0 / RT_FPS; if (rms > per) per = rms;
            nextFrame += per; if (nextFrame < now) nextFrame = now + per;
            double p1 = fst ? perf_now() : 0;
            gil_unlock();
            rt_frame_signal();   /* (0.10.1) 내보내기 (vsync 기다림) 전에 깨움 — run 이 다음 프레임을 계산하는 동안 GPU 는 화면을 냄 */
            if (rd_is_open() && !fast) { double q0 = perf_now(); rd_present(); double q1 = perf_now();
                /* (0.10.1 · 사용자: 「그리기랑 화면 내기 겹치게」) vsync 가 박자를 잡는 동안 (jaw.setFps ≥ 모니터 주사율) 은 자체 시계로 쉬지 않고 내보내기가 돌아오면 바로 다음 그림
                 *   — 자체 시계 (1000 / Hz) 와 실제 화면 갱신이 조금씩 어긋나 가끔 갱신을 놓치던 것 (159 ~ 163) · CPU 는 GPU 가 이 프레임을 그리는 동안 다음 프레임을 준비
                 *   내보내기가 실제로 기다리지 않으면 (드라이버가 vsync 를 끔 등 · 간격이 주기의 0.8 배 아래) 예전처럼 시계로 · JDH_NOVSYNCLEAD=1 = 끔 */
                static int vlOff = -1; static double lastP, emaP; if (vlOff < 0) vlOff = getenv("JDH_NOVSYNCLEAD") != NULL;
                if (lastP > 0) { double dt = q1 - lastP; if (dt > 0 && dt < 100) emaP = emaP > 0 ? emaP * 0.9 + dt * 0.1 : dt; } lastP = q1;
                int lead = !vlOff && rms > 0 && 1000.0 / RT_FPS <= rms * 1.02 && emaP > rms * 0.8;
                if (lead) nextFrame = q1;
                else if (rms > 0 && q1 - q0 > 1 && nextFrame > q1) nextFrame = q1; }   /* vsync 가 실제로 기다렸으면 방금이 화면 갱신 — 다음 그림을 바로 시작 (다음 갱신까지 한 주기를 다 씀 · 다음 내보내기가 다시 갱신을 기다리므로 두 번 그리지 않음) */
            if (fst) { fsPaint += p1 - p0; fsPres += perf_now() - p1; fsN++; }
            if (flr) fq = perf_now();
            rt_frame_settle(fast ? 1.5 : fmax(1, 1000.0 / RT_FPS));   /* 깨운 run 이 한 바퀴 돌 때까지 (최대 한 프레임) */
            if (flr) { RT_FLR[2] += perf_now() - fq; fq = perf_now(); }
            gil_lock(); if (flr) RT_FLR[3] += perf_now() - fq;
        }
        if (fst && perf_now() - fsT >= 2000) {
            double el = perf_now() - fsT; int nn = fsN ? fsN : 1;
            static double cpu0; double cpu = 0;
#ifdef CLOCK_THREAD_CPUTIME_ID
            { struct timespec ct; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ct); cpu = ct.tv_sec * 1000.0 + ct.tv_nsec / 1e6; }
#endif
            fprintf(stderr, "[frame] %.1f fps · 틱 %.2f ms/s · 그리기 %.2f ms · 내보내기 %.2f ms · 주 스레드 CPU %.0f%%\n", fsN * 1000.0 / el, fsTick * 1000.0 / el, fsPaint / nn, fsPres / nn, cpu0 > 0 ? (cpu - cpu0) * 100 / el : 0);
            cpu0 = cpu; fsT = perf_now(); fsTick = fsPaint = fsPres = 0; fsN = 0;
        }
        int done = rt_alive() == 0;
        if (done && !rd_is_open()) break;
        gil_unlock();
        int fastNow = RT_FAST && !RT_PAUSE;
        if (fastNow) rt_fast_settle();   /* (0.9.7a) 빨리 감기: 실제로 기다리지 않음 — 깨운 run 들이 돈 뒤 바로 다음 걸음 */
        else { double pn = perf_now(), wait = rd_fast_vsync() ? fmin(4 - (pn - now), nextFrame - pn) : 4 - (pn - now);   /* 진짜 빠른 모니터 (vsync · 90 Hz 이상) 면 다음 프레임 차례까지만 · 아니면 (헤드리스 · vsync 끔 · 60 Hz) 예전처럼 4 ms — 주 스레드가 쉬지 않고 GIL 을 잡으면 스크립트 · 물리 스레드가 굶어 물리가 튐 (Windows CI) */   /* (0.10.1) 다음 프레임 차례까지만 쉼 — 전에는 내보내기 (vsync) 바로 뒤에도 4 ms 를 쉬어 165 Hz (6 ms) 에서 그리기가 2 ms 만 넘어도 다음 화면 갱신을 놓침 (165 ↔ 82 널뛰기) */
            if (wait > 0) { if (flr) fq = perf_now(); psleep(wait); if (flr) { double sl = perf_now() - fq; RT_FLR[4] += sl; if (sl - wait > RT_FLR[5]) RT_FLR[5] = sl - wait; } } }
        if (flr) fq = perf_now();
        gil_lock(); if (flr) RT_FLR[3] += perf_now() - fq;
        if (fastNow) { double g = perf_now(); rt_fast_step(rt_fast_next(g)); }
    }
    ext_stop_all();
    gfx_end();
    gil_unlock();
    fflush(stdout);
    au_quit();
    rd_quit();
}
#else
/* wasm 판: JS 가 jbw_start 뒤 jbw_step 을 되풀이 (그 사이 코루틴을 돌림) · 끝나면 jbw_end */
static double STEP_LAST, STEP_NEXT;
__attribute__((export_name("jbw_start"))) void jbw_start(void) {
    rt_debug_start();
    { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); RT_T0 = t.tv_sec * 1000.0 + t.tv_nsec / 1e6; gBase = mBase = gFrozen = 0; }   /* (0.9.6b) 게임 시계 기준도 0 으로 (emu_init 의 빨리 감기 · 배속이 RT_T0 전에 기준을 잡아 시계가 음수로 굳던 것) */
    srand((unsigned)time(NULL));
    memset(&C, 0, sizeof C);
    PUB = env_new(NULL);
    for (int i = 0; i < P.npublics; i++) env_def(PUB, P.publics[i]->name, P.publics[i]->ty, P.publics[i]->hasDims ? P.publics[i]->dims : NULL, dflt(P.publics[i]->ty, P.publics[i]->dims));
    NLIB_ENVS = P.nlibs; LIB_ENVS = jb_calloc(sizeof(Env*) * (P.nlibs + 1)); LIB_MODS = jb_calloc(sizeof(Module*) * (P.nlibs + 1));
    for (int i = 0; i < P.nlibs; i++) {
        Module *m = P.libs[i]; LIB_MODS[i] = m;
        LIB_ENVS[i] = env_new(m->parentId ? lib_env(m->parentId) : NULL);
    }
    gfx_init();
    ext_init_all();
    for (int i = 0; i < P.nlibs; i++) for (int q = 0; q < P.libs[i]->ast.n; q++) if (P.libs[i]->ast.v[q]->k == N_VAR) exec(P.libs[i]->ast.v[q], LIB_ENVS[i]);
    rt_spawn(mainTask, NULL);
    STEP_LAST = STEP_NEXT = perf_now();
}
/* 한 번: 입력 · 틱 · (때가 되면) 화면 — 돌려줌: 1 = 끝 (실행이 모두 끝났고 화면도 닫힘) */
__attribute__((export_name("jbw_step"))) int jbw_step(void) {
    double now = perf_now();
    rd_poll();
    gfx_tick_loop(now - STEP_LAST); STEP_LAST = now;
    rt_tick_signal();
    if (now >= STEP_NEXT - fmin(5, 300.0 / RT_FPS)) {   /* (0.10.1) 브라우저는 화면 주사 (60 Hz) 마다 부름 — 정확히 16.67 ms 를 따지면 조금 일찍 온 차례를 건너뛰어 60 · 30 이 섞여 (평균 45) 끊겨 보임 → 5 ms 일찍 와도 그림 */
        ext_frame_all(now);
        if (RT_GC_REQ) { RT_GC_REQ = 0; gfx_gc(); } else gfx_reap();
        if (rd_is_open()) { rd_paint(); rd_present(); }
        STEP_NEXT += 1000.0 / RT_FPS; if (STEP_NEXT < now - 5) STEP_NEXT = now + 1000.0 / RT_FPS;
        rt_frame_signal();
    }
    return rt_alive() == 0 && !rd_is_open();
}
/* 코루틴 시작 함수: 함수 포인터로 부르지 않고 직접 (Asyncify 는 포인터 호출을 멈추지 않는 것으로 봄 — build.sh 의 asyncify-ignore-indirect) */
int gfx_co_entry(void (*fn)(void *), void *ud);
void rt_co_entry(void (*fn)(void *), void *ud) {
    if (fn == runThread) runThread(ud);
    else if (fn == extThread) extThread(ud);
    else if (fn == debugRun) debugRun(ud);
    else if (fn == debugThread) debugThread(ud);
    else if (fn == setupThread) setupThread(ud);
    else if (fn == mainTask) mainTask(ud);
    else if (!gfx_co_entry(fn, ud)) { fprintf(stderr, "✖ 알 수 없는 실행 시작 함수 (wasm)\n"); fn(ud); }
}
__attribute__((export_name("jbw_end"))) void jbw_end(void) {
    ext_stop_all();
    gfx_end();
    fflush(stdout);
    au_quit();
    rd_quit();
}
#endif

/* ---------- (0.10.1) 사용자 정의 타입: 기본값 (처음 쓸 때 한 번 계산 · 다른 타입을 품으면 그것부터) ---------- */
static void recReady(int ty) {
    RecType *R = &JB_RECS[ty - TY_REC];
    if (R->state == 3) return;
    for (int q = 0; q < R->nf; q++) {
        RecField *f = &R->f[q];
        f->dv = f->def ? dcoD(chkd(ev(f->def, NULL), f->def), f->ty, f->dims) : dflt(f->ty, f->dims);
    }
    R->state = 3;
}
Value rec_new(int ty) {
    recReady(ty); RecType *R = &JB_RECS[ty - TY_REC];
    Value r = v_list(0); r.u.l->rec = ty;
    for (int q = 0; q < R->nf; q++) list_push(r.u.l, v_copy(R->f[q].dv));
    return r;
}
void rec_ready_all(void) { for (int i = 0; i < JB_NREC; i++) recReady(TY_REC + i); }
