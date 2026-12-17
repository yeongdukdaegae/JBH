/* libwayland 없이 컴파일하려고 둔 작은 대용 헤더 (wayland-scanner 가 만든 파일이 씀) — 형식만 · 함수는 jbdev 가 dlopen 으로 찾음 */
#ifndef JB_WL_UTIL_H
#define JB_WL_UTIL_H
#include <stdint.h>
#include <stddef.h>
struct wl_interface;
struct wl_message { const char *name; const char *signature; const struct wl_interface **types; };
struct wl_interface { const char *name; int version; int method_count; const struct wl_message *methods; int event_count; const struct wl_message *events; };
struct wl_array { size_t size; size_t alloc; void *data; };
typedef int32_t wl_fixed_t;
static inline double wl_fixed_to_double(wl_fixed_t f) { return f / 256.0; }
static inline int wl_fixed_to_int(wl_fixed_t f) { return f / 256; }
#endif
