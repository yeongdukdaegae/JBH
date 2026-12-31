#ifndef JBC_DLFCN_H
#define JBC_DLFCN_H
/* 콘솔: 실행 중에 라이브러리를 불러오지 않음 */
#define RTLD_LAZY 1
#define RTLD_NOW 2
#define RTLD_LOCAL 0
#define RTLD_GLOBAL 4
#define RTLD_NOLOAD 8
#define RTLD_DEFAULT ((void *)0)

static inline void *jbc_dl(const void *a) {
    (void)a;
    return (void *)0;
}

#define dlopen(n, f) (jbc_dl(n))
#define dlsym(h, n) (jbc_dl(n))
#define dlclose(h) ((void)(h), 0)
#define dlerror() ((char *)"")
#endif
