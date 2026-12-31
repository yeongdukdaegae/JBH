/* JawBreaker Dev. 리눅스판 — Wayland 바로 쓰기 (jbdev.c 가 끝 쪽에서 #include)
 *   WAYLAND_DISPLAY 가 있고 JBDEV_X11 이 없으면 이쪽 · libwayland-client · libxkbcommon 은 dlopen (없으면 X11 로)
 *   그림 = wl_shm 버퍼 두 장 (바뀐 사각형만 옮김) · 창 = xdg-shell · 꾸밈 = 서버 (xdg-decoration) 없으면 직접 (머리
 *     줄 끌기 · 가장자리 크기 · 단추 셋)
 *   키 = xkbcommon + 반복은 직접 · 한글 = text-input-v3 · 클립보드 = wl_data_device · 커서 = libwayland-cursor (있으면) */
#include <dlfcn.h>
#include <poll.h>
#include "wl/wl-core.h"
#include "wl/xdg-shell.h"
#include "wl/xdg-deco.h"
#include "wl/text-input-v3.h"
#include "wl/wl-core.c"
#include "wl/xdg-shell.c"
#include "wl/xdg-deco.c"
#include "wl/text-input-v3.c"

struct wl_proxy *(*jbwl_marshal_flags)(struct wl_proxy *, uint32_t, const struct wl_interface *, uint32_t, uint32_t,
                                       ...);
int (*jbwl_add_listener)(struct wl_proxy *, void (**)(void), void *);
void (*jbwl_set_user_data)(struct wl_proxy *, void *);
void *(*jbwl_get_user_data)(struct wl_proxy *);
uint32_t (*jbwl_get_version)(struct wl_proxy *);
void (*jbwl_destroy)(struct wl_proxy *);
static struct wl_display *(*wdConnect)(const char *);
static int (*wdFd)(struct wl_display *), (*wdDispatchPending)(struct wl_display *), (*wdFlush)(struct wl_display *),
    (*wdRoundtrip)(struct wl_display *), (*wdPrepareRead)(struct wl_display *), (*wdReadEvents)(struct wl_display *);
static void (*wdCancelRead)(struct wl_display *);
/* xkbcommon (필요한 것만 · 형식은 불투명) */
static void *(*xkCtxNew)(int);
static void *(*xkMapFromString)(void *, const char *, int, int);
static void *(*xkStateNew)(void *);
static void (*xkMapUnref)(void *), (*xkStateUnref)(void *);
static int (*xkUpdateMask)(void *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
static uint32_t (*xkOneSym)(void *, uint32_t);
static int (*xkUtf8)(void *, uint32_t, char *, size_t);
static uint32_t (*xkModIndex)(void *, const char *);
static int (*xkModActive)(void *, uint32_t, int);
static int (*xkRepeats)(void *, uint32_t);

/* libwayland-cursor (없어도 됨) */
struct jbwl_cursor_image {
    uint32_t width, height, hotspot_x, hotspot_y, delay;
};

struct jbwl_cursor {
    unsigned image_count;
    struct jbwl_cursor_image **images;
    char *name;
};

static void *(*wcThemeLoad)(const char *, int, struct wl_shm *);
static struct jbwl_cursor *(*wcGet)(void *, const char *);
static struct wl_buffer *(*wcBuf)(struct jbwl_cursor_image *);

static struct wl_display *WD;
static struct wl_registry *WREG;
static struct wl_compositor *WCOMP;
static struct wl_shm *WSHM;
static struct wl_seat *WSEAT;
static struct xdg_wm_base *WBASE;
static struct wl_surface *WSURF;
static struct xdg_surface *WXS;
static struct xdg_toplevel *WTOP;
static struct zxdg_decoration_manager_v1 *WDECOM;
static struct zxdg_toplevel_decoration_v1 *WDECO;
static struct wl_data_device_manager *WDDM;
static struct wl_data_device *WDD;
static struct zwp_text_input_manager_v3 *WTIM;
static struct zwp_text_input_v3 *WTI;
static struct wl_pointer *WPTR;
static struct wl_keyboard *WKBD;
static struct wl_surface *WCURS;
static struct jbwl_cursor *WCUR;
static int WLSSD, WLMAX, WLREADY, WLCFGW, WLCFGH;
static uint32_t WLSERIAL, WLPSERIAL, WLENTERSER;
static double WLPX, WLPY;
static unsigned WLMODS;
static void *XKCTX, *XKMAP, *XKST;
static uint32_t XKCTRL, XKSHIFT, XKALT;
static int REPRATE = 25, REPDELAY = 400;
static uint32_t REPKEY;
static double REPAT;
static struct wl_data_offer *WSEL;
static int WSELTXT;
static struct wl_data_source *WSRC;
static char WTICOMMIT[512];
static int WTIHAS;

typedef struct {
    struct wl_buffer *b;
    uint32_t *px;
    size_t sz;
    int busy, w, h, x0, y0, x1, y1;
} WBuf;

static WBuf WB[2];
static int WLPEND, WLSKIP; /* SKIP = 버퍼가 둘 다 쓰는 중이라 못 보냄 → 놓이면 다시 */

static void *wlSym(void *h, const char *n) {
    void *p = dlsym(h, n);
    if (!p) fprintf(stderr, "[wayland] %s 없음\n", n);
    return p;
}

static int wlLoad(void) {
    void *h = dlopen("libwayland-client.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!h) return 0;
    void *x = dlopen("libxkbcommon.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!x) {
        fputs("[wayland] libxkbcommon.so.0 이 없어 X11 로 엽니다\n", stderr);
        return 0;
    }
    *(void **)&jbwl_marshal_flags = wlSym(h, "wl_proxy_marshal_flags");
    *(void **)&jbwl_add_listener = wlSym(h, "wl_proxy_add_listener");
    *(void **)&jbwl_set_user_data = wlSym(h, "wl_proxy_set_user_data");
    *(void **)&jbwl_get_user_data = wlSym(h, "wl_proxy_get_user_data");
    *(void **)&jbwl_get_version = wlSym(h, "wl_proxy_get_version");
    *(void **)&jbwl_destroy = wlSym(h, "wl_proxy_destroy");
    *(void **)&wdConnect = wlSym(h, "wl_display_connect");
    *(void **)&wdFd = wlSym(h, "wl_display_get_fd");
    *(void **)&wdDispatchPending = wlSym(h, "wl_display_dispatch_pending");
    *(void **)&wdFlush = wlSym(h, "wl_display_flush");
    *(void **)&wdRoundtrip = wlSym(h, "wl_display_roundtrip");
    *(void **)&wdPrepareRead = wlSym(h, "wl_display_prepare_read");
    *(void **)&wdReadEvents = wlSym(h, "wl_display_read_events");
    *(void **)&wdCancelRead = wlSym(h, "wl_display_cancel_read");
    *(void **)&xkCtxNew = wlSym(x, "xkb_context_new");
    *(void **)&xkMapFromString = wlSym(x, "xkb_keymap_new_from_string");
    *(void **)&xkStateNew = wlSym(x, "xkb_state_new");
    *(void **)&xkMapUnref = wlSym(x, "xkb_keymap_unref");
    *(void **)&xkStateUnref = wlSym(x, "xkb_state_unref");
    *(void **)&xkUpdateMask = wlSym(x, "xkb_state_update_mask");
    *(void **)&xkOneSym = wlSym(x, "xkb_state_key_get_one_sym");
    *(void **)&xkUtf8 = wlSym(x, "xkb_state_key_get_utf8");
    *(void **)&xkModIndex = wlSym(x, "xkb_keymap_mod_get_index");
    *(void **)&xkModActive = wlSym(x, "xkb_state_mod_index_is_active");
    *(void **)&xkRepeats = wlSym(x, "xkb_keymap_key_repeats");
    if (!jbwl_marshal_flags || !jbwl_add_listener || !wdConnect || !wdPrepareRead || !xkCtxNew || !xkOneSym ||
        !xkModActive)
        return 0;
    void *c = dlopen("libwayland-cursor.so.0", RTLD_NOW | RTLD_LOCAL);
    if (c) {
        *(void **)&wcThemeLoad = dlsym(c, "wl_cursor_theme_load");
        *(void **)&wcGet = dlsym(c, "wl_cursor_theme_get_cursor");
        *(void **)&wcBuf = dlsym(c, "wl_cursor_image_get_buffer");
    }
    return 1;
}

/* ---------- 버퍼 (memfd 두 장) ---------- */
static void wbFree(WBuf *b) {
    if (b->b) wl_buffer_destroy(b->b);
    if (b->px) munmap(b->px, b->sz);
    memset(b, 0, sizeof *b);
}

static void wbRelease(void *d, struct wl_buffer *buf) {
    (void)buf;
    ((WBuf *)d)->busy = 0;
    if (WLSKIP) WLPEND = 1;
}
static const struct wl_buffer_listener WBL = {wbRelease};

static int wbMake(WBuf *b, int w, int h) {
    wbFree(b);
    size_t sz = (size_t)w * h * 4;
    int fd = memfd_create("jbdev", MFD_CLOEXEC);
    if (fd < 0) return 0;
    if (ftruncate(fd, (off_t)sz) < 0) {
        close(fd);
        return 0;
    }
    void *p = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) {
        close(fd);
        return 0;
    }
    struct wl_shm_pool *pool = wl_shm_create_pool(WSHM, fd, (int32_t)sz);
    b->b = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_XRGB8888);
    wl_shm_pool_destroy(pool);
    close(fd);
    b->px = p;
    b->sz = sz;
    b->w = w;
    b->h = h;
    b->x0 = 0;
    b->y0 = 0;
    b->x1 = w;
    b->y1 = h; /* 새 버퍼 = 전부 옮겨야 함 */
    wl_buffer_add_listener(b->b, &WBL, b);
    return 1;
}

static void wlFbMake(int w, int h) { /* fb = 그리는 곳 (평범한 메모리) · 화면 버퍼는 보낼 때 맞춤 */
    free(fb);
    W = w < 1 ? 1 : w;
    H = h < 1 ? 1 : h;
    fb = xmalloc((size_t)W * H * 4);
    for (size_t i = 0, n = (size_t)W * H; i < n; i++) fb[i] = TH.bg;
    damage(0, 0, W, H);
}

static void wlPresent(void) {
    int has = dx1 > dx0;
    if (has) {
        for (int k = 0; k < 2; k++) {
            WBuf *b = &WB[k];
            if (b->x1 <= b->x0) {
                b->x0 = dx0;
                b->y0 = dy0;
                b->x1 = dx1;
                b->y1 = dy1;
            } else {
                if (dx0 < b->x0) b->x0 = dx0;
                if (dy0 < b->y0) b->y0 = dy0;
                if (dx1 > b->x1) b->x1 = dx1;
                if (dy1 > b->y1) b->y1 = dy1;
            }
        }
    }
    dx0 = dy0 = dx1 = dy1 = 0;
    if (!WLREADY || (!has && !WLPEND)) return;
    WLPEND = 0;
    WBuf *b = NULL;
    for (int k = 0; k < 2; k++)
        if (!WB[k].busy && (WB[k].x1 > WB[k].x0 || WB[k].w != W || WB[k].h != H)) {
            b = &WB[k];
            break;
        }
    if (!b) {
        WLSKIP = 1;
        return;
    } /* 둘 다 쓰는 중 · 놓이면 (release) 다시 */
    WLSKIP = 0;
    if (b->w != W || b->h != H || !b->b) {
        if (!wbMake(b, W, H)) return;
    }
    int x0 = b->x0 < 0 ? 0 : b->x0, y0 = b->y0 < 0 ? 0 : b->y0, x1 = b->x1 > W ? W : b->x1, y1 = b->y1 > H ? H : b->y1;
    for (int y = y0; y < y1; y++) memcpy(b->px + (size_t)y * W + x0, fb + (size_t)y * W + x0, (size_t)(x1 - x0) * 4);
    wl_surface_attach(WSURF, b->b, 0, 0);
    wl_surface_damage_buffer(WSURF, x0, y0, x1 - x0, y1 - y0);
    wl_surface_commit(WSURF);
    b->busy = 1;
    b->x0 = b->y0 = b->x1 = b->y1 = 0;
    wdFlush(WD);
    if (GLYPHNEW) fontsTrim();
}

static void wlTitle(const char *t) {
    if (WTOP) {
        xdg_toplevel_set_title(WTOP, t);
        wdFlush(WD);
    }
}

/* ---------- 직접 꾸밈 (서버 꾸밈이 없을 때) ---------- */
static int WLBTNW = 40;

static int wlCsd(void) { return WL && !WLSSD; }

static void wlPaintButtons(int *bx, int by, int bh) { /* 머리 줄 오른쪽 끝: — □ × */
    if (!wlCsd()) return;
    for (int i = 2; i >= 0; i--) {
        int x = W - (3 - i) * WLBTNW;
        int cx = x + WLBTNW / 2, cy = by + bh / 2;
        if (HOVER == HB_NONE && WLPY >= 0 && (int)WLPX >= x && (int)WLPX < x + WLBTNW && (int)WLPY < TBH)
            fill(x, 0, WLBTNW, TBH - US(1), i == 2 ? SY.red : TH.panel2);
        if (i == 0) fill(cx - US(5), cy, US(11), US(1), TH.text);
        else if (i == 1) {
            fill(cx - US(5), cy - US(5), US(11), US(1), TH.text);
            fill(cx - US(5), cy + US(5), US(11), US(1), TH.text);
            fill(cx - US(5), cy - US(5), US(1), US(11), TH.text);
            fill(cx + US(5), cy - US(5), US(1), US(11), TH.text);
        } else {
            line(cx - US(5), cy - US(5), cx + US(5), cy + US(5), US(1), TH.text);
            line(cx - US(5), cy + US(5), cx + US(5), cy - US(5), US(1), TH.text);
        }
    }
}

static int wlEdge(int x, int y) { /* 가장자리 크기 바꾸기 (6 px) */
    if (!wlCsd() || WLMAX) return 0;
    int e = 0, m = US(6);
    if (y < m) e |= XDG_TOPLEVEL_RESIZE_EDGE_TOP;
    else if (y >= H - m) e |= XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM;
    if (x < m) e |= XDG_TOPLEVEL_RESIZE_EDGE_LEFT;
    else if (x >= W - m) e |= XDG_TOPLEVEL_RESIZE_EDGE_RIGHT;
    return e;
}

static int wlCsdPress(int x, int y, int button, uint32_t time) { /* 1 = 꾸밈이 처리함 */
    if (!wlCsd() || button != 1) return 0;
    int e = wlEdge(x, y);
    if (e) {
        xdg_toplevel_resize(WTOP, WSEAT, WLPSERIAL, (uint32_t)e);
        return 1;
    }
    if (y < TBH && x >= W - 3 * WLBTNW) {
        int i = (x - (W - 3 * WLBTNW)) / WLBTNW;
        if (i == 0) xdg_toplevel_set_minimized(WTOP);
        else if (i == 1) {
            if (WLMAX) xdg_toplevel_unset_maximized(WTOP);
            else xdg_toplevel_set_maximized(WTOP);
        } else WLQUIT = 1;
        return 1;
    }
    if (y < TBH) {
        int arg = 0;
        if (hitAt(x, y, &arg) != HB_NONE) return 0;
        static uint32_t lastT;
        if (time - lastT < 400) {
            lastT = 0;
            if (WLMAX) xdg_toplevel_unset_maximized(WTOP);
            else xdg_toplevel_set_maximized(WTOP);
            return 1;
        }
        lastT = time;
        xdg_toplevel_move(WTOP, WSEAT, WLPSERIAL);
        return 1;
    }
    return 0;
}

/* ---------- 커서 ---------- */
static void wlCursorSet(void) {
    if (!WPTR) return;
    if (!WCURS || !WCUR || !WCUR->image_count) {
        wl_pointer_set_cursor(WPTR, WLENTERSER, NULL, 0, 0);
        return;
    }
    struct jbwl_cursor_image *im = WCUR->images[0];
    struct wl_buffer *b = wcBuf(im);
    wl_pointer_set_cursor(WPTR, WLENTERSER, WCURS, (int32_t)im->hotspot_x, (int32_t)im->hotspot_y);
    wl_surface_attach(WCURS, b, 0, 0);
    wl_surface_damage_buffer(WCURS, 0, 0, (int32_t)im->width, (int32_t)im->height);
    wl_surface_commit(WCURS);
}

/* ---------- 입력 → jbdev 처리 함수 (X11 판과 같은 곳으로) ---------- */
static unsigned wlMask(void) { return WLMODS; }

static void wlButtonEv(int press, int button, uint32_t time) {
    XButtonEvent e = {0};
    e.type = press ? ButtonPress : ButtonRelease;
    e.x = (int)WLPX;
    e.y = (int)WLPY;
    e.button = (unsigned)button;
    e.state = wlMask();
    e.time = time;
    if (press) evButtonPress(&e);
    else evButtonRelease(&e);
}

static void pEnter(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *s, wl_fixed_t x, wl_fixed_t y) {
    (void)d;
    (void)p;
    (void)s;
    WLENTERSER = serial;
    WLPX = wl_fixed_to_double(x) * WLSCALE;
    WLPY = wl_fixed_to_double(y) * WLSCALE;
    wlCursorSet();
}

static void pLeave(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *s) {
    (void)d;
    (void)p;
    (void)serial;
    (void)s;
    WLPX = WLPY = -1;
    evLeave();
    if (wlCsd()) paintToolbar();
}

static void pMotion(void *d, struct wl_pointer *p, uint32_t time, wl_fixed_t x, wl_fixed_t y) {
    (void)d;
    (void)p;
    (void)time;
    int wasBtn = wlCsd() && (int)WLPY < TBH && (int)WLPX >= W - 3 * WLBTNW;
    WLPX = wl_fixed_to_double(x) * WLSCALE;
    WLPY = wl_fixed_to_double(y) * WLSCALE;
    evMotion((int)WLPX, (int)WLPY, wlMask());
    int isBtn = wlCsd() && (int)WLPY < TBH && (int)WLPX >= W - 3 * WLBTNW;
    if (wasBtn || isBtn) paintToolbar();
}

static void pButton(void *d, struct wl_pointer *p, uint32_t serial, uint32_t time, uint32_t button, uint32_t state) {
    (void)d;
    (void)p;
    WLPSERIAL = WLSERIAL = serial;
    int b = button == 0x110 ? 1 : button == 0x111 ? 3 : button == 0x112 ? 2 : 0;
    if (!b) return;
    if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
        if (wlCsdPress((int)WLPX, (int)WLPY, b, time)) return;
        wlButtonEv(1, b, time);
    } else wlButtonEv(0, b, time);
}

static double WLAXIS;

static void pAxis(void *d, struct wl_pointer *p, uint32_t time, uint32_t axis, wl_fixed_t v) {
    (void)d;
    (void)p;
    if (axis != WL_POINTER_AXIS_VERTICAL_SCROLL) return;
    WLAXIS += wl_fixed_to_double(v);
    while (WLAXIS >= 10) {
        WLAXIS -= 10;
        wlButtonEv(1, 5, time);
    }
    while (WLAXIS <= -10) {
        WLAXIS += 10;
        wlButtonEv(1, 4, time);
    }
}

static void pFrame(void *d, struct wl_pointer *p) {
    (void)d;
    (void)p;
}

static void pAxisSource(void *d, struct wl_pointer *p, uint32_t s) {
    (void)d;
    (void)p;
    (void)s;
}

static void pAxisStop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) {
    (void)d;
    (void)p;
    (void)t;
    (void)a;
    if (a == WL_POINTER_AXIS_VERTICAL_SCROLL) WLAXIS = 0;
}

static void pAxisDiscrete(void *d, struct wl_pointer *p, uint32_t a, int32_t n) {
    (void)d;
    (void)p;
    (void)a;
    (void)n;
}

static void pAxis120(void *d, struct wl_pointer *p, uint32_t a, int32_t n) {
    (void)d;
    (void)p;
    (void)a;
    (void)n;
}

static void pAxisRel(void *d, struct wl_pointer *p, uint32_t a, uint32_t n) {
    (void)d;
    (void)p;
    (void)a;
    (void)n;
}
static const struct wl_pointer_listener WPL = {pEnter,      pLeave,    pMotion,       pButton,  pAxis,   pFrame,
                                               pAxisSource, pAxisStop, pAxisDiscrete, pAxis120, pAxisRel};

static void kKeymap(void *d, struct wl_keyboard *k, uint32_t fmt, int fd, uint32_t size) {
    (void)d;
    (void)k;
    if (fmt != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
        close(fd);
        return;
    }
    char *m = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (m == MAP_FAILED) return;
    if (!XKCTX) XKCTX = xkCtxNew(0);
    void *km = XKCTX ? xkMapFromString(XKCTX, m, 1, 0) : NULL;
    munmap(m, size);
    if (!km) return;
    if (XKST) xkStateUnref(XKST);
    if (XKMAP) xkMapUnref(XKMAP);
    XKMAP = km;
    XKST = xkStateNew(km);
    XKCTRL = xkModIndex(km, "Control");
    XKSHIFT = xkModIndex(km, "Shift");
    XKALT = xkModIndex(km, "Mod1");
}

static void wlTiEnable(int on) {
    if (!WTI) return;
    if (on) {
        zwp_text_input_v3_enable(WTI);
        zwp_text_input_v3_set_content_type(WTI, ZWP_TEXT_INPUT_V3_CONTENT_HINT_NONE,
                                           ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_NORMAL);
    } else zwp_text_input_v3_disable(WTI);
    zwp_text_input_v3_commit(WTI);
}

static void kEnter(void *d, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s, struct wl_array *keys) {
    (void)d;
    (void)k;
    (void)s;
    (void)keys;
    WLSERIAL = serial;
    evFocus(1);
}

static void kLeave(void *d, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s) {
    (void)d;
    (void)k;
    (void)serial;
    (void)s;
    REPKEY = 0;
    evFocus(0);
}

static void wlKeyDo(uint32_t key) {
    if (!XKST) return;
    uint32_t ks = xkOneSym(XKST, key + 8);
    char buf[64];
    int n = 0;
    if (!(WLMODS & ControlMask)) {
        n = xkUtf8(XKST, key + 8, buf, sizeof buf);
        if (n < 0) n = 0;
        if (n >= (int)sizeof buf) n = sizeof buf - 1;
        buf[n] = 0;
        if (n == 1 && ((unsigned char)buf[0] < 32 || buf[0] == 127)) n = 0;
    } /* 제어 글자는 키로만 */
    else
        buf[0] = 0;
    evKey((KeySym)ks, wlMask(), buf, n);
}

static void kKey(void *d, struct wl_keyboard *k, uint32_t serial, uint32_t time, uint32_t key, uint32_t state) {
    (void)d;
    (void)k;
    (void)time;
    WLSERIAL = serial;
    if (state == WL_KEYBOARD_KEY_STATE_PRESSED) {
        wlKeyDo(key);
        if (REPRATE > 0 && (!xkRepeats || xkRepeats(XKMAP, key + 8))) {
            REPKEY = key;
            REPAT = nowMs() + REPDELAY;
        }
    } else if (key == REPKEY) REPKEY = 0;
}

static void kMods(void *d, struct wl_keyboard *k, uint32_t serial, uint32_t dep, uint32_t lat, uint32_t lock,
                  uint32_t group) {
    (void)d;
    (void)k;
    (void)serial;
    if (!XKST) return;
    xkUpdateMask(XKST, dep, lat, lock, 0, 0, group);
    WLMODS = (xkModActive(XKST, XKSHIFT, 8) > 0 ? ShiftMask : 0) |
             (xkModActive(XKST, XKCTRL, 8) > 0 ? ControlMask : 0) | (xkModActive(XKST, XKALT, 8) > 0 ? Mod1Mask : 0);
}

static void kRepeat(void *d, struct wl_keyboard *k, int32_t rate, int32_t delay) {
    (void)d;
    (void)k;
    REPRATE = rate;
    REPDELAY = delay;
}
static const struct wl_keyboard_listener WKL = {kKeymap, kEnter, kLeave, kKey, kMods, kRepeat};

static double wlTimerLeft(void) { return REPKEY ? REPAT - nowMs() : 1e9; }

static void wlTimerRun(void) {
    if (REPKEY && nowMs() >= REPAT) {
        wlKeyDo(REPKEY);
        REPAT = nowMs() + 1000.0 / (REPRATE > 0 ? REPRATE : 25);
    }
}

/* 한글 · 일본어 입력기 (text-input-v3): 확정 글자만 받음 (X11 판도 조합 중 글자는 안 보임) */
static void tiEnter(void *d, struct zwp_text_input_v3 *t, struct wl_surface *s) {
    (void)d;
    (void)t;
    (void)s;
    wlTiEnable(1);
}

static void tiLeave(void *d, struct zwp_text_input_v3 *t, struct wl_surface *s) {
    (void)d;
    (void)t;
    (void)s;
    wlTiEnable(0);
}

static void tiPreedit(void *d, struct zwp_text_input_v3 *t, const char *txt, int32_t b, int32_t e) {
    (void)d;
    (void)t;
    (void)txt;
    (void)b;
    (void)e;
}

static void tiCommit(void *d, struct zwp_text_input_v3 *t, const char *txt) {
    (void)d;
    (void)t;
    if (txt) {
        snprintf(WTICOMMIT, sizeof WTICOMMIT, "%s", txt);
        WTIHAS = 1;
    }
}

static void tiDelete(void *d, struct zwp_text_input_v3 *t, uint32_t b, uint32_t a) {
    (void)d;
    (void)t;
    (void)b;
    (void)a;
}

static void tiDone(void *d, struct zwp_text_input_v3 *t, uint32_t serial) {
    (void)d;
    (void)t;
    (void)serial;
    if (WTIHAS) {
        WTIHAS = 0;
        evKey(0, 0, WTICOMMIT, (int)strlen(WTICOMMIT));
    }
}
static const struct zwp_text_input_v3_listener WTIL = {tiEnter, tiLeave, tiPreedit, tiCommit, tiDelete, tiDone};

/* ---------- 클립보드 ---------- */
static void srcTarget(void *d, struct wl_data_source *s, const char *m) {
    (void)d;
    (void)s;
    (void)m;
}

static void srcSend(void *d, struct wl_data_source *s, const char *m, int fd) {
    (void)d;
    (void)s;
    (void)m;
    size_t o = 0;
    while (CLIPTXT && o < CLIPN) {
        ssize_t w = write(fd, CLIPTXT + o, CLIPN - o);
        if (w <= 0) {
            if (w < 0 && errno == EINTR) continue;
            break;
        }
        o += (size_t)w;
    }
    close(fd);
}

static void srcCancelled(void *d, struct wl_data_source *s) {
    (void)d;
    wl_data_source_destroy(s);
    if (s == WSRC) WSRC = NULL;
}

static void srcDnd(void *d, struct wl_data_source *s) {
    (void)d;
    (void)s;
}

static void srcFinished(void *d, struct wl_data_source *s) {
    (void)d;
    (void)s;
}

static void srcAction(void *d, struct wl_data_source *s, uint32_t a) {
    (void)d;
    (void)s;
    (void)a;
}
static const struct wl_data_source_listener WSRCL = {srcTarget, srcSend, srcCancelled, srcDnd, srcFinished, srcAction};

static void wlClipOwn(void) {
    if (!WDDM || !WDD) return;
    WSRC = wl_data_device_manager_create_data_source(WDDM);
    wl_data_source_add_listener(WSRC, &WSRCL, NULL);
    wl_data_source_offer(WSRC, "text/plain;charset=utf-8");
    wl_data_source_offer(WSRC, "UTF8_STRING");
    wl_data_source_offer(WSRC, "text/plain");
    wl_data_device_set_selection(WDD, WSRC, WLSERIAL);
    wdFlush(WD);
}

static void offOffer(void *d, struct wl_data_offer *o, const char *m) {
    (void)d;
    if (o == WSEL || 1) {
        if (!strcmp(m, "text/plain;charset=utf-8") || !strcmp(m, "UTF8_STRING") || !strcmp(m, "text/plain"))
            wl_proxy_set_user_data((struct wl_proxy *)o, (void *)1);
    }
}

static void offActions(void *d, struct wl_data_offer *o, uint32_t a) {
    (void)d;
    (void)o;
    (void)a;
}

static void offAction(void *d, struct wl_data_offer *o, uint32_t a) {
    (void)d;
    (void)o;
    (void)a;
}
static const struct wl_data_offer_listener WOFL = {offOffer, offActions, offAction};

static void ddOffer(void *d, struct wl_data_device *dd, struct wl_data_offer *o) {
    (void)d;
    (void)dd;
    wl_data_offer_add_listener(o, &WOFL, NULL);
}

static void ddEnter(void *d, struct wl_data_device *dd, uint32_t s, struct wl_surface *sf, wl_fixed_t x, wl_fixed_t y,
                    struct wl_data_offer *o) {
    (void)d;
    (void)dd;
    (void)s;
    (void)sf;
    (void)x;
    (void)y;
    if (o) wl_data_offer_destroy(o);
}

static void ddLeave(void *d, struct wl_data_device *dd) {
    (void)d;
    (void)dd;
}

static void ddMotion(void *d, struct wl_data_device *dd, uint32_t t, wl_fixed_t x, wl_fixed_t y) {
    (void)d;
    (void)dd;
    (void)t;
    (void)x;
    (void)y;
}

static void ddDrop(void *d, struct wl_data_device *dd) {
    (void)d;
    (void)dd;
}

static void ddSelection(void *d, struct wl_data_device *dd, struct wl_data_offer *o) {
    (void)d;
    (void)dd;
    if (WSEL && WSEL != o) wl_data_offer_destroy(WSEL);
    WSEL = o;
}
static const struct wl_data_device_listener WDDL = {ddOffer, ddEnter, ddLeave, ddMotion, ddDrop, ddSelection};

static char *wlClipRead(size_t *outN) { /* 다른 프로그램의 클립보드 (1 초까지 기다림) */
    if (WSRC) {
        if (!CLIPTXT) return NULL;
        *outN = CLIPN;
        char *r = xmalloc(CLIPN + 1);
        memcpy(r, CLIPTXT, CLIPN);
        r[CLIPN] = 0;
        return r;
    }
    if (!WSEL || !wl_proxy_get_user_data((struct wl_proxy *)WSEL)) return NULL;
    int p[2];
    if (pipe(p)) return NULL;
    wl_data_offer_receive(WSEL, "text/plain;charset=utf-8", p[1]);
    close(p[1]);
    wdFlush(WD);
    size_t n = 0, cap = 4096;
    char *r = xmalloc(cap);
    double end = nowMs() + 1000;
    for (;;) {
        struct pollfd pf = {p[0], POLLIN, 0};
        int left = (int)(end - nowMs());
        if (left <= 0 || poll(&pf, 1, left) <= 0) break;
        if (n + 4096 > cap) {
            cap *= 2;
            r = xrealloc(r, cap);
        }
        ssize_t k = read(p[0], r + n, 4096);
        if (k <= 0) break;
        n += (size_t)k;
    }
    close(p[0]);
    r[n] = 0;
    *outN = n;
    return r;
}

/* ---------- 창 ---------- */
static void wmPing(void *d, struct xdg_wm_base *b, uint32_t s) {
    (void)d;
    xdg_wm_base_pong(b, s);
}
static const struct xdg_wm_base_listener WBASEL = {wmPing};

static void xsConfigure(void *d, struct xdg_surface *s, uint32_t serial) {
    (void)d;
    xdg_surface_ack_configure(s, serial);
    /* 설정 크기 = 논리 px · fb = 버퍼 px */
    int w = WLCFGW > 0 ? WLCFGW * WLSCALE : W, h = WLCFGH > 0 ? WLCFGH * WLSCALE : H;
    if (!WLREADY || w != W || h != H) {
        wlFbMake(w, h);
        paintAll();
    }
    if (!WLREADY) {
        WLREADY = 1;
        title();
    }
    WLPEND = 1;
    flush();
}
static const struct xdg_surface_listener WXSL = {xsConfigure};

static void tlConfigure(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st) {
    (void)d;
    (void)t;
    WLCFGW = w;
    WLCFGH = h;
    WLMAX = 0;
    uint32_t *p = st->data;
    for (size_t i = 0; i < st->size / 4; i++)
        if (p[i] == XDG_TOPLEVEL_STATE_MAXIMIZED || p[i] == XDG_TOPLEVEL_STATE_FULLSCREEN) WLMAX = 1;
}

static void tlClose(void *d, struct xdg_toplevel *t) {
    (void)d;
    (void)t;
    WLQUIT = 1;
}

static void tlBounds(void *d, struct xdg_toplevel *t, int32_t w, int32_t h) {
    (void)d;
    (void)t;
    (void)w;
    (void)h;
}

static void tlCaps(void *d, struct xdg_toplevel *t, struct wl_array *c) {
    (void)d;
    (void)t;
    (void)c;
}
static const struct xdg_toplevel_listener WTLL = {tlConfigure, tlClose, tlBounds, tlCaps};

static void decoConfigure(void *d, struct zxdg_toplevel_decoration_v1 *z, uint32_t mode) {
    (void)d;
    (void)z;
    int s = mode == ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE;
    if (s != WLSSD) {
        WLSSD = s;
        if (fb) paintAll();
    }
}
static const struct zxdg_toplevel_decoration_v1_listener WDECOL = {decoConfigure};

static void seatCaps(void *d, struct wl_seat *s, uint32_t caps) {
    (void)d;
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !WPTR) {
        WPTR = wl_seat_get_pointer(s);
        wl_pointer_add_listener(WPTR, &WPL, NULL);
    }
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !WKBD) {
        WKBD = wl_seat_get_keyboard(s);
        wl_keyboard_add_listener(WKBD, &WKL, NULL);
    }
}

static void seatName(void *d, struct wl_seat *s, const char *n) {
    (void)d;
    (void)s;
    (void)n;
}
static const struct wl_seat_listener WSEATL = {seatCaps, seatName};

static void outGeom(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph, int32_t sp,
                    const char *mk, const char *md, int32_t tr) {
    (void)d;
    (void)o;
    (void)x;
    (void)y;
    (void)pw;
    (void)ph;
    (void)sp;
    (void)mk;
    (void)md;
    (void)tr;
}

static void outMode(void *d, struct wl_output *o, uint32_t f, int32_t w, int32_t h, int32_t r) {
    (void)d;
    (void)o;
    (void)f;
    (void)w;
    (void)h;
    (void)r;
}

static void outDone(void *d, struct wl_output *o) {
    (void)d;
    (void)o;
}

/* 처음 열 때만 (가장 큰 출력 배율) */
static void outScale(void *d, struct wl_output *o, int32_t f) {
    (void)d;
    (void)o;
    if (f > WLSCALE && f <= 4) WLSCALE = f;
}
static const struct wl_output_listener WOUTL = {outGeom, outMode, outDone, outScale};

static void regGlobal(void *d, struct wl_registry *r, uint32_t name, const char *ifc, uint32_t ver) {
    (void)d;
#define BIND(I, V) wl_registry_bind(r, name, &I, ver < (V) ? ver : (V))
    if (!strcmp(ifc, "wl_compositor")) WCOMP = BIND(wl_compositor_interface, 4);
    else if (!strcmp(ifc, "wl_shm")) WSHM = BIND(wl_shm_interface, 1);
    else if (!strcmp(ifc, "wl_seat") && !WSEAT) {
        WSEAT = BIND(wl_seat_interface, 5);
        wl_seat_add_listener(WSEAT, &WSEATL, NULL);
    } else if (!strcmp(ifc, "xdg_wm_base")) {
        WBASE = BIND(xdg_wm_base_interface, 2);
        xdg_wm_base_add_listener(WBASE, &WBASEL, NULL);
    } else if (!strcmp(ifc, "zxdg_decoration_manager_v1")) WDECOM = BIND(zxdg_decoration_manager_v1_interface, 1);
    else if (!strcmp(ifc, "wl_data_device_manager")) WDDM = BIND(wl_data_device_manager_interface, 3);
    else if (!strcmp(ifc, "wl_output") && ver >= 2) {
        struct wl_output *o = BIND(wl_output_interface, 2);
        wl_output_add_listener(o, &WOUTL, NULL);
    } else if (!strcmp(ifc, "zwp_text_input_manager_v3")) WTIM = BIND(zwp_text_input_manager_v3_interface, 1);
#undef BIND
}

static void regRemove(void *d, struct wl_registry *r, uint32_t n) {
    (void)d;
    (void)r;
    (void)n;
}
static const struct wl_registry_listener WREGL = {regGlobal, regRemove};

static int wlInit(void) { /* 1 = Wayland 로 엶 · 0 = X11 로 */
    const char *wd = getenv("WAYLAND_DISPLAY");
    if (!wd || !*wd || getenv("JBDEV_X11")) return 0;
    if (!wlLoad()) return 0;
    WD = wdConnect(NULL);
    if (!WD) return 0;
    WREG = wl_display_get_registry(WD);
    wl_registry_add_listener(WREG, &WREGL, NULL);
    wdRoundtrip(WD);
    wdRoundtrip(WD);
    if (!WCOMP || !WSHM || !WBASE) {
        fputs("[wayland] xdg-shell 이 없어 X11 로 엽니다\n", stderr);
        return 0;
    }
    if (WSEAT && WDDM) {
        WDD = wl_data_device_manager_get_data_device(WDDM, WSEAT);
        wl_data_device_add_listener(WDD, &WDDL, NULL);
    }
    if (WSEAT && WTIM) {
        WTI = zwp_text_input_manager_v3_get_text_input(WTIM, WSEAT);
        zwp_text_input_v3_add_listener(WTI, &WTIL, NULL);
    }
    if (wcThemeLoad) {
        const char *cs = getenv("XCURSOR_SIZE");
        void *th = wcThemeLoad(getenv("XCURSOR_THEME"), cs ? atoi(cs) : 24, WSHM);
        if (th) {
            WCUR = wcGet(th, "left_ptr");
            if (!WCUR) WCUR = wcGet(th, "default");
            WCURS = wl_compositor_create_surface(WCOMP);
        }
    }
    WSURF = wl_compositor_create_surface(WCOMP);
    WXS = xdg_wm_base_get_xdg_surface(WBASE, WSURF);
    xdg_surface_add_listener(WXS, &WXSL, NULL);
    WTOP = xdg_surface_get_toplevel(WXS);
    xdg_toplevel_add_listener(WTOP, &WTLL, NULL);
    xdg_toplevel_set_app_id(WTOP, "jbdev");
    xdg_toplevel_set_title(WTOP, "JawBreaker Dev.");
    xdg_toplevel_set_min_size(WTOP, 480, 320);
    if (WLSCALE > 1) wl_surface_set_buffer_scale(WSURF, WLSCALE);
    if (WDECOM) {
        WDECO = zxdg_decoration_manager_v1_get_toplevel_decoration(WDECOM, WTOP);
        zxdg_toplevel_decoration_v1_add_listener(WDECO, &WDECOL, NULL);
        zxdg_toplevel_decoration_v1_set_mode(WDECO, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    }
    wl_surface_commit(WSURF);
    wdFlush(WD);
    return 1;
}

static int wlFd(void) { return wdFd(WD); }

static void wlPump(int readable) { /* 읽을 것이 있으면 읽고 · 쌓인 것을 처리 */
    if (readable) {
        if (wdPrepareRead(WD) == 0) wdReadEvents(WD);
    }
    wdDispatchPending(WD);
}

static int wlPrepare(void) { /* 잠들기 전: 쌓인 것을 다 처리하고 보낼 것을 보냄 · 1 = 아직 처리할 것이 남음 */
    while (wdPrepareRead(WD) != 0) wdDispatchPending(WD);
    wdFlush(WD);
    wdCancelRead(WD);
    return 0;
}
