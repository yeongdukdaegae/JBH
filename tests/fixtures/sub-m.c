#include "jdh.h"
#include <stdio.h>
#include <stdbool.h>
static char buf[64];
/* 두 수를 더함 */
JB_EXPORT int add(int a, int b) { return a + b; }
JB_EXPORT double mean(double a, double b) { return (a + b) / 2; }
JB_EXPORT const char *tag(const char *s, int n) { snprintf(buf, sizeof buf, "%s#%d", s, n); return buf; }
JB_EXPORT bool odd(int n) { return n % 2 != 0; }
JB_EXPORT void hello(void) { jdh_log("hello from C"); }
int helper(int x) { return x * 2; }   /* JB_EXPORT 없음 → 안 보임 */
