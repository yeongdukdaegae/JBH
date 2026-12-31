#if defined(__linux__) || defined(_WIN32)
#include <malloc.h>
#endif
/* 화면 (SDL2) — 편집기 disUI 의 paint · textImg · texDraw · glowO 와 같은 모양으로 그림 · 입력 (키 · 마우스 · 터치)
 *   좌표: 화면 가운데 (0, 0) · 위쪽 + · 1 단위 = 화면의 논리 픽셀 (dis.setResol(n) 이면 짧은 쪽이 n 단위)
 */
#define _GNU_SOURCE
#include "../rt.h"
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
struct Img { const char *path; unsigned char *px; int w, h; int loaded, failed; SDL_Texture *tex, *sil, *up; const unsigned char *src; size_t srcLen; int owned; struct TLC *tlc; SDL_Texture *lod[4]; unsigned ver; int hot, raw; };   /* tlc = 타일맵 레이어 (픽셀은 조각마다 따로 · 아래) */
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
    unsigned char *d = own ? (unsigned char *)b : jb_alloc(len); if (!own) memcpy(d, b, len);
    stbtt_guard(d, len); int off = stbtt_GetFontOffsetForIndex(d, idx);
    if (off < 0 || !stbtt_InitFont(&f->info, d, off)) return 0;
    f->data = d; f->ok = 1; return 1;
}
static unsigned char *readFile(const char *p, size_t *len) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = jb_alloc(n + 1); *len = fread(b, 1, n, f); fclose(f); stbtt_guard(b, *len); return b;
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
#if defined(__linux__) && !defined(JB_WASM) && !defined(JB_CONSOLE)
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
#ifdef JB_CONSOLE
    { size_t n = 0; const unsigned char *b = jbp_font(&n); if (b && n && fontFromBytes(&defF, b, n, stbtt_GetNumberOfFonts(b) > 1 ? ttcPickKR(b) : 0, 0)) return; }   /* 콘솔에 든 글꼴 */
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
#if defined(__linux__) && !defined(JB_WASM) && !defined(JB_CONSOLE)
        if (i == nc - 2) {   /* 알려진 한글 글꼴이 없으면 DejaVu (한글 없음) 전에 fontconfig 가 고른 글꼴 — 한글 글자가 실제로 있을 때만 */
            char fp[1024]; int fi = 0;
            if (fcKorean(fp, sizeof fp, &fi)) { size_t len; unsigned char *b = readFile(fp, &len);
                if (b) { stbtt_fontinfo t; int off = stbtt_GetFontOffsetForIndex(b, fi);
                    if (off >= 0 && stbtt_InitFont(&t, b, off) && stbtt_FindGlyphIndex(&t, 0xAC00) && fontFromBytes(&defF, b, len, fi, 1)) return;
                    stbtt_guard(b, 0); free(b); } }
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
float *rd_text_mask(const char *text, double px, int *W, int *H);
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
        /* 밑줄만: 첫 글자가 \x1c 이면 주소 없음 (누를 수 없음) · 색 칸이 비면 글자 색 그대로 — 입력 줄의 조합 중 글자 등 */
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
    { unsigned v = 0; int k = 0; for (; k < 6; k++) { unsigned c = (unsigned char)x[k], d = c - '0'; if (d > 9) { d = (c | 32) - 'a'; if (d > 5) break; d += 10; } v = v << 4 | d; }   /* 여섯 자리 = 바로 (물은 꼭짓점마다 부름) */
      if (k == 3 && !x[3]) { *r = (v >> 8 & 15) * 17; *g = (v >> 4 & 15) * 17; *b = (v & 15) * 17; return; }
      if (k == 6) { *r = v >> 16 & 255; *g = v >> 8 & 255; *b = v & 255; return; } }
    if (strlen(x) == 3) { t[0] = t[1] = x[0]; t[2] = t[3] = x[1]; t[4] = t[5] = x[2]; t[6] = 0; } else snprintf(t, sizeof t, "%s", x);
    long n = strtol(t, NULL, 16); *r = n >> 16 & 255; *g = n >> 8 & 255; *b = n & 255;
}
/* 글자 가림 (mask) 을 만듦 — 크기는 편집기와 같은 W × H */
static const char *TM_AL;   /* textImgMake 한 번에만: 줄마다 정렬 ('l' 'c' 'r' · 0 = 가운데) */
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
        double cx = W / 2.0; if (TM_AL && i < 32 && (TM_AL[i] == 'l' || TM_AL[i] == 'r')) { double lw = lineMeasure(ls[i], px).width; cx = TM_AL[i] == 'l' ? W / 2.0 - hw + lw / 2 : W / 2.0 + hw - lw / 2; }
        drawLineMask(m, W, H, ls[i], px, cx, y0 + i * lh, lk ? &lk[i] : NULL);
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
    if (EMU_EMBED_HINT()) SDL_SetHint("SDL_MOUSE_FOCUS_CLICKTHROUGH", "1");   /* Emulator 탭에 끼운 창: 창을 활성화하는 첫 클릭도 게임 · 편집이 받음 (Windows SDL 은 기본으로 버림 → 우클릭 오버레이가 안 뜸) */
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) { fprintf(stderr, "화면을 열 수 없습니다: %s\n", SDL_GetError()); _exit(1); }
}
/* 창은 메인 스레드에서만 만들고 그림 (OpenGL 등은 스레드에 묶임) — rd_open 은 표시만 하고 다음 rd_poll 에서 만듦 */
static int GLON; int rd_gl_on(void) { return GLON; } static int glInit(void);   /* GLManager: 이 창의 3D 를 OpenGL 로 (glInit 이 성공했을 때만) */
static volatile int wantOpen;
int rd_open(void) { if (!opened) { opened = 1; wantOpen = 1; } return 1; }
#ifndef JB_WASM
int emu_embedded(void); int emu_display(void); int emu_placed(void);
#define EMU_EMBED() emu_embedded()
#define EMU(x) x
#else
#define EMU_EMBED() 0
#define EMU(x)
#endif
static volatile int FS_PEND;
static void reallyOpen(void) {
    wantOpen = 0; FS_PEND = 0;   /* 창을 만들기 전에 부른 setFullscreen 은 아래 창 깃발로 바로 들어감 — 남겨 두면 만든 직후 전체 화면을 한 번 더 걸어 (Windows) 창이 오락가락함 */
    sdlStart();
    Uint32 fl = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (RT_OPT.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) | (RT_OPT.hide || EMU_EMBED() ? SDL_WINDOW_HIDDEN : 0);   /* Emulator 탭에 끼울 창은 숨긴 채 만들어 끼운 뒤 보임 */
    const char *title = P.name && *P.name ? P.name : "Jawbreaker";
#ifndef JB_WASM
    if (P.gl && !getenv("JDH_NO_GL")) {   /* GLManager: OpenGL 창 (깊이 24 비트) — 3.3 이 안 되면 창 · 그리기를 지우고 원래대로 (오래된 PC 가 느린 GL 1.1 로 2D 까지 그리지 않게) */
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
    if (P.gl && !GLON) GLON = glInit();   /* HTML · APK: glm.setGL = WebGL2 로 3D (깊이 버퍼 · 밉맵) · WebGL2 가 없으면 원래 그리기 */
#endif
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
#ifndef JB_WASM
    emu_window(win);
#endif
    everOpened = 1;
}
int rd_is_open(void) { return opened; }
static double RD_REFMS;   /* 모니터 한 주기 (ms) · rd_fast_vsync 가 잼 */
double rd_refresh_ms(void) { return rd_fast_vsync() ? RD_REFMS : 0; }   /* vsync 켠 빠른 모니터면 그 주기 — run.c 가 프레임 간격을 맞춤 */
int rd_fast_vsync(void) {   /* 진짜 화면 + vsync 켬 + 90 Hz 이상 — 프레임 사이 쉼을 다음 프레임 차례까지로 줄여도 되는 때 (run.c) · 헤드리스 (dummy) · vsync 끔은 0 */
#ifndef JB_WASM
    static int cache = -1, chk; if (!opened || !ren || !RD_VSYNC) return 0;
    if (cache < 0 || (chk++ % 240) == 0) { const char *dv = SDL_GetCurrentVideoDriver(); SDL_DisplayMode dm; cache = dv && strcmp(dv, "dummy") && strcmp(dv, "offscreen") && win && SDL_GetWindowDisplayMode(win, &dm) == 0 && dm.refresh_rate >= 90; if (cache) RD_REFMS = 1000.0 / dm.refresh_rate; }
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
static struct { int on, x, y, w, h; } PGV;
static int pgCvOn(void) { int a, b; return pg_canvas(&a, &b); }   /* (0.10.0a PageJaw) 게임 화면 칸: 그리는 동안 · 마우스 셈은 화면 크기 = 칸 크기 · x y = 창 안 자리 (픽셀) */
static int AAOV[2];   /* oje.setAntiAliasing: 2 배 판에 그리는 동안 화면 크기는 원래대로 */
static struct { int on, w, h; } PIPV;   /* can.setPIPScene: 장면 칸에 그리는 동안 · 칸 장면의 명령이 도는 동안 화면 크기 = 칸 크기 */
/* 창이 열리기 전에도 displayX · Y 가 열린 뒤와 같게: 시작할 때 모니터 크기 · 배율을 재 둠 (rd_prep · 주 스레드)
 *   REF = Emulator 탭 (JDH_RUN_REF): 화면 단위를 그 모니터의 전체화면과 같게 두고 그림만 탭 크기로 줄임 → 탭 · 전체화면에서 똑같이 보임 */
static struct { int ok, w, h; double s; } MON; static struct { int on, w, h; } REF;
#ifndef JB_WASM
void rd_prep(void) {
    const char *r = getenv("JDH_RUN_REF"); int a = 0, b = 0, px = 0;
    if (r && sscanf(r, "%dx%d", &a, &b) == 2) px = 1; else if (!r || sscanf(r, "%d:%d", &a, &b) != 2) a = b = 0;
    SDL_SetMainReady(); if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) return;   /* 화면이 없는 곳: 창을 열 때 오류로 알려 줌 */
    int d = emu_display(), n = SDL_GetNumVideoDisplays(); if (d < 0 || d >= n) d = 0;
    SDL_Rect q; if (SDL_GetDisplayBounds(d, &q) == 0 && q.w > 0 && q.h > 0) { float f = 0; MON.ok = 1; MON.w = q.w; MON.h = q.h; MON.s = SDL_GetDisplayDPI(d, &f, NULL, NULL) == 0 && f > 24 ? f / 96.0 : 1; }
    if (a < 1 || b < 1 || (!px && !MON.ok)) return;
    REF.on = 1; REF.w = a; REF.h = b;
    if (!px) { REF.w = MON.w; REF.h = MON.h; if ((long long)MON.w * b > (long long)MON.h * a) REF.w = (int)((double)MON.h * a / b + 0.5); else REF.h = (int)((double)MON.w * b / a + 0.5); }
}
static int refWait(void) { return REF.on && (!ren || (EMU_EMBED() && !emu_placed())); }   /* 아직 탭에 놓이지 않음 */
#else
static int refWait(void) { return 0; }
#endif
static void winPix(int *w, int *h) {
    if (refWait()) { *w = REF.w; *h = REF.h; return; }
#ifndef JB_WASM
    if (!ren && RT_OPT.fullscreen && MON.ok) { *w = MON.w; *h = MON.h; return; }
    if (!ren) { *w = RT_OPT.winW; *h = RT_OPT.winH; return; }
#endif
    SDL_GetRendererOutputSize(ren, w, h);
}
static void pixSize(int *w, int *h) { if (AAOV[0]) { *w = AAOV[0]; *h = AAOV[1]; return; } if (PIPV.on) { *w = PIPV.w; *h = PIPV.h; return; } if (PGV.on || (PGV.w && pgCvOn())) { *w = PGV.w; *h = PGV.h; return; } winPix(w, h); }
/* 화면 단위: 기본 = 화면의 논리 픽셀 (모니터 배율 반영 — 웹의 CSS px 와 같은 크기) · dis.setResol(n) = 짧은 쪽이 n 단위 (그 전에는 늘 720) */
static int resol;
void rd_set_resol(int n) { resol = n; }
int rd_get_resol(void) { return resol; }
static double dpiScale(void) {
    if (!win && MON.ok) return MON.s;
    static double s = 0; static Uint32 at = 0; static int key[6]; Uint32 now = SDL_GetTicks();
    int k[6] = {0, 0, 0, 0, 0, 0}; k[5] = (win ? 1 : 0) | (ren ? 2 : 0);   /* 창 · 그리기 크기 · 모니터가 바뀌면 바로 다시 잼 — 예전: 창이 열리기 전 · Emulator 탭에 끼우기 전에 잰 값을 1초 동안 써서 오브젝트 크기가 1초 뒤 갑자기 바뀜 */
    if (win) { k[0] = SDL_GetWindowDisplayIndex(win); SDL_GetWindowSize(win, &k[1], &k[2]); }
    if (ren) SDL_GetRendererOutputSize(ren, &k[3], &k[4]);
    if (s > 0 && now - at < 1000 && !memcmp(k, key, sizeof k)) return s;   /* 그 밖에는 1초마다 다시 잼 (배율 설정을 바꿀 때) */
    memcpy(key, k, sizeof k); at = now; s = 1; float d = 0;
    if (win && SDL_GetDisplayDPI(SDL_GetWindowDisplayIndex(win), &d, NULL, NULL) == 0 && d > 24) s = d / 96.0;
#ifdef JB_WASM
    int have = 1;   /* 웹: 캔버스는 처음부터 있음 */
#else
    int have = ren && win;
#endif
    { int ow, oh, lw, lh; if (have) { SDL_GetRendererOutputSize(ren, &ow, &oh); SDL_GetWindowSize(win, &lw, &lh); if (lw > 0 && ow > lw) s = (double)ow / lw; } }   /* 창 크기와 그리는 크기가 다르면 (고해상도 창) 그 비율 */
    return s;
}
static double unitPx(void) { int w, h; pixSize(&w, &h); double m = w < h ? w : h; if (resol > 0) return m > 0 ? m / resol : 1;
    double s = dpiScale(); if (!REF.on || PGV.on || PGV.w) return s;
    int ow, oh; winPix(&ow, &oh); double k = fmin((double)ow / REF.w, (double)oh / REF.h); return k > 0 ? s * k : s; }
void rd_size(double *w, double *h) {
    if (opened) { int pw, ph; pixSize(&pw, &ph); double u = unitPx(); lastSize[0] = floor(pw / u + 0.5); lastSize[1] = floor(ph / u + 0.5);
        if (REF.on && resol <= 0 && !PIPV.on && !PGV.w) { double s = dpiScale(), rw = floor(REF.w / s + 0.5), rh = floor(REF.h / s + 0.5); if (fabs(lastSize[0] - rw) <= 4 && fabs(lastSize[1] - rh) <= 4) { lastSize[0] = rw; lastSize[1] = rh; } } }   /* 탭 크기의 반올림 차이로 흔들리지 않게 */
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
/* 투명한 칸의 색을 옆의 보이는 칸 색으로 채움 (알파는 그대로) — 선형 필터 · 밉맵에서 잎 · 풀 테두리에 흰 · 검은 테가 끼지 않게 */
static unsigned char *rgbBleed(const unsigned char *src, int w, int h) {
    size_t n = (size_t)w * h; int any = 0; for (size_t i = 0; i < n && !any; i++) any = src[i * 4 + 3] < 255;
    if (!any) return NULL;
    unsigned char *p = jb_alloc(n * 4), *m = jb_alloc(n), *m2 = jb_alloc(n); memcpy(p, src, n * 4);
    double av[3] = {0, 0, 0}, aw = 0;
    for (size_t i = 0; i < n; i++) { m[i] = src[i * 4 + 3] > 8; if (m[i]) { double a = src[i * 4 + 3]; for (int c = 0; c < 3; c++) av[c] += src[i * 4 + c] * a; aw += a; } }
    /* 첫 바퀴만 그림 전체를 훑고 · 그 뒤는 방금 채운 칸의 이웃만 (m2 = 이미 후보에 넣음) — 채운 색은 전체를 훑을 때와 같음 */
    int *F = jb_alloc(sizeof(int) * n), *F2 = jb_alloc(sizeof(int) * n), nf = 0; memset(m2, 0, n);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { size_t i = (size_t)y * w + x; if (m[i]) continue; int hit = 0;
        for (int yy = y > 0 ? y - 1 : 0; yy <= y + 1 && yy < h && !hit; yy++) for (int xx = x > 0 ? x - 1 : 0; xx <= x + 1 && xx < w; xx++) if (m[(size_t)yy * w + xx]) { hit = 1; break; }
        if (hit) { F[nf++] = (int)i; m2[i] = 1; } }
    for (int it = 0; it < 16 && nf; it++) {
        for (int q = 0; q < nf; q++) { int i = F[q], x = i % w, y = i / w, s3[3] = {0, 0, 0}, k = 0;
            for (int yy = y > 0 ? y - 1 : 0; yy <= y + 1 && yy < h; yy++) for (int xx = x > 0 ? x - 1 : 0; xx <= x + 1 && xx < w; xx++) { size_t t = (size_t)yy * w + xx; if (!m[t]) continue; for (int c = 0; c < 3; c++) s3[c] += p[t * 4 + c]; k++; }
            if (k) for (int c = 0; c < 3; c++) p[(size_t)i * 4 + c] = (unsigned char)(s3[c] / k); }
        for (int q = 0; q < nf; q++) m[F[q]] = 1;
        int nn = 0; for (int q = 0; q < nf; q++) { int i = F[q], x = i % w, y = i / w; for (int yy = y > 0 ? y - 1 : 0; yy <= y + 1 && yy < h; yy++) for (int xx = x > 0 ? x - 1 : 0; xx <= x + 1 && xx < w; xx++) { size_t t = (size_t)yy * w + xx; if (!m[t] && !m2[t]) { m2[t] = 1; F2[nn++] = (int)t; } } }
        int *t = F; F = F2; F2 = t; nf = nn;
    }
    free(F); free(F2);
    for (size_t i = 0; i < n; i++) if (!m[i]) for (int c = 0; c < 3; c++) p[i * 4 + c] = (unsigned char)(aw > 0 ? av[c] / aw : 128);
    free(m); free(m2); return p;
}
#ifndef JB_WASM
/* 소프트웨어 깊이 버퍼: 3D 삼각형을 CPU 로 칠하려면 텍스쳐 픽셀이 필요 — SDL 텍스쳐는 GPU 에만 있으므로 올릴 때 사본을 둠 (GLManager 가 켜져 있으면 두지 않음) */
#define DBMIPS 10
typedef struct { SDL_Texture *t; int w, h; uint32_t *px; signed char opq; unsigned char use, nm; unsigned upd; uint32_t *mip; } DbMir;   /* mip = 반씩 줄인 그림들 (이어 붙임 · nm 개 · 불투명한 큰 그림만 · dbMips) · upd = 바뀐 프레임 */
static unsigned DBFR;   /* opq = 모든 화소가 불투명한지 (0 모름 · 1 불투명 · -1 비침) */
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
            DbMir *m = dbSlot(t); m->opq = 0; free(m->mip); m->mip = NULL; m->nm = 0; m->upd = DBFR;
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
        free(m->px); free(m->mip); unsigned h = (unsigned)(m - DBM); DBM[h].t = NULL; DBM[h].px = NULL; DBM[h].mip = NULL; DBM[h].nm = 0; DBMn--;
        for (unsigned j = (h + 1) & (DBMcap - 1); DBM[j].t; j = (j + 1) & (DBMcap - 1)) { DbMir e = DBM[j]; DBM[j].t = NULL; DBM[j].px = NULL; DBM[j].mip = NULL; DBM[j].nm = 0; DBMn--; DbMir *d = dbSlot(e.t); *d = e; }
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
    { unsigned char *bl = im->raw ? NULL : rgbBleed(im->px, im->w, im->h); SDL_UpdateTexture(im->tex, NULL, bl ? bl : im->px, im->w * 4); free(bl); }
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
    if (k <= 1 || im->hot) { SDL_Texture *t = imgTex(im); if (t) SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); return t; }
    int W = im->w * k, H = im->h * k; uint32_t *p = jb_alloc((size_t)W * H * 4); unsigned char *bl = rgbBleed(im->px, im->w, im->h); const uint32_t *s0 = (const uint32_t *)(bl ? bl : im->px);
    for (int y = 0; y < im->h; y++) { const uint32_t *row = s0 + (size_t)y * im->w; uint32_t *d = p + (size_t)y * k * W, *e = d; for (int x = 0; x < im->w; x++) { uint32_t c = row[x]; for (int q = 0; q < k; q++) *e++ = c; } for (int q = 1; q < k; q++) memcpy(d + (size_t)q * W, d, (size_t)W * 4); }
    im->up = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, W, H);
    if (im->up) { SDL_UpdateTexture(im->up, NULL, p, W * 4); SDL_SetTextureBlendMode(im->up, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(im->up, SDL_ScaleModeLinear); }
    free(p); free(bl); return im->up;
}
/* oje.setExRender: 멀리 있는 면의 흐린 텍스쳐 — 단계 L (1 ~ 4) = 가로세로 1/2^L 로 평균내어 줄인 뒤 쌍선형으로 다시 키운 그림 (뭉개짐)
 *   작은 그림을 그대로 쓰면 렌더러에 따라 (선형 필터를 안 쓰는 소프트웨어 렌더러 등) 줄무늬가 생기므로 늘 보통 크기 (긴 변 ≤ 512) 로 만듦 */
static SDL_Texture *pxTexLod(const unsigned char *src, int iw, int ih, int L);
/* tra.setPoliageMipmap: 그림 im 의 밉맵 단계 lv 부터 사용자 그림 u 를 씀 (GL = 그 단계 이하를 u 로 채움 · 기본 그리기 = 흐린 단계 대신 u) */
typedef struct { Img *im, *u; int lv; } UMip; static UMip UMP[64]; static int nUMP, IMP_DIRTY;
static SDL_Texture *imgTexLod(Img *im, int L);
static const UMip *umipOf(const Img *im) { for (int i = 0; i < nUMP; i++) if (UMP[i].im == im) return &UMP[i]; return NULL; }
void rd_user_mip(void *img, int lv, void *user) {
    Img *im = img, *u = user; if (!im || !u || lv < 1) return; int i = 0; while (i < nUMP && UMP[i].im != im) i++;
    if (i == nUMP) { if (nUMP >= 64) return; nUMP++; } UMP[i].im = im; UMP[i].u = u; UMP[i].lv = lv;
    IMP_DIRTY = 1; if (im->tex) MIP_DIRTY(im->tex); if (im->up) MIP_DIRTY(im->up);   /* GL 밉맵 다시 */
    for (int L = lv; L <= 4; L++) if (im->lod[L - 1]) { SDL_DestroyTexture(im->lod[L - 1]); im->lod[L - 1] = NULL; }
}
static SDL_Texture *imgTexLod(Img *im, int L) {
    { const UMip *q = nUMP ? umipOf(im) : NULL; if (q && L >= q->lv && q->u != im) return imgTexLod(q->u, L - q->lv); }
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
#include "r01c_coladj.c"   /* 오브젝트의 색조 · 채도 · 명도 */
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
/* 다각형의 텍스쳐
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
    double cx = px, cy = py;   /* 그림 가운데 = 기준점 (setObjNudge) 을 넣은 오브젝트의 가운데 · 단색과 같음 */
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
typedef struct { TextImg ti, tov; struct { SDL_Texture *t; char *key; double w, h, ox, oy; } glow; Img rot; struct { Img *src; unsigned ver; double x1, y1, x2, y2, ang; } rk; } RC;
static RC *rcOf(Obj *o) { if (!o->rc) o->rc = jb_calloc(sizeof(RC)); return o->rc; }
static Img *rotImg(Obj *o, Img *im);
/* gfx.c 의 gfx_reap 이 죽은 오브젝트를 놓을 때: 그리기 캐시 (글자 그림 · 빛 번짐 · 돌린 텍스쳐) 를 놓음 */
static void tiFree(TextImg *T) { if (T->tex) SDL_DestroyTexture(T->tex); free(T->key); for (int i = 0; i < T->nlk; i++) free(T->lk[i].url); free(T->lk); memset(T, 0, sizeof *T); }
void rd_obj_gone(Obj *o) {
    RC *rc = o->rc; if (!rc) return;
    tiFree(&rc->ti); tiFree(&rc->tov); if (o->tbl) rd_tbl_free(o->tbl);
    if (rc->glow.t) SDL_DestroyTexture(rc->glow.t); free(rc->glow.key);
    Img *R = &rc->rot; if (R->tex) SDL_DestroyTexture(R->tex); if (R->sil) SDL_DestroyTexture(R->sil); if (R->up) SDL_DestroyTexture(R->up); imgLodFree(R); free(R->px);
    free(rc); o->rc = NULL;
}
#define TXC_N 96
static struct { char *key; SDL_Texture *tex; int W, H; double w, h; } TXC[TXC_N]; static int nTXC;   /* 글자 그림 모음 (오래된 것부터 놓음) */
static void tcPut(char *key, SDL_Texture *t, int W, int H, double w, double h) {
    if (nTXC == TXC_N) { SDL_DestroyTexture(TXC[0].tex); free(TXC[0].key); memmove(TXC, TXC + 1, sizeof(TXC[0]) * (TXC_N - 1)); nTXC--; }
    TXC[nTXC].key = key; TXC[nTXC].tex = t; TXC[nTXC].W = W; TXC[nTXC].H = H; TXC[nTXC].w = w; TXC[nTXC].h = h; nTXC++;
}
float *rd_text_mask(const char *text, double px, int *W, int *H) {   /* 3D 글자 (oje.setText [x, y, z]) 의 모양 — 글자 가림 (0 ~ 1 · 아래로 y) */
    float *om = NULL; double bw, bh; float *m = textMask(text, px, 0, 1, W, H, &om, &bw, &bh, NULL, NULL, NULL); free(om); return m;
}
static void textImgMake(TextImg *T, const char *text, double sz, const char *color, int outline, double s, int mono) {   /* mono: 오버레이 (링크 색 없이 한 색) */
    const char *al = TM_AL && *TM_AL ? TM_AL : NULL; char als[34] = ""; if (al) { size_t na = strlen(al); for (size_t i = 0; i < 32; i++) als[i] = i < na ? al[i] : '.'; als[32] = 0; } TM_AL = NULL;
    char *key = jb_fmt("%s\x01%.6g\x01%s\x01%d\x01%s\x01%.6g\x01%s", text, sz, color, outline, userKey, s, als);
    if (T->tex && T->key && !strcmp(T->key, key)) { free(key); return; }
    if (T->tex && T->key && !T->nlk) tcPut(T->key, T->tex, T->W, T->H, T->w, T->h), T->key = NULL;   /* 바뀌기 전 글자 그림은 버리지 않고 모아 둠 */
    else if (T->tex) SDL_DestroyTexture(T->tex);
    T->tex = NULL;
    free(T->key); T->key = key;
    {   /* 전에 그린 같은 글자 (FPS 숫자 · 구간 이름처럼 되풀이되는 것) 는 다시 그리지 않음 — 165 Hz 에서 글자를 바꾼 프레임이 늦어지던 것 */
        for (int i = 0; i < nTXC; i++) if (!strcmp(TXC[i].key, key)) { for (int k = 0; k < T->nlk; k++) free(T->lk[k].url); free(T->lk); T->lk = NULL; T->nlk = 0;
            T->tex = TXC[i].tex; T->W = TXC[i].W; T->H = TXC[i].H; T->w = TXC[i].w; T->h = TXC[i].h; free(TXC[i].key); TXC[i] = TXC[--nTXC]; return; }
    }
    int W, H; float *om = NULL; double bw, bh;
    for (int i = 0; i < T->nlk; i++) free(T->lk[i].url); free(T->lk); T->lk = NULL; T->nlk = 0;
    unsigned *cb = NULL;
    TM_AL = al ? als : NULL; float *m = textMask(text, sz, outline, s, &W, &H, &om, &bw, &bh, mono ? NULL : &cb, mono ? NULL : &T->lk, &T->nlk); TM_AL = NULL;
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
    for (int k = 0; k < 2; k++) drawTexQuad(rc->glow.t, px, py, rc->glow.w, rc->glow.h, 0, (Uint8)fmax(0, fmin(255, al * 255 + 0.5)));
}
/* 화면 밖 · 2배 범위 안의 오브젝트: 그리기에 쓸 것만 미리 만들어 둠 (글자 그림 · 텍스쳐 · 돌린 텍스쳐) */
static void drawPrep(Obj *o, double sc) {
    if (o->kind == OK_TEXT) {
        if (!o->text || !*o->text) return;
        RC *rc = rcOf(o); TM_AL = o->lal; textImgMake(&rc->ti, o->text, fabs(o->size), ocol(o), o->outline, sc, 0);
        if (o->hasOv && o->ovA > 0) { TM_AL = o->lal; textImgMake(&rc->tov, o->text, fabs(o->size), o->ovColor, o->outline, sc, 1); }
        return;
    }
    if (o->hasTex && o->tex.ref && !o->tex.ref->tlc) {
        Img *im = adjImg(o, o->tex.ref);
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
        Img *im = adjImg(o, o->tex.ref); TexUse keep = o->tex;
        if (o->texRot != 0 && imgLoad(im)) { Img *R = rotImg(o, im); if (R) { im = R; o->tex.x1 = 0; o->tex.y1 = 0; o->tex.x2 = R->w; o->tex.y2 = R->h; } }
        SDL_Texture *t = imgTex(im);
        if (t) {
            softDraw2(o, px, py, px, py, sw, sh, rot, t, im, col(tcol(o), al));
            if (ov) { SDL_Texture *s2 = imgSil(im); if (s2) softDraw2(o, px, py, px, py, sw, sh, rot, s2, im, col(o->ovColor, oa)); }
        }
        o->tex = keep; return;
    }
    softDraw2(o, px, py, px, py, sw, sh, rot, NULL, NULL, col(ocol(o), al));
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
/* ---------- Canvas 입력칸 (can.setInputBox) — 글 · 커서 · 선택 · 조합 중 밑줄 · 안내 글 (칸 안으로 잘라 그림) ---------- */
double rd_text_w(const char *s, int n, double size) {   /* 앞 n 바이트의 폭 (세계 단위 · 글자 크기 size) */
    if (n <= 0 || !s || !*s) return 0;
    char sb[256]; char *b = n < (int)sizeof sb ? sb : jb_alloc((size_t)n + 1); memcpy(b, s, n); b[n] = 0;
    FK fk = fontK(); double w = lineMeasure(b, size / fk.k).width; if (b != sb) free(b); return w;
}
typedef struct { int s, e; } InLn;
typedef struct { double sz, pad, L, R, T, B, lh, px, py; } InGeo;
static void inbGeo(const Obj *o, const InBox *b, InGeo *g) {
    double sw = fabs(o->scale[0]), sh = fabs(o->scale[1]);
    g->px = o->pos[0]; g->py = o->pos[1];
    g->sz = b->size > 0 ? b->size : b->mode == 3 ? fmin(sh * 0.5, 24) : sh * 0.5;
    g->pad = g->sz * 0.35; g->L = g->px - sw / 2 + g->pad; g->R = g->px + sw / 2 - g->pad; if (g->R < g->L) g->R = g->L;
    g->T = g->py + sh / 2 - g->pad * 0.5; g->B = g->py - sh / 2 + g->pad * 0.5; g->lh = g->sz * 1.2;
}
/* 보이는 글 — 비밀번호는 ● · 조합 중 글자는 커서 자리에 끼움 · 자리는 그 글의 바이트 */
static char *inbDisp(const InBox *b, int comp, int *cur, int *a0, int *a1, int *c0, int *c1) {
    const char *t = b->t; int L = (int)strlen(t), cu = b->cur, s0 = b->anc < b->cur ? b->anc : b->cur, s1 = b->anc < b->cur ? b->cur : b->anc;
    char *base; int bc, b0, b1;
    if (b->mode == 2) {
        int n = 0; for (int i = 0; i < L; i++) if (((unsigned char)t[i] & 0xC0) != 0x80) n++;
        base = jb_alloc((size_t)n * 3 + 1); for (int i = 0; i < n; i++) memcpy(base + i * 3, "\xE2\x97\x8F", 3); base[n * 3] = 0;
        #define CN(x) ({ int k_ = 0; for (int i_ = 0; i_ < (x); i_++) if (((unsigned char)t[i_] & 0xC0) != 0x80) k_++; k_ * 3; })
        bc = CN(cu); b0 = CN(s0); b1 = CN(s1);
        #undef CN
    } else { base = jb_strdup(t); bc = cu; b0 = s0; b1 = s1; }
    const char *cp = comp && b->comp ? b->comp : ""; int cl = (int)strlen(cp);
    if (!cl) { *cur = bc; *a0 = b0; *a1 = b1; *c0 = *c1 = bc; return base; }
    int bl = (int)strlen(base); char *o = jb_alloc((size_t)bl + cl + 1); memcpy(o, base, bc); memcpy(o + bc, cp, cl); memcpy(o + bc + cl, base + bc, bl - bc + 1); free(base);
    *c0 = bc; *c1 = bc + cl; *cur = bc + cl; *a0 = *a1 = *cur; return o;
}
static int inbLines(const char *s, double wi, double sz, InLn **out) {   /* multi: \n 과 칸 폭으로 나눈 줄 */
    int cap = 8, n = 0; InLn *v = jb_alloc(sizeof(InLn) * cap); int ls = 0, i = 0;
    for (;;) {
        if (!s[i] || s[i] == '\n') { if (n == cap) v = jb_realloc(v, sizeof(InLn) * (cap *= 2)); v[n].s = ls; v[n].e = i; n++; if (!s[i]) break; i++; ls = i; continue; }
        int j = i + 1; while (s[j] && ((unsigned char)s[j] & 0xC0) == 0x80) j++;
        if (j - ls > 0 && i > ls && rd_text_w(s + ls, j - ls, sz) > wi) { if (n == cap) v = jb_realloc(v, sizeof(InLn) * (cap *= 2)); v[n].s = ls; v[n].e = i; n++; ls = i; }
        i = j;
    }
    *out = v; return n;
}
static int inbLineOf(const InLn *v, int n, int p) { int k = 0; for (int i = 0; i < n; i++) if (v[i].s <= p) k = i; return k; }
static int inbNear(const char *s, int a, int e, double x, double sz) {   /* 줄 [a, e) 에서 x 에 가장 가까운 글자 경계 */
    int best = a; double bd = fabs(x);
    for (int i = a; i < e;) { int j = i + 1; while (j < e && ((unsigned char)s[j] & 0xC0) == 0x80) j++; double w = rd_text_w(s + a, j - a, sz); if (fabs(w - x) < bd) { bd = fabs(w - x); best = j; } i = j; }
    return best;
}
static int inbToT(const InBox *b, int d) {   /* 보이는 글 자리 → 실제 글 바이트 (비밀번호만 다름) */
    if (b->mode != 2) return d;
    int k = d / 3, i = 0; const char *t = b->t; while (t[i] && k > 0) { i++; while (t[i] && ((unsigned char)t[i] & 0xC0) == 0x80) i++; k--; } return i;
}
int rd_inb_hit(InBox *b, double ux, double uy) {
    InGeo g; inbGeo(b->o, b, &g); int cu, a0, a1, c0, c1; char *s = inbDisp(b, 0, &cu, &a0, &a1, &c0, &c1); int r;
    if (b->mode == 3) {
        InLn *v; int n = inbLines(s, g.R - g.L, g.sz, &v);
        int k = (int)floor((g.T - uy + b->sy) / g.lh); if (k < 0) k = 0; if (k >= n) k = n - 1;
        r = inbNear(s, v[k].s, v[k].e, ux - g.L, g.sz); free(v);
    } else r = inbNear(s, 0, (int)strlen(s), ux - g.L + b->sx, g.sz);
    free(s); return inbToT(b, r);
}
int rd_inb_vmove(InBox *b, int dir) {
    InGeo g; inbGeo(b->o, b, &g); InLn *v; int n = inbLines(b->t, g.R - g.L, g.sz, &v);
    int k = inbLineOf(v, n, b->cur), r;
    if (k + dir < 0) r = 0; else if (k + dir >= n) r = (int)strlen(b->t);
    else { double x = rd_text_w(b->t + v[k].s, b->cur - v[k].s, g.sz); r = inbNear(b->t, v[k + dir].s, v[k + dir].e, x, g.sz); }
    free(v); return r;
}
/* 글자 그림을 칸 [x0, x1] × [y0, y1] 안만 (돌리지 않은 칸) */
static void drawTexCrop(SDL_Texture *t, double cx, double cy, double w, double h, double x0, double y0, double x1, double y1, Uint8 a) {
    double qx0 = cx - w / 2, qx1 = cx + w / 2, qy0 = cy - h / 2, qy1 = cy + h / 2;
    double X0 = fmax(qx0, x0), X1 = fmin(qx1, x1), Y0 = fmax(qy0, y0), Y1 = fmin(qy1, y1); if (X1 <= X0 || Y1 <= Y0 || w <= 0 || h <= 0) return;
    double u0 = (X0 - qx0) / w, u1 = (X1 - qx0) / w, v0 = (qy1 - Y1) / h, v1 = (qy1 - Y0) / h;
    SDL_Vertex v[4]; int idx[6] = {0, 1, 2, 0, 2, 3};
    double P[4][4] = {{X0, Y1, u0, v0}, {X1, Y1, u1, v0}, {X1, Y0, u1, v1}, {X0, Y0, u0, v1}};
    for (int i = 0; i < 4; i++) { w2s(P[i][0], P[i][1], &v[i].position.x, &v[i].position.y); v[i].tex_coord.x = (float)P[i][2]; v[i].tex_coord.y = (float)P[i][3]; }
    SDL_Color m = {255, 255, 255, a}; geomTex(t, v, 4, idx, 6, m);
}
/* 슬라이더: 둥근 막대 (옅게) · 채워진 몫 · 둥근 손잡이 */
static void sldBar(double px, double py, double a, double b, double r, int hz, double rot, SDL_Color c) {   /* 막대 방향의 a ~ b · 반지름 r · 양 끝이 둥긂 — 한 번에 그려 겹친 곳이 진해지지 않음 */
    double p[34][2]; for (int i = 0; i < 34; i++) { double t = i < 17 ? M_PI / 2 + M_PI * i / 16 : -M_PI / 2 + M_PI * (i - 17) / 16, u = (i < 17 ? a : b) + r * cos(t), v = r * sin(t), x = px + (hz ? u : -v), y = py + (hz ? v : u); if (rot) rotPt(px, py, rot, x, y, &x, &y); p[i][0] = x; p[i][1] = y; }
    fillPoly((const double (*)[2])p, 34, c);
}
static void sldDraw(Obj *o, double px, double py, double sw, double sh, double rot, SDL_Color c) {
    const Sld *s = o->sld; int hz = sw >= sh; double R = (hz ? sh : sw) / 2, L = (hz ? sw : sh) / 2 - R, t = (s->v - s->lo) / (s->hi - s->lo), k = -L + 2 * L * t, r = R * 0.36, x = px + (hz ? k : 0), y = py + (hz ? 0 : k); if (rot) rotPt(px, py, rot, x, y, &x, &y);
    SDL_Color b = c, e = c; b.a = (Uint8)(c.a * 0.28); sldBar(px, py, -L, L, r, hz, rot, b); if (t > 0) sldBar(px, py, -L, k, r, hz, rot, c);
    fillEllipse(x, y, R * 2, R * 2, 0, c); e.r = (Uint8)(c.r + (255 - c.r) * 0.75); e.g = (Uint8)(c.g + (255 - c.g) * 0.75); e.b = (Uint8)(c.b + (255 - c.b) * 0.75); double q = s->ptr ? 1.1 : 1.45; fillEllipse(x, y, R * q, R * q, 0, e);
}
static void inbDraw(Obj *o, double al, double sc) {
    InBox *b = o->inb; InGeo g; inbGeo(o, b, &g); RC *rc = rcOf(o);
    InBox *F = gfx_inb_focus(); int foc = F == b;
    const char *tc = b->hasCol ? b->tcol : NULL; char ac[8];
    if (!tc) { int r, gg, bb; hexRGB(ocol(o), &r, &gg, &bb); double lum = (0.299 * r + 0.587 * gg + 0.114 * bb) / 255; strcpy(ac, lum > 0.55 ? "#1b1b1b" : "#ffffff"); tc = ac; }
    double cx0 = g.px - fabs(o->scale[0]) / 2 + g.pad * 0.25, cx1 = g.px + fabs(o->scale[0]) / 2 - g.pad * 0.25, cy0 = g.py - fabs(o->scale[1]) / 2, cy1 = g.py + fabs(o->scale[1]) / 2;
    double inset = (b->outline ? fmax(2, g.sz / 8) : 0) + 2 / sc;   /* 글자 그림 왼쪽 여백 (textMask 의 ol + 2 px) */
    int cu, a0, a1, c0, c1; char *s = inbDisp(b, 1, &cu, &a0, &a1, &c0, &c1); int len = (int)strlen(s);
    SDL_Color selC = {58, 123, 213, (Uint8)(al * 110)}, txC = col(tc, al);
    double caretX = 0, caretY = g.py; double wi = g.R - g.L;
    if (!len && !foc && b->ph && *b->ph) {   /* 안내 글 (비었고 고르지 않았을 때) */
        TM_AL = "l"; textImgMake(&rc->ti, b->ph, g.sz, tc, 0, sc, 1);
        if (rc->ti.tex) { double ty = b->mode == 3 ? g.T - g.lh / 2 : g.py; drawTexCrop(rc->ti.tex, g.L - inset + rc->ti.w / 2, ty, rc->ti.w, rc->ti.h, cx0, cy0, cx1, cy1, (Uint8)(al * 255 * 0.45)); }
        free(s); return;
    }
    if (b->mode != 3) {
        double cw = rd_text_w(s, cu, g.sz), tw = rd_text_w(s, len, g.sz);
        if (cw - b->sx > wi) b->sx = cw - wi; if (cw - b->sx < 0) b->sx = cw; if (tw <= wi) b->sx = 0; else if (tw - b->sx < wi) b->sx = tw - wi; if (b->sx < 0) b->sx = 0;
        if (foc && a1 > a0) { double x0 = g.L + rd_text_w(s, a0, g.sz) - b->sx, x1 = g.L + rd_text_w(s, a1, g.sz) - b->sx; x0 = fmax(x0, cx0); x1 = fmin(x1, cx1); if (x1 > x0) fillRectW((x0 + x1) / 2, g.py, x1 - x0, g.sz * 1.2, 0, selC); }
        if (len) { TM_AL = "l"; textImgMake(&rc->ti, s, g.sz, tc, b->outline, sc, 0);
            if (rc->ti.tex) drawTexCrop(rc->ti.tex, g.L - b->sx - inset + rc->ti.w / 2, g.py, rc->ti.w, rc->ti.h, cx0, cy0, cx1, cy1, (Uint8)(al * 255 + 0.5)); }
        if (c1 > c0) { double x0 = fmax(cx0, g.L + rd_text_w(s, c0, g.sz) - b->sx), x1 = fmin(cx1, g.L + rd_text_w(s, c1, g.sz) - b->sx); if (x1 > x0) fillRectW((x0 + x1) / 2, g.py - g.sz * 0.58, x1 - x0, fmax(1.5 / sc, g.sz * 0.05), 0, txC); }
        caretX = g.L + cw - b->sx;
    } else {
        InLn *v; int n = inbLines(s, wi, g.sz, &v); int ck = inbLineOf(v, n, cu); double H = g.T - g.B;
        if (ck * g.lh - b->sy < 0) b->sy = ck * g.lh; if ((ck + 1) * g.lh - b->sy > H) b->sy = (ck + 1) * g.lh - H;
        if (n * g.lh <= H) b->sy = 0; else if (b->sy > n * g.lh - H) b->sy = n * g.lh - H; if (b->sy < 0) b->sy = 0;
        int k0 = (int)floor(b->sy / g.lh), k1 = (int)ceil((b->sy + H) / g.lh); if (k0 < 0) k0 = 0; if (k1 > n) k1 = n; if (k1 - k0 > 32) k1 = k0 + 32;
        #define LY(k) (g.T - g.lh / 2 - ((k) * g.lh - b->sy))
        if (foc && a1 > a0) for (int k = k0; k < k1; k++) { int p0 = a0 > v[k].s ? a0 : v[k].s, p1 = a1 < v[k].e ? a1 : v[k].e; int nl = a1 > v[k].e && k + 1 < n;
            if (p1 < p0 || (p1 == p0 && !nl)) continue; double x0 = g.L + rd_text_w(s + v[k].s, p0 - v[k].s, g.sz), x1 = g.L + rd_text_w(s + v[k].s, p1 - v[k].s, g.sz) + (nl ? g.sz * 0.3 : 0);
            x1 = fmin(x1, cx1); if (x1 > x0) { double y = LY(k), ya = fmax(y - g.lh / 2, cy0), yb = fmin(y + g.lh / 2, cy1); if (yb > ya) fillRectW((x0 + x1) / 2, (ya + yb) / 2, x1 - x0, yb - ya, 0, selC); } }
        if (k1 > k0) {
            size_t tot = 0; for (int k = k0; k < k1; k++) tot += (size_t)(v[k].e - v[k].s) + 1;
            char *blk = jb_alloc(tot + 1), al_[34]; size_t q = 0; int nn = k1 - k0;
            for (int k = k0; k < k1; k++) { memcpy(blk + q, s + v[k].s, v[k].e - v[k].s); q += v[k].e - v[k].s; if (k + 1 < k1) blk[q++] = '\n'; }
            blk[q] = 0; memset(al_, 'l', 32); al_[32] = 0;
            int any = 0; for (size_t i = 0; i < q; i++) if (blk[i] != '\n') any = 1;
            if (any) { TM_AL = al_; textImgMake(&rc->ti, blk, g.sz, tc, b->outline, sc, 0);
                if (rc->ti.tex) { double ty = LY(k0) - (nn - 1) * g.lh / 2; drawTexCrop(rc->ti.tex, g.L - inset + rc->ti.w / 2, ty, rc->ti.w, rc->ti.h, cx0, cy0, cx1, cy1, (Uint8)(al * 255 + 0.5)); } }
            free(blk);
        }
        if (c1 > c0) { int k = inbLineOf(v, n, c0); double x0 = g.L + rd_text_w(s + v[k].s, c0 - v[k].s, g.sz), x1 = g.L + rd_text_w(s + v[k].s, (c1 < v[k].e ? c1 : v[k].e) - v[k].s, g.sz), y = LY(k) - g.sz * 0.58;
            if (x1 > x0 && y > cy0 && y < cy1) fillRectW((x0 + x1) / 2, y, x1 - x0, fmax(1.5 / sc, g.sz * 0.05), 0, txC); }
        caretX = g.L + rd_text_w(s + v[ck].s, cu - v[ck].s, g.sz); caretY = LY(ck);
        #undef LY
        free(v);
    }
    if (foc) {
        if (fmod(perf_now() - b->blink, 1000) < 500 && caretY > cy0 && caretY < cy1 && caretX >= cx0 - 1 && caretX <= cx1 + 1) fillRectW(caretX, caretY, fmax(1.5 / sc, g.sz * 0.06), g.sz * 1.15, 0, txC);
#ifndef JB_WASM
        {   /* 입력기 조합 창을 커서 밑에 */
            static int lx = -1, ly = -1; float sx, sy; w2s(caretX, caretY - g.sz * 0.6, &sx, &sy); int pw, ph, ww = 1, wh = 1; pixSize(&pw, &ph); if (win) SDL_GetWindowSize(win, &ww, &wh);
            int X = (int)(sx * ww / (pw ? pw : 1)), Y = (int)(sy * wh / (ph ? ph : 1));
            if (X != lx || Y != ly) { SDL_Rect r = {X, Y, 1, (int)(g.sz * sc * wh / (ph ? ph : 1))}; SDL_SetTextInputRect(&r); lx = X; ly = Y; }
        }
#endif
    }
    free(s);
}
/* 표 (dis.setGraph): 칸 바탕은 사각형 그대로 · 강조 칸 → 선 → 칸 글 */
void rd_tbl_free(Tbl *t) { if (!t || !t->tic) return; TextImg *T = t->tic; for (int i = 0; i < t->ntic; i++) tiFree(&T[i]); free(T); t->tic = NULL; t->ntic = 0; }
static void tblDraw(Obj *o, double px, double py, double sw, double sh, double rot, double al, double sc) {
    Tbl *t = o->tbl; int gx = t->gx, gy = t->gy; if (gx < 1 || gy < 1) return;
    double cx[TBL_MAXR + 1], sum = 0; for (int i = 0; i < gx; i++) sum += (t->rx && t->nrx == gx) ? t->rx[i] : 1;
    cx[0] = -sw / 2; for (int i = 0; i < gx; i++) cx[i + 1] = cx[i] + sw * ((t->rx && t->nrx == gx) ? t->rx[i] : 1) / sum;
    double ch = sh / gy, top = sh / 2;
    #define TBP(lx, ly, ox, oy) do { double X_ = px + (lx), Y_ = py + (ly); if (rot) rotPt(px, py, rot, X_, Y_, &X_, &Y_); *(ox) = X_; *(oy) = Y_; } while (0)
    SDL_Color hc = col(t->hcol, al);
    for (int j = 0; j < gy; j++) for (int i = 0; i < gx; i++) {   /* 강조: [x, y] 한 칸 · [x, 0] 열 · [0, y] 행 */
        int hl = (t->hx || t->hy) && (!t->hx || t->hx == i + 1) && (!t->hy || t->hy == j + 1); if (!hl) continue;
        double X, Y; TBP((cx[i] + cx[i + 1]) / 2, top - ch * (j + 0.5), &X, &Y); fillRectW(X, Y, cx[i + 1] - cx[i] + 0.5 / sc, ch + 0.5 / sc, rot, hc);
    }
    if (t->line > 0) { SDL_Color gc = col(t->gcol, al); double lw = t->line;
        for (int i = 0; i <= gx; i++) { double X, Y; TBP(cx[i], 0, &X, &Y); fillRectW(X, Y, lw, sh + lw, rot, gc); }
        for (int j = 0; j <= gy; j++) { double X, Y; TBP(0, top - ch * j, &X, &Y); fillRectW(X, Y, sw + lw, lw, rot, gc); }
    }
    if (!t->txt) return;
    if (t->ntic != gx * gy) { rd_tbl_free(t); t->tic = jb_alloc(sizeof(TextImg) * gx * gy); memset(t->tic, 0, sizeof(TextImg) * gx * gy); t->ntic = gx * gy; }
    TextImg *T = t->tic;
    for (int j = 0; j < gy; j++) for (int i = 0; i < gx; i++) { const char *s = t->txt[j * gx + i]; if (!s || !*s) continue;
        int hl = (t->hx || t->hy) && (!t->hx || t->hx == i + 1) && (!t->hy || t->hy == j + 1);
        int r, g, b; hexRGB(hl ? t->hcol : ocol(o), &r, &g, &b); const char *tc = (0.299 * r + 0.587 * g + 0.114 * b) / 255 > 0.55 ? "#1b1b1b" : "#ffffff";
        double w = cx[i + 1] - cx[i], sz = fmin(ch * 0.5, w * 0.8); if (sz <= 0) continue;
        TextImg *ti = &T[j * gx + i]; TM_AL = NULL; textImgMake(ti, s, sz, tc, 0, sc, 1); if (!ti->tex) continue;
        { double room = (w - t->line) * 0.92; if (ti->w > room && room > 0) { TM_AL = NULL; textImgMake(ti, s, sz * room / ti->w, tc, 0, sc, 1); if (!ti->tex) continue; } }   /* 긴 글은 칸 너비에 맞춰 줄임 */
        double X, Y; TBP((cx[i] + cx[i + 1]) / 2, top - ch * (j + 0.5), &X, &Y);
        if (!rot) drawTexCrop(ti->tex, X, Y, ti->w, ti->h, X - w / 2 + t->line / 2, Y - ch / 2, X + w / 2 - t->line / 2, Y + ch / 2, (Uint8)(al * 255 + 0.5));
        else drawTexQuad(ti->tex, X, Y, ti->w, ti->h, rot, (Uint8)(al * 255 + 0.5));
    }
    #undef TBP
}
/* 동영상 (can.setVideoPlayer): 지금 장면을 텍스쳐로 — 새 장면이 있을 때만 올림 */
#ifdef JB_WASM
int jbws_vid_adj(SDL_Texture *d, SDL_Texture *s, float h, float sa, float v, int cam);   /* 셰이더로 바꾼 사본 */
int jbws_vid_tex(SDL_Texture *t, int vid);   /* wasm_sdl.c — <video> 의 장면을 바로 */
#endif
static SDL_Texture *vidTex(VidO *V) {   /* 지금 장면의 텍스쳐 · NULL = 아직 첫 장면 전 */
    int w = 0, h = 0; vid_info(V->v, NULL, NULL, NULL, &w, &h); if (w < 1 || h < 1) return NULL;
    SDL_Texture *t = V->tex; int fresh = 0;
    if (!t) { t = V->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h); if (!t) return NULL; SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); fresh = 1; }
#ifdef JB_WASM
    if (vid_web(V->v)) { if (jbws_vid_tex(t, vid_web(V->v))) V->isNew = 2; return V->isNew == 2 ? t : NULL; }
#endif
    if (V->isNew == 1 || (fresh && V->isNew)) { SDL_UpdateTexture(t, NULL, vid_px(V->v), w * 4); MIP_DIRTY(t); V->isNew = 2; V->ver++; }
    return V->isNew ? t : NULL;
}
static SDL_Texture *vidTexO(VidO *V, Obj *o) {   /* 그 오브젝트의 색조 · 채도 · 명도로 바꾼 장면 */
    SDL_Texture *t = vidTex(V); if (!t || !o->caOn) return t;
    int w = 0, h = 0, fresh; vid_info(V->v, NULL, NULL, NULL, &w, &h); if (w < 1 || h < 1) return t;
    AdjE *E = adjFind(o, V, NULL, "#ffffff", w, h, &fresh); Img *R = &E->im;
    if (!R->tex) { R->tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h); if (!R->tex) return t; SDL_SetTextureBlendMode(R->tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(R->tex, SDL_ScaleModeLinear); }
#ifdef JB_WASM
    if (vid_web(V->v)) return jbws_vid_adj(R->tex, t, o->ca[0], o->ca[1], o->ca[2], o->caM) ? R->tex : t;
#endif
    if (fresh || E->ver != V->ver) { if (!R->px) R->px = jb_alloc((size_t)w * h * 4); adjPix(o, vid_px(V->v), R->px, w, h); SDL_UpdateTexture(R->tex, NULL, R->px, w * 4); MIP_DIRTY(R->tex); E->ver = V->ver; }
    return R->tex;
}
static SDL_Texture *vidBlack(void) {   /* 3D 판의 첫 장면 전 */
    static SDL_Texture *t; static const uint32_t k[4] = {0xff000000u, 0xff000000u, 0xff000000u, 0xff000000u};
    if (!t && (t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, 2, 2))) SDL_UpdateTexture(t, NULL, k, 8);
    return t;
}
static void vidDraw(Obj *o, double px, double py, double sw, double sh, double rot, double al, int ov, double oa) {
    SDL_Texture *t = vidTexO(o->vid, o); if (!t) return;
    drawTexQuad(t, px, py, sw, sh, rot, (Uint8)(al * 255 + 0.5));
    if (ov) fillRectW(px, py, sw, sh, rot, col(o->ovColor, oa));
}
void rd_vid_gone(VidO *V) { for (int i = 0; i < nAJ; i++) if (AJ[i]->src == V) adjFree(i--); if (V->tex) { SDL_DestroyTexture(V->tex); V->tex = NULL; } }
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
            /* 화면 가운데 기준 가로 · 세로 2배 범위 안 (또는 dis.setObjRenderable) = 그리지는 않고 준비만 (글자 그림 · 텍스쳐) — 들어올 때 끊기지 않게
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
        TM_AL = o->lal; textImgMake(&rc->ti, o->text, fabs(o->size), ocol(o), o->outline, sc, 0);
        if (!rc->ti.tex) return;
        drawTexQuad(rc->ti.tex, px, py, rc->ti.w, rc->ti.h, rot, (Uint8)(al * 255 + 0.5));
        if (rc->ti.nlk) linkHit(&rc->ti, px, py, rot);
        if (ov) { TM_AL = o->lal; textImgMake(&rc->tov, o->text, fabs(o->size), o->ovColor, o->outline, sc, 1); if (rc->tov.tex) drawTexQuad(rc->tov.tex, px, py, rc->tov.w, rc->tov.h, rot, (Uint8)(oa * 255 + 0.5)); }
        return;
    }
    if (o->vid) { vidDraw(o, px, py, sw, sh, rot, al, ov, oa); return; }
    if (o->hasTex && o->tex.ref && o->tex.ref->tlc) { tlDraw(o, o->tex.ref, px, py, sw, sh, rot, al, ov, oa, vx, vy, vw, vh); return; }
    if (o->hasTex && o->tex.ref) {
        Img *im = adjImg(o, o->tex.ref); TexUse keep = o->tex;
        if (o->texRot != 0 && imgLoad(im)) {   /* 돌린 텍스쳐: 돌린 그림 전체를 칸으로 */
            Img *R = rotImg(o, im); if (R) { im = R; o->tex.x1 = 0; o->tex.y1 = 0; o->tex.x2 = R->w; o->tex.y2 = R->h; }
        }
        SDL_Texture *t = imgTex(im);
        if (t) {
            SDL_Color m = col(tcol(o), al); texDraw(o, px, py, sw, sh, rot, t, im, m);
            if (ov) { SDL_Texture *s = imgSil(im); if (s) { SDL_Color m2 = col(o->ovColor, oa); texDraw(o, px, py, sw, sh, rot, s, im, m2); } }
        }
        o->tex = keep;
        return;
    }
    for (int pv = 0; pv < (ov ? 2 : 1); pv++) {
        SDL_Color c = pv ? col(o->ovColor, oa) : col(ocol(o), al);
        if (o->kind == OK_CIRCLE) fillEllipse(px, py, sw, sh, rot, c);
        else if (o->kind == OK_POLY) {
            double fx = o->scale[0] / o->pbase[0], fy = o->scale[1] / o->pbase[1];
            double (*p)[2] = jb_alloc(sizeof(double) * 2 * o->npts);
            for (int i = 0; i < o->npts; i++) { double x = px + o->pts[i][0] * fx, y = py + o->pts[i][1] * fy; if (rot) rotPt(px, py, rot, x, y, &x, &y); p[i][0] = x; p[i][1] = y; }
            fillPoly((const double (*)[2])p, o->npts, c); free(p);
        } else if (o->sld) sldDraw(o, px, py, sw, sh, rot, c);
        else fillRectW(px, py, sw, sh, rot, c);
    }
    if (o->tbl && o->kind == OK_RECT) tblDraw(o, px, py, sw, sh, rot, al, sc);   /* 표 */
    if (o->inb && o->kind == OK_RECT) inbDraw(o, al, sc);   /* 입력칸: 글 · 커서 */
}
/* mag.rotateTexture: 텍스쳐 칸 ([x1, y1] ~ [x2, y2] · 반전 포함) 을 그 각도만큼 돌린 그림 (같은 크기 · 가운데 기준 · 밖으로 나간 모서리는 잘림 · 빈 곳은 투명)
 *   오브젝트마다 하나 기억 (원본 · 칸 · 각도가 같으면 다시 만들지 않음) · 그 뒤로는 칸 = 그림 전체로 보통처럼 그림 */
static Img *rotImg(Obj *o, Img *im) {
    RC *rc = rcOf(o); Img *R = &rc->rot;
    if (R->px && rc->rk.src == im && rc->rk.ver == im->ver && rc->rk.x1 == o->tex.x1 && rc->rk.y1 == o->tex.y1 && rc->rk.x2 == o->tex.x2 && rc->rk.y2 == o->tex.y2 && rc->rk.ang == o->texRot) return R;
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
