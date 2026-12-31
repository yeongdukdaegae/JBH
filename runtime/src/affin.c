/* run setCore(n){ } · run setMultiCore([…]){ } — 지금 스레드 (그 run) 를 정한 코어에 묶음
 *   windows.h 의 이름이 실행기와 겹치지 않게 따로 둔 파일 · HTML (wasm) 은 스레드가 없어 아무것도 하지 않음 (gfx.c) */
#if !defined(__wasm__) && !defined(__EMSCRIPTEN__)
#ifdef _WIN32
#include <windows.h>
#include <stdlib.h>

int jb_core_count(void) {
    const char *np = getenv("NUMBER_OF_PROCESSORS");
    int c = np ? atoi(np) : 1;
    if (c < 1) c = 1;
    return c;
}

/* n = 0 → 묶음을 풂 (모든 코어 = 자동) · 64 번 코어 넘게는 Windows 의 한 묶음 밖이라 뺌 */
void jb_pin_thread(const int *core, int n) {
    DWORD_PTR m = 0;
    int nc = jb_core_count();
    if (nc > 64) nc = 64;
    for (int i = 0; i < n; i++)
        if (core[i] >= 0 && core[i] < nc) m |= (DWORD_PTR)1 << core[i];
    if (!m) {
        for (int i = 0; i < nc; i++) m |= (DWORD_PTR)1 << i;
    }
    SetThreadAffinityMask(GetCurrentThread(), m);
}

/* (0.10.1 · 사용자 기록: 그리는 스레드가 아무 일도 안 하는데 25 ms 쯤 멈춤 = 굽기 · 일꾼 스레드가 코어를 다 차지해
 *   Windows 가 한 차례 (15 ~ 30 ms) 쉬게 함)
   lv > 0 = 그리는 스레드 (조금 높게) · lv < 0 = 뒤 일 (지형 굽기 · 일꾼 · 조금 낮게) */
void jb_thread_prio(int lv) {
    SetThreadPriority(GetCurrentThread(), lv > 0   ? THREAD_PRIORITY_ABOVE_NORMAL
                                          : lv < 0 ? THREAD_PRIORITY_BELOW_NORMAL
                                                   : THREAD_PRIORITY_NORMAL);
}
#elif defined(__APPLE__)
/* macOS: 코어에 묶기는 지원하지 않음 (커널이 정함) → 묶음은 하지 않고, 뒤 일만 QoS 를 낮춤 */
#include <pthread.h>
#include <unistd.h>

int jb_core_count(void) {
    long c = sysconf(_SC_NPROCESSORS_ONLN);
    return c < 1 ? 1 : (int)c;
}

void jb_pin_thread(const int *core, int n) {
    (void)core;
    (void)n;
}

int jb_thread_core(void) { return -1; }

void jb_thread_prio(int lv) {
    pthread_set_qos_class_self_np(lv > 0   ? QOS_CLASS_USER_INTERACTIVE
                                  : lv < 0 ? QOS_CLASS_UTILITY
                                           : QOS_CLASS_USER_INITIATED,
                                  0);
}
#elif defined(JB_CONSOLE) /* 콘솔: 나누기는 운영체제에 맡김 (runtime/console) */
int jb_core_count(void) {
    int c = jbp_cores();
    return c < 1 ? 1 : c;
}

void jb_pin_thread(const int *core, int n) {
    (void)core;
    (void)n;
}

int jb_thread_core(void) { return -1; }

void jb_thread_prio(int lv) { (void)lv; }
#else
#define _GNU_SOURCE
#include <sched.h>
#include <pthread.h>
#include <unistd.h>

int jb_core_count(void) {
    long c = sysconf(_SC_NPROCESSORS_ONLN);
    return c < 1 ? 1 : (int)c;
}

void jb_pin_thread(const int *core, int n) {
    cpu_set_t s;
    CPU_ZERO(&s);
    int nc = jb_core_count(), any = 0;
    for (int i = 0; i < n; i++)
        if (core[i] >= 0 && core[i] < nc && core[i] < CPU_SETSIZE) {
            CPU_SET(core[i], &s);
            any = 1;
        }
    if (!any)
        for (int i = 0; i < nc && i < CPU_SETSIZE; i++) CPU_SET(i, &s);
    pthread_setaffinity_np(pthread_self(), sizeof s, &s);
}

int jb_thread_core(void) { return sched_getcpu(); }

#include <sys/resource.h>
#include <stdlib.h>
#include <sys/syscall.h>

/* 시험용: 지금 도는 코어 */
void jb_thread_prio(int lv) {
    if (lv < 0) setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5);
} /* 리눅스: 뒤 일만 nice +5 (높이는 것은 권한이 필요) */
#endif
#else
void jb_thread_prio(int lv) { (void)lv; }
#endif
