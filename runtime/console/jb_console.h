/* 콘솔 판을 컴파일할 때 모든 .c 앞에 먼저 넣음 (-include) — 콘솔에 없는 것 (다른 프로그램 띄우기 · 실행 중 라이브러리 불러오기) 을 「없음」 으로 */
#ifndef JB_CONSOLE_H
#define JB_CONSOLE_H
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define JB_CONSOLE 1
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/wait.h>
#include "jb_port.h"
#ifdef __cplusplus
extern "C" {
#endif
int jbc_attr_init(pthread_attr_t *a);
int jbc_thread(pthread_t *t, const pthread_attr_t *a, void *(*f)(void *), void *u);
int jbc_fclose(FILE *f);          /* 닫은 뒤 jbp_save_done */
int jbc_rename(const char *a, const char *b);   /* 있는 파일 위로도 바꿔 넣음 */
int jbc_none(const char *what);   /* 언제나 -1 · errno = ENOSYS */
#ifdef __cplusplus
}
#endif
#ifndef JBC_STACK
#define JBC_STACK (4 << 20)   /* run 하나의 스택 — 콘솔은 잡은 만큼 메모리를 바로 씀 */
#endif
#define pthread_attr_init(a) jbc_attr_init(a)
#define pthread_create(t, a, f, u) jbc_thread(t, a, f, u)
#define fclose(f) jbc_fclose(f)
#define rename(a, b) jbc_rename(a, b)
#define _exit(c) jbp_exit(c)
#define fork() jbc_none("fork")
#define execlp(...) jbc_none("exec")
#define execvp(...) jbc_none("exec")
#define execl(...) jbc_none("exec")
#define execv(...) jbc_none("exec")
#define setsid() jbc_none("setsid")
#define kill(p, s) jbc_none("kill")
#define system(c) jbc_none("system")
#define popen(c, m) ((void)jbc_none("popen"), (FILE *)NULL)
#define pclose(f) jbc_none("pclose")
#define pipe(p) jbc_none("pipe")
#define dup2(a, b) jbc_none("dup2")
#endif
