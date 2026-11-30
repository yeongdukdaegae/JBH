#include "jdh.h"
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
static char buf[64];
/* 두 수를 더함 */
JB_EXPORT int add(int a, int b) { return a + b; }
JB_EXPORT double mean(double a, double b) { return (a + b) / 2; }
JB_EXPORT const char *tag(const char *s, int n) { snprintf(buf, sizeof buf, "%s#%d", s, n); return buf; }
JB_EXPORT bool odd(int n) { return n % 2 != 0; }
JB_EXPORT void hello(void) { jdh_log("hello from C"); }
int helper(int x) { return x * 2; }   /* JB_EXPORT 없음 → 안 보임 */
/* 리스트 · 행렬 · compound (jdh.h 의 jb_ints · jb_floats · jb_strs · jb_matrix · jb_json) */
JB_EXPORT int isum(jb_ints v, int n) { int s = 0; for (int i = 0; i < n; i++) s += v[i]; return s; }
JB_EXPORT double fmean(jb_floats v, int n) { double s = 0; for (int i = 0; i < n; i++) s += v[i]; return n ? s / n : 0; }
JB_EXPORT int chars(jb_strs v, int n) { int s = 0; for (int i = 0; i < n; i++) s += (int)strlen(v[i]); return s; }
JB_EXPORT double trace(jb_matrix m, int rows, int cols) { double s = 0; for (int i = 0; i < rows && i < cols; i++) s += m[i * cols + i]; return s; }
JB_EXPORT jb_json echo(jb_json j) { return j; }
JB_EXPORT jb_json mk(int n) { static char b[64]; snprintf(b, sizeof b, "[%d, \"n%d\", [%d, %d]]", n, n, n, n * 2); return b; }
