#ifndef JBC_MMAN_H
#define JBC_MMAN_H
/* 콘솔: 파일을 메모리에 잇지 않음 (Emulator 제어 채널 · 녹화만 씀) */
#include <stddef.h>
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define MAP_PRIVATE 2
#define MAP_FAILED ((void *)-1)
#define mmap(a, n, p, f, d, o) ((void)(d), MAP_FAILED)
#define munmap(a, n) ((void)(a), 0)
#endif
