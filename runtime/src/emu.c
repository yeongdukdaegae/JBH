/* Emulator 연결 (JawBreaker Dev. 의 공식 플러그인 Emulator 가 씀 · 네이티브만)
 *   환경 변수 (Dev. 가 ▶ 실행 때 플러그인의 runEnv 로 넘김 · 없으면 아무것도 안 함):
 *     JDH_RUN_EMBED  = 부모 창 HWND (10진수) — 게임 창을 그 창 안에 끼움 (Windows) · 부모 크기를 따라감
 *                      리눅스 = 부모 X11 창 id (Dev. 의 cvNative) — X11 로 끼움 (libX11 은 dlopen · SDL 은 x11 로)
 *     JDH_RUN_CTRL   = 제어 파일 (8 KB · 메모리에 펼쳐 공유) — 일시 정지 · 재생 배속 · 매크로 실행 / 중지 · 게임 시각
 *     JDH_RUN_REC    = 입력 기록 파일 (덧붙여 씀) — 한 줄 = "ms d|u 키" (ms = 첫 프레임부터의 게임 시각)
 *     JDH_RUN_PLAY   = 재생할 입력 (같은 형식) · JDH_RUN_PLAYTO = 그 시각에 재생을 끝내고 이어서 실행 (지점 불러오기)
 *                      재생하는 동안은 실제 입력을 받지 않음 · 재생한 입력은 다시 기록하지 않음 (기록 파일에 이미 있음)
 *     JDH_RUN_SEED   = random 의 씨 (지점 재생이 같은 수열을 쓰게)
 *     JDH_RUN_DATA   = 쓰는 파일 (Store · genJson · overWriteFile) 의 폴더 (main.c · 지점마다 따로)
 *     JDH_RUN_SNAP   = 시작할 때 데이터 폴더를 이 폴더로 복사 (지점의 처음 파일 상태 · main.c)
 *   키 이름 = render.c 의 이름 (a · space · left …) · click@x;y · move@x;y · wheel@n · text@글자 (화면 단위)
 *   Alt+Space = 일시 정지 켬 / 끔 (게임에는 넘기지 않음 · render.c)
 *   편집 채널: cmd · cmdSeq → gfx_emu_cmd → reply · cmdDone (자유 시점 · 오브젝트 고르기 · 실행 중 옮기기) */
#ifndef JB_WASM
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#ifdef _WIN32
#include <windows.h>
#include <SDL_syswm.h>
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#else
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#endif

typedef struct { /* 제어 파일 (Emulator 의 emulator.c 와 같은 배치) */
    int magic; /* 'JBEC' */
    volatile int pause; /* 원하는 상태 (플러그인 · Alt+Space 둘 다 씀) */
    volatile int paused; /* 실제 상태 (실행기) */
    volatile int macroSeq; /* 플러그인이 1 늘리면 macro[] 를 지금부터 실행 */
    volatile int macroStop; /* 1 늘리면 매크로 중지 (누른 키는 뗌) */
    volatile int macroRun; /* 실행기: 매크로가 남아 있음 */
    volatile double vt; /* 실행기: 게임 시각 (ms · 첫 프레임부터) */
    volatile int replaying; /* 실행기: 지점까지 재생 중 */
    volatile int pid;
    volatile int frames;
    volatile int speed; /* 재생 배속 × 100 (0 = 100 · 10 ~ 1600) — 플러그인이 씀 */
    char macro[8192]; /* "ms d|u 키" 줄 (ms = 실행 순간부터) */
    volatile int cmdSeq; /* 편집 채널: 플러그인이 cmd 를 쓰고 1 늘림 */
    volatile int cmdDone; /* 실행기: 답 (reply) 을 쓴 뒤 cmdSeq 와 같게 */
    char cmd[1024]; /* pick · info · list · set · cam · outline · collider (gfx.c gfx_emu_cmd) */
    char reply[32768];
    volatile int fullReq; /* 끼운 게임 창에서 F11 → 1 늘림 (플러그인이 전체화면 켬 / 끔) */
    volatile int recReq; /* 끼운 게임 창에서 Alt+R → 1 늘림 (플러그인이 매크로 녹화 시작 / 끝) */
} EmuCtl;

static EmuCtl *CT;
static int lastSeq, lastStop, REPAINT;

/* 편집 명령 뒤 한 번 다시 그림 (일시 정지 중에는 게임 시계가 멈춰 화면을 그리지 않으므로) */
int emu_repaint(void) {
    int r = REPAINT;
    REPAINT = 0;
    return r;
}

void emu_dirty(void) { REPAINT = 1; }

typedef struct {
    double t;
    int down, macro;
    char key[120];
} Ev;

static Ev *Q;
static int nQ, capQ;
static FILE *REC;
static double T0 = -1, PLAYTO = -1;
static int REPLAY, PLAYPAUSE, EDITOK;
static unsigned long long SEED;
static char *DATA;
#ifdef _WIN32
static HWND PARENT, CHILD;
static int lastW = -1, lastH = -1;
#elif defined(__linux__) && !defined(JB_WASM) && !defined(__ANDROID__)
#define EMU_X11 1 /* 리눅스 Dev. 의 Emulator 탭에 끼움 */
#include <dlfcn.h>
#include <SDL.h>

/* SDL_syswm.h 의 그 꼴 (X11 머리 파일 없이) */
typedef struct SDL_SysWMinfo {
    SDL_version version;
    int subsystem;

    union {
        struct {
            void *display;
            unsigned long window;
        } x11;

        unsigned char dummy[64];
    } info;
} SDL_SysWMinfo;

extern SDL_bool SDLCALL SDL_GetWindowWMInfo(SDL_Window *window, SDL_SysWMinfo *info);

typedef struct {
    int x, y, width, height, border_width, depth;
    void *visual;
    unsigned long root;
    int c_class, bit_gravity, win_gravity, backing_store;
    unsigned long backing_planes, backing_pixel;
    int save_under;
    unsigned long colormap;
    int map_installed, map_state;
    long all_event_masks, your_event_mask, do_not_propagate_mask;
    int override_redirect;
    void *screen;
} XWA_;

static struct {
    void *dpy;
    unsigned long par, child;
    int (*reparent)(void *, unsigned long, unsigned long, int, int);
    int (*getAttr)(void *, unsigned long, XWA_ *);
    int (*resize)(void *, unsigned long, unsigned, unsigned);
    int (*mapRaised)(void *, unsigned long);
    int (*flush)(void *);
    int (*focus)(void *, unsigned long, int, unsigned long);
    void *(*errh)(void *);
} XE;

static int lastW = -1, lastH = -1, XBAD;

/* 부모 창이 사라지면 BadWindow — 끝내지 않고 표시만 */
static int xeErr(void *d, void *e) {
    (void)d;
    (void)e;
    XBAD = 1;
    return 0;
}
#endif
static char macroHeld[32][120];
static int nMacroHeld;

static void qAdd(double t, int down, const char *key, int macro) {
    if (nQ == capQ) {
        capQ = capQ ? capQ * 2 : 256;
        Q = jb_realloc(Q, sizeof(Ev) * capQ);
    }
    int i = nQ++;
    while (i > 0 && Q[i - 1].t > t) {
        Q[i] = Q[i - 1];
        i--;
    } /* 시각 차례 (같으면 넣은 차례) */
    Q[i].t = t;
    Q[i].down = down;
    Q[i].macro = macro;
    snprintf(Q[i].key, sizeof Q[i].key, "%s", key);
}

/* "ms d 키" 줄들 → 대기열 (base = 더할 시각) · 돌려줌 = 넣은 개수 */
int emu_keys_add(const char *script, double base, int macro) {
    int n = 0;
    const char *p = script;
    while (p && *p) {
        const char *e = strchr(p, '\n');
        size_t L = e ? (size_t)(e - p) : strlen(p);
        char line[200];
        if (L >= sizeof line) L = sizeof line - 1;
        memcpy(line, p, L);
        line[L] = 0;
        if (L && line[L - 1] == '\r') line[--L] = 0;
        char *a = line;
        while (*a == ' ') a++;
        if (*a && *a != '#') {
            char *b = strchr(a, ' ');
            if (b) {
                *b++ = 0;
                while (*b == ' ') b++;
                char *k = strchr(b, ' ');
                if (k) {
                    *k++ = 0;
                    if (*k) {
                        qAdd(base + atof(a), *b != 'u' && *b != 'U', k, macro);
                        n++;
                    }
                }
            }
        }
        p = e ? e + 1 : NULL;
    }
    return n;
}

static char *readFile(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) {
        fclose(f);
        return NULL;
    }
    char *b = jb_alloc((size_t)n + 1);
    size_t r = fread(b, 1, (size_t)n, f);
    b[r] = 0;
    fclose(f);
    return b;
}

static void ctlOpen(const char *path) {
#ifdef _WIN32
    wchar_t w[1024];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 1024);
    HANDLE f =
        CreateFileW(w, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    HANDLE m = CreateFileMappingW(f, NULL, PAGE_READWRITE, 0, sizeof(EmuCtl), NULL);
    CloseHandle(f);
    if (!m) return;
    CT = (EmuCtl *)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(EmuCtl));
#else
    int fd = open(path, O_RDWR | O_CREAT, 0644);
    if (fd < 0) return;
    if (ftruncate(fd, sizeof(EmuCtl)) == 0) {
        void *p = mmap(NULL, sizeof(EmuCtl), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (p != MAP_FAILED) CT = p;
    }
    close(fd);
#endif
    if (!CT) return;
    CT->magic = 0x4345424A;
    CT->paused = 0;
    CT->macroRun = 0;
    CT->vt = 0;
    CT->frames = 0;
#ifdef _WIN32
    CT->pid = (int)GetCurrentProcessId();
#else
    CT->pid = (int)getpid();
#endif
    lastSeq = CT->macroSeq;
    lastStop = CT->macroStop;
    CT->cmdDone = CT->cmdSeq;
}

void emu_init(void) {
    const char *v;
    if ((v = getenv("JDH_RUN_SEED")) && *v) SEED = strtoull(v, NULL, 10);
    if ((v = getenv("JDH_RUN_DATA")) && *v) DATA = jb_strdup(v);
    if ((v = getenv("JDH_RUN_CTRL")) && *v) ctlOpen(v);
    if ((v = getenv("JDH_RUN_PLAY")) && *v) {
        char *s = readFile(v);
        if (s) {
            emu_keys_add(s, 0, 0);
            free(s);
        }
    }
    if ((v = getenv("JDH_RUN_PLAYTO")) && *v) {
        PLAYTO = atof(v);
        REPLAY = PLAYTO > 0;
    }
    if ((v = getenv("JDH_RUN_REC")) && *v) REC = fopen(v, "ab");
    if ((v = getenv("JDH_RUN_PLAYPAUSE")) && *v == '1') PLAYPAUSE = 1; /* 시점 슬라이더: 그 시각에 도착하면 멈춤 */
    /* 게임 화면 우클릭 · 가운데 클릭 = 편집 (시범적 기능) */
    if ((v = getenv("JDH_RUN_EDIT")) && *v == '1') EDITOK = 1;
#ifdef _WIN32
    if ((v = getenv("JDH_RUN_EMBED")) && *v) PARENT = (HWND)(uintptr_t)strtoull(v, NULL, 10);
    if (PARENT && !IsWindow(PARENT)) PARENT = NULL;
#elif defined(EMU_X11)
    /* 끼우려면 X11 (Wayland 세션에서도 XWayland) */
    if ((v = getenv("JDH_RUN_EMBED")) && *v) {
        XE.par = strtoul(v, NULL, 10);
        if (XE.par) setenv("SDL_VIDEODRIVER", "x11", 1);
    }
#endif
    if (CT) CT->replaying = REPLAY;
    if (REPLAY) rt_fast(1); /* 지점까지 빨리 감기 — 실제 시간을 기다리지 않음 */
    if (CT && CT->speed) rt_speed(CT->speed / 100.0);
    if (CT && CT->pause) rt_pause(1);
}

int emu_embedded(void) {
#ifdef _WIN32
    return PARENT != NULL;
#elif defined(EMU_X11)
    return XE.par != 0;
#else
    return 0;
#endif
}

unsigned long long emu_seed(void) { return SEED; }

const char *emu_data_dir(void) { return DATA; }

int emu_live_input(void) { return !REPLAY; }

int emu_active(void) { return CT != NULL; } /* Emulator 탭 안에서 실행 중 (일시 정지 중 시점 돌리기) */

int emu_edit_ok(void) { return CT != NULL && EDITOK; }

static double vt(void) { return T0 < 0 ? 0 : perf_now() - T0; }

static void recM(int down, const char *key,
                 int macro) { /* 매크로가 한 입력은 D · U (시점 슬라이더는 이것만 다시 넣음) */
    if (!REC || REPLAY) return;
    fprintf(REC, "%.1f %c %s\n", vt(), macro ? (down ? 'D' : 'U') : (down ? 'd' : 'u'), key);
    fflush(REC);
}

static void rec(int down, const char *key) { recM(down, key, 0); }

void emu_key(const char *name, int down) { rec(down, name); }

void emu_text(const char *t) {
    char k[120];
    snprintf(k, sizeof k, "text@%s", t);
    for (char *q = k; *q; q++)
        if (*q == '\n' || *q == '\r') *q = ' ';
    rec(1, k);
}

void emu_wheel(double d) {
    char k[64];
    snprintf(k, sizeof k, "wheel@%g", d);
    rec(1, k);
}

void emu_ptr(int kind, double x, double y) { /* kind 0 움직임 · 1 누름 · 2 뗌 · 3 · 4 오른쪽 단추 누름 · 뗌 */
    char k[96];
    snprintf(k, sizeof k, "%s@%.1f;%.1f", kind > 2 ? "rclick" : kind ? "click" : "move", x, y);
    rec(kind != 2 && kind != 4, k);
#ifdef _WIN32
    if ((kind == 1 || kind == 3) && CHILD) SetFocus(CHILD); /* 끼운 창 — 누르면 키보드도 게임으로 */
#elif defined(EMU_X11)
    if ((kind == 1 || kind == 3) && XE.child && XE.focus) {
        XE.focus(XE.dpy, XE.child, 1 /* RevertToPointerRoot */, 0 /* CurrentTime */);
        XE.flush(XE.dpy);
    }
#endif
}

int emu_placed(void) { /* 탭의 게임 칸 크기가 정해짐 (첫 화면을 그리기 전에는 0) · 맥은 끼우지 않음 */
#if defined(_WIN32) || defined(EMU_X11)
    return lastW >= 64 && lastH >= 64;
#else
    return 1;
#endif
}

int emu_display(void) { /* 끼울 탭이 있는 모니터의 SDL 번호 */
#ifdef _WIN32
    if (!PARENT) return 0;
    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(MonitorFromWindow(GetAncestor(PARENT, GA_ROOT), MONITOR_DEFAULTTONEAREST), &mi)) return 0;
    for (int i = 0, n = SDL_GetNumVideoDisplays(); i < n; i++) {
        SDL_Rect q;
        if (SDL_GetDisplayBounds(i, &q) == 0 && q.x == mi.rcMonitor.left && q.y == mi.rcMonitor.top) return i;
    }
#endif
    return 0;
}

void emu_window(void *sdlWindow) {
#ifdef _WIN32
    if (!PARENT || !sdlWindow) return;
    SDL_SysWMinfo wi;
    SDL_VERSION(&wi.version);
    if (!SDL_GetWindowWMInfo((SDL_Window *)sdlWindow, &wi)) return;
    CHILD = wi.info.win.window;
    LONG_PTR st = GetWindowLongPtrW(CHILD, GWL_STYLE);
    st &= ~(LONG_PTR)(WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU);
    SetWindowLongPtrW(CHILD, GWL_STYLE, st | WS_CHILD | WS_CLIPSIBLINGS);
    SetParent(CHILD, PARENT);
    RECT r;
    GetClientRect(PARENT, &r);
    lastW = r.right;
    lastH = r.bottom;
    SetWindowPos(CHILD, HWND_TOP, 0, 0, r.right, r.bottom, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    SDL_ShowWindow((SDL_Window *)sdlWindow);
#elif defined(EMU_X11)
    if (!XE.par || !sdlWindow) return;
    SDL_SysWMinfo wi;
    memset(&wi, 0, sizeof wi);
    SDL_VERSION(&wi.version);
    if (!SDL_GetWindowWMInfo((SDL_Window *)sdlWindow, &wi) || wi.subsystem != 2 /* SDL_SYSWM_X11 */) {
        XE.par = 0;
        SDL_ShowWindow((SDL_Window *)sdlWindow);
        return;
    }
    void *lib = dlopen("libX11.so.6", RTLD_NOW | RTLD_GLOBAL);
    if (!lib) {
        XE.par = 0;
        SDL_ShowWindow((SDL_Window *)sdlWindow);
        return;
    }
    XE.reparent = (int (*)(void *, unsigned long, unsigned long, int, int))dlsym(lib, "XReparentWindow");
    XE.getAttr = (int (*)(void *, unsigned long, XWA_ *))dlsym(lib, "XGetWindowAttributes");
    XE.resize = (int (*)(void *, unsigned long, unsigned, unsigned))dlsym(lib, "XResizeWindow");
    XE.mapRaised = (int (*)(void *, unsigned long))dlsym(lib, "XMapRaised");
    XE.flush = (int (*)(void *))dlsym(lib, "XFlush");
    XE.focus = (int (*)(void *, unsigned long, int, unsigned long))dlsym(lib, "XSetInputFocus");
    XE.errh = (void *(*)(void *))dlsym(lib, "XSetErrorHandler");
    if (!XE.reparent || !XE.getAttr || !XE.resize || !XE.mapRaised || !XE.flush) {
        XE.par = 0;
        SDL_ShowWindow((SDL_Window *)sdlWindow);
        return;
    }
    if (XE.errh) XE.errh((void *)xeErr);
    XE.dpy = wi.info.x11.display;
    XE.child = wi.info.x11.window;
    XWA_ a;
    memset(&a, 0, sizeof a);
    if (!XE.getAttr(XE.dpy, XE.par, &a)) {
        XE.par = 0;
        SDL_ShowWindow((SDL_Window *)sdlWindow);
        return;
    }
    XE.reparent(XE.dpy, XE.child, XE.par, 0, 0);
    lastW = a.width;
    lastH = a.height;
    XE.resize(XE.dpy, XE.child, (unsigned)(a.width > 0 ? a.width : 1), (unsigned)(a.height > 0 ? a.height : 1));
    SDL_ShowWindow((SDL_Window *)sdlWindow);
    XE.mapRaised(XE.dpy, XE.child);
    XE.flush(XE.dpy);
#else
    (void)sdlWindow;
#endif
}

void emu_macro_stop(void) {
    int w = 0;
    for (int i = 0; i < nQ; i++)
        if (!Q[i].macro) Q[w++] = Q[i];
    nQ = w;
    for (int i = 0; i < nMacroHeld; i++) {
        rd_inject(macroHeld[i], 0);
        recM(0, macroHeld[i], 1);
    }
    nMacroHeld = 0;
}

static void macroTrack(const char *key, int down) {
    int ck = !strncmp(key, "click@", 6) ? 6 : !strncmp(key, "rclick@", 7) ? 7 : 0;
    if (strchr(key, '@') && !ck) return; /* 누르고 떼는 것만 (키 · click · rclick) */
    int hi = -1;
    for (int i = 0; i < nMacroHeld; i++)
        if (!strcmp(macroHeld[i], key) || (ck && !strncmp(key, macroHeld[i], (size_t)ck))) hi = i;
    if (down && hi < 0 && nMacroHeld < 32) snprintf(macroHeld[nMacroHeld++], 120, "%s", key);
    else if (!down && hi >= 0) {
        memmove(macroHeld[hi], macroHeld[nMacroHeld - 1], 120);
        nMacroHeld--;
    }
}
#ifdef _WIN32
/* 끼운 게임 창은 Dev. 와 커서 표시 상태를 함께 씀 (SetParent 가 두 프로그램의 입력을 묶음): 코드 칸이 「입력하는 동안
 *   포인터 숨기기」 로 숨긴 커서가 게임 위로 옮겨도 숨은 채였음
 *   → 커서가 게임 창 위에 있으면 다시 보이게. 터치 · 펜이라 Windows 가 안 그리는 것 (CURSOR_SUPPRESSED = 2) 은 그대로 둠 */
static void curShow(void) {
    if (rd_locked()) return; /* can.lockMouse 로 일부러 숨김 */
    CURSORINFO c;
    c.cbSize = sizeof c;
    if (!GetCursorInfo(&c) || (c.flags & 2) || ((c.flags & 1) && c.hCursor) || WindowFromPoint(c.ptScreenPos) != CHILD)
        return;
    int n = ShowCursor(TRUE);
    for (int i = 0; n < 0 && i < 64; i++) n = ShowCursor(TRUE);
    if (n > 0) ShowCursor(FALSE);
    if (!c.hCursor) SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_ARROW));
}
#endif
void emu_poll(void) {
    if (T0 < 0) T0 = perf_now();
    if (CT) {
        if (CT->pause != RT_PAUSE) rt_pause(CT->pause);
        /* 재생 배속 */
        {
            int sp = CT->speed > 0 ? CT->speed : 100;
            if (sp != (int)(rt_speed_now() * 100 + 0.5)) rt_speed(sp / 100.0);
        }
        CT->paused = RT_PAUSE;
        CT->vt = vt();
        CT->frames++;
        if (CT->macroStop != lastStop) {
            lastStop = CT->macroStop;
            emu_macro_stop();
        }
        if (CT->cmdSeq != CT->cmdDone) { /* 편집 채널 — 일시 정지 중에도 */
            int sq = CT->cmdSeq;
            __sync_synchronize();
            char c[sizeof CT->cmd + 1];
            memcpy(c, CT->cmd, sizeof CT->cmd);
            c[sizeof CT->cmd] = 0;
            gfx_emu_cmd(c, CT->reply, (int)sizeof CT->reply);
            REPAINT = 1;
            __sync_synchronize();
            CT->cmdDone = sq;
        }
        if (CT->macroSeq != lastSeq) {
            lastSeq = CT->macroSeq;
            __sync_synchronize();
            char *s = jb_alloc(sizeof CT->macro + 1);
            memcpy(s, CT->macro, sizeof CT->macro);
            s[sizeof CT->macro] = 0;
            emu_macro_stop();
            emu_keys_add(s, vt(), 1);
            free(s);
        }
    }
    double now = vt();
    int i = 0;
    while (i < nQ && Q[i].t <= now && (!REPLAY || Q[i].t <= PLAYTO || Q[i].macro)) {
        Ev e = Q[i++];
        rd_inject(e.key, e.down);
        /* 매크로가 한 입력도 기록 (지점 재생에 들어가게) */
        if (e.macro) {
            macroTrack(e.key, e.down);
            recM(e.down, e.key, 1);
        }
    }
    if (i) {
        memmove(Q, Q + i, sizeof(Ev) * (nQ - i));
        nQ -= i;
    }
    if (REPLAY && now >= PLAYTO) { /* 지점에 도착 — 남은 (기록 뒤의) 입력은 버리고 멈춤 */
        REPLAY = 0;
        int w = 0;
        for (int k = 0; k < nQ; k++)
            if (Q[k].macro) Q[w++] = Q[k];
        nQ = w;
        if (PLAYPAUSE) {
            rt_pause(1);
            if (CT) CT->pause = 1;
        } /* 시점 슬라이더 = 그 시각에서 멈춘 화면 */
        rt_fast(0);
        REPAINT = 1;
        if (CT) CT->replaying = 0; /* 멈추지 않고 그대로 이어서 (멈추면 불러온 뒤 게임이 굳은 것처럼 보였음) */
        if (PLAYPAUSE) printf("⏸ %.1f초 시점입니다 (일시 정지)\n", PLAYTO / 1000);
        else printf("▶ 지점에 도착했습니다 (%.1f초) — 이어서 실행합니다\n", PLAYTO / 1000);
        fflush(stdout);
    }
    if (CT) {
        int any = 0;
        for (int k = 0; k < nQ; k++)
            if (Q[k].macro) any = 1;
        CT->macroRun = any || nMacroHeld > 0;
        if (!any && nMacroHeld) emu_macro_stop();
    }
#ifdef _WIN32
    if (PARENT && CHILD) {
        if (!IsWindow(PARENT)) {
            fflush(stdout);
            _exit(0);
        } /* 탭 (부모 창) 이 닫힘 */
        curShow();
        RECT r;
        GetClientRect(PARENT, &r);
        if (r.right != lastW || r.bottom != lastH) {
            lastW = r.right;
            lastH = r.bottom;
            SetWindowPos(CHILD, NULL, 0, 0, r.right, r.bottom, SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
#elif defined(EMU_X11)
    if (XE.par && XE.child) { /* 부모 (Dev. 의 cvNative) 크기를 따라감 · 부모가 사라지면 끝 */
        XWA_ a;
        memset(&a, 0, sizeof a);
        XBAD = 0;
        if (!XE.getAttr(XE.dpy, XE.par, &a) || XBAD) {
            fflush(stdout);
            _exit(0);
        }
        if (a.width != lastW || a.height != lastH) {
            lastW = a.width;
            lastH = a.height;
            XE.resize(XE.dpy, XE.child, (unsigned)(a.width > 0 ? a.width : 1), (unsigned)(a.height > 0 ? a.height : 1));
            XE.flush(XE.dpy);
        }
    }
#endif
}

void emu_full_req(void) {
    if (CT && emu_embedded()) CT->fullReq++;
} /* F11 (render.c) */

void emu_rec_req(void) {
    if (CT && emu_embedded()) CT->recReq++;
} /* Alt+R (render.c) */

/* 오버레이를 열면 멈춤 · 닫으면 되돌림 */
void emu_pause_set(int on) {
    on = on ? 1 : 0;
    rt_pause(on);
    if (CT) CT->pause = on;
}

/* 일시 정지 켬 / 끔 (Alt+Space) — 제어 파일에도 (플러그인 단추가 같은 상태를 보게) */
void emu_toggle_pause(void) {
    int on = !RT_PAUSE;
    rt_pause(on);
    if (CT) CT->pause = on;
    printf(on ? "⏸ 일시 정지 (Alt+Space 로 계속)\n" : "▶ 계속\n");
    fflush(stdout);
}

/* 폴더 통째 복사 (JDH_RUN_SNAP) — 하위 폴더 포함 · 덮어씀 */
void emu_copy_tree(const char *src, const char *dst) {
    mkdir(dst, 0755);
    DIR *d = opendir(src);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char *s = jb_fmt("%s/%s", src, e->d_name), *t = jb_fmt("%s/%s", dst, e->d_name);
        struct stat st;
        if (!stat(s, &st)) {
            if (S_ISDIR(st.st_mode)) emu_copy_tree(s, t);
            else {
                FILE *a = fopen(s, "rb"), *b = a ? fopen(t, "wb") : NULL;
                char buf[65536];
                size_t n;
                if (a && b)
                    while ((n = fread(buf, 1, sizeof buf, a)) > 0) fwrite(buf, 1, n, b);
                if (a) fclose(a);
                if (b) fclose(b);
            }
        }
        free(s);
        free(t);
    }
    closedir(d);
}
#else
/* wasm (HTML · APK): Emulator 없음 — render.c · main.c · builtins.c 가 부르는 것만 빈 것으로 */
#include <stddef.h>

void emu_init(void) {}

int emu_repaint(void) { return 0; }

void emu_dirty(void) {}

int emu_embedded(void) { return 0; }

unsigned long long emu_seed(void) { return 0; }

const char *emu_data_dir(void) { return NULL; }

int emu_live_input(void) { return 1; }

int emu_active(void) { return 0; }

int emu_edit_ok(void) { return 0; }

void emu_key(const char *name, int down) {
    (void)name;
    (void)down;
}

void emu_text(const char *t) { (void)t; }

void emu_wheel(double d) { (void)d; }

void emu_ptr(int kind, double x, double y) {
    (void)kind;
    (void)x;
    (void)y;
}

void emu_window(void *w) { (void)w; }

void emu_poll(void) {}

void emu_toggle_pause(void) {}

void emu_pause_set(int on) { (void)on; }

void emu_full_req(void) {}

void emu_copy_tree(const char *src, const char *dst) {
    (void)src;
    (void)dst;
}
#endif

/* 전체 화면 GL 창의 화면 캡처 (Win+Shift+S · PrtSc): 창이 모니터를 꼭 맞게 덮으면 드라이버가 합성기 (DWM) 를 건너뛰고
 *   바로 내보내서,
 * 캡처 도구는 합성기에 남아 있던 한참 전 프레임을 찍음 → Win · PrtSc 를 누르거나 포커스가 떠나면 창을 1 px 내려
 *   합성으로 되돌리고,
 * 돌아와서 0.4 초 지나면 제자리로 (크기는 그대로라 다시 만드는 것 없음) · JDH_NOCAPFIX=1 = 끔 */
void emu_capture_guard(void *sdlWindow, int gl) {
#if defined(_WIN32) && !defined(JB_WASM)
    static int off = -1, moved;
    static HWND h;
    static ULONGLONG back;
    if (off < 0) off = getenv("JDH_NOCAPFIX") != NULL;
    if (off || !gl || !sdlWindow || emu_embedded()) return;
    if (!h) {
        SDL_SysWMinfo wi;
        SDL_VERSION(&wi.version);
        if (!SDL_GetWindowWMInfo((SDL_Window *)sdlWindow, &wi)) {
            off = 1;
            return;
        }
        h = wi.info.win.window;
    }
    if (!(SDL_GetWindowFlags((SDL_Window *)sdlWindow) & SDL_WINDOW_FULLSCREEN)) {
        moved = 0;
        return;
    }
    int want = GetForegroundWindow() != h ||
               ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN) | GetAsyncKeyState(VK_SNAPSHOT)) & 0x8000);
    ULONGLONG t = GetTickCount64();
    if (want) back = t + 400;
    int down = t < back;
    if (down == moved) return;
    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    if (IsIconic(h) || !GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi)) return;
    SetWindowPos(h, NULL, mi.rcMonitor.left, mi.rcMonitor.top + down, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    moved = down;
#else
    (void)sdlWindow;
    (void)gl;
#endif
}
