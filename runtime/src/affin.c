/* (0.10.1) run setCore(n){ } · run setMultiCore([…]){ } — 지금 스레드 (그 run) 를 정한 코어에 묶음
 *   windows.h 의 이름이 실행기와 겹치지 않게 따로 둔 파일 · HTML (wasm) 은 스레드가 없어 아무것도 하지 않음 (gfx.c) */
#if !defined(__wasm__) && !defined(__EMSCRIPTEN__)
#ifdef _WIN32
#include <windows.h>
#include <stdlib.h>
int jb_core_count(void) { const char *np = getenv("NUMBER_OF_PROCESSORS"); int c = np ? atoi(np) : 1; if (c < 1) c = 1; return c; }
void jb_pin_thread(const int *core, int n) {   /* n = 0 → 묶음을 풂 (모든 코어 = 자동) · 64 번 코어 넘게는 Windows 의 한 묶음 밖이라 뺌 */
    DWORD_PTR m = 0; int nc = jb_core_count(); if (nc > 64) nc = 64;
    for (int i = 0; i < n; i++) if (core[i] >= 0 && core[i] < nc) m |= (DWORD_PTR)1 << core[i];
    if (!m) { for (int i = 0; i < nc; i++) m |= (DWORD_PTR)1 << i; }
    SetThreadAffinityMask(GetCurrentThread(), m);
}
#else
#define _GNU_SOURCE
#include <sched.h>
#include <pthread.h>
#include <unistd.h>
int jb_core_count(void) { long c = sysconf(_SC_NPROCESSORS_ONLN); return c < 1 ? 1 : (int)c; }
void jb_pin_thread(const int *core, int n) {
    cpu_set_t s; CPU_ZERO(&s); int nc = jb_core_count(), any = 0;
    for (int i = 0; i < n; i++) if (core[i] >= 0 && core[i] < nc && core[i] < CPU_SETSIZE) { CPU_SET(core[i], &s); any = 1; }
    if (!any) for (int i = 0; i < nc && i < CPU_SETSIZE; i++) CPU_SET(i, &s);
    pthread_setaffinity_np(pthread_self(), sizeof s, &s);
}
int jb_thread_core(void) { return sched_getcpu(); }   /* 시험용: 지금 도는 코어 */
#endif
#else
typedef int jb_affin_unused;
#endif
