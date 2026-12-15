/* QuickJS (runtime/vendor/quickjs/libunicode.c) — JS 하위 언어를 쓰는 게임에만 (jdh 가 -DJB_JS 로 컴파일 · js.c) */
#ifdef JB_JS
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#define CONFIG_VERSION "2021-03-27"
#include "quickjs/libunicode.c"
#else
typedef int jb_qjs_unicode_unused;
#endif
