/* l01_font.c — 도구 · 화면 버퍼 · 글꼴
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#define _GNU_SOURCE
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/Xatom.h>
#include <X11/extensions/XShm.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/select.h>
#include <fcntl.h>
#include <unistd.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <errno.h>
#include <dirent.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/wait.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"
#include "../../../sdk/jdh_plugin.h" /* 플러그인 (4단계 · jbdev_plug.c) — API II + cv* */
#include "../../jbp.h"
#include "../../../win/version.h"
/* Wayland (wl.inc · 아래에서 include) */
static int WL, WLQUIT;
static void wlPresent(void);
static void wlFbMake(int w, int h);
static void wlTitle(const char *t);
static void wlClipOwn(void);
static char *wlClipRead(size_t *n);
static void wlPaintButtons(int *bx, int by, int bh);
static int wlCsd(void);
static int WLBTNW;
#define XSYNC() \
    do { \
        if (!WL) XSync(dpy, False); \
    } while (0)
/* 플러그인 (jbdev_plug.c 가 채움) */
static char JDHBIN[4096]; /* jdh 실행 파일 (main 이 찾음) */
/* SIDEMAXL = 사이드바 전체화면 (1 편집기 · 2 + 프로젝트 · 로그) */
static int CVDOC, LEFTSEL = -1, PTHEME = -1, THEMEFIRE, SIDEMAXL;
static int plRightW(void);
static void natSync(void);
static void plSpawnFds(fd_set *rs, int *mx);
static void plSpawnRead(fd_set *rs);
static int plSpawnAny(void);
static void paintRight(void);
static void cvStripIcons(void);
static void cvPaintPanel(void);
static void cvPaintTabNow(void);
static void plButtonsPaint(int *bx, int by, int bh);
static void plFire(int ev, const char *arg);
static void plRunEnvApply(void);
static void plAcAppend(void);
static void plDocsTree(int *root);
static int plCmdRun(int c);
static int menuHidden(int cmd);
static void plMenuCmds(void);
static void plMenuPopup(void);
static void plAskDone(const char *t);
static void plMenuSettings(void);
static void plMenuThemes(void);
static void plSettingsWrite(FILE *f);
static void plSettingsRead(const char *ln);
static int plHasCmds(void);

/* 플러그인 표시: 트리 항목 색 · 글자 (uTreeMark) · 상태 줄 칸 (uStatusSlot) */
typedef struct {
    char *path;
    uint32_t col;
    char badge[8];
} TMark;

static TMark *TMK;
static int NTMK;
static char PLSLOT[160];

static int tmarkOf(const char *p, int dir) {
    if (!p || !NTMK) return -1;
    size_t L = strlen(p);
    for (int i = 0; i < NTMK; i++) {
        if (!strcmp(TMK[i].path, p)) return i;
        if (dir && !strncmp(TMK[i].path, p, L) && TMK[i].path[L] == '/') return i;
    }
    return -1;
}

static double nowMs(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) {
        fputs("메모리가 모자랍니다\n", stderr);
        exit(1);
    }
    return p;
}

static void *xrealloc(void *p, size_t n) {
    p = realloc(p, n ? n : 1);
    if (!p) {
        fputs("메모리가 모자랍니다\n", stderr);
        exit(1);
    }
    return p;
}

/* ================= 화면 (X11 · 공유 메모리 그림판) ================= */
static Display *dpy;
static Window win;
static GC gc;
static Visual *vis;
static int depth;
static XImage *img;
static XShmSegmentInfo shm;
static int useShm;
static uint32_t *fb;
static int W = 1000, H = 700;
static int dx0, dy0, dx1, dy1; /* 이번에 바뀐 사각형 (dx1 <= dx0 = 없음) */
static Atom aDelete, aNetName, aUtf8;
static XIM xim;
static XIC xic;

static void damage(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;
    int x1 = x + w, y1 = y + h;
    if (dx1 <= dx0) {
        dx0 = x;
        dy0 = y;
        dx1 = x1;
        dy1 = y1;
        return;
    }
    if (x < dx0) dx0 = x;
    if (y < dy0) dy0 = y;
    if (x1 > dx1) dx1 = x1;
    if (y1 > dy1) dy1 = y1;
}

static int shmErr;

static int shmHandler(Display *d, XErrorEvent *e) {
    (void)d;
    (void)e;
    shmErr = 1;
    return 0;
}

static void fbFree(void) {
    if (!img) return;
    if (useShm) {
        XShmDetach(dpy, &shm);
        XSync(dpy, False);
        img->data = NULL;
        XDestroyImage(img);
        shmdt(shm.shmaddr);
    } else {
        free(img->data);
        img->data = NULL;
        XDestroyImage(img);
    }
    img = NULL;
    fb = NULL;
}

static void fbMake(int w, int h) {
    if (WL) {
        wlFbMake(w, h);
        return;
    }
    fbFree();
    W = w < 1 ? 1 : w;
    H = h < 1 ? 1 : h;
    useShm = XShmQueryExtension(dpy) && !getenv("JBDEV_NOSHM");
    if (useShm) {
        img = XShmCreateImage(dpy, vis, depth, ZPixmap, NULL, &shm, W, H);
        shm.shmid = img ? shmget(IPC_PRIVATE, (size_t)img->bytes_per_line * H, IPC_CREAT | 0600) : -1;
        if (shm.shmid < 0) {
            if (img) XDestroyImage(img);
            img = NULL;
            useShm = 0;
        } else {
            shm.shmaddr = img->data = shmat(shm.shmid, NULL, 0);
            shm.readOnly = False;
            XErrorHandler old = XSetErrorHandler(shmHandler);
            shmErr = 0;
            XShmAttach(dpy, &shm);
            XSync(dpy, False);
            XSetErrorHandler(old);
            shmctl(shm.shmid, IPC_RMID, NULL); /* 둘 다 놓으면 저절로 사라짐 */
            /* 원격 X 등 */
            if (shmErr) {
                shmdt(shm.shmaddr);
                img->data = NULL;
                XDestroyImage(img);
                img = NULL;
                useShm = 0;
            }
        }
    }
    if (!useShm) img = XCreateImage(dpy, vis, depth, ZPixmap, 0, xmalloc((size_t)W * H * 4), W, H, 32, W * 4);
    fb = (uint32_t *)img->data;
    damage(0, 0, W, H);
}

static int GLYPHNEW; /* 새 글자 그림을 만들었음 → 그린 뒤 글꼴 파일 쪽을 놓음 (fontsTrim) */
static void fontsTrim(void);

static void flush(void) {
    if (WL) {
        wlPresent();
        return;
    }
    if (dx1 <= dx0) return;
    if (dx0 < 0) dx0 = 0;
    if (dy0 < 0) dy0 = 0;
    if (dx1 > W) dx1 = W;
    if (dy1 > H) dy1 = H;
    if (dx1 > dx0 && dy1 > dy0) {
        if (useShm) XShmPutImage(dpy, win, gc, img, dx0, dy0, dx0, dy0, dx1 - dx0, dy1 - dy0, False);
        else XPutImage(dpy, win, gc, img, dx0, dy0, dx0, dy0, dx1 - dx0, dy1 - dy0);
    }
    dx0 = dy0 = dx1 = dy1 = 0;
    XFlush(dpy);
    if (GLYPHNEW) fontsTrim();
}

static int CLX0, CLY0, CLX1 = 1 << 30, CLY1 = 1 << 30;

static void fill(int x, int y, int w, int h, uint32_t c) {
    int x1 = x + w, y1 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    if (x < CLX0) {
        x = CLX0;
    }
    if (y < CLY0) {
        y = CLY0;
    }
    if (x1 > CLX1) {
        x1 = CLX1;
    }
    if (y1 > CLY1) {
        y1 = CLY1;
    }
    for (int j = y; j < y1; j++) {
        uint32_t *p = fb + (size_t)j * W;
        for (int i = x; i < x1; i++) p[i] = c;
    }
}

static uint32_t mixT(uint32_t a, uint32_t b, int t) { /* Windows Dev. 의 mix (t / 256) */
    return ((((a >> 16 & 255) * (256 - t) + (b >> 16 & 255) * t) >> 8) << 16) |
           ((((a >> 8 & 255) * (256 - t) + (b >> 8 & 255) * t) >> 8) << 8) |
           (((a & 255) * (256 - t) + (b & 255) * t) >> 8);
}

static inline uint32_t mix(uint32_t bg, uint32_t fg, int a) { /* a = 0 ~ 255 */
    int ia = 255 - a;
    return (((((bg >> 16) & 255) * ia + ((fg >> 16) & 255) * a) / 255) << 16) |
           (((((bg >> 8) & 255) * ia + ((fg >> 8) & 255) * a) / 255) << 8) |
           ((((bg & 255) * ia + (fg & 255) * a) / 255));
}

/* ================= 글꼴 (mmap · 글자 그림 캐시) ================= */
typedef struct {
    const unsigned char *data;
    size_t size;
    stbtt_fontinfo info;
    int ok;
} TFont;

static TFont fMono, fCjk, fUI, fUIB;

/* 글꼴 자리 (Windows 의 hFontCode · hFontUI · hFontBold · hFontLog 에 해당) — 큰 글꼴 파일은 같은 mmap 을 나눠 씀 */
enum { FT_CODE, FT_UI, FT_BOLD, FT_LOG, FT_N };

typedef struct {
    TFont *f;
    float sc, scCjk;
    int px, asc, h;
} Slot_;

static Slot_ FS[FT_N + 28]; /* 뒤 28 칸 = 플러그인 cvFont (크기만 다른 글꼴) */
static int CW, LH, ASC; /* 코드 칸 너비 · 줄 높이 · 기준선 */
static int UIS = 100; /* 화면 배율 % (고해상도 화면 · JBDEV_SCALE · Xft.dpi · Wayland 출력 배율) */
#define US(x) ((x) * UIS / 100)
static int FONT_PX = 14; /* Windows: Consolas 14 · 줄 높이 22 */

static int fontOpen(TFont *f, const char *path, int needHangul) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    struct stat st;
    if (fstat(fd, &st) || st.st_size < 12) {
        close(fd);
        return 0;
    }
    void *m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (m == MAP_FAILED) return 0;
    stbtt_guard(m, (size_t)st.st_size); /* 등록한 만큼만 읽음 — 안 부르면 InitFont 가 실패 */
    int n = stbtt_GetNumberOfFonts(m);
    if (n < 1) n = 1;
    for (int i = 0; i < n; i++) {
        int off = stbtt_GetFontOffsetForIndex(m, i);
        if (off < 0) break;
        if (!stbtt_InitFont(&f->info, m, off)) continue;
        if (needHangul && !stbtt_FindGlyphIndex(&f->info, 0xAC00)) continue;
        f->data = m;
        f->size = (size_t)st.st_size;
        f->ok = 1;
        return 1;
    }
    stbtt_guard(m, 0);
    munmap(m, (size_t)st.st_size);
    return 0;
}

static void slotSet(int k, TFont *f, int px) {
    Slot_ *s = &FS[k];
    s->f = f;
    s->px = px;
    s->sc = stbtt_ScaleForPixelHeight(&f->info, (float)px);
    s->scCjk = fCjk.ok ? stbtt_ScaleForPixelHeight(&fCjk.info, (float)px) : s->sc;
    int a, d, g;
    stbtt_GetFontVMetrics(&f->info, &a, &d, &g);
    s->asc = (int)(a * s->sc + 0.5f);
    s->h = (int)((a - d) * s->sc + 0.5f);
}

static void fontsLoad(void) {
    static const char *MONO[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
                                 "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
                                 "/usr/share/fonts/dejavu/DejaVuSansMono.ttf",
                                 "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
                                 "/usr/share/fonts/liberation-mono/LiberationMono-Regular.ttf",
                                 "/usr/share/fonts/truetype/ubuntu/UbuntuMono-R.ttf",
                                 NULL};
    static const char *UI[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                               "/usr/share/fonts/TTF/DejaVuSans.ttf",
                               "/usr/share/fonts/dejavu/DejaVuSans.ttf",
                               "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
                               "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf",
                               "/usr/share/fonts/opentype/inter/Inter-Regular.otf",
                               NULL};
    static const char *UIB[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                                "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
                                "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
                                "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
                                "/usr/share/fonts/truetype/ubuntu/Ubuntu-B.ttf",
                                NULL};
    static const char *CJK[] = {"/usr/share/fonts/truetype/nanum/NanumGothicCoding.ttf",
                                "/usr/share/fonts/truetype/nanum/NanumGothic.ttf",
                                "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
                                "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
                                "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc",
                                "/usr/share/fonts/truetype/unfonts-core/UnDotum.ttf",
                                "/usr/share/fonts/opentype/unifont/unifont.otf",
                                NULL};
    for (int i = 0; MONO[i] && !fMono.ok; i++) fontOpen(&fMono, MONO[i], 0);
    for (int i = 0; CJK[i] && !fCjk.ok; i++) fontOpen(&fCjk, CJK[i], 1);
    for (int i = 0; UI[i] && !fUI.ok; i++) fontOpen(&fUI, UI[i], 0);
    for (int i = 0; UIB[i] && !fUIB.ok; i++) fontOpen(&fUIB, UIB[i], 0);
    if (!fMono.ok && fCjk.ok) fMono = fCjk;
    if (!fMono.ok) {
        fputs("글꼴을 찾지 못했습니다 (DejaVu Sans Mono · 나눔고딕 · Noto CJK 중 하나를 깔아 주십시오)\n", stderr);
        exit(1);
    }
    if (!fUI.ok) fUI = fMono;
    if (!fUIB.ok) fUIB = fUI;
    FONT_PX = US(14);
    slotSet(FT_CODE, &fMono, FONT_PX);
    slotSet(FT_UI, &fUI, US(13));
    slotSet(FT_BOLD, &fUIB, US(13));
    slotSet(FT_LOG, &fMono, US(13));
    LH = US(22);
    ASC = (LH - FS[FT_CODE].h) / 2 + FS[FT_CODE].asc; /* 글자를 22 px 줄 가운데에 */
    int adv, lsb;
    stbtt_GetCodepointHMetrics(&fMono.info, 'M', &adv, &lsb);
    CW = (int)(adv * FS[FT_CODE].sc + 0.5f);
    if (CW < 1) CW = 1;
}

static int wide(uint32_t c) { /* 한 칸 · 두 칸 (한글 · 한자 · 가나 · 전각) */
    return (c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0xA4CF) || (c >= 0xAC00 && c <= 0xD7A3) ||
           (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) || (c >= 0xFF00 && c <= 0xFF60) ||
           (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x1F300 && c <= 0x1FAFF);
}

typedef struct {
    uint32_t key;
    int w, h, xo, yo, adv;
    unsigned char *px;
} Glyph;

/* 글꼴 파일 페이지는 새 글자를 만들 때만 읽음 — 다 그렸으면 놓아 줌 (필요하면 커널이 파일에서 다시 읽음 · 캐시에 있는
 * 글자는 다시 안 읽음) */
static void fontsTrim(void) {
    TFont *fs[4] = {&fMono, &fCjk, &fUI, &fUIB};
    for (int i = 0; i < 4; i++) {
        if (!fs[i]->ok) continue;
        int dup = 0;
        for (int k = 0; k < i; k++)
            if (fs[k]->data == fs[i]->data) dup = 1;
        if (!dup) madvise((void *)fs[i]->data, fs[i]->size, MADV_DONTNEED);
    }
    GLYPHNEW = 0;
}

static Glyph *GC_;
static int GCN, GCCAP; /* 열린 주소 해시 (key = (글꼴 << 21 | 글자) + 1) */

static Glyph *glyphF(int ft, uint32_t cp) {
    if (GCN * 2 >= GCCAP) {
        int nc = GCCAP ? GCCAP * 2 : 512;
        Glyph *n = calloc((size_t)nc, sizeof(Glyph));
        if (!n) exit(1);
        for (int i = 0; i < GCCAP; i++)
            if (GC_[i].key) {
                uint32_t h = (GC_[i].key * 2654435761u) & (nc - 1);
                while (n[h].key) h = (h + 1) & (nc - 1);
                n[h] = GC_[i];
            }
        free(GC_);
        GC_ = n;
        GCCAP = nc;
    }
    uint32_t key = (((uint32_t)ft << 21) | (cp & 0x1FFFFF)) + 1, h = (key * 2654435761u) & (GCCAP - 1);
    while (GC_[h].key) {
        if (GC_[h].key == key) return &GC_[h];
        h = (h + 1) & (GCCAP - 1);
    }
    Slot_ *s = &FS[ft];
    TFont *f = s->f;
    float sc = s->sc;
    if (!stbtt_FindGlyphIndex(&f->info, (int)cp) && fCjk.ok && stbtt_FindGlyphIndex(&fCjk.info, (int)cp)) {
        f = &fCjk;
        sc = s->scCjk;
    }
    Glyph *g = &GC_[h];
    g->key = key;
    GCN++;
    GLYPHNEW = 1;
    g->px = stbtt_GetCodepointBitmap(&f->info, 0, sc, (int)cp, &g->w, &g->h, &g->xo, &g->yo);
    int adv, lsb;
    stbtt_GetCodepointHMetrics(&f->info, (int)cp, &adv, &lsb);
    g->adv = (int)(adv * sc + 0.5f);
    return g;
}

/* CLX0 … = 그리기 자르기 (칸마다 · 위 fill 과 같이 씀) */
static void clip(int x, int y, int w, int h) {
    CLX0 = x;
    CLY0 = y;
    CLX1 = x + w;
    CLY1 = y + h;
}

static void noclip(void) {
    CLX0 = CLY0 = 0;
    CLX1 = CLY1 = 1 << 30;
}

static void blit(Glyph *g, int ox, int oy, uint32_t col, int bold, int italicBase) {
    for (int ps = 0; ps < (bold ? 2 : 1); ps++)
        for (int j = 0; j < g->h; j++) {
            int yy = oy + j;
            if (yy < 0 || yy >= H || yy < CLY0 || yy >= CLY1) continue;
            int sh = italicBase ? (italicBase - yy) / 4 : 0;
            uint32_t *row = fb + (size_t)yy * W;
            const unsigned char *src = g->px + (size_t)j * g->w;
            for (int i = 0; i < g->w; i++) {
                int xx = ox + i + ps + sh;
                if (xx < 0 || xx >= W || xx < CLX0 || xx >= CLX1 || !src[i]) continue;
                row[xx] = src[i] == 255 ? col : mix(row[xx], col, src[i]);
            }
        }
}

/* 코드 칸: style 1 = 굵게 (한 번 더 · 1 px 옆) · 2 = 기울임 */
static void drawGlyph(int x, int y, uint32_t cp, uint32_t col, int cells, int clipX1, int style) {
    Glyph *g = glyphF(FT_CODE, cp);
    if (!g->px) return;
    int ox = cells == 1 ? x + g->xo : x + (cells * CW - g->w) / 2, oy = y + ASC + g->yo;
    int c1 = CLX1;
    if (clipX1 < CLX1) CLX1 = clipX1;
    blit(g, ox, oy, col, style == 1, style == 2 ? y + ASC : 0);
    CLX1 = c1;
}

static uint32_t u8next(const char *s, size_t n, size_t *i);

static int textW(int ft, const char *s) {
    int w = 0;
    size_t n = strlen(s), i = 0;
    while (i < n) {
        uint32_t cp = u8next(s, n, &i);
        w += glyphF(ft, cp)->adv;
    }
    return w;
}

/* 높이 h 칸의 가운데 줄에 · 돌려준 값 = 끝 x */
static int drawText(int ft, int x, int y, int h, const char *s, uint32_t col) {
    Slot_ *fs = &FS[ft];
    int base = y + (h - fs->h) / 2 + fs->asc;
    size_t n = strlen(s), i = 0;
    while (i < n) {
        uint32_t cp = u8next(s, n, &i);
        Glyph *g = glyphF(ft, cp);
        if (g->px) blit(g, x + g->xo, base + g->yo, col, 0, 0);
        x += g->adv;
    }
    return x;
}

static uint32_t u8next(const char *s, size_t n, size_t *i) { /* UTF-8 한 글자 (틀린 바이트는 그대로 한 글자) */
    unsigned char c = (unsigned char)s[*i];
    if (c < 0x80) {
        (*i)++;
        return c;
    }
    int k = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    uint32_t v = c & (0x3F >> k);
    if (!k || *i + k >= n) {
        (*i)++;
        return 0xFFFD;
    }
    for (int j = 1; j <= k; j++) {
        unsigned char d = (unsigned char)s[*i + j];
        if ((d & 0xC0) != 0x80) {
            (*i)++;
            return 0xFFFD;
        }
        v = (v << 6) | (d & 0x3F);
    }
    *i += k + 1;
    return v;
}
