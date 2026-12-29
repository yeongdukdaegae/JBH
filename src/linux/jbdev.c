/* JawBreaker Dev. 리눅스판 — 1단계 뼈대
 *   X11 직접 (Xlib + MIT-SHM) · 툴킷 없음 · 글꼴 = stb_truetype (mmap) · 코드 칸 = gap buffer
 *   가만히 있으면 잠 (select) · 바뀐 사각형만 화면에 올림
 *   쓰는 법: jbdev [파일.jb | 프로젝트 폴더]      jbdev --selftest [파일]  (그리기 시간 · 메모리를 찍고 끝)
 *   빌드: cc -O2 -o jbdev src/linux/jbdev.c -Iruntime/vendor -lX11 -lXext -lm */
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
#include "../../sdk/jdh_plugin.h"   /* 플러그인 (4단계 · jbdev_plug.c) — API II + cv* */
#include "../jbp.h"
#include "../../win/version.h"
#define JWCH char
#define JWNL '\n'
#include "../jwsttype.h"
/* Wayland (wl.inc · 아래에서 include) */
static int WL, WLQUIT; static void wlPresent(void); static void wlFbMake(int w, int h); static void wlTitle(const char *t); static void wlClipOwn(void); static char *wlClipRead(size_t *n); static void wlPaintButtons(int *bx, int by, int bh); static int wlCsd(void); static int WLBTNW;
#define XSYNC() do { if (!WL) XSync(dpy, False); } while (0)
/* 플러그인 (jbdev_plug.c 가 채움) */
static char JDHBIN[4096];   /* jdh 실행 파일 (main 이 찾음) */
static int CVDOC, LEFTSEL = -1, PTHEME = -1, THEMEFIRE, SIDEMAXL;   /* SIDEMAXL = 사이드바 전체화면 (1 편집기 · 2 + 프로젝트 · 로그) */
static int plRightW(void); static void natSync(void); static void plSpawnFds(fd_set *rs, int *mx); static void plSpawnRead(fd_set *rs); static int plSpawnAny(void); static void paintRight(void); static void cvStripIcons(void); static void cvPaintPanel(void); static void cvPaintTabNow(void); static void plButtonsPaint(int *bx, int by, int bh);
static void plFire(int ev, const char *arg); static void plRunEnvApply(void); static void plAcAppend(void); static void plDocsTree(int *root); static int plCmdRun(int c); static int menuHidden(int cmd);
static void plMenuCmds(void); static void plMenuPopup(void); static void plAskDone(const char *t); static void plMenuSettings(void); static void plMenuThemes(void); static void plSettingsWrite(FILE *f); static void plSettingsRead(const char *ln); static int plHasCmds(void);

/* 플러그인 표시: 트리 항목 색 · 글자 (uTreeMark) · 상태 줄 칸 (uStatusSlot) */
typedef struct { char *path; uint32_t col; char badge[8]; } TMark;
static TMark *TMK; static int NTMK; static char PLSLOT[160];
static int tmarkOf(const char *p, int dir) {
    if (!p || !NTMK) return -1; size_t L = strlen(p);
    for (int i = 0; i < NTMK; i++) { if (!strcmp(TMK[i].path, p)) return i; if (dir && !strncmp(TMK[i].path, p, L) && TMK[i].path[L] == '/') return i; }
    return -1;
}
static double nowMs(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void *xmalloc(size_t n) { void *p = malloc(n ? n : 1); if (!p) { fputs("메모리가 모자랍니다\n", stderr); exit(1); } return p; }
static void *xrealloc(void *p, size_t n) { p = realloc(p, n ? n : 1); if (!p) { fputs("메모리가 모자랍니다\n", stderr); exit(1); } return p; }

/* ================= 화면 (X11 · 공유 메모리 그림판) ================= */
static Display *dpy; static Window win; static GC gc; static Visual *vis; static int depth;
static XImage *img; static XShmSegmentInfo shm; static int useShm;
static uint32_t *fb; static int W = 1000, H = 700;
static int dx0, dy0, dx1, dy1;   /* 이번에 바뀐 사각형 (dx1 <= dx0 = 없음) */
static Atom aDelete, aNetName, aUtf8;
static XIM xim; static XIC xic;

static void damage(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;
    int x1 = x + w, y1 = y + h;
    if (dx1 <= dx0) { dx0 = x; dy0 = y; dx1 = x1; dy1 = y1; return; }
    if (x < dx0) dx0 = x;
    if (y < dy0) dy0 = y;
    if (x1 > dx1) dx1 = x1;
    if (y1 > dy1) dy1 = y1;
}
static int shmErr;
static int shmHandler(Display *d, XErrorEvent *e) { (void)d; (void)e; shmErr = 1; return 0; }
static void fbFree(void) {
    if (!img) return;
    if (useShm) { XShmDetach(dpy, &shm); XSync(dpy, False); img->data = NULL; XDestroyImage(img); shmdt(shm.shmaddr); }
    else { free(img->data); img->data = NULL; XDestroyImage(img); }
    img = NULL; fb = NULL;
}
static void fbMake(int w, int h) {
    if (WL) { wlFbMake(w, h); return; }
    fbFree(); W = w < 1 ? 1 : w; H = h < 1 ? 1 : h;
    useShm = XShmQueryExtension(dpy) && !getenv("JBDEV_NOSHM");
    if (useShm) {
        img = XShmCreateImage(dpy, vis, depth, ZPixmap, NULL, &shm, W, H);
        shm.shmid = img ? shmget(IPC_PRIVATE, (size_t)img->bytes_per_line * H, IPC_CREAT | 0600) : -1;
        if (shm.shmid < 0) { if (img) XDestroyImage(img); img = NULL; useShm = 0; }
        else {
            shm.shmaddr = img->data = shmat(shm.shmid, NULL, 0); shm.readOnly = False;
            XErrorHandler old = XSetErrorHandler(shmHandler); shmErr = 0;
            XShmAttach(dpy, &shm); XSync(dpy, False); XSetErrorHandler(old);
            shmctl(shm.shmid, IPC_RMID, NULL);   /* 둘 다 놓으면 저절로 사라짐 */
            if (shmErr) { shmdt(shm.shmaddr); img->data = NULL; XDestroyImage(img); img = NULL; useShm = 0; }   /* 원격 X 등 */
        }
    }
    if (!useShm) img = XCreateImage(dpy, vis, depth, ZPixmap, 0, xmalloc((size_t)W * H * 4), W, H, 32, W * 4);
    fb = (uint32_t *)img->data;
    damage(0, 0, W, H);
}
static int GLYPHNEW;   /* 새 글자 그림을 만들었음 → 그린 뒤 글꼴 파일 쪽을 놓음 (fontsTrim) */
static void fontsTrim(void);
static void flush(void) {
    if (WL) { wlPresent(); return; }
    if (dx1 <= dx0) return;
    if (dx0 < 0) dx0 = 0;
    if (dy0 < 0) dy0 = 0;
    if (dx1 > W) dx1 = W;
    if (dy1 > H) dy1 = H;
    if (dx1 > dx0 && dy1 > dy0) {
        if (useShm) XShmPutImage(dpy, win, gc, img, dx0, dy0, dx0, dy0, dx1 - dx0, dy1 - dy0, False);
        else XPutImage(dpy, win, gc, img, dx0, dy0, dx0, dy0, dx1 - dx0, dy1 - dy0);
    }
    dx0 = dy0 = dx1 = dy1 = 0; XFlush(dpy);
    if (GLYPHNEW) fontsTrim();
}
static int CLX0, CLY0, CLX1 = 1 << 30, CLY1 = 1 << 30;
static void fill(int x, int y, int w, int h, uint32_t c) {
    int x1 = x + w, y1 = y + h; if (x < 0) x = 0; if (y < 0) y = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
    if (x < CLX0) { x = CLX0; }
    if (y < CLY0) { y = CLY0; }
    if (x1 > CLX1) { x1 = CLX1; }
    if (y1 > CLY1) { y1 = CLY1; }
    for (int j = y; j < y1; j++) { uint32_t *p = fb + (size_t)j * W; for (int i = x; i < x1; i++) p[i] = c; }
}
static uint32_t mixT(uint32_t a, uint32_t b, int t) {   /* Windows Dev. 의 mix (t / 256) */
    return ((((a >> 16 & 255) * (256 - t) + (b >> 16 & 255) * t) >> 8) << 16) | ((((a >> 8 & 255) * (256 - t) + (b >> 8 & 255) * t) >> 8) << 8) | (((a & 255) * (256 - t) + (b & 255) * t) >> 8);
}
static inline uint32_t mix(uint32_t bg, uint32_t fg, int a) {   /* a = 0 ~ 255 */
    int ia = 255 - a;
    return (((((bg >> 16) & 255) * ia + ((fg >> 16) & 255) * a) / 255) << 16) | (((((bg >> 8) & 255) * ia + ((fg >> 8) & 255) * a) / 255) << 8) | ((((bg & 255) * ia + (fg & 255) * a) / 255));
}

/* ================= 글꼴 (mmap · 글자 그림 캐시) ================= */
typedef struct { const unsigned char *data; size_t size; stbtt_fontinfo info; int ok; } TFont;
static TFont fMono, fCjk, fUI, fUIB;
/* 글꼴 자리 (Windows 의 hFontCode · hFontUI · hFontBold · hFontLog 에 해당) — 큰 글꼴 파일은 같은 mmap 을 나눠 씀 */
enum { FT_CODE, FT_UI, FT_BOLD, FT_LOG, FT_N };
typedef struct { TFont *f; float sc, scCjk; int px, asc, h; } Slot_;
static Slot_ FS[FT_N + 28];   /* 뒤 28 칸 = 플러그인 cvFont (크기만 다른 글꼴) */
static int CW, LH, ASC;   /* 코드 칸 너비 · 줄 높이 · 기준선 */
static int UIS = 100;   /* 화면 배율 % (고해상도 화면 · JBDEV_SCALE · Xft.dpi · Wayland 출력 배율) */
#define US(x) ((x) * UIS / 100)
static int FONT_PX = 14;   /* Windows: Consolas 14 · 줄 높이 22 */
static int fontOpen(TFont *f, const char *path, int needHangul) {
    int fd = open(path, O_RDONLY); if (fd < 0) return 0;
    struct stat st; if (fstat(fd, &st) || st.st_size < 12) { close(fd); return 0; }
    void *m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); close(fd);
    if (m == MAP_FAILED) return 0;
    int n = stbtt_GetNumberOfFonts(m); if (n < 1) n = 1;
    for (int i = 0; i < n; i++) {
        int off = stbtt_GetFontOffsetForIndex(m, i); if (off < 0) break;
        if (!stbtt_InitFont(&f->info, m, off)) continue;
        if (needHangul && !stbtt_FindGlyphIndex(&f->info, 0xAC00)) continue;
        f->data = m; f->size = (size_t)st.st_size; f->ok = 1; return 1;
    }
    munmap(m, (size_t)st.st_size); return 0;
}
static void slotSet(int k, TFont *f, int px) {
    Slot_ *s = &FS[k]; s->f = f; s->px = px; s->sc = stbtt_ScaleForPixelHeight(&f->info, (float)px); s->scCjk = fCjk.ok ? stbtt_ScaleForPixelHeight(&fCjk.info, (float)px) : s->sc;
    int a, d, g; stbtt_GetFontVMetrics(&f->info, &a, &d, &g); s->asc = (int)(a * s->sc + 0.5f); s->h = (int)((a - d) * s->sc + 0.5f);
}
static void fontsLoad(void) {
    static const char *MONO[] = { "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", "/usr/share/fonts/TTF/DejaVuSansMono.ttf", "/usr/share/fonts/dejavu/DejaVuSansMono.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf", "/usr/share/fonts/liberation-mono/LiberationMono-Regular.ttf", "/usr/share/fonts/truetype/ubuntu/UbuntuMono-R.ttf", NULL };
    static const char *UI[] = { "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf", "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf", "/usr/share/fonts/opentype/inter/Inter-Regular.otf", NULL };
    static const char *UIB[] = { "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf", "/usr/share/fonts/truetype/ubuntu/Ubuntu-B.ttf", NULL };
    static const char *CJK[] = { "/usr/share/fonts/truetype/nanum/NanumGothicCoding.ttf", "/usr/share/fonts/truetype/nanum/NanumGothic.ttf",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc", "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/unfonts-core/UnDotum.ttf", "/usr/share/fonts/opentype/unifont/unifont.otf", NULL };
    for (int i = 0; MONO[i] && !fMono.ok; i++) fontOpen(&fMono, MONO[i], 0);
    for (int i = 0; CJK[i] && !fCjk.ok; i++) fontOpen(&fCjk, CJK[i], 1);
    for (int i = 0; UI[i] && !fUI.ok; i++) fontOpen(&fUI, UI[i], 0);
    for (int i = 0; UIB[i] && !fUIB.ok; i++) fontOpen(&fUIB, UIB[i], 0);
    if (!fMono.ok && fCjk.ok) fMono = fCjk;
    if (!fMono.ok) { fputs("글꼴을 찾지 못했습니다 (DejaVu Sans Mono · 나눔고딕 · Noto CJK 중 하나를 깔아 주십시오)\n", stderr); exit(1); }
    if (!fUI.ok) fUI = fMono;
    if (!fUIB.ok) fUIB = fUI;
    FONT_PX = US(14); slotSet(FT_CODE, &fMono, FONT_PX); slotSet(FT_UI, &fUI, US(13)); slotSet(FT_BOLD, &fUIB, US(13)); slotSet(FT_LOG, &fMono, US(13));
    LH = US(22); ASC = (LH - FS[FT_CODE].h) / 2 + FS[FT_CODE].asc;   /* 글자를 22 px 줄 가운데에 */
    int adv, lsb; stbtt_GetCodepointHMetrics(&fMono.info, 'M', &adv, &lsb); CW = (int)(adv * FS[FT_CODE].sc + 0.5f); if (CW < 1) CW = 1;
}
static int wide(uint32_t c) {   /* 한 칸 · 두 칸 (한글 · 한자 · 가나 · 전각) */
    return (c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0xA4CF) || (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) || (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x1F300 && c <= 0x1FAFF);
}
typedef struct { uint32_t key; int w, h, xo, yo, adv; unsigned char *px; } Glyph;
/* 글꼴 파일 페이지는 새 글자를 만들 때만 읽음 — 다 그렸으면 놓아 줌 (필요하면 커널이 파일에서 다시 읽음 · 캐시에 있는 글자는 다시 안 읽음) */
static void fontsTrim(void) {
    TFont *fs[4] = { &fMono, &fCjk, &fUI, &fUIB };
    for (int i = 0; i < 4; i++) { if (!fs[i]->ok) continue; int dup = 0; for (int k = 0; k < i; k++) if (fs[k]->data == fs[i]->data) dup = 1; if (!dup) madvise((void *)fs[i]->data, fs[i]->size, MADV_DONTNEED); }
    GLYPHNEW = 0;
}
static Glyph *GC_; static int GCN, GCCAP;   /* 열린 주소 해시 (key = (글꼴 << 21 | 글자) + 1) */
static Glyph *glyphF(int ft, uint32_t cp) {
    if (GCN * 2 >= GCCAP) {
        int nc = GCCAP ? GCCAP * 2 : 512; Glyph *n = calloc((size_t)nc, sizeof(Glyph)); if (!n) exit(1);
        for (int i = 0; i < GCCAP; i++) if (GC_[i].key) { uint32_t h = (GC_[i].key * 2654435761u) & (nc - 1); while (n[h].key) h = (h + 1) & (nc - 1); n[h] = GC_[i]; }
        free(GC_); GC_ = n; GCCAP = nc;
    }
    uint32_t key = (((uint32_t)ft << 21) | (cp & 0x1FFFFF)) + 1, h = (key * 2654435761u) & (GCCAP - 1);
    while (GC_[h].key) { if (GC_[h].key == key) return &GC_[h]; h = (h + 1) & (GCCAP - 1); }
    Slot_ *s = &FS[ft]; TFont *f = s->f; float sc = s->sc;
    if (!stbtt_FindGlyphIndex(&f->info, (int)cp) && fCjk.ok && stbtt_FindGlyphIndex(&fCjk.info, (int)cp)) { f = &fCjk; sc = s->scCjk; }
    Glyph *g = &GC_[h]; g->key = key; GCN++; GLYPHNEW = 1;
    g->px = stbtt_GetCodepointBitmap(&f->info, 0, sc, (int)cp, &g->w, &g->h, &g->xo, &g->yo);
    int adv, lsb; stbtt_GetCodepointHMetrics(&f->info, (int)cp, &adv, &lsb); g->adv = (int)(adv * sc + 0.5f);
    return g;
}
/* CLX0 … = 그리기 자르기 (칸마다 · 위 fill 과 같이 씀) */
static void clip(int x, int y, int w, int h) { CLX0 = x; CLY0 = y; CLX1 = x + w; CLY1 = y + h; }
static void noclip(void) { CLX0 = CLY0 = 0; CLX1 = CLY1 = 1 << 30; }
static void blit(Glyph *g, int ox, int oy, uint32_t col, int bold, int italicBase) {
    for (int ps = 0; ps < (bold ? 2 : 1); ps++)
        for (int j = 0; j < g->h; j++) {
            int yy = oy + j; if (yy < 0 || yy >= H || yy < CLY0 || yy >= CLY1) continue;
            int sh = italicBase ? (italicBase - yy) / 4 : 0;
            uint32_t *row = fb + (size_t)yy * W; const unsigned char *src = g->px + (size_t)j * g->w;
            for (int i = 0; i < g->w; i++) { int xx = ox + i + ps + sh; if (xx < 0 || xx >= W || xx < CLX0 || xx >= CLX1 || !src[i]) continue; row[xx] = src[i] == 255 ? col : mix(row[xx], col, src[i]); }
        }
}
static void drawGlyph(int x, int y, uint32_t cp, uint32_t col, int cells, int clipX1, int style) {   /* 코드 칸: style 1 = 굵게 (한 번 더 · 1 px 옆) · 2 = 기울임 */
    Glyph *g = glyphF(FT_CODE, cp); if (!g->px) return;
    int ox = cells == 1 ? x + g->xo : x + (cells * CW - g->w) / 2, oy = y + ASC + g->yo;
    int c1 = CLX1; if (clipX1 < CLX1) CLX1 = clipX1;
    blit(g, ox, oy, col, style == 1, style == 2 ? y + ASC : 0);
    CLX1 = c1;
}
static uint32_t u8next(const char *s, size_t n, size_t *i);
static int textW(int ft, const char *s) { int w = 0; size_t n = strlen(s), i = 0; while (i < n) { uint32_t cp = u8next(s, n, &i); w += glyphF(ft, cp)->adv; } return w; }
static int drawText(int ft, int x, int y, int h, const char *s, uint32_t col) {   /* 높이 h 칸의 가운데 줄에 · 돌려준 값 = 끝 x */
    Slot_ *fs = &FS[ft]; int base = y + (h - fs->h) / 2 + fs->asc; size_t n = strlen(s), i = 0;
    while (i < n) { uint32_t cp = u8next(s, n, &i); Glyph *g = glyphF(ft, cp); if (g->px) blit(g, x + g->xo, base + g->yo, col, 0, 0); x += g->adv; }
    return x;
}
static uint32_t u8next(const char *s, size_t n, size_t *i) {   /* UTF-8 한 글자 (틀린 바이트는 그대로 한 글자) */
    unsigned char c = (unsigned char)s[*i];
    if (c < 0x80) { (*i)++; return c; }
    int k = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0; uint32_t v = c & (0x3F >> k);
    if (!k || *i + k >= n) { (*i)++; return 0xFFFD; }
    for (int j = 1; j <= k; j++) { unsigned char d = (unsigned char)s[*i + j]; if ((d & 0xC0) != 0x80) { (*i)++; return 0xFFFD; } v = (v << 6) | (d & 0x3F); }
    *i += k + 1; return v;
}

/* ================= 글 (gap buffer · 줄 머리 색인) ================= */
typedef struct { char *b; size_t gs, ge, cap; size_t *ls; int nl, capl; int dirtyL; int crlf, bom; } Buf;   /* crlf · bom = 파일의 줄 끝 · 머리표 (저장할 때 그대로) */
static Buf B; static char *PATH; static int MODIFIED;
static unsigned VER; static double LINTDUE; static int RO;   /* RO = 읽기 전용 (내장 설명서) */   /* 고칠 때마다 +1 · 실시간 검사 할 때 (0 = 없음) */
static int LINTLN; static unsigned LINTVER; static char LINTMSG[512];
static char ERRF[4400], ERRM[512]; static int ERRL, ERRSEEN; static unsigned ERRV;   /* 실행 중에 난 첫 오류의 줄 · 그때의 글 (VER) — 고치면 표시를 거둠 */
static int errAt(void);
typedef struct { char path[4096]; int line; } BpE; static BpE *BPS; static int NBPS;   /* 중단점 (절대 경로 · 줄) */
static int DBGPAUSE, DBGLINE; static char DBGPATH[4096];   /* 디버거가 멈춘 곳 */
static int bpAt(const char *p, int line) { for (int i = 0; i < NBPS; i++) if (BPS[i].line == line && p && !strcmp(BPS[i].path, p)) return i; return -1; }   /* 지금 문서의 검사 오류 줄 (0 = 없음) · 그때 판 · 글 */
static double nowMs(void);
static void edited(void) { VER++; if (!RO && PATH && (strstr(PATH, ".jb") == PATH + strlen(PATH) - 3 || strstr(PATH, ".jbl") == PATH + strlen(PATH) - 4)) LINTDUE = nowMs() + 700; }
static size_t blen(void) { return B.cap - (B.ge - B.gs); }
static char bat(size_t i) { return i < B.gs ? B.b[i] : B.b[i + (B.ge - B.gs)]; }
static void gapTo(size_t p) {
    if (p < B.gs) { size_t n = B.gs - p; memmove(B.b + B.ge - n, B.b + p, n); B.gs -= n; B.ge -= n; }
    else if (p > B.gs) { size_t n = p - B.gs; memmove(B.b + B.gs, B.b + B.ge, n); B.gs += n; B.ge += n; }
}
static void gapNeed(size_t n) {
    if (B.ge - B.gs >= n) return;
    size_t len = blen(), nc = (B.cap + n) * 3 / 2 + 4096, tail = B.cap - B.ge;
    B.b = xrealloc(B.b, nc); memmove(B.b + nc - tail, B.b + B.ge, tail); B.ge = nc - tail; B.cap = nc; (void)len;
}
static void linesRebuild(void) {
    size_t n = blen(); B.nl = 0;
    if (!B.capl) { B.capl = 1024; B.ls = xmalloc(sizeof(size_t) * B.capl); }
    B.ls[B.nl++] = 0;
    for (size_t i = 0; i < n; i++) if (bat(i) == '\n') { if (B.nl == B.capl) { B.capl *= 2; B.ls = xrealloc(B.ls, sizeof(size_t) * B.capl); } B.ls[B.nl++] = i + 1; }
    B.dirtyL = 0;
}
static int lineOf(size_t p) { int lo = 0, hi = B.nl - 1; while (lo < hi) { int m = (lo + hi + 1) / 2; if (B.ls[m] <= p) lo = m; else hi = m - 1; } return lo; }
static size_t lineEnd(int l) { return l + 1 < B.nl ? B.ls[l + 1] - 1 : blen(); }
static void binsert(size_t p, const char *s, size_t n) {
    gapNeed(n); gapTo(p); memcpy(B.b + B.gs, s, n); B.gs += n; MODIFIED = 1; edited();
    if (memchr(s, '\n', n)) { linesRebuild(); return; }
    int l = lineOf(p); for (int i = l + 1; i < B.nl; i++) B.ls[i] += n;   /* 줄이 그대로면 뒤 줄 머리만 밈 */
}
static void bdelete(size_t p, size_t n) {
    if (p + n > blen()) { n = blen() - p; }
    if (!n) return;
    int nlIn = 0; for (size_t i = p; i < p + n; i++) if (bat(i) == '\n') { nlIn = 1; break; }
    gapTo(p); B.ge += n; MODIFIED = 1; edited();
    if (nlIn) { linesRebuild(); return; }
    int l = lineOf(p); for (int i = l + 1; i < B.nl; i++) B.ls[i] -= n;
}
static void bload(const char *path) {
    FILE *f = fopen(path, "rb"); size_t n = 0; char *d = NULL;
    if (f) { fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET); if (sz > 0) { d = xmalloc((size_t)sz); n = fread(d, 1, (size_t)sz, f); } fclose(f); }
    size_t skip = n >= 3 && (unsigned char)d[0] == 0xEF && (unsigned char)d[1] == 0xBB && (unsigned char)d[2] == 0xBF ? 3 : 0;   /* BOM */
    B.bom = skip == 3; { char *q = d ? memchr(d, '\n', n) : NULL; B.crlf = q && q > d && q[-1] == '\r'; }
    if (B.crlf) { size_t o = skip; for (size_t i = skip; i < n; i++) if (!(d[i] == '\r' && i + 1 < n && d[i + 1] == '\n')) d[o++] = d[i]; n = o; }
    B.cap = n - skip + 65536; B.b = xmalloc(B.cap); memcpy(B.b, d ? d + skip : "", n - skip); B.gs = n - skip; B.ge = B.cap; free(d);
    linesRebuild(); MODIFIED = 0;
}
static int notText(const char *path) {   /* 1 = 글자 파일이 아님 · 2 = 너무 큼 (32 MB 넘음) */
    struct stat st; if (stat(path, &st) || !S_ISREG(st.st_mode)) return 0;
    if (st.st_size > 32 << 20) return 2;
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    static unsigned char t[1 << 16]; size_t n = fread(t, 1, sizeof t, f), odd = 0; fclose(f);
    for (size_t i = 0; i < n; i++) { if (!t[i]) return 1; if (t[i] < 32 && t[i] != '\n' && t[i] != '\r' && t[i] != '\t' && t[i] != 12 && t[i] != 27) odd++; }
    return odd > n / 20;
}
static void bloadMem(const char *d, size_t n) {   /* 글을 바로 (파일이 아닌 것 · .jbx 설명서) */
    B.cap = n + 65536; B.b = xmalloc(B.cap); memcpy(B.b, d, n); B.gs = n; B.ge = B.cap; linesRebuild(); MODIFIED = 0;
}
/* .jbx (사용자 라이브러리 묶음 "JBLX") → 읽기 전용 설명서 (Windows jbxDocA 와 같은 차례): 안내 한 줄 → doc/lore.md → 나머지 doc/ (.md 는 그대로 · 그 밖은 ``` 안) → jdl.json (```json) */
static void jcat(char **o, size_t *n, size_t *cap, const char *s, size_t k) { if (*n + k + 1 > *cap) { *cap = (*n + k + 1) * 2; *o = xrealloc(*o, *cap); } memcpy(*o + *n, s, k); *n += k; (*o)[*n] = 0; }
static char *jbxDoc(const char *path, size_t *outn) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET); if (L < 8 || L > (64 << 20)) { fclose(f); return NULL; }
    char *b = xmalloc((size_t)L); size_t len = fread(b, 1, (size_t)L, f); fclose(f); const unsigned char *u = (const unsigned char *)b;
    #define J32(q) ((uint32_t)(q)[0] | ((uint32_t)(q)[1] << 8) | ((uint32_t)(q)[2] << 16) | ((uint32_t)(q)[3] << 24))
    #define CATS(s_) jcat(&out, &on, &cap, (s_), strlen(s_))
    if (len < 8 || memcmp(b, "JBLX", 4)) { free(b); return NULL; }
    uint32_t cnt = J32(u + 4); if (cnt > 4096) { free(b); return NULL; }
    char *out = NULL; size_t on = 0, cap = 0; char h[1200]; int lore = 0;
    const char *bn = strrchr(path, '/'); bn = bn ? bn + 1 : path; snprintf(h, sizeof h, "> %s — 사용자 라이브러리 설명서 (읽기 전용)\n", bn); CATS(h);
    for (int pass = 0; pass < 3; pass++) {
        size_t q = 8;
        for (uint32_t i = 0; i < cnt; i++) {
            if (q + 4 > len) goto bad;
            uint32_t nl = J32(u + q); if (nl > 1024 || q + 4 + nl + 4 > len) goto bad;
            const char *nm = b + q + 4; uint32_t sz = J32(u + q + 4 + nl); const char *d = b + q + 8 + nl;
            if (sz > len - (q + 8 + nl)) goto bad;
            q += 8 + nl + sz;
            int isJdl = nl == 8 && !memcmp(nm, "jdl.json", 8), isLore = nl == 11 && !memcmp(nm, "doc/lore.md", 11), isDoc = nl > 4 && !memcmp(nm, "doc/", 4);
            if (!(pass == 0 ? isLore : pass == 1 ? isDoc && !isLore : isJdl)) continue;
            int md = nl > 3 && !memcmp(nm + nl - 3, ".md", 3);
            if (pass == 0) { lore = 1; CATS("\n"); }
            else { int sl = snprintf(h, sizeof h, "\n---\n\n## %.*s\n\n", (int)nl, nm); if (sl > 0) jcat(&out, &on, &cap, h, (size_t)sl); if (!md) CATS(isJdl ? "```json\n" : "```\n"); }
            jcat(&out, &on, &cap, d, sz); if (sz && d[sz - 1] != '\n') CATS("\n");
            if (pass > 0 && !md) CATS("```\n");
        }
        if (pass == 0 && !lore) CATS("\n_(lore.md 없음)_\n");
    }
    free(b); *outn = on; return out;
bad: free(b); free(out); return NULL;
    #undef CATS
    #undef J32
}
static int bsave(void) {
    if (!PATH || RO) return 0;
    char *tmp = xmalloc(strlen(PATH) + 8); sprintf(tmp, "%s.tmp~", PATH);
    FILE *f = fopen(tmp, "wb"); if (!f) { free(tmp); return 0; }
    int ok = !B.bom || fwrite("\xEF\xBB\xBF", 1, 3, f) == 3;
    if (!B.crlf) ok = ok && fwrite(B.b, 1, B.gs, f) == B.gs && fwrite(B.b + B.ge, 1, B.cap - B.ge, f) == B.cap - B.ge;
    else for (size_t i = 0; i < B.cap && ok; i++) { if (i == B.gs) i = B.ge; if (i >= B.cap) break; if (B.b[i] == '\n') ok = putc('\r', f) != EOF; ok = ok && putc((unsigned char)B.b[i], f) != EOF; }
    ok = (fflush(f) == 0) & ok; ok = (fsync(fileno(f)) == 0) & ok; ok = (fclose(f) == 0) & ok;
    if (ok && rename(tmp, PATH) != 0) ok = 0;
    if (!ok) { unlink(tmp); }
    free(tmp);
    if (ok) { MODIFIED = 0; plFire(JDH_EV_SAVE, PATH); }
    return ok;
}

/* ================= 코드 칸 ================= */
/* 색 — Windows Dev. (src/jbdev.c) 와 같은 값: 테마 0 기본 (흑백 회색) · 1 다크 · 2 라이트 · 글자 색은 다크 · 라이트 두 벌
 *   bg = 편집기 · panel = 도구 창 · 막대 · panel2 = 칸 · line = 나눔 줄 · dim = 흐린 글자 · accent2 = 고른 줄 */
typedef struct { uint32_t bg, panel, panel2, line, text, dim, accent, deep, accent2; } Theme;
typedef struct { uint32_t mint, red, pink, yellow, violet, blue, orange, ts, com, code; } SynCol;
#undef RGB   /* jdh_plugin.h 의 RGB (COLORREF) 대신 화면 색 */
#define RGB(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
static const Theme TH_DARK = {RGB(7, 7, 8), RGB(13, 13, 15), RGB(26, 27, 30), RGB(7, 7, 8), RGB(214, 216, 221), RGB(112, 116, 124), RGB(200, 202, 208), RGB(52, 54, 60), RGB(38, 40, 44)};   /* 더 어둡게 (바탕 14 → 7 · 칸 22 → 13) */
static const Theme TH_LIGHT = {RGB(255, 255, 255), RGB(246, 247, 249), RGB(222, 224, 229), RGB(235, 236, 240), RGB(28, 29, 33), RGB(104, 108, 122), RGB(40, 42, 48), RGB(64, 66, 74), RGB(214, 216, 222)};
static const Theme TH_MONO = {RGB(30, 31, 34), RGB(43, 45, 48), RGB(57, 59, 64), RGB(30, 31, 34), RGB(223, 225, 229), RGB(134, 138, 145), RGB(206, 208, 214), RGB(78, 81, 87), RGB(67, 69, 74)};
static const SynCol SY_DARK = {RGB(77, 226, 180), RGB(255, 107, 107), RGB(255, 93, 143), RGB(255, 209, 102), RGB(182, 156, 255), RGB(108, 182, 255), RGB(255, 166, 107), RGB(93, 88, 121), RGB(111, 106, 138), RGB(233, 230, 245)};
static const SynCol SY_LIGHT = {RGB(10, 135, 100), RGB(214, 40, 40), RGB(208, 36, 100), RGB(168, 104, 0), RGB(104, 64, 214), RGB(20, 110, 200), RGB(196, 96, 20), RGB(150, 150, 168), RGB(128, 128, 150), RGB(28, 29, 33)};
static Theme TH; static SynCol SY;
static int THEME_;
static void themeApply(int t) { TH = t == 1 ? TH_DARK : t == 2 ? TH_LIGHT : TH_MONO; SY = t == 2 ? SY_LIGHT : SY_DARK; }
static char SETLANG[16]; static int SETZOOM, SETAS = -1;
static int themeLoad(void) {   /* Windows 의 %APPDATA%\JDH\dev-settings.txt 와 같은 꼴: $XDG_CONFIG_HOME/JDH/dev-settings.txt 의 theme= (JBDEV_THEME 가 먼저) */
    const char *e = getenv("JBDEV_THEME"); if (e && *e) return atoi(e);
    char p[4096]; const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
    if (x && *x) snprintf(p, sizeof p, "%s/jdh/dev-settings.txt", x); else if (h) snprintf(p, sizeof p, "%s/.config/jdh/dev-settings.txt", h); else return 0;
    FILE *f = fopen(p, "r"); if (!f) return 0; char ln[256]; int t = 0;
    while (fgets(ln, sizeof ln, f)) { if (!strncmp(ln, "theme=", 6)) { t = atoi(ln + 6); if (t < 0 || t > 2) t = 0; } else if (!strncmp(ln, "lang=", 5)) { ln[strcspn(ln, "\r\n")] = 0; snprintf(SETLANG, sizeof SETLANG, "%s", ln + 5); } else if (!strncmp(ln, "zoom=", 5)) SETZOOM = atoi(ln + 5); else if (!strncmp(ln, "ptheme=", 7) || !strncmp(ln, "popt.", 5)) plSettingsRead(ln); else if (!strncmp(ln, "autosave=", 9)) SETAS = atoi(ln + 9); }
    fclose(f); return t;
}
enum { K_TEXT, K_KW, K_TYPE, K_STR, K_NUM, K_COM, K_JKEY, K_JSTR, K_JNUM, K_JLIT, K_BR1, K_BR2, K_BR3 };   /* Windows 와 같음: 키워드 분홍 (굵게) · 형식 민트 · 문자열 노랑 · 숫자 보라 · 주석 흐린 보라 (기울임) */
/* JSON (Windows jsonCol 과 같은 색): 키 · 문자열 값 · 숫자 · true/false/null · 괄호 깊이 3색 */
static uint32_t jsonKCol(int k) {
    static const uint32_t D[7] = {RGB(156, 220, 254), RGB(206, 145, 120), RGB(181, 206, 168), RGB(86, 156, 214), RGB(255, 215, 0), RGB(218, 112, 214), RGB(23, 159, 255)};
    static const uint32_t Lt[7] = {RGB(4, 81, 165), RGB(163, 21, 21), RGB(9, 134, 88), RGB(0, 0, 255), RGB(4, 49, 250), RGB(49, 147, 49), RGB(123, 56, 20)};
    return (SY.code == SY_LIGHT.code ? Lt : D)[k - K_JKEY];
}
static uint32_t kindCol(int k) { if (k >= K_JKEY) return jsonKCol(k); return k == K_KW ? SY.pink : k == K_TYPE ? SY.mint : k == K_STR ? SY.yellow : k == K_NUM ? SY.violet : k == K_COM ? SY.com : SY.code; }
static size_t CUR, SEL = (size_t)-1; static int WANTCOL = -1, TOP;   /* 커서 (바이트) · 고르기 다른 끝 · 원하는 칸 · 맨 위 줄 */
static int hasSelD(void) { return SEL != (size_t)-1 && SEL != CUR; }
static int isJson(void) { size_t n = PATH ? strlen(PATH) : 0; return n > 5 && (!strcmp(PATH + n - 5, ".json") || (n > 7 && !strcmp(PATH + n - 7, ".csproj"))); }
static int isMd(void) { size_t n = PATH ? strlen(PATH) : 0; return n > 3 && (!strcmp(PATH + n - 3, ".md") || (n > 4 && !strcmp(PATH + n - 4, ".jbx"))); }
static int isPlain(void) {   /* 색 없이 보여 줄 파일 */
    if (!PATH || isJson() || isMd()) return 0;
    const char *b = strrchr(PATH, '/'), *x = strrchr(b ? b : PATH, '.'); if (!x) return 1;
    static const char *E[] = {".jb", ".jbl", ".jbs", ".c", ".h", ".cpp", ".hpp", ".cc", ".cxx", ".hh", ".cs", ".js", ".mjs", ".cjs", ".ts", ".php", ".py", NULL};
    for (int i = 0; E[i]; i++) if (!strcasecmp(x, E[i])) return 0;
    return 1;
}
static int hasSel(void) { return hasSelD(); }
static int BLINK = 1; static double blinkAt;

/* ================= 배치 (Windows Dev. layout() 과 같은 크기 · 화면 배율 1) ================= */
static unsigned char PHIDE[16];   /* JDH_PANE_* 숨김 (플러그인 hide · Emulator 전체화면 등) */
#define TBH_ US(40)
#define SBH_ US(26)
#define STW_ US(40)
#define TABH_ US(36)
#define PHEAD US(32)
#define PWID_ US(260)
#define TBH (PHIDE[JDH_PANE_TOOLBAR] ? 0 : TBH_)
#define SBH (PHIDE[JDH_PANE_STATUS] ? 0 : SBH_)
#define STW (PHIDE[JDH_PANE_STRIP] ? 0 : STW_)
#define TABH (PHIDE[JDH_PANE_TABS] ? 0 : TABH_)
static int WELCOME, WTAB;   /* 시작 창 (프로젝트 없음) · 그 탭 (0 프로젝트 · 1 서버) */
static int EXPL = 1, LOGV = 1, LOGH = 220;   /* 프로젝트 도구 창 · 실행 창 보임 · 실행 창 높이 */
static int EX, EY, EW, EH;                    /* 코드 칸 (줄 번호 포함) */
static int PW_, RT_;                          /* 프로젝트 창 너비 · 실행 창 머리 y */
static int logH(void) { if (!LOGV) return 0; int mx = H - TBH - SBH - TABH - PHEAD - 80, lh = LOGH; if (lh > mx) lh = mx; if (lh < 60) lh = 60; return lh; }
static void layout(void) {
    PW_ = EXPL ? PWID_ : 0; RT_ = LOGV ? H - SBH - logH() - PHEAD : H - SBH;
    EX = STW + PW_; EY = TBH + TABH; EW = W - EX - plRightW(); EH = RT_ - EY; if (EH < LH) EH = LH; if (EW < 50) EW = 50;
}
static int gutW(void) { int d = 1; for (int n = B.nl; n >= 10; n /= 10) d++; int w = d * CW + US(20); return w < US(52) ? US(52) : w; }   /* Windows GUTW = 52 */
static int rows(void) { int r = EH / LH; return r < 1 ? 1 : r; }

/* 누를 수 있는 곳 (그릴 때 모음) */
enum { HB_NONE, HB_MENU, HB_PROJ, HB_SHELL, HB_DEBUG, HB_RUN, HB_CHECK, HB_STOP, HB_SET, HB_STRIP_PROJ, HB_STRIP_LOG, HB_TAB, HB_TABX, HB_LOGCLR, HB_LOGHIDE, HB_TREE, HB_TFILE, HB_TDIR, HB_TREN, HB_TDEL, HB_TMORE, HB_DCONT, HB_DOVER, HB_DINTO, HB_DOUT, HB_WTAB, HB_WNEW, HB_WOPEN, HB_WREC };
typedef struct { int x, y, w, h, id, arg; } Hit;
static Hit HITS[256]; static int NHIT;
static void hit(int x, int y, int w, int h, int id, int arg) { if (NHIT < 256) HITS[NHIT++] = (Hit){ x, y, w, h, id, arg }; }
static int hitAt(int x, int y, int *arg) { for (int i = NHIT - 1; i >= 0; i--) { Hit *k = &HITS[i]; if (x >= k->x && y >= k->y && x < k->x + k->w && y < k->y + k->h) { if (arg) *arg = k->arg; return k->id; } } return HB_NONE; }
static int HOVER = -1, HOVERARG;

/* 둥근 사각형 · 선 (작은 반지름만 — 모서리 픽셀을 비움) */
static void roundRect(int x, int y, int w, int h, int r, uint32_t c) {
    for (int j = 0; j < h; j++) { int in = 0; if (j < r) in = r - (int)(0.5 + __builtin_sqrt((double)(r * r - (r - j - 0.5) * (r - j - 0.5)))); else if (j >= h - r) { int q = j - (h - r); in = r - (int)(0.5 + __builtin_sqrt((double)(r * r - (q + 0.5) * (q + 0.5)))); } fill(x + in, y + j, w - 2 * in, 1, c); }
}
static void frameRect(int x, int y, int w, int h, uint32_t c) { fill(x, y, w, 1, c); fill(x, y + h - 1, w, 1, c); fill(x, y, 1, h, c); fill(x + w - 1, y, 1, h, c); }
static void line(int x0, int y0, int x1, int y1, int t, uint32_t c) { int n = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0); if (!n) n = 1; for (int i = 0; i <= n; i++) fill(x0 + (x1 - x0) * i / n - t / 2, y0 + (y1 - y0) * i / n - t / 2, t, t, c); }
static void triRight(int x, int y, int s, uint32_t c) { for (int j = 0; j < s; j++) { int w = (j < s / 2 ? j : s - 1 - j) * 2 * 7 / 8 + 1; fill(x, y + j, w, 1, c); } }

/* ================= 문서 (탭) ================= */
static int isId(int c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80; }
static int wordKind(const char *w, size_t n) {
    static const char *KW[] = { "Use", "use", "Lib", "call", "var", "public", "private", "if", "else", "loop", "while", "run", "func", "true", "false", "as", "obj", "cam", "spk", "to", "for", "parent", "id", "Type", NULL };
    static const char *TY[] = { "int", "float", "double", "string", "bit", "matrix", "list", "compound", "data", NULL };
    for (int i = 0; KW[i]; i++) if (strlen(KW[i]) == n && !memcmp(KW[i], w, n)) return K_KW;
    for (int i = 0; TY[i]; i++) if (strlen(TY[i]) == n && !memcmp(TY[i], w, n)) return K_TYPE;
    return K_TEXT;
}
static int inBlockAt(int l) {   /* 이 줄이 블록 주석 안에서 시작하나 (위쪽을 훑음 · 보이는 줄마다 이어 씀) */
    if (isMd()) return 0;
    static int cacheL = -1, cacheV; static size_t cacheLen; if (cacheL >= 0 && l == cacheL && cacheLen == blen()) return cacheV;
    int in = 0; size_t e = B.ls[l];
    if (isJson()) {   /* JSON: 이 줄 앞의 괄호 깊이 */
        for (size_t i = 0; i < e; i++) {
            char c = bat(i);
            if (c == '"') { i++; while (i < e && bat(i) != '"' && bat(i) != '\n') { if (bat(i) == '\\') i++; i++; } }
            else if (c == '/' && i + 1 < e && bat(i + 1) == '/') { while (i < e && bat(i) != '\n') i++; }
            else if (c == '{' || c == '[') in++;
            else if ((c == '}' || c == ']') && in > 0) in--;
        }
        cacheL = l; cacheV = in; cacheLen = blen(); return in;
    }
    for (size_t i = 0; i + 1 < e; i++) {
        char c = bat(i);
        if (in) { if (c == '*' && bat(i + 1) == '/') { in = 0; i++; } continue; }
        if (c == '/' && bat(i + 1) == '/') { while (i < e && bat(i) != '\n') i++; continue; }
        if (c == '"') { i++; while (i < e && bat(i) != '"' && bat(i) != '\n') i++; continue; }
        if (c == '/' && bat(i + 1) == '*') { in = 1; i++; }
    }
    cacheL = l; cacheV = in; cacheLen = blen(); return in;
}

static const char *runIdAt(int l);   /* 아래 relPath 뒤 */
static void drawLine(int l, int row, int *blockIn) {   /* Windows 처럼 줄 번호 칸도 편집기 바탕 · 현재 줄은 번호만 밝게 */
    int y = EY + row * LH, gw = gutW(); int curL = lineOf(CUR); if (y >= EY + EH) return;
    clip(EX, EY, EW, EH);
    int err = LINTLN > 0 && LINTVER == VER ? l == LINTLN - 1 : l == errAt() - 1;   /* 실시간 검사 오류 줄 = 빨강 (Windows: 줄 번호 칸 mix(bg, red, 70)) */
    int dl = DBGPAUSE && PATH && !strcmp(DBGPATH, PATH) && l == DBGLINE - 1;   /* 디버거가 멈춘 줄 = 노랑 (mix(bg, yellow, 90)) */
    fill(EX, y, EW, LH, dl ? mixT(TH.bg, SY.yellow, 60) : err ? mixT(TH.bg, SY.red, 40) : TH.bg);
    if (err) fill(EX, y, gw, LH, mixT(TH.bg, SY.red, 70));
    if (dl) fill(EX, y, gw, LH, mixT(TH.bg, SY.yellow, 90));
    if (l < B.nl && bpAt(PATH, l + 1) >= 0) roundRect(EX + 4, y + LH / 2 - 5, 10, 10, 5, SY.red);   /* 중단점 */
    if (l < B.nl) {
        char num[16]; int nn = snprintf(num, sizeof num, "%d", l + 1);
        for (int i = 0; i < nn; i++) drawGlyph(EX + gw - 12 - (nn - i) * CW, y, (uint32_t)num[i], err ? SY.red : mixT(TH.bg, TH.text, l == curL ? 170 : 80), 1, EX + gw, 0);
        size_t s = B.ls[l], e = lineEnd(l), n = e - s;
        static char *ln; static size_t lcap; if (n + 1 > lcap) { lcap = n + 256; ln = xrealloc(ln, lcap); }
        for (size_t i = 0; i < n; i++) { ln[i] = bat(s + i); }
        ln[n] = 0;
        int x = EX + gw + 4, in = *blockIn, X1 = EX + EW; size_t i = 0;
        size_t sa = 0, sb = 0; if (hasSelD()) { sa = SEL < CUR ? SEL : CUR; sb = SEL < CUR ? CUR : SEL; }
        int plain = isPlain();
        if (plain || isJson()) {   /* JSON — Windows jsonColor 와 같은 규칙 (키 = 같은 줄에서 뒤에 ':' 가 오는 문자열) · in = 괄호 깊이 */
            static unsigned char *kk; static size_t kcap; if (n + 1 > kcap) { kcap = n + 256; kk = xrealloc(kk, kcap); } memset(kk, K_TEXT, n);
            for (size_t j = plain ? n : 0; j < n;) {
                char c = ln[j];
                if (c == '"') { size_t q = j + 1; while (q < n && ln[q] != '"') { if (ln[q] == '\\' && q + 1 < n) q++; q++; } if (q < n) q++; size_t k2 = q; while (k2 < n && (ln[k2] == ' ' || ln[k2] == '\t')) k2++; memset(kk + j, k2 < n && ln[k2] == ':' ? K_JKEY : K_JSTR, q - j); j = q; }
                else if (c == '/' && j + 1 < n && ln[j + 1] == '/') { memset(kk + j, K_COM, n - j); j = n; }
                else if (c == '{' || c == '[') { kk[j++] = (unsigned char)(K_BR1 + in % 3); in++; }
                else if (c == '}' || c == ']') { if (in > 0) in--; kk[j++] = (unsigned char)(K_BR1 + in % 3); }
                else if ((c >= '0' && c <= '9') || (c == '-' && j + 1 < n && ln[j + 1] >= '0' && ln[j + 1] <= '9')) { size_t q = j + 1; while (q < n && (isId((unsigned char)ln[q]) || ln[q] == '.' || ((ln[q] == '+' || ln[q] == '-') && (ln[q - 1] == 'e' || ln[q - 1] == 'E')))) q++; memset(kk + j, K_JNUM, q - j); j = q; }
                else if (isId((unsigned char)c)) { size_t q = j; while (q < n && isId((unsigned char)ln[q])) q++; if ((q - j == 4 && (!memcmp(ln + j, "true", 4) || !memcmp(ln + j, "null", 4))) || (q - j == 5 && !memcmp(ln + j, "false", 5))) memset(kk + j, K_JLIT, q - j); j = q; }
                else j++;
            }
            while (i < n && x < X1) {
                size_t at = s + i; int k = kk[i]; uint32_t cp = u8next(ln, n, &i); int cells = cp == '\t' ? 4 : wide(cp) ? 2 : 1;
                if (sa != sb && at >= sa && at < sb) fill(x, y, cells * CW, LH, TH.accent2);
                if (cp != ' ' && cp != '\t') drawGlyph(x, y, cp, kindCol(k), cells, X1, k == K_COM ? 2 : 0);
                x += cells * CW;
            }
            i = n;
        }
        else if (isMd()) {   /* 마크다운 (.md · .jbx 설명서) — Windows mdColor 와 같은 규칙 */
            static unsigned char *kk; static size_t kcap; if (n + 1 > kcap) { kcap = n + 256; kk = xrealloc(kk, kcap); } memset(kk, K_TEXT, n);
            size_t b0 = 0; while (b0 < n && (ln[b0] == ' ' || ln[b0] == '\t')) b0++;
            if (b0 < n && ln[b0] == '#') memset(kk + b0, K_KW, n - b0);
            else if (n - b0 >= 3 && !strncmp(ln + b0, "```", 3)) memset(kk + b0, K_COM, n - b0);
            else if (b0 < n && ln[b0] == '>') memset(kk + b0, K_COM, n - b0);
            else {
                if (b0 + 1 < n && (ln[b0] == '-' || ln[b0] == '*' || ln[b0] == '+') && ln[b0 + 1] == ' ') kk[b0] = K_NUM;
                else { size_t d = b0; while (d < n && ln[d] >= '0' && ln[d] <= '9') d++; if (d > b0 && d + 1 < n && ln[d] == '.' && ln[d + 1] == ' ') memset(kk + b0, K_NUM, d + 1 - b0); }
                for (size_t j = b0; j < n; j++) {
                    if (ln[j] == '`') { size_t q = j + 1; while (q < n && ln[q] != '`') q++; if (q < n) { memset(kk + j, K_STR, q + 1 - j); j = q; } }
                    else if (ln[j] == '*' && j + 1 < n && ln[j + 1] == '*') { size_t q = j + 2; while (q + 1 < n && !(ln[q] == '*' && ln[q + 1] == '*')) q++; if (q + 1 < n) { memset(kk + j, K_TYPE, q + 2 - j); j = q + 1; } }
                }
            }
            while (i < n && x < X1) {
                size_t at = s + i; int k = kk[i]; uint32_t cp = u8next(ln, n, &i); int cells = cp == '\t' ? 4 : wide(cp) ? 2 : 1;
                if (sa != sb && at >= sa && at < sb) fill(x, y, cells * CW, LH, TH.accent2);
                if (cp != ' ' && cp != '\t') drawGlyph(x, y, cp, kindCol(k), cells, X1, k == K_KW ? 1 : k == K_COM ? 2 : 0);
                x += cells * CW;
            }
            i = n;
        }
        while (i < n && x < X1) {
            int k = K_TEXT; size_t j = i;
            if (in) { while (j < n && !(ln[j] == '*' && j + 1 < n && ln[j + 1] == '/')) j++; if (j < n) { j += 2; in = 0; } k = K_COM; }
            else if (ln[i] == '/' && i + 1 < n && ln[i + 1] == '/') { j = n; k = K_COM; }
            else if (ln[i] == '/' && i + 1 < n && ln[i + 1] == '*') { j = i + 2; while (j < n && !(ln[j] == '*' && j + 1 < n && ln[j + 1] == '/')) j++; if (j < n) j += 2; else in = 1; k = K_COM; }
            else if (ln[i] == '"') { j = i + 1; while (j < n && ln[j] != '"') { if (ln[j] == '\\' && j + 1 < n) j++; j++; } if (j < n) j++; k = K_STR; }
            else if (ln[i] >= '0' && ln[i] <= '9') { while (j < n && (isId((unsigned char)ln[j]) || ln[j] == '.')) j++; k = K_NUM; }
            else if (isId((unsigned char)ln[i])) { while (j < n && isId((unsigned char)ln[j])) j++; k = wordKind(ln + i, j - i); }
            else j = i + 1;
            uint32_t col = kindCol(k); int style = k == K_KW ? 1 : k == K_COM ? 2 : 0;
            while (i < j && x < X1) {
                size_t at = s + i; uint32_t cp = u8next(ln, n, &i); int cells = cp == '\t' ? 4 : wide(cp) ? 2 : 1;
                if (sa != sb && at >= sa && at < sb) fill(x, y, cells * CW, LH, TH.accent2);   /* 고른 곳 */
                if (cp != ' ' && cp != '\t') drawGlyph(x, y, cp, col, cells, X1, style);
                x += cells * CW;
            }
        }
        if (sa != sb && sa <= e && sb > e) fill(x, y, CW / 2, LH, TH.accent2);   /* 줄바꿈까지 골랐음 */
        { const char *rid = runIdAt(l); if (rid) { int rx = x + 3 * CW; for (const char *c = rid; *c && rx < X1; c++, rx += CW) drawGlyph(rx, y, (uint32_t)(unsigned char)*c, mixT(TH.bg, TH.text, 70), 1, X1, 0); } }   /* run 의 자동 id */
        *blockIn = in;
    }
    noclip(); damage(EX, y, EW, LH);
}
static int colOf(size_t p) {   /* 줄 머리부터 칸 수 */
    int l = lineOf(p); size_t s = B.ls[l]; int c = 0; char tmp[4];
    for (size_t i = s; i < p;) { size_t k = 0; tmp[0] = bat(i); unsigned char u = (unsigned char)tmp[0]; int len = u < 0x80 ? 1 : u >= 0xF0 ? 4 : u >= 0xE0 ? 3 : u >= 0xC0 ? 2 : 1;
        for (int q = 1; q < len && i + q < blen(); q++) { tmp[q] = bat(i + q); }
        uint32_t cp = u8next(tmp, (size_t)len, &k); c += cp == '\t' ? 4 : wide(cp) ? 2 : 1; i += k ? k : 1; }
    return c;
}
static size_t posAtCol(int l, int col) {
    size_t s = B.ls[l], e = lineEnd(l); int c = 0; char tmp[4];
    for (size_t i = s; i < e;) { size_t k = 0; unsigned char u = (unsigned char)bat(i); int len = u < 0x80 ? 1 : u >= 0xF0 ? 4 : u >= 0xE0 ? 3 : u >= 0xC0 ? 2 : 1;
        for (int q = 0; q < len && i + q < blen(); q++) { tmp[q] = bat(i + q); }
        uint32_t cp = u8next(tmp, (size_t)len, &k); int w = cp == '\t' ? 4 : wide(cp) ? 2 : 1;
        if (c + w > col) { return (col - c) * 2 >= w ? i + k : i; }
        c += w; i += k ? k : 1; }
    return e;
}
static void drawCursor(void) {
    if (!fb || !win || CVDOC || SIDEMAXL) return;
    int l = lineOf(CUR), row = l - TOP; if (row < 0 || row >= rows() || !BLINK) return;
    int x = EX + gutW() + 4 + colOf(CUR) * CW, y = EY + row * LH; if (x >= EX + EW) return;
    clip(EX, EY, EW, EH); fill(x, y + 3, 2, LH - 6, TH.text); noclip(); damage(x, y, 2, LH);
}
static void drawStatus(void);
static void overlays(void);   /* 편집기를 다시 그린 뒤 그 위에 뜬 것 (자동완성 · 메뉴 · 입력 칸) 을 다시 */
static char STATUSMSG[600];   /* 상태 줄 가운데 (자동완성 설명 등 · 비면 검사 오류) */
static void redrawEditor(void) {
    if (!fb || !win) return;
    if (SIDEMAXL) { drawStatus(); overlays(); return; }   /* 사이드바가 덮음 */
    if (CVDOC) { cvPaintTabNow(); drawStatus(); overlays(); return; }   /* 플러그인 탭 */
    int in = TOP < B.nl ? inBlockAt(TOP) : 0, r = rows();
    for (int k = 0; k < r; k++) drawLine(TOP + k, k, &in);
    int y = EY + r * LH; if (y < EY + EH) { fill(EX, y, EW, EY + EH - y, TH.bg); damage(EX, y, EW, EY + EH - y); }
    drawCursor(); drawStatus(); overlays();
}
static void redrawAll(void) { redrawEditor(); }
static void redrawLines(int a, int b) {   /* 줄 a ~ b 만 (주석이 이어지면 끝까지) */
    if (!fb || !win || CVDOC || SIDEMAXL) return;
    if (a < TOP) { a = TOP; }
    int in = a < B.nl ? inBlockAt(a) : 0;
    for (int l = a; l < TOP + rows(); l++) { drawLine(l, l - TOP, &in); if (l >= b && !in) break; }
    drawCursor(); drawStatus(); overlays();
}
static int ensureVisible(void) {   /* 화면을 옮겼으면 1 */
    int l = lineOf(CUR), r = rows();
    if (l < TOP) { TOP = l; return 1; }
    if (l >= TOP + r) { TOP = l - r + 1; return 1; }
    return 0;
}

/* 되돌리기 기록 · 문서 묶음 */
typedef struct { int ins; size_t pos, n; char *t; size_t curBefore, curAfter; int group; } Undo;
static Undo *UN; static int NUN, UNPOS, UNCAP, UNGROUP; static double lastTypeAt;
typedef struct { Buf b; char *path; int mod; size_t cur, sel; int top, wantcol; Undo *un; int nun, unpos, uncap, ungroup; unsigned ver; int lintLn; unsigned lintVer; char lintMsg[512]; int ro, cv; } Doc;   /* cv = 플러그인 탭 (cvTab 번호) */
static Doc *DOCS; static int NDOC, CURD = -1;
static char *PROJDIR, *PROJNAME;
static void docOut(void) { if (CURD < 0) return; Doc *d = &DOCS[CURD]; d->b = B; d->path = PATH; d->mod = MODIFIED; d->cur = CUR; d->sel = SEL; d->top = TOP; d->wantcol = WANTCOL; d->un = UN; d->nun = NUN; d->unpos = UNPOS; d->uncap = UNCAP; d->ungroup = UNGROUP; d->ver = VER; d->lintLn = LINTLN; d->lintVer = LINTVER; memcpy(d->lintMsg, LINTMSG, sizeof LINTMSG); d->ro = RO; d->cv = CVDOC; }
static void docIn(int i) { Doc *d = &DOCS[i]; B = d->b; PATH = d->path; MODIFIED = d->mod; CUR = d->cur; SEL = d->sel; TOP = d->top; WANTCOL = d->wantcol; UN = d->un; NUN = d->nun; UNPOS = d->unpos; UNCAP = d->uncap; UNGROUP = d->ungroup; VER = d->ver; LINTLN = d->lintLn; LINTVER = d->lintVer; memcpy(LINTMSG, d->lintMsg, sizeof LINTMSG); RO = d->ro; CVDOC = d->cv; CURD = i; if (!CVDOC) LINTDUE = nowMs() + 300; }
static const char *baseName(const char *p) { const char *s = p ? strrchr(p, '/') : NULL; return s ? s + 1 : p ? p : ""; }
static const char *relPath(const char *p) { size_t n = PROJDIR ? strlen(PROJDIR) : 0; return p && n && !strncmp(p, PROJDIR, n) && p[n] == '/' ? p + n + 1 : baseName(p); }
/* 이름 (run call) 이 없는 최상위 run 줄 끝에 자동 id 를 흐리게 — 실행기 rt_run_id 와 같은 값 (Windows Dev. 와 같음) */
static int NRIDL, RIDL[512]; static char RIDT[512][24]; static unsigned RIDV = ~0u; static const char *RIDP;
static const char *runIdAt(int l) {
    if (!PATH || !PROJDIR) return NULL;
    size_t pl = strlen(PATH); if (pl < 3 || strcmp(PATH + pl - 3, ".jb")) return NULL;
    if (RIDV != VER || RIDP != PATH) {
        RIDV = VER; RIDP = PATH; NRIDL = 0; const char *rel = relPath(PATH); int k = 0;
        for (int ln = 0; ln < B.nl && NRIDL < 512; ln++) {
            size_t s = B.ls[ln], e = lineEnd(ln); char t[256]; size_t n = e - s < sizeof t - 1 ? e - s : sizeof t - 1; for (size_t i = 0; i < n; i++) t[i] = bat(s + i); t[n] = 0;
            if (n < 3 || strncmp(t, "run", 3) || isId((unsigned char)t[3])) continue;
            int named = 0; for (char *z = t + 3; *z && *z != '{'; z++) if (!strncmp(z, "call", 4) && !isId((unsigned char)z[-1]) && !isId((unsigned char)z[4])) { named = 1; break; }
            if (!named) {
                unsigned long long h = 0xcbf29ce484222325ULL;
                for (const unsigned char *c = (const unsigned char *)rel; *c; c++) { h ^= *c == '\\' ? '/' : *c; h *= 0x100000001b3ULL; }
                char ks[24]; snprintf(ks, sizeof ks, "#%d", k); for (const unsigned char *c = (const unsigned char *)ks; *c; c++) { h ^= *c; h *= 0x100000001b3ULL; }
                RIDL[NRIDL] = ln; snprintf(RIDT[NRIDL], 24, "%04llx-%04llx-%04llx-%04llx", (h >> 48) & 0xffff, (h >> 32) & 0xffff, (h >> 16) & 0xffff, h & 0xffff); NRIDL++;
            }
            k++;
        }
    }
    for (int i = 0; i < NRIDL; i++) if (RIDL[i] == l) return RIDT[i];
    return NULL;
}

/* ================= 디버그 로그 ================= */
typedef struct { char t[9]; char *s; uint32_t col; } LogLn;
static LogLn *LOGL; static int NLOG, LOGCAP, LOGTOP = -1;   /* LOGTOP = -1: 늘 끝을 봄 */
static void paintLog(void);
static void logAdd(const char *s, int n) {
    if (n < 0) n = (int)strlen(s);
    if (NLOG == 5000) { free(LOGL[0].s); memmove(LOGL, LOGL + 1, sizeof(LogLn) * (NLOG - 1)); NLOG--; }   /* 5000 줄까지 */
    if (NLOG == LOGCAP) { LOGCAP = LOGCAP ? LOGCAP * 2 : 256; LOGL = xrealloc(LOGL, sizeof(LogLn) * LOGCAP); }
    LogLn *l = &LOGL[NLOG++]; time_t tt = time(NULL); struct tm tm; localtime_r(&tt, &tm); strftime(l->t, sizeof l->t, "%H:%M:%S", &tm);
    l->s = xmalloc((size_t)n + 1); memcpy(l->s, s, (size_t)n); l->s[n] = 0;
    l->col = !strncmp(l->s, "✖", 3) ? SY.red : !strncmp(l->s, "⚠", 3) ? SY.orange : l->s[0] == '[' || !strncmp(l->s, "▶", 3) || !strncmp(l->s, "■", 3) || !strncmp(l->s, "✔", 3) ? SY.mint : SY.code;
    if (win && LOGV) paintLog();
}
static void logf_(const char *fmt, ...) { char b[1024]; va_list ap; va_start(ap, fmt); int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap); logAdd(b, n < (int)sizeof b ? n : (int)sizeof b - 1); }

/* ================= 프로젝트 트리 ================= */
typedef struct { char *name, *path; int depth, dir, open, doc; } TNode;   /* doc = 내장 설명서 (읽기 전용) */
static TNode *TN; static int NTN, TNCAP, TREETOP, TREESEL = -1;
static int tnCmp(const void *a, const void *b) { const TNode *x = a, *y = b; if (x->dir != y->dir) return y->dir - x->dir; return strcmp(x->name, y->name); }
static void treeScan(const char *dir, int depth) {
    DIR *d = opendir(dir); if (!d) return; struct dirent *e; int start = NTN;
    TNode *tmp = NULL; int nt = 0, ct = 0;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "build") || !strcmp(e->d_name, "node_modules") || !strcmp(e->d_name, "__pycache__")) continue;
        char *p = xmalloc(strlen(dir) + strlen(e->d_name) + 2); sprintf(p, "%s/%s", dir, e->d_name);
        struct stat st; if (stat(p, &st)) { free(p); continue; }
        if (nt == ct) { ct = ct ? ct * 2 : 32; tmp = xrealloc(tmp, sizeof(TNode) * ct); }
        tmp[nt++] = (TNode){ strdup(e->d_name), p, depth, S_ISDIR(st.st_mode), depth == 0, 0 };
    }
    closedir(d); (void)start;
    qsort(tmp, (size_t)nt, sizeof(TNode), tnCmp);
    for (int i = 0; i < nt; i++) {
        if (NTN == TNCAP) { TNCAP = TNCAP ? TNCAP * 2 : 128; TN = xrealloc(TN, sizeof(TNode) * TNCAP); }
        TN[NTN++] = tmp[i];
        if (tmp[i].dir && depth < 12) treeScan(tmp[i].path, depth + 1);
    }
    free(tmp);
}
static int treeVisible(int *idx, int max) {   /* 닫힌 폴더 안은 건너뜀 */
    int n = 0, hide = 1 << 30;
    for (int i = 0; i < NTN; i++) { if (TN[i].depth > hide) continue; hide = 1 << 30; if (n < max) idx[n] = i; n++; if (TN[i].dir && !TN[i].open) hide = TN[i].depth; }
    return n;
}
#define TREE_RH US(26)

/* ================= 그리기: 도구 막대 · 도구 창 줄 · 프로젝트 · 탭 · 실행 창 · 상태 줄 ================= */
static int RUNTAB;   /* 지금 도는 게임이 끼워진 플러그인 탭 (cv 번호) — 코드를 직접 저장하거나 그 탭을 닫으면 게임도 끔 */
static void runStop(void);
static int plRunEmbed(void);
static int RUNPID; static int RUNFD = -1;   /* 실행 중인 게임 */
static void iconFolder(int x, int y, uint32_t c) { frameRect(x, y + US(3), US(16), US(11), c); fill(x, y + US(1), US(7), US(2), c); }
static void paintToolbar(void) {
    if (!TBH) return;
    if (!fb || !win) return;
    fill(0, 0, W, TBH, TH.panel); fill(0, TBH - US(1), W, US(1), TH.line);
    static const char *MENUS[] = { "파일", "편집", "보기", "설정", "플러그인" }; int x = US(6), by = US(5), bh = US(30), nmenu = plHasCmds() ? 5 : 4;   /* 「플러그인」 = 플러그인 명령이 있을 때 */
    for (int i = 0; i < nmenu; i++) { int mw = textW(FT_UI, MENUS[i]) + US(20); if (HOVER == HB_MENU && HOVERARG == i) roundRect(x, by, mw, bh, US(6), TH.panel2); drawText(FT_UI, x + US(10), by, bh, MENUS[i], TH.text); hit(x, by, mw, bh, HB_MENU, i); x += mw + US(2); }
    { const char *pn = PROJNAME ? PROJNAME : "JawBreaker"; int pw2 = US(20) + US(14) + textW(FT_BOLD, pn) + US(30); if (pw2 > US(320)) pw2 = US(320); int px = x + US(10);   /* 프로젝트 배지: [P] 이름 ⌄ */
      if (HOVER == HB_PROJ) roundRect(px, by, pw2, bh, US(6), TH.panel2);
      roundRect(px + US(6), by + US(5), US(20), US(20), US(4), TH.deep); char ini[8] = { 0 }; size_t q = 0; u8next(pn, strlen(pn), &q); memcpy(ini, pn, q); for (char *c = ini; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
      drawText(FT_BOLD, px + US(6) + (US(20) - textW(FT_BOLD, ini)) / 2, by + US(5), US(20), ini, TH.text);
      int ex2 = drawText(FT_BOLD, px + US(34), by, bh, pn, TH.text); line(ex2 + US(8), by + US(13), ex2 + US(12), by + US(17), US(1), TH.dim); line(ex2 + US(12), by + US(17), ex2 + US(16), by + US(13), US(1), TH.dim);
      hit(px, by, pw2, bh, HB_PROJ, 0); }
    int bx = W - US(8) - (wlCsd() ? 3 * WLBTNW : 0); if (WL) { int b0 = bx; wlPaintButtons(&b0, by, bh); }   /* 오른쪽부터: 설정 · ■ · ✓ · ▶ · 🐞 · 셸 열기 (Windows 와 같은 차례) */
    const int ord[4] = { HB_SET, HB_STOP, HB_CHECK, HB_RUN };
    for (int i = 0; i < 4; i++) {
        bx -= US(32); int id = ord[i], cx = bx + US(16), cy = by + US(15); if (HOVER == id) roundRect(bx, by, US(32), bh, US(6), TH.panel2);
        uint32_t c = TH.text;
        if (id == HB_SET) {   /* 톱니바퀴: 고리 + 이 8 개 */
            int gR = US(9); for (int yy = -gR; yy <= gR; yy++) for (int xx = -gR; xx <= gR; xx++) { double r = __builtin_sqrt((double)(xx * xx + yy * yy)) * 100.0 / UIS, an = __builtin_atan2((double)yy, (double)xx);
                int tooth = __builtin_cos(an * 8) > 0.3 && r <= 8.2; if ((r >= 3 && r <= 6.2) || (tooth && r > 5.5)) fill(cx + xx, cy + yy, US(1), US(1), c); } }
        else if (id == HB_STOP) fill(cx - US(5), cy - US(5), US(10), US(10), RUNPID ? SY.red : TH.dim);
        else if (id == HB_CHECK) { line(cx - US(6), cy, cx - US(2), cy + US(4), US(2), c); line(cx - US(2), cy + US(4), cx + US(6), cy - US(5), US(2), c); }
        else triRight(cx - US(4), cy - US(7), US(15), RUNPID ? TH.dim : c);
        hit(bx, by, US(32), bh, id, 0); bx -= i == 0 ? US(14) : US(2);
    }
    bx -= US(32); { int cx = bx + US(16), cy = by + US(15); if (HOVER == HB_DEBUG) roundRect(bx, by, US(32), bh, US(6), TH.panel2);   /* 🐞 디버그 (몸 + 더듬이 + 다리) */
        roundRect(cx - US(5), cy - US(4), US(10), US(11), US(4), TH.text); fill(cx, cy - US(3), US(1), US(10), TH.panel); line(cx - US(3), cy - US(6), cx - US(5), cy - US(8), US(1), TH.text); line(cx + US(3), cy - US(6), cx + US(5), cy - US(8), US(1), TH.text);
        for (int k = 0; k < 3; k++) { fill(cx - US(8), cy - US(2) + k * US(3), US(3), US(1), TH.text); fill(cx + US(6), cy - US(2) + k * US(3), US(3), US(1), TH.text); }
        hit(bx, by, US(32), bh, HB_DEBUG, 0); } bx -= US(2);
    { const char *t = "셸 열기"; int sw = textW(FT_BOLD, t) + US(22); bx -= US(6) + sw; roundRect(bx, by, sw, bh, US(6), TH.deep); roundRect(bx + US(1), by + US(1), sw - US(2), bh - US(2), US(5), HOVER == HB_SHELL ? TH.panel2 : TH.panel); drawText(FT_BOLD, bx + US(11), by, bh, t, TH.text); hit(bx, by, sw, bh, HB_SHELL, 0); }
    plButtonsPaint(&bx, by, bh);   /* 플러그인 단추 (button) */
    damage(0, 0, W, TBH);
}
static void paintStrip(void) {
    if (!STW) return;
    if (!fb || !win) return;
    fill(0, TBH, STW, H - TBH - SBH, TH.panel); fill(STW - US(1), TBH, US(1), H - TBH - SBH, TH.line);
    int s = US(28), ix = (STW - s) / 2;
    { int iy = TBH + US(6), on = EXPL && LEFTSEL < 0; if (on) roundRect(ix, iy, s, s, US(6), TH.accent2); iconFolder(ix + (s - US(16)) / 2, iy + (s - US(16)) / 2, on ? TH.text : TH.dim); hit(ix, iy, s, s, HB_STRIP_PROJ, 0); }
    cvStripIcons();   /* 플러그인 도구 창 (cvPanel) */
    { int iy = H - SBH - US(6) - s; if (LOGV) roundRect(ix, iy, s, s, US(6), TH.accent2); triRight(ix + US(10), iy + US(7), US(15), LOGV ? TH.text : TH.dim); hit(ix, iy, s, s, HB_STRIP_LOG, 0); }
    damage(0, TBH, STW, H - TBH - SBH);
}
static void paintTree(void) {
    if (!fb || !win || SIDEMAXL == 2) return;
    if (!PW_) return;
    if (LEFTSEL >= 0) { cvPaintPanel(); return; }   /* 플러그인 도구 창 */
    int x0 = STW, y0 = TBH, w = PW_, h = RT_ - TBH;
    fill(x0, y0, w, h, TH.panel); fill(x0 + w - US(1), y0, US(1), h, TH.line);
    drawText(FT_BOLD, x0 + US(12), y0, US(36), "프로젝트", TH.text);
    { int bx = x0 + w - US(6);   /* 오른쪽부터: ⋯ · 휴지통 · 연필 · 폴더 · + (Windows 와 같은 차례 · 선으로 그림) */
      for (int i = 0; i < 5; i++) { bx -= US(28); int cx = bx + US(14), cy = y0 + US(18); uint32_t c = TH.dim;
        if (i == 0) for (int k = -1; k <= 1; k++) fill(cx + k * US(5) - US(1), cy, US(2), US(2), c);
        else if (i == 1) { fill(cx - US(6), cy - US(5), US(12), US(1), c); fill(cx - US(2), cy - US(7), US(4), US(1), c); frameRect(cx - US(4), cy - US(4), US(9), US(11), c); fill(cx - US(1), cy - US(2), US(1), US(7), c); fill(cx + US(2), cy - US(2), US(1), US(7), c); }
        else if (i == 2) { line(cx - US(5), cy + US(5), cx + US(4), cy - US(4), US(2), c); fill(cx - US(6), cy + US(5), US(3), US(2), c); }
        else if (i == 3) iconFolder(cx - US(8), cy - US(8), c);
        else { fill(cx - US(6), cy, US(13), US(1), c); fill(cx, cy - US(6), US(1), US(13), c); }
        static const int HB_[5] = { HB_TMORE, HB_TDEL, HB_TREN, HB_TDIR, HB_TFILE }; hit(bx, y0 + US(4), US(28), US(28), HB_[i], 0);
        bx -= i == 0 || i == 2 ? US(6) : US(2); } }
    int ty = y0 + US(36), th = h - US(36); clip(x0, ty, w - US(1), th);
    static int vis[65536]; int nv = treeVisible(vis, 65536); if (nv > 65536) nv = 65536;
    int maxTop = nv - th / TREE_RH; if (maxTop < 0) maxTop = 0; if (TREETOP > maxTop) TREETOP = maxTop; if (TREETOP < 0) TREETOP = 0;
    for (int r = 0; TREETOP + r < nv && r * TREE_RH < th; r++) {
        TNode *t = &TN[vis[TREETOP + r]]; int y = ty + r * TREE_RH, ind = x0 + US(12) + t->depth * US(18);
        int sel = (!t->dir && t->path && PATH && !strcmp(t->path, PATH)) || vis[TREETOP + r] == TREESEL;
        if (sel) fill(x0, y, w - US(1), TREE_RH, TH.accent2); else if (HOVER == HB_TREE && HOVERARG == vis[TREETOP + r]) fill(x0, y, w - US(1), TREE_RH, TH.panel2);
        if (t->depth > 0) { int lx = ind - US(10); uint32_t lnc = mix(TH.dim, TH.text, 60); fill(lx, y, US(1), TREE_RH / 2, lnc); fill(lx, y + TREE_RH / 2, US(8), US(1), lnc);
            for (int k = TREETOP + r + 1, low = t->depth + 1; k < nv && low > 1; k++) {   /* 아래에 같은 단계의 형제가 더 있으면 그 단계의 세로줄을 줄 끝까지 이음 (윗단계들도) */
                int d = TN[vis[k]].depth; if (d >= low) continue; low = d; if (d < 1) break;
                int ax = lx - (t->depth - d) * US(18); if (d == t->depth) fill(ax, y + TREE_RH / 2, US(1), TREE_RH - TREE_RH / 2, lnc); else fill(ax, y, US(1), TREE_RH, lnc);
            } }
        if (t->dir) { if (t->open) { line(ind - US(1), y + US(11), ind + US(3), y + US(15), US(1), TH.dim); line(ind + US(3), y + US(15), ind + US(7), y + US(11), US(1), TH.dim); } else { line(ind + US(1), y + US(9), ind + US(5), y + US(13), US(1), TH.dim); line(ind + US(5), y + US(13), ind + US(1), y + US(17), US(1), TH.dim); } iconFolder(ind + US(12), y + (TREE_RH - US(18)) / 2, TH.dim); { int mk = tmarkOf(t->path, 1); drawText(FT_UI, ind + US(34) + US(4) - US(4), y, TREE_RH, t->name, mk >= 0 ? TMK[mk].col : TH.text); } }
        else { int mk = tmarkOf(t->path, 0); drawText(FT_UI, ind + US(8), y, TREE_RH, t->doc ? "?" : "<>", TH.dim); drawText(FT_UI, ind + US(8) + textW(FT_UI, "<>") + US(8), y, TREE_RH, t->name, mk >= 0 ? TMK[mk].col : TH.text);
            if (mk >= 0 && TMK[mk].badge[0]) drawText(FT_UI, x0 + w - US(14) - textW(FT_UI, TMK[mk].badge), y, TREE_RH, TMK[mk].badge, TMK[mk].col); }
        hit(x0, y, w - US(1), TREE_RH, HB_TREE, vis[TREETOP + r]);
    }
    noclip(); damage(x0, y0, w, h);
}
static uint32_t extCol(const char *p, char *letter) {   /* Windows 의 파일 형식 색 */
    const char *x = strrchr(p, '.'); *letter = x && x[1] ? (char)(x[1] >= 'a' && x[1] <= 'z' ? x[1] - 32 : x[1]) : 'F';
    if (x && !strcmp(x, ".jb")) return RGB(207, 142, 109);
    if (x && !strcmp(x, ".jbl")) return RGB(84, 138, 247);
    if (x && !strcmp(x, ".jbs")) return RGB(230, 180, 80);
    if (x && !strcmp(x, ".jbx")) return RGB(181, 132, 224);
    if (x && (!strcmp(x, ".png") || !strcmp(x, ".jpg") || !strcmp(x, ".wav") || !strcmp(x, ".ogg") || !strcmp(x, ".mp3"))) return RGB(95, 184, 101);
    return TH.dim;
}
static int TABX0;   /* 탭이 넘치면 왼쪽으로 밈 */
static void paintTabs(void) {
    if (!TABH) return;
    if (!fb || !win || SIDEMAXL) return;
    int x0 = EX, y0 = TBH, w = W - EX - plRightW(); fill(x0, y0, w, TABH, TH.panel); fill(x0, y0 + TABH - US(1), w, US(1), TH.line);
    clip(x0, y0, w, TABH); int x = x0 - TABX0;
    for (int i = 0; i < NDOC; i++) {
        const char *p = i == CURD ? PATH : DOCS[i].path; int mod = i == CURD ? MODIFIED : DOCS[i].mod; const char *nm = baseName(p);
        int ib = US(16), tw = US(12) + ib + US(8) + textW(FT_UI, nm) + (mod ? US(12) : 0) + US(8) + US(16) + US(10);
        if (i == CURD) { fill(x, y0, tw, TABH - US(1), TH.bg); fill(x, y0 + TABH - US(3), tw, US(2), TH.accent); }
        else if (HOVER == HB_TAB && HOVERARG == i) fill(x, y0, tw, TABH - US(1), TH.panel2);
        char L; uint32_t c = extCol(p, &L); roundRect(x + US(12), y0 + (TABH - ib) / 2, ib, ib, US(3), c); char ls[2] = { L, 0 }; drawText(FT_BOLD, x + US(12) + (ib - textW(FT_BOLD, ls)) / 2, y0 + (TABH - ib) / 2, ib, ls, RGB(30, 31, 34));
        int tx = drawText(FT_UI, x + US(20) + ib, y0, TABH, nm, i == CURD ? TH.text : TH.dim);
        if (mod) { roundRect(tx + US(4), y0 + TABH / 2 - US(3), US(6), US(6), US(3), TH.dim); tx += US(12); }
        int cx = tx + US(8) + US(8), cy = y0 + TABH / 2; uint32_t xc = HOVER == HB_TABX && HOVERARG == i ? TH.text : TH.dim; line(cx - US(4), cy - US(4), cx + US(4), cy + US(4), US(1), xc); line(cx - US(4), cy + US(4), cx + US(4), cy - US(4), US(1), xc);
        hit(x, y0, tw, TABH, HB_TAB, i); hit(cx - US(8), cy - US(8), US(16), US(16), HB_TABX, i);
        x += tw;
    }
    noclip(); damage(x0, y0, w, TABH);
}
static void paintLog(void) {
    if (!fb || !win || SIDEMAXL == 2) return;
    if (!LOGV) return;
    int x0 = STW, y0 = RT_, w = W - STW - plRightW(), lh = logH();
    fill(x0, y0, w, PHEAD, TH.panel); fill(x0, y0, w, US(1), TH.line); drawText(FT_BOLD, x0 + US(12), y0, PHEAD, "디버그 로그", TH.text);
    { int bx = x0 + w - US(12) - US(24); line(bx + US(6), y0 + US(16), bx + US(18), y0 + US(16), US(1), TH.dim); hit(bx, y0 + US(4), US(24), US(24), HB_LOGHIDE, 0);   /* — 숨기기 · ⌫ 지우기 */
      bx -= US(30); line(bx + US(4), y0 + US(16), bx + US(8), y0 + US(11), US(1), TH.dim); line(bx + US(4), y0 + US(16), bx + US(8), y0 + US(21), US(1), TH.dim); fill(bx + US(8), y0 + US(11), US(12), US(1), TH.dim); fill(bx + US(8), y0 + US(21), US(12), US(1), TH.dim); fill(bx + US(20), y0 + US(11), US(1), US(11), TH.dim);
      line(bx + US(11), y0 + US(14), bx + US(16), y0 + US(19), US(1), TH.dim); line(bx + US(11), y0 + US(19), bx + US(16), y0 + US(14), US(1), TH.dim); hit(bx, y0 + US(4), US(24), US(24), HB_LOGCLR, 0); }
    if (DBGPAUSE) {   /* 멈췄을 때 실행 창 머리: ▶ 계속 · ⤼ 다음 줄 · ↘ 들어가기 · ↗ 나가기 */
        static const char *L_[4] = { "▶ 계속", "⤼ 다음 줄", "↘ 들어가기", "↗ 나가기" }; static const int ID_[4] = { HB_DCONT, HB_DOVER, HB_DINTO, HB_DOUT };
        int bx = x0 + US(12) + textW(FT_BOLD, "디버그 로그") + US(20);
        for (int k = 0; k < 4; k++) { int bw = textW(FT_UI, L_[k]) + US(18); roundRect(bx, y0 + US(4), bw, US(24), US(5), HOVER == ID_[k] ? TH.accent2 : TH.panel2); drawText(FT_UI, bx + US(9), y0 + US(4), US(24), L_[k], TH.text); hit(bx, y0 + US(4), bw, US(24), ID_[k], 0); bx += bw + US(6); }
    }
    int by = y0 + PHEAD; fill(x0, by, w, lh, TH.bg); clip(x0, by, w, lh);
    const int rh = US(18); int nr = lh / rh, top = LOGTOP < 0 ? NLOG - nr : LOGTOP; if (top < 0) top = 0;
    int tw = textW(FT_LOG, "00:00:00") + US(18);
    for (int r = 0; r < nr && top + r < NLOG; r++) { LogLn *l = &LOGL[top + r]; int y = by + US(2) + r * rh; drawText(FT_LOG, x0 + US(12), y, rh, l->t, SY.ts); drawText(FT_LOG, x0 + US(12) + tw, y, rh, l->s, l->col); }
    noclip(); damage(x0, y0, w, PHEAD + lh);
}
static void drawStatus(void) {
    if (!fb || !win || !SBH) return;
    int y = H - SBH; fill(0, y, W, SBH, TH.panel); fill(0, y, W, US(1), TH.line);
    char s[600]; snprintf(s, sizeof s, "%s  ›  %s", PROJNAME ? PROJNAME : "", PATH ? relPath(PATH) : "새 파일");
    int ex = drawText(FT_UI, US(14), y, SBH, s, TH.dim);
    if (STATUSMSG[0]) drawText(FT_UI, ex + US(24), y, SBH, STATUSMSG, TH.text);
    else if (LINTLN > 0 && LINTVER == VER) { char m[600]; snprintf(m, sizeof m, "✖ %d줄: %s", LINTLN, LINTMSG); drawText(FT_UI, ex + US(24), y, SBH, m, SY.red); }
    else if (errAt()) { char m[600]; snprintf(m, sizeof m, "✖ %d줄: %s", ERRL, ERRM); drawText(FT_UI, ex + US(24), y, SBH, m, SY.red); }
    if (CVDOC) { damage(0, y, W, SBH); return; }   /* 플러그인 탭: 줄 · 열 없음 */
    char r[128]; snprintf(r, sizeof r, "줄 %d, 열 %d", lineOf(CUR) + 1, colOf(CUR) + 1);
    int x = W - US(14) - textW(FT_UI, "LF"); drawText(FT_UI, x, y, SBH, "LF", TH.dim); x -= US(22) + textW(FT_UI, "UTF-8"); drawText(FT_UI, x, y, SBH, "UTF-8", TH.dim); x -= US(22) + textW(FT_UI, r); drawText(FT_UI, x, y, SBH, r, TH.dim);
    if (PLSLOT[0]) { x -= US(22) + textW(FT_UI, PLSLOT); drawText(FT_UI, x, y, SBH, PLSLOT, TH.text); }   /* 플러그인 칸 (Git 브랜치 등) */
    damage(0, y, W, SBH);
}
static void acPaint(void);
static void menuPaint(void); static void inPaint(void);
static void overlays(void) { acPaint(); menuPaint(); inPaint(); }
static void paintWelcome(void);
static void paintAll(void) { if (!fb) return; if (WELCOME) { paintWelcome(); overlays(); return; } NHIT = 0; layout(); paintToolbar(); paintStrip(); paintTree(); paintTabs(); paintLog(); redrawEditor(); paintRight(); natSync(); }
static void title(void) {
    if (!fb || !win) return;
    char t[700]; if (WELCOME || !PROJDIR) snprintf(t, sizeof t, "JawBreaker Dev. — (프로젝트 없음)"); else snprintf(t, sizeof t, "%sJawBreaker Dev. — %s · %s", MODIFIED ? "● " : "", PROJNAME ? PROJNAME : "", PATH ? baseName(PATH) : "새 파일");
    if (WL) { wlTitle(t); return; }
    XChangeProperty(dpy, win, aNetName, aUtf8, 8, PropModeReplace, (unsigned char *)t, (int)strlen(t)); XStoreName(dpy, win, t);
}
static void openDocRO(const char *path0, int ro);
static void openDoc(const char *path0) { openDocRO(path0, 0); }
static void openDocRO(const char *path0, int ro) {
    char *rp = realpath(path0, NULL); const char *path = rp ? rp : path0;   /* 늘 절대 경로 (트리 · 검사 · 탭이 같은 글자로 비교) */
    for (int i = 0; i < NDOC; i++) if ((i == CURD ? PATH : DOCS[i].path) && !strcmp(i == CURD ? PATH : DOCS[i].path, path)) { if (i != CURD) { docOut(); docIn(i); } paintAll(); title(); free(rp); return; }
    { size_t pl = strlen(path); int bad = pl > 4 && !strcmp(path + pl - 4, ".jbx") ? 0 : notText(path);
      if (bad) { logf_(bad == 2 ? "✖ 너무 큰 파일이라 여기서 열 수 없습니다 (32 MB 까지): %s" : "✖ 글자 파일이 아니라 여기서 열 수 없습니다: %s", baseName(path)); paintAll(); free(rp); return; } }
    docOut(); DOCS = xrealloc(DOCS, sizeof(Doc) * (NDOC + 1)); memset(&DOCS[NDOC], 0, sizeof(Doc)); CURD = NDOC++;
    memset(&B, 0, sizeof B); PATH = strdup(path);
    { size_t pl = strlen(path); if (pl > 4 && !strcmp(path + pl - 4, ".jbx")) { size_t jn = 0; char *t = jbxDoc(path, &jn); if (t) { bloadMem(t, jn); free(t); ro = 1; } else { bloadMem("", 0); ro = 1; logf_("✖ .jbx 를 읽지 못했습니다: %s", baseName(path)); } } else bload(PATH); }
    CUR = 0; SEL = (size_t)-1; TOP = 0; WANTCOL = -1; UN = NULL; NUN = UNPOS = UNCAP = UNGROUP = 0; RO = ro; LINTLN = 0; CVDOC = 0;
    docOut(); paintAll(); title(); if (!ro) plFire(JDH_EV_OPEN, PATH);
    free(rp);
}
static char CLOSED[8][4096]; static int NCLOSED;
static void closeDoc(int i) {
    int mod = i == CURD ? MODIFIED : DOCS[i].mod; if (mod) { logf_("⚠ %s 에 저장하지 않은 바뀐 내용이 있어 닫지 않았습니다 (Ctrl+S 로 저장한 뒤 닫으십시오)", baseName(i == CURD ? PATH : DOCS[i].path)); return; }
    docOut(); Doc d = DOCS[i]; if (RUNPID && RUNTAB && d.cv == RUNTAB) { RUNTAB = 0; runStop(); }
    if (d.path && !d.ro) { if (NCLOSED == 8) { memmove(CLOSED, CLOSED + 1, sizeof CLOSED[0] * 7); NCLOSED--; } snprintf(CLOSED[NCLOSED++], sizeof CLOSED[0], "%s", d.path); }
    free(d.b.b); free(d.b.ls); free(d.path); for (int k = 0; k < d.nun; k++) free(d.un[k].t); free(d.un);
    memmove(DOCS + i, DOCS + i + 1, sizeof(Doc) * (NDOC - i - 1)); NDOC--;
    if (!NDOC) { CURD = -1; CVDOC = 0; memset(&B, 0, sizeof B); PATH = NULL; bload(""); MODIFIED = 0; CUR = 0; SEL = (size_t)-1; TOP = 0; UN = NULL; NUN = UNPOS = UNCAP = 0; }
    else { int n = CURD > i ? CURD - 1 : CURD == i ? (i < NDOC ? i : NDOC - 1) : CURD; CURD = -1; docIn(n); }
    paintAll(); title();
}

/* ================= 실행 (▶ · ■ · ✓) — 게임을 띄우고 출력을 디버그 로그로 ================= */
static char RUNNER[4096];
static void runnerFind(const char *argv0) {
    const char *e = getenv("JBDEV_RUNNER"); if (e && *e) { snprintf(RUNNER, sizeof RUNNER, "%s", e); return; }
    char self[3800]; ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); if (n > 0) { self[n] = 0; char *sl = strrchr(self, '/'); if (sl) { *sl = 0; snprintf(RUNNER, sizeof RUNNER, "%s/jawbreaker", self); if (access(RUNNER, X_OK) == 0) return; } }
    (void)argv0; snprintf(RUNNER, sizeof RUNNER, "jawbreaker");   /* PATH 에서 */
}
static char RUNBUF[8192]; static int RUNBN;
static int WLSCALE = 1;   /* Wayland 버퍼 배율 (정수 · 출력 배율 중 가장 큰 것) */
static void uiScaleDetect(void) {   /* JBDEV_SCALE (1.5 · 150) > Wayland 출력 배율 > Xft.dpi / 96 > GDK_SCALE */
    double sc = 0; const char *e = getenv("JBDEV_SCALE");
    if (e && *e) { sc = atof(e); if (sc > 8) sc /= 100; }
    if (sc <= 0 && WL) sc = WLSCALE;
    if (sc <= 0 && !WL && dpy) { char *rm = XResourceManagerString(dpy); const char *k = rm ? strstr(rm, "Xft.dpi:") : NULL; if (k) { double d = atof(k + 8); if (d >= 48) sc = d / 96; } }
    if (sc <= 0) { const char *g = getenv("GDK_SCALE"); if (g && *g) sc = atof(g); }
    if (sc < 0.5 || sc > 4) sc = 1;
    UIS = (int)(sc * 100 + 0.5); if (UIS < 100 && UIS > 90) UIS = 100;
}
static int RUNIN = -1;   /* 디버거에 명령을 보내는 곳 */
static void runStartD(int check, int debug);
static const char *const *BUILDARG;   /* NULL 이 아니면 runStart(1) 이 검사 대신 jdh build … */
static void runStart(int check) { runStartD(check, 0); }
static void runStartD(int check, int debug) {
    if (RUNPID) { logf_("⚠ 이미 실행 중입니다 — ■ 로 멈춘 뒤 다시 누르십시오"); return; }
    for (int i = 0; i < NDOC; i++) { int mod = i == CURD ? MODIFIED : DOCS[i].mod; if (mod) { if (i == CURD) bsave(); else { docOut(); int k = CURD; docIn(i); bsave(); docOut(); docIn(k); } } }   /* 실행 전에 저장 */
    if (!PROJDIR) { logf_("✖ 프로젝트 폴더가 없습니다"); return; }
    RUNTAB = 0; if (!check) plFire(JDH_EV_RUN, PROJDIR);   /* 띄우기 전에 (플러그인이 이 실행의 runEnv 를 정함 — Windows Dev. 와 같은 차례) */
    int pf[2], pi[2] = { -1, -1 }; if (pipe(pf)) return; if (debug && pipe(pi)) { close(pf[0]); close(pf[1]); return; }
    pid_t pid = fork();
    if (pid == 0) {
        if (debug) { dup2(pi[0], 0); close(pi[0]); close(pi[1]); } else { int nul = open("/dev/null", O_RDONLY); if (nul >= 0) dup2(nul, 0); }
        dup2(pf[1], 1); dup2(pf[1], 2); close(pf[0]); close(pf[1]); if (chdir(PROJDIR)) _exit(127);
        if (!check) plRunEnvApply();   /* runEnv (JDH_RUN_*) */
        if (BUILDARG) { execlp(JDHBIN[0] ? JDHBIN : "jdh", "jdh", "build", BUILDARG[0], BUILDARG[1], BUILDARG[2], (char *)NULL); fprintf(stderr, "✖ jdh 를 찾지 못했습니다\n"); _exit(127); }
        if (check) execlp(RUNNER, RUNNER, "--no-box", "--check", ".", (char *)NULL); else if (debug) execlp(RUNNER, RUNNER, "--no-box", "--debug", ".", (char *)NULL); else {
            const char *jc = getenv("JDH_COMPILE"); if (JDHBIN[0] && !getenv("JBDEV_INTERP")) { if (!jc) setenv("JDH_COMPILE", "1", 1); execlp(JDHBIN, JDHBIN, "run", ".", (char *)NULL); }   /* ▶ = jdh run (컴파일된 코드 · 실패하면 jdh 가 경고하고 해석 실행) · JBDEV_INTERP = 실행기 바로 */
            execlp(RUNNER, RUNNER, "--no-box", ".", (char *)NULL);
        }
        fprintf(stderr, "✖ 실행기를 찾지 못했습니다: %s\n", RUNNER); _exit(127);
    }
    close(pf[1]); if (debug) close(pi[0]); if (pid < 0) { close(pf[0]); if (debug) close(pi[1]); return; }
    if (ERRL) { ERRL = 0; redrawEditor(); }
    if (!check && CVDOC && plRunEmbed()) RUNTAB = CVDOC;
    RUNPID = pid; RUNFD = pf[0]; fcntl(RUNFD, F_SETFL, O_NONBLOCK); RUNBN = 0; RUNIN = debug ? pi[1] : -1;
    if (debug) {   /* 중단점을 보낸 뒤 go (프로젝트 기준 경로) */
        for (int i = 0; i < NBPS; i++) { char b[4200]; int n = snprintf(b, sizeof b, "bp %s %d\n", relPath(BPS[i].path), BPS[i].line); if (write(RUNIN, b, (size_t)n) < 0) break; }
        if (write(RUNIN, "go\n", 3) < 0) {}
    }
    logf_(BUILDARG ? "▶ 콘솔로 변환: %s" : check ? "✔ 검사: %s" : debug ? "▶ 디버그: %s (중단점 %d 개)" : "▶ 실행: %s", PROJNAME ? PROJNAME : PROJDIR, NBPS); paintToolbar();
}
static void openDoc(const char *path0);
static void dbgLine(const char *t, int n) {   /* @@JBDBG 줄은 디버거 · 그 밖은 로그 */
    if (strncmp(t, "@@JBDBG ", 8)) { logAdd(t, n); return; }
    const char *c = t + 8;
    if (!strncmp(c, "pause ", 6)) { const char *tab = strchr(c + 6, '\t'); if (!tab) return; char rel[4000]; size_t rl = (size_t)(tab - c - 6); if (rl >= sizeof rel) rl = sizeof rel - 1; memcpy(rel, c + 6, rl); rel[rl] = 0;
        DBGLINE = atoi(tab + 1); DBGPAUSE = 1; snprintf(DBGPATH, sizeof DBGPATH, "%s/%s", PROJDIR, rel); char *rp = realpath(DBGPATH, NULL); if (rp) { snprintf(DBGPATH, sizeof DBGPATH, "%s", rp); free(rp); }
        logf_("⏸ 멈춤: %s:%d (F8 계속 · F10 다음 줄 · F11 들어가기 · Shift+F11 나가기)", rel, DBGLINE);
        openDoc(DBGPATH); if (DBGLINE >= 1 && DBGLINE <= B.nl) { CUR = B.ls[DBGLINE - 1]; SEL = (size_t)-1; TOP = DBGLINE - 1 - rows() / 2; if (TOP < 0) TOP = 0; } paintAll(); return; }
    if (!strncmp(c, "var ", 4)) { char b[700]; const char *a = c + 4, *t1 = strchr(a, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL; if (!t2) return; snprintf(b, sizeof b, "   %.*s (%.*s) = %s", (int)(t1 - a), a, (int)(t2 - t1 - 1), t1 + 1, t2 + 1); logAdd(b, -1); return; }
    if (!strcmp(c, "resume")) { DBGPAUSE = 0; paintAll(); return; }
}
static void dbgGo(const char *cmd) { if (RUNIN < 0 || !DBGPAUSE) return; char b[32]; int n = snprintf(b, sizeof b, "%s\n", cmd); if (write(RUNIN, b, (size_t)n) < 0) {} DBGPAUSE = 0; paintAll(); }
static void bpToggle(int line) {
    if (!PATH || RO) return; int k = bpAt(PATH, line);
    if (k >= 0) { BPS[k] = BPS[--NBPS]; if (RUNIN >= 0) { char b[4200]; int n = snprintf(b, sizeof b, "unbp %s %d\n", relPath(PATH), line); if (write(RUNIN, b, (size_t)n) < 0) {} } }
    else { BPS = xrealloc(BPS, sizeof(BpE) * (NBPS + 1)); snprintf(BPS[NBPS].path, sizeof BPS[NBPS].path, "%s", PATH); BPS[NBPS++].line = line; if (RUNIN >= 0) { char b[4200]; int n = snprintf(b, sizeof b, "bp %s %d\n", relPath(PATH), line); if (write(RUNIN, b, (size_t)n) < 0) {} } }
    redrawEditor();
}
/* 실행 중 오류 "✖ 경로:줄  글" → 그 줄을 문법 오류와 같게 빨갛게 (첫 오류만) */
static int errAt(void) { if (!ERRL || !PATH || strcmp(PATH, ERRF)) return 0; if (!ERRSEEN) { ERRSEEN = 1; ERRV = VER; } return ERRV == VER ? ERRL : 0; }
static void errLine(const char *t) {
    if (ERRL || strncmp(t, "✖ ", 4) || !PROJDIR) return; const char *q = t + 4, *c = q;
    for (; (c = strchr(c, ':')); c++) { const char *e = c + 1; while (*e >= '0' && *e <= '9') e++; if (e > c + 1 && (*e == ' ' || !*e)) break; }
    if (!c || c == q) return; char f[4400]; snprintf(f, sizeof f, "%.*s", (int)(c - q), q);
    if (q[0] != '/') snprintf(f, sizeof f, "%s/%.*s", PROJDIR, (int)(c - q), q);
    char *rp = realpath(f, NULL); if (!rp) return; snprintf(ERRF, sizeof ERRF, "%s", rp); free(rp);
    ERRL = atoi(c + 1); ERRSEEN = 0; const char *m = c + 1; while (*m >= '0' && *m <= '9') m++; while (*m == ' ') m++; snprintf(ERRM, sizeof ERRM, "%s", m);
    if (errAt()) { redrawEditor(); drawStatus(); }
}
static void runRead(void) {
    for (;;) {
        ssize_t n = read(RUNFD, RUNBUF + RUNBN, sizeof RUNBUF - 1 - (size_t)RUNBN);
        if (n > 0) {
            RUNBN += (int)n; int st = 0;
            for (int i = 0; i < RUNBN; i++) if (RUNBUF[i] == '\n') { int ln = i - st - (i > st && RUNBUF[i - 1] == '\r'); RUNBUF[st + ln] = 0; dbgLine(RUNBUF + st, ln); errLine(RUNBUF + st); st = i + 1; }
            memmove(RUNBUF, RUNBUF + st, (size_t)(RUNBN - st)); RUNBN -= st; if (RUNBN == (int)sizeof RUNBUF - 1) { logAdd(RUNBUF, RUNBN); RUNBN = 0; }
            continue;
        }
        if (n == 0) {   /* 끝 */
            if (RUNBN) { RUNBUF[RUNBN] = 0; logAdd(RUNBUF, RUNBN); errLine(RUNBUF); }
            RUNBN = 0; close(RUNFD); RUNFD = -1; if (RUNIN >= 0) { close(RUNIN); RUNIN = -1; } if (DBGPAUSE) { DBGPAUSE = 0; redrawEditor(); } int stt = 0; waitpid(RUNPID, &stt, 0); RUNPID = 0;
            logf_("■ 끝 (%s %d)", WIFSIGNALED(stt) ? "신호" : "코드", WIFSIGNALED(stt) ? WTERMSIG(stt) : WEXITSTATUS(stt)); paintToolbar();
            { char cd[16]; snprintf(cd, sizeof cd, "%d", WIFSIGNALED(stt) ? -WTERMSIG(stt) : WEXITSTATUS(stt)); plFire(JDH_EV_RUNEND, cd); }
        }
        return;
    }
}
/* 실시간 검사: 고친 뒤 0.7 초 쉬면 뒤에서 실행기 --check (JB_CHECK_SRC = 저장하지 않은 글) → 그 파일의 오류 줄 */
static int LINTPID, LINTFD = -1; static char *LINTOUT; static size_t LINTON; static char *LINTPATH; static unsigned LINTFORVER; static double LINTSTART;
static void lintStart(void) {
    LINTDUE = 0; if (LINTPID || CURD < 0 || !PATH || !PROJDIR) return;
    const char *rel = relPath(PATH); if (rel == baseName(PATH) && strncmp(PATH, PROJDIR, strlen(PROJDIR))) return;   /* 프로젝트 밖 파일은 검사하지 않음 */
    char d[4400]; snprintf(d, sizeof d, "%s/build", PROJDIR); mkdir(d, 0755); snprintf(d, sizeof d, "%s/build/jdh", PROJDIR); mkdir(d, 0755);
    char tmp[4400]; snprintf(tmp, sizeof tmp, "%s/build/jdh/live.jb", PROJDIR);
    FILE *f = fopen(tmp, "wb"); if (!f) return; fwrite(B.b, 1, B.gs, f); fwrite(B.b + B.ge, 1, B.cap - B.ge, f); fclose(f);
    char env[4400]; snprintf(env, sizeof env, "%s|build/jdh/live.jb", rel);
    int pf[2]; if (pipe(pf)) return;
    pid_t pid = fork();
    if (pid == 0) {
        int nul = open("/dev/null", O_RDONLY); if (nul >= 0) dup2(nul, 0);
        dup2(pf[1], 1); dup2(pf[1], 2); close(pf[0]); close(pf[1]); if (chdir(PROJDIR)) _exit(127);
        setenv("JB_CHECK_SRC", env, 1); setenv("SDL_VIDEODRIVER", "dummy", 1); setenv("SDL_AUDIODRIVER", "dummy", 1);
        execlp(RUNNER, RUNNER, "--no-box", "--check", ".", (char *)NULL); _exit(127);
    }
    close(pf[1]); if (pid < 0) { close(pf[0]); return; }
    LINTPID = pid; LINTFD = pf[0]; fcntl(LINTFD, F_SETFL, O_NONBLOCK); LINTON = 0; free(LINTPATH); LINTPATH = strdup(PATH); LINTFORVER = VER; LINTSTART = nowMs();
}
static void lintDone(int killed) {
    close(LINTFD); LINTFD = -1; int st = 0; waitpid(LINTPID, &st, 0); LINTPID = 0;
    if (killed || (WIFEXITED(st) && WEXITSTATUS(st) == 127)) return;   /* 늦음 · 실행기 없음 → 바꾸지 않음 */
    LINTOUT = xrealloc(LINTOUT, LINTON + 1); LINTOUT[LINTON] = 0;
    const char *rel = relPath(LINTPATH); int ln = 0; char msg[512] = "";
    for (char *p = LINTOUT; p && *p; ) {   /* "✖ 경로:줄  글" — 이 파일의 첫 오류 */
        char *e = strchr(p, '\n'); if (e) *e = 0;
        if (!strncmp(p, "✖ ", 4)) { char *q = p + 4, *c = strchr(q, ':'); if (c) { size_t rl = (size_t)(c - q); int L = atoi(c + 1); if (L > 0 && rl == strlen(rel) && !strncmp(q, rel, rl)) { char *m = c + 1; while (*m >= '0' && *m <= '9') m++; while (*m == ' ') m++; ln = L; snprintf(msg, sizeof msg, "%s", m); break; } } }
        p = e ? e + 1 : NULL;
    }
    for (int i = 0; i < NDOC; i++) {
        const char *pp = i == CURD ? PATH : DOCS[i].path; if (!pp || strcmp(pp, LINTPATH)) continue;
        if (i == CURD) { LINTLN = ln; LINTVER = LINTFORVER; snprintf(LINTMSG, sizeof LINTMSG, "%s", msg); redrawEditor(); }
        else { DOCS[i].lintLn = ln; DOCS[i].lintVer = LINTFORVER; snprintf(DOCS[i].lintMsg, sizeof DOCS[i].lintMsg, "%s", msg); }
    }
}
static void lintRead(void) {
    for (;;) {
        char tmp[4096]; ssize_t n = read(LINTFD, tmp, sizeof tmp);
        if (n > 0) { if (LINTON + (size_t)n < (1 << 20)) { LINTOUT = xrealloc(LINTOUT, LINTON + (size_t)n + 1); memcpy(LINTOUT + LINTON, tmp, (size_t)n); LINTON += (size_t)n; } continue; }
        if (n == 0) lintDone(0);
        return;
    }
}
static int codeFile(const char *p) { static const char *X[] = { ".jb", ".jbl", ".jbs", ".c", ".h", ".cpp", ".hpp", ".cs", ".js", ".mjs", ".py" }; const char *e = strrchr(baseName(p), '.'); if (e) for (size_t i = 0; i < sizeof X / sizeof *X; i++) if (!strcmp(e, X[i])) return 1; return 0; }
static void runStop(void) { if (RUNPID) { if (RUNIN >= 0 && write(RUNIN, "stop\n", 5) < 0) {} kill(RUNPID, SIGTERM); logf_("■ 멈춤"); } }

/* ================= 자동완성 (Windows 와 같은 목록 · 같은 문맥) =================
 *   editor/native/ac-<언어>.txt: 라이브러리 \t 이름 \t 종류 \t 형태 \t 넣을 글 ($0 = 커서 · \n = 줄바꿈) \t 설명 — 처음 쓸 때 읽음
 *   문맥: 줄 머리 = jawbreaker + @stmt (if · loop …) · 줄 가운데 = jawbreaker · 별칭. = 그 라이브러리 · Use ␣ = 라이브러리 이름 · var ␣ = 형식 · 지금 파일의 var · func · Type 이름도 */
typedef struct { const char *lib, *label, *kind, *detail, *ins, *doc; } AcItem;
static AcItem *ACI; static int NACI, ACLOADED; static char *ACBUF;
static AcItem ACD[600]; static int NACD; static char ACDBUF[32768]; static int ACDN;   /* 지금 파일에서 모은 이름 */
static int ACON, ACSEL, ACTOP, ACSH[400], NACSH; static size_t ACSTART; static char ACLIB[64];
static const struct { const char *k, *ic; uint32_t c; int rank; } ACK[] = {
    { "var", "x", RGB(0x75, 0xbe, 0xff), 0 }, { "param", "x", RGB(0x75, 0xbe, 0xff), 0 }, { "pub", "x", RGB(0x4d, 0xe2, 0xb4), 1 },
    { "func", "ƒ", RGB(0xb1, 0x80, 0xd7), 2 }, { "builtin", "ƒ", RGB(0xb1, 0x80, 0xd7), 2 }, { "module", "{}", RGB(0xe2, 0xc0, 0x8d), 3 }, { "lib", "{}", RGB(0xe2, 0xc0, 0x8d), 3 },
    { "file", "◆", RGB(0xff, 0x5d, 0x8f), 3 }, { "type", "T", RGB(0xee, 0x9d, 0x28), 4 }, { "keyword", "▤", RGB(0x9d, 0x9a, 0xb3), 4 }, { "const", "◇", RGB(0x6c, 0xb6, 0xff), 4 },
    { "snippet", "⬚", RGB(0x9d, 0x9a, 0xb3), 5 } };
static int acKind(const char *k) { for (int i = 0; i < (int)(sizeof ACK / sizeof *ACK); i++) if (k && !strcmp(k, ACK[i].k)) return i; return 9; }
static AcItem *acAt(int i) { return i < NACI ? &ACI[i] : &ACD[i - NACI]; }
static char NATDIR[4096];
static void natFind(void) {   /* 설명서 · 자동완성 목록 (JBDEV_NATIVE · 실행 파일 옆 ../editor/native · 저장소 · /opt/jdh) */
    const char *e = getenv("JBDEV_NATIVE"); if (e && *e) { snprintf(NATDIR, sizeof NATDIR, "%s", e); return; }
    char self[3800]; ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); if (n > 0) { self[n] = 0; char *sl = strrchr(self, '/'); if (sl) *sl = 0; }
    const char *tries[] = { "%s/../editor/native", "%s/../../editor/native", "%s/editor/native", NULL };
    for (int i = 0; n > 0 && tries[i]; i++) { char t[4096]; snprintf(t, sizeof t, tries[i], self); char f[4200]; snprintf(f, sizeof f, "%s/ac-ko.txt", t); if (access(f, R_OK) == 0) { snprintf(NATDIR, sizeof NATDIR, "%s", t); return; } }
    snprintf(NATDIR, sizeof NATDIR, "/opt/jdh/editor/native");
}
static const char *LANGC = "ko";
static void acLoad(void) {
    if (ACLOADED) { return; }
    ACLOADED = 1;
    char p[4200]; snprintf(p, sizeof p, "%s/ac-%s.txt", NATDIR, LANGC); FILE *f = fopen(p, "rb");
    if (!f) { snprintf(p, sizeof p, "%s/ac-ko.txt", NATDIR); f = fopen(p, "rb"); }
    if (!f) { logf_("⚠ 자동완성 목록을 찾지 못했습니다: %s", NATDIR); return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); ACBUF = xmalloc((size_t)n + 1); n = (long)fread(ACBUF, 1, (size_t)n, f); fclose(f); ACBUF[n] = 0;
    int cap = 0;
    for (char *ln = ACBUF; ln && *ln; ) {
        char *e = strchr(ln, '\n'); if (e) *e = 0; if (e && e > ln && e[-1] == '\r') e[-1] = 0;
        char *fld[6] = { 0 }; int k = 0; fld[k++] = ln; for (char *q = ln; *q && k < 6; q++) if (*q == '\t') { *q = 0; fld[k++] = q + 1; }
        if (k >= 3 && *fld[1]) { if (NACI == cap) { cap = cap ? cap * 2 : 512; ACI = xrealloc(ACI, sizeof(AcItem) * cap); } ACI[NACI++] = (AcItem){ fld[0], fld[1], fld[2], k > 3 ? fld[3] : "", k > 4 ? fld[4] : "", k > 5 ? fld[5] : "" }; }
        ln = e ? e + 1 : NULL;
    }
    plAcAppend();   /* 플러그인 자동완성 (complete) */
}
static const char *acdStr(const char *s, size_t n) { if (ACDN + (int)n + 1 > (int)sizeof ACDBUF) return ""; char *d = ACDBUF + ACDN; memcpy(d, s, n); d[n] = 0; ACDN += (int)n + 1; return d; }
static void acScanDoc(void) {   /* 지금 파일: var … call 이름 · func … 이름( · Type 이름 · Use 라이브러리 call 별칭 (별칭 표는 ACALIAS) */
    NACD = 0; ACDN = 0;
    static const char *TYPES[] = { "int", "float", "string", "bit", "list", "compound", "matrix", "data", NULL };
    for (int i = 0; TYPES[i]; i++) ACD[NACD++] = (AcItem){ "@type", TYPES[i], "type", "", "", "형식" };
    static const char *TOPS[][3] = {   /* 블록 밖 줄 처음 — @top = .jb · @topl = .jbl */
        { "@top", "Use", "Use $0" }, { "@top", "var", "var $0" }, { "@top", "var public", "var public $0" }, { "@top", "run", "run{\\n    $0\\n}" }, { "@top", "func", "func $0(){\\n    \\n}" }, { "@top", "Type", "Type $0{\\n    var \\n}" },
        { "@topl", "Lib", "Lib id $0;" }, { "@topl", "Use", "Use $0" }, { "@topl", "var", "var $0" }, { "@topl", "var public", "var public $0" }, { "@topl", "func", "func $0(){\\n    \\n}" }, { "@topl", "Type", "Type $0{\\n    var \\n}" } };
    for (size_t i = 0; i < sizeof TOPS / sizeof *TOPS; i++) ACD[NACD++] = (AcItem){ TOPS[i][0], TOPS[i][1], "snippet", "", TOPS[i][2], "" };
    ACD[NACD++] = (AcItem){ "@typeP", "public", "keyword", "", "public ", "여러 파일이 같이 쓰는 변수" };
    size_t n = blen(); char *t = xmalloc(n + 1); for (size_t i = 0; i < n; i++) t[i] = bat(i); t[n] = 0;
    for (char *ln = t; ln && *ln && NACD < 590; ) {
        char *e = strchr(ln, '\n'); if (e) *e = 0; char *p = ln; while (*p == ' ' || *p == '\t') p++;
        char *c = strstr(p, " call ");
        if (!strncmp(p, "var ", 4) && c) { char *nm = c + 6; while (*nm == ' ') nm++; size_t k = 0; while (isId((unsigned char)nm[k])) k++; if (k) { char det[80]; size_t dl = (size_t)(c - p - 4); if (dl > 70) dl = 70; memcpy(det, p + 4, dl); det[dl] = 0; ACD[NACD++] = (AcItem){ "@dyn", acdStr(nm, k), strstr(p, "public") ? "pub" : "var", acdStr(det, strlen(det)), "", "이 파일의 변수" }; } }
        else if (!strncmp(p, "func ", 5)) { char *par = strchr(p, '('); if (par) { char *q = par; while (q > p && q[-1] == ' ') q--; char *b0 = q; while (b0 > p && isId((unsigned char)b0[-1])) b0--; if (q > b0) { char *pe = strchr(par, ')'); size_t pl = pe ? (size_t)(pe - par + 1) : 1; if (pl > 70) pl = 70; char nm[128]; size_t k = (size_t)(q - b0); if (k > 120) k = 120; memcpy(nm, b0, k); nm[k] = 0; char ins[160]; snprintf(ins, sizeof ins, "%s($0)", nm); ACD[NACD++] = (AcItem){ "@dyn", acdStr(nm, k), "func", acdStr(par, pl), acdStr(ins, strlen(ins)), "이 파일의 함수" }; } } }
        else if (!strncmp(p, "Type ", 5)) { char *nm = p + 5; while (*nm == ' ') nm++; size_t k = 0; while (isId((unsigned char)nm[k])) k++; if (k) { ACD[NACD++] = (AcItem){ "@type", acdStr(nm, k), "type", "", "", "사용자 정의 타입" }; ACD[NACD++] = (AcItem){ "@dyn", ACD[NACD - 1].label, "type", "(필드, …)", "", "사용자 정의 타입" }; } }
        ln = e ? e + 1 : NULL;
    }
    free(t);
}
static int acAlias(const char *al, size_t an, char *lib, size_t ln) {   /* Use 라이브러리 call 별칭; → 라이브러리 */
    size_t n = blen(); for (int l = 0; l < B.nl; l++) {
        size_t s0 = B.ls[l], e = lineEnd(l); char t[256]; size_t k = 0; for (size_t i = s0; i < e && k < 255; i++) t[k++] = bat(i); t[k] = 0; (void)n;
        char *p = t; while (*p == ' ') p++; if (strncmp(p, "Use ", 4)) continue;
        char lb[64], a2[64]; if (sscanf(p + 4, "%63s call %63[^; ]", lb, a2) == 2 && strlen(a2) == an && !strncmp(a2, al, an)) { snprintf(lib, ln, "%s", lb); return 1; }
    }
    return 0;
}
/* run 과 { 사이 (꾸밈말 자리): 1 = 꾸밈말 목록 (@run) · 2 = run call 뒤 (이름을 지음) · 0 = 아님 (괄호 · 문자열 안 · { 뒤) · 이미 쓴 꾸밈말은 RUNHAS 에 */
static char RUNHAS[260];
static int acRunCtx(const char *p) {
    while (*p == ' ' || *p == '\t') p++;
    if (strncmp(p, "run", 3) || (p[3] != ' ' && p[3] != '\t')) return 0;
    int str = 0, d = 0, o = 0; char last = 0;
    for (p += 3; *p && o < 250; p++) {
        if (str) { if (*p == '"') str = 0; continue; }
        if (*p == '"') { str = 1; last = '"'; continue; }
        if (*p == '{' || (*p == '/' && (p[1] == '/' || p[1] == '*'))) return 0;
        if (*p == '(') d++; else if (*p == ')') d--;
        else if (!d) RUNHAS[o++] = *p;
        if (*p == ')') RUNHAS[o++] = ' ';
        last = *p;
    }
    RUNHAS[o] = 0; if (str || d || (last != ' ' && last != '\t')) return 0;
    while (o && (RUNHAS[o - 1] == ' ' || RUNHAS[o - 1] == '\t')) o--;
    return o >= 4 && !strncmp(RUNHAS + o - 4, "call", 4) && (o == 4 || !isId((unsigned char)RUNHAS[o - 5])) ? 2 : 1;
}
static int acRunHas(const char *k) { size_t n = strlen(k); for (const char *q = RUNHAS; (q = strstr(q, k)); q += n) if ((q == RUNHAS || !isId((unsigned char)q[-1])) && !isId((unsigned char)q[n])) return 1; return 0; }
static int acRunOk(const char *k) {   /* 같은 꾸밈말은 한 번 · 같이 못 쓰는 짝은 뺌 */
    static const char *X[][2] = {{"belongObj", "belongClass"}, {"isCloned", "belongClass"}, {"setCore", "setMultiCore"}};
    if (acRunHas(k)) return 0;
    for (int i = 0; i < 3; i++) for (int s = 0; s < 2; s++) if (!strcmp(k, X[i][s]) && acRunHas(X[i][!s])) return 0;
    return 1;
}
static int acWant(const AcItem *a) {
    const char *l = a->lib;
    if (!strcmp(ACLIB, "*")) return !strcmp(l, "jawbreaker") || !strcmp(l, "@stmt") || !strcmp(l, "@dyn");
    if (!strcmp(ACLIB, "@expr")) return !strcmp(l, "jawbreaker") || !strcmp(l, "@dyn");
    if (!strcmp(ACLIB, "@type")) return !strcmp(l, "@type") || !strcmp(l, "@typeP");
    if (!strcmp(ACLIB, "@run")) return !strcmp(l, "@run") && acRunOk(a->label);
    return !strcmp(l, ACLIB);
}
static int acCmp(const void *x, const void *y) {
    const AcItem *a = acAt(*(const int *)x), *b = acAt(*(const int *)y);
    int r = ACK[acKind(a->kind) < 12 ? acKind(a->kind) : 11].rank - ACK[acKind(b->kind) < 12 ? acKind(b->kind) : 11].rank; if (r) return r;
    r = strcasecmp(a->label, b->label); return r ? r : *(const int *)x - *(const int *)y;
}
static void acFill(const char *pre) {   /* 그대로 앞 · 대소문자 무시 앞 · 가운데 — 차례로 */
    NACSH = 0; size_t pl = strlen(pre);
    for (int pass = 0; pass < 3; pass++) {
        int from = NACSH;
        for (int i = 0; i < NACI + NACD && NACSH < 400; i++) {
            AcItem *a = acAt(i); if (!acWant(a)) continue;
            int exact = pl && !strncmp(a->label, pre, pl), pref = !strncasecmp(a->label, pre, pl), in = !pref && pl && strcasestr(a->label, pre);
            if (pass == 0 ? !exact : pass == 1 ? !pref || exact : !in) continue;
            int dup = 0; for (int k = 0; k < NACSH; k++) if (!strcmp(acAt(ACSH[k])->label, a->label)) { dup = 1; break; }
            if (!dup) ACSH[NACSH++] = i;
        }
        qsort(ACSH + from, (size_t)(NACSH - from), sizeof(int), acCmp);
    }
}
static void acPaint(void);
static void acClose(void) { if (!ACON) return; ACON = 0; STATUSMSG[0] = 0; paintAll(); }
static void acPrefix(char *pre, size_t pn) { size_t n = CUR > ACSTART ? CUR - ACSTART : 0; if (n >= pn) n = pn - 1; for (size_t i = 0; i < n; i++) pre[i] = bat(ACSTART + i); pre[n] = 0; }
static void acStatus(void) { if (!NACSH) return; AcItem *a = acAt(ACSH[ACSEL]); snprintf(STATUSMSG, sizeof STATUSMSG, "%s %s — %s", a->label, a->detail, a->doc); }
static void acRefresh(void) {
    char pre[128]; acPrefix(pre, sizeof pre); acFill(pre);
    if (!NACSH) { acClose(); return; }
    ACSEL = 0; ACTOP = 0; acStatus(); redrawEditor(); acPaint();
}
static int acTop(void) {   /* 커서가 블록 밖인지 */
    int d = 0, s = 0; for (size_t i = 0; i < CUR; i++) { char c = bat(i); if (s) { if (c == '\\') i++; else if (c == '"' || c == '\n') s = 0; continue; } if (c == '"') s = 1; else if (c == '/' && bat(i + 1) == '/') { while (i < CUR && bat(i) != '\n') i++; } else if (c == '{') d++; else if (c == '}' && d) d--; }
    return !d;
}
static int acOpen(int manual) {   /* manual 2 = 띄어쓰기를 친 뒤 (run ␣ · Use ␣ · var ␣ 에서만) · 커서 앞 낱말 · 문맥을 보고 목록을 엶 (열렸으면 1) */
    if (CURD < 0) return 0;
    acLoad(); size_t ws = CUR; while (ws > 0 && isId((unsigned char)bat(ws - 1))) ws--;
    int l = lineOf(CUR); size_t ls = B.ls[l];
    if (!manual && CUR - ws < 1 && !(ws > ls && bat(ws - 1) == '.')) return 0;
    if (ws > ls && (bat(ws - 1) == ')' || bat(ws - 1) == ']' || bat(ws - 1) == '"')) return 0;   /* ) ] " 바로 뒤에는 이름이 올 수 없음 */
    char lib[64] = "";
    if (ws > ls && bat(ws - 1) == '.') {   /* 별칭. */
        size_t a = ws - 1; while (a > ls && isId((unsigned char)bat(a - 1))) a--; char al[64]; size_t an = ws - 1 - a; if (!an || an > 60) return 0;
        for (size_t i = 0; i < an; i++) { al[i] = bat(a + i); }
        al[an] = 0;
        if (!acAlias(al, an, lib, sizeof lib)) { if (!strcmp(al, "jaw") || !strcmp(al, "jawbreaker")) snprintf(lib, sizeof lib, "jawbreaker"); else return 0; }
    } else {
        char before[128]; size_t k = 0; for (size_t i = ls; i < ws && k < 127; i++) before[k++] = bat(i); before[k] = 0;
        int rc = acRunCtx(before); if (rc == 2) return 0;
        char *b = before; while (*b == ' ' || *b == '\t') b++; size_t bl = strlen(b); while (bl && (b[bl - 1] == ' ' || b[bl - 1] == '\t')) b[--bl] = 0;
        if (rc) snprintf(lib, sizeof lib, "@run");
        else if (!*b) { const char *dp = DOCS[CURD].path; size_t dl = strlen(dp); int isLib = dl > 4 && !strcasecmp(dp + dl - 4, ".jbl"); snprintf(lib, sizeof lib, "%s", !acTop() ? "*" : isLib ? "@topl" : "@top"); }
        else if (!strcmp(b, "Use") || !strcmp(b, "use")) snprintf(lib, sizeof lib, "@lib");
        else if (!strcmp(b, "var") || !strcmp(b, "var public")) snprintf(lib, sizeof lib, "@type");
        else if (b[bl - 1] == '"' || strchr(b, '/') == b + bl - 1) return 0;
        else snprintf(lib, sizeof lib, "@expr");
        /* 문자열 · 주석 안이면 열지 않음 */
        int q = 0; for (size_t i = 0; i < bl; i++) { if (b[i] == '"') q = !q; if (!q && b[i] == '/' && b[i + 1] == '/') return 0; } if (q) return 0;
    }
    if (manual == 2 && strcmp(lib, "@run") && strcmp(lib, "@lib") && strcmp(lib, "@type")) return 0;
    acScanDoc();
    snprintf(ACLIB, sizeof ACLIB, "%s", lib); ACSTART = ws; ACON = 1;
    char pre[128]; acPrefix(pre, sizeof pre); acFill(pre);
    if (!NACSH) { ACON = 0; return 0; }
    ACSEL = 0; ACTOP = 0; acStatus(); drawStatus(); acPaint(); return 1;
}
#define AC_RH US(26)
#define AC_W US(500)
enum { AC_ROWS = 9 };
static int ACX, ACY, ACH;
static void acPaint(void) {
    if (!ACON || !fb) return;
    int row = lineOf(ACSTART) - TOP, n = NACSH < AC_ROWS ? NACSH : AC_ROWS;
    ACH = n * AC_RH + US(4); ACX = EX + gutW() + US(4) + colOf(ACSTART) * CW - US(26); ACY = EY + (row + 1) * LH + US(4);
    if (ACY + ACH > H - SBH) ACY = EY + row * LH - ACH - US(4);   /* 아래에 자리가 없으면 위로 */
    if (ACX + AC_W > W) { ACX = W - AC_W; }
    if (ACX < 0) ACX = 0;
    if (ACSEL < ACTOP) { ACTOP = ACSEL; }
    if (ACSEL >= ACTOP + n) ACTOP = ACSEL - n + 1;
    fill(ACX, ACY, AC_W, ACH, TH.panel); frameRect(ACX, ACY, AC_W, ACH, TH.deep);
    clip(ACX + US(1), ACY + US(1), AC_W - US(2), ACH - US(2));
    for (int r = 0; r < n && ACTOP + r < NACSH; r++) {
        AcItem *a = acAt(ACSH[ACTOP + r]); int y = ACY + US(2) + r * AC_RH, k = acKind(a->kind);
        if (ACTOP + r == ACSEL) roundRect(ACX + US(3), y, AC_W - US(6), AC_RH, US(4), TH.accent2);
        const char *ic = k < 12 ? ACK[k].ic : "·"; uint32_t ic_c = k < 12 ? ACK[k].c : TH.dim;
        drawText(FT_BOLD, ACX + US(10) + (US(18) - textW(FT_BOLD, ic)) / 2, y, AC_RH, ic, ic_c);
        int x = drawText(FT_UI, ACX + US(36), y, AC_RH, a->label, TH.text);
        drawText(FT_UI, x + US(8), y, AC_RH, a->detail, TH.dim);
    }
    noclip(); damage(ACX, ACY, AC_W, ACH);
}
static void typeText(const char *s, size_t n);
static void key2(KeySym ks, unsigned st, const char *txt, int tn);
static void acAccept(void) {
    if (!ACON || !NACSH) { acClose(); return; }
    AcItem *a = acAt(ACSH[ACSEL]); const char *src = a->ins && *a->ins ? a->ins : a->label;
    int l = lineOf(ACSTART); size_t ls = B.ls[l]; char ind[64]; int ni = 0; for (size_t i = ls; i < blen() && ni < 63 && (bat(i) == ' ' || bat(i) == '\t'); i++) ind[ni++] = bat(i);
    size_t sl = strlen(src); char *out = xmalloc(sl * (size_t)(ni + 2) + 2); size_t o = 0, caret = (size_t)-1; out[0] = 0;
    for (size_t i = 0; i < sl; i++) {
        if (src[i] == '$' && src[i + 1] == '0') { caret = o; i++; continue; }
        if (src[i] == '\\' && src[i + 1] == 'n') { out[o++] = '\n'; for (int q = 0; q < ni; q++) out[o++] = ind[q]; i++; continue; }
        out[o++] = src[i];
    }
    ACON = 0; STATUSMSG[0] = 0;
    UNGROUP++; SEL = ACSTART; typeText(out, o); UNGROUP++;   /* 앞 낱말을 고른 것처럼 바꿈 */
    if (caret != (size_t)-1) { CUR = ACSTART + caret; WANTCOL = -1; }
    free(out); paintAll();
}
static int acKey(KeySym ks) {   /* 목록이 열렸을 때 먹은 키면 1 */
    if (!ACON) return 0;
    switch (ks) {
    case XK_Up: ACSEL = ACSEL > 0 ? ACSEL - 1 : NACSH - 1; acStatus(); drawStatus(); acPaint(); return 1;
    case XK_Down: ACSEL = ACSEL + 1 < NACSH ? ACSEL + 1 : 0; acStatus(); drawStatus(); acPaint(); return 1;
    case XK_Page_Up: ACSEL = ACSEL > AC_ROWS ? ACSEL - AC_ROWS : 0; acStatus(); drawStatus(); acPaint(); return 1;
    case XK_Page_Down: ACSEL = ACSEL + AC_ROWS < NACSH ? ACSEL + AC_ROWS : NACSH - 1; acStatus(); drawStatus(); acPaint(); return 1;
    case XK_Return: case XK_KP_Enter: case XK_Tab: acAccept(); return 1;
    case XK_Escape: acClose(); return 1;
    }
    return 0;
}

/* ================= 메뉴 · 입력 칸 · 명령 (Windows 와 같은 차례 · 같은 이름) ================= */
enum { C_NONE, C_NEWFILE, C_NEWDIR, C_SAVE, C_CLOSETAB, C_REOPEN, C_CLOSEPROJ, C_CHECK, C_EXPLORE, C_EXIT,
       C_UNDO, C_REDO, C_CUT, C_COPY, C_PASTE, C_SELALL, C_FIND, C_FINDNEXT, C_GOTO, C_DUP, C_DELLN, C_UP, C_DOWN, C_COMMENT, C_INDENT, C_OUTDENT,
       C_ZIN, C_ZOUT, C_ZRESET, C_TH0, C_TH1, C_TH2, C_VPROJ, C_VLOG, C_RENAME, C_DELETE, C_REFRESH, C_SHELL, C_NEWPROJ, C_OPENDIR, C_CONSOLE, C_CNDECK, C_CNNRO, C_CNPSW, C_CNPXB, C_CNPPS, C_REC0 = 100, C_AS0 = 150, C_LANG0 = 200 };
static void newProject(const char *name); static void openFolderAsk(void); static void projClose(void); static void projSwitch(const char *dir); static void recentLoad(void); static void settingsSave(void);
static int NRECENT, AUTOSAVE = 2; static char RECENT[12][4096]; static double ASAT;
typedef struct { const char *label, *keys; int cmd, check, off, sep; } MItem;
static MItem MI[96]; static int NMI, MENUON = -1, MENUX, MENUY, MENUW, MENUHOV = -1;
#define MENU_RH US(28)
static void mi(const char *l, const char *k, int cmd, int check, int off) { if (menuHidden(cmd)) return; if (NMI < 96) MI[NMI++] = (MItem){ l, k, cmd, check, off, 0 }; }
static void msep(void) { if (NMI < 96) MI[NMI++] = (MItem){ "", "", 0, 0, 1, 1 }; }
static int THEME, ZOOM = 100;
static void menuBuild(int i) {
    NMI = 0; int p = PROJDIR != NULL, doc = CURD >= 0;
    if (i == 0) {   /* 파일 */
        mi("새 파일", "Ctrl+N", C_NEWFILE, 0, !p); mi("새 프로젝트", "Ctrl+Shift+N", C_NEWPROJ, 0, 0); mi("폴더 열기", "Ctrl+O", C_OPENDIR, 0, 0); mi("새 폴더", "", C_NEWDIR, 0, !p); msep();
        mi("저장", "Ctrl+S", C_SAVE, 0, !doc || RO); mi("탭 닫기", "Ctrl+W", C_CLOSETAB, 0, !doc); mi("닫은 탭 다시 열기", "Ctrl+Shift+T", C_REOPEN, 0, !NCLOSED); mi("프로젝트 닫기", "", C_CLOSEPROJ, 0, !p); msep();
        mi("검사", "F7", C_CHECK, 0, !p || RUNPID); mi("콘솔로 변환 …", "", C_CONSOLE, 0, !p || RUNPID); msep();
        mi("탐색기에서 열기", "", C_EXPLORE, 0, !p); mi("셸 열기", "", C_SHELL, 0, !p); msep(); mi("끝내기", "Alt+F4", C_EXIT, 0, 0);
    } else if (i == 1) {   /* 편집 */
        mi("되돌리기", "Ctrl+Z", C_UNDO, 0, !doc || RO || UNPOS <= 0); mi("다시 실행", "Ctrl+Y", C_REDO, 0, !doc || RO || UNPOS >= NUN); msep();
        mi("잘라내기", "Ctrl+X", C_CUT, 0, !doc || RO); mi("복사", "Ctrl+C", C_COPY, 0, !doc); mi("붙여넣기", "Ctrl+V", C_PASTE, 0, !doc || RO); mi("모두 선택", "Ctrl+A", C_SELALL, 0, !doc); msep();
        mi("찾기", "Ctrl+F", C_FIND, 0, !doc); mi("줄로 이동", "Ctrl+G", C_GOTO, 0, !doc); msep();
        mi("줄 복제", "Ctrl+D", C_DUP, 0, !doc || RO); mi("줄 삭제", "Ctrl+Shift+K", C_DELLN, 0, !doc || RO); mi("줄 위로", "Alt+↑", C_UP, 0, !doc || RO); mi("줄 아래로", "Alt+↓", C_DOWN, 0, !doc || RO);
        mi("주석 켜기/끄기", "Ctrl+/", C_COMMENT, 0, !doc || RO); mi("들여쓰기", "Tab", C_INDENT, 0, !doc || RO); mi("내어쓰기", "Shift+Tab", C_OUTDENT, 0, !doc || RO);
    } else if (i == 2) {   /* 보기 */
        mi("글자 크게", "Ctrl+=", C_ZIN, 0, 0); mi("글자 작게", "Ctrl+-", C_ZOUT, 0, 0); mi("원래 크기", "Ctrl+0", C_ZRESET, 0, ZOOM == 100); msep();
        mi("기본 테마", "", C_TH0, THEME == 0, 0); mi("다크 테마", "", C_TH1, THEME == 1, 0); mi("라이트 테마", "", C_TH2, THEME == 2, 0); plMenuThemes(); msep();
        mi("프로젝트 창", "Alt+1", C_VPROJ, EXPL, 0); mi("디버그 로그", "Alt+4", C_VLOG, LOGV, 0);
    } else if (i == 3) {   /* 설정 (리눅스판: 언어 · 테마) */
        static const char *LN[5] = { "한국어", "English", "日本語", "简体中文", "繁體中文" }, *LC[5] = { "ko", "en", "ja", "zh-CN", "zh-TW" };
        for (int k = 0; k < 5; k++) mi(LN[k], "", C_LANG0 + k, !strcmp(LANGC, LC[k]), 0);
        msep(); mi("기본 테마", "", C_TH0, THEME == 0, 0); mi("다크 테마", "", C_TH1, THEME == 1, 0); mi("라이트 테마", "", C_TH2, THEME == 2, 0);
        msep(); static const char *AS[5] = { "자동 저장 끔", "자동 저장 1 분", "자동 저장 2 분", "자동 저장 5 분", "자동 저장 10 분" }; static const int ASV[5] = { 0, 1, 2, 5, 10 };
        for (int k = 0; k < 5; k++) mi(AS[k], "", C_AS0 + k, AUTOSAVE == ASV[k], 0);
        plMenuSettings();   /* 플러그인 켜기 · 표시 설정 · 플러그인 설정 단추 */
    } else if (i == 8) {   /* 콘솔로 변환 (jdh build deck · switch · port) */
        mi("스팀 덱 (.zip)", "", C_CNDECK, 0, !p || RUNPID); mi("닌텐도 스위치 홈브루 (.nro) — 개조한 본체용 · 판매 불가", "", C_CNNRO, 0, !p || RUNPID); msep();
        mi("정식 이식용 소스 — 닌텐도 스위치 · 스위치 2", "", C_CNPSW, 0, !p || RUNPID); mi("정식 이식용 소스 — 엑스박스", "", C_CNPXB, 0, !p || RUNPID); mi("정식 이식용 소스 — 플레이스테이션", "", C_CNPPS, 0, !p || RUNPID);
    } else if (i == 6) {   /* 플러그인 명령 */
        plMenuCmds();
    } else if (i == 7) {   /* 플러그인이 띄운 작은 메뉴 (uMenu) */
        plMenuPopup();
    } else if (i == 5) {   /* 프로젝트 배지: 최근 프로젝트 · 새 프로젝트 · 폴더 열기 · 닫기 */
        recentLoad(); for (int k = 0; k < NRECENT && k < 8; k++) mi(RECENT[k], "", C_REC0 + k, PROJDIR && !strcmp(PROJDIR, RECENT[k]), 0);
        if (NRECENT) msep(); mi("새 프로젝트", "Ctrl+Shift+N", C_NEWPROJ, 0, 0); mi("폴더 열기", "Ctrl+O", C_OPENDIR, 0, 0); mi("프로젝트 닫기", "", C_CLOSEPROJ, 0, !p);
    } else {   /* 프로젝트 창 ⋯ */
        mi("새 파일", "", C_NEWFILE, 0, !p); mi("새 폴더", "", C_NEWDIR, 0, !p); mi("이름·이동", "", C_RENAME, 0, TREESEL < 0); mi("지우기 (휴지통)", "", C_DELETE, 0, TREESEL < 0); msep();
        mi("새로 고침", "", C_REFRESH, 0, !p); mi("탐색기에서 열기", "", C_EXPLORE, 0, !p);
    }
}
static void menuPaint(void) {
    if (MENUON < 0 || !fb) return;
    int h = US(8); for (int k = 0; k < NMI; k++) h += MI[k].sep ? US(9) : MENU_RH;
    MENUW = 0; for (int k = 0; k < NMI; k++) { int w = US(40) + textW(FT_UI, MI[k].label) + US(40) + textW(FT_UI, MI[k].keys) + US(16); if (w > MENUW) MENUW = w; } if (MENUW < US(220)) MENUW = US(220);
    if (MENUX + MENUW > W) MENUX = W - MENUW - US(4);
    fill(MENUX, MENUY, MENUW, h, TH.panel); frameRect(MENUX, MENUY, MENUW, h, TH.deep);
    int y = MENUY + US(4);
    for (int k = 0; k < NMI; k++) {
        MItem *m = &MI[k]; if (m->sep) { fill(MENUX + US(10), y + US(4), MENUW - US(20), US(1), TH.line == TH.bg ? TH.panel2 : TH.line); y += US(9); continue; }
        if (k == MENUHOV && !m->off) roundRect(MENUX + US(4), y, MENUW - US(8), MENU_RH, US(4), TH.accent2);
        uint32_t c = m->off ? TH.dim : TH.text;
        if (m->check) { line(MENUX + US(14), y + US(14), MENUX + US(18), y + US(18), US(2), c); line(MENUX + US(18), y + US(18), MENUX + US(25), y + US(10), US(2), c); }
        drawText(FT_UI, MENUX + US(36), y, MENU_RH, m->label, c);
        if (*m->keys) drawText(FT_UI, MENUX + MENUW - US(14) - textW(FT_UI, m->keys), y, MENU_RH, m->keys, TH.dim);
        y += MENU_RH;
    }
    damage(MENUX, MENUY, MENUW, h);
}
static int menuItemAt(int x, int y) {
    if (MENUON < 0 || x < MENUX || x >= MENUX + MENUW) return -1;
    int yy = MENUY + US(4); for (int k = 0; k < NMI; k++) { int hh = MI[k].sep ? US(9) : MENU_RH; if (y >= yy && y < yy + hh) return MI[k].sep ? -1 : k; yy += hh; } return -1;
}
static void menuOpen(int i, int x, int y) { MENUON = i; MENUX = x; MENUY = y; MENUHOV = -1; menuBuild(i); paintAll(); }
static void menuClose(void) { if (MENUON < 0) return; MENUON = -1; paintAll(); }

/* 입력 칸 (가운데 위 · Enter = 확인 · Esc = 취소) — 새 파일 · 새 폴더 · 이름 · 찾기 · 줄 */
static int INON, INCMD, INALL; static char INTITLE[256], INTEXT[1024], INHINT[512]; static size_t INCUR;   /* INALL = 전부 고름 (치면 바뀜) */
static void inPaint(void) {
    if (!INON || !fb) return;
    int w = US(520), h = US(96), x = EX + (EW - w) / 2, y = EY + US(40); if (x < US(10)) x = US(10);
    fill(x - US(1), y - US(1), w + US(2), h + US(2), TH.deep); fill(x, y, w, h, TH.panel);
    drawText(FT_BOLD, x + US(16), y + US(8), US(24), INTITLE, TH.text);
    roundRect(x + US(14), y + US(38), w - US(28), US(30), US(5), TH.accent); roundRect(x + US(15), y + US(39), w - US(30), US(28), US(4), TH.bg);
    clip(x + US(20), y + US(38), w - US(40), US(30)); if (INALL && INTEXT[0]) fill(x + US(23), y + US(44), textW(FT_UI, INTEXT) + US(2), US(18), TH.accent2); int ex = drawText(FT_UI, x + US(24), y + US(38), US(30), INTEXT, TH.text);
    { char t[1024]; memcpy(t, INTEXT, INCUR); t[INCUR] = 0; int cx = x + US(24) + textW(FT_UI, t); fill(cx, y + US(44), US(2), US(18), TH.text); (void)ex; } noclip();
    drawText(FT_UI, x + US(16), y + US(70), US(22), INHINT[0] ? INHINT : "Enter = 확인 · Esc = 취소", INHINT[0] ? SY.red : TH.dim);
    damage(x - US(1), y - US(1), w + US(2), h + US(2));
}
static void inOpen(int cmd, const char *title, const char *init) { INALL = 0; INON = 1; INCMD = cmd; snprintf(INTITLE, sizeof INTITLE, "%s", title); snprintf(INTEXT, sizeof INTEXT, "%s", init ? init : ""); INCUR = strlen(INTEXT); INHINT[0] = 0; paintAll(); }
static void inClose(void) { INON = 0; paintAll(); }

static void cmdRun_(int c);
static void treeReload(void);
static void treeBuild(void);
static void key(KeySym ks, unsigned st, const char *txt, int tn);
static void undoRedo(int redo);
static char *bcopy_(size_t a, size_t b);
static void edIns(size_t p, const char *t, size_t n, size_t cb);
static void edDel(size_t p, size_t n, size_t cb);
static const char *treeDirSel(void) {   /* 새 파일 · 새 폴더를 만들 곳: 고른 폴더 · 고른 파일의 폴더 · 아니면 프로젝트 */
    static char d[4096]; if (TREESEL >= 0 && TREESEL < NTN && !TN[TREESEL].doc) { snprintf(d, sizeof d, "%s", TN[TREESEL].path); if (!TN[TREESEL].dir) { char *sl = strrchr(d, '/'); if (sl) *sl = 0; } return d; }
    return PROJDIR;
}
static int nameOk(const char *n) { return *n && !strchr(n, '\\') && strcmp(n, ".") && strcmp(n, "..") && !strstr(n, "../") && n[0] != '/'; }
static void trashPut(const char *path) {   /* freedesktop 휴지통 (~/.local/share/Trash) — 되살리기 정보도 씀 */
    const char *h = getenv("HOME"); if (!h) { logf_("✖ HOME 이 없어 휴지통을 쓸 수 없습니다"); return; }
    char base[4096], files[4200], info[4200]; const char *xd = getenv("XDG_DATA_HOME"); if (xd && *xd) snprintf(base, sizeof base, "%s/Trash", xd); else snprintf(base, sizeof base, "%s/.local/share/Trash", h);
    snprintf(files, sizeof files, "%s/files", base); snprintf(info, sizeof info, "%s/info", base);
    char mk[4300]; snprintf(mk, sizeof mk, "%s/.local", h); mkdir(mk, 0700); snprintf(mk, sizeof mk, "%s/.local/share", h); mkdir(mk, 0700); mkdir(base, 0700); mkdir(files, 0700); mkdir(info, 0700);
    const char *bn = baseName(path); char dst[8600], inf[8700]; int k = 0;
    do { if (k) snprintf(dst, sizeof dst, "%s/%s.%d", files, bn, k); else snprintf(dst, sizeof dst, "%s/%s", files, bn); k++; } while (access(dst, F_OK) == 0 && k < 1000);
    snprintf(inf, sizeof inf, "%s/%s.trashinfo", info, baseName(dst));
    if (rename(path, dst)) { logf_("✖ 휴지통으로 보내지 못했습니다: %s (%s)", relPath(path), strerror(errno)); return; }
    FILE *f = fopen(inf, "w"); if (f) { time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm); char ts[32]; strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%S", &tm); fprintf(f, "[Trash Info]\nPath=%s\nDeletionDate=%s\n", path, ts); fclose(f); }
    logf_("[jbdev] 휴지통으로: %s", relPath(path));
}
static void spawnDetached(const char *dir, const char *const *argv) {
    pid_t p = fork(); if (p == 0) { setsid(); if (fork() == 0) { int nul = open("/dev/null", O_RDWR); if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); } if (dir && chdir(dir)) _exit(127); execvp(argv[0], (char *const *)argv); _exit(127); } _exit(0); }
    if (p > 0) waitpid(p, NULL, 0);
}
static void shellOpen(void) {   /* 프로젝트 폴더에서 터미널 — $TERMINAL · x-terminal-emulator · GNOME · KDE · xfce · xterm */
    const char *t = getenv("TERMINAL"); const char *cands[] = { t, "x-terminal-emulator", "gnome-terminal", "konsole", "xfce4-terminal", "kitty", "alacritty", "xterm", NULL };
    for (int i = 0; i < 8; i++) { if (!cands[i] || !*cands[i]) continue; char w[512]; snprintf(w, sizeof w, "command -v %s >/dev/null 2>&1", cands[i]); if (system(w) == 0) { const char *av[] = { cands[i], NULL }; spawnDetached(PROJDIR, av); logf_("[jbdev] 셸 열기: %s", cands[i]); return; } }
    logf_("✖ 터미널 프로그램을 찾지 못했습니다 (TERMINAL 환경 변수로 정할 수 있습니다)");
}
static void settingsSave(void) {   /* ~/.config/jdh/dev-settings.txt — 다른 줄은 그대로 · theme= · lang= · zoom= 만 바꿈 */
    char d[4096], p[4200]; const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME"); if (x && *x) { mkdir(x, 0755); snprintf(d, sizeof d, "%s/jdh", x); } else if (h) { snprintf(d, sizeof d, "%s/.config", h); mkdir(d, 0755); snprintf(d, sizeof d, "%s/.config/jdh", h); } else return;
    mkdir(d, 0755); snprintf(p, sizeof p, "%s/dev-settings.txt", d);
    char *keep = NULL; size_t kn = 0; FILE *f = fopen(p, "r");
    if (f) { char ln[1024]; while (fgets(ln, sizeof ln, f)) { if (!strncmp(ln, "theme=", 6) || !strncmp(ln, "lang=", 5) || !strncmp(ln, "zoom=", 5) || !strncmp(ln, "autosave=", 9) || !strncmp(ln, "ptheme=", 7) || !strncmp(ln, "popt.", 5)) continue; size_t l = strlen(ln); keep = xrealloc(keep, kn + l + 1); memcpy(keep + kn, ln, l); kn += l; } fclose(f); }
    f = fopen(p, "w"); if (!f) { free(keep); return; } if (kn) fwrite(keep, 1, kn, f); fprintf(f, "theme=%d\nlang=%s\nzoom=%d\nautosave=%d\n", THEME, LANGC, ZOOM, AUTOSAVE); plSettingsWrite(f); fclose(f); free(keep);
}
static void glyphsClear(void) { for (int i = 0; i < GCCAP; i++) if (GC_[i].key && GC_[i].px) stbtt_FreeBitmap(GC_[i].px, NULL); free(GC_); GC_ = NULL; GCN = GCCAP = 0; }
static void zoomSet(int z) {   /* 코드 글자 크기 % (60 ~ 300) · 줄 높이도 같이 */
    if (z < 60) z = 60; if (z > 300) z = 300; ZOOM = z; FONT_PX = US(14) * z / 100; slotSet(FT_CODE, &fMono, FONT_PX);
    LH = US(22) * z / 100; ASC = (LH - FS[FT_CODE].h) / 2 + FS[FT_CODE].asc; int adv, lsb; stbtt_GetCodepointHMetrics(&fMono.info, 'M', &adv, &lsb); CW = (int)(adv * FS[FT_CODE].sc + 0.5f); if (CW < 1) CW = 1;
    glyphsClear(); settingsSave(); paintAll();
}
static void lineRange(size_t *a, size_t *b) {   /* 고른 줄들 (없으면 지금 줄) — [줄 머리, 다음 줄 머리) */
    size_t s0 = hasSelD() ? (SEL < CUR ? SEL : CUR) : CUR, s1 = hasSelD() ? (SEL < CUR ? CUR : SEL) : CUR;
    int la = lineOf(s0), lb = lineOf(s1); if (hasSelD() && lb > la && s1 == B.ls[lb]) lb--;
    *a = B.ls[la]; *b = lb + 1 < B.nl ? B.ls[lb + 1] : blen();
}
static void typeText(const char *s, size_t n);
static void replaceRange(size_t a, size_t b, const char *t, size_t n, size_t newCur) {
    int wm = MODIFIED; UNGROUP++; if (b > a) edDel(a, b - a, CUR); if (n) edIns(a, t, n, CUR); UNGROUP++; CUR = newCur > blen() ? blen() : newCur; SEL = (size_t)-1; WANTCOL = -1; ensureVisible(); redrawAll(); if (wm != MODIFIED) { title(); paintTabs(); }
}
static void eachLine(int mode) {   /* 0 = 주석 켜기/끄기 · 1 = 들여쓰기 · 2 = 내어쓰기 */
    size_t a, b; lineRange(&a, &b); char *t = bcopy_(a, b); size_t n = b - a, cap = n * 2 + 64; char *o = xmalloc(cap); size_t on = 0;
    int allCom = 1; for (char *ln = t; ln < t + n; ) { char *e = memchr(ln, '\n', (size_t)(t + n - ln)); char *q = ln; while (q < (e ? e : t + n) && (*q == ' ' || *q == '\t')) q++; if (q < (e ? e : t + n) && strncmp(q, "//", 2)) allCom = 0; ln = e ? e + 1 : t + n; }
    for (char *ln = t; ln < t + n; ) {
        char *e = memchr(ln, '\n', (size_t)(t + n - ln)); char *end = e ? e : t + n; char *q = ln; while (q < end && (*q == ' ' || *q == '\t')) q++;
        if (on + (size_t)(end - ln) + 16 > cap) { cap = cap * 2 + (size_t)(end - ln) + 16; o = xrealloc(o, cap); }
        if (mode == 1 && q < end) { memcpy(o + on, "    ", 4); on += 4; memcpy(o + on, ln, (size_t)(end - ln)); on += (size_t)(end - ln); }
        else if (mode == 2) { int k = 0; char *r = ln; while (k < 4 && r < end && *r == ' ') { r++; k++; } if (!k && r < end && *r == '\t') r++; memcpy(o + on, r, (size_t)(end - r)); on += (size_t)(end - r); }
        else if (mode == 0 && q < end) { memcpy(o + on, ln, (size_t)(q - ln)); on += (size_t)(q - ln); if (allCom) { char *r = q + 2; if (r < end && *r == ' ') r++; memcpy(o + on, r, (size_t)(end - r)); on += (size_t)(end - r); } else { memcpy(o + on, "// ", 3); on += 3; memcpy(o + on, q, (size_t)(end - q)); on += (size_t)(end - q); } }
        else { memcpy(o + on, ln, (size_t)(end - ln)); on += (size_t)(end - ln); }
        if (e) o[on++] = '\n'; ln = e ? e + 1 : t + n;
    }
    int keepSel = hasSelD(); replaceRange(a, b, o, on, a + on - (on && o[on - 1] == '\n' && b < blen() ? 1 : 0)); if (keepSel) { SEL = a; redrawAll(); }
    free(t); free(o);
}
static void moveLine(int dir) {
    size_t a, b; lineRange(&a, &b); int la = lineOf(a), lb = lineOf(b > a ? b - 1 : a);
    if (dir < 0 && la == 0) return; if (dir > 0 && lb + 1 >= B.nl) return;
    size_t oa = dir < 0 ? B.ls[la - 1] : a, ob = dir < 0 ? b : (lb + 2 < B.nl ? B.ls[lb + 2] : blen());
    char *blk = bcopy_(a, b), *other = dir < 0 ? bcopy_(oa, a) : bcopy_(b, ob); size_t bn = b - a, on2 = dir < 0 ? a - oa : ob - b;
    int noNl1 = bn && blk[bn - 1] != '\n', noNl2 = on2 && other[on2 - 1] != '\n';
    char *o = xmalloc(bn + on2 + 2); size_t n = 0, col = CUR - a;
    if (dir < 0) { memcpy(o, blk, bn); n = bn; if (noNl1) o[n++] = '\n'; memcpy(o + n, other, on2 - (noNl1 ? 1 : 0)); n += on2 - (noNl1 ? 1 : 0); replaceRange(oa, b, o, n, oa + col); }
    else { memcpy(o, other, on2); n = on2; if (noNl2) o[n++] = '\n'; size_t at = n; memcpy(o + n, blk, bn - (noNl2 ? 1 : 0)); n += bn - (noNl2 ? 1 : 0); replaceRange(a, ob, o, n, a + at + col); }
    free(blk); free(other); free(o);
}
static void findNext(void) {
    if (!INTEXT[0] || CURD < 0) return; size_t n = blen(), m = strlen(INTEXT); if (m > n) return;
    for (size_t k = 0; k < n; k++) { size_t p = (CUR + k + (hasSelD() ? 1 : 0)) % n; if (p + m > n) continue; size_t j = 0; while (j < m && bat(p + j) == INTEXT[j]) j++; if (j == m) { SEL = p; CUR = p + m; ensureVisible(); redrawAll(); return; } }
    snprintf(STATUSMSG, sizeof STATUSMSG, "찾지 못했습니다: %s", INTEXT); drawStatus(); STATUSMSG[0] = 0;
}
static char FINDTXT[1024];
static void inConfirm(void) {
    char *t = INTEXT; while (*t == ' ') t++; size_t L = strlen(t); while (L && t[L - 1] == ' ') t[--L] = 0;
    if (INCMD == 700) { INON = 0; paintAll(); plAskDone(t); return; }   /* 플러그인 uAsk (C_PASK) */
    if (INCMD == C_FIND) { snprintf(FINDTXT, sizeof FINDTXT, "%s", t); INON = 0; paintAll(); snprintf(INTEXT, sizeof INTEXT, "%s", FINDTXT); findNext(); return; }
    if (INCMD == C_DELETE) { INON = 0; cmdRun_(C_DELETE); return; }
    if (INCMD == C_OPENDIR) { char pth[4200]; const char *hm = getenv("HOME"); if (t[0] == '~' && hm) snprintf(pth, sizeof pth, "%s%s", hm, t + 1); else snprintf(pth, sizeof pth, "%s", t); struct stat st; if (stat(pth, &st) || !S_ISDIR(st.st_mode)) { snprintf(INHINT, sizeof INHINT, "폴더가 없습니다: %s", pth); inPaint(); return; } INON = 0; projSwitch(pth); return; }
    if (INCMD == C_NEWPROJ) { if (!nameOk(t) || strchr(t, '/')) { snprintf(INHINT, sizeof INHINT, "쓸 수 없는 이름입니다: %s", t); inPaint(); return; } INON = 0; newProject(t); return; }
    if (INCMD == C_GOTO) { int l = atoi(t); if (l < 1 || l > B.nl) { snprintf(INHINT, sizeof INHINT, "줄 번호 (1 ~ %d)", B.nl); inPaint(); return; } INON = 0; CUR = B.ls[l - 1]; SEL = (size_t)-1; TOP = l - 1 - rows() / 2; if (TOP < 0) TOP = 0; paintAll(); return; }
    if (!nameOk(t)) { snprintf(INHINT, sizeof INHINT, "쓸 수 없는 이름입니다: %s", t); inPaint(); return; }
    char path[8300];
    if (INCMD == C_RENAME) {
        const char *src = TN[TREESEL].path; char dir[4096]; snprintf(dir, sizeof dir, "%s", src); char *sl = strrchr(dir, '/'); if (sl) *sl = 0;
        if (strchr(t, '/')) snprintf(path, sizeof path, "%s/%s", PROJDIR, t); else snprintf(path, sizeof path, "%s/%s", dir, t);   /* / 가 있으면 프로젝트 기준 (= 옮기기) */
        if (access(path, F_OK) == 0) { snprintf(INHINT, sizeof INHINT, "이미 있는 이름입니다: %s", t); inPaint(); return; }
        if (rename(src, path)) { snprintf(INHINT, sizeof INHINT, "%s", strerror(errno)); inPaint(); return; }
        for (int i = 0; i < NDOC; i++) { char **pp = i == CURD ? &PATH : &DOCS[i].path; size_t sn = strlen(src); if (*pp && !strncmp(*pp, src, sn) && ((*pp)[sn] == 0 || (*pp)[sn] == '/')) { char *np = xmalloc(strlen(path) + strlen(*pp) - sn + 1); sprintf(np, "%s%s", path, *pp + sn); free(*pp); *pp = np; } }
        logf_("[jbdev] 이름·이동: %s → %s", relPath(src), relPath(path)); INON = 0; treeReload(); title(); paintAll(); return;
    }
    snprintf(path, sizeof path, "%s/%s", treeDirSel(), t);
    if (access(path, F_OK) == 0) { snprintf(INHINT, sizeof INHINT, "이미 있는 이름입니다: %s", t); inPaint(); return; }
    if (INCMD == C_NEWDIR) { if (mkdir(path, 0755)) { snprintf(INHINT, sizeof INHINT, "%s", strerror(errno)); inPaint(); return; } INON = 0; treeReload(); paintAll(); return; }
    FILE *f = fopen(path, "wb"); if (!f) { snprintf(INHINT, sizeof INHINT, "%s", strerror(errno)); inPaint(); return; }
    if (strlen(t) > 5 && !strcmp(t + strlen(t) - 5, ".jwst")) fputs("data{\n    \n}\n", f);
    if (strlen(t) > 3 && !strcmp(t + strlen(t) - 3, ".jb")) fputs("Use jawbreaker call jaw;\n\nrun{\n    \n}\n", f);   /* .jb 는 뼈대 */
    fclose(f); INON = 0; treeReload(); openDoc(path);
}
static void inKeyCtl(KeySym ks, unsigned st, const char *txt, int tn);
static void inKey(KeySym ks, const char *txt, int tn) { inKeyCtl(ks, 0, txt, tn); }
static void inKeyCtl(KeySym ks, unsigned st, const char *txt, int tn) {
    if ((st & ControlMask) && (ks == XK_a || ks == XK_A)) { INALL = 1; INCUR = strlen(INTEXT); paintAll(); return; }
    if (INALL && (ks == XK_BackSpace || ks == XK_Delete || (tn > 0 && (unsigned char)txt[0] >= 0x20 && !(st & ControlMask)))) { INTEXT[0] = 0; INCUR = 0; INALL = 0; if (ks == XK_BackSpace || ks == XK_Delete) { paintAll(); return; } }
    INALL = 0; if (st & ControlMask) return;
    size_t n = strlen(INTEXT);
    switch (ks) {
    case XK_Escape: inClose(); return;
    case XK_Return: case XK_KP_Enter: inConfirm(); return;
    case XK_BackSpace: if (INCUR) { size_t p = INCUR - 1; while (p > 0 && ((unsigned char)INTEXT[p] & 0xC0) == 0x80) p--; memmove(INTEXT + p, INTEXT + INCUR, n - INCUR + 1); INCUR = p; } break;
    case XK_Delete: if (INCUR < n) { size_t p = INCUR + 1; while (p < n && ((unsigned char)INTEXT[p] & 0xC0) == 0x80) p++; memmove(INTEXT + INCUR, INTEXT + p, n - p + 1); } break;
    case XK_Left: if (INCUR) { INCUR--; while (INCUR > 0 && ((unsigned char)INTEXT[INCUR] & 0xC0) == 0x80) INCUR--; } break;
    case XK_Right: if (INCUR < n) { INCUR++; while (INCUR < n && ((unsigned char)INTEXT[INCUR] & 0xC0) == 0x80) INCUR++; } break;
    case XK_Home: INCUR = 0; break; case XK_End: INCUR = n; break;
    default: if (tn > 0 && (unsigned char)txt[0] >= 0x20 && n + (size_t)tn < sizeof INTEXT - 1) { memmove(INTEXT + INCUR + tn, INTEXT + INCUR, n - INCUR + 1); memcpy(INTEXT + INCUR, txt, (size_t)tn); INCUR += (size_t)tn; } else return;
    }
    INHINT[0] = 0; paintAll();
}
static void treeReload(void) {   /* 열린 폴더는 그대로 */
    char **open = NULL; int no = 0; for (int i = 0; i < NTN; i++) if (TN[i].dir && TN[i].open && TN[i].path) { open = xrealloc(open, sizeof(char *) * (no + 1)); open[no++] = strdup(TN[i].path); }
    int docsOpen = 0; for (int i = 0; i < NTN; i++) if (TN[i].doc && TN[i].dir) docsOpen = TN[i].open;
    for (int i = 0; i < NTN; i++) { free(TN[i].name); free(TN[i].path); } NTN = 0; TREESEL = -1;
    treeBuild();
    for (int i = 0; i < NTN; i++) { if (TN[i].doc && TN[i].dir) TN[i].open = docsOpen; if (!TN[i].dir || !TN[i].path) continue; for (int k = 0; k < no; k++) if (!strcmp(open[k], TN[i].path)) TN[i].open = 1; }
    for (int k = 0; k < no; k++) free(open[k]); free(open);
}
static void cmdRun_(int c) {
    if (plCmdRun(c)) return;
    switch (c) {
    case C_NEWFILE: inOpen(C_NEWFILE, "새 파일", ".jb"); INCUR = 0; inPaint(); return;
    case C_NEWDIR: inOpen(C_NEWDIR, "새 폴더", ""); return;
    case C_RENAME: if (TREESEL >= 0 && !TN[TREESEL].doc) inOpen(C_RENAME, "이름·이동 (/ 가 있으면 프로젝트 기준 경로로 옮김)", TN[TREESEL].name); return;
    case C_DELETE: if (TREESEL >= 0 && !TN[TREESEL].doc) { const char *pth = TN[TREESEL].path; for (int i = 0; i < NDOC; i++) { const char *dp = i == CURD ? PATH : DOCS[i].path; size_t pn = strlen(pth); if (dp && !strncmp(dp, pth, pn) && (dp[pn] == 0 || dp[pn] == '/') && (i == CURD ? MODIFIED : DOCS[i].mod)) { logf_("⚠ 저장하지 않은 탭이 있어 지우지 않았습니다: %s", baseName(dp)); return; } }
            for (int i = NDOC - 1; i >= 0; i--) { const char *dp = i == CURD ? PATH : DOCS[i].path; size_t pn = strlen(pth); if (dp && !strncmp(dp, pth, pn) && (dp[pn] == 0 || dp[pn] == '/')) closeDoc(i); }
            char keep[4096]; snprintf(keep, sizeof keep, "%s", pth); trashPut(keep); treeReload(); paintAll(); } return;
    case C_REFRESH: treeReload(); paintAll(); return;
    case C_SAVE: key(XK_s, ControlMask, NULL, 0); return;
    case C_CLOSETAB: if (CURD >= 0) closeDoc(CURD); return;
    case C_REOPEN: if (NCLOSED) openDoc(CLOSED[--NCLOSED]); return;
    case C_CHECK: runStart(1); return;
    case C_CONSOLE: menuOpen(8, MENUX, MENUY); return;
    case C_CNDECK: case C_CNNRO: case C_CNPSW: case C_CNPXB: case C_CNPPS: {
        static const char *A[5][4] = { { "deck" }, { "switch" }, { "port", "--console", "switch" }, { "port", "--console", "xbox" }, { "port", "--console", "ps" } };
        BUILDARG = A[c - C_CNDECK]; runStart(1); BUILDARG = NULL; return; }
    case C_EXPLORE: { const char *av[] = { "xdg-open", PROJDIR, NULL }; spawnDetached(NULL, av); return; }
    case C_SHELL: shellOpen(); return;
    case C_NEWPROJ: inOpen(C_NEWPROJ, "새 프로젝트 폴더 (이름을 적으십시오 · ~/JawBreaker 아래)", ""); return;
    case C_OPENDIR: openFolderAsk(); return;
    case C_CLOSEPROJ: projClose(); return;
    case C_EXIT: { if (WL) { WLQUIT = 1; return; } XEvent ev = { 0 }; ev.xclient.type = ClientMessage; ev.xclient.window = win; ev.xclient.format = 32; ev.xclient.data.l[0] = (long)aDelete; XSendEvent(dpy, win, False, 0, &ev); return; }
    case C_UNDO: undoRedo(0); return; case C_REDO: undoRedo(1); return;
    case C_CUT: key(XK_x, ControlMask, NULL, 0); return; case C_COPY: key(XK_c, ControlMask, NULL, 0); return; case C_PASTE: key(XK_v, ControlMask, NULL, 0); return; case C_SELALL: key(XK_a, ControlMask, NULL, 0); return;
    case C_FIND: inOpen(C_FIND, "찾기 (F3 = 다음)", FINDTXT); return;
    case C_FINDNEXT: snprintf(INTEXT, sizeof INTEXT, "%s", FINDTXT); findNext(); return;
    case C_GOTO: { char t[64]; snprintf(t, sizeof t, "%d", lineOf(CUR) + 1); inOpen(C_GOTO, "줄로 이동", t); snprintf(INHINT, sizeof INHINT, "줄 번호 (1 ~ %d)", B.nl); INHINT[0] = 0; return; }
    case C_DUP: { size_t a, b; lineRange(&a, &b); char *t = bcopy_(a, b); size_t n = b - a; int nl = n && t[n - 1] == '\n'; char *o = xmalloc(2 * n + 2); size_t on = 0; memcpy(o, t, n); on = n; if (!nl) o[on++] = '\n'; memcpy(o + on, t, n); on += n; replaceRange(a, b, o, on, CUR + n + (nl ? 0 : 1)); free(t); free(o); return; }
    case C_DELLN: { size_t a, b; lineRange(&a, &b); if (b == blen() && a > 0 && b > a && bat(b - 1) != '\n') a--; replaceRange(a, b, "", 0, a); return; }
    case C_UP: moveLine(-1); return; case C_DOWN: moveLine(1); return;
    case C_COMMENT: eachLine(0); return; case C_INDENT: eachLine(1); return; case C_OUTDENT: eachLine(2); return;
    case C_ZIN: zoomSet(ZOOM + 10); return; case C_ZOUT: zoomSet(ZOOM - 10); return; case C_ZRESET: zoomSet(100); return;
    case C_TH0: case C_TH1: case C_TH2: THEME = c - C_TH0; PTHEME = -1; THEMEFIRE = 1; themeApply(THEME); settingsSave(); if (!WL) { XSetWindowAttributes wa = { 0 }; wa.background_pixel = TH.bg; XChangeWindowAttributes(dpy, win, CWBackPixel, &wa); } for (int i = 0; i < NLOG; i++) { const char *t = LOGL[i].s; LOGL[i].col = !strncmp(t, "✖", 3) ? SY.red : !strncmp(t, "⚠", 3) ? SY.orange : t[0] == '[' || !strncmp(t, "▶", 3) || !strncmp(t, "■", 3) || !strncmp(t, "✔", 3) ? SY.mint : SY.code; } paintAll(); return;
    case C_VPROJ: EXPL = !EXPL; paintAll(); return; case C_VLOG: LOGV = !LOGV; paintAll(); return;
    }
    if (c >= C_REC0 && c < C_REC0 + 12) { char d[4096]; snprintf(d, sizeof d, "%s", RECENT[c - C_REC0]); projSwitch(d); return; }
    if (c >= C_AS0 && c < C_AS0 + 5) { static const int ASV[5] = { 0, 1, 2, 5, 10 }; AUTOSAVE = ASV[c - C_AS0]; ASAT = nowMs() + AUTOSAVE * 60000.0; settingsSave(); logf_("[jbdev] 자동 저장: %s", AUTOSAVE ? "켬" : "끔"); return; }
    if (c >= C_LANG0 && c < C_LANG0 + 5) { static const char *LC[5] = { "ko", "en", "ja", "zh-CN", "zh-TW" }; LANGC = LC[c - C_LANG0]; ACLOADED = 0; free(ACBUF); ACBUF = NULL; free(ACI); ACI = NULL; NACI = 0; settingsSave(); treeReload(); paintAll(); }
}

/* ================= 시작 창 · 최근 프로젝트 · 자동 저장 (Windows 와 같은 모양 · 같은 파일 이름) ================= */
#ifndef JDH_VERSION
#define JDH_VERSION "0.10.1"
#endif
static void cfgPath(char *p, size_t n, const char *name) { const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME"); if (x && *x) { mkdir(x, 0755); snprintf(p, n, "%s/jdh", x); } else if (h) { char d[4096]; snprintf(d, sizeof d, "%s/.config", h); mkdir(d, 0755); snprintf(p, n, "%s/.config/jdh", h); } else snprintf(p, n, "/tmp"); mkdir(p, 0755); size_t L = strlen(p); snprintf(p + L, n - L, "/%s", name); }
static void recentLoad(void) {   /* ~/.config/jdh/dev-recent.txt · 12 개 (Windows %APPDATA%\JDH\dev-recent.txt 와 같은 꼴) */
    NRECENT = 0; char p[4200]; cfgPath(p, sizeof p, "dev-recent.txt"); FILE *f = fopen(p, "r"); if (!f) return; char ln[4096];
    while (NRECENT < 12 && fgets(ln, sizeof ln, f)) { ln[strcspn(ln, "\r\n")] = 0; struct stat st; if (*ln && stat(ln, &st) == 0 && S_ISDIR(st.st_mode)) snprintf(RECENT[NRECENT++], sizeof RECENT[0], "%s", ln); }
    fclose(f);
}
static void recentSave(void) { char p[4200]; cfgPath(p, sizeof p, "dev-recent.txt"); FILE *f = fopen(p, "w"); if (!f) return; for (int i = 0; i < NRECENT; i++) fprintf(f, "%s\n", RECENT[i]); fclose(f); }
static void recentAdd(const char *dir) {
    recentLoad(); int k = 0; for (; k < NRECENT; k++) if (!strcmp(RECENT[k], dir)) break;
    if (k == NRECENT && NRECENT < 12) { NRECENT++; }
    if (k >= NRECENT) k = NRECENT - 1;
    for (int i = k; i > 0; i--) memcpy(RECENT[i], RECENT[i - 1], sizeof RECENT[0]);
    snprintf(RECENT[0], sizeof RECENT[0], "%s", dir); recentSave();
}
static int isServerProj(const char *dir) { char p[4200]; snprintf(p, sizeof p, "%s/serverSettings.json", dir); return access(p, F_OK) == 0; }
static void projNameOf(const char *dir, char *out, size_t n) {
    char p[4200]; snprintf(p, sizeof p, "%s/project.jbs", dir); FILE *f = fopen(p, "r"); out[0] = 0;
    if (f) { char ln[1024]; while (fgets(ln, sizeof ln, f)) { char *e = strchr(ln, '='); if (!strncmp(ln, "name", 4) && e) { e++; while (*e == ' ') e++; e[strcspn(e, "\r\n")] = 0; snprintf(out, n, "%s", e); } } fclose(f); }
    if (!out[0]) snprintf(out, n, "%s", baseName(dir));
}
static void paintWelcome(void) {   /* 왼쪽: 로고 · 판 · 프로젝트 / 서버 · 설정 — 오른쪽: 새 프로젝트 · 열기 · 최근 목록 */
    NHIT = 0; int sw = US(230);
    fill(0, 0, W, H, TH.bg); fill(0, 0, sw, H, TH.panel);
    int lR = US(12); for (int yy = -lR; yy <= lR; yy++) for (int xx = -lR; xx <= lR; xx++) { double r = __builtin_sqrt((double)(xx * xx + yy * yy)) * 100.0 / UIS; if (r >= 9.5 && r <= 12 && !(xx > 0 && yy < 0 && xx > -yy / 2)) fill(US(42) + xx, US(40) + yy, US(1), US(1), TH.dim); }
    drawText(FT_BOLD, US(66), US(22), US(20), "JawBreaker Dev.", TH.text); drawText(FT_UI, US(66), US(40), US(18), "Linux · JDH " JDH_VERSION, TH.dim);
    static const char *TABS[2] = { "프로젝트", "서버" };
    for (int k = 0; k < 2; k++) { int y = US(80) + k * US(34); if (WTAB == k) roundRect(US(10), y, sw - US(20), US(30), US(5), TH.panel2); else if (HOVER == HB_WTAB && HOVERARG == k) roundRect(US(10), y, sw - US(20), US(30), US(5), mixT(TH.panel, TH.panel2, 128)); drawText(FT_UI, US(22), y, US(30), TABS[k], WTAB == k ? TH.text : TH.dim); hit(US(10), y, sw - US(20), US(30), HB_WTAB, k); }
    { int y = H - US(70); int gR = US(6); for (int yy = -gR; yy <= gR; yy++) for (int xx = -gR; xx <= gR; xx++) { double r = __builtin_sqrt((double)(xx * xx + yy * yy)) * 100.0 / UIS, an = __builtin_atan2((double)yy, (double)xx); if ((r >= 2.5 && r <= 4.5) || (__builtin_cos(an * 8) > 0.3 && r > 4 && r <= 6)) fill(US(28) + xx, y + US(11) + yy, US(1), US(1), TH.dim); }
      drawText(FT_UI, US(44), y, US(22), "설정", HOVER == HB_SET ? TH.text : TH.dim); hit(US(10), y, US(120), US(22), HB_SET, 0); drawText(FT_UI, US(44), H - US(36), US(20), "Snacks Found.", TH.dim); }
    static const char *BT[2] = { "새 프로젝트", "열기" }; int bx = W - US(24);
    for (int k = 1; k >= 0; k--) { int bw = US(136), id = k ? HB_WOPEN : HB_WNEW; bx -= bw; roundRect(bx, US(24), bw, US(30), US(4), TH.deep); roundRect(bx + US(1), US(25), bw - US(2), US(28), US(3), HOVER == id ? TH.panel2 : TH.bg); drawText(FT_UI, bx + (bw - textW(FT_UI, BT[k])) / 2, US(24), US(30), BT[k], TH.text); hit(bx, US(24), bw, US(30), id, 0); bx -= US(8); }
    recentLoad(); int y = US(84), nv = 0;
    for (int i = 0; i < NRECENT; i++) {
        if (isServerProj(RECENT[i]) != WTAB) continue; nv++;
        char nm[256]; projNameOf(RECENT[i], nm, sizeof nm);
        if (HOVER == HB_WREC && HOVERARG == i) roundRect(sw + US(16), y - US(4), W - sw - US(40), US(52), US(5), TH.panel);
        roundRect(sw + US(24), y + US(4), US(32), US(32), US(4), TH.deep); char ini[8] = { 0 }; size_t q = 0; u8next(nm, strlen(nm), &q); memcpy(ini, nm, q < 7 ? q : 7); for (char *c = ini; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
        drawText(FT_BOLD, sw + US(24) + (US(32) - textW(FT_BOLD, ini)) / 2, y + US(4), US(32), ini, TH.text);
        drawText(FT_BOLD, sw + US(68), y + US(2), US(20), nm, TH.text); drawText(FT_UI, sw + US(68), y + US(22), US(18), RECENT[i], TH.dim);
        hit(sw + US(16), y - US(4), W - sw - US(40), US(52), HB_WREC, i); y += US(56);
    }
    if (!nv) drawText(FT_UI, sw + US(24), y, US(22), WTAB ? "최근 서버 프로젝트가 없습니다 — 새 프로젝트에서 새 서버를 고르십시오." : "최근 프로젝트가 없습니다 — 새 프로젝트를 만들거나 폴더를 여십시오.", TH.dim);
    damage(0, 0, W, H);
}
static void projOpen(const char *arg);
static char *findMain(const char *arg);
static int anyModified(void) { for (int i = 0; i < NDOC; i++) if (i == CURD ? MODIFIED : DOCS[i].mod) return 1; return 0; }
static void projReset(void) { while (NDOC) closeDoc(NDOC - 1); free(PROJDIR); PROJDIR = NULL; free(PROJNAME); PROJNAME = NULL; for (int i = 0; i < NTN; i++) { free(TN[i].name); free(TN[i].path); } NTN = 0; TREESEL = -1; NCLOSED = 0; }
static void projClose(void) {
    if (anyModified()) { logf_("⚠ 저장하지 않은 탭이 있어 프로젝트를 닫지 않았습니다 (Ctrl+S 로 저장한 뒤 닫으십시오)"); return; }
    projReset(); WELCOME = 1; title(); paintAll();
}
static void projSwitch(const char *dir) {
    if (anyModified()) { logf_("⚠ 저장하지 않은 탭이 있어 다른 프로젝트를 열지 않았습니다"); return; }
    char d[4096]; snprintf(d, sizeof d, "%s", dir); projReset(); WELCOME = 0;
    projOpen(d); recentAdd(PROJDIR);
    char *m = findMain(PROJDIR); struct stat st; if (m && stat(m, &st) == 0) openDoc(m); free(m);
    logf_("[jbdev] 프로젝트 %s", PROJDIR); title(); paintAll();
}
static void newProject(const char *name) {   /* ~/JawBreaker/<이름> — jdh new project 가 있으면 그것 (같은 틀) · 없으면 project.jbs + main.jb */
    const char *h = getenv("HOME"); char base[4096]; snprintf(base, sizeof base, "%s/JawBreaker", h ? h : "/tmp"); mkdir(base, 0755);
    char dir[8300]; snprintf(dir, sizeof dir, "%s/%s", base, name); if (access(dir, F_OK) == 0) { logf_("✖ 이미 있는 이름입니다: %s", dir); return; }
    int ok = 0;
    if (JDHBIN[0]) { pid_t pid = fork(); if (pid == 0) { int nul = open("/dev/null", O_RDWR); if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); } if (chdir(base)) _exit(1); execlp(JDHBIN, JDHBIN, "new", "project", name, (char *)NULL); _exit(127); }
        int st = 0; if (pid > 0) waitpid(pid, &st, 0); ok = pid > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0 && access(dir, F_OK) == 0; }
    if (!ok) {
        if (mkdir(dir, 0755) && errno != EEXIST) { logf_("✖ 폴더를 만들지 못했습니다: %s (%s)", dir, strerror(errno)); return; }
        char pth[8400]; snprintf(pth, sizeof pth, "%s/project.jbs", dir); FILE *f = fopen(pth, "w"); if (f) { fprintf(f, "jbs 1\nname = %s\nmain = main.jb\n", name); fclose(f); }
        snprintf(pth, sizeof pth, "%s/main.jb", dir); f = fopen(pth, "w"); if (f) { fprintf(f, "Use jawbreaker call jaw;\n\nrun{\n    print(\"Hello, %s\");\n}\n", name); fclose(f); }
    }
    projSwitch(dir);
}
static void openFolderAsk(void) {   /* zenity 가 있으면 폴더 고르기 창 · 없으면 경로를 적음 */
    if (system("command -v zenity >/dev/null 2>&1") == 0) {
        FILE *pp = popen("zenity --file-selection --directory --title='Jawbreaker 프로젝트 폴더를 고르십시오 (project.jbs 가 있는 곳)' 2>/dev/null", "r");
        if (pp) { char ln[4096] = ""; if (fgets(ln, sizeof ln, pp)) ln[strcspn(ln, "\r\n")] = 0; pclose(pp); if (*ln) projSwitch(ln); return; }
    }
    inOpen(C_OPENDIR, "폴더 열기 — Jawbreaker 프로젝트 폴더 (project.jbs 가 있는 곳)", "~/");
}
static void autosaveTick(void) {   /* 정한 분마다 · 고친 탭 중 검사 오류가 없는 것만 (Windows 와 같음) */
    if (!AUTOSAVE || CURD < 0) return; if (!ASAT) { ASAT = nowMs() + AUTOSAVE * 60000.0; return; } if (nowMs() < ASAT) return;
    ASAT = nowMs() + AUTOSAVE * 60000.0; int n = 0, k0 = CURD; docOut();
    for (int i = 0; i < NDOC; i++) { Doc *d = &DOCS[i]; if (!d->mod || d->ro || (d->lintLn > 0 && d->lintVer == d->ver)) continue; docIn(i); if (bsave()) n++; docOut(); }
    docIn(k0);
    if (n) { logf_("[jbdev] 자동 저장했습니다 (파일 %d개)", n); title(); paintTabs(); paintTree(); }
}

/* ================= 입력 · 선택 · 되돌리기 · 클립보드 ================= */
static size_t selA(void) { return SEL < CUR ? SEL : CUR; }
static size_t selB(void) { return SEL < CUR ? CUR : SEL; }
static char *bcopy_(size_t a, size_t b) { char *t = xmalloc(b - a + 1); for (size_t i = a; i < b; i++) t[i - a] = bat(i); t[b - a] = 0; return t; }
/* 되돌리기: 넣기 · 지우기 기록 (이어 친 글자는 한 묶음) */
static void unPush(int ins, size_t pos, const char *t, size_t n, size_t cb, size_t ca) {
    for (int i = UNPOS; i < NUN; i++) free(UN[i].t);   /* 다시 하기 기록은 버림 */
    NUN = UNPOS; if (NUN == UNCAP) { UNCAP = UNCAP ? UNCAP * 2 : 256; UN = xrealloc(UN, sizeof(Undo) * UNCAP); }
    Undo *u = &UN[NUN++]; u->ins = ins; u->pos = pos; u->n = n; u->t = xmalloc(n + 1); memcpy(u->t, t, n); u->curBefore = cb; u->curAfter = ca; u->group = UNGROUP; UNPOS = NUN;
}
static void edIns(size_t p, const char *t, size_t n, size_t cb) { binsert(p, t, n); unPush(1, p, t, n, cb, p + n); }
static void edDel(size_t p, size_t n, size_t cb) { if (RO) return; char *t = bcopy_(p, p + n); bdelete(p, n); unPush(0, p, t, n, cb, p); free(t); }
static void redrawEdit(int wasMod) { BLINK = 1; blinkAt = nowMs(); ensureVisible(); redrawAll(); if (wasMod != MODIFIED) { title(); paintTabs(); } }
static void delSel(void) { if (!hasSel()) { SEL = (size_t)-1; return; } size_t a = selA(), b = selB(); edDel(a, b - a, CUR); CUR = a; SEL = (size_t)-1; }
static void typeText(const char *s, size_t n) {
    if (RO) { snprintf(STATUSMSG, sizeof STATUSMSG, "읽기 전용 (내장 설명서) — 고칠 수 없습니다"); drawStatus(); STATUSMSG[0] = 0; return; }
    int wm = MODIFIED, nl0 = B.nl, l = lineOf(CUR), had = hasSel();
    double t = nowMs(); int word = n == 1 && s[0] != '\n' && s[0] != ' ';
    if (had || !word || t - lastTypeAt > 1000 || NUN == 0 || !UN[NUN - 1].ins || UN[NUN - 1].pos + UN[NUN - 1].n != CUR) UNGROUP++;   /* 글자를 이어 치면 한 번에 되돌림 */
    lastTypeAt = t;
    delSel(); edIns(CUR, s, n, CUR); CUR += n; WANTCOL = -1;
    if (had || B.nl != nl0 || ensureVisible()) redrawEdit(wm); else { BLINK = 1; blinkAt = nowMs(); redrawLines(l, l); if (wm != MODIFIED) title(); }
}
static size_t jwSkip = (size_t)-1;   /* 방금 저절로 만든 빈 줄 — 습관대로 친 Enter 한 번은 넘김 */
static int jwstDoc(void) { size_t n = PATH ? strlen(PATH) : 0; return !RO && n > 5 && !strcmp(PATH + n - 5, ".jwst"); }
static int jwstKey(int ch) {   /* .jwst: 치는 대로 들여쓰기 (jwsttype.h · Windows 판과 같은 규칙) */
    size_t sk = jwSkip; jwSkip = (size_t)-1; if (!jwstDoc() || hasSel()) return 0;
    size_t s0 = B.ls[lineOf(CUR)], n = CUR - s0; if (n > 4000) return 0;
    char bef[4001], aft[JWT_MAX], ins[2 * JWT_MAX]; size_t k = 0; for (size_t i = 0; i < n; i++) bef[i] = bat(s0 + i);
    bef[n] = 0; while (k < JWT_MAX - 1 && CUR + k < blen()) { aft[k] = bat(CUR + k); k++; } aft[k] = 0;
    if (ch == '\n') return sk == CUR && strspn(bef, " \t") == n;
    int c, db, da; if (!jwType(ch, bef, aft, ins, &c, &db, &da)) return 0;
    size_t a = CUR - (size_t)db; replaceRange(a, CUR + (size_t)da, ins, strlen(ins), a + (size_t)c); if (ch == '{' || ch == ';') jwSkip = CUR; return 1;
}
static void undoRedo(int redo) {
    if (RO) return;
    if (redo ? UNPOS >= NUN : UNPOS <= 0) return;
    int wm = MODIFIED, g = redo ? UN[UNPOS].group : UN[UNPOS - 1].group;
    while (redo ? UNPOS < NUN && UN[UNPOS].group == g : UNPOS > 0 && UN[UNPOS - 1].group == g) {
        Undo *u = redo ? &UN[UNPOS++] : &UN[--UNPOS];
        if (u->ins == redo) { binsert(u->pos, u->t, u->n); } else { bdelete(u->pos, u->n); }
        CUR = redo ? u->curAfter : u->curBefore;
    }
    SEL = (size_t)-1; UNGROUP++; WANTCOL = -1; redrawEdit(wm);
}
/* 클립보드 (CLIPBOARD 선택 · UTF8_STRING) — 가진 동안 다른 프로그램의 요청에 답함 */
static Atom aClip, aTargets, aJbClip, aIncr; static char *CLIPTXT; static size_t CLIPN;
static void clipOwn(char *t, size_t n) { free(CLIPTXT); CLIPTXT = t; CLIPN = n; if (WL) { wlClipOwn(); return; } XSetSelectionOwner(dpy, aClip, win, CurrentTime); }
static void clipServe(XSelectionRequestEvent *r) {
    XSelectionEvent e = { .type = SelectionNotify, .display = r->display, .requestor = r->requestor, .selection = r->selection, .target = r->target, .property = None, .time = r->time };
    Atom prop = r->property ? r->property : r->target;
    if (r->target == aTargets) { Atom t[3] = { aTargets, aUtf8, XA_STRING }; XChangeProperty(dpy, r->requestor, prop, XA_ATOM, 32, PropModeReplace, (unsigned char *)t, 3); e.property = prop; }
    else if ((r->target == aUtf8 || r->target == XA_STRING) && CLIPTXT) { XChangeProperty(dpy, r->requestor, prop, r->target, 8, PropModeReplace, (unsigned char *)CLIPTXT, (int)CLIPN); e.property = prop; }
    XSendEvent(dpy, r->requestor, False, 0, (XEvent *)&e);
}
static void clipPasteText(const unsigned char *d, size_t n) {   /* \r\n → \n */
    char *t = xmalloc(n); size_t o = 0; for (size_t i = 0; i < n; i++) { if (d[i] == '\r') { if (i + 1 < n && d[i + 1] == '\n') continue; t[o++] = '\n'; } else t[o++] = (char)d[i]; }
    UNGROUP++; typeText(t, o); UNGROUP++; free(t);
}
static void clipPasteAsk(void) {
    if (WL) { size_t n = 0; char *t = wlClipRead(&n); if (t && n) clipPasteText((unsigned char *)t, n); free(t); return; }
    if (XGetSelectionOwner(dpy, aClip) == win) { if (CLIPTXT) typeText(CLIPTXT, CLIPN); return; }
    XConvertSelection(dpy, aClip, aUtf8, aJbClip, win, CurrentTime);   /* 답은 SelectionNotify 로 */
}
static void clipPasteGot(XSelectionEvent *e) {
    if (e->property == None) return;
    Atom ty; int fmt; unsigned long n, after; unsigned char *d = NULL;
    if (XGetWindowProperty(dpy, win, e->property, 0, 16 << 20, True, AnyPropertyType, &ty, &fmt, &n, &after, &d) == Success && d) {
        if (ty != aIncr && fmt == 8 && n) clipPasteText(d, n);
        XFree(d);
    }
}
static void moveTo(size_t p, int keepCol, int extend) {
    if (extend) { if (SEL == (size_t)-1) SEL = CUR; } else if (SEL != (size_t)-1) { SEL = (size_t)-1; CUR = p > blen() ? blen() : p; if (!keepCol) WANTCOL = -1; ensureVisible(); redrawAll(); return; }
    int l0 = lineOf(CUR); CUR = p > blen() ? blen() : p; if (!keepCol) WANTCOL = -1; BLINK = 1; blinkAt = nowMs(); UNGROUP++;
    if (ensureVisible() || extend) redrawAll(); else { int l1 = lineOf(CUR); redrawLines(l0, l0); redrawLines(l1, l1); }
}
static size_t prevChar(size_t p) { if (!p) return 0; p--; while (p > 0 && ((unsigned char)bat(p) & 0xC0) == 0x80) p--; return p; }
static size_t nextChar(size_t p) { size_t n = blen(); if (p >= n) return n; p++; while (p < n && ((unsigned char)bat(p) & 0xC0) == 0x80) p++; return p; }
static size_t wordLeft(size_t p) { while (p > 0 && !isId((unsigned char)bat(p - 1))) p = prevChar(p); while (p > 0 && isId((unsigned char)bat(p - 1))) p = prevChar(p); return p; }
static size_t wordRight(size_t p) { size_t n = blen(); while (p < n && !isId((unsigned char)bat(p))) p = nextChar(p); while (p < n && isId((unsigned char)bat(p))) p = nextChar(p); return p; }
static void key(KeySym ks, unsigned st, const char *txt, int tn) {
    int ctrl = st & ControlMask;
    if (acKey(ks)) return;
    if (ctrl && ks == XK_space) { acOpen(1); return; }
    if (ACON && (ks == XK_Left || ks == XK_Right || ks == XK_Home || ks == XK_End || ctrl)) acClose();
    if (ACON && ks == XK_BackSpace) { key2(ks, st, txt, tn); if (CUR < ACSTART || (CUR == ACSTART && !(ACSTART > 0 && bat(ACSTART - 1) == '.'))) acClose(); else acRefresh(); return; }
    key2(ks, st, txt, tn);
    if (!ctrl && tn > 0 && (unsigned char)txt[0] >= 0x20 && !jwstDoc()) {   /* 친 뒤: 낱말 글자 · 점이면 목록 · 아니면 닫음 */
        int idc = isId((unsigned char)txt[0]);
        if (ACON && idc) acRefresh(); else if (ACON) { acClose(); if (txt[0] == '.') acOpen(0); else if (txt[0] == ' ') acOpen(2); }
        else if (idc || txt[0] == '.') acOpen(0);
        else if (txt[0] == ' ') acOpen(2);
    }
}
static void key2(KeySym ks, unsigned st, const char *txt, int tn) {
    int ctrl = st & ControlMask, shift = st & ShiftMask, alt = st & Mod1Mask, l = lineOf(CUR);
    if (ctrl && shift && (ks == XK_K || ks == XK_k)) { cmdRun_(C_DELLN); return; }
    if (ctrl && shift && (ks == XK_T || ks == XK_t)) { cmdRun_(C_REOPEN); return; }
    if (ctrl && shift && (ks == XK_N || ks == XK_n)) { cmdRun_(C_NEWPROJ); return; }
    if (ctrl && (ks == XK_o || ks == XK_O)) { cmdRun_(C_OPENDIR); return; }
    if (ctrl) switch (ks) {
        case XK_n: case XK_N: cmdRun_(C_NEWFILE); return;
        case XK_f: case XK_F: cmdRun_(C_FIND); return;
        case XK_g: case XK_G: cmdRun_(C_GOTO); return;
        case XK_d: case XK_D: cmdRun_(C_DUP); return;
        case XK_slash: cmdRun_(C_COMMENT); return;
        case XK_equal: case XK_plus: case XK_KP_Add: cmdRun_(C_ZIN); return;
        case XK_minus: case XK_KP_Subtract: cmdRun_(C_ZOUT); return;
        case XK_0: cmdRun_(C_ZRESET); return;
    }
    if (alt && (ks == XK_s || ks == XK_S)) { cmdRun_(C_SAVE); return; }   /* 지금 파일만 (리눅스는 Ctrl+S 도 같음) */
    if (alt) switch (ks) { case XK_Up: cmdRun_(C_UP); return; case XK_Down: cmdRun_(C_DOWN); return; case XK_1: cmdRun_(C_VPROJ); return; case XK_4: cmdRun_(C_VLOG); return; }
    if (ks == XK_F3) { cmdRun_(C_FINDNEXT); return; }
    if (DBGPAUSE && ks == XK_F8) { dbgGo("run"); return; }
    if (DBGPAUSE && ks == XK_F10) { dbgGo("over"); return; }
    if (DBGPAUSE && ks == XK_F11) { dbgGo(shift ? "out" : "into"); return; }
    if (ks == XK_F9) { bpToggle(l + 1); return; }
    if (ks == XK_F7) { runStart(1); return; }
    if ((ks == XK_Tab && hasSelD() && lineOf(SEL) != lineOf(CUR)) || ks == XK_ISO_Left_Tab) { cmdRun_(ks == XK_ISO_Left_Tab || shift ? C_OUTDENT : C_INDENT); return; }
    if (ctrl) switch (ks) {
        case XK_s: case XK_S: { int wm = MODIFIED; if (!PATH) return; if (!bsave()) logf_("✖ 저장하지 못했습니다: %s (%s)", relPath(PATH), strerror(errno)); drawStatus(); if (wm && !MODIFIED && RUNPID && RUNTAB && codeFile(PATH)) { RUNTAB = 0; runStop(); } if (wm != MODIFIED) { title(); paintTabs(); paintTree(); } return; }
        case XK_w: case XK_W: if (CURD >= 0) closeDoc(CURD); return;
        case XK_Tab: if (NDOC > 1) { int n = (CURD + (shift ? NDOC - 1 : 1)) % NDOC; docOut(); docIn(n); paintAll(); title(); } return;
        case XK_z: case XK_Z: undoRedo(shift ? 1 : 0); return;
        case XK_y: case XK_Y: undoRedo(1); return;
        case XK_a: case XK_A: SEL = 0; CUR = blen(); ensureVisible(); redrawAll(); return;
        case XK_c: case XK_C: case XK_x: case XK_X: case XK_Insert: {
            size_t a = hasSel() ? selA() : B.ls[l], b = hasSel() ? selB() : (l + 1 < B.nl ? B.ls[l + 1] : blen());   /* 고른 것이 없으면 그 줄 */
            if (b > a) clipOwn(bcopy_(a, b), b - a);
            if ((ks == XK_x || ks == XK_X) && b > a) { int wm = MODIFIED; UNGROUP++; edDel(a, b - a, CUR); CUR = a; SEL = (size_t)-1; UNGROUP++; redrawEdit(wm); }
            return; }
        case XK_v: case XK_V: clipPasteAsk(); return;
        case XK_Left: moveTo(wordLeft(CUR), 0, shift); return;
        case XK_Right: moveTo(wordRight(CUR), 0, shift); return;
    }
    if (shift && ks == XK_Insert) { clipPasteAsk(); return; }
    switch (ks) {
    case XK_F5: runStart(0); return;
    case XK_F6: runStart(1); return;
    case XK_Left: moveTo(hasSel() && !shift ? selA() : prevChar(CUR), 0, shift); return;
    case XK_Right: moveTo(hasSel() && !shift ? selB() : nextChar(CUR), 0, shift); return;
    case XK_Up: case XK_Down: case XK_Page_Up: case XK_Page_Down: {
        int d = ks == XK_Up ? -1 : ks == XK_Down ? 1 : ks == XK_Page_Up ? -rows() : rows(), nl = l + d;
        if (nl < 0) { nl = 0; }
        if (nl >= B.nl) nl = B.nl - 1;
        if (WANTCOL < 0) WANTCOL = colOf(CUR);
        if (ks == XK_Page_Up || ks == XK_Page_Down) { TOP += d; if (TOP > B.nl - 1) TOP = B.nl - 1; if (TOP < 0) TOP = 0; }
        moveTo(posAtCol(nl, WANTCOL), 1, shift); if (ks == XK_Page_Up || ks == XK_Page_Down) redrawAll(); return; }
    case XK_Home: { size_t s0 = B.ls[l], k = s0; while (k < lineEnd(l) && (bat(k) == ' ' || bat(k) == '\t')) k++; moveTo(ctrl ? 0 : CUR == k ? s0 : k, 0, shift); return; }
    case XK_End: moveTo(ctrl ? blen() : lineEnd(l), 0, shift); return;
    case XK_BackSpace: { int wm = MODIFIED; UNGROUP++; if (hasSel()) delSel(); else if (CUR) { size_t p = prevChar(CUR); edDel(p, CUR - p, CUR); CUR = p; } else return; WANTCOL = -1; redrawEdit(wm); return; }
    case XK_Delete: { int wm = MODIFIED; UNGROUP++; if (hasSel()) delSel(); else if (CUR < blen()) edDel(CUR, nextChar(CUR) - CUR, CUR); else return; redrawEdit(wm); return; }
    case XK_Escape: if (SEL != (size_t)-1) { SEL = (size_t)-1; redrawAll(); } return;
    case XK_Return: case XK_KP_Enter: {   /* 들여쓰기를 이어 감 · { 뒤면 한 단계 더 */
        if (jwstKey('\n')) return;
        char ind[256]; int n = 0; ind[n++] = '\n'; size_t s0 = B.ls[l];
        while (n < 200 && s0 + (size_t)n - 1 < lineEnd(l) && (bat(s0 + n - 1) == ' ' || bat(s0 + n - 1) == '\t')) { ind[n] = bat(s0 + n - 1); n++; }
        if (CUR > 0 && bat(CUR - 1) == '{') for (int q = 0; q < 4; q++) ind[n++] = ' ';
        typeText(ind, (size_t)n); return; }
    case XK_Tab: case XK_ISO_Left_Tab: typeText("    ", 4); return;
    }
    if (ctrl || tn <= 0) return;
    if ((unsigned char)txt[0] < 0x20 || txt[0] == 0x7f) return;
    if (tn == 1 && txt[0] != ' ' && jwstKey(txt[0])) return;
    typeText(txt, (size_t)tn);
}
static size_t posAtXY(int px, int py) {
    int row = (py - EY) / LH, l = TOP + row; if (py < EY) l = TOP - 1; if (l >= B.nl) l = B.nl - 1; if (l < 0) l = 0;
    int col = (px - EX - gutW() - 4 + CW / 2) / CW; if (col < 0) col = 0;
    return posAtCol(l, col);
}

/* ================= 메모리 (이 프로세스만 쓰는 양) ================= */
static void memReport(const char *tag) {
    FILE *f = fopen("/proc/self/smaps_rollup", "r"); if (!f) return;
    char ln[256]; long rss = 0, pss = 0, pc = 0, pd = 0;
    while (fgets(ln, sizeof ln, f)) { long v; if (sscanf(ln, "Rss: %ld", &v) == 1) rss = v; else if (sscanf(ln, "Pss: %ld", &v) == 1) pss = v; else if (sscanf(ln, "Private_Clean: %ld", &v) == 1) pc = v; else if (sscanf(ln, "Private_Dirty: %ld", &v) == 1) pd = v; }
    fclose(f);
    printf("[mem] %s: 개인 %.2f MB (쓴 것 %.2f MB) · PSS %.2f MB · RSS %.2f MB\n", tag, (pc + pd) / 1024.0, pd / 1024.0, pss / 1024.0, rss / 1024.0);
}

/* ================= 시작 ================= */
static char *findMain(const char *arg) {
    struct stat st; if (!arg) return NULL;
    if (stat(arg, &st) == 0 && S_ISDIR(st.st_mode)) {   /* 프로젝트 폴더: project.jbs 의 main = … (없으면 main.jb) */
        char p[4096]; snprintf(p, sizeof p, "%s/project.jbs", arg); FILE *f = fopen(p, "r"); char mn[1024] = "main.jb";
        if (f) { char ln[1024]; while (fgets(ln, sizeof ln, f)) { char *e = strchr(ln, '='); if (!strncmp(ln, "main", 4) && e) { e++; while (*e == ' ') e++; e[strcspn(e, "\r\n")] = 0; if (*e) snprintf(mn, sizeof mn, "%s", e); } } fclose(f); }
        char *r = xmalloc(strlen(arg) + strlen(mn) + 2); sprintf(r, "%s/%s", arg, mn); return r;
    }
    return strdup(arg);
}
static void projOpen(const char *arg) {
    struct stat st; char *dir = NULL;
    if (arg && stat(arg, &st) == 0 && S_ISDIR(st.st_mode)) dir = realpath(arg, NULL);
    else if (arg) { char *rp = realpath(arg, NULL); if (rp) { char *sl = strrchr(rp, '/'); if (sl) *sl = 0; dir = rp; } }
    if (!dir) { char cwd[4096]; dir = strdup(getcwd(cwd, sizeof cwd) ? cwd : "."); }
    PROJDIR = dir; char p[4400]; snprintf(p, sizeof p, "%s/project.jbs", dir); FILE *f = fopen(p, "r");
    if (f) { char ln[1024]; while (fgets(ln, sizeof ln, f)) { char *e = strchr(ln, '='); if (!strncmp(ln, "name", 4) && e) { e++; while (*e == ' ') e++; e[strcspn(e, "\r\n")] = 0; if (*e) PROJNAME = strdup(e); } } fclose(f); }
    if (!PROJNAME) PROJNAME = strdup(baseName(dir));
    treeBuild(); plFire(JDH_EV_PROJECT, PROJDIR);
}
static void treeBuild(void) {   /* 프로젝트 + 맨 끝 「내장 설명서」 (Windows 와 같은 차례 · 프로젝트가 열려 있으면 접음) */
    NTN = 0; if (PROJDIR) treeScan(PROJDIR, 0);
    static const char *ORDER[] = { "jawbreaker.jbl", "Zerver.jbl", "Store.jbl", "Neuron.jbl", "NeuronPlus.jbl", "NeuronPP.jbl", "advMath.jbl", "Graphite.jbl", "Locmitt.jbl", "DisPlayer.jbl", "obJector.jbl", "colliders.jbl", "Canvas.jbl", "Magellan.jbl", "soundMaster.jbl", "SeongBin.jbl", "YunMint.jbl", "jook.jbl", "Terra.jbl", "wakppuBall.jbl", "Fluwery.jbl", "SteamFunk.jbl", "GLManager.jbl", "KefRame.jbl", "PageJaw.jbl", "optix.jbl", NULL };
    char dir[4300]; snprintf(dir, sizeof dir, "%s/docs/%s", NATDIR, LANGC); struct stat st; if (stat(dir, &st)) snprintf(dir, sizeof dir, "%s/docs/ko", NATDIR);
    int root = -1;
    for (int i = 0; ORDER[i]; i++) {
        char *p = xmalloc(strlen(dir) + strlen(ORDER[i]) + 2); sprintf(p, "%s/%s", dir, ORDER[i]); if (access(p, R_OK)) { free(p); continue; }
        if (NTN + 2 > TNCAP) { TNCAP = TNCAP ? TNCAP * 2 : 128; TN = xrealloc(TN, sizeof(TNode) * TNCAP); }
        if (root < 0) { root = NTN; TN[NTN++] = (TNode){ strdup("내장 설명서"), NULL, 0, 1, PROJDIR == NULL, 1 }; }
        TN[NTN++] = (TNode){ strdup(ORDER[i]), p, 1, 0, 0, 1 };
    }
    plDocsTree(&root);   /* 플러그인 설명서 (doc) */
}
#include "jbdev_plug.c"   /* 플러그인 (4단계) */
static void mouseDown(XButtonEvent *e, int *dragging, int *clicks, Time *lastClick, size_t *lastClickPos) {
    if (MENUON >= 0) {   /* 열린 메뉴: 줄 = 명령 · 밖 = 닫기 (메뉴 단어를 다시 누르면 닫기만) */
        int k = menuItemAt(e->x, e->y); int was = MENUON, arg0 = 0, id0 = hitAt(e->x, e->y, &arg0);
        if (k >= 0) { if (!MI[k].off) { int c = MI[k].cmd; menuClose(); cmdRun_(c); } return; }
        menuClose(); if (id0 == HB_MENU && (arg0 == was || (arg0 == 4 && was == 6))) return; if (id0 == HB_SET && was == 3) return; if (id0 == HB_TMORE && was == 4) return;
    }
    if (INON) { int w = US(520), x = EX + (EW - w) / 2, y = EY + US(40); if (x < US(10)) x = US(10); if (!(e->x >= x && e->x < x + w && e->y >= y && e->y < y + US(96))) inClose(); return; }
    int arg = 0, id = hitAt(e->x, e->y, &arg), b = e->button;
    if (WELCOME) {
        if (b != 1) return;
        switch (id) { case HB_WTAB: WTAB = arg; paintAll(); return; case HB_WNEW: cmdRun_(C_NEWPROJ); return; case HB_WOPEN: cmdRun_(C_OPENDIR); return;
            case HB_WREC: { char d[4096]; snprintf(d, sizeof d, "%s", RECENT[arg]); projSwitch(d); return; } case HB_SET: menuOpen(3, US(10), H - US(70) - US(300)); return; }
        return;
    }
    if (id == HB_NONE) { if (cvMouse(b == 4 || b == 5 ? JDH_IN_WHEEL : JDH_IN_DOWN, e->x, e->y, b, e->state)) return; KFOCUS = 0; }   /* 플러그인 창 (cv*) */
    else if (b == 1 && plHit(id, arg)) return;
    if (b == 4 || b == 5) {   /* 휠: 마우스가 있는 칸 */
        int d = b == 4 ? -3 : 3;
        if (PW_ && e->x >= STW && e->x < STW + PW_ && e->y >= TBH && e->y < RT_) { TREETOP += d; paintTree(); return; }
        if (LOGV && e->y >= RT_ && e->y < H - SBH) { int nr = logH() / US(18), top = LOGTOP < 0 ? NLOG - nr : LOGTOP; top += d; if (top >= NLOG - nr) top = -1; else if (top < 0) top = 0; LOGTOP = top; paintLog(); return; }
        TOP += d; if (TOP > B.nl - 1) TOP = B.nl - 1; if (TOP < 0) TOP = 0; redrawAll(); return;
    }
    if (b == 2 && id == HB_TAB) { closeDoc(arg); return; }
    if (b != 1) return;
    switch (id) {
    case HB_RUN: runStart(0); return;
    case HB_CHECK: runStart(1); return;
    case HB_STOP: runStop(); return;
    case HB_STRIP_PROJ: if (LEFTSEL >= 0) { LEFTSEL = -1; EXPL = 1; } else EXPL = !EXPL; paintAll(); return;
    case HB_STRIP_LOG: case HB_LOGHIDE: LOGV = !LOGV; paintAll(); return;
    case HB_LOGCLR: for (int i = 0; i < NLOG; i++) free(LOGL[i].s); NLOG = 0; LOGTOP = -1; paintLog(); return;
    case HB_TAB: if (arg != CURD) { docOut(); docIn(arg); paintAll(); title(); } return;
    case HB_TABX: closeDoc(arg); return;
    case HB_TREE: { TNode *t = &TN[arg]; TREESEL = arg; if (t->dir) { t->open = !t->open; paintTree(); } else openDocRO(t->path, t->doc); return; }
    case HB_MENU: { int x = US(6); static const char *M[] = { "파일", "편집", "보기", "설정", "플러그인" }; for (int k = 0; k < arg; k++) x += textW(FT_UI, M[k]) + US(22); menuOpen(arg == 4 ? 6 : arg, x, TBH - US(2)); return; }
    case HB_SET: menuOpen(3, W - US(260), TBH - US(2)); return;
    case HB_TMORE: menuOpen(4, STW + PW_ - US(230), TBH + US(32)); return;
    case HB_TFILE: cmdRun_(C_NEWFILE); return; case HB_TDIR: cmdRun_(C_NEWDIR); return;
    case HB_TREN: if (TREESEL < 0 && PATH) for (int k = 0; k < NTN; k++) if (TN[k].path && !strcmp(TN[k].path, PATH)) TREESEL = k; cmdRun_(C_RENAME); return;
    case HB_TDEL: if (TREESEL < 0 && PATH) for (int k = 0; k < NTN; k++) if (TN[k].path && !strcmp(TN[k].path, PATH)) TREESEL = k; if (TREESEL >= 0 && !TN[TREESEL].doc) { inOpen(C_DELETE, "휴지통으로 보내겠습니까? (Enter = 지우기)", TN[TREESEL].name); } return;
    case HB_SHELL: shellOpen(); return;
    case HB_DEBUG: runStartD(0, 1); return;
    case HB_DCONT: dbgGo("run"); return; case HB_DOVER: dbgGo("over"); return; case HB_DINTO: dbgGo("into"); return; case HB_DOUT: dbgGo("out"); return;
    case HB_PROJ: { int x = US(6); static const char *M[] = { "파일", "편집", "보기", "설정", "플러그인" }; for (int k = 0; k < (plHasCmds() ? 5 : 4); k++) x += textW(FT_UI, M[k]) + US(22); menuOpen(5, x + US(10), TBH - US(2)); return; }
    }
    if (ACON) {   /* 자동완성 목록: 줄을 누르면 넣음 · 밖을 누르면 닫음 */
        if (e->x >= ACX && e->x < ACX + AC_W && e->y >= ACY && e->y < ACY + ACH) { int r = (e->y - ACY - US(2)) / AC_RH; if (ACTOP + r < NACSH) { ACSEL = ACTOP + r; acAccept(); } return; }
        acClose();
    }
    if (e->x >= EX && e->x < EX + gutW() && e->y >= EY && e->y < EY + EH && CURD >= 0) { int l = TOP + (e->y - EY) / LH; if (l < B.nl) bpToggle(l + 1); return; }   /* 줄 번호 칸 = 중단점 */
    if (e->x >= EX && e->y >= EY && e->y < EY + EH && CURD >= 0) {   /* 누르기 = 커서 · Shift = 고르기 늘림 · 두 번 = 낱말 · 세 번 = 줄 */
        size_t p = posAtXY(e->x, e->y); Time t = e->time;
        *clicks = t - *lastClick < 400 && p == *lastClickPos ? *clicks % 3 + 1 : 1; *lastClick = t; *lastClickPos = p;
        if (*clicks == 2) { SEL = wordLeft(nextChar(p)); if (SEL > p) SEL = p; CUR = wordRight(p); ensureVisible(); redrawAll(); }
        else if (*clicks == 3) { int l = lineOf(p); SEL = B.ls[l]; CUR = l + 1 < B.nl ? B.ls[l + 1] : blen(); redrawAll(); }
        else moveTo(p, 0, (e->state & ShiftMask) != 0);
        *dragging = 1;
    }
}
static void hoverAt(int x, int y) {
    if (MENUON >= 0) { int k = menuItemAt(x, y); if (k != MENUHOV) { MENUHOV = k; menuPaint(); } return; }
    int arg = 0, id = hitAt(x, y, &arg); if (id == HOVER && arg == HOVERARG) return;
    int old = HOVER; HOVER = id; HOVERARG = arg;
    int area[2] = { old, id };
    if (WELCOME) { paintAll(); return; }
    for (int k = 0; k < 2; k++) { int a = area[k]; if (a >= HB_MENU && a <= HB_SET) paintToolbar(); else if (a == HB_TAB || a == HB_TABX) paintTabs(); else if (a == HB_TREE) paintTree(); else if (a >= HB_DCONT && a <= HB_DOUT) paintLog(); else if (a >= HB_CVSTRIP) plHover(a); }
}
/* 입력 처리 (X11 · Wayland 공용) */
static int MDRAG, MCLK; static Time MLAST; static size_t MLASTPOS = (size_t)-1;
static void evButtonPress(XButtonEvent *e) { mouseDown(e, &MDRAG, &MCLK, &MLAST, &MLASTPOS); }
static void evButtonRelease(XButtonEvent *e) { MDRAG = 0; cvMouse(JDH_IN_UP, e->x, e->y, (int)e->button, e->state); }
static void evLeave(void) { hoverAt(-1, -1); }
static void evMotion(int x, int y, unsigned state) {
    if (MDRAG && MCLK == 1) {
        int my = y; if (my < EY) { if (TOP > 0) TOP--; my = EY; } else if (my >= EY + rows() * LH) { if (TOP + rows() < B.nl) TOP++; my = EY + rows() * LH - 1; }
        size_t p = posAtXY(x, my); if (p != CUR) { if (SEL == (size_t)-1) SEL = CUR; CUR = p; redrawAll(); }
    } else { cvMouse(JDH_IN_MOVE, x, y, 0, state); hoverAt(x, y); }
}
static void evFocus(int in) {
    if (!in) { if (xic) XUnsetICFocus(xic); return; }
    if (xic) XSetICFocus(xic);
    static double lastF; double nw = nowMs(); if (nw - lastF > 1500) { lastF = nw; plFire(JDH_EV_FOCUS, ""); }   /* 돌아옴 (1.5초에 한 번까지) */
}
static void evKey(KeySym ks, unsigned state, char *buf, int n) {
    if (INON) { inKeyCtl(ks, state, buf, n); return; }
    if (MENUON >= 0) { if (ks == XK_Escape) menuClose(); return; }
    if (plKeyHit(ks, state) || cvKey(ks, state, buf, n)) return;   /* 플러그인 단축키 · 플러그인 창 */
    if (CURD >= 0 || (state & ControlMask) || ks == XK_F7 || ks == XK_F5 || ks == XK_F8 || ks == XK_F10 || ks == XK_F11) key(ks, state, buf, n);
}
#include "wl.inc"
int main(int argc, char **argv) {
    double t0 = nowMs();
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--safe") || !strcmp(argv[i], "--no-plugins")) { NOPLUG = 1; for (int j = i; j < argc - 1; j++) argv[j] = argv[j + 1]; argc--; i--; }   /* 안전 모드 (jdh safe) */
    setlocale(LC_ALL, ""); XSetLocaleModifiers(""); THEME_ = themeLoad(); themeApply(THEME_);
    int self = argc > 1 && !strcmp(argv[1], "--selftest"); const char *arg = argc > 1 + self ? argv[1 + self] : NULL;
    runnerFind(argv[0]); natFind(); signal(SIGPIPE, SIG_IGN);
    { char self[3800]; ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); if (n > 0) { self[n] = 0; char *sl = strrchr(self, '/'); if (sl) { *sl = 0; snprintf(JDHBIN, sizeof JDHBIN, "%s/jdh", self); } } if (!JDHBIN[0] || access(JDHBIN, X_OK)) { if (system("command -v jdh >/dev/null 2>&1") == 0) snprintf(JDHBIN, sizeof JDHBIN, "jdh"); else JDHBIN[0] = 0; } }
    if (SETAS >= 0) AUTOSAVE = SETAS;
    { static const char *LC[5] = { "ko", "en", "ja", "zh-CN", "zh-TW" }; for (int k = 0; k < 5; k++) if (!strcmp(SETLANG, LC[k])) LANGC = LC[k]; const char *lg = getenv("JDH_LANG"); if (lg && *lg) LANGC = lg; }
    THEME = THEME_;
    if (wlInit()) { WL = 1; win = 1; }   /* Wayland 바로 (JBDEV_X11=1 이면 X11) */
    else {
    dpy = XOpenDisplay(NULL); if (!dpy) { fputs("화면에 연결하지 못했습니다 (WAYLAND_DISPLAY · DISPLAY)\n", stderr); return 1; }
    int scr = DefaultScreen(dpy); vis = DefaultVisual(dpy, scr); depth = DefaultDepth(dpy, scr);
    if (depth != 24 && depth != 32) { fputs("24 · 32 비트 화면만 됩니다\n", stderr); return 1; }
    }
    uiScaleDetect(); LOGH = US(LOGH); WLBTNW = US(WLBTNW);
    fontsLoad(); if (SETZOOM >= 60 && SETZOOM <= 300 && SETZOOM != 100) { ZOOM = SETZOOM; FONT_PX = US(14) * ZOOM / 100; slotSet(FT_CODE, &fMono, FONT_PX); LH = US(22) * ZOOM / 100; ASC = (LH - FS[FT_CODE].h) / 2 + FS[FT_CODE].asc; int adv, lsb; stbtt_GetCodepointHMetrics(&fMono.info, 'M', &adv, &lsb); CW = (int)(adv * FS[FT_CODE].sc + 0.5f); }
    W = US(1280); H = US(800);
    if (!WL) {
    XSetWindowAttributes wa = { 0 }; wa.background_pixel = TH.bg; wa.bit_gravity = NorthWestGravity;
    win = XCreateWindow(dpy, RootWindow(dpy, DefaultScreen(dpy)), 0, 0, (unsigned)W, (unsigned)H, 0, depth, InputOutput, vis, CWBackPixel | CWBitGravity, &wa);
    aDelete = XInternAtom(dpy, "WM_DELETE_WINDOW", False); aNetName = XInternAtom(dpy, "_NET_WM_NAME", False); aUtf8 = XInternAtom(dpy, "UTF8_STRING", False);
    XSetWMProtocols(dpy, win, &aDelete, 1);
    XClassHint ch = { "jbdev", "JawBreaker Dev." }; XSetClassHint(dpy, win, &ch);
    gc = XCreateGC(dpy, win, 0, NULL);
    long mask = ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask | Button1MotionMask | PointerMotionMask | LeaveWindowMask | StructureNotifyMask | FocusChangeMask;
    aClip = XInternAtom(dpy, "CLIPBOARD", False); aTargets = XInternAtom(dpy, "TARGETS", False); aJbClip = XInternAtom(dpy, "JBDEV_CLIP", False); aIncr = XInternAtom(dpy, "INCR", False);
    xim = XOpenIM(dpy, NULL, NULL, NULL);
    if (xim) { xic = XCreateIC(xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, win, XNFocusWindow, win, NULL); if (xic) { long im = 0; XGetICValues(xic, XNFilterEvents, &im, NULL); mask |= im; } }
    XSelectInput(dpy, win, mask);
    }
    if (arg) { projOpen(arg); recentAdd(PROJDIR); char *m = findMain(arg); struct stat st; if (m && stat(m, &st) == 0) openDoc(m); else bload(""); free(m); }
    else { WELCOME = 1; bload(""); }   /* 프로젝트 없이 열면 시작 창 (Windows 와 같음) */
    fbMake(W, H); title();
    PLSELF = self; plLoadAllL(); if (PROJDIR && !WELCOME) plFire(JDH_EV_PROJECT, PROJDIR);   /* 플러그인 (4단계) */
    if (!WL) XMapWindow(dpy, win);
    logf_("[jbdev] 리눅스판 · 프로젝트 %s · 실행기 %s", PROJDIR ? PROJDIR : "(없음)", RUNNER);
    double tFirst = 0; int fd = WL ? wlFd() : ConnectionNumber(dpy); int running = 1;
    if (self) {   /* 자가 시험: 첫 그림 · 글 넣기 · 지우기 · 스크롤의 시간과 메모리 */
        if (WL) while (!WLREADY && wdRoundtrip(WD) >= 0) {}
        paintAll(); flush(); XSYNC(); tFirst = nowMs() - t0;
        printf("[time] 시작 → 첫 화면 %.1f ms (%s · 공유 메모리 %s)\n", tFirst, WL ? "Wayland" : "X11", WL || useShm ? "씀" : "안 씀");
        printf("[plug] loaded=%d\n", NLPLOAD);   /* 불러온 플러그인 수 (CI) */
        const char *shot = getenv("JBDEV_SHOT");   /* 첫 화면을 PPM 그림으로 (눈으로 확인용) */
        if (shot) { FILE *sf = fopen(shot, "wb"); if (sf) { fprintf(sf, "P6\n%d %d\n255\n", W, H); for (int q = 0; q < W * H; q++) { unsigned char px[3] = { (unsigned char)(fb[q] >> 16), (unsigned char)(fb[q] >> 8), (unsigned char)fb[q] }; fwrite(px, 1, 3, sf); } fclose(sf); } }
        memReport("첫 화면");
        double a = nowMs(); const char *s = "var int call 점수 = 0; // 한글 시험\n"; for (int k = 0; k < 200; k++) { typeText(s, strlen(s)); flush(); } XSYNC();
        printf("[time] 줄 넣기 200 번: 한 번에 %.3f ms\n", (nowMs() - a) / 200);
        a = nowMs(); for (int k = 0; k < 500; k++) { typeText("x", 1); flush(); } XSYNC(); printf("[time] 글자 하나 넣기: 한 번에 %.3f ms\n", (nowMs() - a) / 500);
        a = nowMs(); for (int k = 0; k < 500; k++) { key(XK_BackSpace, 0, NULL, 0); flush(); } XSYNC(); printf("[time] 글자 하나 지우기: 한 번에 %.3f ms\n", (nowMs() - a) / 500);
        a = nowMs(); for (int k = 0; k < 100; k++) { key(k < 50 ? XK_Page_Down : XK_Page_Up, 0, NULL, 0); flush(); } XSYNC(); printf("[time] 한 화면 넘기기: 한 번에 %.3f ms\n", (nowMs() - a) / 100);
        a = nowMs(); for (int k = 0; k < 50; k++) { paintAll(); flush(); } XSYNC(); printf("[time] 창 전체 다시 그리기: 한 번에 %.3f ms\n", (nowMs() - a) / 50);
        {   /* 글자 파일이면 무엇이든 열림 · 저장해도 줄 끝 · 머리표 그대로 · 글자가 아닌 것은 열지 않음 */
            const struct { const char *nm, *b; int n, open; } F[] = { {"note.log2", "a\r\nb\r\n", 6, 1}, {"noext", "k = 1\n", 6, 1}, {"bom.conf", "\xEF\xBB\xBFx\ny", 6, 1}, {"old.nfo", "\xE9 old\r\n", 7, 1}, {"bin.dat", "\x01\0\x02\0", 4, 0} };
            char dir[] = "/tmp/jbdev-textXXXXXX"; int ok = mkdtemp(dir) != NULL;
            for (int q = 0; q < 5 && ok; q++) {
                char fp[80]; snprintf(fp, sizeof fp, "%s/%s", dir, F[q].nm); FILE *f = fopen(fp, "wb"); if (!f) { ok = 0; break; } fwrite(F[q].b, 1, (size_t)F[q].n, f); fclose(f);
                int nd = NDOC; openDoc(fp); int op = NDOC > nd; if (op != F[q].open) { ok = 0; printf("[text] %s open=%d\n", F[q].nm, op); }
                if (op) { bsave(); char r[64]; f = fopen(fp, "rb"); size_t m = f ? fread(r, 1, sizeof r, f) : 0; if (f) fclose(f); if (m != (size_t)F[q].n || memcmp(r, F[q].b, m)) { ok = 0; printf("[text] %s save n=%zu\n", F[q].nm, m); } closeDoc(CURD); }
                unlink(fp);
            }
            rmdir(dir); printf("[text] anytext ok=%d\n", ok);
        }
        printf("[info] 줄 %d · 글자 그림 캐시 %d 개 · 트리 %d 개 · 칸 %d px · 줄 높이 %d px\n", B.nl, GCN, NTN, CW, LH);
        {   /* .jwst 자동 들여쓰기: 글쇠를 그대로 침 (이름만 잠깐 .jwst 로 · 저장하지 않음) */
            char *op = PATH; PATH = "st.jwst"; const char *K[] = { "data{\n#a{w:a;}#b{l:en/{w:<{)x/n:1}}}", "typeSet{word = w;}data{{l:en/{{w:We}{w:ate;}}}}", "data{// {\n{w:a;x:b}\nq;", getenv("JBDEV_TYPE") };
            for (int q = 0; q < 4 && K[q]; q++) { CUR = blen(); SEL = 0; if (hasSel()) delSel(); CUR = 0; SEL = (size_t)-1; for (const char *k = K[q]; *k; k++) { char c1[2] = { *k, 0 }; if (*k == '\n') key(XK_Return, 0, NULL, 0); else key(0, 0, c1, 1); }
                printf("[jwst] "); for (size_t i = 0; i < blen(); i++) putchar(bat(i) == '\n' ? '|' : bat(i)); if (!q) { undoRedo(0); printf(" · undo %zu", blen()); } putchar('\n'); }
            PATH = op; }
        memReport("시험 끝");
        return 0;
    }
    while (running) {
        if (WL) { wdDispatchPending(WD); if (WLQUIT) running = 0; }
        else while (XPending(dpy)) {
            XEvent ev; XNextEvent(dpy, &ev);
            if (XFilterEvent(&ev, None)) continue;
            switch (ev.type) {
            case Expose: damage(ev.xexpose.x, ev.xexpose.y, ev.xexpose.width, ev.xexpose.height); break;
            case ConfigureNotify: if (ev.xconfigure.width != W || ev.xconfigure.height != H) { fbMake(ev.xconfigure.width, ev.xconfigure.height); paintAll(); } break;
            case ClientMessage: if ((Atom)ev.xclient.data.l[0] == aDelete) running = 0; break;
            case FocusIn: if (ev.xfocus.mode == NotifyNormal) evFocus(1); else if (xic) XSetICFocus(xic); break;
            case FocusOut: evFocus(0); break;
            case ButtonPress: evButtonPress(&ev.xbutton); break;
            case ButtonRelease: evButtonRelease(&ev.xbutton); break;
            case LeaveNotify: evLeave(); break;
            case MotionNotify:
                while (XCheckTypedWindowEvent(dpy, win, MotionNotify, &ev)) {}   /* 쌓인 움직임은 마지막 것만 */
                evMotion(ev.xmotion.x, ev.xmotion.y, ev.xmotion.state); break;
            case SelectionRequest: clipServe(&ev.xselectionrequest); break;
            case SelectionNotify: clipPasteGot(&ev.xselection); break;
            case SelectionClear: break;
            case KeyPress: {
                char buf[64]; KeySym ks = 0; Status st = 0; int n;
                if (xic) n = Xutf8LookupString(xic, &ev.xkey, buf, sizeof buf - 1, &ks, &st); else n = XLookupString(&ev.xkey, buf, sizeof buf - 1, &ks, NULL);
                if (xic && st == XBufferOverflow) n = 0;
                if (xic && st == XLookupChars) ks = 0;
                if (getenv("JBDEV_KEYLOG")) fprintf(stderr, "[key] ks=%s st=%x n=%d status=%d text=%.*s\n", ks ? XKeysymToString(ks) : "-", ev.xkey.state, n, (int)st, n > 0 ? n : 0, buf);
                evKey(ks, ev.xkey.state, buf, n);
                break; }
            }
        }
        plTick();
        if (!tFirst) { paintAll(); flush(); tFirst = nowMs() - t0; }
        flush();
        /* 잠: 커서 깜박임 (0.53 초) 까지만 · 그 사이에 X 이벤트나 게임 출력이 오면 바로 깸 */
        if (LINTDUE && nowMs() >= LINTDUE && !LINTPID) lintStart();
        autosaveTick();
        if (LINTPID && nowMs() - LINTSTART > 10000) { kill(LINTPID, SIGKILL); lintDone(1); }   /* 10 초 넘으면 버림 */
        double left = blinkAt + 530 - nowMs(); if (LINTDUE && LINTDUE - nowMs() < left) left = LINTDUE - nowMs(); if (ASAT && AUTOSAVE && ASAT - nowMs() < left) left = ASAT - nowMs(); { double tl = plTimerLeft(); if (tl < left) left = tl; } if (WL) { double tl = wlTimerLeft(); if (tl < left) left = tl; } if (left < 0) left = 0;
        fd_set rs; FD_ZERO(&rs); FD_SET(fd, &rs); int mx = fd; if (RUNFD >= 0) { FD_SET(RUNFD, &rs); if (RUNFD > mx) mx = RUNFD; } if (LINTFD >= 0) { FD_SET(LINTFD, &rs); if (LINTFD > mx) mx = LINTFD; } plSpawnFds(&rs, &mx);
        if (plSpawnAny() && left > 50) left = 50;
        struct timeval tv = { (long)(left / 1000), (long)((long)left % 1000) * 1000 };
        if (WL) { while (wdPrepareRead(WD) != 0) wdDispatchPending(WD); flush(); wdFlush(WD); }
        else if (XPending(dpy)) continue;
        int r = select(mx + 1, &rs, NULL, NULL, &tv);
        if (WL) { if (r > 0 && FD_ISSET(fd, &rs)) wdReadEvents(WD); else wdCancelRead(WD); wlTimerRun(); }
        if (r > 0 && RUNFD >= 0 && FD_ISSET(RUNFD, &rs)) runRead();
        if (r > 0 && LINTFD >= 0 && FD_ISSET(LINTFD, &rs)) lintRead();
        plSpawnRead(r > 0 ? &rs : NULL);
        plTimerRun();
        if (r == 0 && CURD >= 0 && !CVDOC && nowMs() - blinkAt >= 529) { BLINK = !BLINK; blinkAt = nowMs(); redrawLines(lineOf(CUR), lineOf(CUR)); }
    }
    plStopAllL();
    if (RUNPID) kill(RUNPID, SIGTERM);
    if (LINTPID) kill(LINTPID, SIGKILL);
    docOut(); for (int i = 0; i < NDOC; i++) if (DOCS[i].mod) fprintf(stderr, "저장하지 않은 바뀐 내용이 있습니다: %s\n", DOCS[i].path);
    return 0;
}
