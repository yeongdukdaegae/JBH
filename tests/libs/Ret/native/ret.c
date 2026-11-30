#include "jdh.h"
#include <stdio.h>
static int n; static char buf[256], js[128];
JDH_FUNCTION(int, add2, int a, int b) { return a + b; }
JDH_FUNCTION(double, half, double x) { return x / 2; }
JDH_FUNCTION(const char *, greet, const char *s) { snprintf(buf, sizeof buf, "hi %s", s); return buf; }
JDH_FUNCTION(int, pos, int x) { return x > 0; }
JDH_FUNCTION(const char *, pair, int x) { snprintf(js, sizeof js, "[%d, \"x%d\"]", x, x * 2); return js; }
JDH_FUNCTION(int, sum, const int *v, int k) { int s = 0; for (int i = 0; i < k; i++) s += v[i]; return s; }
JDH_COMMAND(bump, void) { n++; }
JDH_VALUE(int, n) { return n; }
/* JB 함수 부르기 (jdh_call · 엔진 1.8) — 프로젝트의 lib/util.jbl 에 func mul · hello 가 있어야 함 */
JDH_FUNCTION(int, viaJb, int a, int b) { char args[64]; snprintf(args, sizeof args, "[%d, %d]", a, b); return (int)jdh_call_num("util.mul", args); }
JDH_FUNCTION(const char *, greetJb, const char *s) { static char out[256]; char args[200]; snprintf(args, sizeof args, "[\"%s\"]", s); if (jdh_call("util.hello", args, out, sizeof out) < 0) return "none"; return out; }
JDH_FUNCTION(int, missing, void) { char b[8]; return jdh_call("util.nope", "[]", b, sizeof b); }
