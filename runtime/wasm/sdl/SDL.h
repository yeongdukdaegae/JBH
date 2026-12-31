/* wasm 판 (HTML · APK) 의 작은 SDL — render.c 가 쓰는 것만 · 구현은 runtime/src/wasm_sdl.c + runtime/wasm/wasm/jbw/
 *   (WebGL · 입력)
 *   EXE 는 진짜 SDL2 를 씀. 이름 · 뜻은 SDL2 와 같게 (render.c 를 그대로 컴파일하려고).
 */
#ifndef JBW_SDL_H
#define JBW_SDL_H
#include <stdint.h>
#include <stddef.h>
typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef int32_t Sint32;
typedef int64_t Sint64;
typedef uint64_t Uint64;

typedef struct {
    Uint8 r, g, b, a;
} SDL_Color;

typedef struct {
    float x, y;
} SDL_FPoint;

typedef struct {
    float x, y, w, h;
} SDL_FRect;

typedef struct {
    int x, y, w, h;
} SDL_Rect;

/* 20 바이트 (wasm/jbw/ 가 그대로 읽음) */
typedef struct {
    SDL_FPoint position;
    SDL_Color color;
    SDL_FPoint tex_coord;
} SDL_Vertex;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture SDL_Texture;
typedef Sint32 SDL_Keycode;

typedef struct {
    int scancode;
    SDL_Keycode sym;
    Uint16 mod;
} SDL_Keysym;

typedef Sint64 SDL_FingerID;

typedef struct {
    Uint32 type;
    Uint8 state, repeat;
    SDL_Keysym keysym;
} SDL_KeyboardEvent;

typedef struct {
    Uint32 type;
    Uint8 event;
} SDL_WindowEvent;

typedef struct {
    Uint32 type;
    Sint32 x, y;
} SDL_MouseMotionEvent;

typedef struct {
    Uint32 type;
    Uint8 button;
    Sint32 x, y;
} SDL_MouseButtonEvent;

typedef struct {
    Uint32 type;
    SDL_FingerID fingerId;
    float x, y;
} SDL_TouchFingerEvent;

typedef struct {
    Uint32 type;
    float preciseY;
} SDL_MouseWheelEvent;

typedef union {
    Uint32 type;
    SDL_KeyboardEvent key;
    SDL_WindowEvent window;
    SDL_MouseMotionEvent motion;
    SDL_MouseButtonEvent button;
    SDL_TouchFingerEvent tfinger;
    SDL_MouseWheelEvent wheel;
    Uint8 pad[56];
} SDL_Event;

enum {
    SDL_QUIT = 0x100,
    SDL_WINDOWEVENT = 0x200,
    SDL_KEYDOWN = 0x300,
    SDL_KEYUP = 0x301,
    SDL_MOUSEMOTION = 0x400,
    SDL_MOUSEBUTTONDOWN = 0x401,
    SDL_MOUSEBUTTONUP = 0x402,
    SDL_MOUSEWHEEL = 0x403,
    SDL_FINGERDOWN = 0x700,
    SDL_FINGERUP = 0x701,
    SDL_FINGERMOTION = 0x702
};

enum { SDL_WINDOWEVENT_ENTER = 10, SDL_WINDOWEVENT_LEAVE = 11, SDL_WINDOWEVENT_FOCUS_LOST = 13 };

#define SDL_BUTTON_LEFT 1
#define SDL_BUTTON_RIGHT 3
#define SDLK_SCANCODE_MASK (1 << 30)
#define SDL_K(sc) ((sc) | SDLK_SCANCODE_MASK)

enum {
    SDLK_RETURN = '\r',
    SDLK_ESCAPE = 27,
    SDLK_BACKSPACE = 8,
    SDLK_TAB = 9,
    SDLK_SPACE = ' ',
    SDLK_DELETE = 127,
    SDLK_CAPSLOCK = SDL_K(57),
    SDLK_F1 = SDL_K(58),
    SDLK_F12 = SDL_K(69),
    SDLK_INSERT = SDL_K(73),
    SDLK_HOME = SDL_K(74),
    SDLK_PAGEUP = SDL_K(75),
    SDLK_END = SDL_K(77),
    SDLK_PAGEDOWN = SDL_K(78),
    SDLK_RIGHT = SDL_K(79),
    SDLK_LEFT = SDL_K(80),
    SDLK_DOWN = SDL_K(81),
    SDLK_UP = SDL_K(82),
    SDLK_KP_ENTER = SDL_K(88),
    SDLK_LCTRL = SDL_K(224),
    SDLK_LSHIFT = SDL_K(225),
    SDLK_LALT = SDL_K(226),
    SDLK_LGUI = SDL_K(227),
    SDLK_RCTRL = SDL_K(228),
    SDLK_RSHIFT = SDL_K(229),
    SDLK_RALT = SDL_K(230),
    SDLK_RGUI = SDL_K(231)
};

#define SDL_INIT_VIDEO 0x20u
#define SDL_INIT_AUDIO 0x10u
#define SDL_INIT_EVENTS 0x4000u
#define SDL_WINDOW_FULLSCREEN_DESKTOP 0x1001u
#define SDL_WINDOW_RESIZABLE 0x20u
#define SDL_WINDOW_HIDDEN 0x8u
#define SDL_WINDOW_ALLOW_HIGHDPI 0x2000u
#define SDL_WINDOWPOS_CENTERED 0x2FFF0000
#define SDL_RENDERER_SOFTWARE 1
#define SDL_RENDERER_ACCELERATED 2
#define SDL_RENDERER_PRESENTVSYNC 4
#define SDL_PIXELFORMAT_ABGR8888 0x16762004u /* 바이트 차례 R G B A */
#define SDL_TEXTUREACCESS_STATIC 0
#define SDL_TEXTUREACCESS_STREAMING 1

typedef enum { SDL_BLENDMODE_NONE = 0, SDL_BLENDMODE_BLEND = 1 } SDL_BlendMode;

typedef enum { SDL_ScaleModeNearest = 0, SDL_ScaleModeLinear = 1 } SDL_ScaleMode;

#define SDL_HINT_RENDER_SCALE_QUALITY "SDL_RENDER_SCALE_QUALITY"
#define SDL_HINT_MOUSE_TOUCH_EVENTS "SDL_MOUSE_TOUCH_EVENTS"
#define SDL_MESSAGEBOX_ERROR 0x10u

void SDL_SetMainReady(void);
int SDL_SetHint(const char *name, const char *value);
int SDL_Init(Uint32 flags);
void SDL_Quit(void);
const char *SDL_GetError(void);
Uint32 SDL_GetTicks(void);
SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags);
SDL_Renderer *SDL_CreateRenderer(SDL_Window *w, int index, Uint32 flags);
int SDL_SetRenderDrawBlendMode(SDL_Renderer *r, SDL_BlendMode m);
int SDL_GetRendererOutputSize(SDL_Renderer *r, int *w, int *h);
void SDL_GetWindowSize(SDL_Window *w, int *pw, int *ph);
int SDL_GetWindowDisplayIndex(SDL_Window *w);
int SDL_GetDisplayDPI(int display, float *ddpi, float *hdpi, float *vdpi);
SDL_Texture *SDL_CreateTexture(SDL_Renderer *r, Uint32 format, int access, int w, int h);
int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *rect, const void *pixels, int pitch);
int SDL_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode m);
int SDL_SetTextureScaleMode(SDL_Texture *t, SDL_ScaleMode m);
int SDL_SetTextureColorMod(SDL_Texture *t, Uint8 r, Uint8 g, Uint8 b);
int SDL_SetTextureAlphaMod(SDL_Texture *t, Uint8 a);
void SDL_DestroyTexture(SDL_Texture *t);
int SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca);
int SDL_RenderClear(SDL_Renderer *r);
int SDL_RenderFillRectF(SDL_Renderer *r, const SDL_FRect *rect);
int SDL_RenderDrawLinesF(SDL_Renderer *r, const SDL_FPoint *pts, int n);
int SDL_RenderGeometry(SDL_Renderer *r, SDL_Texture *t, const SDL_Vertex *v, int nv, const int *idx, int ni);
int SDL_RenderCopyF(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *src, const SDL_FRect *dst);
void SDL_RenderPresent(SDL_Renderer *r);
int SDL_RenderReadPixels(SDL_Renderer *r, const SDL_Rect *rect, Uint32 format, void *pixels, int pitch);

static inline void *SDL_GetRenderTarget(SDL_Renderer *r) {
    (void)r;
    return 0;
} /* 그리기 판은 언제나 화면 */

static inline int SDL_RenderFlush(SDL_Renderer *r) {
    (void)r;
    return 0;
} /* readpx 가 스스로 비움 */

int SDL_PollEvent(SDL_Event *e);
int SDL_ShowSimpleMessageBox(Uint32 flags, const char *title, const char *msg, SDL_Window *w);
/* 소리 (audio.c) — 장치는 JS 의 WebAudio · 섞기 (callback) 는 JS 가 jbw_au_mix 로 부름 · 잠금 · 신호는 스레드가 없어
 * 아무것도 안 함 */
typedef Uint32 SDL_AudioDeviceID;
typedef Uint16 SDL_AudioFormat;
typedef void (*SDL_AudioCallback)(void *userdata, Uint8 *stream, int len);

typedef struct {
    int freq;
    SDL_AudioFormat format;
    Uint8 channels, silence;
    Uint16 samples, padding;
    Uint32 size;
    SDL_AudioCallback callback;
    void *userdata;
} SDL_AudioSpec;

#define AUDIO_F32SYS 0x8120
#define SDL_zero(x) memset(&(x), 0, sizeof(x))
typedef struct SDL_mutex SDL_mutex;
typedef struct SDL_cond SDL_cond;
typedef struct SDL_Thread SDL_Thread;
typedef int (*SDL_ThreadFunction)(void *);
int SDL_InitSubSystem(Uint32 flags);
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *device, int iscapture, const SDL_AudioSpec *want, SDL_AudioSpec *have,
                                      int allowed);
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on);
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev);
SDL_mutex *SDL_CreateMutex(void);
int SDL_LockMutex(SDL_mutex *m);
int SDL_UnlockMutex(SDL_mutex *m);
SDL_cond *SDL_CreateCond(void);
int SDL_CondSignal(SDL_cond *c);
int SDL_CondWait(SDL_cond *c, SDL_mutex *m);
SDL_Thread *SDL_CreateThread(SDL_ThreadFunction fn, const char *name, void *data);
#include <string.h>
#endif
