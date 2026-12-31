/* 콘솔 이식의 공통 부분 — 고치지 않아도 됨 (콘솔마다 다른 것은 port_<콘솔>.c) */
#include "jb_console.h"
#include <errno.h>
#include <string.h>
#undef pthread_attr_init
#undef pthread_create
#undef fclose
#undef rename
#undef _exit

int jbc_attr_init(pthread_attr_t *a) {
    int r = pthread_attr_init(a);
    if (!r) pthread_attr_setstacksize(a, JBC_STACK);
    return r;
}

int jbc_thread(pthread_t *t, const pthread_attr_t *a, void *(*f)(void *), void *u) {
    if (a) return pthread_create(t, a, f, u);
    /* 콘솔의 기본 스택은 작음 */
    pthread_attr_t d;
    jbc_attr_init(&d);
    int r = pthread_create(t, &d, f, u);
    pthread_attr_destroy(&d);
    return r;
}

int jbc_none(const char *what) {
    (void)what;
    errno = ENOSYS;
    return -1;
}

int jbc_fclose(FILE *f) {
    int r = fclose(f);
    jbp_save_done();
    return r;
}

int jbc_rename(const char *a, const char *b) {
    /* 있는 파일을 덮지 못하는 콘솔: 지운 뒤 다시 */
    int r = rename(a, b);
    if (r) {
        FILE *f = fopen(a, "rb");
        if (!f) return r;
        fclose(f);
        remove(b);
        r = rename(a, b);
    }
    jbp_save_done();
    return r;
}

void jbp_exit(int code) {
    static int once;
    if (!once) {
        once = 1;
        fflush(NULL);
        jbp_quit();
    }
    exit(code);
}
