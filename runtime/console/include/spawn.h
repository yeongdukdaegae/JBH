#ifndef JBC_SPAWN_H
#define JBC_SPAWN_H
/* 콘솔: 다른 프로그램을 띄우지 않음 */
#include <errno.h>
#include <sys/types.h>

typedef struct {
    int none;
} jbc_spawnfa;

#define posix_spawn_file_actions_t jbc_spawnfa
#define posix_spawnattr_t jbc_spawnfa

static inline int jbc_spawn(pid_t *p, const void *b, const void *fa, const void *at, char *const *v, char *const *e) {
    (void)b;
    (void)fa;
    (void)at;
    (void)v;
    (void)e;
    if (p) *p = -1;
    return ENOSYS;
}

#define posix_spawnp(p, n, fa, at, v, e) jbc_spawn(p, n, fa, at, (char *const *)(v), e)
#define posix_spawn(p, n, fa, at, v, e) jbc_spawn(p, n, fa, at, (char *const *)(v), e)
#define posix_spawn_file_actions_init(a) ((void)(a), 0)
#define posix_spawn_file_actions_destroy(a) ((void)(a), 0)
#define posix_spawn_file_actions_adddup2(a, b, c) ((void)(a), 0)
#define posix_spawn_file_actions_addclose(a, b) ((void)(a), 0)
#define posix_spawn_file_actions_addopen(a, b, c, d, e) ((void)(a), 0)
#ifndef POSIX_SPAWN_SETPGROUP
#define POSIX_SPAWN_SETPGROUP 2
#endif
#define posix_spawnattr_init(a) ((void)(a), 0)
#define posix_spawnattr_destroy(a) ((void)(a), 0)
#define posix_spawnattr_setflags(a, f) ((void)(a), 0)
#define posix_spawnattr_setpgroup(a, g) ((void)(a), 0)
#endif
