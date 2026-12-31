/* r01b_window.c — 창 열기 · 화면 단위 · 링크
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- 창 · 그리기 ---------- */
static int RD_VSYNC = 1;
static SDL_Window *win;
static SDL_Renderer *ren;
static int opened, everOpened, sdlInit;
static double lastSize[2];
static char bgNow[8] = "#000";
static int screenScale = 1;
#ifndef JB_WASM
int emu_embedded(void);
#define EMU_EMBED_HINT() emu_embedded()
#endif
static void sdlStart(void) {
    if (sdlInit) return;
    sdlInit = 1;
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
#ifndef JB_WASM
    /* Emulator 탭에 끼운 창: 창을 활성화하는 첫 클릭도 게임 · 편집이 받음 (Windows SDL 은 기본으로 버림 → 우클릭
     * 오버레이가 안 뜸) */
    if (EMU_EMBED_HINT()) SDL_SetHint("SDL_MOUSE_FOCUS_CLICKTHROUGH", "1");
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "화면을 열 수 없습니다: %s\n", SDL_GetError());
        _exit(1);
    }
}

/* 창은 메인 스레드에서만 만들고 그림 (OpenGL 등은 스레드에 묶임) — rd_open 은 표시만 하고 다음 rd_poll 에서 만듦 */
/* GLManager: 이 창의 3D 를 OpenGL 로 (glInit 이 성공했을 때만) */
static int GLON;

int rd_gl_on(void) { return GLON; }

static int glInit(void);
static volatile int wantOpen;

int rd_open(void) {
    if (!opened) {
        opened = 1;
        wantOpen = 1;
    }
    return 1;
}
#ifndef JB_WASM
int emu_embedded(void);
int emu_display(void);
int emu_placed(void);
#define EMU_EMBED() emu_embedded()
#define EMU(x) x
#else
#define EMU_EMBED() 0
#define EMU(x)
#endif
static volatile int FS_PEND;

static void reallyOpen(void) {
    /* 창을 만들기 전에 부른 setFullscreen 은 아래 창 깃발로 바로 들어감 — 남겨 두면 만든 직후 전체 화면을 한 번 더
     * 걸어 (Windows) 창이 오락가락함 */
    wantOpen = 0;
    FS_PEND = 0;
    sdlStart();
    /* Emulator 탭에 끼울 창은 숨긴 채 만들어 끼운 뒤 보임 */
    Uint32 fl = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
                (RT_OPT.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) |
                (RT_OPT.hide || EMU_EMBED() ? SDL_WINDOW_HIDDEN : 0);
    const char *title = P.name && *P.name ? P.name : "Jawbreaker";
#ifndef JB_WASM
    /* GLManager: OpenGL 창 (깊이 24 비트) — 3.3 이 안 되면 창 · 그리기를 지우고 원래대로 (오래된 PC 가 느린 GL 1.1 로
     * 2D 까지 그리지 않게) */
    if (P.gl && !getenv("JDH_NO_GL")) {
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengl");
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, RT_OPT.winW, RT_OPT.winH,
                               fl | SDL_WINDOW_OPENGL);
        if (!win) rt_sys("GLManager: OpenGL 창을 만들 수 없어 원래 그리기로 그립니다 (%s)", SDL_GetError());
        else if (!(ren = SDL_CreateRenderer(win, -1,
                                            SDL_RENDERER_ACCELERATED | (RD_VSYNC ? SDL_RENDERER_PRESENTVSYNC : 0))))
            rt_sys("GLManager: OpenGL 그리기를 만들 수 없어 원래 그리기로 그립니다 (%s)", SDL_GetError());
        else GLON = glInit();
        if (!GLON) {
            if (ren) SDL_DestroyRenderer(ren);
            if (win) SDL_DestroyWindow(win);
            ren = NULL;
            win = NULL;
            SDL_SetHint(SDL_HINT_RENDER_DRIVER, "");
            SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16);
        }
    }
    if (!win) {
#endif
        win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, RT_OPT.winW, RT_OPT.winH, fl);
        if (!win) {
            fprintf(stderr, "창을 만들 수 없습니다: %s\n", SDL_GetError());
            _exit(1);
        }
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (RD_VSYNC ? SDL_RENDERER_PRESENTVSYNC : 0));
        if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
        if (!ren) {
            fprintf(stderr, "그리기를 시작할 수 없습니다: %s\n", SDL_GetError());
            _exit(1);
        }
#ifndef JB_WASM
    }
#else
    /* HTML · APK: glm.setGL = WebGL2 로 3D (깊이 버퍼 · 밉맵) · WebGL2 가 없으면 원래 그리기 */
    if (P.gl && !GLON) GLON = glInit();
#endif
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
#ifndef JB_WASM
    emu_window(win);
#endif
    everOpened = 1;
}

int rd_is_open(void) { return opened; }

static double RD_REFMS; /* 모니터 한 주기 (ms) · rd_fast_vsync 가 잼 */

/* vsync 켠 빠른 모니터면 그 주기 — run.c 가 프레임 간격을 맞춤 */
double rd_refresh_ms(void) { return rd_fast_vsync() ? RD_REFMS : 0; }

/* 진짜 화면 + vsync 켬 + 90 Hz 이상 — 프레임 사이 쉼을 다음 프레임 차례까지로 줄여도 되는 때 (run.c) · 헤드리스
 * (dummy) · vsync 끔은 0 */
int rd_fast_vsync(void) {
#ifndef JB_WASM
    static int cache = -1, chk;
    if (!opened || !ren || !RD_VSYNC) return 0;
    if (cache < 0 || (chk++ % 240) == 0) {
        const char *dv = SDL_GetCurrentVideoDriver();
        SDL_DisplayMode dm;
        cache = dv && strcmp(dv, "dummy") && strcmp(dv, "offscreen") && win &&
                SDL_GetWindowDisplayMode(win, &dm) == 0 && dm.refresh_rate >= 90;
        if (cache) RD_REFMS = 1000.0 / dm.refresh_rate;
    }
    return cache;
#else
    return 0;
#endif
}

void rd_set_bg(const char *hex) { snprintf(bgNow, sizeof bgNow, "%s", hex); }

/* RD_VSYNC 는 위 (창 만들기 전) */ /* dis/oje.setVsync(bit) — 끄면 화면 주사율에 묶이지 않음 (jaw.setFps 까지) · HTML 은 브라우저가 늘 주사율에 맞춤 */
/* dis · oje.setFullscreen(bit) — 테두리 없는 전체 화면 (창 모드는 Windows 화면 합성 때문에 165 Hz 에서 157 ~ 162 에 머묾)
 *   창이 아직 없으면 열 때 · HTML = 브라우저 전체 화면 (키 · 누르기 직후에만 브라우저가 허락) */
#ifdef JB_WASM
__attribute__((import_module("jbwg"), import_name("full"))) void jbwg_full(int on);
#endif
/* FS_PEND (위): 창 바꾸기는 그리는 (주) 스레드에서 — run 스레드에서 바로 부르면 멈춤 (X11 등) */
void rd_set_fullscreen(int on) {
    RT_OPT.fullscreen = on ? 1 : 0;
#ifndef JB_WASM
    FS_PEND = 1;
#else
    jbwg_full(on);
#endif
}

void rd_set_vsync(int on) {
    RD_VSYNC = on ? 1 : 0;
#ifndef JB_WASM
    if (ren) SDL_RenderSetVSync(ren, RD_VSYNC);
#endif
}

static struct {
    int on, x, y, w, h;
} PGV;

/* (0.10.0a PageJaw) 게임 화면 칸: 그리는 동안 · 마우스 셈은 화면 크기 = 칸 크기 · x y = 창 안 자리 (픽셀) */
static int pgCvOn(void) {
    int a, b;
    return pg_canvas(&a, &b);
}

static int AAOV[2]; /* oje.setAntiAliasing: 2 배 판에 그리는 동안 화면 크기는 원래대로 */

/* can.setPIPScene: 장면 칸에 그리는 동안 · 칸 장면의 명령이 도는 동안 화면 크기 = 칸 크기 */
static struct {
    int on, w, h;
} PIPV;

/* 창이 열리기 전에도 displayX · Y 가 열린 뒤와 같게: 시작할 때 모니터 크기 · 배율을 재 둠 (rd_prep · 주 스레드)
 *   REF = Emulator 탭 (JDH_RUN_REF): 화면 단위를 그 모니터의 전체화면과 같게 두고 그림만 탭 크기로 줄임 → 탭 ·
 *     전체화면에서 똑같이 보임 */
static struct {
    int ok, w, h;
    double s;
} MON;

static struct {
    int on, w, h;
} REF;
#ifndef JB_WASM
void rd_prep(void) {
    const char *r = getenv("JDH_RUN_REF");
    int a = 0, b = 0, px = 0;
    if (r && sscanf(r, "%dx%d", &a, &b) == 2) px = 1;
    else if (!r || sscanf(r, "%d:%d", &a, &b) != 2) a = b = 0;
    SDL_SetMainReady();
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) return; /* 화면이 없는 곳: 창을 열 때 오류로 알려 줌 */
    int d = emu_display(), n = SDL_GetNumVideoDisplays();
    if (d < 0 || d >= n) d = 0;
    SDL_Rect q;
    if (SDL_GetDisplayBounds(d, &q) == 0 && q.w > 0 && q.h > 0) {
        float f = 0;
        MON.ok = 1;
        MON.w = q.w;
        MON.h = q.h;
        MON.s = SDL_GetDisplayDPI(d, &f, NULL, NULL) == 0 && f > 24 ? f / 96.0 : 1;
    }
    if (a < 1 || b < 1 || (!px && !MON.ok)) return;
    REF.on = 1;
    REF.w = a;
    REF.h = b;
    if (!px) {
        REF.w = MON.w;
        REF.h = MON.h;
        if ((long long)MON.w * b > (long long)MON.h * a) REF.w = (int)((double)MON.h * a / b + 0.5);
        else REF.h = (int)((double)MON.w * b / a + 0.5);
    }
}

static int refWait(void) { return REF.on && (!ren || (EMU_EMBED() && !emu_placed())); } /* 아직 탭에 놓이지 않음 */
#else
static int refWait(void) { return 0; }
#endif
static void winPix(int *w, int *h) {
    if (refWait()) {
        *w = REF.w;
        *h = REF.h;
        return;
    }
#ifndef JB_WASM
    if (!ren && RT_OPT.fullscreen && MON.ok) {
        *w = MON.w;
        *h = MON.h;
        return;
    }
    if (!ren) {
        *w = RT_OPT.winW;
        *h = RT_OPT.winH;
        return;
    }
#endif
    SDL_GetRendererOutputSize(ren, w, h);
}

static void pixSize(int *w, int *h) {
    if (AAOV[0]) {
        *w = AAOV[0];
        *h = AAOV[1];
        return;
    }
    if (PIPV.on) {
        *w = PIPV.w;
        *h = PIPV.h;
        return;
    }
    if (PGV.on || (PGV.w && pgCvOn())) {
        *w = PGV.w;
        *h = PGV.h;
        return;
    }
    winPix(w, h);
}

/* 화면 단위: 기본 = 화면의 논리 픽셀 (모니터 배율 반영 — 웹의 CSS px 와 같은 크기) · dis.setResol(n) = 짧은 쪽이 n
 * 단위 (그 전에는 늘 720) */
static int resol;

void rd_set_resol(int n) { resol = n; }

int rd_get_resol(void) { return resol; }

static double dpiScale(void) {
    if (!win && MON.ok) return MON.s;
    static double s = 0;
    static Uint32 at = 0;
    static int key[6];
    Uint32 now = SDL_GetTicks();
    /* 창 · 그리기 크기 · 모니터가 바뀌면 바로 다시 잼 — 예전: 창이 열리기 전 · Emulator 탭에 끼우기 전에 잰 값을 1초
     * 동안 써서 오브젝트 크기가 1초 뒤 갑자기 바뀜 */
    int k[6] = {0, 0, 0, 0, 0, 0};
    k[5] = (win ? 1 : 0) | (ren ? 2 : 0);
    if (win) {
        k[0] = SDL_GetWindowDisplayIndex(win);
        SDL_GetWindowSize(win, &k[1], &k[2]);
    }
    if (ren) SDL_GetRendererOutputSize(ren, &k[3], &k[4]);
    /* 그 밖에는 1초마다 다시 잼 (배율 설정을 바꿀 때) */
    if (s > 0 && now - at < 1000 && !memcmp(k, key, sizeof k)) return s;
    memcpy(key, k, sizeof k);
    at = now;
    s = 1;
    float d = 0;
    if (win && SDL_GetDisplayDPI(SDL_GetWindowDisplayIndex(win), &d, NULL, NULL) == 0 && d > 24) s = d / 96.0;
#ifdef JB_WASM
    int have = 1; /* 웹: 캔버스는 처음부터 있음 */
#else
    int have = ren && win;
#endif
    /* 창 크기와 그리는 크기가 다르면 (고해상도 창) 그 비율 */
    {
        int ow, oh, lw, lh;
        if (have) {
            SDL_GetRendererOutputSize(ren, &ow, &oh);
            SDL_GetWindowSize(win, &lw, &lh);
            if (lw > 0 && ow > lw) s = (double)ow / lw;
        }
    }
    return s;
}

static double unitPx(void) {
    int w, h;
    pixSize(&w, &h);
    double m = w < h ? w : h;
    if (resol > 0) return m > 0 ? m / resol : 1;
    double s = dpiScale();
    if (!REF.on || PGV.on || PGV.w) return s;
    int ow, oh;
    winPix(&ow, &oh);
    double k = fmin((double)ow / REF.w, (double)oh / REF.h);
    return k > 0 ? s * k : s;
}

void rd_size(double *w, double *h) {
    if (opened) {
        int pw, ph;
        pixSize(&pw, &ph);
        double u = unitPx();
        lastSize[0] = floor(pw / u + 0.5);
        lastSize[1] = floor(ph / u + 0.5);
        /* 탭 크기의 반올림 차이로 흔들리지 않게 */
        if (REF.on && resol <= 0 && !PIPV.on && !PGV.w) {
            double s = dpiScale(), rw = floor(REF.w / s + 0.5), rh = floor(REF.h / s + 0.5);
            if (fabs(lastSize[0] - rw) <= 4 && fabs(lastSize[1] - rh) <= 4) {
                lastSize[0] = rw;
                lastSize[1] = rh;
            }
        }
    }
    *w = lastSize[0];
    *h = lastSize[1];
}

void rd_screen_scale(int on) { screenScale = on; }

/* 그리기 변환 */
static double TX_d, TX_z, TX_cx, TX_cy, TX_CX, TX_CY;

static inline void w2s(double x, double y, float *ox, float *oy) {
    *ox = (float)(TX_CX + (x - TX_cx) * TX_z * TX_d);
    *oy = (float)(TX_CY - (y - TX_cy) * TX_z * TX_d);
}

static void setView(int ui, DrawList *dl) {
    int w, h;
    pixSize(&w, &h);
    TX_d = unitPx();
    TX_CX = w / 2.0;
    TX_CY = h / 2.0;
    if (ui || !dl->hasCam) {
        TX_z = 1;
        TX_cx = 0;
        TX_cy = 0;
    } else {
        TX_z = dl->camZ;
        TX_cx = dl->camX;
        TX_cy = dl->camY;
    }
}

static SDL_Color col(const char *hex, double a) {
    int r, g, b;
    hexRGB(hex, &r, &g, &b);
    SDL_Color c = {(Uint8)r, (Uint8)g, (Uint8)b, (Uint8)fmax(0, fmin(255, floor(a * 255 + 0.5)))};
    return c;
}

/* 볼록 · 오목 모두 — 부채꼴 삼각형 (편집기는 짝홀 규칙) */
static void fillPoly(const double (*pts)[2], int n, SDL_Color c) {
    if (n < 3) return;
    SDL_Vertex *v = jb_alloc(sizeof(SDL_Vertex) * n);
    int *idx = jb_alloc(sizeof(int) * 3 * (n - 2));
    for (int i = 0; i < n; i++) {
        w2s(pts[i][0], pts[i][1], &v[i].position.x, &v[i].position.y);
        v[i].color = c;
        v[i].tex_coord.x = v[i].tex_coord.y = 0;
    }
    for (int i = 0; i < n - 2; i++) {
        idx[i * 3] = 0;
        idx[i * 3 + 1] = i + 1;
        idx[i * 3 + 2] = i + 2;
    }
    SDL_RenderGeometry(ren, NULL, v, n, idx, 3 * (n - 2));
    free(v);
    free(idx);
}

static void rotPt(double px, double py, double rot, double x, double y, double *ox, double *oy) {
    double c = cos(rot), s = sin(rot), dx = x - px, dy = y - py;
    *ox = px + dx * c - dy * s;
    *oy = py + dx * s + dy * c;
}
