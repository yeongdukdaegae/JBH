/* libwayland-client 대용 헤더 — 함수는 실행할 때 dlopen("libwayland-client.so.0") 으로 찾은 포인터 (없으면 X11 로) */
#ifndef JB_WL_CLIENT_H
#define JB_WL_CLIENT_H
#include "wayland-util.h"
struct wl_proxy; struct wl_display; struct wl_event_queue;
#define WL_MARSHAL_FLAG_DESTROY (1 << 0)
extern struct wl_proxy *(*jbwl_marshal_flags)(struct wl_proxy *, uint32_t, const struct wl_interface *, uint32_t, uint32_t, ...);
extern int (*jbwl_add_listener)(struct wl_proxy *, void (**)(void), void *);
extern void (*jbwl_set_user_data)(struct wl_proxy *, void *);
extern void *(*jbwl_get_user_data)(struct wl_proxy *);
extern uint32_t (*jbwl_get_version)(struct wl_proxy *);
extern void (*jbwl_destroy)(struct wl_proxy *);
#define wl_proxy_marshal_flags jbwl_marshal_flags
#define wl_proxy_add_listener jbwl_add_listener
#define wl_proxy_set_user_data jbwl_set_user_data
#define wl_proxy_get_user_data jbwl_get_user_data
#define wl_proxy_get_version jbwl_get_version
#define wl_proxy_destroy jbwl_destroy
#endif
