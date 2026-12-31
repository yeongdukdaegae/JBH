/* 컴퓨터 입력 제어 — jaw.getInputPermit(); (사람이 허락 창에서 허락) → jaw.compClick · compHold ·
 *   compReleaseKey("ctrl, c, lmb …") · jaw.moveCs([x, y])
 *   Windows = SendInput · SetCursorPos  ·  리눅스 = X11 의 XTest (libXtst 를 실행 중에 부름 · Wayland 는 XWayland
 *     창에만 닿음)  ·  맥 = CGEvent (손쉬운 사용 권한을 시스템이 따로 물음)
 *   wasm (HTML · APK) = 안 됨 · 누르고 있던 것은 프로그램이 끝날 때 모두 뗌 · 자리 = 화면 화소 (주 화면 왼쪽 위가 0, 0) */
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef _WIN32
#include <windows.h>
#undef S_OK
#endif
enum { CK_LMB = 1000, CK_RMB, CK_MMB, CK_SUP, CK_SDN };

/* 이름 · Windows 가상 키 (0x100 = 확장 키) · X11 keysym · 맥 키 번호 */
static const struct {
    const char *n;
    int vk;
    unsigned long xk;
    int mk;
} CKEY[] = {{"space", 0x20, 0x20, 49},
            {"enter", 0x0D, 0xff0d, 36},
            {"return", 0x0D, 0xff0d, 36},
            {"esc", 0x1B, 0xff1b, 53},
            {"escape", 0x1B, 0xff1b, 53},
            {"tab", 0x09, 0xff09, 48},
            {"backspace", 0x08, 0xff08, 51},
            {"delete", 0x12E, 0xffff, 117},
            {"insert", 0x12D, 0xff63, 114},
            {"up", 0x126, 0xff52, 126},
            {"down", 0x128, 0xff54, 125},
            {"left", 0x125, 0xff51, 123},
            {"right", 0x127, 0xff53, 124},
            {"home", 0x124, 0xff50, 115},
            {"end", 0x123, 0xff57, 119},
            {"pageup", 0x121, 0xff55, 116},
            {"pagedown", 0x122, 0xff56, 121},
            {"shift", 0xA0, 0xffe1, 56},
            {"ctrl", 0xA2, 0xffe3, 59},
            {"alt", 0xA4, 0xffe9, 58},
            {"meta", 0x15B, 0xffeb, 55},
            {"win", 0x15B, 0xffeb, 55},
            {"cmd", 0x15B, 0xffeb, 55},
            {"capslock", 0x14, 0xffe5, 57},
            {"f1", 0x70, 0xffbe, 122},
            {"f2", 0x71, 0xffbf, 120},
            {"f3", 0x72, 0xffc0, 99},
            {"f4", 0x73, 0xffc1, 118},
            {"f5", 0x74, 0xffc2, 96},
            {"f6", 0x75, 0xffc3, 97},
            {"f7", 0x76, 0xffc4, 98},
            {"f8", 0x77, 0xffc5, 100},
            {"f9", 0x78, 0xffc6, 101},
            {"f10", 0x79, 0xffc7, 109},
            {"f11", 0x7A, 0xffc8, 103},
            {"f12", 0x7B, 0xffc9, 111},
            {"comma", 0xBC, ',', 43},
            {"period", 0xBE, '.', 47},
            {".", 0xBE, '.', 47},
            {"slash", 0xBF, '/', 44},
            {"/", 0xBF, '/', 44},
            {"semicolon", 0xBA, ';', 41},
            {";", 0xBA, ';', 41},
            {"quote", 0xDE, '\'', 39},
            {"'", 0xDE, '\'', 39},
            {"bracketleft", 0xDB, '[', 33},
            {"[", 0xDB, '[', 33},
            {"bracketright", 0xDD, ']', 30},
            {"]", 0xDD, ']', 30},
            {"backslash", 0xDC, '\\', 42},
            {"\\", 0xDC, '\\', 42},
            {"minus", 0xBD, '-', 27},
            {"-", 0xBD, '-', 27},
            {"equal", 0xBB, '=', 24},
            {"=", 0xBB, '=', 24},
            {"backquote", 0xC0, '`', 50},
            {"`", 0xC0, '`', 50},
            {"lmb", 0, 0, CK_LMB},
            {"rmb", 0, 0, CK_RMB},
            {"mmb", 0, 0, CK_MMB},
            {"scroll", 0, 0, CK_SDN},
            {"scrolldown", 0, 0, CK_SDN},
            {"scrollup", 0, 0, CK_SUP},
            {NULL, 0, 0, 0}};

#define NCK ((int)(sizeof CKEY / sizeof *CKEY) - 1)
#ifdef __APPLE__
/* a ~ z · 0 ~ 9 */
static const int MACL[36] = {0, 11, 8,  2, 14, 3, 5,  4, 34, 38, 40, 37, 46, 45, 31, 35, 12, 15,
                             1, 17, 32, 9, 13, 7, 16, 6, 29, 18, 19, 20, 21, 23, 22, 26, 28, 25};
#endif
int comp_key(const char *n) { /* 이름 → 번호 (표 번호 · 200 + 글자) · -1 = 모름 */
    if (n[0] && !n[1] && ((n[0] >= 'a' && n[0] <= 'z') || (n[0] >= '0' && n[0] <= '9'))) return 200 + n[0];
    for (int i = 0; i < NCK; i++)
        if (!strcmp(CKEY[i].n, n)) return i;
    return -1;
}

int comp_is_scroll(int k) { return k >= 0 && k < NCK && CKEY[k].mk >= CK_SUP; }

static int PERMIT;
static unsigned char HELD[512];

int comp_permit(void) { return PERMIT; }
#ifdef JB_WASM
int comp_ask(void) { return 0; }

int comp_send(int k, int down) {
    (void)k;
    (void)down;
    return 0;
}

int comp_pos(double *p) {
    (void)p;
    return 0;
}

int comp_move(double x, double y) {
    (void)x;
    (void)y;
    return 0;
}

void comp_release_all(void) {}
#else
static int raw(int k, int down);

int comp_send(int k, int down) { /* down 1 누름 · 0 뗌 (바퀴는 누를 때 한 칸) */
    if (!PERMIT || k < 0 || k >= 512) return 0;
    if (!raw(k, down)) return 0;
    if (!comp_is_scroll(k)) HELD[k] = (unsigned char)down;
    return 1;
}
#ifdef _WIN32
static int raw(int k, int down) {
    INPUT in;
    memset(&in, 0, sizeof in);
    int t = k < 200 ? CKEY[k].mk : 0;
    if (t >= CK_LMB) {
        in.type = INPUT_MOUSE;
        if (t >= CK_SUP) {
            if (!down) return 1;
            in.mi.dwFlags = MOUSEEVENTF_WHEEL;
            in.mi.mouseData = (DWORD)(t == CK_SUP ? WHEEL_DELTA : -WHEEL_DELTA);
        } else {
            int sw = GetSystemMetrics(SM_SWAPBUTTON), l = t == CK_LMB ? !sw : sw;
            in.mi.dwFlags = t == CK_MMB ? (down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP)
                            : l         ? (down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP)
                                        : (down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP);
        }
    } else {
        int vk = k >= 200 ? k - 200 - (k - 200 >= 'a' ? 32 : 0) : CKEY[k].vk;
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = (WORD)(vk & 0xFF);
        in.ki.wScan = (WORD)MapVirtualKeyW(vk & 0xFF, MAPVK_VK_TO_VSC);
        in.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (vk & 0x100 ? KEYEVENTF_EXTENDEDKEY : 0);
    }
    return SendInput(1, &in, sizeof in) == 1;
}

int comp_pos(double *p) {
    POINT q;
    if (!GetCursorPos(&q)) return 0;
    p[0] = q.x;
    p[1] = q.y;
    return 1;
}

int comp_move(double x, double y) { return PERMIT && SetCursorPos((int)lrint(x), (int)lrint(y)); }

static int askBox(const char *t, const char *m, const char *en) {
    (void)en;
    wchar_t a[256], b[1600];
    MultiByteToWideChar(CP_UTF8, 0, t, -1, a, 256);
    MultiByteToWideChar(CP_UTF8, 0, m, -1, b, 1600);
    return MessageBoxW(NULL, b, a, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_TOPMOST | MB_SETFOREGROUND) == IDYES;
}
#elif defined(__APPLE__)
#include <dlfcn.h>
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;

typedef struct {
    double x, y;
} CPt;

static struct {
    int st;
    void *(*ev)(void *);
    CPt (*loc)(void *);
    void *(*key)(void *, unsigned short, _Bool);
    void *(*mou)(void *, unsigned, CPt, unsigned);
    void *(*scr)(void *, unsigned, unsigned, int, ...);
    void (*post)(unsigned, void *);
    void (*rel)(const void *);
    int (*trust)(void);
} MQ;

static int mqLoad(void) {
    if (MQ.st) return MQ.st > 0;
    MQ.st = -1;
    void *h = dlopen("/System/Library/Frameworks/ApplicationServices.framework/ApplicationServices", RTLD_LAZY);
    if (!h) return 0;
    *(void **)&MQ.ev = dlsym(h, "CGEventCreate");
    *(void **)&MQ.loc = dlsym(h, "CGEventGetLocation");
    *(void **)&MQ.key = dlsym(h, "CGEventCreateKeyboardEvent");
    *(void **)&MQ.mou = dlsym(h, "CGEventCreateMouseEvent");
    *(void **)&MQ.scr = dlsym(h, "CGEventCreateScrollWheelEvent");
    *(void **)&MQ.post = dlsym(h, "CGEventPost");
    *(void **)&MQ.rel = dlsym(h, "CFRelease");
    *(void **)&MQ.trust = dlsym(h, "AXIsProcessTrusted");
    if (MQ.ev && MQ.loc && MQ.key && MQ.mou && MQ.scr && MQ.post && MQ.rel) MQ.st = 1;
    return MQ.st > 0;
}

int comp_pos(double *p) {
    if (!mqLoad()) return 0;
    void *e = MQ.ev(NULL);
    if (!e) return 0;
    CPt q = MQ.loc(e);
    MQ.rel(e);
    p[0] = q.x;
    p[1] = q.y;
    return 1;
}

static int mqPost(void *e) {
    if (!e) return 0;
    MQ.post(0, e);
    MQ.rel(e);
    return 1;
}

static int raw(int k, int down) {
    if (!mqLoad() || (MQ.trust && !MQ.trust())) return 0;
    int t = k < 200 ? CKEY[k].mk : 0;
    if (t >= CK_SUP) return down ? mqPost(MQ.scr(NULL, 1, 1, t == CK_SUP ? 3 : -3)) : 1;
    if (t >= CK_LMB) {
        double p[2] = {0, 0};
        comp_pos(p);
        static const unsigned TY[3][2] = {{2, 1}, {4, 3}, {26, 25}};
        return mqPost(MQ.mou(NULL, TY[t - CK_LMB][down ? 1 : 0], (CPt){p[0], p[1]}, (unsigned)(t - CK_LMB)));
    }
    int c = k >= 200 ? MACL[k - 200 >= 'a' ? k - 200 - 'a' : k - 200 - '0' + 26] : t;
    return mqPost(MQ.key(NULL, (unsigned short)c, down != 0));
}

int comp_move(double x, double y) {
    if (!PERMIT || !mqLoad() || (MQ.trust && !MQ.trust())) return 0;
    int l = HELD[comp_key("lmb")], r = HELD[comp_key("rmb")];
    return mqPost(MQ.mou(NULL, l ? 6 : r ? 7 : 5, (CPt){x, y}, r && !l ? 1 : 0));
}

static int askBox(const char *t, const char *m, const char *en) {
    (void)en; /* 글은 인자로 넘김 (따옴표 걱정 없음) */
    char *a[] = {
        "osascript",
        "-e",
        "on run a",
        "-e",
        "display dialog (item 2 of a) with title (item 1 of a) buttons {\"✕\", \"OK\"} default button 1 cancel button 1 with icon caution",
        "-e",
        "end run",
        (char *)t,
        (char *)m,
        NULL};
    pid_t p;
    int st = 1;
    if (posix_spawnp(&p, "osascript", NULL, NULL, a, environ)) return 0;
    if (waitpid(p, &st, 0) != p) return 0;
    return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}
#else
#include <dlfcn.h>
#include <spawn.h>
#include <sys/wait.h>
#include <SDL.h>
extern char **environ;

static struct {
    int st;
    void *d;
    unsigned char (*code)(void *, unsigned long);
    int (*flush)(void *);
    int (*qp)(void *, unsigned long, unsigned long *, unsigned long *, int *, int *, int *, int *, unsigned *);
    unsigned long (*root)(void *);
    int (*key)(void *, unsigned, int, unsigned long);
    int (*btn)(void *, unsigned, int, unsigned long);
    int (*mov)(void *, int, int, int, unsigned long);
} XT;

static int xtLoad(void) {
    if (XT.st) return XT.st > 0;
    XT.st = -1;
    void *x = dlopen("libX11.so.6", RTLD_LAZY), *t = dlopen("libXtst.so.6", RTLD_LAZY);
    if (!x || !t) return 0;
    void *(*op)(const char *);
    *(void **)&op = dlsym(x, "XOpenDisplay");
    *(void **)&XT.code = dlsym(x, "XKeysymToKeycode");
    *(void **)&XT.flush = dlsym(x, "XFlush");
    *(void **)&XT.qp = dlsym(x, "XQueryPointer");
    *(void **)&XT.root = dlsym(x, "XDefaultRootWindow");
    *(void **)&XT.key = dlsym(t, "XTestFakeKeyEvent");
    *(void **)&XT.btn = dlsym(t, "XTestFakeButtonEvent");
    *(void **)&XT.mov = dlsym(t, "XTestFakeMotionEvent");
    if (!op || !XT.code || !XT.flush || !XT.qp || !XT.root || !XT.key || !XT.btn || !XT.mov || !(XT.d = op(NULL)))
        return 0;
    XT.st = 1;
    return 1;
}

static int raw(int k, int down) {
    if (!xtLoad()) return 0;
    int t = k < 200 ? CKEY[k].mk : 0;
    if (t >= CK_SUP) {
        if (!down) return 1;
        int b = t == CK_SUP ? 4 : 5;
        XT.btn(XT.d, b, 1, 0);
        XT.btn(XT.d, b, 0, 0);
        XT.flush(XT.d);
        return 1;
    }
    if (t >= CK_LMB) {
        XT.btn(XT.d, t == CK_LMB ? 1 : t == CK_RMB ? 3 : 2, down, 0);
        XT.flush(XT.d);
        return 1;
    }
    unsigned c = XT.code(XT.d, k >= 200 ? (unsigned long)(k - 200) : CKEY[k].xk);
    if (!c) return 0;
    XT.key(XT.d, c, down, 0);
    XT.flush(XT.d);
    return 1;
}

int comp_pos(double *p) {
    if (!xtLoad()) return 0;
    unsigned long a, b;
    int x = 0, y = 0, u, v;
    unsigned m;
    if (!XT.qp(XT.d, XT.root(XT.d), &a, &b, &x, &y, &u, &v, &m)) return 0;
    p[0] = x;
    p[1] = y;
    return 1;
}

int comp_move(double x, double y) {
    if (!PERMIT || !xtLoad()) return 0;
    XT.mov(XT.d, -1, (int)lrint(x), (int)lrint(y), 0);
    XT.flush(XT.d);
    return 1;
}

static int askTool(char **a) { /* 1 = 허락 · 0 = 거절 · -1 = 그 도구가 없음 */
    pid_t p;
    int st = 0;
    if (posix_spawnp(&p, a[0], NULL, NULL, a, environ)) return -1;
    if (waitpid(p, &st, 0) != p || !WIFEXITED(st)) return 0;
    int k = WEXITSTATUS(st);
    return k == 0 ? 1 : k == 1 ? 0 : -1;
}

/* zenity → kdialog → SDL 창 (글꼴이 없으면 한글 · 한자가 비므로 영어로) */
static int askBox(const char *t, const char *m, const char *en) {
    if (getenv("DISPLAY") || getenv("WAYLAND_DISPLAY")) {
        char *z[] = {"zenity",           "--question",  "--icon-name=dialog-warning",
                     "--default-cancel", "--no-markup", "--width=420",
                     "--title",          (char *)t,     "--text",
                     (char *)m,          NULL},
             *k[] = {"kdialog", "--title", (char *)t, "--warningyesno", (char *)m, NULL};
        int q = askTool(z);
        if (q < 0) q = askTool(k);
        if (q >= 0) return q;
    }
    m = en;
    SDL_MessageBoxButtonData b[2] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "No"}, {0, 1, "OK"}};
    SDL_MessageBoxData d = {SDL_MESSAGEBOX_WARNING, NULL, t, m, 2, b, NULL};
    int r = 0;
    return SDL_ShowMessageBox(&d, &r) == 0 && r == 1;
}
#endif
void comp_release_all(void) {
    if (!PERMIT) return;
    for (int k = 0; k < 512; k++)
        if (HELD[k]) {
            raw(k, 0);
            HELD[k] = 0;
        }
}

int comp_ask(void) { /* 사람에게 물음 (프로그램을 켤 때마다 · 이미 허락했으면 다시 묻지 않음) */
    if (PERMIT) return 1;
    const char *e = getenv("JB_INPUT_PERMIT");
    int ok; /* 시험용: 1 = 허락 · 0 = 거절 */
    if (e) ok = *e == '1';
    else {
        extern const char *jaw_lang(void);
        const char *l = jaw_lang(), *nm = P.name && *P.name ? P.name : "JawBreaker";
        char m[1400];
        const char *f =
            !strncmp(l, "ko", 2)
                ? "'%s' 이(가) 이 컴퓨터의 마우스와 키보드를 대신 조작하려고 합니다.\n\n허락하면 이 프로그램이 끝날 때까지 다른 프로그램도 누르고 입력할 수 있습니다. 믿을 수 있는 프로그램일 때만 허락하십시오.\n\n허락하시겠습니까?"
            : !strncmp(l, "ja", 2)
                ? "'%s' がこのコンピューターのマウスとキーボードを操作しようとしています。\n\n許可すると、終了するまで他のプログラムも操作できます。信頼できるプログラムの場合だけ許可してください。\n\n許可しますか?"
            : !strcmp(l, "zh-TW")
                ? "「%s」想要控制這台電腦的滑鼠與鍵盤。\n\n允許後，直到程式結束前，它也能操作其他程式。請只允許可信任的程式。\n\n要允許嗎?"
            : !strncmp(l, "zh", 2)
                ? "“%s”想要控制这台电脑的鼠标和键盘。\n\n允许后，直到程序结束前，它也能操作其他程序。请只允许可信任的程序。\n\n要允许吗?"
                : "'%s' wants to control the mouse and keyboard of this computer.\n\nIf you allow it, "
                  "it can also operate other programs until it ends. Allow only programs you trust.\n\nAllow?";
        char en[1000];
        snprintf(m, sizeof m, f, nm);
        snprintf(en, sizeof en,
                 "'%s' wants to control the mouse and keyboard of this computer.\n\nIf you allow it, "
                 "it can also operate other programs until it ends.\nAllow only programs you trust.\n\nAllow?",
                 nm);
        ok = askBox(nm, m, en);
    }
    if (ok) {
        PERMIT = 1;
        atexit(comp_release_all);
    }
    return ok;
}
#endif
