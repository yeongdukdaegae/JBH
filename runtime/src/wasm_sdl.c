/* wasm 판의 작은 SDL (runtime/wasm/sdl/SDL.h) — render.c 의 그리기를 JS (WebGL) 로 넘김
 *   모든 그리기는 삼각형 (SDL_RenderGeometry 꼴) 으로 바꿔 jbwg.geom 하나로 보냄 · 정점은 SDL_Vertex 그대로 (20 바이트)
 *   텍스처의 색 · 투명도 곱 (ColorMod · AlphaMod) 은 C 가 기억했다가 그릴 때 같이 넘김
 *   입력: JS 가 jbw_ev_* 로 넣은 것을 SDL_PollEvent 가 꺼냄
 */
#ifdef JB_WASM
#include "SDL.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define GI(n) __attribute__((import_module("jbwg"), import_name(n)))
#define WEXPORT(n) __attribute__((export_name(n)))
GI("open") void jbwg_open(const char *title);
GI("size") void jbwg_size(int *out4); /* 그리는 픽셀 w · h · 창 (CSS) w · h */
GI("tex_new") int jbwg_tex_new(int w, int h);
GI("tex_up") void jbwg_tex_up(int id, const void *px, int w, int h);
GI("tex_sub") void jbwg_tex_sub(int id, const void *px, int x, int y, int w, int h, int tw, int th);
GI("tex_scale") void jbwg_tex_scale(int id, int linear);
GI("tex_del") void jbwg_tex_del(int id);
GI("vid_tex") int jbwg_vid_tex(int id, int vid); /* <video> 의 장면을 텍스쳐로 → 1 = 장면이 있음 */
/* 색조 · 채도 · 명도를 바꾼 사본 */
GI("vid_adj") int jbwg_vid_adj(int dst, int src, int w, int h, float hue, float sat, float val, int cam);
GI("clear") void jbwg_clear(int r, int g, int b, int a);
GI("geom") void jbwg_geom(int tex, const SDL_Vertex *v, int nv, const int *idx, int ni, int mr, int mg, int mb, int ma);
GI("present") void jbwg_present(void);
GI("msg") void jbwg_msg(const char *title, const char *text);
GI("now") double jbwg_now(void);

struct SDL_Window {
    int dummy;
};

struct SDL_Renderer {
    SDL_Color draw;
};

struct SDL_Texture {
    int id, w, h;
    Uint8 r, g, b, a;
};

static SDL_Window WIN;
static SDL_Renderer REN;

int jbw_tex_id(SDL_Texture *t) { return t ? t->id : 0; }

void jbw_tex_size(SDL_Texture *t, int *w, int *h) {
    *w = t ? t->w : 0;
    *h = t ? t->h : 0;
} /* r03 umipWasm */

void SDL_SetMainReady(void) {}

int SDL_SetHint(const char *n, const char *v) {
    (void)n;
    (void)v;
    return 1;
}

int SDL_Init(Uint32 f) {
    (void)f;
    return 0;
}

void SDL_Quit(void) {}

const char *SDL_GetError(void) { return "wasm"; }

Uint32 SDL_GetTicks(void) { return (Uint32)jbwg_now(); }

SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 f) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)f;
    jbwg_open(title);
    return &WIN;
}

SDL_Renderer *SDL_CreateRenderer(SDL_Window *w, int i, Uint32 f) {
    (void)w;
    (void)i;
    (void)f;
    return &REN;
}

int SDL_SetRenderDrawBlendMode(SDL_Renderer *r, SDL_BlendMode m) {
    (void)r;
    (void)m;
    return 0;
}

int SDL_GetRendererOutputSize(SDL_Renderer *r, int *w, int *h) {
    (void)r;
    int s[4];
    jbwg_size(s);
    *w = s[0];
    *h = s[1];
    return 0;
}

void SDL_GetWindowSize(SDL_Window *wn, int *w, int *h) {
    (void)wn;
    int s[4];
    jbwg_size(s);
    if (w) *w = s[2];
    if (h) *h = s[3];
}

int SDL_GetWindowDisplayIndex(SDL_Window *w) {
    (void)w;
    return 0;
}

/* 배율은 그리는 크기 / 창 크기 (devicePixelRatio) 로 */
int SDL_GetDisplayDPI(int d, float *dd, float *h, float *v) {
    (void)d;
    (void)dd;
    (void)h;
    (void)v;
    return -1;
}

SDL_Texture *SDL_CreateTexture(SDL_Renderer *r, Uint32 fmt, int acc, int w, int h) {
    (void)r;
    (void)fmt;
    (void)acc;
    SDL_Texture *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->id = jbwg_tex_new(w, h);
    t->w = w;
    t->h = h;
    t->r = t->g = t->b = t->a = 255;
    return t;
}

int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *rc, const void *px, int pitch) {
    SDL_Rect r = rc ? *rc : (SDL_Rect){0, 0, t->w, t->h};
    if (r.w <= 0 || r.h <= 0) return 0;
    if (r.x < 0 || r.y < 0 || r.w > t->w - r.x || r.h > t->h - r.y) return -1;
    const unsigned char *p = px;
    if (pitch != r.w * 4) { /* 줄 사이가 떨어진 그림은 붙여서 보냄 (WebGL 1 에는 줄 너비 설정이 없음) */
        static unsigned char *B;
        static size_t cap;
        size_t row = (size_t)r.w * 4, need = row * (size_t)r.h;
        if (need > cap) {
            unsigned char *q = realloc(B, need);
            if (!q) return -1;
            B = q;
            cap = need;
        }
        for (int y = 0; y < r.h; y++) memcpy(B + row * (size_t)y, p + (ptrdiff_t)pitch * y, row);
        p = B;
    }
    if (r.w == t->w && r.h == t->h) jbwg_tex_up(t->id, p, t->w, t->h);
    else jbwg_tex_sub(t->id, p, r.x, r.y, r.w, r.h, t->w, t->h);
    return 0;
}

int jbws_vid_tex(SDL_Texture *t, int vid) { return jbwg_vid_tex(t->id, vid); }

int jbws_vid_adj(SDL_Texture *d, SDL_Texture *s, float h, float sa, float v, int cam) {
    return jbwg_vid_adj(d->id, s->id, d->w, d->h, h, sa, v, cam);
}

int SDL_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode m) {
    (void)t;
    (void)m;
    return 0;
}

int SDL_SetTextureScaleMode(SDL_Texture *t, SDL_ScaleMode m) {
    jbwg_tex_scale(t->id, m == SDL_ScaleModeLinear);
    return 0;
}

int SDL_SetTextureColorMod(SDL_Texture *t, Uint8 r, Uint8 g, Uint8 b) {
    t->r = r;
    t->g = g;
    t->b = b;
    return 0;
}

int SDL_SetTextureAlphaMod(SDL_Texture *t, Uint8 a) {
    t->a = a;
    return 0;
}

void SDL_DestroyTexture(SDL_Texture *t) {
    if (!t) return;
    jbwg_tex_del(t->id);
    free(t);
}

int SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) {
    r->draw.r = cr;
    r->draw.g = cg;
    r->draw.b = cb;
    r->draw.a = ca;
    return 0;
}

int SDL_RenderClear(SDL_Renderer *r) {
    jbwg_clear(r->draw.r, r->draw.g, r->draw.b, r->draw.a);
    return 0;
}

static void quad(SDL_Texture *t, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
                 SDL_Color c) {
    SDL_Vertex v[4] = {
        {{x0, y0}, c, {u0, v0}}, {{x1, y0}, c, {u1, v0}}, {{x1, y1}, c, {u1, v1}}, {{x0, y1}, c, {u0, v1}}};
    static const int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(&REN, t, v, 4, idx, 6);
}

int SDL_RenderFillRectF(SDL_Renderer *r, const SDL_FRect *rc) {
    quad(NULL, rc->x, rc->y, rc->x + rc->w, rc->y + rc->h, 0, 0, 0, 0, r->draw);
    return 0;
}

int SDL_RenderDrawLinesF(SDL_Renderer *r, const SDL_FPoint *p, int n) { /* 1 픽셀 선 = 가는 사각형 */
    for (int i = 0; i + 1 < n; i++) {
        float dx = p[i + 1].x - p[i].x, dy = p[i + 1].y - p[i].y, L = dx * dx + dy * dy;
        if (L <= 0) continue;
        float s = 1.0f / __builtin_sqrtf(L) * 0.5f, nx = -dy * s, ny = dx * s;
        SDL_Vertex v[4] = {{{p[i].x + nx, p[i].y + ny}, r->draw, {0, 0}},
                           {{p[i + 1].x + nx, p[i + 1].y + ny}, r->draw, {0, 0}},
                           {{p[i + 1].x - nx, p[i + 1].y - ny}, r->draw, {0, 0}},
                           {{p[i].x - nx, p[i].y - ny}, r->draw, {0, 0}}};
        static const int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(r, NULL, v, 4, idx, 6);
    }
    return 0;
}

int SDL_RenderGeometry(SDL_Renderer *r, SDL_Texture *t, const SDL_Vertex *v, int nv, const int *idx, int ni) {
    (void)r;
    if (t) jbwg_geom(t->id, v, nv, idx, ni, t->r, t->g, t->b, t->a);
    else jbwg_geom(0, v, nv, idx, ni, 255, 255, 255, 255);
    return 0;
}

int SDL_RenderCopyF(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *src, const SDL_FRect *dst) {
    (void)r;
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    if (src) {
        u0 = (float)src->x / t->w;
        v0 = (float)src->y / t->h;
        u1 = (float)(src->x + src->w) / t->w;
        v1 = (float)(src->y + src->h) / t->h;
    }
    SDL_Color w = {255, 255, 255, 255};
    quad(t, dst->x, dst->y, dst->x + dst->w, dst->y + dst->h, u0, v0, u1, v1, w);
    return 0;
}

void SDL_RenderPresent(SDL_Renderer *r) {
    (void)r;
    jbwg_present();
}

__attribute__((import_module("jbwg"), import_name("readpx"))) int jbwg_readpx(int x, int y, int w, int h, void *p);

/* 반사 구역 찍기 (WebGL2) */
int SDL_RenderReadPixels(SDL_Renderer *r, const SDL_Rect *rc, Uint32 f, void *px, int pitch) {
    (void)r;
    (void)f;
    if (!rc || pitch != rc->w * 4) return -1;
    return jbwg_readpx(rc->x, rc->y, rc->w, rc->h, px) ? 0 : -1;
}

int SDL_ShowSimpleMessageBox(Uint32 f, const char *title, const char *msg, SDL_Window *w) {
    (void)f;
    (void)w;
    jbwg_msg(title, msg);
    return 0;
}

/* ---------- 입력: JS 가 넣고 SDL_PollEvent 가 꺼냄 ---------- */
#define EVQ 512
static SDL_Event Q[EVQ];
static int qh, qt;

static void push(const SDL_Event *e) {
    int n = (qt + 1) % EVQ;
    if (n == qh) return;
    Q[qt] = *e;
    qt = n;
}

int SDL_PollEvent(SDL_Event *e) {
    if (qh == qt) return 0;
    *e = Q[qh];
    qh = (qh + 1) % EVQ;
    return 1;
}

WEXPORT("jbw_ev_key") void jbw_ev_key(int down, int sym, int scancode, int repeat) {
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.repeat = (Uint8)repeat;
    e.key.keysym.sym = sym;
    e.key.keysym.scancode = scancode;
    push(&e);
}

WEXPORT("jbw_ev_mouse") void jbw_ev_mouse(int kind, int button, int x, int y) { /* kind: 0 움직임 · 1 누름 · 2 뗌 */
    SDL_Event e;
    memset(&e, 0, sizeof e);
    if (kind == 0) {
        e.type = SDL_MOUSEMOTION;
        e.motion.x = x;
        e.motion.y = y;
    } else {
        e.type = kind == 1 ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        e.button.button = (Uint8)button;
        e.button.x = x;
        e.button.y = y;
    }
    push(&e);
}

/* kind: 0 움직임 · 1 닿음 · 2 뗌 · x y = 0 ~ 1 */
WEXPORT("jbw_ev_finger") void jbw_ev_finger(int kind, int id, double x, double y) {
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = kind == 0 ? SDL_FINGERMOTION : kind == 1 ? SDL_FINGERDOWN : SDL_FINGERUP;
    e.tfinger.fingerId = id;
    e.tfinger.x = (float)x;
    e.tfinger.y = (float)y;
    push(&e);
}

/* d = 휠 칸 (위 = +) · 터치패드 오므림 · 벌림도 (wasm/jbw/ 가 바꿔 줌) */
WEXPORT("jbw_ev_wheel") void jbw_ev_wheel(double d) {
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_MOUSEWHEEL;
    e.wheel.preciseY = (float)d;
    push(&e);
}

WEXPORT("jbw_ev_window") void jbw_ev_window(int ev) {
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_WINDOWEVENT;
    e.window.event = (Uint8)ev;
    push(&e);
}

/* ---------- 소리: 장치 = JS 의 WebAudio (48000 Hz · 2 채널 · float) · JS 가 jbw_au_mix 로 샘플을 받아 감 ---------- */
GI("au_open") int jbwg_au_open(int rate);
GI("au_pause") void jbwg_au_pause(int on);
static SDL_AudioCallback AU_CB;
static void *AU_UD;

int SDL_InitSubSystem(Uint32 f) {
    (void)f;
    return 0;
}

SDL_AudioDeviceID SDL_OpenAudioDevice(const char *d, int cap, const SDL_AudioSpec *want, SDL_AudioSpec *have,
                                      int allowed) {
    (void)d;
    (void)cap;
    (void)allowed;
    if (!jbwg_au_open(want->freq)) return 0;
    AU_CB = want->callback;
    AU_UD = want->userdata;
    if (have) *have = *want;
    return 1;
}

void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int on) {
    (void)dev;
    jbwg_au_pause(on);
}

void SDL_CloseAudioDevice(SDL_AudioDeviceID dev) {
    (void)dev;
    jbwg_au_pause(1);
    AU_CB = NULL;
}

WEXPORT("jbw_au_mix") void jbw_au_mix(float *out, int frames) {
    if (AU_CB) AU_CB(AU_UD, (Uint8 *)out, frames * 2 * (int)sizeof(float));
    else memset(out, 0, sizeof(float) * 2 * frames);
}

struct SDL_mutex {
    int d;
};

struct SDL_cond {
    int d;
};

static SDL_mutex MX1;
static SDL_cond CD1;

SDL_mutex *SDL_CreateMutex(void) { return &MX1; }

int SDL_LockMutex(SDL_mutex *m) {
    (void)m;
    return 0;
}

int SDL_UnlockMutex(SDL_mutex *m) {
    (void)m;
    return 0;
}

SDL_cond *SDL_CreateCond(void) { return &CD1; }

int SDL_CondSignal(SDL_cond *c) {
    (void)c;
    return 0;
}

int SDL_CondWait(SDL_cond *c, SDL_mutex *m) {
    (void)c;
    (void)m;
    return 0;
}

SDL_Thread *SDL_CreateThread(SDL_ThreadFunction fn, const char *n, void *d) {
    (void)fn;
    (void)n;
    (void)d;
    return NULL;
}
#endif
