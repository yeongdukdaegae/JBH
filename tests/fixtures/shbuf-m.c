#include "jdh.h"
static double *keep;
JB_EXPORT void step(jb_buf b, double dt) { double *x = (double *)b.p; int n = b.n / 8; for (int i = 0; i < n; i++) x[i] += dt * (i + 1); keep = x; }
JB_EXPORT double peek(int i) { return keep ? keep[i] : -1; }
