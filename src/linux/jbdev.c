/* JawBreaker Dev. 리눅스판 — 1단계 뼈대 (docs/design/linux-dev.md)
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
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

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
static void flush(void) {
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
}
static void fill(int x, int y, int w, int h, uint32_t c) {
    int x1 = x + w, y1 = y + h; if (x < 0) x = 0; if (y < 0) y = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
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
typedef struct { const unsigned char *data; size_t size; stbtt_fontinfo info; float scale; int ok; } TFont;
static TFont fMono, fCjk;
static int CW, LH, ASC;   /* 칸 너비 · 줄 높이 · 기준선 */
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
static void fontsLoad(void) {
    static const char *MONO[] = { "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", "/usr/share/fonts/TTF/DejaVuSansMono.ttf", "/usr/share/fonts/dejavu/DejaVuSansMono.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf", "/usr/share/fonts/liberation-mono/LiberationMono-Regular.ttf", "/usr/share/fonts/truetype/ubuntu/UbuntuMono-R.ttf", NULL };
    static const char *CJK[] = { "/usr/share/fonts/truetype/nanum/NanumGothicCoding.ttf", "/usr/share/fonts/truetype/nanum/NanumGothic.ttf",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc", "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/unfonts-core/UnDotum.ttf", "/usr/share/fonts/opentype/unifont/unifont.otf", NULL };
    for (int i = 0; MONO[i] && !fMono.ok; i++) fontOpen(&fMono, MONO[i], 0);
    for (int i = 0; CJK[i] && !fCjk.ok; i++) fontOpen(&fCjk, CJK[i], 1);
    if (!fMono.ok && fCjk.ok) fMono = fCjk;
    if (!fMono.ok) { fputs("글꼴을 찾지 못했습니다 (DejaVu Sans Mono · 나눔고딕 · Noto CJK 중 하나를 깔아 주십시오)\n", stderr); exit(1); }
    fMono.scale = stbtt_ScaleForPixelHeight(&fMono.info, (float)FONT_PX);
    if (fCjk.ok) fCjk.scale = stbtt_ScaleForPixelHeight(&fCjk.info, (float)FONT_PX);
    int a, d, g, adv, lsb; stbtt_GetFontVMetrics(&fMono.info, &a, &d, &g);
    LH = 22; ASC = (LH - (int)((a - d) * fMono.scale + 0.5f)) / 2 + (int)(a * fMono.scale + 0.5f);   /* 글자를 22 px 줄 가운데에 */
    stbtt_GetCodepointHMetrics(&fMono.info, 'M', &adv, &lsb); CW = (int)(adv * fMono.scale + 0.5f); if (CW < 1) CW = 1;
}
static int wide(uint32_t c) {   /* 한 칸 · 두 칸 (한글 · 한자 · 가나 · 전각) */
    return (c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0xA4CF) || (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) || (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x1F300 && c <= 0x1FAFF);
}
typedef struct { uint32_t cp; int w, h, xo, yo; unsigned char *px; } Glyph;
static Glyph *GC_; static int GCN, GCCAP;   /* 열린 주소 해시 (cp + 1 = 쓴 칸) */
static Glyph *glyph(uint32_t cp) {
    if (GCN * 2 >= GCCAP) {
        int nc = GCCAP ? GCCAP * 2 : 512; Glyph *n = calloc((size_t)nc, sizeof(Glyph)); if (!n) exit(1);
        for (int i = 0; i < GCCAP; i++) if (GC_[i].cp) { uint32_t h = (GC_[i].cp * 2654435761u) & (nc - 1); while (n[h].cp) h = (h + 1) & (nc - 1); n[h] = GC_[i]; }
        free(GC_); GC_ = n; GCCAP = nc;
    }
    uint32_t key = cp + 1, h = (key * 2654435761u) & (GCCAP - 1);
    while (GC_[h].cp) { if (GC_[h].cp == key) return &GC_[h]; h = (h + 1) & (GCCAP - 1); }
    TFont *f = &fMono; if (!stbtt_FindGlyphIndex(&fMono.info, (int)cp) && fCjk.ok && stbtt_FindGlyphIndex(&fCjk.info, (int)cp)) f = &fCjk;
    Glyph *g = &GC_[h]; g->cp = key; GCN++;
    g->px = stbtt_GetCodepointBitmap(&f->info, 0, f->scale, (int)cp, &g->w, &g->h, &g->xo, &g->yo);
    return g;
}
static void drawGlyph(int x, int y, uint32_t cp, uint32_t col, int cells, int clipX1, int style) {   /* style: 1 = 굵게 (한 번 더 · 1 px 옆) · 2 = 기울임 (위로 갈수록 오른쪽) */
    Glyph *g = glyph(cp); if (!g->px) return;
    int ox = cells == 1 ? x + g->xo : x + (cells * CW - g->w) / 2, oy = y + ASC + g->yo, passes = style == 1 ? 2 : 1;
    for (int ps = 0; ps < passes; ps++)
        for (int j = 0; j < g->h; j++) {
            int yy = oy + j; if (yy < 0 || yy >= H) continue;
            int sh = style == 2 ? (ASC - (yy - y)) / 4 : 0;
            uint32_t *row = fb + (size_t)yy * W; const unsigned char *src = g->px + (size_t)j * g->w;
            for (int i = 0; i < g->w; i++) { int xx = ox + i + ps + sh; if (xx < 0 || xx >= W || xx >= clipX1 || !src[i]) continue; row[xx] = src[i] == 255 ? col : mix(row[xx], col, src[i]); }
        }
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
typedef struct { char *b; size_t gs, ge, cap; size_t *ls; int nl, capl; int dirtyL; } Buf;
static Buf B; static char *PATH; static int MODIFIED;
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
    gapNeed(n); gapTo(p); memcpy(B.b + B.gs, s, n); B.gs += n; MODIFIED = 1;
    if (memchr(s, '\n', n)) { linesRebuild(); return; }
    int l = lineOf(p); for (int i = l + 1; i < B.nl; i++) B.ls[i] += n;   /* 줄이 그대로면 뒤 줄 머리만 밈 */
}
static void bdelete(size_t p, size_t n) {
    if (p + n > blen()) { n = blen() - p; }
    if (!n) return;
    int nlIn = 0; for (size_t i = p; i < p + n; i++) if (bat(i) == '\n') { nlIn = 1; break; }
    gapTo(p); B.ge += n; MODIFIED = 1;
    if (nlIn) { linesRebuild(); return; }
    int l = lineOf(p); for (int i = l + 1; i < B.nl; i++) B.ls[i] -= n;
}
static void bload(const char *path) {
    FILE *f = fopen(path, "rb"); size_t n = 0; char *d = NULL;
    if (f) { fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET); if (sz > 0) { d = xmalloc((size_t)sz); n = fread(d, 1, (size_t)sz, f); } fclose(f); }
    size_t skip = n >= 3 && (unsigned char)d[0] == 0xEF && (unsigned char)d[1] == 0xBB && (unsigned char)d[2] == 0xBF ? 3 : 0;   /* BOM */
    B.cap = n - skip + 65536; B.b = xmalloc(B.cap); memcpy(B.b, d ? d + skip : "", n - skip); B.gs = n - skip; B.ge = B.cap; free(d);
    linesRebuild(); MODIFIED = 0;
}
static int bsave(void) {
    if (!PATH) return 0;
    char *tmp = xmalloc(strlen(PATH) + 8); sprintf(tmp, "%s.tmp~", PATH);
    FILE *f = fopen(tmp, "wb"); if (!f) { free(tmp); return 0; }
    int ok = fwrite(B.b, 1, B.gs, f) == B.gs && fwrite(B.b + B.ge, 1, B.cap - B.ge, f) == B.cap - B.ge;
    ok = (fflush(f) == 0) & ok; ok = (fsync(fileno(f)) == 0) & ok; ok = (fclose(f) == 0) & ok;
    if (ok && rename(tmp, PATH) != 0) ok = 0;
    if (!ok) { unlink(tmp); }
    free(tmp);
    if (ok) MODIFIED = 0;
    return ok;
}

/* ================= 코드 칸 ================= */
/* 색 — Windows Dev. (src/jbdev.c) 와 같은 값: 테마 0 기본 (흑백 회색) · 1 다크 · 2 라이트 · 글자 색은 다크 · 라이트 두 벌
 *   bg = 편집기 · panel = 도구 창 · 막대 · panel2 = 칸 · line = 나눔 줄 · dim = 흐린 글자 · accent2 = 고른 줄 */
typedef struct { uint32_t bg, panel, panel2, line, text, dim, accent, deep, accent2; } Theme;
typedef struct { uint32_t mint, red, pink, yellow, violet, blue, orange, ts, com, code; } SynCol;
#define RGB(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
static const Theme TH_DARK = {RGB(14, 14, 16), RGB(22, 23, 26), RGB(36, 37, 41), RGB(14, 14, 16), RGB(214, 216, 221), RGB(118, 122, 130), RGB(200, 202, 208), RGB(62, 64, 70), RGB(48, 50, 55)};
static const Theme TH_LIGHT = {RGB(255, 255, 255), RGB(246, 247, 249), RGB(222, 224, 229), RGB(235, 236, 240), RGB(28, 29, 33), RGB(104, 108, 122), RGB(40, 42, 48), RGB(64, 66, 74), RGB(214, 216, 222)};
static const Theme TH_MONO = {RGB(30, 31, 34), RGB(43, 45, 48), RGB(57, 59, 64), RGB(30, 31, 34), RGB(223, 225, 229), RGB(134, 138, 145), RGB(206, 208, 214), RGB(78, 81, 87), RGB(67, 69, 74)};
static const SynCol SY_DARK = {RGB(77, 226, 180), RGB(255, 107, 107), RGB(255, 93, 143), RGB(255, 209, 102), RGB(182, 156, 255), RGB(108, 182, 255), RGB(255, 166, 107), RGB(93, 88, 121), RGB(111, 106, 138), RGB(233, 230, 245)};
static const SynCol SY_LIGHT = {RGB(10, 135, 100), RGB(214, 40, 40), RGB(208, 36, 100), RGB(168, 104, 0), RGB(104, 64, 214), RGB(20, 110, 200), RGB(196, 96, 20), RGB(150, 150, 168), RGB(128, 128, 150), RGB(28, 29, 33)};
static Theme TH; static SynCol SY;
static void themeApply(int t) { TH = t == 1 ? TH_DARK : t == 2 ? TH_LIGHT : TH_MONO; SY = t == 2 ? SY_LIGHT : SY_DARK; }
static int themeLoad(void) {   /* Windows 의 %APPDATA%\JDH\dev-settings.txt 와 같은 꼴: $XDG_CONFIG_HOME/JDH/dev-settings.txt 의 theme= (JBDEV_THEME 가 먼저) */
    const char *e = getenv("JBDEV_THEME"); if (e && *e) return atoi(e);
    char p[4096]; const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
    if (x && *x) snprintf(p, sizeof p, "%s/JDH/dev-settings.txt", x); else if (h) snprintf(p, sizeof p, "%s/.config/JDH/dev-settings.txt", h); else return 0;
    FILE *f = fopen(p, "r"); if (!f) return 0; char ln[256]; int t = 0;
    while (fgets(ln, sizeof ln, f)) if (!strncmp(ln, "theme=", 6)) { t = atoi(ln + 6); if (t < 0 || t > 2) t = 0; }
    fclose(f); return t;
}
enum { K_TEXT, K_KW, K_TYPE, K_STR, K_NUM, K_COM };   /* Windows 와 같음: 키워드 분홍 (굵게) · 형식 민트 · 문자열 노랑 · 숫자 보라 · 주석 흐린 보라 (기울임) */
static uint32_t kindCol(int k) { return k == K_KW ? SY.pink : k == K_TYPE ? SY.mint : k == K_STR ? SY.yellow : k == K_NUM ? SY.violet : k == K_COM ? SY.com : SY.code; }
static size_t CUR, SEL = (size_t)-1; static int WANTCOL = -1, TOP;
static int hasSelD(void) { return SEL != (size_t)-1 && SEL != CUR; }   /* 커서 (바이트) · 원하는 칸 (위아래로 갈 때) · 맨 위 줄 */
static int BLINK = 1; static double blinkAt;
static int gutW(void) { int d = 1; for (int n = B.nl; n >= 10; n /= 10) d++; if (d < 3) d = 3; return (d + 2) * CW; }
static int rows(void) { return (H - LH) / LH; }   /* 아래 한 줄 = 상태 줄 */
static int isId(int c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0x80; }
static int wordKind(const char *w, size_t n) {
    static const char *KW[] = { "Use", "use", "Lib", "call", "var", "public", "if", "else", "loop", "while", "run", "func", "true", "false", "as", "obj", "cam", "spk", "to", "for", "parent", "id", "Type", NULL };
    static const char *TY[] = { "int", "float", "string", "bit", "matrix", "list", "compound", "data", NULL };
    for (int i = 0; KW[i]; i++) if (strlen(KW[i]) == n && !memcmp(KW[i], w, n)) return K_KW;
    for (int i = 0; TY[i]; i++) if (strlen(TY[i]) == n && !memcmp(TY[i], w, n)) return K_TYPE;
    return K_TEXT;
}
static int inBlockAt(int l) {   /* 이 줄이 블록 주석 안에서 시작하나 (위쪽을 훑음 · 보이는 줄마다 이어 씀) */
    static int cacheL = -1, cacheV; static size_t cacheLen; if (cacheL >= 0 && l == cacheL && cacheLen == blen()) return cacheV;
    int in = 0; size_t e = B.ls[l];
    for (size_t i = 0; i + 1 < e; i++) {
        char c = bat(i);
        if (in) { if (c == '*' && bat(i + 1) == '/') { in = 0; i++; } continue; }
        if (c == '/' && bat(i + 1) == '/') { while (i < e && bat(i) != '\n') i++; continue; }
        if (c == '"') { i++; while (i < e && bat(i) != '"' && bat(i) != '\n') i++; continue; }
        if (c == '/' && bat(i + 1) == '*') { in = 1; i++; }
    }
    cacheL = l; cacheV = in; cacheLen = blen(); return in;
}
static void drawLine(int l, int row, int *blockIn) {   /* Windows 처럼 줄 번호 칸도 편집기 바탕 · 현재 줄은 번호만 밝게 */
    int y = row * LH, gw = gutW(); int curL = lineOf(CUR);
    fill(0, y, W, LH, TH.bg);
    if (l >= B.nl) { damage(0, y, W, LH); return; }
    char num[16]; int nn = snprintf(num, sizeof num, "%d", l + 1);
    for (int i = 0; i < nn; i++) drawGlyph(gw - (nn - i + 1) * CW, y, (uint32_t)num[i], mixT(TH.bg, TH.text, l == curL ? 170 : 80), 1, gw, 0);
    size_t s = B.ls[l], e = lineEnd(l), n = e - s;
    static char *ln; static size_t lcap; if (n + 1 > lcap) { lcap = n + 256; ln = xrealloc(ln, lcap); }
    for (size_t i = 0; i < n; i++) { ln[i] = bat(s + i); }
    ln[n] = 0;
    int x = gw + CW / 2, in = *blockIn; size_t i = 0;
    size_t sa = 0, sb = 0; if (hasSelD()) { sa = SEL < CUR ? SEL : CUR; sb = SEL < CUR ? CUR : SEL; }
    while (i < n && x < W) {
        int k = K_TEXT; size_t j = i;
        if (in) { while (j < n && !(ln[j] == '*' && j + 1 < n && ln[j + 1] == '/')) j++; if (j < n) { j += 2; in = 0; } k = K_COM; }
        else if (ln[i] == '/' && i + 1 < n && ln[i + 1] == '/') { j = n; k = K_COM; }
        else if (ln[i] == '/' && i + 1 < n && ln[i + 1] == '*') { j = i + 2; while (j < n && !(ln[j] == '*' && j + 1 < n && ln[j + 1] == '/')) j++; if (j < n) j += 2; else in = 1; k = K_COM; }
        else if (ln[i] == '"') { j = i + 1; while (j < n && ln[j] != '"') { if (ln[j] == '\\' && j + 1 < n) j++; j++; } if (j < n) j++; k = K_STR; }
        else if (ln[i] >= '0' && ln[i] <= '9') { while (j < n && (isId((unsigned char)ln[j]) || ln[j] == '.')) j++; k = K_NUM; }
        else if (isId((unsigned char)ln[i])) { while (j < n && isId((unsigned char)ln[j])) j++; k = wordKind(ln + i, j - i); }
        else j = i + 1;
        uint32_t col = kindCol(k); int style = k == K_KW ? 1 : k == K_COM ? 2 : 0;
        while (i < j && x < W) {
            size_t at = s + i; uint32_t cp = u8next(ln, n, &i); int cells = cp == '\t' ? 4 : wide(cp) ? 2 : 1;
            if (sa != sb && at >= sa && at < sb) fill(x, y, cells * CW, LH, TH.accent2);   /* 고른 곳 */
            if (cp != ' ' && cp != '\t') drawGlyph(x, y, cp, col, cells, W, style);
            x += cells * CW;
        }
    }
    if (sa != sb && sa <= e && sb > e) fill(x, y, CW / 2, LH, TH.accent2);   /* 줄바꿈까지 골랐음 */
    *blockIn = in;
    damage(0, y, W, LH);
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
    int l = lineOf(CUR), row = l - TOP; if (row < 0 || row >= rows()) return;
    if (!BLINK) return;
    int x = gutW() + CW / 2 + colOf(CUR) * CW, y = row * LH;
    fill(x, y + 3, 2, LH - 6, TH.text); damage(x, y, 2, LH);
}
static void drawStatus(void) {
    int y = rows() * LH; fill(0, y, W, H - y, TH.panel); fill(0, y, W, 1, TH.deep);
    char s[512]; const char *nm = PATH ? strrchr(PATH, '/') : NULL; nm = nm ? nm + 1 : PATH ? PATH : "(새 파일)";
    int n = snprintf(s, sizeof s, " %s%s   줄 %d · 칸 %d   %d줄", nm, MODIFIED ? " ●" : "", lineOf(CUR) + 1, colOf(CUR) + 1, B.nl);
    size_t i = 0; int x = CW / 2; while (i < (size_t)n && x < W) { uint32_t cp = u8next(s, (size_t)n, &i); int c = wide(cp) ? 2 : 1; if (cp != ' ') drawGlyph(x, y + (H - y - LH) / 2, cp, TH.dim, c, W, 0); x += c * CW; }
    damage(0, y, W, H - y);
}
static void redrawAll(void) {
    int in = TOP < B.nl ? inBlockAt(TOP) : 0;
    for (int r = 0; r < rows(); r++) drawLine(TOP + r, r, &in);
    drawCursor(); drawStatus();
}
static void redrawLines(int a, int b) {   /* 줄 a ~ b 만 (주석이 이어지면 끝까지) */
    if (a < TOP) { a = TOP; }
    int in = a < B.nl ? inBlockAt(a) : 0;
    for (int l = a; l < TOP + rows(); l++) { int before = in; (void)before; drawLine(l, l - TOP, &in); if (l >= b && !in) break; }
    drawCursor(); drawStatus();
}
static int ensureVisible(void) {   /* 화면을 옮겼으면 1 */
    int l = lineOf(CUR), r = rows();
    if (l < TOP) { TOP = l; return 1; }
    if (l >= TOP + r) { TOP = l - r + 1; return 1; }
    return 0;
}
static void title(void) {
    char t[600]; const char *nm = PATH ? PATH : "새 파일"; snprintf(t, sizeof t, "%s%s — JawBreaker Dev.", MODIFIED ? "● " : "", nm);
    XChangeProperty(dpy, win, aNetName, aUtf8, 8, PropModeReplace, (unsigned char *)t, (int)strlen(t)); XStoreName(dpy, win, t);
}

/* ================= 입력 · 선택 · 되돌리기 · 클립보드 ================= */
static int hasSel(void) { return SEL != (size_t)-1 && SEL != CUR; }
static size_t selA(void) { return SEL < CUR ? SEL : CUR; }
static size_t selB(void) { return SEL < CUR ? CUR : SEL; }
static char *bcopy_(size_t a, size_t b) { char *t = xmalloc(b - a + 1); for (size_t i = a; i < b; i++) t[i - a] = bat(i); t[b - a] = 0; return t; }
/* 되돌리기: 넣기 · 지우기 기록 (이어 친 글자는 한 묶음) */
typedef struct { int ins; size_t pos, n; char *t; size_t curBefore, curAfter; int group; } Undo;
static Undo *UN; static int NUN, UNPOS, UNCAP, UNGROUP; static double lastTypeAt;
static void unPush(int ins, size_t pos, const char *t, size_t n, size_t cb, size_t ca) {
    for (int i = UNPOS; i < NUN; i++) free(UN[i].t);   /* 다시 하기 기록은 버림 */
    NUN = UNPOS; if (NUN == UNCAP) { UNCAP = UNCAP ? UNCAP * 2 : 256; UN = xrealloc(UN, sizeof(Undo) * UNCAP); }
    Undo *u = &UN[NUN++]; u->ins = ins; u->pos = pos; u->n = n; u->t = xmalloc(n + 1); memcpy(u->t, t, n); u->curBefore = cb; u->curAfter = ca; u->group = UNGROUP; UNPOS = NUN;
}
static void edIns(size_t p, const char *t, size_t n, size_t cb) { binsert(p, t, n); unPush(1, p, t, n, cb, p + n); }
static void edDel(size_t p, size_t n, size_t cb) { char *t = bcopy_(p, p + n); bdelete(p, n); unPush(0, p, t, n, cb, p); free(t); }
static void redrawEdit(int wasMod) { BLINK = 1; blinkAt = nowMs(); ensureVisible(); redrawAll(); if (wasMod != MODIFIED) title(); }
static void delSel(void) { if (!hasSel()) { SEL = (size_t)-1; return; } size_t a = selA(), b = selB(); edDel(a, b - a, CUR); CUR = a; SEL = (size_t)-1; }
static void typeText(const char *s, size_t n) {
    int wm = MODIFIED, nl0 = B.nl, l = lineOf(CUR), had = hasSel();
    double t = nowMs(); int word = n == 1 && s[0] != '\n' && s[0] != ' ';
    if (had || !word || t - lastTypeAt > 1000 || NUN == 0 || !UN[NUN - 1].ins || UN[NUN - 1].pos + UN[NUN - 1].n != CUR) UNGROUP++;   /* 글자를 이어 치면 한 번에 되돌림 */
    lastTypeAt = t;
    delSel(); edIns(CUR, s, n, CUR); CUR += n; WANTCOL = -1;
    if (had || B.nl != nl0 || ensureVisible()) redrawEdit(wm); else { BLINK = 1; blinkAt = nowMs(); redrawLines(l, l); if (wm != MODIFIED) title(); }
}
static void undoRedo(int redo) {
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
static void clipOwn(char *t, size_t n) { free(CLIPTXT); CLIPTXT = t; CLIPN = n; XSetSelectionOwner(dpy, aClip, win, CurrentTime); }
static void clipServe(XSelectionRequestEvent *r) {
    XSelectionEvent e = { .type = SelectionNotify, .display = r->display, .requestor = r->requestor, .selection = r->selection, .target = r->target, .property = None, .time = r->time };
    Atom prop = r->property ? r->property : r->target;
    if (r->target == aTargets) { Atom t[3] = { aTargets, aUtf8, XA_STRING }; XChangeProperty(dpy, r->requestor, prop, XA_ATOM, 32, PropModeReplace, (unsigned char *)t, 3); e.property = prop; }
    else if ((r->target == aUtf8 || r->target == XA_STRING) && CLIPTXT) { XChangeProperty(dpy, r->requestor, prop, r->target, 8, PropModeReplace, (unsigned char *)CLIPTXT, (int)CLIPN); e.property = prop; }
    XSendEvent(dpy, r->requestor, False, 0, (XEvent *)&e);
}
static void clipPasteAsk(void) {
    if (XGetSelectionOwner(dpy, aClip) == win) { if (CLIPTXT) typeText(CLIPTXT, CLIPN); return; }
    XConvertSelection(dpy, aClip, aUtf8, aJbClip, win, CurrentTime);   /* 답은 SelectionNotify 로 */
}
static void clipPasteGot(XSelectionEvent *e) {
    if (e->property == None) return;
    Atom ty; int fmt; unsigned long n, after; unsigned char *d = NULL;
    if (XGetWindowProperty(dpy, win, e->property, 0, 16 << 20, True, AnyPropertyType, &ty, &fmt, &n, &after, &d) == Success && d) {
        if (ty != aIncr && fmt == 8 && n) {   /* \r\n → \n */
            char *t = xmalloc(n); size_t o = 0; for (unsigned long i = 0; i < n; i++) { if (d[i] == '\r') { if (i + 1 < n && d[i + 1] == '\n') continue; t[o++] = '\n'; } else t[o++] = (char)d[i]; }
            UNGROUP++; typeText(t, o); UNGROUP++; free(t);
        }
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
    int ctrl = st & ControlMask, shift = st & ShiftMask, l = lineOf(CUR);
    if (ctrl) switch (ks) {
        case XK_s: case XK_S: { int wm = MODIFIED; if (!bsave()) fprintf(stderr, "저장하지 못했습니다: %s (%s)\n", PATH ? PATH : "", strerror(errno)); drawStatus(); if (wm != MODIFIED) title(); return; }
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
        char ind[256]; int n = 0; ind[n++] = '\n'; size_t s0 = B.ls[l];
        while (n < 200 && s0 + (size_t)n - 1 < lineEnd(l) && (bat(s0 + n - 1) == ' ' || bat(s0 + n - 1) == '\t')) { ind[n] = bat(s0 + n - 1); n++; }
        if (CUR > 0 && bat(CUR - 1) == '{') for (int q = 0; q < 4; q++) ind[n++] = ' ';
        typeText(ind, (size_t)n); return; }
    case XK_Tab: case XK_ISO_Left_Tab: typeText("    ", 4); return;
    }
    if (ctrl || tn <= 0) return;
    if ((unsigned char)txt[0] < 0x20 || txt[0] == 0x7f) return;
    typeText(txt, (size_t)tn);
}
static size_t posAtXY(int px, int py) {
    int row = py / LH, l = TOP + row; if (l >= B.nl) l = B.nl - 1; if (l < 0) l = 0;
    int col = (px - gutW() - CW / 2 + CW / 2) / CW; if (col < 0) col = 0;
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
int main(int argc, char **argv) {
    double t0 = nowMs();
    setlocale(LC_ALL, ""); XSetLocaleModifiers(""); themeApply(themeLoad());
    int self = argc > 1 && !strcmp(argv[1], "--selftest"); const char *arg = argc > 1 + self ? argv[1 + self] : NULL;
    PATH = findMain(arg); bload(PATH ? PATH : "");
    dpy = XOpenDisplay(NULL); if (!dpy) { fputs("X 화면에 연결하지 못했습니다 (DISPLAY)\n", stderr); return 1; }
    int scr = DefaultScreen(dpy); vis = DefaultVisual(dpy, scr); depth = DefaultDepth(dpy, scr);
    if (depth != 24 && depth != 32) { fputs("24 · 32 비트 화면만 됩니다\n", stderr); return 1; }
    fontsLoad();
    XSetWindowAttributes wa = { 0 }; wa.background_pixel = TH.bg; wa.bit_gravity = NorthWestGravity;
    win = XCreateWindow(dpy, RootWindow(dpy, scr), 0, 0, (unsigned)W, (unsigned)H, 0, depth, InputOutput, vis, CWBackPixel | CWBitGravity, &wa);
    aDelete = XInternAtom(dpy, "WM_DELETE_WINDOW", False); aNetName = XInternAtom(dpy, "_NET_WM_NAME", False); aUtf8 = XInternAtom(dpy, "UTF8_STRING", False);
    XSetWMProtocols(dpy, win, &aDelete, 1);
    XClassHint ch = { "jbdev", "JawBreaker Dev." }; XSetClassHint(dpy, win, &ch);
    gc = XCreateGC(dpy, win, 0, NULL);
    long mask = ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask | Button1MotionMask | StructureNotifyMask | FocusChangeMask;
    aClip = XInternAtom(dpy, "CLIPBOARD", False); aTargets = XInternAtom(dpy, "TARGETS", False); aJbClip = XInternAtom(dpy, "JBDEV_CLIP", False); aIncr = XInternAtom(dpy, "INCR", False);
    xim = XOpenIM(dpy, NULL, NULL, NULL);
    if (xim) { xic = XCreateIC(xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, win, XNFocusWindow, win, NULL); if (xic) { long im = 0; XGetICValues(xic, XNFilterEvents, &im, NULL); mask |= im; } }
    XSelectInput(dpy, win, mask);
    fbMake(W, H); title(); XMapWindow(dpy, win);
    double tFirst = 0; int fd = ConnectionNumber(dpy); int running = 1, dragging = 0, clicks = 0; Time lastClick = 0; size_t lastClickPos = (size_t)-1;
    if (self) {   /* 자가 시험: 첫 그림 · 글 넣기 · 지우기 · 스크롤의 시간과 메모리 */
        redrawAll(); flush(); XSync(dpy, False); tFirst = nowMs() - t0;
        printf("[time] 시작 → 첫 화면 %.1f ms (공유 메모리 %s)\n", tFirst, useShm ? "씀" : "안 씀");
        const char *shot = getenv("JBDEV_SHOT");   /* 첫 화면을 PPM 그림으로 (눈으로 확인용) */
        if (shot) { FILE *sf = fopen(shot, "wb"); if (sf) { fprintf(sf, "P6\n%d %d\n255\n", W, H); for (int q = 0; q < W * H; q++) { unsigned char px[3] = { (unsigned char)(fb[q] >> 16), (unsigned char)(fb[q] >> 8), (unsigned char)fb[q] }; fwrite(px, 1, 3, sf); } fclose(sf); } }
        memReport("첫 화면");
        double a = nowMs(); const char *s = "var int call 점수 = 0; // 한글 시험\n"; for (int k = 0; k < 200; k++) { typeText(s, strlen(s)); flush(); } XSync(dpy, False);
        printf("[time] 줄 넣기 200 번: 한 번에 %.3f ms\n", (nowMs() - a) / 200);
        a = nowMs(); for (int k = 0; k < 500; k++) { typeText("x", 1); flush(); } XSync(dpy, False); printf("[time] 글자 하나 넣기: 한 번에 %.3f ms\n", (nowMs() - a) / 500);
        a = nowMs(); for (int k = 0; k < 500; k++) { key(XK_BackSpace, 0, NULL, 0); flush(); } XSync(dpy, False); printf("[time] 글자 하나 지우기: 한 번에 %.3f ms\n", (nowMs() - a) / 500);
        a = nowMs(); for (int k = 0; k < 100; k++) { key(k < 50 ? XK_Page_Down : XK_Page_Up, 0, NULL, 0); flush(); } XSync(dpy, False); printf("[time] 한 화면 넘기기: 한 번에 %.3f ms\n", (nowMs() - a) / 100);
        printf("[info] 줄 %d · 글자 그림 캐시 %d 개 · 칸 %d px · 줄 높이 %d px\n", B.nl, GCN, CW, LH);
        memReport("시험 끝");
        return 0;
    }
    while (running) {
        while (XPending(dpy)) {
            XEvent ev; XNextEvent(dpy, &ev);
            if (XFilterEvent(&ev, None)) continue;
            switch (ev.type) {
            case Expose: damage(ev.xexpose.x, ev.xexpose.y, ev.xexpose.width, ev.xexpose.height); break;
            case ConfigureNotify: if (ev.xconfigure.width != W || ev.xconfigure.height != H) { fbMake(ev.xconfigure.width, ev.xconfigure.height); redrawAll(); } break;
            case ClientMessage: if ((Atom)ev.xclient.data.l[0] == aDelete) running = 0; break;
            case FocusIn: if (xic) XSetICFocus(xic); break;
            case FocusOut: if (xic) XUnsetICFocus(xic); break;
            case ButtonPress: {
                int b = ev.xbutton.button;
                if (b == 4 || b == 5) { TOP += b == 4 ? -3 : 3; if (TOP > B.nl - 1) TOP = B.nl - 1; if (TOP < 0) TOP = 0; redrawAll(); break; }
                if (b == 1 && ev.xbutton.y < rows() * LH) {   /* 누르기 = 커서 · Shift = 고르기 늘림 · 두 번 = 낱말 · 세 번 = 줄 */
                    size_t p = posAtXY(ev.xbutton.x, ev.xbutton.y); Time t = ev.xbutton.time;
                    clicks = t - lastClick < 400 && p == lastClickPos ? clicks % 3 + 1 : 1; lastClick = t; lastClickPos = p;
                    if (clicks == 2) { SEL = wordLeft(nextChar(p)); if (SEL > p) SEL = p; CUR = wordRight(p); ensureVisible(); redrawAll(); }
                    else if (clicks == 3) { int l = lineOf(p); SEL = B.ls[l]; CUR = l + 1 < B.nl ? B.ls[l + 1] : blen(); redrawAll(); }
                    else moveTo(p, 0, (ev.xbutton.state & ShiftMask) != 0);
                    dragging = 1;
                }
                break; }
            case ButtonRelease: dragging = 0; break;
            case MotionNotify: if (dragging && clicks == 1) {
                    while (XCheckTypedWindowEvent(dpy, win, MotionNotify, &ev)) {}   /* 쌓인 움직임은 마지막 것만 */
                    int my = ev.xmotion.y; if (my < 0) { if (TOP > 0) TOP--; my = 0; } else if (my >= rows() * LH) { if (TOP + rows() < B.nl) TOP++; my = rows() * LH - 1; }
                    size_t p = posAtXY(ev.xmotion.x, my); if (p != CUR) { if (SEL == (size_t)-1) SEL = CUR; CUR = p; redrawAll(); }
                }
                break;
            case SelectionRequest: clipServe(&ev.xselectionrequest); break;
            case SelectionNotify: clipPasteGot(&ev.xselection); break;
            case SelectionClear: break;
            case KeyPress: {
                char buf[64]; KeySym ks = 0; Status s = 0; int n;
                if (xic) n = Xutf8LookupString(xic, &ev.xkey, buf, sizeof buf - 1, &ks, &s); else n = XLookupString(&ev.xkey, buf, sizeof buf - 1, &ks, NULL);
                if (xic && s == XBufferOverflow) n = 0;
                if (xic && s == XLookupChars) ks = 0;
                if (getenv("JBDEV_KEYLOG")) fprintf(stderr, "[key] ks=%s st=%x n=%d status=%d text=%.*s\n", ks ? XKeysymToString(ks) : "-", ev.xkey.state, n, (int)s, n > 0 ? n : 0, buf);
                key(ks, ev.xkey.state, buf, n); break; }
            }
        }
        if (!tFirst) { redrawAll(); flush(); tFirst = nowMs() - t0; }
        flush();
        /* 잠: 커서 깜박임 (0.53 초) 까지만 · 그 사이에 이벤트가 오면 바로 깸 */
        double left = blinkAt + 530 - nowMs(); if (left < 0) left = 0;
        fd_set rs; FD_ZERO(&rs); FD_SET(fd, &rs); struct timeval tv = { (long)(left / 1000), (long)((long)left % 1000) * 1000 };
        if (!XPending(dpy) && select(fd + 1, &rs, NULL, NULL, &tv) == 0) { BLINK = !BLINK; blinkAt = nowMs(); redrawLines(lineOf(CUR), lineOf(CUR)); }
    }
    if (MODIFIED) fprintf(stderr, "저장하지 않은 바뀐 내용이 있습니다: %s\n", PATH ? PATH : "");
    return 0;
}
