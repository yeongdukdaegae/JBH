#ifndef JBC_WAIT_H
#define JBC_WAIT_H
#include <sys/types.h>
#ifndef WNOHANG
#define WNOHANG 1
#endif
#undef WIFEXITED
#undef WEXITSTATUS
#define WIFEXITED(s) 1
#define WEXITSTATUS(s) (s)

static inline pid_t jbc_wait(pid_t p, int *st) {
    (void)p;
    if (st) *st = -1;
    return -1;
}

#define waitpid(p, s, o) jbc_wait(p, s)
#endif
