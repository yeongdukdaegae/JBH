#include "jdh.h"
#include <vector>
#include <string>
#include <numeric>
static std::string out;
JB_EXPORT int vsum(int n) { std::vector<int> v(n); std::iota(v.begin(), v.end(), 1); return std::accumulate(v.begin(), v.end(), 0); }
JB_EXPORT const char *rep(const char *s, int k) { out.clear(); for (int i = 0; i < k; i++) out += s; return out.c_str(); }
