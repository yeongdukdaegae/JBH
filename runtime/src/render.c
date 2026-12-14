#if defined(__linux__) || defined(_WIN32)
#include <malloc.h>
#endif
/* 화면 (SDL2) — 편집기 disUI 의 paint · textImg · texDraw · glowO 와 같은 모양으로 그림 · 입력 (키 · 마우스 · 터치)
 *   좌표: 화면 가운데 (0, 0) · 위쪽 + · 1 단위 = 화면의 논리 픽셀 (dis.setResol(n) 이면 짧은 쪽이 n 단위)
 */
#define _GNU_SOURCE
#include "rt.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#elif !defined(JB_WASM)
#include <sys/wait.h>
#endif
#include "stb_image.h"
#include "stb_truetype.h"
#include "stb_image_write.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define D2R (M_PI / 180.0)
extern const unsigned char *proj_bytes(const char *path, size_t *len);

/* ---------- 이미지 ---------- */
struct TLC;
struct Img { const char *path; unsigned char *px; int w, h; int loaded, failed; SDL_Texture *tex, *sil, *up; const unsigned char *src; size_t srcLen; int owned; struct TLC *tlc; SDL_Texture *lod[4]; };   /* tlc = 타일맵 레이어 (픽셀은 조각마다 따로 · 아래) */
static int imgLoad(Img *im) {
    if (im->tlc) return 0;   /* 타일맵 레이어는 한 장의 픽셀이 없음 (tlDraw 가 조각으로 그림) */
    if (im->loaded) return !im->failed;
    im->loaded = 1;
    if (!im->px) {
        int n; im->px = stbi_load_from_memory(im->src, (int)im->srcLen, &im->w, &im->h, &n, 4);
        if (!im->px) { im->failed = 1; return 0; }
    }
    return 1;
}
Img *rd_image(const char *path, int *w, int *h, int *failed) {
    Img *im = jb_calloc(sizeof(Img)); im->path = path;
    size_t len; const unsigned char *b = proj_bytes(path, &len);
    if (!b) { *failed = 1; return im; }
    im->src = b; im->srcLen = len;
    int n;
    if (!stbi_info_from_memory(b, (int)len, &im->w, &im->h, &n)) { im->failed = 1; im->loaded = 1; *failed = 1; return im; }
    *w = im->w; *h = im->h; *failed = 0;
    return im;
}

/* ---------- 글꼴 ---------- */
typedef struct { stbtt_fontinfo info; unsigned char *data; int ok; int synthBold; int web; } Font;   /* web: wasm 판의 기본 글꼴 (브라우저 글꼴 · 글자 모양은 JS 가 그림) */
/* 글꼴 함수 — EXE 는 stb_truetype 그대로 · wasm 판의 기본 글꼴 (web) 은 JS (jbwg.glyph_m · glyph) 로: 1000 단위 = 글꼴 크기 (em) */
#ifdef JB_WASM
__attribute__((import_module("jbwg"), import_name("glyph_m"))) void jbwg_glyph_m(int cp, float *out6);   /* 앞으로 · 잉크 x0 y0 x1 y1 (위쪽 +) · 잉크 있음 */
__attribute__((import_module("jbwg"), import_name("glyph"))) unsigned char *jbwg_glyph(int cp, double px, double fx, int *out4);   /* 알파 · w h xo yo */
typedef struct { int cp; float m[6]; } GM;
static GM GMC[4096];
static const float *webM(int cp) {
    unsigned h = (unsigned)cp * 2654435761u >> 20;
    for (int i = 0; i < 4096; i++) { GM *g = &GMC[(h + i) & 4095]; if (g->cp == cp + 1) return g->m; if (!g->cp) { g->cp = cp + 1; jbwg_glyph_m(cp, g->m); return g->m; } }
    static float z[6]; jbwg_glyph_m(cp, z); return z;
}
#define WEBF(f) ((f)->web)
#else
#define WEBF(f) 0
static const float *webM(int cp) { (void)cp; static float z[6]; return z; }
static unsigned char *jbwg_glyph(int cp, double px, double fx, int *o) { (void)cp; (void)px; (void)fx; (void)o; return NULL; }
#endif
static int fFind(Font *f, int cp) { return WEBF(f) ? 1 : stbtt_FindGlyphIndex(&f->info, cp); }
static int fKern(Font *f, int a, int b) { return WEBF(f) ? 0 : stbtt_GetCodepointKernAdvance(&f->info, a, b); }
static void fHM(Font *f, int cp, int *adv, int *lsb) { if (WEBF(f)) { const float *m = webM(cp); *adv = (int)(m[0] + 0.5f); *lsb = (int)m[1]; } else stbtt_GetCodepointHMetrics(&f->info, cp, adv, lsb); }
static int fBox(Font *f, int cp, int *x0, int *y0, int *x1, int *y1) {
    if (WEBF(f)) { const float *m = webM(cp); if (!m[5]) return 0; *x0 = (int)floorf(m[1]); *y0 = (int)floorf(m[2]); *x1 = (int)ceilf(m[3]); *y1 = (int)ceilf(m[4]); return 1; }
    return stbtt_GetCodepointBox(&f->info, cp, x0, y0, x1, y1);
}
static unsigned char *fBitmap(Font *f, float sc, float fx, int cp, int *w, int *h, int *xo, int *yo) {
    if (WEBF(f)) { int o[4] = {0}; unsigned char *b = jbwg_glyph(cp, sc * 1000.0, fx, o); *w = o[0]; *h = o[1]; *xo = o[2]; *yo = o[3]; return b; }
    return stbtt_GetCodepointBitmapSubpixel(&f->info, sc, sc, fx, 0, cp, w, h, xo, yo);
}
static Font userF, defF; static int defTried; static char userKey[512];
static int fontFromBytes(Font *f, const unsigned char *b, size_t len, int idx, int own) {
    (void)len;
    unsigned char *d = own ? (unsigned char *)b : jb_alloc(len); if (!own) memcpy(d, b, len);
    int off = stbtt_GetFontOffsetForIndex(d, idx);
    if (off < 0 || !stbtt_InitFont(&f->info, d, off)) return 0;
    f->data = d; f->ok = 1; return 1;
}
static unsigned char *readFile(const char *p, size_t *len) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = jb_alloc(n + 1); *len = fread(b, 1, n, f); fclose(f); return b;
}
/* ttc 안에서 한글(가)을 가진 글꼴 (Noto CJK 는 KR 을 고름) */
static int ttcPickKR(unsigned char *d) {
    int n = stbtt_GetNumberOfFonts(d); int best = 0;
    for (int i = 0; i < n && i < 16; i++) {
        stbtt_fontinfo fi; int off = stbtt_GetFontOffsetForIndex(d, i); if (off < 0 || !stbtt_InitFont(&fi, d, off)) continue;
        int len; const char *nm = stbtt_GetFontNameString(&fi, &len, STBTT_PLATFORM_ID_MICROSOFT, STBTT_MS_EID_UNICODE_BMP, STBTT_MS_LANG_ENGLISH, 1);
        if (nm) { char b[256] = ""; int k = 0; for (int q = 1; q < len && k < 255; q += 2) b[k++] = nm[q]; b[k] = 0; if (strstr(b, " KR") || strstr(b, "Korean")) return i; }
        if (stbtt_FindGlyphIndex(&fi, 0xAC00) && !best) best = i;
    }
    return best;
}
#if defined(__linux__) && !defined(JB_WASM)
#include <dlfcn.h>
/* fontconfig (dlopen · 없으면 건너뜀): 이 PC 에 깔린 한글 글꼴 (굵게) — 배포판마다 다른 경로 대신 */
static int fcKorean(char *out, size_t cap, int *idx) {
    void *h = dlopen("libfontconfig.so.1", RTLD_LAZY | RTLD_LOCAL); if (!h) return 0;
    void *(*init)(void) = (void *(*)(void))dlsym(h, "FcInitLoadConfigAndFonts");
    void *(*pcreate)(void) = (void *(*)(void))dlsym(h, "FcPatternCreate");
    int (*addS)(void *, const char *, const unsigned char *) = (int (*)(void *, const char *, const unsigned char *))dlsym(h, "FcPatternAddString");
    int (*addI)(void *, const char *, int) = (int (*)(void *, const char *, int))dlsym(h, "FcPatternAddInteger");
    int (*subst)(void *, void *, int) = (int (*)(void *, void *, int))dlsym(h, "FcConfigSubstitute");
    void (*defsub)(void *) = (void (*)(void *))dlsym(h, "FcDefaultSubstitute");
    void *(*match)(void *, void *, int *) = (void *(*)(void *, void *, int *))dlsym(h, "FcFontMatch");
    int (*getS)(void *, const char *, int, unsigned char **) = (int (*)(void *, const char *, int, unsigned char **))dlsym(h, "FcPatternGetString");
    int (*getI)(void *, const char *, int, int *) = (int (*)(void *, const char *, int, int *))dlsym(h, "FcPatternGetInteger");
    void (*pdestroy)(void *) = (void (*)(void *))dlsym(h, "FcPatternDestroy");
    int ok = 0;
    if (init && pcreate && addS && addI && subst && defsub && match && getS && getI && pdestroy) {
        void *cfg = init(), *p = cfg ? pcreate() : NULL;
        if (p) {
            addS(p, "family", (const unsigned char *)"sans-serif"); addS(p, "lang", (const unsigned char *)"ko"); addI(p, "weight", 200);   /* FC_WEIGHT_BOLD */
            subst(cfg, p, 0); defsub(p);   /* FcMatchPattern */
            int res = 0; void *m = match(cfg, p, &res); unsigned char *file = NULL;
            if (m && getS(m, "file", 0, &file) == 0 && file) { snprintf(out, cap, "%s", (const char *)file); *idx = 0; getI(m, "index", 0, idx); ok = 1; }
            if (m) pdestroy(m);
            pdestroy(p);
        }
    }
    dlclose(h); return ok;
}
#endif
static void loadDefault(void) {
    if (defTried) return; defTried = 1;
#ifdef JB_WASM
    defF.ok = 1; defF.web = 1; return;   /* 브라우저 글꼴 (웹 판과 같은 600 굵기 · system-ui … Noto Sans KR) */
#endif
    const char *envp = getenv("JB_FONT");
    char exe[1024]; snprintf(exe, sizeof exe, "%s/fonts/default.ttf", JB_EXE_DIR);
    const char *cands[] = {envp, exe,
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc", "/usr/share/fonts/noto-cjk/NotoSansCJK-Bold.ttc", "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Bold.ttc",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/truetype/nanum/NanumGothicBold.ttf", "/usr/share/fonts/truetype/nanum/NanumGothic.ttf",
        "/System/Library/Fonts/AppleSDGothicNeo.ttc", "/Library/Fonts/AppleGothic.ttf", "C:/Windows/Fonts/malgunbd.ttf", "C:/Windows/Fonts/malgun.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", NULL};
    int nc = (int)(sizeof cands / sizeof *cands);
    for (int i = 0; i < nc; i++) {
#if defined(__linux__) && !defined(JB_WASM)
        if (i == nc - 2) {   /* 알려진 한글 글꼴이 없으면 DejaVu (한글 없음) 전에 fontconfig 가 고른 글꼴 — 한글 글자가 실제로 있을 때만 */
            char fp[1024]; int fi = 0;
            if (fcKorean(fp, sizeof fp, &fi)) { size_t len; unsigned char *b = readFile(fp, &len);
                if (b) { stbtt_fontinfo t; int off = stbtt_GetFontOffsetForIndex(b, fi);
                    if (off >= 0 && stbtt_InitFont(&t, b, off) && stbtt_FindGlyphIndex(&t, 0xAC00) && fontFromBytes(&defF, b, len, fi, 1)) return;
                    free(b); } }
        }
#endif
        if (!cands[i]) continue;
        size_t len; unsigned char *b = readFile(cands[i], &len); if (!b) continue;
        int idx = stbtt_GetNumberOfFonts(b) > 1 ? ttcPickKR(b) : 0;
        if (fontFromBytes(&defF, b, len, idx, 1)) return;
        free(b);
    }
    fprintf(stderr, "⚠ 기본 글꼴을 찾지 못했습니다 — 글자는 dis.setFont 로 정한 글꼴로만 그립니다 (JB_FONT=경로.ttf 로 정할 수 있음)\n");
}
static int weightOf(Font *f) {
    unsigned int os2 = 0; const unsigned char *d = f->info.data; int nt = (d[f->info.fontstart + 4] << 8) | d[f->info.fontstart + 5];
    for (int i = 0; i < nt; i++) { const unsigned char *e = d + f->info.fontstart + 12 + 16 * i; if (!memcmp(e, "OS/2", 4)) os2 = (e[8] << 24) | (e[9] << 16) | (e[10] << 8) | e[11]; }
    if (!os2) return 400;
    return (d[os2 + 4] << 8) | d[os2 + 5];
}
int rd_set_font(const char *path) {
    if (!strcmp(userKey, path)) return 1;
    size_t len; const unsigned char *b = proj_bytes(path, &len); if (!b) return 0;
    Font f; memset(&f, 0, sizeof f);
    if (!fontFromBytes(&f, b, len, 0, 0)) return 0;
    f.synthBold = weightOf(&f) < 600;
    userF = f; snprintf(userKey, sizeof userKey, "%s", path);
    extern void rd_font_changed(void); rd_font_changed();
    return 1;
}
static Font *fontFor(int cp) {
    loadDefault();
    if (userF.ok && fFind(&userF, cp)) return &userF;
    if (defF.ok && fFind(&defF, cp)) return &defF;
    return userF.ok ? &userF : defF.ok ? &defF : NULL;
}
static int u8next(const char **s) {
    const unsigned char *p = (const unsigned char *)*s; int c = *p;
    if (c < 0x80) { (*s)++; return c; }
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1; c &= 0x3F >> n;
    for (int i = 1; i <= n && p[i]; i++) c = (c << 6) | (p[i] & 0x3F);
    *s += n + 1; return c;
}
/* 한 줄의 폭 · 잉크 범위 (px 크기 = CSS font-size px) */
typedef struct { double width, inkL, inkR, asc, desc; } LineM;
static double emScale(Font *f, double px) { return WEBF(f) ? px / 1000.0 : stbtt_ScaleForMappingEmToPixels(&f->info, (float)px); }
static double boldExtra(Font *f, double px) {   /* 가짜 굵게 (Chrome · FreeType): 굵기 = 글꼴 크기 / 24 */
    if (!f->synthBold) return 0;
    return px / 24;
}
static LineM lineMeasure(const char *t, double px) {
    LineM m = {0, 1e9, -1e9, 0, 0}; double x = 0; int prev = 0; Font *pf = NULL;
    for (const char *s = t; *s;) {
        int cp = u8next(&s); Font *f = fontFor(cp); if (!f) continue;
        double sc = emScale(f, px);
        if (pf == f && prev) x += fKern(f, prev, cp) * sc;
        int adv, lsb; fHM(f, cp, &adv, &lsb);
        int x0, y0, x1, y1;
        if (fBox(f, cp, &x0, &y0, &x1, &y1)) {
            double eb = boldExtra(f, px) / 2;
            m.inkL = fmin(m.inkL, x + x0 * sc - eb); m.inkR = fmax(m.inkR, x + x1 * sc + eb);
            m.asc = fmax(m.asc, y1 * sc + eb); m.desc = fmax(m.desc, -y0 * sc + eb);
        }
        x += adv * sc; prev = cp; pf = f;
    }
    m.width = x; if (m.inkL > m.inkR) { m.inkL = 0; m.inkR = 0; }
    return m;
}
typedef struct { double k, asc, desc; } FK;
static FK fkCache; static int fkOk;
void rd_font_changed(void) { fkOk = 0; }
static FK fontK(void) {
    if (fkOk) return fkCache;
    LineM a = lineMeasure("H가", 100), d = lineMeasure("gjpy", 100);
    double asc = a.asc ? a.asc : 72, desc = d.desc ? d.desc : 20, h = fmax(1, asc + desc);
    fkCache.k = h / 100; fkCache.asc = asc / h; fkCache.desc = desc / h; fkOk = 1;
    return fkCache;
}
double rd_measure(const char *t, double size) { FK k = fontK(); return lineMeasure(t, size / k.k).width; }

/* 글자 그림: RGBA (위에서 아래) — 편집기 textImg 와 같은 크기 · 자리 */
typedef struct { float x0, y0, x1, y1; char *url; } LinkR;   /* 링크 [[…]] 의 누를 자리 (글자 그림 픽셀 · 위에서 아래) */
typedef struct { SDL_Texture *tex; int W, H; double w, h; char *key; LinkR *lk; int nlk; } TextImg;
static void dilate(float *m, int W, int H, double r) {
    if (r <= 0) return;
    int R = (int)ceil(r); float *o = jb_alloc(sizeof(float) * W * H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float best = 0;
        for (int dy = -R; dy <= R; dy++) { int yy = y + dy; if (yy < 0 || yy >= H) continue;
            for (int dx = -R; dx <= R; dx++) { int xx = x + dx; if (xx < 0 || xx >= W) continue;
                double d = sqrt((double)dx * dx + (double)dy * dy); if (d > r + 0.5) continue;
                float v = m[yy * W + xx]; if (d > r - 0.5) v *= (float)(r + 0.5 - d);
                if (v > best) best = v; } }
        o[y * W + x] = best;
    }
    memcpy(m, o, sizeof(float) * W * H); free(o);
}
/* 링크 [[주소|색]] (lex.c 의 "\x1d주소\x1f#rrggbb\x1e"): 줄의 보이는 글자 + 바이트마다 색 · 링크 번호 — 편집기 textImg 의 링크 조각과 같음 */
typedef struct { unsigned *bc; int *bl; char **url; int nurl; unsigned *cb; LinkR *out; int nout, cap; double hp; } LineLk;
static char *linkLine(const char *t, LineLk *L) {
    size_t n = strlen(t); char *o = jb_alloc(n + 1); size_t k = 0;
    L->bc = jb_calloc(sizeof(unsigned) * (n + 1)); L->bl = jb_alloc(sizeof(int) * (n + 1)); L->url = NULL; L->nurl = 0;
    for (size_t i = 0; i <= n; i++) L->bl[i] = -1;
    for (const char *p = t; *p;) {
        const char *a = strchr(p, 0x1d), *b = a ? strchr(a, 0x1f) : NULL, *e = b ? strchr(b, 0x1e) : NULL;
        if (!e) { size_t l = strlen(p); memcpy(o + k, p, l); k += l; break; }
        memcpy(o + k, p, (size_t)(a - p)); k += (size_t)(a - p);
        /* 밑줄만 (0.9.1): 첫 글자가 \x1c 이면 주소 없음 (누를 수 없음) · 색 칸이 비면 글자 색 그대로 — 입력 줄의 조합 중 글자 등 */
        int uo = a[1] == 0x1c; const char *ts = a + 1 + uo;
        unsigned c = uo ? 0 : 0xffd166; if (e - b == 8) c = (unsigned)strtoul(b + 2, NULL, 16);
        size_t un = (size_t)(b - ts);
        L->url = jb_realloc(L->url, sizeof(char *) * (L->nurl + 1)); L->url[L->nurl] = uo ? NULL : jb_link_href(ts, un);
        for (size_t q = 0; q < un; q++) { L->bc[k + q] = c ? (c | 0x1000000u) : 0; L->bl[k + q] = L->nurl; }
        L->nurl++;
        memcpy(o + k, ts, un); k += un; p = e + 1;
    }
    o[k] = 0; return o;
}
static void drawLineMask(float *m, int W, int H, const char *t, double px, double cx, double baseline, LineLk *L) {
    LineM lm = lineMeasure(t, px);
    double x = cx - lm.width / 2; int prev = 0; Font *pf = NULL;
    int cur = -1; double lx0 = 0, lx1 = 0; unsigned lc = 0;
#define LK_END() do { if (L && cur >= 0) { \
        int y0 = (int)floor(baseline + L->hp * 0.1), th = (int)fmax(1, ceil(L->hp * 0.07)); \
        for (int yy = y0; yy < y0 + th; yy++) for (int xx = (int)floor(lx0); xx < (int)ceil(lx1); xx++) if (xx >= 0 && yy >= 0 && xx < W && yy < H) { m[yy * W + xx] = 1; L->cb[yy * W + xx] = lc; } \
        if (L->url[cur]) { if (L->nout == L->cap) { L->cap = L->cap ? L->cap * 2 : 4; L->out = jb_realloc(L->out, sizeof(LinkR) * L->cap); } \
            LinkR *r_ = &L->out[L->nout++]; r_->x0 = (float)lx0; r_->x1 = (float)lx1; r_->y0 = (float)(baseline - L->hp); r_->y1 = (float)(baseline + L->hp * 0.3); r_->url = jb_strdup(L->url[cur]); } \
        cur = -1; } } while (0)
    for (const char *s = t; *s;) {
        size_t off = (size_t)(s - t); unsigned bc = L ? L->bc[off] : 0;
        if (L && L->bl[off] != cur) { LK_END(); if (L->bl[off] >= 0) { cur = L->bl[off]; lx0 = lx1 = x; lc = bc; } }
        int cp = u8next(&s); Font *f = fontFor(cp); if (!f) continue;
        double sc = emScale(f, px);
        if (pf == f && prev) x += fKern(f, prev, cp) * sc;
        int adv, lsb; fHM(f, cp, &adv, &lsb);
        int bw, bh, xo, yo; float fx = (float)(x - floor(x));
        unsigned char *bm = fBitmap(f, (float)sc, fx, cp, &bw, &bh, &xo, &yo);
        if (bm) {
            int gx = (int)floor(x) + xo, gy = (int)floor(baseline + 0.5) + yo;
            double eb = boldExtra(f, px) / 2;
            if (eb > 0) {   /* 가짜 굵게: 이 글자만 조금 두껍게 */
                int pad = (int)ceil(eb) + 1, W2 = bw + pad * 2, H2 = bh + pad * 2;
                float *g = jb_calloc(sizeof(float) * W2 * H2);
                for (int yy = 0; yy < bh; yy++) for (int xx = 0; xx < bw; xx++) g[(yy + pad) * W2 + xx + pad] = bm[yy * bw + xx] / 255.0f;
                dilate(g, W2, H2, eb);
                for (int yy = 0; yy < H2; yy++) for (int xx = 0; xx < W2; xx++) { int X = gx - pad + xx, Y = gy - pad + yy; if (X < 0 || Y < 0 || X >= W || Y >= H) continue; float v = g[yy * W2 + xx]; float *d = &m[Y * W + X]; *d = *d + v - *d * v; if (bc && v > 0) L->cb[Y * W + X] = bc; }
                free(g);
            } else for (int yy = 0; yy < bh; yy++) for (int xx = 0; xx < bw; xx++) {
                int X = gx + xx, Y = gy + yy; if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
                float v = bm[yy * bw + xx] / 255.0f; float *d = &m[Y * W + X]; *d = *d + v - *d * v;
                if (bc && v > 0) L->cb[Y * W + X] = bc;
            }
            free(bm);   /* stbtt_FreeBitmap 과 같음 (STBTT_free = free) */
        }
        x += adv * sc; prev = cp; pf = f; if (cur >= 0) lx1 = x;
    }
    LK_END();
#undef LK_END
}
static void hexRGB(const char *h, int *r, int *g, int *b) {
    const char *x = h[0] == '#' ? h + 1 : h; char t[7];
    if (strlen(x) == 3) { t[0] = t[1] = x[0]; t[2] = t[3] = x[1]; t[4] = t[5] = x[2]; t[6] = 0; } else snprintf(t, sizeof t, "%s", x);
    long n = strtol(t, NULL, 16); *r = n >> 16 & 255; *g = n >> 8 & 255; *b = n & 255;
}
/* 글자 가림 (mask) 을 만듦 — 크기는 편집기와 같은 W × H */
static float *textMask(const char *text, double sz, int outline, double s, int *pW, int *pH, float **outlineMask, double *bw, double *bh, unsigned **colBuf, LinkR **links, int *nlinks) {
    FK fk = fontK();
    int n = 1; for (const char *p = text; *p; p++) if (*p == '\n') n++;
    double hp = sz * s, px = hp / fk.k, lh = hp * 1.2, ol = outline ? fmax(2, sz / 8) * s : 0;
    double bl = hp * (fk.asc - fk.desc) / 2;
    double hw = 1, ext = hp / 2;
    char **ls = jb_alloc(sizeof(char*) * n); { const char *p = text; for (int i = 0; i < n; i++) { const char *e = strchr(p, '\n'); ls[i] = jb_strndup(p, e ? (size_t)(e - p) : strlen(p)); p = e ? e + 1 : p + strlen(p); } }
    int hasLk = strchr(text, 0x1d) != NULL;
    LineLk *lk = hasLk ? jb_calloc(sizeof(LineLk) * n) : NULL;
    if (hasLk) for (int i = 0; i < n; i++) { char *pl = linkLine(ls[i], &lk[i]); free(ls[i]); ls[i] = pl; lk[i].hp = hp; }
    for (int i = 0; i < n; i++) {
        LineM m = lineMeasure(ls[i], px);
        double abL = m.width / 2 - m.inkL, abR = m.inkR - m.width / 2;
        hw = fmax(hw, fmax(m.width / 2, fmax(abL, abR)));
        ext = fmax(ext, fmax(m.asc - bl, m.desc + bl));
    }
    double padY = ext + ol + 2;
    int W = (int)fmax(1, ceil(hw * 2 + ol * 2 + 4)), H = (int)fmax(1, ceil(lh * (n - 1) + padY * 2));
#define LK_FREE() do { if (lk) { for (int i = 0; i < n; i++) { free(lk[i].bc); free(lk[i].bl); for (int q = 0; q < lk[i].nurl; q++) free(lk[i].url[q]); free(lk[i].url); } free(lk); } } while (0)
    if ((double)W * H > 16e6) { for (int i = 0; i < n; i++) free(ls[i]); free(ls); LK_FREE(); return NULL; }
    float *m = jb_calloc(sizeof(float) * W * H);
    unsigned *cb = hasLk ? jb_calloc(sizeof(unsigned) * W * H) : NULL;
    LinkR *out = NULL; int nout = 0, cap = 0;
    double y0 = H / 2.0 - (n - 1) * lh / 2 + bl;
    for (int i = 0; i < n; i++) {
        if (lk) { lk[i].cb = cb; lk[i].out = out; lk[i].nout = nout; lk[i].cap = cap; }
        drawLineMask(m, W, H, ls[i], px, W / 2.0, y0 + i * lh, lk ? &lk[i] : NULL);
        if (lk) { out = lk[i].out; nout = lk[i].nout; cap = lk[i].cap; }
    }
    LK_FREE();
#undef LK_FREE
    if (colBuf) *colBuf = cb; else free(cb);
    if (links) { *links = out; *nlinks = nout; } else { for (int i = 0; i < nout; i++) free(out[i].url); free(out); }
    if (outlineMask) {
        if (ol > 0) { float *o = jb_alloc(sizeof(float) * W * H); memcpy(o, m, sizeof(float) * W * H); dilate(o, W, H, ol / 2); *outlineMask = o; }
        else *outlineMask = NULL;
    }
    for (int i = 0; i < n; i++) free(ls[i]); free(ls);
    *pW = W; *pH = H; *bw = W / s; *bh = H / s;
    return m;
}

/* ---------- 창 · 그리기 ---------- */
static int RD_VSYNC = 1; static SDL_Window *win; static SDL_Renderer *ren; static int opened, everOpened, sdlInit;
static double lastSize[2];
static char bgNow[8] = "#000";
static int screenScale = 1;
#ifndef JB_WASM
int emu_embedded(void);
#define EMU_EMBED_HINT() emu_embedded()
#endif
static void sdlStart(void) {
    if (sdlInit) return; sdlInit = 1;
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
#ifndef JB_WASM
    if (EMU_EMBED_HINT()) SDL_SetHint("SDL_MOUSE_FOCUS_CLICKTHROUGH", "1");   /* (0.10.0) Emulator 탭에 끼운 창: 창을 활성화하는 첫 클릭도 게임 · 편집이 받음 (Windows SDL 은 기본으로 버림 → 우클릭 오버레이가 안 뜸) */
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) { fprintf(stderr, "화면을 열 수 없습니다: %s\n", SDL_GetError()); _exit(1); }
}
/* 창은 메인 스레드에서만 만들고 그림 (OpenGL 등은 스레드에 묶임) — rd_open 은 표시만 하고 다음 rd_poll 에서 만듦 */
static int GLON; static int glInit(void);   /* (0.9.7) GLManager: 이 창의 3D 를 OpenGL 로 (glInit 이 성공했을 때만) */
static volatile int wantOpen;
int rd_open(void) { if (!opened) { opened = 1; wantOpen = 1; } return 1; }
#ifndef JB_WASM
int emu_embedded(void);
#define EMU_EMBED() emu_embedded()
#define EMU(x) x
#else
#define EMU_EMBED() 0
#define EMU(x)
#endif
static void reallyOpen(void) {
    wantOpen = 0;
    sdlStart();
    Uint32 fl = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (RT_OPT.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) | (RT_OPT.hide || EMU_EMBED() ? SDL_WINDOW_HIDDEN : 0);   /* Emulator 탭에 끼울 창은 숨긴 채 만들어 끼운 뒤 보임 */
    const char *title = P.name && *P.name ? P.name : "Jawbreaker";
#ifndef JB_WASM
    if (P.gl && !getenv("JDH_NO_GL")) {   /* (0.9.7) GLManager: OpenGL 창 (깊이 24 비트) — 3.3 이 안 되면 창 · 그리기를 지우고 원래대로 (오래된 PC 가 느린 GL 1.1 로 2D 까지 그리지 않게) */
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengl"); SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, RT_OPT.winW, RT_OPT.winH, fl | SDL_WINDOW_OPENGL);
        if (!win) rt_sys("GLManager: OpenGL 창을 만들 수 없어 원래 그리기로 그립니다 (%s)", SDL_GetError());
        else if (!(ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (RD_VSYNC ? SDL_RENDERER_PRESENTVSYNC : 0)))) rt_sys("GLManager: OpenGL 그리기를 만들 수 없어 원래 그리기로 그립니다 (%s)", SDL_GetError());
        else GLON = glInit();
        if (!GLON) { if (ren) SDL_DestroyRenderer(ren); if (win) SDL_DestroyWindow(win); ren = NULL; win = NULL; SDL_SetHint(SDL_HINT_RENDER_DRIVER, ""); SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16); }
    }
    if (!win) {
#endif
    win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, RT_OPT.winW, RT_OPT.winH, fl);
    if (!win) { fprintf(stderr, "창을 만들 수 없습니다: %s\n", SDL_GetError()); _exit(1); }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (RD_VSYNC ? SDL_RENDERER_PRESENTVSYNC : 0));
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) { fprintf(stderr, "그리기를 시작할 수 없습니다: %s\n", SDL_GetError()); _exit(1); }
#ifndef JB_WASM
    }
#else
    if (P.gl && !GLON) GLON = glInit();   /* (0.10.1) HTML · APK: glm.setGL() = WebGL2 로 3D (깊이 버퍼 · 밉맵) · WebGL2 가 없으면 원래 그리기 */
#endif
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
#ifndef JB_WASM
    emu_window(win);
#endif
    everOpened = 1;
}
int rd_is_open(void) { return opened; }
static double RD_REFMS;   /* 모니터 한 주기 (ms) · rd_fast_vsync 가 잼 */
double rd_refresh_ms(void) { return rd_fast_vsync() ? RD_REFMS : 0; }   /* (0.10.1) vsync 켠 빠른 모니터면 그 주기 — run.c 가 프레임 간격을 맞춤 */
int rd_fast_vsync(void) {   /* (0.10.1) 진짜 화면 + vsync 켬 + 90 Hz 이상 (사용자: 「90 으로 하향」) — 프레임 사이 쉼을 다음 프레임 차례까지로 줄여도 되는 때 (run.c) · 헤드리스 (dummy) · vsync 끔은 0 */
#ifndef JB_WASM
    static int cache = -1, chk; if (!opened || !ren || !RD_VSYNC) return 0;
    if (cache < 0 || (chk++ % 240) == 0) { const char *dv = SDL_GetCurrentVideoDriver(); SDL_DisplayMode dm; cache = dv && strcmp(dv, "dummy") && strcmp(dv, "offscreen") && win && SDL_GetWindowDisplayMode(win, &dm) == 0 && dm.refresh_rate >= 90; if (cache) RD_REFMS = 1000.0 / dm.refresh_rate; }
    return cache;
#else
    return 0;
#endif
}
void rd_set_bg(const char *hex) { snprintf(bgNow, sizeof bgNow, "%s", hex); }
/* RD_VSYNC 는 위 (창 만들기 전) */ /* (0.10.1) dis/oje.setVsync(bit) — 끄면 화면 주사율에 묶이지 않음 (jaw.setFps 까지) · HTML 은 브라우저가 늘 주사율에 맞춤 */
/* (0.10.1 · 사용자: 「전체 화면 명령」) dis · oje.setFullscreen(bit) — 테두리 없는 전체 화면 (창 모드는 Windows 화면 합성 때문에 165 Hz 에서 157 ~ 162 에 머묾)
 *   창이 아직 없으면 열 때 · HTML = 브라우저 전체 화면 (키 · 누르기 직후에만 브라우저가 허락) */
#ifdef JB_WASM
__attribute__((import_module("jbwg"), import_name("full"))) void jbwg_full(int on);
#endif
static volatile int FS_PEND;   /* 창 바꾸기는 그리는 (주) 스레드에서 — run 스레드에서 바로 부르면 멈춤 (X11 등) */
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
static struct { int on, x, y, w, h; } PGV;
static int pgCvOn(void) { int a, b; return pg_canvas(&a, &b); }   /* (0.10.0a PageJaw) 게임 화면 칸: 그리는 동안 · 마우스 셈은 화면 크기 = 칸 크기 · x y = 창 안 자리 (픽셀) */
static int AAOV[2];   /* oje.setAntiAliasing: 2 배 판에 그리는 동안 화면 크기는 원래대로 */
static void pixSize(int *w, int *h) { if (AAOV[0]) { *w = AAOV[0]; *h = AAOV[1]; return; } if (PGV.on || (PGV.w && pgCvOn())) { *w = PGV.w; *h = PGV.h; return; } if (ren) SDL_GetRendererOutputSize(ren, w, h); else { *w = RT_OPT.winW; *h = RT_OPT.winH; } }
/* 화면 단위 (0.9.1): 기본 = 화면의 논리 픽셀 (모니터 배율 반영 — 웹의 CSS px 와 같은 크기) · dis.setResol(n) = 짧은 쪽이 n 단위 (그 전에는 늘 720) */
static int resol;
void rd_set_resol(int n) { resol = n; }
static double dpiScale(void) {
    static double s = 0; static Uint32 at = 0; static int key[6]; Uint32 now = SDL_GetTicks();
    int k[6] = {0, 0, 0, 0, 0, 0}; k[5] = (win ? 1 : 0) | (ren ? 2 : 0);   /* (0.10.0) 창 · 그리기 크기 · 모니터가 바뀌면 바로 다시 잼 — 예전: 창이 열리기 전 · Emulator 탭에 끼우기 전에 잰 값을 1초 동안 써서 오브젝트 크기가 1초 뒤 갑자기 바뀜 */
    if (win) { k[0] = SDL_GetWindowDisplayIndex(win); SDL_GetWindowSize(win, &k[1], &k[2]); }
    if (ren) SDL_GetRendererOutputSize(ren, &k[3], &k[4]);
    if (s > 0 && now - at < 1000 && !memcmp(k, key, sizeof k)) return s;   /* 그 밖에는 1초마다 다시 잼 (배율 설정을 바꿀 때) */
    memcpy(key, k, sizeof k); at = now; s = 1; float d = 0;
    if (win && SDL_GetDisplayDPI(SDL_GetWindowDisplayIndex(win), &d, NULL, NULL) == 0 && d > 24) s = d / 96.0;
    { int ow, oh, lw, lh; if (ren && win) { SDL_GetRendererOutputSize(ren, &ow, &oh); SDL_GetWindowSize(win, &lw, &lh); if (lw > 0 && ow > lw) s = (double)ow / lw; } }   /* 창 크기와 그리는 크기가 다르면 (고해상도 창) 그 비율 */
    return s;
}
static double unitPx(void) { int w, h; pixSize(&w, &h); double m = w < h ? w : h; if (resol > 0) return m > 0 ? m / resol : 1; return dpiScale(); }
void rd_size(double *w, double *h) {
    if (opened) { int pw, ph; pixSize(&pw, &ph); double u = unitPx(); lastSize[0] = floor(pw / u + 0.5); lastSize[1] = floor(ph / u + 0.5); }
    *w = lastSize[0]; *h = lastSize[1];
}
void rd_screen_scale(int on) { screenScale = on; }

/* 그리기 변환 */
static double TX_d, TX_z, TX_cx, TX_cy, TX_CX, TX_CY;
static inline void w2s(double x, double y, float *ox, float *oy) { *ox = (float)(TX_CX + (x - TX_cx) * TX_z * TX_d); *oy = (float)(TX_CY - (y - TX_cy) * TX_z * TX_d); }
static void setView(int ui, DrawList *dl) {
    int w, h; pixSize(&w, &h); TX_d = unitPx(); TX_CX = w / 2.0; TX_CY = h / 2.0;
    if (ui || !dl->hasCam) { TX_z = 1; TX_cx = 0; TX_cy = 0; } else { TX_z = dl->camZ; TX_cx = dl->camX; TX_cy = dl->camY; }
}
static SDL_Color col(const char *hex, double a) { int r, g, b; hexRGB(hex, &r, &g, &b); SDL_Color c = {(Uint8)r, (Uint8)g, (Uint8)b, (Uint8)fmax(0, fmin(255, floor(a * 255 + 0.5)))}; return c; }
static void fillPoly(const double (*pts)[2], int n, SDL_Color c) {   /* 볼록 · 오목 모두 — 부채꼴 삼각형 (편집기는 짝홀 규칙) */
    if (n < 3) return;
    SDL_Vertex *v = jb_alloc(sizeof(SDL_Vertex) * n); int *idx = jb_alloc(sizeof(int) * 3 * (n - 2));
    for (int i = 0; i < n; i++) { w2s(pts[i][0], pts[i][1], &v[i].position.x, &v[i].position.y); v[i].color = c; v[i].tex_coord.x = v[i].tex_coord.y = 0; }
    for (int i = 0; i < n - 2; i++) { idx[i * 3] = 0; idx[i * 3 + 1] = i + 1; idx[i * 3 + 2] = i + 2; }
    SDL_RenderGeometry(ren, NULL, v, n, idx, 3 * (n - 2));
    free(v); free(idx);
}
static void rotPt(double px, double py, double rot, double x, double y, double *ox, double *oy) { double c = cos(rot), s = sin(rot), dx = x - px, dy = y - py; *ox = px + dx * c - dy * s; *oy = py + dx * s + dy * c; }
static void fillRectW(double px, double py, double sw, double sh, double rot, SDL_Color c) {
    if (!rot) {
        float x0, y0, x1, y1; w2s(px - sw / 2, py + sh / 2, &x0, &y0); w2s(px + sw / 2, py - sh / 2, &x1, &y1);
        SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a); SDL_FRect r = {x0, y0, x1 - x0, y1 - y0}; SDL_RenderFillRectF(ren, &r); return;
    }
    double p[4][2]; double cs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    for (int i = 0; i < 4; i++) rotPt(px, py, rot, px + cs[i][0] * sw / 2, py + cs[i][1] * sh / 2, &p[i][0], &p[i][1]);
    fillPoly((const double (*)[2])p, 4, c);
}
static void fillEllipse(double px, double py, double sw, double sh, double rot, SDL_Color c) {
    int seg = (int)fmin(256, fmax(24, (sw + sh) * TX_d * TX_z / 4));
    double (*p)[2] = jb_alloc(sizeof(double) * 2 * seg);
    for (int i = 0; i < seg; i++) { double a = 2 * M_PI * i / seg; rotPt(px, py, rot, px + cos(a) * sw / 2, py + sin(a) * sh / 2, &p[i][0], &p[i][1]); }
    fillPoly((const double (*)[2])p, seg, c); free(p);
}
#ifndef JB_WASM
extern double RT_FLR[8];
static double FL_PRES, RD_PIN[4]; static int FL_ON = -1, FL_RIT; static long FLC[8];   /* JDH_FRAMELOG: 0 텍스쳐 올림 바이트 · 1 밉맵 수 · 2 밉맵 바이트 · 3 붙박이 버퍼 바이트 · 4 텍스쳐 만들기 · 5 흘림 버퍼 바이트 · 6 굽기 수 · 7 먼 나무 그림 굽기 */
#define MIP_DIRTY(t) SDL_SetTextureUserData((t), NULL)   /* GL 밉맵을 다시 만들게 (텍스쳐 내용이 바뀜) */
#else
#define MIP_DIRTY(t) ((void)0)
static double FL_PRES, RD_PIN[4]; static int FL_ON = -1, FL_RIT; static long FLC[8];
#endif
/* (0.10.1) 투명한 칸의 색을 옆의 보이는 칸 색으로 채움 (알파는 그대로) — 선형 필터 · 밉맵에서 잎 · 풀 테두리에 흰 · 검은 테가 끼지 않게 */
static unsigned char *rgbBleed(const unsigned char *src, int w, int h) {
    size_t n = (size_t)w * h; int any = 0; for (size_t i = 0; i < n && !any; i++) any = src[i * 4 + 3] < 255;
    if (!any) return NULL;
    unsigned char *p = jb_alloc(n * 4), *m = jb_alloc(n), *m2 = jb_alloc(n); memcpy(p, src, n * 4);
    double av[3] = {0, 0, 0}, aw = 0;
    for (size_t i = 0; i < n; i++) { m[i] = src[i * 4 + 3] > 8; if (m[i]) { double a = src[i * 4 + 3]; for (int c = 0; c < 3; c++) av[c] += src[i * 4 + c] * a; aw += a; } }
    for (int it = 0; it < 16; it++) {
        int ch = 0; memcpy(m2, m, n);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            size_t i = (size_t)y * w + x; if (m[i]) continue; int s3[3] = {0, 0, 0}, k = 0;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue; size_t j = (size_t)yy * w + xx; if (!m[j]) continue; for (int c = 0; c < 3; c++) s3[c] += p[j * 4 + c]; k++; }
            if (k) { for (int c = 0; c < 3; c++) p[i * 4 + c] = (unsigned char)(s3[c] / k); m2[i] = 1; ch = 1; }
        }
        memcpy(m, m2, n); if (!ch) break;
    }
    for (size_t i = 0; i < n; i++) if (!m[i]) for (int c = 0; c < 3; c++) p[i * 4 + c] = (unsigned char)(aw > 0 ? av[c] / aw : 128);
    free(m); free(m2); return p;
}
#ifndef JB_WASM
/* (0.10.2) 소프트웨어 깊이 버퍼: 3D 삼각형을 CPU 로 칠하려면 텍스쳐 픽셀이 필요 — SDL 텍스쳐는 GPU 에만 있으므로 올릴 때 사본을 둠 (GLManager 가 켜져 있으면 두지 않음) */
typedef struct { SDL_Texture *t; int w, h; uint32_t *px; } DbMir;
static DbMir *DBM; static int DBMcap, DBMn;
static int DB_ON = -1;   /* -1 = 아직 모름 · JDH_NODEPTH=1 이면 0 */
static int dbOn(void) { if (DB_ON < 0) DB_ON = getenv("JDH_NODEPTH") ? 0 : 1; return DB_ON && !GLON; }
static unsigned dbHash(const void *t) { uintptr_t k = (uintptr_t)t; k ^= k >> 17; k *= 0x9E3779B1u; return (unsigned)(k ^ (k >> 15)); }
static DbMir *dbFind(SDL_Texture *t) {
    if (!DBMcap || !t) return NULL;
    for (unsigned h = dbHash(t) & (DBMcap - 1);; h = (h + 1) & (DBMcap - 1)) { if (DBM[h].t == t) return &DBM[h]; if (!DBM[h].t) return NULL; }
}
static DbMir *dbSlot(SDL_Texture *t) {
    if ((DBMn + 1) * 2 > DBMcap) {
        int oc = DBMcap; DbMir *o = DBM; DBMcap = oc ? oc * 2 : 256; DBM = jb_calloc((size_t)DBMcap * sizeof(DbMir)); DBMn = 0;
        for (int i = 0; i < oc; i++) if (o[i].t && o[i].t != (SDL_Texture *)1) { DbMir *d = dbSlot(o[i].t); *d = o[i]; }
        free(o);
    }
    unsigned h = dbHash(t) & (DBMcap - 1);
    while (DBM[h].t && DBM[h].t != t) h = (h + 1) & (DBMcap - 1);
    if (!DBM[h].t) { DBM[h].t = t; DBMn++; }
    return &DBM[h];
}
static int dbUpd(SDL_Texture *t, const SDL_Rect *rc, const void *px, int pitch) {
    if (t && px && dbOn()) {
        Uint32 f; int a, w, h;
        if (!SDL_QueryTexture(t, &f, &a, &w, &h) && f == SDL_PIXELFORMAT_ABGR8888 && w > 0 && h > 0) {
            DbMir *m = dbSlot(t);
            if (!m->px || m->w != w || m->h != h) { free(m->px); m->px = jb_calloc((size_t)w * h * 4); m->w = w; m->h = h; }
            int x0 = rc ? rc->x : 0, y0 = rc ? rc->y : 0, rw = rc ? rc->w : w, rh = rc ? rc->h : h;
            if (x0 >= 0 && y0 >= 0 && x0 + rw <= w && y0 + rh <= h)
                for (int y = 0; y < rh; y++) memcpy(m->px + (size_t)(y0 + y) * w + x0, (const char *)px + (size_t)y * pitch, (size_t)rw * 4);
        }
    }
    return SDL_UpdateTexture(t, rc, px, pitch);
}
static void dbDel(SDL_Texture *t) {
    DbMir *m = dbFind(t);
    if (m) {   /* 지운 칸 뒤의 이어진 칸을 다시 넣음 (열린 주소법) */
        free(m->px); unsigned h = (unsigned)(m - DBM); DBM[h].t = NULL; DBM[h].px = NULL; DBMn--;
        for (unsigned j = (h + 1) & (DBMcap - 1); DBM[j].t; j = (j + 1) & (DBMcap - 1)) { DbMir e = DBM[j]; DBM[j].t = NULL; DBM[j].px = NULL; DBMn--; DbMir *d = dbSlot(e.t); *d = e; }
    }
    SDL_DestroyTexture(t);
}
#define SDL_UpdateTexture(t, r, p, q) dbUpd((t), (r), (p), (q))
#define SDL_DestroyTexture(t) dbDel(t)
static int dbDraw(void); int jb_max_core(void);
#endif
static SDL_Texture *imgTex(Img *im) {
    if (im->tex) return im->tex;
    if (!imgLoad(im)) return NULL;
    im->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, im->w, im->h);
    if (!im->tex) return NULL;
    { unsigned char *bl = rgbBleed(im->px, im->w, im->h); SDL_UpdateTexture(im->tex, NULL, bl ? bl : im->px, im->w * 4); free(bl); }
    SDL_SetTextureBlendMode(im->tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(im->tex, SDL_ScaleModeNearest);
    return im->tex;
}
/* 3D 면용 텍스쳐: 픽셀을 정수 배 (가장 긴 변 2048 까지 · 최대 8 배) 로 그대로 키운 뒤 부드럽게 (선형) 그림 —
 *   칸 (텍셀) 은 선명하게 · 칸 경계만 1/배 텍셀 폭으로 매끈하게 (가장 가까운 픽셀 = 계단 · 그냥 선형 = 흐림 · 둘 다 피함) */
static SDL_Texture *imgTexUp(Img *im) {
    if (im->up) return im->up;
    if (!imgLoad(im)) return NULL;
    int M = im->w > im->h ? im->w : im->h, k = M > 0 ? 2048 / M : 1; if (k > 8) k = 8;
    if (k <= 1) { SDL_Texture *t = imgTex(im); if (t) SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); return t; }
    int W = im->w * k, H = im->h * k; uint32_t *p = jb_alloc((size_t)W * H * 4); unsigned char *bl = rgbBleed(im->px, im->w, im->h); const uint32_t *s0 = (const uint32_t *)(bl ? bl : im->px);
    for (int y = 0; y < H; y++) { const uint32_t *row = s0 + (size_t)(y / k) * im->w; uint32_t *d = p + (size_t)y * W; for (int x = 0; x < W; x++) d[x] = row[x / k]; }
    im->up = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H);
    if (im->up) { SDL_UpdateTexture(im->up, NULL, p, W * 4); SDL_SetTextureBlendMode(im->up, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(im->up, SDL_ScaleModeLinear); }
    free(p); free(bl); return im->up;
}
/* oje.setExRender: 멀리 있는 면의 흐린 텍스쳐 — 단계 L (1 ~ 4) = 가로세로 1/2^L 로 평균내어 줄인 뒤 쌍선형으로 다시 키운 그림 (뭉개짐)
 *   작은 그림을 그대로 쓰면 렌더러에 따라 (선형 필터를 안 쓰는 소프트웨어 렌더러 등) 줄무늬가 생기므로 늘 보통 크기 (긴 변 ≤ 512) 로 만듦 */
static SDL_Texture *pxTexLod(const unsigned char *src, int iw, int ih, int L);
static SDL_Texture *imgTexLod(Img *im, int L) {
    if (L < 1) return imgTexUp(im); if (L > 4) L = 4;
    if (im->lod[L - 1]) return im->lod[L - 1];
    if (!imgLoad(im) || !im->px) return imgTexUp(im);
    SDL_Texture *t = pxTexLod(im->px, im->w, im->h, L); im->lod[L - 1] = t; return t ? t : imgTexUp(im);
}
static SDL_Texture *pxTexLod(const unsigned char *src, int iw, int ih, int L) {   /* 그림 (RGBA) 을 1/2^L 로 평균내어 줄인 뒤 다시 키운 흐린 텍스쳐 */
    struct { const unsigned char *px; int w, h; } I_ = {src, iw, ih}, *im = &I_;
    int k = 1 << L, w = (im->w + k - 1) / k, h = (im->h + k - 1) / k; if (w < 1) w = 1; if (h < 1) h = 1;
    float *q = jb_alloc((size_t)w * h * 4 * sizeof(float));   /* 줄인 그림 (색은 알파를 곱해 둠) */
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        double s4[4] = {0, 0, 0, 0}; int n = 0;
        for (int yy = y * k; yy < y * k + k && yy < im->h; yy++) for (int xx = x * k; xx < x * k + k && xx < im->w; xx++) {
            const unsigned char *c = im->px + ((size_t)yy * im->w + xx) * 4; double a = c[3] / 255.0;
            s4[0] += c[0] * a; s4[1] += c[1] * a; s4[2] += c[2] * a; s4[3] += c[3]; n++;
        }
        float *d = q + ((size_t)y * w + x) * 4; for (int c = 0; c < 4; c++) d[c] = (float)(n ? s4[c] / n : 0);
    }
    int M = im->w > im->h ? im->w : im->h, W = im->w, H = im->h;
    if (M > 512) { W = (int)((double)im->w * 512 / M + 0.5); H = (int)((double)im->h * 512 / M + 0.5); if (W < 1) W = 1; if (H < 1) H = 1; }
    unsigned char *p = jb_alloc((size_t)W * H * 4);
    for (int y = 0; y < H; y++) {
        double fy = (y + 0.5) * h / H - 0.5; if (fy < 0) fy = 0; int y0 = (int)fy, y1 = y0 + 1 < h ? y0 + 1 : y0; double ty = fy - y0;
        for (int x = 0; x < W; x++) {
            double fx = (x + 0.5) * w / W - 0.5; if (fx < 0) fx = 0; int x0 = (int)fx, x1 = x0 + 1 < w ? x0 + 1 : x0; double tx = fx - x0;
            const float *A = q + ((size_t)y0 * w + x0) * 4, *B = q + ((size_t)y0 * w + x1) * 4, *C = q + ((size_t)y1 * w + x0) * 4, *D = q + ((size_t)y1 * w + x1) * 4;
            double v[4]; for (int c = 0; c < 4; c++) v[c] = (A[c] * (1 - tx) + B[c] * tx) * (1 - ty) + (C[c] * (1 - tx) + D[c] * tx) * ty;
            unsigned char *o = p + ((size_t)y * W + x) * 4; double a = v[3] / 255.0;
            for (int c = 0; c < 3; c++) { double z = a > 1e-6 ? v[c] / a : 0; o[c] = (unsigned char)(z > 255 ? 255 : z + 0.5); }
            o[3] = (unsigned char)(v[3] > 255 ? 255 : v[3] + 0.5);
        }
    }
    free(q);
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H);
    if (t) { SDL_UpdateTexture(t, NULL, p, W * 4); SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); }
    free(p); return t;
}
static void imgLodFree(Img *im) { for (int i = 0; i < 4; i++) if (im->lod[i]) { SDL_DestroyTexture(im->lod[i]); im->lod[i] = NULL; } }
static SDL_Texture *imgSil(Img *im) {   /* 모양 (불투명한 곳) 만 흰색 — 오버레이 · 빛 번짐 */
    if (im->sil) return im->sil;
    if (!imgLoad(im)) return NULL;
    unsigned char *p = jb_alloc((size_t)im->w * im->h * 4);
    for (int i = 0; i < im->w * im->h; i++) { p[i * 4] = p[i * 4 + 1] = p[i * 4 + 2] = 255; p[i * 4 + 3] = im->px[i * 4 + 3]; }
    im->sil = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, im->w, im->h);
    if (im->sil) { SDL_UpdateTexture(im->sil, NULL, p, im->w * 4); SDL_SetTextureBlendMode(im->sil, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(im->sil, SDL_ScaleModeNearest); }
    free(p); return im->sil;
}
static void tlDraw(Obj *o, Img *im, double px, double py, double sw, double sh, double rot, double al, int ov, double oa, double vx, double vy, double vw, double vh);
/* 텍스쳐를 삼각형으로 그림 — 색 효과 · 투명도는 정점 색으로 (SDL 2 의 RenderGeometry 는 텍스쳐의 ColorMod · AlphaMod 를 쓰지 않음 · wasm 판은 씀 → 텍스쳐 쪽은 흰색으로 두어 둘 다 한 번만 곱함) */
static void geomTex(SDL_Texture *t, SDL_Vertex *v, int nv, const int *idx, int ni, SDL_Color mod) {
    for (int i = 0; i < nv; i++) v[i].color = mod;
    SDL_SetTextureColorMod(t, 255, 255, 255); SDL_SetTextureAlphaMod(t, 255);
    SDL_RenderGeometry(ren, t, v, nv, idx, ni);
    SDL_SetTextureColorMod(t, mod.r, mod.g, mod.b); SDL_SetTextureAlphaMod(t, mod.a);
}
/* 다각형의 텍스쳐 (0.9.2)
 *   꼭짓점 4개 = 그 모양으로 찌그러뜨림 — 1번째 꼭짓점 = 이미지 왼쪽 위 · 2번째 = 오른쪽 위 · 3번째 = 오른쪽 아래 · 4번째 = 왼쪽 아래
 *     볼록하면 원근 (네 점을 지나는 사영 변환 · 평면 사각형을 비스듬히 본 모양 = 3D 면) · 오목 · 꼬임이면 쌍선형 — 칸으로 나눠 삼각형으로 (SDL_RenderGeometry)
 *   꼭짓점 3개 = 그 모양으로 자름 (임시) — 이미지를 꼭짓점을 감싸는 사각형에 펴고 삼각형 밖은 버림 */
static void polyTex(Obj *o, double px, double py, double rot, SDL_Texture *t, double sx, double sy, double rw, double rh, int fx, int fy, int iw, int ih, SDL_Color mod) {
    double kx = o->scale[0] / o->pbase[0], ky = o->scale[1] / o->pbase[1], P[4][2];
    int n = o->npts > 4 ? 4 : o->npts;
    for (int i = 0; i < n; i++) { double x = px + o->pts[i][0] * kx, y = py + o->pts[i][1] * ky; if (rot) rotPt(px, py, rot, x, y, &x, &y); P[i][0] = x; P[i][1] = y; }
    #define TUV(vx, u, v) do { double tu_ = (u), tv_ = (v); if (fx) tu_ = 1 - tu_; if (fy) tv_ = 1 - tv_; (vx).tex_coord.x = (float)((sx + tu_ * rw) / iw); (vx).tex_coord.y = (float)((sy + tv_ * rh) / ih); (vx).color.r = (vx).color.g = (vx).color.b = (vx).color.a = 255; } while (0)
    if (n == 3) {
        SDL_Vertex v[3]; int idx[3] = {0, 1, 2};
        for (int i = 0; i < 3; i++) { w2s(P[i][0], P[i][1], &v[i].position.x, &v[i].position.y); TUV(v[i], o->pts[i][0] / o->pbase[0] + 0.5, 0.5 - o->pts[i][1] / o->pbase[1]); }
        geomTex(t, v, 3, idx, 3, mod); return;
    }
    /* 화면 좌표에서 계산 (원근은 보이는 모양대로) */
    float S[4][2]; for (int i = 0; i < 4; i++) w2s(P[i][0], P[i][1], &S[i][0], &S[i][1]);
    /* 볼록한지: 네 모서리의 외적 부호가 모두 같음 */
    int pos = 0, neg = 0;
    for (int i = 0; i < 4; i++) { const float *a = S[i], *b = S[(i + 1) & 3], *c = S[(i + 2) & 3]; double z = (double)(b[0] - a[0]) * (c[1] - b[1]) - (double)(b[1] - a[1]) * (c[0] - b[0]); if (z > 1e-9) pos++; else if (z < -1e-9) neg++; }
    int convex = !(pos && neg) && (pos + neg) >= 3;
    /* 단위 사각형 → 사각형 사영 변환 (Heckbert): (0,0)→S0 (1,0)→S1 (1,1)→S2 (0,1)→S3 */
    double x0 = S[0][0], y0 = S[0][1], x1 = S[1][0], y1 = S[1][1], x2 = S[2][0], y2 = S[2][1], x3 = S[3][0], y3 = S[3][1];
    double A = 0, B = 0, Cc = x0, D = 0, E = 0, F = y0, G = 0, H = 0;
    if (convex) {
        double dx1 = x1 - x2, dx2 = x3 - x2, dx3 = x0 - x1 + x2 - x3, dy1 = y1 - y2, dy2 = y3 - y2, dy3 = y0 - y1 + y2 - y3, den = dx1 * dy2 - dx2 * dy1;
        if (fabs(dx3) < 1e-9 && fabs(dy3) < 1e-9) { A = x1 - x0; B = x2 - x1; D = y1 - y0; E = y2 - y1; }
        else if (fabs(den) > 1e-12) {
            G = (dx3 * dy2 - dx2 * dy3) / den; H = (dx1 * dy3 - dx3 * dy1) / den;
            A = x1 - x0 + G * x1; B = x3 - x0 + H * x3; D = y1 - y0 + G * y1; E = y3 - y0 + H * y3;
        } else convex = 0;
        if (convex && (1 + G <= 1e-6 || 1 + H <= 1e-6 || 1 + G + H <= 1e-6)) convex = 0;
    }
    /* 칸 수: 화면에서 가장 긴 변 32 픽셀마다 하나 (4 ~ 24) */
    double L = 0; for (int i = 0; i < 4; i++) L = fmax(L, hypot(S[(i + 1) & 3][0] - S[i][0], S[(i + 1) & 3][1] - S[i][1]));
    int N = (int)fmin(24, fmax(4, L / 32));
    SDL_Vertex *v = jb_alloc(sizeof(SDL_Vertex) * (N + 1) * (N + 1)); int *idx = jb_alloc(sizeof(int) * N * N * 6), k = 0;
    for (int j = 0; j <= N; j++) for (int i = 0; i <= N; i++) {
        double u = (double)i / N, w = (double)j / N, X, Y;
        if (convex) { double q = G * u + H * w + 1; X = (A * u + B * w + Cc) / q; Y = (D * u + E * w + F) / q; }
        else { X = (1 - w) * ((1 - u) * x0 + u * x1) + w * ((1 - u) * x3 + u * x2); Y = (1 - w) * ((1 - u) * y0 + u * y1) + w * ((1 - u) * y3 + u * y2); }
        SDL_Vertex *e = &v[j * (N + 1) + i]; e->position.x = (float)X; e->position.y = (float)Y; TUV(*e, u, w);
    }
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) { int a = j * (N + 1) + i; idx[k++] = a; idx[k++] = a + 1; idx[k++] = a + N + 2; idx[k++] = a; idx[k++] = a + N + 2; idx[k++] = a + N + 1; }
    geomTex(t, v, (N + 1) * (N + 1), idx, k, mod); free(v); free(idx);
    #undef TUV
}
/* 텍스쳐: 이미지의 [x1, y1]~[x2, y2] 를 오브젝트 크기로 (뒤집기 · 원은 타원으로 자름) */
static void texDraw(Obj *o, double px, double py, double sw, double sh, double rot, SDL_Texture *t, Img *im, SDL_Color mod) {
    double sx = fmin(o->tex.x1, o->tex.x2), sy = fmin(o->tex.y1, o->tex.y2), rw = fabs(o->tex.x2 - o->tex.x1), rh = fabs(o->tex.y2 - o->tex.y1);
    int fx = o->tex.x2 < o->tex.x1, fy = o->tex.y2 < o->tex.y1;
    SDL_SetTextureColorMod(t, mod.r, mod.g, mod.b); SDL_SetTextureAlphaMod(t, mod.a);
    /* 그림 가운데 = o->pos (편집기는 기준점 없이 오브젝트 위치에 그림) · 돌리는 축 = 기준점 자리 (px, py) */
    double cx = o->pos[0], cy = o->pos[1];
    int iw = im->w, ih = im->h;
    if (o->kind == OK_CIRCLE) {
        int seg = 64; SDL_Vertex *v = jb_alloc(sizeof(SDL_Vertex) * (seg + 1)); int *idx = jb_alloc(sizeof(int) * seg * 3);
        for (int i = 0; i <= seg; i++) {
            double a = i == seg ? 0 : 2 * M_PI * i / seg, ux = i == seg ? 0 : cos(a), uy = i == seg ? 0 : sin(a);
            double wx, wy; rotPt(px, py, rot, cx + ux * sw / 2, cy + uy * sh / 2, &wx, &wy);
            w2s(wx, wy, &v[i].position.x, &v[i].position.y); v[i].color.r = v[i].color.g = v[i].color.b = 255; v[i].color.a = 255;
            double tu = (ux + 1) / 2, tv = (1 - uy) / 2; if (fx) tu = 1 - tu; if (fy) tv = 1 - tv;
            v[i].tex_coord.x = (float)((sx + tu * rw) / iw); v[i].tex_coord.y = (float)((sy + tv * rh) / ih);
        }
        for (int i = 0; i < seg; i++) { idx[i * 3] = seg; idx[i * 3 + 1] = i; idx[i * 3 + 2] = (i + 1) % seg; }
        geomTex(t, v, seg + 1, idx, seg * 3, mod); free(v); free(idx); return;
    }
    if (o->kind == OK_POLY && o->npts >= 3) { polyTex(o, px, py, rot, t, sx, sy, rw, rh, fx, fy, iw, ih, mod); return; }
    double cs[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}};   /* 왼쪽 위 → 시계 방향 */
    double uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    SDL_Vertex v[4]; int idx[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 4; i++) {
        double wx, wy; rotPt(px, py, rot, cx + cs[i][0] * sw / 2, cy + cs[i][1] * sh / 2, &wx, &wy);
        w2s(wx, wy, &v[i].position.x, &v[i].position.y); v[i].color.r = v[i].color.g = v[i].color.b = 255; v[i].color.a = 255;
        double tu = uv[i][0], tv = uv[i][1]; if (fx) tu = 1 - tu; if (fy) tv = 1 - tv;
        v[i].tex_coord.x = (float)((sx + tu * rw) / iw); v[i].tex_coord.y = (float)((sy + tv * rh) / ih);
    }
    if (!rot && !fx && !fy) {   /* 가장 흔한 경우: 픽셀이 칸에 맞게 */
        SDL_FRect dst = {v[0].position.x, v[0].position.y, v[2].position.x - v[0].position.x, v[2].position.y - v[0].position.y};
        SDL_Rect src = {(int)sx, (int)sy, (int)ceil(rw), (int)ceil(rh)};
        if (src.x == sx && src.y == sy && src.w == rw && src.h == rh) { SDL_RenderCopyF(ren, t, &src, &dst); return; }
    }
    geomTex(t, v, 4, idx, 6, mod);
}
/* 링크 [[…]] 누르기: 그린 자리 (화면 픽셀 가운데 · 배율 · 돌림) 를 기억 → 마우스 · 손가락을 떼면 맞춰 보고 브라우저로 */
typedef struct { const TextImg *ti; float cx, cy; double f, rot; } LinkHit;
static LinkHit *LH; static int nLH, capLH;
static void linkHit(const TextImg *ti, double px, double py, double rot) {
    if (nLH == capLH) { capLH = capLH ? capLH * 2 : 16; LH = jb_realloc(LH, sizeof(LinkHit) * capLH); }
    LinkHit *h = &LH[nLH++]; h->ti = ti; w2s(px, py, &h->cx, &h->cy); h->f = TX_z * TX_d; h->rot = rot;
}
void rd_open_url(const char *u) {
    if (getenv("JDH_LINK_LOG")) { printf("[link] %s\n", u); fflush(stdout); return; }   /* 시험용: 열지 않고 찍음 */
#ifdef JB_WASM
    extern __attribute__((import_module("jbwg"), import_name("url"))) void jbwg_url(const char *u);
    jbwg_url(u);
#elif defined(_WIN32)
    int n = MultiByteToWideChar(CP_UTF8, 0, u, -1, NULL, 0); if (n <= 0) return;
    wchar_t *w = jb_alloc(sizeof(wchar_t) * n); MultiByteToWideChar(CP_UTF8, 0, u, -1, w, n);
    ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL); free(w);
#else
    pid_t p = fork();   /* 두 번 갈라 기다릴 필요 없게 (좀비 없음) */
    if (p == 0) { if (fork() != 0) _exit(0); setsid(); execlp(
# ifdef __APPLE__
        "open", "open",
# else
        "xdg-open", "xdg-open",
# endif
        u, (char *)NULL); _exit(127); }
    if (p > 0) waitpid(p, NULL, 0);
#endif
}
static int linkClick(double sx, double sy) {   /* 화면 픽셀 (렌더러 출력 단위) */
    for (int i = nLH - 1; i >= 0; i--) {
        const LinkHit *h = &LH[i]; const TextImg *t = h->ti; if (!t->nlk || !t->w || !t->h) continue;
        double dx = (sx - h->cx) / h->f, dy = (h->cy - sy) / h->f, cs = cos(h->rot), sn = sin(h->rot);
        double lx = dx * cs + dy * sn, ly = -dx * sn + dy * cs;
        double X = (lx + t->w / 2) * t->W / t->w, Y = (t->h / 2 - ly) * t->H / t->h;
        for (int k = 0; k < t->nlk; k++) if (X >= t->lk[k].x0 && X <= t->lk[k].x1 && Y >= t->lk[k].y0 && Y <= t->lk[k].y1) { rd_open_url(t->lk[k].url); return 1; }
    }
    return 0;
}
/* 오브젝트 그리기 캐시 */
typedef struct { TextImg ti, tov; struct { SDL_Texture *t; char *key; double w, h, ox, oy; } glow; Img rot; struct { Img *src; double x1, y1, x2, y2, ang; } rk; } RC;
static RC *rcOf(Obj *o) { if (!o->rc) o->rc = jb_calloc(sizeof(RC)); return o->rc; }
static Img *rotImg(Obj *o, Img *im);
/* gfx.c 의 gfx_reap 이 죽은 오브젝트를 놓을 때: 그리기 캐시 (글자 그림 · 빛 번짐 · 돌린 텍스쳐) 를 놓음 */
static void tiFree(TextImg *T) { if (T->tex) SDL_DestroyTexture(T->tex); free(T->key); for (int i = 0; i < T->nlk; i++) free(T->lk[i].url); free(T->lk); memset(T, 0, sizeof *T); }
void rd_obj_gone(Obj *o) {
    RC *rc = o->rc; if (!rc) return;
    tiFree(&rc->ti); tiFree(&rc->tov);
    if (rc->glow.t) SDL_DestroyTexture(rc->glow.t); free(rc->glow.key);
    Img *R = &rc->rot; if (R->tex) SDL_DestroyTexture(R->tex); if (R->sil) SDL_DestroyTexture(R->sil); if (R->up) SDL_DestroyTexture(R->up); imgLodFree(R); free(R->px);
    free(rc); o->rc = NULL;
}
#define TXC_N 96
static struct { char *key; SDL_Texture *tex; int W, H; double w, h; } TXC[TXC_N]; static int nTXC;   /* (0.10.1) 글자 그림 모음 (오래된 것부터 놓음) */
static void tcPut(char *key, SDL_Texture *t, int W, int H, double w, double h) {
    if (nTXC == TXC_N) { SDL_DestroyTexture(TXC[0].tex); free(TXC[0].key); memmove(TXC, TXC + 1, sizeof(TXC[0]) * (TXC_N - 1)); nTXC--; }
    TXC[nTXC].key = key; TXC[nTXC].tex = t; TXC[nTXC].W = W; TXC[nTXC].H = H; TXC[nTXC].w = w; TXC[nTXC].h = h; nTXC++;
}
static void textImgMake(TextImg *T, const char *text, double sz, const char *color, int outline, double s, int mono) {   /* mono: 오버레이 (링크 색 없이 한 색) */
    char *key = jb_fmt("%s\x01%.6g\x01%s\x01%d\x01%s\x01%.6g", text, sz, color, outline, userKey, s);
    if (T->tex && T->key && !strcmp(T->key, key)) { free(key); return; }
    if (T->tex && T->key && !T->nlk) tcPut(T->key, T->tex, T->W, T->H, T->w, T->h), T->key = NULL;   /* (0.10.1) 바뀌기 전 글자 그림은 버리지 않고 모아 둠 */
    else if (T->tex) SDL_DestroyTexture(T->tex);
    T->tex = NULL;
    free(T->key); T->key = key;
    {   /* (0.10.1) 전에 그린 같은 글자 (FPS 숫자 · 구간 이름처럼 되풀이되는 것) 는 다시 그리지 않음 — 165 Hz 에서 글자를 바꾼 프레임이 늦어지던 것 */
        for (int i = 0; i < nTXC; i++) if (!strcmp(TXC[i].key, key)) { for (int k = 0; k < T->nlk; k++) free(T->lk[k].url); free(T->lk); T->lk = NULL; T->nlk = 0;
            T->tex = TXC[i].tex; T->W = TXC[i].W; T->H = TXC[i].H; T->w = TXC[i].w; T->h = TXC[i].h; free(TXC[i].key); TXC[i] = TXC[--nTXC]; return; }
    }
    int W, H; float *om = NULL; double bw, bh;
    for (int i = 0; i < T->nlk; i++) free(T->lk[i].url); free(T->lk); T->lk = NULL; T->nlk = 0;
    unsigned *cb = NULL;
    float *m = textMask(text, sz, outline, s, &W, &H, &om, &bw, &bh, mono ? NULL : &cb, mono ? NULL : &T->lk, &T->nlk);
    if (!m) return;
    int r, g, b; hexRGB(color, &r, &g, &b); int r0 = r, g0 = g, b0 = b;
    double lum = (0.299 * r + 0.587 * g + 0.114 * b) / 255; int orr = lum > 0.55 ? 0 : 255;
    unsigned char *px = jb_alloc((size_t)W * H * 4);
    for (int i = 0; i < W * H; i++) {
        float fa = m[i], oa = om ? om[i] : 0;
        if (cb && cb[i]) { r = cb[i] >> 16 & 255; g = cb[i] >> 8 & 255; b = cb[i] & 255; } else if (cb) { r = r0; g = g0; b = b0; }   /* 링크 조각의 색 */
        /* 외곽선 위에 글자 (source-over) */
        float A = fa + oa * (1 - fa);
        float R = A > 0 ? (r * fa + orr * oa * (1 - fa)) / A : 0, G = A > 0 ? (g * fa + orr * oa * (1 - fa)) / A : 0, B = A > 0 ? (b * fa + orr * oa * (1 - fa)) / A : 0;
        px[i * 4] = (unsigned char)R; px[i * 4 + 1] = (unsigned char)G; px[i * 4 + 2] = (unsigned char)B; px[i * 4 + 3] = (unsigned char)(A * 255 + 0.5f);
    }
    T->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H);
    if (T->tex) { SDL_UpdateTexture(T->tex, NULL, px, W * 4); SDL_SetTextureBlendMode(T->tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(T->tex, SDL_ScaleModeLinear); }
    T->W = W; T->H = H; T->w = bw; T->h = bh;
    free(px); free(m); free(om); free(cb);
}
static void drawTexQuad(SDL_Texture *t, double px, double py, double w, double h, double rot, Uint8 a) {
    SDL_SetTextureAlphaMod(t, a); SDL_SetTextureColorMod(t, 255, 255, 255);
    if (!rot) { float x0, y0, x1, y1; w2s(px - w / 2, py + h / 2, &x0, &y0); w2s(px + w / 2, py - h / 2, &x1, &y1); SDL_FRect d = {x0, y0, x1 - x0, y1 - y0}; SDL_RenderCopyF(ren, t, NULL, &d); return; }
    double cs[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}}, uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    SDL_Vertex v[4]; int idx[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 4; i++) { double wx, wy; rotPt(px, py, rot, px + cs[i][0] * w / 2, py + cs[i][1] * h / 2, &wx, &wy); w2s(wx, wy, &v[i].position.x, &v[i].position.y); v[i].tex_coord.x = (float)uv[i][0]; v[i].tex_coord.y = (float)uv[i][1]; }
    SDL_Color m = {255, 255, 255, a}; geomTex(t, v, 4, idx, 6, m);
}
/* 빛 번짐: 모양의 가림을 화면 픽셀로 만들어 흐리게 (σ = B / 2) 하고 그 색으로 두 번 */
static void boxBlur(float *a, float *tmp, int W, int H, int r) {
    if (r < 1) return;
    for (int y = 0; y < H; y++) { float acc = 0; float *row = a + y * W, *o = tmp + y * W;
        for (int x = -r; x < W + r; x++) { if (x + r < W && x + r >= 0) acc += row[x + r]; if (x - r - 1 >= 0 && x - r - 1 < W) acc -= row[x - r - 1]; if (x >= 0 && x < W) o[x] = acc / (2 * r + 1); } }
    for (int x = 0; x < W; x++) { float acc = 0;
        for (int y = -r; y < H + r; y++) { if (y + r < H && y + r >= 0) acc += tmp[(y + r) * W + x]; if (y - r - 1 >= 0 && y - r - 1 < H) acc -= tmp[(y - r - 1) * W + x]; if (y >= 0 && y < H) a[y * W + x] = acc / (2 * r + 1); } }
}
static void glowDraw(Obj *o, double px, double py, double sw, double sh, double rot, double al, double sc) {
    RC *rc = rcOf(o);
    double B = fmin(600, o->glowS * sc * 2 / 3), sigma = B / 2;
    char *key = jb_fmt("%d|%.4f|%.4f|%.4f|%.4f|%s|%.3f|%s|%s|%.3f,%.3f,%.3f,%.3f|%d|%s",
        o->kind, sw, sh, rot, sc, o->glowColor, o->glowS, o->text ? o->text : "", o->hasTex && o->tex.path ? o->tex.path : "", o->tex.x1, o->tex.y1, o->tex.x2, o->tex.y2, o->npts, o->color);
    if (!rc->glow.t || strcmp(rc->glow.key, key)) {
        if (rc->glow.t) SDL_DestroyTexture(rc->glow.t);
        rc->glow.t = NULL; free(rc->glow.key); rc->glow.key = key; key = NULL;
        /* 모양의 화면 픽셀 범위 */
        double ex = sw / 2, ey = sh / 2; double textW = 0, textH = 0; float *tm = NULL; int TW = 0, TH = 0;
        if (o->kind == OK_TEXT) { double bw, bh; tm = textMask(o->text, fabs(o->size), o->outline, sc, &TW, &TH, NULL, &bw, &bh, NULL, NULL, NULL); textW = bw; textH = bh; ex = bw / 2; ey = bh / 2; }
        double r = (rot || o->kind == OK_POLY) ? hypot(ex, ey) : 0; if (r) { ex = ey = r; }
        int pad = (int)ceil(sigma * 3) + 2;
        int W = (int)ceil(ex * 2 * sc) + pad * 2, H = (int)ceil(ey * 2 * sc) + pad * 2;
        if ((double)W * H > 8e6) { free(tm); return; }
        float *m = jb_calloc(sizeof(float) * W * H), *tmp = jb_alloc(sizeof(float) * W * H);
        double ox = W / 2.0, oy = H / 2.0;   /* 가운데 = 오브젝트 위치 */
        double c = cos(rot), s_ = sin(rot);
        Img *im = o->hasTex ? o->tex.ref : NULL; if (im) imgLoad(im);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            double wx = (x + 0.5 - ox) / sc, wy = (oy - y - 0.5) / sc;   /* 오브젝트 기준 (위쪽 +) */
            double lx = wx * c + wy * s_, ly = -wx * s_ + wy * c;          /* 돌림 되돌림 */
            float v = 0;
            if (o->kind == OK_TEXT) {
                int X = (int)floor((lx + textW / 2) * sc), Y = (int)floor((textH / 2 - ly) * sc);
                if (X >= 0 && Y >= 0 && X < TW && Y < TH) v = tm[Y * TW + X];
            } else if (im && !im->failed) {
                if (fabs(lx) <= sw / 2 && fabs(ly) <= sh / 2 && (o->kind != OK_CIRCLE || (lx * lx) / (sw * sw / 4) + (ly * ly) / (sh * sh / 4) <= 1)) {
                    double tu = (lx + sw / 2) / sw, tv = (sh / 2 - ly) / sh;
                    if (o->tex.x2 < o->tex.x1) tu = 1 - tu; if (o->tex.y2 < o->tex.y1) tv = 1 - tv;
                    int X = (int)floor(fmin(o->tex.x1, o->tex.x2) + tu * fabs(o->tex.x2 - o->tex.x1)), Y = (int)floor(fmin(o->tex.y1, o->tex.y2) + tv * fabs(o->tex.y2 - o->tex.y1));
                    if (X >= 0 && Y >= 0 && X < im->w && Y < im->h) v = im->px[(Y * im->w + X) * 4 + 3] / 255.0f;
                }
            } else if (o->kind == OK_CIRCLE) { if (sw > 0 && sh > 0 && (lx * lx) / (sw * sw / 4) + (ly * ly) / (sh * sh / 4) <= 1) v = 1; }
            else if (o->kind == OK_POLY) {
                double fx = o->scale[0] / o->pbase[0], fy = o->scale[1] / o->pbase[1]; int inn = 0;
                for (int i = 0, j = o->npts - 1; i < o->npts; j = i++) { double ax = o->pts[i][0] * fx, ay = o->pts[i][1] * fy, bx = o->pts[j][0] * fx, by = o->pts[j][1] * fy; if ((ay > wy) != (by > wy) && wx < (bx - ax) * (wy - ay) / (by - ay) + ax) inn = !inn; }
                v = inn;
            } else if (fabs(lx) <= sw / 2 && fabs(ly) <= sh / 2) v = 1;
            m[y * W + x] = v;
        }
        /* 가우스 ≈ 상자 흐림 3 번 */
        int br = (int)floor(sqrt(12 * sigma * sigma / 3 + 1) / 2);
        for (int k = 0; k < 3; k++) boxBlur(m, tmp, W, H, br);
        int R, G, Bc; hexRGB(o->glowColor, &R, &G, &Bc);
        unsigned char *pxs = jb_alloc((size_t)W * H * 4);
        for (int i = 0; i < W * H; i++) { pxs[i * 4] = (unsigned char)R; pxs[i * 4 + 1] = (unsigned char)G; pxs[i * 4 + 2] = (unsigned char)Bc; float a = m[i]; pxs[i * 4 + 3] = (unsigned char)(fmin(1, a) * 255 + 0.5f); }
        rc->glow.t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H);
        if (rc->glow.t) { SDL_UpdateTexture(rc->glow.t, NULL, pxs, W * 4); SDL_SetTextureBlendMode(rc->glow.t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(rc->glow.t, SDL_ScaleModeLinear); }
        rc->glow.w = W / sc; rc->glow.h = H / sc;
        free(pxs); free(m); free(tmp); free(tm);
    }
    free(key);
    if (!rc->glow.t) return;
    double cx = o->kind == OK_TEXT ? px : o->hasTex ? o->pos[0] : px, cy = o->kind == OK_TEXT ? py : o->hasTex ? o->pos[1] : py;
    for (int k = 0; k < 2; k++) drawTexQuad(rc->glow.t, cx, cy, rc->glow.w, rc->glow.h, 0, (Uint8)fmax(0, fmin(255, al * 255 + 0.5)));
}
/* 화면 밖 · 2배 범위 안의 오브젝트: 그리기에 쓸 것만 미리 만들어 둠 (글자 그림 · 텍스쳐 · 돌린 텍스쳐) */
static void drawPrep(Obj *o, double sc) {
    if (o->kind == OK_TEXT) {
        if (!o->text || !*o->text) return;
        RC *rc = rcOf(o); textImgMake(&rc->ti, o->text, fabs(o->size), o->color, o->outline, sc, 0);
        if (o->hasOv && o->ovA > 0) textImgMake(&rc->tov, o->text, fabs(o->size), o->ovColor, o->outline, sc, 1);
        return;
    }
    if (o->hasTex && o->tex.ref && !o->tex.ref->tlc) {
        Img *im = o->tex.ref;
        if (o->texRot != 0 && imgLoad(im)) { Img *R = rotImg(o, im); if (R) im = R; }
        imgTex(im);
    }
}
/* wakppuBall (2D): 사각형 · 원 · 다각형을 잘게 나눈 삼각형으로 — 꼭짓점마다 격자 마디의 벗어난 양을 더해 그림 (텍스쳐는 오브젝트 상자에 폄) */
static void softDraw2(Obj *o, double cx, double cy, double px, double py, double sw, double sh, double rot, SDL_Texture *t, Img *im, SDL_Color mod) {
    const Soft *sf = o->soft; int G = sf->n * 4; if (G < 8) G = 8; if (G > 32) G = 32;
    int cap = 0, nv = 0, ni = 0; double (*L)[2] = NULL; int *idx = NULL;
    #define PUSHV(x_, y_) do { if (nv == cap) { cap = cap ? cap * 2 : 256; L = jb_realloc(L, sizeof(double) * 2 * cap); } L[nv][0] = (x_); L[nv][1] = (y_); nv++; } while (0)
    #define PUSHI(a_, b_, c_) do { idx = jb_realloc(idx, sizeof(int) * (ni + 3)); idx[ni++] = (a_); idx[ni++] = (b_); idx[ni++] = (c_); } while (0)
    if (o->kind == OK_CIRCLE) {   /* 정사각 격자를 원으로 폄 (가운데에 아주 작은 삼각형이 몰리지 않게 · 정수 픽셀에 맞춰도 구멍이 안 남) */
        for (int j = 0; j <= G; j++) for (int i = 0; i <= G; i++) { double x = 2.0 * i / G - 1, y = 1 - 2.0 * j / G; PUSHV(0.5 * x * sqrt(1 - y * y / 2), 0.5 * y * sqrt(1 - x * x / 2)); }
        for (int j = 0; j < G; j++) for (int i = 0; i < G; i++) { int a = j * (G + 1) + i; PUSHI(a, a + 1, a + G + 2); PUSHI(a, a + G + 2, a + G + 1); }
    } else if (o->kind == OK_POLY && o->npts >= 3) {
        int k = sf->n * 2; if (k < 2) k = 2;
        for (int f = 1; f + 1 < o->npts; f++) {   /* fillPoly 처럼 첫 꼭짓점에서 부채꼴 · 삼각형마다 k × k 로 */
            double A[2] = {o->pts[0][0] / o->pbase[0], o->pts[0][1] / o->pbase[1]}, B[2] = {o->pts[f][0] / o->pbase[0], o->pts[f][1] / o->pbase[1]}, C[2] = {o->pts[f + 1][0] / o->pbase[0], o->pts[f + 1][1] / o->pbase[1]};
            if (o->scale[0] < 0) { A[0] = -A[0]; B[0] = -B[0]; C[0] = -C[0]; }
            if (o->scale[1] < 0) { A[1] = -A[1]; B[1] = -B[1]; C[1] = -C[1]; }
            int base = nv;
            for (int i = 0; i <= k; i++) for (int j = 0; j <= k - i; j++) { double a = (double)i / k, b = (double)j / k; PUSHV(A[0] + (B[0] - A[0]) * a + (C[0] - A[0]) * b, A[1] + (B[1] - A[1]) * a + (C[1] - A[1]) * b); }
            #define SIX(i, j) (base + (i) * (k + 1) - (i) * ((i) - 1) / 2 + (j))
            for (int i = 0; i < k; i++) for (int j = 0; j < k - i; j++) { PUSHI(SIX(i, j), SIX(i + 1, j), SIX(i, j + 1)); if (j < k - 1 - i) PUSHI(SIX(i + 1, j), SIX(i + 1, j + 1), SIX(i, j + 1)); }
            #undef SIX
        }
    } else {
        for (int j = 0; j <= G; j++) for (int i = 0; i <= G; i++) PUSHV((double)i / G - 0.5, 0.5 - (double)j / G);
        for (int j = 0; j < G; j++) for (int i = 0; i < G; i++) { int a = j * (G + 1) + i; PUSHI(a, a + 1, a + G + 2); PUSHI(a, a + G + 2, a + G + 1); }
    }
    #undef PUSHV
    #undef PUSHI
    double sx = 0, sy = 0, rw = 1, rh = 1; int fx = 0, fy = 0;
    if (t) { sx = fmin(o->tex.x1, o->tex.x2); sy = fmin(o->tex.y1, o->tex.y2); rw = fabs(o->tex.x2 - o->tex.x1); rh = fabs(o->tex.y2 - o->tex.y1); fx = o->tex.x2 < o->tex.x1; fy = o->tex.y2 < o->tex.y1; }
    SDL_Vertex *v = jb_alloc(sizeof(SDL_Vertex) * (nv ? nv : 1));
    for (int i = 0; i < nv; i++) {
        double q[3] = {L[i][0] + 0.5, L[i][1] + 0.5, 0}, d[3]; soft_at(sf, q, d);
        double x = cx + (L[i][0] + d[0]) * sw, y = cy + (L[i][1] + d[1]) * sh;
        if (rot) rotPt(px, py, rot, x, y, &x, &y);
        w2s(x, y, &v[i].position.x, &v[i].position.y); v[i].color = mod;
        v[i].position.x = roundf(v[i].position.x); v[i].position.y = roundf(v[i].position.y);   /* 정수 픽셀에 맞춤 — 잘게 나눈 삼각형 사이에 금 (틈) 이 생기지 않게 (SDL 소프트웨어 렌더러는 소수 좌표의 이웃 삼각형 사이를 비움) */
        double tu = q[0], tv = 1 - q[1]; if (fx) tu = 1 - tu; if (fy) tv = 1 - tv;
        v[i].tex_coord.x = t ? (float)((sx + tu * rw) / im->w) : 0; v[i].tex_coord.y = t ? (float)((sy + tv * rh) / im->h) : 0;
    }
    if (t) geomTex(t, v, nv, idx, ni, mod); else SDL_RenderGeometry(ren, NULL, v, nv, idx, ni);
    free(v); free(L); free(idx);
}
static void softDrawO(Obj *o, double px, double py, double sw, double sh, double rot, double al, int ov, double oa) {
    if (o->hasTex && o->tex.ref) {
        Img *im = o->tex.ref; TexUse keep = o->tex;
        if (o->texRot != 0 && imgLoad(im)) { Img *R = rotImg(o, im); if (R) { im = R; o->tex.x1 = 0; o->tex.y1 = 0; o->tex.x2 = R->w; o->tex.y2 = R->h; } }
        SDL_Texture *t = imgTex(im);
        if (t) {
            softDraw2(o, o->pos[0], o->pos[1], px, py, sw, sh, rot, t, im, col(o->color, al));
            if (ov) { SDL_Texture *s2 = imgSil(im); if (s2) softDraw2(o, o->pos[0], o->pos[1], px, py, sw, sh, rot, s2, im, col(o->ovColor, oa)); }
        }
        o->tex = keep; return;
    }
    softDraw2(o, px, py, px, py, sw, sh, rot, NULL, NULL, col(o->color, al));
    if (ov) softDraw2(o, px, py, px, py, sw, sh, rot, NULL, NULL, col(o->ovColor, oa));
}
/* SteamFunk 2D 기체: 칸 하나 = 화소 하나인 텍스쳐 (투명도 = 1 − e^(−밀도 × 짙기) · 색 = 기본색 ↔ 뜨거운 색 (온도)) 를 상자 크기로 늘려 (선형) 그림 */
static void gasPix(Gas *g, int r0, int g0, int b0, int r1, int g1, int b1, int i, int j, unsigned char *q) {
    int c = i + g->N[0] * j; double d = g->d[c], T = g->T[c], a = 1 - exp(-d * g->opac), h = g->hasHot ? fmin(1, T * 1.2) : 0;
    q[0] = (unsigned char)(r0 + (r1 - r0) * h); q[1] = (unsigned char)(g0 + (g1 - g0) * h); q[2] = (unsigned char)(b0 + (b1 - b0) * h);
    if (g->hasHot && T > 0.05) a = fmin(1, a + 0.35 * fmin(1, T));   /* 뜨거운 곳은 연기가 옅어도 보임 (불꽃) */
    q[3] = (unsigned char)(fmax(0, fmin(1, a)) * 255 + 0.5);
}
static void gasDraw2(Obj *o, double al) {
    Gas *g = o->gas; int W = g->N[0], H = g->N[1];
    if (!g->px) { g->px = jb_alloc((size_t)W * H * 4); g->dirty = 1; }
    if (!g->tex) {
        SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H); if (!t) return;
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); g->tex = t; g->dirty = 1;
    }
    if (g->dirty) {
        int r0, g0, b0, r1, g1, b1; hexRGB(g->color, &r0, &g0, &b0); if (g->hasHot) hexRGB(g->hot, &r1, &g1, &b1); else { r1 = r0; g1 = g0; b1 = b0; }
        for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) gasPix(g, r0, g0, b0, r1, g1, b1, i, j, g->px + ((size_t)(H - 1 - j) * W + i) * 4);   /* 세계 y 는 위로 · 텍스쳐 줄 0 = 위 */
        SDL_UpdateTexture((SDL_Texture *)g->tex, NULL, g->px, W * 4); g->dirty = 0;
    }
    double ew = W * g->cs, eh = H * g->cs;
    drawTexQuad((SDL_Texture *)g->tex, g->lo[0] + ew / 2, g->lo[1] + eh / 2, ew, eh, 0, (Uint8)(al * 255 + 0.5));
}
void rd_gas_gone(Gas *g) { if (g->tex) SDL_DestroyTexture((SDL_Texture *)g->tex); g->tex = NULL; }
static void drawO(Obj *o, double vx, double vy, double vw, double vh, int ui) {
    if (o->gas && o->gas->dim == 2 && o->kind == OK_NONE) { if (o->alpha != 0 && !o->off) gasDraw2(o, o->alpha < 0 ? 1 : o->alpha / 255.0); return; }
    if (o->kind == OK_NONE || o->kind == OK_M3D || o->kind == OK_F3D || o->alpha == 0) return;
    double px = o->pos[0], py = o->pos[1], sw = fabs(o->scale[0]), sh = fabs(o->scale[1]);
    int lines = 1; if (o->kind == OK_TEXT) for (const char *p = o->text; *p; p++) if (*p == '\n') lines++;
    if (o->hasNud) { px += o->nud[0] * sw / 2; py += o->nud[1] * (o->kind == OK_TEXT ? sh * (1 + 1.2 * (lines - 1)) : sh) / 2; }
    {
        double ex = sw / 2, ey = (o->kind == OK_TEXT ? (fabs(o->size) ? fabs(o->size) : sh) * (1 + 1.2 * (lines - 1)) : sh) / 2;
        if (o->kind == OK_TEXT) { ex += fabs(o->size) * 0.4; ey += fabs(o->size) * 0.4; }
        if (o->angle || o->kind == OK_POLY) { double r = hypot(ex, ey); ex = r; ey = r; }
        if (fabs(px - vx) - ex > vw || fabs(py - vy) - ey > vh) {   /* 화면 밖 */
            /* (0.9.3c) 화면 가운데 기준 가로 · 세로 2배 범위 안 (또는 dis.setObjRenderable) = 그리지는 않고 준비만 (글자 그림 · 텍스쳐) — 들어올 때 끊기지 않게
             *          그 밖 = 얼림: 1 초 (60 프레임) 넘게 밖에 있으면 이 오브젝트의 그리기 캐시를 놓고 위치 · 크기 같은 데이터만 남김 (다시 들어오면 새로 만듦) */
            if (o->rAny || !(fabs(px - vx) - ex > 2 * vw || fabs(py - vy) - ey > 2 * vh)) { o->frz = 0; drawPrep(o, TX_d * (ui ? 1 : TX_z)); }
            else if (o->rc && ++o->frz >= 60) { rd_obj_gone(o); o->frz = 0; }
            return;
        }
    }
    o->frz = 0;
    double al = o->alpha < 0 ? 1 : o->alpha / 255.0;
    double rot = o->angle ? o->angle * D2R : 0;
    int ov = o->hasOv && o->ovA > 0; double oa = ov ? al * o->ovA / 255.0 : 0;
    double sc = TX_d * (ui ? 1 : TX_z);
    if (o->hasGlow && o->glowS > 0) glowDraw(o, px, py, sw, sh, rot, al, sc);
    if (o->soft && o->soft->dim == 2 && (!o->soft->idle || o->soft->shaped) && o->kind != OK_TEXT && !(o->hasTex && o->tex.ref && o->tex.ref->tlc)) { softDrawO(o, px, py, sw, sh, rot, al, ov, oa); return; }
    if (o->kind == OK_TEXT) {
        RC *rc = rcOf(o);
        textImgMake(&rc->ti, o->text, fabs(o->size), o->color, o->outline, sc, 0);
        if (!rc->ti.tex) return;
        drawTexQuad(rc->ti.tex, px, py, rc->ti.w, rc->ti.h, rot, (Uint8)(al * 255 + 0.5));
        if (rc->ti.nlk) linkHit(&rc->ti, px, py, rot);
        if (ov) { textImgMake(&rc->tov, o->text, fabs(o->size), o->ovColor, o->outline, sc, 1); if (rc->tov.tex) drawTexQuad(rc->tov.tex, px, py, rc->tov.w, rc->tov.h, rot, (Uint8)(oa * 255 + 0.5)); }
        return;
    }
    if (o->hasTex && o->tex.ref && o->tex.ref->tlc) { tlDraw(o, o->tex.ref, px, py, sw, sh, rot, al, ov, oa, vx, vy, vw, vh); return; }
    if (o->hasTex && o->tex.ref) {
        Img *im = o->tex.ref; TexUse keep = o->tex;
        if (o->texRot != 0 && imgLoad(im)) {   /* 돌린 텍스쳐: 돌린 그림 전체를 칸으로 */
            Img *R = rotImg(o, im); if (R) { im = R; o->tex.x1 = 0; o->tex.y1 = 0; o->tex.x2 = R->w; o->tex.y2 = R->h; }
        }
        SDL_Texture *t = imgTex(im);
        if (t) {
            SDL_Color m = col(o->color, al); texDraw(o, px, py, sw, sh, rot, t, im, m);
            if (ov) { SDL_Texture *s = imgSil(im); if (s) { SDL_Color m2 = col(o->ovColor, oa); texDraw(o, px, py, sw, sh, rot, s, im, m2); } }
        }
        o->tex = keep;
        return;
    }
    for (int pv = 0; pv < (ov ? 2 : 1); pv++) {
        SDL_Color c = pv ? col(o->ovColor, oa) : col(o->color, al);
        if (o->kind == OK_CIRCLE) fillEllipse(px, py, sw, sh, rot, c);
        else if (o->kind == OK_POLY) {
            double fx = o->scale[0] / o->pbase[0], fy = o->scale[1] / o->pbase[1];
            double (*p)[2] = jb_alloc(sizeof(double) * 2 * o->npts);
            for (int i = 0; i < o->npts; i++) { double x = px + o->pts[i][0] * fx, y = py + o->pts[i][1] * fy; if (rot) rotPt(px, py, rot, x, y, &x, &y); p[i][0] = x; p[i][1] = y; }
            fillPoly((const double (*)[2])p, o->npts, c); free(p);
        } else fillRectW(px, py, sw, sh, rot, c);
    }
}
/* mag.rotateTexture: 텍스쳐 칸 ([x1, y1] ~ [x2, y2] · 반전 포함) 을 그 각도만큼 돌린 그림 (같은 크기 · 가운데 기준 · 밖으로 나간 모서리는 잘림 · 빈 곳은 투명)
 *   오브젝트마다 하나 기억 (원본 · 칸 · 각도가 같으면 다시 만들지 않음) · 그 뒤로는 칸 = 그림 전체로 보통처럼 그림 */
static Img *rotImg(Obj *o, Img *im) {
    RC *rc = rcOf(o); Img *R = &rc->rot;
    if (R->px && rc->rk.src == im && rc->rk.x1 == o->tex.x1 && rc->rk.y1 == o->tex.y1 && rc->rk.x2 == o->tex.x2 && rc->rk.y2 == o->tex.y2 && rc->rk.ang == o->texRot) return R;
    if (R->tex) SDL_DestroyTexture(R->tex); if (R->sil) SDL_DestroyTexture(R->sil); if (R->up) SDL_DestroyTexture(R->up); imgLodFree(R); free(R->px); memset(R, 0, sizeof *R);
    double sx = fmin(o->tex.x1, o->tex.x2), sy = fmin(o->tex.y1, o->tex.y2), rw = fabs(o->tex.x2 - o->tex.x1), rh = fabs(o->tex.y2 - o->tex.y1);
    int fx = o->tex.x2 < o->tex.x1, fy = o->tex.y2 < o->tex.y1;
    int W = (int)ceil(rw), H = (int)ceil(rh); if (W < 1 || H < 1 || W > 8192 || H > 8192) return NULL;
    R->px = jb_calloc((size_t)W * H * 4); R->w = W; R->h = H; R->loaded = 1; R->path = im->path;
    double a = o->texRot * D2R, c = cos(a), sn = sin(a), cx = W / 2.0, cy = H / 2.0;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        /* 화면은 위가 + 인데 그림은 아래가 + → 시계 반대 방향으로 보이게 거꾸로 돌려 원본 자리를 찾음 */
        double dx = x + 0.5 - cx, dy = y + 0.5 - cy, ux = dx * c - dy * sn, uy = dx * sn + dy * c;
        double u = ux + cx, v = uy + cy; if (u < 0 || v < 0 || u >= rw || v >= rh) continue;
        if (fx) u = rw - u; if (fy) v = rh - v;
        int ix = (int)floor(sx + u), iy = (int)floor(sy + v); if (ix < 0 || iy < 0 || ix >= im->w || iy >= im->h) continue;
        memcpy(R->px + ((size_t)y * W + x) * 4, im->px + ((size_t)iy * im->w + ix) * 4, 4);
    }
    rc->rk.src = im; rc->rk.x1 = o->tex.x1; rc->rk.y1 = o->tex.y1; rc->rk.x2 = o->tex.x2; rc->rk.y2 = o->tex.y2; rc->rk.ang = o->texRot;
    return R;
}
static void strokeBox(Obj *o, const double *off, const double *size, SDL_Color c) {
    double w = fabs(size[0]), h = fabs(size[1]), r = o->angle * D2R;
    double cs[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}}; SDL_FPoint p[5];
    for (int i = 0; i < 5; i++) { double x = off[0] + cs[i][0] * w / 2, y = off[1] + cs[i][1] * h / 2, X = o->pos[0] + x * cos(r) - y * sin(r), Y = o->pos[1] + x * sin(r) + y * cos(r); w2s(X, Y, &p[i].x, &p[i].y); }
    SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a); SDL_RenderDrawLinesF(ren, p, 5);
}
/* ---------- 사용자 라이브러리 (JDH) 의 그리기 층 — "draw" (에디터의 JBEXT 와 같은 뜻) ----------
 *   라이브러리마다 하나 · 지울 때까지 남음 · 화면 단위
 *   놓이는 곳 (jdh_draw_layer · 그 뒤에 그리는 것부터): 0 = 자체 (오브젝트 위 · UI 아래 · 기본) · 1 = 오브젝트 (레이어 번호 n 의 오브젝트들 바로 위 — dis.setObjLayer 와 같은 번호)
 *     · 2 = UI (화면에 고정: 카메라를 따르지 않음 · 배율 1 · UI 오브젝트 위) */
enum { XD_RECT, XD_CIRCLE, XD_LINE, XD_TEXT };
enum { XW_OWN, XW_OBJ, XW_UI };
typedef struct { int k; double a[5]; char color[8]; char *text; TextImg ti; int where, ln; } XItem;
typedef struct { const char *lib; XItem *v; int n, cap; int where, ln; } XLayer;
static XLayer *XL; static int NXL;
static int XN[3];   /* 놓이는 곳마다 지금 있는 개수 */
#define XD_MAX 20000   /* 층 하나에 그릴 수 있는 것 */
extern const char *jdh__cur(void);
extern void jdh__fail(const char *fmt, ...);
extern void jdh__redraw(void);
extern int jb_hex_ok(const char *);
static XLayer *xlayer(void) {
    const char *id = jdh__cur();
    for (int i = 0; i < NXL; i++) if (!strcmp(XL[i].lib, id)) return &XL[i];
    XL = jb_realloc(XL, sizeof(XLayer) * (NXL + 1)); memset(&XL[NXL], 0, sizeof(XLayer)); XL[NXL].lib = id; return &XL[NXL++];
}
static void xcolor(const char *c, char out[8]) {
    if (!c || !jb_hex_ok(c)) jdh__fail("색은 헥스코드여야 합니다 (예: \"#ff8800\") — 받은 값: \"%s\"", c ? c : "");
    const char *h = c[0] == '#' ? c + 1 : c;
    if (strlen(h) == 3) snprintf(out, 8, "#%c%c%c%c%c%c", h[0], h[0], h[1], h[1], h[2], h[2]); else snprintf(out, 8, "#%s", h);
}
static XItem *xadd(int k, const char *color) {
    XLayer *L = xlayer();
    if (L->n >= XD_MAX) jdh__fail("그리기 층에 그린 것이 너무 많습니다 (%d개까지 · jdh_draw_clear 로 지우세요)", XD_MAX);
    if (L->n == L->cap) { L->cap = L->cap ? L->cap * 2 : 64; L->v = jb_realloc(L->v, sizeof(XItem) * L->cap); }
    XItem *it = &L->v[L->n++]; memset(it, 0, sizeof *it); it->k = k; xcolor(color, it->color); it->where = L->where; it->ln = L->ln; XN[it->where]++; jdh__redraw(); return it;
}
static void xfree(XItem *it) { free(it->text); free(it->ti.key); if (it->ti.tex) SDL_DestroyTexture(it->ti.tex); }
void jdh_draw_clear(void) { XLayer *L = xlayer(); if (!L->n) return; for (int i = 0; i < L->n; i++) { XN[L->v[i].where]--; xfree(&L->v[i]); } L->n = 0; jdh__redraw(); }
void jdh_draw_layer(int kind, int n) {
    if (kind < XW_OWN || kind > XW_UI) jdh__fail("jdh_draw_layer 의 층은 JDH_LAYER_OWN · JDH_LAYER_OBJECT · JDH_LAYER_UI 중 하나입니다 (받은 값: %d)", kind);
    XLayer *L = xlayer(); L->where = kind; L->ln = kind == XW_OBJ ? n : 0;
}
static int fin(double a, double b, double c, double d) { return isfinite(a) && isfinite(b) && isfinite(c) && isfinite(d); }
void jdh_draw_rect(double x, double y, double w, double h, const char *color) { if (!fin(x, y, w, h)) return; XItem *it = xadd(XD_RECT, color); it->a[0] = x; it->a[1] = y; it->a[2] = w; it->a[3] = h; }
void jdh_draw_circle(double x, double y, double w, double h, const char *color) { if (!fin(x, y, w, h)) return; XItem *it = xadd(XD_CIRCLE, color); it->a[0] = x; it->a[1] = y; it->a[2] = w; it->a[3] = h; }
void jdh_draw_line(double x1, double y1, double x2, double y2, double width, const char *color) { if (!fin(x1, y1, x2, y2) || !isfinite(width)) return; XItem *it = xadd(XD_LINE, color); it->a[0] = x1; it->a[1] = y1; it->a[2] = x2; it->a[3] = y2; it->a[4] = width; }
void jdh_draw_text(double x, double y, double size, const char *text, const char *color) { if (!fin(x, y, size, 0)) return; XItem *it = xadd(XD_TEXT, color); it->a[0] = x; it->a[1] = y; it->a[2] = size; it->text = jb_strdup(text ? text : ""); }
static void xdraw(XItem *it, double sc) {
    {
        SDL_Color c = col(it->color, 1); double *a = it->a;
        if (it->k == XD_RECT) fillRectW(a[0], a[1], fabs(a[2]), fabs(a[3]), 0, c);
        else if (it->k == XD_CIRCLE) fillEllipse(a[0], a[1], fabs(a[2]), fabs(a[3]), 0, c);
        else if (it->k == XD_LINE) {   /* 굵기만큼의 사각형 (끝은 자른 꼴) */
            double dx = a[2] - a[0], dy = a[3] - a[1], L = hypot(dx, dy), hw = fabs(a[4]) / 2; if (L <= 0 || hw <= 0) return;
            double nx = -dy / L * hw, ny = dx / L * hw, p[4][2] = {{a[0] + nx, a[1] + ny}, {a[2] + nx, a[3] + ny}, {a[2] - nx, a[3] - ny}, {a[0] - nx, a[1] - ny}};
            fillPoly((const double (*)[2])p, 4, c);
        } else if (it->k == XD_TEXT && it->text && *it->text) {
            textImgMake(&it->ti, it->text, fabs(a[2]), it->color, 0, sc, 0);
            if (it->ti.tex) drawTexQuad(it->ti.tex, a[0], a[1], it->ti.w, it->ti.h, 0, 255);
        }
    }
}
static void xpaint(int where, double sc) {   /* 자체 · UI 층: 라이브러리 순서 · 그린 순서대로 */
    if (!XN[where]) return;
    for (int l = 0; l < NXL; l++) for (int i = 0; i < XL[l].n; i++) if (XL[l].v[i].where == where) xdraw(&XL[l].v[i], sc);
}
/* 오브젝트 층: 레이어 번호 순 (같은 번호는 라이브러리 순서 · 그린 순서) 으로 늘어놓음 */
static XItem **XO; static int XOcap;
static int xobjList(void) {
    int n = 0;
    if (XOcap < XN[XW_OBJ]) { XOcap = XN[XW_OBJ] + 64; XO = jb_realloc(XO, sizeof(XItem *) * XOcap); }
    for (int l = 0; l < NXL; l++) for (int i = 0; i < XL[l].n; i++) if (XL[l].v[i].where == XW_OBJ) XO[n++] = &XL[l].v[i];
    for (int i = 1; i < n; i++) { XItem *x = XO[i]; int j = i - 1; while (j >= 0 && XO[j]->ln > x->ln) { XO[j + 1] = XO[j]; j--; } XO[j + 1] = x; }   /* 안정 정렬 (대개 이미 순서대로) */
    return n;
}

/* ================= obJector (3D · 0.9.2) — 모델의 삼각형을 투영해 2D 삼각형으로 그림 (깊이 버퍼 없음 · 삼각형마다 깊이 정렬) ================= */
/* 단위 큐브 (가운데 [0, 0, 0] · 한 변 1) — 부분 1 = 윗면 (+Y) · 2 = +X · 3 = -Z · 4 = -X · 5 = +Z (옆면은 위에서 볼 때 시계 반대) · 6 = 밑면
 *   면마다 [왼쪽 위, 오른쪽 위, 오른쪽 아래, 왼쪽 아래] = 밖에서 볼 때 그림이 바로 서는 차례 (윗면은 그림 위쪽 = -Z · 밑면은 +Z) */
Model3 *m3_cube(void) {
    static Model3 M; if (M.nv) return &M;
    static const double F[6][4][3] = {
        {{-.5, .5, -.5}, {.5, .5, -.5}, {.5, .5, .5}, {-.5, .5, .5}},     /* 1 위 */
        {{.5, .5, .5}, {.5, .5, -.5}, {.5, -.5, -.5}, {.5, -.5, .5}},     /* 2 +X */
        {{.5, .5, -.5}, {-.5, .5, -.5}, {-.5, -.5, -.5}, {.5, -.5, -.5}}, /* 3 -Z */
        {{-.5, .5, -.5}, {-.5, .5, .5}, {-.5, -.5, .5}, {-.5, -.5, -.5}}, /* 4 -X */
        {{-.5, .5, .5}, {.5, .5, .5}, {.5, -.5, .5}, {-.5, -.5, .5}},     /* 5 +Z */
        {{-.5, -.5, .5}, {.5, -.5, .5}, {.5, -.5, -.5}, {-.5, -.5, -.5}}  /* 6 아래 */
    };
    M.name = "cube"; M.nv = 24; M.v = jb_alloc(sizeof(double) * 3 * 24); M.np = 6; M.p = jb_calloc(sizeof(Part3) * 6);
    for (int f = 0; f < 6; f++) {
        for (int k = 0; k < 4; k++) memcpy(M.v[f * 4 + k], F[f][k], sizeof(double) * 3);
        Part3 *p = &M.p[f]; p->ntri = 2; p->t = jb_alloc(sizeof(int) * 6); p->uv = jb_alloc(sizeof(float) * 12);
        int b = f * 4;   /* (왼위, 왼아래, 오른아래) · (왼위, 오른아래, 오른위) — 밖에서 볼 때 시계 반대 */
        p->t[0][0] = b; p->t[0][1] = b + 3; p->t[0][2] = b + 2; p->t[1][0] = b; p->t[1][1] = b + 2; p->t[1][2] = b + 1;
        float u0[6] = {0, 0, 0, 1, 1, 1}, u1[6] = {0, 0, 1, 1, 1, 0}; memcpy(p->uv[0], u0, sizeof u0); memcpy(p->uv[1], u1, sizeof u1);
    }
    return &M;
}
typedef struct { SDL_Vertex v[3]; float depth; SDL_Texture *t; float ymax; int lay, seq; float cz[3]; unsigned char fr, gd, fg[3][4]; signed char df; unsigned char rt, a0, bc[3], bl, hv; float sg; float vn[3][3]; float ior; } Tri3;   /* (0.10.1) fr = GL 에서 차례가 상관없음 (1 = 불투명 · 2 = 잘라내는 텍스쳐 (투명 / 불투명뿐 · 내장 잎)) → 텍스쳐끼리 모아 한 번에 */   /* cz = 꼭짓점의 카메라 깊이 (GLManager 의 깊이 버퍼 · 원근 보정) */   /* seq = 넣은 차례 (깊이가 같으면 먼저 넣은 것부터 — 안개 덧칠이 제 면 바로 뒤에) */   /* ymax = 원래 삼각형의 가장 높은 y (세계) · lay = 바닥 층 (아래 render3d) */
/* 누르기 (can.obj.id.isMouseTouched · 버튼): 그린 앞면 삼각형 (화면 픽셀) 과 그 면 · 모델 */
typedef struct { struct Obj *face, *model; float x[3], y[3], depth, ymax; int lay; } Hit3;   /* lay = 그리는 층 (바닥은 그 위의 것보다 먼저 그리므로 누르기도 위의 것이 이김) */
static Hit3 *H3; static int nH3, capH3;
static int rhoPick(double px, double py, const Hit3 *best, Hit3 *out); static int nRHO;
void rd_drop_hits(void) { nLH = 0; nH3 = 0; nRHO = 0; }   /* 죽은 오브젝트를 놓기 전에: 지난 프레임의 링크 · 3D 누르기 기록이 그것을 가리키지 않게 */
struct Obj *rd_pick3d(double ux, double uy, struct Obj **model) {   /* 화면 단위 (가운데 0 · 위 +) → 가장 앞의 면 */
    int w, h; pixSize(&w, &h); double u = unitPx(), px = w / 2.0 + ux * u, py = h / 2.0 - uy * u; Hit3 *best = NULL;
    for (int i = 0; i < nH3; i++) {
        Hit3 *t = &H3[i]; double d1 = (px - t->x[1]) * (t->y[0] - t->y[1]) - (t->x[0] - t->x[1]) * (py - t->y[1]), d2 = (px - t->x[2]) * (t->y[1] - t->y[2]) - (t->x[1] - t->x[2]) * (py - t->y[2]), d3 = (px - t->x[0]) * (t->y[2] - t->y[0]) - (t->x[2] - t->x[0]) * (py - t->y[0]);
        int neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
        if (neg && pos) continue;
        if (!best || t->lay > best->lay || (t->lay == best->lay && t->depth < best->depth)) best = t;
    }
    static Hit3 rb_; if (rhoPick(px, py, best, &rb_)) best = &rb_;   /* (0.10.1) 붙박이 모델은 누를 때만 삼각형을 셈 */
    if (model) *model = best ? best->model : NULL;
    return best ? best->face : NULL;
}
static Tri3 *T3B; static int nT3B, capT3B; static long R3_BAT, R3_INST, R3_BK[4];   /* R3_BK = 인스턴스 묶음 · 낱 모델 · 풀 · 지형 (JDH_R3_STATS) */
static signed char T3_DF;   /* (0.10.1) LOD 디더 전환: + q = 이 삼각형은 화소의 q/16 만 (가까운 단계) · − q = 나머지 (먼 단계) · 0 = 다 — GL 에서만 */   /* GL 그리기 묶음 수 (JDH_R3_STATS) */
static Tri3 *triPush(void) { if (nT3B == capT3B) { capT3B = capT3B ? capT3B * 2 : 1024; T3B = jb_realloc(T3B, sizeof(Tri3) * capT3B); } T3B[nT3B].seq = nT3B; T3B[nT3B].df = T3_DF; memset(T3B[nT3B].fg, 0, sizeof T3B[nT3B].fg); return &T3B[nT3B++]; }
static __attribute__((unused)) int triCmp(const void *a, const void *b) { const Tri3 *A = a, *B = b; if (A->lay != B->lay) return A->lay - B->lay; float x = A->depth, y = B->depth; if (x != y) return x < y ? 1 : -1; return A->seq - B->seq; }
static int *T3O;   /* 정렬한 차례 (triSort) — 88 바이트 구조체를 두 번 옮기지 않고 번호만 */
enum { TXH = 8192 }; static unsigned long long TXK[TXH]; static int TXV[TXH], nTX;   /* 텍스쳐 → 차례 번호 (프레임마다 새로) */
static void triSort(void) {
    if (GLON) { memset(TXK, 0, sizeof TXK); nTX = 0; }
    static unsigned long long *K, *K2; static int *I, *I2, *P, capK;
    int n = nT3B; if (n > capK) { capK = n + 1024; K = jb_realloc(K, 8 * capK); K2 = jb_realloc(K2, 8 * capK); I = jb_realloc(I, sizeof(int) * capK); I2 = jb_realloc(I2, sizeof(int) * capK); P = jb_realloc(P, sizeof(int) * capK); }
    T3O = I; if (n < 2) { if (n == 1) I[0] = 0; return; }
    if (n > capK) { capK = n + 1024; K = jb_realloc(K, 8 * capK); K2 = jb_realloc(K2, 8 * capK); I = jb_realloc(I, sizeof(int) * capK); I2 = jb_realloc(I2, sizeof(int) * capK); P = jb_realloc(P, sizeof(int) * capK); }
    for (int i = 0; i < n; i++) {   /* 키 = 층 (위 32 비트) · 깊이를 거꾸로 (아래 32 비트) — 같으면 기수 정렬이 안정적이라 넣은 차례 그대로 */
        unsigned u; float f = T3B[i].depth; memcpy(&u, &f, 4); u = (u & 0x80000000u) ? ~u : (u | 0x80000000u);
        K[i] = ((unsigned long long)(unsigned)(T3B[i].lay + 0x40000000) << 32) | (unsigned)~u; I[i] = i;
        if (GLON) {   /* (0.10.1) GL (깊이 버퍼): 차례가 상관없는 불투명 삼각형은 층 안에서 먼저 · 텍스쳐끼리 모음 (그리기 호출 수 = 텍스쳐 수) · 반투명은 그 뒤에 먼 것부터 */
            const Tri3 *T = &T3B[i]; unsigned lo32 = 0x80000000u | (~u >> 1);
            if (T->fr && nTX < TXH / 2 && T->v[0].color.a == 255 && T->v[1].color.a == 255 && T->v[2].color.a == 255 && T->lay != 0x30000000) {
                unsigned long long key = ((unsigned long long)(uintptr_t)T->t << 16) | ((unsigned long long)(unsigned char)T->df << 2) | T->fr; unsigned hh = (unsigned)(((key >> 4) ^ (key >> 20)) * 2654435761u) & (TXH - 1);
                while (TXK[hh] && TXK[hh] != key) hh = (hh + 1) & (TXH - 1);
                if (!TXK[hh]) { TXK[hh] = key; TXV[hh] = nTX++; } lo32 = (unsigned)TXV[hh] & 0x7fffffffu;
            }
            K[i] = (K[i] & 0xffffffff00000000ull) | lo32;
        }
    }
    int cnt[256];
    for (int sh = 0; sh < 64; sh += 8) {
        unsigned long long a0 = K[0] >> sh & 255; int same = 1; for (int i = 1; i < n && same; i++) if ((K[i] >> sh & 255) != a0) same = 0;
        if (same) continue;
        memset(cnt, 0, sizeof cnt); for (int i = 0; i < n; i++) cnt[K[i] >> sh & 255]++;
        for (int b = 0, t = 0; b < 256; b++) { int c = cnt[b]; cnt[b] = t; t += c; }
        for (int i = 0; i < n; i++) { int d = cnt[K[i] >> sh & 255]++; K2[d] = K[i]; I2[d] = I[i]; }
        unsigned long long *tk = K; K = K2; K2 = tk; int *ti = I; I = I2; I2 = ti;
    }
    T3O = I; (void)P;
}
static float T3_YMAX; static int T3_GROUND;   /* 지금 넣는 삼각형의 ymax · 바닥이면 -1 이 아닌 바닥 번호 */
static double C3R[3], C3U[3], C3F[3], C3E[3], C3f, C3W, C3H;
/* (0.10.2 · 사용자: 「평면 반사 넣어줘」) 평평한 거울 금속: 거울 건너편 카메라로 장면을 한 번 더 그려 (MIRP) 거울 화소에 그대로 붙임
 *   MPW = 거울 평면 (세계 · n·X = d · n 은 카메라 쪽) · MPC = 같은 평면 (거울 카메라 공간 · 그 뒤쪽을 자름) · MIRO = 거울 오브젝트 · MRC = 기본 그리기의 거울 그림 */
static int MIRP, MIRON; static unsigned MRTEX; static double MPW[4], MPC[4]; static const void *MIRO; static const void *MIRS[256]; static int nMIRS;   /* (0.10.2) MIRS = 거울과 같은 평면의 금속 (같이 진짜 거울로) */
static int mirIn(const void *o) { if (o == MIRO) return 1; for (int i = 0; i < nMIRS; i++) if (MIRS[i] == o) return 1; return 0; } static uint32_t *MRC; static int MRW, MRH, MRCcap;
static inline double dot3(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void cross3(const double *a, const double *b, double *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static inline void norm3(double *a) { double L = sqrt(dot3(a, a)); if (L > 1e-12) { a[0] /= L; a[1] /= L; a[2] /= L; } }
typedef struct { double c[3]; double u, v; float l[3]; float g[4]; float fo; float wn[3]; } CV;   /* (0.10.1) g = 먼 풀 색 (RGB 0 ~ 255) + 몫 (0 ~ 1) · T3_GRS 일 때만 읽음 */   /* 카메라 공간 꼭짓점 + UV · l = 꼭짓점의 빛 (0.9.8 부드러운 음영 · T3_SM 일 때만) */
static int T3_SM; static float T3_GLA[3]; static int T3_FR;   /* T3_FR = 넣는 삼각형의 fr (지형 1 · 내장 terra/ 텍스쳐 2) */   /* (0.9.8) 부드러운 음영: 색 = 바탕색 × 꼭짓점 빛 + 발광 */
#define NEAR3 0.05
/* oje.setExRender (0.9.3c): 눈에서 EXR 넘게 떨어진 곳부터 배경색 안개가 점점 짙어짐 (3 × EXR 에서 가장 짙음 · 80%) · 텍스쳐는 거리에 따라 흐린 단계 (imgTexLod) · 덜 잘게 나눔 */
static Img *T3_IMG; static double T3_ND, T3_PX;   /* (0.10.1) T3_PX = 지금 모델의 화면 반지름 (화소 · 0 = 모름) */   /* T3_ND = 지금 모델의 가장 가까운 거리 (흐림 단계는 모델마다 하나 · 삼각형마다 바꾸면 이음매가 자글자글함) */            /* 지금 넣는 면의 텍스쳐 그림 (흐린 단계를 고를 때) */
static int EXF[3];             /* 안개 색 = 배경색 */
static double exFog(double dist) { double d = OJE_EXR; if (d <= 0 || dist <= d) return 0; double f = (dist - d) / d; return f > 1 ? 1 : f; }   /* d ~ 2d: 점점 흐려짐 · 2d 밖 = 배경색 (안 보임) */
static int T3_GASV; static int T3_GC[6];   /* SteamFunk 층을 넣는 동안: 꼭짓점마다 투명도 · 색 (CV 의 u · v) */
/* (0.10.1) 유체 투명도 (Fluwery fl.setClarity): 물속을 지난 길이 L 만큼 물색으로 — 흐림 = 1 − e^(−흡수 · L) · 카메라가 물속이면 물색 안개 */
static double WAT[8][9]; static const Model3 *WMD[8]; static int nWAT, WUND = -1, T3_WS, WTJ = -1;
static void sparkEmit(void); static int SPK_NL;   /* (0.10.2) 이번 프레임에 불꽃이 잠깐 더한 optix 빛 수 (동굴 어둠은 진짜 빛만) */
static int T3_VN;   /* (0.10.2) 넣는 꼭짓점에 세계 법선 (CV.wn) 이 있음 → 사실적 투명 · 금속 반사가 면마다가 아니라 부드럽게 */
static void rtVN(const Tri3 *T, int q, const float *P, float fx, float fy, float *nx, float *ny) {   /* (0.10.2) 꼭짓점 법선 (카메라 공간 · 눈 쪽) — 없으면 면 법선 */
    if (!T->hv) { *nx = fx; *ny = fy; return; }
    const float *w = T->vn[q]; float x = (float)(w[0] * C3R[0] + w[1] * C3R[1] + w[2] * C3R[2]), y = (float)(w[0] * C3U[0] + w[1] * C3U[1] + w[2] * C3U[2]), z = (float)(w[0] * C3F[0] + w[1] * C3F[1] + w[2] * C3F[2]), l = sqrtf(x * x + y * y + z * z);
    if (l < 1e-9f) { *nx = fx; *ny = fy; return; } x /= l; y /= l; z /= l; if (x * P[0] + y * P[1] + z * P[2] > 0) { x = -x; y = -y; } *nx = x; *ny = y;
}
static int T3_RTR, T3_RTB, T3_A0, T3_BL; static float T3_SG, T3_IOR = 1.4f; static unsigned char T3_BC[3];   /* (0.10.2) T3_BL = 더해 섞기 (opx.setObjBlend · 불꽃) */
static void rtReflU(float *o); static int rtLightsU(float *o);   /* (0.10.2) opx.setRealTransp: 이 물체 삼각형 = 사실적 투명 (1 앞면 · 2 뒷면) · SG = 흡수 계수 (1/거리) */
static double watFog(const double *c, double dist) {   /* 카메라 공간 점 c → 물 흐림 (0 ~ 1) · WTC = 그 물의 색 */
    double P[3]; for (int q = 0; q < 3; q++) P[q] = C3E[q] + c[0] * C3R[q] + c[1] * C3U[q] + c[2] * C3F[q];
    int j = WUND; double L = 0;
    if (j < 0) { for (int k = 0; k < nWAT && j < 0; k++) if (P[0] >= WAT[k][0] && P[0] <= WAT[k][1] && P[2] >= WAT[k][2] && P[2] <= WAT[k][3] && P[1] < WAT[k][4]) j = k; if (j < 0) return 0;
        double lv = WAT[j][4], dy = C3E[1] - P[1]; L = dy > 1e-9 ? dist * (lv - P[1]) / dy : dist; }
    else {   /* 물속에서: 물 밖은 수직에서 48.6° 안 (스넬의 창) 으로만 보임 — 그보다 비스듬하면 수면이 거울 (전반사) = 물만 */
        double lv = WAT[j][4], dy = P[1] - C3E[1];
        L = P[1] < lv || dy <= 0.661 * dist ? dist : dist * (lv - C3E[1]) / dy;
    }
    if (L > dist) L = dist; if (L <= 0) return 0;
    WTJ = j; return 1 - exp(-WAT[j][5] * L);
}
static int T3_GRS;   /* (0.10.1) 지형: 꼭짓점의 g (먼 풀) 를 씀 */
static void projPush(const CV *a, const CV *b, const CV *c, SDL_Color col, SDL_Texture *t, const double *uvm) {
    const CV *s[3] = {a, b, c}; double fg[3] = {0, 0, 0}, gc[3][3] = {{0}}; int fog = 0;
    if (OJE_EXR > 0 || nWAT || T3_GRS) {
        for (int i = 0; i < 3; i++) {   /* 공기 안개 f (배경색) + 물 흐림 w (물색) → 합친 흐림 a · 섞을 색 gc */
            double d = sqrt(dot3(s[i]->c, s[i]->c)), f = OJE_EXR > 0 ? exFog(d) : 0, w = nWAT && !GLON ? (WTJ = -1, watFog(s[i]->c, d)) : 0, A = 1 - (1 - w) * (1 - f);
            fg[i] = A; if (A > 0) fog = 1;
            for (int q = 0; q < 3; q++) gc[i][q] = A > 1e-6 ? (WUND >= 0 ? (w > 0 ? WAT[WTJ][6 + q] * w : 0) + EXF[q] * f * (1 - w) : (w > 0 ? WAT[WTJ][6 + q] * w * (1 - f) : 0) + EXF[q] * f) / A : EXF[q];   /* 가까운 쪽이 나중에 덮음: 물속이면 물이 · 물 밖이면 공기가 */
            if (T3_GRS && s[i]->g[3] > 0.002f) {   /* (0.10.1) 먼 풀밭: 땅 바로 위라 안개 · 물보다 먼저 — 섞을 색 = 풀색 (꼭짓점 빛) 을 안개 아래에 */
                double g = s[i]->g[3], B = 1 - (1 - g) * (1 - A), G3[3]; for (int q = 0; q < 3; q++) G3[q] = fmin(255, s[i]->g[q] * (T3_SM ? s[i]->l[q] : 1));
                for (int q = 0; q < 3; q++) gc[i][q] = (G3[q] * g * (1 - A) + (A > 1e-6 ? gc[i][q] * A : 0)) / B;
                fg[i] = A = B; fog = 1;
            }
        }
        if (fog) {   /* (0.10.1) 섞을 색이 꼭짓점마다 따로 보간되므로, 흐림이 적은 꼭짓점의 색은 삼각형의 흐린 색 쪽으로 (풀밭 가장자리에 밝은 테두리가 생기지 않게) */
            double sf = fg[0] + fg[1] + fg[2], fm = fmax(fg[0], fmax(fg[1], fg[2])), M[3] = {0, 0, 0};
            if (sf > 1e-6 && fm > 1e-6) { for (int q = 0; q < 3; q++) M[q] = (gc[0][q] * fg[0] + gc[1][q] * fg[1] + gc[2][q] * fg[2]) / sf;
                for (int i = 0; i < 3; i++) { double k = 1 - fg[i] / fm; for (int q = 0; q < 3; q++) gc[i][q] += (M[q] - gc[i][q]) * k; } }
        }
        if (t && T3_IMG && OJE_EXR > 0 && !GLON) {   /* 흐린 단계: 모델의 가장 가까운 거리 / EXR 이 2 배가 될 때마다 한 단계 · GL 의 잘라내는 잎 텍스쳐는 그대로 (흐리면 반투명 테두리가 얼룩덜룩) */
            if (T3_ND > OJE_EXR) { int L = 1 + (int)floor(log2(T3_ND / OJE_EXR)); t = imgTexLod(T3_IMG, L); }
        }
    }
    if (t && T3_IMG && !GLON && T3_PX > 0 && !(OJE_EXR > 0 && T3_ND > OJE_EXR)) {   /* (0.10.1) 기본 그리기 밉맵: 화면에서 작은 모델 (반지름 화소) 은 줄인 텍스쳐 (GL 은 밉맵이 자동) */
        int L = T3_PX < 45 ? 3 : T3_PX < 100 ? 2 : T3_PX < 200 ? 1 : 0; if (L) t = imgTexLod(T3_IMG, L);   /* (더 세게: 바위 · 먼 모델 반짝임) */
    }
    Tri3 *T = triPush(); T->bl = (unsigned char)T3_BL; T->hv = (unsigned char)(T3_VN != 0); if (T3_VN) { const CV *sv[3] = {a, b, c}; for (int q = 0; q < 3; q++) memcpy(T->vn[q], sv[q]->wn, sizeof T->vn[q]); } T->rt = (unsigned char)(T3_RTR ? (T3_RTB ? 2 : 1) : 0); T->sg = T3_SG; T->ior = T3_IOR; T->a0 = (unsigned char)T3_A0; memcpy(T->bc, T3_BC, 3); T->t = t; T->ymax = T3_YMAX; T->lay = T3_GROUND; T->depth = (float)((a->c[2] + b->c[2] + c->c[2]) / 3); T->fr = (unsigned char)(t ? T3_FR : 1);
    for (int i = 0; i < 3; i++) {
        T->v[i].position.x = (float)(C3W / 2 + C3f * s[i]->c[0] / s[i]->c[2]); T->v[i].position.y = (float)(C3H / 2 - C3f * s[i]->c[1] / s[i]->c[2]);
        SDL_Color cb = col;
        if (T3_SM) { cb.r = (Uint8)fminf(255, col.r * s[i]->l[0] + T3_GLA[0]); cb.g = (Uint8)fminf(255, col.g * s[i]->l[1] + T3_GLA[1]); cb.b = (Uint8)fminf(255, col.b * s[i]->l[2] + T3_GLA[2]); }
        SDL_Color cc = cb;
        if (fog) {   /* 색만 있으면 안개색으로 섞음 · 텍스쳐면 어둡게 한 뒤 안개색 삼각형을 덧칠 (SDL 의 곱하기만으로는 밝은 안개를 못 냄) */
            double f = fg[i];
            if (!t && !GLON) { cc.r = (Uint8)(cb.r * (1 - f) + gc[i][0] * f + 0.5); cc.g = (Uint8)(cb.g * (1 - f) + gc[i][1] * f + 0.5); cc.b = (Uint8)(cb.b * (1 - f) + gc[i][2] * f + 0.5); }
            else if (GLON) { for (int q = 0; q < 3; q++) T->fg[i][q] = (unsigned char)(gc[i][q] + 0.5); T->fg[i][3] = (unsigned char)(f * 255 + 0.5); }   /* (0.10.1) GL: 셰이더가 픽셀마다 안개색으로 섞음 (덧칠 삼각형 없음 · 잎 모양 그대로) */
            else { cc.r = (Uint8)(cb.r * (1 - f) + 0.5); cc.g = (Uint8)(cb.g * (1 - f) + 0.5); cc.b = (Uint8)(cb.b * (1 - f) + 0.5); }
        }
        if (T3_GASV) {   /* SteamFunk 층: u = 투명도 (0 ~ 1) · v = 뜨거움 (0 ~ 1) — 기본색 ↔ 뜨거운 색 */
            double h = fmax(0, fmin(1, s[i]->v)), a = fmax(0, fmin(1, s[i]->u));
            cc.r = (Uint8)(T3_GC[0] + (T3_GC[3] - T3_GC[0]) * h); cc.g = (Uint8)(T3_GC[1] + (T3_GC[4] - T3_GC[1]) * h); cc.b = (Uint8)(T3_GC[2] + (T3_GC[5] - T3_GC[2]) * h);
            if (fog) { double f = fg[i]; cc.r = (Uint8)(cc.r * (1 - f) + gc[i][0] * f); cc.g = (Uint8)(cc.g * (1 - f) + gc[i][1] * f); cc.b = (Uint8)(cc.b * (1 - f) + gc[i][2] * f); }
            cc.a = (Uint8)(a * col.a + 0.5);
        }
        if (T3_WS) {   /* 수면: 비스듬히 볼수록 진하게 (프레넬) · 바로 내려다보면 물속이 비침 */
            double e1[3], e2[3], nn[3]; for (int q = 0; q < 3; q++) { e1[q] = b->c[q] - a->c[q]; e2[q] = c->c[q] - a->c[q]; } cross3(e1, e2, nn);
            double ln = sqrt(dot3(nn, nn)) * sqrt(dot3(s[i]->c, s[i]->c)), ct = ln > 1e-12 ? fabs(dot3(nn, s[i]->c)) / ln : 1, k = 1 - ct, fr = 0.18 + 0.72 * k * k * k;
            if (T3_SM && s[i]->fo > 0) fr = fr + (1 - fr) * fmin(1, s[i]->fo * 0.5);   /* (0.10.2) 거품은 안 비침 */
            cc.a = (Uint8)(col.a * fr + 0.5);
        }
        T->v[i].color = cc;
        double u = s[i]->u, v = s[i]->v; if (uvm) { if (uvm[4]) u = 1 - u; if (uvm[5]) v = 1 - v; u = (uvm[0] + u * uvm[2]) / uvm[6]; v = (uvm[1] + v * uvm[3]) / uvm[7]; }
        T->v[i].tex_coord.x = (float)u; T->v[i].tex_coord.y = (float)v; T->cz[i] = (float)s[i]->c[2];
    }
    if (fog && t && !GLON && !T->rt) {
        Tri3 base = *T, *O = triPush(); int sq = O->seq; *O = base; O->seq = sq; O->t = NULL; O->fr = 0;
        for (int i = 0; i < 3; i++) { O->v[i].color.r = (Uint8)(gc[i][0] + 0.5); O->v[i].color.g = (Uint8)(gc[i][1] + 0.5); O->v[i].color.b = (Uint8)(gc[i][2] + 0.5); O->v[i].color.a = (Uint8)(fg[i] * base.v[i].color.a + 0.5); }   /* T 는 triPush 가 늘리면 옛 자리 — base 를 씀 */
    }
}
static CV cvLerp(const CV *a, const CV *b, double k) { CV r; r.fo = (float)(a->fo + (b->fo - a->fo) * k); for (int q = 0; q < 3; q++) { r.c[q] = a->c[q] + (b->c[q] - a->c[q]) * k; r.l[q] = (float)(a->l[q] + (b->l[q] - a->l[q]) * k); } r.u = a->u + (b->u - a->u) * k; r.v = a->v + (b->v - a->v) * k; for (int q = 0; q < 4; q++) r.g[q] = (float)(a->g[q] + (b->g[q] - a->g[q]) * k); for (int q = 0; q < 3; q++) r.wn[q] = (float)(a->wn[q] + (b->wn[q] - a->wn[q]) * k); return r; }
/* 삼각형 하나 (카메라 공간): 가까운 면 (z = NEAR3) 으로 자르고 · 텍스쳐면 화면 크기만큼 잘게 나눠 (원근을 흉내) 넣음 */
/* 잘게 나눔 (0.9.2 · 원근 기준): SDL_RenderGeometry 는 삼각형 안의 텍스쳐를 평면 그대로 펴므로 (원근 보정 없음) 가까운 쪽 · 먼 쪽 거리가 많이 다른 변을 반으로 나눔
 *   변마다 「진짜 가운데 (3D 가운데를 투영)」 와 「화면에서 두 끝의 가운데」 가 몇 픽셀 어긋나는지 (= 텍스쳐가 휘는 정도) 를 재서 1 픽셀이 넘으면 나눔 —
 *   변의 두 끝만으로 정하므로 이웃 삼각형도 같은 변을 똑같이 나눔 (틈 없음) · 색만 있는 삼각형은 깊이 순서를 위해 화면에서 60 픽셀 넘는 변도 나눔 (0.9.6b: 90 → 60 — 물통 벽과 액체 옆면이 톱니처럼 섞이던 것) · 깊이 14 · 프레임당 삼각형 한도 */
static int T3_BUDGET;
static int watEdge(const CV *p, const CV *q) {   /* (0.10.1) 변이 setClarity 액체 상자 (수면 아래) 에 걸침 → 기본 그리기는 꼭짓점마다 물 흐림을 매기므로 잘게 나눔 */
    double P[3], Q[3]; for (int k = 0; k < 3; k++) { P[k] = C3E[k] + p->c[0] * C3R[k] + p->c[1] * C3U[k] + p->c[2] * C3F[k]; Q[k] = C3E[k] + q->c[0] * C3R[k] + q->c[1] * C3U[k] + q->c[2] * C3F[k]; }
    for (int j = 0; j < nWAT; j++) if (fmax(P[0], Q[0]) >= WAT[j][0] && fmin(P[0], Q[0]) <= WAT[j][1] && fmax(P[2], Q[2]) >= WAT[j][2] && fmin(P[2], Q[2]) <= WAT[j][3] && fmin(P[1], Q[1]) < WAT[j][4]) return 1;
    return 0;
}
static double edgeNeed(const CV *p, const CV *q, int tex) {
    double px = C3f * p->c[0] / p->c[2], py = C3f * p->c[1] / p->c[2], qx = C3f * q->c[0] / q->c[2], qy = C3f * q->c[1] / q->c[2];
    double L = hypot(qx - px, qy - py), need = L / (tex ? 240.0 : 60.0);
    if (nWAT && WUND < 0 && L > 24 && watEdge(p, q) && L / 24 > need) need = L / 24;
    if (tex) {
        double mz = (p->c[2] + q->c[2]) / 2, mx = C3f * (p->c[0] + q->c[0]) / 2 / mz, my = C3f * (p->c[1] + q->c[1]) / 2 / mz;
        double err = hypot(mx - (px + qx) / 2, my - (py + qy) / 2); if (err > need) need = err;   /* 허용 1 픽셀 */
    }
    return need;
}
static void triSub(const CV *A, const CV *B, const CV *C, SDL_Color col, SDL_Texture *t, const double *uvm, int depth) {
    if (GLON) { projPush(A, B, C, col, t, uvm); T3_BUDGET++; return; }   /* GPU: 원근 보정 · 깊이 버퍼라 잘게 나눌 필요 없음 */
    double nab = edgeNeed(A, B, t != NULL), nbc = edgeNeed(B, C, t != NULL), nca = edgeNeed(C, A, t != NULL);
    double m = fmax(nab, fmax(nbc, nca));
    if (m <= 1 || depth >= 14 || T3_BUDGET > 100000) { projPush(A, B, C, col, t, uvm); T3_BUDGET++; return; }
    if (m == nab) { CV M = cvLerp(A, B, 0.5); triSub(A, &M, C, col, t, uvm, depth + 1); triSub(&M, B, C, col, t, uvm, depth + 1); }
    else if (m == nbc) { CV M = cvLerp(B, C, 0.5); triSub(A, B, &M, col, t, uvm, depth + 1); triSub(A, &M, C, col, t, uvm, depth + 1); }
    else { CV M = cvLerp(C, A, 0.5); triSub(A, B, &M, col, t, uvm, depth + 1); triSub(&M, B, C, col, t, uvm, depth + 1); }
}
static inline int cvInside(const CV *p, double hw, double hh) {   /* 가까운 면 · 시야 네 면 안쪽 (자를 것 없음) */
    double z = p->c[2], x = p->c[0] * C3f, y = p->c[1] * C3f;
    return z >= NEAR3 && x + z * hw >= 0 && -x + z * hw >= 0 && y + z * hh >= 0 && -y + z * hh >= 0;
}
static void triEmit(CV a, CV b, CV c, SDL_Color col, SDL_Texture *t, const double *uvm) {
    { double hw = C3W / 2 * 1.02, hh = C3H / 2 * 1.02;   /* 대부분의 삼각형은 통째로 안쪽 — 자르기 (복사 · 다섯 번 돌기) 없이 바로 */
      if (cvInside(&a, hw, hh) && cvInside(&b, hw, hh) && cvInside(&c, hw, hh) && (!MIRP || (MPC[3] + MPC[0] * a.c[0] + MPC[1] * a.c[1] + MPC[2] * a.c[2] >= 0 && MPC[3] + MPC[0] * b.c[0] + MPC[1] * b.c[1] + MPC[2] * b.c[2] >= 0 && MPC[3] + MPC[0] * c.c[0] + MPC[1] * c.c[1] + MPC[2] * c.c[2] >= 0))) { triSub(&a, &b, &c, col, t, uvm, 0); return; } }
    CV in[3] = {a, b, c}, out[4]; int n = 0;
    for (int i = 0; i < 3; i++) {
        const CV *p = &in[i], *q = &in[(i + 1) % 3]; int pi = p->c[2] >= NEAR3, qi = q->c[2] >= NEAR3;
        if (pi) out[n++] = *p;
        if (pi != qi) out[n++] = cvLerp(p, q, (NEAR3 - p->c[2]) / (q->c[2] - p->c[2]));
    }
    if (n < 3) return;
    /* 화면 (시야) 의 네 면으로도 자름 — 화면 밖으로 크게 뻗은 바닥 조각을 화면 밖까지 잘게 나누지 않게 (바라보는 방향에 따라 삼각형 수가 크게 달라지던 것) · 여유 2% */
    { CV buf[2][12]; int m = n; for (int i = 0; i < n; i++) buf[0][i] = out[i]; int cur = 0;
      double hw = C3W / 2 * 1.02, hh = C3H / 2 * 1.02;
      for (int k = 0; k < (MIRP ? 5 : 4) && m >= 3; k++) {   /* MIRP: 다섯째 = 거울 면 (거울 뒤쪽 물체는 비치지 않음) */
          CV *src = buf[cur], *dst = buf[cur ^ 1]; int dn = 0;
          for (int i = 0; i < m && dn < 11; i++) {
              const CV *p = &src[i], *q = &src[(i + 1) % m];
              double dp = k == 0 ? p->c[0] * C3f + p->c[2] * hw : k == 1 ? -p->c[0] * C3f + p->c[2] * hw : k == 2 ? p->c[1] * C3f + p->c[2] * hh : k == 3 ? -p->c[1] * C3f + p->c[2] * hh : MPC[3] + MPC[0] * p->c[0] + MPC[1] * p->c[1] + MPC[2] * p->c[2];
              double dq = k == 0 ? q->c[0] * C3f + q->c[2] * hw : k == 1 ? -q->c[0] * C3f + q->c[2] * hw : k == 2 ? q->c[1] * C3f + q->c[2] * hh : k == 3 ? -q->c[1] * C3f + q->c[2] * hh : MPC[3] + MPC[0] * q->c[0] + MPC[1] * q->c[1] + MPC[2] * q->c[2];
              if (dp >= 0) dst[dn++] = *p;
              if ((dp >= 0) != (dq >= 0) && dn < 12) dst[dn++] = cvLerp(p, q, dp / (dp - dq));
          }
          m = dn; cur ^= 1;
      }
      if (m < 3) return;
      for (int k = 1; k + 1 < m; k++) triSub(&buf[cur][0], &buf[cur][k], &buf[cur][k + 1], col, t, uvm, 0);
      return; }
    for (int k = 1; k + 1 < n; k++) triSub(&out[0], &out[k], &out[k + 1], col, t, uvm, 0);
}
/* 면 오브젝트의 텍스쳐 (돌린 텍스쳐 포함) · uvm = [sx, sy, rw, rh, 좌우반전, 위아래반전, 그림 폭, 그림 높이] */
static SDL_Texture *faceTex(Obj *fo, double *uvm) {
    if (!fo || !fo->hasTex || !fo->tex.ref) return NULL;
    Img *im = fo->tex.ref; TexUse T = fo->tex;
    if (fo->texRot != 0 && imgLoad(im)) { Img *R = rotImg(fo, im); if (R) { im = R; T.x1 = 0; T.y1 = 0; T.x2 = R->w; T.y2 = R->h; } }
    SDL_Texture *t = imgTexUp(im); if (!t) return NULL;
    T3_IMG = im;
    uvm[0] = fmin(T.x1, T.x2); uvm[1] = fmin(T.y1, T.y2); uvm[2] = fabs(T.x2 - T.x1); uvm[3] = fabs(T.y2 - T.y1); uvm[4] = T.x2 < T.x1; uvm[5] = T.y2 < T.y1; uvm[6] = im->w; uvm[7] = im->h;
    return t;
}
/* 점 p 에서 삼각형 abc 까지 거리의 제곱 (Ericson · 가장 가까운 점) — oje.setRenderMode("range") */
static double triDist2(const double *p, const double *a, const double *b, const double *c) {
    double ab[3], ac[3], ap[3], q[3]; for (int i = 0; i < 3; i++) { ab[i] = b[i] - a[i]; ac[i] = c[i] - a[i]; ap[i] = p[i] - a[i]; }
    double d1 = dot3(ab, ap), d2 = dot3(ac, ap);
    if (d1 <= 0 && d2 <= 0) { memcpy(q, a, sizeof q); goto out; }
    double bp[3]; for (int i = 0; i < 3; i++) bp[i] = p[i] - b[i];
    double d3 = dot3(ab, bp), d4 = dot3(ac, bp);
    if (d3 >= 0 && d4 <= d3) { memcpy(q, b, sizeof q); goto out; }
    double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) { double v = d1 / (d1 - d3); for (int i = 0; i < 3; i++) q[i] = a[i] + v * ab[i]; goto out; }
    double cp[3]; for (int i = 0; i < 3; i++) cp[i] = p[i] - c[i];
    double d5 = dot3(ab, cp), d6 = dot3(ac, cp);
    if (d6 >= 0 && d5 <= d6) { memcpy(q, c, sizeof q); goto out; }
    double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) { double w = d2 / (d2 - d6); for (int i = 0; i < 3; i++) q[i] = a[i] + w * ac[i]; goto out; }
    double va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) { double w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); for (int i = 0; i < 3; i++) q[i] = b[i] + w * (c[i] - b[i]); goto out; }
    { double den = 1 / (va + vb + vc), v = vb * den, w = vc * den; for (int i = 0; i < 3; i++) q[i] = a[i] + ab[i] * v + ac[i] * w; }
out:
    { double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}; return dot3(d, d); }
}
/* 화면 (시야) 의 네 면: 카메라 공간 점이 그 안쪽이면 ≥ 0 — oje.setRenderMode("watchable") */
static inline double frPlane(int k, const double *v) {
    double hw = C3W / 2, hh = C3H / 2;
    return k == 0 ? v[0] * C3f + v[2] * hw : k == 1 ? -v[0] * C3f + v[2] * hw : k == 2 ? v[1] * C3f + v[2] * hh : -v[1] * C3f + v[2] * hh;
}
static double G3[64]; static int nG3;   /* 이 프레임의 바닥 높이들 */
/* wakppuBall: 말랑한 3D 모델은 삼각형을 잘게 나눈 사본으로 그림 (꼭짓점이 적은 상자도 격자대로 휘게) — 모델 · 분할마다 하나 기억 */
typedef struct { Model3 *src; int n; Model3 *m; } SoftMC;
static SoftMC *SMC; static int nSMC;
static Model3 *softMesh(Model3 *md, const Soft *sf) {
    int key = sf->n * 1000000 + sf->na[0] * 10000 + sf->na[1] * 100 + sf->na[2];
    for (int i = 0; i < nSMC; i++) if (SMC[i].src == md && SMC[i].n == key) return SMC[i].m;
    int tot = 0; for (int pi = 0; pi < md->np; pi++) tot += md->p[pi].ntri;
    /* 삼각형마다 나눔 수 = 그 삼각형이 걸친 격자 칸 수 (축마다 따로: 얇은 판의 두께 쪽은 적게) — 예전엔 모든 삼각형을 가장 촘촘한 축의 2 배로 나눠 판자 하나가 삼각형 2만 개였음 */
    int *KT = jb_alloc(sizeof(int) * (tot ? tot : 1)), q0 = 0; long sum = 0; double fac = 1;
    for (int pass = 0; pass < 8; pass++) {
        q0 = 0; sum = 0;
        for (int pi = 0; pi < md->np; pi++) for (int ti = 0; ti < md->p[pi].ntri; ti++) {
            double c = 1;
            for (int e = 0; e < 3; e++) { const double *A = md->v[md->p[pi].t[ti][e]], *B = md->v[md->p[pi].t[ti][(e + 1) % 3]]; double d = 0; for (int a = 0; a < 3; a++) { double na = a < sf->dim ? (sf->na[a] > 0 ? sf->na[a] : sf->n) : 1, x = fabs(A[a] - B[a]) / sf->ext[a] * na; d = fmax(d, x); } c = fmax(c, d); }
            int k = (int)ceil(c * fac - 1e-9); if (k < 1) k = 1; if (k > 64) k = 64; KT[q0++] = k; sum += (long)k * k;
        }
        if (sum <= 40000) break; fac *= sqrt(40000.0 / sum) * 0.95;
    }
    Model3 *m = md;
    if (sum > tot && tot) {
        m = jb_calloc(sizeof(Model3)); m->name = md->name; m->np = md->np; m->p = jb_calloc(sizeof(Part3) * (md->np ? md->np : 1));
        long nvTot = 0; for (int i = 0; i < tot; i++) nvTot += (long)(KT[i] + 1) * (KT[i] + 2) / 2;
        m->v = jb_alloc(sizeof(double) * 3 * (size_t)nvTot);
        float (*uvv)[2] = jb_alloc(sizeof(float) * 2 * (65 * 66 / 2));
        int qi = 0;
        for (int pi = 0; pi < md->np; pi++) {
            Part3 *s0 = &md->p[pi], *d0 = &m->p[pi]; *d0 = *s0; long nt0 = 0; for (int ti = 0; ti < s0->ntri; ti++) nt0 += (long)KT[qi + ti] * KT[qi + ti];
            d0->t = jb_alloc(sizeof(int) * 3 * (nt0 ? nt0 : 1)); d0->uv = s0->uv ? jb_alloc(sizeof(float) * 6 * (nt0 ? nt0 : 1)) : NULL;
            int nt = 0;
            for (int ti = 0; ti < s0->ntri; ti++) {
                int k = KT[qi++];
                const double *A = md->v[s0->t[ti][0]], *B = md->v[s0->t[ti][1]], *C = md->v[s0->t[ti][2]]; int base = m->nv;
                for (int i = 0; i <= k; i++) for (int j = 0; j <= k - i; j++) {
                    double a = (double)i / k, b = (double)j / k; double *V = m->v[m->nv++];
                    for (int q = 0; q < 3; q++) V[q] = A[q] + (B[q] - A[q]) * a + (C[q] - A[q]) * b;
                    if (s0->uv) { const float *u = s0->uv[ti]; int o = m->nv - 1 - base; uvv[o][0] = (float)(u[0] + (u[2] - u[0]) * a + (u[4] - u[0]) * b); uvv[o][1] = (float)(u[1] + (u[3] - u[1]) * a + (u[5] - u[1]) * b); }
                }
                #define SIX(i, j) ((i) * (k + 1) - (i) * ((i) - 1) / 2 + (j))
                for (int i = 0; i < k; i++) for (int j = 0; j < k - i; j++) {
                    int tri[2][3] = {{SIX(i, j), SIX(i + 1, j), SIX(i, j + 1)}, {SIX(i + 1, j), SIX(i + 1, j + 1), SIX(i, j + 1)}};
                    for (int h = 0; h < (j < k - 1 - i ? 2 : 1); h++) {
                        for (int q = 0; q < 3; q++) { d0->t[nt][q] = base + tri[h][q]; if (d0->uv) { d0->uv[nt][q * 2] = uvv[tri[h][q]][0]; d0->uv[nt][q * 2 + 1] = uvv[tri[h][q]][1]; } }
                        nt++;
                    }
                }
                #undef SIX
            }
            d0->ntri = nt;
        }
        free(uvv);
    }
    free(KT);
    SMC = jb_realloc(SMC, sizeof(SoftMC) * (nSMC + 1)); SMC[nSMC].src = md; SMC[nSMC].n = key; SMC[nSMC].m = m; nSMC++;
    return m;
}
void rd_gc_caches(void) {   /* jaw.collectGarbage — 말랑한 몸 그리기 사본 (필요하면 다음 그림에서 다시 만듦) · 남는 힙을 OS 에 */
    for (int i = 0; i < nSMC; i++) {
        Model3 *m = SMC[i].m; if (m == SMC[i].src) continue;
        for (int p = 0; p < m->np; p++) { free(m->p[p].t); free(m->p[p].uv); }
        free(m->p); free(m->v); free(m->vn); free(m->uq); free(m->uqS); free(m->uqL); free(m);
    }
    free(SMC); SMC = NULL; nSMC = 0;
#if defined(__GLIBC__)
    malloc_trim(0);
#elif defined(_WIN32)
    _heapmin();
#endif
}
/* 모델 자리 (x, y, z) → 크기 → Z → X → Y 돌림 → 위치 (W) · 카메라 공간 (Cm) */
typedef struct { double s[3], P[3], cx, sx, cy, sy, cz, sz; } XF3;
static void xf3(const XF3 *f, double x, double y, double z, double *W, double *Cm) {
    double t; x *= f->s[0]; y *= f->s[1]; z *= f->s[2];
    t = x * f->cz - y * f->sz; y = x * f->sz + y * f->cz; x = t;
    t = y * f->cx - z * f->sx; z = y * f->sx + z * f->cx; y = t;
    t = x * f->cy + z * f->sy; z = -x * f->sy + z * f->cy; x = t;
    W[0] = x + f->P[0]; W[1] = y + f->P[1]; W[2] = z + f->P[2];
    double d[3] = {W[0] - C3E[0], W[1] - C3E[1], W[2] - C3E[2]}; Cm[0] = dot3(d, C3R); Cm[1] = dot3(d, C3U); Cm[2] = dot3(d, C3F);
}
/* 말랑한 몸의 격자 자리 q (0 ~ 1) → 모델 자리 (공 몸이면 정육면체를 공으로 폄 · sbOn 과 같은 식) + 그 조각의 변형 */
static void softLatP(const Soft *sf, const double *q, int comp, double *x) {
    double g[3] = {2 * q[0] - 1, 2 * q[1] - 1, 2 * q[2] - 1}, d[3];
    if (sf->ball) { double x2 = g[0] * g[0], y2 = g[1] * g[1], z2 = g[2] * g[2]; double h[3] = {g[0] * sqrt(fmax(0, 1 - y2 / 2 - z2 / 2 + y2 * z2 / 3)), g[1] * sqrt(fmax(0, 1 - z2 / 2 - x2 / 2 + z2 * x2 / 3)), g[2] * sqrt(fmax(0, 1 - x2 / 2 - y2 / 2 + x2 * y2 / 3))}; memcpy(g, h, sizeof g); }
    soft_at_c(sf, q, comp, d);
    for (int a = 0; a < 3; a++) x[a] = sf->lo[a] + (g[a] + 1) / 2 * sf->ext[a] + d[a] * sf->ext[a];
}
/* 깨진 안쪽 면: 서로 다른 조각에 속한 이웃 마디 (i, j) 사이 — 두 마디 가운데의 평면에 조각마다 하나씩 (i 쪽은 j 를 향함 · j 쪽은 i 를 향함)
   보이는 것만: 뒷면 · 아직 붙어 있어 서로 가리는 면 (두 쪽 꼭짓점이 거의 같은 자리) · 그리기 범위 밖은 넣지 않음 · 색 = 오브젝트 색을 조금 어둡게 (속살) */
/* (0.10.1) optix 빛 (opx.setLight) — 그 프레임의 풀이: 방향 (비출 모델) · 원뿔 · 닿는 거리 */
typedef struct { double p[3], c[3], s, r2, d[3], c0, c1; int spot; } OLx;
static OLx OLV[OPX_MAX]; static int nOLV; static unsigned OLKEY;
/* (0.10.2) opx.setPixeLight(1): GPU 그리기에서 해 · optix 빛을 화소마다 — 빛이 있어도 붙박이 (GPU 상주) 길을 씀 · 그림자 광선 (setRayTrace) 이 켜지면 그 빛은 원래 꼭짓점 길 */
#define PXN 16
static int PXON(void) { static int off = -1; if (off < 0) off = getenv("JDH_NOPIXEL") != NULL; return OPX_PX && OPX_SHADER && GLON && !OPX_RT && !off
; }
#define OLVX (nOLV && !PXON())
static int pxLights(float *lp, float *lc, float *ld) {   /* 눈에서 가까운 빛 PXN 개 → 셰이더 (자리 · 닿는 거리² | 색 · 세기 | 방향 · 원뿔 cos (-2 = 점광)) */
    if (!PXON() || !nOLV) return 0; int id[OPX_MAX], n = 0; double dk[OPX_MAX];
    for (int L = 0; L < nOLV; L++) { double d[3] = {OLV[L].p[0] - C3E[0], OLV[L].p[1] - C3E[1], OLV[L].p[2] - C3E[2]}; dk[L] = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) - sqrt(OLV[L].r2); id[n++] = L; }
    for (int i = 1; i < n; i++) { int x = id[i], j = i; while (j > 0 && dk[id[j - 1]] > dk[x]) { id[j] = id[j - 1]; j--; } id[j] = x; }
    if (n > PXN) n = PXN;
    for (int i = 0; i < n; i++) { const OLx *o = &OLV[id[i]];
        for (int q = 0; q < 3; q++) { lp[i * 4 + q] = (float)o->p[q]; lc[i * 4 + q] = (float)o->c[q]; ld[i * 4 + q] = (float)o->d[q]; }
        lp[i * 4 + 3] = (float)o->r2; lc[i * 4 + 3] = (float)o->s; ld[i * 4 + 3] = o->spot ? (float)o->c0 : -2.f; }
    return n;
}
static void opxFrame(void) {
    nOLV = 0; unsigned key = 2166136261u;
    for (int i = 0; i < nOPX; i++) { const OpxL *L = &OPX[i]; OLx *o = &OLV[nOLV]; memset(o, 0, sizeof *o);
        memcpy(o->p, L->p, sizeof o->p); memcpy(o->c, L->c, sizeof o->c); o->s = L->s; double r = 24 * sqrt(L->s); o->r2 = r * r;
        if (L->spot) { o->spot = 1; memcpy(o->d, L->d, sizeof o->d);
            if (L->aim[0]) { Obj *t = gfx_obj(jb_in(L->aim)); if (t && t->m3) { double d[3] = {t->pos[0] - L->p[0], t->pos[1] - L->p[1], t->m3->z - L->p[2]}, l = sqrt(dot3(d, d)); if (l > 1e-9) for (int q = 0; q < 3; q++) o->d[q] = d[q] / l; } else { o->d[0] = 0; o->d[1] = -1; o->d[2] = 0; } }
            double h = L->ang / 2 * M_PI / 180; o->c0 = cos(h); o->c1 = cos(h * 0.7); }
        const unsigned char *b = (const unsigned char *)o; for (size_t q = 0; q < sizeof *o; q++) key = (key ^ b[q]) * 16777619u;
        nOLV++; }
    OLKEY = (key ^ (unsigned)CAVE_VER * 2654435761u) | 1;
    if (getenv("JDH_OPXDBG")) { static int n_; if (n_++ < 2) for (int i = 0; i < nOLV; i++) fprintf(stderr, "[opx] %d p %.1f %.1f %.1f s %.2f c %.2f %.2f %.2f spot %d d %.2f %.2f %.2f c0 %.2f\n", i, OLV[i].p[0], OLV[i].p[1], OLV[i].p[2], OLV[i].s, OLV[i].c[0], OLV[i].c[1], OLV[i].c[2], OLV[i].spot, OLV[i].d[0], OLV[i].d[1], OLV[i].d[2], OLV[i].c0); }
}
static double opxF(const OLx *L, const double *w, const double *nn) {   /* 2.4 세기 × max(0, n·l) / (1 + d² / (16 세기)) × 끝으로 갈수록 0 (닿는 거리 24 √세기) × 원뿔 */
    double d[3] = {L->p[0] - w[0], L->p[1] - w[1], L->p[2] - w[2]}, dd = dot3(d, d); if (dd > L->r2) return 0;
    double dl = sqrt(dd), f = dl < 1e-9 ? 1 : fmax(0, dot3(nn, d) / dl); if (f <= 0) return 0;
    double k = 1 - dd / L->r2; f *= 2.4 * L->s / (1 + dd / (16 * L->s)) * k * k;
    if (L->spot && dl > 1e-9) { double ca = -dot3(d, L->d) / dl; if (ca <= L->c0) return 0; if (ca < L->c1) { double t = (ca - L->c0) / (L->c1 - L->c0); f *= t * t * (3 - 2 * t); } }
    return f;
}
/* (0.10.2 · 사용자: 「물은 현실성 극대화」) 물 겉면: 슐리크 프레넬 (물 n = 1.33 → 바로 볼 때 2 % 반사) · 하늘 (배경색) 반사 · 해 반짝임 (블린-퐁) — 꼭짓점마다 (JDH_NOWATSH=1 끔) */
static int WATSH = 1;
static double watFres(double c, double f0) { c = c < 0 ? 0 : c > 1 ? 1 : c; double k = 1 - c, k2 = k * k; return f0 + (1 - f0) * k2 * k2 * k; }
/* md->wat 1 = 유전체 (물 · 기름 · 꿀 …) · 2 = 금속 (수은: 바탕색으로 물든 하늘 반사가 대부분) · fo = 거품 (0 ~ 1 · 흰 거품은 빛을 고루 흩뿌림) */
static void watShade(const Model3 *md, const double *w, const double *n, int r, int g, int b, double li, double fo, double *l3) {
    double v[3] = {C3E[0] - w[0], C3E[1] - w[1], C3E[2] - w[2]}; norm3(v);
    double f0 = md->wf0 > 0 ? md->wf0 : 0.02, c = dot3(n, v), fr = watFres(fabs(c), f0), sk[3]; int sr, sg, sb; hexRGB(bgNow, &sr, &sg, &sb); sk[0] = sr; sk[1] = sg; sk[2] = sb;
    double sun = li > 0.04 ? fmin(1, li) : 0;   /* 굴 안 · 그늘 = 반사도 어두움 */
    double h[3] = {v[0] + CAM3.light[0], v[1] + CAM3.light[1], v[2] + CAM3.light[2]}; norm3(h);
    double nh = fmax(0, dot3(n, h)), sp = 0; if (nh > 0.85) { double kf = fr / (3 * f0); sp = (pow(nh, 260) * 7 + pow(nh, 40) * 0.3) * (kf > 1 ? 1 : 0.3 + 0.7 * kf) * sun; }   /* 날카로운 반짝임 + 넓은 번짐 */
    const int bc[3] = {r, g, b};
    for (int q = 0; q < 3; q++) { double base = bc[q] < 8 ? 8 : bc[q], env = sk[q] * (0.55 + 0.45 * sun);
        if (md->wat == 2) l3[q] = l3[q] * 0.18 + fr * env / 255 * 1.1 + sp * 2.2 * 255 / base;   /* 금속: 반사색 = 하늘 × 바탕색 */
        else l3[q] = l3[q] * (1 - fr) + fr * env / base + sp * 255 / base;
        if (fo > 0) { double fw = 0.5 * fo * (1 - 0.6 * fr); l3[q] = l3[q] * (1 - fw) + fw * 235 / base * (0.35 + 0.65 * li); }   /* 거품: 흰색 (빛 받은 만큼) */
    }
}
static void opxAdd(const double *w, const double *nn, const float *vis, double *lc) {
    for (int L = 0; L < nOLV; L++) { if (vis && vis[L] <= 0) continue; double f = opxF(&OLV[L], w, nn); if (f <= 0) continue; if (vis) f *= vis[L]; for (int q = 0; q < 3; q++) lc[q] += f * OLV[L].c[q]; }
}
/* ---- (0.10.1) opx.setRayTrace(1): 그림자 광선 — 빛 → 점 선분이 동굴 바위 · 지형 · 3D 모델 삼각형에 막히는지
   최적화 (켰을 때 기준): 빛이 닿는 거리 안의 모델만 · 균일 격자 + 3D DDA + 메일박스 · 가리개가 그대로면 격자 다시 쓰기 · 결과는 꼭짓점마다 캐시 (빛 · 가리개 · 동굴이 바뀔 때만) ---- */
typedef struct { float a[3], e1[3], e2[3]; } RTri;
static unsigned RTgen = 1; static RTri *RTT; static int RTn, RTcap; static unsigned *RTmb, RTstamp; static int *RTcs, *RTci, RTnc, RTnci, RTnciCap; static int RTg[3]; static double RTo[3], RTh; static unsigned RTKEY, SHKEY; static int DBG_SV, DBG_SL, DBG_DV, DBG_PL; static double DBG_T[4];
static void rtAdd(const double *A, const double *B, const double *C) {
    if (RTn == RTcap) { RTcap = RTcap ? RTcap * 2 : 4096; RTT = jb_realloc(RTT, sizeof(RTri) * RTcap); }
    RTri *t = &RTT[RTn++]; for (int q = 0; q < 3; q++) { t->a[q] = (float)A[q]; t->e1[q] = (float)(B[q] - A[q]); t->e2[q] = (float)(C[q] - A[q]); }
}
/* 움직이는 가리개 (최근 20 프레임 안에 자리 · 회전 · 크기가 바뀐 모델) 는 격자에 넣지 않고 따로: 공 둘레로 먼저 거른 뒤 삼각형 — 멈춘 것들의 캐시를 깨지 않음 */
typedef struct { double c[3], r, sc[3], sr; int t0, t1; } RDy;   /* c · r = 이 프레임 공 둘레 · sc · sr = 움직이는 범위 (미리 잡음) */
static unsigned DYNGEN; static int DYNON = 1;
static RDy *RDY; static int nRDY, capRDY; static RTri *RDT; static int nRDT, capRDT;
/* 바뀐 가리개 기록 (멈춘 무리에 들어오거나 나감 · 공 둘레) — 캐시는 그 둘레를 지나는 꼭짓점 · 빛만 다시 셈 (전부 다시는 빛 · 동굴이 바뀔 때만) */
typedef struct { double c[3], r; } REv; static REv REV[64]; static unsigned REVN, RTFULL; static int RTprevNos;
static void rtEvent(const double *c, double r) { REv *e = &REV[REVN % 64]; memcpy(e->c, c, sizeof e->c); e->r = r; REVN++; }
static int rtEvHits(unsigned from, const double *a, const double *b) {   /* from 뒤의 기록 중 선분 a → b 가 지나는 것이 있는지 (-1 = 너무 많음) */
    if (REVN - from > 64) return -1;
    double ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, ll = dot3(ab, ab) + 1e-12;
    for (unsigned k = from; k != REVN; k++) { const REv *e = &REV[k % 64]; double ac[3] = {e->c[0] - a[0], e->c[1] - a[1], e->c[2] - a[2]}, t = fmax(0, fmin(1, dot3(ac, ab) / ll)), d[3] = {ac[0] - ab[0] * t, ac[1] - ab[1] * t, ac[2] - ab[2] * t};
        if (dot3(d, d) < e->r * e->r) return 1; }
    return 0;
}
#define RT_STILL 300   /* ms — 이만큼 그대로면 멈춘 가리개 (격자 · 캐시) */
static void rtBuild(DrawList *dl) {
    nRDY = 0; nRDT = 0; DYNGEN = 2166136261u;
    if (!OPX_RT || !nOLV) { RTn = 0; SHKEY = OLKEY; return; }
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int L = 0; L < nOLV; L++) { double r = sqrt(OLV[L].r2); for (int q = 0; q < 3; q++) { lo[q] = fmin(lo[q], OLV[L].p[q] - r); hi[q] = fmax(hi[q], OLV[L].p[q] + r); } }
    unsigned key = 2166136261u; static Obj **OS; static int osCap; int nos = 0, joins = 0;
    for (int i = 0; i < dl->n; i++) { Obj *o = dl->v[i]; if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->off || o->alpha == 0 || o->ter || o->gas || o->m3->model->cave || o->m3->model->nv < 3) continue;
        M3 *m = o->m3; if (m->model->rad <= 0) { double r2 = 0; for (int v = 0; v < m->model->nv; v++) r2 = fmax(r2, dot3(m->model->v[v], m->model->v[v])); m->model->rad = sqrt(r2); }   /* 반지름이 없는 모델 (기본 도형 등) */
        double s3[3] = {o->scale[0], o->scale[1], m->sz}, P[3] = {o->pos[0], o->pos[1], m->z}, R = m->model->rad * fmax(fabs(s3[0]), fmax(fabs(s3[1]), fabs(s3[2])));
        int in = 1; for (int q = 0; q < 3; q++) if (P[q] + R < lo[q] || P[q] - R > hi[q]) in = 0; if (!in) continue;
        double h[10] = {P[0], P[1], P[2], s3[0], s3[1], s3[2], m->rot[0], m->rot[1], m->rot[2], (double)(size_t)m->model};
        unsigned hh = 2166136261u; const unsigned char *b = (const unsigned char *)h; for (size_t q = 0; q < sizeof h; q++) hh = (hh ^ b[q]) * 16777619u;
        int nowMs = (int)(long long)perf_now(); if (hh != m->rtH) { m->rtH = hh; m->rtStill = nowMs; }
        int mov = nowMs - m->rtStill < RT_STILL;
        if (mov && m->rtIn) { double c[3] = {m->rtS[0], m->rtS[1], m->rtS[2]}; rtEvent(c, m->rtS[3]); m->rtIn = 0; joins--; }   /* 멈춘 무리에서 나감 */
        if (!mov && !m->rtIn) { rtEvent(P, R * 1.01 + 1e-6); m->rtIn = 1; for (int q = 0; q < 3; q++) m->rtS[q] = (float)P[q]; m->rtS[3] = (float)(R * 1.01 + 1e-6); joins++; }   /* 들어옴 */
        if (mov) {   /* 움직이는 중: 따로 (이 프레임 삼각형) */
            Model3 *md = m->model; if (nRDY == capRDY) { capRDY = capRDY ? capRDY * 2 : 32; RDY = jb_realloc(RDY, sizeof(RDy) * capRDY); }
            RDy *y = &RDY[nRDY++]; memcpy(y->c, P, sizeof y->c); y->r = R * 1.01 + 1e-6; y->t0 = nRDT;
            {   /* 움직이는 범위: 지난 프레임 이동으로 앞을 내다봐 공 하나 · 벗어날 때만 다시 (그동안 그림자 꼭짓점 목록을 그대로 씀) */
                double v[3] = {P[0] - m->swP[0], P[1] - m->swP[1], P[2] - m->swP[2]}, sp = sqrt(dot3(v, v)); if (m->swR <= 0 || sp > R + 2) sp = 0, v[0] = v[1] = v[2] = 0;   /* 처음 · 순간이동은 속도 없음 */
                memcpy(m->swP, P, sizeof m->swP);
                double e[3] = {P[0] - m->swC[0], P[1] - m->swC[1], P[2] - m->swC[2]};
                if (m->swR <= 0 || sqrt(dot3(e, e)) + R * 1.01 > m->swR) {   /* 벗어남: 앞으로 갈 공 (이동 × 6 프레임 앞) 과 지금까지의 범위를 합쳐 키움 — 왔다갔다 하는 움직임은 곧 범위 안에 머묾 · 너무 커지면 (24 넘게) 새로 */
                    double nc[3], nr = R * 1.05 + fmin(sp * 12, R + 4) + 0.3; for (int q = 0; q < 3; q++) nc[q] = P[q] + v[q] * 6;
                    if (m->swR > 0) { double dd[3] = {nc[0] - m->swC[0], nc[1] - m->swC[1], nc[2] - m->swC[2]}, dl = sqrt(dot3(dd, dd));
                        if (dl + nr > m->swR) { double ur = (dl + nr + m->swR) / 2; if (ur <= 3 * R + 6) { double f = dl > 1e-12 ? (ur - m->swR) / dl : 0; for (int q = 0; q < 3; q++) nc[q] = m->swC[q] + dd[q] * f; nr = ur; } } else { memcpy(nc, m->swC, sizeof nc); nr = m->swR; } }
                    memcpy(m->swC, nc, sizeof nc); m->swR = nr; m->swG++; }
                memcpy(y->sc, m->swC, sizeof y->sc); y->sr = m->swR; DYNGEN = (DYNGEN ^ (unsigned)(size_t)m ^ m->swG * 2654435761u) * 16777619u; }
            double D = M_PI / 180, cx = cos(m->rot[0] * D), sx = sin(m->rot[0] * D), cy = cos(m->rot[1] * D), sy = sin(m->rot[1] * D), cz = cos(m->rot[2] * D), sz = sin(m->rot[2] * D);
            static double (*DV)[3]; static int dvCap; if (md->nv > dvCap) { dvCap = md->nv + 256; DV = jb_realloc(DV, sizeof(double) * 3 * dvCap); }
            for (int v = 0; v < md->nv; v++) { double x = md->v[v][0] * s3[0], yy = md->v[v][1] * s3[1], z = md->v[v][2] * s3[2], t;
                t = x * cz - yy * sz; yy = x * sz + yy * cz; x = t; t = yy * cx - z * sx; z = yy * sx + z * cx; yy = t; t = x * cy + z * sy; z = -x * sy + z * cy; x = t;
                DV[v][0] = x + P[0]; DV[v][1] = yy + P[1]; DV[v][2] = z + P[2]; }
            for (int pp = 0; pp < md->np; pp++) { Part3 *pt = &md->p[pp]; for (int t = 0; t < pt->ntri; t++) { if (nRDT == capRDT) { capRDT = capRDT ? capRDT * 2 : 1024; RDT = jb_realloc(RDT, sizeof(RTri) * capRDT); }
                RTri *T = &RDT[nRDT++]; const double *A = DV[pt->t[t][0]], *B = DV[pt->t[t][1]], *C = DV[pt->t[t][2]]; for (int q = 0; q < 3; q++) { T->a[q] = (float)A[q]; T->e1[q] = (float)(B[q] - A[q]); T->e2[q] = (float)(C[q] - A[q]); } } }
            y->t1 = nRDT; continue; }
        key = (key ^ hh) * 16777619u;
        if (nos == osCap) { osCap = osCap ? osCap * 2 : 256; OS = jb_realloc(OS, sizeof(Obj *) * osCap); } OS[nos++] = o; }
    key ^= (unsigned)nos * 2246822519u;
    if (nos != RTprevNos + joins) RTFULL++;   /* 기록되지 않은 변화 (지워짐 · 빛 범위 밖으로) → 전부 다시 */
    RTprevNos = nos;
    SHKEY = (OLKEY * 31u) ^ (RTFULL * 0x9e3779b9u) ^ 0x5bd1e995u; if (!SHKEY) SHKEY = 1;
    if (key == RTKEY && RTn) return; RTKEY = key; RTn = 0;
    static double (*WV)[3]; static int wvCap;
    double blo[3] = {1e30, 1e30, 1e30}, bhi[3] = {-1e30, -1e30, -1e30};
    for (int k = 0; k < nos; k++) { Obj *o = OS[k]; M3 *m = o->m3; Model3 *md = m->model;
        if (md->nv > wvCap) { wvCap = md->nv + 1024; WV = jb_realloc(WV, sizeof(double) * 3 * wvCap); }
        double s3[3] = {o->scale[0], o->scale[1], m->sz}, D = M_PI / 180, cx = cos(m->rot[0] * D), sx = sin(m->rot[0] * D), cy = cos(m->rot[1] * D), sy = sin(m->rot[1] * D), cz = cos(m->rot[2] * D), sz = sin(m->rot[2] * D);
        for (int v = 0; v < md->nv; v++) { double x = md->v[v][0] * s3[0], y = md->v[v][1] * s3[1], z = md->v[v][2] * s3[2], t;
            t = x * cz - y * sz; y = x * sz + y * cz; x = t; t = y * cx - z * sx; z = y * sx + z * cx; y = t; t = x * cy + z * sy; z = -x * sy + z * cy; x = t;
            WV[v][0] = x + o->pos[0]; WV[v][1] = y + o->pos[1]; WV[v][2] = z + m->z; for (int q = 0; q < 3; q++) { blo[q] = fmin(blo[q], WV[v][q]); bhi[q] = fmax(bhi[q], WV[v][q]); } }
        for (int p = 0; p < md->np; p++) { Part3 *pt = &md->p[p]; for (int t = 0; t < pt->ntri; t++) rtAdd(WV[pt->t[t][0]], WV[pt->t[t][1]], WV[pt->t[t][2]]); } }
    if (!RTn) return;
    for (int q = 0; q < 3; q++) { blo[q] = fmax(blo[q], lo[q]) - 0.01; bhi[q] = fmin(bhi[q], hi[q]) + 0.01; if (bhi[q] <= blo[q]) bhi[q] = blo[q] + 0.02; }
    double ext = fmax(bhi[0] - blo[0], fmax(bhi[1] - blo[1], bhi[2] - blo[2]));
    RTh = fmax(ext / 64, cbrt((bhi[0] - blo[0]) * (bhi[1] - blo[1]) * (bhi[2] - blo[2]) / (RTn * 2.0 + 1)));   /* 칸 하나에 삼각형 몇 개 · 한 축 64 칸까지 */
    for (int q = 0; q < 3; q++) { RTo[q] = blo[q]; RTg[q] = (int)ceil((bhi[q] - blo[q]) / RTh); if (RTg[q] < 1) RTg[q] = 1; if (RTg[q] > 64) RTg[q] = 64; }
    RTnc = RTg[0] * RTg[1] * RTg[2]; RTcs = jb_realloc(RTcs, sizeof(int) * (RTnc + 1)); memset(RTcs, 0, sizeof(int) * (RTnc + 1));
    for (int pass = 0; pass < 2; pass++) {
        if (pass) { for (int c = 0; c < RTnc; c++) RTcs[c + 1] += RTcs[c]; RTnci = RTcs[RTnc]; if (RTnci > RTnciCap) { RTnciCap = RTnci + 4096; RTci = jb_realloc(RTci, sizeof(int) * RTnciCap); } }
        static int *fill; static int fillCap; if (pass) { if (RTnc > fillCap) { fillCap = RTnc + 256; fill = jb_realloc(fill, sizeof(int) * fillCap); } memcpy(fill, RTcs, sizeof(int) * RTnc); }
        for (int t = 0; t < RTn; t++) { RTri *T = &RTT[t]; int c0[3], c1[3];
            for (int q = 0; q < 3; q++) { double a = T->a[q], b = a + T->e1[q], c = a + T->e2[q], mn = fmin(a, fmin(b, c)), mx = fmax(a, fmax(b, c));
                c0[q] = (int)floor((mn - RTo[q]) / RTh); c1[q] = (int)floor((mx - RTo[q]) / RTh); if (c0[q] < 0) c0[q] = 0; if (c1[q] >= RTg[q]) c1[q] = RTg[q] - 1; if (c1[q] < c0[q]) goto next; }
            for (int k = c0[2]; k <= c1[2]; k++) for (int j = c0[1]; j <= c1[1]; j++) for (int i = c0[0]; i <= c1[0]; i++) { int c = i + RTg[0] * (j + RTg[1] * k); if (pass) RTci[fill[c]++] = t; else RTcs[c + 1]++; }
            next:; } }
    RTmb = jb_realloc(RTmb, sizeof(unsigned) * RTn); memset(RTmb, 0, sizeof(unsigned) * RTn); RTstamp = 0; RTgen++;
}
static int rtTri(const RTri *T, const double *o, const double *d, double tmin, double tmax) {   /* Möller–Trumbore */
    double p[3] = {d[1] * T->e2[2] - d[2] * T->e2[1], d[2] * T->e2[0] - d[0] * T->e2[2], d[0] * T->e2[1] - d[1] * T->e2[0]}, det = T->e1[0] * p[0] + T->e1[1] * p[1] + T->e1[2] * p[2];
    if (fabs(det) < 1e-12) return 0; double inv = 1 / det, s[3] = {o[0] - T->a[0], o[1] - T->a[1], o[2] - T->a[2]}, u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) * inv; if (u < 0 || u > 1) return 0;
    double q[3] = {s[1] * T->e1[2] - s[2] * T->e1[1], s[2] * T->e1[0] - s[0] * T->e1[2], s[0] * T->e1[1] - s[1] * T->e1[0]}, v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * inv; if (v < 0 || u + v > 1) return 0;
    double t = (T->e2[0] * q[0] + T->e2[1] * q[1] + T->e2[2] * q[2]) * inv; return t > tmin && t < tmax;
}
static JB_TLS unsigned *tlMb, tlSt, tlMbG; static JB_TLS int tlMbN;   /* 삼각형 우편함 = 스레드마다 (그림자 광선을 여러 스레드로) */
static int rtHit(const double *a, const double *b) {   /* a = 빛 (빛 둘레 0.3 안은 무시 · 횃불 모델 안의 빛) · b = 점 (끝 0.03 무시) */
    if (!RTn) return 0;
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L = sqrt(dot3(d, d)); if (L < 0.35) return 0; for (int q = 0; q < 3; q++) d[q] /= L;
    double t0 = 0.3, t1 = L - 0.03, ta = t0, tb = t1;   /* 격자 상자와 자름 */
    for (int q = 0; q < 3; q++) { double lo = RTo[q], hi = RTo[q] + RTg[q] * RTh;
        if (fabs(d[q]) < 1e-12) { if (a[q] < lo || a[q] > hi) return 0; continue; }
        double u = (lo - a[q]) / d[q], v = (hi - a[q]) / d[q]; if (u > v) { double w = u; u = v; v = w; } if (u > ta) ta = u; if (v < tb) tb = v; }
    if (ta > tb) return 0;
    if (tlMbN < RTn || tlMbG != RTgen) { tlMb = jb_realloc(tlMb, sizeof(unsigned) * (RTn ? RTn : 1)); memset(tlMb, 0, sizeof(unsigned) * (RTn ? RTn : 1)); tlMbN = RTn; tlMbG = RTgen; tlSt = 0; }
    if (++tlSt == 0) { memset(tlMb, 0, sizeof(unsigned) * RTn); tlSt = 1; }
    unsigned *mb = tlMb, stp = tlSt;
    double p[3]; int c[3], st[3]; double tM[3], tD[3];
    for (int q = 0; q < 3; q++) { p[q] = a[q] + d[q] * (ta + 1e-9); c[q] = (int)floor((p[q] - RTo[q]) / RTh); if (c[q] < 0) c[q] = 0; if (c[q] >= RTg[q]) c[q] = RTg[q] - 1;
        st[q] = d[q] > 0 ? 1 : -1; double nb = RTo[q] + (c[q] + (d[q] > 0)) * RTh; tM[q] = fabs(d[q]) < 1e-12 ? 1e30 : (nb - a[q]) / d[q]; tD[q] = fabs(d[q]) < 1e-12 ? 1e30 : RTh / fabs(d[q]); }
    for (int guard = 0; guard < 512; guard++) {
        int cell = c[0] + RTg[0] * (c[1] + RTg[1] * c[2]);
        for (int k = RTcs[cell]; k < RTcs[cell + 1]; k++) { int t = RTci[k]; if (mb[t] == stp) continue; mb[t] = stp; if (rtTri(&RTT[t], a, d, t0, t1)) return 1; }
        int ax = tM[0] < tM[1] ? (tM[0] < tM[2] ? 0 : 2) : (tM[1] < tM[2] ? 1 : 2); if (tM[ax] > tb) break;
        c[ax] += st[ax]; if (c[ax] < 0 || c[ax] >= RTg[ax]) break; tM[ax] += tD[ax];
    }
    return 0;
}
static int rtDyn(const double *a, const double *b) {   /* 움직이는 가리개: 선분 a (빛) → b 가 공 둘레에 닿을 때만 삼각형 */
    if (!nRDY) return 0;
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L = sqrt(dot3(d, d)); if (L < 0.35) return 0; for (int q = 0; q < 3; q++) d[q] /= L;
    for (int k = 0; k < nRDY; k++) { const RDy *y = &RDY[k]; double e[3] = {y->c[0] - a[0], y->c[1] - a[1], y->c[2] - a[2]}, t = dot3(e, d); if (t < -y->r || t > L + y->r) continue;
        double c2 = dot3(e, e) - t * t; if (c2 > y->r * y->r) continue;
        for (int i = y->t0; i < y->t1; i++) if (rtTri(&RDT[i], a, d, 0.3, L - 0.03)) return 1; }
    return 0;
}
static inline float opxVb(const unsigned long long *bits, int v, int L, const double *w) {   /* 꼭짓점 v 의 빛 L 보임 = 캐시 (멈춘 것) && 움직이는 가리개 없음 */
    if (!((bits[v] >> L) & 1)) return 0;
    if (nRDY && DYNON) { double a[3], d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, l = sqrt(dot3(d, d)) + 1e-12; for (int q = 0; q < 3; q++) a[q] = w[q] + d[q] / l * 0.08; if (rtDyn(OLV[L].p, a)) return 0; }
    return 1;
}
static int opxShadow(const OLx *L, const double *p) {   /* 1 = 그림자 */
    if (nCAVES && cave_blocked(L->p, p)) return 1;
    for (int t = 0; t < nTERS; t++) { Terra *T = TERS[t]; if (T && T->o && !T->o->dead && ter_occluded(T, L->p, p)) return 1; }
    return rtHit(L->p, p);
}
static void m3vn(Model3 *md) {   /* 꼭짓점 법선 (면 법선 평균 · 한 번) */
    if (md->vn) return; md->vn = jb_calloc(sizeof(float) * 3 * (md->nv ? md->nv : 1));
    for (int pp = 0; pp < md->np; pp++) { Part3 *pt = &md->p[pp]; if (!pt->nrm) continue; for (int t = 0; t < pt->ntri; t++) for (int e = 0; e < 3; e++) for (int q = 0; q < 3; q++) md->vn[pt->t[t][e]][q] += pt->nrm[t][e * 3 + q]; }
    for (int v = 0; v < md->nv; v++) { double l = sqrt((double)md->vn[v][0] * md->vn[v][0] + (double)md->vn[v][1] * md->vn[v][1] + (double)md->vn[v][2] * md->vn[v][2]); if (l > 1e-9) for (int q = 0; q < 3; q++) md->vn[v][q] = (float)(md->vn[v][q] / l); }
}
static void m3uq(Model3 *md) {   /* 같은 자리 꼭짓점 묶기 (동굴 조각처럼 삼각형마다 꼭짓점을 따로 둔 모델 · 광선을 자리마다 한 번) */
    if (md->uq) return; int n = md->nv; md->uq = jb_alloc(sizeof(int) * (n ? n : 1)); md->uqS = jb_calloc(sizeof(int) * (n + 1)); md->uqL = jb_alloc(sizeof(int) * (n ? n : 1));
    int cap = 64; while (cap < n * 2) cap <<= 1; int *ht = jb_alloc(sizeof(int) * cap); for (int i = 0; i < cap; i++) ht[i] = -1;
    double sc = md->rad > 0 ? 1e5 / md->rad : 1e5;
    for (int v = 0; v < n; v++) { long long kx = llround(md->v[v][0] * sc), ky = llround(md->v[v][1] * sc), kz = llround(md->v[v][2] * sc);
        unsigned long long h = ((unsigned long long)kx * 73856093ull) ^ ((unsigned long long)ky * 19349663ull) ^ ((unsigned long long)kz * 83492791ull); unsigned q = (unsigned)(h ^ h >> 29) & (cap - 1);
        int r = v; while (ht[q] >= 0) { int u = ht[q]; if (llround(md->v[u][0] * sc) == kx && llround(md->v[u][1] * sc) == ky && llround(md->v[u][2] * sc) == kz) { r = u; break; } q = (q + 1) & (cap - 1); }
        if (r == v) ht[q] = v; md->uq[v] = r; md->uqS[r + 1]++; }
    free(ht);
    for (int v = 0; v < n; v++) md->uqS[v + 1] += md->uqS[v];
    int *at = jb_alloc(sizeof(int) * (n ? n : 1)); memcpy(at, md->uqS, sizeof(int) * (n ? n : 1)); for (int v = 0; v < n; v++) md->uqL[at[md->uq[v]]++] = v; free(at);   /* 무리 = uqL[uqS[r] .. uqS[r + 1]) (대표 r 이 첫째) */
}
static void opxVisGrp(const Model3 *md, int r, double (*W)[3], const double *s, int useN, unsigned long long *out) {   /* 대표 r 의 무리: 빛마다 광선 한 번 (무리 중 하나라도 빛을 향할 때만) · 꼭짓점마다 자기 법선으로 거름 */
    const int *g = md->uqL + md->uqS[r]; int ng = md->uqS[r + 1] - md->uqS[r]; const double *w = W[r];
    for (int k = 0; k < ng; k++) out[g[k]] = 0;
    for (int L = 0; L < nOLV; L++) { double d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, dd = dot3(d, d); if (dd > OLV[L].r2) continue;
        unsigned long long face = 0; int anyF = 0;   /* face 비트 = 무리 안 k 번째가 빛을 향함 (64 개까지 · 넘으면 모두) */
        for (int k = 0; k < ng; k++) { int v = g[k]; int f = !useN || d[0] * md->vn[v][0] / s[0] + d[1] * md->vn[v][1] / s[1] + d[2] * md->vn[v][2] / s[2] > 0; if (f) { anyF = 1; if (k < 64) face |= 1ull << k; } }
        if (!anyF) continue;
        double dl = sqrt(dd), a[3]; for (int q = 0; q < 3; q++) a[q] = w[q] + d[q] / (dl + 1e-12) * 0.08;
        if (opxShadow(&OLV[L], a)) continue;
        for (int k = 0; k < ng; k++) if (k >= 64 || (face >> k & 1)) out[g[k]] |= 1ull << L; }
}
typedef struct { const Model3 *md; double (*W)[3]; const double *s; int useN; unsigned long long *out; } VGx;
#define VG_S 256   /* 대표를 VG_S 갈래로 엇갈려 나눔 (광선 비용이 고르지 않아서) */
static void vgRun(void *cx, int b0, int b1) { VGx *X = cx; const Model3 *md = X->md;
    for (int b = b0; b < b1; b++) for (int v = b; v < md->nv; v += VG_S) if (md->uq[v] == v) opxVisGrp(md, v, X->W, X->s, X->useN, X->out); }
static void opxVisAll(Model3 *md, double (*W)[3], const double *s, int useN, unsigned long long *out) {   /* 모델 전체 보임 비트 · 꼭짓점이 많으면 일꾼 스레드로 */
    if (useN) m3vn(md); m3uq(md); VGx X = {md, W, s, useN, out};
    if (md->nv * nOLV < 400) vgRun(&X, 0, VG_S); else jb_pfor(VG_S, vgRun, &X, 1);
}
static void opxVisPtN(const double *w, const float *vn, float *vis) {   /* 부드러운 모델: 빛을 등진 꼭짓점 (n·l ≤ 0 → 어차피 빛 0) 은 광선 없이 0 */
    for (int L = 0; L < nOLV; L++) { double d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, dd = dot3(d, d); if (dd > OLV[L].r2 || d[0] * vn[0] + d[1] * vn[1] + d[2] * vn[2] <= 0) { vis[L] = 0; continue; }
        double dl = sqrt(dd), a[3]; for (int q = 0; q < 3; q++) a[q] = w[q] + d[q] / (dl + 1e-12) * 0.08;
        vis[L] = opxShadow(&OLV[L], a) ? 0 : 1; }
}
static void opxVisPt(const double *w, const double *n, float *vis) {   /* 점 하나의 빛마다 보임 (0 · 1) · n = 띄울 방향 (없으면 빛 쪽으로) */
    for (int L = 0; L < nOLV; L++) { double d[3] = {OLV[L].p[0] - w[0], OLV[L].p[1] - w[1], OLV[L].p[2] - w[2]}, dd = dot3(d, d); if (dd > OLV[L].r2) { vis[L] = 0; continue; }
        double dl = sqrt(dd), a[3]; for (int q = 0; q < 3; q++) a[q] = w[q] + (n ? n[q] * 0.08 : d[q] / (dl + 1e-12) * 0.08);
        vis[L] = opxShadow(&OLV[L], a) ? 0 : 1; }   /* 멈춘 가리개만 (움직이는 것은 opxVb 에서) */
}
static void opxTerVis(const Terra *T, int q, const double *w, const double *n, float *vis) {   /* 지형 꼭짓점: 빛 보임 캐시 (꼭짓점마다 열쇠 · 닿는 거리 안만 셈) */
    static struct { const Terra *T; unsigned long long *m; unsigned *k, *e; size_t n; } C[8]; int c = -1; size_t N = (size_t)T->nx * T->nz;
    for (int i = 0; i < 8; i++) if (C[i].T == T && C[i].n == N) { c = i; break; }
    if (c < 0) { for (int i = 0; i < 8; i++) if (!C[i].T || C[i].n != (size_t)C[i].T->nx * C[i].T->nz) { c = i; break; } if (c < 0) c = 0;
        free(C[c].m); free(C[c].k); free(C[c].e); C[c].T = T; C[c].n = N; C[c].m = jb_alloc(sizeof(unsigned long long) * N); C[c].k = jb_calloc(sizeof(unsigned) * N); C[c].e = jb_calloc(sizeof(unsigned) * N); }
    int redo = C[c].k[q] != SHKEY;
    if (!redo && C[c].e[q] != REVN) { for (int L = 0; L < nOLV && !redo; L++) if (rtEvHits(C[c].e[q], OLV[L].p, w)) redo = 1; if (!redo) C[c].e[q] = REVN; }
    if (redo) { C[c].e[q] = REVN; opxVisPt(w, n, vis); unsigned long long b = 0; for (int L = 0; L < nOLV; L++) if (vis[L] > 0) b |= 1ull << L; C[c].m[q] = b; C[c].k[q] = SHKEY; }
    for (int L = 0; L < nOLV; L++) vis[L] = opxVb(&C[c].m[q], 0, L, w);
}
static void fracFaces(Obj *o, const Soft *sf, const XF3 *xf, int ground, int nLO, Obj **LO) {
    int N0 = softN(sf, 0), N1 = softN(sf, 1), st[3] = {1, N0, N0 * N1}; const int *na = sf->na; int r, g, b; hexRGB(o->color, &r, &g, &b);
    int al = o->alpha >= 0 ? o->alpha : 255;
    for (int i = 0; i < sf->nn; i++) {
        int k[3] = {i % N0, (i / N0) % N1, i / (N0 * N1)};
        for (int ax = 0; ax < 3; ax++) {
            if (k[ax] >= na[ax]) continue; int j = i + st[ax], ci = sf->comp[i], cj = sf->comp[j]; if (ci == cj) continue;
            if (sf->cgone && (sf->cgone[ci] || sf->cgone[cj])) continue;   /* 사라진 조각의 안쪽 면도 뺌 (남은 쪽에 틈은 보이지 않게) */
            int b1 = (ax + 1) % 3, b2 = (ax + 2) % 3; double q[4][3];
            static const int SG[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            for (int c = 0; c < 4; c++) {
                q[c][ax] = (k[ax] + 0.5) / na[ax];
                q[c][b1] = fmin(1, fmax(0, (k[b1] + 0.5 * SG[c][0]) / na[b1])); q[c][b2] = fmin(1, fmax(0, (k[b2] + 0.5 * SG[c][1]) / na[b2]));
            }
            double WA[4][3], CA[4][3], WB[4][3], CB[4][3], x[3], gap = 0;
            for (int c = 0; c < 4; c++) {
                softLatP(sf, q[c], ci, x); xf3(xf, x[0], x[1], x[2], WA[c], CA[c]);
                softLatP(sf, q[c], cj, x); xf3(xf, x[0], x[1], x[2], WB[c], CB[c]);
                double d[3] = {WA[c][0] - WB[c][0], WA[c][1] - WB[c][1], WA[c][2] - WB[c][2]}; gap = fmax(gap, dot3(d, d));
            }
            double cell = fabs(xf->s[ax]) * sf->ext[ax] / na[ax];
            if (gap < (0.04 * cell) * (0.04 * cell)) continue;   /* 아직 붙어 있음 = 다른 조각이 가림 */
            for (int side = 0; side < 2; side++) {
                double (*Wq)[3] = side ? WB : WA, (*Cq)[3] = side ? CB : CA, np_[3], Wn[3], Cn[3], qn[3];
                int node = side ? j : i, cc = side ? cj : ci; for (int a = 0; a < 3; a++) qn[a] = (double)((node / st[a]) % softN(sf, a)) / na[a];
                softLatP(sf, qn, cc, np_); xf3(xf, np_[0], np_[1], np_[2], Wn, Cn);
                double ctr[3] = {0, 0, 0}; for (int c = 0; c < 4; c++) for (int a = 0; a < 3; a++) ctr[a] += Wq[c][a] / 4;
                double out[3] = {ctr[0] - Wn[0], ctr[1] - Wn[1], ctr[2] - Wn[2]};   /* 바깥 = 마디에서 면 쪽 */
                for (int t = 0; t < 2; t++) {
                    int ia = 0, ib = t ? 2 : 1, ic = t ? 3 : 2;
                    double e1[3], e2[3], nn[3]; for (int a = 0; a < 3; a++) { e1[a] = Wq[ib][a] - Wq[ia][a]; e2[a] = Wq[ic][a] - Wq[ia][a]; }
                    cross3(e1, e2, nn); if (dot3(nn, nn) < 1e-24) continue; norm3(nn);
                    if (dot3(nn, out) < 0) { int s_ = ib; ib = ic; ic = s_; for (int a = 0; a < 3; a++) nn[a] = -nn[a]; }
                    double toE[3] = {C3E[0] - Wq[ia][0], C3E[1] - Wq[ia][1], C3E[2] - Wq[ia][2]};
                    if (dot3(nn, toE) <= 0) continue;   /* 뒷면 */
                    if (OJE_EXR > 0 && triDist2(C3E, Wq[ia], Wq[ib], Wq[ic]) > 4 * OJE_EXR * OJE_EXR) continue;
                    if (OJE_RMODE) {
                        if (OJE_RDIST > 0 && triDist2(C3E, Wq[ia], Wq[ib], Wq[ic]) > OJE_RDIST * OJE_RDIST) continue;
                        if (OJE_RMODE == 2) {
                            int ou = Cq[ia][2] < NEAR3 && Cq[ib][2] < NEAR3 && Cq[ic][2] < NEAR3;
                            for (int kk = 0; kk < 4 && !ou; kk++) ou = frPlane(kk, Cq[ia]) < 0 && frPlane(kk, Cq[ib]) < 0 && frPlane(kk, Cq[ic]) < 0;
                            if (ou) continue;
                        }
                    }
                    double lit = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)), lc[3] = {lit, lit, lit};
                    for (int L = 0; L < nLO; L++) {
                        Obj *lo = LO[L]; if (lo == o) continue;
                        double d[3] = {lo->pos[0] - ctr[0], lo->pos[1] - ctr[1], lo->m3->z - ctr[2]}, dd = dot3(d, d), dl_ = sqrt(dd);
                        double f = dl_ < 1e-9 ? 1 : fmax(0, dot3(nn, d) / dl_); f *= lo->m3->lightK / (1 + dd / 16);
                        for (int qq = 0; qq < 3; qq++) lc[qq] += f * lo->m3->lightC[qq];
                    }
                    if (nOLV) opxAdd(ctr, nn, NULL, lc);
                    SDL_Color col = {(Uint8)fmin(255, r * 0.8 * lc[0]), (Uint8)fmin(255, g * 0.8 * lc[1]), (Uint8)fmin(255, b * 0.8 * lc[2]), (Uint8)al};
                    if (Cq[ia][2] > NEAR3 && Cq[ib][2] > NEAR3 && Cq[ic][2] > NEAR3) {
                        if (nH3 == capH3) { capH3 = capH3 ? capH3 * 2 : 256; H3 = jb_realloc(H3, sizeof(Hit3) * capH3); }
                        Hit3 *ht = &H3[nH3++]; ht->face = NULL; ht->model = o; int ix[3] = {ia, ib, ic};
                        for (int qq = 0; qq < 3; qq++) { ht->x[qq] = (float)(C3W / 2 + C3f * Cq[ix[qq]][0] / Cq[ix[qq]][2]); ht->y[qq] = (float)(C3H / 2 - C3f * Cq[ix[qq]][1] / Cq[ix[qq]][2]); }
                        ht->depth = (float)((Cq[ia][2] + Cq[ib][2] + Cq[ic][2]) / 3); ht->lay = ground; ht->ymax = (float)fmax(Wq[ia][1], fmax(Wq[ib][1], Wq[ic][1]));
                    }
                    CV A, B, Cv; memcpy(A.c, Cq[ia], sizeof A.c); memcpy(B.c, Cq[ib], sizeof B.c); memcpy(Cv.c, Cq[ic], sizeof Cv.c); A.u = A.v = B.u = B.v = Cv.u = Cv.v = 0;
                    T3_YMAX = (float)fmax(Wq[ia][1], fmax(Wq[ib][1], Wq[ic][1])); T3_GROUND = ground;
                    triEmit(A, B, Cv, col, NULL, NULL);
                }
            }
        }
    }
}
/* SteamFunk 3D 기체: 보는 방향에 가장 가까운 축으로 칸 가운데마다 자른 층 — 층 안의 사각형 (이웃 칸 가운데 넷) 을 꼭짓점마다 투명도로 넣음 (먼 것부터는 3D 정렬이 함)
 *   층 하나의 투명도 = 1 − e^(−밀도 × 짙기 × 2 / 층 수) (상자를 꿰뚫어 보면 2D 와 비슷한 짙기 · 칸 크기와 상관없음) · 거의 빈 사각형은 건너뜀 */
/* (0.9.5b) 기체를 가리는 물체: 깊이 버퍼가 없어 기체 층을 단단한 물체와 깊이로 섞어 정렬하면 큰 면 (삼각형 하나 = 깊이 하나) 과 작은 기체 칸의 차례가
   어긋나 굴뚝이 대각선으로 반쪽만 덮이는 등 깨져 보였음 → 기체는 모든 물체 다음에 그리고, 칸 가운데에서 눈까지의 선분이 불투명한 모델 (돌린 상자 · 공은 타원체) 을
   지나면 그 칸을 투명하게 함 */
typedef struct { double M[3][3], P[3], lo[3], hi[3]; int ball; } Occ3;
static Occ3 *OCC; static int nOCC, capOCC;
static void occBuild(DrawList *dl) {
    nOCC = 0;
    for (int i = 0; i < dl->n; i++) {
        Obj *o = dl->v[i]; if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->gas || o->off || (o->alpha >= 0 && o->alpha < 255)) continue;
        Model3 *md = o->m3->model; M3 *m = o->m3; if (md->nv < 1) continue;
        double s[3] = {o->scale[0], o->scale[1], m->sz}; if (s[0] == 0 || s[1] == 0 || s[2] == 0) continue;
        if (nOCC >= capOCC) { capOCC = capOCC * 2 + 32; OCC = jb_realloc(OCC, sizeof(Occ3) * capOCC); }
        Occ3 *q = &OCC[nOCC++];
        for (int a = 0; a < 3; a++) { q->lo[a] = 1e30; q->hi[a] = -1e30; }
        for (int k = 0; k < md->nv; k++) for (int a = 0; a < 3; a++) { q->lo[a] = fmin(q->lo[a], md->v[k][a]); q->hi[a] = fmax(q->hi[a], md->v[k][a]); }
        if (o->soft) for (int a = 0; a < 3; a++) { double e = 0.08 * (q->hi[a] - q->lo[a]); q->lo[a] -= e; q->hi[a] += e; }   /* 말랑한 몸은 조금 부풂 */
        q->ball = md->name && !strcmp(md->name, "sphere");
        /* 그리기: 크기 → Z → X → Y → 위치 · 거꾸로 = (w − P) 를 Y⁻¹ → X⁻¹ → Z⁻¹ → ÷ 크기 */
        double rx = m->rot[0] * D2R, ry = m->rot[1] * D2R, rz = m->rot[2] * D2R, cx = cos(rx), sx = sin(rx), cy = cos(ry), sy = sin(ry), cz = cos(rz), sz = sin(rz);
        double Yi[3][3] = {{cy, 0, -sy}, {0, 1, 0}, {sy, 0, cy}}, Xi[3][3] = {{1, 0, 0}, {0, cx, sx}, {0, -sx, cx}}, Zi[3][3] = {{cz, sz, 0}, {-sz, cz, 0}, {0, 0, 1}}, T[3][3], U[3][3];
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) { T[r][c] = 0; for (int k = 0; k < 3; k++) T[r][c] += Xi[r][k] * Yi[k][c]; }
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) { U[r][c] = 0; for (int k = 0; k < 3; k++) U[r][c] += Zi[r][k] * T[k][c]; }
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) q->M[r][c] = U[r][c] / s[r];
        q->P[0] = o->pos[0]; q->P[1] = o->pos[1]; q->P[2] = m->z;
        /* 납작한 모델 (setPlane 같은 한 겹 면) 은 뒤에서 보면 그리지 않으므로 (뒷면) 가리지도 않음 — 바닥 아래에서 올려다보면 기체가 통째로 사라졌음 */
        for (int a = 0; a < 3; a++) if (q->hi[a] - q->lo[a] <= 1e-9 * (1 + fabs(q->hi[a]))) {
            double pe[3] = {C3E[0] - q->P[0], C3E[1] - q->P[1], C3E[2] - q->P[2]}, e = q->M[a][0] * pe[0] + q->M[a][1] * pe[1] + q->M[a][2] * pe[2];
            if (e < q->lo[a]) { nOCC--; break; }
        }
    }
}
/* 눈에서 dir 쪽으로 가는 반직선이 가리는 물체에 처음 닿는 거리 (없으면 tmax) · 눈이 안에 든 물체는 셈하지 않음 · OC = 이 기체에 걸칠 수 있는 것만 */
static int *OCI; static int nOCI, capOCI;
static double occT(const double *dir, double tmax) {
    for (int n = 0; n < nOCI; n++) {
        const Occ3 *q = &OCC[OCI[n]]; double a[3], d[3], pa[3] = {C3E[0] - q->P[0], C3E[1] - q->P[1], C3E[2] - q->P[2]};
        for (int r = 0; r < 3; r++) { a[r] = q->M[r][0] * pa[0] + q->M[r][1] * pa[1] + q->M[r][2] * pa[2]; d[r] = q->M[r][0] * dir[0] + q->M[r][1] * dir[1] + q->M[r][2] * dir[2]; }
        double t0 = -1e30, t1 = 1e30;
        if (q->ball) {   /* 상자에 꼭 맞는 타원체 → 단위 공 */
            double A = 0, B = 0, C = -1; int bad = 0;
            for (int r = 0; r < 3; r++) { double h = (q->hi[r] - q->lo[r]) / 2, c = (q->hi[r] + q->lo[r]) / 2; if (h <= 0) { bad = 1; break; } double p = (a[r] - c) / h, v = d[r] / h; A += v * v; B += 2 * p * v; C += p * p; }
            if (bad || A <= 0) continue;
            double D = B * B - 4 * A * C; if (D < 0) continue;
            double sq = sqrt(D); t0 = (-B - sq) / (2 * A); t1 = (-B + sq) / (2 * A);
        } else {
            int miss = 0;
            for (int r = 0; r < 3 && !miss; r++) {
                if (fabs(d[r]) < 1e-12) { if (a[r] < q->lo[r] || a[r] > q->hi[r]) miss = 1; continue; }
                double u0 = (q->lo[r] - a[r]) / d[r], u1 = (q->hi[r] - a[r]) / d[r]; if (u0 > u1) { double t = u0; u0 = u1; u1 = t; }
                if (u0 > t0) t0 = u0; if (u1 < t1) t1 = u1; if (t0 > t1) miss = 1;
            }
            if (miss) continue;
        }
        if (t0 > 0 && t0 < tmax) tmax = t0;   /* t0 <= 0 = 눈이 안에 있거나 뒤 */
    }
    return tmax;
}
/* (0.9.5b) SteamFunk 3D 기체 = 광선 진행 (ray marching): 화면에서 기체 상자가 덮는 곳만 낮은 해상도 (화소 P × P 마다 광선 하나) 로
   눈 → 상자 안을 반 칸 걸음으로 걸으며 밀도 · 뜨거움을 세 방향 선형 보간 (주변 칸과 섞음) 해 앞에서부터 쌓음 (부동소수로 쌓고 마지막에 한 번만 8 비트) →
   선형으로 늘려 물체 다음에 그림. 예전의 칸마다 층 하나 (꼭짓점 투명도 삼각형) 는 층 가장자리 · 옅은 곳의 8 비트 투명도가 계단처럼 보였음.
   가리는 물체 (불투명한 모델 · 돌린 상자 · 공) 에 닿으면 그 광선은 거기서 멈춤 · 구간을 반 칸 안팎의 같은 걸음으로 나눠 가운데에서 잼 */
/* 기체 광선 하나 (화면 sx, sy): out = 앞곱 r g b · 투명도 · 가리개에 막힘 (1/0) · 막힌 거리 */
typedef struct { const double *lo, *hi; double cs, invcs, h, soft, sig, sigH; int hot, N0, N1, N2, S1, S2, B0, B1, B2; const unsigned char *BK; const float *D, *TT; int c0[3], c1[3]; } GasRay;
static void gasRay(const GasRay *K, double sx, double sy, float *out) {
    out[0] = out[1] = out[2] = out[3] = out[4] = out[5] = 0;
    const double *lo = K->lo, *hi = K->hi; int N0 = K->N0, N1 = K->N1, N2 = K->N2, S1 = K->S1, S2 = K->S2, B0 = K->B0, B1 = K->B1, B2 = K->B2, hot = K->hot;
    double cx = sx - C3W / 2, cy = C3H / 2 - sy, dir[3];
    for (int a = 0; a < 3; a++) dir[a] = C3F[a] * C3f + C3R[a] * cx + C3U[a] * cy;
    double L = sqrt(dot3(dir, dir)); for (int a = 0; a < 3; a++) dir[a] /= L;
    double t0 = NEAR3, t1 = 1e30;   /* 상자와 만나는 구간 */
    for (int a = 0; a < 3; a++) {
        if (fabs(dir[a]) < 1e-12) { if (C3E[a] < lo[a] || C3E[a] > hi[a]) return; continue; }
        double u0 = (lo[a] - C3E[a]) / dir[a], u1 = (hi[a] - C3E[a]) / dir[a]; if (u0 > u1) { double t = u0; u0 = u1; u1 = t; }
        if (u0 > t0) t0 = u0; if (u1 < t1) t1 = u1; if (t0 >= t1) return;
    }
    double tStop = 1e30;   /* 가리는 물체에 닿은 거리 — 바로 앞 (0.35 칸) 만 살짝 옅게 (윤곽이 딱딱하지 않게) */
    if (nOCI) { double tt = occT(dir, t1); if (tt < t1) { t1 = tt; tStop = tt; out[4] = 1; out[5] = (float)tt; } if (t1 <= t0) return; }
    double Ar = 0, Cr = 0, Cg = 0, Cb = 0, h = K->h, soft = K->soft, invcs = K->invcs;
    int ns = (int)ceil((t1 - t0) / h); if (ns < 1) ns = 1; double hs = (t1 - t0) / ns;   /* 구간을 똑같이 나눠 가운데에서 잼 (얇은 곳도 걸음 수에 따라 띄엄띄엄하지 않게) */
    for (int si = 0; si < ns && Ar < 0.995; si++) {
        double t = t0 + (si + 0.5) * hs;
        double gx = (C3E[0] + dir[0] * t - lo[0]) * invcs - 0.5, gy = (C3E[1] + dir[1] * t - lo[1]) * invcs - 0.5, gz = (C3E[2] + dir[2] * t - lo[2]) * invcs - 0.5;
        if (gx < -0.5) gx = -0.5; if (gy < -0.5) gy = -0.5; if (gz < -0.5) gz = -0.5;
        int bi = (int)(gx + 0.5) >> 2, bj = (int)(gy + 0.5) >> 2, bk = (int)(gz + 0.5) >> 2;
        if (bi >= B0) bi = B0 - 1; if (bj >= B1) bj = B1 - 1; if (bk >= B2) bk = B2 - 1;
        if (!K->BK[bi + B0 * (bj + B1 * bk)]) continue;
        int i0 = (int)floor(gx), j0 = (int)floor(gy), k0 = (int)floor(gz); double fx = gx - i0, fy = gy - j0, fz = gz - k0;
        if (i0 < 0) { i0 = 0; fx = 0; } else if (i0 > N0 - 2) { i0 = N0 - 2; fx = fmin(1, gx - i0); }
        if (j0 < 0) { j0 = 0; fy = 0; } else if (j0 > N1 - 2) { j0 = N1 - 2; fy = fmin(1, gy - j0); }
        if (k0 < 0) { k0 = 0; fz = 0; } else if (k0 > N2 - 2) { k0 = N2 - 2; fz = fmin(1, gz - k0); }
        int c = i0 + S1 * j0 + S2 * k0;
        double ex = 1 - fx, ey = 1 - fy, ez = 1 - fz, w[8] = {ex * ey * ez, fx * ey * ez, ex * fy * ez, fx * fy * ez, ex * ey * fz, fx * ey * fz, ex * fy * fz, fx * fy * fz};
        int o8[8] = {c, c + 1, c + S1, c + S1 + 1, c + S2, c + S2 + 1, c + S2 + S1, c + S2 + S1 + 1};
        double dd = 0, TT8 = 0; for (int e = 0; e < 8; e++) { dd += w[e] * K->D[o8[e]]; if (hot) TT8 += w[e] * K->TT[o8[e]]; }
        double ext = dd * K->sig; if (hot && TT8 > 0.05) ext += K->sigH * fmin(1, TT8);
        if (ext <= 1e-6) continue;
        if (t > tStop - soft) { double x = (tStop - t) / soft; ext *= x * x; }
        double a = 1 - exp(-ext * hs); if (OJE_EXR > 0) a *= 1 - exFog(t);
        double hh = hot ? fmin(1, TT8 * 1.2) : 0, wgt = (1 - Ar) * a;
        Cr += wgt * (K->c0[0] + (K->c1[0] - K->c0[0]) * hh); Cg += wgt * (K->c0[1] + (K->c1[1] - K->c0[1]) * hh); Cb += wgt * (K->c0[2] + (K->c1[2] - K->c0[2]) * hh); Ar += wgt;
    }
    out[0] = (float)Cr; out[1] = (float)Cg; out[2] = (float)Cb; out[3] = (float)Ar;
}
typedef struct { SDL_Texture *t; int w, h; float *buf; int cap; } GasRT;
static void gasDraw3(Obj *o) {
    Gas *g = o->gas; int N0 = g->N[0], N1 = g->N[1], N2 = g->N[2]; if (N0 < 2 || N1 < 2 || N2 < 2) return;
    double cs = g->cs, lo[3] = {g->lo[0], g->lo[1], g->lo[2]}, hi[3] = {lo[0] + N0 * cs, lo[1] + N1 * cs, lo[2] + N2 * cs};
    /* 화면에서 상자가 덮는 곳 */
    double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30, zfar = 0; int behind = 0;
    for (int k = 0; k < 8; k++) {
        double W[3] = {k & 1 ? hi[0] : lo[0], k & 2 ? hi[1] : lo[1], k & 4 ? hi[2] : lo[2]}, d[3] = {W[0] - C3E[0], W[1] - C3E[1], W[2] - C3E[2]};
        double cx = dot3(d, C3R), cy = dot3(d, C3U), cz = dot3(d, C3F); if (cz > zfar) zfar = cz;
        if (cz < NEAR3) { behind = 1; continue; }
        double sx = C3W / 2 + C3f * cx / cz, sy = C3H / 2 - C3f * cy / cz;
        x0 = fmin(x0, sx); x1 = fmax(x1, sx); y0 = fmin(y0, sy); y1 = fmax(y1, sy);
    }
    if (zfar < NEAR3) return;
    if (behind) { x0 = 0; y0 = 0; x1 = C3W; y1 = C3H; }
    x0 = fmax(0, floor(x0)); y0 = fmax(0, floor(y0)); x1 = fmin(C3W, ceil(x1)); y1 = fmin(C3H, ceil(y1));
    if (x1 - x0 < 1 || y1 - y0 < 1) return;
    double area = (x1 - x0) * (y1 - y0); int P = (int)ceil(sqrt(area / 9000.0)); if (P < 3) P = 3;   /* 광선 ≤ 약 9천 (기체는 흐릿해 낮은 해상도를 늘려도 티가 안 남) */
    int bw = (int)ceil((x1 - x0) / P) + 1, bh = (int)ceil((y1 - y0) / P) + 1;
    /* 이 기체에 걸칠 수 있는 가리개만 (카메라 공간 둘레 구 · 상자보다 멀면 뺌) */
    nOCI = 0;
    for (int i = 0; i < nOCC; i++) {
        const Occ3 *q = &OCC[i]; double c[3], r = 0;
        for (int a = 0; a < 3; a++) c[a] = (q->lo[a] + q->hi[a]) / 2;
        /* 둘레 구: 모델 공간 상자 반대각선 × 크기 (M 의 역 = 크기 · 회전) — 세계 반지름은 상자 모서리를 세계로 보낸 것의 최대 */
        double Mi[3][3], det = q->M[0][0] * (q->M[1][1] * q->M[2][2] - q->M[1][2] * q->M[2][1]) - q->M[0][1] * (q->M[1][0] * q->M[2][2] - q->M[1][2] * q->M[2][0]) + q->M[0][2] * (q->M[1][0] * q->M[2][1] - q->M[1][1] * q->M[2][0]);
        if (fabs(det) < 1e-18) continue;
        Mi[0][0] = (q->M[1][1] * q->M[2][2] - q->M[1][2] * q->M[2][1]) / det; Mi[0][1] = (q->M[0][2] * q->M[2][1] - q->M[0][1] * q->M[2][2]) / det; Mi[0][2] = (q->M[0][1] * q->M[1][2] - q->M[0][2] * q->M[1][1]) / det;
        Mi[1][0] = (q->M[1][2] * q->M[2][0] - q->M[1][0] * q->M[2][2]) / det; Mi[1][1] = (q->M[0][0] * q->M[2][2] - q->M[0][2] * q->M[2][0]) / det; Mi[1][2] = (q->M[0][2] * q->M[1][0] - q->M[0][0] * q->M[1][2]) / det;
        Mi[2][0] = (q->M[1][0] * q->M[2][1] - q->M[1][1] * q->M[2][0]) / det; Mi[2][1] = (q->M[0][1] * q->M[2][0] - q->M[0][0] * q->M[2][1]) / det; Mi[2][2] = (q->M[0][0] * q->M[1][1] - q->M[0][1] * q->M[1][0]) / det;
        double wc[3]; for (int a = 0; a < 3; a++) wc[a] = q->P[a] + Mi[a][0] * c[0] + Mi[a][1] * c[1] + Mi[a][2] * c[2];
        for (int k = 0; k < 8; k++) { double e[3] = {(k & 1 ? q->hi[0] : q->lo[0]) - c[0], (k & 2 ? q->hi[1] : q->lo[1]) - c[1], (k & 4 ? q->hi[2] : q->lo[2]) - c[2]}, w[3];
            for (int a = 0; a < 3; a++) w[a] = Mi[a][0] * e[0] + Mi[a][1] * e[1] + Mi[a][2] * e[2]; r = fmax(r, sqrt(dot3(w, w))); }
        double d[3] = {wc[0] - C3E[0], wc[1] - C3E[1], wc[2] - C3E[2]}, cz = dot3(d, C3F);
        if (cz - r > zfar) continue;   /* 상자보다 멂 */
        if (cz - r > NEAR3) {   /* 화면에서 기체 칸과 겹치지 않으면 뺌 */
            double sx = C3W / 2 + C3f * dot3(d, C3R) / cz, sy = C3H / 2 - C3f * dot3(d, C3U) / cz, sr = r * C3f / (cz - r);
            if (sx + sr < x0 || sx - sr > x1 || sy + sr < y0 || sy - sr > y1) continue;
        }
        if (nOCI >= capOCI) { capOCI = capOCI * 2 + 32; OCI = jb_realloc(OCI, sizeof(int) * capOCI); }
        OCI[nOCI++] = i;
    }
    /* 빈 곳 건너뛰기: 4 × 4 × 4 칸 덩어리마다 보이는 것이 있는지 */
    int B0 = (N0 + 3) >> 2, B1 = (N1 + 3) >> 2, B2 = (N2 + 3) >> 2, nB = B0 * B1 * B2, n = N0 * N1 * N2;
    static unsigned char *BK; static int capBK; if (nB > capBK) { capBK = nB; BK = jb_realloc(BK, capBK); }
    memset(BK, 0, nB);
    int hot = g->hasHot, S1 = N0, S2 = N0 * N1;
    /* 그리기용 밀도 · 뜨거움 = 세 축으로 [1 2 1] 흐림 (칸 무늬가 보이지 않게) × 상자 면 가까이에서 0 으로 (상자 경계가 곧은 선 · 네모로 잘려 보이지 않게) */
    static float *RD, *RT2, *TMP; static int capR; if (n > capR) { capR = n; RD = jb_realloc(RD, sizeof(float) * n); RT2 = jb_realloc(RT2, sizeof(float) * n); TMP = jb_realloc(TMP, sizeof(float) * n); }
    {
        /* 몸에 막힌 칸은 밀도 0 이라 보간하면 물체 앞 한 칸이 비어 물체 둘레에 곧은 껍질 (결계) 처럼 보였음 → 막힌 칸을 둘레 열린 칸의 평균으로 채운 사본을 흐림 */
        const float *src[2] = {g->d, g->T};
        if (g->sol) {
            static float *FD, *FT; static int capF; if (n > capF) { capF = n; FD = jb_realloc(FD, sizeof(float) * n); FT = jb_realloc(FT, sizeof(float) * n); }
            memcpy(FD, g->d, sizeof(float) * n); if (hot) memcpy(FT, g->T, sizeof(float) * n);
            int NN0[3] = {N0, N1, N2}, SS0[3] = {1, S1, S2};
            for (int c = 0; c < n; c++) if (g->sol[c]) {
                int cc[3] = {c % N0, (c / N0) % N1, c / S2}; float sd = 0, sT = 0; int m = 0;
                for (int e = 0; e < 6; e++) { int a = e >> 1, sg = (e & 1) ? 1 : -1; if (cc[a] + sg < 0 || cc[a] + sg >= NN0[a]) continue; int q = c + sg * SS0[a]; if (g->sol[q]) continue; sd += g->d[q]; sT += g->T[q]; m++; }
                FD[c] = m ? sd / m : 0; if (hot) FT[c] = m ? sT / m : 0;
            }
            src[0] = FD; src[1] = FT;
        }
        float *dst[2] = {RD, RT2}; int NN[3] = {N0, N1, N2}, SS[3] = {1, S1, S2};
        for (int f = 0; f < (hot ? 2 : 1); f++) {
            const float *in = src[f]; float *outs[3] = {TMP, dst[f], TMP};   /* x: 원본 → TMP · y: TMP → 결과 · z: 결과 → TMP → 결과 */
            for (int a = 0; a < 3; a++) {
                float *out = outs[a]; int S = SS[a], NA = NN[a];
                for (int c = 0; c < n; c++) { int ia = (c / S) % NA; float l = ia > 0 ? in[c - S] : in[c], r = ia + 1 < NA ? in[c + S] : in[c]; out[c] = 0.25f * l + 0.5f * in[c] + 0.25f * r; }
                in = out;
            }
            memcpy(dst[f], TMP, sizeof(float) * n);
        }
        double fade = 2.0;   /* 칸 */
        for (int c = 0; c < n; c++) {
            int i = c % N0, j = (c / N0) % N1, k = c / S2; double m = 1;
            int e[3] = {i < N0 - 1 - i ? i : N0 - 1 - i, j < N1 - 1 - j ? j : N1 - 1 - j, k < N2 - 1 - k ? k : N2 - 1 - k};
            for (int a = 0; a < 3; a++) if (e[a] < fade) { double x = (e[a] + 0.5) / (fade + 0.5); m *= x * x * (3 - 2 * x); }
            RD[c] *= (float)m; if (hot) RT2[c] *= (float)m;
        }
    }
    const float *D = RD, *TT = RT2;
    for (int c = 0; c < n; c++) if (D[c] > 1e-4f || (hot && TT[c] > 0.05f)) {
        int i = c % N0, j = (c / N0) % N1, k = c / S2;
        /* 보간은 옆 칸까지 번지므로 둘레 덩어리도 */
        for (int dk = -1; dk <= 1; dk++) for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++) {
            int a = (i + di) >> 2, b = (j + dj) >> 2, e = (k + dk) >> 2; if (i + di < 0 || j + dj < 0 || k + dk < 0 || a >= B0 || b >= B1 || e >= B2) continue;
            BK[a + B0 * (b + B1 * e)] = 1;
        }
    }
    int r0, g0, b0, r1, g1, b1; hexRGB(g->color, &r0, &g0, &b0); if (hot) hexRGB(g->hot, &r1, &g1, &b1); else { r1 = r0; g1 = g0; b1 = b0; }
    int ax = 0; for (int a = 1; a < 3; a++) if (fabs(C3F[a]) > fabs(C3F[ax])) ax = a;
    double depthAx = g->N[ax] * cs;   /* 예전과 같은 짙기: 보는 축 상자 두께를 지나면 광학 깊이 2 × 짙기 × 밀도 */
    double sigH = hot ? 0.35 * 8.0 / depthAx : 0;
    GasRay K = {lo, hi, cs, 1.0 / cs, cs * 0.9, cs * 0.35, g->opac * 2.0 / depthAx, sigH, hot, N0, N1, N2, S1, S2, B0, B1, B2, BK, D, TT, {r0, g0, b0}, {r1, g1, b1}};
    /* 1) 낮은 해상도: 텍셀마다 앞곱 색 (premultiplied) · 투명도 + 가리개에 막혔는지 · 막힌 거리 */
    static float *LF; static int capLF; if (bw * bh * 6 > capLF) { capLF = bw * bh * 6; LF = jb_realloc(LF, sizeof(float) * capLF); }
    int anyPix = 0;
    for (int py = 0; py < bh; py++) for (int px = 0; px < bw; px++) {
        float *f = LF + ((size_t)py * bw + px) * 6;
        gasRay(&K, x0 + (px + 0.5) * P, y0 + (py + 0.5) * P, f); if (f[3] > 1e-3f) anyPix = 1;
    }
    if (!anyPix) return;
    /* 2) 가리개 윤곽 (이웃 텍셀과 막힘 여부 · 막힌 거리가 다름) — 여기를 낮은 해상도로 늘리면 물체 둘레가 계단 · 네모 덩어리로 깨져 보였음 (0.9.6a) */
    static unsigned char *EG; static int capEG; if (bw * bh > capEG) { capEG = bw * bh; EG = jb_realloc(EG, capEG); }
    memset(EG, 0, bw * bh); int anyEdge = 0; double dT = cs * 1.5;
    for (int py = 0; py < bh; py++) for (int px = 0; px < bw; px++) {
        const float *f = LF + ((size_t)py * bw + px) * 6;
        for (int e = 0; e < 2; e++) { int nx = px + (e == 0), ny = py + (e == 1); if (nx >= bw || ny >= bh) continue;
            const float *q = LF + ((size_t)ny * bw + nx) * 6;
            if (fabsf(f[3] - q[3]) < 0.03f) continue;   /* 기체 짙기가 거의 같으면 (둘 다 빔 · 바닥처럼 매끈히 이어진 가리개) 늘려도 티 안 남 */
            if ((f[4] > 0) != (q[4] > 0) || (f[4] > 0 && fabs(f[5] - q[5]) > dT)) { EG[py * bw + px] = EG[ny * bw + nx] = 1; anyEdge = 1; } }
    }
    static GasRT RT;   /* 기체 여럿이면 차례로 다시 씀 (그리기 명령은 바로 나감) */
    int U = anyEdge ? (P + 2) / 4 : P; if (U < 1) U = 1;   /* 윤곽이 있으면 화소 U 마다 (P 3 → 1 · 16 → 4) · 없으면 예전처럼 낮은 해상도를 늘림 */
    int ow = anyEdge ? (int)ceil((x1 - x0) / U) : bw, oh = anyEdge ? (int)ceil((y1 - y0) / U) : bh;
    static unsigned char *PX; static int capPX; if (ow * oh * 4 > capPX) { capPX = ow * oh * 4; PX = jb_realloc(PX, capPX); }
    if (!anyEdge) {
        for (int i = 0; i < bw * bh; i++) { const float *f = LF + (size_t)i * 6; unsigned char *out = PX + (size_t)i * 4;
            if (f[3] < 1e-3f) { out[0] = out[1] = out[2] = out[3] = 0; continue; }
            out[0] = (unsigned char)fmin(255, f[0] / f[3] + 0.5); out[1] = (unsigned char)fmin(255, f[1] / f[3] + 0.5); out[2] = (unsigned char)fmin(255, f[2] / f[3] + 0.5); out[3] = (unsigned char)fmin(255, f[3] * 255 + 0.5); }
        /* 둘레 화소의 색을 이웃의 색으로 (투명한 화소가 검은색이라 늘릴 때 가장자리가 거뭇해지지 않게) */
        for (int py = 0; py < bh; py++) for (int px = 0; px < bw; px++) {
            unsigned char *q = PX + ((size_t)py * bw + px) * 4; if (q[3]) continue;
            for (int e = 0; e < 4; e++) { int nx = px + (e == 0) - (e == 1), ny = py + (e == 2) - (e == 3); if (nx < 0 || ny < 0 || nx >= bw || ny >= bh) continue;
                unsigned char *r = PX + ((size_t)ny * bw + nx) * 4; if (r[3]) { q[0] = r[0]; q[1] = r[1]; q[2] = r[2]; break; } }
        }
    } else {
        /* 3) 화소 U 마다: 둘레 텍셀 넷이 윤곽이 아니면 앞곱 색을 이중 선형 보간 · 윤곽이면 그 자리에서 광선을 다시 쏨 (윤곽 띠만이라 광선 수는 조금 늘어남) */
        static float *FO; static unsigned char *OF; static int capFO; if (ow * oh > capFO) { capFO = ow * oh; FO = jb_realloc(FO, sizeof(float) * 4 * capFO); OF = jb_realloc(OF, capFO); }
        /* 열 · 줄마다 둘레 텍셀 · 비율을 미리 (화소마다 floor · 나눗셈 없이) */
        static int *XI; static float *XF; static int capX; int mx = ow > oh ? ow : oh; if (mx > capX) { capX = mx; XI = jb_realloc(XI, sizeof(int) * 2 * capX); XF = jb_realloc(XF, sizeof(float) * 2 * capX); }
        int *YI = XI + capX; float *YF = XF + capX;
        for (int q = 0; q < 2; q++) { int n2 = q ? oh : ow, nb = q ? bh : bw; int *I = q ? YI : XI; float *F = q ? YF : XF;
            for (int k = 0; k < n2; k++) { double u = ((k + 0.5) * U) / P - 0.5; int i0 = (int)floor(u); double f = u - i0;
                if (i0 > nb - 2) { i0 = nb - 2; f = 1; } if (i0 < 0) { i0 = 0; f = 0; } I[k] = i0; F[k] = (float)f; } }
        for (int oy = 0; oy < oh; oy++) {
            int j0 = YI[oy], j1 = j0 + 1 < bh ? j0 + 1 : j0; float fy = YF[oy];
            const float *R0 = LF + (size_t)j0 * bw * 6, *R1 = LF + (size_t)j1 * bw * 6; const unsigned char *E0 = EG + j0 * bw, *E1 = EG + j1 * bw;
            for (int ox = 0; ox < ow; ox++) {
                int i0 = XI[ox], i1 = i0 + 1 < bw ? i0 + 1 : i0; float fx = XF[ox]; size_t oi = (size_t)oy * ow + ox; float *c = FO + oi * 4;
                if (E0[i0] | E0[i1] | E1[i0] | E1[i1]) { float cc[6]; gasRay(&K, x0 + (ox + 0.5) * U, y0 + (oy + 0.5) * U, cc); for (int k = 0; k < 4; k++) c[k] = cc[k]; OF[oi] = cc[4] > 0 ? 2 : 1; continue; }
                const float *pa = R0 + i0 * 6, *pb = R0 + i1 * 6, *pd = R1 + i0 * 6, *pe = R1 + i1 * 6; OF[oi] = 0;
                if (pa[3] + pb[3] + pd[3] + pe[3] < 1e-4f) { c[0] = c[1] = c[2] = c[3] = 0; continue; }
                float w0 = (1 - fx) * (1 - fy), w1 = fx * (1 - fy), w2 = (1 - fx) * fy, w3 = fx * fy;
                for (int k = 0; k < 4; k++) c[k] = w0 * pa[k] + w1 * pb[k] + w2 * pd[k] + w3 * pe[k];
            }
        }
        /* 가리개 윤곽 화소 = 물체 가장자리 화소는 배경과 반쯤 섞여 그려지므로 (경계 흐림) 바로 옆 안 가린 화소의 기체와 반씩 섞음 — 안 하면 윤곽을 따라 거뭇한 톱니 */
        for (int oy = 0; oy < oh; oy++) for (int ox = 0; ox < ow; ox++) {
            size_t oi = (size_t)oy * ow + ox; if (OF[oi] != 2) continue;
            double s4[4] = {0, 0, 0, 0}; int m = 0;
            for (int e = 0; e < 4; e++) { int nx = ox + (e == 0) - (e == 1), ny = oy + (e == 2) - (e == 3); if (nx < 0 || ny < 0 || nx >= ow || ny >= oh) continue;
                size_t ni = (size_t)ny * ow + nx; if (OF[ni] != 1) continue; for (int k = 0; k < 4; k++) s4[k] += FO[ni * 4 + k]; m++; }
            if (m) for (int k = 0; k < 4; k++) FO[oi * 4 + k] = (float)(0.5 * FO[oi * 4 + k] + 0.5 * s4[k] / m);
        }
        for (size_t oi = 0; oi < (size_t)ow * oh; oi++) { const float *c = FO + oi * 4; unsigned char *out = PX + oi * 4;
            if (c[3] < 1e-3f) { out[0] = out[1] = out[2] = out[3] = 0; continue; }
            out[0] = (unsigned char)fmin(255, c[0] / c[3] + 0.5); out[1] = (unsigned char)fmin(255, c[1] / c[3] + 0.5); out[2] = (unsigned char)fmin(255, c[2] / c[3] + 0.5); out[3] = (unsigned char)fmin(255, c[3] * 255 + 0.5);
        }
    }
    if (!RT.t || RT.w < ow || RT.h < oh) {
        if (RT.t) SDL_DestroyTexture(RT.t);
        RT.w = ow > RT.w ? ow + 32 : RT.w; RT.h = oh > RT.h ? oh + 32 : RT.h;
        RT.t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, RT.w, RT.h); if (!RT.t) return;
        SDL_SetTextureBlendMode(RT.t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(RT.t, SDL_ScaleModeLinear);
    }
    SDL_Rect sr = {0, 0, ow, oh}; SDL_UpdateTexture(RT.t, &sr, PX, ow * 4);
    int al = o->alpha >= 0 ? o->alpha : 255; SDL_SetTextureAlphaMod(RT.t, (Uint8)al); SDL_SetTextureColorMod(RT.t, 255, 255, 255);
    SDL_Rect src = {0, 0, ow, oh}; SDL_FRect dst = {(float)x0, (float)y0, (float)(ow * U), (float)(oh * U)};
    SDL_RenderCopyF(ren, RT.t, &src, &dst);
}
static void gasPass(DrawList *dl) {
    occBuild(dl);
    Obj *G[16]; double Z[16]; int nG = 0;
    for (int i = 0; i < dl->n && nG < 16; i++) { Obj *o = dl->v[i]; if (o->kind == OK_M3D && o->m3 && o->m3->model && o->alpha != 0 && o->gas && o->gas->dim == 3 && !o->off) {
        Gas *g = o->gas; double c[3], d[3]; for (int a = 0; a < 3; a++) { c[a] = g->lo[a] + g->N[a] * g->cs / 2; d[a] = c[a] - C3E[a]; }
        G[nG] = o; Z[nG++] = dot3(d, C3F); } }
    for (int a = 1; a < nG; a++) for (int b = a; b > 0 && Z[b - 1] < Z[b]; b--) { double t = Z[b]; Z[b] = Z[b - 1]; Z[b - 1] = t; Obj *q = G[b]; G[b] = G[b - 1]; G[b - 1] = q; }
    static int st = -1; static double tS, t0; static int nS; if (st < 0) st = getenv("JDH_SFK_STATS") != NULL; double a0 = st ? perf_now() : 0;
    for (int k = 0; k < nG; k++) gasDraw3(G[k]);
    if (st) { tS += perf_now() - a0; nS++; if (!t0) t0 = a0; if (a0 - t0 > 2000) { fprintf(stderr, "[sfk] 그리기 %.2f ms\n", tS / nS); tS = 0; nS = 0; t0 = a0; } }   /* JDH_SFK_STATS=1 */
}
/* ---------- GLManager (0.9.7): glm.setGL(); — 3D 삼각형을 OpenGL 로 (깊이 버퍼 · 원근 보정 · 잘게 나누지 않음) ----------
 *   창은 SDL 의 opengl 그리기 (호환 프로파일) · 2D 는 그대로 SDL · 3D 만 여기서 GL 로 바로 그린 뒤 SDL 이 기억하는 GL 상태를 되돌림
 *   GL 3.3 이 안 되거나 opengl 그리기를 못 만들면 원래 그리기 (화가 방식) 그대로 */
/* (0.10.1) 붙박이 지형 (Sodium 식): 조각 꼭짓점을 세계 자리로 GPU 버퍼에 한 번 올리고 (LOD · 데이터 · 빛이 바뀔 때만 다시) 매 프레임은 카메라 · 안개만 넘김
 *   CPU 가 매 프레임 지형 삼각형을 투영 · 정렬 · 올리던 것을 없앰 · 동굴 입구 칸 · 빛 오브젝트 · optix 빛 · 반투명 지형은 원래 길 · JDH_NORETAIN=1 이면 끔 */
typedef struct { float x, y, z; Uint8 l[4]; float u, v; Uint8 g[4]; } RV;
typedef struct { unsigned buf; int n; SDL_Texture *t; float col[4], gn; int md, cut, smo, mir; float M[9], S[3], P[3], gl[3], sky, uv[4], df, zk; int io, ni; float im[3]; } RItem;   /* md 1 = 붙박이 모델 (모델 공간 꼭짓점 · M 회전 · S 크기 · P 자리 · 빛은 셰이더) */
static RItem *RIT; static int nRIT, capRIT; static double RZMAX, RZMIN = 1e30;
static void rzBox(const double *lo, const double *hi) {   /* 상자까지 가장 가까운 거리 → RZMIN (카메라가 안에 있으면 0) */
    double dd = 0; for (int q = 0; q < 3; q++) { double v = C3E[q] < lo[q] ? lo[q] - C3E[q] : C3E[q] > hi[q] ? C3E[q] - hi[q] : 0; dd += v * v; }
    dd = sqrt(dd); if (dd < RZMIN) RZMIN = dd;
}   /* RZMIN = 붙박이 것까지 가장 가까운 거리 (가까운 면 · 0.10.1) */
/* (0.10.1) 붙박이 항목을 같은 버퍼 · 텍스쳐 · 앞뒤 면끼리 모음 (같은 나무 종류가 이어지면 버퍼 · 텍스쳐 · 꼭짓점 형식 · 같은 uniform 을 다시 보내지 않음)
 *   불투명만 정렬 · 겹쳐 서서히 바뀌는 항목 (알파 < 1) 은 원래 차례로 맨 뒤 */
/* (0.10.1) 그리는 차례 (깊이는 처음에 한 번 지움 · 차례만 바꿈 → 화면 같음): 불투명 모델 → 지형 → 잘라내는 모델 (잎) → 풀
 *   같은 버퍼 · 텍스쳐 안에서는 가까운 것부터 (인스턴스도 그 차례) — 뒤의 화소가 깊이 검사에서 일찍 버려져 GPU 칠하기가 줄어듦 · JDH_NOF2B=1 이면 예전 차례 */
static int F2B = -1;
static int ritCls(const RItem *r) { if (F2B == 0) return r->md == 1 ? 1 + r->mir : 0;
    /* 불투명 모델 → 지형 (화면 대부분 · 언덕 뒤 풀 · 나무를 깊이로 걸러 줌) → 지형 바뀜 겹치기 (옛 그림 다음) → 잎 (잘라내기) → 풀 */
    if (r->md == 1) return r->cut ? 4 : r->mir ? 1 : 0; if (r->md == 4) return 4; if (r->md == 2) return 5; return r->col[3] < 0.999f ? 3 : 2; }
static int ritCmp(const void *a, const void *b) {
    const RItem *x = *(RItem *const *)a, *y = *(RItem *const *)b; int cx = ritCls(x), cy = ritCls(y);
    if (cx != cy) return cx - cy; if (x->buf != y->buf) return x->buf < y->buf ? -1 : 1; if (x->t != y->t) return (uintptr_t)x->t < (uintptr_t)y->t ? -1 : 1;
    if (F2B && x->zk != y->zk) return x->zk < y->zk ? -1 : 1;
    return x < y ? -1 : x > y;
}
/* (0.10.1 · 사용자: 열차 몸과 창 띠 (3 cm 차이) 가 멀리서 번갈아 보임 = 깊이 정밀도) 가까운 면을 0.025 m 고정 → 이번 프레임 가장 가까운 것의 절반 (0.025 … 1 m)
   24 비트 깊이에서 200 m 의 깊이 칸이 9.5 cm → 1 m 일 때 0.24 cm · 가까이 다가가면 자동으로 다시 작아짐 · JDH_NEARFIX=1 이면 예전 (0.025 고정) */
static long TER_FRAME;
static double glNear(float zminStream) {
    static int fix = -1; if (fix < 0) fix = getenv("JDH_NEARFIX") != NULL; double lo = NEAR3 * 0.5;
    if (fix) return lo;
    double ct = C3f / hypot(C3f, hypot(C3W / 2, C3H / 2));   /* 화면 모서리 방향의 cos — 거리 d 인 점의 깊이는 d·ct 이상 */
    double z = fmin((double)zminStream, nRIT ? RZMIN * ct : 1e30); if (!(z < 1e29)) return lo;
    double n = z * 0.5; n = n < lo ? lo : n > 1.0 ? 1.0 : n;
    /* (0.10.1 · 사용자: 「물 깜빡임 심함」) 가까운 면을 프레임마다 바꾸면 깊이 정밀도가 매번 달라져 물 · 물가처럼 겹친 면의 앞뒤가 프레임마다 뒤바뀜 (깜빡임)
     *   → lo × 2^k 단계로만 · 줄일 때 (잘림 막기) 는 바로 · 늘릴 때는 2 단계 이상 큰 값이 90 프레임 이어질 때만 · JDH_NEARSTEP=0 = 매 프레임 그대로 */
    static int step = -1; if (step < 0) { const char *e = getenv("JDH_NEARSTEP"); step = !(e && e[0] == '0'); }
    if (!step) return n;
    static double cur = -1; static long frm = -1, upN; if (frm == TER_FRAME && cur > 0) return cur; frm = TER_FRAME;
    double q = lo; while (q * 2 <= n) q *= 2;
    if (cur < 0 || q < cur) { cur = q; upN = 0; } else if (q >= cur * 4) { if (++upN > 90) { cur = q / 2; upN = 0; } } else upN = 0;
    return cur;
}
static void ritSort(void) {
    static RItem **P, *T; static int cap; if (nRIT < 2) return; if (cap < nRIT) { cap = nRIT + 256; P = jb_realloc(P, sizeof *P * cap); T = jb_realloc(T, sizeof *T * cap); }
    if (F2B < 0) F2B = getenv("JDH_NOF2B") == NULL;
    for (int i = 0; i < nRIT; i++) { RItem *r = &RIT[i]; r->zk = r->md == 1 ? (float)((r->P[0] - C3E[0]) * C3F[0] + (r->P[1] - C3E[1]) * C3F[1] + (r->P[2] - C3E[2]) * C3F[2]) : 0; }
    int no = 0; for (int i = 0; i < nRIT; i++) if (RIT[i].col[3] >= 0.999f) P[no++] = &RIT[i];
    qsort(P, no, sizeof *P, ritCmp); int k = no; for (int i = 0; i < nRIT; i++) if (RIT[i].col[3] < 0.999f) P[k++] = &RIT[i];
    for (int i = 0; i < nRIT; i++) T[i] = *P[i]; memcpy(RIT, T, sizeof *T * nRIT);
}
static int rtOK(void); static unsigned rtUp(unsigned old, const RV *v, int n); static void rtDel(unsigned b);
static unsigned long RT_BGEN;   /* (0.10.1) GPU 버퍼를 지우거나 다시 채울 때마다 +1 — 기억한 그리기 항목 (SGri) 이 낡은 버퍼를 쓰지 않게 */
#ifndef JB_WASM
#include <SDL_opengl.h>
static struct {
    const GLubyte *(APIENTRY *GetString)(GLenum); void (APIENTRY *GetIntegerv)(GLenum, GLint *); GLboolean (APIENTRY *IsEnabled)(GLenum);
    void (APIENTRY *Enable)(GLenum); void (APIENTRY *Disable)(GLenum); void (APIENTRY *PolygonOffset)(GLfloat, GLfloat); void (APIENTRY *DepthMask)(GLboolean); void (APIENTRY *DepthFunc)(GLenum);
    void (APIENTRY *Clear)(GLbitfield); void (APIENTRY *ClearDepth)(GLdouble); void (APIENTRY *Viewport)(GLint, GLint, GLsizei, GLsizei); void (APIENTRY *DrawArrays)(GLenum, GLint, GLsizei);
    void (APIENTRY *EnableClientState)(GLenum); void (APIENTRY *BindTexture)(GLenum, GLuint); void (APIENTRY *DisableClientState)(GLenum);
    void (APIENTRY *TexParameteri)(GLenum, GLenum, GLint); void (APIENTRY *TexParameterf)(GLenum, GLenum, GLfloat); PFNGLGENERATEMIPMAPPROC GenerateMipmap; void (APIENTRY *Finish)(void);
    void (APIENTRY *TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *); void (APIENTRY *TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *); void (APIENTRY *PixelStorei)(GLenum, GLint);
    PFNGLBLENDFUNCSEPARATEPROC BlendFuncSeparate; PFNGLACTIVETEXTUREPROC ActiveTexture;
    PFNGLCREATESHADERPROC CreateShader; PFNGLSHADERSOURCEPROC ShaderSource; PFNGLCOMPILESHADERPROC CompileShader; PFNGLGETSHADERIVPROC GetShaderiv; PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog;
    PFNGLCREATEPROGRAMPROC CreateProgram; PFNGLATTACHSHADERPROC AttachShader; PFNGLBINDATTRIBLOCATIONPROC BindAttribLocation; PFNGLLINKPROGRAMPROC LinkProgram; PFNGLGETPROGRAMIVPROC GetProgramiv;
    PFNGLUSEPROGRAMPROC UseProgram; PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation; PFNGLUNIFORM1IPROC Uniform1i; PFNGLUNIFORM2FPROC Uniform2f; PFNGLUNIFORM3FPROC Uniform3f; PFNGLUNIFORM3FVPROC Uniform3fv; PFNGLUNIFORM4FVPROC Uniform4fv; PFNGLUNIFORM4FPROC Uniform4f;
    PFNGLGENBUFFERSPROC GenBuffers; PFNGLBINDBUFFERPROC BindBuffer; PFNGLBUFFERDATAPROC BufferData; PFNGLDELETEBUFFERSPROC DeleteBuffers; PFNGLUNIFORM1FPROC Uniform1f; PFNGLUNIFORMMATRIX3FVPROC UniformMatrix3fv; void (APIENTRY *FrontFace)(GLenum); void (APIENTRY *CullFace)(GLenum);
    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray; PFNGLDISABLEVERTEXATTRIBARRAYPROC DisableVertexAttribArray; PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer;
    void (APIENTRY *VertexAttribDivisor)(GLuint, GLuint); void (APIENTRY *DrawArraysInstanced)(GLenum, GLint, GLsizei, GLsizei);   /* (0.10.1) 없을 수 있음 (그러면 하나씩) */
} G;
static GLint glUrtm, glUrtd, glUrtv; static GLuint glProg, glProg2, glVbo; static float glAniso; static GLint glUdf, glUtz, glUvp, glUpj, glUtex, glUts, glUwn, glUwu, glUeye, glUwb, glUwl, glUwc;
#define GLA_P 1   /* 1 · 6 · 7: NVIDIA 호환 프로파일에서 고정 기능 배열 (0 꼭짓점 · 3 색 · 8 텍스쳐) 과 겹치지 않는 번호 */
#define GLA_C 6
#define GLA_T 7
#define GLA_F 11
#define GLA_W 12
static const GLuint GLI[8] = {2, 4, 5, 9, 10, 13, 14, 15};   /* (0.10.1) 인스턴스 속성 (iM0 iM1 iM2 iS iP iC iG iU) */
static GLuint glIns; static int glInsOK;
static GLuint glSh(GLenum ty, const char *src) {
    GLuint s = G.CreateShader(ty); G.ShaderSource(s, 1, &src, NULL); G.CompileShader(s); GLint ok = 0; G.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char lg[512] = ""; G.GetShaderInfoLog(s, sizeof lg, NULL, lg); rt_sys("GLManager: 셰이더 오류 — %s", lg); return 0; }
    return s;
}
static int glInit(void) {
    SDL_RendererInfo ri; if (SDL_GetRendererInfo(ren, &ri) || !ri.name || strcmp(ri.name, "opengl")) { rt_sys("GLManager: OpenGL 그리기를 만들 수 없어 원래 그리기로 그립니다 (%s)", ri.name ? ri.name : "?"); return 0; }
#define GLP(n) if (!(*(void **)&G.n = SDL_GL_GetProcAddress("gl" #n))) { rt_sys("GLManager: gl" #n " 이 없어 원래 그리기로 그립니다"); return 0; }
    GLP(TexImage2D) GLP(TexSubImage2D) GLP(PixelStorei) GLP(Finish) GLP(GetString) GLP(GetIntegerv) GLP(IsEnabled) GLP(Enable) GLP(Disable) GLP(PolygonOffset) GLP(DepthMask) GLP(DepthFunc) GLP(Clear) GLP(ClearDepth) GLP(Viewport) GLP(DrawArrays) GLP(EnableClientState) GLP(DisableClientState) GLP(BindTexture) GLP(TexParameteri) GLP(TexParameterf) GLP(GenerateMipmap)
    const char *ver = (const char *)G.GetString(GL_VERSION); int ma = 0, mi = 0; if (!ver || sscanf(ver, "%d.%d", &ma, &mi) != 2 || ma * 10 + mi < 33) { rt_sys("GLManager: OpenGL %s — 3.3 이상이 아니라 원래 그리기로 그립니다", ver ? ver : "?"); return 0; }
    GLint db = 0; G.GetIntegerv(GL_DEPTH_BITS, &db); if (db < 16) { rt_sys("GLManager: 깊이 버퍼가 없어 (%d 비트) 원래 그리기로 그립니다", (int)db); return 0; }
    GLP(BlendFuncSeparate) GLP(ActiveTexture) GLP(CreateShader) GLP(ShaderSource) GLP(CompileShader) GLP(GetShaderiv) GLP(GetShaderInfoLog) GLP(CreateProgram) GLP(AttachShader) GLP(BindAttribLocation) GLP(LinkProgram) GLP(GetProgramiv)
    GLP(UseProgram) GLP(GetUniformLocation) GLP(Uniform1i) GLP(Uniform2f) GLP(Uniform3f) GLP(Uniform3fv) GLP(Uniform4fv) GLP(Uniform4f) GLP(GenBuffers) GLP(BindBuffer) GLP(BufferData) GLP(EnableVertexAttribArray) GLP(DisableVertexAttribArray) GLP(VertexAttribPointer) GLP(DeleteBuffers) GLP(Uniform1f) GLP(UniformMatrix3fv) GLP(FrontFace) GLP(CullFace)
#undef GLP
    static const char *VS =
        "#version 120\nattribute vec3 aP; attribute vec4 aC; attribute vec2 aT; attribute vec4 aF; attribute vec3 aW; uniform vec2 uVp; uniform vec4 uPj; varying vec4 vC; varying vec2 vT; varying vec4 vF; varying vec3 vW;\n"
        "void main() { float z = aP.z; gl_Position = vec4((aP.x * uPj.z / uVp.x * 2.0 - 1.0) * z, (1.0 - aP.y * uPj.w / uVp.y * 2.0) * z, z * uPj.x + uPj.y, z); vC = aC; vT = aT; vF = aF; vW = aW; }\n";
    static const char *FSH1 = "#version 120\nvarying vec4 vC; varying vec2 vT; varying vec4 vF; varying vec3 vW; const float vDf = 0.0;\n";
    static const char *FSH2 = "#version 120\nvarying vec4 vC; varying vec2 vT; varying vec3 vW; varying vec4 vG; varying vec3 vL; varying float vDf; vec4 vF; uniform float uExr, uGn; uniform vec3 uExf;\n"
        "varying vec3 vN; varying vec4 vB; varying vec4 vK; varying float vPx; uniform vec3 uLt; uniform float uAmb; uniform int uLn; uniform vec4 uLp[16], uLc[16], uLd[16];\n";
    static const char *FS =
        "uniform sampler2D uS; uniform int uTex; uniform vec2 uTs, uTz; uniform float uDf; vec4 C0;\n"
        "uniform int uWn, uWu; uniform vec3 uEye; uniform vec4 uWb[4]; uniform vec4 uWl[4]; uniform vec3 uWc[4];\n"
        "float wat(out vec3 wc) { wc = vec3(0.0); if (uWn == 0) return 0.0; vec3 d = vW - uEye; float dist = length(d), L = 0.0, lv = 0.0, ka = 0.0; int j = uWu;\n"
        "  if (j < 0) for (int k = 0; k < 4; k++) if (j < 0 && k < uWn && vW.x >= uWb[k].x && vW.x <= uWb[k].y && vW.z >= uWb[k].z && vW.z <= uWb[k].w && vW.y < uWl[k].x) j = k;\n"
        "  if (j < 0) return 0.0;\n"
        "  for (int k = 0; k < 4; k++) if (k == j) { lv = uWl[k].x; ka = uWl[k].y; wc = uWc[k]; }\n"
        "  if (uWu < 0) { float dy = uEye.y - vW.y; L = dy > 1e-6 ? dist * (lv - vW.y) / dy : dist; }\n"
        "  else { float dy = vW.y - uEye.y; L = (vW.y < lv || dy <= 0.661 * dist) ? dist : dist * (lv - uEye.y) / dy; }\n"
        "  return 1.0 - exp(-ka * clamp(L, 0.0, dist)); }\n"
        "void shade() { float df_ = uDf + vDf; if (df_ != 0.0) { float dh = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); if (df_ > 0.0 ? dh >= df_ : dh < -df_) discard; }\n"
        "  vec4 c = C0; if (uTex >= 1) c *= uTex == 2 ? texture2D(uS, vT * uTs, 0.75) : texture2D(uS, vT * uTs); if (uTex == 2) { vec2 g = vT * uTs * uTz; float md = max(dot(dFdx(g), dFdx(g)), dot(dFdy(g), dFdy(g))), lod = max(0.0, 0.5 * log2(max(md, 1e-8)) + 0.75); c.a *= 1.0 + lod * 0.25; if (c.a < 0.5) discard; c.a = 1.0; } if (c.a < 0.004) discard; vec3 wc; float w = wat(wc); if (uWu >= 0) c.rgb = mix(mix(c.rgb, vF.rgb, vF.a), wc, w); else c.rgb = mix(mix(c.rgb, wc, w), vF.rgb, vF.a); gl_FragColor = c; }\n";
    static const char *FSM1 = "uniform int uRtM; uniform sampler2D uRtD; uniform vec2 uRtV;\nvoid main() { if (uRtM > 0) { float zf = texture2D(uRtD, gl_FragCoord.xy / uRtV).b; bool f = zf > 0.0 && 1.0 / gl_FragCoord.w < zf * 0.9999; if ((uRtM == 1 && f) || (uRtM == 2 && !f)) discard; } C0 = vC; shade(); }\n";
    /* (0.10.1) 붙박이 지형: 조각 꼭짓점 (세계 자리 · 빛 · 먼 풀밭색) 은 GPU 에 한 번 올려 두고 카메라만 넘김 — 안개 · 먼 풀밭은 픽셀마다 (projPush 와 같은 식) */
    static const char *FSM2 =
        /* (0.10.2) opx.setPixeLight: vPx 1 = 모델 (해 + 빛을 화소마다 · 보간한 법선) · 2 = 붙박이 지형 · 풀 (해는 꼭짓점 그대로 · optix 빛만 화소마다 · 화면 미분 법선) — opxF 와 같은 식 */
        "vec3 pxL(vec3 n) { vec3 lc = vec3(0.0); for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 d = uLp[k].xyz - vW; float dd = dot(d, d); if (dd > uLp[k].w) continue;\n"
        "    float dl = sqrt(dd), f = dl < 1e-6 ? 1.0 : max(0.0, dot(n, d) / dl); if (f <= 0.0) continue; float kk = 1.0 - dd / uLp[k].w; f *= 2.4 * uLc[k].w / (1.0 + dd / (16.0 * uLc[k].w)) * kk * kk;\n"
        "    if (uLd[k].w > -1.5 && dl > 1e-6) { float ca = -dot(d, uLd[k].xyz) / dl, c0 = uLd[k].w; if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } }\n"
        "    lc += f * uLc[k].rgb; } return lc; }\n"
        "vec4 pxLit() { if (vPx < 1.5) { vec3 n = normalize(vN); float li = (uAmb + (1.0 - uAmb) * max(0.0, dot(n, uLt))) * vK.a; return vec4(min(vB.rgb * (vec3(li) + pxL(n)) + vK.rgb, vec3(1.0)), vB.a); }\n"
        "  vec3 n = normalize(cross(dFdx(vW), dFdy(vW))); if (dot(n, uEye - vW) < 0.0) n = -n; return vec4(min(vC.rgb + vB.rgb * pxL(n), vec3(1.0)), vC.a); }\n"
        "void main() { C0 = vC; if (vPx > 0.5 && uLn > 0 || vPx > 0.5 && vPx < 1.5) C0 = pxLit(); float dist = length(vW - uEye), A = 0.0; if (uExr > 0.0 && dist > uExr) A = min(1.0, (dist - uExr) / uExr); vec3 gc = uExf; float F = A;\n"
        "  if (uGn > 0.0 && vG.a > 0.002) { float t = clamp((dist - 0.45 * uGn) / (0.5 * uGn), 0.0, 1.0); t = t * t * (3.0 - 2.0 * t); float g = t * vG.a;\n"
        "    if (g > 0.0) { vec3 G3 = min(vG.rgb / vG.a * vL, vec3(1.0)); float B = 1.0 - (1.0 - g) * (1.0 - A); gc = (G3 * g * (1.0 - A) + uExf * A) / B; F = B; } }\n"
        "  vF = vec4(gc, F); shade(); }\n";
    static const char *VS2 =
        "#version 120\nattribute vec3 aP; attribute vec4 aC; attribute vec2 aT; attribute vec4 aF; uniform vec2 uVp; uniform vec4 uPj; uniform vec3 uE, uR, uU, uFw; uniform float uFl; uniform vec4 uCol;\n"
        "uniform int uMd; uniform mat3 uM; uniform vec3 uMs, uMp, uGl, uLt; uniform float uAmb, uSky, uSm; uniform vec4 uUv, uIm;\n"
        "attribute vec3 iM0, iM1, iM2, iS, iP; attribute vec4 iC, iG, iU;\n"
        "varying vec4 vC; varying vec2 vT; varying vec3 vW; varying vec4 vG; varying vec3 vL; varying float vDf; varying vec3 vN; varying vec4 vB; varying vec4 vK; varying float vPx; uniform int uPx;\n"
        "void main() { vDf = 0.0; vN = vec3(0.0, 1.0, 0.0); vB = vec4(0.0); vK = vec4(0.0); vPx = 0.0; float iLi = 1.0; vec2 iT = vec2(0.0); mat3 M_ = uM; vec3 S_ = uMs, P_ = uMp, G_ = uGl; vec4 C_ = uCol, U_ = uUv; float K_ = uSky; if (uMd == 3) { M_ = mat3(iM0, iM1, iM2); S_ = iS; P_ = iP; C_ = iC; G_ = iG.rgb; K_ = iG.a; U_ = iU; } vec3 wp = aP; if (uMd == 1 || uMd == 3) wp = M_ * (aP * S_) + P_;\n"
        /* (0.10.1 · 사용자: 「GPU 로 넘겨」) uMd 4 = 먼 나무 그림 (반구 팔면체) 한 번에: 나무마다 자리 iP · (가로 배율, 세로 배율, y 회전) iS 만 받고, 눈 방향 → 칸 고르기 · 판 방향 · 빛 · uv 를 셰이더가 셈
         *   uIm = (구 반지름, 가운데 높이, 칸 수, 0 = 가까운 칸 / 1 = 이웃 칸) — 두 번 그려 칸 경계에서 디더로 섞음 (상태 없이 매끄럽게 넘어감) */
        "  if (uMd == 4) { vec3 c = iP + vec3(0.0, uIm.y * iS.y, 0.0); vec3 dw = normalize(uE - c); float cr = cos(iS.z), sr = sin(iS.z);\n"
        "    vec3 dm = vec3(dw.x * cr - dw.z * sr, dw.y, dw.x * sr + dw.z * cr); float ss = max(abs(dm.x) + max(dm.y, 0.0) + abs(dm.z), 1e-6); vec2 pp = dm.xz / ss;\n"
        "    vec2 g = clamp((vec2(pp.x + pp.y, pp.x - pp.y) + 1.0) * 0.5 * uIm.z - 0.5, 0.0, uIm.z - 1.0), n = clamp(floor(g + 0.5), 0.0, uIm.z - 1.0), f = g - n, cl = n; float wn = 1.0 - max(abs(f.x), abs(f.y));\n"
        "    if (uIm.w > 0.5) { vec2 sd = abs(f.x) > abs(f.y) ? vec2(sign(f.x), 0.0) : vec2(0.0, sign(f.y)); cl = clamp(n + sd, 0.0, uIm.z - 1.0); vDf = (cl.x == n.x && cl.y == n.y) ? -1.0 : -wn; } else vDf = wn > 0.999 ? 0.0 : wn;\n"
        "    vec2 cu = (cl + 0.5) / uIm.z * 2.0 - 1.0; float ex = (cu.x + cu.y) * 0.5, ez = (cu.x - cu.y) * 0.5; vec3 e = normalize(vec3(ex, max(0.0, 1.0 - abs(ex) - abs(ez)), ez));\n"
        "    vec3 up = abs(e.y) > 0.999 ? vec3(0.0, 0.0, -1.0) : vec3(0.0, 1.0, 0.0), ux = normalize(cross(up, e)), uy = normalize(cross(e, ux));\n"
        "    vec3 ew = vec3(e.x * cr + e.z * sr, e.y, -e.x * sr + e.z * cr), uxw = vec3(ux.x * cr + ux.z * sr, ux.y, -ux.x * sr + ux.z * cr), uyw = vec3(uy.x * cr + uy.z * sr, uy.y, -uy.x * sr + uy.z * cr);\n"
        "    float sh = iS.x, hw = uIm.x * sh, hh = uIm.x * max(sh, iS.y); wp = c - uyw * hh + uxw * (aP.x * hw) + uyw * (aP.y * 2.0 * hh);\n"
        "    vec3 nn = vec3(ew.x * 0.55, 0.83, ew.z * 0.55); iLi = min(1.3, (uAmb + (1.0 - uAmb) * max(0.0, dot(nn, uLt))) / 0.78);\n"
        "    float AT = uIm.z * 128.0; iT = vec2((cl.x * 128.0 + 0.5 + 127.0 * aT.x) / AT, (cl.y * 128.0 + 0.5 + 127.0 * aT.y) / AT); }\n"
        "  if (uMd == 2) { float h = aF.y * uMs.x; bool tp = aT.y < 0.5; vec3 b = aP; if (tp) b.y -= h; float fd = clamp((uMs.y - length(b - uE)) / (0.25 * uMs.y), 0.0, 1.0);\n"
        "    if (tp) { float hh = h * fd, sw = uMp.z * hh * (0.6 * sin(uMs.z * 1.9 + aF.x * 6.2831853) + 0.4 * sin(uMs.z * 3.1 + aF.x * 10.681415)); wp = vec3(aP.x + uMp.x * sw, b.y + hh, aP.z + uMp.y * sw); } }\n"
        "  vec3 d = wp - uE; float cz = dot(d, uFw); gl_Position = vec4(2.0 * uFl * dot(d, uR) / uVp.x, 2.0 * uFl * dot(d, uU) / uVp.y, cz * uPj.x + uPj.y, cz); vW = wp;\n"
        "  if (uMd == 1 || uMd == 3) { vec3 nf = normalize(M_ * ((aC.xyz * 2.0 - 1.0) / S_)), n = nf; if (uSm > 0.5) { vec3 ns = normalize(M_ * ((aF.xyz * 2.0 - 1.0) / S_)); n = dot(ns, nf) < 0.0 ? -ns : ns; }\n"
        "    float li = (uAmb + (1.0 - uAmb) * max(0.0, dot(n, uLt))) * K_; vL = vec3(li); vC = vec4(min(C_.rgb * li + G_, vec3(1.0)), C_.a); vT = vec2(U_.x + U_.y * aT.x, U_.z + U_.w * aT.y); vG = vec4(0.0); if (uPx > 0) { vPx = 1.0; vN = n; vB = C_; vK = vec4(G_, K_); } }\n"
        "  else if (uMd == 4) { vL = vec3(iLi); vC = vec4(min(vec3(iLi) * uCol.rgb, vec3(1.0)), uCol.a); vT = iT; vG = vec4(0.0); }\n"
        "  else { vL = aC.rgb; vC = vec4(min(aC.rgb * uCol.rgb, vec3(1.0)), uCol.a); vT = aT; vG = uMd == 2 ? vec4(0.0) : vec4(aF.rgb * aF.a, aF.a); if (uPx > 0) { vPx = 2.0; vB = uCol; } } }\n";
    char *fs1 = jb_alloc(strlen(FSH1) + strlen(FS) + strlen(FSM1) + 1), *fs2 = jb_alloc(strlen(FSH2) + strlen(FS) + strlen(FSM2) + 1);
    strcpy(fs1, FSH1); strcat(fs1, FS); strcat(fs1, FSM1); strcpy(fs2, FSH2); strcat(fs2, FS); strcat(fs2, FSM2);
    GLuint v = glSh(GL_VERTEX_SHADER, VS), f = v ? glSh(GL_FRAGMENT_SHADER, fs1) : 0; if (!f) return 0;
    glProg = G.CreateProgram(); G.AttachShader(glProg, v); G.AttachShader(glProg, f);
    G.BindAttribLocation(glProg, GLA_P, "aP"); G.BindAttribLocation(glProg, GLA_C, "aC"); G.BindAttribLocation(glProg, GLA_T, "aT"); G.BindAttribLocation(glProg, GLA_F, "aF"); G.BindAttribLocation(glProg, GLA_W, "aW");
    G.LinkProgram(glProg); GLint ok = 0; G.GetProgramiv(glProg, GL_LINK_STATUS, &ok); if (!ok) { rt_sys("GLManager: 셰이더를 잇지 못해 원래 그리기로 그립니다"); return 0; }
    { GLuint v2 = glSh(GL_VERTEX_SHADER, VS2), f2 = v2 ? glSh(GL_FRAGMENT_SHADER, fs2) : 0;   /* 붙박이 지형 프로그램 (안 되면 지형도 매 프레임 넣는 원래 길) */
      if (f2) { glProg2 = G.CreateProgram(); G.AttachShader(glProg2, v2); G.AttachShader(glProg2, f2);
        G.BindAttribLocation(glProg2, GLA_P, "aP"); G.BindAttribLocation(glProg2, GLA_C, "aC"); G.BindAttribLocation(glProg2, GLA_T, "aT"); G.BindAttribLocation(glProg2, GLA_F, "aF");
        { static const char *INAM[8] = {"iM0", "iM1", "iM2", "iS", "iP", "iC", "iG", "iU"}; for (int q = 0; q < 8; q++) G.BindAttribLocation(glProg2, GLI[q], INAM[q]); }
        G.LinkProgram(glProg2); GLint ok2 = 0; G.GetProgramiv(glProg2, GL_LINK_STATUS, &ok2); if (!ok2) glProg2 = 0;
        else { GLint pv2; G.GetIntegerv(GL_CURRENT_PROGRAM, &pv2); G.UseProgram(glProg2); G.Uniform1i(G.GetUniformLocation(glProg2, "uS"), 0); G.UseProgram((GLuint)pv2); } } }
    free(fs1); free(fs2);
    glUdf = G.GetUniformLocation(glProg, "uDf"); glUvp = G.GetUniformLocation(glProg, "uVp"); glUpj = G.GetUniformLocation(glProg, "uPj"); glUtex = G.GetUniformLocation(glProg, "uTex"); glUts = G.GetUniformLocation(glProg, "uTs"); glUtz = G.GetUniformLocation(glProg, "uTz"); glUwn = G.GetUniformLocation(glProg, "uWn"); glUwu = G.GetUniformLocation(glProg, "uWu"); glUeye = G.GetUniformLocation(glProg, "uEye"); glUwb = G.GetUniformLocation(glProg, "uWb"); glUwl = G.GetUniformLocation(glProg, "uWl"); glUwc = G.GetUniformLocation(glProg, "uWc");
    glUrtm = G.GetUniformLocation(glProg, "uRtM"); glUrtd = G.GetUniformLocation(glProg, "uRtD"); glUrtv = G.GetUniformLocation(glProg, "uRtV");
    GLint pv; G.GetIntegerv(GL_CURRENT_PROGRAM, &pv); G.UseProgram(glProg); G.Uniform1i(G.GetUniformLocation(glProg, "uS"), 0); G.Uniform1i(glUrtd, 3); G.Uniform1i(glUrtm, 0); G.UseProgram((GLuint)pv);
    G.GenBuffers(1, &glVbo);
    { *(void **)&G.VertexAttribDivisor = SDL_GL_GetProcAddress("glVertexAttribDivisor"); if (!G.VertexAttribDivisor) *(void **)&G.VertexAttribDivisor = SDL_GL_GetProcAddress("glVertexAttribDivisorARB");
      *(void **)&G.DrawArraysInstanced = SDL_GL_GetProcAddress("glDrawArraysInstanced"); if (!G.DrawArraysInstanced) *(void **)&G.DrawArraysInstanced = SDL_GL_GetProcAddress("glDrawArraysInstancedARB");
      GLint mx = 0; G.GetIntegerv(0x8869 /* GL_MAX_VERTEX_ATTRIBS */, &mx); glInsOK = glProg2 && G.VertexAttribDivisor && G.DrawArraysInstanced && mx >= 16 && !getenv("JDH_NOINST"); if (glInsOK) G.GenBuffers(1, &glIns); }   /* (0.10.1) 같은 모델 여럿 = 한 번에 */
    { const char *ex = (const char *)G.GetString(GL_EXTENSIONS); glAniso = 0; if (ex && strstr(ex, "GL_EXT_texture_filter_anisotropic")) { GLint mx = 0; G.GetIntegerv(0x84FF, &mx); glAniso = mx >= 8 ? 8 : (float)mx; } { const char *e = getenv("JDH_ANISO"); if (e) glAniso = (float)atof(e); }   /* 측정용: 비등방 필터 단계 */ }   /* 비스듬한 땅 · 풀 텍스쳐를 덜 뭉개지게 (있으면 8 배) */
    rt_sys("GLManager: 3D 를 GPU 로 그립니다 (OpenGL %s · %s)", ver, (const char *)G.GetString(GL_RENDERER));
    return 1;
}
#ifndef RT_FRONT
#define RT_FRONT GL_CCW
#endif
static int rtOK(void) { static int off = -1; if (off < 0) off = getenv("JDH_NORETAIN") != NULL; return GLON && glProg2 && !off && !MIRP; }   /* 거울 그림 = 모두 흘려 보냄 (거울 면으로 자르기 위해) */
static unsigned rtUp(unsigned old, const RV *v, int n) { if (old) RT_BGEN++; GLuint b = old; if (!b) G.GenBuffers(1, &b); GLint ab; G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &ab); G.BindBuffer(GL_ARRAY_BUFFER, b); G.BufferData(GL_ARRAY_BUFFER, sizeof(RV) * n, v, GL_STATIC_DRAW); FLC[3] += (long)sizeof(RV) * n; G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)ab); return b; }
static void rtDel(unsigned b) { GLuint x = b; RT_BGEN++; if (x && glProg2) G.DeleteBuffers(1, &x); }
static void glBindTx(SDL_Texture *t, GLuint prog, GLint utz, float *tw, float *th) {   /* SDL 텍스쳐를 묶고 밉맵 (처음 · 다시 구운 뒤 한 번) */
    SDL_SetTextureColorMod(t, 255, 255, 255); SDL_SetTextureAlphaMod(t, 255); *tw = *th = 1;
    if (SDL_GL_BindTexture(t, tw, th)) { *tw = *th = 0; return; } G.UseProgram(prog);
    if (SDL_GetTextureUserData(t) != (void *)1) { G.GenerateMipmap(GL_TEXTURE_2D); SDL_SetTextureUserData(t, (void *)1); { int qw = 0, qh = 0; SDL_QueryTexture(t, NULL, NULL, &qw, &qh); FLC[1]++; FLC[2] += (long)qw * qh * 4; } }
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); if (glAniso > 0) G.TexParameterf(GL_TEXTURE_2D, 0x84FE, glAniso);
    int qw = 1, qh = 1; SDL_QueryTexture(t, NULL, NULL, &qw, &qh); if (utz >= 0) G.Uniform2f(utz, (float)qw / (*tw > 0 ? *tw : 1), (float)qh / (*th > 0 ? *th : 1));
}
static void glWatU(GLuint p) {   /* 물 흐림 uniform (두 프로그램 같은 값) */
    int nw = nWAT > 4 ? 4 : nWAT; G.Uniform1i(G.GetUniformLocation(p, "uWn"), nw); G.Uniform1i(G.GetUniformLocation(p, "uWu"), WUND < 4 ? WUND : -1); G.Uniform3f(G.GetUniformLocation(p, "uEye"), (float)C3E[0], (float)C3E[1], (float)C3E[2]);
    float wb[16], wl[16], wc[12]; for (int k = 0; k < nw; k++) { for (int q = 0; q < 4; q++) wb[k * 4 + q] = (float)WAT[k][q]; wl[k * 4] = (float)WAT[k][4]; wl[k * 4 + 1] = (float)WAT[k][5]; wl[k * 4 + 2] = wl[k * 4 + 3] = 0; for (int q = 0; q < 3; q++) wc[k * 3 + q] = (float)(WAT[k][6 + q] / 255); }
    if (nw) { G.Uniform4fv(G.GetUniformLocation(p, "uWb"), nw, wb); G.Uniform4fv(G.GetUniformLocation(p, "uWl"), nw, wl); G.Uniform3fv(G.GetUniformLocation(p, "uWc"), nw, wc); }
}
static void impFlushGpu(void); static float *IMPI; static int nIMPI;
static void glDrawRet(int w, int h, double n, double f) {   /* 붙박이 지형 조각들 (불투명 · 깊이 씀) */
    G.UseProgram(glProg2); GLuint p = glProg2;
    G.Uniform2f(G.GetUniformLocation(p, "uVp"), (float)w, (float)h); G.Uniform4f(G.GetUniformLocation(p, "uPj"), (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1);
    G.Uniform3f(G.GetUniformLocation(p, "uE"), (float)C3E[0], (float)C3E[1], (float)C3E[2]); G.Uniform3f(G.GetUniformLocation(p, "uR"), (float)C3R[0], (float)C3R[1], (float)C3R[2]);
    G.Uniform3f(G.GetUniformLocation(p, "uU"), (float)C3U[0], (float)C3U[1], (float)C3U[2]); G.Uniform3f(G.GetUniformLocation(p, "uFw"), (float)C3F[0], (float)C3F[1], (float)C3F[2]); G.Uniform1f(G.GetUniformLocation(p, "uFl"), (float)C3f);
    G.Uniform1f(G.GetUniformLocation(p, "uExr"), (float)OJE_EXR); G.Uniform3f(G.GetUniformLocation(p, "uExf"), (float)(EXF[0] / 255.0), (float)(EXF[1] / 255.0), (float)(EXF[2] / 255.0));
    glWatU(p);
    GLint uDf = G.GetUniformLocation(p, "uDf"), uCol = G.GetUniformLocation(p, "uCol"), uGn = G.GetUniformLocation(p, "uGn"), uTex = G.GetUniformLocation(p, "uTex"), uTs = G.GetUniformLocation(p, "uTs"), uTz = G.GetUniformLocation(p, "uTz");
    GLint uMd = G.GetUniformLocation(p, "uMd"), uM = G.GetUniformLocation(p, "uM"), uMs = G.GetUniformLocation(p, "uMs"), uMp = G.GetUniformLocation(p, "uMp"), uGl = G.GetUniformLocation(p, "uGl"), uSky = G.GetUniformLocation(p, "uSky"), uSm = G.GetUniformLocation(p, "uSm"), uUv = G.GetUniformLocation(p, "uUv");
    G.Uniform3f(G.GetUniformLocation(p, "uLt"), (float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2]); G.Uniform1f(G.GetUniformLocation(p, "uAmb"), (float)CAM3.amb);
    { float lp[PXN * 4], lc[PXN * 4], ld[PXN * 4]; int ln = pxLights(lp, lc, ld); G.Uniform1i(G.GetUniformLocation(p, "uPx"), PXON()); G.Uniform1i(G.GetUniformLocation(p, "uLn"), ln);
      if (ln) { G.Uniform4fv(G.GetUniformLocation(p, "uLp"), ln, lp); G.Uniform4fv(G.GetUniformLocation(p, "uLc"), ln, lc); G.Uniform4fv(G.GetUniformLocation(p, "uLd"), ln, ld); } }
    int cull = -1;
    G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_DEPTH_BUFFER_BIT); G.Disable(GL_POLYGON_OFFSET_FILL);
    G.EnableVertexAttribArray(GLA_P); G.EnableVertexAttribArray(GLA_C); G.EnableVertexAttribArray(GLA_T); G.EnableVertexAttribArray(GLA_F);
    /* (0.10.1) 바뀐 것만 보냄: 텍스쳐 · 버퍼 (꼭짓점 형식) · 색 · 모드 · 발광 · 하늘 · uv 는 앞 항목과 같으면 건너뜀 */
    /* (0.10.1) 인스턴싱: 정렬된 붙박이 모델 중 같은 버퍼 · 텍스쳐 · 잘라내기 · 부드럽게 · 거울이 이어지면 (디더 · 반투명 아님) 한 번에 — 물체마다 값은 인스턴스 속성 (27 float) */
    static int *GRP, *GOF, capGR; static float *IB; static int capIB; int nIB = 0;
    if (glInsOK) { if (capGR < nRIT) { capGR = nRIT + 256; GRP = jb_realloc(GRP, sizeof(int) * capGR); GOF = jb_realloc(GOF, sizeof(int) * capGR); }
        for (int i = 0; i < nRIT; ) { const RItem *R = &RIT[i]; int j = i + 1;
            if (R->md == 1 && R->df == 0 && R->col[3] >= 0.999f) while (j < nRIT) { const RItem *Q = &RIT[j]; if (Q->md != 1 || Q->buf != R->buf || Q->t != R->t || Q->cut != R->cut || Q->smo != R->smo || Q->mir != R->mir || Q->df != 0 || Q->col[3] < 0.999f) break; j++; }
            if (j - i < 2) { GRP[i] = 1; i++; continue; }
            GRP[i] = j - i; GOF[i] = nIB; if (capIB < (nIB + j - i) * 27) { capIB = (nIB + j - i) * 27 * 2 + 1024; IB = jb_realloc(IB, sizeof(float) * capIB); }
            for (int k = i; k < j; k++) { const RItem *Q = &RIT[k]; float *o = IB + (size_t)nIB * 27; memcpy(o, Q->M, 9 * 4); memcpy(o + 9, Q->S, 12); memcpy(o + 12, Q->P, 12); memcpy(o + 15, Q->col, 16); memcpy(o + 19, Q->gl, 12); o[22] = Q->sky; memcpy(o + 23, Q->uv, 16); nIB++; if (k > i) GRP[k] = 0; }
            i = j; }
        if (nIB) { G.BindBuffer(GL_ARRAY_BUFFER, glIns); G.BufferData(GL_ARRAY_BUFFER, sizeof(float) * 27 * nIB, IB, GL_STREAM_DRAW); FLC[5] += (long)sizeof(float) * 27 * nIB; } }
    static GLuint glImpB; GLint uIm = G.GetUniformLocation(p, "uIm");
    if (nIMPI) { if (!glImpB) G.GenBuffers(1, &glImpB); G.BindBuffer(GL_ARRAY_BUFFER, glImpB); G.BufferData(GL_ARRAY_BUFFER, sizeof(float) * 6 * nIMPI, IMPI, GL_STREAM_DRAW); FLC[5] += (long)sizeof(float) * 6 * nIMPI; }
    SDL_Texture *tB = NULL; int tOK = 0; float tw = 1, th = 1; unsigned bufB = 0; int haveB = 0, mdB = -1, texB = -1; float colB[4] = {-1, -1, -1, -1}, gnB = -1, dfB = -99, glB[3] = {-1, -1, -1}, skyB = -1, smB = -1, uvB[4] = {-9, -9, -9, -9}, tsB[2] = {-1, -1};
    for (int i = 0; i < nRIT; i++) {
        const RItem *R = &RIT[i]; SDL_Texture *t = R->t; int gn = glInsOK && nIB ? GRP[i] : 1; if (gn == 0) continue;
        { static int sk = -1; if (sk < 0) { const char *e = getenv("JDH_GLSKIP"); sk = e ? atoi(e) : 0; }   /* 측정용: 1 지형 · 2 잎 (잘라내기 모델) · 4 불투명 모델 · 8 풀 */
          if (sk && ((R->md == 0 && (sk & 1)) || (R->md == 1 && R->cut && (sk & 2)) || (R->md == 1 && !R->cut && (sk & 4)) || (R->md == 2 && (sk & 8)))) continue; }
        if (t != tB) { if (tB && tOK) SDL_GL_UnbindTexture(tB); tB = t; tOK = 0; tw = th = 1; if (t) { glBindTx(t, p, uTz, &tw, &th); tOK = tw != 0; } }
        if (t && !tOK) t = NULL;
        { int tm = t ? (R->cut ? 2 : 1) : 0; if (tm != texB) { G.Uniform1i(uTex, tm); texB = tm; } }
        if (tw != tsB[0] || th != tsB[1]) { G.Uniform2f(uTs, tw, th); tsB[0] = tw; tsB[1] = th; }
        if (memcmp(colB, R->col, sizeof colB)) { G.Uniform4f(uCol, R->col[0], R->col[1], R->col[2], R->col[3]); memcpy(colB, R->col, sizeof colB); }
        if (R->gn != gnB) { G.Uniform1f(uGn, R->gn); gnB = R->gn; } { int mv = gn >= 2 ? 3 : R->md; if (mv != mdB) { G.Uniform1i(uMd, mv); mdB = mv; } } if (R->df != dfB) { G.Uniform1f(uDf, R->df); dfB = R->df; }
        if (R->md && (float)R->smo != smB) { G.Uniform1f(uSm, (float)R->smo); smB = (float)R->smo; }
        if (R->md && gn < 2) { G.UniformMatrix3fv(uM, 1, GL_FALSE, R->M); G.Uniform3f(uMs, R->S[0], R->S[1], R->S[2]); G.Uniform3f(uMp, R->P[0], R->P[1], R->P[2]);
            if (memcmp(glB, R->gl, sizeof glB)) { G.Uniform3f(uGl, R->gl[0], R->gl[1], R->gl[2]); memcpy(glB, R->gl, sizeof glB); }
            if (R->sky != skyB) { G.Uniform1f(uSky, R->sky); skyB = R->sky; } if ((float)R->smo != smB) { G.Uniform1f(uSm, (float)R->smo); smB = (float)R->smo; }
            if (memcmp(uvB, R->uv, sizeof uvB)) { G.Uniform4f(uUv, R->uv[0], R->uv[1], R->uv[2], R->uv[3]); memcpy(uvB, R->uv, sizeof uvB); } }
        { int c = R->md == 1 ? 1 + R->mir : 0; if (c != cull) { if (!c) G.Disable(GL_CULL_FACE); else { G.Enable(GL_CULL_FACE); G.CullFace(GL_BACK); G.FrontFace(c == 1 ? RT_FRONT : (RT_FRONT == GL_CCW ? GL_CW : GL_CCW)); } cull = c; } }
        if (!haveB || R->buf != bufB) { G.BindBuffer(GL_ARRAY_BUFFER, R->buf); bufB = R->buf; haveB = 1;
            G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)0); G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, l));
            G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)offsetof(RV, u)); G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, g)); }
        if (R->col[3] < 0.999f) G.DepthMask(GL_FALSE);   /* 새 그림 겹치기 (옛 그림 위 · 같은 깊이) */
        if (R->md == 4) { G.BindBuffer(GL_ARRAY_BUFFER, glImpB); bufB = 0; haveB = 0;   /* 먼 나무 한 번에: iP · iS (자리 · 배율 · 회전) 만 · 두 번 (가까운 칸 · 이웃 칸 디더) */
            G.EnableVertexAttribArray(GLI[4]); G.VertexAttribPointer(GLI[4], 3, GL_FLOAT, GL_FALSE, 24, (void *)(size_t)(R->io * 24)); G.VertexAttribDivisor(GLI[4], 1);
            G.EnableVertexAttribArray(GLI[3]); G.VertexAttribPointer(GLI[3], 3, GL_FLOAT, GL_FALSE, 24, (void *)(size_t)(R->io * 24 + 12)); G.VertexAttribDivisor(GLI[3], 1);
            G.BindBuffer(GL_ARRAY_BUFFER, R->buf); G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)0); G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, l));
            G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(RV), (void *)offsetof(RV, u)); G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RV), (void *)offsetof(RV, g));
            if (dfB != 0) { G.Uniform1f(uDf, 0); dfB = 0; }
            for (int pass = 0; pass < 2; pass++) { G.Uniform4f(uIm, R->im[0], R->im[1], R->im[2], (float)pass); G.DrawArraysInstanced(GL_TRIANGLES, 0, R->n, R->ni); R3_BAT++; R3_INST += R->ni; }
            G.VertexAttribDivisor(GLI[4], 0); G.DisableVertexAttribArray(GLI[4]); G.VertexAttribDivisor(GLI[3], 0); G.DisableVertexAttribArray(GLI[3]); continue; }
        if (gn >= 2) { static const int SZ[8] = {3, 3, 3, 3, 3, 4, 4, 4}, OF[8] = {0, 3, 6, 9, 12, 15, 19, 23}; G.BindBuffer(GL_ARRAY_BUFFER, glIns);
            for (int q = 0; q < 8; q++) { G.EnableVertexAttribArray(GLI[q]); G.VertexAttribPointer(GLI[q], SZ[q], GL_FLOAT, GL_FALSE, 27 * 4, (void *)(size_t)((GOF[i] * 27 + OF[q]) * 4)); G.VertexAttribDivisor(GLI[q], 1); }
            G.DrawArraysInstanced(GL_TRIANGLES, 0, R->n, gn); R3_BAT++; R3_INST += gn; R3_BK[0]++;
            for (int q = 0; q < 8; q++) { G.VertexAttribDivisor(GLI[q], 0); G.DisableVertexAttribArray(GLI[q]); } }
        else { G.DrawArrays(GL_TRIANGLES, 0, R->n); R3_BAT++; R3_BK[R->md == 1 ? 1 : R->md == 2 ? 2 : 3]++; }
        if (R->col[3] < 0.999f) G.DepthMask(GL_TRUE);
    }
    if (tB && tOK) SDL_GL_UnbindTexture(tB);
    G.DisableVertexAttribArray(GLA_F); G.Disable(GL_CULL_FACE); G.FrontFace(GL_CCW); G.Uniform1i(uMd, 0); G.Uniform1f(uDf, 0);
    FL_RIT = nRIT; nRIT = 0;
}
typedef struct { float x, y, z; Uint8 c[4]; float u, v; Uint8 f[4]; float wx, wy, wz; } GLV;
/* T3B (층 → 먼 것부터 정렬된 T3O 차례) 를 GL 로: 층이 바뀌면 깊이를 지움 (바닥 층은 원래처럼 그 위의 것보다 먼저) · 불투명은 깊이를 씀 · 반투명은 깊이 검사만 */
/* (0.10.2) opx.setRealTransp — GL: 투명체 앞면 (법선 · 깊이 · 색) 을 따로 그린 판 + 앞면 · 뒷면 깊이 합 (32 비트 실수 판 · 더하기) → 장면 색 · 깊이를 베낀 텍스쳐와 합성
 *   반투명 (보통) 은 투명체 앞면 뒤 / 앞으로 나눠 합성 전 / 후에 그림 (셰이더 uRtM) · 안 되면 (FBO · 실수 텍스쳐 없음) 보통 반투명 */
typedef struct { float x, y, z; Uint8 c[4]; float n[4]; Uint8 b[4]; float sd; } RTV;
static struct {
    void (APIENTRY *GenFramebuffers)(GLsizei, GLuint *); void (APIENTRY *BindFramebuffer)(GLenum, GLuint); void (APIENTRY *FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
    GLenum (APIENTRY *CheckFramebufferStatus)(GLenum); void (APIENTRY *GenTextures)(GLsizei, GLuint *); void (APIENTRY *DeleteTextures)(GLsizei, const GLuint *);
    void (APIENTRY *CopyTexSubImage2D)(GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei); void (APIENTRY *ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat); GLenum (APIENTRY *GetError)(void); void (APIENTRY *GetFloatv)(GLenum, GLfloat *);
} GX;
static int RTG = -1; static GLuint rtFbo, rtT[12], rtPF, rtPT, rtPC, rtVb, rtQb; static int rtW, rtH, rtNM_; static GLint rtUf[4], rtUt[3], rtUc[8], rtUr[4], rtUl[2];
enum { RT_FN, RT_FC, RT_FB, RT_FD, RT_TH, RT_SC, RT_SD, RT_MN, RT_MB, RT_MC, RT_BN, RT_FX };   /* BN = 맨 앞 뒷면 (방향 · 깊이) · FX = 앞면 굴절률 */   /* MC = 맨 앞 금속의 반사까지 끝난 색 (유리 너머로 비칠 때 그대로) */   /* (0.10.2) MN · MB = 맨 앞 금속 (유리에 가려져도) */
static GLuint rtProg(const char *vs, const char *fs, int quad) {
    GLuint v = glSh(GL_VERTEX_SHADER, vs), f = v ? glSh(GL_FRAGMENT_SHADER, fs) : 0; if (!f) return 0;
    GLuint p = G.CreateProgram(); G.AttachShader(p, v); G.AttachShader(p, f);
    if (quad) G.BindAttribLocation(p, 1, "aQ"); else { G.BindAttribLocation(p, 1, "aP"); G.BindAttribLocation(p, 6, "aC"); G.BindAttribLocation(p, 7, "aN"); G.BindAttribLocation(p, 11, "aB"); G.BindAttribLocation(p, 12, "aS"); }
    G.LinkProgram(p); GLint ok = 0; G.GetProgramiv(p, GL_LINK_STATUS, &ok); return ok ? p : 0;
}
static int rtGLInit(void) {
    if (RTG >= 0) return RTG; RTG = 0;
    if (getenv("JDH_NORTGL")) return 0;
#define GXP(n) if (!(*(void **)&GX.n = SDL_GL_GetProcAddress("gl" #n))) return 0;
    GXP(GenFramebuffers) GXP(BindFramebuffer) GXP(FramebufferTexture2D) GXP(CheckFramebufferStatus) GXP(GenTextures) GXP(DeleteTextures) GXP(CopyTexSubImage2D) GXP(ClearColor) GXP(GetError) GXP(GetFloatv)
#undef GXP
    static const char *VS = "#version 120\nattribute vec3 aP; attribute vec4 aC; attribute vec4 aN; attribute vec4 aB; attribute float aS; uniform vec2 uVp; uniform vec4 uPj; varying vec4 vC, vN, vB; varying float vZ, vS;\n"
        "void main() { float z = aP.z; gl_Position = vec4((aP.x * uPj.z / uVp.x * 2.0 - 1.0) * z, (1.0 - aP.y * uPj.w / uVp.y * 2.0) * z, z * uPj.x + uPj.y, z); vC = aC; vN = aN; vB = aB; vZ = z; vS = aS; }\n";
    static const char *FSF = "#version 120\nvarying vec4 vC, vN, vB; varying float vZ, vS; uniform int uM;\n"
        "void main() { if (uM == 0) gl_FragColor = vec4(vN.x, vN.y, vZ, vN.w); else if (uM == 1) gl_FragColor = vC; else if (uM == 3) gl_FragColor = vec4(abs(vS), 0.0, 0.0, 1.0); else gl_FragColor = vB; }\n";
    static const char *FST = "#version 120\nvarying vec4 vC, vN, vB; varying float vZ, vS; uniform sampler2D uSD; uniform vec2 uVp2;\n"
        "void main() { if (vN.w < 0.0) discard; float d = texture2D(uSD, gl_FragCoord.xy / uVp2).r; if (gl_FragCoord.z > d + 1e-6) discard; gl_FragColor = vec4(vS > 0.0 ? -vZ : vZ, vS > 0.0 ? 1.0 : -1.0, 0.0, 0.0); }\n";
    static const char *VSQ = "#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n";
    static const char *FSC = "#version 120\nuniform sampler2D uSC, uSD, uTH, uFN, uFC, uFB, uMR, uMN, uMB, uMC, uBN, uFX; uniform float uMRo, uPh; uniform vec2 uVp; uniform vec2 uAB; uniform float uF, uTr; uniform vec3 uUp, uLc, uSk, uGr; uniform int uLn; uniform vec4 uLq[16];\n"
        "float lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n"
        "vec4 tFN(vec2 p) { return uPh > 0.5 ? texture2D(uMN, p) : texture2D(uFN, p); } vec4 tFC(vec2 p) { return uPh > 0.5 ? texture2D(uMB, p) : texture2D(uFC, p); } vec4 tFB(vec2 p) { return uPh > 0.5 ? texture2D(uMB, p) : texture2D(uFB, p); }\n"
        "vec3 colAt(vec2 p) { vec3 c = texture2D(uSC, p).rgb; vec4 fs = texture2D(uMN, p); float zq = lz(texture2D(uSD, p).r); if (fs.z > 0.0 && abs(fs.z - zq) < fs.z * 0.02) c = texture2D(uMC, p).rgb; return c; }\n"
        "float trc(vec3 d, vec3 Pf, vec3 n, float eta, float op, float th, float z0, out vec2 su, out vec3 od) { su = vec2(-1.0); vec3 t1 = refract(d, n, 1.0 / eta), P0 = Pf; od = t1;\n"   /* (0.10.2) 실제 앞면 · 뒷면 방향으로 꺾고 (못 나가면 안에서 튕김) 장면까지 따라감 · 1 닿음 0 못 닿음 −1 갇힘 */
        " if (op <= 0.0) { bool ok = false; for (int b = 0; b < 4; b++) { if (ok) break; bool toB = t1.z >= 0.0; float L = max(th, z0 * 0.002); vec3 nb = vec3(0.0, 0.0, -1.0); bool got = false;\n"
        "  for (int it = 0; it < 3; it++) { vec3 Q = P0 + t1 * L; if (Q.z < 0.05) break; vec2 sp = (uVp * 0.5 + uF * Q.xy / Q.z) / uVp; if (sp.x < 0.0 || sp.y < 0.0 || sp.x > 1.0 || sp.y > 1.0) break; vec4 s4 = toB ? texture2D(uBN, sp) : texture2D(uFN, sp); if (s4.z <= 0.0) break;\n"
        "   vec3 V = vec3((sp * uVp - uVp * 0.5) / uF, 1.0) * s4.z; nb = normalize(vec3(s4.xy, -sqrt(max(0.0, 1.0 - dot(s4.xy, s4.xy))))); got = true; float dn = dot(t1, nb); if (abs(dn) < 1e-3) break; L = clamp(dot(V - P0, nb) / dn, 0.0, z0 * 3.0); }\n"
        "  if (!got) { if (b == 0) P0 += t1 * min(th, z0 * 3.0); ok = true; break; } P0 += t1 * L; vec3 N = dot(t1, nb) > 0.0 ? -nb : nb; vec3 t2 = refract(t1, N, eta); if (dot(t2, t2) > 1e-6) { t1 = t2; ok = true; } else t1 = reflect(t1, N); }\n"
        "  if (!ok) return -1.0; }\n"
        " od = t1; float sA = 0.0, sB = -1.0, st = 0.0, ds = z0 * 0.01; vec2 lp = uVp * 0.5 + uF * P0.xy / P0.z;\n"
        " for (int it = 0; it < 400; it++) { float tn = st + ds; vec3 Qk = P0 + t1 * tn; if (Qk.z < 0.05) break; vec2 fp = uVp * 0.5 + uF * Qk.xy / Qk.z; float mv = abs(fp.x - lp.x) + abs(fp.y - lp.y); if (mv > 3.0 && ds > z0 * 1e-4) { ds *= 0.5; continue; }\n"
        "  if (fp.x < 0.0 || fp.y < 0.0 || fp.x > uVp.x || fp.y > uVp.y) break; st = tn; lp = fp; su = fp / uVp; if (Qk.z >= lz(texture2D(uSD, su).r)) { sB = st; break; } sA = st; if (mv < 1.0) ds *= 2.0; if (st > z0 * 200.0) break; }\n"
        " if (sB > 0.0) { for (int k = 0; k < 6; k++) { float sm = (sA + sB) * 0.5; vec3 Qm = P0 + t1 * sm; vec2 sk = (uVp * 0.5 + uF * Qm.xy / Qm.z) / uVp; if (Qm.z >= lz(texture2D(uSD, sk).r)) { sB = sm; su = sk; } else sA = sm; } } return sB > 0.0 ? 1.0 : 0.0; }\n"
        "vec3 smp(vec2 su, float fr, float z0, vec3 dflt) { if (su.x < 0.0 || su.y < 0.0 || su.x > 1.0 || su.y > 1.0 || lz(texture2D(uSD, su).r) <= z0) return dflt; vec3 c = colAt(su); vec3 ac = vec3(0.0); float aw = 0.0;\n"   /* 둘레를 폭 fr 만큼 섞음 · 둘레보다 훨씬 밝은 반짝임은 그대로 */
        " for (int j = 0; j < 16; j++) { vec2 p2 = su + (vec2(float(j - (j / 4) * 4), float(j / 4)) - 1.5) * (fr * 0.6667) / uVp; if (p2.x < 0.0 || p2.y < 0.0 || p2.x > 1.0 || p2.y > 1.0 || lz(texture2D(uSD, p2).r) <= z0) continue; ac += colAt(p2); aw += 1.0; }\n"
        " if (aw > 0.0) { vec3 bl = ac / aw; c = mix(c, bl, min(1.0, fr - 0.6) * (1.0 - smoothstep(0.15, 0.35, dot(c - bl, vec3(0.3, 0.59, 0.11))))); } return c; }\n"   /* (0.10.2) 비칠 곳이 금속이면 반사 · 반짝임까지 끝난 색 */
        "void main() { vec2 px = gl_FragCoord.xy, uv = px / uVp; vec4 fn = tFN(uv); if (fn.z <= 0.0 || (uPh > 0.5 && fn.w >= 0.0)) discard; float z0 = fn.z, zs = lz(texture2D(uSD, uv).r); if (z0 > zs * 1.0001) discard;\n"
        " vec4 t4 = texture2D(uTH, uv); float th = t4.r; float op = floor(t4.g + 0.5); if (op > 0.0) th += op * zs; th = max(th, 0.0);\n"
        " vec2 nn = vec2(0.0); float k = 0.0; for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { vec4 q = tFN((px + vec2(float(dx), float(dy))) / uVp); if (q.z > 0.0 && abs(q.z - z0) < z0 * 0.05) { nn += q.xy; k += 1.0; } }\n"
        " nn /= max(k, 1.0); vec3 n = vec3(nn, -sqrt(max(0.0, 1.0 - dot(nn, nn)))); n = normalize(n);\n"
        " vec3 v = vec3((px.x - uVp.x * 0.5) / uF, (px.y - uVp.y * 0.5) / uF, 1.0); float ct = abs(dot(n, v)) / length(v), e = 1.0 - ct, sch = 0.1 + 0.9 * e * e * e * e;\n"
        " vec4 S = tFC(uv), B = tFB(uv); float sg = fn.w, a0 = B.a; float Fv = a0 < 0.999 ? max(0.0, (S.a - a0) / (1.0 - a0)) : 0.0, F = min(1.0, max(Fv, sch));\n"
        " vec3 bg = texture2D(uSC, uv).rgb; float trap = 0.0;\n"
        " if (uPh < 0.5) { float eta = texture2D(uFX, uv).r; if (eta < 0.5) eta = 1.4; float dsp = (eta - 1.0) * 0.03; vec3 dI = v / length(v), P0 = v * z0, od, o2; vec2 su, sur, sub; float hz = B.a;\n"   /* (0.10.2 · 「실제 왜곡」) 색마다 굴절률 조금 다르게 (색 갈라짐) · 눈동자 가장자리에서 본 것과의 차이 = 흐림 */
        "  float rg = trc(dI, P0, n, eta, op, th, z0, su, od); if (trc(dI, P0, n, eta - dsp, op, th, z0, sur, o2) < 0.5) sur = su; if (trc(dI, P0, n, eta + dsp, op, th, z0, sub, o2) < 0.5) sub = su;\n"
        "  float coc = 0.0; for (int ax = 0; ax < 2; ax++) { vec3 e3 = ax == 0 ? vec3(z0 * 0.0015, 0.0, 0.0) : vec3(0.0, z0 * 0.0015, 0.0); vec2 h2; if (hz > 0.02 && rg > 0.5 && trc(normalize(P0 - e3), P0, n, eta, op, th, z0, h2, o2) > 0.5) coc = max(coc, length((h2 - su) * uVp)); }\n"
        "  { vec2 d1 = (sur - su) * uVp, d2 = (sub - su) * uVp; if (length(d1) > 3.0) sur = su + d1 * (3.0 / length(d1)) / uVp; if (length(d2) > 3.0) sub = su + d2 * (3.0 / length(d2)) / uVp; }\n"
        "  vec2 spx = su * uVp; float la = length(dFdx(spx)), lb = length(dFdy(spx)), fr = max(min(max(0.5 * max(la, lb), coc * hz * 3.0), 24.0), 3.0 * hz);\n"
        "  if (rg < -0.5) trap = 1.0; else if (rg < 0.5) { float ue = dot(od, uUp); bg = min(vec3(1.0), (mix(uGr, uSk, smoothstep(0.0, 1.0, clamp(ue + 0.6, 0.0, 1.0))) + pow(1.0 - abs(ue), 3.0) * 0.35) * 0.6); } else if (su.x >= 0.0) { vec3 cg = smp(su, fr, z0, bg); bg = vec3(smp(sur, fr, z0, cg).r, cg.g, smp(sub, fr, z0, cg).b); } }\n"
   /* (0.10.2) 비친 곳이 금속이면 반사까지 끝난 색 */
        " vec3 dd = v / length(v), rr = reflect(dd, n); float upr = dot(rr, uUp), tt = smoothstep(0.0, 1.0, clamp((upr + 0.6) / 1.0, 0.0, 1.0)), hz = pow(1.0 - abs(upr), 3.0) * 0.35;\n"" float spd = max(dot(rr, uLc), 0.0), spc = pow(spd, 200.0) * 2.5 + pow(spd, 12.0) * 0.35; vec3 Rc = mix(uGr, uSk, tt) + hz; vec3 P0 = v * z0; float hit = 0.0; vec3 hc = vec3(0.0);\n"" float sp0 = 0.0; for (int k2 = 1; k2 <= 24; k2++) { if (rr.z <= -0.95) break; float st = z0 * 0.03 * pow(float(k2), 1.35); vec3 Q = P0 + rr * st; if (Q.z < 0.05) break; vec2 sp2 = vec2(uVp.x * 0.5 + uF * Q.x / Q.z, uVp.y * 0.5 + uF * Q.y / Q.z);\n""   if (sp2.x < 0.0 || sp2.y < 0.0 || sp2.x >= uVp.x || sp2.y >= uVp.y) break; float zq = lz(texture2D(uSD, sp2 / uVp).r);\n""   if (Q.z > zq) { float lo = sp0, hi = st; for (int b = 0; b < 6; b++) { float md = (lo + hi) * 0.5; vec3 Qm = P0 + rr * md; if (Qm.z < 0.05) { lo = md; continue; } vec2 sm = vec2(uVp.x * 0.5 + uF * Qm.x / Qm.z, uVp.y * 0.5 + uF * Qm.y / Qm.z); if (Qm.z > lz(texture2D(uSD, sm / uVp).r)) hi = md; else lo = md; }\n""     Q = P0 + rr * hi; sp2 = vec2(uVp.x * 0.5 + uF * Q.x / Q.z, uVp.y * 0.5 + uF * Q.y / Q.z); zq = lz(texture2D(uSD, sp2 / uVp).r); if (Q.z - zq < (st - sp0) * 0.35 + z0 * 0.06) { vec4 h4 = texture2D(uSC, sp2 / uVp); if (h4.a < 0.25) break; if (uPh < 0.5) { vec4 fm = texture2D(uMN, sp2 / uVp); if (fm.z > 0.0 && abs(fm.z - zq) < fm.z * 0.02) h4 = vec4(texture2D(uMC, sp2 / uVp).rgb, 1.0); }\n""     float ed = min(min(sp2.x, uVp.x - 1.0 - sp2.x), min(sp2.y, uVp.y - 1.0 - sp2.y)) / 40.0; hit = min(1.0, ed) * clamp(float(24 - k2) / 6.0, 0.0, 1.0); hc = h4.rgb / max(h4.a, 1e-3); break; } } sp0 = st; }\n"" vec3 lg = vec3(0.0); for (int li = 0; li < 8; li++) { if (li >= uLn) break; vec4 a = uLq[li * 2], b2 = uLq[li * 2 + 1]; vec3 dl3 = a.xyz - P0; float dd = dot(dl3, dl3); if (dd > a.w || dd < 1e-8) continue; float s2 = dot(rr, dl3) / sqrt(dd); if (s2 <= 0.0) continue; float kk = 1.0 - dd / a.w; lg += b2.rgb * (pow(s2, 900.0) * 90.0 + pow(s2, 90.0) * 0.9) * kk * kk / (1.0 + dd * 0.05); }\n"
        " if (sg < 0.0) { vec3 Rm = min(vec3(20.0), Rc * 0.5 * (1.0 - hit) + hc * hit + spc + lg); if (sg < -1.5 && uMRo > 0.5) Rm = texture2D(uMR, uv).rgb + spc + lg; gl_FragColor = vec4(min(vec3(1.0), mix(texture2D(uSC, uv).rgb, B.rgb * Rm, a0)), 1.0); return; }\n"
        " Rc = min(vec3(20.0), (Rc * (1.0 - hit) + hc * hit) * 0.7 + S.rgb * 0.3 + spc + lg); if (trap > 0.5) bg = Rc * 0.8;\n"
        " float tr = max(uTr, 0.02), sk = 0.15 + 0.85 * (1.0 - tr), sa = sg * 0.125 / tr, T = exp(-sa * th), mx = max(B.r, max(B.g, B.b)); vec3 h = mx > 1e-4 ? B.rgb / mx : vec3(1.0); vec3 Tc = exp(-sa * th * (0.4 + 1.2 * (1.0 - h))); vec3 R = Rc;\n"
        " gl_FragColor = vec4((1.0 - F) * (bg * Tc + B.rgb * (1.0 - T) * sk) + F * R + (op > 0.0 ? 0.0 : 0.08 * clamp(1.0 - th / 0.2, 0.0, 1.0)) * R, 1.0); }\n";   /* (0.10.2) 닫힌 유리: 겉면 코팅처럼 반사를 조금 더 (렌즈 · 구슬에서도 반사가 보이게) */
    rtPF = rtProg(VS, FSF, 0); rtPT = rtProg(VS, FST, 0); rtPC = rtProg(VSQ, FSC, 1);
    if (!rtPF || !rtPT || !rtPC) { rt_sys("GLManager: 사실적 투명 셰이더를 만들지 못해 보통 반투명으로 그립니다"); return 0; }
    const char *nf[2] = {"uVp", "uPj"}; for (int i = 0; i < 2; i++) { rtUf[i] = G.GetUniformLocation(rtPF, nf[i]); rtUt[i] = G.GetUniformLocation(rtPT, nf[i]); }
    rtUf[2] = G.GetUniformLocation(rtPF, "uM"); rtUt[2] = G.GetUniformLocation(rtPT, "uVp2"); rtUf[3] = G.GetUniformLocation(rtPC, "uTr"); rtUr[0] = G.GetUniformLocation(rtPC, "uUp"); rtUr[1] = G.GetUniformLocation(rtPC, "uLc"); rtUr[2] = G.GetUniformLocation(rtPC, "uSk"); rtUr[3] = G.GetUniformLocation(rtPC, "uGr"); rtUl[0] = G.GetUniformLocation(rtPC, "uLn"); rtUl[1] = G.GetUniformLocation(rtPC, "uLq");
    const char *nc[8] = {"uVp", "uAB", "uF", "uSC", "uSD", "uTH", "uFN", "uFC"}; for (int i = 0; i < 8; i++) rtUc[i] = G.GetUniformLocation(rtPC, nc[i]);
    GLint pv; G.GetIntegerv(GL_CURRENT_PROGRAM, &pv);
    G.UseProgram(rtPT); G.Uniform1i(G.GetUniformLocation(rtPT, "uSD"), 4);
    G.UseProgram(rtPC); for (int i = 0; i < 6; i++) { static const char *sn[6] = {"uSC", "uSD", "uTH", "uFN", "uFC", "uFB"}; G.Uniform1i(G.GetUniformLocation(rtPC, sn[i]), 4 + i); } G.Uniform1i(G.GetUniformLocation(rtPC, "uMR"), 10); G.Uniform1i(G.GetUniformLocation(rtPC, "uMN"), 11); G.Uniform1i(G.GetUniformLocation(rtPC, "uMB"), 12); G.Uniform1i(G.GetUniformLocation(rtPC, "uMC"), 13); G.Uniform1i(G.GetUniformLocation(rtPC, "uBN"), 14); G.Uniform1i(G.GetUniformLocation(rtPC, "uFX"), 15);
    G.UseProgram((GLuint)pv);
    GX.GenFramebuffers(1, &rtFbo); GX.GenTextures(12, rtT); G.GenBuffers(1, &rtVb); G.GenBuffers(1, &rtQb);
    float q[6] = {-1, -1, 3, -1, -1, 3}; GLint ab; G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &ab); G.BindBuffer(GL_ARRAY_BUFFER, rtQb); G.BufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW); G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)ab);
    RTG = 1; return 1;
}
static int rtGLSize(int w, int h) {   /* 판 텍스쳐 (창 크기가 바뀌면 다시) */
    if (rtW == w && rtH == h) return 1;
    static const GLint IF[12] = {0x8814, GL_RGBA8, GL_RGBA8, 0x81A6, 0x8814, GL_RGBA8, 0x81A6, 0x8814, GL_RGBA8, GL_RGBA8, 0x8814, 0x8814}; static const GLenum FM[12] = {GL_RGBA, GL_RGBA, GL_RGBA, GL_DEPTH_COMPONENT, GL_RGBA, GL_RGBA, GL_DEPTH_COMPONENT, GL_RGBA, GL_RGBA, GL_RGBA, GL_RGBA, GL_RGBA};
    static const GLenum TY[12] = {GL_FLOAT, GL_UNSIGNED_BYTE, GL_UNSIGNED_BYTE, GL_UNSIGNED_INT, GL_FLOAT, GL_UNSIGNED_BYTE, GL_UNSIGNED_INT, GL_FLOAT, GL_UNSIGNED_BYTE, GL_UNSIGNED_BYTE, GL_FLOAT, GL_FLOAT};
    G.ActiveTexture(GL_TEXTURE4); GLint ob; G.GetIntegerv(GL_TEXTURE_BINDING_2D, &ob);
    for (int i = 0; i < 12; i++) { G.BindTexture(GL_TEXTURE_2D, rtT[i]); G.TexImage2D(GL_TEXTURE_2D, 0, IF[i], w, h, 0, FM[i], TY[i], NULL); GLint fl = (i == RT_SC || i == RT_MC) ? GL_LINEAR : GL_NEAREST;   /* 비칠 색은 부드럽게 섞어 읽음 */
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fl); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fl);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (FM[i] == GL_DEPTH_COMPONENT) G.TexParameteri(GL_TEXTURE_2D, 0x884C /* COMPARE_MODE */, GL_NONE); }
    G.BindTexture(GL_TEXTURE_2D, (GLuint)ob); G.ActiveTexture(GL_TEXTURE0);
    GLint of; G.GetIntegerv(0x8CA6, &of); GX.BindFramebuffer(0x8D40, rtFbo);
    GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, rtT[RT_FD], 0); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_FN], 0); int ok1 = GX.CheckFramebufferStatus(0x8D40) == 0x8CD5;
    GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_TH], 0); int ok2 = GX.CheckFramebufferStatus(0x8D40) == 0x8CD5;
    GX.BindFramebuffer(0x8D40, (GLuint)of);
    if (!ok1 || !ok2) { rt_sys("GLManager: 사실적 투명 판을 만들지 못해 보통 반투명으로 그립니다"); RTG = 0; return 0; }
    rtW = w; rtH = h; return 1;
}
static void rtAttr(int on) {
    static const GLuint L[5] = {1, 6, 7, 11, 12};
    if (!on) { for (int i = 0; i < 5; i++) G.DisableVertexAttribArray(L[i]); return; }
    for (int i = 0; i < 5; i++) G.EnableVertexAttribArray(L[i]);
    G.VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(RTV), (void *)0); G.VertexAttribPointer(6, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RTV), (void *)offsetof(RTV, c));
    G.VertexAttribPointer(7, 4, GL_FLOAT, GL_FALSE, sizeof(RTV), (void *)offsetof(RTV, n)); G.VertexAttribPointer(11, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(RTV), (void *)offsetof(RTV, b));
    G.VertexAttribPointer(12, 1, GL_FLOAT, GL_FALSE, sizeof(RTV), (void *)offsetof(RTV, sd));
}
static int rtNF, rtNB;   /* 앞면 · 뒷면 꼭짓점 수 (rtVb = 앞면 다음 뒷면) */
static int rtGLFront(int w, int h, double n, double f) {   /* 0 = 이 프레임은 보통 반투명으로 */
    int nr = 0; for (int i = 0; i < nT3B; i++) if (T3B[i].rt) nr++;
    if (!nr || !rtGLInit() || !rtGLSize(w, h)) return 0;
    static RTV *V; static int cap; if (cap < nr * 3) { cap = nr * 3 + 3072; V = jb_realloc(V, sizeof(RTV) * cap); }
    int k = 0;
    for (int pass = 1; pass <= 2; pass++) for (int i = 0; i < nT3B; i++) { const Tri3 *T = &T3B[i]; if (T->rt != pass) continue;
        float P[3][3]; for (int q = 0; q < 3; q++) { float z = T->cz[q] > 1e-6f ? T->cz[q] : T->depth; P[q][0] = (T->v[q].position.x - C3W / 2) * z / C3f; P[q][1] = -(T->v[q].position.y - C3H / 2) * z / C3f; P[q][2] = z; }
        float a[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]}, b[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]};
        float nx = a[1] * b[2] - a[2] * b[1], ny = a[2] * b[0] - a[0] * b[2], nz = a[0] * b[1] - a[1] * b[0], l = sqrtf(nx * nx + ny * ny + nz * nz); if (l < 1e-12f) l = 1; nx /= l; ny /= l; nz /= l;
        if (nx * P[0][0] + ny * P[0][1] + nz * P[0][2] > 0) { nx = -nx; ny = -ny; }
        for (int q = 0; q < 3; q++) { RTV *o = &V[k++]; o->x = T->v[q].position.x; o->y = T->v[q].position.y; o->z = P[q][2]; memcpy(o->c, &T->v[q].color, 4); rtVN(T, q, P[q], nx, ny, &o->n[0], &o->n[1]); o->n[2] = 0; o->n[3] = T->sg;
            o->b[0] = T->bc[0]; o->b[1] = T->bc[1]; o->b[2] = T->bc[2]; o->b[3] = T->a0; o->sd = (pass == 1 ? 1.0f : -1.0f) * (T->ior > 0 ? T->ior : 1.4f); }
        if (pass == 1) rtNF = k;
    }
    rtNB = k - rtNF;
    int m0 = k, nm = 0; for (int i = 0; i < nT3B; i++) if (T3B[i].rt == 1 && T3B[i].sg < 0) nm++;   /* (0.10.2) 금속 앞면을 한 번 더 (유리 뒤 금속의 반사용) */
    if (nm) { if (cap < k + nm * 3) { cap = k + nm * 3 + 3072; V = jb_realloc(V, sizeof(RTV) * cap); } for (int j = 0; j < rtNF; j += 3) if (V[j].n[3] < 0) { memcpy(&V[k], &V[j], sizeof(RTV) * 3); k += 3; } }
    int rtNM = k - m0; rtNM_ = rtNM;
    GLint of; G.GetIntegerv(0x8CA6, &of); GLfloat cc[4]; GX.GetFloatv(GL_COLOR_CLEAR_VALUE, cc);   /* SDL 이 지우는 색을 기억하므로 되돌림 */
    G.BindBuffer(GL_ARRAY_BUFFER, rtVb); G.BufferData(GL_ARRAY_BUFFER, sizeof(RTV) * k, V, GL_STREAM_DRAW);
    GX.BindFramebuffer(0x8D40, rtFbo); GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, rtT[RT_FD], 0); G.Viewport(0, 0, w, h);
    G.UseProgram(rtPF); G.Uniform2f(rtUf[0], (float)w, (float)h); G.Uniform4f(rtUf[1], (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1);
    rtAttr(1); G.Disable(GL_BLEND); G.Disable(GL_POLYGON_OFFSET_FILL); G.Enable(GL_DEPTH_TEST);
    for (int m = 0; m < 4; m++) {   /* 0 법선 · 깊이 · 흡수 → 1 앞면 색 → 2 몸 색 · 원래 알파 → 3 굴절률 (같은 깊이 = 맨 앞 면) */
        static const int TX[4] = {RT_FN, RT_FC, RT_FB, RT_FX}; GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[TX[m]], 0);
        GX.ClearColor(0, 0, 0, 0); if (!m) { G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); G.DepthFunc(GL_LESS); } else { G.Clear(GL_COLOR_BUFFER_BIT); G.DepthMask(GL_FALSE); G.DepthFunc(GL_LEQUAL); }
        G.Uniform1i(rtUf[2], m); if (rtNF) G.DrawArrays(GL_TRIANGLES, 0, rtNF);
    }
    GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_BN], 0); GX.ClearColor(0, 0, 0, 0); G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); G.DepthFunc(GL_LESS);   /* (0.10.2) 맨 앞 뒷면: 방향 · 깊이 (빛이 실제로 나가는 면) */
    G.Uniform1i(rtUf[2], 0); if (rtNB) G.DrawArrays(GL_TRIANGLES, rtNF, rtNB);
    for (int m = 0; m < 3; m += 2) {   /* 맨 앞 금속만: 0 법선 → MN · 2 몸 색 · 반사율 → MB */
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[m ? RT_MB : RT_MN], 0); GX.ClearColor(0, 0, 0, 0);
        if (!m) { G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); G.DepthFunc(GL_LESS); } else { G.Clear(GL_COLOR_BUFFER_BIT); G.DepthMask(GL_FALSE); G.DepthFunc(GL_LEQUAL); }
        G.Uniform1i(rtUf[2], m); if (rtNM) G.DrawArrays(GL_TRIANGLES, m0, rtNM);
    }
    rtAttr(0); GX.BindFramebuffer(0x8D40, (GLuint)of); GX.ClearColor(cc[0], cc[1], cc[2], cc[3]); G.Viewport(0, 0, w, h); G.DepthMask(GL_TRUE); G.DepthFunc(GL_LEQUAL); G.Enable(GL_BLEND);
    G.ActiveTexture(GL_TEXTURE3); G.BindTexture(GL_TEXTURE_2D, rtT[RT_FN]); G.ActiveTexture(GL_TEXTURE0);   /* 보통 반투명이 앞면 뒤 / 앞을 가름 (uRtD) */
    return 1;
}
static void rtGLComp(int w, int h, double n, double f) {   /* 장면 베끼기 → 두께 → 합성 (원래 판에) */
    GLint of; G.GetIntegerv(0x8CA6, &of); GLfloat cc[4]; GX.GetFloatv(GL_COLOR_CLEAR_VALUE, cc);
    G.ActiveTexture(GL_TEXTURE4); G.BindTexture(GL_TEXTURE_2D, rtT[RT_SD]); GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    G.ActiveTexture(GL_TEXTURE5); G.BindTexture(GL_TEXTURE_2D, rtT[RT_SC]); GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    G.ActiveTexture(GL_TEXTURE4); G.BindTexture(GL_TEXTURE_2D, rtT[RT_SD]);
    /* 두께: 앞면 −z · 뒷면 +z (더하기) · 장면 깊이 뒤는 버림 */
    GX.BindFramebuffer(0x8D40, rtFbo); GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_TH], 0);
    G.Viewport(0, 0, w, h); GX.ClearColor(0, 0, 0, 0); G.Clear(GL_COLOR_BUFFER_BIT); G.Disable(GL_DEPTH_TEST); G.Enable(GL_BLEND); G.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    G.UseProgram(rtPT); G.Uniform2f(rtUt[0], (float)w, (float)h); G.Uniform4f(rtUt[1], (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1); G.Uniform2f(rtUt[2], (float)w, (float)h);
    G.BindBuffer(GL_ARRAY_BUFFER, rtVb); rtAttr(1); G.DrawArrays(GL_TRIANGLES, 0, rtNF + rtNB); rtAttr(0);
    GX.BindFramebuffer(0x8D40, (GLuint)of); GX.ClearColor(cc[0], cc[1], cc[2], cc[3]); G.Viewport(0, 0, w, h);
    static const int TX[6] = {RT_SC, RT_SD, RT_TH, RT_FN, RT_FC, RT_FB}; for (int i = 0; i < 6; i++) { G.ActiveTexture(GL_TEXTURE4 + i); G.BindTexture(GL_TEXTURE_2D, rtT[TX[i]]); }
    G.ActiveTexture(GL_TEXTURE0); G.Disable(GL_BLEND); G.Disable(GL_DEPTH_TEST);
    G.UseProgram(rtPC); G.Uniform2f(rtUc[0], (float)w, (float)h); G.Uniform2f(rtUc[1], (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n))); G.Uniform1f(rtUc[2], (float)C3f); G.Uniform1f(rtUf[3], (float)OPX_TR); { float R12[12]; rtReflU(R12); G.Uniform3f(rtUr[0], R12[0], R12[1], R12[2]); G.Uniform3f(rtUr[1], R12[3], R12[4], R12[5]); G.Uniform3f(rtUr[2], R12[6], R12[7], R12[8]); G.Uniform3f(rtUr[3], R12[9], R12[10], R12[11]); float LT[65]; int nl = rtLightsU(LT); float L4[64]; for (int i = 0; i < nl; i++) { memcpy(L4 + i * 8, LT + 1 + i * 8, 3 * 4); L4[i * 8 + 3] = LT[1 + i * 8 + 6]; memcpy(L4 + i * 8 + 4, LT + 1 + i * 8 + 3, 3 * 4); L4[i * 8 + 7] = 0; } G.Uniform1i(rtUl[0], nl); if (nl) G.Uniform4fv(rtUl[1], nl * 2, L4); }
    G.ActiveTexture(GL_TEXTURE0 + 10); G.BindTexture(GL_TEXTURE_2D, MIRON ? (GLuint)MRTEX : 0); G.ActiveTexture(GL_TEXTURE0 + 11); G.BindTexture(GL_TEXTURE_2D, rtT[RT_MN]); G.ActiveTexture(GL_TEXTURE0 + 12); G.BindTexture(GL_TEXTURE_2D, rtT[RT_MB]); G.ActiveTexture(GL_TEXTURE0 + 14); G.BindTexture(GL_TEXTURE_2D, rtT[RT_BN]); G.ActiveTexture(GL_TEXTURE0 + 15); G.BindTexture(GL_TEXTURE_2D, rtT[RT_FX]); G.ActiveTexture(GL_TEXTURE0); G.Uniform1f(G.GetUniformLocation(rtPC, "uMRo"), MIRON ? 1.0f : 0.0f);   /* (0.10.2) 평면 거울 그림 */
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb); G.EnableVertexAttribArray(1); G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    { GLint uph = G.GetUniformLocation(rtPC, "uPh");
      if (rtNM_ > 0) {   /* (0.10.2) 1 단계: 맨 앞 금속의 반사 · 반짝임까지 끝난 색 → MC (유리 너머로 비칠 때 그대로 씀) */
        GX.BindFramebuffer(0x8D40, rtFbo); GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, 0, 0); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, rtT[RT_MC], 0);
        G.ActiveTexture(GL_TEXTURE0 + 13); G.BindTexture(GL_TEXTURE_2D, 0); G.ActiveTexture(GL_TEXTURE0);
        G.Uniform1f(uph, 1.0f); G.DrawArrays(GL_TRIANGLES, 0, 3); G.Uniform1f(uph, 0.0f); GX.BindFramebuffer(0x8D40, (GLuint)of); }
      G.ActiveTexture(GL_TEXTURE0 + 13); G.BindTexture(GL_TEXTURE_2D, rtT[RT_MC]); G.ActiveTexture(GL_TEXTURE0); G.Uniform1f(uph, 0.0f); }
    G.DrawArrays(GL_TRIANGLES, 0, 3); G.DisableVertexAttribArray(1);
    for (int u = 13; u <= 15; u++) { G.ActiveTexture(GL_TEXTURE0 + u); G.BindTexture(GL_TEXTURE_2D, 0); } G.ActiveTexture(GL_TEXTURE0);
    G.Enable(GL_BLEND); G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); G.Enable(GL_DEPTH_TEST); G.DepthFunc(GL_LEQUAL);
    G.ActiveTexture(GL_TEXTURE3); G.BindTexture(GL_TEXTURE_2D, rtT[RT_FN]); G.ActiveTexture(GL_TEXTURE0);
}
static void glDraw3(void) {
    impFlushGpu();
    static GLV *VB; static int cap; int n3 = nT3B * 3;
    { static int sk = -1; if (sk < 0) { const char *e = getenv("JDH_GLSKIP"); sk = e ? atoi(e) : 0; } if (sk & 16) nT3B = n3 = 0; }   /* 측정용: 16 흘려 보내는 삼각형 */
    if (cap < n3) { cap = n3 + 3072; VB = jb_realloc(VB, sizeof(GLV) * cap); }
    float zmax = 1, zmin = 1e30f;
    for (int i = 0; i < nT3B; i++) { const Tri3 *T = &T3B[T3O[i]]; GLV *o = &VB[i * 3]; for (int k = 0; k < 3; k++) { o[k].x = T->v[k].position.x; o[k].y = T->v[k].position.y; o[k].z = T->cz[k]; memcpy(o[k].c, &T->v[k].color, 4); o[k].u = T->v[k].tex_coord.x; o[k].v = T->v[k].tex_coord.y; memcpy(o[k].f, T->fg[k], 4); if (nWAT) { double cx = (o[k].x - C3W / 2) * T->cz[k] / C3f, cy = (C3H / 2 - o[k].y) * T->cz[k] / C3f, cz = T->cz[k]; o[k].wx = (float)(C3E[0] + cx * C3R[0] + cy * C3U[0] + cz * C3F[0]); o[k].wy = (float)(C3E[1] + cx * C3R[1] + cy * C3U[1] + cz * C3F[1]); o[k].wz = (float)(C3E[2] + cx * C3R[2] + cy * C3U[2] + cz * C3F[2]); } if (T->cz[k] > zmax) zmax = T->cz[k]; if (T->cz[k] < zmin) zmin = T->cz[k]; } }
    SDL_RenderFlush(ren);
    GLint prog, abuf, vp[4], atex, tex2, bs[4]; GLboolean blend = G.IsEnabled(GL_BLEND), dt = G.IsEnabled(GL_DEPTH_TEST), va = G.IsEnabled(GL_VERTEX_ARRAY), ca = G.IsEnabled(GL_COLOR_ARRAY), ta = G.IsEnabled(GL_TEXTURE_COORD_ARRAY), dm;
    G.GetIntegerv(GL_CURRENT_PROGRAM, &prog); G.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &abuf); G.GetIntegerv(GL_VIEWPORT, vp); G.GetIntegerv(GL_ACTIVE_TEXTURE, &atex); G.ActiveTexture(GL_TEXTURE0); G.GetIntegerv(GL_TEXTURE_BINDING_2D, &tex2);
    G.GetIntegerv(GL_BLEND_SRC_RGB, &bs[0]); G.GetIntegerv(GL_BLEND_DST_RGB, &bs[1]); G.GetIntegerv(GL_BLEND_SRC_ALPHA, &bs[2]); G.GetIntegerv(GL_BLEND_DST_ALPHA, &bs[3]);
    { GLint m; G.GetIntegerv(GL_DEPTH_WRITEMASK, &m); dm = m ? GL_TRUE : GL_FALSE; }
    if (va) G.DisableClientState(GL_VERTEX_ARRAY); if (ca) G.DisableClientState(GL_COLOR_ARRAY); if (ta) G.DisableClientState(GL_TEXTURE_COORD_ARRAY);
    int w = (int)C3W, h = (int)C3H; G.Viewport(0, 0, w, h);
    if (nRIT && RZMAX > zmax) zmax = (float)RZMAX;
    double n = glNear(zmin), f = zmax * 1.05 + 1;
    int ret = nRIT > 0;
    G.Enable(GL_BLEND); G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); G.Enable(GL_DEPTH_TEST); G.DepthFunc(GL_LEQUAL);
    if (ret) { ritSort(); glDrawRet(w, h, n, f); }
    int rtg = rtGLFront(w, h, n, f);   /* (0.10.2) 사실적 투명 앞면 판 (없으면 0) */
    G.UseProgram(glProg); G.Uniform2f(glUvp, (float)w, (float)h); G.Uniform4f(glUpj, (float)((f + n) / (f - n)), (float)(-2 * f * n / (f - n)), 1, 1);
    { int nw = nWAT > 4 ? 4 : nWAT; G.Uniform1i(glUwn, nw); G.Uniform1i(glUwu, WUND < 4 ? WUND : -1); G.Uniform3f(glUeye, (float)C3E[0], (float)C3E[1], (float)C3E[2]);   /* (0.10.1) 물 흐림은 셰이더가 픽셀마다 */
      float wb[16], wl[16], wc[12]; for (int k = 0; k < nw; k++) { for (int q = 0; q < 4; q++) wb[k * 4 + q] = (float)WAT[k][q]; wl[k * 4] = (float)WAT[k][4]; wl[k * 4 + 1] = (float)WAT[k][5]; wl[k * 4 + 2] = wl[k * 4 + 3] = 0; for (int q = 0; q < 3; q++) wc[k * 3 + q] = (float)(WAT[k][6 + q] / 255); }
      if (nw) { G.Uniform4fv(glUwb, nw, wb); G.Uniform4fv(glUwl, nw, wl); G.Uniform3fv(glUwc, nw, wc); } }
    G.Enable(GL_BLEND); G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    G.Enable(GL_DEPTH_TEST); G.DepthFunc(GL_LEQUAL);
    G.BindBuffer(GL_ARRAY_BUFFER, glVbo); if (n3) { G.BufferData(GL_ARRAY_BUFFER, sizeof(GLV) * n3, VB, GL_STREAM_DRAW); FLC[5] += (long)sizeof(GLV) * n3; }
    G.EnableVertexAttribArray(GLA_P); G.EnableVertexAttribArray(GLA_C); G.EnableVertexAttribArray(GLA_T); G.EnableVertexAttribArray(GLA_F); G.EnableVertexAttribArray(GLA_W); G.VertexAttribPointer(GLA_W, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, wx));
    G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, f));
    G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)0); G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, c)); G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, u));
    G.Uniform2f(glUrtv, (float)w, (float)h); G.Uniform1i(glUrtm, 0);
    int lay = ret ? 0 : 0x7fffffff;   /* 붙박이 지형을 그렸으면 깊이는 이미 지움 (같은 층 0) */
    for (int pass = 0; pass < (rtg ? 2 : 1); pass++) {   /* (0.10.2) 투명체가 있으면: 0 = 불투명 + 투명체 앞면 뒤의 반투명 → 합성 → 1 = 앞면 앞의 반투명 */
    if (pass) { rtGLComp(w, h, n, f); G.UseProgram(glProg); G.BindBuffer(GL_ARRAY_BUFFER, glVbo);
    G.EnableVertexAttribArray(GLA_P); G.EnableVertexAttribArray(GLA_C); G.EnableVertexAttribArray(GLA_T); G.EnableVertexAttribArray(GLA_F); G.EnableVertexAttribArray(GLA_W); G.VertexAttribPointer(GLA_W, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, wx));
    G.VertexAttribPointer(GLA_F, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, f));
    G.VertexAttribPointer(GLA_P, 3, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)0); G.VertexAttribPointer(GLA_C, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GLV), (void *)offsetof(GLV, c)); G.VertexAttribPointer(GLA_T, 2, GL_FLOAT, GL_FALSE, sizeof(GLV), (void *)offsetof(GLV, u));
    }
    for (int i = 0; i < nT3B; ) {   /* 같은 텍스쳐 · 같은 층 · 같은 깊이 쓰기가 이어지는 동안 한 번에 */
        const Tri3 *T0 = &T3B[T3O[i]]; SDL_Texture *t = T0->t; int L = T0->lay;
        int op = T0->v[0].color.a == 255 && T0->v[1].color.a == 255 && T0->v[2].color.a == 255 && L != 0x30000000 && !T0->bl, cut = op && T0->t && T0->fr == 2;
        int j = i + 1;
        if (T0->rt && T0->sg >= 0) { while (j < nT3B && T3B[T3O[j]].rt && T3B[T3O[j]].sg >= 0) j++; i = j; continue; }   /* 투명체는 따로 (rtGLFront · rtGLComp) · 금속 (sg < 0) 은 여기서도 그림 (텍스쳐 · 빛 = 합성의 바탕색) */
        if (pass && op) { i = j; continue; }
        while (j < nT3B) { const Tri3 *T = &T3B[T3O[j]]; if (T->rt && T->sg >= 0) break; if (T->bl != T0->bl) break; int o2 = T->v[0].color.a == 255 && T->v[1].color.a == 255 && T->v[2].color.a == 255 && T->lay != 0x30000000 && !T->bl; if (T->t != t || T->lay != L || o2 != op || (o2 && T->fr == 2) != cut || T->gd != T0->gd || T->df != T0->df) break; j++; }
        if (L != lay && !pass) { G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_DEPTH_BUFFER_BIT); lay = L; }
        G.DepthMask(op ? GL_TRUE : GL_FALSE);
        if (T0->gd) { G.Enable(GL_POLYGON_OFFSET_FILL); G.PolygonOffset(1, 4); } else G.Disable(GL_POLYGON_OFFSET_FILL);
        float tw = 1, th = 1;
        if (t) { SDL_SetTextureColorMod(t, 255, 255, 255); SDL_SetTextureAlphaMod(t, 255); if (SDL_GL_BindTexture(t, &tw, &th)) t = NULL; else G.UseProgram(glProg); }
        if (t) {   /* (0.10.1) 밉맵: 화면에서 보이는 크기대로 줄인 단계를 GPU 가 골라 씀 (풀 · 잎도) · 텍스쳐를 처음 쓰거나 다시 구웠을 때 한 번 만듦 */
            if (SDL_GetTextureUserData(t) != (void *)1) { G.GenerateMipmap(GL_TEXTURE_2D); SDL_SetTextureUserData(t, (void *)1); { int qw = 0, qh = 0; SDL_QueryTexture(t, NULL, NULL, &qw, &qh); FLC[1]++; FLC[2] += (long)qw * qh * 4; } }
            G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); if (glAniso > 0) G.TexParameterf(GL_TEXTURE_2D, 0x84FE, glAniso);
            int qw = 1, qh = 1; SDL_QueryTexture(t, NULL, NULL, &qw, &qh); G.Uniform2f(glUtz, (float)qw / (tw > 0 ? tw : 1), (float)qh / (th > 0 ? th : 1));
        }
        G.Uniform1i(glUrtm, rtg && !op ? (pass ? 2 : 1) : 0);
        G.Uniform1i(glUtex, t ? (cut ? 2 : 1) : 0); G.Uniform2f(glUts, tw, th); G.Uniform1f(glUdf, T0->df / 16.0f);
        if (T0->bl) G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);   /* (0.10.2) 더해 섞기 (setObjBlend · 불꽃) */
        G.DrawArrays(GL_TRIANGLES, i * 3, (j - i) * 3); R3_BAT++;
        if (T0->bl) G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        if (t) SDL_GL_UnbindTexture(t);
        i = j;
    }
    }
    G.Disable(GL_POLYGON_OFFSET_FILL);
    G.DisableVertexAttribArray(GLA_P); G.DisableVertexAttribArray(GLA_C); G.DisableVertexAttribArray(GLA_T); G.DisableVertexAttribArray(GLA_F); G.DisableVertexAttribArray(GLA_W);
    G.BindBuffer(GL_ARRAY_BUFFER, (GLuint)abuf); G.UseProgram((GLuint)prog);
    G.DepthMask(dm); if (!dt) G.Disable(GL_DEPTH_TEST);
    G.BlendFuncSeparate((GLenum)bs[0], (GLenum)bs[1], (GLenum)bs[2], (GLenum)bs[3]); if (!blend) G.Disable(GL_BLEND);
    if (va) G.EnableClientState(GL_VERTEX_ARRAY); if (ca) G.EnableClientState(GL_COLOR_ARRAY); if (ta) G.EnableClientState(GL_TEXTURE_COORD_ARRAY);
    G.ActiveTexture(GL_TEXTURE0); G.BindTexture(GL_TEXTURE_2D, (GLuint)tex2);
    G.Viewport(vp[0], vp[1], vp[2], vp[3]); G.ActiveTexture((GLenum)atex);
}
#else
/* (0.10.1) wasm: 같은 삼각형 · 묶음을 JS (jbw.mjs gl3) 에 한 번에 넘김 — WebGL2 · 같은 셰이더 (GLSL 300 es) */
__attribute__((import_module("jbwg"), import_name("gl3ok"))) int jbwg_gl3ok(void);
__attribute__((import_module("jbwg"), import_name("gl3"))) void jbwg_gl3(const void *vb, int nv, const int *bat, int nb, const float *u);
int jbw_tex_id(SDL_Texture *t);
typedef struct { float x, y, z; Uint8 c[4]; float u, v; Uint8 f[4]; float wx, wy, wz; } GLV;
__attribute__((import_module("jbwg"), import_name("rbuf"))) int jbwg_rbuf(int old, const void *v, int n);
__attribute__((import_module("jbwg"), import_name("rdel"))) void jbwg_rdel(int id);
__attribute__((import_module("jbwg"), import_name("gl3r"))) void jbwg_gl3r(const float *it, int n, const float *u);
__attribute__((import_module("jbwg"), import_name("gl3i"))) void jbwg_gl3i(const float *ib, int n);
__attribute__((import_module("jbwg"), import_name("gl3t"))) int jbwg_gl3t(const void *v, int nf, int nb, const float *u);
__attribute__((import_module("jbwg"), import_name("mir"))) int jbwg_mir(int on, int r, int g, int b);   /* (0.10.2) 평면 반사 그림 판 (1 = 켜고 비움 · 0 = 화면으로) */   /* (0.10.2) opx.setRealTransp — 1 = JS 가 맡음 */
typedef struct { float x, y, z; Uint8 c[4]; float n[4]; Uint8 b[4]; float sd; } RTV;
static int rtOK(void) { static int ok = -1; if (ok < 0) { const char *e = getenv("JDH_NORETAIN"); ok = !(e && *e == '1'); } return GLON && ok && !MIRP; }
static unsigned rtUp(unsigned old, const RV *v, int n) { if (old) RT_BGEN++; return (unsigned)jbwg_rbuf((int)old, v, n); }
static void rtDel(unsigned b) { RT_BGEN++; if (b) jbwg_rdel((int)b); }
static int glInit(void) { int ok = jbwg_gl3ok(); if (ok) rt_sys("GLManager: 3D 를 GPU 로 그립니다 (WebGL2)"); else rt_sys("GLManager: WebGL2 가 없어 원래 그리기로 그립니다"); return ok; }
static void impFlushGpu(void); static float *IMPI; static int nIMPI;
static void glDraw3(void) {
    impFlushGpu();
    static GLV *VB; static int cap, *BT, bcap; int n3 = nT3B * 3;
    if (!nT3B && !nRIT) return;
    if (cap < n3) { cap = n3 + 3072; VB = jb_realloc(VB, sizeof(GLV) * cap); }
    float zmax = 1, zmin = 1e30f;
    for (int i = 0; i < nT3B; i++) { const Tri3 *T = &T3B[T3O[i]]; GLV *o = &VB[i * 3]; for (int k = 0; k < 3; k++) { o[k].x = T->v[k].position.x; o[k].y = T->v[k].position.y; o[k].z = T->cz[k]; memcpy(o[k].c, &T->v[k].color, 4); o[k].u = T->v[k].tex_coord.x; o[k].v = T->v[k].tex_coord.y; memcpy(o[k].f, T->fg[k], 4); o[k].wx = o[k].wy = o[k].wz = 0; if (nWAT) { double cx = (o[k].x - C3W / 2) * T->cz[k] / C3f, cy = (C3H / 2 - o[k].y) * T->cz[k] / C3f, cz = T->cz[k]; o[k].wx = (float)(C3E[0] + cx * C3R[0] + cy * C3U[0] + cz * C3F[0]); o[k].wy = (float)(C3E[1] + cx * C3R[1] + cy * C3U[1] + cz * C3F[1]); o[k].wz = (float)(C3E[2] + cx * C3R[2] + cy * C3U[2] + cz * C3F[2]); } if (T->cz[k] > zmax) zmax = T->cz[k]; if (T->cz[k] < zmin) zmin = T->cz[k]; } }
    if (nRIT && RZMAX > zmax) zmax = (float)RZMAX;
    float U[364]; memset(U, 0, sizeof U);
    double n = glNear(zmin), f = zmax * 1.05 + 1;
    U[0] = (float)C3W; U[1] = (float)C3H; U[2] = (float)((f + n) / (f - n)); U[3] = (float)(-2 * f * n / (f - n));
    int nw = nWAT > 4 ? 4 : nWAT; U[4] = (float)nw; U[5] = (float)(WUND < 4 ? WUND : -1); U[6] = (float)C3E[0]; U[7] = (float)C3E[1]; U[8] = (float)C3E[2];
    for (int k = 0; k < nw; k++) { for (int q = 0; q < 4; q++) U[12 + k * 4 + q] = (float)WAT[k][q]; U[28 + k * 4] = (float)WAT[k][4]; U[28 + k * 4 + 1] = (float)WAT[k][5]; for (int q = 0; q < 3; q++) U[44 + k * 3 + q] = (float)(WAT[k][6 + q] / 255); }
    for (int q = 0; q < 3; q++) { U[56 + q] = (float)C3R[q]; U[59 + q] = (float)C3U[q]; U[62 + q] = (float)C3F[q]; U[67 + q] = (float)(EXF[q] / 255.0); } U[65] = (float)C3f; U[66] = (float)OJE_EXR; for (int q = 0; q < 3; q++) U[70 + q] = (float)CAM3.light[q]; U[73] = (float)CAM3.amb;
    U[74] = (float)PXON(); U[75] = (float)pxLights(U + 80, U + 144, U + 208);   /* (0.10.2) opx.setPixeLight → jbw.mjs g3Ret */
    U[76] = (float)OPX_TR;   /* (0.10.2) opx.setRealTransRate → jbw.mjs rt */
    rtReflU(U + 280);   /* (0.10.2) 반사 uniform 12 개 → jbw.mjs rt (U[280 ~ 291]) */
    rtLightsU(U + 296);   /* (0.10.2) 겉면에 비치는 빛 → U[296 ~ 360] */
    U[362] = MIRON ? 1.0f : 0.0f;   /* (0.10.2) 평면 거울 그림 있음 (jbw.mjs rt.mro) */
    int rtj = 0;   /* (0.10.2) 투명체: 앞면 · 뒷면을 JS 로 (받으면 보통 묶음에서 빼고 반투명 묶음에 512 표시) */
    { int nr = 0; for (int i = 0; i < nT3B; i++) if (T3B[i].rt) nr++;
      if (nr) { static RTV *V; static int vc; if (vc < nr * 3) { vc = nr * 3 + 3072; V = jb_realloc(V, sizeof(RTV) * vc); } int k = 0, nf = 0;
        for (int pass = 1; pass <= 2; pass++) for (int i = 0; i < nT3B; i++) { const Tri3 *T = &T3B[i]; if (T->rt != pass) continue;
            float P[3][3]; for (int q = 0; q < 3; q++) { float z = T->cz[q] > 1e-6f ? T->cz[q] : T->depth; P[q][0] = (T->v[q].position.x - C3W / 2) * z / C3f; P[q][1] = -(T->v[q].position.y - C3H / 2) * z / C3f; P[q][2] = z; }
            float a[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]}, bb[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]};
            float nx = a[1] * bb[2] - a[2] * bb[1], ny = a[2] * bb[0] - a[0] * bb[2], nz = a[0] * bb[1] - a[1] * bb[0], l = sqrtf(nx * nx + ny * ny + nz * nz); if (l < 1e-12f) l = 1; nx /= l; ny /= l; nz /= l;
            if (nx * P[0][0] + ny * P[0][1] + nz * P[0][2] > 0) { nx = -nx; ny = -ny; }
            for (int q = 0; q < 3; q++) { RTV *o = &V[k++]; o->x = T->v[q].position.x; o->y = T->v[q].position.y; o->z = P[q][2]; memcpy(o->c, &T->v[q].color, 4); rtVN(T, q, P[q], nx, ny, &o->n[0], &o->n[1]); o->n[2] = 0; o->n[3] = T->sg;
                o->b[0] = T->bc[0]; o->b[1] = T->bc[1]; o->b[2] = T->bc[2]; o->b[3] = T->a0; o->sd = (pass == 1 ? 1.0f : -1.0f) * (T->ior > 0 ? T->ior : 1.4f); }
            if (pass == 1) nf = k; }
        int nb = k - nf, nm = 0; for (int j = 0; j < nf; j++) if (V[j].n[3] < 0) nm++;   /* (0.10.2) 금속 앞면을 한 번 더 (유리 뒤 금속의 반사용) */
        if (nm) { if (vc < k + nm) { vc = k + nm + 3072; V = jb_realloc(V, sizeof(RTV) * vc); } for (int j = 0; j < nf; j += 3) if (V[j].n[3] < 0) { memcpy(&V[k], &V[j], sizeof(RTV) * 3); k += 3; } }
        U[363] = (float)(k - nf - nb);
        rtj = jbwg_gl3t(V, nf, nb, U); } }
    int nb = 0, lay = nRIT ? 0 : 0x7fffffff;   /* 붙박이 지형을 먼저 그리면 깊이는 그쪽에서 지움 */
    for (int i = 0; i < nT3B; ) {   /* 묶음: 처음 · 개수 · 텍스쳐 id · 표시 (1 깊이 씀 · 2 잘라내기 · 4 바닥 판 · 8 이 앞에서 깊이 지움) */
        const Tri3 *T0 = &T3B[T3O[i]]; SDL_Texture *t = T0->t; int L = T0->lay;
        if (rtj && T0->rt && T0->sg >= 0) { int j = i + 1; while (j < nT3B && T3B[T3O[j]].rt && T3B[T3O[j]].sg >= 0) j++; i = j; continue; }
        int op = T0->v[0].color.a == 255 && T0->v[1].color.a == 255 && T0->v[2].color.a == 255 && L != 0x30000000 && !T0->bl, cut = op && T0->t && T0->fr == 2;
        int j = i + 1;
        while (j < nT3B) { const Tri3 *T = &T3B[T3O[j]]; if (rtj && T->rt && T->sg >= 0) break; if (T->bl != T0->bl) break; int o2 = T->v[0].color.a == 255 && T->v[1].color.a == 255 && T->v[2].color.a == 255 && T->lay != 0x30000000 && !T->bl; if (T->t != t || T->lay != L || o2 != op || (o2 && T->fr == 2) != cut || T->gd != T0->gd || T->df != T0->df) break; j++; }
        if (bcap < (nb + 1) * 4) { bcap = (nb + 1) * 4 + 1024; BT = jb_realloc(BT, sizeof(int) * bcap); }
        int *b = &BT[nb * 4]; b[0] = i * 3; b[1] = (j - i) * 3; b[2] = t ? jbw_tex_id(t) : 0; b[3] = (op ? 1 : 0) | (cut ? 2 : 0) | (T0->gd ? 4 : 0) | (L != lay ? 8 : 0) | (((T0->df + 16) & 31) << 4) | (rtj && !op ? 512 : 0) | (T0->bl ? 2048 : 0); lay = L;
        nb++; R3_BAT++; i = j;
    }
    if (nRIT) {   /* 붙박이 지형: [버퍼 · 꼭짓점 수 · 텍스쳐 · 색 rgba · 풀 거리] */
        ritSort();
        enum { RIF = 36 };   /* [버퍼 · 꼭짓점 수 · 텍스쳐 · 색 rgba · 풀 거리 · 모델? · M 9 · S 3 · P 3 · 발광 3 · 하늘 · uv 4 · 잘라내기 · 부드럽게 · 거울] */
        static float *IT; static int icap; if (icap < nRIT * RIF) { icap = nRIT * RIF + 256; IT = jb_realloc(IT, sizeof(float) * icap); }
        for (int i = 0; i < nRIT; i++) { const RItem *R = &RIT[i]; float *o = &IT[i * RIF]; o[0] = (float)R->buf; o[1] = (float)R->n; o[2] = R->t ? (float)jbw_tex_id(R->t) : 0; for (int q = 0; q < 4; q++) o[3 + q] = R->col[q]; o[7] = R->gn;
            o[8] = (float)R->md; memcpy(o + 9, R->M, sizeof R->M); memcpy(o + 18, R->S, sizeof R->S); memcpy(o + 21, R->P, sizeof R->P); memcpy(o + 24, R->gl, sizeof R->gl); o[27] = R->sky; memcpy(o + 28, R->uv, sizeof R->uv); o[32] = (float)R->cut; o[33] = (float)R->smo; o[34] = (float)R->mir; o[35] = R->df;
            if (R->md == 4) { o[9] = R->im[0]; o[10] = R->im[1]; o[11] = R->im[2]; o[12] = (float)R->io; o[13] = (float)R->ni; }   /* 먼 나무 한 번에 */
            R3_BAT++; }
        if (nIMPI) jbwg_gl3i(IMPI, nIMPI);
        jbwg_gl3r(IT, nRIT, U); FL_RIT = nRIT; nRIT = 0;
    }
    if (nT3B) jbwg_gl3(VB, n3, BT, nb, U);
}
#endif
/* ---- (0.10.1) Terra 지형 그리기 ----
 *   32 칸 조각마다: 시야 밖 · 거리 밖이면 건너뜀 → 칸이 화면에서 차지하는 크기로 걸음 (1 · 2 · 4 … 32 칸) → 걸음이 다른 이웃과의 틈은 치마 (틈 깊이만큼 아래로 내린 벽)
 *   텍스쳐 = 겹을 섞어 구운 조각 그림 (가까울수록 큼 · 16 ~ 2048 (기본 그리기 1024) · 프레임마다 굽는 양 한도 · 처음엔 작게 → 점점 선명) · 빛 = 꼭짓점 법선 (부드러운 음영)
 *   기본 그리기 (깊이 버퍼 없음): 지형은 늘 먼저 (가장 낮은 바닥 층) + 언덕 뒤로 완전히 가려진 모델은 건너뜀 · GLManager: 깊이 버퍼 */
static long TER_FRAME; static long TER_BUDGET;
void rd_ter_gone_grass(TerGrass *g) { if (g->tex) SDL_DestroyTexture((SDL_Texture *)g->tex); g->tex = NULL; for (int k = 0; k < 3; k++) { if (g->texL[k]) SDL_DestroyTexture((SDL_Texture *)g->texL[k]); g->texL[k] = NULL; } }
static void rd_ter_fb_free(Terra *T);
void rd_ter_gone(Terra *T) { rd_ter_fb_free(T); for (int k = 0; k < T->cnx * T->cnz; k++) { if (T->ch[k].rb) rtDel(T->ch[k].rb); T->ch[k].rb = 0; for (int g = 0; g < 8; g++) { if (T->ch[k].grb[g]) rtDel(T->ch[k].grb[g]); T->ch[k].grb[g] = 0; T->ch[k].grn[g] = 0; } T->ch[k].grk = 0; if (T->ch[k].tex) SDL_DestroyTexture((SDL_Texture *)T->ch[k].tex); T->ch[k].tex = NULL; if (T->ch[k].otex) SDL_DestroyTexture((SDL_Texture *)T->ch[k].otex); T->ch[k].otex = NULL; if (T->ch[k].ntex) SDL_DestroyTexture((SDL_Texture *)T->ch[k].ntex); T->ch[k].ntex = NULL; free(T->ch[k].npx); T->ch[k].npx = NULL; } for (int g = 0; g < 8; g++) { if (T->G[g].tex) SDL_DestroyTexture((SDL_Texture *)T->G[g].tex); T->G[g].tex = NULL; } }
static double GGEN_MS = 2.0;   /* (0.10.1) 프레임에 여유가 없으면 줄임 (frPressure) */
static double R3P[4], GPF[3], GPS[3];   /* GPS = 2D 나눔 (JDH_FRAMELOG): 3D 위 표시 · 2D 물체 · UI */   /* GPF = 그리기 앞 (지우기 · 목록 · 시야) · 3D 뒤 (2D · UI) */   /* JDH_FRAMELOG: 3D CPU 나눔 — 0 준비 (빛 · 붙박이 목록 · 동굴) · 1 격자 고르기 · 2 물체 돌기 · 3 층 */
static double SPK[4]; static long SPKN[4]; static double TT[6];   /* JDH_CPULOG: 0 rtBuild · 1 굽기 준비 · 2 terTex · 3 붙박이 메쉬 · 4 풀 · 5 먼 묶음 */   /* JDH_R3_STATS 끊김 분석: 0 굽기 · 1 풀 만들기 · 2 먼 풀색 · 3 그림 나무 */
#define TER_FADE 350.0   /* ms — 조각 텍스쳐의 해상도가 바뀔 때 (흐림 ↔ 선명) 옛 그림에서 새 그림으로 서서히 (툭 바뀌어 거슬리지 않게 · GL 붙박이 지형) */
/* (0.10.1) 지형 조각 텍스쳐 재사용: 큰 텍스쳐 (2048² = 16 MB) 를 만들 때마다 한 프레임에 수 ms (드라이버가 메모리를 잡고 지움) → 다 쓴 것을 같은 크기끼리 다시 씀 (모아 두는 양 ≤ 64 MB) */
#define TPOOL_N 24
static int FR_LATE;
static SDL_Texture *TPOOL[TPOOL_N]; static int TPOOLR[TPOOL_N], nTPOOL; static long TPOOLB, TPOOLF[TPOOL_N];   /* TPOOLF = 넣은 프레임 */
static SDL_Texture *texGet(int r) {
    /* (0.10.1 · 사용자: 「라스트 댄스 최적화」) 방금 놓은 텍스쳐는 GPU 가 아직 앞 프레임에서 그리는 중일 수 있음 → 바로 덮어쓰면 드라이버가 기다림 (기록: 올림 100 ~ 400 KB 에 GL 10 ~ 15 ms) · 4 프레임 지난 것만 다시 씀 · JDH_POOLAGE=0 = 바로 */
    static int age = -1; if (age < 0) { const char *e = getenv("JDH_POOLAGE"); age = e ? atoi(e) : 4; }
    for (int i = nTPOOL - 1; i >= 0; i--) if (TPOOLR[i] == r && TER_FRAME - TPOOLF[i] >= age) { SDL_Texture *t = TPOOL[i]; TPOOLB -= (long)r * r * 4; TPOOL[i] = TPOOL[nTPOOL - 1]; TPOOLR[i] = TPOOLR[nTPOOL - 1]; TPOOLF[i] = TPOOLF[nTPOOL - 1]; nTPOOL--; return t; }
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, r, r); FLC[4]++;
    if (t) { SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); }
    return t;
}
static void texPut(SDL_Texture *t) {
    if (!t) return;
#ifdef JB_WASM
    SDL_DestroyTexture(t);   /* HTML: 텍스쳐는 브라우저 쪽 · 크기를 물을 수 없어 그냥 놓음 */
#else
    int w = 0, h = 0; SDL_QueryTexture(t, NULL, NULL, &w, &h);
    if (w != h || w < 256 || (long)w * h * 4 > (64L << 20)) { SDL_DestroyTexture(t); return; }   /* 작은 것은 만들기가 싸서 그냥 놓음 */
    while (nTPOOL && (nTPOOL >= TPOOL_N || TPOOLB + (long)w * h * 4 > (64L << 20))) { SDL_DestroyTexture(TPOOL[0]); TPOOLB -= (long)TPOOLR[0] * TPOOLR[0] * 4; memmove(TPOOL, TPOOL + 1, sizeof(TPOOL[0]) * (nTPOOL - 1)); memmove(TPOOLR, TPOOLR + 1, sizeof(int) * (nTPOOL - 1)); memmove(TPOOLF, TPOOLF + 1, sizeof(long) * (nTPOOL - 1)); nTPOOL--; }   /* 오래된 것부터 놓음 */
    SDL_SetTextureAlphaMod(t, 255); SDL_SetTextureColorMod(t, 255, 255, 255);
    TPOOL[nTPOOL] = t; TPOOLR[nTPOOL] = w; TPOOLF[nTPOOL] = TER_FRAME; nTPOOL++; TPOOLB += (long)w * h * 4;
#endif
}
static void terNewTex(TerChunk *C, int r) {
    if (C->tex && rtOK() && TER_FRAME - C->seen <= 2) { if (C->otex) texPut((SDL_Texture *)C->otex); C->otex = C->tex; C->fade0 = perf_now(); }
    else if (C->tex) texPut((SDL_Texture *)C->tex);
    C->tex = texGet(r); FLC[4]++;
    if (C->tex) { SDL_SetTextureBlendMode(C->tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(C->tex, SDL_ScaleModeLinear); }
}
#define FB_N 4      /* (0.10.1) 먼 조각 묶음 = 4 × 4 조각 */
typedef struct { unsigned rb; int rbn; unsigned key, tkey; SDL_Texture *tex; int tres; long seen; } FarB;
static long R3_FB, FBR[8];   /* JDH_R3_STATS: 묶음으로 그린 수 */
static void rd_ter_fb_free(Terra *T) { if (!T->fb) return; for (int q = 0; q < T->nfb; q++) { FarB *F = &((FarB *)T->fb)[q]; if (F->rb) rtDel(F->rb); if (F->tex) SDL_DestroyTexture(F->tex); } free(T->fb); T->fb = NULL; T->nfb = 0; }
#define FB_RES 64   /* 묶을 수 있는 조각 그림 해상도 상한 */
static void terKeepPx(TerChunk *C, const unsigned char *px, int r) {   /* 64 이하는 그대로 · 크면 상자 평균으로 64 로 줄인 사본 */
    int o = r < FB_RES ? r : FB_RES, f = r / o; if (C->sres != o || !C->spx) { free(C->spx); C->spx = jb_alloc((size_t)o * o * 4); } C->sres = o;
    if (f == 1) { memcpy(C->spx, px, (size_t)o * o * 4); return; }
    for (int y = 0; y < o; y++) for (int x = 0; x < o; x++) { unsigned acc[4] = {0, 0, 0, 0};
        for (int b = 0; b < f; b++) { const unsigned char *q = px + ((size_t)(y * f + b) * r + x * f) * 4; for (int a = 0; a < f; a++, q += 4) for (int e = 0; e < 4; e++) acc[e] += q[e]; }
        unsigned char *d = C->spx + ((size_t)y * o + x) * 4; for (int e = 0; e < 4; e++) d[e] = (unsigned char)(acc[e] / (unsigned)(f * f)); }
}
/* (0.10.1) 큰 조각 그림 (1024 이상 · GL) 은 한 프레임에 통째로 올리지 않고 줄 묶음으로 나눠 올림 (2048² = 16 MB 를 한 번에 올리고 밉맵까지 만들면 그 프레임이 끊김)
 *   올리는 동안은 있던 그림을 그대로 · 다 올리면 바꿔 끼우고 (해상도가 바뀌면 서서히 바뀜) 밉맵 · 먼 묶음용 작은 사본도 줄 묶음마다 함께 · 프레임마다 올리는 양 한도 TER_STG */
static long TER_STG;
#define TER_STG_MAX (384L << 10)   /* 프레임마다 나눠 올리는 바이트 (0.10.1: 3 MB → 1 MB → 384 KB · 밉맵 단계도 이 몫에서 · 165 Hz 한 프레임 6 ms 안에 — 사용자 기록: 1 MB 올린 프레임이 GPU 2 ~ 3 ms 더) */
static void terStageDrop(TerChunk *C) { if (C->ntex) texPut((SDL_Texture *)C->ntex); C->ntex = NULL; free(C->npx); C->npx = NULL; C->nrow = 0; free(C->nmp); C->nmp = NULL; C->nmip = 0; }
/* (0.10.1 · 사용자 기록: 큰 조각 그림을 다 올린 프레임에 glGenerateMipmap (2048² → 16 MB) 이 GPU 를 몇 ms 막음) 밉맵 단계를 CPU 에서 2 × 2 평균으로 만들어
   바탕 줄 묶음과 함께 나눠 올림 — 다 올리면 「밉맵 있음」 표시 (glBindTx 가 다시 만들지 않음) · GL (EXE) 만 · 실패하면 예전처럼 GPU 가 만듦 */
#ifndef JB_WASM
static int mipLv(int r) { int n = 0; while ((r >> n) > 1) n++; return n; }   /* 1 × 1 까지 단계 수 (바탕 제외) */
static size_t mipOff(int r, int k) { size_t o = 0; for (int q = 1; q < k; q++) o += (size_t)(r >> q) * (r >> q) * 4; return o; }   /* nmp 안 단계 k (≥ 1) 의 자리 */
static void mipRows(TerChunk *C, int r, int k, int y0, int y1) {   /* 단계 k 의 줄 y0 … y1 을 단계 k − 1 에서 */
    int w = r >> k, pw = r >> (k - 1); const unsigned char *src = k == 1 ? C->npx : C->nmp + mipOff(r, k - 1); unsigned char *dst = C->nmp + mipOff(r, k);
    for (int y = y0; y < y1; y++) { const unsigned char *a = src + (size_t)(2 * y) * pw * 4, *b = a + (size_t)pw * 4; unsigned char *d = dst + (size_t)y * w * 4;
        for (int x = 0; x < w; x++, a += 8, b += 8, d += 4) for (int e = 0; e < 4; e++) d[e] = (unsigned char)((a[e] + a[e + 4] + b[e] + b[e + 4] + 2) >> 2); }
}
static int mipUp(SDL_Texture *t, int r, int k, int y0, int y1, const unsigned char *p) {   /* 단계 k 의 줄들을 GPU 로 (묶고 풂) */
    if (!GLON || !G.TexSubImage2D) return 0; float tw, th; if (SDL_GL_BindTexture(t, &tw, &th)) return 0;
    int w = r >> k; G.PixelStorei(GL_UNPACK_ROW_LENGTH, 0); G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    G.TexSubImage2D(GL_TEXTURE_2D, k, 0, y0, w, y1 - y0, GL_RGBA, GL_UNSIGNED_BYTE, p + (size_t)y0 * w * 4); SDL_GL_UnbindTexture(t); FLC[0] += (long)w * (y1 - y0) * 4; return 1;
}
static int mipAlloc(SDL_Texture *t, int r) {   /* 단계 1 … 끝 자리 만들기 (새 텍스쳐만 · 통에서 다시 쓰는 것은 이미 있음) */
    if (!GLON || !G.TexImage2D) return 0; if (SDL_GetTextureUserData(t) == (void *)2 || SDL_GetTextureUserData(t) == (void *)1) return 1;
    float tw, th; if (SDL_GL_BindTexture(t, &tw, &th)) return 0; int n = mipLv(r);
    for (int k = 1; k <= n; k++) G.TexImage2D(GL_TEXTURE_2D, k, GL_RGBA8, r >> k, r >> k, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    SDL_GL_UnbindTexture(t); SDL_SetTextureUserData(t, (void *)2); return 1;   /* 2 = 자리는 있음 · 내용은 아직 */
}
#endif
static void terKeepRows(TerChunk *C, const unsigned char *px, int r, int y0, int y1) {   /* terKeepPx 의 줄 묶음판 (y0 · y1 은 작은 사본 한 줄의 배수) */
    int o = FB_RES, f = r / o; if (C->sres != o || !C->spx) { free(C->spx); C->spx = jb_alloc((size_t)o * o * 4); C->sres = o; }
    for (int y = y0 / f; y < y1 / f; y++) for (int x = 0; x < o; x++) { unsigned acc[4] = {0, 0, 0, 0};
        for (int b = 0; b < f; b++) { const unsigned char *q = px + ((size_t)(y * f + b) * r + x * f) * 4; for (int a = 0; a < f; a++, q += 4) for (int e = 0; e < 4; e++) acc[e] += q[e]; }
        unsigned char *d = C->spx + ((size_t)y * o + x) * 4; for (int e = 0; e < 4; e++) d[e] = (unsigned char)(acc[e] / (unsigned)(f * f)); }
}
static int terStageStep(TerChunk *C) {   /* 1 = 다 올려 바꿔 끼움 */
    if (!C->npx) return 0;
    if (C->nver != C->ver) { terStageDrop(C); return 0; }   /* 그동안 지형이 바뀜 → 버리고 다시 굽기 */
    int r = C->nres, f = r / FB_RES;
    if (!C->ntex) {   /* (0.10.1) 큰 텍스쳐 새로 만들기는 8 프레임에 하나 (만들기 · 밉맵 자리 잡기가 한 프레임에 몰려 끊기던 것) · 풀에 같은 크기가 있으면 바로 */
        static long lastMk = -100; int inPool = 0; for (int i = 0; i < nTPOOL; i++) if (TPOOLR[i] == r) { inPool = 1; break; }
        static int mkOn = -1; if (mkOn < 0) mkOn = getenv("JDH_MKLIMIT") != NULL;   /* 기본 끔 (회귀) · JDH_MKLIMIT=1 = 켬 */
        if (mkOn && !inPool && r >= 1024) { if (TER_FRAME - lastMk < 8 || FR_LATE) return 0; lastMk = TER_FRAME; }
        static int mkSp = -1; if (mkSp < 0) mkSp = getenv("JDH_NOMKSPLIT") == NULL;   /* (0.10.1) 새 큰 텍스쳐 (풀에 없음): 한 프레임에 하나 · 만든 프레임엔 올리지 않음 (만들기 + 밉맵 자리 + 첫 줄 올림이 한 프레임에 겹쳐 지형 그림 15 ~ 18 ms 끊기던 것) · JDH_NOMKSPLIT=1 = 예전 */
        static long mkF = -1; int fresh = mkSp && !inPool;
        if (fresh && mkF == TER_FRAME) return 0;
        C->ntex = texGet(r); FLC[4]++; if (!C->ntex) { terStageDrop(C); return 0; }
        if (fresh) mkF = TER_FRAME;
        SDL_SetTextureBlendMode(C->ntex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(C->ntex, SDL_ScaleModeLinear);
#ifndef JB_WASM
        { static int noCM = -1; if (noCM < 0) noCM = getenv("JDH_NOCPUMIP") != NULL;
          C->nmip = 0; if (!noCM && rtOK() && mipAlloc((SDL_Texture *)C->ntex, r)) { free(C->nmp); C->nmp = jb_alloc(mipOff(r, mipLv(r) + 1) + 16); C->nmip = 1; } }
#endif
        if (fresh) return 0;   /* 올림은 다음 프레임부터 */
    }
    int lv5 = 0; while (lv5 < 5 && (f >> (lv5 + 1)) >= 1 && (r >> (lv5 + 1)) >= 1) lv5++;   /* 줄 묶음 (f 의 배수) 안에서 바로 만들 수 있는 단계 */
    while (C->nrow < r && TER_STG > 0) {
        int n = (int)(TER_STG * 3 / 4 / ((long)r * 4)); n -= n % f; if (n < f) n = f; if (C->nrow + n > r) n = r - C->nrow;
        SDL_Rect rc = {0, C->nrow, r, n}; SDL_UpdateTexture((SDL_Texture *)C->ntex, &rc, C->npx + (size_t)C->nrow * r * 4, r * 4); FLC[0] += (long)r * n * 4;
#ifndef JB_WASM
        if (C->nmip) for (int k = 1; k <= lv5 && C->nmip; k++) { int a0 = C->nrow >> k, a1 = (C->nrow + n) >> k; mipRows(C, r, k, a0, a1); if (!mipUp((SDL_Texture *)C->ntex, r, k, a0, a1, C->nmp + mipOff(r, k))) C->nmip = 0; else TER_STG -= (long)(r >> k) * (a1 - a0) * 4; }
#endif
        terKeepRows(C, C->npx, r, C->nrow, C->nrow + n); C->nrow += n; TER_STG -= (long)r * n * 4;
    }
    if (C->nrow < r) return 0;
#ifndef JB_WASM
    if (C->nmip) { int n = mipLv(r); for (int k = lv5 + 1; k <= n && C->nmip; k++) { mipRows(C, r, k, 0, r >> k); if (!mipUp((SDL_Texture *)C->ntex, r, k, 0, r >> k, C->nmp + mipOff(r, k))) C->nmip = 0; } }   /* 나머지 작은 단계 (≤ 64 px) 는 한 번에 */
    int cpuMip = C->nmip; free(C->nmp); C->nmp = NULL; C->nmip = 0;
#else
    int cpuMip = 0;
#endif
    if (C->tex && rtOK() && TER_FRAME - C->seen <= 2 && C->bres != r) { if (C->otex) texPut((SDL_Texture *)C->otex); C->otex = C->tex; C->fade0 = perf_now(); }   /* 해상도가 바뀌면 서서히 (terNewTex 와 같음) */
    else if (C->tex) texPut((SDL_Texture *)C->tex);
    C->tex = C->ntex; C->ntex = NULL; 
#ifndef JB_WASM
    if (cpuMip) SDL_SetTextureUserData((SDL_Texture *)C->tex, (void *)1); else
#endif
    MIP_DIRTY((SDL_Texture *)C->tex);
    C->bver = C->nver; C->bres = r; free(C->npx); C->npx = NULL; C->nrow = 0;
    return 1;
}
static SDL_Texture *terTex(Terra *T, TerChunk *C, int cx, int cz, int res) {
    C->seen = (int)TER_FRAME;
#if !defined(__wasm__)
    if (C->npx) { terStageStep(C); return C->tex; }   /* 나눠 올리는 중: 있던 그림 (없으면 아직 NULL → 색만) */
#endif
    int fresh = C->tex && C->bver == C->ver;
    if (fresh && (C->bres == res || (GLON && res < C->bres && C->bres <= res * 4))) return C->tex;   /* (0.10.1) GL: 멀어져 작아져도 다시 굽지 않음 (밉맵이 알아서 줄임) */
    {   /* (0.10.1) 뒤 스레드 굽기: 다 된 것만 올림 (한 프레임에 올리는 양 한도) · 아직이면 있는 그림 · 하나도 없으면 아주 작게 바로 굽기 */
        int rq = res;
#if defined(__wasm__) || defined(JB_COOPBAKE)
        { int cap = C->tex && C->bres >= 16 ? C->bres * 4 : 64; if (rq > cap) rq = cap; }   /* (0.10.1) HTML: 스레드가 없어 굽기가 느림 → 4 배씩 차례로 선명하게 (큰 것 하나를 기다리며 흐린 채로 있지 않게) */
#endif
#if !defined(__wasm__)
        if (GLON && C->tex && TER_STG <= 0) return C->tex;   /* (0.10.1) 이번 프레임 올림 몫을 다 씀: 다 구운 것도 다음 프레임에 (한 프레임에 여러 조각을 통째로 올려 끊기던 것) */
#endif
        unsigned char *bp = NULL; int br = 0, bv = 0, st = C->tex && TER_BUDGET <= 0 ? 0 : ter_bake_poll(T, cz * T->cnx + cx, rq, C->ver, &bp, &br, &bv);
        if (st == 1) {
            if (bv == C->ver) {
#if !defined(__wasm__)
                if (GLON && br >= 256 && C->tex) { C->npx = bp; C->nres = br; C->nver = bv; C->nrow = 0; TER_BUDGET -= (long)br * br; terStageStep(C); return C->tex; }   /* 큰 그림: 나눠 올림 (bp 는 다 올린 뒤 놓음) */
#endif
                if (!C->tex || C->bres != br) terNewTex(C, br);
                if (C->tex) { SDL_UpdateTexture(C->tex, NULL, bp, br * 4); MIP_DIRTY(C->tex); FLC[0] += (long)br * br * 4; TER_STG -= (long)br * br * 4; } C->bver = bv; C->bres = br; TER_BUDGET -= (long)br * br; terKeepPx(C, bp, br);
            }
            free(bp); fresh = C->tex && C->bver == C->ver;
            if (fresh && (C->bres == res || (GLON && res < C->bres && C->bres <= res * 4))) return C->tex;
            rq = res;
#if defined(__wasm__) || defined(JB_COOPBAKE)
            { int cap = C->tex && C->bres >= 16 ? C->bres * 4 : 64; if (rq > cap) rq = cap; }
#endif
            st = ter_bake_poll(T, cz * T->cnx + cx, rq, C->ver, &bp, &br, &bv);   /* 다시 요청 */
        }
        if (st == 0) { if (C->tex) return C->tex; res = 16; }   /* 처음: 16 px 를 바로 (아주 쌈) → 나중에 선명하게 */
    }
    if (C->tex && TER_BUDGET <= 0) return C->tex;   /* 이번 프레임은 다 구웠음 — 있는 것 (흐리거나 지난 것) 을 그대로 */
    if (!C->tex && TER_BUDGET <= 0 && res > 32) res = 32;
    unsigned char *px = jb_alloc((size_t)res * res * 4); double sk0 = perf_now(); ter_bake(T, cx, cz, res, px); SPK[0] += perf_now() - sk0; SPKN[0]++; TER_BUDGET -= (long)res * res;
    if (!C->tex || C->bres != res) terNewTex(C, res);
    if (C->tex) { SDL_UpdateTexture(C->tex, NULL, px, res * 4); MIP_DIRTY(C->tex); FLC[0] += (long)res * res * 4; } FLC[6]++; terKeepPx(C, px, res);
    free(px); C->bver = C->ver; C->bres = res; return C->tex;
}
static double terEdgeDev(const Terra *T, int fixed, int a0, int a1, int step, int alongX) {   /* 걸음 step 으로 줄였을 때 가장자리의 높이 차 (진짜 ↔ 직선 보간) 의 최대 */
    if (step <= 1) return 0; double mx = 0;
    for (int s0 = a0; s0 < a1; s0 += step) {
        int s1 = s0 + step < a1 ? s0 + step : a1; double h0 = alongX ? T->h[(size_t)fixed * T->nx + s0] : T->h[(size_t)s0 * T->nx + fixed], h1 = alongX ? T->h[(size_t)fixed * T->nx + s1] : T->h[(size_t)s1 * T->nx + fixed];
        for (int k = s0 + 1; k < s1; k++) { double t = (double)(k - s0) / (s1 - s0), hv = alongX ? T->h[(size_t)fixed * T->nx + k] : T->h[(size_t)k * T->nx + fixed]; mx = fmax(mx, fabs(hv - (h0 + (h1 - h0) * t))); }
    }
    return mx;
}
/* (0.10.1) Terra 풀: 보이는 조각 중 가까운 것부터 · 포기마다 엇갈린 판 둘 (양면) · 바람에 윗부분이 흔들림 · 거리 끝 25% 에서 키가 줄어 사라짐 (툭 생기지 않게)
 *   포기는 조각마다 한 번 만들어 둠 (높이 · 겹이 바뀌면 다시) · 프레임 한도 GL 16000 · 기본 그리기 3000 포기 (언덕에 가려진 조각은 건너뜀) */
static CV terCV(const double *w, double u, double v) { CV r; double d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]}; r.c[0] = dot3(d, C3R); r.c[1] = dot3(d, C3U); r.c[2] = dot3(d, C3F); r.u = u; r.v = v; r.l[0] = r.l[1] = r.l[2] = 1; r.g[0] = r.g[1] = r.g[2] = r.g[3] = 0; return r; }
/* ---------- (0.10.1) 먼 나무 그림 (impostor) — lod 가 있는 내장 모델 (나무 · 덤불 · 바위) 을 8 방향에서 미리 그려 한 장 (8 칸) 에 담고,
 *   화면에서 작으면 (반지름 IMP_PX 화소 아래) 모델 대신 눈을 향한 판 하나 (삼각형 2 개) 로 그림 · 가까운 방향의 칸을 씀
 *   GL = 밉맵 (자동) · 기본 그리기 = 미리 줄인 그림 2 단계 (화면 크기로 고름) ---------- */
#define IMP_N 8
#define IMP_C 128
#define IMP_PX 64   /* (0.10.1) 45 → 64: 먼 나무를 더 일찍 그림 (판) 으로 */
#define LOD_PX 150   /* (0.10.1) 200 → 150 · 현실적인 나무: 이보다 작으면 가운데 단계 (가지 · 잎 판 줄임) */
#define LOD_FADE 300.0   /* ms */
static int LOD_BUSY;   /* 이 프레임에 단계를 바꾸는 중인 물체가 있음 */
/* (0.10.1) 개체 한도: 단계가 있는 모델 (나무 · 덤불 · 바위) 의 꼭짓점 합이 한도를 넘으면 단계 거리 (LOD_PX · IMP_PX) 를 LODK 배로 늘려 먼 것부터 그림 (텍스쳐) 으로
 *   — 숲처럼 나무가 뭉친 곳에서 자동 · 한도 아래로 내려가면 천천히 되돌림 (JDH_LODBUD = 한도 · 0 = 끔) */
static double LODK = 1, LODC, LODCp; static long LODB = -1;
typedef struct { const Model3 *md; SDL_Texture *tex[3]; double hs, y0, cy, rs; int ok; float *ib; int nib, cib; } Imp;   /* ib = 이번 프레임 GPU 로 한 번에 그릴 나무 (자리 3 · 가로 · 세로 배율 · y 회전) */
/* (0.10.1 · 사용자: 「옥타헤드랄 임포스터도 적용」) 반구 팔면체 (hemi-octahedral) 격자 IMP_G × IMP_G — 칸마다 위쪽 반구의 한 방향에서 본 그림
 *   방향 d (y ≥ 0) → p = (dx, dz) / (|dx| + |dy| + |dz|) → (u, v) = (px + pz, px − pz) ∈ [−1, 1]² · 보는 방향에 가장 가까운 칸을 그림 (위에서 내려다봐도 맞는 모양)
 *   JDH_IMPAZ=1 = 예전 (옆 8 방향 · 세로 판) */
#define IMP_G 8
static int impOcta(void) { static int v = -1; if (v < 0) v = getenv("JDH_IMPAZ") == NULL; return v; }
static void impOctDec(double u, double v, double *d) { double x = (u + v) / 2, z = (u - v) / 2, y = 1 - fabs(x) - fabs(z); d[0] = x; d[1] = fmax(0, y); d[2] = z; norm3(d); }
static void impOctEnc(const double *d, int *ci, int *cj) {
    double y = fmax(0, d[1]), s = fabs(d[0]) + y + fabs(d[2]); if (s < 1e-12) { *ci = *cj = IMP_G / 2; return; }
    double px = d[0] / s, pz = d[2] / s, u = px + pz, v = px - pz;
    int i = (int)floor((u + 1) / 2 * IMP_G), j = (int)floor((v + 1) / 2 * IMP_G); *ci = i < 0 ? 0 : i >= IMP_G ? IMP_G - 1 : i; *cj = j < 0 ? 0 : j >= IMP_G ? IMP_G - 1 : j; }
static void impBasis(const double *e, double *ux, double *uy) {   /* 보는 방향 e 에 수직인 오른쪽 · 위 (위가 되도록 세계 y 를 기준 · 바로 위에서면 −z) */
    double up[3] = {0, 1, 0}; if (fabs(e[1]) > 0.999) { up[0] = 0; up[1] = 0; up[2] = -1; }
    cross3(up, e, ux); norm3(ux); cross3(e, ux, uy); norm3(uy); }
static Imp IMPS[24]; static int nIMP;
static Img *impTexImg(const char *path) {
    static const char *P[16]; static Img *I[16]; static int n;
    for (int i = 0; i < n; i++) if (!strcmp(P[i], path)) return I[i];
    int w, h, f = 0; Img *im = rd_image(path, &w, &h, &f); if (f || !imgLoad(im)) im = NULL;
    if (n < 16) { P[n] = path; I[n] = im; n++; } return im;
}
static SDL_Texture *impMakeTex(const unsigned char *px, int w, int h) {
    unsigned char *bl = rgbBleed(px, w, h); SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) { SDL_UpdateTexture(t, NULL, bl ? bl : px, w * 4); SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); }
    free(bl); return t;
}
static unsigned char *impHalf(const unsigned char *s, int w, int h, double cov) {   /* 2 × 2 → 1 (불투명한 것의 평균 · 덮인 몫이 cov 이상이면 불투명) */
    int W = w / 2, H = h / 2; unsigned char *d = jb_calloc((size_t)W * H * 4);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        int c[3] = {0, 0, 0}, n = 0;
        for (int q = 0; q < 4; q++) { const unsigned char *p = s + ((size_t)(y * 2 + (q >> 1)) * w + x * 2 + (q & 1)) * 4; if (p[3] >= 128) { for (int e = 0; e < 3; e++) c[e] += p[e]; n++; } }
        unsigned char *o = d + ((size_t)y * W + x) * 4; if (n && n >= cov * 4) { for (int e = 0; e < 3; e++) o[e] = (unsigned char)(c[e] / n); o[3] = 255; }
    }
    return d;
}
static void impClose(unsigned char *px, int n) {   /* 닫기 (팽창 r 1 → 침식 r 1 · 바늘잎 사이 1 ~ 2 칸 구멍만) · 새로 채운 칸은 주변 불투명 칸 하나의 색 · JDH_IMPHOLES=1 = 하지 않음 */
    static int off = -1; if (off < 0) off = getenv("JDH_IMPHOLES") != NULL; if (off) return;
    const int R = 1; unsigned char *D = jb_calloc((size_t)n * n), *E = jb_calloc((size_t)n * n);
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { int on = 0;
        for (int dy = -R; dy <= R && !on; dy++) for (int dx = -R; dx <= R; dx++) { int X = x + dx, Y = y + dy; if (X < 0 || Y < 0 || X >= n || Y >= n || dx * dx + dy * dy > R * R) continue; if (px[((size_t)Y * n + X) * 4 + 3] >= 128) { on = 1; break; } }
        D[(size_t)y * n + x] = (unsigned char)on; }
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { int on = 1;
        for (int dy = -R; dy <= R && on; dy++) for (int dx = -R; dx <= R; dx++) { int X = x + dx, Y = y + dy; if (dx * dx + dy * dy > R * R) continue; if (X < 0 || Y < 0 || X >= n || Y >= n || !D[(size_t)Y * n + X]) { on = 0; break; } }
        E[(size_t)y * n + x] = (unsigned char)on; }
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { unsigned char *o = px + ((size_t)y * n + x) * 4; if (o[3] >= 128 || !E[(size_t)y * n + x]) continue;
        const unsigned char *pick = NULL; int k = 0; unsigned hsh = (unsigned)(x * 73856093u ^ y * 19349663u);
        for (int dy = -R; dy <= R; dy++) for (int dx = -R; dx <= R; dx++) { int X = x + dx, Y = y + dy; if (X < 0 || Y < 0 || X >= n || Y >= n) continue; const unsigned char *q = px + ((size_t)Y * n + X) * 4; if (q[3] >= 128 && (hsh % (unsigned)(++k)) == 0) pick = q; hsh = hsh * 1103515245u + 12345u; }
        if (pick) { for (int e = 0; e < 3; e++) o[e] = pick[e]; o[3] = 255; } }   /* (사용자: 「텍스쳐는 살려라」) 평균 대신 이웃 한 칸의 색을 그대로 옮김 — 무늬가 뭉개지지 않음 */
    free(D); free(E);
}
static Imp *impGet(const Model3 *md) {
    for (int i = 0; i < nIMP; i++) if (IMPS[i].md == md) return IMPS[i].ok ? &IMPS[i] : NULL;
    if (nIMP >= (int)(sizeof IMPS / sizeof IMPS[0])) return NULL;
    Imp *I = &IMPS[nIMP++]; I->md = md; I->ok = 0;
    double rxz = 0, y0 = 1e30, y1 = -1e30; for (int k = 0; k < md->nv; k++) { rxz = fmax(rxz, hypot(md->v[k][0], md->v[k][2])); y0 = fmin(y0, md->v[k][1]); y1 = fmax(y1, md->v[k][1]); }
    if (!(y1 > y0)) return NULL;
    double hs = fmax(rxz, (y1 - y0) / 2) * 1.02; I->hs = hs; I->y0 = y0;
    double cy = (y0 + y1) / 2, rs = 0; for (int k = 0; k < md->nv; k++) { double dx = md->v[k][0], dy = md->v[k][1] - cy, dz = md->v[k][2]; rs = fmax(rs, dx * dx + dy * dy + dz * dz); }
    rs = sqrt(rs) * 1.02; I->cy = cy; I->rs = rs;
    const int OC = impOcta(), NV = OC ? IMP_G * IMP_G : IMP_N, S = IMP_C * 2, AW = OC ? IMP_C * IMP_G : IMP_C * IMP_N, AH = OC ? IMP_C * IMP_G : IMP_C;   /* 2 배로 그린 뒤 줄임 (가는 가지 · 잎) */
    float *Z = jb_alloc(sizeof(float) * S * S); unsigned char *B = jb_alloc((size_t)S * S * 4), *A = jb_calloc((size_t)AW * AH * 4);
    for (int k = 0; k < NV; k++) {
        double e[3], ux[3], uy[3], c0[3], half;
        if (OC) { impOctDec(((k % IMP_G) + 0.5) / IMP_G * 2 - 1, ((k / IMP_G) + 0.5) / IMP_G * 2 - 1, e); impBasis(e, ux, uy); c0[0] = 0; c0[1] = cy; c0[2] = 0; half = rs; }
        else { double a = k * 2 * M_PI / IMP_N; e[0] = sin(a); e[1] = 0; e[2] = cos(a); ux[0] = cos(a); ux[1] = 0; ux[2] = -sin(a); uy[0] = 0; uy[1] = 1; uy[2] = 0; c0[0] = 0; c0[1] = y0 + hs; c0[2] = 0; half = hs; }
        double L[3] = {-0.3 * ux[0] + 0.5 * e[0], 0.8 - 0.3 * ux[1] + 0.5 * e[1], -0.3 * ux[2] + 0.5 * e[2]}; norm3(L);
        for (int i = 0; i < S * S; i++) Z[i] = -1e30f; memset(B, 0, (size_t)S * S * 4);
        for (int pi = 0; pi < md->np; pi++) {
            const Part3 *pt = &md->p[pi]; Img *im = pt->texPath ? impTexImg(pt->texPath) : NULL; int cr = 255, cg = 255, cb = 255; if (pt->color[0]) hexRGB(pt->color, &cr, &cg, &cb);
            for (int ti = 0; ti < pt->ntri; ti++) {
                const double *P[3] = {md->v[pt->t[ti][0]], md->v[pt->t[ti][1]], md->v[pt->t[ti][2]]}; double X[3], Y[3], D[3];
                for (int q = 0; q < 3; q++) { double r[3] = {P[q][0] - c0[0], P[q][1] - c0[1], P[q][2] - c0[2]}; X[q] = (dot3(r, ux) + half) / (2 * half) * S; Y[q] = (1 - (dot3(r, uy) + half) / (2 * half)) * S; D[q] = dot3(r, e); }
                double e1[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]}, e2[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]}, n[3]; cross3(e1, e2, n); norm3(n);
                if (dot3(n, e) < 0) { n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2]; }
                double sh = 0.7 + 0.4 * fmax(0, dot3(n, L));
                double ar = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]); if (fabs(ar) < 1e-12) continue;
                int xa = (int)fmax(0, floor(fmin(X[0], fmin(X[1], X[2])))), xb = (int)fmin(S - 1, ceil(fmax(X[0], fmax(X[1], X[2])))), ya = (int)fmax(0, floor(fmin(Y[0], fmin(Y[1], Y[2])))), yb = (int)fmin(S - 1, ceil(fmax(Y[0], fmax(Y[1], Y[2]))));
                const float *uv = pt->uv ? pt->uv[ti] : NULL;
                for (int y = ya; y <= yb; y++) for (int x = xa; x <= xb; x++) {
                    double px = x + 0.5, py = y + 0.5, w0 = ((X[1] - px) * (Y[2] - py) - (X[2] - px) * (Y[1] - py)) / ar, w1 = ((X[2] - px) * (Y[0] - py) - (X[0] - px) * (Y[2] - py)) / ar, w2 = 1 - w0 - w1;
                    if (w0 < -1e-6 || w1 < -1e-6 || w2 < -1e-6) continue;
                    float z = (float)(w0 * D[0] + w1 * D[1] + w2 * D[2]); if (z <= Z[y * S + x]) continue;
                    double c[3] = {cr, cg, cb};
                    if (im && uv) { double u = w0 * uv[0] + w1 * uv[2] + w2 * uv[4], v = w0 * uv[1] + w1 * uv[3] + w2 * uv[5]; int tx = ((int)floor((u - floor(u)) * im->w)) % im->w, ty = ((int)floor((v - floor(v)) * im->h)) % im->h;
                        const unsigned char *tp = im->px + ((size_t)ty * im->w + tx) * 4; if (tp[3] < 128) continue; for (int q = 0; q < 3; q++) c[q] *= tp[q] / 255.0; }
                    Z[y * S + x] = z; unsigned char *o = B + ((size_t)y * S + x) * 4; for (int q = 0; q < 3; q++) o[q] = (unsigned char)fmin(255, c[q] * sh); o[3] = 255;
                }
            }
        }
        unsigned char *h1 = impHalf(B, S, S, 0.25);   /* 가는 가지도 남게 (1/4 만 덮여도) */
        impClose(h1, IMP_C);   /* (0.10.1 · 사용자: 「이 장면 부자연스러움」) 잎 사이 작은 구멍을 메움 — 멀리서 바늘잎 사이가 숭숭 뚫려 반투명한 얼룩처럼 보였음 */
        int ox = OC ? (k % IMP_G) * IMP_C : k * IMP_C, oy = OC ? (k / IMP_G) * IMP_C : 0;
        for (int y = 0; y < IMP_C; y++) memcpy(A + ((size_t)(oy + y) * AW + ox) * 4, h1 + (size_t)y * IMP_C * 4, IMP_C * 4);
        free(h1);
    }
    free(Z); free(B);
    I->tex[0] = impMakeTex(A, AW, AH);
    unsigned char *a1 = impHalf(A, AW, AH, 0.5), *a2 = impHalf(a1, AW / 2, AH / 2, 0.5);
    I->tex[1] = impMakeTex(a1, AW / 2, AH / 2); I->tex[2] = impMakeTex(a2, AW / 4, AH / 4); free(a1); free(a2); free(A);
    I->ok = I->tex[0] && I->tex[1] && I->tex[2]; return I->ok ? I : NULL;
}
static int impGpu(const Imp *I, const double *P, double hw, double ht, double yb, double ex, double ez, double u0, double u1, double li);
static int impGpuM(const Imp *I, const double *M, const double *S, const double *B, const float *uv, double ls, double li);
static M3 *IMP_M; static double R3_NOW;
static int glInsOK;
static int impBatchOn(void) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOIMPBATCH") != NULL;
#ifdef JB_WASM
    return !off && GLON && rtOK() && !OLVX && !OJE_RMODE;   /* (0.10.1) HTML: WebGL2 = 인스턴싱 늘 있음 (jbw.mjs g3Ret uMd 4) */
#else
    return !off && GLON && glInsOK && rtOK() && !OLVX && !OJE_RMODE;
#endif
}   /* (0.10.1) 지금 그리는 물체 (칸 바뀜 섞기 상태) */
#define IMP_FADE 250.0   /* ms */
static void impPush(Imp *J, const double *P, double sh, double sv, double ry) {   /* GPU 묶음에 나무 하나 (자리 3 · 가로 · 세로 배율 · y 회전) */
    if (J->nib >= J->cib) { J->cib = J->cib ? J->cib * 2 : 1024; J->ib = jb_realloc(J->ib, sizeof(float) * 6 * J->cib); }
    float *o = J->ib + (size_t)J->nib * 6; J->nib++;
    o[0] = (float)P[0]; o[1] = (float)P[1]; o[2] = (float)P[2]; o[3] = (float)sh; o[4] = (float)sv; o[5] = (float)ry;
}
static void impDraw(const Imp *I, const double *P, const double *s, double ry, int al) {
    if (impOcta()) {   /* (0.10.1) 반구 팔면체: 모델 공간에서 눈 쪽 방향 → 가장 가까운 칸 · 판은 그 칸의 방향을 바라봄 (구운 그림과 같은 기하) */
        if (al >= 255 && T3_DF == 0 && impBatchOn()) {   /* (0.10.1 · 사용자: 「GPU 로 넘겨」) 칸 고르기 · 방향 · 빛은 셰이더 (uMd 4) — CPU 는 나무마다 6 개 값만 */
            double sh = fmax(fabs(s[0]), fabs(s[2])), sv = fabs(s[1]); impPush((Imp *)I, P, sh, sv, ry);
            if (IMP_M && !MIRP) { IMP_M->impC = 0; IMP_M->impP = 0; }
            double rr = I->rs * fmax(sh, sv), d[3] = {P[0] - C3E[0], P[1] + I->cy * sv - C3E[1], P[2] - C3E[2]}, zf = dot3(d, C3F) + rr; if (zf > RZMAX) RZMAX = zf;
            { double dn = sqrt(dot3(d, d)) - rr; if (dn < RZMIN) RZMIN = dn; }
            return;
        }
        double cyW = P[1] + I->cy * s[1], dw[3] = {C3E[0] - P[0], C3E[1] - cyW, C3E[2] - P[2]}, dl = sqrt(dot3(dw, dw)); if (dl < 1e-9) return;
        double cy_ = cos(ry), sy_ = sin(ry), dm[3] = {(dw[0] * cy_ - dw[2] * sy_) / dl, dw[1] / dl, (dw[0] * sy_ + dw[2] * cy_) / dl};   /* 세계 → 모델 (y 축 −ry) */
        int ci, cj; impOctEnc(dm, &ci, &cj);
        /* (0.10.1 · 사용자: 「각도 바뀔 때 그림 섞어서 넘어가게」) 칸이 바뀌면 IMP_FADE 동안 옛 칸 · 새 칸을 디더로 섞음 (GL · LOD 전환 중이 아닐 때)
         *   칸 경계에서 떨지 않게 새 칸 방향이 지금 칸보다 조금 (0.004) 더 가까울 때만 바꿈 · JDH_NOIMPFADE=1 = 바로 바꿈 */
        static int nofade = -1; if (nofade < 0) nofade = getenv("JDH_NOIMPFADE") != NULL;
        M3 *mm = IMP_M; int pc = -1; double fq = 0;
        if (mm) { int nc = cj * IMP_G + ci, cc = mm->impC - 1;
            if (cc >= 0 && cc != nc) { double ec[3], en[3]; impOctDec((cc % IMP_G + 0.5) / IMP_G * 2 - 1, (cc / IMP_G + 0.5) / IMP_G * 2 - 1, ec); impOctDec((ci + 0.5) / IMP_G * 2 - 1, (cj + 0.5) / IMP_G * 2 - 1, en);
                if (dot3(en, dm) < dot3(ec, dm) + 0.004) { ci = cc % IMP_G; cj = cc / IMP_G; nc = cc; }
                else if (!MIRP) { mm->impP = (short)(cc + 1); mm->impT = R3_NOW; } }
            if (!MIRP) mm->impC = (short)(nc + 1);
            if (!nofade && GLON && T3_DF == 0 && mm->impP > 0 && mm->impP != mm->impC) { double el = R3_NOW - mm->impT; if (el < IMP_FADE && el >= 0) { pc = mm->impP - 1; fq = el / IMP_FADE; } else mm->impP = 0; } }
        int cellI[2] = {ci, cj}, nPass = pc >= 0 ? 2 : 1; signed char df0 = T3_DF; int q = (int)fmin(15, fmax(1, floor(fq * 16)));
        for (int pass = 0; pass < nPass; pass++) {
        if (nPass == 2) { if (pass == 0) { ci = pc % IMP_G; cj = pc / IMP_G; T3_DF = (signed char)-q; } else { ci = cellI[0]; cj = cellI[1]; T3_DF = (signed char)q; } }
        static double CB[IMP_G * IMP_G][9]; static int cbOk;   /* (0.10.1) 칸마다 방향 · 오른쪽 · 위 (한 번만 셈 · 숲에서 나무 수천 그루마다 다시 세던 것) */
        if (!cbOk) { for (int c = 0; c < IMP_G * IMP_G; c++) { impOctDec((c % IMP_G + 0.5) / IMP_G * 2 - 1, (c / IMP_G + 0.5) / IMP_G * 2 - 1, CB[c]); impBasis(CB[c], CB[c] + 3, CB[c] + 6); } cbOk = 1; }
        const double *e = CB[cj * IMP_G + ci], *ux = e + 3, *uy = e + 6;
        double ew[3], uxw[3], uyw[3]; const double *src[3] = {e, ux, uy}; double *dst[3] = {ew, uxw, uyw};   /* 모델 → 세계 (y 축 +ry) */
        for (int q = 0; q < 3; q++) { const double *a = src[q]; double *b = dst[q]; b[0] = a[0] * cy_ + a[2] * sy_; b[1] = a[1]; b[2] = -a[0] * sy_ + a[2] * cy_; }
        double sh = fmax(fabs(s[0]), fabs(s[2])), sv = fabs(s[1]), hw = I->rs * sh, hh = I->rs * fmax(sh, sv);
        double cw[3] = {P[0], cyW, P[2]}, d[3] = {cw[0] - C3E[0], cw[1] - C3E[1], cw[2] - C3E[2]}, z = dot3(d, C3F); if (z < NEAR3) return;
        double hpx = 2 * hh * C3f / z; int L = GLON ? 0 : hpx > 96 ? 0 : hpx > 48 ? 1 : 2;
        double nn[3] = {ew[0] * 0.55, 0.83, ew[2] * 0.55}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)); li = fmin(1.3, li / 0.78);
        const double AT = IMP_C * IMP_G; float uv[4] = {(float)((ci * IMP_C + 0.5) / AT), (float)((IMP_C - 1) / AT), (float)((cj * IMP_C + 0.5) / AT), (float)((IMP_C - 1) / AT)};
        double B0[3] = {cw[0] - uyw[0] * hh, cw[1] - uyw[1] * hh, cw[2] - uyw[2] * hh};
        if (al >= 255) { double M[9] = {uxw[0], uxw[1], uxw[2], uyw[0], uyw[1], uyw[2], ew[0], ew[1], ew[2]}, S2[3] = {hw, 2 * hh, 1};
            double ls = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(ew, CAM3.light)); if (impGpuM(I, M, S2, B0, uv, ls, li)) continue; }
        SDL_Color col = {(Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li), (Uint8)al};
        double p0[3], p1[3], p2[3], p3[3]; for (int q = 0; q < 3; q++) { p0[q] = B0[q] - uxw[q] * hw; p1[q] = B0[q] + uxw[q] * hw; p2[q] = p1[q] + uyw[q] * 2 * hh; p3[q] = p0[q] + uyw[q] * 2 * hh; }
        double u0 = uv[0], u1 = uv[0] + uv[1], vb = uv[2] + uv[3], vt = uv[2];
        CV v0 = terCV(p0, u0, vb), v1 = terCV(p1, u1, vb), v2 = terCV(p2, u1, vt), v3 = terCV(p3, u0, vt);
        T3_SM = 0; T3_IMG = NULL; T3_FR = 2; T3_YMAX = (float)fmax(fmax(p0[1], p1[1]), fmax(p2[1], p3[1]));
        triEmit(v0, v1, v2, col, I->tex[L], NULL); triEmit(v0, v2, v3, col, I->tex[L], NULL);
        T3_FR = 0;
        }
        T3_DF = df0; return;
    }
    double ex = C3E[0] - P[0], ez = C3E[2] - P[2], el = hypot(ex, ez); if (el < 1e-9) return; ex /= el; ez /= el;
    double cy = cos(ry), sy = sin(ry), mx = ex * cy - ez * sy, mz = ex * sy + ez * cy, a = atan2(mx, mz); int k = ((int)floor(a / (2 * M_PI / IMP_N) + 0.5) % IMP_N + IMP_N) % IMP_N;
    double hw = I->hs * fabs(s[0]), ht = 2 * I->hs * fabs(s[1]), yb = P[1] + I->y0 * s[1], R[3] = {ez, 0, -ex};
    double d[3] = {P[0] - C3E[0], P[1] + ht / 2 - C3E[1], P[2] - C3E[2]}, z = dot3(d, C3F); if (z < NEAR3) return;
    double hpx = ht * C3f / z; int L = GLON ? 0 : hpx > 96 ? 0 : hpx > 48 ? 1 : 2;
    double nn[3] = {ex * 0.55, 0.83, ez * 0.55}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)); li = fmin(1.3, li / 0.78);
    SDL_Color col = {(Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li), (Uint8)al};
    double u0 = (k * IMP_C + 0.5) / (double)(IMP_C * IMP_N), u1 = ((k + 1) * IMP_C - 0.5) / (double)(IMP_C * IMP_N);
    if (al >= 255 && impGpu(I, P, hw, ht, yb, ex, ez, u0, u1, li)) return;   /* (0.10.1) GPU 에 올려 둔 판 하나를 같은 그림끼리 한 번에 (CPU 투영 · 흘려 보내기 없음) */
    double p0[3] = {P[0] - R[0] * hw, yb, P[2] - R[2] * hw}, p1[3] = {P[0] + R[0] * hw, yb, P[2] + R[2] * hw}, p2[3] = {p1[0], yb + ht, p1[2]}, p3[3] = {p0[0], yb + ht, p0[2]};
    CV v0 = terCV(p0, u0, 0.995), v1 = terCV(p1, u1, 0.995), v2 = terCV(p2, u1, 0.005), v3 = terCV(p3, u0, 0.005);
    T3_SM = 0; T3_IMG = NULL; T3_FR = 2; T3_YMAX = (float)(yb + ht);
    triEmit(v0, v1, v2, col, I->tex[L], NULL); triEmit(v0, v2, v3, col, I->tex[L], NULL);
    T3_FR = 0;
}
static void terGrass(Terra *T, const int *LOD, int al) {
    if (!T->ng) return;
    /* (0.10.1) 먼 풀: near (setGrassRange · 기본 50) 안은 빽빽하게 · 그 너머 range (GL 8 배 · 기본 그리기 3 배) 까지는 거리² 에 맞춰 포기를 줄이고 넓게 (땅을 덮는 정도는 그대로)
     *   빽빽한 반지름 r0 은 프레임 한도에 맞춰 저절로 줄어듦 (지난 프레임에 그릴 포기 수 → 다음 r0) */
    double gnr = T->grange > 0 ? T->grange : 50, range = gnr; if (OJE_RMODE && OJE_RDIST > 0) { range = fmin(range, OJE_RDIST); gnr = fmin(gnr, range); }
    /* (0.10.1) 풀잎은 가까이 (setGrassRange 안) 만 그림 · 그 너머는 땅을 풀색으로 칠함 (terDraw C->gf) — 한도를 넘으면 r0 이 줄고 풀색도 따라 당겨짐 */
    /* (0.10.1) 빽빽한 반지름은 지형 모두에 하나 (GK × 각 지형의 setGrassRange) — 지형마다 한도를 나누면 바이옴 경계를 넘을 때 몫이 뒤바뀌며 풀이 깜빡였음 */
    static long gFrame = -1; static double GK = 1, GQ = 1, gLast, gGenMs; static long gDemPrev, gDemCur; static int gBud;
    if (gFrame != TER_FRAME) { gFrame = TER_FRAME;
        double now = perf_now(), dt = gLast > 0 ? now - gLast : 16; gLast = now;   /* 풀 품질 0.15 ~ 1: 프레임이 느리면 (40ms 넘음) 한도를 줄이고 빠르면 (25ms 아래) 되돌림 */
        gGenMs = 0;   /* (0.10.1) 풀 조각 만들기 · 올리기는 프레임마다 약 2 ms 까지 (새 조각이 한꺼번에 들어올 때 한 프레임이 길어지던 끊김) */
       if (dt > 40 && dt < 2000) GQ = fmax(0.15, GQ * 0.95); else if (dt < 25) GQ = fmin(1, GQ * 1.03);
       { static int gq1 = -1; if (gq1 < 0) gq1 = getenv("JDH_GQ1") != NULL; if (gq1) GQ = 1; }
        double b0 = (GLON ? 48000 : 3000) * GQ, tg = GK;   /* 넉넉한 사이 (한도의 0.6 ~ 1.1) 는 그대로 · 바뀔 때는 프레임마다 2 % 까지 (넘침이 크면 10 %) */
        if (gDemCur > 1.1 * b0) tg = fmax(0.04, GK * sqrt(0.95 * b0 / (double)gDemCur)); else if (gDemCur < 0.6 * b0) tg = fmin(1, GK * 1.1);
        GK = tg < GK ? fmax(tg, GK * (gDemCur > 2 * b0 ? 0.9 : 0.98)) : fmin(tg, GK * 1.02);
        gDemPrev = gDemCur; gDemCur = 0; gBud = (int)(b0 * (GLON ? 2 : 1.5)); }   /* GPU: 한도의 2 배까지는 그대로 그림 (안전 한도만) */
    (void)gDemPrev;
    double r0 = fmax(2, gnr * GK); range = r0; T->gr0 = r0; long demand = 0;
    for (int g = 0; g < 8; g++) {
        TerGrass *G = &T->G[g]; if (!(G->dens > 0) || G->tex) continue; int w, h; unsigned char *px = ter_grass_px(G, &w, &h); if (!px) continue;
        G->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
        if (G->tex) { unsigned char *bl = rgbBleed(px, w, h); SDL_UpdateTexture(G->tex, NULL, bl ? bl : px, w * 4); free(bl); SDL_SetTextureBlendMode(G->tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(G->tex, SDL_ScaleModeLinear); }
    }
    int NC = T->cnx * T->cnz; static int *ord; static double *od; static int capO; if (capO < NC) { capO = NC; ord = jb_realloc(ord, sizeof(int) * NC); od = jb_realloc(od, sizeof(double) * NC); }
    int no = 0;
    for (int k = 0; k < NC; k++) {
        if (!LOD[k]) continue; int cx = k % T->cnx, cz = k / T->cnx; TerChunk *C = &T->ch[k];
        int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
        double lo[3] = {T->lo[0] + ia * T->dx, T->lo[1] + C->ymin, T->lo[2] + ja * T->dz}, hi[3] = {T->lo[0] + (ia + cw) * T->dx, T->lo[1] + C->ymax + 2, T->lo[2] + (ja + chh) * T->dz}, cp[3];
        for (int a = 0; a < 3; a++) cp[a] = fmax(lo[a], fmin(hi[a], C3E[a]));
        double d = sqrt((cp[0] - C3E[0]) * (cp[0] - C3E[0]) + (cp[1] - C3E[1]) * (cp[1] - C3E[1]) + (cp[2] - C3E[2]) * (cp[2] - C3E[2])); if (d > range) continue;
        int at = no++; while (at > 0 && od[at - 1] > d) { od[at] = od[at - 1]; ord[at] = ord[at - 1]; at--; } od[at] = d; ord[at] = k;
    }
    int budget = gBud; double t = SDL_GetTicks() / 1000.0, wx = T->gwind[0], wz = T->gwind[1], wl = sqrt(wx * wx + wz * wz), wk = T->gwk;
    if (wl > 1e-9) { wx /= wl; wz /= wl; } else { wx = 1; wz = 0; }
    double hw = C3W / 2 / C3f, hh = C3H / 2 / C3f;
    int rtG = rtOK() && al == 255 && !getenv("JDH_NOGRT");   /* (0.10.1) 풀잎을 GPU 에 올려 둠 (조각 · 풀 종류마다 한 번) · 바람 · 거리 줄임은 셰이더 — CPU 는 조각만 고름 */
    unsigned gkey = 0; if (rtG) { float kk[4] = {(float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2], (float)CAM3.amb}; gkey = 2166136261u; const unsigned char *kb = (const unsigned char *)kk; for (int q = 0; q < 16; q++) gkey = (gkey ^ kb[q]) * 16777619u; gkey = (gkey ^ (unsigned)T->gver * 7919u ^ (unsigned)T->gmod * 104729u) * 16777619u; }
    T3_SM = 0; T3_IMG = NULL; T3_GROUND = -1; T3_WS = 0; T3_RTR = 0; T3_FR = 2;   /* (0.10.1) 풀잎 = 잘라내는 텍스쳐 (알파 0 / 1) — GL 에서 텍스쳐끼리 묶임 (풀 종류가 여럿이어도 그리기 호출이 늘지 않음) */
    for (int q = 0; q < no; q++) {
        int k = ord[q], cx = k % T->cnx, cz = k / T->cnx; TerChunk *C = &T->ch[k];
        if (!C->gr || C->gver != C->ver || C->ggen != T->gver || C->gfr < 0.999) {   /* (0.10.1) 조각마다 한 번만 만듦 (거리에 따라 다시 만들던 것이 끊김의 원인) */
            if (gGenMs > GGEN_MS && q > 0) { if (!C->gr) continue; }   /* 이번 프레임 몫을 다 씀: 있던 것은 그대로 그리고 · 없는 것은 다음 프레임 (가까운 조각부터) */
            else { double fr = 1, sk0 = perf_now(); free(C->gr); C->gr = NULL; C->ngr = ter_grass_gen(T, cx, cz, &C->gr, fr); double el = perf_now() - sk0; SPK[1] += el; SPKN[1]++; gGenMs += el; C->gver = C->ver; C->ggen = T->gver; C->gfr = (float)fr; } }
        if (!C->ngr) continue;
        if (rtG) {
            unsigned key = (gkey ^ (unsigned)C->ver * 2654435761u) * 16777619u;
            if (C->grk != key && gGenMs > GGEN_MS && q > 0) { if (!C->grk) continue; }   /* 몫을 다 씀: 전에 올린 것을 그대로 (빛이 바뀐 경우 한두 프레임 늦게) */
            else if (C->grk != key) { double sk0 = perf_now(); static RV *GB; static int capG; if (capG < C->ngr * 12) { capG = C->ngr * 12 + 1024; GB = jb_realloc(GB, sizeof(RV) * capG); }
                for (int g = 0; g < 8; g++) {
                    TerGrass *G = &T->G[g]; int nv = 0; float hm = 0; if (!(G->dens > 0)) { if (C->grb[g]) rtDel(C->grb[g]); C->grb[g] = 0; C->grn[g] = 0; continue; }
                    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < C->ngr; i++) {
                        const float *o = C->gr + i * TER_GRF; if ((int)o[6] != g) continue;
                        double gm[3], gs; ter_grass_mod(T, G, (o[0] - T->lo[0]) / T->dx, (o[2] - T->lo[2]) / T->dz, gm, &gs); if (gs < 0.05) continue; double h = o[3] * fmin(gs, 4);
                        if (!pass) { if (h > hm) hm = (float)h; continue; }
                        int ii = (int)((o[0] - T->lo[0]) / T->dx + 0.5), jj = (int)((o[2] - T->lo[2]) / T->dz + 0.5); if (ii < 0) ii = 0; if (jj < 0) jj = 0; if (ii >= T->nx) ii = T->nx - 1; if (jj >= T->nz) jj = T->nz - 1;
                        const float *nn = T->n[(size_t)jj * T->nx + ii]; double nd[3] = {nn[0], nn[1], nn[2]}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nd, CAM3.light)); li = fmin(1.25, li * 1.05);
                        Uint8 cr = (Uint8)fmin(255, 255 * li * gm[0]), cg = (Uint8)fmin(255, 255 * li * gm[1]), cb = (Uint8)fmin(255, 255 * li * gm[2]);
                        Uint8 ph = (Uint8)fmin(255, fmax(0, o[7] / 6.2831853 * 255 + 0.5)), hq = (Uint8)fmin(255, h / fmax(hm, 1e-6) * 255 + 0.5); double hr = hq / 255.0 * hm, w2 = hr * 0.45;
                        double tx_ = o[9] * hr, tz_ = o[10] * hr, ty_ = hr * sqrt(fmax(0.2, 1 - o[9] * o[9] - o[10] * o[10]));   /* (0.10.1) 벽 풀: 끝이 벽 바깥으로 */
                        for (int pl = 0; pl < 2; pl++) { double ux = pl ? -o[5] : o[4], uz = pl ? o[4] : o[5];
                            double P[4][3] = {{o[0] - ux * w2, o[1], o[2] - uz * w2}, {o[0] + ux * w2, o[1], o[2] + uz * w2}, {o[0] + tx_ + ux * w2, o[1] + ty_, o[2] + tz_ + uz * w2}, {o[0] + tx_ - ux * w2, o[1] + ty_, o[2] + tz_ - uz * w2}};
                            static const float UU[4][2] = {{0.02f, 0.99f}, {0.98f, 0.99f}, {0.98f, 0.01f}, {0.02f, 0.01f}}; static const int ID[6] = {0, 1, 2, 0, 2, 3};
                            for (int e = 0; e < 6; e++) { RV *v = &GB[nv++]; int c = ID[e]; v->x = (float)P[c][0]; v->y = (float)P[c][1]; v->z = (float)P[c][2]; v->l[0] = cr; v->l[1] = cg; v->l[2] = cb; v->l[3] = 255; v->u = UU[c][0]; v->v = UU[c][1]; v->g[0] = ph; v->g[1] = hq; v->g[2] = v->g[3] = 0; } }
                    }
                    if (nv) C->grb[g] = rtUp(C->grb[g], GB, nv); else if (C->grb[g]) { rtDel(C->grb[g]); C->grb[g] = 0; } C->grn[g] = nv; C->grh[g] = hm;
                }
                C->grk = key; gGenMs += perf_now() - sk0; }
            if (budget <= 0) { demand += C->ngr; continue; }
            double tt = fmod(t, 3600.0);
            for (int g = 0; g < 8; g++) { if (!C->grn[g] || !C->grb[g] || !T->G[g].tex) continue;
                if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
                RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = C->grb[g]; R->n = C->grn[g]; R->t = (SDL_Texture *)T->G[g].tex; R->md = 2; R->cut = 1;
                R->col[0] = R->col[1] = R->col[2] = R->col[3] = 1; R->S[0] = C->grh[g]; R->S[1] = (float)range; R->S[2] = (float)tt; R->P[0] = (float)wx; R->P[1] = (float)wz; R->P[2] = (float)wk; R->M[0] = R->M[4] = R->M[8] = 1; R->sky = 1; R->uv[1] = R->uv[3] = 1; }
            { int ia = cx * TER_CH, ja = cz * TER_CH; for (int q = 0; q < 8; q++) { double wq[3] = {T->lo[0] + (ia + (q & 1 ? TER_CH : 0)) * T->dx, T->lo[1] + (q & 2 ? C->ymax + 3 : C->ymin), T->lo[2] + (ja + (q & 4 ? TER_CH : 0)) * T->dz};
                double d[3] = {wq[0] - C3E[0], wq[1] - C3E[1], wq[2] - C3E[2]}, zf = dot3(d, C3F); if (zf > RZMAX) RZMAX = zf; { static double b0_[3]; if (q == 0) memcpy(b0_, wq, sizeof b0_); else if (q == 7) rzBox(b0_, wq); } } }
            budget -= C->ngr; demand += C->ngr; continue;
        }
        if (!GLON) {   /* 언덕 뒤에 숨은 조각 (가운데 꼭대기가 가려짐) */
            int ia = cx * TER_CH, ja = cz * TER_CH; double top[3] = {T->lo[0] + (ia + TER_CH / 2.0) * T->dx, T->lo[1] + C->ymax + 1, T->lo[2] + (ja + TER_CH / 2.0) * T->dz};
            if (ter_occluded(T, C3E, top)) continue;
        }
        for (int i = 0; i < C->ngr; i++) {
            const float *o = C->gr + i * TER_GRF; TerGrass *G = &T->G[(int)o[6]]; if (!(G->dens > 0)) continue;
            double b[3] = {o[0], o[1], o[2]}, e[3] = {b[0] - C3E[0], b[1] - C3E[1], b[2] - C3E[2]}, d = sqrt(dot3(e, e)); if (d > range) continue;
            double pk = 1;
            double h = o[3] * (d > 0.75 * range ? (range - d) / (0.25 * range) : 1); if (h < 0.02) continue;   /* 끝에서 낮아지며 사라짐 (그 자리는 풀색 땅) */
            double cz2 = dot3(e, C3F); if (cz2 < NEAR3 - h) continue;
            double cx2 = dot3(e, C3R), cy2 = dot3(e, C3U), mz = fmax(cz2, NEAR3); if (fabs(cx2) > mz * hw + h * 1.5 || cy2 > mz * hh + h * 1.5 || cy2 < -mz * hh - h * 1.5) continue;
            int ii = (int)((b[0] - T->lo[0]) / T->dx + 0.5), jj = (int)((b[2] - T->lo[2]) / T->dz + 0.5); if (ii < 0) ii = 0; if (jj < 0) jj = 0; if (ii >= T->nx) ii = T->nx - 1; if (jj >= T->nz) jj = T->nz - 1;
            double gm[3], gs; ter_grass_mod(T, G, (b[0] - T->lo[0]) / T->dx, (b[2] - T->lo[2]) / T->dz, gm, &gs); if (gs < 0.05) continue; h *= fmin(gs, 4);   /* (0.10.1) setGrassColor · tintGrass · scaleGrass */
            const float *nn = T->n[(size_t)jj * T->nx + ii]; double nd[3] = {nn[0], nn[1], nn[2]}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nd, CAM3.light)); li = fmin(1.25, li * 1.05);
            SDL_Color col = {(Uint8)fmin(255, 255 * li * gm[0]), (Uint8)fmin(255, 255 * li * gm[1]), (Uint8)fmin(255, 255 * li * gm[2]), (Uint8)al};
            if (budget <= 0) { demand++; continue; }
            SDL_Texture *gtx = (SDL_Texture *)G->tex; double ua = 0.02, ub = 0.98;
            if (!GLON) {   /* (0.10.1) 기본 그리기 밉맵: 화면에서 작은 포기는 줄인 풀잎 그림 (반짝임 · 자글거림 없게) */
                double spx = h * C3f / fmax(d, 1e-3); int L = spx < 5 ? 3 : spx < 12 ? 2 : spx < 28 ? 1 : 0;
                if (L) { if (!G->texL[L - 1]) { int pw, ph; unsigned char *px = ter_grass_px(G, &pw, &ph); if (px) { unsigned char *bl = rgbBleed(px, pw, ph); G->texL[L - 1] = pxTexLod(bl ? bl : px, pw, ph, L); free(bl); } } if (G->texL[L - 1]) gtx = (SDL_Texture *)G->texL[L - 1]; }
            }   /* 한도를 넘은 것은 세기만 (다음 프레임 r0) */
            double sway = wk * h * (0.6 * sin(t * 1.9 + o[7]) + 0.4 * sin(t * 3.1 + o[7] * 1.7)), w2 = h * 0.45 * fmin(4, 1 / sqrt(pk));   /* 줄인 만큼 넓게 (4 배까지) */
            double top[3] = {b[0] + wx * sway + o[9] * h, b[1] + h * sqrt(fmax(0.2, 1 - o[9] * o[9] - o[10] * o[10])), b[2] + wz * sway + o[10] * h};   /* (0.10.1) 벽 풀: 끝이 벽 바깥으로 */
            int npl = d > r0 * 1.2 ? 1 : 2; double fx_ = -e[2], fz_ = e[0], fl_ = sqrt(fx_ * fx_ + fz_ * fz_) + 1e-9; fx_ /= fl_; fz_ /= fl_;   /* (0.10.1) 먼 포기 = 눈을 향한 판 하나 (삼각형 반) · 가까우면 엇갈린 판 둘 */
            if (npl == 1) w2 *= 1.25;
            for (int pl = 0; pl < npl; pl++) {
                double ux = npl == 1 ? fx_ : pl ? -o[5] : o[4], uz = npl == 1 ? fz_ : pl ? o[4] : o[5];
                double p0[3] = {b[0] - ux * w2, b[1], b[2] - uz * w2}, p1[3] = {b[0] + ux * w2, b[1], b[2] + uz * w2}, p2[3] = {top[0] + ux * w2, top[1], top[2] + uz * w2}, p3[3] = {top[0] - ux * w2, top[1], top[2] - uz * w2};
                CV v0 = terCV(p0, ua, 0.99), v1 = terCV(p1, ub, 0.99), v2 = terCV(p2, ub, 0.01), v3 = terCV(p3, ua, 0.01);
                T3_YMAX = (float)top[1]; triEmit(v0, v1, v2, col, gtx, NULL); triEmit(v0, v2, v3, col, gtx, NULL);
            }
            budget--; demand++;
        }
    }
    T3_FR = 0; T->gdem = (double)demand; T->gfr = TER_FRAME; gDemCur += demand; gBud = budget;
}
/* (0.10.1) 동굴 입구 칸: 지형 칸을 동굴 칸 크기의 반쯤으로 잘게 나누어 땅 겉 바로 아래가 파이지 않은 작은 삼각형만 그림 (지형과 같은 텍스쳐 · 빛) */
/* (0.10.1 · 사용자: 「159 ~ 163 오락가락」) 동굴 입구 칸의 높이 · 법선 · 파임 값 기억 — cave_surf_val 을 매 프레임 칸마다 81 번 부르던 것 (숲 터널 근처 프레임에 최대 16 ms)
 *   열쇠 = 지형 · 칸 · 나눔 수 · 조각 ver · CAVE_VER · JDH_NOHOLECACHE=1 = 매번 셈 */
typedef struct { const Terra *T; int ii, jj, SS, cver, kver; float y[81], n[81][3], F[81]; } HoleC;
static HoleC *HCT[8192];
static HoleC *holeGet(Terra *T, int ii, int jj, int SS, int cver, double cs, int hole) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOHOLECACHE") != NULL;
    unsigned h = ((unsigned)(uintptr_t)T * 2654435761u ^ (unsigned)ii * 73856093u ^ (unsigned)jj * 19349663u) & 8191; HoleC *c = HCT[h];
    if (!off && c && c->T == T && c->ii == ii && c->jj == jj && c->SS == SS && c->cver == cver && c->kver == CAVE_VER) return c;
    if (!c) c = HCT[h] = jb_calloc(sizeof(HoleC));
    c->T = T; c->ii = ii; c->jj = jj; c->SS = SS; c->cver = cver; c->kver = CAVE_VER;
    for (int b = 0; b <= SS; b++) for (int a = 0; a <= SS; a++) { double fi = ii + (double)a / SS, fj = jj + (double)b / SS, x = T->lo[0] + fi * T->dx, z = T->lo[2] + fj * T->dz, y = 0, nn[3] = {0, 1, 0};
        ter_at(T, x, z, &y, nn); int k = b * 9 + a; c->y[k] = (float)y; for (int q = 0; q < 3; q++) c->n[k][q] = (float)nn[q]; c->F[k] = (float)(hole ? cave_surf_val(T, x, z) - 0.35 * cs : -1); }
    return c;
}
static void terHoleBlock(Terra *T, int ia, int ja, int cw, int chh, double tr, int i0, int j0, int i1, int j1, SDL_Color col, SDL_Texture *tex, int nLO, Obj **LO) {
    double cs = cave_min_cs(T); int S = cs > 0 ? (int)ceil(fmax(T->dx, T->dz) / (cs * 0.5)) : 1; if (S < 1) S = 1; if (S > 8) S = 8;
    for (int jj = j0; jj < j1; jj++) for (int ii = i0; ii < i1; ii++) {
        int hole = T->hole[(size_t)jj * (T->nx - 1) + ii];
        int SS = hole ? S : 1; int cver = T->ch[(jj / TER_CH) * T->cnx + ii / TER_CH].ver; const HoleC *hc = holeGet(T, ii, jj, SS, cver, cs, hole);
        CV V[9][9]; double W[9][9][3], F[9][9];
        for (int b = 0; b <= SS; b++) for (int a = 0; a <= SS; a++) {
            double fi = ii + (double)a / SS, fj = jj + (double)b / SS, x = T->lo[0] + fi * T->dx, z = T->lo[2] + fj * T->dz; int k_ = b * 9 + a; double y = hc->y[k_], nn[3] = {hc->n[k_][0], hc->n[k_][1], hc->n[k_][2]};
            F[b][a] = hc->F[k_];   /* 조금 덜 잘라 입구 가장자리를 지형이 살짝 덮음 (동굴 천장 끝과 틈이 안 보이게) */ double *w = W[b][a]; w[0] = x; w[1] = y; w[2] = z; CV *v = &V[b][a]; memset(v, 0, sizeof *v);
            double d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]}; v->c[0] = dot3(d, C3R); v->c[1] = dot3(d, C3U); v->c[2] = dot3(d, C3F);
            v->u = (0.5 + (fi - ia) / cw * (tr - 1)) / tr; v->v = (0.5 + (fj - ja) / chh * (tr - 1)) / tr;
            double li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)), l3[3] = {li, li, li};
            for (int L = 0; L < nLO; L++) { Obj *lo = LO[L]; double e[3] = {lo->pos[0] - w[0], lo->pos[1] - w[1], lo->m3->z - w[2]}, ee = dot3(e, e), el = sqrt(ee);
                double f = el < 1e-9 ? 1 : fmax(0, dot3(nn, e) / el); f *= lo->m3->lightK / (1 + ee / 16); for (int q = 0; q < 3; q++) l3[q] += f * lo->m3->lightC[q]; }
            if (nOLV) { float tv[OPX_MAX]; if (OPX_RT) opxVisPt(w, nn, tv); opxAdd(w, nn, OPX_RT ? tv : NULL, l3); }
            for (int q = 0; q < 3; q++) v->l[q] = (float)l3[q];
        }
        for (int b = 0; b < SS; b++) for (int a = 0; a < SS; a++) {
            int tri[2][3][2] = {{{a, b}, {a, b + 1}, {a + 1, b}}, {{a + 1, b}, {a, b + 1}, {a + 1, b + 1}}};
            for (int t = 0; t < 2; t++) {
                const double *A_ = W[tri[t][0][1]][tri[t][0][0]], *B_ = W[tri[t][1][1]][tri[t][1][0]], *C_ = W[tri[t][2][1]][tri[t][2][0]];
                double e1[3] = {B_[0] - A_[0], B_[1] - A_[1], B_[2] - A_[2]}, e2[3] = {C_[0] - A_[0], C_[1] - A_[1], C_[2] - A_[2]}, nn[3], toE[3] = {C3E[0] - A_[0], C3E[1] - A_[1], C3E[2] - A_[2]};
                cross3(e1, e2, nn); if (dot3(nn, toE) <= 0) continue;
                T3_YMAX = (float)fmax(A_[1], fmax(B_[1], C_[1]));
                CV P[3]; double f[3]; for (int e = 0; e < 3; e++) { P[e] = V[tri[t][e][1]][tri[t][e][0]]; f[e] = F[tri[t][e][1]][tri[t][e][0]]; }
                if (f[0] <= 0 && f[1] <= 0 && f[2] <= 0) { triEmit(P[0], P[1], P[2], col, tex, NULL); continue; }
                if (f[0] > 0 && f[1] > 0 && f[2] > 0) continue;
                CV O[4]; int no = 0;   /* 파인 곳 (f > 0) 을 잘라냄 — 경계 = f 가 0 인 선 (변 위에서 선형) */
                for (int e = 0; e < 3; e++) { int g = (e + 1) % 3; if (f[e] <= 0) O[no++] = P[e]; if ((f[e] <= 0) != (f[g] <= 0)) O[no++] = cvLerp(&P[e], &P[g], f[e] / (f[e] - f[g])); }
                for (int e = 1; e + 1 < no; e++) triEmit(O[0], O[e], O[e + 1], col, tex, NULL);
            }
        }
    }
}
/* (0.10.1) 조각 꼭짓점 (붙박이 GPU 버퍼용) — 칸 · 치마 · uv (u0 + us × 조각 안 uv · 먼 조각 묶음은 이어 붙인 그림의 칸) */
static int terMesh(Terra *T, TerChunk *C, int ia, int ja, int cw, int chh, int step, const int *nsE, double tr, double gNear, RV *RG, RV *RB, float u0, float v0, float us) {
        int I[TER_CH + 2], J[TER_CH + 2], ni = 0, nj = 0;
        for (int i = 0; i < cw; i += step) I[ni++] = i; I[ni++] = cw;
        for (int j = 0; j < chh; j += step) J[nj++] = j; J[nj++] = chh;
                for (int b = 0; b < nj; b++) for (int a = 0; a < ni; a++) {
                    int i = ia + I[a], j = ja + J[b]; size_t q = (size_t)j * T->nx + i; RV *r = &RG[b * ni + a];
                    r->x = (float)(T->lo[0] + i * T->dx); r->y = (float)(T->lo[1] + T->h[q]); r->z = (float)(T->lo[2] + j * T->dz);
                    r->u = u0 + us * (float)((0.5 + (double)I[a] / cw * (tr - 1)) / tr); r->v = v0 + us * (float)((0.5 + (double)J[b] / chh * (tr - 1)) / tr);
                    double nn[3] = {T->n[q][0], T->n[q][1], T->n[q][2]}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)); Uint8 lb = (Uint8)(fmin(1, li) * 255 + 0.5);
                    r->l[0] = r->l[1] = r->l[2] = lb; r->l[3] = 255;
                    if (gNear > 0) { const unsigned char *g4 = C->gf + ((size_t)J[b] * (cw + 1) + I[a]) * 4; memcpy(r->g, g4, 4); } else memset(r->g, 0, 4);
                }
                int nv = 0;
                int hc = T->hole && T->hch && T->hch[(ja / TER_CH) * T->cnx + ia / TER_CH];   /* (0.10.1) 동굴 입구 칸은 빼고 (그 칸은 매 프레임 따로 잘라 그림) */
                for (int b = 0; b + 1 < nj; b++) for (int a = 0; a + 1 < ni; a++) { int v00 = b * ni + a, v10 = v00 + 1, v01 = v00 + ni, v11 = v01 + 1;
                    if (hc) { int hit = 0; for (int jj = ja + J[b]; jj < ja + J[b + 1] && !hit; jj++) for (int ii = ia + I[a]; ii < ia + I[a + 1] && !hit; ii++) hit = T->hole[(size_t)jj * (T->nx - 1) + ii]; if (hit) continue; }
                    RB[nv++] = RG[v00]; RB[nv++] = RG[v01]; RB[nv++] = RG[v10]; RB[nv++] = RG[v10]; RB[nv++] = RG[v01]; RB[nv++] = RG[v11]; }
                for (int side = 0; side < 4; side++) {   /* 치마 (원래 길과 같은 깊이) — 이웃이 안 보이면 내 걸음으로 */
                    int ns = nsE[side]; if (!ns) continue;
                    int alongX = side >= 2, fixed = side == 0 ? ia : side == 1 ? ia + cw : side == 2 ? ja : ja + chh, a0 = alongX ? ia : ja, a1 = alongX ? ia + cw : ja + chh;
                    float sk = (float)(terEdgeDev(T, fixed, a0, a1, step, alongX) + terEdgeDev(T, fixed, a0, a1, ns, alongX) + 0.002 * (1 + T->ext[1]));
                    int cnt = alongX ? ni : nj;
                    for (int e = 0; e + 1 < cnt; e++) {
                        int p0 = alongX ? (side == 2 ? 0 : (nj - 1) * ni) + e : e * ni + (side == 0 ? 0 : ni - 1), p1 = alongX ? p0 + 1 : p0 + ni;
                        RV t0 = RG[p0], t1 = RG[p1], b0 = t0, b1 = t1; b0.y -= sk; b1.y -= sk;
                        RB[nv++] = t0; RB[nv++] = b0; RB[nv++] = t1; RB[nv++] = t1; RB[nv++] = b0; RB[nv++] = b1;
                    }
                }
        return nv;
}
static void terDraw(Terra *T, Obj *o, int nLO, Obj **LO) {
    if (o->off) return;
    { double q0 = perf_now(); ter_bake_resume(); ter_bake_prep(T);
    { static long bkF = -1; static double bkT; if (bkF != TER_FRAME) { double nw = perf_now(), fr = bkT ? nw - bkT : 16; bkT = nw; bkF = TER_FRAME; (void)fr; ter_bake_step(GLON ? 4 : 3); } } TT[1] += perf_now() - q0; }   /* (0.10.1) HTML: 스레드 없이 프레임마다 정해진 시간만 굽기 (EXE 는 빈 함수) */   /* (0.10.1) 뒤 스레드 굽기: 지형 명령 뒤 멈춘 것을 풀고 · 그림 읽기는 본 스레드에서 */
    T3_WS = 0; T3_RTR = 0; T3_FR = 1; T3_GROUND = GLON ? -1 : -3;   /* 기본 그리기: 지형 층 (-3) = 그 아래의 바닥 (물 평면 등) 다음 · 같은 높이의 물체 전 */ T3_IMG = NULL; T3_ND = 0;
    int al = o->alpha >= 0 ? o->alpha : 255, textured = 0; for (int k = 0; k < 8; k++) if (T->L[k].img) textured = 1;
    int r0, g0, b0; hexRGB(T->color, &r0, &g0, &b0);
    double target = GLON ? 6 : 12, cell = fmin(T->dx, T->dz);
    int NC = T->cnx * T->cnz; static int *LOD; static int capL; if (capL < NC) { capL = NC; LOD = jb_realloc(LOD, sizeof(int) * NC); }
    for (int cz = 0; cz < T->cnz; cz++) for (int cx = 0; cx < T->cnx; cx++) {   /* 1: 보이는 조각 · 걸음 */
        int k = cz * T->cnx + cx; TerChunk *C = &T->ch[k]; LOD[k] = 0;
        int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
        double lo[3] = {T->lo[0] + ia * T->dx, T->lo[1] + C->ymin, T->lo[2] + ja * T->dz}, hi[3] = {T->lo[0] + (ia + cw) * T->dx, T->lo[1] + C->ymax, T->lo[2] + (ja + chh) * T->dz};
        int outN = 1, outP[4] = {1, 1, 1, 1};
        for (int q = 0; q < 8; q++) {
            double w[3] = {q & 1 ? hi[0] : lo[0], q & 2 ? hi[1] : lo[1], q & 4 ? hi[2] : lo[2]}, d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]}, cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)};
            if (cc[2] >= NEAR3) outN = 0; for (int p = 0; p < 4; p++) if (frPlane(p, cc) >= 0) outP[p] = 0;
        }
        double cp[3]; for (int a = 0; a < 3; a++) cp[a] = fmax(lo[a], fmin(hi[a], C3E[a]));
        double dd = sqrt((cp[0] - C3E[0]) * (cp[0] - C3E[0]) + (cp[1] - C3E[1]) * (cp[1] - C3E[1]) + (cp[2] - C3E[2]) * (cp[2] - C3E[2]));
        if (OJE_RMODE && OJE_RDIST > 0 && dd > OJE_RDIST) continue;
        if (OJE_EXR > 0 && dd > 2 * OJE_EXR) continue;
        C->nearF = (int)TER_FRAME;   /* (0.10.1 · 사용자: 화면 돌릴 때 튐) 거리 안 = 시야 밖이어도 텍스쳐 · 메쉬 · 풀을 버리지 않음 (돌아보면 다시 굽고 올리던 것) */
        if (outN || outP[0] || outP[1] || outP[2] || outP[3]) continue;
        double pxs = cell * C3f / fmax(dd, cell * 0.5); int step = 1; while (step < TER_CH && step * pxs < target) step *= 2;
        LOD[k] = step;
    }
    double gNear = 0; if (T->ng) { gNear = T->grange > 0 ? T->grange : 50; if (T->gr0 > 0) gNear = fmin(gNear, T->gr0); }
    static CV *VB; static double (*WP)[3]; static int capV; int MV = (TER_CH + 1) * (TER_CH + 1); if (capV < MV) { capV = MV; VB = jb_realloc(VB, sizeof(CV) * MV); WP = jb_realloc(WP, sizeof(double) * 3 * MV); }
    int rtOn = rtOK() && !nLO && !OLVX && al == 255; static RV *RG, *RB; static int capRB;
    if (rtOn && !RG) { RG = jb_alloc(sizeof(RV) * MV); capRB = TER_CH * TER_CH * 6 + 4 * (TER_CH + 1) * 6 + 64; RB = jb_alloc(sizeof(RV) * capRB); }
    /* (0.10.1) 먼 조각 묶음: 4 × 4 조각이 모두 보이고 · 멀어서 그림이 작으면 (≤ 64) 그림 16 장을 한 장으로 이어 붙이고 꼭짓점도 버퍼 하나로 → 그리기 호출 1 번
     *   (조각마다 그리던 먼 땅이 호출 수백 번이던 것) · 이어 붙인 그림은 이웃 조각이 실제로도 이웃이라 이음매 없음 · JDH_NOFARB=1 이면 끔 */
    static unsigned char *MRG; static int capM, *FBX, nFBX; if (capM < NC) { capM = NC; MRG = jb_realloc(MRG, NC); FBX = jb_realloc(FBX, sizeof(int) * NC); } memset(MRG, 0, NC); nFBX = 0;
    { static int noFB = -1; if (noFB < 0) noFB = getenv("JDH_NOFARB") != NULL;
      if (rtOn && textured && !noFB) {
        int nbx = (T->cnx + FB_N - 1) / FB_N, nbz = (T->cnz + FB_N - 1) / FB_N;
        if (!T->fb || T->nfb != nbx * nbz) { if (T->fb) rd_ter_fb_free(T); T->nfb = nbx * nbz; T->fb = jb_calloc(sizeof(FarB) * T->nfb); }
        static RV *FBV; static int capFBV; int need = FB_N * FB_N * (TER_CH * TER_CH * 6 + 4 * (TER_CH + 1) * 6 + 64); if (capFBV < need) { capFBV = need; FBV = jb_realloc(FBV, sizeof(RV) * capFBV); }
        for (int bz = 0; bz < nbz; bz++) for (int bx = 0; bx < nbx; bx++) {
            int ok = 1, sr = 0, n = 0, vis = 0; int FBL[FB_N * FB_N][2], nFBL = 0;
            for (int z = bz * FB_N; z < bz * FB_N + FB_N; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N; x++) if (x < T->cnx && z < T->cnz && LOD[z * T->cnx + x]) vis++;
            if (!vis) continue;
            for (int z = bz * FB_N; z < bz * FB_N + FB_N && ok; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N && ok; x++) {
                if (x >= T->cnx || z >= T->cnz) continue; int k = z * T->cnx + x; TerChunk *C = &T->ch[k]; n++;
                if (T->hole && T->hch && T->hch[k]) { ok = 0; FBR[0]++; break; }
                if (!LOD[k]) {   /* 화면 밖 조각도 묶음에 넣음 (먼 곳 · 꼭짓점 적음) — 걸음은 거리로 · 그리기 범위 밖이면 묶지 않음 */
                    int ia_ = x * TER_CH, ja_ = z * TER_CH; double lo_[3] = {T->lo[0] + ia_ * T->dx, T->lo[1] + C->ymin, T->lo[2] + ja_ * T->dz}, hi_[3] = {T->lo[0] + (ia_ + TER_CH) * T->dx, T->lo[1] + C->ymax, T->lo[2] + (ja_ + TER_CH) * T->dz}, cp_[3];
                    for (int a = 0; a < 3; a++) cp_[a] = fmax(lo_[a], fmin(hi_[a], C3E[a])); double d_ = sqrt((cp_[0] - C3E[0]) * (cp_[0] - C3E[0]) + (cp_[1] - C3E[1]) * (cp_[1] - C3E[1]) + (cp_[2] - C3E[2]) * (cp_[2] - C3E[2]));
                    if ((OJE_RMODE && OJE_RDIST > 0 && d_ > OJE_RDIST) || (OJE_EXR > 0 && d_ > 2 * OJE_EXR)) { ok = 0; FBR[0]++; break; }
                    double pxs_ = cell * C3f / fmax(d_, cell * 0.5); int st_ = 1; while (st_ < TER_CH && st_ * pxs_ < target) st_ *= 2; FBL[nFBL][0] = k; FBL[nFBL][1] = st_; nFBL++; }
                int ia = x * TER_CH, ja = z * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
                double ccx = T->lo[0] + (ia + cw / 2.0) * T->dx, ccz = T->lo[2] + (ja + chh / 2.0) * T->dz, ccy = T->lo[1] + (C->ymin + C->ymax) / 2;
                double dd = sqrt((ccx - C3E[0]) * (ccx - C3E[0]) + (ccy - C3E[1]) * (ccy - C3E[1]) + (ccz - C3E[2]) * (ccz - C3E[2]));
                double want = fmax(cw * T->dx, chh * T->dz) * C3f / fmax(dd, 1e-3) * (GLON ? 0.8 : 0.6); int res = 16; while (res < 2048 && res < want) res *= 2;
                if (res > FB_RES) { ok = 0; FBR[1]++; break; }
                { double q0 = perf_now(); terTex(T, C, x, z, res); TT[5] += perf_now() - q0; }   /* 굽기 요청 · 다 된 그림 올리기는 그대로 */
                if (!C->tex || !C->spx || C->sres != (C->bres < FB_RES ? C->bres : FB_RES) || C->otex) { ok = 0; FBR[2 + (!C->tex ? 0 : C->bver != C->ver ? 1 : !C->spx ? 2 : C->otex ? 4 : 3)]++; break; }
                sr = FB_RES;
            }
            if (!ok || n < 2) continue;
            for (int q = 0; q < nFBL; q++) { LOD[FBL[q][0]] = FBL[q][1]; FBX[nFBX++] = FBL[q][0]; }   /* 화면 밖 조각 걸음 (그리고 나서 0 으로 되돌림 · 풀은 안 만듦) */
            FarB *F = &((FarB *)T->fb)[bz * nbx + bx]; F->seen = TER_FRAME;
            unsigned key = 2166136261u, tkey = 2166136261u;
            #define FKH(h, x) h = (h ^ (unsigned)(x)) * 16777619u
            { float lf[4] = {(float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2], (float)CAM3.amb}; for (int q = 0; q < 4; q++) { unsigned u; memcpy(&u, &lf[q], 4); FKH(key, u); } }
            FKH(key, gNear > 0); FKH(key, sr); FKH(tkey, sr);
            for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) {
                int k = z * T->cnx + x; TerChunk *C = &T->ch[k]; FKH(key, k); FKH(key, LOD[k]); FKH(key, C->ver); FKH(key, gNear > 0 ? C->gfgen + 1 : 0); FKH(tkey, k); FKH(tkey, C->bver);
                for (int side = 0; side < 4; side++) { int nx_ = x + (side == 0 ? -1 : side == 1 ? 1 : 0), nz_ = z + (side == 2 ? -1 : side == 3 ? 1 : 0);
                    FKH(key, nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz ? 0 : LOD[nz_ * T->cnx + nx_] ? LOD[nz_ * T->cnx + nx_] : LOD[k]); } }
            if (!F->tex || F->tkey != tkey) {   /* 그림 이어 붙이기 (FB_N × sr) */
                int W_ = FB_N * sr; static unsigned char *AP; static int capAP; if (capAP < W_ * W_ * 4) { capAP = W_ * W_ * 4; AP = jb_realloc(AP, capAP); } memset(AP, 0, (size_t)W_ * W_ * 4);
                for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) { TerChunk *C = &T->ch[z * T->cnx + x]; int cs = C->sres;
                    if (cs == sr) { for (int r = 0; r < sr; r++) memcpy(AP + ((size_t)((z - bz * FB_N) * sr + r) * W_ + (x - bx * FB_N) * sr) * 4, C->spx + (size_t)r * sr * 4, (size_t)sr * 4); continue; }
                    for (int r = 0; r < sr; r++) for (int c = 0; c < sr; c++) {   /* 작은 그림 (아주 먼 조각) 은 이중 선형으로 키움 */
                        double fu = (c + 0.5) * cs / sr - 0.5, fv = (r + 0.5) * cs / sr - 0.5; int u0 = (int)floor(fu), v0 = (int)floor(fv); double au = fu - u0, av = fv - v0;
                        int u1 = u0 + 1, v1 = v0 + 1; if (u0 < 0) u0 = 0; if (v0 < 0) v0 = 0; if (u1 > cs - 1) u1 = cs - 1; if (v1 > cs - 1) v1 = cs - 1;
                        const unsigned char *p00 = C->spx + ((size_t)v0 * cs + u0) * 4, *p10 = C->spx + ((size_t)v0 * cs + u1) * 4, *p01 = C->spx + ((size_t)v1 * cs + u0) * 4, *p11 = C->spx + ((size_t)v1 * cs + u1) * 4;
                        unsigned char *d = AP + ((size_t)((z - bz * FB_N) * sr + r) * W_ + (x - bx * FB_N) * sr + c) * 4;
                        for (int e = 0; e < 4; e++) d[e] = (unsigned char)((p00[e] * (1 - au) + p10[e] * au) * (1 - av) + (p01[e] * (1 - au) + p11[e] * au) * av + 0.5); } }
                if (!F->tex || F->tres != W_) { if (F->tex) SDL_DestroyTexture(F->tex); F->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W_, W_); F->tres = W_;
                    if (F->tex) { SDL_SetTextureBlendMode(F->tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(F->tex, SDL_ScaleModeLinear); } }
                if (F->tex) { SDL_UpdateTexture(F->tex, NULL, AP, W_ * 4); MIP_DIRTY(F->tex); FLC[0] += (long)W_ * W_ * 4; } F->tkey = tkey; }
            if (!F->tex) continue;
            if (!F->rb || F->key != key) {
                int nv = 0;
                for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) {
                    int k = z * T->cnx + x; TerChunk *C = &T->ch[k];
                    int ia = x * TER_CH, ja = z * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
                    if (gNear > 0 && (!C->gf || C->gfver != C->ver || C->gfgen != T->gver)) { C->gf = jb_realloc(C->gf, (size_t)(cw + 1) * (chh + 1) * 4); ter_grass_far(T, x, z, C->gf); C->gfver = C->ver; C->gfgen = T->gver; }
                    int nsE[4]; for (int side = 0; side < 4; side++) { int nx_ = x + (side == 0 ? -1 : side == 1 ? 1 : 0), nz_ = z + (side == 2 ? -1 : side == 3 ? 1 : 0);
                        nsE[side] = nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz ? 0 : (LOD[nz_ * T->cnx + nx_] ? LOD[nz_ * T->cnx + nx_] : LOD[k]); }
                    nv += terMesh(T, C, ia, ja, cw, chh, LOD[k], nsE, sr, gNear, RG, FBV + nv, (float)(x - bx * FB_N) / FB_N, (float)(z - bz * FB_N) / FB_N, 1.0f / FB_N);
                }
                F->rb = rtUp(F->rb, FBV, nv); F->rbn = nv; F->key = key;
            }
            for (int z = bz * FB_N; z < bz * FB_N + FB_N && z < T->cnz; z++) for (int x = bx * FB_N; x < bx * FB_N + FB_N && x < T->cnx; x++) { int k = z * T->cnx + x; MRG[k] = 1; T->ch[k].seen = (int)TER_FRAME;
                int ia = x * TER_CH, ja = z * TER_CH; TerChunk *C = &T->ch[k];
                for (int q = 0; q < 8; q++) { double wq[3] = {T->lo[0] + (ia + (q & 1 ? TER_CH : 0)) * T->dx, T->lo[1] + (q & 2 ? C->ymax : C->ymin), T->lo[2] + (ja + (q & 4 ? TER_CH : 0)) * T->dz};
                    double d[3] = {wq[0] - C3E[0], wq[1] - C3E[1], wq[2] - C3E[2]}, zf = dot3(d, C3F); if (zf > RZMAX) RZMAX = zf; { static double b0_[3]; if (q == 0) memcpy(b0_, wq, sizeof b0_); else if (q == 7) rzBox(b0_, wq); } } }
            if (F->rb && F->rbn) {
                if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
                RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = F->rb; R->n = F->rbn; R->t = F->tex; R->gn = (float)gNear; R->col[0] = R->col[1] = R->col[2] = R->col[3] = 1; R3_FB++;
            }
            #undef FKH
        }
        for (int q = 0; q < T->nfb; q++) { FarB *F = &((FarB *)T->fb)[q]; if ((F->rb || F->tex) && TER_FRAME - F->seen > 3000) { if (F->rb) rtDel(F->rb); if (F->tex) SDL_DestroyTexture(F->tex); memset(F, 0, sizeof *F); } }
      } }
    for (int cz = 0; cz < T->cnz; cz++) for (int cx = 0; cx < T->cnx; cx++) {   /* 2: 넣기 */
        int k = cz * T->cnx + cx, step = LOD[k]; if (!step || MRG[k]) continue; TerChunk *C = &T->ch[k];
        int ia = cx * TER_CH, ja = cz * TER_CH, cw = T->nx - 1 - ia, chh = T->nz - 1 - ja; if (cw > TER_CH) cw = TER_CH; if (chh > TER_CH) chh = TER_CH;
        int I[TER_CH + 2], J[TER_CH + 2], ni = 0, nj = 0;
        for (int i = 0; i < cw; i += step) I[ni++] = i; I[ni++] = cw;
        for (int j = 0; j < chh; j += step) J[nj++] = j; J[nj++] = chh;
        SDL_Texture *tex = NULL;
        if (textured) {
            double ccx = T->lo[0] + (ia + cw / 2.0) * T->dx, ccz = T->lo[2] + (ja + chh / 2.0) * T->dz, ccy = T->lo[1] + (C->ymin + C->ymax) / 2;
            double dd = sqrt((ccx - C3E[0]) * (ccx - C3E[0]) + (ccy - C3E[1]) * (ccy - C3E[1]) + (ccz - C3E[2]) * (ccz - C3E[2]));
            double want = fmax(cw * T->dx, chh * T->dz) * C3f / fmax(dd, 1e-3) * (GLON ? 0.8 : 0.6); int res = 16, rmax = GLON ? 2048 : 1024; while (res < rmax && res < want) res *= 2;   /* 가까운 조각은 크게 (구조물 옆 땅도 흐리지 않게) */
            if (OJE_EXR > 0 && dd - 0.75 * fmax(cw * T->dx, chh * T->dz) > OJE_EXR && res > 128) res = 128;   /* (0.10.1) 안개 속 (setExRender 너머) 조각은 128 까지만 — 다음 군계를 미리 크게 굽느라 (HTML 은 그리는 스레드에서) 느려지던 것 */
            { double q0 = perf_now(); tex = terTex(T, C, cx, cz, res); TT[2] += perf_now() - q0; }
        }
        double tr = tex && C->bres > 1 ? C->bres : 2;
        if (gNear > 0 && (!C->gf || C->gfver != C->ver || C->gfgen != T->gver)) { C->gf = jb_realloc(C->gf, (size_t)(cw + 1) * (chh + 1) * 4); { double sk0 = perf_now(); ter_grass_far(T, cx, cz, C->gf); SPK[2] += perf_now() - sk0; SPKN[2]++; } C->gfver = C->ver; C->gfgen = T->gver; }
        int hcR = T->hole && T->hch && T->hch[k];
        if (rtOn) {   /* (0.10.1) 붙박이: 걸음 · 이웃 걸음 (치마) · 데이터 · 풀 · 텍스쳐 해상도 · 햇빛이 같으면 GPU 버퍼 그대로 */
            int nsE[4]; unsigned key = 2166136261u;
            #define RKH(x) key = (key ^ (unsigned)(x)) * 16777619u
            for (int side = 0; side < 4; side++) { int nx_ = cx + (side == 0 ? -1 : side == 1 ? 1 : 0), nz_ = cz + (side == 2 ? -1 : side == 3 ? 1 : 0);
                nsE[side] = nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz ? 0 : (LOD[nz_ * T->cnx + nx_] ? LOD[nz_ * T->cnx + nx_] : step); RKH(nsE[side]); }
            RKH(step); RKH(C->ver); RKH(gNear > 0 ? C->gfgen + 1 : 0); RKH((int)tr); RKH(tex != NULL); RKH(hcR ? T->hch[k] : 0);
            { float lf[4] = {(float)CAM3.light[0], (float)CAM3.light[1], (float)CAM3.light[2], (float)CAM3.amb}; for (int q = 0; q < 4; q++) { unsigned u; memcpy(&u, &lf[q], 4); RKH(u); } }
            #undef RKH
            C->seen = (int)TER_FRAME;
            if (!C->rb || C->rbk != key) { double q0 = perf_now();
                int nv = terMesh(T, C, ia, ja, cw, chh, step, nsE, tr, gNear, RG, RB, 0, 0, 1);
                C->rb = rtUp(C->rb, RB, nv); C->rbn = nv; C->rbk = key; TT[3] += perf_now() - q0;
            }
            if (C->rb && C->rbn) {
                double fk = 1; if (C->otex && tex) { fk = (perf_now() - C->fade0) / TER_FADE; if (fk >= 1 || fk < 0) { texPut((SDL_Texture *)C->otex); C->otex = NULL; fk = 1; } }
                if (C->otex && tex) {   /* 옛 그림을 먼저 (불투명) → 새 그림을 fk 만큼 겹쳐 (깊이 같음 · LEQUAL) */
                    if (nRIT + 2 > capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
                    RItem *O = &RIT[nRIT++]; memset(O, 0, sizeof *O); O->buf = C->rb; O->n = C->rbn; O->t = (SDL_Texture *)C->otex; O->gn = (float)gNear; O->col[0] = O->col[1] = O->col[2] = O->col[3] = 1;
                }
                if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
                RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = C->rb; R->n = C->rbn; R->t = tex; R->gn = (float)gNear;
                if (tex) { R->col[0] = R->col[1] = R->col[2] = 1; } else { R->col[0] = r0 / 255.0f; R->col[1] = g0 / 255.0f; R->col[2] = b0 / 255.0f; } R->col[3] = (float)fmax(0.004, fmin(1, fk));
                for (int q = 0; q < 8; q++) { double wq[3] = {T->lo[0] + (ia + (q & 1 ? cw : 0)) * T->dx, T->lo[1] + (q & 2 ? C->ymax : C->ymin), T->lo[2] + (ja + (q & 4 ? chh : 0)) * T->dz};
                    double d[3] = {wq[0] - C3E[0], wq[1] - C3E[1], wq[2] - C3E[2]}, zf = dot3(d, C3F); if (zf > RZMAX) RZMAX = zf; { static double b0_[3]; if (q == 0) memcpy(b0_, wq, sizeof b0_); else if (q == 7) rzBox(b0_, wq); } }
            }
            if (hcR) {   /* (0.10.1) 동굴 입구 칸만 매 프레임 잘라 보냄 (나머지 땅은 GPU 에 그대로 · 예전엔 조각 전체를 매 프레임 CPU 로) */
                T3_GRS = gNear > 0; T3_SM = 1; T3_GLA[0] = T3_GLA[1] = T3_GLA[2] = 0;
                SDL_Color colH = textured && tex ? (SDL_Color){255, 255, 255, (Uint8)al} : (SDL_Color){(Uint8)r0, (Uint8)g0, (Uint8)b0, (Uint8)al};
                for (int b = 0; b + 1 < nj; b++) for (int a = 0; a + 1 < ni; a++) { int hit = 0;
                    for (int jj = ja + J[b]; jj < ja + J[b + 1] && !hit; jj++) for (int ii = ia + I[a]; ii < ia + I[a + 1] && !hit; ii++) hit = T->hole[(size_t)jj * (T->nx - 1) + ii];
                    if (hit) terHoleBlock(T, ia, ja, cw, chh, tr, ia + I[a], ja + J[b], ia + I[a + 1], ja + J[b + 1], colH, tex, nLO, LO); }
                T3_SM = 0; T3_GRS = 0;   /* (0.10.1 · 사용자: 「물 깜빡임 심함」) 끄지 않고 넘어가면 뒤에 그리는 반투명 물 면 · 판이 쓰레기 풀색을 섞어 물이 갑자기 초록이 됨 */
            }
            continue;
        }
        for (int b = 0; b < nj; b++) for (int a = 0; a < ni; a++) {   /* 꼭짓점 (카메라 공간 · UV · 빛) */
            int i = ia + I[a], j = ja + J[b]; size_t q = (size_t)j * T->nx + i; CV *v = &VB[b * ni + a]; double *w = WP[b * ni + a];
            w[0] = T->lo[0] + i * T->dx; w[1] = T->lo[1] + T->h[q]; w[2] = T->lo[2] + j * T->dz;
            double d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]}; v->c[0] = dot3(d, C3R); v->c[1] = dot3(d, C3U); v->c[2] = dot3(d, C3F);
            v->u = (0.5 + (double)I[a] / cw * (tr - 1)) / tr; v->v = (0.5 + (double)J[b] / chh * (tr - 1)) / tr;   /* 반 텍셀 안쪽 (0 · 1 딱 끝은 소프트웨어 그리기에서 비어 보임) */
            double nn[3] = {T->n[q][0], T->n[q][1], T->n[q][2]}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)), l3[3] = {li, li, li};
            for (int L = 0; L < nLO; L++) {
                Obj *lo = LO[L]; double e[3] = {lo->pos[0] - w[0], lo->pos[1] - w[1], lo->m3->z - w[2]}, ee = dot3(e, e), el = sqrt(ee);
                double f = el < 1e-9 ? 1 : fmax(0, dot3(nn, e) / el); f *= lo->m3->lightK / (1 + ee / 16); for (int qq = 0; qq < 3; qq++) l3[qq] += f * lo->m3->lightC[qq];
            }
            if (nOLV) { float tv[OPX_MAX]; if (OPX_RT) opxTerVis(T, q, w, nn, tv); opxAdd(w, nn, OPX_RT ? tv : NULL, l3); }
            for (int qq = 0; qq < 3; qq++) v->l[qq] = (float)l3[qq];
            v->g[3] = 0;
            if (gNear > 0) {   /* (0.10.1) 먼 풀밭: 풀이 일정 이상 덮인 땅은 풀잎 거리의 0.45 → 0.95 배 사이에서 풀색으로 (풀이 성겨져도 풀밭으로 보임) */
                const unsigned char *g4 = C->gf + ((size_t)J[b] * (cw + 1) + I[a]) * 4;
                if (g4[3]) { double dv = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), t = (dv - 0.45 * gNear) / (0.5 * gNear); if (t > 0) { if (t > 1) t = 1; t = t * t * (3 - 2 * t);
                    for (int e = 0; e < 3; e++) v->g[e] = g4[e]; v->g[3] = (float)(t * g4[3] / 255.0); } }   /* 풀잎이 사라지기 전에 땅이 풀색이 됨 */
            }
        }
        T3_GRS = gNear > 0;
        SDL_Color col = textured && tex ? (SDL_Color){255, 255, 255, (Uint8)al} : (SDL_Color){(Uint8)r0, (Uint8)g0, (Uint8)b0, (Uint8)al};
        T3_SM = 1; T3_GLA[0] = T3_GLA[1] = T3_GLA[2] = 0;
        #define TER_TRI(p, q_, r_) do { const double *A_ = WP[p], *B_ = WP[q_], *C_ = WP[r_]; double e1[3] = {B_[0] - A_[0], B_[1] - A_[1], B_[2] - A_[2]}, e2[3] = {C_[0] - A_[0], C_[1] - A_[1], C_[2] - A_[2]}, nn[3], toE[3] = {C3E[0] - A_[0], C3E[1] - A_[1], C3E[2] - A_[2]}; \
            cross3(e1, e2, nn); if (dot3(nn, toE) > 0) { T3_YMAX = (float)fmax(A_[1], fmax(B_[1], C_[1])); triEmit(VB[p], VB[q_], VB[r_], col, tex, NULL); } } while (0)
        int hc = T->hole && T->hch && T->hch[k];   /* (0.10.1) 동굴 입구 칸은 그리지 않음 (동굴 메쉬가 땅 겉을 대신) */
        for (int b = 0; b + 1 < nj; b++) for (int a = 0; a + 1 < ni; a++) {
            int v00 = b * ni + a, v10 = v00 + 1, v01 = v00 + ni, v11 = v01 + 1;
            if (hc) { int hit = 0; for (int jj = ja + J[b]; jj < ja + J[b + 1] && !hit; jj++) for (int ii = ia + I[a]; ii < ia + I[a + 1] && !hit; ii++) hit = T->hole[(size_t)jj * (T->nx - 1) + ii];
                if (hit) { terHoleBlock(T, ia, ja, cw, chh, tr, ia + I[a], ja + J[b], ia + I[a + 1], ja + J[b + 1], col, tex, nLO, LO); continue; } }
            TER_TRI(v00, v01, v10); TER_TRI(v10, v01, v11);
        }
        /* 치마: 이웃 조각의 걸음이 다르면 (틈) 그 가장자리 아래로 — 깊이 = 두 조각이 가장자리에서 진짜 높이와 다른 만큼의 합 */
        for (int side = 0; side < 4; side++) {
            int nx_ = cx + (side == 0 ? -1 : side == 1 ? 1 : 0), nz_ = cz + (side == 2 ? -1 : side == 3 ? 1 : 0);
            if (nx_ < 0 || nz_ < 0 || nx_ >= T->cnx || nz_ >= T->cnz) continue;
            int ns = LOD[nz_ * T->cnx + nx_]; if (!ns) continue;   /* 걸음이 같아도 (조각마다 텍스쳐가 달라 따로 그리면 소프트웨어 그리기에서 점 틈이 생김) 얕게 */
            int alongX = side >= 2, fixed = side == 0 ? ia : side == 1 ? ia + cw : side == 2 ? ja : ja + chh, a0 = alongX ? ia : ja, a1 = alongX ? ia + cw : ja + chh;
            double sk = terEdgeDev(T, fixed, a0, a1, step, alongX) + terEdgeDev(T, fixed, a0, a1, ns, alongX) + 0.002 * (1 + T->ext[1]);
            int cnt = alongX ? ni : nj; double out[3] = {side == 0 ? -1 : side == 1 ? 1 : 0, 0, side == 2 ? -1 : side == 3 ? 1 : 0};
            for (int e = 0; e + 1 < cnt; e++) {
                int p0 = alongX ? (side == 2 ? 0 : (nj - 1) * ni) + e : e * ni + (side == 0 ? 0 : ni - 1), p1 = alongX ? p0 + 1 : p0 + ni;
                CV t0 = VB[p0], t1 = VB[p1], b0 = t0, b1 = t1;
                double w0[3] = {WP[p0][0], WP[p0][1] - sk, WP[p0][2]}, w1[3] = {WP[p1][0], WP[p1][1] - sk, WP[p1][2]};
                { double d[3] = {w0[0] - C3E[0], w0[1] - C3E[1], w0[2] - C3E[2]}; b0.c[0] = dot3(d, C3R); b0.c[1] = dot3(d, C3U); b0.c[2] = dot3(d, C3F); }
                { double d[3] = {w1[0] - C3E[0], w1[1] - C3E[1], w1[2] - C3E[2]}; b1.c[0] = dot3(d, C3R); b1.c[1] = dot3(d, C3U); b1.c[2] = dot3(d, C3F); }
                double e1[3] = {WP[p1][0] - WP[p0][0], WP[p1][1] - WP[p0][1], WP[p1][2] - WP[p0][2]}, e2[3] = {0, -sk, 0}, nn[3]; cross3(e1, e2, nn);
                int flip = dot3(nn, out) < 0; double toE[3] = {C3E[0] - WP[p0][0], C3E[1] - WP[p0][1], C3E[2] - WP[p0][2]};
                if (dot3(out, toE) <= 0) continue;   /* 치마는 바깥쪽에서만 보임 */
                T3_YMAX = (float)fmax(WP[p0][1], WP[p1][1]);
                if (!flip) { triEmit(t0, b0, t1, col, tex, NULL); triEmit(t1, b0, b1, col, tex, NULL); }
                else { triEmit(t0, t1, b0, col, tex, NULL); triEmit(t1, b1, b0, col, tex, NULL); }
            }
        }
        #undef TER_TRI
        T3_SM = 0; T3_GRS = 0;
    }
    for (int k = 0; k < NC; k++) { TerChunk *C = &T->ch[k]; long lu = C->nearF > C->seen ? C->nearF : C->seen; if (C->tex && TER_FRAME - lu > 300) { texPut((SDL_Texture *)C->tex); C->tex = NULL; } if (C->npx && TER_FRAME - lu > 30) terStageDrop(C); if (C->otex && (TER_FRAME - C->seen > 2 || perf_now() - C->fade0 > TER_FADE)) { texPut((SDL_Texture *)C->otex); C->otex = NULL; } if (C->rb && TER_FRAME - lu > 300) { rtDel(C->rb); C->rb = 0; } if (C->grk && TER_FRAME - lu > 300) { for (int g = 0; g < 8; g++) { if (C->grb[g]) rtDel(C->grb[g]); C->grb[g] = 0; C->grn[g] = 0; } C->grk = 0; } if (C->gr && TER_FRAME - lu > 600) { free(C->gr); C->gr = NULL; C->ngr = 0; } }   /* (0.10.1) 풀 포기 자료도 오래 안 보이면 놓음 (다시 오면 같은 씨앗으로 다시 만듦) */   /* 오래 안 보인 조각 텍스쳐는 놓음 */
    T3_GROUND = -1; T3_FR = 0;
    for (int q = 0; q < nFBX; q++) LOD[FBX[q]] = 0;
    { double q0 = perf_now(); terGrass(T, LOD, al); TT[4] += perf_now() - q0; }
}
static int terHides(const double *P, double R) {   /* 기본 그리기: 모델 (가운데 P · 반지름 R) 의 꼭대기까지 눈에서 보이는 선을 지형이 막으면 1 */
    double top[3] = {P[0], P[1] + R, P[2]};
    for (int t = 0; t < nTERS; t++) { Terra *T = TERS[t]; if (!T->o || T->o->dead || T->o->off) continue; if (ter_occluded(T, C3E, top)) return 1; }
    return 0;
}
static int CAVE_CAM;   /* (0.10.1) 눈이 동굴 (파낸 공기) 안 */
static int caveVis(Model3 *md) {   /* 동굴 조각이 눈에서 보이는지 — 고른 점 (공기 쪽) 중 하나라도 바위에 막히지 않으면 보임 · 밖에서는 하늘빛이 닿는 조각만 · 눈이 0.25 넘게 움직이거나 동굴이 바뀌면 다시 잼 */
    double d[3] = {C3E[0] - md->cvEye[0], C3E[1] - md->cvEye[1], C3E[2] - md->cvEye[2]};
    /* (0.10.1) 멀리서는 덜 자주 잼: 다시 재는 거리 = max(0.25, 조각까지 거리 × 3 %) · 동굴 밖에서 150 넘게 떨어진 조각 = 입구 조각만 보임 (광선 없이)
     *   멀리 있는 동굴 (기차 예제의 터널) 이 매 프레임 조각마다 수 km 광선을 쏘던 것 */
    double cc[3] = {0, 0, 0}; for (int k = 0; k < md->ncvs; k++) for (int q = 0; q < 3; q++) cc[q] += md->cvs[k][q] / md->ncvs; for (int q = 0; q < 3; q++) cc[q] -= C3E[q]; double dd = md->ncvs ? sqrt(dot3(cc, cc)) : 0, tol = fmax(0.25, dd * 0.03);
    if (md->cvVer == CAVE_VER && md->cvCam == CAVE_CAM && d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < tol * tol) return md->cvVis;   /* (0.10.1) 눈이 동굴 안팎을 오가면 다시 잼 — 밖에서 잰 「입구 보임」 을 터널 안에서 그대로 써 지형이 한 프레임씩 번쩍이던 것 */
    if (md->ncvs && !CAVE_CAM && dd > 150) { md->cvVis = md->cvsky > 0.5f; md->cvVer = CAVE_VER; md->cvCam = CAVE_CAM; memcpy(md->cvEye, C3E, sizeof md->cvEye); return md->cvVis; }
    int vis = 0;
    if (md->ncvs) {   /* 눈이 조각 가까이 (고른 점 상자 + 상자 크기의 절반) 면 언제나 보임 — 큰 방에서 고른 점이 모두 기둥 · 벽 뒤에 있어 바로 앞 조각이 빠지던 것 */
        double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300}, sp = 0;
        for (int k = 0; k < md->ncvs; k++) for (int a = 0; a < 3; a++) { lo[a] = fmin(lo[a], md->cvs[k][a]); hi[a] = fmax(hi[a], md->cvs[k][a]); }
        for (int a = 0; a < 3; a++) sp = fmax(sp, hi[a] - lo[a]);
        vis = 1; for (int a = 0; a < 3; a++) if (C3E[a] < lo[a] - sp * 0.5 - 1 || C3E[a] > hi[a] + sp * 0.5 + 1) vis = 0; }
    for (int k = 0; k < md->ncvs && !vis; k++) { double p[3] = {md->cvs[k][0], md->cvs[k][1], md->cvs[k][2]}; vis = !cave_blocked(C3E, p); }
    md->cvVis = vis; md->cvVer = CAVE_VER; md->cvCam = CAVE_CAM; memcpy(md->cvEye, C3E, sizeof md->cvEye); return vis;
}

/* ---- (0.10.1) 붙박이 모델 (GL · Sodium 식 2 단계): 모델 (부분) 꼭짓점은 모델 공간으로 GPU 에 한 번 · 매 프레임은 자리 · 회전 · 크기 · 색만 넘김
 *   CPU 가 나무 꼭짓점을 매 프레임 돌리고 · 투영하고 · 삼각형마다 빛을 재던 것을 없앰 — 빛 (해 · 둘레) · 부드러운 음영 · 안개 · 물 흐림은 셰이더가 같은 식으로
 *   원래 길: 빛 오브젝트 · optix 빛 · 반투명 · 소프트바디 · 동굴 조각 · 바닥 판 · 수면 · setBlob · 그리기 범위 (setRenderMode) · JDH_NORETAIN=1 */
typedef struct { const Model3 *md; long fr; unsigned key; int np, thin; unsigned *buf; int *n; unsigned long long fp; int stab; int cv; } MCe;   /* fp = 배열 자리 · 개수 지문 · stab = 내용이 안 바뀐 프레임 수 */
enum { MCN = 4096 }; static MCe MC[MCN];
typedef struct { Obj *o; const Model3 *md; } RHOe; static RHOe *RHO; static int capRHO; static long RT_NM;
/* (0.10.1) 64 비트 낱말 단위 (바이트마다 하던 것보다 약 8 배 빠름) */
static unsigned long long mcMix(unsigned long long k, const void *p, size_t L) {
    const unsigned char *b = (const unsigned char *)p; size_t i = 0;
    for (; i + 8 <= L; i += 8) { unsigned long long w; memcpy(&w, b + i, 8); k = (k ^ w) * 0x100000001b3ULL; k ^= k >> 29; }
    for (; i < L; i++) k = (k ^ b[i]) * 0x100000001b3ULL;
    return k; }
static unsigned mcHash(const Model3 *md) {
    unsigned long long k = 1469598103934665603ULL; k = mcMix(k, md->v, sizeof(double) * 3 * (size_t)md->nv);
    for (int p = 0; p < md->np; p++) { const Part3 *pt = &md->p[p]; k = (k ^ (unsigned)pt->ntri) * 0x100000001b3ULL;
        k = mcMix(k, pt->t, sizeof(int) * 3 * (size_t)pt->ntri);
        if (pt->uv) k = mcMix(k, pt->uv, sizeof(float) * 6 * (size_t)pt->ntri); else k = (k ^ 7u) * 0x100000001b3ULL;
        if (pt->nrm) k = mcMix(k, pt->nrm, sizeof(float) * 9 * (size_t)pt->ntri); else k = (k ^ 11u) * 0x100000001b3ULL; }
    return (unsigned)(k ^ (k >> 32)) | 1;
}
/* 배열 자리 · 개수만 보는 값싼 지문 (다시 만든 모델 · 늘어난 배열은 바로 알아챔) */
static unsigned long long mcFp(const Model3 *md) {
    unsigned long long k = 1469598103934665603ULL; uintptr_t a[3] = {(uintptr_t)md->v, (uintptr_t)md->nv, (uintptr_t)md->np}; k = mcMix(k, a, sizeof a);
    for (int p = 0; p < md->np; p++) { const Part3 *pt = &md->p[p]; uintptr_t b[4] = {(uintptr_t)pt->t, (uintptr_t)pt->ntri, (uintptr_t)pt->uv, (uintptr_t)pt->nrm}; k = mcMix(k, b, sizeof b); }
    return k; }
static Uint8 nb8(double x) { int v = (int)floor((x * 0.5 + 0.5) * 255 + 0.5); return (Uint8)(v < 0 ? 0 : v > 255 ? 255 : v); }
static MCe *mcGet(const Model3 *md) {
    size_t h = ((uintptr_t)md >> 4) * 2654435761u; MCe *e = NULL;
    for (int q = 0; q < MCN; q++) { MCe *c = &MC[(h + q) & (MCN - 1)]; if (c->md == md || !c->md) { e = c; break; } }
    if (!e) return NULL;
    if (!e->md) { e->md = md; e->fr = -1; e->key = 0; e->fp = 0; e->stab = 0; e->cv = -1; }
    if (e->fr == TER_FRAME) return e;
    e->fr = TER_FRAME;
    /* (0.10.1) 내용 지문은 처음 120 프레임 동안 매 프레임 · 그 뒤로 안 바뀐 모델은 8 프레임마다 (모델마다 엇갈려) — 숲 · 동굴 조각을 매 프레임 통째로 읽던 CPU 를 줄임 (자리 · 개수 지문은 매 프레임) */
    { unsigned long long fp = mcFp(md); if (fp == e->fp && e->key && e->np == md->np && e->stab >= 120 && ((TER_FRAME + (long)(h >> 3)) & 7)) return e;
      if (md->cave && fp == e->fp && e->key && e->np == md->np && e->cv == CAVE_VER) return e;   /* (0.10.1) 동굴 조각은 동굴을 팔 때 (CAVE_VER) 만 바뀜 — 내용 지문을 다시 읽지 않음 */
      e->fp = fp; e->cv = md->cave ? CAVE_VER : -1; }
    unsigned k = mcHash(md); if (k == e->key && e->np == md->np) { if (e->stab < 1000000) e->stab++; return e; } e->stab = 0;
    if (e->np != md->np) { for (int p = 0; p < e->np; p++) rtDel(e->buf[p]); free(e->buf); free(e->n); e->np = md->np; e->buf = jb_calloc(sizeof(unsigned) * (md->np ? md->np : 1)); e->n = jb_calloc(sizeof(int) * (md->np ? md->np : 1)); }
    e->key = k;
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}; for (int v = 0; v < md->nv; v++) for (int a = 0; a < 3; a++) { lo[a] = fmin(lo[a], md->v[v][a]); hi[a] = fmax(hi[a], md->v[v][a]); }
    double ex[3]; for (int a = 0; a < 3; a++) ex[a] = md->nv ? hi[a] - lo[a] : 0;
    double mn = fmin(ex[0], fmin(ex[1], ex[2])), mx = fmax(ex[0], fmax(ex[1], ex[2])); e->thin = !(mn > 0.05 * mx && mn > 1e-6);   /* 얇은 것 (판) 은 바닥 판이 될 수 있어 원래 길 */
    static RV *B; static int cap;
    for (int p = 0; p < md->np; p++) { const Part3 *pt = &md->p[p]; int n = pt->ntri * 3; if (n > cap) { cap = n + 1024; B = jb_realloc(B, sizeof(RV) * cap); }
        for (int ti = 0; ti < pt->ntri; ti++) { const int *ix = pt->t[ti]; const double *a = md->v[ix[0]], *b = md->v[ix[1]], *c = md->v[ix[2]];
            double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, nn[3]; cross3(e1, e2, nn); double L = sqrt(dot3(nn, nn)); if (L > 1e-300) for (int q = 0; q < 3; q++) nn[q] /= L;
            const float *uv = pt->uv ? pt->uv[ti] : NULL; double ku = 0, kv = 0; if (uv) { ku = floor(fmin(uv[0], fmin(uv[2], uv[4])) + 1e-6); kv = floor(fmin(uv[1], fmin(uv[3], uv[5])) + 1e-6); }
            for (int q = 0; q < 3; q++) { RV *o = &B[ti * 3 + q]; const double *v = md->v[ix[q]]; o->x = (float)v[0]; o->y = (float)v[1]; o->z = (float)v[2];
                o->l[0] = nb8(nn[0]); o->l[1] = nb8(nn[1]); o->l[2] = nb8(nn[2]); o->l[3] = 255;
                o->u = uv ? (float)fmax(0, fmin(1, uv[q * 2] - ku)) : 0; o->v = uv ? (float)fmax(0, fmin(1, uv[q * 2 + 1] - kv)) : 0;
                if (pt->nrm) { const float *N = pt->nrm[ti] + q * 3; double l2 = sqrt((double)N[0] * N[0] + (double)N[1] * N[1] + (double)N[2] * N[2]); if (l2 < 1e-12) l2 = 1; o->g[0] = nb8(N[0] / l2); o->g[1] = nb8(N[1] / l2); o->g[2] = nb8(N[2] / l2); }
                else { o->g[0] = o->l[0]; o->g[1] = o->l[1]; o->g[2] = o->l[2]; } o->g[3] = 255; } }
        if (n) e->buf[p] = rtUp(e->buf[p], B, n); e->n[p] = n; }
    return e;
}
static void rtXf(const M3 *m, double *Mm) {   /* 크기 → Z → X → Y 회전 (render3dIn 과 같은 차례) 의 회전 행렬 (열 = 축의 상) */
    double cx = cos(m->rot[0] * D2R), sx = sin(m->rot[0] * D2R), cy = cos(m->rot[1] * D2R), sy = sin(m->rot[1] * D2R), cz = cos(m->rot[2] * D2R), sz = sin(m->rot[2] * D2R);
    for (int k = 0; k < 3; k++) { double x = k == 0, y = k == 1, z = k == 2, t;
        t = x * cz - y * sz; y = x * sz + y * cz; x = t; t = y * cx - z * sx; z = y * sx + z * cx; y = t; t = x * cy + z * sy; z = -x * sy + z * cy; x = t;
        Mm[k * 3] = x; Mm[k * 3 + 1] = y; Mm[k * 3 + 2] = z; }
}
/* (0.10.1) 모델 면 오브젝트 찾기 — 이름표 (해시) 대신 오브젝트 목록이 그대로인 동안 주소를 기억해 둠 (그리는 모델마다 면 수만큼 매 프레임 찾던 것) */
static Obj *faceObj(M3 *m, int pi) {
    unsigned g = gfx_obj_gen();
    if (!m->fco || m->fcg != g) { m->fco = jb_realloc(m->fco, sizeof(Obj *) * (m->nf ? m->nf : 1)); for (int k = 0; k < m->nf; k++) m->fco[k] = gfx_obj(m->fids[k]); m->fcg = g; }
    return m->fco[pi];
}
/* (0.10.2) opx.setObjMetal: 금속 = 주변을 비춤 (반사 방향이 위면 하늘 · 아래면 어두운 땅) × 금속 색 + 해 반짝임 — base (0 ~ 255 빛 받은 색) 와 반사율로 섞음 */
/* (0.10.2) 사실적 투명 반사 uniform: 카메라 공간 위 · 해 방향 · 하늘 · 땅 색 (0 ~ 1) — 기본 그리기 · GL · WebGL 같은 값 */
static void rtReflU(float *o) {
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}; norm3(L); o[0] = (float)C3R[1]; o[1] = (float)C3U[1]; o[2] = (float)C3F[1];
    o[3] = (float)dot3(L, C3R); o[4] = (float)dot3(L, C3U); o[5] = (float)dot3(L, C3F);
    int br, bgg, bb; hexRGB(bgNow, &br, &bgg, &bb); float B3[3] = {(float)br, (float)bgg, (float)bb};
    for (int c = 0; c < 3; c++) { o[6 + c] = fminf(1, (B3[c] * 0.4f + 175) / 255); o[9 + c] = (B3[c] * 0.5f + 62) / 255; }   /* (0.10.2 · 사용자: 「사실적인 유체는 겉면 반사로 테두리가 보여야」) 어두운 배경에서도 밝은 하늘빛을 비춤 */
}
/* (0.10.2 · 「위에 조명 두고 반사 확인」) 사실적 투명 겉면에 비치는 optix 빛: 가까운 8 개 · [수, (카메라 공간 자리 3 · 색 × 세기 3 · 닿는 거리² · 0) × 8] */
static int rtLightsU(float *o) {
    int n = 0;
    for (int i = 0; i < nOPX && n < 8; i++) { const OpxL *L = &OPX[i]; double d[3] = {L->p[0] - C3E[0], L->p[1] - C3E[1], L->p[2] - C3E[2]}; float *q = o + 1 + n * 8;
        q[0] = (float)dot3(d, C3R); q[1] = (float)dot3(d, C3U); q[2] = (float)dot3(d, C3F); for (int c = 0; c < 3; c++) q[3 + c] = (float)(L->c[c] * L->s); double r = 24 * sqrt(L->s); q[6] = (float)(r * r); q[7] = 0; n++; }
    o[0] = (float)n; return n;
}
static void metalCol(const M3 *m, const double *P, const double *n, const double *base, double *out) {
    double v[3] = {P[0] - C3E[0], P[1] - C3E[1], P[2] - C3E[2]}; norm3(v); double d = dot3(v, n), r[3] = {v[0] - 2 * d * n[0], v[1] - 2 * d * n[1], v[2] - 2 * d * n[2]};
    int br, bgg, bb; hexRGB(bgNow, &br, &bgg, &bb); double sky[3] = {br * 0.4 + 175, bgg * 0.4 + 175, bb * 0.4 + 175}, gr[3] = {br * 0.5 + 62, bgg * 0.5 + 62, bb * 0.5 + 62};   /* (0.10.2) 사실적 투명 반사와 같은 밝은 하늘빛 */
    double t = fmax(0, fmin(1, (r[1] + 0.6) / 1.0)); t = t * t * (3 - 2 * t);
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}; norm3(L); double sp = pow(fmax(0, dot3(r, L)), 60) * 320 + pow(fmax(0, dot3(r, L)), 8) * 40;
    double lg[3] = {0, 0, 0};   /* optix 빛이 금속에 비친 반짝임 */
    /* (0.10.2) 반사율 0.9 ~ 1 = 거울처럼 닦은 금속: 넓은 번짐을 줄이고 빛이 작고 또렷한 상으로 (1 이면 번짐 거의 없음) */
    double q = fmax(0, fmin(1, (m->metal - 0.9) / 0.1)), ex = 300 + 2700 * q, ka = 2.5 * (1 + 5 * q), kb = 0.4 * (1 - 0.9 * q);
    for (int i = 0; i < nOPX; i++) { const OpxL *L2 = &OPX[i]; double dl[3] = {L2->p[0] - P[0], L2->p[1] - P[1], L2->p[2] - P[2]}, dd = dot3(dl, dl), R2 = 576 * L2->s; if (dd > R2 || dd < 1e-10) continue;
        double s2 = dot3(r, dl) / sqrt(dd); if (s2 <= 0) continue; double kk = 1 - dd / R2, g = (pow(s2, ex) * ka + pow(s2, 24) * kb) * kk * kk / (1 + dd * 0.05) * 255;
        for (int q = 0; q < 3; q++) lg[q] += L2->c[q] * L2->s * g * 3; }
    for (int q = 0; q < 3; q++) { double env = gr[q] + (sky[q] - gr[q]) * t, refl = m->metalC[q] * (env + sp + lg[q]); out[q] = fmin(255, base[q] * (1 - m->metal) + refl * m->metal); }
}
static int rtModel(Obj *o, const Model3 *md, M3 *m, const double *s, const double *P_, int nLO, int skyOn) {
    static int noM = -1; if (noM < 0) noM = getenv("JDH_NORTM") != NULL;
    static int noC = -1; if (noC < 0) noC = getenv("JDH_NOCAVERT") != NULL;   /* (0.10.1) 동굴 조각도 GPU 에 올려 둠 (예전: 매 프레임 CPU 로 · 빛 · 하늘빛이 있으면 위 조건으로 원래 길) · JDH_NOCAVERT=1 = 예전 */
    if (noM || !rtOK() || nLO || OLVX || ((m->rtr || m->metal > 0) && OPX_SHADER) || m->blend || m->fluo > 0 || (md->cave && noC) || md->relive || OJE_RMODE || md->nv < 3) return 0;
    if (skyOn && md->sky) return 0;
    if (!s[0] || !s[1] || !s[2]) return 0;
    for (int k = 0; k < nWAT; k++) if (WMD[k] == md) return 0;
    for (int pi = 0; pi < md->np; pi++) { Obj *fo = m->vf ? m->vf[pi] : pi < m->nf ? faceObj(m, pi) : NULL; if (fo && (fo->off || fo->alpha == 0)) continue;
        int al = fo && fo->alpha >= 0 ? fo->alpha : 255; if (o->alpha >= 0) al = al * o->alpha / 255; if (al < 255) return 0; }
    MCe *e = mcGet(md); if (!e || e->thin) return 0;
    double skyO = !skyOn ? 1 : nCAVES ? cave_sky_at(P_[0], P_[1], P_[2]) : 1; if (skyO < 0.04) skyO = 0.04;
    double Mm[9]; rtXf(m, Mm); int mir = (s[0] < 0) ^ (s[1] < 0) ^ (s[2] < 0);
    for (int pi = 0; pi < md->np; pi++) {
        if (!e->n[pi] || !e->buf[pi]) continue;
        const Part3 *pt = &md->p[pi]; Obj *fo = m->vf ? m->vf[pi] : pi < m->nf ? faceObj(m, pi) : NULL; if (fo && (fo->off || fo->alpha == 0)) continue;
        const char *hex = fo && !md->own ? fo->color : pt->color[0] ? pt->color : o->color; int r, g, b; hexRGB(hex, &r, &g, &b);
        double uvm[8]; SDL_Texture *tex = md->own ? NULL : faceTex(fo, uvm); if (tex && !pt->uv) tex = NULL;
        double gk = fo && fo->m3 && fo->m3->glow > 0 ? fo->m3->glow : m->glow; const double *gc = fo && fo->m3 && fo->m3->glow > 0 ? fo->m3->glowC : m->glowC;
        if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
        RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = e->buf[pi]; R->n = e->n[pi]; R->t = tex; R->md = 1; R->mir = mir; R->smo = m->smo > 0 && pt->nrm;
        R->cut = tex && fo && fo->tex.path && !strncmp(fo->tex.path, "terra/", 6); R->df = T3_DF / 16.0f;
        R->col[0] = r / 255.0f; R->col[1] = g / 255.0f; R->col[2] = b / 255.0f; R->col[3] = 1; { static int dbg = -1; if (dbg < 0) dbg = getenv("JDH_RTDBG") != NULL; if (dbg) { R->col[0] = md->own ? 0 : 1; R->col[1] = md->lod ? 0 : 1; R->col[2] = md->own; R->t = NULL; } }
        for (int q = 0; q < 3; q++) { R->gl[q] = (float)(gk * gc[q]); R->S[q] = (float)s[q]; R->P[q] = (float)P_[q]; } for (int q = 0; q < 9; q++) R->M[q] = (float)Mm[q]; R->sky = (float)skyO;
        if (tex) { double w = uvm[6] > 0 ? uvm[6] : 1, h = uvm[7] > 0 ? uvm[7] : 1;
            if (uvm[4]) { R->uv[0] = (float)((uvm[0] + uvm[2]) / w); R->uv[1] = (float)(-uvm[2] / w); } else { R->uv[0] = (float)(uvm[0] / w); R->uv[1] = (float)(uvm[2] / w); }
            if (uvm[5]) { R->uv[2] = (float)((uvm[1] + uvm[3]) / h); R->uv[3] = (float)(-uvm[3] / h); } else { R->uv[2] = (float)(uvm[1] / h); R->uv[3] = (float)(uvm[3] / h); } }
        else { R->uv[1] = R->uv[3] = 1; }
    }
    if (md->rad <= 0) { double r = 1e-9; for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k]))); ((Model3 *)md)->rad = r; }   /* lod 모양은 아직 안 잼 → 먼 면 (far) 이 나무 위쪽을 자르던 것 */
    double d[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]}, zf = dot3(d, C3F) + md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2]))); if (zf > RZMAX) RZMAX = zf;
    { double dn = sqrt(dot3(d, d)) - md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2]))); if (dn < RZMIN) RZMIN = dn; }   /* 가까운 면 (구 표면까지 거리) */
    if (nRHO >= capRHO) { capRHO = capRHO ? capRHO * 2 : 256; RHO = jb_realloc(RHO, sizeof(RHOe) * capRHO); } RHO[nRHO].o = o; RHO[nRHO].md = md; nRHO++; RT_NM++;
    return 1;
}
/* (0.10.1 · 사용자: 「먼 나무 GPU 로 한 번에 그리기」) 먼 나무 그림 (impostor) = GPU 에 한 번 올린 판 (네모 하나) + 오브젝트마다 자리 · 크기 · 방향 · 아틀라스 칸만
 *   붙박이 모델 (md 1) 과 같은 길 → 같은 그림 (아틀라스) 끼리 인스턴스로 한 번에 그림 · 빛 = 예전 impDraw 와 같은 값 (하늘빛 자리로 맞춤) · 반투명 · 빛 오브젝트 · 기본 그리기는 예전 길 · JDH_NOIMPGPU=1 끔 */
static Model3 IMPQ;
static int impGpu(const Imp *I, const double *P, double hw, double ht, double yb, double ex, double ez, double u0, double u1, double li) {
    double M[9] = {ez, 0, -ex, 0, 1, 0, ex, 0, ez}, S[3] = {hw, ht, 1}, B[3] = {P[0], yb, P[2]};   /* 열 = 판의 x (오른쪽) · y (위) · z (눈 쪽) */
    float uv[4] = {(float)u0, (float)(u1 - u0), 0.005f, 0.99f};
    double ls = CAM3.amb + (1 - CAM3.amb) * fmax(0, ex * CAM3.light[0] + ez * CAM3.light[2]);
    return impGpuM(I, M, S, B, uv, ls, li);
}
static int impGpuM(const Imp *I, const double *M, const double *S, const double *B, const float *uv, double ls, double li) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOIMPGPU") != NULL;
    if (off || !rtOK() || OLVX || OJE_RMODE) return 0;
    if (!IMPQ.nv) {   /* 판: x −1 ~ 1 · y 0 ~ 1 · +Z 를 바라봄 (앞면 반시계) */
        static double V[4][3] = {{-1, 0, 0}, {1, 0, 0}, {1, 1, 0}, {-1, 1, 0}}; static int T[2][3] = {{0, 1, 2}, {0, 2, 3}};
        static float UV[2][6] = {{0, 1, 1, 1, 1, 0}, {0, 1, 1, 0, 0, 0}}; static Part3 PT;
        PT.ntri = 2; PT.t = T; PT.uv = UV; IMPQ.nv = 4; IMPQ.v = V; IMPQ.np = 1; IMPQ.p = &PT; IMPQ.rad = 1.5; IMPQ.own = 1; }
    static MCe *eq; static long eqF = -1; if (eqF != TER_FRAME || !eq || eq->md != &IMPQ) { eq = mcGet(&IMPQ); eqF = TER_FRAME; }   /* (0.10.1) 판 버퍼는 프레임에 한 번만 찾음 */
    MCe *e = eq; if (!e || !e->n[0] || !e->buf[0]) return 0;
    if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
    RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = e->buf[0]; R->n = e->n[0]; R->t = I->tex[0]; R->md = 1; R->cut = 1; R->df = T3_DF / 16.0f;   /* (0.10.1) 디더 섞기 (LOD · 칸 바뀜) 도 GPU 에서 */
    for (int q = 0; q < 9; q++) R->M[q] = (float)M[q];
    for (int q = 0; q < 3; q++) { R->S[q] = (float)S[q]; R->P[q] = (float)B[q]; }
    double want = fmin(1.3, li); R->sky = (float)(ls > 0.01 ? want / ls : want);   /* 셰이더가 판 법선 (눈 쪽) 으로 셈하는 빛 → 하늘빛 자리로 예전 값에 맞춤 */
    R->col[0] = R->col[1] = R->col[2] = 1; R->col[3] = 1;
    for (int q = 0; q < 4; q++) R->uv[q] = uv[q];
    double cx[3] = {B[0] + M[3] * S[1] / 2, B[1] + M[4] * S[1] / 2, B[2] + M[5] * S[1] / 2}, d[3] = {cx[0] - C3E[0], cx[1] - C3E[1], cx[2] - C3E[2]}, rr = fmax(S[0], S[1]), zf = dot3(d, C3F) + rr; if (zf > RZMAX) RZMAX = zf;
    { double dn = sqrt(dot3(d, d)) - rr; if (dn < RZMIN) RZMIN = dn; }
    return 1;
}
/* (0.10.1) 이번 프레임에 모은 먼 나무 (그림마다) → RItem uMd 4 하나씩 (인스턴스 값은 IMPI 에 이어 붙임 · glDrawRet 이 한 번 올림) */
static float *IMPI; static int nIMPI, capIMPI;
static void impFlushGpu(void) {
    nIMPI = 0;
    for (int k = 0; k < nIMP; k++) { Imp *I = &IMPS[k]; if (!I->nib) continue;
        if (!IMPQ.nv) { static double V[4][3] = {{-1, 0, 0}, {1, 0, 0}, {1, 1, 0}, {-1, 1, 0}}; static int T[2][3] = {{0, 1, 2}, {0, 2, 3}};
            static float UV[2][6] = {{0, 1, 1, 1, 1, 0}, {0, 1, 1, 0, 0, 0}}; static Part3 PT;
            PT.ntri = 2; PT.t = T; PT.uv = UV; IMPQ.nv = 4; IMPQ.v = V; IMPQ.np = 1; IMPQ.p = &PT; IMPQ.rad = 1.5; IMPQ.own = 1; }
        MCe *e = mcGet(&IMPQ); if (!e || !e->n[0] || !e->buf[0]) { I->nib = 0; continue; }
        if (capIMPI < (nIMPI + I->nib) * 6) { capIMPI = (nIMPI + I->nib) * 6 * 2 + 4096; IMPI = jb_realloc(IMPI, sizeof(float) * capIMPI); }
        memcpy(IMPI + (size_t)nIMPI * 6, I->ib, sizeof(float) * 6 * I->nib);
        if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
        RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = e->buf[0]; R->n = e->n[0]; R->t = I->tex[0]; R->md = 4; R->cut = 1;
        R->col[0] = R->col[1] = R->col[2] = R->col[3] = 1; R->io = nIMPI; R->ni = I->nib; R->im[0] = (float)I->rs; R->im[1] = (float)I->cy; R->im[2] = IMP_G;
        nIMPI += I->nib; I->nib = 0; }
}
static int rhoPick(double px, double py, const Hit3 *best, Hit3 *out) {   /* 붙박이 모델: 누른 자리의 가장 앞 앞면 삼각형 (render3dIn 과 같은 셈) */
    int got = 0; static double (*W)[3], (*Cm)[3]; static int cap;
    for (int i = 0; i < nRHO; i++) { Obj *o = RHO[i].o; const Model3 *md = RHO[i].md; M3 *m = o->m3; if (!m || m->model != md) continue;
        if (md->nv > cap) { cap = md->nv + 256; W = jb_realloc(W, sizeof(double) * 3 * cap); Cm = jb_realloc(Cm, sizeof(double) * 3 * cap); }
        double s[3] = {o->scale[0], o->scale[1], m->sz}, P_[3] = {o->pos[0], o->pos[1], m->z}, Mm[9]; rtXf(m, Mm);
        for (int k = 0; k < md->nv; k++) { double x = md->v[k][0] * s[0], y = md->v[k][1] * s[1], z = md->v[k][2] * s[2];
            for (int a = 0; a < 3; a++) W[k][a] = Mm[a] * x + Mm[3 + a] * y + Mm[6 + a] * z + P_[a];
            double dd[3] = {W[k][0] - C3E[0], W[k][1] - C3E[1], W[k][2] - C3E[2]}; Cm[k][0] = dot3(dd, C3R); Cm[k][1] = dot3(dd, C3U); Cm[k][2] = dot3(dd, C3F); }
        int mirror = (s[0] < 0) ^ (s[1] < 0) ^ (s[2] < 0);
        for (int pi = 0; pi < md->np; pi++) { const Part3 *pt = &md->p[pi]; Obj *fo = m->vf ? m->vf[pi] : pi < m->nf ? faceObj(m, pi) : NULL; if (fo && (fo->off || fo->alpha == 0)) continue;
            for (int ti = 0; ti < pt->ntri; ti++) { int ia = pt->t[ti][0], ib = pt->t[ti][1], ic = pt->t[ti][2]; if (mirror) { int q = ib; ib = ic; ic = q; }
                double e1[3] = {W[ib][0] - W[ia][0], W[ib][1] - W[ia][1], W[ib][2] - W[ia][2]}, e2[3] = {W[ic][0] - W[ia][0], W[ic][1] - W[ia][1], W[ic][2] - W[ia][2]}, nn[3], toE[3] = {C3E[0] - W[ia][0], C3E[1] - W[ia][1], C3E[2] - W[ia][2]};
                cross3(e1, e2, nn); if (dot3(nn, toE) <= 0) continue;
                if (!(Cm[ia][2] > NEAR3 && Cm[ib][2] > NEAR3 && Cm[ic][2] > NEAR3)) continue;
                int ix[3] = {ia, ib, ic}; float X[3], Y[3]; for (int q = 0; q < 3; q++) { X[q] = (float)(C3W / 2 + C3f * Cm[ix[q]][0] / Cm[ix[q]][2]); Y[q] = (float)(C3H / 2 - C3f * Cm[ix[q]][1] / Cm[ix[q]][2]); }
                double d1 = (px - X[1]) * (Y[0] - Y[1]) - (X[0] - X[1]) * (py - Y[1]), d2 = (px - X[2]) * (Y[1] - Y[2]) - (X[1] - X[2]) * (py - Y[2]), d3 = (px - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (py - Y[0]);
                if ((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0)) continue;
                float depth = (float)((Cm[ia][2] + Cm[ib][2] + Cm[ic][2]) / 3), ymax = (float)fmax(W[ia][1], fmax(W[ib][1], W[ic][1]));
                int lay = 0; if (nG3) { int n = 0; for (int k = 0; k < nG3; k++) if (ymax > G3[k] + 1e-4 * (1 + fabs(G3[k]))) n++; lay = 3 * n; }
                const Hit3 *bb = got ? out : best;
                if (!bb || lay > bb->lay || (lay == bb->lay && depth < bb->depth)) { out->face = fo; out->model = o; memcpy(out->x, X, sizeof X); memcpy(out->y, Y, sizeof Y); out->depth = depth; out->ymax = ymax; out->lay = lay; got = 1; } } } }
    return got;
}
static double CT_MS[3]; static long CT_N[4];   /* JDH_R3_STATS: 물체 고르기 · 먼 나무 그림 · 모델 (ms · 개수 · 모델 삼각형) */
static long R3_TERT, R3_OBJ, R3_OBJD; static double R3_MS[3];   /* R3_MS = 지형 · 정렬 · GL 보내기 ms */   /* JDH_R3_STATS: 지형 삼각형 · 그린 물체 · 건너뛴 물체 */
/* (0.10.1) 붙박이 물체 격자: 움직이지 않는 모델 (심은 나무 · 바위 · 선로 마디 …) 을 48 m 칸에 묶고, 칸의 둘레 구가 시야 밖 · 그리기 범위 밖이면 칸 전체를 건너뜀
 *   매 프레임 수만 개를 하나씩 시야 검사하던 것 → 칸 수백 개 · 움직인 물체는 격자에서 빼고 하나씩 (목록 · 차례가 바뀌면 다시 만듦) · JDH_NOGRID=1 이면 끔 */
#define SG_CS 48.0
typedef struct { int a, n; double c[3], r, lo[3], hi[3]; int hid; double he[3]; long hf; unsigned long hk; int chid; double che[3]; long chf; double rm; long recF; int rc, rbad, ok; float *cf; } SGc;   /* cf = 칸째 그림 나무 값 (물체마다 6 · 8 프레임마다 다시 읽음) */   /* rm = 물체 반지름 최대 · recF/rc/rbad/ok = 먼 칸 그림 나무 기억 (아래 sgImpCell) */   /* chid = 동굴 안에서 볼 때 바위에 가림 */   /* hid = 지형에 가림 (he = 그때 눈) */
static Obj **SGo; static double (*SGp)[4]; static unsigned char *SGin, *SGdyn, *SGskip; static int *SGix, SGn, SGcap, nSGC, SGbad; static SGc *SGC; static long SGbuilds;
static int *SGcell; static const Imp **SGimp; static const Model3 **SGmod; static int SGcellCap;
/* (0.10.1 · 사용자: 「최적화 더」) 붙박이 물체의 GPU 그리기 항목 기억: 텍스쳐 없는 모델 (선로 · 기둥 같은 상자) 은 rtModel 이 만든 항목을 물체마다 기억해 두고
 *   8 프레임 중 7 은 그대로 붙임 (면 찾기 · 색 풀기 · 회전 행렬 · 버퍼 찾기를 건너뜀) · 8 번째에 다시 만듦 · GPU 버퍼가 바뀌면 (RT_BGEN) 바로 다시 · JDH_NORICACHE=1 = 끔 */
typedef struct { RItem *r; int n, cap; const Model3 *md; long f; unsigned long bg; } SGRi; static SGRi *SGri; static int SGriCap;   /* 물체 → 칸 · 기억한 그림 · 모델 */
static int sgElig(const Obj *o) {
    if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->ter || o->gas || o->soft) return 0; const Model3 *md = o->m3->model; return !md->cave && md->nv >= 8;
}
static void sgBuild(DrawList *dl) {
    int n = dl->n; SGbuilds++;
    static Obj **pd; static unsigned char *pdy; static int pdn; /* 앞 격자에서 움직였던 물체는 계속 따로 */
    double lo[2] = {1e300, 1e300}, hi[2] = {-1e300, -1e300}; int ne = 0;
    for (int i = 0; i < n; i++) { Obj *o = dl->v[i]; SGo[i] = o; SGin[i] = 0;
        if (!(i < pdn && pd[i] == o)) SGdyn[i] = 0;   /* 같은 자리의 같은 물체면 움직임 표시를 이어감 */
        if (!sgElig(o) || SGdyn[i]) continue; M3 *m = o->m3; Model3 *md = m->model;
        if (md->rad <= 0) { double r = 1e-9; for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k]))); md->rad = r; }
        SGp[i][0] = o->pos[0]; SGp[i][1] = o->pos[1]; SGp[i][2] = m->z; SGp[i][3] = md->rad * fmax(fabs(o->scale[0]), fmax(fabs(o->scale[1]), fabs(m->sz)));
        SGin[i] = 1; ne++; lo[0] = fmin(lo[0], SGp[i][0]); hi[0] = fmax(hi[0], SGp[i][0]); lo[1] = fmin(lo[1], SGp[i][2]); hi[1] = fmax(hi[1], SGp[i][2]); }
    nSGC = 0; SGbad = 0; if (ne < 256) { for (int i = 0; i < n; i++) SGin[i] = 0; return; }
    int gx = (int)((hi[0] - lo[0]) / SG_CS) + 1, gz = (int)((hi[1] - lo[1]) / SG_CS) + 1; if ((long)gx * gz > 1 << 20) { for (int i = 0; i < n; i++) SGin[i] = 0; return; }
    int NC = gx * gz; static int *cnt, *cell; static int capC; if (capC < NC + 1) { capC = NC + 1; cnt = jb_realloc(cnt, sizeof(int) * capC); } memset(cnt, 0, sizeof(int) * (NC + 1));
    cell = jb_realloc(cell, sizeof(int) * (n + 1));
    for (int i = 0; i < n; i++) if (SGin[i]) { int cx = (int)((SGp[i][0] - lo[0]) / SG_CS), cz = (int)((SGp[i][2] - lo[1]) / SG_CS); cell[i] = cz * gx + cx; cnt[cell[i] + 1]++; }
    for (int c = 0; c < NC; c++) cnt[c + 1] += cnt[c];
    static int *fill; static int capF; if (capF < NC) { capF = NC; fill = jb_realloc(fill, sizeof(int) * capF); } memcpy(fill, cnt, sizeof(int) * NC);
    for (int i = 0; i < n; i++) if (SGin[i]) SGix[fill[cell[i]]++] = i;
    for (int c = 0; c < nSGC; c++) { free(SGC[c].cf); SGC[c].cf = NULL; }
    for (int k = 0; k < SGriCap; k++) SGri[k].n = 0;   /* 목록이 바뀜 = 번호가 바뀜 → 기억한 항목 버림 (메모리는 다시 씀) */
    SGC = jb_realloc(SGC, sizeof(SGc) * NC);
    for (int c = 0; c < NC; c++) { int a = cnt[c], b = cnt[c + 1]; if (a == b) continue; SGc *C = &SGC[nSGC++]; C->a = a; C->n = b - a;
        double l[3] = {1e300, 1e300, 1e300}, h[3] = {-1e300, -1e300, -1e300}, rm = 0;
        for (int k = a; k < b; k++) { int i = SGix[k]; for (int q = 0; q < 3; q++) { l[q] = fmin(l[q], SGp[i][q]); h[q] = fmax(h[q], SGp[i][q]); } rm = fmax(rm, SGp[i][3]); }
        for (int q = 0; q < 3; q++) { C->lo[q] = l[q] - rm; C->hi[q] = h[q] + rm; } C->hid = 0; C->hf = -1000; C->rm = rm; C->recF = -10; C->rc = 0; C->rbad = 0; C->ok = 0; C->cf = NULL;
        if (SGcellCap < n) { SGcellCap = n + 1024; SGcell = jb_realloc(SGcell, sizeof(int) * SGcellCap); SGimp = jb_realloc(SGimp, sizeof *SGimp * SGcellCap); SGmod = jb_realloc(SGmod, sizeof *SGmod * SGcellCap); }
        for (int k = a; k < b; k++) SGcell[SGix[k]] = nSGC - 1;
        for (int q = 0; q < 3; q++) C->c[q] = (l[q] + h[q]) / 2; C->r = 0.5 * sqrt((h[0] - l[0]) * (h[0] - l[0]) + (h[1] - l[1]) * (h[1] - l[1]) + (h[2] - l[2]) * (h[2] - l[2])) + rm; }
    if (pdn < n) pd = jb_realloc(pd, sizeof *pd * (n + 1024)); pdn = n; memcpy(pd, SGo, sizeof *pd * n); (void)pdy;
    if (getenv("JDH_R3_STATS") && SGbuilds % 50 == 1) fprintf(stderr, "[grid] build %ld · cells %d · in %d\n", SGbuilds, nSGC, ne);
}
/* (0.10.1) 칸이 지형 (언덕 · 산등성이) 뒤에 숨었는지: 칸 상자 윗면 (물체 반지름만큼 높임) 의 모서리 4 · 변 가운데 4 · 가운데 1 이 모두 가려야 숨음 (보수적)
 *   눈이 0.5 m + 거리의 0.5 % 넘게 움직이면 다시 봄 · 숨은 칸은 8 프레임마다 다시 확인 · JDH_NOTEROCC=1 이면 끔 */
static int sgHidden(SGc *C, double dist, double R) {
    if (dist < R * 1.2 + 4) return 0;
    double mv = sqrt((C3E[0] - C->he[0]) * (C3E[0] - C->he[0]) + (C3E[1] - C->he[1]) * (C3E[1] - C->he[1]) + (C3E[2] - C->he[2]) * (C3E[2] - C->he[2]));
    /* (0.10.1 · 사용자: 「최적화 더」) 눈이 그대로고 지형 (높이 · 수) 이 그대로면 결과도 그대로 — 예전엔 4 / 8 프레임마다 광선 9 개를 다시 쏨 · 이제 32 프레임마다 (안전) · JDH_OCCOLD=1 = 예전 */
    extern unsigned long TER_SHAPE_GEN; static int old = -1; if (old < 0) old = getenv("JDH_OCCOLD") != NULL;
    unsigned long key = TER_SHAPE_GEN * 64 + (unsigned long)nTERS;
    if (TER_FRAME - C->hf < (old ? (C->hid ? 8 : 4) : 32) && mv < 0.5 + 0.005 * dist && (old || C->hk == key)) return C->hid;
    memcpy(C->he, C3E, sizeof C->he); C->hf = TER_FRAME - (old ? 0 : (long)((C - SGC) & 15)); C->hk = key;   /* 칸마다 다른 때에 (한 프레임에 몰리지 않게) */
    double y = C->hi[1];
    for (int k = 0; k < 9; k++) {
        double fx = k % 3 * 0.5, fz = k / 3 * 0.5, p[3] = {C->lo[0] + (C->hi[0] - C->lo[0]) * fx, y, C->lo[2] + (C->hi[2] - C->lo[2]) * fz}, any = 0;
        for (int t = 0; t < nTERS && !any; t++) { Terra *T = TERS[t]; if (!T->o || T->o->dead || T->o->off) continue; if (ter_occluded(T, C3E, p)) any = 1; }
        if (!any) { C->hid = 0; return 0; }
    }
    C->hid = 1; return 1;
}
/* (0.10.1 · 사용자: 「최적화 더」) 먼 칸 그림 나무 기억: 칸 전체가 그림 나무 (GPU 묶음) 로만 그려질 만큼 멀면 물체를 하나씩 보지 않고 칸째 넘김
 *   기록: 칸이 시야 안에 다 들어오고 멀 때 한 프레임은 평소대로 그리며 물체마다 그림 · 모델을 기억 (모두 GPU 묶음으로 갔을 때만 씀)
 *   재생: 멀고 (가장 큰 물체도 그림 단계 문턱 아래) 시야에 걸치면 칸의 물체마다 자리 · 배율 · 회전만 읽어 바로 묶음에 넣음 (모델 · 투명도 · 기울임이 바뀌었으면 그 칸은 평소대로)
 *   하나씩 하던 시야 · 크기 검사는 칸째 — 화면 밖 나무 몇 그루가 GPU 로 더 갈 수 있음 · JDH_NOIMPCELL=1 = 끔 */
static long IMPC_N;   /* 이번 프레임 칸째 넘긴 나무 수 (R3_STATS) */
static int sgImpCell(SGc *C, DrawList *dl, const double *d, const double *cc, double R, double frNW, double frNH) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOIMPCELL") != NULL;
    if (off || !GLON || !impOcta() || !impBatchOn() || OJE_RMODE || CAVE_CAM) return 0;
    double IPX = IMP_PX * LODK, zmin = cc[2] - R; if (zmin <= NEAR3 + 1 || C->rm * C3f / zmin >= IPX * 1.05) return 0;   /* 가장 가까운 물체도 그림 단계에 머무를 거리 */
    double dist = sqrt(dot3(d, d)); if (OJE_EXR > 0 && dist + R >= 2 * OJE_EXR) return 0;   /* setExRender 2 배 거리에 걸친 칸은 하나씩 */
    if (C->recF == TER_FRAME - 1 && !C->ok) { C->ok = C->rc == C->n && !C->rbad; if (C->ok) { free(C->cf); C->cf = NULL; } }   /* 새로 기록 = 기억한 값은 다시 만듦 */
    if (C->ok && C->cf && ((TER_FRAME + (C - SGC)) & 7)) {   /* 7 프레임은 기억한 값 그대로 (물체를 읽지 않음) · 8 번째에 물체를 다시 읽어 확인 — 붙박이 나무의 배율 · 회전 · 투명도 바뀜은 늦어도 7 프레임 뒤 */
        const float *f = C->cf;
        for (int k = C->a; k < C->a + C->n; k++, f += 6) { int i = SGix[k]; SGskip[i] = 1; if (f[3] < 0) continue; Imp *J = (Imp *)SGimp[i];
            if (J->nib >= J->cib) { J->cib = J->cib ? J->cib * 2 : 1024; J->ib = jb_realloc(J->ib, sizeof(float) * 6 * J->cib); }
            memcpy(J->ib + (size_t)J->nib * 6, f, sizeof(float) * 6); J->nib++; }
        double zf = cc[2] + R; if (zf > RZMAX) RZMAX = zf; if (dist - R < RZMIN) RZMIN = dist - R;
        LODC += 4L * C->n; R3_OBJ += C->n; IMPC_N += C->n; return 1;
    }
    if (C->ok) {
        if (!C->cf) C->cf = jb_alloc(sizeof(float) * 6 * (size_t)C->n);
        int e = C->a + C->n, k = C->a;   /* 한 번에: 확인하며 넣고 · 바뀐 물체가 있으면 넣은 것을 되돌림 */
        for (; k < e; k++) { int i = SGix[k]; if (k + 6 < e) __builtin_prefetch(dl->v[SGix[k + 6]]);
            const Obj *o = dl->v[i]; const M3 *m = o->m3;
            if (!m || m->model != SGmod[i] || o->soft || (o->alpha > 0 && o->alpha < 255) || m->rot[0] != 0 || m->rot[2] != 0) break;
            float *f = C->cf + (size_t)(k - C->a) * 6; if (o->alpha == 0) { f[3] = -1; continue; }
            double P[3] = {o->pos[0], o->pos[1], m->z}; impPush((Imp *)SGimp[i], P, fmax(fabs(o->scale[0]), fabs(m->sz)), fabs(o->scale[1]), m->rot[1] * D2R);
            Imp *J = (Imp *)SGimp[i]; memcpy(f, J->ib + (size_t)(J->nib - 1) * 6, sizeof(float) * 6); }
        if (k < e) { for (int q = C->a; q < k; q++) { int i = SGix[q]; if (dl->v[i]->alpha != 0) ((Imp *)SGimp[i])->nib--; } C->ok = 0; free(C->cf); C->cf = NULL; }
        if (C->ok) {
            for (k = C->a; k < e; k++) SGskip[SGix[k]] = 1;
            double zf = cc[2] + R; if (zf > RZMAX) RZMAX = zf; if (dist - R < RZMIN) RZMIN = dist - R;
            LODC += 4L * C->n; R3_OBJ += C->n; IMPC_N += C->n; return 1; }
    }
    int in = cc[2] > NEAR3 + R + 1; for (int k = 0; k < 4 && in; k++) if (frPlane(k, cc) < R * (k < 2 ? frNW : frNH)) in = 0;   /* 다 들어와야 기록 (하나씩 시야 밖이면 빠져 수가 모자람) */
    if (in && C->recF != TER_FRAME) { C->recF = TER_FRAME; C->rc = 0; C->rbad = 0; }
    return 0;
}
static void sgImpRec(int i, const Imp *imp, const Obj *o, const double *P) {   /* 물체 하나가 GPU 묶음으로 감 (기록 중인 칸이면 셈) */
    if (!SGcell || i >= SGcellCap || !SGin || !SGin[i] || SGdyn[i]) return; SGc *C = &SGC[SGcell[i]]; if (C->recF != TER_FRAME) return;
    SGimp[i] = imp; SGmod[i] = o->m3->model; C->rc++; if (nCAVES && cave_in(P[0], P[1], P[2])) C->rbad = 1;
}
/* 이 프레임에 건너뛸 물체 표시 · 0 = 격자 안 씀 */
static int NOCC_ = -1;   /* JDH_NOCAVECELL = 붙박이 물체 동굴 가림 결과 재사용 끔 */
static float (*SGce)[3]; static long *SGcf; static unsigned char *SGcb;   /* (0.10.1) 붙박이 물체의 동굴 가림 결과 · 그때 눈 위치 · 프레임 */
static int sgFrame(DrawList *dl, double frNW, double frNH) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOGRID") != NULL; if (off) return 0;
    int n = dl->n, rebuild = n != SGn; static unsigned sgG;
    if (!(dl->gen && dl->gen == sgG)) for (int i = 0; i < n && !rebuild; i++) if (dl->v[i] != SGo[i]) rebuild = 1;   /* 목록이 그대로 (dl->gen) 면 비교 생략 */
    sgG = dl->gen;
    /* (0.10.1) 목록이 그대로면 격자 안 물체만 (자리 목록) · 3D 기록은 기억한 주소로 · 앞의 것을 미리 읽어 둠 — 나무 2 만 그루의 자리 확인이 매 프레임 1 ms 가까이 들던 것 */
    static int *SGmi; static M3 **SGmm; static int nSGm, capSGm; static unsigned sgMG;
    static int stg = -1; static unsigned sgPh; if (stg < 0) stg = getenv("JDH_NOGRIDSTAGGER") == NULL; sgPh++;
    if (!rebuild && dl->gen && dl->gen == sgMG) {   /* 지난 프레임에 숨은 칸의 물체는 8 프레임에 한 번씩 나눠 봄 (보이는 칸은 매 프레임) — 처음 움직인 붙박이 물체가 보이지 않던 칸에서 늦어도 7 프레임 뒤 격자를 떠남 */
        for (int q = 0; q < nSGm; q++) {
            if (q + 24 < nSGm) { int j = SGmi[q + 24]; if (!stg || !SGskip[j] || ((unsigned)(q + 24) & 7) == (sgPh & 7)) { __builtin_prefetch(&dl->v[j]->pos[0]); __builtin_prefetch(&SGmm[q + 24]->z); } }
            int i = SGmi[q]; if (stg && SGskip[i] && ((unsigned)q & 7) != (sgPh & 7)) continue;
            const Obj *o = dl->v[i]; const double *p = SGp[i];
            if (o->pos[0] != p[0] || o->pos[1] != p[1] || SGmm[q]->z != p[2]) { SGdyn[i] = 1; rebuild = 1; } }
    } else if (!rebuild) for (int i = 0; i < n; i++) if (SGin[i]) { Obj *o = dl->v[i]; const double *p = SGp[i];
        if (o->pos[0] != p[0] || o->pos[1] != p[1] || o->m3->z != p[2] || !sgElig(o)) { SGdyn[i] = 1; rebuild = 1; } }
    if (rebuild) { if (SGcap < n) { SGcap = n + 1024; SGo = jb_realloc(SGo, sizeof *SGo * SGcap); SGp = jb_realloc(SGp, sizeof *SGp * SGcap); SGin = jb_realloc(SGin, SGcap); SGdyn = jb_realloc(SGdyn, SGcap); SGskip = jb_realloc(SGskip, SGcap); SGce = jb_realloc(SGce, sizeof *SGce * SGcap); SGcf = jb_realloc(SGcf, sizeof *SGcf * SGcap); SGcb = jb_realloc(SGcb, SGcap); SGix = jb_realloc(SGix, sizeof(int) * SGcap); }
        if (n > SGn) memset(SGdyn + SGn, 0, n - SGn); for (int k = 0; k < n; k++) SGcf[k] = -(1L << 40); SGn = n; sgBuild(dl); }
    if (rebuild || sgMG != dl->gen) { if (capSGm < n + 1) { capSGm = n + 1024; SGmi = jb_realloc(SGmi, sizeof(int) * capSGm); SGmm = jb_realloc(SGmm, sizeof(M3 *) * capSGm); }
        nSGm = 0; for (int i = 0; i < n; i++) if (SGin[i]) { SGmi[nSGm] = i; SGmm[nSGm++] = dl->v[i]->m3; } sgMG = dl->gen; }
    if (!nSGC) return 0;
    static int occOn = -1; if (occOn < 0) occOn = getenv("JDH_NOTEROCC") == NULL;
    memset(SGskip, 0, n);
    int occOK = occOn && nTERS && !CAVE_CAM;   /* 동굴 · 터널 안 (눈이 땅 밑) 이면 끔 — 입구 밖이 다 가린 것으로 보이므로 */
    for (int t = 0; t < nTERS && occOK; t++) { Terra *T = TERS[t]; double hy; if (T->o && !T->o->dead && !T->o->off && ter_at(T, C3E[0], C3E[2], &hy, NULL) && C3E[1] < hy + 0.05) occOK = 0; }
    for (int c = 0; c < nSGC; c++) { const SGc *C = &SGC[c]; double d[3] = {C->c[0] - C3E[0], C->c[1] - C3E[1], C->c[2] - C3E[2]}, R = C->r;
        double cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)}; int out = cc[2] < NEAR3 - R;
        for (int k = 0; k < 4 && !out; k++) if (frPlane(k, cc) < -R * (k < 2 ? frNW : frNH)) out = 1;
        if (!out && OJE_EXR > 0 && sqrt(dot3(d, d)) - R > 2 * OJE_EXR) out = 1;
        if (!out && OJE_RMODE && OJE_RDIST > 0 && sqrt(dot3(d, d)) - R > OJE_RDIST) out = 1;
        if (!out && occOK) out = sgHidden((SGc *)C, sqrt(dot3(d, d)), R);
        if (out) { for (int k = C->a; k < C->a + C->n; k++) SGskip[SGix[k]] = 1; continue; }
        sgImpCell((SGc *)C, dl, d, cc, R, frNW, frNH); }
    return 1;
}
#ifdef JB_WASM
static double RT_FLR[8];   /* wasm: 그리기 밖 시간 나눔 없음 (JDH_FRAMELOG 는 네이티브) */
#endif
/* (0.10.1 · 사용자: 「163 유지 · 가끔 120」) 지난 프레임이 화면 주기 (모니터 주사율) 를 25 % 넘기면 다음 30 프레임은 지형 그림 올리기 · 풀 만들기 몫을 1/4 로
   (밀린 일은 여유가 생긴 프레임에 · 한 번 놓친 프레임 뒤에 또 몰아서 하다 연달아 놓치던 것) · JDH_NOPRESS=1 끔 */
static int FR_PRESS;
int rd_frame_press(void) { return FR_PRESS > 0; }   /* (0.10.1) 뒤 굽기가 몫을 줄일 때 (terra.c bkRun) */
static void frPressure(void) {
    static double last, per = 1000.0 / 60; static int off = -1, chk; if (off < 0) off = getenv("JDH_NOPRESS") != NULL;
    if (off) { FR_PRESS = 0; return; }
#ifndef JB_WASM
    if (win && (chk++ % 240) == 0) { SDL_DisplayMode dm; if (SDL_GetWindowDisplayMode(win, &dm) == 0 && dm.refresh_rate > 0) per = 1000.0 / dm.refresh_rate; }
#else
    (void)chk;
#endif
    double now = perf_now(), dt = last ? now - last : 0; last = now;
    if (dt > per * 1.25 && dt < 1000) FR_PRESS = 30; else if (FR_PRESS) FR_PRESS--;
    /* (0.10.1 · 사용자: 「162 는 중간중간 툭툭 끊겨 평균 감소」) 지난 프레임이 주기를 조금이라도 넘겼으면 이번과 다음 프레임은 텍스쳐를 올리지 않음 — 기록에서 늦은 프레임 대부분 (900/1217) 이 올림과 겹침 · JDH_NOLATESKIP=1 = 끔 */
    { static int ls = -1; static double lr; if (ls < 0) ls = getenv("JDH_LATESKIP") == NULL;   /* (사용자: 「다시 162 권으로 회귀」) 기본 끔 · JDH_LATESKIP=1 = 켬 */ int late = dt > per * 1.08 && dt < 1000; lr = lr * 0.97 + (late ? 0.03 : 0);   /* 늘 늦는 PC (느린 GPU · HTML) 는 건너뛰지 않음 — 안 그러면 지형이 영영 안 올라감 */
      if (!ls && late && lr < 0.3) FR_LATE = 2; else if (FR_LATE) FR_LATE--; }
}
static void cbRun(void *x, int a, int b) {   /* 동굴 가림 광선 (일꾼 스레드) — 물체 자리 · 모델 반지름 (LOD 고르기 전 모델) · 결과를 SGcb · SGcf · SGce 에 */
    struct { DrawList *dl; int *L; } *X = x;
    for (int q = a; q < b; q++) { int i = X->L[q]; const Obj *o = X->dl->v[i]; const M3 *m = o->m3; const Model3 *md = m->model;
        double P[3] = {o->pos[0], o->pos[1], m->z}, r = md->rad > 0 ? md->rad : 0, top[3] = {P[0], P[1] + r * fabs(o->scale[1]), P[2]};
        int hid = cave_blocked(C3E, P) && cave_blocked(C3E, top);
        SGcb[i] = (unsigned char)hid; SGcf[i] = TER_FRAME - (i & 3); SGce[i][0] = (float)C3E[0]; SGce[i][1] = (float)C3E[1]; SGce[i][2] = (float)C3E[2]; }
}
static void render3dIn(DrawList *dl) {
    if (!gfx_oje()) return;
    if (!MIRP) { if (LODB < 0) { const char *e = getenv("JDH_LODBUD"); LODB = e ? atol(e) : -2; } long bud = LODB == -2 ? (GLON ? 600000 : 150000) : LODB;   /* 개체 한도 (꼭짓점 · 지난 프레임) */
      LODCp = LODC; LODC = 0; if (bud <= 0) LODK = 1; else if (LODCp > bud) LODK = fmin(8, LODK * (1 + 0.15 * fmin(1, LODCp / bud - 1) + 0.02)); else if (LODCp < 0.7 * bud) LODK = fmax(1, LODK / 1.03); }
    int w, h; pixSize(&w, &h); C3W = w; C3H = h;
    memcpy(C3E, CAM3.eye, sizeof C3E);
    if (CAM3.zoom > 0 && CAM3.zoom != 1) for (int q = 0; q < 3; q++) C3E[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;   /* YunMint setZoom */
    double up[3] = {0, 1, 0}; for (int q = 0; q < 3; q++) C3F[q] = CAM3.at[q] - CAM3.eye[q]; norm3(C3F);
    cross3(C3F, up, C3R); if (dot3(C3R, C3R) < 1e-12) { double z[3] = {0, 0, -1}; cross3(C3F, z, C3R); } norm3(C3R); cross3(C3R, C3F, C3U);
    if (CAM3.roll != 0) { double r = CAM3.roll * D2R, cr = cos(r), sr = sin(r); for (int q = 0; q < 3; q++) { double R = C3R[q], U = C3U[q]; C3R[q] = R * cr + U * sr; C3U[q] = U * cr - R * sr; } }   /* YunMint rotateCam 의 z */
    C3f = (h / 2.0) / tan(CAM3.fov * D2R / 2);
    if (MIRP) {   /* 거울 건너편 카메라: 눈 · 축을 거울 면에 비춤 (같은 화면 자리에 비친 장면이 그려짐) */
        const double *N = MPW; double e = dot3(N, C3E) - N[3]; for (int q = 0; q < 3; q++) C3E[q] -= 2 * e * N[q];
        double *A[3] = {C3R, C3U, C3F}; for (int k = 0; k < 3; k++) { double t = dot3(N, A[k]); for (int q = 0; q < 3; q++) A[k][q] -= 2 * t * N[q]; }
        MPC[0] = dot3(N, C3R); MPC[1] = dot3(N, C3U); MPC[2] = dot3(N, C3F); MPC[3] = dot3(N, C3E) - N[3] - 1e-3;
    }
    if (MIRP) { nT3B = 0; nH3 = 0; nG3 = 0; nRIT = 0; RZMAX = 0; RZMIN = 1e30; nRHO = 0; T3_BUDGET = 0; TER_STG = 0; GGEN_MS = 0; }   /* 거울 그림: 프레임 세기 · 굽기 · 올리기 없음 (본 그림 몫) */
    else { nT3B = 0; nH3 = 0; nG3 = 0; nRIT = 0; RZMAX = 0; RZMIN = 1e30; nRHO = 0; T3_BUDGET = 0; TER_FRAME++; TER_BUDGET = 640L * 640; frPressure(); TER_STG = FR_LATE ? 0 : FR_PRESS ? TER_STG_MAX / 4 : TER_STG_MAX; GGEN_MS = FR_PRESS ? 0.5 : 2.0; }   /* (0.10.1) 한 프레임에 굽는 양을 나눔 (새 지형에 들어설 때 한 번에 몰려 끊기지 않게) */
    WATSH = !getenv("JDH_NOWATSH");
    hexRGB(bgNow, &EXF[0], &EXF[1], &EXF[2]);
    { extern int flu_waters(double (*w)[9], const Model3 **md, int max); nWAT = flu_waters(WAT, WMD, 8); WUND = -1;
      for (int k = 0; k < nWAT && WUND < 0; k++) if (C3E[0] >= WAT[k][0] && C3E[0] <= WAT[k][1] && C3E[2] >= WAT[k][2] && C3E[2] <= WAT[k][3] && C3E[1] < WAT[k][4]) WUND = k;
      if (WUND >= 0 && !MIRP) {   /* 물속: 배경 = 물색 (조금 어둡게) */
          SDL_SetRenderDrawColor(ren, (Uint8)(WAT[WUND][6] * 0.7), (Uint8)(WAT[WUND][7] * 0.7), (Uint8)(WAT[WUND][8] * 0.7), 255);
          SDL_FRect R = {0, 0, (float)w, (float)h}; SDL_RenderFillRectF(ren, &R);
          for (int q = 0; q < 3; q++) WAT[WUND][6 + q] *= 0.7;
      } }
    /* (0.9.3) 광원 오브젝트 (oje.setObjLight) — 점광 · 세기 × 색 × max(0, n·l) / (1 + (d/4)²) · 자기 자신은 비추지 않음 */
    Obj *LO[16]; int nLO = 0;
    /* (0.10.1) 목록이 그대로면 (dl->gen) 빛 · 동굴 조각 자리만 기억해 두고 그것만 봄 — 나무 2 만 그루를 매 프레임 세 번 훑던 것 */
    static int *SPI, nSPL = -1, nSPC, capSP; static unsigned spGen; static int spN;
    if (!dl->gen || dl->gen != spGen || dl->n != spN || nSPL < 0) {
        if (capSP < dl->n + 1) { capSP = dl->n + 256; SPI = jb_realloc(SPI, sizeof(int) * capSP); }
        nSPL = 0; for (int i = 0; i < dl->n; i++) { Obj *o = dl->v[i]; if (o->kind == OK_M3D && o->m3 && o->m3->lightK > 0) SPI[nSPL++] = i; }
        nSPC = 0; for (int i = 0; i < dl->n; i++) { Obj *o = dl->v[i]; if (o->kind == OK_M3D && o->m3 && o->m3->model && o->m3->model->cave) SPI[nSPL + nSPC++] = i; }
        spGen = dl->gen; spN = dl->n; }
    const int *LI = SPI, *CI = SPI + nSPL; int nLI = nSPL, nCI = nSPC;
    for (int q = 0; q < nLI && nLO < 16; q++) { Obj *o = dl->v[LI[q]]; if (o->kind == OK_M3D && o->m3 && o->m3->lightK > 0 && !o->off) LO[nLO++] = o; }
    static int opxDbg = -1; if (opxDbg < 0) opxDbg = getenv("JDH_OPXDBG") != NULL;
    if (opxDbg) { static int fr; if (++fr % 2 == 0) fprintf(stderr, "[opxdbg] %d", fr), fprintf(stderr, " dv %d pl %d t %.1f %.1f %.1f %.1f", DBG_DV, DBG_PL, DBG_T[0], DBG_T[1], DBG_T[2], DBG_T[3]), (nRDY ? fprintf(stderr, " sr0 %.2f r0 %.2f", RDY[0].sr, RDY[0].r) : 0), (nRDY > 1 ? fprintf(stderr, " sr1 %.2f r1 %.2f", RDY[1].sr, RDY[1].r) : 0), DBG_DV = DBG_PL = 0, DBG_T[0] = DBG_T[1] = DBG_T[2] = DBG_T[3] = 0, fprintf(stderr, " sv %d sl %d dyn %d rtn %d key %08x\n", DBG_SV, DBG_SL, nRDY, RTn, SHKEY); DBG_SV = DBG_SL = 0; }
    double r3p0 = perf_now(); R3P[0] = R3P[1] = R3P[2] = R3P[3] = 0;
    opxFrame(); { double m0 = perf_now(); rtBuild(dl); R3_MS[0] += perf_now() - m0; TT[0] += perf_now() - m0; }
    int nGasQ = 0, terVis = 1; static int noCC = -1; if (noCC < 0) noCC = getenv("JDH_NOCAVECULL") != NULL;
    CAVE_CAM = nCAVES && cave_in(C3E[0], C3E[1], C3E[2]); if (NOCC_ < 0) NOCC_ = getenv("JDH_NOCAVECELL") != NULL;
    if (CAVE_CAM && !noCC) { terVis = 0;   /* 동굴 안: 입구 (하늘빛 0.5 넘는 조각) 가 하나라도 보일 때만 지형 · 풀 */
        for (int q = 0; q < nCI && !terVis; q++) { Obj *o = dl->v[CI[q]]; if (o->kind == OK_M3D && o->m3 && o->m3->model && o->m3->model->cave && o->m3->model->cvsky > 0.5f && caveVis(o->m3->model)) terVis = 1; } }
    /* 동굴 조각 보임 = 광선으로 보임 + 보이는 조각과 맞닿은 조각 (한 겹 넓힘) — 기둥 · 모서리 뒤로 조금만 보이는 조각이 고른 점 모두 막혀 하늘색 구멍이 나던 것 */
    static unsigned char *cvOn; static int cvCap; static float (*cvB)[6];
    if (nCAVES && !noCC) { if (dl->n > cvCap) { cvCap = dl->n + 256; cvOn = jb_realloc(cvOn, cvCap); cvB = jb_realloc(cvB, sizeof(float) * 6 * cvCap); }
        int nv_ = 0; static int *VI; static int viCap; if (dl->n > viCap) { viCap = dl->n + 256; VI = jb_realloc(VI, sizeof(int) * viCap); }
        for (int q = 0; q < nCI; q++) { int i = CI[q]; Obj *o = dl->v[i]; cvOn[i] = 0; if (o->kind != OK_M3D || !o->m3 || !o->m3->model || !o->m3->model->cave) continue; Model3 *md = o->m3->model;
            float *b = cvB[i];
            if (md->cvBBv != CAVE_VER + 1) {   /* (0.10.1) 조각 상자는 동굴이 바뀔 때만 다시 (전에는 매 프레임 꼭짓점을 다 훑음) */
                float *q = md->cvBB; q[0] = q[1] = q[2] = 1e30f; q[3] = q[4] = q[5] = -1e30f;
                for (int k = 0; k < md->ncvs; k++) for (int a = 0; a < 3; a++) { q[a] = fminf(q[a], md->cvs[k][a]); q[3 + a] = fmaxf(q[3 + a], md->cvs[k][a]); }
                float sp = fmaxf(q[3] - q[0], fmaxf(q[4] - q[1], q[5] - q[2])) * 0.35f + 1; for (int a = 0; a < 3; a++) { q[a] -= sp; q[3 + a] += sp; }
                md->cvBBv = CAVE_VER + 1; }
            memcpy(b, md->cvBB, sizeof md->cvBB);
            if (caveVis(md)) { cvOn[i] = 2; VI[nv_++] = i; } }
        for (int q = 0; q < nCI; q++) { int i = CI[q]; if (!cvOn[i] && dl->v[i]->kind == OK_M3D && dl->v[i]->m3 && dl->v[i]->m3->model && dl->v[i]->m3->model->cave) { float *b = cvB[i];
            for (int q = 0; q < nv_ && !cvOn[i]; q++) { float *c = cvB[VI[q]]; if (b[0] <= c[3] && c[0] <= b[3] && b[1] <= c[4] && c[1] <= b[4] && b[2] <= c[5] && c[2] <= b[5]) cvOn[i] = 1; } } } }
    const double frNW = hypot(C3f, C3W / 2), frNH = hypot(C3f, C3H / 2);
    R3P[0] = perf_now() - r3p0; r3p0 = perf_now();
    int sgOn = MIRP ? 0 : sgFrame(dl, frNW, frNH);   /* 거울 그림은 칸 가림 캐시를 쓰지 않음 (눈이 달라 캐시가 흐트러짐) */
    R3P[1] = perf_now() - r3p0; r3p0 = perf_now();
    R3_NOW = perf_now();   /* (0.10.1) 프레임 시각 한 번 (물체마다 시계를 읽던 것 · 숲 나무 수천 그루) */
    static int ctOn = -1; if (ctOn < 0) ctOn = getenv("JDH_R3_STATS") != NULL; double ctT = ctOn ? perf_now() : 0; int ctC = 0;
    /* (0.10.1) 그릴 물체 번호 목록 (칸째 시야 밖은 뺌 · 순서는 그대로) — 수만 개를 돌며 건너뛰던 것을 볼 것만 */
    static int *VIS; static int capVIS; int nVIS = 0;
    if (capVIS < dl->n + 1) { capVIS = dl->n + 1024; VIS = jb_realloc(VIS, sizeof(int) * capVIS); }
    if (sgOn) { for (int i = 0; i < dl->n; i++) if (!SGskip[i]) VIS[nVIS++] = i; R3_OBJD += dl->n - nVIS; }
    else { for (int i = 0; i < dl->n; i++) VIS[i] = i; nVIS = dl->n; }
    /* (0.10.1 · 사용자: 「최적화 더」) 동굴 · 터널 안: 붙박이 물체마다 바위 가림 광선 두 개 (가운데 · 꼭대기) — 다시 볼 차례인 것만 모아 일꾼 스레드로 한꺼번에 (결과는 같은 SGcb 에)
     *   예전: 그리기 줄에서 하나씩 (달리는 기차가 터널에 들어가면 수백 개가 매 프레임) · JDH_NOCBPAR=1 = 예전 */
    { static int off = -1; if (off < 0) off = getenv("JDH_NOCBPAR") != NULL;
      if (!off && nCAVES && !noCC && CAVE_CAM && sgOn && NOCC_ == 0) {
        static int *CBL; static int capCBL; int nCBL = 0; if (capCBL < nVIS + 1) { capCBL = nVIS + 1024; CBL = jb_realloc(CBL, sizeof(int) * capCBL); }
        for (int vq = 0; vq < nVIS; vq++) { int i = VIS[vq]; if (i >= SGcap || !SGin[i] || SGdyn[i]) continue; const Obj *o = dl->v[i];
            if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->m3->model->cave || o->alpha == 0) continue;
            if (SGcf[i] > TER_FRAME - (SGcb[i] ? 8 : 4)) { double dx = C3E[0] - SGce[i][0], dy = C3E[1] - SGce[i][1], dz = C3E[2] - SGce[i][2], ex = o->pos[0] - C3E[0], ez = o->m3->z - C3E[2], tl = 0.25 + 0.005 * sqrt(ex * ex + ez * ez);
                if (dx * dx + dy * dy + dz * dz < tl * tl) continue; }
            CBL[nCBL++] = i; }
        if (nCBL >= 32) { struct { DrawList *dl; int *L; } X = {dl, CBL}; jb_pfor(nCBL, cbRun, &X, 16); }
      } }
    for (int vq = 0; vq < nVIS; vq++) { int i = VIS[vq];
        if (MIRP && mirIn(dl->v[i])) continue;   /* 거울 그림: 거울 자신은 빼고 */
        if (vq + 8 < nVIS) { const char *po = (const char *)dl->v[VIS[vq + 8]]; __builtin_prefetch(po); __builtin_prefetch(po + 64); __builtin_prefetch(po + offsetof(Obj, m3)); }   /* (0.10.1) 앞 물체 미리 읽기 */
        if (ctOn) { double t_ = perf_now(); CT_MS[ctC] += t_ - ctT; ctT = t_; } ctC = 0; T3_DF = 0;
        Obj *o = dl->v[i]; if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->alpha == 0) continue;
        if (o->ter && !terVis) continue;
        if (o->m3->model->cave && !noCC && !cvOn[i]) { R3_OBJD++; continue; }   /* (0.10.1) 바위 뒤 동굴 조각 */
        if (o->ter) { int t0_ = nT3B; double m0 = perf_now(); DYNON = 1; terDraw(o->ter, o, nLO, LO); T3_GRS = 0; T3_SM = 0; R3_MS[0] += perf_now() - m0; R3_TERT += nT3B - t0_; continue; }   /* (0.10.1) Terra */
        if (o->gas) { if (o->gas->dim == 3 && !o->off) nGasQ++; continue; }   /* SteamFunk 기체 — 물체를 다 넣은 뒤 (아래) */
        Model3 *md = o->m3->model; M3 *m = o->m3; const Soft *sf = o->soft && o->soft->dim == 3 && (!o->soft->idle || o->soft->shaped) && o->soft->model == md ? o->soft : NULL;
        if (sf) md = softMesh(md, sf);
        double s[3] = {o->scale[0], o->scale[1], m->sz}, P_[3] = {o->pos[0], o->pos[1], m->z};
        if (!sf && md->np == 1 && md->name && !strcmp(md->name, "sphere") && md->nv > 7 * 13) {   /* 작게 보이는 공은 낮은 해상도 공으로 (LOD) — 작은 공 20개가 매 프레임 삼각형 2만 개였음 */
            static Model3 *LODS[4]; static const int SEG[4] = {8, 12, 18, 24};
            double d[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]}, z = dot3(d, C3F), R = 0.5 * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2])));
            double px = z > NEAR3 ? R * C3f / z : 1e9;   /* 화면 반지름 (화소) */
            int L = px < 8 ? 0 : px < 20 ? 1 : px < 45 ? 2 : px < 90 ? 3 : -1;
            if (L >= 0) { if (!LODS[L]) LODS[L] = m3_sphere(SEG[L]); if (LODS[L]->nv < md->nv) md = LODS[L]; }
        }
        const Imp *imp = NULL, *impB = NULL; const Model3 *mdB = NULL; int dq = 0; double lpx = 0; T3_PX = 0;   /* impB · mdB = LOD 디더 전환의 먼 단계 · dq = 가까운 단계가 차지하는 화소 (1 ~ 15 / 16) */
        if (!sf && md->nv >= 8) {   /* (0.10.1) 둘레 구가 화면 밖 (시야 네 면 · 눈 뒤) 이면 건너뜀 · 1 픽셀보다 작으면 건너뜀 · lod (현실적인 나무 · 바위) 는 작을수록 간단한 판 */
            if (md->rad <= 0) { double r = 1e-9; for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k]))); md->rad = r; }
            double d[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]}, R = md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2])));
            double cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)}; int out = cc[2] < NEAR3 - R;
            for (int k = 0; k < 4 && !out; k++) if (frPlane(k, cc) < -R * (k < 2 ? frNW : frNH)) out = 1;
            if (!out && cc[2] > R && R * C3f / cc[2] < 0.6) out = 1;
            if (out) { R3_OBJD++; continue; }
            if (cc[2] > NEAR3) T3_PX = R * C3f / cc[2];
            if (md->lod && cc[2] > NEAR3) { double px = R * C3f / cc[2];
                static int noImp = -1; if (noImp < 0) noImp = getenv("JDH_NOIMP") != NULL;
                int impOK = !noImp && fabs(m->rot[0]) < 1e-9 && fabs(m->rot[2]) < 1e-9, fade = GLON && !sf && (o->alpha < 0 || o->alpha >= 255); lpx = px;
                /* (0.10.1) 단계: 0 = 모델 그대로 · 1 = 가운데 (가지 · 잎 판 줄임) · 2 = 그림 (못 쓰면 가장 간단한 모델) — 둘레 ±10 % 는 지금 단계 그대로 (오락가락 않게)
                 *   GL: 단계가 바뀌면 LOD_FADE 동안 옛 단계와 새 단계를 서로 다른 화소에 나눠 그림 (디더 · 툭 바뀌지 않고 차츰 · 깊이는 둘 다 씀) */
                double LPX = LOD_PX * LODK, IPX = IMP_PX * LODK;
                int cur = m->lodCur ? m->lodCur - 1 : px >= LPX ? 0 : px >= IPX ? 1 : 2, tg = cur; double now = R3_NOW;
                if (cur == 0 && px < LPX * 0.9) tg = px < IPX * 0.9 ? 2 : 1;
                else if (cur == 1) { if (px > LPX * 1.1) tg = 0; else if (px < IPX * 0.9) tg = 2; }
                else if (cur == 2 && px > IPX * 1.1) tg = px > LPX * 1.1 ? 0 : 1;
                if (MIRP) {} else if (!m->lodCur) m->lodT0 = -1e9; else if (tg != cur) { m->lodPrev = (unsigned char)cur; m->lodT0 = now; }
                if (!MIRP) m->lodCur = (unsigned char)(tg + 1);
                double fk = fade ? (now - m->lodT0) / LOD_FADE : 1; Model3 *m0 = md, *mlo = md->lod->lod ? md->lod->lod : md->lod;
                if (fk < 1) { int lv = m->lodPrev; dq = (int)floor(fk * 16 + 0.5); dq = dq < 1 ? 1 : dq > 15 ? 15 : dq; LOD_BUSY = 1;
                    if (lv == 2 && impOK) { impB = impGet(m0); if (!impB) mdB = mlo; } else mdB = lv == 0 ? m0 : lv == 1 ? m0->lod : mlo; }
                if (tg == 2) { if (impOK) imp = impGet(m0); md = mlo; } else if (tg == 1) md = m0->lod;
                if (dq && !impB && mdB == md) dq = 0; LODC += imp ? 4 : md->nv; }
        }
        R3_OBJ++;
        if (OJE_RMODE || OJE_EXR > 0) {   /* 그리기 범위 · setExRender 2배 거리: 모델 전체가 밖이면 건너뜀 (둘레 구) */
            if (md->rad <= 0) { double r = 1e-9; for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k]))); md->rad = r; }
            double R = md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2]))), d[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]};
            T3_ND = sqrt(dot3(d, d)) - R;
            if (OJE_EXR > 0 && T3_ND > 2 * OJE_EXR) continue;
            if (OJE_RMODE && OJE_RDIST > 0 && sqrt(dot3(d, d)) - R > OJE_RDIST) continue;
            if (OJE_RMODE == 2) {
                double cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)}; int out = cc[2] < NEAR3 - R;
                for (int k = 0; k < 4 && !out; k++) { double nl = k < 2 ? hypot(C3f, C3W / 2) : hypot(C3f, C3H / 2); if (frPlane(k, cc) < -R * nl) out = 1; }
                if (out) continue;
            }
        }
        if (nCAVES && !md->cave && !noCC && (CAVE_CAM || cave_in(P_[0], P_[1], P_[2]))) {   /* (0.10.1) 동굴 안 물체 · 동굴 안에서 본 물체: 가운데 · 꼭대기가 둘 다 바위에 막히면 건너뜀 */
            if (md->rad <= 0) { double r = 1e-9; for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k]))); md->rad = r; }
            int ck = sgOn && i < SGcap && SGin[i] && !SGdyn[i] && NOCC_ == 0, hid = 0;   /* (0.10.1) 붙박이 물체: 눈이 거리의 0.5 % (+0.25) 넘게 움직였거나 (가려짐 8 · 보임 4) 프레임 지나야 다시 광선 — 숲 터널에서 나무 수천 개가 매 프레임 광선 두 개씩 쏘던 것 */
            if (ck && SGcf[i] > TER_FRAME - (SGcb[i] ? 8 : 4)) { double dx = C3E[0] - SGce[i][0], dy = C3E[1] - SGce[i][1], dz = C3E[2] - SGce[i][2], ex = P_[0] - C3E[0], ez = P_[2] - C3E[2], tl = 0.25 + 0.005 * sqrt(ex * ex + ez * ez);
                if (dx * dx + dy * dy + dz * dz < tl * tl) hid = SGcb[i]; else ck = 2; } else if (ck) ck = 2;
            if (ck != 1) { double top[3] = {P_[0], P_[1] + md->rad * fabs(s[1]), P_[2]}; hid = cave_blocked(C3E, P_) && cave_blocked(C3E, top);
                if (ck == 2) { SGcb[i] = (unsigned char)hid; SGcf[i] = TER_FRAME - (i & 3); SGce[i][0] = (float)C3E[0]; SGce[i][1] = (float)C3E[1]; SGce[i][2] = (float)C3E[2]; } }
            if (hid) { R3_OBJD++; continue; }
        }
        if (nTERS && !GLON) {   /* (0.10.1) 언덕 뒤로 완전히 가려진 모델 — 깊이 버퍼가 없어 지형을 먼저 그리므로 건너뜀 */
            if (md->rad <= 0) { double r = 1e-9; for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k]))); md->rad = r; }
            if (!md->cave && !(nCAVES && cave_in(P_[0], P_[1], P_[2])) && terHides(P_, md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2]))))) continue;   /* (0.10.1) 동굴 조각 · 동굴 안 물체는 언덕 가림을 하지 않음 */
        }
        if (dq) {   /* (0.10.1) LOD 디더 전환: 먼 단계를 나머지 화소에 먼저 (붙박이로 못 그리면 전환 없이 가운데에서 바꿈) */
            static int skyEnvD = -1; if (skyEnvD < 0) skyEnvD = getenv("JDH_CAVESKY") != NULL;
            T3_DF = (signed char)-dq;
            if (impB) { double px0 = T3_PX; T3_GROUND = -1; T3_WS = 0; T3_RTR = 0; T3_PX = 0; IMP_M = m; impDraw(impB, P_, s, m->rot[1] * D2R, 255); T3_PX = px0; }
            else if (mdB && !rtModel(o, mdB, m, s, P_, nLO, skyEnvD || nOPX > SPK_NL)) { dq = 0; }
            T3_DF = (signed char)dq;
        }
        if (!imp) { static int skyEnv0 = -1; if (skyEnv0 < 0) skyEnv0 = getenv("JDH_CAVESKY") != NULL;
            static int noRC = -1; if (noRC < 0) noRC = getenv("JDH_NORICACHE") != NULL;
            int rc = !noRC && sgOn && !dq && T3_DF == 0 && i < SGcap && SGin[i] && !SGdyn[i] && rtOK() && !nLO && !OLVX;
            if (rc && i < SGriCap) { SGRi *C = &SGri[i];
                if (C->n && C->md == md && C->bg == RT_BGEN && TER_FRAME - C->f < 8 && ((TER_FRAME + i) & 7)) {   /* 기억한 항목 그대로 */
                    if (nRIT + C->n > capRIT) { while (nRIT + C->n > capRIT) capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
                    memcpy(RIT + nRIT, C->r, sizeof(RItem) * C->n); nRIT += C->n;
                    double R = md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2]))), d[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]}, zf = dot3(d, C3F) + R; if (zf > RZMAX) RZMAX = zf;
                    { double dn = sqrt(dot3(d, d)) - R; if (dn < RZMIN) RZMIN = dn; }
                    if (nRHO >= capRHO) { capRHO = capRHO ? capRHO * 2 : 256; RHO = jb_realloc(RHO, sizeof(RHOe) * capRHO); } RHO[nRHO].o = o; RHO[nRHO].md = md; nRHO++; RT_NM++;
                    ctC = 2; continue; } }
            int r0 = nRIT;
            if (rtModel(o, md, m, s, P_, nLO, skyEnv0 || nOPX > SPK_NL)) { ctC = 2;
                if (rc) { int nn = nRIT - r0, tx = 0; for (int q = r0; q < nRIT; q++) if (RIT[q].t) tx = 1;   /* 텍스쳐 있는 모델은 기억하지 않음 (텍스쳐가 바뀌거나 지워질 수 있음) */
                    if (!tx && nn > 0 && nn <= 16) {
                        if (SGriCap < SGcap) { int oc = SGriCap; SGriCap = SGcap; SGri = jb_realloc(SGri, sizeof(SGRi) * SGriCap); memset(SGri + oc, 0, sizeof(SGRi) * (SGriCap - oc)); }
                        SGRi *C = &SGri[i]; if (C->cap < nn) { C->cap = nn; C->r = jb_realloc(C->r, sizeof(RItem) * nn); }
                        memcpy(C->r, RIT + r0, sizeof(RItem) * nn); C->n = nn; C->md = md; C->f = TER_FRAME; C->bg = RT_BGEN; } }
                continue; } }
        if (imp) { ctC = 1; CT_N[1]++; T3_GROUND = -1; T3_WS = 0; T3_RTR = 0; T3_PX = 0; IMP_M = m;
            if (sgOn && !dq && T3_DF == 0 && (o->alpha < 0 || o->alpha >= 255) && GLON && impOcta() && impBatchOn()) sgImpRec(i, imp, o, P_);
            impDraw(imp, P_, s, m->rot[1] * D2R, o->alpha >= 0 ? o->alpha : 255); continue; }
        ctC = 2; CT_N[2]++; for (int k_ = 0; k_ < md->np; k_++) CT_N[3] += md->p[k_].ntri;
        double rx = m->rot[0] * D2R, ry = m->rot[1] * D2R, rz = m->rot[2] * D2R, cx = cos(rx), sx_ = sin(rx), cy = cos(ry), sy_ = sin(ry), cz = cos(rz), sz_ = sin(rz);
        static double (*WB)[3], (*CB)[3]; static int *VCB, capWB;   /* 모델마다 malloc 하지 않고 다시 씀 */
        if (md->nv > capWB) { capWB = md->nv + 256; WB = jb_realloc(WB, sizeof(double) * 3 * capWB); CB = jb_realloc(CB, sizeof(double) * 3 * capWB); VCB = jb_realloc(VCB, sizeof(int) * capWB); }
        double (*W0)[3] = WB, (*Cm0)[3] = CB, (*W)[3] = W0, (*Cm)[3] = Cm0;
        int *VC = sf && sf->comp ? VCB : NULL;   /* 갈라진 소프트바디: 꼭짓점마다 조각 → 두 조각에 걸친 삼각형은 그 가운데의 조각으로 꼭짓점을 다시 셈 (금이 생기지 않게) */
        XF3 xf = {{s[0], s[1], s[2]}, {P_[0], P_[1], P_[2]}, cos(m->rot[0] * D2R), sin(m->rot[0] * D2R), cos(m->rot[1] * D2R), sin(m->rot[1] * D2R), cos(m->rot[2] * D2R), sin(m->rot[2] * D2R)};
        double Wx[3][3], Cx[3][3];
        for (int k = 0; k < md->nv; k++) {   /* 크기 → Z → X → Y 로 돌림 → 위치 */
            double x = md->v[k][0], y = md->v[k][1], z = md->v[k][2], t;
            if (sf) { double q[3] = {(x - sf->lo[0]) / sf->ext[0], (y - sf->lo[1]) / sf->ext[1], (z - sf->lo[2]) / sf->ext[2]}, d[3]; if (VC) { VC[k] = soft_comp(sf, q); soft_at_c(sf, q, VC[k], d); } else soft_at(sf, q, d); x += d[0] * sf->ext[0]; y += d[1] * sf->ext[1]; z += d[2] * sf->ext[2]; }
            x *= s[0]; y *= s[1]; z *= s[2];
            t = x * cz - y * sz_; y = x * sz_ + y * cz; x = t;
            t = y * cx - z * sx_; z = y * sx_ + z * cx; y = t;
            t = x * cy + z * sy_; z = -x * sy_ + z * cy; x = t;
            W[k][0] = x + P_[0]; W[k][1] = y + P_[1]; W[k][2] = z + P_[2];
            double d[3] = {W[k][0] - C3E[0], W[k][1] - C3E[1], W[k][2] - C3E[2]};
            Cm[k][0] = dot3(d, C3R); Cm[k][1] = dot3(d, C3U); Cm[k][2] = dot3(d, C3F);
        }
        int mirror = (s[0] < 0) ^ (s[1] < 0) ^ (s[2] < 0);   /* 크기가 음수인 축이 홀수면 앞뒤가 뒤집힘 */
        /* 바닥: 꼭짓점이 모두 같은 높이인 모델 (setPlane · 평평한 메쉬) 을 눈이 위에서 볼 때 — 깊이 버퍼가 없으므로 바닥은 그 위의 것보다 먼저 그림 (닿은 물체 아랫부분이 가려지지 않게) */
        T3_GROUND = -1; T3_WS = 0; for (int k = 0; k < nWAT; k++) if (WMD[k] == md) T3_WS = 1;
#ifndef JB_WASM
        T3_RTR = (m->rtr || m->metal > 0) && (GLON || dbOn()) && !MIRP && OPX_SHADER;   /* (0.10.2) 금속도 이 길로 — 화소마다 반사 (거울) */
#else
        T3_RTR = (m->rtr || m->metal > 0) && GLON && !MIRP && OPX_SHADER;   /* HTML: WebGL2 (jbw.mjs rt) */
#endif
        T3_BL = m->blend ? 1 : 0; if (T3_BL) T3_RTR = 0;   /* (0.10.2) opx.setObjBlend = 색 더해 섞기 (발광처럼 · 뒤가 비침) */
        static int skyEnv = -1; if (skyEnv < 0) skyEnv = getenv("JDH_CAVESKY") != NULL;   /* 동굴 하늘빛 어둠 = optix 빛을 쓸 때만 (opx.setLight) · JDH_CAVESKY=1 = 개발용으로 늘 켬 */
        int skyOn = skyEnv || nOPX > SPK_NL;
        DYNON = 1; float ovis[OPX_MAX], *ovp = NULL; const float *opl = NULL; const unsigned long long *svm = NULL;   /* optix: 동굴 조각 = 꼭짓점마다 빛 (캐시) · 물체 = setRayTrace 면 꼭짓점마다 빛 보임 비트 (캐시) */
        if (nOLV) { if (OPX_RT && !sf) { double R2 = md->rad * md->rad * dot3(s, s); int nearL = 0;
                for (int L = 0; L < nOLV && !nearL; L++) { double d[3] = {OLV[L].p[0] - P_[0], OLV[L].p[1] - P_[1], OLV[L].p[2] - P_[2]}, r = sqrt(OLV[L].r2) + sqrt(R2); if (dot3(d, d) < r * r) nearL = 1; }
                if (nearL) { double h[10] = {P_[0], P_[1], P_[2], s[0], s[1], s[2], m->rot[0], m->rot[1], m->rot[2], (double)(size_t)md}; unsigned k = SHKEY; const unsigned char *b = (const unsigned char *)h; for (size_t q = 0; q < sizeof h; q++) k = (k ^ b[q]) * 16777619u; k |= 1;
                    if (!m->svm || m->svN != md->nv || m->svKey != k) { double t0s = perf_now(); if (m->svN != md->nv) { free(m->svm); m->svm = jb_alloc(sizeof(unsigned long long) * (md->nv ? md->nv : 1)); m->svN = md->nv; }
                        int smN = m->smo > 0 && md->p[0].nrm && !m->rot[0] && !m->rot[1] && !m->rot[2] && s[0] && s[1] && s[2]; opxVisAll(md, W, s, smN, m->svm);
                        m->svKey = k; m->svEvt = REVN; DBG_SV++; m->slcKey = 0; DBG_T[1] += perf_now() - t0s; }
                    else if (m->svEvt != REVN) { unsigned k0_ = k;   /* 바뀐 가리개 둘레를 지나는 꼭짓점 · 빛만 다시 (빛 RGB 캐시도 그 꼭짓점만) */
                        int full = 0, chg = 0;
                        int smE = m->smo > 0 && md->p[0].nrm && !m->rot[0] && !m->rot[1] && !m->rot[2] && s[0] && s[1] && s[2]; if (smE) m3vn(md); m3uq(md);   /* 무리 (같은 자리) 마다 광선 한 번 */
                        for (int r = 0; r < md->nv && !full; r++) { if (md->uq[r] != r) continue; const int *g = md->uqL + md->uqS[r]; int ng = md->uqS[r + 1] - md->uqS[r];
                          for (int L = 0; L < nOLV; L++) { double d[3] = {OLV[L].p[0] - W[r][0], OLV[L].p[1] - W[r][1], OLV[L].p[2] - W[r][2]}; if (dot3(d, d) > OLV[L].r2) continue;
                            int h = rtEvHits(m->svEvt, OLV[L].p, W[r]); if (h < 0) { full = 1; break; } if (!h) continue;
                            double dl = sqrt(dot3(d, d)) + 1e-12, a2[3]; for (int q = 0; q < 3; q++) a2[q] = W[r][q] + d[q] / dl * 0.08;
                            int sh = opxShadow(&OLV[L], a2);
                            for (int k = 0; k < ng; k++) { int v = g[k]; int fc = !smE || d[0] * md->vn[v][0] / s[0] + d[1] * md->vn[v][1] / s[1] + d[2] * md->vn[v][2] / s[2] > 0;
                              unsigned long long nb = !sh && fc ? m->svm[v] | (1ull << L) : m->svm[v] & ~(1ull << L);
                              if (nb != m->svm[v]) { m->svm[v] = nb; chg = 1;
                                if (m->slc && m->slcKey == k0_ && md->vn) { double lc3[3] = {0, 0, 0}, nv3[3] = {md->vn[v][0], md->vn[v][1], md->vn[v][2]}; float vb[OPX_MAX]; for (int L2 = 0; L2 < nOLV; L2++) vb[L2] = (float)((m->svm[v] >> L2) & 1); opxAdd(W[v], nv3, vb, lc3); for (int q = 0; q < 3; q++) m->slc[v * 3 + q] = (float)lc3[q]; } } } } }
                        if (full) { int smN = m->smo > 0 && md->p[0].nrm && !m->rot[0] && !m->rot[1] && !m->rot[2] && s[0] && s[1] && s[2]; opxVisAll(md, W, s, smN, m->svm); m->slcKey = 0; DBG_SV++; }
                        if (chg) m->dvKey = 0; m->svEvt = REVN; }
                    svm = m->svm; ovp = ovis;
                    DYNON = 0; { double Rr0 = sqrt(R2);   /* 이 물체가 움직이는 가리개의 범위 그림자 안에 들 수 있을 때만 꼭짓점마다 움직이는 가리개를 봄 */
                        for (int y = 0; y < nRDY && !DYNON; y++) for (int L = 0; L < nOLV && !DYNON; L++) { const double *A = OLV[L].p, *Cc = RDY[y].sc; double ab[3] = {P_[0] - A[0], P_[1] - A[1], P_[2] - A[2]}, ac[3] = {Cc[0] - A[0], Cc[1] - A[1], Cc[2] - A[2]}, ll = dot3(ab, ab), t = ll > 1e-12 ? fmax(0, fmin(1, dot3(ac, ab) / ll)) : 0, e[3] = {ac[0] - ab[0] * t, ac[1] - ab[1] * t, ac[2] - ab[2] * t};
                            if (dot3(e, e) < (RDY[y].sr + Rr0) * (RDY[y].sr + Rr0)) DYNON = 1; } }
                    if (m->smo > 0 && md->p[0].nrm) {   /* 부드러운 음영: 꼭짓점마다 빛 RGB 캐시 — 움직이는 가리개가 빛 → 이 물체 사이에 올 수 있을 때만 매 프레임 */
                        int dyn = 0; double Rr = sqrt(R2); unsigned long long lmask = 0;   /* 범위 그림자가 이 물체에 닿을 수 있는 빛만 */
                        for (int y = 0; y < nRDY; y++) for (int L = 0; L < nOLV; L++) { if ((lmask >> L) & 1) continue; const double *A = OLV[L].p, *Cc = RDY[y].sc; double ab[3] = {P_[0] - A[0], P_[1] - A[1], P_[2] - A[2]}, ac[3] = {Cc[0] - A[0], Cc[1] - A[1], Cc[2] - A[2]}, ll = dot3(ab, ab), t = ll > 1e-12 ? fmax(0, fmin(1, dot3(ac, ab) / ll)) : 0, e[3] = {ac[0] - ab[0] * t, ac[1] - ab[1] * t, ac[2] - ab[2] * t};
                            if (dot3(e, e) < (RDY[y].sr + Rr) * (RDY[y].sr + Rr)) { dyn = 1; lmask |= 1ull << L; } }
                        m3vn(md);
                        int noRot = !m->rot[0] && !m->rot[1] && !m->rot[2] && s[0] > 0 && s[1] > 0 && s[2] > 0;   /* 돌린 모델: 법선을 돌려야 해서 캐시 안 씀 */
                        if (noRot) {
                            if (!m->slc || m->slcKey != k || m->svN != md->nv) {   /* 멈춘 가리개만의 빛 (캐시) [0, nv) · 이 프레임 빛 [nv, 2nv) */
                                if (!m->slc || m->svN != md->nv) { free(m->slc); m->slc = jb_alloc(sizeof(float) * 6 * (md->nv ? md->nv : 1)); }
                                for (int v = 0; v < md->nv; v++) { double lc3[3] = {0, 0, 0}, nv3[3] = {md->vn[v][0], md->vn[v][1], md->vn[v][2]}; float vb[OPX_MAX];
                                    for (int L = 0; L < nOLV; L++) vb[L] = (float)((m->svm[v] >> L) & 1); opxAdd(W[v], nv3, vb, lc3); for (int q = 0; q < 3; q++) m->slc[v * 3 + q] = (float)lc3[q]; }
                                m->slcKey = k; DBG_SL++; }
                            opl = m->slc;
                            if (dyn) { float *F = m->slc + 3 * md->nv; unsigned dk = (DYNGEN ^ k ^ m->slcKey * 0x85ebca6bu ^ (unsigned)(lmask * 0x9e3779b97f4a7c15ull >> 32)) | 1;   /* 움직이는 가리개: 미리 잡은 범위의 그림자에 걸리는 꼭짓점만 (목록은 범위가 바뀔 때만 다시) */
                                double t0d = perf_now();
                                if (m->dvKey != dk) { DBG_DV++; m->ndvl = 0; memcpy(F, m->slc, sizeof(float) * 3 * md->nv);   /* 목록 = (꼭짓점, 빛, 그 빛의 세기) — 빛 → 꼭짓점 선분이 미리 잡은 범위를 지나고 멈춘 것엔 안 막힌 짝만 */
                                    m3uq(md);   /* 같은 자리 무리마다 선분 시험 한 번 · 목록에서 무리의 첫 짝에 표시 (256) — 프레임마다 광선도 무리마다 한 번 */
                                    for (int r = 0; r < md->nv; r++) { if (md->uq[r] != r) continue; const int *g = md->uqL + md->uqS[r]; int ng = md->uqS[r + 1] - md->uqS[r];
                                        unsigned long long gm = 0; for (int k2 = 0; k2 < ng; k2++) gm |= m->svm[g[k2]]; gm &= lmask; if (!gm) continue;
                                        for (int L = 0; L < nOLV; L++) { if (!(gm >> L & 1)) continue; const double *A = OLV[L].p; double ab[3] = {W[r][0] - A[0], W[r][1] - A[1], W[r][2] - A[2]}, ll = dot3(ab, ab); if (ll > OLV[L].r2) continue;
                                            int hit = 0; for (int y = 0; y < nRDY && !hit; y++) { double ac[3] = {RDY[y].sc[0] - A[0], RDY[y].sc[1] - A[1], RDY[y].sc[2] - A[2]}, t = fmax(0, fmin(1, dot3(ac, ab) / (ll + 1e-12))), e[3] = {ac[0] - ab[0] * t, ac[1] - ab[1] * t, ac[2] - ab[2] * t};
                                                if (dot3(e, e) < RDY[y].sr * RDY[y].sr) hit = 1; }
                                            if (!hit) continue; int first = 1;
                                            for (int k2 = 0; k2 < ng; k2++) { int v = g[k2]; if (!(m->svm[v] >> L & 1)) continue; double nv3[3] = {md->vn[v][0], md->vn[v][1], md->vn[v][2]};
                                                if (ab[0] * nv3[0] / s[0] + ab[1] * nv3[1] / s[1] + ab[2] * nv3[2] / s[2] >= 0) continue;   /* 빛을 등짐 (ab = 빛 → 꼭짓점) */
                                                double f = opxF(&OLV[L], W[v], nv3); if (f < 0.002) continue;
                                                if (m->ndvl == m->cdvl) { m->cdvl = m->cdvl ? m->cdvl * 2 : 256; m->dvl = jb_realloc(m->dvl, sizeof(int) * 2 * m->cdvl); m->dvf = jb_realloc(m->dvf, sizeof(float) * m->cdvl); }
                                                m->dvl[2 * m->ndvl] = v; m->dvl[2 * m->ndvl + 1] = L | (first ? 256 : 0); m->dvf[m->ndvl++] = (float)f; first = 0; } } }
                                    m->dvKey = dk; }
                                for (int i2 = 0; i2 < m->ndvl; i2++) { int v = m->dvl[2 * i2]; memcpy(F + v * 3, m->slc + v * 3, sizeof(float) * 3); }   /* 지난 프레임에 뺀 것 되돌림 */
                                int blk = 0;
                                for (int i2 = 0; i2 < m->ndvl; i2++) { int v = m->dvl[2 * i2], L = m->dvl[2 * i2 + 1] & 255;   /* 지금 공 둘레 → 삼각형 순으로 막히면 그 빛만 뺌 (같은 자리 무리는 첫 짝에서 한 번) */
                                    if (m->dvl[2 * i2 + 1] & 256) { blk = 0; const double *A = OLV[L].p; double aw[3] = {W[v][0] - A[0], W[v][1] - A[1], W[v][2] - A[2]}, ww = dot3(aw, aw) + 1e-12; int nr_ = 0;   /* sqrt 없이 지금 공 둘레와 선분 거리 */
                                      for (int y = 0; y < nRDY && !nr_; y++) { double ac[3] = {RDY[y].c[0] - A[0], RDY[y].c[1] - A[1], RDY[y].c[2] - A[2]}, t = dot3(ac, aw); if (t < 0) t = 0; if (t > ww) t = ww; double tt = t / ww, e[3] = {ac[0] - aw[0] * tt, ac[1] - aw[1] * tt, ac[2] - aw[2] * tt}; if (dot3(e, e) < RDY[y].r * RDY[y].r) nr_ = 1; }
                                      if (nr_) { double a2[3], d[3] = {-aw[0], -aw[1], -aw[2]}, dl = sqrt(ww); for (int q = 0; q < 3; q++) a2[q] = W[v][q] + d[q] / dl * 0.08; blk = rtDyn(A, a2); } }
                                    if (blk) for (int q = 0; q < 3; q++) F[v * 3 + q] -= m->dvf[i2] * (float)OLV[L].c[q]; }
                                DBG_PL += m->ndvl; DBG_T[0] += perf_now() - t0d; opl = F; } }
                    } } } }
        float *mdSky = skyOn ? md->sky : NULL;
        double skyO = !skyOn || md->cave ? 1 : nCAVES ? cave_sky_at(P_[0], P_[1], P_[2]) : 1; if (skyO < 0.04) skyO = 0.04;   /* (0.10.1) 동굴 안 물체: 그 자리의 하늘빛만큼 해 · 둘레 빛 */
        if (md->cave) T3_GROUND = GLON ? -1 : -3;   /* 동굴 = 지형 층 (기본 그리기 · 지형과 깊이로 섞임) */
        else if (md->nv >= 3) {
            double y0 = W[0][1], y1 = y0, x0 = W[0][0], x1 = x0, z0 = W[0][2], z1 = z0;
            for (int k = 1; k < md->nv; k++) { y0 = fmin(y0, W[k][1]); y1 = fmax(y1, W[k][1]); x0 = fmin(x0, W[k][0]); x1 = fmax(x1, W[k][0]); z0 = fmin(z0, W[k][2]); z1 = fmax(z1, W[k][2]); }
            /* (0.9.8) 얇은 판 (setCube 바닥 · 납작한 그림자 원판) 도 바닥 — 두께가 가로 · 깊이의 2% 이하 · 0.25 이하면 윗면 높이 (y1) 의 바닥으로 */
            double th = y1 - y0, sp = fmin(x1 - x0, z1 - z0);
            if ((th <= 1e-4 * (1 + fabs(y0)) || (th <= 0.02 * sp && th <= 0.25)) && C3E[1] > y1) {
                int g = -1; for (int k = 0; k < nG3; k++) if (fabs(G3[k] - y1) <= 1e-4 * (1 + fabs(y1))) g = k;
                if (g < 0 && nG3 < 64) { G3[nG3] = y1; g = nG3++; }
                T3_GROUND = g;
            }
            else if (md->liq && !GLON && C3E[1] > md->liqY) {   /* (0.10.1) 기본 그리기: 입자 액체 = 가장 낮은 입자 높이의 바닥 층 (삼각형은 바닥 아님 · 그 아래 물체가 먼저) */
                double lv = md->liqY; int g = -1; for (int k = 0; k < nG3; k++) if (fabs(G3[k] - lv) <= 1e-4 * (1 + fabs(lv))) g = k; if (g < 0 && nG3 < 64) { G3[nG3] = lv; nG3++; }
            }
            else if (T3_WS && !GLON) {   /* (0.10.1) 기본 그리기: setClarity 액체 = 수면 높이의 바닥 (지형 물가가 수면 위에 그려짐 · 깊이 버퍼가 없으므로) */
                double lv = 0; for (int k = 0; k < nWAT; k++) if (WMD[k] == md) lv = WAT[k][4];
                if (C3E[1] > lv) { int g = -1; for (int k = 0; k < nG3; k++) if (fabs(G3[k] - lv) <= 1e-4 * (1 + fabs(lv))) g = k; if (g < 0 && nG3 < 64) { G3[nG3] = lv; g = nG3++; } T3_GROUND = g; }
            }
        }
        for (int pi = 0; pi < md->np; pi++) {
            Part3 *pt = &md->p[pi]; Obj *fo = m->vf ? m->vf[pi] : pi < m->nf ? faceObj(m, pi) : NULL;
            if (fo && (fo->off || fo->alpha == 0)) continue;
            const char *hex = fo && !md->own ? fo->color : pt->color[0] ? pt->color : o->color;
            int al = fo && fo->alpha >= 0 ? fo->alpha : 255; if (o->alpha >= 0) al = al * o->alpha / 255;
            int r, g, b; hexRGB(hex, &r, &g, &b);
            if (T3_RTR && !m->rtr) {   /* 거울 금속: 흡수 자리 = −1 (표시) · 몸 색 자리 = 금속 색 · 알파 자리 = 반사율 */
                T3_SG = MIRON && mirIn(o) ? -2 : -1; T3_A0 = (int)lrint(fmin(1, m->metal) * 255); for (int q = 0; q < 3; q++) T3_BC[q] = (unsigned char)fmin(255, m->metalC[q] * 255); }
            else if (T3_RTR) { double L0 = fmax(1e-3, md->rad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2])))); T3_SG = (float)(-log(1 - fmin(al, 247) / 255.0) / L0); T3_A0 = al; T3_IOR = m->ior > 0 ? m->ior : 1.4f;
                double li = CAM3.amb + (1 - CAM3.amb) * 0.65; T3_BC[0] = (unsigned char)fmin(255, r * li); T3_BC[1] = (unsigned char)fmin(255, g * li); T3_BC[2] = (unsigned char)fmin(255, b * li); }   /* 산란 색 = 몸 색 × 고른 빛 (면 방향과 상관없이) */
            double uvm[8]; SDL_Texture *tex = md->own ? NULL : faceTex(fo, uvm);
            T3_FR = tex && fo && fo->tex.path && !strncmp(fo->tex.path, "terra/", 6) ? 2 : 0;   /* 내장 텍스쳐 (잎 · 껍질 = 투명 / 불투명뿐) */
            int smP = m->smo > 0 && pt->nrm && !sf;   /* (0.9.8) 부드러운 음영 (oje.setSmooth · setShape) — 꼭짓점마다 빛을 재서 삼각형 안을 섞음 */
            double pc[3] = {0, 0, 0};   /* 광원은 면 (부분) 가운데에서 잼 — 삼각형마다 재면 같은 면에 금이 보임 */
            if ((nLO || nOLV) && pt->ntri) { for (int ti = 0; ti < pt->ntri; ti++) for (int q = 0; q < 3; q++) for (int a = 0; a < 3; a++) pc[a] += W[pt->t[ti][q]][a]; for (int a = 0; a < 3; a++) pc[a] /= 3.0 * pt->ntri; }
            for (int ti = 0; ti < pt->ntri; ti++) {
                int ia = pt->t[ti][0], ib = pt->t[ti][1], ic = pt->t[ti][2];
                double (*W)[3] = W0, (*Cm)[3] = Cm0;
                if (VC && sf->cgone && VC[ia] == VC[ib] && VC[ia] == VC[ic] && sf->cgone[VC[ia]]) continue;   /* 사라진 조각 (setDebrisLife) */
                if (VC && (VC[ia] != VC[ib] || VC[ia] != VC[ic])) {   /* 두 조각에 걸친 삼각형: 가운데 자리의 조각 하나로 세 꼭짓점을 다시 셈 */
                    double q[3]; for (int a = 0; a < 3; a++) q[a] = ((md->v[ia][a] + md->v[ib][a] + md->v[ic][a]) / 3 - sf->lo[a]) / sf->ext[a];
                    int cc = soft_comp(sf, q), ix[3] = {ia, ib, ic}; if (sf->cgone && sf->cgone[cc]) continue;
                    for (int e = 0; e < 3; e++) {
                        const double *v = md->v[ix[e]]; double qq[3], d[3]; for (int a = 0; a < 3; a++) qq[a] = (v[a] - sf->lo[a]) / sf->ext[a];
                        soft_at_c(sf, qq, cc, d); xf3(&xf, v[0] + d[0] * sf->ext[0], v[1] + d[1] * sf->ext[1], v[2] + d[2] * sf->ext[2], Wx[e], Cx[e]);
                    }
                    W = Wx; Cm = Cx; ia = 0; ib = 1; ic = 2;
                }
                if (mirror) { int q = ib; ib = ic; ic = q; }
                double e1[3] = {W[ib][0] - W[ia][0], W[ib][1] - W[ia][1], W[ib][2] - W[ia][2]}, e2[3] = {W[ic][0] - W[ia][0], W[ic][1] - W[ia][1], W[ic][2] - W[ia][2]}, nn[3];
                cross3(e1, e2, nn);
                double toE[3] = {C3E[0] - W[ia][0], C3E[1] - W[ia][1], C3E[2] - W[ia][2]};
                if (dot3(nn, toE) <= 0) {   /* 뒷면 (정규화 전에 — 방향만 봄) */
                    if (T3_RTR && m->rtr) {   /* (0.10.2) 사실적 투명: 뒷면 = 두께 (빛 계산 없음) · 거울 금속은 앞면만 */
                        CV A, B, Cv; memset(&A, 0, sizeof A); memset(&B, 0, sizeof B); memset(&Cv, 0, sizeof Cv); memcpy(A.c, Cm[ia], sizeof A.c); memcpy(B.c, Cm[ib], sizeof B.c); memcpy(Cv.c, Cm[ic], sizeof Cv.c);
                        SDL_Color c0 = {0, 0, 0, 255}; int sm0 = T3_SM, ws0 = T3_WS; T3_SM = 0; T3_WS = 0; T3_RTB = 1; triEmit(A, B, Cv, c0, NULL, NULL); T3_RTB = 0; T3_SM = sm0; T3_WS = ws0;
                    }
                    continue;
                }
                norm3(nn);
                if (OJE_EXR > 0 && triDist2(C3E, W[ia], W[ib], W[ic]) > 4 * OJE_EXR * OJE_EXR) continue;   /* 흐림 거리 2배 밖 = 안 보임 */
                if (OJE_RMODE) {   /* range: 눈에서 거리 안의 폴리곤만 · watchable: 화면 (시야) 안에 걸친 폴리곤만 (+ 거리) */
                    if (OJE_RDIST > 0 && triDist2(C3E, W[ia], W[ib], W[ic]) > OJE_RDIST * OJE_RDIST) continue;
                    if (OJE_RMODE == 2) {
                        int out = Cm[ia][2] < NEAR3 && Cm[ib][2] < NEAR3 && Cm[ic][2] < NEAR3;
                        for (int k = 0; k < 4 && !out; k++) out = frPlane(k, Cm[ia]) < 0 && frPlane(k, Cm[ib]) < 0 && frPlane(k, Cm[ic]) < 0;
                        if (out) continue;
                    }
                }
                double lit = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)); lit *= mdSky ? fmax(0.04, (mdSky[pt->t[ti][0]] + mdSky[pt->t[ti][1]] + mdSky[pt->t[ti][2]]) / 3) : skyO; double lc[3] = {lit, lit, lit};
                if (nLO) {
                    const double *ctr = pc;
                    for (int L = 0; L < nLO; L++) {
                        Obj *lo = LO[L]; if (lo == o) continue;
                        double d[3] = {lo->pos[0] - ctr[0], lo->pos[1] - ctr[1], lo->m3->z - ctr[2]}, dd = dot3(d, d), dl_ = sqrt(dd);
                        double f = dl_ < 1e-9 ? 1 : fmax(0, dot3(nn, d) / dl_); f *= lo->m3->lightK / (1 + dd / 16);
                        for (int q = 0; q < 3; q++) lc[q] += f * lo->m3->lightC[q];
                    }
                }
                if (opl) { for (int q = 0; q < 3; q++) lc[q] += (opl[pt->t[ti][0] * 3 + q] + opl[pt->t[ti][1] * 3 + q] + opl[pt->t[ti][2] * 3 + q]) / 3; }
                else if (nOLV) { if (svm) for (int L = 0; L < nOLV; L++) ovis[L] = (opxVb(svm, pt->t[ti][0], L, W[pt->t[ti][0]]) + opxVb(svm, pt->t[ti][1], L, W[pt->t[ti][1]]) + opxVb(svm, pt->t[ti][2], L, W[pt->t[ti][2]])) / 3;
                    opxAdd(pc, nn, ovp, lc);
                }
                double gk = fo && fo->m3 && fo->m3->glow > 0 ? fo->m3->glow : m->glow; const double *gc = fo && fo->m3 && fo->m3->glow > 0 ? fo->m3->glowC : m->glowC;
                if (m->fluo > 0) for (int q = 0; q < 3; q++) lc[q] = lc[q] * (1 - m->fluo) + m->fluo;   /* (0.10.2) 형광: 빛 · 그늘 없이 제 색 그대로 */
                double cr = r * lc[0] + 255 * gk * gc[0], cg = g * lc[1] + 255 * gk * gc[1], cb = b * lc[2] + 255 * gk * gc[2];
                if (m->metal > 0 && !T3_RTR) { double P3[3] = {(W[ia][0] + W[ib][0] + W[ic][0]) / 3, (W[ia][1] + W[ib][1] + W[ic][1]) / 3, (W[ia][2] + W[ib][2] + W[ic][2]) / 3}, bs[3] = {cr, cg, cb}, mo[3]; metalCol(m, P3, nn, bs, mo); cr = mo[0]; cg = mo[1]; cb = mo[2]; }
                int alT = al;
                if (md->wat && WATSH && al < 255) {   /* (0.10.2) 물: 비스듬히 볼수록 덜 비침 (프레넬 · 슐리크) · 거품은 안 비침 */
                    double vv[3] = {C3E[0] - (W[ia][0] + W[ib][0] + W[ic][0]) / 3, C3E[1] - (W[ia][1] + W[ib][1] + W[ic][1]) / 3, C3E[2] - (W[ia][2] + W[ib][2] + W[ic][2]) / 3}; norm3(vv);
                    double fr = watFres(fabs(dot3(nn, vv)), md->wf0 > 0 ? md->wf0 : 0.02), fo = pt->fm ? fmax(pt->fm[ti][0], fmax(pt->fm[ti][1], pt->fm[ti][2])) : 0; fr = fr + (1 - fr) * 0.5 * fo;
                    alT = (int)(al + (255 - al) * fr);
                }
                SDL_Color col = {(Uint8)fmin(255, cr), (Uint8)fmin(255, cg), (Uint8)fmin(255, cb), (Uint8)alT};
                if (Cm[ia][2] > NEAR3 && Cm[ib][2] > NEAR3 && Cm[ic][2] > NEAR3) {
                    if (nH3 == capH3) { capH3 = capH3 ? capH3 * 2 : 256; H3 = jb_realloc(H3, sizeof(Hit3) * capH3); }
                    Hit3 *ht = &H3[nH3++]; ht->face = fo; ht->model = o; int ix[3] = {ia, ib, ic};
                    for (int q = 0; q < 3; q++) { ht->x[q] = (float)(C3W / 2 + C3f * Cm[ix[q]][0] / Cm[ix[q]][2]); ht->y[q] = (float)(C3H / 2 - C3f * Cm[ix[q]][1] / Cm[ix[q]][2]); }
                    ht->depth = (float)((Cm[ia][2] + Cm[ib][2] + Cm[ic][2]) / 3); ht->lay = T3_GROUND; ht->ymax = (float)fmax(W[ia][1], fmax(W[ib][1], W[ic][1]));
                }
                CV A, B, Cv; A.fo = B.fo = Cv.fo = 0; memcpy(A.c, Cm[ia], sizeof A.c); memcpy(B.c, Cm[ib], sizeof B.c); memcpy(Cv.c, Cm[ic], sizeof Cv.c);
                const float *uv = pt->uv ? pt->uv[ti] : NULL;
                int ka = mirror ? 0 : 0, kb = mirror ? 2 : 1, kc = mirror ? 1 : 2;
                if (smP) {   /* 모서리 법선 → 세계 (크기로 나눈 뒤 모델과 같은 차례로 돌림) → 빛 */
                    CV *cvp[3] = {&A, &B, &Cv}; int kk[3] = {ka, kb, kc}, wi[3] = {ia, ib, ic};
                    for (int q = 0; q < 3; q++) {
                        const float *N = pt->nrm[ti] + kk[q] * 3; double x = N[0] / (fabs(s[0]) > 1e-12 ? s[0] : 1e-12), y = N[1] / (fabs(s[1]) > 1e-12 ? s[1] : 1e-12), z = N[2] / (fabs(s[2]) > 1e-12 ? s[2] : 1e-12), t;
                        t = x * xf.cz - y * xf.sz; y = x * xf.sz + y * xf.cz; x = t;
                        t = y * xf.cx - z * xf.sx; z = y * xf.sx + z * xf.cx; y = t;
                        t = x * xf.cy + z * xf.sy; z = -x * xf.sy + z * xf.cy; x = t;
                        double vn[3] = {x, y, z}; norm3(vn);
                        if (dot3(vn, nn) < 0) { vn[0] = -vn[0]; vn[1] = -vn[1]; vn[2] = -vn[2]; }
                        double li = (CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(vn, CAM3.light))) * (mdSky ? fmax(0.04, mdSky[pt->t[ti][kk[q]]]) : skyO), l3[3] = {li, li, li};
                        for (int L = 0; L < nLO; L++) {
                            Obj *lo = LO[L]; if (lo == o) continue; const double *wp = W[wi[q]];
                            double d[3] = {lo->pos[0] - wp[0], lo->pos[1] - wp[1], lo->m3->z - wp[2]}, dd = dot3(d, d), dl_ = sqrt(dd);
                            double f = dl_ < 1e-9 ? 1 : fmax(0, dot3(vn, d) / dl_); f *= lo->m3->lightK / (1 + dd / 16);
                            for (int qq = 0; qq < 3; qq++) l3[qq] += f * lo->m3->lightC[qq];
                        }
                        if (opl) for (int qq = 0; qq < 3; qq++) l3[qq] += opl[wi[q] * 3 + qq];
                        else if (nOLV) { if (svm) for (int L = 0; L < nOLV; L++) ovis[L] = opxVb(svm, wi[q], L, W[wi[q]]); opxAdd(W[wi[q]], vn, ovp, l3); }
                        if (md->wat && WATSH) { double fo = pt->fm ? pt->fm[ti][kk[q]] : 0; watShade(md, W[wi[q]], vn, r, g, b, li, fo, l3); cvp[q]->fo = (float)fo; }   /* (0.10.2) 물: 하늘 반사 (프레넬) + 햇빛 반짝임 */
                        if (m->metal > 0 && !T3_RTR) { double bs[3] = {r * l3[0], g * l3[1], b * l3[2]}, mo[3]; metalCol(m, W[wi[q]], vn, bs, mo); l3[0] = mo[0] / fmax(r, 1); l3[1] = mo[1] / fmax(g, 1); l3[2] = mo[2] / fmax(b, 1); }   /* 금속 = 꼭짓점마다 */
                        if (m->fluo > 0) for (int qq = 0; qq < 3; qq++) l3[qq] = l3[qq] * (1 - m->fluo) + m->fluo;   /* (0.10.2) 형광 */
                        for (int qq = 0; qq < 3; qq++) { cvp[q]->l[qq] = (float)l3[qq]; cvp[q]->wn[qq] = (float)vn[qq]; }
                    }
                    SDL_Color bc = {(Uint8)r, (Uint8)g, (Uint8)b, (Uint8)alT}; col = bc;
                    for (int qq = 0; qq < 3; qq++) T3_GLA[qq] = (float)(255 * gk * gc[qq]);
                    T3_SM = 1; T3_VN = T3_RTR;
                }
                A.u = uv ? uv[ka * 2] : 0; A.v = uv ? uv[ka * 2 + 1] : 0; B.u = uv ? uv[kb * 2] : 0; B.v = uv ? uv[kb * 2 + 1] : 0; Cv.u = uv ? uv[kc * 2] : 0; Cv.v = uv ? uv[kc * 2 + 1] : 0;
                if (tex && uv) {   /* 반복하는 UV (1 을 넘음 · .obj 의 타일 바닥 등): 삼각형마다 0 ~ 1 칸으로 옮기고 넘치는 것은 끝에 맞춤 (SDL 2 는 반복이 없음) */
                    double ku = floor(fmin(A.u, fmin(B.u, Cv.u)) + 1e-6), kv = floor(fmin(A.v, fmin(B.v, Cv.v)) + 1e-6);
                    CV *z3[3] = {&A, &B, &Cv}; for (int q = 0; q < 3; q++) { z3[q]->u = fmax(0, fmin(1, z3[q]->u - ku)); z3[q]->v = fmax(0, fmin(1, z3[q]->v - kv)); }
                }
                T3_YMAX = (float)fmax(W[ia][1], fmax(W[ib][1], W[ic][1]));
                if (md->cave && tex) { double z = (Cm[ia][2] + Cm[ib][2] + Cm[ic][2]) / 3; T3_PX = z > NEAR3 ? md->prm[pi < 3 ? pi : 0] * C3f / z : 0; }   /* (0.10.1) 동굴 = 삼각형마다 밉맵 (그림 한 장이 화면에서 130 · 60 화소보다 작으면 줄인 그림) */
                triEmit(A, B, Cv, col, tex && uv ? tex : NULL, tex && uv ? uvm : NULL);
                T3_SM = 0; T3_VN = 0;
            }
        }
        T3_FR = 0;
        if (VC) fracFaces(o, sf, &xf, T3_GROUND, nLO, LO);
    }
    sparkEmit();
    T3_DF = 0; T3_RTR = 0; T3_BL = 0; R3P[2] = perf_now() - r3p0; r3p0 = perf_now();
    if (!nT3B && !nRIT) { if (nGasQ && !MIRP) gasPass(dl); return; }
    if (nG3) {   /* 층: 바닥 높이를 낮은 것부터 h1 < h2 … — 바닥 k 는 2k + 1 · 그 밖의 삼각형은 2 × (꼭대기가 위에 있는 바닥 수) — 같은 층 안에서만 먼 것부터 */
        int ord[64]; for (int k = 0; k < nG3; k++) ord[k] = k;
        for (int a = 1; a < nG3; a++) for (int b = a; b > 0 && G3[ord[b - 1]] > G3[ord[b]]; b--) { int q = ord[b]; ord[b] = ord[b - 1]; ord[b - 1] = q; }
        int rank[64]; for (int k = 0; k < nG3; k++) rank[ord[k]] = k;
        for (int i = 0; i < nT3B; i++) {
            Tri3 *T = &T3B[i];
            if (T->lay == -2) { T->lay = 0x30000000; continue; }   /* 기체 층 = 맨 나중 */
            T->gd = 0;
            if (GLON) { T->gd = T->lay >= 0; T->lay = 0; continue; }   /* (0.10.1) GL: 깊이 버퍼가 픽셀마다 가림 — 층으로 나누면 물가가 삼각형 모양 (톱니) 이 됨 · 바닥은 조금 뒤로 밀어 (polygon offset) 위에 놓인 것이 이김 */
            if (T->lay >= 0) { T->lay = 3 * rank[T->lay] + 1; continue; }
            int n = 0; for (int k = 0; k < nG3; k++) if (T->ymax > G3[k] + 1e-4 * (1 + fabs(G3[k]))) n++;
            T->lay = T->lay == -3 ? 3 * n - 1 : 3 * n;   /* (0.10.1) 지형 삼각형 = 아래 바닥들 다음 · 물체 전 */
        }
        for (int i = 0; i < nH3; i++) {   /* 누르기도 같은 층 */
            Hit3 *T = &H3[i];
            if (T->lay >= 0) { T->lay = 3 * rank[T->lay] + 1; continue; }
            int n = 0; for (int k = 0; k < nG3; k++) if (T->ymax > G3[k] + 1e-4 * (1 + fabs(G3[k]))) n++;
            T->lay = T->lay == -3 ? 3 * n - 1 : 3 * n;
        }
    } else { for (int i = 0; i < nT3B; i++) T3B[i].gd = 0; for (int i = 0; i < nT3B; i++) T3B[i].lay = T3B[i].lay == -2 ? 0x30000000 : T3B[i].lay == -3 ? -1 : 0; for (int i = 0; i < nH3; i++) H3[i].lay = H3[i].lay == -3 ? -1 : 0; }
    if (getenv("JDH_3D_STATS")) fprintf(stderr, "3D %d\n", nT3B);
    if (ctOn) CT_MS[ctC] += perf_now() - ctT;
    R3P[3] = perf_now() - r3p0;
    { double m0 = perf_now(); triSort(); R3_MS[1] += perf_now() - m0; } (void)0; /* 층 → 깊이 (먼 것 먼저) → 넣은 차례 · 기수 정렬 (88 바이트 구조체 qsort 가 그리기의 절반이었음) */
    if (GLON) { double m0 = perf_now(); glDraw3();
#ifndef JB_WASM
        { static int nf = -1; if (nf < 0) nf = getenv("JDH_FRAMELOG_NOFINISH") != NULL; if (FL_ON > 0 && G.Finish && !nf) G.Finish(); }   /* (0.10.1) NOFINISH = GPU 를 기다리지 않고 기록 (실제 흐름 그대로 · GL 칸은 보내는 시간만) */   /* JDH_FRAMELOG: GPU 가 다 그릴 때까지 기다려 GL 시간 = 실제 GPU 시간 */
#endif
        R3_MS[2] += perf_now() - m0; if (nGasQ && !MIRP) gasPass(dl); return; }
#ifndef JB_WASM
    if (dbOn()) { double m0 = perf_now(); int ok = dbDraw(); R3_MS[2] += perf_now() - m0; if (ok) { if (nGasQ && !MIRP) gasPass(dl); return; } }
#endif
    static SDL_Vertex *VB; static int *IB; static int capVB;
    if (capVB < nT3B * 3) { capVB = nT3B * 3 + 256; VB = jb_realloc(VB, sizeof(SDL_Vertex) * capVB); IB = jb_realloc(IB, sizeof(int) * capVB); for (int i = 0; i < capVB; i++) IB[i] = i; }
    for (int i = 0; i < nT3B; ) {   /* 같은 텍스쳐가 이어지는 동안 한 번에 */
        SDL_Texture *t = T3B[T3O[i]].t; int j = i, n = 0;
        while (j < nT3B && T3B[T3O[j]].t == t) { memcpy(&VB[n], T3B[T3O[j]].v, sizeof(SDL_Vertex) * 3); n += 3; j++; }
        if (t) { SDL_SetTextureColorMod(t, 255, 255, 255); SDL_SetTextureAlphaMod(t, 255); }   /* 3D 면 텍스쳐 = imgTexUp (키운 그림 + 선형) */
        SDL_RenderGeometry(ren, t, VB, n, IB, n);
        i = j;
    }
    if (nGasQ && !MIRP) gasPass(dl);   /* SteamFunk 기체는 물체를 다 그린 뒤 (먼 기체부터) */
}
#ifndef JB_WASM
/* (0.10.2) 소프트웨어 깊이 버퍼 — GLManager 없이 3D 를 CPU 로 칠함: 화소마다 카메라 깊이를 비교해 가까운 것만 (먼 것부터 칠하는 차례가 틀려 벽 · 물가가 깨지던 것)
 *   원근 보정 (1/z 로 색 · UV 보간) · 텍스쳐 쌍선형 · 반투명은 정렬 차례대로 섞되 깊이를 쓰지 않음 · 같은 깊이 (안개 덧칠) 는 통과
 *   가로 띠 (8 줄) 를 번갈아 일꾼에게 — 같은 화소는 한 일꾼만 칠하므로 차례가 지켜짐 · 결과는 미리 곱한 알파 판 하나로 화면에 */
typedef struct { float x[3], y[3], w[3], c[3][4], u[3], v[3], n[3], sg, a0; int y0, y1, op, rt, bl, hv; float vn[3][2]; unsigned char bc[3]; const DbMir *m; float ior; } DbTri;
static DbTri *DBT_; static int DBTcap, DBTn;
static float *DBZ; static uint32_t *DBC; static int DBW, DBH, DBcap, DBNI;
static SDL_Texture *DBTX; static int DBTXW, DBTXH;
/* (0.10.2) 사실적 투명 (opx.setRealTransp) 화소 판: 맨 앞 앞면 (깊이 · 색 · 법선 · 흡수) + 앞면 · 뒷면 깊이 합 / 수 → 두께 = Σ뒤 − Σ앞 (+ 가려진 쪽은 불투명 깊이까지)
 *   삼각형 차례와 상관없이 더하기만 하므로 한 몸 안의 겹친 면 (물줄기 · 수면 이음새) 에 경계 · 접합부 색이 생기지 않음 */
static float *RBw, *RBn, *RFior, *HXr, *HYr, *HXb, *HYb, *HCc;   /* (0.10.2) RB = 맨 앞 뒷면 (깊이 · 방향) · RFior = 앞면 굴절률 · H?r/b = 빨강 · 파랑이 닿은 곳 · HCc = 눈동자 흐림 */
static float *RFw, *RFn, *RFsg, *RFa0, *RSF, *RSB, *RMw, *RMn, *RMsg, *RMa0; static uint32_t *RFc, *RFb, *DBC2, *RMb, *MCB; static int DBPH, DB_GLASS; static float *HX, *HY; static uint32_t *HEC; static int DB_MC; static uint32_t *SAT; static int SATW;   /* (0.10.2) HX/HY = 굴절이 닿은 곳 (2 단계) · SAT = 비칠 색의 누적 합 (확대된 곳은 넓게 섞어 읽음 · 줄무늬 없앰) */   /* MCB = 맨 앞 금속의 반사까지 끝난 색 (1 단계) · DBPH 1 = 그 단계 */   /* RM* = 맨 앞 금속 (유리에 가려져도) — 유리 너머 금속의 반사 */ static float *DBZ2; static unsigned char *RNF, *RNB; static int RFcap, DB_RT;
static inline void dbTex(const DbMir *m, float u, float v, float *o) {
    float fx = u * m->w - 0.5f, fy = v * m->h - 0.5f; int x0 = (int)floorf(fx), y0 = (int)floorf(fy); float ax = fx - x0, ay = fy - y0;
    int x1 = x0 + 1, y1 = y0 + 1; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= m->w) x1 = m->w - 1; if (y1 >= m->h) y1 = m->h - 1; if (x0 >= m->w) x0 = m->w - 1; if (y0 >= m->h) y0 = m->h - 1;
    const unsigned char *p00 = (const unsigned char *)(m->px + (size_t)y0 * m->w + x0), *p10 = (const unsigned char *)(m->px + (size_t)y0 * m->w + x1),
        *p01 = (const unsigned char *)(m->px + (size_t)y1 * m->w + x0), *p11 = (const unsigned char *)(m->px + (size_t)y1 * m->w + x1);
    float w00 = (1 - ax) * (1 - ay), w10 = ax * (1 - ay), w01 = (1 - ax) * ay, w11 = ax * ay;
    for (int k = 0; k < 4; k++) o[k] = (p00[k] * w00 + p10[k] * w10 + p01[k] * w01 + p11[k] * w11) * (1.0f / 255);
}
static inline void dbBlend(uint32_t *px, const float *c, float a) {
    unsigned char *d = (unsigned char *)px; float ia2 = 1 - a;
    d[0] = (unsigned char)(c[0] * a * 255 + d[0] * ia2 + 0.5f); d[1] = (unsigned char)(c[1] * a * 255 + d[1] * ia2 + 0.5f);
    d[2] = (unsigned char)(c[2] * a * 255 + d[2] * ia2 + 0.5f); d[3] = (unsigned char)(a * 255 + d[3] * ia2 + 0.5f);
}
/* 단계: 1 = 불투명 · 2 = 사실적 투명 모으기 · 3 = 반투명 (투명체 앞면 뒤) · 5 = 반투명 (투명체 앞면 앞) */
static void dbTri(const DbTri *T, int pass, int ya, int yb) {
    float x0 = T->x[0], y0 = T->y[0], x1 = T->x[1], y1 = T->y[1], x2 = T->x[2], y2 = T->y[2];
    float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0), ia = 1.0f / area;
    float xmn = fminf(x0, fminf(x1, x2)), xmx = fmaxf(x0, fmaxf(x1, x2));
    int xa = (int)floorf(xmn), xb = (int)ceilf(xmx); if (xa < 0) xa = 0; if (xb > DBW - 1) xb = DBW - 1;
    /* 위-왼쪽 규칙: 경계가 겹치는 이웃 삼각형을 두 번 칠하지 않게 (반투명 물에 줄이 생김) */
    int tl0 = (y2 - y1 < 0) || (y2 == y1 && x2 - x1 > 0), tl1 = (y0 - y2 < 0) || (y0 == y2 && x0 - x2 > 0), tl2 = (y1 - y0 < 0) || (y1 == y0 && x1 - x0 > 0);
    for (int y = ya; y <= yb; y++) {
        float py = y + 0.5f; size_t row = (size_t)y * DBW; float *zr = DBZ + row; uint32_t *cr = DBC + row;
        for (int x = xa; x <= xb; x++) {
            float px = x + 0.5f;
            float e0 = (x2 - x1) * (py - y1) - (y2 - y1) * (px - x1), e1 = (x0 - x2) * (py - y2) - (y0 - y2) * (px - x2), e2 = (x1 - x0) * (py - y0) - (y1 - y0) * (px - x0);
            if (e0 < 0 || e1 < 0 || e2 < 0) continue;
            if ((e0 == 0 && !tl0) || (e1 == 0 && !tl1) || (e2 == 0 && !tl2)) continue;
            float b0 = e0 * ia, b1 = e1 * ia, b2 = e2 * ia;
            float w = b0 * T->w[0] + b1 * T->w[1] + b2 * T->w[2];
            if (w < zr[x] * 0.9999f) continue;   /* 뒤 (조금 뒤까지는 통과 = 덧칠 · 같은 면) */
            size_t q = row + x;
            if (pass == 2) {
                float z = 1.0f / w;
                if (T->rt == 2) { RSB[q] += z; if (RNB[q] < 255) RNB[q]++;
                    if (w > RBw[q]) { RBw[q] = w; float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w;   /* (0.10.2) 맨 앞 뒷면의 깊이 · 방향 (빛이 나가는 면) */
                        if (T->hv) { float ax = q0 * T->vn[0][0] + q1 * T->vn[1][0] + q2 * T->vn[2][0], ay = q0 * T->vn[0][1] + q1 * T->vn[1][1] + q2 * T->vn[2][1], az = -sqrtf(fmaxf(0, 1 - ax * ax - ay * ay)), l = sqrtf(ax * ax + ay * ay + az * az); RBn[q * 3] = ax / l; RBn[q * 3 + 1] = ay / l; RBn[q * 3 + 2] = az / l; }
                        else { RBn[q * 3] = T->n[0]; RBn[q * 3 + 1] = T->n[1]; RBn[q * 3 + 2] = T->n[2]; } }
                    continue; }
                if (T->sg >= 0) { RSF[q] += z; if (RNF[q] < 255) RNF[q]++; }   /* (0.10.2) 금속 겉면은 유리 두께에 넣지 않음 (뒤에 금속이 있으면 열린 면으로 잘못 셈) */
                if (T->sg < 0 && w > RMw[q]) {   /* (0.10.2) 맨 앞 금속 따로 (유리 뒤에 있어도) */
                    float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w; RMw[q] = w; RMsg[q] = T->sg;
                    if (T->hv) { float ax = q0 * T->vn[0][0] + q1 * T->vn[1][0] + q2 * T->vn[2][0], ay = q0 * T->vn[0][1] + q1 * T->vn[1][1] + q2 * T->vn[2][1], az = -sqrtf(fmaxf(0, 1 - ax * ax - ay * ay)), l = sqrtf(ax * ax + ay * ay + az * az); RMn[q * 3] = ax / l; RMn[q * 3 + 1] = ay / l; RMn[q * 3 + 2] = az / l; }
                    else { RMn[q * 3] = T->n[0]; RMn[q * 3 + 1] = T->n[1]; RMn[q * 3 + 2] = T->n[2]; }
                    unsigned char *e = (unsigned char *)&RMb[q]; e[0] = T->bc[0]; e[1] = T->bc[1]; e[2] = T->bc[2]; e[3] = 255; RMa0[q] = T->a0; }
                if (w > RFw[q]) {
                    float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w; unsigned char *d = (unsigned char *)&RFc[q];
                    for (int k = 0; k < 4; k++) { float c = q0 * T->c[0][k] + q1 * T->c[1][k] + q2 * T->c[2][k]; d[k] = (unsigned char)(fminf(1, fmaxf(0, c)) * 255 + 0.5f); }
                    RFw[q] = w; if (T->hv) { float ax = q0 * T->vn[0][0] + q1 * T->vn[1][0] + q2 * T->vn[2][0], ay = q0 * T->vn[0][1] + q1 * T->vn[1][1] + q2 * T->vn[2][1], az = -sqrtf(fmaxf(0, 1 - ax * ax - ay * ay)), l = sqrtf(ax * ax + ay * ay + az * az); RFn[q * 3] = ax / l; RFn[q * 3 + 1] = ay / l; RFn[q * 3 + 2] = az / l; } else { RFn[q * 3] = T->n[0]; RFn[q * 3 + 1] = T->n[1]; RFn[q * 3 + 2] = T->n[2]; } RFsg[q] = T->sg; RFa0[q] = T->a0; RFior[q] = T->ior; { unsigned char *e = (unsigned char *)&RFb[q]; e[0] = T->bc[0]; e[1] = T->bc[1]; e[2] = T->bc[2]; e[3] = 255; }
                }
                continue;
            }
            if (pass == 3 && DB_RT && RFw[q] > 0 && w >= RFw[q]) continue;
            if (pass == 5 && !(RFw[q] > 0 && w >= RFw[q])) continue;
            float q0 = b0 * T->w[0] / w, q1 = b1 * T->w[1] / w, q2 = b2 * T->w[2] / w, c[4];
            for (int k = 0; k < 4; k++) c[k] = q0 * T->c[0][k] + q1 * T->c[1][k] + q2 * T->c[2][k];
            if (T->m) { float t[4]; dbTex(T->m, q0 * T->u[0] + q1 * T->u[1] + q2 * T->u[2], q0 * T->v[0] + q1 * T->v[1] + q2 * T->v[2], t); for (int k = 0; k < 4; k++) c[k] *= t[k]; }
            float a = c[3]; if (a <= 0.002f) continue;
            if (a > 1) a = 1;
            if (T->bl) { unsigned char *d = (unsigned char *)&cr[x]; for (int k = 0; k < 3; k++) { int v = d[k] + (int)(fminf(1, fmaxf(0, c[k])) * a * 255 + 0.5f); d[k] = (unsigned char)(v > 255 ? 255 : v); } continue; }   /* (0.10.2) 더해 섞기 */
            dbBlend(&cr[x], c, a);
            if (T->op && a >= 0.5f) zr[x] = w;
        }
    }
}
static int DB_PASS;
static void dbBand(void *cx, int i0, int i1) {
    (void)cx;
    for (int it = i0; it < i1; it++) {
        static const int P1[3] = {1, 2, 3}; int np = DB_PASS == 5 ? 1 : (DB_RT ? 3 : 2);
        for (int pi = 0; pi < np; pi++) {
            int pass = DB_PASS == 5 ? 5 : (DB_RT ? P1[pi] : (pi ? 3 : 1));
            for (int ti = 0; ti < DBTn; ti++) {
                const DbTri *T = &DBT_[ti];
                if (pass == 1 ? ((T->rt && T->sg >= 0) || !T->op) : pass == 2 ? !T->rt : (T->rt || T->op)) continue;   /* 금속 (sg < 0) 은 불투명으로도 (바탕색) */
                for (int band = (T->y0 >> 3); (band << 3) <= T->y1; band++) {
                    if (band % DBNI != it) continue;
                    int ya = band << 3, yb = ya + 7; if (ya < T->y0) ya = T->y0; if (yb > T->y1) yb = T->y1;
                    dbTri(T, pass, ya, yb);
                }
            }
        }
    }
}
/* 투명체 합성: 뒤 (굴절로 비켜 본 배경) × 색별 투과 + 산란 (몸 색) · 프레넬 반사 */
static float DB_SX, DB_UP[3], DB_L[3], DB_SK[3], DB_GR[3], DB_LT[65];   /* (0.10.2) 반사: 카메라 공간 위 · 해 방향 · 하늘 / 땅 색 (0 ~ 1) */
static void dbEnv(const float *r, float *o) {   /* (0.10.2) 화면 밖으로 나간 빛 = 하늘 / 땅 (방향으로) */
    float up = r[0] * DB_UP[0] + r[1] * DB_UP[1] + r[2] * DB_UP[2], t = fmaxf(0, fminf(1, up + 0.6f)); t = t * t * (3 - 2 * t); float hz = 1 - fabsf(up); hz = hz * hz * hz * 0.35f;
    for (int c = 0; c < 3; c++) o[c] = fminf(1, (DB_GR[c] + (DB_SK[c] - DB_GR[c]) * t + hz) * 0.6f);
}
/* (0.10.2) 굴절 빛 따라가기: 앞면 (n) 에서 꺾임 → 닫힌 몸이면 안쪽 면 (뒷면 · 튕기면 앞면) 을 실제 깊이 · 방향으로 찾아 다시 꺾여 나감 (못 나가면 안에서 튕김 · 4 번까지)
   → 화면에서 약 2 화소씩 장면 깊이에 닿을 때까지. 돌려줌 1 닿음 · 0 못 닿음 (fx/fy = 마지막 자리) · −1 안에 갇힘 */
static int dbTrace(const float *d, const float *Pf, const float *n, float eta, int open, float th, float zf, float *ofx, float *ofy, float *od) {
    float e = 1 / eta, ci = -(d[0] * n[0] + d[1] * n[1] + d[2] * n[2]), kk = 1 - e * e * (1 - ci * ci), t1[3], P0[3] = {Pf[0], Pf[1], Pf[2]};
    if (kk < 0) kk = 0; for (int c = 0; c < 3; c++) t1[c] = e * d[c] + (e * ci - sqrtf(kk)) * n[c];
    *ofx = -1; *ofy = -1;
    if (!open) { int ok = 0;
        for (int b = 0; b < 4 && !ok; b++) {
            int toBack = t1[2] >= 0; const float *W = toBack ? RBw : RFw, *NN = toBack ? RBn : RFn; float L = fmaxf(th, zf * 0.002f), nb[3] = {0, 0, -1}; int got = 0;
            for (int it = 0; it < 3; it++) { float Q[3] = {P0[0] + t1[0] * L, P0[1] + t1[1] * L, P0[2] + t1[2] * L}; if (Q[2] < 0.05f) break;
                int px = (int)((C3W / 2 + C3f * Q[0] / Q[2]) * DB_SX), py = (int)((C3H / 2 - C3f * Q[1] / Q[2]) * DB_SX); if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
                size_t r = (size_t)py * DBW + px; if (!(W[r] > 0)) break; float zb = 1 / W[r], V[3] = {((px + 0.5f) / DB_SX - C3W / 2) / C3f * zb, -((py + 0.5f) / DB_SX - C3H / 2) / C3f * zb, zb};
                nb[0] = NN[r * 3]; nb[1] = NN[r * 3 + 1]; nb[2] = NN[r * 3 + 2]; got = 1;
                float dn = t1[0] * nb[0] + t1[1] * nb[1] + t1[2] * nb[2]; if (fabsf(dn) < 1e-3f) break;
                float L2 = ((V[0] - P0[0]) * nb[0] + (V[1] - P0[1]) * nb[1] + (V[2] - P0[2]) * nb[2]) / dn; L = fmaxf(0, fminf(L2, zf * 3)); }
            if (!got) { if (b == 0) { float L0 = fminf(th, zf * 3); for (int c = 0; c < 3; c++) P0[c] += t1[c] * L0; } ok = 1; break; }   /* 안쪽 면을 못 찾음 = 꺾지 않고 그대로 */
            for (int c = 0; c < 3; c++) P0[c] += t1[c] * L;
            float N[3] = {nb[0], nb[1], nb[2]}, dn = t1[0] * N[0] + t1[1] * N[1] + t1[2] * N[2]; if (dn > 0) { N[0] = -N[0]; N[1] = -N[1]; N[2] = -N[2]; dn = -dn; }
            float c2 = -dn, k2 = 1 - eta * eta * (1 - c2 * c2);
            if (k2 >= 0) { for (int c = 0; c < 3; c++) t1[c] = eta * t1[c] + (eta * c2 - sqrtf(k2)) * N[c]; ok = 1; }
            else for (int c = 0; c < 3; c++) t1[c] -= 2 * dn * N[c];   /* 안에서 전반사 */
        }
        if (!ok) return -1; }
    if (od) { od[0] = t1[0]; od[1] = t1[1]; od[2] = t1[2]; }
    float sA = 0, sB = -1, st = 0, ds = zf * 0.01f, lx = (C3W / 2 + C3f * P0[0] / P0[2]) * DB_SX, ly = (C3H / 2 - C3f * P0[1] / P0[2]) * DB_SX;
    for (int it = 0; it < 400; it++) { float tn = st + ds, Qk[3] = {P0[0] + t1[0] * tn, P0[1] + t1[1] * tn, P0[2] + t1[2] * tn}; if (Qk[2] < 0.05f) break;
        float fx = (C3W / 2 + C3f * Qk[0] / Qk[2]) * DB_SX, fy = (C3H / 2 - C3f * Qk[1] / Qk[2]) * DB_SX, mv = fabsf(fx - lx) + fabsf(fy - ly);
        if (mv > 3.0f && ds > zf * 1e-4f) { ds *= 0.5f; continue; }
        int px = (int)lrintf(fx), py = (int)lrintf(fy); if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
        st = tn; lx = fx; ly = fy; *ofx = fx - 0.5f; *ofy = fy - 0.5f;
        float zz = DBZ2[(size_t)py * DBW + px]; if (zz > 0 && Qk[2] >= 1 / zz) { sB = st; break; }
        sA = st; if (mv < 1.0f) ds *= 2; if (st > zf * 200) break; }
    if (sB > 0) for (int k = 0; k < 6; k++) { float sm = (sA + sB) * 0.5f, Qm[3] = {P0[0] + t1[0] * sm, P0[1] + t1[1] * sm, P0[2] + t1[2] * sm}; if (Qm[2] < 0.05f) break;
        float fx = (C3W / 2 + C3f * Qm[0] / Qm[2]) * DB_SX, fy = (C3H / 2 - C3f * Qm[1] / Qm[2]) * DB_SX; int px = (int)lrintf(fx), py = (int)lrintf(fy); if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
        float zz = DBZ2[(size_t)py * DBW + px]; if (zz > 0 && Qm[2] >= 1 / zz) { sB = sm; *ofx = fx - 0.5f; *ofy = fy - 0.5f; } else sA = sm; }
    return sB > 0;
}
/* (0.10.2) 유리 너머 색 한 자리: 둘레 4 화소 (금속이면 반사까지 끝난 색) + 폭 rr 만큼 섞기 (둘레보다 훨씬 밝은 반짝임은 그대로) */
static void dbSampleBG(float fx, float fy, float wf, float rr, float *o) {
    int sx = (int)lrintf(fx + 0.5f), sy = (int)lrintf(fy + 0.5f); if (sx < 0) sx = 0; if (sy < 0) sy = 0; if (sx >= DBW) sx = DBW - 1; if (sy >= DBH) sy = DBH - 1;
    { const unsigned char *c8 = (const unsigned char *)&DBC2[(size_t)sy * DBW + sx]; for (int c = 0; c < 3; c++) o[c] = c8[c] / 255.0f; }
    if (fx < 0 || fy < 0 || fx >= DBW - 1 || fy >= DBH - 1) return;
    int ix = (int)fx, iy = (int)fy; float ax = fx - ix, ay = fy - iy, acc[3] = {0, 0, 0}, wsum = 0;
    for (int j = 0; j < 4; j++) { size_t t = (size_t)(iy + (j >> 1)) * DBW + ix + (j & 1); if (!(DBZ2[t] < wf)) continue; float w_ = ((j & 1) ? ax : 1 - ax) * ((j >> 1) ? ay : 1 - ay); if (w_ <= 0) continue;
        const unsigned char *c8 = (const unsigned char *)&DBC2[t]; if (RMw[t] > 0 && RMw[t] < wf && DBZ2[t] > 0 && fabsf(1 / RMw[t] - 1 / DBZ2[t]) < 0.02f / RMw[t]) c8 = (const unsigned char *)&MCB[t];
        for (int c = 0; c < 3; c++) acc[c] += c8[c] / 255.0f * w_; wsum += w_; }
    if (wsum > 1e-4f) for (int c = 0; c < 3; c++) o[c] = acc[c] / wsum;
    if (!SAT || rr <= 0.6f) return;
    int x0 = (int)floorf(fx + 0.5f - rr), x1 = (int)floorf(fx + 0.5f + rr), y0 = (int)floorf(fy + 0.5f - rr), y1 = (int)floorf(fy + 0.5f + rr);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > DBW - 1) x1 = DBW - 1; if (y1 > DBH - 1) y1 = DBH - 1; if (x1 < x0 || y1 < y0) return;
    float cnt = (float)((x1 - x0 + 1) * (y1 - y0 + 1)), m = fminf(1, rr - 0.6f), bl[3];
    for (int c = 0; c < 3; c++) { const uint32_t *A = SAT + (size_t)c * SATW * (DBH + 1);
        double sm = (double)A[(size_t)(y1 + 1) * SATW + x1 + 1] - A[(size_t)y0 * SATW + x1 + 1] - A[(size_t)(y1 + 1) * SATW + x0] + A[(size_t)y0 * SATW + x0]; bl[c] = (float)(sm / cnt) / 255.0f; }
    float dl = (0.3f * (o[0] - bl[0]) + 0.59f * (o[1] - bl[1]) + 0.11f * (o[2] - bl[2]) - 0.15f) / 0.2f; dl = fmaxf(0, fminf(1, dl)); m *= 1 - dl * dl * (3 - 2 * dl);
    for (int c = 0; c < 3; c++) o[c] += (bl[c] - o[c]) * m;
}
static void dbComp(void *cx, int i0, int i1) {
    (void)cx;
    const int M1 = DBPH == 1; const float *RFw_ = M1 ? RMw : RFw, *RFn_ = M1 ? RMn : RFn, *RFsg_ = M1 ? RMsg : RFsg, *RFa0_ = M1 ? RMa0 : RFa0; const uint32_t *RFb_ = M1 ? RMb : RFb, *RFc_ = M1 ? RMb : RFc;   /* (0.10.2) 1 단계 = 맨 앞 금속 층으로 같은 계산 */
    for (int y = i0; y < i1; y++) for (int x = 0; x < DBW; x++) {
        size_t q = (size_t)y * DBW + x; if (M1 ? !(RMw[q] > 0) : (!RNF[q] && !(RFw_[q] > 0))) continue;
        float wf = RFw_[q], zf = 1.0f / wf, zo = DBZ2[q] > 0 ? 1.0f / DBZ2[q] : -1;
        float th = RSB[q] - RSF[q];
        int open = RNF[q] - RNB[q];
        if (open > 0) th += open * (zo > 0 ? zo : zf + 3.0f / fmaxf(RFsg_[q], 1e-3f));
        if (th < 0) th = 0;
        float n[3] = {0, 0, 0}; int nn = 0;   /* 법선 = 둘레 3×3 평균 (면마다 꺾이지 않게) */
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= DBW || yy >= DBH) continue;
            size_t r = (size_t)yy * DBW + xx; if (!(RFw_[r] > 0) || fabsf(RFw_[r] - wf) > wf * 0.05f) continue;
            n[0] += RFn_[r * 3]; n[1] += RFn_[r * 3 + 1]; n[2] += RFn_[r * 3 + 2]; nn++;
        }
        float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (nl > 1e-6f) { n[0] /= nl; n[1] /= nl; n[2] /= nl; } else { n[0] = n[1] = 0; n[2] = -1; }
        float vx = ((x + 0.5f) / DB_SX - C3W / 2) / C3f, vy = -((y + 0.5f) / DB_SX - C3H / 2) / C3f, vl = sqrtf(vx * vx + vy * vy + 1);
        float ct = fabsf(n[0] * vx + n[1] * vy + n[2]) / vl, k = 1 - ct, sch = 0.1f + 0.9f * k * k * k * k;   /* (0.10.2 · 「반사 좀 더 진하게 · 실제 물처럼」) */
        const unsigned char *S8 = (const unsigned char *)&RFc_[q]; float S[3] = {S8[0] / 255.0f, S8[1] / 255.0f, S8[2] / 255.0f}, Av = S8[3] / 255.0f, a0 = RFa0_[q] / 255.0f;
        float Fv = a0 < 0.999f ? fmaxf(0, (Av - a0) / (1 - a0)) : 0, F = fmaxf(Fv, sch); if (F > 1) F = 1;
        /* 굴절: 법선의 화면 쪽 성분 × 두께 (η 1.33) — 비켜 본 곳이 투명체 앞에 있으면 제자리 */
        /* (0.10.2 · 「현실적 유리구슬」) 굴절 = 앞면에서 꺾여 (η 1.4) 두께만큼 지나 뒷면 (구처럼 대칭인 현) 에서 다시 꺾여 나간 빛이 닿는 장면 — 구슬은 뒤가 뒤집혀 보임 · 열린 면 (물) 은 꺾인 빛이 바로 바닥에 */
        int sx_ = x, sy_ = y; size_t sq = q; float fsx = -1, fsy = -1, fsxr = -1, fsyr = -1, fsxb = -1, fsyb = -1, coc = 0; int trap = 0;   /* fsx/fsy = 닿은 곳 (초록 · 소수) · r/b = 빨강 · 파랑 (색 갈라짐) · coc = 눈동자 크기만큼의 흐림 (화소) */
        if (DBPH == 2) {   /* (0.10.2 · 「실제 왜곡」) 실제 앞면 · 뒷면 방향으로 꺾고 (안에서 못 나가면 다시 튕김) 장면까지 따라감 — 색마다 굴절률 조금 다르게 · 눈동자 가장자리에서 본 것과의 차이 = 흐림 */
            float d[3] = {vx / vl, vy / vl, 1 / vl}, P0[3] = {vx * zf, vy * zf, zf}, eta = RFior[q] > 0.5f ? RFior[q] : 1.4f, dsp = (eta - 1) * 0.03f, od[3] = {0, 0, 1}, hz = RFa0[q] / 255.0f;   /* hz = 불투명도 (setObjAlpha) — 낮을수록 선명 · 높을수록 뿌옇게 */
            int rg = dbTrace(d, P0, n, eta, open > 0, th, zf, &fsx, &fsy, od);
            if (rg < 0) { HX[q] = -2; HY[q] = -2; continue; }
            if (rg == 0) { float e3[3]; dbEnv(od, e3); HX[q] = -3; HY[q] = -3; unsigned char *ec = (unsigned char *)&HEC[q]; for (int c = 0; c < 3; c++) ec[c] = (unsigned char)(e3[c] * 255 + 0.5f); ec[3] = 255; continue; }   /* (0.10.2) 화면 밖으로 나감 = 하늘 / 땅 (화면 가장자리 한 줄을 늘이지 않음) */
            if (dbTrace(d, P0, n, eta - dsp, open > 0, th, zf, &fsxr, &fsyr, NULL) <= 0) { fsxr = fsx; fsyr = fsy; }
            if (dbTrace(d, P0, n, eta + dsp, open > 0, th, zf, &fsxb, &fsyb, NULL) <= 0) { fsxb = fsx; fsyb = fsy; }
            { float *X2[2] = {&fsxr, &fsxb}, *Y2[2] = {&fsyr, &fsyb}; for (int k = 0; k < 2; k++) { float dx_ = *X2[k] - fsx, dy_ = *Y2[k] - fsy, l = sqrtf(dx_ * dx_ + dy_ * dy_); if (l > 3) { *X2[k] = fsx + dx_ * 3 / l; *Y2[k] = fsy + dy_ * 3 / l; } } }   /* 색 갈라짐은 3 화소까지 (경계에서 색마다 다른 물체에 닿아 무지개 조각이 생기지 않게) */
            if (hz > 0.02f) for (int ax = 0; ax < 2; ax++) { float A = zf * 0.0015f, e3[3] = {ax ? 0 : A, ax ? A : 0, 0}, d2[3] = {P0[0] - e3[0], P0[1] - e3[1], P0[2]}, l2 = sqrtf(d2[0] * d2[0] + d2[1] * d2[1] + d2[2] * d2[2]), hx, hy;
                for (int c = 0; c < 3; c++) d2[c] /= l2;
                if (fsx >= 0 && dbTrace(d2, P0, n, eta, open > 0, th, zf, &hx, &hy, NULL) > 0 && hx >= 0) { float dd = sqrtf((hx - fsx) * (hx - fsx) + (hy - fsy) * (hy - fsy)); if (dd > coc) coc = dd; } }
            HX[q] = fsx; HY[q] = fsy; HXr[q] = fsxr; HYr[q] = fsyr; HXb[q] = fsxb; HYb[q] = fsyb; HCc[q] = coc * hz * 3; continue; }   /* 눈동자 흐림 × 불투명도 */   /* 2 단계: 닿은 곳만 적어 둠 */
        if (DBPH == 0 && DB_GLASS) { fsx = HX[q]; fsy = HY[q]; fsxr = HXr[q]; fsyr = HYr[q]; fsxb = HXb[q]; fsyb = HYb[q]; coc = HCc[q]; trap = fsx < -1.5f && fsx > -2.5f; if (fsx >= -0.5f) { sx_ = (int)floorf(fsx + 0.5f); sy_ = (int)floorf(fsy + 0.5f); } else { sx_ = -1; sy_ = -1; } }
        if (sx_ >= 0 && sy_ >= 0 && sx_ < DBW && sy_ < DBH) { size_t t = (size_t)sy_ * DBW + sx_; if (DBZ2[t] < wf) sq = t; }
        const unsigned char *B8 = (const unsigned char *)&DBC2[sq]; float BG[3] = {B8[0] / 255.0f, B8[1] / 255.0f, B8[2] / 255.0f};
        if (!DBPH && DB_GLASS && fsx >= 0 && (sq != q || sx_ == x)) {   /* (0.10.2) 닿은 곳 둘레를 섞어 읽음: 폭 = 이웃 화소와 닿은 곳 차이 (확대) · 눈동자 흐림 중 큰 것 · 색마다 제 자리에서 (색 갈라짐) · 금속은 반사까지 끝난 색 */
            float f = 0; const int ox[4] = {1, -1, 0, 0}, oy[4] = {0, 0, 1, -1};
            for (int j = 0; j < 4; j++) { int xx = x + ox[j], yy = y + oy[j]; if (xx < 0 || yy < 0 || xx >= DBW || yy >= DBH) continue; size_t r = (size_t)yy * DBW + xx;
                if (!(RFw[r] > 0) || HX[r] < 0 || fabsf(RFw[r] - wf) > wf * 0.05f) continue; float dx_ = HX[r] - fsx, dy_ = HY[r] - fsy, dd = sqrtf(dx_ * dx_ + dy_ * dy_); if (dd > f) f = dd; }
            float rr = fmaxf(fminf(fmaxf(f * 0.5f, coc), 24.0f), 3.0f * RFa0_[q] / 255.0f), cr[3], cg[3], cb[3];   /* (0.10.2 · 「투명도로 조절」) 최소 흐림 = 3 × 불투명도 (알파 70 ≈ 0.8 화소 · 알파 낮을수록 선명) */
            dbSampleBG(fsx, fsy, wf, rr, cg); BG[1] = cg[1];
            if (fsxr >= 0) { dbSampleBG(fsxr, fsyr, wf, rr, cr); BG[0] = cr[0]; } else BG[0] = cg[0];
            if (fsxb >= 0) { dbSampleBG(fsxb, fsyb, wf, rr, cb); BG[2] = cb[2]; } else BG[2] = cg[2]; }
        const unsigned char *C8 = (const unsigned char *)&RFb_[q]; float Bc[3] = {C8[0] / 255.0f, C8[1] / 255.0f, C8[2] / 255.0f};
        /* (0.10.2 · 사용자: 「표면 경계 반사도」) 반사 = 반사 방향으로 화면 속 장면을 따라가 닿은 곳 (화면 공간 반사) · 못 찾으면 하늘 / 땅 (배경색) + 해 반짝임 */
        float Rc[3], Rm[3], RMX[3]; { float d[3] = {vx / vl, vy / vl, 1 / vl}, dn = d[0] * n[0] + d[1] * n[1] + d[2] * n[2], r[3] = {d[0] - 2 * dn * n[0], d[1] - 2 * dn * n[1], d[2] - 2 * dn * n[2]};
            float up = r[0] * DB_UP[0] + r[1] * DB_UP[1] + r[2] * DB_UP[2], t = fmaxf(0, fminf(1, (up + 0.6f) / 1.0f)); t = t * t * (3 - 2 * t);
            float sp = r[0] * DB_L[0] + r[1] * DB_L[1] + r[2] * DB_L[2]; sp = sp > 0 ? powf(sp, 200) * 2.5f + powf(sp, 12) * 0.35f : 0;
            float hz = 1 - fabsf(up); hz = hz * hz * hz * 0.35f;   /* 지평선 쪽이 밝음 (하늘빛이 비스듬히 들어옴) */
            for (int c = 0; c < 3; c++) Rc[c] = DB_GR[c] + (DB_SK[c] - DB_GR[c]) * t + hz;
            float P0[3] = {vx * zf, vy * zf, zf}; float hit = 0, hc[3] = {0, 0, 0};
            /* (0.10.2) 화면 공간 반사: 앞으로 걸어가다 장면 뒤로 들어가면 그 사이를 반씩 좁혀 겉면을 찾음 (물체가 늘어나거나 두 번 비치지 않게) */
            #define DBZAT(QQ, PX, PY, ZZ) do { float lx_ = C3W / 2 + C3f * (QQ)[0] / (QQ)[2], ly_ = C3H / 2 - C3f * (QQ)[1] / (QQ)[2]; PX = (int)(lx_ * DB_SX); PY = (int)(ly_ * DB_SX); \
                ZZ = (PX < 0 || PY < 0 || PX >= DBW || PY >= DBH || DBZ2[(size_t)PY * DBW + PX] <= 0) ? 1e30f : 1 / DBZ2[(size_t)PY * DBW + PX]; } while (0)
            float sp0 = 0;
            for (int k2 = 1; k2 <= 24 && r[2] > -0.95f; k2++) { float st = zf * 0.03f * powf((float)k2, 1.35f), Q[3] = {P0[0] + r[0] * st, P0[1] + r[1] * st, P0[2] + r[2] * st};
                if (Q[2] < 0.05f) break; float lx = C3W / 2 + C3f * Q[0] / Q[2], ly = C3H / 2 - C3f * Q[1] / Q[2]; int px = (int)(lx * DB_SX), py = (int)(ly * DB_SX);
                if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
                size_t t2 = (size_t)py * DBW + px; if (DBZ2[t2] <= 0) { sp0 = st; continue; } float zs2 = 1 / DBZ2[t2];
                if (Q[2] > zs2) { float lo = sp0, hi = st; for (int b = 0; b < 6; b++) { float md = (lo + hi) * 0.5f, Qm[3] = {P0[0] + r[0] * md, P0[1] + r[1] * md, P0[2] + r[2] * md}; int mx_, my_; float zm;
                        if (Qm[2] < 0.05f) { lo = md; continue; } DBZAT(Qm, mx_, my_, zm); if (Qm[2] > zm) hi = md; else lo = md; }
                    Q[0] = P0[0] + r[0] * hi; Q[1] = P0[1] + r[1] * hi; Q[2] = P0[2] + r[2] * hi; DBZAT(Q, px, py, zs2);
                    if (zs2 < 1e29f && Q[2] - zs2 < (st - sp0) * 0.35f + zf * 0.06f) { t2 = (size_t)py * DBW + px; const unsigned char *H8 = (const unsigned char *)&DBC2[t2]; if (H8[3] < 64) break;
                        if (DBPH == 0 && DB_MC && RMw[t2] > 0 && DBZ2[t2] > 0 && fabsf(1 / RMw[t2] - 1 / DBZ2[t2]) < 0.02f / RMw[t2]) H8 = (const unsigned char *)&MCB[t2];   /* (0.10.2) 비친 것이 금속이면 반사까지 끝난 색 (은 공 아래가 하얗던 것) */
                        float ed = fminf(fminf((float)px, (float)(DBW - 1 - px)), fminf((float)py, (float)(DBH - 1 - py))) / (40 * DB_SX); hit = fminf(1, ed) * fminf(1, fmaxf(0, (24 - k2) / 6.0f));   /* (0.10.2) 끝 몇 걸음만 흐려짐 (예전: 멀수록 계속 흐려 반사가 깨져 보임) */
                        for (int c = 0; c < 3; c++) hc[c] = H8[c] / (float)H8[3]; break; } }
                sp0 = st; }
            #undef DBZAT
            float lg[3] = {0, 0, 0};   /* optix 빛이 겉면에 비친 반짝임 (반사 방향 · 빛 쪽) */
            for (int li = 0; li < (int)DB_LT[0]; li++) { const float *Lq = DB_LT + 1 + li * 8; float dx = Lq[0] - P0[0], dy = Lq[1] - P0[1], dz = Lq[2] - P0[2], dd = dx * dx + dy * dy + dz * dz; if (dd > Lq[6] || dd < 1e-8f) continue;
                float dl = sqrtf(dd), s2 = (r[0] * dx + r[1] * dy + r[2] * dz) / dl; if (s2 <= 0) continue; float kk = 1 - dd / Lq[6], g = (powf(s2, 900) * 90 + powf(s2, 90) * 0.9f) * kk * kk / (1 + dd * 0.05f);   /* 빛이 비친 자리는 아주 밝음 (프레넬을 곱해도 하얗게) */
                for (int c = 0; c < 3; c++) lg[c] += Lq[3 + c] * g; }
            for (int c = 0; c < 3; c++) { Rm[c] = fminf(20.0f, Rc[c] * 0.5f * (1 - hit) + hc[c] * hit + sp + lg[c]); RMX[c] = sp + lg[c]; }   /* (0.10.2) 거울 금속: 장면을 그대로 비춤 (못 찾으면 어두운 하늘빛) */
            for (int c = 0; c < 3; c++) Rc[c] = fminf(20.0f, (Rc[c] * (1 - hit) + hc[c] * hit) * 0.7f + S[c] * 0.3f + sp + lg[c]); }
        if (RFsg_[q] < -1.5f && MIRON && MRC && MRW == DBW && MRH == DBH) {   /* 평면 거울: 거울 건너편에서 그린 그림을 그대로 (+ 빛 반짝임) */
            const unsigned char *M8 = (const unsigned char *)&MRC[q];
            for (int c = 0; c < 3; c++) Rm[c] = M8[c] / 255.0f + RMX[c]; }
        if (RFsg_[q] < 0) {   /* (0.10.2 · 사용자: 「더 사실적인 거울 느낌 금속」) 금속 = 화소마다 반사 (화면 속 방 · 빛) × 금속 색 · 비치지 않음 */
            unsigned char *d = (unsigned char *)&DBC[q];
            const unsigned char *S0 = (const unsigned char *)&DBC2[q];   /* 바탕 = 장면에 그려진 금속 (텍스쳐 · 빛) */
            if (M1) d = (unsigned char *)&MCB[q];   /* 1 단계: 유리가 비출 금속 색만 따로 */
            for (int c = 0; c < 3; c++) { float v = S0[c] / 255.0f * (1 - a0) + Bc[c] * Rm[c] * a0; d[c] = (unsigned char)(fminf(1, fmaxf(0, v)) * 255 + 0.5f); } d[3] = 255; continue; }   /* 앞면 빛 (물 겉 음영) 을 조금 섞어 잔물결이 보이게 */
        if (trap) for (int c = 0; c < 3; c++) BG[c] = Rc[c] * 0.8f;
        if (!DBPH && DB_GLASS && HX[q] < -2.5f) { const unsigned char *ec = (const unsigned char *)&HEC[q]; for (int c = 0; c < 3; c++) BG[c] = ec[c] / 255.0f; }   /* (0.10.2) 안에서 계속 전반사 = 둘레 반사가 보임 */
        float tr = (float)fmax(0.02, OPX_TR), sk = 0.15f + 0.85f * (1 - tr), sg = RFsg_[q], sa = sg * 0.125f / tr, T = expf(-sa * th), mx = fmaxf(Bc[0], fmaxf(Bc[1], Bc[2])), o[4];   /* 유리처럼: 흡수 · 산란은 알파가 뜻하는 것의 1/4 (사용자: 「에어로겔 같음 · 색 좀 빼고」) */
        for (int c = 0; c < 3; c++) {   /* 색별 흡수: 몸 색에서 약한 성분일수록 빨리 사라짐 (물 = 빨강부터) · 산란 = 몸 색 · 반사 = 앞면 빛 (하늘 · 반짝임) 쪽으로 밝게 */
            float h = mx > 1e-4f ? Bc[c] / mx : 1, Tc = expf(-sa * th * (0.4f + 1.2f * (1 - h))), R = Rc[c];
            o[c] = (1 - F) * (BG[c] * Tc + Bc[c] * (1 - T) * sk) + F * R + (open > 0 ? 0 : 0.08f * fmaxf(0, fminf(1, 1 - th / 0.2f))) * R;
        }
        o[3] = (1 - F) * (B8[3] / 255.0f * T + (1 - T) * sk) + F;
        { static int dbg = -1; if (dbg < 0) dbg = getenv("JDH_T_RTDBG") ? atoi(getenv("JDH_T_RTDBG")) : 0;
          if (dbg == 1) { float g = fminf(1, sg * th / 3); o[0] = o[1] = o[2] = g; o[3] = 1; } else if (dbg == 2) { o[0] = RNF[q] * 0.25f; o[1] = RNB[q] * 0.25f; o[2] = open > 0 ? 1 : 0; o[3] = 1; } else if (dbg == 3) { o[0] = n[0] * 0.5f + 0.5f; o[1] = n[1] * 0.5f + 0.5f; o[2] = -n[2]; o[3] = 1; } }
        unsigned char *d = (unsigned char *)&DBC[q];
        for (int c = 0; c < 4; c++) { float v = o[c]; if (c < 3 && v > o[3]) v = o[3]; d[c] = (unsigned char)(fminf(1, fmaxf(0, v)) * 255 + 0.5f); }
    }
}
/* 0 = 그리지 못함 (원래 SDL 그리기로) */
static int dbDraw(void) {
    int tw, th; SDL_Texture *tg = SDL_GetRenderTarget(ren);
    if (tg) { if (SDL_QueryTexture(tg, NULL, NULL, &tw, &th)) return 0; } else if (SDL_GetRendererOutputSize(ren, &tw, &th)) return 0;
    float sx = 1, sy = 1; SDL_RenderGetScale(ren, &sx, &sy); if (sx <= 0 || sy <= 0) return 0;
    if (tw <= 0 || th <= 0 || (long)tw * th > 16L * 1024 * 1024) return 0;
    if ((long)tw * th > DBcap) { DBcap = tw * th; DBZ = jb_realloc(DBZ, sizeof(float) * DBcap); DBC = jb_realloc(DBC, 4 * (size_t)DBcap); }
    DBW = tw; DBH = th;
    memset(DBZ, 0, sizeof(float) * (size_t)tw * th); memset(DBC, 0, 4 * (size_t)tw * th);
    if (nT3B > DBTcap) { DBTcap = nT3B + 1024; DBT_ = jb_realloc(DBT_, sizeof(DbTri) * DBTcap); }
    DBTn = 0; int nrt = 0, ngl = 0, nmt = 0;
    for (int i = 0; i < nT3B; i++) {
        const Tri3 *S = &T3B[T3O[i]]; DbTri *T = &DBT_[DBTn];
        int bad = 0; float ymn = 1e30f, ymx = -1e30f;
        for (int k = 0; k < 3; k++) {
            T->x[k] = S->v[k].position.x * sx; T->y[k] = S->v[k].position.y * sy;
            float z = S->cz[k] > 1e-6f ? S->cz[k] : (S->depth > 1e-6f ? S->depth : 0); if (z <= 0) bad = 1; T->w[k] = z > 0 ? 1.0f / z : 0;
            T->c[k][0] = S->v[k].color.r * (1.0f / 255); T->c[k][1] = S->v[k].color.g * (1.0f / 255); T->c[k][2] = S->v[k].color.b * (1.0f / 255); T->c[k][3] = S->v[k].color.a * (1.0f / 255);
            T->u[k] = S->v[k].tex_coord.x; T->v[k] = S->v[k].tex_coord.y;
            ymn = fminf(ymn, T->y[k]); ymx = fmaxf(ymx, T->y[k]);
        }
        if (bad) continue;
        float area = (T->x[1] - T->x[0]) * (T->y[2] - T->y[0]) - (T->y[1] - T->y[0]) * (T->x[2] - T->x[0]);
        if (fabsf(area) < 1e-6f) continue;
        if (area < 0) {   /* 시계 방향으로 맞춤 (가장자리 식의 부호) */
            float t; t = T->x[1]; T->x[1] = T->x[2]; T->x[2] = t; t = T->y[1]; T->y[1] = T->y[2]; T->y[2] = t; t = T->w[1]; T->w[1] = T->w[2]; T->w[2] = t;
            t = T->u[1]; T->u[1] = T->u[2]; T->u[2] = t; t = T->v[1]; T->v[1] = T->v[2]; T->v[2] = t;
            for (int k = 0; k < 4; k++) { t = T->c[1][k]; T->c[1][k] = T->c[2][k]; T->c[2][k] = t; }
        }
        T->y0 = (int)floorf(ymn); T->y1 = (int)ceilf(ymx); if (T->y0 < 0) T->y0 = 0; if (T->y1 > th - 1) T->y1 = th - 1;
        if (T->y0 > T->y1) continue;
        T->m = NULL;
        if (S->t) { T->m = dbFind(S->t); if (T->m && !T->m->px) T->m = NULL; }
        T->op = S->v[0].color.a == 255 && S->v[1].color.a == 255 && S->v[2].color.a == 255 && S->lay != 0x30000000 && !S->bl;
        T->rt = S->rt; T->sg = S->sg; T->a0 = S->a0; memcpy(T->bc, S->bc, 3); T->bl = S->bl; T->ior = S->ior;
        if (T->rt) {   /* 카메라 공간 면 법선 (눈 쪽) */
            float P[3][3]; for (int k = 0; k < 3; k++) { float z = S->cz[k] > 1e-6f ? S->cz[k] : S->depth; P[k][0] = (S->v[k].position.x - C3W / 2) * z / C3f; P[k][1] = -(S->v[k].position.y - C3H / 2) * z / C3f; P[k][2] = z; }
            float a[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]}, b[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]};
            float nx = a[1] * b[2] - a[2] * b[1], ny = a[2] * b[0] - a[0] * b[2], nz = a[0] * b[1] - a[1] * b[0], l = sqrtf(nx * nx + ny * ny + nz * nz);
            if (l < 1e-12f) l = 1; nx /= l; ny /= l; nz /= l; if (nx * P[0][0] + ny * P[0][1] + nz * P[0][2] > 0) { nx = -nx; ny = -ny; nz = -nz; }
            T->n[0] = nx; T->n[1] = ny; T->n[2] = nz; nrt++; if (T->sg >= 0) ngl++; else nmt++;
            T->hv = S->hv; if (S->hv) { for (int k = 0; k < 3; k++) rtVN(S, k, P[k], nx, ny, &T->vn[k][0], &T->vn[k][1]); if (area < 0) { float t0 = T->vn[1][0], t1 = T->vn[1][1]; T->vn[1][0] = T->vn[2][0]; T->vn[1][1] = T->vn[2][1]; T->vn[2][0] = t0; T->vn[2][1] = t1; } }   /* (0.10.2) 꼭짓점 법선 (위에서 1 · 2 를 바꿨으면 같이) */
        }
        DBTn++;
    }
    DBNI = 2 * jb_max_core(); if (DBNI < 1) DBNI = 1;
    DB_RT = nrt > 0; DB_GLASS = ngl > 0; size_t np = (size_t)tw * th;
    if (DB_RT) {
        if ((long)np > RFcap) { RFcap = (int)np; RFw = jb_realloc(RFw, 4 * np); RFn = jb_realloc(RFn, 12 * np); RFsg = jb_realloc(RFsg, 4 * np); RFa0 = jb_realloc(RFa0, 4 * np); RSF = jb_realloc(RSF, 4 * np); RSB = jb_realloc(RSB, 4 * np); RMw = jb_realloc(RMw, 4 * np); RMn = jb_realloc(RMn, 12 * np); RMa0 = jb_realloc(RMa0, 4 * np); MCB = jb_realloc(MCB, 4 * np); RBw = jb_realloc(RBw, 4 * np); RBn = jb_realloc(RBn, 12 * np); RFior = jb_realloc(RFior, 4 * np); RMsg = jb_realloc(RMsg, 4 * np); RMb = jb_realloc(RMb, 4 * np);
            RFc = jb_realloc(RFc, 4 * np); RFb = jb_realloc(RFb, 4 * np); DBC2 = jb_realloc(DBC2, 4 * np); DBZ2 = jb_realloc(DBZ2, 4 * np); RNF = jb_realloc(RNF, np); RNB = jb_realloc(RNB, np); }
        memset(RFw, 0, 4 * np); memset(RMw, 0, 4 * np); memset(RBw, 0, 4 * np); memset(RSF, 0, 4 * np); memset(RSB, 0, 4 * np); memset(RNF, 0, np); memset(RNB, 0, np);
    }
    DB_PASS = 1; jb_pfor(DBNI, dbBand, NULL, 1);
    if (MIRP) {   /* (0.10.2) 거울 그림: 화면에 내지 않고 MRC 로 (빈 곳 = 배경색) */
        if ((long)np > MRCcap) { MRCcap = (int)np; MRC = jb_realloc(MRC, 4 * np); } MRW = tw; MRH = th;
        int br, bg_, bb; hexRGB(bgNow, &br, &bg_, &bb);
        for (size_t q = 0; q < np; q++) { const unsigned char *c = (const unsigned char *)&DBC[q]; unsigned char *d = (unsigned char *)&MRC[q]; int ia = 255 - c[3];
            d[0] = (unsigned char)(c[0] + br * ia / 255); d[1] = (unsigned char)(c[1] + bg_ * ia / 255); d[2] = (unsigned char)(c[2] + bb * ia / 255); d[3] = 255; }
        return 1;
    }
    if (DB_RT) {
        memcpy(DBC2, DBC, 4 * np); memcpy(DBZ2, DBZ, 4 * np); DB_SX = sx;
        { float R12[12]; rtReflU(R12); memcpy(DB_UP, R12, 12); memcpy(DB_L, R12 + 3, 12); memcpy(DB_SK, R12 + 6, 12); memcpy(DB_GR, R12 + 9, 12); rtLightsU(DB_LT); }
        DB_MC = 0; if (!DB_GLASS && nmt) { DBPH = 1; jb_pfor(th, dbComp, NULL, 64); DBPH = 0; DB_MC = 1; }   /* (0.10.2) 금속만: 금속에 비친 금속도 반사까지 끝난 색 */
        if (DB_GLASS) { DBPH = 1; jb_pfor(th, dbComp, NULL, 64); DB_MC = 1; DBPH = 2;   /* (0.10.2) 유리가 있으면 먼저 맨 앞 금속 층의 반사 색 → 굴절이 닿은 곳 → 비칠 색의 누적 합 */
            static size_t HXcap; if (np > HXcap) { HXcap = np; HX = jb_realloc(HX, 4 * np); HY = jb_realloc(HY, 4 * np); HEC = jb_realloc(HEC, 4 * np); HXr = jb_realloc(HXr, 4 * np); HYr = jb_realloc(HYr, 4 * np); HXb = jb_realloc(HXb, 4 * np); HYb = jb_realloc(HYb, 4 * np); HCc = jb_realloc(HCc, 4 * np); SAT = jb_realloc(SAT, 4 * 3 * (size_t)(tw + 1) * (th + 1)); }
            for (size_t q = 0; q < np; q++) HX[q] = -1;
            jb_pfor(th, dbComp, NULL, 64); DBPH = 0;
            SATW = tw + 1; size_t pl = (size_t)SATW * (th + 1);
            for (int c = 0; c < 3; c++) { uint32_t *A = SAT + c * pl; memset(A, 0, 4 * (size_t)SATW); }
            for (int y = 0; y < th; y++) { uint32_t row[3] = {0, 0, 0}; for (int c = 0; c < 3; c++) SAT[c * pl + (size_t)(y + 1) * SATW] = 0;
                for (int x = 0; x < tw; x++) { size_t t = (size_t)y * tw + x; const unsigned char *c8 = (const unsigned char *)&DBC2[t];
                    if (RMw[t] > 0 && DBZ2[t] > 0 && fabsf(1 / RMw[t] - 1 / DBZ2[t]) < 0.02f / RMw[t]) c8 = (const unsigned char *)&MCB[t];
                    for (int c = 0; c < 3; c++) { row[c] += c8[c]; SAT[c * pl + (size_t)(y + 1) * SATW + x + 1] = SAT[c * pl + (size_t)y * SATW + x + 1] + row[c]; } } } }   /* (0.10.2) 유리가 있으면 먼저 맨 앞 금속 층의 반사 색 */
        jb_pfor(th, dbComp, NULL, 64);
        DB_PASS = 5; jb_pfor(DBNI, dbBand, NULL, 1);
    }
    if (!DBTX || DBTXW != tw || DBTXH != th) {
        if (DBTX) SDL_DestroyTexture(DBTX);
        DBTX = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, tw, th); DBTXW = tw; DBTXH = th;
        if (!DBTX) return 0;
        SDL_BlendMode bm = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
        if (SDL_SetTextureBlendMode(DBTX, bm)) SDL_SetTextureBlendMode(DBTX, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(DBTX, SDL_ScaleModeNearest);
    }
    void *pp; int pitch;
    if (SDL_LockTexture(DBTX, NULL, &pp, &pitch)) return 0;
    for (int y = 0; y < th; y++) memcpy((char *)pp + (size_t)y * pitch, DBC + (size_t)y * tw, (size_t)tw * 4);
    SDL_UnlockTexture(DBTX);
    SDL_FRect dr = {0, 0, tw / sx, th / sy}; SDL_RenderCopyF(ren, DBTX, NULL, &dr);
    return 1;
}
#endif
static SDL_Texture *AAT; static int AAW, AAH;

/* (0.10.2) 평면 반사: 화면에 보이는 평평한 금속 (반사율 0.5 이상) 중 가장 크게 보이는 것 하나 → MPW · MIRO (없으면 0)
 *   평평함 = 넓이가 가장 큰 면 방향의 삼각형 넓이가 모델 전체의 35 % 넘음 (얇은 판 · 메쉬 평면) · 그 방향 중 카메라 쪽 면 */
static int mirFind(DrawList *dl) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOMIRROR") != NULL; if (off) return 0;
    double best = 0; int found = 0; static const void *CO[512]; static double CP[512][4]; int nC = 0; nMIRS = 0;
    for (int i = 0; i < dl->n; i++) { Obj *o = dl->v[i];
        if (o->kind != OK_M3D || o->off || !o->m3 || !o->m3->model || o->m3->metal < 0.5 || o->m3->rtr) continue;
        M3 *m = o->m3; Model3 *md = m->model; int nt = 0; for (int p = 0; p < md->np; p++) nt += md->p[p].ntri; if (nt < 1 || nt > 20000) continue;
        double s[3] = {o->scale[0], o->scale[1], m->sz}, P_[3] = {o->pos[0], o->pos[1], m->z}, Mm[9]; rtXf(m, Mm);
        double ed[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]}; if (dot3(ed, C3F) <= 0) continue;   /* 카메라 뒤 */
        #define MW(k, out) do { double v0 = md->v[k][0] * s[0], v1 = md->v[k][1] * s[1], v2 = md->v[k][2] * s[2]; for (int j = 0; j < 3; j++) out[j] = P_[j] + v0 * Mm[j] + v1 * Mm[3 + j] + v2 * Mm[6 + j]; } while (0)
        double n0[3] = {0, 0, 0}, amax = 0, at = 0;
        for (int p = 0; p < md->np; p++) for (int t = 0; t < md->p[p].ntri; t++) { const int *T = md->p[p].t[t]; double A[3], B[3], C[3]; MW(T[0], A); MW(T[1], B); MW(T[2], C);
            double u[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]}, v[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]}, n[3]; cross3(u, v, n); double a = sqrt(dot3(n, n)); at += a; if (a > amax) { amax = a; for (int j = 0; j < 3; j++) n0[j] = n[j] / a; } }
        if (amax <= 0) continue;
        for (int sg = 0; sg < 2; sg++) { double nn[3] = {sg ? -n0[0] : n0[0], sg ? -n0[1] : n0[1], sg ? -n0[2] : n0[2]}, ag = 0, dmax = -1e30;
            for (int p = 0; p < md->np; p++) for (int t = 0; t < md->p[p].ntri; t++) { const int *T = md->p[p].t[t]; double A[3], B[3], C[3]; MW(T[0], A); MW(T[1], B); MW(T[2], C);
                double u[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]}, v[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]}, n[3]; cross3(u, v, n); double a = sqrt(dot3(n, n)); if (a <= 0) continue;
                if (dot3(n, nn) / a > 0.999 || dot3(n, nn) / a < -0.999) { if (dot3(n, nn) > 0) ag += a; double d0 = dot3(nn, A); if (d0 > dmax) dmax = d0; } }
            if (ag < 0.35 * at) continue;
            double e = dot3(nn, C3E) - dmax; if (e <= 1e-4) continue;   /* 카메라가 이 면의 앞에 있어야 */
            double dd = dot3(ed, ed), sc = ag / fmax(dd, 1e-6);
            if (nC < 512) { CO[nC] = o; CP[nC][0] = nn[0]; CP[nC][1] = nn[1]; CP[nC][2] = nn[2]; CP[nC][3] = dmax; nC++; }
            if (sc > best) { best = sc; found = 1; MIRO = o; MPW[0] = nn[0]; MPW[1] = nn[1]; MPW[2] = nn[2]; MPW[3] = dmax; } }
        #undef MW
    }
    if (found) for (int i = 0; i < nC && nMIRS < 256; i++) if (CO[i] != MIRO && dot3(CP[i], MPW) > 0.999 && fabs(CP[i][3] - MPW[3]) < 0.01 + 0.002 * fabs(MPW[3])) { int dup = 0; for (int j = 0; j < nMIRS; j++) dup |= MIRS[j] == CO[i]; if (!dup) MIRS[nMIRS++] = CO[i]; }   /* 같은 평면의 다른 금속도 같은 거울 그림을 씀 */
    return found;
}
#ifndef JB_WASM
static GLuint mrFbo, mrTx[2]; static int mrW, mrH; static GLint mrPrev;   /* GL 거울 그림 판 (색 · 깊이) */
static int mrGLBegin(int w, int h) {
    if (!rtGLInit()) return 0;
    if (!mrFbo) { GX.GenFramebuffers(1, &mrFbo); GX.GenTextures(2, mrTx); }
    G.ActiveTexture(GL_TEXTURE4); GLint ob; G.GetIntegerv(GL_TEXTURE_BINDING_2D, &ob);
    if (mrW != w || mrH != h) {
        G.BindTexture(GL_TEXTURE_2D, mrTx[0]); G.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        G.BindTexture(GL_TEXTURE_2D, mrTx[1]); G.TexImage2D(GL_TEXTURE_2D, 0, 0x81A6, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
        G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); G.TexParameteri(GL_TEXTURE_2D, 0x884C, GL_NONE);
        mrW = w; mrH = h; }
    G.BindTexture(GL_TEXTURE_2D, (GLuint)ob); G.ActiveTexture(GL_TEXTURE0); MRTEX = mrTx[0];
    SDL_RenderFlush(ren); G.GetIntegerv(0x8CA6, &mrPrev);
    GX.BindFramebuffer(0x8D40, mrFbo); GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, mrTx[0], 0); GX.FramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, mrTx[1], 0);
    if (GX.CheckFramebufferStatus(0x8D40) != 0x8CD5) { GX.BindFramebuffer(0x8D40, (GLuint)mrPrev); return 0; }
    GLfloat cc[4]; GX.GetFloatv(GL_COLOR_CLEAR_VALUE, cc); int r, g, b; hexRGB(bgNow, &r, &g, &b);
    G.Viewport(0, 0, w, h); GX.ClearColor(r / 255.0f, g / 255.0f, b / 255.0f, 1); G.DepthMask(GL_TRUE); G.ClearDepth(1); G.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); GX.ClearColor(cc[0], cc[1], cc[2], cc[3]);
    return 1;
}
static void mrGLEnd(void) { GX.BindFramebuffer(0x8D40, (GLuint)mrPrev); }
#endif
/* 거울 그림 한 번 (본 그림 전) — 성공하면 MIRON = 1 */
static void mirPass(DrawList *dl) {
    MIRON = 0; MIRO = NULL;
    if (MIRP || !OPX_SHADER) return;
#ifdef JB_WASM
    if (!GLON) return;
    { int w, h; pixSize(&w, &h); C3W = w; C3H = h; memcpy(C3E, CAM3.eye, sizeof C3E);
      if (CAM3.zoom > 0 && CAM3.zoom != 1) for (int q = 0; q < 3; q++) C3E[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;
      for (int q = 0; q < 3; q++) C3F[q] = CAM3.at[q] - CAM3.eye[q]; norm3(C3F); }
    if (!mirFind(dl)) return;
    { int r, g, b; hexRGB(bgNow, &r, &g, &b); if (!jbwg_mir(1, r, g, b)) return; }
    MIRP = 1; render3dIn(dl); MIRP = 0; jbwg_mir(0, 0, 0, 0); MIRON = 1;
#else
    if (!(GLON || dbOn())) return;
    { int w, h; pixSize(&w, &h); C3W = w; C3H = h; memcpy(C3E, CAM3.eye, sizeof C3E);
      if (CAM3.zoom > 0 && CAM3.zoom != 1) for (int q = 0; q < 3; q++) C3E[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;
      for (int q = 0; q < 3; q++) C3F[q] = CAM3.at[q] - CAM3.eye[q]; norm3(C3F); }
    if (!mirFind(dl)) return;
    if (GLON) { if (!mrGLBegin((int)C3W, (int)C3H)) return; MIRP = 1; render3dIn(dl); MIRP = 0; mrGLEnd(); MIRON = 1; }
    else { MIRP = 1; render3dIn(dl); MIRP = 0; MIRON = MRC && MRW > 0; }
#endif
}
static void render3dB(DrawList *dl);
/* (0.10.2) opx.setSpark: 화면을 보는 빛 조각 (가운데가 밝은 동그라미 · 더해 섞기) + 그동안 잠깐 optix 점광 — 켜짐 genTime ms 동안 0 → 1 · 꺼짐 demTime ms 동안 1 → 0 */
static double sparkEnv(const OpxSpark *S, double now) { double t = now - S->t0; if (t < 0) return 0; if (t < S->gen) return t / S->gen; t -= S->gen; return S->dem > 0 ? fmax(0, 1 - t / S->dem) : (t <= 0 ? 1 : 0); }
static void sparkTick(double now) { int k = 0; for (int i = 0; i < nSPKS; i++) if (now - SPKS[i].t0 < SPKS[i].gen + SPKS[i].dem) SPKS[k++] = SPKS[i]; nSPKS = k; }
static SDL_Texture *SPKT;
static int sparkDir(const OpxSpark *S, double *d) {   /* 방향 (단위) · 모델 id 면 지금 그 모델 쪽 · 없으면 0 */
    if (!S->dir) return 0;
    if (S->aim[0]) { Obj *t = gfx_obj(jb_in(S->aim)); if (!t || !t->m3) return 0; double v[3] = {t->pos[0] - S->p[0], t->pos[1] - S->p[1], t->m3->z - S->p[2]}, l = sqrt(dot3(v, v)); if (l < 1e-9) return 0; for (int q = 0; q < 3; q++) d[q] = v[q] / l; return 1; }
    memcpy(d, S->d, sizeof S->d); return 1;
}
static void sparkEmit(void) {
    if (!nSPKS) return;
    if (!SPKT) { enum { N = 64 }; static uint32_t px[N * N]; for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) { double dx = (x + 0.5) / N * 2 - 1, dy = (y + 0.5) / N * 2 - 1, r = sqrt(dx * dx + dy * dy), a = r >= 1 ? 0 : exp(-r * r * 2.6) * sqrt(1 - r) * 0.75 + (r < 0.22 ? (0.22 - r) / 0.22 : 0); int A = (int)(fmin(1, a) * 255 + 0.5); px[y * N + x] = 0x00ffffffu | ((uint32_t)A << 24); }
        SPKT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, N, N); if (!SPKT) return; SDL_UpdateTexture(SPKT, NULL, px, N * 4); }
    double now = perf_now(); int fr = T3_FR, sm = T3_SM; Img *im = T3_IMG; T3_FR = 0; T3_SM = 0; T3_IMG = NULL; T3_RTR = 0; T3_DF = 0; T3_BL = 1;
    for (int i = 0; i < nSPKS; i++) { const OpxSpark *S = &SPKS[i]; double e = sparkEnv(S, now) * fmin(1, S->str); if (e <= 0.002) continue;
        double r = S->rad, P[4][3]; static const double sx[4] = {-1, -1, 1, 1}, sy[4] = {1, -1, -1, 1};
        double dd[3]; int dir = sparkDir(S, dd), dk = dir ? 1 : 0;
        double rr = dir ? r * 0.6 : r;   /* 가운데 동그란 빛 (방향이 있으면 작게 · 원뿔이 따로) */
        for (int k = 0; k < 4; k++) for (int q = 0; q < 3; q++) P[k][q] = S->p[q] + (C3R[q] * sx[k] + C3U[q] * sy[k]) * rr;
        CV a = terCV(P[0], 0, 0), b = terCV(P[1], 0, 1), c = terCV(P[2], 1, 1), d = terCV(P[3], 1, 0);
        double k = fmax(1, S->str); SDL_Color col = {(Uint8)fmin(255, S->c[0] * 255 * k), (Uint8)fmin(255, S->c[1] * 255 * k), (Uint8)fmin(255, S->c[2] * 255 * k), (Uint8)fmin(255, e * 255)};
        triEmit(a, b, c, col, SPKT, NULL); triEmit(a, c, d, col, SPKT, NULL);
        if (dk) {   /* 방향 있는 불꽃 = 꼭짓점이 불꽃 자리인 3D 원뿔 (원뿔 각 그대로) · 꼭짓점에서 밝고 끝으로 갈수록 어두워짐 (더해 섞기) · 한 겹 */
            double ex[3], ey[3]; { double t[3] = {fabs(dd[1]) < 0.9 ? 0 : 1, fabs(dd[1]) < 0.9 ? 1 : 0, 0}; ex[0] = dd[1] * t[2] - dd[2] * t[1]; ex[1] = dd[2] * t[0] - dd[0] * t[2]; ex[2] = dd[0] * t[1] - dd[1] * t[0];
                double l = sqrt(dot3(ex, ex)); for (int q = 0; q < 3; q++) ex[q] /= l; ey[0] = dd[1] * ex[2] - dd[2] * ex[1]; ey[1] = dd[2] * ex[0] - dd[0] * ex[2]; ey[2] = dd[0] * ex[1] - dd[1] * ex[0]; }
            double L = r * 4; T3_SM = 1; enum { NS = 32, NR = 6 };   /* 한 겹 · 둘레 32 × 길이 6 칸으로 잘게 나눔 */
            double h = S->ang * M_PI / 360, R = L * fmin(3, tan(h)), ch = cos(atan2(R, L)), sh = sin(atan2(R, L));
            SDL_Color cc = col; cc.a = (Uint8)fmin(255, e * 255 * 0.45);
            /* 꼭짓점 밝기 = (1 − 길이 비율) × |면 · 시선|^1.5 — 시선과 마주 보는 면 (화면의 원뿔 가운데) 은 밝고 옆으로 비껴 보이는 가장자리는 0 (빛 덩어리를 지나는 길이가 짧음) */
            static double PV[NR + 1][NS + 1][3], LV[NR + 1][NS + 1];
            for (int a = 0; a <= NS; a++) { double an = 2 * M_PI * a / NS, ca = cos(an), sa = sin(an), nr[3];
                for (int q = 0; q < 3; q++) nr[q] = (ex[q] * ca + ey[q] * sa) * ch - dd[q] * sh;
                for (int t = 0; t <= NR; t++) { double f = (double)t / NR, *P = PV[t][a];
                    for (int q = 0; q < 3; q++) P[q] = S->p[q] + dd[q] * L * f + (ex[q] * ca + ey[q] * sa) * R * f;
                    double v[3] = {C3E[0] - P[0], C3E[1] - P[1], C3E[2] - P[2]}, vl = sqrt(dot3(v, v)); double m = vl > 1e-9 ? fabs(dot3(nr, v)) / vl : 1;
                    LV[t][a] = (1 - f) * pow(m, 1.5); } }
            for (int t = 0; t < NR; t++) for (int a = 0; a < NS; a++) {
                CV A = terCV(PV[t][a], 0.5, 0.5), B = terCV(PV[t + 1][a], 0.5, 0.5), C = terCV(PV[t + 1][a + 1], 0.5, 0.5), D = terCV(PV[t][a + 1], 0.5, 0.5);
                A.l[0] = A.l[1] = A.l[2] = (float)LV[t][a]; B.l[0] = B.l[1] = B.l[2] = (float)LV[t + 1][a]; C.l[0] = C.l[1] = C.l[2] = (float)LV[t + 1][a + 1]; D.l[0] = D.l[1] = D.l[2] = (float)LV[t][a + 1];
                triEmit(A, B, C, cc, NULL, NULL); if (t) triEmit(A, C, D, cc, NULL, NULL); }   /* t = 0 줄은 꼭짓점 하나라 삼각형 하나 */
            T3_SM = 0;
        }
    }
    T3_FR = fr; T3_SM = sm; T3_IMG = im; T3_BL = 0;
}
static void render3d(DrawList *dl) {
    double now = perf_now(); sparkTick(now); int n0 = nOPX; SPK_NL = 0;
    for (int i = 0; i < nSPKS && nOPX < OPX_MAX; i++) { const OpxSpark *S = &SPKS[i]; double e = sparkEnv(S, now); if (e <= 0.01) continue;
        OpxL L; memset(&L, 0, sizeof L); memcpy(L.p, S->p, sizeof L.p); memcpy(L.c, S->c, sizeof L.c); L.s = S->str * e * 0.5;
        if (S->dir) { L.spot = 1; L.ang = S->ang; memcpy(L.d, S->d, sizeof L.d); memcpy(L.aim, S->aim, sizeof L.aim); }   /* 방향 = 원뿔 빛 (opx.setLight 와 같음) */
        OPX[nOPX++] = L; SPK_NL++; }
    for (int i = 0; i < nOGLOW && nOPX < OPX_MAX; i++) {   /* (0.10.2) opx.setObjGlow — 오브젝트 자리의 점광 (따라 움직임 · 진짜 빛처럼 동굴 어둠도 켬) */
        if (OGLOW_S[i] <= 0) continue;   /* 0 = 형광 — 빛은 안 냄 */
        Obj *o = gfx_obj(jb_in(OGLOW_ID[i])); if (!o || !o->m3 || o->off) continue;
        OpxL L; memset(&L, 0, sizeof L); L.p[0] = o->pos[0]; L.p[1] = o->pos[1]; L.p[2] = o->m3->z; int R_, G_, B_; hexRGB(o->color, &R_, &G_, &B_); L.c[0] = R_ / 255.0; L.c[1] = G_ / 255.0; L.c[2] = B_ / 255.0; L.s = OGLOW_S[i]; OPX[nOPX++] = L; }
    if (nOPX != n0) OPX_VER++;
    render3dB(dl);
    if (nOPX != n0) { nOPX = n0; OPX_VER++; } SPK_NL = 0;
    if (nSPKS) jdh__redraw();   /* 불꽃이 남아 있는 동안 계속 다시 그림 */
}
static void render3dB(DrawList *dl) {   /* oje.setAntiAliasing(true): 3D 를 가로 · 세로 2 배 판에 그린 뒤 줄여서 (선형 = 2×2 평균) 화면에 — 모서리 계단이 부드러워짐 */
#ifndef JB_WASM   /* HTML · APK 는 WebGL 이 이미 안티에일리어싱 (antialias: true) */
    if (OJE_AA && !GLON && gfx_oje() && SDL_RenderTargetSupported(ren)) {   /* GLManager 는 잠시 그대로 (판에 깊이 버퍼가 없음) */
        int w, h; pixSize(&w, &h);
        if (!AAT || AAW != w * 2 || AAH != h * 2) {
            if (AAT) SDL_DestroyTexture(AAT);
            AAT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w * 2, h * 2); AAW = w * 2; AAH = h * 2;
            if (AAT) { SDL_SetTextureScaleMode(AAT, SDL_ScaleModeLinear); SDL_SetTextureBlendMode(AAT, SDL_BLENDMODE_NONE); }
        }
        SDL_Texture *prevT = SDL_GetRenderTarget(ren);   /* (0.10.0a) PageJaw 게임 칸에 그리는 중이면 그 판으로 되돌림 */
        if (AAT && SDL_SetRenderTarget(ren, AAT) == 0) {
            int r, g, b; hexRGB(bgNow, &r, &g, &b);
            SDL_SetRenderDrawColor(ren, (Uint8)r, (Uint8)g, (Uint8)b, 255); SDL_RenderClear(ren);
            SDL_RenderSetScale(ren, 2, 2); AAOV[0] = w; AAOV[1] = h;
            { double q0 = perf_now(); render3dIn(dl); TT[5] += perf_now() - q0; }
            AAOV[0] = AAOV[1] = 0; SDL_RenderSetScale(ren, 1, 1);
            SDL_SetRenderTarget(ren, prevT);
            SDL_RenderCopy(ren, AAT, NULL, NULL);
            return;
        }
    }
#endif
    static int st = -1; static double tS, t0; static long nTri, nTer, nOb, nObD, nBat; static double mS[3]; static int nS; if (st < 0) st = getenv("JDH_R3_STATS") != NULL;   /* (0.10.1) JDH_R3_STATS=1: 3D 그리기 평균 ms · 삼각형 (2 초마다) */
    if (FL_ON < 0) { const char *e = getenv("JDH_FRAMELOG"); FL_ON = e && *e ? 1 : 0; }
    double a0 = st || FL_ON > 0 ? perf_now() : 0;
    memset(FBR, 0, sizeof FBR); R3_FB = 0; R3_BK[0] = R3_BK[1] = R3_BK[2] = R3_BK[3] = 0; R3_TERT = R3_OBJ = R3_OBJD = R3_BAT = 0; R3_MS[0] = R3_MS[1] = R3_MS[2] = 0;
    for (int q = 0; q < 4; q++) { SPK[q] = 0; SPKN[q] = 0; }
    mirPass(dl);
    { double q0 = perf_now(); render3dIn(dl); TT[5] += perf_now() - q0; }
    if (FL_ON > 0) {   /* JDH_FRAMELOG=파일: 0.5 초마다 요약 + JDH_FRAMELOG_MS (기본 12) ms 넘은 프레임 한 줄씩 (+ 3D 부분 · 그리기 밖: 입력 · 물리 · run · 잠금 (= 스크립트) · 잠) (실제 PC 의 끊김 원인 찾기) */
        static double lastS, w0, wMax, wSum, wCpu, wGl, wPr; static int wN; static FILE *ff; static long fc0[8]; if (!ff) { ff = fopen(getenv("JDH_FRAMELOG"), "w"); if (!ff) FL_ON = 0; }
        double e_ = perf_now(), fr = lastS ? a0 - lastS : 0, cpu = e_ - a0 - R3_MS[2]; lastS = a0; if (!w0) w0 = a0;
        static double prevGl, prevCpu, prevPr; static long pc[8];
        static double flMs = -1; if (flMs < 0) { const char *e = getenv("JDH_FRAMELOG_MS"); flMs = e ? atof(e) : 12; }   /* 이보다 긴 프레임은 한 줄씩 (165 Hz 한 프레임 = 6 ms) */
        if (ff && fr > flMs) fprintf(ff, "  끊김 %.0f ms (지난 프레임: 3D CPU %.1f · GL/GPU %.1f · 화면 내기 %.1f · 나머지 %.1f · 텍스쳐 올림 %ld KB · 만들기 %ld · 밉맵 %ld (%ld KB) · 붙박이 버퍼 %ld KB · 흘림 %ld KB · 굽기 %ld · 그림나무 %ld)\n", fr, prevCpu, prevGl, prevPr, fr - prevCpu - prevGl - prevPr, pc[0] >> 10, pc[4], pc[1], pc[2] >> 10, pc[3] >> 10, pc[5] >> 10, pc[6], pc[7]);
        static double pv[16]; double cv[16] = {R3_MS[0], R3_MS[1], SPK[0], SPK[1], SPK[2], SPK[3], RT_FLR[0], RT_FLR[1], RT_FLR[2], RT_FLR[3], RT_FLR[4], RT_FLR[5], R3P[0], R3P[1], R3P[2], R3P[3]}; for (int q = 0; q < 6; q++) RT_FLR[q] = 0;
        double pin[4] = {RD_PIN[0], RD_PIN[1], RD_PIN[2], RD_PIN[3]}; RD_PIN[0] = RD_PIN[1] = RD_PIN[2] = RD_PIN[3] = 0;
        static double ttP[6], ttD[6], ttPv[6]; for (int q = 0; q < 6; q++) { ttD[q] = TT[q] - ttP[q]; ttP[q] = TT[q]; }
        if (ff && fr > flMs) fprintf(ff, "    └ 3D: 지형 %.1f · 정렬 %.1f · 굽기 %.1f · 풀 %.1f · 풀색 %.1f · 그림나무 %.1f · 준비 %.1f · 격자 %.1f · 물체 %.1f · 층 %.1f [지형 그림 %.1f · 지형 메쉬 %.1f · 풀 %.1f · 붙박이 목록 %.1f] │ 밖: 입력 %.1f (이벤트 %.0f · SDL 펌프 %.1f · 처리 최대 %.1f · 마우스 이동 %.0f) · 물리 %.1f · run 기다림 %.1f · 잠금 기다림 %.1f · 잠 %.1f (넘침 최대 %.1f) · 엔진 프레임 일 %.1f · 그리기 앞 %.1f · 2D %.1f (3D 위 표시 %.1f · 2D 물체 %.1f · UI %.1f) · 그리기 전체 %.1f\n", pv[0], pv[1], pv[2], pv[3], pv[4], pv[5], pv[12], pv[13], pv[14], pv[15], ttPv[2], ttPv[3], ttPv[4], ttPv[0], cv[6], pin[0], pin[1], pin[2], pin[3], cv[7], cv[8], cv[9], cv[10], cv[11], RT_FLR[6], GPF[0], GPF[1], GPS[0], GPS[1], GPS[2], RT_FLR[7]);
        memcpy(pv, cv, sizeof pv); memcpy(ttPv, ttD, sizeof ttPv); RT_FLR[6] = RT_FLR[7] = 0;
        wN++; wSum += fr; if (fr > wMax) wMax = fr; wCpu += cpu; wGl += R3_MS[2]; wPr += FL_PRES;
        prevGl = R3_MS[2]; prevCpu = cpu; prevPr = FL_PRES; FL_PRES = 0; for (int q = 0; q < 8; q++) { pc[q] = FLC[q] - fc0[q]; fc0[q] = FLC[q]; }
        if (ff && a0 - w0 >= 500) { fprintf(ff, "%.1f s · fps %.1f · 최악 %.0f ms · 평균 3D CPU %.1f · GL/GPU %.1f · 화면 내기 %.1f · 나머지 %.1f · 삼각형 %d · 붙박이 %d\n", a0 / 1000, wN * 1000.0 / (a0 - w0), wMax, wCpu / wN, wGl / wN, wPr / wN, (wSum - wCpu - wGl - wPr) / wN, nT3B, FL_RIT); fflush(ff); w0 = a0; wN = 0; wMax = wSum = wCpu = wGl = wPr = 0; }
    }
    static double spkMs = -1; if (spkMs < 0) { const char *e = getenv("JDH_SPKMS"); spkMs = e ? atof(e) : 0; }   /* 개발용: CPU 몫 (굽기·풀·풀색·그림) 이 n ms 넘는 프레임도 찍음 */
    if (st && (perf_now() - a0 > 150 || (spkMs > 0 && SPK[0] + SPK[1] + SPK[2] + SPK[3] > spkMs))) fprintf(stderr, "[spike] %.0f ms · 굽기 %.0f (%ld) · 풀 %.0f (%ld) · 풀색 %.0f (%ld) · 지형 %.0f 정렬 %.0f GL %.0f\n", perf_now() - a0, SPK[0], SPKN[0], SPK[1], SPKN[1], SPK[2], SPKN[2], R3_MS[0], R3_MS[1], R3_MS[2]);
    if (st) { tS += perf_now() - a0; nTri += nT3B; nTer += R3_TERT; nOb += R3_OBJ; nObD += R3_OBJD; nBat += R3_BAT; for (int q = 0; q < 3; q++) mS[q] += R3_MS[q]; nS++; if (!t0) t0 = a0; if (a0 - t0 > 2000) { fprintf(stderr, "[r3] %.2f ms · tris %ld (지형 %ld) · 물체 %ld (건너뜀 %ld) · 묶음 %ld · 지형 %.1f 정렬 %.1f GL %.1f ms · %s\n", tS / nS, nTri / nS, nTer / nS, nOb / nS, nObD / nS, nBat / nS, mS[0] / nS, mS[1] / nS, mS[2] / nS, GLON ? "GL" : "SW"); fprintf(stderr, "[ct] 고르기 %.1f · 그림 %.1f (%ld) · 모델 %.1f ms (%ld · 삼각형 %ld · 붙박이 %ld · 인스턴스 %ld · 칸째 그림 %ld)\n", CT_MS[0] / nS, CT_MS[1] / nS, CT_N[1] / nS, CT_MS[2] / nS, CT_N[2] / nS, CT_N[3] / nS, RT_NM / nS, R3_INST / nS, IMPC_N / nS); fprintf(stderr, "[lod] 한도 배율 %.2f · 꼭짓점 %.0f\n", LODK, LODCp);
#if defined(__GLIBC__) && !defined(JB_WASM)
#if __GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33)
{ struct mallinfo2 mi = mallinfo2(); fprintf(stderr, "[mem] 힙 %.1f MB (큰 블록 %.1f MB)\n", (mi.uordblks + mi.hblkhd) / 1048576.0, mi.hblkhd / 1048576.0); }
#else   /* glibc 2.28 대상 (tools/linux/build.sh) 에는 mallinfo2 가 없음 */
{ struct mallinfo mi = mallinfo(); fprintf(stderr, "[mem] 힙 %.1f MB (큰 블록 %.1f MB)\n", ((double)(unsigned)mi.uordblks + (unsigned)mi.hblkhd) / 1048576.0, (unsigned)mi.hblkhd / 1048576.0); }
#endif
#endif
 fprintf(stderr, "[bat] 인스턴스 %ld · 낱 모델 %ld · 풀 %ld · 지형 %ld (먼 묶음 %ld) 안보임 %ld 가까움 %ld 텍없음 %ld 지남 %ld 사본 %ld  해상 %ld 페이드 %ld\n", R3_BK[0], R3_BK[1], R3_BK[2], R3_BK[3], R3_FB, FBR[0], FBR[1], FBR[2], FBR[3], FBR[4], FBR[5], FBR[6]); RT_NM = 0; R3_INST = 0; memset(CT_MS, 0, sizeof CT_MS); memset(CT_N, 0, sizeof CT_N); IMPC_N = 0; tS = 0; nTri = nTer = nOb = nObD = nBat = 0; mS[0] = mS[1] = mS[2] = 0; nS = 0; t0 = a0; } }
}
/* jook 몸 테두리 (jook.setBoxVisible) — 상자 = 모서리 12 개 · 공 = 큰 원 3 개 · 트리거는 노랑 · 그 밖은 초록 (render3d 의 카메라 그대로) */
static int w3s(const double *p, float *x, float *y) {
    double d[3] = {p[0] - C3E[0], p[1] - C3E[1], p[2] - C3E[2]}, c[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)};
    if (c[2] < NEAR3) return 0; *x = (float)(C3W / 2 + C3f * c[0] / c[2]); *y = (float)(C3H / 2 - C3f * c[1] / c[2]); return 1;
}
static void wline(const double *a, const double *b) { SDL_FPoint p[2]; if (w3s(a, &p[0].x, &p[0].y) && w3s(b, &p[1].x, &p[1].y)) SDL_RenderDrawLinesF(ren, p, 2); }   /* 작은 SDL (wasm) 은 DrawLinesF 만 */
/* (0.9.6b) Emulator 편집 손잡이 — 옮기기 (화살표) · 크기 (끝 네모) · 돌리기 (고리) · X 빨강 · Y 초록 · Z 파랑 (화면 픽셀 · 그린 뒤 마우스가 이것으로 고름) */
static struct { int on, dim; float o[2], a[3][2], ring[3][33][2]; int rok[3][33]; double L, ax[3][3]; } GZ;
static const Uint8 GZC[3][3] = {{235, 77, 75}, {106, 186, 76}, {72, 126, 232}};
static void gzLine(float x0, float y0, float x1, float y1) {   /* 굵기 3 픽셀 */
    float dx = x1 - x0, dy = y1 - y0, L = sqrtf(dx * dx + dy * dy); if (L < 1e-3f) return;
    for (int d = -1; d <= 1; d++) { float nx = -dy / L * d, ny = dx / L * d; SDL_FPoint p[2] = {{x0 + nx, y0 + ny}, {x1 + nx, y1 + ny}}; SDL_RenderDrawLinesF(ren, p, 2); }
}
static void gzHead(float x0, float y0, float x1, float y1) {
    float dx = x1 - x0, dy = y1 - y0, L = sqrtf(dx * dx + dy * dy); if (L < 1e-3f) return; float ux = dx / L, uy = dy / L;
    if (EMU_TOOL == 0 || EMU_TOOL == 3) { SDL_FPoint p[4] = {{x1 + ux * 12, y1 + uy * 12}, {x1 - uy * 6, y1 + ux * 6}, {x1 + uy * 6, y1 - ux * 6}, {x1 + ux * 12, y1 + uy * 12}}; SDL_RenderDrawLinesF(ren, p, 4); for (int t = 1; t < 6; t++) { SDL_FPoint q[2] = {{x1 - uy * t, y1 + ux * t}, {x1 + uy * t, y1 - ux * t}}; q[0].x += ux * (6 - t) * 2; q[0].y += uy * (6 - t) * 2; q[1].x += ux * (6 - t) * 2; q[1].y += uy * (6 - t) * 2; SDL_RenderDrawLinesF(ren, q, 2); } }
    else for (int t = -5; t <= 5; t++) { SDL_FPoint q[2] = {{x1 - 5, y1 + t}, {x1 + 5, y1 + t}}; SDL_RenderDrawLinesF(ren, q, 2); }
}
static void gzRingDraw(int k) {
    SDL_SetRenderDrawColor(ren, GZC[k][0], GZC[k][1], GZC[k][2], 255);
    for (int i = 0; i < 32; i++) if (GZ.rok[k][i] && GZ.rok[k][i + 1]) gzLine(GZ.ring[k][i][0], GZ.ring[k][i][1], GZ.ring[k][i + 1][0], GZ.ring[k][i + 1][1]);
}
static void gzPivotMark(float cx, float cy) {   /* 피벗 표시 = 노란 동그라미 + 십자 */
    SDL_SetRenderDrawColor(ren, 255, 214, 0, 255); SDL_FPoint p[25];
    for (int r = 9; r <= 10; r++) { for (int i = 0; i <= 24; i++) { double a = i * M_PI / 12; p[i].x = (float)(cx + r * cos(a)); p[i].y = (float)(cy + r * sin(a)); } SDL_RenderDrawLinesF(ren, p, 25); }
    SDL_FPoint h[2] = {{cx - 14, cy}, {cx + 14, cy}}, v[2] = {{cx, cy - 14}, {cx, cy + 14}}; SDL_RenderDrawLinesF(ren, h, 2); SDL_RenderDrawLinesF(ren, v, 2);
}
static void gzDraw3(const double *c, const double *R, const double *rot, int grp) {   /* 3D (render3d 의 카메라 그대로) */
    float cx, cy; if (!w3s(c, &cx, &cy)) return;
    double d[3] = {c[0] - C3E[0], c[1] - C3E[1], c[2] - C3E[2]}, z = dot3(d, C3F); if (z < NEAR3) return;
    double L = 90.0 * z / C3f; GZ.L = L; GZ.o[0] = cx; GZ.o[1] = cy; GZ.dim = 3; GZ.on = 1;
    double ry = rot[1] * D2R;
    for (int k = 0; k < 3; k++) {
        double *A = GZ.ax[k];
        if (EMU_TOOL == 2) { if (k == 0) { A[0] = cos(ry); A[1] = 0; A[2] = -sin(ry); } else if (k == 1) { A[0] = 0; A[1] = 1; A[2] = 0; } else { A[0] = R[2]; A[1] = R[5]; A[2] = R[8]; } }   /* 각도 = Ry · Rx · Rz: y 는 세계 Y · x 는 Y 로 돌린 X · z 는 제 Z */
        else if (EMU_TOOL == 1) { A[0] = R[k]; A[1] = R[3 + k]; A[2] = R[6 + k]; }
        else { A[0] = k == 0; A[1] = k == 1; A[2] = k == 2; }   /* 옮기기 · 피벗 = 세계 축 */
        if (EMU_TOOL == 2) {
            double u[3], v[3], t[3] = {fabs(A[0]) < .9, fabs(A[0]) >= .9, 0}; cross3(A, t, u); norm3(u); cross3(A, u, v);
            for (int i = 0; i <= 32; i++) { double a = i * M_PI / 16, P[3]; for (int q = 0; q < 3; q++) P[q] = c[q] + L * .8 * (cos(a) * u[q] + sin(a) * v[q]); GZ.rok[k][i] = w3s(P, &GZ.ring[k][i][0], &GZ.ring[k][i][1]); }
            gzRingDraw(k);
        } else {
            if (grp && EMU_TOOL == 1) { GZ.a[k][0] = cx; GZ.a[k][1] = cy; continue; }   /* 묶음은 크기 없음 */
            double P[3] = {c[0] + A[0] * L, c[1] + A[1] * L, c[2] + A[2] * L};
            if (!w3s(P, &GZ.a[k][0], &GZ.a[k][1])) { GZ.a[k][0] = cx; GZ.a[k][1] = cy; continue; }
            SDL_SetRenderDrawColor(ren, GZC[k][0], GZC[k][1], GZC[k][2], 255); gzLine(cx, cy, GZ.a[k][0], GZ.a[k][1]); gzHead(cx, cy, GZ.a[k][0], GZ.a[k][1]);
        }
    }
    if (EMU_TOOL == 3) gzPivotMark(cx, cy);
}
#ifndef JB_WASM
static void camIcon(const double *eye, const double *at, double s, int main) {   /* 몸통 (상자) + 필름 통 둘 + 렌즈 (앞으로 벌어진 사각뿔) · 보는 곳까지 점선 */
    double f[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]}, L = sqrt(dot3(f, f)); if (L < 1e-9) return; for (int q = 0; q < 3; q++) f[q] /= L;
    double up[3] = {0, 1, 0}, r[3], u[3]; cross3(f, up, r); if (sqrt(dot3(r, r)) < 1e-6) { double z[3] = {0, 0, 1}; cross3(f, z, r); } norm3(r); cross3(r, f, u);
    if (main) SDL_SetRenderDrawColor(ren, 120, 220, 255, 255); else SDL_SetRenderDrawColor(ren, 170, 180, 200, 255);
    double c[3], P[8][3]; for (int q = 0; q < 3; q++) c[q] = eye[q] - f[q] * s * 0.55;
    for (int k = 0; k < 8; k++) { double a = k & 1 ? 0.32 : -0.32, b = k & 2 ? 0.26 : -0.26, d = k & 4 ? 0.5 : -0.5; for (int q = 0; q < 3; q++) P[k][q] = c[q] + (r[q] * a + u[q] * b + f[q] * d) * s; }
    for (int k = 0; k < 8; k++) for (int b = 1; b < 8; b <<= 1) if (!(k & b)) wline(P[k], P[k | b]);
    for (int w = 0; w < 2; w++) { double o[3], prev[3]; for (int q = 0; q < 3; q++) o[q] = c[q] + u[q] * s * 0.5 + f[q] * s * (w ? 0.24 : -0.26);   /* 필름 통 (원) */
        for (int i = 0; i <= 16; i++) { double t = i * M_PI / 8, p[3]; for (int q = 0; q < 3; q++) p[q] = o[q] + (u[q] * cos(t) + f[q] * sin(t)) * s * 0.24; if (i) wline(prev, p); memcpy(prev, p, sizeof p); } }
    double E[4][3]; for (int k = 0; k < 4; k++) { double a = k & 1 ? 0.3 : -0.3, b = k & 2 ? 0.24 : -0.24; for (int q = 0; q < 3; q++) E[k][q] = eye[q] + (f[q] * 0.45 + r[q] * a + u[q] * b) * s; }
    double B[3]; for (int q = 0; q < 3; q++) B[q] = eye[q] - f[q] * s * 0.05;
    for (int k = 0; k < 4; k++) wline(B, E[k]); wline(E[0], E[1]); wline(E[1], E[3]); wline(E[3], E[2]); wline(E[2], E[0]);
    SDL_SetRenderDrawColor(ren, main ? 120 : 170, main ? 220 : 180, 255, 110);
    for (int i = 0; i < 24; i += 2) { double a[3], b[3]; for (int q = 0; q < 3; q++) { a[q] = eye[q] + (at[q] - eye[q]) * i / 24.0; b[q] = eye[q] + (at[q] - eye[q]) * (i + 1) / 24.0; } wline(a, b); }
}
static void emuCamIcons(const Cam3 *game) {
    double ve[3] = {CAM3.eye[0], CAM3.eye[1], CAM3.eye[2]};
    static double E[16][3], A[16][3]; int mi = -1, n = gfx_yun_cams(E, A, &mi, 16);
    if (!n) { memcpy(E[0], game->eye, sizeof E[0]); memcpy(A[0], game->at, sizeof A[0]); n = 1; mi = 0; }
    else if (mi >= 0) { memcpy(E[mi], game->eye, sizeof E[mi]); memcpy(A[mi], game->at, sizeof A[mi]); }
    for (int i = 0; i < n; i++) { double d[3] = {E[i][0] - ve[0], E[i][1] - ve[1], E[i][2] - ve[2]}, s = fmin(3, fmax(0.25, sqrt(dot3(d, d)) * 0.06)); camIcon(E[i], A[i], s, i == mi); }
    static double rp[80][3], kp[64][3];
    for (int a = 0; ; a++) { int nk = 0, m = gfx_kef_cam_path(a, rp, 80, kp, 64, &nk); if (m < 0) break;   /* 카메라 키프레임: 눈이 지나는 길 (하늘색) · 키프레임 (마름모) */
        SDL_SetRenderDrawColor(ren, 120, 220, 255, 255); for (int i = 1; i < m; i++) wline(rp[i - 1], rp[i]);
        for (int i = 0; i < nk; i++) { float x, y; if (!w3s(kp[i], &x, &y)) continue; for (int t = -6; t <= 6; t++) { float h = 6 - fabsf((float)t); SDL_FPoint q[2] = {{x - h, y + t}, {x + h, y + t}}; SDL_RenderDrawLinesF(ren, q, 2); } } }
}
#endif
static void gzDraw2(float cx, float cy, double ppu, double ang) {   /* 2D (화면 픽셀 · 위 = +y) */
    GZ.on = 1; GZ.dim = 2; GZ.o[0] = cx; GZ.o[1] = cy; GZ.L = 80 / (ppu > 1e-9 ? ppu : 1);
    double a = EMU_TOOL == 1 ? ang * D2R : 0;
    if (EMU_TOOL == 2) {
        GZ.ax[2][0] = 0; GZ.ax[2][1] = 0; GZ.ax[2][2] = -1;   /* 보는 쪽 (2D 각도 + = 시계 반대) */
        for (int i = 0; i <= 32; i++) { double t = i * M_PI / 16; GZ.ring[2][i][0] = (float)(cx + 64 * cos(t)); GZ.ring[2][i][1] = (float)(cy - 64 * sin(t)); GZ.rok[2][i] = 1; }
        gzRingDraw(2); return;
    }
    for (int k = 0; k < 2; k++) {
        double ux = k == 0 ? cos(a) : -sin(a), uy = k == 0 ? sin(a) : cos(a);
        GZ.ax[k][0] = ux; GZ.ax[k][1] = uy; GZ.ax[k][2] = 0;
        GZ.a[k][0] = (float)(cx + ux * 80); GZ.a[k][1] = (float)(cy - uy * 80);
        SDL_SetRenderDrawColor(ren, GZC[k][0], GZC[k][1], GZC[k][2], 255); gzLine(cx, cy, GZ.a[k][0], GZ.a[k][1]); gzHead(cx, cy, GZ.a[k][0], GZ.a[k][1]);
    }
    if (EMU_TOOL == 3) gzPivotMark(cx, cy);
}
/* (0.9.7a) 발광 — 오브젝트 창에서 누른 것 (금색) · 오버레이로 고른 것 (주황) · 다중 선택 (하늘색): 화면에 비친 모양의 볼록 껍질을 몇 겹으로 (벽 너머도 보임) */
static SDL_FPoint OVB[2]; static int OVBOK;   /* 오버레이로 고른 것의 화면 상자 (픽셀) — 도구 단추를 그 옆에 */
static int hullF(SDL_FPoint *p, int n, SDL_FPoint *h) {   /* 볼록 껍질 (monotone chain · p 는 정렬됨) */
    for (int i = 1; i < n; i++) { SDL_FPoint t = p[i]; int j = i - 1; while (j >= 0 && (p[j].x > t.x || (p[j].x == t.x && p[j].y > t.y))) { p[j + 1] = p[j]; j--; } p[j + 1] = t; }
    int k = 0;
    for (int i = 0; i < n; i++) { while (k >= 2 && (h[k - 1].x - h[k - 2].x) * (p[i].y - h[k - 2].y) - (h[k - 1].y - h[k - 2].y) * (p[i].x - h[k - 2].x) <= 0) k--; h[k++] = p[i]; }
    for (int i = n - 2, t = k + 1; i >= 0; i--) { while (k >= t && (h[k - 1].x - h[k - 2].x) * (p[i].y - h[k - 2].y) - (h[k - 1].y - h[k - 2].y) * (p[i].x - h[k - 2].x) <= 0) k--; h[k++] = p[i]; }
    return k > 1 ? k - 1 : k;
}
static void emuGlowDraw(SDL_FPoint *p, int n, int c) {
    static const Uint8 GC[3][3] = {{255, 209, 102}, {255, 159, 67}, {94, 200, 255}};
    static SDL_FPoint h[1100], q[1100]; if (n < 2) return; if (n > 1024) n = 1024;
    int m = hullF(p, n, h); if (m < 2) return;
    float cx = 0, cy = 0; for (int i = 0; i < m; i++) { cx += h[i].x; cy += h[i].y; } cx /= m; cy /= m;
    if (c == 1) for (int i = 0; i < m; i++) { if (!OVBOK) { OVB[0] = OVB[1] = h[i]; OVBOK = 1; } OVB[0].x = fminf(OVB[0].x, h[i].x); OVB[0].y = fminf(OVB[0].y, h[i].y); OVB[1].x = fmaxf(OVB[1].x, h[i].x); OVB[1].y = fmaxf(OVB[1].y, h[i].y); }
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    for (int pass = 6; pass >= 0; pass--) {
        float e = 1.5f + pass * 1.5f; SDL_SetRenderDrawColor(ren, GC[c][0], GC[c][1], GC[c][2], (Uint8)(pass == 0 ? 255 : 170 / (pass + 1)));
        for (int i = 0; i < m; i++) { float dx = h[i].x - cx, dy = h[i].y - cy, d = sqrtf(dx * dx + dy * dy); if (d < 1e-3f) d = 1e-3f; q[i].x = h[i].x + dx / d * e; q[i].y = h[i].y + dy / d * e; }
        q[m] = q[0]; SDL_RenderDrawLinesF(ren, q, m + 1);
    }
}
static void glow3(void) {   /* render3d 바로 뒤 (그 카메라 그대로) */
    Obj *v[256]; int col[256], n = gfx_emu_glow(v, col, 256); static SDL_FPoint P[1100];
    for (int i = 0; i < n; i++) {
        Obj *o = v[i]; if (o->kind != OK_M3D || !o->m3) continue; M3 *m = o->m3; int np = 0;
        XF3 xf = {{o->scale[0], o->scale[1], m->sz}, {o->pos[0], o->pos[1], m->z}, cos(m->rot[0] * D2R), sin(m->rot[0] * D2R), cos(m->rot[1] * D2R), sin(m->rot[1] * D2R), cos(m->rot[2] * D2R), sin(m->rot[2] * D2R)};
        double W[3], Cm[3];
        if (m->model && m->model->nv) { int st = m->model->nv / 1000 + 1; for (int k = 0; k < m->model->nv && np < 1024; k += st) { xf3(&xf, m->model->v[k][0], m->model->v[k][1], m->model->v[k][2], W, Cm); if (w3s(W, &P[np].x, &P[np].y)) np++; } }
        else for (int k = 0; k < 8; k++) { xf3(&xf, k & 1 ? .5 : -.5, k & 2 ? .5 : -.5, k & 4 ? .5 : -.5, W, Cm); if (w3s(W, &P[np].x, &P[np].y)) np++; }
        emuGlowDraw(P, np, col[i]);
    }
}
/* 오버레이 도구 단추 (고른 것 옆 · 세로): 옮기기 · 크기 · 돌리기 · 피벗 (켜고 끔) · ModelList · 닫기 */
#define OVN 6
static void ovlRect(int i, float *x, float *y, float *s) {
    int pw, ph; pixSize(&pw, &ph); float k = (float)fmax(1, pw / 1280.0); *s = 28 * k;
    float bx = OVB[1].x + 12 * k, by = OVB[0].y; if (bx + *s > pw - 4) bx = OVB[0].x - 12 * k - *s; if (bx < 4) bx = 4;
    if (by + OVN * (*s + 3 * k) > ph - 4) by = ph - 4 - OVN * (*s + 3 * k); if (by < 4) by = 4;
    *x = bx; *y = by + i * (*s + 3 * k);
}
static void gtmIcon(int t, float x, float y, float s);
static void ovlDraw(void) {
    if (!EMU_OVL || !OVBOK) return;
    for (int i = 0; i < OVN; i++) {
        float x, y, s; ovlRect(i, &x, &y, &s); int on = i < 3 ? EMU_TOOL == i : i == 3 ? EMU_TOOL == 3 : 0;
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ren, on ? 74 : i == 5 ? 60 : 30, on ? 136 : 33, on ? 255 : 38, on ? 220 : 190); SDL_FRect b = {x, y, s, s}; SDL_RenderFillRectF(ren, &b);
        SDL_SetRenderDrawColor(ren, 255, 159, 67, 200); { SDL_FPoint e[5] = {{x, y}, {x + s, y}, {x + s, y + s}, {x, y + s}, {x, y}}; SDL_RenderDrawLinesF(ren, e, 5); }
        SDL_SetRenderDrawColor(ren, 255, 255, 255, 235);
        if (i < 4) gtmIcon(i, x, y, s);
        else if (i == 4) { float cx = x + s / 2, cy = y + s / 2, r = s * .28f; SDL_FPoint d[5] = {{cx, cy - r}, {cx + r, cy}, {cx, cy + r}, {cx - r, cy}, {cx, cy - r}}; SDL_RenderDrawLinesF(ren, d, 5); SDL_FRect c = {cx - 2, cy - 2, 4, 4}; SDL_RenderFillRectF(ren, &c); }   /* ◇ ModelList */
        else { float r = s * .25f, cx = x + s / 2, cy = y + s / 2; gzLine(cx - r, cy - r, cx + r, cy + r); gzLine(cx - r, cy + r, cx + r, cy - r); }
    }
}
static int ovlHit(double px, double py) { if (!EMU_OVL || !OVBOK) return -1; for (int i = 0; i < OVN; i++) { float x, y, s; ovlRect(i, &x, &y, &s); if (px >= x && px < x + s && py >= y && py < y + s) return i; } return -1; }
/* (0.9.6b) 편집 도구 메뉴 — 창 오른쪽 위 작은 단추 넷 (옮기기 · 크기 · 돌리기 · 피벗) · 누르면 도구가 바뀜 (W · R · E · T 와 같음) */
static const int GTM_ORD[4] = {0, 1, 2, 3};
static void gtmRect(int i, float *x, float *y, float *s) { int pw, ph; pixSize(&pw, &ph); float k = (float)fmax(1, unitPx() > 0 ? pw / 1280.0 : 1); *s = 30 * k; *x = pw - (4 - i) * (*s + 4 * k) - 6 * k; *y = 8 * k; }
static void gtmIcon(int t, float x, float y, float s) {
    float cx = x + s / 2, cy = y + s / 2, r = s * .3f;
    if (t == 0) { gzLine(cx - r, cy, cx + r, cy); gzLine(cx, cy - r, cx, cy + r); for (int d = 0; d < 4; d++) { float ux = d == 0 ? 1 : d == 1 ? -1 : 0, uy = d == 2 ? 1 : d == 3 ? -1 : 0; SDL_FPoint p[3] = {{cx + ux * r - uy * 4 - ux * 4, cy + uy * r + ux * 4 - uy * 4}, {cx + ux * (r + 1), cy + uy * (r + 1)}, {cx + ux * r + uy * 4 - ux * 4, cy + uy * r - ux * 4 - uy * 4}}; SDL_RenderDrawLinesF(ren, p, 3); } }
    else if (t == 1) { SDL_FPoint b[5] = {{cx - r, cy - r * .2f}, {cx + r * .2f, cy - r * .2f}, {cx + r * .2f, cy + r}, {cx - r, cy + r}, {cx - r, cy - r * .2f}}; SDL_RenderDrawLinesF(ren, b, 5); gzLine(cx, cy, cx + r, cy - r); SDL_FPoint h[3] = {{cx + r - 6, cy - r}, {cx + r, cy - r}, {cx + r, cy - r + 6}}; SDL_RenderDrawLinesF(ren, h, 3); }
    else if (t == 2) { SDL_FPoint p[22]; for (int i = 0; i < 22; i++) { double a = (40 + i * 13) * M_PI / 180; p[i].x = (float)(cx + r * cos(a)); p[i].y = (float)(cy - r * sin(a)); } SDL_RenderDrawLinesF(ren, p, 22); for (int i = 20; i < 22; i++) {} SDL_FPoint h[3] = {{p[21].x - 5, p[21].y - 3}, {p[21].x, p[21].y}, {p[21].x + 1, p[21].y - 6}}; SDL_RenderDrawLinesF(ren, h, 3); }
    else { gzPivotMark(cx, cy); }
}
static void gtmDraw(void) {
    for (int i = 0; i < 4; i++) {
        float x, y, s; gtmRect(i, &x, &y, &s); int on = EMU_TOOL == GTM_ORD[i];
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ren, on ? 74 : 30, on ? 136 : 33, on ? 255 : 38, on ? 210 : 170); SDL_FRect b = {x, y, s, s}; SDL_RenderFillRectF(ren, &b);
        SDL_SetRenderDrawColor(ren, 255, 255, 255, on ? 255 : 200); gtmIcon(GTM_ORD[i], x, y, s);
    }
}
static int gtmHit(double px, double py) { for (int i = 0; i < 4; i++) { float x, y, s; gtmRect(i, &x, &y, &s); if (px >= x && px < x + s && py >= y && py < y + s) return GTM_ORD[i]; } return -1; }
static void boxWire(DrawList *dl) {
    for (int i = 0; i < dl->n; i++) {
        Obj *o = dl->v[i]; if (o->kind != OK_M3D || !o->m3 || !o->m3->body || o->m3->body == 3) continue;   /* 묶음 (body 3) 은 부분만 그림 */
        M3 *m = o->m3; double c[3] = {o->pos[0] + m->boff[0], o->pos[1] + m->boff[1], m->z + m->boff[2]};
        if (m->btrig) SDL_SetRenderDrawColor(ren, 255, 214, 0, 255); else SDL_SetRenderDrawColor(ren, 77, 226, 120, 255);
        if (m->body == 4) {   /* (0.10.1) 폴리곤 몸: 껍질 모서리 · 공 · 삼각형 (3000 개까지) */
            JPoly *P = m->poly; if (!P || P->key[9] != 1) continue;
            for (int k = 0; k < P->nh; k++) { JHull *H = &P->h[k]; for (int e = 0; e < H->ne; e++) wline(H->v[H->e[e][0]], H->v[H->e[e][1]]); }
            for (int k = 0; k < P->ns; k++) for (int ax = 0; ax < 3; ax++) for (int q = 0; q < 24; q++) {
                double a0 = q * 2 * M_PI / 24, a1 = (q + 1) * 2 * M_PI / 24, p0[3], p1[3]; int u = (ax + 1) % 3, v = (ax + 2) % 3;
                for (int z = 0; z < 3; z++) { p0[z] = P->s[k][z]; p1[z] = P->s[k][z]; }
                p0[u] += P->s[k][3] * cos(a0); p0[v] += P->s[k][3] * sin(a0); p1[u] += P->s[k][3] * cos(a1); p1[v] += P->s[k][3] * sin(a1); wline(p0, p1);
            }
            for (int k = 0; k < P->nt && k < 3000; k++) { wline(P->t[k], P->t[k] + 3); wline(P->t[k] + 3, P->t[k] + 6); wline(P->t[k] + 6, P->t[k]); }
            continue;
        }
        if (m->body == 1) {
            double h[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2}, P[8][3];
            for (int k = 0; k < 8; k++) { P[k][0] = c[0] + (k & 1 ? h[0] : -h[0]); P[k][1] = c[1] + (k & 2 ? h[1] : -h[1]); P[k][2] = c[2] + (k & 4 ? h[2] : -h[2]); }
            for (int k = 0; k < 8; k++) for (int b = 1; b < 8; b <<= 1) if (!(k & b)) wline(P[k], P[k | b]);
        } else {
            for (int ax = 0; ax < 3; ax++) for (int k = 0; k < 32; k++) {
                double a0 = k * 2 * M_PI / 32, a1 = (k + 1) * 2 * M_PI / 32, p0[3], p1[3];
                for (int q = 0; q < 3; q++) { p0[q] = c[q]; p1[q] = c[q]; }
                int u = (ax + 1) % 3, v = (ax + 2) % 3;
                p0[u] += m->brad * cos(a0); p0[v] += m->brad * sin(a0); p1[u] += m->brad * cos(a1); p1[v] += m->brad * sin(a1);
                wline(p0, p1);
            }
        }
    }
}
static double errShown;
/* ---------- 격자 타일 합치기 (그릴 때만 · 0.9.3c) ----------
 *   그리기 목록에서 이어진 '평범한 사각형' (텍스쳐 · 회전 · 빛 번짐 · 덧칠 · 넛지 없음) 이 같은 레이어 · 같은 크기 · 같은 격자 (크기 간격) 에
 *   칸이 겹치지 않게 놓여 있으면 (오브젝트로 만든 타일맵) 서로 겹치지 않으므로 그리는 차례를 바꿔도 화면이 같음 →
 *   같은 색 · 투명도끼리 직사각형으로 합쳐 큰 사각형 하나로 그림. 합친 결과는 (첫 오브젝트 · 개수 · 칸 · 색의 해시) 로 기억해 바뀌지 않으면 다시 셈하지 않음 */
static int plainTile(Obj *o) {
    return o->kind == OK_RECT && !o->ui && !o->soft && !(o->hasTex && o->tex.ref) && o->angle == 0 && !(o->hasGlow && o->glowS > 0) && !(o->hasOv && o->ovA > 0) && !o->hasNud && o->alpha != 0 && o->scale[0] != 0 && o->scale[1] != 0;
}
typedef struct { uint32_t c; int x, y, w, h; } TRect;
typedef struct { uint32_t c; int x, y; } TCell;
typedef struct { Obj *o; double x, y, w, h; char color[8]; int alpha, layer; } TSnap;   /* 합칠 때 본 그 오브젝트의 모습 */
typedef struct { Obj *first; int n; TSnap *snap; TRect *r; int nr; unsigned age; int miss; long missF; long offUntil; } TCache;
static int tileOff = -1;   /* JDH_NO_TILE_MERGE=1 = 합치지 않음 (비교 시험용) */
static TCache TC[16]; static unsigned tcAge; static long tcFrame;
static TCell *tCell; static int capCell; static uint64_t *tSet; static int capSet;
static uint64_t mix64(uint64_t z) { z += 0x9e3779b97f4a7c15ULL; z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static int cellCmp(const void *a, const void *b) { const TCell *p = a, *q = b; if (p->c != q->c) return p->c < q->c ? -1 : 1; if (p->y != q->y) return p->y < q->y ? -1 : 1; return (p->x > q->x) - (p->x < q->x); }
static int spanCmp(const void *a, const void *b) { const TRect *p = a, *q = b; if (p->c != q->c) return p->c < q->c ? -1 : 1; if (p->x != q->x) return p->x < q->x ? -1 : 1; if (p->w != q->w) return p->w < q->w ? -1 : 1; return (p->y > q->y) - (p->y < q->y); }
static int snapSame(const TSnap *q, Obj *o) { return q->o == o && plainTile(o) && o->pos[0] == q->x && o->pos[1] == q->y && o->scale[0] == q->w && o->scale[1] == q->h && o->alpha == q->alpha && o->layer == q->layer && !memcmp(o->color, q->color, 8); }
static void tileDraw(TCache *E, double vx, double vy, double vw, double vh) {
    TSnap *f = &E->snap[0]; double w = fabs(f->w), h = fabs(f->h), ox = f->x, oy = f->y;
    for (int k = 0; k < E->nr; k++) {
        TRect *r = &E->r[k]; double W = r->w * w, H = r->h * h, cx = ox + (r->x + (r->w - 1) / 2.0) * w, cy = oy + (r->y + (r->h - 1) / 2.0) * h;
        if (fabs(cx - vx) - W / 2 > vw || fabs(cy - vy) - H / 2 > vh) continue;
        SDL_Color c = {(Uint8)(r->c >> 24), (Uint8)(r->c >> 16), (Uint8)(r->c >> 8), (Uint8)r->c};
        fillRectW(cx, cy, W, H, 0, c);
    }
}
/* 돌려줌 = 이 묶음의 끝 (i 면 묶음 아님) · *drawn = 합쳐서 그렸는지 (0 이면 부른 쪽이 i..끝-1 을 하나씩 그림 — 다음 오브젝트에서 다시 셈하지 않도록) */
static int tileRun(Obj **v, int i, int n, double vx, double vy, double vw, double vh, int *drawn) {
    Obj *f = v[i]; *drawn = 0;
    if (i + 16 > n) return i;
    /* ① 지난번 합친 것이 그대로면 (같은 오브젝트 · 같은 자리 · 크기 · 색) 그 결과로 그림 — 칸 모양을 다시 셈하지 않음 */
    TCache *E = NULL;
    for (int k = 0; k < 16; k++) if (TC[k].first == f && (TC[k].r || TC[k].offUntil)) { E = &TC[k]; break; }
    if (E && E->offUntil > tcFrame) return i + E->n <= n ? i + E->n : n;   /* 매 프레임 바뀌는 (움직이는) 묶음은 잠시 합치지 않음 — 지난번 길이만큼 그냥 그림 */
    if (E && E->r && i + E->n <= n) {
        int ok = 1; for (int k = 0; k < E->n; k++) if (!snapSame(&E->snap[k], v[i + k])) { ok = 0; break; }
        if (ok) { E->age = ++tcAge; E->miss = 0; tileDraw(E, vx, vy, vw, vh); *drawn = 1; return i + E->n; }
    }
    /* ② 새로 셈: 이어진 평범한 사각형 중 같은 레이어 · 크기 · 격자이고 칸이 겹치지 않는 데까지 */
    double w = fabs(f->scale[0]), h = fabs(f->scale[1]), ox = f->pos[0], oy = f->pos[1]; int layer = f->layer;
    int lim = n - i; if (capCell < lim) { capCell = lim + 256; tCell = jb_realloc(tCell, sizeof(TCell) * capCell); }
    int ss = 64; while (ss < lim * 2) ss <<= 1;
    if (capSet < ss) { capSet = ss; tSet = jb_realloc(tSet, sizeof(uint64_t) * capSet); }
    memset(tSet, 0, sizeof(uint64_t) * ss);
    int j = i, nc = 0;
    for (; j < n; j++) {
        Obj *o = v[j];
        if (!plainTile(o) || o->layer != layer || fabs(o->scale[0]) != w || fabs(o->scale[1]) != h) break;
        double fx = (o->pos[0] - ox) / w, fy = (o->pos[1] - oy) / h;
        if (fabs(fx) > 1e8 || fabs(fy) > 1e8) break;
        double rx = floor(fx + 0.5), ry = floor(fy + 0.5);
        if (fabs(fx - rx) > 1e-6 || fabs(fy - ry) > 1e-6) break;
        int ix = (int)rx, iy = (int)ry;
        uint64_t key = ((uint64_t)(uint32_t)ix << 32 | (uint32_t)iy) + 1;
        int slot = (int)(mix64(key) & (uint64_t)(ss - 1)), dup = 0;
        while (tSet[slot]) { if (tSet[slot] == key) { dup = 1; break; } slot = (slot + 1) & (ss - 1); }
        if (dup) break;   /* 같은 칸에 둘 = 겹침 → 차례가 중요하므로 여기서 끊음 */
        tSet[slot] = key;
        SDL_Color c = col(o->color, o->alpha < 0 ? 1 : o->alpha / 255.0);
        tCell[nc].c = (uint32_t)c.r << 24 | (uint32_t)c.g << 16 | (uint32_t)c.b << 8 | c.a; tCell[nc].x = ix; tCell[nc].y = iy; nc++;
    }
    if (nc < 16) return i;
    int miss = 0; long missF = 0;
    if (E) { miss = E->missF == tcFrame - 1 ? E->miss + 1 : 1; missF = tcFrame; }
    if (!E) for (int k = 0; k < 16; k++) if (!E || TC[k].age < E->age) E = &TC[k];
    free(E->r); free(E->snap); memset(E, 0, sizeof *E);
    E->first = f; E->miss = miss; E->missF = missF ? missF : tcFrame; E->age = ++tcAge;
    if (miss >= 4) { E->offUntil = tcFrame + 120; E->n = nc; return j; }   /* 4 프레임 연속 바뀜 → 2 초 동안 그냥 그림 */
    E->n = nc; E->snap = jb_alloc(sizeof(TSnap) * nc);
    for (int k = 0; k < nc; k++) { Obj *o = v[i + k]; TSnap *q = &E->snap[k]; q->o = o; q->x = o->pos[0]; q->y = o->pos[1]; q->w = o->scale[0]; q->h = o->scale[1]; memcpy(q->color, o->color, 8); q->alpha = o->alpha; q->layer = o->layer; }
    qsort(tCell, nc, sizeof(TCell), cellCmp);
    TRect *sp = jb_alloc(sizeof(TRect) * nc); int ns = 0;   /* 가로로 이어진 칸 */
    for (int k = 0; k < nc;) { int e = k + 1; while (e < nc && tCell[e].c == tCell[k].c && tCell[e].y == tCell[k].y && tCell[e].x == tCell[e - 1].x + 1) e++; sp[ns].c = tCell[k].c; sp[ns].x = tCell[k].x; sp[ns].y = tCell[k].y; sp[ns].w = e - k; sp[ns].h = 1; ns++; k = e; }
    qsort(sp, ns, sizeof(TRect), spanCmp);   /* 같은 (색 · x · 폭) 이 세로로 이어지면 합침 */
    int nr = 0;
    for (int k = 0; k < ns; k++) { if (nr && sp[nr - 1].c == sp[k].c && sp[nr - 1].x == sp[k].x && sp[nr - 1].w == sp[k].w && sp[nr - 1].y + sp[nr - 1].h == sp[k].y) sp[nr - 1].h++; else sp[nr++] = sp[k]; }
    E->r = sp; E->nr = nr;
    tileDraw(E, vx, vy, vw, vh); *drawn = 1;
    return j;
}
static double GP_MS[4]; static int GP_N;   /* JDH_R3_STATS: 그리기 목록 · 3D · 나머지 (2D) ms */
static void gamePaint(void) {
    double gpA = perf_now();
    nLH = 0;
    if (tileOff < 0) tileOff = getenv("JDH_NO_TILE_MERGE") != NULL;
    tcFrame++;
    int r, g, b; hexRGB(bgNow, &r, &g, &b);
    SDL_SetRenderDrawColor(ren, (Uint8)r, (Uint8)g, (Uint8)b, 255); SDL_RenderClear(ren);
    double gp0 = perf_now(); DrawList dl; gfx_draw_list(&dl); GP_MS[0] += perf_now() - gp0; GPF[0] = perf_now() - gpA;
    int w, h; pixSize(&w, &h);
    setView(0, &dl);
    double vx = TX_cx, vy = TX_cy, vw = w / 2.0 / TX_d / TX_z, vh = h / 2.0 / TX_d / TX_z;
    int anyUi = 0;
    /* 사용자 라이브러리의 오브젝트 층: 레이어 번호가 n 인 것은 번호가 n 이하인 오브젝트를 다 그린 뒤에 */
    int xn = XN[XW_OBJ] ? xobjList() : 0, xi = 0;
    Cam3 camSave; if (EMU_CAM_ON) { camSave = CAM3; CAM3 = EMU_CAM; }   /* (0.9.6b) Emulator 자유 시점 — 그릴 때만 바꿔 끼움 (게임의 카메라 값은 그대로) */
    GPF[0] = perf_now() - gpA; gp0 = perf_now(); render3d(&dl); GP_MS[1] += perf_now() - gp0; gp0 = perf_now(); GPF[2] = gp0;   /* obJector: 3D 장면 (2D 는 모두 UI 라 그 위에) */
    if (BOX_VIS && gfx_oje()) boxWire(&dl);   /* jook.setBoxVisible(true): jook 몸의 테두리 */
    { double oc[3], oh[3], oR[9]; int od = 0; if (gfx_emu_outline(oc, oh, oR, &od) && od == 3 && gfx_oje()) {   /* (0.9.6b) Emulator 가 고른 오브젝트 테두리 (주황) */
        SDL_SetRenderDrawColor(ren, 255, 159, 67, 255); double P[8][3];
        for (int k = 0; k < 8; k++) { double l[3] = {k & 1 ? oh[0] : -oh[0], k & 2 ? oh[1] : -oh[1], k & 4 ? oh[2] : -oh[2]}; for (int a = 0; a < 3; a++) P[k][a] = oc[a] + oR[a * 3] * l[0] + oR[a * 3 + 1] * l[1] + oR[a * 3 + 2] * l[2]; }
        for (int k = 0; k < 8; k++) for (int b = 1; b < 8; b <<= 1) if (!(k & b)) wline(P[k], P[k | b]);
    } }
    OVBOK = 0;
#ifndef JB_WASM
    if ((EMU_NGLOW || EMU_OVL || EMU_NMSEL) && gfx_oje()) glow3();   /* (0.9.7a) 발광 · 오버레이로 고른 것 */
#endif
    GZ.on = 0;
    if (EMU_EDIT && gfx_oje()) { double gp[3], gR[9], gs[3], gr[3]; int gd = 0; if (gfx_emu_pivot(gp, gR, gs, gr, &gd) && (gd == 3 || gd == 4)) gzDraw3(gp, gR, gr, gd == 4); }
    if (EMU_EDIT && gfx_oje()) { static double pv[64][3]; int np = gfx_emu_grp_pivots(pv, 64); SDL_SetRenderDrawColor(ren, 255, 214, 0, 255);   /* (0.9.7a) 묶음의 관절 (부분 피벗) = 노란 점 */
        for (int i = 0; i < np; i++) { float x, y; if (!w3s(pv[i], &x, &y)) continue; for (int t = -4; t <= 4; t++) { float h = sqrtf((float)(16 - t * t)); SDL_FPoint q[2] = {{x - h, y + t}, {x + h, y + t}}; SDL_RenderDrawLinesF(ren, q, 2); } } }   /* (0.9.6b) 편집 손잡이 */
    if (EMU_EMBED() && gfx_oje() && gfx_kef_route_n()) {   /* (0.9.8 KefRame) Emulator: 경로 = 초록 선 · 키프레임 = 큰 점 */
        static double rp[2048][3], kp[256][3]; SDL_SetRenderDrawColor(ren, 77, 226, 122, 255);
        for (int r = 0; r < gfx_kef_route_n(); r++) { int nk = 0, n = gfx_kef_route(r, rp, 2048, kp, 256, &nk); SDL_FPoint L[2]; int has = 0;
            for (int i = 0; i < n; i++) { float x, y; if (!w3s(rp[i], &x, &y)) { has = 0; continue; } if (has) { L[1].x = x; L[1].y = y; SDL_RenderDrawLinesF(ren, L, 2); L[0].y += 1; L[1].y += 1; SDL_RenderDrawLinesF(ren, L, 2); } L[0].x = x; L[0].y = y; has = 1; }
            for (int i = 0; i < nk; i++) { float x, y; if (!w3s(kp[i], &x, &y)) continue; for (int t = -6; t <= 6; t++) { float h = sqrtf((float)(36 - t * t)); SDL_FPoint q[2] = {{x - h, y + t}, {x + h, y + t}}; SDL_RenderDrawLinesF(ren, q, 2); } } }
    }
#ifndef JB_WASM
    if (EMU_CAM_ON && gfx_oje()) emuCamIcons(&camSave);   /* (0.9.8) 카메라 벗어나기: 게임 카메라 = 카메라 모양 아이콘 · 카메라 키프레임 길 */
#endif
    if (EMU_CAM_ON) CAM3 = camSave;
    double gs0 = perf_now(); GPS[0] = GPF[2] ? gs0 - GPF[2] : 0;
    int plainTo = 0;   /* 합치지 않기로 한 묶음의 끝 — 그 안은 다시 셈하지 않고 하나씩 그림 */
    for (int i = 0; i < dl.n2; i++) {   /* (0.10.1) 2D 로 그릴 것만 (dl.v2) */
        if (dl.v2[i]->ui) { anyUi = 1; continue; }
        while (xi < xn && XO[xi]->ln < dl.v2[i]->layer) xdraw(XO[xi++], TX_d * TX_z);
        if (i >= plainTo && !tileOff && plainTile(dl.v2[i])) {
            int drawn, e = tileRun(dl.v2, i, dl.n2, vx, vy, vw, vh, &drawn);
            if (drawn) { i = e - 1; continue; }
            plainTo = e;
        }
        drawO(dl.v2[i], vx, vy, vw, vh, 0);
    }
    while (xi < xn) xdraw(XO[xi++], TX_d * TX_z);
    xpaint(XW_OWN, TX_d * TX_z);   /* 자체 층: 오브젝트 위 · UI 아래 */
    { double t_ = perf_now(); GPS[1] = t_ - gs0; gs0 = t_; }
    if (anyUi || XN[XW_UI]) {
        setView(1, &dl); vx = 0; vy = 0; vw = w / 2.0 / TX_d; vh = h / 2.0 / TX_d;
        for (int i = 0; i < dl.n2; i++) if (dl.v2[i]->ui) drawO(dl.v2[i], vx, vy, vw, vh, 1);
        xpaint(XW_UI, TX_d);   /* UI 층: 화면에 고정 · UI 오브젝트 위 */
        setView(0, &dl);
    }
    GPS[2] = perf_now() - gs0;
    if (GFX_SHOW_COL) {
        for (int i = 0; i < dl.n; i++) { Obj *o = dl.v[i]; if (o->hasCol && !o->ui) { SDL_Color c = {0x4d, 0xe2, 0xb4, 255}; strokeBox(o, o->colOff, o->colSize, c); } }
        for (int i = 0; i < dl.n; i++) { Obj *o = dl.v[i]; if (o->hasTrig && !o->ui) { SDL_Color c = {0xff, 0xd1, 0x66, (Uint8)(o->isTrig ? 255 : 153)}; strokeBox(o, o->trigOff, o->trigSize, c); } }
    }
    { double oc[3], oh[3], oR[9]; int od = 0; if (gfx_emu_outline(oc, oh, oR, &od) && od == 2) {   /* (0.9.6b) Emulator 가 고른 2D 오브젝트 테두리 (주황) */
        if (oR[1]) setView(1, &dl);
        double a = oR[0] * D2R, ca = cos(a), sa = sin(a), L[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}}; SDL_FPoint pt[5];
        float q0x, q0y, q1x, q1y; w2s(oc[0], oc[1], &q0x, &q0y); w2s(oc[0] + 1, oc[1], &q1x, &q1y); double kpx = fmax(1e-6, fabs(q1x - q0x));   /* 화면 px / 세계 단위 */
        SDL_SetRenderDrawColor(ren, 255, 159, 67, 255);
        for (double t = 3; t <= 5.01; t += 0.5) {   /* 모양 바깥 3 ~ 5 px · 반 px 씩 (같은 색 모양 위에서도 보이게 — 예전엔 1 px 가 모서리에 겹쳐 안 보임) */
            for (int k = 0; k < 5; k++) { double x = L[k][0] * (oh[0] + t / kpx), y = L[k][1] * (oh[1] + t / kpx); w2s(oc[0] + x * ca - y * sa, oc[1] + x * sa + y * ca, &pt[k].x, &pt[k].y); }
            SDL_RenderDrawLinesF(ren, pt, 5); }
        if (EMU_EDIT) { double gp[3], gR[9], gs[3], gr[3]; int gd = 0; if (gfx_emu_pivot(gp, gR, gs, gr, &gd) && (gd == 2 || gd == 5)) { float cx, cy; w2s(gp[0], gp[1], &cx, &cy); gzDraw2(cx, cy, TX_z * TX_d, gr[2]); } }
        if (oR[1]) setView(0, &dl);
    } }
#ifndef JB_WASM
    if (EMU_NGLOW || EMU_OVL || EMU_NMSEL) {   /* (0.9.7a) 2D 오브젝트 발광 (돌린 네모) */
        Obj *gv[256]; int gc[256], gn = gfx_emu_glow(gv, gc, 256);
        for (int i = 0; i < gn; i++) { Obj *o = gv[i]; if (o->kind == OK_M3D || o->kind == OK_F3D) continue;
            double oc[3], oh[3], oR[9]; int od = 0; const char *keep = EMU_OUTLINE; EMU_OUTLINE = o->id; int ok = gfx_emu_outline(oc, oh, oR, &od) && od == 2; EMU_OUTLINE = keep; if (!ok) continue;   /* 테두리와 같은 상자 (글자 높이 · 어긋남 포함) */
            if (oR[1]) setView(1, &dl);
            double a = oR[0] * D2R, ca = cos(a), sa = sin(a); SDL_FPoint P[4];
            for (int k = 0; k < 4; k++) { double x = (k == 1 || k == 2 ? oh[0] : -oh[0]), y = (k >= 2 ? oh[1] : -oh[1]); w2s(oc[0] + x * ca - y * sa, oc[1] + x * sa + y * ca, &P[k].x, &P[k].y); }
            emuGlowDraw(P, 4, gc[i]);
            if (oR[1]) setView(0, &dl);
        }
    }
    if (EMU_EDIT) gtmDraw();
    ovlDraw();
#endif
    (void)errShown; GPF[1] = GPF[2] ? perf_now() - GPF[2] : 0; GPF[2] = 0;
    { static int st = -1; if (st < 0) st = getenv("JDH_R3_STATS") != NULL;
      if (st) { GP_MS[2] += perf_now() - gp0; GP_MS[3] += perf_now() - gpA; GP_N++; static double t0; if (!t0) t0 = gpA;
        if (gpA - t0 > 2000) { fprintf(stderr, "[paint] 목록 %.2f · 3D %.2f · 2D 등 %.2f · 합 %.2f ms\n", GP_MS[0] / GP_N, GP_MS[1] / GP_N, GP_MS[2] / GP_N, GP_MS[3] / GP_N); t0 = gpA; GP_N = 0; for (int q = 0; q < 4; q++) GP_MS[q] = 0; } } }
}
/* ---------- (0.10.0a) PageJaw: 웹페이지를 창 안에 (EXE · Dev. ▶) — HTML · APK 는 jbw.mjs 가 진짜 HTML 요소로 ----------
 *   가운데 단 (최대 720 px · 양옆 24 px) · 위에서 아래로 · 휠 · 끌기 · PageUp/Down · Home/End 로 스크롤 · 단추 · 링크는 누르면
 *   addCanvas 칸 = 게임 화면 (그 칸 크기의 판에 그린 뒤 붙임 · 마우스는 그 칸 안에서만 게임으로) */
#ifndef JB_WASM
typedef struct { int it, kind; char *t, *url, *id; double x, y, w, h, em; char col[16]; } PgBox;   /* 줄 하나 · 단추 · 그림 · 칸 (페이지 좌표 px) */
static PgBox *PB; static int NPB; static int pbSeq = -1, pbW = -1; static double pgScroll, pgH, pgDragY, pgDragS; static int pgDrag, pgPress = -1, pgCap, pgScrollSeq;
static struct { char *key; TextImg ti; } *PTC; static int NPTC;   /* 글자 그림 캐시 */
static struct { char *path; Img *im; } *PIC; static int NPIC;     /* 그림 캐시 */
static SDL_Texture *PCVT; static int PCVW, PCVH; static char *pgTitleNow;
static void pbClear(void) { for (int i = 0; i < NPB; i++) { free(PB[i].t); free(PB[i].url); free(PB[i].id); } NPB = 0; for (int i = 0; i < NPTC; i++) { free(PTC[i].key); tiFree(&PTC[i].ti); } NPTC = 0; }
static PgBox *pbAdd(void) { static int cap; if (NPB == cap) { cap = cap ? cap * 2 : 64; PB = jb_realloc(PB, sizeof(PgBox) * cap); } PgBox *b = &PB[NPB++]; memset(b, 0, sizeof *b); b->it = -1; return b; }
static double pgTextW(const char *t, double em) { return lineMeasure(t, em).width; }
static Img *pgImg(const char *path) {
    for (int i = 0; i < NPIC; i++) if (!strcmp(PIC[i].path, path)) return PIC[i].im;
    PIC = jb_realloc(PIC, sizeof(*PIC) * (NPIC + 1)); PIC[NPIC].path = jb_strdup(path); int w = 0, h = 0, f = 0; PIC[NPIC].im = rd_image(PIC[NPIC].path, &w, &h, &f); return PIC[NPIC++].im;
}
static void pgWrap(int it, int kind, const char *text, const char *url, const char *id, const char *color, double x0, double colW, double *y, double em, double lh) {
    const char *p = text; if (!*p) { *y += lh; return; }
    while (*p) {   /* 줄바꿈 (\n) · 띄어쓰기에서 자름 · 띄어쓰기 없이 길면 글자에서 */
        const char *nl = strchr(p, '\n'); size_t para = nl ? (size_t)(nl - p) : strlen(p);
        const char *e = p + para; const char *q = p;
        do {
            const char *best = NULL, *r = q; char *buf = NULL;
            while (r < e) {   /* 다음 띄어쓰기까지 */
                const char *sp = r; while (sp < e && *sp != ' ') sp++;
                buf = jb_strndup(q, (size_t)(sp - q)); double w = pgTextW(buf, em); free(buf);
                if (w <= colW || !best) { if (w > colW && !best) { /* 한 낱말이 단보다 김: 글자에서 자름 */
                        const char *c = q, *last = q; while (c < sp) { const char *c2 = c; u8next(&c2); char *b2 = jb_strndup(q, (size_t)(c2 - q)); double w2 = pgTextW(b2, em); free(b2); if (w2 > colW && last > q) break; last = c2; c = c2; }
                        best = last; break; }
                    best = sp; r = sp < e ? sp + 1 : sp; if (sp >= e) break; }
                else break;
            }
            if (!best || best == q) best = e;
            PgBox *b = pbAdd(); b->it = it; b->kind = kind; b->t = jb_strndup(q, (size_t)(best - q)); b->url = url ? jb_strdup(url) : NULL; b->id = id ? jb_strdup(id) : NULL;
            snprintf(b->col, sizeof b->col, "%s", color); b->em = em; b->x = x0; b->y = *y; b->w = pgTextW(b->t, em); b->h = lh; *y += lh;
            q = best; while (q < e && *q == ' ') q++;
        } while (q < e);
        p = nl ? nl + 1 : e; if (nl && !*p) *y += lh;
    }
}
static void pgLayout(int W, double k) {   /* 잠근 채로 (pg_lock) */
    pbClear(); int n; PgItem *it = pg_items(&n);
    double colW = fmin(W - 48 * k, 720 * k), x0 = (W - colW) / 2, y = 32 * k;
    if (colW < 40 * k) { colW = W - 8 * k; x0 = 4 * k; }
    for (int i = 0; i < n; i++) {
        PgItem *I = &it[i]; const char *fg = I->color ? I->color : pg_fg();
        if (I->k == PG_TITLE) { pgWrap(i, PG_TITLE, I->text ? I->text : "", NULL, I->id, fg, x0, colW, &y, 32 * k, 44 * k); y += 12 * k; }
        else if (I->k == PG_TEXT) { pgWrap(i, PG_TEXT, I->text ? I->text : "", NULL, I->id, fg, x0, colW, &y, 17 * k, 27 * k); y += 12 * k; }
        else if (I->k == PG_LINK) { pgWrap(i, PG_LINK, I->text ? I->text : "", I->url, I->id, I->color ? I->color : "#0969da", x0, colW, &y, 17 * k, 27 * k); y += 12 * k; }
        else if (I->k == PG_BUTTON) {
            double em = 16 * k, tw = pgTextW(I->text ? I->text : "", em); PgBox *b = pbAdd(); b->it = i; b->kind = PG_BUTTON; b->t = jb_strdup(I->text ? I->text : ""); b->id = jb_strdup(I->id);
            snprintf(b->col, sizeof b->col, "%s", I->color ? I->color : "#2f81f7"); b->em = em; b->x = x0; b->y = y; b->w = fmin(colW, tw + 36 * k); b->h = 40 * k; y += 40 * k + 14 * k;
        } else if (I->k == PG_SPACE) y += I->h * k;
        else if (I->k == PG_IMAGE) {
            Img *im = pgImg(I->url); double iw = im && !im->failed ? im->w : 320, ih = im && !im->failed ? im->h : 60;
            double w = (I->w > 0 ? I->w : iw) * k; if (w > colW) w = colW; double h = ih * w / fmax(1, iw);
            PgBox *b = pbAdd(); b->it = i; b->kind = PG_IMAGE; b->url = jb_strdup(I->url); b->x = x0; b->y = y; b->w = w; b->h = h; y += h + 14 * k;
        } else if (I->k == PG_CANVAS) {
            double w = I->w * k, h = I->h * k; if (w > colW) { h *= colW / w; w = colW; }
            PgBox *b = pbAdd(); b->it = i; b->kind = PG_CANVAS; b->id = jb_strdup(I->id); b->x = x0 + (colW - w) / 2; b->y = y; b->w = w; b->h = h; y += h + 14 * k;
        }
    }
    pgH = y + 32 * k;
}
static TextImg *pgText(const char *t, double em, const char *color) {
    FK fk = fontK(); char *key = jb_fmt("%s\x01%.3f\x01%s", t, em, color);
    for (int i = 0; i < NPTC; i++) if (!strcmp(PTC[i].key, key)) { free(key); return &PTC[i].ti; }
    PTC = jb_realloc(PTC, sizeof(*PTC) * (NPTC + 1)); PTC[NPTC].key = key; memset(&PTC[NPTC].ti, 0, sizeof(TextImg));
    textImgMake(&PTC[NPTC].ti, t, em * fk.k, color, 0, 1, 1); return &PTC[NPTC++].ti;
}
static void pgTextDraw(const PgBox *b, double sy, const char *color) {
    TextImg *T = pgText(b->t, b->em, color); if (!T->tex) return;
    double cx = b->x + b->w / 2, cy = b->y - sy + b->h / 2; SDL_FRect d = {(float)(cx - T->W / 2.0), (float)(cy - T->H / 2.0), (float)T->W, (float)T->H};
    SDL_SetTextureAlphaMod(T->tex, 255); SDL_SetTextureColorMod(T->tex, 255, 255, 255); SDL_RenderCopyF(ren, T->tex, NULL, &d);
}
static int pgHit(double x, double y) {   /* 창 픽셀 → 누를 수 있는 것 (단추 · 링크 · 게임 칸) */
    for (int i = 0; i < NPB; i++) { PgBox *b = &PB[i]; if (b->kind != PG_BUTTON && b->kind != PG_LINK && b->kind != PG_CANVAS) continue;
        if (x >= b->x && x < b->x + b->w && y >= b->y - pgScroll && y < b->y - pgScroll + b->h) return i; }
    return -1;
}
static double pgMaxScroll(void) { int ow, oh; SDL_GetRendererOutputSize(ren, &ow, &oh); return fmax(0, pgH - oh); }
static void pgScrollBy(double d) { pgScroll = fmax(0, fmin(pgMaxScroll(), pgScroll + d)); }
/* (0.10.0a) 페이지 좌표 (pcd · 페이지 px · 맨 위 · 왼쪽 = 0 · 아래로 +) ↔ 게임 칸 화면 단위: 페이지 x = A + B · 단위 x · y = C − B · 단위 y
 *   rd_pcd(m): m[0..2] = 화면 단위 (UI) A B C · m[3..5] = 세계 (카메라 반영) · Emulator · LayerCake 가 「페이지 좌표」 로 보여 줄 때 씀 */
static struct { int on; double x, y, w, h, k, u; char last[200]; } PCD;
int gfx_cam_now(double *x, double *y, double *z);
int rd_pcd(double *m) {
    if (!PCD.on) return 0;
    double B = PCD.u / PCD.k, A = (PCD.x + PCD.w / 2) / PCD.k, C = (PCD.y + PCD.h / 2) / PCD.k, cx = 0, cy = 0, cz = 1;
    if (!gfx_cam_now(&cx, &cy, &cz)) { cx = cy = 0; cz = 1; }
    m[0] = A; m[1] = B; m[2] = C; m[3] = A - cx * cz * B; m[4] = cz * B; m[5] = C + cy * cz * B; return 1;
}
static void pcdFile(void) {   /* Dev. 에서 띄운 게임만 (JDH_RUN_PCD · Emulator 가 넣음): LayerCake 가 실행을 마친 뒤에도 페이지 좌표로 보여 줄 수 있게 — 바뀔 때만 씀 */
    static const char *f; static int got; if (!got) { got = 1; f = getenv("JDH_RUN_PCD"); } if (!f || !*f) return;
    double m[6]; if (!rd_pcd(m)) return; char b[200]; snprintf(b, sizeof b, "pcd 1\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\n", m[0], m[1], m[2], m[3], m[4], m[5]);
    if (!strcmp(b, PCD.last)) return; snprintf(PCD.last, sizeof PCD.last, "%s", b); FILE *o = fopen(f, "wb"); if (o) { fputs(b, o); fclose(o); }
}
static void pagePaint(void) {
    int W, H; SDL_GetRendererOutputSize(ren, &W, &H); double k = dpiScale();
    pg_lock();
    if (pg_seq() != pbSeq || W != pbW) { pgLayout(W, k); pbSeq = pg_seq(); pbW = W; }
    { const char *t = pg_title(); if (t && win && (!pgTitleNow || strcmp(t, pgTitleNow))) { free(pgTitleNow); pgTitleNow = jb_strdup(t); SDL_SetWindowTitle(win, t); } }
    { int sq; const char *sid = pg_scroll_req(&sq); if (sq != pgScrollSeq) { pgScrollSeq = sq; for (int i = 0; sid && i < NPB; i++) if (PB[i].id && !strcmp(PB[i].id, sid)) { pgScroll = 0; pgScrollBy(PB[i].y - 16 * k); break; } } }
    pgScroll = fmax(0, fmin(pgMaxScroll(), pgScroll));
    pg_view_set(0, H > 0 ? pgScroll / H : 0, 0, (int)lround(pgScroll / k));   /* pj.viewingY = 스크롤 / 창 높이 · pcdY = 스크롤 (페이지 px) — 가로 스크롤은 없음 → X 0 */
    PgBox *cv = NULL; for (int i = 0; i < NPB; i++) if (PB[i].kind == PG_CANVAS) cv = &PB[i];
    if (cv) {   /* 게임 화면: 칸 크기의 판에 그림 */
        int cw = (int)fmax(16, cv->w + .5), ch = (int)fmax(16, cv->h + .5);
        if (!PCVT || PCVW != cw || PCVH != ch) { if (PCVT) SDL_DestroyTexture(PCVT); PCVT = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, cw, ch); PCVW = cw; PCVH = ch; }
        PGV.x = (int)cv->x; PGV.y = (int)(cv->y - pgScroll); PGV.w = cw; PGV.h = ch;
        if (PCVT && SDL_SetRenderTarget(ren, PCVT) == 0) { PGV.on = 1; gamePaint(); PGV.on = 0; SDL_SetRenderTarget(ren, NULL); }
        PGV.on = 1; PCD.u = unitPx(); PGV.on = 0; PCD.x = cv->x; PCD.y = cv->y; PCD.w = cw; PCD.h = ch; PCD.k = k; PCD.on = 1; pcdFile();
    } else PCD.on = 0;
    int r, g, b; hexRGB(pg_bg(), &r, &g, &b); SDL_SetRenderDrawColor(ren, (Uint8)r, (Uint8)g, (Uint8)b, 255); SDL_RenderClear(ren);
    for (int i = 0; i < NPB; i++) {
        PgBox *B = &PB[i]; double y = B->y - pgScroll; if (y + B->h < 0 || y > H) continue;
        if (B->kind == PG_BUTTON) {
            SDL_Color c = col(B->col, 1); int hot = i == pgPress; SDL_SetRenderDrawColor(ren, (Uint8)(c.r * (hot ? .8 : 1)), (Uint8)(c.g * (hot ? .8 : 1)), (Uint8)(c.b * (hot ? .8 : 1)), 255);
            SDL_FRect R = {(float)B->x, (float)y, (float)B->w, (float)B->h}; SDL_RenderFillRectF(ren, &R);
            PgBox t = *B; t.w = pgTextW(B->t, B->em); t.x = B->x + (B->w - t.w) / 2; double lum = (0.299 * c.r + 0.587 * c.g + 0.114 * c.b) / 255; pgTextDraw(&t, pgScroll, lum > 0.6 ? "#1f2328" : "#ffffff");
        } else if (B->kind == PG_IMAGE) {
            Img *im = pgImg(B->url); SDL_Texture *t = im ? imgTex(im) : NULL; SDL_FRect R = {(float)B->x, (float)y, (float)B->w, (float)B->h};
            if (t) { SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); SDL_SetTextureAlphaMod(t, 255); SDL_SetTextureColorMod(t, 255, 255, 255); SDL_RenderCopyF(ren, t, NULL, &R); }
            else { SDL_SetRenderDrawColor(ren, 200, 200, 200, 255); SDL_RenderDrawRectF(ren, &R); }
        } else if (B->kind == PG_CANVAS) {
            SDL_FRect R = {(float)B->x, (float)y, (float)B->w, (float)B->h}; if (PCVT) SDL_RenderCopyF(ren, PCVT, NULL, &R);
        } else {
            pgTextDraw(B, pgScroll, B->col);
            if (B->kind == PG_LINK) { SDL_Color c = col(B->col, 1); SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255); SDL_FRect U = {(float)B->x, (float)(y + B->h * .82), (float)B->w, (float)fmax(1, k)}; SDL_RenderFillRectF(ren, &U); }
        }
    }
    if (pgH > H) {   /* 스크롤 막대 */
        double th = fmax(24 * k, H * H / pgH), ty = (H - th) * pgScroll / fmax(1, pgH - H);
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND); SDL_SetRenderDrawColor(ren, 128, 128, 128, 140); SDL_FRect R = {(float)(W - 8 * k), (float)ty, (float)(5 * k), (float)th}; SDL_RenderFillRectF(ren, &R);
    }
    pg_unlock();
}
/* 페이지 모드의 입력: 1 = 페이지가 씀 (게임에 안 넘김) · 0 = 게임으로 (게임 칸 안 · 키보드) */
static int pageEvent(SDL_Event *e) {
    int ww = 1, wh = 1, ow, oh; if (win) SDL_GetWindowSize(win, &ww, &wh); SDL_GetRendererOutputSize(ren, &ow, &oh); double sx = (double)ow / (ww ? ww : 1), sy = (double)oh / (wh ? wh : 1), k = dpiScale();
    int r = 0; pg_lock();
    if (e->type == SDL_MOUSEWHEEL) { int mx0, my0; SDL_GetMouseState(&mx0, &my0); int h = pgHit(mx0 * sx, my0 * sy); if (h >= 0 && PB[h].kind == PG_CANVAS) r = 0; else { double d = e->wheel.preciseY; if (e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d; pgScrollBy(-d * 60 * k); r = 1; } }
    else if (e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP || e->type == SDL_MOUSEMOTION) {
        double x = (e->type == SDL_MOUSEMOTION ? e->motion.x : e->button.x) * sx, y = (e->type == SDL_MOUSEMOTION ? e->motion.y : e->button.y) * sy; int h = pgHit(x, y);
        int inCv = h >= 0 && PB[h].kind == PG_CANVAS;
        if (e->type == SDL_MOUSEBUTTONDOWN) { if (inCv) { pgCap = 1; r = 0; } else { r = 1; if (e->button.button == SDL_BUTTON_LEFT) { pgPress = h; pgDrag = 1; pgDragY = y; pgDragS = pgScroll; } } }
        else if (e->type == SDL_MOUSEMOTION) { if (pgCap || (inCv && !pgDrag)) r = 0; else { r = 1; if (pgDrag && (e->motion.state & SDL_BUTTON_LMASK)) { if (fabs(y - pgDragY) > 6 * k) pgPress = -1; pgScroll = pgDragS; pgScrollBy(pgDragY - y); } } }
        else { if (pgCap) { pgCap = 0; r = 0; } else { r = 1;
                if (e->button.button == SDL_BUTTON_LEFT && pgPress >= 0 && pgPress == h) { PgBox *B = &PB[h]; char *id = B->id ? jb_strdup(B->id) : NULL, *url = B->url ? jb_strdup(B->url) : NULL; int kd = B->kind; pg_unlock();
                    if (kd == PG_BUTTON && id) pg_click(id); else if (kd == PG_LINK && url) rd_open_url(url); free(id); free(url); pg_lock(); }
                pgPress = -1; pgDrag = 0; } }
    } else if (e->type == SDL_FINGERDOWN || e->type == SDL_FINGERMOTION || e->type == SDL_FINGERUP) {
        double x = e->tfinger.x * ow, y = e->tfinger.y * oh; int h = pgHit(x, y), inCv = h >= 0 && PB[h].kind == PG_CANVAS;
        if (e->type == SDL_FINGERDOWN) { if (inCv) { pgCap = 1; r = 0; } else { pgDrag = 2; pgDragY = y; pgDragS = pgScroll; r = 1; } }
        else if (pgDrag == 2) { pgScroll = pgDragS; pgScrollBy(pgDragY - y); if (e->type == SDL_FINGERUP) pgDrag = 0; r = 1; }
        else { r = 0; if (e->type == SDL_FINGERUP) pgCap = 0; }
    } else if (e->type == SDL_KEYDOWN) {
        SDL_Keycode kc = e->key.keysym.sym; double pgStep = oh * .9;
        if (kc == SDLK_PAGEDOWN) { pgScrollBy(pgStep); r = 1; } else if (kc == SDLK_PAGEUP) { pgScrollBy(-pgStep); r = 1; }
    }
    pg_unlock(); return r;
}
#endif
void rd_paint(void) {
#ifndef JB_WASM
    if (FS_PEND && win) { FS_PEND = 0; SDL_SetWindowFullscreen(win, RT_OPT.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); }
#endif
    if (!opened || !ren) return;
#ifndef JB_WASM
    if (pg_on()) { pagePaint(); return; }
#endif
#ifndef JB_WASM
    {   /* 개발용 JDH_CPULOG=파일: 프레임마다 "시각 · 그리기 전체 ms · 그중 GL ms · 3D 시작까지 ms" (끊기는 프레임 찾기) */
        static int on = -1; static FILE *cf; if (on < 0) { const char *e = getenv("JDH_CPULOG"); on = e && *e && (cf = fopen(e, "w")) ? 1 : 0; }
        if (on) { double t0 = perf_now(); R3_MS[2] = 0; memset(TT, 0, sizeof TT); gamePaint(); fprintf(cf, "%.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f\n", t0, perf_now() - t0, R3_MS[2], R3_MS[0], R3_MS[1], SPK[1], SPK[2], SPK[3], TT[0], TT[1], TT[2], TT[3], TT[4], TT[5]); return; }
    }
#endif
    gamePaint();
}
void rd_present(void) { if (opened && ren) { double t = FL_ON > 0 ? perf_now() : 0; SDL_RenderPresent(ren);
#if defined(_WIN32) && !defined(JB_WASM)
    /* (0.10.1 · 사용자: 「162 ~ 157 의 저주」) JDH_DWMFLUSH=1: 창 모드에서 GL vsync 대신 Windows 화면 합성기 (DWM) 박자에 맞춤 — GL vsync 와 DWM 합성이 따로 놀아 가끔 한 번 더 기다리는 것 시험용 */
    { static int dm = -1; static HRESULT (WINAPI *dwmFlush)(void); if (dm < 0) { dm = getenv("JDH_DWMFLUSH") != NULL; if (dm) { HMODULE h = LoadLibraryA("dwmapi.dll"); dwmFlush = h ? (HRESULT (WINAPI *)(void))GetProcAddress(h, "DwmFlush") : NULL; if (!dwmFlush) dm = 0; else SDL_RenderSetVSync(ren, 0); } }
      if (dm && !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN)) dwmFlush(); }
#endif
    if (FL_ON > 0) FL_PRES += perf_now() - t; } }
int rd_shot(const char *png) {
    if (!opened || !ren) return 0;
    int w, h; SDL_GetRendererOutputSize(ren, &w, &h);   /* 창 전체 (PageJaw 게임 칸이 있어도) */
    unsigned char *px = jb_alloc((size_t)w * h * 4);
    if (SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ABGR8888, px, w * 4)) { free(px); return 0; }
    size_t L = strlen(png); int bmp = L > 4 && (!strcmp(png + L - 4, ".bmp") || !strcmp(png + L - 4, ".BMP"));   /* .bmp = BMP (Emulator 플러그인이 LoadImage 로 읽음) */
    if (bmp) {   /* 24비트 (stb 의 32비트 BMP 는 V4 머리라 Windows LoadImage 가 못 읽음) */
        for (int i = 0, n = w * h; i < n; i++) { px[i * 3] = px[i * 4]; px[i * 3 + 1] = px[i * 4 + 1]; px[i * 3 + 2] = px[i * 4 + 2]; }
        int ok = stbi_write_bmp(png, w, h, 3, px); free(px); return ok;
    }
    int ok = stbi_write_png(png, w, h, 4, px, w * 4); free(px); return ok;
}
void rd_quit(void) { if (sdlInit) SDL_Quit(); }
/* 오류: 창이 있거나 묶은 게임(EXE)이면 메시지 상자로도 보여 줌 */
void rt_show_error(const char *file, int line, const char *msg) {
    if (!RT_OPT.box && !win) return;
    char *t = file && *file ? jb_fmt("%s:%d\n%s", file, line, msg) : jb_strdup(msg);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, P.name && *P.name ? P.name : "Jawbreaker", t, win);
}

/* ---------- 타일맵 (.tl JSON) ---------- */
typedef struct J { int t; double n; char *s; struct J **a; char **k; int na; } J;   /* t: 0 null 1 num 2 str 3 arr 4 obj 5 bool */
static const char *jp;
static void jws(void) { while (*jp == ' ' || *jp == '\t' || *jp == '\n' || *jp == '\r') jp++; }
static J *jv(void);
static char *jstr(void) {
    if (*jp != '"') return NULL; jp++;
    size_t cap = 64, n = 0; char *s = jb_alloc(cap);
    while (*jp && *jp != '"') {
        if (n + 8 > cap) { cap *= 2; s = jb_realloc(s, cap); }
        if (*jp == '\\') { jp++; char e = *jp++; if (e == 'n') s[n++] = '\n'; else if (e == 't') s[n++] = '\t'; else if (e == 'u') { jp += 4; s[n++] = '?'; } else s[n++] = e; }
        else s[n++] = *jp++;
    }
    if (*jp == '"') jp++;
    s[n] = 0; return s;
}
static J *jv(void) {
    jws(); J *j = jb_calloc(sizeof(J));
    if (*jp == '{') {
        jp++; j->t = 4; jws();
        if (*jp == '}') { jp++; return j; }
        for (;;) {
            jws(); char *k = jstr(); if (!k) return NULL; jws(); if (*jp != ':') return NULL; jp++;
            J *v = jv(); if (!v) return NULL;
            j->a = jb_realloc(j->a, sizeof(J*) * (j->na + 1)); j->k = jb_realloc(j->k, sizeof(char*) * (j->na + 1)); j->a[j->na] = v; j->k[j->na] = k; j->na++;
            jws(); if (*jp == ',') { jp++; continue; } if (*jp == '}') { jp++; break; } return NULL;
        }
        return j;
    }
    if (*jp == '[') {
        jp++; j->t = 3; jws();
        if (*jp == ']') { jp++; return j; }
        for (;;) { J *v = jv(); if (!v) return NULL; j->a = jb_realloc(j->a, sizeof(J*) * (j->na + 1)); j->a[j->na++] = v; jws(); if (*jp == ',') { jp++; continue; } if (*jp == ']') { jp++; break; } return NULL; }
        return j;
    }
    if (*jp == '"') { j->t = 2; j->s = jstr(); return j->s ? j : NULL; }
    if (!strncmp(jp, "true", 4)) { jp += 4; j->t = 5; j->n = 1; return j; }
    if (!strncmp(jp, "false", 5)) { jp += 5; j->t = 5; j->n = 0; return j; }
    if (!strncmp(jp, "null", 4)) { jp += 4; j->t = 0; return j; }
    char *e; j->n = strtod(jp, &e); if (e == jp) return NULL; jp = e; j->t = 1; return j;
}
static J *jget(J *o, const char *k) { if (!o || o->t != 4) return NULL; for (int i = 0; i < o->na; i++) if (!strcmp(o->k[i], k)) return o->a[i]; return NULL; }
static unsigned char *b64dec(const char *s, size_t *len) {
    static int T[256]; static int init;
    if (!init) { for (int i = 0; i < 256; i++) T[i] = -1; const char *A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; for (int i = 0; A[i]; i++) T[(unsigned char)A[i]] = i; T['-'] = 62; T['_'] = 63; init = 1; }
    size_t L = strlen(s); unsigned char *o = jb_alloc(L * 3 / 4 + 4); size_t n = 0; uint32_t acc = 0; int bits = 0;
    for (size_t i = 0; i < L; i++) { int v = T[(unsigned char)s[i]]; if (v < 0) continue; acc = acc << 6 | (uint32_t)v; bits += 6; if (bits >= 8) { bits -= 8; o[n++] = (unsigned char)(acc >> bits & 255); } }
    *len = n; return o;
}
typedef struct { int w, h; double ts; int ntex; char **texData; int *texCol, *texClimb; char **texName; int nl; int *lvis; int **ltiles; int hasZero, zero[2]; Img **layerImg; unsigned char **texPx; int *texW, *texH; } TL;
TL *tl_parse(const char *path, const char *text, char *err, size_t en) {
    jp = text; J *j = jv();
    if (!j) { snprintf(err, en, "'%s' 은(는) 올바른 타일맵 파일이 아닙니다 (JSON 이 아님)", path); return NULL; }
    J *fmt = jget(j, "format"), *layers = jget(j, "layers"), *texs = jget(j, "textures");
    if (!fmt || fmt->t != 2 || strcmp(fmt->s, "jawbreaker-tilemap") || !layers || layers->t != 3 || !texs || texs->t != 3) { snprintf(err, en, "'%s' 은(는) 타일맵 에디터의 .tl 파일이 아닙니다", path); return NULL; }
    TL *t = jb_calloc(sizeof(TL));
    J *jw = jget(j, "width"), *jh = jget(j, "height"), *jt = jget(j, "tileSize");
    t->w = jw && jw->t == 1 ? (int)jw->n : 0; t->h = jh && jh->t == 1 ? (int)jh->n : 0; t->ts = jt && jt->t == 1 ? jt->n : jt && jt->t == 2 ? atof(jt->s) : 0;
    if (!(t->w > 0 && t->h > 0 && t->ts > 0)) { snprintf(err, en, "'%s' 의 크기가 올바르지 않습니다", path); return NULL; }
    t->ntex = texs->na; t->texData = jb_calloc(sizeof(char*) * (t->ntex + 1)); t->texCol = jb_calloc(sizeof(int) * (t->ntex + 1)); t->texClimb = jb_calloc(sizeof(int) * (t->ntex + 1)); t->texName = jb_calloc(sizeof(char*) * (t->ntex + 1));
    int miss = 0;
    for (int i = 0; i < t->ntex; i++) {
        J *x = texs->a[i], *d = jget(x, "data"), *c = jget(x, "collider"), *cl = jget(x, "climb"), *nm = jget(x, "name");
        t->texData[i] = d && d->t == 2 ? d->s : NULL; if (!t->texData[i]) miss++;
        t->texCol[i] = c && ((c->t == 5 || c->t == 1) ? c->n != 0 : c->t == 2 ? *c->s != 0 : c->t >= 3);
        t->texClimb[i] = cl && ((cl->t == 5 || cl->t == 1) ? cl->n != 0 : cl->t == 2 ? *cl->s != 0 : cl->t >= 3);
        t->texName[i] = nm && nm->t == 2 ? nm->s : "";
    }
    if (miss) fprintf(stderr, "⚠ %s: 이미지가 없는 텍스쳐 %d개 — 타일맵 에디터에서 다시 저장하세요\n", path, miss);
    t->nl = layers->na; t->lvis = jb_calloc(sizeof(int) * (t->nl + 1)); t->ltiles = jb_calloc(sizeof(int*) * (t->nl + 1)); t->layerImg = jb_calloc(sizeof(Img*) * (t->nl + 1));
    for (int li = 0; li < t->nl; li++) {
        J *l = layers->a[li], *v = jget(l, "visible"), *tl = jget(l, "tiles");
        t->lvis[li] = !(v && v->t == 5 && v->n == 0);
        if (!tl || tl->t != 3 || tl->na != t->w * t->h) { snprintf(err, en, "'%s' 레이어 %d 의 칸 수가 %d×%d 와 다릅니다", path, li, t->w, t->h); return NULL; }
        t->ltiles[li] = jb_alloc(sizeof(int) * t->w * t->h);
        for (int i = 0; i < t->w * t->h; i++) { J *x = tl->a[i]; double q = x->t == 1 ? x->n : -1; t->ltiles[li][i] = (q == floor(q) && q >= 0 && q < t->ntex) ? (int)q : -1; }
    }
    J *z = jget(j, "zero");
    if (z && z->t == 3 && z->na >= 2 && z->a[0]->t == 1 && z->a[1]->t == 1) {
        double a = z->a[0]->n, b = z->a[1]->n;
        if (a == floor(a) && b == floor(b) && a >= 0 && b >= 0 && a < t->w && b < t->h) { t->hasZero = 1; t->zero[0] = (int)a; t->zero[1] = (int)b; }
    }
    return t;
}
/* 타일맵 레이어 (0.9.3c): 전에는 레이어 하나를 (칸 수 × 타일 크기) 픽셀의 그림 한 장으로 미리 그려, 큰 맵은 메모리를 크게 쓰고
 *   GPU 그림 크기 한도 (흔히 4096 ~ 16384) 를 넘으면 맵이 안 보였음 → TL_CHUNK 픽셀 조각으로 나눠, 화면에 처음 보일 때 그 조각만 만들고 보이는 조각만 그림 (빈 조각은 건너뜀) */
#define TL_CHUNK 1024
typedef struct TLC { TL *t; int li, nx, ny; Img **ck; unsigned char *st; } TLC;   /* st: 0 아직 · 1 만듦 · 2 비어 있음 */
static void tlDecode(TL *t) {
    if (t->texPx) return;
    t->texPx = jb_calloc(sizeof(unsigned char*) * (t->ntex + 1)); t->texW = jb_calloc(sizeof(int) * (t->ntex + 1)); t->texH = jb_calloc(sizeof(int) * (t->ntex + 1));
    for (int i = 0; i < t->ntex; i++) {
        const char *d = t->texData[i]; if (!d) continue;
        const char *comma = strchr(d, ','); if (!comma) continue;
        size_t len; unsigned char *b = b64dec(comma + 1, &len); int n;
        t->texPx[i] = stbi_load_from_memory(b, (int)len, &t->texW[i], &t->texH[i], &n, 4); free(b);
    }
}
static Img *tlChunk(TLC *k, int cx, int cy, int W, int H) {   /* 조각 (cx, cy) 의 그림 — 픽셀은 예전 한 장 그림의 같은 자리와 똑같음 */
    int ci = cy * k->nx + cx;
    if (k->st[ci]) return k->ck[ci];
    TL *t = k->t; tlDecode(t);
    int X0 = cx * TL_CHUNK, Y0 = cy * TL_CHUNK, cw = W - X0 < TL_CHUNK ? W - X0 : TL_CHUNK, ch = H - Y0 < TL_CHUNK ? H - Y0 : TL_CHUNK;
    unsigned char *px = jb_calloc((size_t)cw * ch * 4); int any = 0;
    int tx0 = (int)floor(X0 / t->ts) - 1, tx1 = (int)ceil((X0 + cw) / t->ts) + 1, ty0 = (int)floor(Y0 / t->ts) - 1, ty1 = (int)ceil((Y0 + ch) / t->ts) + 1;
    if (tx0 < 0) tx0 = 0; if (ty0 < 0) ty0 = 0; if (tx1 > t->w) tx1 = t->w; if (ty1 > t->h) ty1 = t->h;
    for (int ty = ty0; ty < ty1; ty++) for (int tx = tx0; tx < tx1; tx++) {
        int v = t->ltiles[k->li][ty * t->w + tx]; if (v < 0 || !t->texPx[v]) continue;
        const unsigned char *tp = t->texPx[v]; int tw = t->texW[v], th = t->texH[v];
        double x0 = tx * t->ts, y0 = ty * t->ts;
        int A0 = (int)floor(x0 + 0.5), B0 = (int)floor(y0 + 0.5), A1 = (int)floor(x0 + t->ts + 0.5), B1 = (int)floor(y0 + t->ts + 0.5);
        if (A0 < X0) A0 = X0; if (B0 < Y0) B0 = Y0; if (A1 > X0 + cw) A1 = X0 + cw; if (B1 > Y0 + ch) B1 = Y0 + ch;
        for (int y = B0; y < B1; y++) for (int x = A0; x < A1; x++) {
            int sx = (int)((x - x0 + 0.5) / t->ts * tw), sy = (int)((y - y0 + 0.5) / t->ts * th);
            if (sx >= tw) sx = tw - 1; if (sy >= th) sy = th - 1; if (sx < 0) sx = 0; if (sy < 0) sy = 0;
            const unsigned char *sp = tp + (sy * tw + sx) * 4; unsigned char *d = px + ((size_t)(y - Y0) * cw + (x - X0)) * 4;
            float a = sp[3] / 255.0f, da = d[3] / 255.0f, oa = a + da * (1 - a);
            if (oa <= 0) continue;
            for (int q = 0; q < 3; q++) d[q] = (unsigned char)((sp[q] * a + d[q] * da * (1 - a)) / oa + 0.5f);
            d[3] = (unsigned char)(oa * 255 + 0.5f); any = 1;
        }
    }
    if (!any) { free(px); k->st[ci] = 2; return NULL; }
    Img *im = jb_calloc(sizeof(Img)); im->path = "tilemap-chunk"; im->px = px; im->w = cw; im->h = ch; im->loaded = 1;
    k->ck[ci] = im; k->st[ci] = 1; return im;
}
Img *rd_tilemap_layer(TL *t, int li, const char *key) {
    if (t->layerImg[li]) return t->layerImg[li];
    int W = (int)fmax(1, floor(t->w * t->ts + 0.5)), H = (int)fmax(1, floor(t->h * t->ts + 0.5));
    TLC *k = jb_calloc(sizeof(TLC)); k->t = t; k->li = li; k->nx = (W + TL_CHUNK - 1) / TL_CHUNK; k->ny = (H + TL_CHUNK - 1) / TL_CHUNK;
    k->ck = jb_calloc(sizeof(Img*) * k->nx * k->ny); k->st = jb_calloc((size_t)k->nx * k->ny);
    Img *im = jb_calloc(sizeof(Img)); im->path = jb_in(key); im->w = W; im->h = H; im->loaded = 1; im->tlc = k;
    t->layerImg[li] = im;
    return im;
}

/* 타일맵 레이어 그리기: 조각마다 그 자리에 texDraw (회전 · 뒤집기 · 색 · 투명도 · 덧칠 그대로) · 돌리지 않았으면 화면 밖 조각은 만들지도 그리지도 않음 */
static void tlDraw(Obj *o, Img *im, double px, double py, double sw, double sh, double rot, double al, int ov, double oa, double vx, double vy, double vw, double vh) {
    TLC *k = im->tlc;
    double sx = fmin(o->tex.x1, o->tex.x2), sy = fmin(o->tex.y1, o->tex.y2), rw = fabs(o->tex.x2 - o->tex.x1), rh = fabs(o->tex.y2 - o->tex.y1);
    int fx = o->tex.x2 < o->tex.x1, fy = o->tex.y2 < o->tex.y1;
    if (rw <= 0 || rh <= 0) return;
    double L = o->pos[0] - sw / 2, T = o->pos[1] + sh / 2;   /* 그림의 왼쪽 위 (세계) */
    for (int cy = 0; cy < k->ny; cy++) for (int cx = 0; cx < k->nx; cx++) {
        double X0 = cx * TL_CHUNK, Y0 = cy * TL_CHUNK, X1 = fmin(im->w, X0 + TL_CHUNK), Y1 = fmin(im->h, Y0 + TL_CHUNK);
        double a0 = fmax(X0, sx), a1 = fmin(X1, sx + rw), b0 = fmax(Y0, sy), b1 = fmin(Y1, sy + rh);   /* 텍스쳐 칸과 겹치는 부분 */
        if (a1 <= a0 || b1 <= b0) continue;
        double u0 = (a0 - sx) / rw, u1 = (a1 - sx) / rw, v0 = (b0 - sy) / rh, v1 = (b1 - sy) / rh;
        if (fx) { double t_ = 1 - u1; u1 = 1 - u0; u0 = t_; }
        if (fy) { double t_ = 1 - v1; v1 = 1 - v0; v0 = t_; }
        double wx0 = L + u0 * sw, wx1 = L + u1 * sw, wy0 = T - v0 * sh, wy1 = T - v1 * sh;
        double ccx = (wx0 + wx1) / 2, ccy = (wy0 + wy1) / 2, cw = wx1 - wx0, chh = wy0 - wy1;
        if (!rot && (fabs(ccx - vx) - cw / 2 > vw || fabs(ccy - vy) - chh / 2 > vh)) continue;
        Img *ci = tlChunk(k, cx, cy, im->w, im->h); if (!ci) continue;
        Obj q = *o; q.pos[0] = ccx; q.pos[1] = ccy; q.kind = OK_RECT;
        q.tex.ref = ci; q.tex.x1 = fx ? a1 - X0 : a0 - X0; q.tex.x2 = fx ? a0 - X0 : a1 - X0; q.tex.y1 = fy ? b1 - Y0 : b0 - Y0; q.tex.y2 = fy ? b0 - Y0 : b1 - Y0;
        SDL_Texture *t = imgTex(ci); if (!t) continue;
        texDraw(&q, px, py, cw, chh, rot, t, ci, col(o->color, al));
        if (ov) { SDL_Texture *s2 = imgSil(ci); if (s2) texDraw(&q, px, py, cw, chh, rot, s2, ci, col(o->ovColor, oa)); }
    }
}

/* ---------- 입력 ---------- */
static long fN;   /* 프레임 번호 (RT_FRAME 과 같음) */
static int pDown; static long tapF = -9; static double mx, my; static int mIn; static int lkDX, lkDY; static float lkFX, lkFY;
static Click clickLog[32]; static int nClick;
static PtrEv ptrLog[256]; static int nPtr; static long pSeq;
static double ptrs[16][3]; static int nPtrs;
static double fing[16][3]; static int nFing;   /* 화면에 닿은 손가락 (id · x · y) — 닿은 차례 · can.TouchCount · Touch1X … */
static double wheelSum;                        /* can.Wheel — 휠 · 터치패드 두 손가락 누적 (위 / 오므림 반대 = +) */
static struct { int sc; char names[4][24]; int n; } held[64]; static int nHeld;
static struct { char name[24]; long f; } taps[64]; static int nTaps;
static double downAt[16][4]; static int nDown;   /* id, x, y, f */
static void toUnits(int x, int y, double *ux, double *uy) {
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph);
    int ow = pw, oh = ph; if (PGV.w && ren && pg_on()) SDL_GetRendererOutputSize(ren, &ow, &oh), PGV.on = 1, pixSize(&pw, &ph);   /* (0.10.0a) PageJaw 게임 칸: 창 픽셀 → 칸 안 */
    double sx = w ? (double)ow / w : 1, sy = h ? (double)oh / h : 1, u = unitPx(), X = x * sx, Y = y * sy;
    if (PGV.on) { X -= PGV.x; Y -= PGV.y; PGV.on = 0; }
    *ux = (X - pw / 2.0) / u; *uy = (ph / 2.0 - Y) / u;
}
void rd_to_units(int x, int y, double *ux, double *uy) { toUnits(x, y, ux, uy); }   /* (0.9.6b) Emulator pick */
/* (0.9.6b) Emulator 편집 모드의 마우스 — 왼쪽: 손잡이를 끌면 옮기기 · 크기 · 돌리기 / 빈 곳을 누르면 고르기 (같은 것을 또 누르면 한 단계 안쪽: 묶음 → 부분)
 *   오른쪽 끌기 = 자유 시점 돌리기 · 가운데 끌기 = 옮기기 · 휠 = 가까이 / 멀리 · Ctrl = 눈금 (0.5 · 15° · 0.1 배) */
static struct { int drag, axis, moved, lpick; double m0[2], last[2], p0[3], s0[3], r0[3], a0, c0[2]; } GD;
static int EMU_CAMAUTO, OVLPAUSED;   /* (0.9.7a) 멈춘 동안 돌린 시점 (계속하면 게임 카메라로) · 오버레이가 멈춤 */
static double gzSeg(double px, double py, double x0, double y0, double x1, double y1) {
    double dx = x1 - x0, dy = y1 - y0, L = dx * dx + dy * dy, t = L > 1e-9 ? ((px - x0) * dx + (py - y0) * dy) / L : 0; if (t < 0) t = 0; if (t > 1) t = 1;
    double ex = x0 + t * dx - px, ey = y0 + t * dy - py; return sqrt(ex * ex + ey * ey);
}
static int gzHit(double px, double py) {
    if (!GZ.on) return -1; int best = -1; double bd = 9;
    for (int k = 0; k < 3; k++) {
        if (GZ.dim == 2 && (EMU_TOOL == 2 ? k != 2 : k == 2)) continue;
        if (EMU_TOOL == 2) { for (int i = 0; i < 32; i++) if (GZ.rok[k][i] && GZ.rok[k][i + 1]) { double d = gzSeg(px, py, GZ.ring[k][i][0], GZ.ring[k][i][1], GZ.ring[k][i + 1][0], GZ.ring[k][i + 1][1]); if (d < bd) { bd = d; best = k; } } }
        else { if (fabs(GZ.a[k][0] - GZ.o[0]) + fabs(GZ.a[k][1] - GZ.o[1]) < 4) continue; double d = gzSeg(px, py, GZ.o[0], GZ.o[1], GZ.a[k][0], GZ.a[k][1]); if (d < bd) { bd = d; best = k; } }
    }
    return best;
}
static void emuCamInit(void) {
    if (EMU_CAM_ON) return; EMU_CAM = CAM3;
    if (CAM3.zoom > 0 && CAM3.zoom != 1) for (int q = 0; q < 3; q++) EMU_CAM.eye[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;
    EMU_CAM.zoom = 1; EMU_CAM.roll = 0; EMU_CAM_ON = 1;
}
void rd_emu_gizmo(char *out, int cap) {   /* 손잡이 (창 픽셀): "ok\t가운데 x y\t축 끝 x y ×3\t축 길이" · 없으면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph); double kx = pw ? (double)w / pw : 1, ky = ph ? (double)h / ph : 1;
    if (!GZ.on) { snprintf(out, cap, "ok"); return; }
    int L = snprintf(out, cap, "ok\t%.0f %.0f", GZ.o[0] * kx, GZ.o[1] * ky);
    for (int k = 0; k < 3 && L < cap - 40; k++) { float x = GZ.a[k][0], y = GZ.a[k][1]; if (EMU_TOOL == 2) { x = GZ.ring[k][4][0]; y = GZ.ring[k][4][1]; } L += snprintf(out + L, cap - L, "\t%.0f %.0f", x * kx, y * ky); }
    snprintf(out + L, cap - L, "\t%g", GZ.L);   /* 축 길이 (세계 단위) */
}
static void emuOvlClose(void) {   /* 오버레이 닫기: 다중 선택 풀기 · 편집 모드는 플러그인 「편집」 그대로 · 오버레이가 멈췄으면 계속 */
    EMU_OVL = 0; EMU_NMSEL = 0; EMU_EDIT = EMU_EDITP; if (!EMU_EDITP) EMU_OUTLINE = NULL; EMU_SEQ++;
    if (OVLPAUSED) { OVLPAUSED = 0; emu_pause_set(0); }
}
static void emuClick(int middle, double x, double y) {   /* (0.9.7a) 게임 화면 우클릭 = 그 모델을 오버레이로 (또 누르면 안쪽 부분) · 가운데 클릭 = 다중 선택에 넣거나 뺌 */
    if (!emu_edit_ok() && !EMU_EDIT) return;
    char cmd[64], rep[1024]; snprintf(cmd, sizeof cmd, "pick %d %d", (int)x, (int)y); gfx_emu_cmd(cmd, rep, sizeof rep);
    char *ids[16]; int n = 0; for (char *q = strchr(rep, '\t'); q && n < 16; q = strchr(q, '\t')) { *q++ = 0; ids[n++] = q; }
    for (int i = 0; i < n; i++) { char *e = strchr(ids[i], '\t'); if (e) *e = 0; }
    if (!n) { if (!middle && EMU_OVL) emuOvlClose(); emu_dirty(); return; }   /* 빈 곳 우클릭 = 닫기 */
    if (middle && EMU_OVL && EMU_OUTLINE) {
        const char *top = ids[n - 1]; for (int i = 0; i < n; i++) if (!strcmp(ids[i], EMU_OUTLINE)) return;   /* 고른 것 (또는 그 안) 은 그대로 */
        snprintf(cmd, sizeof cmd, "msel+ %s", top); gfx_emu_cmd(cmd, rep, sizeof rep); emu_dirty(); return;
    }
    int cur = -1; for (int i = 0; i < n; i++) if (EMU_OUTLINE && !strcmp(ids[i], EMU_OUTLINE)) cur = i;
    const char *pick = cur > 0 ? ids[cur - 1] : cur == 0 ? ids[0] : ids[n - 1];   /* 처음 = 가장 바깥 묶음 · 또 누르면 안쪽 */
    for (int i = 0; i < EMU_NMSEL; i++) if (!strcmp(EMU_MSEL[i], pick)) { EMU_MSEL[i] = EMU_MSEL[--EMU_NMSEL]; break; }
    snprintf(cmd, sizeof cmd, "sel %s", pick); gfx_emu_cmd(cmd, rep, sizeof rep);
    if (!EMU_OVL) { EMU_OVL = 1; EMU_EDIT = 1; if (!RT_PAUSE) { OVLPAUSED = 1; emu_pause_set(1); } }
    EMU_SEQ++; emu_dirty();
}
void rd_emu_ovl(char *out, int cap) {   /* (0.9.7a) 오버레이 단추 가운데 (창 픽셀) 6 개 · 안 보이면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph); double kx = pw ? (double)w / pw : 1, ky = ph ? (double)h / ph : 1;
    int L = snprintf(out, cap, "ok"); if (!EMU_OVL || !OVBOK) return;
    for (int i = 0; i < OVN && L < cap - 30; i++) { float x, y, s; ovlRect(i, &x, &y, &s); L += snprintf(out + L, cap - L, "\t%.0f %.0f", (x + s / 2) * kx, (y + s / 2) * ky); }
}
/* (0.10.1) Terra 붓 — Emulator 편집 칸의 「지형 붓」: 켜면 왼쪽 끌기가 고르기 · 손잡이 대신 지형을 고침 (실행 중에만 · 코드는 「저장」 이 그림 + 줄로)
 *   TBR_MODE 0 올리기 · 1 내리기 · 2 평평하게 (누른 곳 높이) · 3 부드럽게 · 4 칠하기 (겹 TBR_L · 0 부터) */
int TBR_ON, TBR_MODE, TBR_L; double TBR_R = 4, TBR_S = 0.5; static double TBR_Y; static Terra *TBR_T; static unsigned TBR_LAST;
static int terRay(double px, double py, Terra **out, double *hit) {   /* 창 그림 픽셀 → 지난 프레임 카메라의 광선 → 가장 가까운 지형 점 */
    if (!nTERS || C3f <= 0) return 0;
    double d[3]; for (int q = 0; q < 3; q++) d[q] = C3F[q] + C3R[q] * (px - C3W / 2) / C3f + C3U[q] * (C3H / 2 - py) / C3f; norm3(d);
    double best = 1e300; int got = 0;
    for (int k = 0; k < nTERS; k++) { Terra *T = TERS[k]; if (!T || !T->o || T->o->dead) continue;
        double lo[3] = {T->lo[0], T->lo[1] - 1e-6, T->lo[2]}, hi[3] = {T->lo[0] + T->ext[0], T->lo[1] + T->ext[1] + 1e-6, T->lo[2] + T->ext[2]}, t0 = 0, t1 = 1e300;
        for (int a = 0; a < 3; a++) { if (fabs(d[a]) < 1e-12) { if (C3E[a] < lo[a] || C3E[a] > hi[a]) { t0 = 1; t1 = 0; } continue; }
            double u = (lo[a] - C3E[a]) / d[a], v = (hi[a] - C3E[a]) / d[a]; if (u > v) { double x = u; u = v; v = x; } if (u > t0) t0 = u; if (v < t1) t1 = v; }
        if (t0 > t1 || t0 >= best) continue;
        double st = fmin(T->dx, T->dz) * 0.5, prev = t0; int n = (int)((t1 - t0) / st) + 2; if (n > 40000) { n = 40000; st = (t1 - t0) / (n - 2); }
        for (int i = 0; i <= n; i++) { double t = fmin(t0 + i * st, t1), y; double p[3] = {C3E[0] + d[0] * t, C3E[1] + d[1] * t, C3E[2] + d[2] * t};
            if (ter_at(T, p[0], p[2], &y, NULL) && p[1] <= y) {   /* 넘어감 → 반으로 나눠 좁힘 */
                double a = prev, b = t; for (int r = 0; r < 24; r++) { double m = (a + b) / 2, ym; double q[3] = {C3E[0] + d[0] * m, C3E[1] + d[1] * m, C3E[2] + d[2] * m}; if (ter_at(T, q[0], q[2], &ym, NULL) && q[1] <= ym) b = m; else a = m; }
                if (b < best) { best = b; *out = T; for (int q = 0; q < 3; q++) hit[q] = C3E[q] + d[q] * b; got = 1; } break; }
            prev = t; if (t >= t1) break; }
    }
    return got;
}
static int caveRayPx(double px, double py, double *hit, double *dir) {   /* (0.10.1) 창 픽셀 → 동굴 (지형 포함) 바위 첫 점 */
    if (!nCAVES || C3f <= 0) return 0; double d[3]; for (int q = 0; q < 3; q++) d[q] = C3F[q] + C3R[q] * (px - C3W / 2) / C3f + C3U[q] * (C3H / 2 - py) / C3f; norm3(d);
    double best = 1e300, h[3]; int got = 0;
    for (int k = 0; k < nCAVES; k++) { Cave *C = CAVES[k]; if (C->solid ? 0 : !C->T || !C->T->o || C->T->o->dead) continue;
        if (cave_ray(C, C3E, d, 400, h)) { double e[3] = {h[0] - C3E[0], h[1] - C3E[1], h[2] - C3E[2]}, L = dot3(e, e); if (L < best) { best = L; memcpy(hit, h, sizeof h); got = 1; } } }
    if (dir) memcpy(dir, d, sizeof d); return got;
}
int rd_cave_hit(double x, double y, char *out, int cap) {   /* (시험) 창 픽셀 → "ok\tx y z" · 없으면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph); double p[3];
    if (!caveRayPx(x * (w ? (double)pw / w : 1), y * (h ? (double)ph / h : 1), p, NULL)) { snprintf(out, cap, "ok"); return 0; }
    snprintf(out, cap, "ok\t%.4g %.4g %.4g", p[0], p[1], p[2]); return 1;
}
static void terBrushAt(double px, double py, int first) {
    if (TBR_MODE >= 5) {   /* (0.10.1) 동굴 파기 · 메우기 — 누른 바위 겉에 공 (메우기는 눈 쪽으로 반지름 절반 당김) · 0.06 초에 한 번 */
        static unsigned last; unsigned now = SDL_GetTicks(); if (!first && now - last < 60) return; last = now;
        double p[3], d[3]; if (!caveRayPx(px, py, p, d)) return; extern void gfx_cave_brush(const double *p, double r, int fill);
        double r = TBR_R * (0.4 + 0.6 * TBR_S); if (TBR_MODE == 6) for (int q = 0; q < 3; q++) p[q] -= d[q] * r * 0.5;
        gfx_cave_brush(p, r, TBR_MODE == 6); EMU_SEQ++; emu_dirty(); return;
    }
    Terra *T = NULL; double p[3]; if (!terRay(px, py, &T, p)) return;
    if (first) { TBR_T = T; TBR_Y = p[1]; TBR_LAST = 0; } else if (T != TBR_T) return;
    unsigned now = SDL_GetTicks(); double dt = TBR_LAST ? fmin(0.1, (now - TBR_LAST) / 1000.0) : 1 / 30.0; TBR_LAST = now;   /* 세기 = 1 초에 (끌 때 · 움직임마다) */
    double s = TBR_S * dt * 3;
    switch (TBR_MODE) {
    case 0: case 1: ter_raise(T, p[0], p[2], TBR_R, (TBR_MODE ? -1 : 1) * s * fmax(TBR_R * 0.25, T->ext[1] * 0.05)); break;
    case 2: ter_flatten(T, p[0], p[2], TBR_R, TBR_Y); break;
    case 3: ter_smooth(T, p[0], p[2], TBR_R, fmin(1, s * 2)); break;
    default: if (TBR_L >= 0 && TBR_L < 8 && T->L[TBR_L].img) ter_paint(T, TBR_L, p[0], p[2], TBR_R, fmin(1, s)); break;
    }
    EMU_SEQ++; emu_dirty();
}
int rd_ter_hit(double x, double y, char *out, int cap) {   /* (시험) 창 픽셀 → "ok\tid\tx y z" · 없으면 "ok" */
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph);
    Terra *T = NULL; double p[3]; if (!terRay(x * (w ? (double)pw / w : 1), y * (h ? (double)ph / h : 1), &T, p)) { snprintf(out, cap, "ok"); return 0; }
    snprintf(out, cap, "ok\t%s\t%.4g %.4g %.4g", T->id, p[0], p[1], p[2]); return 1;
}
void rd_emu_mouse(int kind, double x, double y, int fromSdl) {
    (void)fromSdl;
    int w = RT_OPT.winW, h = RT_OPT.winH; if (win) SDL_GetWindowSize(win, &w, &h); int pw, ph; pixSize(&pw, &ph);
    double px = x * (w ? (double)pw / w : 1), py = y * (h ? (double)ph / h : 1);
#ifdef JB_WASM
    int snap = 0;   /* 편집 모드는 Emulator (EXE 실행기) 만 */
#else
    int snap = (SDL_GetModState() & KMOD_CTRL) != 0;
#endif
    if (kind == 0) {
        { int t = ovlHit(px, py); if (t >= 0) { char rep[64];   /* (0.9.7a) 오버레이 단추 */
            if (t < 4) { static const char *TN[4] = {"tool move", "tool scale", "tool rot", "tool pivot"}; gfx_emu_cmd(TN[t], rep, sizeof rep); }
            else if (t == 4) { EMU_MLREQ++; EMU_SEQ++; }
            else emuOvlClose();
            emu_dirty(); return; } }
        { int t = gtmHit(px, py); if (t >= 0) { static const char *TN[4] = {"tool move", "tool scale", "tool rot", "tool pivot"}; char rep[64]; gfx_emu_cmd(TN[t], rep, sizeof rep); emu_dirty(); return; } }
        if (TBR_ON && nTERS && gfx_oje()) { GD.drag = 6; GD.moved = 0; terBrushAt(px, py, 1); return; }   /* (0.10.1) 지형 붓 */
        int k = gzHit(px, py); double R[9]; int gd = 0;
        if (k >= 0 && gfx_emu_pivot(GD.p0, R, GD.s0, GD.r0, &gd)) { GD.drag = 1; GD.axis = k; GD.m0[0] = px; GD.m0[1] = py; GD.a0 = atan2(-(py - GZ.o[1]), px - GZ.o[0]); return; }
        if (EMU_FREE && gfx_oje() && GD.lpick != 2) { GD.drag = 3; GD.lpick = 1; GD.moved = 0; GD.c0[0] = GD.last[0] = px; GD.c0[1] = GD.last[1] = py; return; }   /* (0.9.8) 카메라 벗어남: 왼쪽 끌기 = 돌리기 · 그냥 누르면 (편집 중) 고르기 */
        char cmd[64], rep[1024]; snprintf(cmd, sizeof cmd, "pick %d %d", (int)x, (int)y); gfx_emu_cmd(cmd, rep, sizeof rep);
        char *ids[16]; int n = 0; for (char *q = strchr(rep, '\t'); q && n < 16; q = strchr(q, '\t')) { *q++ = 0; ids[n++] = q; }
        for (int i = 0; i < n; i++) { char *e = strchr(ids[i], '\t'); if (e) *e = 0; }
        const char *pick = NULL;
        if (n) { int cur = -1; for (int i = 0; i < n; i++) if (EMU_OUTLINE && !strcmp(ids[i], EMU_OUTLINE)) cur = i; pick = cur > 0 ? ids[cur - 1] : cur == 0 ? ids[0] : ids[n - 1]; }   /* 처음 = 가장 바깥 묶음 · 또 누르면 안쪽 */
        snprintf(cmd, sizeof cmd, "sel %s", pick ? pick : ""); gfx_emu_cmd(cmd, rep, sizeof rep); emu_dirty(); return;
    }
    if (kind == 4 || kind == 6) { int click = GD.drag == kind - 1 && !GD.moved; GD.drag = 0; if (click) emuClick(kind == 6, x, y); return; }   /* (0.9.7a) 움직이지 않고 뗌 = 누름 (우클릭 · 가운데 클릭) */
    if (kind == 2) { int click = GD.lpick && GD.drag == 3 && !GD.moved; GD.drag = 0; GD.lpick = 0; if (click && EMU_EDIT) { GD.lpick = 2; rd_emu_mouse(0, x, y, 0); GD.drag = 0; GD.lpick = 0; } return; }
    if (kind == 3 || kind == 5) { GD.drag = kind; GD.moved = 0; GD.c0[0] = GD.last[0] = px; GD.last[1] = GD.c0[1] = py; return; }   /* 시점은 끌기 시작할 때 (누르기만 하면 그대로) */
    if (kind == 7) { if (!gfx_oje() || !(EMU_EDIT || RT_PAUSE || EMU_FREE)) return; if (!EMU_CAM_ON && !EMU_EDIT) EMU_CAMAUTO = 1; emuCamInit(); double f = pow(0.88, x); for (int q = 0; q < 3; q++) EMU_CAM.eye[q] = EMU_CAM.at[q] + (EMU_CAM.eye[q] - EMU_CAM.at[q]) * f; EMU_SEQ++; emu_dirty(); return; }
    if (kind != 1 || !GD.drag) return;
    if (GD.drag == 6) { terBrushAt(px, py, 0); return; }
    if (GD.drag == 3 || GD.drag == 5) {   /* 자유 시점 */
        if (!GD.moved) { if (fabs(px - GD.c0[0]) + fabs(py - GD.c0[1]) < 5) return; if (!gfx_oje() || !(EMU_EDIT || RT_PAUSE || EMU_FREE)) { GD.drag = 0; return; }   /* 실행 중 (편집 아님) 에는 게임 카메라 그대로 */
            GD.moved = 1; if (!EMU_CAM_ON && !EMU_EDIT) EMU_CAMAUTO = 1; emuCamInit(); }
        double dx = px - GD.last[0], dy = py - GD.last[1]; GD.last[0] = px; GD.last[1] = py;
        double v[3] = {EMU_CAM.eye[0] - EMU_CAM.at[0], EMU_CAM.eye[1] - EMU_CAM.at[1], EMU_CAM.eye[2] - EMU_CAM.at[2]}, r = sqrt(dot3(v, v)); if (r < 1e-9) r = 1e-9;
        if (GD.drag == 3) {
            double yaw = atan2(v[0], v[2]) - dx * 0.006, pit = asin(fmax(-1, fmin(1, v[1] / r))) + dy * 0.006; if (pit > 1.53) pit = 1.53; if (pit < -1.53) pit = -1.53;
            EMU_CAM.eye[0] = EMU_CAM.at[0] + r * cos(pit) * sin(yaw); EMU_CAM.eye[1] = EMU_CAM.at[1] + r * sin(pit); EMU_CAM.eye[2] = EMU_CAM.at[2] + r * cos(pit) * cos(yaw);
        } else {
            double f[3] = {-v[0] / r, -v[1] / r, -v[2] / r}, up[3] = {0, 1, 0}, rt[3], u[3]; cross3(f, up, rt); norm3(rt); cross3(rt, f, u);
            double k = r * 0.0016; for (int q = 0; q < 3; q++) { double m = (-dx * rt[q] + dy * u[q]) * k; EMU_CAM.eye[q] += m; EMU_CAM.at[q] += m; }
        }
        EMU_SEQ++; emu_dirty(); return;
    }
    /* 손잡이 끌기 — 시작 값에서 마우스가 축을 따라 간 만큼 */
    int k = GD.axis; char cmd[200], rep[256]; double v[3]; const char *what;
    const char *id = EMU_OUTLINE; if (!id) { GD.drag = 0; return; }
    if (EMU_TOOL == 2) {
        double a = atan2(-(py - GZ.o[1]), px - GZ.o[0]), d = (a - GD.a0) / D2R; while (d > 180) d -= 360; while (d < -180) d += 360;
        double toward = GZ.dim == 2 ? 1 : -dot3(GZ.ax[k], C3F) >= 0 ? 1 : -1; d *= toward;   /* 축이 이쪽을 보면 화면에서 시계 반대 = + */
        memcpy(v, GD.r0, sizeof v); v[k] += d; if (snap) v[k] = round(v[k] / 15) * 15; what = "rot";
    } else {
        double Ax = GZ.a[k][0] - GZ.o[0], Ay = GZ.a[k][1] - GZ.o[1], L2 = Ax * Ax + Ay * Ay; if (L2 < 1) return;
        double t = ((px - GD.m0[0]) * Ax + (py - GD.m0[1]) * Ay) / L2;   /* 축 길이 (화면) 의 몇 배 */
        if (EMU_TOOL == 0 || EMU_TOOL == 3) { memcpy(v, GD.p0, sizeof v); double dw = t * GZ.L; for (int q = 0; q < 3; q++) v[q] += GZ.ax[k][q] * dw; if (snap) v[k] = round(v[k] * (EMU_TOOL == 3 ? 10 : 2)) / (EMU_TOOL == 3 ? 10 : 2); what = EMU_TOOL == 3 ? "cm" : "pos"; }
        else { memcpy(v, GD.s0, sizeof v); double f = 1 + t; if (snap) f = round(f * 10) / 10; if (f < 0.02) f = 0.02; v[k] = GD.s0[k] * f; what = "scale"; }
    }
    snprintf(cmd, sizeof cmd, "set %s %s %.6g %.6g %.6g", id, what, v[0], v[1], v[2]); gfx_emu_cmd(cmd, rep, sizeof rep); EMU_SEQ++; emu_dirty();
}
static void plog(int id, char k, double x, double y) {
    if (nPtr == 256) { memmove(ptrLog, ptrLog + 1, sizeof(PtrEv) * 255); nPtr--; }
    PtrEv *e = &ptrLog[nPtr++]; e->s = ++pSeq; e->id = id; e->k = k; e->x = x; e->y = y; e->t = perf_now();
}
static void keyNames(SDL_Keysym ks, char out[4][24], int *n) {
    *n = 0; const char *nm = NULL; char b[32];
    SDL_Keycode k = ks.sym;
    if (k >= 'a' && k <= 'z') { b[0] = (char)k; b[1] = 0; nm = b; }
    else if (k >= '0' && k <= '9') { b[0] = (char)k; b[1] = 0; nm = b; }
    else switch (k) {
        case SDLK_SPACE: nm = "space"; break; case SDLK_RETURN: case SDLK_KP_ENTER: nm = "enter"; break; case SDLK_ESCAPE: nm = "esc"; break;
        case SDLK_UP: nm = "up"; break; case SDLK_DOWN: nm = "down"; break; case SDLK_LEFT: nm = "left"; break; case SDLK_RIGHT: nm = "right"; break;
        case SDLK_LSHIFT: case SDLK_RSHIFT: nm = "shift"; break; case SDLK_LCTRL: case SDLK_RCTRL: nm = "ctrl"; break;
        case SDLK_LALT: case SDLK_RALT: nm = "alt"; break; case SDLK_LGUI: case SDLK_RGUI: nm = "meta"; break;
        case SDLK_TAB: nm = "tab"; break; case SDLK_BACKSPACE: nm = "backspace"; break; case SDLK_DELETE: nm = "delete"; break;
        case SDLK_HOME: nm = "home"; break; case SDLK_END: nm = "end"; break; case SDLK_PAGEUP: nm = "pageup"; break; case SDLK_PAGEDOWN: nm = "pagedown"; break;
        case SDLK_INSERT: nm = "insert"; break; case SDLK_CAPSLOCK: nm = "capslock"; break;
        default:
            if (k >= SDLK_F1 && k <= SDLK_F12) { snprintf(b, sizeof b, "f%d", (int)(k - SDLK_F1 + 1)); nm = b; }
            else if (k > 32 && k < 127) { b[0] = (char)k; b[1] = 0; nm = b; }
    }
    if (nm) snprintf(out[(*n)++], 24, "%s", nm);
    /* e.code 쪽 이름 (Comma → "comma" 등) */
    static const struct { SDL_Keycode k; const char *n; } CODE[] = {{',', "comma"},{'.', "period"},{'/', "slash"},{';', "semicolon"},{'\'', "quote"},{'[', "bracketleft"},{']', "bracketright"},{'\\', "backslash"},{'-', "minus"},{'=', "equal"},{'`', "backquote"},{0, NULL}};
    for (int i = 0; CODE[i].n; i++) if (CODE[i].k == k && *n < 4) snprintf(out[(*n)++], 24, "%s", CODE[i].n);
}
int in_key(const char *canon) {
    if (!opened) return 0;
    for (int i = 0; i < nHeld; i++) for (int q = 0; q < held[i].n; q++) if (!strcmp(held[i].names[q], canon)) return 1;
    for (int i = 0; i < nTaps; i++) if (!strcmp(taps[i].name, canon) && RT_FRAME <= taps[i].f + 1) return 1;
    return 0;
}
int in_clicked(void) { return opened && (pDown > 0 || RT_FRAME <= tapF + 1) ? 1 : 0; }
int in_mouse_in(void) { return opened && mIn; }
void in_mouse(double *x, double *y) { *x = mx; *y = my; }
int in_clicks(Click **out) { *out = clickLog; return opened ? nClick : 0; }
int in_ptrlog(PtrEv **out) { *out = ptrLog; return opened ? nPtr : 0; }
int in_pointers(double (**xy)[3]) { *xy = ptrs; return opened ? nPtrs : 0; }
double in_wheel(void) { return wheelSum; }
int in_touch(int i, double *x, double *y) {
    if (!opened) return 0;
    if (i < 0) return nFing;
    if (i >= nFing) return 0;
    *x = fing[i][1]; *y = fing[i][2]; return 1;
}
static void fingSet(int id, double x, double y, int kind) {   /* kind 0 움직임 · 1 닿음 · 2 뗌 */
    int fi = -1; for (int i = 0; i < nFing; i++) if ((int)fing[i][0] == id) fi = i;
    if (kind == 2) { if (fi >= 0) { memmove(fing[fi], fing[fi + 1], sizeof fing[0] * (nFing - fi - 1)); nFing--; } return; }
    if (fi < 0) { if (kind == 0 || nFing >= 16) return; fi = nFing++; }
    fing[fi][0] = id; fing[fi][1] = x; fing[fi][2] = y;
}
void in_wheel_add(double d) { wheelSum += d; }
static void keyDown(SDL_Keysym ks, int repeat) {
    char nm[4][24]; int n; keyNames(ks, nm, &n);
    int hi = -1; for (int i = 0; i < nHeld; i++) if (held[i].sc == ks.scancode) hi = i;
    if (hi < 0 && nHeld < 64) hi = nHeld++;
    if (hi >= 0) { held[hi].sc = ks.scancode; held[hi].n = n; memcpy(held[hi].names, nm, sizeof nm); }
    if (!repeat) for (int q = 0; q < n; q++) {
        int ti = -1; for (int i = 0; i < nTaps; i++) if (!strcmp(taps[i].name, nm[q])) ti = i;
        if (ti < 0 && nTaps < 64) ti = nTaps++;
        if (ti >= 0) { snprintf(taps[ti].name, 24, "%s", nm[q]); taps[ti].f = RT_FRAME; }
    }
}
static void keyUp(SDL_Keysym ks) { for (int i = 0; i < nHeld; i++) if (held[i].sc == ks.scancode) { held[i] = held[--nHeld]; return; } }
static void ptrDown(int id, double x, double y) {
    mIn = 1; mx = x; my = y; pDown++; tapF = RT_FRAME;
    if (nDown < 16) { downAt[nDown][0] = id; downAt[nDown][1] = x; downAt[nDown][2] = y; downAt[nDown][3] = (double)RT_FRAME; nDown++; }
    int pi = -1; for (int i = 0; i < nPtrs; i++) if ((int)ptrs[i][0] == id) pi = i;
    if (pi < 0 && nPtrs < 16) pi = nPtrs++;
    if (pi >= 0) { ptrs[pi][0] = id; ptrs[pi][1] = x; ptrs[pi][2] = y; }
    plog(id, 'd', x, y);
}
static void ptrMove(int id, double x, double y) {
    for (int i = 0; i < nPtrs; i++) if ((int)ptrs[i][0] == id) { ptrs[i][1] = x; ptrs[i][2] = y; plog(id, 'm', x, y); }
}
static void ptrUp(int id, double x, double y) {
    int had = 0; for (int i = 0; i < nPtrs; i++) if ((int)ptrs[i][0] == id) { had = 1; ptrs[i][0] = ptrs[nPtrs - 1][0]; ptrs[i][1] = ptrs[nPtrs - 1][1]; ptrs[i][2] = ptrs[nPtrs - 1][2]; nPtrs--; break; }
    if (had) plog(id, 'u', x, y);
    pDown = pDown > 0 ? pDown - 1 : 0;
    int di = -1; for (int i = 0; i < nDown; i++) if ((int)downAt[i][0] == id) di = i;
    if (di < 0) return;
    double dx = downAt[di][1], dy = downAt[di][2]; long df = (long)downAt[di][3];
    downAt[di][0] = downAt[nDown - 1][0]; downAt[di][1] = downAt[nDown - 1][1]; downAt[di][2] = downAt[nDown - 1][2]; downAt[di][3] = downAt[nDown - 1][3]; nDown--;
    mx = x; my = y;
    if (nClick == 32) { memmove(clickLog, clickLog + 1, sizeof(Click) * 31); nClick--; }
    Click *k = &clickLog[nClick++]; k->dx = dx; k->dy = dy; k->ux = x; k->uy = y; k->t = perf_now(); k->f = RT_FRAME; k->df = df;
}
/* 입력 하나를 넣음 (--keys · Emulator 의 재생 · 매크로) — key = 키 이름 · click@x;y · move@x;y · wheel@n · text@글자 · touch@ · tmove@ */
static const char *codeAlias(const char *k) {   /* 한 글자 키의 다른 이름 (keyNames 의 CODE 와 같음) */
    static const char *const A[][2] = {{",", "comma"},{".", "period"},{"/", "slash"},{";", "semicolon"},{"'", "quote"},{"[", "bracketleft"},{"]", "bracketright"},{"-", "minus"},{"=", "equal"},{NULL, NULL}};
    for (int i = 0; A[i][0]; i++) if (!strcmp(A[i][0], k)) return A[i][1];
    return NULL;
}
void rd_inject(const char *key, int down) {
    if (!strncmp(key, "move@", 5)) { double x = 0, y = 0; sscanf(key + 5, "%lf;%lf", &x, &y); mIn = 1; mx = x; my = y; ptrMove(1, x, y); return; }
    if (!strncmp(key, "text@", 5)) { if (down) ti_append(key + 5); return; }   /* text@글자 — jaw.textInput 의 시험 (입력기 대신) */
    if (!strcmp(key, "enter") && down) ti_enter();
    if (!strncmp(key, "wheel@", 6)) { if (down) wheelSum += atof(key + 6); return; }   /* wheel@칸 — can.Wheel 의 시험 */
    if (!strncmp(key, "touch@", 6) || !strncmp(key, "tmove@", 6)) {   /* touch@번호;x;y (:d 닿음 · :u 뗌) · tmove@번호;x;y — 손가락 시험 (화면 단위) */
        int fid = 0; double x = 0, y = 0; sscanf(key + 6, "%d;%lf;%lf", &fid, &x, &y); fid += 2;
        int kind = key[0] == 't' && key[1] == 'm' ? 0 : down ? 1 : 2;
        fingSet(fid, x, y, kind);
        if (kind == 1) ptrDown(fid, x, y); else if (kind == 0) { mx = x; my = y; ptrMove(fid, x, y); } else ptrUp(fid, x, y);
        return;
    }
    if (!strncmp(key, "click@", 6)) {   /* click@x;y (화면 단위) */
        double x = 0, y = 0; sscanf(key + 6, "%lf;%lf", &x, &y);
        if (down) ptrDown(1, x, y);
        else { ptrUp(1, x, y); int pw, ph; pixSize(&pw, &ph); double u = unitPx(); linkClick(x * u + pw / 2.0, ph / 2.0 - y * u); }   /* 링크 [[…]] 도 */
        return;
    }
    int hi = -1; for (int q = 0; q < nHeld; q++) if ((held[q].n && !strcmp(held[q].names[0], key))) hi = q;
    if (down) {
        if (hi < 0 && nHeld < 64) hi = nHeld++;
        if (hi >= 0) { held[hi].sc = 100000 + hi; held[hi].n = 1; snprintf(held[hi].names[0], 24, "%s", key); const char *al = codeAlias(key); if (al) { snprintf(held[hi].names[1], 24, "%s", al); held[hi].n = 2; } }
        int ti = -1; for (int q = 0; q < nTaps; q++) if (!strcmp(taps[q].name, key)) ti = q;
        if (ti < 0 && nTaps < 64) ti = nTaps++;
        if (ti >= 0) { snprintf(taps[ti].name, 24, "%s", key); taps[ti].f = RT_FRAME; }
    } else if (hi >= 0) held[hi] = held[--nHeld];

}
/* 테스트용: --keys "ms:키:d|u,…" (ms = 창이 열린 때부터) */
typedef struct { double t; char key[96]; int down; int done; } KS;
static KS *ks; static int nks, ksParsed;
static void keyScript(void) {
    if (!RT_OPT.keys) return;
    if (!ksParsed) {
        ksParsed = 1; char *s = jb_strdup(RT_OPT.keys), *save = NULL;
        for (char *tok = strtok_r(s, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
            ks = jb_realloc(ks, sizeof(KS) * (nks + 1)); KS *k = &ks[nks]; memset(k, 0, sizeof *k);
            char *a = strchr(tok, ':'); if (!a) continue; *a = 0; char *b = strchr(a + 1, ':'); if (!b) continue; *b = 0;
            k->t = atof(tok); snprintf(k->key, sizeof k->key, "%s", a + 1); k->down = b[1] != 'u'; nks++;
        }
    }
    static double t0; if (!t0) t0 = perf_now();   /* 시각은 창이 열린 뒤 첫 프레임부터 (CI 에서 창이 늦게 열려도 밀린 입력이 한꺼번에 일어나지 않게) */
    double now = perf_now() - t0;
    for (int i = 0; i < nks; i++) {
        if (ks[i].done || now < ks[i].t) continue; ks[i].done = 1;
        rd_inject(ks[i].key, ks[i].down);
    }
}
static int shotDone;
void rd_poll(void) {
    (void)fN;
    if (!opened) return;
    if (wantOpen) reallyOpen();
    keyScript();
    EMU(emu_poll());
#ifndef JB_WASM
    if (EMU_CAMAUTO && !RT_PAUSE && !EMU_EDIT && !EMU_FREE) { EMU_CAMAUTO = 0; if (EMU_CAM_ON) { EMU_CAM_ON = 0; EMU_SEQ++; } }   /* (0.9.7a) 멈춘 동안 돌린 시점 → 계속하면 게임 카메라 */
#endif
    SDL_Event e; double hs = 0;   /* (0.10.1) JDH_FRAMELOG: 입력 시간 나눔 — SDL 펌프 (창 메시지 · 드라이버) · 이벤트 하나 처리 최대 */
    while (1) {
        double t0 = FL_ON > 0 ? perf_now() : 0; if (hs > 0 && t0 - hs > RD_PIN[2]) RD_PIN[2] = t0 - hs;
        int got = SDL_PollEvent(&e);
        if (FL_ON > 0) { hs = perf_now(); RD_PIN[1] += hs - t0; }
        if (!got) break;
        if (FL_ON > 0) { RD_PIN[0]++; if (e.type == SDL_MOUSEMOTION) RD_PIN[3]++; }
#ifndef JB_WASM
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_SPACE && (e.key.keysym.mod & KMOD_ALT)) { if (!e.key.repeat) { void emu_toggle_pause(void); emu_toggle_pause(); } continue; }   /* Alt+Space = 일시 정지 (게임에는 안 넘김) */
        if (!emu_live_input() && (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP || e.type == SDL_TEXTINPUT || e.type == SDL_TEXTEDITING || e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP || e.type == SDL_MOUSEWHEEL || e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP)) continue;   /* 지점까지 재생하는 동안은 실제 입력을 받지 않음 */
        if (!EMU_EDIT && emu_active()) {   /* (0.9.7a) 우클릭 · 가운데 클릭 (게임은 왼쪽 단추만 씀) = 오버레이 · 멈춘 동안 끌기 = 시점 돌리기 · 휠 = 가까이 */
            int b = e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP ? e.button.button : 0;
            if (b == SDL_BUTTON_RIGHT || b == SDL_BUTTON_MIDDLE) { rd_emu_mouse((b == SDL_BUTTON_RIGHT ? 3 : 5) + (e.type == SDL_MOUSEBUTTONUP), e.button.x, e.button.y, 1); continue; }
            if (e.type == SDL_MOUSEMOTION && GD.drag) { rd_emu_mouse(1, e.motion.x, e.motion.y, 1); if (GD.moved) continue; }
            if (EMU_FREE && gfx_oje() && (b == SDL_BUTTON_LEFT || (e.type == SDL_MOUSEMOTION && GD.drag))) { rd_emu_mouse(b ? (e.type == SDL_MOUSEBUTTONUP ? 2 : 0) : 1, b ? e.button.x : e.motion.x, b ? e.button.y : e.motion.y, 1); continue; }   /* (0.9.8) 카메라 벗어남: 왼쪽은 시점 (게임에 안 넘김) */
            if (e.type == SDL_MOUSEWHEEL && (RT_PAUSE || EMU_FREE) && gfx_oje()) { double d = e.wheel.preciseY; if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d; rd_emu_mouse(7, d, 0, 1); continue; }
        }
        if (EMU_EDIT) {   /* (0.9.6b) 편집 모드: 마우스 · 키는 게임에 넘기지 않음 (W 옮기기 · E 돌리기 · R 크기 · T 피벗 · Esc 고르기 풀기 · 오른쪽 위 단추 넷도 같음) */
            int wd = 0;
            if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) { int up = e.type == SDL_MOUSEBUTTONUP, b = e.button.button; rd_emu_mouse(b == SDL_BUTTON_RIGHT ? 3 + up : b == SDL_BUTTON_MIDDLE ? 5 + up : up ? 2 : 0, e.button.x, e.button.y, 1); wd = 1; }
            else if (e.type == SDL_MOUSEMOTION) { rd_emu_mouse(1, e.motion.x, e.motion.y, 1); wd = 1; }
            else if (e.type == SDL_MOUSEWHEEL) { double d = e.wheel.preciseY; if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d; rd_emu_mouse(7, d, 0, 1); wd = 1; }
            else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE && EMU_OVL) { emuOvlClose(); emu_dirty(); wd = 1; }   /* (0.9.7a) Esc = 오버레이 닫기 */
            else if (e.type == SDL_KEYDOWN) { SDL_Keycode k = e.key.keysym.sym; const char *t = k == SDLK_w ? "tool move" : k == SDLK_e ? "tool rot" : k == SDLK_r ? "tool scale" : k == SDLK_t ? "tool pivot" : k == SDLK_ESCAPE ? "sel" : NULL; if (t) { char rep[64]; gfx_emu_cmd(t, rep, sizeof rep); emu_dirty(); } wd = 1; }
            else if (e.type == SDL_KEYUP || e.type == SDL_TEXTINPUT || e.type == SDL_TEXTEDITING || e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP) wd = 1;
            if (wd) continue;
        }
        if ((e.type == SDL_KEYDOWN && !e.key.repeat) || e.type == SDL_KEYUP) { char nm[4][24]; int n; keyNames(e.key.keysym, nm, &n); if (n) emu_key(nm[0], e.type == SDL_KEYDOWN); }   /* Emulator 입력 기록 (JDH_RUN_REC) */
        if (e.type == SDL_TEXTINPUT && ti_on() && !(SDL_GetModState() & KMOD_CTRL)) emu_text(e.text.text);
#endif
#ifndef JB_WASM
        if (pg_on() && ren && pageEvent(&e)) continue;   /* (0.10.0a) PageJaw: 스크롤 · 단추 · 링크 (게임 칸 밖) */
#endif
        switch (e.type) {
        case SDL_QUIT: fflush(stdout); au_stop_all(); _exit(0);
        case SDL_KEYDOWN: keyDown(e.key.keysym, e.key.repeat);
#ifndef JB_WASM   /* wasm 은 jbw.mjs 의 글자 칸이 맡음 */
            if (ti_on()) {   /* jaw.textInput — Backspace · Enter · Ctrl+V · Ctrl+C (textin.c) */
                SDL_Keycode k = e.key.keysym.sym; int ctl = (e.key.keysym.mod & KMOD_CTRL) != 0;
                if (k == SDLK_BACKSPACE) ti_backspace();
                else if ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && !e.key.repeat) ti_enter();
                else if (ctl && k == SDLK_v) { extern char *jb_clip_get(Env *env, Node *c, int *st); int st; char *t = jb_clip_get(NULL, NULL, &st); for (char *q = t; *q; q++) if (*q == '\n' || *q == '\r' || *q == '\t') *q = ' '; ti_append(t); free(t); }
                else if (ctl && k == SDLK_c) { extern int jb_clip_set(const char *s); char *t = ti_text(); jb_clip_set(t); free(t); }
            }
#endif
            break;
#ifndef JB_WASM
        case SDL_TEXTINPUT: if (ti_on() && !(SDL_GetModState() & KMOD_CTRL)) ti_append(e.text.text); break;
        case SDL_TEXTEDITING: ti_compose(e.edit.text); break;
#endif
        case SDL_KEYUP: keyUp(e.key.keysym); break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_LEAVE) mIn = 0;
            else if (e.window.event == SDL_WINDOWEVENT_ENTER) mIn = 1;
            else if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) { nHeld = 0; nTaps = 0; }
            break;
        case SDL_MOUSEMOTION: { double x, y; toUnits(e.motion.x, e.motion.y, &x, &y); EMU(emu_ptr(0, x, y)); mIn = 1; mx = x; my = y; ptrMove(1, x, y); break; }
        case SDL_MOUSEBUTTONDOWN: if (e.button.button == SDL_BUTTON_LEFT) { double x, y; toUnits(e.button.x, e.button.y, &x, &y); EMU(emu_ptr(1, x, y)); ptrDown(1, x, y); lkDX = e.button.x; lkDY = e.button.y; } break;
        case SDL_MOUSEBUTTONUP: if (e.button.button == SDL_BUTTON_LEFT) { double x, y; toUnits(e.button.x, e.button.y, &x, &y); EMU(emu_ptr(2, x, y)); ptrUp(1, x, y);
            if (nLH && abs(e.button.x - lkDX) + abs(e.button.y - lkDY) < 12) { int w = 1, h = 1, pw, ph; if (win) SDL_GetWindowSize(win, &w, &h); pixSize(&pw, &ph); linkClick(e.button.x * (double)pw / (w ? w : 1), e.button.y * (double)ph / (h ? h : 1)); } } break;
        case SDL_MOUSEWHEEL: {   /* 1 = 휠 한 칸 위 (터치패드는 소수 · 뒤집힌 설정이면 되돌림) */
#ifdef JB_WASM
            double d = e.wheel.preciseY;
#else
            double d = e.wheel.preciseY; if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) d = -d;
#endif
            EMU(emu_wheel(d)); wheelSum += d; break;
        }
        case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: {
            int pw, ph; pixSize(&pw, &ph); double u = unitPx(), fx = e.tfinger.x * pw, fy = e.tfinger.y * ph;
            if (PGV.w && ren && pg_on()) { int ow, oh; SDL_GetRendererOutputSize(ren, &ow, &oh); PGV.on = 1; pixSize(&pw, &ph); u = unitPx(); PGV.on = 0; fx = e.tfinger.x * ow - PGV.x; fy = e.tfinger.y * oh - PGV.y; }   /* (0.10.0a) PageJaw 게임 칸 */
            double x = (fx - pw / 2.0) / u, y = (ph / 2.0 - fy) / u; int id = 2 + (int)(e.tfinger.fingerId & 0xffff);
            fingSet(id, x, y, e.type == SDL_FINGERDOWN ? 1 : e.type == SDL_FINGERUP ? 2 : 0);
            if (e.type == SDL_FINGERDOWN) { ptrDown(id, x, y); lkFX = e.tfinger.x; lkFY = e.tfinger.y; } else if (e.type == SDL_FINGERMOTION) { mx = x; my = y; ptrMove(id, x, y); }
            else { ptrUp(id, x, y); if (nLH && fabs(e.tfinger.x - lkFX) * pw + fabs(e.tfinger.y - lkFY) * ph < 12) linkClick(e.tfinger.x * pw, e.tfinger.y * ph); }
            break;
        }
        }
    }
    static double shotT0; if (RT_OPT.shot && !shotT0) shotT0 = rt_mono();
#ifndef JB_WASM
    extern volatile int RT_RUNACT;   /* (0.9.7a) run 이 모두 자거나 끝난 뒤 (시작 코드가 다 그린 화면) · 계속 도는 run 이 있으면 실제 3 초 뒤 */
    int shotReady = RT_OPT.shotAt > 50 || (__atomic_load_n(&RT_RUNACT, __ATOMIC_ACQUIRE) <= 0 && RT_FRAME >= 1) || rt_mono() - shotT0 > RT_OPT.shotAt + 3000;   /* 50 ms 이하 = 시작 화면 (Emulator 미리보기) 만 · 그 밖 (시험의 --shot-at 4000 등) 은 예전 그대로 */
#else
    int shotReady = 1;
#endif
#ifndef JB_WASM
    {   /* (0.10.1 · 개발용) JDH_SEQ=폴더:시작ms:장수 — 시작 시각부터 매 프레임 그 폴더에 f0000.png … (깜빡임 · 끊김 찾기) */
        static int sq = -1, sqN, sqI; static double sqT; static char sqD[512];
        if (sq < 0) { const char *e = getenv("JDH_SEQ"); sq = 0; if (e) { const char *c1 = strchr(e, ':'); if (c1 && (size_t)(c1 - e) < sizeof sqD) { memcpy(sqD, e, c1 - e); sqD[c1 - e] = 0; sqT = atof(c1 + 1); const char *c2 = strchr(c1 + 1, ':'); sqN = c2 ? atoi(c2 + 1) : 60; sq = 1; } } }
        if (sq && sqI < sqN && perf_now() >= sqT) { char fn[600]; snprintf(fn, sizeof fn, "%s/f%04d.png", sqD, sqI++); rd_shot(fn); if (sqI >= sqN) { fflush(stdout); _exit(0); } }
    }
#endif
    if (RT_OPT.shot && !shotDone && perf_now() >= RT_OPT.shotAt && shotReady) {
        shotDone = 1; rd_paint();
        if (!rd_shot(RT_OPT.shot)) fprintf(stderr, "화면을 저장하지 못했습니다\n");
        fflush(stdout); _exit(0);
    }
}
